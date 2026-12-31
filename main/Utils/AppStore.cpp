#include "AppStore.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifndef CELER_HOST_TEST  // o teste host fornece NVS e FileSystem falsos
#include "nvs.h"
#include "../FileSystem/FileSystem.h"
#endif

namespace {

#ifndef APP_STORE_ROOT
#define APP_STORE_ROOT "/local/storage"
#endif

// /local tambem recebe apps, icones e logs: parar antes de enche-lo
constexpr uint64_t kMinFreeBytes = 64 * 1024;
constexpr size_t kMaxValue = 4096;

std::string dirOf(const std::string& ns) { return std::string(APP_STORE_ROOT "/") + ns; }

// A chave aceita qualquer byte ("/", ".."): em hex nao vira caminho
std::string fileOf(const std::string& ns, const char* key) {
    std::string p = dirOf(ns) + "/";
    for (const char* c = key; *c; c++) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02x", (unsigned)(uint8_t)*c);
        p += hex;
    }
    return p;
}

// free_entries inclui a pagina que a NVS reserva para si (126 entradas) e nao
// serve de medida: com ela a folga de 128 virava 2, e os apps deixavam o
// sistema sem espaco ate para gravar uma permissao.
bool fits(size_t len) {
    nvs_stats_t st;
    return nvs_get_stats(nullptr, &st) == ESP_OK &&
           st.available_entries >= (len + 31) / 32 + 2 + AppStore::kReserveEntries;
}

bool eraseNvs(const std::string& ns, const char* key) {
    nvs_handle_t h;
    // Abrir para escrita CRIA o namespace: numa NVS cheia, so se ele existe
    if (nvs_open(ns.c_str(), NVS_READONLY, &h) != ESP_OK) return true;
    nvs_close(h);
    if (nvs_open(ns.c_str(), NVS_READWRITE, &h) != ESP_OK) return false;
    const esp_err_t e = nvs_erase_key(h, key);
    const bool ok = (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

char* readNvs(const std::string& ns, const char* key, size_t* len) {
    nvs_handle_t h;
    if (nvs_open(ns.c_str(), NVS_READONLY, &h) != ESP_OK) return nullptr;
    char* buf = nullptr;
    size_t n = 0;
    if (nvs_get_blob(h, key, nullptr, &n) == ESP_OK && (buf = (char*)malloc(n + 1)) != nullptr) {
        if (nvs_get_blob(h, key, buf, &n) == ESP_OK) {
            buf[n] = '\0';
            *len = n;
        } else {  // corrida/valor mudou: nao devolve bytes velhos
            free(buf);
            buf = nullptr;
        }
    }
    nvs_close(h);
    return buf;
}

bool writeNvs(const std::string& ns, const char* key, const void* data, size_t len) {
    nvs_handle_t h;
    if (nvs_open(ns.c_str(), NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = nvs_set_blob(h, key, data, len) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

// Arquivo gravado por inteiro ANTES de soltar a copia da NVS: uma queda de
// energia no meio deixa as duas, e o arquivo (o mais novo) vale.
bool writeFile(const std::string& ns, const char* key, const void* data, size_t len) {
    if (FileSystem::getFreeSpace("/local") < kMinFreeBytes + len) return false;
    if (!FileSystem::mkdirs(dirOf(ns).c_str())) return false;
    if (!FileSystem::writeFileAtomic(fileOf(ns, key).c_str(), data, len)) return false;
    eraseNvs(ns, key);
    return true;
}

// Namespaces do Storage dos apps. "app_grants" sao as permissoes. O nome
// cortado em 15 chars pode ser de um pacote longo que ainda vai migrar
// (JsStorage.cpp le esse formato direto da NVS): fica onde esta.
bool isAppData(const char* ns) {
    if (strncmp(ns, "h_", 2) == 0) return strlen(ns) == 10;
    return strncmp(ns, "app_", 4) == 0 && strcmp(ns, "app_grants") != 0 && strlen(ns) < 15;
}

}  // namespace

namespace AppStore {

char* get(const std::string& ns, const char* key, size_t* len) {
    const std::string path = fileOf(ns, key);
    if (FILE* f = fopen(path.c_str(), "rb")) {
        char* buf = (char*)malloc(kMaxValue + 1);
        size_t n = buf ? fread(buf, 1, kMaxValue, f) : 0;
        const bool bad = ferror(f) != 0;
        fclose(f);
        if (buf && !bad) {
            buf[n] = '\0';
            *len = n;
            return buf;
        }
        free(buf);
        return nullptr;
    }
    return readNvs(ns, key, len);
}

bool put(const std::string& ns, const char* key, const void* data, size_t len) {
    const std::string path = fileOf(ns, key);
    const bool filed = FileSystem::exists(path.c_str());
    if (len == 0) {
        // NVS primeiro: apagar so o arquivo traria de volta a copia antiga
        eraseNvs(ns, key);
        return !filed || FileSystem::deleteFile(path.c_str());
    }
    if (len > kMaxValue) return false;
    if (!filed && fits(len) && writeNvs(ns, key, data, len)) return true;
    return writeFile(ns, key, data, len);
}

bool clear(const std::string& ns) {
    nvs_handle_t h;
    bool ok = true;
    if (nvs_open(ns.c_str(), NVS_READONLY, &h) == ESP_OK) {
        nvs_close(h);
        ok = nvs_open(ns.c_str(), NVS_READWRITE, &h) == ESP_OK;
        if (ok) {
            ok = nvs_erase_all(h) == ESP_OK && nvs_commit(h) == ESP_OK;
            nvs_close(h);
        }
    }
    const std::string dir = dirOf(ns);
    if (FileSystem::isDirectory(dir.c_str())) ok = FileSystem::removeTree(dir.c_str()) && ok;
    return ok;
}

bool makeRoom() {
    if (fits(0)) return true;
    // Coletar antes de mexer: apagar invalida o iterador
    struct Item { char ns[16]; char key[16]; };
    std::vector<Item> items;
    nvs_iterator_t it = nullptr;
    esp_err_t e = nvs_entry_find("nvs", nullptr, NVS_TYPE_BLOB, &it);
    while (e == ESP_OK && it != nullptr && items.size() < 128) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        if (isAppData(info.namespace_name)) {
            Item item = {};
            snprintf(item.ns, sizeof(item.ns), "%s", info.namespace_name);
            snprintf(item.key, sizeof(item.key), "%s", info.key);
            items.push_back(item);
        }
        e = nvs_entry_next(&it);
    }
    if (it != nullptr) nvs_release_iterator(it);
    int moved = 0;
    for (const Item& item : items) {
        size_t len = 0;
        char* data = readNvs(item.ns, item.key, &len);
        if (data == nullptr) continue;
        // Ja existe arquivo: ele vale, e a copia da NVS so ocupa espaco
        const bool ok = FileSystem::exists(fileOf(item.ns, item.key).c_str())
                            ? eraseNvs(item.ns, item.key)
                            : writeFile(item.ns, item.key, data, len);
        free(data);
        if (!ok) break;
        moved++;
        if (fits(0)) break;
    }
    const bool ok = fits(0);
    nvs_stats_t st = {};
    nvs_get_stats(nullptr, &st);
    printf("[storage] NVS cheia: %d valores de apps movidos para /local, %u entradas livres\n",
           moved, (unsigned)st.available_entries);
    return ok;
}

}  // namespace AppStore
