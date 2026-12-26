#ifndef LAUNCHER_UI_H
#define LAUNCHER_UI_H

#include "../Boards/Board.h"
#include <Arduino.h>
#include <string>
#include <vector>
#include <atomic>
#include <cstdint>

class LauncherUI {
public:
    static void init(CelerDisplay *tft);
    static void requestRescan();
    // Pedido de abrir app vindo de outra task (shell "run"): consumido pelo
    // LauncherScreen no loop da UI. Aceita caminho da pasta/arquivo ou nome.
    static void requestLaunch(const std::string& pathOrName);
    static bool takeLaunchRequest(std::string& out);
    // Pedido de encerrar o app em execucao (shell "exit" / dev loop do SDK):
    // consumido pelos pontos de espera do runtime JS (delay/getTouch/keypadPoll)
    // via throwAppExit — mesma saida limpa do X da topbar.
    static void requestAppExit();
    static bool consumeAppExitRequest();
    // Descarta um pedido de saida feito SEM app em execucao (o "exit" que o
    // celerctl manda antes do "run"): o app que o run abre nao pode morrer
    // no primeiro delay por ele.
    static void dropIdleExitRequest();
    static bool appRunning();  // um app JS esta em execucao agora
    static int findEntry(const std::string& pathOrName);  // -1 se nao achar
    static void scanLocalApps();
    // Abre sozinho apos o boot o app cujo pacote/caminho esta em
    // /local/autostart.txt (ex.: a cara do cao robotico). Sem o arquivo,
    // nada acontece. O launcher continua acessivel pelo voltar do topbar.
    static void applyAutostart();
    // Casa da placa: /local/autostart.txt > profile.homeApp ("" = nenhuma).
    static std::string homeTarget();
    // Pede o lancamento da casa; false = sem casa ou app ausente.
    static bool launchHome();
    // Chamar no loop da UI: launcher ocioso por home_idle_s (NVS, padrao
    // 30 s; 0 desliga) volta para a casa. No-op sem profile.homeApp.
    static void idleHomeTick();
    static std::atomic_bool needsRescan;
    // svchost (API 42): apps mudaram (install/remocao/rescan) — o
    // AppServices::tick redescobre quem declara "service" no proximo giro
    static bool svcDirty;

    // Acesso para o LauncherScreen (Kui) e telas novas. Telas de sistema
    // convertidas em JS (Settings, App Store...) sao apps normais com
    // "system": true no app.json — ordenados a frente do grid.
    static int appEntryCount();
    static const std::string& appEntryPath(int i);
    static const std::string& appEntryName(int i);
#if CONFIG_CELEROS_UI
    static const std::string& appEntryIcon(int i);   // nome em /local/icons ("" = tile)
#endif
    static bool appEntryIsSystem(int i);
    static bool appEntryTopbar(int i);
    static bool appEntryIsFolder(int i);
    static bool appEntryMayHaveService(int i);
    static uint32_t appEntryPerms(int i);      // DECLARADAS no app.json
    static const std::string& appEntryPkg(int i);
    // Consentimento (AppGrants): declaradas que o usuario ainda nao
    // concedeu (0 = pode abrir direto) e a concessao das declaradas
    static uint32_t appEntryMissingPerms(int i);
    // O shell roda em outra task. Uma copia por vez, sem indices ou
    // referencias ao vetor que o proximo scan vai destruir.
    struct AppInfo {
        std::string path, name, pkg;
        bool isSystem = false, isFolder = true;
        uint32_t missing = 0;
    };
    static bool copyEntry(AppInfo& out, int index, const std::string* target = nullptr);
    static bool grantDeclared(const AppInfo& app, uint32_t shown = 0);
    // Desinstalacao completa: pasta/arquivo + Storage (NVS) + appData +
    // concessao. true = o app saiu do disco.
    static bool uninstallEntry(int i);
    static void launchApp(int index);          // executa app (sincrono)
    // F3 (CELEROS_APP_TASK): inicia na task propria; false = use launchApp
    static bool launchAppAsync(int index);
    static int gridCols();
    static int gridRows();
    static int gridTotalEntries();
    static int gridTotalPages();

private:
    static void gcSharedModules();
    struct AppEntry;  // definido abaixo; gateEntry usa a referencia
    static CelerDisplay *tftInstance;
    static void runApp(CelerDisplay *tft, const std::string& path, bool isFolder, bool topbarFixed,
                       const std::string& appPkg, uint32_t perms,
                       const std::string& entryMain, int appApi,
                       const std::string& appVersion);
    static void resolveApp(const std::string& path, bool isFolder,
                           const std::string& entryMain,
                           std::string& filePath, std::string& title);
    // Contrato do runtime (API 56): recusa app com "api" ilegivel ou maior
    // que o firmware, com tela de aviso nativa. false = nao lancar.
    static bool gateEntry(const AppEntry& e);

    // Um registro por app do grid (eram 9 arrays paralelos de 50 posicoes:
    // ~5,4KB de RAM interna fixos, cheios ou nao — a lista tem o tamanho
    // dos apps instalados)
    struct AppEntry {
        std::string path;   // pasta do app ou .js avulso
        std::string name;   // nome exibido (app.json ou arquivo)
        std::string pkg;    // packageName do app.json (dedup)
#if CONFIG_CELEROS_UI
        std::string icon;   // icone ("" = sem)
#endif
        uint32_t perms;     // capabilities declaradas (F4)
        int order;          // "order" do app.json (sistema primeiro)
        bool isFolder;      // pasta com app.json (false = .js legado)
        bool isSystem;      // "system": true (e concedido)
        bool topbar;        // "topbar": true (faixa fixa; ausente = retratil)
        bool mayHaveService; // pista do scan para evitar segunda leitura de app.json
        // Contrato do runtime (API 56), lido do app.json no scan:
        std::string mainFile;  // "main" (default main.js; validado)
        std::string version;   // "version" (App.info().version)
        int api;               // "api" declarada (0 = ausente)
        bool apiInvalid;       // "api" presente e ilegivel/fora de 1..999
    };
    static std::vector<AppEntry> apps;
    static int appCount;

    static int totalEntries();    // somente entradas visiveis no launcher
    static int cols();
    static int rows();
    static int cellsPerPage();
    static int totalPages();
};

#endif // LAUNCHER_UI_H
