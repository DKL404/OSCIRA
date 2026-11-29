#pragma once

#include "Lfo.h"

enum class ModSource { off, lfo1, lfo2, amplitudeEnvelope, filterEnvelope, count };
enum class ModDestination { off, cutoff, oscillatorAPitch, oscillatorBPitch, amplitude, count };

struct ModRoute
{
    ModSource source = ModSource::off;
    ModDestination destination = ModDestination::off;
    float amount = 0.0f;
};

struct ModulationSettings
{
    static constexpr size_t lfoCount = 2;
    static constexpr size_t routeCount = 4;
    std::array<LfoSettings, lfoCount> lfos;
    std::array<ModRoute, routeCount> routes;
};

struct ModulationValues
{
    float cutoffOctaves = 0.0f;
    float pitchA = 0.0f;
    float pitchB = 0.0f;
    float gain = 1.0f;
};

class ModulationFrame
{
public:
    static constexpr auto destinationCount = static_cast<size_t>(ModDestination::count) - 1;
    using Targets = std::array<float, destinationCount>;

    ModulationValues evaluate(float amplitudeEnvelope, float filterEnvelope) const noexcept;

    Targets shared {}, amplitudeWeights {}, filterWeights {};
    bool active = false;
};

class ModulationBlock
{
public:
    static constexpr int capacity = 256;
    const ModulationFrame& at(int sample) const noexcept;
    bool isTick(int sample) const noexcept;
    void arm(oscira::ModulationReading* reading, int count) noexcept
    {
        pending = reading;
        lastSample = count - 1;
        sampleToObserve = -1;
    }
    bool observe(int sample) const noexcept { return sample == sampleToObserve; }
    std::uint64_t observedSample() const noexcept { return pending->sample; }
    std::uint64_t observedStream() const noexcept { return pending->stream; }
    bool observed() const noexcept { return sampleToObserve >= 0; }

private:
    friend class ModulationEngine;
    oscira::ModulationReading* pending = nullptr;
    int lastSample = -1, sampleToObserve = -1;
    int start = 0;
    int phase = 0;
    std::array<ModulationFrame, capacity / Lfo::interval + 1> frames {};
};

class ModulationEngine
{
public:
    void prepare(double sampleRate) noexcept;
    void beginBlock(const ModulationSettings&, double hostBpm, bool observe = false) noexcept;
    void render(ModulationBlock&, int start, int count) noexcept;
    double tempo() const noexcept { return bpm; }

private:
    ModulationFrame tick(oscira::ModulationReading*) noexcept;
    std::array<ModRoute, ModulationSettings::routeCount> observedRoutes {};
    static constexpr auto sourceCount = static_cast<size_t>(ModSource::count) - 1;
    std::array<Lfo, ModulationSettings::lfoCount> lfos;
    std::array<std::array<juce::LinearSmoothedValue<float>, ModulationFrame::destinationCount>, sourceCount> weights;
    ModulationFrame currentFrame;
    int phase = 0;
    double bpm = 120.0;
    bool initialised = false;
};

// JUCE owns MIDI timing. Only the voice-render stage is divided into bounded slices.
class ModulatedSynthesiser final : public juce::Synthesiser
{
public:
    ModulationEngine engine;
    ModulationBlock block;

private:
    using juce::Synthesiser::renderVoices;
    void renderVoices(juce::AudioBuffer<float>&, int start, int count) override;
};
