#include "LayerStateFixture.h"
#include "PluginProcessor.h"
#include "ModulationPanel.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void near(float actual, float expected, float tolerance, const char* message)
{
    require(std::abs(actual - expected) <= tolerance, message);
}

void set(StratumProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.parameters.state.getParameter(id);
    require(parameter != nullptr && parameter->isAutomatable(), "Missing modulation parameter");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void route(StratumProcessor& processor, size_t slot, ModSource source, ModDestination destination, float amount)
{
    set(processor, Parameters::id(slot, Parameters::routeSource), static_cast<float>(source));
    set(processor, Parameters::id(slot, Parameters::routeDestination), static_cast<float>(destination));
    set(processor, Parameters::id(slot, Parameters::routeAmount), amount);
}

void testLfos()
{
    constexpr auto pi = juce::MathConstants<double>::pi;
    near(Lfo::shape(LfoWaveform::sine, 0.25), 1.0f, 0.00001f, "Sine LFO shape");
    near(Lfo::shape(LfoWaveform::triangle, 0.125), -0.5f, 0.00001f, "Triangle LFO shape");
    near(Lfo::shape(LfoWaveform::saw, 0.75), 0.5f, 0.00001f, "Saw LFO shape");
    near(Lfo::shape(LfoWaveform::square, 0.75), -1.0f, 0.00001f, "Square LFO shape");
    near(Lfo::shape(LfoWaveform::square, 0.5, 0.01), 0.0f, 0.00001f, "Square edge is not softened");

    for (int division = 0; division < Lfo::divisionCount; ++division)
    {
        const auto straight = std::ldexp(4.0, -(division / 3));
        constexpr double factors[] { 1.0, 1.5, 2.0 / 3.0 };
        near(static_cast<float>(Lfo::divisionBeats(division)), static_cast<float>(straight * factors[division % 3]),
             0.000001f, "Wrong tempo division");
    }

    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0 })
    {
        Lfo lfo;
        lfo.prepare(rate);
        LfoSettings settings { LfoWaveform::sine, 3.73f, 0.4f, 0.25f, false, 6 };
        lfo.update(settings, 120.0);
        for (int tick = 0; tick < 6000; ++tick)
        {
            const auto phase = 0.25 + tick * Lfo::interval / rate * settings.rateHz;
            near(lfo.tick(true), static_cast<float>(0.4 * std::sin(2.0 * pi * phase)), 0.00001f, "Incorrect free rate or phase");
        }

        lfo.prepare(rate);
        settings.synced = true;
        lfo.update(settings, 120.0);
        double phase = 0.25;
        for (int tick = 0; tick < 6000; ++tick)
        {
            if (tick == 413)
                lfo.update(settings, 75.0);
            near(lfo.tick(true), static_cast<float>(0.4 * std::sin(2.0 * pi * phase)), 0.00001f, "Synced BPM discontinuity");
            phase += (tick < 413 ? 2.0 : 1.25) * Lfo::interval / rate;
        }
    }
}

void testLfoAutomation()
{
    Lfo reference, repeated;
    reference.prepare(48000.0);
    repeated.prepare(48000.0);
    LfoSettings settings { LfoWaveform::sine, 1.0f, 1.0f, 0.25f, false, 6 };
    reference.update(settings, 120.0);
    repeated.update(settings, 120.0);
    const auto previous = reference.tick(true);
    repeated.tick(true);

    settings.synced = true;
    settings.division = 12;
    settings.phaseCycles = 0.75f;
    settings.depth = 0.3f;
    settings.waveform = LfoWaveform::triangle;
    reference.update(settings, 120.0);
    auto last = previous;
    for (int tick = 0; tick < 200; ++tick)
    {
        repeated.update(settings, 120.0);
        const auto point = reference.tick(true);
        near(repeated.tick(true), point, 0.000001f, "Repeated snapshots restarted or bypassed an LFO ramp");
        require(std::abs(point - last) < 0.08f, "LFO parameter automation caused an abrupt output jump");
        last = point;
    }
    require(std::abs(last) <= 0.3f, "Global depth ramp did not settle");
}

void testMatrix()
{
    ModulationEngine engine;
    engine.prepare(48000.0);
    ModulationSettings settings;
    settings.lfos[0].phaseCycles = 0.25f;
    settings.lfos[0].depth = 0.5f;
    settings.routes[0] = { ModSource::lfo1, ModDestination::oscillatorAPitch, 0.5f };
    settings.routes[1] = { ModSource::amplitudeEnvelope, ModDestination::oscillatorAPitch, -0.5f };
    settings.routes[2] = { ModSource::filterEnvelope, ModDestination::cutoff, -1.0f };
    settings.routes[3] = { ModSource::filterEnvelope, ModDestination::amplitude, 0.5f };
    engine.beginBlock(settings, 0.0);
    require(engine.tempo() == 120.0, "Initial tempo fallback");
    ModulationBlock block;
    engine.render(block, 0, 1);
    const auto result = block.at(0).evaluate(0.25f, 0.75f);
    near(result.pitchA, 1.5f, 0.00001f, "Signed pitch sum or global LFO depth");
    near(result.pitchB, 0.0f, 0.0f, "Pitch routing leaked to oscillator B");
    near(result.cutoffOctaves, -3.0f, 0.0f, "Negative filter routing");
    near(result.gain, 1.375f, 0.0f, "Amplitude route scaling");

    settings.routes[2].destination = ModDestination::oscillatorBPitch;
    engine.beginBlock(settings, 92.0);
    engine.render(block, 1, 8);
    const auto fading = block.at(8).evaluate(0.25f, 0.75f);
    require(fading.cutoffOctaves < -2.9f && fading.pitchB > -0.2f && fading.pitchB < 0.0f, "Route switch was abrupt");
    for (int i = 0; i < 4; ++i)
        engine.render(block, 0, 256);
    const auto settled = block.at(255).evaluate(0.25f, 0.75f);
    near(settled.cutoffOctaves, 0.0f, 0.0f, "Old target did not fade out");
    near(settled.pitchB, -9.0f, 0.0f, "New target did not reach expected value");
    engine.beginBlock(settings, -1.0);
    require(engine.tempo() == 92.0, "Missing tempo did not retain previous host BPM");
}

class TestPlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo result;
        result.setBpm(bpm);
        return result;
    }
    juce::Optional<double> bpm = 120.0;
};

void testHostTempo()
{
    TestPlayHead playHead;
    StratumProcessor patched, reference;
    patched.setPlayHead(&playHead);
    route(patched, 0, ModSource::lfo1, ModDestination::amplitude, 50.0f);
    set(patched, Parameters::id(0, Parameters::lfoSync), 1.0f);
    patched.prepareToPlay(48000.0, 12000);
    reference.prepareToPlay(48000.0, 12000);
    juce::AudioBuffer<float> wet(2, 12000), dry(2, 12000);
    juce::MidiBuffer wetMidi, dryMidi;
    wetMidi.addEvent(juce::MidiMessage::noteOn(1, 69, 0.5f), 13);
    dryMidi.addEvents(wetMidi, 0, -1, 0);
    double phase = 0.0;
    for (int block = 0; block < 3; ++block)
    {
        if (block == 1)
            playHead.bpm = 60.0;
        if (block == 2)
            playHead.bpm.reset();
        patched.processBlock(wet, wetMidi);
        reference.processBlock(dry, dryMidi);
        const auto hz = block == 0 ? 2.0 : 1.0;
        for (int i = 0; i < wet.getNumSamples(); ++i)
        {
            if (i > 256)
            {
                const auto gain = 1.0f + 0.5f * static_cast<float>(std::sin(phase * juce::MathConstants<double>::twoPi));
                near(wet.getSample(0, i), dry.getSample(0, i) * gain, 0.00012f, "Host BPM or phase changed unexpectedly");
            }
            phase += hz / 48000.0;
        }
    }
}

void configurePatch(StratumProcessor& synth)
{
    set(synth, Parameters::id(Parameters::filterMode), 1.0f);
    set(synth, Parameters::id(Parameters::cutoff), 1700.0f);
    set(synth, Parameters::id(Parameters::resonance), 8.0f);
    set(synth, Parameters::id(1, Parameters::level), 75.0f);
    set(synth, Parameters::id(0, Parameters::lfoWave), 3.0f);
    set(synth, Parameters::id(0, Parameters::lfoRate), 3.0f);
    set(synth, Parameters::id(1, Parameters::lfoWave), 2.0f);
    set(synth, Parameters::id(1, Parameters::lfoRate), 2.0f);
    route(synth, 0, ModSource::lfo1, ModDestination::cutoff, 50.0f);
    route(synth, 1, ModSource::lfo2, ModDestination::oscillatorAPitch, -35.0f);
    route(synth, 2, ModSource::filterEnvelope, ModDestination::oscillatorBPitch, 18.0f);
    route(synth, 3, ModSource::amplitudeEnvelope, ModDestination::amplitude, -26.0f);
}

std::vector<float> renderSequence(StratumProcessor& synth, double sampleRate, const std::vector<int>& blocks)
{
    synth.prepareToPlay(sampleRate, 383);
    std::vector<float> result;
    int position = 0;
    constexpr int totalSamples = 16000;
    for (size_t i = 0; position < totalSamples; ++i)
    {
        const auto size = juce::jmin(blocks[i % blocks.size()], totalSamples - position);
        juce::AudioBuffer<float> audio(2, size);
        juce::MidiBuffer midi;
        for (int note = 0; note < 8; ++note)
        {
            const auto start = 11 + note * 31;
            const auto end = 12201 + note * 53;
            if (start >= position && start < position + size)
                midi.addEvent(juce::MidiMessage::noteOn(1, 55 + note, 0.7f), start - position);
            if (end >= position && end < position + size)
                midi.addEvent(juce::MidiMessage::noteOff(1, 55 + note), end - position);
        }
        synth.processBlock(audio, midi);
        result.insert(result.end(), audio.getReadPointer(0), audio.getReadPointer(0) + size);
        position += size;
    }
    return result;
}

void testPolyphony()
{
    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0 })
    {
        StratumProcessor synth;
        configurePatch(synth);
        const auto fixed = renderSequence(synth, rate, { 128 });
        const auto variable = renderSequence(synth, rate, { 1, 113, 385, 17, 1025 });
        double energy = 0.0;
        for (size_t i = 0; i < fixed.size(); ++i)
        {
            require(std::isfinite(fixed[i]) && std::abs(fixed[i]) <= 1.0f, "Unstable eight-voice modulation");
            near(fixed[i], variable[i], 0.000001f, "Output changed with block size or MIDI subdivision");
            energy += fixed[i] * fixed[i];
        }
        require(energy > 0.1, "Four-route polyphonic playback was silent");
    }
}

void testPitch()
{
    StratumProcessor synth;
    route(synth, 0, ModSource::amplitudeEnvelope, ModDestination::oscillatorAPitch, 100.0f);
    synth.prepareToPlay(48000.0, 4800);
    juce::AudioBuffer<float> audio(2, 4800);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 69, 1.0f), 0);
    synth.processBlock(audio, midi);
    int crossingCount = 0;
    for (int i = 481; i < 4800; ++i)
        if (audio.getSample(0, i - 1) <= 0.0f && audio.getSample(0, i) > 0.0f)
            ++crossingCount;
    require(crossingCount >= 79 && crossingCount <= 80, "Pitch routing did not raise A by one octave");

    auto previous = audio.getSample(0, 4799);
    route(synth, 0, ModSource::amplitudeEnvelope, ModDestination::oscillatorAPitch, -100.0f);
    synth.processBlock(audio, midi);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto sample = audio.getSample(0, i);
        require(std::abs(sample - previous) < 0.012f, "Active pitch route edit caused a phase discontinuity");
        previous = sample;
    }
}

void testStateAndMigration()
{
    StratumProcessor synth, restored;
    configurePatch(synth);
    set(synth, Parameters::id(1, Parameters::lfoDepth), 30.0f);
    set(synth, Parameters::id(1, Parameters::lfoPhase), 127.0f);
    set(synth, Parameters::id(1, Parameters::lfoSync), 1.0f);
    set(synth, Parameters::id(1, Parameters::lfoDivision), 13.0f);
    juce::MemoryBlock saved;
    synth.getStateInformation(saved);
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (int i = 0; i < synth.getParameters().size(); ++i)
        near(restored.getParameters()[i]->getValue(), synth.getParameters()[i]->getValue(), 0.0001f, "v0.4 state round-trip");

    auto legacy = synth.parameters.state.copyState();
    for (size_t i = 0; i < ModulationSettings::lfoCount; ++i)
        for (size_t j = 0; j < Parameters::lfoControlCount; ++j)
            legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(i, static_cast<Parameters::LfoControl>(j))), nullptr);
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        for (size_t j = 0; j < Parameters::routeControlCount; ++j)
            legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(i, static_cast<Parameters::RouteControl>(j))), nullptr);
    for (size_t i = 0; i < Parameters::effectControlCount; ++i)
        legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(static_cast<Parameters::EffectControl>(i))), nullptr);
    for (size_t oscillator = 0; oscillator < Parameters::oscillatorCount; ++oscillator)
        for (size_t i = 0; i < Parameters::expandedControlCount; ++i)
            legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(oscillator, static_cast<Parameters::ExpandedControl>(i))), nullptr);
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        legacy.removeChild(legacy.getChildWithProperty("id", Parameters::expandedRouteId(i)), nullptr);
    removeParametersAddedSinceV070(legacy);
    require(legacy.getNumChildren() == 22, "v0.3 fixture should have 22 parameters");
    juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), saved);
    StratumProcessor fresh;
    for (auto* processor : { &fresh, &restored })
    {
        processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        const auto state = processor->parameters.read();
        for (const auto& slot : state.matrix.routes)
            require(slot.source == ModSource::off && slot.destination == ModDestination::off && slot.amount == 0.0f,
                    "Legacy state retained a modulation route");
        require(state.filter.mode == FilterMode::lowPass && state.filter.resonance == 8.0f
                && state.oscillators[1].level == 0.75f, "Legacy filter or oscillator values changed");

        processor->prepareToPlay(48000.0, 4800);
        juce::AudioBuffer<float> audio(2, 4800);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 69, 1.0f), 0);
        processor->processBlock(audio, midi);
        std::array<Oscillator, 2> oscillators;
        for (size_t i = 0; i < oscillators.size(); ++i)
            oscillators[i].start(48000.0, 440.0, state.oscillators[i]);
        VoiceFilter filter;
        filter.start(48000.0, state.filter);
        Envelope amplitude, filterEnvelope;
        amplitude.start(48000.0, state.amplitude);
        filterEnvelope.start(48000.0, state.modulation);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto mixed = oscillators[0].nextSample() + oscillators[1].nextSample();
            near(audio.getSample(0, i), filter.process(mixed, filterEnvelope.nextSample()) * (amplitude.nextSample() * 0.1f),
                 0.0f, "Disabled matrix changed the v0.3 signal path");
        }
    }

}

void measureEightVoices()
{
    StratumProcessor synth;
    configurePatch(synth);
    synth.prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> audio(2, 256);
    juce::MidiBuffer midi;
    for (int i = 0; i < 8; ++i)
        midi.addEvent(juce::MidiMessage::noteOn(1, 55 + i, 0.7f), 0);
    synth.processBlock(audio, midi);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 1500; ++i)
        synth.processBlock(audio, midi);
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "Eight voices/four routes: 8 seconds rendered in " << elapsed << " seconds (headless, not a DAW benchmark)\n";
}
}

void testModulationEngine()
{
    testLfos();
    testLfoAutomation();
    testMatrix();
    testHostTempo();
    std::cout << "PASS: LFO shapes, phase, frequency, divisions, tempo changes and fallback, LFO and route smoothing, signed routing\n";
    testPolyphony();
    testPitch();
    std::cout << "PASS: all four routes across eight voices at four sample rates, MIDI/block invariance, pitch and phase continuity\n";
    testStateAndMigration();
    std::cout << "PASS: v0.4 state, legacy migration, zero-route v0.3 signal path\n";
    measureEightVoices();
}
