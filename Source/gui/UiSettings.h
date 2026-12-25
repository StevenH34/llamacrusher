#pragma once

#include "SettingsFolder.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

//==============================================================================
// Preferences shared by every LlamaCrusher instance on the machine, stored in
// <settings folder>/LlamaCrusher.settings (see SettingsFolder.h). Use through
// juce::SharedResourcePointer<UiSettings>.
namespace llama::gui
{

enum class KnobMode
{
    linear,     // drag up/down
    circular    // turn around the knob's centre
};

class UiSettings final : public juce::ChangeBroadcaster
{
public:
    UiSettings()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "LlamaCrusher";
        file = std::make_unique<juce::PropertiesFile> (llama::settings::folder().getChildFile ("LlamaCrusher.settings"), options);
    }

    KnobMode getKnobMode()
    {
        return file->getValue (knobModeKey) == "circular" ? KnobMode::circular : KnobMode::linear;
    }

    void setKnobMode (KnobMode mode)
    {
        file->setValue (knobModeKey, mode == KnobMode::circular ? "circular" : "linear");
        file->saveIfNeeded();

        sendChangeMessage();
    }

private:
    static constexpr const char* knobModeKey = "knobMode";
    std::unique_ptr<juce::PropertiesFile> file;
};

} // namespace llama::gui
