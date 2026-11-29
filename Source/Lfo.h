#pragma once

#include "ModulationTelemetry.h"
#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

enum class LfoWaveform { sine, triangle, saw, square, count };

struct LfoSettings
{
    LfoWaveform waveform = LfoWaveform::sine;
    float rateHz = 1.0f;
    float depth = 1.0f;
    float phaseCycles = 0.0f;
    bool synced = false;
    int division = 6;
};

class Lfo
{
public:
    static constexpr int interval = 8;
    static constexpr int divisionCount = 15;
    static float shape(LfoWaveform, double phase, double edgeWidth = 0.0) noexcept;
    static double divisionBeats(int division) noexcept;

    void prepare(double sampleRate) noexcept;
    void update(const LfoSettings&, double bpm) noexcept;
    float tick(bool audible, oscira::LfoReading* reading = nullptr) noexcept;

private:
    double controlRate = 6000.0;
    double phase = 0.0;
    bool initialised = false;
    bool synced = false;
    int previousDivision = 6;
    double previousBpm = 120.0;
    juce::LinearSmoothedValue<double> rate, offset;
    juce::LinearSmoothedValue<float> depth;
    std::array<juce::LinearSmoothedValue<float>, static_cast<size_t>(LfoWaveform::count)> mix;
};
