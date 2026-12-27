// Uma escala nos dois eixos. O canvas nativo evita distorcao no painel largo.
var G = require('geometry');
var paper = 0xFFFF, ink = 0x1188, blue = 0x0252, orange = 0xD260, green = 0x03AE;
var left = 0, top = 64, right = System.screenWidth() - 252, bottom = System.screenHeight() - 108;
var cx = right / 2, cy = (top + bottom) / 2, scale, ox, oy;
function inside(x, y) { return x >= left && x < right && y >= top && y < bottom; }
function screen(p) { return [Math.round(ox + p[0] * scale), Math.round(oy - p[1] * scale)]; }
function world(x, y) { return [(x - ox) / scale, (oy - y) / scale]; }
function pan(dx, dy) { ox += dx; oy += dy; }
function zoom(factor) {
    var z = Math.max(0.0001, Math.min(8, scale * factor));
    ox = cx + (ox - cx) * z / scale;
    oy = cy + (oy - cy) * z / scale;
    scale = z;
}
function fit(items, draft) {
    var x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    function add(p) {
        x0 = Math.min(x0, p[0]); x1 = Math.max(x1, p[0]);
        y0 = Math.min(y0, p[1]); y1 = Math.max(y1, p[1]);
    }
    items.forEach(function(e) {
        e.p.forEach(add);
        if (e.kind === 'dim') G.offset(e.p[0], e.p[1], e.off).forEach(add);
    });
    draft.forEach(add);
    if (x0 === Infinity) { scale = 0.2; ox = 86; oy = bottom - 54; return; }
    scale = Math.min(4, (right - 180) / Math.max(1, x1 - x0), (bottom - top - 130) / Math.max(1, y1 - y0));
    ox = cx - (x0 + x1) * scale / 2;
    oy = cy + (y0 + y1) * scale / 2;
}
function meters(n) { return (n / 100).toFixed(2).replace('.', ',') + ' m'; }
function area(n) { return (Math.abs(n) / 10000).toFixed(2).replace('.', ',') + ' m²'; }
function label(s, x, y, color, datum, font) {
    System.setTextDatum(datum || 4);
    System.setTextColor(color);
    System.drawString(s, Math.round(x), Math.round(y), font || 1);
    System.setTextDatum(0);
}
// Recorta antes de passar uma reta ao driver, mesmo com zoom alto.
function line(a, b, color, w) {
    var dx = b[0] - a[0], dy = b[1] - a[1], lo = 0, hi = 1;
    function clip(d, v, min, max) {
        if (!d) return v >= min && v <= max;
        var t = (min - v) / d, u = (max - v) / d;
        lo = Math.max(lo, Math.min(t, u)); hi = Math.min(hi, Math.max(t, u));
        return lo <= hi;
    }
    if (!clip(dx, a[0], 0, right) || !clip(dy, a[1], top, bottom)) return;
    var x = Math.round(a[0] + lo * dx), y = Math.round(a[1] + lo * dy);
    var u = Math.round(a[0] + hi * dx), v = Math.round(a[1] + hi * dy);
    if (w) System.drawWideLine(x, y, u, v, w, color);
    else System.drawLine(x, y, u, v, color);
}
function dot(p, c, r) {
    var q = screen(p);
    if (!inside(q[0], q[1])) return;
    System.fillCircle(q[0], q[1], r, c);
    System.fillCircle(q[0], q[1], r - 2, paper);
}
function grid(step) {
    var pitch = step;
    while (pitch * scale < 12) pitch *= 2;
    function axis(origin, min, max, vertical) {
        var d = pitch * scale;
        for (var i = Math.ceil((min - origin) / d); i < (max - origin) / d; i++) {
            var v = Math.round(origin + d * i), c = !i ? 0xB659 : i % 5 ? 0xEF7E : 0xDEFC;
            if (vertical) System.drawFastVLine(v, top, bottom - top, c);
            else System.drawFastHLine(0, v, right, c);
        }
    }
    axis(ox, 0, right, true); axis(oy, top, bottom, false);
}
// Guardar somente os textos realmente visiveis na ultima pintura.
var captions = [];
function dimensionAt(x,y) {
    for (var i = captions.length-1; i >= 0; i--) {
        var h = captions[i];
        if (Math.abs(x-h.x) <= h.w/2+4 && Math.abs(y-h.y) <= 19) return h;
    }
    return null;
}
function caption(s, x, y, c, large, index, side, locked, off) {
    var compact = !large && index !== undefined && side === undefined;
    if (compact) s = s.slice(0,-2);
    var icon = locked && !compact, f = large ? 2 : 1, w = System.textWidth(s, f) + (icon ? 36 : 10), h = large || locked ? 30 : 20;
    if (locked && x >= 0 && x <= right) x = Math.max(w/2,Math.min(right-w/2,x));
    if (x < w / 2 || y < top + h / 2 || x > right - w / 2 || y > bottom - h / 2) return;
    if (index !== undefined && side === undefined) {
        var origin = y;
        for (var n = 0; n < 7; n++) {
            var candidate = origin + (n%2 ? 1 : -1)*Math.ceil(n/2)*38;
            if (candidate < top+h/2 || candidate > bottom-h/2) continue;
            if (!captions.some(function(q) {
                return Math.abs(q.x-x) < (q.w+w)/2+3 && Math.abs(q.y-candidate) < 32;
            })) { y = candidate; break; }
        }
        if (origin !== y) line([x,origin],[x,y],c);
    }
    System.fillRoundRect(Math.round(x - w / 2), Math.round(y - h / 2), w, h, 5, locked ? c : paper);
    if (icon) require('icons')('lock',x-w/2+15,y,paper);
    label(s, x + (icon ? 13 : 0), y, locked ? paper : c, 5, f);
    if (index !== undefined) captions.push({x:x,y:y,w:w,index:index,side:side,off:Math.round(off)});
}
function dimension(a, b, off, c, auto, index, side, locked) {
    var len = G.distance(a, b);
    if (!len || (auto && len * scale < 50)) return;
    var ends = G.offset(a, b, off), u = screen(ends[0]), v = screen(ends[1]);
    function mark(p, q) {
        line(screen(p), q, c);
        line([q[0] - 5, q[1] + 5], [q[0] + 5, q[1] - 5], c, 2);
    }
    line(u, v, c);
    mark(a, u); mark(b, v);
    var text = meters(len), wide = len * scale > System.textWidth(text, 2) + 16;
    caption(text, (u[0] + v[0]) / 2, (u[1] + v[1]) / 2, c, wide, index, side, locked, off);
}
var fills = [0xC75A, 0xD6FF, 0xFF12, 0xE67E];
function roomFill(e, i) {
    var a = screen(e.p[0]), b = screen(e.p[1]);
    var x = Math.max(0, Math.min(a[0], b[0])), y = Math.max(top, Math.min(a[1], b[1]));
    var w = Math.min(right, Math.max(a[0], b[0])) - x, h = Math.min(bottom, Math.max(a[1], b[1])) - y;
    if (w <= 0 || h <= 0) return;
    System.fillRect(x, y, w, h, fills[i % fills.length]);
    var mid = screen([(e.p[0][0] + e.p[1][0]) / 2, (e.p[0][1] + e.p[1][1]) / 2]);
    if (!inside(mid[0], mid[1])) return;
    var text = area(G.stats(e).area), title = e.name || '';
    var font = System.textWidth(title, 2) + 12 <= w && h >= 65 ? 2 : 1;
    var named = title && System.textWidth(title, font) + 12 <= w && h >= 48;
    if (named) label(title, mid[0], mid[1] - 10, ink, 5, font);
    if (w >= System.textWidth(text, 1) + 12 && h >= 34)
        label(text, mid[0], mid[1] + (named ? 13 : 0), ink, 5);
}
function outline(e, selected, automatic, marked, index) {
    var lot = e.kind === 'lot', c = lot ? blue : ink;
    if (e.kind === 'dim') {
        dimension(e.p[0], e.p[1], e.off, e.lock ? 0x5A58 : orange, false, index, undefined, e.lock);
        return;
    }
    var off = lot && automatic ? (G.stats(e).area > 0 ? -1 : 1) : 0;
    G.edges(e, function(a, b, j) {
        line(screen(a), screen(b), selected && !lot ? green : c, lot ? 3 : 5);
        if (off && !(marked && marked[j])) {
            var side = Math.abs(a[1] - b[1]) > Math.abs(a[0] - b[0]);
            dimension(a, b, off * (side ? 58 : 36) / scale, c, true, index, j);
        }
    });
}
function cursor(p, lock) {
    var q = screen(p), x = q[0], y = q[1], c = lock ? green : orange;
    if (!inside(x, y)) return;
    System.drawFastHLine(x - 26, y, 53, c);
    System.drawFastVLine(x, y - 26, 53, c);
    System.drawCircle(x, y, 16, c);
    dot(p, c, 6);
    if (lock) {
        var w = System.textWidth(lock, 1) + 22;
        var cx = Math.max(w/2 + 4, Math.min(right - w/2 - 4, x));
        var cy = y > top + 80 ? y - 58 : y + 58;
        System.fillRoundRect(cx - w/2, cy - 14, w, 28, 7, ink);
        label(lock, cx, cy, paper, 5);
    }
}
function sketch(mode, draft, drag, pending) {
    var path = draft.slice(), point = drag && drag.point;
    var cut = drag && drag.cut;
    if (cut && !cut.error) {
        if (mode === 'trim') {
            line(screen(cut.from),screen(cut.to),0xE165,7);
            dot(cut.from,0xE165,8); dot(cut.to,0xE165,8);
        } else {
            line(screen(cut.a),screen(cut.b),green,4);
            cursor(cut.from,'Dividir');
        }
        return;
    }
    if (mode === 'dim') {
        if (pending) {
            line(screen(pending.p[0]),screen(pending.p[1]),green,3);
            dimension(pending.p[0],pending.p[1],pending.off,orange);
            dot(pending.p[0],green,8); dot(pending.p[1],green,8);
        } else if (path.length) dot(path[0],green,9);
        if (point) cursor(point,drag.lock);
        return;
    }
    if (point && mode !== 'edit') {
        if (!path.length && drag.active) path.push(drag.start);
        path.push(point);
    }
    if (mode === 'room' && path.length === 2) {
        var a = path[0], b = path[1], corner = [b[0], a[1]];
        G.edges({kind: 'room', p: path}, function(u, v) { line(screen(u), screen(v), orange, 3); });
        dimension(a, corner, (a[1] > b[1] ? 1 : -1) * (a[0] > b[0] ? -32 : 32) / scale, orange);
        dimension(corner, b, (a[0] > b[0] ? 1 : -1) * (a[1] > b[1] ? -55 : 55) / scale, orange);
    } else {
        path.forEach(function(p, i) {
            if (i) {
                var a = path[i - 1];
                line(screen(a), screen(p), orange, 3);
                dimension(a, p, 32 / scale, orange, true);
            }
            dot(p, orange, i ? 5 : 8);
        });
        if (mode === 'lot' && draft.length >= 3) dot(draft[0], green, 12);
    }
    if (point) cursor(point, drag.lock);
}
function render(items, selected, draft, step, automatic, mode, drag, pending) {
    captions = [];
    System.setClip(left, top, right, bottom - top);
    System.fillRect(left, top, right, bottom - top, paper);
    grid(step);
    var color = 0, marked = automatic ? G.dimensioned(items,pending) : [];
    items.forEach(function(e) { if (e.kind === 'room') roomFill(e, color++); });
    items.forEach(function(e, i) {
        if (i !== selected) outline(e, false, automatic, marked[i], i);
    });
    var active = items[selected];
    if (active) {
        outline(active, true, automatic, marked[selected], selected);
        G.points(active).forEach(function(p) {
            dot(p, active.kind === 'dim' ? orange : blue, 8);
        });
    }
    sketch(mode, draft, drag, pending);
    var x = right - 34, y = top + 33, unit = 1;
    label('N', x, y - 14, ink, 5);
    System.fillTriangle(x, y - 2, x - 9, y + 26, x, y + 20, ink);
    System.drawTriangle(x, y - 2, x + 9, y + 26, x, y + 20, ink);
    while (unit * scale < 50) unit *= 10;
    if (unit * scale >= 250) unit /= 5;
    else if (unit * scale >= 100) unit /= 2;
    var w = Math.round(unit * scale);
    System.fillRect(16, bottom - 20, w, 3, ink);
    System.fillRect(16, bottom - 26, 2, 9, ink);
    System.fillRect(14 + w, bottom - 26, 2, 9, ink);
    label(String(unit / 100).replace('.', ',') + ' m', 16, bottom - 37, ink);
    System.clearClip();
}
function framed(items,draw) {
    var x = ox, y = oy, z = scale;
    fit(items,[]);
    draw();
    ox = x; oy = y; scale = z;
}
function preview(list, index, draft, step, automatic, dim, fixed, compare) {
    var x = ox, y = oy, z = scale;
    if (index >= 0) fit(compare ? list.concat(compare) : list, draft);
    render(list, index, draft, step, automatic, 'preview', null);
    if (dim) {
        var a = screen(dim.p[0]), b = screen(dim.p[1]);
        // Separar as letras em cotas curtas sem cobrir a medida.
        if (G.distance(a,b) < 40) {
            a[1] -= 25; b[1] += 25;
        }
        [a,b].forEach(function(q,i) {
            var color = i === fixed ? blue : green;
            System.fillCircle(q[0],q[1],15,color);
            label(i ? 'B' : 'A',q[0],q[1],paper,5,2);
        });
    }
    ox = x; oy = y; scale = z;
}
module.exports = {
    framed: framed, preview: preview, dimensionAt:dimensionAt, line:line,
    inside: inside, screen: screen, world: world, pan: pan, zoom: zoom, fit: fit,
    render: render, meters: meters, area: area, label: label, right: right, bottom: bottom
};
