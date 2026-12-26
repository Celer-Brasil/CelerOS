#pragma once
/**
 * @file ModuleRefs.h
 * @brief Referencias do GC. So se pode excluir depois de ler todas as
 * pastas e todos os deps.json completos, inclusive os apps fora da grade.
 */
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <string_view>
#include <sys/stat.h>

namespace celer {

class ModuleRefs {
public:
    // Limite de trabalho no boot. Acima dele adia o GC inteiro, sem usar
    // o prefixo como inventario completo. ENOENT e normal em cartao novo.
    bool collect(const char* root, std::string (*readFile)(const char*)) {
        DIR* dir = opendir(root);
        if (!dir) return errno == ENOENT;
        bool ok = false;
        int count = 0;
        for (;;) {
            errno = 0;
            const dirent* e = readdir(dir);
            if (!e) { ok = errno == 0; break; }
            const char* name = e->d_name;
            if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
            // .install pode guardar a unica copia da versao de rollback.
            if (++count > 50 || !strcmp(name, ".install")) break;
            if (e->d_type == DT_REG) continue;
            char path[320];
            int n = snprintf(path, sizeof(path), "%s/%s/deps.json", root, name);
            if (n < 0 || (size_t)n >= sizeof(path)) break;
            struct stat st;
            if (stat(path, &st) != 0) {
                if (errno == ENOENT || (errno == ENOTDIR && e->d_type == DT_UNKNOWN)) continue;
                break;
            }
            if (!S_ISREG(st.st_mode) || !add(readFile(path))) break;
        }
        return closedir(dir) == 0 && ok;
    }

    // O parser tolerante do runtime devolve pares ate de arquivo cortado.
    // Aqui exigimos o objeto inteiro, no formato flat que o SDK escreve.
    bool add(std::string_view json) {
        size_t i = 0;
        auto skipWs = [&]() {
            while (i < json.size() && (json[i] == ' ' || json[i] == '\t' ||
                                       json[i] == '\n' || json[i] == '\r')) ++i;
        };
        auto take = [&](char c) {
            skipWs();
            if (i == json.size() || json[i] != c) return false;
            ++i;
            return true;
        };
        auto field = [&](std::string_view& out) {
            if (!take('"')) return false;
            const size_t start = i;
            while (i < json.size() && json[i] != '"') {
                if ((unsigned char)json[i] < 32 || json[i] == '\\') return false;
                ++i;
            }
            if (i == start || i == json.size()) return false;
            out = json.substr(start, i - start);
            ++i;
            return true;
        };
        if (!take('{')) return false;
        if (!take('}')) {
            int pairs = 0;
            do {
                std::string_view name, version;
                if (++pairs > 32 || !field(name) || !take(':') || !field(version)) return false;
                const uint32_t id = key(name, version);
                if (!contains(id)) {
                    if (size_ == kMax) return false;
                    ids_[size_++] = id;
                }
            } while (take(','));
            if (!take('}')) return false;
        }
        skipWs();
        return i == json.size();
    }

    bool needed(std::string_view name, std::string_view version) const {
        return contains(key(name, version));
    }

private:
    // Espaco fixo na CYD. Uma colisao so preserva uma versao a mais.
    static constexpr size_t kMax = 128;
    uint32_t ids_[kMax];
    size_t size_ = 0;

    static uint32_t key(std::string_view name, std::string_view version) {
        uint32_t h = 2166136261u;
        for (unsigned char c : name) h = (h ^ c) * 16777619u;
        h = (h ^ '/') * 16777619u;
        for (unsigned char c : version) h = (h ^ c) * 16777619u;
        return h;
    }

    bool contains(uint32_t id) const {
        for (size_t i = 0; i < size_; ++i) if (ids_[i] == id) return true;
        return false;
    }
};

}  // namespace celer
