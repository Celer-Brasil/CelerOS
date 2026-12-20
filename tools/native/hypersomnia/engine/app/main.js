// Hypersomnia RV. Dois contatos simultaneos, em pixels do painel.
(function (S) {
    var h = 0, info = S.getInfo(), then, now, lastLog, fps, points, i, x, y;
    var bytes, bodies, dx, dy, sprint, reload, fire, pause, prevPause = false, exit = false;
    var arsenal = false, waitLift = false, action, card;
    try {
        if (info.board !== "guition-s31" || !info.hasNative || !S.setNativeCanvas(true) ||
            S.screenWidth() !== 1024 || S.screenHeight() !== 600)
            throw Error("Requer Guition S31 com CLRN");
        S.keepAwake(true);
        S.fillScreen(0x0863);
        S.setTextColor(0xffff);
        S.drawString("Hypersomnia RV   /   Carregando Minilab", 55, 100, 2);
        S.present();
        h = S.nativeLoad(S.appDir() + "/core.bin", 1264);
        if (h < 1) throw Error("Falha ao carregar o núcleo nativo");
        S.print("HyperRV suporte a video paralelo=" + S.nativeCall(h, 0, -5, 0));
        bytes = S.nativeLoadFile(h, 0, "/sd/hyperrv/mini.bin");
        if (bytes <= 0 || bytes > 1264 * 1024) throw Error("Verifique /sd/hyperrv/mini.bin");
        bodies = S.nativeCall(h, 0, -1, bytes);
        if (bodies <= 0) throw Error("Arquivo da arena incompatível");
        S.print("HyperRV fy_minilab bytes=" + bytes + " corpos=" + bodies);
        then = lastLog = S.millis();
        while (!exit) {
            now = S.millis();
            points = S.getTouches();
            dx = dy = fire = sprint = reload = 0;
            action = 0;
            if (!points.length) waitLift = false;
            pause = false;
            for (i = 0; i < points.length && !waitLift; ++i) {
                x = points[i].x >> 1;
                y = points[i].y >> 1;
                // A borda superior direita pertence a barra do CelerOS.
                if (y < 29) continue;
                if (y < 57 && x >= 455) {
                    exit = true;
                } else if ((x >= 166 && x < 262 && y >= 270) || (arsenal && y < 57 && x >= 393)) {
                    arsenal = !arsenal;
                    action = 1 << 27;
                    waitLift = true;
                } else if (arsenal) {
                    card = Math.floor((x - 36) / 150);
                    if (y >= 98 && y < 240 && card >= 0 && card < 3 && x - 36 - card * 150 < 140) {
                        action = (card + 1) << 28;
                        arsenal = false;
                        waitLift = true;
                    }
                } else if (y < 57 && x >= 393) {
                    pause = true;
                } else if (x >= 432 && y >= 270) {
                    reload = 1 << 26;
                } else if (x < 100 && y >= 180) {
                    if (Math.abs(x - 52) > 25 || Math.abs(y - 223) > 25) sprint = 1 << 25;
                    dx = x < 43 ? -1 : x > 61 ? 1 : 0;
                    dy = y < 214 ? -1 : y > 232 ? 1 : 0;
                } else if (x >= 416 && y >= 180) {
                    fire = 16 | (1 << 24);
                } else if (y < 270) {
                    fire = 16 | (x << 5) | (y << 14);
                }
            }
            if (exit) break;
            fps = S.nativeCall(h, 0, Math.max(0, Math.min(500, now - then)),
                action ? (5 | action) : (dx + 1) | ((dy + 1) << 2) | fire | sprint | reload | (pause && !prevPause ? 1 << 23 : 0));
            then = now;
            prevPause = pause;
            if (S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600) !== 1)
                throw Error("Falha na tela nativa");
            if (now - lastLog >= 5000) {
                S.print("HyperRV fps=" + fps + " tick=" + S.nativeCall(h, 0, -3, 0));
                lastLog = now;
            }
            System.delay(Math.max(1, 33 - (S.millis() - now)));
        }
    } catch (e) {
        if (e === "OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("HyperRV " + e);
        S.fillScreen(0x1084);
        S.setTextColor(0xffff);
        S.drawString(String(e.message || e), 24, 100, 2);
        S.present();
        System.delay(3000);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
