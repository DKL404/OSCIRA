#include "SynthVoice.h"

#include <cmath>

bool SynthVoice::canPlaySound(juce::SynthesiserSound* sound)
{
    return dynamic_cast<SynthSound*>(sound) != nullptr;
}

void SynthVoice::startNote(int midiNote, float velocity, juce::SynthesiserSound*, int)
{
    generation = ++triggerCounter;
    const auto noteHz = juce::MidiMessage::getMidiNoteInHertz(midiNote);
    for (size_t i = 0; i < oscillators.size(); ++i)
        oscillators[i].start(getSampleRate(), noteHz, settings.oscillators[i]);

    velocityGain = 0.1f * velocity;
    amplitude.start(getSampleRate(), settings.amplitude);
    modulation.start(getSampleRate(), settings.modulation);
    filter.start(getSampleRate(), settings.filter);
    firstModulationSample = true;
    lastModulation = {};
}

void SynthVoice::stopNote(float, bool allowTailOff)
{
    if (!allowTailOff)
    {
        amplitude.reset();
        modulation.reset();
        clearCurrentNote();
        return;
    }

    amplitude.release();
    modulation.release();
}

void SynthVoice::updateSettings(const Parameters::Snapshot& previous) noexcept
{
    if (!isVoiceActive())
        return;

    for (size_t i = 0; i < oscillators.size(); ++i)
    {
        const auto& a = settings.oscillators[i];
        const auto& b = previous.oscillators[i];
        if (a.waveform != b.waveform || a.octave != b.octave || a.semitone != b.semitone
            || a.fineCents != b.fineCents || a.level != b.level || a.expanded != b.expanded
            || a.width != b.width || a.fold != b.fold || a.organ != b.organ)
            oscillators[i].update(a);
    }

    amplitude.update(settings.amplitude);
    modulation.update(settings.modulation);
    const auto& a = settings.filter;
    const auto& b = previous.filter;
    if (a.mode != b.mode || a.cutoffHz != b.cutoffHz || a.resonance != b.resonance || a.depthOctaves != b.depthOctaves)
        filter.update(a);
}

void SynthVoice::updateModulation(const ModulationValues& next) noexcept
{
    const auto updatePitch = [this](size_t i, float semitones, float previous)
    {
        auto& ratio = pitchRatios[i];
        if (firstModulationSample)
        {
            ratio.reset(Lfo::interval);
            ratio.setCurrentAndTargetValue(std::exp2(semitones / 12.0));
        }
        else if (semitones != previous)
        {
            ratio.setTargetValue(std::exp2(semitones / 12.0));
        }
    };

    updatePitch(0, next.pitchA, lastModulation.pitchA);
    updatePitch(1, next.pitchB, lastModulation.pitchB);
    if (firstModulationSample)
    {
        cutoffModulation.reset(Lfo::interval);
        gainModulation.reset(Lfo::interval);
        cutoffModulation.setCurrentAndTargetValue(next.cutoffOctaves);
        gainModulation.setCurrentAndTargetValue(next.gain);
    }
    else
    {
        cutoffModulation.setTargetValue(next.cutoffOctaves);
        gainModulation.setTargetValue(next.gain);
    }
    for (size_t i = 0; i < pulseModulation.size(); ++i)
    {
        const auto applied = settings.oscillators[i].expanded == ExpandedWave::pulse ? next.pulse[i] : 0.0f;
        if (firstModulationSample)
        {
            pulseModulation[i].reset(Lfo::interval);
            pulseModulation[i].setCurrentAndTargetValue(applied);
        }
        else
            pulseModulation[i].setTargetValue(applied);
    }
    firstModulationSample = false;
    lastModulation = next;
}

void SynthVoice::renderNextBlock(juce::AudioBuffer<float>& output, int startSample, int numSamples)
{
    if (!isVoiceActive())
        return;

    for (int sample = startSample; sample < startSample + numSamples; ++sample)
    {
        const auto filterEnvelope = modulation.nextSample();
        const auto amplitudeEnvelope = amplitude.nextSample();
        if (firstModulationSample || modulationBlock.isTick(sample))
            updateModulation(modulationBlock.at(sample).evaluate(amplitudeEnvelope, filterEnvelope));

        const auto a = oscillators[0].nextSample(pitchRatios[0].getNextValue(), pulseModulation[0].getNextValue());
        const auto b = oscillators[1].nextSample(pitchRatios[1].getNextValue(), pulseModulation[1].getNextValue());
        const auto filtered = filter.process(a + b, filterEnvelope, cutoffModulation.getNextValue());
        modulationBlock.observeOscillators(sample, a, b);
        const auto value = filtered * (amplitudeEnvelope * velocityGain) * gainModulation.getNextValue();

        for (int channel = 0; channel < output.getNumChannels(); ++channel)
            output.addSample(channel, sample, value);

        if (modulationBlock.observe(sample))
        {
            reading = {generation, modulationBlock.observedSample(), modulationBlock.observedStream(), getCurrentlyPlayingNote(), slot,
                       {}, {pitchRatios[0].getCurrentValue(), pitchRatios[1].getCurrentValue()},
                       gainModulation.getCurrentValue(), velocityGain, amplitude.read(), modulation.read(), filter.read()};
            for (size_t i = 0; i < oscillators.size(); ++i)
            {
                reading.pitchHz[i] = oscillators[i].baseIncrement() * reading.matrixPitchRatio[i] * getSampleRate();
                if (settings.oscillators[i].expanded == ExpandedWave::pulse)
                    reading.pulseWidth[i] = oscillators[i].effectiveWidth();
            }
        }

        if (amplitude.isIdle())
        {
            clearCurrentNote();
            break;
        }
    }
}
