#pragma once

#include "ModulationTelemetry.h"

struct EnvelopeSettings
{
    float attackMs = 5.0f;
    float decayMs = 100.0f;
    float sustain = 1.0f;
    float releaseMs = 30.0f;
};

class Envelope
{
public:
    void start(double sampleRate, const EnvelopeSettings&) noexcept;
    void update(const EnvelopeSettings&) noexcept;
    void release() noexcept;
    void reset() noexcept;
    float nextSample() noexcept;
    bool isIdle() const noexcept { return stage == Stage::idle; }

    oscira::EnvelopeReading read() const noexcept { return {stage, value, rampStart, target, remaining, duration}; }

private:
    using Stage = oscira::EnvelopeReading::Stage;
    int samplesFor(float milliseconds) const noexcept;
    void ramp(Stage, float target, int samples) noexcept;

    EnvelopeSettings settings;
    Stage stage = Stage::idle;
    double rate = 48000.0;
    float value = 0.0f;
    float target = 0.0f;
    float increment = 0.0f;
    float rampStart = 0;
    int remaining = 0, duration = 0;
};
