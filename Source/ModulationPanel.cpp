#include "ModulationPanel.h"
#include "DarkPrecision.h"

namespace
{
using namespace dark;
using namespace dark::theme;

juce::Rectangle<int> lfoPanel(int index, int width)
{
    const auto half = (width - 12) / 2;
    return { index * (half + 12), 0, half, 243 };
}
juce::Rectangle<int> matrixPanel(int width) { return { 0, 255, width, 197 }; }
void label(juce::Graphics& graphics, const juce::String& value, juce::Rectangle<int> bounds)
{
    graphics.drawText(value, bounds, juce::Justification::centredLeft);
}
}

void ModulationPanel::Selector::connect(juce::Component& parent, Parameters& parameters, const char* id)
{
    const auto* choice = static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(id));
    box.addItemList(choice->choices, 1);
    box.setTitle(choice->getName(64));
    box.setName(id);
    box.setColour(juce::ComboBox::backgroundColourId, graphite);
    box.setColour(juce::ComboBox::outlineColourId, steel.withAlpha(0.35f));
    box.setColour(juce::ComboBox::arrowColourId, purple);
    box.setColour(juce::ComboBox::textColourId, platinum);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters.state, id, box);
    parent.addAndMakeVisible(box);
}

void ModulationPanel::Control::connect(juce::Component& parent, Parameters& parameters, const char* id)
{
    const auto* parameter = parameters.state.getParameter(id);
    slider.setTitle(parameter->getName(64));
    slider.setName(id);
    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 25);
    slider.setColour(juce::Slider::trackColourId, purple.withAlpha(0.6f));
    slider.setColour(juce::Slider::thumbColourId, purple);
    slider.setColour(juce::Slider::backgroundColourId, graphite);
    slider.setColour(juce::Slider::textBoxTextColourId, platinum);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, graphite);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters.state, id, slider);
    slider.setTextValueSuffix(" " + parameter->getLabel());
    parent.addAndMakeVisible(slider);
}

ModulationPanel::ModulationPanel(Parameters& parameters) : parameterState(parameters)
{
    for (size_t i = 0; i < lfos.size(); ++i)
    {
        auto& lfo = lfos[i];
        lfo.waveform.connect(*this, parameters, Parameters::id(i, Parameters::lfoWave));
        lfo.clock.connect(*this, parameters, Parameters::id(i, Parameters::lfoSync));
        lfo.division.connect(*this, parameters, Parameters::id(i, Parameters::lfoDivision));
        lfo.rate.connect(*this, parameters, Parameters::id(i, Parameters::lfoRate));
        lfo.depth.connect(*this, parameters, Parameters::id(i, Parameters::lfoDepth));
        lfo.phase.connect(*this, parameters, Parameters::id(i, Parameters::lfoPhase));
        lfo.waveform.box.onChange = [this] { repaint(); };
        lfo.clock.box.onChange = [this, i]
        {
            auto& controls = lfos[i];
            const auto synced = controls.clock.box.getSelectedId() == 2;
            controls.rate.slider.setEnabled(!synced);
            controls.division.box.setEnabled(synced);
        };
        lfo.clock.box.onChange();
    }

    for (size_t i = 0; i < routes.size(); ++i)
    {
        auto& route = routes[i];
        route.source.connect(*this, parameters, Parameters::id(i, Parameters::routeSource));
        auto& legacy = *static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(Parameters::id(i, Parameters::routeDestination)));
        auto& expanded = *static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(Parameters::expandedRouteId(i)));
        route.destination.box.setName(Parameters::id(i, Parameters::routeDestination));
        route.binding = std::make_unique<ExpandedChoice>(route.destination.box, legacy, expanded);
        route.binding->onChanged = [this] { repaint(0, 255, getWidth(), 197); };
        addAndMakeVisible(route.destination.box);
        route.amount.connect(*this, parameters, Parameters::id(i, Parameters::routeAmount));
    }
}

void ModulationPanel::showTelemetry(const oscira::ModulationReading* reading)
{
    if (!reading && !telemetry) return;
    if (reading) telemetry = *reading; else telemetry.reset();
    repaint(0, 0, getWidth(), 102);
    repaint(0, 255, getWidth(), 197);
}

void ModulationPanel::paint(juce::Graphics& g)
{
    for (int index = 0; index < static_cast<int>(lfos.size()); ++index)
    {
        const auto bounds = lfoPanel(index, getWidth());
        const auto x = bounds.getX() + 14;
        g.setColour(graphite);
        plate(g, bounds.toFloat());
        g.setColour(purple);
        g.setFont(font(15.0f, false, true));
        label(g, "LFO " + juce::String(index + 1), { x, 5, 90, 26 });

        const juce::Rectangle<float> graph { static_cast<float>(x), 31.0f, static_cast<float>(bounds.getWidth() - 28), 70.0f };
        g.setColour(graphite);
        g.fillRoundedRectangle(graph, 5.0f);
        g.setColour(steel.withAlpha(0.3f));
        g.drawHorizontalLine(66, graph.getX() + 8.0f, graph.getRight() - 8.0f);
        const auto waveform = static_cast<LfoWaveform>(juce::jmax(0, lfos[static_cast<size_t>(index)].waveform.box.getSelectedId() - 1));
        const auto* live = telemetry ? &telemetry->lfos[static_cast<size_t>(index)] : nullptr;
        const auto evaluate = [&](double phase)
        {
            if (!live) return Lfo::shape(waveform, phase);
            float output = 0;
            for (size_t wave = 0; wave < live->blend.size(); ++wave)
                if (live->blend[wave] > 0)
                    output += live->blend[wave] * Lfo::shape(static_cast<LfoWaveform>(wave), phase, live->edge);
            return output * live->depth;
        };
        juce::Path path;
        for (int i = 0; i <= 128; ++i)
        {
            const auto phase = i / 129.0;
            const auto y = 66.0f - 24.0f * evaluate(phase);
            const auto pointX = graph.getX() + 8.0f + static_cast<float>(i) * (graph.getWidth() - 16.0f) / 128.0f;
            if (i == 0)
                path.startNewSubPath(pointX, y);
            else
                path.lineTo(pointX, y);
        }
        const auto colour = live && live->routed ? purple : purple.withAlpha(0.53f);
        g.setColour(colour);
        g.strokePath(path, juce::PathStrokeType(1.8f));
        juce::String caption = "Waiting for telemetry";
        if (live)
        {
            const auto output = live->routed ? live->output : evaluate(live->phase);
            const auto marker = graph.getX() + 8.0f + static_cast<float>(live->phase) * (graph.getWidth() - 16.0f);
            const auto y = 66.0f - 24.0f * output;
            g.setColour(colour.withMultipliedAlpha(0.68f));
            g.drawVerticalLine(juce::roundToInt(marker), graph.getY() + 4, graph.getBottom() - 4);
            g.setColour(colour);
            g.fillEllipse(marker - 3, y - 3, 6, 6);
            caption = juce::String(live->routed ? (live->synced ? "Sync" : "Free") : "Unrouted Preview")
                      + " / " + juce::String(live->hz, 2) + " Hz / " + juce::String(output, 2);
        }
        print(g, caption, {x + 95, 5, bounds.getWidth() - 126, 25}, 13, colour, true, juce::Justification::centredRight);

        g.setColour(steel);
        g.setFont(font(12.0f));
        constexpr const char* labels[] { "Waveform", "Clock", "Beat division", "Free rate (Hz)", "Global depth (%)", "Phase (deg)" };
        for (int row = 0; row < 6; ++row)
            label(g, labels[row], { x, 103 + row * 22, 106, 21 });
    }

    plate(g, matrixPanel(getWidth()).toFloat());
    g.setColour(purple);
    g.setFont(font(15.0f, false, true));
    label(g, "MODULATION MATRIX", { 15, 263, 260, 26 });
    g.setColour(steel);
    g.setFont(font(12.0f));
    const auto part = (getWidth() - 46) / 3;
    label(g, "Source", { 34, 292, part, 22 });
    label(g, "Destination", { 34 + part, 292, part, 22 });
    label(g, "Route amount (signed %)", {34 + part * 2, 292, part - 94, 22});
    const auto x = 34 + part * 3 - 84;
    label(g, "Activity", {x, 292, 80, 22});
    const auto oscillators = parameterState.read().oscillators;
    for (int row = 0; row < 4; ++row)
    {
        const auto y = 315 + row * 31;
        label(g, juce::String(row + 1), {13, y, 20, 27});
        const auto destination = routes[static_cast<size_t>(row)].destination.box.getSelectedId() - 1;
        const auto firstPulse = static_cast<int>(ModDestination::oscillatorAPulse);
        if (destination >= firstPulse && destination < static_cast<int>(ModDestination::count)
            && oscillators[static_cast<size_t>(destination - firstPulse)].expanded != ExpandedWave::pulse)
        {
            print(g, "Inactive", {x, y, 76, 27}, 12, steel, true);
            continue;
        }
        if (!telemetry) continue;
        const auto& entry = telemetry->routes[static_cast<size_t>(row)];
        if (!entry.active) continue;
        const auto& ui = routes[static_cast<size_t>(row)];
        if (ui.source.box.getSelectedId() != entry.source + 1 || ui.destination.box.getSelectedId() != entry.destination + 1
            || ui.amount.slider.getValue() == 0) continue;
        if (entry.follower || (entry.voiceRequired && telemetry->voice.note < 0))
        {
            print(g, entry.follower ? "Linked" : "Idle", {x, y, 76, 27}, 12, steel, true);
            continue;
        }
        const auto cy = static_cast<float>(y + (entry.shared ? 22 : 13));
        const auto mid = static_cast<float>(x + 35);
        const auto span = juce::jlimit(-1.0f, 1.0f, entry.contribution / (entry.shared ? 4.0f : 1.0f)) * 35;
        g.setColour(steel.withAlpha(0.5f));
        g.drawLine(mid - 35, cy, mid + 35, cy);
        g.drawLine(mid, cy - 3, mid, cy + 3);
        g.setColour(purple);
        g.drawLine(mid, cy, mid + span, cy, 2);
        g.fillEllipse(mid + span - 2, cy - 2, 4, 4);
        if (entry.shared) print(g, "Shared", {x, y, 76, 18}, 12, purple, true);
    }
}

void ModulationPanel::resized()
{
    for (size_t i = 0; i < lfos.size(); ++i)
    {
        auto& lfo = lfos[i];
        const auto panelBounds = lfoPanel(static_cast<int>(i), getWidth());
        const auto x = panelBounds.getX() + 123;
        const auto width = panelBounds.getWidth() - 138;
        lfo.waveform.box.setBounds(x, 103, width, 21);
        lfo.clock.box.setBounds(x, 125, width, 21);
        lfo.division.box.setBounds(x, 147, width, 21);
        lfo.rate.slider.setBounds(x, 169, width, 21);
        lfo.depth.slider.setBounds(x, 191, width, 21);
        lfo.phase.slider.setBounds(x, 213, width, 21);
    }

    for (size_t i = 0; i < routes.size(); ++i)
    {
        auto& route = routes[i];
        const auto y = 315 + static_cast<int>(i) * 31;
        const auto part = (getWidth() - 46) / 3;
        route.source.box.setBounds(34, y, part - 12, 27);
        route.destination.box.setBounds(34 + part, y, part - 12, 27);
        route.amount.slider.setBounds(34 + part * 2, y, part - 95, 27);
    }
}
