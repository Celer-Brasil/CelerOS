#include "LauncherUI.h"
#include <algorithm>
#include <atomic>
#include <new>
#include "../Utils/AppPerms.h"  // parsePermissions/PERM_* (testavel no host)
#include "../Utils/AppManifest.h"  // api/main/version do app.json (API 56)
#include "../Utils/I18n.h"
#include "../Utils/AppGrants.h"
#include "../USBDevice/LogSink.h"
#include "../Runtime/JSBindings.h"
#include "../Kernel/AppRunner.h"
#include "../Kernel/AppServices.h"
#include "../Kernel/Core/CelerKernel.h"
#include "../Kernel/BootGuard.h"
#include "../FileSystem/FileSystem.h"
#include "../Display/Layout.h"
#include "../Display/Theme.h"
#include "../UI/Kui.h"
#include "../Display/Icon.h"
#include "../Boards/Board.h"
#include "../Utils/StrUtils.h"
#include "../Utils/CelerSettings.h"
#include "../Utils/Settings.h"
#include "../Display/Backlight.h"
#include "../Kernel/Alarms.h"

CelerDisplay *LauncherUI::tftInstance = nullptr;
std::vector<LauncherUI::AppEntry> LauncherUI::apps;
int LauncherUI::appCount = 0;
static int s_gridCount = 0;
bool LauncherUI::needsRescan = true;
bool LauncherUI::svcDirty = true;  // consumido no init do svchost e apos rescans


void LauncherUI::requestRescan() {
    needsRescan = true;
}

namespace {
portMUX_TYPE s_launchMux = portMUX_INITIALIZER_UNLOCKED;
std::string s_launchReq;   // protegido por s_launchMux
std::atomic_bool s_launchPending{false};
}  // namespace

void LauncherUI::requestLaunch(const std::string& pathOrName) {
    std::string copy = pathOrName;  // aloca fora da secao critica
    portENTER_CRITICAL(&s_launchMux);
    s_launchReq.swap(copy);
    s_launchPending = true;
    portEXIT_CRITICAL(&s_launchMux);
}

bool LauncherUI::takeLaunchRequest(std::string& out) {
    if (!s_launchPending) return false;
    std::string got;
    portENTER_CRITICAL(&s_launchMux);
    const bool pending = s_launchPending;
    got.swap(s_launchReq);
    s_launchPending = false;
    portEXIT_CRITICAL(&s_launchMux);
    if (!pending) return false;
    out.swap(got);
    return true;
}

namespace {
portMUX_TYPE s_appExitMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool s_appExitPending = false;   // protegido por s_appExitMux
volatile uint32_t s_appExitAt = 0;        // tick do pedido (expira sozinho)
volatile bool s_appExitForApp = false;    // pedido feito COM app em execucao
volatile bool s_appRunning = false;       // entre a entrada e a saida do runFile
}  // namespace

void LauncherUI::requestAppExit() {
    portENTER_CRITICAL(&s_appExitMux);
    s_appExitPending = true;
    s_appExitAt = xTaskGetTickCount();
    s_appExitForApp = s_appRunning;
    portEXIT_CRITICAL(&s_appExitMux);
}

bool LauncherUI::appRunning() { return s_appRunning; }

bool LauncherUI::consumeAppExitRequest() {
    bool out = false;
    portENTER_CRITICAL(&s_appExitMux);
    if (s_appExitPending) {
        s_appExitPending = false;
        // Pedido sem app em execucao nao pode sobreviver e matar o PROXIMO
        // app na primeira chamada de delay/getTouch: expira em 2s. Com app
        // rodando vale ate ele ceder — um app preso 9 s numa chamada de IA
        // (Dog Face ouvindo voz) deixava o "celerctl shell exit" vencer
        // antes do yield e o "run" seguinte esperava para sempre.
        out = s_appExitForApp || (xTaskGetTickCount() - s_appExitAt) < pdMS_TO_TICKS(2000);
    }
    portEXIT_CRITICAL(&s_appExitMux);
    return out;
}

void LauncherUI::dropIdleExitRequest() {
    portENTER_CRITICAL(&s_appExitMux);
    if (s_appExitPending && !s_appExitForApp) s_appExitPending = false;
    portEXIT_CRITICAL(&s_appExitMux);
}

int LauncherUI::findEntry(const std::string& pathOrName) {
    std::string want = pathOrName;
    while (want.size() > 1 && want.back() == '/') want.pop_back();
    for (int i = 0; i < appCount; i++) {
        std::string p = apps[i].path;
        while (p.size() > 1 && p.back() == '/') p.pop_back();
        if (p == want || apps[i].name == want || apps[i].pkg == want) return i;
    }
    // nome da PASTA (o que o celerctl apps run/dev mandam): app cujo nome de
    // exibicao difere da pasta ("Arrasa!" em /local/apps/Arrasa) nao abria.
    // Depois dos casamentos exatos; /local vem antes do /sd na lista
    for (int i = 0; i < appCount; i++) {
        std::string p = apps[i].path;
        while (p.size() > 1 && p.back() == '/') p.pop_back();
        size_t cut = p.rfind('/');
        if (cut != std::string::npos && p.compare(cut + 1, std::string::npos, want) == 0) return i;
    }
    return -1;
}

void LauncherUI::init(CelerDisplay *tft) {
    tftInstance = tft;
}

// ---------------------------------------------------------------------------
// Geometria do grid
// ---------------------------------------------------------------------------
int LauncherUI::totalEntries() {
    return s_gridCount;  // os paineis de Ajustes ficam no fim do catalogo
}

int LauncherUI::cols() {
    // Paisagem larga: celulas de pelo menos 160 px para legendas e toque.
    if (UI::W >= 800 && UI::W > UI::H) return UI::W / 160;
    // 4 colunas a partir de 300px (SmartDisplay 480 e CYD landscape 320,
    // celula de 80px com icone de 48); retrato estreito fica com 3
    return (UI::W >= 300) ? 4 : 3;
}

int LauncherUI::rows() {
    int labelH = UI::big ? 26 : 14;
    int cellH = Icon::SIZE + labelH + (UI::big ? 18 : 10);
    int areaH = UI::H - UI::sy(56) - UI::sy(10) - UI::sy(28);
    int r = areaH / cellH;
    return (r < 1) ? 1 : r;
}

int LauncherUI::cellsPerPage() {
    return cols() * rows();
}

int LauncherUI::totalPages() {
    int tp = (totalEntries() + cellsPerPage() - 1) / cellsPerPage();
    return (tp < 1) ? 1 : tp;
}

// ---------------------------------------------------------------------------
// Scan de apps (LittleFS + SD)
// ---------------------------------------------------------------------------

std::string LauncherUI::homeTarget() {
    // Precedencia: /local/autostart.txt (qualquer placa) > profile.homeApp
    // (a casa nativa da placa — ex.: a cara do cao robotico, o watchface).
    std::string who;
    if (FileSystem::exists("/local/autostart.txt")) {
        who = FileSystem::readTextFile("/local/autostart.txt");
        while (!who.empty() && (who.back() == '\n' || who.back() == '\r' || who.back() == ' '))
            who.pop_back();
    } else if (Board::profile().homeApp) {
        who = Board::profile().homeApp;
    }
    return who;
}

bool LauncherUI::launchHome() {
    // Um launch ja pedido (celerctl run/dev/debug, r do debugger) vence a
    // volta automatica para a casa: o pedido tem uma vaga so e a casa o
    // sobrescrevia — no cao/watch o `run` abria a casa de novo
    if (s_launchPending) return true;
    std::string who = homeTarget();
    if (who.empty()) return false;
    if (findEntry(who) < 0) return false;  // app sumiu: fica no launcher
    // Um pedido explicito pode ter chegado durante a leitura da flash.
    portENTER_CRITICAL(&s_launchMux);
    if (!s_launchPending) {
        s_launchReq.swap(who);
        s_launchPending = true;
    }
    portEXIT_CRITICAL(&s_launchMux);
    return true;
}

void LauncherUI::applyAutostart() {
    // Modo seguro (3 boots sem chegar ao launcher): a casa/autostart pode ser
    // justamente o app que derruba o boot — nao reabre neste boot. O aviso e
    // dado pelo main.cpp depois do push do launcher.
    if (BootGuard::safeMode()) {
        celer_log_println("[launcher] modo seguro: autostart/casa desativados");
        return;
    }
    launchHome();
}

void LauncherUI::idleHomeTick() {
#if CONFIG_CELEROS_UI
    if (BootGuard::safeMode()) return;  // nao reabre a casa no modo seguro
    // So placas com casa nativa (watch, cao): o launcher ocioso volta para
    // ela — no watch e o que mantem o AOD (so existe com o watchface aberto).
    if (Board::profile().homeApp == nullptr) return;
    static uint32_t s_checkAt = 0;
    static int s_idleS = -1;
    const uint32_t now = millis();
    if (now - s_checkAt < 1000) return;
    s_checkAt = now;
    if (s_idleS < 0 || (now / 1000) % 30 == 0) {  // releitura barata do ajuste
        s_idleS = Settings::getInt("home_idle_s", 30);
    }
    if (s_idleS <= 0) return;  // 0 = desligado
    if (Alarms::ringing()) return;  // a AlarmScreen fica por cima ate parar
    // telas que travam o voltar (alarme, codigo de pareamento, chamada)
    kui::Screen* top = kui::Navigator::top();
    if (top != nullptr && !top->allowsBackGesture()) return;
    if (now - Backlight::lastActivity() < (uint32_t)s_idleS * 1000UL) return;
    if (!launchHome()) return;
    kui::Navigator::home();  // o app volta para a raiz do launcher ao sair
#else
    // Sem vidro o launcher nao existe: voltar a casa e lancar de novo (o
    // celerctl/shell faz o restart quando precisar).
#endif
}

void LauncherUI::scanLocalApps() {
    appCount = s_gridCount = 0;
    apps.clear();
    svcDirty = true;  // svchost (API 42): quem declara "service" pode ter mudado
#if CONFIG_CELEROS_UI
    Icon::invalidateFileIcons();  // app reinstalado pode ter trocado a arte
#endif

    const char* appDirs[] = { "/local/apps/", "/sd/apps/" };

    for (int d = 0; d < 2; d++) {
        if (!FileSystem::exists(appDirs[d])) continue;

        FileEntry entries[50];
        int count = FileSystem::listDirectory(appDirs[d], entries, 50);
        if (count >= 50) {
            // listDirectory para em 50: o resto da pasta nao aparece
            celer_log_printf("[launcher] %s tem 50+ entradas: as excedentes nao aparecem\n", appDirs[d]);
        }

        for (int i = 0; i < count && appCount < 50; i++) {
#if CONFIG_CELEROS_UI
            std::string icon;
            if (tftInstance) {
                tftInstance->fillRect(UI::sx(20), UI::sy(200), (i * UI::sx(200)) / count, UI::sy(10), THEME_ACCENT);
            }
#endif

            std::string name, pkg;
            bool isFolder = false, system = false, topbar = false;
            int order = 100;
            uint32_t appEntryPerms = 0xFFFFFFFFu;  // .js avulso: sem app.json = tudo
            std::string appMain = "main.js";       // entry do app.json (API 56)
            std::string appVersion;                // App.info().version
            int appApi = 0;                        // App.info().api (0 = nao declara)
            bool appApiInvalid = false;            // "api" presente e ilegivel
            bool mayHaveService = false;

            if (entries[i].isDir) {
                std::string appJsonPath = entries[i].path;
                if (!kstr::endsWith(appJsonPath, "/")) appJsonPath += "/";
                appJsonPath += "app.json";

                if (!FileSystem::exists(appJsonPath.c_str())) continue;

                std::string jsonContent = FileSystem::readManifest(appJsonPath.c_str());
#if CONFIG_CELEROS_APP_SERVICES
                // So um filtro. A descoberta ainda valida o nome e as permissoes.
                mayHaveService = jsonContent.find("\"service\"") != std::string::npos;
#endif
                appEntryPerms = celer::parsePermissions(jsonContent);
                // Contrato do runtime (API 56): o hub/lint ja validam, mas o
                // device precisa ler o MESMO manifesto para nao aceitar um
                // pacote sideloadado com api incompativel ou entry invalido.
                celer::AppManifest mf = celer::parseAppManifest(jsonContent);
                appApi = mf.api;
                appApiInvalid = mf.apiInvalid;
                appMain = mf.main;
                appVersion = mf.version;
                name = FileSystem::parseJsonValue(jsonContent, "name");
                if (name.length() == 0) continue;

                pkg    = FileSystem::parseJsonValue(jsonContent, "packageName");
                // packageName vira caminho (/local/data/<pkg>) e identidade
                // (Storage, concessoes): so [A-Za-z0-9._-], sem "..", ate 64.
                // Invalido = ignorado (dedup/identidade pelo nome).
                {
                    bool okPkg = pkg.size() <= 64 && pkg.find("..") == std::string::npos;
                    for (char ch : pkg) {
                        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                              ch == '.' || ch == '_' || ch == '-')) {
                            okPkg = false;
                        }
                    }
                    if (!okPkg) {
                        celer_log_printf("[launcher] packageName invalido ignorado: %s\n", pkg.c_str());
                        pkg.clear();
                    }
                }
                system = (FileSystem::parseJsonValue(jsonContent, "system") == "true");
                order  = atoi(FileSystem::parseJsonValue(jsonContent, "order").c_str());
                if (order <= 0) order = 100;
                isFolder = true;

#if CONFIG_CELEROS_UI
                topbar = (FileSystem::parseJsonValue(jsonContent, "topbar") == "true");
                icon = FileSystem::parseJsonValue(jsonContent, "icon");
                // icone do pacote na pasta do app tem preferencia: cada app
                // carrega a propria arte onde for instalado (icon.png; o
                // .bin v1/v2 segue como legado)
                std::string pkgDir = appJsonPath.substr(0, appJsonPath.length() - strlen("app.json"));
                std::string pkgIcon = pkgDir + "icon.png";
                if (!FileSystem::exists(pkgIcon.c_str())) pkgIcon = pkgDir + "icon.bin";
                if (FileSystem::exists(pkgIcon.c_str())) icon = pkgIcon;
#endif
            } else {
                std::string fname = entries[i].name;
                if (!kstr::endsWith(fname, ".js")) continue;
                name = fname;
                pkg = fname;  // apps .js avulsos deduplicam pelo nome do arquivo
            }

            // Dedup por packageName (fallback nome). /local e varrido antes
            // de /sd, entao a copia local nao e sombreada pela do cartao.
            const std::string key = pkg.length() > 0 ? pkg : name;
            bool duplicate = false;
            for (int j = 0; j < appCount; j++) {
                const std::string& kOther = apps[j].pkg.length() > 0 ? apps[j].pkg : apps[j].name;
                if (kOther == key) { duplicate = true; break; }
            }
            if (duplicate) continue;

            AppEntry e;
#if CONFIG_CELEROS_UI
            // tela pequena: icone reduzido fica pronto no cache em flash
            // (o scan do boot roda com o heap cheio, antes do WiFi)
            Icon::prewarm(icon.c_str());
            e.icon = std::move(icon);
#endif
            e.path = entries[i].path;
            e.name = name;
            e.pkg = pkg;
            e.perms = appEntryPerms;
            e.order = order;
            e.isFolder = isFolder;
            e.isSystem = system;
            e.topbar = topbar;
            e.mayHaveService = mayHaveService;
            e.mainFile = appMain;
            e.api = appApi;
            e.apiInvalid = appApiInvalid;
            e.version = appVersion;
            apps.push_back(std::move(e));
            appCount++;
        }
    }

    if (appCount >= 50) {
#if CONFIG_CELEROS_UI
        celer_log_println("[launcher] limite de 50 apps atingido: apps excedentes ocultos");
        kui::Navigator::toast("Limite de 50 apps: alguns ficaram ocultos", THEME_WARN);
#else
        celer_log_println("[launcher] limite de 50 apps atingido: apps excedentes ocultos");
#endif
    }

    // Consentimento chegou com este firmware: o que ja estava instalado no
    // primeiro scan (apps de fabrica + os que o usuario ja usava) leva o que
    // declara — so app NOVO passa pelo dialogo. SD ausente agora = os apps
    // de la pedem consentimento quando aparecerem (lado seguro).
    if (!AppGrants::migrated()) {
        for (int i = 0; i < appCount; i++) {
            const std::string& id = apps[i].pkg.length() > 0 ? apps[i].pkg : apps[i].path;
            AppGrants::grant(id, apps[i].path, apps[i].perms);
        }
        AppGrants::setMigrated();
        celer_log_printf("[perm] migracao: %d apps instalados concedidos\n", appCount);
    }

    // "system": true no app.json ordena o app a frente e o protege da
    // remocao pelo launcher — so vale com a capability "system" CONCEDIDA
    // (antes qualquer app da loja se declarava de sistema e ficava
    // impossivel de remover pelo grid)
    for (int i = 0; i < appCount; i++) {
        if (!apps[i].isSystem) continue;
        uint32_t granted = 0;
        const std::string& id = apps[i].pkg.length() > 0 ? apps[i].pkg : apps[i].path;
        if (!AppGrants::lookup(id, apps[i].path, &granted) || !(granted & celer::PERM_SYSTEM)) {
            apps[i].isSystem = false;
        }
    }

    // Mantem paineis no catalogo (shell, launchApp, atalhos e svchost),
    // mas fora da grade/lista. Sem Ajustes, preserva os acessos diretos.
    s_gridCount = appCount;
    const int settings = findEntry("celeros.settings");
    if (settings >= 0 && apps[settings].isSystem && apps[settings].pkg == "celeros.settings" &&
        !apps[settings].apiInvalid && apps[settings].api <= CELEROS_API_LEVEL) {
        for (auto& e : apps) {
            if (!e.isSystem) continue;
            if (e.pkg == "celeros.wifi" || e.pkg == "celeros.webserver" || e.pkg == "celeros.controlebt" ||
                e.pkg == "celeros.nucleo" || e.pkg == "celeros.agent") {
                e.order = -1;  // reservado: o scan normaliza order <= 0 para 100
                --s_gridCount;
            }
        }
    }

    // Ordem do grid: apps de sistema primeiro pelo campo "order" do
    // app.json; apps comuns depois, na ordem de descobertura (ordenacao
    // estavel: empates mantem a ordem do scan). Insercao a mao em vez de
    // std::stable_sort: n ~ dezenas, e o merge sort custava ~1.6 KB de
    // flash e um buffer temporario no heap.
    auto sortKey = [](const AppEntry& e) { return e.isSystem ? static_cast<unsigned>(e.order) : 1000u; };
    for (size_t i = 1; i < apps.size(); i++) {
        for (size_t j = i; j > 0 && sortKey(apps[j]) < sortKey(apps[j - 1]); j--) {
            std::swap(apps[j], apps[j - 1]);
        }
    }
    apps.shrink_to_fit();  // sem folga do crescimento: a lista vive o boot inteiro

    gcSharedModules();
}

void LauncherUI::gcSharedModules() {
    // Versoes de /local/modules sem nenhum app referenciando no deps.json
    // saem do disco: desinstalar o ultimo jogo que usava a engine libera os
    // ~53KB dela. Referencias = deps.json de TODAS as pastas de apps (local
    // e SD — app do cartao usa o cache do /local). Dezenas de arquivos no
    // pior caso: custa menos que um icone do prewarm acima.
    if (!FileSystem::exists("/local/modules")) return;

    std::vector<std::string> refs;  // "nome/versao" referenciados
    const char* appDirs[] = { "/local/apps/", "/sd/apps/" };
    for (int d = 0; d < 2; d++) {
        if (!FileSystem::exists(appDirs[d])) continue;
        FileEntry entries[50];
        int count = FileSystem::listDirectory(appDirs[d], entries, 50);
        for (int i = 0; i < count; i++) {
            if (!entries[i].isDir) continue;
            std::string depsJson = entries[i].path;
            if (!kstr::endsWith(depsJson, "/")) depsJson += "/";
            depsJson += "deps.json";
            if (!FileSystem::exists(depsJson.c_str())) continue;
            std::string json = FileSystem::readTextFile(depsJson.c_str());
            // mesmo teto do runtime (JsModules, API 44: 32 — o deps.json e o
            // FECHO transitivo). Ate a API 43 o GC lia so 8 pares e APAGAVA
            // o resto do fecho de um app instalado. Pares no heap; sem
            // memoria ou lista cheia (talvez cortada) o GC desiste: na
            // duvida, nada sai do disco
            const int kMaxRefs = 32;
            JsonStringPair* pairs = new (std::nothrow) JsonStringPair[kMaxRefs];
            if (!pairs) return;
            int n = FileSystem::parseJsonStringMap(json, pairs, kMaxRefs);
            if (n >= kMaxRefs) {
                delete[] pairs;
                celer_log_printf("[launcher] gc modules: %s com %d+ deps, GC adiado\n",
                                 depsJson.c_str(), kMaxRefs);
                return;
            }
            for (int p = 0; p < n; p++) {
                std::string ref = pairs[p].key + "/" + pairs[p].value;
                bool dup = false;
                for (const std::string& r : refs) {
                    if (r == ref) { dup = true; break; }
                }
                if (!dup) refs.push_back(std::move(ref));
            }
            delete[] pairs;
        }
    }

    FileEntry names[16];
    int nameCount = FileSystem::listDirectory("/local/modules", names, 16);
    for (int i = 0; i < nameCount; i++) {
        if (!names[i].isDir) continue;
        FileEntry versions[12];
        int verCount = FileSystem::listDirectory(names[i].path.c_str(), versions, 12);
        int left = 0;
        for (int v = 0; v < verCount; v++) {
            if (!versions[v].isDir) continue;
            std::string ref = names[i].name + "/" + versions[v].name;
            bool needed = false;
            for (const std::string& r : refs) {
                if (r == ref) { needed = true; break; }
            }
            if (needed) {
                left++;
                continue;
            }
            if (FileSystem::removeTree(versions[v].path.c_str()))
                celer_log_printf("[launcher] gc modules: %s sem referencias\n", ref.c_str());
        }
        if (left == 0 && verCount > 0) FileSystem::rmdir(names[i].path.c_str());
    }
}

// ---- Acesso para o LauncherScreen (Kui) ------------------------------------
int LauncherUI::appEntryCount() { return appCount; }
const std::string& LauncherUI::appEntryPath(int i) { return apps[i].path; }
const std::string& LauncherUI::appEntryName(int i) { return apps[i].name; }
#if CONFIG_CELEROS_UI
const std::string& LauncherUI::appEntryIcon(int i) { return apps[i].icon; }
#endif
bool LauncherUI::appEntryIsSystem(int i) { return apps[i].isSystem; }
bool LauncherUI::appEntryTopbar(int i) { return apps[i].topbar; }
bool LauncherUI::appEntryIsFolder(int i) { return apps[i].isFolder; }
bool LauncherUI::appEntryMayHaveService(int i) { return apps[i].mayHaveService; }
uint32_t LauncherUI::appEntryPerms(int i) { return apps[i].perms; }
const std::string& LauncherUI::appEntryPkg(int i) { return apps[i].pkg; }
// Bits que o consentimento conhece (PERM_ALL do app.json sem o campo vira
// estes cinco; usb/input exigem declaracao explicita na API 48)
static constexpr uint32_t kKnownPerms =
    celer::PERM_FS | celer::PERM_NET | celer::PERM_GPIO | celer::PERM_SYSTEM |
    celer::PERM_MIC | celer::PERM_CAMERA | celer::PERM_USB | celer::PERM_INPUT;

static const std::string& grantId(const std::string& pkg, const std::string& path) {
    return pkg.length() > 0 ? pkg : path;
}

// Efetivas = declaradas & concedidas: um app que pulou o dialogo (caminho
// novo de lancamento, concessao revogada) roda SEM o que falta
static uint32_t effectivePerms(const std::string& pkg, const std::string& path, uint32_t declared) {
    uint32_t granted = 0;
    if (!AppGrants::lookup(grantId(pkg, path), path, &granted)) granted = 0;
    return declared & granted & kKnownPerms;
}

uint32_t LauncherUI::appEntryMissingPerms(int i) {
    if (i < 0 || i >= appCount) return 0;
    uint32_t granted = 0;
    if (!AppGrants::lookup(grantId(apps[i].pkg, apps[i].path), apps[i].path, &granted)) granted = 0;
    return apps[i].perms & ~granted & kKnownPerms;
}

void LauncherUI::grantEntry(int i) {
    if (i < 0 || i >= appCount) return;
    // Permissoes RELIDAS do app.json: a lista so e reescaneada no tick do
    // launcher, e com um app aberto (o cao vive na Dog Face) ela guarda a
    // versao anterior — o `grant` de um app reinstalado concedia as
    // permissoes velhas e o novo parava no dialogo (sem toque no cao)
    if (apps[i].isFolder) {
        const std::string json = FileSystem::readManifest((apps[i].path + "/app.json").c_str());
        if (!json.empty()) apps[i].perms = celer::parsePermissions(json);
    }
    AppGrants::grant(grantId(apps[i].pkg, apps[i].path), apps[i].path, apps[i].perms & kKnownPerms);
}

bool LauncherUI::uninstallEntry(int i) {
    if (i < 0 || i >= appCount) return false;
    const std::string path = apps[i].path;
    const std::string pkg = apps[i].pkg;
    bool ok = apps[i].isFolder ? FileSystem::removeTree(path.c_str()) : FileSystem::deleteFile(path.c_str());
    if (ok) {
        // "Apaga o app e os dados": antes so a pasta saia — o Storage (NVS)
        // e a pasta privada /local/data/<pkg> ficavam para tras
        if (apps[i].isFolder && pkg.length() > 0) {
            JSBindings::storageClearPackage(pkg);
            std::string dataDir = "/local/data/" + pkg;
            if (FileSystem::isDirectory(dataDir.c_str())) FileSystem::removeTree(dataDir.c_str());
        }
        AppGrants::revoke(grantId(pkg, path));
    }
    return ok;
}

void LauncherUI::launchApp(int index) {
    if (index < 0 || index >= appCount) return;
    const AppEntry& e = apps[index];
    if (!gateEntry(e)) return;
    runApp(tftInstance, e.path, e.isFolder, e.topbar, e.pkg,
           effectivePerms(e.pkg, e.path, e.perms), e.mainFile, e.api, e.version);
}

// Contrato do runtime (API 56): "api" ilegivel ou maior que o firmware vira
// tela de aviso com o motivo, ANTES de tocar no heap. Antes, um app
// sideloadado com API maior rodava e recebia TypeError no primeiro simbolo
// ausente — sem dizer que o problema era a versao do sistema.
bool LauncherUI::gateEntry(const AppEntry& e) {
    if (e.apiInvalid) {
        char msg[180];
        snprintf(msg, sizeof(msg),
                 "O app \"%s\" declara um campo \"api\" invalido no app.json. "
                 "Instale novamente pelo hub.",
                 e.name.c_str());
        CelerKernel::showNotice(i18n::TR("App invalido", "Invalid app"), msg);
        return false;
    }
    if (e.api > CELEROS_API_LEVEL) {
        char msg[220];
        snprintf(msg, sizeof(msg),
                 "O app \"%s\" pede a API %d e este aparelho roda a API %d. "
                 "Atualize o CelerOS para abri-lo.",
                 e.name.c_str(), e.api, CELEROS_API_LEVEL);
        CelerKernel::showNotice(i18n::TR("Atualização necessária", "Update required"), msg);
        return false;
    }
    return true;
}

bool LauncherUI::launchAppAsync(int index) {
    // Caminho F3 (CELEROS_APP_TASK): resolve o app igual ao launchApp e
    // inicia na task propria. Retorna false se o build e sincrono ou a task
    // nao foi criada — o chamador cai no caminho classico.
#ifdef CELEROS_APP_TASK
    if (index < 0 || index >= appCount) return false;
    const AppEntry& e = apps[index];
    if (!gateEntry(e)) return false;
    std::string filePath;
    std::string title;
    resolveApp(e.path, e.isFolder, e.mainFile, filePath, title);
    return AppRunner::start(filePath, title, e.topbar, e.pkg,
                            effectivePerms(e.pkg, e.path, e.perms),
                            e.api, e.version);
#else
    (void)index;
    return false;
#endif
}
int LauncherUI::gridCols() { return cols(); }
int LauncherUI::gridRows() { return rows(); }
int LauncherUI::gridTotalEntries() { return totalEntries(); }
int LauncherUI::gridTotalPages() { return totalPages(); }

// ---------------------------------------------------------------------------
// Execucao de app JS
// ---------------------------------------------------------------------------
void LauncherUI::resolveApp(const std::string& path, bool isFolder,
                            const std::string& entryMain,
                            std::string& filePath, std::string& title) {
    if (isFolder) {
        filePath = path;
        if (!kstr::endsWith(filePath, "/")) filePath += "/";
        // "main" do app.json (API 56; ja validado pelo AppManifest). Antes o
        // campo era aceito na instalacao e o runtime SEMPRE abria main.js:
        // um pacote com "main":"app.js" instalava e nao abria.
        filePath += entryMain.empty() ? std::string("main.js") : entryMain;
    } else {
        filePath = path;
    }

    // Titulo para a topbar do sistema: nome da pasta do app (ou do .js avulso)
    title = path;
    while (title.size() > 1 && title.back() == '/') title.pop_back();
    size_t slash = title.find_last_of('/');
    title = (slash == std::string::npos) ? title : title.substr(slash + 1);
    if (!isFolder && kstr::endsWith(title, ".js")) title.resize(title.size() - 3);
}

void LauncherUI::runApp(CelerDisplay* tft, const std::string& path, bool isFolder, bool topbarFixed,
                        const std::string& appPkg, uint32_t perms,
                        const std::string& entryMain, int appApi,
                        const std::string& appVersion) {
#if CONFIG_CELEROS_UI
    tft->fillScreen(TFT_BLACK);
    tft->setTextDatum(TL_DATUM);
#else
    (void)tft;
#endif

    std::string filePath, title;
    resolveApp(path, isFolder, entryMain, filePath, title);

    // "topbar": true no app.json fixa a faixa (canvas abaixo dela); ausente
    // deixa a faixa retratil com o app em tela cheia
    // svchost (API 42): sem PSRAM o app e dono da RAM — servicos suspensos
    // ate a saida; com PSRAM seguem rodando
    AppServices::suspendForApp();
    s_appRunning = true;
    CelerKernel::runFile(filePath.c_str(), title.c_str(), topbarFixed,
                         appPkg.c_str(), perms, appApi, appVersion.c_str());
    s_appRunning = false;
    AppServices::resumeAfterApp();
    // pedido de saida que o app nao chegou a consumir (saiu sozinho) morre
    // aqui: nao pode derrubar o proximo app
    portENTER_CRITICAL(&s_appExitMux);
    s_appExitPending = false;
    s_appExitForApp = false;
    portEXIT_CRITICAL(&s_appExitMux);
    // Lancamento SEM toque (shell run, autostart, launch remoto/CelerNet): o
    // launchEntry volta direto ao onTick do launcher e NINGUEM marca repaint —
    // o vidro ficava no ultimo quadro do app ("congelou") ate o proximo toque.
    // O caminho por toque (icone) repinta no proprio dispatchTouch.
#if CONFIG_CELEROS_UI
    kui::Navigator::repaint();
#endif
}
