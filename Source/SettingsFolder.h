#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// Where LlamaCrusher keeps its per-user files (UI settings, preset files):
//
//   macOS     ~/Library/Application Support/LlamaCrusher
//   Windows   %APPDATA%\LlamaCrusher
//   Linux     ~/.config/LlamaCrusher
//
// juce::File::userApplicationDataDirectory is plain ~/Library on macOS, so the Application
// Support part is added here. Tests point everything at a temporary folder instead.
namespace llama::settings
{

inline juce::File& folderOverride()
{
    static juce::File folder;
    return folder;
}

inline void setFolderForTesting (const juce::File& folder) { folderOverride() = folder; }

inline juce::File folder()
{
    if (folderOverride() != juce::File())
        return folderOverride();

    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif

    return base.getChildFile ("LlamaCrusher");
}

// Moves the user's preset files from `legacy` to `current`, once: only when `legacy` is a
// folder and `current` doesn't exist yet. Nothing else is touched. Returns true if it moved.
inline bool migratePresetFolder (const juce::File& legacy, const juce::File& current)
{
    if (! legacy.isDirectory() || current.exists())
        return false;

    return current.getParentDirectory().createDirectory() && legacy.moveFileTo (current);
}

// The default folder for .fxp/.fxb files. Builds up to 0.1.0 used ~/Library/LlamaCrusher/Presets
// on macOS; presets saved there are carried over the first time this is asked for.
inline juce::File presetFolder()
{
    const auto presets = folder().getChildFile ("Presets");

   #if JUCE_MAC
    if (folderOverride() == juce::File())
        migratePresetFolder (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                 .getChildFile ("LlamaCrusher").getChildFile ("Presets"),
                             presets);
   #endif

    return presets;
}

} // namespace llama::settings
