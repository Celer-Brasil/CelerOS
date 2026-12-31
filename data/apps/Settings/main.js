// CelerOS Settings — app de sistema (W8): PIN, Wi-Fi, apps, hora, seguranca,
// tela, som, relogio, OTA, sobre e reset. UI 2.0 (CelerKit 2.0): formularios
// bloqueantes no A.form.run com as linhas ricas do A.rows (toggle/choice/
// picker/info/secao), menu e listas no A.list.view, cards/botoes do A.style,
// icones vetoriais do A.icons e as capacidades da placa no A.caps (a CYD sem
// BT/mic/audio/PSRAM abre e explica, nao some). ES5 puro (Duktape), canvas
// virtual 240x320 com margens seguras do painel.

// O escopo local permite ao jsmin encurtar os nomes das telas sem
// atingir globais do runtime. Mantem o pacote com deps abaixo de 64 KB.
(function (System, UI) {
var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.icons");
require("celeros.app.form");
require("celeros.app.list");
require("celeros.app.rows");
require("celeros.app.layout");   // tambem carrega A.caps
A.init({ navigation: true });
A.style.preset("soft");
// Referencias locais para manter o pacote e as deps dentro de 64 KiB.
var form = A.form, style = A.style, header = A.header;
var actionRow = form.action, field = form.info, section = form.secao;
var invalidate = UI.invalidate, toast = UI.toast;
var T = style.T;
var drawText = UI.text, alertBox = UI.alert, confirmBox = UI.confirm;
var floor = Math.floor, max = Math.max, min = Math.min;
var back = A.BACK, button = style.button, runForm = form.run;
var ask = form.askText;
var area = A.layout.bounds({ top: 40 });
var LX = area.x, LW = area.w, TOP = area.y, BOT = area.y + area.h;
// O menu usa o painel inteiro. Formularios de uma coluna mantem o valor
// perto do rotulo, inclusive no painel de 7 polegadas.
var cols = min(2, A.layout.columns(area, 330, 4));
var formArea = A.layout.constrain(area, 736);
A.L.x = formArea.x;
A.L.w = formArea.w;
A.L.top = TOP;
A.L.bottom = BOT;
var half = floor((LW - 6) / 2), actionsY = BOT - 40;
var CAP = A.caps.probe();          // sonda unica: placa nao muda em execucao

var ISD = "/local/config_install_sd.txt";
var TMO = [[0, "Sempre"], [30000, "30 s"], [60000, "1 min"],
              [300000, "5 min"], [600000, "10 min"]];

// ---- helpers ---------------------------------------------------------------

function basename(p) {
    var i = p.lastIndexOf("/");
    return i >= 0 ? p.substring(i + 1) : p;
}
function fmtBytes(b) {
    if (!b || b < 0) b = 0;
    if (b < 1024) return b + " B";
    if (b < 1048576) return Math.round(b / 1024) + " KB";
    return Math.round((b / 1048576) * 10) / 10 + " MB";
}
function fmtUptime(ms) {
    if (!ms || ms < 0) ms = 0;
    var s = floor(ms / 1000);
    var d = floor(s / 86400); s -= d * 86400;
    var h = floor(s / 3600); s -= h * 3600;
    var m = floor(s / 60);
    if (d > 0) return d + "d " + h + "h";
    if (h > 0) return h + "h " + m + "m";
    return m + "m";
}
function info() {
    try { return System.getInfo() || {}; } catch (e) { return {}; }
}
// card do style com o frame corrente (sombra/gradiente so no frame cheio)
function card(c, x, y, w, h, draw) {
    style.card(x, y, w, h, { full: c.full, draw: draw });
}

// Linha "rotulo ........ valor" dentro de um card do style
function infoRow(q, label, value, y, col) {
    drawText(label, q.x, y, { role: "caption", color: T.textDim, bg: q.bg,
                             w: q.w - 110, lines: 1 });
    drawText(String(value), q.x + q.w, y, { role: "caption", align: "right",
            color: col === undefined ? T.text : col, w: 110, bg: q.bg, lines: 1 });
}

// ---- capacidades (A.caps + feature detect) ---------------------------------

function hasAudio() {
    var i = info();
    if (i.hasAudio === false) return false;      // perfil lite (CYD)
    return typeof System.setVolume === "function";
}
function watchSupported() {
    try {
        return typeof System.batteryInfo === "function" && !!info().hasImu;
    } catch (e) { return false; }
}
function autoBriSupported() {
    return typeof System.getAutoBrightness === "function" &&
           System.getAutoBrightness() !== null;
}
function timeoutSupported() {
    return typeof System.setScreenTimeout === "function";
}
function notifSupported() {
    return typeof System.notifications === "function";
}
function notifList() {
    var l = [];
    try { l = System.notifications() || []; } catch (e) {}
    return l;
}

// ---- Entrada / Bluetooth (API 62) -----------------------------------------
// Um device HID BLE por vez (o BleHid e single-link). O TIPO vem do firmware
// (BT.state().kind, classificado do Report Map no connect) — o app nao tem
// tabela paralela. As chaves sao as MESMAS do servico Controle BT:
//   bt_on (1/0), bt_dev (endereco), bt_ptr (ponteiro do stick do pad),
//   mouse_on (1/0), mouse_speed (1..3), kbd_keys (1/0), bt_busy (epoch ms)

var HAS_FONES = typeof System.btAudio === "function";
var HAS_HID = typeof BT !== "undefined" && typeof Input !== "undefined";

function btPref(k, def) {
    var v = null;
    try { v = System.setting(k); } catch (e) { v = null; }
    return (v === null || v === "") ? def : v;
}
function btOn(k, def) { return btPref(k, def ? "1" : "0") !== "0"; }
function btSet(k, v) {
    try { System.setting(k, v ? "1" : "0"); } catch (e) {}
}
function btSetStr(k, v) {
    try { System.setting(k, v); } catch (e) {}
}
function kindName(k) {
    if (k === "kbd") return "teclado";
    if (k === "mouse") return "mouse";
    if (k === "combo") return "teclado + mouse";
    if (k === "pad") return "gamepad";
    return "HID";
}
// firmware 57..61 nao publica kind no scan: cai no appearance do ADV
function kindApp(a) {
    if (a === 0x03C1) return "kbd";
    if (a === 0x03C2) return "mouse";
    if (a === 0x03C3 || a === 0x03C4) return "pad";
    return "";
}
// device conectado agora (BT.state ready) ou null
function conectado() {
    if (!HAS_HID) return null;
    try {
        var s = BT.state();
        return s.phase === "ready" ? s : null;
    } catch (e) { return null; }
}
function btLigado() { return btOn("bt_on", true); }

// O servico fica pausado enquanto o Ajustes usa o radio (BT.scan/connect
// sao bloqueantes e nao podem correr junto com a tentativa de reconexao).
function btBusy() {
    if (!HAS_HID) return;
    btSetStr("bt_busy", String(System.millis()));
}
function btFree() { btSetStr("bt_busy", ""); }

// scan + escolha + connect. kind "" = qualquer HID; "kbd"/"mouse" filtram
// (combo serve para os dois).
function parear(kind) {
    if (!HAS_HID) return;
    if (conectado() && !confirmBox("Trocar dispositivo?", "A busca desconecta o HID atual.")) return;
    btBusy();
    try {
        if (conectado() && !BT.disconnect()) {
            alertBox("Bluetooth", "Não foi possível desconectar.");
            return;
        }
        A.busy("Procurando HID...");
        if (!BT.scan(3000)) {
            alertBox("Bluetooth", "Falha na busca BLE. Tente novamente.");
            return;
        }
        var todos = BT.scanResults() || [];
        var lista = [], i;
        for (i = 0; i < todos.length; i++) {
            var k = todos[i].kind || kindApp(todos[i].appearance);
            if (!kind || !k || k === kind || (k === "combo" && kind !== "pad")) lista.push(todos[i]);
        }
        if (!lista.length) {
            btFree();
            alertBox("Bluetooth", "Nenhum HID encontrado. Deixe o aparelho em modo de pareamento e tente de novo.");
            return;
        }
        var nomes = [];
        for (i = 0; i < lista.length; i++) {
            nomes.push((lista[i].name || lista[i].addr) + " · " +
                       kindName(lista[i].kind || kindApp(lista[i].appearance)));
        }
        var sel = form.pick("Escolha o dispositivo", nomes);
        if (sel < 0) { btFree(); return; }
        A.busy("Conectando...");
        var r = BT.connect(lista[sel].addr);
        if (r && r.ok) {
            btSet("bt_on", true);
            btSetStr("bt_dev", lista[sel].addr);
            recarregaPares();
            toast("Conectado: " + kindName(BT.state().kind));
        } else {
            alertBox("Bluetooth", (r && r.err) ? r.err : "Não foi possível conectar.");
        }
    } finally {
        btFree();
    }
}

// teste de mouse modal: mira no ponteiro + botao (o clique sintetico entra
// no pipeline de toque como dedo, entao este botao e o teste ponta a ponta)
function testeMouse() {
    var cliques = 0;
    for (;;) {
        UI.begin(T.bg);
        if (UI.header("Testar mouse", { back: true })) { UI.end(0); return; }
        var q = { x: 120, y: 160, buttons: 0 };
        try { q = Input.pointer(); } catch (e) {}
        // card 146: a legenda x/y em +108 (fixa sob a dica de 2 linhas) termina
        // em +123 e estourava o piso interno (+112) pintando em cima da borda
        style.card(LX, TOP, LW, 146, {
            draw: function (c) {
                drawText("Mova o mouse e clique no botão abaixo.", c.x, c.y,
                        { role: "caption", color: T.textDim, bg: c.bg, w: c.w,
                          lines: 2, id: "mtip" });
                System.drawCircle(c.x + c.w / 2, c.y + 62, 12, T.accent);
                System.drawCircle(q.x, q.y, 5, T.ok);
                drawText("x " + q.x + "  y " + q.y + "  botões " + q.buttons,
                        c.x, c.y + 108, { role: "caption", color: T.textDim,
                                          bg: c.bg, w: c.w, id: "mxy" });
            }
        });
        if (button("Clique aqui (" + cliques + ")", LX, TOP + 158, LW, 44))
            cliques++;
        UI.end(20);
    }
}


// ---- estado ----------------------------------------------------------------

var MN = [];          // linhas da tela raiz
var AR = [];      // linhas da tela Aplicativos
var AA = [];       // apps encontrados em /local/apps e /sd/apps
var SA = 0;
var oSt = "idle";  // idle|nowifi|failed|uptodate|avail|installing|done
var oIn = null;
var oEt = "";
var oEr = "";
var oPc = 0;
var oBh = 0;       // altura do changelog (medida no ultimo desenho)
var oI0 = false;
var blLvl = 60, volLvl = 50;
var gt = 0;        // tentativas de PIN na entrada

// pares rotulo/POSIX numa string so (economia de JS na CYD)
var TZS = ("UTC-12 UTC12 UTC-11 UTC11 UTC-10 UTC10 UTC-9 UTC9 " +
           "UTC-8 UTC8 UTC-7 UTC7 UTC-6 UTC6 UTC-5 UTC5 UTC-4 UTC4 " +
           "UTC-3 UTC3 UTC-2 UTC2 UTC-1 UTC1 UTC+0 UTC0 UTC+1 UTC-1 " +
           "UTC+2 UTC-2 UTC+3 UTC-3 UTC+4 UTC-4 UTC+5 UTC-5 " +
           "UTC+5:30 UTC-5:30 UTC+6 UTC-6 UTC+7 UTC-7 UTC+8 UTC-8 " +
           "UTC+9 UTC-9 UTC+10 UTC-10 UTC+11 UTC-11 UTC+12 UTC-12").split(" ");

function tzLabel(tz) {
    for (var i = 1; i < TZS.length; i += 2) if (TZS[i] === tz) return TZS[i - 1];
    return tz || "UTC";
}
function tzIndex() {
    var cur = System.getTimezone();
    for (var i = 1; i < TZS.length; i += 2) if (TZS[i] === cur) return (i - 1) / 2;
    return -1;
}
function tzItems() {
    var a = [];
    for (var i = 0; i < TZS.length; i += 2) a.push(TZS[i]);
    return a;
}

// ---- PIN (nativo desde a 1.3: salt SHA-256 no firmware) --------------------

function validPin(p) {
    return /^[0-9]{4,6}$/.test(String(p));
}
function flowNewPin() {
    var p1 = ask("Novo PIN (4-6 dígitos)", { hint: "num", mask: true });
    // CANCELAR (X) devolve null com nullOnCancel: sem este corte o cancelar
    // caia no alerta "PIN inválido" (validPin(null) e falso) e o cancelar do
    // Confirmar em "Os PINs não conferem". O "" (OK com o campo vazio)
    // continua sendo PIN invalido de verdade.
    if (p1 === null || p1 === undefined) return false;
    if (!validPin(p1)) {
        alertBox("Segurança", "PIN inválido: use 4 a 6 dígitos");
        return false;
    }
    var p2 = ask("Confirmar PIN", { hint: "num", mask: true });
    if (p2 === null || p2 === undefined) return false;
    if (p1 !== p2) {
        alertBox("Segurança", "Os PINs não conferem");
        return false;
    }
    if (!System.setPin(p1)) {
        alertBox("Segurança", "Falha ao salvar o PIN");
        return false;
    }
    toast("PIN salvo");
    return true;
}
function askPin(title) {
    var cur = ask(title, { hint: "num", mask: true });
    // CANCELAR (null/undefined, mesmo corte do flowNewPin) sai calado: sem
    // o undefined o X do teclado virava o alerta "PIN incorreto"
    if (cur === null || cur === undefined || cur === "") return false;
    if (!System.verifyPin(cur)) {
        alertBox("Segurança", "PIN incorreto");
        return false;
    }
    return true;
}

// Paineis do sistema continuam instalados e atualizaveis. So listar
// atalhos das pastas de fabrica presentes nesta placa.
function panelInstalled(folder) {
    var file = "/apps/" + folder + "/app.json";
    return FS.exists("/local" + file) || FS.exists("/sd" + file);
}
var hasCorePanel = panelInstalled("Nucleo");
var hasAgentPanel = panelInstalled("Celer Agent");
var hasWebPanel = panelInstalled("Web Server") && typeof System.webSetActive === "function";
var hasControlPanel = panelInstalled("Controle BT");
var hasKeyring = typeof System.keyringList === "function" && typeof Net !== "undefined" &&
                 typeof Net.hasToken === "function";

function panel(label, pkg, sub) {
    return actionRow(label, function () { System.launchApp(pkg); }, { sub: sub });
}

// ---- menu principal --------------------------------------------------------

function buildMenu() {
    var w = System.wifiStatus();
    var ligado = false;
    try { ligado = typeof System.isWiFiActive === "function" && System.isWiFiActive(); } catch (e) {}
    var a = [];
    a.push({ label: "Wi-Fi", icon: "wifi", a: "wifi",
             right: w.connected ? "Conectado" : (ligado ? "Ligado" : "Desligado"),
             rightColor: w.connected ? T.ok : T.textDim });
    var cv = conectado();
    var fone = HAS_FONES && System.btAudio("state").phase === "ready";
    a.push({ label: "Bluetooth", icon: "bluetooth", a: "bluetooth",
             tags: "fone parear", right: fone ? "Fones" : cv ? kindName(cv.kind) : HAS_FONES ? "Áudio" :
                    HAS_HID ? "HID" : "Indisponível",
             rightColor: fone || cv ? T.ok : T.textDim });
    a.push({ label: "Aplicativos", icon: "apps", a: "apps" });
    a.push({ label: "Segurança", icon: "shield", right: hasKeyring ?
             (System.pinState() > 0 ? "PIN e chaveiro" : "Chaveiro") : (System.pinState() > 0 ? "PIN" : ""),
             rightColor: T.ok, tags: "chaveiro pin senha", a: "security" });
    a.push({ label: "Hora e fuso", icon: "clock", right: System.getTime(), a: "time" });
    a.push({ label: "Tela", icon: "monitor", a: "display", tags: "brilho barra navegacao botoes voltar home recentes",
             right: System.backlightSupported()
                 ? min(100, max(5, System.getBrightness())) + "%" +
                   (autoBriSupported() && System.getAutoBrightness() ? " auto" : "")
                 : "" });
    a.push({ label: "Dispositivos", icon: "gear", a: "devices", tags: "usb entrada teclado mouse hid controle gamepad",
             right: cv ? kindName(cv.kind) : "USB e HID",
             rightColor: cv ? T.accent : T.textDim });
    if (typeof System.getVolume === "function")
        a.push({ label: "Som", icon: "speaker", right: System.getVolume() + "%", a: "som" });
    if (typeof Sensors !== "undefined" && Sensors && Sensors.accel)
        a.push({ label: "Sensores", icon: "heart", a: "sensors" });
    if (watchSupported()) a.push({ label: "Relógio", icon: "clock", a: "watch" });
    a.push({ label: "Atualização", icon: "search", a: "update" });
    a.push({ label: "Sistema", icon: "info", right: hasCorePanel || hasAgentPanel || hasWebPanel ? "Serviços e versão" : "v" + System.getOSVersion(), tags: "servicos memoria ram versao", a: "about" });
    if (notifSupported())
        a.push({ label: "Notificações", icon: "alert", right: String(notifList().length), a: "notif" });
    a.push({ label: "Desenvolvedor", icon: "info", a: "debug", tags: "depuracao debug celerctl" });
    if (cols === 2) for (var j = 0; j < a.length; ++j) {
        a[j].sub = a[j].right;
        delete a[j].right;
    }
    return a;
}

// Busca por funcao ou nome de tela. O PIN ja foi validado em A.run.
function normalized(t) {
    return t.toLowerCase().replace(/[áàâã]/g,"a").replace(/[éê]/g,"e")
        .replace(/í/g,"i").replace(/[óôõ]/g,"o").replace(/ú/g,"u").replace(/ç/g,"c").replace(/[- ]/g,"");
}
function scrMenu(c) {
    if (c.entered || A.every(1000, "menu")) MN = buildMenu();
    if (header("Ajustes")) return back;
    if (UI.button("Buscar", LX + LW - 68, 3, 68, 33, { style: "ghost" })) {
        var q = normalized(ask("Buscar ajustes") || "");
        if (!q) return;
        var found = [], names = [];
        for (var n = 0; n < MN.length; n++) {
            var item = MN[n];
            if (normalized(item.label + " " + (item.tags || "")).indexOf(q) >= 0) {
                names.push(item.label);
                found.push(item.a);
            }
        }
        if (!found.length) toast("Nenhum ajuste encontrado");
        else return found[found.length === 1 ? 0 : form.pick("Resultados", names)];
    }
    var i = A.list.view("menu", LX, TOP, LW, BOT - TOP, MN,
                        { columns: cols, row: cols === 2 ? 45 : 36, pad: cols === 2 ? 2 : 6 });
    if (i >= 0) return MN[i].a;
}

// Estado sob demanda. Sem consumir a fila de teclas ou eventos de hotplug.
var deviceRows, debugRows, bridge;
var hasUsbPanel = panelInstalled("USB HID") || panelInstalled("celeros.usbhid");
function scrDevices(c) {
    if (header("Dispositivos")) return back;
    if (c.entered || A.every(1000, "devices")) {
        var i = info(), s = HAS_HID ? BT.state() : {}, f = HAS_FONES && System.btAudio("state");
        deviceRows = [
            { label: "Entrada", icon: "gear", sub: "Teclado, mouse e controle", a: "input" },
            { label: "Bluetooth HID", icon: "bluetooth", a: "bluetooth",
              sub: s.phase === "ready" ? (s.name || kindName(s.kind)) + (s.battery >= 0 ? " · " + s.battery + "%" : "") :
                   btStatus(s, false, btLigado()) }
        ];
        if (f) deviceRows.push({ label: "Fones de ouvido", icon: "speaker", sub: btStatus(f, true, true), a: "fones" });
        deviceRows.push({ label: "USB Host", icon: "monitor", disabled: !i.hasUsbHost || !hasUsbPanel,
            sub: !i.hasUsbHost ? "Indisponível neste firmware" : i.usbDeviceCount === undefined ?
                 "Disponível" : "Conectados: " + i.usbDeviceCount, a: "usb" });
        deviceRows.push({ label: "Depuração", icon: "info", sub: "Conexão com o computador", a: "debug" });
    }
    var j = A.list.view("devices", A.L.x, TOP, A.L.w, BOT - TOP, deviceRows, { row: 50 });
    if (j >= 0 && !deviceRows[j].disabled) {
        var dest = deviceRows[j].a;
        if (dest === "usb") System.launchApp("celeros.usbhid");
        else return dest;
    }
}

function scrDebug(c) {
    if (header("Desenvolvedor")) return back;
    if (c.entered || !debugRows || A.every(1000, "debug")) {
        bridge = info();
        var b = bridge;
        debugRows = [
            { label: "Depuração pela rede", sub: b.debugPort === undefined ? "Requer API 69" :
                !b.debugPort ? "Indisponível" : !b.debugEnabled ? "Toque para ativar" :
                b.debugListening ? (System.getIPAddress() || "--") + ":" + b.debugPort : "Aguardando rede",
                disabled: !b.debugPort, right: b.debugPort ? (b.debugEnabled ? "Ligada" : "Desligada") : "" },
            { label: "Sessão celerctl", right: System.shellActive && System.shellActive() ? "Ativa" : "Inativa" },
            { label: "Depurador JS", right: b.hasJsDebugger === undefined ? "--" : b.hasJsDebugger ? "Sim" : "Não" },
            { label: "API", right: String(CAP.api) },
            { label: "RAM livre", right: fmtBytes(b.freeRAM) }
        ];
    }
    if (A.list.view("debug", A.L.x, TOP, A.L.w, BOT - TOP, debugRows, { row: 48 }) === 0 &&
        bridge.debugPort && confirmBox(bridge.debugEnabled ? "Desativar depuração?" : "Ativar depuração?",
            bridge.debugEnabled ? "Encerra a conexão de rede do celerctl. Para reativar, use esta tela." :
            "Permite conectar o celerctl pela rede com o código de pareamento.")) {
        if (!System.setting("bridge_wifi", bridge.debugEnabled ? "0" : "1")) toast("Falha ao salvar");
        debugRows = null;
        invalidate();
    }
}

// ---- Wi-Fi -----------------------------------------------------------------

function scrWifi(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Wi-Fi", function () {
        var w = System.wifiStatus();
        return [
            field("Estado", w.connected ? "Conectado" : "Desconectado",
                        w.connected ? T.ok : T.warn),
            field("IP", (w.connected && w.ip) ? w.ip : "--", T.accent),
            field("Redes salvas", w.savedNetworks ? "sim" : "nenhuma"),
            actionRow("Configurar Wi-Fi", function () {
                System.openWifiSetup();     // abre o app Wi-Fi e sai do Ajustes
            }, { sub: "escaneia e conecta redes" })
        ];
    });
    return back;
}

// ---- Aplicativos -----------------------------------------------------------

function installSd() {
    return FS.exists(ISD);
}
function spaceStr(drive) {
    var tot = FS.getTotalSpace(drive);
    if (!tot || tot <= 0) return "ausente";
    return fmtBytes(FS.getFreeSpace(drive)) + " livres de " + fmtBytes(tot);
}
function dirBytes(p, lvl) {
    var tot = 0, l = null, i;
    try { l = FS.listDir(p); } catch (e) { return 0; }
    if (!l) return 0;
    for (i = 0; i < l.length; i++) {
        var f = l[i];
        try {
            if (FS.isDirectory(f)) {
                if (lvl < 3) tot += dirBytes(f, lvl + 1);
            } else {
                tot += FS.getFileSize(f) || 0;
            }
        } catch (e2) {}
    }
    return tot;
}
// catalogo varrido em FATIAS: com dezenas de apps no cartao a varredura
// inteira passava do slice do executor (1 s) e o app MORRIA ao abrir a lista
// (RangeError "execution timeout" — o sintoma era o toque em Aplicativos
// "nao fazer nada" e voltar pro menu/launcher). A maquina de estados drena
// alguns apps por quadro; o frame entre as fatias e a cedida que renova a
// janela. dirBytes por app e o custo real: fica na fatia dele.
var SCAN = null;
function scanStart() {
    SCAN = { dirs: ["/local/apps", "/sd/apps"], di: 0, list: null, i: 0,
             sd: false, out: [], done: false };
}
// devolve o catalogo pronto (e para o scan) ou null (continua no proximo frame)
function scanStep(budget) {
    var n = 0;
    while (n < budget && !SCAN.done) {
        if (SCAN.list === null) {
            if (SCAN.di >= SCAN.dirs.length) { SCAN.done = true; break; }
            SCAN.sd = SCAN.di === 1;
            SCAN.list = FS.listDir(SCAN.dirs[SCAN.di]) || [];
            SCAN.i = 0;
            SCAN.di++;
            continue;                 // abrir o diretorio nao gasta a cota
        }
        if (SCAN.i >= SCAN.list.length) { SCAN.list = null; continue; }
        var p = SCAN.list[SCAN.i++];
        if (!FS.isDirectory(p)) continue;
        var jp = p + "/app.json";
        if (!FS.exists(jp)) continue;
        n++;
        var meta = {};
        try { meta = JSON.parse(FS.readTextFile(jp)) || {}; } catch (e) { meta = {}; }
        SCAN.out.push({
            dir: p, sd: SCAN.sd,
            name: meta.name || basename(p),
            pkg: meta.packageName || "",
            ver: meta.version || "",
            sys: meta.system === true,
            api: meta.api || 0,
            desc: meta.description || "",
            size: dirBytes(p, 0)
        });
    }
    if (!SCAN.done) return null;
    A.list.sort(SCAN.out, function (a) { return a.name.toLowerCase(); });
    return SCAN.out;
}
// varredura completa de uma vez (pos-desinstalar, ja dentro do busy): cede
// entre as fatias — sem isso o slice de 1 s matava o app aqui tambem
function scanAppsNow() {
    scanStart();
    var out = null;
    while (!(out = scanStep(3))) System.delay(1);
    return out;
}
function buildAppsRows() {
    var a = [];
    a.push({ label: "Instalar em", icon: "gear", a: "dest",
             sub: "apps novos",
             right: installSd() ? "Cartão SD" : "Interno" });
    for (var i = 0; i < AA.length; i++) {
        var ap = AA[i];
        a.push({ label: ap.name, icon: "menu", a: "app:" + i,
                 sub: (ap.sd ? "SD" : "interno") + " · " + fmtBytes(ap.size),
                 right: ap.ver ? "v" + ap.ver : "",
                 rightColor: ap.sys ? T.accent : T.textDim });
    }
    if (AA.length === 0)
        a.push({ label: "Nenhum app instalado", icon: "info", enabled: false,
                 sub: "instale pela Loja ou SD" });
    return a;
}
function scrApps(c) {
    if (c.entered) scanStart();
    if (!SCAN.done) {                     // fatias: 3 apps por quadro
        if (header("Aplicativos")) return back;
        var lote = scanStep(3);
        // aviso na area da lista (o card de espaco continua no topo)
        drawText("Lendo aplicativos... " + SCAN.out.length,
                LX, TOP + 68, { role: "caption", color: T.textDim, w: LW, lines: 1 });
        if (!lote) return;                // proximo quadro continua
        AA = lote;
        AR = buildAppsRows();
        invalidate();                  // layout novo: apaga o aviso do scan
    }
    if (header("Aplicativos")) return back;
    style.card(LX, TOP, LW, 52, {
        full: c.full,
        draw: function (q) {
            drawText("Interno: " + spaceStr("/local"), q.x, q.y,
                    { role: "caption", color: T.textDim, bg: q.bg, w: q.w, id: "spint" });
            drawText("SD: " + spaceStr("/sd"), q.x, q.y + 16,
                    { role: "caption", color: T.textDim, bg: q.bg, w: q.w, id: "spsd" });
        }
    });
    var y = TOP + 60;
    var i = A.list.view("apps", LX, y, LW, BOT - y, AR, { row: 36 });
    if (i < 0) return;
    var r = AR[i];
    if (!r || !r.a) return;
    if (r.a === "dest") {
        if (installSd()) FS.deleteFile(ISD);
        else FS.writeTextFile(ISD, "1");
        AR = buildAppsRows();
    } else if (r.a.indexOf("app:") === 0) {
        SA = parseInt(r.a.substring(4), 10);
        return "appdetail";
    }
}
function scrAppDetail(c) {
    var ap = AA[SA];
    if (!ap) return back;
    if (header(ap.name)) return back;
    style.card(LX, TOP, LW, 126, {
        full: c.full,
        draw: function (q) {
            infoRow(q, "Versão", ap.ver ? "v" + ap.ver : "--", q.y);
            infoRow(q, "API", ap.api ? ap.api : "--", q.y + 18);
            infoRow(q, "Tipo", ap.sys ? "app do sistema" : "comum", q.y + 36);
            infoRow(q, "Origem", ap.sd ? "cartão SD" : "interno", q.y + 54);
            infoRow(q, "Tamanho", fmtBytes(ap.size), q.y + 72);
            infoRow(q, "Pacote", ap.pkg || "--", q.y + 90, T.textDim);
        }
    });
    drawText("Descrição", LX + 4, TOP + 136, { role: "caption", color: T.accent, id: "adesc" });
    drawText(ap.desc || "Sem descrição.", LX + 4, TOP + 154,
            { role: "caption", color: T.textDim, w: LW - 8, lines: max(1, floor((actionsY - TOP - 160) / UI.lineHeight("caption"))), id: "adesct" });
    if (button("Abrir", LX, actionsY, half, 40,
                       { variant: "primary", disabled: !ap.pkg })) {
        if (ap.pkg) System.launchApp(ap.pkg);
    }
    if (button("Desinstalar", LX + LW - half, actionsY, half, 40, { variant: "danger" }) &&
        askUninstall(ap)) return back;
}
function askUninstall(ap) {
    if (ap.sys && !confirmBox("App do sistema", "Este app faz parte do sistema. Remover mesmo assim?",
                              { yes: "Continuar" })) return false;
    if (!confirmBox("Desinstalar?", "Remover " + ap.name + "?", { yes: "Remover", danger: true })) return false;
    A.busy("Removendo " + ap.name + "...");
    if (FS.isDirectory(ap.dir)) FS.removeDirectory(ap.dir);
    else FS.deleteFile(ap.dir);
    System.rescanApps();
    toast(ap.name + " removido");
    AA = scanAppsNow();
    AR = buildAppsRows();
    return true;
}

// ---- Hora e fuso (form bloqueante) ---------------------------------------

function nowHM() {
    var s = System.getTime();
    var m = s.match(/(\d{1,2}):(\d{2})/);
    var h = m ? parseInt(m[1], 10) : 12;
    var mi = m ? parseInt(m[2], 10) : 0;
    if (s.indexOf("PM") >= 0 && h < 12) h += 12;
    if (s.indexOf("AM") >= 0 && h === 12) h = 0;
    return [h, mi];
}
function manualFlow() {
    var hm = nowHM();
    var vals = [System.getYear(), System.getMonth(), System.getDay(), hm[0], hm[1]];
    var labels = ["Ano", "Mês", "Dia", "Hora", "Minuto"];
    var lo = [2000, 1, 1, 0, 0];
    var hi = [2100, 12, 31, 23, 59];
    for (var i = 0; i < 5; i++) {
        A.progress(Math.round(((i + 0.5) / 5) * 100),
                   "Ajuste manual: " + labels[i] + " (" + (i + 1) + "/5)");
        var n = form.askNum(labels[i], { min: lo[i], max: hi[i], int: true,
                                           hint: "num", initial: vals[i] });
        if (n === null) return;
        vals[i] = n;
    }
    System.setManualTime(vals[0], vals[1], vals[2], vals[3], vals[4]);
    toast("Hora ajustada");
}
function scrTime(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Hora e fuso", function () {
        var ntp = !!System.getNtpEnabled();
        var a = [];
        a.push(field("Hora", System.getTime()));
        a.push(field("Data", System.getDate()));
        // acao (nao toggle): o rotulo inteiro cabe na linha e o estado vai
        // no sub; o toggle de 44px deixava "Hora pela intern.." na CYD
        a.push(actionRow("Hora pela internet", function () {
            System.setNtpEnabled(!System.getNtpEnabled());
        }, { sub: System.getNtpEnabled() ? "ligada" : "desligada" }));
        a.push(form.toggle("Formato 24 horas", function () {
            return !!System.get24hFormat();
        }, function (v) {
            System.set24hFormat(v);
        }));
        var fz = form.picker("Fuso", function () {
            return tzIndex();
        }, function (n) {
            System.setTimezone(TZS[n * 2 + 1]);
            toast("Fuso: " + TZS[n * 2]);
        }, tzItems());
        fz.sub = tzLabel(System.getTimezone());   // mostra mesmo fora da tabela
        a.push(fz);
        if (ntp) a.push(field("Manual", "desligue o NTP"));
        else a.push(actionRow("Ajuste manual", function () {
            manualFlow();
        }));
        return a;
    });
    return back;      // o form e modal: voltar dele volta ao menu
}

// ---- Seguranca (form bloqueante) -----------------------------------------

function webAuth() {
    try {
        if (typeof System.webAuthInfo === "function") return System.webAuthInfo();
    } catch (e) {}
    return null;
}
function scrKeyring() {
    function edit(name, url) {
        if (!confirmBox("Usar em vários apps?", "Apps com acesso à rede poderão usar " +
                        name + " em " + (url || "IA") + ". Pode haver cobranças.",
                        { yes: "Continuar" })) return;
        var saved = System.keyringEdit(name, url);
        if (saved === false) A.error("Chaveiro", "Confira a URL e o token (até 255 caracteres).");
        if (saved) toast("Token salvo");
    }
    function item(entry) {
        return actionRow(entry.name, function () {
            var choice = form.pick(entry.name, ["Trocar token", "Remover token"], 0);
            if (choice === 0) edit(entry.name, entry.url);
            if (choice === 1 && confirmBox("Remover token?", "Todos os apps perderão acesso a " +
                    entry.name + ".", { yes: "Remover", danger: true })) {
                toast(System.keyringRemove(entry.name) ? "Token removido" : "Falha ao remover");
            }
        }, { sub: entry.url || "IA do sistema" });
    }
    invalidate();
    runForm("Chaveiro", function () {
        var entries = System.keyringList();
        var rows = [], router = false, i;
        for (i = 0; i < entries.length; i++) {
            if (entries[i].name === "openrouter") router = true;
        }
        if (!router) rows.push(actionRow("Configurar OpenRouter", function () {
            edit("openrouter", "");
        }, { sub: "Chat, quiz e voz" }));
        rows.push(actionRow("Adicionar token", function () {
            var name = ask("Nome curto do serviço");
            if (!name) return;
            name = name.toLowerCase();
            if (!/^[a-z0-9-][a-z0-9_-]{0,14}$/.test(name)) {
                A.error("Nome inválido", "Use até 15 letras sem acento, números, - ou _."); return;
            }
            if (Net.hasToken(name)) { toast("Nome já cadastrado"); return; }
            var url = "";
            if (name !== "openrouter" && name !== "deepseek") {
                url = System.prompt("URL HTTPS exata", "https://", { maxLen: 192, nullOnCancel: true });
                if (!url) return;
            }
            edit(name, url);
        }, { sub: "Bearer por URL HTTPS" }));
        if (entries.length) rows.push(section("Tokens salvos"));
        for (i = 0; i < entries.length; i++) rows.push(item(entries[i]));
        return rows;
    });
}
function scrSecurity(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Segurança", function () {
        var st = System.pinState();   // 0 sem, 1 ativo, 2 corrompido
        var a = [];
        if (hasKeyring) {
            a.push(actionRow("Chaveiro", scrKeyring, { sub: "Tokens de serviços e IA" }));
        }
        a.push(section("PIN do Ajustes"));
        a.push(field("Estado", st === 1 ? "ativo" :
                           (st === 2 ? "corrompido" : "desativado"),
                           st === 1 ? T.ok : (st === 2 ? T.warn : T.textDim)));
        if (st === 1) {
            a.push(actionRow("Trocar PIN", function () {
                if (askPin("PIN atual")) flowNewPin();
            }));
            a.push(actionRow("Remover PIN", function () {
                if (askPin("PIN atual")) {
                    System.pinClear();
                    toast("PIN removido");
                }
            }));
        } else {
            a.push(actionRow("Definir PIN", function () {
                flowNewPin();
            }));
        }
        var auth = webAuth();
        a.push(section("Servidor web"));
        if (auth) {
            a.push(actionRow("Mostrar senha web", function () {
                alertBox("Senha web", auth.pass);
            }));
            a.push(actionRow("Trocar senha web", function () {
                var np = ask("Nova senha web (6+ chars)", { mask: true });
                if (np === null || np === "") return;
                if (!System.webAuthSetPass(np)) {
                    A.error("Senha web", "Use de 6 a 31 caracteres");
                    return;
                }
                toast("Senha web alterada");
            }));
        } else {
            a.push(field("Senha", "indisponível"));
        }
        return a;
    });
    return back;
}

// ---- Tela (brilho, auto, tempo de tela, AOD) -------------------------------

function tmoIndex() {
    var v = System.screenTimeout();
    for (var i = 0; i < TMO.length; i++) if (TMO[i][0] === v) return i;
    return 0;
}
function aodGet() {
    return (System.setting("aod") || "1") !== "0";
}
function scrDisplay(c) {
    if (c.entered && System.backlightSupported())
        blLvl = min(100, max(5, System.getBrightness()));
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Tela", function () {
        var a = [];
        if (System.backlightSupported()) {
            a.push(form.stepper("Brilho", function () { return blLvl; },
                function (n) { blLvl = n; System.setBrightness(n); },
                { min: 5, max: 100, step: 5, fmt: function (v) { return v + "%"; } }));
            if (autoBriSupported())
                a.push(form.toggle("Brilho automático", function () {
                    return !!System.getAutoBrightness();
                }, function (v) { System.setAutoBrightness(v); }));
        } else {
            a.push(field("Brilho", "fixo nesta placa"));
        }
        // acao cicla o tempo: "Tela apaga após" nao cabe no rotulo de um
        // choice (68px) e o texto do CI precisa sair inteiro
        if (timeoutSupported())
            a.push(actionRow("Tela apaga após", function () {
                var n = (tmoIndex() + 1) % TMO.length;
                System.setScreenTimeout(TMO[n][0]);
            }, { sub: TMO[tmoIndex()][1] }));
        if (A.navigation) {
            var modes = ["", "fixed", "auto"], labels = ["Por aplicativo", "Fixa", "Automática"];
            var selected = max(0, modes.indexOf(System.setting("nav_bar")));
            var title = "Barra de navegação";
            a.push(actionRow(title, function () {
                var k = form.pick(title, labels, selected);
                if (k >= 0) toast(System.setting("nav_bar", modes[k]) ?
                    "Vale ao abrir o app" : "Falha ao salvar");
            }, { sub: selected === 2 ? "Automática · deslize do rodapé" : labels[selected] }));
        }
        if (watchSupported())
            a.push(form.toggle("AOD", aodGet, function (v) {
                System.setting("aod", v ? "1" : "0");
            }));
        else
            a.push(field("AOD", "só no relógio"));
        return a;
    });
    return back;
}

// ---- Som -------------------------------------------------------------------

function testTone() {
    if (typeof System.playTone === "function")
        System.playTone([[784, 90], [988, 90], [1319, 140]]);
    else if (typeof System.beep === "function") System.beep(880, 120);
}
function scrSom(c) {
    if (typeof System.getVolume === "function") volLvl = System.getVolume();
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Som", function () {
        if (!hasAudio()) {
            var na = [field("Áudio", "indisponível")];
            if (CAP.speaker) {
                na.push(field("Falante", "sim"));
                na.push(actionRow("Testar bipe", testTone));
            } else {
                na.push(field("Falante", "não tem"));
            }
            return na;
        }
        return [
            form.stepper("Volume", function () { return volLvl; },
                function (n) { volLvl = n; System.setVolume(n); },
                { min: 0, max: 100, step: 10, fmt: function (v) { return v + "%"; } }),
            actionRow("Testar som", testTone)
        ];
    });
    return back;
}

// ---- Sensores (watch) ------------------------------------------------------

function scrSensors(c) {
    if (header("Sensores")) return back;
    var a = Sensors.accel();
    card(c, LX, TOP, LW, 96, function (q) {
        drawText("Acelerômetro (g)", q.x, q.y,
                { role: "caption", color: T.textDim, bg: q.bg, id: "acc1" });
        if (!a) {
            drawText("indisponível", q.x, q.y + 26,
                    { color: T.warn, bg: q.bg, id: "accno" });
            return;
        }
        var vals = [a.x, a.y, a.z], names = ["x", "y", "z"];
        for (var i = 0; i < 3; i++) {
            var yy = q.y + 20 + i * 22;
            drawText(names[i] + " " + vals[i].toFixed(2), q.x, yy,
                    { bg: q.bg, id: "accv" + i });
            // barra -2g..+2g (progress nativo: sem area pintada a mao)
            UI.progress(148, yy + 4, 64, 8,
                        Math.round((max(-2, min(2, vals[i])) + 2) * 25));
        }
    });
    card(c, LX, TOP + 104, LW, 76, function (q) {
        infoRow(q, "Passos hoje", String(Sensors.steps ? Sensors.steps() : "-"), q.y + 6);
        infoRow(q, "Temperatura",
                Sensors.temp ? Sensors.temp().toFixed(1) + " °C" : "-", q.y + 30);
    });
    drawText("atualiza ao vivo", 120, TOP + 192,
            { role: "caption", align: "center", color: T.textDim, id: "senslive" });
    if (A.every(1000, "sens")) invalidate();
}

// ---- Relogio (watch): toque cicla a opcao --------------------------------

var WOPT = [
    "raise_wake|1|Levantar p/ acordar|1:Sim,0:Não",
    "raise_sens|1|Sensibilidade|0:Baixa,1:Média,2:Alta",
    "glance_sec|5|Olhadinha|3:3 s,5:5 s,8:8 s",
    "aod|1|Sempre ligada|1:Sim,0:Não",
    "screen_off_min|3|Tela apaga em|1:1 min,2:2 min,3:3 min,5:5 min",
    "deep_sleep_min|15|Sono profundo em|5:5,15:15,30:30,0:Nunca",
    "home_idle_s|30|Voltar ao relógio|15:15 s,30:30 s,60:1 min,0:Nunca",
    "step_goal|8000|Meta de passos|5000:5000,8000:8000,10000:10000,12000:12000",
    "wifi_sleep_min|10|WiFi dorme após|5:5 min,10:10 min,30:30 min,0:Nunca",
    "imu_wake|0|Movimento acorda|0:Não,1:Sim"
];
function scrWatch(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Relógio", function () {
        var a = [];
        for (var i = 0; i < WOPT.length; i++) (function (i) {
            var p = WOPT[i].split("|");
            var o = p[3].split(","), vals = [], labs = [], j, cur = 0;
            for (j = 0; j < o.length; j++) {
                var kv = o[j].split(":");
                vals.push(kv[0]);
                labs.push(kv[1]);
            }
            var v = System.setting(p[0]) || p[1];
            for (j = vals.length - 1; j >= 0; j--) if (vals[j] === v) cur = j;
            // acao cicla (rotulo inteiro cabe; choice reservava 120px e cortava)
            a.push(actionRow(p[2], (function (vals, cur) {
                return function () {
                    System.setting(p[0], vals[(cur + 1) % vals.length]);
                };
            })(vals, cur), { sub: labs[cur] }));
        })(i);
        return a;
    });
    return back;
}

// ---- Notificacoes (form) -------------------------------------------------

function notifWhen(ep) {
    if (!ep) return "";
    var d = new Date(ep * 1000);
    function p2(v) { return (v < 10 ? "0" : "") + v; }
    return p2(d.getDate()) + "/" + p2(d.getMonth() + 1) + " " +
           p2(d.getHours()) + ":" + p2(d.getMinutes());
}
function scrNotif(c) {
    if (header("Notificações")) return back;
    var l = notifList(), a = [], i;
    for (i = l.length - 1; i >= 0; i--)
        a.push({ label: l[i].title, sub: l[i].msg || "",
                 right: notifWhen(l[i].epoch), enabled: false, icon: "alert" });
    if (!l.length)
        a.push({ label: "Nenhuma notificação", sub: "o histórico está vazio",
                 enabled: false, icon: "info" });
    // A.list.view (nao form): a linha crua do form nao e pintada pelo A.rows
    A.list.view("notif", LX, TOP, LW, BOT - TOP - 52, a, { row: 40 });
    if (button("Limpar notificações", LX, BOT - 44, LW, 40,
                       { variant: "danger", disabled: !l.length }) &&
        confirmBox("Limpar notificações?", "O histórico será apagado.",
                   { yes: "Limpar", danger: true })) {
        System.notificationsClear();
        toast("Histórico apagado");
    }
}

// ---- Atualizacao (OTA) -----------------------------------------------------

function otaText() {
    var s = "";
    if (oIn.changelog) s += "Novidades: " + oIn.changelog;
    if (oIn.guide) s += (s ? "  " : "") + "Como instalar: " + oIn.guide;
    return s;
}
function scrUpdate(c) {
    if (c.entered) {
        oSt = "idle";
        oIn = null;
        oEr = "";
        oEt = "";
        oI0 = false;
        UI.resetScroll("ota");
    }
    if (header("Atualização")) return back;
    drawUpdate(c.full);
}
function drawUpdate(full) {
    var ver = "CelerOS v" + System.getOSVersion();
    var i = oIn;
    if (oSt === "avail") {
        // h 200: com o cabecalho empilhado, o bloco rolavel desce e nao cabe
        // mais nos 192 de antes
        style.card(LX, TOP, LW, actionsY - TOP - 6, {
            full: full,
            draw: function (q) {
                UI.badge(i.type || "Atualização", q.x, q.y);
                // EMPILHADO pela altura devolvida: o titulo mede 28-29 px e a
                // legenda em +46 fixo caia dentro dele
                var vy = q.y + 24;
                vy += drawText("v" + System.getOSVersion() + "  >  v" + i.version,
                              q.x, vy, { role: "title", bg: q.bg, w: q.w, id: "otav" }) + 3;
                vy += drawText("Canal: " + (i.type || "estável") +
                              (i.signed ? " · assinatura ok" : ""),
                              q.x, vy, { role: "caption", color: T.textDim,
                                         bg: q.bg, w: q.w, id: "otach" }) + 4;
                // bloco rolavel (changelog + guia)
                var viewH = max(1, q.y + q.h - vy);
                var off = UI.scrollBegin("ota", q.x, vy, q.w, viewH, max(viewH, oBh));
                if (full)
                    oBh = drawText(otaText(), q.x, vy - off,
                                       { role: "caption", color: T.textDim,
                                         bg: q.bg, w: q.w - 4, lines: 40,
                                         id: "otab" }) + 8;
                UI.scrollEnd();
            }
        });
        if (i.hasFirmware) {
            if (button("Instalar", LX, actionsY, half, 40)) installFlow();
        } else {
            drawText("Canal sem firmware: siga o guia.", LX + 4, actionsY + 4,
                    { role: "caption", color: T.textDim, w: half - 8, lines: 2, id: "otag" });
        }
        if (button("Verificar", LX + LW - half, actionsY, half, 40, { variant: "ghost" }))
            doCheck();
        return;
    }
    if (oSt === "installing") {
        drawText("Atualizando o sistema", 120, TOP + 30,
                { role: "title", align: "center", id: "oti" });
        drawText("Não desligue a alimentação!", 120, TOP + 62,
                { role: "caption", align: "center", color: T.err, id: "otw" });
        drawText(oPc + "%", 120, TOP + 96,
                { align: "center", color: T.accent, id: "otp" });
        UI.progress(LX + 16, TOP + 124, LW - 32, 14, oPc);
        if (!oI0) {
            oI0 = true;
            // o callback roda dentro do otaStart: atualiza so os widgets acima
            var res = System.otaStart(i.url, function (p) {
                oPc = p;
                drawText(p + "%", 120, TOP + 96,
                        { align: "center", color: T.accent, id: "otp" });
                UI.progress(LX + 16, TOP + 124, LW - 32, 14, p);
            });
            if (res && res.ok) oSt = "done";
            else {
                oSt = "failed";
                oEt = "Falha na instalação";
                oEr = (res && res.error) ? res.error : "erro desconhecido";
            }
            invalidate();
        }
        return;
    }
    var title = "Versão atual", msg = ver + " · requer Wi-Fi", col = T.text, act = "chk";
    if (oSt === "done") {
        title = "Atualização concluída!";
        msg = "Reinicie para concluir."; col = T.ok; act = "rst";
    } else if (oSt === "nowifi") {
        title = "Sem conexão Wi-Fi";
        msg = "Conecte-se a uma rede Wi-Fi e tente de novo."; col = T.err;
    } else if (oSt === "uptodate") {
        title = "Sistema atualizado!"; msg = ver; col = T.ok;
    } else if (oSt === "failed") {
        title = oEt; msg = oEr; col = T.err;
    }
    style.card(LX, TOP, LW, 96, {
        full: full,
        draw: function (q) {
            drawText(title, 120, q.y,
                    { role: "title", align: "center", color: col,
                      bg: q.bg, w: q.w, id: "otst" });
            drawText(msg, 120, q.y + 30,
                    { role: "caption", align: "center", color: T.textDim,
                      bg: q.bg, w: q.w, lines: 3, id: "otsm" });
        }
    });
    if (button(act === "rst" ? "Reiniciar agora" :
                       (oSt === "idle" ? "Procurar atualização" : "Verificar de novo"),
                       LX, TOP + 108, LW, 44)) {
        if (act === "rst") System.restart();
        else doCheck();
    }
}
function installFlow() {
    if (!confirmBox("Instalar atualização?",
                    "O aparelho não pode desligar durante a gravação.",
                    { yes: "Instalar" })) return;
    oSt = "installing";
    oPc = 0;
    oI0 = false;
    invalidate();
}
function doCheck() {
    A.busy("Verificando atualização...");
    if (!Net.isConnected()) {
        oSt = "nowifi";
    } else {
        var info2 = System.otaCheck();
        oIn = info2;
        if (info2.fetchFailed || info2.rejected) {
            oSt = "failed";
            oEt = "Falha na verificação";
            oEr = info2.rejected ? "O canal recusou a atualização." :
                     "Confira a conexão e tente de novo.";
        } else if (!info2.available) {
            oSt = "uptodate";
        } else {
            oSt = "avail";
            oBh = 0;
            UI.resetScroll("ota");
        }
    }
    invalidate();
}

// ---- Sobre (com reset de fabrica) ------------------------------------------

function scrMemory() {
    function row(s) {
        var state = s.running ? "Ativo" : s.paused ? "Pausado por memória" : "Parado";
        if (s.protected) return field(s.name, state + " (protegido)");
        if (s.running && s.idleMs >= 1000) state = "Ocioso há " + floor(s.idleMs / 1000) + " s";
        var verb = s.running ? "Parar" : "Iniciar";
        return actionRow(s.name, function () {
            if (!s.running || confirmBox("Parar serviço?", s.name +
                " fica parado até você iniciar ou reiniciar o aparelho.", { yes: verb })) {
                if (!System.setServiceRunning(s.pkg, !s.running)) toast("Serviço indisponível");
            }
        }, { sub: state + " / " + verb });
    }
    invalidate();   // a tela de Sistema ja consumiu o inicio do quadro
    runForm("Memória", function () {
        var m = System.memoryInfo();
        var a = [
            actionRow("Atualizar", function () {}, { sub: fmtBytes(m.psramFree) + " de PSRAM livre" }),
            field("Maior bloco", fmtBytes(m.psramLargest)),
            field("Fragmentação", m.fragmentation + "%"),
            field("RAM interna livre", fmtBytes(m.internalFree)),
            field("Bloco interno", fmtBytes(m.internalLargest)),
            field("Recuperações", m.recovered + " / " + m.attempts),
            field("Reserva de serviços", fmtBytes(m.arenaBytes)),
            section("Serviços (pausas: " + m.pauses + ")")
        ];
        for (var i = 0; i < m.services.length; i++) a.push(row(m.services[i]));
        return a;
    });
}

function scrAbout(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Sistema", function () {
        var i = info();
        var sdTot = FS.getTotalSpace("/sd");
        var a = [];
        if (System.memoryInfo && System.setServiceRunning)
            a.push(actionRow("Memória e serviços", scrMemory));
        if (hasCorePanel || hasAgentPanel || hasWebPanel) {
            a.push(section("Serviços"));
            if (hasCorePanel) a.push(panel("Núcleo", "celeros.nucleo", "Relógio e atualizações"));
            if (hasAgentPanel) a.push(panel("Celer Agent", "celeros.agent", "Gerenciamento de frota"));
            if (hasWebPanel) a.push(panel("Servidor web", "celeros.webserver", "Acesso a arquivos e firmware"));
        }
        a.push(section("Aparelho"));
        a.push(field("Versão", "v" + System.getOSVersion()));
        a.push(field("API", System.getAPILevel()));
        a.push(field("Placa", i.board || "--"));
        a.push(field("Chip", i.chipModel || "--"));
        a.push(field("CPU", i.cpuFreqMHz + " MHz x" + i.chipCores));
        a.push(section("Memória e armazenamento"));
        a.push(field("RAM", fmtBytes(i.freeRAM) + " de " + fmtBytes(i.totalRAM)));
        a.push(field("PSRAM", i.totalPSRAM
            ? fmtBytes(i.freePSRAM) + " de " + fmtBytes(i.totalPSRAM) : "não"));
        a.push(field("Flash", fmtBytes(i.flashSize)));
        a.push(field("Interno",
            fmtBytes(FS.getFreeSpace("/local")) + " / " + fmtBytes(FS.getTotalSpace("/local"))));
        a.push(field("SD", sdTot > 0
            ? fmtBytes(FS.getFreeSpace("/sd")) + " / " + fmtBytes(sdTot) : "ausente"));
        a.push(field("IP", System.getIPAddress() || "--", T.accent));
        a.push(section("Capacidades"));
        a.push(field("BT", HAS_FONES ? "A2DP" + (HAS_HID ? " + HID" : "") : HAS_HID ? "HID BLE" : CAP.bt ? "BLE" : "indisponível"));
        a.push(field("Mic", CAP.mic ? "sim" : "não (sem mic)"));
        a.push(field("Áudio", hasAudio() ? "sim" : "não (só bipes)"));
        a.push(field("Uptime", fmtUptime(i.uptimeMs)));
        a.push(section("Zona de perigo"));
        a.push(actionRow("Limpar configurações", function () {
            if (confirmBox("Limpar configurações?",
                           "Wi-Fi, PIN, tokens e brilho serão apagados. Apps e ícones ficam.",
                           { yes: "Continuar" }) &&
                confirmBox("Confirmar limpeza", "Limpar todas as configurações agora?",
                           { yes: "Apagar", danger: true })) doReset("configs");
        }, { sub: "mantém apps e ícones" }));
        a.push(actionRow("Reset total", function () {
            if (confirmBox("Reset total?", "APAGA TUDO: apps, ícones e configurações.",
                           { yes: "Continuar" }) &&
                confirmBox("Apagar tudo?", "O armazenamento interno será formatado. Os apps somem!",
                           { yes: "Formatar", danger: true })) doReset("total");
        }, { sub: "apaga apps, ícones e configurações" }));
        return a;
    });
    return back;
}
function doReset(mode) {
    // frame unico de "ocupado" (A.busy) antes das chamadas que reiniciam
    A.busy(mode === "total" ? "Formatando o aparelho..." : "Limpando configurações...");
    System.delay(400);
    System.factoryReset(mode);
    System.delay(600);
    System.restart();
}

// ---- gate de PIN na entrada ------------------------------------------------
// Fluxo BLOQUEANTE antes do A.run: como tela, o "gate" ficava na pilha e o
// voltar do menu desempilhava o pedido de PIN em vez de sair.

function gatePin() {
    gt = 0;
    for (;;) {
        UI.begin(T.bg);
        header("Ajustes", { back: false });
        drawText("App protegido por PIN", 120, 110,
                { role: "title", align: "center", w: LW, id: "gate1" });
        drawText("Digite o PIN para continuar", 120, 146,
                { role: "caption", align: "center", color: T.textDim,
                  w: LW, id: "gate2" });
        drawText("Tentativas: " + (3 - gt), 120, 168,
                { role: "caption", align: "center", color: T.accent,
                  w: LW, id: "gate3" });
        UI.end(20);
        var pin = ask("PIN do Ajustes", { hint: "num", mask: true });
        if (pin === null || pin === "") return false;   // cancelou: fora
        if (System.verifyPin(pin)) return true;
        alertBox("PIN", "PIN incorreto");
        gt++;
        if (gt >= 3) {
            alertBox("PIN", "Acesso negado");
            return false;
        }
    }
}
// Flag NVS diz que ha PIN mas o arquivo nao existe (apagaram por fora):
// exigir redefinicao em vez de abrir destravado.
function gateCorrupt() {
    UI.begin(T.bg);
    header("Ajustes", { back: false });
    drawText("PIN corrompido", 120, 110,
            { role: "title", align: "center", color: T.warn, w: LW, id: "gcor1" });
    drawText("O arquivo do PIN foi apagado. Defina um novo PIN.", 120, 146,
            { role: "caption", align: "center", color: T.textDim, w: LW,
              lines: 3, id: "gcor2" });
    UI.end(20);
    return !!flowNewPin();
}

// ---- Entrada (teclado virtual, teclado fisico, mouse) ----------------------

function scrInput(c) {
    invalidate();   // o form abre em frame TOTAL (A.run ja consumiu o begin)
    runForm("Entrada", function () {
        var a = [];
        a.push(section("Teclado virtual"));
        var mostra = btOn("kbd_keys", true);
        // action cicla (o sub explica a regra; rotulo de toggle ficaria longo)
        a.push(actionRow("Teclado na tela", function () {
            btSet("kbd_keys", !btOn("kbd_keys", true));
        }, { sub: mostra ? "sempre visível" : "esconde com teclado físico" }));
        a.push(field("Layout", "QWERTY (US)"));
        a.push(actionRow("Testar teclado", function () {
            var t = ask("Digite e confirme");
            if (t !== null) toast(t === "" ? "Confirmado vazio" : "Texto: " + t);
        }, { sub: "abre um campo de texto" }));

        if (hasControlPanel) {
            a.push(section("Controle"));
            a.push(panel("Controle Bluetooth", "celeros.controlebt", "Gamepad e ponteiro"));
        }
        a.push(section("Teclado físico"));
        if (!HAS_HID) {
            a.push(field("Rádio", "sem BT HID nesta placa", T.warn));
        } else {
            var s = conectado();
            var temKbd = s && (s.kind === "kbd" || s.kind === "combo");
            a.push(field("Conectado", temKbd ? (s.name || s.addr) : "nenhum",
                               temKbd ? T.ok : T.textDim));
            if (temKbd && s.battery >= 0)
                a.push(field("Bateria", s.battery + "%"));
            a.push(actionRow("Parear teclado", function () {
                parear("kbd");
            }, { sub: "teclado BLE HID" }));
        }

        a.push(section("Mouse"));
        if (!HAS_HID) {
            a.push(field("Rádio", "sem BT HID nesta placa", T.warn));
        } else {
            a.push(actionRow("Usar mouse", function () {
                btSet("mouse_on", !btOn("mouse_on", true));
            }, { sub: btOn("mouse_on", true) ? "ligado" : "desligado" }));
            a.push(form.stepper("Velocidade", function () {
                var v = parseInt(btPref("mouse_speed", "2"), 10);
                return (v >= 1 && v <= 3) ? v : 2;
            }, function (n) {
                btSetStr("mouse_speed", String(n));
            }, { min: 1, max: 3, step: 1, fmt: function (v) {
                return v === 1 ? "lenta" : (v === 3 ? "rápida" : "normal");
            }}));
            var s2 = conectado();
            var temMs = s2 && (s2.kind === "mouse" || s2.kind === "combo");
            a.push(field("Conectado", temMs ? (s2.name || s2.addr) : "nenhum",
                               temMs ? T.ok : T.textDim));
            a.push(actionRow("Parear mouse", function () {
                parear("mouse");
            }, { sub: "mouse BLE HID" }));
            a.push(actionRow("Testar mouse", function () {
                testeMouse();
            }, { sub: "mira + clique" }));
        }
        a.push(field("Nota", "um HID por vez"));
        return a;
    });
    return back;
}

// ---- Bluetooth (lista, pareamento, esquecer) -------------------------------

var BT_PARES = [];   // cache de BT.paired() (NVS: nao consultar por quadro)

function recarregaPares() {
    if (!HAS_HID) return;
    var antes = BT_PARES.length;
    try { BT_PARES = BT.paired() || []; } catch (e) { BT_PARES = []; }
    if (BT_PARES.length !== antes) invalidate();
}

// Cartoes lado a lado apenas se o texto couber em ambas as colunas.
// A altura dos botoes e vertical, a margem horizontal e proporcional ao vidro.
var btWide = CAP.w > CAP.h && A.layout.columns(area, 380, 6) >= 2;
var btBox = A.layout.bounds({ top: 40, pad: btWide ? 6 : 4 });
var btPad = btWide ? 5 : 8;
var btIconW = A.layout.widthForHeight(42);
var btSwitchW = min(44, A.layout.widthForHeight(46));
var btBottom = btBox.y + btBox.h - (btWide ? 6 : 0);
var btBody = UI.lineHeight("body"), btCap = UI.lineHeight("caption");
var btRow = max(42, btBody + btCap + 8);

function btIcon(x, y, fone) {
    A.icons.draw(fone ? "speaker" : "bluetooth", x - 14, y - 14, 28, { color: T.accent, w: 2 });
}

function btStatus(s, fone, ligado) {
    if (fone ? !HAS_FONES : !HAS_HID) return "Indisponível";
    if (!fone && !ligado) return "Entrada desligada";
    if (s.phase === "ready") return s.name || (fone ? "Fone conectado" : s.addr);
    if (s.phase === "connecting") return "Conectando...";
    if (s.phase === "disconnecting") return "Desconectando...";
    if (s.phase === "scanning") return "Procurando...";
    if (s.phase === "error") return s.err || "Falha na conexão";
    return fone ? "Nenhum fone conectado" : "Pronto para parear";
}

function btCard(c, box, fone, ligado, s) {
    var x = box.x + btPad, w = box.w - 2 * btPad, y = box.y;
    var title = fone ? "Fones de ouvido" : "Entrada HID";
    var sub = fone ? "Áudio Bluetooth Classic" : "Teclado, mouse e gamepad";
    var status = btStatus(s, fone, ligado);
    var ativo = s.phase === "ready";
    var toggle = !fone && HAS_HID;
    var ret = "";
    UI.card(box.x, y, box.w, box.h, { stroke: true, radius: 11 });
    if (btWide) {
        var tx = x + btIconW + 4;
        if (c.full) btIcon(x + floor(btIconW / 2), y + 34, fone);
        var tw = x + w - tx;
        var role = UI.measure(title, "title") <= tw ? "title" : "body";
        var ty = y + 34 - floor((UI.lineHeight(role) + btCap + 3) / 2);
        drawText(title, tx, ty, { role: role, w: tw });
        drawText(sub, tx, ty + UI.lineHeight(role) + 3, { role: "caption", color: T.textDim, w: tw });
        var mid = y + 82;
        drawText(status, x, mid - floor(btBody / 2),
                { w: w - (toggle ? btSwitchW + 7 : 18), color: ativo ? T.ok : T.text });
        if (fone && HAS_FONES)
            drawText("A2DP", x + w, mid - floor(btCap / 2),
                    { role: "caption", align: "right", color: T.textDim });
    } else {
        var room = w - (toggle ? 52 : 0);
        drawText(title, x, y + 6, { role: UI.measure(title, "body") <= room ? "body" : "caption", w: room });
        var idle = (!s.phase || s.phase === "idle") && (fone ? HAS_FONES : ligado);
        drawText(idle ? sub : status, x, y + 8 + btBody, { role: "caption", w: room, color: ativo ? T.ok : T.textDim });
    }
    if (toggle) {
        // UI.toggle centraliza a pilula 2:1 em 44x24. Recortar tambem o
        // toque na margem direita para nao alcancar o cartao vizinho.
        var shift = btWide ? floor((44 - btSwitchW) / 2) : 0;
        if (shift) UI.scrollBegin("btSwitch", x + w - 44, y + 64, 44, 36, 36);
        if (UI.toggle(x + w - 44 + shift, y + (btWide ? 70 : 11), ligado) !== ligado) ret = "toggle";
        if (shift) UI.scrollEnd();
    }
    var bh = btWide ? 38 : 34;
    var label = fone ? (HAS_FONES ? "Gerenciar fones" : "Sobre o áudio") : "Adicionar HID";
    if (button(label, x, y + box.h - bh - (btWide ? 11 : 6), w, bh,
                       { variant: "secondary", textColor: T.accent, disabled: !fone && !HAS_HID }))
        ret = fone ? "fones" : "add";
    UI.cardEnd();
    return ret;
}

// Somente os dispositivos rolam. A lista nativa recorta a ultima linha e
// reserva a margem do indicador quando ha mais itens do que espaco.
function btDevices(id, y, title, rows, empty, hint) {
    var x = btBox.x, w = btBox.w;
    drawText(title, x, y, { role: btWide ? "body" : "caption", color: T.textDim, w: w });
    y += btWide ? btBody + 8 : btCap + 4;
    var h = btBottom - y;
    if (rows.length) {
        // Dividir o espaco entre linhas inteiras sem cortar a ultima legenda.
        var visible = max(1, floor(h / btRow));
        var row = floor(h / visible);
        return UI.list(id, x, y, w, min(visible, rows.length) * row, rows, { rowH: row });
    }
    h = min(h, btWide ? 80 : 58);
    UI.card(x, y, w, h, { radius: 10 });
    var line = btWide ? btBody : btCap, showHint = hint && h >= line + btCap + 10;
    var ty = y + floor((h - line - (showHint ? btCap + 4 : 0)) / 2);
    if (btWide) {
        var ix = x + btPad + floor(btIconW / 2);
        if (A.full) A.icons.draw("bluetooth", ix - 14, y + h / 2 - 14, 28, { color: T.accent, w: 2 });
        x += btIconW + 4; w -= btIconW + 4;
    }
    drawText(empty, x + btPad, ty, { role: btWide ? "body" : "caption", w: w - 2 * btPad });
    if (showHint) drawText(hint, x + btPad, ty + line + 4, { role: "caption", color: T.textDim, w: w - 2 * btPad });
    UI.cardEnd();
    return -1;
}

function scrBt(c) {
    if (header("Bluetooth")) return back;
    if (c.entered) UI.resetScroll("btlist");
    if (c.entered || A.every(2000, "btpares")) recarregaPares();
    if (HAS_FONES && (c.entered || A.every(600, "btfone"))) audioBt = System.btAudio("state");
    var ligado = HAS_HID && btLigado(), st = {};
    if (HAS_HID) try { st = BT.state() || {}; } catch (e) {}
    var h = btWide ? 154 : min(90, floor((btBox.h - btCap - 60) / 2));
    var grid = { x: btBox.x, y: btBox.y + (btWide ? 6 : 0), w: btBox.w, h: btWide ? h : 2 * h + 6 };
    var n = btWide ? 2 : 1, lines = btWide ? 1 : 2;
    var hid = btCard(c, A.layout.cell(grid, n, lines, 0, 6), false, ligado, st);
    var fone = btCard(c, A.layout.cell(grid, n, lines, 1, 6), true, ligado, audioBt || {});
    if (HAS_HID) {
        var rows = [], alvo = btPref("bt_dev", "");
        for (var i = 0; i < BT_PARES.length; i++) {
            var p = BT_PARES[i], at = st.phase === "ready" && st.addr === p.addr;
            rows.push({ label: p.name || p.addr, sub: kindName(p.kind),
                        right: at ? "Conectado" : alvo === p.addr ? "Preferido" : "Detalhes",
                        rightColor: at ? T.ok : T.textDim });
        }
        var j = btDevices("btlist", grid.y + grid.h + (btWide ? 14 : 6),
                          btWide ? "Dispositivos de entrada pareados" : "Entradas pareadas", rows,
                          "Nenhum dispositivo pareado", btWide ? "Toque em Adicionar HID para buscar dispositivos próximos." : "");
        if (j >= 0) detailDev(BT_PARES[j]);
    }
    if (hid === "toggle") {
        btBusy();
        try {
            if (ligado && st.phase === "ready" && !BT.disconnect()) toast("Falha ao desconectar");
            else btSet("bt_on", !ligado);
        } finally { btFree(); }
        invalidate();
    } else if (hid === "add") {
        parear("");
    } else if (fone) {
        if (HAS_FONES) return "fones";
        alertBox("Áudio Bluetooth", "Fones A2DP precisam de Bluetooth Classic. " +
                 (info().board === "guition-s31" ? "Use o firmware de áudio da Guition S31." :
                  "Esta versão do sistema não oferece essa saída."));
    }
}

// detalhe de um device pareado: usar/desconectar/esquecer
function detailDev(p) {
    if (!p) return;
    invalidate();
    runForm("Dispositivo", function () {
        var at = conectado();
        var isAt = at && at.addr === p.addr;
        var a = [];
        a.push(field("Nome", p.name || "--"));
        a.push(field("Tipo", kindName(p.kind)));
        a.push(field("Endereço", p.addr, T.textDim));
        if (isAt)
            a.push(field("Bateria", at.battery >= 0 ? at.battery + "%" : "--"));
        a.push(actionRow(isAt ? "Desconectar" : "Usar este", function () {
            btBusy();
            try {
                if (isAt) {
                    if (!BT.disconnect()) { toast("Falha ao desconectar"); return false; }
                    btSet("bt_on", false);
                    toast("Desconectado");
                    return;
                }
                A.busy("Conectando...");
                var r = BT.connect(p.addr);
                if (r && r.ok) {
                    btSet("bt_on", true);
                    btSetStr("bt_dev", p.addr);
                    toast("Conectado: " + kindName(BT.state().kind));
                } else {
                    alertBox("Bluetooth", (r && r.err) ? r.err : "Não foi possível conectar.");
                }
            } finally {
                btFree();
            }
        }));
        a.push(actionRow("Esquecer", function () {
            if (!confirmBox("Esquecer?",
                            "Remover o pareamento de " + (p.name || p.addr) + "?",
                            { yes: "Remover", danger: true })) return false;
            btBusy();
            try {
                if (!BT.forget(p.addr)) { toast("Falha ao esquecer"); return false; }
                if (btPref("bt_dev", "") === p.addr) btSetStr("bt_dev", "");
            } finally { btFree(); }
            recarregaPares();
            toast("Pareamento removido");
        }, { sub: "remove o pareamento" }));
        return a;
    });
    recarregaPares();
}

// A descoberta Classic e assincrona e usa uma lista separada do HID.
var audioBt, foneEscolhido, listaSalva = false, buscouFone = false;
function audioCmd(op, addr) {
    var s = System.btAudio(op, addr || "");
    if (!s.ok) { alertBox("Fones", s.err || "Falha no Bluetooth"); return; }
    audioBt = s;
    if (op === "paired" || op === "scan") {
        listaSalva = op === "paired";
        buscouFone = true;
        UI.resetScroll("fones");
    }
    invalidate();
    return true;
}

function scrFones(c) {
    if (header("Fones de ouvido")) return back;
    if (c.entered || A.every(350, "estadoFones")) {
        var novo = System.btAudio("state");
        if (audioBt && (novo.phase !== audioBt.phase || novo.name !== audioBt.name)) invalidate();
        audioBt = novo;
        if (c.entered) UI.resetScroll("fones");
    }
    var s = audioBt, rows = [];
    var ready = s.phase === "ready";
    var espera = s.phase === "scanning" || s.phase === "connecting" || s.phase === "disconnecting";
    var x = btBox.x, y = btBox.y + (btWide ? 6 : 0), w = btBox.w;
    var h = btWide ? 78 : 62;
    var title = ready || espera ? btStatus(s, true, true) : "Áudio Bluetooth";
    var hint = ready ? "Confira o volume antes de testar o som" :
               espera && s.phase !== "scanning" ? s.name || s.addr :
               "Ative o modo de pareamento no fone";
    UI.card(x, y, w, h, { stroke: true, radius: 11 });
    var tx = x + btPad;
    if (btWide) {
        if (c.full) btIcon(tx + floor(btIconW / 2), y + h / 2, true);
        tx += btIconW + 4;
    }
    var tw = x + w - btPad - tx;
    var ty = y + floor((h - btBody - btCap - 4) / 2);
    drawText(title, tx, ty, { role: "body", w: tw, color: ready ? T.ok : T.text });
    drawText(hint, tx, ty + btBody + 4, { role: "caption", color: T.textDim, w: tw });
    UI.cardEnd();

    y += h + (btWide ? 12 : 6);
    var bh = btWide ? 40 : 38, gap = 6, bw = floor((w - gap) / 2);
    var role = btWide ? "body" : "caption";
    if (button(ready ? "Testar som" : "Procurar fones", x, y, bw, bh,
                       { role: role, disabled: espera })) {
        if (ready) testTone();
        else audioCmd("scan");
        return;
    }
    if (button(ready ? "Desconectar" : btWide ? "Fones pareados" : "Pareados", x + w - bw, y, bw, bh,
                       { variant: "secondary", role: role, disabled: espera })) {
        audioCmd(ready ? "disconnect" : "paired");
        return;
    }
    if (ready || espera) return;

    for (var i = 0; buscouFone && i < s.peers.length; i++) {
        var p = s.peers[i];
        rows.push({ label: p.name || "Fone Bluetooth", sub: p.addr,
                    right: listaSalva ? "Opções" : "Conectar", rightColor: T.accent, addr: p.addr });
    }
    var empty = !buscouFone ? "Inicie a busca por fones" :
                listaSalva ? "Nenhum fone salvo" : "Nenhum fone encontrado";
    if (s.err) rows.unshift({ label: s.err, sub: "Tente novamente", enabled: false });
    var j = btDevices("fones", y + bh + (btWide ? 16 : 10),
                      listaSalva ? "Fones salvos" : "Dispositivos próximos", rows, empty,
                      btWide && buscouFone ? "Toque em Procurar fones para buscar novamente." : "");
    var r = rows[j];
    if (!r || !r.addr) return;
    if (!listaSalva) { audioCmd("connect", r.addr); return; }
    foneEscolhido = r;
    return "fone";
}

function scrFone(c) {
    if (header("Fone pareado")) return back;
    var p = foneEscolhido;
    var w = min(btBox.w, btWide ? 144 : 224);
    var x = 120 - floor(w / 2), y = TOP + max(0, floor((BOT - TOP - 210) / 2));
    var pad = btWide ? 6 : 10, tw = w - 2 * pad;
    var role = UI.measure(p.label, "title") <= tw ? "title" : "body";
    UI.card(x, y, w, 210, { stroke: true, radius: 13 });
    if (c.full) btIcon(120, y + 38, true);
    drawText(p.label, 120, y + 69, { role: role, align: "center", w: tw, lines: 1 });
    drawText("Áudio Bluetooth Classic · A2DP", 120, y + 102,
            { role: "caption", color: T.accent, align: "center", w: tw });
    drawText(p.addr, 120, y + 124, { role: "caption", color: T.textDim, align: "center", w: tw });
    UI.cardEnd();
    var bw = floor((tw - 6) / 2);
    if (button("Conectar", x + pad, y + 157, bw, 40) && audioCmd("connect", p.addr))
        return back;
    if (button("Esquecer", x + w - pad - bw, y + 157, bw, 40,
                       { variant: "secondary", textColor: T.err }) &&
        confirmBox("Esquecer fone?", "Remover o pareamento de " + p.addr + "?",
                   { yes: "Remover", danger: true }) && audioCmd("forget", p.addr))
        return back;
}

// ---- laco principal (A.run e dono do UI.begin/UI.end) ----------------------

var pinSt0 = System.pinState();
var liberado = pinSt0 === 1 ? gatePin() : (pinSt0 === 2 ? gateCorrupt() : true);
if (liberado) A.run({
    menu: scrMenu,
    wifi: scrWifi,
    apps: scrApps,
    appdetail: scrAppDetail,
    time: scrTime,
    security: scrSecurity,
    display: scrDisplay,
    devices: scrDevices,
    debug: scrDebug,
    input: scrInput,
    bluetooth: scrBt,
    fones: scrFones,
    fone: scrFone,
    som: scrSom,
    sensors: scrSensors,
    watch: scrWatch,
    update: scrUpdate,
    about: scrAbout,
    notif: scrNotif
}, "menu");
}(System, UI));
