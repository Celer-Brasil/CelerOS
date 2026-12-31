#include "Notifications.h"
#include "esp_log.h"
#include "../FileSystem/FileSystem.h"
#include "../Launcher/NotificationAlert.h"
#include "../Utils/Mem.h"
#include <cerrno>
#include <cstring>
#include <new>
#include <string_view>
#include <sys/stat.h>
#include "../Utils/Settings.h"
#include "../Display/ScreenPower.h"
#include "../Display/Theme.h"
#include "../UI/Kui.h"
#include "../Utils/GbProto.h"
#include "Compat/Millis.h"
#include <atomic>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

namespace {

const char* NF = "/local/notifications.txt";
std::recursive_mutex s_mux;
// Ordena as escritas do arquivo (tick x clear): sempre tomado ANTES do s_mux
std::mutex s_writeMux;
bool s_loaded = false;
int s_dnd = -1;                            // -1 = ler do NVS
void (*s_onDismiss)(uint32_t, bool) = nullptr;
// Gravacao adiada: push/remove vem da task do BLE e cada um regravava o
// arquivo inteiro (ate ~6 KB) no LittleFS, bloqueando o host NimBLE. O tick
// (service ALWAYS) consolida rajadas em no maximo 1 escrita/s.
// Atomico: o tick roda em todo present(). Sem a flag, cada quadro de jogo
// pegava os dois mutex so para descobrir que nao havia nada para gravar.
std::atomic<bool> s_dirty{false};
std::atomic<uint32_t> s_dirtyAtMs{0};
constexpr uint32_t kFlushMs = 1000;
// Backoff da regravacao apos falha (LittleFS cheio/erro): sem re-arma, a
// mudanca morria em silencio (s_dirty false antes do writeOut). Com re-arma
// a cada 1 s o disco cheio seria escrito sem parar — dobra ate 30 s e zera
// na primeira gravacao boa. Os dois pumps consultam o prazo.
std::atomic<uint32_t> s_flushDelay{kFlushMs};

void* allocate(size_t bytes) {
#if CONFIG_SPIRAM
    return mem::alloc(bytes, mem::Want::Psram);
#else
    return malloc(bytes);
#endif
}

// Um bloco por aviso, com tres textos terminados em NUL logo apos o
// cabecalho. A fila e privada do mutex. Nenhum ponteiro sai do lock.
struct Entry {
    int64_t epoch;
    Entry* next;
    uint32_t id;
    uint8_t titleLen, msgLen, srcLen;
    bool read;

    const char* title() const { return reinterpret_cast<const char*>(this + 1); }
    const char* msg() const { return title() + titleLen + 1; }
    const char* src() const { return msg() + msgLen + 1; }
    bool phone() const { return id && strncmp(src(), "phone:", 6) == 0; }
    size_t bytes() const { return titleLen + msgLen + srcLen + 3; }
};

using Text = std::string_view;
uint8_t clean(char* out, Text in, size_t limit) {
    const size_t len = celer::gb::latin1Into(out, limit, in.data(), in.size());
    for (size_t i = 0; i < len; ++i)
        if (out[i] == '|') out[i] = '/';
    out[len] = 0;
    return (uint8_t)len;
}

[[gnu::noinline]] Entry* makeEntry(int64_t epoch, Text title, Text msg, Text src, uint32_t id, bool read) {
    // O filtro nunca expande os bytes. Escreve no bloco final, sem um
    // segundo buffer de 251 bytes na pilha da task do BLE.
    const size_t t = title.size() < 64 ? title.size() : 64;
    const size_t m = msg.size() < 160 ? msg.size() : 160;
    const size_t s = src.size() < 24 ? src.size() : 24;
    void* block = allocate(sizeof(Entry) + t + m + s + 3);
    if (!block) return nullptr;
    auto* e = new (block) Entry{epoch, nullptr, id, 0, 0, 0, read};
    char* text = reinterpret_cast<char*>(e + 1);
    e->titleLen = clean(text, title, t);
    text += e->titleLen + 1;
    e->msgLen = clean(text, msg, m);
    e->srcLen = clean(text + e->msgLen + 1, src, s);
    return e;
}

struct History {
    Entry* first = nullptr;  // mais antiga, ordem do arquivo
    Entry* last = nullptr;
    int count = 0;

    void erase(Entry* prev, Entry* e) {
        if (prev) prev->next = e->next;
        else first = e->next;
        if (last == e) last = prev;
        --count;
        free(e);
    }
    void clear() { while (first) erase(nullptr, first); }
    bool removeId(uint32_t id) {
        Entry* prev = nullptr;
        for (Entry* e = first; e; prev = e, e = e->next) {
            if (e->id == id) {
                erase(prev, e);
                return true;
            }
        }
        return false;
    }
    void append(Entry* e) {
        if (count == Notifications::MAX) erase(nullptr, first);
        if (last) last->next = e;
        else first = e;
        last = e;
        e->next = nullptr;
        ++count;
    }
};
History s_notes;

// Aceita tambem a API 12 (sem origem, id e estado de leitura). So separa
// os seis campos usados. Uma linha com centenas de barras nao cria vetor.
bool parseLine(History& hist, char* line) {
    char* fields[6];
    int n = 0;
    while (n < 6) {
        fields[n++] = line;
        char* sep = strchr(line, '|');
        if (!sep) break;
        *sep = 0;
        line = sep + 1;
    }
    if (n < 3) return true;
    Entry* e = makeEntry(atoll(fields[0]), fields[1], fields[2], n == 6 ? fields[3] : "",
                         n == 6 ? (uint32_t)strtoul(fields[4], nullptr, 10) : 0,
                         n != 6 || strcmp(fields[5], "1") == 0);
    if (!e) return false;
    hist.append(e);
    return true;
}

// Le uma linha por vez, inclusive a ultima sem LF. Descarta uma linha
// longa inteira. Nao publica uma leitura parcial por erro ou falta de RAM.
bool readHistory(FILE* f, History& hist) {
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || st.st_size < 0) return false;
    if (!st.st_size || st.st_size > 16 * 1024) return true;
    constexpr size_t cap = 513;  // 512 bytes + LF
    char* buf = (char*)allocate(cap + 1);
    if (!buf) return false;
    bool ok = true, skip = false;
    size_t left = st.st_size, used = 0;
    while (left && ok) {
        const size_t ask = left < cap - used ? left : cap - used;
        if (fread(buf + used, 1, ask, f) != ask) { ok = false; break; }
        left -= ask;
        used += ask;
        size_t start = 0;
        for (size_t i = 0; i < used; ++i) {
            if (!buf[i]) skip = true;  // NUL corrompido invalida so a linha
            if (buf[i] != '\n') continue;
            if (i > start && buf[i - 1] == '\r') buf[i - 1] = 0;
            buf[i] = 0;
            if (!skip && !parseLine(hist, buf + start)) { ok = false; break; }
            skip = false;
            start = i + 1;
        }
        used -= start;
        if (used == cap) skip = true;
        if (skip) used = 0;
        else if (used && start) memmove(buf, buf + start, used);
    }
    if (ok && used) {
        if (buf[used - 1] == '\r') --used;
        buf[used] = 0;
        ok = parseLine(hist, buf);
    }
    free(buf);
    return ok && !ferror(f);
}

void loadLocked() {
    if (s_loaded) return;
    FILE* f = fopen(NF, "rb");
    if (!f) {
        s_loaded = errno == ENOENT;
        return;
    }
    History history;
    const bool ok = readHistory(f, history);
    fclose(f);
    if (!ok) {
        history.clear();
        return;
    }
    // Avisos que chegaram enquanto nao havia memoria para ler o arquivo.
    for (Entry* e = s_notes.first; e;) {
        Entry* next = e->next;
        if (e->id) history.removeId(e->id);
        history.append(e);
        e = next;
    }
    s_notes = history;
    s_loaded = true;
}

// Copia unica e falivel sob o mutex. A escrita atomica continua fora dele.
bool serializeLocked(char*& out, size_t& len) {
    size_t cap = 0;
    for (auto* e = s_notes.first; e; e = e->next)
        cap += e->titleLen + e->msgLen + e->srcLen + 40;
    if (!cap) return true;
    out = (char*)allocate(cap);
    if (!out) return false;
    for (auto* e = s_notes.first; e; e = e->next) {
        const int n = snprintf(out + len, cap - len, "%lld|%s|%s|%s|%lu|%d\n",
                               (long long)e->epoch, e->title(), e->msg(), e->src(),
                               (unsigned long)e->id, e->read ? 1 : 0);
        if (n < 0 || (size_t)n >= cap - len) return false;
        len += n;
    }
    return true;
}

bool writeOut(const char* out, size_t len) {
    const bool ok = len ? FileSystem::writeFileAtomic(NF, out, len)
                        : (FileSystem::deleteFile(NF) || errno == ENOENT);
    if (!ok) ESP_LOGW("celer.notif", "historico nao gravou em %s", NF);
    return ok;
}

// Marca o arquivo como sujo; o tick grava (coalesce rajadas do celular).
void saveLocked() {
    if (!s_dirty.load(std::memory_order_relaxed)) {
        s_dirtyAtMs.store(millis(), std::memory_order_relaxed);
        s_dirty.store(true, std::memory_order_release);
    }
}

}  // namespace

namespace Notifications {

void push(const std::string& title, const std::string& msg, const std::string& src,
          uint32_t extId) {
    bool quiet;
    std::string shown;
    {
        std::lock_guard<std::recursive_mutex> lock(s_mux);
        loadLocked();
        Entry* e = makeEntry(time(nullptr), title, msg, src, extId, false);
        if (!e) {
            ESP_LOGW("celer.notif", "sem memoria para novo aviso");
            return;  // preserva inclusive a versao anterior do mesmo id
        }
        if (extId) s_notes.removeId(extId);
        s_notes.append(e);
        saveLocked();
        quiet = dnd() || strcmp(e->src(), "phone:call") == 0;
        if (!quiet) shown.assign(e->title(), e->titleLen);
    }
    // Bipe + alerta aplicados no proximo tick (task da UI): push pode vir da
    // task do BLE, que nao toca no vidro nem no I2S. No watch o alerta em
    // tela cheia (NotificationAlert) substitui o toast; nas demais placas
    // fica o toast de sempre.
    if (quiet) return;
    ScreenPower::beep();
#if CONFIG_CELEROS_UI
    if (ScreenPower::supportsAod()) {
        NotificationAlert::request();
    } else {
        kui::Navigator::toast(shown, THEME_ACCENT, 3000);  // fila cross-task
    }
#else
    // Sem vidro: o aviso do push e o bipe + logcat
    celer_log_printf("[notif] %s\n", shown.c_str());
#endif
}

// Service ALWAYS: consolida as gravacoes adiadas. Roda nos dois pumps
// (celerLoop e present), entao tambem descarrega com app aberto.
void tick() {
    if (!s_dirty.load(std::memory_order_acquire)) return;
    const auto due = [] {
        const uint32_t since = s_dirtyAtMs.load(std::memory_order_relaxed);
        return millis() - since >= s_flushDelay.load(std::memory_order_relaxed);
    };
    if (!due()) return;
    std::lock_guard<std::mutex> wlock(s_writeMux);
    char* out = nullptr;
    size_t len = 0;
    bool ready;
    {
        std::lock_guard<std::recursive_mutex> lock(s_mux);
        if (!s_dirty.load(std::memory_order_relaxed) || !due()) return;
        loadLocked();
        s_dirty.store(false, std::memory_order_relaxed);
        ready = s_loaded && serializeLocked(out, len);
    }
    const bool ok = ready && writeOut(out, len);
    free(out);
    if (ok) {
        s_flushDelay.store(kFlushMs, std::memory_order_relaxed);
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    const uint32_t delay = s_flushDelay.load(std::memory_order_relaxed) * 2;
    s_flushDelay.store(delay > 30000 ? 30000 : delay, std::memory_order_relaxed);
    s_dirtyAtMs.store(millis(), std::memory_order_relaxed);
    s_dirty.store(true, std::memory_order_release);
}

Snapshot::~Snapshot() { free(entries); }

bool Snapshot::load(Mode mode) {
    free(entries);
    entries = nullptr;
    count = unread = 0;
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    loadLocked();
    if (!s_loaded && !s_notes.count) return false;
    const bool latest = mode == Mode::LatestUnread;
    size_t bytes = 0;
    Entry* newest = nullptr;
    for (auto* e = s_notes.first; e; e = e->next) {
        if (!e->read) { newest = e; ++unread; }
        bytes += e->bytes();
    }
    if (!bytes || (latest && !newest)) return true;
    const int n = latest ? 1 : s_notes.count;
    if (latest) bytes = newest->bytes();
    entries = (View*)allocate(n * sizeof(View) + bytes);
    if (!entries) return false;
    count = n;
    char* text = reinterpret_cast<char*>(entries + n);
    int i = n;
    for (auto* e = latest ? newest : s_notes.first; e; e = e->next) {
        memcpy(text, e->title(), e->bytes());
        const char* msg = text + e->titleLen + 1;
        new (entries + --i) View{e->epoch, text, msg, msg + e->msgLen + 1, e->id, e->read};
        if (latest) break;
        text += e->bytes();
        if (mode == Mode::OpenCenter) e->read = true;
    }
    if (mode == Mode::OpenCenter && unread) saveLocked();
    return true;
}

static bool dismiss(int index, uint32_t id, int64_t epoch, const std::string* title) {
    uint32_t extId = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(s_mux);
        loadLocked();
        Entry *prev = nullptr, *match = nullptr, *before = nullptr;
        int i = s_notes.count;
        for (Entry* e = s_notes.first; e; prev = e, e = e->next) {
            --i;
            bool same = i == index;
            if (title) same = id ? e->id == id : e->epoch == epoch && *title == e->title();
            if (same) {
                match = e;
                before = prev;
            }
        }
        if (!match) return false;
        if (match->phone()) extId = match->id;
        s_notes.erase(before, match);
        saveLocked();
    }
    if (extId && s_onDismiss) s_onDismiss(extId, false);
    return true;
}

bool removeAt(int index) { return dismiss(index, 0, 0, nullptr); }
bool removeMatching(uint32_t id, int64_t epoch, const std::string& title) {
    return dismiss(-1, id, epoch, &title);
}

bool removeById(uint32_t extId) {
    if (!extId) return false;
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    loadLocked();
    if (!s_notes.removeId(extId)) return false;
    saveLocked();
    return true;
}

void clear() {
    bool hadPhone = false;
    {
        std::lock_guard<std::mutex> wlock(s_writeMux);
        std::lock_guard<std::recursive_mutex> lock(s_mux);
        loadLocked();
        for (auto* e = s_notes.first; e; e = e->next) hadPhone |= e->phone();
        s_notes.clear();
        s_loaded = true;  // nao recarregar avisos apagados se o unlink falhou
        s_flushDelay.store(kFlushMs, std::memory_order_relaxed);
        s_dirty.store(false, std::memory_order_relaxed);
        if (!writeOut(nullptr, 0)) saveLocked();
    }
    if (hadPhone && s_onDismiss) s_onDismiss(0, true);
}

void setOnDismiss(void (*cb)(uint32_t id, bool all)) { s_onDismiss = cb; }

int unread() {
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    loadLocked();
    int n = 0;
    for (auto* e = s_notes.first; e; e = e->next) n += !e->read;
    return n;
}

bool dnd() {
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    if (s_dnd < 0) s_dnd = Settings::getBool("dnd", false) ? 1 : 0;
    return s_dnd == 1;
}

void setDnd(bool on) {
    std::lock_guard<std::recursive_mutex> lock(s_mux);
    s_dnd = on ? 1 : 0;
    Settings::setBool("dnd", on);
}

}  // namespace Notifications
