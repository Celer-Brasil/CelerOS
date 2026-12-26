#pragma once
#include <string>
#include <vector>

/** @brief Tokens por nome. So o transporte nativo recebe o segredo. */
namespace Keyring {
constexpr size_t MaxToken = 255;
constexpr size_t MaxUrl = 191;
struct Entry { std::string name, url; };
bool valid(const char* name, const char* url);
bool save(const char* name, const char* url, const char* token);
bool remove(const char* name);
bool clear();
std::vector<Entry> list();
bool has(const char* name);
/** @brief URL vazia identifica os provedores nativos, nunca um pedido Net. */
std::string read(const char* name, const char* url);
}
