// Executa a entrada do app sem a placa e inspeciona as chamadas ao video.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const play = [420, 270], aim = [210, 126], toggle = [370, 72], fire = [460, 220];
const exit = [474, 41], walk = [88, 230];
const inputs = [
    [play], [], [aim], [toggle], [toggle], [], [aim], [walk, aim],
    [fire, aim], [aim, fire], [fire], [exit], [], [play], [], [aim], [[460,160]], [], [[460,203]], [exit], [], [exit]
];
let frame = -1, time = 0;
const steps = [];
const spectator = [];
const System = {
    appDir: () => "/sd/apps/HyperCore",
    getInfo: () => ({board: "guition-s31", hasNative: true}),
    screenWidth: () => 1024, screenHeight: () => 600,
    setNativeCanvas: () => true, keepAwake() {}, fillScreen() {}, setTextColor() {},
    drawString() {}, present() {}, print() {}, nativeLoad: () => 1, nativeScreen: () => 1,
    millis: () => time, delay(ms) { time += ms; }, nativeFree() {}, exitApp() {},
    getTouches() {
        return inputs[++frame].map(([x,y]) => ({x: x*2, y: y*2}));
    },
    nativeCall(h, entry, cmd, key) {
        if (cmd >= 0 && frame >= 16) spectator.push(key & (16 | (1 << 27)));
        if (cmd >= 0) steps[frame] = [!!(cmd & 1024), (key >>> 9) & 511, (key >>> 18) & 511, key & 511];
        return 1;
    }
};
vm.runInNewContext(fs.readFileSync(process.argv[2] || __dirname + "/app/main.js", "utf8"), {System}, {timeout: 2000});
assert.deepEqual(steps[2], [false, ...aim, 16]);
for (const t of [3,4]) assert.deepEqual(steps[t], [true, 0, 0, 0]);
assert.deepEqual(steps[6], [true, ...aim, 0]);
assert.deepEqual(steps[7], [true, ...aim, 66]);
for (const t of [8,9]) assert.deepEqual(steps[t], [true, ...aim, 16]);
assert.deepEqual(steps[10], [true, 0, 0, 16]);
assert.deepEqual(steps[15], [false, ...aim, 16]);
assert.deepEqual(spectator, [1 << 27, 0, 16]);
assert.equal(frame, inputs.length-1);
console.log("Toques de mira, corrida, tiro, ordem dos dedos e nova partida OK");
