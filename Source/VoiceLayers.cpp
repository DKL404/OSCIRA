#include "VoiceLayers.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace
{
constexpr double transitionSeconds = 0.015;
constexpr float whiteGain = 0.34641016f;

template<typename Smoother, typename Value>
void target(Smoother& smoother, Value value, bool immediate) noexcept
{
    if (immediate) smoother.setCurrentAndTargetValue(value);
    else smoother.setTargetValue(value);
}

OscillatorSettings subSettings(const AuxiliarySettings& settings) noexcept
{
    return {settings.subWave, static_cast<float>(settings.subOctave), 0, 0, 1};
}
}

void VoiceRandom::seed(std::uint64_t value, std::uint64_t stream) noexcept
{
    state = 0;
    increment = (stream << 1) | 1;
    next();
    state += value;
    next();
}

float VoiceRandom::next() noexcept
{
    const auto previous = state;
    state = previous * 6364136223846793005ull + increment;
    const auto bits = static_cast<std::uint32_t>(((previous >> 18) ^ previous) >> 27);
    const auto rotation = static_cast<unsigned>(previous >> 59);
    const auto value = (bits >> rotation) | (bits << ((32u - rotation) & 31u));
    return static_cast<float>(value >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

void UnisonBank::start(double sampleRate, double frequency, const OscillatorSettings& osc,
                       const UnisonSettings& settings, std::uint64_t seed) noexcept
{
    rate = sampleRate;
    note = frequency;
    activeSlots = retiringSlots = 0;
    count = 1;
    random.seed(seed, seed ^ 0x1ca6bd6719378d2bull);
    centre.reset(rate, transitionSeconds);
    detune.reset(rate, transitionSeconds);
    spread.reset(rate, transitionSeconds);
    for (auto& layer : layers)
    {
        layer.active = layer.retiring = false;
        layer.lastPosition = 3;
        layer.weight.reset(rate, transitionSeconds);
        layer.position.reset(rate, transitionSeconds);
    }
    detune.setCurrentAndTargetValue(settings.detune);
    spread.setCurrentAndTargetValue(settings.spread);
    configure(osc, settings, true);
}

void UnisonBank::configure(const OscillatorSettings& osc, const UnisonSettings& settings, bool immediate) noexcept
{
    count = settings.blend == 0 || osc.level == 0 ? 1 : settings.count;
    const auto bankWeight = count == 1 ? 0.0f : settings.blend / count;
    const auto anchor = count == 1 ? 1.0f : 1.0f - settings.blend + ((count & 1) ? bankWeight : 0);
    target(centre, anchor, immediate);
    std::array<float, maximumLayers> positions {};
    std::array<double, maximumLayers> phases {};
    std::array<bool, maximumLayers> placed {}, used {};
    size_t satellites = 0;
    for (int i = 0; i < count && count > 1; ++i)
        if (2 * i != count - 1)
        {
            positions[satellites] = 2.0f * i / (count - 1) - 1;
            phases[satellites++] = static_cast<double>(i) / count;
        }

    for (size_t n = 0; n < std::min(satellites, static_cast<size_t>(activeSlots)); ++n)
    {
        float closest = 3;
        size_t from = 0, to = 0;
        for (size_t i = 0; i < layers.size(); ++i)
            if (layers[i].active && !used[i])
                for (size_t j = 0; j < satellites; ++j)
                    if (!placed[j] && std::abs(layers[i].target - positions[j]) < closest)
                    {
                        closest = std::abs(layers[i].target - positions[j]);
                        from = i;
                        to = j;
                    }
        used[from] = placed[to] = true;
        auto& layer = layers[from];
        layer.target = positions[to];
        target(layer.position, layer.target, immediate);
        target(layer.weight, bankWeight, immediate);
    }

    for (size_t j = 0; j < satellites; ++j)
        if (!placed[j])
            for (size_t i = 0; i < layers.size(); ++i)
            {
                auto& layer = layers[i];
                if (layer.active) continue;
                const auto phase = settings.phase + phases[j] + 0.5 * settings.random * random.next();
                layer.oscillator.start(rate, note, osc, phase);
                layer.active = true;
                layer.retiring = false;
                layer.target = positions[j];
                layer.position.setCurrentAndTargetValue(layer.target);
                layer.weight.setCurrentAndTargetValue(0);
                target(layer.weight, bankWeight, immediate);
                used[i] = true;
                ++activeSlots;
                break;
            }

    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].active && !used[i])
        {
            layers[i].retiring = true;
            layers[i].weight.setTargetValue(0);
            ++retiringSlots;
        }
}

void UnisonBank::update(const OscillatorSettings& osc, bool oscillatorChanged, const UnisonSettings& settings) noexcept
{
    const auto desired = settings.blend == 0 || osc.level == 0 ? 1 : settings.count;
    if (desired != count && retiringSlots == 0)
        configure(osc, settings, false);
    const auto bankWeight = count == 1 ? 0.0f : settings.blend / count;
    // During retirement preserve the existing blend trajectory until the slots have freed.
    if (desired == count)
    {
        centre.setTargetValue(count == 1 ? 1.0f : 1.0f - settings.blend + ((count & 1) ? bankWeight : 0));
        for (auto& layer : layers)
            if (layer.active && !layer.retiring)
                layer.weight.setTargetValue(bankWeight);
    }
    detune.setTargetValue(settings.detune);
    spread.setTargetValue(settings.spread);
    if (oscillatorChanged)
        for (auto& layer : layers)
            if (layer.active)
                layer.oscillator.update(osc);
}

std::array<float, 2> UnisonBank::next(float primary, double pitch, float width) noexcept
{
    const auto anchor = primary * centre.getNextValue();
    std::array<float, 2> output {anchor, anchor};
    const auto detuneValue = detune.getNextValue();
    const auto spreadValue = spread.getNextValue();
    for (auto& layer : layers)
    {
        if (!layer.active) continue;
        const auto weight = layer.weight.getNextValue();
        if (layer.retiring && !layer.weight.isSmoothing())
        {
            layer.active = layer.retiring = false;
            --activeSlots;
            --retiringSlots;
            continue;
        }
        const auto position = layer.position.getNextValue();
        if (position != layer.lastPosition || spreadValue != layer.lastSpread)
        {
            const auto pan = std::clamp(position * spreadValue, -1.0f, 1.0f);
            layer.left = std::sqrt(1 - pan);
            layer.right = std::sqrt(1 + pan);
            layer.lastSpread = spreadValue;
        }
        if (position != layer.lastPosition || detuneValue != layer.lastDetune)
        {
            // Maximum |x| is 50 cents in natural-log units (less than 0.03).
            const auto x = position * detuneValue * (0.69314718056f / 1200);
            layer.ratio = 1 + x * (1 + x * (0.5f + x * (1.0f / 6 + x / 24)));
            layer.lastDetune = detuneValue;
        }
        layer.lastPosition = position;
        const auto value = weight * layer.oscillator.nextSample(pitch * layer.ratio, width);
        output[0] += layer.left * value;
        output[1] += layer.right * value;
    }
    return output;
}

void VoiceAuxiliary::prepare(double sampleRate)
{
    rate = sampleRate;
    dcPole = static_cast<float>(std::exp(-juce::MathConstants<double>::twoPi * 5 / rate));
    for (size_t i = 0; i < poles.size(); ++i)
    {
        const auto hz = static_cast<double>(2u << (i * 2));
        poles[i] = static_cast<float>(-std::expm1(-juce::MathConstants<double>::twoPi * hz / rate));
        gains[i] = static_cast<float>(std::sqrt(1000 / hz));
    }
    // Match total white and pink RMS by integrating the actual digital transfer function.
    double whitePower = 0, pinkPower = 0;
    for (int i = 0; i < 2048; ++i)
    {
        const auto z = std::polar(1.0, -juce::MathConstants<double>::pi * (i + 0.5) / 2048);
        const auto hp = (1.0 - z) / (1.0 - static_cast<double>(dcPole) * z);
        std::complex<double> response {};
        for (size_t j = 0; j < poles.size(); ++j)
            response += static_cast<double>(gains[j] * poles[j]) / (1.0 - (1.0 - poles[j]) * z);
        whitePower += std::norm(hp);
        pinkPower += std::norm(hp * response);
    }
    pinkGain = static_cast<float>(std::sqrt(whitePower / pinkPower));
}

void VoiceAuxiliary::start(double note, const AuxiliarySettings& settings, std::uint64_t seed) noexcept
{
    frequency = note;
    current = settings;
    sub.start(rate, frequency, subSettings(settings));
    random.seed(seed, seed ^ 0x4b564f874cdac67full);
    pink.fill(0);
    whiteDc = pinkDc = 0;
    subLevel.reset(rate, transitionSeconds);
    noiseLevel.reset(rate, transitionSeconds);
    type.reset(rate, transitionSeconds);
    subLevel.setCurrentAndTargetValue(settings.subLevel);
    noiseLevel.setCurrentAndTargetValue(settings.noiseLevel);
    type.setCurrentAndTargetValue(settings.pinkNoise ? 1.0f : 0.0f);
}

void VoiceAuxiliary::update(const AuxiliarySettings& settings) noexcept
{
    if (settings.subWave != current.subWave || settings.subOctave != current.subOctave)
        sub.update(subSettings(settings));
    subLevel.setTargetValue(settings.subLevel);
    noiseLevel.setTargetValue(settings.noiseLevel);
    type.setTargetValue(settings.pinkNoise ? 1.0f : 0.0f);
    current = settings;
}

bool VoiceAuxiliary::active() const noexcept
{
    return subLevel.getCurrentValue() > 0 || subLevel.isSmoothing()
        || noiseLevel.getCurrentValue() > 0 || noiseLevel.isSmoothing();
}

float VoiceAuxiliary::next() noexcept
{
    const auto subGain = subLevel.getNextValue();
    const auto level = noiseLevel.getNextValue();
    const auto colour = type.getNextValue();
    const auto subSample = subGain * sub.nextSample(1, 0, subGain != 0);
    if (level == 0) return subSample;

    const auto input = random.next();
    whiteDc = input + dcPole * (whiteDc - input);
    float coloured = 0;
    for (size_t i = 0; i < pink.size(); ++i)
    {
        pink[i] += poles[i] * (input - pink[i]);
        coloured += gains[i] * pink[i];
    }
    pinkDc = coloured + dcPole * (pinkDc - coloured);
    const auto white = input - whiteDc;
    const auto filtered = (coloured - pinkDc) * pinkGain;
    const auto noise = juce::jlimit(-1.0f, 1.0f, whiteGain * (white + colour * (filtered - white)));
    return subSample + level * noise;
}
