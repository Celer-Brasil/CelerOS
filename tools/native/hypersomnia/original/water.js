// Camera de bancada para conferir os tres aquarios no painel da S31.
(function (S) {
    var h, tank, i, start, count, dt, bubbles;
    function call(cmd, arg) { return S.nativeCall(h, 1, cmd, arg || 0); }
    function check(ok, msg) { if (!ok) throw Error(msg); }
    S.keepAwake(true);
    try {
        check(S.setNativeCanvas(true), "painel");
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        check(h > 0 && call(-5, 874), "servico");
        for (tank = 0; tank < 3; ++tank) {
            if (tank !== 1) check(call(-1, (4 << 12) | tank), "arena");
            for (i = 0; i < 210; ++i) {
                start = S.millis();
                check(call(0), "passo");
                count = call(-61, tank);
                check(count === (tank === 2 ? 40 : 34), "populacao");
                check(S.nativeScreen(h, 1, -2, 0, 0, 0, 1024, 600), "tela");
                dt = S.millis() - start;
                if (!i) S.print("HCWATER " + tank + " " + count);
                if (i === 120) {
                    bubbles = call(-62);
                    check((bubbles & 65535) && (bubbles >>> 16), "bolhas");
                    S.print("HCWATER bolhas " + tank + " " + (bubbles & 65535) + " " + (bubbles >>> 16));
                }
                S.delay(Math.max(1, 33 - dt));
            }
            if (tank !== 0) check(call(-8), "saida");
        }
        S.print("HCWATER OK");
    } catch (e) {
        S.print("HCWATER FALHA " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
