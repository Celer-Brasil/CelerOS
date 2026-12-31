#include "Screens.h"
#include "LauncherUI.h"
#include "WatchPanels.h"
#include "../Display/Icon.h"
#include "../Kernel/TimeManager.h"
#include "../Utils/CelerSettings.h"
#include <new>

using namespace kui;

namespace {
constexpr int search = 8, drawer = 9, recents = 10, options = 11;

const std::string& appKey(int entry) {
    const auto& pkg = LauncherUI::appEntryPkg(entry);
    return pkg.empty() ? LauncherUI::appEntryPath(entry) : pkg;
}

using Metrics = UI::DisplayMetrics;
UI::HomeLayout<Rect> layout() { return {UI::metrics}; }
int margin() { return UI::metrics.margin(); }
Rect homeRect(int slot) { return layout().slot(slot); }
Rect drawerButton(bool right) {
    const int w = std::min(UI::W / 3, UI::metrics.dp(210)), h = UI::metrics.footer;
    return {right ? UI::W - w : 0, UI::H - h, w, h};
}

int preference(const char* key, int fallback) {
    const std::string v = CelerSettings::get(key);
    return v.size() == 1 && v[0] >= '0' && v[0] <= '2' ? v[0] - '0' : fallback;
}

void addButton(Dialog& d, const char* label, Button::Style style, std::function<void()> action) {
    Button b;
    b.label = label;
    b.style = style;
    b.onTap = std::move(action);
    d.buttons.push_back(std::move(b));
}

void beginActions(Dialog& d, const std::string& title, const char* body) {
    d.buttons.clear();
    d.tickUnder = false;
    d.timeoutMs = 0;
    d.onTimeout = nullptr;
    d.title = title;
    d.body = body;
    addButton(d, "Voltar", Button::Ghost, [] { Navigator::closeDialog(); });
}
}  // namespace

void LauncherScreen::refreshHome() {
    // Uma nova varredura pode ter mudado o app sob o dedo.
    m_place = m_drop = -1;
    if (!m_loaded) {
        m_loaded = true;
        UI::metrics.configure(Metrics::Scale(preference("ui_scale", Metrics::Normal)),
                              Metrics::Labels(preference("ui_labels", Metrics::Auto)));
        m_atHome = m_startHome = CelerSettings::get("home_grid") != "1";
        m_home.loadPins(CelerSettings::get);
    }
    m_home.refresh(LauncherUI::gridTotalEntries(), appKey, LauncherUI::appEntryName);
    if (m_overview && m_focus >= m_home.recentCount) m_focus = -1;
}

void LauncherScreen::showView(bool home, const std::string& query) {
    if (home) m_pickSlot = -1;
    m_place = m_drop = -1;
    m_overview = false;
    m_pressRegion = {};
    m_atHome = home;
    m_home.query = query;
    refreshHome();
    page = 0;
    m_dragDx = m_dragPushed = m_dragAccum = 0;
    m_focus = m_pressEntry = -1;
    m_headerOnly = false;
    m_needClear = true;
    markDirty();
}

void LauncherScreen::rememberLaunch(int entry) {
    if (entry < LauncherUI::gridTotalEntries()) m_home.remember(appKey(entry), TimeManager::getFormattedTime());
    if (m_startHome || !m_home.query.empty() || m_atHome) showView(m_startHome);
}

void LauncherScreen::drawHome(Canvas& c) {
    const Rect row = layout().row(1);
    if (m_place >= 0 && c.partial()) {
        c.fillRect({row.x, row.y - layout().headingH(), row.w, layout().headingH()}, THEME_BG);
    }
    const int pad = UI::metrics.gap();
    const auto font = UI::metrics.wide ? type::body() : type::caption();
    const int recent = m_home.recentCount;
    const auto heading = font;
    if (recent) c.text("Recentes", row.x + pad, layout().heading(0), heading, THEME_TEXT, ML_DATUM);
    if (recent < 4 && m_home.cells[recent] >= 0) {
        const int x = homeRect(recent).x;
        if (recent) c.fillRect({x, UI::metrics.header + pad, 1, layout().sectionH() - pad}, THEME_STROKE);
        c.text("Sugestões", x + pad, layout().heading(0), heading, THEME_TEXT, ML_DATUM);
    }
    c.text("Favoritos", row.x + pad, layout().heading(1), type::body(), THEME_TEXT, ML_DATUM);
    const bool placing = m_place >= 0;
    const char* hint = "Segure e arraste";
    if (placing) {
        if (!m_longFired) hint = "Toque para substituir";
        else if (m_drop < 0) hint = "Arraste para cá";
        else if (m_home.pinSlot(m_place) >= 0) hint = m_home.cells[4+m_drop] < 0 ? "Solte para mover" : "Solte para trocar";
        else hint = m_home.cells[4+m_drop] < 0 ? "Solte para fixar" : "Solte para substituir";
    }
    c.text(hint, row.x + row.w - pad, layout().heading(1), type::caption(), placing ? THEME_ACCENT : THEME_TEXT_DIM, MR_DATUM);
    c.fillRoundRect(row, UI::sy(18), THEME_CARD);

    for (int i = 0; i <= options; ++i) {
        const Rect r = homeRect(i);
        if (placing && i == search) {
            const Rect cancel = homeRect(options);
            const int cy = r.y + r.h/2;
            const int width = std::max(UI::metrics.target, c.textWidth("Cancelar", font) + 4*pad);
            const int x = cancel.x + cancel.w - width;
            const auto& name = LauncherUI::appEntryName(m_place);
            c.text(c.ellipsize(name, font, x - r.x - 2*pad), r.x + pad, cy, font, THEME_TEXT, ML_DATUM);
            c.fillRoundRect({x, r.y, width, r.h}, r.h/2, THEME_RAISED);
            c.text("Cancelar", x + width/2, cy, font, THEME_ACCENT, MC_DATUM);
            break;
        }
        if (!c.visible(r)) continue;
        const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        const int radius = i < search ? UI::sy(16) : r.h / 2;
        if (placing && i >= 4) {
            if (i == 4 + m_drop && m_drop >= 0) c.fillRoundRect(r, radius, THEME_ACCENT_D);
            c.drawRoundRect(r, radius, i == 4 + m_drop || i == m_focus ? THEME_ACCENT : THEME_STROKE);
        } else if (i >= search || isPressed(r))
            c.fillRoundRect(r, radius, isPressed(r) ? THEME_ACCENT_D : i == drawer ? THEME_ACCENT : THEME_RAISED);
        if (i == m_focus) c.drawRoundRect(r, radius, i == drawer ? THEME_TEXT : THEME_ACCENT);

        if (i == options) {
            for (int k = -1; k <= 1; ++k) c.fillCircle(cx + k * pad, cy, UI::sy(2), THEME_TEXT);
        } else if (i >= search && !UI::metrics.wide) {
            const char* text = i == drawer ? "Apps" : i == search ? "Buscar" : "Recentes";
            c.text(text, cx, cy, font, i == drawer ? THEME_ON_ACCENT : THEME_TEXT, MC_DATUM);
        } else if (i == recents) {
            const int u = UI::sy(2);
            const int x = cx - c.textWidth("Recentes", font) / 2 - 2*pad;
            c.drawRoundRect({x - 4*u, cy - 3*u, 6*u, 8*u}, u, THEME_ACCENT);
            c.drawRoundRect({x, cy - 5*u, 6*u, 8*u}, u, THEME_ACCENT);
            c.text("Recentes", cx + 2*pad, cy, font, THEME_TEXT, MC_DATUM);
        } else if (i == search || i == drawer) {
            const auto f = font;
            const char* text = i == drawer ? "Todos os apps" : "Buscar";
            const int x = cx - c.textWidth(text, f) / 2 - pad * 2;
            const int u = UI::sy(2);
            if (i == search) {
                c.fillArc(x, cy - u, u * 3, u * 4, 0, 360, THEME_ACCENT);
                for (int k = 0; k < u; ++k)
                    c.drawLine(x + 2*u + k, cy + u, x + 6*u + k, cy + 5*u, THEME_ACCENT);
            } else {
                for (int j = -1; j <= 1; ++j)
                    for (int k = -1; k <= 1; ++k)
                        c.fillCircle(x + j * 3*u, cy + k * 3*u, u, THEME_ON_ACCENT);
            }
            c.text(text, cx + 2*pad, cy, f, i == drawer ? THEME_ON_ACCENT : THEME_TEXT, MC_DATUM);
        } else {
            const int entry = i < 4 ? m_home.cells[i] : m_home.preview(i - 4, m_place, m_drop);
            if (entry < 0) {
                if (i >= 4) {
                    c.fillCircle(cx, cy, UI::sy(16), THEME_RAISED);
                    c.fillRect({cx - pad, cy - 1, 2 * pad, 3}, THEME_ACCENT);
                    c.fillRect({cx - 1, cy - pad, 3, 2 * pad}, THEME_ACCENT);
                }
                continue;
            }
            const auto& icon = LauncherUI::appEntryIcon(entry);
            const auto& name = LauncherUI::appEntryName(entry);
            const auto label = UI::metrics.bigLabels ? type::body() : type::caption();
            const int gap = std::min(pad, 7);
            const int y = cy - (Icon::SIZE + gap + c.fontHeight(label)) / 2;
            if (!icon.empty() && Icon::available(icon.c_str())) c.drawIcon(icon.c_str(), cx - Icon::SIZE/2, y);
            else c.drawAppTile(name.c_str(), cx - Icon::SIZE/2, y);
            c.text(c.ellipsize(name, label, r.w - pad), cx, y + Icon::SIZE + gap, label, THEME_TEXT, TC_DATUM);
        }
    }
}

void LauncherScreen::drawDrawerHeader(Canvas& c) {
    const auto& m = UI::metrics;
    const Rect box = layout().search();
    const int y = m.header / 2;
    const auto f = m.wide ? type::body() : type::caption();
    const bool empty = m_home.query.empty();
    c.fillRoundRect(box, box.h / 2, isPressed(box) ? THEME_ACCENT_D : THEME_RAISED);
    const int u = std::clamp(m.dp(3), 2, 4), x = box.x + box.h/2;
    c.fillArc(x, y-u, u*3, u*4, 0, 360, THEME_ACCENT);
    for (int i = 0; i < u; ++i) c.drawLine(x + 2*u+i, y+u, x + 6*u+i, y+5*u, THEME_ACCENT);
    c.text(c.ellipsize(empty ? "Buscar apps" : m_home.query, f, box.w - box.h - m.target),
           box.x + box.h, y, f, empty ? THEME_TEXT_DIM : THEME_TEXT, ML_DATUM);
    if (!empty) {
        const int cx = box.x + box.w - m.target/2, d = m.target/7;
        for (int i = 0; i < 2; ++i) {
            c.drawLine(cx-d+i, y-d, cx+d+i, y+d, THEME_TEXT);
            c.drawLine(cx-d+i, y+d, cx+d+i, y-d, THEME_TEXT);
        }
    }
    const auto title = m.wide ? type::title() : type::body();
    const int room = box.x - margin() - m.gap();
    const char* heading = m_pickSlot >= 0 ? "Fixar" : c.textWidth("Aplicativos", title) <= room ? "Aplicativos" : "Apps";
    c.text(heading, margin(), y, title, m_pickSlot >= 0 ? THEME_ACCENT : THEME_TEXT, ML_DATUM);
    char count[32];
    if (empty) snprintf(count, sizeof(count), "%d apps", drawerCount());
    else snprintf(count, sizeof(count), "%d de %d", drawerCount(), LauncherUI::gridTotalEntries());
    c.text(count, UI::W - margin(), y, f, THEME_TEXT_DIM, MR_DATUM);
}

void LauncherScreen::drawDrawerBar(Canvas& c) {
    const auto f = UI::metrics.wide ? type::body() : type::caption();
    for (bool right : {false, true}) {
        const Rect r = drawerButton(right);
        if (m_pickSlot >= 0 && right) {
            char target[24];
            snprintf(target, sizeof(target), "Favorito %d", m_pickSlot + 1);
            c.text(target, r.x + r.w/2, r.y + r.h/2, f, THEME_TEXT_DIM, MC_DATUM);
            continue;
        }
        c.text(m_pickSlot >= 0 ? "Cancelar" : right ? "Recentes" : "Início", r.x + r.w/2, r.y + r.h/2,
               f, isPressed(r) ? THEME_TEXT : THEME_ACCENT, MC_DATUM);
    }
    if (drawerCount() == 0) {
        c.text(m_home.query.empty() ? "Nenhum app instalado" : "Nenhum app encontrado",
               UI::cx(), UI::cy(), type::body(), THEME_TEXT_DIM, MC_DATUM);
    }
}

int LauncherScreen::homeSlotAt(int x, int y) const {
    for (int i = 0; i <= options; ++i) if (homeRect(i).contains(x, y)) return i;
    return -1;
}

Rect LauncherScreen::pressRegion(int x, int y) const {
    if (m_atHome) {
        const int slot = homeSlotAt(x, y);
        return slot < 0 ? Rect{} : homeRect(slot);
    }
    const int per = LauncherUI::gridRows() * LauncherUI::gridCols();
    const int end = std::min(drawerCount(), (page + 1) * per);
    for (int i = page * per; i < end; ++i) {
        const Rect r = cellRect(i);
        if (r.contains(x, y)) return r;
    }
    return {};
}

void LauncherScreen::activateHome(int slot) {
    if (m_place >= 0) {
        if (slot >= 4 && slot < 8) saveFavorite(slot - 4, m_place);
        else showView(true);
    } else if (m_overview) {
        if (slot >= 0 && slot < m_home.recentCount) launchEntry(m_home.cells[slot]);
    } else if (slot == options) homeOptions();
    else if (slot == search) openSearch();
    else if (slot == drawer) showView(false);
    else if (slot == recents) showRecents();
    else if (m_home.cells[slot] >= 0) launchEntry(m_home.cells[slot]);
    else if (slot >= 4) {
        showView(false);
        m_pickSlot = slot - 4;
    }
}

void LauncherScreen::homeDirection(int dx, int dy) {
    int next = m_focus;
    if (m_place >= 0) {
        next = next < 4 ? 4 : std::clamp(next + dx, 4, 7);
    } else if (m_overview) {
        if (!m_home.recentCount) return;
        next = next < 0 ? 0 : std::clamp(next + dx + dy * (UI::metrics.wide ? 1 : 2), 0, m_home.recentCount - 1);
    } else if (next < 0) next = m_home.cells[0] >= 0 ? 0 : 4;
    else if (next >= search) {
        if (dy < 0) next = 4 + next - search;
        else next = std::clamp(next + dx, search, options);
    } else if (dy > 0 && next >= 4) next = search + next - 4;
    else {
        next = std::clamp(next / 4 + dy, 0, 1) * 4 + std::clamp(next % 4 + dx, 0, 3);
        if (next < 4 && m_home.cells[next] < 0) return;
    }
    if (next == m_focus) return;
    m_focus = next;
    m_needClear = true;
    markDirty();
}

bool LauncherScreen::homeTouch(const TouchEvent& ev) {
    if (ev.type != TouchEvent::Release) return false;
    // Como num tablet Android: arrastar para baixo na barra de status (ou no
    // restante do Inicio) abre a bandeja; para cima abre a gaveta de apps. A
    // borda inferior em si segue o mesmo gesto do restante da tela (segurar
    // depois de subir = Recentes, no hook de gestos).
    if (m_atHome && ev.swipe() == TouchEvent::SwipeDown) {
        WatchPanels::request(WatchPanels::Panel::Notifications, false);
        return true;
    }
    if (ev.startY >= UI::metrics.header && ((m_atHome && ev.swipe() == TouchEvent::SwipeUp) ||
                                    (!m_atHome && ev.swipe() == TouchEvent::SwipeDown))) {
        showView(!m_atHome);
        return true;
    }
    if (!ev.isTap() || touchState().moved) return m_atHome;
    if (m_atHome) {
        if (ev.startY < UI::metrics.header) return false;  // rede e audio
        const int slot = homeSlotAt(ev.startX, ev.startY);
        if (slot >= 0 && slot == homeSlotAt(ev.x, ev.y)) activateHome(slot);
        return true;
    }
    if (ev.startY < UI::metrics.header) {
        const Rect box = layout().search();
        if (box.contains(ev.startX, ev.startY) && box.contains(ev.x, ev.y)) {
            const int clearX = box.x + box.w - UI::metrics.target;
            if (!m_home.query.empty() && ev.startX >= clearX && ev.x >= clearX) showView(false);
            else openSearch();
        }
        return true;
    }
    for (bool right : {false, true}) {
        const Rect r = drawerButton(right);
        if (!r.contains(ev.startX, ev.startY) || !r.contains(ev.x, ev.y)) continue;
        if (!right) showView(true);
        else if (m_pickSlot < 0) showRecents();
        return true;
    }
    return false;
}

void LauncherScreen::openSearch() {
    m_keyboard.reset(new (std::nothrow) KeyboardScreen("Buscar apps", m_home.query, 32));
    if (!m_keyboard) {
        Navigator::toast("Memória insuficiente", THEME_WARN);
        return;
    }
    m_keyboard->onResult = [this](const std::string& text, bool ok) {
        Navigator::pop();
        if (ok) showView(false, text);
    };
    Navigator::push(m_keyboard.get());
}

namespace {
// O launcher e a raiz permanente do Navigator. O painel so escreve quando
// a escolha muda e aplica o valor depois de a NVS confirmar a gravacao.
class AppearanceScreen final : public Screen {
public:
    explicit AppearanceScreen(bool& startHome) : m_startHome(startHome) {}

    void draw(Canvas& c) override {
        const auto& m = UI::metrics;
        const UI::AppearanceLayout<Rect> g{m};
        if (c.mode() == Canvas::Direct) c.fill(THEME_BG);
        const auto font = m.wide ? type::body() : type::caption();
        const auto done = g.done();
        c.text("Tela inicial", margin(), g.top()/2, m.wide ? type::title() : type::body(), THEME_TEXT, ML_DATUM);
        c.fillRoundRect(done, done.h/2, isPressed(done) ? THEME_ACCENT_D : THEME_RAISED);
        c.text("Pronto", done.x + done.w/2, g.top()/2, font, THEME_ACCENT, MC_DATUM);

        char info[64];
        snprintf(info, sizeof(info), "%d × %d", m.columns, m.rows);
        if (m.wide) {
            const Rect card{margin(), g.top(), g.left() - 2*margin(), g.rows*g.rowH() - 5};
            const int cx = card.x + card.w/2, cy = card.y + card.h*2/5;
            c.fillRoundRect(card, m.dp(24), THEME_CARD);
            c.text("Gaveta de apps", cx, card.y + card.h/10, font, THEME_TEXT_DIM, MC_DATUM);
            const int step = std::min((card.w - 20) / m.columns, card.h * 2 / (5*m.rows));
            for (int i = 0; i < m.rows * m.columns; ++i) {
                const int x = cx + (2*(i % m.columns) + 1 - m.columns)*step/2;
                const int y = cy + (2*(i / m.columns) + 1 - m.rows)*step/2;
                c.fillRoundRect({x-step/4, y-step/4, step/2, step/2}, step/7,
                                i == 0 ? THEME_ACCENT : THEME_STROKE);
            }
            c.text(info, cx, card.y + card.h*7/10, type::title(), THEME_TEXT, MC_DATUM);
            snprintf(info, sizeof(info), "%d,%d\"  ·  %d × %d px  ·  %d ppi",
                     m.diagonal100 / 100, m.diagonal100 / 10 % 10, m.w, m.h, m.ppi);
            c.text(info, cx, card.y + card.h*83/100, type::caption(), THEME_TEXT_DIM, MC_DATUM);
            snprintf(info, sizeof(info), "%d × %d dp", m.widthDp, m.heightDp);
            c.text(info, cx, card.y + card.h*91/100, type::caption(), THEME_TEXT_DIM, MC_DATUM);
        } else {
            c.text(info, UI::cx(), g.top()/2, type::body(), THEME_ACCENT, MC_DATUM);
        }
        static const char* const titles[] = {"Tamanho da interface", "Texto dos apps na grade",
                                             "Ao iniciar e sair de um app"};
        static const char* const choices[][3] = {{"Compacto", "Padrão", "Grande"},
            {"Auto", "Menor", "Maior"}, {"Favoritos", "Grade"}};
        for (int i = 0; i < g.rows; ++i) {
            const int top = g.top() + i*g.rowH();
            c.text(titles[i], g.left() + 4, (top + g.choice(i,0).y)/2, font, THEME_TEXT, ML_DATUM);
            for (int j = 0; j < (i < 2 ? 3 : 2); ++j) {
                const Rect r = g.choice(i, j);
                const bool active = current(i) == j;
                c.fillRoundRect(r, r.h/2, isPressed(r) ? THEME_ACCENT_D : active ? THEME_ACCENT : THEME_RAISED);
                const auto f = i == 1 && j == 2 ? type::body() : i == 1 && j == 1 ? type::caption() : font;
                c.text(choices[i][j], r.x + r.w/2, r.y + r.h/2, f,
                       active && !isPressed(r) ? THEME_ON_ACCENT : THEME_TEXT, MC_DATUM);
            }
        }
    }

    bool onTouch(const TouchEvent& ev) override {
        if (!ev.isTap() || touchState().moved) return false;
        const UI::AppearanceLayout<Rect> g{UI::metrics};
        const auto tap = [&](Rect r) { return r.contains(ev.startX,ev.startY) && r.contains(ev.x,ev.y); };
        if (tap(g.done())) {
            Navigator::pop();
            return true;
        }
        static const char* const keys[] = {"ui_scale","ui_labels","home_grid"};
        for (int i = 0; i < g.rows; ++i) {
            for (int j = 0; j < (i < 2 ? 3 : 2); ++j) {
                if (!tap(g.choice(i,j)) || current(i) == j) continue;
                const char value[] = {char('0'+j), 0};
                if (!CelerSettings::set(keys[i], value)) {
                    Navigator::toast("Falha ao salvar", THEME_ERR);
                    return true;
                }
                auto& m = UI::metrics;
                if (i == 0) m.configure(Metrics::Scale(j), m.labels);
                if (i == 1) m.configure(m.scale, Metrics::Labels(j));
                if (i == 2) m_startHome = j == 0;
                return true;
            }
        }
        return false;
    }

private:
    bool& m_startHome;
    int current(int i) const {
        if (i == 0) return UI::metrics.scale;
        if (i == 1) return UI::metrics.labels;
        return !m_startHome;
    }
};
}  // namespace

void LauncherScreen::homeOptions() {
    static AppearanceScreen appearance(m_startHome);
    m_focus = m_pressEntry = -1;
    Navigator::push(&appearance);
}

void LauncherScreen::shortcutActions(int entry) {
    const bool pinned = m_home.pinSlot(entry) >= 0;
    const std::string path = LauncherUI::appEntryPath(entry);
    beginActions(m_dlg, LauncherUI::appEntryName(entry), pinned ? "Tirar dos favoritos?" : "Adicionar aos favoritos?");
    addButton(m_dlg, pinned ? "Tirar" : "Fixar", Button::Primary, [this, path] {
        Navigator::closeDialog();
        const int i = LauncherUI::findEntry(path);
        if (i >= 0 && i < LauncherUI::gridTotalEntries()) togglePin(i);
    });
    if (!LauncherUI::appEntryIsSystem(entry)) {
        // Abrir a confirmacao no proximo tick, fora do callback deste botao.
        addButton(m_dlg, "Remover", Button::Danger, [this, path] {
            Navigator::closeDialog();
            m_confirmPath = path;
        });
    }
    Navigator::showDialog(&m_dlg);
}

void LauncherScreen::togglePin(int entry) {
    int slot = m_home.pinSlot(entry);
    const bool remove = slot >= 0;
    if (!remove) slot = m_home.pinSlot(-1);
    if (slot < 0) {
        showView(true);
        m_longFired = false;
        m_place = entry;
        return;
    }
    saveFavorite(slot, remove ? -1 : entry);
}

void LauncherScreen::chooseEntry(int entry) {
    if (m_pickSlot >= 0) saveFavorite(m_pickSlot, entry);
    else launchEntry(entry);
}

void LauncherScreen::saveFavorite(int slot, int entry) {
    const bool moved = entry >= 0 && m_home.pinSlot(entry) >= 0;
    const bool same = m_home.cells[4 + slot] == entry;
    const bool ok = same || m_home.savePin(slot, entry < 0 ? "-" : appKey(entry), CelerSettings::set);
    showView(true);
    if (!ok) {
        Navigator::toast("Falha ao salvar favorito", THEME_ERR);
    } else if (!same) {
        Navigator::toast(entry < 0 ? "Atalho retirado" : moved ? "Favoritos reorganizados" : "Adicionado aos favoritos");
    }
}

bool LauncherScreen::placeTouch(const TouchEvent& ev) {
    const int slot = homeSlotAt(ev.x, ev.y);
    const int target = slot >= 4 && slot < 8 ? slot - 4 : -1;
    if (!m_longFired) {
        // Fixar com a fileira cheia: aguardar um toque explicito no destino.
        if (ev.type == TouchEvent::Release) {
            if (ev.isTap() && !touchState().moved && homeSlotAt(ev.startX, ev.startY) == slot)
                activateHome(slot);
            else showView(true);
        }
        return ev.type != TouchEvent::Drag;
    }
    if (ev.type == TouchEvent::Drag) {
        if (!touchState().moved || target == m_drop) return false;
        m_drop = target;
        // A previa muda apenas ao cruzar uma vaga, sem escrever na NVS.
        if (canvasBuffered() && !m_needClear && !m_headerOnly) {
            const Rect row = layout().row(1);
            m_pressRegion = {row.x, row.y - layout().headingH(), row.w, row.h + layout().headingH()};
        } else m_needClear = true;
        return true;
    }
    const int entry = m_place;
    m_longFired = false;
    m_pressEntry = -1;
    if (ev.type == TouchEvent::Release && touchState().moved && target >= 0) {
        saveFavorite(target, entry);
    } else {
        showView(true);
        if (ev.type == TouchEvent::Release && !touchState().moved) shortcutActions(entry);
    }
    return true;
}

void LauncherScreen::showRecents() {
    showView(true);
    m_overview = true;
}

void LauncherScreen::drawRecents(Canvas& c) {
    const launcher::RecentLayout<Rect> layout{UI::metrics};
    const int n = m_home.recentCount;
    const auto font = layout.wide() ? type::body() : type::caption();
    auto button = [&](Rect r, const char* label) {
        if (!c.visible(r)) return;
        c.fillRoundRect(r, r.h/2, isPressed(r) ? THEME_ACCENT_D : THEME_RAISED);
        c.text(label, r.x + r.w/2, r.y + r.h/2, font, THEME_ACCENT, MC_DATUM);
    };
    if (!c.partial()) {
        c.text("Recentes", margin(), layout.clear().y + layout.clear().h/2, type::title(), THEME_TEXT, ML_DATUM);
        if (!n) {
            c.text("Nenhum app recente", UI::cx(), UI::cy(), type::body(), THEME_TEXT_DIM, MC_DATUM);
        } else {
            c.text("Toque para reabrir ou deslize para cima para tirar", UI::cx(), layout.home().y - 18,
                   type::caption(), THEME_TEXT_DIM, MC_DATUM);
        }
        c.fillRoundRect({UI::cx() - UI::sy(32), UI::H - UI::sy(6), UI::sy(64), UI::sy(3)}, UI::sy(2), THEME_TEXT_DIM);
    }
    if (n) button(layout.clear(), "Limpar tudo");
    button(layout.home(), "Início");
    for (int i = 0; i < n; ++i) {
        const Rect r = layout.card(i, n);
        if (!c.visible(r)) continue;
        const int entry = m_home.cells[i];
        const auto& name = LauncherUI::appEntryName(entry);
        const auto& icon = LauncherUI::appEntryIcon(entry);
        const auto& time = m_home.recent[m_home.visible[i]].time;
        const int cx = r.x + r.w / 2, y = r.y + (layout.wide() ? r.h/6 : 6);
        c.fillRoundRect(r, UI::sy(16), isPressed(r) ? THEME_ACCENT_D : THEME_CARD);
        if (m_focus == i) c.drawRoundRect(r, UI::sy(16), THEME_ACCENT);
        const Rect close = layout.dismiss(r);
        const int x0 = close.x + close.w/2, y0 = close.y + close.h/2, d = UI::sy(4);
        c.fillCircle(x0, y0, UI::sy(11), THEME_RAISED);
        for (int j = 0; j < 2; ++j) {
            c.drawLine(x0-d+j, y0-d, x0+d+j, y0+d, THEME_TEXT);
            c.drawLine(x0-d+j, y0+d, x0+d+j, y0-d, THEME_TEXT);
        }
        if (!icon.empty() && Icon::available(icon.c_str())) c.drawIcon(icon.c_str(), cx - Icon::SIZE/2, y);
        else c.drawAppTile(name.c_str(), cx - Icon::SIZE/2, y);
        const int labelY = y + Icon::SIZE + (layout.wide() ? UI::metrics.dp(24) : 4);
        const auto label = UI::metrics.bigLabels ? type::body() : type::caption();
        c.text(c.ellipsize(name, label, r.w - UI::sy(10)), cx, labelY, label, THEME_TEXT, TC_DATUM);
        c.text(time, cx, labelY + c.fontHeight(label) + 3, type::caption(), THEME_TEXT_DIM, TC_DATUM);
        if (layout.wide()) c.text("Reabrir", cx, r.y + r.h - UI::sy(21), font, THEME_ACCENT, MC_DATUM);
    }
}

bool LauncherScreen::recentTouch(const TouchEvent& ev) {
    const launcher::RecentLayout<Rect> layout{UI::metrics};
    const int n = m_home.recentCount;
    if (ev.type == TouchEvent::Drag) return false;
    if (ev.type == TouchEvent::Press) m_longFired = false;
    else if (m_longFired) return true;  // rescan durante o gesto
    const bool tap = ev.isTap() && !touchState().moved;
    const auto hit = [&](Rect r) { return r.contains(ev.startX, ev.startY); };
    const auto clicked = [&](Rect r) { return tap && hit(r) && r.contains(ev.x, ev.y); };
    if (clicked(layout.home()) || (ev.startX < UI::sx(20) && ev.swipe() == TouchEvent::SwipeRight)) {
        showView(true);
    } else if (n && clicked(layout.clear())) {
        m_home.recent = {};
        showRecents();
    } else {
        if (hit(layout.home())) m_pressRegion = layout.home();
        if (n && hit(layout.clear())) m_pressRegion = layout.clear();
        for (int i = 0; i < n; ++i) {
            const Rect r = layout.card(i, n);
            if (!hit(r)) continue;
            m_pressRegion = r;
            const Rect close = layout.dismiss(r);
            if (clicked(close) || ev.swipe() == TouchEvent::SwipeUp) {
                m_home.dismiss(i);
                showRecents();
            } else if (clicked(r) && !hit(close) && !close.contains(ev.x, ev.y)) {
                launchEntry(m_home.cells[i]);
            }
            break;
        }
    }
    if (!canvasBuffered()) m_needClear = true;
    return true;
}
