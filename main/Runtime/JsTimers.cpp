#include "JSBindings.h"
#include "JsInternal.h"
#include "TimerDeadline.h"
#include <Arduino.h>
#include "esp_task_wdt.h"

// =====================================================
// Timers JS (API 12): setTimeout/setInterval/clearTimeout/clearInterval
// =====================================================
//
// Sem event loop dedicado, os timers cooperam com o app: disparam no
// present() — que roda no comeco de System.delay, System.getTouch e de
// toda chamada bloqueante. Um app em loop apertado SEM ceder (sem
// delay/getTouch) nao ve os timers dispararem (e ja derruba o WDT sozinho).
//
// Erro no callback PROPAGA para o frame do app (mesma politica de erro de
// qualquer binding): o app morre com a tela de erro e a stack do callback.
// O present() e sempre a 1a linha dos bindings que o chamam, então o
// longjmp nao atravessa recurso C alocado (convencao do runtime).
//
// Estado: tabela C fixa (app: 8 slots; servicos: 16, um pool para ate 12
// donos: com 8 o ultimo servico recebia id 0 e nascia morto) + referencias das funcoes num array do
// heap stash "_tmr" (morre com o heap do app — nada atravessa apps).
//
// API 42: o host virou instancia (TimerHost) com DUAS vivas — a do app
// (como sempre) e a dos servicos em segundo plano (AppServices). Cada slot
// guarda o proprio duk_context: no svchost, um unico pool de timers atende
// todas as threads (uma por servico). O binding (js_setTimeout...) roda no
// host CORRENTE (s_cur), trocado pelo dispatch do svchost.

namespace {

struct TimerSlot {
    duk_context* ctx = nullptr;  // thread dona do callback (app = o heap do app)
    uint32_t period = 0;     // 0 = timeout, interval tem piso de 10 ms
    uint32_t nextFire = 0;   // ms()
    int id = 0;              // handle unico do app (>= 1); slot reusado ganha id novo
};

constexpr int kAppSlots = 8;   // contrato da API (setTimeout devolve 0 sem vaga)
constexpr int kSvcSlots = 16;
using SlotMask = uint16_t;     // um bit por slot
TimerSlot s_appSlots[kAppSlots];
TimerSlot s_svcSlots[kSvcSlots];

struct TimerHost {
    TimerSlot* const slots;
    const int count;
    TimerHost(TimerSlot* s, int n) : slots(s), count(n) {}
    SlotMask active = 0;  // um bit por slot ocupado
    SlotMask served = 0;  // slots dos servicos ja atendidos na rodada
    bool inTick = false;   // callback chamou present(): adia o proximo disparo
    SlotMask first = 0;    // bit do menor prazo futuro, 0 se desconhecido
    int nextId = 0;
    // svchost (API 42): identidade do DONO do slot durante o dispatch e o
    // destino do erro de callback (o ofensor para; o aparelho e os outros
    // servicos seguem). Nulos no host do app: erro propaga como sempre.
    void (*slotBegin)(duk_context* tctx) = nullptr;  // troca a identidade
    void (*slotEnd)(duk_context* tctx) = nullptr;    // restaura (+ Service.stop)
    void (*slotCrash)(duk_context* tctx, const char* err) = nullptr;  // consome
};

TimerHost s_appHost{s_appSlots, kAppSlots};   // o app em foreground (present())
TimerHost s_svcHost{s_svcSlots, kSvcSlots};   // servicos em segundo plano (AppServices::tick)
TimerHost* s_cur = &s_appHost;  // host que os bindings js_setTimeout... enxergam
// Profundidade do host de servicos: o dispatch roda DENTRO do present (o
// appsvc e ALWAYS), e um binding de servico que chama present de novo (FS
// copyFile/listDir...) dispara outro drainTimers aninhado. Sem a pilha, o
// "false" do drain INTERNO devolvia s_cur ao host do APP e um setTimeout
// depois do present caia na fileira errada (stash do servico, slot do app —
// o timer virava do app e a referencia ficava presa no heap do svchost).
int s_svcDepth = 0;

void timerHostReset(TimerHost& h) {
    for (int i = 0; i < h.count; ++i) h.slots[i] = TimerSlot{};
    h.active = 0;
    h.first = 0;
    h.served = 0;
    h.nextId = 0;
    h.inTick = false;
    // As referencias vivem no heap stash: morrem com o heap.
}

// Entre dois disparos basta conferir um prazo. So memoriza o primeiro
// se TODOS estao no futuro. Antes de qualquer callback (inclusive se ele
// falhar ou trocar slots) a dica ja esta zerada.
bool timersWaiting(TimerHost& h, uint32_t now) {
    if (h.first) {
        if ((int32_t)(now - h.slots[__builtin_ctz(h.first)].nextFire) < 0) return true;
        h.first = 0;
        return false;
    }
    int32_t nearest = INT32_MIN;
    SlotMask first = 0;
    for (unsigned bits = h.active; bits; bits &= bits - 1) {
        const int i = __builtin_ctz(bits);
        const int32_t late = (int32_t)(now - h.slots[i].nextFire);
        if (late >= 0) return false;
        if (late > nearest) {
            nearest = late;
            first = 1u << i;
        }
    }
    h.first = first;
    return true;
}

// Um callback por dono antes de repetir. Entre donos na mesma condicao,
// ganha o prazo mais atrasado. A rodada sobrevive ao fim da fatia de 8 ms.
// Apenas bits entre giros: nenhuma referencia a uma thread ja encerrada.
int nextServiceTimer(TimerHost& h, SlotMask pending, uint32_t now) {
    int best = -1;
    int32_t oldest = -1;
    bool bestServed = true;
    // Visita so os bits ativos, do menor para o maior. ctz nunca recebe 0.
    for (unsigned bits = pending; bits; bits &= bits - 1) {
        const int i = __builtin_ctz(bits);
        const int32_t late = (int32_t)(now - h.slots[i].nextFire);
        if (late < 0) continue;
        const bool served = h.served & (1u << i);
        if ((!served && bestServed) || (served == bestServed && late > oldest)) {
            best = i;
            oldest = late;
            bestServed = served;
        }
    }
    if (best < 0) return -1;
    const auto* owner = h.slots[best].ctx;
    unsigned served = (bestServed ? 0 : h.served) | (1u << best);
    for (unsigned bits = h.active & ~served; bits; bits &= bits - 1) {
        const int i = __builtin_ctz(bits);
        if (h.slots[i].ctx == owner) served |= bits & -bits;  // bit de i
    }
    h.served = served;
    return best;
}

// Ajusta a base do array "_tmr" no heap stash (cria se 1a vez). Pilha: +1
// (o array fica no topo).
void timerStashArray(duk_context* ctx) {
    duk_push_heap_stash(ctx);
    duk_get_prop_string(ctx, -1, "_tmr");
    if (duk_is_array(ctx, -1)) {
        duk_remove(ctx, -2);  // tira o stash, fica o array
        return;
    }
    duk_pop(ctx);
    duk_push_array(ctx);
    for (int i = 0; i < s_cur->count; i++) {
        duk_push_undefined(ctx);
        duk_put_prop_index(ctx, -2, i);
    }
    duk_put_prop_string(ctx, -2, "_tmr");
    duk_pop(ctx);              // stash
    duk_push_heap_stash(ctx);
    duk_get_prop_string(ctx, -1, "_tmr");
    duk_remove(ctx, -2);
}

}  // namespace

namespace JSBindingsTimers {
void setHost(TimerHost* h) { s_cur = h; }
}

// Chamado pelo present() (host do app) e pelo dispatch do svchost (host dos
// servicos). Pode lancar (erro do callback propagando).
void JSBindings::timersTick(duk_context* ctx, uint32_t startMs, uint32_t budgetMs) {
    TimerHost& h = *s_cur;
    if (ctx == nullptr || h.active == 0 || h.inTick) return;
    uint32_t now = millis();
    if (timersWaiting(h, now)) return;
    SlotMask pending = h.active;
    for (int step = 0; step < h.count; ++step) {
        int i = step;  // foreground preserva a ordem de registro por slot
        if (budgetMs) {
            if (now - startMs >= budgetMs) return;
            pending &= h.active;
            if (!pending) return;
            i = nextServiceTimer(h, pending, now);
            if (i < 0) return;
            pending &= ~(1u << i);
        } else {
            // Rele a mascara depois de cada callback: ele pode criar ou
            // cancelar um timer mais adiante. Pare no ultimo slot vivo.
            if (!(h.active & (1u << i))) {
                if (!(h.active >> i)) return;
                continue;
            }
            if ((int32_t)(now - h.slots[i].nextFire) < 0) continue;
        }
        TimerSlot& t = h.slots[i];
        duk_context* tctx = t.ctx != nullptr ? t.ctx : ctx;

        // Agenda ANTES de disparar: um interval que demora mais que o
        // periodo nao dispara em rajada (pula os atrasados)
        if (t.period) {
            const uint32_t late = now - t.nextFire;
            t.nextFire = late < t.period ? t.nextFire + t.period
                                         : now + (t.period - late % t.period);
        } else {
            h.active &= ~(1u << i);
        }

        timerStashArray(tctx);
        duk_get_prop_index(tctx, -1, i);
        duk_require_callable(tctx, -1);  // slot valido sempre tem callable
        // remove a referencia de one-shot JA disparado / de quem cancelou
        if (!t.period) {
            duk_push_undefined(tctx);
            duk_put_prop_index(tctx, -3, i);
        }
        duk_remove(tctx, -2);  // tira o array; fn no topo

        if (h.slotBegin != nullptr) h.slotBegin(tctx);
        h.inTick = true;
        esp_task_wdt_reset();  // callback pode desenhar bastante
        duk_int_t rc = duk_pcall(tctx, 0);
        h.inTick = false;
        if (rc != DUK_EXEC_SUCCESS) {
            if (h.slotCrash != nullptr) {
                // svchost: o erro e CONSUMIDO aqui (sem frame protegido no
                // pump, o duk_throw ia ao fatal handler = reboot/boot loop).
                // O dono para (noteCrash + timersClearCtx). O hook e DONO da
                // pilha do erro: svcSlotCrash copia a string e faz o pop dele
                // proprio — um pop extra aqui descia ABAIXO da base da thread.
                h.slotCrash(tctx, duk_safe_to_string(tctx, -1));
                now = millis();
                continue;
            }
            duk_throw(tctx);  // erro do callback vira erro do app (nao retorna)
        }
        // O retorno do callback (undefined quase sempre) ficaria no value
        // stack a cada disparo: no svchost com setInterval de 20 ms sao ~50
        // slots/s ate o fatal "cannot push beyond allocated stack" (~11 s).
        duk_pop(tctx);
        // Service.stop() pode remover a ultima raiz da thread em slotEnd.
        // O hook de erro tambem encerra o dispatch e consome a propria pilha.
        if (h.slotEnd != nullptr) h.slotEnd(tctx);
        now = millis();
    }
}

static duk_ret_t timerStart(duk_context *ctx, bool repeat) {
    duk_require_callable(ctx, 0);
    duk_uint_t ms = duk_require_uint(ctx, 1);
    TimerHost& h = *s_cur;

    int slot = -1;
    for (int i = 0; i < h.count; i++)
        if (!(h.active & (1u << i))) { slot = i; break; }
    if (slot < 0) { duk_push_int(ctx, 0); return 1; }  // sem slot

    timerStashArray(ctx);
    duk_dup(ctx, 0);
    duk_put_prop_index(ctx, -2, slot);
    duk_pop(ctx);  // array

    TimerSlot& t = h.slots[slot];
    t.ctx = ctx;
    // piso de 10ms (dispara no proximo present()); teto de 2^31-1 ms: acima
    // disso millis()+period dava a volta e o timeout de "49 dias" disparava
    // na hora (a comparacao e por diferenca assinada)
    if (ms < 10) ms = 10;
    if (ms > 0x7FFFFFFFu) ms = 0x7FFFFFFFu;
    t.period = repeat ? ms : 0;
    t.nextFire = millis() + ms;
    // id monotonico por app (nunca o slot): o id de um timeout que ja
    // disparou nao pode cancelar o timer novo que reusou o mesmo slot
    // Ao dar a volta, um interval antigo ainda pode guardar o proximo id.
    bool inUse;
    do {
        h.nextId = h.nextId == INT32_MAX ? 1 : h.nextId + 1;
        inUse = false;
        for (int i = 0; i < h.count; ++i) {
            if ((h.active & (1u << i)) && h.slots[i].id == h.nextId) inUse = true;
        }
    } while (inUse);
    h.served &= ~(1u << slot);  // nao herda a prioridade do dono anterior
    h.first = 0;
    h.active |= 1u << slot;
    t.id = h.nextId;
    duk_push_int(ctx, t.id);  // >= 1 (0 = falha: sem slot)
    return 1;
}

duk_ret_t JSBindings::js_setTimeout(duk_context *ctx) {
    return timerStart(ctx, false);
}

duk_ret_t JSBindings::js_setInterval(duk_context *ctx) {
    return timerStart(ctx, true);
}

// clearTimeout e clearInterval sao o mesmo corretor: id 0/ausente nao faz nada
static duk_ret_t timerClear(duk_context *ctx) {
    TimerHost& h = *s_cur;
    // id = handle opaco do setTimeout/setInterval: procura o slot VIVO com
    // esse id (id de timer ja disparado/cancelado nao acha nada)
    int id = duk_is_number(ctx, 0) ? duk_require_int(ctx, 0) : 0;
    if (id < 1) return 0;
    for (int i = 0; i < h.count; i++) {
        if (!(h.active & (1u << i)) || h.slots[i].id != id) continue;
        // ids sao POR HOST (no svchost o nextId e unico): um servico nao pode
        // cancelar o timer de OUTRO — slot de outro ctx fica de fora
        if (h.slots[i].ctx != nullptr && h.slots[i].ctx != ctx) continue;
        duk_context* tctx = h.slots[i].ctx != nullptr ? h.slots[i].ctx : ctx;
        h.first = 0;
        h.active &= ~(1u << i);
        timerStashArray(tctx);
        duk_push_undefined(tctx);
        duk_put_prop_index(tctx, -2, i);
        duk_pop(tctx);  // array
        break;
    }
    return 0;
}

duk_ret_t JSBindings::js_clearTimeout(duk_context *ctx) { return timerClear(ctx); }
duk_ret_t JSBindings::js_clearInterval(duk_context *ctx) { return timerClear(ctx); }

// Reset por app (chamado no init da fachada)
void JSBindings::timersResetAll() {
    timerHostReset(s_appHost);
    s_svcDepth = 0;  // nenhum dispatch de servico atravessa o init
    JSBindingsTimers::setHost(&s_appHost);
}

int JSBindings::timersSvcDelayMs(int limit) {
    if (!s_svcHost.active) return limit;
    const SlotMask mask = s_svcHost.first ? s_svcHost.first : s_svcHost.active;
    return celer::timerDelayMs(s_svcHost.slots, mask, millis(), limit);
}

// Host do svchost (API 42): zera slots e troca o corrente durante o dispatch
void JSBindings::timersResetSvc() { timerHostReset(s_svcHost); }
void JSBindings::timersUseSvcHost(bool svc) {
    // Profundidade: o dispatch de servico pode aninhar (binding de servico
    // chama present -> outro drainTimers). So o "false" do nivel 0 devolve o
    // host do app; o interno preserva o host de servicos para os bindings
    // que rodarem depois do present aninhado.
    if (svc) {
        if (s_svcDepth++ == 0) JSBindingsTimers::setHost(&s_svcHost);
    } else if (s_svcDepth > 0) {
        if (--s_svcDepth == 0) JSBindingsTimers::setHost(&s_appHost);
    }
}

// Hooks do dispatch do svchost: identidade do dono do slot (svcIdentity/
// Restore, feitos no AppServices) e o consumo do erro de callback. Uma vez
// na vida do processo (o reset de slots nao os toca).
void JSBindings::timersSvcHooks(void (*begin)(duk_context*), void (*end)(duk_context*),
                               void (*crash)(duk_context*, const char*)) {
    s_svcHost.slotBegin = begin;
    s_svcHost.slotEnd = end;
    s_svcHost.slotCrash = crash;
}

// Um servico parou/crashou: os timers DELE morrem (um interval repetindo
// dispararia no GC do stash ou em thread morta). No host do app (ctx ==
// nullptr) nao faz nada: os timers do app morrem com o heap dele.
void JSBindings::timersClearCtx(duk_context* ctx) {
    if (ctx == nullptr) return;
    TimerHost& h = s_svcHost;
    for (int i = 0; i < h.count; i++) {
        if (!(h.active & (1u << i)) || h.slots[i].ctx != ctx) continue;
        h.first = 0;
        h.active &= ~(1u << i);
        h.slots[i] = TimerSlot{};
        duk_push_heap_stash(ctx);
        duk_get_prop_string(ctx, -1, "_tmr");
        if (duk_is_array(ctx, -1)) {
            duk_push_undefined(ctx);
            duk_put_prop_index(ctx, -2, i);
        }
        duk_pop_2(ctx);
    }
}

// O heap do app vai morrer (duk_destroy_heap): solta a referencia pendente.
// Sobra de app morto no s_jsCtx fazia o present() de um servico (otaCheck,
// installZip...) bombear os timers do heap DESTRUIDO (UAF).
void JSBindings::heapDetaching() { s_jsCtx = nullptr; }
