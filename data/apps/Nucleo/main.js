// Nucleo — painel dos servicos de fundo do OS (API 42): check de atualizacao
// (24 h com Wi-Fi) e relogio (SNTP + epoch). A tela so mostra o que o
// service.js faz FORA do vidro; o estado vivo vem de Storage + System.
// O service.js e o policy.js seguem sem o kit: gates proprios no policy.js e
// estado compartilhado por Storage (o svchost nao carrega deps).
// ES5 puro (Duktape).
(function () {
var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.layout");
A.init({ navigation: true });
var T = A.style.preset("soft");
var area = A.layout.bounds({ top: 40 });
var cap = UI.lineHeight("caption");
var gap = 5, buttonY = area.y + area.h - 36;
var clockH = Math.max(84, UI.lineHeight("display") + 2 * cap + 26);
var statusY = area.y + clockH + gap;
var statusH = buttonY - gap - statusY;
var la = null;
var WD = ["dom", "seg", "ter", "qua", "qui", "sex", "sáb"];

function row(r, index, label, value, color) {
    var h = r.h / 4, y = r.y + index * h;
    var w = r.w - UI.measure(label, "caption") - 18;
    var role = UI.measure(value, "body") <= w ? "body" : "caption";
    System.fillCircle(r.x + 3, y + h / 2, 3, color);
    UI.text(label, r.x + 12, y + (h - cap) / 2, { role: "caption", color: T.textDim });
    UI.text(value, r.x + r.w, y + (h - UI.lineHeight(role)) / 2,
            { role: role, align: "right", w: w, color: color, id: "value" + index });
}

function check() {                 // texto do ultimo check (Storage do servico)
    var v = la ? (la.fetchFailed ? "falha" : (la.available ? la.version : "-"))
               : Storage.get("last_check", "");
    if (v === "falha") return "falha no hub";
    if (v === "-") return "sem novidades";
    if (v) return "nova " + v;
    return "nunca";
}
function up(ms) {                  // uptime curto: 0h35m
    var m = Math.floor(ms / 60000);
    return Math.floor(m / 60) + "h" + ("0" + (m % 60)).slice(-2) + "m";
}
function go() {                    // check manual (o servico faz o de 24 h)
    A.busy("Verificando...");
    var r = null;
    try { r = System.otaCheck(); } catch (e) { r = null; }
    la = r || { fetchFailed: true };
    if (!r || r.fetchFailed) UI.toast("Falha no hub");
    else if (r.available) UI.toast("Nova versão " + r.version);
    else UI.toast("Versão atual");
    UI.invalidate();
}
A.run({
    main: function (c) {
        if (A.header("Núcleo", { sub: "serviços" })) return A.BACK;
        var inf = {};
        try { inf = System.getInfo() || {}; } catch (e) { inf = {}; }
        var cn = System.wifiStatus().connected === true;
        var ok = System.timeValid() !== false;
        var seconds = ":" + ("0" + System.getSeconds()).slice(-2);
        var tm = System.getTime().replace(/^(\d+:\d+)/, "$1" + seconds);
        var wd = System.getWeekday ? WD[System.getWeekday()] : "";
        var tz = System.getTimezone ? System.getTimezone() : "";
        var clockRole = UI.measure(tm, "display") <= area.w - 16 ? "display" : "title";
        var clockLine = UI.lineHeight(clockRole);
        A.style.card(area.x, area.y, area.w, clockH, { full: c.full, pad: 8,
            draw: function (r) {
                var cx = r.x + r.w / 2, y = r.y + (r.h - clockLine - 2 * cap - 8) / 2;
                UI.text((wd ? wd + ", " : "") + System.getDate(), cx, y,
                        { align: "center", role: "caption", color: T.textDim, w: r.w });
                UI.text(tm, cx, y + cap + 4,
                        { align: "center", role: clockRole, color: T.accent, w: r.w, id: "clk" });
                UI.text((tz ? tz + " · " : "") + (ok ? "Sincronizado" : "Aguardando SNTP"),
                        cx, y + cap + clockLine + 8,
                        { align: "center", role: "caption", color: ok ? T.ok : T.warn, w: r.w });
            } });
        A.style.card(area.x, statusY, area.w, statusH, { full: c.full, pad: 7,
            draw: function (r) {
                row(r, 0, "Wi-Fi", cn ? "conectado" : "sem rede", cn ? T.ok : T.warn);
                var result = check();
                row(r, 1, "Último check", result, result === "falha no hub" ? T.err : T.text);
                row(r, 2, "Núcleo no ar", up(inf.uptimeMs || 0), T.text);
                row(r, 3, "Hub 24 h", "SNTP 30 s", T.textDim);
            } });
        if (A.style.button("Checar agora", area.x, buttonY, area.w, 36, { disabled: !cn })) go();
    }
}, "main", { fps: 10 });
})();
