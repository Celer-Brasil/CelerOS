// Guition S31 a 320 MHz. O tempo total inclui o flush do framebuffer.
var S = System, dir = S.appDir() + "/";
function log(s) {
    S.print(s);
    FS.appendTextFile("/local/rv31testrun.txt", s + "\n");
}
S.setNativeCanvas(true);
var W = S.screenWidth(), H = S.screenHeight();

function checkVideo() {
    var h = S.nativeLoad(dir + "video.bin", 128);
    if (h < 1) throw Error("load video");
    function test(op) { return S.nativeScreen(h, 0, op, 0, 0, 0, W, H); }
    try {
        var caps = test(0);
        if (!caps || caps === 4294967295) { log("VID1 indisponivel"); return; }
        log("VID1 caps " + caps);
        for (var op = 1; op <= 2; op *= 2) {
            if (!(caps & op)) continue;
            var cycles = test(op);
            log("VID1 op " + op + " ciclos " + cycles);
            if (cycles <= 3) throw Error("video " + op + " codigo " + cycles);
        }
    } finally {
        S.nativeFree(h);
    }
}

function bench(core, rom, width, kb, mode) {
    var label = core + mode, n = 180;
    var h = S.nativeLoad(dir + label + ".bin", kb);
    if (h < 1) throw Error("load " + label);
    function ctl(cmd, arg) { return S.nativeCall(h, 0, cmd, arg || 0); }
    function ms(cycles) { return (cycles / n / 320000).toFixed(3); }
    try {
        var cap = ctl(0, kb), off = ctl(1);
        var count = S.nativeLoadFile(h, off, dir + rom);
        if (count <= 0 || count > cap) throw Error("ROM " + count + " cap " + cap);
        ctl(12, (width << 16) | 600);
        ctl(13, 1);
        S.delay(2);
        if (ctl(6, count) !== 1) throw Error("load ROM");
        var i, emu = 0, video = 0, total = 0, pcm = 0, ppu = 0, apu = 0;
        for (i = 0; i < n + 60; i++) {
            var btn = i >= 30 && i < 36 ? 8 : (i >= 90 ? 128 : 0);
            var start = S.millis();
            if (S.nativeScreen(h, 0, 15, 256 | btn, 0, 0, W, H) !== 1) throw Error("tela");
            if (i >= 60) {
                total += S.millis() - start;
                emu += ctl(14, 0);
                video += ctl(14, 1);
                pcm += ctl(11);
                if (core === "snes") {
                    ppu += ctl(23, 0);
                    apu += ctl(23, 1);
                }
            }
            S.delay(1);
        }
        var size = ctl(9), ok = size && ctl(10, size);
        log(label + " n " + n + " emu " + ms(emu) + " video " + ms(video) +
            " total " + (total / n).toFixed(3) + " ppu " + ms(ppu) + " apu " + ms(apu) +
            " pcm " + pcm + " save " + size + "/" + ok);
        if (!ok || !pcm) throw Error("estado ou audio " + label);
        return pcm;
    } finally {
        S.nativeFree(h);
        S.delay(10);
    }
}
function compare(core, rom, width, kb) {
    if (!compareCore) return bench(core, rom, width, kb, "new");
    if (compareCore !== core) return;
    var ref = bench(core, rom, width, kb, "ref");
    if (bench(core, rom, width, kb, "new") !== ref) throw Error("tamanho PCM " + core);
}
try {
    if (W !== 1024 || H !== 600) throw Error("esperado 1024x600");
    if (!S.getInfo().hasNative || typeof S.nativeLoad !== "function") throw Error("CLRN indisponivel");
    log("CLRN " + dir + " " + (compareCore || "otimizados"));
    checkVideo();
    compare("a2600", "joystick.bin", 800, 1500);
    compare("nes", "nrom.bin", 640, 1700);
    compare("snes", "lorom.bin", 686, 3600);
    log("done");
} catch (err) {
    log("erro " + err);
}
S.exitApp();
