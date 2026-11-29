#include "PluginProcessor.h"
#include "AnalysisPanel.h"

#include <cstring>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace oscira;
void check(bool condition, const char* failure)
{
    if (!condition) throw std::runtime_error(failure);
}

void set(StratumProcessor& synth, const char* id, float native)
{
    auto* parameter = synth.parameters.state.getParameter(id);
    check(parameter != nullptr, "Monitoring fixture ID missing");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(native));
}

struct Fixture
{
    explicit Fixture(double rate = 48000) { synth.prepareToPlay(rate, 512); }
    void select(MonitorSource source) { synth.analysisCapture().select(source); }
    void note(int key, int position, int channel = 1)
    { midi.addEvent(juce::MidiMessage::noteOn(channel, key, 0.8f), position); }
    std::vector<AnalysisCapture::Frame> render(int count)
    {
        audio.setSize(2, count, false, false, true);
        synth.processBlock(audio, midi);
        std::vector<AnalysisCapture::Frame> result(static_cast<size_t>(count));
        result.resize(synth.analysisCapture().read(result.data(), result.size()));
        return result;
    }
    StratumProcessor synth;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio;
};

void oscillatorSignals()
{
    for (int wave = 0; wave < 4; ++wave)
    {
        Fixture item;
        set(item.synth, "oscA.waveform", static_cast<float>(wave));
        set(item.synth, "oscA.level", 72);
        set(item.synth, "ampEnv.attack", 500);
        set(item.synth, "ampEnv.release", 80);
        item.select(MonitorSource::oscillatorA);
        item.note(69, 9);
        const auto first = item.render(450);
        check(first.size() == 450, "Oscillator capture missed split MIDI spans");
        Oscillator reference;
        reference.start(48000, 440, item.synth.parameters.read().oscillators[0]);
        const auto compare = [&](const auto& samples, size_t offset)
        {
            for (size_t i = 0; i < samples.size(); ++i)
            {
                const auto expected = i < offset ? 0 : reference.nextSample();
                check(samples[i].channels == 1 && samples[i].right == 0 && samples[i].left == expected,
                      "Isolated oscillator waveform, level, or placement is inaccurate");
            }
        };
        compare(first, 9);
        for (int i = 0; i < 49; ++i) compare(item.render(512), 0);
        item.midi.addEvent(juce::MidiMessage::noteOff(1, 69), 0);
        compare(item.render(512), 0);
        item.select(MonitorSource::oscillatorB);
        const auto muted = item.render(512);
        check(muted.size() == 512 && std::all_of(muted.begin(), muted.end(), [](const auto& frame) {return frame.left == 0;}),
              "Muted oscillator B was audible at its tap");
    }

    Fixture cancellation(44000), addition(44000);
    for (auto* item : {&cancellation, &addition})
    {
        item->select(MonitorSource::oscillatorA);
        item->note(69, 0);
        item->note(69, item == &cancellation ? 50 : 0, 2);
    }
    const auto opposite = cancellation.render(200);
    const auto same = addition.render(200);
    check(opposite.size() == 200 && same.size() == 200, "Polyphonic capture was incomplete");
    float cancellationPeak = 0, summedPeak = 0;
    for (size_t i = 50; i < same.size(); ++i)
    {
        cancellationPeak = std::max(cancellationPeak, std::abs(opposite[i].left));
        summedPeak = std::max(summedPeak, std::abs(same[i].left));
    }
    check(cancellationPeak < 1e-5f && summedPeak > 1.99f && addition.synth.analysisCapture().takeOverloads() == 1,
          "Oscillator summing normalised, clipped or lost phase cancellation");
    std::cout << "Polyphonic opposite-phase peak " << cancellationPeak << ", in-phase peak " << summedPeak << '\n';
}

void signalBusesAndParity()
{
    Fixture baseline, pre, post, output, oscillatorA, oscillatorB;
    const std::array<Fixture*, 6> fixtures {&baseline, &pre, &post, &output, &oscillatorA, &oscillatorB};
    const std::array<MonitorSource, 6> sources {MonitorSource::off, MonitorSource::preFx, MonitorSource::postFx,
                                               MonitorSource::finalOutput, MonitorSource::oscillatorA, MonitorSource::oscillatorB};
    for (size_t i = 0; i < fixtures.size(); ++i)
    {
        auto& item = *fixtures[i];
        item.select(sources[i]);
        item.synth.finalOutputMeter().setActive(i != 0);
        set(item.synth, "oscA.waveform", 0); set(item.synth, "oscB.waveform", 0); set(item.synth, "oscB.level", 100);
        set(item.synth, "ampEnv.attack", 2);
        for (int channel = 1; channel <= 8; ++channel) item.note(69, 0, channel);
    }
    float stages = 0, tail = 0;
    bool differedAtCeiling = false;
    for (int b = 0; b < 280; ++b)
    {
        const int count = b % 3 == 0 ? 31 : b % 3 == 1 ? 113 : 509;
        if (b == 30)
            for (auto* item : fixtures)
            {
                for (auto* id : {"fx.distortion.enabled", "fx.chorus.enabled", "fx.delay.enabled", "fx.reverb.enabled"})
                    set(item->synth, id, 1);
                set(item->synth, "fx.reverb.decay", 8);
                set(item->synth, "fx.distortion.output", 10);
                set(item->synth, "fx.delay.feedback", 70);
            }
        if (b == 140)
            for (auto* item : fixtures)
                for (int channel = 1; channel <= 8; ++channel) item->midi.addEvent(juce::MidiMessage::noteOff(channel, 69), 0);
        baseline.render(count);
        const auto dry = pre.render(count);
        const auto wet = post.render(count);
        const auto final = output.render(count);
        oscillatorA.render(count);
        oscillatorB.render(count);
        for (auto* item : fixtures)
            for (int ch = 0; ch < 2; ++ch)
                check(std::memcmp(item->audio.getReadPointer(ch), baseline.audio.getReadPointer(ch),
                                  static_cast<size_t>(count) * sizeof(float)) == 0, "A monitoring source changed rendered audio");
        for (size_t i = 0; i < dry.size(); ++i)
        {
            const auto a = dry[i].left, w = wet[i].left, f = final[i].left;
            if (b < 30) check(a == w, "Bypassed effects changed the pre/post bus");
            if (b >= 30) stages = std::max(stages, std::abs(a - w));
            if (b > 220 && std::abs(a) < 1e-7f) tail = std::max(tail, std::abs(w));
            const auto excess = std::abs(w) - 0.8f;
            const auto expected = excess > 0 ? std::copysign(0.8f + 0.2f * excess / (0.2f + excess), w) : w;
            check(f == expected && f == output.audio.getSample(0, static_cast<int>(i)), "Final tap differs from actual post-ceiling output");
            differedAtCeiling = differedAtCeiling || f != w;
        }
    }
    std::cout << "Tap fixture stage/tail/ceiling: " << stages << '/' << tail << '/' << differedAtCeiling << '\n';
    check(stages > 0.005f && tail > 1e-5f && differedAtCeiling, "Fixture did not distinguish pre-FX, tails or ceiling");
    std::cout << "Bus difference " << stages << ", wet-only tail " << tail << "; all five sources bit-identical with capture disabled\n";
}

void meterReference()
{
    auto samplesStorage = std::make_unique<AnalysisCapture>();
    auto& samples = *samplesStorage;
    FinalMeter lane;
    OutputAnalysis reference;
    FinalMeterAnalysis result;
    constexpr double rate = 44100;
    samples.resetStream(rate);
    lane.reset(rate);
    samples.setActive(true);
    lane.setActive(true);
    std::array<float, 221> left {}, right {};
    double maxRms = 0, maxPeak = 0, maxHold = 0;
    long sampleNumber = 0;
    for (int bucket = 0; bucket < 100; ++bucket)
    {
        const int length = bucket % 2 == 0 ? 221 : 220;
        for (int i = 0; i < length; ++i, ++sampleNumber)
        {
            left[static_cast<size_t>(i)] = static_cast<float>(0.4 * std::sin(sampleNumber * 0.022));
            right[static_cast<size_t>(i)] = bucket < 50 ? 0.2f : 0.11f;
        }
        for (auto* input : {&left, &right}) check(std::abs((*input)[0]) < 1, "Reference input clipped");
        samples.capture(left.data(), right.data(), static_cast<size_t>(length));
        lane.capture(left.data(), right.data(), 7);
        lane.capture(left.data() + 7, right.data() + 7, length - 7);
        reference.drain(samples, 0.005, false);
        result.drain(lane, 0.005);
        for (unsigned ch = 0; ch < 2; ++ch)
        {
            if (reference.validRms() && result.validRms())
                maxRms = std::max(maxRms, std::abs(static_cast<double>(reference.meters[ch].rms) - result.meters[ch].rms));
            maxPeak = std::max(maxPeak, std::abs(static_cast<double>(reference.meters[ch].peak) - result.meters[ch].peak));
            maxHold = std::max(maxHold, std::abs(static_cast<double>(reference.meters[ch].hold) - result.meters[ch].hold));
        }
    }
    check(result.validRms() && maxRms < 1e-6 && maxPeak < 1e-6 && maxHold < 1e-6, "Summary meter differs from the sample reference");
    std::cout << "Final summary reference max absolute RMS/peak/hold difference: " << maxRms << '/' << maxPeak << '/' << maxHold
              << " at common 5 ms boundaries\n";

    for (size_t i = 0; i < FinalMeter::capacity + 3; ++i) lane.capture(left.data(), right.data(), 221);
    left.fill(1.05f);
    lane.capture(left.data(), nullptr, 220);
    result.drain(lane, 0.04);
    check(!result.validRms() && result.invalidInterval() && result.overload == 1 && lane.dropped() > 0,
          "Summary loss did not invalidate or preserve the latch");
    samples.select(MonitorSource::oscillatorA);
    samples.capture(left.data(), nullptr, 221);
    result.clearOverload(lane);
    check(result.overload == 0 && samples.takeOverloads() == 1, "Final reset modified the internal latch");
    left.fill(0.25f);
    for (int i = 0; i < 63; ++i)
    {
        lane.capture(left.data(), nullptr, 221);
        result.drain(lane, 0.005);
    }
    check(result.channels == 1 && result.validRms() && result.meters[0].rms == 0.25f && !result.invalidInterval(),
          "Mono summary did not recover with correct weighting");
}

void meterTiming()
{
    FinalMeter lane;
    FinalMeterAnalysis result;
    lane.reset(48000);
    lane.setActive(true);
    std::array<float, 240> impulse {};
    impulse[0] = 0.72f;
    lane.capture(impulse.data(), nullptr, 239);
    result.drain(lane, 0.00498);
    check(!result.validPeak(), "A partial summary was reported as complete");
    lane.capture(impulse.data() + 239, nullptr, 1);
    result.drain(lane, 0.00002);
    check(result.validPeak() && result.meters[0].peak == 0.72f && result.meters[0].hold == 0.72f,
          "The first complete summary did not retain the true sample maximum");
    impulse.fill(0);
    for (int i = 0; i < 199; ++i)
    {
        lane.capture(impulse.data(), nullptr, 240);
        result.drain(lane, 0.005);
    }
    check(result.meters[0].hold == 0.72f, "Peak hold ended before one second");
    lane.capture(impulse.data(), nullptr, 240);
    lane.capture(impulse.data(), nullptr, 240);
    result.drain(lane, 0.01);
    check(result.meters[0].hold < 0.72f, "Peak hold did not start its release");
    std::cout << "Final transient published at first complete 240-sample boundary (5 ms), hold retained through 995 ms and released after 1 s\n";
}

void sessionsAndCursor()
{
    auto tapStorage = std::make_unique<AnalysisCapture>();
    auto& tap = *tapStorage;
    OutputAnalysis analysis;
    std::vector<float> audio(17000, 0.18f);
    tap.resetStream(48000);
    tap.select(MonitorSource::preFx);
    const auto old = tap.token();
    tap.capture(old, audio.data(), audio.data(), 4096);
    tap.select(MonitorSource::oscillatorB);
    tap.capture(old, audio.data(), audio.data(), 4096);
    tap.capture(audio.data(), nullptr, 4095);
    analysis.drain(tap, 0.033, true);
    check(!analysis.validSpectrum() && analysis.channels == 1, "FFT crossed a source or channel boundary");
    tap.capture(audio.data(), nullptr, 1);
    analysis.drain(tap, 0.033, true);
    check(analysis.validSpectrum() && analysis.validScope(), "Selected-source plots failed to warm up");
    tap.capture(audio.data(), nullptr, audio.size());
    analysis.drain(tap, 0.033, true);
    check(!analysis.validSpectrum() && !analysis.validRms() && !analysis.validScope(), "Plot windows survived lost capture frames");
    tap.capture(audio.data(), nullptr, 4096);
    analysis.drain(tap, 0.033, true);
    check(analysis.validScope() && analysis.validSpectrum(), "Selected-source plot did not recover after loss");
    check(AnalysisPanel::spectrumBin(0.0, 20000, 48000.0 / 4096) == 2
          && AnalysisPanel::spectrumBin(std::log(50.) / std::log(1000.), 20000, 48000.0 / 4096) == 85
          && AnalysisPanel::spectrumBin(1.0, 20000, 48000.0 / 4096) == 1706, "Spectrum inspection bin selection is inaccurate");
}
}

void testAdvancedMonitoring()
{
    oscillatorSignals();
    signalBusesAndParity();
    meterReference();
    meterTiming();
    sessionsAndCursor();
    std::cout << "PASS: signal-tap waveforms, gain and phase, source sessions, final meter, independent overload and cursor; capture "
              << sizeof(oscira::AnalysisCapture) << " bytes, summary lane " << sizeof(oscira::FinalMeter)
              << " bytes, summary analysis " << sizeof(oscira::FinalMeterAnalysis) << " bytes\n";
}

void profileMonitorComponents()
{
    using namespace oscira;
    using Clock = std::chrono::steady_clock;
    const auto percentile = [](std::vector<double>& values)
    {
        std::sort(values.begin(), values.end());
        return values[static_cast<size_t>(0.95 * static_cast<double>(values.size()))];
    };
    FinalMeter meter;
    FinalMeterAnalysis consumer;
    meter.reset(192000);
    meter.setActive(true);
    std::array<float, 64> left {}, right {};
    left.fill(0.11f);
    right.fill(-0.18f);
    std::vector<double> summaries;
    for (int i = 0; i < 6000; ++i)
    {
        const auto start = Clock::now();
        meter.capture(left.data(), right.data(), 64);
        summaries.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        if (i % 100 == 0) consumer.drain(meter, 1.0 / 30.0);
    }
    std::cout << "Final producer only, 192 kHz / 64 stereo p95 " << percentile(summaries) << " us\n";

    for (unsigned channels : {1u, 2u})
    {
        OutputAnalysis analyser;
        std::vector<AnalysisCapture::Frame> data(4096);
        std::vector<double> costs;
        for (int repeat = 0; repeat < 400; ++repeat)
        {
            for (size_t i = 0; i < data.size(); ++i)
            {
                const auto value = static_cast<float>(0.5 * std::sin(static_cast<double>(i) * 0.04));
                data[i] = {value, -value, static_cast<std::uint64_t>(repeat) * data.size() + i, 1, 1, 192000, channels};
            }
            analyser.consume(data.data(), data.size(), true, false);
            const auto start = Clock::now();
            analyser.updateSpectrum();
            costs.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        }
        std::cout << "4096-point FFT and spectrum update, " << channels << " channel(s), p95 " << percentile(costs) << " us\n";
    }

    for (auto source : {oscira::MonitorSource::preFx, oscira::MonitorSource::oscillatorA})
    {
        StratumProcessor synth;
        auto layout = synth.getBusesLayout();
        layout.getChannelSet(false, 0) = juce::AudioChannelSet::mono();
        check(synth.setBusesLayout(layout), "Could not set mono benchmark layout");
        synth.prepareToPlay(192000, 64);
        synth.analysisCapture().select(source);
        juce::MidiBuffer midi;
        for (int note = 48; note < 56; ++note) midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);
        juce::AudioBuffer<float> audio(1, 64);
        std::array<oscira::AnalysisCapture::Frame, 64> frames {};
        std::vector<double> times;
        for (int i = 0; i < 6000; ++i)
        {
            const auto start = Clock::now();
            synth.processBlock(audio, midi);
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
            check(synth.analysisCapture().read(frames.data(), frames.size()) == 64, "Mono tap benchmark lost a block");
        }
        std::cout << "Mono tap " << (source == oscira::MonitorSource::preFx ? "Pre-FX" : "Oscillator A")
                  << " 192 kHz / 64, 8 voices, p95 " << percentile(times) << " us\n";
    }
}
