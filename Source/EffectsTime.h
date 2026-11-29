#pragma once

#include "EffectsCommon.h"

namespace stratum::effects
{
class Delay final : public Effect
{
public:
    void prepare(double) override;
    void reset() noexcept override;
    void update(const EffectsSettings&, double) noexcept override;
    void process(AudioSlice) noexcept override;
    float tail() const noexcept { return running ? tailBound : 0.0f; }
    static float seconds(const EffectsSettings::Delay&, double bpm) noexcept;
    static float estimate(float seconds, float feedback) noexcept;

private:
    void sleep() noexcept;

    std::array<Ring, 2> lines;
    Tap tap;
    TailMix mix;
    juce::LinearSmoothedValue<float> feedback, pingPong;
    double rate = 48000.0;
    float requestedSamples = 1.0f, estimateSeconds = 0.0f, tailBound = 0.0f;
    int quiet = 0;
    bool initial = true, running = false;
};

class Reverb final : public Effect
{
public:
    void prepare(double) override;
    void reset() noexcept override;
    void update(const EffectsSettings&, double) noexcept override;
    void process(AudioSlice) noexcept override;
    float tail() const noexcept { return running ? tailBound : 0.0f; }
    static float estimate(float decay) noexcept { return 2.0f * decay + 0.5f; }

private:
    static constexpr size_t size = 8;
    void sleep() noexcept;
    static void diffuse(std::array<float, size>&) noexcept;

    std::array<Ring, size> lines;
    std::array<float, size> filtered {};
    std::array<juce::LinearSmoothedValue<float>, size> feedback;
    Tap room;
    TailMix mix;
    juce::LinearSmoothedValue<float> damping, width;
    double rate = 48000.0;
    float previousSize = -1.0f, previousDecay = -1.0f, previousDamping = -1.0f;
    float estimateSeconds = 0.0f, tailBound = 0.0f, requestedScale = 1.0f;
    int quiet = 0, holdSamples = 1;
    bool initial = true, running = false;
};
}
