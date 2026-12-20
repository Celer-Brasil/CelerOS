// Servicos do sistema para o perfil sem janela e sem rede.
#include "augs/misc/date_time.h"
#include "augs/log_direct.h"
#include <cstdio>
#include <ctime>
#include <cstdlib>
#ifdef __riscv
extern "C" void esp_fill_random(void *, size_t);
#endif
void yojimbo_random_bytes(uint8_t *data, int bytes) {
#ifdef __riscv
    esp_fill_random(data, bytes);
#else
    for (int i = 0; i < bytes; ++i)
        data[i] = std::rand() % 256;
#endif
}
std::string augs::date_time::get_utc_timestamp_iso8601() {
    char buffer[32]{};
    time_t t = std::time(nullptr);
    struct tm stamp{};
    gmtime_r(&t, &stamp);
    strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &stamp);
    return buffer;
}
std::string demangle(const char *name) { return name; }
void LOG_NOFORMAT(const std::string &text) { std::printf("[Hypersomnia] %s\n", text.c_str()); }
