#include "LayerStateFixture.h"
#include "PluginProcessor.h"
#include "EffectsPanel.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
constexpr double testRate = 48000.0;
constexpr double tau = juce::MathConstants<double>::twoPi;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void near(float value, float expected, float tolerance, const char* message)
{
    require(std::abs(value - expected) <= tolerance, message);
}

void bounded(const juce::AudioBuffer<float>& audio, float ceiling)
{
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        for (int sample = 0; sample < audio.getNumSamples(); ++sample)
        {
            const auto value = audio.getSample(channel, sample);
            require(std::isfinite(value) && std::abs(value) <= ceiling, "Effect output was unstable");
        }
}

void sine(juce::AudioBuffer<float>& audio, double rate, double hz, float amplitude, int offset = 0)
{
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto value = amplitude * static_cast<float>(std::sin(tau * hz * (i + offset) / rate));
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            audio.setSample(channel, i, value);
    }
}

float magnitude(const juce::AudioBuffer<float>& audio, double hz, int start, double rate = testRate)
{
    double real = 0.0, imaginary = 0.0;
    for (int i = start; i < audio.getNumSamples(); ++i)
    {
        const auto phase = tau * hz * i / rate;
        const auto value = audio.getSample(0, i);
        real += value * std::cos(phase);
        imaginary += value * std::sin(phase);
    }
    return static_cast<float>(2.0 * std::hypot(real, imaginary) / (audio.getNumSamples() - start));
}

float stereoDifference(const juce::AudioBuffer<float>& audio)
{
    double energy = 0.0;
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto value = audio.getSample(0, i) - audio.getSample(1, i);
        energy += static_cast<double>(value) * value;
    }
    return static_cast<float>(std::sqrt(energy / audio.getNumSamples()));
}

juce::AudioBuffer<float> renderSine(const EffectsSettings& settings, int channels, int count, double hz, float input)
{
    EffectsRack rack;
    rack.prepare(testRate);
    juce::AudioBuffer<float> audio(channels, count);
    sine(audio, testRate, hz, input);
    rack.process(audio, settings, 120.0);
    return audio;
}

void testDistortion()
{
    EffectsSettings settings;
    settings.distortion = { true, 30.0f, 1.0f, 1.0f, 0.0f };
    const auto audio = renderSine(settings, 2, 12000, 9000.0, 0.35f);
    juce::AudioBuffer<float> naive(1, 12000);
    sine(naive, testRate, 9000.0, 0.35f);
    for (int i = 0; i < naive.getNumSamples(); ++i)
        naive.setSample(0, i, std::tanh(naive.getSample(0, i) * juce::Decibels::decibelsToGain(30.0f)));

    const auto wetRatio = magnitude(audio, 21000.0, 2400) / magnitude(audio, 9000.0, 2400);
    const auto naiveRatio = magnitude(naive, 21000.0, 2400) / magnitude(naive, 9000.0, 2400);
    require(wetRatio < 0.4f * naiveRatio, "Oversampling did not sufficiently attenuate the 21 kHz alias");
    std::cout << "Distortion alias at 21 kHz: "
              << 20.0f * std::log10(wetRatio / naiveRatio) << " dB relative to base-rate saturation\n";
    require(magnitude(audio, 9000.0, 2400) > 0.6f, "Distortion attenuated the fundamental excessively");
    bounded(audio, 1.8f);

    settings.distortion.outputDb = -6.0f;
    const auto trimmed = renderSine(settings, 2, 12000, 9000.0, 0.35f);
    near(trimmed.getRMSLevel(0, 2400, 9600) / audio.getRMSLevel(0, 2400, 9600), 0.501187f, 0.0001f, "Distortion output trim gain");
    settings.distortion.tone = 0.0f;
    const auto dark = renderSine(settings, 2, 12000, 9000.0, 0.35f);
    require(dark.getRMSLevel(0, 2400, 9600) < 0.2f * trimmed.getRMSLevel(0, 2400, 9600), "Tone failed to attenuate highs");

    settings.distortion = { true, 0.0f, 1.0f, 0.5f, 0.0f };
    const auto blend = renderSine(settings, 2, 12000, 3000.0, 0.04f);
    near(magnitude(blend, 3000.0, 2400), 0.04f, 0.002f, "Dry/wet latency alignment attenuated the blended signal");

    EffectsRack ramp;
    ramp.prepare(testRate);
    EffectsSettings automated;
    juce::AudioBuffer<float> constant(2, 4096);
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int ch = 0; ch < constant.getNumChannels(); ++ch)
            std::fill_n(constant.getWritePointer(ch), constant.getNumSamples(), 0.15f);
        if (pass == 1)
            automated.distortion = { true, 22.0f, 0.9f, 0.75f, 0.0f };
        ramp.process(constant, automated, 120.0);
    }
    near(constant.getSample(0, 0), 0.15f, 0.008f, "Distortion enable jumped at the block boundary");
    require(constant.getSample(0, 4095) > 0.5f, "Distortion enable did not settle");
}

void testChorus()
{
    EffectsSettings settings;
    settings.chorus = { true, 3.0f, 5.0f, 1.0f, 0.65f };
    const auto wide = renderSine(settings, 2, 120000, 400.0, 0.4f);
    require(stereoDifference(wide) > 0.12f, "Chorus width did not create stereo difference");
    require(magnitude(wide, 403.0, 24000) > 0.01f && magnitude(wide, 397.0, 24000) > 0.01f,
            "Chorus modulation was not reflected at its configured rate");
    const auto mono = renderSine(settings, 1, 48000, 400.0, 0.4f);
    settings.chorus.width = 0.0f;
    const auto narrow = renderSine(settings, 2, 48000, 400.0, 0.4f);
    near(stereoDifference(narrow), 0.0f, 0.0f, "Zero chorus width changed centre placement");
    for (int i = 0; i < mono.getNumSamples(); ++i)
        near(mono.getSample(0, i), narrow.getSample(0, i), 0.0f, "Mono chorus did not use the centre modulation path");
    require(mono.getRMSLevel(0, 2400, 45600) > 0.12f, "Mono chorus cancelled the signal");

    settings.chorus.mix = 1.0f;
    settings.chorus.depthMs = 0.0f;
    EffectsRack rack;
    rack.prepare(testRate);
    juce::AudioBuffer<float> impulse(1, 1024);
    impulse.clear();
    impulse.setSample(0, 0, 1.0f);
    rack.process(impulse, settings, 120.0);
    near(impulse.getSample(0, 576), 1.0f, 0.0001f, "Chorus base delay or wet level is incorrect");
    near(impulse.getSample(0, 0), 0.0f, 0.0f, "Fully wet chorus leaked the dry signal");
}

void testDelay()
{
    EffectsSettings cfg;
    cfg.delay = { true, 10.0f, 0.5f, true, false, 6, 1.0f };
    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0 })
    {
        EffectsRack rack;
        rack.prepare(rate);
        const auto time = static_cast<int>(rate * 0.01);
        juce::AudioBuffer<float> audio(2, 5 * time);
        audio.clear();
        audio.setSample(0, 0, 1.0f);
        audio.setSample(1, 0, 1.0f);
        rack.process(audio, cfg, 120.0);
        near(audio.getSample(0, time), 1.0f, 0.0001f, "Ping-pong first echo timing");
        near(audio.getSample(1, time), 0.0f, 0.0f, "Ping-pong first echo leaked right");
        near(audio.getSample(1, 2 * time), 0.5f, 0.0001f, "Ping-pong second echo timing or gain");
        near(audio.getSample(0, 3 * time), 0.25f, 0.0001f, "Ping-pong feedback decay");

        cfg.delay.pingPong = false;
        rack.prepare(rate);
        audio.clear();
        audio.setSample(0, 0, 1.0f);
        rack.process(audio, cfg, 120.0);
        near(audio.getSample(0, 2 * time), 0.5f, 0.0001f, "Stereo feedback did not stay on its input channel");
        require(audio.getMagnitude(1, 0, audio.getNumSamples()) == 0.0f, "Stereo delay leaked right");
        cfg.delay.pingPong = true;
        rack.prepare(rate);
        juce::AudioBuffer<float> mono(1, 4 * time);
        mono.clear();
        mono.setSample(0, 0, 1.0f);
        rack.process(mono, cfg, 120.0);
        near(mono.getSample(0, time), 1.0f, 0.0001f, "Mono delay lost the first echo");
        near(mono.getSample(0, 2 * time), 0.5f, 0.0001f, "Mono delay lost feedback");
    }

    cfg.delay.pingPong = false;
    cfg.delay.sync = true;
    cfg.delay.division = 6;
    cfg.delay.feedback = 0.55f;
    EffectsRack clocked;
    clocked.prepare(testRate);
    juce::AudioBuffer<float> steady(1, 61000);
    sine(steady, testRate, 173.0, 0.3f);
    clocked.process(steady, cfg, 120.0);
    const auto before = steady.getSample(0, 60999);
    juce::AudioBuffer<float> changed(1, 5000);
    sine(changed, testRate, 173.0, 0.3f, 61000);
    clocked.process(changed, cfg, 60.0);
    near(changed.getSample(0, 0), before, 0.016f, "Tempo step jumped the delay output");
    for (int i = 1; i < changed.getNumSamples(); ++i)
        require(std::abs(changed.getSample(0, i) - changed.getSample(0, i - 1)) < 0.021f, "Delay time crossfade clicked");

    cfg.delay.feedback = 0.0f;
    for (const auto rate : { 32000.0, 48000.0, 96000.0 })
        for (const auto bpm : { 0.0, 60.0, 120.0 })
        {
            clocked.prepare(rate);
            const auto expected = static_cast<int>(rate * 60.0 / (bpm == 0.0 ? 120.0 : bpm));
            juce::AudioBuffer<float> impulse(1, expected + 16);
            impulse.clear();
            impulse.setSample(0, 0, 1.0f);
            clocked.process(impulse, cfg, bpm);
            near(impulse.getSample(0, expected), 1.0f, 0.0001f, "Synced delay timing or missing BPM fallback");
        }
}

juce::AudioBuffer<float> reverbImpulse(double rate, float size, float decay, float damping, float width, int channels = 2)
{
    EffectsSettings settings;
    settings.reverb = { true, size, decay, damping, width, 1.0f };
    EffectsRack rack;
    rack.prepare(rate);
    juce::AudioBuffer<float> audio(channels, static_cast<int>(rate * 1.3));
    audio.clear();
    for (int i = 0; i < channels; ++i)
        audio.setSample(i, 0, 1.0f);
    rack.process(audio, settings, 120.0);
    return audio;
}

int firstAudible(const juce::AudioBuffer<float>& audio)
{
    for (int i = 0; i < audio.getNumSamples(); ++i)
        if (std::abs(audio.getSample(0, i)) > 0.001f)
            return i;
    return -1;
}

float spectralSlope(const juce::AudioBuffer<float>& audio, int start, int count)
{
    double high = 0.0, total = 0.0;
    for (int i = start; i < start + count; ++i)
    {
        const auto sample = audio.getSample(0, i);
        const auto difference = sample - audio.getSample(0, i - 1);
        high += difference * difference;
        total += sample * sample;
    }
    return static_cast<float>(high / total);
}

void testReverb()
{
    for (const auto rate : { 32000.0, 44100.0, 48000.0, 96000.0 })
    {
        for (const auto size : { 0.0f, 0.5f, 1.0f })
        {
            const auto shortRoom = reverbImpulse(rate, size, 0.25f, 0.25f, 1.0f);
            const auto longRoom = reverbImpulse(rate, size, 5.0f, 0.25f, 1.0f);
            const auto late = static_cast<int>(rate * 0.8);
            const auto count = static_cast<int>(rate * 0.4);
            const auto longEnergy = longRoom.getRMSLevel(0, late, count);
            require(longEnergy > 0.00001f && longEnergy > 12.0f * shortRoom.getRMSLevel(0, late, count),
                    "Reverb decay did not extend the late tail");
            require(stereoDifference(longRoom) > 0.0001f, "Reverb did not produce stereo output");
            near(longRoom.getSample(0, 0), 0.0f, 0.0f, "Fully wet reverb leaked dry impulse");
            bounded(longRoom, 1.0f);
        }
    }

    const auto small = reverbImpulse(testRate, 0.0f, 4.0f, 0.0f, 1.0f);
    const auto large = reverbImpulse(testRate, 1.0f, 4.0f, 0.0f, 1.0f);
    require(firstAudible(small) > 0 && firstAudible(large) > 3 * firstAudible(small), "Room size did not change reflection timing");
    const auto damped = reverbImpulse(testRate, 1.0f, 4.0f, 1.0f, 1.0f);
    require(spectralSlope(damped, 17000, 30000) < 0.65f * spectralSlope(large, 17000, 30000), "Damping did not remove high-frequency tail energy");
    const auto mono = reverbImpulse(testRate, 1.0f, 4.0f, 0.0f, 1.0f, 1);
    const auto narrow = reverbImpulse(testRate, 1.0f, 4.0f, 0.0f, 0.0f);
    near(stereoDifference(narrow), 0.0f, 0.0f, "Zero reverb width is not centred");
    for (int i = 0; i < mono.getNumSamples(); ++i)
        near(mono.getSample(0, i), 0.5f * (large.getSample(0, i) + large.getSample(1, i)),
             0.0000001f, "Mono reverb did not preserve the wet centre");
    require(mono.getMagnitude(0, mono.getNumSamples()) > 0.03f, "Mono reverb collapsed");
}

void testBypassAndTails()
{
    EffectsRack rack;
    rack.prepare(testRate);
    EffectsSettings settings;
    juce::AudioBuffer<float> input(2, 513), original;
    sine(input, testRate, 733.0, 0.82f);
    original.makeCopyOf(input);
    rack.process(input, settings, 126.0);
    for (int i = 0; i < input.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            near(input.getSample(ch, i), original.getSample(ch, i), 0.0f, "Fully bypassed rack changed the audio");

    // Bypass before the first reflection. Already queued wet audio must still arrive.
    for (const auto useReverb : { false, true })
    {
        rack.prepare(testRate);
        settings.delay = { !useReverb, 15.0f, 0.55f, false, false, 6, 1.0f };
        settings.reverb = { useReverb, 0.5f, 0.35f, 0.5f, 0.8f, 1.0f };
        juce::AudioBuffer<float> trigger(2, 128);
        trigger.clear();
        trigger.setSample(0, 0, 1.0f);
        trigger.setSample(1, 0, 1.0f);
        rack.process(trigger, settings, 120.0);
        require(rack.hasActiveTails(), "Effect did not register an active tail");
        settings.delay.enabled = settings.reverb.enabled = false;
        juce::AudioBuffer<float> tail(2, 4800);
        tail.clear();
        rack.process(tail, settings, 120.0);
        require(tail.getMagnitude(0, tail.getNumSamples()) > 0.03f && rack.hasActiveTails(),
                "Bypass cut off an existing effect tail");
        juce::AudioBuffer<float> silence(2, 144000);
        silence.clear();
        rack.process(silence, settings, 120.0);
        require(!rack.hasActiveTails(), "Effect never retired its inaudible bypass tail");
        sine(input, testRate, 733.0, 0.82f);
        rack.process(input, settings, 120.0);
        for (int i = 0; i < input.getNumSamples(); ++i)
            near(input.getSample(0, i), original.getSample(0, i), 0.0f, "Idle tail stage changed subsequent dry audio");
    }
}

void set(StratumProcessor& synth, Parameters::EffectControl control, float value)
{
    auto* parameter = synth.parameters.state.getParameter(Parameters::id(control));
    require(parameter != nullptr && parameter->isAutomatable(), "Missing FX automation parameter");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void testStateAndMigration()
{
    StratumProcessor synth, restored;
    for (size_t i = 0; i < Parameters::effectControlCount; ++i)
    {
        auto* parameter = synth.parameters.state.getParameter(Parameters::id(static_cast<Parameters::EffectControl>(i)));
        parameter->setValueNotifyingHost(parameter->convertTo0to1(parameter->convertFrom0to1(0.73f)));
    }
    auto* const pitch = synth.parameters.state.getParameter(Parameters::id(1, Parameters::octave));
    pitch->setValueNotifyingHost(pitch->convertTo0to1(2.0f));
    auto* const route = synth.parameters.state.getParameter(Parameters::id(0, Parameters::routeSource));
    route->setValueNotifyingHost(route->convertTo0to1(2.0f));
    juce::MemoryBlock state;
    synth.getStateInformation(state);
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    for (int i = 0; i < synth.getParameters().size(); ++i)
        near(restored.getParameters()[i]->getValue(), synth.getParameters()[i]->getValue(), 0.0001f, "v0.5 state failed to round-trip");

    auto legacy = synth.parameters.state.copyState();
    for (size_t i = 0; i < Parameters::effectControlCount; ++i)
        legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(static_cast<Parameters::EffectControl>(i))), nullptr);
    for (size_t oscillator = 0; oscillator < Parameters::oscillatorCount; ++oscillator)
        for (size_t i = 0; i < Parameters::expandedControlCount; ++i)
            legacy.removeChild(legacy.getChildWithProperty("id", Parameters::id(oscillator, static_cast<Parameters::ExpandedControl>(i))), nullptr);
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        legacy.removeChild(legacy.getChildWithProperty("id", Parameters::expandedRouteId(i)), nullptr);
    removeParametersAddedSinceV070(legacy);
    require(legacy.getNumChildren() == 46, "v0.4 fixture should contain 46 parameters");
    juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), state);
    StratumProcessor fresh;
    for (auto* instance : { &fresh, &restored })
    {
        instance->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const auto params = instance->parameters.read();
        require(!params.effects.distortion.enabled && !params.effects.chorus.enabled
                && !params.effects.delay.enabled && !params.effects.reverb.enabled, "Legacy state enabled an effect");
        require(params.oscillators[1].octave == 2.0f && params.matrix.routes[0].source == ModSource::lfo2,
                "v0.4 migration altered earlier controls");
        require(instance->getTailLengthSeconds() == 5.0, "Bypassed rack changed the legacy reported tail");
    }

}

void configureAll(StratumProcessor& synth)
{
    using P = Parameters;
    set(synth, P::distortionEnabled, 1.0f);
    set(synth, P::distortionDrive, 29.0f);
    set(synth, P::distortionMix, 70.0f);
    set(synth, P::distortionOutput, 9.0f);
    set(synth, P::chorusEnabled, 1.0f);
    set(synth, P::chorusWidth, 100.0f);
    set(synth, P::chorusDepth, 8.0f);
    set(synth, P::delayEnabled, 1.0f);
    set(synth, P::delayTime, 1600.0f);
    set(synth, P::delayFeedback, 85.0f);
    set(synth, P::delayMode, 1.0f);
    set(synth, P::reverbEnabled, 1.0f);
    set(synth, P::reverbSize, 100.0f);
    set(synth, P::reverbDecay, 12.0f);
}

void testRackPerformance()
{
    for (const auto effects : { false, true })
    {
        StratumProcessor synth;
        if (effects)
            configureAll(synth);

        synth.prepareToPlay(testRate, 256);
        juce::AudioBuffer<float> buffer(2, 256);
        juce::MidiBuffer midi;
        for (int note = 0; note < 8; ++note)
            midi.addEvent(juce::MidiMessage::noteOn(1, 55 + note, 0.9f), 0);
        synth.processBlock(buffer, midi);
        require(!effects || synth.getTailLengthSeconds() > 30.0, "Processor did not report long effect tails");
        const auto measure = [&](int blocks)
        {
            const auto start = std::chrono::steady_clock::now();
            for (int block = 0; block < blocks; ++block)
                synth.processBlock(buffer, midi);
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        };
        const auto sustained = measure(1500);
        bounded(buffer, 1.0f);
        for (int note = 0; note < 8; ++note)
            midi.addEvent(juce::MidiMessage::noteOff(1, 55 + note), 0);
        const auto tail = measure(750);
        bounded(buffer, 1.0f);
        if (effects)
            require(buffer.getMagnitude(0, buffer.getNumSamples()) > 0.001f, "Long effect tail ended prematurely");

        std::cout << (effects ? "All four effects with long settings" : "Effects bypassed")
                  << ": 8 s/eight voices in " << sustained << " s, 4 s after note-off in " << tail << " s\n";
    }
}
}

void testEffectsEngine()
{
    testDistortion();
    testChorus();
    testDelay();
    testReverb();
    std::cout << "PASS: distortion alias/gain, chorus width/rate, delay timing/sync/feedback and reverb decay/damping at multiple rates\n";
    testBypassAndTails();
    testStateAndMigration();
    std::cout << "PASS: mono/stereo checks, exact dry bypass, natural tail continuation and retirement, state migration\n";
    testRackPerformance();
}
