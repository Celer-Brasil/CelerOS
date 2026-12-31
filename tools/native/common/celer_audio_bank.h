#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace celer_audio {
constexpr uint32_t part = 128 * 1024, limit = 6 * part;
// Fixed names adjacent to main.clrn. Never trust a path supplied by an app.
inline bool read(const char *module, uint32_t bytes, uint8_t *out, bool (*allowed)(const char *)) {
    if (bytes < 5 || bytes > limit) return false;
    const char *slash = strrchr(module, '/');
    size_t prefix = slash ? size_t(slash + 1 - module) : 0;
    char path[256];
    if (prefix > sizeof(path) - sizeof("sound0.bin")) return false;
    memcpy(path, module, prefix);
    strcpy(path + prefix, "sound0.bin");
    for (uint32_t offset = 0; offset < bytes; offset += part) {
        path[prefix + 5] = char('0' + offset / part);
        if (!allowed(path)) return false;
        FILE *file = fopen(path, "rb");
        if (!file) return false;
        auto size = bytes - offset < part ? bytes - offset : part;
        bool ok = fread(out + offset, 1, size, file) == size && fgetc(file) == EOF;
        fclose(file);
        if (!ok) return false;
    }
    return !memcmp(out, "AUD1", 4);
}
}
