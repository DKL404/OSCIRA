#pragma once

#include "Parameters.h"
#include "OutputAnalysis.h"

class EqPanel final : public juce::Component
{
public:
    EqPanel(Parameters&, oscira::EqResponseMailbox&, oscira::OutputAnalysis&);
    ~EqPanel() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void refresh(double sampleRate);
    bool wantsSpectrum() const noexcept { return spectrumToggle.getToggleState(); }
    std::function<void()> onSpectrumChange;
    void finishDrag();

private:
    void selectBand(size_t);
    void resetFlat();
    juce::Rectangle<float> graph() const noexcept;
    juce::Point<float> node(size_t) const noexcept;
    int hit(juce::Point<float>) const noexcept;
    juce::RangedAudioParameter& parameter(size_t, Parameters::EqControl) const;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void parentHierarchyChanged() override;

    Parameters& parameters;
    oscira::EqResponseMailbox& mailbox;
    oscira::OutputAnalysis& analysis;
    oscira::EqSettings configured;
    oscira::EqResponse frozen;
    double sampleRate = 48000;
    bool haveResponse = false;
    size_t selected = 0;
    juce::RangedAudioParameter* dragFrequency = nullptr;
    juce::RangedAudioParameter* dragGain = nullptr;
    juce::Point<float> grab, origin;
    bool frequencyGesture = false, gainGesture = false;
    std::array<juce::TextButton, oscira::eqBandCount> slots;
    juce::TextButton power {"EQ enabled"}, bandEnable {"Band enabled"}, reset {"Reset to flat"};
    juce::ToggleButton spectrumToggle {"Pre-EQ spectrum"};
    juce::ComboBox type;
    std::array<juce::Slider, 3> controls;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerBinding, bandBinding;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeBinding;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 3> sliderBindings;
};
