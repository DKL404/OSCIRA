#include "EffectsPanel.h"
#include "DarkPrecision.h"

namespace
{
using namespace dark;
using namespace dark::theme;
}

void EffectsPanel::Control::configure(juce::Component& parent, Parameters& parameters,
                                      Parameters::EffectControl control, const char* labelText)
{
    const auto* id = Parameters::id(control);
    const auto* parameter = parameters.state.getParameter(id);
    label.setText(labelText, juce::dontSendNotification);
    label.setColour(juce::Label::textColourId, steel);
    parent.addAndMakeVisible(label);

    if (const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(parameter))
    {
        box.addItemList(choice->choices, 1);
        box.setTitle(parameter->getName(64));
        box.setName(id);
        box.setColour(juce::ComboBox::backgroundColourId, graphite);
        box.setColour(juce::ComboBox::outlineColourId, steel.withAlpha(0.35f));
        box.setColour(juce::ComboBox::arrowColourId, amber);
        box.setColour(juce::ComboBox::textColourId, platinum);
        choiceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters.state, id, box);
        parent.addAndMakeVisible(box);
        return;
    }

    slider.setTitle(parameter->getName(64));
    slider.setName(id);
    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 65, 25);
    slider.setColour(juce::Slider::trackColourId, amber.withAlpha(0.55f));
    slider.setColour(juce::Slider::thumbColourId, amber);
    slider.setColour(juce::Slider::backgroundColourId, graphite);
    slider.setColour(juce::Slider::textBoxTextColourId, platinum);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, graphite);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    sliderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters.state, id, slider);
    slider.setTextValueSuffix(" " + parameter->getLabel());
    parent.addAndMakeVisible(slider);
}

void EffectsPanel::Control::layout(juce::Rectangle<int> area)
{
    label.setBounds(area.removeFromLeft(102));
    if (choiceAttachment)
        box.setBounds(area);
    else
        slider.setBounds(area);
}

void EffectsPanel::Section::configure(Parameters& parameters, const char* name, Parameters::EffectControl enable,
                                     std::initializer_list<Row> rows)
{
    title = name;
    const auto* id = Parameters::id(enable);
    toggle.setTitle(parameters.state.getParameter(id)->getName(64));
    toggle.setName(id);
    toggle.setClickingTogglesState(true);
    toggle.setColour(juce::TextButton::buttonColourId, graphite);
    toggle.setColour(juce::TextButton::buttonOnColourId, amber);
    toggle.setColour(juce::TextButton::textColourOffId, platinum);
    toggle.setColour(juce::TextButton::textColourOnId, graphite);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(parameters.state, id, toggle);
    toggle.onStateChange = [this] { toggle.setButtonText(toggle.getToggleState() ? "Enabled" : "Bypassed"); };
    toggle.onStateChange();
    addAndMakeVisible(toggle);

    count = rows.size();
    size_t index = 0;
    for (const auto& row : rows)
        controls[index++].configure(*this, parameters, row.first, row.second);
}

void EffectsPanel::Section::paint(juce::Graphics& g)
{
    plate(g, getLocalBounds().toFloat());
    g.setColour(amber);
    g.setFont(font(15.0f, false, true));
    g.drawText(title, 15, 12, 170, 28, juce::Justification::centredLeft);
}

void EffectsPanel::Section::resized()
{
    toggle.setBounds(getWidth() - 98, 12, 83, 27);
    auto area = getLocalBounds().reduced(13, 0).withTrimmedTop(53);
    for (size_t i = 0; i < count; ++i)
        controls[i].layout(area.removeFromTop(32).withHeight(26));
}

EffectsPanel::EffectsPanel(Parameters& parameters)
{
    using P = Parameters;
    sections[0].configure(parameters, "DISTORTION", P::distortionEnabled,
        { { P::distortionDrive, "Drive" }, { P::distortionTone, "Tone" },
          { P::distortionMix, "Wet / Dry" }, { P::distortionOutput, "Output" } });
    sections[1].configure(parameters, "CHORUS", P::chorusEnabled,
        { { P::chorusRate, "Rate" }, { P::chorusDepth, "Depth" },
          { P::chorusWidth, "Stereo width" }, { P::chorusMix, "Wet / Dry" } });
    sections[2].configure(parameters, "DELAY", P::delayEnabled,
        { { P::delayTime, "Free time" }, { P::delayFeedback, "Feedback" }, { P::delayMode, "Mode" },
          { P::delayClock, "Clock" }, { P::delayDivision, "Beat division" }, { P::delayMix, "Wet / Dry" } });
    sections[3].configure(parameters, "REVERB", P::reverbEnabled,
        { { P::reverbSize, "Room size" }, { P::reverbDecay, "Decay" }, { P::reverbDamping, "Damping" },
          { P::reverbWidth, "Stereo width" }, { P::reverbMix, "Wet / Dry" } });

    for (auto& section : sections)
        addAndMakeVisible(section);
}

void EffectsPanel::resized()
{
    const auto half = (getWidth() - 12) / 2;
    sections[0].setBounds(0, 0, half, 193);
    sections[1].setBounds(half + 12, 0, half, 193);
    sections[2].setBounds(0, 205, half, 249);
    sections[3].setBounds(half + 12, 205, half, 249);
}
