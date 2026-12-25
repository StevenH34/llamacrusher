#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

using llama::params::Slot;

class ProcessorTests final : public juce::UnitTest
{
public:
    ProcessorTests() : UnitTest ("Processor", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Exposes the twelve parameters with their defaults");
        {
            LlamaCrusherProcessor proc;
            const auto& parameters = proc.getParameters();
            expectEquals (parameters.size(), llama::params::numAutomatable);

            for (int i = 0; i < parameters.size(); ++i)
            {
                auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameters[i]);
                expect (ranged != nullptr);
                expectEquals (ranged->getParameterID(), juce::String (llama::params::specs()[(size_t) i].id));
                expectWithinAbsoluteError (ranged->getDefaultValue(), llama::params::specs()[(size_t) i].defaultValue, 1.0e-6f);
            }
        }

        beginTest ("Parameter text comes from the spec");
        {
            LlamaCrusherProcessor proc;
            auto* cutoff = proc.getState().getParameter ("cutoff");
            expectEquals (cutoff->getText (0.5f, 32), juce::String ("1278"));
            expectEquals (cutoff->getLabel(), juce::String ("Hz"));
            expectWithinAbsoluteError (cutoff->getValueForText ("1278.1"), 0.5f, 1.0e-3f);

            auto* volume = proc.getState().getParameter ("volume");
            expectEquals (volume->getText (0.0f, 32), juce::String ("-inf"));
        }

        beginTest ("State round-trips, including spare slots");
        {
            LlamaCrusherProcessor source;
            LlamaCrusherProcessor::SlotValues values {};

            for (size_t i = 0; i < values.size(); ++i)
                values[i] = (float) (i % 7) / 7.0f;

            // Switches only hold 0 or 1.
            for (auto s : { Slot::distOn, Slot::filterOn, Slot::compOn, Slot::phat, Slot::masterOn })
                values[(size_t) llama::params::index (s)] = s == Slot::compOn ? 0.0f : 1.0f;
            source.setSlotValues (values);

            juce::MemoryBlock blob;
            source.getStateInformation (blob);

            LlamaCrusherProcessor restored;
            restored.setStateInformation (blob.getData(), (int) blob.getSize());

            const auto back = restored.getSlotValues();

            for (size_t i = 0; i < values.size(); ++i)
                expectWithinAbsoluteError (back[i], values[i], 1.0e-6f);
        }

        beginTest ("Garbage state is ignored");
        {
            LlamaCrusherProcessor proc;
            const auto before = proc.getSlotValues();
            const char junk[] = "not a state";
            proc.setStateInformation (junk, (int) sizeof (junk));
            expect (proc.getSlotValues() == before);
        }

        beginTest ("Clear Preset restores defaults; Randomize leaves switched-off modules alone");
        {
            LlamaCrusherProcessor proc;
            proc.resetToDefaults();   // every module off
            auto values = proc.getSlotValues();
            values[(size_t) llama::params::index (Slot::mech)] = 0.9f;
            values[(size_t) llama::params::index (Slot::cutoff)] = 0.1f;
            proc.setSlotValues (values);

            proc.randomize();   // every module is off
            expect (proc.getSlotValues() == values);

            proc.resetToDefaults();
            expectWithinAbsoluteError (proc.getSlotValues()[(size_t) llama::params::index (Slot::cutoff)], 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (proc.getSlotValues()[(size_t) llama::params::index (Slot::mech)], 0.0f, 1.0e-6f);
        }

        beginTest ("Processes a stereo block");
        {
            LlamaCrusherProcessor proc;
            proc.resetToDefaults();
            proc.setPlayConfigDetails (2, 2, 48000.0, 256);
            proc.prepareToPlay (48000.0, 256);

            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;

            for (int pass = 0; pass < 2; ++pass)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        buffer.setSample (ch, i, 0.25f);

                proc.processBlock (buffer, midi);
            }

            expectWithinAbsoluteError (buffer.getSample (0, 255), 0.25f, 1.0e-6f);
            expectWithinAbsoluteError (buffer.getSample (1, 255), 0.25f, 1.0e-6f);
        }
    }
};

static ProcessorTests processorTests;
