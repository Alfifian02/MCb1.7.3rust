#pragma once

// On-disk cache for linked GL shader program binaries (glGetProgramBinary / glProgramBinary).
//
// Deliberately free of any GL / SDL / engine dependency so it can be unit tested on the host.
// The GL glue lives in gfx_opengl.cpp.
//
// File layout (little endian, as written by this host):
//   u32 magic          'SPBC'
//   u32 version        kFormatVersion
//   u64 key            hash of everything that influences the binary (driver id + shader sources)
//   u32 binaryFormat   value returned by glGetProgramBinary
//   u32 payloadSize
//   u64 payloadHash    FNV-1a of the payload, catches truncation / bit rot
//   u8  payload[payloadSize]

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace Fast::ShaderBinaryCache {

constexpr uint32_t kMagic = 0x43425053; // "SPBC"
constexpr uint32_t kFormatVersion = 1;
// Refuse absurd sizes so a corrupted header can never make us allocate gigabytes.
constexpr uint32_t kMaxPayloadSize = 16u * 1024u * 1024u;

struct Header {
    uint32_t magic;
    uint32_t version;
    uint64_t key;
    uint32_t binaryFormat;
    uint32_t payloadSize;
    uint64_t payloadHash;
};
// No implicit padding on any ABI we ship (arm64, armv7, x86_64): files must be portable between runs.
static_assert(sizeof(Header) == 32, "ShaderBinaryCache::Header must be exactly 32 bytes");

inline uint64_t Fnv1a(const void* data, size_t len, uint64_t seed = 0xcbf29ce484222325ull) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint64_t h = seed;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

inline uint64_t Fnv1a(const std::string& s, uint64_t seed = 0xcbf29ce484222325ull) {
    return Fnv1a(s.data(), s.size(), seed);
}

// Everything that can change the compiled result must be folded into the key: the driver
// (so an OS / GPU driver update invalidates old binaries), and both final GLSL sources.
inline uint64_t MakeKey(const std::string& driverId, const std::string& vsSource, const std::string& fsSource) {
    uint64_t h = Fnv1a(driverId);
    // Separate the fields so ("ab","c") and ("a","bc") do not collide.
    const char sep = '\0';
    h = Fnv1a(&sep, 1, h);
    h = Fnv1a(vsSource, h);
    h = Fnv1a(&sep, 1, h);
    h = Fnv1a(fsSource, h);
    return h;
}

inline std::filesystem::path PathForKey(const std::filesystem::path& dir, uint64_t key) {
    char name[32];
    std::snprintf(name, sizeof(name), "%016llx.spb", static_cast<unsigned long long>(key));
    return dir / name;
}

struct Entry {
    uint32_t binaryFormat = 0;
    std::vector<uint8_t> payload;
};

inline bool Load(const std::filesystem::path& file, uint64_t expectedKey, Entry& out) {
    FILE* f = std::fopen(file.string().c_str(), "rb");
    if (f == nullptr) {
        return false;
    }

    Header h{};

    bool ok = std::fread(&h, sizeof(h), 1, f) == 1 && h.magic == kMagic && h.version == kFormatVersion &&
              h.key == expectedKey && h.payloadSize > 0 && h.payloadSize <= kMaxPayloadSize;

    if (ok) {
        out.payload.resize(h.payloadSize);
        ok = std::fread(out.payload.data(), 1, h.payloadSize, f) == h.payloadSize;
        // A longer file than the header claims is also corrupt.
        if (ok) {
            uint8_t extra;
            ok = std::fread(&extra, 1, 1, f) == 0;
        }
        ok = ok && Fnv1a(out.payload.data(), out.payload.size()) == h.payloadHash;
        out.binaryFormat = h.binaryFormat;
    }
    std::fclose(f);

    if (!ok) {
        out.payload.clear();
    }
    return ok;
}

// Writes to a temp file and renames, so a crash / kill mid-write can never leave a half
// written file that later gets mistaken for a valid one (and even then Load validates it).
inline bool Store(const std::filesystem::path& file, uint64_t key, uint32_t binaryFormat, const void* data,
                  size_t size) {
    if (data == nullptr || size == 0 || size > kMaxPayloadSize) {
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) {
        return false;
    }

    std::filesystem::path tmp = file;
    tmp += ".tmp";

    FILE* f = std::fopen(tmp.string().c_str(), "wb");
    if (f == nullptr) {
        return false;
    }

    const Header h{ kMagic, kFormatVersion, key, binaryFormat, static_cast<uint32_t>(size), Fnv1a(data, size) };

    bool ok = std::fwrite(&h, sizeof(h), 1, f) == 1 && std::fwrite(data, 1, size, f) == size;
    ok = (std::fclose(f) == 0) && ok;

    if (ok) {
        std::filesystem::rename(tmp, file, ec);
        ok = !ec;
    }
    if (!ok) {
        std::filesystem::remove(tmp, ec);
    }
    return ok;
}

} // namespace Fast::ShaderBinaryCache
