#include "WatchPanels.h"
#include "AlarmScreen.h"
#include "PanelLayout.h"
#include "LauncherUI.h"
#include "../Boards/Board.h"
#include "../Display/Backlight.h"
#include "../Display/ScreenPower.h"
#include "../Display/Theme.h"
#include "../Hardware/BoardIO.h"
#include "../Kernel/Alarms.h"
#include "../Kernel/Notifications.h"
#include "../Kernel/TimeManager.h"
#include "../WebManager/WebManager.h"
#include "sdkconfig.h"
#if CONFIG_CELEROS_A2DP
#include "../UI/AudioControls.h"
#endif
#if CONFIG_CELEROS_PHONE_LINK
#include "../Bluetooth/PhoneLink.h"
#endif
#include <Arduino.h>
#if CONFIG_CELEROS_LAUNCHER_HOME
#include <atomic>
namespace launcher {
static std::atomic<Destination> pending{Destination::None};
void navigate(Destination to) { pending.store(to); }
Destination takeDestination() { return pending.exchange(Destination::None); }
}  // namespace launcher
#endif
#include <stdio.h>
#include <time.h>
#include <string>
#include <vector>

namespace {

#if CONFIG_CELEROS_LAUNCHER_HOME
panels::Layout<kui::Rect> layout() { return {UI::metrics}; }

bool tapped(const kui::TouchEvent& ev, kui::Rect r) {
    return ev.isTap() && !kui::touchState().moved &&
           r.contains(ev.startX, ev.startY) && r.contains(ev.x, ev.y);
}
#endif

// Borda de inicio do gesto (px fisicos derivados do design 240x320)
int edgeLeft() { return UI::sx(14); }

bool s_returnHome = false;          // painel aberto a partir do app casa
portMUX_TYPE s_reqMux = portMUX_INITIALIZER_UNLOCKED;
volatile WatchPanels::Panel s_req = WatchPanels::Panel::None;
volatile bool s_reqHome = false;

// Fecha o painel do topo; vindo do app casa, volta para ele.
void closePanel() {
    kui::Navigator::pop();
    if (s_returnHome && kui::Navigator::depth() <= 1) LauncherUI::launchHome();
    s_returnHome = false;
}

#if !CONFIG_CELEROS_LAUNCHER_HOME
// Ajustes rapidos abertos POR CIMA da central: voltar so recolhe para ela.
// Os dois sao definidos depois das classes (a central vem depois dos Ajustes).
bool collapseToNotifications();
void pushPanel(WatchPanels::Panel panel, bool home);
#endif

// Moldura comum: margem lateral que respeita os cantos do vidro
#if !CONFIG_CELEROS_LAUNCHER_HOME
int sideMargin() { return UI::sx(10) + UI::inset / 2; }
#endif

// ---------------------------------------------------------------- Lanterna --
class FlashlightScreen : public kui::Screen {
public:
    void onEnter() override {
        m_prev = Backlight::get();
        Backlight::set(100, false);
    }
    void onExit() override { Backlight::set(m_prev, false); }
    void draw(kui::Canvas& c) override {
        c.fill(0xFFFFFFu);
        c.text("Toque para sair", UI::cx(), UI::H - UI::sy(24) - UI::inset / 2, kui::type::caption(),
               0x909090u, MC_DATUM);
    }
    bool onTouch(const kui::TouchEvent& ev) override {
        if (ev.isTap()) kui::Navigator::pop();
        return true;
    }
    void onTick(uint32_t) override { ScreenPower::keepAwakeFor(2000); }

private:
    int m_prev = 80;
};
FlashlightScreen s_flash;

// ------------------------------------------------------- Ajustes rapidos --
// Painel estatico na pilha: a GUARDA contra instancias duplicadas e o
// Navigator::bringToFront (topo: no-op; coberto: sobe; ausente: empilha).
// Antes do bringToFront um painel COBERTO (alerta/chamada por cima) fazia o
// service consumir o pedido sem subir nada — o "toque: central" do alerta
// pedia a central e nada acontecia. E com o antigo "top() == target" a mesma
// instancia estatica chegava a empilhar DUAS vezes (fechar uma mostrava a
// outra), motivo das flags que existiam aqui.

class QuickSettingsScreen : public kui::Screen {
public:
    void onEnter() override {
        m_bright.value = Backlight::get();
        m_bright.onLiveChange = [](int v) { Backlight::set(v < 5 ? 5 : v, false); };
        m_bright.onChange = [](int v) { Backlight::set(v < 5 ? 5 : v, true); };
        m_vol.value = BoardIO::volumePct();
#if CONFIG_CELEROS_A2DP
        m_audio.refresh();
        m_vol.onLiveChange = [](int v) { BoardIO::setVolumePct(v, false); };
#endif
        m_vol.onChange = [](int v) {
            BoardIO::setVolumePct(v, true);
#if CONFIG_CELEROS_A2DP
            // O primeiro START dos fones pode demorar segundos. Nao bloquear o painel.
            if (v) BoardIO::toneAsync(1200, 40);
#else
            BoardIO::tone(1200, 40);  // amostra do volume novo
#endif
        };
        m_clockAccum = 0;
    }

#if CONFIG_CELEROS_LAUNCHER_HOME
    // A central e a unica tela na pilha. A faixa compacta e os controles
    // expandidos compartilham estes mesmos widgets e callbacks.
    bool expanded = false;

    void draw(kui::Canvas& c) override {
        const auto g = layout();
        if (c.visible({0, 0, UI::W, g.tileTop()})) drawHeader(c);
        for (int i = 0; i < 4; ++i) {
            const auto r = g.tile(i, expanded);
            if (c.visible(r)) drawControl(c, r, tileAt(i));
        }
        if (!expanded) return;
        for (int i = 0; i < 2; ++i) {
            const auto r = g.meter(i);
            if (c.visible(r)) drawMeter(c, i, r);
        }
        const int y = g.meter(1).y + g.meter(1).h;
        if (c.visible({0, y, UI::W, UI::H - y}))
            c.fillRoundRect({UI::cx() - g.sy(24), (UI::H + y)/2, g.sy(48), g.sy(3)}, g.sy(1), THEME_TEXT_DIM);
    }

    // Apenas um gesto iniciado na trilha pode mudar o valor. Um movimento
    // vertical ainda pode recolher o painel antes de engatar o arrasto.
    bool meterTouch(const kui::TouchEvent& ev, kui::Rect& changed) {
        if (ev.type == kui::TouchEvent::Press) {
            m_tracking = false;
            m_cancelled = false;
        }
        if (!expanded) return false;
        for (int i = 0; i < 2; ++i) {
            auto& slider = i ? m_vol : m_bright;
            if (!slider.rect.contains(ev.startX, ev.startY)) continue;
            if (!m_tracking && abs(ev.dy()) > UI::sy(8) && abs(ev.dy()) > abs(ev.dx())) m_cancelled = true;
            if (ev.type == kui::TouchEvent::Press) {
                changed = layout().meter(i);
                return true;
            }
            if (m_cancelled) return false;
            if (!m_tracking && ev.type == kui::TouchEvent::Drag && abs(ev.dx()) < UI::sy(3)) return false;
            if (!m_tracking && ev.type == kui::TouchEvent::Release && !ev.isTap()) return false;
            m_tracking = true;
            if (ev.type == kui::TouchEvent::Release) {
                auto last = ev;
                last.type = kui::TouchEvent::Drag;
                slider.onTouch(last, slider.rect);
            }
            slider.onTouch(ev, slider.rect);
            if (!i && slider.value < 5) slider.value = 5;
            changed = layout().meter(i);
            return true;
        }
        return false;
    }

    bool onTouch(const kui::TouchEvent& ev) override {
#if CONFIG_CELEROS_A2DP
        if (expanded && tapped(ev, m_mute)) {
            m_vol.value = AudioControls::toggleMute(m_vol.value);
            BoardIO::setVolumePct(m_vol.value);
            return true;
        }
#endif
        for (int i = 0; i < 4; ++i) {
            if (!tapped(ev, layout().tile(i, expanded))) continue;
            tap(tileAt(i));
            return true;
        }
        return false;
    }

private:
    bool m_tracking = false, m_cancelled = false;

    void drawHeader(kui::Canvas& c) {
        const auto g = layout();
        const auto x = g.close(), button = g.toggle();
        const int cy = x.y + x.h/2;
        const std::string time = TimeManager::getFormattedTime();
        const auto clockFont = g.wide() ? kui::type::title() : kui::type::body();
        c.text(time, g.margin(), cy, clockFont, THEME_TEXT, ML_DATUM);
        const int pct = BoardIO::batteryPct();
        if (pct >= 0) {
            char b[16];
            const int charge = BoardIO::chargeState();
            snprintf(b, sizeof(b), charge > 0 && (charge & 1) ? "+%d%%" : "%d%%", pct);
            const int bx = g.margin() + c.textWidth(time.c_str(), clockFont) + g.sy(12);
            if (bx + c.textWidth(b, kui::type::caption()) < button.x)
                c.text(b, bx, cy, kui::type::caption(), pct <= 15 ? THEME_ERR : THEME_TEXT_DIM, ML_DATUM);
        }
        c.fillRoundRect(button, button.h/2, kui::isPressed(button) ? THEME_ACCENT_D : THEME_CARD);
        c.text(expanded ? "Recolher" : "Expandir", button.x + button.w/2 - g.sy(9), cy,
               g.wide() ? kui::type::body() : kui::type::caption(), THEME_ACCENT, MC_DATUM);
        const int cx = button.x + button.w - g.sy(15);
        const int d = g.sy(5), dir = expanded ? -1 : 1;
        c.fillCircle(x.x + x.w/2, cy, x.h/2, kui::isPressed(x) ? THEME_ACCENT_D : THEME_CARD);
        for (int i = -1; i <= 1; ++i) {
            for (int sign : {-1, 1}) {
                c.drawLine(cx + sign*d, cy - dir*d/2 + i, cx, cy + dir*d/2 + i, THEME_ACCENT);
                c.drawLine(x.x + x.w/2 - d, cy + sign*d + i, x.x + x.w/2 + d, cy - sign*d + i, THEME_TEXT);
            }
        }
    }

    static void glyph(kui::Canvas& c, int id, int x, int y, int r, uint32_t color, uint32_t bg) {
        const int t = r/5;
        if (id == 0) {
            for (int k : {2, 4, 6}) c.fillArc(x, y + 3*t, (k-1)*t, k*t, 225, 315, color);
            c.fillCircle(x, y + 3*t, t, color);
        } else if (id == 1) {
            c.fillCircle(x, y, r, color);
            c.fillRect({x - 3*t, y - t/2, 6*t, t}, bg);
        } else if (id == 4) {
            c.fillRoundRect({x - 3*t, y - 5*t, 6*t, 2*t}, t/2, color);
            c.fillTriangle(x - 3*t, y - 2*t, x + 3*t, y - 2*t, x, y + 2*t, color);
            c.fillRoundRect({x - 3*t/2, y - t, 3*t, 6*t}, t, color);
            c.fillCircle(x, y + t, t/2, bg);
        } else {
            for (int k : {-1, 0, 1}) {
                c.fillRect({x - 4*t, y + 3*k*t - t/2, 8*t, t}, color);
                c.fillCircle(x + (k ? -2*t : 2*t), y + 3*k*t, 3*t/2, color);
            }
        }
    }

    void drawControl(kui::Canvas& c, kui::Rect r, int id) {
        const auto g = layout();
        const bool active = tileState(id) == 1;
        const uint32_t bg = kui::isPressed(r) ? THEME_ACCENT_D : active ? THEME_ACCENT : THEME_CARD;
        const uint32_t fg = bg == THEME_ACCENT ? THEME_ON_ACCENT : THEME_TEXT;
        const char* name = id == 0 ? "Wi-Fi" : id == 1 ? "Não perturbe" : id == 4 ? "Lanterna" : "Ajustes";
        const int cy = r.y + r.h/2;
        const bool stack = !expanded && !g.wide();
        c.fillRoundRect(r, expanded ? g.sy(16) : r.h/2, bg);
        const int x = stack ? r.x + r.w/2 : r.x + g.sy(expanded ? 20 : 15);
        glyph(c, id, x, stack ? r.y + g.sy(14) : cy, g.sy(expanded ? 12 : 9), fg, bg);
        const int tx = stack ? x : x + g.sy(expanded ? 20 : 14);
        const auto f = g.wide() ? kui::type::body() : kui::type::caption();
        c.text(c.ellipsize(name, f, stack ? r.w - 6 : r.x + r.w - tx - g.sy(6)), tx,
               stack ? r.y + g.sy(33) : cy - (expanded ? g.sy(9) : 0), f, fg, stack ? MC_DATUM : ML_DATUM);
        if (!expanded) return;
        const char* state = id == 0 ? (!active ? "Desligado" : WebManager::isWifiConnected() ? "Conectado" : "Conectando...")
                            : id == 1 ? (active ? "Ativado" : "Desativado")
                            : id == 4 ? "Iluminar tela" : "Abrir ajustes";
        c.text(state, tx, cy + g.sy(10), kui::type::caption(), bg == THEME_CARD ? THEME_TEXT_DIM : fg, ML_DATUM);
    }

    void drawMeter(kui::Canvas& c, int i, kui::Rect r) {
        const auto g = layout();
        auto& slider = i ? m_vol : m_bright;
        c.fillRoundRect(r, g.sy(15), THEME_RAISED);
        const int y = (r.y + g.track(i, false).y)/2;
        const int pad = g.sy(14);
        const auto f = g.wide() ? kui::type::body() : kui::type::caption();
        std::string label = i ? "Volume" : "Brilho";
        bool mute = false;
#if CONFIG_CELEROS_A2DP
        if (i) {
            mute = true;
            label += " · ";
            if (m_audio.route == BtAudio::Route::Headphones) label += "A2DP · ";
            label += m_audio.label();
        }
#endif
        c.text(c.ellipsize(label, f, r.w - 2*pad - g.sy(42)), r.x + pad, y, f, THEME_TEXT, ML_DATUM);
        char b[12];
        snprintf(b, sizeof(b), "%d%%", slider.value);
        c.text(b, r.x + r.w - pad, y, f, THEME_ACCENT, MR_DATUM);
        slider.rect = g.track(i, mute);
#if CONFIG_CELEROS_A2DP
        if (mute) {
            m_mute = {r.x + g.sy(4), slider.rect.y, UI::metrics.target, slider.rect.h};
            AudioControls::speaker(c, m_mute.x + m_mute.w/2, m_mute.y + m_mute.h/2, g.sy(9), slider.value);
        }
#endif
        slider.draw(c);
    }

public:
#else
    void draw(kui::Canvas& c) override {
        if (c.mode() == kui::Canvas::Direct) c.fill(THEME_BG);
        const int m = sideMargin();
        // cabecalho: hora + bateria
        const int hy = UI::sy(22) + UI::inset / 3;
        c.text(TimeManager::getFormattedTime(), UI::cx(), hy, kui::type::title(), THEME_TEXT, MC_DATUM);
        const int pct = BoardIO::batteryPct();
        if (pct >= 0) {
            const int st = BoardIO::chargeState();
            char b[16];
            snprintf(b, sizeof(b), (st > 0 && (st & 1)) ? "+%d%%" : "%d%%", pct);
            c.text(b, UI::W - m, hy, kui::type::caption(), pct <= 15 ? THEME_ERR : THEME_TEXT_DIM,
                   MR_DATUM);
        }
        // sliders
        c.text("Brilho", m, UI::sy(46), kui::type::caption(), THEME_TEXT_DIM, ML_DATUM);
        m_bright.rect = {m + UI::sx(8), UI::sy(52), UI::W - 2 * m - UI::sx(16), UI::sy(26)};
        m_bright.draw(c);
        m_vol.rect = {m + UI::sx(8), UI::sy(94), UI::W - 2 * m - UI::sx(16), UI::sy(26)};
#if CONFIG_CELEROS_A2DP
        const int cy = UI::sy(107), size = UI::su(28);
        m_mute = {m, cy - size / 2, size, size};
        c.fillRoundRect(m_mute, size / 3, kui::isPressed(m_mute) ? THEME_ACCENT_D : THEME_RAISED);
        AudioControls::speaker(c, m + size / 2, cy, UI::su(9), m_vol.value);
        m_vol.rect.x += size;
        m_vol.rect.w -= size;
        const auto font = kui::type::caption();
        std::string label = "Volume  ·  ";
        if (m_audio.route == BtAudio::Route::Headphones) label += "A2DP  ·  ";
        label += m_audio.label();
        c.text(c.ellipsize(label, font, UI::W - 2*m - UI::su(40)), m, UI::sy(86),
               font, m_audio.color(), ML_DATUM);
        AudioControls::percent(c, UI::W - m, UI::sy(86), m_vol.value);
#else
        c.text("Volume", m, UI::sy(88), kui::type::caption(), THEME_TEXT_DIM, ML_DATUM);
#endif
        m_vol.draw(c);
        // tiles 2 colunas x N linhas
        for (int i = 0; i < tileCount(); i++) drawTile(c, i);
        c.text("arraste para cima para ver notificações", UI::cx(), UI::H - UI::sy(8) - UI::inset / 3,
               kui::type::caption(), THEME_STROKE, MC_DATUM);
    }

    bool onTouch(const kui::TouchEvent& ev) override {
        if (m_bright.onTouch(ev, m_bright.rect)) return true;
        if (m_vol.onTouch(ev, m_vol.rect)) return true;
        if (ev.type != kui::TouchEvent::Release) return true;
        // Como no Android: arrastar para cima recolhe para a central que ficou
        // por baixo; da borda esquerda fecha tudo.
        if (ev.swipe() == kui::TouchEvent::SwipeUp) {
            if (!collapseToNotifications()) closePanel();
            return true;
        }
        if (ev.swipe() == kui::TouchEvent::SwipeRight && ev.startX < edgeLeft()) {
            closePanel();
            return true;
        }
        if (!ev.isTap()) return true;
#if CONFIG_CELEROS_A2DP
        if (m_mute.contains(ev.startX, ev.startY) && m_mute.contains(ev.x, ev.y)) {
            m_vol.value = AudioControls::toggleMute(m_vol.value);
            BoardIO::setVolumePct(m_vol.value);
            return true;
        }
#endif
        for (int i = 0; i < tileCount(); i++) {
            if (tileRect(i).contains(ev.x, ev.y)) {
                tap(tileAt(i));
                break;
            }
        }
        return true;
    }

#endif
    void onTick(uint32_t dtMs) override {
        m_clockAccum += dtMs;
        if (m_clockAccum < 1000) return;
        m_clockAccum = 0;
        // Cabecalho muda de VALOR raramente (HH:MM por minuto, bateria com
        // cache de 2s, wifi raramente): comparar antes de sujar evita o
        // compose+push full-frame por segundo com o painel aberto (mesmo
        // padrao do relogio do launcher em Screens.cpp)
        std::string clock = TimeManager::getFormattedTime();
        const bool wifi = WebManager::isWifiConnected();
        const int pct = BoardIO::batteryPct();
#if CONFIG_CELEROS_A2DP
        if (m_audio.refresh()) {
            m_vol.value = m_audio.volume;
            markDirty();
        }
#endif
        if (clock != m_lastClock || wifi != m_lastWifi || pct != m_lastBatt) {
            m_lastClock = clock;
            m_lastWifi = wifi;
            m_lastBatt = pct;
            markDirty();
        }
    }

    bool allowsBackGesture() const override { return false; }  // borda = fechar (onTouch)

private:
    // Ids fixos dos tiles: 0 WiFi, 1 Nao perturbe, 2 Levantar pulso,
    // 3 Sempre ligada, 4 Lanterna, 5 Ajustes, +6 Celular, +7 Achar celular
    // (PHONE_LINK). "Levantar pulso" e "Sempre ligada" so existem com a
    // maquina de estados de tela (watch): fora dela o painel os oculta e a
    // numeracao dos slots pula direto para a Lanterna.
    static int tileCount() {
        int n = ScreenPower::supportsAod() ? 6 : 4;
#if CONFIG_CELEROS_PHONE_LINK
        n += 2;
#endif
        return n;
    }
    static int tileAt(int slot) { return ScreenPower::supportsAod() || slot < 2 ? slot : slot + 2; }

    kui::Slider m_bright;
    kui::Slider m_vol;
#if CONFIG_CELEROS_A2DP
    AudioControls::Output m_audio;
    kui::Rect m_mute;
#endif
    uint32_t m_clockAccum = 0;
    std::string m_lastClock;
    bool m_lastWifi = false;
    int m_lastBatt = -999;

#if !CONFIG_CELEROS_LAUNCHER_HOME
    kui::Rect tileRect(int i) const {
        const int m = sideMargin();
        const int gap = UI::sx(8);
        const int w = (UI::W - 2 * m - gap) / 2;
        const int top = UI::sy(128);
        const int h = tileCount() > 6 ? UI::sy(38) : UI::sy(50);
        const int row = i / 2, col = i % 2;
        return {m + col * (w + gap), top + row * (h + UI::sy(6)), w, h};
    }

#endif
    // estado de cada tile: -1 = acao (sem on/off)
    int tileState(int i) const {
        switch (i) {
            case 0: return WebManager::wifiEnabled() ? 1 : 0;
            case 1: return Notifications::dnd() ? 1 : 0;
            case 2: return ScreenPower::raiseWake() ? 1 : 0;
            case 3: return ScreenPower::aodEnabled() ? 1 : 0;
#if CONFIG_CELEROS_PHONE_LINK
            case 6: return PhoneLink::enabled() ? 1 : 0;
#endif
            default: return -1;
        }
    }

#if !CONFIG_CELEROS_LAUNCHER_HOME
    void drawTile(kui::Canvas& c, int slot) {
        // Geometria = slot na grade. Identidade = tileAt: sem a maquina de
        // tela, os slots 2 e 3 SAO lanterna e ajustes (o toque ja usava
        // tileAt; o desenho mostrava "Levantar pulso" / "Sempre ligada").
        const int id = tileAt(slot);
        static const char* kNames[8] = {"WiFi",     "Não perturbe", "Levantar pulso", "Sempre ligada",
                                        "Lanterna", "Ajustes",      "Celular",        "Achar celular"};
        kui::Rect r = tileRect(slot);
        const int st = tileState(id);
        uint32_t bg = st == 1 ? THEME_ACCENT : THEME_CARD;
        if (kui::isPressed(r)) bg = st == 1 ? THEME_ACCENT_D : THEME_RAISED;
        c.fillRoundRect(r, r.h / 3, bg);
        const uint32_t fg = st == 1 ? THEME_ON_ACCENT : THEME_TEXT;
        char dyn[16];
        const char* name = kNames[id];
        if (id == 0 && st == 1) name = WebManager::isWifiConnected() ? "WiFi ligado" : "WiFi...";
#if CONFIG_CELEROS_PHONE_LINK
        if (id == 6 && st == 1) {
            const uint32_t pk = PhoneLink::passkey();
            if (pk) {
                snprintf(dyn, sizeof(dyn), "%06lu", (unsigned long)pk);
                name = dyn;
            } else {
                name = PhoneLink::connected() ? "Conectado" : "Celular...";
            }
        }
#else
        (void)dyn;
#endif
        c.text(c.ellipsize(name, kui::type::body(), r.w - UI::sx(12)), r.x + r.w / 2, r.y + r.h / 2,
               kui::type::body(), fg, MC_DATUM);
    }

#endif
    void tap(int i) {
        switch (i) {
            case 0:
                if (WebManager::wifiEnabled()) {
                    WebManager::disablePersist();
                } else {
                    WebManager::enableAsync();
                }
                break;
            case 1: Notifications::setDnd(!Notifications::dnd()); break;
            case 2: ScreenPower::setRaiseWake(!ScreenPower::raiseWake()); break;
            case 3: ScreenPower::setAodEnabled(!ScreenPower::aodEnabled()); break;
            case 4: kui::Navigator::push(&s_flash); break;
#if CONFIG_CELEROS_PHONE_LINK
            case 6: PhoneLink::setEnabled(!PhoneLink::enabled()); break;
            case 7:
                // sem confirmacao do Android: o Gadgetbridge decide se toca
                // (Ping tone no GB; Android 10+ pede pareamento via Companion
                // Device — gadgetbridge.org/basics/features/find-phone)
                kui::Navigator::toast(PhoneLink::findPhone(true) ? "Pedido enviado ao celular"
                                                                 : "Celular desconectado",
                                      THEME_ACCENT, 2500);
                break;
#endif
            case 5:
                s_returnHome = false;
                kui::Navigator::home();
                LauncherUI::requestLaunch("celeros.settings");
                break;
            default: break;
        }
        markDirty();
    }
};
QuickSettingsScreen s_quick;

// -------------------------------------------------- Central de notificacoes --
class NotificationCenterScreen : public kui::Screen {
public:
#if CONFIG_CELEROS_LAUNCHER_HOME
    void show(bool expanded) {
        s_quick.expanded = expanded;
        m_full = true;
        if (!expanded && (!m_loaded || Notifications::unread())) loadRows();
        markDirty();
    }

    void onEnter() override {
        s_quick.onEnter();
        s_quick.consumeDirty();
        m_full = true;
        if (!s_quick.expanded && (!m_loaded || Notifications::unread())) loadRows();
    }

    void onExit() override {
        m_rows.clear();
        m_loaded = false;
    }

    void onResume() override { m_full = true; }

    void onTick(uint32_t dt) override {
        s_quick.onTick(dt);
        m_check += dt;
        if (m_check >= 1000 && !kui::touchState().down) {
            m_check = 0;
            if (!s_quick.expanded && Notifications::unread()) {
                loadRows();
                m_full = true;
                markDirty();
            }
        }
        if (s_quick.consumeDirty()) {
            m_full = true;
            markDirty();
        }
    }

    bool partialFrame(kui::Rect& r) override {
        if (m_full || !m_region.w || !kui::canvasBuffered()) return false;
        r = m_region;
        return true;
    }

    void draw(kui::Canvas& c) override {
        if (c.mode() == kui::Canvas::Direct) c.fill(THEME_BG);
        m_full = false;
        m_region = {};
        s_quick.draw(c);
        if (s_quick.expanded) return;
        const auto g = layout();
        const auto clr = g.clear();
        const int cy = clr.y + clr.h/2;
        const int m = g.margin();
        if (c.visible({0, clr.y, UI::W, clr.h})) {
            char title[40];
            snprintf(title, sizeof(title), "Notificações (%d)", (int)m_rows.size());
            c.text(title, m + g.sy(3), cy, kui::type::body(), THEME_TEXT, ML_DATUM);
            if (!m_rows.empty()) {
                c.fillRoundRect(clr, clr.h/2, kui::isPressed(clr) ? THEME_ACCENT_D : THEME_CARD);
                c.text("Limpar tudo", clr.x + clr.w/2, cy, kui::type::caption(), THEME_TEXT, MC_DATUM);
            }
        }
        if (m_rows.empty()) {
            c.text("Sem notificações", UI::cx(), (headerH() + listBottom())/2,
                   kui::type::body(), THEME_TEXT_DIM, MC_DATUM);
            return;
        }
        if (c.partial()) c.fillRect(listRect(), THEME_BG);
        drawList(c, m);
    }

    bool onTouch(const kui::TouchEvent& ev) override {
        const auto g = layout();
        // Posicao no PRESS (veja panels::vertical): o arrasto ja mudou o scroll.
        if (ev.type == kui::TouchEvent::Press) m_atTop = m_scroll == 0, m_atBottom = m_scroll >= maxScroll();
        if (s_quick.meterTouch(ev, m_region)) return true;
        const bool list = !s_quick.expanded && listRect().contains(ev.startX, ev.startY);
        if (ev.type == kui::TouchEvent::Drag) {
            if (!list || abs(ev.dy()) <= abs(ev.dx()) || !kui::touchState().moved) return false;
            const int old = m_scroll;
            m_scroll -= ev.y - ev.prevY;
            clampScroll();
            if (m_scroll == old) return false;
            m_region = listRect();
            return true;
        }
        if (ev.type != kui::TouchEvent::Release) return true;
        const auto sw = ev.swipe();
        if (tapped(ev, g.close()) || (sw == kui::TouchEvent::SwipeRight && ev.startX < edgeLeft())) {
            closePanel();
            return true;
        }
        if (sw == kui::TouchEvent::SwipeUp || sw == kui::TouchEvent::SwipeDown) {
            const auto act = panels::vertical(s_quick.expanded, sw == kui::TouchEvent::SwipeDown,
                                              list, m_atTop, totalH() > listRect().h, m_atBottom);
            if (act == panels::Action::Close) closePanel();
            else if (act != panels::Action::None) show(act == panels::Action::Expand);
            return true;
        }
        if (tapped(ev, g.toggle())) {
            show(!s_quick.expanded);
            return true;
        }
        if (s_quick.onTouch(ev) || s_quick.expanded) return true;
        if (!m_rows.empty() && tapped(ev, g.clear())) {
            Notifications::clear();
            loadRows();
            return true;
        }
        if (!list || (ev.isTap() && kui::touchState().moved)) return true;
        return touchRow(ev);
    }

private:
    bool m_loaded = false, m_full = true;
    uint32_t m_check = 0;
    kui::Rect m_region{};
    int headerH() const { return layout().listTop(); }
    int listBottom() const { return layout().bottom(); }
    kui::Rect listRect() const { return {0, headerH(), UI::W, listBottom() - headerH()}; }

    void loadRows() {
        m_loaded = false;
#else
    void onEnter() override {
#endif
        m_rows.clear();
        Notifications::Snapshot notes;
        if (!notes.load(Notifications::Snapshot::Mode::OpenCenter)) return;
#if CONFIG_CELEROS_LAUNCHER_HOME
        m_loaded = true;
#endif
        m_rows.reserve(notes.size());
        for (int i = 0; i < notes.size(); ++i) {
            const auto& n = notes[i];
            Row& r = m_rows.emplace_back();
            r.epoch = n.epoch;
            r.id = n.id;
            r.read = n.read;
            r.title = n.title;
            formatWhen(n.epoch, r.whenBuf, sizeof(r.whenBuf));
            if (strncmp(n.src, "phone:", 6) == 0) {
                r.line = n.src + 6;
                r.line += ": ";
            }
            r.line += n.msg;
        }
        m_scroll = 0;
        m_expanded = -1;
    }

    void drawList(kui::Canvas& c, int m) {
        const int top = headerH();
        c.setClip({0, top, UI::W, listBottom() - top});
        int y = top - m_scroll;
        for (int i = 0; i < (int)m_rows.size() && y < listBottom(); i++) {
            const int h = rowH(i);
            const kui::Rect row{m, y, UI::W - 2 * m, h - UI::sy(6)};
            if (y + h > top && c.visible(row)) drawRow(c, i, row);
            y += h;
        }
        c.clearClip();
        drawScrollbar(c);
    }

#if !CONFIG_CELEROS_LAUNCHER_HOME
    void draw(kui::Canvas& c) override {
        if (c.mode() == kui::Canvas::Direct) c.fill(THEME_BG);
        const int m = sideMargin();
        const int top = headerH();
        // cabecalho: titulo a esquerda + X de fechar a direita (arrastar para
        // baixo a partir do topo continua fechando)
        char hdr[32];
        snprintf(hdr, sizeof(hdr), "Notificações (%d)", (int)m_rows.size());
        c.text(c.ellipsize(hdr, kui::type::title(), UI::W - 2 * m - closeRect().w - UI::sx(8)), m,
               top / 2 + UI::inset / 4, kui::type::title(), THEME_TEXT, ML_DATUM);
        const kui::Rect xr = closeRect();
        c.fillRoundRect(xr, xr.h / 3, kui::isPressed(xr) ? THEME_RAISED : THEME_CARD);
        c.text("X", xr.x + xr.w / 2, xr.y + xr.h / 2, kui::type::body(), THEME_TEXT, MC_DATUM);

        if (m_rows.empty()) {
            c.text("Nada por aqui", UI::cx(), UI::cy(), kui::type::body(), THEME_TEXT_DIM, MC_DATUM);
            c.text("toque no X ou arraste para baixo", UI::cx(), UI::H - UI::sy(14) - UI::inset / 3,
                   kui::type::caption(), THEME_STROKE, MC_DATUM);
            return;
        }
        drawList(c, m);
        kui::Rect clr = clearRect();
        c.fillRoundRect(clr, clr.h / 2, kui::isPressed(clr) ? THEME_RAISED : THEME_CARD);
        c.text("Limpar tudo", clr.x + clr.w / 2, clr.y + clr.h / 2, kui::type::body(), THEME_TEXT,
               MC_DATUM);
    }

    bool onTouch(const kui::TouchEvent& ev) override {
        const kui::Rect xr = closeRect();
        // Posicao no PRESS (veja panels::vertical): o arrasto ja mudou o scroll.
        if (ev.type == kui::TouchEvent::Press) m_atTop = m_scroll == 0, m_atBottom = m_scroll >= maxScroll();
        if (ev.type == kui::TouchEvent::Drag) {
            // arrasto que nasce no X nao rola a lista (e chrome)
            if (!xr.contains(ev.startX, ev.startY) && abs(ev.dy()) > abs(ev.dx())) {
                m_scroll -= ev.y - ev.prevY;
                clampScroll();
            }
            return true;
        }
        if (ev.type != kui::TouchEvent::Release) return true;
        if (ev.isTap() && xr.contains(ev.x, ev.y)) {
            closePanel();
            return true;
        }
        const kui::TouchEvent::Swipe sw = ev.swipe();
        // fechar: borda esquerda (voltar)
        if (sw == kui::TouchEvent::SwipeRight && ev.startX < edgeLeft()) {
            closePanel();
            return true;
        }
        if (sw == kui::TouchEvent::SwipeDown || sw == kui::TouchEvent::SwipeUp) {
            // Bandeira do Android: puxar para baixo no topo expande os Ajustes
            // rapidos; arrastar para cima fora da lista, com ela cabendo na
            // tela ou ja no fim, fecha.
            const bool inList = ev.startY >= headerH();
            const auto act = panels::vertical(false, sw == kui::TouchEvent::SwipeDown, inList, m_atTop,
                                              totalH() > listBottom() - headerH(), m_atBottom);
            if (act == panels::Action::Expand) pushPanel(WatchPanels::Panel::Quick, s_returnHome);
            else if (act == panels::Action::Close) closePanel();
            return true;
        }
        if (!m_rows.empty() && ev.isTap() && clearRect().contains(ev.x, ev.y)) {
            Notifications::clear();
            m_rows.clear();
            closePanel();
            return true;
        }
        return touchRow(ev);
    }
#endif

    bool touchRow(const kui::TouchEvent& ev) {
        const auto sw = ev.swipe();
        int idx = rowAt(ev.startY);
        if (idx < 0) return true;
        if (sw == kui::TouchEvent::SwipeLeft || sw == kui::TouchEvent::SwipeRight) {
            // O BLE pode ter deslocado os indices desde a abertura da central.
            const Row& row = m_rows[idx];
            Notifications::removeMatching(row.id, row.epoch, row.title);
            m_rows.erase(m_rows.begin() + idx);
            m_expanded = -1;
            clampScroll();
        } else if (ev.isTap()) {
            m_expanded = (m_expanded == idx) ? -1 : idx;
#if CONFIG_CELEROS_LAUNCHER_HOME
            if (m_expanded >= 0) {
                m_scroll = panels::reveal(m_scroll, idx * layout().rowHeight(false), rowH(idx), listRect().h);
            }
#endif
            clampScroll();
        }
        return true;
    }

    bool allowsBackGesture() const override { return false; }  // fechar e do onTouch

private:
    // Linha pronta na entrada: o redraw em faixas (CYD, ~dezena de passadas
    // por quadro) nao remonta "origem: msg" nem reformata a hora a cada faixa.
    struct Row {
        int64_t epoch;
        uint32_t id;
        bool read;
        std::string title;
        char whenBuf[8];
        std::string line;
        std::string titleShown;
        std::string lineShown;
        bool titleReady = false;
        bool lineReady = false;
    };
    std::vector<Row> m_rows;
    int m_scroll = 0;
    int m_expanded = -1;
    // Posicao da lista no PRESS: panels::vertical decide expandir/fechar por
    // ela, nao pelo scroll que o proprio arrasto ja mudou.
    bool m_atTop = true, m_atBottom = false;

#if !CONFIG_CELEROS_LAUNCHER_HOME
    int headerH() const { return UI::sy(40) + UI::inset / 3; }
    int listBottom() const { return UI::H - UI::sy(54) - UI::inset / 3; }
    kui::Rect clearRect() const {
        const int w = UI::sx(140);
        return {(UI::W - w) / 2, listBottom() + UI::sy(8), w, UI::sy(36)};
    }
    kui::Rect closeRect() const {
        const int h = UI::sy(32);
        return {UI::W - sideMargin() - UI::sx(44), (headerH() - h) / 2, UI::sx(44), h};
    }
#endif
    int rowH(int i) const {
#if CONFIG_CELEROS_LAUNCHER_HOME
        return layout().rowHeight(i == m_expanded);
#else
        return i == m_expanded ? UI::sy(120) : UI::sy(56);
#endif
    }

    int totalH() const {
        int total = 0;
        for (int i = 0; i < (int)m_rows.size(); i++) total += rowH(i);
        return total;
    }

    // polegar a direita (dentro da margem) quando a lista transborda
    void drawScrollbar(kui::Canvas& c) const {
        const int view = listBottom() - headerH();
        const int total = totalH();
        if (total <= view) return;
        const int th = view * view / total;
        const int ty = headerH() + (view - th) * m_scroll / (total - view);
        c.fillRoundRect({UI::W - UI::sx(6), ty, UI::sx(3), th}, UI::sx(3) / 2, THEME_STROKE);
    }

    int rowAt(int py) const {
        int y = headerH() - m_scroll;
        if (py < headerH() || py >= listBottom()) return -1;
        for (int i = 0; i < (int)m_rows.size(); i++) {
            if (py >= y && py < y + rowH(i)) return i;
            y += rowH(i);
        }
        return -1;
    }

    int maxScroll() const {
        const int maxS = totalH() - (listBottom() - headerH());
        return maxS < 0 ? 0 : maxS;
    }
    void clampScroll() {
        if (m_scroll > maxScroll()) m_scroll = maxScroll();
        if (m_scroll < 0) m_scroll = 0;
    }

    static void formatWhen(int64_t epoch, char* b, size_t n) {
        if (b == nullptr || n < 6) {  // "HH:MM"/"MM/DD" + NUL
            if (b != nullptr && n > 0) b[0] = '\0';
            return;
        }
        time_t e = (time_t)epoch;
        struct tm t;
        struct tm nowTm;
        localtime_r(&e, &t);
        TimeManager::copyLocal(nowTm);
        if (t.tm_yday == nowTm.tm_yday && t.tm_year == nowTm.tm_year) {
            // tm vem do newlib: os limites abaixo deixam o compilador provar
            // que %02d nao estoura o buffer de 8 da Row.
            int hh = t.tm_hour < 0 ? 0 : (t.tm_hour > 23 ? 23 : t.tm_hour);
            int mm = t.tm_min < 0 ? 0 : (t.tm_min > 59 ? 59 : t.tm_min);
            snprintf(b, n, "%02d:%02d", hh, mm);
        } else {
            int day = t.tm_mday < 1 ? 1 : (t.tm_mday > 31 ? 31 : t.tm_mday);
            int mon = t.tm_mon < 0 ? 0 : (t.tm_mon > 11 ? 11 : t.tm_mon);
            snprintf(b, n, "%02d/%02d", day, mon + 1);
        }
    }

    void drawRow(kui::Canvas& c, int i, kui::Rect r) {
        Row& row = m_rows[i];
#if CONFIG_CELEROS_LAUNCHER_HOME
        const int pad = layout().sy(12);
        c.fillRoundRect(r, pad, i == m_expanded ? THEME_RAISED : THEME_CARD);
        if (!row.read) c.fillCircle(r.x + pad/2, r.y + UI::sy(14), UI::sy(2), THEME_ACCENT);
#else
        c.fillRoundRect(r, UI::sx(10), THEME_CARD);
        const int pad = UI::sx(10);
#endif
        const lgfx::IFont* fb = kui::type::body();
        const lgfx::IFont* fc = kui::type::caption();
        const int ww = c.textWidth(row.whenBuf, fc);
#if CONFIG_CELEROS_LAUNCHER_HOME
        const int ty = r.y + layout().sy(14);
        const int bodyY = ty + layout().sy(18);
        const int collapsedY = bodyY + UI::sy(2);
        const int step = (r.y + r.h - bodyY - 12) / 4;
#else
        const int ty = r.y + UI::sy(14);
        const int bodyY = r.y + UI::sy(34);
        const int collapsedY = r.y + UI::sy(36);
        const int step = UI::sy(16);
#endif
        if (!row.titleReady) {
            row.titleShown = c.ellipsize(row.title, fb, r.w - 3 * pad - ww);
            row.titleReady = true;
        }
        c.text(row.titleShown, r.x + pad, ty, fb, THEME_TEXT, ML_DATUM);
        c.text(row.whenBuf, r.x + r.w - pad, ty, fc, THEME_TEXT_DIM, MR_DATUM);
        if (i != m_expanded) {
            if (!row.lineReady) {
                row.lineShown = c.ellipsize(row.line, fc, r.w - 2 * pad);
                row.lineReady = true;
            }
            c.text(row.lineShown, r.x + pad, collapsedY, fc, THEME_TEXT_DIM, ML_DATUM);
            return;
        }
        int ly = bodyY;
        for (const std::string& line : c.wrapText(row.line, fc, r.w - 2 * pad, 5)) {
            c.text(line, r.x + pad, ly, fc, THEME_TEXT_DIM, ML_DATUM);
            ly += step;
        }
    }
};
NotificationCenterScreen s_notif;

// Sobe o painel estatico (ver o comentario dos Ajustes rapidos): topo no-op,
// coberto traz a frente, ausente empilha — nunca duplica a instancia.
void pushPanel(WatchPanels::Panel panel, bool home) {
#if CONFIG_CELEROS_LAUNCHER_HOME
    kui::Screen* target = &s_notif;
    s_notif.show(panel == WatchPanels::Panel::Quick);
#else
    kui::Screen* target = panel == WatchPanels::Panel::Quick ? (kui::Screen*)&s_quick : (kui::Screen*)&s_notif;
#endif
    if (kui::Navigator::top() == target) return;
    s_returnHome = home;
    kui::Navigator::bringToFront(target);
}

#if !CONFIG_CELEROS_LAUNCHER_HOME
bool collapseToNotifications() {
    // So recolhe quando a central esta logo abaixo; sem ela o chamador fecha.
    if (kui::Navigator::depth() < 2) return false;
    kui::Navigator::pop();
    if (kui::Navigator::top() != (kui::Screen*)&s_notif) {
        if (s_returnHome && kui::Navigator::depth() <= 1) LauncherUI::launchHome();
        s_returnHome = false;
    }
    return true;
}
#endif

bool edgeGestureHook(const kui::TouchEvent& ev) {
#if CONFIG_CELEROS_LAUNCHER_HOME
    // Borda de baixo e navegacao, nunca painel. Soltar rapido deixa o arrasto
    // com a tela (no Inicio: gaveta de apps); segurar depois de subir abre
    // Recentes, como o gesto do Android. Resolver ao soltar.
    static launcher::BottomGesture gesture;
    if (ev.type == kui::TouchEvent::Press) gesture = {};
    if (WatchPanels::edgeAt(ev.startX, ev.startY) == 2) {
        if (ev.type == kui::TouchEvent::Drag) gesture.move(ev.dx(), ev.dy(), UI::sy(60), ev.holdMs);
        if (ev.type != kui::TouchEvent::Release) return false;
        if (gesture.release(ev.holdMs) != launcher::Destination::Recent) return false;
        s_returnHome = false;
        launcher::navigate(launcher::Destination::Recent);
        kui::Navigator::home();
        return true;
    }
#endif
    if (ev.type != kui::TouchEvent::Release) return false;
    const kui::TouchEvent::Swipe sw = ev.swipe();
    kui::Screen* top = kui::Navigator::top();
    if (top == &s_quick || top == &s_notif || top == &s_flash) return false;
    // Borda de cima na largura inteira: a bandeja (o app em tela cheia com a
    // faixa oculta fica com o gesto la no pollAppChrome).
    if (WatchPanels::edgeAt(ev.startX, ev.startY) == 1 && sw == kui::TouchEvent::SwipeDown) {
        pushPanel(WatchPanels::Panel::Notifications, false);
        return true;
    }
    return false;
}

}  // namespace

namespace WatchPanels {

bool enabled() { return Board::profile().watchGestures; }

void init() {
    if (!enabled()) return;
    kui::Navigator::setGestureHook(edgeGestureHook);
}

int edgeAt(int x, int y) {
    const int edge = edgeZone();
    if (y < edge) return 1;
    if (y >= UI::H - edge) return 2;
    if (x < edgeLeft()) return 3;
    return 0;
}

int edgeZone() { return UI::sy(18); }

void request(Panel p, bool returnHome) {
    portENTER_CRITICAL(&s_reqMux);
    s_req = p;
    s_reqHome = returnHome;
    portEXIT_CRITICAL(&s_reqMux);
}

void service() {
    if (s_req == Panel::None) return;
    // Alarme tocando no topo: painel de borda NAO cobre a tela do alarme. O
    // pedido NAO e consumido — fica pendente e sobe no tick seguinte ao fim
    // do alarme (gestos de borda ja sao bloqueados pelo allowsBackGesture
    // da tela do alarme; aqui e o caminho programatico, ex.: "toque:
    // central" do alerta).
    if (Alarms::ringing() && AlarmScreen::onTop()) return;
    portENTER_CRITICAL(&s_reqMux);
    Panel p = s_req;
    bool home = s_reqHome;
    s_req = Panel::None;
    portEXIT_CRITICAL(&s_reqMux);
    pushPanel(p, home);
}

}  // namespace WatchPanels
