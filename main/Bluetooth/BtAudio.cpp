#include "BtAudio.h"
#include "../Utils/CelerSettings.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_a2dp_api.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include <algorithm>
#include <cstdio>
#include <mutex>

namespace BtAudio {
namespace {
using Lock = std::lock_guard<std::mutex>;
std::mutex mu;
State state;
bool profileReady, scanning, connecting, closing, ready;
Media media;
Reconnect boot;
Peer preferred{};
bool savePreferred, automatic;
uint32_t delivered, peak;
int64_t reportAt;
esp_a2d_conn_hdl_t handle = ESP_A2D_INVALID_CONN_HDL;
esp_bd_addr_t target;
int64_t deadline, retry;
uint32_t epoch = 1;

// O callback do SBC nunca espera pelo produtor. Fila de ~93 ms, sempre
// esvaziada ao fechar o enlace para nao vazar uma fala para outro fone.
constexpr size_t capacity = 4096 * 4;
uint8_t* ring;
size_t head, used;

void discardLocked() {
    head = used = 0;
    ++epoch;
}

void stopStream() {
    ready = false;
    media.paused();
    delivered = peak = 0;
    discardLocked();
}

int32_t pull(uint8_t* data, int32_t len) {
    if (!data || len <= 0) return 0;
    Lock guard(mu);
    const size_t n = std::min(used, size_t(len));
    if (n) media.started(esp_timer_get_time());
    const size_t first = std::min(n, capacity - head);
    memcpy(data, ring + head, first);
    memcpy(data + first, ring, n - first);
    delivered += n;
    for (size_t i = 0; i + 1 < n; i += 2) {
        int16_t sample;
        memcpy(&sample, data + i, 2);
        peak = std::max(peak, uint32_t(sample < 0 ? -sample : sample));
    }
    memset(data + n, 0, len - n);
    head = (head + n) % capacity;
    used -= n;
    return len;
}

Peer* findPeer(const char* addr) {
    for (int i = 0; i < state.count; ++i)
        if (!strcmp(state.peers[i].addr, addr)) return &state.peers[i];
    return nullptr;
}

void gap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* p) {
    Lock guard(mu);
    if (event == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
        p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
        scanning = false;
    } else if (event == ESP_BT_GAP_CFM_REQ_EVT) {
        esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, connecting && !automatic && !memcmp(target, p->cfm_req.bda, 6));
    } else if (event == ESP_BT_GAP_PIN_REQ_EVT) {
        esp_bt_pin_code_t pin = {'0','0','0','0'};
        const bool ok = connecting && !automatic && !p->pin_req.min_16_digit && !memcmp(target, p->pin_req.bda, 6);
        esp_bt_gap_pin_reply(p->pin_req.bda, ok, 4, pin);
    } else if (event == ESP_BT_GAP_READ_REMOTE_NAME_EVT && ready &&
               p->read_rmt_name.stat == ESP_BT_STATUS_SUCCESS && !memcmp(target, p->read_rmt_name.bda, 6)) {
        memcpy(state.active.name, p->read_rmt_name.rmt_name, sizeof(state.active.name)-1);
        preferred = state.active;
    } else if (event == ESP_BT_GAP_DISC_RES_EVT && scanning) {
        Peer peer{};
        formatAddress(peer.addr, p->disc_res.bda);
        uint32_t cod = 0;
        for (int i = 0; i < p->disc_res.num_prop; ++i) {
            const auto& prop = p->disc_res.prop[i];
            auto bytes = static_cast<uint8_t*>(prop.val);
            if (!bytes || prop.len <= 0) continue;
            if (prop.type == ESP_BT_GAP_DEV_PROP_COD && prop.len >= 4) memcpy(&cod, bytes, 4);
            if (prop.type == ESP_BT_GAP_DEV_PROP_BDNAME)
                memcpy(peer.name, bytes, std::min(sizeof(peer.name)-1, size_t(prop.len)));
            if (prop.type == ESP_BT_GAP_DEV_PROP_EIR) {
                uint8_t len = 0;
                auto name = esp_bt_gap_resolve_eir_data(bytes, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &len);
                if (!name) name = esp_bt_gap_resolve_eir_data(bytes, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
                if (name) memcpy(peer.name, name, std::min(sizeof(peer.name)-1, size_t(len)));
            }
        }
        Peer* old = findPeer(peer.addr);
        if (old) {
            if (peer.name[0]) *old = peer;
        } else if (state.count < 16 && (esp_bt_gap_get_cod_major_dev(cod) == ESP_BT_COD_MAJOR_DEV_AV ||
                   (esp_bt_gap_get_cod_srvc(cod) & ESP_BT_COD_SRVC_RENDERING))) {
            state.peers[state.count++] = peer;
        }
    }
}

void a2dp(esp_a2d_cb_event_t event, esp_a2d_cb_param_t* p) {
    Lock guard(mu);
    if (event == ESP_A2D_PROF_STATE_EVT) {
        profileReady = p->a2d_prof_stat.init_state == ESP_A2D_INIT_SUCCESS;
    } else if (event == ESP_A2D_CONNECTION_STATE_EVT) {
        auto& c = p->conn_stat;
        if (memcmp(target, c.remote_bda, 6)) {
            if (c.state == ESP_A2D_CONNECTION_STATE_CONNECTED)
                esp_a2d_source_disconnect_by_handle(c.conn_hdl);
            return;
        }
        if (c.state == ESP_A2D_CONNECTION_STATE_CONNECTED) {
            if (!connecting) { esp_a2d_source_disconnect_by_handle(c.conn_hdl); return; }
            handle = c.conn_hdl;
            retry = 0;
        } else if (c.state == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
            if (!closing) state.error = "Conexao encerrada";
            state.active = {};
            connecting = closing = false;
            handle = ESP_A2D_INVALID_CONN_HDL;
            stopStream();
        }
    } else if (event == ESP_A2D_MEDIA_CTRL_ACK_EVT && p->media_ctrl_stat.conn_hdl == handle && !closing) {
        const auto& ack = p->media_ctrl_stat;
        if (connecting && ack.cmd == ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY &&
            ack.status == ESP_A2D_MEDIA_CTRL_ACK_SUCCESS) {
            // O primeiro PCM pede START. Conectar nao ocupa o radio com silencio.
            ready = true;
            connecting = false;
            state.error = "";
            boot.cancel();
            savePreferred = strcmp(preferred.addr, state.active.addr) != 0;
            preferred = state.active;
            if (!preferred.name[0]) esp_bt_gap_read_remote_name(target);
            ESP_LOGI("celer.bt", "A2DP pronto (%s)", automatic ? "reconexao" : "manual");
        } else if (ack.cmd == ESP_A2D_MEDIA_CTRL_SUSPEND && media.phase == Media::Suspending) {
            if (ack.status == ESP_A2D_MEDIA_CTRL_ACK_SUCCESS) media.paused();
            else media.started(esp_timer_get_time());
        }
    } else if (event == ESP_A2D_AUDIO_STATE_EVT && p->audio_stat.conn_hdl == handle && !closing) {
        if (p->audio_stat.state == ESP_A2D_AUDIO_STATE_STARTED) {
            ESP_LOGI("celer.bt", "A2DP iniciou");
            media.started(esp_timer_get_time());
        } else {
            // SUSPEND nao desfaz o enlace, nem deve disparar uma reconexao.
            media.paused();
            head = used = 0;
        }
    }
}
} // namespace

void formatAddress(char* out, const uint8_t* a) {
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", a[0],a[1],a[2],a[3],a[4],a[5]);
}

bool parseAddress(const char* str, uint8_t* a) {
    if (!str || strlen(str) != 17) return false;
    for (int i = 0; i < 17; ++i) {
        if (i % 3 == 2) { if (str[i] != ':') return false; continue; }
        const char c = str[i];
        int v = c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
        if (v < 0 || v > 15 || (v < 10 && (c < '0' || c > '9'))) return false;
        if (i % 3 == 0) a[i/3] = v << 4;
        else a[i/3] |= v;
    }
    return true;
}

bool Init::run(bool wait) {
    Phase idle = Idle;
    if (phase_.compare_exchange_strong(idle, Starting)) {
        auto worker = [](void* arg) {
            auto init = static_cast<Init*>(arg);
            init->phase_ = init->start_() ? Ready : Failed;
            vTaskDeleteWithCaps(nullptr);
        };
        if (xTaskCreateWithCaps(worker, "btinit", 6144, this, 4, nullptr, MALLOC_CAP_SPIRAM) != pdPASS) {
            phase_ = Idle;
            return false;
        }
        if (wait) {
            for (int i = 0; i < 200 && phase_ == Starting; ++i) vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return ready();
}

static bool startHost() {
    ring = static_cast<uint8_t*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!ring) return false;
    // A macro C do IDF omite campos reservados (inicializados em zero).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
    esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
#pragma GCC diagnostic pop
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE &&
        esp_bt_controller_init(&cfg) != ESP_OK) return false;
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED &&
        esp_bt_controller_enable(ESP_BT_MODE_BTDM) != ESP_OK) return false;
    esp_bluedroid_config_t bd = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    ESP_LOGI("celer.bt", "controlador pronto, SRAM livre %u", unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED &&
        esp_bluedroid_init_with_cfg(&bd) != ESP_OK) return false;
    ESP_LOGI("celer.bt", "ativando Bluedroid");
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED &&
        esp_bluedroid_enable() != ESP_OK) return false;
    esp_bt_io_cap_t cap = ESP_BT_IO_CAP_NONE;
    ESP_LOGI("celer.bt", "iniciando A2DP");
    return esp_bt_gap_register_callback(gap) == ESP_OK &&
        esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &cap, sizeof(cap)) == ESP_OK &&
        esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE) == ESP_OK &&
        esp_a2d_register_callback(a2dp) == ESP_OK &&
        esp_a2d_source_register_data_callback(pull) == ESP_OK && esp_a2d_source_init() == ESP_OK;
}

static Init host(startHost);
static bool startIfPossible(bool wait) {
    if (host.ready()) return true;
    // A partida chegou a consumir 62 KiB com a pilha do worker na SRAM.
    // Com os 6 KiB do worker na PSRAM, exigir 64 KiB antes de ligar.
    // Uma falha aqui pode ser tentada de novo sem deixar o IDF pela metade.
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 64 * 1024) return false;
    return host.run(wait);
}

bool ensureHost() { return startIfPossible(true); }

static bool connectPeer(const Peer& peer, bool fromBoot) {
    if (!parseAddress(peer.addr, target) || esp_a2d_source_connect(target) != ESP_OK) return false;
    state.active = peer;
    state.error = "";
    automatic = fromBoot;
    connecting = true;
    deadline = esp_timer_get_time() + 20000000;
    return true;
}

void tick() {
    // So o pump le/grava NVS. Nunca acessar a flash no callback do radio.
    static const bool loaded = []() {
        auto addr = CelerSettings::get("bt_fone");
        esp_bd_addr_t a;
        if (parseAddress(addr.c_str(), a)) formatAddress(preferred.addr, a);
        else boot.cancel();
        return true;
    }();
    (void)loaded;
    const auto now = esp_timer_get_time();
    std::unique_lock<std::mutex> guard(mu);
    if (savePreferred) {
        Peer peer = preferred;
        savePreferred = false;
        guard.unlock();
        if (!CelerSettings::set("bt_fone", peer.addr)) ESP_LOGW("celer.bt", "falha ao salvar fone");
        return;
    }
    if (boot.due(now) && !scanning && !connecting && !closing && !ready) {
        if (!host.ready() || !profileReady) {
            boot.next = now + 250000;
            if (now > 30000000) boot.cancel();
            guard.unlock();
            startIfPossible(false);
            return;
        }
        esp_bd_addr_t bonds[16];
        int n = 16;
        boot.attempted(now);
        if (esp_bt_gap_get_bond_device_list(&n, bonds) != ESP_OK) return;
        for (int i = 0; i < n; ++i) {
            char addr[18];
            formatAddress(addr, bonds[i]);
            if (!strcmp(addr, preferred.addr)) {
                connectPeer(preferred, true);
                return;
            }
        }
        boot.cancel(); // nunca parear um dispositivo novo no boot
    }
    if (!host.ready()) return;
    if (delivered && now >= reportAt) {
        const auto bytes = delivered, level = peak;
        delivered = peak = 0;
        reportAt = now + 5000000;
        guard.unlock();
        ESP_LOGI("celer.bt", "A2DP PCM %u bytes, pico %u", unsigned(bytes), unsigned(level));
        return;
    }
    if ((connecting || scanning || closing) && now >= deadline) {
        if (scanning) esp_bt_gap_cancel_discovery();
        if (handle != ESP_A2D_INVALID_CONN_HDL) esp_a2d_source_disconnect_by_handle(handle);
        handle = ESP_A2D_INVALID_CONN_HDL;
        scanning = connecting = closing = false;
        state.active = {};
        state.error = "Tempo esgotado";
        stopStream();
    } else if (connecting && handle != ESP_A2D_INVALID_CONN_HDL && now >= retry) {
        retry = now + 800000;
        esp_a2d_media_ctrl_by_handle(handle, ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY);
    } else if (ready && media.requestPause(now, used)) {
        if (esp_a2d_media_ctrl_by_handle(handle, ESP_A2D_MEDIA_CTRL_SUSPEND) != ESP_OK)
            media.started(now);
    }
}

void discardOutput() {
    Lock guard(mu);
    // Cancela inclusive o write que aguarda START. O tick suspende o SBC
    // normalmente e a proxima reproducao abre outra sessao no mesmo enlace.
    discardLocked();
}

Route route(Peer* active) {
    Lock guard(mu);
    if (active) *active = state.active;
    return scanning ? Route::Scanning : closing ? Route::Disconnecting :
           connecting ? Route::Connecting : ready ? Route::Headphones : Route::Speaker;
}

bool command(const char* op, const char* addr, State& out) {
    const bool read = !strcmp(op, "state");
    if (!read && !ensureHost()) { out.error = "Falha ao iniciar Bluetooth"; return false; }
    Lock guard(mu);
    bool ok = read;
    if (!read) boot.cancel();
    const bool idle = !scanning && !connecting && !closing && !ready;
    if (!strcmp(op, "scan") && idle) {
        ok = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 5, 0) == ESP_OK;
        if (ok) {
            state = {};
            scanning = true;
            deadline = esp_timer_get_time() + 12000000;
        }
    } else if (!strcmp(op, "connect") && idle && profileReady && findPeer(addr)) {
        ok = connectPeer(*findPeer(addr), false);
    } else if (!strcmp(op, "disconnect") && handle != ESP_A2D_INVALID_CONN_HDL && !closing) {
        ok = esp_a2d_source_disconnect_by_handle(handle) == ESP_OK;
        if (ok) {
            preferred = {};
            savePreferred = true;
            stopStream();
            connecting = false;
            closing = true;
            deadline = esp_timer_get_time() + 5000000;
        }
    } else if (!strcmp(op, "paired") && idle) {
        esp_bd_addr_t bonds[16];
        int n = 16;
        ok = esp_bt_gap_get_bond_device_list(&n, bonds) == ESP_OK;
        if (ok) {
            state = {};
            for (int i = 0; i < n; ++i) {
                Peer& peer = state.peers[state.count++];
                formatAddress(peer.addr, bonds[i]);
                if (!strcmp(peer.addr, preferred.addr)) peer = preferred;
            }
        }
    } else if (!strcmp(op, "forget") && idle && findPeer(addr)) {
        esp_bd_addr_t a;
        ok = parseAddress(addr, a) && esp_bt_gap_remove_bond_device(a) == ESP_OK;
        if (ok) *findPeer(addr) = state.peers[--state.count];
        if (ok && !strcmp(addr, preferred.addr)) {
            preferred = {};
            savePreferred = true;
        }
    }
    out = state;
    out.phase = scanning ? "scanning" : closing ? "disconnecting" : connecting ? "connecting" :
                ready ? "ready" : state.error[0] ? "error" : "idle";
    if (!ok) out.error = "Operacao indisponivel";
    return ok;
}

bool Stream::open(uint32_t rate) {
    Lock guard(mu);
    session = ready ? epoch : 0;
    pcm = {rate, 44100};
    return session != 0;
}

bool Stream::write(const void* frames, size_t bytes, const volatile bool* quit) {
    uint8_t chunk[256];
    // Em jogos limitar a fila do codec a ~35 ms (PCM16 estereo 44,1 kHz).
    const size_t limit = live ? 6144 : capacity;
    size_t n = 0;
    auto flush = [&]() {
        int64_t until = 0;
        do {
            {
                Lock guard(mu);
                if (!ready || session != epoch || (quit && *quit)) return false;
                if (!until) until = esp_timer_get_time() + media.writeTimeout();
                // Pode rodar com a UI bloqueada em playWav. Aguardar o
                // callback fora do mutex, antes de entregar o primeiro bloco.
                if (media.requestStart(esp_timer_get_time())) {
                    esp_a2d_media_ctrl_by_handle(handle, ESP_A2D_MEDIA_CTRL_START);
                } else if (media.phase == Media::Playing && used + n <= limit) {
                    size_t at = (head + used) % capacity;
                    size_t first = std::min(n, capacity - at);
                    memcpy(ring + at, chunk, first);
                    memcpy(ring, chunk + first, n - first);
                    used += n;
                    n = 0;
                    return true;
                }
            }
            vTaskDelay(1);
        } while (esp_timer_get_time() < until);
        return false;
    };
    return pcm.convert(frames, bytes, [&](int16_t l, int16_t r) {
        memcpy(chunk + n, &l, 2);
        memcpy(chunk + n + 2, &r, 2);
        n += 4;
        return n < sizeof(chunk) || flush();
    }) && (!n || flush());
}
} // namespace BtAudio
