// DXF ASCII R12: uma unidade por metro. Cotas explodidas em LINE e TEXT.
var G = require('geometry');
module.exports = function(items, automatic) {
    var out = ['0','SECTION','2','HEADER','9','$ACADVER','1','AC1009','0','ENDSEC','0','SECTION','2','ENTITIES'];
    var layers = {lot: 'TERRENO', room: 'AMBIENTES', line: 'LINHAS'};
    function m(v) { return (v / 100).toFixed(5); }
    function line(a, b, layer) {
        out.push(0, 'LINE', 8, layer, 10, m(a[0]), 20, m(a[1]), 11, m(b[0]), 21, m(b[1]));
    }
    function dimension(a, b, off) {
        var p = G.offset(a, b, off), u = p[0], v = p[1];
        if (off) { line(a, u, 'COTAS'); line(b, v, 'COTAS'); }
        line(u, v, 'COTAS');
        var x = m((u[0] + v[0]) / 2), y = m((u[1] + v[1]) / 2 + 6);
        out.push(0, 'TEXT', 8, 'COTAS', 10, x, 20, y, 40, '0.18',
                 1, (G.distance(a, b) / 100).toFixed(2) + ' m', 72, 1, 11, x, 21, y);
    }
    var marked = automatic ? G.dimensioned(items) : [];
    items.forEach(function(e, i) {
        var off = G.stats(e).area > 0 ? -100 : 100;
        if (e.kind === 'room' && e.name) {
            var x = m((e.p[0][0] + e.p[1][0]) / 2), y = m((e.p[0][1] + e.p[1][1]) / 2);
            // R12 ASCII: translitera acentos sem depender de uma pagina de codigo.
            var plain = e.name.replace(/[À-ÿ]/g, function(c) {
                return 'AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty'.charAt(c.charCodeAt(0) - 192);
            });
            out.push(0, 'TEXT', 8, 'NOMES', 10, x, 20, y, 40, '0.25', 1, plain, 72, 1, 11, x, 21, y);
        }
        G.edges(e, function(a, b, j) {
            if (e.kind === 'dim') dimension(a, b, e.off);
            else line(a, b, layers[e.kind]);
            if (automatic && e.kind === 'lot' && !(marked[i] && marked[i][j])) dimension(a, b, off);
        });
    });
    out.push(0, 'ENDSEC', 0, 'EOF', '');
    return out.join('\r\n');
};
