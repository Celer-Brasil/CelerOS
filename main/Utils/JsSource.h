#pragma once

/**
 * @file JsSource.h
 * @brief Leitura do fonte de apps e servicos com alternativa para heap fragmentado.
 */
#include "JsStrip.h"
#include <stdio.h>
#include <stdlib.h>

namespace celer {

// Arquivo aberto no inicio, fechado pelo chamador. expected e o tamanho
// validado pelo host de servicos (zero para main.js). alloc devolve memoria
// compativel com free, e recebe true so na tentativa rapida em PSRAM.
template<class Alloc>
char* readJsSource(FILE* f, bool psram, size_t expected, size_t& len, bool& oom, Alloc alloc) {
    len = 0;
    oom = false;
    size_t raw = expected;
    if (psram && !raw && fseek(f, 0, SEEK_END) == 0) {
        const long end = ftell(f);
        if (fseek(f, 0, SEEK_SET) != 0) return nullptr;
        if (end > 0) raw = (size_t)end;
    }
    if (psram && raw) {
        char* buf = alloc(raw + 1, true);
        if (buf) {
            if (fread(buf, 1, raw, f) != raw || fgetc(f) != EOF || ferror(f)) {
                free(buf);
                return nullptr;
            }
            JsStripper strip(buf);
            strip.feed(buf, raw);
            len = strip.finish();
            if (!len) {
                free(buf);
                return nullptr;
            }
            buf[len] = 0;
            return buf;
        }
    }

    // Sem PSRAM ou sem bloco para o arquivo bruto: medir antes de alocar.
    char chunk[512];
    auto pass = [&](JsStripper& strip, size_t& bytes) {
        bytes = 0;
        size_t n;
        while ((n = fread(chunk, 1, sizeof(chunk), f)) != 0) {
            bytes += n;
            if (raw && bytes > raw) return false;
            strip.feed(chunk, n);
        }
        return !ferror(f) && (!raw || bytes == raw);
    };
    size_t bytes, need;
    // O contador e o escritor nao precisam coexistir na pilha.
    {
        JsStripper count;
        if (!pass(count, bytes)) return nullptr;
        raw = bytes;
        need = count.finish();
    }
    if (!need || fseek(f, 0, SEEK_SET) != 0) return nullptr;
    char* buf = alloc(need + 1, false);
    if (!buf) {
        oom = true;
        return nullptr;
    }
    JsStripper fill(buf, need);
    if (!pass(fill, bytes) || fill.finish() != need) {
        free(buf);
        return nullptr;
    }
    buf[need] = 0;
    len = need;
    return buf;
}

}  // namespace celer
