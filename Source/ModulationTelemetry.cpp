#include "ModulationTelemetry.h"
#include <algorithm>

namespace oscira
{
void ModulationTelemetry::setView(View view) noexcept
{
    const auto previous = request.load(std::memory_order_relaxed);
    const auto mode = static_cast<unsigned>(view);
    if ((previous & 3u) == mode) return;
    read.store(write.load(std::memory_order_acquire), std::memory_order_release);
    request.store(((previous & ~std::uint64_t {3}) + 4) | mode, std::memory_order_release);
}

bool ModulationTelemetry::latest(ModulationReading& result) noexcept
{
    const auto first = read.load(std::memory_order_relaxed);
    const auto end = write.load(std::memory_order_acquire);
    const auto session = request.load(std::memory_order_relaxed);
    const auto currentStream = stream();
    bool found = false;
    for (auto i = first; i != end; ++i)
    {
        const auto& candidate = queue[i % capacity];
        if (candidate.session == session && candidate.stream == currentStream && (session & 3u) != 0)
        {
            result = candidate;
            found = true;
        }
    }
    read.store(end, std::memory_order_release);
    return found;
}

void ModulationTelemetry::reset(double sampleRate) noexcept
{
    rate = sampleRate;
    samples = due = 0;
    generation.store(++producerStream, std::memory_order_release);
}

ModulationReading* ModulationTelemetry::begin(int count) noexcept
{
    const auto first = samples;
    samples += static_cast<std::uint64_t>(count);
    const auto session = request.load(std::memory_order_acquire);
    if ((session & 3u) == 0 || count == 0 || rate <= 0) return nullptr;
    if (previousSession != session)
    {
        previousSession = session;
        due = first;
    }
    if (samples <= due) return nullptr;
    if (write.load(std::memory_order_relaxed) - read.load(std::memory_order_acquire) == capacity)
    {
        losses.fetch_add(1, std::memory_order_relaxed);
        due = samples + std::max(std::uint64_t {1}, static_cast<std::uint64_t>(rate / 30.0)) - 1;
        return nullptr;
    }
    pending = {};
    pending.stream = producerStream;
    pending.session = session;
    pending.rate = rate;
    pending.sample = first;
    return &pending;
}

void ModulationTelemetry::publish() noexcept
{
    const auto index = write.load(std::memory_order_relaxed);
    queue[index % capacity] = pending;
    write.store(index + 1, std::memory_order_release);
    due = samples + std::max(std::uint64_t {1}, static_cast<std::uint64_t>(rate / 30.0)) - 1;
}
}
