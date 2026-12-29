#include "Screens.h"
#include "../UI/BatteryIndicator.h"
#include "../Kernel/AppRunner.h"
#include "LauncherUI.h"
#include "WatchPanels.h"
#include "../Utils/AppGrants.h"
#include "../Display/Icon.h"
#include "../Kernel/Notifications.h"
#include "../Kernel/TimeManager.h"
#include "../FileSystem/FileSystem.h"
#include "../WebManager/WebManager.h"
#include "../Boards/Board.h"
#include "../Hardware/BoardIO.h"
#include "../Hardware/InputBus.h"
#include "../Utils/StrUtils.h"

#include <Arduino.h>
#include <algorithm>
#include <ctime>
#include <new>  // std::nothrow (telas/teclados sem abortar no heap cheio)

using namespace kui;

// ============================================================ Launcher =====

namespace {
#if CONFIG_CELEROS_LAUNCHER_HOME
bool wideGrid() { return UI::metrics.wide; }
int gridUnit(int v) { return UI::metrics.dp(v * 3 / 2); }
int gridHeaderH() { return UI::metrics.header; }
int gridTop() { return UI::metrics.gridTop; }
int gridAreaH() { return UI::metrics.gridHeight; }
#else
// O passo horizontal dos apps estica com o vidro. Na grade larga, manter
// raios, margens e glifos proporcionais a altura da barra.
bool wideGrid() { return LauncherUI::gridCols() > 4; }
int gridUnit(int v) { return wideGrid() ? UI::sy(v) : UI::sx(v); }
int gridHeaderH() { return UI::sy(56); }
int gridTop() { return gridHeaderH() + UI::sy(10); }
int gridAreaH() { return UI::H - gridTop() - UI::sy(28); }
#endif
int gridCellW() { return UI::W / LauncherUI::gridCols(); }
int gridCellH() { return gridAreaH() / LauncherUI::gridRows(); }
int gridLeft() { return (UI::W - LauncherUI::gridCols() * gridCellW()) / 2; }
int gridCellsPerPage() { return LauncherUI::gridCols() * LauncherUI::gridRows(); }

// Modo lista (watch): uma coluna, linha = icone + nome, rolagem vertical
bool listMode() { return Board::profile().launcherList; }
int listRowH() { return Icon::SIZE + UI::sy(14); }
int listMargin() { return UI::sx(10) + UI::inset / 2; }
int listBottom() { return UI::H - UI::inset / 3; }

// Area tocavel do status de rede (canto direito do header): abre o WiFi
kui::Rect wifiStatusRect() {
    int hdr = gridHeaderH();
    int w = wideGrid() ? UI::W / 3 : UI::sx(110);
#if CONFIG_CELEROS_A2DP
    if (wideGrid()) w = gridUnit(WebManager::isWifiConnected() || WebManager::isWired() ? 92 : 150) + UI::inset;
#endif
    return {UI::W - w, 0, w, hdr};
}

// Data curta em pt-BR ("dom, 27 set"); vazia enquanto o relogio nao foi ajustado
std::string shortDate() {
    static const char* const kDays[7] = {"dom", "seg", "ter", "qua", "qui", "sex", "sab"};
    static const char* const kMonths[12] = {"jan", "fev", "mar", "abr", "mai", "jun",
                                             "jul", "ago", "set", "out", "nov", "dez"};
    struct tm t;
    TimeManager::copyLocal(t);
    if (t.tm_year + 1900 < 2020) return "";
    return kstr::fmt("%s, %d %s", kDays[t.tm_wday], t.tm_mday, kMonths[t.tm_mon]);
}

// Glifo de WiFi vetorial: 3 arcos + ponto, base em (cx, by)
void drawWifiGlyph(kui::Canvas& c, int cx, int by, bool on) {
    uint32_t col = on ? THEME_TEXT : THEME_STROKE;
    int t = gridUnit(3) > 2 ? gridUnit(3) : 2;
    for (int i = 1; i <= 3; i++) {
        int r = gridUnit(5) * i;
        c.fillArc(cx, by, r - t, r, 225, 315, (i == 3 && !on) ? THEME_STROKE : col);
    }
    c.fillCircle(cx, by - 1, t - 1 > 0 ? t - 1 : 1, col);
}
}  // namespace

// A pagina e o foco usam posicoes na gaveta. So converter em indice do
// catalogo para ler metadados ou abrir um app (inclusive via gamepad).
int LauncherScreen::drawerCount() const {
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (!m_home.query.empty()) return m_home.matches;
#endif
    return LauncherUI::gridTotalEntries();
}

int LauncherScreen::drawerPages() const {
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (!m_home.query.empty()) return 1 + std::max(0, m_home.matches - 1) / gridCellsPerPage();
#endif
    return LauncherUI::gridTotalPages();
}

int LauncherScreen::drawerEntry(int slot) const {
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (!m_home.query.empty()) return m_home.results[slot];
#endif
    return slot;
}

kui::Rect LauncherScreen::cellRect(int entryIndex) const {
    if (listMode()) {
        return {listMargin(), gridTop() + entryIndex * listRowH() - m_scroll,
                UI::W - 2 * listMargin(), listRowH()};
    }
    int cell = entryIndex % gridCellsPerPage();
    int col = cell % LauncherUI::gridCols();
    int row = cell / LauncherUI::gridCols();
    return {gridLeft() + col * gridCellW(), gridTop() + row * gridCellH(), gridCellW(), gridCellH()};
}

int LauncherScreen::dragPage() const {
    if (m_dragDx < 0) return page + 1;  // arrastou para a esquerda: entra a proxima
    if (m_dragDx > 0) return page - 1;  // para a direita: entra a anterior
    return page;
}

int LauncherScreen::dragXOff() const {
    if (m_dragDx < 0) return m_dragDx + UI::W;  // capa encostada na direita
    if (m_dragDx > 0) return m_dragDx - UI::W;  // capa encostada na esquerda
    return 0;
}

bool LauncherScreen::partialFrame(kui::Rect& out) {
#if CONFIG_CELEROS_LAUNCHER_HOME
    // O realce muda uma unica celula. Nunca reaproveitar um quadro de
    // outra tela ou levar o realce para a faixa deslocada pelo arrasto.
    if (m_pressRegion.w && !m_needClear && !m_headerOnly && !m_dragDx && !m_dragPushed) {
        out = m_pressRegion;
        return true;
    }
#endif
    // No OLED compacto, icones e fontes ultrapassam as celulas. A faixa
    // geometrica da grade nao contem todos os pixels que se moveram.
    if (!listMode() && (gridCellW() < Icon::SIZE || gridCellH() < Icon::SIZE)) return false;
    if (listMode() && m_scroll != m_drawnScroll) {
        if (m_needClear || m_headerOnly || !kui::canvasBuffered()) return false;
        out = {0, gridHeaderH(), UI::W, listBottom() - gridHeaderH()};
        return true;
    }
    // So a mudanca do CABECALHO (relogio/rede/nao-lidas): a pagina inteira
    // ficou parada e a composicao nao mudou, entao recompor e empurrar a
    // faixa de cima basta. Sem isto o relogio marcava o quadro inteiro e o
    // 4848 copiava 460 KB (43 ms de compose + 27 ms de push) por minuto para
    // trocar ~150 px do HH:MM — visivel como "piscada" a cada virar do minuto.
    // Exige o mesmo pre-requisito do arrasto: o buffer/vidro contem ESTA tela
    // (m_needClear diz que veio de outra).
    if (m_headerOnly && !m_needClear) {
        if (!kui::canvasBuffered()) return false;  // sem buffer nao ha o que reaproveitar
        out = {0, 0, UI::W, gridHeaderH()};
        return true;
    }
    // So a troca de pagina do grid por arrasto: lista rola vertical (todo o
    // miolo muda) e sem arrasto nao ha o que reaproveitar do quadro anterior.
    if (listMode() || m_dragDx == 0 || m_dragPushed == 0) return false;
    if (m_needClear) return false;  // vidro pode ter conteudo de outra tela
    if (dragPage() < 0 || dragPage() >= drawerPages()) return false;
    // Trocou de lado no meio do gesto (raro): as duas faixas mudam — quadro
    // inteiro e mais barato que compor as duas.
    if ((m_dragDx < 0) != (m_dragPushed < 0)) return false;
    const int a = m_dragPushed, b = m_dragDx;
    if (a == b) {
        // Sem movimento desde a ultima passada: nao ha faixa para recompor.
        // Devolver retangulo vazio (e nao false) evita o QUADRO CHEIO que o
        // relogio (dirty 1x/s) dispararia no meio do gesto — 105 ms de
        // travamento por segundo de arrasto. O relogio/aviso ficam para o
        // quadro inteiro do release.
        out = {0, 0, 0, 0};
        return true;
    }
    // Em paisagem larga as duas paginas se movem. A grade inteira muda,
    // mas o cabecalho e o indicador permanecem no lugar.
    if (wideGrid()) {
        out = {0, gridTop(), UI::W, gridAreaH()};
        return true;
    }
    // Nas grades compactas a pagina vizinha cobre a atual. Atualizar a
    // uniao das duas posicoes da capa, inclusive quando o dedo volta.
    const int aw = a < 0 ? -a : a, bw = b < 0 ? -b : b;
    const int mw = aw > bw ? aw : bw;
    out = {b < 0 ? UI::W - mw : 0, gridTop(), mw, gridAreaH()};
    return true;
}

void LauncherScreen::onResume() {
    // voltou de app/dialog/erro: o vidro contem conteudo de outra tela —
    // o proximo draw precisa limpar o fundo (modo direto sem sprite)
    m_needClear = true;
    m_headerOnly = false;  // quadro inteiro, nao passada de cabecalho
}

void LauncherScreen::onEnter() {
    if (LauncherUI::needsRescan) {
        LauncherUI::scanLocalApps();
    }
#if CONFIG_CELEROS_LAUNCHER_HOME
    refreshHome();
    const auto to = launcher::takeDestination();
    if (to == launcher::Destination::Recent) showRecents();
    else if (to == launcher::Destination::Home) showView(true);
#endif
    if (page >= drawerPages()) page = drawerPages() - 1;
    if (page < 0) page = 0;
    clampScroll();  // lista pode ter encolhido: rolagem valida na entrada
    m_noWifiPref = FileSystem::exists("/local/nowifi.txt");
    m_dragDx = 0;
    m_dragPushed = 0;   // o proximo desenho e um quadro inteiro
    m_headerOnly = false;  // a grade pode ter mudado: nada de passada parcial
}

void LauncherScreen::clampScroll() {
    int total = drawerCount() * listRowH();
    int maxS = total - (listBottom() - gridTop());
    if (maxS < 0) maxS = 0;
    if (m_scroll > maxS) m_scroll = maxS;
    if (m_scroll < 0) m_scroll = 0;
}

void LauncherScreen::drawStatusBar(kui::Canvas& c) {
    int hdr = gridHeaderH();
    c.fillGradient({0, 0, UI::W, hdr}, 0, THEME_CARD, THEME_BG);

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (!m_atHome) {
#if CONFIG_CELEROS_A2DP
        m_audioRect = {};
#endif
        drawDrawerHeader(c);
        return;
    }
#endif
    // relogio + data (esquerda; inset = cantos arredondados do vidro)
    int x = gridUnit(14) + UI::inset;
    std::string now = TimeManager::getFormattedTime();
    std::string date = shortDate();
    if (date.empty()) {
        c.text(now, x, hdr / 2, kui::type::display(), THEME_TEXT, ML_DATUM);
    } else {
        c.text(now, x, hdr * 2 / 5, kui::type::display(), THEME_TEXT, ML_DATUM);
        c.text(date, x + gridUnit(1), hdr * 4 / 5, kui::type::caption(), THEME_TEXT_DIM, ML_DATUM);
    }
    // ponto de nao-lidas ao lado do relogio: ha historico novo na central
    if (Notifications::unread() > 0) {
        int dx = x + c.textWidth(now.c_str(), kui::type::display()) + gridUnit(10);
        int dy = date.empty() ? hdr / 2 : hdr * 2 / 5;
        c.fillCircle(dx, dy, gridUnit(4), THEME_ACCENT);
    }

    // rede (direita): glifo + pilula "Sem WiFi" quando offline
    bool wifi = WebManager::isWifiConnected();
    bool wired = WebManager::isWired();
    kui::Rect st = wifiStatusRect();
    lastBattery = BoardIO::batteryPct();
    lastCharge = (lastBattery >= 0 || wideBattery()) ? BoardIO::chargeState() : 0;
#if CONFIG_CELEROS_A2DP
    m_audio.refresh();
    const int cy = hdr / 2, gap = gridUnit(8);
    // Reservar o indicador entre o audio e a rede, inclusive sem WiFi.
    const int right = st.x - gap - (wideBattery() ? gridUnit(90) : 0);
    const int speakerX = right - gridUnit(44);
    const int left = speakerX - gridUnit(18);
    const int clockEnd = x + c.textWidth(now.c_str(), kui::type::display()) + gridUnit(24);
    m_audioRect = {};
    if (left >= clockEnd) {
        const auto font = kui::type::caption();
        const int room = std::min(gridUnit(110), left - clockEnd - gridUnit(40));
        const bool showBt = m_audio.route != BtAudio::Route::Speaker && room > 0;
        const auto label = showBt ? c.ellipsize(m_audio.label(), font, room) : std::string();
        const int start = showBt ? left - gridUnit(40) - c.textWidth(label.c_str(), font) : left;
        m_audioRect = {start, 0, right - start, hdr};
        c.fillRoundRect({start, gap, right - start, hdr - 2 * gap}, gridUnit(12),
                        kui::isPressed(m_audioRect) ? THEME_ACCENT_D : THEME_RAISED);
        if (showBt) {
            AudioControls::headphones(c, start + gridUnit(17), cy, gridUnit(10), m_audio.color());
            c.text(label, left - gap, cy, font, m_audio.color(), MR_DATUM);
            c.fillRect({left, cy - gap, 1, 2 * gap}, THEME_STROKE);
        }
        AudioControls::speaker(c, speakerX, cy, gridUnit(9), m_audio.volume);
        AudioControls::percent(c, right - gap, cy, m_audio.volume);
    }
#endif
    if (kui::isPressed(st)) c.fillRoundRect({st.x + gridUnit(4), UI::sy(8), st.w - gridUnit(8), hdr - UI::sy(16)}, gridUnit(8), THEME_RAISED);
    int gx = UI::W - gridUnit(26) - UI::inset;
    if (wired) c.text("LAN", gx, hdr / 2, kui::type::caption(), THEME_ACCENT, MC_DATUM);
    else drawWifiGlyph(c, gx, hdr / 2 + gridUnit(8), wifi);
    // bateria a esquerda do glifo de rede; o resto anda junto
    int bat = drawBatteryGlyph(c, lastBattery, lastCharge, gx - gridUnit(22), hdr / 2, UI::W, gridUnit);
    if (bat > 0) gx -= bat + gridUnit(10);
    if (wired) return;
    if (!wifi && !m_noWifiPref) {
        const lgfx::IFont* f = kui::type::caption();
        const char* msg = "Sem WiFi";
        int pw = c.textWidth(msg, f) + gridUnit(16);
        int ph = UI::sy(20);
        kui::Rect pill{gx - gridUnit(22) - pw, (hdr - ph) / 2, pw, ph};
        c.drawRoundRect(pill, ph / 2, THEME_WARN);
        c.text(msg, pill.x + pw / 2, pill.y + ph / 2, f, THEME_WARN, MC_DATUM);
    } else if (!wifi) {
        c.text("offline", gx - gridUnit(22), hdr / 2, kui::type::caption(), THEME_TEXT_DIM, MR_DATUM);
    }
}

void LauncherScreen::draw(kui::Canvas& c) {
    // Sem sprite (Direct): limpar o fundo e redesenhar tudo pisca a tela.
    // O fundo so precisa ser repintado quando a composicao MUDA (entrada,
    // troca/arrasto de pagina, estado de clique) — no resto, o conteudo
    // redesenha opaco sobre as mesmas coordenadas (sem blink).
    bool clearBg = m_needClear || m_dragDx != 0;
    m_needClear = false;
    // Passada parcial do cabecalho (relogio/rede): a composicao NAO mudou,
    // entao o fundo nao precisa ser repintado e so a barra de cima e composta
    // (o recorte do canvas ja limita tudo a essa faixa).
    const bool headerPass = m_headerOnly && c.partial();
#if CONFIG_CELEROS_LAUNCHER_HOME
    const bool pressPass = m_pressRegion.w && !m_dragDx && c.partial() && !headerPass;
    m_pressRegion = {};
#endif
    m_headerOnly = false;
    if (clearBg && c.mode() == kui::Canvas::Direct) c.fill(THEME_BG);

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_overview) {
        drawRecents(c);
        return;
    }
#endif
    if (headerPass) {
        // So a faixa do cabecalho mudou: recompoe a barra e para. O recorte
        // do renderRegion mantem a grade intacta no buffer, e o gradiente da
        // barra cobre a faixa inteira (nada de pixel velho do HH:MM).
        if (c.visible({0, 0, UI::W, gridHeaderH()})) drawStatusBar(c);
        return;
    }
    // Passada parcial (arrasto): a barra de status ja esta no buffer/vidro
    if (!c.partial() && c.visible({0, 0, UI::W, gridHeaderH()})) drawStatusBar(c);

    if (listMode()) {
        // lista: fundo sempre limpo (a rolagem move tudo); o canvas do watch
        // tem framebuffer, sem piscada
        m_drawnScroll = m_scroll;
        const kui::Rect viewport{0, gridHeaderH(), UI::W, listBottom() - gridHeaderH()};
        // FullFrame e Bands ja comecam com o fundo limpo no quadro completo.
        if (c.partial() || (c.mode() == kui::Canvas::Direct && !clearBg)) c.fillRect(viewport, THEME_BG);
        c.setClip(viewport);
        const lgfx::IFont* f = kui::type::body();
        const int first = std::max(0, (m_scroll + viewport.y - gridTop()) / listRowH());
        const int total = drawerCount();
        for (int entry = first; entry < total; entry++) {
            kui::Rect r = cellRect(entry);
            if (r.y >= listBottom()) break;
            if (!c.visible(r)) continue;
            kui::Rect card{r.x, r.y + UI::sy(3), r.w, r.h - UI::sy(6)};
            c.fillRoundRect(card, card.h / 2, kui::isPressed(card) ? THEME_RAISED : THEME_CARD);
            if (entry == m_focus) c.drawRoundRect(card, card.h / 2, THEME_ACCENT);  // foco do gamepad
            const int iconX = card.x + gridUnit(8);
            const int iconY = card.y + (card.h - Icon::SIZE) / 2;
            const std::string& label = LauncherUI::appEntryName(entry);
            const std::string& icon = LauncherUI::appEntryIcon(entry);
            if (!icon.empty() && Icon::available(icon.c_str())) {
                c.drawIcon(icon.c_str(), iconX, iconY);
            } else {
                c.drawAppTile(label.c_str(), iconX, iconY);
            }
            const int tx = iconX + Icon::SIZE + gridUnit(10);
            c.text(c.ellipsize(label, f, card.x + card.w - tx - gridUnit(12)), tx, card.y + card.h / 2, f,
                   THEME_TEXT, ML_DATUM);
        }
        c.clearClip();
        return;
    }

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_atHome) {
        drawHome(c);
        return;
    }
#endif
    // Em telas largas as paginas ficam lado a lado. A grade compacta
    // preserva a transicao de capa para limitar o trafego do display.
    const bool slide = wideGrid() && m_dragDx != 0;
#if CONFIG_CELEROS_LAUNCHER_HOME
    const lgfx::IFont* labelFont = UI::metrics.bigLabels ? kui::type::body() : kui::type::caption();
    const int labelGap = std::min(UI::metrics.dp(6), 9);
#else
    const lgfx::IFont* labelFont = wideGrid() ? kui::type::body() : kui::type::caption();
    const int labelGap = UI::big ? 8 : 4;
#endif
    kui::Rect cull{0, 0, UI::W, UI::H};  // passada parcial: so as celulas da faixa
    auto drawPage = [&](int pg, int xOff) {
        if (pg < 0 || pg >= drawerPages()) return;
        const int per = gridCellsPerPage();
        const int end = std::min(drawerCount(), (pg + 1) * per);
        const int labelH = c.fontHeight(labelFont);
        for (int slot = pg * per; slot < end; slot++) {
            kui::Rect cell = cellRect(slot);
            const int entry = drawerEntry(slot);
            cell.x += xOff;
            if (cell.x + cell.w <= 0 || cell.x >= UI::W || !c.visible(cell)) continue;
            // fora da faixa que muda: nao recompõe (icone custa readRect+blend)
            if (cell.x + cell.w <= cull.x || cell.x >= cull.x + cull.w) continue;
            int iconX = cell.x + (cell.w - Icon::SIZE) / 2;
            int iconY = cell.y + (cell.h - Icon::SIZE - labelGap - labelH) / 2;

#if CONFIG_CELEROS_LAUNCHER_HOME
            const int pad = std::min(gridUnit(6), std::max(0, iconY - cell.y));
#else
            const int pad = gridUnit(6);
#endif
            if (xOff == 0 && kui::canvasBuffered() && kui::isPressed(cell)) {
                c.fillRoundRect({cell.x + pad, iconY - pad, cell.w - 2 * pad, Icon::SIZE + labelGap + labelH + 2 * pad},
                                gridUnit(12), THEME_RAISED);
            }
            // foco do gamepad (API 61): contorno na celula em foco
            if (xOff == 0 && slot == m_focus) {
                c.drawRoundRect({cell.x + pad, iconY - pad, cell.w - 2 * pad, Icon::SIZE + labelGap + labelH + 2 * pad},
                                gridUnit(12), THEME_ACCENT);
            }

            const std::string& label = LauncherUI::appEntryName(entry);
            const std::string& icon = LauncherUI::appEntryIcon(entry);
            if (!icon.empty() && Icon::available(icon.c_str())) {
                c.drawIcon(icon.c_str(), iconX, iconY);
            } else {
                c.drawAppTile(label.c_str(), iconX, iconY);
            }
#if CONFIG_CELEROS_LAUNCHER_HOME
            if (m_pickSlot >= 0) {
                const int pin = m_home.pinSlot(entry);
                if (pin >= 0) {
                    const int radius = c.fontHeight(kui::type::caption()) / 2 + 3;
                    const int cx = iconX + Icon::SIZE - 5, cy = iconY + radius;
                    const char number[] = {char('1' + pin), 0};
                    c.fillCircle(cx, cy, radius, THEME_ACCENT);
                    c.text(number, cx, cy, kui::type::caption(), THEME_ON_ACCENT, MC_DATUM);
                }
            }
#endif
            c.text(c.ellipsize(label, labelFont, cell.w - gridUnit(6)), cell.x + cell.w / 2,
                   iconY + Icon::SIZE + labelGap, labelFont, THEME_TEXT, TC_DATUM);
        }
    };
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (pressPass) {
        drawPage(page, 0);
        return;
    }
#endif
    auto drawGrid = [&]() {
        drawPage(page, slide ? m_dragDx : 0);
        if (m_dragDx == 0) return;
        const int xOff = dragXOff();
        if (!slide) c.fillRect({std::max(0, xOff), gridTop(), abs(m_dragDx), gridAreaH()}, THEME_BG);
        drawPage(dragPage(), xOff);
    };

    if (c.partial()) {
        kui::Rect changed{};
        partialFrame(changed);
        const int dx = m_dragDx - m_dragPushed;
        const int oldWidth = slide ? UI::W : abs(m_dragPushed);
        const kui::Rect old{m_dragDx < 0 ? UI::W - oldWidth : 0, gridTop(), oldWidth, gridAreaH()};
        // Deslocar a grade ja composta. A faixa descoberta fica do lado
        // oposto ao movimento, inclusive ao inverter o sentido do gesto.
        if (changed.w > 0 && c.shiftX(old, dx)) {
            cull = {dx < 0 ? old.x + old.w + dx : old.x, old.y, abs(dx), old.h};
            c.setClip(cull);
            c.fillRect(cull, THEME_BG);
            if (abs(m_dragDx) > abs(m_dragPushed)) drawPage(dragPage(), dragXOff());
            else drawPage(page, slide ? m_dragDx : 0);
        } else if (changed.w > 0) {
            cull = changed;
            c.setClip(changed);
            c.fillRect(changed, THEME_BG);
            drawGrid();
        }
        c.clearClip();
        m_dragPushed = m_dragDx;
        return;
    }

    c.setClip({0, gridHeaderH(), UI::W, UI::H - gridHeaderH()});
    drawGrid();
    c.clearClip();
    m_dragPushed = m_dragDx;

#if CONFIG_CELEROS_LAUNCHER_HOME
    drawDrawerBar(c);
#endif
    // indicador de pagina: pilula na atual
    int tp = drawerPages();
    if (tp > 1) {
#if CONFIG_CELEROS_LAUNCHER_HOME
        int dotsY = UI::H - UI::metrics.footer / 2;
#else
        int dotsY = UI::H - UI::sy(14);
#endif
        int d = gridUnit(3);
        int activeW = gridUnit(16);
        int gap = gridUnit(8);
#if CONFIG_CELEROS_LAUNCHER_HOME
        const int step = std::max(4, (UI::W / 3 - activeW) / (tp - 1));
        d = std::min(d, step / 3);
        gap = std::min(gap, step - 2 * d);
#endif
        int total = (tp - 1) * (2 * d + gap) + activeW;
        int x = UI::cx() - total / 2;
        for (int i = 0; i < tp; i++) {
            int w = (i == page) ? activeW : 2 * d;
            c.fillRoundRect({x, dotsY - d, w, 2 * d}, d, i == page ? THEME_ACCENT : THEME_STROKE);
            x += w + gap;
        }
    }
}

int LauncherScreen::entryAt(int x, int y) const {
    if (listMode()) {
        if (y < gridHeaderH() || y >= listBottom()) return -1;
        const int offset = y - gridTop() + m_scroll;
        if (offset < 0) return -1;
        const int entry = offset / listRowH();
        return entry < drawerCount() && cellRect(entry).contains(x, y) ? entry : -1;
    }
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_atHome) {
        const int slot = homeSlotAt(x, y);
        return slot >= 0 && slot < 8 ? m_home.cells[slot] : -1;
    }
#endif
    for (int slot = page * gridCellsPerPage();
         slot < (page + 1) * gridCellsPerPage() && slot < drawerCount(); slot++) {
        if (cellRect(slot).contains(x, y)) return drawerEntry(slot);
    }
    return -1;
}

// --------------------------------------------------- gamepad (API 61) ----
namespace {
constexpr uint32_t kPadA = 1u << 0;      // bits do canal InputBus::pad
constexpr uint32_t kPadB = 1u << 1;
constexpr int kNavRepeatMs = 200;        // segurar a direcao = repetir (teclado)
constexpr int kStickDead = 96;           // ~75% de -127..127 para navegar
}  // namespace

// Dpad/esquerdo movem o foco, A abre (mesmo caminho do toque: consentimento
// incluso), B volta pagina. So roda com pad vivo (seq mudando) e sem dedo/
// dialogo. Nada aqui acorda a tela — isso e do sysTick (guide).
void LauncherScreen::padNav() {
    const InputBus::PadState p = InputBus::pad();
    if (p.seq == 0) return;  // nenhum driver injetou nesta sessao
    if (Navigator::dialogOpen() || touchState().down || m_dragDx != 0) {
        // dialogo/dedo mandam; so sincroniza as bordas para nao "vazar" um
        // A pressionado durante o toque na hora que soltar
        m_prevPadButtons = p.buttons;
        m_navDirX = m_navDirY = 0;
        return;
    }
    const uint32_t now = millis();
#if CONFIG_CELEROS_LAUNCHER_HOME
    const auto pressed = p.buttons & ~m_prevPadButtons;
    if ((m_overview || m_place >= 0) && (pressed & kPadB)) {
        m_prevPadButtons = p.buttons;
        showView(true);
        return;
    }
    if (!m_atHome && (pressed & kPadB) && page == 0) {
        m_prevPadButtons = p.buttons;
        showView(m_home.query.empty());
        return;
    }
    if (m_atHome && (pressed & kPadA)) {
        m_prevPadButtons = p.buttons;
        if (m_overview && !m_home.recentCount) showView(true);
        else if (m_focus < 0) homeDirection(0, 0);
        else activateHome(m_focus);
        return;
    }
    const int total = m_overview ? m_home.recentCount : m_atHome ? 12 : drawerCount();
#else
    const int total = drawerCount();
#endif
    if (total <= 0) return;
    if (m_focus >= total) m_focus = total - 1;  // rescan encolheu a grade
    // o dedo paginou por cima do pad (arrasto/elastico): o foco apontava
    // para uma entrada de OUTRA pagina e um A aqui abria app invisivel.
    // Foco morre; o proximo A/direcao re-arma na pagina visivel (o propio
    // navegar do pad troca page E m_focus juntos, nunca cai aqui).
#if CONFIG_CELEROS_LAUNCHER_HOME
    const bool paged = !m_atHome;
#else
    const bool paged = !listMode();
#endif
    if (paged && m_focus >= 0 && m_focus / gridCellsPerPage() != page) {
        m_focus = -1;
    }

    const uint32_t novo = p.buttons & ~m_prevPadButtons;  // borda de descida
    m_prevPadButtons = p.buttons;
    if (novo & kPadA) {
        if (m_focus < 0) {
            m_focus = page * gridCellsPerPage();
            if (m_focus >= total) m_focus = total - 1;
            m_needClear = true;
            markDirty();
            return;
        }
#if CONFIG_CELEROS_LAUNCHER_HOME
        chooseEntry(drawerEntry(m_focus));
#else
        launchEntry(drawerEntry(m_focus));
#endif
        return;
    }
    if ((novo & kPadB) && !listMode() && page > 0) {
        page--;
        m_focus = page * gridCellsPerPage();
        if (m_focus >= total) m_focus = total - 1;
        m_needClear = true;
        markDirty();
        return;
    }

    // direcao pedida: dpad primeiro; sem dpad, esquerdo com deadzone
    int dx = 0, dy = 0;
    if (p.dpad & 0x1) dy = -1; else if (p.dpad & 0x4) dy = 1;
    if (p.dpad & 0x8) dx = -1; else if (p.dpad & 0x2) dx = 1;
    if (dx == 0 && dy == 0) {
        if (p.lx > kStickDead) dx = 1;
        else if (p.lx < -kStickDead) dx = -1;
        if (dy == 0) {
            if (p.ly > kStickDead) dy = 1;
            else if (p.ly < -kStickDead) dy = -1;
        }
    }
    if (dx == 0 && dy == 0) {
        m_navDirX = m_navDirY = 0;
        return;
    }
    const bool virou = dx != m_navDirX || dy != m_navDirY;
    if (!virou && (int32_t)(now - m_lastNavMs) < kNavRepeatMs) return;
    m_navDirX = (int8_t)dx;
    m_navDirY = (int8_t)dy;
    m_lastNavMs = now;
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_atHome) {
        homeDirection(dx, dy);
        return;
    }
#endif

    if (m_focus < 0) {
        m_focus = page * gridCellsPerPage();
        if (m_focus >= total) m_focus = total - 1;
        m_needClear = true;
        markDirty();
        return;
    }

    if (listMode()) {
        const int nf = m_focus + dy;  // dx nao navega na lista (uma coluna)
        if (nf < 0 || nf >= total) return;
        m_focus = nf;
        const kui::Rect r = cellRect(m_focus);
        if (r.y < gridTop()) m_scroll -= gridTop() - r.y;
        else if (r.y + r.h > listBottom()) m_scroll += r.y + r.h - listBottom();
        clampScroll();
        m_needClear = true;
        markDirty();
        return;
    }

    const int per = gridCellsPerPage();
    const int cols = LauncherUI::gridCols();
    const int cellIdx = m_focus - page * per;
    int col = cellIdx % cols + dx;
    int row = cellIdx / cols + dy;
    int npage = page;
    if (col < 0) { col = cols - 1; npage--; }
    else if (col >= cols) { col = 0; npage++; }
    if (row < 0) { row = LauncherUI::gridRows() - 1; npage--; }
    else if (row >= LauncherUI::gridRows()) { row = 0; npage++; }
    if (npage < 0 || npage >= drawerPages()) return;  // borda: fica
    int nf = npage * per + row * cols + col;
    if (nf >= total) {
        if (dx != 0) return;  // linha incompleta da direita: nao serpenteia
        nf = total - 1;
    }
    page = npage;
    m_focus = nf;
    m_needClear = true;  // o contorno de onde o foco estava precisa sair
    markDirty();
}

void LauncherScreen::openAppActions(int entry) {
    const std::string name = LauncherUI::appEntryName(entry);
    // Identidade estavel (caminho): a lista pode ser reescaneada com o
    // dialogo aberto e o INDICE antigo passaria a apontar para outro app
    const std::string id = LauncherUI::appEntryPath(entry);
    m_dlg.buttons.clear();
    m_dlg.tickUnder = false;  // m_dlg e reaproveitado: o consentimento liga estes
    m_dlg.timeoutMs = 0;
    m_dlg.onTimeout = nullptr;
    kui::Button cancel;
    cancel.label = "Cancelar";
    cancel.style = kui::Button::Ghost;
    cancel.onTap = [] { Navigator::closeDialog(); };
    if (LauncherUI::appEntryIsSystem(entry)) {
        // apps de sistema nao saem pelo launcher (Settings > Reset repoe)
        m_dlg.title = name;
        m_dlg.body = "App de sistema";
        cancel.label = "OK";
        m_dlg.buttons.push_back(cancel);
    } else {
        m_dlg.title = "Remover " + name + "?";
        m_dlg.body = "Apaga o app e os dados";
        m_dlg.buttons.push_back(cancel);
        kui::Button rm;
        rm.label = "Remover";
        rm.style = kui::Button::Danger;
        rm.onTap = [this, id] {
            Navigator::closeDialog();
            const int idx = LauncherUI::findEntry(id);  // indice pode ter mudado
            if (idx < 0) {
                Navigator::toast("App nao encontrado", THEME_ERR);
                return;
            }
            uninstall(idx);
        };
        m_dlg.buttons.push_back(rm);
    }
    Navigator::showDialog(&m_dlg);
}

void LauncherScreen::launchEntry(int entry) {
    const uint32_t missing = LauncherUI::appEntryMissingPerms(entry);
    if (missing == 0) {
#if CONFIG_CELEROS_LAUNCHER_HOME
        rememberLaunch(entry);
#endif
        Navigator::push(AppHostScreen::instance(entry));
        return;
    }
    m_dlg.buttons.clear();
    m_dlg.title = "Permitir " + LauncherUI::appEntryName(entry) + "?";
    m_dlg.body = "Acesso a: " + AppGrants::describe(missing);
    kui::Button cancel;
    cancel.label = "Cancelar";
    cancel.style = kui::Button::Ghost;
    cancel.onTap = [] { Navigator::closeDialog(); };
    m_dlg.buttons.push_back(cancel);
    kui::Button allow;
    allow.label = "Permitir";
    const std::string grantPath = LauncherUI::appEntryPath(entry);
    const std::string grantPkg = LauncherUI::appEntryPkg(entry);
#if CONFIG_CELEROS_LAUNCHER_HOME
    allow.onTap = [this, grantPath, grantPkg, missing] {
#else
    allow.onTap = [grantPath, grantPkg, missing] {
#endif
        Navigator::closeDialog();
        // Re-resolve pelo caminho: o rescan (celerctl install) com o
        // consentimento aberto desloca os indices e o "Permitir" concedia as
        // permissoes de OUTRO app (e abria ele).
        const int idx = LauncherUI::findEntry(grantPath);
        if (idx < 0) {
            Navigator::toast("App nao encontrado", THEME_ERR);
            return;
        }
        LauncherUI::AppInfo app;
        if (!LauncherUI::copyEntry(app, idx) || app.pkg != grantPkg ||
            !LauncherUI::grantDeclared(app, missing)) {
            LauncherUI::requestRescan();
            Navigator::toast("Permissão não salva. Abra o app novamente.", THEME_WARN);
            return;
        }
#if CONFIG_CELEROS_LAUNCHER_HOME
        rememberLaunch(idx);
#endif
        Navigator::push(AppHostScreen::instance(idx));
    };
    m_dlg.buttons.push_back(allow);
    // O launcher segue atendendo "run" remoto com o dialogo aberto (o shell
    // `grant` + `run` resolve sem toque) e o pedido expira em 60 s: numa tela
    // apagada, no relogio no pulso ou no headless ninguem responde, e o
    // dialogo prendia o launcher — todo `apps run` seguinte esperava para
    // sempre (bancada 2026-10-11, 4848 parado em "Permitir 2048?")
    m_dlg.tickUnder = true;
    m_dlg.timeoutMs = 60000;
    m_dlg.onTimeout = [] {
        Navigator::closeDialog();
        Navigator::toast("Permissão não respondida", THEME_WARN);
    };
    Navigator::showDialog(&m_dlg);
}

void LauncherScreen::uninstall(int entry) {
    const std::string name = LauncherUI::appEntryName(entry);
    bool ok = LauncherUI::uninstallEntry(entry);
    LauncherUI::scanLocalApps();  // ja: a grade reflete na hora
#if CONFIG_CELEROS_LAUNCHER_HOME
    refreshHome();
#endif
    if (page >= drawerPages()) page = drawerPages() - 1;
    clampScroll();  // entrada sumida: rolagem/lista em modo lista volta pro fim
    Navigator::toast(ok ? name + " removido" : "Falha ao remover " + name, ok ? THEME_OK : THEME_ERR);
    m_needClear = true;  // a grade mudou: quadro inteiro (nao passada de cabecalho)
    markDirty();
}

bool LauncherScreen::onTouch(const kui::TouchEvent& ev) {
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_place >= 0) return placeTouch(ev);
    if (m_overview) return recentTouch(ev);
#endif
    const int tp = drawerPages();

    if (ev.type == TouchEvent::Press) {
        m_listDragging = false;
        m_pressMs = millis();
        m_pressEntry = entryAt(ev.x, ev.y);
        m_longFired = false;
#if CONFIG_CELEROS_LAUNCHER_HOME
        if (kui::canvasBuffered() && !m_needClear && !m_headerOnly) {
            m_pressRegion = pressRegion(ev.x, ev.y);
            if (m_pressRegion.w > 0) return false;
        }
#endif
        // realce do pressionado so com buffer (offscreen); no modo direto
        // cada press/release limparia a tela inteira — e o Z do touch
        // resistivo oscila ao deslizar (re-deteccoes = piscadas)
        if (kui::canvasBuffered()) m_needClear = true;
        return false;
    }
    if (ev.type == TouchEvent::Release && m_longFired) {
        m_longFired = false;  // o toque longo ja abriu o dialogo
        m_pressEntry = -1;
        if (kui::canvasBuffered()) m_needClear = true;
        return true;
    }
    if (ev.type == TouchEvent::Release) {
        m_pressEntry = -1;
        if (kui::canvasBuffered()) m_needClear = true;
#if CONFIG_CELEROS_A2DP
        if (ev.isTap() && !kui::touchState().moved && m_audioRect.contains(ev.startX, ev.startY)
            && m_audioRect.contains(ev.x, ev.y)) {
            WatchPanels::request(WatchPanels::Panel::Quick, false);
            return true;
        }
#endif
    }

    if (listMode()) {
        if (ev.type == TouchEvent::Drag) {
            if (kui::touchState().moved && ev.startY > gridHeaderH()) {
                const int oldScroll = m_scroll;
                m_scroll -= ev.y - ev.prevY;
                clampScroll();
                // O primeiro drag apaga o realce do press mesmo no limite.
                const bool changed = !m_listDragging || oldScroll != m_scroll;
                m_listDragging = true;
                return changed;
            }
            return false;
        }
        if (ev.type != TouchEvent::Release || !ev.isTap()) return ev.type == TouchEvent::Release;
        if (wifiStatusRect().contains(ev.x, ev.y)) {
            // API 52: a tela nativa de WiFi virou o app "celeros.wifi"; o
            // pedido e consumido no fim deste tick (takeLaunchRequest).
            LauncherUI::requestLaunch("celeros.wifi");
            return true;
        }
        int entry = entryAt(ev.x, ev.y);
        if (entry >= 0) launchEntry(entry);
        return entry >= 0;
    }

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (homeTouch(ev)) return true;
    if (m_atHome && ev.type == TouchEvent::Drag) return false;
#endif
    // arrasto horizontal: a pagina acompanha o dedo
    if (ev.type == TouchEvent::Drag) {
        if (kui::touchState().moved && ev.startY > gridHeaderH() && abs(ev.dx()) > abs(ev.dy())) {
            // Sem buffer offscreen (modo direto): seguir o dedo exige um
            // redraw completo POR EVENTO — dezenas de piscadas por gesto.
            // Acumula o deslocamento e troca a pagina no release (redraw
            // unico). Com buffer, o arrasto continuo segue como sempre.
            if (!kui::canvasBuffered()) {
                m_dragAccum = ev.dx();
                return false;
            }
            int dx = ev.dx();
            if (dx > UI::W) dx = UI::W;      // a capa nunca passa da largura
            if (dx < -UI::W) dx = -UI::W;
            // Sem pagina vizinha daquele lado NAO ha capa: seguir o dedo ali
            // pintava uma faixa de FUNDO no lugar da pagina atual (as colunas
            // do canto sumiam ao arrastar para fora da primeira/ultima).
            if ((page == 0 && dx > 0) || (page == tp - 1 && dx < 0)) dx = 0;
            if (dx != m_dragDx) {
                m_headerOnly = false;
                m_dragDx = dx;
                return true;
            }
        }
        return false;
    }
    if (ev.type != TouchEvent::Release) return false;

    if (!kui::canvasBuffered() && m_dragAccum != 0) {
        // flip direto pelo acumulado do arrasto (modo sem buffer)
        int dx = m_dragAccum;
        m_dragAccum = 0;
        bool fast = ev.swipe() == TouchEvent::SwipeLeft || ev.swipe() == TouchEvent::SwipeRight;
        if ((dx < -UI::W / 4 || (fast && dx < 0)) && page < tp - 1) page++;
        else if ((dx > UI::W / 4 || (fast && dx > 0)) && page > 0) page--;
        m_needClear = true;
        return true;
    }
    if (m_dragDx != 0 || ev.swipe() == TouchEvent::SwipeLeft || ev.swipe() == TouchEvent::SwipeRight) {
        int dx = ev.dx();
        bool fast = ev.swipe() == TouchEvent::SwipeLeft || ev.swipe() == TouchEvent::SwipeRight;
        if ((dx < -UI::W / 4 || (fast && dx < 0)) && page < tp - 1) page++;
        else if ((dx > UI::W / 4 || (fast && dx > 0)) && page > 0) page--;
        m_dragDx = 0;
        return true;
    }

    // Um arrasto que voltou ao ponto inicial nao e um toque no icone.
    if (kui::touchState().moved || !ev.isTap()) return false;

    if (wifiStatusRect().contains(ev.x, ev.y)) {
        // API 52: a tela nativa de WiFi virou o app "celeros.wifi"; o pedido
        // e consumido no fim deste tick (takeLaunchRequest).
        LauncherUI::requestLaunch("celeros.wifi");
        return true;
    }

    const int entry = entryAt(ev.x, ev.y);
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (entry >= 0) chooseEntry(entry);
#else
    if (entry >= 0) launchEntry(entry);
#endif
    return entry >= 0;
}

void LauncherScreen::onTick(uint32_t dtMs) {
    // rescan pedido com o launcher OCIOSO no topo (celerctl apps install,
    // shell rescan/run): antes so o onEnter ou um launch consumiam o pedido,
    // e o app instalado so aparecia na grade depois de reiniciar — o
    // waitEntry do "run" esperava um scan que nunca vinha
    if (LauncherUI::needsRescan) {
        LauncherUI::scanLocalApps();
#if CONFIG_CELEROS_LAUNCHER_HOME
        refreshHome();
        m_focus = -1;
        if (touchState().down) m_longFired = true;
#endif
        if (page >= drawerPages()) page = drawerPages() - 1;
        if (page < 0) page = 0;
        clampScroll();  // apps a menos: rolagem antiga apontava alem do fim
        m_needClear = true;  // grade mudou: quadro inteiro
        markDirty();
    }

#if CONFIG_CELEROS_LAUNCHER_HOME
    // O callback do teclado ja voltou. Liberar so fora do proprio onResult.
    m_keyboard.reset();
    if (!m_confirmPath.empty()) {
        const int index = LauncherUI::findEntry(m_confirmPath);
        m_confirmPath.clear();
        if (index >= 0 && index < LauncherUI::gridTotalEntries() && !LauncherUI::appEntryIsSystem(index)) {
            openAppActions(index);
            return;
        }
    }
#endif
    // "run" do shell (celerctl shell "run <app>")
    std::string req;
    if (LauncherUI::takeLaunchRequest(req)) {
        if (LauncherUI::needsRescan) {
            LauncherUI::scanLocalApps();
        }
        int idx = LauncherUI::findEntry(req);
        if (idx >= 0) {
            // pedido novo vence o consentimento pendente (de outro app ou do
            // mesmo, ja concedido pelo shell `grant`): o launchEntry reabre o
            // dialogo se este ainda precisar dele
            if (Navigator::dialogOpen()) Navigator::closeDialog();
            launchEntry(idx);  // run remoto/autostart tambem pede consentimento
            return;
        }
        Navigator::toast("App não encontrado: " + req, THEME_ERR);
    }

    // gamepad (API 61): foco/nav antes da maquina de toque — o dedo na tela
    // ou dialogo aberto suspendem (padNav cuida das bordas para nao vazar)
    padNav();

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_overview || m_place >= 0 || m_pickSlot >= 0) return;
    const auto& finger = touchState();
    if (m_atHome && finger.down && !finger.moved && !m_longFired && !Navigator::dialogOpen() &&
        finger.startY >= gridHeaderH() && homeSlotAt(finger.startX, finger.startY) < 0 &&
        millis() - m_pressMs >= 600) {
        m_longFired = true;
        homeOptions();
        return;
    }
#endif
    // pressionar e segurar (600 ms, sem arrastar) num app: acoes do app
    const kui::TouchState& ts = kui::touchState();
    // A grade pode ter encolhido (rescan com o dedo na tela): o indice do
    // press deixa de existir e os appEntry*/openAppActions leriam fora da
    // lista (string de memoria alheia).
    if (m_pressEntry >= LauncherUI::gridTotalEntries()) m_pressEntry = -1;
    if (m_pressEntry >= 0 && !m_longFired) {
        if (!ts.down || ts.moved || m_dragDx != 0) {
            if (!ts.down) m_pressEntry = -1;
        } else if (millis() - m_pressMs >= 600) {
            m_longFired = true;
            // m_dlg e o MESMO objeto que o Navigator pode estar mostrando
            // (consentimento pendente): abre-las por cima trocava o dialogo
            // vivo (botoes/onTimeout do outro) por "Remover app?"
            if (!kui::Navigator::dialogOpen()) {
#if CONFIG_CELEROS_LAUNCHER_HOME
                if (m_atHome) {
                    // Soltar parado abre o menu. Arrastar mostra o destino
                    // antes de gravar e nao dispara o gesto vertical da tela.
                    m_place = m_pressEntry;
                    m_focus = -1;
                    m_needClear = true;
                    markDirty();
                } else shortcutActions(m_pressEntry);
#else
                openAppActions(m_pressEntry);
#endif
            }
        }
    }

#if CONFIG_CELEROS_LAUNCHER_HOME
    if (!m_atHome) return;  // a busca substitui a barra de status
#endif
    // relogio/rede mudam no maximo por segundo: sem formatar string a cada 5 ms
    m_pollAccumMs += dtMs;
    if (m_pollAccumMs < 250) return;
    m_pollAccumMs = 0;
    std::string clock = TimeManager::getFormattedTime();
    bool wifi = WebManager::isWifiConnected();
    bool wired = WebManager::isWired();
    int unread = Notifications::unread();
#if CONFIG_CELEROS_A2DP
    if (m_audio.refresh()) markHeaderDirty();
#endif
    if (clock != lastClock || wifi != lastWifi || wired != lastWired || unread != lastUnread ||
        (wideBattery() && (BoardIO::batteryPct() != lastBattery || BoardIO::chargeState() != lastCharge))) {
        lastClock = clock;
        lastWifi = wifi;
        lastWired = wired;
        lastUnread = unread;
        markHeaderDirty();
    }
}

// Suja SO a faixa do cabecalho: a pagina nao mudou, so o HH:MM / rede /
// ponto de nao-lidas. Se ja havia sujeira de composicao (m_needClear de
// onResume/entrada, arrasto em curso, foco de gamepad), o quadro continua
// inteiro — a flag so vale quando NADA mais mudou.
void LauncherScreen::markHeaderDirty() {
#if CONFIG_CELEROS_LAUNCHER_HOME
    if (m_pressRegion.w > 0) m_needClear = true;
#endif
    if (m_needClear || m_dragDx != 0) {
        markDirty();
        return;
    }
    m_headerOnly = true;
    markDirty();
}

// ============================================================ App host =====

namespace {
AppHostScreen* s_appHost[50] = {};
}

AppHostScreen* AppHostScreen::instance(int appIndex) {
    if (appIndex < 0 || appIndex >= 50) return nullptr;
    if (s_appHost[appIndex] == nullptr) {
        // nothrow: sem excecoes um new que falha aborta o aparelho (mesmo
        // padrao dos teclados/ConnJob); push(nullptr) e no-op seguro
        s_appHost[appIndex] = new (std::nothrow) AppHostScreen(appIndex);
    }
    return s_appHost[appIndex];
}

AppHostScreen::AppHostScreen(int appIndex) : m_appIndex(appIndex) {}

void AppHostScreen::draw(kui::Canvas& c) {
    if (c.mode() == kui::Canvas::Direct) c.fill(THEME_BG);
    c.text("Carregando app...", c.width() / 2, c.height() / 2, UI::font(2), THEME_TEXT_DIM, MC_DATUM);
}

void AppHostScreen::onEnter() {
    // App em task propria AINDA rodando (painel de borda/alerta empilhado por
    // cima e saiu): nao zera m_started — o onTick relancaria uma SEGUNDA
    // instancia por cima da primeira. Reset so quando nada esta rodando.
    if (!AppRunner::running()) m_started = false;
}

bool AppHostScreen::suppressRedraw() const {
    // app em task propria (CELEROS_APP_TASK): enquanto roda, o app e dono do
    // vidro — a UI nao pode pintar frame/toasts por cima
    return m_started && AppRunner::running();
}

void AppHostScreen::onTick(uint32_t) {
#ifdef CELEROS_APP_TASK
    if (m_started) {
        if (AppRunner::running()) return;
        // a task do app terminou: retoma input, mesma sequencia de saida do
        // caminho sincrono
        kui::Navigator::setInputSuspended(false);
        finishApp();
        return;
    }
    m_started = true;
    if (LauncherUI::launchAppAsync(m_appIndex)) return;  // roda na celerapp
    // sem suporte ou task nao criada: caminho sincrono classico
#endif
    LauncherUI::launchApp(m_appIndex);
    finishApp();
}

void AppHostScreen::finishApp() {
    // O toque que fechou o app (X do canto, botao do proprio app, erro) morre
    // aqui: sem isso o release vira tap no launcher — e o WiFi mora no mesmo
    // canto do X.
    TouchPump::quarantine(300);
    // o host sai da pilha sem derrubar o que veio por cima
    if (Navigator::top() == this) Navigator::home();
    else Navigator::remove(this);
}

