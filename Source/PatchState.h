#pragma once

#include "Parameters.h"

struct MacroTarget
{
    juce::String id;
    float minimum = 0.0f, maximum = 1.0f;
};

struct PerformanceMacro
{
    float value = 0.0f;
    std::vector<MacroTarget> targets;
};

struct PatchMetadata
{
    juce::String name { "Init" };
    juce::String category { "Init" };
    juce::String id, baseline, collection, description, author, tags;
    std::array<PerformanceMacro, 8> macros;
};

class PatchState
{
public:
    explicit PatchState(Parameters& parameters) : parameters(parameters) {}

    PatchMetadata get() const;
    void set(PatchMetadata);
    juce::ValueTree capture() const;
    bool restore(const juce::ValueTree&);
    void resetToDefaults();
    bool loadFactory(const juce::XmlElement&);
    juce::String fingerprint(const PatchMetadata&) const;
    bool assign(size_t macro, const juce::String& id, float minimum, float maximum);
    void remove(size_t macro, const juce::String& id);
    void applyMacro(size_t macro, float value, bool gestureAlreadyOpen);
    void macroGesture(size_t macro, bool start);
    static PatchMetadata readMetadata(const juce::ValueTree& tree);
    static void writeMetadata(juce::ValueTree& tree, const PatchMetadata&);
    static bool isMacroTarget(const juce::RangedAudioParameter&) noexcept;

private:
    juce::ValueTree defaultState() const;
    Parameters& parameters;
    mutable juce::CriticalSection metadataLock;
    PatchMetadata metadata;
    std::array<std::vector<MacroTarget>, 8> activeGestures;
    std::array<bool, 8> cancelledGestures {};
};

class PresetLibrary
{
public:
    struct Entry
    {
        juce::File file;
        PatchMetadata metadata;
        bool factory = false;
        int auditionNote = 60;
    };

    explicit PresetLibrary(juce::File location, bool includeFactory = false);
    static juce::File defaultLocation();
    std::vector<Entry> scan() const;
    bool save(PatchState&, const juce::String& name, const juce::String& category, bool saveAs) const;
    bool load(PatchState&, const Entry&) const;
    bool toggleFavorite(const juce::String& id);
    bool isFavorite(const juce::String& id) const;
    bool contains(const juce::String& id) const;

private:
    static juce::ValueTree read(const juce::File&);
    juce::File directory;
    bool includeFactory;
    juce::StringArray favorites;
};
