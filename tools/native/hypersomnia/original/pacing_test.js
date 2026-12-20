// Executa o app com dois relogios simulados. O passo termina na CPU1
// enquanto a CPU0 desenha e apresenta. Uma travada exige recuperacao.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const source = fs.readFileSync(process.argv[2] || __dirname + "/app/main.js", "utf8");
const tap = (x, y) => [{x: x * 2, y: y * 2, id: 1}];
for (const audio of [false, true, "falha"]) {
    const exit = tap(474, 42), pause = tap(410, 42);
    const input = [audio ? tap(440, 225) : [], [], tap(420, 270), [], [], [], pause, [], pause,
        [], [], [], exit, [], exit];
    let index = -1, time = 0, finish = 0, joined = 0;
    const sequence = input.map(() => []);
    const note = value => sequence[index].push(value);
    const System = {
        getInfo: () => ({board: "guition-s31", hasNative: true, hasAudio: true}),
        screenWidth: () => 1024, screenHeight: () => 600,
        appDir: () => "/sd/apps/HyperCore", setNativeCanvas: () => true,
        keepAwake() {}, fillScreen() {}, setTextColor() {}, drawString() {}, present() {},
        nativeLoad: () => 1, nativeFree() {}, exitApp() {}, nativeAudioStop() {},
        print(s) { assert(!/Error/.test(s), s); },
        nativeAudio() { note("audio"); return audio !== "falha"; },
        millis: () => time,
        getTouches() { assert(!finish); return input[++index]; },
        nativeScreen() { time += 16; note("tela"); return 1; },
        delay(ms) { assert(ms >= 1); time += ms; note(ms); },
        nativeCall(h, id, cmd, arg) {
            if (cmd >= 0) {
                assert(cmd & 512);
                note(arg >>> 31 ? "pausa" : cmd & 256 ? "duplo" : "passo");
                if (!(arg >>> 31)) finish = time + (index === 3 ? 80 : index === 9 ? 200 : 24);
            }
            if (cmd === -9) {
                assert(arg > 0 && arg <= 60);
                note(arg);
            }
            if (cmd === -22) note("desligar");
            if (cmd === -15) {
                note("fim");
                time = Math.max(time, finish);
                finish = 0;
                joined++;
            }
            return 1;
        }
    };
    vm.runInNewContext(source, {System}, {timeout: 2000});
    assert.equal(index, input.length - 1);
    const first = audio ? audio === "falha" ? [33, "audio", "desligar"] : [33, "audio"] : [];
    const later = audio === true ? [60, "audio", 20, "audio"] : [];
    assert.deepEqual(sequence[2], ["passo", ...first, "tela", 18, "fim"]);
    assert.deepEqual(sequence[4], ["duplo", ...later, "tela", 1, "fim"]);
    assert.deepEqual(sequence[6], ["pausa", "tela", "fim", 75]);
    assert.equal(sequence[8][0], "passo");
    if (audio === true) {
        assert.deepEqual(sequence[8].slice(1, 4), [33, "audio", "tela"]);
        assert.deepEqual(sequence[10].slice(1, 6), [60, "audio", 60, "audio", "tela"]);
    }
    assert.equal(joined, 10);
}
console.log("Espera em paralelo, recuperacao, pausa, audio e falha de saida OK");
