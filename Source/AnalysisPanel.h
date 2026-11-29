#pragma once

#include "OutputAnalysis.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace oscira
{
class CompactOutputMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CompactOutputMeter(const OutputAnalysis&);
    void paint(juce::Graphics&) override;

private:
    const OutputAnalysis& analysis;
};

class AnalysisPanel final : public juce::Component
{
public:
    explicit AnalysisPanel(OutputAnalysis&);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    OutputAnalysis& analysis;
    juce::TextButton reset { "Reset overload" };
};
}
