#ifndef APP_SERVICES_H
#define APP_SERVICES_H

#include <Arduino.h>
#include <string>
#include <vector>

/**
 * @file AppServices.h
 * @brief Host de SERVICOS em segundo plano de apps instalados (API 42).
 *
 * Um app declara `"service": "service.js"` no app.json; o host carrega esse
 * JS num heap Duktape COMPARTILHADO (uma thread por servico, global object
 * proprio) e o bombeia pelo servico "appsvc" da tabela CelerServices (ALWAYS:
 * celerLoop e present()). A superficie do servico e o subconjunto sem UI de
 * JsSvc.cpp; timers disparam no pump do host com orcamento de ms por giro.
 *
 * Politica de RAM: em placas SEM PSRAM o heap do svchost e SUSPENSO enquanto
 * um app esta em foreground (o app e dono da RAM) e volta quando ele sai; em
 * placas com PSRAM o servico segue vivo com app aberto. Fatal do heap (OOM
 * profundo) tem a mesma semantica do app: reinicio com o motivo no log.
 */

#if CONFIG_CELEROS_APP_SERVICES
#include "ServiceHealth.h"

namespace AppServices {

#if CONFIG_SPIRAM
/// Copia fixa para Ajustes. Nunca criar objetos JS sob o mutex do pump.
struct ServiceRow {
    char pkg[64], name[80];
    bool running, paused, protectedService, restartable;
    uint32_t idleMs;
};
bool readRow(unsigned index, ServiceRow& out);
bool setRunning(const char* pkg, bool enable);
bool reclaim(size_t request);
size_t arenaBytes();
#endif

struct SvcState {
    std::string pkg;
    std::string name;
    bool running = false;
    bool stopped = false;   // svc stop / erro (nao recarrega)
    bool suspended = false; // heap suspenso (sem PSRAM, app aberto)
    int restarts = 0;       // reinicios usados (system ganha 1)
    Activity activity;
    bool backingOff = false;
    uint32_t backoffRemainMs = 0; // quanto falta do backoff (0 = nao esta)
    char lastErr[80] = {0};       // motivo da ultima falha ("" = nenhuma)
};

struct Info {
    int found = 0;      // servicos declarados nos apps instalados
    int running = 0;    // threads vivas no svchost
    bool heapAlive = false;
    bool suspended = false;
    std::vector<SvcState> apps;  // detalhe por servico (svc list/info)
};

// Boot (celerSetup, depois do scan do launcher): descobre quem declara
// servico. O heap nasce LAZY no primeiro tick — nunca no caminho critico.
void init();

// Corpo do servico "appsvc" (ALWAYS): cria o heap na 1a vez, carrega
// servicos novos, drena os timers com orcamento de ms e aplica paradas.
void tick(bool inApp);

// Placas sem PSRAM: suspende (destroi o heap) antes de abrir app e tenta
// voltar quando ele sai. Com PSRAM sao no-op.
void suspendForApp();
void resumeAfterApp();

// shell svc <list|stop|start|setup> [pkg]
bool stopService(const std::string& pkg);   // para ate o proximo boot/start
bool startService(const std::string& pkg);  // (re)carrega agora
bool rerunSetup(const std::string& pkg);    // esquece o marcador do install.sh
Info info(bool detail = true);  // top so precisa dos totais

// O giro do host e o progresso do servico do relogio sao independentes.
uint32_t lastTickAgoMs();
bool clockServiceStale();
}  // namespace AppServices

#else  // !CONFIG_CELEROS_APP_SERVICES

namespace AppServices {
inline void init() {}
inline void tick(bool) {}
inline void suspendForApp() {}
inline void resumeAfterApp() {}
inline bool stopService(const std::string&) { return false; }
inline bool startService(const std::string&) { return false; }
inline bool rerunSetup(const std::string&) { return false; }
struct Info { int found = 0; int running = 0; bool heapAlive = false; bool suspended = false; };
inline Info info(bool = true) { return Info{}; }
inline uint32_t lastTickAgoMs() { return 0xFFFFFFFFu; }  // stale: watchdog nativo ativo
inline bool clockServiceStale() { return true; }
}  // namespace AppServices

#endif  // CONFIG_CELEROS_APP_SERVICES

#endif  // APP_SERVICES_H
