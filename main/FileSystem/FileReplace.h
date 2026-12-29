#pragma once

/**
 * @file FileReplace.h
 * @brief Escrita ao lado do destino e troca no VFS, testaveis no host.
 */

#include "../Utils/Crc32.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <new>
#include <sys/stat.h>
#include <unistd.h>

namespace celer::file_replace {

// O chamador ja validou o caminho (pathOk, abaixo de 512 bytes). Sem
// excecoes, o malloc permite devolver erro se a CYD estiver sem bloco.
struct FreePath { void operator()(char* p) const { free(p); } };
using Path = std::unique_ptr<char[], FreePath>;

inline Path sibling(const char* path, const char (&suffix)[5]) {
    const size_t n = strlen(path);
    Path out(static_cast<char*>(malloc(n + 5)));
    if (out) {
        memcpy(out.get(), path, n);
        memcpy(out.get() + n, suffix, 5);
    }
    return out;
}

/** Cria sem truncar a origem de uma copia, um arquivo do usuario ou o
 *  temporario de outra task. Uma sobra de queda de energia nao bloqueia
 *  a proxima escrita. */
inline FILE* openTemp(const char* dest, Path& tmp) {
    tmp = sibling(dest, ".tmp");
    if (!tmp) return nullptr;
    const size_t last = strlen(dest) + 3;
    for (int i = 0; i < 10; ++i) {
        if (i) tmp[last] = '0' + i;
        int fd = open(tmp.get(), O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (fd < 0) {
            if (errno == EEXIST) continue;
            return nullptr;
        }
        FILE* f = fdopen(fd, "wb");
        if (!f) {
            close(fd);
            unlink(tmp.get());
        }
        return f;
    }
    return nullptr;
}

/** O FAT pode aceitar todos os bytes e devolver outro conteudo. Reabrir
 *  o temporario fechado antes de tocar na versao anterior. */
inline bool matches(const char* path, uint64_t length, uint32_t expected) {
    constexpr size_t block = 4096;
    const size_t cap = length < block ? size_t(length) : block;
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[cap ? cap : 1]);
    if (!buf) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    uint32_t crc = 0;
    while (length) {
        const size_t n = length < cap ? size_t(length) : cap;
        if (fread(buf.get(), 1, n, f) != n) break;
        crc = checksum::crc32(buf.get(), n, crc);
        length -= n;
    }
    const bool ok = !length && crc == expected && fgetc(f) == EOF && !ferror(f);
    return fclose(f) == 0 && ok;
}

/** Apenas no FAT e apenas para EEXIST: guarda o destino antes de trocar.
 *  Se a restauracao tambem falhar, preserva o .bak para recuperacao.
 *  O teste injeta os erros de rename sem depender de um cartao. */
template<class Rename>
bool replaceFat(const char* from, const char* to, Rename move) {
    if (move(from, to) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat st;
    if (stat(from, &st) != 0 || !S_ISREG(st.st_mode) ||
        stat(to, &st) != 0 || !S_ISREG(st.st_mode)) return false;

    Path backup = sibling(to, ".bak");
    if (!backup) return false;
    // O proprio arquivo de origem pode se chamar <destino>.bak.
    const size_t last = strlen(to) + 3;
    for (int i = 1; stat(backup.get(), &st) == 0; ++i) {
        if (i > 9) return false;
        backup[last] = '0' + i;
    }
    if (errno != ENOENT) return false;
    if (move(to, backup.get()) != 0) return false;
    if (move(from, to) != 0) {
        move(backup.get(), to);
        return false;
    }
    unlink(backup.get());
    return true;
}

}  // namespace celer::file_replace
