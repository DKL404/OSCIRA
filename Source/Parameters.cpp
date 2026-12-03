#include "Parameters.h"

#include <cmath>

namespace
{
class DiscreteParameter final : public juce::AudioParameterInt
{
public:
    using juce::AudioParameterInt::AudioParameterInt;
    bool isDiscrete() const override { return true; }
};

constexpr const char* ids[Parameters::oscillatorCount][Parameters::controlCount] {
    { "oscA.waveform", "oscA.octave", "oscA.semitone", "oscA.fine", "oscA.level" },
    { "oscB.waveform", "oscB.octave", "oscB.semitone", "oscB.fine", "oscB.level" }
};
constexpr const char* expandedIds[Parameters::oscillatorCount][Parameters::expandedControlCount] {
    {"oscA.expandedWave", "oscA.pulseWidth", "oscA.foldDrive", "oscA.organBlend"},
    {"oscB.expandedWave", "oscB.pulseWidth", "oscB.foldDrive", "oscB.organBlend"}
};
constexpr const char* expandedRouteIds[ModulationSettings::routeCount] {
    "route1.expandedDestination", "route2.expandedDestination", "route3.expandedDestination", "route4.expandedDestination"
};
constexpr const char* unisonIds[2][Parameters::unisonControlCount] {
    {"oscA.unisonCount", "oscA.unisonDetune", "oscA.unisonSpread", "oscA.unisonBlend", "oscA.unisonPhase", "oscA.unisonRandom"},
    {"oscB.unisonCount", "oscB.unisonDetune", "oscB.unisonSpread", "oscB.unisonBlend", "oscB.unisonPhase", "oscB.unisonRandom"}
};
constexpr const char* layerIds[] {"sub.waveform", "sub.octave", "sub.level", "noise.type", "noise.level"};
constexpr const char* voiceIds[Parameters::voiceControlCount] {
    "filter.mode", "filter.cutoff", "filter.resonance", "filter.depth",
    "ampEnv.attack", "ampEnv.decay", "ampEnv.sustain", "ampEnv.release",
    "filterEnv.attack", "filterEnv.decay", "filterEnv.sustain", "filterEnv.release"
};
constexpr const char* lfoIds[ModulationSettings::lfoCount][Parameters::lfoControlCount] {
    { "lfo1.waveform", "lfo1.rate", "lfo1.depth", "lfo1.phase", "lfo1.sync", "lfo1.division" },
    { "lfo2.waveform", "lfo2.rate", "lfo2.depth", "lfo2.phase", "lfo2.sync", "lfo2.division" }
};
constexpr const char* routeIds[ModulationSettings::routeCount][Parameters::routeControlCount] {
    { "route1.source", "route1.destination", "route1.amount" },
    { "route2.source", "route2.destination", "route2.amount" },
    { "route3.source", "route3.destination", "route3.amount" },
    { "route4.source", "route4.destination", "route4.amount" }
};
constexpr const char* eqBandIds[oscira::eqBandCount][Parameters::eqControlCount] {
    {"fx.eq.band1.enabled", "fx.eq.band1.type", "fx.eq.band1.frequency", "fx.eq.band1.gain", "fx.eq.band1.q"},
    {"fx.eq.band2.enabled", "fx.eq.band2.type", "fx.eq.band2.frequency", "fx.eq.band2.gain", "fx.eq.band2.q"},
    {"fx.eq.band3.enabled", "fx.eq.band3.type", "fx.eq.band3.frequency", "fx.eq.band3.gain", "fx.eq.band3.q"},
    {"fx.eq.band4.enabled", "fx.eq.band4.type", "fx.eq.band4.frequency", "fx.eq.band4.gain", "fx.eq.band4.q"},
    {"fx.eq.band5.enabled", "fx.eq.band5.type", "fx.eq.band5.frequency", "fx.eq.band5.gain", "fx.eq.band5.q"},
    {"fx.eq.band6.enabled", "fx.eq.band6.type", "fx.eq.band6.frequency", "fx.eq.band6.gain", "fx.eq.band6.q"},
};
constexpr const char* distortionIds[] {
    "fx.distortion.algorithm", "fx.distortion.crushBits", "fx.distortion.crushRate",
    "fx.distortion.preHpEnabled", "fx.distortion.preHpHz", "fx.distortion.postLpEnabled", "fx.distortion.postLpHz"
};
constexpr const char* effectIds[Parameters::effectControlCount] {
    "fx.distortion.enabled", "fx.distortion.drive", "fx.distortion.tone", "fx.distortion.mix", "fx.distortion.output",
    "fx.chorus.enabled", "fx.chorus.rate", "fx.chorus.depth", "fx.chorus.width", "fx.chorus.mix",
    "fx.delay.enabled", "fx.delay.time", "fx.delay.feedback", "fx.delay.mode", "fx.delay.clock", "fx.delay.division", "fx.delay.mix",
    "fx.reverb.enabled", "fx.reverb.size", "fx.reverb.decay", "fx.reverb.damping", "fx.reverb.width", "fx.reverb.mix"
};
}

Parameters::Parameters(juce::AudioProcessor& processor)
    : state(processor, nullptr, "STRATUM", createLayout())
{
    for (size_t oscillator = 0; oscillator < oscillatorCount; ++oscillator)
        for (size_t control = 0; control < controlCount; ++control)
            values[oscillator][control] = state.getRawParameterValue(ids[oscillator][control]);

    for (size_t i = 0; i < voiceValues.size(); ++i)
        voiceValues[i] = state.getRawParameterValue(voiceIds[i]);

    const auto cache = [this](auto& valuesToCache, const auto& parameterIds)
    {
        for (size_t i = 0; i < valuesToCache.size(); ++i)
            for (size_t j = 0; j < valuesToCache[i].size(); ++j)
                valuesToCache[i][j] = state.getRawParameterValue(parameterIds[i][j]);
    };
    cache(lfoValues, lfoIds);
    cache(routeValues, routeIds);
    cache(expandedValues, expandedIds);
    for (size_t i = 0; i < distortionValues.size(); ++i)
        distortionValues[i] = state.getRawParameterValue(distortionIds[i]);
    cache(unisonValues, unisonIds);
    cache(eqValues, eqBandIds);
    eqEnabled = state.getRawParameterValue(eqEnableId);
    for (size_t i = 0; i < layerValues.size(); ++i)
        layerValues[i] = state.getRawParameterValue(layerIds[i]);
    for (size_t i = 0; i < expandedDestinations.size(); ++i)
        expandedDestinations[i] = state.getRawParameterValue(expandedRouteIds[i]);
    for (size_t i = 0; i < effectValues.size(); ++i)
        effectValues[i] = state.getRawParameterValue(effectIds[i]);
}

const char* Parameters::id(size_t oscillator, Control control) noexcept
{
    return ids[oscillator][control];
}

const char* Parameters::id(size_t oscillator, ExpandedControl control) noexcept { return expandedIds[oscillator][control]; }
const char* Parameters::id(size_t oscillator, UnisonControl control) noexcept { return unisonIds[oscillator][control]; }
const char* Parameters::id(LayerControl control) noexcept { return layerIds[control]; }
const char* Parameters::expandedRouteId(size_t route) noexcept { return expandedRouteIds[route]; }

const char* Parameters::id(VoiceControl control) noexcept
{
    return voiceIds[control];
}

const char* Parameters::id(size_t lfo, LfoControl control) noexcept
{
    return lfoIds[lfo][control];
}

const char* Parameters::id(size_t route, RouteControl control) noexcept
{
    return routeIds[route][control];
}

const char* Parameters::id(DistortionControl c) noexcept { return distortionIds[c]; }

const char* Parameters::id(EffectControl control) noexcept
{
    return effectIds[control];
}

const char* Parameters::eqId(size_t band, EqControl control) noexcept { return eqBandIds[band][control]; }

oscira::EqSettings Parameters::readEq(bool includeParked) const noexcept
{
    oscira::EqSettings result;
    result.enabled = eqEnabled->load(std::memory_order_relaxed) != 0;
    if (!includeParked && !result.enabled)
        return result;
    for (size_t i = 0; i < result.bands.size(); ++i)
    {
        const auto load = [&](EqControl control) { return eqValues[i][control]->load(std::memory_order_relaxed); };
        auto& band = result.bands[i];
        band.enabled = load(eqBandEnabled) != 0;
        if (!includeParked && !band.enabled) continue;
        band.type = static_cast<oscira::EqType>(static_cast<int>(load(eqType)));
        band.frequency = load(eqFrequency);
        band.gain = load(eqGain);
        band.q = load(eqQ);
    }
    return result;
}

EffectsSettings Parameters::readEffects() const noexcept
{
    const auto raw = [this](EffectControl control) { return effectValues[control]->load(std::memory_order_relaxed); };
    const auto enabled = [&](EffectControl control) { return raw(control) != 0.0f; };
    const auto percent = [&](EffectControl control) { return raw(control) * 0.01f; };
    EffectsSettings result;
    result.distortion = { enabled(distortionEnabled), raw(distortionDrive), percent(distortionTone),
                          percent(distortionMix), raw(distortionOutput) };
    const auto distortion = [&](DistortionControl c) { return distortionValues[c]->load(std::memory_order_relaxed); };
    result.distortion.bitcrush = distortion(algorithm) != 0;
    result.distortion.bits = static_cast<int>(distortion(crushBits));
    result.distortion.crushRate = distortion(crushRate);
    result.distortion.preHp = distortion(preHpEnabled) != 0;
    result.distortion.preHz = distortion(preHpHz);
    result.distortion.postLp = distortion(postLpEnabled) != 0;
    result.distortion.postHz = distortion(postLpHz);
    result.chorus = { enabled(chorusEnabled), raw(chorusRate), raw(chorusDepth),
                      percent(chorusWidth), percent(chorusMix) };
    result.delay = { enabled(delayEnabled), raw(delayTime), percent(delayFeedback), enabled(delayMode),
                     enabled(delayClock), static_cast<int>(raw(delayDivision)), percent(delayMix) };
    result.reverb = { enabled(reverbEnabled), percent(reverbSize), raw(reverbDecay),
                      percent(reverbDamping), percent(reverbWidth), percent(reverbMix) };
    return result;
}

void Parameters::restore(juce::ValueTree restored)
{
    if (!restored.hasType(state.state.getType()))
        return;

    // APVTS retains current values for absent children. Populate legacy omissions explicitly.
    const auto addDefault = [&](const char* parameterId)
    {
        if (restored.getChildWithProperty("id", parameterId).isValid())
            return;

        auto* parameter = state.getParameter(parameterId);
        juce::ValueTree entry("PARAM");
        entry.setProperty("id", parameterId, nullptr);
        entry.setProperty("value", parameter->convertFrom0to1(parameter->getDefaultValue()), nullptr);
        restored.appendChild(entry, nullptr);
    };
    for (const auto* parameterId : voiceIds)
        addDefault(parameterId);
    for (const auto& lfo : lfoIds)
        for (const auto* parameterId : lfo)
            addDefault(parameterId);
    for (const auto& route : routeIds)
        for (const auto* parameterId : route)
            addDefault(parameterId);

    for (const auto* parameterId : effectIds)
        addDefault(parameterId);

    for (const auto& oscillator : expandedIds)
        for (const auto* parameterId : oscillator)
            addDefault(parameterId);
    for (const auto* parameterId : expandedRouteIds)
        addDefault(parameterId);
    for (const auto& oscillator : unisonIds)
        for (const auto* parameterId : oscillator)
            addDefault(parameterId);
    for (const auto* parameterId : layerIds)
        addDefault(parameterId);
    for (const auto* parameterId : distortionIds)
        addDefault(parameterId);
    addDefault(eqEnableId);
    for (const auto& band : eqBandIds)
        for (const auto* parameterId : band)
            addDefault(parameterId);
    state.replaceState(restored);
}

Parameters::Snapshot Parameters::read() const noexcept
{
    Snapshot snapshot;
    for (size_t i = 0; i < oscillatorCount; ++i)
    {
        const auto load = [&](UnisonControl control) { return unisonValues[i][control]->load(std::memory_order_relaxed); };
        snapshot.unison[i] = {static_cast<int>(load(unisonCount)), load(unisonDetune), load(unisonSpread) * 0.01f,
                              load(unisonBlend) * 0.01f, load(unisonPhase) / 360.0f, load(unisonRandom) * 0.01f};
    }
    const auto layer = [&](LayerControl control) { return layerValues[control]->load(std::memory_order_relaxed); };
    constexpr Waveform subWaves[] {Waveform::sine, Waveform::triangle, Waveform::square};
    snapshot.auxiliary = {subWaves[static_cast<size_t>(layer(subWaveform))], static_cast<int>(layer(subOctave)),
                          layer(subLevel) * 0.01f, layer(noiseType) != 0.0f, layer(noiseLevel) * 0.01f};

    for (size_t i = 0; i < snapshot.oscillators.size(); ++i)
    {
        const auto& raw = values[i];
        const auto expanded = [&](ExpandedControl control) { return expandedValues[i][control]->load(std::memory_order_relaxed); };
        snapshot.oscillators[i] = {
            static_cast<Waveform>(static_cast<int>(raw[waveform]->load(std::memory_order_relaxed))),
            raw[octave]->load(std::memory_order_relaxed),
            raw[semitone]->load(std::memory_order_relaxed),
            raw[fine]->load(std::memory_order_relaxed),
            raw[level]->load(std::memory_order_relaxed) * 0.01f,
            static_cast<ExpandedWave>(static_cast<int>(expanded(expandedWave))),
            expanded(pulseWidth) * 0.01f, expanded(foldDrive), expanded(organBlend) * 0.01f
        };
    }

    const auto load = [this](VoiceControl control)
    {
        return voiceValues[control]->load(std::memory_order_relaxed);
    };

    snapshot.filter = { static_cast<FilterMode>(static_cast<int>(load(filterMode))),
                        load(cutoff), load(resonance), load(filterDepth) };
    snapshot.amplitude = { load(ampAttack), load(ampDecay), load(ampSustain) * 0.01f, load(ampRelease) };
    snapshot.modulation = { load(filterAttack), load(filterDecay), load(filterSustain) * 0.01f, load(filterRelease) };
    const auto raw = [](const auto& valuesForRow, auto control)
    {
        return valuesForRow[control]->load(std::memory_order_relaxed);
    };
    for (size_t i = 0; i < lfoValues.size(); ++i)
    {
        const auto& lfo = lfoValues[i];
        snapshot.matrix.lfos[i] = {
            static_cast<LfoWaveform>(static_cast<int>(raw(lfo, lfoWave))), raw(lfo, lfoRate),
            raw(lfo, lfoDepth) * 0.01f, raw(lfo, lfoPhase) / 360.0f, raw(lfo, lfoSync) != 0.0f,
            static_cast<int>(raw(lfo, lfoDivision))
        };
    }
    for (size_t i = 0; i < routeValues.size(); ++i)
    {
        const auto& route = routeValues[i];
        const auto overrideIndex = static_cast<int>(expandedDestinations[i]->load(std::memory_order_relaxed));
        auto destination = static_cast<ModDestination>(static_cast<int>(raw(route, routeDestination)));
        if (overrideIndex == 1 || overrideIndex == 2)
            destination = overrideIndex == 1 ? ModDestination::oscillatorAPulse : ModDestination::oscillatorBPulse;
        const auto pulseRoute = (overrideIndex == 1 || overrideIndex == 2) && snapshot.oscillators[static_cast<size_t>(overrideIndex - 1)].expanded != ExpandedWave::pulse;
        snapshot.matrix.routes[i] = {
            static_cast<ModSource>(static_cast<int>(raw(route, routeSource))),
            destination,
            pulseRoute ? 0.0f : raw(route, routeAmount) * 0.01f
        };
    }
    snapshot.effects = readEffects();
    snapshot.effects.eq = readEq(false);
    return snapshot;
}

juce::AudioProcessorValueTreeState::ParameterLayout Parameters::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (size_t i = 0; i < oscillatorCount; ++i)
    {
        const juce::String prefix = i == 0 ? "Oscillator A " : "Oscillator B ";
        auto parameterId = [i](Control control) { return juce::ParameterID { id(i, control), 1 }; };
        layout.add(
            std::make_unique<juce::AudioParameterChoice>(parameterId(waveform), prefix + "Waveform",
                juce::StringArray { "Sine", "Sawtooth", "Square", "Triangle" }, 0),
            std::make_unique<DiscreteParameter>(parameterId(octave), prefix + "Octave", -3, 3, 0),
            std::make_unique<DiscreteParameter>(parameterId(semitone), prefix + "Semitone", -12, 12, 0),
            std::make_unique<DiscreteParameter>(parameterId(fine), prefix + "Fine Tune", -100, 100, 0,
                juce::AudioParameterIntAttributes().withLabel("cents")),
            std::make_unique<DiscreteParameter>(parameterId(level), prefix + "Volume", 0, 100, i == 0 ? 100 : 0,
                juce::AudioParameterIntAttributes().withLabel("%")));
    }

    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id(filterMode), 2 },
        "Filter Mode", juce::StringArray { "Bypass", "Low-pass", "High-pass", "Band-pass" }, 0));

    const auto addFloat = [&layout](VoiceControl control, const char* name, juce::NormalisableRange<float> range,
                                    float initialValue, const char* unit)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id(control), 2 }, name,
            range, initialValue, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };

    const juce::NormalisableRange<float> cutoffRange { 20.0f, 20000.0f,
        [](float low, float high, float position) { return low * std::pow(high / low, position); },
        [](float low, float high, float hz) { return std::log(hz / low) / std::log(high / low); },
        [](float low, float high, float hz) { return juce::jlimit(low, high, std::round(hz * 10.0f) * 0.1f); }
    };
    addFloat(cutoff, "Filter Cutoff", cutoffRange, 1000.0f, "Hz");
    addFloat(resonance, "Filter Resonance", { 0.5f, 8.0f, 0.001f }, 0.707f, "Q");
    addFloat(filterDepth, "Filter Envelope Depth", { -8.0f, 8.0f, 0.01f }, 0.0f, "oct");

    juce::NormalisableRange<float> timeRange { 2.0f, maximumReleaseMs, 0.1f };
    timeRange.setSkewForCentre(100.0f);
    addFloat(ampAttack, "Amp Attack", timeRange, 5.0f, "ms");
    addFloat(ampDecay, "Amp Decay", timeRange, 100.0f, "ms");
    addFloat(ampSustain, "Amp Sustain", { 0.0f, 100.0f, 0.1f }, 100.0f, "%");
    addFloat(ampRelease, "Amp Release", timeRange, 30.0f, "ms");
    addFloat(filterAttack, "Filter Env Attack", timeRange, 5.0f, "ms");
    addFloat(filterDecay, "Filter Env Decay", timeRange, 100.0f, "ms");
    addFloat(filterSustain, "Filter Env Sustain", { 0.0f, 100.0f, 0.1f }, 0.0f, "%");
    addFloat(filterRelease, "Filter Env Release", timeRange, 30.0f, "ms");
    juce::NormalisableRange<float> rateRange { 0.01f, 30.0f, 0.01f };
    rateRange.setSkewForCentre(2.0f);
    for (size_t i = 0; i < ModulationSettings::lfoCount; ++i)
    {
        const auto prefix = "LFO " + juce::String(i + 1) + " ";
        const auto parameterId = [i](LfoControl control) { return juce::ParameterID { id(i, control), 3 }; };
        layout.add(
            std::make_unique<juce::AudioParameterChoice>(parameterId(lfoWave), prefix + "Waveform",
                juce::StringArray { "Sine", "Triangle", "Sawtooth", "Square" }, 0),
            std::make_unique<juce::AudioParameterFloat>(parameterId(lfoRate), prefix + "Rate", rateRange, 1.0f,
                juce::AudioParameterFloatAttributes().withLabel("Hz")),
            std::make_unique<juce::AudioParameterFloat>(parameterId(lfoDepth), prefix + "Global Depth",
                juce::NormalisableRange<float> { 0.0f, 100.0f, 0.1f }, 100.0f,
                juce::AudioParameterFloatAttributes().withLabel("%")),
            std::make_unique<juce::AudioParameterFloat>(parameterId(lfoPhase), prefix + "Phase",
                juce::NormalisableRange<float> { 0.0f, 360.0f, 0.1f }, 0.0f,
                juce::AudioParameterFloatAttributes().withLabel("deg")),
            std::make_unique<juce::AudioParameterChoice>(parameterId(lfoSync), prefix + "Clock",
                juce::StringArray { "Free (Hz)", "Host Sync" }, 0),
            std::make_unique<juce::AudioParameterChoice>(parameterId(lfoDivision), prefix + "Beat Division",
                juce::StringArray { "1/1", "1/1 dotted", "1/1 triplet", "1/2", "1/2 dotted", "1/2 triplet",
                    "1/4", "1/4 dotted", "1/4 triplet", "1/8", "1/8 dotted", "1/8 triplet",
                    "1/16", "1/16 dotted", "1/16 triplet" }, 6));
    }

    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
    {
        const auto prefix = "Route " + juce::String(i + 1) + " ";
        const auto parameterId = [i](RouteControl control) { return juce::ParameterID { id(i, control), 3 }; };
        layout.add(
            std::make_unique<juce::AudioParameterChoice>(parameterId(routeSource), prefix + "Source",
                juce::StringArray { "Off", "LFO 1", "LFO 2", "Amplitude Envelope", "Filter Envelope" }, 0),
            std::make_unique<juce::AudioParameterChoice>(parameterId(routeDestination), prefix + "Destination",
                juce::StringArray { "Off", "Filter Cutoff", "Oscillator A Pitch", "Oscillator B Pitch", "Amplitude Level" }, 0),
            std::make_unique<juce::AudioParameterFloat>(parameterId(routeAmount), prefix + "Amount",
                juce::NormalisableRange<float> { -100.0f, 100.0f, 0.1f }, 0.0f,
                juce::AudioParameterFloatAttributes().withLabel("%")));
    }
    const auto effectSwitch = [&layout](EffectControl control, const char* name)
    {
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id(control), 4 }, name, false));
    };
    const auto effectValue = [&layout](EffectControl control, const char* name, juce::NormalisableRange<float> range,
                                      float initialValue, const char* unit)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id(control), 4 }, name, range,
            initialValue, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    const auto effectChoice = [&layout](EffectControl control, const char* name, juce::StringArray choices, int initialValue)
    {
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id(control), 4 }, name,
            std::move(choices), initialValue));
    };

    const juce::NormalisableRange<float> percentage { 0.0f, 100.0f, 0.1f };
    effectSwitch(distortionEnabled, "Distortion Enable");
    effectValue(distortionDrive, "Distortion Drive", { 0.0f, 36.0f, 0.1f }, 6.0f, "dB");
    effectValue(distortionTone, "Distortion Tone", percentage, 65.0f, "%");
    effectValue(distortionMix, "Distortion Mix", percentage, 35.0f, "%");
    effectValue(distortionOutput, "Distortion Output", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB");

    effectSwitch(chorusEnabled, "Chorus Enable");
    juce::NormalisableRange<float> chorusRateRange { 0.05f, 5.0f, 0.01f };
    chorusRateRange.setSkewForCentre(0.75f);
    effectValue(chorusRate, "Chorus Rate", chorusRateRange, 0.35f, "Hz");
    effectValue(chorusDepth, "Chorus Depth", { 0.0f, 8.0f, 0.1f }, 3.0f, "ms");
    effectValue(chorusWidth, "Chorus Width", percentage, 70.0f, "%");
    effectValue(chorusMix, "Chorus Mix", percentage, 30.0f, "%");

    effectSwitch(delayEnabled, "Delay Enable");
    juce::NormalisableRange<float> delayTimeRange { 1.0f, 2000.0f, 0.1f };
    delayTimeRange.setSkewForCentre(350.0f);
    effectValue(delayTime, "Delay Time", delayTimeRange, 350.0f, "ms");
    effectValue(delayFeedback, "Delay Feedback", { 0.0f, 85.0f, 0.1f }, 35.0f, "%");
    effectChoice(delayMode, "Delay Mode", { "Stereo", "Ping-pong" }, 0);
    effectChoice(delayClock, "Delay Clock", { "Free (ms)", "Host Sync" }, 0);
    effectChoice(delayDivision, "Delay Beat Division",
        { "1/1", "1/1 dotted", "1/1 triplet", "1/2", "1/2 dotted", "1/2 triplet",
          "1/4", "1/4 dotted", "1/4 triplet", "1/8", "1/8 dotted", "1/8 triplet",
          "1/16", "1/16 dotted", "1/16 triplet" }, 6);
    effectValue(delayMix, "Delay Mix", percentage, 30.0f, "%");

    effectSwitch(reverbEnabled, "Reverb Enable");
    effectValue(reverbSize, "Reverb Room Size", percentage, 50.0f, "%");
    juce::NormalisableRange<float> reverbDecayRange { 0.15f, 12.0f, 0.01f };
    reverbDecayRange.setSkewForCentre(2.5f);
    effectValue(reverbDecay, "Reverb Decay", reverbDecayRange, 2.5f, "s");
    effectValue(reverbDamping, "Reverb Damping", percentage, 50.0f, "%");
    effectValue(reverbWidth, "Reverb Width", percentage, 80.0f, "%");
    effectValue(reverbMix, "Reverb Mix", percentage, 25.0f, "%");
    for (size_t i = 0; i < oscillatorCount; ++i)
    {
        const juce::String prefix = i == 0 ? "Oscillator A " : "Oscillator B ";
        const auto added = [i](ExpandedControl control) { return juce::ParameterID {id(i, control), 5}; };
        layout.add(
            std::make_unique<juce::AudioParameterChoice>(added(expandedWave), prefix + "Expanded Waveform",
                juce::StringArray {"Legacy", "Pulse", "Folded Sine", "Additive Organ"}, 0),
            std::make_unique<juce::AudioParameterFloat>(added(pulseWidth), prefix + "Pulse Width",
                juce::NormalisableRange<float> {5, 95, 0.01f}, 50.0f, juce::AudioParameterFloatAttributes().withLabel("%")),
            std::make_unique<juce::AudioParameterFloat>(added(foldDrive), prefix + "Fold Drive",
                juce::NormalisableRange<float> {1, 4, 0.001f}, 1.0f, juce::AudioParameterFloatAttributes().withLabel("x")),
            std::make_unique<juce::AudioParameterFloat>(added(organBlend), prefix + "Organ Blend",
                juce::NormalisableRange<float> {0, 100, 0.01f}, 0.0f, juce::AudioParameterFloatAttributes().withLabel("%")));
    }
    for (size_t i = 0; i < ModulationSettings::routeCount; ++i)
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID {expandedRouteId(i), 5},
            "Route " + juce::String(i + 1) + " Expanded Destination",
            juce::StringArray {"Legacy", "Oscillator A Pulse Width", "Oscillator B Pulse Width"}, 0));

    const auto layerValue = [&](const juce::ParameterID& parameterId, const juce::String& name, float max,
                                float value, const juce::String& unit)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(parameterId, name,
            juce::NormalisableRange<float> {0, max, 0.01f}, value, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    for (size_t i = 0; i < oscillatorCount; ++i)
    {
        const juce::String prefix = i == 0 ? "Oscillator A " : "Oscillator B ";
        const auto parameterId = [i](UnisonControl control) { return juce::ParameterID {id(i, control), 6}; };
        layout.add(std::make_unique<DiscreteParameter>(parameterId(unisonCount), prefix + "Unison Layers",
                                                       1, UnisonBank::maximumLayers, 1));
        layerValue(parameterId(unisonDetune), prefix + "Unison Detune", 50, 12, "cents");
        layerValue(parameterId(unisonSpread), prefix + "Unison Spread", 100, 70, "%");
        layerValue(parameterId(unisonBlend), prefix + "Unison Blend", 100, 100, "%");
        layerValue(parameterId(unisonPhase), prefix + "Unison Starting Phase", 360, 0, "deg");
        layerValue(parameterId(unisonRandom), prefix + "Unison Phase Randomisation", 100, 0, "%");
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID {id(subWaveform), 6}, "Sub Waveform",
               juce::StringArray {"Sine", "Triangle", "Square"}, 0),
               std::make_unique<DiscreteParameter>(juce::ParameterID {id(subOctave), 6}, "Sub Octave", -2, 0, -1));
    layerValue({id(subLevel), 6}, "Sub Level", 100, 0, "%");
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID {id(noiseType), 6}, "Noise Type",
               juce::StringArray {"White", "Pink"}, 0));
    layerValue({id(noiseLevel), 6}, "Noise Level", 100, 0, "%");

    const auto distortionID = [](DistortionControl c) { return juce::ParameterID {id(c), 7}; };
    layout.add(std::make_unique<juce::AudioParameterChoice>(distortionID(algorithm), "Distortion Algorithm",
               juce::StringArray {"Soft Clip", "Bitcrush"}, 0),
               std::make_unique<DiscreteParameter>(distortionID(crushBits), "Crush Bit Depth", 2, 16, 8),
               std::make_unique<juce::AudioParameterChoice>(distortionID(preHpEnabled), "Distortion Pre High-pass Enable", juce::StringArray {"Off", "On"}, 0),
               std::make_unique<juce::AudioParameterChoice>(distortionID(postLpEnabled), "Distortion Post Low-pass Enable", juce::StringArray {"Off", "On"}, 0));
    const auto cutoff = [&](DistortionControl c, const char* label, float low, float high, float initial)
    {
        juce::NormalisableRange<float> range {low, high, 0.1f};
        range.setSkewForCentre(std::sqrt(low * high));
        layout.add(std::make_unique<juce::AudioParameterFloat>(distortionID(c), label, range, initial,
                   juce::AudioParameterFloatAttributes().withLabel("Hz")));
    };
    cutoff(crushRate, "Crush Rate", 500, 48000, 12000);
    cutoff(preHpHz, "Distortion Pre High-pass Cutoff", 20, 2000, 80);
    cutoff(postLpHz, "Distortion Post Low-pass Cutoff", 500, 20000, 12000);

    const auto logarithmic = [](float minimum, float maximum)
    {
        return juce::NormalisableRange<float>(minimum, maximum,
            [](float low, float high, float position) { return low * std::pow(high / low, position); },
            [](float low, float high, float value) { return std::log(value / low) / std::log(high / low); });
    };
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {eqEnableId, 8}, "EQ Enable", false));
    for (size_t i = 0; i < oscira::eqBandCount; ++i)
    {
        const auto idFor = [i](EqControl c) { return juce::ParameterID {eqId(i, c), 8}; };
        const auto prefix = "EQ Band " + juce::String(i + 1) + " ";
        const auto& initial = oscira::eqDefaults[i];
        layout.add(std::make_unique<juce::AudioParameterBool>(idFor(eqBandEnabled), prefix + "Enable", initial.enabled),
                   std::make_unique<juce::AudioParameterChoice>(idFor(eqType), prefix + "Type",
                       juce::StringArray {"Bell", "Low Shelf", "High Shelf", "High Pass", "Low Pass", "Notch"}, static_cast<int>(initial.type)),
                   std::make_unique<juce::AudioParameterFloat>(idFor(eqFrequency), prefix + "Frequency",
                       logarithmic(20, 20000), initial.frequency, juce::AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction([](float v, int) { return juce::String(v, 1); })),
                   std::make_unique<juce::AudioParameterFloat>(idFor(eqGain), prefix + "Gain",
                       juce::NormalisableRange<float> {-18, 18}, initial.gain, juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) { return juce::String(v, 1); })),
                   std::make_unique<juce::AudioParameterFloat>(idFor(eqQ), prefix + "Q",
                       logarithmic(.30f, 12), initial.q, juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); })));
    }
    return layout;
}
