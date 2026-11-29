#include "OutputAnalysis.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>

namespace
{
using namespace oscira;
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void measurements()
{
    auto capture = std::make_unique<AnalysisCapture>();
    capture->setActive(true);
    std::vector<float> left(4096), right(4096);
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (int mode = 0; mode < 8; ++mode)
        {
            OutputAnalysis result;
            capture->resetStream(rate);
            const auto frequencyBin = mode == 3 ? 32.5 : 32.0;
            for (size_t i = 0; i < left.size(); ++i)
            {
                const auto phase = juce::MathConstants<double>::twoPi * frequencyBin * static_cast<double>(i) / 4096.0;
                left[i] = mode == 4 ? 0.5f : mode == 5 ? (i % 2 == 0 ? 0.5f : -0.5f)
                       : mode == 6 ? 0.0f : static_cast<float>(0.5 * std::sin(phase));
                right[i] = mode == 2 ? 0.0f : -left[i];
                if (mode == 7) left[i] += static_cast<float>(0.125 * std::sin(4.0 * phase));
            }
            const auto push = [&](size_t start, size_t count)
            {
                capture->capture(left.data() + start, mode >= 3 || mode == 0 ? nullptr : right.data() + start, count);
                result.drain(*capture, 1.0 / 30.0, true);
            };
            push(0, 4095);
            check(!result.validSpectrum() && !result.validRms(), "Analysis accepted incomplete history");
            push(4095, 1);
            const auto largest = std::max_element(result.spectrum.begin(), result.spectrum.end());
            const auto bin = std::distance(result.spectrum.begin(), largest);
            check(result.validSpectrum() && result.binHz() == rate / 4096.0, "Invalid bin frequency or FFT readiness");
            const auto expected = mode == 2 ? 0.35355339 : mode == 3 ? 0.424413 : mode == 6 ? 0.0 : 0.5;
            check(std::abs(*largest - expected) < 0.0002, "Incorrect calibrated magnitude");
            if (mode == 4 || mode == 5)
            {
                const auto edge = mode == 4 ? 0u : 2048u;
                // Periodic Hann spreads each edge tone into the adjacent doubled interior bin.
                check(std::abs(result.spectrum[edge] - 0.5f) < 0.0002f, "Incorrect DC or Nyquist edge calibration");
                check(mode == 4 ? bin <= 1 : bin >= 2047, "Edge tone appeared at an unrelated frequency");
            }
            else if (mode != 6 && (mode == 3 ? bin != 32 && bin != 33 : bin != 32))
                throw std::runtime_error("Unexpected dominant FFT bin " + std::to_string(bin) + " for case " + std::to_string(mode));
            if (mode == 7) check(std::abs(result.spectrum[128] - 0.125f) < 0.0002f, "Second tone magnitude was inaccurate");
            if (mode == 6) check(std::isinf(OutputAnalysis::decibels(*largest)), "Silence should display minus infinity");
            if (rate == 48000.0 && mode <= 3)
                std::cout << "FFT " << (mode == 0 ? "mono" : mode == 1 ? "anti-phase" : mode == 2 ? "one stereo channel" : "half-bin")
                          << ": " << OutputAnalysis::decibels(*largest) << " dBFS\n";
        }
    }
    OutputAnalysis meter;
    capture->resetStream(48000);
    std::fill(left.begin(), left.end(), 0.5f);
    std::fill(right.begin(), right.end(), 0.25f);
    for (int i = 0; i < 4; ++i)
    {
        capture->capture(left.data(), right.data(), 3600);
        meter.drain(*capture, 0.075, false);
    }
    check(meter.validRms() && meter.validPeak() && meter.meters[0].peak == 0.5f
          && meter.meters[0].rms == 0.5f && meter.meters[1].rms == 0.25f, "Incorrect stereo peak or RMS");
    meter.drain(*capture, 0.1, false);
    check(meter.meters[0].hold == 0.5f && meter.meters[0].peak < 0.39f, "Peak hold and fall were not independent");
    std::cout << "Constant 0.5/0.25 stereo meter RMS: "
              << OutputAnalysis::decibels(meter.meters[0].rms) << " / "
              << OutputAnalysis::decibels(meter.meters[1].rms) << " dBFS\n";

    for (int i = 0; i < 4; ++i) capture->capture(left.data(), right.data(), 4096);
    left[0] = 1.0f;
    capture->capture(left.data(), right.data(), 1);
    meter.drain(*capture, 0.04, true);
    check(!meter.validPeak() && !meter.validRms() && !meter.validSpectrum() && meter.overload == 1u
          && capture->droppedFrames() == 1, "Lag did not invalidate meters or preserve the overload latch");

    capture->setActive(false);
    capture->capture(left.data(), nullptr, 4096);
    capture->setActive(true);
    capture->resetStream(48000);
    for (size_t i = 0; i < left.size(); ++i)
        left[i] = static_cast<float>(0.25 * std::sin(juce::MathConstants<double>::twoPi * 27.5 * static_cast<double>(i) / 48000.0));
    capture->capture(left.data(), nullptr, left.size());
    meter.drain(*capture, 0.03, true);
    check(meter.validScope() && meter.scopeFrames() == 960 && meter.channels == 1 && meter.overload == 0,
          "Scope did not handle a new mono stream and a partial bass cycle");
    check(std::abs(meter.scopeSample(0, 0)) < 0.001f
          && std::abs(meter.scopeSample(436, 0) - 0.25f) < 0.001f, "Scope trigger or actual amplitude changed");
    capture->resetStream(0);
    meter.drain(*capture, 0.04, true);
    check(!meter.validScope() && !meter.validSpectrum() && !meter.validPeak() && !meter.validRms(),
          "Stream stop left stale measurements");
}

void concurrentCapture()
{
    auto capture = std::make_unique<AnalysisCapture>();
    capture->resetStream(96000);
    capture->setActive(true);
    std::atomic<bool> done { false };
    std::thread producer([&] {
        std::array<float, 257> left {}, right {};
        right.fill(-0.25f);
        left.fill(0.25f);
        for (int block = 0; block < 8000; ++block)
            capture->capture(left.data(), right.data(), static_cast<size_t>(block % 258));
        done.store(true, std::memory_order_release);
    });
    std::array<AnalysisCapture::Frame, 113> frames {};
    bool valid = true;
    std::uint64_t previous = 0;
    std::uint64_t session = 0;
    int iterations = 0;
    while (!done.load(std::memory_order_acquire))
    {
        const auto count = capture->read(frames.data(), frames.size());
        for (size_t i = 0; i < count; ++i)
        {
            const auto& f = frames[i];
            valid = valid && f.left == 0.25f && f.right == -0.25f && (f.session != session || f.sequence > previous);
            previous = f.sequence;
            session = f.session;
        }
        if (++iterations % 127 == 0)
        {
            capture->setActive(false);
            capture->setActive(true);
        }
    }
    producer.join();
    check(valid, "Concurrent capture produced torn samples or reordered frames");
}

using Clock = std::chrono::steady_clock;
double micros(Clock::time_point start)
{
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

std::vector<float> render(int mode, double rate, int blockSize, int instances)
{
    std::vector<std::unique_ptr<StratumProcessor>> processors;
    std::vector<std::unique_ptr<OutputAnalysis>> consumers;
    for (int i = 0; i < instances; ++i)
    {
        auto synth = std::make_unique<StratumProcessor>();
        for (auto* id : { "fx.distortion.enabled", "fx.chorus.enabled", "fx.delay.enabled", "fx.reverb.enabled" })
            synth->parameters.state.getParameter(id)->setValueNotifyingHost(1.0f);
        for (auto* id : { "fx.delay.feedback", "fx.reverb.decay" })
            synth->parameters.state.getParameter(id)->setValueNotifyingHost(0.85f);
        synth->prepareToPlay(rate, blockSize);
        synth->analysisCapture().setActive(mode != 0);
        processors.push_back(std::move(synth));
        if (mode != 0) consumers.push_back(std::make_unique<OutputAnalysis>());
    }
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    midi.ensureSize(256);
    std::vector<float> samples;
    const auto blocks = static_cast<int>(rate * 3.0 / blockSize);
    samples.reserve(static_cast<size_t>(blocks * blockSize * 2));
    std::vector<double> times, frames;
    times.reserve(static_cast<size_t>(blocks * instances));
    const auto blocksPerFrame = std::max(1, static_cast<int>(rate / (30 * blockSize)));
    for (int i = 0; i < blocks; ++i)
    {
        for (auto& synth : processors)
        {
            if (i == 0 || i == blocks / 3)
                for (int key = 48; key < 56; ++key)
                    midi.addEvent(i == 0 ? juce::MidiMessage::noteOn(1, key, 0.7f)
                                         : juce::MidiMessage::noteOff(1, key), 0);
            const auto start = Clock::now();
            synth->processBlock(buffer, midi);
            times.push_back(micros(start));
            if (synth == processors.front())
                for (int channel = 0; channel < 2; ++channel)
                    samples.insert(samples.end(), buffer.getReadPointer(channel), buffer.getReadPointer(channel) + blockSize);
        }
        if (mode != 0 && (i + 1) % blocksPerFrame == 0)
        {
            const auto start = Clock::now();
            for (size_t p = 0; p < processors.size(); ++p)
                consumers[p]->drain(processors[p]->analysisCapture(), blocksPerFrame * blockSize / rate, mode == 2);
            frames.push_back(micros(start));
        }
    }
    std::sort(times.begin(), times.end());
    std::sort(frames.begin(), frames.end());
    std::uint64_t drops = 0;
    for (auto& synth : processors) drops += synth->analysisCapture().droppedFrames();
    check(drops == 0, "Nominal analysis refresh dropped capture data");
    std::cout << "Profile " << rate << " Hz / " << blockSize << " samples, " << instances << " instance(s), mode " << mode
              << ": callback median/p95/max " << times[times.size() / 2] << '/' << times[times.size() * 95 / 100]
              << '/' << times.back() << " us, analysis p95/max "
              << (frames.empty() ? 0 : frames[frames.size() * 95 / 100]) << '/'
              << (frames.empty() ? 0 : frames.back()) << " us, dropped " << drops << '\n';
    return samples;
}
}

void testOutputAnalysis()
{
    measurements();
    concurrentCapture();
    for (const auto rate : { 48000.0, 192000.0 })
    {
        const auto count = rate == 48000.0 ? 1 : 3;
        const auto reference = render(0, rate, 64, count);
        for (int mode : {1, 2})
        {
            const auto actual = render(mode, rate, 64, count);
            check(actual.size() == reference.size()
                && std::memcmp(actual.data(), reference.data(), actual.size() * sizeof(float)) == 0,
                "Monitoring changed the rendered audio");
        }
    }
    std::cout << "PASS: deterministic capture, stereo spectrum, scope, meter, overflow and monitoring parity; capture allocation "
              << sizeof(oscira::AnalysisCapture) << " bytes per processor\n";
}
