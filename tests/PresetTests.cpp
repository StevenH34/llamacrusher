#include "PluginProcessor.h"
#include "engine/CrusherEngine.h"
#include "presets/FactoryPresets.h"
#include "presets/PresetFile.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstring>
#include <set>

using namespace llama;
using params::Slot;

namespace
{
    // Builds files in the documented FXP/FXB layouts, independent of the code under test.
    struct Bytes
    {
        void be32 (uint32_t u)       { for (int s = 24; s >= 0; s -= 8) data.push_back ((uint8_t) (u >> s)); }
        void le32 (uint32_t u)       { for (int s = 0; s <= 24; s += 8) data.push_back ((uint8_t) (u >> s)); }
        void tag (const char* t)     { for (int i = 0; i < 4; ++i) data.push_back ((uint8_t) t[i]); }
        void leF (float f)           { uint32_t u; std::memcpy (&u, &f, 4); le32 (u); }
        void beF (float f)           { uint32_t u; std::memcpy (&u, &f, 4); be32 (u); }
        void str (const char* s)     { while (*s) data.push_back ((uint8_t) *s++); data.push_back (0); }
        void fixed (const char* s, size_t n) { for (size_t i = 0; i < n; ++i) data.push_back (i < std::strlen (s) ? (uint8_t) s[i] : 0); }
        void zeros (size_t n)        { data.insert (data.end(), n, 0); }
        void append (const Bytes& b) { data.insert (data.end(), b.data.begin(), b.data.end()); }
        void patchSize()             { const auto n = (uint32_t) data.size() - 8; for (int i = 0; i < 4; ++i) data[4 + (size_t) i] = (uint8_t) (n >> (24 - 8 * i)); }

        std::vector<uint8_t> data;
    };

    Bytes record (const char* name, std::initializer_list<float> values, float version = 1.0f)
    {
        Bytes b;
        b.leF (version);
        b.str (name);
        b.le32 ((uint32_t) values.size());
        for (auto v : values) b.leF (v);
        return b;
    }

    Bytes chunkBank (const char* fxId, const std::vector<Bytes>& records)
    {
        Bytes chunk;
        for (const auto& r : records) chunk.append (r);

        Bytes b;
        b.tag ("CcnK"); b.be32 (0); b.tag ("FBCh"); b.be32 (1); b.tag (fxId); b.be32 (1);
        b.be32 ((uint32_t) records.size());
        b.zeros (128);
        b.be32 ((uint32_t) chunk.data.size());
        b.append (chunk);
        b.patchSize();
        return b;
    }

    Bytes paramProgram (const char* fxId, const char* name, std::initializer_list<float> values)
    {
        Bytes b;
        b.tag ("CcnK"); b.be32 (0); b.tag ("FxCk"); b.be32 (1); b.tag (fxId); b.be32 (1);
        b.be32 ((uint32_t) values.size());
        b.fixed (name, 28);
        for (auto v : values) b.beF (v);
        b.patchSize();
        return b;
    }

    std::optional<presets::ReadResult> read (const Bytes& b, std::string* error = nullptr)
    {
        return presets::readFile (b.data.data(), b.data.size(), error);
    }

    presets::Program sampleProgram (const char* name)
    {
        presets::Program p;
        p.name = name;
        for (size_t i = 0; i < p.values.size(); ++i)
            p.values[i] = (float) ((i * 37) % 101) / 100.0f;
        return p;
    }

    const juce::File installedLegacyBank { "/Library/Application Support/Camel Audio/CamelCrusherData/CamelCrusherPresetsA.fxb" };
}

//==============================================================================
class PresetFileTests final : public juce::UnitTest
{
public:
    PresetFileTests() : UnitTest ("Preset files", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Program file round-trips under our own fxID");
        {
            const auto original = sampleProgram ("Round Trip");
            const auto bytes = presets::writeProgramFile (original);

            expect (std::memcmp (bytes.data(), "CcnK", 4) == 0);
            expect (std::memcmp (bytes.data() + 8, "FPCh", 4) == 0);
            expect (std::memcmp (bytes.data() + 16, "Llcr", 4) == 0);

            const auto back = presets::readFile (bytes.data(), bytes.size());
            expect (back.has_value());
            expect (! back->isBank);
            expect (back->origin == presets::Origin::llamaCrusher);
            expectEquals (juce::String (back->programs.front().name), juce::String ("Round Trip"));
            expect (back->programs.front().values == original.values);
        }

        beginTest ("Bank file round-trips with the current program");
        {
            std::vector<presets::Program> programs;
            for (int i = 0; i < 5; ++i)
                programs.push_back (sampleProgram (("P" + std::to_string (i)).c_str()));
            programs[3].values[0] = 1.0f;

            const auto bytes = presets::writeBankFile (programs, 3);
            expect (std::memcmp (bytes.data() + 8, "FBCh", 4) == 0);

            const auto back = presets::readFile (bytes.data(), bytes.size());
            expect (back.has_value() && back->isBank);
            expectEquals (back->currentProgram, 3);
            expectEquals ((int) back->programs.size(), 5);

            for (size_t i = 0; i < programs.size(); ++i)
            {
                expectEquals (juce::String (back->programs[i].name), juce::String (programs[i].name));
                expect (back->programs[i].values == programs[i].values);
            }
        }

        beginTest ("Legacy chunk bank imports one-to-one");
        {
            const auto file = chunkBank ("CaCr", { record ("Alpha", { 1, 0.25f, 0.5f, 1, 0.75f }),
                                                    record ("Beta",  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0.6f, 0, 0, 0, 0, 0 }) });
            const auto back = read (file);

            expect (back.has_value() && back->isBank);
            expect (back->origin == presets::Origin::legacyImport);
            expectEquals ((int) back->programs.size(), 2);
            expectEquals (juce::String (back->programs[0].name), juce::String ("Alpha"));
            expectEquals (back->programs[0].values[1], 0.25f);
            expectEquals (back->programs[0].values[4], 0.75f);
            expectEquals (back->programs[0].values[5], 0.0f);   // missing slots are 0
            expectEquals (back->programs[1].values[11], 0.6f);
        }

        beginTest ("Parameter-list program and bank variants import");
        {
            const auto single = read (paramProgram ("CaCr", "Listed", { 1.0f, 0.5f, 0.25f }));
            expect (single.has_value() && ! single->isBank);
            expectEquals (juce::String (single->programs[0].name), juce::String ("Listed"));
            expectEquals (single->programs[0].values[2], 0.25f);

            Bytes bank;
            bank.tag ("CcnK"); bank.be32 (0); bank.tag ("FxBk"); bank.be32 (1); bank.tag ("Llcr"); bank.be32 (1);
            bank.be32 (2);
            bank.zeros (128);
            bank.append (paramProgram ("Llcr", "One", { 0.1f }));
            bank.append (paramProgram ("Llcr", "Two", { 0.2f, 0.3f }));
            bank.patchSize();

            const auto back = read (bank);
            expect (back.has_value() && back->isBank);
            expectEquals ((int) back->programs.size(), 2);
            expectEquals (juce::String (back->programs[1].name), juce::String ("Two"));
            expectEquals (back->programs[1].values[1], 0.3f);
        }

        beginTest ("Bad files are rejected with a reason");
        {
            std::string error;

            expect (! read (chunkBank ("Abcd", { record ("X", { 0.5f }) }), &error).has_value());
            expect (error.find ("different plug-in") != std::string::npos);

            std::vector<float> tooMany (18, 0.5f);
            Bytes big;
            big.leF (1.0f); big.str ("Big"); big.le32 (18);
            for (auto v : tooMany) big.leF (v);
            expect (! read (chunkBank ("Llcr", { big })).has_value());

            expect (! read (chunkBank ("Llcr", { record ("Neg", { 0.5f }, -1.0f) })).has_value());

            auto truncated = chunkBank ("Llcr", { record ("Cut", { 0.1f, 0.2f, 0.3f }) });
            truncated.data.resize (truncated.data.size() - 6);
            expect (! read (truncated).has_value());

            expect (! presets::readFile (nullptr, 0, &error).has_value());

            const uint8_t junk[40] = { 'n', 'o', 'p', 'e' };
            expect (! presets::readFile (junk, sizeof (junk)).has_value());
        }

        beginTest ("Non-finite and out-of-range values are sanitised");
        {
            const auto back = read (chunkBank ("Llcr", { record ("Odd", { std::nanf (""), 2.0f, -1.0f, INFINITY }) }));
            expect (back.has_value());
            const auto& v = back->programs[0].values;
            expectEquals (v[0], 0.0f);
            expectEquals (v[1], 1.0f);
            expectEquals (v[2], 0.0f);
            expectEquals (v[3], 0.0f);
        }

        beginTest ("Installed legacy bank imports (local only)");
        {
            if (! installedLegacyBank.existsAsFile())
            {
                logMessage ("  skipped: no installed legacy bank on this machine");
            }
            else
            {
                juce::MemoryBlock data;
                installedLegacyBank.loadFileAsData (data);
                const auto back = presets::readFile (static_cast<const uint8_t*> (data.getData()), data.getSize());

                expect (back.has_value() && back->isBank);
                expectEquals ((int) back->programs.size(), 20);
                expect (back->origin == presets::Origin::legacyImport);
            }
        }
    }
};

//==============================================================================
class FactoryPresetTests final : public juce::UnitTest
{
public:
    FactoryPresetTests() : UnitTest ("Factory presets", "LlamaCrusher") {}

    void runTest() override
    {
        const auto& bank = presets::factoryPresets();

        beginTest ("Bank shape and value ranges");
        {
            expectEquals ((int) bank.size(), 20);
            std::set<std::string> names;

            for (const auto& p : bank)
            {
                expect (! p.name.empty() && p.name.size() <= 24, p.name);
                names.insert (p.name);

                for (auto v : p.values)
                    expect (v >= 0.0f && v <= 1.0f, p.name);

                for (auto s : { Slot::distOn, Slot::filterOn, Slot::compOn, Slot::phat, Slot::masterOn })
                {
                    const auto v = p.values[(size_t) params::index (s)];
                    expect (v == 0.0f || v == 1.0f, p.name);
                }

                for (int i = params::numAutomatable; i < params::numSlots; ++i)
                    expectEquals (p.values[(size_t) i], 0.0f);

                expectEquals (p.values[(size_t) params::index (Slot::masterOn)], 1.0f);
            }

            expectEquals ((int) names.size(), (int) bank.size());   // unique names
        }

        beginTest ("Every preset produces a healthy level");
        {
            constexpr double fs = 48000.0;
            constexpr int n = 48000;
            juce::Random rng (99);

            std::vector<float> source ((size_t) n);
            for (int i = 0; i < n; ++i)
                source[(size_t) i] = 0.25f * (float) std::sin (0.0131 * i) + 0.15f * (rng.nextFloat() * 2.0f - 1.0f);

            for (const auto& p : bank)
            {
                EngineParams ep;
                std::copy_n (p.values.begin(), ep.values.size(), ep.values.begin());

                CrusherEngine engine;
                engine.prepare (fs);
                engine.reset (ep);

                auto l = source, r = source;
                engine.process (l.data(), r.data(), n, ep);

                double sum = 0.0;
                bool finite = true;

                for (int i = n / 4; i < n; ++i)
                {
                    finite = finite && std::isfinite (l[(size_t) i]);
                    sum += (double) l[(size_t) i] * l[(size_t) i];
                }

                const auto rmsDb = 10.0 * std::log10 (sum / (double) (n - n / 4) + 1.0e-20);
                expect (finite, p.name);
                expect (rmsDb > -30.0 && rmsDb < -3.0, p.name + " rms " + std::to_string (rmsDb));
            }
        }

        beginTest ("No factory preset duplicates the legacy bank (local only)");
        {
            if (! installedLegacyBank.existsAsFile())
            {
                logMessage ("  skipped: no installed legacy bank on this machine");
            }
            else
            {
                juce::MemoryBlock data;
                installedLegacyBank.loadFileAsData (data);
                const auto legacy = presets::readFile (static_cast<const uint8_t*> (data.getData()), data.getSize());
                expect (legacy.has_value());

                for (const auto& ours : bank)
                {
                    for (const auto& theirs : legacy->programs)
                    {
                        expect (! juce::String (ours.name).equalsIgnoreCase (juce::String (theirs.name)), ours.name);

                        float distance = 0.0f;
                        for (int i = 0; i < params::numAutomatable; ++i)
                            distance = std::max (distance, std::abs (ours.values[(size_t) i] - theirs.values[(size_t) i]));

                        expect (distance > 0.05f, ours.name + " is too close to a legacy program");
                    }
                }
            }
        }
    }
};

//==============================================================================
class ProgramBankTests final : public juce::UnitTest
{
public:
    ProgramBankTests() : UnitTest ("Program bank", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Starts on the first factory program");
        {
            LlamaCrusherProcessor proc;
            expectEquals (proc.getNumPrograms(), 20);
            expectEquals (proc.getCurrentProgram(), 0);
            expectEquals (proc.getProgramName (0), juce::String (presets::factoryPresets()[0].name));
            expect (proc.getSlotValues() == presets::factoryPresets()[0].values);
        }

        beginTest ("Switching programs loads them; edits stay with their program");
        {
            LlamaCrusherProcessor proc;
            proc.setCurrentProgram (5);
            expect (proc.getSlotValues() == presets::factoryPresets()[5].values);

            auto edited = proc.getSlotValues();
            edited[(size_t) params::index (Slot::volume)] = 0.123f;
            proc.setSlotValues (edited);

            proc.setCurrentProgram (6);
            expect (proc.getSlotValues() == presets::factoryPresets()[6].values);

            proc.setCurrentProgram (5);
            expectWithinAbsoluteError (proc.getSlotValues()[(size_t) params::index (Slot::volume)], 0.123f, 1.0e-6f);

            proc.restoreFactoryBank();
            proc.setCurrentProgram (5);
            expect (proc.getSlotValues() == presets::factoryPresets()[5].values);
        }

        beginTest ("Renaming");
        {
            LlamaCrusherProcessor proc;
            proc.changeProgramName (2, "My Program");
            expectEquals (proc.getProgramName (2), juce::String ("My Program"));
        }

        beginTest ("Plug-in state keeps the bank and the current program");
        {
            LlamaCrusherProcessor source;
            source.setCurrentProgram (7);
            source.changeProgramName (7, "Renamed");
            auto edited = source.getSlotValues();
            edited[(size_t) params::index (Slot::cutoff)] = 0.321f;
            source.setSlotValues (edited);

            juce::MemoryBlock blob;
            source.getStateInformation (blob);

            LlamaCrusherProcessor restored;
            restored.setStateInformation (blob.getData(), (int) blob.getSize());

            expectEquals (restored.getCurrentProgram(), 7);
            expectEquals (restored.getProgramName (7), juce::String ("Renamed"));
            expectWithinAbsoluteError (restored.getSlotValues()[(size_t) params::index (Slot::cutoff)], 0.321f, 1.0e-6f);

            restored.setCurrentProgram (8);
            restored.setCurrentProgram (7);
            expectWithinAbsoluteError (restored.getSlotValues()[(size_t) params::index (Slot::cutoff)], 0.321f, 1.0e-6f);
        }

        beginTest ("Saving and loading .fxp and .fxb through the processor");
        {
            LlamaCrusherProcessor source;
            source.setCurrentProgram (3);
            const auto programFile = source.savePresetData (false);
            const auto bankFile = source.savePresetData (true);

            LlamaCrusherProcessor target;
            target.setCurrentProgram (10);
            expect (target.loadPresetData (programFile.getData(), programFile.getSize()).isEmpty());
            expectEquals (target.getCurrentProgram(), 10);   // a program file replaces the current slot
            expectEquals (target.getProgramName (10), source.getProgramName (3));
            expect (target.getSlotValues() == source.getSlotValues());

            LlamaCrusherProcessor bankTarget;
            expect (bankTarget.loadPresetData (bankFile.getData(), bankFile.getSize()).isEmpty());
            expectEquals (bankTarget.getCurrentProgram(), 3);
            expect (bankTarget.getSlotValues() == source.getSlotValues());
        }

        beginTest ("A short legacy bank fills the rest with empty programs");
        {
            LlamaCrusherProcessor proc;
            const auto file = chunkBank ("CaCr", { record ("Only One", { 1, 0.4f, 0, 0, 0.5f, 0, 0, 0, 0, 1, 1, 0.9f }) });

            expect (proc.loadPresetData (file.data.data(), file.data.size()).isEmpty());
            expectEquals (proc.getProgramName (0), juce::String ("Only One"));
            expectEquals (proc.getProgramName (1), juce::String ("Empty"));
            expectWithinAbsoluteError (proc.getSlotValues()[(size_t) params::index (Slot::mech)], 0.4f, 1.0e-6f);

            // Saving afterwards writes our own format, never the legacy one.
            const auto saved = proc.savePresetData (true);
            expect (std::memcmp (static_cast<const char*> (saved.getData()) + 16, "Llcr", 4) == 0);
        }

        beginTest ("Garbage is reported and changes nothing");
        {
            LlamaCrusherProcessor proc;
            const auto before = proc.getSlotValues();
            const char junk[] = "definitely not a preset file, but long enough";
            expect (proc.loadPresetData (junk, sizeof (junk)).isNotEmpty());
            expect (proc.getSlotValues() == before);
        }
    }
};

static PresetFileTests presetFileTests;
static FactoryPresetTests factoryPresetTests;
static ProgramBankTests programBankTests;
