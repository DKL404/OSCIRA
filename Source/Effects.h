#pragma once

#include "ParametricEq.h"
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

namespace oscira { class AnalysisCapture; }

struct EffectsSettings
{
    struct Distortion
    {
        bool enabled = false;
        float driveDb = 6.0f, tone = 0.65f, mix = 0.35f, outputDb = 0.0f;
        bool bitcrush = false, preHp = false, postLp = false;
        int bits = 8;
        float crushRate = 12000, preHz = 80, postHz = 12000;
    } distortion;
    struct Chorus { bool enabled = false; float rate = 0.35f, depthMs = 3.0f, width = 0.7f, mix = 0.30f; } chorus;
    struct Delay
    {
        bool enabled = false;
        float timeMs = 350.0f, feedback = 0.35f;
        bool pingPong = false, sync = false;
        int division = 6;
        float mix = 0.30f;
    } delay;
    struct Reverb { bool enabled = false; float size = 0.5f, decay = 2.5f, damping = 0.5f, width = 0.8f, mix = 0.25f; } reverb;
    oscira::EqSettings eq;
};

class EffectsRack
{
public:
    static constexpr int precisionLatency = 49;
    explicit EffectsRack(bool precision = false);
    ~EffectsRack();

    void prepare(double sampleRate);
    void reset() noexcept;
    void process(juce::AudioBuffer<float>&, const EffectsSettings&, double bpm,
                 oscira::AnalysisCapture* preEq = nullptr, std::uint64_t token = 0) noexcept;
    oscira::EqResponseMailbox& eqResponse() noexcept;

    float tailSeconds() const noexcept { return reportedTail.load(std::memory_order_relaxed); }
    bool hasActiveTails() const noexcept { return tailSeconds() > 0.0f; }
    static float tailEstimate(const EffectsSettings&, double bpm) noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
    std::atomic<float> reportedTail { 0.0f };
};
