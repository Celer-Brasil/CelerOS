#pragma once
#include "CelerLink.h"
#include "sdkconfig.h"

/** Central TLS-PSK do CelerLink. Usado apenas pela tarefa do app. */
namespace linkwifi {
#if CONFIG_ESP_TLS_PSK_VERIFICATION
constexpr bool available = true;
bool open(const char* id, uint32_t ms);
bool active();
void close();
bool send(const void* data, size_t size);
bool poll(void* data, size_t cap, size_t* len);
void info(CelerLink::Info& st);
#else
constexpr bool available = false;
inline bool open(const char*, uint32_t) { return false; }
inline bool active() { return false; }
inline void close() {}
inline bool send(const void*, size_t) { return false; }
inline bool poll(void*, size_t, size_t*) { return false; }
inline void info(CelerLink::Info&) {}
#endif
}
