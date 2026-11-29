#pragma once

#include "FinalMeter.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace oscira
{
class CompactOutputMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    CompactOutputMeter(FinalMeterAnalysis&, FinalMeter&);
    void paint(juce::Graphics&) override;

private:
    void mouseDoubleClick(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void clearOverload();
    FinalMeterAnalysis& analysis;
    FinalMeter& lane;
};

class AnalysisPanel final : public juce::Component
{
public:
    AnalysisPanel(OutputAnalysis&, FinalMeterAnalysis&, AnalysisCapture&, FinalMeter&);
    MonitorSource selectedSource() const noexcept { return selected; }
    void setAvailable(bool value) noexcept { available = value; }
    static size_t spectrumBin(double fraction, double highest, double spacing) noexcept;
    std::function<void()> onSourceChange;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    juce::Rectangle<float> plotBounds() const noexcept;
    OutputAnalysis& analysis;
    FinalMeterAnalysis& final;
    AnalysisCapture& waveform;
    FinalMeter& lane;
    MonitorSource selected = MonitorSource::finalOutput;
    bool available = false;
    std::optional<double> cursor;
    juce::ComboBox source;
    juce::ToggleButton bands { "Bands" };
    juce::TextButton reset { "Reset overload" };
};
}
