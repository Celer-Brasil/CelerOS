#ifndef CELER_DISPLAY_SCREENPOWER_H
#define CELER_DISPLAY_SCREENPOWER_H

// Estados de tela do watch (F3): pleno -> dim (8 s) -> AOD (15 s, so com o
// app Watchface aberto) -> apagado de verdade (timeout do Backlight em
// minutos + painel em SLPIN). Raise do IMU acende um "glance" (AOD por
// glance_sec e volta a dormir). Porte da maquina de estados do firmware
// Rust (main.rs), adaptado ao CelerOS:
//
//   - o Backlight continua dono do OFF logico (timeout + wake-consumido no
//     kui::readTouch — API 12); ScreenPower adiciona os estagios DIM e AOD
//     por cima (Backlight::dim/undim) e o sono REAL do painel (hooks
//     screenSleep/screenWake do BoardProfile — SLPIN/SLPOUT do AMOLED);
//   - atividade = hub do Backlight (toques reais/injetados + botoes);
//   - em AOD/off o quadro dos apps nao vai ao vidro (present() consulta
//     suppressAppFrame): o AOD e desenhado pelo proprio ScreenPower, 1x por
//     minuto, com deslocamento anti burn-in.
//
// LCD com lcdStandby usa pleno -> dim -> PWM zero, sem AOD ou deep sleep.
// Ativo apenas em placas com hook screenSleep no perfil.

#include <stdint.h>

namespace ScreenPower {

void init();               // celerSetup (le config; liga o timeout do Backlight)
// Rele screen_off_min/glance_sec/raise_wake/aod do NVS (System.setting).
void reloadSettings();
void tick(bool inApp);     // celerLoop -> false; present() dos apps -> true
bool suppressAppFrame();   // present() consulta: true em AOD/off
void keepAwake(bool on);   // apps de jogo seguram a tela acesa (F4: System)
void keepAwakeFor(uint32_t ms);  // variante com prazo (expira sozinho)
bool keptAwake();          // consultado antes de expirar o timeout

// Notificacao nova (qualquer task): no proximo tick, tela apagada/AOD vira
// glance com o aviso no AOD; beep = bipe curto (vale em toda placa).
void requestGlance(bool beep);

// Bipe curto de notificacao (qualquer task), sem mexer nos estados: o alerta
// em tela cheia (NotificationAlert) cuida do video; isto e so o som.
void beep();

// Ajustes de pulso/AOD e alerta de tela cheia exclusivos do relogio.
bool supportsAod();

// Dorme de verdade agora (Backlight off + painel em SLPIN): o alerta de
// notificacao usa ao expirar sem toque.
void sleepNow();

// Raise-to-wake ligado/desligado em runtime (persiste "raise_wake").
void setRaiseWake(bool on);
bool raiseWake();

// AOD do watchface ligado (NVS "aod", padrao 1); desligado vai de dim
// direto ao off.
void setAodEnabled(bool on);
bool aodEnabled();

// Estado atual: 3 pleno, 2 dim, 1 AOD, 0 off (placas sem estados: 3).
int state();

// Deep sleep de verdade (reboot ao acordar): painel em SLPIN, ritual da
// placa (sleepPrep), radio fora, wake por EXT1 nos botoes do perfil.
// Botao PWR segurado ~2 s chama; o System.deepSleep dos apps continua
// sendo o caminho com timer.
void deepSleepNow();

}  // namespace ScreenPower

#endif  // CELER_DISPLAY_SCREENPOWER_H
