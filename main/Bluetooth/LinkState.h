#ifndef CELEROS_BT_LINK_STATE_H
#define CELEROS_BT_LINK_STATE_H

#include <atomic>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace linkstate {

/** O host existe antes do primeiro sync e sobrevive aos resets do controlador.
 * So a transicao Idle -> Starting autoriza criar as tarefas e pools do NimBLE.
 */
class Host {
    enum Phase { Idle, Starting, Waiting, Ready, Failed };
    std::atomic<Phase> phase{Idle};
public:
    bool begin() {
        Phase expected = Idle;
        return phase.compare_exchange_strong(expected, Starting);
    }
    void fail(bool permanent) { phase = permanent ? Failed : Idle; }
    void waiting() { phase = Waiting; }
    void synced() { phase = Ready; }
    bool ready() const { return phase == Ready; }
    bool failed() const { return phase == Failed; }
};

/** Link, HID e malha compartilham o scanner GAP. Quem perde a disputa
 * nao cancela o procedimento do outro nem bloqueia a task do host.
 */
class Procedure {
    inline static std::atomic_flag busy = ATOMIC_FLAG_INIT;
public:
    const bool held;
    Procedure() : held(!busy.test_and_set(std::memory_order_acquire)) {}
    Procedure(const Procedure&) = delete;
    Procedure& operator=(const Procedure&) = delete;
    ~Procedure() {
        if (held) busy.clear(std::memory_order_release);
    }
};

/** Handles da primeira ocorrencia de cada UUID na mesma varredura GATT. */
struct Discovery {
    uint16_t message;
    uint16_t pair;

    void observe(uint16_t handle, bool isMessage, bool isPair) {
        if (isMessage && !message) message = handle;
        if (isPair && !pair) pair = handle;
    }

    // O CCCD ocupa message + 1. A char de pareamento e opcional nos peers v1.
    bool valid() const { return message != 0 && message != UINT16_MAX; }
};

/** Ordena antes de aplicar o limite pedido pelo app. Empates preservam a ordem. */
template <typename Peer>
void strongestFirst(Peer* peers, int count) {
    for (int i = 1; i < count; ++i) {
        Peer t = peers[i];
        int j = i;
        while (j > 0 && peers[j - 1].rssi < t.rssi) {
            peers[j] = peers[j - 1];
            --j;
        }
        peers[j] = t;
    }
}

/** Limita leituras sincronas do radio pelo status(). Cada conexao comeca sem amostra. */
struct Signal {
    uint32_t session, lastMs;
    int8_t value;

    bool request(uint32_t current, uint32_t now) {
        if (current == session && now - lastMs < 250) return false;
        if (session != current) value = 0;
        session = current;
        lastMs = now;
        return true;
    }
};

/** Cache da chave derivada do canal selado por sessao BLE ativa.
 * Evita abrir o NVS e recalcular SHA-256 em cada sendSealed()/pushRx().
 * O chamador protege o acesso e chama invalidate() ao desconectar ou
 * alterar bonds (escrita volatil impede o compilador de elidir a limpeza).
 */
struct SealCache {
    uint32_t session = 0;
    bool valid = false;
    uint8_t key[16]{};

    static void zero(void* p, size_t n) {
        volatile uint8_t* v = (volatile uint8_t*)p;
        while (n--) *v++ = 0;
    }

    bool get(uint32_t current, uint8_t out[16]) const {
        if (!valid || session != current) return false;
        memcpy(out, key, sizeof(key));
        return true;
    }

    void put(uint32_t current, const uint8_t in[16]) {
        session = current;
        memcpy(key, in, sizeof(key));
        valid = true;
    }

    void invalidate() {
        zero(key, sizeof(key));
        valid = false;
        session = 0;
    }
};

/** Fila de mensagens do Link. O chamador protege cada operacao inteira.
 * Cheia, substitui a mais antiga. Copia so o payload, sem buffer de descarte.
 */
template <size_t Depth, size_t Capacity, bool Sealed = false>
struct Inbox {
    static_assert(Depth > 0 && Depth <= 255 && Capacity > 0 && Capacity <= UINT16_MAX);
    struct Slot {
        uint16_t len;
        uint8_t data[Capacity];
    };
    Slot slots[Depth];
    uint8_t head, count;
    uint32_t dropped;

    void reset() {
        if (Sealed) memset(slots, 0, sizeof(slots));
        head = count = 0;
    }

    void push(const uint8_t* data, size_t len) {
        if (!len || len > Capacity) return;
        Slot& s = slots[(head + count) % Depth];
        if (count == Depth) {
            if (Sealed) memset(s.data, 0, s.len);
            head = (head + 1) % Depth;
            ++dropped;
        } else {
            ++count;
        }
        s.len = (uint16_t)len;
        memcpy(s.data, data, len);
    }

    bool pop(void* buf, size_t cap, size_t* len) {
        if (!count || !buf || !len) return false;
        Slot& s = slots[head];
        const size_t n = s.len < cap ? s.len : cap;
        memcpy(buf, s.data, n);
        if (Sealed) memset(s.data, 0, s.len);
        head = (head + 1) % Depth;
        --count;
        *len = n;
        return true;
    }
};

}  // namespace linkstate

#endif  // CELEROS_BT_LINK_STATE_H
