#pragma once

/** @file SdFormat.h
 *  @brief Pedido unico de formato e amostra destrutiva opcional antes do mkfs.
 */
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace celer::sd_format {

enum class Mode : uint32_t { None, Initialize, Erase, ProbeAndErase, Limited };
constexpr uint32_t minSectors = 125000;  // 64 MB decimais
constexpr uint32_t maxSectors = 500000;  // 256 MB decimais

inline uint32_t parseLimit(const char* size) {
    uint32_t mb = 0;
    if (!size || *size == '0') return 0;
    while (*size >= '0' && *size <= '9') {
        mb = mb * 10 + (*size++ - '0');
        if (mb > 256) return 0;
    }
    return mb >= 64 && !std::strcmp(size, "MB") ? mb * 1000000u / 512 : 0;
}

struct Request {
    Mode mode = Mode::None;
    uint32_t cid = 0;
    uint32_t sectors = 0;
    uint32_t limit = 0;

    bool matches(uint32_t id, uint32_t count) const {
        if (!sectors || sectors != count || cid != id) return false;
        if (mode == Mode::Limited)
            return limit >= minSectors && limit <= maxSectors && limit <= sectors;
        return !limit && (mode == Mode::Erase || mode == Mode::ProbeAndErase);
    }
};

struct Sample {
    unsigned checked = 0, errors = 0, aliases = 0;
    uint32_t firstBad = 0;
};

/** Recua 8 MiB antes do primeiro erro. Enderecos espelhados desde o
 *  inicio exigem testar metade do intervalo. Nunca ampliar o pedido. */
inline uint32_t smallerPrefix(uint32_t limit, uint32_t firstBad) {
    if (limit <= minSectors || firstBad >= limit) return 0;
    constexpr uint32_t margin = 8 * 2048;
    if (firstBad >= minSectors + margin)
        return (firstBad - margin) / 2048 * 2048 < minSectors
            ? minSectors : (firstBad - margin) / 2048 * 2048;
    return limit / 2 < minSectors ? minSectors : limit / 2;
}

/** Uma amostra no fim de cada 64 KiB, incluindo o ultimo setor parcial.
 *  Conferir tudo depois das escritas para detectar enderecos sobrepostos.
 *  Nunca toca no MBR ou no setor de boot da particao criada pelo FatFs. */
template<class Write, class Read>
Sample probePrefix(uint32_t limit, uint32_t nonce, uint32_t* buffer, Write write, Read read) {
    Sample result;
    if (!buffer || limit < minSectors || limit > maxSectors) return result;
    auto pattern = [nonce](uint32_t sector, unsigned w) {
        return (nonce + sector * 0x85ebca6bu) ^ (w * 0x9e3779b9u);
    };
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (uint32_t start = 0; start < limit; start += 128) {
            const uint32_t n = start + 128 < limit ? start + 127 : limit - 1;
            if (!pass) {
                for (unsigned w = 0; w < 128; ++w) buffer[w] = pattern(n, w);
                if (write(n, buffer)) continue;
            } else {
                std::memset(buffer, 0, 512);
                if (read(n, buffer)) {
                    ++result.checked;
                    unsigned w = 0;
                    while (w < 128 && buffer[w] == pattern(n, w)) ++w;
                    if (w == 128) continue;
                    if (!result.errors++) result.firstBad = n;
                    continue;
                }
            }
            if (!result.errors++) result.firstBad = n;
            return result;
        }
    }
    return result;
}

/** Verifica o limite persistido no MBR, inclusive o deslocamento da particao. */
inline uint32_t partitionEnd(const uint8_t* mbr, uint32_t limit) {
    if (mbr[510] != 0x55 || mbr[511] != 0xaa || (mbr[450] != 0x0b && mbr[450] != 0x0c))
        return 0;
    auto le32 = [](const uint8_t* p) {
        return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    };
    const uint32_t start = le32(mbr + 454), size = le32(mbr + 458);
    if (!start || start >= limit || !size || size > limit - start) return 0;
    for (unsigned i = 1; i < 4; ++i) if (mbr[450 + 16 * i]) return 0;
    return start + size;
}

// Exclusivo do formato destrutivo. Testar separacoes de potencias de dois
// (enderecos que podem se repetir) e pontos distribuidos por todo o cartao.
// Escrever todos antes de reler para detectar sobreposicao entre enderecos.
template<class Write, class Read>
Sample probe(uint32_t sectors, uint32_t nonce, uint32_t* buffer, Write write, Read read) {
    Sample result;
    constexpr uint32_t base = 16384;  // 8 MiB a partir do inicio
    if (sectors <= base * 2 || !buffer) return result;
    uint32_t points[40];
    unsigned count = 0;
    auto add = [&](uint32_t n) {
        for (unsigned i = 0; i < count; ++i) if (points[i] == n) return;
        points[count++] = n;
    };
    add(base);
    for (uint64_t delta = base; base + delta < sectors; delta *= 2) add(base + delta);
    for (unsigned i = 1; i < 16; ++i) add(base + uint64_t(sectors - base) * i / 16);
    add(sectors - 1);
    auto pattern = [nonce](uint32_t n, unsigned word) {
        return nonce ^ n ^ (0x9e3779b9u * word);
    };
    auto bad = [&](uint32_t n) {
        if (!result.errors++) result.firstBad = n;
    };
    for (unsigned i = 0; i < count; ++i) {
        for (unsigned w = 0; w < 128; ++w) buffer[w] = pattern(points[i], w);
        if (!write(points[i], buffer)) {
            bad(points[i]);
            return result;
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        std::memset(buffer, 0, 512);
        if (!read(points[i], buffer)) {
            bad(points[i]);
            return result;
        }
        ++result.checked;
        const uint32_t found = buffer[0] ^ nonce;
        unsigned w = 1;
        while (w < 128 && buffer[w] == pattern(found, w)) ++w;
        if (w == 128 && found == points[i]) continue;
        bad(points[i]);
        if (w == 128) {
            for (unsigned j = 0; j < count; ++j)
                if (points[j] == found) ++result.aliases;
        }
    }
    return result;
}

}  // namespace celer::sd_format
