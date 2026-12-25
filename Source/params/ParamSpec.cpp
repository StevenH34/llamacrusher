#include "params/ParamSpec.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace llama::params
{

const std::array<Spec, numAutomatable>& specs()
{
    static const std::array<Spec, numAutomatable> table {{
        { "distOn",     "Distortion On", 0.0f, Kind::toggle },
        { "mech",       "Mech",          0.0f, Kind::percent },
        { "tube",       "Tube",          0.0f, Kind::percent },
        { "filterOn",   "Filter On",     0.0f, Kind::toggle },
        { "cutoff",     "Cutoff",        0.5f, Kind::cutoffHz },
        { "resonance",  "Resonance",     0.0f, Kind::percent },
        { "compOn",     "Compressor On", 0.0f, Kind::toggle },
        { "compAmount", "Amount",        0.0f, Kind::compressionDb },
        { "phat",       "Phat Mode",     0.0f, Kind::toggle },
        { "masterOn",   "Master On",     1.0f, Kind::toggle },
        { "mix",        "Mix",           1.0f, Kind::percent },
        { "volume",     "Volume",        1.0f, Kind::volumeDb },
    }};

    return table;
}

const Spec& spec (Slot s)
{
    return specs()[(size_t) index (s)];
}

//==============================================================================
namespace
{
    constexpr float minCutoffHz   = 80.0f;
    constexpr float cutoffSpanHz  = 15920.0f;
    constexpr float maxCutoffHz   = 16000.0f;
    constexpr float silenceFloor  = 0.001f;

    std::string formatRounded (float value)
    {
        auto rounded = std::round (value);

        if (rounded > -0.5f && rounded < 0.5f)
            rounded = 0.0f;   // avoid printing "-0"

        char text[32];
        std::snprintf (text, sizeof (text), "%.0f", (double) rounded);
        return text;
    }

    std::optional<float> parseNumber (std::string_view text)
    {
        std::string s (text);
        char* end = nullptr;
        const auto value = std::strtof (s.c_str(), &end);

        if (end == s.c_str())
            return std::nullopt;

        return value;
    }
}

float cutoffToHz (float p)
{
    if (p >= 1.0f)  return maxCutoffHz;
    if (p <= 0.0f)  return minCutoffHz;

    const auto shaped = -0.25 * std::log10 (1.0 - (double) p);
    return (float) std::clamp (minCutoffHz + cutoffSpanHz * shaped, (double) minCutoffHz, (double) maxCutoffHz);
}

float hzToCutoff (float hz)
{
    if (hz <= minCutoffHz)  return 0.0f;
    if (hz >= maxCutoffHz)  return 1.0f;

    const auto shaped = ((double) hz - minCutoffHz) / cutoffSpanHz;
    return (float) std::clamp (1.0 - std::pow (10.0, -4.0 * shaped), 0.0, 1.0);
}

float compAmount (float normalised)
{
    return std::clamp (normalised, 0.0f, 1.0f) * maxCompAmount;
}

float volumeToGain (float normalised)
{
    // Double-precision pow, as in the original; arm64's float powf can differ from it by an ulp.
    return (float) std::pow ((double) std::max (normalised, 0.0f), (double) volumeCurve);
}

//==============================================================================
std::string unitLabel (Kind kind)
{
    switch (kind)
    {
        case Kind::percent:        return "%";
        case Kind::cutoffHz:       return "Hz";
        case Kind::compressionDb:  return "dB";
        case Kind::volumeDb:       return "dB";
        case Kind::toggle:         break;
    }

    return {};
}

std::string toText (Kind kind, float v)
{
    switch (kind)
    {
        case Kind::toggle:
            return v >= 0.5f ? "On" : "Off";

        case Kind::percent:
            return std::to_string ((int) (v * 100.0f));

        case Kind::cutoffHz:
            return std::to_string ((int) cutoffToHz (v));

        case Kind::compressionDb:
            return formatRounded (20.0f * std::log10 (1.0f - compAmount (v)));

        case Kind::volumeDb:
            if (v < silenceFloor)
                return "-inf";

            return formatRounded (20.0f * std::log10 (volumeToGain (v)));
    }

    return {};
}

std::optional<float> fromText (Kind kind, std::string_view text)
{
    if (kind == Kind::toggle)
    {
        if (text == "On" || text == "on" || text == "1")    return 1.0f;
        if (text == "Off" || text == "off" || text == "0")  return 0.0f;
        return std::nullopt;
    }

    if (kind == Kind::volumeDb && text.find ("inf") != std::string_view::npos)
        return 0.0f;

    const auto number = parseNumber (text);

    if (! number.has_value())
        return std::nullopt;

    const auto x = *number;

    switch (kind)
    {
        case Kind::percent:
            return std::clamp (x / 100.0f, 0.0f, 1.0f);

        case Kind::cutoffHz:
            return hzToCutoff (x);

        case Kind::compressionDb:
        {
            // Text shows 20*log10(1 - amount); accept either sign.
            const auto amount = 1.0f - std::pow (10.0f, -std::abs (x) / 20.0f);
            return std::clamp (amount / maxCompAmount, 0.0f, 1.0f);
        }

        case Kind::volumeDb:
        {
            const auto gain = std::pow (10.0f, std::min (x, 0.0f) / 20.0f);
            return std::clamp (std::pow (gain, 1.0f / volumeCurve), 0.0f, 1.0f);
        }

        case Kind::toggle:
            break;
    }

    return std::nullopt;
}

} // namespace llama::params
