// Croqui CAD - Guition S31. UI.begin e UI.button usam o mesmo mapa de pixels
// do toque e do desenho. Dialogos do sistema usam o canvas virtual.
(function() {
    if (!System.setNativeCanvas(true) || System.screenWidth() < 1000 || System.screenHeight() < 580) {
        System.toast('Use o Guition S31 em paisagem');
        System.exitApp();
        return;
    }
    var G = require('geometry'), P = require('paper'), T = System.theme();
    var D = require('drafting')(G,P), more = false, freeDim = false, dimRefs = [];
    var C = require('constraints')(G), rules = [], relations = null, reference = false;
    var X = P.right, Y = P.bottom, label = P.label, meters = P.meters;
    var icon = require('icons'), pan = false, ortho = false, aqua = 0x2EB9;
    var names = {more:'Mais', trim:'Trim', split:'Split', pan: 'Mover', lot: 'Terreno', room: 'Cômodo', line: 'Linha', dim: 'Cota', edit: 'Editar'};
    var modes = ['lot', 'room', 'line', 'dim', 'edit', 'pan', 'more'], steps = [50, 100, 10, 5], stepIndex = 0;
    var items, draft, selected, tool, file, saved, undo, redo, drag, automatic = true;
    var message = '', files = null, search = '', page = 0, dir = typeof FS === 'undefined' ? '' : FS.appData();
    function example() {
        return [
            {kind: 'lot', p: [[0,0],[2400,0],[2700,1100],[1900,1600],[0,1600]]},
            {kind: 'room', name: 'Sala', p: [[400,400],[1200,1200]]},
            {kind: 'room', name: 'Cozinha', p: [[1200,400],[1900,800]]},
            {kind: 'room', name: 'Quarto', p: [[1200,800],[1900,1200]]},
            {kind: 'dim', p: [[400,400],[1200,400]], off: -200, refs: [[1,0],[1,1]]}
        ];
    }
    function snapshot(list,links) {
        return JSON.stringify({version:1,items:list || items,rules:links || rules});
    }
    function reset(list, title, links) {
        more = freeDim = reference = false; dimRefs = [];
        items = list; rules = links || []; file = title; saved = snapshot();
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
        return (!draft.length && snapshot() === saved) ||
            confirm('Alterações em aberto', 'Continuar sem salvar o esboço atual?', 'Descartar');
    }
    function save(dxf) {
        if (!dir) return warn('Permita o acesso aos arquivos para salvar.');
        if (draft.length) return warn('Conclua ou cancele o traço antes de salvar.');
        if (!items.length) return warn('Desenhe algo primeiro.');
        var name = System.prompt(dxf ? 'Exportar DXF em metros' : 'Salvar projeto', file, {maxLen:48, nullOnCancel:true});
        UI.invalidate();
        if (!name) return;
        if (!/^[0-9A-Za-zÀ-ÖØ-öø-ÿ _-]{1,24}$/.test(name) || !name.trim())
            return warn('Use até 24 letras, números, espaços, - ou _.');
        name = name.trim();
        var target = dir + name + (dxf ? '.dxf' : '.json');
        if (FS.exists(target) && !confirm('Substituir arquivo?', name, 'Substituir')) return;
        var data = dxf ? require('dxf')(items, automatic) : snapshot();
        if (!FS.writeTextFile(target, data)) return warn('Falha ao gravar. Confira o espaço livre.');
        if (!dxf) { file = name; saved = data; }
        warn(dxf ? 'DXF exportado em ' + target : 'Projeto salvo: ' + name);
    }
    function openList(query) {
        if (!dir) return warn('Permita o acesso aos arquivos para abrir.');
        search = query || '';
        files = FS.listDir(dir).filter(function(path) {
            return /\.json$/.test(path) && path.slice(dir.length, -5).toLowerCase().indexOf(search.toLowerCase()) >= 0;
        }).sort();
        page = 0;
    }
    function load(path) {
        var doc;
        try { doc = JSON.parse(FS.readTextFile(path)); } catch (err) { doc = null; }
        if (!G.valid(doc) || (doc.rules !== undefined && C.issue(doc.items,doc.rules))) {
            files = null; return warn('Projeto inválido. Esboço atual mantido.');
        }
        if (discard()) reset(doc.items, path.slice(dir.length, -5),doc.rules);
    }
    function commit(next, index, links) {
        links = links || rules;
        next = G.follow(next);
        var issue = G.lockIssue(next) || C.issue(next,links);
        if (issue) return warn(issue);
        if (!G.valid({version: 1, items: next})) return warn('Limite de 80 objetos ou 256 pontos.');
        var previous = snapshot();
        if (snapshot(next,links) === previous) return;
        undo.push({data:previous, index:selected});
        if (undo.length > 24) undo.shift();
        items = next; rules = links; selected = index; redo = []; draft = [];
        UI.invalidate();
        return true;
    }
    function reconcile(list,i,hit) {
        var next = G.follow(list);
        if (rules.length && C.issue(next,rules)) {
            var prefer = hit ? [[i,hit.j]] : [];
            if (next[i] && next[i].kind !== 'dim')
                G.points(next[i]).forEach(function(p,j) { prefer.push([i,j]); });
            return C.solve(next,rules,{prefer:prefer});
        }
        return {items:next,error:G.lockIssue(next)};
    }
    function change(e, i) {
        var reason = G.error(e);
        if (reason) return warn(reason);
        if (i === items.length && e.refs && e.refs[0] && e.refs[1] && !reference)
            e = G.withLock(e,true);
        var next = items.slice();
        next[i] = e;
        var result = reconcile(next,i);
        if (result.error) return warn(result.error);
        commit(result.items, i);
    }
    function history(from, to) {
        if (draft.length) { if (from === undo) draft.pop(); return; }
        if (!from.length) return;
        to.push({data:snapshot(), index:selected});
        var state = from.pop();
        var doc = JSON.parse(state.data);
        items = doc.items; rules = doc.rules; selected = state.index;
    }
    function nearest(x, y, skip) {
        var hit = null, best = 17;
        function consider(p, i, j) {
            var d = G.distance(P.screen(p), [x, y]);
            if (items[i].refs && items[i].refs[j]) return;
            if (d < best || (hit && d === best && (i === selected || (items[hit.i].kind === 'dim' && hit.i !== selected)))) { hit = {p: p, i: i, j: j}; best = d; }
        }
        for (var i = items.length - 1; i >= 0; i--) {
            if (i === skip) continue;
            var ps = G.points(items[i]);
            for (var j = 0; j < ps.length; j++) consider(ps[j], i, j);
        }
        return hit;
    }
    // Vertices sempre vencem. O ponto medio so atrai o traco, sem
    // transformar o centro de uma aresta em alca de edicao.
    function midpoint(x, y, skip) {
        var best = 12, point;
        function edge(a, b) {
            var p = [Math.round((a[0]+b[0])/2), Math.round((a[1]+b[1])/2)];
            var dist = G.distance(P.screen(p), [x,y]);
            if (dist < best) { best = dist; point = p; }
        }
        for (var i = 0; i < items.length; i++) {
            if (i !== skip && items[i].kind !== 'dim') G.edges(items[i], edge);
        }
        return point;
    }
    function snap(x, y, skip, base, d) {
        if (tool === 'lot' && draft.length >= 3 && G.distance(P.screen(draft[0]), [x, y]) < 18) {
            d.lock = 'Fechar';
            return draft[0];
        }
        var hit = nearest(x, y, skip);
        var p = hit ? hit.p : tool === 'dim' && draft.length === 2 ? null : midpoint(x, y, skip);
        d.lock = hit ? 'Vértice' : p ? 'Ponto médio' : '';
        if (!p) {
            var raw = P.world(x, y), step = steps[stepIndex];
            p = [Math.round(raw[0] / step) * step, Math.round(raw[1] / step) * step];
        }
        if (base && ortho && (tool === 'line' || tool === 'lot')) {
            var aligned = Math.abs(p[0]-base[0]) > Math.abs(p[1]-base[1]) ? [p[0],base[1]] : [base[0],p[1]];
            if (!d.lock || !G.same(aligned, p)) d.lock = 'Orto';
            return aligned;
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
            if (e.kind !== 'dim') G.edges(e, check);
            else {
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
        var a = draft[0];
        if (!a) { draft.push(p); selected = -1; return; }
        if (tool === 'lot') {
            if (G.same(a, p) && draft.length >= 3) return closeLot();
            if (draft.length >= 64) return warn('Limite de 64 vértices. Feche o terreno.');
            for (var i = 0; i < draft.length; i++)
                if (G.same(draft[i], p)) return warn('Escolha outro ponto.');
            draft.push(p);
        } else change({kind: tool, p: [a, p]}, items.length);
    }
    var pad = null, designer = null, locks = null, offset = null, joinRooms = true;
    function rectangular(e) {
        return e.kind === 'lot' && e.p.length === 4 && e.p.every(function(a, i) {
            var b = e.p[(i + 1) % 4];
            return a[0] === b[0] || a[1] === b[1];
        });
    }
    function measure(rectangle) {
        var source = tool === 'edit' ? items[selected] : null;
        var kind = source ? source.kind : rectangle ? 'lot' : tool === 'lot' ? 'line' : tool;
        if (tool === 'dim') source = {kind:'dim', p:draft.slice(), off:0};
        pad = require('measure')(kind, source, draft[draft.length - 1] || [0, 0], G, P, button, finishMeasure);
    }
    function editLength(hit) {
        var list = items, index = hit.index, dim = items[index], source = index;
        if (index === -1) {
            dim = pendingDim();
            if (!reference && dim.refs && dim.refs[0] && dim.refs[1]) dim = G.withLock(dim,true);
            list = items.concat([dim]);
            source = index = items.length;
        } else if (hit.side !== undefined) {
            // Cota azul: o lado ja existe, sem inserir uma cota duplicada.
            var j = hit.side, k = (j+1)%dim.p.length;
            dim = dimension([dim.p[j],dim.p[k]],[[index,j],[index,k]],hit.off);
            index = -1;
        }
        var resize = require('resize');
        pad = require('measure')('length',dim,null,G,P,button,function(plan,error) {
            pad = null;
            UI.invalidate();
            if (error) return warn(error);
            if (!plan) return;
            if (commit(plan.items,plan.index === undefined ? source : plan.index)) {
                tool = 'edit';
                pan = false;
                P.fit(items,draft);
                message = plan.dim.lock ? 'Medida travada. Toque no valor roxo para editar.' :
                    dim.lock ? 'Medida destravada. A cota continua vinculada.' : 'Medida aplicada. Desfazer restaura todo o desenho.';
            }
        },{
            review:hit.review,
            plan:function(cm,fixed,join,lock) { return resize(G,list,index,dim,cm,fixed,join,lock,C,rules); },
            draw:function(plan,fixed,before) {
                var result = plan.items || list;
                P.preview(before ? list : result,source,[],steps[stepIndex],automatic,
                    before ? dim : plan.dim || dim,fixed,before ? result : list);
            }
        });
        UI.invalidate();
    }
    function previewMeasure(obj) {
        var list = items.slice(), index = tool === 'edit' ? selected : items.length;
        if (obj && obj.kind === 'dim') {
            var refs = tool === 'edit' ? items[selected].refs : dimRefs;
            obj = dimension(obj.p,refs || [],obj.off,tool === 'edit' && items[selected].lock);
        }
        if (obj) list[index] = obj;
        var result = reconcile(list,index);
        P.preview(result.error ? items : result.items, obj ? index : -1, tool === 'dim' ? [] : draft, steps[stepIndex], automatic);
        return result.error;
    }
    function finishMeasure(obj, error) {
        pad = null;
        UI.invalidate();
        if (error) return warn(error);
        if (!obj) return;
        if (obj.kind === 'dim') {
            var refs = tool === 'edit' ? items[selected].refs : dimRefs;
            obj = dimension(obj.p,refs || [],obj.off,tool === 'edit' && items[selected].lock);
        }
        if (tool === 'lot' && obj.kind === 'line') {
            if (!draft.length) add(obj.p[0]);
            add(obj.p[1]);
        } else change(obj, tool === 'edit' ? selected : items.length);
        P.fit(items, draft);
    }
    function renameRoom() {
        var e = G.translate(items[selected], 0, 0);
        var text = System.prompt('Nome do ambiente', e.name || '', {maxLen:36, nullOnCancel:true});
        UI.invalidate();
        if (text === null) return;
        if (text.trim()) e.name = text.trim();
        else delete e.name;
        change(e, selected);
    }
    function moved(hit, p) {
        var e = items[hit.i], copy = G.translate(e, 0, 0);
        if (e.kind === 'room') {
            // Cada alca controla um X e um Y. Preservar a numeracao dos cantos.
            copy.p[hit.j === 1 || hit.j === 2 ? 1 : 0][0] = p[0];
            copy.p[hit.j >= 2 ? 1 : 0][1] = p[1];
        }
        else copy.p[hit.j] = p;
        return copy;
    }
    function cutting() { return tool === 'trim' || tool === 'split'; }
    function dimPoint(x, y, base, whole) {
        var hit = !freeDim && D.target(items,x,y,base,whole);
        if (hit) return hit;
        var d = {};
        return {p:snap(x,y,-1,null,d), ref:null, lock:d.lock};
    }
    function previewDim(d,x,y) {
        var path = draft.slice(), refs = dimRefs.slice(0,path.length);
        var first = d.first, q;
        if (!path.length) {
            if (first.refs) { path = first.p; refs = first.refs; }
            else { path.push(first.p); refs.push(first.ref); }
        }
        d.lock = first ? first.lock : '';
        d.place = false;
        if (path.length === 2 && (draft.length === 2 || d.active)) {
            var pos = P.world(x,y), step = steps[stepIndex];
            // O afastamento segue a normal ao lado, mesmo em diagonais.
            d.off = Math.round(G.cross(path[0],path[1],pos) / G.distance(path[0],path[1]) / step) * step;
            d.place = true;
            d.lock = '';
        } else if (path.length === 1 && (draft.length || d.active)) {
            q = dimPoint(x,y,path[0],false);
            d.lock = q.lock;
            if (!G.same(path[0],q.p)) { path.push(q.p); refs.push(q.ref); }
        }
        d.path = path; d.refs = refs;
        d.point = d.place || (first && first.refs) ? null : q ? q.p : path[0];
    }
    function defaultOffset(path, refs) {
        var gap = Math.max(1, Math.round(P.world(42,0)[0] - P.world(0,0)[0]));
        if (refs[0] && refs[1] && refs[0][0] === refs[1][0]) {
            var e = items[refs[0][0]];
            if (e.kind === 'room' || e.kind === 'lot') {
                var mid = G.lerp(path[0],path[1],0.5);
                var side = G.offset(path[0],path[1],1)[0];
                if (G.contains(e,[mid[0]+side[0]-path[0][0],mid[1]+side[1]-path[0][1]])) gap = -gap;
            }
        }
        var p = G.offset(path[0], path[1], gap);
        return p.every(function(q) {
            var v = P.screen(q);
            return P.inside(v[0],v[1]);
        }) ? gap : -gap;
    }
    function dimension(path, refs, off, lock) {
        var dim = {kind:'dim',p:path,off:off};
        if (refs[0] || refs[1]) dim.refs = refs.slice();
        if (lock) dim.lock = lock;
        return dim;
    }
    function pendingDim() {
        var d = drag && drag.path ? drag : null;
        var path = d ? d.path : draft;
        if (tool !== 'dim' || path.length !== 2) return null;
        var refs = d ? d.refs : dimRefs;
        return dimension(path,refs,d && d.place ? d.off : defaultOffset(path,refs));
    }
    function beginDrag(t) {
        var x = t.sx, y = t.sy;
        var d = {x: x, y: y, navigate: pan};
        if (pan || cutting()) return d;
        var text = !draft.length && P.dimensionAt(x,y);
        if (text) d.caption = text;
        if (tool === 'dim') {
            if (!draft.length) d.first = dimPoint(x,y,null,true);
            return d;
        }
        if (tool === 'edit') {
            d.hit = nearest(x, y);
            d.index = d.hit ? d.hit.i : select(x, y);
            d.navigate = d.index < 0;
        } else d.start = snap(x, y, -1, null, d);
        return d;
    }
    function preview(t) {
        var d = drag, x = t.x, y = t.y;
        if (!d.active && G.distance([t.sx, t.sy], [x, y]) >= 10) d.active = true;
        if (d.navigate) {
            if (!d.active) return;
            P.pan(x - d.x, y - d.y);
        } else if (cutting()) {
            d.cut = D.plan(items,x,y,tool,steps[stepIndex],d);
        } else if (tool === 'dim') {
            previewDim(d,x,y);
        } else if (tool === 'edit') {
            if (!d.active) return;
            selected = d.index;
            if (d.hit) {
                d.point = snap(x, y, selected, null, d);
                if (joinRooms && items[selected].kind === 'room') {
                    if (!d.moveWalls) d.moveWalls = require('resize').roomDrag(G,items,d.hit);
                    d.rooms = d.moveWalls(d.point);
                    if (rules.length && d.rooms.items) d.rooms = reconcile(d.rooms.items,selected,d.hit);
                    d.x = x; d.y = y;
                    return UI.invalidate();
                }
                d.preview = moved(d.hit, d.point);
                if (d.preview.kind === 'dim') {
                    var link = D.target(items,x,y,null,false);
                    var refs = (items[selected].refs || [null,null]).slice();
                    refs[d.hit.j] = link ? link.ref : null;
                    if (link) d.preview.p[d.hit.j] = d.point = link.p;
                    if (refs[0] || refs[1]) d.preview.refs = refs;
                }
            } else {
                var a = P.world(t.sx, t.sy), b = P.world(x, y), step = steps[stepIndex];
                var e = items[selected];
                if (e.kind === 'dim') {
                    // Mover a linha de chamada nao desloca os pontos medidos.
                    var u = e.p[0], v = e.p[1];
                    var delta = (G.cross(u, v, b) - G.cross(u, v, a)) / G.distance(u, v);
                    d.preview = dimension(e.p, e.refs || [], e.off + Math.round(delta / step) * step,e.lock);
                } else d.preview = G.translate(e, Math.round((b[0] - a[0]) / step) * step,
                                               Math.round((b[1] - a[1]) / step) * step);
            }
            if (rules.length && d.preview.kind !== 'dim') {
                var changed = items.slice();
                changed[selected] = d.preview;
                d.rooms = reconcile(changed,selected,d.hit);
            }
        } else {
            var base = draft[draft.length - 1] || (d.active && d.start);
            d.point = snap(x, y, -1, base, d);
        }
        d.x = x; d.y = y;
        UI.invalidate();
    }
    function input(t) {
        if (more) {
            if (t.released && P.inside(t.sx,t.sy)) { more = false; UI.invalidate(); }
            return;
        }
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
        if (!d.active && d.caption) return editLength(d.caption);
        if (cutting()) {
            if (d.cut.error) return warn(d.cut.error);
            if (C.uses(rules,d.cut.i)) return warn('Remova as restrições desse objeto antes do corte.');
            var next = D.apply(items,d.cut);
            var reason = G.error(next[d.cut.i]);
            if (reason) return warn(reason);
            if (commit(next,d.cut.i)) warn(tool === 'trim' ? 'Trecho aparado. Desfazer restaura a linha.' : 'Divisão concluída. Use Editar para mover os pontos.');
        } else if (tool === 'dim') {
            if (d.place) change(dimension(d.path,d.refs,d.off),items.length);
            else {
                if (draft.length && d.path.length === 1) return warn('Escolha outro ponto.');
                draft = d.path; dimRefs = d.refs; selected = -1;
            }
        } else if (tool === 'edit') {
            if (d.rooms) {
                if (d.rooms.error) return warn(d.rooms.error);
                commit(d.rooms.items,d.index);
            } else if (d.preview) change(d.preview, d.index);
            else if (!d.active) selected = d.index;
        } else {
            if (d.active && !draft.length && !G.same(d.start, d.point)) add(d.start);
            add(d.point);
        }
    }
    function hint() {
        if (more) return 'Escolha uma ferramenta ou toque na folha para voltar.';
        if (message) return message;
        if (pan) return 'Arraste a folha. Toque em Mover de novo para retomar o traço.';
        if (tool === 'trim') return 'Toque no trecho a remover. Segure para conferir o corte em vermelho.';
        if (tool === 'split') return 'Toque numa linha ou no lado de um terreno para dividir. Arraste para ajustar.';
        if (tool === 'edit' && items[selected] && items[selected].lock)
            return 'Medida travada. Toque no valor roxo para editar ou destravar.';
        if (tool === 'edit' && items[selected] && items[selected].kind === 'dim')
            return items[selected].refs ? 'Toque no valor para ajustar a planta. Arraste a cota para afastar.' :
                'Cota livre. Toque no valor para alterar só a cota ou vincule as pontas.';
        if (tool === 'edit' && items[selected] && items[selected].kind === 'room')
            return joinRooms ? 'Arraste um canto para ajustar paredes em comum. O centro move só o cômodo.' :
                'Paredes separadas. Ative Unir para ajustar cômodos vizinhos pelo canto.';
        if (tool === 'edit') return 'Toque no valor de uma cota para editar. Arraste um canto ou o objeto.';
        if (tool === 'dim') return [freeDim ? 'Cota livre. Toque nos extremos ou arraste entre eles.' :
            'Arraste um lado para cotar. Toque no valor para editar.', 'Toque no segundo ponto ou em uma linha.', 'Toque no valor lateral para ajustar ou na folha para posicionar.'][draft.length];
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
        var x = X + 16;
        if (full) {
            icon('folder', 42, 42, aqua);
            label('Abrir projeto', 74, 42, T.text, 4, 2);
            label(files.length + (files.length === 1 ? ' projeto' : ' projetos'), X - 24, 42, aqua, 6, 2);
            if (!files.length) label(search ? 'Nenhum projeto encontrado.' : 'Nenhum projeto salvo neste aparelho.', 36, 124, T.textDim, 4, 2);
            if (files.length) label('Página ' + (page / 6 + 1) + ' de ' + Math.ceil(files.length / 6), 410, Y + 51, T.textDim);
            label('NOME DO PROJETO', x, 42, T.textDim);
            label(search || 'Todos', x, 76, T.text, 4, System.textWidth(search, 2) > 214 ? 1 : 2);
        }
        for (var j = 0; j < 6 && page + j < files.length; j++) {
            var path = files[page + j];
            if (pict('ruler', path.slice(dir.length, -5), 24, 88 + j * 68, X - 46, 56)) return load(path);
        }
        if (pict('keyboard', 'Buscar', x, 110, 220, 58, true)) {
            var value = System.prompt('Buscar projeto pelo nome', search, {maxLen:48, nullOnCancel:true});
            if (typeof value === 'string') openList(value.trim());
            UI.invalidate();
        }
        if (search && button('Limpar busca', x, 180, 220, 54)) openList();
        if (files.length > 6) {
            if (button('Anterior', 24, Y + 24, 160, 54, false, page === 0)) page -= 6;
            if (button('Próxima', 196, Y + 24, 160, 54, false, page + 6 >= files.length)) page += 6;
        }
        if (button('Voltar', x, Y + 24, 220, 54)) files = null;
    }
    function details(e, pending) {
        var x = X + 16, kind = e ? e.kind : tool, title = e && e.name || names[kind];
        var rows = [], big = '', caption = '', a = draft[draft.length - 1], n = draft.length;
        var point = drag && drag.point;
        if (pending) {
            e = pending; point = null; kind = 'dim'; title = 'Cota';
        }
        if (point && tool !== 'edit') {
            if (!a && drag.active) a = drag.start;
            if (a && tool === 'room') e = {kind: 'room', p: [a, point]};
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
                if (kind === 'dim') rows.push(['Afastamento', meters(e.off)],
                    ['Vínculo', e.lock ? 'Travada' : e.refs ? e.refs[0] && e.refs[1] ? '2 pontos' : '1 ponto' : 'Livre']);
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
        if (!e || kind !== 'dim' || pan || (tool !== 'edit' && !pending && tool !== 'dim')) {
            System.fillRoundRect(x, 117, 220, 62, 10, T.raised);
            label(caption, x + 10, 131, T.textDim);
            label(big, x + 10, 157, aqua, 4, System.textWidth(big, 2) <= 200 ? 2 : 1);
        }
        rows.forEach(function(row, i) {
            var y = 198 + 24 * i;
            label(row[0], x, y, T.textDim);
            label(row[1], X + 234, y, T.text, 6);
        });
        System.drawFastHLine(x, 382, 220, T.stroke);
    }
    function paint() {
        var list = items;
        if (drag && drag.rooms) {
            message = drag.rooms.error;
            if (!message) list = drag.rooms.items;
        } else if (drag && drag.preview) {
            list = items.slice();
            list[drag.index] = drag.preview;
            list = G.follow(list);
            message = G.lockIssue(list);
            if (message) list = items;
        }
        var pending = pendingDim();
        P.render(list, pending || drag && drag.point && tool !== 'edit' ? -1 : selected,
                 draft, steps[stepIndex], automatic, tool, drag, pending);
        if (!more && (!cutting() || pan)) details(list[selected], pending);
        System.fillRoundRect(14, 13, 38, 38, 9, aqua);
        icon('ruler', 34, 32, T.onAccent);
        label('Croqui', 64, 21, T.text, 4, 2);
        System.drawFastVLine(164, 17, 30, T.stroke);
        label((file || 'Sem título').slice(0, 10) +
              (draft.length || snapshot() !== saved ? ' *' : ''), 64, 47, T.textDim);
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
        if (!pan && (tool === 'edit' || tool === 'dim')) {
            var pending = pendingDim(), dim = pending || e;
            if (dim && dim.kind === 'dim' && pict(dim.lock ? 'lock' : 'keyboard',meters(G.stats(dim).length),x,117,220,62,true))
                return editLength({index:pending ? -1 : selected});
        }
        if (pan) {
            if (button('Retomar desenho', x, 268, 220, 48, true)) pan = false;
        } else if (tool === 'edit') {
            if (e && e.kind === 'room') {
                if (pict('keyboard', 'Nome', x, 265, 104, 48)) return renameRoom();
                if (button('Medidas', x + 112, 265, 108, 48, true)) return measure();
            } else if (e && e.kind === 'dim') {
                if (button(e.refs ? 'Afastar' : 'Afastamento', x, 265, e.refs ? 112 : 220, 48, true)) return measure();
                if (e.lock) {
                    if (button('Destravar',x+120,265,100,48)) return change(G.withLock(e,false),selected);
                } else if (e.refs && button('Soltar', x+120, 265, 100, 48)) return change(G.translate(e,0,0),selected);
            } else if (e && (rectangular(e) || e.kind === 'line')) {
                if (button('Medidas', x, 265, 220, 48, true)) return measure(e.kind === 'lot');
            }
            if (button('Duplicar', x, 321, 104, 48, false, !e)) {
                var delta = Math.max(steps[stepIndex], Math.round(P.world(30, 0)[0] - P.world(0, 0)[0]));
                change(G.translate(e, delta, -delta), items.length);
            }
            if (button('Excluir', x + 112, 321, 108, 48, false, !e)) {
                if (e.lock) return warn('Destrave a medida antes de excluir a cota.');
                var next = items.slice();
                var links = C.remove(rules,selected);
                if (!links) return warn('Remova as restrições do objeto em Mais > Restrições.');
                next[selected] = null; commit(next, -1,links);
            }
        } else {
            if (tool === 'dim') {
                if (!draft.length && button(freeDim ? 'Livre' : reference ? 'Referência' : 'Restrição',x,265,220,48,!reference && !freeDim)) {
                    if (freeDim) freeDim = false;
                    else if (reference) { freeDim = true; reference = false; }
                    else reference = true;
                    warn(freeDim ? 'Cota livre, sem vínculos.' : reference ? 'Referência acompanha o desenho. Toque de novo para usar Livre.' :
                        'Com dois vínculos, a medida controla o desenho.');
                }
                if (draft.length === 2 && button('Aceitar', x, 321, 104, 48)) return change(pendingDim(),items.length);
                if (draft.length === 2 && button('Afastamento', x, 265, 220, 48, true)) return measure();
            } else if (button(tool === 'lot' ? 'Lado e ângulo' : 'Medidas', x, 265, 220, 48, true)) return measure();
            if (tool === 'lot') {
                if (draft.length < 2) {
                    if (button('Retângulo', x, 321, draft.length ? 104 : 220, 48)) return measure(true);
                } else if (button('Fechar', x, 321, 104, 48, draft.length >= 3, draft.length < 3)) closeLot();
            }
            if (draft.length && button('Cancelar', x + 112, 321, 108, 48)) draft = [];
            if (!draft.length && e && tool !== 'lot' && button('Editar seleção', x, 321, 220, 48)) tool = 'edit';
        }
    }
    function finishDesign(plan) {
        designer = null;
        if (plan && commit(plan.items, plan.index,plan.rules)) {
            pan = false; tool = 'edit';
            P.fit(items, draft);
            message = 'Alterações aplicadas. Use Desfazer para voltar à planta anterior.';
        }
        UI.invalidate();
    }
    function choose(mode) {
        more = false;
        if (mode === 'pan') { pan = !pan; return; }
        pan = false;
        if (mode === tool) return;
        if (draft.length && !confirm('Traço em andamento', 'Cancelar os pontos do traço atual?', 'Cancelar traço')) return;
        tool = mode; draft = []; dimRefs = []; freeDim = reference = false;
        if (mode !== 'edit') selected = -1;
    }
    function lockList() {
        var x = X+16;
        if (full) {
            icon('lock',42,42,aqua);
            label('Medidas travadas',74,42,T.text,4,2);
            label('TRAVAS',x,42,T.textDim);
            label(String(locks.length),x,78,aqua,4,2);
            label('Toque em uma medida',x,134,T.text);
            label('para ver as pontas,',x,158,T.text);
            label('editar ou destravar.',x,182,T.text);
            if (!locks.length) {
                label('Nenhuma medida travada',X/2,210,T.text,5,2);
                label('Toque no valor de uma cota vinculada ou de um lado do terreno.',X/2,260,T.textDim,5);
                label('Escolha Travar medida e confirme em Aplicar.',X/2,290,aqua,5);
            }
        }
        for (var j = 0; j < 6 && page+j < locks.length; j++) {
            var i = locks[page+j], dim = items[i], a = dim.refs[0][0], b = dim.refs[1][0];
            var text = meters(dim.lock)+'    '+(items[a].name || names[items[a].kind])+' #'+(a+1);
            if (a !== b) text += ' / '+(items[b].name || names[items[b].kind])+' #'+(b+1);
            if (pict('lock',text,24,88+j*68,X-46,56)) {
                locks = null;
                return editLength({index:i,review:true});
            }
        }
        if (locks.length > 6) {
            if (button('Anterior',24,Y+24,160,54,false,!page)) page -= 6;
            if (button('Próxima',196,Y+24,160,54,false,page+6 >= locks.length)) page += 6;
        }
        if (button('Voltar',x,526,220,60)) locks = null;
    }
    function morePanel(x) {
        if (pict('offset','Offset',x,76,220,60)) {
            more = false;
            if (draft.length) return warn('Conclua ou cancele o traço primeiro.');
            if (!items.some(function(e) { return e.kind !== 'dim'; }))
                return warn('Desenhe uma linha, terreno ou cômodo primeiro.');
            offset = require('offset').editor(G,P,D,items,steps[stepIndex],automatic,button,function(plan,error) {
                offset = null;
                if (error) return warn(error);
                if (plan && commit(plan.items,items.length)) {
                    tool = 'edit'; pan = false; P.fit(items,[]);
                    message = plan.count === 1 ? 'Paralela criada.' : 'Contorno criado. Desfazer remove todas as linhas.';
                }
                UI.invalidate();
            });
            UI.invalidate();
            return;
        }
        if (pict('trim','Trim',x,149,220,60,tool === 'trim')) return choose('trim');
        if (pict('split','Split',x,222,220,60,tool === 'split')) return choose('split');
        if (pict('equal','Restrições',x,295,220,60,true)) {
            more = false;
            if (draft.length) return warn('Conclua ou cancele o traço primeiro.');
            relations = require('relations')(G,C,P,D,items,rules,steps[stepIndex],automatic,button,pict,
                function(plan,links,index) {
                    relations = null;
                    if (plan && commit(plan,index,links)) {
                        tool = 'edit'; pan = false; P.fit(items,[]);
                        message = 'Restrições atualizadas. Desfazer recupera o estado anterior.';
                    }
                    UI.invalidate();
                });
            UI.invalidate();
            return;
        }
        if (pict('dim','Cota',x,372,220,60,tool === 'dim')) return choose('dim');
        if (pict('lock','Travas',x,444,220,60)) {
            more = false;
            if (draft.length) return warn('Conclua ou cancele o traço antes de editar as travas.');
            page = 0; locks = [];
            items.forEach(function(e,i) { if (e.lock) locks.push(i); });
            return;
        }
        if (button('Voltar',x,526,220,60)) more = false;
    }
    function cutPanel(x) {
        var trim = tool === 'trim';
        if (full) {
            icon(tool,x+14,94,aqua);
            label(names[tool],x+42,94,T.text,4,2);
            label(trim ? 'Toque na parte da linha' : 'Toque na linha ou no',x,142,T.text);
            label(trim ? 'que quer remover.' : 'lado para dividir.',x,163,T.text);
            label('Segure para ver a prévia.',x,205,T.textDim);
            label('Solte fora para cancelar.',x,226,T.textDim);
        }
        if (pict(trim ? 'split' : 'trim',trim ? 'Split' : 'Trim',x,265,220,48)) choose(trim ? 'split' : 'trim');
        if (button('Concluir',x,321,220,48,true)) choose('edit');
    }
    function controls() {
        var talk = pict('mic', 'Falar IA', 175, 5, 90, 54, true, false, true);
        if (talk || pict('keyboard', 'Texto IA', 273, 5, 71, 54, false, false, true)) {
            if (draft.length) return warn('Conclua ou cancele o traço antes de usar a IA.');
            if (typeof AI === 'undefined' || typeof Net === 'undefined' || typeof Net.hasToken !== 'function')
                return warn('IA requer rede e chaveiro do CelerOS (API 66). Voz requer STT (API 67).');
            designer = require('designer')(items, selected, steps[stepIndex], G, P, button, pict, finishDesign, talk,C,rules);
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
        var left = 10, widths = [123,124,115,112,112,108,X-704];
        for (var i = 0; i < modes.length; i++) {
            var mode = modes[i], w = widths[i];
            var on = mode === 'more' ? more || (!pan && cutting()) : !more && mode === (pan ? 'pan' : tool);
            if (pict(mode,names[mode],left,Y+33,w-6,66,on,false,true)) {
                if (mode === 'more') more = !more;
                else choose(mode);
                return;
            }
            left += w;
        }
        var x = X + 16;
        if (more) return morePanel(x);
        if (cutting() && !pan) cutPanel(x);
        else actions(x);
        if (pict('grid', 'Grade  ' + meters(steps[stepIndex]), x, 396, 220, 50)) stepIndex = (stepIndex + 1) % steps.length;
        if (tool === 'edit') {
            if (pict('join', 'Unir', x, 454, 104, 54, joinRooms)) joinRooms = !joinRooms;
        } else if (pict('ortho', 'Orto', x, 454, 104, 54, ortho)) ortho = !ortho;
        if (pict('dim', 'Cotas', x + 112, 454, 108, 54, automatic)) automatic = !automatic;
        if (pict('minus', '', x, 526, 57, 60)) P.zoom(0.625);
        if (pict('fit', 'Ajustar', x + 65, 526, 90, 60, false, false, true)) P.fit(items, draft);
        if (pict('plus', '', x + 163, 526, 57, 60)) P.zoom(1.6);
    }
    reset(example(), 'Exemplo');
    while (true) {
        var full = UI.begin(T.card), touch = UI.touch();
        if (designer) designer(full, touch);
        else if (pad) pad(full, previewMeasure);
        else if (files) picker(full);
        else if (locks) lockList();
        else if (relations) relations(full,touch);
        else if (offset) offset(full,touch);
        else {
            input(touch);
            if (full) paint();
            controls();
        }
        UI.end(30);
    }
})();
