#include "params/ParamSpec.h"
#include "params/Randomizer.h"

#include <juce_core/juce_core.h>

#include <random>

using namespace llama;
using params::Kind;
using params::Slot;

class ParamSpecTests final : public juce::UnitTest
{
public:
    ParamSpecTests() : UnitTest ("Parameter spec", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Slot table matches the preset layout");
        expectEquals (params::numAutomatable, 12);
        expectEquals (params::numSlots, 17);
        expectEquals (juce::String (params::spec (Slot::cutoff).id), juce::String ("cutoff"));
        expectEquals (params::spec (Slot::cutoff).defaultValue, 0.5f);
        expectEquals (params::spec (Slot::masterOn).defaultValue, 1.0f);
        expectEquals (params::spec (Slot::mix).defaultValue, 1.0f);
        expectEquals (params::spec (Slot::volume).defaultValue, 1.0f);
        expectEquals (params::spec (Slot::tube).defaultValue, 0.0f);

        beginTest ("Cutoff mapping");
        expectWithinAbsoluteError (params::cutoffToHz (0.0f), 80.0f, 1.0e-3f);
        expectWithinAbsoluteError (params::cutoffToHz (1.0f), 16000.0f, 1.0e-3f);
        expectWithinAbsoluteError (params::cutoffToHz (0.5f), 1278.10f, 0.05f);
        expectWithinAbsoluteError (params::cutoffToHz (0.75f), 2476.20f, 0.05f);
        expectWithinAbsoluteError (params::cutoffToHz (0.99f), 8040.0f, 0.05f);

        for (auto p : { 0.1f, 0.3f, 0.5f, 0.8f, 0.95f })
            expectWithinAbsoluteError (params::hzToCutoff (params::cutoffToHz (p)), p, 1.0e-4f);

        beginTest ("Value mappings");
        expectWithinAbsoluteError (params::compAmount (1.0f), 0.99f, 1.0e-6f);
        expectWithinAbsoluteError (params::volumeToGain (1.0f), 1.0f, 1.0e-6f);
        expectWithinAbsoluteError (params::volumeToGain (0.5f), std::pow (0.5f, 2.737f), 1.0e-6f);

        beginTest ("Display text");
        expectEquals (juce::String (params::toText (Kind::toggle, 1.0f)), juce::String ("On"));
        expectEquals (juce::String (params::toText (Kind::toggle, 0.0f)), juce::String ("Off"));
        expectEquals (juce::String (params::toText (Kind::percent, 0.75f)), juce::String ("75"));
        expectEquals (juce::String (params::toText (Kind::cutoffHz, 0.5f)), juce::String ("1278"));
        expectEquals (juce::String (params::toText (Kind::compressionDb, 0.0f)), juce::String ("0"));
        expectEquals (juce::String (params::toText (Kind::compressionDb, 1.0f)), juce::String ("-40"));
        expectEquals (juce::String (params::toText (Kind::volumeDb, 1.0f)), juce::String ("0"));
        expectEquals (juce::String (params::toText (Kind::volumeDb, 0.78f)), juce::String ("-6"));
        expectEquals (juce::String (params::toText (Kind::volumeDb, 0.0f)), juce::String ("-inf"));

        beginTest ("Text parsing");
        expectWithinAbsoluteError (params::fromText (Kind::percent, "40").value_or (-1.0f), 0.4f, 1.0e-6f);
        expectWithinAbsoluteError (params::fromText (Kind::cutoffHz, "1278.1").value_or (-1.0f), 0.5f, 1.0e-3f);
        expectWithinAbsoluteError (params::fromText (Kind::compressionDb, "-40").value_or (-1.0f), 1.0f, 1.0e-4f);
        expectWithinAbsoluteError (params::fromText (Kind::volumeDb, "0").value_or (-1.0f), 1.0f, 1.0e-6f);
        expectWithinAbsoluteError (params::fromText (Kind::volumeDb, "-inf").value_or (-1.0f), 0.0f, 1.0e-6f);
        expectEquals (params::fromText (Kind::toggle, "On").value_or (-1.0f), 1.0f);
        expect (! params::fromText (Kind::percent, "abc").has_value());

        for (auto v : { 0.2f, 0.5f, 0.9f })
        {
            const auto text = params::toText (Kind::volumeDb, v);
            const auto back = params::fromText (Kind::volumeDb, text).value_or (-1.0f);
            expectEquals (juce::String (params::toText (Kind::volumeDb, back)), juce::String (text));
        }
    }
};

class RandomizerTests final : public juce::UnitTest
{
public:
    RandomizerTests() : UnitTest ("Randomizer", "LlamaCrusher") {}

    void runTest() override
    {
        std::mt19937 rng (1234);
        params::Randomizer<std::mt19937> randomizer (rng);

        beginTest ("Modules that are off are untouched");
        {
            auto p = EngineParams::defaults();
            p[Slot::mech] = 0.33f;
            p[Slot::cutoff] = 0.44f;
            p[Slot::compAmount] = 0.55f;

            const auto out = randomizer.apply (p);
            expect (out.values == p.values);
        }

        beginTest ("Modules that are on get valid values");
        {
            auto p = EngineParams::defaults();
            p[Slot::distOn] = p[Slot::filterOn] = p[Slot::compOn] = 1.0f;

            int mechZeros = 0, tubeZeros = 0, phatOn = 0;
            constexpr int trials = 4000;

            for (int i = 0; i < trials; ++i)
            {
                const auto out = randomizer.apply (p);

                for (auto v : out.values)
                    expect (v >= 0.0f && v <= 1.0f);

                expect (out[Slot::phat] < 0.001f || out[Slot::phat] > 0.999f);

                mechZeros += out[Slot::mech] <= 0.0f ? 1 : 0;
                tubeZeros += out[Slot::tube] <= 0.0f ? 1 : 0;
                phatOn += out[Slot::phat] > 0.5f ? 1 : 0;

                // Switches themselves never change.
                expect (out.isOn (Slot::distOn) && out.isOn (Slot::filterOn) && out.isOn (Slot::compOn));
                expectEquals (out[Slot::volume], p[Slot::volume]);
            }

            // Zero-mean Gaussians clamped at 0 land on 0 about half of the time.
            expect (std::abs ((float) mechZeros / trials - 0.5f) < 0.05f, "mech zero rate " + juce::String (mechZeros));
            expect (std::abs ((float) tubeZeros / trials - 0.5f) < 0.05f, "tube zero rate " + juce::String (tubeZeros));
            expect (std::abs ((float) phatOn / trials - 0.5f) < 0.05f, "phat rate " + juce::String (phatOn));
        }
    }
};

static ParamSpecTests paramSpecTests;
static RandomizerTests randomizerTests;
