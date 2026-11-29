#include "Modulation.h"

#include <cmath>

ModulationValues ModulationFrame::evaluate(float amplitudeEnvelope, float filterEnvelope) const noexcept
{
    if (!active)
        return {};

    const auto sum = [&](ModDestination destination)
    {
        const auto i = static_cast<size_t>(destination) - 1;
        return shared[i] + amplitudeWeights[i] * amplitudeEnvelope + filterWeights[i] * filterEnvelope;
    };

    return { juce::jlimit(-8.0f, 8.0f, sum(ModDestination::cutoff) * 4.0f),
             juce::jlimit(-24.0f, 24.0f, sum(ModDestination::oscillatorAPitch) * 12.0f),
             juce::jlimit(-24.0f, 24.0f, sum(ModDestination::oscillatorBPitch) * 12.0f),
             juce::jlimit(0.0f, 2.0f, 1.0f + sum(ModDestination::amplitude)),
             {sum(ModDestination::oscillatorAPulse) * 0.45f, sum(ModDestination::oscillatorBPulse) * 0.45f} };
}

const ModulationFrame& ModulationBlock::at(int sample) const noexcept
{
    return frames[static_cast<size_t>((sample - start + phase) / Lfo::interval)];
}

bool ModulationBlock::isTick(int sample) const noexcept
{
    return (sample - start + phase) % Lfo::interval == 0;
}

void ModulationEngine::prepare(double sampleRate) noexcept
{
    bpm = 120.0;
    phase = 0;
    initialised = false;
    currentFrame = {};
    for (auto& lfo : lfos)
        lfo.prepare(sampleRate);
    for (auto& source : weights)
        for (auto& weight : source)
        {
            weight.reset(sampleRate / Lfo::interval, 0.015);
            weight.setCurrentAndTargetValue(0.0f);
        }
}

void ModulationEngine::beginBlock(const ModulationSettings& settings, double hostBpm, bool observe) noexcept
{
    if (std::isfinite(hostBpm) && hostBpm > 0.0 && hostBpm <= 1000.0)
        bpm = hostBpm;

    for (size_t i = 0; i < lfos.size(); ++i)
        lfos[i].update(settings.lfos[i], bpm);

    std::array<ModulationFrame::Targets, sourceCount> targets {};
    if (observe) observedRoutes = settings.routes;
    for (const auto& route : settings.routes)
        if (route.source != ModSource::off && route.destination != ModDestination::off)
            targets[static_cast<size_t>(route.source) - 1][static_cast<size_t>(route.destination) - 1] += route.amount;

    for (size_t source = 0; source < weights.size(); ++source)
        for (size_t destination = 0; destination < targets[source].size(); ++destination)
        {
            auto& weight = weights[source][destination];
            if (!initialised)
                weight.setCurrentAndTargetValue(targets[source][destination]);
            else
                weight.setTargetValue(targets[source][destination]);
        }

    initialised = true;
}

ModulationFrame ModulationEngine::tick(oscira::ModulationReading* reading) noexcept
{
    std::array<ModulationFrame::Targets, sourceCount> values {};
    std::array<bool, sourceCount> active {};
    for (size_t source = 0; source < weights.size(); ++source)
        for (size_t destination = 0; destination < values[source].size(); ++destination)
        {
            const auto weight = weights[source][destination].getNextValue();
            values[source][destination] = weight;
            active[source] = active[source] || weight != 0.0f;
        }

    const auto a = lfos[0].tick(active[0], reading == nullptr ? nullptr : &reading->lfos[0]);
    const auto b = lfos[1].tick(active[1], reading == nullptr ? nullptr : &reading->lfos[1]);
    if (reading != nullptr)
    {
        reading->bpm = bpm;
        const auto& routes = observedRoutes;
        for (size_t i = 0; i < routes.size(); ++i)
        {
            const auto& route = routes[i];
            auto& row = reading->routes[i];
            row.source = static_cast<int>(route.source);
            row.destination = static_cast<int>(route.destination);
            if (row.source == 0 || row.destination == 0 || route.amount == 0) continue;
            row.active = true;
            const auto source = static_cast<size_t>(row.source - 1);
            const auto destination = static_cast<size_t>(row.destination - 1);
            row.shared = weights[source][destination].isSmoothing();
            for (size_t j = 0; j < routes.size(); ++j)
                if (i != j && routes[j].source == route.source && routes[j].destination == route.destination
                    && routes[j].amount != 0)
                {
                    row.shared = true;
                    row.follower = row.follower || j < i;
                }
            row.voiceRequired = source >= 2;
            row.contribution = values[source][destination] * (source == 0 ? a : source == 1 ? b : 1.0f);
        }
    }
    ModulationFrame frame;
    frame.active = std::any_of(active.begin(), active.end(), [](bool routed) { return routed; });
    for (size_t i = 0; i < frame.shared.size(); ++i)
        frame.shared[i] = a * values[0][i] + b * values[1][i];
    frame.amplitudeWeights = values[static_cast<size_t>(ModSource::amplitudeEnvelope) - 1];
    frame.filterWeights = values[static_cast<size_t>(ModSource::filterEnvelope) - 1];
    return frame;
}

void ModulationEngine::render(ModulationBlock& block, int start, int count) noexcept
{
    jassert(count > 0 && count <= ModulationBlock::capacity);
    block.start = start;
    block.phase = phase;
    size_t index = 0;
    if (phase != 0)
        block.frames[index++] = currentFrame;

    for (int sample = (Lfo::interval - phase) % Lfo::interval; sample < count; sample += Lfo::interval)
    {
        auto* reading = block.pending != nullptr && block.lastSample - (start + sample) < Lfo::interval ? block.pending : nullptr;
        if (reading != nullptr)
        {
            block.sampleToObserve = start + sample;
            reading->sample += static_cast<std::uint64_t>(start + sample);
        }
        currentFrame = tick(reading);
        block.frames[index++] = currentFrame;
    }

    phase = (phase + count) % Lfo::interval;
}

void ModulatedSynthesiser::renderVoices(juce::AudioBuffer<float>& output, int start, int count)
{
    while (count > 0)
    {
        const auto slice = juce::jmin(count, ModulationBlock::capacity);
        engine.render(block, start, slice);
        if (oscillatorCapture != nullptr)
        {
            std::fill_n(oscillatorScratch.data(), slice, 0.0f);
            block.oscillatorSum = oscillatorScratch.data();
            if (stereoOscillator)
            {
                std::fill_n(oscillatorRightScratch.data(), slice, 0.0f);
                block.oscillatorRight = oscillatorRightScratch.data();
            }
            block.oscillatorSource = oscira::AnalysisCapture::source(oscillatorToken);
        }
        juce::Synthesiser::renderVoices(output, start, slice);
        if (oscillatorCapture != nullptr)
        {
            oscillatorCapture->capture(oscillatorToken, oscillatorScratch.data(),
                                       block.oscillatorRight,
                                       static_cast<size_t>(slice));
            block.oscillatorRight = nullptr;
            block.oscillatorSum = nullptr;
        }
        start += slice;
        count -= slice;
    }
}
