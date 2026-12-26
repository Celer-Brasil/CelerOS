#include "PowerPolicy.h"
#include "AudioPlayer.h"
#include "BoardIO.h"
#include "../Boards/Board.h"
#include "../Display/Backlight.h"
#include "../Display/ScreenPower.h"
#include "../Utils/CelerSettings.h"
#include "../WebManager/WebManager.h"
#include "../USBDevice/DebugBridge.h"
#include "esp_log.h"
#include "sdkconfig.h"
#if CONFIG_CELEROS_JS_ENCODER
#include "Encoder.h"
#endif
#if CONFIG_CELEROS_BLUETOOTH
#include "../Bluetooth/LinkWifi.h"
#include "../Bluetooth/CelerNet.h"
#endif
#include <Arduino.h>
#include <atomic>
#include <stdlib.h>
#include <string>
#if CONFIG_PM_ENABLE
#include "esp_pm.h"
#endif

namespace {

bool s_on = false;
uint32_t s_checkAt = 0;
uint32_t s_offSince = 0;      // tela apagada desde (0 = acesa)
bool s_wifiAutoOff = false;   // nos desligamos (religa ao acender)
int s_wifiSleepMin = 0;
uint32_t s_holdUntil = 0;     // janela de manutencao de rede (holdRadio, API 53)
#if CONFIG_PM_ENABLE
esp_pm_lock_handle_t s_cpuLock = nullptr;   // CPU_FREQ_MAX com a tela acesa
esp_pm_lock_handle_t s_litLock = nullptr;   // NO_LIGHT_SLEEP com a tela acesa (UI sem latencia de wake)
esp_pm_lock_handle_t s_usbLock = nullptr;   // NO_LIGHT_SLEEP com USB presente
esp_pm_lock_handle_t s_audioLock = nullptr; // NO_LIGHT_SLEEP com audio/mic ativo
bool s_cpuHeld = false;
bool s_litHeld = false;
bool s_usbHeld = false;
// Donos do s_audioLock: playWav/PcmFeed/tom/musica (guarda do I2S) e a
// gravacao de mic. Contador porque os dois podem coexistir (mic + alto-
// falante em pinos separados) — com um booleano o fim de um soltava o lock
// do outro. Pareamento garantido por quem chama (ver PowerPolicy.h).
std::atomic<int> s_audioUsers{0};

void hold(esp_pm_lock_handle_t l, bool& held, bool want) {
    if (l == nullptr || held == want) return;
    held = want;
    if (want) {
        esp_pm_lock_acquire(l);
    } else {
        esp_pm_lock_release(l);
    }
}
#endif

}  // namespace

namespace PowerPolicy {

void init() {
    const BoardProfile& bp = Board::profile();
    if (!bp.autoLightSleep && !bp.idleDfsMHz) return;
#if CONFIG_PM_ENABLE
    esp_pm_config_t cfg = {};
    cfg.max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    cfg.min_freq_mhz = bp.idleDfsMHz ? bp.idleDfsMHz : 40;
    cfg.light_sleep_enable = bp.autoLightSleep;
    if (esp_pm_configure(&cfg) != ESP_OK) {
        ESP_LOGW("celer.power", "esp_pm_configure falhou: sem DFS");
        return;
    }
    if (!bp.autoLightSleep) {
        // O RTOS pede CPU_MAX durante a execucao das tasks. Deixar o
        // IDF reduzir o clock nos intervalos, mesmo com a tela acesa.
        s_on = true;
        reloadSettings();
        ESP_LOGI("celer.power", "DFS ocioso %d..%d MHz, sem light sleep", cfg.min_freq_mhz, cfg.max_freq_mhz);
        return;
    }
    esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "celer.ui", &s_cpuLock);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "celer.lit", &s_litLock);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "celer.usb", &s_usbLock);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "celer.audio", &s_audioLock);
    // audio ja em curso durante o init (beep de boot): assume o lock agora
    if (s_audioLock != nullptr && s_audioUsers.load() > 0) esp_pm_lock_acquire(s_audioLock);
    hold(s_cpuLock, s_cpuHeld, true);  // boot com a tela acesa
    hold(s_litLock, s_litHeld, true);
    hold(s_usbLock, s_usbHeld, true);  // ate o 1o tick ler o VBUS
    s_on = true;
    ESP_LOGI("celer.power", "PM ativo: DFS 40..%d MHz + light sleep com a tela apagada",
             CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
#endif
    reloadSettings();
}

void reloadSettings() {
    std::string v = CelerSettings::get("wifi_sleep_min", "");
    s_wifiSleepMin = v.empty() ? Board::profile().wifiSleepMin : atoi(v.c_str());
}

void holdRadio(uint32_t ms) {
    // 0 = solta a janela (quem chama pode encurtar); senao vale deste agora.
    if (ms == 0) {
        s_holdUntil = 0;
        return;
    }
    const uint32_t until = millis() + ms;
    s_holdUntil = until == 0 ? 1 : until;  // 0 e o sentinela de "sem janela"
}

void audioBusy(bool on) {
#if CONFIG_PM_ENABLE
    // O contador vale mesmo antes do lock existir (som de boot): o init ve
    // s_audioUsers > 0 e assume o lock na criacao. Sem PM (autoLightSleep
    // off) o handle fica nulo e so o contador anda — pareado, volta a zero.
    if (on) {
        if (s_audioUsers.fetch_add(1) == 0 && s_audioLock != nullptr) {
            esp_pm_lock_acquire(s_audioLock);
        }
    } else {
        const int antes = s_audioUsers.fetch_sub(1);
        if (antes <= 0) {
            // false sem o true correspondente COM o contador em zero: nao
            // desce de zero. Com contador >= 1 o false so tem um dono legitimo
            // (todo chamador e pareado por construcao: acquireOutput/
            // releaseOutput, playWav, PcmFeed begin/end via _held, micRec via
            // pmHeld) — credito roubado por um false solto indicaria chamador
            // quebrado, e o tick() de 1 s religa o lock pela rede de seguranca.
            s_audioUsers.fetch_add(1);
            return;
        }
        if (antes == 1 && s_audioLock != nullptr) esp_pm_lock_release(s_audioLock);
    }
#else
    (void)on;
#endif
}

void tick() {
    if (!s_on) return;
    const uint32_t now = millis();
    if (now - s_checkAt < 1000) return;
    s_checkAt = now;
    const int st = ScreenPower::state();
    const bool lit = st >= 2;
#if CONFIG_PM_ENABLE
    if (Board::profile().autoLightSleep) {
        // Rede de seguranca do audio: os donos do som chamam audioBusy(true/false)
        // na hora (latencia zero), mas um caminho novo que esqueca a chamada
        // ainda e pego aqui em <=1 s. A gravacao tambem segura (mic rec).
        // Atuadores LEDC (servos/PWM de motor) e encoders PCNT tambem seguram
        // o NO_LIGHT_SLEEP para que apagar a tela nao congele 50 Hz nem odometria.
        const bool audio = AudioPlayer::active() || BoardIO::micRecActive();
        const bool hwActive = BoardIO::servosActive() || celerAnalogWriteActive()
#if CONFIG_CELEROS_JS_ENCODER
            || Encoder::active()
#endif
            ;
        hold(s_cpuLock, s_cpuHeld, lit);
        hold(s_litLock, s_litHeld, lit || audio || hwActive);
        const int chg = BoardIO::chargeState();
        hold(s_usbLock, s_usbHeld, chg > 0 && (chg & 2));
    }
#endif
    // WiFi ocioso com a tela apagada
    if (lit) {
        s_offSince = 0;
        s_holdUntil = 0;  // janela de manutencao morre com a tela acesa
        if (s_wifiAutoOff) {
            s_wifiAutoOff = false;
            if (WebManager::wifiEnabled()) WebManager::enableAsync();
            ESP_LOGI("celer.power", "tela acesa: WiFi religado");
        }
    } else if (st == 0) {
        if (s_offSince == 0) s_offSince = now;
        // Janela de manutencao de rede (API 53): com o radio segurado o
        // idle-off nao roda; quando ela expira o contador recomeca, entao o
        // radio ganha outro wifi_sleep_min inteiro (nao cai no tick seguinte).
        if (s_holdUntil != 0 && (int32_t)(now - s_holdUntil) >= 0) {
            s_holdUntil = 0;
            s_offSince = now;
        }
        const bool linkUp =
#if CONFIG_CELEROS_BLUETOOTH
            linkwifi::active();
#else
            false;
#endif
        if (s_holdUntil == 0 && s_wifiSleepMin > 0 && !s_wifiAutoOff && WebManager::isWifiConnected() &&
            !DebugBridge::sessionActive() &&  // celerctl por WiFi em uso: radio fica
            !linkUp &&                        // CelerLink Wi-Fi ativo (teleoperacao): radio fica
            now - s_offSince >= (uint32_t)s_wifiSleepMin * 60000UL) {
            s_wifiAutoOff = true;
            WebManager::disable();  // nao persiste: a flag nowifi segue intacta
            ESP_LOGI("celer.power", "tela apagada ha %d min: WiFi desligado", s_wifiSleepMin);
        }
    }
}

int loopDelayMs() {
    const BoardProfile& bp = Board::profile();
    bool mesh = false;
#if CONFIG_CELEROS_BLUETOOTH
    mesh = CelerNet::active();
#endif
#if !CONFIG_CELEROS_UI
    return headlessDelayMs(bp.buttonPin >= 0 || bp.buttonPin2 >= 0, mesh);
#else
    if (!s_on) {
        if (Backlight::isOff()) return 20;
    } else {
        const int state = ScreenPower::state();
        if (bp.lcdStandby && state < 3) return state == 2 ? 15 : 30;
        if (state < 2) return 50;
    }
    return litDelayMs(millis() - Backlight::lastActivity(), mesh);
#endif
}

}  // namespace PowerPolicy
