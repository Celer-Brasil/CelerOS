// O emulador padrao usa o vidro quadrado do SmartDisplay.
exports.wire = function(env) {
    env.System.screenWidth = function() { return env.__nativeCanvas ? 1024 : 240; };
    env.System.screenHeight = function() { return env.__nativeCanvas ? 600 : 320; };
};

exports.suite = function(runApp, check) {
    console.log('Croqui CAD (S31):');
    var G = require('./geometry'), dir = '/local/data/celeros.croqui/';
    function run(script) {
        var r = runApp('hub_apps/Croqui/main.js', function(env) {
            exports.wire(env);
            var h = env.__harness;
            env.setTimeout(function() { throw {harnessStop: true}; }, 4000);
            h.tap(390, 32); // Novo
            script(h, env);
        });
        check('app termina sem erro', !r.err, r.err);
        return r;
    }
    function read(r, name) {
        var doc = JSON.parse(r.env.FS.readTextFile(dir + name + '.json'));
        return doc && doc.items || [];
    }
    var drawn = run(function(h) {
        h.pushPrompt(['Lote', 'Lote']);
        h.tap(86, 438); h.tap(326, 438); h.tap(326, 138); h.tap(86, 138); h.tap(86, 438);
        h.tap(680, 560); h.swipe(326, 138, 366, 138);
        h.tap(760, 32); h.tap(878, 32); // desfazer e refazer o arrasto
        h.tap(540, 560); // cota de tres toques com encaixe nos vertices
        h.tap(87, 437); h.tap(324, 440); h.tap(210, 400);
        h.tap(570, 32); h.tap(656, 32);
        h.tap(390, 32); h.tap(470, 32); h.tap(400, 112); // novo, abrir, primeiro arquivo
    });
    var list = read(drawn, 'Lote'), dxf = drawn.env.FS.readTextFile(dir + 'Lote.dxf');
    check('lote de 12 x 15 m antes da edicao', drawn.log.indexOf('180,00 m²') !== -1);
    check('arrasto, historico e reabertura do trapezio', list.length === 2 &&
          G.stats(list[0]).area === 1950000 && drawn.log.lastIndexOf('195,00 m²') > drawn.log.lastIndexOf('Projeto salvo: Lote'));
    check('cota independente de 12 m afastada 2 m', list[1] && list[1].kind === 'dim' &&
          G.stats(list[1]).length === 1200 && list[1].off === 200);
    check('DXF em metros com camadas e texto', dxf && dxf.indexOf('TERRENO') >= 0 &&
          dxf.indexOf('COTAS') >= 0 && dxf.indexOf('12.00 m') >= 0 && /EOF\r\n$/.test(dxf));
    var exact = run(function(h) {
        h.pushPrompt(['12,50', '20', '3', '4', '5.75', '90', 'Obra']);
        h.tap(831, 340); // lote retangular
        h.tap(230, 560); h.tap(899, 285); // ambiente
        h.tap(380, 560); h.tap(899, 285); // linha por angulo
        h.tap(570, 32);
    });
    var plan = read(exact, 'Obra');
    check('retangulo em metros com virgula e perimetro', plan.length === 3 &&
          G.stats(plan[0]).area === 2500000 && G.stats(plan[0]).length === 6500);
    check('ambiente e linha por angulo', plan.length === 3 && G.stats(plan[1]).area === 120000 &&
          G.same(plan[2].p[1], [0, 575]));
    check('rejeita lote cruzado com area assinada nao nula',
          !!G.error({kind: 'lot', p: [[0,0],[30,30],[0,30],[15,0]]}));
    check('rejeita ponto repetido e dados corrompidos',
          !!G.error({kind: 'line', p: [[0,0],[0,0]]}) && !G.valid({version: 1, items: [null]}));
    var bad = run(function(h, env) {
        env.FS.writeTextFile(env.FS.appData() + 'ruim.json', '{');
        h.tap(470, 32); h.tap(400, 112);
        h.pushPrompt(['-1', '10', '10', 'Teste']);
        h.tap(831, 340); h.tap(831, 340);
        env.FS.writeTextFile = function() { return false; };
        h.tap(570, 32);
    });
    check('recusa arquivo invalido, medida negativa e avisa se nao gravou',
          /Projeto inválido[\s\S]*Informe de 0,01[\s\S]*100,00 m²[\s\S]*Falha ao gravar/.test(bad.log.join(' ')));
};
