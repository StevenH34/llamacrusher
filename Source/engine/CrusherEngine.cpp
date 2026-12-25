#include "engine/CrusherEngine.h"

#include "dsp/Waveshapers.h"

#include <algorithm>
#include <cstring>

namespace llama
{

using params::Slot;

EngineParams EngineParams::defaults() noexcept
{
    EngineParams p;

    for (const auto& s : params::specs())
        p.values[(size_t) (&s - params::specs().data())] = s.defaultValue;

    return p;
}

//==============================================================================
void CrusherEngine::prepare (double newSampleRate)
{
    sampleRate = (float) newSampleRate;

    for (auto* ramp : { &mech, &tube, &cutoff, &resonance, &compAmount, &mix, &volume, &masterOn })
        ramp->prepare (sampleRate, rampSeconds);

    lowpass.prepare (sampleRate);
    limiter.prepare (sampleRate);
    reset (EngineParams::defaults());
}

void CrusherEngine::reset (const EngineParams& p)
{
    mech.snapTo (p[Slot::mech]);
    tube.snapTo (p[Slot::tube]);
    cutoff.snapTo (p[Slot::cutoff]);
    resonance.snapTo (p[Slot::resonance]);
    compAmount.snapTo (p[Slot::compAmount]);
    mix.snapTo (p[Slot::mix]);
    volume.snapTo (p[Slot::volume]);
    masterOn.snapTo (p.isOn (Slot::masterOn) ? 1.0f : 0.0f);

    lowpass.reset();
    limiter.reset();

    mixNow = 0.0f;
    gainNow = 0.0f;
}

void CrusherEngine::process (float* left, float* right, int numSamples, const EngineParams& p) noexcept
{
    mech.setTarget (p[Slot::mech]);
    tube.setTarget (p[Slot::tube]);
    cutoff.setTarget (p[Slot::cutoff]);
    resonance.setTarget (p[Slot::resonance]);
    compAmount.setTarget (p[Slot::compAmount]);
    mix.setTarget (p[Slot::mix]);
    volume.setTarget (p[Slot::volume]);
    masterOn.setTarget (p.isOn (Slot::masterOn) ? 1.0f : 0.0f);

    for (int offset = 0; offset < numSamples; offset += subBlockSize)
    {
        const auto n = std::min (subBlockSize, numSamples - offset);
        processSubBlock (left + offset, right != nullptr ? right + offset : nullptr, n, p);
    }
}

void CrusherEngine::processSubBlock (float* left, float* right, int n, const EngineParams& p) noexcept
{
    const auto bytes = sizeof (float) * (size_t) n;
    const auto stereo = right != nullptr;

    std::memcpy (dryL.data(), left, bytes);
    std::memcpy (wetL.data(), left, bytes);

    if (stereo)
    {
        std::memcpy (dryR.data(), right, bytes);
        std::memcpy (wetR.data(), right, bytes);
    }

    float* wl = wetL.data();
    float* wr = stereo ? wetR.data() : nullptr;

    // Every ramp advances every sub-block, whether or not its module is switched on.
    const auto mechNow       = mech.advance (n);
    const auto tubeNow       = tube.advance (n);
    const auto cutoffNow     = cutoff.advance (n);
    const auto resonanceNow  = resonance.advance (n);
    const auto compAmountNow = compAmount.advance (n);
    const auto mixTarget     = mix.advance (n);
    const auto gainTarget    = params::volumeToGain (volume.advance (n));
    const auto masterNow     = masterOn.advance (n);

    const auto distOn = p.isOn (Slot::distOn);

    // An amount of exactly 0 skips the stage. That matters for Tube, which bends peaks
    // even with no drive.
    if (distOn && mechNow > 0.0f)
    {
        dsp::MechShaper::process (wl, n, mechNow);
        if (stereo) dsp::MechShaper::process (wr, n, mechNow);
    }

    if (p.isOn (Slot::filterOn))
        lowpass.process (wl, wr, n, cutoffNow, resonanceNow);

    if (distOn && tubeNow > 0.0f)
    {
        dsp::TubeShaper::process (wl, n, tubeNow);
        if (stereo) dsp::TubeShaper::process (wr, n, tubeNow);
    }

    if (p.isOn (Slot::compOn))
        limiter.process (wl, wr, n, params::compAmount (compAmountNow), p.isOn (Slot::phat));

    // Output stage: mix and gain glide per sample from their previous sub-block values.
    const auto inv = 1.0f / (float) n;
    const auto mixStep = (mixTarget - mixNow) * inv;
    const auto gainStep = (gainTarget - gainNow) * inv;

    for (int i = 0; i < n; ++i)
    {
        const auto outL = std::clamp ((mixNow * wl[i] + (1.0f - mixNow) * dryL[(size_t) i]) * gainNow, -clipLevel, clipLevel);
        left[i] = masterNow * outL + (1.0f - masterNow) * dryL[(size_t) i];

        if (stereo)
        {
            const auto outR = std::clamp ((mixNow * wr[i] + (1.0f - mixNow) * dryR[(size_t) i]) * gainNow, -clipLevel, clipLevel);
            right[i] = masterNow * outR + (1.0f - masterNow) * dryR[(size_t) i];
        }

        mixNow += mixStep;
        gainNow += gainStep;
    }

    // No snap to the targets here: the accumulated values carry over, and the next sub-block's
    // step absorbs any float drift. Snapping would change the output by an ulp.
}

} // namespace llama
