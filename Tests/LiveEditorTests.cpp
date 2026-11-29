#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include "SynthVoice.h"
#define NOMINMAX
#include <Windows.h>

namespace
{
using Clock = std::chrono::steady_clock;

void requireLive(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

juce::Component* find(juce::Component& parent, const juce::String& name)
{
    if (parent.getName() == name) return &parent;
    for (int i = 0; i < parent.getNumChildComponents(); ++i)
        if (auto* child = find(*parent.getChildComponent(i), name)) return child;
    return nullptr;
}

juce::Button& button(juce::Component& parent, const juce::String& text)
{
    for (int i = 0; i < parent.getNumChildComponents(); ++i)
    {
        auto& child = *parent.getChildComponent(i);
        if (auto* candidate = dynamic_cast<juce::Button*>(&child); candidate && candidate->getButtonText() == text)
            return *candidate;
        if (auto* nested = find(child, text))
            if (auto* candidate = dynamic_cast<juce::Button*>(nested)) return *candidate;
    }
    throw std::runtime_error("Live test could not find " + text.toStdString());
}

double elapsedUs(Clock::time_point start)
{
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

void tick()
{
    juce::Thread::sleep(35);
    juce::Timer::callPendingTimersSynchronously();
}

struct Instance
{
    explicit Instance(double rate, bool effects, bool editorOpen, bool livePage)
    {
        if (effects)
        {
            for (auto* id : { "fx.distortion.enabled", "fx.chorus.enabled", "fx.delay.enabled", "fx.reverb.enabled" })
                synth.parameters.state.getParameter(id)->setValueNotifyingHost(1.0f);
            set("fx.delay.feedback", 0.85f);
            set("fx.reverb.decay", 0.85f);
        }
        synth.prepareToPlay(rate, 64);
        midi.ensureSize(256);
        if (editorOpen)
        {
            editor = std::make_unique<StratumEditor>(synth, juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getNonexistentChildFile("oscira-live-tests", ""));
            host.addToDesktop(juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
            host.setBounds(-20000, -20000, 1120, 740);
            host.setVisible(true);
            host.addAndMakeVisible(*editor);
            if (livePage) button(*editor, "Live").onClick();
            requireLive(synth.finalOutputMeter().requested(), "Visible editor did not request monitoring");
        }
    }

    void set(const char* id, float value)
    {
        auto* parameter = synth.parameters.state.getParameter(id);
        requireLive(parameter != nullptr, "Missing fixture parameter");
        parameter->setValueNotifyingHost(value);
    }

    void events(int block, int noteOffBlock)
    {
        if (block != 0 && block != noteOffBlock) return;
        for (int key = 48; key < 56; ++key)
            midi.addEvent(block == 0 ? juce::MidiMessage::noteOn(1, key, 0.63f)
                                     : juce::MidiMessage::noteOff(1, key), 0);
    }

    void process() { synth.processBlock(audio, midi); }

    StratumProcessor synth;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio { 2, 64 };
    juce::Component host;
    std::unique_ptr<StratumEditor> editor;
};

juce::Image snapshot(juce::Component& editor)
{
    return editor.createComponentSnapshot(editor.getLocalBounds());
}

bool equal(const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) return false;
    return true;
}

bool save(const juce::Image& image, const juce::File& path)
{
    if (path.existsAsFile() && !path.deleteFile()) return false;
    auto stream = path.createOutputStream();
    return stream != nullptr && juce::PNGImageFormat().writeImageToStream(image, *stream);
}

void feed(Instance& instance, int blocks)
{
    for (int i = 0; i < blocks; ++i) instance.process();
    tick();
}

void report(const char* name, std::vector<double>& values)
{
    if (values.empty()) return;
    std::sort(values.begin(), values.end());
    std::cout << ' ' << name << " median/p95/max " << values[values.size() / 2] << '/'
              << values[values.size() * 95 / 100] << '/' << values.back() << " us";
}
}

void testProductionLive()
{
    Instance active(48000, true, true, false), reference(48000, true, false, false);
    auto* compact = find(*active.editor, "Compact output meter");
    requireLive(compact != nullptr && compact->isShowing(), "Compact meter not present in synthesis");
    const auto waiting = snapshot(*compact);
    for (int frame = 0; frame < 12; ++frame)
    {
        if (frame == 2) button(*active.editor, "Live").onClick();
        if (frame == 8) button(*active.editor, "Effects").onClick();
        for (int block = 0; block < 25; ++block)
        {
            active.events(frame * 25 + block, 200);
            reference.events(frame * 25 + block, 200);
            active.process();
            reference.process();
            for (int channel = 0; channel < 2; ++channel)
                requireLive(std::memcmp(active.audio.getReadPointer(channel), reference.audio.getReadPointer(channel),
                                        64 * sizeof(float)) == 0, "Production monitoring changed the audio");
        }
        tick();
    }
    requireLive(!equal(waiting, snapshot(*compact)), "Compact meter did not paint captured audio");
    button(*active.editor, "Live").onClick();
    auto* live = find(*active.editor, "Live output analysis");
    requireLive(live != nullptr && live->isShowing(), "Live navigation did not attach the production panel");
    const auto pending = snapshot(*live);
    for (int i = 0; i < 4; ++i) feed(active, 25);
    requireLive(!equal(pending, snapshot(*live)), "Live graphs did not warm up from new sample data");
    const float overload = 1.0f;
    active.synth.finalOutputMeter().capture(&overload, &overload, 1);
    tick();
    const auto clipped = snapshot(*live);
    button(*live, "Reset overload").onClick();
    requireLive(!equal(clipped, snapshot(*live)), "Overload reset did not update the meter");
    active.editor->setVisible(false);
    requireLive(!active.synth.finalOutputMeter().requested(), "Hidden editor still requested capture");
    active.editor->setVisible(true);
    requireLive(active.synth.finalOutputMeter().requested() && equal(waiting, snapshot(*compact)),
                "Reopened editor reused a stale measurement");
    active.host.setVisible(false);
    tick();
    requireLive(!active.synth.finalOutputMeter().requested(), "Hidden ancestor still requested capture");
    active.host.setVisible(true);
    juce::Thread::sleep(210);
    juce::Timer::callPendingTimersSynchronously();
    requireLive(active.synth.finalOutputMeter().requested(), "Showing the ancestor did not resume capture");
    active.editor.reset();
    requireLive(!active.synth.finalOutputMeter().requested(), "Closed editor left capture enabled");
    active.editor = std::make_unique<StratumEditor>(active.synth);
    active.host.addAndMakeVisible(*active.editor);
    requireLive(active.synth.finalOutputMeter().requested(), "Replacement editor did not reacquire capture");
    active.synth.releaseResources();
    active.synth.prepareToPlay(96000, 64);
    button(*active.editor, "Live").onClick();
    for (int i = 0; i < 3; ++i) feed(active, 50);
    std::cout << "PASS: production Live and compact capture, overload reset, exact editor monitoring parity, visibility, reopen and sample-rate transition\n";
}

int renderProductionLive(const juce::File& folder)
{
    if (!folder.createDirectory()) return 2;
    Instance instance(48000, true, true, true);
    instance.set("oscA.waveform", 1.0f / 3.0f);
    instance.set("oscA.level", 0.72f);
    instance.set("oscB.waveform", 1.0f);
    instance.set("oscB.level", 0.32f);
    instance.set("fx.chorus.mix", 0.5f);
    for (int key : { 36, 48, 55 })
        instance.midi.addEvent(juce::MidiMessage::noteOn(1, key, 0.76f), 0);
    for (int frame = 0; frame < 13; ++frame) feed(instance, 25);
    for (int scale : {75, 100, 140})
    {
        instance.editor->setSize(1120 * scale / 100, 740 * scale / 100);
        if (!save(snapshot(*instance.editor), folder.getChildFile("Live-" + juce::String(scale) + ".png"))) return 1;
    }
    instance.editor->setSize(1120, 740);
    for (const juce::String page : { "Synthesis", "Modulation", "Effects", "Browser" })
    {
        button(*instance.editor, page).onClick();
        feed(instance, 25);
        if (!save(snapshot(*instance.editor), folder.getChildFile("Compact-" + page + ".png"))) return 1;
    }
    return 0;
}

int profileProductionLive()
{
    for (int repeat = 0; repeat < 2; ++repeat)
        for (double rate : {48000.0, 192000.0})
            for (int mode : {0, 1, 2})
            {
                const auto count = rate == 48000.0 ? 1 : 3;
                std::vector<std::unique_ptr<Instance>> group;
                for (int i = 0; i < count; ++i)
                    group.push_back(std::make_unique<Instance>(rate, true, mode != 0, mode == 2));
                std::vector<double> callback, analysis, paint;
                const auto blocksPerFrame = static_cast<int>(rate / (30 * 64));
                for (int frame = 0; frame < 54; ++frame)
                {
                    for (int block = 0; block < blocksPerFrame; ++block)
                        for (auto& item : group)
                        {
                            item->events(frame * blocksPerFrame + block, 19 * blocksPerFrame);
                            const auto start = Clock::now();
                            item->process();
                            callback.push_back(elapsedUs(start));
                        }
                    if (mode == 0) continue;
                    juce::Thread::sleep(35);
                    const auto beginAnalysis = Clock::now();
                    juce::Timer::callPendingTimersSynchronously();
                    analysis.push_back(elapsedUs(beginAnalysis));
                    const auto beginPaint = Clock::now();
                    for (auto& item : group)
                    {
                        auto* region = find(*item->editor, mode == 2 ? "Live output analysis" : "Compact output meter");
                        requireLive(region != nullptr && region->isShowing(), "Profile editor region is not visible");
                        snapshot(*region);
                    }
                    paint.push_back(elapsedUs(beginPaint));
                }
                std::uint64_t dropped = 0;
                for (auto& item : group) dropped += item->synth.analysisCapture().droppedFrames();
                std::cout << "Production run " << repeat + 1 << ", " << rate << " Hz / 64, " << count << " instance(s), mode " << mode;
                report("callback", callback);
                report("timer dispatch", analysis);
                report("region snapshots", paint);
                std::cout << " dropped " << dropped << '\n';
                requireLive(dropped == 0, "Production monitoring dropped samples during nominal profiling");
            }
    return 0;
}

namespace
{
void native(Instance& item, const char* id, float value)
{
    auto* parameter = item.synth.parameters.state.getParameter(id);
    requireLive(parameter != nullptr, "Missing modulation fixture parameter");
    item.set(id, parameter->convertTo0to1(value));
}

void modulationFixture(Instance& item)
{
    native(item, "filter.mode", 1);
    native(item, "filter.cutoff", 920);
    native(item, "filter.resonance", 2.4f);
    native(item, "filter.depth", 1.1f);
    native(item, "filterEnv.attack", 280);
    native(item, "ampEnv.attack", 130);
    native(item, "ampEnv.release", 410);
    native(item, "lfo1.phase", 55);
    native(item, "lfo2.waveform", 1);
    native(item, "lfo2.rate", 0.5f);
    native(item, "route1.source", 1); native(item, "route1.destination", 2); native(item, "route1.amount", 45);
    native(item, "route2.source", 1); native(item, "route2.destination", 2); native(item, "route2.amount", -18);
    native(item, "route3.source", 4); native(item, "route3.destination", 1); native(item, "route3.amount", 45);
    native(item, "route4.source", 3); native(item, "route4.destination", 4); native(item, "route4.amount", -30);
    native(item, "oscA.waveform", 1);
    native(item, "oscB.waveform", 3);
    native(item, "oscB.level", 30);
}

struct Changes final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged(int, float) override { ++values; }
    void parameterGestureChanged(int, bool) override { ++gestures; }
    int values = 0, gestures = 0;
};
}

void testProductionModulation()
{
    using View = oscira::ModulationTelemetry::View;
    Instance item(48000, false, true, false);
    modulationFixture(item);
    auto& queue = item.synth.modulationTelemetry();
    auto* cutoff = item.synth.parameters.state.getParameter("filter.cutoff");
    Changes changes;
    cutoff->addListener(&changes);
    struct Unlisten { juce::AudioProcessorParameter* parameter; Changes& listener;
        ~Unlisten() { parameter->removeListener(&listener); } } unlisten {cutoff, changes};
    const auto empty = snapshot(*item.editor);
    item.midi.addEvent(juce::MidiMessage::noteOn(1, 63, 0.72f), 0);
    for (int i = 0; i < 5; ++i) feed(item, 26);
    requireLive(!equal(empty, snapshot(*item.editor)), "Synthesis did not display production modulation");
    for (int i = 0; i < 12; ++i)
    {
        button(*item.editor, "Modulation").onClick();
        requireLive(queue.requested() == View::modulation, "Modulation navigation did not renew demand");
        button(*item.editor, "Synthesis").onClick();
        requireLive(queue.requested() == View::synthesis, "Synthesis navigation did not renew demand");
    }
    requireLive(changes.values == 0 && changes.gestures == 0, "Telemetry emitted parameter callbacks");
    auto* target = find(*item.editor, "filter.response");
    requireLive(target != nullptr, "Interactive filter graph disappeared");
    const auto mouse = [&](juce::Point<float> position)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), position,
              juce::ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, target, target, juce::Time::getCurrentTime(),
              position, juce::Time::getCurrentTime(), 1, true);
    };
    target->mouseDown(mouse({110, 90}));
    feed(item, 27);
    target->mouseDrag(mouse({180, 75}));
    target->mouseUp(mouse({180, 75}));
    requireLive(changes.gestures == 2 && changes.values > 0, "Live overlay interrupted the filter graph gesture");
    const auto gestures = changes.gestures;
    native(item, "filter.cutoff", 1300);
    feed(item, 26);
    requireLive(changes.gestures == gestures, "Telemetry generated a gesture during automation");
    button(*item.editor, "Live").onClick();
    requireLive(queue.requested() == View::none, "Live output page requested modulation");
    button(*item.editor, "Modulation").onClick();
    item.editor->setVisible(false);
    requireLive(queue.requested() == View::none, "Hidden editor kept modulation demand");
    item.editor->setVisible(true);
    requireLive(queue.requested() == View::modulation, "Visible editor did not renew modulation demand");
    item.editor.reset();
    requireLive(queue.requested() == View::none, "Closed editor kept modulation demand");
    std::cout << "PASS: production demand sessions, overlay navigation, editable filter gestures, host parameter isolation and lifecycle\n";
}

int renderProductionModulation(const juce::File& folder)
{
    if (!folder.createDirectory()) return 2;
    Instance item(48000, true, true, false);
    modulationFixture(item);
    for (int key : {48, 55, 63})
        item.midi.addEvent(juce::MidiMessage::noteOn(1, key, 0.72f), 0);
    for (int i = 0; i < 6; ++i) feed(item, 26);
    for (const juce::String page : {"Synthesis", "Modulation"})
    {
        button(*item.editor, page).onClick();
        feed(item, 27);
        for (int scale : {75, 100, 140})
        {
            item.editor->setSize(1120 * scale / 100, 740 * scale / 100);
            if (!save(snapshot(*item.editor), folder.getChildFile(page + "-" + juce::String(scale) + ".png"))) return 1;
        }
    }
    return 0;
}

int profileProductionModulation()
{
    for (int repeat = 0; repeat < 2; ++repeat)
    {
        constexpr double rate = 96000;
        constexpr int blocksPerFrame = 50;
        std::vector<std::unique_ptr<Instance>> group;
        for (const juce::String page : {"Live", "Synthesis", "Modulation"})
        {
            auto instance = std::make_unique<Instance>(rate, true, true, false);
            modulationFixture(*instance);
            button(*instance->editor, page).onClick();
            group.push_back(std::move(instance));
        }
        std::vector<double> callbacks, timers, paints;
        for (int frame = 0; frame < 48; ++frame)
        {
            for (int block = 0; block < blocksPerFrame; ++block)
                for (auto& item : group)
                {
                    item->events(frame * blocksPerFrame + block, 24 * blocksPerFrame);
                    const auto start = Clock::now();
                    item->process();
                    callbacks.push_back(elapsedUs(start));
                }
            juce::Thread::sleep(35);
            auto start = Clock::now();
            juce::Timer::callPendingTimersSynchronously();
            timers.push_back(elapsedUs(start));
            start = Clock::now();
            for (auto& item : group) snapshot(*item->editor);
            paints.push_back(elapsedUs(start));
        }
        std::uint64_t dropped = 0, telemetryDropped = 0;
        for (auto& item : group)
        {
            dropped += item->synth.analysisCapture().droppedFrames();
            telemetryDropped += item->synth.modulationTelemetry().dropped();
        }
        std::cout << "Mixed run " << repeat + 1 << ", 96 kHz / 64, three open editors";
        report("callback", callbacks); report("timers", timers); report("full editor snapshots", paints);
        std::cout << " / dropped audio frames " << dropped << " / dropped snapshots " << telemetryDropped << '\n';
    }
    return 0;
}

namespace
{
void selectSource(Instance& item, int id)
{
    auto* chooser = dynamic_cast<juce::ComboBox*>(find(*item.editor, "Monitor Source"));
    requireLive(chooser != nullptr, "Monitor Source selector missing");
    chooser->setSelectedId(id, juce::sendNotificationSync);
    requireLive(static_cast<int>(oscira::AnalysisCapture::source(item.synth.analysisCapture().token())) == id,
                "Live selector did not set the producer source");
}

void advancedFixture(Instance& item)
{
    native(item, "oscA.waveform", 1);
    native(item, "oscA.level", 85);
    native(item, "oscB.waveform", 3);
    native(item, "oscB.level", 63);
    native(item, "oscB.octave", -1);
    native(item, "fx.chorus.mix", 50);
    native(item, "fx.reverb.mix", 40);
}

juce::MouseEvent hoverAt(juce::Component& target, juce::Point<float> point)
{
    return {juce::Desktop::getInstance().getMainMouseSource(), point, {}, 0, 0, 0, 0, 0, &target, &target,
            juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 0, false};
}
}

void testAdvancedMonitorEditor()
{
    Instance item(48000, true, true, true);
    advancedFixture(item);
    auto* compact = find(*item.editor, "Compact output meter");
    auto* live = find(*item.editor, "Live output analysis");
    requireLive(compact && live, "Advanced monitor components are missing");
    for (int key : {48, 55, 63})
        item.midi.addEvent(juce::MidiMessage::noteOn(1, key, 0.8f), 0);
    for (int frame = 0; frame < 12; ++frame) feed(item, 25);
    const auto before = snapshot(*compact);
    for (int id : {1, 4, 2, 3, 5, 1})
    {
        selectSource(item, id);
        requireLive(equal(before, snapshot(*compact)), "Source selector reset the persistent Final meter");
    }
    for (int frame = 0; frame < 11; ++frame) feed(item, 25);
    const float overload = 1.2f;
    item.synth.analysisCapture().capture(&overload, nullptr, 1);
    item.synth.finalOutputMeter().capture(&overload, &overload, 1);
    tick();
    auto finalClipped = snapshot(*compact);
    const auto internalClipped = snapshot(*live);
    button(*live, "Reset overload").onClick();
    requireLive(equal(finalClipped, snapshot(*compact)) && !equal(internalClipped, snapshot(*live)),
                "Selected-source reset changed the independent Final latch");
    item.synth.analysisCapture().capture(&overload, nullptr, 1);
    tick();
    finalClipped = snapshot(*compact);
    const auto internalHeld = snapshot(*live);
    requireLive(compact->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)) && !equal(finalClipped, snapshot(*compact))
                && equal(internalHeld, snapshot(*live)), "Final reset changed the independent selected-source latch");
    const auto spectrum = snapshot(*live);
    live->mouseMove(hoverAt(*live, {520, 312}));
    requireLive(!equal(spectrum, snapshot(*live)), "Spectrum cursor did not inspect the displayed FFT");
    live->mouseExit(hoverAt(*live, {520, 312}));
    auto* bands = dynamic_cast<juce::ToggleButton*>(find(*item.editor, "Bands"));
    requireLive(bands && !bands->getToggleState(), "Bands were not initially off");
    bands->setToggleState(true, juce::sendNotificationSync);
    requireLive(!equal(spectrum, snapshot(*live)), "Bands did not affect the spectrum display");
    button(*item.editor, "Modulation").onClick();
    requireLive(!item.synth.analysisCapture().requested() && item.synth.finalOutputMeter().requested()
                && item.synth.modulationTelemetry().requested() == oscira::ModulationTelemetry::View::modulation,
                "Live waveform and modulation demands are not independent");
    button(*item.editor, "Live").onClick();
    requireLive(oscira::AnalysisCapture::source(item.synth.analysisCapture().token()) == oscira::MonitorSource::oscillatorA,
                "Live did not restore the editor-local source");
    std::cout << "PASS: production source changes, compact continuity, band guides, cursor and modulation demand\n";
}

int renderAdvancedMonitor(const juce::File& folder)
{
    if (!folder.createDirectory()) return 2;
    Instance item(48000, true, true, true);
    advancedFixture(item);
    for (int key : {40, 48, 55, 64})
        item.midi.addEvent(juce::MidiMessage::noteOn(1, key, 0.77f), 0);
    juce::StringArray names {"Oscillator-A", "Oscillator-B", "Pre-FX", "Post-FX", "Final-Output"};
    for (int id = 1; id <= names.size(); ++id)
    {
        selectSource(item, id);
        for (int frame = 0; frame < 11; ++frame) feed(item, 25);
        if (!save(snapshot(*item.editor), folder.getChildFile(names[id - 1] + ".png"))) return 1;
    }
    auto* bands = dynamic_cast<juce::ToggleButton*>(find(*item.editor, "Bands"));
    auto* live = find(*item.editor, "Live output analysis");
    requireLive(bands && live, "Screenshot controls unavailable");
    bands->setToggleState(true, juce::sendNotificationSync);
    for (int scale : {75, 100, 140})
    {
        item.editor->setSize(1120 * scale / 100, 740 * scale / 100);
        if (!save(snapshot(*item.editor), folder.getChildFile("Live-Bands-" + juce::String(scale) + ".png"))) return 1;
    }
    item.editor->setSize(1120, 740);
    live->mouseMove(hoverAt(*live, {521, 313}));
    return save(snapshot(*item.editor), folder.getChildFile("Spectrum-Cursor.png")) ? 0 : 1;
}

int profileAdvancedMonitor()
{
    for (int mode = 0; mode < 4; ++mode)
    {
        constexpr double rate = 192000;
        std::vector<std::unique_ptr<Instance>> group;
        for (int i = 0; i < 3; ++i)
        {
            auto item = std::make_unique<Instance>(rate, true, mode != 0, mode >= 2);
            advancedFixture(*item);
            if (mode == 2) selectSource(*item, 3 + i);
            if (mode == 3) selectSource(*item, i == 2 ? 5 : i + 1);
            group.push_back(std::move(item));
        }
        std::vector<double> callbacks, timers, frames;
        for (int frame = 0; frame < 44; ++frame)
        {
            for (int block = 0; block < 100; ++block)
                for (auto& item : group)
                {
                    const int count = block % 3 == 0 ? 31 : block % 3 == 1 ? 64 : 97;
                    item->audio.setSize(2, count, false, false, true);
                    item->events(frame * 100 + block, 20 * 100);
                    const auto start = Clock::now();
                    item->process();
                    callbacks.push_back(elapsedUs(start));
                }
            if (mode == 0) continue;
            juce::Thread::sleep(35);
            auto start = Clock::now();
            juce::Timer::callPendingTimersSynchronously();
            timers.push_back(elapsedUs(start));
            start = Clock::now();
            for (auto& item : group) snapshot(*item->editor);
            frames.push_back(elapsedUs(start));
        }
        std::uint64_t dropped = 0, summaries = 0;
        for (auto& item : group)
        {
            dropped += item->synth.analysisCapture().droppedFrames();
            summaries += item->synth.finalOutputMeter().dropped();
        }
        std::cout << "192 kHz / 31,64,97 samples / 3 instances / mode " << mode;
        report("callback", callbacks); report("timers", timers); report("snapshots", frames);
        std::cout << " / dropped frames " << dropped << " / dropped summaries " << summaries << '\n';
    }
    return 0;
}

namespace
{
void expandedFixture(Instance& item, int waveform)
{
    native(item, "oscA.expandedWave", static_cast<float>(waveform));
    native(item, "oscB.expandedWave", static_cast<float>(waveform));
    native(item, "oscB.level", 62);
    native(item, "oscA.pulseWidth", 36);
    native(item, "oscB.pulseWidth", 61);
    native(item, "oscA.foldDrive", 2.52f);
    native(item, "oscB.foldDrive", 3.2f);
    native(item, "oscA.organBlend", 73);
    native(item, "oscB.organBlend", 13);
    native(item, "route1.source", 1);
    native(item, "route1.expandedDestination", 1);
    native(item, "route1.amount", 75);
    native(item, "route2.source", 2);
    native(item, "route2.expandedDestination", 2);
    native(item, "route2.amount", -50);
}
}

void testExpandedEditor()
{
    Instance item(48000, false, true, false);
    auto* shape = dynamic_cast<juce::Slider*>(find(*item.editor, "oscA.pulseWidth"));
    auto* selector = dynamic_cast<juce::ComboBox*>(find(*item.editor, "oscA.waveform"));
    requireLive(shape && selector && selector->getNumItems() == 7 && !shape->isVisible(), "Unified oscillator selector is incomplete");
    auto* legacy = item.synth.parameters.state.getParameter("oscA.waveform");
    auto* overrideLane = item.synth.parameters.state.getParameter("oscA.expandedWave");
    Changes old, expanded;
    legacy->addListener(&old);
    overrideLane->addListener(&expanded);
    struct Clear { juce::AudioProcessorParameter* first; juce::AudioProcessorParameter* second; Changes& a; Changes& b;
        ~Clear() { first->removeListener(&a); second->removeListener(&b); } } clear {legacy, overrideLane, old, expanded};
    selector->setSelectedId(5, juce::sendNotificationSync);
    requireLive(shape->isVisible() && expanded.gestures == 2 && old.gestures == 0, "Expanded choice emitted unintended lane gestures");
    native(item, "oscA.waveform", 3);
    requireLive(selector->getSelectedId() == 5, "Parked legacy automation took over an active override");
    native(item, "oscA.pulseWidth", 27);
    selector->setSelectedId(6, juce::sendNotificationSync);
    selector->setSelectedId(5, juce::sendNotificationSync);
    requireLive(shape->isVisible() && std::abs(shape->getValue() - 27) < .011, "Shape did not survive waveform changes");
    selector->setSelectedId(4, juce::sendNotificationSync);
    requireLive(!shape->isVisible() && old.gestures == 0 && expanded.gestures == 8, "Returning to parked legacy selection repeated a gesture");
    button(*item.editor, "Modulation").onClick();
    auto* route = dynamic_cast<juce::ComboBox*>(find(*item.editor, "route1.destination"));
    requireLive(route && route->getNumItems() == 7, "Unified destination selector is incomplete");
    route->setSelectedId(6, juce::sendNotificationSync);
    native(item, "route1.destination", 2);
    requireLive(route->getSelectedId() == 6, "Parked route destination interrupted PWM");
    route->setSelectedId(3, juce::sendNotificationSync);
    requireLive(item.synth.parameters.read().matrix.routes[0].destination == ModDestination::oscillatorAPitch,
                "Returning to Legacy did not resume the parked destination");
    std::cout << "PASS: waveform and destination override precedence, balanced gestures, native shaping and parked values\n";
}

int renderExpandedProduction(const juce::File& folder)
{
    if (!folder.createDirectory()) return 2;
    Instance item(48000, true, true, false);
    for (int note : {48, 55, 60, 67})
        item.midi.addEvent(juce::MidiMessage::noteOn(1, note, .72f), 0);
    const juce::StringArray names {"Pulse", "Folded-Sine", "Additive-Organ"};
    for (int i = 1; i <= 3; ++i)
    {
        expandedFixture(item, i);
        button(*item.editor, "Synthesis").onClick();
        for (int frame = 0; frame < 12; ++frame) feed(item, 25);
        if (!save(snapshot(*item.editor), folder.getChildFile(names[i - 1] + "-Synthesis.png"))) return 1;
        if (i == 1)
            for (int scale : {75, 100, 140})
            {
                item.editor->setSize(1120 * scale / 100, 740 * scale / 100);
                if (!save(snapshot(*item.editor), folder.getChildFile("PWM-" + juce::String(scale) + ".png"))) return 1;
            }
        item.editor->setSize(1120, 740);
        button(*item.editor, "Live").onClick();
        selectSource(item, 1);
        for (int frame = 0; frame < 12; ++frame) feed(item, 25);
        if (!save(snapshot(*item.editor), folder.getChildFile(names[i - 1] + "-Live.png"))) return 1;
    }
    expandedFixture(item, 1);
    button(*item.editor, "Modulation").onClick();
    for (int frame = 0; frame < 10; ++frame) feed(item, 25);
    return save(snapshot(*item.editor), folder.getChildFile("PWM-Matrix.png")) ? 0 : 1;
}

int profileExpandedProduction()
{
    bool passed = true;
    constexpr std::array<int, 3> sizes {32, 64, 97};
    for (double rate : {48000.0, 192000.0})
        for (int mode = 1; mode <= 4; ++mode)
        {
            std::array<std::array<std::vector<double>, 3>, 2> callbacks;
            std::array<std::vector<std::unique_ptr<Instance>>, 2> groups;
            for (size_t group = 0; group < groups.size(); ++group)
                for (int i = 0; i < 3; ++i)
                {
                    auto item = std::make_unique<Instance>(rate, true, true, i == 0);
                    expandedFixture(*item, group == 0 ? 0 : std::min(mode, 3));
                    if (i == 0) selectSource(*item, 1);
                    if (i == 2) button(*item->editor, "Modulation").onClick();
                    native(*item, "lfo1.rate", 30);
                    native(*item, "lfo2.rate", 29);
                    groups[group].push_back(std::move(item));
                }
            for (int frame = 0; frame < 48; ++frame)
            {
                if (mode == 4)
                    for (auto& item : groups[1]) expandedFixture(*item, 1 + frame % 3);
                const auto blockCount = static_cast<int>(rate / 1930);
                for (int block = 0; block < blockCount; ++block)
                    for (int ordered = 0; ordered < 2; ++ordered)
                    {
                        const auto group = static_cast<size_t>((frame + block + ordered) % 2);
                        for (auto& item : groups[group])
                        {
                            const auto blockKind = static_cast<size_t>(block % 3);
                            item->audio.setSize(2, sizes[blockKind], false, false, true);
                            item->events(frame * blockCount + block, 34 * blockCount);
                            const auto start = Clock::now();
                            item->process();
                            callbacks[group][blockKind].push_back(elapsedUs(start));
                        }
                    }
                tick();
            }
            for (size_t i = 0; i < sizes.size(); ++i)
            {
                auto& reference = callbacks[0][i];
                auto& times = callbacks[1][i];
                std::sort(reference.begin(), reference.end());
                std::sort(times.begin(), times.end());
                const auto p95 = times[times.size() * 95 / 100];
                const auto limit = sizes[i] / rate * 1000000;
                const auto baseline = reference[reference.size() * 95 / 100];
                const auto ratio = p95 / baseline;
                const auto misses = std::count_if(times.begin(), times.end(), [&](double x) { return x > limit; });
                passed = passed && ratio <= 1.25 && p95 < limit * 0.50;
                std::cout << "Expanded profile " << rate << " Hz / " << sizes[i] << " / mode " << mode
                          << " median/p95/max " << times[times.size() / 2] << '/' << p95 << '/' << times.back()
                          << " us / matched legacy p95 " << baseline << " us / relative " << ratio
                          << " / deadline exceedances " << misses << '\n';
            }
            for (const auto& group : groups)
                for (const auto& item : group)
                    requireLive(item->synth.analysisCapture().droppedFrames() == 0 && item->synth.modulationTelemetry().dropped() == 0,
                                "Expanded full-load fixture dropped monitoring data");
        }
    return passed ? 0 : 1;
}


// Production Windows timing fixture, run separately from the regression suite.
int profileUnisonProduction(bool critical)
{
    struct Timing { double wall; unsigned long long cycles; int position; };
    const std::array<int, 3> sizes {32, 64, 97};
    auto run = [&](double rate, int count, int instances, int schedule, int blocks)
    {
        std::array<std::vector<Timing>, 3> callback;
        std::array<std::vector<Timing>, 3> group;
        std::vector<std::unique_ptr<Instance>> items;
        for (int i = 0; i < instances; ++i)
        {
            auto item = std::make_unique<Instance>(rate, true, true, true);
            expandedFixture(*item, 1);
            selectSource(*item, 1);
            native(*item, "lfo1.rate", 30);
            native(*item, "lfo2.rate", 29);
            native(*item, "filter.mode", 1);
            native(*item, "filter.resonance", 6);
            native(*item, "fx.delay.feedback", 82);
            native(*item, "fx.reverb.decay", 10);
            if (count > 1)
            {
                for (const auto* id : {"oscA.unisonBlend", "oscB.unisonBlend"})
                    native(*item, id, 80);
                for (const auto* id : {"oscA.unisonDetune", "oscB.unisonDetune"})
                    native(*item, id, 35);
                for (const auto* id : {"oscA.unisonSpread", "oscB.unisonSpread"})
                    native(*item, id, 85);
                native(*item, "sub.waveform", 2);
                native(*item, "sub.level", 24);
                native(*item, "noise.type", 1);
                native(*item, "noise.level", 15);
            }
            item->audio.setSize(2, 97, false, false, true);
            items.push_back(std::move(item));
        }

        const int warmup = 384;
        double fullScalePeak = 0;
        size_t observed = 0;
        for (int block = -warmup; block < blocks; ++block)
        {
            const int blockKind = schedule == 3 ? (block + warmup) % 3 : schedule;
            const auto samples = sizes[blockKind];
            const int position = (block + warmup) % 2048;
            if (position % 128 == 0)
            {
                const int activeCount = position % 1024 == 384 ? std::max(1, count - 2) : count;
                const int wave = position % 1024 == 512 ? 2 : 1;
                for (auto& item : items)
                {
                    native(*item, "oscA.unisonCount", static_cast<float>(activeCount));
                    native(*item, "oscB.unisonCount", static_cast<float>(activeCount));
                    expandedFixture(*item, wave);
                }
            }
            double groupWall = 0.0;
            unsigned long long groupCycles = 0;
            for (auto& item : items)
            {
                item->audio.setSize(2, samples, false, false, true);
                item->events(position, 1792);
                unsigned long long before = 0, after = 0;
                if (critical && !QueryThreadCycleTime(GetCurrentThread(), &before))
                    throw std::runtime_error("Thread cycle accounting unavailable");
                const auto start = Clock::now();
                item->process();
                const auto wall = elapsedUs(start);
                if (critical && !QueryThreadCycleTime(GetCurrentThread(), &after))
                    throw std::runtime_error("Thread cycle accounting unavailable");
                groupWall += wall;
                groupCycles += after - before;
                if (block >= 0)
                    callback[blockKind].push_back({wall, after - before, position});
                const auto* l = item->audio.getReadPointer(0);
                const auto* r = item->audio.getReadPointer(1);
                for (int sample = 0; sample < samples; ++sample)
                {
                    if (!std::isfinite(l[sample]) || !std::isfinite(r[sample]))
                        throw std::runtime_error("Non-finite feasibility output");
                    fullScalePeak = std::max(fullScalePeak, static_cast<double>(std::max(std::abs(l[sample]), std::abs(r[sample]))));
                }
            }
            if (block >= 0)
                group[blockKind].push_back({groupWall, groupCycles, position});
            if ((block + warmup) % 48 == 0)
                juce::Timer::callPendingTimersSynchronously();
            if ((block + warmup) % 48 == 47)
                for (auto& item : items)
                {
                    std::array<oscira::AnalysisCapture::Frame, 256> frames;
                    for (auto read = item->synth.analysisCapture().read(frames.data(), frames.size()); read != 0;
                         read = item->synth.analysisCapture().read(frames.data(), frames.size()))
                    {
                        observed += read;
                        for (size_t i = 0; i < read; ++i)
                            requireLive(frames[i].channels == 1u || (count > 1 && frames[i].channels == 2u),
                                        "Production selected tap returned the wrong layout");
                    }
                    oscira::FinalMeter::Summary meter;
                    while (item->synth.finalOutputMeter().pop(meter)) {}
                }
        }

        auto print = [&](const char* label, std::vector<Timing>& values, int samples)
        {
            std::sort(values.begin(), values.end(), [](auto a, auto b) { return a.wall < b.wall; });
            const auto deadline = samples * 1000000.0 / rate;
            std::vector<unsigned long long> cycles;
            for (auto entry : values) cycles.push_back(entry.cycles);
            std::sort(cycles.begin(), cycles.end());
            auto misses = std::upper_bound(values.begin(), values.end(), deadline,
                                          [](double limit, auto value) { return limit < value.wall; });
            std::cout << (critical ? "critical" : "matrix") << ',' << rate << ',' << count << ',' << instances << ','
                      << (schedule == 3 ? "variable" : "fixed") << ',' << samples << ',' << label << ',' << values.size()
                      << ',' << deadline << ',' << values[values.size() / 2].wall << ',' << values[values.size() * 95 / 100].wall
                      << ',' << values[values.size() * 99 / 100].wall << ',' << values.back().wall
                      << ',' << std::distance(misses, values.end()) << ',' << cycles[cycles.size() * 99 / 100] << ','
                      << values.back().cycles << ',' << fullScalePeak << std::endl;
            for (auto it = misses; it != values.end() && critical; ++it)
                std::cerr << "Critical miss: layers=" << count << " wall_us=" << it->wall << " cycles=" << it->cycles << " position=" << it->position << '\n';
        };
        for (size_t i = 0; i < sizes.size(); ++i)
            if (!callback[i].empty())
            {
                print("callback", callback[i], sizes[i]);
                if (instances != 1)
                    print("serial-group", group[i], sizes[i]);
            }
        requireLive(observed != 0, "Production run did not capture any selected samples");
        for (auto& item : items)
            requireLive(item->synth.analysisCapture().droppedFrames() == 0 && item->synth.finalOutputMeter().dropped() == 0,
                        "Production capture dropped frames or Final meter summaries");
    };

    std::cout << "# Oscillator bytes: " << sizeof(Oscillator) << " / Bank bytes: " << sizeof(UnisonBank)
              << " / production voice bytes: " << sizeof(SynthVoice) << " / unison and auxiliary bytes per voice: "
              << (2 * sizeof(UnisonBank) + sizeof(VoiceAuxiliary)) << " / processor shell bytes: " << sizeof(StratumProcessor) << '\n';
    std::cout << "suite,rate,layers,instances,sequence,samples,scope,callbacks,deadline_us,median_us,p95_us,p99_us,max_us,misses,p99_thread_cycles,cycles_at_max_wall,peak\n";
    if (critical)
    {
        run(192000, 1, 1, 0, 100000);
        for (int count : {2, 4})
            run(192000, count, 1, 0, 100000);
        run(192000, 1, 1, 0, 100000);
        run(192000, 2, 1, 0, 100000);
        run(192000, 4, 1, 0, 100000);
    }
    else
        for (double rate : {44100.0, 48000.0, 96000.0, 192000.0})
            for (int instances : {1, 3})
                for (int schedule : {0, 1, 2, 3})
                    for (int count : {1, 2, 4})
                        run(rate, count, instances, schedule, 2304);
    return 0;
}
