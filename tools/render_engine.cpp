// Offline renderer for the LlamaCrusher engine, used for A/B and regression tests.
//
// Usage:
//   LlamaCrusherRender <sampleRate> <blockSize> <p0,p1,...> <in.f32> <out.f32>
//   LlamaCrusherRender --list-factory
//   Audio files are raw little-endian float32, interleaved stereo. Up to 17 normalised slot
//   values may be given (the 12 automatable ones drive the engine), or "factory:N" for a
//   factory preset. --list-factory prints each factory preset as "name|v0,v1,...".

#include "engine/CrusherEngine.h"
#include "presets/FactoryPresets.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    std::vector<float> readFloats (const char* path)
    {
        std::vector<float> data;

        if (auto* f = std::fopen (path, "rb"))
        {
            std::fseek (f, 0, SEEK_END);
            data.resize ((size_t) std::ftell (f) / sizeof (float));
            std::fseek (f, 0, SEEK_SET);
            data.resize (std::fread (data.data(), sizeof (float), data.size(), f));
            std::fclose (f);
        }

        return data;
    }

    llama::EngineParams parseParams (const char* csv)
    {
        auto p = llama::EngineParams::defaults();

        if (std::strncmp (csv, "factory:", 8) == 0)
        {
            const auto& bank = llama::presets::factoryPresets();
            const auto index = (size_t) std::max (0, std::atoi (csv + 8));

            if (index < bank.size())
                std::copy_n (bank[index].values.begin(), p.values.size(), p.values.begin());

            return p;
        }

        std::stringstream ss (csv);
        std::string item;
        size_t i = 0;

        while (std::getline (ss, item, ',') && i < p.values.size())
            p.values[i++] = std::strtof (item.c_str(), nullptr);

        return p;
    }
}

int main (int argc, char** argv)
{
    if (argc == 2 && std::strcmp (argv[1], "--list-factory") == 0)
    {
        for (const auto& program : llama::presets::factoryPresets())
        {
            std::printf ("%s|", program.name.c_str());
            for (size_t i = 0; i < program.values.size(); ++i)
                std::printf (i == 0 ? "%.9g" : ",%.9g", (double) program.values[i]);
            std::printf ("\n");
        }

        return 0;
    }

    if (argc != 6)
    {
        std::fprintf (stderr, "usage: %s <sampleRate> <blockSize> <p0,p1,...> <in.f32> <out.f32>\n", argv[0]);
        return 2;
    }

    const auto sampleRate = std::atof (argv[1]);
    const auto blockSize = (size_t) std::max (1, std::atoi (argv[2]));
    const auto params = parseParams (argv[3]);
    const auto input = readFloats (argv[4]);
    const auto frames = input.size() / 2;

    llama::CrusherEngine engine;
    engine.prepare (sampleRate);
    engine.reset (params);

    std::vector<float> output (input.size());
    std::vector<float> l (blockSize), r (blockSize);

    for (size_t start = 0; start < frames; start += blockSize)
    {
        const auto n = std::min (blockSize, frames - start);

        for (size_t i = 0; i < n; ++i)
        {
            l[i] = input[2 * (start + i)];
            r[i] = input[2 * (start + i) + 1];
        }

        engine.process (l.data(), r.data(), (int) n, params);

        for (size_t i = 0; i < n; ++i)
        {
            output[2 * (start + i)] = l[i];
            output[2 * (start + i) + 1] = r[i];
        }
    }

    if (auto* f = std::fopen (argv[5], "wb"))
    {
        std::fwrite (output.data(), sizeof (float), output.size(), f);
        std::fclose (f);
        return 0;
    }

    std::fprintf (stderr, "could not write %s\n", argv[5]);
    return 1;
}
