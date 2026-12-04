#pragma once

#include "SynthVoice.h"
#include "PatchState.h"
#include "AnalysisCapture.h"
#include "FinalMeter.h"

class StratumProcessor final : public juce::AudioProcessor
{
public:
    explicit StratumProcessor(bool precision = false);
    StratumProcessor(bool precision, std::uint64_t seed);

    void prepareToPlay(double sampleRate, int maximumBlockSize) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    const juce::String getName() const override { return precisionContract ? "OSCIRA Precision" : "Oscira"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    double getPreviewSampleRate() const noexcept { return previewSampleRate.load(std::memory_order_relaxed); }
    oscira::EqResponseMailbox& eqResponse() noexcept { return effects.eqResponse(); }
    oscira::AnalysisCapture& analysisCapture() noexcept { return *capture; }
    oscira::FinalMeter& finalOutputMeter() noexcept { return finalMeter; }
    oscira::ModulationTelemetry& modulationTelemetry() noexcept { return telemetry; }
    Parameters parameters;
    PatchState patch { parameters };

private:
    void renderBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&, bool hostMuted);
    const bool precisionContract;
    bool bypassed = false;
    std::atomic<double> previewSampleRate { 0.0 };
    Parameters::Snapshot settings {};
    std::array<SynthVoice*, 8> voices {};
    std::uint64_t voiceTriggers = 0;
    ModulatedSynthesiser synthesiser;
    oscira::ModulationTelemetry telemetry;
    oscira::FinalMeter finalMeter;
    EffectsRack effects;
    std::unique_ptr<oscira::AnalysisCapture> capture = std::make_unique<oscira::AnalysisCapture>();
};
