// Mural — recados que se espalham sozinhos pela malha CelerNet (API 27).
// Escreva um recado e ele chega a todo aparelho com o Mural aberto — inclusive
// os que estavam DESLIGADOS ou longe na hora: cada mural guarda os recados
// (Storage) e conversa com os vizinhos de tempos em tempos, comparando um
// resumo. Resumo diferente = alguem esta desatualizado = os dois empurram o
// que tem. E o algoritmo Trickle (RFC 6206, o mesmo das redes de sensores):
// em silencio quando todos concordam, rapido quando alguem chega atrasado.
//
// CelerKit UI 2.0: header com acoes, card de sincronia (recados + vizinhos em
// dia), lista rica com autor/hora e leitura rolavel do recado. Roda na CYD
// (sem BT): o portao explica e o app nao chama nada de malha.
//
// O protocolo no ar NAO mudou (compativel com Mural 1.0..1.3.1 e com o
// service.js do proprio pacote, que segue identico):
//   m+<id>|<autor>|<texto>   recado (novo: ttl 4; refofocado: ttl 1)
//   m#<qtd>.<hash>           resumo do mural (ttl 1, so vizinhos diretos)

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.icons");
require("celeros.app.widgets");
require("celeros.app.list");
require("celeros.app.panels");
require("celeros.app.mesh");

A.init();
A.style.preset("soft");
A.mesh.family("m");

var T = A.style.T;
var safe = A.layout.bounds({ top: 40 });
var reader = A.layout.constrain(safe, 620);
var MAX_POSTS = 24, MAX_TXT = 48, MAX_ID = 24, MAX_BY = 16;
var IMIN = 4000, IMAX = 32000;

var posts = [];            // [{id, by, txt, at}] mais novo primeiro
var known = {};            // id -> true
var postsRev = 0;          // muda quando o mural muda (carimbo dos caches)
var me = null;
var mySeq = parseInt(Storage.get("seq", "0"), 10) || 0;
var frameNow = 0;          // relogio do quadro corrente (os handlers usam)
var panes = A.panels.split(safe, 80, 40);
var sheetOpen = false;
var sheetPost = null;

function load() {
    try {
        var a = JSON.parse(Storage.get("posts", "[]"));
        for (var i = 0; i < a.length; i++) {
            posts.push({ id: a[i][0], by: a[i][1], txt: a[i][2], at: -1 });
            known[a[i][0]] = true;
        }
    } catch (e) { posts = []; known = {}; }
}
function save() {
    var a = [];
    for (var i = 0; i < posts.length; i++) a.push([posts[i].id, posts[i].by, posts[i].txt]);
    // NVS cheio nao pode derrubar o app aberto ("Erro no app"): o mural segue
    // em RAM e a proxima mudanca tenta gravar de novo
    try { Storage.set("posts", JSON.stringify(a)); } catch (e) {}
}
function addPost(id, by, txt, now) {
    if (known[id]) return false;
    known[id] = true;
    posts.unshift({ id: id, by: by, txt: txt, at: now });
    // o que sai pelo fundo fica em known: a fofoca dos vizinhos nao o ressuscita
    while (posts.length > MAX_POSTS) posts.pop();
    postsRev++;
    save();
    UI.invalidate();
    return true;
}

// resumo: quantidade + hash dos ids (ordem nao importa). Cacheado por
// postsRev: ele era recalculado (e alocado) a cada quadro para a linha de
// sincronia e de novo a cada resumo m# recebido.
var digestCache = null;
function digest() {
    if (digestCache && digestCache.rev === postsRev) return digestCache.d;
    var ids = [];
    for (var i = 0; i < posts.length; i++) ids.push(posts[i].id);
    ids.sort();
    var h = 5381;
    var s = ids.join(",");
    for (var k = 0; k < s.length; k++) h = ((h * 33) ^ s.charCodeAt(k)) & 0xFFFF;
    var d = posts.length + "." + h.toString(16);
    digestCache = { rev: postsRev, d: d };
    return d;
}

// ---- Trickle -------------------------------------------------------------
var I = IMIN, iStart = 0, tFire = 0, fired = false, consistent = 0;
var neigh = {};            // vizinho -> {d: resumo, at, name}
var pushQ = [];            // ids a refofocar
var pushAt = 0;
var lastSent = {};         // id -> quando EU refofoquei (supressao)
var lastHeard = {};        // id -> quando OUVI alguem refofocar (supressao)
var confirmAt = 0;         // resumo de confirmacao agendado (0 = nenhum)
function newInterval(now, len) {
    I = len;
    iStart = now;
    tFire = now + I / 2 + Math.floor(Math.random() * (I / 2));
    fired = false;
    consistent = 0;
}
function inconsistent(now) {
    if (I > IMIN) newInterval(now, IMIN);
    // empurra o que temos, do mais novo ao mais velho (o outro lado faz igual)
    pushQ = [];
    for (var i = 0; i < posts.length && pushQ.length < 6; i++) {
        var id = posts[i].id;
        if (now - (lastSent[id] || -99999) > 20000 && now - (lastHeard[id] || -99999) > 8000) pushQ.push(id);
    }
}
function trickle(now) {
    if (!fired && now >= tFire) {
        fired = true;
        if (consistent < 1) A.mesh.send(null, "#", digest(), { ttl: 1 });
    }
    if (confirmAt && now >= confirmAt) {
        confirmAt = 0;
        A.mesh.send(null, "#", digest(), { ttl: 1 });
    }
    if (now - iStart >= I) newInterval(now, Math.min(IMAX, I * 2));
    if (pushQ.length && now >= pushAt) {
        var id = pushQ.shift();
        for (var i = 0; i < posts.length; i++) {
            if (posts[i].id !== id) continue;
            if (now - (lastHeard[id] || -99999) > 8000 &&
                A.mesh.send(null, "+", id + "|" + posts[i].by + "|" + posts[i].txt, { ttl: 1 })) lastSent[id] = now;
        }
        pushAt = now + 1500;
    }
}

// handler do A.mesh.each: (de, op, resto, quadro). op "" = familia alheia.
function onMesh(from, op, rest, m) {
    if (op === "+") {
        var p1 = rest.indexOf("|"), p2 = rest.indexOf("|", p1 + 1);
        if (p1 < 1 || p2 < 0) return;
        // id/autor vem da rede: corta no teto (o Storage do mural e finito)
        var id = rest.substring(0, p1).substring(0, MAX_ID);
        lastHeard[id] = frameNow;
        if (addPost(id, rest.substring(p1 + 1, p2).substring(0, MAX_BY),
                    rest.substring(p2 + 1).substring(0, MAX_TXT), frameNow)) {
            System.beep(1500, 30);
            inconsistent(frameNow);     // novidade: acelera o Trickle (outros podem nao ter)
        }
    } else if (op === "#") {
        var prev = neigh[from];
        neigh[from] = { d: rest, at: frameNow, name: m.fromName || from };
        if (rest === digest()) {
            consistent++;
            // o vizinho acabou de alcancar o nosso resumo: confirma uma vez
            // (a supressao do Trickle o deixaria sem saber que esta em dia)
            if (!prev || prev.d !== rest) confirmAt = frameNow + 300 + Math.floor(Math.random() * 1200);
        } else {
            inconsistent(frameNow);
        }
    }
}

function write() {
    var txt = System.prompt("Recado para o mural", "");
    if (!txt) return;
    txt = ("" + txt).substring(0, MAX_TXT).split("|").join("/");
    mySeq++;
    Storage.set("seq", "" + mySeq);
    var id = me.id + mySeq.toString(36);
    var now = System.millis();
    addPost(id, me.name, txt, now);
    if (!A.mesh.send(null, "+", id + "|" + me.name + "|" + txt, { ttl: 4 })) {
        UI.toast("Fila cheia: o recado sai na próxima conversa");
    }
    lastSent[id] = now;
    inconsistent(now);
}

function ago(at, now) {
    if (at < 0) return "guardado";
    var s = Math.floor((now - at) / 1000);
    return s < 60 ? "agora" : "há " + Math.floor(s / 60) + " min";
}

// ---- portao da malha (2.0) -------------------------------------------------
function gate(full) {
    if (typeof CelerNet === "undefined" || typeof Pack === "undefined") {
        A.panels.article("radio", reader, full, [
            { s: "Esta placa não tem Bluetooth no firmware." },
            { s: "O mural fala pela malha CelerNet (app Matilha).", role: "caption", color: T.textDim }
        ]);
        return false;
    }
    if (CelerNet.status().active) return true;
    var hint = "Ligue a malha (app Matilha) para trocar recados com os aparelhos ao redor.";
    var height = Math.min(reader.h - 46, Math.max(112, UI.measureWrap(hint, reader.w - 16, "body") + 18));
    A.panels.article("network", { x: reader.x, y: reader.y, w: reader.w, h: height },
                     full, [{ s: hint }]);
    if (A.widgets.button("Ligar a malha", reader.x, reader.y + height + 8, reader.w, 38,
                         { icon: "wifi", bg: T.accent, textColor: T.onAccent })) {
        if (!CelerNet.start({})) UI.toast("Sem RAM para o rádio agora");
    }
    return false;
}

// linhas do mural: rebuild so quando o mural muda ou o minuto vira (o "ha N
// min" das linhas envelhece)
var postList = A.list.make(function () {
    return postsRev * 100000 + Math.floor(A.now() / 60000);
}, function () {
    var now = A.now();
    var items = [];
    for (var i = 0; i < posts.length; i++) {
        items.push({ label: posts[i].txt, sub: posts[i].by + " · " + ago(posts[i].at, now),
                     icon: "dot" });
    }
    if (!items.length) items.push({ label: "Mural vazio: escreva o primeiro recado",
                                    sub: "os recados ficam guardados e viajam sozinhos",
                                    icon: "dot", disabled: true });
    return items;
});

function findPost(id) {
    for (var i = 0; i < posts.length; i++) if (posts[i].id === id) return posts[i];
    return null;
}

load();
newInterval(System.millis(), IMIN);

// ---- app -----------------------------------------------------------------
A.run({
    main: function (c) {
        var h = A.widgets.header("Mural", { full: c.full, actions: sheetOpen ? [] : [{ icon: "info", id: "sobre" }] });
        if (h.back && sheetOpen) { sheetOpen = false; UI.invalidate(); return; }
        if (h.back) return A.BACK;
        if (h.action === "sobre") return "sobre";
        if (!gate(c.full)) return;

        me = A.mesh.me();
        var now = c.now;
        frameNow = now;
        A.mesh.each(onMesh);
        trickle(now);

        if (sheetOpen) {
            var post = findPost(sheetPost);
            if (A.panels.detail("post", reader, c.full, post ? [
                { s: post.by, role: "title" },
                { s: ago(post.at, now), role: "caption", color: T.textDim },
                { s: post.txt }
            ] : [{ s: "Recado indisponível" }])) {
                sheetOpen = false;
                UI.invalidate();
            }
            return;
        }

        // quantos vizinhos (ouvidos nos ultimos 70 s) concordam com o nosso resumo
        var d = digest(), agree = 0, nn = 0;
        for (var k in neigh) {
            if (!neigh.hasOwnProperty(k) || now - neigh[k].at > 70000) continue;
            nn++;
            if (neigh[k].d === d) agree++;
        }
        var sync = posts.length + " recados · " +
                   (nn ? (agree === nn ? "em dia com " + nn + " vizinho" + (nn > 1 ? "s" : "")
                                       : "sincronizando " + (nn - agree) + " de " + nn)
                        : "sem vizinhos ainda");
        var p = panes.summary, l = panes.list, b = panes.action;
        A.style.card(p.x, p.y, p.w, p.h, { full: c.full, pad: 6, draw: function (r) {
            var y = r.y;
            if (panes.wide) {
                A.icons.draw("wifi", r.x, y, 26, { color: nn ? T.ok : T.textDim });
                y += 36;
                y += UI.text("Sincronização", r.x, y, { role: "body", bg: r.bg, w: r.w }) + 10;
            }
            y += UI.text(sync, r.x, y, { role: "caption", w: r.w, lines: 2, id: "sync",
                          color: nn && agree === nn ? T.ok : T.text, bg: r.bg }) + 5;
            UI.text(nn ? "Vizinhos em dia: " + agree + "/" + nn : "Abra o Mural em outra tela",
                    r.x, y, { role: "caption", color: T.textDim, bg: r.bg, w: r.w, lines: 1, id: "sync2" });
            UI.progress(r.x, r.y + r.h - 7, r.w, 6, nn ? Math.round(100 * agree / nn) : 0);
        }});

        var li = A.list.view("posts", l.x, l.y, l.w, l.h, postList.rows(),
                             { row: Math.max(42, UI.lineHeight("body") + UI.lineHeight("caption") + 8),
                               panel: true, rowR: 7, pad: 4 });
        if (li >= 0 && posts[li]) {
            UI.resetScroll("post");
            sheetPost = posts[li].id;
            sheetOpen = true;
            UI.invalidate();
        }
        if (A.style.button("Escrever recado", b.x, b.y, b.w, b.h)) write();
    },
    sobre: function (c) {
        var h = A.widgets.header("Como funciona", { full: c.full });
        if (h.back) return A.BACK;
        // paragrafos EMPILHADOS pela altura medida e ROLAVEIS (mesmo conserto
        // do "Como jogar" da Batata): no 4848 o corpo de 3 linhas passa dos
        // offsets fixos de 52/104 e os paragrafos se sobrepunham
        var SOBRE = [
            { s: "Cada Mural guarda os recados no aparelho e compara um resumo com os vizinhos.",
              role: "body", color: T.text },
            { s: "Resumo diferente: os dois empurram o que têm, do mais novo ao mais velho.",
              role: "caption", color: T.textDim },
            { s: "Quando todos concordam, o Trickle fica em silêncio e recomeça devagar.",
              role: "caption", color: T.textDim },
            { s: "O recado chega até a quem estava desligado: o vizinho que ouviu guarda por você.",
              role: "caption", color: T.accent }
        ];
        A.panels.article("help", reader, c.full, SOBRE);
    }
}, "main");
