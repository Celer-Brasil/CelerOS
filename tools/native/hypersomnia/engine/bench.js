// Bancada separada do app. Repete os mesmos 240 quadros nas duas versoes.
// Dispara correndo em diagonais. Um toque interrompe a medicao.
(function (S) {
    var h = 0, bytes, parallel, start, now, sim, video, buttons, i, t;
    var frames = 240, elapsed, elapsedSim = 0, elapsedVideo = 0, slow = 0;
    try {
        if (S.getInfo().board !== "guition-s31" || !S.setNativeCanvas(true))
            throw Error("Requer Guition S31");
        S.keepAwake(true);
        h = S.nativeLoad(S.appDir() + "/core.bin", 1264);
        if (h < 1) throw Error("Falha na carga");
        parallel = S.nativeCall(h, 0, -5, 0);
        bytes = S.nativeLoadFile(h, 0, "/sd/hyperrv/mini.bin");
        if (bytes <= 0 || S.nativeCall(h, 0, -1, bytes) !== 129)
            throw Error("Falha na arena");
        S.print("RVbench inicio paralelo=" + parallel);
        start = S.millis();
        for (i = 0; i < frames; i++) {
            now = S.millis();
            if (S.getTouches().length) throw Error("Interrompido por toque");
            buttons = (i % 100 < 50 ? 2 : 0) | (i % 70 < 35 ? 0 : 8) | 16 | (1 << 24) | (1 << 25);
            t = S.millis();
            // 100 ms a cada tres quadros, independentemente da velocidade do painel.
            S.nativeCall(h, 0, i % 3 === 0 ? 34 : 33, buttons);
            sim = S.millis();
            if (S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600) !== 1)
                throw Error("Sem tela");
            video = S.millis();
            elapsedSim += sim - t;
            elapsedVideo += video - sim;
            if (video - now > 40) slow++;
            System.delay(Math.max(1, 33 - (video - now)));
        }
        elapsed = S.millis() - start;
        S.print("RVbench fim quadros=" + frames + " ms=" + elapsed + " sim=" + elapsedSim +
                " video=" + elapsedVideo + " acima40=" + slow + " tick=" + S.nativeCall(h, 0, -3, 0));
    } catch (e) {
        if (e === "OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("RVbench erro " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
