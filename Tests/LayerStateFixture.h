#pragma once

#include <juce_data_structures/juce_data_structures.h>

inline void removeParametersAddedSinceV070(juce::ValueTree& state)
{
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto id = state.getChild(i).getProperty("id").toString();
        if (id.startsWith("fx.eq.") || id.contains(".unison") || id.startsWith("sub.") || id.startsWith("noise.")
            || id.startsWith("fx.distortion.crush") || id.startsWith("fx.distortion.preHp")
            || id.startsWith("fx.distortion.postLp") || id == "fx.distortion.algorithm")
            state.removeChild(i, nullptr);
    }
}
