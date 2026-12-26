// Croqui CAD - Guition S31. UI.begin e UI.button usam o mesmo mapa de pixels
// do toque e do desenho. Dialogos do sistema usam o canvas virtual.
(function() {
    if (!System.setNativeCanvas(true) || System.screenWidth() < 1000 || System.screenHeight() < 580) {
        System.toast('Use o Guition S31 em paisagem');
        System.exitApp();
        return;
    }
    var G = require('geometry'), P = require('paper'), T = System.theme();
    var X = P.right, Y = P.bottom, label = P.label, meters = P.meters;
    var names = {lot: 'Terreno', room: 'Ambiente', line: 'Linha', dim: 'Cota', edit: 'Editar'};
    var modes = ['lot', 'room', 'line', 'dim', 'edit'], steps = [50, 100, 10, 5], stepIndex = 0;
    var items, draft, selected, tool, file, saved, undo, redo, drag, automatic = true;
    var message = '', files = null, page = 0, dir = typeof FS === 'undefined' ? '' : FS.appData();
    function example() {
        return [
            {kind: 'lot', p: [[0,0],[2400,0],[2700,1100],[1900,1600],[0,1600]]},
            {kind: 'room', p: [[400,400],[1200,1200]]},
            {kind: 'room', p: [[1200,400],[1900,800]]},
            {kind: 'room', p: [[1200,800],[1900,1200]]},
            {kind: 'dim', p: [[1900,400],[2400,400]], off: 0}
        ];
    }
    function reset(list, title) {
        items = list; file = title; saved = JSON.stringify(items);
        draft = []; undo = []; redo = []; files = null; selected = items.length ? 0 : -1;
        tool = items.length ? 'edit' : 'lot'; message = ''; drag = null;
        P.fit(items, draft);
        UI.invalidate();
    }
    function warn(s) { message = s; UI.invalidate(); }
    function confirm(title, text, action) {
        System.setNativeCanvas(false);
        var yes = UI.confirm(title, text, {yes: action, danger: true});
        System.setNativeCanvas(true);
        UI.invalidate();
        return yes;
    }
    function discard() {
        return (!draft.length && JSON.stringify(items) === saved) ||
            confirm('Alterações em aberto', 'Continuar sem salvar o esboço atual?', 'Descartar');
    }
    function save(dxf) {
        if (!dir) return warn('Permita o acesso aos arquivos para salvar.');
        if (draft.length) return warn('Conclua ou cancele o traço antes de salvar.');
        if (!items.length) return warn('Desenhe algo primeiro.');
        var name = System.prompt(dxf ? 'Exportar DXF em metros' : 'Salvar projeto', file);
        UI.invalidate();
        if (!name) return;
        if (!/^[0-9A-Za-zÀ-ÖØ-öø-ÿ _-]{1,24}$/.test(name) || !name.trim())
            return warn('Use até 24 letras, números, espaços, - ou _.');
        name = name.trim();
        var target = dir + name + (dxf ? '.dxf' : '.json');
        if (FS.exists(target) && !confirm('Substituir arquivo?', name, 'Substituir')) return;
        var data = dxf ? require('dxf')(items, automatic) : JSON.stringify({version: 1, items: items});
        if (!FS.writeTextFile(target, data)) return warn('Falha ao gravar. Confira o espaço livre.');
        if (!dxf) { file = name; saved = JSON.stringify(items); }
        warn(dxf ? 'DXF exportado em ' + target : 'Projeto salvo: ' + name);
    }
    function openList() {
        if (!dir) return warn('Permita o acesso aos arquivos para abrir.');
        files = FS.listDir(dir).filter(function(path) { return /\.json$/.test(path); }).sort();
        page = 0;
    }
    function load(path) {
        var doc;
        try { doc = JSON.parse(FS.readTextFile(path)); } catch (err) { doc = null; }
        if (!G.valid(doc)) { files = null; return warn('Projeto inválido. Esboço atual mantido.'); }
        if (discard()) reset(doc.items, path.slice(dir.length, -5));
    }
    function commit(next, index) {
        if (!G.valid({version: 1, items: next})) return warn('Limite de 80 objetos ou 256 pontos.');
        undo.push(JSON.stringify(items));
        if (undo.length > 24) undo.shift();
        items = next; selected = index; redo = []; draft = [];
        UI.invalidate();
    }
    function change(e, i) {
        var reason = G.error(e);
        if (reason) return warn(reason);
        var next = items.slice();
        next[i] = e;
        commit(next, i);
    }
    function history(from, to) {
        if (draft.length) { if (from === undo) draft.pop(); return; }
        if (!from.length) return;
        to.push(JSON.stringify(items));
        items = JSON.parse(from.pop()); selected = items.length - 1;
    }
    function nearest(x, y, skip) {
        var hit = null, best = 17;
        function consider(p, i, j) {
            var d = G.distance(P.screen(p), [x, y]);
            if (d < best) { hit = {p: p, i: i, j: j}; best = d; }
        }
        for (var i = items.length - 1; i >= 0; i--) {
            if (i === skip) continue;
            var ps = G.points(items[i]);
            for (var j = 0; j < ps.length; j++) consider(ps[j], i, j);
        }
        return hit;
    }
    function snap(x, y, skip) {
        var p = P.world(x, y), step = steps[stepIndex];
        var h = nearest(x, y, skip);
        if (h) return h.p;
        return [Math.round(p[0] / step) * step, Math.round(p[1] / step) * step];
    }
    function select(x, y) {
        var hit = nearest(x, y), best = 18, index = -1;
        if (hit) return hit.i;
        items.forEach(function(e, i) {
            function check(a, b) {
                var d = G.segmentDistance(P.screen(a), P.screen(b), [x, y]);
                if (d <= best) { best = d; index = i; }
            }
            G.edges(e, check);
            if (e.kind === 'dim') {
                var q = G.offset(e.p[0], e.p[1], e.off);
                check(q[0], q[1]);
            }
        });
        return index;
    }
    function closeLot() { change({kind: 'lot', p: draft.slice()}, items.length); }
    function add(p) {
        var a = draft[0], b = draft[1];
        if (!a) { draft.push(p); selected = -1; return; }
        if (tool === 'lot') {
            if (G.same(a, p) && draft.length >= 3) return closeLot();
            if (draft.length >= 64) return warn('Limite de 64 vértices. Feche o terreno.');
            for (var i = 0; i < draft.length; i++)
                if (G.same(draft[i], p)) return warn('Escolha outro ponto.');
            draft.push(p);
        } else if (tool === 'dim') {
            if (!b) {
                if (G.same(a, p)) return warn('Escolha outro ponto.');
                draft.push(p);
            } else change({kind: 'dim', p: [a, b], off: Math.round(G.cross(a, b, p) / G.distance(a, b))}, items.length);
        } else change({kind: tool, p: [a, p]}, items.length);
    }
    function number(title, angle) {
        var s = System.prompt(title, '', {hint: 'num'});
        UI.invalidate();
        if (!s) return null;
        s = s.trim().replace(',', '.');
        var n = Number(s);
        if (!/^-?\d+(\.\d{1,2})?$/.test(s) || (angle ? Math.abs(n) > 360 : n <= 0 || n > 10000)) {
            warn(angle ? 'Informe de -360 a 360 graus.' : 'Informe de 0,01 a 10000 m com até duas casas.');
            return null;
        }
        return angle ? n : Math.round(n * 100);
    }
    function measure(rectangle) {
        var box = tool === 'room' || rectangle, a = draft[draft.length - 1] || [0, 0];
        var length = number(box ? 'Largura em metros' : 'Comprimento em metros');
        if (length === null) return;
        var second = box ? number('Profundidade em metros') : number('Graus: 0 direita, 90 cima', true);
        if (second === null) return;
        var corner = [a[0] + length, a[1] + second];
        if (rectangle) {
            change({kind: 'lot', p: [a, [corner[0], a[1]], corner, [a[0], corner[1]]]}, items.length);
        } else {
            if (!draft.length) add(a);
            add(box ? corner : G.polar(a, length, second));
        }
        P.fit(items, draft);
    }
    function moved(hit, p) {
        var e = items[hit.i], copy = {kind: e.kind, p: e.p.slice()};
        if (e.kind === 'room') copy.p = [p, G.points(e)[(hit.j + 2) % 4]];
        else copy.p[hit.j] = p;
        if (e.kind === 'dim') copy.off = e.off;
        return copy;
    }
    function input(t) {
        if (!t.down && !t.released) return;
        if (!P.inside(t.sx, t.sy)) return;
        if (!drag) drag = {x: t.sx, y: t.sy, hit: tool === 'edit' && nearest(t.sx, t.sy)};
        if (t.down && (drag.active || G.distance([t.sx, t.sy], [t.x, t.y]) >= 9)) {
            if (drag.x === t.x && drag.y === t.y) return;
            drag.active = true;
            if (drag.hit) {
                selected = drag.hit.i;
                drag.preview = moved(drag.hit, snap(t.x, t.y, selected));
            } else P.pan(t.x - drag.x, t.y - drag.y);
            drag.x = t.x; drag.y = t.y;
            UI.invalidate();
        }
        if (!t.released) return;
        var d = drag;
        drag = null; message = '';
        if (d.preview && P.inside(t.x, t.y)) change(d.preview, d.hit.i);
        else if (!d.active && t.tap && P.inside(t.x, t.y)) {
            if (tool === 'edit') selected = select(t.x, t.y);
            else if (tool === 'lot' && draft.length >= 3 && G.distance(P.screen(draft[0]), [t.x, t.y]) < 16)
                closeLot();
            else add(snap(t.x, t.y));
        }
        UI.invalidate();
    }
    function hint() {
        if (message) return message;
        if (tool === 'edit') return 'Toque em um lado para selecionar. Arraste um vértice para editar.';
        if (tool === 'dim') return ['Toque no início da medida.', 'Toque no final da medida.', 'Toque onde deseja posicionar a cota.'][draft.length];
        if (!draft.length) return 'Toque no início ou use Medidas para partir de (0, 0). Arraste para navegar.';
        if (tool === 'room') return 'Toque no canto oposto ou informe largura e profundidade.';
        if (tool === 'line') return 'Toque no ponto final ou informe comprimento e ângulo.';
        return 'Marque o próximo vértice. Para fechar, toque no primeiro ponto.';
    }
    function button(s, x, y, w, h, on, off) {
        var hit = UI.button(s, x, y, w, h, {
            color: on ? T.accent : T.raised, textColor: off ? T.textDim : on ? T.onAccent : T.text,
            role: s.length * 12 > w - 12 ? 'caption' : 'body'
        });
        if (hit && !off) { message = ''; return true; }
        return false;
    }
    function picker(full) {
        if (full) {
            label('Abrir projeto', 36, 45, T.text, 4, 2);
            if (!files.length) label('Nenhum projeto salvo neste aparelho.', 36, 124, T.textDim, 4, 2);
        }
        for (var j = 0; j < 6 && page + j < files.length; j++) {
            var path = files[page + j];
            if (button(path.slice(dir.length, -5), 36, 88 + j * 68, X, 56)) return load(path);
        }
        if (button('Anterior', 36, Y + 24, 160, 54, false, page === 0)) page -= 6;
        if (button('Próxima', 210, Y + 24, 160, 54, false, page + 6 >= files.length)) page += 6;
        if (button('Voltar', X - 160, Y + 24, 160, 54, true)) files = null;
    }
    function details(e) {
        var x = X + 18, title = e ? names[e.kind] : names[tool];
        var m = e ? G.stats(e) : G.stats({kind: 'draft', p: draft});
        var rows = [], a = draft[draft.length - 1], n = draft.length;
        if (e && m.area) {
            rows = [['Área', P.area(m.area)], ['Perímetro', meters(m.length)]];
            if (e.kind === 'room') {
                rows.push(['Largura', meters(Math.abs(e.p[0][0] - e.p[1][0]))]);
                rows.push(['Altura', meters(Math.abs(e.p[0][1] - e.p[1][1]))]);
            } else rows.push(['Vértices', String(e.p.length)]);
        } else if (e) {
            rows.push(['Comprimento', meters(m.length)]);
            if (e.kind === 'dim') rows.push(['Afastamento', meters(e.off)]);
        } else {
            rows.push(['Pontos', String(n)]);
            if (a) rows.push(['X', meters(a[0])], ['Y', meters(a[1])]);
            if (n > 1) rows.push(['Último lado', meters(G.distance(draft[n - 2], a))]);
        }
        label(title, x, 96, T.accent, 4, 2);
        rows.forEach(function(row, i) {
            var y = 141 + 34 * i;
            label(row[0], x, y, T.textDim);
            label(row[1], X + 236, y, T.text, 6);
        });
        System.drawFastHLine(x, 381, 216, T.stroke);
        label('VISUALIZAÇÃO', x, 405, T.textDim);
    }
    function paint() {
        var list = items;
        if (drag && drag.preview) {
            list = items.slice();
            list[drag.hit.i] = drag.preview;
        }
        P.render(list, selected, draft, steps[stepIndex], automatic);
        details(list[selected]);
        // Marca de esquadro do aplicativo
        System.drawWideLine(20, 16, 20, 46, 3, T.accent);
        System.drawWideLine(20, 46, 50, 46, 3, T.accent);
        System.drawWideLine(50, 46, 20, 16, 3, T.accent);
        System.drawLine(28, 39, 34, 39, T.accent);
        label('Croqui', 64, 32, T.text, 4, 2);
        label((file || 'Sem título').slice(0, 16) +
              (draft.length || JSON.stringify(items) !== saved ? ' *' : ''), 170, 32, T.textDim);
        label(hint(), 16, Y + 22, message ? T.warn : T.text);
    }
    function controls() {
        if (button('Novo', 354, 9, 76, 46) && discard()) return reset([], '');
        if (button('Abrir', 438, 9, 76, 46)) return openList();
        if (button('Salvar', 522, 9, 92, 46, true)) return save(false);
        if (button('DXF', 622, 9, 68, 46)) return save(true);
        if (button('Desfazer', X - 58, 9, 108, 46, false, !undo.length && !draft.length)) history(undo, redo);
        if (button('Refazer', X + 58, 9, 98, 46, false, !redo.length || draft.length)) history(redo, undo);
        if (button('Sair', X + 164, 9, 74, 46) && discard()) System.exitApp();
        var w = Math.floor((X - 20) / modes.length);
        for (var i = 0; i < modes.length; i++) {
            var mode = modes[i];
            if (button(names[mode], 12 + w * i, Y + 44, w - 8, 52, mode === tool)) {
                if (mode === tool) continue;
                if (draft.length && !confirm('Traço em andamento', 'Cancelar os pontos do traço atual?', 'Cancelar traço')) return;
                tool = mode; draft = []; selected = -1;
                return;
            }
        }
        var x = X + 16;
        if (tool === 'edit') {
            if (button('Excluir objeto', x, 263, 220, 48, false, selected < 0)) {
                var next = items.slice();
                next.splice(selected, 1); commit(next, -1);
            }
        } else {
            if (tool !== 'dim' && button('Medidas', x, 263, 220, 48, true)) return measure();
            if (tool === 'lot') {
                if (draft.length < 2) {
                    if (button('Retângulo', x, 319, 104, 48)) return measure(true);
                } else if (button('Fechar', x, 319, 104, 48, false, draft.length < 3)) closeLot();
            }
            if (button('Cancelar', x + 112, 319, 108, 48, false, !draft.length)) draft = [];
        }
        if (button('Grade  ' + meters(steps[stepIndex]), x, 428, 220, 46)) stepIndex = (stepIndex + 1) % steps.length;
        if (button(automatic ? 'Ocultar cotas do lote' : 'Ver cotas do lote', x, 482, 220, 46)) automatic = !automatic;
        if (button('-', x, 536, 52, 50)) P.zoom(0.625);
        if (button('Ajustar', x + 60, 536, 100, 50)) P.fit(items, draft);
        if (button('+', x + 168, 536, 52, 50)) P.zoom(1.6);
    }
    reset(example(), 'Exemplo');
    while (true) {
        var full = UI.begin(T.card);
        if (files) picker(full);
        else {
            input(UI.touch());
            if (full) paint();
            controls();
        }
        UI.end(30);
    }
})();
