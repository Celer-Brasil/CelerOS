/* Regras: reflexos da matilha (API 42). O servico (service.js) roda fora
 * do vidro; aqui o dono ve e edita as regras quando/entao sobre envelopes do
 * Pack. 2.0.0 no CelerKit: lista rica do A.list (linhas com a acao resumida)
 * e cartoes nativos com as cores do tema.
 *
 * rules.json fica em /local/data/celeros.regras/ (o install.sh semeia o
 * exemplo no formato do sh do CelerOS, if/else/end). O editor acrescenta e
 * apaga regras sem tocar nas outras chaves; o SERVICE le o arquivo na carga
 * e nao fica relendo, entao a regra nova vale quando o svchost reiniciar
 * (o toast avisa). O servico em si segue intocado de proposito: regra tem
 * que disparar com app aberto (os gates do celeros.app.svc dormiriam o
 * servico em foreground) e o notificar repete por envelope, nao e
 * notify-once. */
var A = require("celeros.app");
require("celeros.app.list");
require("celeros.app.layout");
A.init({ navigation: true });

var T = A.T;
var L = A.layout.bounds({ top: 40 }), LX = L.x, LW = L.w;
var capH = UI.lineHeight("caption"), bodyH = UI.lineHeight("body");
var noteY = L.y + L.h - capH;
var actionY = noteY - 40;
var summaryH = bodyH + capH + 21;
var listY = L.y + summaryH + 5;
var fieldH = Math.floor((actionY - L.y - 16) / 3);
var actionNames = ["Notificar", "Guardar", "Enviar"];
var actionBoxes = [];
var actionArea = { x: LX, y: L.y + fieldH + capH + 10, w: LW, h: fieldH - capH - 7 };
for (var k = 0; k < actionNames.length; k++)
    actionBoxes.push(A.layout.cell(actionArea, 3, 1, k, 3));
var DATA = FS.appData() + "rules.json";

var regras = [];      // regras do arquivo (max 16 na tela)
var quebrado = false; // rules.json com JSON invalido
var fileTxt = null;   // ultima leitura (muda = reconstroi a lista)
var carimbo = 0;      // stamp do A.list.make
var selIdx = -1;      // regra aberta na tela detalhe
var sairAt = 0;       // 2 toques para apagar

// nova regra (tela "nova")
var gatilho = "", tipo = "", valor = "", chave = "", destino = "";

function acaoDe(r) {
    if (!r) return "sem ação";
    if (r.notificar) return "notificar: " + r.notificar;
    if (r.enviar) return "enviar para " + (r.enviar.para || "?");
    if (r.guardar) return "guardar " + (r.guardar.chave || "?");
    return "sem ação (ignorada)";
}

function carregar() {
    var txt = null;
    try { txt = FS.readTextFile(DATA); } catch (e) { txt = null; }
    if (txt === fileTxt) return;
    fileTxt = txt;
    carimbo++;
    regras = [];
    quebrado = false;
    if (!txt) return;
    try {
        var list = JSON.parse(txt).regras;
        for (var i = 0; i < (list ? list.length : 0) && i < 16; i++) regras.push(list[i]);
    } catch (e2) {
        quebrado = true;
    }
}

// le o arquivo inteiro, aplica fn na lista e grava (preserva outras chaves)
function mexerNoArquivo(fn) {
    var txt = null;
    try { txt = FS.readTextFile(DATA); } catch (e) {
        UI.toast("Sem acesso ao rules.json");
        return false;
    }
    if (!txt) txt = "{\"regras\":[]}";
    var obj;
    try { obj = JSON.parse(txt); } catch (e2) {
        UI.toast("rules.json quebrado: conserte antes");
        return false;
    }
    if (!obj || typeof obj !== "object") obj = { regras: [] };
    if (!obj.regras || !obj.regras.length) obj.regras = [];
    if (!fn(obj.regras)) return false;
    var ok = false;
    try { ok = FS.writeTextFile(DATA, JSON.stringify(obj)); } catch (e3) { ok = false; }
    if (ok === false) {
        UI.toast("Não deu para salvar");
        return false;
    }
    fileTxt = null;
    carregar();
    return true;
}

var lista = A.list.make(
    function () { return carimbo; },
    function () {
        var rows = [];
        for (var i = 0; i < regras.length; i++) {
            var r = regras[i] || {};
            rows.push({ label: "Quando " + (r.quando || "?"),
                        sub: acaoDe(r) });
        }
        if (quebrado) return [];
        if (!rows.length) {
            rows.push({ label: "Nenhuma regra", sub: "toque em Nova regra",
                        disabled: true });
        }
        return rows;
    }
);

// ---- tela 1: lista ---------------------------------------------------------
function telaMain(c) {
    if (A.header("Regras", { sub: "Matilha" })) return A.BACK;
    if (c.entered || A.every(2000, "regras")) carregar();

    var n = regras.length;
    UI.card(LX, L.y, LW, summaryH, { color: T.card, radius: 10 });
    UI.text(quebrado ? "Arquivo inválido" : n + (n === 1 ? " regra" : " regras"),
            LX + 9, L.y + 8, { role: "body", color: quebrado ? T.err : T.text, w: LW - 18 });
    UI.text(quebrado ? "Confira o rules.json" : "Até 16 regras por aparelho",
            LX + 9, L.y + 12 + bodyH, { role: "caption", color: T.textDim, w: LW - 18 });
    UI.cardEnd();

    var rows = lista.rows();
    var i = A.list.view("regras", LX, listY, LW, actionY - listY - 5, rows,
                        { row: Math.max(36, bodyH + capH + 7), r: 10 });
    if (i >= 0 && i < regras.length) {
        selIdx = i;
        sairAt = 0;
        UI.resetScroll("regra");
        return "detalhe";
    }

    if (UI.button("Nova regra", LX, actionY, LW, 35, { style: "primary", disabled: quebrado || n >= 16 })) {
        gatilho = ""; tipo = ""; valor = ""; chave = ""; destino = "";
        return "nova";
    }
    UI.text("Vale ao reiniciar o serviço.",
            LX, noteY, { role: "caption", color: T.textDim, w: LW, lines: 1 });
}

// ---- tela 2: detalhe -------------------------------------------------------
function telaDetalhe(c) {
    if (A.header("Regra")) return A.BACK;
    var r = regras[selIdx];
    if (!r) {
        UI.card(LX, 50, LW, 64, { color: T.card, radius: 10 });
        UI.text("Esta regra sumiu do rules.json.", LX + 10, 64,
                { role: "body", color: T.textDim, bg: T.card, w: LW - 20, lines: 2 });
        UI.cardEnd();
        return;
    }
    // card com a altura MEDIDA e o conteúdo EMPILHADO pela altura devolvida:
    // o gatilho em 2 linhas (28-29 px por linha no titulo) passava do ENTÃO
    // em +106 fixo e do card fixo de 146 px
    var mq = UI.measureWrap(String(r.quando || "?"), LW - 20, "title");
    var ma = UI.measureWrap(acaoDe(r), LW - 20, "body");
    var ch = 10 + UI.lineHeight("caption") + 4 + mq + 6 +
             UI.lineHeight("caption") + 4 + ma + 12;
    var viewH = actionY - L.y - 5;
    UI.card(LX, L.y, LW, viewH, { color: T.card, radius: 10, stroke: true });
    var off = UI.scrollBegin("regra", LX, L.y, LW, viewH, Math.max(ch, viewH));
    var dy = L.y + 10 - off;
    UI.text("QUANDO", LX + 10, dy, { role: "caption", color: T.textDim, bg: T.card, w: LW - 20 });
    dy += UI.lineHeight("caption") + 4;
    dy += UI.text(String(r.quando || "?"), LX + 10, dy,
                  { role: "title", color: T.accent, bg: T.card, w: LW - 20, lines: 64 }) + 6;
    UI.text("ENTÃO", LX + 10, dy, { role: "caption", color: T.textDim, bg: T.card, w: LW - 20 });
    dy += UI.lineHeight("caption") + 4;
    UI.text(acaoDe(r), LX + 10, dy,
            { role: "body", color: T.text, bg: T.card, w: LW - 20, lines: 64 });
    UI.scrollEnd();
    UI.cardEnd();

    var confirma = sairAt > 0 && System.millis() - sairAt < 3000;
    if (UI.button(confirma ? "Confirmar exclusão" : "Apagar regra",
                  LX, actionY, LW, 35, { style: confirma ? "danger" : "ghost" })) {
        if (!confirma) sairAt = System.millis();
        else {
            sairAt = 0;
            if (mexerNoArquivo(function (list) {
                if (JSON.stringify(list[selIdx]) !== JSON.stringify(r)) {
                    UI.toast("A lista mudou. Abra a regra novamente.");
                    return false;
                }
                list.splice(selIdx, 1);
                return true;
            })) {
                UI.toast("Regra apagada");
                selIdx = -1;
                return A.BACK;
            }
        }
    }
    UI.text("Só esta regra será apagada.", LX, noteY,
            { role: "caption", color: T.textDim, w: LW, lines: 1 });
}

// ---- tela 3: nova regra ----------------------------------------------------
function escolherValor() {
    if (tipo === "notificar") {
        var m = System.prompt("Mensagem da notificação", "");
        if (m) valor = m;
    } else if (tipo === "guardar") {
        var k = System.prompt("Chave do Storage", "");
        if (!k) return;
        var v = System.prompt("Valor de " + k, "");
        if (!v) return;
        chave = k; valor = v;
    } else if (tipo === "enviar") {
        var d = System.prompt("Destino (pc ou nome na malha)", "");
        if (!d) return;
        var t = System.prompt("Texto para " + d, "");
        if (!t) return;
        destino = d; valor = t;
    }
}

function salvarNova() {
    if (!gatilho || !tipo) { UI.toast("Escolha o gatilho e a ação"); return false; }
    if (tipo === "guardar" && !chave) { UI.toast("Falta a chave"); return false; }
    if (tipo === "enviar" && !destino) { UI.toast("Falta o destino"); return false; }
    // cancelar o prompt da mensagem deixava valor null: a regra era salva
    // "sem ação (ignorada)" e o dono só descobria na lista
    if (tipo === "notificar" && !valor) { UI.toast("Falta a mensagem"); return false; }
    var r = { quando: gatilho };
    if (tipo === "notificar") r.notificar = valor;
    else if (tipo === "guardar") r.guardar = { chave: chave, valor: valor };
    else r.enviar = { para: destino, msg: { texto: valor } };
    var ok = mexerNoArquivo(function (list) {
        if (list.length >= 16) { UI.toast("Máximo de 16 regras"); return false; }
        list.push(r);
        return true;
    });
    if (ok) {
        UI.toast("Regra salva; vale no boot");
        return true;
    }
    return false;
}

function telaNova(c) {
    if (A.header("Nova regra")) return A.BACK;

    var x = LX + 8, w = LW - 16;
    var y = L.y;
    UI.card(LX, y, LW, fieldH, { color: T.card, radius: 10 });
    UI.text("Gatilho", x, y + 7, { role: "caption", color: T.accent });
    UI.text(gatilho || "Escolha um evento", x, y + capH + 11,
            { role: "body", color: gatilho ? T.text : T.textDim, w: w - 76, lines: 1, id: "gat" });
    if (UI.button("Escolher", x + w - 70, y + (fieldH - 30) / 2, 70, 30, { style: "ghost", role: "caption" })) {
        var s = System.prompt("Gatilho (ex.: porta)", gatilho);
        if (s) gatilho = s;
    }
    UI.cardEnd();

    y += fieldH + 5;
    UI.text("Ação", x, y + 2, { role: "caption", color: T.accent });
    for (var i = 0; i < actionNames.length; i++) {
        var b = actionBoxes[i];
        var key = actionNames[i].toLowerCase();
        if (UI.button(actionNames[i], b.x, b.y, b.w, b.h, { role: "caption", style: tipo === key ? "primary" : "ghost" })) {
            if (tipo !== key) { chave = ""; destino = ""; valor = ""; }
            tipo = key;
            escolherValor();
            UI.invalidate();
        }
    }
    y += fieldH + 5;
    UI.card(LX, y, LW, fieldH, { color: T.card, radius: 10 });
    UI.text("Valor", x, y + 6, { role: "caption", color: T.accent });
    var resumo = tipo === "guardar" ? (chave ? chave + " = " + valor : "Chave e valor")
               : tipo === "enviar" ? (destino ? destino + ": " + valor : "Destino e texto")
               : tipo ? (valor || "Mensagem") : "Escolha uma ação";
    UI.text(resumo, x, y + capH + 9,
            { role: "caption", color: T.text, w: tipo ? w - 76 : w, lines: 2, id: "val" });
    if (tipo && UI.button("Definir", x + w - 70, y + (fieldH - 30) / 2, 70, 30,
                          { style: "ghost", role: "caption" })) escolherValor();
    UI.cardEnd();

    if (UI.button("Salvar regra", LX, actionY, LW, 35,
                  { style: "primary", disabled: !(gatilho && tipo && valor) })) {
        if (salvarNova()) return A.BACK;
    }
    UI.text("Vale ao reiniciar o serviço.", LX, noteY,
            { role: "caption", color: T.textDim, w: LW, lines: 1 });
}

A.run({
    main: telaMain,
    detalhe: telaDetalhe,
    nova: telaNova
}, "main", { fps: 10 });   // tela estatica: 10 fps
