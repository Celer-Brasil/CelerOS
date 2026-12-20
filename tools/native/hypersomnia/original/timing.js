// Somente bancada. Cada bloco simula 90 passos sem pular entradas ou passos.
// Mede sem desenho e com desenho paralelo. Calcula o resumo fora da medicao.
(function (S) {
    var solo = false, mini = false, run = false, pace = false;
    var tag = solo ? "HCSOLO " : mini ? "HCMINI " : pace ? "HCPACE " : run ? "HCRUN " : "HCTIME ", keys, pair;
    var arena = run ? 6 | (3 << 12) : mini ? 4 | (3 << 12) : 2 | ((solo ? 1 : 2) << 12);
    var directions = [1, 4, 2, 8];
    var h, pass, n, sum, start, sent, drawn, end, setup, paint, wait, over, worst, span;
    function call(cmd, arg) { return S.nativeCall(h, 1, cmd, arg || 0); }
    function check(ok, name) { if (!ok) throw Error(name); }
    S.keepAwake(true);
    try {
        check(S.setNativeCanvas(true), "painel");
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        check(h > 0 && call(-5, 874), "servico");
        for (pass = 0; pass < (solo ? 1 : 2); ++pass) {
            check(call(-1, arena | ((run ? 3 : 5) << 9)), "mapa");
            for (n = 1; n <= (solo ? 2700 : mini || run ? 540 : 1080); ++n) {
                if (n % 90 === 1) {
                    sum = 2166136261;
                    setup = paint = wait = over = worst = 0;
                }
                // Duas corridas de 31 passos com disparo e mira relativa ao jogador.
                keys = 0;
                // Desarme PC 3 x 3. Troca de direcao a cada 30 passos, com rajadas curtas.
                if (run) keys = directions[Math.floor((n - 1) / 30) % 4] |
                    (n % 90 < 10 ? 16 : 0) | (148 << 9) | (192 << 18);
                if (solo && n >= 2012 && n < 2043) keys = 81 | (383 << 9) | (143 << 18);
                if (solo && n >= 2147 && n < 2178) keys = 82 | (252 << 9) | (105 << 18);
                // Os passos 2 e 3 de cada grupo de cinco sempre usam a mesma entrada.
                pair = pace && n % 5 === 2;
                start = S.millis();
                check(call(30 | (pair ? 256 : 0) | (pass ? 512 : 0) | (keys ? 2048 : 0), keys), "passo");
                sent = S.millis();
                if (pass) check(S.nativeScreen(h, 0, -2, 0, 0, 0, 1024, 600), "tela");
                drawn = S.millis();
                check(call(-15), "barreira");
                end = S.millis();
                setup += sent - start;
                paint += drawn - sent;
                wait += end - drawn;
                span = end - start;
                worst = Math.max(worst, span);
                if (span > (pair ? 66 : 33)) over++;
                if (pair) ++n;
                sum = call(-21, sum | 0);
                if (n % 90 === 0) {
                    check(call(-3) === n, "contador");
                    S.print(tag + pass + " " + n + " " + setup + " " + paint + " " + wait +
                        " " + over + " " + worst + " " + (sum >>> 0) + " " + call(-61));
                }
                if (pass || n % 3 === 0) S.delay(1);
            }
            check(call(-8), "saida");
        }
        S.print(tag + "OK");
    } catch (e) {
        S.print(tag + "FALHA " + e);
    } finally {
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
