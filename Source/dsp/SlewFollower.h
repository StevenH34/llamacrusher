#pragma once

#include <algorithm>

//==============================================================================
// Peak-level tracker with straight-line attack and release. Each sample the level first drops by
// 1/(release*fs), then climbs back towards the input by at most 1/(attack*fs), so a rising level
// gains (attack step - release step) per sample and a falling one loses the release step.
namespace llama::dsp
{

class SlewFollower
{
public:
    void setTimes (float attackSeconds, float releaseSeconds) noexcept
    {
        attackTime = attackSeconds;
        releaseTime = releaseSeconds;
        updateSteps();
    }

    void setSampleRate (float newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        updateSteps();
    }

    void reset() noexcept { level = 0.0f; }

    float process (float input) noexcept
    {
        const auto floor = level - fallStep;
        const auto mag = input < 0.0f ? -input : input;
        const auto rise = mag > floor ? std::min (mag - floor, riseStep) : 0.0f;
        level = std::max (0.0f, floor + rise);
        return level;
    }

    float getLevel() const noexcept { return level; }

private:
    void updateSteps() noexcept
    {
        riseStep = attackTime > 0.0f ? 1.0f / (attackTime * sampleRate) : 0.0f;
        fallStep = releaseTime > 0.0f ? 1.0f / (releaseTime * sampleRate) : 0.0f;
    }

    float sampleRate = 44100.0f;
    float attackTime = 0.0f, releaseTime = 0.0f;
    float riseStep = 0.0f, fallStep = 0.0f;
    float level = 0.0f;
};

} // namespace llama::dsp
