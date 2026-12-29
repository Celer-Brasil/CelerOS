// O app so envia a frase e a voz. O firmware cuida da chave e do audio.
var T = System.theme();
var info = System.getInfo();
var nomes = ["Dora", "Alex", "Santa"];
var vozes = ["pf_dora", "pm_alex", "pm_santa"];
var voz = 0;
var frase = "Olá! Esta é a voz do CelerOS. Como vai você?";
var falando = false;
var aviso = "";
var cor = T.textDim;

function requisito() {
    if (typeof AI === "undefined" || typeof AI.speak !== "function") return "Fala indisponível neste firmware.";
    if (!info.hasAudio || !info.hasSpeaker) return "Saída de áudio indisponível.";
    if (!AI.configured("openrouter")) return "Cadastre openrouter em Ajustes > Segurança > Chaveiro.";
    if (!Net.isConnected()) return "Conecte o Wi-Fi e tente de novo.";
    return "";
}

function estado(msg, color) {
    aviso = msg;
    cor = color;
    UI.invalidate();
}

function pronto() {
    var erro = requisito();
    estado(erro || "A frase será enviada ao OpenRouter.", erro ? T.warn : T.textDim);
}

function terminou(r) {
    falando = false;
    if (r.ok && r.played) {
        estado(nomes[voz] + " · " + (r.bytes / 48000).toFixed(1) + " s de áudio", T.ok);
    } else if (r.ok) {
        estado("Áudio recebido. Verifique o alto-falante.", T.warn);
    } else {
        var motivo = r.status === 401 ? "Confira a chave do OpenRouter." :
                     r.status === 402 ? "Confira o saldo do OpenRouter." :
                     r.detail || r.error || "Tente novamente.";
        estado((r.status ? "HTTP " + r.status + " · " : "") + motivo, T.err);
    }
}

function falar() {
    var erro = requisito();
    if (erro) { estado(erro, T.warn); return; }
    try {
        // Dora exercita o padrao completo da placa. As outras so trocam a voz.
        var opts = { text: frase };
        if (voz !== 0) opts.voice = vozes[voz];
        falando = AI.speak(opts, terminou);
        if (falando) estado("Gerando e reproduzindo a fala...", T.accent);
        else estado("Serviço ocupado. Tente de novo.", T.warn);
    } catch (e) {
        estado(String(e), T.err);
    }
}

pronto();
while (true) {
    UI.begin(T.bg);
    if (UI.header("Teste TTS", { back: true, sub: "Kokoro 82M" })) {
        UI.end(0);
        if (!falando) break;
        AI.cancel();
        falando = false;
        estado("Fala interrompida.", T.textDim);
        continue;
    }
    UI.card(10, 48, 220, 96);
    UI.text("Frase", 18, 55, { role: "caption", color: T.accent });
    UI.text(frase, 18, 78, { w: 204, lines: Math.max(1, Math.floor(58 / (UI.lineHeight("body") + 3))) });
    UI.cardEnd();
    UI.text("Voz em português do Brasil", 12, 154, { role: "caption", color: T.textDim, w: 216 });
    if (falando) {
        UI.text(nomes[voz], 120, 182, { align: "center", color: T.accent });
    } else {
        var nova = UI.tabs(10, 176, 220, 36, nomes, voz);
        if (nova !== voz) { voz = nova; pronto(); }
    }
    UI.text(aviso, 12, 222, { role: "caption", color: cor, w: 216, lines: 2 });
    if (UI.button("Editar", 10, 266, 80, 42, { style: "ghost", disabled: falando })) {
        var texto = System.prompt("Frase para falar", frase, { maxLen: 256 }).trim();
        if (texto) { frase = texto; pronto(); }
        UI.invalidate();
    }
    if (UI.button(falando ? "Parar" : "Falar", 96, 266, 134, 42,
                  { style: falando ? "danger" : "primary" })) {
        if (falando) {
            AI.cancel();
            falando = false;
            estado("Fala interrompida.", T.textDim);
        } else falar();
    }
    UI.end(20);
}
