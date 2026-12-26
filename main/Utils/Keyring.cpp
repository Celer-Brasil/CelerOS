#include "Keyring.h"
#include "nvs.h"
#include "psa/crypto.h"
#include <cstring>
#include <mutex>
#include <cstdio>
#include <cerrno>

namespace Keyring {
namespace {
constexpr char NS[] = "os_keyring";
constexpr char Master[] = "_master";
std::mutex mutex;
struct Store {
    nvs_handle_t handle = 0;
    explicit Store(nvs_open_mode_t mode) { nvs_open(NS, mode, &handle); }
    ~Store() { if (handle) nvs_close(handle); }
};

bool validName(const char* name) {
    size_t n = strlen(name);
    if (!n || n > 15 || name[0] == '_') return false;
    return strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_-") == n;
}

// Um unico blob por nome: a troca da URL e do segredo e atomica.
// AES-GCM autentica nome e URL. A chave local tambem vive no NVS:
// protecao fisica da particao requer flash encryption.
struct Record {
    char url[MaxUrl + 1];
    uint8_t nonce[12];
    uint8_t data[MaxToken + 16];
};

bool load(nvs_handle_t h, const char* name, Record& rec, size_t& len) {
    size_t n = sizeof(rec);
    if (nvs_get_blob(h, name, &rec, &n) != ESP_OK ||
        n <= offsetof(Record, data) + 16 || rec.url[MaxUrl] || !valid(name, rec.url)) return false;
    len = n - offsetof(Record, data);
    return true;
}

bool crypt(nvs_handle_t h, const char* name, Record& rec, uint8_t* plain, size_t& len, bool write) {
    uint8_t key[32];
    size_t n = sizeof(key);
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    esp_err_t err = nvs_get_blob(h, Master, key, &n);
    if (err == ESP_ERR_NVS_NOT_FOUND && write) {
        if (psa_generate_random(key, sizeof(key)) != PSA_SUCCESS ||
            nvs_set_blob(h, Master, key, sizeof(key)) != ESP_OK || nvs_commit(h) != ESP_OK) return false;
    } else if (err != ESP_OK || n != sizeof(key)) return false;

    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_AES);
    psa_set_key_algorithm(&a, PSA_ALG_GCM);
    psa_set_key_usage_flags(&a, write ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
    psa_key_id_t id = 0;
    bool ok = psa_import_key(&a, key, sizeof(key), &id) == PSA_SUCCESS;
    explicit_bzero(key, sizeof(key));
    if (!ok) return false;
    uint8_t aad[16 + sizeof(rec.url)] = {};
    memcpy(aad, name, strlen(name));
    memcpy(aad + 16, rec.url, sizeof(rec.url));
    size_t out = 0;
    if (write) {
        ok = psa_generate_random(rec.nonce, sizeof(rec.nonce)) == PSA_SUCCESS &&
             psa_aead_encrypt(id, PSA_ALG_GCM, rec.nonce, sizeof(rec.nonce), aad, sizeof(aad),
                              plain, len, rec.data, sizeof(rec.data), &out) == PSA_SUCCESS;
    } else {
        ok = psa_aead_decrypt(id, PSA_ALG_GCM, rec.nonce, sizeof(rec.nonce), aad, sizeof(aad),
                              rec.data, len, plain, MaxToken, &out) == PSA_SUCCESS;
    }
    psa_destroy_key(id);
    len = out;
    return ok;
}
}

bool valid(const char* name, const char* url) {
    if (!validName(name)) return false;
    if (!strcmp(name, "openrouter") || !strcmp(name, "deepseek")) return !*url;
    if (strncmp(url, "https://", 8) || strlen(url) > MaxUrl) return false;
    const char* host = url + 8;
    size_t n = strspn(host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-");
    if (!n || host[n] != '/') return false;
    for (const char* p = host + n; *p; ++p)
        if (*p <= ' ' || *p > '~' || *p == '#' || *p == '\\') return false;
    return true;
}

bool save(const char* name, const char* url, const char* token) {
    size_t len = strlen(token);
    if (!valid(name, url) || !len || len > MaxToken) return false;
    for (const char* p = token; *p; ++p) if (*p <= ' ' || *p > '~') return false;
    if (!strcmp(name, "openrouter") && (strncmp(token, "sk-or-", 6) || len < 20)) return false;
    std::lock_guard<std::mutex> lock(mutex);
    Store s(NVS_READWRITE);
    Record rec = {};
    strcpy(rec.url, url);
    return s.handle && crypt(s.handle, name, rec, (uint8_t*)token, len, true) &&
           nvs_set_blob(s.handle, name, &rec, offsetof(Record, data) + len) == ESP_OK &&
           nvs_commit(s.handle) == ESP_OK;
}

std::string read(const char* name, const char* url) {
    if (!valid(name, url)) return {};
    std::lock_guard<std::mutex> lock(mutex);
    Store s(NVS_READONLY);
    Record rec = {};
    size_t len;
    uint8_t plain[MaxToken];
    std::string result;
    if (s.handle && load(s.handle, name, rec, len) && !strcmp(rec.url, url) &&
        crypt(s.handle, name, rec, plain, len, false)) result.assign((char*)plain, len);
    explicit_bzero(plain, sizeof(plain));
    return result;
}

bool has(const char* name) {
    if (!validName(name)) return false;
    std::lock_guard<std::mutex> lock(mutex);
    Store s(NVS_READONLY);
    size_t n = 0;
    return s.handle && nvs_get_blob(s.handle, name, nullptr, &n) == ESP_OK;
}

std::vector<Entry> list() {
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<Entry> entries;
    Store s(NVS_READONLY);
    if (!s.handle) return entries;
    nvs_iterator_t it = nullptr;
    esp_err_t err = nvs_entry_find("nvs", NS, NVS_TYPE_BLOB, &it);
    while (err == ESP_OK) {
        nvs_entry_info_t info = {};
        nvs_entry_info(it, &info);
        Record rec = {};
        size_t len;
        if (validName(info.key) && load(s.handle, info.key, rec, len))
            entries.push_back({info.key, rec.url});
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    return entries;
}

bool remove(const char* name) {
    if (!validName(name)) return false;
    std::lock_guard<std::mutex> lock(mutex);
    Store s(NVS_READWRITE);
    // Remover o cadastro nao deve reativar a credencial antiga.
    if (!strcmp(name, "openrouter") || !strcmp(name, "deepseek")) {
        char path[48];
        snprintf(path, sizeof(path), "/local/%s_key.txt", name);
        if (std::remove(path) != 0 && errno != ENOENT) return false;
    }
    return s.handle && nvs_erase_key(s.handle, name) == ESP_OK && nvs_commit(s.handle) == ESP_OK;
}

bool clear() {
    std::lock_guard<std::mutex> lock(mutex);
    Store s(NVS_READWRITE);
    return s.handle && nvs_erase_all(s.handle) == ESP_OK && nvs_commit(s.handle) == ESP_OK;
}
}
