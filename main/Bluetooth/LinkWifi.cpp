#include "LinkWifi.h"
#if CONFIG_ESP_TLS_PSK_VERIFICATION
#include "LinkState.h"
#include "LinkWrite.h"
#include "../WebManager/WebManager.h"
#include "esp_tls.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mbedtls/platform_util.h"
#include <cstring>

namespace linkwifi {
namespace {
esp_tls_t* s_tls;
char s_peer[18];
uint8_t s_rx[CelerLink::MAX_SEALED+1];
size_t s_used;
uint32_t s_session;
linkstate::Signal s_rssi{};
uint8_t s_lastMac[6];
char s_lastIp[16];
bool s_hasLast;
constexpr int suites[] = {0xA8, 0}; // TLS_PSK_WITH_AES_128_GCM_SHA256
int64_t now() { return esp_timer_get_time()/1000; }

bool probeAddr(int fd, in_addr_t addr, const uint8_t q[11], const uint8_t mac[6],
               char ip[16], int waitMs) {
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(7381);
    dst.sin_addr.s_addr = addr;
    timeval tv{waitMs / 1000, (waitMs % 1000) * 1000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (sendto(fd, q, 11, 0, (sockaddr*)&dst, sizeof(dst)) < 0) return false;
    uint8_t answer[12];
    sockaddr_in src{};
    socklen_t n = sizeof(src);
    if (recvfrom(fd, answer, sizeof(answer), 0, (sockaddr*)&src, &n) == 11 &&
        src.sin_port == dst.sin_port && !memcmp(answer, "CLK1!", 5) && !memcmp(answer + 5, mac, 6)) {
        return inet_ntop(AF_INET, &src.sin_addr, ip, 16) != nullptr;
    }
    return false;
}

// O anuncio so localiza o servidor. So o handshake TLS autentica o par.
bool discover(const uint8_t mac[6], char ip[16], int64_t until) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return false;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    uint8_t q[11] = {'C','L','K','1','?'};
    memcpy(q+5, mac, 6);
    bool found = false;
    // Reconexao rapida: tenta unicast direto no ultimo IP do mesmo peer
    // (evita atraso/perda de UDP broadcast em alguns roteadores).
    if (s_hasLast && !memcmp(s_lastMac, mac, 6) && now() < until) {
        in_addr cached{};
        if (inet_pton(AF_INET, s_lastIp, &cached) == 1) {
            esp_task_wdt_reset();
            found = probeAddr(fd, cached.s_addr, q, mac, ip, 120);
        }
    }
    for (int i=0; !found && i<4 && now()<until; ++i) {
        esp_task_wdt_reset();
        found = probeAddr(fd, htonl(INADDR_BROADCAST), q, mac, ip, 250);
    }
    ::close(fd);
    if (found) {
        memcpy(s_lastMac, mac, 6);
        memcpy(s_lastIp, ip, sizeof(s_lastIp));
        s_hasLast = true;
    }
    return found;
}
}

bool active() { return s_tls!=nullptr; }
void close() {
    const bool wasActive = s_tls != nullptr;
    if (s_tls) esp_tls_conn_destroy(s_tls);
    s_tls=nullptr;
    s_peer[0]=0;
    s_used=0;
    s_rssi={};
    mbedtls_platform_zeroize(s_rx,sizeof(s_rx));
    if (wasActive) WebManager::syncLowLatency();
}

bool open(const char* id, uint32_t ms) {
    if (active() || CelerLink::linkActive() || CelerLink::listening()) return false;
    int64_t until=now()+ms;
    uint8_t mac[6], key[32];
    if (!CelerLink::wifiKey(id,mac,key)) return false;
    char ip[16];
    bool found=discover(mac,ip,until-450);
    if (found) s_tls=esp_tls_init();
    if (!s_tls) {
        mbedtls_platform_zeroize(key,sizeof(key));
        return false;
    }
    psk_hint_key_t psk{key,sizeof(key),"celer-link-v1"};
    esp_tls_cfg_t cfg{};
    cfg.psk_hint_key=&psk;
    cfg.tls_version=ESP_TLS_VER_TLS_1_2;
    cfg.ciphersuites_list=suites;
    cfg.non_block=true;
    cfg.timeout_ms=400;
    int rc=0, fd=-1, yes=1;
    while (!rc && now()<until) {
        esp_task_wdt_reset();
        rc=esp_tls_conn_new_async(ip,strlen(ip),7382,&cfg,s_tls);
        if (!rc) vTaskDelay(1);
    }
    mbedtls_platform_zeroize(key,sizeof(key));
    if (rc!=1 || esp_tls_get_conn_sockfd(s_tls,&fd)!=ESP_OK ||
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&yes,sizeof(yes))<0) {
        close();
        return false;
    }
    // Keepalive curto (best-effort): detecta perda silenciosa de energia do robo.
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof(yes));
#ifdef TCP_KEEPIDLE
    int idle = 2, intvl = 1, cnt = 2;
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
#endif
    memcpy(s_peer,id,sizeof(s_peer));
    ++s_session;
    s_rssi={};
    WebManager::syncLowLatency();
    ESP_LOGI("celer.link","Wi-Fi autenticado");
    return true;
}

bool send(const void* data,size_t size) {
    if (!active() || !size || size>CelerLink::MAX_SEALED) return false;
    uint8_t frame[1+CelerLink::MAX_SEALED];
    frame[0]=(uint8_t)size;
    memcpy(frame+1,data,size);
    // Nao reenvia o prefixo ja aceito. Ao esgotar o prazo, fecha para
    // nunca misturar um quadro incompleto com a proxima mensagem.
    bool ok = writeFrame(frame, size + 1, [](const uint8_t* p, size_t left) {
        const int n = esp_tls_conn_write(s_tls, p, left);
        if (n == ESP_TLS_ERR_SSL_WANT_READ || n == ESP_TLS_ERR_SSL_WANT_WRITE) return kWait;
        return n > 0 ? n : 0;
    }, [] { return (uint32_t)now(); }, [] { vTaskDelay(1); });
    mbedtls_platform_zeroize(frame,sizeof(frame));
    if (!ok) close();
    return ok;
}

bool poll(void* data,size_t cap,size_t* len) {
    while (active()) {
        size_t want=s_used ? 1+s_rx[0] : 1;
        int n=esp_tls_conn_read(s_tls,s_rx+s_used,want-s_used);
        if (n==ESP_TLS_ERR_SSL_WANT_READ || n==ESP_TLS_ERR_SSL_WANT_WRITE) return false;
        if (n<=0 || !s_rx[0] || s_rx[0]>cap || s_rx[0]>CelerLink::MAX_SEALED) {
            close();
            return false;
        }
        s_used+=n;
        if (s_used==size_t(1+s_rx[0])) {
            *len=s_rx[0];
            memcpy(data,s_rx+1,*len);
            mbedtls_platform_zeroize(s_rx,s_used);
            s_used=0;
            return true;
        }
    }
    return false;
}

void info(CelerLink::Info& st) {
    st={};
    st.central=st.verified=st.connected=active();
    memcpy(st.peer,s_peer,sizeof(s_peer));
    // Limita o IPC sincrono com a task Wi-Fi a 1 leitura por 250 ms (igual ao BLE):
    // apps de controle chamam status() a ~100 Hz no laco principal.
    if (st.connected) {
        if (s_rssi.request(s_session, (uint32_t)now())) {
            wifi_ap_record_t ap{};
            s_rssi.value = (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
        }
        st.rssi = s_rssi.value;
    }
}
}
#endif
