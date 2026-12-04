#include "PluginEditor.h"
#include "FilterPreview.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>

namespace
{
void require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void walk(juce::Component& root, const std::function<void(juce::Component&)>& visit)
{
    visit(root);
    for (auto* child : root.getChildren())
        walk(*child, visit);
}

juce::TextButton& button(juce::Component& root, const juce::String& text)
{
    juce::TextButton* result = nullptr;
    walk(root, [&](juce::Component& item)
    {
        if (auto* b = dynamic_cast<juce::TextButton*>(&item))
            if (b->getButtonText() == text) result = b;
    });
    require(result != nullptr && result->onClick != nullptr, "Missing working editor action");
    return *result;
}

struct Gestures final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool start) override { start ? ++begins : ++ends; }
    int begins = 0, ends = 0;
};

void set(StratumProcessor& processor, const char* id, float value)
{
    auto* param = processor.parameters.state.getParameter(id);
    require(param != nullptr, "Fixture parameter ID missing");
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

void checkBindings(StratumEditor& editor, StratumProcessor& synth)
{
    std::set<juce::String> ids;
    for (const auto* tab : { "Synthesis", "Modulation", "Effects" })
    {
        button(editor, tab).onClick();
        walk(editor, [&](juce::Component& item)
        {
            auto* param = synth.parameters.state.getParameter(item.getName());
            if (param == nullptr || item.getName().startsWith("fx.eq.") || item.getName() == "oscA.waveform" || item.getName() == "oscB.waveform"
                || (item.getName().startsWith("route") && item.getName().endsWith(".destination"))) return;
            require(ids.insert(item.getName()).second, "Duplicate parameter binding");
            const auto original = param->getValue();
            Gestures events;
            param->addListener(&events);
            if (auto* slider = dynamic_cast<juce::Slider*>(&item))
            {
                const auto test = param->convertFrom0to1(original > 0.5f ? 0.25f : 0.75f);
                const auto fromHost = param->convertFrom0to1(0.46f);
                param->setValueNotifyingHost(param->convertTo0to1(fromHost));
                require(std::abs(slider->getValue() - fromHost) < 0.005, "Slider missed host automation");
                const juce::Slider::ScopedDragNotification gesture(*slider);
                slider->setValue(test, juce::sendNotificationSync);
                require(std::abs(param->convertFrom0to1(param->getValue()) - test) < 0.005, "Slider missed parameter write");
            }
            else if (auto* combo = dynamic_cast<juce::ComboBox*>(&item))
            {
                param->setValueNotifyingHost(1.0f);
                require(combo->getSelectedItemIndex() == combo->getNumItems() - 1, "ComboBox missed host automation");
                combo->setSelectedItemIndex(0, juce::sendNotificationSync);
                require(param->getValue() == 0.0f, "ComboBox missed parameter write");
            }
            else if (auto* toggle = dynamic_cast<juce::TextButton*>(&item))
            {
                param->setValueNotifyingHost(1.0f);
                require(toggle->getToggleState(), "Toggle missed host automation");
                toggle->setToggleState(false, juce::sendNotificationSync);
                require(param->getValue() == 0.0f, "Toggle missed parameter write");
            }
            else
            {
                throw std::runtime_error("Unknown bound control");
            }
            param->removeListener(&events);
            if (events.begins == 0 || events.begins != events.ends)
                throw std::runtime_error(("Unbalanced or missing automation gesture: " + item.getName()).toStdString());
            param->setValueNotifyingHost(original);
        });
    }
    require(ids.size() == 93, "Editor ordinary attachment count changed");
}

void checkMacroAndPreset(const juce::File& directory)
{
    StratumProcessor synth, restored;
    auto& p = synth.patch;
    require(p.assign(0, "filter.cutoff", 0.8f, 0.2f) && p.assign(0, "fx.reverb.mix", 0.0f, 1.0f), "Could not assign two macro targets");
    require(!p.assign(1, "filter.cutoff", 0.0f, 1.0f) && !p.assign(1, "filter.mode", 0.0f, 1.0f),
            "Duplicate or discrete target accepted");
    auto* cutoff = synth.parameters.state.getParameter("filter.cutoff");
    Gestures event;
    cutoff->addListener(&event);
    p.macroGesture(0, true);
    p.applyMacro(0, 0.25f, true);
    p.applyMacro(0, 0.5f, true);
    p.macroGesture(0, false);
    cutoff->removeListener(&event);
    require(event.begins == 1 && event.ends == 1, "Macro drag gestures were not paired");
    require(std::abs(cutoff->getValue() - 0.5f) < 0.0005f, "Macro inverted range was wrong");
    auto* mix = synth.parameters.state.getParameter("fx.reverb.mix");
    require(std::abs(mix->getValue() - 0.5f) < 0.001f, "Macro second target was not applied");

    cutoff->setValueNotifyingHost(0.31f); // Simulate automation after the macro move.
    const auto recorded = cutoff->getValue();
    PresetLibrary library(directory);
    require(library.scan().empty(), "Expected an isolated empty preset directory");
    require(library.save(p, "Basalt Motion", "Bass", true), "Save As failed");
    const auto savedId = p.get().id;
    require(library.toggleFavorite(savedId) && PresetLibrary(directory).isFavorite(savedId), "Favourite was not persisted");
    require(library.save(p, "Basalt Motion", "Bass", false) && p.get().id == savedId, "Save did not retain identity");
    require(library.save(p, "Mineral Air", "Pad", true) && p.get().id != savedId, "Save As reused identity");
    const auto entries = library.scan();
    require(entries.size() == 2 && entries.front().metadata.name == "Basalt Motion", "Preset library order or category failed");
    require(library.load(restored.patch, entries.front()), "Preset load failed");
    require(restored.patch.get().category == "Bass" && restored.patch.get().macros[0].value == 0.5f, "Portable metadata did not restore");
    require(restored.patch.get().macros[0].targets.size() == 2, "Macro assignments did not restore");
    require(std::abs(restored.parameters.state.getParameter("filter.cutoff")->getValue() - recorded) < 0.00001f,
            "Preset replayed a macro and overwrote the automated value");

    juce::MemoryBlock project;
    synth.getStateInformation(project);
    restored.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
    require(restored.patch.get().id == p.get().id && restored.patch.get().macros[0].targets.size() == 2,
            "Project recall lost preset or macro metadata");
    require(std::abs(restored.parameters.state.getParameter("filter.cutoff")->getValue() - recorded) < 0.00001f,
            "Project recall replayed a macro");

    auto legacy = synth.parameters.state.copyState().createXml();
    juce::AudioProcessor::copyXmlToBinary(*legacy, project);
    restored.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
    require(restored.patch.get().name == "Init" && restored.patch.get().macros[0].targets.empty(),
            "Legacy project retained v0.6 metadata");
    require(std::abs(restored.parameters.state.getParameter("filter.cutoff")->getValue() - recorded) < 0.00001f,
            "Legacy project changed an existing parameter");
    require(directory.getChildFile(savedId + ".stratum").replaceWithText("<STRATUM"), "Could not prepare malformed fixture");
    require(!library.load(restored.patch, entries.front()) && restored.patch.get().name == "Init", "Malformed file replaced the patch");
}

void checkGraph(StratumEditor& editor, StratumProcessor& synth)
{
    button(editor, "Synthesis").onClick();
    juce::Component* graph = nullptr;
    walk(editor, [&](juce::Component& item) { if (item.getName() == "filter.response") graph = &item; });
    require(graph != nullptr, "Filter graph missing");
    auto* cutoff = synth.parameters.state.getParameter("filter.cutoff");
    auto* resonance = synth.parameters.state.getParameter("filter.resonance");
    const auto before = cutoff->getValue();
    Gestures cutoffEvents, resonanceEvents;
    cutoff->addListener(&cutoffEvents);
    resonance->addListener(&resonanceEvents);
    const auto now = juce::Time::getCurrentTime();
    const juce::Point<float> position(200.0f, 73.0f);
    const juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(), position,
        juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        graph, graph, now, position, now, 1, false);
    graph->mouseDown(event);
    graph->mouseUp(event);
    cutoff->removeListener(&cutoffEvents);
    resonance->removeListener(&resonanceEvents);
    require(cutoffEvents.begins == 1 && cutoffEvents.ends == 1 && resonanceEvents.begins == 1
            && resonanceEvents.ends == 1 && std::abs(cutoff->getValue() - before) > 0.01f, "Filter graph did not edit both parameters as gestures");
}

void checkBrowser(StratumEditor& editor, StratumProcessor& synth)
{
    button(editor, "Browser").onClick();
    juce::TextEditor* query = nullptr;
    juce::ComboBox* category = nullptr;
    juce::ListBox* results = nullptr;
    walk(editor, [&](juce::Component& item)
    {
        if (item.getTitle() == "Search preset name or category") query = dynamic_cast<juce::TextEditor*>(&item);
        if (item.getTitle() == "Preset category") category = dynamic_cast<juce::ComboBox*>(&item);
        if (auto* list = dynamic_cast<juce::ListBox*>(&item)) results = list;
    });
    require(query != nullptr && category != nullptr && results != nullptr, "Preset browser controls missing");
    query->setText("Mineral Air");
    query->onTextChange();
    require(results->getListBoxModel()->getNumRows() == 1, "Search did not isolate one preset");
    category->setSelectedId(2, juce::sendNotificationSync); // Bass is the first sorted category.
    require(results->getListBoxModel()->getNumRows() == 0, "Category did not narrow the query");
    category->setSelectedId(1, juce::sendNotificationSync);
    button(editor, "Load").onClick();
    require(synth.patch.get().name == "Mineral Air", "Browser did not load the selected preset");
    button(editor, "Toggle favourite").onClick();
    juce::ToggleButton* favorite = nullptr;
    walk(editor, [&](juce::Component& item)
    {
        if (auto* toggle = dynamic_cast<juce::ToggleButton*>(&item)) favorite = toggle;
    });
    require(favorite != nullptr, "Favourite filter missing");
    favorite->setToggleState(true, juce::sendNotificationSync);
    require(results->getListBoxModel()->getNumRows() == 1, "Favourite filter misplaced the selected preset");
}

void checkFilterPreview()
{
    constexpr double pi = juce::MathConstants<double>::pi;
    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto mode : { FilterMode::bypass, FilterMode::lowPass, FilterMode::highPass, FilterMode::bandPass })
            for (const auto cutoff : { 20.0f, 55.0f, 1200.0f, 20000.0f })
                for (const auto q : { 0.5f, 0.707f, 8.0f })
                {
                    FilterSettings setting { mode, cutoff, q, 0 };
                    VoiceFilter dsp;
                    dsp.start(rate, setting);
                    const auto effective = std::min(static_cast<double>(cutoff), rate * .45);
                    const auto count = static_cast<size_t>(std::ceil(rate * std::max(0.05, 14.0 * q / (pi * effective))));
                    std::vector<float> impulse(count);
                    for (size_t i = 0; i < count; ++i) impulse[i] = dsp.process(i == 0 ? 1.0f : 0.0f, 0.0f);
                    for (const auto hz : { 20.0, effective * .5, effective, effective * 1.1, rate * .45 })
                    {
                        const auto omega = 2.0 * pi * hz / rate;
                        const auto cs = std::cos(omega), sn = std::sin(omega);
                        auto cosine = 1.0, sine = 0.0, real = 0.0, imaginary = 0.0;
                        for (const auto value : impulse)
                        {
                            real += value * cosine;
                            imaginary += value * sine;
                            const auto nextCosine = cosine * cs - sine * sn;
                            sine = sine * cs + cosine * sn;
                            cosine = nextCosine;
                        }
                        const auto predicted = filterPreviewGain(hz, rate, setting);
                        require(std::abs(std::hypot(real, imaginary) - predicted) < 0.0004 + predicted * 0.002,
                                "Filter response model diverges from the VoiceFilter DSP");
                    }
                }
}

juce::TextButton& macroButton(StratumEditor& editor, const juce::String& title)
{
    juce::TextButton* out = nullptr;
    walk(editor, [&](juce::Component& item)
    {
        if (item.getTitle() == title)
            out = dynamic_cast<juce::TextButton*>(&item);
    });
    require(out != nullptr, "Macro assignment action missing");
    return *out;
}

void checkMacroEditor(StratumEditor& editor, StratumProcessor& synth)
{
    macroButton(editor, "Assign Character").onClick();
    juce::ComboBox* selector = nullptr;
    juce::Slider* minimum = nullptr;
    juce::Slider* maximum = nullptr;
    walk(editor, [&](juce::Component& item)
    {
        if (item.getTitle() == "Assignable parameter") selector = dynamic_cast<juce::ComboBox*>(&item);
        if (item.getTitle() == "Mapping start") minimum = dynamic_cast<juce::Slider*>(&item);
        if (item.getTitle() == "Mapping end") maximum = dynamic_cast<juce::Slider*>(&item);
    });
    require(selector != nullptr && minimum != nullptr && maximum != nullptr, "Native-unit macro editor controls missing");
    auto* parameter = synth.parameters.state.getParameter("filter.cutoff");
    const auto original = parameter->getValue();
    for (int i = 0; i < selector->getNumItems(); ++i)
        if (selector->getItemText(i) == parameter->getName(128))
            selector->setSelectedItemIndex(i, juce::sendNotificationSync);
    require(minimum->getMaximum() == 20000.0,"Macro range did not use native Hz");
    minimum->setValue(8000);
    maximum->setValue(500);
    button(editor, "Add / Update").onClick();
    const auto macro = synth.patch.get().macros[0];
    require(macro.targets.size() == 1 && macro.targets.front().minimum > macro.targets.front().maximum,
            "Inverted macro assignment did not save");
    require(parameter->getValue() == original, "Editing a mapping changed the current sound");
    maximum->setValue(900);
    button(editor, "Add / Update").onClick();
    require(std::abs(parameter->convertFrom0to1(synth.patch.get().macros[0].targets.front().maximum) - 900.0f) < 0.11f,
            "Native-unit edit did not store the expected value");
    button(editor, "Remove").onClick();
    require(synth.patch.get().macros[0].targets.empty() && parameter->getValue() == original,
            "Removing a mapping changed current parameter values");
}

void checkCanvas(StratumEditor& editor)
{
    juce::Component* canvas = nullptr;
    walk(editor, [&](juce::Component& item) { if (item.getName() == "STRATUM reference canvas") canvas = &item; });
    require(canvas != nullptr && canvas->getWidth() == 1120 && canvas->getHeight() == 740, "Reference canvas changed size");
    const auto fitted = editor.getLocalArea(canvas, canvas->getLocalBounds().toFloat());
    const auto factor = std::min(editor.getWidth() / 1120.0f, editor.getHeight() / 740.0f);
    require(std::abs(fitted.getWidth() - 1120.0f * factor) < .02f
            && std::abs(fitted.getHeight() - 740.0f * factor) < .02f
            && std::abs(fitted.getCentreX() - editor.getWidth() * 0.5f) < .02f
            && std::abs(fitted.getCentreY() - editor.getHeight() * 0.5f) < .02f,
            "Non-uniform scale or incorrectly centred canvas");
    auto& browser = button(editor, "Browser");
    const auto hit = editor.getLocalPoint(&browser, browser.getLocalBounds().getCentre());
    auto* target = editor.getComponentAt(hit);
    require(target == &browser || (target != nullptr && browser.isParentOf(target)), "Transformed hit target is incorrect");
    int macros = 0;
    int y = -1;
    walk(editor, [&](juce::Component& item)
    {
        if (!item.getName().startsWith("macro.")) return;
        const auto bounds = canvas->getLocalArea(&item, item.getLocalBounds());
        if (y < 0) y = bounds.getY();
        require(bounds.getY() == y && canvas->getLocalBounds().contains(bounds), "Macro strip wrapped or clipped");
        ++macros;
    });
    require(macros == 8, "Expected eight macros on one row");
}

void checkScaledNumericEntry(StratumEditor& editor, StratumProcessor& synth)
{
    button(editor, "Synthesis").onClick();
    juce::Slider* knob = nullptr;
    walk(editor, [&](juce::Component& item)
    {
        if (item.getName() == "oscA.level") knob = dynamic_cast<juce::Slider*>(&item);
    });
    require(knob != nullptr, "Scaled rotary is missing");
    auto* parameter = synth.parameters.state.getParameter("oscA.level");
    for (const auto width : { 840, 1568 })
    {
        editor.setSize(width, width == 840 ? 555 : 1036);
        const auto hit = editor.getLocalPoint(knob, juce::Point<int>{ knob->getWidth() / 2, knob->getHeight() / 3 });
        auto* actual = editor.getComponentAt(hit);
        require(actual == knob || (actual != nullptr && knob->isParentOf(actual)), "Scaled rotary hit test failed");
        Gestures gestures;
        parameter->addListener(&gestures);
        require(knob->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)), "Rotary keyboard entry did not open");
        juce::Label* label = nullptr;
        juce::TextEditor* field = nullptr;
        walk(*knob, [&](juce::Component& item)
        {
            if (auto* current = dynamic_cast<juce::Label*>(&item); current != nullptr && current->isBeingEdited()) label = current;
            if (auto* current = dynamic_cast<juce::TextEditor*>(&item)) field = current;
        });
        require(label != nullptr && field != nullptr, "Scaled numeric field is unavailable");
        const auto value = width == 840 ? 57 : 68;
        field->setText(juce::String(value), false);
        label->hideEditor(false);
        parameter->removeListener(&gestures);
        require(std::abs(parameter->convertFrom0to1(parameter->getValue()) - static_cast<float>(value)) < .001f
                && gestures.begins == 1 && gestures.ends == 1, "Direct numerical entry did not commit a balanced gesture");
    }
    editor.setSize(1120, 740);
}

void checkEditorAudioIdentity(const juce::File& directory)
{
    StratumProcessor editorSynth, reference;
    editorSynth.prepareToPlay(48000.0, 512);
    reference.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> actual(2, 512), expected(2, 512);
    juce::MidiBuffer midiA, midiB;
    midiA.addEvent(juce::MidiMessage::noteOn(1, 59, 0.7f), 13);
    midiB.addEvents(midiA, 0, -1, 0);
    std::unique_ptr<StratumEditor> editor;
    for (int block = 0; block < 4; ++block)
    {
        if (block == 0 || block == 2)
            editor = std::make_unique<StratumEditor>(editorSynth, directory);
        if (block == 1)
            editor.reset();
        if (block == 2)
        {
            editor->setSize(1600, 1050);
            button(*editor, "Effects").onClick();
        }
        editorSynth.processBlock(actual, midiA);
        reference.processBlock(expected, midiB);
        for (int channel = 0; channel < 2; ++channel)
            require(std::memcmp(actual.getReadPointer(channel), expected.getReadPointer(channel), 512 * sizeof(float)) == 0,
                    "Editor lifecycle changed rendered audio");
    }
}

bool png(const juce::Image& image, const juce::File& path)
{
    auto stream = path.createOutputStream();
    return stream != nullptr && stream->setPosition(0) && stream->truncate().wasOk()
        && juce::PNGImageFormat().writeImageToStream(image, *stream);
}
}

void testProductionEditor()
{
    const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("stratum-editor-" + juce::Uuid().toString());
    checkFilterPreview();
    checkMacroAndPreset(directory);
    checkEditorAudioIdentity(directory);
    StratumProcessor synth;
    {
        StratumEditor editor(synth, directory);
        editor.setVisible(true);
        checkBindings(editor, synth);
        checkGraph(editor, synth);
        checkMacroEditor(editor, synth);
        checkScaledNumericEntry(editor, synth);
        checkBrowser(editor, synth);
        for (const auto& size : { juce::Point<int>{ 840, 555 }, { 952, 629 }, { 1120, 740 }, { 1232, 814 },
                                  { 1400, 925 }, { 1568, 1036 }, { 1013, 580 }, { 950, 850 } })
        {
            editor.setSize(size.x, size.y);
            checkCanvas(editor);
            for (const auto* tab : { "Synthesis", "Modulation", "Effects", "Browser" })
            {
                button(editor, tab).onClick();
                const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
                require(image.getWidth() == size.x && image.getHeight() == size.y, "Scaled snapshot size incorrect");
            }
        }
        editor.setSize(840, 555);
        for (const auto scale : { 1.0f, 1.25f, 1.5f, 2.0f })
        {
            const auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, scale);
            require(image.getWidth() == juce::roundToInt(840.0f * scale)
                    && image.getHeight() == juce::roundToInt(555.0f * scale), "DPI render dimensions incorrect");
        }
    }
    StratumEditor reopened(synth, directory);
    require(reopened.getWidth() == 1120 && reopened.getHeight() == 740, "Editor reopen failed");
    std::cout << "PASS: 93 ordinary two-way attachments and gestures; macro and preset operations; v0.5 state migration; filter response, fitted canvas, scaled numeric entry and audio-identical lifecycle\n";
}

int renderProductionEditor(const juce::File& directory)
{
    if (!directory.createDirectory())
        return 2;
    StratumProcessor synth;
    set(synth, "oscA.waveform", 1);
    set(synth, "oscA.fine", -7);
    set(synth, "oscA.level", 76);
    set(synth, "oscB.waveform", 3);
    set(synth, "oscB.octave", -1);
    set(synth, "oscB.fine", 9);
    set(synth, "oscB.level", 41);
    set(synth, "filter.mode", 1);
    set(synth, "filter.cutoff", 1850);
    set(synth, "filter.resonance", 1.28f);
    set(synth, "filter.depth", 1.3f);
    set(synth, "ampEnv.attack", 18);
    set(synth, "ampEnv.decay", 230);
    set(synth, "ampEnv.sustain", 74);
    set(synth, "ampEnv.release", 420);
    set(synth, "filterEnv.attack", 72);
    set(synth, "filterEnv.decay", 315);
    set(synth, "filterEnv.sustain", 31);
    set(synth, "filterEnv.release", 510);
    set(synth, "lfo1.waveform", 1);
    set(synth, "lfo2.waveform", 3);
    set(synth, "lfo1.sync", 1);
    set(synth, "lfo1.division", 7);
    set(synth, "lfo2.rate", 0.7f);
    set(synth, "route1.source", 1);
    set(synth, "route1.destination", 1);
    set(synth, "route1.amount", 35);
    set(synth, "route2.source", 2);
    set(synth, "route2.destination", 3);
    set(synth, "route2.amount", -18);
    set(synth, "fx.distortion.enabled", 1);
    set(synth, "fx.chorus.enabled", 1);
    set(synth, "fx.delay.enabled", 1);
    set(synth, "fx.reverb.enabled", 1);

    const char* assignments[] { "fx.distortion.drive", "lfo1.depth", "filter.cutoff", "fx.reverb.mix",
                                "fx.chorus.width", "fx.distortion.tone", "ampEnv.attack", "ampEnv.release" };
    const float positions[] { .46f, .28f, .63f, .24f, .56f, .38f, .12f, .34f };
    auto metadata = synth.patch.get();
    for (size_t i = 0; i < metadata.macros.size(); ++i)
    {
        require(synth.patch.assign(i, assignments[i], 0.2f, 0.8f), "Review assignment unavailable");
        metadata.macros[i] = synth.patch.get().macros[i];
        metadata.macros[i].value = positions[i];
    }
    synth.patch.set(metadata);

    const auto libraryPath = directory.getSiblingFile("review-presets-" + juce::Uuid().toString());
    PresetLibrary library(libraryPath);
    require(library.save(synth.patch, "Copper Drift", "Keys", true)
            && library.save(synth.patch, "Mineral Air", "Pad", true)
            && library.save(synth.patch, "Basalt Motion", "Bass", true)
            && library.toggleFavorite(synth.patch.get().id), "Could not build review library");
    StratumEditor editor(synth, libraryPath);
    editor.setVisible(true);
    const std::pair<const char*, const char*> screens[] {
        { "Synthesis", "Synthesis.png" }, { "Modulation", "Modulation.png" }, { "Effects", "Effects.png" }, { "Browser", "Preset-Browser.png" }
    };
    for (const auto& [tab, file] : screens)
    {
        button(editor, tab).onClick();
        const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
        if (!png(image, directory.getChildFile(file)))
            return 1;
    }
    button(editor, "Synthesis").onClick();
    if (!png(editor.createComponentSnapshot({ 14, 6, 193, 45 }, true, 3.0f), directory.getChildFile("Oscira-Brand.png")))
        return 1;
    editor.setSize(840, 555);
    if (!png(editor.createComponentSnapshot(editor.getLocalBounds()), directory.getChildFile("Synthesis-75.png")))
        return 1;
    editor.setSize(1568, 1036);
    if (!png(editor.createComponentSnapshot(editor.getLocalBounds()), directory.getChildFile("Synthesis-140.png")))
        return 1;
    editor.setSize(1120, 740);
    macroButton(editor, "Assign Character").onClick();
    if (!png(editor.createComponentSnapshot(editor.getLocalBounds()), directory.getChildFile("Macro-Assigned.png")))
        return 1;
    synth.patch.remove(7, "ampEnv.release");
    macroButton(editor, "Assign Release").onClick();
    return png(editor.createComponentSnapshot(editor.getLocalBounds()), directory.getChildFile("Macro-Unassigned.png")) ? 0 : 1;
}

int verifyStratumPresets(const juce::File& path)
{
    PresetLibrary library(path);
    const auto entries = library.scan();
    const auto match = std::find_if(entries.begin(), entries.end(), [](const auto& entry)
    {
        return entry.metadata.name == "Basalt Motion";
    });
    require(match != entries.end(), "Accepted STRATUM fixture preset missing");
    require(library.isFavorite(match->metadata.id), "STRATUM favourite UUID was not recognised");

    StratumProcessor oscira;
    require(oscira.getName() == "Oscira" && library.load(oscira.patch, *match), "Legacy .stratum file did not load in Oscira");
    const auto loaded = oscira.patch.get();
    const auto& macro = loaded.macros[2];
    require(loaded.id == match->metadata.id && loaded.category == "Bass" && macro.targets.size() == 1
            && macro.targets.front().id == "filter.cutoff" && std::abs(macro.value - 0.63f) < 0.00001f,
            "STRATUM preset metadata or macro assignment changed");
    require(std::abs(oscira.parameters.read().filter.cutoffHz - 1850.0f) < 0.11f,
            "STRATUM preset recall replayed the macro or altered its underlying value");

    const auto legacyXml = juce::parseXML(match->file);
    require(legacyXml != nullptr && legacyXml->hasTagName("STRATUM"), "Legacy state XML is missing");
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary(*legacyXml, state);
    StratumProcessor reopened;
    reopened.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    require(reopened.patch.get().id == loaded.id && reopened.patch.get().macros[2].targets.size() == 1
            && std::abs(reopened.patch.get().macros[2].value - 0.63f) < 0.00001f
            && std::abs(reopened.parameters.read().filter.cutoffHz - 1850.0f) < 0.11f,
            "Legacy state recall lost macro or parameter data");
    std::cout << "PASS: original v0.6.1 .stratum fixture, favourite UUID, portable state, macro position and target value\n";
    return 0;
}
