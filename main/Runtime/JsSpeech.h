#pragma once
#include "duktape.h"
#include <cstring>

/** AI.speak: le opts no indice 0 e empilha somente o JSON do OpenRouter. */
inline void jsPushSpeechPayload(duk_context* ctx, bool preferKokoro) {
    constexpr const char* kokoro = "hexgrad/kokoro-82m";
    constexpr const char* gemini = "google/gemini-3.8-flash-lite-tts";
    constexpr duk_size_t limit = 300;

    duk_push_bare_object(ctx);
    duk_get_prop_string(ctx, 0, "text");
    if (!duk_is_string(ctx, -1) || !duk_get_length(ctx, -1)) {
        duk_error(ctx, DUK_ERR_TYPE_ERROR, "AI.speak: opts.text (string) e obrigatorio");
    }
    // Respostas longas do chat sao cortadas sem lancar. Contar como no JS,
    // sem cortar um acento no meio dos bytes nem separar um par substituto.
    if (duk_get_length(ctx, -1) > limit) {
        const auto last = duk_char_code_at(ctx, -1, limit - 1);
        duk_substring(ctx, -1, 0, last >= 0xd800 && last <= 0xdbff ? limit - 1 : limit);
    }
    duk_put_prop_string(ctx, -2, "input");

    duk_get_prop_string(ctx, 0, "model");
    if (!duk_is_string(ctx, -1)) {
        duk_pop(ctx);
        duk_push_string(ctx, preferKokoro ? kokoro : gemini);
    }
    const bool isKokoro = !std::strcmp(duk_get_string(ctx, -1), kokoro);
    duk_put_prop_string(ctx, -2, "model");
    duk_get_prop_string(ctx, 0, "voice");
    if (!duk_is_string(ctx, -1)) {
        duk_pop(ctx);
        duk_push_string(ctx, isKokoro ? "pf_dora" : "Charon");
    }
    duk_put_prop_string(ctx, -2, "voice");
    duk_push_string(ctx, "pcm");
    duk_put_prop_string(ctx, -2, "response_format");
    duk_json_encode(ctx, -1);
}

/** AI.transcribe: o WAV de Mic.stop() ja vem em base64. Nao decodificar
 *  nem copiar a gravacao para outro buffer antes de montar o JSON. */
inline void jsPushTranscriptionPayload(duk_context* ctx) {
    constexpr duk_size_t maxAudio = ((44 + 16000 * 2 * 10 + 2) / 3) * 4;
    duk_push_bare_object(ctx);
    duk_push_string(ctx, "openai/whisper-large-v3-turbo");
    duk_put_prop_string(ctx, -2, "model");
    duk_push_bare_object(ctx);
    duk_get_prop_string(ctx, 0, "audio");
    duk_size_t n = 0;
    const char* audio = duk_get_lstring(ctx, -1, &n);
    // Assinatura RIFF ... WAVE e limite de 10 s de PCM mono 16 kHz.
    if (!audio || n < 60 || n > maxAudio || n % 4 ||
        std::memcmp(audio, "UklGR", 5) || std::memcmp(audio + 12, "QVZF", 4)) {
        duk_error(ctx, DUK_ERR_TYPE_ERROR, "AI.transcribe: use o WAV em base64 de Mic.stop() (ate 10 s)");
    }
    for (duk_size_t i = 0; i < n; ++i) {
        const char c = audio[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '+' || c == '/') continue;
        if (c == '=' && (i == n - 1 || (i == n - 2 && audio[i + 1] == '='))) break;
        duk_error(ctx, DUK_ERR_TYPE_ERROR, "AI.transcribe: base64 invalido");
    }
    duk_put_prop_string(ctx, -2, "data");
    duk_push_string(ctx, "wav");
    duk_put_prop_string(ctx, -2, "format");
    duk_put_prop_string(ctx, -2, "input_audio");

    duk_get_prop_string(ctx, 0, "language");
    if (duk_is_undefined(ctx, -1)) {
        duk_pop(ctx);  // deteccao automatica
    } else {
        const char* lang = duk_get_lstring(ctx, -1, &n);
        if (!lang || n != 2 || lang[0] < 'a' || lang[0] > 'z' || lang[1] < 'a' || lang[1] > 'z') {
            duk_error(ctx, DUK_ERR_TYPE_ERROR, "AI.transcribe: language deve ter duas letras minusculas");
        }
        duk_put_prop_string(ctx, -2, "language");
    }
    duk_json_encode(ctx, -1);
}
