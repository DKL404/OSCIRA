#include "PluginProcessor.h"
#include "Effects.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#define NOMINMAX
#include <Windows.h>

namespace
{
void check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
void nativeValue(StratumProcessor& p, const char* id, float value)
{
    auto* param = p.parameters.state.getParameter(id);
    check(param != nullptr, "Missing provisional distortion parameter");
    param->setValueNotifyingHost(param->convertTo0to1(value));
}
juce::TextButton* findButton(juce::Component& parent, const juce::String& name)
{
    if (auto* button = dynamic_cast<juce::TextButton*>(&parent); button && button->getButtonText() == name) return button;
    for (auto* child : parent.getChildren())
        if (auto* button = findButton(*child, name)) return button;
    return nullptr;
}
}

void testDistortionQualification(bool precision)
{
    for (double rate : {44100., 48000., 96000., 192000.})
    {
        EffectsRack rack(precision), mono(precision);
        rack.prepare(rate); mono.prepare(rate);
        EffectsSettings settings;
        auto& d = settings.distortion;
        d.enabled = d.bitcrush = true;
        d.driveDb = 0; d.tone = 1; d.mix = 1; d.bits = 4; d.crushRate = 11731;
        const auto alpha = std::exp(-2 * juce::MathConstants<double>::pi * std::min(rate * .45, 20000.) / rate);
        double phase = 0, held[2] {}, tone[2] {}, error = 0, monoError = 0;
        int count = 0;
        constexpr int delay = 49;
        double referenceHistory[2][delay] {};
        juce::AudioBuffer<float> audio(2, 256), audioMono(1, 256);
        for (int block = 0; block < 90; ++block)
        {
            const auto length = std::array<int, 4>{32,64,97,256}[static_cast<size_t>(block % 4)];
            d.bits = 2 + block % 15;
            audio.setSize(2, length, false, false, true);
            audioMono.setSize(1, length, false, false, true);
            for (int i = 0; i < length; ++i)
            {
                audio.setSample(0, i, float(.71 * std::sin(.133 * (count + i))));
                audio.setSample(1, i, float(.47 * std::cos(.091 * (count + i))));
                audioMono.setSample(0, i, audio.getSample(0,i));
            }
            juce::AudioBuffer<float> input;
            input.makeCopyOf(audio);
            rack.process(audio, settings, 120);
            mono.process(audioMono, settings, 120);
            const auto m = (1 << (d.bits - 1)) - 1;
            const auto clock = static_cast<float>(11731.0 / rate);
            for (int i = 0; i < length; ++i)
            {
                phase += clock;
                bool edge = phase >= 1;
                if (edge) phase -= 1;
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (edge) held[ch] = std::round(input.getSample(ch,i)*m)/m;
                    tone[ch] = (1-alpha)*held[ch] + alpha*tone[ch];
                    const auto position = (count + i) % delay;
                    error = std::max(error, std::abs(audio.getSample(ch, i) - referenceHistory[ch][position]));
                    referenceHistory[ch][position] = tone[ch];
                }
                monoError = std::max(monoError, double(std::abs(audio.getSample(0,i)-audioMono.getSample(0,i))));
            }
            count += length;
        }
        check(error < 2e-6 && monoError < 1e-7, "Integrated quantiser, hold clock, tone or mono failed reference");
        d.mix = 0;
        audio.setSize(2, 256, false, false, true);
        for (int block = 0; block < 20; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i) audio.setSample(ch, i, .125f);
            rack.process(audio, settings, 120);
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i) check(audio.getSample(ch,i) == .125f, "Settled Bitcrush zero mix changed dry audio");
        std::cout << "Bitcrush integrated " << rate << " Hz: reference residual " << error << " FS, mono " << monoError << " FS\n";
    }
    for (double rate : {44100., 48000., 96000., 192000.})
        for (bool highPass : {true, false})
        for (const auto cutoff : highPass ? std::array<float,3>{20,80,2000} : std::array<float,3>{500,12000,20000})
        {
            EffectsRack rack(precision);
            rack.prepare(rate);
            EffectsSettings settings;
            auto& d = settings.distortion;
            d.enabled = d.bitcrush = true;
            d.preHp = highPass;
            d.postLp = !highPass;
            d.preHz = highPass ? cutoff : 80.0f;
            d.postHz = highPass ? 12000.0f : cutoff;
            d.driveDb = 6;
            d.mix = 1;
            d.tone = .6f;
            d.bits = 16;
            d.crushRate = 192000;
            const auto f = highPass ? d.preHz : d.postHz;
            const auto g = std::tan(juce::MathConstants<double>::pi * std::min<double>(f / rate, float(.45)));
            const auto b = g / (1 + g);
            const auto a = (g - 1) / (1 + g);
            const auto pole = std::exp(-2 * juce::MathConstants<double>::pi
                                       * 500.0 * std::pow(40.0, d.tone) / rate);
            const auto drive = juce::Decibels::decibelsToGain(d.driveDb);
            constexpr int delay = 49, blockSize = 128;
            constexpr double code = 32767;
            double delayed[2][delay] {}, tone[2] {}, previousX[2] {}, previousY[2] {}, error = 0;
            juce::AudioBuffer<float> audio(2, blockSize);
            for (int block = 0; block < 80; ++block)
            {
                float reference[2][blockSize] {};
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const auto sample = block * blockSize + i;
                        const auto position = sample % delay;
                        const auto input = float((ch == 0 ? .3 : .15)
                            * std::sin(juce::MathConstants<double>::twoPi * (ch + 1) * f * sample / rate));
                        audio.setSample(ch, i, input);
                        const auto lp = [&](double x)
                        {
                            const auto y = b * (x + previousX[ch]) - a * previousY[ch];
                            previousX[ch] = x;
                            previousY[ch] = y;
                            return y;
                        };
                        const auto filteredInput = highPass ? input - lp(input) : input;
                        const auto quantised = std::round(std::clamp(filteredInput * drive, -1.0, 1.0) * code) / code;
                        tone[ch] = (1 - pole) * quantised + pole * tone[ch];
                        const auto aligned = delayed[ch][position];
                        delayed[ch][position] = tone[ch];
                        reference[ch][i] = float(highPass ? aligned : lp(aligned));
                    }
                rack.process(audio, settings, 120);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                        error = std::max(error, double(std::abs(audio.getSample(ch, i) - reference[ch][i])));
            }
            check(error < 1e-4, "Optional filter rack output did not match independent bilinear reference");
            std::cout << (highPass ? "Pre-HP" : "Post-LP") << " integrated " << rate
                      << " Hz / " << cutoff << " Hz: direct-form reference residual " << error << " FS\n";
        }
    StratumProcessor synth(precision);
    auto legacy = synth.parameters.state.copyState();
    for (int i = legacy.getNumChildren(); --i >= 0;)
    {
        auto id = legacy.getChild(i).getProperty("id");
        for (size_t k = 0; k < Parameters::distortionControlCount; ++k)
            if (id.toString() == Parameters::id(static_cast<Parameters::DistortionControl>(k)))
            {
                legacy.removeChild(i, nullptr);
                break;
            }
    }
    nativeValue(synth, "fx.distortion.algorithm", 1);
    nativeValue(synth, "fx.distortion.preHpEnabled", 1);
    nativeValue(synth, "fx.distortion.postLpEnabled", 1);
    juce::MemoryBlock patch; synth.getStateInformation(patch);
    check(synth.patch.assign(0,"fx.distortion.crushRate",0,1), "Crush Rate macro unavailable");
    synth.parameters.restore(legacy);
    auto settings = synth.parameters.readEffects().distortion;
    check(!settings.bitcrush && !settings.preHp && !settings.postLp, "Legacy patch did not reset advanced distortion");
    synth.setStateInformation(patch.getData(),int(patch.getSize()));
    settings = synth.parameters.readEffects().distortion;
    check(settings.bitcrush && settings.preHp && settings.postLp, "Integrated distortion did not recall");
    std::cout << "PASS: provisional distortion migration, state recall, variable blocks and Crush Rate macro eligibility\n";
}

int stressDistortionQualification()
{
    for (int trial = 0; trial < 6; ++trial)
        for (double rate : {44100., 48000., 96000., 192000.})
            for (int channels : {1, 2})
            {
                StratumProcessor p;
                const auto layout = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
                auto buses = p.getBusesLayout();
                buses.outputBuses.set(0, layout);
                check(p.setBusesLayout(buses), "Stress layout rejected");
                p.prepareToPlay(rate, 256);
                auto editor = std::unique_ptr<juce::AudioProcessorEditor>(p.createEditor());
                nativeValue(p,"fx.distortion.enabled",1);
                nativeValue(p,"fx.distortion.algorithm",1);
                nativeValue(p,"fx.distortion.preHpEnabled",1);
                nativeValue(p,"fx.distortion.postLpEnabled",1);
                juce::MemoryBlock state;
                p.getStateInformation(state);
                juce::AudioBuffer<float> audio(channels, 97);
                juce::MidiBuffer midi;
                midi.ensureSize(1024);
                for (int block = 0; block < 92; ++block)
                {
                    nativeValue(p,"fx.distortion.algorithm",float(block % 2));
                    nativeValue(p,"fx.distortion.mix",float((block * 19) % 101));
                    nativeValue(p,"fx.distortion.drive",float(block % 37));
                    nativeValue(p,"fx.distortion.crushRate",float(500+(block * 3211) % 47501));
                    if (block % 13 == 0)
                        p.setStateInformation(state.getData(),int(state.getSize()));
                    if (block % 3 == 0)
                        midi.addEvent(juce::MidiMessage::noteOn(1,35+block%55,.7f),2);
                    p.processBlock(audio,midi);
                    for (int ch = 0; ch < channels; ++ch)
                        for (int frame = 0; frame < audio.getNumSamples(); ++frame)
                            check(std::isfinite(audio.getSample(ch,frame)), "Distortion lifecycle produced nonfinite output");
                }
                editor.reset();
                p.releaseResources();
                check(HeapValidate(GetProcessHeap(),0,nullptr)!=0,"Distortion process heap failed validation");
            }
    std::cout<<"PASS: 48 integrated processor/editor lifecycles with HeapValidate\n";
    return 0;
}

int renderDistortionQualification(const juce::File& folder)
{
    if (!folder.createDirectory()) return 1;
    StratumProcessor synth(true);
    synth.prepareToPlay(44100, 256);
    nativeValue(synth, "fx.distortion.enabled", 1);
    nativeValue(synth, "fx.distortion.crushRate", 48000);
    juce::Component host;
    host.addToDesktop(juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    host.setBounds(-20000, -20000, 1568, 1036);
    host.setVisible(true);
    std::unique_ptr<juce::AudioProcessorEditor> editor(synth.createEditor());
    host.addAndMakeVisible(*editor);
    auto* effects = findButton(*editor, "Effects");
    if (effects == nullptr) return 2;
    effects->onClick();
    auto* detail = findButton(*editor, "Distortion");
    if (detail == nullptr) return 3;
    detail->onClick();
    for (int shape : {0, 1})
    {
        nativeValue(synth, "fx.distortion.algorithm", float(shape));
        for (int scale : {75, 85, 100, 110, 125, 140})
        {
            editor->setSize(1120 * scale / 100,740 * scale / 100);
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            juce::MemoryOutputStream stream;
            auto file = folder.getChildFile(juce::String(shape ? "Bitcrush-" : "SoftClip-") + juce::String(scale) + ".png");
            if (!juce::PNGImageFormat().writeImageToStream(image,stream)
                || !file.replaceWithData(stream.getData(),stream.getDataSize())) return 4;
        }
    }
    editor->setSize(1120, 740);
    const juce::Rectangle<int> readout {580, 630, 460, 24};
    const auto before = editor->createComponentSnapshot(readout);
    synth.prepareToPlay(96000, 256);
    juce::Thread::sleep(70);
    juce::Timer::callPendingTimersSynchronously();
    const auto after = editor->createComponentSnapshot(readout);
    bool changed = false;
    for (int y = 0; y < readout.getHeight(); ++y)
        for (int x = 0; x < readout.getWidth(); ++x)
            changed |= before.getPixelAt(x, y) != after.getPixelAt(x, y);
    if (!changed) return 5;
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    juce::MemoryOutputStream stream;
    if (!juce::PNGImageFormat().writeImageToStream(image, stream)
        || !folder.getChildFile("Bitcrush-live-96k.png").replaceWithData(stream.getData(), stream.getDataSize())) return 6;
    std::cout << "PASS: six scales per algorithm and live effective-rate readout changed with the subview open\n";
    return 0;
}
