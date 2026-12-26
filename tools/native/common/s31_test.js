// A mesma casca que vai ao SD. Cada entrada representa uma leitura do vidro.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const common = fs.readFileSync(__dirname + "/s31_ui.js", "utf8");

const point = (x,y,id=0) => ({x,y,id});
const tap = (x,y) => [[point(x,y)],[],[]];
const start = tap(400,140), back = tap(942,550);
const pause = [[point(942,550)],[]];
const quit = [...tap(430,420),...back];
function simulate(dir, file, events, options={}) {
    const src = common + fs.readFileSync(dir + "/main.js", "utf8");
    const files = options.files || [file];
    const storage = {...options.storage}, paths = {...options.paths};
    const frames = [], ctl = [], loads = [], writes = [], labels = [];
    let time = 0, awake = false, active = 0, i = -1, exits = 0, paints = 0;
    const System = {
        getInfo: () => ({board:options.board || "guition-s31",hasNative:true}),
        screenWidth: () => 1024, screenHeight: () => 600, setNativeCanvas: () => true,
        keepAwake(v) { awake = v; }, appDir: () => "/sd/apps/Test",
        textWidth: (s,f) => s.length*(f===4?20:14), fontHeight: () => 20,
        drawString(s) { labels.push(s); }, present() { paints++; },
        delay(ms) { assert.ok(ms>0); time+=ms; }, millis: () => time,
        getTouches() {
            if (++i>=events.length) throw Error("Evento ausente em " + labels.slice(-8).join(", "));
            return Array.isArray(events[i]) ? events[i] : [];
        },
        nativeLoad(path,kb) {
            if (options.checkLoad) options.checkLoad(path,kb);
            return ++active;
        }, nativeFree() { active--; },
        nativeCall(h, fn, cmd, arg) {
            ctl.push([cmd,arg]);
            return ({0:65536,1:1024,2:64,4:4096,5:300000,6:options.bad?0:1,7:1,
                     9:270000,10:1,11:1470,20:128,21:8192,25:options.sram && frames.length?2:1})[cmd] || 0;
        },
        nativeScreen(h,fn,cmd,arg,x,y,w,height) {
            assert.equal(cmd,15);
            frames.push({arg,x,w,paints});
            time+=options.cost || 10;
            return 1;
        },
        nativeLoadFile(h,off,p) { loads.push(p); return paths[p] || 65536; },
        nativeSaveFile(h,off,n,p) { writes.push(p); paths[p]=n; return true; },
        exitApp() { exits++; }
    };
    for (const k of ["fillRect","fillRoundRect","fillScreen","fillTriangle","fillSmoothCircle",
                     "print","setTextColor","nativeAudio","nativeAudioStop"]) System[k] = () => {};
    const context = {System, Storage:{get:k=>storage[k],set:(k,v)=>storage[k]=v},
        FS:{listDir:d=>files.filter(p=>p.slice(0,p.lastIndexOf("/"))===d),appData:()=>"/data/",
            getFileSize:p=>paths[p] || 65536,exists:p=>p==="/data/" || files.includes(p) || !!paths[p]}};
    if (options.pad) context.Input = {padState() {
        if (options.pad==="denied") throw Error("input");
        return {seq:1, buttons:events[i].buttons||0, dpad:0};
    }};
    vm.runInNewContext(src,context,{timeout:1000});
    assert.equal(active,0);
    assert.equal(awake,false);
    assert.equal(exits,1);
    return {frames,storage,ctl,labels,loads,writes};
}
module.exports = {simulate,point,tap,start,back,pause,quit};
