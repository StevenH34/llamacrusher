#pragma once

#include "params/ParamSpec.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

//==============================================================================
// .fxp (single program) and .fxb (bank) files.
//
// LlamaCrusher writes the opaque-chunk variants (FPCh / FBCh) under its own fxID 'Llcr'.
// Its chunk is a sequence of program records, little-endian:
//
//     f32 recordVersion | NUL-terminated name | i32 count | f32[count] slot values
//
// For interoperability the reader also accepts the same record layout under the legacy
// fxID 'CaCr', plus the plain parameter-list variants (FxCk / FxBk) under either ID.
// Legacy files are import-only: they are never written.
namespace llama::presets
{

using SlotValues = std::array<float, params::numSlots>;

struct Program
{
    std::string name;
    SlotValues values {};
};

enum class Origin
{
    llamaCrusher,
    legacyImport
};

struct ReadResult
{
    std::vector<Program> programs;
    bool isBank = false;
    int currentProgram = 0;
    Origin origin = Origin::llamaCrusher;
};

constexpr int32_t fxId          = 0x4c6c6372;   // 'Llcr'
constexpr int32_t legacyFxId    = 0x43614372;   // 'CaCr', accepted on import only
constexpr int32_t formatVersion = 1;
constexpr size_t maxNameLength  = 63;
constexpr size_t fxpNameLength  = 28;

std::vector<uint8_t> writeProgramFile (const Program&);
std::vector<uint8_t> writeBankFile (const std::vector<Program>&, int currentProgram);

// Returns nothing and fills `error` if the data isn't a usable preset file.
std::optional<ReadResult> readFile (const uint8_t* data, size_t size, std::string* error = nullptr);

} // namespace llama::presets
