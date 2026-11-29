#pragma once

#include <cstddef>
#include <array>

enum class ExpandedWave { legacy, pulse, foldedSine, organ, count };

class ExpandedWaveRenderer
{
public:
    struct Plan
    {
        std::array<const float*, 4> tables {};
        std::array<float, 4> weights {};
        unsigned count = 0, size = 0;
        double step = -1;
        float shape = -1;
    };

    // Voice phase is already wrapped. Table plans contain only immutable
    // pointers and weights, and avoid rebuilding steady shape state per sample.
    static float play(const Plan& plan, double phase) noexcept
    {
        const auto position = phase * plan.size;
        const auto index = static_cast<unsigned>(position);
        const auto next = (index + 1) & (plan.size - 1);
        const auto fraction = static_cast<float>(position - index);
        float value = 0;
        for (unsigned i = 0; i < plan.count; ++i)
        {
            const auto* table = plan.tables[i];
            const auto left = table[index];
            value += plan.weights[i] * (left + fraction * (table[next] - left));
        }
        return value;
    }
    struct PulsePlan
    {
        const float* high = nullptr;
        const float* low = nullptr;
        double lower = 0, upper = 0;
        float transitionFactor = 0;
    };

    static float pulse(PulsePlan& plan, double phase, double step, float width, double edgeStep) noexcept
    {
        const auto relative = edgeStep < 0 ? -edgeStep : edgeStep;
        const auto velocity = step > relative ? step : relative;
        if (plan.high == nullptr || velocity <= plan.lower || velocity >= plan.upper)
            return render(ExpandedWave::pulse, phase, step, width, 1, 0, edgeStep, &plan);
        const auto position = phase * 4096;
        const auto shiftedPhase = phase - width;
        const auto shifted = (shiftedPhase < 0 ? shiftedPhase + 1 : shiftedPhase) * 4096;
        const auto index = static_cast<unsigned>(position), offset = static_cast<unsigned>(shifted);
        const auto fraction = static_cast<float>(position - index), shiftedFraction = static_cast<float>(shifted - offset);
        const auto difference = [&](const float* table)
        {
            const auto a = table[index & 4095u], b = table[offset & 4095u];
            return (b + shiftedFraction * (table[(offset + 1) & 4095u] - b))
                   - (a + fraction * (table[(index + 1) & 4095u] - a));
        };
        const auto hi = difference(plan.high);
        const auto mix = plan.low != nullptr ? plan.transitionFactor / static_cast<float>(velocity) - 4.0f : 1.0f;
        auto result = hi;
        if (mix < 1.0f)
        {
            const auto lo = difference(plan.low);
            result = lo + mix * (hi - lo);
        }
        return result / (2 * (width > 0.5f ? width : 1 - width));
    }

    static void plan(Plan&, ExpandedWave, double step, float shape) noexcept;
    static void prepare(); // Call before any audio processing.
    static float render(ExpandedWave, double phase, double step, float width, float fold, float organ,
                        double edgeStep, PulsePlan* pulsePlan = nullptr) noexcept;
    static double foldSample(double input) noexcept;
    static std::size_t tableBytes() noexcept;
};
