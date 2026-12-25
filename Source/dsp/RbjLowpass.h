#pragma once

#include <cmath>

//==============================================================================
// Second-order low-pass from the RBJ Audio EQ Cookbook. Coefficients are computed in double
// precision; the filter runs in float, direct form I. The operation order (dividing by a0 rather
// than multiplying by its reciprocal) is deliberate: it keeps renders bit-comparable.
namespace llama::dsp
{

class RbjLowpass
{
public:
    void setCoefficients (double sampleRate, double cutoffHz, double q) noexcept
    {
        constexpr double twoPi = 6.283185307179586;

        const auto w = (cutoffHz / sampleRate) * twoPi;
        const auto cosW = std::cos (w);
        const auto alpha = std::sin (w) / (q + q);
        const auto a0 = alpha + 1.0;

        b0 = flushTiny ((float) (((1.0 - cosW) * 0.5) / a0));
        b1 = flushTiny ((float) ((1.0 - cosW) / a0));
        b2 = b0;
        a1 = flushTiny ((float) ((cosW * -2.0) / a0));
        a2 = flushTiny ((float) ((1.0 - alpha) / a0));
    }

    void reset() noexcept { x1 = x2 = y1 = y2 = 0.0f; }

    void process (float* data, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto x = data[i];
            const auto y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;  x1 = x;
            y2 = y1;  y1 = y;
            data[i] = y;
        }

        // A NaN or infinity in the input would otherwise live in the state forever.
        if (! std::isfinite (x1) || ! std::isfinite (x2) || ! std::isfinite (y1) || ! std::isfinite (y2))
        {
            reset();
            return;
        }

        // Recover from denormals or runaway state rather than letting it ring forever.
        if (isDenormal (y1) || std::abs (y1) > runawayLimit || std::abs (y2) > runawayLimit)
            y1 = y2 = 0.0f;
    }

    float getB0() const noexcept { return b0; }
    float getB1() const noexcept { return b1; }
    float getB2() const noexcept { return b2; }
    float getA1() const noexcept { return a1; }
    float getA2() const noexcept { return a2; }

private:
    static constexpr float runawayLimit = 1000.0f;

    static bool isDenormal (float v) noexcept { return v != 0.0f && std::fpclassify (v) == FP_SUBNORMAL; }
    static float flushTiny (float v) noexcept { return isDenormal (v) ? 0.0f : v; }

    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
};

} // namespace llama::dsp
