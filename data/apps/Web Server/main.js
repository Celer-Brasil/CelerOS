// CelerOS Web Server 2.0 — app de sistema: liga/desliga o servidor web da
// placa (porta 80: file manager, upload e OTA), mostra o IP e a senha e o
// armazenamento. UI kit 2.0 (celeros.app.style) nos cards; o estado e relido
// no A.every (nunca por frame) e o toggle aplica na hora via webSetActive,
// sem reboot. Build sem o servidor web (CELEROS_WEB_SERVER off) degrada com
// uma explicacao em vez de estourar: toda chamada e feature-detectada e
// protegida por try/catch.

var A = require("celeros.app");
require("celeros.app.style");

require("celeros.app.layout");
A.init({ navigation: true });
var T = A.T;
var L = A.layout.bounds({ top: 40 });
var cap = UI.lineHeight("caption"), body = UI.lineHeight("body");
var statusH = Math.max(56, body + cap + 22);
var diskH = Math.max(74, cap + 2 * (body + 10) + 16);
var accessY = L.y + statusH + 5, diskY = L.y + L.h - diskH;
var accessH = diskY - accessY - 5;
var reveal = false;

// recurso presente neste firmware? (webSetActive so existe com o servidor)
var SUP = typeof System.wifiStatus === "function" &&
          typeof System.webSetActive === "function" &&
          typeof System.webActive === "function";

// ---- estado ----------------------------------------------------------------
var st = { connected: false, ip: "", webServer: false };
var auth = { user: "admin", pass: "" };
var loc = 0, locTot = 0, sd = 0, sdTot = 0, temSd = false;

function kb(n) {
    if (!(n > 0)) return "0 B";
    if (n < 1024) return n + " B";
    if (n < 1048576) return (n / 1024).toFixed(1) + " KB";
    if (n < 1073741824) return (n / 1048576).toFixed(1) + " MB";
    return (n / 1073741824).toFixed(1) + " GB";
}
function lerStatus() {
    var ns = st;
    try { ns = System.wifiStatus() || st; } catch (e) { ns = st; }
    if (SUP) {
        try { ns.webServer = !!System.webActive(); } catch (e2) {}
    }
    var ip = ns.ip || "";
    if (!ip && ns.connected) {
        try { ip = System.getIPAddress() || ""; } catch (e3) {}
    }
    if (!ns.webServer || !ns.connected || ip !== st.ip) reveal = false;
    st = ns;
    st.ip = ip;
    if (st.webServer) {
        try {
            var a = System.webAuthInfo();
            if (a) {
                if (a.pass !== auth.pass) reveal = false;
                auth = a;
            }
        } catch (e4) {}
    }
}
function lerEspaco() {
    try { loc = FS.getFreeSpace("/local") || 0; locTot = FS.getTotalSpace("/local") || 0; } catch (e) {}
    try {
        sdTot = FS.getTotalSpace("/sd") || 0;
        temSd = sdTot > 0;
        sd = temSd ? (FS.getFreeSpace("/sd") || 0) : 0;
    } catch (e2) { temSd = false; sd = 0; sdTot = 0; }
}
function setServer(on) {
    A.busy("Aplicando...");       // UM frame antes da chamada que trava
    try { System.webSetActive(on); } catch (e) {}
    lerStatus();
    UI.invalidate();
}

// ---- cards ------------------------------------------------------------------
function statusCard(c) {
    A.style.card(L.x, L.y, L.w, statusH, { full: c.full, pad: 8,
        draw: function (r) {
            var active = SUP && st.webServer;
            var label = !SUP ? "Indisponível" : !active ? "Desligado" :
                        st.connected ? "Ativo na porta 80" : "Ativo sem Wi-Fi";
            var y = r.y + (r.h - body - cap - 3) / 2;
            UI.text("Servidor web", r.x, y, { w: r.w - 50 });
            UI.text(label, r.x, y + body + 3,
                    { role: "caption", color: active && st.connected ? T.ok : T.textDim, w: r.w - 50 });
            if (SUP && UI.toggle(r.x + r.w - 46, r.y + (r.h - 24) / 2, !!active) !== !!active)
                setServer(!active);
        }
    });
}

function acessoCard(c) {
    A.style.card(L.x, accessY, L.w, accessH, { full: c.full, pad: 7,
        draw: function (r) {
            var url = st.ip ? "http://" + st.ip : "Aguardando IP";
            var role = UI.measure(url, "title") <= r.w ? "title" : "caption";
            var y = r.y + (r.h - UI.lineHeight(role) - cap - 36) / 2;
            y += UI.text(url, r.x, y, { role: role, color: T.accent, w: r.w }) + 4;
            UI.text("Login", r.x, y, { role: "caption", color: T.textDim });
            UI.text(String(auth.user || ""), r.x + r.w, y,
                    { role: "caption", align: "right", w: r.w - 42 });
            y += cap + 4;
            if (UI.button(reveal ? String(auth.pass || "Sem senha") : "Mostrar senha",
                          r.x, y, r.w, 28, { style: "ghost", role: "caption" })) {
                reveal = !reveal;
                UI.invalidate();
            }
        }
    });
}

function avisoCard(c, titulo, msg, cor) {
    A.style.card(L.x, accessY, L.w, accessH, { full: c.full, pad: 7,
        draw: function (r) {
            var role = UI.measure(titulo, "title") <= r.w ? "title" : "body";
            var h = UI.lineHeight(role) + 5 + UI.measureWrap(msg, r.w, "caption");
            var y = r.y + Math.max(0, (r.h - h) / 2);
            var cx = r.x + r.w / 2;
            y += UI.text(titulo, cx, y, { role: role, align: "center", color: cor, w: r.w }) + 5;
            UI.text(msg, cx, y, { role: "caption", align: "center", color: T.textDim, w: r.w, lines: 3 });
        }
    });
}

function disk(r, y, label, free, total, empty) {
    UI.text(label, r.x, y, { role: "caption", color: T.text });
    UI.text(total ? kb(free) + " livres" : empty, r.x + r.w, y,
            { role: "caption", align: "right", color: T.textDim, w: r.w - 62 });
    UI.progress(r.x, y + cap + 3, r.w, 5, total ? Math.round((total - free) * 100 / total) : 0);
}

function storageCard(c) {
    A.style.card(L.x, diskY, L.w, diskH, { full: c.full, pad: 7,
        draw: function (r) {
            UI.text("Armazenamento", r.x, r.y, { role: "caption", color: T.accent });
            disk(r, r.y + cap + 5, "Interno", loc, locTot, "sem dados");
            disk(r, r.y + r.h - cap - 8, "Cartão SD", sd, temSd ? sdTot : 0, "sem cartão");
        }
    });
}

// ---- leitura inicial --------------------------------------------------------
lerStatus();
lerEspaco();

A.run({
    main: function (c) {
        // estado e espaco relidos no ticker (nunca por frame)
        if (A.every(1000, "ws")) {
            var antes = st.connected + "|" + st.webServer + "|" + st.ip;
            lerStatus();
            if (antes !== st.connected + "|" + st.webServer + "|" + st.ip) UI.invalidate();
        }
        if (A.every(2000, "ds")) lerEspaco();

        if (A.header("Servidor web")) return A.BACK;
        statusCard(c);


        if (!SUP) {
            avisoCard(c, "Recurso indisponível",
                      "Transfira arquivos pelo cartão SD ou celerctl.", T.warn);
        } else if (!st.connected) {
            avisoCard(c, "Wi-Fi desconectado",
                      "Conecte o aparelho ao Wi-Fi para acessar os arquivos.", T.warn);
        } else if (!st.webServer) {
            avisoCard(c, "Servidor desligado",
                      "Ligue o servidor para acessar os arquivos no navegador.", T.warn);
        } else {
            acessoCard(c);
        }
        storageCard(c);
    }
}, "main", { fps: 10 });
