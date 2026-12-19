// Mesmo contrato HOGP da API 57/62 no perfil dual-mode. O esp_hidh
// descobre o mapa e assina as notificacoes. O decoder continua no JS.
#include "sdkconfig.h"
#include "BleHid.h"
#include "BtAudio.h"
#include "HidDesc.h"
#include "esp_gap_ble_api.h"
#include "esp_hidh.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "nvs.h"
#include <algorithm>
#include <mutex>
#include <cstring>

namespace {
using Lock = std::lock_guard<std::mutex>;
using Peer = BleHid::Peer;
std::mutex mu;
EventGroupHandle_t events;
constexpr EventBits_t Params = 1, Scanned = 2, Opened = 4, Closed = 8;
bool scanning, opening, abandoned;
esp_hidh_dev_t* device;
Peer peers[BleHid::MAX_PEERS], pending;
int count;
esp_bd_addr_t target;
BleHid::Info status{};
uint8_t map[BleHid::MAX_MAP];
size_t mapLen;
struct Report { uint8_t id, len, bytes[BleHid::MAX_REPORT]; };
Report queue[BleHid::RX_DEPTH];
int head;

void error(const char* msg) {
    status.phase = "error";
    strlcpy(status.err, msg, sizeof(status.err));
}

bool waitFor(EventBits_t bit, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) {
        if (xEventGroupWaitBits(events, bit, pdTRUE, pdFALSE, pdMS_TO_TICKS(100)) & bit) return true;
        if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
    }
    return false;
}

// Nome e tipo sao metadados. O bond em si pertence ao Bluedroid.
void metadata(Peer& peer, bool save, bool erase = false) {
    nvs_handle_t h;
    if (nvs_open("hid_bd", save ? NVS_READWRITE : NVS_READONLY, &h) != ESP_OK) return;
    char key[13]{};
    int j = 0;
    for (char c : peer.id) if (c && c != ':' && j < 12) key[j++] = c;
    if (save) {
        if (!erase) nvs_set_blob(h, key, &peer, sizeof(peer));
        else nvs_erase_key(h, key);
        nvs_commit(h);
    } else {
        Peer old{};
        size_t len = sizeof(old);
        if (nvs_get_blob(h, key, &old, &len) == ESP_OK && len == sizeof(old)) {
            peer.kind = old.kind;
            memcpy(peer.name, old.name, sizeof(peer.name));
            peer.name[BleHid::MAX_NAME] = 0;
        }
    }
    nvs_close(h);
}

void gap(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* p) {
    Lock guard(mu);
    if (event == ESP_GAP_BLE_SEC_REQ_EVT) {
        auto a = p->ble_security.ble_req.bd_addr;
        esp_ble_gap_security_rsp(a, (opening || device) && !memcmp(target, a, 6));
    } else if (event == ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT) {
        if (p->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS) xEventGroupSetBits(events, Params);
    } else if (event == ESP_GAP_BLE_SCAN_RESULT_EVT && scanning) {
        auto& r = p->scan_rst;
        if (r.search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
            xEventGroupSetBits(events, Scanned);
            return;
        }
        if (r.search_evt != ESP_GAP_SEARCH_INQ_RES_EVT) return;
        Peer peer{};
        BtAudio::formatAddress(peer.id, r.bda);
        peer.addrType = r.ble_addr_type;
        peer.rssi = r.rssi;
        bool hid = false;
        size_t n = std::min(sizeof(r.ble_adv), size_t(r.adv_data_len + r.scan_rsp_len));
        for (size_t i = 0; i < n;) {
            size_t len = r.ble_adv[i++];
            if (!len || len > n-i) break;
            uint8_t type = r.ble_adv[i];
            const auto data = r.ble_adv + i + 1;
            if (type == 8 || type == 9) memcpy(peer.name, data, std::min(len-1, BleHid::MAX_NAME));
            if (type == 0x19 && len >= 3) peer.appearance = data[0] | (data[1] << 8);
            if (type == 2 || type == 3)
                for (size_t j = 0; j+2 < len; j += 2)
                    if (data[j] == 0x12 && data[j+1] == 0x18) hid = true;
            i += len;
        }
        for (int i = 0; i < count; ++i) {
            if (strcmp(peer.id, peers[i].id)) continue;
            if (peer.name[0]) memcpy(peers[i].name, peer.name, sizeof(peer.name));
            return;
        }
        if ((hid || (peer.appearance & 0xfff0) == 0x03c0) && count < int(BleHid::MAX_PEERS)) {
            peer.kind = HidDesc::fromAppearance(peer.appearance);
            peers[count++] = peer;
        }
    }
}

void hidEvent(void*, esp_event_base_t, int32_t event, void* arg) {
    auto& e = *static_cast<esp_hidh_event_data_t*>(arg);
    Lock guard(mu);
    if (event == ESP_HIDH_OPEN_EVENT) {
        auto dev = e.open.dev;
        size_t n = 0;
        esp_hid_raw_report_map_t* maps = nullptr;
        if (!opening || abandoned || !dev || esp_hidh_dev_report_maps_get(dev, &n, &maps) != ESP_OK ||
            !n || !maps || !maps[0].data || !maps[0].len || maps[0].len > sizeof(map)) {
            if (dev) esp_hidh_dev_close(dev);
            error("Mapa HID indisponivel");
        } else {
            device = dev;
            mapLen = maps[0].len;
            memcpy(map, maps[0].data, mapLen);
            status = {};
            status.phase = "ready";
            status.battery = -1;
            status.rssi = pending.rssi;
            pending.kind = HidDesc::classify(map, mapLen);
            const char* name = esp_hidh_dev_name_get(dev);
            if (name && *name) strlcpy(pending.name, name, sizeof(pending.name));
            strlcpy(status.addr, pending.id, sizeof(status.addr));
            strlcpy(status.name, pending.name, sizeof(status.name));
            status.kind = pending.kind;
            esp_hid_report_item_t* items = nullptr;
            if (esp_hidh_dev_reports_get(dev, &n, &items) == ESP_OK) {
                for (size_t i = 0; i < n && status.nReports < BleHid::MAX_REPORTS; ++i) {
                    auto& it = items[i];
                    if (it.map_index || it.protocol_mode != ESP_HID_PROTOCOL_MODE_REPORT) continue;
                    status.reports[status.nReports++] = {it.report_id, it.report_type, 0, it.value_len};
                }
                free(items);
            }
            metadata(pending, true);
        }
        opening = false;
        xEventGroupSetBits(events, Opened);
    } else if (event == ESP_HIDH_CLOSE_EVENT && device == e.close.dev) {
        device = nullptr;
        mapLen = 0;
        status = {};
        status.phase = "idle";
        status.battery = -1;
        xEventGroupSetBits(events, Closed);
    } else if (event == ESP_HIDH_BATTERY_EVENT && device == e.battery.dev) {
        status.battery = e.battery.level;
    } else if (event == ESP_HIDH_INPUT_EVENT && device && device == e.input.dev && !e.input.map_index) {
        const auto& in = e.input;
        const unsigned prefix = in.report_id ? 1 : 0;
        if (!in.data || in.length + prefix > BleHid::MAX_REPORT) { ++status.dropped; return; }
        if (status.queued == BleHid::RX_DEPTH) {
            head = (head+1) % BleHid::RX_DEPTH;
            --status.queued;
            ++status.dropped;
        }
        auto& r = queue[(head + status.queued++) % BleHid::RX_DEPTH];
        r.id = in.report_id;
        r.len = in.length + prefix;
        r.bytes[0] = r.id;
        memcpy(r.bytes + prefix, in.data, in.length);
    }
}

// esp_hidh_dev_open espera eventos GATT sem prazo no IDF. Nunca prender a
// task do OS. So um worker por vez, mesmo apos expirar a espera do app.
void openTask(void*) {
    auto dev = esp_hidh_dev_open(target, ESP_HID_TRANSPORT_BLE, pending.addrType);
    if (!dev) {
        Lock guard(mu);
        opening = false;
        error("Falha na conexao HID");
        xEventGroupSetBits(events, Opened);
    }
    vTaskDeleteWithCaps(nullptr);
}
} // namespace

static bool startHid() {
    if (!events) events = xEventGroupCreate();
    uint8_t auth = ESP_LE_AUTH_BOND, io = ESP_IO_CAP_NONE;
    esp_hidh_config_t config{};
    config.callback = hidEvent;
    config.event_stack_size = 4096;
    return events && esp_ble_gap_register_callback(gap) == ESP_OK &&
        esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, 1) == ESP_OK &&
        esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io, 1) == ESP_OK &&
        esp_ble_gattc_register_callback(esp_hidh_gattc_event_handler) == ESP_OK &&
        esp_hidh_init(&config) == ESP_OK;
}

static BtAudio::Init hid(startHid);
bool BleHid::ensure() { return BtAudio::ensureHost() && hid.run(); }

bool BleHid::scan(uint32_t ms) {
    if (!ensure() || busy() || connected()) return false;
    esp_ble_scan_params_t params{};
    params.scan_type = BLE_SCAN_TYPE_ACTIVE;
    params.scan_interval = 0x50;
    params.scan_window = 0x40;
    ms = std::clamp<uint32_t>(ms, 1000u, 10000u);
    xEventGroupClearBits(events, Params | Scanned);
    {
        Lock guard(mu);
        scanning = true;
        count = 0;
        status.phase = "scanning";
    }
    bool ok = esp_ble_gap_set_scan_params(&params) == ESP_OK && waitFor(Params, 1500) &&
              esp_ble_gap_start_scanning((ms + 999)/1000) == ESP_OK && waitFor(Scanned, ms + 2000);
    if (!ok) esp_ble_gap_stop_scanning();
    Lock guard(mu);
    scanning = false;
    if (ok) status.phase = "idle";
    else error("Falha na busca BLE");
    return ok;
}

int BleHid::scanResults(Peer* out, int max) {
    Lock guard(mu);
    int n = std::min(count, max);
    std::copy_n(peers, n, out);
    std::sort(out, out+n, [](const Peer& a, const Peer& b) { return a.rssi > b.rssi; });
    return n;
}

bool BleHid::connect(const char* id, uint32_t ms) {
    esp_bd_addr_t addr;
    if (!BtAudio::parseAddress(id, addr) || !ensure() || busy()) return false;
    if (connected()) {
        Info infoNow;
        info(&infoNow);
        if (!strcmp(infoNow.addr, id)) return true;
        if (!disconnect()) return false;
    }
    Peer list[MAX_PEERS];
    int n = scanResults(list, MAX_PEERS);
    int i = 0;
    while (i < n && strcmp(list[i].id, id)) ++i;
    if (i == n) {
        n = paired(list, MAX_PEERS);
        for (i = 0; i < n && strcmp(list[i].id, id); ++i) {}
        if (i == n) { Lock guard(mu); error("Procure o dispositivo novamente"); return false; }
    }
    {
        Lock guard(mu);
        pending = list[i];
        memcpy(target, addr, 6);
        status = {};
        status.phase = "connecting";
        opening = true;
        abandoned = false;
        xEventGroupClearBits(events, Opened | Closed);
        if (xTaskCreateWithCaps(openTask, "hidopen", 6144, nullptr, 4, nullptr, MALLOC_CAP_SPIRAM) != pdPASS) {
            opening = false;
            error("Sem memoria para HID");
            return false;
        }
    }
    if (!waitFor(Opened, ms ? std::min<uint32_t>(ms, 20000u) : 10000)) {
        Lock guard(mu);
        if (opening) { abandoned = true; error("Tempo esgotado"); }
    }
    return connected();
}

bool BleHid::disconnect() {
    {
        Lock guard(mu);
        if (!device) return !opening;
        xEventGroupClearBits(events, Closed);
        if (esp_hidh_dev_close(device) != ESP_OK) return false;
    }
    return waitFor(Closed, 2000);
}

int BleHid::paired(Peer* out, int max) {
    // O driver residente consulta os pares desde o boot, inclusive durante
    // o DHCP. Sem HID salvo, abrir o menu tambem dispensa ligar a pilha.
    // Depois da primeira busca o host fica ativo e fornece a lista real.
    if (!hid.ready()) {
        static const bool saved = [] {
            nvs_iterator_t it = nullptr;
            auto result = nvs_entry_find("nvs", "hid_bd", NVS_TYPE_BLOB, &it);
            nvs_release_iterator(it);
            return result != ESP_ERR_NVS_NOT_FOUND;
        }();
        if (!saved) return 0;
    }
    if (!ensure()) return 0;
    esp_ble_bond_dev_t bonds[MAX_PEERS];
    int n = std::min(max, int(MAX_PEERS));
    if (esp_ble_get_bond_device_list(&n, bonds) != ESP_OK) return 0;
    for (int i = 0; i < n; ++i) {
        out[i] = {};
        BtAudio::formatAddress(out[i].id, bonds[i].bd_addr);
        out[i].addrType = bonds[i].bd_addr_type;
        metadata(out[i], false);
    }
    return n;
}

bool BleHid::forget(const char* id) {
    Peer list[MAX_PEERS];
    int n = paired(list, MAX_PEERS);
    bool ok = !id;
    for (int i = 0; i < n; ++i) {
        if (id && strcmp(id, list[i].id)) continue;
        Info now;
        info(&now);
        if (!strcmp(now.addr, list[i].id) && !disconnect()) return false;
        esp_bd_addr_t addr;
        if (!BtAudio::parseAddress(list[i].id, addr) || esp_ble_remove_bond_device(addr) != ESP_OK) return false;
        metadata(list[i], true, true);
        ok = true;
    }
    return ok;
}

bool BleHid::poll(uint8_t* id, void* buf, size_t cap, size_t* len) {
    Lock guard(mu);
    if (!status.queued) return false;
    const auto& r = queue[head];
    head = (head+1) % RX_DEPTH;
    --status.queued;
    *id = r.id;
    *len = std::min(cap, size_t(r.len));
    memcpy(buf, r.bytes, *len);
    return true;
}

bool BleHid::write(const void* data, size_t len) {
    Lock guard(mu);
    if (!device || !len || len > MAX_REPORT) return false;
    auto bytes = (uint8_t*)data;
    for (int i = 0; i < status.nReports; ++i) {
        auto& r = status.reports[i];
        if (r.type != 2 || (r.id && r.id != bytes[0])) continue;
        size_t skip = r.id ? 1 : 0;
        return esp_hidh_dev_output_set(device, 0, r.id, bytes+skip, len-skip) == ESP_OK;
    }
    return false;
}

void BleHid::info(Info* out) {
    Lock guard(mu);
    *out = status;
    if (!out->phase) out->phase = hid.ready() ? "idle" : "off";
}
bool BleHid::started() { return hid.ready(); }
bool BleHid::connected() { Lock guard(mu); return device != nullptr; }
bool BleHid::busy() { Lock guard(mu); return opening || scanning; }
uint8_t BleHid::kind() { Lock guard(mu); return status.kind; }
size_t BleHid::reportMap(uint8_t* out, size_t cap) {
    Lock guard(mu);
    size_t n = std::min(cap, mapLen);
    memcpy(out, map, n);
    return n;
}
void BleHid::appReset() { Lock guard(mu); status.queued = 0; count = 0; }
void BleHid::onHostReset() {}
void BleHid::tick() {}
