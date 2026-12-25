#pragma once

#include "dsp/SlewFollower.h"

#include <algorithm>
#include <cmath>

//==============================================================================
// The "Compressor": drives the signal by 1/(1-amount) into a soft-knee gain computer with an
// instant attack and a very short recovery. In Phat mode the detector sees raw peaks; otherwise
// it goes through a slew follower, which is smoother on clean material.
namespace llama::dsp
{

class SoftLimiter
{
public:
    void prepare (float newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        detector.setTimes (0.03f, 0.08f);
        detector.setSampleRate (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        detector.reset();
        gain = 1.0f;
        recoveryStep = 0.0f;
        previousAmount = 0.0f;
    }

    // `amount` is the real 0..0.99 amount. The drive for this block uses the previous block's
    // amount, so a change takes effect one block later. `r` may be null for mono.
    void process (float* l, float* r, int numSamples, float amount, bool phat) noexcept
    {
        const auto drive = 1.0f / (1.0f - previousAmount);

        for (int i = 0; i < numSamples; ++i)
        {
            auto left = l[i] * drive;
            auto right = r != nullptr ? r[i] * drive : 0.0f;

            auto level = r != nullptr ? std::max (std::abs (l[i]), std::abs (r[i])) : std::abs (l[i]);

            if (! phat)
                level = detector.process (level);

            level *= drive;

            if (level > knee)
            {
                const auto u = (1.0f - (level - knee) / (drive - knee)) * halfRoot2;
                const auto target = (knee + 1.38f * (0.5f - u * u)) / level;

                if (target < gain)
                {
                    gain = target;
                    recoveryStep = (1.0f - gain) / (recoverySeconds * sampleRate);
                }
            }

            if (gain < 1.0f)
            {
                left *= gain;
                right *= gain;
                gain += recoveryStep;
            }

            l[i] = left;

            if (r != nullptr)
                r[i] = right;
        }

        // Recover from non-finite input rather than staying stuck.
        if (! std::isfinite (gain) || ! std::isfinite (recoveryStep))
        {
            gain = 1.0f;
            recoveryStep = 0.0f;
        }

        if (! std::isfinite (detector.getLevel()))
            detector.reset();

        previousAmount = std::isfinite (amount) ? std::clamp (amount, 0.0f, maxAmount) : 0.0f;
    }

    float getGain() const noexcept { return gain; }

    static constexpr float knee = 0.31f;
    static constexpr float maxAmount = 0.99f;
    static constexpr float recoverySeconds = 0.00025f;
    static constexpr float halfRoot2 = 0.707107f;

private:
    SlewFollower detector;
    float sampleRate = 44100.0f;
    float gain = 1.0f, recoveryStep = 0.0f;
    float previousAmount = 0.0f;
};

} // namespace llama::dsp
