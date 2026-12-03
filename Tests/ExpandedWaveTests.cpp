#include "LayerStateFixture.h"
#include "PluginProcessor.h"

#include <complex>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
constexpr auto pi = juce::MathConstants<double>::pi;
using Complex = std::complex<double>;
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

struct Band { int cap; double blend; };

Band intendedBand(double step)
{
    const auto budget = 0.42 / std::max(step, 1e-9);
    int cap = 1;
    while (cap < 256 && 2 * cap <= budget) cap *= 2;
    return {cap, cap == 1 ? 1.0 : std::clamp(4 * (budget / cap - 1), 0.0, 1.0)};
}

double mask(int partial, Band band)
{
    if (partial > band.cap) return 0;
    return partial > band.cap / 2 ? band.blend : 1.0;
}

std::vector<double> foldTerms(float shape)
{
    // Independently integrate the documented triangle transfer at 32k phases.
    std::vector<double> result(257);
    constexpr int integration = 32768;
    for (int point = 0; point < integration / 2; ++point)
    {
        const auto angle = 2 * pi * (point + 0.5) / integration;
        const auto input = shape * std::sin(angle);
        const auto region = std::floor((input + 1) / 2);
        const auto sign = static_cast<int>(region) % 2 == 0 ? 1.0 : -1.0;
        const auto value = sign * (input - 2 * region);
        const auto fundamental = std::sin(angle);
        const auto multiplier = 2 * std::cos(2 * angle);
        auto previous = -fundamental, current = fundamental;
        for (size_t harmonic = 1; harmonic < result.size(); harmonic += 2)
        {
            result[harmonic] += 4 * value * current / integration;
            const auto next = multiplier * current - previous;
            previous = current;
            current = next;
        }
    }
    return result;
}

double organTerm(int harmonic, float shape, double step)
{
    using Row = std::pair<int, std::array<double, 2>>;
    constexpr std::array<Row, 6> profiles {{
        {1, {1, 1}}, {2, {.40, .18}}, {3, {.22, .55}}, {4, {.10, .32}}, {6, {.04, .28}}, {8, {.025, .22}}
    }};
    for (const auto& [index, coefficients] : profiles)
        if (harmonic == index)
            return std::clamp((.46 - step * harmonic) / .055, 0.0, 1.0)
                * (coefficients[0] + shape * (coefficients[1] - coefficients[0])) / 2.55;
    return 0;
}

double pulseTerm(int harmonic, double phase, double width)
{
    const auto angle = pi * harmonic;
    return 2 * std::sin(angle * width) * std::cos(angle * (2 * phase - width))
        / (angle * std::max(width, 1 - width));
}

double dBc(double energy, double carrier) { return 10.0 * std::log10(std::max(1e-28, energy / carrier)); }

struct Stats
{
    double residual = -200, dc = 0, amplitudeError = 0, peak = 0, pitchCents = 0;
};

Stats staticMeasurements(ExpandedWave wave)
{
    Stats result;
    constexpr int length = 4096;
    const std::array<float, 7> shapes = wave == ExpandedWave::pulse
        ? std::array<float, 7>{.05f, .086f, .35f, .5f, .69f, .913f, .95f}
        : wave == ExpandedWave::foldedSine ? std::array<float, 7>{1.f, 1.025f, 1.22f, 1.76f, 2.52f, 3.22f, 4.f}
                                         : std::array<float, 7>{0.f, .12f, .24f, .5f, .75f, .9f, 1.f};
    for (const auto shape : shapes)
    {
        const auto terms = wave == ExpandedWave::foldedSine ? foldTerms(shape) : std::vector<double>();
        for (const double rate : {44100., 48000., 96000., 192000.})
        {
            // Coherent FFT-bin pitches nearest A1, A4 and high MIDI C8/C9.
            for (const double noteHz : {55., 440., 4186.009, 8372.018})
            {
                const auto bin = std::max(1, juce::roundToInt(noteHz * length / rate));
                const auto step = static_cast<double>(bin) / length;
                const auto band = intendedBand(step);
                std::vector<Complex> coefficients(static_cast<size_t>(band.cap + 1));
                const int cap = wave == ExpandedWave::organ ? 8 : wave == ExpandedWave::foldedSine && shape == 1 ? 1 : band.cap;
                coefficients.resize(static_cast<size_t>(cap + 1));
                double strongest = 0, energy = 0;
                for (int k = 1; k <= cap; ++k)
                {
                    auto& term = coefficients[static_cast<size_t>(k)];
                    if (wave == ExpandedWave::pulse)
                        term = std::polar(1., -pi * k * shape) * (2 * std::sin(pi * k * shape)
                            * mask(k, band) / (pi * k * std::max<double>(shape, 1 - shape)));
                    else
                        term = {0, -(wave == ExpandedWave::organ ? organTerm(k, shape, step)
                            : shape == 1 ? 1.0 : terms[static_cast<size_t>(k)] * mask(k, band))};
                    strongest = std::max(strongest, std::abs(term));
                    energy += std::norm(term) * 0.5;
                }
                double sum = 0, error = 0;
                std::vector<Complex> measured(coefficients.size());
                OscillatorSettings settings {Waveform::sine, 0, 0, 0, 1, wave, shape, shape, shape};
                Oscillator voice;
                voice.start(rate, step * rate, settings);
                for (int i = 0; i < length; ++i)
                {
                    const double phase = i * step;
                    const auto sample = voice.nextSample();
                    check(std::isfinite(sample), "Expanded renderer generated a non-finite sample");
                    sum += sample;
                    result.peak = std::max(result.peak, static_cast<double>(std::abs(sample)));
                    const auto rot = std::polar(1., 2 * pi * phase);
                    auto harmonic = rot;
                    double reference = 0;
                    for (int k = 1; k <= cap; ++k)
                    {
                        reference += (coefficients[static_cast<size_t>(k)] * harmonic).real();
                        measured[static_cast<size_t>(k)] += static_cast<double>(sample) * std::conj(harmonic);
                        harmonic *= rot;
                    }
                    error += (sample - reference) * (sample - reference);
                }
                result.residual = std::max(result.residual, dBc(error / length, energy));
                result.dc = std::max(result.dc, std::abs(sum / length));
                for (int k = 1; k <= cap; ++k)
                {
                    const auto expected = std::abs(coefficients[static_cast<size_t>(k)]);
                    if (expected >= strongest * 0.01 && expected > 0.005)
                    {
                        const auto actual = 2 * std::abs(measured[static_cast<size_t>(k)]) / length;
                        result.amplitudeError = std::max(result.amplitudeError, std::abs(20 * std::log10(actual / expected)));
                    }
                }
            }
        }
    }
    for (double rate : {44100., 48000., 96000., 192000.})
        for (int note : {33, 69, 96, 108, 120})
        {
            const auto frequency = juce::MidiMessage::getMidiNoteInHertz(note);
            const auto period = rate / frequency;
            if (period <= 2.3) continue;
            OscillatorSettings settings {Waveform::sine, 0, 0, 0, 1, wave, .5f, 1.f, .8f};
            Oscillator oscillator;
            oscillator.start(rate, frequency, settings);
            // Use one full period of the live oscillator as a matched waveform
            // template. Find repeat timing across 6k samples via correlation
            // with fractional peak interpolation near the expected offset.
            std::vector<double> values(8200);
            for (auto& value : values) value = oscillator.nextSample();
            const auto cycles = static_cast<int>(6000 / period);
            if (cycles < 2) continue;
            const auto centre = juce::roundToInt(cycles * period);
            const auto correlation = [&](int offset)
            {
                double dot = 0;
                for (int i = 0; i < 2048; ++i) dot += values[static_cast<size_t>(i)] * values[static_cast<size_t>(i + offset)];
                return dot;
            };
            const auto left = correlation(centre - 1), mid = correlation(centre), right = correlation(centre + 1);
            const auto shift = juce::jlimit(-1.0, 1.0, 0.5 * (left - right) / (left - 2 * mid + right));
            const auto actual = rate * cycles / (centre + shift);
            result.pitchCents = std::max(result.pitchCents, std::abs(1200 * std::log2(actual / frequency)));
        }
    return result;
}

double fastPulseReference()
{
    double worst = -200, drift = 0;
    constexpr int oversample = 16, halfKernel = 48;
    std::array<double, 2 * oversample * halfKernel + 1> kernel {};
    double weightSum = 0;
    for (int i = -oversample * halfKernel; i <= oversample * halfKernel; ++i)
    {
        const auto x = static_cast<double>(i) / oversample;
        const auto t = static_cast<double>(i) / (oversample * halfKernel);
        const auto taper = 0.42 + 0.5 * std::cos(pi * t) + 0.08 * std::cos(2 * pi * t);
        const auto value = taper * (i == 0 ? 0.94 : std::sin(0.94 * pi * x) / (pi * x));
        kernel[static_cast<size_t>(i + oversample * halfKernel)] = value;
        weightSum += value;
    }
    for (double rate : {44100., 48000., 96000., 192000.})
    {
        // 30 Hz sinusoidal and sharp-but-smoothed 120 Hz width sweeps; retain
        // their intended sidebands in the high-rate reference before low-pass.
        for (double pwm : {30., 120.})
        {
            const auto freq = pwm == 30 ? 1760.0 : 4186.009;
            const auto step = freq / rate;
            const auto amplitude = pwm == 30 ? 0.44 : 0.38;
            const auto widthAt = [&](double position)
            {
                const auto angle = 2 * pi * pwm * position / rate;
                return 0.5 + amplitude * (pwm == 30 ? std::sin(angle) : std::tanh(2.0 * std::sin(angle)) / std::tanh(2.0));
            };
            const auto samples = static_cast<int>(rate / pwm * 2);
            std::vector<double> ideal(static_cast<size_t>((samples + 2 * halfKernel) * oversample));
            for (size_t i = 0; i < ideal.size(); ++i)
            {
                const auto time = static_cast<double>(i) / oversample - halfKernel;
                const auto width = widthAt(time);
                const auto velocity = step - (widthAt(time + 0.5) - widthAt(time - 0.5));
                const auto band = intendedBand(std::max(step, std::abs(velocity)));
                for (int k = 1; k <= band.cap; ++k)
                    ideal[i] += mask(k, band) * pulseTerm(k, time * step, width);
            }
            ExpandedWaveRenderer::PulsePlan plan;
            double error = 0, energy = 0, signedError = 0;
            for (int i = 0; i < samples; ++i)
            {
                const auto width = widthAt(i);
                const auto velocity = step - (widthAt(i) - widthAt(i - 1));
                const auto phase = i * step;
                const auto actual = ExpandedWaveRenderer::pulse(plan, phase - std::floor(phase), step,
                    static_cast<float>(width), velocity);
                double desired = 0;
                for (size_t j = 0; j < kernel.size(); ++j)
                    desired += kernel[j] * ideal[static_cast<size_t>(i * oversample) + j];
                desired /= weightSum;
                error += (actual - desired) * (actual - desired);
                signedError += actual - desired;
                energy += desired * desired;
            }
            worst = std::max(worst, dBc(error, energy));
            drift = std::max(drift, std::abs(signedError / samples));
        }
    }
    std::cout << "Fast PWM maximum mean difference from filtered reference: " << drift << '\n';
    return worst;
}

void set(StratumProcessor& synth, const char* id, float native)
{
    auto* parameter = synth.parameters.state.getParameter(id);
    check(parameter != nullptr, "Expanded parameter missing");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(native));
}

void migrationAndTransitions()
{
    StratumProcessor original, restored;
    check(original.getParameters().size() == 136, "Expected 136 app parameters");
    set(original, "oscA.waveform", 2);
    set(original, "route1.destination", 3);
    check(original.patch.assign(0, "filter.cutoff", 0.8f, 0.2f), "Legacy macro fixture unavailable");
    auto legacy = original.patch.capture().createCopy();
    removeParametersAddedSinceV070(legacy);
    for (int i = legacy.getNumChildren(); --i >= 0;)
    {
        const auto name = legacy.getChild(i).getProperty("id").toString();
        if (name.endsWith("expandedWave") || name.endsWith("pulseWidth") || name.endsWith("foldDrive")
            || name.endsWith("organBlend") || name.endsWith("expandedDestination"))
            legacy.removeChild(i, nullptr);
    }
    set(restored, "oscA.expandedWave", 1);
    set(restored, "oscA.pulseWidth", 17);
    set(restored, "oscB.foldDrive", 3.25f);
    set(restored, "oscB.organBlend", 85);
    set(restored, "route1.expandedDestination", 1);
    check(restored.patch.assign(1, "oscA.pulseWidth", .1f, .8f), "Pulse width macro unavailable");
    check(restored.patch.assign(2, "oscB.foldDrive", .1f, .8f) && restored.patch.assign(3, "oscB.organBlend", .1f, .8f),
          "Fold or organ macro unavailable");
    for (auto* synth : {&restored, &original})
    {
        check(synth->patch.restore(legacy), "Legacy patch restore failed");
        const auto read = synth->parameters.read();
        check(read.oscillators[0].waveform == Waveform::square
              && read.matrix.routes[0].destination == ModDestination::oscillatorBPitch
              && read.oscillators[0].expanded == ExpandedWave::legacy && read.oscillators[0].width == .5f
              && read.oscillators[1].fold == 1.f && read.oscillators[1].organ == 0.f
              && synth->patch.get().macros[0].targets.size() == 1 && synth->patch.get().macros[1].targets.empty(),
              "Legacy migration retained unrelated shaping or changed legacy choices");
    }

    restored.prepareToPlay(48000, 128);
    restored.modulationTelemetry().setView(oscira::ModulationTelemetry::View::synthesis);
    restored.analysisCapture().select(oscira::MonitorSource::oscillatorA);
    juce::AudioBuffer<float> audio(2, 128);
    juce::MidiBuffer events;
    for (int note = 60; note < 68; ++note) events.addEvent(juce::MidiMessage::noteOn(1, note, .8f), 0);
    for (int i = 0; i < 4; ++i)
    {
        set(restored, ("route" + std::to_string(i + 1) + ".source").c_str(), static_cast<float>(i + 1));
        set(restored, ("route" + std::to_string(i + 1) + ".expandedDestination").c_str(), 1);
        set(restored, ("route" + std::to_string(i + 1) + ".amount").c_str(), i % 2 == 0 ? 100.0f : -65.0f);
    }
    bool sawPulse = false;
    for (int from = 0; from <= 6; ++from)
        for (int to = 0; to <= 6; ++to)
        {
            for (int selection : {from, to})
            {
                set(restored, "oscA.waveform", static_cast<float>(selection % 4)); // simultaneous parked automation
                set(restored, "oscA.expandedWave", static_cast<float>(selection < 4 ? 0 : selection - 3));
                set(restored, "oscB.expandedWave", static_cast<float>(selection < 4 ? 0 : selection - 3));
                set(restored, "oscA.pulseWidth", selection % 2 == 0 ? 5.0f : 95.0f);
                set(restored, "oscA.foldDrive", selection % 2 == 0 ? 1.0f : 4.0f);
                set(restored, "oscB.organBlend", selection % 2 == 0 ? 0.0f : 100.0f);
                if (from == 3 && to == 4) events.addEvent(juce::MidiMessage::noteOn(1, 80, .8f), 17);
                const auto settings = restored.parameters.read();
                check(settings.oscillators[0].expanded == static_cast<ExpandedWave>(selection < 4 ? 0 : selection - 3)
                      && settings.matrix.routes[0].destination == ModDestination::oscillatorAPulse
                      && (settings.matrix.routes[0].amount != 0) == (selection == 4), "Expanded lane or inactive PWM precedence failed");
                for (int block = 0; block < 3; ++block)
                {
                    restored.processBlock(audio, events);
                    for (int i = 0; i < audio.getNumSamples(); ++i)
                        check(std::isfinite(audio.getSample(0, i)) && std::abs(audio.getSample(0, i)) <= 1,
                              "Rapid waveform transition produced invalid audio");
                    std::array<oscira::AnalysisCapture::Frame, 128> tap;
                    check(restored.analysisCapture().read(tap.data(), tap.size()) == tap.size(), "Expanded oscillator tap lost samples");
                    oscira::ModulationReading reading;
                    if (restored.modulationTelemetry().latest(reading) && reading.voice.pulseWidth[0] >= 0)
                    {
                        const auto width = reading.voice.pulseWidth[0];
                        check(width >= .04999f && width <= .95001f, "Applied PWM width exceeded its bounds");
                        sawPulse = true;
                    }
                }
            }
        }
    check(sawPulse, "No coherent effective PWM telemetry");
    const auto expanded = restored.patch.capture();
    check(original.patch.restore(expanded) && original.parameters.read().oscillators[0].expanded == ExpandedWave::organ,
          "Expanded patch did not round trip");
}
}

void testExpandedWaveforms()
{
    ExpandedWaveRenderer::prepare();
    std::array<Stats, 3> results;
    for (int i = 0; i < 3; ++i)
    {
        const auto stats = staticMeasurements(static_cast<ExpandedWave>(i + 1));
        results[static_cast<size_t>(i)] = stats;
        std::cout << "Expanded wave " << i + 1 << " static residual " << stats.residual << " dBc, DC " << stats.dc
                  << ", partial error " << stats.amplitudeError << " dB, peak " << stats.peak
                  << ", pitch error " << stats.pitchCents << " cents\n";
    }
    double minimumFoldError = 0;
    for (int i = 0; i < 16384; ++i)
    {
        const auto phase = static_cast<double>(i) / 16384;
        const auto value = ExpandedWaveRenderer::render(ExpandedWave::foldedSine, phase, .012, .5f, 1, 0, .012);
        minimumFoldError = std::max(minimumFoldError, std::abs(value - std::sin(2 * pi * phase)));
    }
    std::cout << "Minimum Fold Drive peak difference from sine: " << minimumFoldError << '\n';
    const auto fast = fastPulseReference();
    std::cout << "Oversampled PWM residual " << fast << " dBc; shared immutable tables "
              << ExpandedWaveRenderer::tableBytes() << " bytes, Oscillator sizeof " << sizeof(Oscillator) << '\n';
    migrationAndTransitions();
    for (const auto& stats : results)
        check(stats.residual <= -45 && stats.dc <= 1e-4 && stats.amplitudeError <= 1.0
              && stats.peak < 1.35 && stats.pitchCents <= 1, "Expanded waveform static acceptance gate failed");
    check(fast <= -35, "Fast PWM spectral acceptance gate failed");
}
