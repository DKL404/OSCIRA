#include "PluginProcessor.h"
#include "FilterPreview.h"

#include <complex>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
using namespace oscira;
void verify(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void queueTest()
{
    ModulationTelemetry lane;
    lane.reset(48000);
    lane.setView(ModulationTelemetry::View::modulation);
    for (size_t i = 0; i < lane.capacity + 3; ++i)
        if (auto* point = lane.begin(1601))
        {
            point->voice.note = static_cast<int>(i);
            lane.publish();
        }
    ModulationReading result;
    verify(lane.dropped() == 3 && lane.latest(result) && result.voice.note == 7, "Telemetry overflow tore the retained queue");
    if (auto* point = lane.begin(1601)) { point->voice.note = 22; lane.publish(); }
    verify(lane.latest(result) && result.voice.note == 22, "Telemetry failed to recover after overflow");
    if (lane.begin(1601)) lane.publish();
    lane.setView(ModulationTelemetry::View::synthesis);
    verify(!lane.latest(result), "Previous view leaked across demand sessions");
    if (lane.begin(17)) lane.publish();
    lane.reset(96000);
    verify(!lane.latest(result), "Previous sample rate leaked across stream reset");
    std::atomic<bool> done {false};
    std::thread writer([&]{
        for (int i = 0; i < 6000; ++i)
            if (auto* item = lane.begin(3201))
            {
                item->voice.trigger = item->sample;
                item->voice.sample = item->sample;
                lane.publish();
            }
        done.store(true, std::memory_order_release);
    });
    bool coherent = true;
    int iteration = 0;
    while (!done.load(std::memory_order_acquire))
    {
        if (lane.latest(result))
            coherent = coherent && result.rate == 96000 && result.voice.sample == result.sample
                                && result.voice.trigger == result.sample && result.stream == lane.stream();
        if (++iteration % 89 == 0)
            lane.setView(iteration % 2 == 0 ? ModulationTelemetry::View::synthesis : ModulationTelemetry::View::modulation);
    }
    writer.join();
    verify(coherent, "Concurrent telemetry queue delivered torn data");
}

void set(StratumProcessor& synth, const char* id, float native)
{
    auto* param = synth.parameters.state.getParameter(id);
    verify(param != nullptr, "Telemetry test parameter ID missing");
    param->setValueNotifyingHost(param->convertTo0to1(native));
}

void fixture(StratumProcessor& synth)
{
    set(synth, "ampEnv.attack", 2);
    set(synth, "ampEnv.decay", 20);
    set(synth, "ampEnv.release", 55);
    set(synth, "lfo1.rate", 30);
    set(synth, "lfo1.depth", 80);
    set(synth, "lfo1.phase", 90);
    set(synth, "route1.source", 1); set(synth, "route1.destination", 2); set(synth, "route1.amount", 60);
    set(synth, "route2.source", 1); set(synth, "route2.destination", 2); set(synth, "route2.amount", -25);
    set(synth, "route3.source", 4); set(synth, "route3.destination", 1); set(synth, "route3.amount", 40);
    set(synth, "route4.source", 3); set(synth, "route4.destination", 4); set(synth, "route4.amount", -30);
    set(synth, "filter.mode", 1);
    set(synth, "filter.cutoff", 240);
    set(synth, "filter.resonance", 7.5f);
}

void lfoReadings()
{
    for (int wave = 0; wave < static_cast<int>(LfoWaveform::count); ++wave)
    {
        Lfo observed, reference;
        observed.prepare(48000);
        reference.prepare(48000);
        LfoSettings settings;
        settings.waveform = static_cast<LfoWaveform>(wave);
        settings.phaseCycles = 0.875f;
        settings.depth = 0.63f;
        settings.synced = true;
        settings.division = 14;
        for (double tempo : {980.0, 74.0, 128.0})
        {
            observed.update(settings, tempo);
            reference.update(settings, tempo);
            for (int i = 0; i < 200; ++i)
            {
                LfoReading point;
                const auto sample = observed.tick(true, &point);
                const auto expected = reference.tick(true);
                verify(sample == expected && sample == point.output && point.synced
                       && point.phase >= 0 && point.phase < 1 && point.hz > 0
                       && std::abs(sample - Lfo::shape(settings.waveform, point.phase, point.edge) * point.depth) < 1e-6f,
                       "Synced waveform telemetry did not match DSP across tempo changes");
            }
        }
    }
}

void voices()
{
    StratumProcessor tracked, reference;
    fixture(tracked);
    fixture(reference);
    constexpr int rate = 48000;
    tracked.prepareToPlay(rate, 256);
    reference.prepareToPlay(rate, 256);
    auto& queue = tracked.modulationTelemetry();
    juce::MidiBuffer notes, copy;
    ModulationReading point;
    const auto step = [&](int n, bool force)
    {
        if (force)
        {
            queue.setView(ModulationTelemetry::View::none);
            queue.setView(ModulationTelemetry::View::synthesis);
        }
        juce::AudioBuffer<float> lhs(2, n), rhs(2, n);
        copy = notes;
        tracked.processBlock(lhs, notes);
        reference.processBlock(rhs, copy);
        for (int ch = 0; ch < 2; ++ch)
            verify(std::memcmp(lhs.getReadPointer(ch), rhs.getReadPointer(ch), static_cast<size_t>(n) * sizeof(float)) == 0,
                   "Telemetry changed the DSP");
        return queue.latest(point);
    };
    for (int key : {60, 64, 67})
        notes.addEvent(juce::MidiMessage::noteOn(1, key, 0.8f), 0);
    verify(step(64, true) && point.voice.note == 67 && point.voice.slot >= 0 && point.voice.sample == point.sample
           && point.voice.amp.stage == EnvelopeReading::Stage::attack, "Newest chord voice or short attack is inaccurate");
    const auto first = point.voice.trigger;
    const auto& lfo = point.lfos[0];
    verify(lfo.routed && lfo.hz >= 10 && lfo.phase >= 0 && lfo.phase < 1
           && std::abs(lfo.output - Lfo::shape(LfoWaveform::sine, lfo.phase, lfo.edge) * lfo.depth) < 1e-6f,
           "Fast LFO telemetry diverged from the evaluated DSP");
    verify(!point.lfos[1].routed && point.lfos[1].output == 0 && point.lfos[1].phase > 0,
           "Unrouted phase or DSP output is inaccurate");
    verify(point.routes[0].shared && point.routes[1].follower
           && std::abs(point.routes[0].contribution - lfo.output * 0.35f) < 2e-5f,
           "Shared bipolar contribution was incorrectly attributed");
    verify(std::abs(point.voice.pitchHz[0] - juce::MidiMessage::getMidiNoteInHertz(67) * point.voice.matrixPitchRatio[0]) < 1e-6
           && point.voice.matrixGain < 1 && point.voice.filter.coefficient > 0,
           "Applied pitch, amplitude or filter telemetry is inaccurate");
    notes.addEvent(juce::MidiMessage::noteOff(1, 67), 0);
    verify(step(51, true) && point.voice.trigger == first && point.voice.amp.stage == EnvelopeReading::Stage::release
           && point.voice.amp.start > point.voice.amp.value, "Release did not retain the newest voice and its actual start level");
    for (int i = 0; i < 16; ++i) step(256, false);
    verify(step(1, true) || step(15, false), "Small variable blocks did not recover a control-tick snapshot");
    verify(point.voice.note == 64, "Voice selection did not fall back after release");
    for (int key = 70; key < 79; ++key)
        notes.addEvent(juce::MidiMessage::noteOn(1, key, 0.6f), 0);
    verify(step(64, true) && point.voice.note == 78 && point.voice.trigger > first, "Voice stealing did not refresh the trigger identity");
    const auto stolen = point.voice.trigger;
    notes.addEvent(juce::MidiMessage::noteOn(1, 78, 0.65f), 0);
    verify(step(64, true) && point.voice.note == 78 && point.voice.trigger > stolen, "Retrigger reused stale telemetry");
    set(tracked, "route2.amount", 0); set(reference, "route2.amount", 0);
    set(tracked, "filter.mode", 2); set(reference, "filter.mode", 2);
    verify(step(64, true) && !point.routes[1].active && point.routes[0].shared
           && point.voice.filter.mix[1] > 0 && point.voice.filter.mix[2] > 0, "Active route transition or filter crossfade was not observed");
    const auto stream = point.stream;
    tracked.releaseResources();
    tracked.prepareToPlay(96000, 256);
    reference.releaseResources();
    reference.prepareToPlay(96000, 256);
    verify(step(64, true) && point.stream != stream && point.rate == 96000 && point.voice.note == -1,
           "Stream reset retained stale voice telemetry");
}

double filterError()
{
    double maxError = 0;
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0})
        for (float cutoff : {25.0f, 1000.0f, 15000.0f})
            for (float damping : {0.125f, 0.9f, 2.0f})
                for (const auto mix : {std::array<float, 4>{0,1,0,0}, {0,0,1,0}, {0,0,0,1}, {0.2f,0.35f,0.2f,0.25f}})
                {
                    const auto g = static_cast<float>(std::tan(juce::MathConstants<double>::pi * cutoff / rate));
                    const auto f = static_cast<double>(cutoff) * 0.8;
                    const auto z = std::polar(1., -juce::MathConstants<double>::twoPi * f / rate);
                    auto phase = std::complex<double>(1, 0);
                    auto amplitude = std::complex<double>(0, 0);
                    double s1 = 0, s2 = 0;
                    // The low-cutoff high-Q case needs a longer impulse tail at 192 kHz.
                    const auto impulseLength = std::max(8192, static_cast<int>(24 * rate / (juce::MathConstants<double>::pi * cutoff * damping)));
                    for (int i = 0; i < impulseLength; ++i)
                    {
                        const auto input = i == 0 ? 1.0 : 0.0;
                        const auto high = (input - (g + damping) * s1 - s2) / (1 + g * (g + damping));
                        const auto band = g * high + s1;
                        const auto low = g * band + s2;
                        s1 = g * high + band;
                        s2 = g * band + low;
                        amplitude += phase * (mix[0] * input + mix[1] * low + mix[2] * high + mix[3] * band * damping);
                        phase *= z;
                    }
                    const auto predicted = effectiveFilterPreviewGain(f, rate, {g, damping, mix, false});
                    maxError = std::max(maxError, std::abs(predicted - std::abs(amplitude)));
                }
    std::cout << "Frozen filter max absolute amplitude error: " << maxError << '\n';
    verify(maxError < 0.00015, "Frozen filter overlay disagreed with impulse response");
    verify(effectiveFilterPreviewGain(3000, 48000, {}) == 1, "Bypass response should be flat");
    return maxError;
}
}

void testModulationTelemetry()
{
    queueTest();
    lfoReadings();
    voices();
    const auto error = filterError();
    std::cout << "PASS: coherent telemetry, loss recovery, LFO, voices, ADSR, shared routes and coefficient snapshots; max filter amplitude error "
              << error << "; processor queue " << sizeof(oscira::ModulationTelemetry) << " bytes, snapshot "
              << sizeof(oscira::ModulationReading) << " bytes\n";
}
