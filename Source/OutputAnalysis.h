#pragma once

#include "AnalysisCapture.h"
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace oscira
{
class OutputAnalysis
{
public:
    static constexpr double rmsSeconds = 0.3;
    static constexpr double scopeSeconds = 0.020;
    struct Meter { float peak = 0, rms = 0, hold = 0; double holdSeconds = 0; };

    explicit OutputAnalysis(int fftOrder = 12);
    void drain(AnalysisCapture&, double elapsedSeconds, bool plots, bool metering = true);
    void consume(const AnalysisCapture::Frame*, std::size_t count, bool plots, bool metering = true);
    void updateSpectrum();
    void clearPlots() noexcept;
    void suspend();
    bool invalidInterval() const noexcept { return gap; }
    bool validRms() const noexcept { return energyCount == rmsFrames; }
    bool validPeak() const noexcept { return peakReady; }
    bool validSpectrum() const noexcept { return spectrumReady; }
    bool validScope() const noexcept { return scopeCount >= scopeFrames(); }
    std::size_t scopeFrames() const noexcept;
    float scopeSample(std::size_t offset, unsigned channel) const noexcept;
    double binHz() const noexcept { return rate / fft.getSize(); }
    double sampleRate() const noexcept { return rate; }
    static float decibels(float amplitude) noexcept;

    std::array<Meter, 2> meters {};
    std::vector<float> spectrum;
    unsigned channels = 0, overload = 0;

private:
    void reset(double sampleRate);
    juce::dsp::FFT fft;
    std::vector<float> window, work, leftSpectrum;
    float windowSum = 0;
    std::vector<std::array<float, 2>> history, energies;
    std::array<double, 2> energy {};
    std::array<AnalysisCapture::Frame, 512> batch {};
    std::size_t historyWrite = 0, scopeCount = 0, energyWrite = 0, energyCount = 0, rmsFrames = 1;
    std::uint64_t nextSequence = 0, stream = 0, session = 0, observedDrops = 0;
    double rate = 0.0, spectrumElapsed = 0.0, idleSeconds = 0.0;
    std::size_t scopeStart = 0;
    bool gap = false, peakReady = false, spectrumReady = false, spectrumDirty = false;
    void updateScope() noexcept;
};
}
