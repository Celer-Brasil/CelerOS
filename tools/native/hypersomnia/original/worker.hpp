#pragma once
#include "freertos/idf_additions.h"
#include "../../common/celer_io.h"
#include "gait_protocol.hpp"

extern "C" unsigned hyper_call(void *, int, void *);
struct HyperIO {
    CelerIO io;
    uint32_t tag;
    decltype(&hyper_call) call;
};

// Uma sessao por modulo. No modo paralelo, 3 inicia o passo 2 e 4 recolhe a resposta.
namespace hyper_worker {
static struct {
    TaskHandle_t task;
    SemaphoreHandle_t done;
    void *token, *arg;
    int cmd;
    unsigned result;
    bool pending;
} job;
static void run(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const bool exit = job.cmd == -1;
        job.result = hyper_call(job.token, job.cmd, job.arg);
        xSemaphoreGive(job.done);
        if (exit)
            vTaskDeleteWithCaps(nullptr);
    }
}
static unsigned call(void *token, int cmd, void *arg) {
    if (!token || (job.token && job.token != token))
        return 0;
    if ((cmd == 6 || cmd == gait::Query || cmd == feed::Query || cmd == spectate::Query ||
         cmd == practice::Query || cmd == belt::Query || cmd == recall::Query || cmd == aquarium::Query ||
         cmd == sparks::Query || cmd == muzzle::Query) &&
        !job.task)
        return hyper_call(token, cmd, nullptr);
    const bool dispatch = cmd == 3 || cmd == gait::Dispatch || cmd == feed::Dispatch ||
                          cmd == spectate::Dispatch || cmd == belt::Dispatch || cmd == aquarium::Dispatch ||
                          cmd == sparks::Dispatch || cmd == muzzle::Dispatch;
    if (job.pending) {
        if (cmd != 4 && cmd != -1)
            return 0;
        xSemaphoreTake(job.done, portMAX_DELAY);
        job.pending = false;
        if (cmd == 4)
            return job.result;
    } else if (cmd == 4 || (dispatch && !arg)) {
        return 0;
    }
    if (!job.task) {
        if ((cmd != 1 && cmd != aquarium::Open) || !arg)
            return 0;
        constexpr unsigned caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
        if (heap_caps_get_free_size(caps) < 1900 * 1024 ||
            heap_caps_get_largest_free_block(caps) < 640 * 1024)
            return 0;
        job.done = xSemaphoreCreateBinary();
        if (!job.done)
            return 0;
        // O app pode entrar em qualquer um dos dois nucleos. Use o mesmo
        // criterio do forkFrame para o video so auxiliar apos a simulacao.
        const BaseType_t core = portNUM_PROCESSORS > 1 ? 1 - xPortGetCoreID() : 0;
        if (xTaskCreatePinnedToCoreWithCaps(run, "hyper", 96 * 1024, nullptr, 3, &job.task,
                                            core, caps) != pdPASS) {
            vSemaphoreDelete(job.done);
            job = {};
            return 0;
        }
        job.token = token;
    }
    job.pending = dispatch;
    job.cmd = job.pending ? cmd - 1 : cmd;
    job.arg = arg;
    xTaskNotifyGive(job.task);
    if (job.pending)
        return 1;
    xSemaphoreTake(job.done, portMAX_DELAY);
    unsigned result = job.result;
    if (cmd == -1) {
        vSemaphoreDelete(job.done);
        job = {};
    }
    return result;
}
} // namespace hyper_worker
