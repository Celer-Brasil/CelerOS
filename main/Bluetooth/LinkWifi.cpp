#include "LinkWifi.h"
#if CONFIG_ESP_TLS_PSK_VERIFICATION
#include "esp_tls.h"
#include "esp_timer.h"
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
constexpr int suites[] = {0xA8, 0}; // TLS_PSK_WITH_AES_128_GCM_SHA256
int64_t now() { return esp_timer_get_time()/1000; }

// O anuncio so localiza o servidor. So o handshake TLS autentica o par.
bool discover(const uint8_t mac[6], char ip[16], int64_t until) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return false;
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(7381);
    dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    timeval tv{0, 250000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    uint8_t q[11] = {'C','L','K','1','?'}, answer[12];
    memcpy(q+5, mac, 6);
    bool found = false;
    for (int i=0; i<4 && now()<until; ++i) {
        if (sendto(fd,q,sizeof(q),0,(sockaddr*)&dst,sizeof(dst))<0) break;
        sockaddr_in src{};
        socklen_t n = sizeof(src);
        if (recvfrom(fd,answer,sizeof(answer),0,(sockaddr*)&src,&n)==sizeof(q) &&
            src.sin_port==dst.sin_port && !memcmp(answer,"CLK1!",5) && !memcmp(answer+5,mac,6)) {
            found = inet_ntop(AF_INET,&src.sin_addr,ip,16)!=nullptr;
            break;
        }
    }
    ::close(fd);
    return found;
}
}

bool active() { return s_tls!=nullptr; }
void close() {
    if (s_tls) esp_tls_conn_destroy(s_tls);
    s_tls=nullptr;
    s_peer[0]=0;
    s_used=0;
    mbedtls_platform_zeroize(s_rx,sizeof(s_rx));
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
        rc=esp_tls_conn_new_async(ip,strlen(ip),7382,&cfg,s_tls);
        if (!rc) vTaskDelay(1);
    }
    mbedtls_platform_zeroize(key,sizeof(key));
    if (rc!=1 || esp_tls_get_conn_sockfd(s_tls,&fd)!=ESP_OK ||
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&yes,sizeof(yes))<0) {
        close();
        return false;
    }
    memcpy(s_peer,id,sizeof(s_peer));
    ESP_LOGI("celer.link","Wi-Fi autenticado");
    return true;
}

bool send(const void* data,size_t size) {
    if (!active() || !size || size>CelerLink::MAX_SEALED) return false;
    uint8_t frame[1+CelerLink::MAX_SEALED];
    frame[0]=(uint8_t)size;
    memcpy(frame+1,data,size);
    // Sem fila de retransmissao do app. Falha ou escrita parcial encerra a sessao.
    bool ok=esp_tls_conn_write(s_tls,frame,size+1)==(ssize_t)(size+1);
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
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap)==ESP_OK) st.rssi=ap.rssi;
}
}
#endif
