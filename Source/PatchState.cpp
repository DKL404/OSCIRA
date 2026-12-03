#include "PatchState.h"

#include <cmath>

namespace
{
constexpr int maximumPresetBytes = 512 * 1024;
constexpr int maximumPresets = 256;
constexpr auto property = "stratumPatch";

float normalise(float value, float fallback)
{
    return std::isfinite(value) ? juce::jlimit(0.0f, 1.0f, value) : fallback;
}

bool validId(const juce::String& id)
{
    return id.length() == 32 && id.containsOnly("0123456789abcdef") && id.containsAnyOf("123456789abcdef");
}

bool writeAtomically(const juce::File& file, const juce::String& contents)
{
    if (!file.getParentDirectory().createDirectory())
        return false;

    juce::TemporaryFile temporary(file);
    return temporary.getFile().replaceWithText(contents) && temporary.overwriteTargetFileWithTemporary();
}
}

PatchMetadata PatchState::get() const
{
    const juce::ScopedLock lock(metadataLock);
    return metadata;
}

void PatchState::set(PatchMetadata patch)
{
    const juce::ScopedLock lock(metadataLock);
    metadata = std::move(patch);
}

bool PatchState::isMacroTarget(const juce::RangedAudioParameter& parameter) noexcept
{
    return !parameter.isDiscrete() && !parameter.isBoolean();
}

PatchMetadata PatchState::readMetadata(const juce::ValueTree& tree)
{
    PatchMetadata patch;
    const auto encoded = tree.getProperty(property).toString();
    if (encoded.length() > maximumPresetBytes)
        return patch;
    const auto xml = juce::parseXML(encoded);
    if (xml == nullptr || !xml->hasTagName("PATCH") || xml->getIntAttribute("version") != 1)
        return patch;

    patch.name = xml->getStringAttribute("name", "Init").substring(0, 80);
    patch.category = xml->getStringAttribute("category", "Init").substring(0, 40);
    const auto id = xml->getStringAttribute("id");
    patch.id = validId(id) ? id : juce::String();
    patch.baseline = xml->getStringAttribute("baseline").substring(0, 32);
    juce::StringArray seenTargets;
    for (const auto* node : xml->getChildIterator())
    {
        const int index = node->getIntAttribute("index", -1);
        if (!node->hasTagName("MACRO") || !juce::isPositiveAndBelow(index, static_cast<int>(patch.macros.size())))
            continue;
        auto& macro = patch.macros[static_cast<size_t>(index)];
        macro.value = normalise(static_cast<float>(node->getDoubleAttribute("value")), 0.0f);
        for (const auto* target : node->getChildIterator())
        {
            const auto key = target->getStringAttribute("id");
            if (!target->hasTagName("TARGET") || key.isEmpty() || key.length() > 80
                || seenTargets.contains(key) || macro.targets.size() >= 32)
                continue;
            seenTargets.add(key);
            macro.targets.push_back({ key, normalise(static_cast<float>(target->getDoubleAttribute("min")), 0.0f),
                                           normalise(static_cast<float>(target->getDoubleAttribute("max", 1.0)), 1.0f) });
        }
    }
    return patch;
}

void PatchState::writeMetadata(juce::ValueTree& tree, const PatchMetadata& patch)
{
    juce::XmlElement xml("PATCH");
    xml.setAttribute("version", 1);
    xml.setAttribute("name", patch.name);
    xml.setAttribute("category", patch.category);
    xml.setAttribute("id", patch.id);
    xml.setAttribute("baseline", patch.baseline);
    for (size_t i = 0; i < patch.macros.size(); ++i)
    {
        auto* node = xml.createNewChildElement("MACRO");
        node->setAttribute("index", static_cast<int>(i));
        node->setAttribute("value", static_cast<double>(patch.macros[i].value));
        for (const auto& target : patch.macros[i].targets)
        {
            auto* child = node->createNewChildElement("TARGET");
            child->setAttribute("id", target.id);
            child->setAttribute("min", static_cast<double>(target.minimum));
            child->setAttribute("max", static_cast<double>(target.maximum));
        }
    }
    tree.setProperty(property, xml.toString(juce::XmlElement::TextFormat().singleLine()), nullptr);
}

juce::ValueTree PatchState::capture() const
{
    auto tree = parameters.state.copyState();
    writeMetadata(tree, get());
    return tree;
}

bool PatchState::restore(const juce::ValueTree& input)
{
    if (!input.hasType("STRATUM"))
        return false;
    auto next = readMetadata(input);
    for (auto& macro : next.macros)
        macro.targets.erase(std::remove_if(macro.targets.begin(), macro.targets.end(), [this](const auto& target)
        {
            const auto* parameter = parameters.state.getParameter(target.id);
            return parameter == nullptr || !isMacroTarget(*parameter);
        }), macro.targets.end());

    auto tree = input.createCopy();
    tree.removeProperty(property, nullptr);
    parameters.restore(tree);
    if (next.baseline.isEmpty())
        next.baseline = fingerprint(next);
    const juce::ScopedLock lock(metadataLock);
    metadata = std::move(next);
    for (size_t i = 0; i < activeGestures.size(); ++i)
        cancelledGestures[i] = !activeGestures[i].empty();
    return true;
}

void PatchState::resetToDefaults()
{
    auto tree = parameters.state.copyState();
    for (auto child : tree)
        if (const auto* parameter = parameters.state.getParameter(child.getProperty("id").toString()))
            child.setProperty("value", parameter->convertFrom0to1(parameter->getDefaultValue()), nullptr);
    restore(tree);
}

juce::String PatchState::fingerprint(const PatchMetadata& patch) const
{
    // Compare current logical values in a deterministic order rather than serialised tree order.
    juce::StringArray parts;
    const auto tree = parameters.state.copyState();
    for (const auto& child : tree)
        if (const auto* parameter = parameters.state.getParameter(child.getProperty("id").toString()))
            parts.add(parameter->getParameterID() + "=" + juce::String(parameter->getValue(), 7));
    parts.sort(false);
    auto metadataOnly = juce::ValueTree("STRATUM");
    auto comparable = patch;
    comparable.baseline.clear();
    writeMetadata(metadataOnly, comparable);
    parts.add(metadataOnly.getProperty(property).toString());
    return juce::String::toHexString(parts.joinIntoString("\n").hashCode64());
}

bool PatchState::assign(size_t macro, const juce::String& id, float minimum, float maximum)
{
    const auto* parameter = parameters.state.getParameter(id);
    if (parameter == nullptr || !isMacroTarget(*parameter))
        return false;

    const juce::ScopedLock lock(metadataLock);
    if (macro >= metadata.macros.size())
        return false;
    for (size_t i = 0; i < metadata.macros.size(); ++i)
    {
        auto& targets = metadata.macros[i].targets;
        const auto existing = std::find_if(targets.begin(), targets.end(), [&](const auto& item) { return item.id == id; });
        if (existing != targets.end())
        {
            if (i != macro)
                return false;
            existing->minimum = normalise(minimum, 0.0f);
            existing->maximum = normalise(maximum, 1.0f);
            return true;
        }
    }
    auto& targets = metadata.macros[macro].targets;
    if (targets.size() >= 32)
        return false;
    targets.push_back({ id, normalise(minimum, 0.0f), normalise(maximum, 1.0f) });
    return true;
}

void PatchState::remove(size_t macro, const juce::String& id)
{
    const juce::ScopedLock lock(metadataLock);
    auto& targets = metadata.macros.at(macro).targets;
    targets.erase(std::remove_if(targets.begin(), targets.end(), [&](const auto& target) { return target.id == id; }),
                  targets.end());
}

void PatchState::macroGesture(size_t macro, bool start)
{
    std::vector<MacroTarget> targets;
    {
        const juce::ScopedLock lock(metadataLock);
        auto& running = activeGestures.at(macro);
        if (start)
        {
            running = metadata.macros.at(macro).targets;
            targets = running;
        }
        else
        {
            targets = std::move(running);
        }
        cancelledGestures.at(macro) = false;
    }
    for (const auto& target : targets)
        if (auto* parameter = parameters.state.getParameter(target.id))
        {
            if (start) parameter->beginChangeGesture();
            else parameter->endChangeGesture();
        }
}

void PatchState::applyMacro(size_t macro, float value, bool gestureAlreadyOpen)
{
    const auto position = normalise(value, 0.0f);
    std::vector<MacroTarget> targets;
    {
        const juce::ScopedLock lock(metadataLock);
        if (gestureAlreadyOpen && cancelledGestures.at(macro))
            return;
        auto& control = metadata.macros.at(macro);
        control.value = position;
        targets = gestureAlreadyOpen ? activeGestures.at(macro) : control.targets;
    }
    for (const auto& target : targets)
        if (auto* parameter = parameters.state.getParameter(target.id))
        {
            const auto desired = target.minimum + position * (target.maximum - target.minimum);
            const auto snapped = parameter->convertTo0to1(parameter->convertFrom0to1(desired));
            if (!gestureAlreadyOpen) parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(snapped);
            if (!gestureAlreadyOpen) parameter->endChangeGesture();
        }
}

PresetLibrary::PresetLibrary(juce::File location) : directory(std::move(location))
{
    const auto file = directory.getChildFile("favourites.txt");
    if (file.existsAsFile() && file.getSize() <= maximumPresetBytes)
        for (const auto& id : juce::StringArray::fromLines(file.loadFileAsString()))
            if (validId(id))
                favorites.addIfNotAlreadyThere(id);
}

juce::File PresetLibrary::defaultLocation()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("OSCIRA Precision Experimental").getChildFile("Presets");
}

juce::ValueTree PresetLibrary::read(const juce::File& file)
{
    if (!file.existsAsFile() || file.getSize() > maximumPresetBytes)
        return {};
    if (const auto xml = juce::parseXML(file))
        if (xml->hasTagName("STRATUM"))
            return juce::ValueTree::fromXml(*xml);
    return {};
}

std::vector<PresetLibrary::Entry> PresetLibrary::scan() const
{
    std::vector<Entry> entries;
    for (const auto& item : juce::RangedDirectoryIterator(directory, false, "*.stratum", juce::File::findFiles))
    {
        const auto tree = read(item.getFile());
        if (!tree.isValid())
            continue;

        auto patch = PatchState::readMetadata(tree);
        if (validId(patch.id) && item.getFile().getFileNameWithoutExtension() == patch.id)
            entries.push_back({ item.getFile(), std::move(patch) });

        if (entries.size() >= maximumPresets)
            break;
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b)
    {
        const auto byName = a.metadata.name.compareIgnoreCase(b.metadata.name);
        return byName == 0 ? a.metadata.id < b.metadata.id : byName < 0;
    });
    return entries;
}

bool PresetLibrary::contains(const juce::String& id) const
{
    return validId(id) && directory.getChildFile(id + ".stratum").existsAsFile();
}

bool PresetLibrary::save(PatchState& state, const juce::String& name, const juce::String& category, bool saveAs) const
{
    auto patch = state.get();
    patch.name = name.trim().substring(0, 80);
    patch.category = category.trim().substring(0, 40);
    if (patch.name.isEmpty() || patch.category.isEmpty())
        return false;
    if (saveAs || !contains(patch.id))
        patch.id = juce::Uuid().toString();
    patch.baseline = state.fingerprint(patch);
    auto tree = state.capture();
    PatchState::writeMetadata(tree, patch);
    if (!writeAtomically(directory.getChildFile(patch.id + ".stratum"), tree.toXmlString()))
        return false;
    state.set(std::move(patch));
    return true;
}

bool PresetLibrary::load(PatchState& state, const Entry& entry) const
{
    const auto tree = read(entry.file);
    return tree.isValid() && PatchState::readMetadata(tree).id == entry.metadata.id && state.restore(tree);
}

bool PresetLibrary::isFavorite(const juce::String& id) const { return favorites.contains(id); }

bool PresetLibrary::toggleFavorite(const juce::String& id)
{
    if (!contains(id))
        return false;
    auto updated = favorites;
    if (updated.contains(id)) updated.removeString(id);
    else updated.add(id);
    if (!writeAtomically(directory.getChildFile("favourites.txt"), updated.joinIntoString("\n")))
        return false;
    favorites = std::move(updated);
    return true;
}
