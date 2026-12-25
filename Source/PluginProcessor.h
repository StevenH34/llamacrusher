#pragma once

#include "engine/CrusherEngine.h"
#include "midi/MidiMap.h"
#include "params/ParamSpec.h"
#include "presets/PresetFile.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <random>

//==============================================================================
class LlamaCrusherProcessor final : public juce::AudioProcessor
{
public:
    LlamaCrusherProcessor();
    ~LlamaCrusherProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "LlamaCrusher"; }

    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    // A fixed-size bank of programs. Edits to the current program are kept in its slot when
    // switching away, as in classic VST 2 hosts.
    int getNumPrograms() override { return (int) bank.size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // All 17 preset slots (12 parameters + 5 spare), normalised 0..1, in slot order.
    using SlotValues = llama::presets::SlotValues;

    SlotValues getSlotValues() const;
    void setSlotValues (const SlotValues&);   // message thread; notifies the host

    void randomize();                          // message thread
    void resetToDefaults();                    // "Clear Preset"
    void restoreFactoryBank();

    // .fxp / .fxb. Loading a program file replaces the current program; loading a bank file
    // replaces the bank. Returns an error message on failure.
    juce::String loadPresetData (const void* data, size_t size);
    juce::MemoryBlock savePresetData (bool wholeBank) const;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    //==============================================================================
    // MIDI learn. Mappings belong to this instance: they are saved with the plug-in state, so a
    // session recalls its own, and a new instance starts with none.
    llama::midi::MidiMap& getMidiMap() noexcept { return midiMap; }
    void startMidiLearn (int slot)              { midiMap.arm (slot); }
    void cancelMidiLearn()                      { midiMap.disarm(); }
    void forgetMidi (int slot)                  { midiMap.setController (slot, llama::midi::MidiMap::none); }

    // ~/Library/Application Support/LlamaCrusher on macOS; see SettingsFolder.h.
    static juce::File getSettingsFolder();
    static void setSettingsFolderForTesting (const juce::File&);

    // Editor zoom, remembered with the plug-in state.
    float getUiScale() const noexcept       { return uiScale; }
    void setUiScale (float s) noexcept      { uiScale = juce::jlimit (1.0f, 2.5f, s); }

    static constexpr int stateVersion = 2;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    llama::EngineParams readParams() const noexcept;
    std::vector<llama::presets::Program> bankWithLiveValues() const;
    void applyProgram (int index);
    void processSegment (float* left, float* right, int start, int end);

    juce::AudioProcessorValueTreeState state;
    std::array<std::atomic<float>*, llama::params::numAutomatable> rawValues {};
    std::array<float, llama::params::numSpare> spareValues {};

    std::vector<llama::presets::Program> bank;
    int currentProgram = 0;
    float uiScale = 1.25f;

    llama::CrusherEngine engine;
    llama::midi::MidiMap midiMap;
    std::array<juce::RangedAudioParameter*, llama::params::numAutomatable> parameterObjects {};

    std::mt19937 randomSource { std::random_device{}() };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LlamaCrusherProcessor)
};
