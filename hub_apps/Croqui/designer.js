// Tela modal. Ao cancelar, descarta o audio e a proposta sem tocar no historico.
module.exports = function(items, selected, step, G, P, button, pict, done) {
    var agent = require('agent'), icon = require('icons'), T = System.theme();
    var X = P.right, Y = P.bottom, x = X + 16, aqua = 0x2EB9, label = P.label;
    var text = '', notice = '', busy = '', start = 0, audio = null, recording = false;
    var plan = null, before = false, serial = 0, tick = -1;
    var voice = typeof AI !== 'undefined' && typeof AI.transcribe === 'function' && typeof Mic !== 'undefined';
    var example = items.length ? 'Adicione um banheiro de 2 x 3 m em um espaço livre.' :
        'Desenhe um terreno de 12 x 20 m com uma sala de 4 x 5 m no centro.';

    function show(s) { notice = s; UI.invalidate(); }
    function ready() {
        if (typeof AI === 'undefined' || typeof Net === 'undefined' || typeof Net.hasToken !== 'function')
            return 'Ative a rede e atualize o CelerOS para a API 66.';
        if (!Net.hasToken('openrouter')) return 'Cadastre openrouter em Ajustes > Segurança > Chaveiro.';
        if (!Net.isConnected()) return 'Conecte o S31 ao Wi-Fi.';
        return '';
    }
    function problem(r) {
        if (r.status === 401) return 'Confira a chave do OpenRouter.';
        if (r.status === 402) return 'Confira o saldo do OpenRouter.';
        if (r.status === 429) return 'Limite de pedidos. Tente mais tarde.';
        return r.status ? 'OpenRouter retornou HTTP ' + r.status + '. Tente de novo.' : 'Falha de conexão. Confira o Wi-Fi.';
    }
    function submit(stt) {
        var error = ready(), id = ++serial;
        if (error) return show(error);
        busy = stt ? 'Transcrevendo...' : 'Desenhando...';
        show('');
        function result(r) {
            if (id !== serial) return;
            busy = '';
            if (!r.ok) return show(problem(r));
            if (stt) {
                var spoken = typeof r.text === 'string' ? r.text.trim() : '';
                if (!spoken) return show('Não entendi a fala. Grave de novo.');
                audio = null;
                text = spoken;
                return show('');
            }
            try {
                if (r.finishReason === 'length') return show('Resposta incompleta. Divida o pedido em etapas.');
                var p = agent.proposal(items, r.content, G);
                if (p.question) return show(p.question);
                plan = p; before = false;
                show('');
            } catch (e) { show('Proposta inválida. Revise as medidas ou simplifique o pedido.'); }
        }
        try {
            var accepted = stt ? AI.transcribe({audio:audio, language:'pt'}, result) :
                AI.chat(agent.request(items, selected, text), result);
            if (!accepted) { busy = ''; show('Serviço ocupado. Tente de novo.'); }
        } catch (e) { busy = ''; show('Falha ao enviar. Confira a rede e o chaveiro.'); }
    }
    function record() {
        var error = ready();
        if (error) return show(error);
        try { recording = Mic.start({ms:10000}); } catch (e) { recording = false; }
        start = System.millis();
        show(recording ? '' : 'Microfone indisponível ou ocupado.');
    }
    function stop(discard) {
        recording = false;
        try { audio = Mic.stop(); } catch (e) { audio = null; }
        if (discard) audio = null;
        show(discard || audio ? '' : 'Sem áudio. Grave novamente.');
    }
    function edit() {
        var value = System.prompt('O que desenhar ou alterar?', text, {maxLen:256, nullOnCancel:true});
        if (typeof value === 'string') text = value.trim();
        show('');
    }
    function wrap(value, left, y, width, color, rows, font) {
        var s = value.replace(/\s+/g, ' '), n, cut;
        for (var i = 0; s && i < rows; i++) {
            n = Math.min(s.length, Math.floor(width / (font === 2 ? 12 : 8)));
            while (n > 1 && System.textWidth(s.slice(0, n), font) > width) n--;
            if (n < s.length) {
                cut = s.lastIndexOf(' ', n);
                if (cut > n / 2) n = cut;
            }
            label(i === rows - 1 && n < s.length ? s.slice(0, n-3) + '...' : s.slice(0, n),
                  left, y + i * (font === 2 ? 29 : 20), color, 4, font);
            s = s.slice(n).trim();
        }
    }
    function paint(elapsed) {
        var preview = plan && !before, e = items[selected];
        P.preview(preview ? plan.items : items, preview ? plan.index : selected, [], step, true);
        icon('ai', 33, 32, aqua);
        label('Desenhar com IA', 62, 32, T.text, 4, 2);
        label(plan ? (before ? 'Original' : 'Prévia') : 'DeepSeek Flash', X - 22, 32, aqua, 6, 2);
        label(plan ? 'Alterações' : 'Seu pedido', x, 48, T.text, 4, 2);
        System.drawFastHLine(x, 80, 220, T.stroke);
        if (plan) {
            ['Adicionar', 'Editar', 'Excluir'].forEach(function(s, i) {
                var n = plan.count[['add','set','remove'][i]];
                label(s, x, 117 + i * 42, T.textDim);
                label(String(n), x + 216, 117 + i * 42, n && i === 2 ? T.warn : aqua, 6, 2);
            });
            var focus = preview ? plan.items[plan.index] : e;
            if (focus) {
                var m = G.stats(focus), a = focus.p[0], b = focus.p[1];
                var size = focus.kind === 'room' ? P.meters(Math.abs(b[0] - a[0])) + ' x ' + P.meters(Math.abs(b[1] - a[1])) :
                    (focus.kind === 'lot' ? 'Perímetro ' : 'Comprimento ') + P.meters(m.length);
                label(size, x, 253, aqua);
                if (m.area) label('Área ' + P.area(m.area), x, 278, T.text);
            } else wrap('Confira as exclusões antes de aplicar.', x, 256, 220, T.textDim, 3, 1);
        } else if (recording) {
            icon('mic', x + 16, 119, T.warn);
            label('Fale agora', x + 44, 119, T.text, 4, 2);
            label((elapsed / 1000).toFixed(1) + ' / 10 s', x, 165, aqua, 4, 2);
            System.fillRoundRect(x, 198, 220, 9, 4, T.raised);
            System.fillRoundRect(x, 198, Math.max(1, Math.round(2.2 * Mic.level())), 9, 4, aqua);
            wrap('A gravação fica no aparelho até tocar em Transcrever.', x, 250, 220, T.textDim, 4, 1);
        } else {
            wrap(notice || busy || (audio ? 'Gravação pronta.' : text ? 'Confira o pedido e as medidas antes de gerar.' :
                voice ? 'Digite ou grave até 10 segundos em português.' : 'Voz requer STT do sistema e microfone (API 67).'),
                x, 110, 220, notice ? T.warn : T.text, 8, 1);
            if (!busy && !notice && !audio && e)
                wrap('Selecionado: ' + (e.name || {room:'Cômodo', lot:'Terreno', line:'Linha', dim:'Cota'}[e.kind]), x, 206, 220, aqua, 3, 1);
            wrap(audio ? 'Transcrever envia o áudio ao OpenRouter.' : 'Gerar envia o pedido e a planta ao OpenRouter.',
                x, 265, 220, T.textDim, 3, 1);
        }
        label(text ? 'PEDIDO' : 'EXEMPLO', 18, Y + 18, aqua);
        wrap(text || example, 18, Y + 38, X - 36, text ? T.text : T.textDim,
             text.length > 108 ? 4 : 2, text.length > 108 ? 1 : 2);
    }
    return function(full) {
        var elapsed = (System.millis() - start) >>> 0;
        if (recording) {
            if (!Mic.recording() || elapsed >= 10000) stop(false);
            else if (Math.floor(elapsed / 150) !== tick) {
                tick = Math.floor(elapsed / 150); UI.invalidate();
            }
        }
        if (full) paint(elapsed);
        if (busy) {
            if (button('Cancelar', x, 336, 220, 54)) {
                serial++; busy = ''; AI.cancel(); show('');
            }
        } else if (recording || audio) {
            if (button('Descartar', x, 456, 220, 54)) {
                if (recording) stop(true);
                else { audio = null; show(''); }
            } else if (button(recording ? 'Parar' : 'Transcrever', x, recording ? 528 : 380, 220, 54, true)) {
                if (recording) stop(false);
                else submit(true);
            }
        } else if (plan) {
            if (button(before ? 'Ver prévia' : 'Ver original', x, 332, 220, 54)) { before = !before; show(''); }
            else if (button('Revisar pedido', x, 396, 220, 54)) { plan = null; show(''); }
            else if (button('Descartar', x, 460, 220, 54)) done(null);
            else if (button('Aplicar', x, 524, 220, 58, true, before)) done(plan);
        } else {
            if (pict('keyboard', text ? 'Editar texto' : 'Digitar', x, 332, 220, 54)) edit();
            else if (pict('mic', 'Falar', x, 396, 220, 54, false, !voice)) record();
            else if (button(text ? 'Limpar' : 'Usar exemplo', x, 460, 220, 54)) { text = text ? '' : example; show(''); }
            else if (button('Voltar', x, 524, 103, 58)) done(null);
            else if (button('Gerar', x + 111, 524, 109, 58, !!text, !text)) submit(false);
        }
    };
};
