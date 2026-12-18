// Tic Tac Toe — jogo da velha no tema do OS. Sem a engine CelerGame:
// CelerKit (app/style/icons/widgets/data) + tabuleiro pintado com System.*
// numa area do app, entao roda tambem na CYD (sem PSRAM). Um jogador com
// tres niveis (minimax no Impossivel) ou dois jogadores no mesmo aparelho;
// placar no Storage (A.data), linha de vitoria riscada, particulas e anel
// no fim. O bot joga por tempo (millis), sem timer extra. ES5 puro.

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.board");
require("celeros.app.panels");
require("celeros.app.icons");
require("celeros.app.widgets");
require("celeros.app.data");

A.init();
var T = A.style.preset("soft");
// A fisica e a grade mantem as unidades originais. Somente o desenho
// e a leitura dos toques passam pela transformacao do campo.
var L = { x: 8, w: 224, bottom: 312 };
var view = A.board.fit({ x: 18, y: 58, w: 204, h: 204 }, false);
var S = view.gfx;
var dialog = A.layout.constrain(view.area, 480);
var pauseX = view.hud.x + view.hud.w - 32;
var pauseY = view.hud.y + (view.side ? view.hud.h - 38 : 4);

var CELL = Math.min(64, Math.floor((L.w - 16) / 3));
var BW = CELL * 3;
var BX = Math.round(120 - BW / 2);
var BY = 64;

var WINS = [
    0, 1, 2, 3, 4, 5, 6, 7, 8,
    0, 3, 6, 1, 4, 7, 2, 5, 8,
    0, 4, 8, 2, 4, 6
];

var board = [0, 0, 0, 0, 0, 0, 0, 0, 0];
var turn = 1, winner = 0, winLine = -1;
var twoPlayers = false, difficulty = 1;
var diffNames = ["Fácil", "Médio", "Impossível"];
var score = { v: 0, d: 0, e: 0 };
var paused = false, showResult = false, resultAt = 0, botAt = 0;
var stamp = 1, nowMs = 0, wantNew = false;
var wasOverlay = false, parts = [];

(function () {
    var sc = A.data.loadState("placar", null);
    if (sc && typeof sc.v === "number" && typeof sc.d === "number" &&
        typeof sc.e === "number") {
        score.v = Math.max(0, Math.floor(sc.v));
        score.d = Math.max(0, Math.floor(sc.d));
        score.e = Math.max(0, Math.floor(sc.e));
        return;
    }
    // migracao 1x do placar da versao CelerGame
    var v = A.data.loadState("velha.v", 0);
    var d = A.data.loadState("velha.d", 0);
    var e = A.data.loadState("velha.e", 0);
    if (typeof v === "number" && typeof d === "number" && typeof e === "number") {
        score.v = Math.max(0, Math.floor(v));
        score.d = Math.max(0, Math.floor(d));
        score.e = Math.max(0, Math.floor(e));
        if (score.v || score.d || score.e) A.data.saveState("placar", score);
    }
})();

function saveScore() { A.data.saveState("placar", score); }

// som misturado quando o firmware tem (API 32); placa muda fica em silencio
function sfx(mel) {
    if (typeof System.sfx === "function") System.sfx(mel);
}

// ------------------------------------------------------------------ regras ---
function checkBoard(b) {
    for (var m = 0; m < 24; m += 3) {
        var v = b[WINS[m]];
        if (v !== 0 && v === b[WINS[m + 1]] && v === b[WINS[m + 2]]) {
            return { who: v, line: m / 3 };
        }
    }
    for (var j = 0; j < 9; j++) if (b[j] === 0) return null;
    return { who: 3, line: -1 };
}

// minimax com poda alfa-beta (mesma escolha otima, bem menos nos na CYD)
function minimax(b, depth, bot, alpha, beta) {
    var r = checkBoard(b);
    if (r) {
        if (r.who === 2) return 10 - depth;
        if (r.who === 1) return depth - 10;
        return 0;
    }
    if (depth > 8) return 0;
    var best = bot ? -99 : 99;
    for (var i = 0; i < 9; i++) {
        if (b[i] !== 0) continue;
        b[i] = bot ? 2 : 1;
        var s = minimax(b, depth + 1, !bot, alpha, beta);
        b[i] = 0;
        if (bot) {
            if (s > best) best = s;
            if (best > alpha) alpha = best;
        } else {
            if (s < best) best = s;
            if (best < beta) beta = best;
        }
        if (beta <= alpha) break;
    }
    return best;
}

function botMove() {
    var empty = [];
    for (var e = 0; e < 9; e++) if (board[e] === 0) empty.push(e);
    if (!empty.length) return -1;
    var choice = -1;
    var rnd = difficulty === 0 ||
              (difficulty === 1 && Math.random() > 0.6);
    if (rnd) {
        choice = empty[Math.floor(Math.random() * empty.length)];
    } else if (empty.length === 9) {
        choice = (Math.random() > 0.5) ? 4
                 : [0, 2, 6, 8][Math.floor(Math.random() * 4)];
    } else {
        var bestScore = -99;
        for (var i = 0; i < empty.length; i++) {
            var spot = empty[i];
            board[spot] = 2;
            var s = minimax(board, 0, false, -99, 99);
            board[spot] = 0;
            if (s > bestScore || (s === bestScore && Math.random() > 0.5)) {
                bestScore = s;
                choice = spot;
            }
        }
    }
    if (choice >= 0) board[choice] = 2;
    return choice;
}

// ------------------------------------------------------------------ estado ---
function ccx(i) { return BX + (i % 3) * CELL + CELL / 2; }
function ccy(i) { return BY + Math.floor(i / 3) * CELL + CELL / 2; }

function resultText() {
    if (winner === 3) return "EMPATE";
    if (twoPlayers) return winner === 1 ? "X VENCEU" : "O VENCEU";
    return winner === 1 ? "VITÓRIA" : "DERROTA";
}
function resultColor() {
    if (winner === 3) return T.textDim;
    if (!twoPlayers && winner === 2) return T.err;
    return T.ok;
}

function spawnEnd(line, color) {
    parts.length = 0;
    var n = (line >= 0) ? 3 : 1;
    for (var k = 0; k < n; k++) {
        var idx = (line >= 0) ? WINS[line * 3 + k] : 4;
        var cx = ccx(idx), cy = ccy(idx);
        for (var j = 0; j < 6; j++) {
            var a = Math.random() * 6.2832;
            var sp = 30 + Math.random() * 30;
            parts.push({ x: cx, y: cy,
                         vx: Math.cos(a) * sp, vy: Math.sin(a) * sp,
                         t0: nowMs, life: 460 + Math.random() * 220,
                         c: color });
        }
    }
}

function finishTurn() {
    var r = checkBoard(board);
    if (!r) return false;
    winner = r.who;
    winLine = r.line;
    if (winner === 3) {
        score.e++;
        sfx([[330, 140]]);
        spawnEnd(-1, T.textDim);
    } else if (winner === 1) {
        score.v++;
        sfx([[523, 90], [659, 90], [784, 160]]);
        if (!twoPlayers) A.toast("NOVO RECORDE!", 1400);
        spawnEnd(winLine, T.ok);
    } else {
        score.d++;
        sfx(twoPlayers ? [[523, 90], [659, 90], [784, 160]]
                       : [[300, 90], [220, 90], [140, 220]]);
        spawnEnd(winLine, twoPlayers ? T.ok : T.err);
    }
    saveScore();
    resultAt = nowMs;
    stamp++;
    UI.invalidate();
    return true;
}

function resetGame() {
    for (var i = 0; i < 9; i++) board[i] = 0;
    turn = 1;
    winner = 0;
    winLine = -1;
    paused = false;
    showResult = false;
    botAt = 0;
    resultAt = 0;
    parts.length = 0;
    stamp++;
}

function animating() {
    return parts.length > 0 ||
           (winner !== 0 && nowMs - resultAt < 560);
}

// ----------------------------------------------------------------- desenho ---
function drawMark(i) {
    var v = board[i];
    if (!v) return;
    var cx = ccx(i), cy = ccy(i);
    var r = Math.round(CELL * 0.22);
    if (v === 1) {
        S.drawWideLine(cx - r, cy - r, cx + r, cy + r, 5, T.accent);
        S.drawWideLine(cx - r, cy + r, cx + r, cy - r, 5, T.accent);
    } else {
        S.fillSmoothCircle(cx, cy, r + 4, T.warn);
        S.fillSmoothCircle(cx, cy, r - 1, T.card);
    }
}

function drawBoard() {
    S.fillSmoothRoundRect(BX - 5, BY - 5, BW + 10, BW + 10, 12, T.card);
    S.drawRoundRect(BX - 5, BY - 5, BW + 10, BW + 10, 12, T.stroke);
    for (var k = 1; k < 3; k++) {
        S.fillRoundRect(BX + k * CELL - 1, BY + 6, 3, BW - 12, 2, T.stroke);
        S.fillRoundRect(BX + 6, BY + k * CELL - 1, BW - 12, 3, 2, T.stroke);
    }
    for (var i = 0; i < 9; i++) drawMark(i);

    if (winLine >= 0) {
        var a = WINS[winLine * 3], b = WINS[winLine * 3 + 2];
        var col = resultColor();
        var ax = ccx(a), ay = ccy(a), bx = ccx(b), by = ccy(b);
        S.drawWideLine(ax, ay, bx, by, 9, S.mixColor(col, T.bg, 55));
        S.drawWideLine(ax, ay, bx, by, 6, col);
    }

    // anel curto do fim (expande e some)
    if (winner !== 0 && nowMs - resultAt < 560) {
        var p = (nowMs - resultAt) / 560;
        S.drawCircle(120, BY + BW / 2, Math.round(12 + 58 * p), T.textDim);
    }

    for (var j = 0; j < parts.length; j++) {
        var pt = parts[j];
        var dt = (nowMs - pt.t0) / 1000;
        S.fillSmoothCircle(Math.round(pt.x + pt.vx * dt),
                           Math.round(pt.y + pt.vy * dt), 2, pt.c);
    }
}

// ------------------------------------------------------------------ telas ----
function totals() {
    return (twoPlayers ? "X " : "Você ") + score.v + " · E " + score.e +
           (twoPlayers ? " · O " : " · Bot ") + score.d;
}

function emblem(cx, cy, size) {
    var d = A.layout.widthForHeight(24);
    A.icons.draw("close", cx - d - 14, cy - 14, 28, { color: T.accent });
    System.drawCircle(cx + d, cy, 11, T.warn);
    System.drawCircle(cx + d, cy, 10, T.warn);
}

function menu(c) {
    var q = A.board.cover(view, c.full, "Jogo da Velha", twoPlayers ? "X · Empates · O" : "Você · Empates · Bot", totals(), 152, emblem);
    var mi = A.widgets.segmented(q.x, q.y, q.w, 32, ["1 jogador", "2 jogadores"], twoPlayers ? 1 : 0);
    if ((mi === 1) !== twoPlayers) { twoPlayers = mi === 1; UI.invalidate(); }
    if (A.style.button(twoPlayers ? "Dois jogadores" : "Nível: " + diffNames[difficulty],
                       q.x, q.y + 38, q.w, 32, { variant: "secondary", disabled: twoPlayers })) {
        difficulty = (difficulty + 1) % 3;
        UI.invalidate();
    }
    if (A.style.button("JOGAR", q.x, q.y + 76, q.w, 38)) {
        wantNew = true;
        return "jogo";
    }
    if (A.style.button("Como jogar", q.x, q.y + 120, q.w, 32, { variant: "secondary" })) return "ajuda";
}
menu.fps = 20;

function ajuda(c) {
    if (A.panels.detail("help", dialog, c.full, [
        { s: "Como jogar", role: "title" },
        { s: "Cada jogador marca uma casa vazia; X começa. Alinhe três na " + "horizontal, vertical ou diagonal para vencer. Em 1 jogador, a " + "dificuldade escolhe o bot: Fácil sorteia, Médio às vezes erra e " + "Impossível nunca perde. Em 2 jogadores, X e O se revezam no " + "mesmo aparelho. O placar fica salvo.", role: "caption" }
    ])) return A.BACK;
}
ajuda.fps = 15;

function drawPause(c) {
    return A.board.dialog(dialog, c.full, "Pausa", "Partida em pausa", T.accent, "pause");
}

function drawResult(c) {
    return A.board.dialog(dialog, c.full, resultText(), totals(), resultColor(), "end");
}

function jogo(c) {
    nowMs = c.now;
    if (c.entered || wantNew) {
        wantNew = false;
        resetGame();
    }

    // vez do bot: jogada por tempo (sem timer extra)
    if (!paused && !winner && !twoPlayers && turn === 2 && botAt &&
        nowMs >= botAt) {
        botAt = 0;
        if (botMove() >= 0) {
            stamp++;
            sfx([[523, 40]]);
            if (!finishTurn()) turn = 1;
        }
    }

    var show = (winner !== 0 && nowMs - resultAt >= 700);
    showResult = show;
    var overlay = paused || showResult;
    if (overlay) {
        parts.length = 0;
        if (!wasOverlay) UI.invalidate();
    }
    wasOverlay = overlay;

    // toque numa casa vazia (so na vez do humano)
    if (!overlay && !winner) {
        var t = UI.touch();
        if (t.tap && view.contains(t.x, t.y)) {
            var gx = Math.floor((view.localX(t.x) - BX) / CELL);
            var gy = Math.floor((view.localY(t.y) - BY) / CELL);
            if (gx >= 0 && gx < 3 && gy >= 0 && gy < 3) {
                var idx = gy * 3 + gx;
                var humano = twoPlayers || turn === 1;
                if (humano && board[idx] === 0) {
                    board[idx] = turn;
                    stamp++;
                    sfx([[523, 40]]);
                    if (!finishTurn()) {
                        turn = turn === 1 ? 2 : 1;
                        if (!twoPlayers && turn === 2) botAt = nowMs + 320;
                    }
                }
            }
        }
    }

    var sig = stamp + (animating() ? ":" + nowMs : "");
    if (!overlay || c.full) {
        view.paint(sig, drawBoard);
    }

    // HUD
    var status, scol;
    if (winner !== 0) {
        status = resultText();
        scol = resultColor();
    } else if (twoPlayers) {
        status = "Vez do " + (turn === 1 ? "X" : "O");
        scol = turn === 1 ? T.accent : T.warn;
    } else {
        status = turn === 1 ? "Sua vez (X)" : "Bot pensando...";
        scol = turn === 1 ? T.accent : T.warn;
    }
    A.board.hud(view, c.full, status, totals(), "Toque numa casa", scol);
    if (!overlay && !winner) {
        if (A.widgets.iconButton("menu", pauseX, pauseY, 28)) {
            paused = true;
            botAt = 0;
            UI.invalidate();
        }
    }

    if (paused) {
        var pa = drawPause(c);
        if (pa === "resume") {
            paused = false;
            if (!twoPlayers && !winner && turn === 2) botAt = nowMs + 300;
            UI.invalidate();
        } else if (pa === "restart") {
            resetGame();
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
            resetGame();
            UI.invalidate();
        } else if (ra === "menu") {
            return A.BACK;
        }
    }
}
jogo.fps = 30;

A.run({ menu: menu, ajuda: ajuda, jogo: jogo }, "menu");
