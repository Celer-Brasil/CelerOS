// Contrato do loop ES5 com o modulo nativo. Nenhum acesso real ao cartao.
const fs = require("fs"), vm = require("vm"), assert = require("assert");
const source = fs.readFileSync(__dirname + "/app/main.js", "utf8");
function simulate(broken) {
    const frames = [0,0,1,1,2,2,3,4,0], loads = [], errors = [];
    let tick = -1, shown = 0, released = false;
    const System = {
        appDir: () => "/sd/apps/FreeHeroes",
        getInfo: () => ({board:"guition-s31",hasNative:true}),
        screenWidth: () => 1024, screenHeight: () => 600, setNativeCanvas: () => true,
        nativeLoad(file,kb) { assert.equal(kb,301); return 1; },
        nativeLoadFile(h,off,file) {
            if (off) {
                assert.equal(off,300*1024);
                return 180;
            }
            loads.push(file);
            return file.endsWith("city.bin") ? 307200 : 225280;
        },
        nativeCall(h,id,cmd,arg) {
            if (cmd === -7) return frames[tick];
            if (cmd === -8) return broken && frames[tick]===1 ? 0 : 1;
            if (cmd < 0) return 1;
            return ++tick === frames.length ? 2 : 1;
        },
        nativeScreen() { shown++; return 1; },
        nativeFree() { released = true; },
        getTouches: () => [], millis: () => 20, print: s => errors.push(s),
        keepAwake(){}, exitApp(){}, delay(){}, fillScreen(){}, setTextColor(){}, drawString(){}, present(){}
    };
    vm.runInNewContext(source,{System}, {timeout:1000});
    assert(released);
    assert.equal(shown,broken ? 2 : frames.length);
    assert.deepStrictEqual(loads,(broken ? ["city","map"] : ["city","map","vale","tide","ash","city"])
        .map(n => "/sd/freeheroes/v030/" + n + ".bin"));
    if (broken) assert(errors.length===1 && errors[0].includes("map.bin"));
    else assert.deepStrictEqual(errors,[]);
}
simulate(false);
simulate(true);
console.log("Cache de cenas e falha de leitura no SD: OK");
