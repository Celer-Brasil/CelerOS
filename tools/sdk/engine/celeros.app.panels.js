// CelerKit: conteudo, lista e acao, em uma ou duas colunas.
var A = require('celeros.app');
require('celeros.app.layout');
require('celeros.app.style');

function slice(r, offset, h) {
    return { x: r.x, y: r.y + offset, w: r.w, h: h };
}

A.panels = {
    version: '1.0.0',

    // Na horizontal a acao acompanha o resumo. Nas telas menores fica
    // ancorada abaixo da lista, sempre na area segura.
    split: function (area, summaryH, actionH) {
        var L = A.layout, wide = L.columns(area, 320, 6) >= 2;
        var left = wide ? L.cell(area, 2, 1, 0, 6) : area;
        var foot = Math.min(left.h, Math.max(0, actionH || 0));
        var end = Math.max(0, left.h - (foot ? foot + 6 : 0));
        var h = wide ? end : Math.min(Math.max(0, summaryH), Math.max(0, end - 6));
        var start = Math.min(h + 6, end);
        return {
            wide: wide,
            summary: slice(left, 0, h),
            list: wide ? L.cell(area, 2, 1, 1, 6) : slice(left, start, end - start),
            action: slice(left, left.h - foot, foot)
        };
    },

    // Circulos usam a menor escala do firmware. Converta deslocamentos
    // de pontos e segmentos na circunferencia separadamente em cada eixo.
    scale: function () {
        var c = A.caps.probe();
        var ratio = c.h * System.screenWidth() / (c.w * System.screenHeight());
        return { x: Math.min(1, ratio), y: Math.min(1, 1 / ratio) };
    },

    article: function (id, rect, full, blocks) {
        A.style.card(rect.x, rect.y, rect.w, rect.h, { full: full, pad: 8, draw: function (r) {
            var i, b, total = 0;
            for (i = 0; i < blocks.length; i++) {
                b = blocks[i];
                total += UI.measureWrap(b.s, r.w, b.role || 'body') + (i ? 8 : 0);
            }
            var y = r.y - UI.scrollBegin(id, r.x, r.y, r.w, r.h, total);
            for (i = 0; i < blocks.length; i++) {
                b = blocks[i];
                y += UI.text(b.s, r.x, y, { role: b.role || 'body', lines: 64, w: r.w,
                    color: b.color === undefined ? A.style.T.text : b.color, bg: r.bg }) + 8;
            }
            UI.scrollEnd();
        }});
    },

    // Substitui a lista para que o toque nao atravesse o detalhe.
    detail: function (id, rect, full, blocks) {
        var h = Math.min(38, rect.h);
        A.panels.article(id, slice(rect, 0, Math.max(0, rect.h - h - 6)), full, blocks);
        return A.style.button('Fechar', rect.x, rect.y + rect.h - h, rect.w, h,
                              { variant: 'secondary' });
    }
};
A._mods.push('panels');
module.exports = A;
