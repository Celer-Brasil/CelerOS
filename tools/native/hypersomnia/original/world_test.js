// Bancada local. Usa o mesmo core.bin do jogo e apenas entradas de jogador.
// Toque para avancar apos inspecionar cada cena. O relogio fica parado.
(function (S) {
    var h, n, ammo;
    function rounds() { return (call(-4) >>> 16) & 255; }
    function call(op, arg) { return S.nativeCall(h, 0, op, arg || 0); }
    function check(ok, where) { if (!ok) throw Error(where); }
    function tap(x, y) { call(-11, x | (y << 9)); }
    function step(key) {
        check(call(30, key), "passo");
        if (n % 5 === 0) S.delay(1);
    }
    function scene(name) {
        var seen = false, t = S.millis(), w = call(-16);
        S.print("HCWORLD " + name + " n=" + call(-3) + " item=" + ((call(-12) & 255) - 1) +
            " mun=" + rounds() + " soltos=" + (w & 255) + " alvo=" + (((w >>> 8) & 255) - 1) + " pavio=" + (w >>> 16));
        while (S.millis() - t < 60000) {
            check(S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600), "tela");
            if (S.getTouches().length) seen = true;
            else if (seen) break;
            S.delay(50);
        }
    }
    S.keepAwake(true);
    try {
        S.setNativeCanvas(true);
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        check(h > 0 && call(-5, 874), "servico");
        check(call(-1, 512), "arena");
        for (n = 0; n < 301; ++n) step(0);
        tap(150, 280);
        tap(340, 276);
        step(0);
        check((call(-16) & 255) === 1, "soltar");
        scene("queda");
        for (n = 0; n < 36 && call(-16) !== 257; ++n) step(2);
        check(call(-16) === 257, "alvo");
        scene("coleta");
        step(128);
        check((call(-12) & 255) === 5 && call(-16) === 0, "pegar");
        ammo = rounds();
        for (n = 0; n < 24 && rounds() === ammo; ++n) step(n % 6 === 5 ? 0 : 16);
        check(ammo > 1 && rounds() === ammo - 1, "disparo");
        scene("tiro");
        call(-8);
        check(call(-1, 512), "segunda arena");
        for (n = 0; n < 4; ++n) step(0);
        tap(47, 132);
        tap(290, 106);
        tap(83, 138);
        for (n = 4; n < 20; ++n) step(0);
        tap(453, 106);
        tap(83, 138);
        for (n = 20; n < 310; ++n) step(0);
        check((call(-12) & 255) === 37, "equipar");
        for (n = 310; n < 321; ++n) step(16);
        check(call(-16) >>> 16, "armar");
        scene("pavio");
        for (n = 321; n < 326; ++n) step(0);
        check(call(-16) === 1, "voo");
        scene("voo");
        for (n = 326; n < 349; ++n) step(0);
        check((call(-16) & 255) > 1, "explosao");
        scene("explosao");
        call(-8);
        S.print("HCWORLD fim OK");
    } catch (e) {
        S.print("HCWORLD falha " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
