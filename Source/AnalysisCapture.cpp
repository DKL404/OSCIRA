#include "AnalysisCapture.h"
#include <algorithm>
#include <cmath>

namespace oscira
{
void AnalysisCapture::setActive(bool active) noexcept
{
    const auto session = demand.load(std::memory_order_relaxed);
    if (((session & 1u) != 0) == active)
        return;
    readPosition.store(write.load(std::memory_order_acquire), std::memory_order_release);
    overloads.store(0, std::memory_order_relaxed);
    demand.store(session + 1, std::memory_order_release);
}

void AnalysisCapture::resetStream(double sampleRate) noexcept
{
    rate = sampleRate;
    ++stream;
    sequence = 0;
    overloads.store(0, std::memory_order_relaxed);
}

void AnalysisCapture::capture(const float* left, const float* right, std::size_t count) noexcept
{
    const auto session = demand.load(std::memory_order_acquire);
    if (!(session & 1u) || rate <= 0.0 || count == 0)
        return;

    const auto start = write.load(std::memory_order_relaxed);
    const auto consumed = readPosition.load(std::memory_order_acquire);
    const auto retained = std::min(count, capacity - static_cast<std::size_t>(start - consumed));
    const auto channels = right == nullptr ? 1u : 2u;
    unsigned clips = 0;
    for (std::size_t i = 0; i < retained; ++i)
        frames[(start + i) % capacity] = { left[i], right == nullptr ? 0.0f : right[i],
                                          sequence + i, stream, session, rate, channels };
    for (std::size_t i = 0; i < count && clips != (right == nullptr ? 1u : 3u); ++i)
    {
        if (std::abs(left[i]) >= 1.0f) clips |= 1u;
        if (right != nullptr && std::abs(right[i]) >= 1.0f) clips |= 2u;
    }

    if (clips != 0 && demand.load(std::memory_order_acquire) == session)
        overloads.fetch_or(clips, std::memory_order_relaxed);
    if (retained != count)
        dropped.fetch_add(count - retained, std::memory_order_relaxed);
    sequence += count;
    write.store(start + retained, std::memory_order_release);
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
