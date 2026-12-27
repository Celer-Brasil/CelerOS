// Restricoes sobre vertices [objeto, canto] e lados [objeto, inicio].
// O documento guarda as relacoes, nunca coordenadas de tela.
module.exports = function(G) {
    var names = {equal:'Igual',h:'Horizontal',v:'Vertical',fix:'Ponto fixo',co:'Coincidente',on:'Ponto na linha'};
    var conflict = 'Restrições incompatíveis. Revise as medidas e os pontos fixos.';
    function end(items,r) {
        return [r[0],(r[1]+1)%G.points(items[r[0]]).length];
    }
    function edge(items,r) { return [G.anchor(items,r),G.anchor(items,end(items,r))]; }
    function length(items,r) {
        var p = edge(items,r);
        return Math.round(G.distance(p[0],p[1]));
    }
    function issue(items,rules) {
        if (!Array.isArray(rules) || rules.length > 64) return 'Use até 64 restrições geométricas.';
        function ref(r,side) {
            return Array.isArray(r) && r.length === 2 && G.anchor(items,r) &&
                !(side && items[r[0]].kind === 'line' && r[1] !== 0);
        }
        for (var i = 0; i < rules.length; i++) {
            var r = rules[i], bad = 'Restrição inválida.';
            if (!r || typeof r.kind !== 'string' || !Object.prototype.hasOwnProperty.call(names,r.kind) ||
                !ref(r.a,r.kind === 'equal')) return bad;
            var a = G.anchor(items,r.a), b, ok;
            if (r.kind === 'fix') {
                if (r.b !== undefined || !Array.isArray(r.p) || r.p.length !== 2) return bad;
                ok = G.same(a,r.p);
            } else {
                if (!ref(r.b,r.kind === 'equal' || r.kind === 'on') || G.same(r.a,r.b)) return bad;
                b = G.anchor(items,r.b);
                if (r.kind === 'equal') ok = length(items,r.a) === length(items,r.b);
                if (r.kind === 'h') ok = a[1] === b[1];
                if (r.kind === 'v') ok = a[0] === b[0];
                if (r.kind === 'co') ok = G.same(a,b);
                if (r.kind === 'on') ok = G.segmentDistance(b,G.anchor(items,end(items,r.b)),a) <= 0.71;
            }
            if (!ok) return 'Conflito com ' + names[r.kind] + ' #' + (i+1) + '.';
        }
        return '';
    }
    function uses(rules,i) {
        return rules.some(function(r) { return r.a[0] === i || (r.b && r.b[0] === i); });
    }
    function remove(rules,i) {
        if (uses(rules,i)) return null;
        var copy = JSON.parse(JSON.stringify(rules));
        copy.forEach(function(r) {
            if (r.a[0] > i) r.a[0]--;
            if (r.b && r.b[0] > i) r.b[0]--;
        });
        return copy;
    }
    // Equacoes esparsas. Um pivo por coordenada independente, com
    // substituicao reversa. Preferencias so ocupam graus de liberdade livres.
    function system() {
        var rows = {}, order = [], eps = 1e-8;
        function add(row,k) {
            var p, j, x, best;
            // Um pivo so aponta para pivos posteriores. Eliminar na
            // ordem de entrada evita reintroduzir uma variavel ja tratada.
            var rank = 0;
            while (rank <= order.length) {
                p = null; best = eps;
                var first = order.length;
                for (j in row) {
                    if (Math.abs(row[j]) < eps) { delete row[j]; continue; }
                    if (rows[j] && rows[j].rank < first) { first = rows[j].rank; p = j; }
                    if (first === order.length && Math.abs(row[j]) > best) { best = Math.abs(row[j]); p = j; }
                }
                if (p === null) return Math.abs(k) < 0.001;
                x = row[p];
                delete row[p];
                if (!rows[p]) {
                    for (j in row) row[j] /= x;
                    rows[p] = {v:row,k:k/x,rank:order.length};
                    order.push(p);
                    return true;
                }
                var prev = rows[p];
                rank = prev.rank+1;
                k -= x*prev.k;
                for (j in prev.v) row[j] = (row[j] || 0)-x*prev.v[j];
            }
            return false;
        }
        function values() {
            var result = {};
            for (var i = order.length-1; i >= 0; i--) {
                var p = order[i], r = rows[p], n = r.k;
                for (var j in r.v) n -= result[j]*r.v[j];
                result[p] = n;
            }
            return result;
        }
        return {add:add,values:values};
    }

    // Os quatro cantos de um comodo usam apenas dois X e dois Y.
    function key(items,r,d) {
        var j = r[1];
        if (items[r[0]].kind === 'room') j = d ? (j >= 2 ? 1 : 0) : (j === 1 || j === 2 ? 1 : 0);
        return r[0]*128+j*2+d;
    }
    function solve(items,rules,opt) {
        opt = opt || {};
        var work = items, fail = {error:conflict}, pass;
        if (rules.length > 64) return {error:'Use até 64 restrições geométricas.'};
        // Ao girar uma linha em 90 graus, a projecao na direcao antiga
        // seria zero. Iniciar a linearizacao ja na direcao solicitada.
        var turns = [];
        rules.forEach(function(r) {
            if ((r.kind !== 'h' && r.kind !== 'v') || r.a[0] !== r.b[0]) return;
            var i = r.a[0], e = items[i], d = r.kind === 'h' ? 0 : 1;
            if (e.kind !== 'line' || e.p[0][1-d] === e.p[1][1-d]) return;
            var delta = (e.p[1][d]-e.p[0][d]) || (e.p[1][1-d]-e.p[0][1-d]);
            var n = Math.round(G.distance(e.p[0],e.p[1]))*(delta < 0 ? -1 : 1);
            if (work === items) work = items.slice();
            work[i] = G.translate(e,0,0);
            work[i].p[1][1-d] = e.p[0][1-d];
            work[i].p[1][d] = e.p[0][d]+n;
            turns.push({i:i,d:d,n:n});
        });
        function step() {
            var sys = system(), vars = {}, ok = true;
            function term(row,r,d,w) {
                var id = key(work,r,d);
                row[id] = (row[id] || 0)+w;
                if (vars[id] === undefined) vars[id] = G.anchor(work,r)[d];
            }
            function place(r,p,hard) {
                for (var d = 0; d < 2; d++) {
                    var row = {};
                    term(row,r,d,1);
                    if (!sys.add(row,p[d]) && hard) ok = false;
                }
            }
            function align(a,b,d,hard) {
                var row = {};
                term(row,a,d,1); term(row,b,d,-1);
                if (!sys.add(row,0) && hard) ok = false;
            }
            function point(row,r,d,w,base) {
                if (r.length === 2) return term(row,r,d,w);
                var s = end(work,r), a = [r[0],r[1]];
                var t = r[2] === 'perp' ? G.fraction(G.anchor(work,a),G.anchor(work,s),base) : r[2];
                term(row,a,d,w*(1-t)); term(row,s,d,w*t);
            }
            // Linearizar a distancia na direcao da ultima iteracao.
            function distance(row,a,b,sign) {
                var p = G.anchor(work,a), q = G.anchor(work,b,p), len = G.distance(p,q);
                if (!len) { ok = false; return; }
                for (var d = 0; d < 2; d++) {
                    var w = sign*(q[d]-p[d])/len;
                    point(row,b,d,w,p); point(row,a,d,-w);
                }
            }
            rules.forEach(function(r) {
                var a = r.a, b = r.b, row = {};
                if (r.kind === 'fix') place(a,r.p,true);
                if (r.kind === 'co' || r.kind === 'v') align(a,b,0,true);
                if (r.kind === 'co' || r.kind === 'h') align(a,b,1,true);
                if (r.kind === 'equal') {
                    distance(row,a,end(work,a),1); distance(row,b,end(work,b),-1);
                    if (!sys.add(row,0)) ok = false;
                }
                if (r.kind === 'on') {
                    var p = G.anchor(work,a), e = edge(work,b), t = G.fraction(e[0],e[1],p);
                    for (var d = 0; d < 2; d++) {
                        row = {}; term(row,a,d,1); term(row,b,d,t-1); term(row,end(work,b),d,-t);
                        if (!sys.add(row,0)) ok = false;
                    }
                }
            });
            work.forEach(function(e) {
                if (!e.lock) return;
                if (!e.refs || !e.refs[0] || !e.refs[1]) { ok = false; return; }
                var row = {};
                distance(row,e.refs[0],e.refs[1],1);
                if (!sys.add(row,e.lock)) ok = false;
            });
            if (opt.fixed && opt.fixed.length === 2) place(opt.fixed,G.anchor(items,opt.fixed),true);
            if (!ok) return null;
            turns.forEach(function(t) {
                var row = {};
                term(row,[t.i,1],t.d,1); term(row,[t.i,0],t.d,-1);
                sys.add(row,t.n);
            });
            // Conservar alinhamentos ja existentes e a geometria solicitada.
            items.forEach(function(e,i) {
                if (e.kind === 'dim' || e.kind === 'room') return;
                G.edges(e,function(a,b,j) {
                    var r = [i,j];
                    if (a[0] === b[0]) align(r,end(items,r),0,false);
                    if (a[1] === b[1]) align(r,end(items,r),1,false);
                });
            });
            if (opt.prefer) opt.prefer.forEach(function(r) {
                if (r && r.length === 2) place(r,G.anchor(items,r),false);
            });
            // Igual deve poder encurtar uma diagonal sem dobrar sua direcao.
            // Nas proximas iteracoes, liberar o angulo para arredondar em cm.
            if (!pass) rules.forEach(function(r) {
                if (r.kind !== 'equal') return;
                [r.a,r.b].forEach(function(a) {
                    if (items[a[0]].kind !== 'line') return;
                    var b = end(work,a), p = G.anchor(work,a), q = G.anchor(work,b);
                    var dx = q[0]-p[0], dy = q[1]-p[1], row = {};
                    if (!dx || !dy) return;
                    term(row,b,0,dy); term(row,a,0,-dy);
                    term(row,b,1,-dx); term(row,a,1,dx);
                    sys.add(row,0);
                });
            });
            // Priorizar a forma dos ambientes ao reposicionar por um vao.
            items.forEach(function(e,i) {
                if (e.kind !== 'room') return;
                for (var d = 0; d < 2; d++) {
                    var row = {};
                    term(row,[i,2],d,1); term(row,[i,0],d,-1);
                    sys.add(row,e.p[1][d]-e.p[0][d]);
                }
            });
            for (var id in vars) {
                var row = {}; row[id] = 1; sys.add(row,vars[id]);
            }
            var vals = sys.values();
            return G.follow(items.map(function(e,i) {
                if (e.kind === 'dim') return e;
                var copy = G.translate(e,0,0);
                copy.p.forEach(function(p,j) {
                    for (var d = 0; d < 2; d++) {
                        var v = vals[i*128+j*2+d];
                        if (v !== undefined) p[d] = Math.round(v);
                    }
                });
                return copy;
            }));
        }
        for (pass = 0; pass < 6; pass++) {
            var next = step();
            if (!next) return fail;
            if (!issue(next,rules) && !G.lockIssue(next)) {
                if (!G.valid({version:1,items:next})) return {error:'A solução criaria uma forma inválida.'};
                for (var i = 0; i < next.length; i++) {
                    var e = next[i];
                    if (items[i].refs && !e.refs) return fail;
                    if (e.kind === 'lot' && G.stats(e).area * G.stats(items[i]).area < 0) return fail;
                    if (e.kind === 'room' && [0,1].some(function(d) {
                        return (e.p[0][d]-e.p[1][d])*(items[i].p[0][d]-items[i].p[1][d]) < 0;
                    })) return fail;
                }
                return {items:next};
            }
            if (JSON.stringify(work) === JSON.stringify(next)) return fail;
            work = next;
        }
        return fail;
    }
    return {names:names,end:end,edge:edge,issue:issue,uses:uses,remove:remove,solve:solve};
};
