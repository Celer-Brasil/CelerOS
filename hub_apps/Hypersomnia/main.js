// Perfil de bancada local. Dois contatos simultaneos, em pixels do painel.
(function (S) {
    var h = 0, info = S.getInfo(), then, now, lastLog, fps, points, i, x, y;
    var dx, dy, fire, pause, prevPause = false, exit = false;
    try {
        if (info.board !== "guition-s31" || !info.hasNative || !S.setNativeCanvas(true) ||
            S.screenWidth() !== 1024 || S.screenHeight() !== 600)
            throw Error("Requer Guition S31 com CLRN");
        h = S.nativeLoad(S.appDir() + "/core.bin", 1);
        if (h < 1 || S.nativeCall(h, 0, -1, 0) !== 1)
            throw Error("Falha no núcleo nativo");
        S.keepAwake(true);
        then = lastLog = S.millis();
        while (!exit) {
            now = S.millis();
            points = S.getTouches();
            dx = dy = fire = 0;
            pause = false;
            for (i = 0; i < points.length; ++i) {
                x = points[i].x >> 1;
                y = points[i].y >> 1;
                if (y < 34) {
                    if (x >= 458) exit = true;
                    else if (x >= 396) pause = true;
                } else if (x < 96 && y >= 180) {
                    dx = x < 40 ? -1 : x > 58 ? 1 : 0;
                    dy = y < 215 ? -1 : y > 233 ? 1 : 0;
                } else if (x >= 422 && y >= 180) {
                    fire = 16 | (1 << 24);
                } else if (y < 266) {
                    fire = 16 | (x << 5) | (y << 14);
                }
            }
            if (exit) break;
            fps = S.nativeCall(h, 0, Math.max(0, Math.min(500, now - then)),
                (dx + 1) | ((dy + 1) << 2) | fire | (pause && !prevPause ? 1 << 23 : 0));
            then = now;
            prevPause = pause;
            if (S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600) !== 1)
                throw Error("Falha na tela nativa");
            if (now - lastLog >= 5000) {
                S.print("Hypersomnia S31 fps=" + fps);
                lastLog = now;
            }
            System.delay(Math.max(1, 33 - (S.millis() - now)));
        }
    } catch (e) {
        if (e === "OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("Hypersomnia S31 " + e);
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
