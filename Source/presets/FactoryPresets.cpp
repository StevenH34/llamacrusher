#include "presets/FactoryPresets.h"

namespace llama::presets
{

namespace
{
    // Readable description of one preset. Switched-off modules keep neutral knob positions.
    struct Design
    {
        const char* name;
        float mech = 0.0f, tube = 0.0f;                          // distortion is on if either is > 0
        bool filter = false; float cutoff = 0.5f, resonance = 0.0f;
        bool comp = false;   float amount = 0.0f; bool phat = false;
        float mix = 1.0f, volume = 1.0f;
    };

    Program build (const Design& d)
    {
        using params::Slot;
        Program p;
        p.name = d.name;

        auto set = [&p] (Slot s, float v) { p.values[(size_t) params::index (s)] = v; };

        set (Slot::distOn,     d.mech > 0.0f || d.tube > 0.0f ? 1.0f : 0.0f);
        set (Slot::mech,       d.mech);
        set (Slot::tube,       d.tube);
        set (Slot::filterOn,   d.filter ? 1.0f : 0.0f);
        set (Slot::cutoff,     d.cutoff);
        set (Slot::resonance,  d.resonance);
        set (Slot::compOn,     d.comp ? 1.0f : 0.0f);
        set (Slot::compAmount, d.amount);
        set (Slot::phat,       d.phat ? 1.0f : 0.0f);
        set (Slot::masterOn,   1.0f);
        set (Slot::mix,        d.mix);
        set (Slot::volume,     d.volume);
        return p;
    }

    // Volumes are level-matched with tools/level_match.py: on its mixed drum/bass/chord test
    // signal, each preset's output RMS equals the input RMS within 0.1 dB.
    const Design designs[] = {
        //  name               mech   tube  filt  cutoff  res   comp  amount phat   mix    vol
        { "Warm Glow",         0.00f, 0.30f, false, 0.50f, 0.00f, true, 0.40f, false, 1.00f, 0.700f },
        { "Tape Kiss",         0.00f, 0.15f, true,  0.92f, 0.05f, true, 0.35f, false, 1.00f, 0.750f },
        { "Drum Bus Glue",     0.00f, 0.10f, false, 0.50f, 0.00f, true, 0.60f, true,  1.00f, 0.760f },
        { "Kick Thump",        0.55f, 0.00f, true,  0.35f, 0.30f, true, 0.55f, true,  1.00f, 0.650f },
        { "Snare Snap",        0.35f, 0.20f, true,  0.88f, 0.10f, true, 0.70f, true,  1.00f, 0.630f },
        { "Bass Weight",       0.00f, 0.45f, true,  0.45f, 0.20f, true, 0.50f, false, 1.00f, 0.680f },
        { "Sub Rumble",        0.25f, 0.00f, true,  0.22f, 0.45f, true, 0.45f, false, 1.00f, 0.665f },
        { "Fuzz Box",          0.90f, 0.70f, true,  0.70f, 0.15f, true, 0.80f, true,  1.00f, 0.615f },
        { "Lo-Fi Radio",       0.40f, 0.00f, true,  0.58f, 0.65f, true, 0.65f, true,  1.00f, 0.650f },
        { "Squelch Sweep",     0.00f, 0.25f, true,  0.50f, 0.95f, true, 0.30f, false, 1.00f, 0.715f },
        { "Crunch Rhythm",     0.45f, 0.55f, true,  0.80f, 0.10f, true, 0.60f, true,  1.00f, 0.620f },
        { "Lead Scream",       0.70f, 0.90f, true,  0.85f, 0.40f, true, 0.75f, true,  1.00f, 0.615f },
        { "Parallel Smash",    0.80f, 0.40f, false, 0.50f, 0.00f, true, 0.90f, true,  0.45f, 0.755f },
        { "Velvet Vocal",      0.00f, 0.12f, true,  0.95f, 0.00f, true, 0.45f, false, 0.80f, 0.780f },
        { "Dark Room",         0.00f, 0.00f, true,  0.30f, 0.10f, true, 0.35f, false, 1.00f, 0.865f },
        { "Broken Speaker",    1.00f, 0.00f, true,  0.40f, 0.55f, true, 0.50f, true,  0.70f, 0.715f },
        { "Gentle Limiter",    0.00f, 0.00f, false, 0.50f, 0.00f, true, 0.25f, false, 1.00f, 0.900f },
        { "Wah Peak",          0.00f, 0.35f, true,  0.62f, 0.85f, true, 0.40f, false, 1.00f, 0.690f },
        { "Full Tilt",         0.85f, 1.00f, true,  0.75f, 0.60f, true, 0.95f, true,  1.00f, 0.615f },
        { "Clean Slate",       0.00f, 0.00f, false, 0.50f, 0.00f, false, 0.00f, false, 1.00f, 1.000f },
    };
}

const std::vector<Program>& factoryPresets()
{
    static const std::vector<Program> bank = []
    {
        std::vector<Program> programs;
        for (const auto& d : designs)
            programs.push_back (build (d));
        return programs;
    }();

    return bank;
}

Program cleanSlate()
{
    return build ({ "Clean Slate" });
}

} // namespace llama::presets
