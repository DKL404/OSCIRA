#pragma once

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>

namespace oscira
{
constexpr size_t eqBandCount = 6;
enum class EqType { bell, lowShelf, highShelf, highPass, lowPass, notch };

inline bool eqUsesGain(EqType type) noexcept
{
    return type == EqType::bell || type == EqType::lowShelf || type == EqType::highShelf;
}

inline bool eqUsesQ(EqType type) noexcept
{
    return type != EqType::lowShelf && type != EqType::highShelf;
}

struct EqBandSettings
{
    bool enabled = false;
    EqType type = EqType::bell;
    float frequency = 350, gain = 0, q = 1;
};

inline constexpr std::array<EqBandSettings, eqBandCount> eqDefaults {{
    {false, EqType::highPass, 30, 0, .70710678f},
    {false, EqType::lowShelf, 100, 0, 1},
    {false, EqType::bell, 350, 0, 1},
    {false, EqType::bell, 2200, 0, 1},
    {false, EqType::highShelf, 6500, 0, 1},
    {false, EqType::lowPass, 17000, 0, .70710678f}
}};

struct EqSettings
{
    bool enabled = false;
    std::array<EqBandSettings, eqBandCount> bands = eqDefaults;
};

using EqCoefficients = std::array<double, 5>; // b0, b1, b2, a1, a2 with a0 = 1
inline constexpr EqCoefficients eqIdentity {1, 0, 0, 0, 0};

double effectiveEqFrequency(float frequency, double rate) noexcept;
EqCoefficients designEq(EqBandSettings, double rate) noexcept;

struct EqResponseBand
{
    EqCoefficients from = eqIdentity, to = eqIdentity;
    double blend = 0;
    std::complex<double> response(std::complex<double> z, std::complex<double> z2) const noexcept;
};

struct EqResponse
{
    std::array<EqResponseBand, eqBandCount> bands;
    double sampleRate = 48000;
};

// Audio thread writes; message thread reads. Atomic payload avoids a data race
// even if the writer starts a second snapshot before the reader has copied it.
class EqResponseMailbox
{
public:
    void setActive(bool active) noexcept { requested.store(active, std::memory_order_relaxed); }
    bool isActive() const noexcept { return requested.load(std::memory_order_relaxed); }
    bool read(EqResponse&) const noexcept;
    void write(const EqResponse&) noexcept;
private:
    static_assert(std::atomic<double>::is_always_lock_free);
    std::atomic<unsigned> sequence {0};
    std::atomic<bool> requested {false};
    std::array<std::atomic<double>, 1 + eqBandCount * 11> payload {};
};

class ParametricEq
{
public:
    void prepare(double) noexcept;
    void reset() noexcept;
    bool update(const EqSettings&) noexcept;
    void process(float* left, float* right, int count) noexcept;
    EqResponseMailbox& responseMailbox() noexcept { return mailbox; }
    void publishResponse(int frames = 0) noexcept;

private:
    struct Filter
    {
        EqCoefficients coefficients = eqIdentity;
        std::array<std::array<double, 2>, 2> state {};
        double process(double input, size_t channel) noexcept;
    };
    struct Band
    {
        static constexpr size_t historySize = 32;
        std::array<Filter, 2> filters {};
        std::array<std::array<float, 2>, historySize> inputs {};
        unsigned current = 0;
        int remaining = 0;
        size_t cursor = 0, filled = 0;
        EqCoefficients target = eqIdentity;

        bool busy() const noexcept;
        void start(int length) noexcept;
        void process(float*, float*, int count, int length, double invLength) noexcept;
    };

    std::array<Band, eqBandCount> bands {};
    std::array<EqBandSettings, eqBandCount> requested {};
    bool wasEnabled = false;
    double rate = 48000;
    int fadeLength = 720;
    double invFadeLength = 1.0 / 720.0;
    EqResponseMailbox mailbox;
    int responseFrames = 0;
    bool lastResponseDemand = false;
};
}
