#pragma once

#include "presets/PresetFile.h"

#include <vector>

namespace llama::presets
{

// LlamaCrusher's own factory bank. The bank size is fixed so hosts see a stable program list.
const std::vector<Program>& factoryPresets();

// All parameters at their defaults (what "Clear Preset" applies).
Program cleanSlate();

} // namespace llama::presets
