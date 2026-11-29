#pragma once

#include "Parameters.h"


class SynthSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

class SynthVoice final : public juce::SynthesiserVoice
{
public:
    SynthVoice(const Parameters::Snapshot& snapshot, const ModulationBlock& block, std::uint64_t& triggers, std::uint64_t seed, int index)
        : settings(snapshot), modulationBlock(block), triggerCounter(triggers), instanceSeed(seed), slot(index) {}

    bool canPlaySound(juce::SynthesiserSound*) override;
    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int) override;
    void stopNote(float velocity, bool allowTailOff) override;
    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}
    void renderNextBlock(juce::AudioBuffer<float>&, int startSample, int numSamples) override;
    void updateSettings(const Parameters::Snapshot& previous) noexcept;
    void prepareLayers(double rate) { auxiliary.prepare(rate); }
    bool stereoOscillator(size_t i) const noexcept { return isVoiceActive() && banks[i].stereo(); }
    const oscira::VoiceReading& telemetry() const noexcept { return reading; }

private:
    void updateModulation(const ModulationValues&) noexcept;

    const Parameters::Snapshot& settings;
    const ModulationBlock& modulationBlock;
    std::uint64_t& triggerCounter;
    const std::uint64_t instanceSeed;
    const int slot;
    std::uint64_t generation = 0;
    oscira::VoiceReading reading;
    std::array<juce::LinearSmoothedValue<double>, 2> pitchRatios;
    juce::LinearSmoothedValue<float> cutoffModulation, gainModulation;
    std::array<juce::LinearSmoothedValue<float>, 2> pulseModulation;
    ModulationValues lastModulation;
    bool firstModulationSample = true;
    std::array<Oscillator, Parameters::oscillatorCount> oscillators;
    VoiceFilter filter;
    std::array<UnisonBank, Parameters::oscillatorCount> banks;
    VoiceAuxiliary auxiliary;
    bool processingStereo = false;
    Envelope amplitude, modulation;
    float velocityGain = 0.0f;
};
