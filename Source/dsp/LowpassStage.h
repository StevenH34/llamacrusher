#pragma once

#include "dsp/CutoffCurve.h"
#include "dsp/RbjLowpass.h"
#include "dsp/SlewFollower.h"

#include <algorithm>
#include <cmath>

//==============================================================================
// Resonant low-pass for both channels, followed by a peak limiter that catches resonance
// overshoot.
//
// Cutoff glide: when the normalised cutoff changes, a float accumulator steps from the previous
// value towards the new one, and the coefficients follow the accumulator after every
// `glideChunk` samples. The filter keeps running on the accumulated value, which can sit an ulp
// away from the target, until the next change. A resonance change re-applies the exact previous
// cutoff. After a reset the glide starts from -1, which maps to the 80 Hz floor, so the first
// block sweeps up. All of this matches the reference renders bit for bit.
namespace llama::dsp
{

class LowpassStage
{
public:
    static constexpr int glideChunk = 16;

    void prepare (float newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        maxNote = CutoffCurve::maxNoteFor (sampleRate);

        peak.setTimes (0.0075f, 0.05f);
        peak.setSampleRate (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        left.reset();
        right.reset();
        peak.reset();
        limitGain = 1.0f;
        limitStep = 0.0f;

        previousCutoff = coefficientCutoff = previousResonance = -1.0f;
        coefficientsDirty = true;
    }

    // `cutoff` is the normalised control value at the end of this block; `resonance` is 0..1 and
    // is held for the block. `r` may be null for mono.
    void process (float* l, float* r, int numSamples, float cutoff, float resonance) noexcept
    {
        if (differs (resonance, previousResonance))
        {
            previousResonance = resonance;
            coefficientCutoff = previousCutoff;
            coefficientsDirty = true;
        }

        const auto gliding = differs (cutoff, previousCutoff);
        const auto step = gliding ? (cutoff - previousCutoff) / (float) numSamples : 0.0f;
        auto accumulated = previousCutoff;

        for (int offset = 0; offset < numSamples; offset += glideChunk)
        {
            const auto n = std::min (glideChunk, numSamples - offset);

            if (coefficientsDirty)
                updateCoefficients();

            left.process (l + offset, n);

            if (r != nullptr)
                right.process (r + offset, n);

            if (gliding)
            {
                accumulated = (float) n * step + accumulated;
                coefficientCutoff = accumulated;
                coefficientsDirty = true;
            }
        }

        previousCutoff = cutoff;
        limit (l, r, numSamples);
    }

private:
    static bool differs (float a, float b) noexcept { return a < b || b < a; }

    void updateCoefficients() noexcept
    {
        const auto hz = CutoffCurve::hzForNote (CutoffCurve::noteFor (coefficientCutoff, maxNote));
        const auto q = previousResonance * 6.0f + 1.0f;
        left.setCoefficients (sampleRate, hz, q);
        right.setCoefficients (sampleRate, hz, q);
        coefficientsDirty = false;
    }

    void limit (float* l, float* r, int numSamples) noexcept
    {
        constexpr float recoverySeconds = 7.5f;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto mag = r != nullptr ? std::max (std::abs (l[i]), std::abs (r[i])) : std::abs (l[i]);
            const auto level = peak.process (mag);

            if (level > 1.0f && 1.0f / level < limitGain)
            {
                limitGain = 1.0f / level;
                limitStep = (1.0f - limitGain) / (sampleRate * recoverySeconds);
            }

            if (limitGain < 1.0f)
            {
                l[i] *= limitGain;

                if (r != nullptr)
                    r[i] *= limitGain;

                limitGain += limitStep;
            }
        }

        if (! std::isfinite (limitGain) || ! std::isfinite (limitStep) || ! std::isfinite (peak.getLevel()))
        {
            limitGain = 1.0f;
            limitStep = 0.0f;
            peak.reset();
        }
    }

    RbjLowpass left, right;
    SlewFollower peak;

    float sampleRate = 44100.0f;
    float maxNote = 135.0f;
    float previousCutoff = -1.0f, coefficientCutoff = -1.0f, previousResonance = -1.0f;
    bool coefficientsDirty = true;

    float limitGain = 1.0f, limitStep = 0.0f;
};

} // namespace llama::dsp
