#include "MemoryManager.h"
#if CONFIG_SPIRAM
#include "AppServices.h"
#include "Core/CelerKernel.h"
#include "../USBDevice/LogSink.h"
#include "esp_heap_caps.h"
#include <atomic>
#if CONFIG_CELEROS_UI
#include "../Display/Icon.h"
#endif

namespace MemoryManager {
namespace {
std::atomic<uint32_t> attempts{0}, recovered{0}, pauses{0};

Region readRegion(uint32_t caps) {
    multi_heap_info_t info;
    heap_caps_get_info(&info, caps | MALLOC_CAP_8BIT);
    return {info.total_free_bytes, info.largest_free_block};
}
}  // namespace

Region psram() { return readRegion(MALLOC_CAP_SPIRAM); }

Stats stats() {
    return {readRegion(MALLOC_CAP_INTERNAL), psram(), attempts.load(), recovered.load(), pauses.load()};
}

void reclaim(const char* operation, size_t bytes, unsigned alignment) {
    ++attempts;
    const Region before = psram();
#if CONFIG_CELEROS_UI
    // O dono do vidro esta fora de drawIcon. Nao liberar o quadro ou o canvas.
    Icon::releaseAll();
#endif
#if CONFIG_CELEROS_APP_SERVICES
    if (bytes <= heap_caps_get_total_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) &&
        psram().largest < bytes && AppServices::reclaim(bytes)) ++pauses;
#endif
    const Region after = psram();
    celer_log_printf("[mem] %s %s %s n=%u alin=%u psram livre/maior=%u/%u -> %u/%u\n",
                     CelerKernel::crashPkg(), operation, before.reason(bytes), (unsigned)bytes,
                     alignment, (unsigned)before.free, (unsigned)before.largest,
                     (unsigned)after.free, (unsigned)after.largest);
}

void result(bool success) {
    if (success) ++recovered;
    celer_log_printf("[mem] nova tentativa: %s\n", success ? "ok" : "recusada");
}
}  // namespace MemoryManager
#endif
