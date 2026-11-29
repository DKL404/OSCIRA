#pragma once

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

enum class Waveform { sine, saw, square, triangle, count };

struct OscillatorSettings
{
    Waveform waveform = Waveform::sine;
    float octave = 0.0f;
    float semitone = 0.0f;
    float fineCents = 0.0f;
    float level = 0.0f;
};

class Oscillator
{
public:
    static double tunedFrequency(double noteHz, const OscillatorSettings&) noexcept;

    void start(double sampleRate, double noteHz, const OscillatorSettings&) noexcept;
    void update(const OscillatorSettings&) noexcept;
    float nextSample(double pitchMultiplier = 1.0) noexcept;
    double baseIncrement() const noexcept { return increment.getCurrentValue(); }

private:
    float render(Waveform waveform, double step) const noexcept;

    double phase = 0.0;
    double baseHzPerSample = 0.0;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> increment;
    juce::LinearSmoothedValue<float> level;
    std::array<juce::LinearSmoothedValue<float>, static_cast<size_t>(Waveform::count)> waveformMix;
};
