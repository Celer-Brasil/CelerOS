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
            env.setTimeout(function() { throw {harnessStop: true}; }, 7000);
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
    function type(h, value) {
        value.split('').forEach(function(c) {
            var n = '123456789,0<'.indexOf(c);
            h.tap(823 + 75 * (n % 3), 312 + Math.floor(n / 3) * 57);
        });
    }
    function box(h, w, d) {
        type(h, w); h.tap(900, 156); type(h, d); h.tap(956, 550);
    }
    var drawn = run(function(h) {
        h.pushPrompt(['Lote', 'Lote']);
        h.tap(86, 438); h.tap(326, 438); h.tap(326, 138); h.tap(86, 138); h.tap(86, 438);
        h.tap(570, 560); h.swipe(326, 138, 366, 138);
        h.tap(760, 32); h.tap(878, 32); // desfazer e refazer o arrasto
        h.tap(445, 560); // cota de tres toques com encaixe nos vertices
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
        h.pushPrompt(['Obra']);
        h.tap(831, 340); box(h, '12,50', '20');
        h.tap(195, 560); h.tap(899, 285); box(h, '3', '4');
        h.tap(320, 560); h.tap(899, 285); type(h, '5,75');
        h.tap(867, 253); h.tap(952, 550); // atalho de 90 graus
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
    var edits = run(function(h) {
        h.pushPrompt(['Ateliê', 'Arrasto', 'Arrasto']);
        h.tap(196, 560); h.swipe(186, 338, 346, 218);
        h.tap(578, 560); h.tap(252, 286); h.tap(828, 284);
        h.swipe(266, 278, 306, 258);
        h.tap(834, 342); h.tap(765, 28); // duplicar e desfazer
        h.tap(571, 32); h.tap(646, 30);
    });
    var rooms = read(edits, 'Arrasto');
    check('arrasto cria comodo, selecao pelo interior, nome e translacao',
          rooms.length === 1 && rooms[0].name === 'Ateliê' && G.same(rooms[0].p[0], [700,600]) &&
          G.stats(rooms[0]).area === 480000);
    check('nome do comodo em ASCII no DXF',
          /Atelie/.test(edits.env.FS.readTextFile(dir + 'Arrasto.dxf')));
    var lines = run(function(h) {
        h.pushPrompt(['Traços']);
        h.tap(327, 552); h.tap(830, 480);
        h.swipe(106, 338, 336, 308);
        h.tap(106, 178); h.tap(694, 556); h.swipe(206, 200, 246, 220);
        h.tap(694, 556); h.tap(154, 338);
        h.swipe(300, 216, 800, 220); // soltar fora cancela
        h.tap(572, 30);
    });
    var trace = read(lines, 'Traços');
    check('orto horizontal e vertical, mover preserva o ponto inicial',
          trace.length === 2 && G.same(trace[0].p[1], [1250,500]) &&
          G.same(trace[1].p[0], [100,1300]) && G.same(trace[1].p[1], [100,600]));
    var resize = run(function(h) {
        h.pushPrompt(['Reforma']);
        h.tap(191, 561); h.swipe(186, 338, 346, 218);
        h.tap(565, 560); h.tap(260, 277); h.tap(954, 288); box(h, '3,75', '4');
        h.tap(954, 288); type(h, '7'); h.tap(828, 559);
        h.tap(570, 32);
    });
    var result = read(resize, 'Reforma');
    check('redimensiona com virgula e cancelar a previa mantem a area',
          result.length === 1 && G.stats(result[0]).area === 150000);
    var adjust = run(function(h) {
        h.pushPrompt(['Ajustado']);
        h.tap(831, 340); box(h, '12', '20');
        h.tap(565, 560); h.tap(384, 285); h.tap(867, 282); box(h, '15', '20');
        h.tap(571, 32);
    });
    var resized = read(adjust, 'Ajustado');
    check('altera medidas do lote existente sem criar outro',
          resized.length === 1 && G.stats(resized[0]).area === 3000000);
    var dims = run(function(h) {
        h.pushPrompt(['Cotas']);
        h.tap(450, 556); h.swipe(106, 338, 306, 338); h.tap(206, 298);
        h.tap(569, 560); h.swipe(208, 298, 208, 238);
        h.tap(571, 32);
    });
    var moved = read(dims, 'Cotas');
    check('reposiciona a linha de cota sem alterar os extremos',
          moved.length === 1 && moved[0].off === 500 &&
          G.same(moved[0].p[0], [100,500]) && G.same(moved[0].p[1], [1100,500]));
    var bad = run(function(h, env) {
        env.FS.writeTextFile(env.FS.appData() + 'ruim.json', '{');
        h.tap(470, 32); h.tap(400, 112);
        h.pushPrompt(['Teste']);
        h.tap(831, 340); box(h, '0', '5');
        h.tap(822, 556); // cancelar entrada invalida
        h.tap(831, 340); type(h, '10'); h.tap(875, 255); h.tap(955, 550);
        env.FS.writeTextFile = function() { return false; };
        h.tap(570, 32);
    });
    check('recusa arquivo invalido, largura zero e avisa se nao gravou',
          /Projeto inválido[\s\S]*De 0,01[\s\S]*100,00 m²[\s\S]*Falha ao gravar/.test(bad.log.join(' ')));
};
