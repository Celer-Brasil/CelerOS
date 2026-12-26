#pragma once
/**
 * @file ManifestFilter.h
 * @brief Le um app.json em fatias descartando o valor de "changelog".
 *
 * O historico de versoes passa de 10 KB e so a loja o usa. Com o arquivo
 * inteiro numa std::string, o launcher pedia um bloco contiguo desse tamanho
 * a cada volta de app, e na CYD com o heap fragmentado o new abortava.
 */
#include <stddef.h>
#include <stdio.h>
#include <string>
#include <string.h>

namespace celer {

class ManifestFilter {
public:
    /// Alimenta uma fatia; emit(char) recebe o texto sem o changelog ("").
    template <class Emit>
    void feed(const char* p, size_t n, Emit emit) {
        for (size_t i = 0; i < n; i++) {
            const char c = p[i];
            if (inString_) {
                if (!skipping_) emit(c);
                if (escape_) { escape_ = false; hit_ = false; continue; }
                if (c == '\\') { escape_ = true; continue; }
                if (c != '"') {
                    if (hit_ && (len_ >= kKeyLen || kKey[len_] != c)) hit_ = false;
                    len_++;
                    continue;
                }
                inString_ = false;
                if (skipping_) { skipping_ = false; emit('"'); }
                else key_ = hit_ && len_ == kKeyLen;
                continue;
            }
            if (c == '"') {
                inString_ = true;
                skipping_ = armed_;
                armed_ = key_ = false;
                hit_ = depth_ == 1;
                len_ = 0;
            } else if (c == ':') {
                armed_ = key_;
                key_ = false;
            } else if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
                armed_ = key_ = false;
                if (c == '{' || c == '[') depth_++;
                else if (c == '}' || c == ']') depth_--;
            }
            emit(c);
        }
    }

private:
    static constexpr const char* kKey = "changelog";
    static constexpr size_t kKeyLen = 9;
    size_t len_ = 0;
    int depth_ = 0;
    bool inString_ = false, escape_ = false, hit_ = false;
    bool key_ = false, armed_ = false, skipping_ = false;
};

/// Le o manifesto filtrado. O chamador mantem a posse do arquivo.
/// Os app.json de fabrica cabem em 1 KiB depois do filtro, mesmo com
/// historicos longos. Se faltar bloco ou o resultado for maior, a primeira
/// passada ainda serve para medir e a segunda aloca so o tamanho exato.
template <class CanAlloc>
std::string readFilteredManifest(FILE* f, CanAlloc canAlloc) {
    constexpr size_t kFast = 1024;
    constexpr size_t kLimit = 64 * 1024;
    std::string out;
    if (canAlloc(kFast + 1)) out.resize(kFast);
    for (int pass = 0; ; ++pass) {
        ManifestFilter filter;
        char chunk[256];
        size_t n, at = 0;
        while ((n = fread(chunk, 1, sizeof(chunk), f)) != 0) {
            filter.feed(chunk, n, [&](char c) {
                if (at < out.size()) out[at] = c;
                ++at;
            });
            if (at > kLimit) return {};
        }
        if (ferror(f) || (pass && at != out.size())) return {};
        if (at <= out.size()) {
            out.resize(at);
            return out;
        }
        std::string().swap(out);  // libera antes da sonda, sem dois blocos vivos
        if (fseek(f, 0, SEEK_SET) != 0 || !canAlloc(at + 1)) return {};
        out.resize(at);
    }
}

}  // namespace celer
