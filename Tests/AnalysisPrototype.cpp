#include "DarkPrecision.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <chrono>
#include <iostream>
#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
using namespace dark::theme;
using Bounds = juce::Rectangle<float>;

void label(juce::Graphics& g, juce::String text, Bounds area, float size = 14.0f,
           juce::Colour colour = platinum, bool numeric = false,
           juce::Justification align = juce::Justification::centredLeft)
{
    g.setFont(font(size, numeric));
    g.setColour(colour);
    g.drawText(text, area, align);
}

void panel(juce::Graphics& g, Bounds area, juce::Colour surface)
{
    g.setGradientFill(juce::ColourGradient(surface.brighter(0.16f), area.getTopLeft(),
                                             surface, area.getBottomLeft(), false));
    g.fillRoundedRectangle(area, 4.0f);
    g.setColour(titanium);
    g.drawRoundedRectangle(area, 4.0f, 1.0f);
}

class LivePrototype final : public juce::Component
{
public:
    explicit LivePrototype(bool stacked) : wide(stacked) {}

    void paint(juce::Graphics& g) override
    {
        panel(g, { 24, 63, 115, 33 }, graphite);
        label(g, "Synthesis", { 24, 63, 115, 33 }, 14, platinum, false, juce::Justification::centred);
        panel(g, { 364, 62, 80, 34 }, graphite);
        label(g, "Live", { 364, 62, 80, 34 }, 15, mint, false, juce::Justification::centred);
        panel(g, { 600, 62, 236, 34 }, obsidian);
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = 612.0f + 112.0f * static_cast<float>(ch);
            label(g, ch == 0 ? "L" : "R", { x, 64, 12, 30 }, 13, mint, true);
            label(g, ch == 0 ? "-8.2" : "-9.1", { x + 64, 64, 40, 30 }, 14, platinum, true);
            g.setColour(titanium);
            g.fillRect(x + 18, 76.0f, 40.0f, 6.0f);
            g.setColour(mint);
            g.fillRect(x + 18, 76.0f, ch == 0 ? 33.0f : 29.0f, 6.0f);
        }
        g.setColour(obsidian);
        g.fillRect(23, 249, 1074, 463);
        label(g, "FINAL OUTPUT / POST-CEILING", { 24, 250, 492, 29 }, 18);
        label(g, wide ? "OPTION B  /  ILLUSTRATIVE SIGNAL" : "OPTION A  /  ILLUSTRATIVE SIGNAL",
              { 580, 250, 516, 29 }, 14, steel, true, juce::Justification::centredRight);

        if (wide)
        {
            graph(g, { 24, 283, 868, 207 }, true);
            graph(g, { 24, 500, 868, 207 }, false);
        }
        else
        {
            graph(g, { 24, 283, 429, 424 }, true);
            graph(g, { 463, 283, 429, 424 }, false);
        }
        meters(g, { 902, 283, 194, 424 });
    }

private:
    void graph(juce::Graphics& g, Bounds area, bool scope)
    {
        panel(g, area, graphite);
        auto title = area.reduced(13.0f, 7.0f).removeFromTop(24.0f);
        label(g, scope ? "OSCILLOSCOPE" : "SPECTRUM", title, 16);
        label(g, scope ? "L / R  |  20 ms" : "STEREO POWER  |  4096",
              title, 13, steel, true, juce::Justification::centredRight);
        auto plot = area.withTrimmedTop(43).withTrimmedBottom(38).withTrimmedLeft(56).withTrimmedRight(23);
        panel(g, plot, obsidian);
        const auto height = plot.getHeight();
        const auto width = plot.getWidth();
        const auto xAxis = [&](float hz) { return plot.getX() + width * std::log(hz / 20.0f) / std::log(1000.0f); };
        for (int tick = 0; tick <= 4; ++tick)
        {
            const auto y = plot.getY() + height * static_cast<float>(tick) / 4.0f;
            g.setColour(titanium);
            g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
            const auto value = scope ? juce::String(1.0 - tick * 0.5, 1) : juce::String(-25 * tick);
            label(g, value, { area.getX() + 4, y - 8, 45, 16 }, 15, steel, true, juce::Justification::centredRight);
        }
        const std::array<float, 7> hz { 20, 50, 100, 500, 1000, 5000, 20000 };
        const std::array<const char*, 7> names { "20", "50", "100", "500", "1k", "5k", "20k" };
        for (size_t i = 0; i < (scope ? 5u : hz.size()); ++i)
        {
            const auto x = scope ? plot.getX() + width * static_cast<float>(i) / 4.0f : xAxis(hz[i]);
            g.setColour(titanium);
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
            label(g, scope ? juce::String(5 * static_cast<int>(i)) : juce::String(names[i]),
                  { x - 20, plot.getBottom() + 3, 40, 18 }, 15, platinum, true, juce::Justification::centred);
        }
        label(g, scope ? "ms" : "Hz", { area.getX() + 13, plot.getBottom() + 3, 30, 18 }, 14, steel, true);
        if (!scope) label(g, "dBFS", { area.getX() + 5, plot.getY() + 12, 49, 18 }, 13, steel, true);
        for (int ch = 0; ch < (scope ? 2 : 1); ++ch)
        {
            juce::Path trace;
            for (int i = 0; i <= 360; ++i)
            {
                const auto t = static_cast<float>(i) / 360.0f;
                const auto phase = t * juce::MathConstants<float>::twoPi;
                const auto shift = ch == 0 ? 0.0f : 0.65f;
                const auto value = scope ? 0.5f - 0.23f * std::sin(phase * 3 + shift) - 0.07f * std::sin(phase * 9 + shift)
                    : juce::jlimit(0.1f, 0.96f, 0.29f + 0.67f * t + 0.065f * std::sin(phase * 18)
                        - 0.32f * std::exp(-std::pow((t - 0.32f) / 0.037f, 2.0f))
                        - 0.21f * std::exp(-std::pow((t - 0.48f) / 0.026f, 2.0f)));
                const auto x = plot.getX() + t * width;
                const auto y = plot.getY() + value * height;
                if (i == 0) trace.startNewSubPath(x, y); else trace.lineTo(x, y);
            }
            if (!scope)
            {
                auto fill = trace;
                fill.lineTo(plot.getBottomRight());
                fill.lineTo(plot.getBottomLeft());
                fill.closeSubPath();
                g.setGradientFill(juce::ColourGradient(mint.withAlpha(0.20f), plot.getTopLeft(),
                                                       mint.withAlpha(0.025f), plot.getBottomLeft(), false));
                g.fillPath(fill);
            }
            const auto colour = ch == 0 ? mint : juce::Colour(0xff78b8bb);
            g.setColour(colour);
            g.strokePath(trace, juce::PathStrokeType(1.7f));
            if (scope)
                label(g, ch == 0 ? "L" : "R", { plot.getRight() - 50 + 20.0f * static_cast<float>(ch),
                                                plot.getY() + 9, 16, 20 }, 16, colour, true);
        }
    }

    void meters(juce::Graphics& g, Bounds area)
    {
        panel(g, area, graphite);
        label(g, "OUTPUT LEVEL", area.reduced(13, 7).removeFromTop(24), 16);
        label(g, "SAMPLE PEAK / RMS", area.withTrimmedLeft(13).withTrimmedTop(33).removeFromTop(23), 14, steel, true);
        for (int tick = 0; tick < 5; ++tick)
        {
            const auto y = area.getY() + 94.0f + static_cast<float>(tick) * 48.0f;
            label(g, juce::String(-15 * tick), { area.getX() + 13, y - 8, 35, 16 }, 14, steel, true);
            g.setColour(titanium);
            g.drawHorizontalLine(juce::roundToInt(y), area.getX() + 42, area.getRight() - 20);
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = area.getX() + 53.0f + static_cast<float>(ch) * 69.0f;
            const auto fill = 140.0f - 12.0f * static_cast<float>(ch);
            label(g, ch == 0 ? "L" : "R", { x, area.getY() + 65, 45, 22 }, 16, mint, true, juce::Justification::centred);
            panel(g, { x + 7, area.getY() + 94, 30, 193 }, obsidian);
            g.setColour(mint.withAlpha(0.4f));
            g.fillRect(x + 13, area.getY() + 287 - fill, 18.0f, fill);
            g.setColour(mint);
            g.fillRect(x + 11, area.getY() + 122 + 5.0f * static_cast<float>(ch), 22.0f, 2.0f);
            g.setColour(platinum);
            g.fillRect(x + 11, area.getY() + 113 + 5.0f * static_cast<float>(ch), 22.0f, 2.0f);
            label(g, ch == 0 ? "-8.2" : "-9.1", { x - 3, area.getY() + 299, 52, 20 }, 16, mint, true, juce::Justification::centred);
            label(g, ch == 0 ? "-16.2" : "-19.2", { x - 4, area.getY() + 321, 54, 20 }, 15, platinum, true, juce::Justification::centred);
        }
        label(g, "dBFS  |  HOLD MARK", { area.getX() + 13, area.getY() + 361, 160, 20 }, 14, steel, true);
        label(g, "OVERLOAD  OFF", { area.getX() + 13, area.getY() + 384, 160, 20 }, 14, steel, true);
    }
    const bool wide;
};
}

int renderAnalysisPrototypes(const juce::File& directory)
{
    if (!directory.createDirectory()) return 2;
    auto processor = std::make_unique<StratumProcessor>();
    StratumEditor editor(*processor, directory.getNonexistentChildFile("prototype-presets", ""));
    editor.setVisible(true);
    for (const bool stacked : { false, true })
    {
        LivePrototype overlay(stacked);
        overlay.setSize(1120, 740);
        editor.addAndMakeVisible(overlay);
        for (const int percent : { 75, 100, 140 })
        {
            editor.setSize(1120 * percent / 100, 740 * percent / 100);
            overlay.setTransform(juce::AffineTransform::scale(static_cast<float>(percent) / 100.0f));
            using Clock = std::chrono::steady_clock;
            std::array<double, 20> timings {};
            juce::Image image;
            for (auto& timing : timings)
            {
                const auto start = Clock::now();
                image = editor.createComponentSnapshot(editor.getLocalBounds());
                timing = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            }
            std::sort(timings.begin(), timings.end());
            std::cout << "Prototype " << (stacked ? "B " : "A ") << percent
                      << "% snapshot median/p95 " << timings[10] << '/' << timings[18] << " ms\n";
            auto path = directory.getChildFile(juce::String("Live-") + (stacked ? "B-" : "A-") + juce::String(percent) + ".png");
            if (path.existsAsFile() && !path.deleteFile()) return 1;
            auto file = path.createOutputStream();
            juce::PNGImageFormat png;
            if (file == nullptr || !png.writeImageToStream(image, *file))
                return 1;
        }
    }
    return 0;
}
