// Storage dos apps com a NVS cheia (main/Utils/AppStore.cpp), numa NVS falsa
// com as contas da real: 5 paginas de 126 entradas, uma reservada.
//   g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -o app_store test/cpp/app_store_test.cpp && ./app_store
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using esp_err_t = int;
enum { ESP_OK = 0, ESP_ERR_NVS_NOT_FOUND = 1, ESP_ERR_NVS_NOT_ENOUGH_SPACE = 2 };
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
enum nvs_type_t { NVS_TYPE_BLOB };
using nvs_handle_t = int;
struct nvs_stats_t { size_t used_entries, free_entries, available_entries, total_entries, namespace_count; };
struct nvs_entry_info_t { char namespace_name[16]; char key[16]; nvs_type_t type; };

static std::map<std::string, std::map<std::string, std::string>> g_nvs;
static std::vector<std::string> g_open;
static size_t cost(size_t len) { return (len + 31) / 32 + 2; }
static size_t used() {
    size_t n = 0;
    for (auto& s : g_nvs) { n++; for (auto& v : s.second) n += cost(v.second.size()); }
    return n;
}
static esp_err_t nvs_get_stats(const char*, nvs_stats_t* s) {
    *s = {used(), 630 - used(), 504 - used(), 630, g_nvs.size()};
    return ESP_OK;
}
static esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* h) {
    if (!g_nvs.count(ns)) {
        if (mode == NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
        if (used() + 1 > 504) return ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        g_nvs[ns];
    }
    g_open.push_back(ns);
    *h = (int)g_open.size() - 1;
    return ESP_OK;
}
static void nvs_close(nvs_handle_t) {}
static esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
static esp_err_t nvs_erase_key(nvs_handle_t h, const char* k) { return g_nvs[g_open[h]].erase(k) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND; }
static esp_err_t nvs_erase_all(nvs_handle_t h) { g_nvs[g_open[h]].clear(); return ESP_OK; }
static esp_err_t nvs_set_blob(nvs_handle_t h, const char* k, const void* d, size_t n) {
    if (used() + cost(n) > 504) return ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    g_nvs[g_open[h]][k] = std::string((const char*)d, n);
    return ESP_OK;
}
static esp_err_t nvs_get_blob(nvs_handle_t h, const char* k, void* d, size_t* n) {
    auto& s = g_nvs[g_open[h]];
    auto it = s.find(k);
    if (it == s.end()) return ESP_ERR_NVS_NOT_FOUND;
    if (d) memcpy(d, it->second.data(), it->second.size());
    *n = it->second.size();
    return ESP_OK;
}
struct Iter { std::vector<nvs_entry_info_t> all; size_t at = 0; };
using nvs_iterator_t = Iter*;
static esp_err_t nvs_entry_find(const char*, const char*, nvs_type_t t, nvs_iterator_t* it) {
    auto* i = new Iter;
    for (auto& s : g_nvs) for (auto& v : s.second) {
        nvs_entry_info_t e = {};
        snprintf(e.namespace_name, 16, "%s", s.first.c_str());
        snprintf(e.key, 16, "%s", v.first.c_str());
        e.type = t;
        i->all.push_back(e);
    }
    if (i->all.empty()) { delete i; *it = nullptr; return ESP_ERR_NVS_NOT_FOUND; }
    *it = i;
    return ESP_OK;
}
static void nvs_entry_info(nvs_iterator_t it, nvs_entry_info_t* e) { *e = it->all[it->at]; }
static esp_err_t nvs_entry_next(nvs_iterator_t* it) {
    if (++(*it)->at < (*it)->all.size()) return ESP_OK;
    delete *it;
    *it = nullptr;
    return ESP_ERR_NVS_NOT_FOUND;
}
static void nvs_release_iterator(nvs_iterator_t it) { delete it; }

static uint64_t g_free = 2 << 20;
struct FileSystem {
    static uint64_t getFreeSpace(const char*) { return g_free; }
    static bool mkdirs(const char* p) { std::error_code e; fs::create_directories(p, e); return fs::is_directory(p); }
    static bool exists(const char* p) { return fs::exists(p); }
    static bool isDirectory(const char* p) { return fs::is_directory(p); }
    static bool deleteFile(const char* p) { return fs::remove(p); }
    static bool removeTree(const char* p) { return fs::remove_all(p) > 0; }
    static bool writeFileAtomic(const char* p, const void* d, size_t n) {
        std::ofstream f(p, std::ios::binary);
        f.write((const char*)d, (std::streamsize)n);
        return (bool)f;
    }
};
#define APP_STORE_ROOT "app_store_tmp"
#include "../../main/Utils/AppStore.cpp"

#define CHECK(x) do { if (!(x)) { printf("falhou linha %d: %s\n", __LINE__, #x); return 1; } } while (0)

static std::string read(const std::string& ns, const char* key) {
    size_t n = 0;
    char* b = AppStore::get(ns, key, &n);
    std::string s = b ? std::string(b, n) : "<nada>";
    free(b);
    return s;
}
static bool save(const std::string& ns, const char* key, const std::string& v) { return AppStore::put(ns, key, v.data(), v.size()); }

int main() {
    fs::remove_all(APP_STORE_ROOT);
    // Com folga, tudo segue na NVS e nenhum arquivo nasce
    CHECK(save("h_00000001", "a", "1") && read("h_00000001", "a") == "1" && !fs::exists(APP_STORE_ROOT));
    // A placa do defeito: apps encheram a NVS e o sistema nao grava mais nada
    g_nvs["app_grants"]["g1"] = std::string(8, 'g');
    g_nvs["app_abcdefghijk"]["velho"] = std::string(300, 'v');
    g_nvs["settings"]["wifi"] = std::string(64, 'w');
    for (int i = 0; used() + cost(1500) <= 504; i++) g_nvs["h_0000001" + std::to_string(i)]["jogo"] = std::string(1500, char('A' + i));
    while (used() + cost(8) <= 504) g_nvs["h_00000001"]["k" + std::to_string(used())] = "enchendo";
    const auto before = g_nvs;
    nvs_handle_t h;
    CHECK(nvs_open("app_grants", NVS_READWRITE, &h) == ESP_OK && nvs_set_blob(h, "g2", "12345678", 8) != ESP_OK);
    CHECK(AppStore::makeRoom());
    nvs_stats_t st;
    nvs_get_stats(nullptr, &st);
    CHECK(st.available_entries >= AppStore::kReserveEntries);
    CHECK(nvs_set_blob(h, "g2", "12345678", 8) == ESP_OK);
    // Nenhum valor se perde, e o que nao e Storage de app nao sai da NVS
    for (auto& s : before) for (auto& v : s.second) CHECK(read(s.first, v.first.c_str()) == v.second);
    CHECK(g_nvs["app_grants"].size() == 2 && g_nvs["settings"].size() == 1 && g_nvs["app_abcdefghijk"].size() == 1);
    // Um valor grande numa NVS sem folga vai para arquivo, sem comer a reserva
    for (int i = 0; i < 12; i++) CHECK(save("h_0000002" + std::string(1, char('a' + i)), "partida", std::string(3000, char('a' + i))));
    for (int i = 0; i < 12; i++) CHECK(read("h_0000002" + std::string(1, char('a' + i)), "partida") == std::string(3000, char('a' + i)));
    nvs_get_stats(nullptr, &st);
    CHECK(st.available_entries >= AppStore::kReserveEntries - 1);
    // Regravar, esvaziar e limpar nunca trazem o valor antigo de volta
    CHECK(save("h_0000002a", "partida", "nova") && read("h_0000002a", "partida") == "nova");
    CHECK(save("h_0000002a", "partida", "") && read("h_0000002a", "partida") == "<nada>");
    CHECK(AppStore::clear("h_0000002b") && read("h_0000002b", "partida") == "<nada>");
    // Queda de energia entre o arquivo e a NVS: vale o arquivo
    CHECK(save("h_0000002c", "x", std::string(3000, 'n')));
    g_nvs["h_0000002c"]["x"] = "velho";
    CHECK(read("h_0000002c", "x") == std::string(3000, 'n'));
    CHECK(save("h_0000002c", "x", "") && read("h_0000002c", "x") == "<nada>");
    // Chave hostil fica na pasta do app; bytes nulos sobrevivem
    const std::string raw("a\0b", 3);
    while (fits(8)) g_nvs["h_00000001"]["z" + std::to_string(used())] = "enchendo";
    CHECK(save("h_0000002d", "../../x", raw) && read("h_0000002d", "../../x") == raw);
    CHECK(fs::exists(APP_STORE_ROOT "/h_0000002d/2e2e2f2e2e2f78"));
    // /local cheio: recusa e preserva o anterior
    g_free = 1000;
    CHECK(!save("h_0000002d", "../../x", "outro") && read("h_0000002d", "../../x") == raw);
    fs::remove_all(APP_STORE_ROOT);
    puts("app_store: ok");
}
