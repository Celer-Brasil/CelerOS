"use strict";
const assert = require("node:assert/strict");
const {simulate,point,tap,start,back,pause,quit} = require("../../common/s31_test");
const rom = "/sd/roms/Cart.NES";
const play = simulate.bind(null, __dirname, rom);
const a = point(958,313,1), b = point(897,414,1);
const run = play([[],...tap(a.x,a.y),[point(159,326),b],[point(928,364)],[a],[a,{...b,id:2}],
    [point(80,138),point(931,138,1)],[],...quit], {
    checkLoad(path,kb) {
        assert.equal(path,"/sd/apps/Test/nes_core_s31.bin");
        assert.equal(kb,232+64);
    },
    files:["/sd/roms/ignored.sfc",rom,"/local/roms/Other.nes"],
    sram:true
});
assert.equal(run.storage.ultima,"Cart.NES");
assert.deepEqual(run.frames.map(f=>f.arg),[256,256|128|16|2,259,257,259]);
assert.ok(run.frames.every(f=>f.x===192 && f.w===640));
assert.ok(run.ctl.some(([c,v])=>c===12 && v===((640<<16)|600)));
assert.ok(run.ctl.some(([c,v])=>c===20 && v===0));
assert.ok(!run.ctl.some(([c])=>c===25 || c===21));
assert.deepEqual(run.writes,[]);
const options = play([[],...start,...pause,...tap(350,315),...tap(350,418),
    ...tap(b.x,b.y),...tap(350,158),...pause,...quit]);
assert.equal(options.storage.nesHeight,"480");
assert.ok(options.ctl.some(([c,v])=>c===20 && v===480));
const slots = play([[],...start,...pause,...tap(350,210),...tap(350,155),
    ...tap(350,260),...tap(350,155),...quit]);
assert.deepEqual(slots.writes,["/data/Cart.s0"]);
assert.ok(slots.loads.includes("/data/Cart.s0"));
assert.ok(slots.labels.includes("Estado carregado"));
const pad = play([[],...start,{buttons:1},{buttons:2},{buttons:768},[],...quit],{pad:true});
assert.deepEqual(pad.frames.slice(1).map(f=>[f.arg,f.w]),[[257,1024],[258,1024]]);
assert.ok(play([[],...back],{files:[]}).labels.includes("Nenhum jogo encontrado"));
console.log("Anemoia S31: interface OK");
