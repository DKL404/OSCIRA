#include "FinalMeter.h"

namespace oscira
{
void FinalMeter::setActive(bool active) noexcept
{
    const auto token = demand.load(std::memory_order_relaxed);
    if (((token & 1u) != 0) == active) return;
    read.store(write.load(std::memory_order_acquire), std::memory_order_release);
    demand.store(token + 1, std::memory_order_release);
}

void FinalMeter::reset(double rate) noexcept
{
    sampleRate = rate;
    pending = {};
    sequence = bucket = quota = 0;
    for (auto& state : latestClip) state.store(0, std::memory_order_relaxed);
    generation.store(++producerStream, std::memory_order_release);
}

void FinalMeter::capture(const float* left, const float* right, int count) noexcept
{
    const auto token = demand.load(std::memory_order_acquire);
    if (!(token & 1u) || sampleRate <= 0 || count <= 0) return;
    const unsigned channels = right ? 2 : 1;
    if (pending.channels != 0 && pending.channels != channels)
        reset(sampleRate);
    if (session != token)
    {
        session = token;
        pending = {};
        bucket = quota = 0;
    }
    const auto length = [&]
    {
        const auto boundary = [&](unsigned index) { return std::llround(index * sampleRate / 200.0); };
        return static_cast<unsigned>(std::max(1ll, boundary(bucket + 1) - boundary(bucket)));
    };
    if (quota == 0) quota = length();
    pending.channels = channels;
    unsigned clips = 0;
    for (int i = 0; i < count; ++i)
    {
        const std::array<float, 2> values {left[i], right ? right[i] : 0.0f};
        for (unsigned ch = 0; ch < channels; ++ch)
        {
            const auto peak = std::abs(values[ch]);
            pending.peak[ch] = std::max(pending.peak[ch], peak);
            pending.energy[ch] += static_cast<double>(peak) * peak;
            if (peak >= 1.0f) clips |= 1u << ch;
        }
        ++pending.samples;
        if (pending.samples < quota) continue;
        pending.session = token;
        pending.stream = producerStream;
        pending.sequence = sequence++;
        const auto cursor = write.load(std::memory_order_relaxed);
        if (cursor - read.load(std::memory_order_acquire) < capacity)
        {
            queue[cursor % capacity] = pending;
            write.store(cursor + 1, std::memory_order_release);
        }
        else
            losses.fetch_add(1, std::memory_order_relaxed);
        pending = {};
        pending.channels = channels;
        bucket = (bucket + 1) % 200;
        quota = length();
    }
    if (clips != 0)
    {
        const auto event = (token << 32) | ++clipEvent;
        for (unsigned ch = 0; ch < channels; ++ch)
            if (clips & (1u << ch)) latestClip[ch].store(event, std::memory_order_release);
    }
}

bool FinalMeter::pop(Summary& result) noexcept
{
    const auto first = read.load(std::memory_order_relaxed);
    const auto end = write.load(std::memory_order_acquire);
    const auto active = demand.load(std::memory_order_relaxed);
    const auto current = stream();
    for (auto cursor = first; cursor != end; ++cursor)
    {
        result = queue[cursor % capacity];
        read.store(cursor + 1, std::memory_order_release);
        if (result.session == active && result.stream == current) return true;
    }
    return false;
}

unsigned FinalMeter::takeOverloads() noexcept
{
    unsigned clips = 0;
    const auto token = static_cast<std::uint32_t>(demand.load(std::memory_order_relaxed));
    for (unsigned ch = 0; ch < latestClip.size(); ++ch)
    {
        const auto event = latestClip[ch].load(std::memory_order_acquire);
        if (event != consumedClip[ch] && (event >> 32) == token) clips |= 1u << ch;
        consumedClip[ch] = event;
    }
    return clips;
}

void FinalMeterAnalysis::clearHistory() noexcept
{
    cursor = used = samples = 0;
    energy = {};
    meters = {};
    peakReady = false;
}

void FinalMeterAnalysis::suspend() noexcept
{
    clearHistory();
    channels = overload = 0;
    idle = 0;
    gap = false;
}

void FinalMeterAnalysis::drain(FinalMeter& source, double elapsed) noexcept
{
    if (stream != source.stream())
    {
        stream = source.stream();
        suspend();
    }
    for (auto& meter : meters)
    {
        meter.peak *= static_cast<float>(std::pow(10.0, -24.0 * elapsed / 20.0));
        meter.hold *= static_cast<float>(std::pow(10.0, -24.0 * std::max(0.0, elapsed - meter.holdSeconds) / 20.0));
        meter.holdSeconds = std::max(0.0, meter.holdSeconds - elapsed);
        if (meter.peak < 1.0e-6f) meter.peak = 0.0f;
        if (meter.hold < 1.0e-6f) meter.hold = 0.0f;
    }
    FinalMeter::Summary summary;
    bool received = false;
    for (size_t i = 0; i < FinalMeter::capacity && source.pop(summary); ++i)
    {
        if (summary.stream != stream)
        {
            stream = summary.stream;
            suspend();
        }
        if (summary.session != session || summary.channels != channels || summary.sequence != next)
        {
            gap = summary.session == session && summary.channels == channels;
            session = summary.session;
            channels = summary.channels;
            clearHistory();
        }
        next = summary.sequence + 1;
        received = peakReady = true;
        if (used == window.size()) samples -= window[cursor].samples;
        samples += summary.samples;
        for (unsigned ch = 0; ch < channels; ++ch)
        {
            if (used == window.size()) energy[ch] -= window[cursor].value[ch];
            energy[ch] += summary.energy[ch];
            auto& meter = meters[ch];
            const auto peak = summary.peak[ch];
            meter.peak = std::max(meter.peak, peak);
            if (peak > 0 && peak >= meter.hold)
            {
                meter.hold = peak;
                meter.holdSeconds = 1.0;
            }
        }
        window[cursor] = {summary.energy, summary.samples};
        cursor = (cursor + 1) % window.size();
        used = std::min(used + 1, window.size());
    }
    if (stream != source.stream())
    {
        stream = source.stream();
        suspend();
    }
    idle = received ? 0.0 : idle + elapsed;
    if (idle >= 0.25 && validPeak()) suspend();
    if (losses != source.dropped())
    {
        losses = source.dropped();
        clearHistory();
        gap = true;
    }
    if (validRms())
    {
        for (unsigned ch = 0; ch < channels; ++ch)
            meters[ch].rms = static_cast<float>(std::sqrt(std::max(0.0, energy[ch]) / samples));
        gap = false;
    }
    overload |= source.takeOverloads();
}
}
