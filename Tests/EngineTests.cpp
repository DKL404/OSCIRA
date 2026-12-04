#include "PluginProcessor.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <functional>
#include <stdexcept>
#include <string_view>
#define NOMINMAX
#include <Windows.h>
#include <Psapi.h>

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
void testDistortionQualification(bool precision = false);
void testPrecision();
void testParametricEq();
int qualifyFoundations(const juce::File&);
int renderEqEditor(const juce::File&);
int renderDistortionQualification(const juce::File&);
int stressDistortionQualification();
int testLayerHeapStress();
int renderLayerProduction(const juce::File&);
int renderExpandedProduction(const juce::File&);
void testAdvancedMonitoring();
void selectCompiledMonitorSource(void*, int);
void setCompiledCharacterMacro(void*, double);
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
    require(synth.getParameters().size() == 136, "Expected 136 host parameters");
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

#include "ReverbQualification.inc"

juce::File reverbQualificationFolder;
bool reverbDriveOnly = false;
juce::File originalFactoryRecipes;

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

bool fingerprintAudio = false;
bool exerciseAutomation = false;
bool variableBlocks = false;
bool recordMemory = false;
bool delayAlignedNoise = false;
int noiseStartShift = 0;

void memoryMark(const char* label)
{
    if (!recordMemory) return;
    PROCESS_MEMORY_COUNTERS_EX counters {};
    counters.cb = sizeof(counters);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
        std::cout << "memory," << label << ',' << counters.PrivateUsage << ','
                  << counters.WorkingSetSize << ',' << counters.PeakPagefileUsage << '\n';
}

void moduleMemory(void* module)
{
    if (!recordMemory) return;
    auto process = GetCurrentProcess();
    MODULEINFO info {};
    SYSTEM_INFO system {};
    GetSystemInfo(&system);
    if (!K32GetModuleInformation(process, static_cast<HMODULE>(module), &info, sizeof(info))) return;
    std::vector<PSAPI_WORKING_SET_EX_INFORMATION> pages((info.SizeOfImage + system.dwPageSize - 1) / system.dwPageSize);
    for (size_t i = 0; i < pages.size(); ++i)
        pages[i].VirtualAddress = static_cast<char*>(info.lpBaseOfDll) + i * system.dwPageSize;
    if (!K32QueryWorkingSetEx(process, pages.data(), static_cast<DWORD>(pages.size() * sizeof(pages[0])))) return;
    size_t resident = 0, shared = 0;
    for (const auto& page : pages)
    {
        resident += page.VirtualAttributes.Valid ? system.dwPageSize : 0;
        shared += page.VirtualAttributes.Valid && page.VirtualAttributes.Shared ? system.dwPageSize : 0;
    }
    std::cout << "image,mapped-resident-shared," << info.SizeOfImage << ',' << resident << ',' << shared << '\n';
}

void timeCompiled(vst::IComponent& component, EffectAutomation& automation, std::vector<CompiledTiming>& timings, const std::array<vst::ParamID, 7>& distortionIds, vst::ParamID mixId, const std::array<vst::ParamID, 31>& eqIds, bool automateEq)
{
    using namespace Steinberg;
    vst::IAudioProcessor* raw = nullptr;
    require(component.queryInterface(INLINE_UID_OF(vst::IAudioProcessor), reinterpret_cast<void**>(&raw)) == kResultOk,
            "Timed VST3 audio processor unavailable");
    const auto release = [](auto* object) { object->release(); };
    std::unique_ptr<vst::IAudioProcessor, decltype(release)> audio(raw, release);
    std::array<float, 256> left {}, right {};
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
        vst::ProcessSetup setup {vst::kRealtime, vst::kSample32, 256, fixture.rate};
        require(audio->setupProcessing(setup) == kResultOk
                && component.activateBus(vst::kAudio, vst::kOutput, 0, true) == kResultOk
                && component.activateBus(vst::kEvent, vst::kInput, 0, true) == kResultOk
                && component.setActive(true) == kResultOk && audio->setProcessing(true) == kResultOk,
                "Could not initialise compiled timing fixture");
        render.numSamples = fixture.size;
        constexpr int warmup = 256;
        const auto measured = fingerprintAudio ? 2048 : fixture.rate == 192000 && fixture.size == 32 ? 100000 : 16384;
        std::uint64_t fingerprint = 14695981039346656037ull;
        fixture.microseconds.reserve(fixture.microseconds.size() + measured);
        for (int block = 0; block < warmup + (variableBlocks ? 4 * measured : measured); ++block)
        {
            if (block % 48 == 0) juce::Timer::callPendingTimersSynchronously();
            if (recordMemory && (block % 512 == 132 || block % 512 == 260))
                memoryMark("transition");
            if (variableBlocks) render.numSamples = std::array<int,4>{32,64,97,256}[size_t(block % 4)];
            const auto phase = block % 2048;
            render.inputParameterChanges = block == 0 ? &automation : nullptr;
            if (exerciseAutomation && !automateEq)
            {
                const auto step = block % 512;
                const auto cycle = block / 512;
                if (step == 0 || step == 32 || step == 64 || step == 128 || step == 256 || step == 384)
                {
                    const bool active = step >= 64 && step < 384;
                    automation.set(distortionIds[0], active ? 1 : 0);
                    automation.set(distortionIds[1], cycle % 2 ? .27 : .8);
                    automation.set(distortionIds[4], step >= 128 ? .31 : .84);
                    automation.set(distortionIds[2], active && step >= 128 ? 1 : 0);
                    automation.set(distortionIds[3], active && step >= 256 ? 1 : 0);
                    automation.set(distortionIds[5], cycle % 2 ? .44 : .77);
                    automation.set(distortionIds[6], cycle % 2 ? .63 : .25);
                    automation.set(mixId, step == 384 ? 0 : step == 256 ? .42 : .86);
                    render.inputParameterChanges = &automation;
                }
            }
            if (automateEq && block % 17 == 0)
            {
                for (size_t band = 0; band < 6; ++band)
                {
                    const auto index = 1 + band*5;
                    automation.set(eqIds[index+1], double((block/17 + band) % 6)/5);
                    automation.set(eqIds[index+2], .12 + .75*double((block/17 + band*3)%23)/22);
                    automation.set(eqIds[index+3], .45 + .1*double((block/17 + band)%5)/4);
                    automation.set(eqIds[index+4], .18 + .42*double((block/17 + band)%9)/8);
                }
                render.inputParameterChanges = &automation;
            }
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
            if (block >= warmup && (!variableBlocks || render.numSamples == fixture.size))
            {
                fixture.microseconds.push_back(elapsed);
                if (fingerprintAudio)
                    for (int i = 0; i < fixture.size; ++i)
                    {
                        if (delayAlignedNoise)
                        {
                            const auto frame = block * fixture.size + i;
                            const auto first = warmup * fixture.size + noiseStartShift;
                            const auto last = (warmup + measured) * fixture.size - 49 + noiseStartShift;
                            if (frame < first || frame >= last) continue;
                        }
                        for (const auto sample : {left[size_t(i)], right[size_t(i)]})
                        {
                            std::uint32_t bits;
                            std::memcpy(&bits, &sample, sizeof(bits));
                            fingerprint = (fingerprint ^ bits) * 1099511628211ull;
                        }
                    }
            }
        }
        if (fingerprintAudio)
            std::cout << "audio," << fixture.rate << ',' << fixture.size << ',' << fingerprint << '\n';
        memoryMark("armed-rate-complete");
        audio->setProcessing(false);
        component.setActive(false);
    }
}

void timeSerial441(vst::IComponent& first, Steinberg::IPluginFactory& factory, const Steinberg::TUID classId, EffectAutomation& automation, int variant)
{
    using namespace Steinberg;
    const auto cleanup = [](auto* object) { if (object != nullptr) object->release(); };
    std::array<std::unique_ptr<vst::IComponent, decltype(cleanup)>, 2> extra {{
        {nullptr, cleanup}, {nullptr, cleanup}
    }};
    for (auto& item : extra)
    {
        vst::IComponent* raw = nullptr;
        require(factory.createInstance(classId, INLINE_UID_OF(vst::IComponent), reinterpret_cast<void**>(&raw)) == kResultOk,
                "Could not instantiate serial VST3 fixture");
        item.reset(raw);
        require(item->initialize(nullptr) == kResultOk, "Serial VST3 initialise failed");
    }
    std::array<vst::IComponent*, 3> components { &first, extra[0].get(), extra[1].get() };
    std::array<std::unique_ptr<vst::IAudioProcessor, decltype(cleanup)>, 3> audio {{
        {nullptr, cleanup}, {nullptr, cleanup}, {nullptr, cleanup}
    }};
    std::array<std::array<float, 256>, 2> channels {};
    float* pointers[] {channels[0].data(),channels[1].data()};
    vst::AudioBusBuffers output;
    output.numChannels=2;output.channelBuffers32=pointers;
    vst::ProcessData render;
    render.processMode=vst::kRealtime;render.symbolicSampleSize=vst::kSample32;
    render.numOutputs=1;render.outputs=&output;render.numSamples=256;
    NoteEvents notes;render.inputEvents=&notes;
    for (size_t i = 0; i < components.size(); ++i)
    {
        auto& c = *components[i];
        vst::IAudioProcessor* p = nullptr;
        require(c.queryInterface(INLINE_UID_OF(vst::IAudioProcessor), reinterpret_cast<void**>(&p)) == kResultOk, "Missing serial processor");
        audio[i].reset(p);
        vst::ProcessSetup setup {vst::kRealtime,vst::kSample32,256,44100.0};
        require(p->setupProcessing(setup)==kResultOk && c.activateBus(vst::kAudio,vst::kOutput,0,true)==kResultOk
                && c.activateBus(vst::kEvent,vst::kInput,0,true)==kResultOk && c.setActive(true)==kResultOk
                && p->setProcessing(true)==kResultOk,"Serial VST3 setup failed");
    }
    std::vector<double> single, series;
    constexpr int warmup = 256, count = 2048;
    single.reserve(count*3);series.reserve(count);
    for (int block=0;block<warmup+count;++block)
    {
        const auto position=block%512;
        render.inputParameterChanges=block==0?&automation:nullptr;
        notes.count=position==0||position==450?8:0;
        for (int i=0;i<notes.count;++i)
        {
            auto& note=notes.events[size_t(i)];note={};
            if(position==0){note.type=vst::Event::kNoteOnEvent;note.noteOn.pitch=static_cast<int16>(48+i);note.noteOn.noteId=i;note.noteOn.velocity=.63f;}
            else {note.type=vst::Event::kNoteOffEvent;note.noteOff.pitch=static_cast<int16>(48+i);note.noteOff.noteId=i;}
        }
        if(block%16==0)juce::Timer::callPendingTimersSynchronously();
        auto group=std::chrono::steady_clock::now();
        for(auto& p : audio)
        {
            auto start=std::chrono::steady_clock::now();
            require(p->process(render)==kResultOk,"Serial VST3 process failed");
            if(block>=warmup)single.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
        }
        if(block>=warmup)series.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-group).count());
    }
    auto report=[variant](auto& times,const char* scope)
    {
        std::sort(times.begin(),times.end());
        auto n=times.size();
        auto misses=times.end()-std::upper_bound(times.begin(),times.end(),256e6/44100);
        std::cout<<scope<<",44100,256,"<<variant<<','<<times[n/2]<<','<<times[n*95/100]<<','<<times[n*99/100]<<','
                 <<times.back()<<','<<misses<<','<<n<<'\n';
    };
    report(single,"serial-individual");report(series,"serial-group");
    for(size_t i=0;i<audio.size();++i){audio[i]->setProcessing(false);components[i]->setActive(false);audio[i].reset();}
    for(auto& item:extra)item->terminate();
}

std::vector<float> renderModule(vst::IComponent& component, vst::IParameterChanges* automation,
                                const std::function<vst::IParameterChanges*(int)>& timeline = {}, float minimumPeak = .05f)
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
    const int blocks = timeline ? 108 : automation == nullptr ? 3 : 48;
    const int length = timeline ? 96 : blockSize;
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
    render.numSamples = length;
    render.numOutputs = 1;
    render.outputs = &output;
    render.inputEvents = &notes;

    for (int block = 0; block < blocks; ++block)
    {
        render.inputParameterChanges = timeline ? timeline(block) : block == 0 ? automation : nullptr;
        notes.count = timeline ? (block == 0 || block == 96 ? 1 : 0) : block < 2 ? static_cast<int32>(notes.events.size()) : 0;
        for (int i = 0; i < notes.count; ++i)
        {
            auto& event = notes.events[static_cast<size_t>(i)];
            event = {};
            event.sampleOffset = 13 + i * 97;
            event.type = block == 0 ? vst::Event::kNoteOnEvent : vst::Event::kNoteOffEvent;
            if (block == 0)
            {
                event.noteOn.pitch = static_cast<int16>(timeline ? 71 : 55 + i);
                event.noteOn.noteId = i;
                event.noteOn.velocity = timeline ? 0.45f : 0.8f;
            }
            else
            {
                event.noteOff.pitch = static_cast<int16>(timeline ? 71 : 55 + i);
                event.noteOff.noteId = i;
            }
        }
        require(audio->process(render) == kResultOk, "Compiled VST3 could not render a note sequence");
        samples.insert(samples.end(), left.begin(), left.begin() + length);
        samples.insert(samples.end(), right.begin(), right.begin() + length);
    }

    audio->setProcessing(false);
    component.setActive(false);
    float peak = 0;
    for (float sample : samples) peak = std::max(peak, std::abs(sample));
    if (peak <= (timeline ? 0.001f : minimumPeak))
        throw std::runtime_error("Compiled VST3 produced no audible samples (peak " + std::to_string(peak) + ")");
    return samples;
}

std::array<Steinberg::Vst::ParamID, 69> testVst3(const char* modulePath, bool legacy, std::vector<float>& rendered, std::vector<float>& wet, bool showEditor = false, int monitorSource = 0,
    std::vector<double>* compatibility = nullptr, bool expandedCandidate = true, juce::MemoryBlock* savedPatch = nullptr, const juce::MemoryBlock* migratedPatch = nullptr, bool includeExpandedRecords = false, bool includesLayers = true, std::vector<CompiledTiming>* timings = nullptr, std::vector<float>* shaped = nullptr, bool includesDistortion = true, int profileMode = 0, unsigned expectedLatency = 0, bool captureInitialState = false, bool precisionTransitions = false, bool dumpParameterRecords = false, bool expectEq = false, float minimumPeak = .05f)
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    std::array<ParamID, 69> legacyIds {};
    juce::DynamicLibrary module;
    memoryMark("pre-module");
    require(module.open(modulePath), "Could not load the compiled VST3 module");
    memoryMark("module-open");
    moduleMemory(module.getNativeHandle());
    const auto init = reinterpret_cast<bool (*)()>(module.getFunction("InitDll"));
    const auto exit = reinterpret_cast<bool (*)()>(module.getFunction("ExitDll"));
    const auto getFactory = reinterpret_cast<GetFactoryProc>(module.getFunction("GetPluginFactory"));
    require(init != nullptr && exit != nullptr && getFactory != nullptr && init(), "VST3 entry points failed");
    const auto release = [](auto* object) { if (object != nullptr) object->release(); };
    {
        std::unique_ptr<IPluginFactory, decltype(release)> factory(getFactory(), release);
        require(factory != nullptr, "VST3 factory missing");
        IComponent* rawComponent = nullptr;
        TUID componentClass {};
        for (int32 i = 0; i < factory->countClasses(); ++i)
        {
            PClassInfo info {};
            if (factory->getClassInfo(i, &info) == kResultOk && std::strcmp(info.category, kVstAudioEffectClass) == 0)
            {
                require(factory->createInstance(info.cid, INLINE_UID_OF(IComponent),
                                                reinterpret_cast<void**>(&rawComponent)) == kResultOk,
                        "Could not instantiate the VST3 component");
                std::memcpy(componentClass, info.cid, sizeof(TUID));
                break;
            }
        }

        std::unique_ptr<IComponent, decltype(release)> component(rawComponent, release);
        require(component != nullptr && component->initialize(nullptr) == kResultOk, "VST3 component failed to initialise");
        memoryMark("component-created");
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

        if (dumpParameterRecords)
        {
            std::cout.precision(17);
            int record = 0;
            for (int32 index = 0; index < controller->getParameterCount(); ++index)
            {
                ParameterInfo info {};
                require(controller->getParameterInfo(index, info) == kResultOk, "Cannot enumerate parameter record");
                if ((info.flags & ParameterInfo::kIsBypass) != 0) continue;
                const auto name = juce::String(juce::CharPointer_UTF16(reinterpret_cast<const juce::CharPointer_UTF16::CharType*>(info.title))).toStdString();
                std::cout << "record," << record++ << ',' << info.id << ',' << name << ',' << info.stepCount
                          << ',' << info.flags << ',' << info.defaultNormalizedValue;
                for (double value : {0., .125, .25, .5, .75, .875, 1.})
                {
                    String128 label {};
                    require(controller->getParamStringByValue(info.id, value, label) == kResultOk, "No native display conversion");
                    const auto display = juce::String(juce::CharPointer_UTF16(reinterpret_cast<const juce::CharPointer_UTF16::CharType*>(label)));
                    std::cout << ',' << controller->normalizedParamToPlain(info.id, value)
                              << ",\"" << display.replace("\"", "\"\"").toStdString() << "\"";
                }
                std::cout << '\n';
            }
        }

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
        constexpr std::u16string_view distortionNames[] {u"Distortion Algorithm", u"Crush Bit Depth", u"Distortion Pre High-pass Enable", u"Distortion Post Low-pass Enable", u"Crush Rate", u"Distortion Pre High-pass Cutoff", u"Distortion Post Low-pass Cutoff"};
        std::array<ParamID, std::size(layerNames)> layerParamIds {};
        std::array<ParamID, std::size(distortionNames)> distortionParamIds {};
        size_t addedCount = 0, layerCount = 0, distortionCount = 0, eqCount = 0;
        std::array<ParamID, 31> eqParamIds {};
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
            if (name.substr(0, 3) == u"EQ ")
            {
                require(distortionCount == std::size(distortionNames) && eqCount < eqParamIds.size()
                        && (info.flags & ParameterInfo::kCanAutomate) != 0, "EQ ordering or automation changed");
                constexpr std::array fields {"Enable", "Type", "Frequency", "Gain", "Q"};
                constexpr std::array stepCounts {1, 5, 0, 0, 0};
                const auto slot = eqCount == 0 ? 0 : (eqCount-1)%5;
                const auto expected = eqCount == 0 ? juce::String("EQ Enable")
                    : "EQ Band " + juce::String((eqCount-1)/5+1) + " " + fields[slot];
                const auto native = juce::String(juce::CharPointer_UTF16(reinterpret_cast<const juce::CharPointer_UTF16::CharType*>(info.title)));
                require(native == expected, "EQ parameter name or count changed");
                if (slot < 2) require(info.stepCount == stepCounts[slot], "EQ discrete step metadata changed");
                eqParamIds[eqCount++] = info.id;
                continue;
            }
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
                    if (includeExpandedRecords && includesLayers) appendCompatibility(info);
                    layerParamIds[layerCount++] = info.id;
                }
                else if (const auto distortion = std::find(std::begin(distortionNames), std::end(distortionNames), name);
                         distortion != std::end(distortionNames))
                {
                    require(layerCount == std::size(layerNames) && distortionCount == static_cast<size_t>(distortion - distortionNames)
                            && (info.flags & ParameterInfo::kCanAutomate) != 0, "Provisional distortion ordering changed");
                    distortionParamIds[distortionCount++] = info.id;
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
        require(distortionCount == (includesDistortion ? std::size(distortionNames) : 0), "Qualification parameter count changed");
        require(eqCount == (expectEq ? 31u : 0u), "Expected 31 appended EQ parameters");
        vst::IAudioProcessor* latencyQuery = nullptr;
        require(component->queryInterface(INLINE_UID_OF(vst::IAudioProcessor), reinterpret_cast<void**>(&latencyQuery)) == kResultOk,
                "VST3 host latency interface unavailable");
        const auto hostLatency = latencyQuery->getLatencySamples();
        std::unique_ptr<IAudioProcessor, decltype(release)> latencyProcessor(latencyQuery, release);
        require(hostLatency == expectedLatency, "Declared VST3 host latency changed");
        if (expectedLatency != 0 && timings == nullptr)
        {
            require(component->activateBus(kAudio, kOutput, 0, true) == kResultOk, "Precision output bus activation failed");
            for (double rate : {44100., 48000., 96000., 192000.})
            {
                ProcessSetup setup { kOffline, kSample32, 97, rate };
                require(latencyProcessor->setupProcessing(setup) == kResultOk
                        && latencyProcessor->getLatencySamples() == expectedLatency
                        && component->setActive(true) == kResultOk
                        && latencyProcessor->getLatencySamples() == expectedLatency
                        && latencyProcessor->setProcessing(true) == kResultOk, "Precision latency changed on activation or rate change");
                std::array<float, 97> left {}, right {};
                float* channels[] {left.data(), right.data()};
                AudioBusBuffers bus;
                bus.numChannels = 2;
                bus.channelBuffers32 = channels;
                ProcessData block;
                block.processMode = kOffline;
                block.symbolicSampleSize = kSample32;
                block.numOutputs = 1;
                block.outputs = &bus;
                for (int length : {32, 97, 64})
                {
                    block.numSamples = length;
                    require(latencyProcessor->process(block) == kResultOk
                            && latencyProcessor->getLatencySamples() == expectedLatency, "Precision latency changed during offline variable-block processing");
                }
                require(latencyProcessor->setProcessing(false) == kResultOk
                        && component->setActive(false) == kResultOk
                        && latencyProcessor->getLatencySamples() == expectedLatency, "Precision latency changed after deactivation");
            }
            std::cout << "PASS: latency before/after activation, offline processing and four sample-rate changes\n";
        }
        std::cout << "PASS: declared VST3 host latency " << hostLatency << " samples\n";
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
            if (expectEq)
            {
                StratumProcessor edited(true);
                edited.parameters.state.getParameter(Parameters::eqEnableId)->setValueNotifyingHost(1);
                edited.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqBandEnabled))->setValueNotifyingHost(1);
                juce::MemoryBlock state;
                edited.getStateInformation(state);
                StateStream dirty(state);
                require(component->setState(&dirty) == kResultOk, "Compiled edited EQ state could not be set");
            }
            StateStream stream(*migratedPatch);
            require(component->setState(&stream) == kResultOk, "Compiled module could not restore accepted patch state");
            require(latencyProcessor->getLatencySamples() == expectedLatency, "VST3 latency changed after state restoration");
        }
        if (captureInitialState && savedPatch != nullptr)
        {
            StateStream stream;
            require(component->getState(&stream) == kResultOk && stream.bytes.getSize() > 0, "Could not export original dry patch");
            *savedPatch = stream.bytes;
        }
        rendered = renderModule(*component, nullptr, {}, minimumPeak);
        EffectAutomation automation(idsByName);
        wet = renderModule(*component, &automation, {}, minimumPeak);
        require(latencyProcessor->getLatencySamples() == expectedLatency, "VST3 latency changed after note rendering");
        memoryMark("warm-instance");
        moduleMemory(module.getNativeHandle());
        if (timings != nullptr)
        {
            if (profileMode != 0)
            {
                for (auto i : {0u, 6u}) automation.set(layerParamIds[i], 1);
                automation.set(idsByName[9], .62);
                automation.set(layerParamIds[14], .28);
                automation.set(layerParamIds[15], 1);
                automation.set(layerParamIds[16], .20);
                if (profileMode == 11)
                {
                    for (auto index : {46u, 51u, 56u, 63u})
                        automation.set(idsByName[index], 0);
                }
                else if (profileMode >= 12)
                {
                    automation.set(eqParamIds[0], 1);
                    for (size_t band = 0; band < (profileMode == 12 ? 1u : 6u); ++band)
                    {
                        const auto first = 1 + band*5;
                        automation.set(eqParamIds[first],1);
                        automation.set(eqParamIds[first+1],0);
                        automation.set(eqParamIds[first+2], .22 + .1*band);
                        automation.set(eqParamIds[first+3],band%2 ? .61 : .41);
                        automation.set(eqParamIds[first+4], .35);
                    }
                }
                else if (profileMode >= 3)
                {
                    automation.set(distortionParamIds[0], profileMode != 6 && profileMode != 7 ? 1 : 0);
                    automation.set(distortionParamIds[2], profileMode <= 5 || profileMode == 9 ? 1 : 0);
                    automation.set(distortionParamIds[3], profileMode <= 5 || profileMode == 10 ? 1 : 0);
                    automation.set(idsByName[46], profileMode == 7 ? 0 : 1);
                    automation.set(idsByName[49], profileMode == 4 ? .5 : profileMode == 5 ? 0 : 1);
                }
            }
            if (profileMode != 0 && timings->empty())
                timeSerial441(*component, *factory, componentClass, automation, profileMode);
            else
                timeCompiled(*component, automation, *timings, distortionParamIds, idsByName[49], eqParamIds, profileMode == 14);
        }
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
        if (precisionTransitions)
        {
            const auto measure = [&](int scenario)
            {
                EffectAutomation controls(idsByName);
                for (auto i : {0u, 5u, 9u, 10u, 34u, 37u, 40u, 43u, 51u, 56u, 63u}) controls.set(idsByName[i], 0);
                for (auto i : {36u, 39u, 42u, 45u}) controls.set(idsByName[i], .5);
                controls.set(idsByName[4], .4);
                controls.set(idsByName[16], 1);
                controls.set(idsByName[47], 0);
                controls.set(idsByName[48], 1);
                controls.set(idsByName[50], 2.0 / 3.0);
                controls.set(distortionParamIds[1], 1);
                controls.set(distortionParamIds[4], 1);
                controls.set(distortionParamIds[2], 0);
                controls.set(distortionParamIds[3], 0);
                const auto timeline = [&](int block) -> vst::IParameterChanges*
                {
                    const bool after = block >= 34;
                    if (block != 0 && block != 34 && !(scenario == 6 && (block == 37 || block == 42)))
                        return nullptr;
                    const bool enabled = scenario != -1 && (scenario == 2 ? after : scenario == 3 ? !after : true);
                    const bool crush = scenario == 0 ? after : scenario == 1 ? !after
                                     : scenario == 6 ? (block >= 34 && block < 37) || block >= 42 : true;
                    const float mix = scenario == 4 ? float(after) : scenario == 5 ? float(!after)
                                    : scenario == 6 && block >= 37 && block < 42 ? .42f : 1.0f;
                    controls.set(idsByName[46], enabled ? 1 : 0);
                    controls.set(idsByName[49], mix);
                    controls.set(distortionParamIds[0], crush ? 1 : 0);
                    return &controls;
                };
                return renderModule(*component, &controls, timeline);
            };
            const auto dryReference = measure(-1);
            double referencePeak = 0;
            for (size_t i = 34*96*2; i < 70*96*2; ++i)
                referencePeak = std::max(referencePeak, std::abs(double(dryReference[i])));
            std::cout << "Precision transition reference peak in comparison window: " << referencePeak << " FS\n";
            require(referencePeak > .002, "Compiled transition reference was silent in the comparison window");
            const char* transitionNames[] {"Soft->Bitcrush","Bitcrush->Soft","bypass->active","active->bypass",
                "zero->wet","wet->zero","interrupted"};
            for (int i = 0; i < 7; ++i)
            {
                const auto output = measure(i);
                double peak = 0;
                for (size_t j = 34*96*2; j < 70*96*2; ++j)
                    peak = std::max(peak, double(std::abs(output[j] - dryReference[j])));
                const auto db = 20 * std::log10(std::max(peak, 1e-20));
                std::cout << "Compiled Precision transition " << transitionNames[i] << ": " << db << " dBFS\n";
                require(peak > 1e-8, "Compiled transition did not exercise a wet signal");
                require(db < -60, "Native Precision transition exceeded -60 dBFS");
            }
            std::cout << "PASS: seven compiled note-driven Precision transition references\n";
            ParamID bypassId {};
            bool haveBypass = false;
            for (int32 i = 0; i < controller->getParameterCount(); ++i)
            {
                ParameterInfo info {};
                if (controller->getParameterInfo(i, info) == kResultOk && (info.flags & ParameterInfo::kIsBypass))
                {
                    bypassId = info.id;
                    haveBypass = true;
                    break;
                }
            }
            require(haveBypass, "Compiled Precision host bypass parameter not exposed by JUCE");
            EffectAutomation bypassControls(idsByName);
            for (auto index : {0u, 5u, 9u, 10u, 34u, 37u, 40u, 43u, 46u, 51u, 56u, 63u})
                bypassControls.set(idsByName[index], 0);
            bypassControls.set(idsByName[4], .4);
            const auto bypassTimeline = [&](int block) -> vst::IParameterChanges*
            {
                if (block != 0 && block != 34 && block != 70) return nullptr;
                bypassControls.set(bypassId, block == 34 ? 1.0 : 0.0);
                return &bypassControls;
            };
            const auto bypassed = renderModule(*component, &bypassControls, bypassTimeline);
            require(std::any_of(bypassed.begin(), bypassed.begin()+34*96*2, [](auto x) {return std::abs(x) > .002f;}),
                    "Compiled bypass test did not start from an audible note");
            require(std::all_of(bypassed.begin()+34*96*2, bypassed.begin()+70*96*2, [](auto x) {return x == 0;})
                    && latencyProcessor->getLatencySamples() == 49, "Compiled host bypass was audible or changed latency");
            std::cout << "PASS: JUCE VST3 host bypass produced silence while retaining 49 samples\n";

            if (!showEditor)
            {
                struct Recorder final : IComponentHandler
                {
                    std::array<ParamID, 2> targets {};
                    std::array<int, 2> begins {}, changes {}, ends {};
                    std::array<ParamValue, 2> values {};
                    tresult PLUGIN_API queryInterface(const TUID, void** result) override
                    {
                        *result = nullptr;
                        return kNoInterface;
                    }
                    uint32 PLUGIN_API addRef() override { return 1; }
                    uint32 PLUGIN_API release() override { return 1; }
                    tresult PLUGIN_API beginEdit(ParamID id) override
                    {
                        for (size_t i=0;i<targets.size();++i) if (targets[i]==id) ++begins[i];
                        return kResultOk;
                    }
                    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override
                    {
                        for (size_t i=0;i<targets.size();++i) if (targets[i]==id) { ++changes[i]; values[i]=value; }
                        return kResultOk;
                    }
                    tresult PLUGIN_API endEdit(ParamID id) override
                    {
                        for (size_t i=0;i<targets.size();++i) if (targets[i]==id) ++ends[i];
                        return kResultOk;
                    }
                    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
                } recorder;
                recorder.targets = {idsByName[14], distortionParamIds[4]};
                StratumProcessor preparedPatch(true);
                require(preparedPatch.patch.assign(0, "ampEnv.attack", .2f, .8f)
                        && preparedPatch.patch.assign(0, "fx.distortion.crushRate", .8f, .2f), "Could not create macro fixture");
                juce::MemoryBlock saved;
                preparedPatch.getStateInformation(saved);
                StateStream stream(saved);
                require(component->setState(&stream) == kResultOk, "Compiled Precision macro fixture state failed to restore");
                juce::Component macroHost;
                macroHost.addToDesktop(juce::ComponentPeer::windowIsTemporary);
                macroHost.setBounds(-20000, -20000, 1120, 740);
                macroHost.setVisible(true);
                std::unique_ptr<IPlugView, decltype(release)> macroView(controller->createView(ViewType::kEditor), release);
                require(macroView != nullptr && macroView->attached(macroHost.getWindowHandle(), kPlatformTypeHWND) == kResultOk,
                        "Compiled macro editor did not attach");
                require(controller->setComponentHandler(&recorder) == kResultOk, "Compiled macro host handler rejected");
                try
                {
                    setCompiledCharacterMacro(macroHost.getWindowHandle(), 63);
                }
                catch (...)
                {
                    controller->setComponentHandler(nullptr);
                    macroView->removed();
                    throw;
                }
                controller->setComponentHandler(nullptr);
                require(macroView->removed() == kResultOk, "Compiled macro editor did not detach");
                for (size_t i = 0; i < recorder.targets.size(); ++i)
                    require(recorder.begins[i] == 1 && recorder.ends[i] == 1 && recorder.changes[i] > 0,
                            "Compiled macro gesture notification was missing or unbalanced");
                require(std::abs(recorder.values[0] - .578) < .02 && std::abs(recorder.values[1] - .422) < .02,
                        "Compiled macro native or inverted parked target value changed");
                std::cout << "PASS: compiled Character macro balanced gestures, active and inverted parked targets\n";
            }
        }
        if (savedPatch != nullptr && !captureInitialState)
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
        if (originalFactoryRecipes != juce::File())
            reverbQualification::compareFactoryRevision(*component, reverbQualificationFolder, originalFactoryRecipes);
        else if (reverbQualificationFolder != juce::File())
            reverbQualification::run(*component, reverbQualificationFolder, reverbDriveOnly);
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
    if (argc == 2 && juce::String(argv[1]) == "--stress-distortion")
        return stressDistortionQualification();
    if (argc == 3 && juce::String(argv[1]) == "--render-distortion")
        return renderDistortionQualification(juce::File(argv[2]));
    try
    {
        if (argc == 5 && juce::String(argv[1]) == "--qualify-refinement")
        {
            reverbQualificationFolder = juce::File(argv[3]);
            originalFactoryRecipes = juce::File(argv[4]);
            std::vector<float> dry, wet;
            testVst3(argv[2], false, dry, wet, false, 0, nullptr, true, nullptr, nullptr,
                     true, true, nullptr, nullptr, true, 0, 49, false, false, false, true);
            return 0;
        }
        if (argc == 4 && (juce::String(argv[1]) == "--qualify-reverb" || juce::String(argv[1]) == "--qualify-reverb-drive"))
        {
            reverbQualificationFolder = juce::File(argv[3]);
            reverbDriveOnly = juce::String(argv[1]) == "--qualify-reverb-drive";
            std::vector<float> dry, wet;
            testVst3(argv[2], false, dry, wet, false, 0, nullptr, true, nullptr, nullptr,
                     true, true, nullptr, nullptr, true, 0, 49, false, false, false, true);
            return 0;
        }
        if (argc == 3 && juce::String(argv[1]) == "--qualify-foundations") return qualifyFoundations(juce::File(argv[2]));
        if (argc == 3 && juce::String(argv[1]) == "--render-eq")
            return renderEqEditor(juce::File(argv[2]));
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
        testDistortionQualification();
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
        if (argc == 5 && (juce::String(argv[1]) == "--architecture-bench" || juce::String(argv[1]) == "--precision-bench" || juce::String(argv[1]) == "--eq-bench"))
        {
            const int mode = std::stoi(argv[3]);
            const auto scope = juce::String(argv[4]);
            const bool serial = scope == "serial";
            variableBlocks = scope == "variable";
            recordMemory = scope == "memory";
            exerciseAutomation = scope == "audio-script" || variableBlocks || recordMemory;
            delayAlignedNoise = scope == "noise-dry";
            noiseStartShift = delayAlignedNoise && juce::String(argv[1]) == "--precision-bench" ? 49 : 0;
            const bool eqBuild = juce::String(argv[1]) == "--eq-bench";
            fingerprintAudio = scope == "audio-script" || scope == "audio" || recordMemory || delayAlignedNoise;
            std::vector<CompiledTiming> timings;
            if (variableBlocks) timings = {{48000,32,{}}, {48000,64,{}}, {48000,97,{}}, {48000,256,{}}};
            else if (recordMemory || scope == "representative") timings = {{48000,64,{}}};
            else if (!serial) timings = {{44100,256,{}}, {48000,64,{}}, {48000,256,{}},
                                   {96000,64,{}}, {192000,32,{}}};
            std::vector<float> dry, wet;
            testVst3(argv[2], false, dry, wet, true, scope == "overlay" ? 6 : 3, nullptr, true, nullptr, nullptr,
                     false, true, &timings, nullptr,
                     mode != 1 && !(mode == 11 && juce::String(argv[1]) == "--architecture-bench"),
                     mode, juce::String(argv[1]) == "--architecture-bench" ? 0u : 49u, false, false, false, eqBuild);
            for (auto& row : timings)
            {
                auto& t = row.microseconds;
                std::sort(t.begin(), t.end());
                const auto n = t.size();
                const auto misses = t.end() - std::upper_bound(t.begin(), t.end(), row.size * 1e6 / row.rate);
                std::cout << "single," << row.rate << ',' << row.size << ',' << mode << ','
                          << t[n/2] << ',' << t[n*95/100] << ',' << t[n*99/100] << ','
                          << t.back() << ',' << misses << ',' << n << '\n';
            }
            return 0;
        }
        if (argc == 4 && juce::String(argv[3]) == "--profile-v080-serial")
        {
            std::cout << "scope,rate,samples,mode,median_us,p95_us,p99_us,max_us,misses,callbacks\n";
            for(int mode:{1,2,3,4,5})
            {
                std::vector<CompiledTiming> noIndividual;
                std::vector<float> dry, wet;
                testVst3(argv[mode==1 ? 2 : 1],false,dry,wet,true,3,nullptr,true,nullptr,nullptr,
                         false,true,&noIndividual,nullptr,mode!=1,mode);
            }
            return 0;
        }
        if (argc == 4 && (juce::String(argv[3]) == "--profile-v080" || juce::String(argv[3]) == "--profile-v080-repeat"))
        {
            const bool repeat = juce::String(argv[3]) == "--profile-v080-repeat";
            std::cout << "suite,rate,samples,mode,median_us,p95_us,p99_us,max_us,misses,callbacks\n";
            const auto sequence = repeat ? std::vector<int>{1, 2, 1, 2, 1, 2, 3, 4, 5}
                                         : std::vector<int>{1, 2, 3, 4, 5};
            for (int mode : sequence)
            {
                std::vector<CompiledTiming> timings;
                if (repeat)
                    timings.push_back({192000, 32, {}});
                else
                    for (double rate : {44100.,48000.,96000.,192000.})
                        for (int size : {32,64,97,256}) timings.push_back({rate,size,{}});
                std::vector<float> dry,wet;
                testVst3(argv[mode==1 ? 2 : 1],false,dry,wet,true,3,nullptr,true,nullptr,nullptr,
                         false,true,&timings,nullptr,mode!=1,mode);
                for (auto& row : timings)
                {
                    auto& t=row.microseconds;
                    std::sort(t.begin(),t.end());
                    auto n=t.size();
                    auto misses=t.end()-std::upper_bound(t.begin(),t.end(),row.size*1e6/row.rate);
                    std::cout<<"distortion,"<<row.rate<<','<<row.size<<','<<mode<<','<<t[n/2]<<','
                             <<t[n*95/100]<<','<<t[n*99/100]<<','<<t.back()<<','<<misses<<','<<n<<'\n';
                }
            }
            return 0;
        }
        if (argc == 4 && (juce::String(argv[1]) == "--compare-eq" || juce::String(argv[1]) == "--compare-foundations"))
        {
            std::vector<float> original, originalWet, actual, actualWet;
            std::vector<double> before, after;
            juce::MemoryBlock oldPatch;
            const auto originalIds = testVst3(argv[3], false, original, originalWet, false, 0, &before,
                true, &oldPatch, nullptr, true, true, nullptr, nullptr, true, 0, 49, true, false, false, juce::String(argv[1]) == "--compare-foundations");
            const auto actualIds = testVst3(argv[2], false, actual, actualWet, false, 0, &after,
                true, nullptr, &oldPatch, true, true, nullptr, nullptr, true, 0, 49, false, false, false, true);
            require(originalIds == actualIds && before == after, "EQ changed existing compiled parameter records");
            require(original == actual && originalWet == actualWet, "Disabled EQ failed exact compiled dry or full rack waveform parity");
            for (int source : {1, 2, 3, 4, 5, 6})
            {
                testVst3(argv[2], false, actual, actualWet, true, source, nullptr,
                    true, nullptr, &oldPatch, false, true, nullptr, nullptr, true, 0, 49, false, false, false, true);
                require(original == actual && originalWet == actualWet, "EQ or Live monitoring changed compiled output");
            }
            if (juce::String(argv[1]) == "--compare-foundations")
            {
                const juce::TemporaryFile isolated(".oscira-parity");
                PresetLibrary library(isolated.getFile(), true);
                const auto entries = library.scan();
                const auto chosen = std::find_if(entries.begin(), entries.end(), [](const auto& e)
                {
                    return e.metadata.name == "Polar Drift";
                });
                StratumProcessor patch(true);
                require(chosen != entries.end() && library.load(patch.patch, *chosen), "Active EQ parity patch unavailable");
                juce::MemoryBlock authored;
                patch.getStateInformation(authored);
                testVst3(argv[3], false, original, originalWet, false, 0, nullptr, true,
                    nullptr, &authored, true, true, nullptr, nullptr, true, 0, 49, false, false, false, true, .001f);
                testVst3(argv[2], false, actual, actualWet, false, 0, nullptr, true,
                    nullptr, &authored, true, true, nullptr, nullptr, true, 0, 49, false, false, false, true, .001f);
                require(original == actual && originalWet == actualWet, "Existing Precision active-EQ project changed");
                std::cout << "PASS: compiled active-EQ, chorus, reverb and macro-bearing project parity\n";
            }
            std::cout << "PASS: accepted Precision compiled dry/full FX, old-state recall into edited instance and monitoring parity with EQ disabled\n";
            return 0;
        }
        if (argc == 4 && juce::String(argv[1]) == "--dump-parameter-records")
        {
            const bool eq = juce::String(argv[3]) == "eq";
            const bool precision = eq || juce::String(argv[3]) == "precision";
            std::vector<float> dry, wet;
            testVst3(argv[2], false, dry, wet, false, 0, nullptr,
                     true, nullptr, nullptr, true, true, nullptr, nullptr, precision, 0,
                     precision ? 49u : 0u, false, false, true, eq);
            return 0;
        }
        if (argc == 4 && juce::String(argv[1]) == "--compare-precision")
        {
            std::vector<float> dry, wet, baseline, baselineWet;
            std::vector<double> newRecords, oldRecords;
            juce::MemoryBlock originalState;
            const auto oldIds = testVst3(argv[3], false, baseline, baselineWet, false, 0, &oldRecords,
                                      true, &originalState, nullptr, true, true, nullptr, nullptr, false, 0, 0, true);
            const auto newIds = testVst3(argv[2], false, dry, wet, false, 0, &newRecords,
                                      true, nullptr, &originalState, true, true, nullptr, nullptr, true, 0, 49);
            require(oldIds == newIds && oldRecords == newRecords, "Precision changed accepted VST3 records");
            constexpr size_t block = 3072;
            require(dry.size() == baseline.size() && dry.size() % (2 * block) == 0, "Precision dry render sizes differ");
            const auto frames = dry.size() / 2;
            const auto sample = [&](const auto& samples, size_t frame, size_t ch)
            {
                return samples[(frame/block) * 2 * block + ch * block + frame%block];
            };
            for (size_t i = 0; i < frames; ++i)
                for (size_t ch = 0; ch < 2; ++ch)
                    require(sample(dry,i,ch) == (i < 49 ? 0.0f : sample(baseline,i-49,ch)), "Precision compiled dry changed beyond the 49-sample delay");
            for (int source = 1; source <= 5; ++source)
            {
                std::vector<float> attached, attachedWet;
                testVst3(argv[2], false, attached, attachedWet, true, source, nullptr, true,
                         nullptr, &originalState, false, true, nullptr, nullptr, true, 0, 49);
                require(attached == dry, "Precision monitor selection changed compiled dry audio");
            }
            std::cout << "PASS: 98 accepted records, old state, exact delay-aligned compiled dry and five monitor selections\n";
            return 0;
        }
        const bool compareV071 = argc == 4 && juce::String(argv[3]) == "--baseline-v071";
        const bool compareV070 = compareV071 || (argc == 4 && juce::String(argv[3]) == "--baseline-v070");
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
        testDistortionQualification();
        if (argc == 2)
        {
            testPrecision();
            testParametricEq();
            qualifyFoundations({});
            testDistortionQualification(true);
        }
        std::vector<float> currentAudio, currentWet;
        std::vector<double> currentCompatibility, baselineCompatibility;
        std::vector<float> shapes, baselineShapes;
        const auto legacyIds = testVst3(argv[1], false, currentAudio, currentWet, false, 0, &currentCompatibility,
                                       true, nullptr, nullptr, compareV070, true, nullptr, compareV070 ? &shapes : nullptr, true, 0, argc == 2 ? 49u : 0u, false, argc == 2, false, argc == 2);
        std::cout << "PASS: compiled VST3 MIDI inputs, 98 legacy controls and seven provisional controls\n";
        if (argc >= 3)
        {
            juce::MemoryBlock acceptedPatch;
            std::vector<float> legacyAudio, legacyWet;
            require(legacyIds == testVst3(argv[2], juce::File(argv[2]).getFileNameWithoutExtension() != "Oscira", legacyAudio, legacyWet, false, 0, &baselineCompatibility, compareV070, &acceptedPatch, nullptr, compareV070, compareV071, nullptr, compareV070 ? &baselineShapes : nullptr, false), "A legacy VST3 automation ID changed");
            if (compareV070)
            {
                require(shapes.size() == baselineShapes.size() && !shapes.empty()
                        && std::memcmp(shapes.data(), baselineShapes.data(), shapes.size() * sizeof(float)) == 0,
                        "A compiled legacy waveform or shape render changed");
                std::cout << "PASS: all seven compiled waveform renders, shaping and PWM match the accepted baseline sample for sample\n";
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
            testVst3(argv[2], false, baselineRestored, baselineRestoredWet, false, 0, nullptr, compareV070, nullptr, &acceptedPatch, false, compareV071, nullptr, nullptr, false);
            testVst3(argv[1], false, candidateRestored, candidateRestoredWet, false, 0, nullptr, true, nullptr, &acceptedPatch);
            require(candidateRestored.size() == baselineRestored.size() && candidateRestoredWet.size() == baselineRestoredWet.size()
                    && std::memcmp(candidateRestored.data(), baselineRestored.data(), baselineRestored.size() * sizeof(float)) == 0
                    && std::memcmp(candidateRestoredWet.data(), baselineRestoredWet.data(), baselineRestoredWet.size() * sizeof(float)) == 0,
                    "Migrated accepted v0.6.4 VST3 patch did not render identically");
            std::cout << "PASS: actual " << (compareV071 ? "v0.7.1" : compareV070 ? "v0.7.0" : "v0.6.4")
                      << " VST3 state restores and renders bit-identically in the candidate\n";
            std::cout << "PASS: " << (compareV071 ? 98 : compareV070 ? 81 : 69)
                      << " compiled parameter records and sampled normalised conversions match the baseline\n";
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
