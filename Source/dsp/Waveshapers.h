#pragma once

#include <cmath>

//==============================================================================
// Memoryless distortion curves. Both map an input of ±1 to ±1 for any amount.
namespace llama::dsp
{

// Pre-gain followed by a linear knee above 0.75: everything over the knee is squeezed
// so that the pre-gained full-scale input lands back on 1.0. Identity at amount 0.
struct MechShaper
{
    static void process (float* data, int numSamples, float amount) noexcept
    {
        const auto drive = 1.0f + 10.0f * amount;
        const auto slope = 0.25f / (drive - knee);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto y = data[i] * drive;
            const auto mag = std::abs (y);
            data[i] = mag > knee ? std::copysign (knee + (mag - knee) * slope, y) : y;
        }
    }

    static constexpr float knee = 0.75f;
};

// Pre-gain followed by a parabolic knee above 0.6. Unlike Mech this still bends peaks
// at amount 0, and inputs past full scale fold back, which is part of its character.
struct TubeShaper
{
    static void process (float* data, int numSamples, float amount) noexcept
    {
        const auto drive = 1.0f + 4.0f * amount;
        const auto span = drive - knee;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto y = data[i] * drive;
            const auto mag = std::abs (y);

            if (mag > knee)
            {
                // Not copysign: past full scale the shaped value goes negative (fold-back),
                // and its sign must survive.
                const auto u = (1.0f - (mag - knee) / span) * halfRoot2;
                const auto shaped = (0.5f - u * u) * curveScale + knee;
                data[i] = y > 0.0f ? shaped : -shaped;
            }
            else
            {
                data[i] = y;
            }
        }
    }

    static constexpr float knee = 0.6f;
    static constexpr float halfRoot2 = 0.707107f;
    static constexpr float curveScale = 0.79999995f;   // the reference constant, one ulp under 0.8
};

} // namespace llama::dsp
