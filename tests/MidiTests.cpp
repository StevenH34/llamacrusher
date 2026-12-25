#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "midi/MidiMap.h"

#include <juce_audio_processors/juce_audio_processors.h>

using llama::midi::MidiMap;
using llama::params::Slot;

namespace
{
    int slot (Slot s) { return llama::params::index (s); }

    float valueOf (LlamaCrusherProcessor& p, Slot s) { return p.getSlotValues()[(size_t) slot (s)]; }

    void runBlock (LlamaCrusherProcessor& p, std::initializer_list<std::pair<int, juce::MidiMessage>> events,
                   int numSamples = 256, float input = 0.25f, juce::AudioBuffer<float>* out = nullptr)
    {
        juce::AudioBuffer<float> buffer (2, numSamples);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample (ch, i, input);

        juce::MidiBuffer midi;
        for (const auto& [position, message] : events)
            midi.addEvent (message, position);

        p.processBlock (buffer, midi);

        if (out != nullptr)
            *out = buffer;
    }

    juce::MidiMessage cc (int number, int value, int channel = 1)
    {
        return juce::MidiMessage::controllerEvent (channel, number, value);
    }

    void prepare (LlamaCrusherProcessor& p)
    {
        p.resetToDefaults();
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
    }
}

//==============================================================================
class MidiMapTests final : public juce::UnitTest
{
public:
    MidiMapTests() : UnitTest ("MIDI map", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Learning assigns the next controller");
        {
            MidiMap map;
            map.arm (slot (Slot::cutoff));
            expectEquals (map.getArmed(), slot (Slot::cutoff));

            expectEquals (map.handleController (74), slot (Slot::cutoff));
            expectEquals (map.getController (slot (Slot::cutoff)), 74);
            expectEquals (map.getArmed(), MidiMap::none);
            expectEquals (map.takeLearned(), slot (Slot::cutoff));
            expectEquals (map.takeLearned(), MidiMap::none);

            expectEquals (map.handleController (75), MidiMap::none);
        }

        beginTest ("A controller drives one parameter at a time");
        {
            MidiMap map;
            map.setController (slot (Slot::mix), 1);
            map.setController (slot (Slot::volume), 1);
            expectEquals (map.getController (slot (Slot::mix)), MidiMap::none);
            expectEquals (map.handleController (1), slot (Slot::volume));

            map.setController (slot (Slot::volume), 7);   // re-learning moves it
            expectEquals (map.handleController (1), MidiMap::none);

            map.setController (slot (Slot::volume), 300);  // out of range forgets
            expectEquals (map.getController (slot (Slot::volume)), MidiMap::none);
        }

        beginTest ("Text form round-trips and ignores junk");
        {
            MidiMap map;
            map.setController (slot (Slot::tube), 21);
            map.setController (slot (Slot::phat), 64);

            MidiMap copy;
            copy.fromText (map.toText());
            expectEquals (copy.getController (slot (Slot::tube)), 21);
            expectEquals (copy.getController (slot (Slot::phat)), 64);
            expectEquals (copy.getController (slot (Slot::mech)), MidiMap::none);

            copy.fromText ("nonsense\nmech 12\nunknownParam 5\nmix abc\nvolume 99\n");
            expectEquals (copy.getController (slot (Slot::mech)), 12);
            expectEquals (copy.getController (slot (Slot::volume)), 99);
            expectEquals (copy.getController (slot (Slot::tube)), MidiMap::none);
        }
    }
};

//==============================================================================
class MidiLearnTests final : public juce::UnitTest
{
public:
    MidiLearnTests() : UnitTest ("MIDI learn", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Learn in the processor, then control the parameter");
        {
            LlamaCrusherProcessor proc;
            prepare (proc);

            proc.startMidiLearn (slot (Slot::cutoff));
            runBlock (proc, { { 10, cc (74, 64) } });

            expectEquals (proc.getMidiMap().getController (slot (Slot::cutoff)), 74);
            expectWithinAbsoluteError (valueOf (proc, Slot::cutoff), 64.0f / 127.0f, 1.0e-6f);

            runBlock (proc, { { 0, cc (74, 127, 9) } });   // any channel
            expectWithinAbsoluteError (valueOf (proc, Slot::cutoff), 1.0f, 1.0e-6f);

            runBlock (proc, { { 0, cc (11, 0) }, { 5, juce::MidiMessage::noteOn (1, 60, 1.0f) } });
            expectWithinAbsoluteError (valueOf (proc, Slot::cutoff), 1.0f, 1.0e-6f);   // unmapped input ignored

            proc.forgetMidi (slot (Slot::cutoff));
            runBlock (proc, { { 0, cc (74, 0) } });
            expectWithinAbsoluteError (valueOf (proc, Slot::cutoff), 1.0f, 1.0e-6f);
        }

        beginTest ("Switches follow controllers too");
        {
            LlamaCrusherProcessor proc;
            prepare (proc);
            proc.getMidiMap().setController (slot (Slot::distOn), 80);

            runBlock (proc, { { 0, cc (80, 127) } });
            expectEquals (valueOf (proc, Slot::distOn), 1.0f);
            runBlock (proc, { { 0, cc (80, 0) } });
            expectEquals (valueOf (proc, Slot::distOn), 0.0f);
        }

        beginTest ("A controller takes effect at its sample position");
        {
            LlamaCrusherProcessor proc;
            prepare (proc);
            proc.getMidiMap().setController (slot (Slot::volume), 7);

            runBlock (proc, {}, 512);   // past the start-up fade-in

            juce::AudioBuffer<float> out;
            runBlock (proc, { { 256, cc (7, 0) } }, 512, 0.25f, &out);

            for (int i = 0; i < 256; ++i)
                expectWithinAbsoluteError (out.getSample (0, i), 0.25f, 1.0e-6f);

            expectLessThan (out.getSample (0, 511), 0.25f);   // ramping down after the event
        }

        beginTest ("Mappings travel with the plug-in state");
        {
            LlamaCrusherProcessor source;
            source.getMidiMap().setController (slot (Slot::mix), 93);

            juce::MemoryBlock blob;
            source.getStateInformation (blob);

            LlamaCrusherProcessor restored;
            restored.setStateInformation (blob.getData(), (int) blob.getSize());
            expectEquals (restored.getMidiMap().getController (slot (Slot::mix)), 93);
        }

        beginTest ("A new instance starts with no mappings");
        {
            // A map file left behind by an older build is ignored, and learning writes no file.
            const auto oldMapFile = LlamaCrusherProcessor::getSettingsFolder().getChildFile ("MidiMap.txt");
            expect (oldMapFile.replaceWithText ("resonance 71\nmix 93\n", false, false, nullptr));

            LlamaCrusherProcessor first;
            prepare (first);
            first.startMidiLearn (slot (Slot::cutoff));
            runBlock (first, { { 0, cc (74, 10) } });
            expectEquals (first.getMidiMap().getController (slot (Slot::cutoff)), 74);

            LlamaCrusherProcessor second;
            for (int i = 0; i < llama::params::numAutomatable; ++i)
                expectEquals (second.getMidiMap().getController (i), MidiMap::none);

            expectEquals (oldMapFile.loadFileAsString(), juce::String ("resonance 71\nmix 93\n"));
            oldMapFile.deleteFile();
        }

        beginTest ("Editor readout follows learning");
        {
            LlamaCrusherProcessor proc;
            prepare (proc);
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& editor = dynamic_cast<LlamaCrusherEditor&> (*base);

            proc.startMidiLearn (slot (Slot::cutoff));
            editor.updateMidiLearnStatus();
            expectEquals (editor.getDisplay().getShownText(), juce::String ("Learn Cutoff: move a control"));

            runBlock (proc, { { 0, cc (74, 30) } });
            editor.updateMidiLearnStatus();
            expectEquals (editor.getDisplay().getShownText(), juce::String ("Cutoff <- CC 74"));
        }
    }
};

static MidiMapTests midiMapTests;
static MidiLearnTests midiLearnTests;
