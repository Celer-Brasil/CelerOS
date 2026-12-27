// Offset em cm. A direcao positiva fica a esquerda de A -> B.
function parallel(G,a,b,d) {
    // A mesma translacao nas duas pontas preserva a inclinacao. Em
    // diagonais o arredondamento mais proximo pode errar a cota em 1 cm.
    var q = G.offset(a,b,d)[0], len = G.distance(a,b), best = Infinity, start;
    for (var x = Math.floor(q[0]); x <= Math.ceil(q[0]); x++) {
        for (var y = Math.floor(q[1]); y <= Math.ceil(q[1]); y++) {
            var p = [x,y], error = G.distance(q,p);
            if (error < best && Math.round(Math.abs(G.cross(a,b,p))/len) === Math.abs(d)) {
                start = p; best = error;
            }
        }
    }
    if (!start) return null;
    return [start,[b[0]+start[0]-a[0],b[1]+start[1]-a[1]]];
}
// Intersecao das retas deslocadas em cada canto. O contorno so e aceito
// enquanto os lados mantem o sentido e a topologia do original.
function contour(G,source,d) {
    var p = G.points(source), n = p.length, normals = [];
    for (var i = 0; i < n; i++) {
        var a = p[i], b = p[(i+1)%n], len = G.distance(a,b);
        normals.push([(a[1]-b[1])/len,(b[0]-a[0])/len]);
    }
    var q = p.map(function(v,j) {
        var u = normals[(j+n-1)%n], w = normals[j];
        var k = d/(1 + u[0]*w[0] + u[1]*w[1]);
        return [Math.round(v[0]+k*(u[0]+w[0])),Math.round(v[1]+k*(u[1]+w[1]))];
    });
    var loop = {kind:'lot',p:q};
    if (G.error(loop)) return null;
    var inside = G.stats(source).area*d > 0;
    for (i = 0; i < n; i++) {
        var j = (i+1)%n;
        if ((q[j][0]-q[i][0])*(p[j][0]-p[i][0]) + (q[j][1]-q[i][1])*(p[j][1]-p[i][1]) <= 0)
            return null;
        if (inside ? !G.contains(source,q[i]) : !G.contains(loop,p[i])) return null;
        // Numa reentrancia um lado pode atravessar outro trecho do
        // original. Conferir tambem a folga, com tolerancia de meio centimetro
        // em cada eixo.
        for (var t = 0; t < n; t++) {
            var end = (t+1)%n;
            if (G.intersects(q[i],q[j],p[t],p[end]) ||
                G.segmentDistance(p[t],p[end],q[i]) < Math.abs(d)-Math.SQRT1_2 ||
                G.segmentDistance(q[i],q[j],p[t]) < Math.abs(d)-Math.SQRT1_2) return null;
        }
    }
    return q;
}
function build(G,items,side,d,whole) {
    if (!d || d !== Math.round(d) || Math.abs(d) > 1000000) return {error:'Use de 0,01 a 10000 m.'};
    var source = items[side.i], lines = [];
    if (whole && source.kind !== 'line') {
        var q = contour(G,source,d);
        if (!q) return {error:'O contorno não cabe. Reduza o afastamento ou inverta o lado.'};
        q.forEach(function(a,i) { lines.push({kind:'line',p:[a,q[(i+1)%q.length]]}); });
    } else {
        var pair = parallel(G,side.a,side.b,d);
        if (!pair) return {error:'Não foi possível arredondar a paralela.'};
        var line = {kind:'line',p:pair}, issue = G.error(line);
        if (issue) return {error:issue};
        lines.push(line);
    }
    var next = items.concat(lines);
    if (!G.valid({version:1,items:next})) return {error:'Limite de 80 objetos ou 256 pontos.'};
    return {items:next, count:lines.length};
}
module.exports = build;
module.exports.editor = function(G,P,D,items,step,auto,button,close) {
    var T = System.theme(), aqua = 0x2EB9, x = P.right+16, label = P.label;
    var side, closed, whole = false, sign, cm, pad, plan, warning = '', reviewing = false;
    function calculate() {
        plan = build(G,items,side,sign*cm,whole);
        reviewing = true;
        UI.invalidate();
    }
    function measure() {
        pad = require('measure')('offset',{off:cm},null,G,P,button,function(value,error) {
            pad = null;
            if (error || (!value && !reviewing)) return close(null,error);
            if (value) { cm = value; calculate(); }
            UI.invalidate();
        });
        UI.invalidate();
    }
    function stroke(a,b,color) {
        P.line(P.screen(a),P.screen(b),color,5);
    }
    function draw() {
        P.render(items,-1,[],step,auto,'preview',null);
        if (!side) return;
        System.setClip(0,64,P.right,P.bottom-64);
        function base(a,b) { stroke(a,b,0x0252); }
        if (whole) G.edges(items[side.i],base);
        else base(side.a,side.b);
        if (reviewing) {
            if (!plan.error) {
                for (var i = items.length; i < plan.items.length; i++) {
                    var p = plan.items[i].p;
                    stroke(p[0],p[1],0x03AE);
                }
            }
        } else {
            var pair = G.offset(side.a,side.b,sign*cm);
            stroke(pair[0],pair[1],0x03AE);
        }
        System.clearClip();
    }
    function pick(t) {
        if ((!t.down && !t.released) || !P.inside(t.sx,t.sy)) return;
        if (!side) {
            side = D.pick(items,t.sx,t.sy,'edge');
            if (!side) {
                warning = 'Toque mais perto de uma linha ou parede.';
                UI.invalidate();
                return;
            }
            warning = '';
            closed = items[side.i].kind !== 'line';
            sign = G.stats(items[side.i]).area < 0 ? -1 : 1;
            cm = step;
        }
        var gap = G.cross(side.a,side.b,P.world(t.x,t.y))/G.distance(side.a,side.b);
        var drag = G.distance([t.x,t.y],[t.sx,t.sy]) >= 10;
        if (drag) {
            sign = gap < 0 ? -1 : 1;
            cm = Math.min(1000000,Math.max(1,Math.round(Math.abs(gap)/step))*step);
        }
        UI.invalidate();
        if (t.released) {
            if (!P.inside(t.x,t.y)) side = null;
            else if (drag) calculate();
            else measure();
        }
    }
    return function(full,t) {
        if (pad) return pad(full);
        if (!reviewing) pick(t);
        if (full) {
            label('Offset',22,32,T.text,4,2);
            label(reviewing ? 'Prévia' : 'Escolher lado',P.right-22,32,aqua,6,2);
            if (reviewing && !plan.error) P.framed(plan.items,draw);
            else draw();
            if (reviewing) {
                label('AFASTAMENTO',x,86,T.textDim);
                var inside = G.stats(items[side.i]).area*sign > 0;
                var title = whole ? 'Contorno' : 'Paralela';
                label(title,x,32,T.text,4,2);
                label(closed ? inside ? 'Para dentro' : 'Para fora' : 'Linha independente',x,273,T.text);
                var status = plan.error || (whole ? plan.count+' linhas' : '1 linha')+' a '+P.meters(cm);
                label(status,22,P.bottom+34,plan.error ? T.warn : aqua,4,System.textWidth(status,2)<P.right-45 ? 2 : 1);
                label(plan.error ? 'O desenho original foi mantido.' : 'Azul indica a origem. Verde mostra as novas linhas.',
                      22,P.bottom+75,T.textDim);
            } else {
                label('Paralela',x,32,T.text,4,2);
                label('Toque em um lado',x,110,T.text);
                label('para digitar a medida.',x,136,T.text);
                label('Ou arraste para usar',x,198,T.text);
                label('a grade de '+P.meters(step)+'.',x,224,T.text);
                if (side) label(P.meters(cm),x,299,aqua,4,2);
                label(warning || 'Escolha uma linha ou um lado de terreno ou cômodo.',22,P.bottom+34,warning ? T.warn : T.text);
                label('Solte fora da folha para cancelar o arrasto.',22,P.bottom+75,T.textDim);
            }
        }
        if (reviewing) {
            if (button(P.meters(cm),x,106,220,57,true)) return measure();
            if (button('Inverter lado',x,184,220,54)) { sign = -sign; return calculate(); }
            if (closed && button('Contorno inteiro',x,307,220,56,whole)) { whole = !whole; return calculate(); }
            if (button('Trocar origem',x,380,220,56)) {
                side = null; reviewing = whole = false; UI.invalidate(); return;
            }
            if (button('Aplicar',x,522,220,62,!plan.error,!!plan.error)) return close(plan);
        }
        if (button('Cancelar',x,454,220,56)) close(null);
    };
};
