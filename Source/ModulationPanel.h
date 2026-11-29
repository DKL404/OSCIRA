#pragma once

#include "Parameters.h"
#include "ExpandedChoice.h"

class ModulationPanel final : public juce::Component
{
public:
    explicit ModulationPanel(Parameters&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void showTelemetry(const oscira::ModulationReading*);

private:
    struct Selector
    {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
        void connect(juce::Component&, Parameters&, const char* id);
    };

    struct Control
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        void connect(juce::Component&, Parameters&, const char* id);
    };

    struct LfoControls
    {
        Selector waveform, clock, division;
        Control rate, depth, phase;
    };

    struct RouteControls
    {
        Selector source, destination;
        Control amount;
        std::unique_ptr<ExpandedChoice> binding;
    };

    Parameters& parameterState;
    std::optional<oscira::ModulationReading> telemetry;
    std::array<LfoControls, ModulationSettings::lfoCount> lfos;
    std::array<RouteControls, ModulationSettings::routeCount> routes;
};
