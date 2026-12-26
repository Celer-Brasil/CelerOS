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

}  // namespace celer
