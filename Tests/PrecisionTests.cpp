#include "PluginProcessor.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#define NOMINMAX
#include <Windows.h>

namespace
{
constexpr int latency = EffectsRack::precisionLatency;
constexpr double pi = juce::MathConstants<double>::pi;

void expect(bool condition, const char* what)
{
    if (!condition) throw std::runtime_error(what);
}

void setNative(StratumProcessor& synth, const char* id, float value)
{
    auto* parameter = synth.parameters.state.getParameter(id);
    expect(parameter != nullptr, "Missing Precision control");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void testImpulse()
{
    for (const double rate : {44100., 48000., 96000., 192000.})
        for (const int channels : {1, 2})
            for (int configuration = 0; configuration < 6; ++configuration)
            {
                EffectsRack rack(true);
                rack.prepare(rate);
                EffectsSettings s;
                s.distortion = {configuration != 0, 0, 1, 1, 0};
                s.distortion.mix = configuration == 1 ? 0.0f : configuration == 2 ? .25f : 1.0f;
                s.distortion.bitcrush = configuration >= 4;
                s.distortion.bits = 16;
                s.distortion.crushRate = float(rate);
                juce::AudioBuffer<float> audio(channels, 256);
                audio.clear();
                audio.setSample(0, 0, .025f);
                rack.process(audio, s, 120);
                int peak = 0;
                for (int i = 0; i < 256; ++i)
                {
                    const auto value = std::abs(audio.getSample(0, i));
                    if (value > std::abs(audio.getSample(0, peak))) peak = i;

                    if (channels == 2) expect(audio.getSample(1, i) == 0, "Precision stereo lane leaked");
                }
                expect(peak == latency, "Precision impulse did not peak at sample 49");
                const auto peakLevel = std::abs(audio.getSample(0, peak));
                int arrivals = 0;
                for (int i = 0; i < 256; ++i)
                    arrivals += std::abs(audio.getSample(0, i)) > peakLevel * .65f;
                expect(peakLevel > .005f && arrivals == 1, "Precision impulse duplicated or vanished");
                if (configuration < 2)
                    expect(audio.getSample(0, latency) == .025f, "Precision bypass or zero mix altered delayed dry");
            }
}

void testTransitions()
{
    constexpr double rate = 48000.0;
    const auto sine = [](int i) { return float(.02 * std::sin(2 * pi * i / 98.0)); };
    const char* names[] { "Soft Clip -> Bitcrush", "Bitcrush -> Soft Clip", "bypass -> active",
        "active -> bypass", "zero -> wet", "wet -> zero", "interrupted" };
    for (int scenario = 0; scenario < 7; ++scenario)
    {
        EffectsRack rack(true);
        rack.prepare(rate);
        EffectsSettings s;
        auto& d = s.distortion;
        d = {true, 0, 1, 1, 0};
        d.crushRate = float(rate);
        d.bits = 16;
        d.bitcrush = scenario != 0 && scenario != 6;
        if (scenario == 2) d.enabled = false;
        if (scenario == 4) d.mix = 0;
        juce::AudioBuffer<float> audio(1, 1);
        double peak = 0, power = 0, referencePower = 0;
        for (int i = -4096; i < 2880; ++i)
        {
            if (i == 0)
            {
                if (scenario < 2 || scenario == 6) d.bitcrush = !d.bitcrush;
                if (scenario == 2 || scenario == 3) d.enabled = !d.enabled;
                if (scenario == 4 || scenario == 5) d.mix = 1 - d.mix;
            }
            if (scenario == 6 && i == 320) { d.bitcrush = false; d.mix = .45f; }
            if (scenario == 6 && i == 430) { d.bitcrush = true; d.mix = 1; }
            audio.setSample(0, 0, sine(i));
            rack.process(audio, s, 120);
            if (i >= 0)
            {
                const auto output = double(audio.getSample(0, 0));
                const auto expected = double(sine(i - latency));
                peak = std::max(peak, std::abs(output - expected));
                power += output * output;
                referencePower += expected * expected;
            }
        }
        const auto residual = 20 * std::log10(std::max(peak, 1e-20));
        std::cout << "Precision " << names[scenario] << ": residual " << residual
                  << " dBFS, relative RMS " << 10 * std::log10(power / referencePower) << " dB\n";
        expect(residual < -60, "Precision transition exceeded -60 dBFS");
    }
}

void testSoftClipFilterPlacement()
{
    for (double rate : {44100., 48000., 96000., 192000.})
        for (bool highPass : {true, false})
        {
            EffectsRack measured(true), unfiltered(true);
            measured.prepare(rate);
            unfiltered.prepare(rate);
            EffectsSettings actual, reference;
            actual.distortion = {true, 12, .4f, 1, 0};
            reference = actual;
            actual.distortion.preHp = highPass;
            actual.distortion.postLp = !highPass;
            const auto cutoff = highPass ? actual.distortion.preHz : actual.distortion.postHz;
            const auto g = std::tan(pi * cutoff / rate);
            const auto b = g / (1 + g), a = (g - 1) / (1 + g);
            std::array<double, 2> inputHistory {}, outputHistory {};
            const auto low = [&](double input, size_t ch)
            {
                const auto output = b * (input + inputHistory[ch]) - a * outputHistory[ch];
                inputHistory[ch] = input;
                outputHistory[ch] = output;
                return output;
            };
            juce::AudioBuffer<float> audio(2, 128), dry(2, 128);
            double error = 0;
            for (int block = 0; block < 60; ++block)
            {
                for (size_t ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 128; ++i)
                    {
                        const auto x = (double(block * 128 + i) / rate) * 2 * pi;
                        const auto input = float(.21 * std::sin(x * cutoff * (ch + 1))
                                                + .08 * std::sin(x * 415));
                        audio.setSample(int(ch), i, input);
                        dry.setSample(int(ch), i, highPass ? float(input - low(input, ch)) : input);
                    }
                measured.process(audio, actual, 120);
                unfiltered.process(dry, reference, 120);
                for (size_t ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 128; ++i)
                    {
                        const auto base = dry.getSample(int(ch), i);
                        const auto expected = highPass ? base : low(base, ch);
                        error = std::max(error, std::abs(audio.getSample(int(ch), i) - expected));
                    }
            }
            std::cout << "Precision Soft Clip " << (highPass ? "pre-HP" : "post-LP")
                      << " at " << rate << " Hz: reference residual " << error << " FS\n";
            expect(error < 3e-5, "Precision Soft Clip filter differs from independent placement reference");
        }
}

void testProcessorAndBypass()
{
    juce::MemoryBlock state;
    StratumProcessor legacy(false);
    legacy.getStateInformation(state);
    for (double rate : {44100., 48000., 96000., 192000.})
        for (int channels : {1, 2})
        {
            StratumProcessor synth(true);
            expect(synth.getLatencySamples() == latency, "Precision constructor latency");
            auto buses = synth.getBusesLayout();
            buses.outputBuses.set(0, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            expect(synth.setBusesLayout(buses), "Precision mono/stereo activation failed");
            synth.prepareToPlay(rate, 256);
            setNative(synth, "fx.distortion.algorithm", 1);
            setNative(synth, "fx.distortion.preHpEnabled", 1);
            synth.setStateInformation(state.getData(), int(state.getSize()));
            expect(!synth.parameters.readEffects().distortion.bitcrush
                   && !synth.parameters.readEffects().distortion.preHp, "Legacy recall into an edited Precision instance failed");
            expect(synth.getLatencySamples() == latency, "Precision restore changed latency");
            juce::AudioBuffer<float> audio(channels, 256);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 45, .7f), 0);
            synth.processBlock(audio, midi);
            for (int i = 0; i < latency; ++i)
                expect(audio.getSample(0, i) == 0, "Precision synth output preceded the declared delay");
            for (int block = 0; block < 120; ++block)
            {
                const auto length = std::array<int,4>{32,64,97,256}[size_t(block % 4)];
                audio.setSize(channels, length, false, false, true);
                if (block % 3 == 0)
                    midi.addEvent(juce::MidiMessage::noteOn(1, 36 + block % 48, .72f), 1);
                if (block % 5 == 0)
                    midi.addEvent(juce::MidiMessage::noteOff(1, 36 + block % 48), 3);
                if (block % 11 == 0)
                    synth.setStateInformation(state.getData(), int(state.getSize()));
                setNative(synth, "fx.distortion.algorithm", float(block % 2));
                setNative(synth, "fx.distortion.enabled", float((block % 7) != 0));
                setNative(synth, "fx.distortion.mix", float((block * 13) % 101));
                setNative(synth, "fx.distortion.drive", float(block % 37));
                setNative(synth, "fx.distortion.crushRate", float(500+(block*5351)%47501));
                setNative(synth, "fx.distortion.preHpEnabled", float((block & 2) != 0));
                setNative(synth, "fx.distortion.postLpEnabled", float((block & 4) != 0));
                setNative(synth, "fx.distortion.preHpHz", float(20+(block*41)%1981));
                setNative(synth, "fx.distortion.postLpHz", float(500+(block*359)%19501));
                setNative(synth, "fx.chorus.enabled", 1);
                setNative(synth, "fx.delay.enabled", 1);
                setNative(synth, "fx.reverb.enabled", 1);
                const bool bypass = block % 13 < 3;
                if (bypass)
                    synth.processBlockBypassed(audio, midi);
                else
                    synth.processBlock(audio, midi);
                for (int ch = 0; ch < channels; ++ch)
                    for (int i = 0; i < length; ++i)
                    {
                        const auto sample = audio.getSample(ch, i);
                        expect(std::isfinite(sample), "Non-finite Precision sample");
                        if (bypass) expect(sample == 0.0f, "Host bypass is not silent");
                    }
                expect(synth.getLatencySamples() == latency, "Precision latency changed while processing");
            }
            synth.releaseResources();
            expect(HeapValidate(GetProcessHeap(), 0, nullptr) != 0, "Heap validation failed");
        }
    std::cout << "PASS: Precision fixed processor latency, old state into edited instances, mono/stereo, voice load, I/O bypass and HeapValidate\n";
}
}

void testPrecision()
{
    testImpulse();
    testTransitions();
    testSoftClipFilterPlacement();
    testProcessorAndBypass();
}
