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
    SynthVoice(const Parameters::Snapshot& snapshot, const ModulationBlock& block)
        : settings(snapshot), modulationBlock(block) {}

    bool canPlaySound(juce::SynthesiserSound*) override;
    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int) override;
    void stopNote(float velocity, bool allowTailOff) override;
    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}
    void renderNextBlock(juce::AudioBuffer<float>&, int startSample, int numSamples) override;
    void updateSettings(const Parameters::Snapshot& previous) noexcept;

private:
    void updateModulation(const ModulationValues&) noexcept;

    const Parameters::Snapshot& settings;
    const ModulationBlock& modulationBlock;
    std::array<juce::LinearSmoothedValue<double>, 2> pitchRatios;
    juce::LinearSmoothedValue<float> cutoffModulation, gainModulation;
    ModulationValues lastModulation;
    bool firstModulationSample = true;
    std::array<Oscillator, Parameters::oscillatorCount> oscillators;
    VoiceFilter filter;
    Envelope amplitude, modulation;
    float velocityGain = 0.0f;
};
