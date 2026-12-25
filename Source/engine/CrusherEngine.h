#pragma once

#include "dsp/LinearRamp.h"
#include "dsp/LowpassStage.h"
#include "dsp/SoftLimiter.h"
#include "params/ParamSpec.h"

#include <array>

//==============================================================================
// The full LlamaCrusher signal chain, independent of any plug-in framework.
//
//   Mech -> low-pass -> Tube -> soft limiter -> dry/wet mix -> volume -> clip -> master on/off
//
// Audio is processed in sub-blocks of `subBlockSize` samples. Parameter ramps are read once
// per sub-block; mix and volume additionally interpolate per sample inside each sub-block.
namespace llama
{

struct EngineParams
{
    // All normalised 0..1, as stored in presets.
    std::array<float, params::numAutomatable> values {};

    float operator[] (params::Slot s) const noexcept { return values[(size_t) params::index (s)]; }
    float& operator[] (params::Slot s) noexcept      { return values[(size_t) params::index (s)]; }

    bool isOn (params::Slot s) const noexcept        { return (*this)[s] >= 0.5f; }

    static EngineParams defaults() noexcept;
};

class CrusherEngine
{
public:
    static constexpr int subBlockSize = 64;
    static constexpr float rampSeconds = 0.01f;
    static constexpr float clipLevel = 0.9999f;

    void prepare (double sampleRate);
    void reset (const EngineParams& startingValues);

    // Processes in place. `right` may be null for a mono bus.
    void process (float* left, float* right, int numSamples, const EngineParams& p) noexcept;

private:
    void processSubBlock (float* left, float* right, int n, const EngineParams& p) noexcept;

    dsp::LowpassStage lowpass;
    dsp::SoftLimiter limiter;

    dsp::LinearRamp mech, tube, cutoff, resonance, compAmount, mix, volume, masterOn;

    // Per-sample interpolation state for the output stage. Start at 0 so the first
    // sub-block after a reset fades in.
    float mixNow = 0.0f, gainNow = 0.0f;

    float sampleRate = 44100.0f;

    std::array<float, subBlockSize> dryL {}, dryR {}, wetL {}, wetR {};
};

} // namespace llama
