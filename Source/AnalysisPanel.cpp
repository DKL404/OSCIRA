#include "AnalysisPanel.h"
#include "DarkPrecision.h"
#include <cmath>

namespace oscira
{
namespace
{
using namespace dark::theme;
using Rect = juce::Rectangle<float>;
const juce::Colour rightTrace { 0xff81bfc6 };
constexpr auto rightColumn = 194.0f;

void label(juce::Graphics& g, const juce::String& text, Rect area, float height = 14.0f,
           juce::Colour colour = platinum, bool numeric = false,
           juce::Justification align = juce::Justification::centredLeft)
{
    g.setFont(font(height, numeric));
    g.setColour(colour);
    g.drawText(text, area, align);
}

void surface(juce::Graphics& g, Rect area, juce::Colour colour)
{
    g.setGradientFill(juce::ColourGradient(colour.brighter(0.14f), area.getTopLeft(),
                                             colour, area.getBottomLeft(), false));
    g.fillRoundedRectangle(area, 4.0f);
    g.setColour(titanium);
    g.drawRoundedRectangle(area, 4.0f, 1.0f);
}

float fraction(float amplitude)
{
    return juce::jlimit(0.0f, 1.0f, (OutputAnalysis::decibels(amplitude) + 60.0f) / 60.0f);
}

juce::String reading(float amplitude, bool valid)
{
    if (!valid) return "--";
    return amplitude <= 1.0e-6f ? "-inf" : juce::String(OutputAnalysis::decibels(amplitude), 1);
}

template <typename Meter>
juce::String status(const Meter& data)
{
    if (data.invalidInterval()) return "GAP / RECOVERING";
    if (!data.validPeak()) return "WAITING FOR AUDIO";
    if (!data.validRms()) return "RMS WARMING UP";
    if (data.meters[0].rms <= 1.0e-6f && (data.channels < 2 || data.meters[1].rms <= 1.0e-6f))
        return "VALID SILENCE";
    return "MONITORING";
}

bool scopeTrace(juce::Graphics& g, Rect plot, const OutputAnalysis& data)
{
    const auto count = data.scopeFrames();
    bool exceeds = false;
    const auto pixels = std::max(1, juce::roundToInt(plot.getWidth()));
    const auto y = [&](float sample) { return plot.getCentreY() - sample * plot.getHeight() * 0.5f; };
    for (unsigned ch = 0; ch < data.channels; ++ch)
    {
        juce::Path trace, extrema;
        for (int i = 0; i <= pixels; ++i)
        {
            const auto offset = static_cast<double>(i) * static_cast<double>(count - 1) / pixels;
            const auto index = static_cast<std::size_t>(offset);
            const auto next = std::min(count - 1, static_cast<std::size_t>(static_cast<double>(i + 1)
                                                * static_cast<double>(count - 1) / pixels));
            const auto a = data.scopeSample(index, ch);
            const auto b = data.scopeSample(std::min(index + 1, count - 1), ch);
            const auto x = plot.getX() + static_cast<float>(i) * plot.getWidth() / static_cast<float>(pixels);
            exceeds = exceeds || std::abs(a) > 1.0f || std::abs(b) > 1.0f;
            const auto point = y(a + (b - a) * static_cast<float>(offset - static_cast<double>(index)));
            if (i == 0) trace.startNewSubPath(x, point); else trace.lineTo(x, point);
            if (next > index + 1)
            {
                auto low = a, high = a;
                for (auto j = index + 1; j <= next; ++j)
                {
                    const auto value = data.scopeSample(j, ch);
                    exceeds = exceeds || std::abs(value) > 1.0f;
                    low = std::min(low, value);
                    high = std::max(high, value);
                }
                extrema.startNewSubPath(x, y(low));
                extrema.lineTo(x, y(high));
            }
        }
        const auto colour = ch == 0 ? mint : rightTrace;
        g.setColour(colour.withAlpha(0.45f));
        g.strokePath(extrema, juce::PathStrokeType(1.0f));
        g.setColour(colour);
        g.strokePath(trace, juce::PathStrokeType(1.35f));
    }
    return exceeds;
}

Rect plotRectangle(Rect area)
{
    return area.withTrimmedTop(34).withTrimmedBottom(27).withTrimmedLeft(59).withTrimmedRight(23);
}

void graph(juce::Graphics& g, Rect area, const OutputAnalysis& data, bool scope,
           bool guides = false, std::optional<double> cursor = std::nullopt)
{
    surface(g, area, graphite);
    const auto title = area.reduced(13, 6).removeFromTop(23);
    label(g, scope ? "OSCILLOSCOPE" : "SPECTRUM", title, 16);
    label(g, scope ? (data.channels == 1 ? "MONO  |  20 ms" : "L / R  |  20 ms")
                   : (data.channels == 1 ? "MONO PEAK AMPLITUDE  |  4096"
                                         : "STEREO-COMBINED PEAK AMPLITUDE  |  4096"),
          title, 14, steel, true, juce::Justification::centredRight);
    const auto plot = plotRectangle(area);
    surface(g, plot, obsidian);
    const auto maxHz = std::min(20000.0, data.sampleRate() > 0 ? data.sampleRate() * 0.5 : 20000.0);
    const auto xf = [&](double hz) { return plot.getX() + plot.getWidth()
                                     * static_cast<float>(std::log(hz / 20.0) / std::log(maxHz / 20.0)); };
    if (!scope && guides && maxHz > 20)
    {
        constexpr std::array<double, 7> edges {20, 60, 250, 500, 2000, 6000, 20000};
        constexpr std::array<const char*, 6> names {"Sub", "Bass", "Low Mid", "Mid", "High Mid", "High"};
        for (size_t i = 0; i < names.size() && edges[i] < maxHz; ++i)
        {
            const auto left = xf(edges[i]);
            const auto right = xf(std::min(maxHz, edges[i + 1]));
            const auto band = plot.withLeft(left).withRight(right);
            g.setColour(steel.withAlpha(i % 2 == 0 ? 0.11f : 0.045f));
            g.fillRect(band);
            if (band.getWidth() >= 64)
                label(g, names[i], band.reduced(5, 0).removeFromTop(20), 13, steel);
        }
    }
    for (int tick = 0; tick <= 4; ++tick)
    {
        const auto y = plot.getY() + plot.getHeight() * static_cast<float>(tick) / 4.0f;
        g.setColour(titanium);
        g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        label(g, scope ? juce::String(1.0 - tick * 0.5, 1) : juce::String(-25 * tick),
              { area.getX() + 5, y - 8, 47, 16 }, 15, steel, true, juce::Justification::centredRight);
    }
    if (scope)
    {
        for (int tick = 0; tick <= 4; ++tick)
        {
            const auto x = plot.getX() + plot.getWidth() * static_cast<float>(tick) / 4.0f;
            g.setColour(titanium);
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
            label(g, juce::String(5 * tick), { x - 19, plot.getBottom() + 3, 38, 18 }, 15,
                  platinum, true, juce::Justification::centred);
        }
    }
    else if (maxHz > 20.0)
    {
        constexpr std::array<double, 9> hz {20, 50, 100, 200, 500, 1000, 2000, 5000, 20000};
        constexpr std::array<const char*, 9> names {"20", "50", "100", "200", "500", "1k", "2k", "5k", "20k"};
        if (data.binHz() > 20.0)
        {
            g.setColour(titanium.withAlpha(0.4f));
            g.fillRect(plot.withRight(xf(std::min(maxHz, data.binHz()))));
        }
        for (size_t i = 0; i < hz.size() && hz[i] <= maxHz; ++i)
        {
            const auto x = xf(hz[i]);
            g.setColour(titanium);
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
            label(g, names[i], { x - 20, plot.getBottom() + 3, 40, 18 }, 15,
                  platinum, true, juce::Justification::centred);
        }
        label(g, "dBFS", { area.getX() + 8, plot.getY() + 13, 47, 17 }, 13, steel, true);
    }
    label(g, scope ? "ms" : "Hz", { area.getX() + 13, plot.getBottom() + 3, 30, 18 }, 14, steel, true);

    juce::Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(plot.getSmallestIntegerContainer());
    if (scope && data.validScope())
    {
        if (scopeTrace(g, plot, data))
            label(g, "Beyond +/-1 plot range", plot.reduced(6, 0).removeFromTop(20), 13, amber, true, juce::Justification::centredRight);
    }
    else if (!scope && data.validSpectrum() && maxHz > 20.0)
    {
        juce::Path trace;
        bool started = false, exceeds = false;
        for (size_t i = 1; i < data.spectrum.size(); ++i)
        {
            const auto hz = static_cast<double>(i) * data.binHz();
            if (hz < 20.0) continue;
            if (hz > maxHz) break;
            exceeds = exceeds || data.spectrum[i] > 1.0f;
            const auto db = juce::jlimit(-100.0f, 0.0f, OutputAnalysis::decibels(data.spectrum[i]));
            const auto x = xf(hz), y = plot.getY() - db * plot.getHeight() / 100.0f;
            if (started) trace.lineTo(x, y); else trace.startNewSubPath(x, y);
            started = true;
        }
        if (started)
        {
            auto fill = trace;
            fill.lineTo(trace.getCurrentPosition().x, plot.getBottom());
            fill.lineTo(trace.getBounds().getX(), plot.getBottom());
            fill.closeSubPath();
            g.setColour(mint.withAlpha(0.12f));
            g.fillPath(fill);
            g.setColour(mint);
            g.strokePath(trace, juce::PathStrokeType(1.5f));
        }
        if (exceeds)
            label(g, "Above 0 dBFS plot range", plot.reduced(6, 0).removeFromBottom(21), 13, amber, true,
                  juce::Justification::centredRight);
        if (cursor && data.binHz() > 0)
        {
            const auto bin = AnalysisPanel::spectrumBin(*cursor, maxHz, data.binHz());
            if (bin < data.spectrum.size())
            {
                const auto hz = static_cast<double>(bin) * data.binHz();
                const auto x = xf(hz);
                const auto level = data.spectrum[bin];
                const auto hzText = hz < 1000 ? juce::String(hz, 0) + " Hz" : juce::String(hz / 1000, 2) + " kHz";
                g.setColour(steel);
                g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
                const Rect tooltip {juce::jlimit(plot.getX() + 3, plot.getRight() - 195, x + 8),
                                    plot.getY() + 22, 192, 23};
                surface(g, tooltip, obsidian);
                label(g, "Bin " + hzText + "  /  " + reading(level, true) + " dBFS", tooltip.reduced(7, 0), 13, platinum, true);
            }
        }
    }
    else
        label(g, data.invalidInterval() ? "GAP / RECOVERING" : "WAITING FOR CONTIGUOUS AUDIO",
              plot, 14, steel, true, juce::Justification::centred);
}
}

CompactOutputMeter::CompactOutputMeter(FinalMeterAnalysis& data, FinalMeter& bus) : analysis(data), lane(bus)
{
    setName("Compact output meter");
    setTitle("Final Output meter");
    setWantsKeyboardFocus(true);
    setTooltip("Final Output / Post-Ceiling. Sample peak and RMS. Double-click or press Return to reset Final Output overload.");
    setInterceptsMouseClicks(true, false);
}

void CompactOutputMeter::clearOverload() { analysis.clearOverload(lane); repaint(); }
void CompactOutputMeter::mouseDoubleClick(const juce::MouseEvent&) { clearOverload(); }
bool CompactOutputMeter::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress::returnKey && key != juce::KeyPress::spaceKey) return false;
    clearOverload();
    return true;
}

void CompactOutputMeter::paint(juce::Graphics& g)
{
    surface(g, getLocalBounds().toFloat().reduced(1), obsidian);
    label(g, "Final", {8, 2, 46, 28}, 14, mint);
    if (!analysis.validPeak())
    {
        label(g, status(analysis), getLocalBounds().toFloat().withTrimmedLeft(54), 14, steel, true, juce::Justification::centred);
        return;
    }
    for (unsigned i = 0; i < analysis.channels; ++i)
    {
        const auto x = 55.0f + 99.0f * static_cast<float>(i);
        const auto& level = analysis.meters[i];
        const auto colour = i == 0 ? mint : rightTrace;
        label(g, analysis.channels == 1 ? "M" : (i == 0 ? "L" : "R"), {x, 2, 13, 28}, 14, colour, true);
        g.setColour(titanium);
        g.fillRect(x + 17, 13.0f, 32.0f, 6.0f);
        g.setColour(colour.withAlpha(0.55f));
        if (analysis.validRms()) g.fillRect(x + 17, 13.0f, 32.0f * fraction(level.rms), 6.0f);
        g.setColour(colour);
        if (level.peak > 0.0f) g.fillRect(x + 17 + 30.0f * fraction(level.peak), 10.0f, 2.0f, 12.0f);
        const bool clipped = (analysis.overload & (1u << i)) != 0;
        label(g, clipped ? "CLIP" : reading(level.peak, true), { x + 53, 2, 40, 28 }, 14,
              clipped ? amber : platinum, true);
    }
    if (analysis.channels == 1)
        label(g, "MONO", { 161, 2, 82, 28 }, 14, steel, true);
}

AnalysisPanel::AnalysisPanel(OutputAnalysis& data, FinalMeterAnalysis& finalData, AnalysisCapture& capture, FinalMeter& bus)
    : analysis(data), final(finalData), waveform(capture), lane(bus)
{
    setName("Live output analysis");
    reset.setColour(juce::TextButton::buttonColourId, obsidian);
    reset.setColour(juce::TextButton::textColourOffId, platinum);
    source.setName("Monitor Source");
    source.setTitle("Monitor Source");
    source.addItemList({"Oscillator A", "Oscillator B", "Pre-FX", "Post-FX", "Final Output"}, 1);
    source.setSelectedId(static_cast<int>(selected), juce::dontSendNotification);
    source.onChange = [this]
    {
        if (source.getSelectedId() <= 0) return;
        selected = static_cast<MonitorSource>(source.getSelectedId());
        analysis.suspend();
        cursor.reset();
        if (onSourceChange) onSourceChange();
        repaint();
    };
    source.setTooltip("Oscillator taps are before the voice filter, ADSR, velocity and amplitude matrix modulation.");
    addAndMakeVisible(source);
    bands.setName("Bands");
    bands.setTooltip("Visual frequency references. This does not affect audio.");
    bands.onClick = [this] { repaint(); };
    addAndMakeVisible(bands);
    reset.setTitle("Reset selected-source overload");
    reset.setTooltip("Clear the latched sample overload indication. This does not change audio.");
    reset.onClick = [this]
    {
        if (selected == MonitorSource::finalOutput) final.clearOverload(lane);
        else { waveform.takeOverloads(); analysis.overload = 0; }
        repaint();
    };
    addAndMakeVisible(reset);
}

void AnalysisPanel::resized()
{
    source.setBounds(124, 0, 171, 27);
    bands.setBounds(741, 0, 108, 27);
    reset.setBounds(getWidth() - 179, getHeight() - 41, 164, 29);
}
size_t AnalysisPanel::spectrumBin(double position, double highest, double spacing) noexcept
{
    if (highest <= 20 || spacing <= 0) return 0;
    const auto frequency = 20.0 * std::pow(highest / 20.0, juce::jlimit(0.0, 1.0, position));
    const auto first = static_cast<size_t>(std::ceil(20.0 / spacing));
    const auto last = static_cast<size_t>(std::floor(highest / spacing));
    return last < first ? 0 : juce::jlimit(first, last, static_cast<size_t>(std::llround(frequency / spacing)));
}

juce::Rectangle<float> AnalysisPanel::plotBounds() const noexcept
{
    auto plots = getLocalBounds().toFloat().withTrimmedTop(32).withTrimmedRight(rightColumn + 10);
    return plotRectangle(plots.withTrimmedTop((plots.getHeight() - 10) * 0.43f + 10));
}

void AnalysisPanel::mouseMove(const juce::MouseEvent& event)
{
    const auto plot = plotBounds();
    const auto next = plot.contains(event.position) ? std::optional<double>((event.position.x - plot.getX()) / plot.getWidth())
                                                     : std::nullopt;
    if (cursor != next) { cursor = next; repaint(plot.getSmallestIntegerContainer()); }
}

void AnalysisPanel::mouseExit(const juce::MouseEvent&)
{
    if (cursor) { cursor.reset(); repaint(plotBounds().getSmallestIntegerContainer()); }
}

void AnalysisPanel::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto selectedFinal = selected == MonitorSource::finalOutput;
    const auto& meters = selectedFinal ? final.meters : analysis.meters;
    const auto channels = selectedFinal ? final.channels : analysis.channels;
    const auto peakValid = selectedFinal ? final.validPeak() : analysis.validPeak();
    const auto rmsValid = selectedFinal ? final.validRms() : analysis.validRms();
    const auto overload = selectedFinal ? final.overload : analysis.overload;
    const auto oscillator = selected == MonitorSource::oscillatorA || selected == MonitorSource::oscillatorB;
    label(g, "MONITOR SOURCE", {0, 0, 119, 27}, 15);
    const auto description = oscillator ? (juce::String("Mono ") + juce::String::charToString(0xb7) + " Polyphonic Sum " + juce::String::charToString(0xb7) + " Pre-Filter")
                           : selected == MonitorSource::preFx ? "Voice sum / Before effects"
                           : selected == MonitorSource::postFx ? "Effects output / Pre-ceiling" : "Post-ceiling";
    label(g, description, {307, 0, 432, 27}, 14, steel, true);
    auto state = !available ? juce::String("UNAVAILABLE") : selectedFinal ? status(final) : status(analysis);
    if (analysis.sampleRate() > 0.0)
        state = juce::String(analysis.sampleRate(), 0) + " Hz  |  " + state;
    label(g, state, {844, 0, bounds.getWidth() - 844, 27}, 14, steel, true, juce::Justification::centredRight);

    auto body = bounds.withTrimmedTop(32);
    auto meter = body.removeFromRight(rightColumn);
    body.removeFromRight(10);
    const auto scopeHeight = (body.getHeight() - 10) * 0.43f;
    graph(g, body.removeFromTop(scopeHeight), analysis, true);
    body.removeFromTop(10);
    graph(g, body, analysis, false, bands.getToggleState(), cursor);
    surface(g, meter, graphite);
    label(g, source.getText(), meter.reduced(13, 7).removeFromTop(24), 16);

    label(g, "dBFS / SAMPLE PEAK", {meter.getX() + 13, meter.getY() + 34, 170, 22}, 14, steel, true);
    const auto top = meter.getY() + 86, bottom = meter.getBottom() - 137;
    const auto height = bottom - top;
    for (int tick = 0; tick <= 4; ++tick)
    {
        const auto y = top + height * static_cast<float>(tick) / 4.0f;
        g.setColour(titanium);
        g.drawHorizontalLine(juce::roundToInt(y), meter.getX() + 39, meter.getRight() - 13);
        label(g, juce::String(-15 * tick), {meter.getX() + 10, y - 8, 33, 16}, 14, steel, true);
    }
    for (unsigned i = 0; i < 2; ++i)
    {
        const auto x = meter.getX() + 53.0f + static_cast<float>(i) * 66.0f;
        const auto colour = i == 0 ? mint : rightTrace;
        const auto active = i < channels && peakValid;
        const auto& value = meters[i];
        label(g, channels == 1 && i == 0 ? "M" : (i == 0 ? "L" : "R"),
              {x, top - 24, 52, 20}, 16, active ? colour : steel, true, juce::Justification::centred);
        surface(g, {x + 12, top, 28, height}, obsidian);
        if (active)
        {
            if (rmsValid)
            {
                const auto fill = height * fraction(value.rms);
                g.setColour(colour.withAlpha(0.55f));
                g.fillRect(x + 16, bottom - fill, 20.0f, fill);
            }
            g.setColour(colour);
            if (value.peak > 0) g.fillRect(x + 14, bottom - height * fraction(value.peak), 24.0f, 2.0f);
            g.setColour(platinum);
            if (value.hold > 0) g.fillRect(x + 12, bottom - height * fraction(value.hold), 28.0f, 1.0f);
        }
        label(g, reading(value.peak, active), {x, bottom + 6, 52, 19}, 15, colour, true, juce::Justification::centred);
        label(g, reading(value.rms, active && rmsValid), {x, bottom + 27, 52, 19}, 15,
              platinum, true, juce::Justification::centred);
    }
    label(g, "Peak", {meter.getX() + 10, bottom + 6, 44, 19}, 14);
    label(g, "RMS", {meter.getX() + 10, bottom + 27, 44, 19}, 14);
    g.setColour(platinum);
    g.fillRect(meter.getX() + 13, bottom + 55, 19.0f, 1.0f);
    label(g, "PEAK HOLD", {meter.getX() + 39, bottom + 46, 140, 19}, 14, steel, true);
    const auto clipText = overload == 0 ? (peakValid ? (selectedFinal ? "NO OVERLOAD" : "WITHIN FULL SCALE") : "--")
                        : selectedFinal ? "FINAL OVERLOAD" : "FULL SCALE REACHED";
    label(g, clipText, {meter.getX() + 13, bottom + 69, 170, 19}, 14, overload != 0 ? amber : steel, true);
}
}
