#include "EqPanel.h"
#include "DarkPrecision.h"
#include <cmath>

namespace
{
using namespace dark;
using namespace dark::theme;
const juce::StringArray types {"Bell", "Low Shelf", "High Shelf", "High Pass", "Low Pass", "Notch"};
constexpr std::array<Parameters::EqControl, 3> eqControlFields {Parameters::eqFrequency, Parameters::eqGain, Parameters::eqQ};
constexpr std::array<const char*, 3> names {"Frequency", "Gain", "Q"};
constexpr double pi = 3.14159265358979323846;

void buttonStyle(juce::TextButton& button, juce::Colour accent)
{
    button.setColour(juce::TextButton::buttonColourId, graphite);
    button.setColour(juce::TextButton::buttonOnColourId, graphite.interpolatedWith(accent, .33f));
    button.setColour(juce::TextButton::textColourOffId, platinum);
    button.setColour(juce::TextButton::textColourOnId, accent);
}

float xFor(juce::Rectangle<float> area, double hz)
{
    return area.getX() + area.getWidth() * static_cast<float>(std::log(hz/20) / std::log(1000.0));
}
float yFor(juce::Rectangle<float> area, double db)
{
    return area.getCentreY() - area.getHeight() * static_cast<float>(db / 36);
}
void put(juce::RangedAudioParameter& p, float value)
{
    const auto normal = p.convertTo0to1(value);
    if (normal != p.getValue()) p.setValueNotifyingHost(normal);
}
}

EqPanel::EqPanel(Parameters& p, oscira::EqResponseMailbox& response, oscira::OutputAnalysis& spectrum)
    : parameters(p), mailbox(response), analysis(spectrum)
{
    setTitle("Interactive Parametric EQ");
    for (size_t i = 0; i < slots.size(); ++i)
    {
        auto& slot = slots[i];
        slot.setTitle("Select EQ Band " + juce::String(i+1));
        slot.onClick = [this, i] { selectBand(i); };
        buttonStyle(slot, amber);
        addAndMakeVisible(slot);
    }

    for (auto* button : {&power, &bandEnable, &reset})
    {
        buttonStyle(*button, amber);
        addAndMakeVisible(*button);
    }
    power.setClickingTogglesState(true);
    bandEnable.setClickingTogglesState(true);
    power.setName(Parameters::eqEnableId);
    powerBinding = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(parameters.state, Parameters::eqEnableId, power);
    reset.onClick = [this] { resetFlat(); };
    spectrumToggle.setToggleState(true, juce::dontSendNotification);
    spectrumToggle.setColour(juce::ToggleButton::textColourId, mint);
    spectrumToggle.onClick = [this] { if (onSpectrumChange) onSpectrumChange(); repaint(); };
    addAndMakeVisible(spectrumToggle);
    type.addItemList(types, 1);
    addAndMakeVisible(type);
    for (size_t i = 0; i < controls.size(); ++i)
    {
        auto& control = controls[i];
        control.setTitle(names[i]);
        control.setSliderStyle(juce::Slider::LinearHorizontal);
        control.setTextBoxStyle(juce::Slider::TextBoxRight, false, 78, 24);
        control.setNumDecimalPlacesToDisplay(i == 2 ? 2 : 1);
        control.setColour(juce::Slider::trackColourId, purple);
        control.setColour(juce::Slider::thumbColourId, purple);
        control.setTextValueSuffix(i == 0 ? " Hz" : i == 1 ? " dB" : "");
        addAndMakeVisible(control);
    }
    selectBand(0);
}

EqPanel::~EqPanel() { finishDrag(); }

juce::RangedAudioParameter& EqPanel::parameter(size_t band, Parameters::EqControl field) const
{
    return *parameters.state.getParameter(Parameters::eqId(band, field));
}

void EqPanel::selectBand(size_t band)
{
    finishDrag();
    selected = band;
    bandBinding.reset();
    typeBinding.reset();
    for (auto& attachment : sliderBindings) attachment.reset();
    const auto* enableId = Parameters::eqId(band, Parameters::eqBandEnabled);
    const auto* typeId = Parameters::eqId(band, Parameters::eqType);
    bandEnable.setName(enableId);
    type.setName(typeId);
    bandBinding = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(parameters.state, enableId, bandEnable);
    typeBinding = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters.state, typeId, type);
    for (size_t i = 0; i < controls.size(); ++i)
    {
        const auto* id = Parameters::eqId(band, eqControlFields[i]);
        controls[i].setName(id);
        sliderBindings[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters.state, id, controls[i]);
    }
    refresh(sampleRate);
}

void EqPanel::resetFlat()
{
    finishDrag();
    const auto resetParameter = [](juce::RangedAudioParameter& p)
    {
        if (p.getValue() == p.getDefaultValue()) return;
        p.beginChangeGesture();
        p.setValueNotifyingHost(p.getDefaultValue());
        p.endChangeGesture();
    };
    resetParameter(*parameters.state.getParameter(Parameters::eqEnableId));
    for (size_t band = 0; band < slots.size(); ++band)
        for (size_t control = 0; control < Parameters::eqControlCount; ++control)
            resetParameter(parameter(band, static_cast<Parameters::EqControl>(control)));
    refresh(sampleRate);
}

void EqPanel::refresh(double rate)
{
    if (rate > 0) sampleRate = rate;
    configured = parameters.readEq();
    if (oscira::EqResponse snapshot; mailbox.read(snapshot))
    {
        frozen = snapshot;
        haveResponse = std::abs(snapshot.sampleRate - sampleRate) < 1;
    }
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const auto& band = configured.bands[i];
        slots[i].setButtonText(juce::String(i+1) + "  " + types[static_cast<int>(band.type)]
                              + (band.enabled ? "  On" : ""));
        slots[i].setColour(juce::TextButton::buttonColourId, i == selected ? graphite.interpolatedWith(purple,.28f) : graphite);
    }
    power.setButtonText(configured.enabled ? "EQ enabled" : "EQ bypassed");
    bandEnable.setButtonText(configured.bands[selected].enabled ? "Band enabled" : "Band disabled");
    controls[1].setEnabled(oscira::eqUsesGain(configured.bands[selected].type));
    controls[2].setEnabled(oscira::eqUsesQ(configured.bands[selected].type));
    repaint();
}

juce::Rectangle<float> EqPanel::graph() const noexcept
{
    return {50.0f, 61.0f, static_cast<float>(getWidth()-101), static_cast<float>(getHeight()-191)};
}

juce::Point<float> EqPanel::node(size_t index) const noexcept
{
    const auto& band = configured.bands[index];
    return {xFor(graph(), band.frequency), yFor(graph(), oscira::eqUsesGain(band.type) ? band.gain : 0)};
}

int EqPanel::hit(juce::Point<float> point) const noexcept
{
    int result = -1;
    float distance = 14;
    for (size_t index = 0; index < slots.size(); ++index)
    {
        const auto candidate = point.getDistanceFrom(node(index));
        if (candidate < distance || (candidate == distance && index == selected))
        {
            distance = candidate;
            result = static_cast<int>(index);
        }
    }
    return result;
}

void EqPanel::mouseDown(const juce::MouseEvent& event)
{
    const auto band = hit(event.position);
    if (band < 0) return;
    selectBand(static_cast<size_t>(band));
    grab = event.position;
    origin = node(selected);
    dragFrequency = &parameter(selected, Parameters::eqFrequency);
    if (oscira::eqUsesGain(configured.bands[selected].type))
        dragGain = &parameter(selected, Parameters::eqGain);
}

void EqPanel::mouseDrag(const juce::MouseEvent& event)
{
    if (!dragFrequency) return;
    const auto area = graph();
    const auto position = origin + event.position - grab;
    if (frequencyGesture || std::abs(event.position.x - grab.x) > .01f)
    {
        if (!frequencyGesture) dragFrequency->beginChangeGesture();
        frequencyGesture = true;
        dragFrequency->setValueNotifyingHost(std::clamp((position.x-area.getX())/area.getWidth(), 0.0f, 1.0f));
    }
    if (dragGain && (gainGesture || std::abs(event.position.y - grab.y) > .01f))
    {
        if (oscira::eqUsesGain(parameters.readEq().bands[selected].type))
        {
            if (!gainGesture) dragGain->beginChangeGesture();
            gainGesture = true;
            put(*dragGain, std::clamp((area.getCentreY()-position.y) * 36/area.getHeight(), -18.0f, 18.0f));
        }
        else
        {
            if (gainGesture) dragGain->endChangeGesture();
            gainGesture = false;
            dragGain = nullptr;
        }
    }
    refresh(sampleRate);
}

void EqPanel::finishDrag()
{
    if (frequencyGesture) dragFrequency->endChangeGesture();
    if (gainGesture) dragGain->endChangeGesture();
    frequencyGesture = gainGesture = false;
    dragFrequency = dragGain = nullptr;
}

void EqPanel::mouseUp(const juce::MouseEvent&) { finishDrag(); }
void EqPanel::parentHierarchyChanged() { if (!isShowing()) finishDrag(); }

void EqPanel::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const auto band = hit(event.position);
    if (band < 0 || !oscira::eqUsesQ(configured.bands[static_cast<size_t>(band)].type)) return;
    selectBand(static_cast<size_t>(band));
    auto& q = parameter(selected, Parameters::eqQ);
    q.beginChangeGesture();
    q.setValueNotifyingHost(std::clamp(q.getValue() + wheel.deltaY * .14f, 0.0f, 1.0f));
    q.endChangeGesture();
    refresh(sampleRate);
}

void EqPanel::resized()
{
    auto top = getLocalBounds().reduced(13, 0).removeFromTop(38);
    power.setBounds(top.removeFromRight(116).withTrimmedTop(8));
    top.removeFromRight(8);
    reset.setBounds(top.removeFromRight(104).withTrimmedTop(8));
    top.removeFromRight(8);
    spectrumToggle.setBounds(top.removeFromRight(162).withTrimmedTop(8));

    auto bottom = getLocalBounds().reduced(14, 0).removeFromBottom(65);
    bandEnable.setBounds(bottom.removeFromLeft(126).withTrimmedTop(21).withHeight(26));
    type.setBounds(bottom.removeFromLeft(147).reduced(8, 0).withTrimmedTop(21).withHeight(26));
    for (auto& control : controls)
        control.setBounds(bottom.removeFromLeft((getWidth()-300)/3).reduced(7, 0).withTrimmedTop(21).withHeight(28));

    auto strip = getLocalBounds().reduced(13, 0).withTrimmedBottom(71).removeFromBottom(36);
    const auto width = strip.getWidth() / int(slots.size());
    for (auto& slot : slots) slot.setBounds(strip.removeFromLeft(width).reduced(3, 1));
}

void EqPanel::paint(juce::Graphics& g)
{
    plate(g, getLocalBounds().toFloat());
    const auto area = graph();
    g.setColour(platinum);
    g.setFont(font(16, false, true));
    g.drawText("Interactive Parametric EQ", 16, 5, 295, 22, juce::Justification::centredLeft);
    g.setColour(steel);
    g.setFont(font(10));
    g.drawText(haveResponse ? "Applied response from the latest audio snapshot"
                            : "Waiting for audio response",
               16, 27, 385, 17, juce::Justification::centredLeft);
    g.drawText("Drag for frequency or gain. Scroll over a node for Q.", 400, 40, 360, 17, juce::Justification::centredLeft);
    for (size_t i = 0; i < controls.size(); ++i)
    {
        const bool parked = i == 1 ? !oscira::eqUsesGain(configured.bands[selected].type)
                          : i == 2 && !oscira::eqUsesQ(configured.bands[selected].type);
        const auto bounds = controls[i].getBounds();
        auto label = juce::String(names[i]);
        if (parked) label += " (parked)";
        g.drawText(label, bounds.getX(), bounds.getY()-16, bounds.getWidth(), 14, juce::Justification::centredLeft);
    }
    if (wantsSpectrum())
    {
        g.setColour(mint);
        g.drawText("dBFS", getWidth()-47, 43, 42, 15, juce::Justification::centredLeft);
    }
    g.setColour(obsidian);
    g.fillRoundedRectangle(area, 3);
    for (const auto hz : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000})
    {
        const auto x = xFor(area, hz);
        g.setColour(titanium);
        g.drawVerticalLine(juce::roundToInt(x), area.getY(), area.getBottom());
        g.setColour(steel);
        const auto label = hz < 1000 ? juce::String(hz) : juce::String(hz/1000) + "k";
        g.drawText(label, juce::roundToInt(x)-15, juce::roundToInt(area.getBottom())+3, 30, 15, juce::Justification::centred);
    }
    for (int db = -18; db <= 18; db += 6)
    {
        const auto y = yFor(area, db);
        g.setColour(db == 0 ? steel.withAlpha(.5f) : titanium);
        g.drawHorizontalLine(juce::roundToInt(y), area.getX(), area.getRight());
        g.setColour(steel);
        g.drawText(juce::String(db) + " dB", 7, juce::roundToInt(y)-8, 39, 16, juce::Justification::centredRight);
        if (wantsSpectrum())
        {
            g.setColour(mint.withAlpha(.8f));
            g.drawText(juce::String(-90+(db+18)*90/36), juce::roundToInt(area.getRight())+8, juce::roundToInt(y)-8,
                       35, 16, juce::Justification::centredLeft);
        }
    }

    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(area.toNearestInt());

    if (wantsSpectrum() && analysis.validSpectrum() && analysis.binHz() > 0)
    {
        juce::Path line;
        for (int i = 0; i <= 250; ++i)
        {
            const auto fraction = double(i)/250;
            const auto hz = 20 * std::pow(1000.0, fraction);
            const auto bin = std::min(analysis.spectrum.size()-1, static_cast<size_t>(hz/analysis.binHz()));
            const auto db = oscira::OutputAnalysis::decibels(analysis.spectrum[bin]);
            const auto point = area.getBottom() - area.getHeight() * std::clamp((db+90)/90, 0.0f, 1.0f);
            const auto x = area.getX()+area.getWidth()*static_cast<float>(fraction);
            if (i == 0) line.startNewSubPath(x, point); else line.lineTo(x, point);
        }
        auto fill = line;
        fill.lineTo(area.getBottomRight());
        fill.lineTo(area.getBottomLeft());
        fill.closeSubPath();
        g.setColour(mint.withAlpha(.13f));
        g.fillPath(fill);
        g.setColour(mint.withAlpha(.67f));
        g.strokePath(line, juce::PathStrokeType(1));
    }

    if (haveResponse)
    {
        std::array<juce::Path, oscira::eqBandCount> paths;
        juce::Path combined;
        for (int i = 0; i <= 450; ++i)
        {
            const auto frac = double(i)/450;
            const auto hz = 20 * std::pow(1000.0, frac);
            if (hz >= sampleRate*.5) break;
            const auto z = std::polar(1.0, -2*pi*hz/sampleRate), z2 = z*z;
            const auto x = xFor(area, hz);
            double total = 0;
            for (size_t j = 0; j < paths.size(); ++j)
            {
                const auto& band = frozen.bands[j];
                const auto db = 20 * std::log10(std::max(1e-9, std::abs(band.response(z,z2))));
                total += db;
                const auto y = yFor(area, std::clamp(db, -36.0, 36.0));
                if (i == 0) paths[j].startNewSubPath(x,y); else paths[j].lineTo(x,y);
            }
            const auto y = yFor(area, std::clamp(total, -36.0, 36.0));
            if (i == 0) combined.startNewSubPath(x,y); else combined.lineTo(x,y);
        }
        for (size_t j = 0; j < paths.size(); ++j)
        {
            g.setColour(j == selected ? purple.withAlpha(.8f) : amber.withAlpha(.28f));
            g.strokePath(paths[j], juce::PathStrokeType(j == selected ? 1.5f : .8f));
        }
        g.setColour(amber);
        g.strokePath(combined, juce::PathStrokeType(2.2f));
    }
    for (size_t index = 0; index <= slots.size(); ++index)
    {
        if (index == selected) continue;
        const auto band = index == slots.size() ? selected : index;
        const auto p = node(band);
        const auto box = juce::Rectangle<float>(22,22).withCentre(p);
        g.setColour(graphite);
        g.fillEllipse(box);
        const auto colour = band == selected ? purple : configured.bands[band].enabled ? amber : steel;
        g.setColour(colour);
        g.drawEllipse(box, band == selected ? 2.0f : 1.0f);
        g.setFont(font(10, true, true));
        g.drawText(juce::String(band+1), box.toNearestInt(), juce::Justification::centred);
    }
}
