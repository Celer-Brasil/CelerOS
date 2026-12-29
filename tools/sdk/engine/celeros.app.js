// app.js — CelerKit APP core (dep "celeros.app"): o casco dos apps gerais.
// E para apps o que o core do CelerGame e para os jogos: tema/layout
// cacheados, loop de telas com pilha (A.run), overlays prontos (ocupado,
// progresso, resultado, espera de Wi-Fi) e o ticker de polling. Os demais
// modulos da familia (celeros.app.*) decoram ESTE objeto no require —
// o cache do require faz celeros.app ser singleton (o mesmo A).
//
// Uso tipico:
//   var A = require("celeros.app");
//   require("celeros.app.fmt");               // submodulos sao opcionais
//   A.run({
//       lista: function (c) {
//           if (c.entered) UI.resetScroll("l");          // rolagem nova
//           if (A.header("Meu app")) return A.BACK;      // na raiz encerra
//           if (A.every(1000, "hora")) rows = recarrega(); // 1x por segundo
//           var i = UI.list("l", A.L.x, A.L.top, A.L.w, 220, rows);
//           if (i >= 0) { A._sel = i; return "detalhe"; }  // empilha
//       },
//       detalhe: function (c) {
//           if (A.header("Detalhe")) return A.BACK;      // volta p/ lista
//           UI.text("item " + (A._sel + 1), A.L.x, 56, {});
//       }
//   }, "lista", { fps: 15 });
//
// Contrato de tela: A.run faz UI.begin/UI.end; a tela so desenha e DEVOLVE
//   undefined   fica na tela (proximo frame)
//   "nome"      empilha a atual e abre a tela "nome"
//   A.BACK      volta na pilha; pilha vazia encerra o app
//   A.EXIT      encerra o app na hora
// ctx = { full, now, entered }: entered so vale true no 1o frame da tela
// (lazy load, reset de scroll da tela). Tema em A.T, layout em A.L
// (coordenadas virtuais 240x320). A.init() re-le o tema (Ajustes mudou).
// fps por tela: propriedade .fps na propria funcao da tela.
//
// 1.0.0: primeira versao (core, pilha de telas, overlays, ticker)
// 1.1.0: A.L respeita o inset/shape do vidro (relogio redondo): x/w/bottom
// encolhem pela margem segura; em tela retangular (inset 0) os valores sao
// os de sempre (x=8,w=224,top=48,bottom=312).
// 1.2.0: A.init({navigation:true}) protege a borda do gesto do sistema.
// 1.1.1: A.full espelha o frame corrente (UI.begin) para o A.style.custom
// cair no caminho base (sem UI.custom nativo na CYD) sem mudar a API.

var A = { version: '1.2.0' };

// sentinelas de roteamento (strings/chars: nada de Symbol no ES5)
A.BACK = '..';
A.EXIT = '\u0001';

A._mods = [];       // nomes dos modulos da familia adotados (diagnostico)
A._stack = [];      // pilha de telas do A.run
A._marks = {};      // marcas do A.every, por chave
A._cs = {};         // assinaturas do A.custom no caminho base (CYD)
A._ctx = { full: false, now: 0, entered: false };   // ctx reciclado por frame

// ---- tema/layout -----------------------------------------------------------
// A.init() cacheia o tema (A.T) e o layout virtual (A.L). Chame de novo
// para re-ler o tema (ex.: o app de Ajustes mudou o esquema de cores).
A.T = null;
A.L = null;
A.full = false;     // frame corrente e total (o A.style.custom usa no fallback)
A.init = function (opts) {
    A.T = System.theme();
    // margem segura do vidro redondo em coords virtuais (0 no retangular)
    var i = {};
    try { i = System.getInfo() || i; } catch (e) {}
    var m = Math.round((i.inset || 0) / 2);
    // A barra fixa ja ficou fora do canvas. Na automatica proteger apenas
    // a origem do gesto (1/4 da barra em pixels), em unidades 240x320.
    A.navigation = (opts && opts.navigation && i.navigationBarHeight) || 0;
    A.gesture = A.navigation && i.screenH && i.appHeight === i.screenH ?
        Math.ceil(A.navigation * 80 / i.screenH) : 0;
    // espaco virtual fixo (header de 40px + folga); no redondo o conteudo
    // encolhe pela margem segura e nao encosta na borda
    A.L = { x: 8 + m, y: 48, w: 224 - 2 * m, top: 48,
            bottom: 312 - m - A.gesture, cx: 120 };
    return A;
};

// ---- loop de telas ---------------------------------------------------------
// ---- area pintada pelo app ------------------------------------------------
// A.custom(id, x, y, w, h, sig, draw, [opts]) -> desenhou neste frame?
// Usa o UI.custom nativo quando a placa tem os extras (S3): o slot limpa,
// recorta e so chama draw no frame total ou quando a assinatura muda. Sem
// eles (CYD), o MESMO contrato no caminho base: frame total (A.full, setado
// pelo A.run) ou assinatura nova. draw(x,y,w,h) pinta TUDO — nao chame
// UI.text/UI.card dentro (os slots deles pulariam no parcial e o clear
// apagaria o texto). o = { bg, clear:false }.
A.custom = function (id, x, y, w, h, sig, draw, o) {
    if (typeof draw !== 'function') return false;
    if (UI.extras && typeof UI.custom === 'function') {
        return UI.custom(id, x, y, w, h, sig, draw, o);
    }
    var key = 'c' + id;
    if (!A.full && A._cs[key] === sig) return false;
    A._cs[key] = sig;
    o = o || {};
    if (!A.full && o.clear !== false) {
        System.fillRect(x, y, w, h,
                        o.bg === undefined ? (A.T || System.theme()).card : o.bg);
    }
    draw(x, y, w, h);
    return true;
};

A.run = function (screens, first, opts) {
    if (!A.T) A.init();
    opts = opts || {};
    var stack = A._stack, cur = first, prev, c = A._ctx;
    stack.length = 0;
    for (;;) {
        var fn = screens[cur];
        if (!fn) {                       // tela ausente: guard p/ a primeira
            cur = first;
            fn = screens[cur];
            if (!fn) return;
        }
        c.entered = cur !== prev;
        if (c.entered) {
            prev = cur;
            UI.invalidate();
        }
        c.now = System.millis();
        A.full = c.full = UI.begin(A.T.bg);
        var r = fn(c);
        UI.end(typeof opts.fps === 'number' ? opts.fps : (fn.fps || 20));
        if (r === A.EXIT || (r === A.BACK && !stack.length)) return A.exit();
        if (r === A.BACK) {
            cur = stack.pop();
            prev = null;                 // re-entrada da tela que volta
            continue;
        }
        if (typeof r === 'string' && r !== cur && screens[r]) {
            if (stack.length >= 8) stack.shift();
            stack.push(cur);
            cur = r;
        }
        // undefined / o proprio nome / nome desconhecido: fica
    }
};

// ---- header ----------------------------------------------------------------
// Header com botao voltar; o toque devolve true e a tela decide (o padrao
// e devolver A.BACK: pop na pilha, encerra na raiz). o = { back:false, sub }.
A.header = function (title, o) {
    return UI.header(title, { sub: o && o.sub, back: !o || o.back !== false });
};

// ---- overlays --------------------------------------------------------------
// A.busy desenha UM frame de "ocupado" e VOLTA: chame antes da chamada
// bloqueante (Net, FS, AI) — a tela congela nesse desenho enquanto trava.
A.busy = function (msg) {
    A.progress(-1, msg || 'Aguarde...');
};

// Idem com barra de progresso (p 0..100). p < 0 = indeterminado (spinner).
A.progress = function (p, msg) {
    UI.invalidate();
    UI.begin();
    UI.header(msg || 'Baixando...');
    if (p >= 0) {
        UI.progress(40, 150, 160, 12, p);
        UI.text((p | 0) + '%', 120, 174, { align: 'center', role: 'caption', color: A.T.textDim });
    } else {
        UI.spinner(120, 160, 18);
    }
    UI.end(10);
};

function dialog(title, h) {
    UI.invalidate();
    UI.begin(A.T.bg);
    if (UI.header(title, { back: !!A.navigation })) {
        UI.end(0);
        return true;
    }
    UI.card(20, 90, 200, h);
}

// Telas de resultado: desenham o card e ESPERAM o toque em OK (laco proprio,
// como os dialogos nativos). lines = texto ou array de linhas.
A._result = function (title, lines, color) {
    if (typeof lines === 'string') lines = [lines];
    var S = System;
    for (;;) {
        if (dialog('', 160)) return;
        S.fillCircle(120, 130, 18, color);
        if (color === A.T.err) {
            S.drawWideLine(112, 122, 128, 138, 3, 0xFFFF);
            S.drawWideLine(128, 122, 112, 138, 3, 0xFFFF);
        } else {
            S.drawWideLine(110, 130, 117, 140, 3, 0xFFFF);
            S.drawWideLine(117, 140, 133, 119, 3, 0xFFFF);
        }
        UI.text(title, 120, 160, { align: 'center', w: 176, lines: 2 });
        if (lines && lines.length) {
            UI.text(lines.join(' '), 120, 190, { align: 'center', w: 176, lines: 4,
                                                 role: 'caption', color: A.T.textDim });
        }
        UI.cardEnd();
        if (UI.button('OK', 70, 264, 100, 34)) return;
        UI.end(15);
    }
};
A.error = function (title, lines) { A._result(title, lines, A.T.err); };
A.ok = function (title, lines) { A._result(title, lines, A.T.ok); };

// Espera o Wi-Fi voltar: card com spinner + botao Cancelar. Devolve true
// quando conectou, false se o usuario cancelou. Chame antes de usar Net;
// a tela do app volta no frame seguinte.
A.wifiWait = function (msg) {
    for (;;) {
        var on;
        try { on = Net.isConnected(); } catch (e) { return false; }
        if (on) return true;
        if (dialog('Wi-Fi', 120)) return false;
        UI.spinner(120, 128, 14);
        UI.text(msg || 'Esperando a rede voltar...', 120, 154, { align: 'center', w: 176,
                                                                 lines: 3, role: 'caption', color: A.T.textDim });
        UI.cardEnd();
        if (UI.button('Cancelar', 70, 264, 100, 34)) return false;
        UI.end(8);
    }
};

// ---- ticker ----------------------------------------------------------------
// Devolve true quando passou "ms" desde a ultima marca da chave — o padrao
// de polling dos apps (os timers so disparam no present; o delta de millis
// dentro do frame e mais simples e nao gasta o pool de 8 timers).
A.now = function () { return System.millis(); };
A.every = function (ms, key) {
    var now = A.now(), k = key || '_', last = A._marks[k];
    if (last === undefined || now - last >= ms) { A._marks[k] = now; return true; }
    return false;
};

// ---- atalhos ---------------------------------------------------------------
A.toast = function (msg, ms) { UI.toast(msg, ms); };
A.exit = function () { System.exitApp(); };

module.exports = A;
