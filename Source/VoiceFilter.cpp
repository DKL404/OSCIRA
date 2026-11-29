#include "VoiceFilter.h"

#include <cmath>

namespace
{
constexpr int coefficientInterval = 8;

float inverseQ(float resonance) noexcept
{
    return 1.0f / juce::jlimit(0.5f, 8.0f, resonance);
}
}

float VoiceFilter::coefficient(float cutoffOctaves) const noexcept
{
    const auto hz = juce::jlimit(juce::jmin(20.0f, maximumCutoff), maximumCutoff, std::exp2(cutoffOctaves));
    return std::tan(juce::MathConstants<float>::pi * hz / rate);
}

void VoiceFilter::start(double sampleRate, const FilterSettings& settings) noexcept
{
    rate = static_cast<float>(sampleRate);
    maximumCutoff = rate * 0.45f;
    integrator1 = integrator2 = 0.0f;
    untilUpdate = 0;
    wasBypassed = true;
    cutoff.reset(sampleRate, 0.015);
    damping.reset(sampleRate, 0.015);
    depth.reset(sampleRate, 0.015);
    coefficientRamp.reset(coefficientInterval);
    cutoff.setCurrentAndTargetValue(std::log2(settings.cutoffHz));
    damping.setCurrentAndTargetValue(inverseQ(settings.resonance));
    depth.setCurrentAndTargetValue(settings.depthOctaves);

    for (size_t i = 0; i < mix.size(); ++i)
    {
        mix[i].reset(sampleRate, 0.01);
        mix[i].setCurrentAndTargetValue(i == static_cast<size_t>(settings.mode) ? 1.0f : 0.0f);
    }
}

void VoiceFilter::update(const FilterSettings& settings) noexcept
{
    cutoff.setTargetValue(std::log2(settings.cutoffHz));
    damping.setTargetValue(inverseQ(settings.resonance));
    depth.setTargetValue(settings.depthOctaves);

    for (size_t i = 0; i < mix.size(); ++i)
        mix[i].setTargetValue(i == static_cast<size_t>(settings.mode) ? 1.0f : 0.0f);
}

float VoiceFilter::process(float input, float envelope, float matrixOctaves) noexcept
{
    const auto cutoffOctaves = cutoff.getNextValue() + depth.getNextValue() * envelope + matrixOctaves;
    const auto r = damping.getNextValue();
    const auto dry = mix[0].getNextValue();

    if (dry >= 1.0f && !mix[0].isSmoothing())
    {
        if (!wasBypassed)
            for (size_t i = 1; i < mix.size(); ++i)
                mix[i].setCurrentAndTargetValue(0.0f);
        wasBypassed = true;
        return input;
    }

    if (wasBypassed)
    {
        integrator1 = integrator2 = 0.0f;
        lastCutoffOctaves = cutoffOctaves;
        coefficientRamp.setCurrentAndTargetValue(coefficient(cutoffOctaves));
        untilUpdate = coefficientInterval;
        wasBypassed = false;
    }
    else if (--untilUpdate == 0)
    {
        if (cutoffOctaves != lastCutoffOctaves)
        {
            coefficientRamp.setTargetValue(coefficient(cutoffOctaves));
            lastCutoffOctaves = cutoffOctaves;
        }
        untilUpdate = coefficientInterval;
    }

    // TPT state-variable core. The three outputs share the same two integrators.
    const auto g = coefficientRamp.getNextValue();
    const auto high = (input - (g + r) * integrator1 - integrator2) / (1.0f + g * (g + r));
    const auto band = g * high + integrator1;
    const auto low = g * band + integrator2;
    integrator1 = g * high + band;
    integrator2 = g * band + low;

    return dry * input + mix[1].getNextValue() * low + mix[2].getNextValue() * high
         + mix[3].getNextValue() * band * r;
}


std::array<float, 2> VoiceFilter::processStereo(float left, float right, float envelope, float matrixOctaves) noexcept
{
    const auto cutoffOctaves = cutoff.getNextValue() + depth.getNextValue() * envelope + matrixOctaves;
    const auto r = damping.getNextValue();
    const auto dry = mix[0].getNextValue();
    if (dry >= 1.0f && !mix[0].isSmoothing())
    {
        if (!wasBypassed)
            for (size_t i = 1; i < mix.size(); ++i)
                mix[i].setCurrentAndTargetValue(0.0f);
        wasBypassed = true;
        return {left, right};
    }
    if (wasBypassed)
    {
        integrator1 = integrator2 = rightIntegrator1 = rightIntegrator2 = 0.0f;
        lastCutoffOctaves = cutoffOctaves;
        coefficientRamp.setCurrentAndTargetValue(coefficient(cutoffOctaves));
        untilUpdate = coefficientInterval;
        wasBypassed = false;
    }
    else if (--untilUpdate == 0)
    {
        if (cutoffOctaves != lastCutoffOctaves)
        {
            coefficientRamp.setTargetValue(coefficient(cutoffOctaves));
            lastCutoffOctaves = cutoffOctaves;
        }
        untilUpdate = coefficientInterval;
    }

    const auto g = coefficientRamp.getNextValue();
    const auto damped = g + r;
    const auto denominator = 1.0f + g * damped;
    const auto lowWeight = mix[1].getNextValue();
    const auto highWeight = mix[2].getNextValue();
    const auto bandWeight = mix[3].getNextValue();
    const auto lane = [&](float input, float& i1, float& i2)
    {
        const auto high = (input - damped * i1 - i2) / denominator;
        const auto band = g * high + i1;
        const auto low = g * band + i2;
        i1 = g * high + band;
        i2 = g * band + low;
        return dry * input + lowWeight * low + highWeight * high + bandWeight * band * r;
    };
    return {lane(left, integrator1, integrator2), lane(right, rightIntegrator1, rightIntegrator2)};
}
