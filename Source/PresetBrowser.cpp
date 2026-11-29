#include "PresetBrowser.h"
#include "DarkPrecision.h"

namespace
{
using namespace dark;
using namespace dark::theme;

void editorStyle(juce::TextEditor& field, const char* hint)
{
    field.setTextToShowWhenEmpty(hint, steel);
    field.setFont(font(14.0f));
    field.setColour(juce::TextEditor::backgroundColourId, obsidian);
    field.setColour(juce::TextEditor::textColourId, platinum);
    field.setColour(juce::TextEditor::outlineColourId, titanium);
    field.setColour(juce::TextEditor::focusedOutlineColourId, mint);
    field.setTitle(hint);
}
}

PresetBrowser::PresetBrowser(PatchState& state, juce::File location)
    : patch(state), library(std::move(location))
{
    editorStyle(search, "Search preset name or category");
    editorStyle(name, "Preset name");
    editorStyle(categoryName, "Category");
    categories.setTitle("Preset category");
    list.setRowHeight(35);
    list.setColour(juce::ListBox::backgroundColourId, obsidian);
    list.setColour(juce::ListBox::outlineColourId, titanium);
    list.setOutlineThickness(1);
    status.setColour(juce::Label::textColourId, steel);
    search.onTextChange = [this] { filter(); };
    categories.onChange = [this] { filter(); };
    favoritesOnly.onClick = [this] { filter(); };
    load.onClick = [this] { loadRow(list.getSelectedRow()); };
    star.onClick = [this]
    {
        const auto row = list.getSelectedRow();
        if (!juce::isPositiveAndBelow(row, getNumRows()))
            return report("Select a user preset to change its favourite state.");
        const auto& entry = entries[visible[static_cast<size_t>(row)]];
        if (!library.toggleFavorite(entry.metadata.id))
            return report("Could not set favourite for this preset.");
        report(library.isFavorite(entry.metadata.id) ? "Added to favourites." : "Removed from favourites.", true);
        filter();
    };
    commit.onClick = [this] { saveNamed(); };
    name.onReturnKey = [this] { saveNamed(); };
    categoryName.onReturnKey = [this] { saveNamed(); };
    for (auto* item : std::array<juce::Component*, 10>{
             &search, &name, &categoryName, &categories, &favoritesOnly, &list, &load, &star, &commit, &status })
        addAndMakeVisible(*item);
}

PresetBrowser::~PresetBrowser() { list.setModel(nullptr); }

void PresetBrowser::open(bool saveAs)
{
    naming = saveAs;
    if (naming)
    {
        const auto current = patch.get();
        name.setText(current.id.isEmpty() ? juce::String() : current.name);
        categoryName.setText(current.category == "Init" ? "User" : current.category);
    }
    status.setText({}, juce::dontSendNotification);
    rebuild();
    resized();
}

void PresetBrowser::rebuild()
{
    entries = library.scan();
    entries.insert(entries.begin(), PresetLibrary::Entry {});
    const auto selected = categories.getText();
    juce::StringArray types;
    for (const auto& entry : entries)
        types.addIfNotAlreadyThere(entry.metadata.category);
    types.sort(true);
    categories.clear(juce::dontSendNotification);
    categories.addItem("All categories", 1);
    for (int i = 0; i < types.size(); ++i)
        categories.addItem(types[i], i + 2);
    const auto previous = types.indexOf(selected);
    categories.setSelectedId(previous < 0 ? 1 : previous + 2, juce::dontSendNotification);
    filter();
}

void PresetBrowser::filter()
{
    const auto query = search.getText().trim();
    const auto group = categories.getSelectedId() <= 1 ? juce::String() : categories.getText();
    visible.clear();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& p = entries[i].metadata;
        if ((group.isEmpty() || p.category == group)
            && (query.isEmpty() || p.name.containsIgnoreCase(query) || p.category.containsIgnoreCase(query))
            && (!favoritesOnly.getToggleState() || library.isFavorite(p.id)))
            visible.push_back(i);
    }
    list.updateContent();
    const auto current = patch.get().id;
    const auto found = std::find_if(visible.begin(), visible.end(), [&](size_t i) { return entries[i].metadata.id == current; });
    list.selectRow(visible.empty() ? -1 : found == visible.end() ? 0 : static_cast<int>(std::distance(visible.begin(), found)));
    list.repaint();
}

int PresetBrowser::getNumRows() { return static_cast<int>(visible.size()); }

void PresetBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
    const auto& entry = entries[visible[static_cast<size_t>(row)]];
    g.fillAll(selected ? titanium : row % 2 == 0 ? obsidian : graphite);
    print(g, entry.metadata.name, { 14, 0, width - 185, height }, 14.0f);
    print(g, entry.metadata.category, { width - 160, 0, 110, height }, 12.0f, steel);
    if (library.isFavorite(entry.metadata.id))
        print(g, juce::String::charToString(0x2605), { width - 34, 0, 24, height }, 13.0f, mint);
}

void PresetBrowser::loadRow(int row)
{
    if (!juce::isPositiveAndBelow(row, getNumRows()))
        return report("No preset matches the current filters.");
    const auto& entry = entries[visible[static_cast<size_t>(row)]];
    if (entry.metadata.id.isEmpty())
        patch.resetToDefaults();
    else if (!library.load(patch, entry))
        return report("The preset could not be read.");
    list.selectRow(row);
    report("Loaded " + entry.metadata.name, true);
}

void PresetBrowser::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) { loadRow(row); }
void PresetBrowser::returnKeyPressed(int row) { loadRow(row); }

void PresetBrowser::navigate(int direction)
{
    rebuild();
    if (visible.empty())
        return report("No preset matches the current filters.");
    const auto id = patch.get().id;
    const auto found = std::find_if(visible.begin(), visible.end(), [&](size_t i) { return entries[i].metadata.id == id; });
    const auto count = getNumRows();
    const auto row = found == visible.end() ? (direction > 0 ? 0 : count - 1)
        : (static_cast<int>(std::distance(visible.begin(), found)) + direction + count) % count;
    loadRow(row);
}

void PresetBrowser::save()
{
    const auto current = patch.get();
    if (!library.contains(current.id))
    {
        if (onSaveAs) onSaveAs();
        return;
    }
    report(library.save(patch, current.name, current.category, false) ? "Preset saved." : "Could not save preset.", true);
    rebuild();
}

void PresetBrowser::saveNamed()
{
    if (!library.save(patch, name.getText(), categoryName.getText(), true))
        return report("Enter a name and category, and check that the preset folder is writable.");
    naming = false;
    rebuild();
    resized();
    report("Preset saved.", true);
}

void PresetBrowser::favorite()
{
    const auto success = library.toggleFavorite(patch.get().id);
    report(success ? "Favourite updated." : "Save the preset before adding it to favourites.", true);
    filter();
}

bool PresetBrowser::currentIsFavorite() const { return library.isFavorite(patch.get().id); }

void PresetBrowser::report(const juce::String& message, bool changed)
{
    status.setText(message, juce::dontSendNotification);
    if (changed && onPatchChange) onPatchChange();
}

void PresetBrowser::resized()
{
    auto area = getLocalBounds().reduced(15);
    area.removeFromTop(25);
    auto top = area.removeFromTop(32);
    search.setBounds(top.removeFromLeft(juce::jmin(395, top.getWidth() / 2)));
    top.removeFromLeft(10);
    categories.setBounds(top.removeFromLeft(164));
    favoritesOnly.setBounds(top.removeFromLeft(140));
    area.removeFromTop(10);
    auto bottom = area.removeFromBottom(32);
    load.setBounds(bottom.removeFromLeft(90));
    bottom.removeFromLeft(8);
    star.setBounds(bottom.removeFromLeft(140));
    status.setBounds(bottom.reduced(8, 0));
    area.removeFromBottom(8);
    name.setVisible(naming);
    categoryName.setVisible(naming);
    commit.setVisible(naming);
    if (naming)
    {
        auto form = area.removeFromTop(32);
        name.setBounds(form.removeFromLeft(juce::jmin(300, form.getWidth() / 2)));
        form.removeFromLeft(8);
        categoryName.setBounds(form.removeFromLeft(168));
        form.removeFromLeft(8);
        commit.setBounds(form.removeFromLeft(110));
        area.removeFromTop(8);
    }
    list.setBounds(area);
}

void PresetBrowser::paint(juce::Graphics& g)
{
    plate(g, getLocalBounds().toFloat());
    print(g, naming ? "Save As" : "Preset Browser", { 15, 8, 280, 25 }, 16.0f);
}
