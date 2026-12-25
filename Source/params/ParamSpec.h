#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

//==============================================================================
// Parameter definitions shared by the processor, the DSP engine and the preset code.
// Every value is stored normalised to 0..1, so a preset slot maps one-to-one onto a parameter.
namespace llama::params
{

enum class Kind
{
    toggle,
    percent,
    cutoffHz,
    compressionDb,
    volumeDb
};

// Order matters: it is the preset slot order.
enum class Slot : int
{
    distOn,
    mech,
    tube,
    filterOn,
    cutoff,
    resonance,
    compOn,
    compAmount,
    phat,
    masterOn,
    mix,
    volume,
    numAutomatable
};

constexpr int numAutomatable = static_cast<int> (Slot::numAutomatable);
constexpr int numSpare       = 5;   // reserved slots, kept in presets but never shown to hosts
constexpr int numSlots       = numAutomatable + numSpare;

struct Spec
{
    const char* id;
    const char* name;
    float defaultValue;
    Kind kind;
};

const std::array<Spec, numAutomatable>& specs();
const Spec& spec (Slot);

constexpr int index (Slot s) noexcept { return static_cast<int> (s); }

//==============================================================================
// Mappings from a normalised value to the quantity the DSP and the UI work with.
constexpr float maxCompAmount = 0.99f;
constexpr float volumeCurve   = 2.737f;

float cutoffToHz (float normalised);
float hzToCutoff (float hz);
float compAmount (float normalised);
float volumeToGain (float normalised);

//==============================================================================
std::string unitLabel (Kind);
std::string toText (Kind, float normalised);
std::optional<float> fromText (Kind, std::string_view);

} // namespace llama::params
