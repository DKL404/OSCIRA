#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class StratumProcessor;

class StratumEditor final : public juce::AudioProcessorEditor
{
public:
    explicit StratumEditor(StratumProcessor&);
    StratumEditor(StratumProcessor&, juce::File presetDirectory);
    ~StratumEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void parentHierarchyChanged() override;

private:
    struct Content;
    std::unique_ptr<Content> content;
};
