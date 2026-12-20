// Bancada. Uma rajada em Silo e tres apresentacoes do mesmo quadro.
(function (S) {
    var h, n, r, tick, i, j, tag = "HCFLASH ";
    function call(cmd, arg) { return S.nativeCall(h, 1, cmd, arg || 0); }
    function check(ok, msg) { if (!ok) throw Error(msg); }
    S.keepAwake(true);
    try {
        check(S.setNativeCanvas(true), "painel");
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        check(h > 0 && call(-5, 874), "servico");
        check(call(-1, (3 << 12) | 1 | (3 << 9)), "arena");
        for (n = 0; n < 120; ++n) {
            check(call(2048, 16 | (420 << 9) | (256 << 18)), "passo");
            r = call(-62);
            if (r >= 145 && n >= 10) break;
            S.delay(1);
        }
        check(n < 120, "luz");
        tick = call(-3);
        for (i = 0; i < 3; ++i) {
            check(call(-62, i === 1 ? 1 : 0) === r, "raio");
            check(S.nativeScreen(h, 1, -2, 0, 0, 0, 1024, 600), "tela");
            check(call(-3) === tick, "passo mudou");
            S.print(tag + i + " passo " + tick + " raio " + r);
            for (j = 0; j < 60; ++j) S.delay(100);
        }
        check(call(-8), "saida");
        S.print(tag + "OK");
    } catch (e) {
        S.print(tag + "FALHA " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
