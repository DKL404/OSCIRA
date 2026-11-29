#pragma once

#include <juce_data_structures/juce_data_structures.h>

inline void removeV071Parameters(juce::ValueTree& state)
{
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto id = state.getChild(i).getProperty("id").toString();
        if (id.contains(".unison") || id.startsWith("sub.") || id.startsWith("noise."))
            state.removeChild(i, nullptr);
    }
}
