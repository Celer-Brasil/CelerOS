// CelerOS Snake — classico da cobrinha no CelerKit UI 2.0. HUD em card
// (placar, recorde e nivel), tabuleiro pintado em A.custom (redesenha so o
// retangulo do campo; UI.custom nativo nas S3), pausa e fim de jogo em painel,
// swipe vira e toque pausa. Fruta dourada a cada 5 frutas (+3, pisca e
// expira). Recorde persistido em /local/config_snake_hi.txt. ES5 (Duktape).

var A = require("celeros.app");
require("celeros.app.layout");
require("celeros.app.style");
A.init({ navigation: true });
var T = A.style.T;
// nucleo antigo (hub 1.1.0) sem A.custom: cai no desenho direto do quadro
var CUSTOM = !!(A.custom && A.custom.call);

// A grade logica e a mesma em todos os aparelhos. Arredonde as bordas
// de cada celula separadamente para distribuir os pixels restantes.
var area = A.layout.bounds();
var side = A.layout.columns(area, 310, 6) >= 2;
var caps = A.caps.probe();
var aspect = caps.h * System.screenWidth() / (caps.w * System.screenHeight());
var COLS = 18, ROWS = 20;
var capH = UI.lineHeight("caption");
var hudH = UI.lineHeight("body") + capH + 14;
var top = area.y + (side ? 0 : hudH + 5);
var avail = area.h - (side ? 0 : hudH + capH + 14);
var ch = Math.min(avail / ROWS, (area.w - (side ? 82 : 0)) / (COLS * aspect));
var cw = ch * aspect;
var BW = Math.round(COLS * cw), BH = Math.round(ROWS * ch);
var BX = area.x + (side ? 0 : Math.floor((area.w - BW) / 2));
var BY = top + Math.floor((avail - BH) / 2);
var hudX = side ? BX + BW + 6 : area.x, hudW = area.w + area.x - hudX;
var foodR = Math.max(2, Math.floor(Math.max(cw, ch) * .34));
var dialog = A.layout.constrain(area, 490);
var HI_FILE = "/local/config_snake_hi.txt";
var GOLD_EVERY = 5;
var GOLD_MS = 7000;

// Som: System.sfx (API 32) nao trava; firmware antigo cai no playTone
var somFn = typeof System.sfx === "function" ? System.sfx :
            (typeof System.playTone === "function" ? System.playTone : null);
function tone(hz, ms) { if (somFn) { try { somFn([[hz, ms]]); } catch (e) {} } }
function tune(notes) { if (somFn) { try { somFn(notes); } catch (e) {} } }
if (typeof System.keepAwake === "function") {
    try { System.keepAwake(120000); } catch (e0) {}
}

var hi = 0;
try {
    var raw = FS.readTextFile(HI_FILE);
    if (raw) { var p = parseInt(raw, 10); if (!isNaN(p)) hi = p; }
} catch (e1) {}

// ---- estado ---------------------------------------------------------------
var snake, dir, nextDir, food, gold, score, interval, state, growPending;
var fruits, goldUntil, newRecord, tick, countUntil, lastTick;
var sheetKind = 0;

function reset() {
    var x0 = Math.floor(COLS / 2), y0 = Math.floor(ROWS / 2);
    snake = [{ x: x0, y: y0 }, { x: x0 - 1, y: y0 }, { x: x0 - 2, y: y0 }];
    dir = { dx: 1, dy: 0 };
    nextDir = null;
    score = 0;
    interval = 220;
    growPending = 0;
    fruits = 0;
    gold = null;
    goldUntil = 0;
    newRecord = false;
    tick = 0;
    state = "count";
    countUntil = System.millis() + 1500;
    lastTick = System.millis();
    spawnFood();
    UI.invalidate();
}
function level() { return 1 + Math.floor((220 - interval) / 6); }

function onSnake(x, y) {
    for (var i = 0; i < snake.length; i++) {
        if (snake[i].x === x && snake[i].y === y) return true;
    }
    return false;
}
function busyCell(x, y) {
    return onSnake(x, y) || (food && food.x === x && food.y === y) ||
           (gold && gold.x === x && gold.y === y);
}
function freeCell() {
    for (var tries = 0; tries < 300; tries++) {
        var x = Math.floor(Math.random() * COLS);
        var y = Math.floor(Math.random() * ROWS);
        if (!busyCell(x, y)) return { x: x, y: y };
    }
    for (var j = 0; j < ROWS; j++) {
        for (var i = 0; i < COLS; i++) if (!busyCell(i, j)) return { x: i, y: j };
    }
    return null;
}
function spawnFood() {
    food = freeCell();
    if (!food) { state = "over"; openSheet(2); }
}
function spawnGold() {
    var c = freeCell();
    if (!c) return;
    gold = c;
    goldUntil = System.millis() + GOLD_MS;
}

function saveHi() {
    if (score > hi) {
        hi = score;
        newRecord = true;
        try { FS.writeTextFile(HI_FILE, String(hi)); } catch (e) {}
        tune([[880, 90], [1320, 120]]);
    }
}

// ---- passo ----------------------------------------------------------------
function die() {
    tone(150, 220);
    saveHi();
    state = "over";
    openSheet(2);
}
function step() {
    if (nextDir) {
        if (!(nextDir.dx === -dir.dx && nextDir.dy === -dir.dy)) dir = nextDir;
        nextDir = null;
    }
    var head = { x: snake[0].x + dir.dx, y: snake[0].y + dir.dy };
    if (head.x < 0 || head.x >= COLS || head.y < 0 || head.y >= ROWS) return die();
    if (onSnake(head.x, head.y)) {
        var tail = snake[snake.length - 1];
        if (!(growPending === 0 && tail.x === head.x && tail.y === head.y)) return die();
    }
    var ate = 0;
    if (food && head.x === food.x && head.y === food.y) ate = 1;
    else if (gold && head.x === gold.x && head.y === gold.y) ate = 3;

    snake.unshift(head);
    if (ate > 0) {
        if (ate === 3) gold = null;
        fruits++;
        score += ate;
        if (score > hi) newRecord = true;
        growPending += ate + 1;
        interval = Math.max(90, 220 - fruits * 6);
        tone(ate === 3 ? 990 : 660, ate === 3 ? 70 : 45);
        if (fruits % GOLD_EVERY === 0 && !gold) spawnGold();
        if (ate === 1) spawnFood();
    } else if (growPending > 0) {
        growPending--;
    } else {
        snake.pop();
    }
    if (gold && System.millis() > goldUntil) gold = null;
    tick++;
}

// ---- desenho do tabuleiro (A.custom pinta tudo com System.*) ---------------
function drawBoard(x, y, w, h) {
    var now = System.millis();
    System.fillRect(x, y, w, h, T.card);
    System.drawRoundRect(x, y, w, h, 10, T.stroke);

    var i, cx, cy;
    for (i = 0; i < snake.length; i++) {
        cx = Math.round(snake[i].x * cw);
        cy = Math.round(snake[i].y * ch);
        var tw = Math.round((snake[i].x + 1) * cw) - cx;
        var th = Math.round((snake[i].y + 1) * ch) - cy;
        System.fillRoundRect(x + cx, y + cy, tw - 1, th - 1, 2,
                             i === 0 ? T.ok : T.accent);
    }
    if (food) {
        System.fillSmoothCircle(x + Math.round((food.x + .5) * cw),
                                y + Math.round((food.y + .5) * ch), foodR, T.err);
    }
    if (gold && Math.floor(now / 220) % 2 === 0) {
        System.fillSmoothCircle(x + Math.round((gold.x + .5) * cw),
                                y + Math.round((gold.y + .5) * ch), foodR + 1, T.warn);
    }
    if (state === "count") {
        var n = Math.ceil((countUntil - now) / 500);
        if (n > 3) n = 3;
        System.setTextDatum(5);                    // MC
        System.setTextColor(T.accent, T.card);
        System.drawString(String(n), x + w / 2, y + Math.round(h * .3), 4);
        System.setTextDatum(0);
    }
}

// ---- sheets ----------------------------------------------------------------
function openSheet(k) { sheetKind = k; UI.invalidate(); }

function menu(c) {
    var paused = sheetKind === 1;
    var title = paused ? "Pausado" : snake.length >= COLS * ROWS ? "Você venceu!" : "Fim de jogo";
    var r = dialog, h = Math.min(214, r.h), y = r.y + Math.floor((r.h - h) / 2);
    var t = UI.touch(), outside = t.tap && (t.x < r.x || t.x >= r.x + r.w || t.y < y || t.y >= y + h);
    A.style.card(r.x, y, r.w, h, { full: c.full, draw: function (q) {
        var cy = q.y;
        UI.text(title, 120, cy, { role: "title", align: "center", bg: q.bg, w: q.w, lines: 1 });
        cy += UI.lineHeight("title") + 8;
        cy += UI.text("Nível " + level() + " · " + score + " pontos", 120, cy,
                      { align: "center", bg: q.bg, w: q.w }) + 3;
        UI.text(newRecord ? "Novo recorde!" : "Recorde " + hi, 120, cy,
                { role: "caption", align: "center", color: newRecord ? T.ok : T.textDim, bg: q.bg });
        var go = A.style.button(paused ? "Continuar" : "Jogar de novo", q.x, q.y + q.h - 88, q.w, 44);
        var other = A.style.button(paused ? "Reiniciar" : "Sair", q.x, q.y + q.h - 38, q.w, 38,
                                   { variant: "ghost" });
        if (other && !paused) System.exitApp();
        if (go || outside || other) {
            if (!paused || other) reset();
            sheetKind = 0;
            lastTick = System.millis();
            UI.invalidate();
        }
    }});
}

// ---- tela ------------------------------------------------------------------
reset();

A.run({
    main: function (c) {
        if (sheetKind) return menu(c);
        var now = System.millis();
        A.style.card(hudX, area.y, hudW, side ? area.h : hudH, { full: c.full, pad: 5, draw: function (r) {
            var y = r.y;
            y += UI.text("Pontos " + score, r.x, y, { role: side ? "title" : "body",
                         color: T.text, bg: r.bg, w: side ? r.w : r.w - 66, lines: 1, id: "pts" }) + 3;
            UI.text("Rec " + hi, side ? r.x : r.x + r.w, side ? y + 8 : r.y + 2,
                    { role: "caption", align: side ? "left" : "right", w: side ? r.w : 64,
                      color: newRecord ? T.ok : T.textDim, bg: r.bg, id: "hi" });
            UI.text("Nv " + level() + " · " + (state === "play" ? "jogando" : "preparar"),
                    r.x, side ? y + capH + 20 : y,
                    { role: "caption", color: T.textDim, bg: r.bg, w: r.w, lines: 1, id: "lvl" });
            if (side) UI.text("Deslize para virar. Toque para pausar.", r.x, r.y + r.h - 4 * capH,
                              { role: "caption", color: T.textDim, bg: r.bg, w: r.w, lines: 4 });
        }});

        // Distancia do gesto em unidades fisicas iguais nos dois eixos.
        var t = UI.touch();
        if (t.released && state === "play") {
            var dx = (t.x - t.sx) / aspect, dy = t.y - t.sy;
            if (Math.abs(dx) < 12 && Math.abs(dy) < 12) {
                openSheet(1);            // toque seco: pausa
            } else if (Math.abs(dx) > Math.abs(dy)) {
                nextDir = { dx: dx > 0 ? 1 : -1, dy: 0 };
            } else {
                nextDir = { dx: 0, dy: dy > 0 ? 1 : -1 };
            }
        }
        if (state === "count" && now >= countUntil) {
            state = "play";
            lastTick = now;
        } else if (state === "play" && now - lastTick >= interval) {
            lastTick = now;
            step();
        }

        // tabuleiro (so repinta quando o passo/pisca muda)
        var sig = (state + "|" + tick + "|" + (gold ? Math.floor(now / 220) % 2 : 9) +
                   "|" + (state === "count" ? Math.ceil((countUntil - now) / 500) : 0));
        if (CUSTOM) {
            A.custom("snake", BX, BY, BW, BH, sig, drawBoard,
                     { bg: T.card, clear: true });
        } else {
            drawBoard(BX, BY, BW, BH);
        }

        if (!side) UI.text("deslize vira · toque pausa", 120, area.y + area.h - capH,
                           { role: "caption", align: "center", color: T.textDim,
                             w: area.w, lines: 1, id: "hint" });
    }
}, "main", { fps: 30 });
