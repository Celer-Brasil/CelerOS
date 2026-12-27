// Captura em pixels, calculos no mundo do desenho (cm inteiros).
module.exports = function(G, P) {
    function pick(items, x, y, mode, skip) {
        var hit, vertex, best = 15, radius = 17;
        var pt = [x,y], world = P.world(x,y);
        items.forEach(function(e, i) {
            if (e.kind === 'dim' || (mode === 'trim' && e.kind !== 'line') ||
                (mode === 'split' && e.kind === 'room')) return;
            var n = G.points(e).length;
            if (mode === 'dim') G.points(e).forEach(function(p, j) {
                if (skip && skip[0] === i && skip[1] === j) return;
                var d = G.distance(P.screen(p), pt);
                if (d < radius) { radius = d; vertex = {p:p, ref:[i,j], lock:'Vértice'}; }
            });
            G.edges(e, function(a,b,j) {
                var d = G.segmentDistance(P.screen(a), P.screen(b), pt);
                if (d > best || (hit && d === best && items[hit.i].kind === 'line' && e.kind !== 'line')) return;
                best = d;
                hit = {a:a, b:b, i:i, j:j, end:(j+1)%n, t:G.fraction(a,b,world)};
            });
        });
        return vertex || hit;
    }
    function target(items, x, y, base, whole) {
        var h = pick(items,x,y,'dim');
        if (!h || h.ref) return h;
        if (whole) return {p:[h.a,h.b], refs:[[h.i,h.j],[h.i,h.end]], lock:'Lado inteiro'};
        var t = h.t, lock = 'Na linha';
        var mid = G.lerp(h.a,h.b,0.5);
        if (G.distance(P.screen(mid), [x,y]) < 12) { t = 0.5; lock = 'Ponto médio'; }
        if (base && G.segmentDistance(h.a,h.b,base) > 0.5) {
            var foot = G.fraction(h.a,h.b,base);
            if (foot > 0 && foot < 1) { t = 'perp'; lock = 'Perpendicular'; }
        }
        var ref = [h.i,h.j,t];
        return {p:G.anchor(items,ref,base), ref:ref, lock:lock};
    }
    // Intersecoes com segmentos finitos. Uma sobreposicao colinear
    // nao define um corte univoco. Extremos em T tambem sao limites.
    function crossings(items,h) {
        var cuts = [], a = h.a, b = h.b;
        items.forEach(function(e,i) {
            if (i === h.i || e.kind === 'dim') return;
            G.edges(e, function(c,d) {
                var ca = G.cross(c,d,a), cb = G.cross(c,d,b);
                if (ca === cb || G.cross(a,b,c)*G.cross(a,b,d) > 0) return;
                var t = ca/(ca-cb);
                if (t <= 0 || t >= 1) return;
                var p = G.lerp(a,b,t);
                if (!G.same(p,a) && !G.same(p,b)) cuts.push(t);
            });
        });
        return cuts;
    }
    function plan(items,x,y,mode,step,drag) {
        // Ao passar por um cruzamento, continuar no lado tocado primeiro.
        var h = drag && drag.side;
        if (!h) {
            h = pick(items,x,y,mode);
            if (drag) drag.side = h;
        } else h.t = G.fraction(h.a,h.b,P.world(x,y));
        if (!h) return {error:mode === 'trim' ? 'Toque em uma linha aberta.' : 'Toque numa linha ou no lado de um terreno.'};
        if (!h.cuts) h.cuts = crossings(items,h);
        var cuts = h.cuts, lo = 0, hi = 1;
        var a = h.a, b = h.b, t = h.t, i = h.i;
        if (mode === 'trim') {
            if (!cuts.length) return {error:'Sem cruzamento. Use outra linha, um terreno ou um cômodo como limite.'};
            cuts.forEach(function(u) {
                if (u < t) lo = Math.max(lo,u);
                else hi = Math.min(hi,u);
            });
            if (G.same(G.lerp(a,b,lo), G.lerp(a,b,hi))) return {error:'Toque no trecho entre os cruzamentos.'};
        } else {
            // Preferir cruzamento, depois meio e por ultimo a grade projetada.
            var pixels = G.distance(P.screen(a),P.screen(b)), best = 15, snap;
            cuts.forEach(function(u) {
                var d = pixels * Math.abs(t-u);
                if (d < best) { best = d; snap = u; }
            });
            if (snap === undefined && Math.abs(t-0.5)*pixels < 12) snap = 0.5;
            if (snap === undefined) {
                var q = G.lerp(a,b,t);
                var grid = q.map(function(n) { return Math.round(n/step)*step; });
                var u = G.fraction(a,b,grid);
                if (Math.abs(u-t)*pixels <= 8 && u > 0 && u < 1) snap = u;
            }
            lo = hi = snap === undefined ? t : snap;
            var p = G.lerp(a,b,lo);
            if (G.same(p,a) || G.same(p,b)) return {error:'Escolha um ponto entre as duas pontas.'};
        }
        return {i:i, j:h.j, a:a, b:b, lo:lo, hi:hi, from:G.lerp(a,b,lo), to:G.lerp(a,b,hi)};
    }
    function apply(items,c) {
        var list = items.slice(), i = c.i, j = c.j, lo = c.lo, hi = c.hi;
        var lot = items[i].kind === 'lot', last = i;
        if (lot) {
            list[i] = G.translate(items[i],0,0);
            list[i].p.splice(j+1,0,c.from);
        } else {
            if (lo > 0) list[i] = {kind:'line',p:[c.a,c.from]};
            if (hi < 1) {
                if (lo > 0) last = list.length;
                list[last] = {kind:'line',p:[c.to,c.b]};
            }
        }
        // As pontas antigas continuam nos extremos externos do Split.
        // Recalcular as fracoes no trecho que conservou cada ponto.
        return G.follow(list, function(r, old) {
            if (r[0] !== i) return r;
            if (lot && r[1] > j) return [i,r[1]+1].concat(r.slice(2));
            if (r.length === 2) return !lot && r[1] === 1 ? [last,1] : r;
            if (lot && r[1] !== j) return r;
            var perp = r[2] === 'perp', t = perp ? G.fraction(c.a,c.b,old) : r[2];
            if (lo > 0 && t <= lo) return [i,j,perp ? 'perp' : t/lo];
            if (hi < 1 && t >= hi) return [last,lot ? j+1 : 0,perp ? 'perp' : (t-hi)/(1-hi)];
            return null;
        });
    }
    return {target:target, pick:pick, plan:plan, apply:apply};
};
