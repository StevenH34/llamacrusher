#include "engine/CrusherEngine.h"
#include "presets/FactoryPresets.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <limits>
#include <vector>

using namespace llama;
using params::Slot;

namespace
{
    bool allFinite (const std::vector<float>& v, int from, int to)
    {
        for (int i = from; i < to; ++i)
            if (! std::isfinite (v[(size_t) i]))
                return false;
        return true;
    }
}

class RobustnessTests final : public juce::UnitTest
{
public:
    RobustnessTests() : UnitTest ("Robustness", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Random automation, block sizes and sample rates stay finite and clipped");
        {
            juce::Random rng (2026);

            for (auto fs : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
            {
                CrusherEngine engine;
                engine.prepare (fs);

                auto p = EngineParams::defaults();
                engine.reset (p);

                std::vector<float> l (4096), r (4096);
                bool ok = true;

                for (int block = 0; block < 200; ++block)
                {
                    if (rng.nextInt (4) == 0)
                    {
                        for (auto& v : p.values)
                            v = rng.nextFloat();

                        // Master On crossfades to the unclipped dry signal; keep it on here so
                        // the clip bound applies to every sample.
                        p[Slot::masterOn] = 1.0f;
                    }

                    const auto n = 1 + rng.nextInt (4096);

                    for (int i = 0; i < n; ++i)
                    {
                        l[(size_t) i] = (rng.nextFloat() * 2.0f - 1.0f) * 3.0f;   // includes heavy overs
                        r[(size_t) i] = (rng.nextFloat() * 2.0f - 1.0f) * 3.0f;
                    }

                    engine.process (l.data(), r.data(), n, p);

                    for (int i = 0; i < n; ++i)
                    {
                        ok = ok && std::isfinite (l[(size_t) i]) && std::abs (l[(size_t) i]) <= CrusherEngine::clipLevel;
                    }
                }

                expect (ok, "sample rate " + juce::String (fs));
            }
        }

        beginTest ("Recovers after NaN and infinity in the input");
        {
            for (const auto& preset : presets::factoryPresets())
            {
                EngineParams p;
                std::copy_n (preset.values.begin(), p.values.size(), p.values.begin());

                CrusherEngine engine;
                engine.prepare (48000.0);
                engine.reset (p);

                std::vector<float> l (512), r (512);

                for (int block = 0; block < 40; ++block)
                {
                    for (int i = 0; i < 512; ++i)
                        l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (0.02 * (block * 512 + i));

                    if (block == 5)
                    {
                        l[100] = std::numeric_limits<float>::quiet_NaN();
                        r[200] = std::numeric_limits<float>::infinity();
                        l[300] = -std::numeric_limits<float>::infinity();
                    }

                    engine.process (l.data(), r.data(), 512, p);
                }

                expect (allFinite (l, 0, 512) && allFinite (r, 0, 512), preset.name);
            }
        }

        beginTest ("Silence in, silence out (no denormal tails)");
        {
            auto p = presets::factoryPresets()[18];   // everything on
            EngineParams ep;
            std::copy_n (p.values.begin(), ep.values.size(), ep.values.begin());

            CrusherEngine engine;
            engine.prepare (48000.0);
            engine.reset (ep);

            std::vector<float> l (512, 0.5f), r (512, 0.5f);
            engine.process (l.data(), r.data(), 512, ep);

            float tail = 1.0f;
            for (int block = 0; block < 400; ++block)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                engine.process (l.data(), r.data(), 512, ep);
                tail = std::abs (l.back());
            }

            expectLessThan (tail, 1.0e-20f);
            expect (std::fpclassify (tail) != FP_SUBNORMAL);
        }
    }
};

static RobustnessTests robustnessTests;
