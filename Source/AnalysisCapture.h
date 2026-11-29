#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace oscira
{
class AnalysisCapture
{
public:
    static constexpr std::size_t capacity = 16384;
    struct Frame
    {
        float left = 0.0f, right = 0.0f;
        std::uint64_t sequence = 0, stream = 0, session = 0;
        double sampleRate = 0.0;
        unsigned channels = 0;
    };

    // Consumer only. Single editor/consumer owns the demand session and read cursor.
    void setActive(bool active) noexcept;
    std::size_t read(Frame* destination, std::size_t limit) noexcept;
    unsigned takeOverloads() noexcept;
    std::uint64_t streamGeneration() const noexcept { return generation.load(std::memory_order_acquire); }
    std::uint64_t droppedFrames() const noexcept { return dropped.load(std::memory_order_relaxed); }

    // Producer only. The host serialises prepare/release and processing.
    void resetStream(double sampleRate) noexcept;
    void capture(const float* left, const float* right, std::size_t count) noexcept;
    bool requested() const noexcept { return (demand.load(std::memory_order_relaxed) & 1u) != 0; }

private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::array<Frame, capacity> frames {};
    std::atomic<std::uint64_t> write { 0 };
    std::array<std::byte, 56> cursorSeparation {};
    std::atomic<std::uint64_t> readPosition { 0 };
    std::atomic<std::uint64_t> demand { 0 }, dropped { 0 }, generation { 0 };
    std::array<std::atomic<std::uint64_t>, 2> latestClip {};
    std::array<std::uint64_t, 2> consumedClip {};
    std::uint32_t clipEvent = 0;
    std::uint64_t sequence = 0, stream = 0;
    double rate = 0.0;
};
}
