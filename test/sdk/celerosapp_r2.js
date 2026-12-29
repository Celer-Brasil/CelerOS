// Testes da rodada 2 do CelerKit (UI kit 2.0): style/icons/widgets/rows,
// lista rica (A.list.view), gauge/stepper/card do form e safe area. Os
// gates de descoberta/tamanho/d.ts/versao/docs continuam no celerosapp_r1.
// Plugado no test/sdk/run.js:
//   require('./celerosapp_r2.js')(check);

'use strict';
var fs = require('fs');
var path = require('path');

var ROOT = path.resolve(__dirname, '..', '..');
var ENGINE_DIR = path.join(ROOT, 'tools', 'sdk', 'engine');
var jsstrip = require(path.join(ROOT, 'tools', 'sdk', 'lib', 'jsstrip.js'));

module.exports = function (check) {
    var harness = require('../js_harness/run.js');

    function fresh(mods, setup) {
        var env = harness.makeEnv();
        env.__pkg = 'celeros.teste';
        if (setup) setup(env);
        var req = harness.makeRequire(ENGINE_DIR, env);
        var A = req('celeros.app');
        (mods || []).forEach(function (m) {
            req(m.indexOf('.') >= 0 ? m : 'celeros.app.' + m);
        });
        A.init();
        return { A: A, env: env, S: env.System, H: env.__harness, U: env.UI, req: req };
    }
    function tap(env, x, y) {
        env.__harness.pushTouch([{ x: x, y: y, touched: true },
                                 { x: x, y: y, touched: false }]);
    }
    function frames(c, n, fn) {
        for (var i = 0; i < n; i++) {
            var full = c.U.begin(c.A.T.bg);
            fn(full, i);
            c.U.end(60);
        }
    }
    // A API 70 mapeia todo o 240x320 na altura util. O kit reserva somente
    // a origem do gesto na barra automatica, sem descontar a fixa duas vezes.
    [0, 548, 600].forEach(function (height) {
        var c = fresh(['layout', 'widgets'], function (env) {
            env.System.getInfo = function () {
                return { screenW: 1024, screenH: 600, appHeight: height || undefined,
                         navigationBarHeight: height ? 52 : undefined };
            };
        });
        var a = c.A.init({ navigation: true }), caps = a.caps.probe();
        var b = a.layout.bounds({ top: 40, bottom: 8 });
        var g = height === 600 ? 7 : 0;
        check('navegacao: margem e aspecto com altura ' + height,
              a.gesture === g && a.L.bottom === 312 - g && b.y + b.h === 308 - g &&
              caps.screenH === 600 && caps.h === (height || 600) &&
              a.layout.widthForHeight(320) === Math.round(caps.h * 240 / 1024));
        var calls = 0;
        c.U.header = function (title, o) { calls++; return o.back; };
        frames(c, 2, function (full, i) {
            var result = a.widgets.header('Detalhes', { full: full, back: !i });
            check('navegacao: Voltar no cabecalho ' + height + '/' + i,
                  result.back === (!!height && !i) && result.action === null);
        });
        check('navegacao: sem destino falso na raiz ' + height, calls === (height ? 1 : 0));
    });
    (function () {
        var called = 0;
        var r = harness.runApp('data/apps/Touch Test/main.js', function (env) {
            env.__navHeight = 48;
            env.System.topbarText = env.System.topbarButtons = env.System.topbarPop = function () {
                throw Error('faixa duplicada');
            };
            var draw = env.System.drawString;
            env.System.drawString = function (text) {
                if (text === 'Toques 10') called++;
                return draw.apply(this, arguments);
            };
            env.__harness.tap(144, 16);
            env.__harness.tap(212, 16);
        });
        check('navegacao: +10 no canvas, sem contar o dedo do botao nem criar topbar', !r.err && called, r.err);
    })();
    [[240, 320, 0], [410, 502, 24], [480, 480, 0], [800, 480, 0], [1024, 600, 0]].forEach(function (size) {
        var ctx = fresh(['panels'], function (env) {
            env.System.getInfo = function () { return { screenW: size[0], screenH: size[1], inset: size[2] }; };
        });
        var area = ctx.A.layout.bounds({ top: 40 });
        var panes = ctx.A.panels.split(area, 90, 40);
        var a = panes.summary, l = panes.list, b = panes.action, k = ctx.A.panels.scale();
        check('panels: colunas e rodape ' + size[0], panes.wide === (size[0] >= 800) &&
              b.y + b.h === area.y + area.h && a.x === b.x && b.w === a.w &&
              l.x + l.w === area.x + area.w && (panes.wide ?
              l.x >= a.x + a.w + 6 && l.h === area.h && a.y + a.h + 6 === b.y :
              l.y === a.y + 96 && l.y + l.h + 6 === b.y));
        check('panels: raio fisico ' + size[0], Math.abs(k.x * size[0] / 240 - k.y * size[1] / 320) < 0.001);
        var closed = false;
        tap(ctx.env, 120, b.y + 20);
        frames(ctx, 3, function (full) {
            if (ctx.A.panels.detail('detail', area, full, [{ s: 'Texto', role: 'title' },
                    { s: new Array(45).join('Detalhes com rolagem. ') }])) closed = true;
        });
        check('panels: toque fecha detalhe ' + size[0], closed);
    });

    function size(m) {
        return jsstrip.strip(fs.readFileSync(path.join(ENGINE_DIR, m + '.js'))).length;
    }
    function faltam(obj, txt, pre) {
        var out = [];
        Object.keys(obj).forEach(function (k) {
            if (k.charAt(0) === '_') return;
            if (!new RegExp('\\b' + k + '\\b').test(txt)) out.push(pre + k);
        });
        return out;
    }

    console.log('SDK CelerKit rodada 2 (UI kit 2.0: style/icons/widgets/rows):');

    // ================================================================ style
    var c = fresh(['style']);
    check('style: version e tokens vivos', c.A.style.version === '1.1.1' &&
          c.A.style.T.radius === 10 && c.A.style.T.card !== undefined);
    c.A.style.preset('flat');
    check('style: preset flat (raio 6, sem sombra/gradiente)',
          c.A.style.T.radius === 6 && c.A.style.T.shadow === 0 &&
          c.A.style.T.grad === false);
    c.A.style.preset('paper');
    check('style: preset paper (fundo claro)',
          c.A.style.T.bg === c.S.color(242, 238, 228));
    c.A.style.preset('soft');
    check('style: preset soft volta ao tema', c.A.style.T.radius === 10 &&
          c.A.style.T.grad === true);

    c = fresh(['style'], function (env) {
        env.System.getInfo = function () { return { inset: 24, shape: 'rounded' }; };
    });
    var L = c.A.L;
    check('style: A.L respeita o inset do vidro redondo',
          L.x === 20 && L.w === 200 && L.top === 48 && L.bottom === 300,
          JSON.stringify(L));
    var ct = c.A.style.content();
    check('style: content() usa a safe area', ct.x === 20 && ct.w === 200 && ct.h === 252,
          JSON.stringify(ct));

    c = fresh(['style']);
    var fg = 0;
    c.S.fillGradient = function () { fg++; };
    var cr = c.A.style.card(10, 50, 100, 60, {
        full: true, grad: true,
        draw: function (r) { r._seen = 1; }
    });
    check('style: card devolve content rect (pad 10) e fecha sozinho',
          cr.x === 20 && cr.y === 60 && cr.w === 80 && cr.h === 40 &&
          cr.bg === c.A.style.T.card, JSON.stringify(cr));
    check('style: card gradiente so no frame cheio (1 chamada)', fg === 1, String(fg));
    cr = c.A.style.card(10, 50, 100, 60, { full: false, grad: true });
    check('style: card sem full nao redesenha o gradiente', fg === 1, String(fg));

    var st = c.A.style.stack(10, 20, 100, { gap: 4 });
    var y1 = st.next(20).y, y2 = st.next(10).y;
    check('style: stack encadeia com gap', y1 === 20 && y2 === 44 &&
          st.end() === 34, JSON.stringify([y1, y2, st.end()]));

    var layout = fresh(['layout']).A.layout;
    var area = layout.bounds({ pad: 0 });
    check('layout: sem margem ocupa todo o canvas', area.x === 0 && area.y === 0 &&
          area.w === 240 && area.h === 320 && layout.columns(area, 200, 6) === 1);
    var panel = fresh(['layout'], function (env) {
        env.System.getInfo = function () { return { screenW: 480, screenH: 480 }; };
    }).A.layout;
    area = panel.bounds({ top: 40, bottom: 48 });
    check('layout: vidro quadrado comporta duas colunas no mesmo canvas virtual',
          area.y === 44 && area.h === 224 && panel.columns(area, 200, 6) === 2);
    var watch = fresh(['layout'], function (env) {
        env.System.getInfo = function () { return { screenW: 410, screenH: 502, inset: 24 }; };
    }).A.layout;
    area = watch.bounds({ top: 40 });
    check('layout: cantos do relogio e rodape em escalas diferentes',
          area.x === 24 && area.w === 192 && area.y === 44 && area.y + area.h === 293 &&
          watch.columns(area, 200, 6) === 1);
    var wide = fresh(['layout', 'icons'], function (env) {
        env.System.getInfo = function () { return { screenW: 1024, screenH: 600 }; };
    });
    var grid = wide.A.layout, pane = grid.bounds({ top: 40 });
    var form = grid.constrain(pane, 736);
    check('layout: S31 com quatro colunas, leitura centralizada e unidade fisica',
          grid.columns(pane, 200, 4) === 4 && form.w === 172 && form.x === 34 &&
          pane.w === 232 && grid.widthForHeight(32) === 14);
    var diag;
    wide.S.drawWideLine = function (x, y, a, b) { diag = [x, y, a, b]; };
    wide.A.icons.draw('close', 20, 50, 24);
    check('icons: diagonais do X com a mesma projecao nos dois eixos do S31',
          diag && Math.abs(Math.abs(diag[2] - diag[0]) * 1024 / 240 -
                           Math.abs(diag[3] - diag[1]) * 600 / 320) < 0.01);
    // Regressao da tela real de Ajustes: a segunda coluna deve ser tocavel
    // e levar ao mesmo formulario que o item de seguranca da lista compacta.
    var menu = {}, opened = false, frame = 0;
    var settings = harness.runApp('data/apps/Settings/main.js', function (env) {
        var info = env.System.getInfo(), ui = env.UI;
        env.System.getInfo = function () {
            return Object.assign({}, info, { screenW: 1024, screenH: 600, board: 'guition-s31' });
        };
        var label = ui.text, end = ui.end;
        ui.text = function (s, x, y) {
            if (!frame) menu[s] = [x, y];
            if (frame > 2 && s === 'Tokens de serviços e IA') opened = true;
            return label.apply(this, arguments);
        };
        ui.end = function () {
            frame++;
            if (frame === 2 && menu['Segurança']) {
                env.__harness.tap(menu['Segurança'][0], menu['Segurança'][1] + 3);
            }
            if (frame > 10) throw { harnessStop: true };
            return end.apply(this, arguments);
        };
    });
    var first = menu['Wi-Fi'], second = menu.Bluetooth, fourth = menu['Segurança'];
    check('layout: Ajustes em duas colunas com estado no S31 e o toque abre Seguranca',
          !settings.err && first && second && fourth && first[1] === second[1] &&
          first[0] < 120 && second[0] > 120 && second[0] === fourth[0] && second[1] < fourth[1] &&
          menu.Chaveiro && menu.Chaveiro[1] > fourth[1] && opened, String(settings.err || JSON.stringify(menu)));

    // O botao dentro da linha do Hardware Lab deve capturar o toque
    // sem tambem acionar o prompt numerico da linha.
    [[240, 320], [410, 502, 24], [1024, 600]].forEach(function (size) {
        var servo, plus, prompts = 0, changes = [], count = 0;
        var lab = harness.runApp('open_apps/apps/Hardware Lab/main.js', function (env) {
            var info = env.System.getInfo(), ui = env.UI;
            env.System.gpio = {};
            env.System.getInfo = function () {
                return Object.assign({}, info, { screenW: size[0], screenH: size[1], inset: size[2] || 0 });
            };
            env.System.prompt = function () { prompts++; return null; };
            var label = ui.text, button = ui.button, end = ui.end;
            ui.text = function (s, x, y) {
                if (s === 'Servo' && !servo) servo = [x + 4, y + 4];
                if (String(s).indexOf('GPIO ') === 0 && changes[changes.length - 1] !== s) changes.push(s);
                return label.apply(this, arguments);
            };
            ui.button = function (s, x, y, w, h) {
                if (s === '+' && !plus) plus = [x + (w >> 1), y + (h >> 1)];
                return button.apply(this, arguments);
            };
            ui.end = function () {
                count++;
                if (count === 2 && servo) env.__harness.tap(servo[0], servo[1]);
                if (count === 7 && plus) env.__harness.tap(plus[0], plus[1]);
                if (count > 13) throw { harnessStop: true };
                return end.apply(this, arguments);
            };
        });
        check('layout: Hardware Lab incrementa o pino uma vez em ' + size[0],
              !lab.err && prompts === 0 && changes.length === 2 &&
              Number(changes[1].slice(5)) === Number(changes[0].slice(5)) + 1,
              String(lab.err || JSON.stringify([servo, plus, changes, prompts])));
    });

    var odd = { x: 3, y: 7, w: 33, h: 28 };
    var a = layout.cell(odd, 4, 3, 0, 3), b = layout.cell(odd, 4, 3, 1, 3);
    var last = layout.cell(odd, 4, 3, 11, 3);
    var tiny = layout.cell({ x: 0, y: 0, w: 4, h: 1 }, 4, 1, 3, 8);
    check('layout: grade fecha nas duas bordas, inclusive com gap excessivo',
          a.x === odd.x && a.y === odd.y && b.x === a.x + a.w + 3 &&
          last.x + last.w === 36 && last.y + last.h === 35 && tiny.x === 3 && tiny.w === 1);
    var rejected = false;
    try { layout.cell(odd, 4, 3, 12); } catch (err) { rejected = err.name === 'RangeError'; }
    check('layout: indice fora da grade recusado', rejected);

    // ================================================================ icons
    c = fresh(['icons']);
    var arcs = 0;
    c.S.fillArc = function () { arcs++; };
    c.A.icons.draw('wifi', 0, 0, 16);
    check('icons: wifi desenha 2 arcos', arcs === 2, String(arcs));
    check('icons: mapa cobre os 12 nomes',
          Object.keys(c.A.icons.map).length >= 12,
          Object.keys(c.A.icons.map).join(','));
    var si = fresh(['style', 'icons']);
    check('style.icon: delega ao celeros.app.icons quando adotado',
          !!si.A.style.icon('star', 0, 0, 16));

    // ================================================================ widgets
    c = fresh(['style', 'icons', 'widgets']);
    tap(c.env, 20, 20);       // voltar
    tap(c.env, 218, 20);      // acao wifi (asz=28 -> x 204..232)
    var acts = [];
    frames(c, 14, function (full) {
        var h = c.A.widgets.header('Rede', {
            full: full, back: true,
            actions: [{ icon: 'wifi', id: 'wifi' }]
        });
        if (h.back) acts.push('back');
        if (h.action) acts.push(h.action);
    });
    check('widgets: header devolve back e action', acts[0] === 'back' &&
          acts[1] === 'wifi', JSON.stringify(acts));

    c = fresh(['widgets'], function (env) {
        env.System.getInfo = function () { return { inset: 24 }; };
    });
    var headerText = [];
    var originalText = c.U.text;
    c.U.text = function (s, x, y, opts) {
        headerText.push({ x: x, w: opts.w });
        return originalText(s, x, y, opts);
    };
    frames(c, 1, function (full) {
        c.A.widgets.header('Um título muito comprido', { sub: 'Um subtítulo comprido', full: full });
    });
    check('widgets: titulo e subtitulo cabem entre os cantos sem sobreposicao',
          headerText[0].x >= 24 && headerText[1].x === 216 &&
          headerText[0].x + headerText[0].w < headerText[1].x - headerText[1].w);

    c = fresh(['style', 'icons', 'widgets']);
    tap(c.env, 60, 60);
    var hit = false;
    frames(c, 8, function () {
        if (c.A.widgets.button('OK', 20, 40, 80, 40, { icon: 'check' })) hit = true;
    });
    check('widgets: botao com icone responde ao tap', hit === true);

    c = fresh(['style', 'icons', 'widgets']);
    var rb = 0;
    c.S.fillArc = function () { rb++; };
    var rf = c.A.widgets.ring(120, 100, 40, 0.5, { label: '50%' });
    check('widgets: ring pinta trilho+arco e devolve a fracao',
          rb === 2 && rf === 0.5, JSON.stringify([rb, rf]));

    c = fresh(['style', 'icons', 'widgets']);
    tap(c.env, 120, 40);      // acima do sheet
    var fechou = false;
    frames(c, 10, function (full) {
        if (c.A.widgets.sheet('s', { open: true, full: full, h: 160, title: 'T' },
                              function () {}) === 'close') fechou = true;
    });
    check('widgets: sheet fecha no toque fora', fechou === true);

    // ================================================================ list.view
    c = fresh(['style', 'icons', 'list']);
    tap(c.env, 120, 80 + 2 + 2 * 36 + 18);   // linha 2 (B), depois da secao
    var picked = -1;
    var itens = [{ section: 'S' }, { label: 'A', value: 'a' },
                 { label: 'B', value: 'b', icon: 'star' }];
    frames(c, 8, function () {
        var p = c.A.list.view('l', 20, 80, 200, 120, itens, { row: 36 });
        if (p >= 0) picked = p;
    });
    check('list.view: secao nao conta e o tap pega a linha certa',
          picked === 2, String(picked));

    // Grade com numero impar de itens: a coluna direita, a folga entre
    // colunas e a parte de uma linha fora da janela tem alvos distintos.
    function pickGrid(x, y) {
        var grid = fresh(['list']), selection = -1;
        tap(grid.env, x, y);
        frames(grid, 5, function () {
            var index = grid.A.list.view('grade', 20, 80, 200, 60,
                                         ['A', 'B', 'C'], { row: 36, columns: 2 });
            if (index >= 0) selection = index;
        });
        return selection;
    }
    check('list.view: grade mapeia coluna e linha ao indice original',
          pickGrid(160, 98) === 1 && pickGrid(55, 128) === 2);
    check('list.view: espaco entre colunas, celula vazia e rodape nao selecionam',
          pickGrid(120, 98) === -1 && pickGrid(160, 128) === -1 && pickGrid(55, 145) === -1);

    // widget nativo dentro da linha consome o tap (a linha nao dispara)
    c = fresh(['style', 'icons', 'list']);
    tap(c.env, 200, 80 + 2 + 18);   // toggle da linha 0 (x 168..212)
    var rowHit = -1, tog = false;
    frames(c, 8, function () {
        var p = c.A.list.view('w', 20, 80, 200, 120,
            [{ label: 'A' }, { label: 'B' }], {
                row: 36,
                widget: function (it, x, y, w, h) {
                    if (it.label === 'A') {
                        tog = c.U.toggle(x + w - 50, y + 6, tog, { id: 3 });
                    }
                }
            });
        if (p >= 0) rowHit = p;
    });
    check('list.view: widget nativo consome o tap (linha nao dispara)',
          rowHit === -1 && tog === true, JSON.stringify([rowHit, tog]));

    // ================================================================ form/rows
    c = fresh(['style', 'icons', 'list', 'form', 'rows']);
    var n = 3;
    var rows = c.A.form.card('Grupo', [
        c.A.form.gauge('Barra', function () { return 50; },
                       { min: 0, max: 100 }),
        c.A.form.stepper('Nivel', function () { return n; },
                         function (v) { n = v; }, { min: 0, max: 10, step: 1 })
    ]);
    check('form: card achata secao + rows', rows.length === 3 &&
          rows[0].k === 'secao' && rows[1].k === 'gauge' && rows[2].k === 'stepper',
          JSON.stringify(rows.map(function (r) { return r.k; })));
    var painted = -1;
    frames(c, 4, function () {
        painted = c.A.list.view('f', 20, 60, 200, 120, rows,
                               { row: 36, paintRow: c.A.rows.formRow });
    });
    check('rows: gauge/stepper desenham no list.view sem erro', painted === -1,
          String(painted));

    var measured = [], savedText = c.env.UI.text;
    c.env.UI.text = function (s, x, y, o) { measured.push([s, x, o.w]); };
    c.A.rows.formRow({ k: 'info', label: 'Estado', right: 'OK' }, 48, 50, 144, 36);
    c.env.UI.text = savedText;
    check('rows: valor curto libera a largura do rotulo no formulario centralizado',
          measured[0][2] >= c.env.UI.measure('Estado') &&
          measured[0][1] + measured[0][2] <= measured[1][1] - measured[1][2], JSON.stringify(measured));

    // ---- regressao: linha de DUAS linhas (rotulo + legenda) empilhada
    // As fracoes .24/.55 do rowH punham a legenda em cima do rotulo nas
    // linhas curtas (Regras 32, A.form 36) — no 4848 o corpo mede 19 e a
    // legenda 14 no espaco virtual. O shim padrao mede 8/8 e nao reproduz
    // o bug, entao aqui as metricas do 4848 entram na mao.
    function doisTextos(mods, rowH, formRow) {
        var cx = fresh(mods, function (env) {
            env.System.fontHeight = function (font) { return font === 1 ? 14 : 19; };
            env.__txt = [];
            var ot = env.UI.text;
            env.UI.text = function (s, x, y, o) {
                env.__txt.push({ s: String(s), y: y });
                return ot.apply(env.UI, arguments);
            };
        });
        frames(cx, 4, function () {
            var o = { row: rowH };
            if (formRow) o.paintRow = cx.A.rows.formRow;
            cx.A.list.view('d2', 20, 60, 200, 120,
                           formRow ? [{ k: 'action', label: 'R', sub: 'S' }]
                                   : [{ label: 'R', sub: 'S' }], o);
        });
        var achar = function (s) {
            for (var i = 0; i < cx.env.__txt.length; i++) {
                if (cx.env.__txt[i].s === s) return cx.env.__txt[i].y;
            }
            return null;
        };
        return { lab: achar('R'), sub: achar('S') };
    }
    [32, 36, undefined].forEach(function (rh) {
        var r = doisTextos(['style', 'icons', 'list'], rh);
        check('list.view: legenda ABAIXO do rotulo (row ' + (rh || 'auto') + ')',
              r.lab !== null && r.sub !== null && r.sub - r.lab >= 19,
              JSON.stringify([r.lab, r.sub]));
    });
    var fr = doisTextos(['style', 'icons', 'list', 'form', 'rows'], 36, true);
    check('rows.formRow: legenda ABAIXO do rotulo (row 36)',
          fr.lab !== null && fr.sub !== null && fr.sub - fr.lab >= 19,
          JSON.stringify([fr.lab, fr.sub]));

    // ================================================================ d.ts + size
    var dts = {};
    ['celeros.app.style', 'celeros.app.icons', 'celeros.app.widgets',
     'celeros.app.rows'].forEach(function (m) {
        dts[m] = fs.readFileSync(path.join(ENGINE_DIR, m + '.d.ts'), 'utf8');
    });
    var d = fresh(['style', 'icons', 'widgets', 'rows']);
    var miss = faltam(d.A.style, dts['celeros.app.style'], 'A.style.')
        .concat(faltam(d.A.icons, dts['celeros.app.icons'], 'A.icons.'))
        .concat(faltam(d.A.widgets, dts['celeros.app.widgets'], 'A.widgets.'))
        .concat(faltam(d.A.rows, dts['celeros.app.rows'], 'A.rows.'));
    check('ui 2.0: d.ts cobre todo membro publico de style/icons/widgets/rows',
          miss.length === 0, miss.join(', '));

    var big = [];
    ['celeros.app.style', 'celeros.app.icons', 'celeros.app.widgets',
     'celeros.app.rows', 'celeros.app.list', 'celeros.app.form'].forEach(function (m) {
        var n2 = size(m);
        if (n2 > 6144) big.push(m + '=' + n2);
    });
    check('ui 2.0: cada modulo novo <= 6 KB stripped', big.length === 0,
          big.join(', '));

    // Projecao do tabuleiro e inversa do toque no mesmo espaco fisico.
    [[240, 320, 0], [320, 240, 0], [410, 502, 24], [480, 480, 0],
     [800, 480, 0], [1024, 600, 0]].forEach(function (size) {
        var ctx = fresh(['board'], function (env) {
            env.System.getInfo = function () {
                return { screenW: size[0], screenH: size[1], inset: size[2] };
            };
        });
        var name = 'board ' + size[0] + 'x' + size[1] + ': ';
        var v = ctx.A.board.fit({ x: 8, y: 42, w: 216, h: 216 }, true);
        var f = v.field, a = v.area, rects = [];
        var sx = size[0] / ctx.S.screenWidth(), sy = size[1] / ctx.S.screenHeight();
        check(name + 'campo quadrado', Math.abs(f.w * sx - f.h * sy) <= (sx + sy) / 2);
        check(name + 'painel lateral', v.side === (size[0] >= 800));
        check(name + 'acoes e placar fora do campo',
            v.side ? f.x + f.w <= v.hud.x && v.first.y + v.first.h <= v.second.y :
                     v.hud.y + v.hud.h <= f.y && f.y + f.h <= v.first.y);
        check(name + 'limites seguros', [f, v.hud, v.first, v.second].every(function (b) {
            return b.w > 0 && b.h > 0 && b.x >= a.x && b.y >= a.y &&
                b.x + b.w <= a.x + a.w && b.y + b.h <= a.y + a.h;
        }));
        ctx.S.fillRect = function (x, y, w, h) { rects.push([x, y, w, h]); };
        v.gfx.fillRect(8, 42, 108, 216, 0);
        v.gfx.fillRect(116, 42, 108, 216, 0);
        var l = rects[0], r = rects[1];
        check(name + 'celulas sem frestas', l[0] === f.x && l[0] + l[2] === r[0] &&
            r[0] + r[2] === f.x + f.w && l[3] === f.h);
        check(name + 'toque no centro da segunda celula',
            Math.abs(v.localX(r[0] + r[2] / 2) - 170) < 2 &&
            Math.abs(v.localY(r[1] + r[3] / 2) - 150) < 2 &&
            v.contains(r[0], r[1]) && !v.contains(f.x + f.w, f.y));
    });

    var kit = ['celeros.app', 'celeros.app.fmt', 'celeros.app.path',
               'celeros.app.data', 'celeros.app.net', 'celeros.app.text',
               'celeros.app.form', 'celeros.app.list'];
    var total = 0;
    kit.forEach(function (m) { total += size(m); });
    check('ui 2.0: fecho do kit continua <= 20 KB stripped', total <= 20480,
          String(total));
};
