#include "ParametricEq.h"

#include <algorithm>
#include <cmath>

namespace oscira
{
namespace
{
constexpr double pi = 3.14159265358979323846;

bool sameBand(const EqBandSettings& a, const EqBandSettings& b) noexcept
{
    return a.enabled == b.enabled && a.type == b.type && a.frequency == b.frequency
        && a.gain == b.gain && a.q == b.q;
}
}

double effectiveEqFrequency(float frequency, double rate) noexcept
{
    return std::clamp(double(frequency), 20.0, std::max(20.0, std::min(20000.0, rate * .45)));
}

EqCoefficients designEq(EqBandSettings band, double rate) noexcept
{
    if (!band.enabled || !std::isfinite(rate) || rate < 1000 || !std::isfinite(band.frequency)
        || !std::isfinite(band.gain) || !std::isfinite(band.q))
        return eqIdentity;

    const auto gain = std::clamp(double(band.gain), -18.0, 18.0);
    if (eqUsesGain(band.type) && gain == 0)
        return eqIdentity;

    const auto omega = 2 * pi * effectiveEqFrequency(band.frequency, rate) / rate;
    const auto c = std::cos(omega), s = std::sin(omega);
    const auto q = std::clamp(double(band.q), .30, 12.0);
    const auto alpha = s / (2 * q);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = -2*c, a2 = 1-alpha;
    switch (band.type)
    {
        case EqType::bell:
        {
            const auto a = std::pow(10.0, gain / 40);
            b0 = 1 + alpha*a; b1 = -2*c; b2 = 1-alpha*a;
            a0 = 1 + alpha/a; a2 = 1-alpha/a;
            break;
        }
        case EqType::highPass:
            b0 = b2 = (1+c)*.5; b1 = -(1+c); a0 = 1+alpha; break;
        case EqType::lowPass:
            b0 = b2 = (1-c)*.5; b1 = 1-c; a0 = 1+alpha; break;
        case EqType::notch:
            b0 = b2 = 1; b1 = -2*c; a0 = 1+alpha; break;
        case EqType::lowShelf:
        case EqType::highShelf:
        {
            const auto a = std::pow(10.0, gain / 40);
            const auto p = a+1, m = a-1;
            // RBJ shelf slope S = 1. Q is parked for both shelf types.
            const auto r = std::sqrt(2*a) * s;
            if (band.type == EqType::lowShelf)
            {
                b0 = a*(p-m*c+r); b1 = 2*a*(m-p*c); b2 = a*(p-m*c-r);
                a0 = p+m*c+r; a1 = -2*(m+p*c); a2 = p+m*c-r;
            }
            else
            {
                b0 = a*(p+m*c+r); b1 = -2*a*(m+p*c); b2 = a*(p+m*c-r);
                a0 = p-m*c+r; a1 = 2*(m-p*c); a2 = p-m*c-r;
            }
            break;
        }
    }

    EqCoefficients result {b0/a0, b1/a0, b2/a0, a1/a0, a2/a0};
    if (!std::all_of(result.begin(), result.end(), [](double x) { return std::isfinite(x); }))
        return eqIdentity;
    // Jury conditions for a real, normalised second-order denominator.
    if (std::abs(result[4]) >= 1 || 1+result[3]+result[4] <= 0 || 1-result[3]+result[4] <= 0)
        return eqIdentity;
    return result;
}

std::complex<double> EqResponseBand::response(std::complex<double> z, std::complex<double> z2) const noexcept
{
    const auto evaluate = [&](const auto& c)
    {
        return (c[0]+c[1]*z+c[2]*z2)/(1.0+c[3]*z+c[4]*z2);
    };
    const auto a = evaluate(from);
    return blend == 0 ? a : a + blend*(evaluate(to)-a);
}

void EqResponseMailbox::write(const EqResponse& snapshot) noexcept
{
    sequence.fetch_add(1, std::memory_order_seq_cst);
    size_t cursor = 0;
    payload[cursor++].store(snapshot.sampleRate, std::memory_order_seq_cst);
    for (const auto& band : snapshot.bands)
    {
        for (auto x : band.from) payload[cursor++].store(x, std::memory_order_seq_cst);
        for (auto x : band.to) payload[cursor++].store(x, std::memory_order_seq_cst);
        payload[cursor++].store(band.blend, std::memory_order_seq_cst);
    }
    sequence.fetch_add(1, std::memory_order_seq_cst);
}

bool EqResponseMailbox::read(EqResponse& output) const noexcept
{
    const auto before = sequence.load(std::memory_order_seq_cst);
    if (before == 0 || (before & 1u) != 0)
        return false;
    EqResponse copy;
    size_t cursor = 0;
    copy.sampleRate = payload[cursor++].load(std::memory_order_seq_cst);
    for (auto& band : copy.bands)
    {
        for (auto& x : band.from) x = payload[cursor++].load(std::memory_order_seq_cst);
        for (auto& x : band.to) x = payload[cursor++].load(std::memory_order_seq_cst);
        band.blend = payload[cursor++].load(std::memory_order_seq_cst);
    }
    if (before != sequence.load(std::memory_order_seq_cst))
        return false;
    output = copy;
    return true;
}

double ParametricEq::Filter::process(double input, size_t channel) noexcept
{
    const auto& c = coefficients;
    auto& z = state[channel];
    const auto out = c[0]*input + z[0];
    z[0] = c[1]*input - c[3]*out + z[1];
    z[1] = c[2]*input - c[4]*out;
    return out;
}

bool ParametricEq::Band::busy() const noexcept
{
    return remaining != 0 || filters[current].coefficients != eqIdentity || target != eqIdentity;
}

void ParametricEq::Band::start(int length) noexcept
{
    auto& next = filters[current ^ 1u];
    next = {target, {}};
    if (target != eqIdentity)
        for (size_t i = 0; i < filled; ++i)
        {
            const auto& input = inputs[(cursor + historySize - filled + i) % historySize];
            next.process(input[0], 0);
            next.process(input[1], 1);
        }
    remaining = length;
}

void ParametricEq::Band::process(float* left, float* right, int count, int length, double invLength) noexcept
{
    if (!busy())
        return;

    for (int i = 0; i < count; ++i)
    {
        if (remaining == 0 && filters[current].coefficients != target)
            start(length);
        if (!busy())
        {
            // After the fade to identity, discard history and return to the exact dry path.
            cursor = filled = 0;
            return;
        }
        const auto l = left[i], r = right != nullptr ? right[i] : 0.0f;
        inputs[cursor] = {l, r};
        cursor = (cursor+1) % historySize;
        filled = std::min(filled+1, historySize);
        auto& first = filters[current];
        if (remaining == 0)
        {
            left[i] = static_cast<float>(first.process(l, 0));
            if (right != nullptr) right[i] = static_cast<float>(first.process(r, 1));
        }
        else
        {
            auto& second = filters[current ^ 1u];
            const auto weight = 1.0 - double(remaining-1) * invLength;
            const auto out = [&](float x, size_t ch)
            {
                const auto a = first.process(x, ch), b = second.process(x, ch);
                return weight >= 1 ? b : a + weight*(b-a);
            };
            left[i] = static_cast<float>(out(l, 0));
            if (right != nullptr) right[i] = static_cast<float>(out(r, 1));
            if (--remaining == 0)
            {
                current ^= 1u;
                first = {};
                if (!busy()) { cursor = filled = 0; }
            }
        }
    }
}

void ParametricEq::prepare(double sampleRate) noexcept
{
    rate = sampleRate;
    fadeLength = std::max(1, static_cast<int>(rate * .015));
    invFadeLength = 1.0 / fadeLength;
    reset();
}

void ParametricEq::reset() noexcept
{
    bands = {};
    requested = {};
    wasEnabled = false;
    publishResponse();
}

bool ParametricEq::update(const EqSettings& settings) noexcept
{
    if (settings.enabled || wasEnabled)
        for (size_t i = 0; i < eqBandCount; ++i)
        {
            auto next = settings.bands[i];
            next.enabled &= settings.enabled;
            if (next.type != requested[i].type || !sameBand(next, requested[i]))
            {
                bands[i].target = designEq(next, rate);
                requested[i] = next;
            }
        }
    wasEnabled = settings.enabled;
    return std::any_of(bands.begin(), bands.end(), [](const auto& band) { return band.busy(); });
}

void ParametricEq::process(float* left, float* right, int count) noexcept
{
    for (auto& band : bands)
        band.process(left, right, count, fadeLength, invFadeLength);
}

void ParametricEq::publishResponse(int frames) noexcept
{
    if (!mailbox.isActive())
    {
        lastResponseDemand = false;
        responseFrames = 0;
        return;
    }
    responseFrames += frames;
    if (frames > 0 && lastResponseDemand && responseFrames < rate / 60)
        return;
    lastResponseDemand = true;
    responseFrames = 0;
    EqResponse snapshot;
    snapshot.sampleRate = rate;
    for (size_t i = 0; i < eqBandCount; ++i)
    {
        const auto& band = bands[i];
        auto& target = snapshot.bands[i];
        target.from = band.filters[band.current].coefficients;
        if (band.remaining != 0)
        {
            target.to = band.filters[band.current ^ 1u].coefficients;
            target.blend = 1.0 - band.remaining * invFadeLength;
        }
    }
    mailbox.write(snapshot);
}
}
