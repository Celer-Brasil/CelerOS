// O primeiro passo nao recebe comandos. A contagem de atores e transitoria
// ate o motor ajustar a cota ao jogador que acaba de entrar.
(function (S) {
    var h, i, j, start, result, out, active = false;
    var pc = (3 << 12) | 4, three = 3 << 9, five = 5 << 9;
    var modes = [pc | 2 | three, pc | 2 | three, pc | five, pc | 1 | three,
                 (2 << 12) | 2 | five, (4 << 12) | 6];
    function call(cmd, arg) {
        var n = S.nativeCall(h, 1, cmd, arg || 0);
        if (!n) throw Error("etapa " + cmd);
        return n;
    }
    S.keepAwake(true);
    try {
        if (!S.setNativeCanvas(true)) throw Error("painel");
        h = S.nativeLoad(S.appDir() + "/core.bin", 874);
        if (!(h > 0)) throw Error("modulo");
        call(-5, 874);
        for (i = 0; i < modes.length; ++i) {
            out = "HCOPEN " + i;
            for (j = 33; j <= 36; ++j) {
                start = S.millis();
                result = call(-j, modes[i]);
                out += " " + (S.millis() - start);
                if (j === 34) active = true;
                S.delay(1);
            }
            call(-8);
            active = false;
            S.print(out + " atores=" + result);
            S.delay(80);
        }
        S.print("HCOPEN OK");
    } catch (e) {
        S.print("HCOPEN FALHA " + e);
    } finally {
        if (active) S.nativeCall(h, 1, -8, 0);
        if (h > 0) S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
