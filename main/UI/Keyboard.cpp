#include "Keyboard.h"

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <algorithm>
#include <cstring>
#include "esp_task_wdt.h"

#include "../Bluetooth/BleHid.h"
#include "../Bluetooth/HidDesc.h"
#include "../Hardware/InputBus.h"
#include "../Utils/Settings.h"
#include "KeyboardMap.h"
#include "SplitKeyboard.h"

namespace kui {

// ---- keysets ---------------------------------------------------------------
// Letras em minusculo (Upper aplica toupper ao desenhar/digitar). Simbolos
// cobrem todo o ASCII imprimivel entre as duas paginas (chars comuns de
// senha se repetem entre paginas de proposito). A pagina de acentos cobre
// os diacriticos PT-BR uteis (literais em UTF-8; o glifo vive na DejaVu).

static const char* LET_ROWS[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
static const char* SY1_ROWS[3] = {"1234567890", "@#$%&-+()/", "*\"':;!?"};
static const char* SY2_ROWS[3] = {"~`|\\_<>[]{", "}=^*\"'-+/", "*\"'=+!?"};
// Pagina de acentos: literais UTF-8 estaticos (a tecla aponta p/ a flash)
static const char* AC_ROWS[3][5] = {
    {"á", "à", "â", "ã", nullptr},
    {"é", "ê", "í", "ó", "ô"},
    {"õ", "ú", "ü", "ç", nullptr},
};

// ---- glifos desenhados (fontes nativas nao tem setas) ----------------------
// Setinha de shift (contorno, cheia quando ativo) e backspace classico
// (pentagono com X), dimensionados pela menor face da tecla.

static void drawShiftGlyph(Canvas& c, const Rect& r, uint32_t col, bool filled) {
    const int cx = r.x + r.w / 2;
    const int cy = r.y + r.h / 2;
    const int s = r.w < r.h ? r.w : r.h;
    const int hw = s * 3 / 10;   // meia-largura da cabeca
    const int hh = s * 3 / 10;   // altura da cabeca
    const int sw = s / 8;        // meia-largura da haste
    const int sh = s * 3 / 10;   // profundidade da haste
    if (filled) {
        c.fillTriangle(cx, cy - hh, cx - hw, cy + sw, cx + hw, cy + sw, col);
        c.fillRect({cx - sw, cy, 2 * sw, sh}, col);
        return;
    }
    c.drawLine(cx, cy - hh, cx - hw, cy, col);           // ombro esquerdo
    c.drawLine(cx - hw, cy, cx - sw, cy, col);
    c.drawLine(cx - sw, cy, cx - sw, cy + sh, col);      // desce a haste
    c.drawLine(cx - sw, cy + sh, cx + sw, cy + sh, col);
    c.drawLine(cx + sw, cy + sh, cx + sw, cy, col);      // sobe a haste
    c.drawLine(cx + sw, cy, cx + hw, cy, col);
    c.drawLine(cx + hw, cy, cx, cy - hh, col);           // ombro direito
}

static void drawBackGlyph(Canvas& c, const Rect& r, uint32_t col) {
    const int cy = r.y + r.h / 2;
    const int s = r.w < r.h ? r.w : r.h;
    const int gw = s * 3 / 4;   // largura total do glifo
    const int hh = s / 4;       // meia-altura do corpo
    const int tip = s / 5;      // profundidade da ponta
    const int x0 = r.x + (r.w - gw) / 2;  // ponta (esquerda)
    const int xb = x0 + tip;              // inicio do corpo
    const int x1 = x0 + gw;               // direita
    c.drawLine(x0, cy, xb, cy - hh, col);
    c.drawLine(xb, cy - hh, x1, cy - hh, col);
    c.drawLine(x1, cy - hh, x1, cy + hh, col);
    c.drawLine(x1, cy + hh, xb, cy + hh, col);
    c.drawLine(xb, cy + hh, x0, cy, col);
    const int ccx = (xb + x1) / 2;        // X dentro do corpo
    const int k = s / 8;
    c.drawLine(ccx - k, cy - k, ccx + k, cy + k, col);
    c.drawLine(ccx - k, cy + k, ccx + k, cy - k, col);
}

// ============================================================ KeyboardScreen

KeyboardScreen::KeyboardScreen(const std::string& prompt, const std::string& initial, int maxLen)
    : m_prompt(prompt), m_text(initial), m_maxLen(maxLen > 0 ? maxLen : 64) {
    if (m_maxLen > 256) m_maxLen = 256;
    // teclado fisico conectado + ajuste "esconder as teclas": so o campo.
    // O default do ajuste e mostrar a grade (m_showKeys true).
    m_showKeys = defaultShowKeys();
    // Teclas pressionadas ANTES do campo abrir (ex.: Enter que disparou o
    // prompt) nao podem cair dentro dele: drena e descarta.
    drainPhysical();
    rebuild();
}

bool KeyboardScreen::defaultShowKeys() const {
    if (Settings::getBool("kbd_keys", true)) return true;  // default: mostra
    const uint8_t k = BleHid::kind();
    return !(k == HidDesc::kKeyboard || k == HidDesc::kCombo);
}

void KeyboardScreen::setShowKeys(bool s) {
    if (m_showKeys == s) return;
    m_showKeys = s;
    rebuild();
}

void KeyboardScreen::drainPhysical() {
    InputBus::KeyEvent ev;
    while (InputBus::popKey(ev)) {
    }
}

// Teclado fisico -> buffer. Roda no tick do modal (getString) ou do
// Navigator (KeyboardScreen empilhado): em ambos o app esta bloqueado, entao
// a fila do InputBus e deste campo enquanto ele existe.
void KeyboardScreen::pumpPhysical() {
    InputBus::KeyEvent ev;
    while (!m_done && InputBus::popKey(ev)) {
        const KeyboardMap::Key k = KeyboardMap::map(ev.usage, ev.mods, m_physCaps);
        if (!ev.down) {
            if (k.action == KeyboardMap::kBackspace) m_physBksp = -1;
            continue;   // modifier/shift de solta nao muda nada sozinho
        }
        switch (k.action) {
            case KeyboardMap::kCapsLock:
                m_physCaps = !m_physCaps;
                break;
            case KeyboardMap::kBackspace:
                backspace();
                m_physBksp = ev.usage;
                m_physRepeat = 0;
                m_physNextMs = millis() + 400;
                markDirty();
                break;
            case KeyboardMap::kEnter:
                if (m_persistent) {          // keypad acoplado: como o OK
                    if (onEnter) onEnter(m_text);
                    m_text.clear();
                    if (onChange) onChange();
                    markDirty();
                } else {
                    finish(true);
                }
                break;
            case KeyboardMap::kEscape:
                if (!m_persistent) finish(false);
                break;
            case KeyboardMap::kChar:
                if ((int)m_text.size() < m_maxLen) {
                    m_text += k.ch;
                    if (onChange) onChange();
                    markDirty();
                }
                break;
            default:
                break;
        }
    }
    // Auto-repeat do backspace fisico: o device repete o MESMO report e o
    // diff de bordas do driver nao veria nada. Segura = apaga de 110 em
    // 110 ms (60 depois das primeiras), com teto para nunca girar sem fim se
    // a solta se perder.
    if (m_physBksp >= 0 && (int32_t)(millis() - m_physNextMs) >= 0) {
        if (m_physRepeat < 80) {
            backspace();
            m_physRepeat++;
            m_physNextMs = millis() + (m_physRepeat >= 8 ? 60 : 110);
            markDirty();
        } else {
            m_physBksp = -1;
        }
    }
}

void KeyboardScreen::setHint(char h) {
    m_hint = h;
    // abre ja na pagina do hint (so quando ainda esta no modo inicial)
    if (m_hint == 'n' && m_mode == Lower) m_mode = Num;
    rebuild();
}

static bool splitKeyboard() {
    return CelerDisplay::splitKeyboard && UI::W > UI::H;
}

Rect KeyboardScreen::fieldRect() const {
    // Acoplado: preserva a faixa de conteudo do app abaixo de sy(52).
    // No modal da tela baixa, reserva altura para as quatro linhas de teclas.
    const int m = UI::sx(4);
    const int y = std::max(12, UI::sy(m_persistent ? 26 : 44));
    const int h = std::max(12, UI::sy(m_persistent ? 26 : UI::H < 300 ? 52 : 78));
    return {m, y, UI::W - 2*m, h};
}

Rect KeyboardScreen::cancelRect() const {
    // No relogio, mantem o alvo inteiro fora dos cantos arredondados.
    const int header = fieldRect().y;
    const int side = std::min(header, std::max(20, UI::su(m_persistent ? 26 : 34)));
    return {UI::W - UI::sx(4) - UI::inset - side, (header - side)/2, side, side};
}

Rect KeyboardScreen::eyeRect() const {
    const Rect f = fieldRect();
    const int side = std::min(f.h, UI::su(36));
    return {f.x + f.w - side - UI::su(5), f.y + (f.h - side)/2, side, side};
}

const char* KeyboardScreen::modeLabel() const {
    if (m_mode == Num) return "ABC";
    if (isLetters(m_mode)) return (m_hint == 'n' || m_keyW < 26) ? "123" : "?123";
    return (m_mode == Accents) ? "ABC" : "àç";
}

static SplitKeyboard splitLayout() {
    return {UI::W, UI::sx(4), UI::sx(2)};
}

// O snap perdoa os espacos entre teclas e as bordas externas. Nunca
// alcanca o conteudo acima do teclado nem o vao entre os polegares.
int KeyboardScreen::keyAt(int x, int y) const {
    if (y < m_keysTop) return -1;
    if (splitKeyboard() && splitLayout().inGap(x)) return -1;
    const int snap = m_keyW / 4 + UI::sx(3);
    int best = -1;
    int bestD = snap + 1;
    for (int i = 0; i < (int)m_keys.size(); i++) {
        const Rect& r = m_keys[i].r;
        int dx = (x < r.x) ? r.x - x : (x >= r.x + r.w) ? x - (r.x + r.w) + 1 : 0;
        int dy = (y < r.y) ? r.y - y : (y >= r.y + r.h) ? y - (r.y + r.h) + 1 : 0;
        int d = dx > dy ? dx : dy;
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

// Apaga 1 codepoint: remove a sequencia UTF-8 inteira (acento = 2 bytes)
void KeyboardScreen::backspace() {
    if (m_text.empty()) return;
    unsigned char last;
    do {
        last = (unsigned char)m_text.back();
        m_text.pop_back();
    } while ((last & 0xC0) == 0x80 && !m_text.empty());
    if (onChange) onChange();
}

void KeyboardScreen::rebuild() {
    m_keys.clear();
    if (!m_showKeys) {   // so o campo: sem grade, sem area de teclas
        m_keysTop = UI::H;
        return;
    }

    const int g = UI::sx(2);
    // unidade = largura de uma tecla da linha de cima (10 keys)
    const bool split = splitKeyboard();
    const int u = split ? splitLayout().keyWidth() : (UI::W - 2 * UI::sx(4) - 9 * g) / 10;
    if (u < 4) return;  // display impossivel: sem keys, so field
    m_keyW = u;

    const int rowGap = UI::sy(2);
    // Tecla com proporcao fixa (~1.25x a largura), bloco ancorado no rodape:
    // preencher o resto da tela virava tecla de 90px+ (teclado comendo a tela
    // no 480x480). O espaco que sobra fica entre o campo e as teclas.
    const int bottom = UI::H - m_bottomInset - UI::sy(4);
    int keyH = u + u / 4;
    int top = bottom - (4 * keyH + 3 * rowGap);
    const int minTop = m_showField ? fieldRect().y + fieldRect().h + UI::sy(5) : UI::sy(2);
    // Tela baixa com campo (CYD landscape): estica as teclas ate encostar no
    // campo em vez de deixar uma faixa morta no meio da tela — com teto de
    // 5/3 da largura para nao reincidir no "teclado comendo a tela". Sem
    // campo (Terminal acoplado) nada muda: o app precisa do espaco de eco.
    if (!split && m_showField && top > minTop) {
        int fillH = (bottom - minTop - 3 * rowGap) / 4;
        const int cap = u * 5 / 3;
        if (fillH > cap) fillH = cap;
        if (fillH > keyH) {
            keyH = fillH;
            top = bottom - (4 * keyH + 3 * rowGap);
        }
    }
    if (top < minTop) {  // pouco espaco: encolhe as teclas para caber
        top = minTop;
        keyH = (bottom - top - 3 * rowGap) / 4;
        if (keyH < 1) keyH = 1;
    }
    m_keysTop = top;

    // A maior letra precisa caber tanto em largura quanto em altura.
    m_labelFont = u >= 50 && keyH >= 48 ? 6 : u >= 26 ? 4 : u >= 15 ? 2 : 1;

    auto addSplitRow = [&](int row, int n, const Kind* kinds, const char* chars, const char* const* syms) {
        const int y = top + row * (keyH + rowGap);
        const auto type = m_mode == Num ? SplitKeyboard::Dial
                        : row == 3 ? SplitKeyboard::Space : SplitKeyboard::Normal;
        splitLayout().row(n, type, [&](int i, int x, int w) {
            m_keys.push_back({{x, y, w, keyH}, kinds[i], chars ? chars[i] : '\0', syms ? syms[i] : nullptr});
        });
    };
    auto addRow = [&](int row, const float* wu, int n, const Kind* kinds, const char* chars) {
        if constexpr (CelerDisplay::splitKeyboard) {
            if (split) return addSplitRow(row, n, kinds, chars, nullptr);
        }
        float units = 0;
        for (int i = 0; i < n; i++) units += wu[i];
        int total = (int)(units * u) + (n - 1) * g;
        int x = (UI::W - total) / 2;
        int y = top + row * (keyH + rowGap);
        for (int i = 0; i < n; i++) {
            int w = (int)(wu[i] * u);
            m_keys.push_back({{x, y, w, keyH}, kinds[i], chars ? chars[i] : '\0', nullptr});
            x += w + g;
        }
    };

    if (m_mode == Accents) {
        // Pagina de acentos: teclas 2u (alvos generosos para o resistivo),
        // agrupadas por vogal; rotulo e saida vem dos literais estaticos
        if (split) {
            const Kind kinds[5] = {KChar, KChar, KChar, KChar, KChar};
            const Kind last[5] = {KChar, KChar, KChar, KChar, KBksp};
            addSplitRow(0, 4, kinds, nullptr, AC_ROWS[0]);
            addSplitRow(1, 5, kinds, nullptr, AC_ROWS[1]);
            addSplitRow(2, 5, last, nullptr, AC_ROWS[2]);
        } else {
            auto addSymRow = [&](int row, const char* const* syms, int n) {
                const int w = 2 * u;
                int total = n * w + (n - 1) * g;
                int x = (UI::W - total) / 2;
                int y = top + row * (keyH + rowGap);
                for (int i = 0; i < n; i++) {
                    m_keys.push_back({{x, y, w, keyH}, KChar, 0, syms[i]});
                    x += w + g;
                }
            };
            addSymRow(0, AC_ROWS[0], 4);
            addSymRow(1, AC_ROWS[1], 5);
            // linha 2: acentos + backspace alinhado a direita como nas outras
            const int bw = (int)(1.5f * u);
            const int bkspX = UI::W - UI::sx(4) - bw;
            const int avail = bkspX - g - UI::sx(4);
            const int total = 4 * (2 * u) + 3 * g;
            int x = UI::sx(4) + (avail - total) / 2;
            if (x < UI::sx(4)) x = UI::sx(4);
            int y2 = top + 2 * (keyH + rowGap);
            for (int i = 0; i < 4; i++) {
                m_keys.push_back({{x, y2, 2 * u, keyH}, KChar, 0, AC_ROWS[2][i]});
                x += 2 * u + g;
            }
            m_keys.push_back({{bkspX, y2, bw, keyH}, KBksp, 0, nullptr});
        }
        // linha 3 padrao
        float w3[5] = {1.5f, 1, 4, 1, 1.5f};
        Kind k3[5] = {KMode, KChar, KSpace, KChar, KOk};
        char c3[5] = {0, ',', 0, '.', 0};
        addRow(3, w3, 5, k3, c3);
        return;
    }

    if (m_mode == Num) {
        // Pagina numerica (hint "num"): discagem 3x3 com alvos 2.5u + linha
        // [ABC][0][backspace][OK]. Sem espaco/pontuacao — quem pede hint num
        // valida digitos; a tecla ABC segue ai porque hint e sugestao.
        float d3[3] = {2.5f, 2.5f, 2.5f};
        Kind kc[3] = {KChar, KChar, KChar};
        const char* digRows[3] = {"123", "456", "789"};
        addRow(0, d3, 3, kc, digRows[0]);
        addRow(1, d3, 3, kc, digRows[1]);
        addRow(2, d3, 3, kc, digRows[2]);
        float w4[4] = {1.5f, 2.5f, 1.5f, 2.0f};
        Kind k4[4] = {KMode, KChar, KBksp, KOk};
        char c4[4] = {0, '0', 0, 0};
        addRow(3, w4, 4, k4, c4);
        return;
    }

    const bool letters = isLetters(m_mode);
    const char* const* rows = (m_mode == Sym1) ? SY1_ROWS : (m_mode == Sym2) ? SY2_ROWS : LET_ROWS;

    // linhas 0/1: so caracteres, centradas (9 keys na do meio = escalonado).
    // A 2a linha da pagina de simbolos tem 10 teclas ("@#$%&-+()/"): com o
    // vetor em 9, o addRow lia uma unidade alem do fim (lixo do stack virava
    // a largura da 10a tecla) — letras e Sym2 continuam com 9 e nao mudam.
    float one10[10] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    float one9[10] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    Kind kChar[10] = {KChar, KChar, KChar, KChar, KChar, KChar, KChar, KChar, KChar, KChar};
    addRow(0, one10, (int)strlen(rows[0]), kChar, rows[0]);
    addRow(1, one9, (int)strlen(rows[1]), kChar, rows[1]);

    // linha 2: [shift/simbolos 1.5u] chars [backspace 1.5u]
    float w2[9] = {1.5f, 1, 1, 1, 1, 1, 1, 1, 1.5f};
    Kind k2[9] = {letters ? KShift : KSymPage, KChar, KChar, KChar, KChar, KChar, KChar, KChar, KBksp};
    char c2[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 7 && i < (int)strlen(rows[2]); i++) c2[i + 1] = rows[2][i];
    addRow(2, w2, 9, k2, c2);

    // linha 3: [modo] [,] [espaco 4u] [.] [OK]
    float w3[5] = {1.5f, 1, 4, 1, 1.5f};
    Kind k3[5] = {KMode, KChar, KSpace, KChar, KOk};
    char c3[5] = {0, ',', 0, '.', 0};
    addRow(3, w3, 5, k3, c3);
}

char KeyboardScreen::labelChar(char ch) const {
    if (m_mode == Upper && ch >= 'a' && ch <= 'z') return ch - ('a' - 'A');
    return ch;
}

// Icones do teclado, sem depender de glifos Unicode da fonte.
static void stroke(Canvas& c, int x, int y, int x1, int y1, uint32_t color) {
    const int radius = BoardTraits::largeUi ? (x != x1 && y != y1 ? 2 : 1) : 0;
    const bool horizontal = abs(x1 - x) >= abs(y1 - y);
    for (int d = -radius; d <= radius; ++d) {
        const int dx = horizontal ? 0 : d, dy = horizontal ? d : 0;
        c.drawLine(x + dx, y + dy, x1 + dx, y1 + dy, color);
    }
    if (radius) {
        c.fillCircle(x, y, radius, color);
        c.fillCircle(x1, y1, radius, color);
    }
}

void KeyboardScreen::drawField(Canvas& c) const {
    Rect f = fieldRect();
    const Rect close = cancelRect();
    const int pad = UI::su(12), radius = UI::su(10);
    const int cy = close.y + close.h / 2;
    const auto* font = CelerFont(UI::W < 200 ? 1 : UI::font(2));
    const auto* title = !UI::big ? font : m_persistent ? type::body() : type::title();
    if (c.visible({0, 0, UI::W, f.y})) {
        // Pictograma de teclado e titulo. O X tem alvo maior que o icone.
        const int u = std::max(1, UI::su(3));
        const int x = f.x + u + UI::inset;
        c.fillRoundRect({x, cy - 3*u, 8*u, 6*u}, u, THEME_ACCENT);
        c.fillRoundRect({x + u/2, cy - 3*u + u/2, 7*u, 5*u}, u/2, THEME_BG);
        for (int row = -1; row <= 0; ++row)
            for (int col = -2; col <= 2; ++col)
                c.fillCircle(x + 4*u + col*u*6/5, cy + row*u*6/5 - u/3, u/4, THEME_ACCENT);
        c.fillRoundRect({x + 2*u, cy + u, 4*u, u/2 + 1}, 1, THEME_ACCENT);
        const int tx = x + 8*u + UI::su(9);
        const auto label = c.ellipsize(m_prompt.empty() ? "Teclado" : m_prompt, title, close.x - tx - pad);
        c.text(label, tx, cy, title, THEME_TEXT, ML_DATUM);
        const int cx = close.x + close.w / 2, arm = std::max(2, UI::su(5));
        c.fillCircle(cx, cy, close.h * 2/5, isPressed(close) ? THEME_ACCENT_D : THEME_RAISED);
        stroke(c, cx - arm, cy - arm, cx + arm, cy + arm, THEME_TEXT);
        stroke(c, cx - arm, cy + arm, cx + arm, cy - arm, THEME_TEXT);
    }
    const bool multiline = !m_persistent && !m_mask && m_hint != 'n';
    if (multiline && m_showKeys)
        f.h = std::max(f.h, m_keysTop - f.y - pad);
    if (!c.visible(f)) return;

    const int border = UI::big ? 2 : 1;
    c.fillRoundRect(f, radius, 0x307898u);
    c.fillRoundRect({f.x + border, f.y + border, f.w - 2*border, f.h - 2*border},
                    radius - border, THEME_CARD);
    const int left = f.x + pad;
    const int right = m_mask ? eyeRect().x : f.x + f.w - pad;
    const int avail = right - left - UI::su(5);
    const int line = c.fontHeight(font) + UI::su(4);
    const int visible = multiline ? std::max(1, (f.h - UI::su(8)) / line) : 1;
    int y = f.y + (f.h - (visible - 1)*line)/2;
    int cursor = left;
    if (m_text.empty()) {
        const char* hint = m_mask ? "Digite a senha" : m_mode == Num ? "Digite um número" : "Digite aqui";
        c.text(hint, left + UI::su(5), y, font, THEME_TEXT_DIM, ML_DATUM);
    } else if (m_mask && !m_showPlain) {
        // Um ponto por caractere. A fonte Latin-1 nao contem U+2022.
        const int pitch = std::max(4, UI::su(10));
        int count = 0;
        for (unsigned char ch : m_text) if ((ch & 0xC0) != 0x80) ++count;
        count = std::min(count, avail / pitch);
        for (int i = 0; i < count; ++i) {
            c.fillCircle(cursor + pitch/2, y, pitch/4, THEME_TEXT);
            cursor += pitch;
        }
    } else if (multiline && c.textWidth(m_text.c_str(), font) > avail) {
        // Mantem o final e o cursor visiveis, sem alterar o texto entregue ao app.
        const auto lines = c.wrapText(m_text, font, avail, (int)m_text.size());
        const int first = std::max(0, (int)lines.size() - visible);
        for (int i = first; i < (int)lines.size(); ++i) {
            if (i > first) y += line;
            c.text(lines[i], left, y, font, THEME_TEXT, ML_DATUM);
        }
        cursor += c.textWidth(lines.back().c_str(), font);
    } else {
        const char* tail = m_text.c_str();
        while (*tail && c.textWidth(tail, font) > avail) {
            do { ++tail; } while (((unsigned char)*tail & 0xC0) == 0x80);
        }
        c.text(tail, left, y, font, THEME_TEXT, ML_DATUM);
        cursor += c.textWidth(tail, font);
    }
    if (m_cursorOn) {
        const int h = std::min(f.h - 2*border, c.fontHeight(font) + UI::su(2));
        c.fillRoundRect({cursor + UI::su(1), y - h/2, std::max(1, UI::su(2)), h}, 1, THEME_ACCENT);
    }
    if (m_mask) {
        const Rect eye = eyeRect();
        const int cx = eye.x + eye.w/2, ey = eye.y + eye.h/2;
        const int r = std::min(UI::su(10), eye.h/3);
        const uint32_t col = isPressed(eye) || m_showPlain ? THEME_ACCENT : 0xB0C8E0u;
        c.fillArc(cx, ey + r/2, r + r/4, r + r/4 - UI::su(2), 207, 333, col);
        c.fillArc(cx, ey - r/2, r + r/4, r + r/4 - UI::su(2), 27, 153, col);
        c.fillCircle(cx, ey, r/3, col);
        if (!m_showPlain) stroke(c, cx - r, ey - r, cx + r, ey + r, col);
    }
}

void KeyboardScreen::drawKey(Canvas& c, const Key& key, bool pressed) const {
    // O respiro e so visual. A tecla continua com a area de toque inteira.
    Rect r = key.r;
    const int inset = r.h / 36;
    r.y += inset;
    r.h -= 2*inset;
    const int x = r.x + r.w/2, y = r.y + r.h/2;
    const bool ok = key.kind == KOk;
    const bool shift = key.kind == KShift && m_mode == Upper;
    const bool action = key.kind != KChar && key.kind != KSpace;
    const bool active = ok || shift || pressed;
    const uint32_t bg = active ? (pressed ? 0x98DCF8u : THEME_ACCENT)
                              : action ? 0x103450u : 0x202C40u;
    const uint32_t fg = active ? THEME_ON_ACCENT : action ? 0xA8E0F8u : THEME_TEXT;
    c.fillRoundRect(r, ok ? std::min(r.w, r.h)/2 : std::min(r.w/4, UI::su(9)), bg);

    switch (key.kind) {
        case KChar: {
            char ch[] = {labelChar(key.ch), 0};
            c.text(key.sym ? key.sym : ch, x, y, m_labelFont, fg, MC_DATUM);
            break;
        }
        case KMode:
        case KSymPage: {
            const char* label = key.kind == KMode ? modeLabel() : (m_mode == Sym2 ? "123" : "*+=");
            const auto* font = CelerFont(m_keyW >= 20 ? 2 : 1);
            if constexpr (BoardTraits::largeUi) {
                font = c.textWidth(label, 4) + UI::su(5) <= r.w ? CelerFont(4) : type::caption();
            }
            c.text(label, x, y, font, fg, MC_DATUM);
            break;
        }
        case KSpace: {
            const int w = r.w/5, h = UI::su(3);
            const uint32_t col = pressed ? fg : 0xB0C8E0u;
            stroke(c, x - w, y - h, x - w, y + h, col);
            stroke(c, x - w, y + h, x + w, y + h, col);
            stroke(c, x + w, y + h, x + w, y - h, col);
            break;
        }
        case KOk: {
            const int s = UI::su(8);
            stroke(c, x - s, y, x - s/3, y + s*2/3, fg);
            stroke(c, x - s/3, y + s*2/3, x + s, y - s*2/3, fg);
            break;
        }
        case KShift:
        case KBksp: {
            const int s = std::min(UI::su(26), r.h);
            // Engrossa o contorno dos mesmos glifos do teclado compacto.
            const int offsets[][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (const auto& d : offsets) {
                Rect icon{x - s/2 + d[0], y - s/2 + d[1], s, s};
                if (key.kind == KShift) drawShiftGlyph(c, icon, fg, shift);
                else drawBackGlyph(c, icon, fg);
                if (!BoardTraits::largeUi) break;
            }
            if (key.kind == KShift && m_capsLock)
                stroke(c, x - s/5, y + s*2/5, x + s/5, y + s*2/5, fg);
            break;
        }
    }
}

void KeyboardScreen::draw(Canvas& c) {
    // Render em faixas (CYD sem PSRAM): draw() roda uma vez por faixa e o
    // visible() faz cada faixa pagar so o que cruza — sem isso eram ~20
    // passadas x todas as teclas por redraw (cursor piscando inclusive).
    if (m_showField) drawField(c);

    // Ao mudar de pagina, o teclado acoplado limpa as teclas antigas.
    // Preserva o conteudo acima da grade e o vao central no modo dividido.
    if (m_persistent && m_showKeys) {
        const bool split = splitKeyboard();
        const int w = split ? splitLayout().side() : UI::W;
        c.fillRect({0, m_keysTop, w, UI::H - m_bottomInset - m_keysTop}, THEME_BG);
        if (split) c.fillRect({UI::W - w, m_keysTop, w, UI::H - m_bottomInset - m_keysTop}, THEME_BG);
    }

    const uint32_t now = millis();
    for (int i = 0; i < (int)m_keys.size(); i++) {
        const Key& k = m_keys[i];
        if (!c.visible(k.r)) continue;
        const bool flash = i == m_flashKey && now - m_flashMs < 150;
        drawKey(c, k, flash || isPressed(k.r));
    }
}

bool KeyboardScreen::onTouch(const TouchEvent& ev) {
    if (m_done) return false;

    // press no backspace arma o auto-repeat (onTick dispara segurando)
    if (ev.type == TouchEvent::Press) {
        int idx = keyAt(ev.startX, ev.startY);
        if (idx >= 0 && m_keys[idx].kind == KBksp) {
            uint32_t now = millis();
            m_repeatArmMs = now ? now : 1;
            m_nextRepeatMs = m_repeatArmMs + 450;
            m_repeatCount = 0;
        }
        return idx >= 0;
    }
    if (ev.type != TouchEvent::Release) return false;  // arrasto: nada

    // Tap local SEM teto de tempo: no resistivo e normal segurar firme um
    // pouco mais (o isTap global corta em 800ms e o toque "sumia"). So nao
    // pode ter deslocado alem da tolerancia.
    if (abs(ev.dx()) >= TouchEvent::slopX() || abs(ev.dy()) >= TouchEvent::slopY()) return false;

    // Hit-test na posicao do POUSO: entre o press e o release o dedo deriva
    // (a tolerancia de tap e ~2 teclas na CYD) — mira onde o usuario pousou,
    // nao onde o dedo escorregou ao soltar.
    const int hx = ev.startX, hy = ev.startY;
    if (m_showField) {
        if (cancelRect().contains(hx, hy)) {
            finish(false);
            return true;
        }
        if (m_mask && eyeRect().contains(hx, hy)) {
            m_showPlain = !m_showPlain;
            markDirty();
            return true;
        }
    }
    int idx = keyAt(hx, hy);
    if (idx < 0) return false;
    if (m_keys[idx].kind == KBksp) {
        // repeat ja apagou durante o hold: o release nao apaga de novo. Se
        // NENHUM repeat rodou (loop lento: o release chega antes do tick dos
        // 450 ms), cai no handleKey e apaga UMA vez — antes o hold inteiro
        // nao apagava nada.
        if (m_repeatArmMs && m_repeatCount > 0 && millis() - m_repeatArmMs >= 450) {
            m_repeatArmMs = 0;
            return true;
        }
        m_repeatArmMs = 0;  // soltou rapido (ou antes do 1o repeat): apaga agora
    }
    handleKey(idx);
    return true;
}

void KeyboardScreen::handleKey(int idx) {
    const Key& k = m_keys[idx];
    // A troca de pagina pode reutilizar o indice para outra tecla.
    m_flashKey = (k.kind == KMode || k.kind == KSymPage) ? -1 : idx;
    m_flashMs = millis();
    m_blinkMs = 0;      // cursor solido enquanto digita (nao some no meio)
    m_cursorOn = true;
    markDirty();

    switch (k.kind) {
        case KChar: {
            // maxLen e em BYTES e o acento entra com 2: sem contar o tamanho
            // da sequencia, o texto estourava o teto em 1 byte (ex.: PIN/senha
            // de 31 com acento virava 32 e o validador do lado rejeitava)
            const int add = k.sym ? (int)strlen(k.sym) : 1;
            if ((int)m_text.size() + add <= m_maxLen) {
                if (k.sym) m_text += k.sym;  // acento: literal UTF-8
                else m_text += labelChar(k.ch);
                if (m_mode == Upper && !m_capsLock) {  // shift one-shot
                    m_mode = Lower;
                    rebuild();
                }
                if (onChange) onChange();
            }
            break;
        }
        case KSpace:
            if ((int)m_text.size() < m_maxLen) {
                m_text += ' ';
                if (onChange) onChange();
            }
            break;
        case KBksp:
            backspace();
            break;
        case KShift: {
            // toque simples alterna; toque duplo (<=400ms) trava o caps lock
            uint32_t now = millis();
            bool dbl = (m_mode == Upper && !m_capsLock && now - m_lastShiftMs < 400);
            m_lastShiftMs = now;
            if (dbl) {
                m_capsLock = true;
            } else {
                m_capsLock = false;
                m_mode = (m_mode == Upper) ? Lower : Upper;
            }
            rebuild();
            break;
        }
        case KSymPage:
            m_mode = (m_mode == Sym2) ? Sym1 : Sym2;
            rebuild();
            break;
        case KMode:
            if (m_hint == 'n') {
                // hint numerico: ciclo curto num <-> letras
                m_mode = (m_mode == Num) ? Lower : Num;
            } else if (isLetters(m_mode)) {
                // ciclo de paginas: ABC -> ?123 -> acentos -> ABC
                m_mode = Sym1;
            } else if (m_mode == Accents) {
                m_mode = Lower;
            } else {
                m_mode = Accents;
            }
            if (m_mode == Lower && m_capsLock) m_mode = Upper;  // caps volta travado
            rebuild();
            break;
        case KOk:
            if (m_persistent) {
                // acoplado: OK executa, nao encerra — o buffer zera e o
                // teclado segue aberto para o proximo comando/linha
                if (onEnter) onEnter(m_text);
                m_text.clear();
                if (m_mode == Upper && !m_capsLock) {  // shift nao "gruda"
                    m_mode = Lower;
                    rebuild();
                }
                markDirty();
            } else {
                finish(true);
            }
            break;
    }
}

void KeyboardScreen::finish(bool ok) {
    if (m_done) return;
    m_done = true;
    if (onResult) onResult(ok ? m_text : std::string(), ok);
}

void KeyboardScreen::onTick(uint32_t dtMs) {
    pumpPhysical();   // teclado fisico (BT/USB) digita neste campo
    m_blinkMs += dtMs;
    if (m_blinkMs >= 530) {
        m_blinkMs = 0;
        m_cursorOn = !m_cursorOn;
        markDirty();
    }
    if (m_flashKey >= 0 && millis() - m_flashMs >= 150) {
        m_flashKey = -1;
        markDirty();
    }

    // Auto-repeat do backspace: dedo ainda seguro na tecla. Tolerancia de
    // deriva propria (segurar firme no resistivo sempre escorrega um pouco;
    // o isPressed global corta no primeiro arrasto). Todo TouchPump —
    // Navigator, getString e keypad JS — alimenta o touchState global.
    if (m_repeatArmMs) {
        const TouchState& t = touchState();
        int idx = keyAt(t.startX, t.startY);
        bool held = t.down && idx >= 0 && m_keys[idx].kind == KBksp &&
                    abs(t.x - t.startX) < UI::sx(12) && abs(t.y - t.startY) < UI::sy(12);
        if (!held) {
            m_repeatArmMs = 0;
        } else {
            uint32_t now = millis();
            if ((int32_t)(now - m_nextRepeatMs) >= 0) {
                backspace();
                // acelera depois das primeiras: apagar frase longa nao custa
                // um toque a cada 130ms ate o fim
                m_nextRepeatMs = now + (m_repeatCount >= 8 ? 80 : 130);
                m_repeatCount++;
                m_flashKey = idx;  // tecla segue "afundada" durante o repeat
                m_flashMs = now;
                markDirty();
            }
        }
    }
}

// ============================================================ getString =====

std::string getString(const std::string& initialText, const std::string& promptMsg, int maxLen, bool mask,
                      char hint, const std::function<bool()>& tick, bool* cancelled) {
    KeyboardScreen kb(promptMsg, initialText, maxLen);
    kb.setMask(mask);
    kb.setHint(hint);

    std::string result;
    bool done = false;
    bool ok = false;
    kb.onResult = [&](const std::string& text, bool confirmed) {
        result = text;
        ok = confirmed;
        done = true;
    };

    // Loop modal auto-contido: nao passa pelo Navigator para nao clobberar a
    // tela por baixo ao fechar (apps JS redesenham por conta propria).
    Canvas canvas(Board::display());
    TouchPump pump;
    while (!done) {
        esp_task_wdt_reset();  // digitacao pode levar mais que o WDT (15s)
        if (tick && !tick()) break;  // quem chamou pediu para encerrar (cancelado)
        pump.poll([&](const TouchEvent& ev) {
            kb.onTouch(ev);
            if (ev.type != TouchEvent::Drag) kb.markDirty();  // tecla "afunda"
        });
        kb.onTick(5);
        if (kb.consumeDirty()) canvas.render([&](Canvas& c) { kb.draw(c); });
        delay(5);
    }
    if (cancelled) *cancelled = !ok;  // X, ou o tick abortou (done fica false)
    return ok ? result : std::string();
}

}  // namespace kui
