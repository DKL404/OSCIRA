#pragma once

#include "Oscillator.h"

struct UnisonSettings
{
    int count = 1;
    float detune = 12, spread = 0.7f, blend = 1, phase = 0, random = 0;
};

struct AuxiliarySettings
{
    Waveform subWave = Waveform::sine;
    int subOctave = -1;
    float subLevel = 0;
    bool pinkNoise = false;
    float noiseLevel = 0;
};

class VoiceRandom
{
public:
    void seed(std::uint64_t value, std::uint64_t stream) noexcept;
    float next() noexcept;
private:
    std::uint64_t state = 0, increment = 1;
};

class UnisonBank
{
public:
    static constexpr int maximumLayers = 4;
    void start(double rate, double note, const OscillatorSettings&, const UnisonSettings&, std::uint64_t seed) noexcept;
    void update(const OscillatorSettings&, bool oscillatorChanged, const UnisonSettings&) noexcept;
    std::array<float, 2> next(float primary, double pitch, float width) noexcept;
    bool primaryAudible() const noexcept { return centre.getCurrentValue() != 0 || centre.isSmoothing(); }
    bool active() const noexcept { return activeSlots != 0 || centre.isSmoothing() || centre.getCurrentValue() != 1; }
    bool stereo() const noexcept { return activeSlots != 0 && (spread.getCurrentValue() > 0 || spread.isSmoothing()); }

private:
    struct Layer
    {
        Oscillator oscillator;
        juce::LinearSmoothedValue<float> weight, position;
        float target = 0;
        float lastPosition = 3, lastDetune = -1, lastSpread = -1;
        float ratio = 1, left = 1, right = 1;
        bool active = false, retiring = false;
    };
    void configure(const OscillatorSettings&, const UnisonSettings&, bool immediate) noexcept;
    std::array<Layer, maximumLayers> layers;
    juce::LinearSmoothedValue<float> centre, detune, spread;
    VoiceRandom random;
    double rate = 0, note = 0;
    int count = 1;
    unsigned activeSlots = 0, retiringSlots = 0;
};

class VoiceAuxiliary
{
public:
    void prepare(double);
    void start(double note, const AuxiliarySettings&, std::uint64_t seed) noexcept;
    void update(const AuxiliarySettings&) noexcept;
    bool active() const noexcept;
    float next() noexcept;

private:
    static constexpr size_t poleCount = 8;
    double rate = 48000, frequency = 0;
    std::array<float, poleCount> gains {}, poles {}, pink {};
    float dcPole = 0, whiteDc = 0, pinkDc = 0, pinkGain = 1;
    VoiceRandom random;
    Oscillator sub;
    AuxiliarySettings current;
    juce::LinearSmoothedValue<float> subLevel, noiseLevel, type;
};
