#pragma once

#include "PatchState.h"

class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    PresetBrowser(PatchState&, juce::File);
    ~PresetBrowser() override;
    void open(bool saveAs);
    void navigate(int direction);
    void save();
    void favorite();
    bool currentIsFavorite() const;
    void resized() override;
    void paint(juce::Graphics&) override;
    std::function<void()> onPatchChange;
    std::function<void()> onSaveAs;

private:
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override;
    void returnKeyPressed(int) override;
    void selectedRowsChanged(int) override;
    void rebuild();
    void filter();
    void loadRow(int);
    void saveNamed();
    void report(const juce::String&, bool changed = false);

    PatchState& patch;
    PresetLibrary library;
    std::vector<PresetLibrary::Entry> entries;
    std::vector<size_t> visible;
    juce::TextEditor search, name, categoryName;
    juce::ComboBox categories, origin;
    juce::ToggleButton favoritesOnly { "Favourites only" };
    juce::ListBox list { "Presets", this };
    juce::TextButton load { "Load" }, star { "Toggle favourite" }, commit { "Save preset" };
    juce::TextButton init { "Load Init" };
    juce::Label status, description;
    bool naming = false;
};
