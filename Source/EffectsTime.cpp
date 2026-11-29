#include "EffectsTime.h"
#include "Lfo.h"

namespace stratum::effects
{
float Delay::seconds(const EffectsSettings::Delay& settings, double bpm) noexcept
{
    const auto tempo = std::isfinite(bpm) && bpm > 0.0 ? bpm : 120.0;
    const auto time = settings.sync ? 60.0 * Lfo::divisionBeats(settings.division) / tempo
                                    : static_cast<double>(settings.timeMs) * 0.001;
    return static_cast<float>(juce::jlimit(0.001, static_cast<double>(maximumDelaySeconds), time));
}

float Delay::estimate(float duration, float amount) noexcept
{
    // Allow for a full-scale signal and one complete delay interval after the last audible repeat.
    const auto gain = juce::jlimit(0.0f, maximumFeedback, amount);
    return duration * (gain > 0.0f ? 2.0f + std::ceil(std::log(quietThreshold * 0.25f) / std::log(gain)) : 2.0f);
}

void Delay::prepare(double sampleRate)
{
    rate = sampleRate;
    for (auto& line : lines)
        line.prepare(static_cast<int>(rate * maximumDelaySeconds) + 4);

    tap.prepare(rate);
    mix.prepare(rate);
    feedback.reset(rate, 0.020);
    pingPong.reset(rate, 0.020);
    reset();
}

void Delay::sleep() noexcept
{
    for (auto& line : lines)
        line.reset();
    running = false;
    quiet = 0;
    tailBound = 0.0f;
}

void Delay::reset() noexcept
{
    sleep();
    mix.reset();
    tap.reset();
    initial = true;
}

void Delay::update(const EffectsSettings& all, double bpm) noexcept
{
    const auto& settings = all.delay;
    const auto time = seconds(settings, bpm);
    const auto gain = juce::jlimit(0.0f, maximumFeedback, settings.feedback);
    requestedSamples = static_cast<float>(rate) * time;
    estimateSeconds = estimate(time, gain);
    if (running)
        tailBound = juce::jmax(tailBound, estimateSeconds);
    else
        tap.reset();

    tap.target(requestedSamples);
    mix.update(settings.enabled, settings.mix);
    set(feedback, gain, initial);
    set(pingPong, settings.pingPong ? 1.0f : 0.0f, initial);
    initial = false;
}

void Delay::process(AudioSlice audio) noexcept
{
    if (!running && !mix.canSend())
        return;

    for (int i = 0; i < audio.count; ++i)
    {
        const auto input = audio.read(i);
        const auto amounts = mix.next();
        const auto fb = feedback.getNextValue();
        const auto ping = pingPong.getNextValue() * (audio.mono() ? 0.0f : 1.0f);
        const auto inputPeak = input.peak() * amounts.input;
        if (!running)
        {
            if (inputPeak <= quietThreshold)
                continue;

            running = true;
            tailBound = estimateSeconds;
        }

        const StereoSample wet { tap.read(lines[0]), tap.read(lines[1]) };
        const auto mid = 0.5f * (input.left + input.right);
        const auto side = 0.5f * (input.right - input.left);
        const auto left = mixLinear(input.left, mid, ping) * amounts.input + fb * mixLinear(wet.left, wet.right, ping);
        const auto right = mixLinear(input.right, side, ping) * amounts.input + fb * mixLinear(wet.right, wet.left, ping);
        lines[0].push(juce::jlimit(-4.0f, 4.0f, left));
        lines[1].push(juce::jlimit(-4.0f, 4.0f, right));
        tap.advance();

        audio.write(i, { input.left * amounts.dry + wet.left * amounts.wet,
                         input.right * amounts.dry + wet.right * amounts.wet });
        quiet = juce::jmax(inputPeak, wet.peak()) > quietThreshold ? 0 : quiet + 1;
        if (quiet > static_cast<int>(std::ceil(tap.longest())) + 2)
            sleep();
    }
}

namespace
{
// Incommensurate nominal lengths spread modal frequencies across the spectrum.
constexpr std::array<float, 8> lineSeconds { 0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0531f, 0.0593f, 0.0677f, 0.0797f };
constexpr std::array<float, 8> rightSigns { 1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f };
constexpr float orthogonal = 0.35355339059f;
constexpr float maximumRoomScale = 1.85f;
}

void Reverb::prepare(double sampleRate)
{
    rate = sampleRate;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        lines[i].prepare(static_cast<int>(rate * lineSeconds[i] * maximumRoomScale) + 4);
        feedback[i].reset(rate, 0.035);
    }

    room.prepare(rate);
    mix.prepare(rate);
    damping.reset(rate, 0.035);
    width.reset(rate, 0.020);
    holdSamples = static_cast<int>(rate * 0.35);
    reset();
}

void Reverb::sleep() noexcept
{
    for (auto& line : lines)
        line.reset();
    filtered.fill(0.0f);
    quiet = 0;
    tailBound = 0.0f;
    running = false;
}

void Reverb::reset() noexcept
{
    sleep();
    mix.reset();
    room.reset();
    previousSize = previousDecay = previousDamping = -1.0f;
    initial = true;
}

void Reverb::update(const EffectsSettings& all, double) noexcept
{
    const auto& settings = all.reverb;
    const auto scale = mixLinear(0.45f, maximumRoomScale, settings.size);
    estimateSeconds = estimate(settings.decay);
    if (running)
        tailBound = juce::jmax(tailBound, estimateSeconds);
    else
        room.reset();
    requestedScale = scale;
    room.target(requestedScale);
    mix.update(settings.enabled, settings.mix);
    set(width, settings.width, initial);

    if (settings.size != previousSize || settings.decay != previousDecay)
    {
        const auto decay = juce::jmax(0.15f, settings.decay);
        constexpr auto sixtyDb = -6.90775527898f;
        for (size_t i = 0; i < feedback.size(); ++i)
            set(feedback[i], std::exp(sixtyDb * lineSeconds[i] * scale / decay), initial);
    }

    if (settings.damping != previousDamping)
    {
        const auto cutoff = 18000.0f * std::pow(1200.0f / 18000.0f, settings.damping);
        set(damping, dampingPole(rate, juce::jmin(cutoff, static_cast<float>(rate) * 0.45f)), initial);
    }

    previousSize = settings.size;
    previousDecay = settings.decay;
    previousDamping = settings.damping;
    initial = false;
}

void Reverb::diffuse(std::array<float, size>& buffer) noexcept
{
    // An orthonormal Hadamard transform redistributes energy without increasing it.
    for (size_t half = 1; half < size; half *= 2)
        for (size_t base = 0; base < size; base += half * 2)
            for (size_t offset = 0; offset < half; ++offset)
            {
                const auto a = buffer[base + offset];
                const auto b = buffer[base + offset + half];
                buffer[base + offset] = a + b;
                buffer[base + offset + half] = a - b;
            }
}

void Reverb::process(AudioSlice audio) noexcept
{
    if (!running && !mix.canSend())
        return;

    for (int i = 0; i < audio.count; ++i)
    {
        const auto input = audio.read(i);
        const auto amounts = mix.next();
        const auto inputPeak = input.peak() * amounts.input;
        const auto pole = damping.getNextValue();
        const auto stereo = width.getNextValue();
        std::array<float, size> gains;
        for (size_t line = 0; line < size; ++line)
            gains[line] = feedback[line].getNextValue();

        if (!running)
        {
            if (inputPeak <= quietThreshold)
                continue;

            running = true;
            tailBound = estimateSeconds;
        }

        std::array<float, size> returns;
        float peak = inputPeak;
        StereoSample wet;
        for (size_t line = 0; line < size; ++line)
        {
            const auto value = room.read(lines[line], lineSeconds[line] * static_cast<float>(rate));
            wet.left += value;
            wet.right += value * rightSigns[line];
            filtered[line] = mixLinear(value, filtered[line], pole);
            returns[line] = filtered[line] * gains[line];
            peak = juce::jmax(peak, std::abs(value), std::abs(filtered[line]));
        }

        diffuse(returns);
        room.advance();
        constexpr auto injection = 0.35f * orthogonal;
        for (size_t line = 0; line < size; ++line)
        {
            const auto excitation = (input.left + input.right * rightSigns[line]) * amounts.input * injection;
            lines[line].push(juce::jlimit(-4.0f, 4.0f, excitation + returns[line] * orthogonal));
        }

        constexpr auto outputGain = 0.75f * orthogonal;
        const auto mid = (wet.left + wet.right) * (0.5f * outputGain);
        const auto side = (wet.left - wet.right) * (0.5f * outputGain) * stereo;
        audio.write(i, { input.left * amounts.dry + (mid + side) * amounts.wet,
                         input.right * amounts.dry + (mid - side) * amounts.wet });

        quiet = peak > quietThreshold ? 0 : quiet + 1;
        if (quiet >= holdSamples)
            sleep();
    }
}
}
