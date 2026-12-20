// Bancada. Usa o core de distribuicao e o mesmo roteiro de probe.cpp.
(function (S) {
    var h, i, key, last = 0, info = 0, who, hidden;
    var ally = 0, rival = 0, previous = 0, next = 0, restored = 0;
    function call(cmd, value) { return S.nativeCall(h, 0, cmd, value || 0); }
    function check(ok, name) { if (!ok) throw Error(name); }
    function draw() {
        check(S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600) === 1, "tela");
        S.delay(1);
    }
    S.keepAwake(true);
    try {
        check(S.setNativeCanvas(true), "painel");
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        check(h > 0 && call(-5, 874), "servico");
        check(call(-1, (3 << 12) | (5 << 9) | 4), "Minilab");
        for (i = 0; i < 3700; i++) {
            key = i && !(info & 2048) ? 69 : 0;
            if ((info & 256) && i % 30 === 1) key = 16;
            if ((info & 256) && i % 30 === 15) key = 1 << 27;
            check(call(30, key), "passo");
            info = call(-30);
            who = info & 255;
            hidden = !!(info & 512);
            if (who || last || i % 8 === 0) draw();
            if (who) {
                check(info & 2048, "controle local");
                if (last && who !== last) {
                    if (key === 16) next++;
                    if (key === (1 << 27)) previous++;
                }
                if (hidden) rival++;
                else ally++;
                if ((hidden ? rival : ally) === 1) {
                    S.print("HCWATCH FOTO " + (hidden ? "rival" : "aliado") + " passo=" + i + " alvo=" + who);
                    S.delay(7000);
                }
            }
            if (last && !(info & 2048)) restored++;
            if (i % 300 === 0) S.print("HCWATCH passo=" + i);
            last = who;
        }
        S.print("HCWATCH aliado=" + ally + " rival=" + rival + " ant=" + previous + " prox=" + next + " retorno=" + restored);
        check(call(-3) === i && call(-8), "saida");
        check(ally && rival && previous && next && restored, "cobertura");
        S.print("HCWATCH OK");
    } catch (e) {
        S.print("HCWATCH FALHA " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
