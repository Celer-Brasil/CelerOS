// Cofre de redes com NVS e cifra simulados. Protege contra perder a senha
// quando a cifra para de funcionar (CelerOS 1.21.0 no CYD). Comando de build:
// ver .github/workflows/build.yml.
#include <algorithm>
#include <cstdio>
#include <memory>
#include "CredCipher.h"
#include "NVS.h"
// Cada "boot" precisa de um cofre novo; em producao ele e singleton.
#define private public
#include "NetworkCredentialStore.h"
#undef private

static bool g_cipher = true;
namespace CredCipher {
bool init() { return true; }
bool encrypt(const char* p, char* out, size_t cap) {
    return g_cipher && (size_t)snprintf(out, cap, "x:%s", p) < cap;
}
bool decrypt(const char* h, char* out, size_t cap) {
    return g_cipher && h[0] == 'x' && (size_t)snprintf(out, cap, "%s", h + 2) < cap;
}
}  // namespace CredCipher

static int g_fail = 0;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "ERRO", what);
    if (!ok) g_fail++;
}
static std::unique_ptr<NetworkCredentialStore> boot(bool cipher) {
    g_cipher = cipher;
    std::unique_ptr<NetworkCredentialStore> s(new NetworkCredentialStore());
    s->init();
    return s;
}
static std::string pass(NetworkCredentialStore& s, const char* ssid) {
    KnownNetwork n;
    return s.getNetwork(ssid, n) == CommonErrorCodes::None ? n.password : "(ausente)";
}
static void seed() {
    NVS::data().clear();
    auto s = boot(true);
    s->saveNetwork(KnownNetwork("casa", "senha-casa"));
    s->saveNetwork(KnownNetwork("loja", "senha-loja"));
    s->saveNetwork(KnownNetwork("aberta", ""));
}

int main() {
    seed();
    check(pass(*boot(true), "casa") == "senha-casa", "a senha volta depois do boot");
    check(pass(*boot(true), "aberta").empty(), "rede aberta continua aberta");

    seed();
    boot(false)->setNetworkPriority("loja", 5);
    check(pass(*boot(true), "casa") == "senha-casa", "sem cifra, mudar a prioridade nao apaga a senha");
    check(pass(*boot(true), "loja") == "senha-loja", "idem para a rede alterada");

    seed();
    boot(false)->removeNetwork("casa");
    check(pass(*boot(true), "loja") == "senha-loja", "a senha acompanha a rede que mudou de indice");
    check(pass(*boot(true), "casa") == "(ausente)", "a rede removida nao volta");

    seed();
    check(boot(false)->saveNetwork(KnownNetwork("nova", "abc")) != CommonErrorCodes::None,
          "salvar sem cifra e recusado");
    check(pass(*boot(true), "casa") == "senha-casa", "a recusa nao apaga as outras");
    check(pass(*boot(true), "nova") != "", "a rede recusada nao aparece como aberta");

    seed();
    boot(false)->saveNetwork(KnownNetwork("casa", ""));
    check(pass(*boot(true), "casa").empty(), "o usuario ainda pode trocar para rede aberta");

    seed();
    boot(false)->clearAllNetworks();
    check(boot(true)->getNetworkCount() == 0, "esquecer tudo esquece as senhas guardadas");
    printf("%s\n", g_fail ? "FALHOU" : "netstore: tudo certo");
    return g_fail != 0;
}
