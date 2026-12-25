#pragma once

#include <algorithm>

//==============================================================================
// Moves from the current value to a new target in a straight line over a fixed time.
// The value is read after advancing by a whole sub-block, so it changes in steps.
namespace llama::dsp
{

class LinearRamp
{
public:
    void prepare (float sampleRate, float rampSeconds) noexcept
    {
        rampLength = std::max (1, (int) (sampleRate * rampSeconds));
    }

    void snapTo (float value) noexcept
    {
        current = start = target = value;
        elapsed = rampLength;
    }

    void setTarget (float newTarget) noexcept
    {
        if (sameValue (newTarget, target))
            return;

        start = current;
        target = newTarget;
        elapsed = 0;
    }

    float advance (int numSamples) noexcept
    {
        if (! sameValue (current, target))
        {
            elapsed += numSamples;
            const auto frac = std::min (1.0f, (float) elapsed / (float) rampLength);
            current = frac >= 1.0f ? target : start + (target - start) * frac;
        }

        return current;
    }

    float getCurrent() const noexcept { return current; }
    float getTarget() const noexcept  { return target; }

private:
    static bool sameValue (float a, float b) noexcept { return ! (a < b) && ! (b < a); }

    int rampLength = 441;
    int elapsed = 0;
    float start = 0.0f, current = 0.0f, target = 0.0f;
};

} // namespace llama::dsp
