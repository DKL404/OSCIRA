#include "OutputAnalysis.h"
#include <cmath>
#include <limits>

namespace oscira
{
OutputAnalysis::OutputAnalysis(int fftOrder)
    : spectrum((std::size_t { 1 } << (fftOrder - 1)) + 1), fft(fftOrder),
      window(static_cast<std::size_t>(fft.getSize())), work(window.size() * 2),
      leftSpectrum(spectrum.size())
{
    for (std::size_t i = 0; i < window.size(); ++i)
    {
        window[i] = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi
                                            * static_cast<float>(i) / static_cast<float>(window.size()));
        windowSum += window[i];
    }
}

void OutputAnalysis::reset(double sampleRate)
{
    rate = sampleRate;
    rmsFrames = std::max(std::size_t { 1 }, static_cast<std::size_t>(std::llround(rate * rmsSeconds)));
    energies.resize(rmsFrames);
    history.resize(std::max(window.size(), 3 * scopeFrames()));
    historyWrite = scopeCount = energyWrite = energyCount = scopeStart = 0;
    energy = {};
    meters = {};
    peakReady = spectrumReady = spectrumDirty = false;
}

float OutputAnalysis::decibels(float amplitude) noexcept
{
    return amplitude > 0 ? 20.0f * std::log10(amplitude) : -std::numeric_limits<float>::infinity();
}

void OutputAnalysis::clearPlots() noexcept
{
    scopeCount = 0;
    spectrumReady = spectrumDirty = false;
    spectrumElapsed = 0;
}

void OutputAnalysis::suspend()
{
    reset(0.0);
    channels = overload = 0;
    idleSeconds = 0;
    gap = false;
}

void OutputAnalysis::drain(AnalysisCapture& capture, double elapsedSeconds, bool plots, bool metering)
{
    const auto elapsed = std::max(0.0, elapsedSeconds);
    spectrumElapsed += elapsed;
    for (auto& meter : meters)
    {
        const auto fall = static_cast<float>(std::pow(10.0, -24.0 * elapsed / 20.0));
        meter.peak *= fall;
        const auto fallTime = std::max(0.0, elapsed - meter.holdSeconds);
        meter.hold *= static_cast<float>(std::pow(10.0, -24.0 * fallTime / 20.0));
        meter.holdSeconds = std::max(0.0, meter.holdSeconds - elapsed);
        if (meter.peak < 1.0e-6f) meter.peak = 0.0f;
        if (meter.hold < 1.0e-6f) meter.hold = 0.0f;
    }

    bool received = false;
    for (std::size_t read = 0; read < AnalysisCapture::capacity; read += batch.size())
    {
        const auto count = capture.read(batch.data(), batch.size());
        if (count == 0) break;
        received = true;
        consume(batch.data(), count, plots, metering);
    }
    idleSeconds = received ? 0.0 : idleSeconds + elapsed;
    if (idleSeconds >= 0.25 && (validPeak() || validScope() || validSpectrum()))
    {
        reset(rate);
        gap = false;
    }
    const auto generation = capture.streamGeneration();
    if (stream != generation)
    {
        stream = generation;
        suspend();
    }
    const auto drops = capture.droppedFrames();
    if (drops != observedDrops)
    {
        observedDrops = drops;
        reset(rate);
        gap = true;
    }
    if (validRms()) gap = false;
    overload |= capture.takeOverloads();
    if (plots)
    {
        if (validScope()) updateScope();
        updateSpectrum();
    }
    else
        clearPlots();
}

void OutputAnalysis::consume(const AnalysisCapture::Frame* frames, std::size_t count, bool plots, bool metering)
{
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto& frame = frames[i];
        if (frame.stream != stream || frame.session != session || frame.channels != channels
            || frame.sequence != nextSequence || frame.sampleRate != rate)
        {
            const auto newSession = frame.stream != stream || frame.session != session;
            if (newSession || frame.channels != channels) overload = 0;
            gap = !newSession && frame.channels == channels && frame.sampleRate == rate;
            stream = frame.stream;
            session = frame.session;
            channels = frame.channels;
            reset(frame.sampleRate);
        }
        nextSequence = frame.sequence + 1;
        const std::array<float, 2> values { frame.left, frame.right };
        if (metering)
        {
            for (unsigned channel = 0; channel < channels; ++channel)
            {
                const auto level = std::abs(values[channel]);
                auto& meter = meters[channel];
                meter.peak = std::max(meter.peak, level);
                if (level > 0 && level >= meter.hold)
                {
                    meter.hold = level;
                    meter.holdSeconds = 1.0;
                }
                if (energyCount == rmsFrames) energy[channel] -= energies[energyWrite][channel];
                energies[energyWrite][channel] = level * level;
                energy[channel] += energies[energyWrite][channel];
            }
            energyWrite = (energyWrite + 1) % rmsFrames;
            energyCount = std::min(energyCount + 1, rmsFrames);
            peakReady = true;
        }
        if (plots)
        {
            history[historyWrite] = values;
            historyWrite = (historyWrite + 1) % history.size();
            scopeCount = std::min(scopeCount + 1, history.size());
            spectrumDirty = true;
        }
    }
    if (validRms())
        for (unsigned channel = 0; channel < channels; ++channel)
            meters[channel].rms = static_cast<float>(std::sqrt(std::max(0.0, energy[channel]) / static_cast<double>(rmsFrames)));
}

void OutputAnalysis::updateSpectrum()
{
    if (!spectrumDirty || scopeCount < window.size()) return;
    const auto start = (historyWrite + history.size() - window.size()) % history.size();
    const auto smoothingTime = spectrumElapsed;
    for (unsigned channel = 0; channel < channels; ++channel)
    {
        std::fill(work.begin(), work.end(), 0.0f);
        for (std::size_t i = 0; i < window.size(); ++i)
            work[i] = history[(start + i) % history.size()][channel] * window[i];
        fft.performFrequencyOnlyForwardTransform(work.data(), true);

        for (std::size_t bin = 0; bin < spectrum.size(); ++bin)
        {
            const auto scale = bin == 0 || bin == spectrum.size() - 1 ? 1.0f : 2.0f;
            const auto magnitude = work[bin] * scale / windowSum;
            auto power = magnitude * magnitude;
            if (channel == 0 && channels == 2)
            {
                leftSpectrum[bin] = power;
                continue;
            }
            if (channels == 2) power = (power + leftSpectrum[bin]) * 0.5f;
            const auto previous = spectrum[bin] * spectrum[bin];
            const auto tau = power >= previous ? 0.035 : 0.18;
            const auto blend = spectrumReady ? static_cast<float>(-std::expm1(-smoothingTime / tau)) : 1.0f;
            spectrum[bin] = std::sqrt(std::max(0.0f, previous + blend * (power - previous)));
        }
    }
    spectrumReady = true;
    spectrumDirty = false;
    spectrumElapsed = 0.0;
}

std::size_t OutputAnalysis::scopeFrames() const noexcept
{
    return std::max(std::size_t { 2 }, static_cast<std::size_t>(std::llround(rate * scopeSeconds)));
}

void OutputAnalysis::updateScope() noexcept
{
    const auto count = scopeFrames();
    const auto first = (historyWrite + history.size() - scopeCount) % history.size();
    const auto lastStart = scopeCount - count;
    scopeStart = (first + lastStart) % history.size();
    const unsigned channel = channels == 2 && meters[1].peak > meters[0].peak ? 1u : 0u;
    std::size_t crossing = lastStart;
    bool armed = false;
    const auto searchStart = lastStart > count * 2 ? lastStart - count * 2 : 0;
    for (auto i = searchStart; i <= lastStart; ++i)
    {
        const auto value = history[(first + i) % history.size()][channel];
        if (value < -0.001f) armed = true;
        if (armed && value >= 0.0f)
        {
            crossing = i;
            armed = false;
        }
    }
    scopeStart = (first + crossing) % history.size();
}

float OutputAnalysis::scopeSample(std::size_t offset, unsigned channel) const noexcept
{
    return validScope() && offset < scopeFrames() && channel < channels
        ? history[(scopeStart + offset) % history.size()][channel] : 0.0f;
}
}
