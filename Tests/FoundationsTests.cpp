#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

namespace
{
void check(bool passed, const juce::String& reason)
{
    if (!passed) throw std::runtime_error(reason.toStdString());
}

struct Tempo final : juce::AudioPlayHead
{
    double bpm = 120;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(true);
        return info;
    }
};

struct Result
{
    double peak = 0, rms = 0, tail = 0;
    int ceilingSamples = 0;
};

Result render(StratumProcessor& synth, Tempo& clock, const PresetLibrary::Entry& entry,
              int exercise, juce::AudioFormatWriter* writer)
{
    constexpr int rate = 48000, block = 256;
    const bool stress = exercise == 3;
    const bool refined = entry.metadata.name == "Event Horizon" || entry.metadata.name == "Midnight Keys";
    const bool chord = entry.metadata.category == "Pads" || entry.metadata.category == "Keys";
    const int root = juce::jlimit(24, 82, entry.auditionNote + (exercise == 1 ? -5 : exercise == 2 ? 7 : 0));
    const float velocity = stress ? 1.0f : exercise == 1 ? .48f : exercise == 2 ? .94f : .72f;
    clock.bpm = exercise == 1 ? 87.0 : exercise == 2 ? 147.0 : 120.0;
    synth.prepareToPlay(rate, block);
    const int holdBlocks = (entry.metadata.category == "Rhythmic" ? 390 : 285);
    const int tailBlocks = stress && refined ? 1500 : 940;
    bool bypassPreservedTail = false;
    double tailWithoutReverb = 0;
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    Result result;
    double square = 0, tailSquare = 0;
    for (int i = 0; i < holdBlocks + tailBlocks; ++i)
    {
        midi.clear();
        if (i == 0 || i == holdBlocks)
            for (const int interval : {0, 4, 7, 12, 16, 19, 24, 28})
            {
                if (!stress && (interval > 7 || (interval != 0 && !chord))) continue;
                midi.addEvent(i == 0 ? juce::MidiMessage::noteOn(1,root+interval,velocity)
                                     : juce::MidiMessage::noteOff(1,root+interval), 0);
            }
        if (stress && refined && i == holdBlocks + 50)
            synth.parameters.state.getParameter("fx.reverb.enabled")->setValueNotifyingHost(0);
        synth.processBlock(audio, midi);
        if (stress && refined && i == holdBlocks + 50)
        {
            tailWithoutReverb = Parameters::maximumReleaseMs / 1000.0
                + EffectsRack::tailEstimate(synth.parameters.readEffects(), 1.0);
            bypassPreservedTail = synth.getTailLengthSeconds() > tailWithoutReverb + .001
                && audio.getMagnitude(0, block) > .000001f;
        }
        if (writer && i < holdBlocks + 540)
            check(writer->writeFromAudioSampleBuffer(audio, 0, block), "Could not write audition WAV");
        for (int c = 0; c < 2; ++c)
            for (int sample = 0; sample < block; ++sample)
            {
                const double value = audio.getSample(c,sample);
                check(std::isfinite(value), "Non-finite sample in " + entry.metadata.name);
                result.peak = std::max(result.peak,std::abs(value));
                if (std::abs(value) > .800001) ++result.ceilingSamples;
                if (i < holdBlocks) square += value*value;
                if (i >= holdBlocks + tailBlocks - 94) tailSquare += value*value;
            }
    }
    result.rms = std::sqrt(square / (holdBlocks * block * 2));
    result.tail = std::sqrt(tailSquare / (94 * block * 2));
    if (stress && refined)
        check(bypassPreservedTail && std::abs(synth.getTailLengthSeconds() - tailWithoutReverb) < 1e-6,
              "Refined reverb did not ring out and retire after bypass");
    synth.releaseResources();
    return result;
}

juce::TextButton& findButton(juce::Component& root, const juce::String& name)
{
    const auto find = [&](auto&& visit, juce::Component& item) -> juce::TextButton*
    {
        if (auto* button = dynamic_cast<juce::TextButton*>(&item); button && button->getButtonText() == name) return button;
        for (auto* child : item.getChildren())
            if (auto* match = visit(visit, *child)) return match;
        return nullptr;
    };
    auto* button = find(find,root);
    check(button != nullptr, "Preset control missing: " + name);
    return *button;
}
}

int qualifyFoundations(const juce::File& folder)
{
    const bool exportAudio = folder != juce::File();
    if (exportAudio) check(folder.createDirectory().wasOk(), "Cannot create audition folder");
    const juce::TemporaryFile temporary(".oscira-test");
    const auto location = temporary.getFile().getSiblingFile(temporary.getFile().getFileName() + "-presets");
    PresetLibrary library(location,true);
    const auto all = library.scan();
    check(all.size() == 50, "Expected all 50 Foundations entries on a fresh installation");
    StratumProcessor synth(true, 0x4f534349524139abULL), restored(true, 0x1ab50382ULL);
    Tempo clock;
    synth.setPlayHead(&clock);
    std::set<juce::String> ids, names;
    const std::array<juce::String,8> categories {"Bass", "Pads", "Leads", "Plucks", "Keys", "Textures", "Rhythmic", "Sound Effects"};
    const std::array<int,8> counts {10,10,8,6,5,5,3,3};
    size_t patchNumber = 0;
    for (size_t category = 0; category < counts.size(); ++category)
        for (int index = 0; index < counts[category]; ++index)
        {
            const auto& entry = all.at(patchNumber++);
            const auto& metadata = entry.metadata;
            const auto name = metadata.name;
            check(entry.factory && metadata.category == categories[category] && metadata.id.length() == 32
                  && ids.insert(metadata.id).second && names.insert(name).second && metadata.author == "OSCIRA"
                  && metadata.collection == "OSCIRA Foundations" && metadata.description.isNotEmpty(), "Factory metadata: " + name);
            check(library.load(synth.patch,entry), "Invalid recipe: " + name);
            const auto initial = synth.patch.get();
            for (const auto& macro : initial.macros)
                for (const auto& target : macro.targets)
                {
                    auto* parameter = synth.parameters.state.getParameter(target.id);
                    check(parameter && std::abs(parameter->getValue()-target.minimum) < .0005f,
                          "Macro initial mapping differs: " + name + " / " + target.id);
                }
            juce::MemoryBlock state;
            synth.getStateInformation(state);
            restored.setStateInformation(state.getData(), int(state.getSize()));
            check(restored.patch.get().id == metadata.id
                  && restored.patch.fingerprint(restored.patch.get()) == synth.patch.fingerprint(initial),
                  "Embedded project recall: " + name);
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream;
            std::unique_ptr<juce::AudioFormatWriter> writer;
            if (exportAudio)
            {
                const auto fileName = juce::String(int(patchNumber)).paddedLeft('0',2) + " - " + name + ".wav";
                const auto file = folder.getChildFile(fileName);
                file.deleteFile();
                stream = file.createOutputStream();
                writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(48000)
                                             .withNumChannels(2).withBitsPerSample(24));
                check(writer != nullptr, "Open audition WAV: " + name);
            }
            auto normal = render(synth,clock,entry,0,writer.get());
            double largest = normal.peak;
            int clipped = normal.ceilingSamples;
            double tail = normal.tail;
            for (int position : {1,2})
            {
                check(library.load(synth.patch,entry), "Repeat library load failed: " + name);
                for (size_t macro = 0; macro < initial.macros.size(); ++macro)
                    if (!initial.macros[macro].targets.empty()) synth.patch.applyMacro(macro, static_cast<float>(position)*.5f, false);
                const auto result = render(synth,clock,entry,position,nullptr);
                check(result.rms > .00012, "Unexpected silence with macros: " + name);
                largest = std::max(largest,result.peak);
                clipped += result.ceilingSamples;
                tail = std::max(tail,result.tail);
            }
            check(library.load(synth.patch,entry), "Loud chord preset load failed: " + name);
            for (size_t macro = 0; macro < initial.macros.size(); ++macro)
                if (!initial.macros[macro].targets.empty()) synth.patch.applyMacro(macro,1.0f,false);
            const auto loud = render(synth,clock,entry,3,nullptr);
            check(loud.peak < .8 && loud.ceilingSamples == 0 && loud.tail < .0015,
                  "Eight-note headroom or release gate: " + name);
            if (exportAudio)
                std::cout << "loud," << name << ',' << loud.peak << ',' << loud.rms << ',' << loud.tail << ',' << loud.ceilingSamples << '\n';
            check(normal.rms > .00012 && largest < .80 && clipped == 0 && tail < .0015,
                  "Preset level/tail gate: " + name + " peak=" + juce::String(largest,6) + " tail=" + juce::String(tail,6));
            if (exportAudio)
                std::cout << "preset," << patchNumber << ',' << name << ',' << metadata.category << ','
                          << normal.peak << ',' << normal.rms << ',' << normal.peak/normal.rms << ',' << normal.tail
                          << ',' << largest << ',' << tail << ',' << clipped << '\n';
        }

    check(library.load(synth.patch,all.front()), "Reload first factory entry");
    check(!library.contains(all.front().metadata.id) && !library.save(synth.patch,"Overwrite","Bass",false),
          "Factory entry is writable");
    check(library.toggleFavorite(all.front().metadata.id) && PresetLibrary(location,true).isFavorite(all.front().metadata.id),
          "Factory favourite did not persist");
    check(library.save(synth.patch,"Foundation Copy","Bass",true) && synth.patch.get().id != all.front().metadata.id,
          "Save As did not allocate a user ID");
    check(library.scan().size() == 51 && PresetLibrary(location).scan().size() == 1, "User and factory separation failed");
    // Simulate target changes on a sounding voice and a second instance with independent state.
    synth.setPlayHead(nullptr);
    synth.prepareToPlay(48000,128);
    restored.prepareToPlay(48000,128);
    juce::AudioBuffer<float> buffer(2,128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1,48,.63f),0);
    for (int i=0;i<140;++i)
    {
        if (i%7==0) check(library.load(synth.patch,all[size_t(i/7)]), "Active preset switch failed");
        if (i==125) midi.addEvent(juce::MidiMessage::noteOff(1,48),0);
        synth.processBlock(buffer,midi);
        check(std::isfinite(buffer.getMagnitude(0, buffer.getNumSamples())), "Active preset switch produced invalid audio");
        midi.clear();
        restored.processBlock(buffer,midi);
    }
    check(restored.patch.get().id == all.back().metadata.id, "Second instance patch changed");
    synth.releaseResources();
    restored.releaseResources();

    if (exportAudio)
    {
        check(library.load(synth.patch,all[10]), "Cannot load screenshot patch");
        StratumEditor editor(synth,location);
        findButton(editor,"Browser").onClick();
        juce::ComboBox* origin = nullptr;
        juce::ComboBox* category = nullptr;
        const auto visit = [&](auto&& walk, juce::Component& item) -> void
        {
            if (item.getTitle() == "Preset origin") origin = dynamic_cast<juce::ComboBox*>(&item);
            if (item.getTitle() == "Preset category") category = dynamic_cast<juce::ComboBox*>(&item);
            for (auto* child : item.getChildren()) walk(walk, *child);
        };
        visit(visit, editor);
        check(origin != nullptr && category != nullptr, "Factory filters missing");
        origin->setSelectedId(2, juce::sendNotificationSync);
        for (int i = 0; i < category->getNumItems(); ++i)
            if (category->getItemText(i) == "Pads") category->setSelectedItemIndex(i, juce::sendNotificationSync);
        for (int scale : {75,85,100,110,125,140})
        {
            editor.setSize(1120*scale/100,740*scale/100);
            auto picture = editor.createComponentSnapshot(editor.getLocalBounds());
            juce::MemoryOutputStream bytes;
            check(juce::PNGImageFormat().writeImageToStream(picture,bytes)
                  && folder.getChildFile("Browser-"+juce::String(scale)+".png").replaceWithData(bytes.getData(),bytes.getDataSize()),
                  "Could not write browser screenshot");
        }
    }
    check(location.deleteRecursively(), "Could not remove isolated preset fixture");
    std::cout << "PASS: 50 Foundations recipes, project recall, audio, macro variants, read-only storage, favourites, Save As and active switching\n";
    return 0;
}
