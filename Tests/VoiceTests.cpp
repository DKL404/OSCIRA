#include "LayerStateFixture.h"
#include "PluginProcessor.h"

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

float advance(Envelope& envelope, int samples)
{
    float output = 0.0f;
    for (int i = 0; i < samples; ++i)
        output = envelope.nextSample();
    return output;
}

void testEnvelope()
{
    const EnvelopeSettings settings { 10.0f, 20.0f, 0.25f, 40.0f };
    Envelope envelope;
    envelope.start(48000.0, settings);
    near(advance(envelope, 240), 0.5f, 0.00001f, "Attack midpoint incorrect");
    near(advance(envelope, 240), 1.0f, 0.00001f, "Attack duration incorrect");
    near(advance(envelope, 480), 0.625f, 0.00005f, "Decay midpoint incorrect");
    near(advance(envelope, 480), 0.25f, 0.00001f, "Decay duration incorrect");
    near(advance(envelope, 720), 0.25f, 0.00001f, "Sustain level incorrect");
    envelope.release();
    near(advance(envelope, 960), 0.125f, 0.00005f, "Release midpoint incorrect");
    envelope.release();
    near(advance(envelope, 960), 0.0f, 0.00001f, "Release duration incorrect");
    require(envelope.isIdle(), "Released envelope stayed active");

    for (const auto beforeRelease : { 87, 710 })
    {
        envelope.start(48000.0, settings);
        const auto current = advance(envelope, beforeRelease);
        envelope.release();
        near(envelope.nextSample(), current * (1919.0f / 1920.0f), 0.00001f, "Early release jumped in amplitude");
        near(advance(envelope, 1919), 0.0f, 0.00001f, "Early release did not reach silence");
    }

    envelope.start(48000.0, settings);
    const auto beforeEdit = advance(envelope, 240);
    envelope.update({ 20.0f, 20.0f, 0.25f, 40.0f });
    near(envelope.nextSample(), beforeEdit + (1.0f - beforeEdit) / 480.0f, 0.00001f, "Attack edit discontinuity");
    near(advance(envelope, 479), 1.0f, 0.00001f, "Retimed attack did not finish");
    envelope.start(48000.0, settings);
    near(envelope.nextSample(), 1.0f / 480.0f, 0.00001f, "Retrigger retained the previous stage");
}

float response(double rate, FilterSettings settings, float frequency, float envelope = 0.0f)
{
    VoiceFilter filter;
    filter.start(rate, settings);
    double sum = 0.0;
    const auto step = juce::MathConstants<double>::twoPi * frequency / rate;
    const auto length = static_cast<int>(rate * 0.1);
    for (int i = 0; i < 2 * length; ++i)
    {
        const auto sample = filter.process(static_cast<float>(std::sin(i * step)), envelope);
        if (i >= length)
            sum += sample * sample;
    }

    return static_cast<float>(std::sqrt(2.0 * sum / length));
}

void testFilter()
{
    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0 })
    {
        FilterSettings s { FilterMode::lowPass, 1000.0f, 0.707f, 0.0f };
        require(response(rate, s, 100.0f) > 0.97f && response(rate, s, 8000.0f) < 0.04f, "Low-pass response");
        near(response(rate, s, 1000.0f), 0.707f, 0.01f, "Low-pass cutoff tracking");
        s.depthOctaves = 2.0f;
        near(response(rate, s, 4000.0f, 1.0f), 0.707f, 0.01f, "Envelope cutoff tracking");
        s.depthOctaves = -2.0f;
        near(response(rate, s, 250.0f, 1.0f), 0.707f, 0.01f, "Negative envelope cutoff tracking");
        s.depthOctaves = 0.0f;
        s.mode = FilterMode::highPass;
        require(response(rate, s, 100.0f) < 0.02f && response(rate, s, 8000.0f) > 0.97f, "High-pass response");
        s.mode = FilterMode::bandPass;
        require(response(rate, s, 100.0f) < 0.16f && response(rate, s, 8000.0f) < 0.2f, "Band-pass rejection");
        near(response(rate, s, 1000.0f), 1.0f, 0.01f, "Band-pass centre gain");
        s.mode = FilterMode::lowPass;
        s.resonance = 8.0f;
        near(response(rate, s, 1000.0f), 8.0f, 0.05f, "Maximum resonance response");

        VoiceFilter moving;
        moving.start(rate, { FilterMode::bypass, 20.0f, 8.0f, 8.0f });
        near(moving.process(0.5f, 1.0f), 0.5f, 0.0f, "Filter bypass changed the dry signal");
        moving.update({ FilterMode::lowPass, 20000.0f, 8.0f, 8.0f });
        const auto first = moving.process(0.5f, 1.0f);
        require(std::abs(first - 0.5f) < 0.01f, "Filter mode switch caused a discontinuity");
        for (int i = 0; i < 24000; ++i)
        {
            if (i % 61 == 0)
            {
                const auto mode = static_cast<FilterMode>(1 + (i / 61) % 3);
                const auto amount = static_cast<float>((i / 61) % 11) * 0.1f;
                moving.update({ mode, 20.0f * std::pow(1000.0f, amount),
                                0.5f + 7.5f * amount, 16.0f * amount - 8.0f });
            }
            const auto index = static_cast<float>(i);
            const auto value = moving.process(0.25f * std::sin(index * 0.23f), 0.5f + 0.5f * std::sin(index * 0.01f));
            require(std::isfinite(value) && std::abs(value) < 8.0f, "Modulated resonance produced unstable output");
        }
    }
}

void set(StratumProcessor& synth, Parameters::VoiceControl control, float plain)
{
    auto* parameter = synth.parameters.state.getParameter(Parameters::id(control));
    require(parameter != nullptr && parameter->isAutomatable(), "Voice parameter missing");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(plain));
}

void render(StratumProcessor& synth, juce::AudioBuffer<float>& buffer, int on, int off)
{
    juce::MidiBuffer events;
    if (on >= 0)
        events.addEvent(juce::MidiMessage::noteOn(1, 81, 1.0f), on);
    if (off >= 0)
        events.addEvent(juce::MidiMessage::noteOff(1, 81), off);
    synth.processBlock(buffer, events);
}

void testVoiceAndState()
{
    StratumProcessor synth;
    synth.prepareToPlay(48000.0, 4800);
    juce::AudioBuffer<float> audio(2, 4800);

    set(synth, Parameters::ampAttack, 30.0f);
    set(synth, Parameters::ampRelease, 40.0f);
    render(synth, audio, 77, 240);
    require(audio.getMagnitude(0, 77) == 0.0f && audio.getMagnitude(240, 500) > 0.003f
            && audio.getMagnitude(2160, 2640) == 0.0f, "Early MIDI note release or MIDI offset failed");

    set(synth, Parameters::ampAttack, 5.0f);
    set(synth, Parameters::ampRelease, 30.0f);
    set(synth, Parameters::cutoff, 220.0f);
    set(synth, Parameters::filterAttack, 2.0f);
    set(synth, Parameters::filterDecay, 50.0f);
    set(synth, Parameters::filterDepth, 4.0f);
    render(synth, audio, 0, -1);
    juce::AudioBuffer<float> dry;
    dry.makeCopyOf(audio);
    synth.releaseResources();
    set(synth, Parameters::filterMode, 1.0f);
    render(synth, audio, 0, -1);
    require(audio.getRMSLevel(0, 250, 200) > 4.0f * audio.getRMSLevel(0, 4000, 400),
            "Filter envelope failed to shape the note");
    require(dry.getRMSLevel(0, 4000, 400) > 0.06f, "Filter envelope changed amplitude while bypassed");

    // A fresh filter envelope on note two must be independent of the sustained first note.
    juce::MidiBuffer overlap;
    overlap.addEvent(juce::MidiMessage::noteOn(1, 81, 1.0f), 0);
    overlap.addEvent(juce::MidiMessage::noteOn(1, 76, 1.0f), 397);
    synth.releaseResources();
    synth.processBlock(audio, overlap);
    juce::AudioBuffer<float> firstOnly(2, 4800), secondOnly(2, 4800);
    synth.releaseResources();
    render(synth, firstOnly, 0, -1);
    synth.releaseResources();
    overlap.addEvent(juce::MidiMessage::noteOn(1, 76, 1.0f), 397);
    synth.processBlock(secondOnly, overlap);
    for (int sample = 0; sample < 4800; ++sample)
        near(audio.getSample(0, sample), firstOnly.getSample(0, sample) + secondOnly.getSample(0, sample),
             0.00001f, "Overlapping notes shared filter or envelope state");

    for (size_t i = 0; i < Parameters::voiceControlCount; ++i)
    {
        const auto id = Parameters::id(static_cast<Parameters::VoiceControl>(i));
        auto* parameter = synth.parameters.state.getParameter(id);
        parameter->setValueNotifyingHost(0.75f);
    }

    juce::MemoryBlock saved;
    synth.getStateInformation(saved);
    StratumProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (size_t i = 0; i < Parameters::voiceControlCount; ++i)
    {
        const auto id = Parameters::id(static_cast<Parameters::VoiceControl>(i));
        near(restored.parameters.state.getParameter(id)->getValue(), synth.parameters.state.getParameter(id)->getValue(),
             0.0001f, "v0.3 filter or envelope parameter did not round-trip");
    }

    // Build the oscillator-only APVTS state emitted by v0.2.
    const auto* levelId = Parameters::id(0, Parameters::level);
    auto* level = synth.parameters.state.getParameter(levelId);
    level->setValueNotifyingHost(0.65f);
    auto tree = synth.parameters.state.copyState();
    for (size_t i = 0; i < Parameters::voiceControlCount; ++i)
        tree.removeChild(tree.getChildWithProperty("id", Parameters::id(static_cast<Parameters::VoiceControl>(i))), nullptr);
    for (size_t i = 0; i < ModulationSettings::lfoCount; ++i)
        for (size_t j = 0; j < Parameters::lfoControlCount; ++j)
            tree.removeChild(tree.getChildWithProperty("id", Parameters::id(i, static_cast<Parameters::LfoControl>(j))), nullptr);
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        for (size_t j = 0; j < Parameters::routeControlCount; ++j)
            tree.removeChild(tree.getChildWithProperty("id", Parameters::id(i, static_cast<Parameters::RouteControl>(j))), nullptr);
    for (size_t i = 0; i < Parameters::effectControlCount; ++i)
        tree.removeChild(tree.getChildWithProperty("id", Parameters::id(static_cast<Parameters::EffectControl>(i))), nullptr);
    for (size_t oscillator = 0; oscillator < Parameters::oscillatorCount; ++oscillator)
        for (size_t i = 0; i < Parameters::expandedControlCount; ++i)
            tree.removeChild(tree.getChildWithProperty("id", Parameters::id(oscillator, static_cast<Parameters::ExpandedControl>(i))), nullptr);
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        tree.removeChild(tree.getChildWithProperty("id", Parameters::expandedRouteId(i)), nullptr);
    removeParametersAddedSinceV070(tree);
    require(tree.getNumChildren() == 10, "Legacy test state should contain ten oscillator parameters");
    juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), saved);

    StratumProcessor fresh;
    for (auto* instance : { &fresh, &restored })
    {
        instance->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        const auto state = instance->parameters.read();
        require(state.filter.mode == FilterMode::bypass && state.filter.depthOctaves == 0.0f,
                "Legacy preset did not bypass the filter");
        require(state.amplitude.attackMs == 5.0f && state.amplitude.releaseMs == 30.0f && state.amplitude.sustain == 1.0f,
                "Legacy envelope defaults changed");
        near(state.oscillators[0].level, 0.65f, 0.00001f, "Legacy oscillator setting lost");

        instance->prepareToPlay(48000.0, 4800);
        render(*instance, audio, 0, 1200);
        Oscillator originalOscillator;
        originalOscillator.start(48000.0, juce::MidiMessage::getMidiNoteInHertz(81), state.oscillators[0]);
        juce::LinearSmoothedValue<float> originalRamp;
        originalRamp.reset(48000.0, 0.005);
        originalRamp.setTargetValue(0.1f);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            if (i == 1200)
            {
                originalRamp.reset(48000.0, 0.03);
                originalRamp.setTargetValue(0.0f);
            }
            near(audio.getSample(0, i), originalOscillator.nextSample() * originalRamp.getNextValue(),
                 0.00001f, "Migrated v0.2 audio differed from the original signal path");
        }
    }

    // Exercise the new filter and both envelopes with all eight voices active.
    synth.releaseResources();
    for (const auto note : { 60, 62, 64, 65, 67, 69, 71, 72 })
        overlap.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);
    set(synth, Parameters::filterMode, 1.0f);
    set(synth, Parameters::cutoff, 700.0f);
    set(synth, Parameters::resonance, 8.0f);
    set(synth, Parameters::filterDepth, 7.0f);
    set(synth, Parameters::ampAttack, 5.0f);
    synth.processBlock(audio, overlap);
    require(audio.getMagnitude(0, 4800) > 0.01f, "Filtered polyphonic render was silent");
    for (int i = 0; i < 4800; ++i)
        require(std::isfinite(audio.getSample(0, i)) && std::abs(audio.getSample(0, i)) <= 1.0f,
                "Filtered polyphonic render was unstable");
}
}

void testVoiceEngine()
{
    testEnvelope();
    std::cout << "PASS: ADSR timing, early release, retrigger and active attack editing\n";
    testFilter();
    std::cout << "PASS: filter response, both modulation polarities, mode smoothing and resonance sweep at four sample rates\n";
    testVoiceAndState();
    std::cout << "PASS: note offsets, filter-envelope independence, filtered polyphony, v0.3 state and v0.2 migration/audio\n";
}
