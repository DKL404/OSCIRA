#include "Oscillator.h"

#include <cmath>

namespace
{
double blep(double phase, double step) noexcept
{
    if (phase < step)
    {
        const auto distance = 1.0 - phase / step;
        return -distance * distance;
    }

    if (phase > 1.0 - step)
    {
        const auto distance = 1.0 - (1.0 - phase) / step;
        return distance * distance;
    }

    return 0.0;
}

double blamp(double phase, double step) noexcept
{
    const auto distance = 1.0 - juce::jmin(phase, 1.0 - phase) / step;
    return distance > 0.0 ? step * distance * distance * distance / 3.0 : 0.0;
}

double pitchRatio(const OscillatorSettings& settings) noexcept
{
    return std::exp2(settings.octave + settings.semitone / 12.0 + settings.fineCents / 1200.0);
}
}

double Oscillator::tunedFrequency(double noteHz, const OscillatorSettings& settings) noexcept
{
    return noteHz * pitchRatio(settings);
}

void Oscillator::start(double sampleRate, double noteHz, const OscillatorSettings& settings, double initialPhase) noexcept
{
    phase = initialPhase - std::floor(initialPhase);
    baseHzPerSample = noteHz / sampleRate;
    increment.reset(sampleRate, 0.015);
    level.reset(sampleRate, 0.015);
    increment.setCurrentAndTargetValue(baseHzPerSample * pitchRatio(settings));
    level.setCurrentAndTargetValue(settings.level);
    selection = settings.expanded;
    blendRemaining = 0;
    blendSamples = static_cast<int>(std::floor(sampleRate * 0.01));
    for (size_t i = 0; i < expandedMix.size(); ++i)
    {
        expandedMix[i].reset(sampleRate, 0.01);
        expandedMix[i].setCurrentAndTargetValue(i == static_cast<size_t>(settings.expanded) ? 1.0f : 0.0f);
    }
    width.reset(sampleRate, 0.015);
    fold.reset(sampleRate, 0.015);
    organ.reset(sampleRate, 0.015);
    width.setCurrentAndTargetValue(settings.width);
    fold.setCurrentAndTargetValue(settings.fold);
    organ.setCurrentAndTargetValue(settings.organ);
    lastWidth = settings.width;

    for (size_t i = 0; i < waveformMix.size(); ++i)
    {
        waveformMix[i].reset(sampleRate, 0.01);
        waveformMix[i].setCurrentAndTargetValue(i == static_cast<size_t>(settings.waveform) ? 1.0f : 0.0f);
    }
}

void Oscillator::update(const OscillatorSettings& settings) noexcept
{
    increment.setTargetValue(baseHzPerSample * pitchRatio(settings));
    level.setTargetValue(settings.level);
    const bool parked = selection != ExpandedWave::legacy && blendRemaining == 0;
    const bool startingExpansion = selection == ExpandedWave::legacy && blendRemaining == 0
                                   && settings.expanded != ExpandedWave::legacy;
    if (settings.expanded != selection)
    {
        selection = settings.expanded;
        blendRemaining = blendSamples;
    }
    for (size_t i = 0; i < expandedMix.size(); ++i)
        expandedMix[i].setTargetValue(i == static_cast<size_t>(settings.expanded) ? 1.0f : 0.0f);
    if (startingExpansion || (selection == ExpandedWave::legacy && blendRemaining == 0))
    {
        width.setCurrentAndTargetValue(settings.width);
        fold.setCurrentAndTargetValue(settings.fold);
        organ.setCurrentAndTargetValue(settings.organ);
        lastWidth = settings.width;
    }
    else
    {
        width.setTargetValue(settings.width);
        fold.setTargetValue(settings.fold);
        organ.setTargetValue(settings.organ);
    }

    for (size_t i = 0; i < waveformMix.size(); ++i)
    {
        const auto target = i == static_cast<size_t>(settings.waveform) ? 1.0f : 0.0f;
        if (parked) waveformMix[i].setCurrentAndTargetValue(target);
        else waveformMix[i].setTargetValue(target);
    }
}

float Oscillator::nextSample(double pitchMultiplier, float pulseModulation, bool audible) noexcept
{
    const auto step = increment.getNextValue() * pitchMultiplier;
    const auto actualGain = level.getNextValue();
    const auto gain = audible ? actualGain : 0.0f;
    // Fade an oscillator out as its fundamental approaches Nyquist.
    const auto nyquistGain = juce::jlimit(0.0, 1.0, (0.5 - step) / 0.05);
    float sample = 0.0f;

    const bool crossfading = blendRemaining != 0;
    const auto legacyWeight = crossfading ? expandedMix[0].getNextValue() : selection == ExpandedWave::legacy ? 1.0f : 0.0f;
    if (legacyWeight > 0)
        for (size_t i = 0; i < waveformMix.size(); ++i)
        {
            const auto weight = waveformMix[i].getNextValue();
            if (weight > 0.0f && gain > 0.0f && nyquistGain > 0.0)
                sample += weight * render(static_cast<Waveform>(i), step);
        }

    if (crossfading || selection != ExpandedWave::legacy)
    {
        if (legacyWeight != 1.0f) sample *= legacyWeight;
        const auto pulse = juce::jlimit(0.05f, 0.95f, width.getNextValue() + pulseModulation);
        const auto foldAmount = fold.getNextValue();
        const auto organAmount = organ.getNextValue();
        const auto edgeStep = step - static_cast<double>(pulse - lastWidth);
        lastWidth = pulse;
        const auto expandedSample = [&](ExpandedWave wave)
        {
            if (wave == ExpandedWave::pulse)
                return ExpandedWaveRenderer::pulse(pulsePlan, phase, step, pulse, edgeStep);
            const auto isFolded = wave == ExpandedWave::foldedSine;
            auto& plan = plans[isFolded ? 0u : 1u];
            const auto shape = isFolded ? foldAmount : organAmount;
            if (plan.step != step || plan.shape != shape)
                ExpandedWaveRenderer::plan(plan, wave, step, shape);
            return ExpandedWaveRenderer::play(plan, phase);
        };
        if (crossfading)
        {
            for (size_t i = 1; i < expandedMix.size(); ++i)
            {
                const auto weight = expandedMix[i].getNextValue();
                if (weight > 0.0f && gain > 0.0f && nyquistGain > 0.0)
                    sample += weight * expandedSample(static_cast<ExpandedWave>(i));
            }
            --blendRemaining;
        }
        else if (gain > 0.0f && nyquistGain > 0.0)
            sample = expandedSample(selection);
    }
    phase += step;
    if (phase >= 1.0)
        phase -= phase < 2.0 ? 1.0 : std::floor(phase);

    return sample * gain * static_cast<float>(nyquistGain);
}

float Oscillator::render(Waveform waveform, double step) const noexcept
{
    const auto halfPhase = phase < 0.5 ? phase + 0.5 : phase - 0.5;

    switch (waveform)
    {
        case Waveform::sine:
            return static_cast<float>(std::sin(phase * juce::MathConstants<double>::twoPi));
        case Waveform::saw:
            return static_cast<float>(2.0 * phase - 1.0 - blep(phase, step));
        case Waveform::square:
            return static_cast<float>((phase < 0.5 ? 1.0 : -1.0) + blep(phase, step) - blep(halfPhase, step));
        case Waveform::triangle:
            return static_cast<float>(1.0 - 4.0 * std::abs(phase - 0.5)
                                      + 4.0 * (blamp(phase, step) - blamp(halfPhase, step)));
        case Waveform::count:
            break;
    }

    return 0.0f;
}
