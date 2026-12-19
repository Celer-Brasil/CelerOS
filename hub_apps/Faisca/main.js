// Faisca na Guition. So entrada, controles laterais e ritmo no JS.
(function (S) {
    var h = 0, last = -1, audio = true, soundHeld = false;
    var ink = 0x10e6, face = 0x1949, rim = 0x4229, paper = 0xef5b, red = 0xfd03;
    function label(s, x, y, c, f) {
        S.setTextColor(c);
        S.drawString(s, x - (S.textWidth(s, f) >> 1), y - (S.fontHeight(f) >> 1), f);
    }
    function pill(x, s, down) {
        S.fillRoundRect(x - 62, 108, 124, 49, 22, ink);
        S.fillRoundRect(x - 58, down ? 114 : 110, 116, 40, 20, down ? red : rim);
        label(s, x, down ? 134 : 130, paper, 2);
    }
    function key(x, y, s, pressed) {
        S.fillSmoothCircle(x, y + 4, 48, ink);
        S.fillSmoothCircle(x, y, 46, rim);
        S.fillSmoothCircle(x, y, 42, 0xb246);
        S.fillSmoothCircle(x, y + (pressed ? 2 : -4), 40, pressed ? 0xfaa4 : red);
        label(s, x, y + (pressed ? 2 : -4), 0xffff, 4);
    }
    function controls(b) {
        var diff = last ^ b, i;
        if (last < 0) {
            S.fillScreen(ink);
            for (i = 0; i < 2; i++) {
                var x = i * 832;
                S.fillRect(x, 0, 192, 600, face);
                S.fillRect(x + (i ? 0 : 184), 0, 8, 600, ink);
                S.fillRect(x + 29, 78, 134, 3, red);
                S.fillRect(x + 29, 84, 134, 2, red);
            }
            label("FAÍSCA", 96, 52, paper, 2);
            label("S31", 928, 52, paper, 2);
            S.fillRoundRect(10, 344, 168, 58, 8, ink);
            S.fillRoundRect(65, 289, 58, 168, 8, ink);
            S.fillSmoothCircle(94, 373, 17, face);
            label("MOVER", 95, 490, paper, 2);
            label("PULAR", 957, 281, paper, 2);
            label("CORRER", 914, 489, paper, 2);
            label("SAIR", 928, 553, paper, 2);
        }
        if (diff & 4) pill(96, "FASE", b & 4);
        if (diff & 8) pill(928, "START", b & 8);
        if (diff & 512) {
            S.fillRect(858, 171, 140, 38, face);
            if (b & 512) label("PAUSADO", 928, 190, 0xff24, 2);
        }
        if (diff & 1) key(957, 340, "A", b & 1);
        if (diff & 2) key(892, 430, "B", b & 2);
        if (diff & 240) {
            S.fillTriangle(21,373,46,357,46,389,b & 64 ? red : rim);
            S.fillTriangle(167,373,142,357,142,389,b & 128 ? red : rim);
            S.fillTriangle(94,300,78,325,110,325,b & 16 ? red : rim);
            S.fillTriangle(94,446,78,421,110,421,b & 32 ? red : rim);
        }
        if (last < 0 || (diff & 256)) {
            S.fillRect(30, 529, 132, 47, face);
            label(audio ? "SOM ON" : "SOM OFF", 96, 553, audio ? paper : 0x9cf3, 2);
        }
        last = b;
    }
    function input() {
        var taps = S.getTouches(), b = 0, sound = false, i;
        for (i = 0; i < taps.length; i++) {
            var x = taps[i].x, y = taps[i].y;
            if (x < 192) {
                if (y >= 518) sound = true;
                else if (y > 80 && y < 192) b |= 4;
                else if (y >= 238) {
                    if (x < 68) b |= 64;
                    if (x > 120) b |= 128;
                    if (y < 337) b |= 16;
                    if (y > 409) b |= 32;
                }
            } else if (x >= 832) {
                if (y >= 518) return -1;
                if (y > 80 && y < 192) b |= 8;
                if (y >= 240) {
                    if (y <= 377 || x > 955) b |= 1;
                    if (y > 377 || x < 893) b |= 2;
                }
            }
        }
        if (sound && !soundHeld) {
            audio = !audio;
            if (!audio) S.nativeAudioStop(h);
        }
        soundHeld = sound;
        if (typeof Input !== "undefined" && typeof Input.padState === "function") {
            var ps = Input.padState();
            if (ps.seq) {
                b |= (ps.buttons & 3) | ((ps.buttons >> 6) & 12);
                if ((ps.dpad & 1) || ps.ly < -65) b |= 16;
                if ((ps.dpad & 4) || ps.ly > 65) b |= 32;
                if ((ps.dpad & 8) || ps.lx < -65) b |= 64;
                if ((ps.dpad & 2) || ps.lx > 65) b |= 128;
            }
        }
        if ((b & 192) === 192) b &= ~192;
        if ((b & 48) === 48) b &= ~48;
        return b;
    }
    function run() {
        var info = S.getInfo();
        if (info.board !== "guition-s31") throw Error("Exclusivo da Guition S31");
        if (!info.hasNative) throw Error("O firmware precisa ter CLRN ativo");
        if (!S.setNativeCanvas(true) || S.screenWidth() !== 1024 || S.screenHeight() !== 600)
            throw Error("Requer tela de 1024 x 600");
        h = S.nativeLoad(S.appDir() + "/faisca.bin", 4);
        if (h < 1 || S.nativeCall(h, 0, 0, 4) !== 1) throw Error("Falha no módulo nativo");
        S.keepAwake(true);
        controls(256);
        S.present();
        var t = S.millis(), deadline = t, count = 0, shown = 0, skips = 0;
        while (true) {
            var b = input();
            if (b < 0) break;
            var render = skips >= 2 || S.millis() - deadline < 7;
            var n = render ? S.nativeScreen(h, 0, 1, b, 192, 0, 640, 600) : S.nativeCall(h, 0, 2, b);
            if (n < 1400 || n > 1500) throw Error("Falha no quadro " + n);
            if (audio && !S.nativeAudio(h, 0, n)) audio = false;
            var state = b | (audio ? 256 : 0) | (S.nativeCall(h, 0, 4, 0) ? 512 : 0);
            if (state !== last) controls(state);
            skips = render ? 0 : skips + 1;
            count++;
            if (render) shown++;
            var now = S.millis();
            if (now - t >= 5000 && t >= 0) {
                S.print("Faisca passos=" + count + " video=" + shown + " ms=" + (now - t) +
                    " pcm=" + audio);
                t = -1;
            }
            if (Math.abs(deadline - now) > 80) deadline = now;
            deadline += n * 1000 / 88200;
            S.delay(Math.max(1, Math.round(deadline - now)));
        }
    }
    try { run(); }
    catch (e) {
        if (e === "OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("Faisca " + e);
        S.fillScreen(ink);
        label(String(e.message || e), S.screenWidth() >> 1, S.screenHeight() >> 1, paper, 2);
        S.present();
        S.delay(3500);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
