#include "DeviceStats.h"

// Coleta de uma foto (take) e instrumentacao viva (note*) do profiling do
// celerctl. No ESP32 cada atomico de 64 bits requer sincronizacao por
// software. Agrupa os contadores de cada quadro em uma secao critica curta,
// sem chamadas ao heap, ao relogio ou aos drivers. JS e servicos continuam
// independentes dos quadros.
//
// Nota: toJson fica inline no header (host-testavel); aqui so o que depende
// de ESP-IDF.

#include <atomic>
#include <cstdlib>
#include <cstring>

#include "esp_private/esp_clk.h"  // IDF 6: esp_clk.h publico saiu (mesmo uso do CelerCompat)
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "Core/CelerKernel.h"

namespace DeviceStats {

static_assert(kTaskNameLen >= configMAX_TASK_NAME_LEN,
              "kTaskNameLen acompanha configMAX_TASK_NAME_LEN (sdkconfig)");

// ---- instrumentacao (produtores) ----

static std::atomic<uint32_t> s_jsAlive{0};
static std::atomic<uint32_t> s_jsPeak{0};
static portMUX_TYPE s_frameMux = portMUX_INITIALIZER_UNLOCKED;
static uint64_t s_loopBusyUs, s_loopTotalUs;
static uint64_t s_uiFrames, s_uiPresents, s_uiFrameUs;
static uint32_t s_uiFrameUsMax;
static uint64_t s_kuiPresents, s_kuiComposeUs, s_kuiPushUs, s_kuiMaxUs;
static uint64_t s_kuiPartial, s_kuiPartComposeUs, s_kuiPartPushUs;
static std::atomic<uint32_t> s_svcTicks{0};
static std::atomic<uint32_t> s_svcOverruns{0};
static std::atomic<uint32_t> s_svcBusyMsMax{0};
static std::atomic<uint64_t> s_svcBusyMsSum{0};
static std::atomic<bool> s_memLow{false};
static std::atomic<bool> s_nativeActive{false};

void noteJsAlloc() {
    uint32_t n = s_jsAlive.fetch_add(1, std::memory_order_relaxed) + 1;
    uint32_t p = s_jsPeak.load(std::memory_order_relaxed);
    while (n > p && !s_jsPeak.compare_exchange_weak(p, n, std::memory_order_relaxed)) {
    }
}

void noteJsFree() {
    s_jsAlive.fetch_sub(1, std::memory_order_relaxed);
}

void noteLoopIter(uint32_t busyUs, uint32_t totalUs) {
    portENTER_CRITICAL(&s_frameMux);
    s_loopBusyUs += busyUs;
    s_loopTotalUs += totalUs;
    portEXIT_CRITICAL(&s_frameMux);
}

void notePresent(uint32_t us, bool pushedFrame) {
    portENTER_CRITICAL(&s_frameMux);
    ++s_uiPresents;
    s_uiFrameUs += us;
    if (us > s_uiFrameUsMax) s_uiFrameUsMax = us;
    if (pushedFrame) ++s_uiFrames;
    portEXIT_CRITICAL(&s_frameMux);
}

void noteKuiFrame(uint32_t composeUs, uint32_t pushUs, bool fullFrame) {
    const uint64_t total = (uint64_t)composeUs + pushUs;
    portENTER_CRITICAL(&s_frameMux);
    ++s_kuiPresents;
    s_kuiComposeUs += composeUs;
    s_kuiPushUs += pushUs;
    if (total > s_kuiMaxUs) s_kuiMaxUs = total;
    if (!fullFrame) {
        ++s_kuiPartial;
        s_kuiPartComposeUs += composeUs;
        s_kuiPartPushUs += pushUs;
    }
    portEXIT_CRITICAL(&s_frameMux);
}

void noteSvcTick(uint32_t busyMs, uint32_t budgetMs) {
    s_svcTicks.fetch_add(1, std::memory_order_relaxed);
    if (!busyMs) return;  // conta o giro, evita a soma atomica de zero em 64 bits
    s_svcBusyMsSum.fetch_add(busyMs, std::memory_order_relaxed);
    uint32_t m = s_svcBusyMsMax.load(std::memory_order_relaxed);
    while (busyMs > m && !s_svcBusyMsMax.compare_exchange_weak(m, busyMs, std::memory_order_relaxed)) {
    }
    if (budgetMs > 0 && busyMs > budgetMs) s_svcOverruns.fetch_add(1, std::memory_order_relaxed);
}

void noteNativeApp(bool active) {
    s_nativeActive.store(active, std::memory_order_relaxed);
}

void noteMemLevel(bool low) {
    s_memLow.store(low, std::memory_order_relaxed);
}

// ---- coleta (consumidores: handleStats do HostLink, top do shell) ----

static char stateChar(eTaskState s) {
    switch (s) {
        case eRunning: return 'R';
        case eReady: return 'r';
        case eBlocked: return 'B';
        case eSuspended: return 'S';
        case eDeleted: return 'D';
        default: return '?';
    }
}

bool take(Snapshot& out) {
    memset(&out, 0, sizeof(out));

    out.uptimeUs = (uint64_t)esp_timer_get_time();
    out.cpuFreqMHz = (uint32_t)(esp_clk_cpu_freq() / 1000000);

    // mesmo recorte do "free" do shell (o "heap" geral inclui a PSRAM)
    multi_heap_info_t mi;
    heap_caps_get_info(&mi, MALLOC_CAP_8BIT);
    out.heapFree = (uint32_t)mi.total_free_bytes;
    out.heapMin = (uint32_t)mi.minimum_free_bytes;
    out.heapLargest = (uint32_t)mi.largest_free_block;

    heap_caps_get_info(&mi, MALLOC_CAP_INTERNAL);
    out.intFree = (uint32_t)mi.total_free_bytes;
    out.intMin = (uint32_t)mi.minimum_free_bytes;
    out.intLargest = (uint32_t)mi.largest_free_block;
    out.memLow = s_memLow.load(std::memory_order_relaxed);
    heap_caps_get_info(&mi, MALLOC_CAP_SPIRAM);  // sem PSRAM: zeros
    out.psramFree = (uint32_t)mi.total_free_bytes;
    // IDF 6 tirou o campo total_bytes do multi_heap_info_t
    out.psramTotal = (uint32_t)(mi.total_free_bytes + mi.total_allocated_bytes);
    out.psramMin = (uint32_t)mi.minimum_free_bytes;
    out.psramLargest = (uint32_t)mi.largest_free_block;

    // app JS: mesmas contas do appLaunchFreeHeap para o delta fazer sentido
    out.jsActive = CelerKernel::ctx != nullptr;
    out.nativeActive = s_nativeActive.load(std::memory_order_relaxed);
    out.jsLaunchFree = (uint32_t)CelerKernel::appLaunchFreeHeap;
    out.jsNowFree = out.heapFree + (uint32_t)heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT);
    out.jsAllocs = s_jsAlive.load(std::memory_order_relaxed);
    out.jsAllocsPeak = s_jsPeak.load(std::memory_order_relaxed);

    portENTER_CRITICAL(&s_frameMux);
    out.loopBusyUs = s_loopBusyUs;
    out.loopTotalUs = s_loopTotalUs;
    out.uiFrames = s_uiFrames;
    out.uiPresents = s_uiPresents;
    out.uiFrameUs = s_uiFrameUs;
    out.uiFrameUsMax = s_uiFrameUsMax;
    out.kuiPresents = s_kuiPresents;
    out.kuiComposeUs = s_kuiComposeUs;
    out.kuiPushUs = s_kuiPushUs;
    out.kuiMaxUs = s_kuiMaxUs;
    out.kuiPartial = s_kuiPartial;
    out.kuiPartComposeUs = s_kuiPartComposeUs;
    out.kuiPartPushUs = s_kuiPartPushUs;
    portEXIT_CRITICAL(&s_frameMux);
    out.kuiFull = out.kuiPresents - out.kuiPartial;

    out.svcTicks = s_svcTicks.load(std::memory_order_relaxed);
    out.svcOverruns = s_svcOverruns.load(std::memory_order_relaxed);
    out.svcBusyMsMax = s_svcBusyMsMax.load(std::memory_order_relaxed);
    out.svcBusyMsSum = s_svcBusyMsSum.load(std::memory_order_relaxed);

    // tasks: tabela so durante a coleta (mesma economia de RAM do ps do shell)
    UBaseType_t want = uxTaskGetNumberOfTasks();
    if (want == 0) return true;
    TaskStatus_t* sts = (TaskStatus_t*)malloc(want * sizeof(TaskStatus_t));
    if (sts == nullptr) {
        out.truncated = true;  // heap e UI ainda sao uteis sob pressao
        return true;
    }
    // configRUN_TIME_COUNTER_TYPE (U64 no nosso sdkconfig; local para nao
    // quebrar de vez num sdkconfig stale ainda em U32)
    configRUN_TIME_COUNTER_TYPE totalRt = 0;
    UBaseType_t got = uxTaskGetSystemState(sts, want, &totalRt);
    if (!got) out.truncated = true;  // uma task pode ter nascido entre as consultas
    out.totalRunTimeUs = (uint64_t)totalRt;
    for (UBaseType_t i = 0; i < got; i++) {
        if (out.taskCount >= kMaxTasks) {
            out.truncated = true;
            break;
        }
        TaskInfo& t = out.tasks[out.taskCount++];
        t.id = (uint32_t)sts[i].xTaskNumber;
        strncpy(t.name, sts[i].pcTaskName, kTaskNameLen);
        t.name[kTaskNameLen] = '\0';
        t.state = stateChar(sts[i].eCurrentState);  // IDF 6: eTaskState -> eCurrentState
        t.prio = (uint8_t)sts[i].uxCurrentPriority;
        t.stackFree = (uint32_t)sts[i].usStackHighWaterMark;  // bytes no IDF
        t.runTimeUs = (uint64_t)sts[i].ulRunTimeCounter;
    }
    free(sts);
    return true;
}

}  // namespace DeviceStats
