// Tabuleiro em unidades logicas quadradas. Somente o campo e transformado.
// O HUD e os botoes usam as coordenadas normais do CelerKit.
var A = require('celeros.app');
require('celeros.app.layout');
require('celeros.app.style');
var S = System, L = A.layout;

function fit(src, buttons) {
    var a = L.bounds(), c = A.caps.probe();
    var ratio = c.h * S.screenWidth() / (c.w * S.screenHeight());
    var side = L.columns(a, 280, 6) > 1 && ratio < 0.8;
    var top = side ? 0 : Math.max(42, UI.lineHeight('body') + UI.lineHeight('caption') + 10);
    var foot = buttons ? 38 : 0;
    var roomW = side ? a.w - 92 : a.w;
    var roomH = side ? a.h : a.h - top - foot;
    var ky = Math.min(roomH / src.h, roomW / (src.w * ratio)), kx = ky * ratio;
    var unit = Math.max(kx, ky);
    var w = Math.round(src.w * kx), h = Math.round(src.h * ky);
    var x = a.x + (side ? 0 : Math.floor((a.w - w) / 2));
    var y = a.y + top + Math.floor((roomH - h) / 2);
    var rail = side ? x + w + 6 : a.x, rw = a.x + a.w - rail;
    var end = a.y + a.h, gap = 6;
    var bw = side ? rw : Math.floor((rw - gap) / 2);
    function X(v) { return x + Math.round((v - src.x) * kx); }
    function Y(v) { return y + Math.round((v - src.y) * ky); }
    function R(v) { return Math.max(1, Math.round(v * unit)); }

    // As duas bordas de retangulos vizinhos compartilham o arredondamento.
    // Nao altera System, nem aloca arrays de argumentos por primitiva.
    var g = { mixColor: S.mixColor, setTextColor: S.setTextColor, setTextDatum: S.setTextDatum };
    function rect(key) {
        g[key] = function (u, v, b, d, p, q, r) {
            var left = X(u), up = Y(v);
            var dx = Math.max(1, X(u + b) - left), dy = Math.max(1, Y(v + d) - up);
            if (q === undefined) S[key](left, up, dx, dy, p);
            else if (r === undefined) S[key](left, up, dx, dy, R(p), q);
            else S[key](left, up, dx, dy, p, q, R(r));
        };
    }
    rect('fillRect'); rect('drawRect'); rect('fillRoundRect'); rect('drawRoundRect');
    rect('fillSmoothRoundRect'); rect('fillGradient');
    g.fillSmoothCircle = function (u, v, r, col) { S.fillSmoothCircle(X(u), Y(v), R(r), col); };
    g.drawCircle = function (u, v, r, col) { S.drawCircle(X(u), Y(v), R(r), col); };
    g.drawWideLine = function (u, v, b, d, r, col) { S.drawWideLine(X(u), Y(v), X(b), Y(d), R(r), col); };
    g.fillTriangle = function (u, v, b, d, e, f, col) { S.fillTriangle(X(u), Y(v), X(b), Y(d), X(e), Y(f), col); };
    g.drawString = function (s, u, v, font, max) {
        var width = (max || src.w - 10) * kx;
        if (font > 2 && S.textWidth(s, font) > width) font = 2;
        if (font > 1 && S.textWidth(s, font) > width) font = 1;
        S.drawString(s, X(u), Y(v), font);
    };
    return {
        side: side, gfx: g, area: a,
        field: { x: x, y: y, w: w, h: h },
        hud: { x: rail, y: a.y, w: rw, h: side ? a.h - (buttons ? 96 : 0) : top - 4 },
        first: { x: rail, y: end - (side ? 90 : 34), w: bw, h: side ? 42 : 34 },
        second: { x: rail + rw - bw, y: end - (side ? 42 : 34), w: bw, h: side ? 42 : 34 },
        localX: function (u) { return (u - x) / kx + src.x; },
        localY: function (v) { return (v - y) / ky + src.y; },
        contains: function (u, v) { return u >= x && u < x + w && v >= y && v < y + h; },
        paint: function (sig, draw) {
            return A.custom('field', x, y, w, h, sig, draw, { bg: A.style.T.bg });
        }
    };
}

// Cartao inicial e coluna de opcoes. Em telas compactas reserve a altura
// solicitada para os botoes antes de dimensionar o titulo.
function cover(v, full, name, hint, stats, height, art) {
    var area = v.area, T = A.style.T;
    var a = v.side ? L.cell(area, 2, 1, 0, 8) :
        { x: area.x, y: area.y, w: area.w, h: area.h - height - 8 };
    var b = v.side ? L.cell(area, 2, 1, 1, 8) :
        { x: area.x, y: area.y + a.h + 8, w: area.w, h: height };
    A.style.card(a.x, a.y, a.w, a.h, { full: full, pad: 6, draw: function (r) {
        var mid = r.x + (r.w >> 1), role = v.side ? 'display' : 'title';
        if (UI.measure(name, role) > r.w) role = 'title';
        if (UI.measure(name, role) > r.w) role = 'body';
        var y = r.y + 4;
        UI.text(name, mid, y, { role: role, color: T.accent, bg: r.bg, w: r.w, align: 'center', lines: 1 });
        y += UI.lineHeight(role) + 6;
        if (hint && r.h > 106) y += UI.text(hint, mid, y, {
            role: 'caption', color: T.textDim, bg: r.bg, w: r.w, align: 'center', lines: 2 }) + 6;
        var bottom = r.y + r.h - UI.lineHeight('body') - 4;
        if (full && art && bottom - y > 30) art(mid, (y + bottom) >> 1, Math.min(86, bottom - y - 6));
        UI.text(stats, mid, bottom, { role: 'body', bg: r.bg, color: T.text,
            w: r.w, align: 'center', lines: 1 });
    }});
    b.y += (b.h - height) >> 1;
    b.h = height;
    return b;
}

function hud(v, full, title, detail, value, color) {
    var h = v.hud, T = A.style.T;
    A.style.card(h.x, h.y, h.w, h.h, { full: full, pad: 3, draw: function (r) {
        var wide = v.side, role = wide ? 'title' : 'body';
        var y = r.y + (wide ? 14 : 0);
        var w = wide ? r.w : r.w - 38;
        UI.text(title, r.x + 2, y, { role: role, bg: r.bg, color: color || T.text,
            w: w, lines: 1, id: 'main' });
        y += UI.lineHeight(role) + (wide ? 12 : 2);
        UI.text(detail, r.x + 2, y, { role: 'caption', color: T.textDim,
            bg: r.bg, w: w, lines: 1, id: 'info' });
        if (wide) {
            if (full) A.style.divider(r.x + 2, y + 32, w - 4);
            UI.text(value, r.x + 2, y + 46, { role: 'body', bg: r.bg,
                color: T.accent, w: w, lines: 2, id: 'value' });
        }
    }});
}

function dialog(a, full, title, detail, color, mode) {
    var pause = mode === 'pause', win = mode === 'win';
    var h = pause ? 220 : 188, y = a.y + ((a.h - h) >> 1), action = null;
    A.style.card(a.x, y, a.w, h, { full: full, draw: function (r) {
        var mid = r.x + (r.w >> 1), opt = { variant: 'secondary' };
        UI.text(title, mid, r.y, { role: 'title', color: color, w: r.w,
                align: 'center', lines: 1, bg: r.bg });
        UI.text(detail, mid, r.y + UI.lineHeight('title') + 6, {
            role: 'caption', w: r.w, align: 'center', lines: 2, bg: r.bg });
        var b = r.y + r.h - 36;
        if (A.style.button(pause || win ? 'Continuar' : 'Jogar de novo',
                           r.x, b - (pause ? 84 : win ? 0 : 42), r.w, 36))
            action = pause ? 'resume' : win ? 'continue' : 'again';
        if (pause && A.style.button('Recomeçar', r.x, b - 42, r.w, 36, opt)) action = 'restart';
        if (!win && A.style.button('Menu', r.x, b, r.w, 36, opt)) action = pause ? 'quit' : 'menu';
    }});
    return action;
}

A.board = { dialog: dialog, version: '1.0.0', fit: fit, cover: cover, hud: hud };
A._mods.push('board');
module.exports = A;
