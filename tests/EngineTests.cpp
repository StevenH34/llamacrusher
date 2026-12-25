#include "engine/CrusherEngine.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

using namespace llama;
using params::Slot;

namespace
{
    constexpr double fs = 48000.0;
    constexpr int block = 512;

    struct Rig
    {
        explicit Rig (EngineParams startParams) : p (startParams)
        {
            engine.prepare (fs);
            engine.reset (p);
        }

        // Runs `numBlocks` of constant input and returns the last block.
        std::vector<float> runConstant (float value, int numBlocks = 4, bool mono = false)
        {
            std::vector<float> l (block), r (block);

            for (int b = 0; b < numBlocks; ++b)
            {
                std::fill (l.begin(), l.end(), value);
                std::fill (r.begin(), r.end(), value);
                engine.process (l.data(), mono ? nullptr : r.data(), block, p);
            }

            return l;
        }

        EngineParams p;
        CrusherEngine engine;
    };

    EngineParams neutral()
    {
        auto p = EngineParams::defaults();   // all modules off, master on, mix 100 %, 0 dB
        return p;
    }
}

class EngineTests final : public juce::UnitTest
{
public:
    EngineTests() : UnitTest ("Engine", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Neutral settings pass audio through after the fade-in");
        {
            Rig rig (neutral());
            std::vector<float> l (block), r (block), in (block);

            for (int i = 0; i < block; ++i)
                in[(size_t) i] = l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (0.01 * i);

            rig.engine.process (l.data(), r.data(), block, rig.p);

            expectEquals (l[0], 0.0f);   // output gain glides up from 0 over the first sub-block

            for (int i = CrusherEngine::subBlockSize; i < block; ++i)
            {
                expectWithinAbsoluteError (l[(size_t) i], in[(size_t) i], 1.0e-6f);
                expectWithinAbsoluteError (r[(size_t) i], in[(size_t) i], 1.0e-6f);
            }
        }

        beginTest ("Output is hard-clipped at 0.9999");
        {
            Rig rig (neutral());
            const auto out = rig.runConstant (1.5f);
            expectWithinAbsoluteError (out.back(), CrusherEngine::clipLevel, 1.0e-7f);
            expectWithinAbsoluteError (rig.runConstant (-1.5f).back(), -CrusherEngine::clipLevel, 1.0e-7f);
        }

        beginTest ("Master off returns the dry input untouched");
        {
            auto p = neutral();
            p[Slot::masterOn] = 0.0f;
            p[Slot::distOn] = 1.0f;
            p[Slot::mech] = 1.0f;
            p[Slot::volume] = 0.2f;

            Rig rig (p);
            expectEquals (rig.runConstant (1.5f).back(), 1.5f);   // not even clipped
        }

        beginTest ("Mix at 0 gives the dry signal at the output gain");
        {
            auto p = neutral();
            p[Slot::mix] = 0.0f;
            p[Slot::distOn] = 1.0f;
            p[Slot::mech] = 1.0f;
            p[Slot::volume] = 0.78f;

            Rig rig (p);
            expectWithinAbsoluteError (rig.runConstant (0.2f).back(), 0.2f * std::pow (0.78f, 2.737f), 1.0e-6f);
        }

        beginTest ("Tube at exactly 0 is skipped; any amount above 0 engages it");
        {
            auto p = neutral();
            p[Slot::distOn] = 1.0f;

            Rig off (p);
            expectWithinAbsoluteError (off.runConstant (0.8f).back(), 0.8f, 1.0e-6f);

            p[Slot::tube] = 1.0e-6f;
            Rig on (p);
            expectWithinAbsoluteError (on.runConstant (0.8f).back(), 0.9f, 1.0e-4f);
        }

        beginTest ("Distortion switch gates both shapers");
        {
            auto p = neutral();
            p[Slot::mech] = 0.5f;
            p[Slot::tube] = 0.5f;

            Rig rig (p);   // distOn is 0
            expectWithinAbsoluteError (rig.runConstant (0.2f).back(), 0.2f, 1.0e-6f);
        }

        beginTest ("Mech runs before Tube");
        {
            auto p = neutral();
            p[Slot::distOn] = 1.0f;
            p[Slot::mech] = 0.5f;
            p[Slot::tube] = 0.5f;

            // mech(0.2) = 0.771429, then tube: 0.771429*3 = 2.314 -> u = (1-1.714/2.4)*0.707107
            const auto mechOut = 0.75f + (1.2f - 0.75f) * (0.25f / 5.25f);
            const auto y = mechOut * 3.0f;
            const auto u = (1.0f - (y - 0.6f) / 2.4f) * 0.707107f;
            const auto expected = 0.6f + 0.8f * (0.5f - u * u);

            Rig rig (p);
            expectWithinAbsoluteError (rig.runConstant (0.2f).back(), expected, 1.0e-5f);
        }

        beginTest ("Filter passes DC; mono bus works");
        {
            auto p = neutral();
            p[Slot::filterOn] = 1.0f;
            p[Slot::resonance] = 0.3f;

            Rig rig (p);
            expectWithinAbsoluteError (rig.runConstant (0.3f, 20, true).back(), 0.3f, 1.0e-3f);
        }

        beginTest ("Compressor raises quiet material");
        {
            auto p = neutral();
            p[Slot::compOn] = 1.0f;
            p[Slot::phat] = 1.0f;
            p[Slot::compAmount] = 0.5f / params::maxCompAmount;   // real amount 0.5 -> drive 2

            Rig rig (p);
            expectWithinAbsoluteError (rig.runConstant (0.1f).back(), 0.2f, 1.0e-5f);   // under the knee: x2
            expectWithinAbsoluteError (rig.runConstant (0.5f).back(), 0.758411f, 1.0e-4f);
        }

        beginTest ("Parameter changes ramp instead of jumping");
        {
            Rig rig (neutral());
            rig.runConstant (0.5f);

            rig.p[Slot::volume] = 0.0f;
            std::vector<float> l (CrusherEngine::subBlockSize, 0.5f);
            rig.engine.process (l.data(), nullptr, (int) l.size(), rig.p);

            // 64 samples into a 10 ms (480-sample) ramp: still well above silence.
            expectGreaterThan (l.back(), 0.1f);
            expectLessThan (l.back(), 0.5f);

            const auto settled = rig.runConstant (0.5f);
            expectWithinAbsoluteError (settled.back(), 0.0f, 1.0e-6f);
        }

        beginTest ("Odd block sizes");
        {
            auto p = neutral();
            p[Slot::filterOn] = p[Slot::compOn] = p[Slot::distOn] = 1.0f;
            p[Slot::tube] = 0.7f;

            Rig rig (p);
            std::vector<float> l (1000), r (1000);

            for (int n : { 1, 7, 63, 64, 65, 129, 1000 })
            {
                for (int i = 0; i < n; ++i)
                    l[(size_t) i] = r[(size_t) i] = 0.4f * (float) std::sin (0.03 * i);

                rig.engine.process (l.data(), r.data(), n, rig.p);

                for (int i = 0; i < n; ++i)
                    expect (std::isfinite (l[(size_t) i]) && std::abs (l[(size_t) i]) <= CrusherEngine::clipLevel);
            }
        }
    }
};

static EngineTests engineTests;
