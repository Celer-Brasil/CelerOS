#ifndef CELER_HARDWARE_POWERPOLICY_H
#define CELER_HARDWARE_POWERPOLICY_H

#include <cstdint>

// idleDfsMHz: o IDF reduz o clock entre tarefas, sem suspender o RGB.
// Politica de energia (API 15, watch): DFS + light sleep automatico do
// ESP-IDF (CONFIG_PM_ENABLE + tickless idle) guiados pelo estado da tela.
//
//   tela plena/dim -> locks CPU_FREQ_MAX + NO_LIGHT_SLEEP (UI fluida);
//   AOD/off        -> sem lock: CPU cai a 40 MHz e dorme entre ticks;
//   USB presente   -> lock NO_LIGHT_SLEEP (TinyUSB/celerctl morrem em light
//                     sleep; no cabo a bateria nao importa).
//
// WiFi ocioso com a tela apagada desliga depois de "wifi_sleep_min" (NVS;
// padrao BoardProfile::wifiSleepMin, 0 = nunca) e volta ao acender.
// Sem CONFIG_PM_ENABLE (demais placas) tudo vira no-op.
//
// No watch, a decisao de dormencia independe do svchost (API 42).
// O pump (CelerServices, appsvc inclusive)
// roda a cada volta do loop e a espera acompanha o proximo timer do servico —
// o tickless idle acorda a cada delay, entao timer JS de 1 s toca normalmente
// com a tela apagada/AOD. Quem o WiFi idle-off atinge e servico JS de REDE
// (o radio cai apos wifi_sleep_min com a tela apagada): wifi_sleep_min=0
// desativa a politica e o servico de rede nao e afetado.

namespace PowerPolicy {

void init();  // depois do ScreenPower::init
void tick();  // celerLoop + present() (barato: decide 1x/s)
void reloadSettings();  // rele wifi_sleep_min (System.setting)

/// Limite de espera no launcher sem vidro. Com botao, duas amostras por
/// janela de debounce (20 ms). A malha ativa preserva o giro de 5 ms.
constexpr int headlessDelayMs(bool button, bool mesh) {
    return mesh ? 5 : (button ? 10 : 20);
}

/// Sem interacao por 2 s, amostrar o toque a 100 Hz em vez de 200 Hz.
/// A malha ativa preserva o ritmo rapido mesmo sem toque.
constexpr int litDelayMs(uint32_t idleMs, bool mesh) {
    return mesh || idleMs < 2000 ? 5 : 10;
}

// Intervalo do launcher. O proximo timer pode encurtar a espera.
int loopDelayMs();

// Janela de manutencao de rede (API 53): segura o radio ligado por ms mesmo
// com a tela apagada, vencendo o idle-off acima. Quem usa: o service.js da
// App Store, que aplica o lote de updates as 02:00 no watch (o radio cai
// 10 min depois da tela apagar). Quando a janela expira o contador do idle
// recomeca do zero (o radio nao cai no segundo seguinte). Placa sem a
// politica (wifi_sleep_min=0) nao precisa: nada muda.
void holdRadio(uint32_t ms);

// Audio em curso (playWav, PcmFeed, tom, musica, gravacao) segura o
// NO_LIGHT_SLEEP: o driver do I2S so pede ESP_PM_APB_FREQ_MAX, que NAO
// barra light sleep — no watch com a tela apagada o clock do canal para
// entre descritores e o som engasga/picota. Chamadas PARELADAS
// (true = entra, false = sai), de qualquer task. No-op sem CONFIG_PM_ENABLE.
// Nao usar para leituras curtas de micLevel (32 ms): o custo e o mesmo da
// reproducao e a leitura tem timeout proprio.
void audioBusy(bool on);

}  // namespace PowerPolicy

#endif  // CELER_HARDWARE_POWERPOLICY_H
