// Testa o laco de producao com os mesmos campos do barramento da S31.
// O teste nao injeta eventos no sistema nem requer um periferico conectado.
const fs = require("node:fs");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const src = fs.readFileSync(process.argv[2] || __dirname + "/app/main.js", "utf8");
const enter = {key:40, mods:0, down:true};
const key = (k,mods=0,down=true) => ({key:k,mods,down});
const tap = (x,y,id=1) => ({x:2*x, y:2*y,id});
function simulate(reports, allowed=true, service=0, prefs={}) {
    const sequence = reports.concat([{touch:[tap(474,42)]}, {}, {touch:[tap(474,42)]}]);
    let tick=-1, queue=[], report, page=0, time=0;
    const log = sequence.map(() => ({}));
    const System = {
        appDir: () => "/sd/apps/HyperCore", getInfo: () => ({board:"guition-s31",hasNative:true}),
        screenWidth: () => 1024, screenHeight: () => 600, setNativeCanvas: () => true,
        keepAwake() {}, fillScreen() {}, setTextColor() {}, drawString() {}, present() {},
        print(msg) { if (/Error/.test(msg)) throw Error(msg); },
        nativeLoad: () => 1, nativeScreen: () => 1, millis: () => time,
        delay(ms) {time+=ms;}, nativeFree() {}, exitApp() {},
        getTouches() {
            report = sequence[++tick];
            queue = (report.keys || []).slice();
            return (report.touch || []).slice();
        },
        nativeCall(h, entry, cmd, arg) {
            const result=log[tick];
            if (cmd===-28) result.settings=arg;
            if (cmd===-29) (result.rows ||= [])[arg&255]=arg>>>8;
            if (cmd===-24) return service>=25 ? 15 : service;
            if (cmd===-32) return service>=25 ? 25 : 0;
            if (cmd===-33) return service>=27 ? 27 : 0;
            if (cmd>=0) Object.assign(result,{cmd,arg});
            if (cmd===-1) result.start=arg;
            if (cmd===-20) result.cursor=arg;
            if (cmd===-18) result.shortcut=arg;
            if (cmd===-31) {
                result.throwAt=[arg&511,arg>>>9];
                return (arg>>>9)<106 ? ((arg&511)>=153 ? 0 : 16384) : ((arg&511)>=153 ? 524288 : 262144);
            }
            if (cmd===-23) return arg >= 196 && arg < 316 ? (arg < 256 ? 1 : 2) : 0;
            if (cmd===-25 || cmd===-26) {
                const x=arg&511, y=arg>>>9;
                if (cmd===-25 && (x<18 || y<122 || y>=262)) return 0;
                result.drag=[cmd,x,y];
                return 1;
            }
            if (cmd===-27) {
                result.cancel=arg;
                return page;
            }
            if (cmd===-11) {
                const x=arg&511, y=arg>>>9;
                result.click=[x,y];
                if (service===25 && !page && x>=225 && x<319 && y>=264) return 0;
                if (x>=419 && y<94) page=0;
                else if (y>=264) page=5;
                else if (y>=94 && y<120) page=1+Math.floor((x-18)/80);
                else if (!page) page=1;
                return page;
            }
            return 1;
        }
    };
    const Input = {
        poll() {assert(allowed);return queue.shift() || null;},
        padState() {return {seq:1,buttons:0,dpad:0,lx:0,ly:0,rx:0,ry:0,...report.pad};},
        pointer() {return {x:120,y:160,buttons:0,...report.mouse};}
    };
    const Storage = {
        get(k,otherwise) { assert.equal(k,"controls1");return prefs.value || otherwise; },
        set(k,value) {
            assert.equal(k,"controls1");
            if (prefs.full) return false;
            prefs.value=value;
            prefs.writes=(prefs.writes || 0)+1;
            return true;
        }
    };
    vm.runInNewContext(src,allowed ? {System,Input,Storage} : {System,Storage},{timeout:2000});
    assert.equal(tick,sequence.length-1);
    return log;
}
let r;
const start = {touch:[tap(410,269)]}, change = {touch:[tap(90,269)]};
const menu = [];
for (const mode of [3,1,2,0,3]) {
    r=simulate([...menu,start,{}],false,15);
    assert.equal(r[menu.length].start,mode << 12);
    menu.push(change,{});
}
assert.equal(simulate([start,{}],false)[0].start,0);
assert.equal(simulate([change,{},start,{}],false)[2].start,1 << 12);
const pick = {touch:[tap(370,222)]};
assert.equal(simulate([pick,{},start,{}],false,15)[2].start,8);
assert.equal(simulate([pick,{},change,{},start,{}],false,15)[4].start,3 << 12);
const finger=(x,y)=>({touch:[tap(x,y)]});
// Anterior captura um dedo ate soltar. O outro pode continuar correndo.
const back=tap(148,165,3), run=tap(88,230,4);
r=simulate([start,{}, {touch:[run,back]}, {touch:[back,run]},
    {touch:[tap(278,149,3),run]}, {touch:[run]}, {touch:[back,run]}, {}],false,27);
assert.deepEqual(r.slice(2,7).map(v=>v.shortcut),[10,undefined,undefined,undefined,10]);
assert.deepEqual(r.slice(2,7).map(v=>v.arg),[66,66,66,66,66]);
r=simulate([start,{},finger(148,165)],false,26);
assert.equal(r[2].shortcut,undefined);
assert.equal(r[2].arg,16|(148<<9)|(165<<18));
const cycle=[];
for (const mode of [3,1,2,0,4,3]) {
    r=simulate([...cycle,start,{}],false,25);
    assert.equal(r[cycle.length].start,mode<<12);
    cycle.push(change,{});
}
r=simulate([...cycle.slice(0,8),pick,{},finger(256,268),{},start,{},finger(255,278),{},finger(355,278)],false,25);
assert.equal(r[12].start,(4<<12)|512|8);
assert.deepEqual(r[14].click,[255,278]);
assert.equal(r[16].arg,128);
const prefs={}, open=finger(268,40), save=finger(420,273), cancel=finger(445,43);
const reset=finger(98,273), aim=finger(175,116), point=finger(226,134);
const play=[start,{},point,{},finger(65,229),finger(82,229)];
r=simulate([open,{},aim,aim,{},finger(146,146),{},finger(146,180),{},save,{},...play],false,0,prefs);
assert.equal(r[0].settings,1);
assert.equal(r[2].settings,4097);
assert.deepEqual(r[7].rows,[1,2,2,0]);
assert.equal(r[9].settings,0);
assert.equal(prefs.writes,1);
assert.equal(r[13].arg&16,0);
r=simulate(play,false,0,prefs);
assert(r[2].cmd&1024);
assert.equal(r[4].arg,0);
assert.equal(r[5].arg,2);
r=simulate([open,{},reset,{},cancel,{},...play],false,0,prefs);
assert(r[8].cmd&1024);
assert.equal(prefs.writes,1);
prefs.full=true;
r=simulate([open,{},reset,{},save,{},cancel,{},...play],false,0,prefs);
assert(r[4].settings&1024);
assert(r[10].cmd&1024);
prefs.full=false;
r=simulate([open,{},reset,{},save,{},...play],false,0,prefs);
assert.equal(r[8].arg&16,16);
assert.equal(r[10].arg,2);
assert.equal(r[11].arg,66);
assert.equal(prefs.writes,2);
for (const value of ["", "1,0", "x".repeat(200),prefs.value.replace("26,22","26,26"),
                     prefs.value.replace("0,1,1,0","1,3,1,0")]) {
    r=simulate(play,false,0,{value});
    assert.equal(r[2].arg&16,16);
    assert.equal(r[4].arg,2);
}
const inventory=[start,{}, {touch:[tap(155,278)]}, {}];
const blade={touch:[tap(230,137,0)]};
r=simulate([...inventory,blade,{touch:[tap(474,41,0)]},{touch:[tap(74,137,0)]},{},
    blade,{touch:[tap(74,137,0),tap(474,41)]},{touch:[tap(474,41)]},{},
    blade,{touch:[tap(74,137,2)]},{},{touch:[tap(74,137),tap(230,137,2)]},{}],false);
assert.deepEqual(r[4].drag,[-25,230,137]);
assert.deepEqual(r[5].drag,[-26,474,41]);
assert.deepEqual(r[6].drag,[-26,74,137]);
assert.equal(r[7].cancel,0);
assert.equal(r[9].cancel,1);
assert.equal(r[13].cancel,1);
assert.equal(r[15].drag,undefined);
for (const frame of r.slice(4,17)) {
    assert.equal(frame.click,undefined);
    assert.equal(frame.arg,0);
}
if (!process.argv.includes("--touch")) {
    const types=k=>({keys:[key(k),key(k,0,false)]});
    const movement=finger(140,76), up=finger(120,118);
    r=simulate([types(59),{},movement,{},up,{},types(42),types(22),{},save,{},start,{},
        types(26),types(22)],true,0,prefs);
    assert.equal(r[0].settings,3);
    assert.equal(r[2].settings,7);
    assert(r[4].settings&512);
    assert(r[6].settings&2048);
    assert.deepEqual(r[7].rows.slice(0,2),[22,26]);
    assert.equal(r[13].arg,8);
    assert.equal(r[14].arg,4);
    r=simulate([open,{},movement,{},up,{},types(14),save,{},start,{},types(22),types(14)],true,0,prefs);
    assert.equal(r[11].arg,0);
    assert.equal(r[12].arg,4);
    r=simulate([open,{},aim,{},save,{},start,{}],false,0,prefs);
    r=simulate([start,{},types(14),types(26)],true,0,prefs);
    assert.equal(r[2].arg,4);
    assert.equal(r[3].arg,8);
    r=simulate([open,{},types(78),types(81),types(40),types(41),types(76),save,{},start,{},types(26)],true,0,prefs);
    assert.equal((r[3].settings>>5)&15,2);
    assert(r[4].settings&512);
    assert(!(r[5].settings&512));
    assert.equal(r[11].arg,4);
    // Cada linha deve enviar ao motor o mesmo comando que a tecla de fabrica.
    const tabs=[[26,22,4,7,44,8,21,6],[5,12,43,20,10,11,23,13],[29,27,25,17,18,19],
                [30,31,32,33,34,35,36,37,38,39]];
    for (const [t,keys] of tabs.entries()) for (const [j,usage] of keys.entries()) {
        const selected=finger(146+94*t,78), line=finger(91+236*(j%2),116+26*Math.floor(j/2));
        const profile={};
        const original=simulate([start,{},types(usage)])[2];
        const next=simulate([open,{},selected,{},line,{},types(69),save,{},start,{},types(69)],true,0,profile);
        assert.deepEqual(next[2].rows,keys);
        assert.equal(next[6].rows[j],69);
        assert.deepEqual(next[11],original);
        const restored=simulate([start,{},types(usage),types(69)],true,0,profile);
        assert.deepEqual(restored[2],simulate([start,{},{}])[2]);
        assert.deepEqual(restored[3],original);
    }
    console.log("32 teclas remapeadas, salvas e recarregadas OK");
    r=simulate([...inventory,{mouse:{x:35,y:146,buttons:1}},
        {mouse:{x:110,y:146,buttons:1}}, {}, blade,{keys:[key(41)]},{}]);
    assert.deepEqual(r[4].drag,[-25,75,137]);
    assert.deepEqual(r[5].drag,[-26,235,137]);
    assert.equal(r[6].cancel,0);
    assert.equal(r[8].cancel,1);
    r=simulate([
        {pad:{buttons:1}}, {}, {pad:{dpad:2}}, {pad:{buttons:1}}, {},
        {pad:{lx:12,ly:-15,rx:15,ry:14}},
        {pad:{lx:120,ly:-120,rx:-127,ry:0,buttons:128},mouse:{buttons:1},touch:[tap(475,42,254)]},
        {pad:{buttons:2|64|2048,lx:120}}, {}, {pad:{buttons:16}}, {},
        {pad:{dpad:2}}, {pad:{buttons:1}}, {pad:{buttons:2}}, {},
        {pad:{buttons:512}}, {pad:{buttons:512}}, {}, {pad:{buttons:512}}, {}
    ]);
    assert.equal(r[0].start,undefined);
    assert.equal(r[3].start,1);
    assert.equal(r[5].arg,0);
    assert.equal(r[6].arg&511,2|4|16|64);
    assert(r[6].cmd&2048);
    assert.equal((r[6].arg>>>9)&511,100);
    assert.equal((r[6].arg>>>18)&511,256);
    assert.equal(r[7].arg,2|(1<<27));
    assert.equal(r[7].cmd & (4096|8192),4096|8192);
    assert.equal(r[8].arg,0);
    assert.deepEqual(r[9].click,[150,278]);
    assert.deepEqual(r[12].click,[189,137]);
    assert.deepEqual(r[13].click,[460,74]);
    assert(r[15].arg<0 && r[16].arg<0 && r[18].arg===0);
    r=simulate([
        {}, {keys:[enter]}, {}, {keys:[key(26,2),key(7,2)]}, {keys:[key(44,1)]},
        {keys:[key(26,0,false),key(7,0,false),key(44,0,false),key(21),key(21,0,false)]}, {},
        {keys:[key(20),key(43)]}, {keys:[key(43,0,false)]},
        {mouse:{x:239,y:319}}, {mouse:{x:239,y:319,buttons:3},touch:[tap(475,41,254)]},
        {mouse:{buttons:4}}, {keys:[key(5)]}, {keys:[key(79)]}, {keys:[key(41)]}, {}
    ]);
    assert.equal(r[3].arg,70);
    assert.equal(r[4].arg,6);
    assert.equal(r[4].cmd & (4096|8192),4096|8192);
    assert.equal(r[5].arg,32);
    assert.equal(r[6].arg,0);
    assert.equal(r[7].shortcut,10);
    assert(r[7].cmd&(1<<20));
    assert(!(r[8].cmd&(1<<20)));
    assert.equal(r[9].arg,(511<<9)|(299<<18));
    assert.equal(r[10].arg,r[9].arg|16|(1<<27));
    assert(r[11].cmd&16384);
    assert.deepEqual(r[12].click,[60,130]);
    assert.deepEqual(r[14].click,[460,74]);
    r=simulate([{}, {keys:[enter]}, {}, {pad:{buttons:256}}, {}, {pad:{buttons:32}},
        {pad:{buttons:32}}, {}, {pad:{buttons:16}}, {}, {pad:{buttons:2}}, {},
        {keys:[key(30)]}, {keys:[key(30,0,false),key(39)]}, {keys:[key(29)]},
        {pad:{rx:127,ry:127},touch:[tap(228,132)]}, {pad:{buttons:128}}, {}]);
    assert.deepEqual(r[3].click,[60,130]);
    assert.deepEqual(r[5].click,[135,105]);
    assert.equal(r[6].click,undefined);
    assert.deepEqual(r[8].click,[55,105]);
    assert.deepEqual(r[10].click,[460,74]);
    assert.equal(r[12].shortcut,0);
    assert.equal(r[13].shortcut,9);
    assert.equal(r[14].shortcut,12);
    assert.equal(r[15].arg,16|(228<<9)|(132<<18));
    assert(!(r[15].cmd&2048));
    assert.equal(r[16].arg,16);
    assert.equal(r[17].arg,0);
    r=simulate([{}, {keys:[enter]}, {}, {keys:[key(32)]}, {keys:[key(31)]}, {},
        {keys:[key(12)]}, {keys:[key(20)]}, {keys:[key(41)]}]);
    assert.equal(r[3].shortcut,2);
    assert.equal(r[4].shortcut,249);
    assert.equal(r[5].shortcut,undefined);
    assert.deepEqual(r[7].click,[370,74]);
    r=simulate([{}, {keys:[enter]}, {}, {keys:[key(12)]}, {keys:[key(43)]}, {}, {pad:{buttons:4}}]);
    assert.deepEqual(r[4].click,[300,74]);
    assert.deepEqual(r[6].click,[300,74]);
}
r=simulate([{touch:[tap(410,265)]},{},{touch:[tap(225,249),tap(88,230)]},
    {touch:[tap(225,249)]},{touch:[tap(225,249),tap(288,249)]},{},
    {touch:[tap(310,249),tap(215,249)]},{},{touch:[tap(144,249)]}],false);
assert.equal(r[2].shortcut,0);
assert.equal(r[2].arg,66);
assert.equal(r[3].shortcut,undefined);
assert.equal(r[4].shortcut,229);
assert.equal(r[6].shortcut,229);
assert.equal(r[8].arg,16|(144<<9)|(249<<18));
r=simulate([{touch:[tap(410,265)]},{},{touch:[tap(90,227),tap(142,191)]},
    {touch:[tap(90,227),tap(142,191)]}, {}, {touch:[tap(142,191)]}, {},
    {touch:[tap(90,227),tap(157,221)]}],false);
assert.equal(r[2].arg,2);
assert(r[2].cmd&8192 && r[3].cmd&8192 && r[4].cmd&8192);
assert(!(r[5].cmd&8192));
assert(r[7].cmd&4096 && r[7].arg===66);
const prime=tap(139,94,2), target=tap(302,152,7), aimArg=(302<<9)|(152<<18);
r=simulate([start,{}, {touch:[prime,target]}, {touch:[target,tap(476,40,2)]},
    {touch:[target]}, {}, {touch:[target]}, {touch:[tap(140,94,7)]}, {},
    finger(165,94), finger(136,94), {}, finger(127,119), {}, finger(165,119), {}],false);
assert.deepEqual(r[2].throwAt,[139,94]);
for (const t of [2,3,4]) {
    assert.equal(r[t].arg,aimArg);
    assert.equal(r[t].cmd & 0xfc000,t===4?0:16384);
}
assert.equal(r[6].arg,aimArg|16);
assert.equal(r[7].throwAt,undefined);
assert.deepEqual(r[9].throwAt,[165,94]);
assert.equal(r[10].throwAt,undefined);
assert.equal(r[10].arg,0);
assert.equal(r[12].cmd&0xfc000,262144);
assert.equal(r[14].cmd&0xfc000,524288);
r=simulate([change,{},start,{},finger(136,94),{}],false);
assert.equal(r[4].throwAt,undefined);
assert.equal(r[4].arg,16|(136<<9)|(94<<18));
console.log(process.argv.includes("--touch") ? "Toque sem HID OK" : "HID OK: teclado, mouse, controle, zonas mortas, clique duplicado, loja, pausa e toque sem permissao");
