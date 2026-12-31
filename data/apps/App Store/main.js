// A interface completa e o catalogo expandido juntos nao cabem no CYD.
// Escolher antes de compilar o modulo grande e suas dependencias.
(function () {
var info = System.getInfo();
var height = info.appHeight || info.screenH;
if (info.totalPSRAM || info.screenW <= height || height > 240) {
    require("rich");
    return;
}

var U = require("store"), T = System.theme(), base = U.HUB + "/store/";
var catalog = [], installed = {}, rows = [], tab = 0, search = "", error = "";
var cfg = U.cfgLoad(), current = null, meta = null, retry = true;
var cache = "/local/appstore_catalog.tsv", free = 0;

function busy(text) {
    UI.invalidate();
    UI.begin();
    UI.text(text, 120, 130, { align: "center", w: 224, lines: 2 });
    UI.end(20);
    UI.invalidate();
}

// O TSV tem rodape de contagem. Nunca publicar na tela uma resposta
// truncada. Conservar so nome, pacote, versao e compatibilidade.
function parse(text, path) {
    catalog = [];
    var bytes = path ? FS.getFileSize(path) : 0, offset = 0, api = System.getAPILevel();
    var count = -1, start = 0, end, line, fields, part;
    if (path && api < 65) text = FS.readTextFile(path);
    if (api < 65) bytes = 0;
    while (offset < bytes || start < text.length) {
        end = text.indexOf("\n", start);
        if (end < 0 && offset < bytes) {
            // Offset em bytes: a ultima linha (ate mesmo um acento) pode
            // atravessar o bloco. So separar os campos depois da quebra.
            if (text.length - start > 8192) return false;
            part = FS.readFile(path, 4096, offset);
            if (!part) return false;
            text = text.substring(start) + part;
            start = 0;
            offset += 4096;
            continue;
        }
        if (end < 0) end = text.length;
        line = text.substring(start, end);
        start = end + 1;
        if (count < 0) {
            if (line.indexOf("#pkg\tname\tversion\tapi\tcategory\t") !== 0) return false;
            count = 0;
            continue;
        }
        if (line === "#end\t" + count && offset >= bytes && start >= text.length) return count > 0;
        fields = line.split("\t");
        if (fields.length < 14 || !fields[0] || !fields[1]) return false;
        count++;
        if (+fields[3] <= api && !/(^|,)(psram|native)(,|$)/.test(fields[7])) {
            catalog.push({ pkg: fields[0], label: fields[1], ver: fields[2] });
        }
        if (!(count % 8)) System.delay(1);
    }
    return false;
}

function load() {
    retry = false;
    rows = [];
    catalog = [];
    installed = {};
    error = "";
    var path = "/local/appstore_catalog.tmp", url = base + "all.txt", ok = false;
    var online = Net.isConnected();
    busy(online ? "Carregando catálogo..." : "Abrindo a loja...");
    try {
        // Cache so do catalogo publico. Sem espaco para o zip, a
        // instalacao pode descartar o cache e continuar com a lista em RAM.
        if (online) {
            // Em arquivo sempre que couber: os 26 KB do catalogo na RAM, mais a
            // copia no heap JS, so entravam na primeira abertura apos o boot.
            // Sem espaco para as duas versoes, a antiga sai antes.
            var old = FS.exists(cache) ? FS.getFileSize(cache) : 0;
            var need = (old || 24576) + 8192, room = FS.getFreeSpace("/local");
            if (room <= need && room + old > need) {
                U.D(cache);
                room += old;
            }
            if (room > need && U.N(url, path)) {
                ok = parse("", path);
                if (ok && !U.hubToken()) FS.renameFile(path, cache);
            } else ok = parse(U.fetchText(url) || "");
        }
    } catch (e) {}
    finally { U.D(path); }
    if (!ok && FS.exists(cache)) {
        try { ok = parse("", cache); } catch (e2) { ok = false; }
        if (ok) UI.toast("Catálogo salvo");
    }
    if (!ok) {
        catalog = [];
        error = !online ? "Conecte o Wi-Fi para abrir a loja." : System.getAPILevel() < 65 ?
                "Atualize o sistema para carregar o catálogo." : "Não foi possível ler o catálogo.";
    }
    catalog.sort(function (a, b) { return a.label < b.label ? -1 : a.label > b.label ? 1 : 0; });
    rebuild();
}

function rebuild() {
    installed = U.scanInstalled();
    rows = [];
    var i, item, local, pkg;
    if (tab === 2) {
        for (pkg in installed) if (installed.hasOwnProperty(pkg)) {
            local = installed[pkg];
            rows.push({ label: local.name, pkg: pkg, right: "v" + local.ver });
        }
    } else {
        for (i = 0; i < catalog.length; i++) {
            item = catalog[i];
            local = installed[item.pkg];
            item.right = !local ? "v" + item.ver : U.cmpV(item.ver, local.ver) > 0 ? "Atualizar" : "Instalado";
            if (tab === 1 && item.right !== "Atualizar") continue;
            if (!tab && search && item.label.toLowerCase().indexOf(search) < 0) continue;
            rows.push(item);
        }
    }
    UI.resetScroll("apps");
    UI.invalidate();
}

function open(item) {
    current = item;
    meta = null;
    free = FS.getFreeSpace("/local");
    if (Net.isConnected()) {
        busy("Abrindo " + item.label);
        var m = U.fetchJson(base + "apps/" + item.pkg + "/app.json");
        if (m && m.packageName === item.pkg && m.version) meta = m;
    }
    UI.invalidate();
}

function back() {
    current = meta = null;
    UI.invalidate();
}

function install() {
    var pkg = current.pkg, local = installed[pkg], dir = local ? local.dir : "/local/apps/" + pkg;
    if (!local && (!/^[a-zA-Z0-9_-][a-zA-Z0-9_.-]{0,39}$/.test(pkg) || pkg.indexOf("..") >= 0 || FS.exists(dir))) {
        UI.toast("Pasta indisponível");
        return;
    }
    var perms = (meta.permissions || []).join(", ");
    if (perms && !UI.confirm("Permissões", perms, { yes: "Continuar" })) return;
    busy("Instalando " + current.label);
    if (meta.zip && FS.exists(cache) && (!local || !local.sd)) {
        var need = U.spaceNeeded(meta, meta.zip);
        if (free < need && free + FS.getFileSize(cache) >= need) U.D(cache);
    }
    var result = U.updateOne({ pkg: pkg, name: current.label, dir: dir, meta: meta,
                               from: local ? local.ver : "0.0.0" });
    free = FS.getFreeSpace("/local");
    if (!result.ok || result.skipped) { UI.toast(result.err || "Versão já instalada", 3500); return; }
    System.rescanApps();
    back();
    rebuild();
    UI.toast("Instalado");
}

function detail() {
    var pkg = current.pkg, local = installed[pkg], next = meta && (!local || U.cmpV(meta.version, local.ver) > 0);
    if (UI.header(current.label, { back: true })) { back(); return; }
    var y = 48;
    if (local) {
        var pin = U.pinned(cfg, pkg);
        UI.text("Atualização automática", 8, y + 6, { w: 170 });
        if (UI.toggle(188, y, !pin) !== !pin) U.setPin(cfg, pkg, !pin);
        y += 39;
    }
    if (meta) {
        var size = U.fk(U.pktSize(meta));
        y += UI.text("v" + meta.version + "   " + size, 8, y, { color: T.accent, w: 224 }) + 7;
        UI.text(meta.description || meta.category || "", 8, y, { w: 224, lines: 4 });
    } else UI.text(Net.isConnected() ? "Detalhes indisponíveis" : "Conecte o Wi-Fi para ver detalhes", 8, y, { w: 224 });
    UI.text(Math.floor(free / 1024) + " KB livres", 8, 230,
            { role: "caption", color: T.textDim });
    if (local && !local.system && UI.button("Remover", 5, 265, 108, 49, { style: "danger" })) {
        if (UI.confirm("Remover app?", local.name, { yes: "Remover", danger: true })) {
            if (!FS.removeDirectory(local.dir)) { UI.toast("Falha ao remover"); return; }
            Storage.clearFor(pkg);
            U.setPin(cfg, pkg, false);
            System.rescanApps();
            back();
            rebuild();
        }
    } else if (UI.button(!meta ? "Tentar" : next ? (local ? "Atualizar" : "Instalar") : "Instalado",
                         119, 265, 116, 49, { disabled: !!meta && !next })) {
        if (!meta) open(current);
        else if (next) install();
    }
}

function home() {
    var t = UI.tabs(5, 5, 230, 45, ["Loja", "Atualizar", "Meus"], tab);
    if (t !== tab) { tab = t; rebuild(); return; }
    if (rows.length) {
        var i = UI.list("apps", 5, 56, 230, 200, rows, { rowH: 50 });
        if (i >= 0) { open(rows[i]); return; }
    } else UI.text(error || (tab === 1 ? "Tudo em dia" : "Nenhum app encontrado"), 120, 124,
                   { align: "center", w: 210, lines: 3 });
    if (tab === 1) {
        var auto = cfg.auto !== false;
        UI.text("Automático", 8, 280);
        if (UI.toggle(79, 275, auto) !== auto) { cfg.auto = !auto; U.cfgSave(cfg); }
    } else if (!tab && UI.button(search ? "Limpar busca" : "Buscar", 5, 264, 108, 50, { style: "ghost" })) {
        search = search ? "" : String(System.prompt("Buscar app", "") || "").toLowerCase();
        rebuild();
    }
    if (UI.button("Recarregar", 119, 264, 116, 50)) retry = true;
}

while (true) {
    if (retry) load();
    UI.begin();
    if (current) detail();
    else home();
    UI.end(18);
}
})();
