#include "presets/PresetFile.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace llama::presets
{

namespace
{
    constexpr int32_t fourCC (const char (&s)[5]) noexcept
    {
        return (int32_t) (((uint32_t) (uint8_t) s[0] << 24) | ((uint32_t) (uint8_t) s[1] << 16)
                        | ((uint32_t) (uint8_t) s[2] << 8)  |  (uint32_t) (uint8_t) s[3]);
    }

    constexpr int32_t magicChunk     = fourCC ("CcnK");
    constexpr int32_t programChunk   = fourCC ("FPCh");
    constexpr int32_t programParams  = fourCC ("FxCk");
    constexpr int32_t bankChunk      = fourCC ("FBCh");
    constexpr int32_t bankParams     = fourCC ("FxBk");

    constexpr size_t bankHeaderSize    = 156;   // up to and including the 128 reserved bytes
    constexpr float recordVersion      = 1.0f;

    //==========================================================================
    class Writer
    {
    public:
        void be32 (int32_t v)
        {
            const auto u = (uint32_t) v;
            for (int shift = 24; shift >= 0; shift -= 8)
                bytes.push_back ((uint8_t) (u >> shift));
        }

        void le32 (uint32_t u)
        {
            for (int shift = 0; shift <= 24; shift += 8)
                bytes.push_back ((uint8_t) (u >> shift));
        }

        void leFloat (float f)
        {
            uint32_t u;
            std::memcpy (&u, &f, sizeof (u));
            le32 (u);
        }

        void fixedString (const std::string& s, size_t size)
        {
            for (size_t i = 0; i < size; ++i)
                bytes.push_back (i + 1 < size && i < s.size() ? (uint8_t) s[i] : 0);
        }

        void zeros (size_t n) { bytes.insert (bytes.end(), n, 0); }

        void append (const std::vector<uint8_t>& other) { bytes.insert (bytes.end(), other.begin(), other.end()); }

        void patchBe32 (size_t offset, int32_t v)
        {
            const auto u = (uint32_t) v;
            for (int i = 0; i < 4; ++i)
                bytes[offset + (size_t) i] = (uint8_t) (u >> (24 - 8 * i));
        }

        std::vector<uint8_t> bytes;
    };

    class Reader
    {
    public:
        Reader (const uint8_t* d, size_t n) : data (d), size (n) {}

        bool has (size_t n) const noexcept { return pos + n <= size; }
        size_t position() const noexcept   { return pos; }
        void seek (size_t p) noexcept      { pos = std::min (p, size); }
        void skip (size_t n) noexcept      { pos = std::min (pos + n, size); }

        std::optional<int32_t> be32()
        {
            if (! has (4)) return std::nullopt;
            uint32_t u = 0;
            for (int i = 0; i < 4; ++i)
                u = (u << 8) | data[pos++];
            return (int32_t) u;
        }

        std::optional<uint32_t> le32()
        {
            if (! has (4)) return std::nullopt;
            uint32_t u = 0;
            for (int i = 0; i < 4; ++i)
                u |= (uint32_t) data[pos++] << (8 * i);
            return u;
        }

        std::optional<float> beFloat()
        {
            auto u = be32();
            if (! u) return std::nullopt;
            float f;
            std::memcpy (&f, &*u, sizeof (f));
            return f;
        }

        std::optional<float> leFloat()
        {
            auto u = le32();
            if (! u) return std::nullopt;
            float f;
            std::memcpy (&f, &*u, sizeof (f));
            return f;
        }

        std::optional<std::string> cString (size_t maxLength)
        {
            std::string s;

            while (has (1))
            {
                const auto c = (char) data[pos++];

                if (c == '\0')
                    return s;

                if (s.size() >= maxLength)
                    return std::nullopt;

                s.push_back (c);
            }

            return std::nullopt;
        }

        std::string fixedString (size_t n)
        {
            std::string s;
            for (size_t i = 0; i < n && has (1); ++i)
            {
                const auto c = (char) data[pos++];
                if (c == '\0') { skip (n - i - 1); break; }
                s.push_back (c);
            }
            return s;
        }

    private:
        const uint8_t* data;
        size_t size;
        size_t pos = 0;
    };

    //==========================================================================
    template <typename T>
    std::optional<T> failWith (std::string& error, const char* why)
    {
        error = why;
        return std::nullopt;
    }

    float sanitise (float v) noexcept
    {
        return std::isfinite (v) ? std::clamp (v, 0.0f, 1.0f) : 0.0f;
    }

    std::string trimmedName (const std::string& name)
    {
        return name.substr (0, maxNameLength);
    }

    void writeRecord (Writer& w, const Program& p)
    {
        w.leFloat (recordVersion);

        for (auto c : trimmedName (p.name))
            w.bytes.push_back ((uint8_t) c);

        w.bytes.push_back (0);
        w.le32 ((uint32_t) p.values.size());

        for (auto v : p.values)
            w.leFloat (v);
    }

    std::optional<Program> readRecord (Reader& r, std::string& error)
    {
        const auto version = r.leFloat();

        if (! version || ! std::isfinite (*version) || *version < 0.0f)
            return failWith<Program> (error, "bad program record");

        auto name = r.cString (255);
        const auto count = r.le32();

        if (! name || ! count || *count > (uint32_t) params::numSlots)
            return failWith<Program> (error, "bad program record");

        Program p;
        p.name = trimmedName (*name);

        for (uint32_t i = 0; i < *count; ++i)
        {
            const auto v = r.leFloat();
            if (! v) return failWith<Program> (error, "truncated program record");
            p.values[i] = sanitise (*v);
        }

        return p;
    }

    std::vector<uint8_t> recordsChunk (const std::vector<Program>& programs)
    {
        Writer w;
        for (const auto& p : programs)
            writeRecord (w, p);
        return w.bytes;
    }

    std::optional<Program> readParamProgram (Reader& r, std::string& error)
    {
        // FxCk body after the magic and fxID checks: numParams, name[28], floats (big-endian).
        const auto numParams = r.be32();

        if (! numParams || *numParams < 0 || *numParams > params::numSlots)
            return failWith<Program> (error, "unsupported parameter count");

        Program p;
        p.name = trimmedName (r.fixedString (fxpNameLength));

        for (int32_t i = 0; i < *numParams; ++i)
        {
            const auto v = r.beFloat();
            if (! v) return failWith<Program> (error, "truncated parameter list");
            p.values[(size_t) i] = sanitise (*v);
        }

        return p;
    }

    bool acceptedId (int32_t id) noexcept { return id == fxId || id == legacyFxId; }
}

//==============================================================================
std::vector<uint8_t> writeProgramFile (const Program& program)
{
    const auto chunk = recordsChunk ({ program });

    Writer w;
    w.be32 (magicChunk);
    w.be32 (0);   // byteSize, patched below
    w.be32 (programChunk);
    w.be32 (1);
    w.be32 (fxId);
    w.be32 (formatVersion);
    w.be32 (params::numSlots);
    w.fixedString (program.name, fxpNameLength);
    w.be32 ((int32_t) chunk.size());
    w.append (chunk);
    w.patchBe32 (4, (int32_t) w.bytes.size() - 8);
    return w.bytes;
}

std::vector<uint8_t> writeBankFile (const std::vector<Program>& programs, int currentProgram)
{
    const auto chunk = recordsChunk (programs);

    Writer w;
    w.be32 (magicChunk);
    w.be32 (0);
    w.be32 (bankChunk);
    w.be32 (2);   // version 2 stores the current program in the reserved block
    w.be32 (fxId);
    w.be32 (formatVersion);
    w.be32 ((int32_t) programs.size());
    w.be32 (currentProgram);
    w.zeros (124);
    w.be32 ((int32_t) chunk.size());
    w.append (chunk);
    w.patchBe32 (4, (int32_t) w.bytes.size() - 8);
    return w.bytes;
}

std::optional<ReadResult> readFile (const uint8_t* data, size_t size, std::string* errorOut)
{
    std::string error;
    auto fail = [&] (const char* why) -> std::optional<ReadResult>
    {
        if (errorOut != nullptr) *errorOut = error.empty() ? why : error;
        return std::nullopt;
    };

    if (data == nullptr || size < 28)
        return fail ("file too short");

    Reader r (data, size);
    const auto magic = r.be32();
    r.be32();   // byteSize; some hosts write it inconsistently, so it isn't trusted
    const auto kind = r.be32();
    const auto version = r.be32();
    const auto id = r.be32();
    r.be32();   // fxVersion

    if (magic != magicChunk)
        return fail ("not an FXP/FXB file");

    if (! id || ! acceptedId (*id))
        return fail ("this file belongs to a different plug-in");

    ReadResult result;
    result.origin = *id == fxId ? Origin::llamaCrusher : Origin::legacyImport;

    if (kind == programChunk || kind == programParams)
    {
        if (kind == programParams)
        {
            auto p = readParamProgram (r, error);
            if (! p) return fail ("bad program");
            result.programs.push_back (*p);
            return result;
        }

        r.be32();   // numParams
        const auto headerName = r.fixedString (fxpNameLength);
        const auto chunkSize = r.be32();

        if (! chunkSize || *chunkSize <= 0 || ! r.has ((size_t) *chunkSize))
            return fail ("truncated chunk");

        Reader chunk (data + r.position(), (size_t) *chunkSize);
        auto p = readRecord (chunk, error);

        if (! p)
            return fail ("bad program");

        if (p->name.empty())
            p->name = trimmedName (headerName);

        result.programs.push_back (*p);
        return result;
    }

    if (kind == bankChunk || kind == bankParams)
    {
        result.isBank = true;
        const auto numPrograms = r.be32();

        if (! numPrograms || *numPrograms <= 0 || *numPrograms > 1024)
            return fail ("bad program count");

        const auto current = r.be32();
        if (version && *version >= 2 && current && *current >= 0 && *current < *numPrograms)
            result.currentProgram = *current;

        r.seek (bankHeaderSize);

        if (kind == bankParams)
        {
            for (int32_t i = 0; i < *numPrograms; ++i)
            {
                const auto programMagic = r.be32();
                r.be32();
                const auto programKind = r.be32();
                r.be32();
                const auto programId = r.be32();
                r.be32();

                if (programMagic != magicChunk || programKind != programParams || ! programId || ! acceptedId (*programId))
                    return fail ("bad program in bank");

                auto p = readParamProgram (r, error);
                if (! p) return fail ("bad program in bank");
                result.programs.push_back (*p);
            }

            return result;
        }

        const auto chunkSize = r.be32();

        if (! chunkSize || *chunkSize <= 0 || ! r.has ((size_t) *chunkSize))
            return fail ("truncated chunk");

        Reader chunk (data + r.position(), (size_t) *chunkSize);

        for (int32_t i = 0; i < *numPrograms; ++i)
        {
            auto p = readRecord (chunk, error);
            if (! p) return fail ("bad program in bank");
            result.programs.push_back (*p);
        }

        return result;
    }

    return fail ("unsupported FXP/FXB variant");
}

} // namespace llama::presets
