#pragma once

#include "engine/CrusherEngine.h"

#include <algorithm>
#include <cmath>
#include <random>

//==============================================================================
// "Intelligent" randomise: only touches modules that are switched on, and biases the
// distortion amounts towards low values so most results stay usable.
namespace llama::params
{

template <typename Rng>
class Randomizer
{
public:
    explicit Randomizer (Rng& rngToUse) : rng (rngToUse) {}

    EngineParams apply (EngineParams p)
    {
        if (p.isOn (Slot::distOn))
        {
            // Zero-mean Gaussians clamped at 0: about half of the draws switch the stage off.
            p[Slot::mech] = gaussian (0.0f, 0.6f);
            p[Slot::tube] = gaussian (0.0f, 1.0f);
        }

        if (p.isOn (Slot::filterOn))
        {
            p[Slot::cutoff] = uniform();
            p[Slot::resonance] = uniform();
        }

        if (p.isOn (Slot::compOn))
        {
            p[Slot::compAmount] = uniform();
            p[Slot::phat] = uniform() < 0.5f ? 1.0f : 0.0f;
        }

        return p;
    }

private:
    float uniform() { return std::uniform_real_distribution<float> (0.0f, 1.0f) (rng); }

    // Marsaglia polar method, clamped to the 0..1 parameter range.
    float gaussian (float mean, float deviation)
    {
        std::uniform_real_distribution<double> bipolar (-1.0, 1.0);
        double u = 0.0, s = 0.0;

        do
        {
            u = bipolar (rng);
            const auto v = bipolar (rng);
            s = u * u + v * v;
        }
        while (s >= 1.0 || s <= 0.0);

        const auto normal = u * std::sqrt (-2.0 * std::log (s) / s);
        return std::clamp ((float) (mean + deviation * normal), 0.0f, 1.0f);
    }

    Rng& rng;
};

} // namespace llama::params
