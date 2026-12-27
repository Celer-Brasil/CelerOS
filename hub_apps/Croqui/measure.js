// Entrada numerica acoplada. O CelerOS cuida do teclado fisico e das
// duas metades na tela. Os controles ficam acima de keypadRect().
module.exports = function(kind, original, start, G, P, button, close, drive) {
    var T = System.theme(), aqua = 0x2EB9, label = P.label;
    var box = kind === 'room' || kind === 'lot', dim = kind === 'dim';
    var offset = kind === 'offset';
    var fields = dim || offset ? ['Afastamento'] : box ? ['Largura', 'Profundidade'] : ['Comprimento', 'Ângulo'];
    var title = {lot:'Terreno retangular', room:'Cômodo', line:'Linha', dim:'Cota', offset:'Offset'}[kind];
    var v = dim || offset ? [format(original.off / 100)] : ['', box ? '' : '0'];
    var active = -1, opened = false, fresh, feedback = '', top, prior;
    function format(n) { return n.toFixed(2).replace('.', ','); }
    var fixed = 0, join = true, plan, current;
    var canLock, locked, before = false, blocked = '';
    if (drive) {
        current = G.distance(original.p[0],original.p[1]);
        title = original.refs ? 'Redimensionar pela cota' : 'Cota livre';
        fields = ['Comprimento'];
        v = [format(current/100)];
        // No recuo, manter a linha de referencia e deslocar o canto.
        var refs = original.refs || [];
        canLock = !!(refs[0] && refs[1]);
        locked = !!original.lock;
        if (refs[0] && (!refs[1] || refs[1][2] === 'perp')) fixed = 1;
    } else if (original && !dim && !offset) {
        var a = original.p[0], b = original.p[kind === 'lot' ? 2 : 1];
        if (box) {
            start = [Math.min(a[0], b[0]), Math.min(a[1], b[1])];
            v = [format(Math.abs(a[0]-b[0])/100), format(Math.abs(a[1]-b[1])/100)];
        } else {
            start = a;
            v = [format(G.distance(a, b)/100), format(Math.atan2(b[1]-a[1], b[0]-a[0])*180/Math.PI)];
        }
    }
    function angle(i) { return kind === 'line' && i === 1; }
    function valid(i) {
        var n = Number(v[i].replace(',', '.'));
        return !!v[i] && isFinite(n) && (angle(i) ? Math.abs(n) <= 360 :
            Math.abs(n) <= 10000 && (dim || n >= 0.01));
    }
    function candidate() {
        if (!valid(0) || (!dim && !valid(1))) return null;
        var w = Math.round(Number(v[0].replace(',', '.')) * 100);
        if (dim) return {kind:'dim', p:original.p, off:w};
        var h = Number(v[1].replace(',', '.'));
        if (!box) return {kind:'line', p:[start, G.polar(start, w, h)]};
        var end = [start[0] + w, start[1] + Math.round(h * 100)];
        // Manter a ordem dos cantos para as cotas que seguem o objeto.
        if (original) {
            var resized = G.translate(original, 0, 0);
            resized.p = original.p.map(function(p) {
                return [p[0] === start[0] ? start[0] : end[0], p[1] === start[1] ? start[1] : end[1]];
            });
            return resized;
        }
        if (kind === 'lot') return {kind:kind, p:[start, [end[0], start[1]], end, [start[0], end[1]]]};
        return {kind:kind, p:[start, end]};
    }
    function stop() {
        if (opened) System.keypadClose();
        opened = false;
        UI.invalidate();
    }
    function focus(i, initial) {
        stop();
        if (active !== i) prior = v[i];
        active = i;
        fresh = initial === undefined;
        feedback = '';
        opened = System.keypadOpen({hint:'num', field:false, maxLen:10, initial:initial || ''});
        if (!opened) { close(null, 'Teclado indisponível. Tente novamente.'); return; }
        top = Math.floor(System.keypadRect().y * System.screenHeight() / 320);
    }
    function preview() {
        stop();
        if (drive) v[0] = format(Number(v[0].replace(',','.')));
        active = -1;
        feedback = '';
    }
    function next() {
        if (!valid(active)) {
            focus(active, v[active]);
            feedback = angle(active) ? 'Use de -360 a 360°' : dim ? 'Use de -10000 a 10000 m' : 'De 0,01 a 10000 m';
        } else if (offset) {
            stop();
            close(Math.round(Number(v[0].replace(',', '.')) * 100));
        } else if (active === 0 && fields.length > 1) focus(1);
        else preview();
    }
    function update(raw) {
        var value = raw.replace('.', ',').replace(/^(-?),/, function(m, sign) { return sign + '0,'; });
        if (!/^-?\d{0,5}(,\d{0,2})?$/.test(value) || (value.charAt(0) === '-' && !dim && !angle(active))) {
            focus(active, v[active]);
            feedback = 'Use números com até duas casas decimais.';
            return false;
        }
        feedback = '';
        fresh = false;
        if (canLock) locked = true;
        v[active] = value;
        UI.invalidate();
        return true;
    }
    function field(i) {
        return fields[i] + '   ' + (v[i] || '...') + (angle(i) ? '°' : ' m');
    }
    function summary(obj) {
        if (feedback) return feedback;
        if (offset) return 'Escolha o lado na prévia';
        if (drive) return 'Atual   ' + P.meters(current);
        if (!obj) return angle(active) ? 'Ângulo de -360 a 360°' : dim ? 'Use +/- para trocar o lado' : 'De 0,01 a 10000 m';
        if (box) return 'Área  ' + P.area(G.stats(obj).area);
        return 'Comprimento  ' + P.meters(G.stats(obj).length);
    }
    // No S31 o teclado deixa o quarto central livre. Desenhar antes
    // das teclas preserva o layout continuo dos firmwares anteriores.
    function diagram() {
        if (top < 226 || top > 340) return;
        var x = Math.round(System.screenWidth()/2), y = Math.round((top + System.screenHeight())/2);
        var w = valid(0) ? Number(v[0].replace(',', '.')) : 0;
        var h = fields.length > 1 && valid(1) ? Number(v[1].replace(',', '.')) : 0;
        var c = T.textDim;
        function dot(u, t) { System.fillCircle(u, t, 5, aqua); }
        function edge(x0, y0, x1, y1, color) {
            System.drawWideLine(x0, y0, x1, y1, 3, color);
        }
        label(fields[active].toUpperCase(), x, y - 112, c, 5);
        var value = (v[active] || '...') + (angle(active) ? '°' : ' m');
        label(value, x, y + 108, aqua, 5, 2);
        if (drive) {
            var size = Math.max(current,w*100), old = Math.round(156*current/size);
            var length = Math.round(156*w*100/size);
            edge(x-78,y-14,x-78+old,y-14,c);
            edge(x-78,y+14,x-78+length,y+14,aqua);
            dot(x-78,y+14); dot(x-78+length,y+14);
            label('Atual',x,y-40,c,5);
            label('Nova',x,y+40,aqua,5);
        } else if (box) {
            var k = w && h ? 146 / Math.max(w, h) : 0;
            var dx = k ? Math.max(2, Math.round(w*k/2)) : 70;
            var dy = k ? Math.max(2, Math.round(h*k/2)) : 51;
            System.fillRect(x-dx, y-dy, 2*dx, 2*dy, T.raised);
            for (var i = -1; i <= 1; i += 2) {
                edge(x-dx, y+i*dy, x+dx, y+i*dy, active ? c : aqua);
                edge(x+i*dx, y-dy, x+i*dx, y+dy, active ? aqua : c);
            }
            dot(x-dx, y+dy);
        } else if (dim || offset) {
            var delta = w > 0 ? -45 : w < 0 ? 45 : 0;
            edge(x-74, y+delta, x+74, y+delta, aqua);
            edge(x-74, y-delta, x+74, y-delta, c);
            for (var side = -74; side < 75; side += 148) {
                System.drawLine(x+side, y-45, x+side, y+45, c);
                dot(x+side, y-delta);
            }
        } else {
            var end = G.polar([0,0], 76, h);
            System.drawFastHLine(x-86, y, 172, T.stroke);
            System.drawFastVLine(x, y-86, 172, T.stroke);
            edge(x-end[0], y+end[1], x+end[0], y-end[1], aqua);
            dot(x-end[0], y+end[1]);
            System.drawCircle(x+end[0], y-end[1], 8, aqua);
        }
    }
    function input(full) {
        // O begin limpa o quadro inteiro. Repor o teclado antes do present do poll.
        if (full) { diagram(); System.keypadDraw(); }
        var i = active, s = v[i], y = top >= 184 ? 64 : 4;
        var h = Math.max(38, Math.min(68, Math.floor((top - y - 16) / 2)));
        var signed = dim || angle(i);
        if (full && y > 4) {
            label(title, 20, 30, T.text, 4, 2);
            label(summary(drive || offset ? null : candidate()), 1004, 30, feedback ? T.warn : aqua, 6, 2);
        }
        if (button(field(0), 16, y, fields.length === 1 ? 640 : 316, h, i === 0)) return focus(0);
        if (fields.length > 1 && button(field(1), 340, y, 316, h, i === 1)) return focus(1);
        if (button('Cancelar', 668, y, 155, h)) { stop(); return close(null); }
        if (button(fields.length > 1 && !i ? 'Próximo' : 'Prévia', 833, y, 175, h, true)) return next();
        y += h + 8;
        if (button('Vírgula  ,', 16, y, 186, h, false, !fresh && s.indexOf(',') >= 0)) {
            s = fresh ? '' : s;
            v[i] = (s === '-' ? '-0' : s || '0') + ',';
            return focus(i, v[i]);
        }
        if (button('Limpar', 212, y, 150, h)) { v[i] = ''; return focus(i, ''); }
        if (canLock && button(locked ? 'Só referência' : 'Travar medida',372,y,284,h,locked,false)) {
            if (valid(0)) locked = !locked;
            return next();
        }
        if (signed && button('+/-', 372, y, 106, h)) {
            if (fresh && !Number(s.replace(',', '.'))) s = '';
            v[i] = s.charAt(0) === '-' ? s.slice(1) : '-' + s;
            return focus(i, v[i]);
        }
        if (box && button('Igual à largura', 372, y, 284, h, false, !valid(0))) {
            v[1] = v[0]; return preview();
        }
        if (angle(i)) {
            for (var j = 0; j < 4; j++) {
                if (button(j * 90 + '°', 488 + 131 * j, y, 124, h, Number(s) === j * 90)) {
                    v[1] = String(j * 90); return preview();
                }
            }
        } else if (full) {
            var help = top < 184 && feedback ? feedback : fresh && s ? 'Digite para substituir' :
                dim ? 'Use +/- para trocar o lado' : 'Confirme para avançar';
            label(help, 1004, y + h / 2, T.textDim, 6);
        }
        // O poll apresenta o frame. Entregar os campos e o teclado juntos.
        var ev = System.keypadPoll();
        if (ev && ev.type === 'cancel') {
            opened = false;
            if (drive || offset) return close(null);
            v[active] = prior;
            return preview();
        }
        if (ev && ev.type === 'enter') {
            if ((fresh && !ev.text) || update(ev.text)) next();
            return;
        }
        if (ev && ev.type === 'change') update(System.keypadText());
    }
    function reviewLength(full) {
        var x = P.right+16;
        if (full || !plan) {
            var cm = Math.round(Number(v[0].replace(',','.'))*100);
            plan = drive.plan(cm,fixed,join,locked);
            drive.draw(plan,fixed,before);
            label(before ? 'Planta original' : title,22,32,T.text,4,2);
            label('Comprimento',x,32,T.text,4,2);
            label('ATUAL   ' + P.meters(current),x,86,T.textDim);
            label('PONTA FIXA',x,200,T.textDim);
            var diff = cm-Math.round(current);
            var status = plan.error || (before ? 'Original    '+P.meters(current) :
                plan.count ? (diff > 0 ? '+' : '')+P.meters(diff)+'    '+plan.count+
                (plan.count === 1 ? ' objeto ajustado' : ' objetos ajustados') :
                locked ? 'Medida travada' : original.lock ? 'Medida destravada' : diff ? 'Apenas a cota' : 'Medida atual');
            label(status,22,P.bottom+34,plan.error ? T.warn : aqua,4,System.textWidth(status,2) < P.right-40 ? 2 : 1);
            label(plan.error ? 'A planta original foi mantida.' :
                before ? 'Volte à prévia para aplicar.' : locked ? 'A trava protege este comprimento nas próximas edições.' :
                !join ? 'As paredes vizinhas podem ficar separadas ou sobrepostas.' :
                'A ponta azul fica fixa. A verde acompanha a nova medida.',22,P.bottom+75,T.textDim);
        }
        if (button(before ? 'Ver prévia' : 'Ver original',P.right-222,7,206,50,before,!!plan.error)) {
            before = !before; UI.invalidate(); return;
        }
        if (button(v[0]+' m',x,106,220,57)) { before = false; return focus(0); }
        if (button('A',x,220,104,56,fixed === 0)) { before = false; fixed = 0; UI.invalidate(); }
        if (button('B',x+112,220,108,56,fixed === 1)) { before = false; fixed = 1; UI.invalidate(); }
        if (original.refs && button('Manter uniões',x,300,220,56,join)) { before = false; join = !join; UI.invalidate(); }
        if (canLock && button(locked ? 'Restrição' : 'Referência',x,368,220,56,locked)) {
            before = false; locked = !locked; UI.invalidate();
        }
        if (button('Cancelar',x,454,220,56)) return close(null);
        if (button('Aplicar',x,522,220,62,!plan.error && !before,!!plan.error || before)) close(plan);
    }
    function review(full, draw) {
        var x = P.right + 16, obj = candidate(), issue = obj && G.error(obj);
        if (full) {
            blocked = draw(issue ? null : obj);
            issue = issue || blocked;
            label(title, 22, 32, T.text, 4, 2);
            label('Prévia', P.right - 22, 32, aqua, 6, 2);
            label('Medidas', x, 32, T.text, 4, 2);
            label(issue || summary(obj), 22, P.bottom + 34, issue || !obj ? T.warn : aqua, 4, blocked ? 1 : 2);
            label(dim ? 'As pontas da cota ficam fixas.' : box ? 'O canto inferior esquerdo fica fixo.' :
                '0° para a direita, 90° para cima.', 22, P.bottom + 75, T.textDim);
            for (var i = 0; i < fields.length; i++)
                label(fields[i].toUpperCase(), x, 90 + i * 94, T.textDim);
            if (box && obj) {
                label('PERÍMETRO', x, 284, T.textDim);
                label(P.meters(G.stats(obj).length), x, 314, aqua, 4, 2);
            }
        }
        for (var j = 0; j < fields.length; j++) {
            if (button((v[j] || 'Digitar') + (v[j] ? angle(j) ? '°' : ' m' : ''), x, 106 + j * 94, 220, 57)) return focus(j);
        }
        if (box && button('Trocar lados', x, 380, 220, 54)) v.reverse();
        if (dim && button('Inverter lado', x, 184, 220, 54, false, !obj)) v[0] = format(-obj.off/100);
        if (button('Cancelar', x, 454, 220, 56)) return close(null);
        if (button('Aplicar', x, 522, 220, 62, !!obj && !issue && !blocked, !obj || !!issue || !!blocked)) close(obj);
    }
    var first = true;
    return function(full, draw) {
        if (first) {
            first = false;
            if (!drive || !drive.review) { focus(0); if (!opened) return; }
        }
        if (opened) input(full);
        else if (drive) reviewLength(full);
        else review(full, draw);
    };
};
