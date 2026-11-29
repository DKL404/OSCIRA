#pragma once

#include "Oscillator.h"
#include "Envelope.h"
#include "VoiceFilter.h"
#include "Modulation.h"
#include "Effects.h"
#include <juce_audio_processors/juce_audio_processors.h>

class Parameters
{
public:
    static constexpr size_t oscillatorCount = 2;
    enum Control : size_t { waveform, octave, semitone, fine, level, controlCount };
    enum ExpandedControl : size_t { expandedWave, pulseWidth, foldDrive, organBlend, expandedControlCount };
    static const char* id(size_t oscillator, ExpandedControl) noexcept;
    static const char* expandedRouteId(size_t route) noexcept;
    enum VoiceControl : size_t
    {
        filterMode, cutoff, resonance, filterDepth,
        ampAttack, ampDecay, ampSustain, ampRelease,
        filterAttack, filterDecay, filterSustain, filterRelease, voiceControlCount
    };

    enum LfoControl : size_t { lfoWave, lfoRate, lfoDepth, lfoPhase, lfoSync, lfoDivision, lfoControlCount };
    enum RouteControl : size_t { routeSource, routeDestination, routeAmount, routeControlCount };

    enum EffectControl : size_t
    {
        distortionEnabled, distortionDrive, distortionTone, distortionMix, distortionOutput,
        chorusEnabled, chorusRate, chorusDepth, chorusWidth, chorusMix,
        delayEnabled, delayTime, delayFeedback, delayMode, delayClock, delayDivision, delayMix,
        reverbEnabled, reverbSize, reverbDecay, reverbDamping, reverbWidth, reverbMix,
        effectControlCount
    };

    struct Snapshot
    {
        std::array<OscillatorSettings, oscillatorCount> oscillators;
        FilterSettings filter;
        EnvelopeSettings amplitude, modulation;
        ModulationSettings matrix;
        EffectsSettings effects;
    };

    static constexpr float maximumReleaseMs = 5000.0f;
    static const char* id(VoiceControl) noexcept;
    static const char* id(size_t lfo, LfoControl) noexcept;
    static const char* id(size_t route, RouteControl) noexcept;
    static const char* id(EffectControl) noexcept;
    EffectsSettings readEffects() const noexcept;
    void restore(juce::ValueTree);

    explicit Parameters(juce::AudioProcessor&);
    Snapshot read() const noexcept;
    static const char* id(size_t oscillator, Control control) noexcept;

    juce::AudioProcessorValueTreeState state;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::array<std::array<const std::atomic<float>*, controlCount>, oscillatorCount> values {};
    std::array<std::array<const std::atomic<float>*, expandedControlCount>, oscillatorCount> expandedValues {};
    std::array<const std::atomic<float>*, ModulationSettings::routeCount> expandedDestinations {};
    std::array<const std::atomic<float>*, voiceControlCount> voiceValues {};
    std::array<const std::atomic<float>*, effectControlCount> effectValues {};
    std::array<std::array<const std::atomic<float>*, lfoControlCount>, ModulationSettings::lfoCount> lfoValues {};
    std::array<std::array<const std::atomic<float>*, routeControlCount>, ModulationSettings::routeCount> routeValues {};
};
