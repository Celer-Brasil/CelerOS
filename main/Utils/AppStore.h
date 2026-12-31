#pragma once

/**
 * @file AppStore.h
 * @brief Onde vivem os valores do Storage dos apps: NVS e, sem folga nela, arquivo.
 *
 * A NVS (20 KB) guarda tambem WiFi, permissoes concedidas e ajustes. O valor
 * que nao cabe sem invadir a folga do sistema vai para
 * /local/storage/<namespace>/<chave em hex>, invisivel aos apps comuns
 * (JsFsJail.h). Havendo arquivo, ele vale mais que a copia da NVS.
 */

#include <cstddef>
#include <string>

namespace AppStore {

// Entradas de 32 B que os apps nunca ocupam na NVS
constexpr size_t kReserveEntries = 128;

// Buffer do malloc (quem chama libera), com '\0' extra; nullptr = ausente
char* get(const std::string& ns, const char* key, size_t* len);
// Valor vazio remove a chave
bool put(const std::string& ns, const char* key, const void* data, size_t len);
bool clear(const std::string& ns);

// Move dados de apps da NVS para arquivo ate a folga do sistema voltar.
// Devolve true se a folga existe ao final.
bool makeRoom();

}  // namespace AppStore
