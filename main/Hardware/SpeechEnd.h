#pragma once
#include <stdint.h>

namespace celer {

/** Fim de fala local em PCM16 mono a 16 kHz. O filtro so alimenta o
 *  detector: o WAV e o medidor continuam usando as amostras originais. */
class SpeechEnd {
public:
    explicit SpeechEnd(int silenceMs) :
        limitMs_(silenceMs <= 0 ? 0 : silenceMs < 300 ? 300 : silenceMs > 5000 ? 5000 : silenceMs) {}

    /** Aceita leituras I2S parciais. true ao completar a pausa pedida. */
    bool capture(const int16_t* pcm, int count) {
        if (!limitMs_) return false;
        for (int i = 0; i < count; ++i) {
            // Dois passa-altas (~340 Hz) atenuam motor e ventilador.
            // O passa-baixas (~1,8 kHz) privilegia a energia das vogais.
            const int x = pcm[i];
            low1_ += (x - low1_) >> 3;
            const int high = x - low1_;
            low2_ += (high - low2_) >> 3;
            band_ += (high - low2_ - band_) >> 1;
            magnitude_ += band_ < 0 ? -band_ : band_;
            variation_ += x > prev_ ? x - prev_ : prev_ - x;
            prev_ = x;
            if (++samples_ != frameSize) continue;

            // A diferenca entre vizinhas estima o chiado de banda larga.
            // Peso empirico, sem ganho automatico nem saturacao do VU em 100.
            const int signal = magnitude_ - variation_ * 5 / 16;
            samples_ = magnitude_ = variation_ = 0;
            if (startup_) { --startup_; continue; }  // estalo do codec
            if (observe(signal > 0 ? signal / (frameSize * 20) : 0)) return true;
        }
        return false;
    }

private:
    static constexpr int frameMs = 16, frameSize = 16 * frameMs;
    static constexpr int window = 64;  // 1,024 s de niveis, sem guardar audio
    int limitMs_;
    int low1_ = 0, low2_ = 0, band_ = 0, prev_ = 0;
    int magnitude_ = 0, variation_ = 0, samples_ = 0, startup_ = 3;
    uint16_t history_[window] = {};
    int next_ = 0, used_ = 0;
    bool armed_ = false;
    int quietMs_ = 0, tailMs_ = 0, activeMs_ = 0;

    bool observe(int level) {
        history_[next_] = level;
        next_ = (next_ + 1) % window;
        if (used_ < window) ++used_;
        if (!armed_) {
            // So armar na primeira queda sustentada (64 ms) apos pelo
            // menos 96 ms de som destacado. Funciona mesmo falando desde
            // a primeira leitura, sem calibrar o fundo com a propria voz.
            int louder = 0;
            for (int i = 0; i < used_; ++i) {
                if (history_[i] >= 7 && history_[i] * 4 >= level * 9) ++louder;
            }
            quietMs_ = louder >= 6 ? quietMs_ + frameMs : 0;
            armed_ = quietMs_ >= 64;
            return false;
        }

        // Comparar com o primeiro quartil recente sem ordenar: se pelo
        // menos 1/4 da janela esta abaixo do corte, o fundo tambem esta.
        // Um vale antigo ou um pico isolado nao prende mais a gravacao.
        int strong = 0, weak = 0;
        for (int i = 0; i < used_; ++i) {
            const int past = history_[i];
            if (level >= past * 2 && level >= past + 3) ++strong;
            if (level * 4 >= past * 5) ++weak;
        }
        quietMs_ += frameMs;
        // Preservar o final fraco da silaba por ate 160 ms, sem deixar
        // que oscilacoes pequenas reiniciem o cronometro indefinidamente.
        if (quietMs_ <= 160 && level >= 4 && weak * 4 >= used_) tailMs_ = quietMs_;
        activeMs_ = level >= 4 && strong * 4 >= used_ ? activeMs_ + frameMs : 0;
        if (activeMs_ >= 48) quietMs_ = tailMs_ = 0;
        return !activeMs_ && quietMs_ - tailMs_ >= limitMs_;
    }
};

}  // namespace celer
