// app.chat.js — CelerKit CHAT (dep "celeros.app.chat"): a transcript em
// baloes com rolagem por inercia que segue o fim (o drawChat do Chat IA,
// que o Qwen copia). NAO fala com a IA — isso e o modulo ai; o chat so
// desenha e mede. Decora o core:
//
//   var A = require("celeros.app");
//   require("celeros.app.chat");
//   var t = A.chat.new();
//   t.user("oi");  t.bot("ola!");  t.note("(312 tokens)");
//   t.busy = true;                          // balao "pensando" com spinner
//   A.run({ tela: function (c) {
//       if (A.header("Chat")) return A.BACK;
//       t.draw(c.full, 268);                // altura da area da conversa
//   }}, "tela");
//
// Medida na entrada do balao (nunca por frame); t.cap trunca a vista (a
// conversa antiga segue no seu historico, modulo ai/history). fit() do
// modulo text e aplicado aqui — as fontes so tem Latin-1.

var A = require('celeros.app');
require('celeros.app.text');

A.chat = {
    version: '1.1.0',

    // novas transcript; o = { max, bw, top, pad, area, lead }
    new: function (o) {
        o = o || {};
        var T = A.T || System.theme();
        var X = o.area ? o.area.x : 0;
        var W = o.area ? o.area.w : System.screenWidth();
        // Reserva rolavel para um cabecalho sobreposto, fora da fila de mensagens.
        var lead = o.lead || 0;
        var PAD = o.pad || 8;
        var t = {
            view: [],                        // {k,s,c,bw,h}
            busy: false,                     // balao "pensando" no fim
            max: o.max || 60,                // baloes em vista
            bw: Math.min(W - 16, o.bw || 180),                 // largura maxima do balao
            top: o.top === undefined ? 4 : o.top,
            height: 0
        };

        function push(k, s, color) {
            s = A.text.fit(s);
            var it = { k: k, s: s, c: color };
            if (k === 'note') {
                it.h = UI.measureWrap(s, W - 24, 'caption');
            } else {
                var oneLine = UI.measure(s, 'body') + 2 * PAD;
                it.bw = oneLine < t.bw ? Math.max(oneLine, 40) : t.bw;
                it.h = UI.measureWrap(s, it.bw - 2 * PAD, 'body') + 12;
            }
            t.view.push(it);
            if (t.view.length > t.max) t.view.shift();
            UI.scrollTo('kit:chat', 1e6);    // segue o fim
        }

        t.push = push;
        t.user = function (s) { push('user', s); };
        t.bot = function (s) { push('assistant', s); };
        t.note = function (s, color) { push('note', s, color === undefined ? T.textDim : color); };
        t.err = function (s) { push('note', s, T.err); };
        t.clear = function () { t.view = []; UI.invalidate(); };

        // desenha a conversa na area (X, top)..(X+W, top+h); chame dentro do
        // frame (A.run faz begin/end). Devolve a altura do conteudo.
        t.draw = function (full, h) {
            var y = lead + 6;
            var i, it;
            for (i = 0; i < t.view.length; i++) y += t.view[i].h + 8;
            if (t.busy) y += 36;
            var contentH = y;
            t.height = contentH;
            var hh = Math.max(1, h === undefined ? System.screenHeight() - t.top - 44 : h);
            var off = UI.scrollBegin('kit:chat', X, t.top, W, hh, Math.max(hh, contentH));
            // gancho do harness (o teste de arrasto do Chat IA amostra o
            // deslocamento por frame) — no device __harness nao existe
            if (typeof __harness !== 'undefined') {
                __harness.chatOff = off;
                __harness.chatMax = Math.max(0, contentH - hh);
            }
            y = t.top + lead + 6 - off;
            for (i = 0; i < t.view.length; i++) {
                it = t.view[i];
                var vis = y + it.h >= t.top && y < t.top + hh;
                if (it.k === 'note') {
                    if (full && vis) {
                        UI.text(it.s, X + W / 2, y, { role: 'caption', align: 'center',
                                                  color: it.c, w: W - 24, lines: 64, id: i });
                    }
                } else {
                    var mine = it.k === 'user';
                    var x = X + (mine ? W - 8 - it.bw : 8);
                    var bg = mine ? T.accentD : T.raised;
                    if (full && vis) {
                        System.fillRoundRect(x, y, it.bw, it.h, 12, bg);
                        UI.text(it.s, x + PAD, y + 6, { w: it.bw - 2 * PAD, lines: 64, bg: bg, id: i });
                    }
                }
                y += it.h + 8;
            }
            if (t.busy) {
                if (full) System.fillRoundRect(X + 8, y, 64, 28, 12, T.raised);
                UI.spinner(X + 40, y + 14, 9);
            } else if (!t.view.length && full) {
                UI.text('Sem mensagens', X + W / 2, t.top + hh / 2 - 8,
                        { role: 'caption', align: 'center', color: T.textDim });
            }
            UI.scrollEnd();
            return contentH;
        };

        return t;
    }
};

A._mods.push('chat');

module.exports = A;
