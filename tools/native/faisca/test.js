// Roda a casca real com toques e o canal Input.padState simulados.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const code = fs.readFileSync(process.argv[2] || __dirname + '/../../../hub_apps/Faisca/main.js', 'utf8');
// A trava deve agir antes do carregamento, mesmo em outra placa com CLRN.
for (const info of [{board:'smartdisplay_4in',hasNative:true},
                    {board:'outra-s31',hasNative:true}, {hasNative:true},
                    {board:'guition-s31',hasNative:false},
                    {board:'guition-s31',hasNative:true,width:480}]) {
    const log = [];
    let loads = 0, exits = 0;
    const System = {
        getInfo: () => info, setNativeCanvas: () => true,
        screenWidth: () => info.width || 1024, screenHeight: () => 600,
        nativeLoad() { loads++; return -1; }, print(s) { log.push(s); },
        exitApp() { exits++; }
    };
    for (const key of ['fillScreen','setTextColor','textWidth','fontHeight','drawString',
                       'present','delay','keepAwake']) System[key] = () => 0;
    vm.runInNewContext(code, {System}, {timeout:1000});
    assert.equal(loads, 0);
    assert.equal(exits, 1);
    assert.match(log.join(' '), info.width ? /1024 x 600/ : !info.hasNative ? /CLRN/ : /Guition S31/);
}
function play(pads) {
    let t = 0, i = -1, released = 0, awake = false;
    const calls = [];
    const taps = [[], [], [], [], [], [], [{x:150,y:373}, {x:957,y:340}],
                  [{x:892,y:430}], [{x:930,y:130}], [{x:930,y:551}]];
    const System = {
        getInfo: () => ({board:'guition-s31', hasNative:true}),
        appDir: () => '/sd/apps/Faisca', setNativeCanvas: () => true,
        screenWidth: () => 1024, screenHeight: () => 600,
        millis: () => t, delay(ms) { t += ms; },
        keepAwake(v) { awake = v; }, getTouches: () => taps[++i],
        nativeLoad: () => 1, nativeCall: (h, idx, cmd) => cmd === 0 ? 1 : 0,
        nativeScreen(h, idx, cmd, mask) { calls.push(mask); return 1468; },
        nativeAudio: () => true, nativeFree() { released++; },
        print(s) { throw Error(s); }
    };
    for (const name of ['setTextColor','textWidth','fontHeight','drawString','fillScreen',
                        'fillRoundRect','fillRect','fillSmoothCircle','fillTriangle','present','exitApp'])
        System[name] = () => 0;
    const ctx = {System};
    if (pads) ctx.Input = {padState: () => Object.assign({seq:1}, pads[i])};
    vm.runInNewContext(code, ctx, {timeout: 1000});
    assert.equal(released, 1);
    assert.equal(awake, false);
    return calls;
}
assert.deepEqual(play(), [0,0,0,0,0,0,129,2,8]);
assert.deepEqual(play([{buttons:512}, {buttons:256}, {buttons:3}, {dpad:9},
                       {lx:100,ly:90}, {dpad:15}, {buttons:2}, {dpad:2}]),
                 [8,4,3,80,160,0,131,130,8]);
console.log('OK: toque, gamepad, entradas simultaneas e saida');
