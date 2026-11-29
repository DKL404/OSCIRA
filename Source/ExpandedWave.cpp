#include "ExpandedWave.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace
{
constexpr int order = 10;
constexpr int length = 1 << order;
constexpr int shapes = 129;
constexpr int foldLength = 512;
constexpr int rampLength = 4096;
constexpr std::array<int, 6> organHarmonics {1, 2, 3, 4, 6, 8};
constexpr std::array<float, 6> soft {1, 0.40f, 0.22f, 0.10f, 0.04f, 0.025f};
constexpr std::array<float, 6> bright {1, 0.18f, 0.55f, 0.32f, 0.28f, 0.22f};
constexpr int bands = 9;
constexpr double pi = juce::MathConstants<double>::pi;
using Table = std::array<float, length>;
template <size_t Size> using Bank = std::array<std::array<float, Size>, bands>;

struct Tables
{
    Bank<rampLength> ramp {};
    std::array<Bank<foldLength>, shapes> fold {};
    Table sine {};
    std::array<std::array<Table, 7>, 2> organ {};

    Tables()
    {
        juce::dsp::FFT fft(order);
        std::array<juce::dsp::Complex<float>, length> source {}, spectrum {}, filtered {}, inverse {};
        const auto transform = [&](auto& destination, int limit)
        {
            filtered.fill({});
            for (int n = 1; n <= limit; ++n)
            {
                filtered[static_cast<size_t>(n)] = spectrum[static_cast<size_t>(n)];
                filtered[static_cast<size_t>(length - n)] = spectrum[static_cast<size_t>(length - n)];
            }
            fft.perform(filtered.data(), inverse.data(), true);
            for (size_t i = 0; i < destination.size(); ++i) destination[i] = inverse[i * (length / destination.size())].real();
        };
        juce::dsp::FFT rampFft(12);
        std::vector<juce::dsp::Complex<float>> rampTerms(rampLength), rampSignal(rampLength);
        for (int band = 0; band < bands; ++band)
        {
            for (int harmonic = 1; harmonic <= 1 << band; ++harmonic)
            {
                const auto coefficient = static_cast<float>(rampLength / (pi * harmonic));
                rampTerms[static_cast<size_t>(harmonic)] = {0, coefficient};
                rampTerms[static_cast<size_t>(rampLength - harmonic)] = {0, -coefficient};
            }
            rampFft.perform(rampTerms.data(), rampSignal.data(), true);
            for (size_t i = 0; i < rampSignal.size(); ++i)
                ramp[static_cast<size_t>(band)][i] = rampSignal[i].real();
        }
        for (size_t i = 0; i < sine.size(); ++i)
        {
            sine[i] = static_cast<float>(std::sin(2 * pi * static_cast<double>(i) / length));
            for (size_t j = 0; j < organHarmonics.size(); ++j)
            {
                const auto value = static_cast<float>(std::sin(2 * pi * static_cast<double>(i) * organHarmonics[j] / length) / 2.55);
                organ[0][j + 1][i] = organ[0][j][i] + soft[j] * value;
                organ[1][j + 1][i] = organ[1][j][i] + bright[j] * value;
            }
        }
        for (int shape = 0; shape < shapes; ++shape)
        {
            const auto drive = 1.0 + 3.0 * shape / (shapes - 1);
            for (int i = 0; i < length / 2; ++i)
            {
                const auto point = static_cast<float>(ExpandedWaveRenderer::foldSample(drive * sine[static_cast<size_t>(i)]));
                source[static_cast<size_t>(i)] = {point, 0};
                source[static_cast<size_t>(i + length / 2)] = {-point, 0};
            }
            fft.perform(source.data(), spectrum.data(), false);
            for (int band = 0; band < bands; ++band)
                transform(fold[static_cast<size_t>(shape)][static_cast<size_t>(band)], 1 << band);
        }
    }
};

std::atomic<const Tables*> prepared {nullptr};
static_assert(decltype(prepared)::is_always_lock_free);

const Tables& tables()
{
    static const Tables value;
    return value;
}


struct Location { int cell; float fraction; };

Location phaseLocation(double phase, int points) noexcept
{
    if (phase >= 1 || phase <= -1) phase -= std::floor(phase);
    else if (phase < 0) phase += 1;
    const auto position = phase * points;
    const auto cell = static_cast<int>(position);
    return {cell, static_cast<float>(position - cell)};
}

template <size_t Size>
float at(const std::array<float, Size>& table, Location p) noexcept
{
    const auto index = [](int i) { return static_cast<size_t>(i) & (Size - 1); };
    const auto a = table[index(p.cell)], b = table[index(p.cell + 1)];
    return a + p.fraction * (b - a);
}

struct Harmonics { int band; float mix; };

Harmonics harmonicBand(double step) noexcept
{
    const auto budget = 0.42f / std::max(static_cast<float>(step), 1.0e-9f);
    if (budget >= 1.25f * (1 << (bands - 1))) return {bands - 1, 1.0f};
    std::uint32_t bits;
    std::memcpy(&bits, &budget, sizeof(bits));
    const auto band = std::clamp(static_cast<int>((bits >> 23) & 255u) - 127, 0, bands - 1);
    // Fade a newly eligible bank over the first quarter of its budget range.
    return {band, band == 0 ? 1.0f : std::min(1.0f, 4 * (budget / static_cast<float>(1 << band) - 1))};
}

template <size_t Size>
float fromBank(const Bank<Size>& bank, Location location, Harmonics harmonics) noexcept
{
    const auto high = at(bank[static_cast<size_t>(harmonics.band)], location);
    if (harmonics.band == 0 || harmonics.mix >= 1.0f) return high;
    const auto low = at(bank[static_cast<size_t>(harmonics.band - 1)], location);
    return low + harmonics.mix * (high - low);
}
}

void ExpandedWaveRenderer::prepare() { prepared.store(&tables(), std::memory_order_release); }
std::size_t ExpandedWaveRenderer::tableBytes() noexcept { return sizeof(Tables); }

double ExpandedWaveRenderer::foldSample(double x) noexcept
{
    const auto offset = x + 1.0;
    return 1.0 - std::abs(offset - 4.0 * std::floor(offset * 0.25) - 2.0);
}

void ExpandedWaveRenderer::plan(Plan& out, ExpandedWave wave, double step, float shape) noexcept
{
    const auto& data = *prepared.load(std::memory_order_acquire);
    out.count = 0;
    out.step = step;
    out.shape = shape;
    const auto addTable = [&](const auto& table, float weight)
    {
        if (weight == 0) return;
        out.size = static_cast<unsigned>(table.size());
        out.tables[out.count] = table.data();
        out.weights[out.count++] = weight;
    };
    if (wave == ExpandedWave::foldedSine)
    {
        if (shape <= 1)
        {
            addTable(data.sine, 1);
            return;
        }
        const auto position = (shape - 1) * (shapes - 1) / 3;
        const auto index = static_cast<size_t>(position);
        const auto fraction = position - static_cast<float>(index);
        const auto limit = harmonicBand(step);
        const auto addShape = [&](size_t i, float weight)
        {
            const auto& bank = data.fold[std::min(i, static_cast<size_t>(shapes - 1))];
            addTable(bank[static_cast<size_t>(limit.band)], weight * limit.mix);
            if (limit.band > 0) addTable(bank[static_cast<size_t>(limit.band - 1)], weight * (1 - limit.mix));
        };
        addShape(index, 1 - fraction);
        addShape(index + 1, fraction);
    }
    else
    {
        size_t keep = 0;
        float taper = 1;
        for (const auto harmonic : organHarmonics)
        {
            const auto frequency = step * harmonic;
            if (frequency >= 0.46) break;
            ++keep;
            if (frequency > 0.405)
            {
                taper = static_cast<float>((0.46 - frequency) / 0.055);
                break;
            }
        }
        const auto addPartials = [&](size_t count, float weight)
        {
            addTable(data.organ[0][count], weight * (1 - shape));
            addTable(data.organ[1][count], weight * shape);
        };
        if (keep > 0)
        {
            addPartials(keep, taper);
            addPartials(keep - 1, 1 - taper);
        }
    }
}

float ExpandedWaveRenderer::render(ExpandedWave wave, double phase, double step, float width, float fold,
                                   float organ, double edgeStep, PulsePlan* pulsePlan) noexcept
{
    const auto& data = *prepared.load(std::memory_order_acquire);
    switch (wave)
    {
        case ExpandedWave::pulse:
        {
            // Subtract two pre-corrected ramps. The shifted ramp is the moving
            // falling edge; its relative velocity sets the shared harmonic cap.
            const auto limit = harmonicBand(std::max(step, std::abs(edgeStep)));
            if (pulsePlan != nullptr)
            {
                const auto cap = 1 << limit.band;
                pulsePlan->high = data.ramp[static_cast<size_t>(limit.band)].data();
                pulsePlan->low = limit.band == 0 ? nullptr : data.ramp[static_cast<size_t>(limit.band - 1)].data();
                constexpr double margin = 1.0e-8;
                pulsePlan->lower = limit.band == bands - 1 ? 0 : 0.42 / (2 * cap) + margin;
                pulsePlan->upper = limit.band == 0 ? 2.0 : 0.42 / cap - margin;
                pulsePlan->transitionFactor = 4 * (0.42f / static_cast<float>(cap));
            }
            const auto shifted = phaseLocation(phase - width, rampLength);
            const auto p = phaseLocation(phase, rampLength);
            return (fromBank(data.ramp, shifted, limit) - fromBank(data.ramp, p, limit))
                / (2 * std::max(width, 1 - width));
        }
        case ExpandedWave::foldedSine:
        case ExpandedWave::organ:
        {
            Plan curve;
            plan(curve, wave, step, wave == ExpandedWave::foldedSine ? fold : organ);
            return play(curve, phase - std::floor(phase));
        }
        case ExpandedWave::legacy:
        case ExpandedWave::count: return 0;
    }
    return 0;
}
