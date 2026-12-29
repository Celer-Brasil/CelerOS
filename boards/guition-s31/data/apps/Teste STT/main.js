// Teste do STT do sistema. Gravar nao envia nada. O WAV fica na RAM.
var T = System.theme();
var audio = null, texto = "", inicio = 0;
var gravando = false, enviando = false;
var aviso = "", cor = T.textDim;

function estado(msg, color) {
    aviso = msg;
    cor = color;
    UI.invalidate();
}

function requisito() {
    if (typeof AI === "undefined" || typeof AI.transcribe !== "function") return "O STT exige a API 67.";
    if (!AI.configured("openrouter")) return "Cadastre openrouter em Ajustes > Segurança > Chaveiro.";
    if (!Net.isConnected()) return "Conecte o Wi-Fi para transcrever.";
    return "";
}

function gravar() {
    if (typeof Mic === "undefined" || !Mic.start({ ms: 10000, silenceMs: 900 })) {
        estado("Microfone indisponível ou ocupado.", T.warn);
        return;
    }
    inicio = System.millis();
    gravando = true;
    texto = "";
    estado("Fale agora. A gravação para após 0,9 s de silêncio.", T.accent);
}

function parar(descartar) {
    audio = Mic.stop();
    gravando = false;
    if (descartar) audio = null;
    if (audio) estado("Transcrever envia o áudio ao OpenRouter.", T.textDim);
    else estado(descartar ? "Gravação descartada." : "Sem áudio. Grave novamente.", T.warn);
}

function resultado(r) {
    enviando = false;
    if (!r.ok) {
        var msg = r.status === 401 ? "Confira a chave do OpenRouter." :
                  r.status === 402 ? "Confira o saldo do OpenRouter." :
                  r.detail || r.error || "Tente novamente.";
        estado((r.status ? "HTTP " + r.status + " · " : "") + msg, T.err);
        return;
    }
    audio = null;
    texto = r.text.trim();
    UI.scrollTo("transcricao", 0);
    estado(texto ? "Transcrição concluída." : "Nenhuma fala reconhecida.", texto ? T.ok : T.warn);
}

function enviar() {
    var erro = requisito();
    if (erro) { estado(erro, T.warn); return; }
    try {
        enviando = AI.transcribe({ audio: audio, language: "pt" }, resultado);
        if (enviando) estado("Transcrevendo pelo OpenRouter...", T.accent);
        else estado("Serviço ocupado. Tente de novo.", T.warn);
    } catch (e) {
        estado(String(e), T.err);
    }
}

var erroInicial = requisito();
estado(erroInicial || "O envio só acontece ao tocar em Transcrever.", erroInicial ? T.warn : T.textDim);
while (true) {
    var full = UI.begin(T.bg);
    if (UI.header("Teste STT", { back: true, sub: "Whisper V3 Turbo" })) {
        UI.end(0);
        if (gravando) { parar(true); continue; }
        if (!enviando) break;
        AI.cancel();
        enviando = false;
        estado("Transcrição cancelada.", T.textDim);
        continue;
    }
    UI.card(10, 48, 220, 150);
    UI.text(gravando ? "Microfone" : "Transcrição", 18, 58, { role: "caption", color: T.accent });
    if (gravando) {
        var tempo = (System.millis() - inicio) >>> 0;
        UI.text((tempo / 1000).toFixed(1) + " / 10 s", 120, 94, { role: "title", align: "center" });
        UI.progress(20, 154, 200, 10, Math.max(0, Mic.level()));
    } else {
        var conteudo = texto || (audio ? "Gravação pronta." : "Fale em português por até 10 segundos. A gravação para sozinha quando você termina de falar.");
        var off = UI.scrollBegin("transcricao", 18, 86, 204, 101, UI.measureWrap(conteudo, 200));
        if (full) UI.text(conteudo, 18, 86 - off, { w: 200, lines: 64 });
        UI.scrollEnd();
    }
    UI.cardEnd();
    UI.text(aviso, 12, 212, { role: "caption", color: cor, w: 216, lines: 2 });
    if (enviando) {
        if (UI.button("Cancelar", 10, 264, 220, 44, { style: "danger" })) {
            AI.cancel();
            enviando = false;
            estado("Transcrição cancelada.", T.textDim);
        }
    } else if (gravando || audio) {
        if (UI.button("Descartar", 10, 264, 94, 44, { style: "ghost" })) {
            if (gravando) parar(true);
            else { audio = null; estado("Gravação descartada.", T.textDim); }
        } else if (UI.button(gravando ? "Parar" : "Transcrever", 110, 264, 120, 44)) {
            if (gravando) parar(false);
            else enviar();
        }
    } else if (UI.button("Gravar", 10, 264, 220, 44)) gravar();
    // Se a captura terminar durante o toque em Parar, nunca enviar ao soltar.
    if (gravando && !Mic.recording() && !UI.touch().down) parar(false);
    UI.end(20);
}
