// painel.js - a tela do Celer Agent (o trabalho continua no service.js).
// UI kit 2.0: cabecalho com acoes (Sair e OTA) e status do heartbeat, e uma
// lista rica rolavel com sistema, agente e diagnostico (firmware, placa,
// memoria/caps, rede, ultimo comando, fila, OTA pendente, uptime, crash).
// A checagem de OTA usa System.otaCheck e mostra o resultado no dialogo do
// kit. Headless nao entra aqui: main.js imprime estado.lines() no logcat.

var A = require("celeros.app");
require("celeros.app.layout");
var E = require("estado");

var T = null;
var area, wide, rowH;
var S = null;

function kb(n) { return Math.round((n || 0) / 1024) + " KB"; }
function up(sec) {
    sec = sec || 0;
    if (sec < 60) return sec + " s";
    if (sec < 3600) return Math.floor(sec / 60) + " min";
    return Math.floor(sec / 3600) + " h " + Math.floor((sec % 3600) / 60) + " min";
}
function clip(s, n) {
    s = String(s === null || s === undefined ? "" : s);
    return s.length > n ? s.substring(0, n - 3) + "..." : s;
}
function caps(s) {
    var o = [];
    if (s.psram) o.push("PSRAM");
    if (s.mic) o.push("mic");
    if (s.audio) o.push("audio");
    if (s.bat) o.push("bateria");
    return o.length ? o.slice(0, 3).join(", ") : "basico";
}
function status(s) {
    if (!s.cfg) return { t: "Sem configuração", c: T.err };
    if (!s.beat) return { t: s.err ? "Heartbeat falhou" : "Aguardando heartbeat", c: T.warn };
    if (s.beatAge > Math.max(90, Math.floor(s.poll / 1000) * 3)) {
        return { t: "Heartbeat atrasado", c: T.warn };
    }
    if (s.err) return { t: "Agente com erro", c: T.warn };
    return { t: "Agente ativo", c: T.ok };
}
function refresh() { S = E.snap(); }

function summary(r) {
    var st = status(S), pad = 6;
    var lh = UI.lineHeight("caption"), y = r.y + pad;
    var x = r.x + pad, w = r.w - pad * 2;
    UI.card(r.x, r.y, r.w, r.h, { color: T.card, radius: 10 });
    UI.text(st.t, x, y, { color: st.c, role: "body", w: w, lines: 1 });
    y += UI.lineHeight("body") + 3;
    UI.text("Heartbeat · " + S.age, x, y, { role: "caption", color: T.textDim, w: w, lines: 1 });
    if (wide) {
        y += lh + 18;
        UI.text(S.dev || S.board, x, y, { role: "title", w: w, lines: 1 });
        y += UI.lineHeight("title") + 6;
        UI.text(S.fw + " · API " + S.api, x, y, { role: "caption", w: w });
        UI.text(S.wifi ? "Wi-Fi conectado" : "Sem conexão", x, y + lh + 8,
                { role: "caption", color: S.wifi ? T.ok : T.warn, w: w });
    }
    UI.cardEnd();
}

function otaTxt(s) {
    if (s.ota) return "v" + s.ota + " pend.";
    return s.signed ? "assinado" : "sem OTA";
}

function rows(s) {
    return [
        { label: "SISTEMA", enabled: false },
        { label: "Aparelho", right: clip((s.dev || "?") + " / " + s.kind, 20) },
        { label: "Firmware", right: s.fw + " / API " + s.api },
        { label: "Placa", right: s.board || "?" },
        { label: "Memória", right: kb(s.ram) + (s.psram ? " +PSRAM" : "") },
        { label: "Recursos", right: caps(s) },
        { label: "Rede", right: s.wifi ? "conectado" : "sem conexão",
          rightColor: s.wifi ? T.ok : T.err },
        { label: "AGENTE", enabled: false },
        { label: "Comando", right: clip(s.last || "nenhum", 20),
          rightColor: s.last && s.last.indexOf("falhou") >= 0 ? T.err : undefined },
        { label: "Fila", right: s.cmds + " cmd / " + s.out + " ev" },
        { label: "OTA", right: otaTxt(s), rightColor: s.ota ? T.warn : undefined },
        { label: "Atualização", right: "pelo CelerApp" },
        { label: "DIAGNÓSTICO", enabled: false },
        { label: "Uptime", right: up(s.up) },
        { label: "OTA assinado", right: s.signed ? "sim" : "não" },
        { label: "Erro", right: clip(s.err || "nenhum", 22),
          rightColor: s.err ? T.err : undefined },
        { label: "Crash", right: s.crash ? "registrado" : "nenhum",
          rightColor: s.crash ? T.warn : undefined }
    ];
}

function checkOta() {
    A.busy("Consultando o hub...");
    var r = null;
    try { r = System.otaCheck(); } catch (e) { r = { fetchFailed: true, type: String(e) }; }
    var ls = [];
    if (!r) r = { fetchFailed: true };
    if (r.fetchFailed) {
        ls.push("Falha ao consultar o hub");
        if (r.type) ls.push(clip(r.type, 30));
    } else if (r.rejected) {
        ls.push("Manifesto recusado");
        ls.push(clip(r.type || "assinatura/hash/api", 30));
    } else if (r.available && r.hasFirmware !== false) {
        ls.push("Firmware v" + (r.version || "?") + " disponível");
        ls.push("Assinatura: " + (r.signed ? "sim" : "não"));
        if (r.changelog) ls.push(clip(r.changelog, 32));
    } else {
        ls.push("Firmware em dia" + (r.version ? " (v" + r.version + ")" : ""));
    }
    ls.push("Apps: " + S.apps + " instalados");
    ls.push("Apps atualizados pelo CelerApp");
    if (r.fetchFailed || r.rejected) A.error("Atualização", ls);
    else A.ok("Atualização", ls);
}

function painel(c) {
    if (A.every(1000, "agente") || !S) refresh();
    if (A.header("Celer Agent", { sub: S.board })) return A.BACK;
    var left = wide ? A.layout.cell(area, 2, 1, 0, 6) : area;
    var list = wide ? A.layout.cell(area, 2, 1, 1, 6) : area;
    var h = wide ? area.h - 46 : rowH + 6;
    summary({ x: left.x, y: left.y, w: left.w, h: h });
    var y = wide ? list.y : list.y + h + 5;
    var foot = left.y + left.h - 40;
    UI.list("agente", list.x, y, list.w, (wide ? list.y + list.h : foot - 5) - y,
            rows(S), { rowH: rowH });
    if (UI.button("Verificar OTA", left.x, foot, left.w, 40)) checkOta();
}

function run() {
    A.init({ navigation: true });
    T = A.T;
    area = A.layout.bounds({ top: 40 });
    wide = A.layout.columns(area, 340, 6) >= 2;
    rowH = Math.max(36, UI.lineHeight("body") + UI.lineHeight("caption") + 10);
    refresh();
    A.run({ painel: painel }, "painel", { fps: 8 });
}

module.exports = { run: run };
