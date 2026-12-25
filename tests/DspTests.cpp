#include "dsp/CutoffCurve.h"
#include "dsp/LinearRamp.h"
#include "dsp/LowpassStage.h"
#include "dsp/RbjLowpass.h"
#include "dsp/SlewFollower.h"
#include "dsp/SoftLimiter.h"
#include "dsp/Waveshapers.h"
#include "params/ParamSpec.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

using namespace llama::dsp;

namespace
{
    float shapeOne (void (*fn) (float*, int, float), float x, float amount)
    {
        fn (&x, 1, amount);
        return x;
    }

    float mech (float x, float a) { return shapeOne (&MechShaper::process, x, a); }
    float tube (float x, float a) { return shapeOne (&TubeShaper::process, x, a); }

    float peakOfSine (RbjLowpass& f, double fs, double hz, int settle, int measure)
    {
        float peak = 0.0f;

        for (int i = 0; i < settle + measure; ++i)
        {
            auto x = (float) std::sin (6.283185307179586 * hz * i / fs);
            f.process (&x, 1);

            if (i >= settle)
                peak = std::max (peak, std::abs (x));
        }

        return peak;
    }
}

class WaveshaperTests final : public juce::UnitTest
{
public:
    WaveshaperTests() : UnitTest ("Waveshapers", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Mech curve");
        expectWithinAbsoluteError (mech (0.1f, 0.5f), 0.6f, 1.0e-6f);
        expectWithinAbsoluteError (mech (0.2f, 0.5f), 0.771429f, 1.0e-5f);
        expectWithinAbsoluteError (mech (1.0f, 0.5f), 1.0f, 1.0e-5f);
        expectWithinAbsoluteError (mech (-1.0f, 0.5f), -1.0f, 1.0e-5f);
        expectWithinAbsoluteError (mech (-0.2f, 0.5f), -0.771429f, 1.0e-5f);

        for (auto x : { -0.95f, -0.5f, 0.0f, 0.3f, 0.8f, 0.99f })
            expectWithinAbsoluteError (mech (x, 0.0f), x, 1.0e-6f);   // identity at amount 0

        beginTest ("Tube curve");
        expectWithinAbsoluteError (tube (0.5f, 0.0f), 0.5f, 1.0e-6f);    // below the knee
        expectWithinAbsoluteError (tube (0.8f, 0.0f), 0.9f, 1.0e-5f);    // bends peaks even at 0
        expectWithinAbsoluteError (tube (1.0f, 0.0f), 1.0f, 1.0e-5f);
        expectWithinAbsoluteError (tube (0.5f, 0.5f), 0.84375f, 1.0e-5f);
        expectWithinAbsoluteError (tube (1.0f / 3.0f, 0.5f), 0.722222f, 1.0e-5f);
        expectWithinAbsoluteError (tube (-0.5f, 0.5f), -0.84375f, 1.0e-5f);
        expectWithinAbsoluteError (tube (1.0f, 1.0f), 1.0f, 1.0e-5f);

        beginTest ("Tube folds back past full scale and keeps the sign");
        // x = 2, drive 1: u = (1 - 1.4/0.4) * 0.707107 = -1.76777, u^2 = 3.125 -> 0.6 + 0.8 * -2.625 = -1.5
        expectWithinAbsoluteError (tube (2.0f, 0.0f), -1.5f, 1.0e-4f);
        expectWithinAbsoluteError (tube (-2.0f, 0.0f), 1.5f, 1.0e-4f);
    }
};

class FilterTests final : public juce::UnitTest
{
public:
    FilterTests() : UnitTest ("Low-pass", "LlamaCrusher") {}

    void runTest() override
    {
        constexpr double fs = 48000.0;

        beginTest ("RBJ low-pass: unity at DC, gain Q at the cutoff, rejects the top");
        for (auto q : { 1.0, 2.0, 7.0 })
        {
            RbjLowpass f;
            f.setCoefficients (fs, 1000.0, q);

            const auto dcGain = (f.getB0() + f.getB1() + f.getB2()) / (1.0f + f.getA1() + f.getA2());
            expectWithinAbsoluteError (dcGain, 1.0f, 1.0e-4f);

            f.reset();
            expectWithinAbsoluteError (peakOfSine (f, fs, 1000.0, 20000, 4800), (float) q, 0.01f * (float) q);

            f.reset();
            expectLessThan (peakOfSine (f, fs, 12000.0, 4000, 4800), 0.05f);
        }

        beginTest ("Runaway state is cleared");
        {
            RbjLowpass f;
            f.setCoefficients (fs, 1000.0, 1.0);
            std::vector<float> big (64, 1.0e6f);
            f.process (big.data(), (int) big.size());
            float zero = 0.0f;
            f.process (&zero, 1);
            expectLessThan (std::abs (zero), 1.0e6f);
        }

        beginTest ("Stage: DC passes, limiter tames resonant overshoot");
        {
            LowpassStage stage;
            stage.prepare ((float) fs);

            std::vector<float> l (64), r (64);
            float lastL = 0.0f;

            for (int block = 0; block < 100; ++block)
            {
                std::fill (l.begin(), l.end(), 0.3f);
                std::fill (r.begin(), r.end(), 0.3f);
                stage.process (l.data(), r.data(), 64, 0.5f, 0.0f);
                lastL = l.back();
            }

            expectWithinAbsoluteError (lastL, 0.3f, 1.0e-3f);

            // A full-scale sine at the resonant peak with Q = 7 would reach 7; the limiter
            // pulls the level back towards 1 within a few milliseconds. Cutoff 1 kHz.
            stage.reset();
            const auto kHz1 = llama::params::hzToCutoff (1000.0f);
            float peakLate = 0.0f;
            int n = 0;

            for (int block = 0; block < 300; ++block)
            {
                for (int i = 0; i < 64; ++i, ++n)
                    l[(size_t) i] = r[(size_t) i] = (float) std::sin (6.283185307179586 * 1000.0 * n / fs);

                stage.process (l.data(), r.data(), 64, kHz1, 1.0f);

                if (block >= 200)
                    for (auto v : l)
                        peakLate = std::max (peakLate, std::abs (v));
            }

            expectLessThan (peakLate, 1.2f);
        }

        beginTest ("Stage: cutoff glides inside a block");
        {
            LowpassStage stage;
            stage.prepare ((float) fs);
            std::vector<float> l (64, 0.0f);
            stage.process (l.data(), nullptr, 64, 0.0f, 0.0f);   // mono path; settles at the 80 Hz floor

            // An impulse with a target far above the previous cutoff: the first chunk still
            // uses the old, low cutoff, so its response is much smaller than an open filter's.
            // (The second block is used so the start-up sweep from -1 is out of the way.)
            std::vector<float> glide (64, 0.0f);
            glide[0] = 1.0f;
            stage.process (glide.data(), nullptr, 64, 1.0f, 0.0f);

            RbjLowpass open;
            open.setCoefficients (fs, 16000.0, 1.0);
            float openFirst = 1.0f;
            open.process (&openFirst, 1);

            expectLessThan (glide[0], openFirst * 0.1f);
        }
    }
};

class DynamicsTests final : public juce::UnitTest
{
public:
    DynamicsTests() : UnitTest ("Dynamics", "LlamaCrusher") {}

    void runTest() override
    {
        beginTest ("Slew follower rises and falls in straight lines");
        {
            SlewFollower f;
            f.setSampleRate (1000.0f);
            f.setTimes (0.01f, 0.02f);   // attack step 0.1, release step 0.05

            // The release step is taken before the attack step, so a rising level climbs by
            // the difference (0.05 per sample here).
            expectWithinAbsoluteError (f.process (1.0f), 0.05f, 1.0e-6f);
            expectWithinAbsoluteError (f.process (1.0f), 0.10f, 1.0e-6f);
            expectWithinAbsoluteError (f.process (-1.0f), 0.15f, 1.0e-6f);   // rectifies

            for (int i = 0; i < 20; ++i)
                f.process (1.0f);

            expectWithinAbsoluteError (f.getLevel(), 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (f.process (0.0f), 0.95f, 1.0e-6f);
            expectWithinAbsoluteError (f.process (0.0f), 0.90f, 1.0e-6f);
        }

        beginTest ("Linear ramp");
        {
            LinearRamp ramp;
            ramp.prepare (1000.0f, 0.01f);   // 10 samples
            ramp.snapTo (0.0f);
            ramp.setTarget (1.0f);
            expectWithinAbsoluteError (ramp.advance (5), 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (ramp.advance (5), 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (ramp.advance (5), 1.0f, 1.0e-6f);
        }

        beginTest ("Soft limiter static curve (Phat)");
        {
            SoftLimiter limiter;
            limiter.prepare (48000.0f);

            std::vector<float> l (64), r (64);

            // First block: drive still uses the previous amount (0), and 0.5 is under the curve.
            std::fill (l.begin(), l.end(), 0.5f);
            std::fill (r.begin(), r.end(), 0.5f);
            limiter.process (l.data(), r.data(), 64, 0.5f, true);
            expectWithinAbsoluteError (l.back(), 0.5f, 1.0e-6f);

            // Second block: drive 2, level 1 -> 0.758411.
            std::fill (l.begin(), l.end(), 0.5f);
            std::fill (r.begin(), r.end(), 0.5f);
            limiter.process (l.data(), r.data(), 64, 0.5f, true);
            expectWithinAbsoluteError (l.back(), 0.758411f, 1.0e-4f);
            expectWithinAbsoluteError (r.back(), 0.758411f, 1.0e-4f);
        }

        beginTest ("Soft limiter reaches the same level through the smoothed detector");
        {
            SoftLimiter limiter;
            limiter.prepare (48000.0f);
            std::vector<float> l (64);

            for (int block = 0; block < 80; ++block)
            {
                std::fill (l.begin(), l.end(), 0.5f);
                limiter.process (l.data(), nullptr, 64, 0.5f, false);
            }

            expectWithinAbsoluteError (l.back(), 0.758411f, 1.0e-3f);
        }

        beginTest ("Soft limiter output stays bounded at maximum drive");
        {
            SoftLimiter limiter;
            limiter.prepare (48000.0f);
            std::vector<float> l (64);
            float peak = 0.0f;

            for (int block = 0; block < 50; ++block)
            {
                for (int i = 0; i < 64; ++i)
                    l[(size_t) i] = 0.9f * (float) std::sin (0.05 * (block * 64 + i));

                limiter.process (l.data(), nullptr, 64, 0.99f, true);

                if (block > 2)
                    for (auto v : l)
                        peak = std::max (peak, std::abs (v));
            }

            expectLessThan (peak, 1.1f);
            expectGreaterThan (peak, 0.5f);
        }
    }
};

static WaveshaperTests waveshaperTests;
static FilterTests filterTests;
static DynamicsTests dynamicsTests;
