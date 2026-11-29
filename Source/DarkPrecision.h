#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Oscillator.h"
#include "StratumFonts.h"

#include <array>
#include <cmath>


namespace dark
{
namespace theme
{
inline const juce::Colour obsidian { 0xff101316 }, graphite { 0xff1a2025 }, titanium { 0xff2b343d };
inline const juce::Colour mint { 0xff80e7c2 }, purple { 0xffa78bfa }, amber { 0xffe4ad65 };
inline const juce::Colour platinum { 0xffe8edf0 }, steel { 0xff8a9a9e };

inline const juce::Typeface::Ptr& face(bool numeric, bool bold = false)
{
    static const auto inter = juce::Typeface::createSystemTypefaceFor(StratumFonts::InterRegular_otf, StratumFonts::InterRegular_otfSize);
    static const auto strong = juce::Typeface::createSystemTypefaceFor(StratumFonts::InterSemiBold_otf, StratumFonts::InterSemiBold_otfSize);
    static const auto plex = juce::Typeface::createSystemTypefaceFor(StratumFonts::IBMPlexMonoRegular_ttf, StratumFonts::IBMPlexMonoRegular_ttfSize);
    if (numeric) return plex;
    return bold ? strong : inter;
}
inline juce::Font font(float size, bool numeric = false, bool bold = false)
{
    const auto& typeface = face(numeric, bold);
    if (typeface != nullptr)
        return juce::Font(juce::FontOptions(typeface).withHeight(size));
    return juce::Font(juce::FontOptions(numeric ? "Consolas" : "Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain));
}
}

class PrecisionLook final : public juce::LookAndFeel_V4
{
public:
    PrecisionLook()
    {
        setColour(juce::Slider::rotarySliderFillColourId, theme::mint);
        setColour(juce::Slider::textBoxTextColourId, theme::platinum);
        setColour(juce::Slider::textBoxBackgroundColourId, theme::obsidian);
        setColour(juce::Slider::textBoxOutlineColourId, theme::titanium);
        setColour(juce::ComboBox::backgroundColourId, theme::obsidian);
        setColour(juce::ComboBox::outlineColourId, theme::titanium.brighter(0.16f));
        setColour(juce::ComboBox::textColourId, theme::platinum);
        setColour(juce::ComboBox::arrowColourId, theme::mint);
        setColour(juce::PopupMenu::backgroundColourId, theme::graphite);
        setColour(juce::PopupMenu::textColourId, theme::platinum);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, theme::titanium);
        setColour(juce::PopupMenu::highlightedTextColourId, theme::mint);
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* label = LookAndFeel_V4::createSliderTextBox(slider);
        label->setFont(theme::font(13.0f, true));
        label->setName("digital readout");
        label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        label->setColour(juce::TextEditor::focusedOutlineColourId, theme::mint);
        return label;
    }

    void drawLabel(juce::Graphics& g, juce::Label& label) override
    {
        if (label.getName() != "digital readout")
        {
            LookAndFeel_V4::drawLabel(g, label);
            return;
        }
        const auto bounds = label.getLocalBounds().toFloat().reduced(0.5f);
        g.setGradientFill(juce::ColourGradient(theme::obsidian.darker(0.55f), bounds.getTopLeft(),
                                             theme::graphite, bounds.getBottomLeft(), false));
        g.fillRoundedRectangle(bounds, 3.0f);
        g.setColour(label.hasKeyboardFocus(true) ? theme::mint : theme::titanium);
        g.drawRoundedRectangle(bounds, 3.0f, 1.0f);
        if (!label.isBeingEdited())
        {
            g.setFont(label.getFont());
            g.setColour(theme::platinum);
            g.drawText(label.getText(), label.getLocalBounds(), juce::Justification::centred);
        }
    }

    juce::Font getTextButtonFont(juce::TextButton&, int height) override
    {
        return theme::font(juce::jlimit(11.0f, 14.0f, static_cast<float>(height) * 0.44f));
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                          float minimum, float maximum, juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, minimum, maximum, style, slider);
            return;
        }
        const auto start = static_cast<float>(x);
        const auto span = static_cast<float>(width);
        const auto baseline = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const auto halfHeight = 3.0f;
        const auto tint = slider.isEnabled() ? 1.0f : 0.45f;
        const auto colour = slider.findColour(juce::Slider::trackColourId).withMultipliedAlpha(tint);
        const auto rail = juce::Rectangle<float>(start, baseline - halfHeight, span, halfHeight * 2.0f);
        g.setColour(theme::obsidian);
        g.fillRoundedRectangle(rail, 2.0f);
        g.setColour(theme::titanium);
        g.drawRoundedRectangle(rail, 2.0f, 1.0f);
        const auto origin = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0
            ? start + span * static_cast<float>(slider.valueToProportionOfLength(0.0)) : start;
        const auto point = juce::jlimit(start, start + span, position);
        g.setColour(colour);
        g.fillRect(std::min(origin, point), baseline - 1.0f, std::abs(point - origin), 2.0f);
        g.setColour(theme::platinum.withAlpha(tint * 0.80f));
        g.fillRoundedRectangle(point - 2.0f, baseline - 6.0f, 4.0f, 12.0f, 1.0f);
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override { return theme::font(15.0f); }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                          float first, float last, juce::Slider& slider) override
    {
        const auto centre = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).getCentre();
        const auto r = std::min(28.0f, static_cast<float>(std::min(width, height)) * 0.37f);
        const auto square = [&](float radius)
        {
            return juce::Rectangle<float>().withSizeKeepingCentre(radius * 2, radius * 2).withCentre(centre);
        };
        const auto point = [&](float angle, float radius)
        {
            return centre + juce::Point<float>(std::sin(angle) * radius, -std::cos(angle) * radius);
        };
        const auto arc = [&](float radius, float start, float end, juce::Colour colour, float thickness)
        {
            if (end <= start)
                return;
            juce::Path path;
            path.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start, end, true);
            g.setColour(colour);
            g.strokePath(path, juce::PathStrokeType(thickness, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        };

        const auto active = slider.isMouseOverOrDragging();
        const auto angle = first + (last - first) * position;
        g.setColour(theme::obsidian.darker(0.35f));
        g.fillEllipse(square(r + 5.0f));
        g.setColour(theme::titanium);
        g.drawEllipse(square(r + 7.0f), 1.0f);
        const auto interval = slider.getInterval();
        const auto steps = interval > 0.0 ? juce::roundToInt((slider.getMaximum() - slider.getMinimum()) / interval) : 0;
        const auto detents = steps > 1 && steps <= 24 ? steps : 20;
        for (int tick = 0; tick <= detents; ++tick)
        {
            const auto mark = first + (last - first) * static_cast<float>(tick) / static_cast<float>(detents);
            g.setColour(tick % 5 == 0 ? theme::steel : theme::titanium.brighter(0.26f));
            g.drawLine({ point(mark, r + 6.0f), point(mark, r + (tick % 5 == 0 ? 9.0f : 7.5f)) }, 1.0f);
        }
        arc(r + 3.0f, first, last, theme::titanium.brighter(0.08f), 2.8f);
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto origin = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0
            ? first + (last - first) * static_cast<float>(slider.valueToProportionOfLength(0.0)) : first;
        arc(r + 3.0f, std::min(angle, origin), std::max(angle, origin), active ? accent.brighter(0.2f) : accent, 2.8f);
        if (origin != first)
        {
            g.setColour(theme::steel);
            g.drawLine({ point(origin, r + 5.0f), point(origin, r + 9.0f) }, 1.4f);
        }
        g.setColour(juce::Colours::black.withAlpha(0.75f));
        g.fillEllipse(square(r - 1.0f).translated(0, 2));
        auto cap = square(r - 3.0f);
        g.setGradientFill(juce::ColourGradient(theme::titanium.brighter(0.38f), cap.getTopLeft(),
                                             theme::obsidian, cap.getBottomRight(), false));
        g.fillEllipse(cap);
        g.setColour(theme::steel.withAlpha(active ? 0.62f : 0.34f));
        g.drawEllipse(cap, 1.0f);
        g.setColour(theme::graphite.brighter(0.12f));
        g.drawEllipse(cap.reduced(4.0f), 1.0f);
        g.setColour(theme::obsidian.withAlpha(0.6f));
        g.drawEllipse(cap.reduced(6.0f), 0.6f);
        g.setColour(theme::platinum);
        g.drawLine({ point(angle, r * 0.38f), point(angle, r * 0.77f) }, 2.0f);
        const auto& props = slider.getProperties();
        const auto marker = [&](const char* key)
        {
            const auto value = juce::jlimit(slider.getMinimum(), slider.getMaximum(), static_cast<double>(props[key]));
            return first + (last - first) * static_cast<float>(slider.valueToProportionOfLength(value));
        };
        if (props.contains("modMin"))
            arc(r + 8, marker("modMin"), marker("modMax"), theme::purple.withAlpha(0.45f), 1.7f);
        if (props.contains("modNow"))
        {
            const auto p = point(marker("modNow"), r + 8);
            g.setColour(theme::purple);
            g.fillEllipse(p.x - 3, p.y - 3, 6, 6);
        }
    }
};

class WaveDisplay final : public juce::Component
{
public:
    void showWave(const OscillatorSettings& settings) { preview = settings; repaint(); }
    void paint(juce::Graphics& g) override
    {
        const auto outer = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(theme::obsidian.darker(0.26f));
        g.fillRoundedRectangle(outer, 4.0f);
        g.setColour(theme::titanium);
        g.drawRoundedRectangle(outer, 4.0f, 1.0f);
        auto area = outer.reduced(12.0f, 7.0f);
        g.setFont(theme::font(11.0f, true));
        g.setColour(theme::steel);
        g.drawText("RENDERER / 200 Hz", area.removeFromTop(15.0f), juce::Justification::centredLeft);
        auto footer = area.removeFromBottom(12.0f);
        g.drawText("0", footer, juce::Justification::centredLeft);
        g.drawText("360 deg", footer, juce::Justification::centredRight);
        const auto plot = area.reduced(4.0f, 8.0f);
        for (int i = 0; i <= 8; ++i)
        {
            const auto x = plot.getX() + plot.getWidth() * static_cast<float>(i) / 8.0f;
            g.setColour(theme::titanium.withAlpha(i % 2 == 0 ? 0.78f : 0.4f));
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        }
        for (int i = 0; i <= 4; ++i)
        {
            const auto y = plot.getY() + plot.getHeight() * static_cast<float>(i) / 4.0f;
            g.setColour(theme::titanium.withAlpha(i == 2 ? 0.95f : 0.52f));
            g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        }
        Oscillator oscillator;
        auto settings = preview;
        settings.level = 1.0f;
        settings.octave = settings.semitone = settings.fineCents = 0;
        constexpr int points = 240;
        oscillator.start(48000.0, 48000.0 / points, settings);
        juce::Path trace;
        for (int i = 0; i <= points; ++i)
        {
            const auto px = plot.getX() + plot.getWidth() * static_cast<float>(i) / points;
            const auto py = plot.getCentreY() - oscillator.nextSample() * (plot.getHeight() * 0.40f);
            if (i == 0) trace.startNewSubPath(px, py);
            else trace.lineTo(px, py);
        }
        auto silhouette = trace;
        silhouette.lineTo(plot.getRight(), plot.getBottom());
        silhouette.lineTo(plot.getX(), plot.getBottom());
        silhouette.closeSubPath();
        g.setGradientFill(juce::ColourGradient(theme::mint.withAlpha(0.15f), plot.getX(), plot.getY(),
                              theme::mint.withAlpha(0.012f), plot.getX(), plot.getBottom(), false));
        g.fillPath(silhouette);
        g.setColour(theme::mint.withAlpha(0.08f));
        g.strokePath(trace, juce::PathStrokeType(6.0f));
        g.setColour(theme::mint);
        g.strokePath(trace, juce::PathStrokeType(1.8f));
    }

private:
    OscillatorSettings preview;
};

using juce::Rectangle;

inline void print(juce::Graphics& g, const juce::String& text, Rectangle<int> area, float size,
           juce::Colour colour = theme::platinum, bool numeric = false,
           juce::Justification alignment = juce::Justification::centredLeft)
{
    g.setFont(theme::font(size, numeric, !numeric && size >= 14.0f));
    g.setColour(colour);
    g.drawText(text, area, alignment);
}

inline void plate(juce::Graphics& g, Rectangle<float> bounds)
{
    bounds = bounds.reduced(0.5f);
    g.setGradientFill(juce::ColourGradient(theme::graphite.brighter(0.13f), bounds.getTopLeft(),
                                           theme::graphite.darker(0.27f), bounds.getBottomRight(), false));
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(theme::titanium);
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    g.setColour(theme::steel.withAlpha(0.22f));
    g.drawHorizontalLine(juce::roundToInt(bounds.getY() + 2), bounds.getX() + 5, bounds.getRight() - 5);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawHorizontalLine(juce::roundToInt(bounds.getBottom() - 1), bounds.getX() + 5, bounds.getRight() - 5);
}

class PrecisionSlider final : public juce::Slider
{
public:
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::returnKey)
        {
            showTextBox();
            return true;
        }
        return juce::Slider::keyPressed(key);
    }
};

}
