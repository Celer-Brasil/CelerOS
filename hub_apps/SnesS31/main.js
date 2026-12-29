// Guition S31. O vidro de 1024x600 comporta o jogo e dois paineis
// independentes. O core desenha so no centro; o JS so repinta mudancas.
function runS31(S, cfg) {
    var nes = cfg.console === "NES", navigation = false;
    var ink = 0x10e4, face = 0x2146, rim = 0x4229, paper = 0xef5b, red = 0xf247;
    var muted = 0xa554, white = 0xffff, light = 0x630d;
    var width = 1024, height = 600, rail = nes ? 192 : 168;
    var left = rail / 2 - 2, right = width - left;
    var limits = ["0", "480", "360", "240"], limit = 0;
    var keys = nes ? [[958, 313, "A", 1], [897, 414, "B", 2]] :
               [[right + 45, 365, "A", 256], [right, 433, "B", 1],
                [right, 297, "X", 512], [right - 45, 365, "Y", 2]];
    var dirs = ["/sd/roms" + cfg.folder, "/local/roms" + cfg.folder];
    var roms = [], game, data, h = 0, pcm = 0, state = 0, battery = 0, capacity = 0, sum = 0;
    var audio = true, networkPaused = false, lastSave = 0, deadline = 0, skipped = 0, frames = 0;
    var time = 0, drawn = 0, steps = 0, stats = "", last = -1, padActive = false;
    var page = "list", focus = 0, first = 0, backFocus = 0, dirty = true, message = "";
    var pressed = -1, drag = null, waitRelease = true, prevPad = 0, repeat = 0;
    var lastRom, skip, aspect, touch, swap, hasPad = typeof Input !== "undefined" && typeof Input.padState === "function";
    var skipValues = ["1", "0", "f1", "f2"];
    var pauseItems = ["Continuar", "Salvar estado", "Carregar estado", "Opções", "Reiniciar jogo", "Trocar jogo", "Sair"];
    var settings = ["Quadros", "Som", "Tela", "Controles na tela", "Botões do gamepad", "Voltar"];
    if (nes) settings.splice(5, 0, "Altura do jogo");
    var slotInfo = [], slot = 0;
    function text(s, x, y, color, font, align) {
        var f = font || 2;
        if (align) x -= S.textWidth(s, f) >> (align === 1 ? 1 : 0);
        S.setTextColor(color);
        S.drawString(s, x, y - (S.fontHeight(f) >> 1), f);
    }
    function fit(s, w, f) {
        if (S.textWidth(s, f) <= w) return s;
        var lo = 0, hi = s.length, m;
        while (lo + 1 < hi) {
            m = (lo + hi) >> 1;
            if (S.textWidth(s.slice(0, m) + "...", f) <= w) lo = m; else hi = m;
        }
        return s.slice(0, lo) + "...";
    }
    function stripes(x, y, w) {
        S.fillRect(x, y, w, 4, red);
        S.fillRect(x, y + 7, w, 2, red);
    }
    function pill(x, y, s, down) {
        S.fillRoundRect(x - 64, y - 23, 128, 52, 24, ink);
        S.fillRoundRect(x - 59, y - (down ? 16 : 20), 118, 42, 21, down ? red : rim);
        text(s, x, y + (down ? 5 : 1), paper, 2, 1);
    }
    function key(k, down) {
        var x = k[0], y = k[1], z = y + (down ? 2 : -3);
        var r = nes ? 48 : 34;
        S.fillSmoothCircle(x, y + 4, r, ink);
        S.fillSmoothCircle(x, y, r - 1, rim);
        S.fillSmoothCircle(x, y, r - 4, 0x8802);
        S.fillSmoothCircle(x, z, r - 6, down ? 0xb925 : red);
        text(k[2], x, z, white, 4, 1);
    }
    function cross(x, y, b) {
        S.fillRoundRect(x - 74, y - 25, 148, 50, 8, ink);
        S.fillRoundRect(x - 25, y - 74, 50, 148, 8, ink);
        S.fillSmoothCircle(x, y, 15, face);
        S.fillTriangle(x - 65, y, x - 43, y - 14, x - 43, y + 14, b & 64 ? red : light);
        S.fillTriangle(x + 65, y, x + 43, y - 14, x + 43, y + 14, b & 128 ? red : light);
        S.fillTriangle(x, y - 65, x - 14, y - 43, x + 14, y - 43, b & 16 ? red : light);
        S.fillTriangle(x, y + 65, x - 14, y + 43, x + 14, y + 43, b & 32 ? red : light);
    }
    function visible() { return touch !== 2 && (touch === 1 || !padActive); }
    function controls(b) {
        var now = b | (audio ? 4096 : 0), diff = last ^ now, i, x;
        if (last === now) return;
        if (last < 0) {
            S.fillScreen(ink);
            for (i = 0; i < 2; i++) {
                x = i ? right : left;
                S.fillRect(i ? width - rail + 4 : 0, 0, rail - 4, height, face);
                text(i ? "S31" : cfg.title, x, 48, paper, nes && !i ? 2 : 4, 1);
                stripes(x - 58, 76, 116);
                S.fillRect(x - 58, 505, 116, 2, rim);
                if (nes) {
                    for (var v = 0; v < 3; v++)
                        S.fillRoundRect(x - 43, 200 + v * 11, 86, 5, 2, ink);
                }
            }
            text("MOVER", left, 469, muted, 2, 1);
            if (page !== "game") {
                text(page === "list" ? "SAIR" : "VOLTAR", right, 550, paper, 2, 1);
            } else {
                S.fillRect(right - 56, 541, 5, 18, red);
                S.fillRect(right - 47, 541, 5, 18, red);
                text("PAUSA", right + 14, 550, paper, 2, 1);
            }
        }
        if (last < 0 || (diff & 4)) pill(left, 138, "SELECT", b & 4);
        if (last < 0 || (diff & 8)) pill(right, 138, "START", b & 8);
        if (!nes && (last < 0 || (diff & 1024))) pill(left, 213, "L", b & 1024);
        if (!nes && (last < 0 || (diff & 2048))) pill(right, 213, "R", b & 2048);
        if (last < 0 || (diff & 240)) cross(left, 365, b);
        for (i = 0; i < keys.length; i++) {
            if (last < 0 || (diff & keys[i][3])) key(keys[i], b & keys[i][3]);
        }
        if (last < 0 || (diff & 4096)) {
            S.fillRect(left - 73, 528, 146, 44, face);
            S.fillSmoothCircle(left - 61, 550, 5, audio ? red : light);
            text(audio ? "SOM ON" : "SOM OFF", left + 10, 550, audio ? paper : muted, 2, 1);
        }
        last = now;
        if (page === "game") S.present();
    }

    // Inicio alinhado a 16 bytes. O SNES tem um pixel de margem por lado.
    var gx, gw;
    function layout() {
        gx = visible() ? rail : 0;
        gw = width - 2 * gx;
        var w = aspect === 2 ? gw : aspect === 1 ? Math.min(gw, 800) : cfg.nativeWidth;
        var ht = aspect === 1 ? w * 3 / 4 : height;
        ctl(12, (w << 16) | ht);
        if (nes) ctl(20, +limits[limit]);
        last = -1;
        if (!gx) { S.fillScreen(0); S.present(); }
        deadline = 0;
    }
    function pad() {
        if (hasPad) {
            try { return Input.padState(); } catch (e) { hasPad = false; }
        }
        return null;
    }
    function buttonMask(ps) {
        if (!ps || !ps.seq) return 0;
        var d = ps.dpad, p = ps.buttons, b = (p >> 6) & 12;
        var a = nes ? 1 : 256, alt = nes ? 2 : 1;
        if (p & 1) b |= swap ? alt : a;
        if (p & 2) b |= swap ? a : alt;
        if (!nes || page !== "game") {
            if (p & 80) b |= 1024;
            if (p & 160) b |= 2048;
        }
        if (!nes && (p & 4)) b |= swap ? 2 : 512;
        if (!nes && (p & 8)) b |= swap ? 512 : 2;
        if ((d & 1) || ps.ly < -70) b |= 16;
        if ((d & 4) || ps.ly > 70) b |= 32;
        if ((d & 8) || ps.lx < -70) b |= 64;
        if ((d & 2) || ps.lx > 70) b |= 128;
        return b;
    }
    function hit(x, y) {
        if (x >= rail && x < width - rail) return 0;
        var l = x < rail, i, dx, dy, best = nes ? 65 * 65 : 46 * 46, mask = 0;
        if (y >= 510) return l ? 4096 : 8192;
        if (y < 94) return 0;
        if (y < 177) return l ? 4 : 8;
        if (y < 254) return nes ? 0 : (l ? 1024 : 2048);
        if (l) {
            if (x < left - 23) mask |= 64;
            if (x > left + 23) mask |= 128;
            if (y < 340) mask |= 16;
            if (y > 390) mask |= 32;
        } else {
            // A+B no NES e Y+B no SNES. Permite correr e pular com um dedo.
            if (page === "game" && Math.abs(x - (nes ? 928 : 920)) <= (nes ? 22 : 16) &&
                Math.abs(y - (nes ? 364 : 399)) <= (nes ? 18 : 13)) return 3;
            for (i = 0; i < keys.length; i++) {
                dx = x - keys[i][0]; dy = y - keys[i][1];
                if (dx * dx + dy * dy < best) {
                    best = dx * dx + dy * dy;
                    mask = keys[i][3];
                }
            }
        }
        return mask;
    }

    function size(p) { return FS.exists(p) ? FS.getFileSize(p) : 0; }
    function scan() {
        var d, files, i, p, name, base, saves, j;
        roms = [];
        for (d = 0; d < dirs.length; d++) {
            try { files = FS.listDir(dirs[d]); } catch (e) { continue; }
            for (i = 0; i < files.length; i++) {
                p = files[i];
                if (!cfg.extension.test(p)) continue;
                name = p.slice(p.lastIndexOf("/") + 1);
                base = name.slice(0, -4);
                saves = 0;
                for (j = 0; j < 3; j++) if (FS.exists(data + base + cfg.slotExt + j)) saves++;
                roms.push({name:name, base:base, path:p, size:size(p), saves:saves, sd:d === 0});
            }
        }
        roms.sort(function (a, b) {
            var x = a.name.toLowerCase(), y = b.name.toLowerCase();
            if (a.name !== b.name) {
                if (a.name === lastRom) return -1;
                if (b.name === lastRom) return 1;
            }
            return x < y ? -1 : x > y ? 1 : 0;
        });
        first = 0;
        show("list", 0);
    }
    function show(next, pos, note) {
        page = next;
        focus = pos || 0;
        message = note || "";
        last = pressed = -1;
        dirty = waitRelease = true;
        drag = null;
    }
    function ctl(cmd, arg) { return S.nativeCall(h, 0, cmd, arg || 0); }
    function flush() {
        if (h <= 0 || !capacity) return;
        var check = ctl(25);
        if (check === sum) return;
        if (S.nativeSaveFile(h, battery, capacity, data + game.base + ".srm")) sum = check;
        else message = "Falha ao salvar a memória do cartucho";
    }
    function network(on) {
        if (typeof CelerNet === "undefined" || networkPaused === !on) return;
        try {
            if (on) CelerNet.start({relay:false});
            else CelerNet.stop();
            networkPaused = !on;
        } catch (e) {}
    }
    function close() {
        if (h > 0) {
            try { S.nativeAudioStop(h); flush(); }
            finally { S.nativeFree(h); h = capacity = 0; }
        }
        network(true);
    }
    var period, fingers = 0;
    function resume() {
        network(false);
        show("game");
        layout();
        ctl(13, audio ? 1 : 0);
        stats = "";
        frames = drawn = steps = skipped = fingers = 0;
        time = lastSave = S.millis();
    }
    function openGame() {
        if (!roms.length) return;
        game = roms[focus];
        var kb = cfg.fixedKB + Math.ceil(game.size / 1024), n, path;
        message = "Carregando...";
        drawMenu();
        try {
            if (kb > 6144 || game.size < (nes ? 16 : 32768) || (nes && game.size > 1048576)) throw Error("Tamanho de ROM incompatível");
            h = S.nativeLoad(S.appDir() + "/" + cfg.blob, kb);
            if (h < 1 || ctl(0, kb) < game.size) throw Error("Memória insuficiente para este jogo");
            pcm = ctl(2);
            state = ctl(4);
            n = S.nativeLoadFile(h, ctl(1), game.path);
            if (n !== game.size || ctl(6, n) !== 1) throw Error("ROM inválida ou chip sem suporte");
            // O comando 20 e o limite de altura no NES e o offset da SRAM no SNES.
            if (!nes) {
                battery = ctl(20);
                path = data + game.base + ".srm";
                n = size(path);
                if (battery > 0 && n > 0 && (n > ctl(21) || S.nativeLoadFile(h, battery, path) !== n))
                    throw Error("Falha ao ler a memória do cartucho");
                capacity = battery > 0 ? ctl(21) : 0;
                sum = ctl(25);
                ctl(7); // No NES o LOAD ja reinicia a CPU.
            }
            period = nes ? 1000 / 60.0988 : ((ctl(22) & 1) ? 20 : 1000 / 60);
            lastRom = game.name;
            Storage.set("ultima", lastRom);
            resume();
        } catch (e) {
            if (e.celerExit || String(e).indexOf("OS_EXIT") >= 0) throw e;
            close();
            show("list", focus, e.message || "Falha ao abrir jogo");
        }
    }
    function pause() {
        S.nativeAudioStop(h);
        show("pause");
        flush();
        network(true);
        if (stats) S.print(cfg.title + " S31 " + stats);
    }
    function sound() {
        audio = !audio;
        if (page === "game") {
            ctl(13, audio ? 1 : 0);
            if (!audio) S.nativeAudioStop(h);
            deadline = 0;
        }
        Storage.set("som", audio ? "1" : "0");
        dirty = true;
    }
    function play(ts, b) {
        var old = gx, ids = 0, i, id, k, now, render, n;
        if (ts.length) padActive = false;
        else if (b) padActive = true;
        if (touch === 2 && ts.length) { pause(); return; }
        if (visible() !== !!gx) layout();
        for (i = 0; i < ts.length; i++) {
            id = 1 << ts[i].id;
            ids |= id;
            k = hit(ts[i].x, ts[i].y);
            if (k < 4096) b |= k;
            else if (old && !(fingers & id)) {
                if (k === 8192) { pause(); return; }
                sound();
            }
        }
        fingers = ids;
        if ((b & 12) === 12) { pause(); return; }
        if ((b & 192) === 192) b &= ~192;
        if ((b & 48) === 48) b &= ~48;
        if (gx) controls(b);
        now = S.millis();
        render = !deadline || (skip ? frames % skip === 0 : skipped >= 2 || now - deadline < 6);
        skipped = render ? 0 : skipped + 1;
        // Mesmo sem video, FRAME_SCREEN avanca a CPU e o audio.
        var arg = (b & 255) | (render ? 256 : 0) | ((b & 3840) << 8);
        if (S.nativeScreen(h, 0, 15, arg, gx, 0, gw, height) !== 1) {
            pause();
            message = "Falha no vídeo direto";
            return;
        }
        n = audio ? ctl(11) : 0;
        if (n > 0) S.nativeAudio(h, pcm, n);
        frames++; steps++;
        if (render) drawn++;
        now = S.millis();
        if (now - time >= 2000) {
            stats = Math.round(steps * 1000 / (now - time)) + " emu  /  " +
                    Math.round(drawn * 1000 / (now - time)) + " fps";
            steps = drawn = 0;
            time = now;
        }
        if (now - lastSave >= 10000) { flush(); lastSave = now; }
        if (!deadline || Math.abs(now - deadline) > 80) deadline = now;
        deadline += n > 0 ? n * 1000 / 88200 : period;
        S.delay(Math.max(1, Math.round(deadline - now)));
    }

    var confirmItems = ["Cancelar", "Confirmar"], ask, confirmFrom;
    function items() {
        if (page === "list") return roms;
        if (page === "pause") return pauseItems;
        if (page === "settings") return settings;
        if (page === "confirm") return confirmItems;
        return ["Slot 1", "Slot 2", "Slot 3", "Voltar"];
    }
    function value(i) {
        if (page === "settings") return [
            ["Automático", "Todos", "1 em 2", "1 em 3"][skip],
            audio ? "Ligado" : "Desligado",
            ["Original", "TV 4:3", "Esticada"][aspect],
            ["Auto", "Sempre", "Ocultos"][touch],
            hasPad ? (swap ? "Posição" : "Rótulo") : "Indisponível",
            nes ? (limit ? limits[limit] + " px" : "Máxima") : "", ""
        ][i];
        if ((page === "save" || page === "load") && i < 3)
            return slotInfo[i] ? Math.ceil(slotInfo[i] / 1024) + " KB" : "Vazio";
        return "";
    }
    function cartridge(x, y, active) {
        S.fillRoundRect(x, y, 54, 42, 5, active ? paper : muted);
        S.fillRect(x + 6, y + 39, 42, 8, active ? paper : muted);
        S.fillRect(x + 10, y + 42, 34, 5, rim);
        S.fillRect(x + 9, y + 6, 36, 23, face);
        stripes(x + 12, y + 13, 30);
        S.fillRect(x + 12, y + 33, 30, 2, light);
    }
    function row(i, y) {
        var r = roms[i], sel = i === focus, title = r.base, info;
        S.fillRoundRect(194, y, 636, 85, 12, sel ? rim : face);
        if (sel) S.fillRoundRect(194, y + 8, 6, 69, 3, red);
        cartridge(215, y + 19, sel);
        if (S.textWidth(title, 2) > 480) {
            var cut = fit(title, 480, 2).length - 3, space = title.lastIndexOf(" ", cut);
            if (space > cut / 2) cut = space;
            text(title.slice(0, cut), 290, y + 16, white);
            text(fit(title.slice(cut).trim(), 480, 2), 290, y + 41, white);
        } else text(title, 290, y + 29, white);
        info = (r.sd ? "SD" : "Local") + " / " + r.name.slice(-3).toUpperCase() + " / " +
               (r.size >= 1048576 ? (r.size / 1048576).toFixed(1).replace(".", ",") + " MB" :
               Math.ceil(r.size / 1024) + " KB") + " / " + r.saves + " de 3 slots";
        text(fit(info, 480, 1), 290, y + 68, sel ? paper : muted, 1);
        if (sel) S.fillTriangle(788, y + 29, 788, y + 57, 810, y + 43, red);
    }
    function drawMenu() {
        var list = page === "list", a = items(), n = a.length, i, y, sel;
        controls(0);
        S.fillRect(rail, 0, width - rail * 2, height, ink);
        var title = {list:"Biblioteca", pause:"Pausa", settings:"Opções", save:"Salvar estado",
                     load:"Carregar estado", confirm:"Confirmar"}[page];
        text(title, 194, 45, paper, 4);
        text(list ? n + (n === 1 ? " jogo" : " jogos") : stats, 830, 48, muted, 2, 2);
        stripes(194, 76, 636);
        if (list) {
            for (i = first; i < Math.min(first + 4, n); i++) row(i, 108 + 97 * (i - first));
            if (!n) {
                cartridge(485, 178, true);
                text("Nenhum jogo encontrado", 512, 275, paper, 4, 1);
                text(nes ? "Copie os arquivos .nes para" : "Copie os arquivos .sfc ou .smc para", 512, 328, muted, 2, 1);
                text(dirs[0] + "  ou  " + dirs[1], 512, 362, paper, 2, 1);
            }
            text("Atualizar", 194, 550, paper);
            if (n > 4) text("<    " + (1 + first / 4) + " / " + Math.ceil(n / 4) + "    >", 512, 550, paper, 2, 1);
            if (n) text("A   Jogar", 830, 550, paper, 2, 2);
        } else {
            text(fit(page === "confirm" ? ask : game.base, 626, 2), 196, 111, paper);
            for (i = 0; i < n; i++) {
                y = 136 + i * 52;
                sel = focus === i;
                S.fillRoundRect(194, y, 636, 46, 8, sel ? red : face);
                if (sel) S.fillTriangle(211, y + 15, 211, y + 31, 223, y + 23, white);
                text(a[i], 238, y + 23, sel ? white : paper);
                text(value(i), 809, y + 23, sel ? white : muted, 2, 2);
            }
            text("B   Voltar", 194, 550, paper);
            text("A   Selecionar", 830, 550, paper, 2, 2);
        }
        S.fillRect(194, 505, 636, 2, rim);
        if (navigation && list && !message) {
            text("Deslize para cima da base para navegar", 512, 578, muted, 1, 1);
        }
        if (message) {
            S.fillRoundRect(194, 520, 636, 60, 10, face);
            text(fit(message, 600, 2), 512, 550, white, 2, 1);
        }
        S.present();
        dirty = false;
    }

    function slotPath(i) { return data + game.base + cfg.slotExt + i; }
    function confirmAction(question) {
        ask = question;
        confirmFrom = page;
        show("confirm");
    }
    function back() {
        if (page === "list") page = "exit";
        else if (page === "pause") resume();
        else if (page === "confirm") show(confirmFrom, confirmFrom === "save" ? slot : backFocus);
        else show("pause", backFocus);
    }
    function change(i, delta) {
        if (i === 0) {
            skip = (skip + 4 + delta) % 4;
            Storage.set("skip", skipValues[skip]);
        } else if (i === 1) sound();
        else if (i === 2) {
            aspect = (aspect + 3 + delta) % 3;
            Storage.set("tela", String(aspect));
        } else if (i === 3) {
            touch = (touch + 3 + delta) % 3;
            Storage.set("toque", String(touch));
            if (touch === 2) message = "Toque na tela para pausar";
        } else if (i === 4) {
            if (!hasPad) { message = "Requer a versão com gamepad"; return; }
            swap = !swap;
            Storage.set("padpos", swap ? "1" : "0");
        } else if (nes && i === 5) {
            limit = (limit + limits.length + delta) % limits.length;
            Storage.set("nesHeight", limits[limit]);
        } else back();
    }
    function save() {
        var n = ctl(9), ok = n > 0 && S.nativeSaveFile(h, state, n, slotPath(slot));
        show("pause", 0, ok ? "Estado salvo no slot " + (slot + 1) : "Falha ao salvar estado");
    }
    function select(i) {
        var j, n;
        if (page === "list") { openGame(); return; }
        if (page === "settings") { change(i, 1); return; }
        if (page === "pause") {
            backFocus = i;
            if (i === 0) resume();
            else if (i === 1 || i === 2) {
                for (j = 0; j < 3; j++) slotInfo[j] = size(slotPath(j));
                show(i === 1 ? "save" : "load");
            } else if (i === 3) show("settings");
            else if (i === 4) confirmAction("Reiniciar o jogo e perder o progresso não salvo?");
            else if (i === 5) { close(); scan(); }
            else confirmAction("Sair do emulador?");
            return;
        }
        if (page === "confirm") {
            if (!i) back();
            else if (confirmFrom === "save") save();
            else if (backFocus === 4) { ctl(7); resume(); }
            else page = "exit";
            return;
        }
        if (i === 3) { back(); return; }
        slot = i;
        if (page === "save") {
            if (slotInfo[i]) confirmAction("Substituir o estado do slot " + (i + 1) + "?");
            else save();
        } else if (!slotInfo[i]) message = "Slot vazio";
        else {
            n = slotInfo[i] <= ctl(5) ? S.nativeLoadFile(h, state, slotPath(i)) : 0;
            if (n === slotInfo[i] && ctl(10, n) === 1) show("pause", 0, "Estado carregado");
            else message = "Estado inválido para este jogo";
        }
    }

    // Os indices de linha sao >= 0. Os demais alvos usam a mascara negada.
    function target(x, y) {
        if (x < rail || x >= width - rail) return -hit(x, y) || -16384;
        if (y >= 510) {
            if (message) return -16384;
            if (x < 360) return page === "list" ? -4 : (nes ? -2 : -1);
            if (x > 664) return -256;
            if (page === "list" && roms.length > 4) return x < 512 ? -64 : -128;
        }
        var i = page === "list" ? Math.floor((y - 108) / 97) : Math.floor((y - 136) / 52);
        if (i < 0 || (page === "list" && i > 3)) return -16384;
        if (page === "list") i += first;
        return i < items().length ? i : -16384;
    }
    function action(b) {
        var len = items().length, delta = (b & (64 | 1024)) ? -1 : 1;
        message = "";
        dirty = true;
        if (b & (8192 | (nes ? 2 : 1))) back();
        else if (b & 4096) sound();
        else if (b & (8 | 256 | (nes ? 1 : 0))) select(focus);
        else if ((b & 4) && page === "list") scan();
        else if (b & 48) focus += b & 16 ? -1 : 1;
        else if (b & (192 | 3072)) {
            if (page === "settings" && focus < settings.length - 1) change(focus, delta);
            else if (page === "list") focus += delta * 4;
        }
        if (waitRelease || !len) return;
        focus = Math.max(0, Math.min(len - 1, focus));
        if (page === "list") first = focus - focus % 4;
    }
    function menu(ts, b) {
        var now = S.millis(), t = ts[0], edge = b & ~prevPad;
        if (t) {
            padActive = false;
            if (!drag) {
                pressed = target(t.x, t.y);
                drag = {x:t.x, y:t.y, swipe:0};
                if (pressed >= 0 && pressed !== focus) {
                    focus = pressed;
                    dirty = true;
                }
            } else if (Math.abs(t.y - drag.y) > 48 || Math.abs(t.x - drag.x) > 60) {
                drag.swipe = Math.abs(t.y - drag.y) > 48 ? (t.y < drag.y ? 128 : 64) :
                             (t.x < drag.x ? 128 : 64);
            } else if (target(t.x, t.y) !== pressed) pressed = -16384;
        } else if (drag) {
            if (drag.swipe) { if (page === "list") action(drag.swipe); }
            else action(pressed >= 0 ? 256 : -pressed);
            drag = null;
        } else if (b) {
            padActive = true;
            if (edge) { repeat = now + 400; action(edge); }
            else if ((b & 240) && now >= repeat) { repeat = now + 140; action(b & 240); }
        }
    }
    function run() {
        var info = S.getInfo(), ts, b;
        navigation = !!info.navigationBarHeight;
        if (!info.hasNative || info.board !== "guition-s31" || !S.setNativeCanvas(true) ||
            S.screenWidth() !== width || S.screenHeight() !== height)
            throw Error("Requer Guition S31 com CLRN");
        S.keepAwake(true);
        data = FS.appData();
        if (!FS.exists(data)) FS.mkdir(data);
        lastRom = Storage.get("ultima") || "";
        skip = skipValues.indexOf(Storage.get("skip"));
        if (skip < 0) skip = nes ? 1 : 0;
        touch = Math.max(0, ["0", "1", "2"].indexOf(Storage.get("toque")));
        aspect = Math.max(0, ["0", "1", "2"].indexOf(Storage.get("tela")));
        audio = Storage.get("som") !== "0";
        swap = Storage.get("padpos") === "1";
        if (nes) limit = Math.max(0, limits.indexOf(Storage.get("nesHeight")));
        scan();
        while (page !== "exit") {
            ts = S.getTouches();
            b = buttonMask(pad());
            if (waitRelease && !ts.length && !b) waitRelease = false;
            if (page === "game") {
                // START ainda pressionado ao abrir a ROM nao chega ao jogo.
                if (waitRelease) play([], 0);
                else play(ts, b);
                continue;
            }
            if (!waitRelease) menu(ts, b);
            prevPad = b;
            if (page !== "game" && page !== "exit" && dirty) drawMenu();
            S.delay(24);
        }
    }
    try { run(); }
    finally {
        try { close(); }
        finally { S.keepAwake(false); }
    }
    S.exitApp();
}
// Perfil SNES. O builder inclui common/s31_ui.js antes desta chamada.
runS31(System, {
    console: "SNES", title: "SNES", folder: "/snes", extension: /\.(sfc|smc)$/i,
    blob: "snes_core_s31.bin", fixedKB: 824, nativeWidth: 686, slotExt: ".ss"
});
