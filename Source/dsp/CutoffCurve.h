#pragma once

#include <algorithm>
#include <cmath>

//==============================================================================
// Maps the normalised Cutoff control to the frequency the filter actually runs at.
//
// The frequency goes through a note-number representation (12 steps per octave, A4 = 69)
// in single precision before reaching the filter. The rounding that introduces is part of
// the reference sound, so this is kept bit-for-bit rather than simplified to Hz directly.
//
// Single-precision log/pow are evaluated in double and rounded once. arm64's float libm routines
// can differ by an ulp from the x86_64 ones the original runs on; rounding a double result
// matches the original's output exactly.
namespace llama::dsp
{

struct CutoffCurve
{
    static constexpr float minHz = 80.0f;
    static constexpr float maxHz = 16000.0f;
    static constexpr float inv440 = 0.0022727272f;
    static constexpr float invTwelve = 0.083333336f;

    // Ratio of the cutoff to 440 Hz.
    static float ratioFor (float p) noexcept
    {
        if (p >= 1.0f)  return maxHz * inv440;
        if (! (p > 0.0f))  return minHz * inv440;

        const auto shaped = -0.25 * std::log10 ((double) (1.0f - p));

        if (shaped > 1.0)       return maxHz * inv440;
        if (shaped < 1.0e-7)    return minHz * inv440;

        return (float) (shaped * 15920.0 + 80.0) * inv440;
    }

    static float logF (float x) noexcept   { return (float) std::log ((double) x); }
    static float exp2F (float x) noexcept  { return (float) std::pow (2.0, (double) x); }

    static float noteFor (float p, float maxNote) noexcept
    {
        const auto note = (12.0f / logF (2.0f)) * logF (ratioFor (p)) + 69.0f;
        return std::min (std::max (note, 0.0f), maxNote);
    }

    // Highest usable note: just below Nyquist.
    static float maxNoteFor (float sampleRate) noexcept
    {
        const auto note = (12.0f / logF (2.0f)) * logF (sampleRate * 0.5f * inv440) + 69.0f;
        return std::max (note, 0.0f) - 0.01f;
    }

    static float hzForNote (float note) noexcept
    {
        return exp2F ((note - 69.0f) * invTwelve) * 440.0f;
    }
};

} // namespace llama::dsp
