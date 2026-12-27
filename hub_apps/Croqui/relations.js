// Selecao por toque, previa e lista de restricoes do esboco.
module.exports = function(G,C,P,D,items,rules,step,auto,button,pict,close) {
    var T = System.theme(), aqua = 0x2EB9, x = P.right+16, label = P.label;
    var types = ['equal','h','v','fix','co'], mode = 'equal', first, rule, plan, warning = '';
    var list = false, page = 0, inspect = -1;
    var hints = {
        equal:'Toque no primeiro lado e depois no lado que terá o mesmo comprimento.',
        h:'Toque numa linha ou em dois pontos para alinhar na horizontal.',
        v:'Toque numa linha ou em dois pontos para alinhar na vertical.',
        fix:'Toque no vértice que deve manter a posição X e Y.',
        co:'Toque no ponto a vincular e depois em outro ponto ou numa linha.'
    };
    function clear() {
        first = rule = plan = null; warning = ''; inspect = -1; UI.invalidate();
    }
    function duplicate(r) {
        return rules.some(function(s) {
            if (s.kind !== r.kind) return false;
            if (r.kind === 'fix') return G.same(r.a,s.a);
            return (G.same(r.a,s.a) && G.same(r.b,s.b)) ||
                (r.kind !== 'on' && G.same(r.a,s.b) && G.same(r.b,s.a));
        });
    }
    function choose(r) {
        if ((r.b && G.same(r.a,r.b)) || duplicate(r)) {
            warning = 'Seleção repetida. Escolha outro elemento.'; return;
        }
        rule = r;
        var preferred = [r.a];
        if (r.kind === 'equal') preferred.push(C.end(items,r.a),r.b);
        if (r.kind === 'on') preferred = [r.b,C.end(items,r.b)];
        if (r.kind === 'co') preferred = [r.b];
        plan = C.solve(items,rules.concat([r]),{prefer:preferred});
        warning = plan.error || '';
    }
    function pick(u,v) {
        warning = '';
        // Dois toques no mesmo lugar podem unir pontas ja sobrepostas.
        var hit = D.pick(items,u,v,mode === 'equal' ? 'edge' : 'dim',mode === 'co' ? first : null);
        var point = hit && hit.ref, side = hit && !point && [hit.i,hit.j];
        if (!hit) { warning = 'Toque mais perto de um canto ou lado.'; return; }
        if (mode === 'equal') {
            if (first) choose({kind:mode,a:first,b:side});
            else first = side;
        } else if (mode === 'fix') {
            if (point) choose({kind:'fix',a:point,p:hit.p.slice()});
            else warning = 'Toque em um vértice.';
        } else if (!first && side && mode !== 'co') {
            choose({kind:mode,a:side,b:[hit.i,hit.end]});
        } else if (first && point) choose({kind:mode,a:first,b:point});
        else if (first && mode === 'co' && side) choose({kind:'on',a:first,b:side});
        else if (point) first = point;
        else warning = 'Escolha um vértice.';
    }
    function mark(scene,r,edge,color) {
        var a = P.screen(G.anchor(scene,r)), b;
        if (edge) {
            b = P.screen(G.anchor(scene,C.end(scene,r)));
            P.line(a,b,color,6);
        }
        [a,b].forEach(function(p) {
            if (p && P.inside(p[0],p[1])) {
                System.fillCircle(p[0],p[1],9,color);
                System.fillCircle(p[0],p[1],5,0xFFFF);
            }
        });
    }
    function identify(r) {
        var e = items[r[0]];
        return (e.name || ({room:'Cômodo',lot:'Terreno',line:'Linha'})[e.kind]+' '+(r[0]+1))+' ('+(r[1]+1)+')';
    }
    function catalog(full) {
        if (full) {
            label('Restrições geométricas',24,36,T.text,4,2);
            label(String(rules.length),P.right-25,36,aqua,6,2);
            label('Toque para conferir',x,115,T.text);
            label('ou remover uma regra.',x,140,T.text);
            if (!rules.length) label('Nenhuma restrição geométrica.',P.right/2,250,T.textDim,5,2);
        }
        for (var i = page; i < Math.min(page+6,rules.length); i++) {
            var s = rules[i], text = (i+1)+'. '+C.names[s.kind]+'    '+identify(s.a)+(s.b ? ' / '+identify(s.b) : '');
            if (pict(s.kind === 'on' ? 'co' : s.kind,text,20,80+(i-page)*68,P.right-40,56)) {
                clear(); rule = s; inspect = i; list = false; P.fit(items,[]); return;
            }
        }
        if (page && button('Anterior',20,520,168,56)) page -= 6;
        if (page+6 < rules.length && button('Próxima',202,520,168,56)) page += 6;
        if (button('Voltar',x,520,220,56)) { clear(); list = false; }
    }
    return function(full,t) {
        if (list) return catalog(full);
        if (!rule && t.released && P.inside(t.sx,t.sy) && P.inside(t.x,t.y)) {
            pick(t.x,t.y); UI.invalidate(); full = true;
        }
        var scene = plan && plan.items || items;
        if (full) {
            label('Restrições',20,32,T.text,4,2);
            label(rule ? C.names[rule.kind] : C.names[mode],P.right-24,32,aqua,6,2);
            P.render(scene,-1,[],step,auto,'preview',null);
            System.setClip(0,64,P.right,P.bottom-64);
            if (rule) {
                mark(scene,rule.a,rule.kind === 'equal',0x0252);
                if (rule.b) mark(scene,rule.b,rule.kind === 'equal' || rule.kind === 'on',0xD260);
            } else if (first) mark(items,first,mode === 'equal',0x0252);
            System.clearClip();
            var info = warning || (rule ? identify(rule.a)+(rule.b ? '  /  '+identify(rule.b) : '') :
                first ? mode === 'equal' ? 'Toque no segundo lado.' : mode === 'co' ? 'Escolha um ponto ou lado de destino.' : 'Toque no segundo ponto.' : hints[mode]);
            label(info,18,P.bottom+33,warning ? T.warn : T.text,4,System.textWidth(info,2)<P.right-35 ? 2 : 1);
            label(rule ? inspect >= 0 ? 'Remover libera a geometria sem mover os objetos.' :
                warning ? 'O desenho original foi mantido.' : 'Confira a prévia e toque em Aplicar.' :
                'Azul indica a primeira seleção. Laranja indica a segunda.',18,P.bottom+74,T.textDim);
        }
        if (rule) {
            if (full) {
                label(inspect >= 0 ? 'REGRA '+(inspect+1) : 'PRÉVIA',x,88,T.textDim);
                label(C.names[rule.kind],x,128,T.text,4,2);
                if (rule.kind === 'equal') {
                    label('COMPRIMENTO',x,190,T.textDim);
                    label(P.meters(G.distance.apply(null,C.edge(scene,rule.a))),x,225,aqua,4,2);
                }
            }
            if (button('Voltar',x,447,220,58)) { list = inspect >= 0; clear(); return; }
            if (inspect >= 0) {
                if (button('Remover',x,520,220,60)) {
                    var next = rules.slice(); next.splice(inspect,1);
                    close(items,next,rule.a[0]);
                }
            } else if (button('Aplicar',x,520,220,60,!warning,!!warning)) close(scene,rules.concat([rule]),rule.a[0]);
            return;
        }
        for (var j = 0; j < types.length; j++) {
            var k = types[j];
            if (pict(k,C.names[k],x,22+j*71,220,59,k === mode)) { clear(); mode = k; return; }
        }
        if (button('Lista ('+rules.length+')',x,395,220,55)) { clear(); list = true; page = 0; return; }
        if (button(first ? 'Limpar seleção' : 'Voltar',x,521,220,58)) {
            if (first) clear(); else close();
        }
    };
};
