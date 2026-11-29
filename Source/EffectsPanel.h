#pragma once

#include "Parameters.h"

class EffectsPanel final : public juce::Component
{
public:
    explicit EffectsPanel(Parameters&);
    void resized() override;

private:
    struct Control
    {
        void configure(juce::Component&, Parameters&, Parameters::EffectControl, const char* labelText);
        void layout(juce::Rectangle<int>);
        juce::Label label;
        juce::Slider slider;
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> choiceAttachment;
    };

    struct Section final : juce::Component
    {
        using Row = std::pair<Parameters::EffectControl, const char*>;
        void configure(Parameters&, const char* title, Parameters::EffectControl enable, std::initializer_list<Row>);
        void paint(juce::Graphics&) override;
        void resized() override;

        juce::String title;
        juce::TextButton toggle { "Enable" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
        std::array<Control, 6> controls;
        size_t count = 0;
    };

    std::array<Section, 4> sections;
};
