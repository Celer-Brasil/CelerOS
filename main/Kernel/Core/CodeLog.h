#pragma once
/**
 * @file CodeLog.h
 * @brief Bytecode de apps JS num trecho de flash mapeada, em vez da RAM.
 *
 * Log de registros [magia|n][hash][n instrucoes]. Uma funcao recem-compilada
 * so usa o registro depois de comparar TODAS as palavras com as que acabaram
 * de sair do compilador: queda de energia, lixo ou colisao de hash viram
 * "nao achei", nunca codigo errado. Sem dependencia do IDF: test/duk/codelog.cpp.
 */
#include <stddef.h>
#include <stdint.h>

namespace celer {

class CodeLog {
public:
    static constexpr uint32_t kCode = 0xCE1C, kTag = 0xCE1D, kBlank = 0xFFFFFFFFu;
    struct Ops {
        bool (*write)(uint32_t wordOff, const uint32_t* data, uint32_t words);
        bool (*erase)();
    };

    void attach(const uint32_t* base, uint32_t words, const Ops& ops) {
        base_ = base; words_ = words; ops_ = ops;
        scan();
    }
    bool ready() const { return base_ != nullptr; }
    const uint32_t* base() const { return base_; }
    uint32_t words() const { return words_; }
    uint32_t used() const { return end_; }
    static uint32_t count(const uint32_t* code) { return code[-2] & 0xFFFF; }

    static uint32_t hash(const void* p, size_t stride, size_t n, uint32_t h = 2166136261u) {
        const uint8_t* b = (const uint8_t*)p;
        for (size_t i = 0; i < n; i++, b += stride) h = (h ^ *(const uint32_t*)b) * 16777619u ^ (h >> 15);
        return h;
    }

    // Antes de criar o heap do app: nenhum codigo do log esta em uso. Apaga
    // quando o log esta sujo ou quando um app novo talvez nao caiba.
    // Devolve true se apagou.
    bool begin(uint32_t tag, uint32_t wantWords) {
        if (!base_) return false;
        uint32_t tags = 0;
        bool known = false;
        for (uint32_t o = 0; o < end_ && !dirty_; o += 2 + (base_[o] & 0xFFFF)) {
            if (base_[o] >> 16 != kTag) continue;
            tags++;
            if (base_[o + 1] == tag) known = true;
        }
        // app maior que o log inteiro: apagar a cada abertura nao ajudaria
        const bool crowded = overflow_ && !(known && tags == 1);
        overflow_ = false;
        cursor_ = 0;
        const bool wipe = dirty_ || crowded || (!known && words_ - end_ < wantWords && end_ > 0);
        if (wipe) {
            if (!ops_.erase()) { dirty_ = true; end_ = words_; return false; }
            scan();
            known = false;
        }
        if (!known) append(kTag, tag, &tag, 4, 1);
        return wipe;
    }

    const uint32_t* store(const void* ins, size_t stride, size_t n) {
        if (!base_ || n == 0 || n > 0xFFFF) return nullptr;
        const uint32_t h = hash(ins, stride, n);
        // o mesmo app compila na mesma ordem: o proximo e quase sempre o seguinte
        const uint32_t* p = find(cursor_, end_, h, ins, stride, n);
        if (!p) p = find(0, cursor_, h, ins, stride, n);
        return p ? p : append(kCode, h, ins, stride, n);
    }

private:
    static bool same(const uint32_t* a, const void* ins, size_t stride, size_t n) {
        const uint8_t* b = (const uint8_t*)ins;
        for (size_t i = 0; i < n; i++, b += stride) if (a[i] != *(const uint32_t*)b) return false;
        return true;
    }

    void scan() {
        end_ = cursor_ = 0;
        dirty_ = false;
        while (end_ + 2 < words_ && base_[end_] != kBlank) {
            const uint32_t w = base_[end_], next = end_ + 2 + (w & 0xFFFF);
            if ((w >> 16 != kCode && w >> 16 != kTag) || next > words_) { dirty_ = true; end_ = words_; return; }
            end_ = next;
        }
        for (uint32_t o = end_; o < words_; o++) if (base_[o] != kBlank) { dirty_ = true; end_ = words_; return; }
    }

    const uint32_t* find(uint32_t from, uint32_t to, uint32_t h, const void* ins, size_t stride, size_t n) {
        const uint32_t head = kCode << 16 | (uint32_t)n;
        for (uint32_t o = from; o < to;) {
            const uint32_t next = o + 2 + (base_[o] & 0xFFFF);
            if (base_[o] == head && base_[o + 1] == h && same(base_ + o + 2, ins, stride, n)) {
                cursor_ = next;
                return base_ + o + 2;
            }
            o = next;
        }
        return nullptr;
    }

    const uint32_t* append(uint32_t magic, uint32_t h, const void* ins, size_t stride, size_t n) {
        if (dirty_) return nullptr;
        if (words_ - end_ < n + 2) { overflow_ = true; return nullptr; }
        uint32_t buf[64] = {magic << 16 | (uint32_t)n, h};
        uint32_t fill = 2, at = end_;
        const uint8_t* b = (const uint8_t*)ins;
        bool ok = true;
        for (size_t i = 0; i < n && ok; i++, b += stride) {
            buf[fill++] = *(const uint32_t*)b;
            if (fill == 64) { ok = ops_.write(at, buf, fill); at += fill; fill = 0; }
        }
        if (ok && fill) ok = ops_.write(at, buf, fill);
        const uint32_t* p = base_ + end_;
        if (!ok || p[0] != (magic << 16 | (uint32_t)n) || p[1] != h || !same(p + 2, ins, stride, n)) {
            dirty_ = true;  // apagado na proxima abertura de app
            return nullptr;
        }
        end_ += 2 + n;
        cursor_ = end_;
        return p + 2;
    }

    const uint32_t* base_ = nullptr;
    uint32_t words_ = 0, end_ = 0, cursor_ = 0;
    bool dirty_ = false, overflow_ = false;
    Ops ops_{};
};

}  // namespace celer
