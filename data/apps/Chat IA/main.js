// CelerOS Chat IA 2.0 - assistente DeepSeek sobre o CelerKit (deps celeros.app.*).
// O app continua sendo a cola fina do par transcript+cliente: bolhas/rolagem
// no celeros.app.chat, retry/busy/historico no celeros.app.ai, teclado dockado
// no celeros.app.input. A 2.0 veste o conjunto com o UI kit: cabecalho com
// acoes (historico e configuracao), sheet de modelo/conversa, tela de historico
// e estado de rede/pensamento no proprio cabecalho.
//
// ES5 puro (Duktape). A chave fica no aparelho - o app nunca a ve. topbar:false:
// o cabecalho e do app (mesmo padrao do Qwen/Celer Remote) e o X do sistema
// continua no gesto de borda.
//
// 2.0.0: UI kit 2.0 (celeros.app.style/icons): cabecalho com acoes, sheet de
// modelo/conversa (DeepSeek, contexto, chave, limpar/cancelar) e tela de
// historico; status (online/pensando/sem chave) no cabecalho; o transcript
// segue no celeros.app.chat. 1.3.0: migrado para o CelerKit.

var A = require("celeros.app");

A.init({ navigation: true });
var T = null;
var W = 240, H = 320;

var SYSTEM_PROMPT = "Você é o assistente do CelerOS, um sistema para " +
    "dispositivos ESP32 com tela pequena. Responda em português, de forma " +
    "curta e direta, sem usar emojis.";

function inRect(t, x, y, w, h) {
    return t.x >= x && t.x < x + w && t.y >= y && t.y < y + h;
}
function netOnline() {
    try {
        if (A.net && typeof A.net.online === "function") return !!A.net.online();
        return !!Net.isConnected();
    } catch (e) { return false; }
}
function viaRouter() {
    return typeof Net.hasToken === "function" && Net.hasToken("openrouter");
}
function keyOk() {
    try { return !!AI.configured(); } catch (e) { return false; }
}
function fit(s) {
    try { return A.text.fit(s); } catch (e) { return String(s || ""); }
}

// ---------------------------------------------------------------------------
// Placas sem vidro (devkit/esp32-cam): o app nao tem como conversar. Sai com
// uma linha clara no serial em vez de estourar em UI.begin.
// ---------------------------------------------------------------------------
if (typeof UI === "undefined") {
    System.print("[chatai] esta placa nao tem tela: o Chat IA precisa de display e toque");
} else {
    // os modulos do kit tocam UI no proprio load: so entram com vidro
    require("celeros.app.text");
    require("celeros.app.style");
    require("celeros.app.icons");
    require("celeros.app.input");
    require("celeros.app.chat");
    require("celeros.app.layout");
    require("celeros.app.ai");
    runChat();
}

function runChat() {
    T = A.style.preset("soft");
    var safe = A.layout.constrain(A.layout.bounds({ pad: 0 }), 760);
    var left = safe.x, right = left + safe.w, floorY = safe.y + safe.h;
    var titleH = UI.lineHeight("title"), capH = UI.lineHeight("caption");
    var barH = Math.max(40, titleH + capH + 6);
    var headEnd = safe.y + barH, buttonY = safe.y + Math.floor((barH - 28) / 2);
    var rowH = Math.max(18, capH + 4), sheetH = titleH + rowH * 4 + 96;
    // transcript primeiro (o cliente de IA empurra as mensagens por callback)
    var t = A.chat.new({ top: 4, lead: headEnd, area: safe, bw: Math.floor(safe.w * 0.86) });
    var ia = A.ai.client({
        system: SYSTEM_PROMPT,
        onmsg: function (papel, s) {
            if (papel === "user") {
                t.user(s);
            } else {
                t.bot(s);
                try {
                    if (typeof System.beep === "function") System.beep(1320, 60);
                } catch (e) { /* placa sem buzzer */ }
            }
            UI.invalidate();
        },
        note: function (s) { t.note(s); UI.invalidate(); },
        err: function (s) { t.err(s); UI.invalidate(); }
    });

    var tapUsed = false;
    var online = netOnline();
    var cfgOpen = false;
    var kb = false;
    var histRows = null;

    function welcome() {
        t.note(fit("Pergunte algo. Tokens em Ajustes > Segurança."));
    }
    function resetChat() {
        t.clear();
        welcome();
    }

    var i;
    for (i = 0; i < ia.hist.length; i++) {
        if (ia.hist[i].r === "user") t.user(ia.hist[i].s);
        else t.bot(ia.hist[i].s);
    }
    if (!ia.hist.length) welcome();
    if (!ia.ok) t.err("requer firmware com API >= 18");

    // teclado dockado no boot (o app nasceu como chat de teclado; o botao do
    // rodape devolve a sessao depois que o sheet fecha)
    kb = A.input.open({ maxLen: 256 });

    function statusText() {
        if (ia.busy) return "pensando...";
        if (!online) return "sem conexão";
        if (!ia.ok) return "sem IA no firmware";
        if (!keyOk()) return "sem chave";
        if (ia.hist.length) return ia.hist.length + " mensagens";
        return viaRouter() ? "OpenRouter - pronto" : "DeepSeek - pronto";
    }
    function statusColor() {
        if (ia.busy) return T.accent;
        if (!online || !ia.ok || !keyOk()) return T.err;
        return T.textDim;
    }

    // ---------------------------------------------------------------- chrome
    // Cabecalho 2.0: voltar + titulo/status + acoes (historico e configuracao).
    function iconCard(icon, x, y) {
        UI.card(x, y, 28, 28, { color: T.raised, radius: 14, stroke: false });
        A.icons.draw(icon, x + 6, y + 6, 16, { color: T.text });
        UI.cardEnd();
    }
    function bar(title, sub, subColor, c, tp, actions) {
        var space = safe.w - (actions ? 108 : 40);
        A.style.card(0, 0, W, headEnd, {
            full: c.full, r: 0, elev: 0, grad: false, pad: 0,
            draw: function (q) {
                A.icons.draw("back", left + 7, buttonY + 5, 18, { color: T.accent });
                UI.text(title, left + 32, safe.y + 2, { role: "title", color: T.text,
                                        bg: q.bg, w: space, lines: 1, id: 1 });
                if (sub) {
                    UI.text(sub, left + 32, safe.y + titleH + 3, { role: "caption", color: subColor,
                                           bg: q.bg, w: space, lines: 1, id: 2 });
                }
                if (actions) {
                    iconCard("menu", right - 68, buttonY);
                    iconCard("gear", right - 34, buttonY);
                }
            }
        });
        var nav = null;
        if (tp.tap && !tapUsed) {
            if (inRect(tp, left, safe.y, 32, barH)) { tapUsed = true; nav = "back"; }
            else if (actions && inRect(tp, right - 71, safe.y, 34, barH)) { tapUsed = true; nav = "hist"; }
            else if (actions && inRect(tp, right - 37, safe.y, 37, barH)) { tapUsed = true; nav = "cfg"; }
        }
        return nav;
    }

    // ------------------------------------------------------------ sheet cfg
    function infoRow(label, value, q, y, color) {
        UI.text(label, q.x, y, { role: "caption", color: T.textDim, bg: q.bg,
                                 w: Math.floor(q.w * 0.4), lines: 1, id: 20 });
        UI.text(value, q.x + q.w, y, { role: "caption", align: "right",
                                       color: color === undefined ? T.text : color,
                                       bg: q.bg, w: Math.floor(q.w * 0.6), lines: 1, id: 21 });
    }
    function drawCfg(c) {
        if (A.navigation && UI.header("Configurações", { back: true })) {
            cfgOpen = false;
            UI.invalidate();
            return;
        }
        var dimY = A.navigation ? 40 : 0;
        if (c.full) System.fillRect(0, dimY, W, H - dimY, System.mixColor(T.bg, 0x0000, 55));
        var top = floorY - sheetH - 4;
        A.style.card(left + 4, top, safe.w - 8, sheetH, {
            full: c.full,
            draw: function (q) {
                UI.text("Modelo e conversa", q.x, q.y,
                        { role: "title", color: T.text, bg: q.bg, w: q.w,
                          lines: 1, id: 30 });
                var y = q.y + titleH + 4;
                infoRow("Modelo", "DeepSeek Flash", q, y); y += rowH;
                infoRow("Contexto", "12 mensagens", q, y); y += rowH;
                infoRow("Histórico", ia.hist.length + " mensagens", q, y); y += rowH;
                infoRow("Chave", keyOk() ? (viaRouter() ? "OpenRouter" : "DeepSeek") : "ausente", q, y,
                        keyOk() ? T.ok : T.err);
                if (A.style.button(ia.busy ? "Cancelar resposta" : "Limpar conversa",
                                   q.x, q.y + titleH + 10 + rowH * 4, q.w, 30,
                                   { variant: ia.busy ? "secondary" : "danger" })) {
                    if (ia.busy) {
                        if (ia.cancel()) t.note("cancelado");
                    } else {
                        ia.clear();
                        resetChat();
                    }
                    cfgOpen = false;
                    UI.invalidate();
                }
                if (A.style.button("Fechar", q.x, q.y + titleH + 46 + rowH * 4, q.w, 30,
                                   { variant: "secondary" })) {
                    cfgOpen = false;
                    UI.invalidate();
                }
            }
        });
        var tp = UI.touch();
        if (!tp.tap) tapUsed = false;
        if (tp.tap && !tapUsed && tp.y < top) {
            tapUsed = true;
            cfgOpen = false;
            UI.invalidate();
        }
    }

    // ------------------------------------------------------------- historico
    function buildHist() {
        var rows = [];
        for (var k = ia.hist.length - 1; k >= 0; k--) {
            rows.push({
                label: ia.hist[k].r === "user" ? "Você" : "IA",
                sub: fit(ia.hist[k].s)
            });
        }
        return rows;
    }
    function histScreen(c) {
        var tp = UI.touch();
        if (!tp.tap) tapUsed = false;
        var sub = ia.hist.length + " mensagens";
        var nav = A.navigation ? (UI.header("Histórico", { back: true, sub: sub }) ? "back" : null) :
            bar("Histórico", sub, T.textDim, c, tp, false);
        if (nav === "back") return A.BACK;
        if (c.entered || !histRows) {
            histRows = buildHist();
            UI.resetScroll("hist");
        }
        if (!histRows.length) {
            A.style.card(left + 4, headEnd + 8, safe.w - 8, 74, {
                full: c.full,
                draw: function (q) {
                    UI.text("Sem mensagens ainda", q.x, q.y + 8,
                            { role: "body", align: "center", color: T.textDim,
                              bg: q.bg, w: q.w, lines: 1 });
                    UI.text("A conversa aparece aqui.", q.x, q.y + 28,
                            { role: "caption", align: "center", color: T.textDim,
                              bg: q.bg, w: q.w, lines: 1 });
                }
            });
        } else {
            UI.list("hist", left, headEnd + 4, safe.w, floorY - headEnd - 50, histRows, { rowH: Math.max(42, capH + UI.lineHeight("body") + 8) });
        }
        if (A.style.button("Limpar histórico", left + 4, floorY - 40, safe.w - 8, 36,
                           { variant: "danger" })) {
            ia.clear();
            histRows = buildHist();
            resetChat();
            UI.invalidate();
        }
    }

    // ------------------------------------------------------------------ chat
    function chatScreen(c) {
        var tp = UI.touch();
        if (!tp.tap) tapUsed = false;
        if (A.every(1000, "net")) online = netOnline();

        if (kb) {
            var ev = A.input.poll();
            if (ev) {
                if (ev.type === "enter") {
                    if (ev.text) ia.send(ev.text);
                    UI.invalidate();
                } else if (ev.type === "cancel") {
                    // o poll reabre a sessao sozinho: aqui o X fecha de verdade
                    A.input.close();
                    kb = false;
                    UI.invalidate();
                }
            }
        }

        if (cfgOpen) {
            // primeiro frame do sheet: desenha a conversa e SO ENTAO o veu (o
            // sheet cobre o app dimmed, nao um fundo preto); nos frames
            // parciais so o proprio sheet redesenha
            if (c.full && !A.navigation) {
                t.busy = ia.busy;
                A.input.redraw(c.full);
                t.draw(c.full, floorY - 54);
                bar("Chat IA", statusText(), statusColor(), c,
                    { tap: false, x: 0, y: 0 }, true);
            }
            drawCfg(c);
            return;
        }

        t.busy = ia.busy;
        var bottom = kb ? A.input.top() - 44 : floorY - 50;
        A.input.redraw(c.full);                 // frame total apaga o teclado
        t.draw(c.full, bottom - 4);

        var nav = bar("Chat IA", statusText(), statusColor(), c, tp, true);
        if (kb) {
            A.input.line("Mensagem", { x: left + 4, w: safe.w - 8 });
        } else if (A.style.button("Digite uma mensagem", left + 4, floorY - 40, safe.w - 8, 36,
                                  { variant: "secondary" })) {
            kb = A.input.open({ maxLen: 256 });
            UI.invalidate();
        }

        if (nav === "cfg") {
            if (kb) { A.input.close(); kb = false; }
            cfgOpen = true;
            UI.invalidate();
        } else if (nav === "hist") {
            if (kb) { A.input.close(); kb = false; }
            UI.invalidate();
            return "hist";
        } else if (nav === "back") {
            return A.BACK;
        }
    }

    A.run({ chat: chatScreen, hist: histScreen }, "chat", { fps: 20 });
}
