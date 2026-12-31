#pragma once
/**
 * @file OtaDelta.h
 * @brief Reconstroi um firmware a partir da imagem em execucao + um delta.
 *
 * Streaming: recebe o delta em pedacos de qualquer tamanho e entrega a imagem
 * nova em ordem. O deflate e o tinfl que o
 * AppZip ja usa, entao o custo de flash e so a maquina de estados abaixo.
 *
 * Arquivo: cabecalho de 80 bytes (OtaDeltaHeader) + deflate cru, janela 4 KB.
 * Conteudo inflado, repetido ate completar targetLen:
 *   varint diffLen; pares (varint zeros, varint lits, lits bytes) somando diffLen
 *   varint extraLen; extraLen bytes copiados como estao
 *   varint zigzag: salto na base para o proximo registro
 * Nos trechos de diff cada byte e base + valor (mod 256).
 *
 * O delta NAO e confiavel: todo tamanho e deslocamento e conferido antes do
 * uso, e quem chama so ativa a imagem depois do SHA-256 assinado do manifesto.
 * Gerador: tools/ota_delta.py. Teste: test/test_ota_delta.py.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Mesmo tinfl do AppZip: ja esta no firmware (na CYD, e o da ROM do chip).
#include "../../components/LovyanGFX/src/lgfx/utility/lgfx_miniz.h"

struct OtaDeltaHeader {
    char magic[4];        // "CDL1"
    uint8_t baseId[32];   // SHA-256 anexado a imagem base (esp_partition_get_sha256)
    uint8_t target[32];   // SHA-256 do arquivo novo (firmware_sha256 do manifesto)
    uint32_t baseLen;     // little-endian, como os tres chips
    uint32_t targetLen;
    uint32_t reserved;    // 0
};
static_assert(sizeof(OtaDeltaHeader) == 80, "cabecalho do delta");

class OtaDelta {
public:
    static constexpr size_t kWindow = 4096;  // potencia de 2: mascara do tinfl
    static constexpr size_t kOut = 1024;

    struct Io {
        void* ctx;
        // Cabecalho completo: confere base/alvo e abre o destino.
        bool (*begin)(void* ctx, const OtaDeltaHeader& h);
        bool (*read)(void* ctx, uint32_t off, void* dst, size_t n);
        bool (*write)(void* ctx, const void* src, size_t n);
    };

    // inflater e window sao de quem chama: dois blocos medios cabem num heap
    // fragmentado (CYD) onde um bloco unico de 16 KB nao caberia.
    OtaDelta(const Io& io, lgfx_tinfl_decompressor* inflater, uint8_t* window)
        : io_(io), inf_(inflater), win_(window) {
        lgfx_tinfl_init(inf_);
        memset(win_, 0, kWindow);
    }

    // false = delta invalido ou falha de E/S; o objeto nao deve ser reusado.
    bool feed(const uint8_t* data, size_t n) {
        if (hdrLen_ < sizeof(h_)) {
            size_t k = sizeof(h_) - hdrLen_;
            if (k > n) k = n;
            memcpy((uint8_t*)&h_ + hdrLen_, data, k);
            hdrLen_ += k;
            data += k;
            n -= k;
            if (hdrLen_ < sizeof(h_)) return true;
            if (memcmp(h_.magic, "CDL1", 4) != 0 || h_.reserved != 0 || h_.targetLen == 0 ||
                !io_.begin(io_.ctx, h_))
                return false;
        }
        for (;;) {
            if (ended_) return n == 0;  // sobra depois do fim: arquivo suspeito
            size_t in = n, out = kWindow - winPos_;
            const lgfx_tinfl_status st = lgfx_tinfl_decompress(inf_, data, &in, win_, win_ + winPos_, &out,
                                                     TINFL_FLAG_HAS_MORE_INPUT);
            if (st < TINFL_STATUS_DONE || !consume(win_ + winPos_, out)) return false;
            data += in;
            n -= in;
            winPos_ = (winPos_ + out) & (kWindow - 1);
            ended_ = st == TINFL_STATUS_DONE;
            if (n == 0 && st == TINFL_STATUS_NEEDS_MORE_INPUT) return true;
            if (in == 0 && out == 0 && !ended_) return false;  // sem avanco
        }
    }

    // Tudo inflado, imagem do tamanho prometido e gravada.
    bool finished() const { return ended_ && done_ == h_.targetLen && fill_ == 0; }

private:
    enum State : uint8_t { DiffLen, Zeros, Lits, LitBytes, ExtraLen, Extra, Seek };

    uint32_t room() const { return h_.targetLen - done_ - fill_; }

    bool flush() {
        if (fill_ == 0) return true;
        if (!io_.write(io_.ctx, out_, fill_)) return false;
        done_ += fill_;
        fill_ = loaded_ = 0;
        return true;
    }

    // Garante bytes da base carregados em out_[fill_, loaded_): uma leitura de
    // flash por bloco, em vez de uma por trecho alterado.
    bool load() {
        if (loaded_ > fill_) return true;
        if (fill_ == kOut && !flush()) return false;
        uint32_t n = kOut - fill_;
        if (n > diff_) n = diff_;
        if (basePos_ < 0 || basePos_ > (int64_t)h_.baseLen || n > h_.baseLen - (uint32_t)basePos_ ||
            !io_.read(io_.ctx, (uint32_t)basePos_, out_ + fill_, n))
            return false;
        basePos_ += n;
        loaded_ = fill_ + n;
        return true;
    }

    // Avanca n bytes iguais a base.
    bool copy(uint32_t n) {
        while (n > 0) {
            if (!load()) return false;
            uint32_t k = loaded_ - fill_;
            if (k > n) k = n;
            fill_ += k;
            diff_ -= k;
            n -= k;
        }
        return true;
    }

    bool number(uint32_t v) {
        switch (state_) {
            case DiffLen:
                if (v > room()) return false;
                diff_ = v;
                state_ = v ? Zeros : ExtraLen;
                return true;
            case Zeros:
                if (v > diff_ || !copy(v)) return false;
                state_ = Lits;
                return true;
            case Lits:
                if (v > diff_) return false;
                left_ = v;
                state_ = v ? LitBytes : diff_ ? Zeros : ExtraLen;
                return true;
            case ExtraLen:
                if (v > room()) return false;
                left_ = v;
                loaded_ = 0;
                state_ = v ? Extra : Seek;
                return true;
            default:  // Seek (zigzag)
                basePos_ += (int64_t)(v >> 1) ^ -(int64_t)(v & 1);
                state_ = DiffLen;
                return true;
        }
    }

    bool consume(const uint8_t* p, size_t n) {
        while (n > 0) {
            if (state_ == LitBytes) {
                if (!load()) return false;
                out_[fill_++] += *p++;
                n--;
                diff_--;
                if (--left_ == 0) state_ = diff_ ? Zeros : ExtraLen;
            } else if (state_ == Extra) {
                if (fill_ == kOut && !flush()) return false;
                size_t k = kOut - fill_;
                if (k > left_) k = left_;
                if (k > n) k = n;
                memcpy(out_ + fill_, p, k);
                fill_ += k;
                p += k;
                n -= k;
                left_ -= k;
                if (left_ == 0) state_ = Seek;
            } else {
                const uint8_t b = *p++;
                n--;
                // quinto byte so completa os 32 bits, sem continuacao
                if (shift_ == 28 && b > 0x0F) return false;
                num_ |= (uint32_t)(b & 0x7F) << shift_;
                shift_ += 7;
                if (b & 0x80) continue;
                const uint32_t v = num_;
                num_ = 0;
                shift_ = 0;
                if (!number(v)) return false;
            }
        }
        return room() > 0 || flush();
    }

    Io io_;
    lgfx_tinfl_decompressor* inf_;
    uint8_t* win_;
    OtaDeltaHeader h_ = {};
    size_t hdrLen_ = 0, winPos_ = 0;
    int64_t basePos_ = 0;
    uint32_t done_ = 0, fill_ = 0, loaded_ = 0;  // gravado; pronto em out_; base carregada
    uint32_t diff_ = 0, left_ = 0;               // falta no diff; falta em lits/extra
    uint32_t num_ = 0;
    uint8_t shift_ = 0;
    State state_ = DiffLen;
    bool ended_ = false;
    uint8_t out_[kOut];
};
