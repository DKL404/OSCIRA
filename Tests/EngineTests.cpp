#include "PluginProcessor.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

void testVoiceEngine();
void testModulationEngine();
void testEffectsEngine();
void testProductionEditor();
int renderProductionEditor(const juce::File&);
int renderAnalysisPrototypes(const juce::File&);
void testOutputAnalysis();
void testExpandedWaveforms();
void testExpandedEditor();
int profileExpandedProduction();
int profileUnisonProduction(bool);
void testVoiceLayers();
int testLayerHeapStress();
int renderLayerProduction(const juce::File&);
int renderExpandedProduction(const juce::File&);
void testAdvancedMonitoring();
void selectCompiledMonitorSource(void*, int);
void testAdvancedMonitorEditor();
int renderAdvancedMonitor(const juce::File&);
int profileAdvancedMonitor();
void profileMonitorComponents();
void testModulationTelemetry();
void testProductionModulation();
int renderProductionModulation(const juce::File&);
int profileProductionModulation();
void testProductionLive();
int renderProductionLive(const juce::File&);
int profileProductionLive();
int verifyStratumPresets(const juce::File&);

namespace
{
constexpr double testSampleRate = 48000.0;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void set(StratumProcessor& processor, size_t oscillator, Parameters::Control control, float value)
{
    auto* parameter = processor.parameters.state.getParameter(Parameters::id(oscillator, control));
    require(parameter != nullptr && parameter->isAutomatable(), "Missing automatable parameter");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    require(std::abs(parameter->convertFrom0to1(parameter->getValue()) - value) < 0.001f,
            "Parameter value did not round-trip");
}

float rms(const juce::AudioBuffer<float>& audio, int start = 256)
{
    return audio.getRMSLevel(0, start, audio.getNumSamples() - start);
}

double tone(const juce::AudioBuffer<float>& audio, double frequency)
{
    double real = 0.0;
    double imaginary = 0.0;
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto phase = juce::MathConstants<double>::twoPi * frequency * i / testSampleRate;
        const auto sample = audio.getSample(0, i);
        real += sample * std::cos(phase);
        imaginary += sample * std::sin(phase);
    }
    return 2.0 * std::hypot(real, imaginary) / audio.getNumSamples();
}

void testOscillators()
{
    OscillatorSettings settings;
    settings.level = 1.0f;
    require(Oscillator::tunedFrequency(440.0, settings) == 440.0, "Incorrect base tuning");
    settings.octave = 1.0f;
    settings.semitone = -1.0f;
    settings.fineCents = 100.0f;
    require(std::abs(Oscillator::tunedFrequency(440.0, settings) - 880.0) < 1.0e-9, "Incorrect combined tuning");
    settings.octave = 0.0f;
    settings.semitone = 7.0f;
    settings.fineCents = 25.0f;
    require(std::abs(Oscillator::tunedFrequency(440.0, settings) - 668.8442002656105) < 0.001, "Incorrect fractional tuning");

    settings = {};
    settings.level = 1.0f;
    const std::array expectedQuarter { 1.0f, -0.5f, 1.0f, 0.0f };
    for (size_t waveform = 0; waveform < expectedQuarter.size(); ++waveform)
    {
        Oscillator oscillator;
        settings.waveform = static_cast<Waveform>(waveform);
        oscillator.start(testSampleRate, 1000.0, settings);
        float quarter = 0.0f;
        for (int sample = 0; sample <= 12; ++sample)
            quarter = oscillator.nextSample();
        require(std::abs(quarter - expectedQuarter[waveform]) < 0.001f, "Waveform quarter cycle was incorrect");

        oscillator.start(testSampleRate, 26000.0, settings);
        for (int sample = 0; sample < 32; ++sample)
            require(oscillator.nextSample() == 0.0f, "Above-Nyquist fundamental was not suppressed");
    }

    for (auto waveform : { Waveform::saw, Waveform::square, Waveform::triangle })
    {
        Oscillator oscillator;
        settings.waveform = waveform;
        oscillator.start(testSampleRate, 10000.0, settings);
        juce::AudioBuffer<float> corrected(1, 4800), naive(1, 4800);
        for (int sample = 0; sample < corrected.getNumSamples(); ++sample)
        {
            const auto position = (sample * 5 % 24) / 24.0;
            const auto raw = waveform == Waveform::saw ? 2.0 * position - 1.0
                           : waveform == Waveform::square ? (position < 0.5 ? 1.0 : -1.0)
                           : 1.0 - 4.0 * std::abs(position - 0.5);
            corrected.setSample(0, sample, oscillator.nextSample());
            naive.setSample(0, sample, static_cast<float>(raw));
        }
        // The third harmonic folds to 18 kHz at this sample rate.
        require(tone(corrected, 18000.0) < 0.7 * tone(naive, 18000.0), "Expected attenuation of an aliased harmonic");
    }

    Oscillator reference, changing;
    settings.waveform = Waveform::sine;
    reference.start(testSampleRate, 440.0, settings);
    changing.start(testSampleRate, 440.0, settings);
    for (int sample = 0; sample < 133; ++sample)
    {
        reference.nextSample();
        changing.nextSample();
    }
    settings.waveform = Waveform::square;
    settings.level = 0.0f;
    changing.update(settings);
    require(std::abs(changing.nextSample() - reference.nextSample()) < 0.01f, "Automation caused a discontinuity");
    for (int sample = 0; sample < 720; ++sample)
        changing.nextSample();
    require(changing.nextSample() == 0.0f, "Volume ramp did not settle");
}

void testProcessor()
{
    StratumProcessor synth;
    require(synth.acceptsMidi() && !synth.producesMidi(), "MIDI capability changed");
    require(synth.getParameters().size() == 98, "Expected 98 host parameters");
    require(synth.parameters.read().oscillators[0].level == 1.0f && synth.parameters.read().oscillators[1].level == 0.0f,
            "Legacy default sound changed");
    synth.prepareToPlay(testSampleRate, 4800);

    juce::AudioBuffer<float> audio(2, 4800);
    juce::MidiBuffer midi;
    synth.processBlock(audio, midi);
    require(rms(audio) == 0.0f, "Idle synth produced audio");

    constexpr std::array notes { 60, 62, 64, 65, 67, 69, 71, 72 };
    for (auto note : notes)
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 118);
    synth.processBlock(audio, midi);
    require(audio.getMagnitude(0, 118) == 0.0f && rms(audio) > 0.08f, "Polyphonic MIDI timing or level failed");
    synth.processBlock(audio, midi);
    for (auto note : notes)
        require(tone(audio, juce::MidiMessage::getMidiNoteInHertz(note)) > 0.08, "A polyphonic voice is missing");
    for (int i = 0; i < audio.getNumSamples(); ++i)
        require(audio.getSample(0, i) == audio.getSample(1, i), "Stereo channels differ");
    for (auto note : notes)
        midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
    synth.processBlock(audio, midi);
    require(audio.getMagnitude(0, 1440) > 0.01f && audio.getMagnitude(1440, 3360) == 0.0f, "Release envelope failed");

    const auto playA4 = [&](float velocity)
    {
        synth.releaseResources();
        midi.addEvent(juce::MidiMessage::noteOn(1, 69, velocity), 0);
        synth.processBlock(audio, midi);
        return rms(audio);
    };
    const auto full = playA4(1.0f);
    const auto half = playA4(0.5f);
    require(std::abs(half / full - 0.5f) < 0.02f, "Velocity scaling changed");

    set(synth, 1, Parameters::octave, 1.0f);
    set(synth, 1, Parameters::level, 100.0f);
    playA4(1.0f);
    require(tone(audio, 440.0) > 0.09 && tone(audio, 880.0) > 0.09, "The two oscillators did not mix");

    constexpr std::array values { 3.0f, -2.0f, 7.0f, 23.0f, 58.0f };
    for (size_t osc = 0; osc < Parameters::oscillatorCount; ++osc)
        for (size_t i = 0; i < values.size(); ++i)
            set(synth, osc, static_cast<Parameters::Control>(i), values[i] - static_cast<float>(osc));

    juce::MemoryBlock state;
    synth.getStateInformation(state);
    StratumProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    for (size_t osc = 0; osc < Parameters::oscillatorCount; ++osc)
    {
        for (size_t i = 0; i < values.size(); ++i)
        {
            const auto* parameter = restored.parameters.state.getParameter(Parameters::id(osc, static_cast<Parameters::Control>(i)));
            require(std::abs(parameter->convertFrom0to1(parameter->getValue()) - values[i] + static_cast<float>(osc)) < 0.001f,
                    "Saved parameter state did not restore");
        }
    }
}
namespace vst = Steinberg::Vst;
using Steinberg::int32;

class NoteEvents final : public vst::IEventList
{
public:
    std::array<vst::Event, 8> events {};
    int32 count = 0;

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** result) override
    {
        *result = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getEventCount() override { return count; }
    Steinberg::tresult PLUGIN_API getEvent(int32 index, vst::Event& event) override
    {
        if (!juce::isPositiveAndBelow(index, count))
            return Steinberg::kInvalidArgument;
        event = events[static_cast<size_t>(index)];
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API addEvent(vst::Event&) override { return Steinberg::kNotImplemented; }
};

class StateStream final : public Steinberg::IBStream
{
public:
    explicit StateStream(juce::MemoryBlock blob = {}) : bytes(std::move(blob)) {}
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** result) override
    { *result = nullptr; return Steinberg::kNoInterface; }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::tresult PLUGIN_API read(void* data, int32 count, int32* actual) override
    {
        const auto available = position > bytes.getSize() ? 0 : bytes.getSize() - position;
        const auto copied = std::min(static_cast<size_t>(std::max(0, count)), available);
        if (copied > 0) std::memcpy(data, static_cast<const char*>(bytes.getData()) + position, copied);
        position += copied;
        if (actual != nullptr) *actual = static_cast<int32>(copied);
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API write(void* data, int32 count, int32* actual) override
    {
        if (count < 0) return Steinberg::kInvalidArgument;
        const auto length = static_cast<size_t>(count);
        bytes.ensureSize(position + length, true);
        if (length > 0) std::memcpy(static_cast<char*>(bytes.getData()) + position, data, length);
        position += length;
        if (actual != nullptr) *actual = count;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API seek(Steinberg::int64 offset, int32 mode, Steinberg::int64* actual) override
    {
        const auto base = mode == kIBSeekSet ? 0 : static_cast<Steinberg::int64>(mode == kIBSeekCur ? position : bytes.getSize());
        if (base + offset < 0) return Steinberg::kInvalidArgument;
        position = static_cast<size_t>(base + offset);
        return actual == nullptr ? Steinberg::kResultOk : tell(actual);
    }
    Steinberg::tresult PLUGIN_API tell(Steinberg::int64* actual) override
    {
        if (actual == nullptr) return Steinberg::kInvalidArgument;
        *actual = static_cast<Steinberg::int64>(position);
        return Steinberg::kResultOk;
    }
    juce::MemoryBlock bytes;
private:
    size_t position = 0;
};

class EffectAutomation final : public vst::IParameterChanges
{
    class Queue final : public vst::IParamValueQueue
    {
    public:
        vst::ParamID id = 0;
        double value = 1.0;
        Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** result) override
        { *result = nullptr; return Steinberg::kNoInterface; }
        Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
        Steinberg::uint32 PLUGIN_API release() override { return 1; }
        vst::ParamID PLUGIN_API getParameterId() override { return id; }
        int32 PLUGIN_API getPointCount() override { return 1; }
        Steinberg::tresult PLUGIN_API getPoint(int32 index, int32& offset, vst::ParamValue& result) override
        {
            if (index != 0) return Steinberg::kInvalidArgument;
            offset = 0;
            result = value;
            return Steinberg::kResultOk;
        }
        Steinberg::tresult PLUGIN_API addPoint(int32, vst::ParamValue, int32&) override
        { return Steinberg::kNotImplemented; }
    };

public:
    explicit EffectAutomation(const std::array<vst::ParamID, 69>& ids)
    {
        constexpr std::array<size_t, 17> indices { 46, 51, 56, 63, 58, 65, 34, 35, 36, 37, 38, 39, 40, 41, 42, 0, 5 };
        constexpr std::array<double, 17> values { 1, 1, 1, 1, 0.85, 0.85, 0.25, 0.5, 0.82, 0.25, 0.5, 0.29, 0.75, 1, 0.37, 2.0/3, 1 };
        queues.resize(indices.size());
        for (size_t i = 0; i < queues.size(); ++i)
        {
            queues[i].id = ids[indices[i]];
            queues[i].value = values[i];
        }
    }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** result) override
    { *result = nullptr; return Steinberg::kNoInterface; }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(queues.size()); }
    vst::IParamValueQueue* PLUGIN_API getParameterData(int32 index) override
    { return juce::isPositiveAndBelow(index, getParameterCount()) ? &queues[static_cast<size_t>(index)] : nullptr; }
    vst::IParamValueQueue* PLUGIN_API addParameterData(const vst::ParamID&, int32&) override { return nullptr; }

    void set(vst::ParamID id, double value)
    {
        for (auto& queue : queues)
            if (queue.id == id)
            {
                queue.value = value;
                return;
            }
        auto& queue = queues.emplace_back();
        queue.id = id;
        queue.value = value;
    }

private:
    std::vector<Queue> queues;
};

struct CompiledTiming
{
    double rate;
    int size;
    std::vector<double> microseconds;
};

void timeCompiled(vst::IComponent& component, EffectAutomation& automation, std::vector<CompiledTiming>& timings)
{
    using namespace Steinberg;
    vst::IAudioProcessor* raw = nullptr;
    require(component.queryInterface(INLINE_UID_OF(vst::IAudioProcessor), reinterpret_cast<void**>(&raw)) == kResultOk,
            "Timed VST3 audio processor unavailable");
    const auto release = [](auto* object) { object->release(); };
    std::unique_ptr<vst::IAudioProcessor, decltype(release)> audio(raw, release);
    std::array<float, 97> left {}, right {};
    float* pointers[] {left.data(), right.data()};
    vst::AudioBusBuffers output;
    output.numChannels = 2;
    output.channelBuffers32 = pointers;
    NoteEvents notes;
    vst::ProcessData render;
    render.processMode = vst::kRealtime;
    render.symbolicSampleSize = vst::kSample32;
    render.numOutputs = 1;
    render.outputs = &output;
    render.inputEvents = &notes;
    for (auto& fixture : timings)
    {
        vst::ProcessSetup setup {vst::kRealtime, vst::kSample32, 97, fixture.rate};
        require(audio->setupProcessing(setup) == kResultOk
                && component.activateBus(vst::kAudio, vst::kOutput, 0, true) == kResultOk
                && component.activateBus(vst::kEvent, vst::kInput, 0, true) == kResultOk
                && component.setActive(true) == kResultOk && audio->setProcessing(true) == kResultOk,
                "Could not initialise compiled timing fixture");
        render.numSamples = fixture.size;
        constexpr int warmup = 256, measured = 16384;
        fixture.microseconds.reserve(fixture.microseconds.size() + measured);
        for (int block = 0; block < warmup + measured; ++block)
        {
            const auto phase = block % 2048;
            render.inputParameterChanges = block == 0 ? &automation : nullptr;
            notes.count = phase == 0 || phase == 1800 ? 8 : 0;
            for (int i = 0; i < notes.count; ++i)
            {
                auto& event = notes.events[static_cast<size_t>(i)];
                event = {};
                event.type = phase == 0 ? vst::Event::kNoteOnEvent : vst::Event::kNoteOffEvent;
                if (phase == 0)
                {
                    event.noteOn.pitch = static_cast<int16>(48 + i);
                    event.noteOn.noteId = i;
                    event.noteOn.velocity = 0.63f;
                }
                else
                {
                    event.noteOff.pitch = static_cast<int16>(48 + i);
                    event.noteOff.noteId = i;
                }
            }
            const auto start = std::chrono::steady_clock::now();
            const auto result = audio->process(render);
            const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            require(result == kResultOk, "Compiled timing fixture could not render");
            if (block >= warmup) fixture.microseconds.push_back(elapsed);
        }
        audio->setProcessing(false);
        component.setActive(false);
    }
}

std::vector<float> renderModule(vst::IComponent& component, vst::IParameterChanges* automation)
{
    using namespace Steinberg;
    vst::IAudioProcessor* raw = nullptr;
    require(component.queryInterface(INLINE_UID_OF(vst::IAudioProcessor), reinterpret_cast<void**>(&raw)) == kResultOk,
            "VST3 audio processor unavailable");
    const auto release = [](auto* object) { object->release(); };
    std::unique_ptr<vst::IAudioProcessor, decltype(release)> audio(raw, release);
    constexpr int blockSize = 3072;
    vst::ProcessSetup setup { vst::kRealtime, vst::kSample32, blockSize, 48000.0 };
    require(audio->setupProcessing(setup) == kResultOk
            && component.activateBus(vst::kAudio, vst::kOutput, 0, true) == kResultOk
            && component.activateBus(vst::kEvent, vst::kInput, 0, true) == kResultOk
            && component.setActive(true) == kResultOk
            && audio->setProcessing(true) == kResultOk, "Could not start VST3 rendering");

    std::vector<float> samples;
    const int blocks = automation == nullptr ? 3 : 48;
    samples.reserve(static_cast<size_t>(blocks * 2 * blockSize));
    std::array<float, blockSize> left {}, right {};
    float* pointers[] { left.data(), right.data() };
    vst::AudioBusBuffers output;
    output.numChannels = 2;
    output.channelBuffers32 = pointers;
    NoteEvents notes;
    vst::ProcessData render;
    render.processMode = vst::kRealtime;
    render.symbolicSampleSize = vst::kSample32;
    render.numSamples = blockSize;
    render.numOutputs = 1;
    render.outputs = &output;
    render.inputEvents = &notes;

    for (int block = 0; block < blocks; ++block)
    {
        render.inputParameterChanges = block == 0 ? automation : nullptr;
        notes.count = block < 2 ? static_cast<int32>(notes.events.size()) : 0;
        for (int i = 0; i < notes.count; ++i)
        {
            auto& event = notes.events[static_cast<size_t>(i)];
            event = {};
            event.sampleOffset = 13 + i * 97;
            event.type = block == 0 ? vst::Event::kNoteOnEvent : vst::Event::kNoteOffEvent;
            if (block == 0)
            {
                event.noteOn.pitch = static_cast<int16>(55 + i);
                event.noteOn.noteId = i;
                event.noteOn.velocity = 0.8f;
            }
            else
            {
                event.noteOff.pitch = static_cast<int16>(55 + i);
                event.noteOff.noteId = i;
            }
        }
        require(audio->process(render) == kResultOk, "Compiled VST3 could not render a note sequence");
        samples.insert(samples.end(), left.begin(), left.end());
        samples.insert(samples.end(), right.begin(), right.end());
    }

    audio->setProcessing(false);
    component.setActive(false);
    require(std::any_of(samples.begin(), samples.end(), [](float sample) { return std::abs(sample) > 0.05f; }),
            "Compiled VST3 produced no audible samples");
    return samples;
}

std::array<Steinberg::Vst::ParamID, 69> testVst3(const char* modulePath, bool legacy, std::vector<float>& rendered, std::vector<float>& wet, bool showEditor = false, int monitorSource = 0,
    std::vector<double>* compatibility = nullptr, bool expandedCandidate = true, juce::MemoryBlock* savedPatch = nullptr, const juce::MemoryBlock* migratedPatch = nullptr, bool includeExpandedRecords = false, bool includesLayers = true, std::vector<CompiledTiming>* timings = nullptr, std::vector<float>* shaped = nullptr)
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    std::array<ParamID, 69> legacyIds {};
    juce::DynamicLibrary module;
    require(module.open(modulePath), "Could not load the compiled VST3 module");
    const auto init = reinterpret_cast<bool (*)()>(module.getFunction("InitDll"));
    const auto exit = reinterpret_cast<bool (*)()>(module.getFunction("ExitDll"));
    const auto getFactory = reinterpret_cast<GetFactoryProc>(module.getFunction("GetPluginFactory"));
    require(init != nullptr && exit != nullptr && getFactory != nullptr && init(), "VST3 entry points failed");
    const auto release = [](auto* object) { if (object != nullptr) object->release(); };
    {
        std::unique_ptr<IPluginFactory, decltype(release)> factory(getFactory(), release);
        require(factory != nullptr, "VST3 factory missing");
        IComponent* rawComponent = nullptr;
        for (int32 i = 0; i < factory->countClasses(); ++i)
        {
            PClassInfo info {};
            if (factory->getClassInfo(i, &info) == kResultOk && std::strcmp(info.category, kVstAudioEffectClass) == 0)
            {
                require(factory->createInstance(info.cid, INLINE_UID_OF(IComponent),
                                                reinterpret_cast<void**>(&rawComponent)) == kResultOk,
                        "Could not instantiate the VST3 component");
                break;
            }
        }

        std::unique_ptr<IComponent, decltype(release)> component(rawComponent, release);
        require(component != nullptr && component->initialize(nullptr) == kResultOk, "VST3 component failed to initialise");
        require(component->getBusCount(kEvent, kInput) == 1, "VST3 MIDI input bus missing");
        TUID controllerId {};
        require(component->getControllerClassId(controllerId) == kResultOk, "VST3 controller class missing");

        IEditController* rawController = nullptr;
        require(factory->createInstance(controllerId, INLINE_UID_OF(IEditController),
                                        reinterpret_cast<void**>(&rawController)) == kResultOk,
                "Could not instantiate the VST3 controller");
        std::unique_ptr<IEditController, decltype(release)> controller(rawController, release);
        require(controller->initialize(nullptr) == kResultOk, "VST3 controller failed to initialise");

        IConnectionPoint* rawComponentConnection = nullptr;
        IConnectionPoint* rawControllerConnection = nullptr;
        require(component->queryInterface(INLINE_UID_OF(IConnectionPoint),
                                          reinterpret_cast<void**>(&rawComponentConnection)) == kResultOk,
                "Component connection point missing");
        std::unique_ptr<IConnectionPoint, decltype(release)> componentConnection(rawComponentConnection, release);
        require(controller->queryInterface(INLINE_UID_OF(IConnectionPoint),
                                           reinterpret_cast<void**>(&rawControllerConnection)) == kResultOk,
                "Controller connection point missing");
        std::unique_ptr<IConnectionPoint, decltype(release)> controllerConnection(rawControllerConnection, release);
        require(controllerConnection->connect(componentConnection.get()) == kResultOk,
                "Could not connect the VST3 controller");

        constexpr std::array<std::u16string_view, 69> names {
            u"Oscillator A Waveform", u"Oscillator A Octave", u"Oscillator A Semitone",
            u"Oscillator A Fine Tune", u"Oscillator A Volume",
            u"Oscillator B Waveform", u"Oscillator B Octave", u"Oscillator B Semitone",
            u"Oscillator B Fine Tune", u"Oscillator B Volume",
            u"Filter Mode", u"Filter Cutoff", u"Filter Resonance", u"Filter Envelope Depth",
            u"Amp Attack", u"Amp Decay", u"Amp Sustain", u"Amp Release",
            u"Filter Env Attack", u"Filter Env Decay", u"Filter Env Sustain", u"Filter Env Release",
            u"LFO 1 Waveform", u"LFO 1 Rate", u"LFO 1 Global Depth", u"LFO 1 Phase", u"LFO 1 Clock", u"LFO 1 Beat Division", u"LFO 2 Waveform", u"LFO 2 Rate", u"LFO 2 Global Depth", u"LFO 2 Phase", u"LFO 2 Clock", u"LFO 2 Beat Division", u"Route 1 Source", u"Route 1 Destination", u"Route 1 Amount", u"Route 2 Source", u"Route 2 Destination", u"Route 2 Amount", u"Route 3 Source", u"Route 3 Destination", u"Route 3 Amount", u"Route 4 Source", u"Route 4 Destination", u"Route 4 Amount",
            u"Distortion Enable", u"Distortion Drive", u"Distortion Tone", u"Distortion Mix", u"Distortion Output", u"Chorus Enable", u"Chorus Rate", u"Chorus Depth", u"Chorus Width", u"Chorus Mix", u"Delay Enable", u"Delay Time", u"Delay Feedback", u"Delay Mode", u"Delay Clock", u"Delay Beat Division", u"Delay Mix", u"Reverb Enable", u"Reverb Room Size", u"Reverb Decay", u"Reverb Damping", u"Reverb Width", u"Reverb Mix"
        };
        constexpr std::array steps { 3, 6, 24, 200, 100, 3, 6, 24, 200, 100, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 1, 14, 3, 0, 0, 0, 1, 14, 4, 4, 0, 4, 4, 0, 4, 4, 0, 4, 4, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 1, 14, 0, 1, 0, 0, 0, 0, 0 };
        constexpr std::array defaults { 0.0, 0.5, 0.5, 0.5, 1.0, 0.0, 0.5, 0.5, 0.5, 0.0 };
        std::array<bool, names.size()> found {};
        std::array<ParamID, names.size()> idsByName {};
        size_t legacyIndex = 0;
        const auto expectedCount = legacy ? legacyIds.size() : names.size();
        constexpr std::array<std::u16string_view, 12> added {
            u"Oscillator A Expanded Waveform", u"Oscillator A Pulse Width", u"Oscillator A Fold Drive", u"Oscillator A Organ Blend",
            u"Oscillator B Expanded Waveform", u"Oscillator B Pulse Width", u"Oscillator B Fold Drive", u"Oscillator B Organ Blend",
            u"Route 1 Expanded Destination", u"Route 2 Expanded Destination", u"Route 3 Expanded Destination", u"Route 4 Expanded Destination"
        };
        constexpr std::u16string_view layerNames[] {
            u"Oscillator A Unison Layers",
            u"Oscillator A Unison Detune",
            u"Oscillator A Unison Spread",
            u"Oscillator A Unison Blend",
            u"Oscillator A Unison Starting Phase",
            u"Oscillator A Unison Phase Randomisation",
            u"Oscillator B Unison Layers",
            u"Oscillator B Unison Detune",
            u"Oscillator B Unison Spread",
            u"Oscillator B Unison Blend",
            u"Oscillator B Unison Starting Phase",
            u"Oscillator B Unison Phase Randomisation",
            u"Sub Waveform",
            u"Sub Octave",
            u"Sub Level",
            u"Noise Type",
            u"Noise Level"
        };
        std::array<ParamID, added.size()> expandedParamIds {};
        size_t addedCount = 0, layerCount = 0;
        if (compatibility != nullptr) compatibility->clear();
        const auto appendCompatibility = [&](const ParameterInfo& info)
        {
            if (compatibility != nullptr)
            {
                compatibility->insert(compatibility->end(), {static_cast<double>(info.id), static_cast<double>(info.stepCount),
                    info.defaultNormalizedValue, static_cast<double>(info.flags), static_cast<double>(info.unitId)});
                for (const auto c : std::u16string_view(info.units)) compatibility->push_back(c);
                compatibility->push_back(0);
                if (info.stepCount > 0 || includeExpandedRecords)
                    for (int grid = 0; grid <= 120; ++grid)
                        for (double edge : {-1e-7, 0.0, 1e-7})
                        {
                            const auto u = std::clamp(grid / 120.0 + edge, 0.0, 1.0);
                            const auto plain = controller->normalizedParamToPlain(info.id, u);
                            compatibility->push_back(plain);
                            compatibility->push_back(controller->plainParamToNormalized(info.id, plain));
                            String128 text {};
                            controller->getParamStringByValue(info.id, u, text);
                            for (const auto c : std::u16string_view(text)) compatibility->push_back(c);
                            compatibility->push_back(0);
                        }
            }
        };
        for (int32 index = 0; index < controller->getParameterCount(); ++index)
        {
            ParameterInfo info {};
            require(controller->getParameterInfo(index, info) == kResultOk, "VST3 parameter metadata unavailable");
            const std::u16string_view name(info.title);
            const auto match = std::find(names.begin(), names.end(), name);
            if (match == names.end())
            {
                const auto extra = std::find(added.begin(), added.end(), name);
                if (extra != added.end())
                {
                    require(legacyIndex == names.size() && addedCount == static_cast<size_t>(std::distance(added.begin(), extra))
                            && (info.flags & ParameterInfo::kCanAutomate) != 0, "Expanded parameter ordering or automation changed");
                    if (includeExpandedRecords) appendCompatibility(info);
                    expandedParamIds[addedCount++] = info.id;
                }
                else if (const auto layer = std::find(std::begin(layerNames), std::end(layerNames), name);
                         layer != std::end(layerNames))
                {
                    require(addedCount == added.size() && layerCount == static_cast<size_t>(layer - layerNames)
                            && (info.flags & ParameterInfo::kCanAutomate) != 0, "Layer parameter ordering or automation changed");
                    ++layerCount;
                }
                continue;
            }
            appendCompatibility(info);

            const auto i = static_cast<size_t>(std::distance(names.begin(), match));
            require(i < expectedCount, "Legacy module exposed an unexpected parameter");
            if (i < legacyIds.size())
                legacyIds[legacyIndex++] = info.id;
            require(!found[i] && (info.flags & ParameterInfo::kCanAutomate) != 0,
                    "Missing automation flag or duplicate VST3 parameter");
            if (info.stepCount != steps[i]
                || (i < defaults.size() && std::abs(info.defaultNormalizedValue - defaults[i]) >= 0.0001))
                throw std::runtime_error("Incorrect VST3 metadata for control " + std::to_string(i)
                                         + ": steps=" + std::to_string(info.stepCount)
                                         + ", default=" + std::to_string(info.defaultNormalizedValue));
            found[i] = true;
            idsByName[i] = info.id;
        }

        require(addedCount == (expandedCandidate ? added.size() : 0), "Compiled expanded parameter count changed");
        require(layerCount == (includesLayers ? std::size(layerNames) : 0), "Compiled layer parameter count changed");
        juce::Component host;
        std::unique_ptr<IPlugView, decltype(release)> view(nullptr, release);
        if (showEditor)
        {
            host.addToDesktop(juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
            host.setBounds(-20000, -20000, 1120, 740);
            host.setVisible(true);
            view.reset(controller->createView(ViewType::kEditor));
            require(view != nullptr && view->attached(host.getWindowHandle(), kPlatformTypeHWND) == kResultOk,
                    "Compiled VST3 production editor did not attach");
            if (monitorSource > 0) selectCompiledMonitorSource(host.getWindowHandle(), monitorSource);
        }
        if (migratedPatch != nullptr)
        {
            StateStream stream(*migratedPatch);
            require(component->setState(&stream) == kResultOk, "Compiled module could not restore accepted v0.6.4 state");
        }
        rendered = renderModule(*component, nullptr);
        EffectAutomation automation(idsByName);
        wet = renderModule(*component, &automation);
        if (timings != nullptr) timeCompiled(*component, automation, *timings);
        if (shaped != nullptr)
        {
            shaped->clear();
            for (int wave = 0; wave < 7; ++wave)
            {
                const auto legacyWave = wave < 4 ? wave / 3.0 : 0.0;
                const auto expansion = wave >= 4 ? (wave - 3) / 3.0 : 0.0;
                automation.set(idsByName[0], legacyWave);
                automation.set(idsByName[5], legacyWave);
                automation.set(idsByName[9], 0.62);
                for (size_t i : {0u, 4u})
                {
                    automation.set(expandedParamIds[i], expansion);
                    automation.set(expandedParamIds[i + 1], i == 0 ? 0.33 : 0.67);
                    automation.set(expandedParamIds[i + 2], i == 0 ? 0.98 : 0.64);
                    automation.set(expandedParamIds[i + 3], i == 0 ? 0.95 : 0.72);
                }
                automation.set(idsByName[34], 0.25);
                automation.set(idsByName[36], 0.9);
                automation.set(expandedParamIds[8], wave == 4 ? 0.5 : 0);
                const auto render = renderModule(*component, &automation);
                shaped->insert(shaped->end(), render.begin(), render.end());
            }
        }
        if (savedPatch != nullptr)
        {
            StateStream stream;
            require(component->getState(&stream) == kResultOk && stream.bytes.getSize() > 0, "Could not export v0.6.4 plug-in state");
            *savedPatch = stream.bytes;
        }
        require(wet.size() > rendered.size() && (migratedPatch != nullptr
                || !std::equal(rendered.begin(), rendered.begin() + 3072, wet.begin())),
                "Compiled effect automation did not change the output");
        if (view != nullptr)
        {
            require(view->removed() == kResultOk, "Compiled VST3 editor failed to detach");
            view.reset();
        }
        controllerConnection->disconnect(componentConnection.get());
        controller->terminate();
        component->terminate();
        require(std::all_of(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(expectedCount), [](bool item) { return item; }),
                "Missing one or more synth parameters in the compiled VST3");
    }
    require(exit(), "VST3 module shutdown failed");
    return legacyIds;
}

}

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    try
    {
        if (argc == 3 && juce::String(argv[1]) == "--render-editor")
            return renderProductionEditor(juce::File(argv[2]));
        if (argc == 3 && juce::String(argv[1]) == "--verify-stratum-presets")
            return verifyStratumPresets(juce::File(argv[2]));
        if (argc == 2 && juce::String(argv[1]) == "--profile-production-modulation")
            return profileProductionModulation();
        if (argc == 3 && juce::String(argv[1]) == "--render-production-modulation")
            return renderProductionModulation(juce::File(argv[2]));
        if (argc == 2 && juce::String(argv[1]) == "--profile-expanded")
            return profileExpandedProduction();
        if (argc == 2 && juce::String(argv[1]) == "--test-layers")
        {
            testVoiceLayers();
            return 0;
        }
        if (argc == 2 && juce::String(argv[1]) == "--layer-heap")
            return testLayerHeapStress();
        if (argc == 3 && juce::String(argv[1]) == "--render-layers")
            return renderLayerProduction(juce::File(argv[2]));
        if (argc == 2 && juce::String(argv[1]) == "--profile-unison")
            return profileUnisonProduction(false);
        if (argc == 2 && juce::String(argv[1]) == "--profile-unison-critical")
            return profileUnisonProduction(true);
        if (argc == 3 && juce::String(argv[1]) == "--render-expanded")
            return renderExpandedProduction(juce::File(argv[2]));
        if (argc == 2 && juce::String(argv[1]) == "--test-expanded")
        {
            testExpandedWaveforms();
            testExpandedEditor();
            return 0;
        }
        if (argc == 2 && juce::String(argv[1]) == "--profile-advanced-monitor")
        {
            profileMonitorComponents();
            return profileAdvancedMonitor();
        }
        if (argc == 3 && juce::String(argv[1]) == "--render-advanced-monitor")
            return renderAdvancedMonitor(juce::File(argv[2]));
        if (argc == 2 && juce::String(argv[1]) == "--profile-production-live")
            return profileProductionLive();
        if (argc == 3 && juce::String(argv[1]) == "--render-production-live")
            return renderProductionLive(juce::File(argv[2]));
        if (argc == 3 && juce::String(argv[1]) == "--render-live-prototypes")
            return renderAnalysisPrototypes(juce::File(argv[2]));
        if (argc == 4 && juce::String(argv[3]) == "--profile-compiled-v070")
        {
            std::array<std::vector<CompiledTiming>, 2> timings;
            for (auto& group : timings)
                for (double rate : {44100., 48000., 96000., 192000.})
                    for (int size : {32, 64, 97})
                        group.push_back({rate, size, {}});
            std::vector<float> dry, wet;
            for (int round = 0; round < 4; ++round)
                for (int turn = 0; turn < 2; ++turn)
                {
                    const auto variant = static_cast<size_t>((round + turn) % 2);
                    testVst3(argv[variant + 1], false, dry, wet, false, 0, nullptr, true, nullptr, nullptr,
                             false, variant == 0, &timings[variant]);
                }
            std::cout << "rate,samples,variant,median_us,p95_us,p99_us,max_us,misses,callbacks\n";
            for (size_t i = 0; i < timings[0].size(); ++i)
                for (size_t variant = 0; variant < timings.size(); ++variant)
                {
                    auto& fixture = timings[variant][i];
                    auto& t = fixture.microseconds;
                    std::sort(t.begin(), t.end());
                    const auto deadline = fixture.size * 1e6 / fixture.rate;
                    const auto misses = std::distance(std::upper_bound(t.begin(), t.end(), deadline), t.end());
                    std::cout << fixture.rate << ',' << fixture.size << ',' << (variant == 0 ? "v071" : "v070")
                              << ',' << t[t.size() / 2] << ',' << t[t.size() * 95 / 100] << ',' << t[t.size() * 99 / 100]
                              << ',' << t.back() << ',' << misses << ',' << t.size() << '\n';
                }
            return 0;
        }
        const bool compareV070 = argc == 4 && juce::String(argv[3]) == "--baseline-v070";
        require(argc == 2 || argc == 3 || compareV070, "Expected the VST3 binary path and optional STRATUM v0.6.1 baseline");
        testOscillators();
        std::cout << "PASS: waveform shapes, alias reduction, tuning and automation smoothing\n";
        testProcessor();
        std::cout << "PASS: MIDI timing, velocity, eight voices, stereo, release, oscillator mix and ten automatable parameters with state recall\n";
        testVoiceEngine();
        testModulationEngine();
        testEffectsEngine();
        testProductionEditor();
        testOutputAnalysis();
        testProductionLive();
        testModulationTelemetry();
        testProductionModulation();
        testAdvancedMonitoring();
        testAdvancedMonitorEditor();
        testExpandedWaveforms();
        testExpandedEditor();
        testVoiceLayers();
        std::vector<float> currentAudio, currentWet;
        std::vector<double> currentCompatibility, baselineCompatibility;
        std::vector<float> shapes, baselineShapes;
        const auto legacyIds = testVst3(argv[1], false, currentAudio, currentWet, false, 0, &currentCompatibility,
                                       true, nullptr, nullptr, compareV070, true, nullptr, compareV070 ? &shapes : nullptr);
        std::cout << "PASS: compiled VST3 MIDI inputs, 81 preserved controls and 17 appended controls\n";
        if (argc >= 3)
        {
            juce::MemoryBlock acceptedPatch;
            std::vector<float> legacyAudio, legacyWet;
            require(legacyIds == testVst3(argv[2], juce::File(argv[2]).getFileNameWithoutExtension() != "Oscira", legacyAudio, legacyWet, false, 0, &baselineCompatibility, compareV070, &acceptedPatch, nullptr, compareV070, false, nullptr, compareV070 ? &baselineShapes : nullptr), "A legacy VST3 automation ID changed");
            if (compareV070)
            {
                require(shapes.size() == baselineShapes.size() && !shapes.empty()
                        && std::memcmp(shapes.data(), baselineShapes.data(), shapes.size() * sizeof(float)) == 0,
                        "A compiled legacy waveform or shape render changed");
                std::cout << "PASS: all seven compiled waveform renders, shaping and PWM match v0.7.0 sample for sample\n";
            }
            require(currentCompatibility == baselineCompatibility, "A compiled legacy parameter record or conversion changed");
            require(currentAudio.size() == legacyAudio.size()
                    && std::memcmp(currentAudio.data(), legacyAudio.data(), currentAudio.size() * sizeof(float)) == 0,
                    "VST3 audio changed with all effects bypassed");
            require(currentWet.size() == legacyWet.size()
                    && std::memcmp(currentWet.data(), legacyWet.data(), currentWet.size() * sizeof(float)) == 0,
                    "VST3 audio changed with all four effects and long tails");
            std::vector<float> editorAudio, editorWet;
            require(testVst3(argv[1], false, editorAudio, editorWet, true) == legacyIds
                    && editorAudio.size() == legacyAudio.size() && editorWet.size() == legacyWet.size()
                    && std::memcmp(editorAudio.data(), legacyAudio.data(), legacyAudio.size() * sizeof(float)) == 0
                    && std::memcmp(editorWet.data(), legacyWet.data(), legacyWet.size() * sizeof(float)) == 0,
                    "VST3 editor-open renders changed against the accepted baseline");
            std::cout << "PASS: compiled baseline and candidate dry and all-effects plus active modulation renders match bit for bit with editor closed and attached\n";
            for (int source = 1; source <= 5; ++source)
            {
                require(testVst3(argv[1], false, editorAudio, editorWet, true, source) == legacyIds
                        && editorAudio.size() == legacyAudio.size() && editorWet.size() == legacyWet.size()
                        && std::memcmp(editorAudio.data(), legacyAudio.data(), legacyAudio.size() * sizeof(float)) == 0
                        && std::memcmp(editorWet.data(), legacyWet.data(), legacyWet.size() * sizeof(float)) == 0,
                        "Compiled monitored VST3 changed audio against the accepted baseline");
                std::cout << "PASS: compiled monitor source " << source << " exact baseline audio\n";
            }
            std::vector<float> baselineRestored, baselineRestoredWet, candidateRestored, candidateRestoredWet;
            testVst3(argv[2], false, baselineRestored, baselineRestoredWet, false, 0, nullptr, compareV070, nullptr, &acceptedPatch, false, false);
            testVst3(argv[1], false, candidateRestored, candidateRestoredWet, false, 0, nullptr, true, nullptr, &acceptedPatch);
            require(candidateRestored.size() == baselineRestored.size() && candidateRestoredWet.size() == baselineRestoredWet.size()
                    && std::memcmp(candidateRestored.data(), baselineRestored.data(), baselineRestored.size() * sizeof(float)) == 0
                    && std::memcmp(candidateRestoredWet.data(), baselineRestoredWet.data(), baselineRestoredWet.size() * sizeof(float)) == 0,
                    "Migrated accepted v0.6.4 VST3 patch did not render identically");
            std::cout << "PASS: actual " << (compareV070 ? "v0.7.0" : "v0.6.4")
                      << " VST3 state restores and renders bit-identically in the candidate\n";
            std::cout << "PASS: " << (compareV070 ? 81 : 69)
                      << " compiled parameter records and sampled normalised conversions match the baseline\n";
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
