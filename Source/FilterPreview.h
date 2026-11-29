#pragma once

#include "VoiceFilter.h"
#include <complex>

// Steady-state response of the bilinear state-variable filter for the base controls.
inline double filterPreviewGain(double hz, double sampleRate, const FilterSettings& settings) noexcept
{
    if (settings.mode == FilterMode::bypass)
        return 1.0;

    const auto rate = static_cast<float>(sampleRate);
    const auto limit = 0.45f * rate;
    const auto cutoff = juce::jlimit(juce::jmin(20.0f, limit), limit, std::exp2(std::log2(settings.cutoffHz)));
    const auto g = std::tan(juce::MathConstants<float>::pi * cutoff / rate);
    const auto damping = 1.0f / juce::jlimit(0.5f, 8.0f, settings.resonance);
    const auto ratio = std::tan(juce::MathConstants<double>::pi * hz / rate) / g;
    const auto square = ratio * ratio;
    const auto band = damping * ratio;
    const auto denominator = std::hypot(1.0 - square, band);
    if (settings.mode == FilterMode::lowPass) return 1.0 / denominator;
    if (settings.mode == FilterMode::highPass) return square / denominator;
    return band / denominator;
}

inline double effectiveFilterPreviewGain(double hz, double rate, const oscira::FilterReading& reading) noexcept
{
    if (reading.bypassed || reading.coefficient <= 0.0f || rate <= 0.0) return 1.0;
    const auto t = std::tan(juce::MathConstants<double>::pi * hz / rate) / reading.coefficient;
    const auto band = static_cast<double>(reading.damping) * t;
    const std::complex<double> denominator(1.0 - t * t, band);
    const std::complex<double> filtered(reading.mix[1] - reading.mix[2] * t * t, reading.mix[3] * band);
    return std::abs(static_cast<double>(reading.mix[0]) + filtered / denominator);
}
