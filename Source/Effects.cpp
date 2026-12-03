#include "EffectsTime.h"
#include "AnalysisCapture.h"

#include <juce_dsp/juce_dsp.h>
#include <variant>

namespace stratum::effects
{
namespace
{
class Distortion final : public Effect
{
public:
    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        oversampling.initProcessing(sliceSize);
        latency = juce::roundToInt(oversampling.getLatencyInSamples());
        scratch.setSize(2, sliceSize);
        for (auto& channel : dry)
            channel.prepare(latency + 2);

        drive.reset(rate * 2.0, 0.020);
        pole.reset(rate, 0.020);
        trim.reset(rate, 0.020);
        mix.reset(rate, 0.020);
        reset();
    }

    void reset() noexcept override
    {
        clearHistory();
        mix.setCurrentAndTargetValue(0.0f);
        previousTone = previousDrive = previousTrim = -100.0f;
        initial = true;
    }

    void update(const EffectsSettings& settings, double) noexcept override
    {
        const auto& next = settings.distortion;
        if (next.driveDb != previousDrive)
            set(drive, juce::Decibels::decibelsToGain(next.driveDb), initial);
        if (next.tone != previousTone)
        {
            const auto cutoff = 500.0f * std::pow(40.0f, next.tone);
            set(pole, dampingPole(rate, juce::jmin(cutoff, static_cast<float>(rate) * 0.45f)), initial);
        }
        if (next.outputDb != previousTrim)
            set(trim, juce::Decibels::decibelsToGain(next.outputDb), initial);
        set(mix, next.enabled ? next.mix : 0.0f, initial);
        previousDrive = next.driveDb;
        previousTone = next.tone;
        previousTrim = next.outputDb;
        initial = false;
    }

    void process(AudioSlice audio) noexcept override
    {
        if (mix.getCurrentValue() == 0.0f && mix.getTargetValue() == 0.0f)
        {
            if (running)
                clearHistory();
            drive.skip(audio.count * 2);
            pole.skip(audio.count);
            trim.skip(audio.count);
            return;
        }

        running = true;
        scratch.copyFrom(0, 0, audio.left, audio.count);
        scratch.copyFrom(1, 0, audio.mono() ? audio.left : audio.right, audio.count);
        auto block = juce::dsp::AudioBlock<float>(scratch).getSubBlock(0, static_cast<size_t>(audio.count));
        auto up = oversampling.processSamplesUp(block);
        auto* left = up.getChannelPointer(0);
        auto* right = up.getChannelPointer(1);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const auto gain = drive.getNextValue();
            left[i] = std::tanh(left[i] * gain);
            right[i] = std::tanh(right[i] * gain);
        }
        oversampling.processSamplesDown(block);

        for (int i = 0; i < audio.count; ++i)
        {
            const auto input = audio.read(i);
            const auto amount = mix.getNextValue();
            const auto damping = pole.getNextValue();
            const auto output = trim.getNextValue();
            const std::array<float, 2> original { input.left, input.right };
            std::array<float, 2> result;
            for (size_t ch = 0; ch < result.size(); ++ch)
            {
                const auto delayed = latency == 0 ? original[ch] : dry[ch].read(static_cast<float>(latency));
                dry[ch].push(original[ch]);
                tone[ch] = mixLinear(scratch.getSample(static_cast<int>(ch), i), tone[ch], damping);
                const auto aligned = mixLinear(delayed, tone[ch] * output, amount);
                // Enter and leave the locally aligned wet/dry path smoothly, with exact dry at zero.
                result[ch] = mixLinear(original[ch], aligned, juce::jmin(1.0f, amount * 20.0f));
            }

            audio.write(i, { result[0], result[1] });
        }
    }

    int latencySamples() const noexcept { return latency; }

private:
    void clearHistory() noexcept
    {
        oversampling.reset();
        for (auto& channel : dry)
            channel.reset();
        tone.fill(0.0f);
        running = false;
    }

    juce::dsp::Oversampling<float> oversampling {
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true
    };
    juce::AudioBuffer<float> scratch;
    std::array<Ring, 2> dry;
    std::array<float, 2> tone {};
    juce::LinearSmoothedValue<float> drive, pole, trim, mix;
    double rate = 48000.0;
    int latency = 0;
    float previousTone = -100.0f, previousDrive = -100.0f, previousTrim = -100.0f;
    bool initial = true, running = false;
};

// The accepted stage remains the exclusive route for legacy settings.
// This wrapper confines the provisional paths and their state to qualification.
class DistortionQualification final : public Effect
{
public:
    Effect& stageFor(const EffectsSettings::Distortion& d) noexcept
    {
        if (running || (d.enabled && d.mix > 0.0f && (d.bitcrush || d.preHp || d.postLp)))
            return *this;
        initial = false;
        return legacy;
    }
    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        legacy.prepare(rate);
        filteredClip.prepare(rate);
        localDelay = legacy.latencySamples();
        for (auto* lines : {&alignedDry, &alignedCrush})
            for (auto& line : *lines)
                line.prepare(localDelay + 2);
        for (auto* value : {&engaged, &selectedCrush, &amount, &drive, &trim, &tonePole,
                            &clock, &hpG, &lpG, &hpWet, &lpWet})
            value->reset(rate, 0.020);
        reset();
    }

    void reset() noexcept override
    {
        legacy.reset();
        clearAdvanced();
        engaged.setCurrentAndTargetValue(0);
        initial = true;
    }

    void update(const EffectsSettings& settings, double bpm) noexcept override
    {
        legacy.update(settings, bpm);
        const auto& d = settings.distortion;
        const auto mix = d.enabled ? d.mix : 0.0f;
        const bool advanced = (d.bitcrush || d.preHp || d.postLp) && mix > 0.0f;
        if (!advanced && !running)
        {
            initial = false;
            return;
        }

        // A cold advanced path is prepared once on entry, then remains alive through a fade.
        if (advanced && !running)
        {
            clearAdvanced();
            running = true;
            cold = true;
            warmup = initial ? 0 : localDelay;
        }
        const bool immediate = initial || cold;
        set(engaged, advanced ? 1.0f : 0.0f, initial);
        if (advanced)
        {
            set(selectedCrush, d.bitcrush ? 1.0f : 0.0f, immediate);
            set(amount, mix, immediate);
            set(drive, juce::Decibels::decibelsToGain(d.driveDb), immediate);
            set(trim, juce::Decibels::decibelsToGain(d.outputDb), immediate);
            set(clock, static_cast<float>(std::min<double>(d.crushRate, rate) / rate), immediate);
            set(tonePole, dampingPole(rate, std::min(500.0f * std::pow(40.0f, d.tone), float(rate * .45))), immediate);
            set(hpG, coefficient(d.preHz), immediate);
            set(lpG, coefficient(d.postHz), immediate);
            set(hpWet, d.preHp ? 1.0f : 0.0f, immediate);
            set(lpWet, d.postLp ? 1.0f : 0.0f, immediate);
            codes = (1 << (d.bits - 1)) - 1;
            if (!d.bitcrush || selectedCrush.isSmoothing())
            {
                auto clipSettings = settings;
                clipSettings.distortion.enabled = true;
                clipSettings.distortion.mix = 1.0f;
                clipSettings.distortion.outputDb = 0.0f;
                filteredClip.update(clipSettings, bpm);
            }
            cold = false;
        }
        initial = false;
    }

    void process(AudioSlice slice) noexcept override
    {
        if (!running)
        {
            legacy.process(slice);
            return;
        }

        const bool needClip = selectedCrush.getCurrentValue() < 1 || selectedCrush.isSmoothing();
        const auto channels = slice.mono() ? 1u : 2u;
        for (int i = 0; i < slice.count; ++i)
        {
            const auto x = slice.read(i);
            const auto g = hpG.getNextValue(), w = hpWet.getNextValue();
            dry[0][i] = x.left;
            dry[1][i] = x.right;
            for (size_t ch = 0; ch < channels; ++ch)
            {
                const auto input = dry[ch][i];
                clip[ch][i] = mixLinear(input, input - low(input, g, pre[ch]), w);
                if (w == 0) pre[ch] = 0;
                crushed[ch][i] = clip[ch][i];
                dry[ch][i] = alignedDry[ch].read(static_cast<float>(localDelay));
                alignedDry[ch].push(input);
            }
        }
        if (needClip)
            filteredClip.process({clip[0].data(), slice.mono() ? nullptr : clip[1].data(), slice.count});
        // Keep the exact legacy arm warm during qualified processing so exit can
        // crossfade against a real, aligned Soft Clip history.
        legacy.process(slice);

        for (int i = 0; i < slice.count; ++i)
        {
            const auto clockStep = clock.getNextValue();
            phase += clockStep;
            const bool edge = phase >= 1;
            if (edge) phase -= 1;
            const auto d = drive.getNextValue(), p = tonePole.getNextValue();
            const auto g = lpG.getNextValue(), postMix = lpWet.getNextValue();
            const auto wet = amount.getNextValue(), output = trim.getNextValue();
            const auto character = selectedCrush.getNextValue();
            const auto enabled = warmup > 0 ? 0.0f : engaged.getNextValue();
            if (warmup > 0)
                --warmup;
            const auto old = slice.read(i);
            float result[2] {};
            for (size_t ch = 0; ch < channels; ++ch)
            {
                if (edge)
                    held[ch] = std::round(std::clamp(crushed[ch][i] * d, -1.0f, 1.0f) * codes) / codes;
                tone[ch] = mixLinear(held[ch], tone[ch], p);
                const auto delayedCrush = alignedCrush[ch].read(static_cast<float>(localDelay));
                alignedCrush[ch].push(tone[ch]);
                const auto shaped = mixLinear(clip[ch][i], delayedCrush, character);
                const auto filtered = mixLinear(shaped, low(shaped, g, post[ch]), postMix);
                if (postMix == 0) post[ch] = 0;
                const auto advanced = mixLinear(dry[ch][i], filtered * output, wet);
                result[ch] = mixLinear(ch == 0 ? old.left : old.right, advanced, enabled);
            }
            slice.write(i, {result[0], slice.mono() ? result[0] : result[1]});
        }
        if (engaged.getCurrentValue() == 0 && !engaged.isSmoothing())
            clearAdvanced();
    }

private:
    float coefficient(float hz) const noexcept
    {
        return std::tan(juce::MathConstants<float>::pi * std::min(hz / float(rate), .45f));
    }

    static float low(float x, float g, float& state) noexcept
    {
        const float y = (g * x + state) / (1 + g);
        state = 2 * y - state;
        return y;
    }

    void clearAdvanced() noexcept
    {
        filteredClip.reset();
        for (auto* lines : {&alignedDry, &alignedCrush})
            for (auto& line : *lines)
                line.reset();
        warmup = 0;
        pre.fill(0); post.fill(0); held.fill(0); tone.fill(0);
        phase = 0;
        running = false;
    }

    Distortion legacy, filteredClip;
    std::array<Ring, 2> alignedDry, alignedCrush;
    std::array<std::array<float, sliceSize>, 2> dry {}, clip {}, crushed {};
    std::array<float, 2> pre {}, post {}, held {}, tone {};
    juce::LinearSmoothedValue<float> engaged, selectedCrush, amount, drive, trim, tonePole,
        clock, hpG, lpG, hpWet, lpWet;
    double rate = 48000, phase = 0;
    int codes = 127, localDelay = 0, warmup = 0;
    bool initial = true, running = false, cold = false;
};


class PrecisionDistortion final : public Effect
{
public:
    static constexpr int latency = EffectsRack::precisionLatency;
    explicit PrecisionDistortion() : dryOnly(*this) {}

    Effect& stageFor(const EffectsSettings::Distortion& settings) noexcept
    {
        if (clipOn || crushOn || (settings.enabled && settings.mix > 0.0f))
            return *this;
        return dryOnly;
    }

    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        clip.prepare(rate);
        jassert(clip.latencySamples() == latency);
        for (auto* bank : {&dry, &crushDelay})
            for (auto& line : *bank)
                line.prepare(latency + 2);
        for (auto* smoother : {&mix, &character, &drive, &trim, &clock, &tonePole, &hp, &lp, &hpWet, &lpWet})
            smoother->reset(rate, .020);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& line : dry) line.reset();
        clip.reset();
        clipOn = crushOn = started = false;
        clipLead = crushLead = 0;
        mix.setCurrentAndTargetValue(0);
        character.setCurrentAndTargetValue(0);
        resetCrush();
        pre.fill(0); post.fill(0);
    }

    void update(const EffectsSettings& settings, double bpm) noexcept override
    {
        const auto& d = settings.distortion;
        wantCrush = d.bitcrush;
        wetTarget = d.enabled ? d.mix : 0.0f;
        const bool entering = !clipOn && !crushOn && wetTarget > 0;
        const auto effectiveRate = std::min<double>(d.crushRate, rate);

        if (wetTarget > 0 && wantCrush && !crushOn)
        {
            resetCrush();
            crushOn = true;
            crushLead = started ? latency + static_cast<int>(std::ceil(rate / effectiveRate)) : 0;
        }
        if (wetTarget > 0 && !wantCrush && !clipOn)
        {
            clip.reset();
            clipOn = true;
            clipLead = started ? 256 : 0;
        }
        if (entering)
            character.setCurrentAndTargetValue(wantCrush ? 1.0f : 0.0f);

        const bool immediate = !started || entering;
        set(drive, juce::Decibels::decibelsToGain(d.driveDb), immediate);
        set(trim, juce::Decibels::decibelsToGain(d.outputDb), immediate);
        set(clock, static_cast<float>(effectiveRate / rate), immediate);
        set(tonePole, dampingPole(rate, std::min(500.0f * std::pow(40.0f, d.tone), float(rate * .45))), immediate);
        set(hp, coefficient(d.preHz), immediate);
        set(lp, coefficient(d.postHz), immediate);
        set(hpWet, d.preHp ? 1.0f : 0.0f, immediate);
        set(lpWet, d.postLp ? 1.0f : 0.0f, immediate);
        codes = (1 << (d.bits - 1)) - 1;

        if (!started)
            mix.setCurrentAndTargetValue(wetTarget);
        if (clipOn)
        {
            auto wet = settings;
            wet.distortion.enabled = true;
            wet.distortion.mix = 1;
            wet.distortion.outputDb = 0;
            clip.update(wet, bpm);
        }
    }

    void process(AudioSlice slice) noexcept override
    {
        const size_t channels = slice.mono() ? 1 : 2;
        for (int i = 0; i < slice.count; ++i)
        {
            auto input = slice.read(i);
            const auto delayed = delayDry(input, channels);
            delayedDry[0][i] = delayed.left;
            delayedDry[1][i] = delayed.right;
            const auto g = hp.getNextValue(), level = hpWet.getNextValue();
            for (size_t ch = 0; ch < channels; ++ch)
            {
                const auto x = ch == 0 ? input.left : input.right;
                const auto filtered = mixLinear(x, x - low(x, g, pre[ch]), level);
                if (level == 0) pre[ch] = 0;
                clipBuffer[ch][i] = crushBuffer[ch][i] = filtered;
            }
        }
        if (clipOn)
            clip.process({clipBuffer[0].data(), slice.mono() ? nullptr : clipBuffer[1].data(), slice.count});

        for (int i = 0; i < slice.count; ++i)
        {
            const bool ready = wantCrush ? crushOn && crushLead == 0 : clipOn && clipLead == 0;
            if (wetTarget == 0 || ready || mix.getCurrentValue() > 0)
                mix.setTargetValue(wetTarget);
            if (wetTarget > 0 && ready)
                character.setTargetValue(wantCrush ? 1.0f : 0.0f);
            if (clipLead > 0) --clipLead;
            if (crushLead > 0) --crushLead;
            const auto blend = character.getNextValue(), level = mix.getNextValue(), gain = trim.getNextValue();
            const auto g = lp.getNextValue(), filterMix = lpWet.getNextValue();
            const auto rateStep = clock.getNextValue(), inputGain = drive.getNextValue(), pole = tonePole.getNextValue();
            bool edge = false;
            if (crushOn)
            {
                phase += rateStep;
                edge = phase >= 1;
                if (edge) phase -= 1;
            }
            std::array<float, 2> output {};
            for (size_t ch = 0; ch < channels; ++ch)
            {
                float bit = 0;
                if (crushOn)
                {
                    if (edge)
                        held[ch] = std::round(std::clamp(crushBuffer[ch][i] * inputGain, -1.0f, 1.0f) * codes) / codes;
                    tone[ch] = mixLinear(held[ch], tone[ch], pole);
                    bit = crushDelay[ch].read(float(latency));
                    crushDelay[ch].push(tone[ch]);
                }
                const auto shape = mixLinear(clipOn ? clipBuffer[ch][i] : 0.0f, bit, blend);
                const auto wet = mixLinear(shape, low(shape, g, post[ch]), filterMix);
                if (filterMix == 0) post[ch] = 0;
                output[ch] = mixLinear(delayedDry[ch][i], wet * gain, level);
            }
            slice.write(i, {output[0], slice.mono() ? output[0] : output[1]});
        }
        started = true;
        if (wetTarget == 0 && !mix.isSmoothing())
        {
            clipOn = crushOn = false;
            pre.fill(0); post.fill(0);
        }
        else if (!character.isSmoothing())
        {
            if (wantCrush && character.getCurrentValue() == 1) clipOn = false;
            if (!wantCrush && character.getCurrentValue() == 0) crushOn = false;
        }
    }

private:
    class DryPath final : public Effect
    {
    public:
        explicit DryPath(PrecisionDistortion& o) : owner(o) {}
        void prepare(double) override {}
        void reset() noexcept override {}
        void update(const EffectsSettings&, double) noexcept override {}
        void process(AudioSlice slice) noexcept override
        {
            const size_t channels = slice.mono() ? 1 : 2;
            for (int i = 0; i < slice.count; ++i)
                slice.write(i, owner.delayDry(slice.read(i), channels));
            owner.started |= slice.count != 0;
        }
    private:
        PrecisionDistortion& owner;
    };

    StereoSample delayDry(StereoSample input, size_t channels) noexcept
    {
        const auto left = dry[0].read(float(latency));
        const auto right = channels == 1 ? left : dry[1].read(float(latency));
        dry[0].push(input.left);
        if (channels == 2) dry[1].push(input.right);
        return {left, right};
    }

    float coefficient(float hz) const noexcept
    {
        return std::tan(juce::MathConstants<float>::pi * std::min(hz / float(rate), .45f));
    }

    static float low(float x, float g, float& state) noexcept
    {
        const float y = (g * x + state) / (1 + g);
        state = 2 * y - state;
        return y;
    }

    void resetCrush() noexcept
    {
        for (auto& line : crushDelay) line.reset();
        held.fill(0); tone.fill(0); phase = 0;
    }

    DryPath dryOnly;
    Distortion clip;
    std::array<Ring, 2> dry, crushDelay;
    std::array<std::array<float, sliceSize>, 2> delayedDry {}, clipBuffer {}, crushBuffer {};
    std::array<float, 2> held {}, tone {}, pre {}, post {};
    juce::LinearSmoothedValue<float> mix, character, drive, trim, clock, tonePole, hp, lp, hpWet, lpWet;
    double rate = 48000, phase = 0;
    float wetTarget = 0;
    int clipLead = 0, crushLead = 0, codes = 127;
    bool clipOn = false, crushOn = false, started = false, wantCrush = false;
};

class Chorus final : public Effect
{
public:
    void prepare(double sampleRate) override
    {
        rate = sampleRate;
        for (auto& channel : lines)
            channel.prepare(static_cast<int>(rate * 0.024) + 4);
        speed.reset(rate, 0.025);
        depth.reset(rate, 0.025);
        width.reset(rate, 0.025);
        mix.reset(rate, 0.020);
        reset();
    }

    void reset() noexcept override
    {
        clearHistory();
        phase = 0.0;
        mix.setCurrentAndTargetValue(0.0f);
        initial = true;
    }

    void update(const EffectsSettings& all, double) noexcept override
    {
        const auto& settings = all.chorus;
        set(speed, settings.rate, initial);
        set(depth, settings.depthMs, initial);
        set(width, settings.width, initial);
        set(mix, settings.enabled ? settings.mix : 0.0f, initial);
        initial = false;
    }

    void process(AudioSlice audio) noexcept override
    {
        if (mix.getCurrentValue() == 0.0f && mix.getTargetValue() == 0.0f)
        {
            if (running)
                clearHistory();
            speed.skip(audio.count);
            depth.skip(audio.count);
            width.skip(audio.count);
            return;
        }

        running = true;
        constexpr auto twoPi = juce::MathConstants<double>::twoPi;
        const auto samplesPerMs = static_cast<float>(rate * 0.001);
        for (int i = 0; i < audio.count; ++i)
        {
            const auto input = audio.read(i);
            const auto amount = mix.getNextValue();
            const auto modulation = depth.getNextValue();
            const auto spread = width.getNextValue() * (audio.mono() ? 0.0f : 0.25f);
            const auto leftMs = 12.0f + modulation * static_cast<float>(std::sin(twoPi * (phase + spread)));
            const auto rightMs = 12.0f + modulation * static_cast<float>(std::sin(twoPi * (phase - spread)));
            const StereoSample wet { lines[0].read(leftMs * samplesPerMs), lines[1].read(rightMs * samplesPerMs) };
            lines[0].push(input.left);
            lines[1].push(input.right);
            audio.write(i, { mixLinear(input.left, wet.left, amount), mixLinear(input.right, wet.right, amount) });

            phase += speed.getNextValue() / rate;
            if (phase >= 1.0)
                phase -= 1.0;
        }
    }



private:
    void clearHistory() noexcept
    {
        for (auto& line : lines)
            line.reset();
        running = false;
    }

    std::array<Ring, 2> lines;
    juce::LinearSmoothedValue<float> speed, depth, width, mix;
    double rate = 48000.0, phase = 0.0;
    bool initial = true, running = false;
};
}
}

struct EffectsRack::State
{
    using DistortionStage = std::variant<stratum::effects::DistortionQualification, stratum::effects::PrecisionDistortion>;
    DistortionStage distortion;
    oscira::ParametricEq eq;
    stratum::effects::Chorus chorus;
    stratum::effects::Delay delay;
    stratum::effects::Reverb reverb;
    std::array<stratum::effects::Effect*, 4> order;

    explicit State(bool precision)
        : order { nullptr, &chorus, &delay, &reverb }
    {
        if (precision) distortion.emplace<stratum::effects::PrecisionDistortion>();
        order[0] = std::visit([](auto& stage) -> stratum::effects::Effect* { return &stage; }, distortion);
    }
};

EffectsRack::EffectsRack(bool precision) : state(std::make_unique<State>(precision)) {}
EffectsRack::~EffectsRack() = default;
oscira::EqResponseMailbox& EffectsRack::eqResponse() noexcept { return state->eq.responseMailbox(); }

void EffectsRack::prepare(double sampleRate)
{
    for (auto* effect : state->order)
        effect->prepare(sampleRate);
    state->eq.prepare(sampleRate);
    reportedTail.store(0.0f, std::memory_order_relaxed);
}

void EffectsRack::reset() noexcept
{
    for (auto* effect : state->order)
        effect->reset();
    state->eq.reset();
    reportedTail.store(0.0f, std::memory_order_relaxed);
}

void EffectsRack::process(juce::AudioBuffer<float>& audio, const EffectsSettings& settings, double bpm,
                          oscira::AnalysisCapture* preEq, std::uint64_t token) noexcept
{
    if (audio.getNumChannels() == 0)
        return;

    auto& distortion = std::visit([&](auto& stage) -> stratum::effects::Effect&
    {
        return stage.stageFor(settings.distortion);
    }, state->distortion);
    distortion.update(settings, bpm);
    const auto eqRunning = state->eq.update(settings.eq);
    for (size_t i = 1; i < state->order.size(); ++i)
        state->order[i]->update(settings, bpm);

    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    for (int start = 0; start < audio.getNumSamples(); start += stratum::effects::sliceSize)
    {
        const auto count = juce::jmin(stratum::effects::sliceSize, audio.getNumSamples() - start);
        const stratum::effects::AudioSlice slice { left + start, right == nullptr ? nullptr : right + start, count };
        distortion.process(slice);
        if (preEq != nullptr)
            preEq->capture(token, slice.left, slice.right, static_cast<size_t>(slice.count));
        if (eqRunning)
            state->eq.process(slice.left, slice.right, slice.count);
        for (size_t i = 1; i < state->order.size(); ++i)
            state->order[i]->process(slice);
    }

    state->eq.publishResponse(audio.getNumSamples());
    reportedTail.store(state->delay.tail() + state->reverb.tail(), std::memory_order_relaxed);
}

float EffectsRack::tailEstimate(const EffectsSettings& settings, double bpm) noexcept
{
    using namespace stratum::effects;
    const auto delay = settings.delay.enabled && settings.delay.mix > 0.0f
                     ? Delay::estimate(Delay::seconds(settings.delay, bpm), settings.delay.feedback) : 0.0f;
    const auto reverb = settings.reverb.enabled && settings.reverb.mix > 0.0f ? Reverb::estimate(settings.reverb.decay) : 0.0f;
    return delay + reverb + (settings.chorus.enabled && settings.chorus.mix > 0.0f ? 0.025f : 0.0f)
                          + (settings.distortion.enabled && settings.distortion.mix > 0.0f ? 0.010f : 0.0f);
}
