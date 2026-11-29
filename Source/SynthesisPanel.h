#pragma once

#include "Parameters.h"

class SynthesisPanel final : public juce::Component
{
public:
    explicit SynthesisPanel(Parameters&);
    ~SynthesisPanel() override;
    void resized() override;
    void setPreviewSampleRate(double);
    void showAssignments(const ModulationSettings&);

private:
    struct Content;
    std::unique_ptr<Content> content;
};
