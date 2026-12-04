#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

StratumProcessor::StratumProcessor(bool precision)
    : StratumProcessor(precision, static_cast<std::uint64_t>(juce::Random::getSystemRandom().nextInt64()))
{
}

StratumProcessor::StratumProcessor(bool precision, std::uint64_t seed)
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this), precisionContract(precision), effects(precision)
{
    setLatencySamples(precision ? EffectsRack::precisionLatency : 0);
    ExpandedWaveRenderer::prepare();
    for (size_t i = 0; i < voices.size(); ++i)
    {
        voices[i] = new SynthVoice(settings, synthesiser.block, voiceTriggers, seed, static_cast<int>(i));
        synthesiser.addVoice(voices[i]);
    }

    synthesiser.addSound(new SynthSound());
    synthesiser.setMinimumRenderingSubdivisionSize(1);
    auto initial = patch.get();
    initial.baseline = patch.fingerprint(initial);
    patch.set(std::move(initial));
}

void StratumProcessor::prepareToPlay(double sampleRate, int)
{
    bypassed = false;
    previewSampleRate.store(sampleRate, std::memory_order_relaxed);
    capture->resetStream(sampleRate);
    finalMeter.reset(sampleRate);
    telemetry.reset(sampleRate);
    effects.prepare(sampleRate);
    synthesiser.engine.prepare(sampleRate);
    for (auto* voice : voices)
        voice->prepareLayers(sampleRate);
    synthesiser.setCurrentPlaybackSampleRate(sampleRate);
    synthesiser.allNotesOff(0, false);
}

void StratumProcessor::releaseResources()
{
    synthesiser.allNotesOff(0, false);
    effects.reset();
    capture->resetStream(0.0);
    finalMeter.reset(0.0);
    telemetry.reset(0.0);
}

double StratumProcessor::getTailLengthSeconds() const
{
    // For a synced delay, a very low tempo yields the maximum supported delay time.
    const auto configured = EffectsRack::tailEstimate(parameters.readEffects(), 1.0);
    return Parameters::maximumReleaseMs / 1000.0 + juce::jmax(configured, effects.tailSeconds());
}

bool StratumProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
}

void StratumProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    bypassed = false;
    renderBlock(audio, midi, false);
}

void StratumProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    if (!precisionContract)
    {
        juce::AudioProcessor::processBlockBypassed(audio, midi);
        return;
    }
    if (!bypassed)
        synthesiser.allNotesOff(0, true);
    bypassed = true;
    midi.clear();
    renderBlock(audio, midi, true);
}

void StratumProcessor::renderBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, bool hostMuted)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear();
    const auto previous = settings;
    settings = parameters.read();
    double bpm = 0.0;
    if (auto* hostPlayHead = getPlayHead())
        if (const auto position = hostPlayHead->getPosition())
            bpm = position->getBpm().orFallback(0.0);
    auto* reading = telemetry.begin(audio.getNumSamples());
    synthesiser.engine.beginBlock(settings.matrix, bpm, reading != nullptr);
    for (auto* voice : voices)
        voice->updateSettings(previous);

    synthesiser.block.arm(reading, audio.getNumSamples());
    const auto tapToken = capture->token();
    const auto tap = oscira::AnalysisCapture::source(tapToken);
    const auto captureBus = [&]
    {
        if (audio.getNumChannels() > 0)
            capture->capture(tapToken, audio.getReadPointer(0), audio.getNumChannels() > 1 ? audio.getReadPointer(1) : nullptr,
                             static_cast<size_t>(audio.getNumSamples()));
    };
    const bool oscillator = tap == oscira::MonitorSource::oscillatorA || tap == oscira::MonitorSource::oscillatorB;
    bool stereoTap = false;
    if (oscillator && audio.getNumChannels() == 2)
    {
        const size_t index = tap == oscira::MonitorSource::oscillatorA ? 0 : 1;
        const auto& unison = settings.unison[index];
        stereoTap = unison.count > 1 && unison.blend > 0 && unison.spread > 0 && settings.oscillators[index].level > 0;
        if (!stereoTap)
            for (const auto* voice : voices)
                stereoTap |= voice->stereoOscillator(index);
    }
    synthesiser.monitorOscillator(oscillator ? capture.get() : nullptr, tapToken, stereoTap);
    synthesiser.renderNextBlock(audio, midi, 0, audio.getNumSamples());
    if (reading != nullptr && synthesiser.block.observed())
    {
        for (const auto* voice : voices)
        {
            const auto& last = voice->telemetry();
            if (last.sample == reading->sample && last.stream == reading->stream && last.note >= 0
                && last.amp.stage != oscira::EnvelopeReading::Stage::idle && last.trigger > reading->voice.trigger)
                reading->voice = last;
        }
        for (auto& route : reading->routes)
            if (route.voiceRequired)
                route.contribution *= route.source == static_cast<int>(ModSource::amplitudeEnvelope)
                    ? reading->voice.amp.value : reading->voice.filterEnvelope.value;
        telemetry.publish();
    }
    if (tap == oscira::MonitorSource::preFx) captureBus();
    effects.process(audio, settings.effects, synthesiser.engine.tempo(),
                    tap == oscira::MonitorSource::preEq ? capture.get() : nullptr, tapToken);
    if (tap == oscira::MonitorSource::postFx) captureBus();
    // Leave the original eight-voice sine engine's peak range linear.
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        auto* samples = audio.getWritePointer(channel);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto excess = std::abs(samples[i]) - 0.8f;
            if (excess > 0.0f)
                samples[i] = std::copysign(0.8f + 0.2f * excess / (0.2f + excess), samples[i]);
        }
    }

    if (hostMuted) audio.clear();
    if (tap == oscira::MonitorSource::finalOutput) captureBus();
    if (finalMeter.requested() && audio.getNumChannels() > 0)
        finalMeter.capture(audio.getReadPointer(0), audio.getNumChannels() > 1 ? audio.getReadPointer(1) : nullptr,
                           audio.getNumSamples());

    midi.clear();
}

juce::AudioProcessorEditor* StratumProcessor::createEditor()
{
    return new StratumEditor(*this);
}

void StratumProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (const auto xml = patch.capture().createXml())
        copyXmlToBinary(*xml, data);
}

void StratumProcessor::setStateInformation(const void* data, int size)
{
    if (data == nullptr || size <= 0)
        return;

    if (const auto xml = getXmlFromBinary(data, size))
        patch.restore(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StratumProcessor(true);
}
