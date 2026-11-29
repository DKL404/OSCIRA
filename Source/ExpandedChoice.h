#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// One visual selector, two independent host lanes. Legacy writes remain parked
// while the override is active. Writes to the unchanged lane are omitted.
class ExpandedChoice
{
public:
    ExpandedChoice(juce::ComboBox& control, juce::AudioParameterChoice& base, juce::AudioParameterChoice& expanded)
        : box(control), legacy(base), overrideChoice(expanded),
          legacyAttachment(base, [this](float) { refresh(); }),
          overrideAttachment(expanded, [this](float) { refresh(); })
    {
        box.addItemList(base.choices, 1);
        for (int i = 1; i < expanded.choices.size(); ++i)
            box.addItem(expanded.choices[i], base.choices.size() + i);
        box.setTitle(base.getName(64));
        box.setTooltip("Expanded choices override the legacy automation lane. Selecting a legacy choice resumes that lane.");
        box.onChange = [this]
        {
            const auto selected = box.getSelectedId() - 1;
            if (selected < 0) return;
            const auto legacyCount = legacy.choices.size();
            if (selected < legacyCount)
            {
                if (selected != legacy.getIndex()) legacyAttachment.setValueAsCompleteGesture(static_cast<float>(selected));
                if (overrideChoice.getIndex() != 0) overrideAttachment.setValueAsCompleteGesture(0);
            }
            else
            {
                const auto index = selected - legacyCount + 1;
                if (index != overrideChoice.getIndex()) overrideAttachment.setValueAsCompleteGesture(static_cast<float>(index));
            }
            refresh();
        };
        refresh();
    }

    ~ExpandedChoice() { box.onChange = {}; }
    std::function<void()> onChanged;

private:
    void refresh()
    {
        const auto index = overrideChoice.getIndex();
        box.setSelectedId(index == 0 ? legacy.getIndex() + 1 : legacy.choices.size() + index, juce::dontSendNotification);
        if (onChanged) onChanged();
    }

    juce::ComboBox& box;
    juce::AudioParameterChoice& legacy;
    juce::AudioParameterChoice& overrideChoice;
    juce::ParameterAttachment legacyAttachment, overrideAttachment;
};
