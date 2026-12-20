#pragma once
#include "sdkconfig.h"
#include "BtPcm.h"
#include <atomic>

namespace BtAudio {
/** Saida escolhida uma vez por reproducao. Uma queda invalida a sessao. */
struct Stream {
#if CONFIG_CELEROS_A2DP
    bool live = false;
    uint32_t session = 0;
    Converter pcm;
    bool open(uint32_t rate);
    bool write(const void* frames, size_t bytes, const volatile bool* quit = nullptr);
    explicit operator bool() const { return session != 0; }
#else
    static constexpr bool live = false;
    bool open(uint32_t) { return false; }
    bool write(const void*, size_t, const volatile bool* = nullptr) { return false; }
    explicit operator bool() const { return false; }
#endif
};

#if CONFIG_CELEROS_A2DP
struct Peer { char addr[18], name[48]; };
enum class Route { Speaker, Scanning, Connecting, Headphones, Disconnecting };
/** Consulta leve para a barra. Nao inicia o radio nem copia a lista do scan. */
Route route(Peer* active = nullptr);
/** Apenas o dono da saida pode descartar a fila e invalidar o escritor atual. */
void discardOutput();
struct State {
    const char* phase = "idle";
    const char* error = "";
    Peer active{};
    Peer peers[16]{};
    int count = 0;
};
/** Inicia uma unica vez fora da task da UI. Mesmo um callback perdido
 * no IDF nao pode travar o OS ou disparar uma segunda inicializacao. */
class Init {
public:
    explicit Init(bool (*start)()) : start_(start) {}
    bool run(bool wait = true);
    bool ready() const { return phase_ == Ready; }
private:
    enum Phase { Idle, Starting, Ready, Failed };
    std::atomic<Phase> phase_{Idle};
    bool (*start_)();
};
bool ensureHost();
void tick();
bool command(const char* op, const char* addr, State& out);
void formatAddress(char* out, const uint8_t* bda);
bool parseAddress(const char* str, uint8_t* bda);
#else
inline void discardOutput() {}
#endif
} // namespace BtAudio
