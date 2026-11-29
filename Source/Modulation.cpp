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
             juce::jlimit(0.0f, 2.0f, 1.0f + sum(ModDestination::amplitude)) };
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

void ModulationEngine::beginBlock(const ModulationSettings& settings, double hostBpm) noexcept
{
    if (std::isfinite(hostBpm) && hostBpm > 0.0 && hostBpm <= 1000.0)
        bpm = hostBpm;

    for (size_t i = 0; i < lfos.size(); ++i)
        lfos[i].update(settings.lfos[i], bpm);

    std::array<ModulationFrame::Targets, sourceCount> targets {};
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

ModulationFrame ModulationEngine::tick() noexcept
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

    const auto a = lfos[0].tick(active[0]);
    const auto b = lfos[1].tick(active[1]);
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
        currentFrame = tick();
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
        juce::Synthesiser::renderVoices(output, start, slice);
        start += slice;
        count -= slice;
    }
}
