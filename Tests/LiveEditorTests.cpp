#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>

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
            requireLive(synth.analysisCapture().requested(), "Visible editor did not request monitoring");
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
    active.synth.analysisCapture().capture(&overload, &overload, 1);
    tick();
    const auto clipped = snapshot(*live);
    button(*live, "Reset overload").onClick();
    requireLive(!equal(clipped, snapshot(*live)), "Overload reset did not update the meter");
    active.editor->setVisible(false);
    requireLive(!active.synth.analysisCapture().requested(), "Hidden editor still requested capture");
    active.editor->setVisible(true);
    requireLive(active.synth.analysisCapture().requested() && equal(waiting, snapshot(*compact)),
                "Reopened editor reused a stale measurement");
    active.host.setVisible(false);
    tick();
    requireLive(!active.synth.analysisCapture().requested(), "Hidden ancestor still requested capture");
    active.host.setVisible(true);
    juce::Thread::sleep(210);
    juce::Timer::callPendingTimersSynchronously();
    requireLive(active.synth.analysisCapture().requested(), "Showing the ancestor did not resume capture");
    active.editor.reset();
    requireLive(!active.synth.analysisCapture().requested(), "Closed editor left capture enabled");
    active.editor = std::make_unique<StratumEditor>(active.synth);
    active.host.addAndMakeVisible(*active.editor);
    requireLive(active.synth.analysisCapture().requested(), "Replacement editor did not reacquire capture");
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
