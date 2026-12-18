// Gamepad 1.0 — tester do gamepad Bluetooth LE HID (API 57) no CelerKit UI.
//
// Pareia um pad HID (Xbox One S/Series, 8bitdo em modo BLE) pela API BT
// crua com a dep celeros.gamepad fazendo o parser do descriptor HID; mostra
// sticks, dpad, botoes, gatilhos e bateria ao vivo e dispara rumble.
//
// DualShock 4/DualSense/Switch Pro NAO funcionam aqui: sao Bluetooth
// CLASSIC e o radio do S3 nao tem BR/EDR. Sem BT no build (CYD e cia) o
// objeto BT nem existe e o app explica em vez de estourar.

var A = require("celeros.app");
require("celeros.app.style");
var G = require("celeros.gamepad");

A.init();
var T = A.style.T;
require("celeros.app.layout");
var area = A.layout.bounds({ top: 40 });
var scan = A.layout.constrain(area, 740);
var LX = scan.x, LW = scan.w, BOT = area.y + area.h;
var capH = UI.lineHeight("caption");
var axes = { x: area.x, y: area.y, w: area.w, h: Math.floor(area.h * 0.31) };
var keys = { x: area.x, y: axes.y + axes.h + 5, w: area.w, h: BOT - axes.y - axes.h - 94 };
var triggers = { x: area.x, y: BOT - 85, w: area.w, h: 20 };
var keyNames = ["a", "b", "x", "y", "l1", "r1", "ls", "rs", "select", "start", "guide"];
var keyLabels = ["A", "B", "X", "Y", "L1", "R1", "LS", "RS", "SEL", "Start", "OS"];

var HAS_BT = typeof BT !== "undefined";
var HAS_PADBUS = typeof Input !== "undefined" && typeof Input.padState === "function";
var gp = null;            // Gamepad da dep (null = desconectado)
var pads = [];            // resultado do ultimo scan
var st = null;            // ultimo estado normalizado do pad
var busyMsg = "";

// nomes dos bits do canal Input.pad (doc: InputBus.h) — a mesma tabela do
// driver Controle BT; com o driver rodando ele drena o BT.read cru, entao o
// tester mostra a VISAO DO OS (Input.padState) em vez de brigar pela fila
var BITS = { a: 1, b: 2, x: 4, y: 8, l1: 16, r1: 32, l2: 64, r2: 128,
             select: 256, start: 512, guide: 1024, ls: 2048, rs: 4096 };
var DPAD_BITS = ["n", "e", "s", "w"];
function doCanal(ps) {
    var b = {}, nomes = [];
    for (var k in BITS) {
        if ((ps.buttons & BITS[k]) !== 0) { b[k] = true; nomes.push(k); }
    }
    var d = "";
    for (var i = 0; i < 4; i++) {
        if ((ps.dpad & (1 << i)) !== 0) d += DPAD_BITS[i];
    }
    return {
        lx: ps.lx / 127, ly: ps.ly / 127, rx: ps.rx / 127, ry: ps.ry / 127,
        l2: (ps.buttons & BITS.l2) ? 1 : 0, r2: (ps.buttons & BITS.r2) ? 1 : 0,
        dpad: d, buttons: b, b: nomes, pressed: [], released: [], battery: -1
    };
}

function phaseInfo() {
    if (!HAS_BT) return "sem BT neste firmware/placa";
    var s = BT.state();
    if (s.phase === "error") return "erro: " + (s.err || "?");
    if (s.phase === "connecting") return "conectando...";
    if (s.phase === "ready") return "pronto: " + (s.name || s.addr);
    return "Pronto para procurar";
}

// ---------------------------------------------------------------- live --
function center(text, cx, cy, color) {
    System.setTextDatum(5);
    System.setTextColor(color);
    System.drawString(text, cx, cy, 1);
    System.setTextDatum(0);
}

function axis(i, label, vx, vy) {
    var r = A.layout.cell(axes, 3, 1, i, 5);
    var cx = r.x + Math.floor(r.w / 2), cy = r.y + Math.floor((r.h - capH) / 2);
    var radius = Math.floor((r.h - capH - 10) / 2);
    var norm = Math.max(1, Math.sqrt(vx * vx + vy * vy));
    var dx = Math.round(A.layout.widthForHeight(radius - 5) * vx / norm);
    var dy = Math.round((radius - 5) * vy / norm);
    A.custom("axis" + i, r.x, r.y, r.w, r.h, dx + "/" + dy, function () {
        System.fillRoundRect(r.x, r.y, r.w, r.h, 9, T.card);
        System.drawCircle(cx, cy, radius, T.stroke);
        System.drawCircle(cx, cy, 2, T.stroke);
        System.fillCircle(cx + dx, cy + dy, 5, dx || dy ? T.ok : T.textDim);
        center(label, cx, r.y + r.h - Math.floor(capH / 2) - 2, T.textDim);
    }, { clear: true, bg: T.bg });
}

function key(i, down) {
    var cell = A.layout.cell(keys, 6, 2, i, 3);
    // Fundo e rotulo pertencem ao mesmo slot: o realce precisa mudar
    // tambem quando o firmware so redesenha o botao que mudou.
    A.custom("key" + i, cell.x, cell.y, cell.w, cell.h, down ? "1" : "0", function (x, y, w, h) {
        System.fillRoundRect(x, y, w, h, 6, down ? T.ok : T.raised);
        center(keyLabels[i], x + Math.floor(w / 2), y + Math.floor(h / 2), down ? T.bg : T.text);
    }, { clear: false });
}

function trigger(index, value) {
    var r = A.layout.cell(triggers, 2, 1, index, 8);
    UI.text(index ? "R2" : "L2", r.x, r.y, { role: "caption", color: T.textDim });
    UI.progress(r.x + 20, r.y + Math.floor(capH / 2) - 3, r.w - 20, 6,
                Math.round(Math.max(0, Math.min(1, value)) * 100));
}

function telaLive() {
    var s = BT.state();
    if (s.phase !== "ready") {
        gp = st = null;
        A.toast("pad desconectado");
        return A.BACK;
    }
    var h = A.header(gp ? gp.name : "Gamepad", { sub: "BLE HID" });
    if (h) {
        G.disconnect();
        gp = null;
        UI.invalidate();
        return A.BACK;
    }

    // visao do OS primeiro (funciona com o driver Controle BT rodando — ele
    // drena o BT.read cru); sem driver/sem canal, drena o pad direto
    if (HAS_PADBUS) {
        var ps = Input.padState();
        if (ps.seq > 0) st = doCanal(ps);
        else st = gp.poll() || st;
    } else {
        st = gp.poll() || st;
    }

    var dp = st ? st.dpad || "" : "";
    axis(0, "L", st ? st.lx : 0, st ? -st.ly : 0);
    axis(1, "Direção", dp.indexOf("e") >= 0 ? 1 : dp.indexOf("w") >= 0 ? -1 : 0,
         dp.indexOf("s") >= 0 ? 1 : dp.indexOf("n") >= 0 ? -1 : 0);
    axis(2, "R", st ? st.rx : 0, st ? -st.ry : 0);
    trigger(0, st ? st.l2 : 0);
    trigger(1, st ? st.r2 : 0);
    var b = st ? st.buttons : {};
    for (var i = 0; i < keyNames.length; i++) key(i, b[keyNames[i]]);
    var extras = [];
    if (st && st.b) for (var k = 0; k < st.b.length; k++) {
        if (keyNames.indexOf(st.b[k]) < 0 && st.b[k] !== "l2" && st.b[k] !== "r2") extras.push(st.b[k]);
    }
    // status + rumble
    var bat = s.battery >= 0 ? "bateria " + s.battery + "%" : "bateria indisponível";
    UI.text(bat + " · " + s.rssi + " dBm" + (extras.length ? " · " + extras.join(" ") : ""), LX, BOT - 62, { role: "caption", color: T.textDim, w: LW, lines: 1 });
    if (A.style.button("Rumble", LX, BOT - 40, LW, 40)) {
        gp.rumble(0.3, 1.0, 400);
    }
}
telaLive.fps = 30;

// ---------------------------------------------------------------- pads --
function telaPads() {
    var h = A.header("Gamepad", { sub: "Bluetooth LE HID" });
    if (h) return A.BACK;

    if (!HAS_BT) {
        A.style.card(LX, 46, LW, 92, { draw: function (c) {
            UI.text("Sem gamepad BT", c.x, c.y, { role: "title", w: c.w, lines: 1 });
            UI.text("Este firmware/placa nao tem o host BLE HID (API 57). O teste roda no SmartDisplay e no watch, com a permissao \"input\".",
                    c.x, c.y + 22, { role: "caption", color: T.textDim, w: c.w, lines: 4 });
        }});
        UI.text("DualShock 4 nao funciona: e Bluetooth CLASSIC e o radio do S3 nao tem BR/EDR. Pads BLE: Xbox One S/Series e 8bitdo em modo BLE.",
                LX, 146, { role: "caption", color: T.warn, w: LW, lines: 4 });
        return;
    }

    // status do host
    A.style.card(LX, 46, LW, 40, { draw: function (c) {
        UI.text(phaseInfo(), c.x, c.y, { role: "caption", color: T.textDim, w: c.w, lines: 2 });
    }});

    if (A.style.button(busyMsg ? busyMsg : "Procurar pads", LX, 94, LW, 38, { variant: "filled" })) {
        busyMsg = "escaneando...";
        UI.invalidate();
        G.scan(3000);
        pads = G.pads();
        busyMsg = "";
        UI.invalidate();
        if (!pads.length) A.toast("nenhum pad HID achado");
    }

    // lista do ultimo scan
    var rows = [];
    for (var i = 0; i < pads.length; i++) {
        rows.push({
            label: pads[i].name || pads[i].addr,
            sub: pads[i].addr + " · " + pads[i].rssi + " dBm" +
                 (pads[i].gamepad ? " · gamepad" : " · HID"),
            right: pads[i].gamepad ? "BLE" : ""
        });
    }
    if (!rows.length) {
        UI.text("Ative o pareamento do controle e toque em Procurar pads.",
                LX, 142, { role: "caption", color: T.textDim, w: LW, lines: 4 });
    }
    var bon = BT.paired() || [];
    var sel = rows.length ? UI.list("g-list", LX, 140, LW, BOT - 140 - (bon.length ? 40 : 0),
                                    rows, { rowH: 48 }) : -1;
    if (sel >= 0) {
        var alvo = pads[sel];
        busyMsg = "conectando...";
        UI.invalidate();
        var r = G.connect(alvo.addr);
        busyMsg = "";
        if (!r || !r.ok) {
            A.toast("falhou: " + ((r && r.err) || "?"));
            UI.invalidate();
            return;
        }
        st = null;
        gp = G.setup();
        if (!gp) {
            G.disconnect();
            A.toast("Mapa HID ilegível");
            return;
        }
        UI.invalidate();
        return "live";
    }

    // bonds conhecidos (reconectar sem scan): botao "esquecer" por peer
    var bonds = { x: LX, y: BOT - 34, w: LW, h: 34 };
    for (var q = 0; q < bon.length && q < 2; q++) {
        var bond = A.layout.cell(bonds, Math.min(2, bon.length), 1, q, 4);
        if (A.style.button("Esquecer " + bon[q].addr.slice(-5), bond.x, bond.y,
                           bond.w, bond.h, { variant: "ghost", role: "caption" })) {
            BT.forget(bon[q].addr);
            A.toast("bond apagado");
        }
    }
}
telaPads.fps = 10;

// fps POR TELA (telaPads.fps / telaLive.fps): o opts.fps do A.run ganharia
// das duas e o tester ao vivo rodaria a 15 em vez de 30
A.run({ pads: telaPads, live: telaLive }, "pads");
