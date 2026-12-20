// CelerOS S31. O modulo de video usa o servico de arena da imagem de bancada.
(function (S) {
    var scratchKB = 874, h = 0, paused = false, latch = false, t, frames = 0, fps = 0;
    var deadline, catchUp, wasPaused, aimOnly = false, recovered = 0;
    var info = S.getInfo(), start, now, n, i, p, x, y, key, pause, mem, state, score;
    var menu = true, map = 0, gun = 0, team = 0, audio = false, options, play, last, bytes;
    var stepMs = 0, mixMs = 0, sendMs = 0, screenMs = 0, mark, pendingMs, chunk;
    var mode = 0, progress, teams = 0, page = 0, held = false, kit, extra, world, bodies;
    var hotDown = 0, hotNow, hot;
    var dragging = false, finger, cancelDrag;
    var previousTouches, throwFinger = null, recallFinger = null, throwFlags = 0, safeAim = null;
    var pcAvailable = false, pc = false;
    var testAvailable = false, recall = false, test = false, testGun = 0, refill = 0;
    function nextMode() {
        if (!mode && !pc && !test && testAvailable) test = true;
        else if (!mode && !pc && pcAvailable) {
            test = false;
            pc = true;
        } else {
            pc = false;
            mode = (mode + 1) % 3;
        }
    }
    function changeSize(delta) {
        if (test) refill = 1 - refill;
        else teams = (teams + delta) % 6;
    }
    function weapon(delta) {
        pc = false;
        if (test) testGun = (testGun + delta) % 29;
        else gun = (gun + delta) % 29;
    }
    // As acoes seguem o mapa do PC. Os botoes BT usam o contrato do InputBus.
    var LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, SHOOT = 16, RELOAD = 32, RUN = 64, USE = 128;
    var BOMB = 256, SECOND = 1 << 27, RELATIVE = 2048, DASH = 4096, WALK = 8192;
    var FORCE = 16384, PED = 32768, INTERFERENCE = 65536, FLASH = 131072;
    var SCORE = 1 << 20, DROP = 1 << 21, THROW = 1 << 22;
    var A = 1, B = 2, X = 4, Y = 8, LB = 16, RB = 32, LT = 64, RT = 128;
    var SELECT = 256, START = 512, LS = 2048, RS = 4096;
    var hid = typeof Input !== "undefined";
    var down = {}, press = {}, mods = 0;
    var emptyPad = {buttons:0, dpad:0, lx:0, ly:0, rx:0, ry:0};
    var pad = emptyPad, buttons = 0, firstPoll = true, tapped, nav, prevNav = 0, mouse = {}, mousePos = 0, mouseDown = 0;
    var movedMouse = false, mouseClick, pointer = 0, oldPointer = 0, guide = false;
    var dashState, dashLogged = false;
    var quiet = false, quietHeld = false, quietNow, flags, focus = -1, opening, close, ui;
    // Quatro ajustes de toque e os usos HID na ordem das abas de partida.
    var defaults = [0,1,1,0, 26,22,4,7,44,8,21,6, 5,12,43,20,10,11,23,13,
                    29,27,25,17,18,19, 30,31,32,33,34,35,36,37,38,39];
    var offsets = [0,4,12,20,26,36], choices = [2,3,3,2], prefs = defaults, draft = null;
    var tab = 0, row = 0, waiting = false, rawKey = 0, settingError = 0, remap = {};
    var deadZone, runZone;
    function assignable(k) {
        return (k >= 4 && k <= 39) || k === 43 || k === 44 || (k >= 59 && k <= 69);
    }
    function readPrefs() {
        if (typeof Storage === "undefined") return defaults;
        var str = Storage.get("controls1", ""), values, seen = {}, j, k;
        if (!str || str.length > 108) return defaults;
        values = str.split(",");
        if (values.length !== defaults.length) return defaults;
        for (j = 0; j < values.length; j++) {
            k = values[j] | 0;
            if (String(k) !== values[j]) return defaults;
            if (j < 4) {
                if (k < 0 || k >= choices[j]) return defaults;
            } else {
                if (!assignable(k) || seen[k]) return defaults;
                seen[k] = true;
            }
            values[j] = k;
        }
        return values;
    }
    function applyPrefs(values) {
        var j;
        prefs = values;
        deadZone = 6 + 4 * prefs[1];
        runZone = 20 + 6 * prefs[2];
        remap = {};
        if (hid) for (j = 4; j < defaults.length; j++) remap[prefs[j]] = defaults[j];
    }
    function settingsView() {
        var j, status = 0;
        if (draft) {
            for (j = offsets[tab]; j < offsets[tab + 1]; j++)
                S.nativeCall(h, 0, -29, (j - offsets[tab]) | (draft[j] << 8));
            status = 1 | (hid ? 2 : 0) | (tab << 2) | (row << 5) | (waiting ? 512 : 0) |
                (settingError << 10) | (draft.join(",") !== prefs.join(",") ? 4096 : 0);
        }
        S.nativeCall(h, 0, -28, status);
    }
    function settings() {
        var click = !latch && p.length === 1, px = click ? p[0].x >> 1 : -1, py = click ? p[0].y >> 1 : -1;
        var j, hit, index, value, span = offsets[tab + 1] - offsets[tab];
        if (!draft) {
            if (!press[59] && !(tapped & LS) && !(px >= 230 && px < 326 && py >= 29 && py < 58))
                return false;
            draft = prefs.slice();
            settingError = row = tab = 0;
            waiting = false;
        } else if (close || (px >= 392 && px < 490 && py >= 29 && py < 58)) {
            if (waiting) waiting = false;
            else draft = null;
            settingError = 0;
        } else if (waiting) {
            if (!rawKey && !click) return true;
            if (click) waiting = false;
            else if (assignable(rawKey)) {
                index = offsets[tab] + row;
                for (j = 4; j < draft.length; j++) if (draft[j] === rawKey) draft[j] = draft[index];
                draft[index] = rawKey;
                waiting = false;
            }
            settingError = waiting ? 2 : 0;
        } else if ((press[40] && (mods & 17)) || (tapped & START) ||
                   (py >= 258 && py < 288 && px >= 346 && px < 490)) {
            value = draft.join(",");
            if (value === prefs.join(",") || (typeof Storage !== "undefined" && Storage.set("controls1", value))) {
                applyPrefs(draft);
                draft = null;
            } else settingError = 1;
        } else if ((py >= 258 && py < 288 && px >= 22 && px < 167) || (tapped & X) || press[76]) {
            for (j = 0; j < (hid ? defaults.length : 4); j++) draft[j] = defaults[j];
            settingError = 0;
        } else if (hid && ((py >= 67 && py < 93 && px >= 22 && px < 492) ||
                (tapped & (LB | RB)) || press[75] || press[78])) {
            tab = py >= 67 && py < 93 && px >= 22 && px < 492 ? Math.floor((px - 22) / 94) :
                (tab + ((tapped & LB) || press[75] ? 4 : 1)) % 5;
            settingError = row = 0;
        } else if (nav) {
            row = (row + ((nav & 6) ? 1 : -1) * (tab && (nav & 5) ? 2 : 1) + span) % span;
        } else {
            if (px >= 22 && px < 490 && py >= 105 && py < 235) {
                hit = tab ? 2 * Math.floor((py - 105) / 26) + (px >= 258 ? 1 : 0) : Math.floor((py - 105) / 33);
                if (hit >= span) return true;
                row = hit;
            } else if (!press[40] && !(tapped & A)) return true;
            settingError = 0;
            if (tab) waiting = true;
            else draft[row] = (draft[row] + 1) % choices[row];
        }
        settingsView();
        return true;
    }
    function point(px, py) { return Math.max(1, px) | (py << 9); }
    function touching(points, id) {
        for (var j = 0; j < points.length; j++) if (points[j].id === id) return true;
        return false;
    }
    // Capture o tipo no primeiro toque. Soltar o mesmo dedo libera a granada
    // mesmo se a ordem dos dedos ou o conteudo da mochila mudar.
    function throwing() {
        var j, px, py;
        if (safeAim !== null && !touching(p, safeAim)) safeAim = null;
        if (throwFinger !== null && !touching(p, throwFinger)) {
            throwFinger = null;
            throwFlags = 0;
        }
        if (throwFinger !== null || mode || held || ui || page || pause) return;
        for (j = 0; j < p.length; j++) {
            px = p[j].x >> 1;
            py = p[j].y >> 1;
            if (px >= 112 && px < 176 && py >= 80 && py < 132 &&
                    !touching(previousTouches, p[j].id)) {
                throwFinger = p[j].id;
                throwFlags = S.nativeCall(h, 0, -31, point(px, py));
                break;
            }
        }
    }
    function touch(px, py) { return S.nativeCall(h, 0, -11, point(px, py)); }
    function cursor(value) {
        if (value !== oldPointer) {
            S.nativeCall(h, 0, -20, value);
            oldPointer = value;
        }
    }
    function equipHot(current, previous) {
        var fresh = current & ~previous, first = 0, second = 0;
        if (!fresh) return;
        while (!(fresh & (1 << second))) second++;
        current &= ~(1 << second);
        if (current) {
            while (!(current & (1 << first))) first++;
            // Com duas teclas novas no mesmo quadro, priorize a de menor numero.
            S.nativeCall(h, 0, -18, 228 + ((previous & current) ?
                first * 10 + second : second * 10 + first));
        } else S.nativeCall(h, 0, -18, second);
    }
    // BEGIN_HID
    function devices() {
        var e, a, j, next, axis, click, code;
        rawKey = 0;
        nav = tapped = mouseClick = 0;
        movedMouse = false;
        if (!hid) return;
        press = {};
        for (j = 0; j < 32 && (e = Input.poll()); j++) {
            code = !menu && assignable(e.key) ? remap[e.key] : e.key;
            mods = e.mods;
            if (!code) continue;
            if (e.down && !down[code]) {
                press[code] = true;
                if (!rawKey) rawKey = e.key;
            }
            down[code] = e.down;
        }
        a = Input.padState();
        if (!a.seq) a = emptyPad;
        // A que abriu o app no launcher nao inicia uma partida sozinha.
        tapped = firstPoll ? 0 : a.buttons & ~buttons;
        buttons = a.buttons;
        axis = a.dpad;
        if (menu || page) {
            if (a.lx < -70) axis |= 8;
            if (a.lx > 70) axis |= 2;
            if (a.ly < -70) axis |= 1;
            if (a.ly > 70) axis |= 4;
        }
        nav = axis & ~prevNav;
        prevNav = axis;
        pad = a;
        if (press[82]) nav |= 1;
        if (press[79]) nav |= 2;
        if (press[81]) nav |= 4;
        if (press[80]) nav |= 8;
        // O driver injeta R2 como toque 0xfe. Leia cada clique so uma vez.
        mouse = Input.pointer();
        next = point(Math.round(mouse.x * 511 / 239), Math.round(mouse.y * 299 / 319));
        click = mouse.buttons;
        if (!mousePos) mousePos = next;
        if (buttons || axis || a.rx * a.rx + a.ry * a.ry > 625) {
            click = 0;
            pointer = 0;
        } else if (next !== mousePos || click) {
            movedMouse = true;
            pointer = next;
        }
        mousePos = next;
        mouseClick = firstPoll ? 0 : click & ~mouseDown;
        firstPoll = false;
        mouseDown = click;
        for (j = p.length - 1; j >= 0; j--) if (p[j].id === 254) p.splice(j, 1);
        if (!p.length && (menu || page || paused) &&
                ((mouseClick & 1) || (dragging && finger === -1 && (mouseDown & 1))))
            p.push({x: (next & 511) * 2, y: (next >> 9) * 2, id: -1});
    }
    function desktop() {
        var dx = pad.lx, dy = pad.ly, power = dx * dx + dy * dy, length, range, slot;
        if (down[4] || press[4]) key |= LEFT;
        if (down[7] || press[7]) key |= RIGHT;
        if (down[26] || press[26]) key |= UP;
        if (down[22] || press[22]) key |= DOWN;
        if (power > 625) {
            if (Math.abs(dx) > Math.abs(dy) * 0.414) key |= dx < 0 ? LEFT : RIGHT;
            if (Math.abs(dy) > Math.abs(dx) * 0.414) key |= dy < 0 ? UP : DOWN;
            if (power > 10404) key |= RUN;
        }
        if (mods & 34) key |= RUN;
        if (quiet || (buttons & LS) || (mods & 17)) {
            flags |= WALK;
            key &= ~RUN;
        }
        if ((buttons & B) || down[44] || press[44]) flags |= DASH;
        if ((buttons & A) || down[8] || press[8]) key |= USE;
        if ((buttons & X) || down[21] || press[21]) key |= RELOAD;
        if ((pad.dpad & 1) || down[6] || press[6]) key |= BOMB;
        if ((buttons & RT) || (mouseDown & 1)) key |= SHOOT;
        if ((buttons & LT) || (mouseDown & 2)) key |= SECOND;
        if ((buttons & RB) || down[43] || press[43]) flags |= SCORE;
        if (!mode && ((nav & 4) || press[10])) flags |= DROP;
        if (down[13] || press[13]) flags |= INTERFERENCE;
        if (mouseDown & 4) flags |= FORCE;
        if (mouseDown & 8) flags |= PED;
        if (mouseDown & 16) flags |= FLASH;
        if (mode && (nav & 4)) touch(365, 277);
        if (press[23]) flags |= THROW;
        slot = -1;
        if (tapped & Y || press[20]) slot = 10;
        if (tapped & RS || press[11]) slot = 11;
        if (nav & 2) slot = 18;
        if (nav & 8) slot = 19;
        if (press[29]) slot = 12;
        if (press[27]) slot = 13;
        if (press[25]) slot = 14;
        if (press[17]) slot = 15;
        if (press[18]) slot = 16;
        if (press[19]) slot = 17;
        var numbers = 0, prior = 0;
        for (i = 30; i < 40; i++) {
            if (down[i] || press[i]) numbers |= 1 << (i - 30);
            if (down[i] && !press[i]) prior |= 1 << (i - 30);
        }
        if (numbers & ~prior) equipHot(numbers, prior);
        else if (slot >= 0) S.nativeCall(h, 0, -18, slot);
        if (!(key & (511 << 9))) {
            dx = pad.rx;
            dy = pad.ry;
            power = dx * dx + dy * dy;
            if (power > 625) {
                length = Math.sqrt(power);
                range = (18 + (Math.min(127, length) - 25) * 1.35) / length;
                key |= point(256 + Math.round(dx * range), 256 + Math.round(dy * range)) << 9;
                flags |= RELATIVE;
            } else if (movedMouse) key |= mousePos << 9;
        }
    }
    function navigate() {
        var cols = page === 7 ? 2 : 3, size = page === 7 ? 6 : 12, index, pos;
        if ((page === 5 || page === 6) && ((tapped & X) || press[43])) {
            page = touch(300, 74);
            focus = 0;
            return;
        }
        if ((page === 5 || page === 6) && ((tapped & Y) || press[20])) {
            page = touch(370, 74);
            return;
        }
        if (movedMouse) focus = -1;
        if (!mode && !test && (tapped & (LB | RB) || press[75] || press[78])) {
            index = page >= 5 ? (page === 7 ? 4 : 5) : page - 1;
            index = (index + ((tapped & LB) || press[75] ? 5 : 1)) % 6;
            page = touch(55 + 80 * index, 105);
            focus = 0;
            cols = page === 7 ? 2 : 3;
            size = page === 7 ? 6 : 12;
        }
        if (nav || (tapped & A) || press[40]) {
            if (focus < 0) focus = 0;
            if (nav & 1) focus -= cols;
            if (nav & 4) focus += cols;
            if (nav & 2) focus++;
            if (nav & 8) focus--;
            focus = (focus + size) % size;
        }
        if (focus < 0) return;
        pos = point(29 + (focus % cols) * (480 / cols), 137 + Math.floor(focus / cols) * (cols === 2 ? 44 : 35));
        pointer = pos;
        if (tapped & A || press[40]) page = S.nativeCall(h, 0, -11, pos);
    }
    // END_HID
    function screen() {
        if (S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600) !== 1) throw Error("Falha no painel");
    }
    try {
        if (info.board !== "guition-s31" || !info.hasNative || !S.setNativeCanvas(true) ||
            S.screenWidth() !== 1024 || S.screenHeight() !== 600)
            throw Error("Requer S31 com CelerOS HyperCore");
        S.keepAwake(true);
        S.fillScreen(0x0863);
        S.setTextColor(0xffff);
        S.drawString("Hypersomnia", 58, 110, 3);
        S.drawString("Carregando menu", 58, 164, 2);
        S.present();
        h = S.nativeLoad(S.appDir() + "/core.bin", scratchKB);
        if (h < 1) throw Error("Falha ao carregar o vídeo nativo");
        if (!S.nativeCall(h, 0, -5, scratchKB)) throw Error("Falta o firmware CelerOS HyperCore");
        pc = pcAvailable = S.nativeCall(h, 0, -24, 0) === 15;
        testAvailable = pcAvailable && S.nativeCall(h, 0, -32, 0) === 25;
        recall = testAvailable && S.nativeCall(h, 0, -33, 0) === 27;
        applyPrefs(readPrefs());
        while (true) {
            start = S.millis();
            previousTouches = p;
            p = S.getTouches();
            devices();
            opening = false;
            close = press[41] || (tapped & B);
            if (menu && !guide && settings()) {
                latch = p.length > 0;
                cursor(pointer);
                screen();
                S.delay(48);
                continue;
            }
            if (menu && (guide || press[58] || (tapped & SELECT) || (p.length && !latch &&
                    p[0].x >= 678 && p[0].x < 870 && p[0].y >= 58 && p[0].y < 116))) {
                if (!guide) guide = true;
                else if (close || press[58] || (tapped & (SELECT | A)) || (p.length && !latch)) guide = false;
                latch = p.length > 0;
                cursor(pointer | (guide ? (hid ? 1 : 3) << 18 : 0));
                screen();
                S.delay(48);
                continue;
            }
            if (menu) {
                if (close) break;
                if (nav & 2) map = (map + 1) % 3;
                if (nav & 8) map = (map + 2) % 3;
                if ((tapped & Y) || press[16]) nextMode();
                if ((tapped & X) || press[9]) team = 1 - team;
                if (nav & 1) changeSize(1);
                if (nav & 4) changeSize(5);
                if (!mode && ((tapped & LB) || press[75])) weapon(28);
                if (!mode && ((tapped & RB) || press[78])) weapon(1);
                if (info.hasAudio && ((tapped & RS) || press[18])) audio = !audio;
                play = (tapped & (A | START)) || press[40];
                if (p.length && !latch) {
                    x = p[0].x >> 1;
                    y = p[0].y >> 1;
                    if (x >= 451 && y >= 29 && y < 60) break;
                    if (y >= 70 && y < 190 && x >= 16 && x < 496) map = Math.floor((x - 16) / 160);
                    if (y >= 195 && y < 248) {
                        if (x < 170) team = 1 - team;
                        else if (x < 398 && !mode) weapon(x < 249 ? 28 : 1);
                        else if (x >= 398 && info.hasAudio) audio = !audio;
                    }
                    if (x >= 16 && x < 218 && y >= 250) nextMode();
                    if (x >= 218 && x < 328 && y >= 250) changeSize(1);
                    play = x >= 328 && y >= 250;
                }
                latch = p.length > 0;
                options = map | (team << 2) | ((test ? testGun : pc ? 0 : gun) << 3) | (audio ? 256 : 0) |
                    ((test ? refill : teams) << 9) | ((test ? 4 : pc ? 3 : mode) << 12);
                if (!play) {
                    cursor(pointer);
                    S.nativeCall(h, 0, -7, options);
                    screen();
                    S.delay(48);
                    continue;
                }
                mem = S.nativeCall(h, 0, -1, options);
                if (!mem) throw Error("Verifique a memória e /sd/hypercore");
                S.print("HyperCore " + (test ? "test_mode" : "arena_mode") + " runtime=" + mem + " mapa=" + map + " arma=" + ((options >>> 3) & 31) + " equipe=" + team + " modo=" + (options >>> 12));
                t = deadline = S.millis();
                start = t;
                last = t - 33;
                menu = paused = quietHeld = false;
                aimOnly = !!prefs[0];
                quiet = !!prefs[3];
                down = {};
                mods = 0;
                hotDown = 0;
                throwFinger = recallFinger = safeAim = null;
                throwFlags = 0;
                oldPointer = 0;
                opening = true;
                focus = -1;
                page = fps = frames = recovered = 0;
                stepMs = mixMs = sendMs = screenMs = 0;
                held = true;
            }
            key = 0;
            pause = false;
            flags = 0;
            quietNow = false;
            ui = opening || paused || page;
            // Capture o dedo ate soltar. Cruzar a barra superior nao sai da partida.
            if (dragging) {
                cancelDrag = close || press[5] || press[12] || (tapped & (SELECT | START)) ||
                    p.length > 1 || (p.length && p[0].id !== finger);
                if (cancelDrag || !p.length) {
                    page = S.nativeCall(h, 0, -27, cancelDrag ? 1 : 0);
                    dragging = false;
                } else S.nativeCall(h, 0, -26, point(p[0].x >> 1, p[0].y >> 1));
            } else if (!opening) {
                if (page && !paused) {
                    if (close || press[5] || press[12] || (tapped & (SELECT | START))) page = touch(460, 74);
                    else navigate();
                } else if ((tapped & START) || press[41]) pause = true;
                else if (paused && ((tapped & B) || press[40])) menu = true;
                else if (!paused && ((tapped & LB) || press[12] || (!mode && !test && ((tapped & SELECT) || press[5])))) {
                    page = (tapped & LB) || press[12] ? touch(150, 278) : touch(60, 130);
                    ui = true;
                    focus = 0;
                    if (page) pointer = point(29, 137);
                }
            }
            if (!p.length) held = false;
            if (recallFinger !== null && !touching(p, recallFinger)) recallFinger = null;
            throwing();
            if ((page === 5 || page === 6) && p.length > 1) held = true;
            hotNow = 0;
            for (i = 0; i < p.length; i++) {
                if (p[i].id === throwFinger || p[i].id === recallFinger) continue;
                x = p[i].x >> 1;
                y = p[i].y >> 1;
                if (y < 29) continue;
                if (held || (ui && !paused && !page)) continue;
                if (x >= 451 && y < 60) menu = true;
                else if (x >= 380 && y < 60) pause = true;
                else if (!paused && (page || (mode && x >= 225 && x < 413 && y >= 264) ||
                        (test && x >= 225 && x < 319 && y >= 264) ||
                        (!mode && !test && x >= 414 && y >= 60 && y < 128) || (!mode && !test && x < 110 && y >= 116 && y < 150) ||
                        (x >= 108 && x < 225 && y >= 264))) {
                    if ((page === 5 || page === 6) && S.nativeCall(h, 0, -25, point(x, y))) {
                        dragging = true;
                        finger = p[i].id;
                    } else page = touch(x, y);
                    ui = true;
                    focus = -1;
                    held = true;
                    key = 0;
                    break;
                } else if (!paused && y >= 238 && y < 263 && x >= 106 && x < 406 &&
                        (hot = S.nativeCall(h, 0, -23, x))) {
                    hotNow |= 1 << (hot - 1);
                } else if (!paused && x >= 332 && x < 410 && y >= 60 && y < 84) {
                    aimOnly = !aimOnly;
                    held = true;
                    key = 0;
                    break;
                } else if (recall && !paused && x >= 112 && x < 188 && y >= 152 && y < 180) {
                    if (!touching(previousTouches, p[i].id)) {
                        recallFinger = p[i].id;
                        S.nativeCall(h, 0, -18, 10);
                    }
                } else if (x >= 112 && x < 188 && y >= 183 && y < 207) {
                    quietNow = true;
                    if (!quietHeld && !paused) quiet = !quiet;
                } else if (x >= 112 && x < 188 && y >= 207 && y < 235) flags |= DASH;
                else if (x >= 414 && y >= 148 && y < 179) key |= 1 << 27;
                else if (x < 111 && y > 171) {
                    key |= x < 53 - deadZone ? 1 : x > 53 + deadZone ? 2 : 0;
                    key |= y < 229 - deadZone ? 4 : y > 229 + deadZone ? 8 : 0;
                    if (Math.abs(x - 53) > runZone || Math.abs(y - 229) > runZone) key |= 64;
                } else if (y >= 264 && x >= 225) {
                    key |= x >= 413 ? 32 : x >= 319 ? 128 : 256;
                } else if (x >= 414 && y >= 178) key |= 16;
                else if (y >= 60 && !(key & (511 << 9))) {
                    if (throwFlags) safeAim = p[i].id;
                    key |= (aimOnly || safeAim === p[i].id ? 0 : 16) | (Math.max(1, x) << 9) | (y << 18);
                }
            }
            if (menu) {
                if (audio) S.nativeAudioStop(h);
                S.nativeCall(h, 0, -8, 0);
                page = 0;
                down = {};
                mods = 0;
                latch = true;
                continue;
            }
            quietHeld = quietNow;
            if (!ui && !page && !held && !pause) desktop();
            else flags = 0;
            if (throwFlags && !paused && !pause) flags |= throwFlags;
            if (!ui && !page && !paused && !pause) equipHot(hotNow, hotDown);
            hotDown = hotNow;
            wasPaused = paused;
            if (pause && !latch && frames + fps > 0) paused = !paused;
            if (paused !== wasPaused) {
                down = {};
                mods = 0;
            }
            cursor(page || paused ? pointer : 0);
            latch = pause;
            if (paused || wasPaused) deadline = start;
            catchUp = !paused && start - deadline >= 34;
            deadline = Math.max(deadline, start - 66) + (catchUp ? 2 : 1) * 1000 / 30;
            if (!S.nativeCall(h, 0, fps | flags | (catchUp ? 256 : 0) | 512 | (aimOnly ? 1024 : 0), paused ? (1 << 31) : key)) throw Error("Falha no passo da arena");
            mark = S.millis();
            stepMs += mark - start;
            if (audio) {
                if (paused && !wasPaused) S.nativeAudioStop(h);
                // Reutilize o mesmo bloco de PCM. Uma pausa nao gera atraso acumulado.
                pendingMs = paused ? 0 : wasPaused ? 33 : Math.min(120, Math.max(1, start - last));
                while (audio && pendingMs > 0) {
                    chunk = Math.min(60, pendingMs);
                    pendingMs -= chunk;
                    bytes = S.nativeCall(h, 0, -9, chunk);
                    mixMs += S.millis() - mark;
                    mark = S.millis();
                    if (!S.nativeAudio(h, 0, bytes)) {
                        S.print("HyperCore saida de som indisponivel");
                        S.nativeAudioStop(h);
                        S.nativeCall(h, 0, -22, 0);
                        audio = false;
                    }
                    sendMs += S.millis() - mark;
                    mark = S.millis();
                }
                last = start;
            }
            mark = S.millis();
            screen();
            now = S.millis();
            screenMs += now - mark;
            // O CelerOS apresenta o painel e atende servicos durante delay.
            // A CPU1 pode estar concluindo o segundo passo. Na recuperacao,
            // ceda apenas um tick antes de recolher os resultados em ordem.
            if (!paused) S.delay(catchUp ? 1 : Math.max(1, Math.ceil(deadline - now)));
            mark = S.millis();
            if (!S.nativeCall(h, 0, -15, 0)) throw Error("Falha ao concluir o passo");
            stepMs += S.millis() - mark;
            if (catchUp) recovered++;
            if (!paused && (flags & DASH)) {
                if (!dashLogged) {
                    dashState = S.nativeCall(h, 0, -19, 0);
                    if (dashState & 65535) {
                        S.print("HyperCore impulso recarga=" + (dashState & 65535) + " cp=" + ((dashState >>> 16) & 255));
                        dashLogged = true;
                    }
                }
            } else dashLogged = false;
            frames++;
            now = S.millis();
            if (now - t >= 3000) {
                fps = Math.round(1000 * frames / (now - t));
                bodies = S.nativeCall(h, 0, -17, 0);
                world = S.nativeCall(h, 0, -16, 0);
                S.print("HyperCore ms espera=" + Math.round(stepMs / frames) + " mixer=" + Math.round(mixMs / frames) + " audio=" + Math.round(sendMs / frames) + " tela=" + Math.round(screenMs / frames) +
                    " soltos=" + (world & 255) + " pegar=" + (((world >>> 8) & 255) - 1) + " pavio=" + (world >>> 16) +
                    " moveis=" + (bodies & 255) + " deslocados=" + (bodies >>> 8) + " duplos=" + recovered);
                stepMs = mixMs = sendMs = screenMs = 0;
                frames = recovered = 0;
                t = now;
                state = S.nativeCall(h, 0, -4, 0);
                n = S.nativeCall(h, 0, -3, 0);
                score = S.nativeCall(h, 0, -6, 0);
                progress = S.nativeCall(h, 0, -14, 0);
                extra = S.nativeCall(h, 0, -13, 0);
                kit = S.nativeCall(h, 0, -12, 0);
                S.print("HyperCore fps=" + fps + " passos=" + n + " personagens=" + (state >>> 24) +
                    " x=" + (state & 65535) + " mun=" + ((state >>> 16) & 255) + " rodada=" + (1 + (score >>> 16)) +
                    " placar=" + ((score >>> 8) & 255) + "-" + (score & 255) + " sons=" + S.nativeCall(h, 0, -10, 0) +
                    " saldo=" + (kit >>> 8) + " item=" + ((kit & 255) - 1) +
                    " energia=" + (extra >>> 16) + " mao2=" + (((extra >>> 8) & 255) - 1) + " mun2=" + (extra & 255) +
                    " nivel=" + (progress & 255) + " lider=" + ((progress >>> 8) & 255) + " retorno=" + (progress >>> 16));
            }
            if (paused) S.delay(75);
        }
    } catch (e) {
        if (e === "OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("HyperCore " + e);
        S.fillScreen(0x1084);
        S.setTextColor(0xffff);
        S.drawString(String(e.message || e), 24, 100, 2);
        S.present();
        System.delay(3000);
    } finally {
        if (h > 0) {
            if (audio) S.nativeAudioStop(h);
            S.nativeFree(h);
        }
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
