#include "EffectsPanel.h"
#include "DarkPrecision.h"

namespace
{
using namespace dark;
using namespace dark::theme;
}

void EffectsPanel::Control::configure(juce::Component& parent, Parameters& parameters,
                                      const char* id, const char* labelText)
{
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
        controls[index++].configure(*this, parameters, Parameters::id(row.first), row.second);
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

EffectsPanel::EffectsPanel(Parameters& state, oscira::EqResponseMailbox& response, oscira::OutputAnalysis& analysis)
    : parameters(state), eq(state, response, analysis)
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
    addAndMakeVisible(rack);
    addAndMakeVisible(advanced);
    addAndMakeVisible(eqButton);
    addChildComponent(eq);
    rack.onClick = [this] { selectSubview(Subview::rack); };
    advanced.onClick = [this] { selectSubview(Subview::distortion); };
    eqButton.onClick = [this] { selectSubview(Subview::eq); };
    eq.onSpectrumChange = [this] { if (onSubviewChange) onSubviewChange(); };
    constexpr const char* labels[] {"Algorithm", "Bit depth", "Crush rate", "Pre high-pass", "Pre cutoff",
                                   "Post low-pass", "Post cutoff"};
    for (size_t i = 0; i < extra.size(); ++i)
    {
        auto& c = extra[i];
        c.configure(*this, parameters, Parameters::id(static_cast<P::DistortionControl>(i)), labels[i]);
        // Change callbacks are additional listeners so JUCE attachments retain gesture ownership.
        c.slider.onValueChange = [this] { refresh(); };
        c.box.onChange = [this] { refresh(); };
    }
    selectSubview(Subview::rack);
}

void EffectsPanel::resized()
{
    const auto half = (getWidth() - 12) / 2;
    rack.setBounds(0, 0, 82, 23);
    advanced.setBounds(88, 0, 118, 23);
    eqButton.setBounds(212, 0, 70, 23);
    eq.setBounds(getLocalBounds().withTrimmedTop(30));
    if (subview == Subview::distortion)
    {
        sections[0].setBounds(0, 30, half, 192);
        for (size_t i = 0; i < extra.size(); ++i)
            extra[i].layout({13, 223 + static_cast<int>(i) * 30, half - 26, 25});
    }
    else
    {
        sections[0].setBounds(0, 30, half, 173);
        sections[1].setBounds(half + 12, 30, half, 173);
        sections[2].setBounds(0, 211, half, 243);
        sections[3].setBounds(half + 12, 211, half, 243);
    }
}


void EffectsPanel::selectSubview(Subview view)
{
    eq.finishDrag();
    subview = view;
    const bool enabled = view == Subview::distortion;
    sections[0].setVisible(view != Subview::eq);
    for (size_t i = 1; i < sections.size(); ++i) sections[i].setVisible(view == Subview::rack);
    eq.setVisible(view == Subview::eq);
    for (auto& c : extra)
    {
        c.label.setVisible(enabled);
        c.box.setVisible(enabled && c.choiceAttachment != nullptr);
        c.slider.setVisible(enabled && c.sliderAttachment != nullptr);
    }
    rack.setColour(juce::TextButton::buttonColourId, view == Subview::rack ? graphite.interpolatedWith(amber, .25f) : graphite);
    eqButton.setColour(juce::TextButton::buttonColourId, view == Subview::eq ? graphite.interpolatedWith(amber, .25f) : graphite);
    advanced.setColour(juce::TextButton::buttonColourId, enabled ? graphite.interpolatedWith(amber, .25f) : graphite);
    resized();
    refresh();
    if (onSubviewChange) onSubviewChange();
}

void EffectsPanel::refresh()
{
    if (subview == Subview::distortion) repaint();
    if (subview == Subview::eq) eq.refresh(sampleRate);
}

void EffectsPanel::setPreviewSampleRate(double rate)
{
    if (sampleRate == rate) return;
    sampleRate = rate;
    refresh();
}

void EffectsPanel::paint(juce::Graphics& g)
{
    if (subview != Subview::distortion) return;
    const auto d = parameters.readEffects().distortion;
    const auto half = (getWidth() - 12) / 2;
    auto pane = getLocalBounds().withTrimmedLeft(half + 12).withTrimmedTop(30);
    plate(g, pane.toFloat());
    g.setFont(font(15, false, true));
    g.setColour(amber);
    g.drawText(d.bitcrush ? "AMPLITUDE QUANTISATION" : "STATIC TRANSFER", pane.reduced(18, 10).removeFromTop(22), juce::Justification::centredLeft);
    const auto gain = juce::Decibels::decibelsToGain(d.driveDb);
    const auto level = static_cast<float>((1 << (d.bits - 1)) - 1);
    const auto curve = [&](float x)
    {
        return d.bitcrush ? std::round(std::clamp(x * gain, -1.0f, 1.0f) * level) / level : std::tanh(x * gain);
    };
    auto plot = pane.reduced(18, 0).withTrimmedTop(49).removeFromTop(142);
    auto wave = pane.reduced(18, 0).withTrimmedTop(239).removeFromTop(104);
    for (auto area : {plot, wave})
    {
        g.setColour(obsidian);
        g.fillRect(area);
        g.setColour(titanium);
        g.drawHorizontalLine(area.getCentreY(), float(area.getX()), float(area.getRight()));
    }
    juce::Path graph, waveform;
    const auto effective = sampleRate > 0 ? std::min<double>(sampleRate, d.crushRate) : d.crushRate;
    const auto displayHolds = juce::jlimit(2, 60, juce::roundToInt(effective / 400));
    for (int i = 0; i <= 240; ++i)
    {
        const auto p = i / 240.0f;
        const auto t = d.bitcrush ? std::floor(p * displayHolds) / displayHolds : p;
        const auto go = [i, p](juce::Path& path, juce::Rectangle<int> area, float value)
        {
            const auto x = area.getX() + area.getWidth() * p;
            const auto y = area.getCentreY() - 0.45f * area.getHeight() * value;
            if (i == 0) path.startNewSubPath(x, y);
            else path.lineTo(x, y);
        };
        go(graph, plot, curve(2 * p - 1));
        go(waveform, wave, curve(.72f * std::sin(juce::MathConstants<float>::twoPi * t * 2)));
    }
    g.setColour(amber.withAlpha(d.enabled ? 1.0f : .52f));
    g.strokePath(graph, juce::PathStrokeType(1.7f));
    g.strokePath(waveform, juce::PathStrokeType(1.7f));
    g.setColour(steel);
    g.setFont(font(12));
    g.drawText("Static core at configured drive  |  Output -1 to +1", plot.translated(0, plot.getHeight()).withHeight(21), juce::Justification::centredLeft);
    g.drawText("ILLUSTRATIVE WAVEFORM  /  " + juce::String(d.bitcrush ? "SAMPLE AND HOLD" : "STATIC CORE"),
               wave.translated(0, -24).withHeight(22), juce::Justification::centredLeft);
    const auto caption = d.bitcrush ? "Clock " + juce::String(d.crushRate, 0) + " Hz configured  /  "
        + (sampleRate > 0 ? juce::String(effective, 0) + " Hz effective" : "session rate unavailable")
        : "Crush controls are parked in Soft Clip.";
    g.drawText(caption, wave.translated(0, wave.getHeight() + 5).withHeight(21), juce::Justification::centredLeft);
}
