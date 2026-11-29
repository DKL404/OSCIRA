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

juce::String status(const OutputAnalysis& data)
{
    if (data.invalidInterval()) return "GAP / RECOVERING";
    if (!data.validPeak()) return "WAITING FOR AUDIO";
    if (!data.validRms()) return "RMS WARMING UP";
    if (data.meters[0].rms <= 1.0e-6f && (data.channels < 2 || data.meters[1].rms <= 1.0e-6f))
        return "VALID SILENCE";
    return "MONITORING";
}

void scopeTrace(juce::Graphics& g, Rect plot, const OutputAnalysis& data)
{
    const auto count = data.scopeFrames();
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
            const auto point = y(a + (b - a) * static_cast<float>(offset - static_cast<double>(index)));
            if (i == 0) trace.startNewSubPath(x, point); else trace.lineTo(x, point);
            if (next > index + 1)
            {
                auto low = a, high = a;
                for (auto j = index + 1; j <= next; ++j)
                {
                    const auto value = data.scopeSample(j, ch);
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
}

void graph(juce::Graphics& g, Rect area, const OutputAnalysis& data, bool scope)
{
    surface(g, area, graphite);
    const auto title = area.reduced(13, 6).removeFromTop(23);
    label(g, scope ? "OSCILLOSCOPE" : "SPECTRUM", title, 16);
    label(g, scope ? (data.channels == 1 ? "MONO  |  20 ms" : "L / R  |  20 ms")
                   : (data.channels == 1 ? "MONO PEAK AMPLITUDE  |  4096"
                                         : "STEREO-COMBINED PEAK AMPLITUDE  |  4096"),
          title, 14, steel, true, juce::Justification::centredRight);
    auto plot = area.withTrimmedTop(34).withTrimmedBottom(27).withTrimmedLeft(59).withTrimmedRight(23);
    surface(g, plot, obsidian);
    const auto maxHz = std::min(20000.0, data.sampleRate() > 0 ? data.sampleRate() * 0.5 : 20000.0);
    const auto xf = [&](double hz) { return plot.getX() + plot.getWidth()
                                     * static_cast<float>(std::log(hz / 20.0) / std::log(maxHz / 20.0)); };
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
        scopeTrace(g, plot, data);
    else if (!scope && data.validSpectrum() && maxHz > 20.0)
    {
        juce::Path trace;
        bool started = false;
        for (size_t i = 1; i < data.spectrum.size(); ++i)
        {
            const auto hz = static_cast<double>(i) * data.binHz();
            if (hz < 20.0) continue;
            if (hz > maxHz) break;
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
    }
    else
        label(g, data.invalidInterval() ? "GAP / RECOVERING" : "WAITING FOR CONTIGUOUS AUDIO",
              plot, 14, steel, true, juce::Justification::centred);
}
}

CompactOutputMeter::CompactOutputMeter(const OutputAnalysis& source) : analysis(source)
{
    setName("Compact output meter");
    setTooltip("Final Output / Post-Ceiling. Stereo sample peak and RMS in dBFS.");
    setInterceptsMouseClicks(true, false);
}

void CompactOutputMeter::paint(juce::Graphics& g)
{
    surface(g, getLocalBounds().toFloat().reduced(1), obsidian);
    if (!analysis.validPeak())
    {
        label(g, status(analysis), getLocalBounds().toFloat(), 14, steel, true, juce::Justification::centred);
        return;
    }
    for (unsigned i = 0; i < analysis.channels; ++i)
    {
        const auto x = 10.0f + 115.0f * static_cast<float>(i);
        const auto& level = analysis.meters[i];
        const auto colour = i == 0 ? mint : rightTrace;
        label(g, analysis.channels == 1 ? "M" : (i == 0 ? "L" : "R"), {x, 2, 13, 28}, 14, colour, true);
        g.setColour(titanium);
        g.fillRect(x + 17, 13.0f, 44.0f, 6.0f);
        g.setColour(colour.withAlpha(0.55f));
        if (analysis.validRms()) g.fillRect(x + 17, 13.0f, 44.0f * fraction(level.rms), 6.0f);
        g.setColour(colour);
        if (level.peak > 0.0f) g.fillRect(x + 17 + 42.0f * fraction(level.peak), 10.0f, 2.0f, 12.0f);
        const bool clipped = (analysis.overload & (1u << i)) != 0;
        label(g, clipped ? "CLIP" : reading(level.peak, true), { x + 65, 2, 40, 28 }, 14,
              clipped ? amber : platinum, true);
    }
    if (analysis.channels == 1)
        label(g, "MONO", { 125, 2, 92, 28 }, 14, steel, true);
}

AnalysisPanel::AnalysisPanel(OutputAnalysis& source) : analysis(source)
{
    setName("Live output analysis");
    reset.setColour(juce::TextButton::buttonColourId, obsidian);
    reset.setColour(juce::TextButton::textColourOffId, platinum);
    reset.setTitle("Reset post-ceiling sample overload");
    reset.setTooltip("Clear the latched sample overload indication. This does not change audio.");
    reset.onClick = [this] { analysis.overload = 0; repaint(); };
    addAndMakeVisible(reset);
}

void AnalysisPanel::resized()
{
    reset.setBounds(getWidth() - 179, getHeight() - 41, 164, 29);
}
void AnalysisPanel::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    label(g, "FINAL OUTPUT / POST-CEILING", { 0, 0, 490, 27 }, 18);
    auto state = status(analysis);
    if (analysis.sampleRate() > 0.0)
        state = juce::String(analysis.sampleRate(), 0) + " Hz  |  " + state;
    label(g, state, { 500, 0, bounds.getWidth() - 500, 27 }, 15, steel, true, juce::Justification::centredRight);

    auto body = bounds.withTrimmedTop(32);
    auto meter = body.removeFromRight(rightColumn);
    body.removeFromRight(10);
    const auto scopeHeight = (body.getHeight() - 10) * 0.43f;
    graph(g, body.removeFromTop(scopeHeight), analysis, true);
    body.removeFromTop(10);
    graph(g, body, analysis, false);
    surface(g, meter, graphite);
    label(g, "OUTPUT LEVEL", meter.reduced(13, 7).removeFromTop(24), 16);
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
        const auto active = i < analysis.channels && analysis.validPeak();
        const auto& value = analysis.meters[i];
        label(g, analysis.channels == 1 && i == 0 ? "M" : (i == 0 ? "L" : "R"),
              {x, top - 24, 52, 20}, 16, active ? colour : steel, true, juce::Justification::centred);
        surface(g, {x + 12, top, 28, height}, obsidian);
        if (active)
        {
            if (analysis.validRms())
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
        label(g, reading(value.rms, active && analysis.validRms()), {x, bottom + 27, 52, 19}, 15,
              platinum, true, juce::Justification::centred);
    }
    label(g, "Peak", {meter.getX() + 10, bottom + 6, 44, 19}, 14);
    label(g, "RMS", {meter.getX() + 10, bottom + 27, 44, 19}, 14);
    g.setColour(platinum);
    g.fillRect(meter.getX() + 13, bottom + 55, 19.0f, 1.0f);
    label(g, "PEAK HOLD", {meter.getX() + 39, bottom + 46, 140, 19}, 14, steel, true);
    const auto clipText = analysis.overload == 3 ? "OVERLOAD L / R" : analysis.overload == 1 ? "OVERLOAD L"
                        : analysis.overload == 2 ? "OVERLOAD R" : analysis.validPeak() ? "NO OVERLOAD" : "--";
    label(g, clipText, {meter.getX() + 13, bottom + 69, 170, 19}, 14,
          analysis.overload != 0 ? amber : steel, true);
}
}
