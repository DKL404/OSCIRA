#include "LayerStateFixture.h"
#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numeric>
#include <stdexcept>
#define NOMINMAX
#include <Windows.h>

namespace
{
void require(bool passed, const char* message)
{
    if (!passed) throw std::runtime_error(message);
}

juce::RangedAudioParameter& parameter(StratumProcessor& synth, const char* id)
{
    auto* result = synth.parameters.state.getParameter(id);
    require(result != nullptr, "Missing layer parameter");
    return *result;
}

void set(StratumProcessor& synth, const char* id, float value)
{
    auto& p = parameter(synth, id);
    p.setValueNotifyingHost(p.convertTo0to1(value));
}

juce::TextButton* button(juce::Component& parent, const juce::String& name)
{
    if (auto* candidate = dynamic_cast<juce::TextButton*>(&parent); candidate && candidate->getButtonText() == name)
        return candidate;
    for (auto* child : parent.getChildren())
        if (auto* result = button(*child, name)) return result;
    return nullptr;
}

juce::Component* find(juce::Component& parent, const juce::String& name)
{
    if (parent.getName() == name) return &parent;
    for (auto* child : parent.getChildren())
        if (auto* result = find(*child, name)) return result;
    return nullptr;
}

void openSubview(juce::AudioProcessorEditor& editor, const char* name)
{
    auto* tab = button(editor, name);
    require(tab != nullptr, "Synthesis subview missing");
    tab->onClick();
}

void testBank()
{
    ExpandedWaveRenderer::prepare();
    for (double rate : {44100., 48000., 96000., 192000.})
        for (int count : {2, 3, 4})
            for (int waveform = 0; waveform < 7; ++waveform)
            {
                OscillatorSettings osc;
                osc.level = 1;
                osc.width = 0.22f;
                osc.fold = 3.88f;
                osc.organ = 0.9f;
                if (waveform < 4) osc.waveform = static_cast<Waveform>(waveform);
                else osc.expanded = static_cast<ExpandedWave>(waveform - 3);
                UnisonSettings settings;
                settings.count = count;
                settings.detune = 38;
                settings.phase = 0.10f;
                settings.spread = 0.87f;
                settings.blend = 0.68f;
                constexpr double frequency = 991;
                UnisonBank bank;
                bank.start(rate, frequency, osc, settings, 17);
                Oscillator primary;
                primary.start(rate, frequency, osc, settings.phase);
                std::array<Oscillator, 4> reference;
                for (int i = 0; i < count; ++i)
                    reference[static_cast<size_t>(i)].start(rate, frequency, osc,
                        settings.phase + (2 * i == count - 1 ? 0.0 : static_cast<double>(i) / count));
                double error = 0, energy = 0;
                for (int sample = 0; sample < 700; ++sample)
                {
                    const auto pwm = static_cast<float>(0.12 * std::sin(juce::MathConstants<double>::twoPi * 120 * sample / rate));
                    const float anchor = primary.nextSample(1, pwm);
                    const auto value = bank.next(anchor, 1, pwm);
                    std::array<double, 2> expected {anchor * (1 - settings.blend), anchor * (1 - settings.blend)};
                    for (int i = 0; i < count; ++i)
                    {
                        const auto position = 2. * i / (count - 1) - 1;
                        const auto ratio = std::pow(2.0, position * settings.detune / 1200);
                        const auto layer = reference[static_cast<size_t>(i)].nextSample(ratio, pwm) * settings.blend / count;
                        expected[0] += layer * std::sqrt(1 - position * settings.spread);
                        expected[1] += layer * std::sqrt(1 + position * settings.spread);
                    }
                    for (size_t channel = 0; channel < value.size(); ++channel)
                    {
                        error += std::pow(value[channel] - expected[channel], 2);
                        energy += std::pow(expected[channel], 2);
                    }
                }
                require(10 * std::log10(error / energy) < -63, "Unison sum diverged from independently mixed reference");
                for (int sample = 0; sample < 4200; ++sample)
                {
                    if (sample % 29 == 0)
                    {
                        settings.count = 1 + (sample / 29) % 4;
                        settings.spread = static_cast<float>((sample / 29) % 11) * 0.1f;
                        osc.expanded = static_cast<ExpandedWave>((sample / 29) % 4);
                        bank.update(osc, true, settings);
                        primary.update(osc);
                    }
                    const auto output = bank.next(primary.nextSample(), 1, 0);
                    require(std::isfinite(output[0]) && std::isfinite(output[1])
                         && std::abs(output[0]) < 3 && std::abs(output[1]) < 3, "Unison transition exceeded finite bounds");
                }
            }

    VoiceFilter stereo, scalar;
    const FilterSettings filter {FilterMode::lowPass, 180, 7, 0};
    stereo.start(48000, filter);
    scalar.start(48000, filter);
    for (int i = 0; i < 600; ++i)
    {
        stereo.process(0.13f, 0);
        scalar.process(0.13f, 0);
    }
    stereo.seedStereo();
    require(stereo.stereoSettled(), "Stereo filter did not inherit the centred state");
    for (int i = 0; i < 16000; ++i)
    {
        if (i == 100)
        {
            auto mode = filter;
            mode.mode = FilterMode::bandPass;
            stereo.update(mode);
            scalar.update(mode);
        }
        const auto side = (i == 0 ? 1.0f : 0.0f);
        const auto result = stereo.processStereo(side, -side, 0, 0);
        const auto centre = scalar.process(0, 0);
        require(std::abs(0.5f * (result[0] + result[1]) - centre) < 2e-5f, "Stereo fold-down diverged from one filter");
        if (i == 20) require(!stereo.stereoSettled(), "Filter retired a measurable stereo tail");
    }
    require(stereo.stereoSettled(), "Stereo filter tail did not reach retirement threshold");
    std::cout << "PASS: seven unison renderers at four rates and all expanded counts, independent pan/pitch mix, transitions and stereo filter tail\n";
}

void testLayerRetirementReference()
{
    constexpr double rate = 48000, note = 330;
    constexpr int transition = 720;
    OscillatorSettings osc;
    osc.level = 1;
    UnisonSettings settings;
    settings.count = 4;
    settings.detune = 31;
    settings.spread = 0.78f;
    UnisonBank bank;
    bank.start(rate, note, osc, settings, 81);
    std::array<Oscillator, 4> reference;
    for (size_t i = 0; i < reference.size(); ++i)
        reference[i].start(rate, note, osc, i / 4.0);
    float peak = 0;
    for (int sample = -412; sample < 2 * transition; ++sample)
    {
        if (sample == 0)
        {
            settings.count = 2;
            bank.update(osc, false, settings);
        }
        const auto progress = std::clamp((sample + 1) / static_cast<double>(transition), 0.0, 1.0);
        std::array<double, 2> expected {};
        for (size_t i = 0; i < reference.size(); ++i)
        {
            const auto position = 2.0 * i / 3 - 1.0;
            const auto weight = 0.25 * (1 + (i == 0 || i == 3 ? progress : -progress));
            const auto sampleValue = reference[i].nextSample(std::exp2(position * settings.detune / 1200)) * weight;
            expected[0] += std::sqrt(1 - position * settings.spread) * sampleValue;
            expected[1] += std::sqrt(1 + position * settings.spread) * sampleValue;
        }
        const auto actual = bank.next(0.0f, 1.0, 0.0f);
        for (size_t channel = 0; channel < actual.size(); ++channel)
            peak = std::max(peak, static_cast<float>(std::abs(actual[channel] - expected[channel])));
    }
    require(peak < 0.001f, "Four-to-two retirement, weighting or phase exceeded -60 dBFS peak residual");
    std::cout << "Layer retirement peak residual: " << 20 * std::log10(peak) << " dBFS (4 to 2, 15 ms)\n";
}

void testAuxiliary()
{
    for (double rate : {44100., 48000., 96000., 192000.})
    {
        VoiceAuxiliary white, pink, independent;
        for (auto* generator : { &white, &pink, &independent }) generator->prepare(rate);
        AuxiliarySettings settings;
        settings.noiseLevel = 1;
        white.start(220, settings, 114);
        independent.start(220, settings, 448);
        settings.pinkNoise = true;
        pink.start(220, settings, 847);
        for (int i = 0; i < 512; ++i)
            require(white.next() != independent.next(), "Voice noise streams are not independent");
        const auto order = rate < 65000 ? 14 : rate < 130000 ? 15 : 16;
        const juce::dsp::FFT fft(order);
        const int length = 1 << order;
        const auto windows = static_cast<int>(std::ceil(120 * rate / length));
        std::array<std::vector<float>, 2> frames {std::vector<float>(2 * length), std::vector<float>(2 * length)};
        std::array<std::vector<double>, 2> power {std::vector<double>(length / 2), std::vector<double>(length / 2)};
        std::array<double, 2> sum {}, squares {};
        std::vector<float> window(static_cast<size_t>(length));
        for (int i = 0; i < length; ++i)
            window[static_cast<size_t>(i)] = static_cast<float>(0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * i / length));
        for (int block = 0; block < windows; ++block)
        {
            for (int i = 0; i < length; ++i)
            {
                const std::array<float, 2> samples {white.next(), pink.next()};
                for (size_t colour = 0; colour < samples.size(); ++colour)
                {
                    require(std::abs(samples[colour]) <= 1, "Noise exceeded its output bound");
                    sum[colour] += samples[colour];
                    squares[colour] += samples[colour] * samples[colour];
                    frames[colour][static_cast<size_t>(i)] = samples[colour] * window[static_cast<size_t>(i)];
                }
            }
            for (size_t colour = 0; colour < frames.size(); ++colour)
            {
                fft.performFrequencyOnlyForwardTransform(frames[colour].data(), true);
                for (int bin = 1; bin < length / 2; ++bin)
                {
                    const auto sample = frames[colour][static_cast<size_t>(bin)];
                    power[colour][static_cast<size_t>(bin)] += static_cast<double>(sample) * sample;
                }
            }
        }
        std::array<std::vector<double>, 2> density;
        for (int centre = 40; centre <= 12000; centre *= 2)
        {
            const auto low = static_cast<size_t>(std::ceil(centre * length / (rate * std::sqrt(2.0))));
            const auto high = static_cast<size_t>(std::floor(centre * length * std::sqrt(2.0) / rate));
            for (size_t colour = 0; colour < power.size(); ++colour)
                density[colour].push_back(10 * std::log10(std::accumulate(power[colour].begin() + low,
                    power[colour].begin() + high, 0.0) / (high - low)));
        }
        auto pinkMin = 0.0, pinkMax = -10.0;
        const auto flat = std::accumulate(density[0].begin(), density[0].end(), 0.0) / density[0].size();
        double whiteError = 0;
        for (size_t i = 0; i < density[1].size(); ++i)
        {
            whiteError = std::max(whiteError, std::abs(density[0][i] - flat));
            if (i > 0)
            {
                const auto slope = density[1][i] - density[1][i - 1];
                pinkMin = std::min(pinkMin, slope);
                pinkMax = std::max(pinkMax, slope);
            }
        }
        const auto dc = std::max(std::abs(sum[0]), std::abs(sum[1])) / (windows * length);
        const auto rmsDifference = 10.0 * std::log10(squares[1] / squares[0]);
        std::cout << "Noise " << rate << " Hz: white max +/- " << whiteError << " dB, pink " << pinkMin << " to "
                  << pinkMax << " dB/oct, DC " << dc << ", RMS delta " << rmsDifference << " dB\n";
        require(whiteError < 1 && pinkMin > -3.51 && pinkMax < -2.51 && dc < 0.001 && std::abs(rmsDifference) < 1,
                "Noise calibration exceeded white, pink, DC or RMS tolerance");
        for (auto wave : {Waveform::sine, Waveform::triangle, Waveform::square})
        {
            settings = {};
            settings.subLevel = 1;
            settings.subWave = wave;
            constexpr int periods = 40;
            const auto lengthSub = juce::roundToInt(rate / 250);
            const auto reference = rate / lengthSub;
            white.start(2 * reference, settings, 1);
            std::array<std::complex<double>, 3> harmonics {};
            float start = 0;
            for (int sample = 0; sample < periods * lengthSub; ++sample)
            {
                const auto value = white.next();
                if (sample == 0) start = value;
                for (size_t i = 0; i < harmonics.size(); ++i)
                    harmonics[i] += static_cast<double>(value) * std::polar(1.0, -juce::MathConstants<double>::twoPi
                        * static_cast<double>((sample % lengthSub) * (2 * i + 1)) / lengthSub);
            }
            white.start(2 * reference, settings, 76);
            require(start == white.next(), "Sub onset phase changed across triggers");
            const auto fundamental = 2 * std::abs(harmonics[0]) / (periods * lengthSub);
            const auto expected = wave == Waveform::sine ? 1.0 : wave == Waveform::triangle
                ? 8 / std::pow(juce::MathConstants<double>::pi, 2) : 4 / juce::MathConstants<double>::pi;
            require(std::abs(20 * std::log10(fundamental / expected)) < 1, "Sub pitch coherence or fundamental gain failed");
            if (wave != Waveform::sine)
            {
                for (size_t i = 1; i < harmonics.size(); ++i)
                {
                    const auto partial = static_cast<double>(2 * i + 1);
                    const auto ratio = std::abs(harmonics[i] / harmonics[0]);
                    const auto inverse = wave == Waveform::triangle ? partial * partial : partial;
                    require(std::abs(20 * std::log10(ratio * inverse)) < 1, "Sub overtone exceeded reference tolerance");
                }
            }
        }
    }
}

void testExpandedMonoAndMonitoring()
{
    StratumProcessor stereo, mono, watched;
    auto layout = mono.getBusesLayout();
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
    require(mono.setBusesLayout(layout), "Mono VST3 output layout was rejected");
    for (auto* synth : {&stereo, &mono, &watched})
    {
        set(*synth, "oscA.unisonCount", 4);
        set(*synth, "oscA.unisonSpread", 91);
        set(*synth, "oscA.unisonBlend", 76);
        set(*synth, "oscA.expandedWave", 1);
        set(*synth, "oscA.pulseWidth", 29);
        set(*synth, "sub.level", 28);
        set(*synth, "filter.mode", 1);
        set(*synth, "filter.cutoff", 620);
        set(*synth, "filter.resonance", 5);
        synth->prepareToPlay(48000, 97);
    }
    juce::AudioBuffer<float> dryStereo(2, 97), dryMono(1, 97), monitored(2, 97);
    juce::MidiBuffer events;
    double stereoDifference = 0;
    for (int block = 0; block < 120; ++block)
    {
        if (block == 50)
            for (auto* synth : {&stereo, &mono, &watched})
                for (const auto* effect : {"fx.distortion.enabled", "fx.chorus.enabled", "fx.delay.enabled", "fx.reverb.enabled"})
                    set(*synth, effect, 1);
        watched.analysisCapture().select(static_cast<oscira::MonitorSource>(1 + block % 5));
        for (auto setting : std::array<std::pair<StratumProcessor*, juce::AudioBuffer<float>*>, 3>{
                  {{&stereo, &dryStereo}, {&mono, &dryMono}, {&watched, &monitored}}})
        {
            if (block == 0) events.addEvent(juce::MidiMessage::noteOn(1, 57, 0.84f), 0);
            if (block == 70) events.addEvent(juce::MidiMessage::noteOff(1, 57), 0);
            setting.first->processBlock(*setting.second, events);
        }
        std::array<oscira::AnalysisCapture::Frame, 97> frames {};
        watched.analysisCapture().read(frames.data(), frames.size());
        for (int i = 0; i < 97; ++i)
        {
            const float left = dryStereo.getSample(0, i), right = dryStereo.getSample(1, i);
            const auto centre = dryMono.getSample(0, i);
            require(std::isfinite(centre) && std::isfinite(left) && std::isfinite(right), "Widened voice or effects produced nonfinite audio");
            if (block < 50)
                require(std::abs(centre - 0.5f * (left + right)) < 2e-5f, "Mono host fold disagreed with the stereo filter");
            if (block >= 50) stereoDifference += std::abs(left - right);
            require(left == monitored.getSample(0, i) && right == monitored.getSample(1, i),
                    "Switching Live sources changed widened audio");
        }
    }
    require(stereoDifference > 0.1, "The wet stereo voice mix lost its L/R difference");
    std::cout << "PASS: expanded mono fold-down, widened input through all effects and audio parity across five Live taps\n";
}

void testLayerStateAndMonitoring()
{
    StratumProcessor synth;
    for (const auto* id : {"oscA.unisonCount", "oscB.unisonCount"})
    {
        auto& p = parameter(synth, id);
        for (int count = 1; count <= 4; ++count)
        {
            const auto normal = static_cast<float>(count - 1) / 3;
            require(std::abs(p.convertTo0to1(static_cast<float>(count)) - normal) < 1e-7f
                 && p.convertFrom0to1(normal) == count, "Unison count automation lattice changed");
        }
    }
    auto legacy = synth.parameters.state.copyState();
    removeParametersAddedSinceV070(legacy);
    set(synth, "oscA.unisonCount", 4);
    set(synth, "oscB.unisonCount", 3);
    set(synth, "sub.level", 42);
    set(synth, "noise.level", 25);
    require(synth.patch.assign(0, "oscA.unisonSpread", 0, 1)
         && synth.patch.assign(0, "sub.level", 0.2f, 0.6f)
         && !synth.patch.assign(0, "oscA.unisonCount", 0, 1), "Layer macro eligibility changed");
    synth.patch.macroGesture(0, true);
    synth.patch.applyMacro(0, 0.55f, true);
    set(synth, "oscA.unisonSpread", 62);  // Host writes the same control during a macro gesture.
    synth.patch.macroGesture(0, false);
    juce::MemoryBlock patch;
    synth.getStateInformation(patch);
    synth.parameters.restore(legacy);
    auto view = synth.parameters.read();
    require(view.unison[0].count == 1 && view.unison[1].count == 1 && view.auxiliary.noiseLevel == 0
            && view.auxiliary.subLevel == 0, "V0.7.0 migration retained edited generator state");
    synth.setStateInformation(patch.getData(), static_cast<int>(patch.getSize()));
    view = synth.parameters.read();
    require(view.unison[0].count == 4 && view.unison[1].count == 3 && view.auxiliary.subLevel > 0.41f
            && view.auxiliary.noiseLevel == 0.25f, "Layer parameters did not restore");

    require(std::abs(view.unison[0].spread - 0.62f) < 1e-6f && synth.patch.get().macros[0].targets.size() == 2
         && synth.patch.get().macros[0].value == 0.55f, "Macro and host values did not recall together");

    synth.prepareToPlay(48000, 64);
    synth.analysisCapture().select(oscira::MonitorSource::oscillatorA);
    juce::AudioBuffer<float> audio(2, 64);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 57, 0.8f), 0);
    std::array<oscira::AnalysisCapture::Frame, 64> frames {};
    synth.processBlock(audio, midi);
    auto& capture = synth.analysisCapture();
    require(capture.read(frames.data(), frames.size()) == 64 && frames[0].channels == 2, "Expanded oscillator tap did not publish stereo");
    const auto stream = frames[0].stream;
    double width = 0;
    for (const auto& frame : frames) width += std::abs(frame.left - frame.right);
    require(width > 0.01, "Stereo oscillator tap collapsed to mono");
    set(synth, "oscA.unisonCount", 1);
    for (int i = 0; i < 20; ++i)
    {
        synth.processBlock(audio, midi);
        capture.read(frames.data(), frames.size());
    }
    require(frames[0].channels == 1 && frames[0].stream != stream, "Oscillator tap did not retire to a distinct mono stream");
    synth.releaseResources();

    std::unique_ptr<juce::AudioProcessorEditor> editor(synth.createEditor());
    openSubview(*editor, "Layers");
    for (auto scale : {75, 85, 100, 110, 125, 140})
    {
        editor->setSize(1120 * scale / 100, 740 * scale / 100);
        for (size_t i = 0; i < 17; ++i)
        {
            const auto* id = i < 12 ? Parameters::id(i / 6, static_cast<Parameters::UnisonControl>(i % 6))
                                   : Parameters::id(static_cast<Parameters::LayerControl>(i - 12));
            auto* control = find(*editor, id);
            require(control != nullptr && control->isVisible() && !control->getBounds().isEmpty(), "Layer control missing at target scale");
        }
    }
    auto* count = dynamic_cast<juce::Slider*>(find(*editor, "oscA.unisonCount"));
    auto* blend = find(*editor, "oscA.unisonBlend");
    require(count && blend && !blend->isEnabled(), "Single oscillator exposes inactive unison controls");
    count->setValue(4, juce::sendNotificationSync);
    require(blend->isEnabled() && synth.parameters.read().unison[0].count == 4, "Unison count attachment did not update the model");
    openSubview(*editor, "Voice");
    require(!count->isShowing(), "Synthesis Voice subview still exposes Layers hit areas");
    std::cout << "PASS: 1-4 normalised mapping, edited-instance migration, state restore, mono/stereo tap generations and 17 controls at six scales\n";
}
}

void testVoiceLayers()
{
    testBank();
    testLayerRetirementReference();
    testAuxiliary();
    testExpandedMonoAndMonitoring();
    testLayerStateAndMonitoring();
}

int testLayerHeapStress()
{
    for (int iteration = 0; iteration < 10; ++iteration)
    {
        std::array<std::unique_ptr<StratumProcessor>, 3> processors;
        for (auto& item : processors) item = std::make_unique<StratumProcessor>();
        for (double rate : {44100., 192000., 48000.})
            for (auto& item : processors)
            {
                auto& synth = *item;
                set(synth, "oscA.unisonCount", 4);
                set(synth, "oscB.unisonCount", 3);
                set(synth, "sub.level", 45);
                set(synth, "noise.level", 60);
                juce::MemoryBlock patch;
                synth.getStateInformation(patch);
                synth.prepareToPlay(rate, 97);
                std::unique_ptr<juce::AudioProcessorEditor> editor(synth.createEditor());
                openSubview(*editor, "Layers");
                juce::AudioBuffer<float> audio(2, 97);
                juce::MidiBuffer midi;
                midi.ensureSize(1024);
                for (int block = 0; block < 220; ++block)
                {
                    if (block % 3 == 0)
                    {
                        const auto value = static_cast<float>(block % 4 + 1);
                        set(synth, "oscA.unisonCount", value);
                        set(synth, "oscB.unisonCount", 5 - value);
                        set(synth, "oscA.unisonSpread", static_cast<float>(block % 101));
                        set(synth, "oscA.expandedWave", static_cast<float>(block % 4));
                        set(synth, "noise.type", value < 3 ? 0.0f : 1.0f);
                        midi.addEvent(juce::MidiMessage::noteOn(1, 35 + block % 53, 0.7f), 7);
                    }
                    if (block % 29 == 0)
                        synth.setStateInformation(patch.getData(), static_cast<int>(patch.getSize()));
                    synth.processBlock(audio, midi);
                    require(std::isfinite(audio.getMagnitude(0, audio.getNumSamples())), "Nonfinite lifecycle output");
                }
                editor.reset();
                synth.releaseResources();
                require(HeapValidate(GetProcessHeap(), 0, nullptr) != 0, "Windows process heap validation failed");
            }
    }
    std::cout << "PASS: Windows heap validation after 90 processor/editor/sample-rate lifecycles and active voice stealing, automation and patch recall\n";
    return 0;
}

int renderLayerProduction(const juce::File& folder)
{
    if (!folder.createDirectory()) return 1;
    StratumProcessor synth;
    set(synth, "oscA.unisonCount", 4);
    set(synth, "oscA.expandedWave", 1);
    set(synth, "sub.level", 22);
    set(synth, "noise.type", 1);
    set(synth, "noise.level", 8);
    std::unique_ptr<juce::AudioProcessorEditor> editor(synth.createEditor());
    for (auto scale : {75, 100, 140})
    {
        editor->setSize(1120 * scale / 100, 740 * scale / 100);
        for (auto* page : {"Voice", "Layers"})
        {
            openSubview(*editor, page);
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            const auto file = folder.getChildFile(juce::String(page) + "-" + juce::String(scale) + ".png");
            juce::MemoryOutputStream output;
            if (!juce::PNGImageFormat().writeImageToStream(image, output)
                || !file.replaceWithData(output.getData(), output.getDataSize())) return 2;
        }
    }
    return 0;
}
