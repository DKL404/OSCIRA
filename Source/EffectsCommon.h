#pragma once

#include "Effects.h"
#include <array>
#include <cmath>
#include <vector>

namespace stratum::effects
{
constexpr int sliceSize = 256;
constexpr float maximumDelaySeconds = 4.0f;
constexpr float maximumFeedback = 0.85f;
constexpr float quietThreshold = 0.000001f;

inline float mixLinear(float dry, float wet, float mix) noexcept
{
    return dry + mix * (wet - dry);
}

inline float dampingPole(double sampleRate, float cutoff) noexcept
{
    return static_cast<float>(std::exp(-juce::MathConstants<double>::twoPi * cutoff / sampleRate));
}

class Ring
{
public:
    void prepare(int capacity)
    {
        data.resize(static_cast<size_t>(capacity));
        reset();
    }

    void reset() noexcept { head = valid = 0; }

    void push(float value) noexcept
    {
        data[static_cast<size_t>(head)] = value;
        if (++head == static_cast<int>(data.size()))
            head = 0;
        valid = juce::jmin(valid + 1, static_cast<int>(data.size()));
    }

    float read(float delay) const noexcept
    {
        const auto whole = static_cast<int>(delay);
        const auto fraction = delay - static_cast<float>(whole);
        const auto a = sampleAt(whole);
        return fraction == 0.0f ? a : mixLinear(a, sampleAt(whole + 1), fraction);
    }

private:
    float sampleAt(int offset) const noexcept
    {
        if (offset > valid)
            return 0.0f;

        auto index = head - offset;
        if (index < 0)
            index += static_cast<int>(data.size());
        return data[static_cast<size_t>(index)];
    }

    std::vector<float> data;
    int head = 0;
    int valid = 0;
};

class Tap
{
public:
    void prepare(double sampleRate) noexcept
    {
        length = juce::jmax(1, static_cast<int>(sampleRate * 0.025));
        reset();
    }

    void reset() noexcept { first = true; remaining = 0; }

    void target(float value) noexcept
    {
        requested = value;
        if (first)
        {
            a = b = value;
            first = false;
        }
        else if (remaining == 0 && requested != b)
        {
            a = b;
            b = requested;
            remaining = length;
        }
    }

    float read(const Ring& ring, float scale = 1.0f) const noexcept
    {
        if (remaining == 0)
            return ring.read(b * scale);

        const auto blend = 1.0f - static_cast<float>(remaining) / static_cast<float>(length);
        return mixLinear(ring.read(a * scale), ring.read(b * scale), blend);
    }

    void advance() noexcept
    {
        if (remaining > 0 && --remaining == 0)
            target(requested);
    }

    float longest() const noexcept { return remaining == 0 ? b : juce::jmax(a, b); }

private:
    float a = 1.0f, b = 1.0f, requested = 1.0f;
    int length = 1, remaining = 0;
    bool first = true;
};

struct StereoSample
{
    float left = 0.0f, right = 0.0f;
    float peak() const noexcept { return juce::jmax(std::abs(left), std::abs(right)); }
};

struct AudioSlice
{
    float* left;
    float* right;
    int count;

    bool mono() const noexcept { return right == nullptr; }
    StereoSample read(int i) const noexcept { return { left[i], mono() ? left[i] : right[i] }; }
    void write(int i, StereoSample sample) const noexcept
    {
        left[i] = mono() ? 0.5f * (sample.left + sample.right) : sample.left;
        if (!mono())
            right[i] = sample.right;
    }
};

template <typename T>
void set(juce::LinearSmoothedValue<T>& value, T target, bool initial) noexcept
{
    if (initial)
        value.setCurrentAndTargetValue(target);
    else
        value.setTargetValue(target);
}

struct Effect
{
    virtual ~Effect() = default;
    virtual void prepare(double) = 0;
    virtual void reset() noexcept = 0;
    virtual void update(const EffectsSettings&, double) noexcept = 0;
    virtual void process(AudioSlice) noexcept = 0;
};

class TailMix
{
public:
    void prepare(double rate) noexcept
    {
        send.reset(rate, 0.020);
        wet.reset(rate, 0.020);
        reset();
    }

    void reset() noexcept
    {
        send.setCurrentAndTargetValue(0.0f);
        wet.setCurrentAndTargetValue(0.0f);
        initial = true;
    }

    void update(bool enabled, float mix) noexcept
    {
        set(send, enabled && mix > 0.0f ? 1.0f : 0.0f, initial);
        if (enabled || initial)
            set(wet, enabled ? mix : 0.0f, initial);
        initial = false;
    }

    bool canSend() const noexcept { return send.getCurrentValue() > 0.0f || send.getTargetValue() > 0.0f; }

    struct Amounts { float input, dry, wet; };

    Amounts next() noexcept
    {
        const auto input = send.getNextValue();
        const auto output = wet.getNextValue();
        return { input, 1.0f - input * output, output };
    }

private:
    juce::LinearSmoothedValue<float> send, wet;
    bool initial = true;
};
}
