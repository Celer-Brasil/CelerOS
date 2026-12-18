// Campo Minado — o classico sobre o CelerKit (app/style/icons/widgets/data)
// e o motor puro do board.js. Sem a engine CelerGame: o tabuleiro e uma area
// pintada com System.* (A.custom quando existe, senao frame total por
// assinatura), entao roda tambem na CYD (sem PSRAM). Primeira jogada sempre
// segura, bandeiras (modo ou segurar a celula), acorde no numero com as
// bandeiras certas, cronometro, duas dificuldades e melhor tempo por
// dificuldade no Storage (A.data). ES5 puro (Duktape).

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.board");
require("celeros.app.panels");
require("celeros.app.icons");
require("celeros.app.widgets");
require("celeros.app.data");
var createBoard = require("board");

A.init();
var T = A.style.preset("soft");
// A fisica e a grade mantem as unidades originais. Somente o desenho
// e a leitura dos toques passam pela transformacao do campo.
var L = { x: 8, w: 224, bottom: 312 };
var view = A.board.fit({ x: 0, y: 32, w: 240, h: 252 }, true);
var S = view.gfx;
var dialog = A.layout.constrain(view.area, 480);
var pauseX = view.hud.x + view.hud.w - 32;
var pauseY = view.hud.y + (view.side ? view.hud.h - 38 : 4);

var MODES = [
    { name: "facil", label: "Fácil 9x11", cols: 9, rows: 11, mines: 10 },
    { name: "duro", label: "Duro 12x14", cols: 12, rows: 14, mines: 28 }
];
var NUMCOL = [0, T.accent, T.ok, T.err, T.warn, T.warn, T.text, T.text, T.textDim];

var TOPH = 36;                       // faixa do HUD
var BOTB = 32;                       // barra de botoes
var best = { facil: 0, duro: 0 };
(function () {
    var b = A.data.loadState("melhor", null);
    if (b && typeof b.facil === "number" && typeof b.duro === "number") {
        best.facil = Math.max(0, Math.floor(b.facil));
        best.duro = Math.max(0, Math.floor(b.duro));
        return;
    }
    // migracao 1x dos melhores tempos da versao CelerGame
    var f = A.data.loadState("minado.bfacil", 0);
    var d = A.data.loadState("minado.bduro", 0);
    if (typeof f === "number" && typeof d === "number") {
        best.facil = Math.max(0, Math.floor(f));
        best.duro = Math.max(0, Math.floor(d));
        if (best.facil || best.duro) A.data.saveState("melhor", best);
    }
})();

var modeIdx = 0;
var board = null;
var cell = 22, gx = 0, gy = 0, gw = 0, gh = 0;
var flagMode = false;
var started = false, running = false, finished = false, won = false;
var startStamp = 0, elapsed = 0, resultAt = 0;
var paused = false, showResult = false, wantNew = false;
var wasOverlay = false, stamp = 1, nowMs = 0;
var boomX = -1, boomY = -1;

var holdX = -1, holdY = -1, holdT0 = 0, holdDone = false, wasDown = false;

var one = view.first, two = view.second;

function sfx(mel) {
    if (typeof System.sfx === "function") System.sfx(mel);
}

function fmtTime(ms) {
    var s = Math.floor(ms / 1000);
    var m = Math.floor(s / 60);
    s = s % 60;
    return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s;
}

// ------------------------------------------------------------------ estado ---
function newGame() {
    var m = MODES[modeIdx];
    board = createBoard(m.cols, m.rows, m.mines);
    var availH = L.bottom - BOTB - TOPH;
    cell = Math.min(Math.floor(L.w / m.cols), Math.floor(availH / m.rows));
    gw = m.cols * cell;
    gh = m.rows * cell;
    gx = L.x + Math.floor((L.w - gw) / 2);
    gy = TOPH + Math.floor((availH - gh) / 2);
    flagMode = false;
    started = false;
    running = false;
    finished = false;
    won = false;
    elapsed = 0;
    startStamp = 0;
    resultAt = 0;
    paused = false;
    showResult = false;
    boomX = -1;
    boomY = -1;
    holdX = -1;
    holdY = -1;
    holdDone = false;
    wasDown = false;
    stamp++;
}

function cellAt(x, y) {
    if (!view.contains(x, y)) return null;
    x = view.localX(x);
    y = view.localY(y);
    var cx = Math.floor((x - gx) / cell);
    var cy = Math.floor((y - gy) / cell);
    if (cx < 0 || cy < 0 || cx >= MODES[modeIdx].cols || cy >= MODES[modeIdx].rows) {
        return null;
    }
    return { x: cx, y: cy };
}

function ensureStarted() {
    if (started) return;
    started = true;
    elapsed = 0;
    startStamp = nowMs;
    running = true;
}

function pauseClock() {
    if (running) {
        elapsed = nowMs - startStamp;
        running = false;
    }
}

function resumeClock() {
    if (started && !finished && !running) {
        startStamp = nowMs - elapsed;
        running = true;
    }
}

function finish(win) {
    if (finished) return;
    finished = true;
    won = win;
    running = false;
    elapsed = started ? (nowMs - startStamp) : 0;
    resultAt = nowMs;
    if (win) {
        var k = MODES[modeIdx].name;
        if (!best[k] || elapsed < best[k]) {
            best[k] = elapsed;
            A.data.saveState("melhor", best);
            A.toast("NOVO RECORDE!", 1500);
        }
        sfx([[660, 90], [880, 90], [1320, 160]]);
    } else {
        sfx([[120, 400]]);
    }
    stamp++;
    UI.invalidate();
}

function toggleFlag(x, y) {
    var c = board.cell(x, y);
    if (!c || c.open || finished) return;
    ensureStarted();
    var on = board.toggleFlag(x, y);
    if (on) sfx([[540, 30]]);
    stamp++;
}

function handleTap(x, y) {
    var p = cellAt(x, y);
    if (!p || finished) return;
    var c = board.cell(p.x, p.y);
    if (!c) return;
    if (flagMode) {
        if (!c.open) toggleFlag(p.x, p.y);
        return;
    }
    if (c.open) {
        if (c.n <= 0) return;
        var r0 = board.chord(p.x, p.y);
        if (r0.hit) {
            boomX = p.x;
            boomY = p.y;
            finish(false);
            return;
        }
        if (r0.opened.length) {
            ensureStarted();
            sfx([[620, 12], [820, 18]]);
            stamp++;
            if (board.won()) finish(true);
        }
        return;
    }
    ensureStarted();
    var r = board.reveal(p.x, p.y);
    if (r.hit) {
        boomX = p.x;
        boomY = p.y;
        finish(false);
        return;
    }
    if (r.opened.length) sfx([[620, 12], [820, 18]]);
    stamp++;
    if (board.won()) finish(true);
}

// ----------------------------------------------------------------- desenho ---
function drawCell(x, y) {
    var c = board.cell(x, y);
    if (!c) return;
    var px = gx + x * cell, py = gy + y * cell;
    var cx = px + cell / 2, cy = py + cell / 2;
    if (!c.open) {
        S.fillRoundRect(px + 1, py + 1, cell - 2, cell - 2, 4, T.raised);
        S.drawRoundRect(px + 1, py + 1, cell - 2, cell - 2, 4, T.stroke);
        if (c.flag) {
            S.fillTriangle(cx - 2, cy - cell * 0.28, cx + cell * 0.22, cy - 2,
                           cx - 2, cy + cell * 0.16, T.err);
            S.fillRect(cx - 2, cy - cell * 0.28, 2, Math.round(cell * 0.56), T.text);
        }
        return;
    }
    S.fillRect(px + 1, py + 1, cell - 2, cell - 2, S.mixColor(T.bg, T.card, 55));
    if (c.mine) {
        S.fillSmoothCircle(cx, cy, Math.round(cell * 0.26), T.err);
        S.fillSmoothCircle(cx - 2, cy - 2, 2, 0xFFFF);
    } else if (c.n > 0) {
        S.setTextColor(NUMCOL[c.n]);
        S.setTextDatum(5);
        S.drawString(String(c.n), Math.round(cx), Math.round(cy), cell < 22 ? 1 : 2, cell - 2);
        S.setTextDatum(0);
    }
}

// marca de bandeira errada depois da derrota (X em vermelho)
function drawWrongFlag(x, y) {
    var c = board.cell(x, y);
    if (!c || !c.flag || c.mine) return;
    var px = gx + x * cell, py = gy + y * cell;
    var cx = px + cell / 2, cy = py + cell / 2;
    var r = Math.round(cell * 0.25);
    S.drawWideLine(cx - r, cy - r, cx + r, cy + r, 2, T.err);
    S.drawWideLine(cx - r, cy + r, cx + r, cy - r, 2, T.err);
}

function drawField() {
    var i;
    for (var y = 0; y < MODES[modeIdx].rows; y++) {
        for (var x = 0; x < MODES[modeIdx].cols; x++) drawCell(x, y);
    }
    if (finished && !won) {
        for (y = 0; y < MODES[modeIdx].rows; y++) {
            for (x = 0; x < MODES[modeIdx].cols; x++) drawWrongFlag(x, y);
        }
    }

    var p = (nowMs - resultAt) / 600;
    if (p < 0) p = 0;
    if (p > 1) p = 1;
    if (finished && nowMs - resultAt < 600) {
        if (!won && boomX >= 0) {
            var bx = gx + boomX * cell + cell / 2;
            var by = gy + boomY * cell + cell / 2;
            S.drawCircle(bx, by, Math.round(3 + cell * 0.55 * p), T.warn);
            S.drawRect(gx + boomX * cell, gy + boomY * cell, cell - 1, cell - 1, T.err);
        } else if (won) {
            S.drawRect(gx - 3, gy - 3, gw + 5, gh + 5, T.ok);
            S.drawRect(gx - 2, gy - 2, gw + 3, gh + 3, T.ok);
        }
    }
}

// ------------------------------------------------------------------ telas ----
function emblem(cx, cy, size) {
    var step = A.layout.widthForHeight(28);
    for (var i = -2; i <= 2; i++) {
        A.icons.draw(i === 0 ? "alert" : "dot", cx + i * step - 10, cy - 10, 20,
                     { color: i === 0 ? T.warn : T.accent });
    }
}

function menu(c) {
    var q = A.board.cover(view, c.full, "Campo Minado", "A primeira jogada é segura", "Escolha o campo", 164, emblem);
    for (var i = 0; i < MODES.length; i++) {
        var m = MODES[i], y = q.y + i * 64;
        if (A.style.button(m.label, q.x, y, q.w, 36)) {
            modeIdx = i;
            wantNew = true;
            return "jogo";
        }
        UI.text("Melhor tempo: " + (best[m.name] ? fmtTime(best[m.name]) : "--:--"),
                q.x + q.w / 2, y + 39, { role: "caption", align: "center", w: q.w, color: T.textDim });
    }
    if (A.style.button("Como jogar", q.x, q.y + 128, q.w, 36, { variant: "secondary" })) return "ajuda";
}
menu.fps = 20;

function ajuda(c) {
    if (A.panels.detail("help", dialog, c.full, [
        { s: "Como jogar", role: "title" },
        { s: "Toque para abrir uma casa: a primeira jogada nunca é mina. " + "Segure uma casa fechada (ou use o modo bandeira) para marcar. " + "Tocar num número com as bandeiras certas abre os vizinhos. " + "Abra todas as casas sem mina para vencer. O melhor tempo fica " + "salvo por dificuldade.", role: "caption" }
    ])) return A.BACK;
}
ajuda.fps = 15;

function drawPause(c) {
    return A.board.dialog(dialog, c.full, "Pausa", "Partida em pausa", T.accent, "pause");
}

function drawResult(c) {
    return A.board.dialog(dialog, c.full, won ? "Vitória!" : "BOOM!", "Tempo " + fmtTime(elapsed) + " · Melhor " + (best[MODES[modeIdx].name] ? fmtTime(best[MODES[modeIdx].name]) : "--:--"), won ? T.ok : T.err, "end");
}

function jogo(c) {
    nowMs = c.now;
    if (c.entered || wantNew) {
        wantNew = false;
        newGame();
    }
    if (running && !paused && !finished) elapsed = nowMs - startStamp;

    var show = (finished && nowMs - resultAt >= 600);
    showResult = show;
    var overlay = paused || showResult;
    if (overlay && !wasOverlay) UI.invalidate();
    wasOverlay = overlay;

    // toque: tap abre/acorde, segurar marca bandeira
    if (!overlay && !finished) {
        var t = UI.touch();
        if (t.down) {
            if (!wasDown) {
                var p0 = cellAt(t.sx, t.sy);
                holdX = p0 ? p0.x : -1;
                holdY = p0 ? p0.y : -1;
                holdT0 = nowMs;
                holdDone = false;
            } else if (t.moved) {
                holdX = -1;
                holdY = -1;
            } else if (!holdDone && holdX >= 0 &&
                       nowMs - holdT0 >= 420) {
                var hc = board.cell(holdX, holdY);
                if (hc && !hc.open) {
                    toggleFlag(holdX, holdY);
                    holdDone = true;
                }
            }
        } else {
            if (t.released && t.tap && !holdDone) handleTap(t.x, t.y);
            holdX = -1;
            holdY = -1;
            holdDone = false;
        }
        wasDown = t.down;
    } else {
        wasDown = false;
        holdX = -1;
        holdY = -1;
    }

    var sig = stamp + ((finished && nowMs - resultAt < 600) ? ":" + nowMs : "");
    if (!overlay || c.full) {
        view.paint(sig, drawField);
    }

    // HUD: minas, cronometro e melhor tempo
    var m = MODES[modeIdx];
    var rem = board.remaining();
    var remS = (rem < 0 ? "-" + (-rem) : String(rem)) + " minas";
    var record = best[m.name] ? "Recorde " + fmtTime(best[m.name]) : "Sem recorde";
    A.board.hud(view, c.full, remS, fmtTime(elapsed) + (view.side ? "" : " · " + record),
                record, rem === 0 ? T.ok : T.text);
    if (!overlay && !finished) {
        if (A.widgets.iconButton("menu", pauseX, pauseY, 28)) {
            paused = true;
            pauseClock();
            UI.invalidate();
        }
        if (A.style.button(flagMode ? "Bandeira ON" : "Modo cavar",
                           one.x, one.y, one.w, one.h,
                           { variant: flagMode ? "primary" : "secondary" })) {
            flagMode = !flagMode;
            UI.invalidate();
        }
        if (A.style.button("Novo", two.x, two.y, two.w, two.h,
                           { variant: "secondary" })) {
            newGame();
            UI.invalidate();
        }
    }

    if (paused) {
        var pa = drawPause(c);
        if (pa === "resume") {
            paused = false;
            resumeClock();
            UI.invalidate();
        } else if (pa === "restart") {
            paused = false;
            newGame();
            UI.invalidate();
        } else if (pa === "quit") {
            paused = false;
            return A.BACK;
        }
        return;
    }
    if (showResult) {
        var ra = drawResult(c);
        if (ra === "again") {
            newGame();
            UI.invalidate();
        } else if (ra === "menu") {
            return A.BACK;
        }
    }
}
jogo.fps = 30;


A.run({ menu: menu, ajuda: ajuda, jogo: jogo }, "menu");
