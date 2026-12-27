// Tela modal. Ao cancelar, descarta o audio e a proposta sem tocar no historico.
module.exports = function(items, selected, step, G, P, button, pict, done, talk,C,rules) {
    var agent = require('agent'), icon = require('icons'), T = System.theme();
    var X = P.right, Y = P.bottom, x = X + 16, aqua = 0x2EB9, label = P.label;
    var text = '', notice = '', busy = 0, start = 0, recording = false;
    var phases = ['Ouvindo', 'Transcrevendo', 'Desenhando'];
    var maxWav = Math.ceil((44 + 16000 * 2 * 10) / 3) * 4; // PCM16 mono, 10 s em base64
    var pending = false, waiting = 0, level = 0, peaks = 0, lastSound = 0;
    var nativeStop = System.getAPILevel() >= 68;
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
    function problem(r, stt) {
        if (r.status === 401) return 'Confira a chave do OpenRouter.';
        if (r.status === 402) return 'Confira o saldo do OpenRouter.';
        if (r.status === 429) return 'Limite de pedidos. Tente mais tarde.';
        var stage = stt ? 'Transcrição' : 'Desenho';
        return stage + (r.status ? ' (HTTP ' + r.status + '). ' : '. ') +
            (r.detail || (r.status ? 'Tente novamente.' : 'Confira a conexão Wi-Fi.'));
    }
    // O STT e o chat compartilham uma vaga. Entrega o proximo pedido
    // pelo laco de UI, depois que o callback anterior tiver retornado.
    function queue() {
        pending = true; waiting = System.millis();
        busy = 2; show('');
    }
    function submit(wav) {
        var stt = !!wav;
        pending = false; busy = 0;
        var error = ready(), id = ++serial;
        if (error) return show(error);
        busy = stt ? 1 : 2;
        show('');
        function result(r) {
            if (id !== serial) return;
            serial++;
            busy = 0;
            if (!r.ok) return show(problem(r, stt));
            if (stt) {
                var spoken = typeof r.text === 'string' ? r.text.trim() : '';
                if (!spoken) return show('Não entendi a fala. Grave de novo.');
                text = spoken;
                return queue();
            }
            try {
                if (r.finishReason === 'length') return show('Resposta incompleta. Divida o pedido em etapas.');
                var p = agent.proposal(items, r.content, G,C,rules);
                if (p.question) return show(p.question);
                plan = p; before = false;
                show('');
            } catch (e) {
                show(e.message === 'constraint' ? 'O pedido afeta uma restrição geométrica.' :
                    e.message === 'trava' ? 'O pedido afeta uma cota travada. Confira em Mais > Travas.' :
                    'Proposta inválida. Revise as medidas ou simplifique o pedido.');
            }
        }
        try {
            var accepted = stt ? AI.transcribe({audio:wav, language:'pt'}, result) :
                AI.chat(agent.request(items, selected, text), result);
            if (!accepted) {
                // Apenas false garante que nada foi enviado ao provedor.
                if (!stt && ((System.millis() - waiting) >>> 0) < 1800) pending = true;
                else { busy = 0; show('Serviço ocupado. Tente de novo.'); }
            }
        } catch (e) { busy = 0; show('Falha ao enviar. Confira a rede e o chaveiro.'); }
    }
    function record() {
        if (!voice) return show('Voz requer microfone e STT do sistema (API 67).');
        var error = ready();
        if (error) return show(error);
        try { recording = Mic.start({ms:10000, silenceMs:900}); } catch (e) { recording = false; }
        talk = recording;
        start = System.millis();
        peaks = lastSound = level = 0; tick = -1;
        show(recording ? '' : 'Microfone indisponível ou ocupado.');
    }
    function capture(elapsed, down) {
        var active = Mic.recording();
        level = active ? Math.max(0, Mic.level()) : 0;
        if (elapsed > 80 && level >= 7) peaks++;
        if (level >= 4) lastSound = elapsed;
        // API 67 ignora silenceMs. Nela, acompanhar o nivel entre quadros.
        var pause = !nativeStop && peaks >= 2 && elapsed - lastSound >= 900;
        if (!active || pause || elapsed >= 10500) {
            if (down) return; // a soltura em Cancelar tem prioridade
            recording = false;
            var wav = Mic.stop();
            if (!wav) return show('Sem áudio. Tente falar novamente.');
            // No teto de tempo, nao envie uma gravacao sem sinal de voz.
            if (peaks < 2 && !(nativeStop && !active && wav.length < maxWav))
                return show('Não ouvi sua voz. Aproxime-se do microfone e tente novamente.');
            return submit(wav);
        }
        if (Math.floor(elapsed / 125) !== tick) {
            tick = Math.floor(elapsed / 125); UI.invalidate();
        }
    }
    function edit() {
        var value = System.prompt('O que desenhar ou alterar?', text, {maxLen:256, nullOnCancel:true});
        if (typeof value === 'string') {
            text = value.trim();
            plan = null;
        }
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
        } else if (recording || busy) {
            if (talk) phases.forEach(function(stepName, i) {
                var y = 118 + 46 * i, color = i <= busy ? aqua : T.textDim;
                System.fillCircle(x + 13, y, 12, i <= busy ? aqua : T.raised);
                label(String(i + 1), x + 13, y, i <= busy ? T.onAccent : color, 5);
                label(stepName, x + 36, y, color, 4, 2);
            });
            if (recording) {
                icon('mic', x + 14, 275, T.warn);
                label('Fale agora', x + 39, 275, T.text, 4, 2);
                label((elapsed / 1000).toFixed(1).replace('.', ',') + ' / 10 s', x, 353, T.textDim);
                System.fillRoundRect(x, 314, 220, 10, 4, T.raised);
                System.fillRoundRect(x, 314, Math.max(1, Math.round(2.2 * level)), 10, 4, aqua);
                wrap('Faça uma pausa para terminar.', x, 394, 220, T.text, 2, 1);
            } else wrap(phases[busy] + '...', x, talk ? 278 : 120, 220, aqua, 2, 2);
            wrap(talk ? 'O OpenRouter recebe o áudio da fala e a planta.' :
                'O OpenRouter recebe o pedido e a planta.', x, 535, 220, T.textDim, 3, 1);
        } else {
            wrap(notice || (text ? 'Revise o pedido e as medidas antes de gerar.' :
                voice ? 'Digite ou toque em Falar IA para ouvir e desenhar.' : 'Voz requer STT do sistema e microfone (API 67).'),
                x, 110, 220, notice ? T.warn : T.text, 8, 1);
            if (!notice && e)
                wrap('Selecionado: ' + (e.name || {room:'Cômodo', lot:'Terreno', line:'Linha', dim:'Cota'}[e.kind]), x, 206, 220, aqua, 3, 1);
            wrap('O OpenRouter recebe o pedido e a planta.',
                x, 265, 220, T.textDim, 3, 1);
        }
        var listening = recording || busy === 1;
        label(listening ? 'COMANDO DE VOZ' : text ? 'PEDIDO' : 'EXEMPLO', 18, Y + 18, aqua);
        wrap(listening ? (recording ? 'Diga o que quer desenhar ou alterar.' : 'Convertendo sua fala em texto...') : text || example, 18, Y + 38, X - 36, text ? T.text : T.textDim,
             text.length > 108 ? 4 : 2, text.length > 108 ? 1 : 2);
    }
    if (talk) record();
    else edit();
    return function(full, touch) {
        var elapsed = (System.millis() - start) >>> 0;
        if (full) paint(elapsed);
        if (recording || busy) {
            if (button('Cancelar', x, 460, 220, 54)) {
                serial++;
                if (recording) Mic.stop();
                else if (!pending) AI.cancel();
                return done(null);
            }
            if (recording) capture(elapsed, touch.down);
            else if (pending && !touch.down) submit(null);
        } else if (plan) {
            if (button(before ? 'Ver prévia' : 'Ver original', x, 332, 220, 54)) { before = !before; show(''); }
            else if (button('Revisar pedido', x, 396, 220, 54)) edit();
            else if (button('Descartar', x, 460, 220, 54)) done(null);
            else if (button('Aplicar', x, 524, 220, 58, true, before)) done(plan);
        } else {
            if (pict('keyboard', text ? 'Editar texto' : 'Digitar', x, 332, 220, 54)) edit();
            else if (pict('mic', 'Falar IA', x, 396, 220, 54, voice, !voice)) record();
            else if (button(text ? 'Limpar' : 'Usar exemplo', x, 460, 220, 54)) { text = text ? '' : example; show(''); }
            else if (button('Voltar', x, 524, 103, 58)) done(null);
            else if (button('Gerar', x + 111, 524, 109, 58, !!text, !text)) {
                talk = false; waiting = System.millis(); submit(null);
            }
        }
    };
};
