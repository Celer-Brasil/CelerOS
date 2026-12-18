// Sentinela — alarme da casa feito de aparelhos CelerOS pela malha CelerNet
// (API 27). Qualquer aparelho com o app aberto vira CENTRAL (mostra e toca os
// alarmes); ligue "Vigiar" num deles e ele vira VIGIA: o relogio ou o cachorro
// parados na porta disparam com movimento (IMU), o microfone dispara com
// barulho e o botao Panico dispara de qualquer um. O alarme atravessa a casa
// por ate 8 saltos.
//
// Antissabotagem: a vigia armada da sinal a cada 5 s; se uma vigia armada
// SOME (desligada, sem bateria, levada para longe), as centrais disparam
// "vigia sumiu" — calar uma vigia e motivo de alarme, nao de silencio.
// Desarmar tudo pede o PIN escolhido ao armar (vai como hash: brinquedo de
// casa, nao cofre — a malha e aberta).
//
// CelerKit UI 2.0: header com ajustes, card-heroi de vigia (interruptor na
// mesma area de sempre), lista de vigias com
// estado/sinal e botoes de panico/desarme; tela de alarme com fundo piscando.
// Roda na CYD (sem BT): o portao explica e nada de malha e chamado.
//
// O protocolo no ar NAO mudou (compativel com Sentinela 1.0..1.3.1 e com o
// service.js do proprio pacote, que segue identico):
//   a^<0|1><sensores>        sinal da vigia (broadcast a cada 5 s, ttl 8)
//   a!<n>.<tipo>[id]         alarme n da origem: m movimento, s som,
//                            p panico, v<id> vigia sumiu (ttl 8, 2 vezes)
//   a-<hash do PIN>          desarmar tudo (ttl 8)

var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.icons");
require("celeros.app.widgets");
require("celeros.app.list");
require("celeros.app.panels");
require("celeros.app.mesh");

A.init();
A.style.preset("soft");
A.mesh.family("a");

var T = A.style.T;
var safe = A.layout.bounds({ top: 40 });
var reader = A.layout.constrain(safe, 620);
var hasImu = typeof Sensors !== "undefined" && Sensors.accel() !== null;
var hasMic = System.micLevel() >= 0;
// LED da placa: System.led so existe com a permissao "gpio" (o app nao pede
// consentimento de hardware por causa de um enfeite) — sem ela, nada acende
function led(r, g, b) { if (typeof System.led === "function") System.led(r, g, b); }
var KINDS = { m: "movimento", s: "barulho", p: "pânico", v: "vigia sumiu" };

var me = null;
var armed = Storage.get("armed", "0") === "1";
var pinHash = Storage.get("pin", "");
var useImu = hasImu, useMic = false;
var beatAt = -10000;
var armedAt = System.millis();
var base = null;             // aceleracao de repouso da vigia
var micAt = 0;
var alarmN = parseInt(Storage.get("n", "0"), 10) || 0;
var lastLocalAlarm = -99999;
var offBeats = 0;            // sinais de "desarmada" ainda por mandar
var lastPhase = -1;          // pisca do alarme
var frameNow = 0;            // relogio do quadro corrente (os handlers usam)
var caps = A.caps.probe();

var guards = {};             // id -> {name, armed, at, missing}
var seen = {};               // "origem:n" de alarmes ja tratados
// teto do dedup (o MESMO do service.js): cada alarme novo cria uma chave e
// um app aberto por horas guardava o mapa inteiro no heap
var SEEN_MAX = 64;
var seenQ = [];              // chaves na ordem de entrada (evicta a mais antiga)
function mark(key) {
    if (seen[key]) return false;
    seen[key] = true;
    seenQ.push(key);
    if (seenQ.length > SEEN_MAX) delete seen[seenQ.shift()];
    return true;
}
var meshWasActive = false;   // malha ligada no frame anterior
var ringing = null;          // {zone, kind, at}
var history = [];            // ["zona: tipo", ...]
var resend = [];             // [{op, payload, at}] segunda via dos alarmes
var panes = A.panels.split(safe, 96, A.layout.columns(safe, 320, 6) > 1 ? 110 : 64);
var sheetOpen = false;
var sheetGuard = "";         // id da vigia aberta no sheet

function hashPin(p) {
    var h = 0x2F1B;
    p = "" + p;
    for (var i = 0; i < p.length; i++) h = ((h << 5) - h + p.charCodeAt(i) * 131) & 0xFFFF;
    return ("000" + h.toString(16)).slice(-4);
}

function ring(zone, kind, now) {
    ringing = { zone: zone, kind: kind, at: now };
    history.unshift(zone + ": " + (KINDS[kind] || kind));
    if (history.length > 4) history.pop();
    System.keepAwake(60000);
    System.notify("Sentinela", zone + ": " + (KINDS[kind] || kind));
    UI.invalidate();
}

function raise(kind, extra, now) {
    alarmN++;
    Storage.set("n", "" + alarmN);
    var payload = alarmN + "." + kind + (extra || "");
    mark(me.id + ":" + alarmN);
    A.mesh.send(null, "!", payload, { ttl: 8 });
    resend.push({ op: "!", payload: payload, at: now + 1000 });
    ring(kind === "v" ? nameOf(extra) : "Aqui (" + me.name + ")", kind, now);
}

function nameOf(id) { return guards[id] ? guards[id].name : id; }

function setArmed(on, now) {
    if (on && !pinHash) {
        var pin = System.prompt("PIN para desarmar (4+ dígitos)", "");
        if (!pin || ("" + pin).length < 4) { UI.toast("Sem PIN, sem vigia"); return; }
        pinHash = hashPin(pin);
        Storage.set("pin", pinHash);
    }
    armed = on;
    armedAt = now;
    offBeats = on ? 0 : 3;       // as centrais param de vigiar o sumico
    base = null;
    Storage.set("armed", on ? "1" : "0");
    beatAt = -10000;             // avisa as centrais ja
    UI.invalidate();
}

function sense(now) {
    if (!armed || now - armedAt < 3000) return;          // tempo de sair de perto
    if (now - lastLocalAlarm < 10000) return;            // um alarme por vez
    if (useImu) {
        var a = Sensors.accel();
        if (a) {
            if (!base) base = a;
            var d = Math.abs(a.x - base.x) + Math.abs(a.y - base.y) + Math.abs(a.z - base.z);
            if (d > 0.35) { lastLocalAlarm = now; base = a; raise("m", "", now); return; }
            // deriva lenta (temperatura) acompanha a base
            base = { x: base.x * 0.98 + a.x * 0.02, y: base.y * 0.98 + a.y * 0.02, z: base.z * 0.98 + a.z * 0.02 };
        }
    }
    if (useMic && now - micAt > 1500) {
        micAt = now;
        if (System.micLevel() > 60) { lastLocalAlarm = now; raise("s", "", now); }
    }
}

// handler do A.mesh.each: (de, op, resto, quadro). op "" = familia alheia.
function onMesh(from, op, rest, m) {
    if (op === "^") {
        var g = guards[from] || (guards[from] = { name: m.fromName || from, missing: false });
        g.armed = rest.charAt(0) === "1";
        g.at = frameNow;
        g.name = m.fromName || g.name;
        g.missing = false;
        UI.invalidate();
    } else if (op === "!") {
        var dot = rest.indexOf(".");
        var key = from + ":" + rest.substring(0, dot);
        if (!mark(key)) return;
        var kind = rest.charAt(dot + 1);
        if (kind === "v") {
            var who = rest.substring(dot + 2);
            if (!mark("v:" + who)) return;         // outra central ja avisou
            if (guards[who]) guards[who].missing = true;
            ring(nameOf(who), "v", frameNow);
        } else {
            ring(m.fromName || from, kind, frameNow);
        }
    } else if (op === "-") {
        // desarme: quem tem PIN conferencia o hash — hash errado nao cala o
        // alarme nem desarma (antes qualquer quadro a- silenciava as
        // centrais, armadas ou nao); quem nunca armou nao tem como conferir
        // e confia, para o desarme continuar funcionando na casa toda
        if (pinHash) {
            if (rest === pinHash) {
                if (armed) {
                    setArmed(false, frameNow);
                    UI.toast("Desarmada por " + (m.fromName || from));
                }
                ringing = null;
                UI.invalidate();
            }
        } else {
            ringing = null;
            UI.invalidate();
        }
    }
}

function watchdog(now) {
    for (var id in guards) {
        if (!guards.hasOwnProperty(id)) continue;
        var g = guards[id];
        if (g.armed && !g.missing && now - g.at > 16000) {
            g.missing = true;
            if (mark("v:" + id)) raise("v", id, now);
        }
    }
}

function disarmAll(now) {
    var pin = System.prompt("PIN das vigias", "");
    if (!pin) return;
    var h = hashPin(pin);
    A.mesh.send(null, "-", h, { ttl: 8 });
    resend.push({ op: "-", payload: h, at: now + 1000 });
    if (armed && h === pinHash) setArmed(false, now);
    ringing = null;
    for (var id in guards) if (guards.hasOwnProperty(id)) guards[id].missing = false;
    UI.invalidate();
}

// ---- portao da malha (2.0) -------------------------------------------------
function gate(full) {
    if (typeof CelerNet === "undefined" || typeof Pack === "undefined") {
        A.panels.article("radio", reader, full, [
            { s: "Esta placa não tem Bluetooth no firmware." },
            { s: "A Sentinela fala pela malha CelerNet (app Matilha). O alarme local ainda pode tocar se você armar.", role: "caption", color: T.textDim }
        ]);
        return false;
    }
    if (CelerNet.status().active) return true;
    var hint = "Ligue a malha (app Matilha): a Sentinela fala pela CelerNet.";
    var height = Math.min(reader.h - 46, Math.max(112, UI.measureWrap(hint, reader.w - 16, "body") + 18));
    A.panels.article("network", { x: reader.x, y: reader.y, w: reader.w, h: height },
                     full, [{ s: hint }]);
    if (A.widgets.button("Ligar a malha", reader.x, reader.y + height + 8, reader.w, 38,
                         { icon: "wifi", bg: T.accent, textColor: T.onAccent })) {
        if (!CelerNet.start({})) UI.toast("Sem RAM para o rádio agora");
    }
    return false;
}

function guardRows(now) {
    var items = [];
    for (var id in guards) {
        if (!guards.hasOwnProperty(id)) continue;
        var g = guards[id];
        var age = Math.floor((now - g.at) / 1000);
        items.push({
            label: g.name,
            sub: g.missing ? "SUMIU há " + age + " s" : (g.armed ? "armada" : "desarmada") +
                 " · sinal há " + age + " s",
            icon: g.missing ? "alert" : (g.armed ? "check" : "dot"),
            right: g.missing ? "!" : g.armed ? "ON" : "off",
            rightColor: g.missing ? T.err : g.armed ? T.ok : T.textDim,
            gid: id
        });
    }
    if (!items.length) items.push({ label: "Nenhuma vigia ouvida",
                                    sub: "ligue Vigiar em outro aparelho", icon: "dot",
                                    disabled: true });
    return items;
}
function guardStamp(now) {
    var h = 5381;
    for (var id in guards) {
        if (!guards.hasOwnProperty(id)) continue;
        var g = guards[id];
        for (var i = 0; i < id.length; i++) h = (h * 33 + id.charCodeAt(i)) | 0;
        h = (h * 7 + (g.armed ? 1 : 0) + (g.missing ? 2 : 0)) | 0;
        h = (h * 7 + Math.floor((now - g.at) / 1000)) | 0;
    }
    return h;
}
function guardCount() {
    var n = 0;
    for (var id in guards) if (guards.hasOwnProperty(id)) n++;
    return n;
}
var guardList = A.list.make(function () { return guardStamp(System.millis()); },
                            function () { return guardRows(System.millis()); });

// ---- app -----------------------------------------------------------------
A.run({
    main: function (c) {
        var now = c.now;
        frameNow = now;
        var phase = ringing ? Math.floor((now - ringing.at) / 400) : -1;
        var flash = phase >= 0 && phase % 2 === 0;
        // fundo do alarme: o A.run fixa UI.begin no tema, o vermelho vai por
        // cima (frame cheio; o pisca invalida no cambio de fase, la embaixo)
        if (c.full && ringing && flash) System.fillRect(0, 0, 240, 320, T.err);
        var h = A.widgets.header("Sentinela", { full: c.full,
            actions: ringing || sheetOpen ? [] : [{ icon: "gear", id: "cfg" }] });
        if (h.back && sheetOpen && !ringing) { sheetOpen = false; UI.invalidate(); return; }
        if (h.back) { led(0, 0, 0); return A.BACK; }
        if (h.action === "cfg") return "config";
        if (!gate(c.full)) {
            meshWasActive = false;   // desligou: ao religar, ciclo de graca
            return;
        }
        me = A.mesh.me();
        if (!meshWasActive) {
            // malha (re)ligada: os "at" das vigias pararam no passado e o
            // watchdog dispararia "sumiu" para todas as armadas de uma vez
            meshWasActive = true;
            for (var gid in guards) {
                if (guards.hasOwnProperty(gid)) { guards[gid].at = now; guards[gid].missing = false; }
            }
        }
        A.mesh.each(onMesh);
        for (var r = 0; r < resend.length; r++) {
            if (now >= resend[r].at) {
                A.mesh.send(null, resend[r].op, resend[r].payload, { ttl: 8 });
                resend.splice(r--, 1);
            }
        }
        if (now - beatAt > 5000) {
            beatAt = now;
            if (armed || offBeats > 0) {
                if (!armed) offBeats--;
                A.mesh.send(null, "^", (armed ? "1" : "0") + (useImu ? "m" : "") + (useMic ? "s" : ""), { ttl: 8 });
            }
        }
        sense(now);
        watchdog(now);

        if (ringing) {
            if (phase !== lastPhase) {
                lastPhase = phase;
                UI.invalidate();
                led(flash ? 255 : 0, 0, 0);
                System.beep(flash ? 1400 : 900, 60);
            }
            // empilhado pela altura devolvida: o display no 4848 mede 37 px
            // e o titulo em +64 fixo caia dentro dele (o caption em +86 caia
            // dentro do titulo)
            var end = reader.y + reader.h;
            A.style.card(reader.x, reader.y, reader.w, reader.h - 102, { full: c.full, pad: 6, elev: 0, draw: function (rc) {
                A.icons.draw("alert", 105, rc.y, 30, { color: T.text });
                var ay = rc.y + 36;
                ay += UI.text("ALARME", 120, ay, { role: "display", align: "center",
                                                   color: T.text, bg: rc.bg, id: "al1" }) + 2;
                ay += UI.text(ringing.zone, 120, ay, { role: "title", align: "center",
                                                       w: rc.w, lines: 1, color: T.text, bg: rc.bg, id: "al2" }) + 2;
                UI.text(KINDS[ringing.kind] || ringing.kind, 120, ay,
                        { align: "center", color: T.text, bg: rc.bg, id: "al3" });
            }});
            if (A.style.button("Silenciar aqui", reader.x, end - 96, reader.w, 40, { variant: "secondary" })) {
                ringing = null; led(0, 0, 0);
            }
            if (A.style.button("Desarmar tudo (PIN)", reader.x, end - 50, reader.w, 46, { variant: "danger" })) {
                disarmAll(now);
            }
            return;
        }

        if (sheetOpen) {
            var gg = guards[sheetGuard];
            if (A.panels.detail("guard", reader, c.full, gg ? [
                { s: gg.name, role: "title" },
                { s: gg.missing ? "SUMIU do ar" : (gg.armed ? "Armada" : "Desarmada"),
                  color: gg.missing ? T.err : (gg.armed ? T.ok : T.textDim) },
                { s: "Sinal há " + Math.floor((now - gg.at) / 1000) + " s · ID " + sheetGuard, role: "caption" },
                { s: gg.missing ? "A casa já recebeu o alerta." : "A vigia envia um sinal a cada 5 s.",
                  role: "caption", color: T.textDim }
            ] : [{ s: "Vigia sumiu da lista" }])) {
                sheetOpen = false;
                UI.invalidate();
            }
            return;
        }

        var p = panes.summary, l = panes.list, b = panes.action;
        A.style.card(p.x, p.y, p.w, p.h, { full: c.full, pad: 7, draw: function (rc) {
            var y = rc.y;
            if (panes.wide) {
                A.icons.draw(armed ? "alert" : "dot", rc.x, y, 24, { color: armed ? T.err : T.textDim });
                y += 32;
            }
            y += UI.text(armed ? "Vigiando" : "Desarmada", rc.x, y,
                         { role: panes.wide ? "body" : "title", color: armed ? T.err : T.text,
                           bg: rc.bg, w: rc.w - (panes.wide ? 0 : 48), lines: 1, id: "armst" }) + 6;
            y = Math.max(y, rc.y + 34);
            UI.text(armed ? "Vigia há " + Math.floor((now - armedAt) / 1000) + " s"
                          : "Use o interruptor para armar", rc.x, y,
                    { role: "caption", color: T.textDim, bg: rc.bg, w: rc.w, lines: 1, id: "armsub" });
            var sens = [];
            if (useImu) sens.push("movimento");
            if (useMic) sens.push("barulho");
            sens.push("pânico");
            UI.text("Dispara: " + sens.join(", "), rc.x, rc.y + rc.h - UI.lineHeight("caption") - 3,
                    { role: "caption", color: armed ? T.ok : T.textDim, bg: rc.bg,
                      w: rc.w, lines: 1, id: "sens" });
        }});
        var want = UI.toggle(p.x + p.w - 52, p.y + 9, armed);
        if (want !== armed) setArmed(want, now);
        var rows = guardList.rows();
        var li = A.list.view("guards", l.x, l.y, l.w, l.h, rows,
                             { row: Math.max(38, UI.lineHeight("body") + UI.lineHeight("caption") + 6),
                               panel: true, rowR: 6 });
        if (li >= 0 && rows[li] && !rows[li].disabled) {
            UI.resetScroll("guard");
            sheetGuard = rows[li].gid;
            sheetOpen = true;
            UI.invalidate();
        }
        UI.text(history.length ? "Último: " + history[0] : "Vigias na rede: " + guardCount(), b.x, b.y,
                { role: "caption", w: b.w, lines: 1, id: "hist" });
        var bw = panes.wide ? b.w : Math.floor((b.w - 6) / 2);
        if (A.style.button("Pânico", b.x, b.y + 24, bw, 40,
                           { variant: "danger" })) raise("p", "", now);
        if (A.style.button("Desarmar", b.x + b.w - bw, b.y + b.h - 40, bw, 40,
                           { variant: "secondary" })) disarmAll(now);
    },
    config: function (c) {
        var h = A.widgets.header("Ajustes", { full: c.full });
        if (h.back) return A.BACK;
        A.style.card(reader.x, reader.y, reader.w, 158, { full: c.full, pad: 6, draw: function (r) {
            UI.text("Sensores da vigia", r.x, r.y, { role: "caption", color: T.textDim, bg: r.bg, w: r.w });
            var my = r.y + 20;
            my += UI.text("Movimento", r.x, my,
                          { w: r.w - 48, bg: r.bg, color: hasImu ? T.text : T.textDim, id: "imu" }) + 2;
            my += UI.text(hasImu ? "acelerômetro da placa" : "sem acelerômetro nesta placa",
                          r.x, my, { role: "caption", color: T.textDim, bg: r.bg, w: r.w - 48 }) + 4;
            if (hasImu) {
                var ni = UI.toggle(r.x + r.w - 44, r.y + 20, useImu);
                if (ni !== useImu) { useImu = ni; UI.invalidate(); }
            }
            var ky = my + 6, micY = ky;
            ky += UI.text("Barulho", r.x, ky,
                          { w: r.w - 48, bg: r.bg, color: hasMic ? T.text : T.textDim, id: "mic" }) + 2;
            ky += UI.text(hasMic ? "microfone da placa" : "sem microfone nesta placa",
                          r.x, ky, { role: "caption", color: T.textDim, bg: r.bg, w: r.w - 48 }) + 4;
            if (hasMic) {
                var nm = UI.toggle(r.x + r.w - 44, micY, useMic);
                if (nm !== useMic) { useMic = nm; UI.invalidate(); }
            }
            var dy = ky + 8;
            A.style.divider(r.x, dy, r.w);
            UI.text("PIN: " + (pinHash ? "definido" : "nenhum"), r.x, dy + 10,
                    { role: "caption", color: T.textDim, bg: r.bg, w: r.w, lines: 1 });
        }});
        A.panels.article("info", { x: reader.x, y: reader.y + 164, w: reader.w, h: reader.h - 164 },
            c.full, [{ s: caps.bt ? "O alarme alcança até 8 saltos. A casa recebe um aviso se uma vigia sumir."
                                 : "O alarme entre aparelhos precisa da CelerNet.",
                       role: "caption", color: caps.bt ? T.textDim : T.warn }]);
    }
}, "main");
