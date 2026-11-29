#include "AnalysisCapture.h"
#include <algorithm>
#include <cmath>

namespace oscira
{
void AnalysisCapture::select(MonitorSource selected) noexcept
{
    const auto session = demand.load(std::memory_order_relaxed);
    if (source(session) == selected)
        return;
    readPosition.store(write.load(std::memory_order_acquire), std::memory_order_release);
    demand.store(((session & ~std::uint64_t {7}) + 8) | static_cast<unsigned>(selected), std::memory_order_release);
}

void AnalysisCapture::resetStream(double sampleRate) noexcept
{
    rate = sampleRate;
    ++stream;
    sequence = 0;
    layoutChannels = 0;
    for (auto& clip : latestClip) clip.store(0, std::memory_order_relaxed);
    prepared.store(sampleRate > 0 ? 1u : 0u, std::memory_order_release);
    generation.store(stream, std::memory_order_release);
}

void AnalysisCapture::capture(const float* left, const float* right, std::size_t count) noexcept
{
    capture(token(), left, right, count);
}

void AnalysisCapture::capture(std::uint64_t session, const float* left, const float* right, std::size_t count) noexcept
{
    if (source(session) == MonitorSource::off || session != token() || rate <= 0.0 || count == 0)
        return;

    const auto start = write.load(std::memory_order_relaxed);
    const auto consumed = readPosition.load(std::memory_order_acquire);
    const auto retained = std::min(count, capacity - static_cast<std::size_t>(start - consumed));
    const auto channels = right == nullptr ? 1u : 2u;
    if (layoutSession == session && layoutChannels != 0 && layoutChannels != channels)
    {
        ++stream;
        for (auto& clip : latestClip) clip.store(0, std::memory_order_relaxed);
        generation.store(stream, std::memory_order_release);
    }
    layoutSession = session;
    layoutChannels = channels;
    unsigned clips = 0;
    for (std::size_t i = 0; i < retained; ++i)
        frames[(start + i) % capacity] = { left[i], right == nullptr ? 0.0f : right[i],
                                          sequence + i, stream, session, rate, channels };
    for (std::size_t i = 0; i < count && clips != (right == nullptr ? 1u : 3u); ++i)
    {
        if (std::abs(left[i]) >= 1.0f) clips |= 1u;
        if (right != nullptr && std::abs(right[i]) >= 1.0f) clips |= 2u;
    }

    if (clips != 0)
    {
        const auto event = (session << 32) | ++clipEvent;
        for (unsigned channel = 0; channel < channels; ++channel)
            if ((clips & (1u << channel)) != 0)
                latestClip[channel].store(event, std::memory_order_release);
    }
    if (retained != count)
        dropped.fetch_add(count - retained, std::memory_order_relaxed);
    sequence += count;
    write.store(start + retained, std::memory_order_release);
}

unsigned AnalysisCapture::takeOverloads() noexcept
{
    unsigned clips = 0;
    const auto currentSession = static_cast<std::uint32_t>(demand.load(std::memory_order_relaxed));
    for (unsigned channel = 0; channel < latestClip.size(); ++channel)
    {
        const auto event = latestClip[channel].load(std::memory_order_acquire);
        if (event != consumedClip[channel] && (event >> 32) == currentSession)
            clips |= 1u << channel;
        consumedClip[channel] = event;
    }
    return clips;
}

std::size_t AnalysisCapture::read(Frame* destination, std::size_t limit) noexcept
{
    const auto start = readPosition.load(std::memory_order_relaxed);
    const auto end = write.load(std::memory_order_acquire);
    const auto session = demand.load(std::memory_order_relaxed);
    const auto count = std::min(limit, static_cast<std::size_t>(end - start));
    std::size_t copied = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto& frame = frames[(start + i) % capacity];
        if (frame.session == session)
            destination[copied++] = frame;
    }
    readPosition.store(start + count, std::memory_order_release);
    return copied;
}
}
