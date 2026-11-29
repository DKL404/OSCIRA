#pragma once

#include "OutputAnalysis.h"

namespace oscira
{
class FinalMeter
{
public:
    struct Summary
    {
        std::array<double, 2> energy {};
        std::array<float, 2> peak {};
        std::uint64_t session = 0, stream = 0, sequence = 0;
        unsigned samples = 0, channels = 0;
    };
    static constexpr size_t capacity = 128;
    void setActive(bool) noexcept;
    void reset(double rate) noexcept;
    void capture(const float*, const float*, int count) noexcept;
    bool pop(Summary&) noexcept;
    unsigned takeOverloads() noexcept;
    std::uint64_t stream() const noexcept { return generation.load(std::memory_order_acquire); }
    std::uint64_t dropped() const noexcept { return losses.load(std::memory_order_relaxed); }
    bool requested() const noexcept { return (demand.load(std::memory_order_relaxed) & 1u) != 0; }

private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::array<Summary, capacity> queue {};
    std::atomic<std::uint64_t> read {0}, write {0}, generation {0}, demand {0}, losses {0};
    std::array<std::atomic<std::uint64_t>, 2> latestClip {};
    std::array<std::uint64_t, 2> consumedClip {};
    Summary pending;
    double sampleRate = 0;
    std::uint64_t session = 0, sequence = 0, producerStream = 0;
    unsigned bucket = 0, quota = 0, clipEvent = 0;
};

class FinalMeterAnalysis
{
public:
    void drain(FinalMeter&, double elapsedSeconds) noexcept;
    void suspend() noexcept;
    void clearOverload(FinalMeter& source) noexcept { source.takeOverloads(); overload = 0; }
    bool validRms() const noexcept { return used == window.size(); }
    bool validPeak() const noexcept { return peakReady; }
    bool invalidInterval() const noexcept { return gap; }
    std::array<OutputAnalysis::Meter, 2> meters {};
    unsigned channels = 0, overload = 0;

private:
    void clearHistory() noexcept;
    struct Energy { std::array<double, 2> value {}; unsigned samples = 0; };
    std::array<Energy, 60> window {};
    std::array<double, 2> energy {};
    std::size_t cursor = 0, used = 0;
    unsigned samples = 0;
    std::uint64_t stream = 0, session = 0, next = 0, losses = 0;
    double idle = 0;
    bool peakReady = false, gap = false;
};
}
