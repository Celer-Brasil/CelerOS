// Coral — orquestra de aparelhos pela malha CelerNet (API 27). Abra o Coral
// em varios CelerOS com alto-falante; quem toca "Reger" vira maestro: as
// vozes da musica (melodia, harmonia, baixo, bateria) viram INSTRUMENTOS
// divididos entre os musicos e todo mundo entra JUNTO — o "ja!" sai com uma
// contagem e cada musico desconta o tempo que a mensagem levou pelos saltos
// da malha. Cada aparelho toca so a sua parte: a musica inteira so existe na
// sala.
//
// CelerKit UI 2.0: header com acoes, segmented de arranjos, card de sessao
// (estado, maestro, anel de progresso e equalizador), lista rica de musicos
// com o instrumento de cada um e botao de acao. Roda na CYD (sem BT): o gate
// explica e o app nao chama nada de malha.
//
// O protocolo no ar NAO mudou (compativel com Coral 1.0..1.2.0); um quadro
// cada:
//   ch<1|0>                      musico presente (com/sem alto-falante), 3 s
//   ca<sessao>.<musica>.<vozes>  sua parte (unicast, urgente; vozes = bits)
//   cg<sessao>.<ms>              ja! a musica comeca daqui a <ms> (2 vias)
//   cx<sessao>                   parar

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.icons");
require("celeros.app.widgets");
require("celeros.app.list");
require("celeros.app.panels");
require("celeros.app.mesh");

A.init();
A.style.preset("soft");
A.mesh.family("c");

var T = A.style.T;
var safe = A.layout.bounds({ top: 40 });
var reader = A.layout.constrain(safe, 620);
var LEAD = 3500;                 // contagem ate a entrada
// latencia estimada por salto de 1 quadro (fila + jitter do relay); calibre
// com o RTT/2 do app Sonar se a sua casa tiver muitos saltos
var HOP0 = 150, HOPN = 280;
var VOICES = ["melodia", "harmonia", "baixo", "bateria"];
var ICONS = ["star", "heart", "dot", "play"];

var SONGS = [
    { name: "Ciranda", bpm: 112, loops: 2, tracks: [
        { wave: "sq", vol: 80, notes: [[60,2],[62,2],[64,2],[65,2],[67,4],[67,4],[69,2],[69,2],[69,2],[69,2],[67,8],
                                       [65,2],[65,2],[65,2],[65,2],[64,4],[64,4],[62,2],[62,2],[62,2],[62,2],[60,8]] },
        { wave: "sq25", vol: 55, notes: [[64,8],[62,8],[65,8],[64,8],[62,8],[60,8],[59,8],[60,8]] },
        { wave: "tri", vol: 90, notes: [[48,8],[43,8],[45,8],[43,8],[41,8],[48,8],[43,8],[48,8]] },
        { drum: true, vol: 85, notes: [[36,4],[42,4],[38,4],[42,4],[36,4],[42,4],[38,4],[42,4],
                                       [36,4],[42,4],[38,4],[42,4],[36,4],[42,4],[38,4],[42,4]] }
    ] },
    { name: "Pulo do Gato", bpm: 140, loops: 3, tracks: [
        { wave: "sq", vol: 80, notes: [[69,2],[72,2],[76,4],[74,2],[72,2],[71,4],[69,2],[71,2],[72,2],[74,2],[76,8],
                                       [77,2],[76,2],[74,4],[72,2],[71,2],[69,4],[68,2],[69,2],[71,2],[68,2],[69,8]] },
        { wave: "sq25", vol: 55, notes: [[60,8],[59,8],[57,8],[64,8],[60,8],[59,8],[56,8],[57,8]] },
        { wave: "tri", vol: 90, notes: [[45,4],[45,4],[52,4],[45,4],[50,4],[50,4],[52,4],[52,4],
                                        [45,4],[45,4],[52,4],[45,4],[52,4],[52,4],[45,8]] },
        { drum: true, vol: 85, notes: [[36,2],[42,2],[38,2],[42,2],[36,2],[42,2],[38,2],[42,2],
                                       [36,2],[42,2],[38,2],[42,2],[36,2],[42,2],[38,2],[42,2],
                                       [36,2],[42,2],[38,2],[42,2],[36,2],[42,2],[38,2],[42,2],
                                       [36,2],[42,2],[38,2],[42,2],[36,2],[42,2],[38,2],[42,2]] }
    ] }
];

var me = null;
var songSel = 0;
var musos = {};                  // id -> {name, speaker, at}
var sess = 0;                    // sessao corrente (a que estou tocando/esperando)
var part = null;                 // {song, bits} minha parte na sessao
var startAt = 0;                 // relogio local da entrada (0 = nada agendado)
var playing = false;
var maestro = "";                // nome de quem rege a sessao
var lineup = [];                 // (maestro) [{id, name, bits}]
var goResend = 0;
var goResend2 = false;
var frameNow = 0;                // relogio do quadro corrente (os handlers usam)
var caps = A.caps.probe();
var lastSig = {};                // assinaturas do desenho base (sem UI.custom)
var selM = null;                 // musico aberto no sheet de detalhe (id)
var stage = A.panels.split(A.layout.bounds({ top: 76 }), 104, 34);
var sheetOpen = false;

// desenho animado: usa o redesenho parcial quando a placa tem (S3) e cai no
// frame total + assinatura na CYD/hub antigo. draw pinta TUDO na area.
function custom(id, x, y, w, h, sig, full, draw) {
    if (A.custom && A.style && A.style.custom) { A.style.custom(id, x, y, w, h, sig, draw); return; }
    if (lastSig[id] !== sig) { lastSig[id] = sig; UI.invalidate(); }
    if (full) draw(x, y, w, h);
}

function bitsText(bits) {
    var v = [];
    for (var i = 0; i < VOICES.length; i++) if (bits & (1 << i)) v.push(VOICES[i]);
    return v.length ? v.join(" + ") : "ouvinte";
}
function voiceIcon(bits) {
    for (var i = 0; i < VOICES.length; i++) if (bits & (1 << i)) return ICONS[i];
    return "dot";
}
function present(now) {
    var out = [];
    for (var id in musos) {
        if (musos.hasOwnProperty(id) && musos[id].speaker && now - musos[id].at < 10000) out.push(id);
    }
    return out;
}
function presentCount(now) {
    var n = 0;
    for (var id in musos) {
        if (musos.hasOwnProperty(id) && musos[id].speaker && now - musos[id].at < 10000) n++;
    }
    return n;
}
function mixStr(h, s) {
    s = String(s);
    for (var i = 0; i < s.length; i++) h = (h * 33 + s.charCodeAt(i)) | 0;
    return h;
}
function loopMs(s) {
    var tot = 0;
    for (var n = 0; n < s.tracks[0].notes.length; n++) tot += s.tracks[0].notes[n][1];
    return tot * 15000 / s.bpm;
}

function conduct(now) {
    sess = 1 + Math.floor(Math.random() * 98);
    var ids = present(now);
    if (me.caps.speaker) ids.push(me.id);
    ids.sort();
    if (!ids.length) { UI.toast("Ninguém com alto-falante"); return; }
    var bits = {};
    for (var v = 0; v < VOICES.length; v++) {
        var who = ids[v % ids.length];
        bits[who] = (bits[who] || 0) | (1 << v);
    }
    lineup = [];
    for (var i = 0; i < ids.length; i++) {
        var id = ids[i];
        lineup.push({ id: id, name: id === me.id ? "Você" : musos[id].name, bits: bits[id] });
        if (id !== me.id) A.mesh.send(id, "a", sess + "." + songSel + "." + bits[id], { urgent: true });
    }
    // a contagem so sai depois das partes (o "ja!" leva ~1,5 s para cruzar)
    maestro = "Você";
    part = { song: songSel, bits: bits[me.id] || 0 };
    goResend = now + 1800;
    startAt = now + 1800 + LEAD;
    UI.invalidate();
}

function go(now) {
    var left = startAt - now;
    if (left > 200) A.mesh.send(null, "g", sess + "." + left, { ttl: 8 });
}

function stopAll() {
    A.mesh.send(null, "x", "" + sess, { ttl: 8 });
    stopLocal();
}
function stopLocal() {
    if (playing) System.musicStop();
    playing = false;
    startAt = 0;
    part = null;
    lineup = [];
    UI.invalidate();
}

function begin() {
    startAt = 0;
    if (!part || !part.bits) return;     // maestro sem alto-falante so rege
    var s = SONGS[part.song];
    var tr = [];
    for (var i = 0; i < s.tracks.length; i++) if (part.bits & (1 << i)) tr.push(s.tracks[i]);
    playing = System.playMusic({ bpm: s.bpm, loops: s.loops, tracks: tr });
    if (!playing) UI.toast("Alto-falante ocupado");
    UI.invalidate();
}

// handler do A.mesh.each: (de, op, resto, quadro). op "" = familia alheia.
function onMesh(from, op, rest, m) {
    if (!op) return;
    var a = rest.split(".");
    if (op === "h") {
        if (!musos[from]) UI.invalidate();
        musos[from] = { name: m.fromName || from, speaker: a[0] === "1", at: frameNow };
    } else if (op === "a") {
        var ns = parseInt(a[0], 10);
        if (ns === sess && part) return;                     // copia
        if (playing) System.musicStop();
        playing = false;
        sess = ns;
        part = { song: parseInt(a[1], 10) % SONGS.length, bits: parseInt(a[2], 10) };
        maestro = m.fromName || from;
        startAt = 0;
        UI.invalidate();
    } else if (op === "g") {
        if (parseInt(a[0], 10) !== sess || startAt || playing) return;   // 2a via ou sessao alheia
        var hops = Math.max(1, m.hops);
        startAt = frameNow + parseInt(a[1], 10) - (HOP0 + (hops - 1) * HOPN);
        UI.invalidate();
    } else if (op === "x") {
        if (parseInt(a[0], 10) === sess) stopLocal();
    }
}

// ---- portao da malha (2.0) -------------------------------------------------
// Mantem o contrato do celeros.mesh.gate: card + botao "Ligar a malha" na
// mesma area (o harness e a bancada tocam ali) e o aviso de placa sem BT.
function gate(full) {
    if (typeof CelerNet === "undefined" || typeof Pack === "undefined") {
        A.panels.article("radio", reader, full, [
            { s: "Esta placa não tem Bluetooth no firmware." },
            { s: "A orquestra precisa da malha CelerNet (app Matilha).", role: "caption", color: T.textDim }
        ]);
        return false;
    }
    if (CelerNet.status().active) return true;
    var hint = "Ligue a malha (app Matilha) para tocar junto com os aparelhos ao redor.";
    var height = Math.min(reader.h - 46, Math.max(112, UI.measureWrap(hint, reader.w - 16, "body") + 18));
    A.panels.article("network", { x: reader.x, y: reader.y, w: reader.w, h: height },
                     full, [{ s: hint }]);
    if (A.widgets.button("Ligar a malha", reader.x, reader.y + height + 8, reader.w, 38,
                         { icon: "wifi", bg: T.accent, textColor: T.onAccent })) {
        if (!CelerNet.start({})) UI.toast("Sem RAM para o rádio agora");
    }
    return false;
}

// ---- linhas da lista -------------------------------------------------------
function buildRows(c) {
    var now = c.now;
    var items = [];
    if (lineup.length) {
        for (var i = 0; i < lineup.length; i++) {
            var l = lineup[i];
            items.push({ label: l.name, sub: bitsText(l.bits), icon: voiceIcon(l.bits),
                         id: l.id,
                         right: l.id === me.id ? "você" : undefined,
                         rightColor: T.accent });
        }
    } else {
        var ids = present(now);
        if (me.caps.speaker) items.push({ label: "Você", sub: "músico", icon: "dot", id: me.id, right: "aqui" });
        for (var k = 0; k < ids.length; k++) {
            items.push({ label: musos[ids[k]].name, sub: "músico", icon: "dot", id: ids[k] });
        }
        if (part) items.unshift({ label: "Você", sub: bitsText(part.bits),
                                  icon: voiceIcon(part.bits), id: me.id,
                                  right: "sua voz", rightColor: T.accent });
    }
    if (!items.length) items.push({ label: "Esperando músicos", sub: "abra o Coral em outros aparelhos",
                                    icon: "dot", disabled: true });
    return items;
}

// carimbo barato (numero, sem alocar): a lista so muda quando a roda/sessao
// muda ou um musico entra/sai da janela de presenca
function rowsStamp(now) {
    var h = 5381;
    h = h * 7 + (me.caps.speaker ? 1 : 0);
    if (part) {
        h = h * 7 + part.bits;
        h = mixStr(h, maestro);
    }
    if (lineup.length) {
        h = h * 7 + 1;
        for (var i = 0; i < lineup.length; i++) {
            h = mixStr(h, lineup[i].id);
            h = mixStr(h, lineup[i].name);
            h = h * 7 + lineup[i].bits;
        }
    } else {
        for (var id in musos) {
            if (!musos.hasOwnProperty(id) || !musos[id].speaker || now - musos[id].at >= 10000) continue;
            h = mixStr(h, id);
            h = mixStr(h, musos[id].name);
            h = h * 7 + 1;
        }
    }
    return h;
}
var musoList = A.list.make(function () { return rowsStamp(System.millis()); },
                           function () { return buildRows({ now: System.millis() }); });

// ---- app -----------------------------------------------------------------
A.run({
    main: function (c) {
        var h = A.widgets.header("Coral", { full: c.full, actions: sheetOpen ? [] : [{ icon: "info", id: "sobre" }] });
        if (h.back && sheetOpen) { sheetOpen = false; UI.invalidate(); return; }
        if (h.back) {
            if (playing) System.musicStop();   // sai sem deixar a musica presa
            return A.BACK;
        }
        if (h.action === "sobre") return "ajuda";

        if (!gate(c.full)) return;

        me = A.mesh.me();
        var now = c.now;
        frameNow = now;
        A.mesh.each(onMesh);
        if (A.every(3000, "hello")) A.mesh.send(null, "h", me.caps.speaker ? "1" : "0", { ttl: 8 });
        // "ja!" em duas vias espacadas: a segunda cobre a primeira perdida
        if (goResend && now >= goResend) { goResend = goResend2 ? 0 : now + 700; go(now); goResend2 = !goResend2; }
        if (startAt && now >= startAt) begin();
        if (playing && !System.musicPlaying()) { playing = false; part = null; UI.invalidate(); }

        var busy = playing || startAt > 0;
        if (sheetOpen) {
            var player = selM === me.id ? "Você" : (musos[selM] ? musos[selM].name : selM);
            var bits = 0;
            for (var i = 0; i < lineup.length; i++) if (lineup[i].id === selM) bits = lineup[i].bits;
            if (A.panels.detail("muso", reader, c.full, [
                { s: player || "Músico", role: "title" },
                { s: bitsText(bits), color: T.accent },
                { s: "ID " + selM, role: "caption", color: T.textDim }
            ])) {
                sheetOpen = false;
                UI.invalidate();
            }
            return;
        }
        var ns = A.widgets.segmented(reader.x, safe.y, reader.w, 30, [SONGS[0].name, SONGS[1].name], songSel);
        if (ns !== songSel && !busy) { songSel = ns; UI.invalidate(); }

        // card da sessao: estado, maestro e o anel/equalizador
        var st, sub;
        var frac = 0;
        if (startAt) {
            var left = Math.max(0, startAt - now);
            st = "Entrada em " + Math.ceil(left / 1000) + " s";
            sub = maestro + " rege · prepare o instrumento";
            frac = 1 - left / LEAD;
        } else if (playing) {
            st = "Tocando: " + bitsText(part ? part.bits : 0);
            var nm = lineup.length ? lineup.length : 1;
            sub = SONGS[part.song].name + " · " + nm + (nm === 1 ? " músico" : " músicos");
            var s = SONGS[part.song];
            frac = Math.min(1, System.musicPos() / (loopMs(s) * s.loops));
        } else if (part && !part.bits) {
            st = "Ouvindo " + maestro;
            sub = "você não tem voz nesta sessão";
        } else if (part) {
            st = "Sua voz: " + bitsText(part.bits);
            sub = maestro ? maestro + " rege" : "aguardando a contagem";
        } else {
            st = "Pronto para reger";
            var nmus = presentCount(now) + (me.caps.speaker ? 1 : 0);
            sub = nmus + (nmus === 1 ? " músico na sala" : " músicos na sala");
        }
        var p = stage.summary, l = stage.list, b = stage.action;
        A.style.card(p.x, p.y, p.w, p.h, { full: c.full, pad: 6, draw: function (r) {
            var radius = stage.wide ? 31 : 21;
            var iconW = A.layout.widthForHeight(radius * 2) + 4;
            var textW = stage.wide ? r.w : r.w - iconW - 4;
            var ty = r.y + UI.text(st, r.x, r.y, { role: stage.wide ? "title" : "body",
                color: T.text, bg: r.bg, w: textW, lines: stage.wide ? 2 : 1, id: "st" }) + 4;
            UI.text(sub, r.x, ty, { role: "caption", color: T.textDim, bg: r.bg,
                                   w: textW, lines: 2, id: "sub" });
            var sig = playing ? "p" + Math.floor(System.musicPos() / 120)
                              : startAt ? "e" + Math.floor((startAt - now) / 120) : "i" + (part ? 1 : 0);
            var eqH = stage.wide ? 30 : 16;
            custom("eq", r.x, r.y + r.h - eqH, r.w, eqH, sig, c.full, function (x, y, w2, h2) {
                var n = 9, bw = Math.max(2, Math.floor(w2 / (n * 2)));
                var ph = playing ? Math.floor(System.musicPos() / 90) : Math.floor((startAt ? startAt - now : now) / 180);
                for (var i = 0; i < n; i++) {
                    var amp = playing ? (0.25 + 0.75 * Math.abs(Math.sin((ph + i) * 0.7)))
                                      : (part ? 0.35 : 0.15 + 0.1 * (i % 3));
                    var bh = Math.max(3, Math.round(h2 * amp));
                    System.fillRect(x + Math.round(i * (w2 - bw) / (n - 1)), y + h2 - bh, bw, bh,
                                    i % 2 ? T.accentD : T.accent);
                }
            });
            var ix = r.x + (stage.wide ? Math.floor((r.w - iconW) / 2) : r.w - iconW);
            var iy = r.y + (stage.wide ? r.h - eqH - 2 * radius - 8 : 8);
            custom("beat", ix, iy, iconW, 2 * radius + 2, "f" + Math.round(frac * 100), c.full,
                   function (x, y, w, h) {
                       var cx = x + Math.floor(w / 2), cy = y + radius + 1;
                       A.widgets.ring(cx, cy, radius, frac, { th: 4, bg: T.raised, color: T.accent });
                       A.icons.draw("play", cx - 9, cy - 9, 18, { color: T.accent });
                   });
        }});
        var rows = musoList.rows();
        var li = A.list.view("musos", l.x, l.y, l.w, l.h, rows,
                             { row: Math.max(34, UI.lineHeight("body") + UI.lineHeight("caption") + 6),
                               panel: true, rowR: 6 });
        if (li >= 0 && rows[li] && !rows[li].disabled) {
            UI.resetScroll("muso");
            selM = rows[li].id || null;
            sheetOpen = true;
            UI.invalidate();
        }

        var label = busy ? "Parar" : "Reger " + SONGS[songSel].name;
        if (A.style.button(label, b.x, b.y, b.w, b.h,
                           busy ? { variant: "danger" } : { variant: "primary" })) {
            if (busy) stopAll();
            else conduct(now);
        }
    },
    ajuda: function (c) {
        var h = A.widgets.header("Como tocar", { full: c.full });
        if (h.back) return A.BACK;
        A.panels.article("help", reader, c.full, [
            { s: "1. Abra o Coral nos aparelhos com alto-falante." },
            { s: "2. Escolha o arranjo e toque Reger em um deles." },
            { s: "3. As quatro vozes viram instrumentos divididos entre os músicos.", role: "caption", color: T.textDim },
            { s: "4. A contagem desconta a latência dos saltos: todos entram juntos.", role: "caption", color: T.textDim },
            { s: "Cada aparelho toca só a sua parte: a música inteira só existe na sala.", role: "caption", color: T.accent }
        ]);
    }
}, "main");
