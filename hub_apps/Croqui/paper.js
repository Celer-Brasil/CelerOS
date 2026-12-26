// Uma escala nos dois eixos. O canvas nativo evita distorcao no painel largo.
var G = require('geometry');
var paper = 0xF7BE, ink = 0x1948, blue = 0x0395, orange = 0xC260, green = 0x042C;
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
            var v = Math.round(origin + d * i), c = !i ? 0xA658 : i % 5 ? 0xE75D : 0xCEBA;
            if (vertical) System.drawFastVLine(v, top, bottom - top, c);
            else System.drawFastHLine(0, v, right, c);
        }
    }
    axis(ox, 0, right, true); axis(oy, top, bottom, false);
}
function caption(s, x, y, c) {
    var w = System.textWidth(s, 1) + 12;
    if (x < w / 2 || y < top + 12 || x > right - w / 2 || y > bottom - 12) return;
    System.fillRoundRect(Math.round(x - w / 2), Math.round(y - 11), w, 22, 4, paper);
    label(s, x, y, c, 5);
}
function dimension(a, b, off, c, auto) {
    var len = G.distance(a, b);
    if (!len || (auto && len * scale < 64)) return;
    var ends = G.offset(a, b, off), u = screen(ends[0]), v = screen(ends[1]);
    function mark(p, q) {
        line(screen(p), q, c);
        line([q[0] - 4, q[1] + 5], [q[0] + 4, q[1] - 5], c, 2);
    }
    line(u, v, c);
    mark(a, u); mark(b, v);
    caption(meters(len), (u[0] + v[0]) / 2, (u[1] + v[1]) / 2, c);
}
function render(items, selected, draft, step, automatic) {
    System.setClip(left, top, right, bottom - top);
    System.fillRect(left, top, right, bottom - top, paper);
    grid(step);
    items.forEach(function(e, i) {
        var lot = e.kind === 'lot', room = e.kind === 'room', a = e.p[0], b = e.p[1];
        var c = lot ? blue : room ? green : ink;
        if (e.kind === 'dim') dimension(a, b, e.off, orange, false);
        else {
            var m = G.stats(e);
            G.edges(e, function(p, q) {
                line(screen(p), screen(q), c, lot ? 3 : 5);
                if (automatic && lot) dimension(p, q, (m.area > 0 ? -36 : 36) / scale, c, true);
            });
            if (room && Math.abs(a[0] - b[0]) * scale > 100 && Math.abs(a[1] - b[1]) * scale > 40) {
                var mid = screen([(a[0] + b[0]) / 2, (a[1] + b[1]) / 2]);
                caption(area(m.area), mid[0], mid[1], green);
            }
        }
        if (i === selected || lot) G.points(e).forEach(function(p) {
            dot(p, i === selected ? orange : c, i === selected ? 6 : 4);
        });
    });
    draft.forEach(function(p, i) {
        if (i) {
            var a = draft[i - 1];
            line(screen(a), screen(p), orange, 3);
            dimension(a, p, 30 / scale, orange, true);
        }
        dot(p, orange, i ? 5 : 8);
    });
    // Norte e escala grafica continuam legiveis ao deslocar a folha.
    var x = right - 34, y = top + 33, unit = 1;
    label('N', x, y - 14, ink, 5);
    System.fillTriangle(x, y - 2, x - 9, y + 26, x, y + 20, ink);
    System.drawTriangle(x, y - 2, x + 9, y + 26, x, y + 20, ink);
    while (unit * scale < 54) unit *= 10;
    if (unit * scale >= 270) unit /= 5;
    else if (unit * scale >= 108) unit /= 2;
    var w = Math.round(unit * scale);
    System.fillRect(16, bottom - 20, w, 3, ink);
    System.fillRect(16, bottom - 26, 2, 9, ink);
    System.fillRect(14 + w, bottom - 26, 2, 9, ink);
    label(unit / 100 + ' m', 24 + w, bottom - 20, ink);
    System.clearClip();
}
module.exports = {
    inside: inside, screen: screen, world: world, pan: pan, zoom: zoom, fit: fit,
    render: render, meters: meters, area: area, label: label, right: right, bottom: bottom
};
