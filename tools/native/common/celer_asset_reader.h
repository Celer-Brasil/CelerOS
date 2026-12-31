#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Shared by the firmware and the desktop replay. Derive the filenames
// from the trusted module path, never from a string supplied by the app.
namespace celer_asset {
constexpr uint32_t partSize = 128 * 1024;
inline bool valid(uint32_t offset, uint32_t length) {
    return length && offset < 2 * partSize && length <= 2 * partSize - offset;
}

inline bool read(const char *module, uint32_t offset, uint32_t length, uint8_t *out,
                 bool (*allowed)(const char *)) {
    if (!valid(offset, length)) return false;
    const char *slash = strrchr(module, '/');
    const size_t prefix = slash ? size_t(slash + 1 - module) : 0;
    char path[256];
    if (prefix > sizeof(path) - sizeof("assets1.bin")) return false;
    memcpy(path, module, prefix);
    while (length) {
        const uint32_t start = offset % partSize;
        const uint32_t count = length < partSize - start ? length : partSize - start;
        strcpy(path + prefix, offset < partSize ? "assets.bin" : "assets1.bin");
        if (!allowed(path)) return false;
        FILE *f = fopen(path, "rb");
        if (!f) return false;
        const bool ok = (!start || !fseek(f, start, SEEK_SET)) && fread(out, 1, count, f) == count;
        fclose(f);
        if (!ok) return false;
        out += count;
        offset += count;
        length -= count;
    }
    return true;
}
}
