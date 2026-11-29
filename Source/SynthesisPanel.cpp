#include "SynthesisPanel.h"
#include "FilterPreview.h"
#include "DarkPrecision.h"
#include "ExpandedChoice.h"

namespace
{
using namespace dark;
class KnobBank final : public juce::Component
{
public:
    KnobBank(Parameters& parameters, std::initializer_list<std::pair<const char*, const char*>> specs, int readoutWidth)
    {
        for (const auto& [name, id] : specs)
        {
            auto& slider = *knobs.emplace_back(std::make_unique<PrecisionSlider>());
            auto* parameter = parameters.state.getParameter(id);
            jassert(parameter != nullptr);
            names.add(name);
            slider.setName(id);
            slider.setTitle(parameter->getName(128));
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, readoutWidth, 21);
            slider.setWantsKeyboardFocus(true);
            addAndMakeVisible(slider);
            attachments.emplace_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                parameters.state, id, slider));
            slider.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));
            auto units = parameter->getLabel();
            const juce::String caption(name);
            if (caption == "Octave") units = "oct";
            if (caption == "Semitone") units = "st";
            if (units == "cents") units = "ct";
            const auto precision = units == "Q" ? 3 : units == "oct" ? (caption == "Octave" ? 0 : 2)
                                : units == "Hz" || units == "ms" || units == "%" ? 1 : 0;
            slider.textFromValueFunction = [units, precision](double value)
            {
                auto text = juce::String(value, precision);
                if (text.containsChar('.'))
                    text = text.trimCharactersAtEnd("0").trimCharactersAtEnd(".");
                return text + (units.isEmpty() ? juce::String() : units == "%" ? units : " " + units);
            };
            slider.updateText();
        }
    }

    juce::Slider& operator[](size_t index) { return *knobs[index]; }

    void resized() override
    {
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds(column(i).withTrimmedTop(15).reduced(2, 0));
    }

    void paint(juce::Graphics& g) override
    {
        for (size_t i = 0; i < knobs.size(); ++i)
            print(g, names[static_cast<int>(i)], column(i).withHeight(14), 11.25f,
                  theme::steel, false, juce::Justification::centred);
    }

private:
    Rectangle<int> column(size_t index) const
    {
        const auto width = getWidth() / static_cast<int>(knobs.size());
        return { static_cast<int>(index) * width, 0, width, getHeight() };
    }
    std::vector<std::unique_ptr<juce::Slider>> knobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    juce::StringArray names;
};

void bindSelector(juce::ComboBox& selector, Parameters& parameters, const char* id)
{
    auto* parameter = static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(id));
    selector.setName(id);
    selector.setTitle(parameter->getName(128));
    selector.addItemList(parameter->choices, 1);
}

void marks(juce::Slider& slider, double low, double high, std::optional<double> current)
{
    auto& props = slider.getProperties();
    const bool changedLow = high > low ? props.set("modMin", low) : props.remove("modMin");
    const bool changedHigh = high > low ? props.set("modMax", high) : props.remove("modMax");
    const bool changedCurrent = current ? props.set("modNow", *current) : props.remove("modNow");
    if (changedLow || changedHigh || changedCurrent) slider.repaint();
}

class Module : public juce::Component
{
public:
    explicit Module(const char* name) : title(name) {}
    void showAssignment(bool assigned, float value, const char* unit)
    {
        const auto next = assigned ? "MOD max " + juce::String(value, 1) + unit : juce::String();
        if (next != badge) { badge = next; repaint(); }
    }
    void paint(juce::Graphics& g) override
    {
        plate(g, getLocalBounds().toFloat());
        g.setColour(theme::mint);
        g.fillRect(13, 13, 2, 14);
        print(g, title, { 21, 7, getWidth() - 38, 24 }, 15.0f);
        print(g, badge, { getWidth() - 220, 7, 102, 24 }, 10.0f, theme::purple, true, juce::Justification::centredRight);
    }

private:
    const juce::String title;
    juce::String badge;
};

class OscillatorModule final : public Module
{
public:
    OscillatorModule(Parameters& parameters, const char* title, size_t index)
        : Module(title), state(parameters), oscillator(index),
          controls(parameters, { { "Octave", Parameters::id(index, Parameters::octave) },
                                 { "Semitone", Parameters::id(index, Parameters::semitone) },
                                 { "Fine tune", Parameters::id(index, Parameters::fine) },
                                 { "Level", Parameters::id(index, Parameters::level) } }, 61)
    {
        auto& legacy = *static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(Parameters::id(index, Parameters::waveform)));
        auto& expanded = *static_cast<juce::AudioParameterChoice*>(parameters.state.getParameter(Parameters::id(index, Parameters::expandedWave)));
        selector.setName(Parameters::id(index, Parameters::waveform));
        selectorBinding = std::make_unique<ExpandedChoice>(selector, legacy, expanded);
        selectorBinding->onChanged = [this] { refreshShape(); };
        for (size_t i = 0; i < shape.size(); ++i)
        {
            auto& slider = shape[i];
            const auto* id = Parameters::id(index, static_cast<Parameters::ExpandedControl>(i + 1));
            auto& parameter = *parameters.state.getParameter(id);
            slider.setName(id);
            slider.setTitle(parameter.getName(64));
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 63, 21);
            slider.setDoubleClickReturnValue(true, parameter.convertFrom0to1(parameter.getDefaultValue()));
            addChildComponent(slider);
            shapeBindings[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters.state, id, slider);
            const auto suffix = i == 1 ? " x" : " %";
            slider.textFromValueFunction = [suffix, i](double value) { return juce::String(value, i == 1 ? 2 : 1) + suffix; };
            slider.updateText();
            slider.onValueChange = [this] { refreshShape(); };
        }
        addAndMakeVisible(selector);
        addAndMakeVisible(display);
        addAndMakeVisible(controls);
        refreshShape();
    }

    void resized() override
    {
        selector.setBounds(getWidth() - 143, 8, 129, 23);
        display.setBounds(13, 38, getWidth() - 26, 81);
        for (auto& slider : shape) slider.setBounds(132, 118, 111, 37);
        controls.setBounds(12, 160, getWidth() - 24, getHeight() - 170);
    }

public:
    void telemetry(float range, float pwm, const oscira::VoiceReading* voice, size_t index)
    {
        const auto applied = voice != nullptr ? voice->pulseWidth[index] : -1.0f;
        const auto width = shape[0].getValue();
        marks(shape[0], width - pwm, width + pwm, applied >= 0 && pwm > 0 ? std::optional<double>(applied * 100) : std::nullopt);
        const auto shown = applied >= 0 && pwm > 0 ? "Voice " + juce::String(applied * 100, 1) + "%" : juce::String();
        if (pulseCaption != shown)
        {
            pulseCaption = shown;
            repaint(244, 120, getWidth() - 254, 32);
        }
        auto& knob = controls[1];
        const auto base = knob.getValue();
        const auto delta = voice ? 12.0 * std::log2(voice->matrixPitchRatio[index]) : 0.0;
        const bool active = voice && (range > 0 || delta != 0);
        marks(knob, base - range, base + range, active ? std::optional<double>(base + delta) : std::nullopt);
        const auto next = active ? juce::String(voice->pitchHz[index], 1) + " Hz / " + juce::String(delta, 1) + " st"
                                 : juce::String();
        if (caption != next) { caption = next; repaint(142, 40, getWidth() - 155, 22); }
    }

    void setLayerCount(int count)
    {
        if (layerCount == count) return;
        layerCount = count;
        repaint(getWidth() / 2 - 32, 103, 64, 16);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        if (layerCount > 1)
            print(g, "UNI " + juce::String(layerCount), {getWidth() / 2 - 32, 103, 64, 16}, 10,
                  theme::mint, true, juce::Justification::centred);
        print(g, caption, {142, 41, getWidth() - 161, 18}, 13, theme::purple, true, juce::Justification::centredRight);
        constexpr std::array<const char*, 4> labels {"Shape unavailable", "Pulse width", "Fold drive", "Organ blend"};
        print(g, labels[static_cast<size_t>(selected)], {20, 119, 116, 37}, 14,
              selected == ExpandedWave::legacy ? theme::steel : theme::platinum);
        if (selected == ExpandedWave::pulse)
            print(g, pulseCaption, {244, 120, getWidth() - 255, 32}, 13, theme::purple, true);
    }

private:
    void refreshShape()
    {
        const auto settings = state.read().oscillators[oscillator];
        for (size_t i = 0; i < shape.size(); ++i)
            shape[i].setVisible(static_cast<size_t>(settings.expanded) == i + 1);
        selected = settings.expanded;
        display.showWave(settings);
        repaint(13, 118, getWidth() - 26, 39);
    }

    Parameters& state;
    size_t oscillator;
    int layerCount = 1;
    ExpandedWave selected = ExpandedWave::legacy;
    juce::String caption, pulseCaption;
    juce::ComboBox selector;
    WaveDisplay display;
    KnobBank controls;
    std::array<PrecisionSlider, 3> shape;
    std::unique_ptr<ExpandedChoice> selectorBinding;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 3> shapeBindings;
};

// Graph backgrounds use the same recessed construction as oscillator displays.
Rectangle<float> plotArea(juce::Graphics& g, Rectangle<int> area)
{
    const auto outer = area.toFloat();
    g.setColour(theme::obsidian.darker(0.30f));
    g.fillRoundedRectangle(outer, 4.0f);
    g.setColour(theme::titanium);
    g.drawRoundedRectangle(outer.reduced(0.5f), 4.0f, 1.0f);
    auto plot = outer.reduced(12, 9);
    plot.removeFromBottom(12.0f);
    for (int i = 0; i <= 6; ++i)
    {
        g.setColour(theme::titanium.withAlpha(i % 2 == 0 ? 0.69f : 0.38f));
        const auto x = plot.getX() + plot.getWidth() * static_cast<float>(i) / 6.0f;
        g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
    }
    for (int row = 0; row <= 4; ++row)
    {
        g.setColour(theme::titanium.withAlpha(row == 1 ? 0.8f : 0.45f));
        const auto y = plot.getY() + plot.getHeight() * static_cast<float>(row) / 4.0f;
        g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
    }
    return plot;
}

class FilterModule final : public Module
{
public:
    explicit FilterModule(Parameters& parameters)
        : Module("Filter"),
          controls(parameters, { { "Cutoff", Parameters::id(Parameters::cutoff) },
                                 { "Resonance", Parameters::id(Parameters::resonance) },
                                 { "Env depth", Parameters::id(Parameters::filterDepth) } }, 78),
          cutoffGesture(*parameters.state.getParameter(Parameters::id(Parameters::cutoff)), [](float) {}),
          resonanceGesture(*parameters.state.getParameter(Parameters::id(Parameters::resonance)), [](float) {})
    {
        setName("filter.response");
        const auto* id = Parameters::id(Parameters::filterMode);
        bindSelector(selector, parameters, id);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters.state, id, selector);
        addAndMakeVisible(selector);
        addAndMakeVisible(controls);
        selector.onChange = [this] { update(); };
        for (size_t i = 0; i < 3; ++i)
            controls[i].onValueChange = [this] { update(); };
        update();
    }

    void setPreviewSampleRate(double rate)
    {
        if (rate > 0.0 && rate != previewRate)
        {
            previewRate = rate;
            update();
        }
    }

    void telemetry(float range, const oscira::VoiceReading* voice, double rate, bool available)
    {
        auto& knob = controls[0];
        const auto base = knob.getValue();
        const bool next = voice && !voice->filter.bypassed;
        const auto hz = next ? std::atan(voice->filter.coefficient) * rate / juce::MathConstants<double>::pi : 0.0;
        marks(knob, base * std::exp2(-range), base * std::exp2(range), next ? std::optional<double>(hz) : std::nullopt);
        auto label = next ? "Coefficient snapshot / " + juce::String(hz, 0) + " Hz"
                          : juce::String(voice ? "Bypass" : available ? "Idle" : "Waiting");
        if (next && (!effectiveVisible || rate != effectiveRate || coefficients.coefficient != voice->filter.coefficient
                     || coefficients.damping != voice->filter.damping || coefficients.mix != voice->filter.mix))
        {
            effectiveRate = rate;
            coefficients = voice->filter;
            for (size_t i = 0; i < effective.size(); ++i)
            {
                const auto frequency = 20.0 * std::pow(std::min(20000.0, rate * 0.45) / 20.0,
                                                        static_cast<double>(i) / (effective.size() - 1));
                effective[i] = juce::Decibels::gainToDecibels(static_cast<float>(effectiveFilterPreviewGain(frequency, rate, coefficients)), -80.0f);
            }
            repaint(13, 38, getWidth() - 26, 111);
        }
        if (effectiveVisible != next || effectiveLabel != label)
        {
            effectiveVisible = next;
            effectiveLabel = label;
            repaint(13, 38, getWidth() - 26, 111);
        }
    }

    ~FilterModule() override { finishGesture(); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!graph().contains(event.getPosition()) || !event.mods.isLeftButtonDown())
            return;
        dragging = true;
        cutoffGesture.beginGesture();
        resonanceGesture.beginGesture();
        mouseDrag(event);
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!dragging) return;
        const auto area = graph();
        const auto x = juce::jlimit(0.0f, 1.0f, (event.position.x - static_cast<float>(area.getX())) / static_cast<float>(area.getWidth()));
        const auto y = juce::jlimit(0.0f, 1.0f, (event.position.y - static_cast<float>(area.getY())) / static_cast<float>(area.getHeight()));
        cutoffGesture.setValueAsPartOfGesture(20.0f * std::pow(maxFrequency() / 20.0f, x));
        resonanceGesture.setValueAsPartOfGesture(0.5f + 7.5f * (1.0f - y));
    }

    void mouseUp(const juce::MouseEvent&) override { finishGesture(); }

    void resized() override
    {
        selector.setBounds(getWidth() - 111, 8, 97, 23);
        controls.setBounds(12, 160, getWidth() - 24, getHeight() - 170);
    }

    void paint(juce::Graphics& g) override
    {
        Module::paint(g);
        const auto area = Rectangle<int>(13, 38, getWidth() - 26, 111);
        const auto plot = plotArea(g, area);
        juce::Path trace;
        for (size_t i = 0; i < spectrum.size(); ++i)
        {
            const auto x = plot.getX() + plot.getWidth() * static_cast<float>(i) / static_cast<float>(spectrum.size() - 1);
            const auto y = plot.getY() + plot.getHeight() * juce::jlimit(0.0f, 1.0f, (12.0f - spectrum[i]) / 60.0f);
            if (i == 0) trace.startNewSubPath(x, y);
            else trace.lineTo(x, y);
        }
        g.setColour(theme::mint);
        g.strokePath(trace, juce::PathStrokeType(1.7f));
        if (effectiveVisible)
        {
            juce::Path overlay;
            for (size_t i = 0; i < effective.size(); ++i)
            {
                const auto x = plot.getX() + plot.getWidth() * static_cast<float>(i) / static_cast<float>(effective.size() - 1);
                const auto y = plot.getY() + plot.getHeight() * juce::jlimit(0.0f, 1.0f, (12.0f - effective[i]) / 60.0f);
                if (i == 0) overlay.startNewSubPath(x, y); else overlay.lineTo(x, y);
            }
            g.setColour(theme::purple);
            g.strokePath(overlay, juce::PathStrokeType(1.5f));
        }
        print(g, effectiveLabel, {25, 42, getWidth() - 51, 19}, 12, effectiveVisible ? theme::purple : theme::steel,
              true, juce::Justification::centredRight);
        const auto cutoff = static_cast<float>(controlsValue);
        const auto ratio = juce::jlimit(0.0f, 1.0f, std::log(cutoff / 20.0f) / std::log(maxFrequency() / 20.0f));
        g.setColour(theme::mint.withAlpha(0.40f));
        g.drawVerticalLine(juce::roundToInt(plot.getX() + plot.getWidth() * ratio), plot.getY(), plot.getBottom());
        const auto q = static_cast<float>(controls[1].getValue());
        const auto handleY = plot.getBottom() - plot.getHeight() * (q - 0.5f) / 7.5f;
        g.setColour(theme::mint);
        g.fillEllipse(plot.getX() + plot.getWidth() * ratio - 3.0f, handleY - 3.0f, 6.0f, 6.0f);
        print(g, juce::String(rateForGraph() / 1000.0, std::fmod(rateForGraph(), 1000.0) == 0.0 ? 0 : 1) + (previewRate > 0.0 ? " kHz" : " kHz preview"), { getWidth() / 2 - 55, 130, 110, 15 }, 10.0f, theme::steel, true, juce::Justification::centred);
        print(g, "20 Hz", { 23, 130, 77, 15 }, 10.0f, theme::steel, true);
        print(g, juce::String(maxFrequency() / 1000.0f, maxFrequency() == 20000.0f ? 0 : 1) + " kHz", { getWidth() - 102, 130, 78, 15 }, 10.0f,
              theme::steel, true, juce::Justification::centredRight);
    }

private:
    Rectangle<int> graph() const { return { 25, 47, getWidth() - 50, 81 }; }
    void finishGesture()
    {
        if (!dragging) return;
        dragging = false;
        cutoffGesture.endGesture();
        resonanceGesture.endGesture();
    }
    void update()
    {
        controlsValue = static_cast<float>(controls[0].getValue());
        const FilterSettings settings { static_cast<FilterMode>(juce::jmax(0, selector.getSelectedId() - 1)),
                                        controlsValue, static_cast<float>(controls[1].getValue()), 0.0f };
        for (size_t i = 0; i < spectrum.size(); ++i)
        {
            const auto hz = 20.0 * std::pow(maxFrequency() / 20.0, static_cast<double>(i) / (spectrum.size() - 1));
            spectrum[i] = juce::Decibels::gainToDecibels(static_cast<float>(filterPreviewGain(hz, rateForGraph(), settings)), -80.0f);
        }
        repaint();
    }
    juce::ComboBox selector;
    KnobBank controls;
    juce::ParameterAttachment cutoffGesture, resonanceGesture;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    bool dragging = false;
    std::array<float, 130> spectrum {}, effective {};
    oscira::FilterReading coefficients;
    double effectiveRate = 0;
    bool effectiveVisible = false;
    juce::String effectiveLabel;
    float controlsValue = 1850;
    double previewRate = 0.0;
    double rateForGraph() const { return previewRate > 0.0 ? previewRate : 48000.0; }
    float maxFrequency() const { return juce::jlimit(21.0f, 20000.0f, static_cast<float>(0.45 * rateForGraph())); }
};
class EnvelopeModule final : public Module
{
public:
    EnvelopeModule(Parameters& parameters, const char* title, bool amplitude)
        : Module(title), isAmplitude(amplitude),
          controls(parameters, { { "Attack", Parameters::id(amplitude ? Parameters::ampAttack : Parameters::filterAttack) },
                                 { "Decay", Parameters::id(amplitude ? Parameters::ampDecay : Parameters::filterDecay) },
                                 { "Sustain", Parameters::id(amplitude ? Parameters::ampSustain : Parameters::filterSustain) },
                                 { "Release", Parameters::id(amplitude ? Parameters::ampRelease : Parameters::filterRelease) } }, 61)
    {
        addAndMakeVisible(controls);
        for (size_t i = 0; i < 4; ++i)
            controls[i].onValueChange = [this] { repaint(); };
    }

    void resized() override { controls.setBounds(graphWidth(), 37, getWidth() - graphWidth() - 10, 85); }

    void telemetry(const oscira::VoiceReading* voice, bool available, float range)
    {
        const auto reading = !voice ? oscira::EnvelopeReading {} : isAmplitude ? voice->amp : voice->filterEnvelope;
        const auto next = voice ? juce::MidiMessage::getMidiNoteName(voice->note, true, true, 4) + " / MIDI "
                                + juce::String(voice->note) : juce::String(available ? "Idle" : "Waiting");
        const auto gain = voice ? voice->matrixGain : -1.0f;
        if (live.stage == reading.stage && live.value == reading.value && live.remaining == reading.remaining
            && live.duration == reading.duration && live.start == reading.start && note == next
            && matrixGain == gain && matrixRange == range) return;
        live = reading;
        note = next;
        matrixGain = gain;
        matrixRange = range;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        Module::paint(g);
        const auto plot = plotArea(g, { 13, 38, graphWidth() - 24, 80 });
        EnvelopeSettings settings { value(0), value(1), value(2) / 100.0f, value(3) };
        Envelope envelope;
        constexpr int rate = 1000;
        envelope.start(rate, settings);
        const auto hold = static_cast<int>(settings.attackMs + settings.decayMs + 160.0f);
        const auto total = hold + static_cast<int>(settings.releaseMs);
        juce::Path trace;
        trace.startNewSubPath(plot.getX(), plot.getBottom());
        int sample = 0;
        float level = 0.0f;
        for (int point = 1; point <= 180; ++point)
        {
            const auto goal = point * total / 180;
            while (sample < goal)
            {
                if (sample == hold)
                    envelope.release();
                level = envelope.nextSample();
                ++sample;
            }
            trace.lineTo(plot.getX() + plot.getWidth() * static_cast<float>(point) / 180.0f,
                         plot.getBottom() - plot.getHeight() * level * 0.90f);
        }
        g.setColour(theme::mint);
        g.strokePath(trace, juce::PathStrokeType(1.65f));
        constexpr std::array<const char*, 5> stages {"Idle", "Attack", "Decay", "Sustain", "Release"};
        const auto stage = static_cast<size_t>(live.stage);
        if (stage != 0)
        {
            const std::array<float, 5> starts {0, 0, settings.attackMs, settings.attackMs + settings.decayMs, static_cast<float>(hold)};
            const std::array<float, 5> widths {0, settings.attackMs, settings.decayMs, 160.0f, settings.releaseMs};
            const auto progress = live.duration > 0 ? 1.0f - static_cast<float>(live.remaining) / static_cast<float>(live.duration) : 1.0f;
            const auto x = plot.getX() + plot.getWidth() * (starts[stage] + widths[stage] * progress) / static_cast<float>(total);
            const auto y = [&](float v) { return plot.getBottom() - plot.getHeight() * v * 0.90f; };
            g.setColour(theme::purple.withAlpha(0.45f));
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
            if (live.stage == oscira::EnvelopeReading::Stage::release)
                g.drawLine(plot.getX() + plot.getWidth() * static_cast<float>(hold) / static_cast<float>(total),
                           y(live.start), plot.getRight(), y(live.target), 1.2f);
            g.setColour(theme::purple);
            g.fillEllipse(x - 3, y(live.value) - 3, 6, 6);
        }
        const auto caption = stage == 0 ? note : note + " / " + stages[stage] + " " + juce::String(live.value, 2);
        print(g, caption, {getWidth() / 2 - 28, 7, getWidth() / 2 + 12, 24},
              13, stage != 0 ? theme::purple : theme::steel, true, juce::Justification::centredRight);
        if (isAmplitude && (matrixRange > 0 || (matrixGain >= 0 && matrixGain != 1)))
        {
            const auto angle = [](float gain) { return (gain - 1.0f) * juce::MathConstants<float>::halfPi; };
            juce::Path arc;
            arc.addCentredArc(30, 128, 8, 8, 0, angle(std::max(0.0f, 1 - matrixRange)), angle(std::min(2.0f, 1 + matrixRange)), true);
            g.setColour(theme::purple.withAlpha(0.44f));
            g.strokePath(arc, juce::PathStrokeType(1.5f));
            g.setColour(theme::purple);
            if (matrixGain >= 0)
                g.fillEllipse(28 + 8 * std::sin(angle(matrixGain)), 126 - 8 * std::cos(angle(matrixGain)), 4, 4);
            print(g, matrixGain >= 0 ? "Matrix gain x" + juce::String(matrixGain, 2) : "Matrix gain --",
                  {44, 117, 155, 17}, 12, theme::purple, true);
        }
        const auto releaseX = plot.getX() + plot.getWidth() * static_cast<float>(hold) / static_cast<float>(total);
        g.setColour(theme::steel.withAlpha(0.55f));
        g.drawVerticalLine(juce::roundToInt(releaseX), plot.getY(), plot.getBottom());
        print(g, "0 ms", { 23, 102, 48, 14 }, 10.0f, theme::steel, true);
        print(g, juce::String(total) + " ms", { graphWidth() - 81, 102, 60, 14 },
              10.0f, theme::steel, true, juce::Justification::centredRight);
    }

private:
    const bool isAmplitude;
    oscira::EnvelopeReading live;
    juce::String note;
    float matrixGain = -1, matrixRange = 0;
    int graphWidth() const { return getWidth() * 45 / 100; }
    float value(size_t index) { return static_cast<float>(controls[index].getValue()); }
    KnobBank controls;
};


}

namespace
{
class UnisonModule final : public Module
{
public:
    UnisonModule(Parameters& state, size_t index)
        : Module(index == 0 ? "Oscillator A Unison" : "Oscillator B Unison"),
          knobs(state, {{"Layers", Parameters::id(index, Parameters::unisonCount)},
                        {"Detune", Parameters::id(index, Parameters::unisonDetune)},
                        {"Spread", Parameters::id(index, Parameters::unisonSpread)},
                        {"Blend", Parameters::id(index, Parameters::unisonBlend)},
                        {"Start phase", Parameters::id(index, Parameters::unisonPhase)},
                        {"Phase random", Parameters::id(index, Parameters::unisonRandom)}}, 70)
    {
        addAndMakeVisible(knobs);
        for (size_t i = 0; i < 6; ++i)
            knobs[i].onValueChange = [this] { refresh(); };
        knobs[4].setTooltip("Starting phase applies to newly started notes and layers.");
        knobs[5].setTooltip("Phase randomisation applies to newly started notes and layers.");
        refresh();
    }

    void resized() override { knobs.setBounds(14, 118, getWidth() - 28, getHeight() - 133); }

    void paint(juce::Graphics& g) override
    {
        Module::paint(g);
        const auto area = plotArea(g, {14, 37, getWidth() - 28, 70});
        const auto count = juce::roundToInt(knobs[0].getValue());
        const auto detune = static_cast<float>(knobs[1].getValue());
        const auto spread = static_cast<float>(knobs[2].getValue() / 100);
        const auto blend = knobs[3].getValue();
        print(g, "CONFIGURED LAYER POSITIONS", {23, 39, 240, 15}, 10, theme::steel, true);
        print(g, count == 1 ? "SINGLE  /  UNISON INACTIVE" : blend == 0 ? "DRY ANCHOR ONLY" : "DETUNE / PAN",
              {getWidth() - 209, 39, 185, 15}, 10, theme::steel, true, juce::Justification::centredRight);
        g.setColour(theme::steel.withAlpha(0.45f));
        g.drawHorizontalLine(83, area.getX() + 15, area.getRight() - 15);
        g.drawVerticalLine(juce::roundToInt(area.getCentreX()), 61, 94);
        for (int i = 0; i < count; ++i)
        {
            const auto position = count == 1 ? 0.0f : 2.0f * i / (count - 1) - 1;
            const auto x = area.getCentreX() + position * spread * (area.getWidth() * 0.44f);
            const auto y = 82.0f - 12.0f * position * detune / 50.0f;
            g.setColour(theme::mint.withAlpha(count == 1 || blend > 0 ? 1.0f : 0.32f));
            g.fillEllipse(x - 3, y - 3, 6, 6);
            // At narrow spreads centre-aligned labels would obscure each other.
            if (count == 1 || spread > 0.35f || i == count - 1)
                print(g, juce::String(position * detune, 1) + " ct",
                      {juce::roundToInt(x) - 27, juce::roundToInt(y) - 18, 54, 13},
                      10, theme::steel, true, juce::Justification::centred);
        }
        print(g, "L", {22, 84, 22, 18}, 11, theme::steel, true);
        print(g, "R", {getWidth() - 36, 84, 20, 18}, 11, theme::steel, true);
    }

private:
    void refresh()
    {
        for (size_t i = 1; i < 6; ++i)
        {
            knobs[i].setEnabled(knobs[0].getValue() > 1);
            knobs[i].setAlpha(knobs[i].isEnabled() ? 1.0f : 0.45f);
        }
        repaint(14, 37, getWidth() - 28, 70);
    }
    KnobBank knobs;
};

class AuxiliaryModule final : public Module
{
public:
    AuxiliaryModule(Parameters& state, bool sub)
        : Module(sub ? "Sub Oscillator" : "Noise Generator"),
          controls(state, sub
              ? std::initializer_list<std::pair<const char*, const char*>> {{"Octave", Parameters::id(Parameters::subOctave)},
                                                                          {"Level", Parameters::id(Parameters::subLevel)}}
              : std::initializer_list<std::pair<const char*, const char*>> {{"Level", Parameters::id(Parameters::noiseLevel)}}, 76),
          level(controls[sub ? 1u : 0u])
    {
        const auto* id = Parameters::id(sub ? Parameters::subWaveform : Parameters::noiseType);
        bindSelector(selector, state, id);
        binding = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state.state, id, selector);
        addAndMakeVisible(controls);
        addAndMakeVisible(selector);
        level.onValueChange = [this] { repaint(14, 42, 250, 50); };
    }

    void paint(juce::Graphics& g) override
    {
        Module::paint(g);
        print(g, level.getValue() == 0 ? "MUTED" : "CENTRED  /  PRE-FILTER", {22, 43, 230, 25},
              13, level.getValue() == 0 ? theme::steel : theme::mint, true);
    }

    void resized() override
    {
        selector.setBounds(22, 74, 166, 27);
        controls.setBounds(219, 38, getWidth() - 243, getHeight() - 48);
    }

private:
    juce::ComboBox selector;
    KnobBank controls;
    juce::Slider& level;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> binding;
};
}

struct SynthesisPanel::Content
{
    explicit Content(Parameters& p) : parameters(p), a(p, "Oscillator A", 0), b(p, "Oscillator B", 1),
        filter(p), envelope(p, "Amplitude Envelope", true), filterEnvelope(p, "Filter Envelope", false),
        unisonA(p, 0), unisonB(p, 1), sub(p, true), noise(p, false) {}
    Parameters& parameters;
    juce::TextButton voice {"Voice"}, layers {"Layers"};
    bool showLayers = false;
    std::array<float, 6> ranges {};
    juce::String representative;
    OscillatorModule a, b;
    FilterModule filter;
    EnvelopeModule envelope, filterEnvelope;
    UnisonModule unisonA, unisonB;
    AuxiliaryModule sub, noise;
};

SynthesisPanel::SynthesisPanel(Parameters& p) : content(std::make_unique<Content>(p))
{
    for (auto* item : std::array<juce::Component*, 11>{ &content->a, &content->b, &content->filter,
            &content->envelope, &content->filterEnvelope, &content->unisonA, &content->unisonB,
            &content->sub, &content->noise, &content->voice, &content->layers })
        addChildComponent(item);
    content->voice.setVisible(true);
    content->layers.setVisible(true);
    const auto select = [this](bool layers)
    {
        content->showLayers = layers;
        content->voice.setToggleState(!layers, juce::dontSendNotification);
        content->layers.setToggleState(layers, juce::dontSendNotification);
        for (auto* tab : {&content->voice, &content->layers})
        {
            const bool selected = tab == (layers ? &content->layers : &content->voice);
            const auto colour = selected ? dark::theme::graphite.interpolatedWith(dark::theme::mint, 0.20f)
                                         : dark::theme::graphite;
            tab->setColour(juce::TextButton::buttonColourId, colour);
            tab->setColour(juce::TextButton::buttonOnColourId, colour);
            tab->setColour(juce::TextButton::textColourOnId, dark::theme::mint);
        }
        for (auto* item : std::array<juce::Component*, 5>{ &content->a, &content->b, &content->filter,
                                                         &content->envelope, &content->filterEnvelope })
            item->setVisible(!layers);
        for (auto* item : std::array<juce::Component*, 4>{ &content->unisonA, &content->unisonB, &content->sub, &content->noise })
            item->setVisible(layers);
        repaint();
    };
    content->voice.onClick = [select] { select(false); };
    content->layers.onClick = [select] { select(true); };
    select(false);
}
SynthesisPanel::~SynthesisPanel() = default;

void SynthesisPanel::resized()
{
    auto area = getLocalBounds();
    auto navigation = area.removeFromTop(27);
    content->voice.setBounds(navigation.removeFromLeft(88).withHeight(23));
    navigation.removeFromLeft(6);
    content->layers.setBounds(navigation.removeFromLeft(88).withHeight(23));
    auto layerArea = area;
    auto banks = layerArea.removeFromTop(246);
    const auto half = (banks.getWidth() - 12) / 2;
    content->unisonA.setBounds(banks.removeFromLeft(half));
    banks.removeFromLeft(12);
    content->unisonB.setBounds(banks);
    layerArea.removeFromTop(12);
    content->sub.setBounds(layerArea.removeFromLeft(half));
    layerArea.removeFromLeft(12);
    content->noise.setBounds(layerArea);
    auto upper = area.removeFromTop(255);
    const auto third = (upper.getWidth() - 24) / 3;
    content->a.setBounds(upper.removeFromLeft(third));
    upper.removeFromLeft(12);
    content->b.setBounds(upper.removeFromLeft(third));
    upper.removeFromLeft(12);
    content->filter.setBounds(upper);
    area.removeFromTop(12);
    auto lower = area.removeFromTop(136);
    content->envelope.setBounds(lower.removeFromLeft((lower.getWidth() - 12) / 2));
    lower.removeFromLeft(12);
    content->filterEnvelope.setBounds(lower);
}

void SynthesisPanel::setPreviewSampleRate(double rate) { content->filter.setPreviewSampleRate(rate); }

void SynthesisPanel::showAssignments(const ModulationSettings& settings)
{
    const auto snapshot = content->parameters.read();
    content->a.setLayerCount(snapshot.unison[0].count);
    content->b.setLayerCount(snapshot.unison[1].count);
    const auto indicate = [&](Module& module, ModDestination destination, float scale, const char* unit)
    {
        float range = 0.0f;
        for (const auto& route : settings.routes)
            if (route.source != ModSource::off && route.destination == destination)
                range += std::abs(route.amount) * scale;
        content->ranges[static_cast<size_t>(destination) - 1] = range;
        module.showAssignment(range > 0.0f, range, unit);
    };
    indicate(content->a, ModDestination::oscillatorAPitch, 12.0f, " st");
    indicate(content->b, ModDestination::oscillatorBPitch, 12.0f, " st");
    indicate(content->filter, ModDestination::cutoff, 4.0f, " oct");
    float gain = 0;
    for (const auto& route : settings.routes)
        if (route.source != ModSource::off && route.destination == ModDestination::amplitude)
            gain += std::abs(route.amount);
    content->ranges[3] = gain;
    content->ranges[4] = content->ranges[5] = 0;
    for (const auto& route : settings.routes)
        if (route.source != ModSource::off && (route.destination == ModDestination::oscillatorAPulse
                                               || route.destination == ModDestination::oscillatorBPulse))
            content->ranges[static_cast<size_t>(route.destination) - 1] += 45.0f * std::abs(route.amount);
}

void SynthesisPanel::paint(juce::Graphics& g)
{
    if (content->showLayers) return;
    dark::print(g, content->representative, {15, getHeight() - 22, getWidth() - 30, 20}, 13, dark::theme::steel, true);
}

void SynthesisPanel::showTelemetry(const oscira::ModulationReading* reading)
{
    const auto* voice = reading && reading->voice.note >= 0 ? &reading->voice : nullptr;
    const auto next = voice ? "Representative voice: " + juce::MidiMessage::getMidiNoteName(voice->note, true, true, 4)
                                + " / MIDI " + juce::String(voice->note)
                            : juce::String(reading ? "Representative voice: idle" : "Representative voice: waiting");
    if (next != content->representative)
    {
        content->representative = next;
        repaint(0, getHeight() - 22, getWidth(), 22);
    }
    const auto& range = content->ranges;
    content->a.telemetry(range[1], range[4], voice, 0);
    content->b.telemetry(range[2], range[5], voice, 1);
    content->filter.telemetry(range[0], voice, reading ? reading->rate : 0.0, reading != nullptr);
    content->envelope.telemetry(voice, reading != nullptr, range[3]);
    content->filterEnvelope.telemetry(voice, reading != nullptr, 0);
}
