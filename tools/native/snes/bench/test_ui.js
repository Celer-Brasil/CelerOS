"use strict";
const assert = require("node:assert/strict");
const {simulate,point,tap,start,back,pause,quit} = require("../../common/s31_test");
const play = simulate.bind(null, __dirname, "/sd/roms/snes/Cart.SFC");
assert.throws(()=>play([],{board:"outra"}), /Requer Guition/);
const full = play([[],...start,[],[point(135,300),point(987,365,1),point(82,213,2)],
    [point(942,297),point(897,365,1),point(942,213,2)],[point(942,433)],[],
    [point(82,550)],[point(82,550)],[],...pause,...quit],{sram:true});
assert.equal(full.frames[0].paints,full.frames[1].paints);
assert.equal(full.frames[0].x,168);
assert.equal(full.frames[0].w,688);
assert.equal(full.frames[2].arg,256|128|16|(256|1024)<<8);
assert.equal(full.frames[3].arg,256|2|(512|2048)<<8);
assert.equal(full.frames[4].arg,257);
assert.equal(full.storage.som,"0");
assert.deepEqual(full.writes,["/data/Cart.srm"]);
assert.ok(full.ctl.some(([c,v])=>c===12 && v===((686<<16)|600)));
const roll = play([[],...start,[point(897,365)],[point(920,399)],[point(897,365)],
    [point(82,138),point(942,138,1)],[],...quit]);
assert.deepEqual(roll.frames.map(f=>f.arg&255),[0,2,3,2]);
const hidden = play([[],...start,[point(430,320)],[],...quit],{storage:{toque:"2",tela:"1"}});
assert.equal(hidden.frames[0].w,1024);
assert.ok(hidden.ctl.some(([c,v])=>c===12 && v===((800<<16)|600)));
const held = play([[],{buttons:512},{buttons:512},{buttons:512},[],[point(330,330)],[],...pause,...quit],{pad:true});
assert.equal(held.frames[0].w,1024);
assert.equal(held.frames.at(-1).w,688);
assert.ok(held.frames.every(f=>(f.arg&8)===0));
const slots = play([[],...start,...pause,...tap(350,210),...tap(350,155),
    ...tap(350,210),...tap(350,155),...tap(350,155),...back,
    ...tap(350,260),...tap(350,155),...quit]);
assert.deepEqual(slots.writes,["/data/Cart.ss0"]);
assert.ok(slots.loads.includes("/data/Cart.ss0"));
assert.ok(slots.labels.includes("Estado carregado"));
const pad = play([[],...start,{buttons:1},{buttons:768},[],...quit],{pad:true});
assert.equal(pad.frames[1].w,1024);
assert.equal(pad.frames[1].arg,256|(256<<8));
assert.ok(play([[],...start,...pause,...quit],{pad:"denied"}).frames.length);
assert.ok(play([[],...start,...back],{bad:true}).labels.includes("ROM inválida ou chip sem suporte"));
assert.ok(play([[],...back],{files:[]}).labels.includes("Nenhum jogo encontrado"));
const paged = play([[],[point(411,242)],[point(410,105)],[],...start,...pause,...quit],
    {files:[1,2,3,4,5].map(i=>"/sd/roms/snes/"+i+".smc")});
assert.equal(paged.storage.ultima,"5.smc");
const slow = play([[],...start,[],[],[],[],[],[],...pause,...quit],{cost:41});
assert.deepEqual(slow.frames.map(f=>!!(f.arg&256)),[true,true,false,false,true,false,false]);
console.log("SNES S31: interface OK");
