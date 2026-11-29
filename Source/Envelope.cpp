#include "Envelope.h"

#include <algorithm>
#include <cmath>

int Envelope::samplesFor(float milliseconds) const noexcept
{
    return std::max(1, static_cast<int>(std::lround(rate * milliseconds * 0.001)));
}

void Envelope::ramp(Stage nextStage, float nextTarget, int samples) noexcept
{
    stage = nextStage;
    target = nextTarget;
    remaining = samples;
    rampStart = value;
    duration = samples;
    increment = (target - value) / static_cast<float>(samples);
}

void Envelope::start(double sampleRate, const EnvelopeSettings& next) noexcept
{
    reset();
    rate = sampleRate;
    settings = next;
    ramp(Stage::attack, 1.0f, samplesFor(settings.attackMs));
}

void Envelope::update(const EnvelopeSettings& next) noexcept
{
    const auto retime = [this](float oldMs, float newMs, float nextTarget)
    {
        if (oldMs == newMs && target == nextTarget)
            return;

        const auto fraction = static_cast<double>(remaining) / samplesFor(oldMs);
        const auto count = std::max(1, static_cast<int>(std::lround(samplesFor(newMs) * fraction)));
        ramp(stage, nextTarget, count);
    };

    switch (stage)
    {
        case Stage::attack: retime(settings.attackMs, next.attackMs, 1.0f); break;
        case Stage::decay: retime(settings.decayMs, next.decayMs, next.sustain); break;
        case Stage::sustain:
            if (next.sustain != settings.sustain)
                ramp(Stage::sustain, next.sustain, samplesFor(10.0f));
            break;
        case Stage::release: retime(settings.releaseMs, next.releaseMs, 0.0f); break;
        case Stage::idle: break;
    }

    settings = next;
}

void Envelope::release() noexcept
{
    if (stage != Stage::idle && stage != Stage::release)
        ramp(Stage::release, 0.0f, samplesFor(settings.releaseMs));
}

void Envelope::reset() noexcept
{
    stage = Stage::idle;
    value = 0.0f;
    remaining = duration = 0;
    rampStart = 0;
}

float Envelope::nextSample() noexcept
{
    if (remaining == 0)
        return value;

    if (--remaining > 0)
    {
        value += increment;
        return value;
    }

    value = target;
    const auto result = value;
    switch (stage)
    {
        case Stage::attack: ramp(Stage::decay, settings.sustain, samplesFor(settings.decayMs)); break;
        case Stage::decay: stage = Stage::sustain; break;
        case Stage::release: reset(); break;
        case Stage::idle:
        case Stage::sustain: break;
    }

    return result;
}
