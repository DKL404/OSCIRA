#include "EffectsTime.h"

#include <juce_dsp/juce_dsp.h>

namespace stratum::effects
{
namespace
{
class Distortion final : public Effect
{
public:
    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        oversampling.initProcessing(sliceSize);
        latency = juce::roundToInt(oversampling.getLatencyInSamples());
        scratch.setSize(2, sliceSize);
        for (auto& channel : dry)
            channel.prepare(latency + 2);

        drive.reset(rate * 2.0, 0.020);
        pole.reset(rate, 0.020);
        trim.reset(rate, 0.020);
        mix.reset(rate, 0.020);
        reset();
    }

    void reset() noexcept override
    {
        clearHistory();
        mix.setCurrentAndTargetValue(0.0f);
        previousTone = previousDrive = previousTrim = -100.0f;
        initial = true;
    }

    void update(const EffectsSettings& settings, double) noexcept override
    {
        const auto& next = settings.distortion;
        if (next.driveDb != previousDrive)
            set(drive, juce::Decibels::decibelsToGain(next.driveDb), initial);
        if (next.tone != previousTone)
        {
            const auto cutoff = 500.0f * std::pow(40.0f, next.tone);
            set(pole, dampingPole(rate, juce::jmin(cutoff, static_cast<float>(rate) * 0.45f)), initial);
        }
        if (next.outputDb != previousTrim)
            set(trim, juce::Decibels::decibelsToGain(next.outputDb), initial);
        set(mix, next.enabled ? next.mix : 0.0f, initial);
        previousDrive = next.driveDb;
        previousTone = next.tone;
        previousTrim = next.outputDb;
        initial = false;
    }

    void process(AudioSlice audio) noexcept override
    {
        if (mix.getCurrentValue() == 0.0f && mix.getTargetValue() == 0.0f)
        {
            if (running)
                clearHistory();
            drive.skip(audio.count * 2);
            pole.skip(audio.count);
            trim.skip(audio.count);
            return;
        }

        running = true;
        scratch.copyFrom(0, 0, audio.left, audio.count);
        scratch.copyFrom(1, 0, audio.mono() ? audio.left : audio.right, audio.count);
        auto block = juce::dsp::AudioBlock<float>(scratch).getSubBlock(0, static_cast<size_t>(audio.count));
        auto up = oversampling.processSamplesUp(block);
        auto* left = up.getChannelPointer(0);
        auto* right = up.getChannelPointer(1);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const auto gain = drive.getNextValue();
            left[i] = std::tanh(left[i] * gain);
            right[i] = std::tanh(right[i] * gain);
        }
        oversampling.processSamplesDown(block);

        for (int i = 0; i < audio.count; ++i)
        {
            const auto input = audio.read(i);
            const auto amount = mix.getNextValue();
            const auto damping = pole.getNextValue();
            const auto output = trim.getNextValue();
            const std::array<float, 2> original { input.left, input.right };
            std::array<float, 2> result;
            for (size_t ch = 0; ch < result.size(); ++ch)
            {
                const auto delayed = latency == 0 ? original[ch] : dry[ch].read(static_cast<float>(latency));
                dry[ch].push(original[ch]);
                tone[ch] = mixLinear(scratch.getSample(static_cast<int>(ch), i), tone[ch], damping);
                const auto aligned = mixLinear(delayed, tone[ch] * output, amount);
                // Enter and leave the locally aligned wet/dry path smoothly, with exact dry at zero.
                result[ch] = mixLinear(original[ch], aligned, juce::jmin(1.0f, amount * 20.0f));
            }

            audio.write(i, { result[0], result[1] });
        }
    }

private:
    void clearHistory() noexcept
    {
        oversampling.reset();
        for (auto& channel : dry)
            channel.reset();
        tone.fill(0.0f);
        running = false;
    }

    juce::dsp::Oversampling<float> oversampling {
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true
    };
    juce::AudioBuffer<float> scratch;
    std::array<Ring, 2> dry;
    std::array<float, 2> tone {};
    juce::LinearSmoothedValue<float> drive, pole, trim, mix;
    double rate = 48000.0;
    int latency = 0;
    float previousTone = -100.0f, previousDrive = -100.0f, previousTrim = -100.0f;
    bool initial = true, running = false;
};

class Chorus final : public Effect
{
public:
    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        for (auto& channel : lines)
            channel.prepare(static_cast<int>(rate * 0.024) + 4);
        speed.reset(rate, 0.025);
        depth.reset(rate, 0.025);
        width.reset(rate, 0.025);
        mix.reset(rate, 0.020);
        reset();
    }

    void reset() noexcept override
    {
        clearHistory();
        phase = 0.0;
        mix.setCurrentAndTargetValue(0.0f);
        initial = true;
    }

    void update(const EffectsSettings& all, double) noexcept override
    {
        const auto& settings = all.chorus;
        set(speed, settings.rate, initial);
        set(depth, settings.depthMs, initial);
        set(width, settings.width, initial);
        set(mix, settings.enabled ? settings.mix : 0.0f, initial);
        initial = false;
    }

    void process(AudioSlice audio) noexcept override
    {
        if (mix.getCurrentValue() == 0.0f && mix.getTargetValue() == 0.0f)
        {
            if (running)
                clearHistory();
            speed.skip(audio.count);
            depth.skip(audio.count);
            width.skip(audio.count);
            return;
        }

        running = true;
        constexpr auto twoPi = juce::MathConstants<double>::twoPi;
        const auto samplesPerMs = static_cast<float>(rate * 0.001);
        for (int i = 0; i < audio.count; ++i)
        {
            const auto input = audio.read(i);
            const auto amount = mix.getNextValue();
            const auto modulation = depth.getNextValue();
            const auto spread = width.getNextValue() * (audio.mono() ? 0.0f : 0.25f);
            const auto leftMs = 12.0f + modulation * static_cast<float>(std::sin(twoPi * (phase + spread)));
            const auto rightMs = 12.0f + modulation * static_cast<float>(std::sin(twoPi * (phase - spread)));
            const StereoSample wet { lines[0].read(leftMs * samplesPerMs), lines[1].read(rightMs * samplesPerMs) };
            lines[0].push(input.left);
            lines[1].push(input.right);
            audio.write(i, { mixLinear(input.left, wet.left, amount), mixLinear(input.right, wet.right, amount) });

            phase += speed.getNextValue() / rate;
            if (phase >= 1.0)
                phase -= 1.0;
        }
    }

private:
    void clearHistory() noexcept
    {
        for (auto& line : lines)
            line.reset();
        running = false;
    }

    std::array<Ring, 2> lines;
    juce::LinearSmoothedValue<float> speed, depth, width, mix;
    double rate = 48000.0, phase = 0.0;
    bool initial = true, running = false;
};
}
}

struct EffectsRack::State
{
    stratum::effects::Distortion distortion;
    stratum::effects::Chorus chorus;
    stratum::effects::Delay delay;
    stratum::effects::Reverb reverb;
    std::array<stratum::effects::Effect*, 4> order { &distortion, &chorus, &delay, &reverb };
};

EffectsRack::EffectsRack() : state(std::make_unique<State>()) {}
EffectsRack::~EffectsRack() = default;

void EffectsRack::prepare(double sampleRate)
{
    for (auto* effect : state->order)
        effect->prepare(sampleRate);
    reportedTail.store(0.0f, std::memory_order_relaxed);
}

void EffectsRack::reset() noexcept
{
    for (auto* effect : state->order)
        effect->reset();
    reportedTail.store(0.0f, std::memory_order_relaxed);
}

void EffectsRack::process(juce::AudioBuffer<float>& audio, const EffectsSettings& settings, double bpm) noexcept
{
    if (audio.getNumChannels() == 0)
        return;

    for (auto* effect : state->order)
        effect->update(settings, bpm);

    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    for (int start = 0; start < audio.getNumSamples(); start += stratum::effects::sliceSize)
    {
        const auto count = juce::jmin(stratum::effects::sliceSize, audio.getNumSamples() - start);
        const stratum::effects::AudioSlice slice { left + start, right == nullptr ? nullptr : right + start, count };
        for (auto* effect : state->order)
            effect->process(slice);
    }

    reportedTail.store(state->delay.tail() + state->reverb.tail(), std::memory_order_relaxed);
}

float EffectsRack::tailEstimate(const EffectsSettings& settings, double bpm) noexcept
{
    using namespace stratum::effects;
    const auto delay = settings.delay.enabled && settings.delay.mix > 0.0f
                     ? Delay::estimate(Delay::seconds(settings.delay, bpm), settings.delay.feedback) : 0.0f;
    const auto reverb = settings.reverb.enabled && settings.reverb.mix > 0.0f ? Reverb::estimate(settings.reverb.decay) : 0.0f;
    return delay + reverb + (settings.chorus.enabled && settings.chorus.mix > 0.0f ? 0.025f : 0.0f)
                          + (settings.distortion.enabled && settings.distortion.mix > 0.0f ? 0.010f : 0.0f);
}
