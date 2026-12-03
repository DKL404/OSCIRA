#include "PluginEditor.h"
#include "AnalysisPanel.h"
#include "PluginProcessor.h"
#include "DarkPrecision.h"
#include "EffectsPanel.h"
#include "ModulationPanel.h"
#include "PresetBrowser.h"
#include "SynthesisPanel.h"

namespace
{
using namespace dark;
using namespace dark::theme;
constexpr std::array macroNames { "Character", "Movement", "Brightness", "Space", "Width", "Texture", "Attack", "Release" };

juce::Colour categoryColor(const juce::String& id)
{
    if (id.startsWith("fx.")) return amber;
    if (id.startsWith("lfo") || id.startsWith("route")) return purple;
    return mint;
}

void buttonStyle(juce::TextButton& button, juce::Colour active = mint)
{
    button.setColour(juce::TextButton::buttonColourId, graphite);
    button.setColour(juce::TextButton::buttonOnColourId, titanium);
    button.setColour(juce::TextButton::textColourOffId, platinum);
    button.setColour(juce::TextButton::textColourOnId, active);
}

juce::String nativeValue(const juce::RangedAudioParameter& parameter, double value)
{
    auto text = juce::String(value, 3).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    const auto unit = parameter.getLabel();
    return text + (unit.isEmpty() || unit == "%" ? unit : " " + unit);
}

class MacroPanel final : public juce::Component, private juce::ListBoxModel
{
public:
    MacroPanel(PatchState& state, StratumProcessor& processor) : parameters(processor.parameters), patch(state)
    {
        for (auto* parameter : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
                if (PatchState::isMacroTarget(*ranged))
                    allowed.push_back(ranged);
        std::sort(allowed.begin(), allowed.end(), [](const auto* a, const auto* b)
        {
            return a->getName(128).compareIgnoreCase(b->getName(128)) < 0;
        });
        for (size_t i = 0; i < allowed.size(); ++i)
            target.addItem(allowed[i]->getName(128), static_cast<int>(i) + 1);
        target.setTitle("Assignable parameter");
        target.setTextWhenNothingSelected("Choose a target");
        target.onChange = [this] { refreshRange(); };
        for (auto* slider : { &minimum, &maximum })
        {
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 108, 24);
        }
        minimum.setTitle("Mapping start");
        maximum.setTitle("Mapping end");
        assign.onClick = [this]
        {
            if (const auto* parameter = selection())
            {
                const auto start = parameter->convertTo0to1(static_cast<float>(minimum.getValue()));
                const auto end = parameter->convertTo0to1(static_cast<float>(maximum.getValue()));
                if (!patch.assign(index, parameter->getParameterID(), start, end))
                    return report("This parameter belongs to another macro, or this macro is full.");
                refresh();
                report("Assignment saved. Parameter values are unchanged.");
                if (onEdit) onEdit();
            }
        };
        remove.onClick = [this]
        {
            if (const auto* parameter = selection())
            {
                patch.remove(index, parameter->getParameterID());
                refresh();
                report("Assignment removed. Parameter values are unchanged.");
                if (onEdit) onEdit();
            }
        };
        list.setRowHeight(32);
        list.setTitle("Current macro assignments");
        list.setColour(juce::ListBox::backgroundColourId, obsidian);
        list.setColour(juce::ListBox::outlineColourId, titanium);
        list.setOutlineThickness(1);
        message.setColour(juce::Label::textColourId, steel);
        for (auto* item : std::array<juce::Component*, 7>{ &target, &minimum, &maximum, &assign, &remove, &list, &message })
            addAndMakeVisible(*item);
    }

    ~MacroPanel() override { list.setModel(nullptr); }
    std::function<void()> onEdit;

    void open(size_t selected)
    {
        index = selected;
        report({});
        list.deselectAllRows();
        target.setSelectedId(0, juce::dontSendNotification);
        refresh();
        if (!rows.empty())
            list.selectRow(0);
    }

    void paint(juce::Graphics& g) override
    {
        plate(g, getLocalBounds().toFloat());
        print(g, "Assign " + juce::String(macroNames[index]), { 16, 9, 280, 29 }, 17.0f);
        print(g, "Target", { 16, 47, 104, 27 }, 13.0f, steel);
        print(g, "Start", { 16, 83, 104, 27 }, 13.0f, steel);
        print(g, "End", { 16, 119, 104, 27 }, 13.0f, steel);
        print(g, "Assigned targets", { 16, 205, 230, 25 }, 14.0f);
        print(g, "0% macro position", { getWidth() - 335, 207, 144, 22 }, 12.0f, steel);
        print(g, "100% macro position", { getWidth() - 178, 207, 160, 22 }, 12.0f, steel);
        if (rows.empty())
        {
            g.setColour(obsidian);
            g.fillRect(list.getBounds());
            print(g, "No targets. Choose a parameter above and select Add / Update.",
                  { 27, 238, getWidth() - 54, 30 }, 13.0f, steel);
        }
    }

    void resized() override
    {
        target.setBounds(128, 47, getWidth() - 146, 27);
        minimum.setBounds(128, 83, getWidth() - 146, 27);
        maximum.setBounds(128, 119, getWidth() - 146, 27);
        assign.setBounds(16, 160, 149, 28);
        remove.setBounds(174, 160, 105, 28);
        message.setBounds(293, 160, getWidth() - 310, 28);
        list.setBounds(16, 233, getWidth() - 32, getHeight() - 249);
    }

private:
    void report(const juce::String& text) { message.setText(text, juce::dontSendNotification); }

    int getNumRows() override { return static_cast<int>(rows.size()); }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, getNumRows())) return;
        const auto& item = rows[static_cast<size_t>(row)];
        g.fillAll(selected ? titanium : row % 2 == 0 ? obsidian : graphite);
        auto name = item.parameter->getName(128);
        if (item.target.id.startsWith("fx.eq.band"))
        {
            const auto eq = parameters.readEq();
            for (size_t band = 0; band < eq.bands.size(); ++band)
            {
                const auto type = eq.bands[band].type;
                const bool unusedGain = item.target.id == Parameters::eqId(band, Parameters::eqGain) && !oscira::eqUsesGain(type);
                const bool unusedQ = item.target.id == Parameters::eqId(band, Parameters::eqQ) && !oscira::eqUsesQ(type);
                if (unusedGain || unusedQ) name += " (parked)";
            }
        }
        print(g, name, { 12, 0, width - 330, height }, 14.0f, categoryColor(item.target.id));
        print(g, nativeValue(*item.parameter, item.parameter->convertFrom0to1(item.target.minimum)),
              { width - 319, 0, 140, height }, 13.0f, platinum, true);
        print(g, nativeValue(*item.parameter, item.parameter->convertFrom0to1(item.target.maximum)),
              { width - 162, 0, 140, height }, 13.0f, platinum, true);
    }

    void selectedRowsChanged(int row) override
    {
        if (!juce::isPositiveAndBelow(row, getNumRows())) return;
        const auto found = std::find(allowed.begin(), allowed.end(), rows[static_cast<size_t>(row)].parameter);
        if (found != allowed.end())
            target.setSelectedItemIndex(static_cast<int>(std::distance(allowed.begin(), found)), juce::sendNotificationSync);
    }

    juce::RangedAudioParameter* selection() const
    {
        const auto i = target.getSelectedItemIndex();
        return juce::isPositiveAndBelow(i, static_cast<int>(allowed.size())) ? allowed[static_cast<size_t>(i)] : nullptr;
    }

    void refreshRange()
    {
        const auto* parameter = selection();
        minimum.setEnabled(parameter != nullptr);
        maximum.setEnabled(parameter != nullptr);
        assign.setEnabled(parameter != nullptr);
        if (parameter == nullptr)
        {
            remove.setEnabled(false);
            return;
        }
        const auto metadata = patch.get();
        const auto& targets = metadata.macros[index].targets;
        const auto found = std::find_if(targets.begin(), targets.end(),
            [&](const auto& item) { return item.id == parameter->getParameterID(); });

        const auto& range = parameter->getNormalisableRange();
        for (auto* slider : { &minimum, &maximum })
        {
            slider->setRange(range.start, range.end, range.interval);
            slider->textFromValueFunction = [parameter](double value) { return nativeValue(*parameter, value); };
            slider->valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        }
        minimum.setValue(parameter->convertFrom0to1(found == targets.end() ? 0.0f : found->minimum),
                         juce::dontSendNotification);
        maximum.setValue(parameter->convertFrom0to1(found == targets.end() ? 1.0f : found->maximum),
                         juce::dontSendNotification);
        minimum.updateText();
        maximum.updateText();
        remove.setEnabled(found != targets.end());
        assign.setEnabled(true);
    }

    void refresh()
    {
        const auto metadata = patch.get();
        rows.clear();
        for (const auto& item : metadata.macros[index].targets)
            for (auto* parameter : allowed)
                if (parameter->getParameterID() == item.id)
                    rows.push_back({ parameter, item });
        list.setVisible(!rows.empty());
        list.updateContent();
        list.repaint();
        refreshRange();
        repaint();
    }

    struct Row { juce::RangedAudioParameter* parameter; MacroTarget target; };
    Parameters& parameters;
    PatchState& patch;
    size_t index = 0;
    std::vector<juce::RangedAudioParameter*> allowed;
    std::vector<Row> rows;
    juce::ComboBox target;
    juce::Slider minimum, maximum;
    juce::TextButton assign { "Add / Update" }, remove { "Remove" };
    juce::Label message;
    juce::ListBox list { "Macro assignments", this };
};

class MacroStrip final : public juce::Component
{
public:
    MacroStrip(PatchState& state, Parameters& parameters) : patch(state), parameterState(parameters)
    {
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            auto& choice = labels[i];
            auto& knob = knobs[i];
            choice.setButtonText("Assign (0)");
            choice.setTitle("Assign " + juce::String(macroNames[i]));
            choice.onClick = [this, i] { if (onAssign) onAssign(i); };
            buttonStyle(choice, steel);
            addAndMakeVisible(choice);
            knob.setName("macro." + juce::String(static_cast<int>(i + 1)));
            knob.setTitle(macroNames[i]);
            knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setWantsKeyboardFocus(true);
            knob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 20);
            knob.setRange(0.0, 100.0, 0.1);
            knob.setTextValueSuffix("%");
            knob.setDoubleClickReturnValue(true, 0.0);
            knob.onDragStart = [this, i] { open[i] = true; patch.macroGesture(i, true); };
            knob.onDragEnd = [this, i] { close(i); };
            knob.onValueChange = [this, i] { patch.applyMacro(i, static_cast<float>(knobs[i].getValue() * 0.01), open[i]); };
            addAndMakeVisible(knob);
        }
    }

    ~MacroStrip() override { for (size_t i = 0; i < knobs.size(); ++i) close(i); }

    void refresh(const PatchMetadata& metadata)
    {
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            if (open[i]) continue;
            const auto& macro = metadata.macros[i];
            knobs[i].setValue(static_cast<double>(macro.value) * 100.0, juce::dontSendNotification);
            auto accent = steel;
            if (!macro.targets.empty())
            {
                accent = categoryColor(macro.targets.front().id);
                for (const auto& item : macro.targets)
                    if (categoryColor(item.id) != accent) { accent = steel; break; }
            }
            if (knobs[i].findColour(juce::Slider::rotarySliderFillColourId) != accent)
                knobs[i].setColour(juce::Slider::rotarySliderFillColourId, accent);
            labels[i].setButtonText("Assign (" + juce::String(static_cast<int>(macro.targets.size())) + ")");
            labels[i].setToggleState(!macro.targets.empty(), juce::dontSendNotification);
            labels[i].setColour(juce::TextButton::textColourOnId, accent);
            juce::StringArray targets;
            for (const auto& item : macro.targets)
                if (const auto* parameter = parameterState.state.getParameter(item.id))
                    targets.add(parameter->getName(128));
            const auto hint = targets.isEmpty() ? "Unassigned. Choose a target." : "Assigned: " + targets.joinIntoString(", ");
            labels[i].setTooltip(hint);
            knobs[i].setTooltip(hint);
        }
    }

    void resized() override
    {
        constexpr auto columns = 8;
        const auto rowHeight = getHeight() - 23;
        const auto width = (getWidth() - 24) / columns;
        for (int i = 0; i < 8; ++i)
        {
            const auto x = 12 + (i % columns) * width;
            labels[static_cast<size_t>(i)].setBounds(x + 18, 22 + rowHeight - 20, width - 36, 20);
            knobs[static_cast<size_t>(i)].setBounds(x + 2, 37, width - 4, rowHeight - 35);
        }
    }

    void paint(juce::Graphics& g) override
    {
        plate(g, getLocalBounds().toFloat());
        print(g, "Performance", { 15, 2, 120, 20 }, 12.0f);
        const auto width = (getWidth() - 24) / 8;
        for (int i = 0; i < 8; ++i)
            print(g, macroNames[static_cast<size_t>(i)], { 12 + i * width, 21, width, 16 }, 13.0f,
                  platinum, false, juce::Justification::centred);
    }

    std::function<void(size_t)> onAssign;

private:
    void close(size_t i) { if (open[i]) { open[i] = false; patch.macroGesture(i, false); } }
    PatchState& patch;
    Parameters& parameterState;
    std::array<juce::TextButton, 8> labels;
    std::array<PrecisionSlider, 8> knobs;
    std::array<bool, 8> open {};
};

class DesignCanvas final : public juce::Component
{
public:
    void paint(juce::Graphics& g) override { if (draw) draw(g); }
    std::function<void(juce::Graphics&)> draw;
};

enum class Page { synthesis, modulation, effects, browser, mapping, live };
}

struct StratumEditor::Content final : private juce::MultiTimer
{
    Content(StratumEditor& view, StratumProcessor& processor, juce::File directory)
        : owner(view), synth(processor), macros(processor.patch, processor.parameters), synthesis(processor.parameters),
          modulation(processor.parameters), effects(processor.parameters, processor.eqResponse(), analysis),
          browser(processor.patch, std::move(directory)), mapping(processor.patch, processor)
    {
        owner.setLookAndFeel(&look);
        canvas.setName("STRATUM reference canvas");
        canvas.setSize(1120, 740);
        canvas.draw = [this](juce::Graphics& g) { draw(g); };
        owner.addAndMakeVisible(canvas);
        canvas.addAndMakeVisible(pages);
        canvas.addAndMakeVisible(macros);
        canvas.addAndMakeVisible(compactMeter);
        live.onSourceChange = [this] { updateWaveformDemand(); };
        effects.onSubviewChange = [this] { updateWaveformDemand(); };
        for (auto* button : std::array<juce::TextButton*, 11>{
                 &previous, &next, &browserButton, &favorite, &save, &saveAs, &synthTab, &modTab, &fxTab, &liveTab, &preset })
        {
            buttonStyle(*button);
            canvas.addAndMakeVisible(*button);
        }
        buttonStyle(modTab, purple);
        buttonStyle(fxTab, amber);
        preset.setColour(juce::TextButton::buttonColourId, obsidian);
        previous.setTitle("Previous preset");
        next.setTitle("Next preset");
        favorite.setTitle("Toggle preset favourite");
        previous.onClick = [this] { browser.navigate(-1); };
        next.onClick = [this] { browser.navigate(1); };
        const auto openBrowser = [this] { browser.open(false); show(Page::browser); };
        preset.onClick = openBrowser;
        browserButton.onClick = openBrowser;
        favorite.onClick = [this] { browser.favorite(); };
        save.onClick = [this] { browser.save(); };
        saveAs.onClick = [this] { browser.open(true); show(Page::browser); };
        browser.onSaveAs = saveAs.onClick;
        browser.onPatchChange = [this] { refresh(); };
        macros.onAssign = [this](size_t i) { mapping.open(i); show(Page::mapping); refresh(); };
        mapping.onEdit = [this] { refresh(); };
        synthTab.onClick = [this] { show(Page::synthesis); };
        modTab.onClick = [this] { show(Page::modulation); };
        fxTab.onClick = [this] { show(Page::effects); };
        liveTab.onClick = [this] { show(Page::live); };
        category.setJustificationType(juce::Justification::centredRight);
        category.setFont(font(12.0f, true));
        category.setColour(juce::Label::textColourId, steel);
        canvas.addAndMakeVisible(category);
        owner.sendLookAndFeelChange();
        show(Page::synthesis);
        refresh();
        startTimer(patchTimer, 200);
    }

    ~Content() override
    {
        stopTimer(patchTimer);
        stopTimer(monitorTimer);
        synth.analysisCapture().select(oscira::MonitorSource::off);
        synth.eqResponse().setActive(false);
        synth.finalOutputMeter().setActive(false);
        synth.modulationTelemetry().setView(oscira::ModulationTelemetry::View::none);
        if (activePage != nullptr) pages.removeChildComponent(activePage);
        owner.setLookAndFeel(nullptr);
    }

    void show(Page nextPage)
    {
        if ((page == Page::live) != (nextPage == Page::live)) analysis.clearPlots();
        page = nextPage;
        updateWaveformDemand();
        updateTelemetryDemand();
        juce::Component* item = &synthesis;
        if (page == Page::modulation) item = &modulation;
        if (page == Page::effects) item = &effects;
        if (page == Page::browser) item = &browser;
        if (page == Page::mapping) item = &mapping;
        if (page == Page::live) item = &live;
        if (activePage != item)
        {
            if (activePage != nullptr) pages.removeChildComponent(activePage);
            activePage = item;
            pages.addAndMakeVisible(item);
            item->sendLookAndFeelChange();
        }
        if (page == Page::synthesis) synthesis.setPreviewSampleRate(synth.getPreviewSampleRate());
        if (page == Page::effects) effects.setPreviewSampleRate(synth.getPreviewSampleRate());
        synthTab.setToggleState(page == Page::synthesis, juce::dontSendNotification);
        modTab.setToggleState(page == Page::modulation, juce::dontSendNotification);
        fxTab.setToggleState(page == Page::effects, juce::dontSendNotification);
        liveTab.setToggleState(page == Page::live, juce::dontSendNotification);
        browserButton.setToggleState(page == Page::browser, juce::dontSendNotification);
        layout();
    }

    void layout()
    {
        constexpr auto width = 1120;
        auto header = juce::Rectangle<int>(24, 17, width - 48, 30);
        header.removeFromLeft(270);
        previous.setBounds(header.removeFromLeft(28));
        header.removeFromLeft(4);
        preset.setBounds(header.removeFromLeft(juce::jlimit(100, 210, header.getWidth() - 266)));
        header.removeFromLeft(4);
        next.setBounds(header.removeFromLeft(28));
        header.removeFromLeft(6);
        browserButton.setBounds(header.removeFromLeft(65));
        header.removeFromLeft(6);
        favorite.setBounds(header.removeFromLeft(31));
        saveAs.setBounds(header.removeFromRight(66));
        header.removeFromRight(6);
        save.setBounds(header.removeFromRight(52));

        synthTab.setBounds(24, 63, 115, 33);
        modTab.setBounds(145, 63, 115, 33);
        fxTab.setBounds(266, 63, 92, 33);
        liveTab.setBounds(364, 63, 80, 33);
        compactMeter.setBounds(600, 63, 258, 33);
        category.setBounds(width - 246, 63, 222, 33);

        macros.setBounds(24, 109, width - 48, 129);
        pages.setBounds(24, 252, width - 48, 455);
        if (activePage != nullptr)
            activePage->setBounds(pages.getLocalBounds());
        fit();
    }

    void fit()
    {
        const auto w = static_cast<float>(owner.getWidth());
        const auto h = static_cast<float>(owner.getHeight());
        if (w <= 0.0f || h <= 0.0f) return;
        const auto factor = std::min(w / 1120.0f, h / 740.0f);
        canvas.setTransform(juce::AffineTransform::scale(factor)
            .translated((w - 1120.0f * factor) * 0.5f, (h - 740.0f * factor) * 0.5f));
    }

    void draw(juce::Graphics& g)
    {
        g.fillAll(obsidian);
        g.setGradientFill(juce::ColourGradient(graphite.brighter(0.09f), 24.0f, 0.0f, obsidian, 1010.0f, 100.0f, false));
        g.fillRect(0, 0, canvas.getWidth(), 100);
        if (logo != nullptr)
            logo->drawWithin(g, { 24.0f, 14.0f, 34.0f, 34.0f }, juce::RectanglePlacement::centred, 1.0f);
        juce::GlyphArrangement wordmark;
        const bool precision = synth.getLatencySamples() == EffectsRack::precisionLatency;
        if (precision)
            wordmark.addLineOfText(font(17.0f, false, true).withExtraKerningFactor(0.06f), "OSCIRA Precision", 65.0f, 29.0f);
        else
            wordmark.addLineOfText(font(24.0f, false, true).withExtraKerningFactor(0.18f), "OSCIRA", 65.0f, 41.0f);
        g.setColour(platinum);
        wordmark.draw(g);
        const auto rate = synth.getPreviewSampleRate();
        const auto latency = juce::String(EffectsRack::precisionLatency) + " samples"
            + (rate > 0 ? " / " + juce::String(1000.0 * EffectsRack::precisionLatency / rate, 2) + " ms" : juce::String());
        g.setColour(steel);
        g.setFont(font(10.0f, true));
        if (precision)
            g.drawText("EXPERIMENTAL   " + latency, 65, 35, 245, 17, juce::Justification::centredLeft);
        g.setColour(titanium);
        g.drawHorizontalLine(59, 24, static_cast<float>(canvas.getWidth() - 24));
        g.drawHorizontalLine(98, 24, static_cast<float>(canvas.getWidth() - 24));
    }

    void updateTelemetryDemand()
    {
        using View = oscira::ModulationTelemetry::View;
        const auto requested = !monitoring ? View::none : page == Page::synthesis ? View::synthesis
                                            : page == Page::modulation ? View::modulation : View::none;
        auto& telemetry = synth.modulationTelemetry();
        if (telemetry.requested() == requested) return;
        telemetry.setView(requested);
        synthesis.showTelemetry(nullptr);
        modulation.showTelemetry(nullptr);
        lastReading = 0;
    }

    void updateWaveformDemand()
    {
        auto& capture = synth.analysisCapture();
        const bool showingEq = monitoring && page == Page::effects && effects.isEqOpen();
        synth.eqResponse().setActive(showingEq);
        const auto requested = monitoring && page == Page::live ? live.selectedSource()
            : showingEq && effects.eqSpectrumRequested() ? oscira::MonitorSource::preEq : oscira::MonitorSource::off;
        if (oscira::AnalysisCapture::source(capture.token()) == requested) return;
        capture.select(requested);
        analysis.suspend();
    }

    void updateVisibility()
    {
        const auto showing = owner.isShowing();
        if (showing == monitoring) return;
        monitoring = showing;
        updateTelemetryDemand();
        updateWaveformDemand();
        synth.finalOutputMeter().setActive(monitoring);
        finalMeter.suspend();
        if (monitoring)
        {
            lastTick = juce::Time::getMillisecondCounterHiRes();
            startTimer(monitorTimer, 33);
        }
        else
            stopTimer(monitorTimer);
    }

private:
    enum { patchTimer = 1, monitorTimer };
    void timerCallback(int timer) override
    {
        updateVisibility();
        if (timer == patchTimer) { refresh(); canvas.repaint(65, 35, 245, 17); return; }
        if (!monitoring) return;
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto elapsed = (now - lastTick) / 1000.0;
        finalMeter.drain(synth.finalOutputMeter(), elapsed);
        if (page == Page::effects)
        {
            effects.setPreviewSampleRate(synth.getPreviewSampleRate());
            if (effects.eqSpectrumRequested())
                analysis.drain(synth.analysisCapture(), elapsed, true, false);
            effects.refreshEq(synth.getPreviewSampleRate());
        }
        if (page == Page::live)
        {
            live.setAvailable(synth.analysisCapture().available());
            analysis.drain(synth.analysisCapture(), elapsed, true, live.selectedSource() != oscira::MonitorSource::finalOutput);
        }
        lastTick = now;
        if (page == Page::synthesis || page == Page::modulation)
        {
            auto& queue = synth.modulationTelemetry();
            oscira::ModulationReading reading;
            const auto deliver = [&](const oscira::ModulationReading* data)
            {
                if (page == Page::synthesis) synthesis.showTelemetry(data);
                else modulation.showTelemetry(data);
            };
            const auto stream = queue.stream();
            if (stream != telemetryStream)
            {
                telemetryStream = stream;
                lastReading = 0;
                deliver(nullptr);
            }
            if (queue.latest(reading) && reading.stream == queue.stream())
            {
                lastReading = now;
                deliver(&reading);
            }
            else if (lastReading > 0 && now - lastReading > 300)
            {
                lastReading = 0;
                deliver(nullptr);
            }
        }
        compactMeter.repaint();
        if (page == Page::live) live.repaint();
    }
    void refresh()
    {
        const auto state = synth.patch.get();
        macros.refresh(state);
        const auto dirty = state.baseline != synth.patch.fingerprint(state);
        preset.setButtonText(state.name + (dirty ? " *" : ""));
        category.setText(state.category, juce::dontSendNotification);
        favorite.setButtonText(juce::String::charToString(browser.currentIsFavorite() ? 0x2605 : 0x2606));
        favorite.setEnabled(state.id.isNotEmpty());
        if (page == Page::synthesis)
        {
            synthesis.setPreviewSampleRate(synth.getPreviewSampleRate());
            synthesis.showAssignments(synth.parameters.read().matrix);
        }
    }

    StratumEditor& owner;
    StratumProcessor& synth;
    PrecisionLook look;
    std::unique_ptr<juce::Drawable> logo = juce::Drawable::createFromImageData(
        StratumFonts::OsciraPhaseCut_svg, StratumFonts::OsciraPhaseCut_svgSize);
    MacroStrip macros;
    SynthesisPanel synthesis;
    ModulationPanel modulation;
    oscira::OutputAnalysis analysis;
    EffectsPanel effects;
    PresetBrowser browser;
    MacroPanel mapping;
    oscira::FinalMeterAnalysis finalMeter;
    oscira::CompactOutputMeter compactMeter { finalMeter, synth.finalOutputMeter() };
    oscira::AnalysisPanel live { analysis, finalMeter, synth.analysisCapture(), synth.finalOutputMeter() };
    double lastTick = 0, lastReading = 0;
    std::uint64_t telemetryStream = 0;
    bool monitoring = false;
    DesignCanvas canvas;
    juce::Component pages;
    juce::Component* activePage = nullptr;
    juce::TooltipWindow tooltips { &owner, 550 };
    juce::TextButton previous { "<" }, next { ">" }, browserButton { "Browser" }, favorite,
        save { "Save" }, saveAs { "Save As" }, synthTab { "Synthesis" }, modTab { "Modulation" },
        fxTab { "Effects" }, liveTab { "Live" }, preset;
    juce::Label category;
    Page page = Page::synthesis;
};

StratumEditor::StratumEditor(StratumProcessor& p) : StratumEditor(p, PresetLibrary::defaultLocation()) {}

StratumEditor::StratumEditor(StratumProcessor& p, juce::File directory)
    : AudioProcessorEditor(p), content(std::make_unique<Content>(*this, p, std::move(directory)))
{
    setResizable(true, true);
    setResizeLimits(840, 555, 1568, 1036);
    getConstrainer()->setFixedAspectRatio(1120.0 / 740.0);
    setSize(1120, 740);
    content->updateVisibility();
}

StratumEditor::~StratumEditor() = default;
void StratumEditor::paint(juce::Graphics& g) { g.fillAll(dark::theme::obsidian); }
void StratumEditor::resized() { if (content) content->fit(); }
void StratumEditor::visibilityChanged() { if (content) content->updateVisibility(); }
void StratumEditor::parentHierarchyChanged() { if (content) content->updateVisibility(); }
