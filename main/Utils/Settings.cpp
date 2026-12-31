#include "Settings.h"

#include "CelerSettings.h"

#include <atomic>
#include <cstdio>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "Compat/Millis.h"

namespace Settings {

namespace {

// Guarda o numero ate o vencimento. A chave vazia indica vaga livre.
// O espaco que era das strings decimais paga o mutex estatico. O tick
// sem pendencia nao toma o mutex nem consulta o relogio.
struct Pending {
    char key[16];
    int value;
    uint32_t dueMs;
};
Pending s_pending[8];
std::atomic<bool> s_dirty{false};

struct PendingLock {
    static SemaphoreHandle_t mutex() {
        static StaticSemaphore_t storage;
        static SemaphoreHandle_t handle = xSemaphoreCreateMutexStatic(&storage);
        return handle;
    }
    PendingLock() { xSemaphoreTake(mutex(), portMAX_DELAY); }
    ~PendingLock() { xSemaphoreGive(mutex()); }
};

bool writeInt(const char* key, int value) {
    char buf[16];
    const int n = snprintf(buf, sizeof(buf), "%d", value);
    return n > 0 && (size_t)n < sizeof(buf) && CelerSettings::set(key, buf);
}

void drain(bool force) {
    PendingLock lock;
    const uint32_t now = millis();
    bool dirty = false;
    for (auto& p : s_pending) {
        if (!p.key[0]) continue;
        if (force || (int32_t)(now - p.dueMs) >= 0) {
            if (writeInt(p.key, p.value)) {
                p.key[0] = 0;
                continue;
            }
            // NVS indisponivel: preserva o ajuste sem insistir a cada giro.
            p.dueMs = now + 5000;
        }
        dirty = true;
    }
    s_dirty.store(dirty, std::memory_order_release);
}

int defaultIntOf(const KeyDef& d) {
    int v = 0;
    if (!parseInt(d.def, &v)) v = 0;
    return clampInt(d, v);
}

}  // namespace

bool getBool(const char* key, bool def) {
    const char* d = def ? "1" : "";
    const std::string s = CelerSettings::get(key, d);
    bool v = def;
    return parseBool(s.c_str(), &v) ? v : def;
}

bool getBool(const char* key) {
    const KeyDef* d = lookup(key);
    const bool def = (d != nullptr && d->type == Type::Bool) ? (d->def[0] == '1') : false;
    return getBool(key, def);
}

int getInt(const char* key, int def) {
    const KeyDef* d = lookup(key);
    int v = def;
    const std::string s = CelerSettings::get(key, "");
    if (!s.empty() && parseInt(s.c_str(), &v)) {
        return (d != nullptr) ? clampInt(*d, v) : v;
    }
    return (d != nullptr) ? clampInt(*d, def) : def;
}

int getInt(const char* key) {
    const KeyDef* d = lookup(key);
    return getInt(key, (d != nullptr) ? defaultIntOf(*d) : 0);
}

std::string getStr(const char* key, const char* def) {
    return CelerSettings::get(key, def);
}

bool setBool(const char* key, bool value) {
    if (key == nullptr) return false;
    const KeyDef* d = lookup(key);
    if (d != nullptr && d->type != Type::Bool) return false;
    // false apaga a chave (convencao do WebManager/Notifications); todo
    // leitor do firmware compara com "1".
    return CelerSettings::set(key, value ? "1" : "");
}

bool setInt(const char* key, int value) {
    if (key == nullptr) return false;
    const KeyDef* d = lookup(key);
    if (d != nullptr) {
        if (d->type != Type::Int) return false;
        value = clampInt(*d, value);
    }
    PendingLock lock;
    if (!writeInt(key, value)) return false;
    // Um ajuste imediato mais novo nao pode ser desfeito pelo debounce.
    for (auto& p : s_pending)
        if (p.key[0] && std::strcmp(p.key, key) == 0) p.key[0] = 0;
    return true;
}

bool setStr(const char* key, const char* value) {
    if (key == nullptr) return false;
    return CelerSettings::set(key, value);
}

bool setIntDebounced(const char* key, int value, uint32_t delayMs) {
    if (key == nullptr) return false;
    const KeyDef* d = lookup(key);
    if (d != nullptr) {
        if (d->type != Type::Int) return false;
        value = clampInt(*d, value);
    }
    const size_t len = strnlen(key, sizeof(Pending::key));
    if (!len || len == sizeof(Pending::key)) return false;  // nunca trunca uma chave NVS
    PendingLock lock;
    Pending* slot = nullptr;
    for (auto& p : s_pending) {
        if (p.key[0] && std::strcmp(p.key, key) == 0) {
            slot = &p;
            break;
        }
        if (!p.key[0] && !slot) slot = &p;
    }
    if (!slot) return writeInt(key, value);
    if (!slot->key[0]) std::memcpy(slot->key, key, len + 1);
    slot->value = value;
    slot->dueMs = millis() + delayMs;
    s_dirty.store(true, std::memory_order_release);
    return true;
}

void tick() {
    if (!s_dirty.load(std::memory_order_acquire)) return;
    static std::atomic<uint32_t> last{0};
    const uint32_t now = millis();
    if (now - last.load(std::memory_order_relaxed) < 200) return;
    last.store(now, std::memory_order_relaxed);
    drain(false);
}

void flush() { drain(true); }

void migrate() {
    // Import one-shot dos .txt da era pre-NVS (idempotente). Antes isso so
    // rodava no WebManager; nas placas sem web server nunca acontecia.
    CelerSettings::migrateLegacy();

    int ver = 0;
    const std::string s = CelerSettings::get("settings_ver", "");
    if (s.empty() || !parseInt(s.c_str(), &ver) || ver < kSchemaVersion) {
        char buf[8];
        const int n = snprintf(buf, sizeof(buf), "%d", kSchemaVersion);
        if (n > 0 && (size_t)n < sizeof(buf)) CelerSettings::set("settings_ver", buf);
    }
}

}  // namespace Settings
