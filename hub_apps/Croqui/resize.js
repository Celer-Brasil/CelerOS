// Edicao por cota. Cada eixo tem grupos de coordenadas que se movem
// juntas: os dois cantos de uma parede e, opcionalmente, as unioes
// exatas com outros objetos. Nao soldar pontos por proximidade na tela.

function groups(G, items, axis, join, edited, roomsOnly, span) {
    var nodes = [], byPoint = {}, walls = {};
    function root(n) {
        while (n.parent) n = n.parent;
        return n;
    }
    function unite(a,b) {
        a = root(a); b = root(b);
        if (a !== b) b.parent = a;
    }
    items.forEach(function(e,i) {
        if (e.kind === 'dim' || (roomsOnly && e.kind !== 'room')) return;
        var points = G.points(e);
        nodes[i] = points.map(function(p) {
            var node = {}, key = p.join(',');
            if (join && !roomsOnly && byPoint[key]) unite(byPoint[key],node);
            byPoint[key] = node;
            return node;
        });
        // A distancia entre ambientes posiciona o conjunto. Ao editar
        // uma largura, conservar tambem os modulos ligados por vaos.
        if (e.kind === 'room' && span && span[i]) unite(nodes[i][0],nodes[i][2]);
        G.edges(e,function(a,b,j) {
            if (a[axis] !== b[axis]) return;
            var node = nodes[i][j];
            unite(node,nodes[i][(j+1)%points.length]);
            if (!join) return;
            // Uma parede comprida pode ser comum a dois comodos menores.
            var key = a[axis], lo = Math.min(a[1-axis],b[1-axis]), hi = Math.max(a[1-axis],b[1-axis]);
            var spans = walls[key] || (walls[key] = []);
            spans.forEach(function(s) {
                if (lo < s.hi && hi > s.lo) unite(s.node,node);
            });
            spans.push({lo:lo,hi:hi,node:node});
        });
    });
    // Uma cota travada entre vertices transmite o deslocamento ate
    // a outra ponta. Pontos projetados sao conferidos apos follow.
    items.forEach(function(e,i) {
        if (roomsOnly || !e.lock || i === edited) return;
        var a = e.refs[0], b = e.refs[1];
        if (a.length === 2 && b.length === 2)
            unite(nodes[a[0]][a[1]], nodes[b[0]][b[1]]);
        else if (a.length === 2 && b[2] === 'perp') {
            var row = nodes[b[0]], j = b[1];
            if (root(row[j]) === root(row[(j+1)%row.length]))
                unite(nodes[a[0]][a[1]],row[j]);
        }
    });
    return nodes.map(function(row) { return row.map(root); });
}

// O arrasto altera so paredes de comodos que compartilham um trecho.
// Resolver a vizinhanca uma vez ao pegar a alca, antes da primeira previa.
function roomDrag(G,items,hit) {
    var walls = [];
    for (var axis = 0; axis < 2; axis++) {
        var rows = groups(G,items,axis,true,-1,true);
        rows.forEach(function(row,i) {
            for (var j = 0; j < 2; j++)
                if (row[j*2] === rows[hit.i][hit.j]) walls.push({i:i,j:j,axis:axis});
        });
    }
    return function(point) {
        var next = items.slice(), issue = '';
        walls.forEach(function(w) {
            var e = items[w.i], a = w.axis, j = w.j;
            if (point[a] === e.p[j][a]) return;
            if ((e.p[j][a]-e.p[1-j][a])*(point[a]-e.p[1-j][a]) <= 0)
                issue = 'A parede ultrapassaria o lado oposto de um cômodo.';
            if (next[w.i] === e) next[w.i] = G.translate(e,0,0);
            next[w.i].p[j][a] = point[a];
        });
        if (issue) return {error:issue};
        next = G.follow(next);
        return {items:next,error:G.lockIssue(next)};
    };
}

// Um ponto fracionario participa com os pesos dos dois extremos.
// Para mover uma perpendicular, deslocar a reta de apoio em paralelo.
function shift(nodes, moving, fixed, delta) {
    if (!delta) return true;
    function ends(ref) {
        var row = nodes[ref[0]], j = ref[1];
        return [row[j],row[(j+1)%row.length]];
    }
    var pair = ends(moving), t = moving[2], hold = fixed && ends(fixed);
    // Se a ancora fixa for o meio do proprio lado, compensar no
    // extremo oposto. Ex.: +20 cm a direita e -20 cm a esquerda.
    if (hold && hold[0] !== hold[1] && typeof fixed[2] === 'number' && t === undefined) {
        var f = fixed[2];
        if (hold[0] === pair[0] && f) hold[1].delta = Math.round(-delta*(1-f)/f);
        if (hold[1] === pair[0] && f !== 1) hold[0].delta = Math.round(-delta*f/(1-f));
    }
    if (t === undefined || t === 'perp' || pair[0] === pair[1]) {
        pair[0].delta = delta;
        if (t === 'perp') pair[1].delta = delta;
        return true;
    }
    // Se a ponta fixa pertence ao mesmo lado, so a outra pode avancar.
    var a = hold && hold[0] === pair[0], b = hold && hold[0] === pair[1];
    if (a || (!b && t >= 0.5)) {
        if (!t) return false;
        pair[1].delta = Math.round(delta/t);
    } else {
        if (t === 1) return false;
        pair[0].delta = Math.round(delta/(1-t));
    }
    return true;
}

// O arredondamento independente de X e Y pode exibir um centimetro
// a mais ou a menos na diagonal. Escolher o ponto da malha mais
// proximo da direcao original com a leitura pedida.
function endpoint(G,a,b,length) {
    var factor = length/G.distance(a,b);
    var x = (b[0]-a[0])*factor, y = (b[1]-a[1])*factor;
    var best = Infinity, result;
    for (var i = Math.floor(x); i <= Math.ceil(x); i++) {
        for (var j = Math.floor(y); j <= Math.ceil(y); j++) {
            var error = (x-i)*(x-i)+(y-j)*(y-j);
            if (error < best && Math.round(Math.sqrt(i*i+j*j)) === length) {
                best = error;
                result = [a[0]+i,a[1]+j];
            }
        }
    }
    return result;
}

function adjust(G,items,index,dim,length,fixed,join) {
    var p = dim.p, refs = dim.refs || [], k = 1-fixed, ref = refs[k];
    var conflict = {error:'Não foi possível manter a ponta fixa. Troque a ponta ou separe as uniões.'};
    if (!(length > 0 && length <= 1000000 && Math.round(length) === length))
        return {error:'Use de 0,01 a 10000 m.'};
    if (Math.round(G.distance(p[0],p[1])) === length) return {items:items,dim:dim,count:0};
    var next = items.slice(), count = 0, axes = [], target = p.slice();
    var span = [];
    function spacing(pair) {
        var a = pair[0], b = pair[1];
        if (!a || !b || a[0] === b[0]) return;
        if (items[a[0]].kind === 'room' && items[b[0]].kind === 'room')
            span[a[0]] = span[b[0]] = true;
    }
    spacing(refs);
    items.forEach(function(e) { if (e.lock) spacing(e.refs); });
    if (refs[0] && refs[1] && refs[0][0] === refs[1][0]) span[refs[0][0]] = false;
    target[k] = endpoint(G,p[fixed],p[k],length);
    if (!target[k]) return conflict;
    for (var axis = 0; axis < 2; axis++) {
        var d = target[k][axis]-p[k][axis];
        if (!ref || !d) continue;
        axes[axis] = groups(G,items,axis,join,index,false,span);
        if (!shift(axes[axis],ref,refs[fixed],d)) return conflict;
    }
    if (!ref) {
        next[index] = {kind:'dim',p:target,off:dim.off};
        if (dim.refs) next[index].refs = dim.refs;
    } else {
        for (var i = 0; i < items.length; i++) {
            var e = items[i];
            if (e.kind === 'dim') continue;
            var copy = null;
            for (var j = 0; j < e.p.length; j++) {
                var vertex = e.kind === 'room' ? j*2 : j;
                for (axis = 0; axis < 2; axis++) {
                    var move = axes[axis] && axes[axis][i][vertex].delta;
                    if (!move) continue;
                    if (!copy) copy = G.translate(e,0,0);
                    copy.p[j][axis] += move;
                }
            }
            if (!copy) continue;
            var reason = G.error(copy);
            if (reason) return {error:reason};
            if (G.stats(e).area * G.stats(copy).area < 0 ||
                (e.kind === 'room' && [0,1].some(function(u) {
                    return (e.p[1][u]-e.p[0][u])*(copy.p[1][u]-copy.p[0][u]) < 0;
                }))) return {error:'A medida inverteria um contorno. Troque a ponta fixa.'};
            next[i] = copy;
            count++;
        }
    }
    next = G.follow(next);
    for (var n = 0; n < items.length; n++)
        if (items[n].refs && !next[n].refs) return {error:'Outra cota ficaria com tamanho zero.'};
    var result = index < 0 ? {p:refs.map(function(r) { return G.anchor(next,r); })} : next[index];
    if (!G.same(result.p[fixed],p[fixed])) return conflict;
    if (Math.round(G.distance(result.p[0],result.p[1])) !== length)
        return {error:'Medida incompatível com os vínculos. Tente outra ponta ou medida.'};
    return {items:next,dim:result,count:count};
}
function resize(G,items,index,dim,length,fixed,join,locked,solver,rules) {
    var plan = adjust(G,items,index,dim,length,fixed,join);
    if (plan.error) return plan;
    if (locked === undefined) locked = !!(dim.refs && dim.refs[0] && dim.refs[1]);
    if (locked || dim.lock) {
        if (!dim.refs || !dim.refs[0] || !dim.refs[1]) return {error:'Vincule as duas pontas antes de travar.'};
        // Ao travar um lado azul, materializar a cota sem duplicar
        // a automatica. Nunca alterar a lista original da previa.
        plan.items = plan.items.slice();
        plan.index = index < 0 ? plan.items.length : index;
        plan.dim = G.withLock({p:plan.dim.p,off:dim.off,refs:dim.refs},locked);
        plan.items[plan.index] = plan.dim;
    }
    if (solver && rules.length && solver.issue(plan.items,rules)) {
        var refs = dim.refs || [];
        var solved = solver.solve(plan.items,rules,{fixed:refs[fixed],prefer:refs});
        if (solved.error) return solved;
        plan.items = solved.items;
        var active = plan.index === undefined ? index : plan.index;
        if (active >= 0) plan.dim = plan.items[active];
        else plan.dim = {p:refs.map(function(r) { return G.anchor(plan.items,r); })};
        if (Math.round(G.stats(plan.dim).length) !== length ||
            !G.same(plan.dim.p[fixed],dim.p[fixed])) return {error:'Conflito com a medida solicitada.'};
        plan.count = 0;
        plan.items.forEach(function(e,i) {
            if (e.kind !== 'dim' && JSON.stringify(e.p) !== JSON.stringify(items[i].p)) plan.count++;
        });
    }
    var issue = G.lockIssue(plan.items);
    if (issue) return {error:issue};
    if (!G.valid({version:1,items:plan.items})) return {error:'Limite de objetos, pontos ou coordenadas.'};
    return plan;
}
resize.roomDrag = roomDrag;
module.exports = resize;
