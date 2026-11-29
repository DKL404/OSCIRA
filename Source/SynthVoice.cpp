#include "SynthVoice.h"

#include <cmath>

namespace
{
std::uint64_t seedFor(std::uint64_t instance, std::uint64_t trigger, size_t lane) noexcept
{
    auto value = instance ^ (trigger * 0x9e3779b97f4a7c15ull + lane);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}
}

bool SynthVoice::canPlaySound(juce::SynthesiserSound* sound)
{
    return dynamic_cast<SynthSound*>(sound) != nullptr;
}

void SynthVoice::startNote(int midiNote, float velocity, juce::SynthesiserSound*, int)
{
    generation = ++triggerCounter;
    const auto noteHz = juce::MidiMessage::getMidiNoteInHertz(midiNote);
    for (size_t i = 0; i < oscillators.size(); ++i)
    {
        const auto& osc = settings.oscillators[i];
        const auto& unison = settings.unison[i];
        const auto seed = seedFor(instanceSeed, generation, i);
        VoiceRandom phase;
        phase.seed(seed, i);
        const auto offset = unison.count > 1 && unison.blend > 0 && osc.level > 0
            ? unison.phase + 0.5 * unison.random * phase.next() : 0.0;
        oscillators[i].start(getSampleRate(), noteHz, osc, offset);
        banks[i].start(getSampleRate(), noteHz, osc, unison, seed);
    }
    auxiliary.start(noteHz, settings.auxiliary, seedFor(instanceSeed, generation, 2));
    processingStereo = false;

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
        const bool changed = a.waveform != b.waveform || a.octave != b.octave || a.semitone != b.semitone
            || a.fineCents != b.fineCents || a.level != b.level || a.expanded != b.expanded
            || a.width != b.width || a.fold != b.fold || a.organ != b.organ;
        if (changed)
            oscillators[i].update(a);
        const auto& unison = settings.unison[i];
        if (unison.count > 1 || banks[i].active())
            banks[i].update(a, changed, unison);
    }

    amplitude.update(settings.amplitude);
    modulation.update(settings.modulation);
    const auto& a = settings.filter;
    const auto& b = previous.filter;
    if (a.mode != b.mode || a.cutoffHz != b.cutoffHz || a.resonance != b.resonance || a.depthOctaves != b.depthOctaves)
        filter.update(a);
    auxiliary.update(settings.auxiliary);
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

    const auto channels = output.getNumChannels();
    if (channels == 0) return;
    const bool layered = banks[0].active() || banks[1].active() || auxiliary.active() || processingStereo;
    for (int sample = startSample; sample < startSample + numSamples; ++sample)
    {
        const auto filterEnvelope = modulation.nextSample();
        const auto amplitudeEnvelope = amplitude.nextSample();
        if (firstModulationSample || modulationBlock.isTick(sample))
            updateModulation(modulationBlock.at(sample).evaluate(amplitudeEnvelope, filterEnvelope));

        const auto pitchA = pitchRatios[0].getNextValue();
        const auto pitchB = pitchRatios[1].getNextValue();
        const auto widthA = pulseModulation[0].getNextValue();
        const auto widthB = pulseModulation[1].getNextValue();
        const auto a = oscillators[0].nextSample(pitchA, widthA, !layered || banks[0].primaryAudible());
        const auto b = oscillators[1].nextSample(pitchB, widthB, !layered || banks[1].primaryAudible());
        if (!layered)
        {
            const auto filtered = filter.process(a + b, filterEnvelope, cutoffModulation.getNextValue());
            modulationBlock.observeOscillators(sample, a, b);
            const auto value = filtered * (amplitudeEnvelope * velocityGain) * gainModulation.getNextValue();
            for (int channel = 0; channel < channels; ++channel)
                output.addSample(channel, sample, value);
        }
        else
        {
            const auto bankA = banks[0].active() ? banks[0].next(a, pitchA, widthA) : std::array<float, 2>{a, a};
            const auto bankB = banks[1].active() ? banks[1].next(b, pitchB, widthB) : std::array<float, 2>{b, b};
            modulationBlock.observeStereoOscillators(sample, bankA, bankB);
            const auto auxiliarySignal = auxiliary.active() ? auxiliary.next() : 0.0f;
            const auto left = bankA[0] + bankB[0] + auxiliarySignal;
            const auto right = bankA[1] + bankB[1] + auxiliarySignal;
            const auto cutoff = cutoffModulation.getNextValue();
            const auto envelopeGain = amplitudeEnvelope * velocityGain;
            const auto matrixGain = gainModulation.getNextValue();
            if (channels == 2 && (processingStereo || banks[0].stereo() || banks[1].stereo() || left != right))
            {
                if (!processingStereo)
                {
                    filter.seedStereo();
                    processingStereo = true;
                }
                const auto filtered = filter.processStereo(left, right, filterEnvelope, cutoff);
                output.addSample(0, sample, filtered[0] * envelopeGain * matrixGain);
                output.addSample(1, sample, filtered[1] * envelopeGain * matrixGain);
                if (!banks[0].stereo() && !banks[1].stereo() && left == right && filter.stereoSettled())
                    processingStereo = false;
            }
            else
            {
                const auto input = channels == 1 ? 0.5f * (left + right) : left;
                const auto value = filter.process(input, filterEnvelope, cutoff) * envelopeGain * matrixGain;
                for (int channel = 0; channel < channels; ++channel)
                    output.addSample(channel, sample, value);
            }
        }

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
