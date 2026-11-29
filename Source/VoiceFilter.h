#pragma once

#include "ModulationTelemetry.h"
#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

enum class FilterMode { bypass, lowPass, highPass, bandPass };

struct FilterSettings
{
    FilterMode mode = FilterMode::bypass;
    float cutoffHz = 1000.0f;
    float resonance = 0.70710678f;
    float depthOctaves = 0.0f;
};

class VoiceFilter
{
public:
    void start(double sampleRate, const FilterSettings&) noexcept;
    void update(const FilterSettings&) noexcept;
    float process(float input, float envelope, float matrixOctaves = 0.0f) noexcept;
    std::array<float, 2> processStereo(float left, float right, float envelope, float matrixOctaves) noexcept;

    void seedStereo() noexcept { rightIntegrator1 = integrator1; rightIntegrator2 = integrator2; }
    bool stereoSettled() const noexcept
    {
        return wasBypassed || (std::abs(integrator1 - rightIntegrator1) < 1.0e-7f
                            && std::abs(integrator2 - rightIntegrator2) < 1.0e-7f);
    }
    oscira::FilterReading read() const noexcept
    {
        if (wasBypassed) return {};
        return {coefficientRamp.getCurrentValue(), damping.getCurrentValue(),
                {mix[0].getCurrentValue(), mix[1].getCurrentValue(), mix[2].getCurrentValue(), mix[3].getCurrentValue()}, false};
    }

private:
    float coefficient(float cutoffOctaves) const noexcept;

    float rate = 48000.0f;
    float maximumCutoff = 21600.0f;
    float integrator1 = 0.0f;
    float integrator2 = 0.0f;
    float rightIntegrator1 = 0.0f, rightIntegrator2 = 0.0f;
    float lastCutoffOctaves = 0.0f;
    int untilUpdate = 0;
    bool wasBypassed = true;
    juce::LinearSmoothedValue<float> cutoff, damping, depth, coefficientRamp;
    std::array<juce::LinearSmoothedValue<float>, 4> mix;
};
