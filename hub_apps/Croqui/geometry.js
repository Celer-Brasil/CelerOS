// Coordenadas cartesianas em centimetros inteiros. Norte para cima.
function same(a, b) { return a[0] === b[0] && a[1] === b[1]; }
function distance(a, b) {
    var x = b[0] - a[0], y = b[1] - a[1];
    return Math.sqrt(x * x + y * y);
}
function polar(a, len, degrees) {
    var t = degrees * Math.PI / 180;
    return [a[0] + Math.round(len * Math.cos(t)), a[1] + Math.round(len * Math.sin(t))];
}
function cross(a, b, c) {
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
}
function segmentDistance(a, b, p) {
    var x = b[0] - a[0], y = b[1] - a[1];
    var t = ((p[0] - a[0]) * x + (p[1] - a[1]) * y) / (x * x + y * y || 1);
    t = Math.min(1, Math.max(0, t));
    return distance(p, [a[0] + t * x, a[1] + t * y]);
}
function intersects(a, b, c, d) {
    function overlap(i) {
        return Math.max(a[i], b[i]) >= Math.min(c[i], d[i]) &&
               Math.max(c[i], d[i]) >= Math.min(a[i], b[i]);
    }
    return overlap(0) && overlap(1) && cross(a, b, c) * cross(a, b, d) <= 0 &&
           cross(c, d, a) * cross(c, d, b) <= 0;
}
function closed(e) { return e.kind === 'lot' || e.kind === 'room'; }
function contains(e, p) {
    if (!closed(e)) return false;
    var inside = false;
    edges(e, function(a, b) {
        if ((a[1] > p[1]) !== (b[1] > p[1]) &&
            p[0] < a[0] + (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1])) inside = !inside;
    });
    return inside;
}
function translate(e, dx, dy) {
    var copy = {kind: e.kind, p: e.p.map(function(p) { return [p[0] + dx, p[1] + dy]; })};
    if (e.name) copy.name = e.name;
    if (e.kind === 'dim') copy.off = e.off;
    return copy;
}
function points(e) {
    var a = e.p[0], b = e.p[1];
    return e.kind === 'room' ? [a, [b[0], a[1]], b, [a[0], b[1]]] : e.p;
}
function edges(e, fn) {
    var p = points(e), n = p.length;
    for (var i = 0; i < (closed(e) ? n : n - 1); i++) fn(p[i], p[(i + 1) % n], i);
}
function stats(e) {
    var area = 0, length = 0;
    edges(e, function(a, b) {
        area += a[0] * b[1] - b[0] * a[1];
        length += distance(a, b);
    });
    return {area: closed(e) ? area / 2 : 0, length: length};
}
// Linhas de cota paralelas ao segmento, com afastamento assinado.
function offset(a, b, d) {
    var k = d / (distance(a, b) || 1);
    var x = (a[1] - b[1]) * k, y = (b[0] - a[0]) * k;
    return [[a[0] + x, a[1] + y], [b[0] + x, b[1] + y]];
}
function integer(x) {
    return typeof x === 'number' && Math.abs(x) <= 1000000 && Math.round(x) === x;
}
function error(e) {
    if (!e || ['lot', 'room', 'line', 'dim'].indexOf(e.kind) < 0 || !Array.isArray(e.p))
        return 'Objeto inválido';
    var p = e.p, n = p.length, i, j, a, b, c;
    if (e.kind === 'lot' ? n < 3 || n > 64 : n !== 2) return 'Use de 3 a 64 vértices';
    for (i = 0; i < n; i++) {
        a = p[i];
        if (!Array.isArray(a) || a.length !== 2 || !integer(a[0]) || !integer(a[1]))
            return 'Coordenada inválida';
        for (j = 0; j < i; j++) if (same(a, p[j])) return 'Pontos repetidos';
    }
    if (e.kind === 'dim' && !integer(e.off)) return 'Cota inválida';
    if (e.name !== undefined && (typeof e.name !== 'string' || !/^[ -~À-ÿ]{1,18}$/.test(e.name)))
        return 'Use até 18 caracteres no nome.';
    if (closed(e) && !stats(e).area) return 'A área precisa ser maior que zero';
    if (e.kind !== 'lot') return '';
    for (i = 0; i < n; i++) {
        a = p[i]; b = p[(i + 1) % n]; c = p[(i + 2) % n];
        if (!cross(a, b, c) && (b[0] - a[0]) * (c[0] - b[0]) + (b[1] - a[1]) * (c[1] - b[1]) < 0)
            return 'Lados sobrepostos';
        for (j = i + 2; j < n; j++)
            if (!(i === 0 && j === n - 1) && intersects(a, b, p[j], p[(j + 1) % n]))
                return 'Os lados do terreno se cruzam';
    }
    return '';
}
// refs da cota: [indice do objeto, vertice] ou [objeto, lado, fracao].
// A projecao perpendicular depende da primeira ponta, nunca de outra cota.
function fraction(a, b, p) {
    var x = b[0] - a[0], y = b[1] - a[1];
    return Math.max(0, Math.min(1, ((p[0]-a[0])*x + (p[1]-a[1])*y) / (x*x + y*y || 1)));
}
function lerp(a, b, t) {
    return [Math.round(a[0]+(b[0]-a[0])*t), Math.round(a[1]+(b[1]-a[1])*t)];
}
function anchor(list, ref, base) {
    if (!Array.isArray(ref) || (ref.length !== 2 && ref.length !== 3) ||
        !integer(ref[0]) || !integer(ref[1])) return null;
    var e = list[ref[0]], j = ref[1];
    if (!e || e.kind === 'dim') return null;
    var p = points(e), a = p[j], b = p[(j+1) % p.length], t = ref[2];
    if (!a) return null;
    if (ref.length === 2) return a;
    if (e.kind === 'line' && j !== 0) return null;
    if (t === 'perp' && base) t = fraction(a, b, base);
    return typeof t === 'number' && t >= 0 && t <= 1 ? lerp(a,b,t) : null;
}
// Manter os buracos de exclusao ate remapear todos os indices. Uma
// referencia removida deixa a ponta em sua ultima coordenada valida.
function follow(list, remap) {
    var index = [], result = [];
    list.forEach(function(e, i) {
        if (e) { index[i] = result.length; result.push(e); }
    });
    result.forEach(function(e, i) {
        if (e.kind !== 'dim' || !e.refs) return;
        var p = e.p.slice(), refs = [null,null];
        e.refs.forEach(function(r, k) {
            if (r && remap) r = remap(r,e.p[k]);
            var q = r && anchor(list, r, k ? p[0] : null);
            if (!q) return;
            p[k] = q;
            refs[k] = r.slice();
            refs[k][0] = index[r[0]];
        });
        if (same(p[0],p[1])) { p = e.p; refs = [null,null]; }
        var dim = {kind:'dim', p:p, off:e.off};
        if (refs[0] || refs[1]) dim.refs = refs;
        if (e.lock) dim.lock = e.lock;
        result[i] = dim;
    });
    return result;
}
// Conferir depois de follow, inclusive quando uma exclusao ou corte
// desvinculou a cota mas deixou o ultimo comprimento no desenho.
function lockIssue(items) {
    for (var i = 0; i < items.length; i++) {
        var e = items[i];
        if (e.lock && (!e.refs || !e.refs[0] || !e.refs[1] ||
            Math.round(distance(e.p[0],e.p[1])) !== e.lock))
            return 'Cota de ' + (e.lock/100).toFixed(2).replace('.',',') + ' m travada. Confira em Mais > Travas.';
    }
    return '';
}
function withLock(e,locked) {
    var dim = {kind:'dim',p:e.p,off:e.off,refs:e.refs};
    if (locked) dim.lock = Math.round(distance(e.p[0],e.p[1]));
    return dim;
}
// A cota vinculada ao lado inteiro substitui a automatica no papel e no DXF.
function dimensioned(items, pending) {
    var marked = [];
    function mark(e) {
        if (!e.refs) return;
        var a = e.refs[0], b = e.refs[1];
        if (!a || !b || a.length !== 2 || b.length !== 2 || a[0] !== b[0]) return;
        var i = a[0], lot = items[i];
        if (!lot || lot.kind !== 'lot') return;
        if (!marked[i]) marked[i] = [];
        if ((a[1]+1)%lot.p.length === b[1]) marked[i][a[1]] = true;
        if ((b[1]+1)%lot.p.length === a[1]) marked[i][b[1]] = true;
    }
    items.forEach(mark);
    if (pending) mark(pending);
    return marked;
}
function valid(doc) {
    if (!doc || doc.version !== 1 || !Array.isArray(doc.items) || doc.items.length > 80) return false;
    var count = 0;
    for (var i = 0; i < doc.items.length; i++) {
        if (error(doc.items[i])) return false;
        count += doc.items[i].p.length;
    }
    if (count > 256 || lockIssue(doc.items)) return false;
    return doc.items.every(function(e) {
        if (e.lock !== undefined && (e.kind !== 'dim' || !integer(e.lock) || e.lock <= 0)) return false;
        if (e.refs === undefined) return true;
        return e.kind === 'dim' && Array.isArray(e.refs) && e.refs.length === 2 && e.refs.every(function(r,k) {
            if (r === null) return true;
            var q = anchor(doc.items, r, k ? e.p[0] : null);
            return q && same(q,e.p[k]);
        });
    });
}

module.exports = {
    lockIssue:lockIssue, withLock:withLock,
    same: same, distance: distance, polar: polar, cross: cross, segmentDistance: segmentDistance,
    points: points, edges: edges, stats: stats, offset: offset, error: error, valid: valid,
    dimensioned: dimensioned, follow: follow, anchor: anchor, lerp: lerp, fraction: fraction,
    contains: contains, intersects: intersects, translate: translate
};
