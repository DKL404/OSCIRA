#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string_view>

namespace
{
constexpr int frames = 4096;
constexpr int referenceFactor = 16;
constexpr double tau = 2 * std::numbers::pi;

class DCBlock
{
public:
    explicit DCBlock(double sampleRate) : pole(std::exp(-tau * 5 / sampleRate)) {}
    double process(double sample) noexcept
    {
        state = sample - previous + pole * state;
        previous = sample;
        return state;
    }
private:
    double pole, state = 0, previous = 0;
};

std::complex<double> response(int harmonic, double rate)
{
    const auto z = std::polar(1., -tau * harmonic / frames);
    return (1. - z) / (1. - std::exp(-tau * 5 / rate) * z);
}

struct Fixture { std::string_view name; int a, b; };

double signal(int a, int b, double theta) noexcept
{
    return std::sin(a * theta) * std::sin(b * theta);
}

// Independent high-rate projection. Keeps only the requested base-band bin.
double referenceAmplitude(const Fixture& fixture, int bin, double rate, int factor)
{
    const auto count = frames * factor;
    std::complex<double> coefficient {};
    for (int i = 0; i < count; ++i)
    {
        const auto theta = tau * i / count;
        coefficient += signal(fixture.a, fixture.b, theta) * std::polar(1., -bin * theta);
    }
    return (bin == 0 ? 1. : 2.) * std::abs(coefficient * response(bin, rate)) / count;
}

std::array<double, 3> measure(const Fixture& fixture, double rate, bool strict)
{
    const int difference = std::abs(fixture.a - fixture.b);
    const int fold = std::min(fixture.a + fixture.b, frames - fixture.a - fixture.b);
    const bool fundamentalBudget = (fixture.a + fixture.b) <= 0.45 * frames;
    DCBlock dc(rate);
    std::complex<double> differenceComponent {}, foldedComponent {};
    double sum = 0;
    const auto warmup = static_cast<int>(std::ceil(rate * 0.75));
    for (int i = -warmup; i < frames; ++i)
    {
        const auto theta = tau * i / frames;
        // The strict wet-input policy can retain both fundamentals only within
        // the summed partial budget. No alternate waveform is substituted.
        const auto y = dc.process(strict && !fundamentalBudget ? 0. : signal(fixture.a, fixture.b, theta));
        if (i < 0) continue;
        differenceComponent += y * std::polar(1., -difference * theta);
        foldedComponent += y * std::polar(1., -fold * theta);
        sum += y;
    }
    return {(difference == 0 ? 1. : 2.) * std::abs(differenceComponent) / frames,
            2. * std::abs(foldedComponent) / frames, sum / frames};
}
}

int main()
{
    std::cout << "scenario,fs_hz,a_hz,b_hz,sum_hz,cap_hz,difference_hz,reference_diff_amp_16x,reference_diff_amp_32x,strict_diff_amp,strict_sum_or_fold_amp,unlimited_diff_amp,unlimited_sum_or_fold_amp,strict_dc_fs,diff_error_db,status\n";
    bool allPassed = true;
    constexpr std::array scenarios {Fixture{"in-budget", 600, 401}, Fixture{"near-equal", 301, 300},
                                    Fixture{"equal", 300, 300}, Fixture{"above-budget-below-nyquist", 1180, 788},
                                    Fixture{"above-nyquist", 1280, 1024}};
    for (const auto rate : {44100., 48000., 96000., 192000.})
    {
        for (const auto& fixture : scenarios)
        {
            const auto difference = std::abs(fixture.a - fixture.b);
            const auto r16 = referenceAmplitude(fixture, difference, rate, referenceFactor);
            const auto r32 = referenceAmplitude(fixture, difference, rate, 2 * referenceFactor);
            if (std::abs(r16 - r32) > 1e-9) return 2;
            const auto strict = measure(fixture, rate, true);
            const auto unlimited = measure(fixture, rate, false);
            const auto error = difference == 0 ? 0. :
                strict[0] == 0 ? -INFINITY : 20 * std::log10(strict[0] / r16);
            const bool passed = difference == 0 ? std::abs(strict[2]) < 0.0001 : std::abs(error) <= 0.5;
            allPassed = allPassed && passed;
            std::cout << std::fixed << std::setprecision(9)
                      << fixture.name << ',' << rate << ',' << fixture.a * rate / frames << ',' << fixture.b * rate / frames
                      << ',' << (fixture.a + fixture.b) * rate / frames << ',' << 0.45 * rate << ',' << difference * rate / frames
                      << ',' << r16 << ',' << r32 << ',' << strict[0] << ',' << strict[1]
                      << ',' << unlimited[0] << ',' << unlimited[1] << ',' << strict[2] << ',' << error << ','
                      << (passed ? "PASS" : "FAIL") << '\n';
        }
    }
    return allPassed ? 0 : 1;
}
