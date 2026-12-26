#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace celer {

/// Historico do logcat. O chamador serializa as operacoes com o mutex do log.
/// Mantem a capacidade util de N-1 bytes do protocolo anterior.
template <size_t N>
class LogRing {
    static_assert(N > 1 && N <= UINT16_MAX, "tamanho de ring invalido");
    char data_[N] = {};
    uint16_t start_ = 0;
    uint16_t used_ = 0;
    uint32_t first_ = 0;  // numero do byte mais antigo, modulo 2^32

    static size_t wrap(size_t pos) { return pos < N ? pos : pos - N; }

    void discard(size_t n) {
        start_ = wrap(start_ + n);
        used_ -= n;
        first_ += n;
    }

public:
    struct Cursor {
        uint32_t next;
        size_t remaining;
    };

    void push(const char* src, size_t n) {
        if (n >= N) {
            src += n - (N - 1);
            first_ += n - (N - 1);
            n = N - 1;
        }
        if (used_ + n >= N) discard(used_ + n - (N - 1));
        const size_t pos = wrap(start_ + used_);
        const size_t part = n < N - pos ? n : N - pos;
        memcpy(data_ + pos, src, part);
        if (part < n) memcpy(data_, src + part, n - part);
        used_ += n;
    }

    Cursor begin() const { return {first_, used_}; }

    /// O dump termina no total anunciado. Se o produtor deu a volta
    /// durante o envio, retoma pelo byte mais antigo ainda disponivel.
    size_t read(Cursor& cur, char* dst, size_t cap) const {
        const uint32_t delta = cur.next - first_;
        const size_t offset = delta <= used_ ? delta : 0;
        size_t n = used_ - offset;
        if (n > cur.remaining) n = cur.remaining;
        if (n > cap) n = cap;
        const size_t pos = wrap(start_ + offset);
        const size_t part = n < N - pos ? n : N - pos;
        memcpy(dst, data_ + pos, part);
        if (part < n) memcpy(dst + part, data_, n - part);
        cur.next = first_ + offset + n;
        cur.remaining -= n;
        return n;
    }

    size_t pop(char* dst, size_t cap) {
        Cursor cur = begin();
        const size_t n = read(cur, dst, cap);
        discard(n);
        return n;
    }
};

}  // namespace celer
