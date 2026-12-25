#pragma once

#include "PluginProcessor.h"
#include "gui/Buttons.h"
#include "gui/Knob.h"
#include "gui/Menus.h"
#include "gui/ModulePanel.h"
#include "gui/PresetDisplay.h"

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The LlamaCrusher front panel. All controls live in a fixed 345 x 373 "content" layout
// that is scaled uniformly when the window is resized, so it stays crisp at any size.
class LlamaCrusherEditor final : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    static constexpr int baseWidth  = 345;
    static constexpr int baseHeight = 373;

    explicit LlamaCrusherEditor (LlamaCrusherProcessor&);
    ~LlamaCrusherEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // For tests and the snapshot tool.
    llama::gui::PresetDisplay& getDisplay() noexcept { return display; }
    std::vector<llama::gui::Knob*> getKnobs();

    // The preset menu, as the readout opens it. Public for tests.
    juce::PopupMenu createPresetMenu();

    // Reflects MIDI learn progress in the readout. Runs on a timer; public for tests.
    void updateMidiLearnStatus();

private:
    class Content final : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
    };

    struct Module
    {
        Module (juce::String title, juce::AudioProcessorValueTreeState&, const char* powerId);

        llama::gui::ModulePanel panel;
        llama::gui::PowerButton power;
        juce::ButtonParameterAttachment powerAttachment;
    };

    void timerCallback() override { updateMidiLearnStatus(); }
    void addKnob (std::unique_ptr<llama::gui::Knob>&, const char* parameterId, const char* caption);
    void addMidiItems (juce::PopupMenu&, llama::gui::Knob&);
    void layout();
    void updateModuleStates();
    void showPresetMenu();
    void loadFromFile();
    void saveToFile (bool wholeBank);
    void renameProgram();
    void stepProgram (int delta);

    LlamaCrusherProcessor& processorRef;
    llama::gui::SharedMenuLook menuLook;
    Content content;

    llama::gui::PresetDisplay display;
    llama::gui::AccentButton randomize { "Randomize" };

    Module distortion, filter, compressor, master;

    std::unique_ptr<llama::gui::Knob> tube, mech, cutoff, resonance, amount, volume, mix;
    llama::gui::PhatButton phat;
    juce::ButtonParameterAttachment phatAttachment;

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> renameWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LlamaCrusherEditor)
};
