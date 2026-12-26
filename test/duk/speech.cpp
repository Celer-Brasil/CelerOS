// Mesma montagem do POST da S31, sem credencial nem trafego de rede.
#include "Runtime/JsSpeech.h"
#include <cassert>
#include <string>
extern "C" duk_bool_t celer_exec_timeout_check(void*) { return 0; }

static duk_ret_t encode(duk_context* ctx) {
    jsPushSpeechPayload(ctx, duk_get_boolean(ctx, 1));
    assert(duk_get_top(ctx) == 3);
    return 1;
}

static duk_ret_t transcribe(duk_context* ctx) {
    jsPushTranscriptionPayload(ctx);
    assert(duk_get_top(ctx) == 2);
    return 1;
}

int main() {
    duk_context* ctx = duk_create_heap_default();
    assert(ctx);
    auto payload = [&](const std::string& json, bool s31 = true) {
        duk_set_top(ctx, 0);
        duk_push_c_function(ctx, encode, 2);
        duk_push_string(ctx, json.c_str());
        duk_json_decode(ctx, -1);
        duk_push_boolean(ctx, s31);
        return duk_pcall(ctx, 2);
    };
    auto field = [&](const char* key) {
        duk_get_prop_string(ctx, -1, key);
        std::string value = duk_require_string(ctx, -1);
        duk_pop(ctx);
        return value;
    };
    assert(payload(R"({"text":"Olá, \"S31\"!","token":"ignorar","save":true})") == 0);
    duk_json_decode(ctx, -1);
    assert(field("model") == "hexgrad/kokoro-82m" && field("voice") == "pf_dora");
    assert(field("response_format") == "pcm" && field("input") == "Olá, \"S31\"!");
    assert(!duk_has_prop_string(ctx, -1, "token") && !duk_has_prop_string(ctx, -1, "save"));
    assert(payload(R"({"text":"Oi","voice":"pm_alex"})") == 0);
    duk_json_decode(ctx, -1);
    assert(field("voice") == "pm_alex");
    assert(payload(R"({"text":"Oi"})", false) == 0);
    duk_json_decode(ctx, -1);
    assert(field("model") == "google/gemini-3.8-flash-lite-tts" && field("voice") == "Charon");
    assert(payload(R"({"text":"Oi","model":"hexgrad/kokoro-82m"})", false) == 0);
    duk_json_decode(ctx, -1);
    assert(field("voice") == "pf_dora");
    assert(payload(R"({"text":"Oi","model":"google/gemini-3.8-flash-lite-tts"})") == 0);
    duk_json_decode(ctx, -1);
    assert(field("voice") == "Charon");
    const std::string prefix(299, 'a');
    assert(payload(R"({"text":")" + prefix + R"(ão"})") == 0);
    duk_json_decode(ctx, -1);
    assert(field("input") == prefix + "ã");
    assert(payload(R"({"text":")" + prefix + R"(\ud83d\ude00"})") == 0);
    duk_json_decode(ctx, -1);
    assert(field("input") == prefix);
    assert(payload(R"({"text":""})") != 0);
    assert(payload(R"({"text":42})") != 0);
    auto stt = [&](const std::string& data, const char* language = nullptr) {
        duk_set_top(ctx, 0);
        duk_push_c_function(ctx, transcribe, 1);
        duk_push_object(ctx);
        duk_push_lstring(ctx, data.data(), data.size());
        duk_put_prop_string(ctx, -2, "audio");
        if (language) {
            duk_push_string(ctx, language);
            duk_put_prop_string(ctx, -2, "language");
        }
        duk_push_string(ctx, "ignorar");
        duk_put_prop_string(ctx, -2, "provider");
        return duk_pcall(ctx, 1);
    };
    const std::string wav = "UklGRkQAAABXQVZFZm10IBAAAAABAAEAgD4AAAB9AAACABAAZGF0YSAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA==";
    assert(stt(wav, "pt") == 0);
    duk_json_decode(ctx, -1);
    assert(field("model") == "openai/whisper-large-v3-turbo" && field("language") == "pt");
    assert(!duk_has_prop_string(ctx, -1, "provider"));
    duk_get_prop_string(ctx, -1, "input_audio");
    assert(field("format") == "wav" && field("data") == wav);
    assert(stt(wav) == 0);
    duk_json_decode(ctx, -1);
    assert(!duk_has_prop_string(ctx, -1, "language"));
    assert(stt(wav, "pt-BR") != 0);
    assert(stt(wav, "PT") != 0);
    assert(stt("") != 0 && stt("data:audio/wav;base64," + wav) != 0);
    assert(stt(wav.substr(0, 60) + "AA=A") != 0);
    assert(stt(wav.substr(0, 60) + std::string(426728 - 60, 'A')) == 0);
    assert(stt(wav.substr(0, 60) + std::string(426732 - 60, 'A')) != 0);
    duk_destroy_heap(ctx);
}
