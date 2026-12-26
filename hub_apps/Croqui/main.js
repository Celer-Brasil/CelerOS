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
    var icon = require('icons'), pan = false, ortho = false, aqua = 0x2EB9;
    var names = {pan: 'Mover', lot: 'Terreno', room: 'Cômodo', line: 'Linha', dim: 'Cota', edit: 'Editar'};
    var modes = ['lot', 'room', 'line', 'dim', 'edit', 'pan'], steps = [50, 100, 10, 5], stepIndex = 0;
    var items, draft, selected, tool, file, saved, undo, redo, drag, automatic = true;
    var message = '', files = null, page = 0, dir = typeof FS === 'undefined' ? '' : FS.appData();
    function example() {
        return [
            {kind: 'lot', p: [[0,0],[2400,0],[2700,1100],[1900,1600],[0,1600]]},
            {kind: 'room', name: 'Sala', p: [[400,400],[1200,1200]]},
            {kind: 'room', name: 'Cozinha', p: [[1200,400],[1900,800]]},
            {kind: 'room', name: 'Quarto', p: [[1200,800],[1900,1200]]},
            {kind: 'dim', p: [[1900,400],[2400,400]], off: 0}
        ];
    }
    function reset(list, title) {
        items = list; file = title; saved = JSON.stringify(items);
        draft = []; undo = []; redo = []; files = null; selected = items.length ? 0 : -1;
        tool = items.length ? 'edit' : 'lot'; message = ''; drag = null; pan = false;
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
            if (d < best || (hit && i === selected && d === best)) { hit = {p: p, i: i, j: j}; best = d; }
        }
        for (var i = items.length - 1; i >= 0; i--) {
            if (i === skip) continue;
            var ps = G.points(items[i]);
            for (var j = 0; j < ps.length; j++) consider(ps[j], i, j);
        }
        return hit;
    }
    function snap(x, y, skip, base) {
        var raw = P.world(x, y), step = steps[stepIndex];
        var hit = nearest(x, y, skip);
        var p = hit ? hit.p : [Math.round(raw[0] / step) * step, Math.round(raw[1] / step) * step];
        if (tool === 'lot' && draft.length >= 3 && G.distance(P.screen(draft[0]), [x, y]) < 18)
            return draft[0];
        if (base && ortho && (tool === 'line' || tool === 'lot')) {
            if (Math.abs(p[0] - base[0]) > Math.abs(p[1] - base[1])) return [p[0], base[1]];
            return [base[0], p[1]];
        }
        return p;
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
        if (index < 0) {
            var point = P.world(x, y);
            for (var j = items.length - 1; j >= 0; j--) {
                if (!G.contains(items[j], point)) continue;
                if (items[j].kind === 'room') return j;
                if (index < 0) index = j;
            }
        }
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
    // O teclado numerico do sistema nao tem virgula. Este editor mantem
    // os dois campos e a previa na tela ate o usuario aplicar a medida.
    var pad = null, designer = null;
    function rectangular(e) {
        return e.kind === 'lot' && e.p.length === 4 && e.p.every(function(a, i) {
            var b = e.p[(i + 1) % 4];
            return a[0] === b[0] || a[1] === b[1];
        });
    }
    function measure(rectangle) {
        var edit = tool === 'edit', box = (edit ? items[selected].kind === 'room' : tool === 'room') || rectangle;
        var start = draft[draft.length - 1] || [0, 0], values = ['', box ? '' : '0'];
        if (edit) {
            var p = items[selected].p;
            var b = p[rectangle ? 2 : 1];
            if (box) {
                start = [Math.min(p[0][0], b[0]), Math.min(p[0][1], b[1])];
                values = [Math.abs(p[0][0] - b[0]) / 100, Math.abs(p[0][1] - b[1]) / 100];
            } else {
                start = p[0];
                values = [G.distance(start, b) / 100, Math.atan2(b[1] - start[1], b[0] - start[0]) * 180 / Math.PI];
            }
            values = values.map(function(n) { return n.toFixed(2).replace('.', ','); });
        }
        pad = {box: box, rectangle: rectangle, start: start, values: values, active: 0, replace: true};
    }
    function candidate() {
        var a = pad.start, v = pad.values, w = Math.round(Number(v[0].replace(',', '.')) * 100);
        var h = Number(v[1].replace(',', '.'));
        if (!(w > 0 && w <= 1000000 && v[1] && isFinite(h))) return null;
        if (!pad.box) {
            if (Math.abs(h) > 360) return null;
            return {kind: 'line', p: [a, G.polar(a, w, h)]};
        }
        if (!(h > 0 && h <= 10000)) return null;
        var b = [a[0] + w, a[1] + Math.round(h * 100)];
        if (pad.rectangle) return {kind: 'lot', p: [a, [b[0], a[1]], b, [a[0], b[1]]]};
        var e = tool === 'edit' ? G.translate(items[selected], 0, 0) : {kind: 'room'};
        e.p = [a, b];
        return e;
    }
    function enter(key) {
        var j = pad.active, s = pad.values[j];
        if (key === '<') s = s.slice(0, -1);
        else if (key === '+/-') s = s.charAt(0) === '-' ? s.slice(1) : '-' + s;
        else {
            if (pad.replace) s = '';
            if (key === ',' && (!s || s === '-')) s += '0';
            s += key;
        }
        if (/^-?[0-9]{0,5}(,[0-9]{0,2})?$/.test(s)) pad.values[j] = s;
        pad.replace = false;
    }
    function padScreen() {
        var x = X + 16, v = pad.values, box = pad.box, index = tool === 'edit' ? selected : items.length;
        var obj = candidate(), j, field, angle, key;
        if (full) {
            var list = items.slice();
            if (obj) list[index] = obj;
            P.preview(list, obj ? index : -1, draft, steps[stepIndex], automatic);
            label(pad.rectangle ? 'Terreno retangular' : names[tool === 'edit' ? items[selected].kind : tool], 22, 32, aqua, 4, 2);
            label('Prévia', X - 24, 32, T.textDim, 6, 2);
            label(box ? 'Dimensões' : 'Traçar lado', x, 32, T.text, 4, 2);
            label(box ? 'O canto inferior esquerdo fica fixo.' : '0° para a direita, 90° para cima. Use +/- para inverter o sinal.', 22, Y + 75, T.textDim);
            var summary = box ? 'Informe largura e profundidade' : 'Informe o comprimento e o ângulo';
            if (obj) summary = box ? 'Área  ' + P.area(G.stats(obj).area) : 'Comprimento  ' + meters(G.stats(obj).length);
            label(summary, 22, Y + 33, aqua, 4, 2);
            label(box ? 'De 0,01 a 10000 m' : 'Ângulo de -360 a 360°', x, 209, T.textDim);
        }
        for (j = 0; j < 2; j++) {
            field = box ? (j ? 'Profundidade' : 'Largura') : (j ? 'Ângulo' : 'Comprimento');
            if (button(field + '  ' + (v[j] || '...') + (j && !box ? '°' : ' m'), x, 67 + j * 64, 220, 56, pad.active === j)) {
                pad.active = j; pad.replace = true;
            }
        }
        if (!box) {
            for (j = 0; j < 4; j++) {
                angle = String(j * 90);
                if (button(angle + '°', x + j * 56, 234, 52, 43, v[1] === angle)) {
                    v[1] = angle; pad.active = 1; pad.replace = true;
                }
            }
        } else if (button('Igual à largura', x, 234, 220, 43)) {
            v[1] = v[0]; pad.active = 1; pad.replace = true;
        }
        for (j = 0; j < 12; j++) {
            key = '123456789,0<'.charAt(j);
            if (button(key, x + (j % 3) * 75, 287 + Math.floor(j / 3) * 57, 70, 51)) enter(key);
        }
        if (!box && button('+/-', X - 90, Y + 15, 74, 54, false, pad.active !== 1)) enter('+/-');
        if (button('Voltar', x, 526, 98, 60)) { pad = null; return; }
        if (button('Aplicar', x + 106, 526, 114, 60, !!obj, !obj)) {
            pad = null;
            if (tool === 'lot' && obj.kind === 'line') {
                if (!draft.length) add(obj.p[0]);
                add(obj.p[1]);
            } else change(obj, index);
            P.fit(items, draft);
        }
    }
    function renameRoom() {
        var e = G.translate(items[selected], 0, 0);
        var text = System.prompt('Nome do ambiente', e.name || '');
        UI.invalidate();
        if (!text || !text.trim()) return;
        e.name = text.trim();
        change(e, selected);
    }
    function moved(hit, p) {
        var e = items[hit.i], copy = G.translate(e, 0, 0);
        if (e.kind === 'room') copy.p = [p, G.points(e)[(hit.j + 2) % 4]];
        else copy.p[hit.j] = p;
        return copy;
    }
    function beginDrag(t) {
        var x = t.sx, y = t.sy;
        var d = {x: x, y: y, navigate: pan};
        if (pan) return d;
        if (tool === 'edit') {
            d.hit = nearest(x, y);
            d.index = d.hit ? d.hit.i : select(x, y);
            d.navigate = d.index < 0;
        } else d.start = snap(x, y);
        return d;
    }
    function preview(t) {
        var d = drag, x = t.x, y = t.y;
        if (!d.active && G.distance([t.sx, t.sy], [x, y]) >= 10) d.active = true;
        if (d.navigate) {
            if (!d.active) return;
            P.pan(x - d.x, y - d.y);
        } else if (tool === 'edit') {
            if (!d.active) return;
            selected = d.index;
            if (d.hit) {
                d.point = snap(x, y, selected);
                d.preview = moved(d.hit, d.point);
            } else {
                var a = P.world(t.sx, t.sy), b = P.world(x, y), step = steps[stepIndex];
                var e = items[selected];
                if (e.kind === 'dim') {
                    // Mover a linha de chamada nao desloca os pontos medidos.
                    var u = e.p[0], v = e.p[1];
                    var delta = (G.cross(u, v, b) - G.cross(u, v, a)) / G.distance(u, v);
                    d.preview = {kind: 'dim', p: e.p, off: e.off + Math.round(delta / step) * step};
                } else d.preview = G.translate(e, Math.round((b[0] - a[0]) / step) * step,
                                               Math.round((b[1] - a[1]) / step) * step);
            }
        } else {
            var base = draft[draft.length - 1] || (d.active && d.start);
            d.point = snap(x, y, -1, base);
            d.lock = (draft.length >= 3 && d.point === draft[0]) ||
                     (ortho && base && (tool === 'lot' || tool === 'line')) || !!nearest(x, y);
        }
        d.x = x; d.y = y;
        UI.invalidate();
    }
    function input(t) {
        if ((!t.down && !t.released) || !P.inside(t.sx, t.sy)) return;
        if (t.down) {
            if (!drag) {
                message = '';
                drag = beginDrag(t);
            } else if (drag.x === t.x && drag.y === t.y) return;
            preview(t);
            return;
        }
        var d = drag;
        drag = null;
        if (!d) return;
        UI.invalidate();
        if (pan || !P.inside(t.x, t.y)) return;
        if (tool === 'edit') {
            if (d.preview) change(d.preview, d.index);
            else if (!d.active) selected = d.index;
        } else {
            if (d.active && !draft.length && !G.same(d.start, d.point)) add(d.start);
            add(d.point);
        }
    }
    function hint() {
        if (message) return message;
        if (pan) return 'Arraste a folha. Toque em Mover de novo para retomar o traço.';
        if (tool === 'edit' && items[selected] && items[selected].kind === 'dim')
            return 'Arraste a cota para afastá-la. Mova as pontas para alterar a medida.';
        if (tool === 'edit') return 'Toque para selecionar. Arraste um canto para editar ou o centro para mover.';
        if (tool === 'dim') return ['Arraste entre os pontos a medir ou toque em cada um.', 'Toque no fim da medida.', 'Posicione a linha de cota e solte.'][draft.length];
        if (tool === 'room') return draft.length ? 'Toque no canto oposto.' : 'Arraste na diagonal ou toque em dois cantos opostos.';
        if (tool === 'line') return draft.length ? 'Toque no ponto final ou informe comprimento e ângulo.' : 'Arraste para traçar a linha ou toque em cada extremo.';
        if (!draft.length) return 'Arraste o primeiro lado ou toque nos vértices do terreno.';
        return 'Toque no próximo vértice. Para fechar, toque no ponto verde.';
    }
    function button(s, x, y, w, h, on, off) {
        var hit = UI.button(s, x, y, w, h, {
            color: on ? aqua : T.raised, textColor: off ? T.textDim : on ? T.onAccent : T.text,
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
        var x = X + 16, kind = e ? e.kind : tool, title = e && e.name || names[kind];
        var rows = [], big = '', caption = '', a = draft[draft.length - 1], n = draft.length;
        var point = drag && drag.point;
        if (point && tool !== 'edit') {
            if (!a && drag.active) a = drag.start;
            if (a && tool === 'room') e = {kind: 'room', p: [a, point]};
            else if (a && tool === 'dim' && n === 2)
                e = {kind: 'dim', p: draft, off: G.cross(draft[0], a, point) / G.distance(draft[0], a)};
            else e = null;
            kind = tool; title = names[kind];
        }
        if (e) {
            var m = G.stats(e);
            if (kind === 'lot' || kind === 'room') {
                caption = 'ÁREA'; big = P.area(m.area);
                rows.push(['Perímetro', meters(m.length)]);
                if (kind === 'lot') rows.push(['Vértices', String(e.p.length)]);
                else rows.push(['Largura', meters(Math.abs(e.p[0][0] - e.p[1][0]))],
                               ['Profundidade', meters(Math.abs(e.p[0][1] - e.p[1][1]))]);
            } else {
                caption = 'COMPRIMENTO'; big = meters(m.length);
                if (kind === 'dim') rows.push(['Afastamento', meters(e.off)]);
                else rows.push(['Ângulo', Math.round(Math.atan2(e.p[1][1] - e.p[0][1], e.p[1][0] - e.p[0][0]) * 180 / Math.PI) + '°']);
            }
        } else {
            caption = kind === 'edit' ? 'OBJETOS' : 'PONTOS';
            big = String(kind === 'edit' ? items.length : n);
            if (a && point) { caption = 'COMPRIMENTO'; big = meters(G.distance(a, point)); }
            else if (n > 1) { caption = 'ÚLTIMO LADO'; big = meters(G.distance(draft[n - 2], a)); }
            var q = point || a;
            if (q) rows.push(['X', meters(q[0])], ['Y', meters(q[1])]);
            if (kind === 'lot' && n > 2) rows.push(['Área ao fechar', P.area(G.stats({kind:'lot', p:draft}).area)]);
        }
        icon(kind, x + 14, 93, aqua);
        label(title, x + 40, 93, T.text, 4, System.textWidth(title, 2) <= 178 ? 2 : 1);
        label(caption, x, 129, T.textDim);
        label(big, x, 156, aqua, 4, System.textWidth(big, 2) <= 218 ? 2 : 1);
        rows.forEach(function(row, i) {
            var y = 192 + 25 * i;
            label(row[0], x, y, T.textDim);
            label(row[1], X + 234, y, T.text, 6);
        });
        System.drawFastHLine(x, 382, 220, T.stroke);
    }
    function paint() {
        var list = items;
        if (drag && drag.preview) {
            list = items.slice();
            list[drag.index] = drag.preview;
        }
        P.render(list, drag && drag.point && tool !== 'edit' ? -1 : selected,
                 draft, steps[stepIndex], automatic, tool, drag);
        details(list[selected]);
        System.fillRoundRect(14, 13, 38, 38, 9, aqua);
        icon('ruler', 34, 32, T.onAccent);
        label('Croqui', 64, 21, T.text, 4, 2);
        System.drawFastVLine(164, 17, 30, T.stroke);
        label((file || 'Sem título').slice(0, 10) +
              (draft.length || JSON.stringify(items) !== saved ? ' *' : ''), 64, 47, T.textDim);
        System.fillCircle(18, Y + 16, 4, message ? T.warn : aqua);
        label(hint(), 32, Y + 16, message ? T.warn : T.text);
    }
    // O Kui cuida do toque e do fundo. Restaura o pictograma tambem no
    // redesenho parcial de um botao pressionado ou solto.
    function pict(key, text, x, y, w, h, on, off, stacked) {
        var color = off ? T.textDim : on ? T.onAccent : T.text;
        var hit = UI.button(' ', x, y, w, h, {color: on ? aqua : T.raised});
        if (full || ((touch.down || touch.released) && touch.sx >= x && touch.sx < x + w &&
                     touch.sy >= y && touch.sy < y + h)) {
            var cx = Math.round(x + w / 2), cy = Math.round(y + h / 2);
            if (stacked) {
                icon(key, cx, cy - 11, on || off ? color : aqua);
                label(text, cx, cy + 15, color, 5, h > 60 && System.textWidth(text, 2) <= w - 6 ? 2 : 1);
            } else {
                icon(key, text ? x + 23 : cx, cy, color);
                if (text) label(text, x + 45, cy, color, 4, System.textWidth(text, 2) < w - 50 ? 2 : 1);
            }
        }
        if (hit && !off) { message = ''; return true; }
        return false;
    }
    function actions(x) {
        var e = items[selected];
        if (pan) {
            if (button('Retomar desenho', x, 268, 220, 48, true)) pan = false;
        } else if (tool === 'edit') {
            if (e && e.kind === 'room') {
                if (button('Nome', x, 265, 104, 48)) return renameRoom();
                if (button('Medidas', x + 112, 265, 108, 48)) return measure();
            } else if (e && (rectangular(e) || e.kind === 'line')) {
                if (button('Medidas', x, 265, 220, 48)) return measure(e.kind === 'lot');
            }
            if (button('Duplicar', x, 321, 104, 48, false, !e)) {
                var delta = Math.max(steps[stepIndex], Math.round(P.world(30, 0)[0] - P.world(0, 0)[0]));
                change(G.translate(e, delta, -delta), items.length);
            }
            if (button('Excluir', x + 112, 321, 108, 48, false, !e)) {
                var next = items.slice();
                next.splice(selected, 1); commit(next, -1);
            }
        } else {
            if (tool !== 'dim' && button('Medidas', x, 265, 220, 48, true)) return measure();
            if (tool === 'lot') {
                if (draft.length < 2) {
                    if (button('Retângulo', x, 321, 104, 48)) return measure(true);
                } else if (button('Fechar', x, 321, 104, 48, draft.length >= 3, draft.length < 3)) closeLot();
            }
            if (button('Cancelar', x + 112, 321, 108, 48, false, !draft.length)) draft = [];
        }
    }
    function finishDesign(plan) {
        designer = null;
        if (plan) {
            commit(plan.items, plan.index);
            pan = false; tool = 'edit';
            P.fit(items, draft);
            message = 'Alterações aplicadas. Use Desfazer para voltar à planta anterior.';
        }
        UI.invalidate();
    }
    function controls() {
        var talk = pict('mic', 'Falar IA', 175, 5, 90, 54, true, false, true);
        if (talk || pict('keyboard', 'Texto IA', 273, 5, 71, 54, false, false, true)) {
            if (draft.length) return warn('Conclua ou cancele o traço antes de usar a IA.');
            if (typeof AI === 'undefined' || typeof Net === 'undefined' || typeof Net.hasToken !== 'function')
                return warn('IA requer rede e chaveiro do CelerOS (API 66). Voz requer STT (API 67).');
            designer = require('designer')(items, selected, steps[stepIndex], G, P, button, pict, finishDesign, talk);
            UI.invalidate();
            return;
        }
        if (pict('newFile', 'Novo', 352, 5, 78, 54, false, false, true) && discard()) return reset([], '');
        if (pict('folder', 'Abrir', 438, 5, 78, 54, false, false, true)) return openList();
        if (pict('save', 'Salvar', 524, 5, 88, 54, true, false, true)) return save(false);
        if (pict('exportFile', 'DXF', 620, 5, 72, 54, false, false, true)) return save(true);
        if (pict('undo', 'Desfazer', X - 54, 5, 96, 54, false, !undo.length && !draft.length, true)) history(undo, redo);
        if (pict('redo', 'Refazer', X + 50, 5, 96, 54, false, !redo.length || draft.length, true)) history(redo, undo);
        if (pict('exit', 'Sair', X + 166, 5, 72, 54, false, false, true) && discard()) System.exitApp();
        var w = Math.floor((X - 12) / modes.length);
        for (var i = 0; i < modes.length; i++) {
            var mode = modes[i];
            if (pict(mode, names[mode], 10 + w * i, Y + 33, w - 7, 66, mode === (pan ? 'pan' : tool), false, true)) {
                if (mode === 'pan') { pan = !pan; return; }
                pan = false;
                if (mode === tool) return;
                if (draft.length && !confirm('Traço em andamento', 'Cancelar os pontos do traço atual?', 'Cancelar traço')) return;
                tool = mode; draft = []; selected = -1;
                return;
            }
        }
        var x = X + 16;
        actions(x);
        if (pict('grid', 'Grade  ' + meters(steps[stepIndex]), x, 396, 220, 50)) stepIndex = (stepIndex + 1) % steps.length;
        if (pict('ortho', 'Orto', x, 454, 104, 54, ortho)) ortho = !ortho;
        if (pict('dim', 'Cotas', x + 112, 454, 108, 54, automatic)) automatic = !automatic;
        if (pict('minus', '', x, 526, 57, 60)) P.zoom(0.625);
        if (pict('fit', 'Ajustar', x + 65, 526, 90, 60, false, false, true)) P.fit(items, draft);
        if (pict('plus', '', x + 163, 526, 57, 60)) P.zoom(1.6);
    }
    reset(example(), 'Exemplo');
    while (true) {
        var full = UI.begin(T.card), touch = UI.touch();
        if (designer) designer(full, touch);
        else if (pad) padScreen();
        else if (files) picker(full);
        else {
            input(touch);
            if (full) paint();
            controls();
        }
        UI.end(30);
    }
})();
