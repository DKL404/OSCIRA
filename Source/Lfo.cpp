#include "Lfo.h"

#include <cmath>

namespace
{
double wrap(double phase) noexcept { return phase - std::floor(phase); }

double softenedEdge(double phase, double width) noexcept
{
    if (phase < width)
    {
        const auto distance = 1.0 - phase / width;
        return -distance * distance;
    }
    if (phase > 1.0 - width)
    {
        const auto distance = 1.0 - (1.0 - phase) / width;
        return distance * distance;
    }
    return 0.0;
}
}

float Lfo::shape(LfoWaveform waveform, double phase, double edgeWidth) noexcept
{
    switch (waveform)
    {
        case LfoWaveform::sine:
            return static_cast<float>(std::sin(phase * juce::MathConstants<double>::twoPi));
        case LfoWaveform::triangle:
            return static_cast<float>(1.0 - 4.0 * std::abs(phase - 0.5));
        case LfoWaveform::saw:
            return static_cast<float>(2.0 * phase - 1.0 - softenedEdge(phase, edgeWidth));
        case LfoWaveform::square:
            return static_cast<float>((phase < 0.5 ? 1.0 : -1.0) + softenedEdge(phase, edgeWidth)
                                     - softenedEdge(wrap(phase + 0.5), edgeWidth));
        case LfoWaveform::count:
            break;
    }
    return 0.0f;
}

double Lfo::divisionBeats(int division) noexcept
{
    static constexpr double multipliers[] { 1.0, 1.5, 2.0 / 3.0 };
    return (4.0 / (1 << (division / 3))) * multipliers[division % 3];
}

void Lfo::prepare(double sampleRate) noexcept
{
    controlRate = sampleRate / interval;
    phase = 0.0;
    initialised = false;
    rate.reset(controlRate, 0.015);
    offset.reset(controlRate, 0.015);
    depth.reset(controlRate, 0.015);
    for (auto& weight : mix)
        weight.reset(controlRate, 0.010);
}

void Lfo::update(const LfoSettings& settings, double bpm) noexcept
{
    const auto hz = settings.synced ? bpm / (60.0 * divisionBeats(settings.division)) : settings.rateHz;
    const auto destinationOffset = offset.getCurrentValue()
                                 + std::remainder(settings.phaseCycles - offset.getCurrentValue(), 1.0);

    if (!initialised)
    {
        offset.setCurrentAndTargetValue(settings.phaseCycles);
        depth.setCurrentAndTargetValue(settings.depth);
    }
    else
    {
        // Keep the same unwrapped target through repeated block snapshots.
        if (std::abs(std::remainder(settings.phaseCycles - offset.getTargetValue(), 1.0)) > 1.0e-7)
            offset.setTargetValue(destinationOffset);
        depth.setTargetValue(settings.depth);
    }

    if (!initialised || (settings.synced && synced && settings.division == previousDivision
                         && bpm != previousBpm && !rate.isSmoothing()))
        rate.setCurrentAndTargetValue(hz);
    else
        rate.setTargetValue(hz);

    for (size_t i = 0; i < mix.size(); ++i)
    {
        const auto weight = i == static_cast<size_t>(settings.waveform) ? 1.0f : 0.0f;
        if (!initialised)
            mix[i].setCurrentAndTargetValue(weight);
        else
            mix[i].setTargetValue(weight);
    }
    initialised = true;
    synced = settings.synced;
    previousDivision = settings.division;
    previousBpm = bpm;
}

float Lfo::tick(bool audible, oscira::LfoReading* reading) noexcept
{
    const auto hz = rate.getNextValue();
    const auto previousOffset = offset.getCurrentValue();
    const auto shiftedPhase = wrap(phase + offset.getNextValue());
    const auto gain = depth.getNextValue();
    const auto width = juce::jlimit(0.0, 0.22, (hz + std::abs(offset.getCurrentValue() - previousOffset) * controlRate) * 0.003);
    phase = wrap(phase + hz / controlRate);

    if (reading != nullptr)
    {
        reading->phase = shiftedPhase;
        reading->hz = hz;
        reading->edge = width;
        reading->depth = gain;
        reading->routed = audible;
        reading->synced = synced;
    }
    float value = 0.0f;
    for (size_t i = 0; i < mix.size(); ++i)
    {
        const auto weight = mix[i].getNextValue();
        if (reading != nullptr) reading->blend[i] = weight;
        if (audible && gain != 0.0f && weight > 0.0f)
            value += weight * shape(static_cast<LfoWaveform>(i), shiftedPhase, width);
    }
    const auto output = value * gain;
    if (reading != nullptr) reading->output = output;
    return output;
}
