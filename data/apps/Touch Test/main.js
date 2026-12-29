// CelerOS Touch Test — valida display (barras RGB + rampa de cinza), touch
// (rastro continuo, coords vivas, min/max), MULTITOUQUE (API 43: um rastro
// por dedo, dedos simultaneos, distancia de pinch e pressao) e a topbar
// custom da API 6. Card de informacoes do aparelho e faixa de sistema com
// chips (+ e Limpar). Na API 70 os botoes ficam no proprio canvas.
//
// 2.0.0 — visual do CelerKit: tokens do A.style,
// areas estaticas desenhadas na abertura e ao limpar (barras, rampa, card do
// aparelho e instrucao) e o rastro dos dedos desenhado direto no vidro a
// cada quadro. UMA leitura de toque por frame: System.getTouches (indice 0 =
// primario) e, em firmware sem multitoque, System.getTouch. A cor de cada
// dedo vem do tema (nada de RGB fixo fora das barras de teste, que sao o
// proprio alvo do teste).
//
// O app NAO usa A.run/UI.begin: o UI.begin consome um quadro de toque pelo
// System.getTouch e o multitoque precisa do getTouches — duas leituras por
// frame comeriam o pouso dos dedos. O frame e este laco com System.delay.

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.layout");
A.init({ navigation: true });

var T = A.style.T;
var L = A.layout.bounds({ top: A.navigation ? 32 : 26 });
var LX = L.x, LW = L.w;
var W = System.screenWidth();
var line = System.fontHeight(1) + 2;
var infoH = 5 * line + 12;
var statsH = 4 * line + 12;
var statsY = L.y + L.h - statsH;
var barsH = Math.max(40, Math.floor((statsY - L.y - infoH) * 0.34));
var infoY = L.y + barsH + 4;
var drawY = infoY + infoH + 5;
var drawH = statsY - drawY - 5;

if (typeof System.keepAwake === "function") {
    try { System.keepAwake(300000); } catch (e0) {}
}

var multi = typeof System.getTouches === "function";   // API 43

var touches = 0;
var samples = 0;
var minX = 9999, maxX = -1, minY = 9999, maxY = -1;
var rate = 0;
var lastPt = { x: 0, y: 0 };
var trail = {};       // id do dedo -> ultima posicao
var ativo = {};       // ids pressionados agora (deteccao de pousada nova)
var dedos = 0;        // dedos simultaneos agora
var maxDedos = 0;     // recorde da sessao
var pinchD = 0;       // distancia entre os 2 primeiros dedos (px)
var pressao = 0;      // tamanho/pressao do dedo primario (0 = sem dado)

// cor por dedo: o rastro de cada um numa cor do TEMA (5 dedos)
var CORES = [T.accent, T.ok, T.warn, T.err, T.text];
var BLANCO = System.color(255, 255, 255);

function fmtBar() {
    return "Toques: " + touches + "  amostras/s: " + rate;
}

function info() {
    var i = System.getInfo();
    var kb = function (n) { return n >= 1024 ? Math.round(n / 1024) + "KB" : n + "B"; };
    return [
        "CelerOS " + System.getOSVersion() + "  API " + System.getAPILevel(),
        i.chipModel + " x" + i.chipCores + " @" + i.cpuFreqMHz + "MHz",
        "RAM " + kb(i.freeRAM) + "/" + kb(i.totalRAM) +
            (i.totalPSRAM ? "  PSRAM " + kb(i.freePSRAM) : ""),
        i.idfVersion
    ];
}

function dist2(a, b) {
    var dx = b.x - a.x, dy = b.y - a.y;
    return Math.sqrt(dx * dx + dy * dy);
}

// ---- areas estaticas ----------------
function drawBars() {
    // As faixas de calibracao cobrem o vidro de ponta a ponta.
    var colors = [System.color(255, 0, 0), System.color(0, 255, 0), System.color(0, 0, 255), BLANCO];
    var grayH = Math.floor(barsH / 6), rgbH = barsH - 2 * grayH - 2;
    for (var i = 0; i < colors.length; i++)
        System.fillRect(i * W / 4, L.y, W / 4, rgbH, colors[i]);
    for (var g = 0; g < 16; g++) {
        var v = g * 17;
        System.fillRect((g % 8) * W / 8, L.y + rgbH + 2 + Math.floor(g / 8) * grayH,
                        W / 8, grayH, System.color(v, v, v));
    }
}

function drawInstr() {
    System.drawRoundRect(LX, drawY, LW, drawH, 9, T.stroke);
    System.setTextColor(T.textDim);
    var hint = multi ? "Arraste com um ou mais dedos" : "Arraste um dedo";
    if (System.textWidth(hint, 1) > LW - 12) hint = "Arraste aqui";
    System.drawString(hint, LX + (LW - System.textWidth(hint, 1)) / 2,
                      drawY + (drawH - line) / 2, 1);
}

function drawInfo() {
    System.fillRoundRect(LX, infoY, LW, infoH, 10, T.card);
    System.setTextColor(T.accent);
    System.drawString("Dispositivo", LX + 8, infoY + 6, 1);
    var inf = info();
    System.setTextColor(T.text);
    for (var i = 0; i < inf.length; i++) {
        var value = String(inf[i] || "");
        if (System.textWidth(value, 1) > LW - 16 && value.indexOf("  PSRAM") > 0)
            value = value.replace(/\/[^ ]+  PSRAM/, " · PSRAM");
        if (System.textWidth(value, 1) > LW - 16) {
            while (value && System.textWidth(value + "...", 1) > LW - 16) value = value.slice(0, -1);
            value += "...";
        }
        System.drawString(value, LX + 8, infoY + 6 + (i + 1) * line, 1);
    }
}

var needStatic = true;
function paintStatic() {
    drawBars();
    drawInfo();
    drawInstr();
}

function statLine(index, label, value) {
    var y = statsY + 7 + index * line;
    if (System.textWidth(label + " " + value, 1) > LW - 14) value = value.replace(/ /g, "");
    System.setTextColor(T.textDim);
    System.drawString(label, LX + 7, y, 1);
    System.setTextColor(index ? T.text : T.accent);
    System.drawString(value, LX + LW - 7 - System.textWidth(value, 1), y, 1);
}
function drawStats() {
    System.fillRoundRect(LX, statsY, LW, statsH, 9, T.card);
    statLine(0, "Posição", "x " + lastPt.x + "  y " + lastPt.y);
    statLine(1, "Faixa", maxX < 0 ? "-" : "x " + minX + "-" + maxX + "  y " + minY + "-" + maxY);
    statLine(2, "Pressão " + (pressao || "-"), pinchD ? Math.round(pinchD) + " px" : "Distância -");
    statLine(3, "Dedos " + dedos + " / " + maxDedos, rate + " amostras/s");
}

function marcar(p) {
    samples++;
    if (!ativo[p.id]) {
        ativo[p.id] = true;
        touches++;
        if (p.id === 0) {
            System.print("TouchTest: x=" + p.x + " y=" + p.y);
            redraw = true;
        }
    }
    if (A.navigation && p.y < 32) { delete trail[p.id]; return; }
    var c = CORES[p.id % CORES.length];
    var ant = trail[p.id];
    if (ant) System.drawLine(ant.x, ant.y, p.x, p.y, c);
    var rad = 2 + Math.min(6, Math.floor((p.size || 0) / 32));
    System.fillCircle(p.x, p.y, rad, c);
    trail[p.id] = { x: p.x, y: p.y };
    if (p.x < minX) minX = p.x;
    if (p.x > maxX) maxX = p.x;
    if (p.y < minY) minY = p.y;
    if (p.y > maxY) maxY = p.y;
}

// faixa do sistema: texto custom + chips (API 6)
var chip = "", held = false, command = "";
function drawBar() {
    if (!A.navigation) { System.topbarText(fmtBar()); return; }
    System.fillRect(0, 0, W, 32, T.card);
    System.setTextColor(T.text);
    System.drawString("Toques " + touches, 6, 10, 1);
    System.setTextColor(T.accent);
    System.drawString("+10", W - 107, 10, 1);
    System.drawString("Limpar", W - 58, 10, 1);
}
// A barra e o campo compartilham a mesma amostra. Capturar ate soltar,
// cancelar ao arrastar e nunca registrar o toque de um botao como medida.
function hit(p) {
    return !p || p.y >= 32 || p.x < W - 118 ? "" : p.x < W - 68 ? "+" : "Limpar";
}
if (!A.navigation) System.topbarButtons(["+", "Limpar"]);
System.fillScreen(T.bg);
drawBar();

var rateWin = System.millis();
var redraw = false;
var prevDedos = 0;

while (true) {
    var ts = null;
    var prim = null;
    if (multi) {
        ts = System.getTouches();          // UNICA leitura do frame (id 0 = primario)
        if (ts.length) prim = ts[0];
    } else {
        var t1 = System.getTouch();
        if (t1.touched) prim = { id: 0, x: t1.x, y: t1.y, size: 0 };
    }
    if (A.navigation) {
        if (!held && prim && prim.y < 32) chip = hit(prim) || "-";
        held = !!prim;
        if (chip && prim) {
            if (hit(prim) !== chip || (multi && ts.length > 1)) chip = "-";
            System.delay(10);
            continue;
        }
        command = chip;
        chip = "";
    }
    dedos = prim ? (multi ? ts.length : 1) : 0;
    if (dedos > maxDedos) maxDedos = dedos;
    pinchD = (multi && ts.length >= 2) ? dist2(ts[0], ts[1]) : 0;

    if (multi) {
        var vivos = {};
        for (var i = 0; i < ts.length; i++) {
            vivos[ts[i].id] = true;
            marcar(ts[i]);
        }
        for (var k in trail) if (!vivos[k]) delete trail[k];
        for (var k2 in ativo) if (!vivos[k2]) delete ativo[k2];
        pressao = prim ? (prim.size || 0) : 0;
    } else if (prim) {
        marcar(prim);
        pressao = 0;
    } else {
        delete ativo[0];
        delete trail[0];
        pressao = 0;
    }
    if (prim) { lastPt.x = prim.x; lastPt.y = prim.y; redraw = true; }
    if (dedos !== prevDedos) { prevDedos = dedos; redraw = true; }
    if (redraw) {
        drawBar();
        drawStats();
        redraw = false;
    }

    var now = System.millis();
    if (now - rateWin >= 1000) {
        rate = samples;          // amostras no ultimo segundo
        samples = 0;
        rateWin = now;
        drawBar();
        drawStats();
    }

    // chips da faixa: "+" soma 10, "Limpar" zera tudo e redesenha o fundo
    var id = A.navigation ? command : System.topbarPop();
    if (id === "+") {
        touches += 10;
        drawBar();
        redraw = true;
    } else if (id === "Limpar") {
        touches = 0;
        minX = minY = 9999; maxX = maxY = -1;
        trail = {};
        ativo = {};
        maxDedos = 0;
        pinchD = 0;
        pressao = 0;
        System.fillScreen(T.bg);
        samples = rate = dedos = prevDedos = 0;
        rateWin = now;
        lastPt = { x: 0, y: 0 };
        needStatic = true;
        drawBar();
        redraw = true;
    }

    if (needStatic) {
        needStatic = false;
        paintStatic();
        drawStats();
    }

    System.delay(10);
}
