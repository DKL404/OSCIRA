#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace oscira
{
struct LfoReading
{
    double phase = 0, hz = 0, edge = 0;
    float output = 0, depth = 0;
    std::array<float, 4> blend {};
    bool routed = false, synced = false;
};

struct EnvelopeReading
{
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;
    float value = 0, start = 0, target = 0;
    int remaining = 0, duration = 0;
};

struct FilterReading
{
    float coefficient = 0, damping = 0;
    std::array<float, 4> mix {1, 0, 0, 0};
    bool bypassed = true;
};

struct VoiceReading
{
    std::uint64_t trigger = 0, sample = 0, stream = 0;
    int note = -1, slot = -1;
    std::array<double, 2> pitchHz {}, matrixPitchRatio {1, 1};
    float matrixGain = 1, velocityGain = 0;
    EnvelopeReading amp, filterEnvelope;
    FilterReading filter;
    std::array<float, 2> pulseWidth {-1, -1};
};

struct RouteReading
{
    int source = 0, destination = 0;
    float contribution = 0;
    bool active = false, shared = false, follower = false, voiceRequired = false;
};

struct ModulationReading
{
    std::uint64_t stream = 0, session = 0, sample = 0;
    double rate = 0, bpm = 0;
    std::array<LfoReading, 2> lfos {};
    std::array<RouteReading, 4> routes {};
    VoiceReading voice;
};

class ModulationTelemetry
{
public:
    enum class View : unsigned { none, synthesis, modulation };
    static constexpr std::size_t capacity = 8;

    // Single editor consumer.
    void setView(View) noexcept;
    bool latest(ModulationReading&) noexcept;
    std::uint64_t stream() const noexcept { return generation.load(std::memory_order_acquire); }
    std::uint64_t dropped() const noexcept { return losses.load(std::memory_order_relaxed); }
    View requested() const noexcept { return static_cast<View>(request.load(std::memory_order_acquire) & 3u); }

    // Audio producer only, including stream lifecycle.
    void reset(double sampleRate) noexcept;
    ModulationReading* begin(int count) noexcept;
    void publish() noexcept;

private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::array<ModulationReading, capacity> queue {};
    ModulationReading pending;
    std::atomic<std::uint64_t> write {0}, read {0}, request {0}, generation {0}, losses {0};
    std::uint64_t producerStream = 0, samples = 0, due = 0, previousSession = 0;
    double rate = 0;
};
}
