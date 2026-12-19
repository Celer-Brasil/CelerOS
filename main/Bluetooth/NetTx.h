#ifndef CELEROS_BT_NET_TX_H
#define CELEROS_BT_NET_TX_H

#include <atomic>
#include <stdint.h>
#include "NetFrame.h"

namespace nettx {

/** Indice em RAM interna dos quadros na PSRAM. Uso sob o mutex da malha. */
class Slots {
public:
    static constexpr int CAPACITY = 96;

    int size() const { return count; }

    int acquire() {
        for (int w = 0; w < WORDS; ++w) {
            if (~bits[w] == 0) continue;
            const int bit = __builtin_ctz(~bits[w]);
            bits[w] |= 1u << bit;
            ++count;
            return 32 * w + bit;
        }
        return -1;
    }

    void release(int i) {
        bits[i / 32] &= ~(1u << (i % 32));
        --count;
    }

    // Ordem de slot preserva o desempate da fila. Pode liberar o atual.
    template <class Fn>
    void each(Fn visit) const {
        if (!count) return;
        for (int w = 0; w < WORDS; ++w) {
            for (uint32_t mask = bits[w]; mask; mask &= mask - 1) {
                visit(32 * w + __builtin_ctz(mask));
            }
        }
    }

private:
    static constexpr int WORDS = CAPACITY / 32;
    static_assert(CAPACITY % 32 == 0);
    uint32_t bits[WORDS] = {};
    int count = 0;
};

/** Reserva todas as copias de uma vez. push so escreve em slots livres. */
template <class Reserve, class Push>
bool enqueue(Slots& slots, const uint8_t* data, size_t len, uint8_t copies, Reserve reserve, Push push) {
    using namespace netframe;
    if (!data || !len || len > MSG_MAX || !copies || copies > 3) return false;
    const bool frag = len > DATA_MAX;
    const uint8_t total = frag ? (len + CHUNK_MAX - 1) / CHUNK_MAX : 1;
    const int needed = total * copies;
    if (needed > Slots::CAPACITY - slots.size()) return false;
    const uint32_t first = reserve(needed);
    if (!first) return false;

    const Slots before = slots;
    Frame f;
    f.type = frag ? TYPE_FRAG : TYPE_DATA;
    f.data = data;
    f.dlen = (uint8_t)len;
    uint8_t chunk[DATA_MAX];
    for (uint8_t copy = 0; copy < copies; ++copy) {
        for (uint8_t i = 0; i < total; ++i) {
            // Cada quadro tem seq novo. Os FRAGs compartilham seqZero
            // para o destino juntar pedacos de copias diferentes.
            f.seq = first + copy * total + i;
            if (frag) {
                const size_t off = i * CHUNK_MAX;
                const size_t n = len - off < CHUNK_MAX ? len - off : CHUNK_MAX;
                chunk[0] = (uint8_t)(i | (copy << FRAG_COPY_SHIFT));
                chunk[1] = total;
                memcpy(chunk + 2, data + off, n);
                f.data = chunk;
                f.dlen = (uint8_t)(2 + n);  // ultimo frag sem enchimento
            }
            if (!push(f, frag ? first : f.seq, copy)) {
                // Falha de cifra: desfaz so a fila, nunca os nonces.
                slots = before;
                return false;
            }
        }
    }
    return true;
}

/** Um ADV por vez. So complete() roda fora do mutex (callback NimBLE). */
class Burst {
public:
    // Arma ANTES do adv_start: o callback pode chegar antes do retorno.
    uintptr_t begin(uint32_t now) {
        if (++serial == 0) ++serial;
        started = now;
        busy = true;
        waiting.store(serial);
        return serial;
    }

    void complete(uintptr_t id) {
        // Um COMPLETE tardio depois de timeout/stop nao encerra o seguinte.
        waiting.compare_exchange_strong(id, 0);
    }

    bool active() const { return busy; }
    bool pending() const { return waiting.load() != 0; }
    bool timedOut(uint32_t now) const { return now - started >= 1000; }

    void reset() {
        waiting.store(0);
        busy = false;
        pause = false;
    }

    void rest(uint32_t now) {
        reset();
        started = now;
        pause = true;
    }

    bool resting(uint32_t now) {
        if (pause && now - started >= 25) pause = false;
        return pause;
    }

private:
    std::atomic<uintptr_t> waiting{0};
    uintptr_t serial = 0;
    uint32_t started = 0;
    bool busy = false, pause = false;
};

}  // namespace nettx

#endif  // CELEROS_BT_NET_TX_H
