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
            // O harness nao renderiza o teclado nativo. Simula os eventos
            // acoplados abaixo da faixa de campos reservada pelo Croqui.
            var buffer = '', sys = env.System;
            sys.keypadOpen = function(opts) {
                if (env.open || opts.hint !== 'num' || opts.field !== false) throw Error('sessao invalida');
                buffer = opts.initial || '';
                env.open = true;
                return true;
            };
            sys.keypadClose = function() { env.open = false; };
            sys.keypadText = function() { return buffer; };
            sys.keypadRect = function() { return {x:0,y:134,w:240,h:186}; };
            sys.keypadPoll = function() {
                var t = env.UI.touch();
                if (!t.released || t.y < 252) return null;
                var c = '1234567890<+x.'.charAt(Math.floor(t.x / 70));
                if (c === 'x') { env.open = false; return {type:'cancel'}; }
                if (c === '+') return {type:'enter',text:buffer};
                buffer = c === '<' ? buffer.slice(0,-1) : buffer + c;
                return {type:'change'};
            };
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
            if (c === ',') h.tap(90, 173);
            else h.tap(35 + 70 * '1234567890<+x.'.indexOf(c), 320);
        });
    }
    function box(h, w, d) {
        type(h, w + '+' + d + '+'); h.tap(956, 550);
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
    check('cota entre vertices de 12 m afastada 2 m', list[1] && list[1].kind === 'dim' &&
          G.stats(list[1]).length === 1200 && list[1].lock === 1200 && list[1].off === 200);
    check('DXF em metros com camadas e texto', dxf && dxf.indexOf('TERRENO') >= 0 &&
          dxf.indexOf('COTAS') >= 0 && dxf.indexOf('12.00 m') >= 0 && /EOF\r\n$/.test(dxf));
    var exact = run(function(h) {
        h.pushPrompt(['Obra']);
        h.tap(831, 340); box(h, '12,50', '20');
        h.tap(195, 560); h.tap(899, 285); box(h, '3', '4');
        h.tap(320, 560); h.tap(899, 285); type(h, '5,75+');
        h.tap(680, 175); h.tap(952, 550); // atalho de 90 graus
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
        h.tap(954, 288); type(h, '7'); h.tap(748, 96);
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
    var offset = run(function(h) {
        h.pushPrompt(['Recuo']);
        h.tap(450, 556); h.swipe(106, 338, 306, 338);
        h.tap(895, 288); type(h, '1,25+'); h.tap(885, 200); h.tap(921, 550);
        h.tap(570, 560); h.tap(895, 288); type(h, '2+'); h.tap(921, 550);
        h.tap(760, 32); h.tap(570, 32);
    });
    var setback = read(offset, 'Recuo')[0];
    check('afastamento exato, inverter lado, editar e desfazer', !offset.env.open && setback &&
          setback.off === -125 && G.same(setback.p[0], [100,500]) && G.same(setback.p[1], [1100,500]));
    var swap = run(function(h) {
        h.pushPrompt(['Troca']);
        h.tap(831, 340); type(h, '1.2<5+2+'); h.tap(883, 405);
        h.tap(900, 138); type(h, '9x'); h.tap(920, 550); h.tap(570, 32);
    });
    var swapped = read(swap, 'Troca')[0];
    check('ponto, apagar, trocar lados e cancelar o campo sem perder o valor', swapped &&
          G.same(swapped.p[2], [200,150]) && !swap.env.open);
    var middle = run(function(h) {
        h.pushPrompt(['Metade']);
        h.tap(831, 340); box(h, '12,5', '20');
        h.tap(450, 556); h.tap(293, 425); h.tap(390, 425);
        h.tap(880, 287); h.tap(429, 171); type(h, '1,25+'); h.tap(885, 548);
        h.tap(577, 32);
    });
    var half = read(middle, 'Metade')[1];
    check('ponto medio fora da grade e sinal antes dos digitos', half &&
          G.stats(half).length === 625 && half.off === -125);
    var linked = run(function(h) {
        h.pushPrompt(['Vinculo', 'Depois', 'Depois']);
        h.tap(310,550); h.swipe(106,338,306,338);
        h.tap(426,550); h.tap(890,285); h.swipe(206,338,206,298);
        h.tap(540,550); h.swipe(306,338,366,338);
        h.tap(570,32); h.tap(390,32); h.tap(469,32); h.tap(390,112);
        h.swipe(388,324,411,324); h.tap(570,32); h.tap(650,32);
    });
    var first = read(linked,'Vinculo'), after = read(linked,'Depois');
    check('arrastar o lado cria cota associativa e editar a ponta move a linha',
          first.length === 2 && first[1].refs && first[1].off === 200 && G.stats(first[0]).length === 1300 &&
          G.same(first[1].p[1],first[0].p[1]));
    check('reabre vinculos, move a linha inteira e exporta cota atualizada',
          after.length === 2 && !G.same(first[0].p[0],after[0].p[0]) && G.same(after[0].p[0],after[1].p[0]) &&
          after[1].refs && /13.00 m/.test(linked.env.FS.readTextFile(dir+'Depois.dxf')));
    var topEdge = run(function(h) {
        h.pushPrompt(['Topo','Solta']);
        h.tap(191,560); h.swipe(186,338,346,218);
        h.tap(426,550); h.tap(890,285); h.tap(264,218); h.tap(260,178);
        h.tap(540,550); h.swipe(186,218,146,218); h.tap(570,32);
        h.tap(175,178); h.tap(945,288); h.tap(570,32);
    });
    var top = read(topEdge,'Topo')[1], detached = read(topEdge,'Solta')[1];
    check('lado de comodo acompanha canto virtual sem trocar as pontas',
          top && top.off === -200 && top.refs && G.same(top.p[0],[1300,1100]) && G.same(top.p[1],[300,1100]));
    check('soltar preserva a cota sem vinculos', detached && !detached.refs && G.stats(detached).length === 1000);
    var blue = run(function(h) {
        h.pushPrompt(['Maior','Original','Maior','Maior']);
        h.tap(831,340); box(h,'12','20');
        h.tap(386,463); type(h,'14,25+'); h.tap(905,550);
        h.tap(575,32); h.tap(760,32); h.tap(575,32); h.tap(866,32); h.tap(650,32);
    });
    var enlarged = read(blue,'Maior');
    check('editar a cota azul cria restricao e substitui a cota automatica',
          enlarged.length === 2 && enlarged[1].lock === 1425 && G.dimensioned(enlarged)[0][0] && G.same(enlarged[0].p[2],[1425,2000]) && G.stats(enlarged[0]).area === 2850000);
    check('desfaz e refaz planta e cota automatica no DXF',read(blue,'Original')[0].p[2][0] === 1200 &&
          /14.25 m/.test(blue.env.FS.readTextFile(dir+'Maior.dxf')));
    var orange = run(function(h) {
        h.pushPrompt(['Parede']);
        h.tap(191,560); h.swipe(186,338,346,218);
        h.tap(426,550); h.swipe(264,218,264,178);
        h.tap(264,178); type(h,'7,5+'); h.tap(951,246); h.tap(900,550);
        h.tap(894,147); type(h,'9+'); h.tap(900,481); h.tap(575,32);
    });
    var wall = read(orange,'Parede');
    check('tocar no valor laranja e fixar B move A, cancelar a nova previa preserva o vinculo',
          wall.length === 2 && wall[1].refs && wall[1].off === -200 &&
          G.same(wall[1].p[1],[500,1100]) && G.same(wall[1].p[0],[1250,1100]) && G.stats(wall[0]).area === 450000);
    var creation = run(function(h) {
        h.pushPrompt(['Nova','Volta']);
        h.tap(310,550); h.swipe(106,338,306,338);
        h.tap(426,550); h.tap(200,338); h.tap(870,149); type(h,'0+5+'); h.tap(900,550);
        h.tap(570,32); h.tap(760,32); h.tap(570,32);
    });
    var created = read(creation,'Nova');
    check('valor lateral da cota pendente cria e ajusta em uma unica operacao',
          created.length === 2 && G.stats(created[0]).length === 500 && created[1].refs && created[1].lock === 500 &&
          read(creation,'Volta').length === 1 && creation.log.indexOf('De 0,01 a 10000 m') >= 0);
    var pin = run(function(h) {
        h.pushPrompt(['Travado','Solto','Recuperado']);
        h.tap(831,340); box(h,'12','20');
        h.tap(386,463); h.tap(485,173); h.tap(900,550); h.tap(570,32);
        h.tap(390,32); h.tap(470,32); h.tap(400,112);
        h.tap(950,345); // exclusao do terreno perderia as referencias
        h.tap(735,550); h.tap(897,475); h.tap(280,118);
        h.tap(900,395); h.tap(900,550); h.tap(570,32);
        h.tap(760,32); h.tap(570,32);
    });
    var pinned = read(pin,'Travado'), loose = read(pin,'Solto'), recovered = read(pin,'Recuperado');
    check('trava azul persiste e substitui a automatica sem mudar o lote',
          pinned.length === 2 && pinned[1].lock === 1200 && G.dimensioned(pinned)[0][0] &&
          G.valid({version:1,items:pinned}) && G.stats(pinned[0]).area === 2400000);
    check('nao apaga a origem, lista destrava e desfazer restaura a trava',
          /12,00 m travada/.test(pin.log.join(' ')) && loose.length === 2 && !loose[1].lock &&
          loose[1].refs && recovered.length === 2 && recovered[1].lock === 1200);
    var compare = run(function(h) {
        h.pushPrompt(['Atual','Antes']);
        h.tap(310,550); h.swipe(106,338,306,338);
        h.tap(426,550); h.swipe(205,338,205,298);
        h.tap(205,298); type(h,'8+');
        h.tap(640,32); h.tap(900,550); h.tap(640,32); h.tap(900,550);
        h.tap(840,285); type(h,'1+'); h.tap(900,550);
        h.tap(570,32); h.tap(760,32); h.tap(570,32);
    });
    var now = read(compare,'Atual'), prior = read(compare,'Antes');
    check('comparar nao aplica a previa e o afastamento preserva a trava',
          compare.log.indexOf('Planta original') >= 0 && now.length === 2 && now[1].lock === 800 &&
          now[1].off === 100 && prior[1].off === 200 && prior[1].lock === 800);
    var dragRooms = run(function(h) {
        h.pushPrompt(['Juntos','Separados']);
        h.tap(190,555); h.swipe(186,338,346,218); h.swipe(346,338,506,218);
        h.tap(535,555); h.swipe(346,338,386,338); h.tap(570,32);
        h.tap(760,32); h.tap(834,480); h.swipe(346,338,386,338); h.tap(570,32);
    });
    var together = read(dragRooms,'Juntos'), apart = read(dragRooms,'Separados');
    check('Unir ajusta a parede comum em um gesto e desligar permite separar',
          together.length === 2 && together[0].p[1][0] === 1500 && together[1].p[0][0] === 1500 &&
          apart.length === 2 && apart[0].p[1][0] !== apart[1].p[0][0]);
    var resizeDim = require('./resize'), C = require('./constraints')(G);
    var relation = run(function(h) {
        h.pushPrompt(['Iguais','Sem','DeVolta','Reaberto']);
        h.tap(310,550); h.swipe(106,338,306,338); h.swipe(106,238,206,238);
        h.tap(735,550); h.tap(890,320); h.tap(205,338); h.tap(155,238); h.tap(900,550);
        h.tap(570,32);
        h.tap(735,550); h.tap(890,320); h.tap(900,420); h.tap(180,110); h.tap(900,550);
        h.tap(570,32); h.tap(760,32); h.tap(570,32);
        h.tap(390,32); h.tap(470,32); h.tap(240,112); h.tap(570,32);
    });
    function project(name) { return JSON.parse(relation.env.FS.readTextFile(dir+name+'.json')); }
    var eq = project('Iguais');
    check('Mais > Restricoes iguala as linhas pela primeira medida',
          eq && eq.rules.length === 1 && eq.rules[0].kind === 'equal' &&
          G.stats(eq.items[0]).length === 1000 && G.stats(eq.items[1]).length === 1000);
    check('remover, desfazer e reabrir recuperam a relacao',
          !project('Sem').rules.length && project('DeVolta').rules.length === 1 &&
          project('Reaberto').rules.length === 1 && !C.issue(eq.items,eq.rules));
    var touching = run(function(h) {
        h.pushPrompt(['Unidas']);
        h.tap(310,550); h.swipe(106,338,306,338); h.swipe(306,338,306,238);
        h.tap(735,550); h.tap(890,320); h.tap(888,334);
        h.tap(306,338); h.tap(306,338); h.tap(900,550); h.tap(570,32);
    });
    var joined = JSON.parse(touching.env.FS.readTextFile(dir+'Unidas.json'));
    check('dois toques em pontas sobrepostas unem linhas distintas', joined && joined.rules[0] &&
          joined.rules[0].kind === 'co' && joined.rules[0].a[0] !== joined.rules[0].b[0]);
    var containers = [500,1044,1500].map(function(x,i) {
        return {kind:'room',p:[[x,100],[x+(i === 1 ? 200 : 244),1319]]};
    });
    function bound(list,a,b) {
        return G.withLock({p:[G.anchor(list,a),G.anchor(list,b)],refs:[a,b],off:226},true);
    }
    containers.push(bound(containers,[1,2],[2,3]),bound(containers,[0,2],[1,3]),bound(containers,[2,2],[2,3]));
    var relations = [{kind:'equal',a:[0,0],b:[1,0]},{kind:'equal',a:[1,0],b:[2,0]}];
    function widths(list,cm) {
        return list && list.slice(0,3).every(function(e) {
            return e.p[1][0]-e.p[0][0] === cm && e.p[0][1] === 100 && e.p[1][1] === 1319;
        }) && list[3].lock === 300 && list[4].lock === 300 && list[5].lock === cm &&
            !C.issue(list,relations) && G.valid({version:1,items:list});
    }
    var unbound = containers.slice(0,4);
    unbound[3] = G.withLock(unbound[3],false);
    var moveGap = resizeDim(G,unbound,3,unbound[3],300,0,true);
    check('vao isolado protege a largura mesmo sem cota no comodo',
          moveGap.items[2].p[1][0]-moveGap.items[2].p[0][0] === 244 && moveGap.items[3].lock === 300);
    var gap = resizeDim(G,containers,3,containers[3],300,0,true);
    check('alterar o vao desloca o modulo inteiro sem estreitar o vizinho',
          gap.items && gap.items[2].p[0][0] === 1544 && gap.items[2].p[1][0] === 1788 && containers[3].lock === 256);
    var corrected = C.solve(gap.items,relations,{prefer:[[0,0],[0,1]]}).items;
    check('tres containers de 2,44 com dois vaos travados de 3 m',
          widths(corrected,244) && corrected[2].p[0][0] === 1588);
    var equalFirst = C.solve(containers,relations,{prefer:[[0,0],[0,1]]}).items;
    var reverse = resizeDim(G,equalFirst,3,equalFirst[3],300,1,true,true,C,relations);
    check('igualdade antes do vao e B fixa preservam os tres modulos',
          widths(reverse.items,244) && G.same(reverse.items[2].p[0],equalFirst[2].p[0]));
    var wider = resizeDim(G,corrected,5,corrected[5],255,0,true,true,C,relations);
    check('uma unica largura controla as tres sem perder as folgas',
          wider.count === 3 && widths(wider.items,255) && corrected[5].lock === 244);
    var over = corrected.concat([bound(corrected,[0,0],[0,1])]);
    check('duas larguras incompativeis bloqueiam a alteracao sem modificar a planta',
          !!resizeDim(G,over,5,over[5],255,0,true,true,C,relations).error && widths(over,244));
    var axes = [{kind:'line',p:[[0,0],[300,400]]}];
    axes.push(bound(axes,[0,0],[0,1]));
    var pinOrigin = {kind:'fix',a:[0,0],p:[0,0]}, horizontal = {kind:'h',a:[0,0],b:[0,1]};
    var vertical = {kind:'v',a:[0,0],b:[0,1]};
    var flat = C.solve(axes,[pinOrigin,horizontal]).items;
    var upright = C.solve(flat,[pinOrigin,vertical]).items;
    check('horizontal e vertical giram em torno do ponto fixo mantendo o comprimento',
          G.same(flat[0].p[1],[500,0]) && G.same(upright[0].p[1],[0,500]) && upright[1].lock === 500);
    var oblique = C.solve([{kind:'line',p:[[0,0],[244,0]]},{kind:'line',p:[[0,0],[500,500]]}],
          [relations[0]],{prefer:[[0,0],[0,1],[1,0]]}).items;
    check('igual encurta a diagonal ate a leitura correta em centimetros',
          oblique && Math.round(G.stats(oblique[1]).length) === 244 &&
          Math.abs(oblique[1].p[1][0]-oblique[1].p[1][1]) <= 1);
    check('restricoes contraditorias e referencias invalidas sao recusadas',
          !!C.solve(flat,[horizontal,vertical]).error && !!C.issue(flat,[{kind:'fix',a:[2,0],p:[0,0]}]) &&
          !!C.solve(G.follow([{kind:'line',p:[[0,0],[0,0]]},axes[1]]),[horizontal]).error);
    var pair = [flat[0],{kind:'line',p:[[150,80],[150,220]]}];
    var coincident = {kind:'co',a:[1,0],b:[0,1]}, on = {kind:'on',a:[1,0],b:[0,0]};
    var corner = C.solve(pair,[coincident],{prefer:[[0,1]]}).items;
    var foot = C.solve(pair,[on],{prefer:[[0,0],[0,1]]}).items;
    check('coincidente une vertices e ponto na linha projeta no segmento',
          G.same(corner[1].p[0],[500,0]) && G.same(foot[1].p[0],[150,0]));
    check('remocao protege a origem e reindexa as regras sem alterar o historico',
          C.remove([on],1) === null && C.remove([relations[1]],0)[0].b[0] === 1 && relations[1].b[0] === 2);
    var base = [{kind:'room',p:[[0,0],[500,400]],name:'Sala'},
                {kind:'room',p:[[500,50],[900,300]]},
                {kind:'dim',p:[[0,0],[500,0]],refs:[[0,0],[0,1]],off:-50},
                {kind:'dim',p:[[500,50],[900,50]],refs:[[1,0],[1,1]],off:15}];
    var original = JSON.stringify(base);
    var shared = resizeDim(G,base,2,base[2],625,0,true);
    var single = resizeDim(G,base,2,base[2],625,0,false);
    var lockedBase = base.slice();
    lockedBase[3] = G.withLock(base[3],true);
    var linkedRoom = resizeDim(G,lockedBase,2,base[2],625,0,true);
    check('a trava desloca a parede oposta do vizinho ao editar outra cota',
          linkedRoom.count === 2 && linkedRoom.items[1].p[1][0] === 1025 &&
          linkedRoom.items[3].lock === 400 && G.stats(linkedRoom.items[3]).length === 400);
    var moveWall = resizeDim.roomDrag(G,lockedBase,{i:0,j:1});
    check('trava bloqueia arrasto conflitante e permite mover na outra direcao',
          !!moveWall([625,0]).error && !moveWall([500,20]).error && !moveWall([500,0]).error);
    var newLock = resizeDim(G,lockedBase,3,lockedBase[3],350,0,true);
    check('editar a propria cota atualiza a trava sem mutar o original',
          newLock.dim.lock === 350 && lockedBase[3].lock === 400 && G.valid({version:1,items:newLock.items}));
    check('recusa trava divergente ou sem as duas referencias',
          !G.valid({version:1,items:[{kind:'dim',p:[[0,0],[400,0]],off:0,lock:400}]}) &&
          !G.valid({version:1,items:[base[0],{kind:'dim',p:base[2].p,refs:base[2].refs,off:0,lock:200}]}));
    check('parede parcial comum acompanha a edicao e recalcula a cota vizinha',
          shared.count === 2 && G.stats(shared.items[3]).length === 275 && shared.items[0].name === 'Sala' &&
          G.valid({version:1,items:shared.items}));
    check('desligar unioes isola o objeto e a previa nunca altera o original',
          single.count === 1 && G.stats(single.items[3]).length === 400 && JSON.stringify(base) === original);
    check('bloqueia o colapso e a inversao do comodo vizinho',
          resizeDim(G,base,2,base[2],900,0,true).error && resizeDim(G,base,2,base[2],1100,0,true).error);
    var field = {kind:'lot',p:[[0,0],[2000,0],[2300,1100],[1500,1600],[-400,1600],[-400,500]]};
    var depth = {kind:'dim',p:[[1500,1600],[1500,0]],off:174,refs:[[0,3],[0,0,'perp']]};
    var north = resizeDim(G,[field,depth],1,depth,1850,1,true);
    var south = resizeDim(G,[field,depth],1,depth,1850,0,true);
    check('perpendicular altera o topo ou a base do lote irregular sem perder o afastamento',
          north.items[0].p[4][1] === 1850 && south.items[0].p[1][1] === -250 &&
          south.dim.off === 174 && G.valid({version:1,items:north.items}));
    var slant = {kind:'line',p:[[0,0],[200,200]]};
    var diagonal = {kind:'dim',p:slant.p,refs:[[0,0],[0,1]],off:0};
    var resultDiagonal = resizeDim(G,[slant,diagonal],1,diagonal,500,0,true);
    check('diagonal arredondada exibe o valor digitado ao centimetro',
          Math.round(G.stats(resultDiagonal.dim).length) === 500);
    var partial = {kind:'dim',p:[[0,0],[250,0]],refs:[[0,0],[0,0,0.5]],off:-50};
    var halfMoving = resizeDim(G,[base[0],partial],1,partial,300,0,true);
    var halfFixed = resizeDim(G,[base[0],partial],1,partial,300,1,true);
    check('cota parcial redimensiona o lado mesmo fixando o ponto medio',
          halfMoving.items[0].p[1][0] === 600 && halfFixed.items[0].p[0][0] === -50 &&
          halfFixed.items[0].p[1][0] === 550 && halfFixed.dim.p[1][0] === 250);
    var free = {kind:'dim',p:[[0,0],[500,0]],off:-50};
    var detachedPlan = resizeDim(G,[base[0],free],1,free,800,0,true);
    check('cota livre nao cria vinculo por coincidencia',
          detachedPlan.items[0] === base[0] && G.stats(detachedPlan.dim).length === 800);
    function chooseOffset(h) {
        h.tap(735,550); h.tap(890,105);
    }
    var parallel = run(function(h) {
        h.pushPrompt(['Paralela','Original','Refeita','Paralela']);
        h.tap(310,550); h.swipe(106,338,506,338);
        chooseOffset(h); h.tap(300,338); type(h,'1,25+');
        h.tap(900,210); h.tap(901,550); h.tap(570,32);
        h.tap(760,32); h.tap(570,32); h.tap(871,32); h.tap(570,32); h.tap(656,32);
    });
    var pair = read(parallel,'Paralela');
    check('Offset por teclado com virgula e inversao preserva a linha original',
          pair.length === 2 && G.same(pair[0].p[0],[100,500]) &&
          G.same(pair[1].p[0],[100,375]) && G.same(pair[1].p[1],[2100,375]));
    check('paralela independente no historico e na camada LINHAS do DXF',
          read(parallel,'Original').length === 1 && JSON.stringify(read(parallel,'Refeita')) === JSON.stringify(pair) &&
          parallel.env.FS.readTextFile(dir+'Paralela.dxf').indexOf('LINHAS\r\n10\r\n1.00000\r\n20\r\n3.75000') >= 0);
    var boundary = run(function(h) {
        h.pushPrompt(['Recuo','Antes','Depois']);
        h.tap(186,550); h.swipe(106,338,506,138);
        chooseOffset(h); h.swipe(300,338,300,308); h.tap(895,332);
        h.tap(900,550); h.tap(570,32);
        h.tap(760,32); h.tap(570,32); h.tap(871,32); h.tap(570,32);
    });
    var inset = read(boundary,'Recuo');
    check('arrasto de 1,50 m para dentro cria contorno fechado sem duplicar o comodo',
          inset.length === 5 && inset[0].kind === 'room' && G.same(inset[1].p[0],[250,650]) &&
          G.same(inset[3].p[0],[1950,1350]) && inset.slice(1).every(function(e,i) {
              return e.kind === 'line' && G.same(e.p[1],inset[1+(i+1)%4].p[0]);
          }));
    check('contorno inteiro em uma operacao de desfazer e refazer',
          read(boundary,'Antes').length === 1 && JSON.stringify(read(boundary,'Depois')) === JSON.stringify(inset));
    var refused = run(function(h) {
        h.pushPrompt(['Mantido']);
        h.tap(186,550); h.swipe(106,338,506,138);
        chooseOffset(h); h.tap(300,338); type(h,'0+6+'); h.tap(890,332);
        h.tap(900,550); h.tap(890,480); h.tap(570,32);
    });
    check('bloqueia zero e recuo que inverte as paredes, cancelar preserva o projeto',
          refused.log.indexOf('De 0,01 a 10000 m') >= 0 &&
          refused.log.some(function(s) { return s.indexOf('O contorno não cabe') === 0; }) &&
          read(refused,'Mantido').length === 1);
    var trim = run(function(h) {
        h.pushPrompt(['Corte','Inteira','Duas']);
        h.tap(310,550); h.swipe(106,338,506,338);
        h.swipe(206,238,206,438); h.swipe(406,238,406,438);
        h.tap(733,550); h.tap(890,160); h.tap(300,338); h.tap(570,32);
        h.tap(760,32); h.tap(570,32); h.tap(871,32);
        h.tap(894,288); h.tap(156,338); h.tap(570,32);
    });
    var cut = read(trim,'Corte'), split = read(trim,'Duas');
    check('Mais e Trim removem so o intervalo entre os dois limites',
          cut.length === 4 && G.same(cut[0].p[1],[600,500]) && G.same(cut[3].p[0],[1600,500]));
    check('desfazer e refazer o Trim em uma etapa e dividir o trecho restante',
          read(trim,'Inteira').length === 3 && split.length === 5 && G.same(split[0].p[1],[350,500]) &&
          G.same(split[4].p[0],split[0].p[1]));
    var D = require('./drafting')(G,{screen:function(p) { return p; }, world:function(x,y) { return [x,y]; }});
    var source = {kind:'line',p:[[0,0],[1000,0]]};
    var follower = {kind:'dim',p:source.p,off:40,refs:[[0,0],[0,1]]};
    var fence = {kind:'room',p:[[300,-50],[500,50]]};
    var scene = [source,follower,fence];
    var fixedLine = [source,G.withLock(follower,true),fence];
    var offset = require('./offset'), side = D.pick(fixedLine,100,0,'edge');
    var extra = offset(G,fixedLine,side,125,false);
    check('Offset preserva a trava e nao copia cotas', extra.items.length === 4 &&
          extra.items[1] === fixedLine[1] && !G.lockIssue(extra.items) && !extra.items[3].refs);
    var inclined = D.pick([slant],100,100,'edge');
    check('diagonais mantem inclinacao, comprimento e distancia perpendicular ao cm',
          [-120,-2,1,2,75].every(function(d) {
              var e = offset(G,[slant],inclined,d,false).items[1];
              return G.stats(e).length === G.stats(slant).length &&
                  e.p[1][0]-e.p[0][0] === 200 && e.p[1][1]-e.p[0][1] === 200 &&
                  Math.round(G.cross(inclined.a,inclined.b,e.p[0])/G.stats(slant).length) === d;
          }));
    var concave = {kind:'lot',p:[[0,0],[0,600],[300,600],[300,300],[600,300],[600,0]]};
    var inner = offset(G,[concave],{i:0},-50,true);
    var outer = offset(G,[concave],{i:0},50,true);
    check('reentrancia em terreno horario com afastamento interno e externo',
          G.same(inner.items[4].p[0],[250,250]) && G.same(outer.items[4].p[0],[350,350]) &&
          offset(G,[concave],{i:0},-160,true).error);
    var fullPlan = [];
    while (fullPlan.length < 78) fullPlan.push(fence);
    check('limite antes de incluir qualquer lado e coordenadas fora da folha',
          offset(G,fullPlan,{i:0},5,true).error && offset(G,[slant],inclined,0,false).error &&
          offset(G,[source],{i:0,a:[0,20],b:[400,20]},1000000,false).error);
    var fixedSplit = D.apply(fixedLine,D.plan(fixedLine,303,2,'split',50));
    var fixedTrim = D.apply(fixedLine,D.plan(fixedLine,100,1,'trim',50));
    check('Split conserva extremos travados e Trim conflitante e recusado',
          fixedSplit[1].lock === 1000 && G.valid({version:1,items:fixedSplit}) && !!G.lockIssue(fixedTrim));
    var resultSplit = D.apply(scene,D.plan(scene,303,2,'split',50));
    check('Split prioriza o cruzamento e distribui vinculos nas duas linhas',
          G.same(resultSplit[0].p[1],[300,0]) && resultSplit[1].refs[1][0] === 3 &&
          G.valid({version:1,items:resultSplit}) && source.p[1][0] === 1000);
    var shortened = D.apply(scene,D.plan(scene,100,1,'trim',50));
    check('Trim encurta a linha cotada ate a parede', G.stats(shortened[1]).length === 700 &&
          G.same(shortened[1].p[0],[300,0]));
    check('recusa corte sem limite, fora da linha e divisao no extremo',
          D.plan([source],100,0,'trim',50).error && D.plan(scene,150,40,'split',50).error &&
          D.plan(scene,0,0,'split',50).error);
    var terrain = {kind:'lot',p:[[0,0],[500,0],[500,300],[0,300]]};
    var lotDim = {kind:'dim',p:[[250,0],[500,300]],off:20,refs:[[0,0,0.5],[0,2]]};
    var divided = D.apply([terrain,lotDim],D.plan([terrain,lotDim],200,0,'split',50));
    check('Split insere vertice no terreno e remapeia ponto medio e canto',
          divided[0].p.length === 5 && G.stats(divided[0]).area === 150000 &&
          divided[1].refs[0][1] === 1 && divided[1].refs[1][1] === 3 && G.same(divided[1].p[0],[250,0]));
    var perpendicular = D.target(scene,200,4,[350,50],false);
    var gap = {kind:'dim',p:[[350,50],perpendicular.p],refs:[null,perpendicular.ref],off:10};
    var changed = G.follow([null,G.translate(source,0,-100),{kind:'dim',p:gap.p,off:10,refs:[null,[1,0,'perp']]}]);
    check('projecao perpendicular e exclusao anterior preservam a referencia correta',
          G.same(perpendicular.p,[350,0]) && G.same(changed[1].p[1],[350,-100]) && changed[1].refs[1][0] === 0);
    check('apagar a origem congela as pontas e rejeita vinculos invalidos no arquivo',
          !G.follow([null,follower,fence])[0].refs && !G.valid({version:1,items:[follower]}) &&
          !G.valid({version:1,items:[fence,follower]}));
    var search = run(function(h, env) {
        h.pushPrompt(['outra', 'SUL', 'Copia']);
        var plan = {version:1,items:[{kind:'line',p:[[0,0],[400,0]]}]};
        env.FS.writeTextFile(env.FS.appData() + 'A.json', '{');
        env.FS.writeTextFile(dir + 'Casa sul.json', JSON.stringify(plan));
        h.tap(468, 33); h.tap(880, 133); h.tap(880, 133); h.tap(390, 112); h.tap(576, 32);
    });
    check('buscar projeto por parte do nome, sem diferenciar maiusculas',
          search.log.indexOf('Nenhum projeto encontrado.') >= 0 && read(search, 'Copia').length === 1);
    var bad = run(function(h, env) {
        env.FS.writeTextFile(env.FS.appData() + 'ruim.json', '{');
        h.tap(470, 32); h.tap(400, 112);
        h.pushPrompt(['Teste']);
        h.tap(831, 340); type(h, '0+');
        h.tap(750, 98); // cancelar entrada invalida
        h.tap(831, 340); type(h, '10'); h.tap(530, 171); h.tap(955, 550);
        env.FS.writeTextFile = function() { return false; };
        h.tap(570, 32);
    });
    check('recusa arquivo invalido, largura zero e avisa se nao gravou',
          /Projeto inválido[\s\S]*De 0,01[\s\S]*100,00 m²[\s\S]*Falha ao gravar/.test(bad.log.join(' ')));
    var A = require('./agent');
    function rejectsLocked(op) {
        try { A.proposal(fixedLine,JSON.stringify({ops:[op]}),G); }
        catch (err) { return err.message === 'trava'; }
        return false;
    }
    check('IA conhece a trava e nao pode apagar, soltar ou distorcer a medida',
          JSON.parse(A.request(fixedLine,0,'Mover').messages[1].content).objetos[1].trava_m === 10 &&
          rejectsLocked({op:'remove',id:2}) && rejectsLocked({op:'remove',id:1}) &&
          rejectsLocked({op:'set',id:1,kind:'line',p:[[0,0],[12,0]]}));
    var aiMove = A.proposal([fence,source,{kind:'dim',p:source.p,off:40,refs:[[1,0],[1,1]]}],
        JSON.stringify({ops:[{op:'remove',id:1},{op:'set',id:2,kind:'line',p:[[0,0],[12,0]]}]}),G);
    check('edicao por IA atualiza geometria e renumera cotas da previa',
          aiMove.index === 0 && aiMove.items[1].refs[1][0] === 0 && aiMove.items[1].p[1][0] === 1200);
    var oneSide = {kind:'dim',p:[terrain.p[0],terrain.p[3]],off:35,refs:[[0,0],[0,3]]};
    var marked = G.dimensioned([terrain,oneSide]);
    check('cota vinculada substitui somente a automatica do mesmo lado',
          marked[0][3] && !marked[0][0] && !marked[0][1] && !marked[0][2]);
    var room = {op:'add', kind:'room', p:[[1,2],[5.25,7]], name:'Sala'};
    var lot = {op:'add', kind:'lot', p:[[0,0],[12,0],[12,20],[0,20]]};
    var answer = JSON.stringify({ops:[lot, room]});
    var original = A.proposal([], answer, G).items;
    var patch = A.proposal(original, JSON.stringify({ops:[
        {op:'remove', id:1}, {op:'set', id:2, kind:'room', p:[[1,2],[7,7]], name:'Sala'},
        {op:'add', kind:'dim', p:[[1,2],[7,2]], off:-0.75}
    ]}), G);
    var req = A.request(original, 1, 'Amplie a sala');
    var input = JSON.parse(req.messages[1].content);
    check('modelo e contexto em metros, com selecao e sem mutar a planta',
          req.model === '~deepseek/deepseek-flash-latest' && req.provider === 'openrouter' &&
          input.selecionado === 2 && input.objetos[1].p[1][0] === 5.25 &&
          original.length === 2 && original[1].p[1][0] === 525 &&
          patch.items[0].p[1][0] === 700 && patch.items[1].off === -75);
    check('rejeita a proposta inteira se uma operacao falhar', [
        {op:'remove',id:3}, {op:'run',id:1}, {op:'add',kind:'line',p:[[0,0],['2',1]]},
        {op:'add',kind:'lot',p:[[0,0],[5,5],[0,6],[6,0]]},
        {op:'add',kind:'room',p:[[0,0],[0,4]]}
    ].every(function(op) {
        try { A.proposal(original, JSON.stringify({ops:[room,op]}), G); }
        catch (e) { return original.length === 2; }
        return false;
    }));
    function online(h, env) {
        env.Net.hasToken = function(k) { return k === 'openrouter'; };
        env.Net.isConnected = function() { return true; };
        h.setAiResponse({ok:true,content:answer});
    }
    var ai = run(function(h, env) {
        online(h, env);
        h.pushPrompt(['Lote com uma sala', null, 'IA']);
        h.tap(307, 30); h.tap(950, 552);
        h.tap(880, 420); // cancelar revisao preserva a proposta
        h.tap(881, 357); h.tap(881, 357); h.tap(890, 553);
        h.tap(760, 32); h.tap(877, 32); h.tap(570, 32);
    });
    check('texto, comparar, aplicar, desfazer e refazer o lote todo',
          ai.log.indexOf('Original') !== -1 && read(ai, 'IA').length === 2 &&
          ai.env.__harness.aiChats[0].indexOf('Lote com uma sala') >= 0);
    function speech(h, env, words) {
        online(h, env);
        env.System.getAPILevel = function() { return 68; };
        var start = env.Mic.start;
        env.Mic.start = function(opts) {
            env.options = opts;
            return start(opts);
        };
        // O sistema sinaliza o fim da fala. Mic.stop ainda precisa ler o WAV.
        env.Mic.recording = function() { return false; };
        env.AI.transcribe = function(o, cb) {
            env.language = o.language;
            env.audio = o.audio;
            env.setTimeout(function() { cb({ok:true,text:words}); }, 0);
            return true;
        };
        h.tap(218, 30);
    }
    var dictated = run(function(h, env) {
        speech(h, env, 'Um lote de doze por vinte');
    });
    check('um toque pede pausa nativa, transcreve em pt e gera uma previa',
          dictated.env.options.silenceMs === 900 && dictated.env.options.ms === 10000 &&
          !dictated.env.__harness.mic.on && dictated.env.language === 'pt' &&
          /^UklGR/.test(dictated.env.audio) && dictated.log.indexOf('Prévia') >= 0 &&
          dictated.env.__harness.aiChats.length === 1 &&
          dictated.env.__harness.aiChats[0].indexOf('Um lote de doze por vinte') >= 0);
    var muted = run(function(h, env) { speech(h, env, '   '); });
    check('transcricao vazia nao aciona o agente', !muted.env.__harness.aiChats.length &&
          muted.log.join(' ').indexOf('Não entendi') >= 0);
    var cancelled = run(function(h, env) {
        speech(h, env, 'Nao enviar');
        env.Mic.recording = function() { return true; };
        h.tap(890, 488);
    });
    check('cancelar a escuta libera o microfone sem transmitir',
          !cancelled.env.__harness.mic.on && !cancelled.env.audio && !cancelled.env.__harness.aiChats.length);
    var late = run(function(h, env) {
        speech(h, env, 'Ignorar');
        env.AI.transcribe = function(o, cb) {
            env.setTimeout(function() { cb({ok:true,text:'Ignorar'}); }, 500);
            return true;
        };
        env.AI.cancel = function() { env.aborted = true; };
        env.setTimeout(function() { h.tap(890, 488); }, 300);
    });
    check('cancelar a transcricao ignora resultado atrasado', late.env.aborted && !late.env.__harness.aiChats.length);
    var unavailable = run(function(h, env) {
        speech(h, env, 'Crie uma sala');
        var chat = env.AI.chat, tries = 0;
        env.AI.chat = function(o, cb) { return tries++ > 0 && chat(o, cb); };
    });
    check('espera o slot do STT sem duplicar o chat',
          unavailable.log.indexOf('Prévia') >= 0 && unavailable.env.__harness.aiChats.length === 1);
    var silent = run(function(h, env) {
        speech(h, env, 'Ignorar');
        env.Mic.stop = function() { return new Array(426729).join('A'); };
    });
    check('dez segundos sem voz nao sao enviados', !silent.env.audio &&
          silent.log.join(' ').indexOf('Não ouvi') >= 0);
    var fallback = run(function(h, env) {
        speech(h, env, 'Desenhe uma sala');
        env.System.getAPILevel = function() { return 67; };
        env.Mic.recording = function() { return true; };
        var started = env.System.millis();
        env.Mic.level = function() { return env.System.millis() - started < 600 ? 20 : 0; };
    });
    check('API 67 encerra por nivel de audio', fallback.log.indexOf('Prévia') >= 0);
    var offline = run(function(h, env) {
        env.AI.transcribe = undefined;
        env.Net.hasToken = function() { return false; };
        h.tap(307, 30); h.tap(890, 421); h.tap(890, 485); h.tap(950, 552);
    });
    check('chave ausente e API sem STT nao acionam microfone nem agente',
          !offline.env.__harness.mic.on && !offline.env.__harness.aiChats.length &&
          offline.log.join(' ').indexOf('Chaveiro') >= 0);
    var legacy = run(function(h, env) {
        env.Net.hasToken = undefined;
        h.pushPrompt(['Manual']);
        h.tap(307, 30); h.tap(831, 340); box(h, '12', '20'); h.tap(570, 32);
    });
    check('sem chaveiro mantem o editor manual e orienta a atualizar',
          legacy.log.join(' ').indexOf('API 66') >= 0 && read(legacy, 'Manual').length === 1);
};
