// Testes host da lógica C++ pura do firmware (F5) — rodam no CI e local:
//   g++ -std=c++17 -Wall -Wextra -o celeros_tests test/cpp/run_tests.cpp && ./celeros_tests
// Sem framework: asserts com contagem (falha = exit 1). O alvo aqui é o
// código header-only extraído para main/Utils (SemVer, AppPerms) — a barra
// é subir a cada PR o que antes só era validado no device.

#include "../../main/Bluetooth/BtPcm.h"
#include "../../main/Boards/guition-s31/Battery.h"
#include "../../main/Compat/Millis.h"
#include "../../main/Runtime/NativeAppArena.h"
#include "../../main/Display/LcdStandby.h"
#include "../../main/Launcher/HomeModel.h"
#include <map>
#include "../../main/Launcher/Navigation.h"
#include "../../main/Runtime/AppNavigation.h"
#include "../../main/Launcher/PanelLayout.h"
#include "../../main/UI/VolumeBar.h"
#include "../../main/UI/ScrollPhysics.h"
#include <cmath>
#include "../../main/Utils/SemVer.h"
#include "../../main/Utils/AppPerms.h"
#include "../../main/Utils/AppManifest.h"
#include "../../main/Utils/ManifestFilter.h"
#include "../../main/Utils/UpdatePolicy.h"
#include "../../main/Utils/JsStrip.h"
#include "../../main/Utils/JsSource.h"
#include "../../main/USBDevice/HostFrame.h"
#include "../../main/USBDevice/LogRing.h"
#include "../../main/Utils/AlarmCalc.h"
#include "../../main/Utils/GbProto.h"
#include "../../main/Kernel/DeviceStats.h"
#include "../../main/Kernel/MemWatch.h"
#include "../../main/Kernel/ServiceHealth.h"
#include "../../main/Kernel/Core/JsHealth.h"
#include "../../main/Hardware/PowerPolicy.h"
#include "../../main/Hardware/ServoAlloc.h"
#include "../../main/Hardware/SpeechEnd.h"
#include "../../main/Hardware/InputBus.h"
#include "../../main/Hardware/I2cRecover.h"
#include "../../main/Runtime/TimerDeadline.h"
#include "../../main/Utils/Settings.h"
#include "../../main/Hardware/MusicEngine.h"
#include "../../main/Display/DirtyRects.h"
#include "../../main/Utils/JsonMap.h"
#include "../../main/Utils/ModuleRefs.h"
#include "../../main/FileSystem/FileReplace.h"
#include "../../main/FileSystem/SdFormat.h"
#include "../../main/Bluetooth/LinkState.h"
#include "../../main/Bluetooth/LinkWrite.h"
#include "../../main/Bluetooth/CelerLink.h"
#include "../../main/Bluetooth/NetFrame.h"
#include "../../main/Bluetooth/NetTx.h"
#include "../../main/Pack/DataLink.h"
#include "../../main/Pack/ResProto.h"
#include "../../main/Pack/Reflex.h"
#include "../../main/USBDevice/UsbRes.h"
#include "../../main/Pack/PackId.h"
#include "../../main/Pack/ProvProto.h"
#include "../../main/Utils/Rigid2D.h"
#include "../../main/Utils/Verlet2D.h"
#include "../../main/Utils/ShellLogic.h"
#include "../../main/USBHost/UsbDesc.h"
#include "../../main/Bluetooth/HidDesc.h"
#include "../../main/UI/KeyboardMap.h"
#include "../../main/UI/SplitKeyboard.h"
#include "../../main/UI/TextLayout.h"

// Componentes base (header-only no host: Event/Timeout tem shim proprio;
// ErrorCode e constexpr puro)
#include "../../components/Utility/Event.h"
#include "../../components/Utility/Timeout.h"
#include "../../components/ErrorCodes/CommonErrorCodes.h"
// O .cpp do ErrorCode entra como TU unico deste harness (a linha de
// compilacao do gate/CI e fixa) e de quebra leva o static_assert da tabela
// de descricoes para o host.
#include "../../components/ErrorCodes/ErrorCode.cpp"

// Jail do FS dos apps JS: o teste faz o papel do runtime (perm/s_appPkg)
#include <cstdint>
#include <dirent.h>
#include <cstdio>
#include <string>
static uint32_t s_perms = 0;
static std::string s_appPkg;
inline bool perm(uint32_t bit) { return (s_perms & bit) != 0; }
#define CELER_HOST_TEST 1
#include "../../main/Runtime/JsFsJail.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_failed = 0, g_total = 0;

// PRNG deterministico dos martelos (LCG classico): semeado fixo, cada
// corrida reproduz a mesma sequencia adversaria
static uint32_t g_rng = 0xC0FFEE42u;

#define CHECK(cond)                                                        \
    do {                                                                   \
        g_total++;                                                         \
        if (!(cond)) {                                                     \
            g_failed++;                                                    \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                  \
    } while (0)

using namespace celer;

// Cada resto possivel de 2^32 us, perto das viradas do word baixo,
// do milissegundo e do contador. Confere tambem uptimes de 64 bits.
static void testMillis32() {
    bool exact = true;
    for (uint64_t hi = 0; hi <= 1000; ++hi) {
        for (uint64_t lo = 0; lo <= 1000; ++lo) {
            const uint64_t us = (hi << 32) + lo;
            exact &= millis32(us) == uint32_t(us / 1000);
            exact &= millis32(UINT64_MAX - us) == uint32_t((UINT64_MAX - us) / 1000);
        }
    }
    CHECK(exact);
    constexpr uint64_t wrap = (1ULL << 32) * 1000;
    CHECK(millis32(wrap - 1) == UINT32_MAX);
    CHECK(millis32(wrap) == 0);
    CHECK(millis32(wrap + 1000) - millis32(wrap - 1) == 2);
}

static void testSemVer() {
    CHECK(versionGreater("1.2.1", "1.2.0"));
    CHECK(versionGreater("1.3.0", "1.2.9"));
    CHECK(versionGreater("2.0.0", "1.99.99"));
    CHECK(!versionGreater("1.2.0", "1.2.0"));
    CHECK(!versionGreater("1.2.0", "1.2.1"));
    CHECK(!versionGreater("1.2.9", "1.3.0"));
    // formas incompletas (firmware antigo publicava x.y)
    CHECK(versionGreater("1.3", "1.2.5"));
    CHECK(!versionGreater("1.2", "1.2.0"));
    CHECK(versionGreater("0.9.1", "0.9"));
    // sujeira nao numerica: atoi para em letra (mesma semantica do device)
    CHECK(!versionGreater("abc", "0.0.1"));
}


static void testPermissions() {
    CHECK(parsePermissions("{\"name\":\"x\"}") == PERM_LEGACY);                    // ausente: so as antigas
    CHECK(parsePermissions("{\"name\":\"x\"}") != PERM_ALL);                       // usb/input nao herdam
    CHECK((parsePermissions("{\"name\":\"x\"}") & (PERM_USB | PERM_INPUT)) == 0);
    CHECK(parsePermissions("{\"permissions\":[\"fs\",\"net\"]}") == (PERM_FS | PERM_NET));
    CHECK(parsePermissions("{\"permissions\":[\"gpio\"]}") == PERM_GPIO);
    CHECK(parsePermissions("{\"permissions\":[\"system\"]}") == PERM_SYSTEM);
    CHECK(parsePermissions("{\"permissions\":[\"mic\"]}") == PERM_MIC);             // API 19
    CHECK(parsePermissions("{\"permissions\":[\"usb\"]}") == PERM_USB);             // API 48
    CHECK(parsePermissions("{\"permissions\":[\"input\"]}") == PERM_INPUT);         // API 48
    CHECK(parsePermissions("{\"permissions\":[\"fs\",\"gpio\",\"system\",\"net\",\"mic\"]}") ==
          (PERM_FS | PERM_NET | PERM_GPIO | PERM_SYSTEM | PERM_MIC));
    CHECK(parsePermissions("{\"permissions\":[]}") == 0);                         // vazio = nenhuma
    CHECK(parsePermissions("{\"permissions\":[}") == PERM_LEGACY);                // invalido = nao tranca
    // campo vizinho nao confunde (ordem no JSON nao importa)
    CHECK(parsePermissions("{\"api\":6,\"permissions\":[\"fs\"],\"topbar\":true}") == PERM_FS);
    // token desconhecido nao concede nada
    CHECK((parsePermissions("{\"permissions\":[\"fs\",\"netfs\"]}") & (PERM_NET | PERM_GPIO | PERM_SYSTEM)) == 0);
    // "camera" e perm valida desde a API 35 (Camera.* na esp32-cam)
    CHECK(parsePermissions("{\"permissions\":[\"camera\"]}") == PERM_CAMERA);
    CHECK(matchesConsent("app", PERM_NET, "app", PERM_FS | PERM_NET, PERM_FS));
    CHECK(!matchesConsent("app", PERM_NET, "app", PERM_FS | PERM_NET, 0));
    CHECK(!matchesConsent("app", PERM_NET, "novo", PERM_NET, 0));
    CHECK(!matchesConsent("app", PERM_NET, "app", PERM_NET | PERM_INPUT, 0));
    CHECK(parsePermissions(R"({"meta":{"permissions":["gpio"]},"permissions":["net"]})") == PERM_NET);
    CHECK(parsePermissions(R"({"permissions":null,"other":["usb"]})") == PERM_LEGACY);
    CHECK(parsePermissions(R"({"permissions":["x]y","fs"]})") == PERM_FS);
    CHECK(parsePermissions(R"({"permissions":[["gpio"],{"x":"usb"},"input"]})") == PERM_INPUT);
    CHECK(parsePermissions("{\"permissions\":[\"webcam\"]}") == 0);  // desconhecida segue nao concedendo
}

// Manifesto do app (API 56): o runtime passa a ler api/main/version/requires.
// A regra e a MESMA do hub/lint, mas tolerante com o passado: ausente nao
// invalida; presente e ilegivel e marcado para o gate do launcher.
static void testAppManifest() {
    using celer::parseAppManifest;
    celer::AppManifest m;

    m = parseAppManifest("{\"name\":\"x\"}");
    CHECK(!m.hasApi && m.api == 0 && !m.apiInvalid);
    CHECK(m.main == "main.js" && !m.mainInvalid);
    CHECK(m.version.empty() && !m.requiresPsram);

    m = parseAppManifest("{\"name\":\"x\",\"api\":56,\"version\":\"1.2.3\"}");
    CHECK(m.hasApi && m.api == 56 && !m.apiInvalid);
    CHECK(m.version == "1.2.3");

    // "api" dentro de string (description) nao vale; a chave de verdade vale
    m = parseAppManifest("{\"description\":\"use \\\"api\\\": 99\",\"api\":42}");
    CHECK(m.hasApi && m.api == 42 && !m.apiInvalid);

    // chave de objeto aninhado nao confunde a varredura
    m = parseAppManifest("{\"extra\":{\"api\":77},\"api\":12}");
    CHECK(m.api == 12);

    // Literais longos e escapes nao deslocam a busca das chaves seguintes.
    m = parseAppManifest("{\"description\":\"" + std::string(8192, 'x') +
                         "\\\"api\\\":1\",\"apiExtra\":2,\"api\":64,\"main\":\"go.js\"}");
    CHECK(m.api == 64 && m.main == "go.js");
    CHECK(!parseAppManifest("{\"description\":\"fim\\").hasApi);

    // Primeira chave de topo, mesmo com escapes. Uma chave incompleta
    // nao invalida os campos completos que vieram antes.
    m = parseAppManifest(R"({"apiExtra":9,"a\pi" : 42,"api":7,"version":"fim\)");
    CHECK(m.hasApi && m.api == 42 && m.version.empty());
    CHECK(parsePermissions(R"({"permissionsX":["usb"],"permissions":[],"permissions":["input"]})") == 0);

    // presente e ilegivel = marcado (o launcher recusa com mensagem)
    m = parseAppManifest("{\"api\":\"56\"}");
    CHECK(m.hasApi && m.apiInvalid && m.api == 0);
    m = parseAppManifest("{\"api\":0}");
    CHECK(m.apiInvalid);
    m = parseAppManifest("{\"api\":1000}");
    CHECK(m.apiInvalid);
    m = parseAppManifest("{\"api\":1e3}");
    CHECK(m.apiInvalid);

    CHECK(parseAppManifest(R"({"api":12x})").apiInvalid);
    CHECK(parseAppManifest(R"({"api":01})").apiInvalid);
    CHECK(!parseAppManifest(R"({"system":truex})").isSystem);
    CHECK(parseAppManifest(R"({"packageName":"."})").id.empty());
    CHECK(parseAppManifest(R"({"requires":["x]","psram"]})").requiresPsram);
    CHECK(!parseAppManifest(R"({"requires":[{"name":"psram"}]})").requiresPsram);

    // main: flat, .js, sem caminho/..
    m = parseAppManifest("{\"main\":\"app.js\"}");
    CHECK(m.main == "app.js" && !m.mainInvalid);
    m = parseAppManifest("{\"main\":\"MAIN-2.js\"}");
    CHECK(m.main == "MAIN-2.js" && !m.mainInvalid);
    m = parseAppManifest("{\"main\":\"../x.js\"}");
    CHECK(m.mainInvalid && m.main == "main.js");
    m = parseAppManifest("{\"main\":\"sub/x.js\"}");
    CHECK(m.mainInvalid && m.main == "main.js");
    m = parseAppManifest("{\"main\":\".hidden.js\"}");
    CHECK(m.mainInvalid);
    m = parseAppManifest("{\"main\":\"x.txt\"}");
    CHECK(m.mainInvalid);
    m = parseAppManifest("{\"main\":\".js\"}");
    CHECK(m.mainInvalid);

    // requires: so o array conta (mencao em description nao)
    m = parseAppManifest("{\"requires\":[\"psram\"]}");
    CHECK(m.requiresPsram);
    m = parseAppManifest("{\"requires\":[\"wifi\",\"psram\"]}");
    CHECK(m.requiresPsram);
    m = parseAppManifest("{\"requires\":[]}");
    CHECK(!m.requiresPsram);
    m = parseAppManifest("{\"description\":\"requires psram\"}");
    CHECK(!m.requiresPsram);

    // version invalida vira "" (cosmetico: nao bloqueia)
    m = parseAppManifest("{\"version\":\"1.0 beta\"}");
    CHECK(m.version.empty());
    m = parseAppManifest("{\"version\":\"2.0.0-rc1+build5\"}");
    CHECK(m.version == "2.0.0-rc1+build5");

    // system: so o booleano JSON vale (string "true" nao e o contrato)
    m = parseAppManifest("{\"system\":true}");
    CHECK(m.isSystem);
    m = parseAppManifest("{\"system\":false}");
    CHECK(!m.isSystem);
    m = parseAppManifest("{\"system\":\"true\"}");
    CHECK(!m.isSystem);
    m = parseAppManifest("{\"extra\":{\"system\":true}}");
    CHECK(!m.isSystem);

    // packageName: mesma identidade que o launcher usa em /local/data/<pkg>
    m = parseAppManifest("{\"packageName\":\"celeros.settings\"}");
    CHECK(m.id == "celeros.settings");
    m = parseAppManifest("{\"packageName\":\"../x\"}");
    CHECK(m.id.empty());
    m = parseAppManifest("{\"packageName\":\"a b\"}");
    CHECK(m.id.empty());

    // literal sem fechamento nao trava a leitura dos campos seguintes
    m = parseAppManifest("{\"description\":\"sem fim,\"api\":7}");
    CHECK(!m.hasApi);  // o literal engoliu o resto: nao inventa api
}

// Enxuga em chunks de 3 bytes (estado atravessa a fronteira dos pedacos)
static std::string strip(const char* src) {
    size_t n = strlen(src);
    JsStripper count;
    for (size_t i = 0; i < n; i += 3) count.feed(src + i, n - i < 3 ? n - i : 3);
    std::string out(count.finish(), '\0');
    JsStripper fill(&out[0]);
    fill.feed(src, n);
    fill.finish();
    return out;
}

// In-place (CelerKernel com PSRAM: le o fonte uma vez e enxuga no proprio
// buffer) tem que dar o mesmo resultado das duas passadas
static std::string stripInPlace(const std::string& src) {
    std::string buf = src;
    JsStripper fill(&buf[0]);
    fill.feed(buf.data(), buf.size());
    buf.resize(fill.finish());
    return buf;
}

static void testJsStripInPlaceApps() {
    // todo main.js de fabrica e da loja (rodando da raiz do repo, como no CI)
    const char* roots[] = {"data/apps", "hub_apps", "open_apps/apps"};
    int files = 0;
    for (const char* root : roots) {
        DIR* d = opendir(root);
        if (d == nullptr) continue;
        while (struct dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            std::string path = std::string(root) + "/" + e->d_name + "/main.js";
            FILE* f = fopen(path.c_str(), "rb");
            if (f == nullptr) continue;
            std::string src;
            char chunk[4096];
            size_t n;
            while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0) src.append(chunk, n);
            const std::string compact = strip(src.c_str());
            // Caminho rapido, bloco bruto recusado e placa sem PSRAM.
            for (int mode = 0; mode < 3; ++mode) {
                rewind(f);
                size_t len = 0;
                bool oom = false;
                auto alloc = [&](size_t bytes, bool raw) -> char* {
                    if (raw && mode == 1) return nullptr;
                    CHECK(bytes == (raw ? src.size() : compact.size()) + 1);
                    return (char*)malloc(bytes);
                };
                char* js = celer::readJsSource(f, mode != 2, 0, len, oom, alloc);
                CHECK(js && !oom && len == compact.size() && js[len] == 0 &&
                      memcmp(js, compact.data(), len) == 0);
                free(js);
            }
            fclose(f);
            if (stripInPlace(src) != compact) {
                printf("FALHA in-place: %s\n", path.c_str());
                CHECK(false);
            }
            files++;
        }
        closedir(d);
    }
    CHECK(files > 10);
}

static void testJsSourceRecovery() {
    FILE* f = tmpfile();
    CHECK(f != nullptr);
    if (!f) return;
    const std::string src = "/*" + std::string(8192, 'a') + "*/\nrun();";
    CHECK(fwrite(src.data(), 1, src.size(), f) == src.size());
    size_t len;
    bool oom;
    auto small = [](size_t n, bool) -> char* { return n <= 8 ? (char*)malloc(n) : nullptr; };
    rewind(f);
    char* js = celer::readJsSource(f, true, src.size(), len, oom, small);
    CHECK(js && !oom && len == 7 && strcmp(js, "\nrun();") == 0);
    free(js);
    rewind(f);
    js = celer::readJsSource(f, true, 0, len, oom,
                            [](size_t, bool) -> char* { return nullptr; });
    CHECK(!js && oom && len == 0);

    // Arquivo encurtado ou ampliado desde o stat do servico.
    for (bool psram : {true, false}) {
        for (size_t expected : {src.size() - 1, src.size() + 1}) {
            rewind(f);
            js = celer::readJsSource(f, psram, expected, len, oom,
                                    [](size_t n, bool) { return (char*)malloc(n); });
            CHECK(!js && !oom && len == 0);
            free(js);
        }
    }
    // Mesmo tamanho bruto, mas sem comentario na segunda passagem.
    char guard[16] = {};
    rewind(f);
    js = celer::readJsSource(f, false, 0, len, oom, [&](size_t n, bool) {
        CHECK(n == 8);
        CHECK(fwrite("ab", 1, 2, f) == 2);
        rewind(f);
        return (char*)malloc(n);
    });
    CHECK(!js && !oom && len == 0);
    free(js);
    fclose(f);
    JsStripper fill(guard, 3);
    fill.feed("abcdef", 6);
    CHECK(fill.finish() == 6 && strcmp(guard, "abc") == 0);
}

static void testJsStrip() {
    // A palavra so e consultada no proximo '(' ou '/'. Comentarios e
    // quebras de bloco nao podem trocar regex por divisao e vice-versa.
    CHECK(strip("return/**/ /a  b/;") == "return /a  b/;");
    CHECK(strip("if /* c */ (x) /a  b/;") == "if (x) /a  b/;");
    CHECK(strip("obj.if/**/(x) / 2 // fim") == "obj.if (x) / 2");
    CHECK(strip("return valor/**/ / 2 // fim") == "return valor / 2");
    CHECK(stripInPlace("if// c\n(x) return/* c */ /a  b/;") == "if\n(x) return /a  b/;");
    CHECK(stripInPlace("a = b / c; r = /x\\/y/g; /* k */ d") == strip("a = b / c; r = /x\\/y/g; /* k */ d"));
    CHECK(stripInPlace("x=1/**/2;// fim") == strip("x=1/**/2;// fim"));
    CHECK(strip("var a = 1; // c\nvar b = 2;") == "var a = 1;\nvar b = 2;");
    CHECK(strip("    if (x) {\n\t\ty();   \n    }\n") == "if (x) {\ny();\n}\n");
    CHECK(strip("a/**/b") == "a b");
    CHECK(strip("a /* x\n y */ b") == "a\nb");                  // linhas preservadas
    CHECK(strip("s = \"// nao\"; t = '/* nao */';") == "s = \"// nao\"; t = '/* nao */';");
    CHECK(strip("r = /\\/\\//g; // c") == "r = /\\/\\//g;");  // regex com barras escapadas
    CHECK(strip("r = /[/]/.test(x)") == "r = /[/]/.test(x)");      // '/' dentro de classe
    CHECK(strip("return /a\\/b/.test(s)") == "return /a\\/b/.test(s)");
    CHECK(strip("x = a / b / c") == "x = a / b / c");             // divisao
    CHECK(strip("y = (a)/2; z = arr[0]/2") == "y = (a)/2; z = arr[0]/2");
    CHECK(strip("s = 'it\\'s // ok'") == "s = 'it\\'s // ok'");
    CHECK(strip("a\n\n\nb") == "a\n\n\nb");                    // linhas vazias ficam
    // palavra-chave como propriedade seguida de divisao: o token anterior e
    // '.', entao e nome de propriedade, nao keyword — nao abre regex (mesmos
    // casos do test/sdk/jsmin.js: paridade host x device byte a byte)
    CHECK(strip("obj.return / 2 /* c */ + 1;") == "obj.return / 2 + 1;");
    CHECK(strip("obj.return / 2 // fim") == "obj.return / 2");
    CHECK(strip("q = a.case / 4; m = k.new / 8;") == "q = a.case / 4; m = k.new / 8;");
    CHECK(strip("a.b.return / 2") == "a.b.return / 2");
    CHECK(strip("obj.return / 2\n// fim\nvar y = 1;") == "obj.return / 2\n\nvar y = 1;");
    // return de verdade (declaracao, sem '.' antes) segue abrindo regex
    CHECK(strip("return /a\\.b/.test(s); // c") == "return /a\\.b/.test(s);");
    // propriedade de nome longo (> 11 bytes estoura o buffer da palavra):
    // o '.' vale para ESSA palavra e o `return` da linha seguinte nao herda o
    // flag — com o flag vivo o regex virava comentario e o app nao compilava
    CHECK(strip("o.propriedadeComNomeLongo\nreturn / \\//.test(s);") ==
          "o.propriedadeComNomeLongo\nreturn / \\//.test(s);");
    // ')' de if/while/for/with/switch/catch devolve posicao de STATEMENT, onde
    // '/' abre regex; o ')' de expressao continua divisao
    CHECK(strip("if (a) /a  b/.test(s); // c") == "if (a) /a  b/.test(s);");
    CHECK(strip("while (a) / \\//.test(s);") == "while (a) / \\//.test(s);");
    CHECK(strip("for (;;) /a  b/.test(s);") == "for (;;) /a  b/.test(s);");
    CHECK(strip("switch (x) { case /a  b/: break; }") == "switch (x) { case /a  b/: break; }");
    CHECK(strip("if ((a) / 2) x = 1;") == "if ((a) / 2) x = 1;");
    CHECK(strip("if (a) (b) / 2;") == "if (a) (b) / 2;");
    CHECK(strip("x = (a + b) / 2; // c") == "x = (a + b) / 2;");
    // '++'/'--' adjacentes deixam um operando atras: o '/' e divisao
    CHECK(strip("x = a++ / 2; // c") == "x = a++ / 2;");
    CHECK(strip("x = a-- / 2 /* c */ + 1;") == "x = a-- / 2 + 1;");
    CHECK(strip("x = a++ / 2; s = \"a\\/b\";") == "x = a++ / 2; s = \"a\\/b\";");
    // '++' separado por espaco e SOMA unaria: o regex depois abre de novo
    CHECK(strip("x = a + +/q/.test(s);") == "x = a + +/q/.test(s);");
}

// ------------------------------------------------------------------ HostFrame

struct RxFrame {
    uint8_t cmd = 0;
    std::vector<uint8_t> payload;
    int count = 0;
};

static void onFrame(void* ctx, uint8_t cmd, const uint8_t* payload, uint16_t len) {
    RxFrame* rx = (RxFrame*)ctx;
    rx->cmd = cmd;
    rx->payload.assign(payload, payload + len);
    rx->count++;
}

// alimenta o parser com um buffer, na cadencia de relogio dada
static RxFrame parseAll(hostframe::FrameParser& p, const uint8_t* d, size_t n, int64_t now = 0) {
    RxFrame rx;
    for (size_t i = 0; i < n; i++) p.feed(d[i], now, onFrame, &rx);
    return rx;
}

static void testLogRing() {
    celer::LogRing<13> ring;  // Kconfig permite tamanhos fora de potencias de 2
    char buf[16];
    CHECK(ring.pop(buf, sizeof(buf)) == 0);
    std::string ref;
    for (unsigned i = 0; i < 200; ++i) {
        std::string line;
        for (unsigned j = 0; j < i % 22; ++j) line += char(i + j);
        ring.push(line.data(), line.size());
        ref += line;
        if (ref.size() > 12) ref.erase(0, ref.size() - 12);
        auto cur = ring.begin();
        CHECK(cur.remaining == ref.size());
        std::string dump;
        while (size_t n = ring.read(cur, buf, 5)) dump.append(buf, n);
        CHECK(dump == ref);
        size_t n = ring.pop(buf, i % 15);
        CHECK(n == ref.substr(0, i % 15).size());
        CHECK(std::string(buf, n) == ref.substr(0, n));
        ref.erase(0, n);
    }

    // Enquanto o host recebe um bloco, novas linhas entram. O dump e
    // repetivel e termina no total anunciado, mesmo se o ring rodou.
    ring.pop(buf, sizeof(buf));
    ring.push("abcdef", 6);
    auto cur = ring.begin();
    CHECK(ring.read(cur, buf, 2) == 2 && std::string(buf, 2) == "ab");
    ring.push("ghijkl", 6);
    CHECK(ring.read(cur, buf, 16) == 4 && std::string(buf, 4) == "cdef");
    CHECK(ring.read(cur, buf, 16) == 0);
    cur = ring.begin();
    CHECK(ring.read(cur, buf, 2) == 2 && std::string(buf, 2) == "ab");
    ring.push("mnop", 4);
    CHECK(ring.read(cur, buf, 16) == 10 && std::string(buf, 10) == "efghijklmn");
    CHECK(cur.remaining == 0);
    CHECK(ring.pop(buf, 16) == 12 && std::string(buf, 12) == "efghijklmnop");
}

static void testHostFrame() {
    using namespace hostframe;

    // CRC32: valor canonico (mesma conta do zlib.crc32 do celerctl)
    const uint8_t probe[] = "123456789";
    CHECK(crc32(probe, 9) == 0xCBF43926u);
    // encadeamento: crc32(a||b) == crc32(b, seed=crc32(a))
    const uint8_t ab[] = "abcdef";
    CHECK(crc32(ab, 6) == crc32(ab + 3, 3, crc32(ab, 3)));

    uint8_t payload[4096];
    uint8_t frame[4104];

    // ---- proto 1: montagem e roundtrip
    memcpy(payload, "CELERCTL1", 9);
    size_t n = build(frame, sizeof(frame), false, 0x01, payload, 9);
    CHECK(n == 13);
    CHECK(frame[0] == MAGIC && frame[1] == 0x01 && frame[2] == 9 && frame[3] == 0);
    uint8_t pbuf[256];
    FrameParser p1(pbuf, sizeof(pbuf));
    RxFrame rx = parseAll(p1, frame, n);
    CHECK(rx.count == 1 && rx.cmd == 0x01 && rx.payload.size() == 9);
    CHECK(memcmp(rx.payload.data(), "CELERCTL1", 9) == 0);

    // frame com len 0 (REBOOT/WRITE_END sem payload)
    n = build(frame, sizeof(frame), false, 0x0D, nullptr, 0);
    CHECK(n == 4);
    p1.setV2(false);
    rx = parseAll(p1, frame, n);
    CHECK(rx.count == 1 && rx.cmd == 0x0D && rx.payload.empty());

    // ---- proto 2: CRC no fio, roundtrip, corrupcao
    memcpy(payload, "CELERCTL2", 9);
    n = build(frame, sizeof(frame), true, 0x01, payload, 9);
    CHECK(n == 17);  // 8 de header + 9 de payload
    FrameParser p2(pbuf, sizeof(pbuf));
    p2.setV2(true);
    rx = parseAll(p2, frame, n);
    CHECK(rx.count == 1 && rx.cmd == 0x01 && rx.payload.size() == 9);
    CHECK(memcmp(rx.payload.data(), "CELERCTL2", 9) == 0);

    p2.setV2(true);
    frame[n - 1] ^= 0xFF;  // corrompe o ultimo byte do payload
    rx = parseAll(p2, frame, n);
    CHECK(rx.count == 0);                 // CRC rejeita: nada entregue
    CHECK(p2.takeReject() == FrameParser::REJ_CRC);
    frame[n - 1] ^= 0xFF;

    // payload grande (limite do parser). A cauda vai a ZERO de proposito: o
    // TOO_BIG rejeita no comprimento e o parser re-escaneia os bytes do
    // payload como stream — lixo nao inicializado (ou 0x43 do padrao i*7)
    // podia re-sincronizar um frame falso e entregar count>1 de vez em
    // quando (flake 2/150 com ASLR; zero nunca tem MAGIC).
    for (size_t i = 0; i < sizeof(payload); i++) payload[i] = i < sizeof(pbuf) ? (uint8_t)(i * 7) : 0;
    n = build(frame, sizeof(frame), true, 0x07, payload, sizeof(pbuf));
    CHECK(n == 8 + sizeof(pbuf));
    p2.setV2(true);
    rx = parseAll(p2, frame, n);
    CHECK(rx.count == 1 && rx.payload.size() == sizeof(pbuf));
    CHECK(memcmp(rx.payload.data(), payload, sizeof(pbuf)) == 0);

    // payload acima do limite: rejeitado sem entregar
    n = build(frame, sizeof(frame), false, 0x07, payload, 4096);
    CHECK(n > 0);
    rx = parseAll(p1, frame, n);
    CHECK(rx.count == 0);
    CHECK(p1.takeReject() == FrameParser::REJ_TOO_BIG);

    // frame v2 com len 0 consome o CRC (nao deixa sujeira para o proximo)
    n = build(frame, sizeof(frame), true, 0x08, nullptr, 0);
    CHECK(n == 8);
    uint8_t two[16];
    size_t m = build(two, sizeof(two), true, 0x02, nullptr, 0);
    memcpy(frame + n, two, m);
    p2.setV2(true);
    rx = parseAll(p2, frame, n + m);
    CHECK(rx.count == 2);

    // ---- troca de buffer (HostLink sob demanda): pequeno ate o HELLO,
    // grande depois — inclusive trocando DENTRO do callback de entrega
    {
        uint8_t small[16];
        static uint8_t big[4096];
        FrameParser ps(small, sizeof(small));
        struct Swap { FrameParser* p; uint8_t* big; RxFrame rx; } sw{&ps, big, RxFrame()};
        auto swapFn = [](void* ctx, uint8_t cmd, const uint8_t* pl, uint16_t len) {
            Swap* s = (Swap*)ctx;
            onFrame(&s->rx, cmd, pl, len);
            if (cmd == 0x01) s->p->setBuffer(s->big, 4096);
        };
        n = build(frame, sizeof(frame), false, 0x07, payload, 1000);
        for (size_t i = 0; i < n; i++) ps.feed(frame[i], 0, swapFn, &sw);
        CHECK(sw.rx.count == 0 && ps.takeReject() == FrameParser::REJ_TOO_BIG);  // antes do HELLO
        memcpy(payload, "CELERCTL1", 9);
        n = build(frame, sizeof(frame), false, 0x01, payload, 9);
        size_t m2 = build(frame + n, sizeof(frame) - n, false, 0x07, payload, 1000);
        for (size_t i = 0; i < n + m2; i++) ps.feed(frame[i], 0, swapFn, &sw);
        CHECK(sw.rx.count == 2 && sw.rx.cmd == 0x07 && sw.rx.payload.size() == 1000);
        CHECK(memcmp(sw.rx.payload.data(), payload, 1000) == 0);
        ps.setBuffer(small, sizeof(small));  // fim de sessao: volta ao pequeno
        n = build(frame, sizeof(frame), false, 0x07, payload, 1000);
        sw.rx = RxFrame();
        for (size_t i = 0; i < n; i++) ps.feed(frame[i], 0, swapFn, &sw);
        CHECK(sw.rx.count == 0 && ps.takeReject() == FrameParser::REJ_TOO_BIG);
    }

    // ---- resync de silencio: frame cortado descartado, o proximo passa
    p2.setV2(true);
    n = build(frame, sizeof(frame), true, 0x05, payload, 16);
    // alimenta metade no instante 0...
    for (size_t i = 0; i < n / 2; i++) p2.feed(frame[i], 0, onFrame, &rx);
    rx = RxFrame();
    // ...outra metade 300ms depois: parser volta ao WANT_MAGIC
    for (size_t i = n / 2; i < n; i++) p2.feed(frame[i], 300000, onFrame, &rx);
    CHECK(rx.count == 0);

    // lixo antes do magic e ignorado (resync byte a byte)
    p2.setV2(true);
    n = build(frame, sizeof(frame), true, 0x03, payload, 8);
    uint8_t noisy[520];
    memset(noisy, 0x41, sizeof(noisy));
    memcpy(noisy + 500, frame, n);
    rx = parseAll(p2, noisy, 500 + n);
    CHECK(rx.count == 1 && rx.cmd == 0x03);

    // ---- fallback v2 -> v1: HELLO de host antigo numa sessao proto 2
    // host v1 manda [43 01 09 00]"CELERCTL1"; parser em v2 le "CELE" no
    // lugar do crc, devolve os bytes ao payload e cai para proto 1
    p2.setV2(true);
    uint8_t hello1[13] = {MAGIC, 0x01, 9, 0, 'C', 'E', 'L', 'E', 'R', 'C', 'T', 'L', '1'};
    rx = parseAll(p2, hello1, sizeof(hello1));
    CHECK(rx.count == 1 && rx.cmd == 0x01);
    CHECK(rx.payload.size() == 9 && memcmp(rx.payload.data(), "CELERCTL1", 9) == 0);
    CHECK(!p2.v2());  // sessao caiu para proto 1

    // frame v1 comum (nao-HELLO) numa sessao v2: o fallback "CELE" nao
    // vale — o frame fica pendente (4 bytes "roubados" pelo crc) e o
    // silencio de 250ms descarta; nada entregue, sessao intacta
    FrameParser p2b(pbuf, sizeof(pbuf));
    p2b.setV2(true);
    uint8_t stat1[13] = {MAGIC, 0x04, 9, 0, 'C', 'E', 'L', 'E', 'R', 'C', 'T', 'L', '1'};
    rx = parseAll(p2b, stat1, sizeof(stat1));
    CHECK(rx.count == 0);
    CHECK(p2b.v2());  // sessao permanece em proto 2
}

static void testFsJail() {
    s_perms = celer::PERM_FS;
    s_appPkg = "celeros.snake";
    // forma canonica: segmento inteiro, sem "//", "." ou ".."
    CHECK(fsPathCanonical("/local/x.txt"));
    CHECK(fsPathCanonical("/sd/"));
    CHECK(fsPathCanonical("/local"));
    CHECK(!fsPathAllowed("/local/storage"));
    CHECK(!fsPathAllowed("/local/storage/h_12345678/61"));
    CHECK(!fsWriteAllowed("/local/storage/h_12345678"));
    CHECK(fsPathAllowed("/local/storage2"));
    CHECK(!fsPathCanonical("/local/./wifi.txt"));
    CHECK(!fsPathCanonical("/local//wifi.txt"));
    CHECK(!fsPathCanonical("/local/data/../wifi.txt"));
    CHECK(!fsPathCanonical("/local/.."));
    CHECK(!fsPathCanonical("/sdcard/x"));
    CHECK(!fsPathCanonical("/dev/uart/0"));
    // arquivos do sistema (e o .tmp da escrita atomica)
    CHECK(!fsPathAllowed("/local/wifi.txt"));
    CHECK(!fsPathAllowed("/local/settings_pin2.bin"));
    CHECK(!fsPathAllowed("/local/ota_url.txt.tmp"));
    CHECK(fsPathAllowed("/local/x.txt"));
    // pastas de apps: leitura sim, escrita so "system"
    CHECK(fsPathAllowed("/local/apps/Settings/main.js"));
    CHECK(!fsWriteAllowed("/local/apps/Settings/main.js"));
    CHECK(!fsWriteAllowed("/sd/apps"));
    CHECK(fsWriteAllowed("/sd/appsX/a"));
    // modulos compartilhados (deps do hub): leitura livre (o require le),
    // escrita/remocao so "system" — trocar a engine ali e trocar o codigo
    // que outros apps carregam
    CHECK(fsPathAllowed("/local/modules/celeros.engine/1.0.0/celeros.engine.js"));
    CHECK(!fsWriteAllowed("/local/modules/celeros.engine/1.0.0/celeros.engine.js"));
    CHECK(!fsWriteAllowed("/local/modules"));
    CHECK(!fsTreeWriteAllowed("/local/modules/celeros.engine"));
    CHECK(fsWriteAllowed("/local/modulesX/a"));
    // appData: so a do proprio pacote
    CHECK(fsWriteAllowed("/local/data/celeros.snake/s.txt"));
    CHECK(!fsPathAllowed("/local/data/celeros.snak/x"));
    CHECK(!fsPathAllowed("/local/data/other/x"));
    // arvores: raizes e pastas de apps
    CHECK(!fsTreeAllowed("/local"));
    CHECK(!fsTreeAllowed("/local/"));
    CHECK(!fsTreeAllowed("/local/data"));
    CHECK(fsTreeAllowed("/sd"));
    CHECK(!fsTreeWriteAllowed("/sd"));
    CHECK(!fsTreeWriteAllowed("/local/apps/X"));
    CHECK(fsTreeWriteAllowed("/sd/music"));
    // "system" passa nas regras de dono, nunca na forma canonica
    s_perms = celer::PERM_SYSTEM;
    CHECK(fsPathAllowed("/local/wifi.txt"));
    CHECK(fsWriteAllowed("/local/apps/Settings/main.js"));
    CHECK(fsTreeWriteAllowed("/local"));
    CHECK(!fsPathAllowed("/local/./wifi.txt"));
    s_perms = 0;
}

static void testAlarmCalc() {
    setenv("TZ", "UTC0", 1);
    tzset();
    // formato ida e volta
    AlarmSpec a;
    a.hour = 7; a.minute = 5; a.days = 0x3E; a.enabled = true; a.label = "Trab|alho\n";
    std::string f = formatAlarm(a);
    CHECK(f == "07:05|62|1|Trabalho");
    AlarmSpec b;
    CHECK(parseAlarm(f, b));
    CHECK(b.hour == 7 && b.minute == 5 && b.days == 0x3E && b.enabled && b.label == "Trabalho");
    CHECK(parseAlarm("23:59|0|0|", b) && !b.enabled && b.label.empty());
    CHECK(!parseAlarm("24:00|0|1|x", b));
    CHECK(!parseAlarm("lixo", b));
    CHECK(f.size() <= 63 && formatAlarm(AlarmSpec{1, 2, 3, true, std::string(200, 'x')}).size() <= 63);

    // 2026-10-02 (sexta) 10:00:00 UTC
    const time_t fri10 = 1790935200;
    struct tm chk;
    gmtime_r(&fri10, &chk);
    CHECK(chk.tm_wday == 5 && chk.tm_hour == 10);
    AlarmSpec once{9, 0, 0, true, ""};
    CHECK(nextAlarmAfter(once, fri10) == fri10 + 23 * 3600);       // amanha 09:00
    AlarmSpec later{10, 30, 0, true, ""};
    CHECK(nextAlarmAfter(later, fri10) == fri10 + 1800);            // hoje 10:30
    AlarmSpec exact{10, 0, 0, true, ""};
    CHECK(nextAlarmAfter(exact, fri10) == fri10 + 24 * 3600);       // estritamente depois
    AlarmSpec weekdays{8, 0, 0x3E, true, ""};                       // seg..sex
    CHECK(nextAlarmAfter(weekdays, fri10) == fri10 + 2 * 86400 + 22 * 3600);  // segunda 08:00
    AlarmSpec sunday{8, 0, 0x01, true, ""};
    CHECK(nextAlarmAfter(sunday, fri10) == fri10 + 86400 + 22 * 3600);        // domingo 08:00
    AlarmSpec bad{25, 0, 0, true, ""};
    CHECK(nextAlarmAfter(bad, fri10) == 0);
}

static void testGbProto() {
    using namespace celer::gb;
    // linhas quebradas em varios writes + DLE + \r
    LineAssembler la(64);
    std::vector<std::string> lines;
    auto sink = [&](const std::string& l) { lines.push_back(l); };
    const char* p1 = "\x10GB({\"t\":\"no";
    const char* p2 = "tify\",\"id\":7})\r\nsetTime(1790935200);E.setTimeZone(-3.0);(s=>{})(1)\n";
    la.feed((const uint8_t*)p1, strlen(p1), sink);
    CHECK(lines.empty());
    la.feed((const uint8_t*)p2, strlen(p2), sink);
    CHECK(lines.size() == 2);
    Line a = classify(lines[0]);
    CHECK(a.kind == Kind::Gb && a.json == "{\"t\":\"notify\",\"id\":7}");
    Line b = classify(lines[1]);
    CHECK(b.kind == Kind::SetTime && b.epoch == 1790935200LL && b.hasTz && b.tzHours == -3.0f);
    CHECK(classify("print(1)").kind == Kind::Unknown);
    CHECK(classify("GB(nada)").kind == Kind::Unknown);
    // linha longa demais e descartada inteira, a seguinte passa
    lines.clear();
    std::string big(100, 'x');
    big += "\nGB({})\n";
    la.feed((const uint8_t*)big.data(), big.size(), sink);
    CHECK(lines.size() == 1 && lines[0] == "GB({})");
    // fusos
    CHECK(tzPosix(-3.0f) == "<-03>3");
    CHECK(tzPosix(0.0f) == "<+00>0");
    CHECK(tzPosix(5.5f) == "<+0530>-5:30");
    CHECK(tzPosix(-9.5f) == "<-0930>9:30");
    // texto do Android -> Latin-1 desenhavel
    CHECK(latin1Safe("Olá, João!", 64) == "Olá, João!");
    CHECK(latin1Safe("oi \xF0\x9F\x98\x80 tudo", 64) == "oi tudo");           // emoji some
    CHECK(latin1Safe("\xE2\x80\x9C" "disse" "\xE2\x80\x9D \xE2\x80\x94 ok\xE2\x80\xA6", 64) == "\"disse\" - ok...");
    CHECK(latin1Safe("linha1\nlinha2", 64) == "linha1 linha2");
    CHECK(latin1Safe("ação", 4) == "aç");                                     // nao parte o UTF-8
    CHECK(latin1Safe("\xC3", 8).empty());                                      // sequencia truncada
    CHECK(latin1Safe("\x80" "abc", 8) == "abc");
    CHECK(jsonStr("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\"");
}

static DeviceStats::Snapshot statsFixture() {
    DeviceStats::Snapshot s{};
    s.uptimeUs = 1234567890ULL;
    s.cpuFreqMHz = 240;
    s.heapFree = 100000; s.heapMin = 80000; s.heapLargest = 60000;
    s.intFree = 90000; s.intMin = 70000; s.intLargest = 50000;
    s.psramFree = 4000000; s.psramTotal = 8000000; s.psramMin = 3900000; s.psramLargest = 3000000;
    s.jsActive = true; s.jsLaunchFree = 180000; s.jsNowFree = 160000;
    s.jsAllocs = 500; s.jsAllocsPeak = 700;
    s.loopBusyUs = 1000; s.loopTotalUs = 10000;
    s.uiFrames = 20; s.uiPresents = 30; s.uiFrameUs = 40000; s.uiFrameUsMax = 8000;
    s.totalRunTimeUs = 999999;
    strcpy(s.tasks[0].name, "IDLE0");
    s.tasks[0].state = 'r'; s.tasks[0].prio = 0; s.tasks[0].stackFree = 900;
    s.tasks[0].runTimeUs = 500000;
    strcpy(s.tasks[1].name, "main");
    s.tasks[1].state = 'R'; s.tasks[1].prio = 1; s.tasks[1].stackFree = 12000;
    s.tasks[1].runTimeUs = 499999;
    s.taskCount = 2;
    return s;
}

// toJson do DeviceStats: a resposta KL_STATS inteira. Pura sobre a struct —
// aqui valida o formato e a degradacao graciosa quando o cap nao basta
// (task parcial volta para tras, "trunc":1, nunca JSON quebrado).
static void testDeviceStatsJson() {
    DeviceStats::Snapshot s = statsFixture();
    s.tasks[0].id = 42;
    s.svcBusyMsSum = 4294967297ULL;
    char buf[2048];
    size_t n = DeviceStats::toJson(s, buf, sizeof(buf));
    CHECK(n > 0 && n < sizeof(buf));
    std::string js(buf, n);
    CHECK(js.front() == '{' && js.back() == '}');
    CHECK(js.find("\"uptime_us\":1234567890") != std::string::npos);
    CHECK(js.find("\"cpu_mhz\":240") != std::string::npos);
    CHECK(js.find("\"psram_total\":8000000") != std::string::npos);
    CHECK(js.find("\"n\":\"IDLE0\"") != std::string::npos);
    CHECK(js.find("\"rt\":499999") != std::string::npos);
    CHECK(js.find("\"id\":42") != std::string::npos);
    CHECK(js.find("\"sum_ms\":4294967297") != std::string::npos);
    CHECK(js.find("\"stk\":12000") != std::string::npos);
    CHECK(js.find("\"trunc\":0") != std::string::npos);
    CHECK(js.find("\"allocs_peak\":700") != std::string::npos);
    CHECK(js.find("\"app1\":0") != std::string::npos);
    {
        auto app = s;
        app.jsActive = false;
        char status[2048];
        std::string idle(status, DeviceStats::toJson(app, status, sizeof(status)));
        CHECK(idle.find("\"app1\":0") != std::string::npos);
        app.nativeActive = true;
        std::string native(status, DeviceStats::toJson(app, status, sizeof(status)));
        CHECK(native.find("\"app1\":1") != std::string::npos);
        CHECK(native.find("\"js\":{\"active\":0,") != std::string::npos);
    }
    CHECK(js.find("\"low\":0") != std::string::npos);
    s.memLow = true;
    char lb[2048];
    size_t ln = DeviceStats::toJson(s, lb, sizeof(lb));
    CHECK(ln > 0);
    CHECK(std::string(lb, ln).find("\"low\":1") != std::string::npos);

    // caps cada vez maiores: JSON sempre fechado, nunca estoura o buffer
    for (size_t cap : {40u, 200u, 400u, 520u, 700u, 1000u}) {
        char small[1000];
        CHECK(cap <= sizeof(small));
        size_t m = DeviceStats::toJson(s, small, cap);
        CHECK(m > 0 && m < cap);
        CHECK(small[0] == '{' && small[m - 1] == '}');
    }
    // Nas bordas do fechamento, a falta de um byte descarta so o bloco
    // opcional ou a ultima task. O resumo nunca regride para o esqueleto.
    const size_t first = js.find("\"tasks\":[") + strlen("\"tasks\":[");
    for (size_t cap = first + sizeof("],\"trunc\":1}"); cap <= n; ++cap) {
        char small[2048];
        const size_t used = DeviceStats::toJson(s, small, cap);
        CHECK(used && used < cap && small[used - 1] == '}');
        CHECK(strstr(small, "\"tasks\":[") && strstr(small, "],\"trunc\":"));
    }
    // buffer impossivel: 0 (host descarta em vez de parsear lixo)
    char tiny[16];
    CHECK(DeviceStats::toJson(s, tiny, sizeof(tiny)) == 0);
    // sem tasks: lista vazia fecha certo
    DeviceStats::Snapshot e = statsFixture();
    e.taskCount = 0;
    char eb[600];
    size_t en = DeviceStats::toJson(e, eb, sizeof(eb));
    CHECK(en > 0 && std::string(eb, en).find("\"tasks\":[],\"trunc\":0") != std::string::npos);
}

static void testIdleDelay() {
    CHECK(PowerPolicy::litDelayMs(1999, false) == 5);
    CHECK(PowerPolicy::litDelayMs(2000, false) == 10);
    CHECK(PowerPolicy::litDelayMs(60000, true) == 5);
    using PowerPolicy::headlessDelayMs;
    CHECK(headlessDelayMs(false, false) == 20);
    CHECK(headlessDelayMs(true, false) == 10);
    CHECK(headlessDelayMs(false, true) == 5);
    CHECK(headlessDelayMs(true, true) == 5);

    struct Slot { uint32_t nextFire; } slots[8] = {};
    slots[0].nextFire = 120;
    slots[7].nextFire = 107;
    CHECK(celer::timerDelayMs(slots, 0, 100, 20) == 20);
    CHECK(celer::timerDelayMs(slots, 1, 100, 10) == 10);
    CHECK(celer::timerDelayMs(slots, 0x81, 100, 20) == 7);
    CHECK(celer::timerDelayMs(slots, 0x80, 107, 20) == 1);
    CHECK(celer::timerDelayMs(slots, 0x80, 108, 20) == 1);
    slots[0].nextFire = 3;
    CHECK(celer::timerDelayMs(slots, 1, UINT32_MAX - 3, 20) == 7);
    slots[0].nextFire = UINT32_MAX;
    CHECK(celer::timerDelayMs(slots, 1, 2, 20) == 1);
}

static void testJsHealth() {
    celer::ExecWindow app, service;
    app.renew(0);
    service.renew(0);
    CHECK(!service.timeout(250, 250));
    CHECK(service.timeout(251, 250));
    CHECK(!app.timeout(1000, 1000));
    CHECK(app.timeout(1001, 1000));
    service.renew(UINT32_MAX - 24);
    CHECK(!service.timeout(225, 250));
    CHECK(service.timeout(226, 250));
    CHECK(app.timeout(0, 1000));  // continua travado mesmo apos o wrap
    app.renew(0);
    CHECK(!app.timeout(0, 1000));
    CHECK(service.timeout(0, 250));
    celer::AppMemory mem;
    mem.allocated();
    mem.allocated();
    mem.released();
    CHECK(mem.live == 1 && mem.peak == 2);
    mem = {};
    CHECK(mem.live == 0 && mem.peak == 0 && mem.failures == 0);
}

static void testServiceHealth() {
    AppServices::ClockWatch clock;
    AppServices::Activity other;
    CHECK(!clock.stale(899));
    CHECK(clock.stale(900));
    clock.noteSuccess(901);
    for (unsigned sec = 902; sec <= 1801; ++sec) other.finish(sec * 1000, sec % 40);
    CHECK(other.callbacks == 900 && other.worstMs == 39 && other.lastMs == 1801000);
    CHECK(!clock.stale(1800) && clock.stale(1801));
    clock.noteSuccess(1802);
    CHECK(!clock.stale(1802));
    CHECK(clock.stale(4294968));  // millis ja deu a volta
    AppServices::HeapRetry retry;
    CHECK(retry.ready(0));
    retry.defer(UINT32_MAX - 99);
    CHECK(!retry.ready(899) && retry.ready(900));
}

// MemWatch::classify: limiares, bordas exatas e histerese (sem ESP-IDF).
static void testMemWatch() {
    using MemWatch::Level;
    const uint32_t k = 1024;
    CHECK(MemWatch::classify(20 * k, 8 * k, Level::Ok) == Level::Ok);
    CHECK(MemWatch::classify(9 * k, 8 * k, Level::Ok) == Level::Low);
    CHECK(MemWatch::classify(20 * k, 1 * k, Level::Ok) == Level::Low);
    // bordas exatas contam como Ok (comparacao estrita)
    CHECK(MemWatch::classify(10 * k, 2 * k, Level::Ok) == Level::Ok);
    // em Low, 12 KB ainda nao re-arma (precisa de 14 KB)
    CHECK(MemWatch::classify(12 * k, 8 * k, Level::Low) == Level::Low);
    // Oscilar em 2 KB nao deve alternar aviso e recuperacao a cada tick.
    CHECK(MemWatch::classify(14 * k, 2 * k, Level::Low) == Level::Low);
    CHECK(MemWatch::classify(14 * k, 3 * k - 1, Level::Low) == Level::Low);
    CHECK(MemWatch::classify(14 * k, 3 * k, Level::Low) == Level::Ok);
    CHECK(MemWatch::classify(15 * k, 1 * k, Level::Low) == Level::Low);
}

static std::vector<UI::DisplayMetrics> displayProfiles() {
    using M = UI::DisplayMetrics;
    std::vector<M> result;
    for (bool wide : {false, true}) {
        M m;
        m.measure(wide ? 1024 : 480, wide ? 600 : 480, wide ? 700 : 400);
        for (auto scale : {M::Compact, M::Normal, M::Large}) {
            for (auto labels : {M::Auto, M::SmallText, M::LargeText}) {
                m.configure(scale, labels);
                result.push_back(m);
            }
        }
    }
    return result;
}

static void testDisplayMetrics() {
    using M = UI::DisplayMetrics;
    M m;
    m.measure(0, 0, 0);
    CHECK(m.ppi == 0 && m.dpi == 160 && m.dp(48) == 48);
    m.measure(240, 320, 280);
    CHECK(m.ppi == 143);
    m.measure(480, 480, 400);
    CHECK(m.ppi == 170 && m.columns == 4 && m.rows == 3 && !m.wide);
    m.measure(1024, 600, 700);
    CHECK(m.ppi == 170 && m.widthDp == 963 && m.wide && m.columns == 6 && m.rows == 4);
    m.configure(M::Compact, M::Auto);
    CHECK(m.columns == 7 && m.rows == 4 && m.target == 51);
    m.configure(M::Large, M::Auto);
    CHECK(m.columns == 5 && m.rows == 3 && m.target == 61);
    m.configure(M::Normal, M::Auto);
    m.measure(2048, 1200, 700);
    CHECK(m.ppi == 339 && m.wide && m.columns == 6 && m.rows == 4);
    m.measure(1024, 600, 400);
    CHECK(m.ppi == 297 && !m.wide && m.columns < 6);
    m.measure(600, 1024, 700);
    CHECK(m.ppi == 170 && !m.wide && m.widthDp < m.heightDp);
    struct R { int x,y,w,h; };
    for (const auto& profile : displayProfiles()) {
        UI::HomeLayout<R> home{profile};
        UI::AppearanceLayout<R> prefs{profile};
        CHECK(profile.target >= 51 && profile.gridTop + profile.gridHeight + profile.footer == profile.h);
        CHECK(profile.gridHeight / profile.rows >= (profile.bigLabels ? 108 : 100));
        CHECK(profile.w / profile.columns >= (profile.bigLabels ? 112 : 88));
        CHECK(profile.bigLabels == (profile.labels == M::LargeText || (profile.labels == M::Auto &&
              (profile.wide ? profile.scale != M::Compact : profile.scale == M::Large))));
        auto check = [&](const std::vector<R>& rects) {
            for (size_t i = 0; i < rects.size(); ++i) {
                const auto a = rects[i];
                CHECK(a.x >= 0 && a.y >= 0 && a.x+a.w <= profile.w && a.y+a.h <= profile.h);
                CHECK(a.w >= profile.target && a.h >= profile.target);
                for (size_t j = 0; j < i; ++j) {
                    const auto b = rects[j];
                    CHECK(a.x+a.w <= b.x || b.x+b.w <= a.x || a.y+a.h <= b.y || b.y+b.h <= a.y);
                }
            }
        };
        std::vector<R> boxes;
        for (int i = 0; i < 12; ++i) boxes.push_back(home.slot(i));
        CHECK(home.slot(0).h >= 100 && home.slot(0).y >= profile.header);
        check(boxes);
        check({home.search()});
        boxes = {prefs.done()};
        for (int i = 0; i < UI::AppearanceLayout<R>::rows; ++i)
            for (int j = 0; j < (i < 2 ? 3 : 2); ++j) boxes.push_back(prefs.choice(i,j));
        check(boxes);
    }
}

static void testControlCenter() {
    struct Rect { int x, y, w, h; };
    using Layout = panels::Layout<Rect>;
    for (const auto& m : displayProfiles()) {
        const Layout g{m};
        for (bool expanded : {false, true}) {
            std::vector<Rect> controls{g.close(), g.toggle()};
            for (int i = 0; i < 4; ++i) controls.push_back(g.tile(i, expanded));
            if (expanded) {
                for (int i : {0, 1}) {
                    const auto card = g.meter(i);
                    controls.push_back(card);
                    for (bool mute : {false, true}) {
                        const auto r = g.track(i, mute);
                        CHECK(r.w > 100 && r.h >= m.target);
                        CHECK(r.x - g.sy(9) >= card.x && r.x + r.w + g.sy(9) <= card.x + card.w);
                        CHECK(r.y >= card.y + 28 && r.y + r.h < card.y + card.h);
                    }
                }
            } else {
                controls.push_back(g.clear());
                controls.push_back({0, g.listTop(), m.w, g.bottom() - g.listTop()});
            }
            for (size_t i = 0; i < controls.size(); ++i) {
                const auto a = controls[i];
                CHECK(a.x >= 0 && a.y >= 0 && a.x + a.w <= m.w && a.y + a.h <= m.h);
                CHECK(a.w >= m.target && a.h >= m.target);
                for (size_t j = 0; j < i; ++j) {
                    const auto b = controls[j];
                    CHECK(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
                }
            }
        }
        const int view = g.bottom() - g.listTop();
        const int top = 2 * g.rowHeight(false);
        CHECK(panels::reveal(0, top, g.rowHeight(true), view) == std::max(0, top + g.rowHeight(true) - view));
        CHECK(panels::reveal(top + 10, top, g.rowHeight(true), view) == top);
        CHECK(panels::reveal(0, 0, g.rowHeight(true), view) == 0);
    }
    using panels::Action;
    using panels::vertical;
    CHECK(vertical(false, true, true, false, true) == Action::None);
    CHECK(vertical(false, true, true, true, true) == Action::Expand);
    CHECK(vertical(false, false, true, true, true) == Action::None);
    CHECK(vertical(false, false, true, true, false) == Action::Close);
    CHECK(vertical(false, false, false, false, true) == Action::Close);
    CHECK(vertical(true, true, false, true, true) == Action::None);
    CHECK(vertical(true, false, false, true, true) == Action::Collapse);
    // Bandeira do Android: no fim de uma lista rolavel, arrastar para cima fecha.
    CHECK(vertical(false, false, true, false, true, true) == Action::Close);
    CHECK(vertical(false, false, true, false, true, false) == Action::None);
    CHECK(vertical(true, false, true, false, true, true) == Action::Collapse);
    CHECK(vertical(false, true, true, true, true, true) == Action::Expand);
}

static void testAppNavigation() {
    using Nav = AppNavigation;
    for (const auto& m : displayProfiles()) {
        Nav nav{};
        Nav::Button action;
        const int edge = 18 * m.h / 320;  // WatchPanels::edgeZone() = UI::sy(18)
        nav.reset(m.w, m.h, m.target, true, edge);
        CHECK(nav.visible(false) && !nav.visible(true));
        CHECK(nav.bar >= m.target && nav.pitch >= nav.bar);
        const int mid = m.w / 2, y = m.h - nav.bar/2;
        CHECK(nav.hit(mid, nav.top()-1) == Nav::None);
        CHECK(nav.hit(mid, nav.top()) == Nav::Home);
        for (int i = Nav::Back; i <= Nav::Recent; ++i) {
            const int x = nav.center(i);
            CHECK(nav.poll(true, x, y, false, 10, action) && nav.hot == i && action == Nav::None);
            CHECK(nav.poll(false, 0, 0, false, 55, action) && action == i);
            CHECK(!nav.poll(false, 0, 0, false, 60, action) && action == Nav::None);
        }
        // Cruzar para outro botao, voltar e soltar nao executa nenhum.
        CHECK(nav.poll(true, mid, y, false, 70, action));
        CHECK(nav.poll(true, nav.center(Nav::Back), y, false, 80, action));
        CHECK(nav.poll(true, mid, y, false, 90, action));
        CHECK(nav.poll(false, 0, 0, false, 100, action) && action == Nav::None);
        CHECK(!nav.poll(true, mid, nav.top()-1, false, 120, action));
        CHECK(!nav.poll(true, mid, y, false, 125, action));
        CHECK(!nav.poll(false, 0, 0, false, 130, action));
        // Faixa visivel: o canto sem botao tambem e do sistema (nunca do app).
        CHECK(nav.poll(true, 1, m.h - 1, false, 140, action) && nav.hot == Nav::None);
        CHECK(nav.poll(false, 0, 0, false, 150, action) && action == Nav::None);
        nav.reset(m.w, m.h, m.target, false, edge);
        CHECK(!nav.visible(false));
        CHECK(nav.poll(true, mid, m.h-1, false, 200, action));
        CHECK(nav.poll(true, mid, nav.top(), false, 220, action) && nav.visible(false));
        CHECK(nav.poll(false, 0, 0, false, 230, action) && action == Nav::None);
        CHECK(nav.poll(true, mid, y, false, 3200, action));
        nav.expire(6300);
        CHECK(nav.visible(false));
        CHECK(nav.poll(false, 0, 0, false, UINT32_MAX-999, action) && action == Nav::Home);
        nav.expire(1999);
        CHECK(nav.visible(false));
        nav.expire(2000);
        CHECK(!nav.visible(false));
        nav.backPending = true;
        CHECK(nav.takeBack() && !nav.takeBack());
        nav.reset(m.w, m.h, m.target, false, edge);
        CHECK(!nav.backPending && !nav.shown && !nav.backHandler);

        // Borda inferior INTEIRA revela (tablet Android: baixo e navegacao).
        nav.reset(m.w, m.h, m.target, false, edge);
        CHECK(nav.edge == edge && nav.edge <= nav.bar);
        for (int x : {1, m.w / 4, m.w / 2, 3 * m.w / 4, m.w - 1}) {
            for (int sy : {m.h - 1, m.h - edge}) {
                CHECK(nav.poll(true, x, sy, false, 4000, action) && action == Nav::None);
                CHECK(!nav.visible(false));  // so o pouso nao revela
                CHECK(nav.poll(true, x, sy - nav.bar/2, false, 4020, action) && nav.visible(false));
                CHECK(nav.poll(false, 0, 0, false, 4030, action) && action == Nav::None);
                nav.reset(m.w, m.h, m.target, false, edge);
            }
        }
        // Acima da zona o toque e do app; parado na zona, nao revela.
        CHECK(!nav.poll(true, m.w / 2, m.h - edge - 1, false, 4100, action));
        CHECK(!nav.poll(false, 0, 0, false, 4105, action));
        CHECK(nav.poll(true, 5, m.h - 1, false, 4110, action));
        CHECK(nav.poll(false, 0, 0, false, 4140, action) && action == Nav::None && !nav.visible(false));
        // Arrasto horizontal dentro da zona nao revela.
        CHECK(nav.poll(true, 5, m.h - 1, false, 4200, action));
        CHECK(nav.poll(true, 5 + nav.bar, m.h - 2, false, 4220, action) && !nav.visible(false));
        CHECK(nav.poll(false, 0, 0, false, 4230, action) && action == Nav::None);
        // Canvas nativo: a barra nunca e fixa, a zona e a mesma.
        nav.reset(m.w, m.h, m.target, true, edge);
        CHECK(!nav.visible(true));
        CHECK(nav.poll(true, m.w - 1, m.h - 1, true, 4300, action));
        CHECK(nav.poll(true, m.w - 1, m.h - 1 - nav.bar/2, true, 4320, action) && nav.visible(true));
        CHECK(nav.poll(false, 0, 0, true, 4330, action) && action == Nav::None);
    }
}

static void testBottomNavigation() {
    using launcher::Destination;
    launcher::BottomGesture gesture;
    CHECK(gesture.release(1200) == Destination::None);
    gesture.move(3, -59, 60, 1500);
    CHECK(gesture.release(1900) == Destination::None);
    gesture.move(75, -60, 60, 2000);
    CHECK(gesture.release(2400) == Destination::None);
    gesture.move(3, -65, 60, 2500);
    gesture.move(-5, -45, 60, 2750);
    CHECK(gesture.release(3100) == Destination::None);
    gesture.move(0, -60, 60, 3200);
    CHECK(gesture.release(3519) == Destination::Home);
    gesture.move(0, -60, 60, 4000);
    gesture.move(1, -100, 60, 4250);
    CHECK(gesture.release(4320) == Destination::Recent);
    CHECK(gesture.release(4800) == Destination::None);
    gesture.move(-20, -78, 60, UINT32_MAX - 199);
    CHECK(gesture.release(120) == Destination::Recent);
    struct Rect { int x, y, w, h; };
    using Layout = launcher::RecentLayout<Rect>;
    for (const auto& m : displayProfiles()) {
        const Layout layout{m};
        for (int count = 1; count <= 4; ++count) {
            for (int i = 0; i < count; ++i) {
                const Rect r = layout.card(i, count), x = layout.dismiss(r);
                CHECK(r.x >= 0 && r.x + r.w <= m.w);
                CHECK(r.y >= layout.clear().y + layout.clear().h && r.y + r.h < layout.home().y);
                CHECK(x.w >= m.target && x.x >= r.x + r.w/2 + 32 && x.x + x.w <= r.x + r.w);
                for (int j = 0; j < i; ++j) {
                    const Rect prev = layout.card(j, count);
                    CHECK(prev.x + prev.w <= r.x || prev.y + prev.h <= r.y);
                }
            }
        }
    }
}

static void testLauncherHome() {
    launcher::HomeModel home;
    std::vector<std::string> ids{"settings", "cad", "game", "/sd/tools.js", "clock", "wifi"};
    std::vector<std::string> names{"Ajustes", "Cróqui CAD", "Ação", "Ferramentas", "Relógio", "Wi-Fi"};
    auto refresh = [&](int n) {
        home.refresh(n, [&](int i) { return ids[i]; }, [&](int i) { return names[i]; });
    };
    // Chaves antigas, ordem invalida e uma unica gravacao por troca.
    std::map<std::string, std::string> prefs = {{"home_pin0","cad"}, {"home_pin1","game"},
        {"home_pin2","/sd/tools.js"}};
    auto read = [&](const char* k, const char* fallback) {
        return prefs.count(k) ? prefs[k] : std::string(fallback);
    };
    int writes = 0;
    auto write = [&](const char* k, const char* value) {
        ++writes;
        prefs[k] = value;
        return true;
    };
    auto fail = [](const char*, const char*) { return false; };
    for (const char* bad : {"", "013", "1123", "1234", "01230"}) {
        prefs["home_order"] = bad;
        home.loadPins(read);
        CHECK(home.order == "0123" && home.pins[2] == "/sd/tools.js" && home.pins[3] == "-");
    }
    refresh(5);
    CHECK(home.preview(0, 1, 1) == 2 && home.preview(1, 1, 1) == 1);
    CHECK(home.preview(0, 1, -1) == 1 && home.preview(3, 1, 3) == 1 && home.preview(0, 1, 3) == -1);
    CHECK(home.preview(0, 4, 0) == 4 && home.pinSlot(1) == 0 && home.pinSlot(4) == -1);
    CHECK(!home.savePin(-1, "game", write) && !home.savePin(4, "game", write));
    CHECK(!home.savePin(0, "game", fail) && !home.savePin(2, "clock", fail));
    CHECK(home.savePin(0, "cad", write) && writes == 0 && home.order == "0123");
    CHECK(home.savePin(1, "cad", write) && prefs["home_order"] == "1023" && writes == 1);
    home.loadPins(read);
    CHECK(home.pins[0] == "game" && home.pins[1] == "cad" && home.pins[2] == "/sd/tools.js");
    CHECK(home.savePin(3, "game", write) && writes == 2 && home.pins[0] == "-");
    CHECK(home.savePin(3, "clock", write) && writes == 3 && prefs["home_pin1"] == "clock");
    CHECK(home.savePin(1, "-", write) && writes == 4 && prefs["home_pin0"] == "-");
    home.loadPins(read);
    refresh(5);
    CHECK(home.pinSlot(4) == 3 && home.pinSlot(1) == -1 && home.pinSlot(2) == -1);
    home.pins = {"cad", "wifi", "/sd/tools.js", "ausente"};
    refresh(5);  // wifi no catalogo, fora da grade
    CHECK(home.pinSlot(1) == 0 && home.pinSlot(3) == 2 && home.pinSlot(-1) == 1);
    CHECK(home.recentCount == 0 && home.cells[0] == 0 && home.cells[1] == 2 && home.cells[2] == 4);
    home.remember("cad");
    home.remember("/sd/tools.js");
    home.remember("cad");
    home.query = "CROQUI";
    refresh(5);
    CHECK(home.recentCount == 2 && home.cells[0] == 1 && home.cells[1] == 3 && home.cells[2] == 0);
    CHECK(home.matches == 1 && home.results[0] == 1);
    std::swap(ids[0], ids[1]);
    std::swap(names[0], names[1]);
    refresh(3);
    CHECK(home.recentCount == 1 && home.cells[0] == 0 && home.cells[1] == 1);
    CHECK(home.cells[4] == 0 && home.cells[6] == -1);
    CHECK(home.matches == 1 && home.results[0] == 0);
    home.query = "acao";
    refresh(5);
    CHECK(home.matches == 1 && home.results[0] == 2);
    home.query = "Wi-Fi";
    refresh(5);
    CHECK(home.matches == 0);
    home.query = "A";
    refresh(5);
    CHECK(home.matches == 4 && home.results[3] == 3);
    refresh(0);
    CHECK(home.matches == 0 && home.recentCount == 0 && home.cells[0] == -1 && home.pinSlot(-1) == 0);
    for (int i = 0; i < 5; ++i) home.remember(ids[i]);
    refresh(5);
    CHECK(home.cells[0] == 4 && home.cells[3] == 1);
    home.recent = {};
    home.remember("game", "09:50");
    home.remember("clock", "09:52");
    home.remember("game", "09:54");
    home.remember("ausente", "09:55");
    refresh(5);
    CHECK(home.recentCount == 2 && home.recent[home.visible[0]].time == "09:54");
    home.dismiss(2);
    home.dismiss(-1);
    home.dismiss(1);
    refresh(5);
    CHECK(home.recentCount == 1 && home.recent[0].key == "ausente" && home.recent[1].key == "game");
    CHECK(home.pinSlot(0) == 0 && home.recent[2].key.empty());
    CHECK(home.cells[0] == 2 && home.cells[1] == 1 && home.cells[2] == 4 && home.cells[3] == -1);
    home.refresh(50, [](int i) { return std::to_string(i); }, [](int) { return "App"; });
    CHECK(home.matches == 50 && home.results[49] == 49);
    CHECK(launcher::fold("ÀÉÊÍÓÕÚÇ") == "aeeioouc");
}

static void testSettings() {
    using Settings::Type;
    const Settings::KeyDef* b = Settings::lookup("brightness");
    CHECK(b != nullptr && b->type == Type::Int);
    CHECK(Settings::parseInt(b->def, nullptr) == false);  // nullptr = recusa
    int def = 0;
    CHECK(Settings::parseInt(b->def, &def) && def == 100);
    CHECK(Settings::clampInt(*b, 0) == 5);
    CHECK(Settings::clampInt(*b, 200) == 100);
    CHECK(Settings::clampInt(*b, 50) == 50);
    CHECK(Settings::lookup("nao_existe") == nullptr);

    bool v = false;
    CHECK(Settings::parseBool("1", &v) && v);
    CHECK(Settings::parseBool("true", &v) && v);
    CHECK(Settings::parseBool("on", &v) && v);
    CHECK(Settings::parseBool("0", &v) && !v);
    CHECK(Settings::parseBool("", &v) && !v);
    CHECK(Settings::parseBool("false", &v) && !v);
    CHECK(Settings::parseBool("off", &v) && !v);
    CHECK(!Settings::parseBool("talvez", &v));

    int n = 0;
    CHECK(Settings::parseInt("42", &n) && n == 42);
    CHECK(Settings::parseInt("-5", &n) && n == -5);
    CHECK(!Settings::parseInt("", &n));
    CHECK(!Settings::parseInt("12x", &n));
    CHECK(!Settings::parseInt("1.5", &n));

    // Sanidade do manifesto: chave unica, default na faixa, min <= max.
    for (size_t i = 0; i < Settings::kKeyCount; ++i) {
        const Settings::KeyDef& d = Settings::kKeys[i];
        CHECK(Settings::lookup(d.key) == &d);  // lookup acha a primeira
        CHECK(d.min <= d.max);
        if (d.type == Type::Int) {
            int dv = 0;
            CHECK(Settings::parseInt(d.def, &dv));
            CHECK(dv >= d.min && dv <= d.max);
        } else if (d.type == Type::Bool) {
            bool dv = false;
            CHECK(Settings::parseBool(d.def, &dv));
        }
    }
}

// ---- MusicEngine (System.playMusic, API 25) ----
// O motor puro e o mesmo do device: compilacao (clamps + eventos em
// amostras) e renderizacao inteira/deterministica.
static void testMusicEngine() {
    using namespace MusicEngine;
    const uint32_t kRate = 16000;

    // musica valida: bateria + baixo, 8 semicolcheias por volta
    Song s;
    s.bpm = 120;   // semicolcheia = 125 ms = 2000 amostras
    s.loops = 2;
    s.nTracks = 2;
    s.tracks[0].drum = true;
    s.tracks[0].vol = 100;
    s.tracks[0].count = 4;
    s.tracks[0].notes[0] = {36, 2};
    s.tracks[0].notes[1] = {42, 2};
    s.tracks[0].notes[2] = {38, 2};
    s.tracks[0].notes[3] = {42, 2};
    s.tracks[1].wave = kWaveTri;
    s.tracks[1].vol = 90;
    s.tracks[1].count = 2;
    s.tracks[1].notes[0] = {40, 4};
    s.tracks[1].notes[1] = {47, 4};

    Compiled c;
    CHECK(compile(s, kRate, c));
    CHECK(c.nTracks == 2);
    CHECK(c.loopSamples == 8 * 2000);      // trilha mais longa manda
    CHECK(c.totalSamples == 2 * c.loopSamples);
    CHECK(c.loops == 2);
    // eventos do baixo: 2 notas, 4 semicolcheias cada
    CHECK(c.tracks[1].count == 2);
    CHECK(c.tracks[1].evs[0].start == 0);
    CHECK(c.tracks[1].evs[0].end == 4 * 2000);
    CHECK(c.tracks[1].evs[1].start == 4 * 2000);

    // clamps: bpm fora da faixa, loops altos demais (teto de 120 s corta),
    // midi > 96, duracao 0 -> 1
    Song bad = s;
    bad.bpm = 999;   // clampado a 200: semicolcheia = 75 ms = 1200 amostras
    bad.loops = 8;
    bad.tracks[1].notes[0] = {120, 0};
    Compiled cb;
    CHECK(compile(bad, kRate, cb));
    CHECK(cb.loops < 8 || cb.totalSamples <= kMaxTotalMs * kRate / 1000);
    CHECK(cb.tracks[1].evs[0].midi == 96);
    CHECK(cb.tracks[1].evs[0].end - cb.tracks[1].evs[0].start == 1200);  // len 0 -> 1

    // musica vazia (so pausas / sem trilhas): nao compila
    Song empty; empty.nTracks = 1; empty.tracks[0].count = 1; empty.tracks[0].notes[0] = {0, 4};
    Compiled ce;
    CHECK(!compile(empty, kRate, ce));

    // render: nota melodica produz som na regiao da nota
    Renderer r;
    r.reset(&c, 100);
    static int16_t buf[16000];
    r.render(buf, 16000);
    bool noteLoud = false;
    for (int i = 1000; i < 7000; i++)   // dentro da nota do baixo
        if (buf[i] > 500 || buf[i] < -500) noteLoud = true;
    CHECK(noteLoud);
    CHECK(r.pos == 16000);
    // mistura inteira/deterministica: dois renderers iguais, mesma saida
    Renderer r2;
    r2.reset(&c, 100);
    static int16_t buf2[16000];
    r2.render(buf2, 16000);
    CHECK(memcmp(buf, buf2, sizeof(buf)) == 0);

    // bateria: bumbo na 1a semicolcheia produz graves fortes
    r.reset(&c, 100);
    int16_t one[2000];
    r.render(one, 2000);
    bool kick = false;
    for (int i = 0; i < 2000; i++) if (one[i] > 1000 || one[i] < -1000) kick = true;
    CHECK(kick);

    // Chimbal isolado a 10%: ruido bipolar de ate 512 * 2000 / 1024.
    // A multiplicacao sem sinal saturava mesmo com o volume baixo.
    Song hat = s;
    hat.nTracks = 1;
    hat.tracks[0].vol = 60;
    hat.tracks[0].count = 1;
    hat.tracks[0].notes[0] = {42, 2};
    for (uint32_t rate : {16000u, 44100u}) {
        Compiled ch;
        CHECK(compile(hat, rate, ch));
        r.reset(&ch, 10);
        r.render(one, 2000);
        int lo = 0, hi = 0;
        for (auto v : one) {
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        CHECK(lo < 0 && hi > 0 && lo >= -600 && hi <= 600);
        r.master = 0;
        r.render(one, 2000);
        CHECK(std::all_of(one, one + 2000, [](int16_t v) { return v == 0; }));
    }

    // teto de amplitude: nunca estoura o int16
    Song loud = s;
    loud.nTracks = 1;
    loud.tracks[0].drum = false;
    loud.tracks[0].vol = 100;
    loud.tracks[0].count = 1;
    loud.tracks[0].notes[0] = {96, 8};
    Compiled cl;
    CHECK(compile(loud, kRate, cl));
    Renderer rl;
    rl.reset(&cl, 100);
    int16_t lb[8000];
    rl.render(lb, 8000);
    bool clipped = false;
    for (int i = 0; i < 8000; i++) {
        if (lb[i] > 24000 || lb[i] < -24000) clipped = true;
    }
    CHECK(!clipped);
}

// Handoff da musica (API 27): encodeSong/decodeSong compactos (caber numa
// mensagem da malha) e o seek do Renderer (retomar do meio, deterministico).
static void testMusicHandoff() {
    using namespace MusicEngine;

    // song CHEIA: 4 trilhas x 48 notas com timbres/volumes variados
    Song full;
    full.bpm = 160;
    full.loops = 4;
    full.nTracks = kMaxTracks;
    for (int t = 0; t < kMaxTracks; t++) {
        full.tracks[t].drum = (t == 3);
        full.tracks[t].wave = (uint8_t)(t % 4);
        full.tracks[t].vol = (uint8_t)(50 + t);
        full.tracks[t].count = kMaxNotes;
        for (int i = 0; i < kMaxNotes; i++)
            full.tracks[t].notes[i] = {(uint8_t)(36 + ((i * 5) % 60)), (uint8_t)(1 + i % 16)};
    }
    uint8_t buf[netframe::MSG_MAX];
    size_t len = encodeSong(full, buf, sizeof(buf));
    CHECK(len > 0 && len <= 403);  // 4 + 4x3 + 4x48x2 — cabe na msg da malha
    Song back;
    CHECK(decodeSong(buf, len, &back));
    CHECK(back.bpm == 160 && back.loops == 4 && back.nTracks == kMaxTracks);
    for (int t = 0; t < kMaxTracks; t++) {
        CHECK(back.tracks[t].drum == full.tracks[t].drum);
        CHECK(back.tracks[t].wave == full.tracks[t].wave);
        CHECK(back.tracks[t].vol == full.tracks[t].vol);
        CHECK(back.tracks[t].count == kMaxNotes);
    }
    CHECK(back.tracks[1].notes[47].midi == full.tracks[1].notes[47].midi);
    CHECK(back.tracks[1].notes[47].len16 == full.tracks[1].notes[47].len16);

    // round-trip por bytes: re-encode da decodificada e identica
    uint8_t buf2[netframe::MSG_MAX];
    size_t len2 = encodeSong(back, buf2, sizeof(buf2));
    CHECK(len2 == len && memcmp(buf, buf2, len) == 0);

    // lixo nao decoda: magic errado e truncado no meio
    buf[0] = 'X';
    CHECK(!decodeSong(buf, len, &back));
    buf[0] = kSongMagic;
    CHECK(!decodeSong(buf, 3, &back));
    CHECK(!decodeSong(buf, 10, &back));  // cortado dentro das notas

    // seek: duas instancias pulando para o mesmo ponto geram o MESMO
    // audio dali em diante, e a nota em curso soa (nao silencio)
    Song solo;
    solo.bpm = 120;
    solo.loops = 1;
    solo.nTracks = 1;
    solo.tracks[0].wave = kWaveSq;
    solo.tracks[0].vol = 80;
    solo.tracks[0].count = 2;
    solo.tracks[0].notes[0] = {69, 64};  // notas longas (64 s16 ~ 8 s a 120bpm)
    solo.tracks[0].notes[1] = {76, 64};
    constexpr uint32_t rate = 16000;
    Compiled c1, c2;
    CHECK(compile(solo, rate, c1));
    c2 = c1;
    Renderer a, b;
    a.reset(&c1, 90);
    b.reset(&c2, 90);
    b.seek(rate / 2);  // 500 ms: dentro da 1a nota
    int16_t ra[400], rb[400];
    a.render(ra, 400);
    b.render(rb, 400);
    CHECK(memcmp(ra, rb, sizeof(ra)) != 0);  // um comecou do zero, outro do meio
    Renderer d;
    d.reset(&c2, 90);
    d.seek(rate / 2);
    int16_t rd[400];
    d.render(rd, 400);
    CHECK(memcmp(rb, rd, sizeof(rb)) == 0);  // seek e deterministico
    bool sounding = false;
    for (int i = 0; i < 400; i++)
        if (rb[i] > 2000 || rb[i] < -2000) sounding = true;
    CHECK(sounding);  // a nota em curso soa (freqStep calculado no meio)

    // seek alem do fim: clampa no total (task encerra na hora)
    Renderer e;
    e.reset(&c2, 90);
    e.seek(c2.totalSamples + 9999);
    CHECK(e.pos == c2.totalSamples);
}

static void testCelerLink() {
    linkstate::Host host;
    CHECK(host.begin());
    CHECK(!host.begin() && !host.ready());
    host.fail(false);  // falta de RAM antes do init
    CHECK(host.begin());
    host.waiting();
    CHECK(!host.begin() && !host.ready());  // timeout do primeiro chamador
    host.synced();
    CHECK(!host.begin() && host.ready());
    host.waiting();  // reset do controlador nao autoriza outro init
    CHECK(!host.begin() && !host.ready());
    host.synced();
    CHECK(host.ready() && !host.begin());
    linkstate::Host broken;
    CHECK(broken.begin());
    broken.fail(true);
    CHECK(!broken.begin() && broken.failed() && !broken.ready());

    {
        linkstate::Procedure app;
        CHECK(app.held);
        { linkstate::Procedure usb; CHECK(!usb.held); }
        linkstate::Procedure shell;
        CHECK(!shell.held);  // a saida do USB nao libera o procedimento do app
    }
    { linkstate::Procedure usb; CHECK(usb.held); }

    linkstate::Discovery d{};
    d.observe(3, false, false);
    d.observe(8, false, true);
    CHECK(!d.valid());  // pair sem mensagens nao tem CCCD
    d.observe(5, true, false);
    d.observe(10, true, false);
    CHECK(d.valid() && d.message == 5 && d.pair == 8);
    d = {};
    d.observe(14, true, false);
    CHECK(d.valid() && d.pair == 0);  // peer v1
    d = {};
    d.observe(0xFFFF, true, false);
    CHECK(!d.valid());

    CelerLink::Peer peers[4]{};
    for (int i = 0; i < 4; ++i) {
        peers[i].name[0] = 'A' + i;
        peers[i].rssi = i == 3 ? -30 : -75;
    }
    linkstate::strongestFirst(peers, 4);
    CHECK(peers[0].name[0] == 'D' && peers[1].name[0] == 'A' && peers[2].name[0] == 'B');

    linkstate::Signal signal{};
    int reads = 0;
    for (uint32_t i = 0; i < 1000; i += 10) {
        if (signal.request(1, i)) ++reads;
    }
    CHECK(reads == 4);
    signal.value = -44;
    CHECK(signal.request(2, 999) && signal.value == 0);
    CHECK(signal.request(2, 0xffffff80u));
    CHECK(!signal.request(2, 121) && signal.request(2, 122));

    linkstate::Inbox<CelerLink::RX_DEPTH, CelerLink::MAX_MSG> rx{};
    uint8_t data[CelerLink::MAX_MSG]{}, out[sizeof(data)]{};
    size_t n = 0;
    rx.push(data, 0);
    rx.push(data, sizeof(data) + 1);
    CHECK(!rx.pop(out, sizeof(out), &n));
    for (int i = 0; i < 40; ++i) {
        data[0] = (uint8_t)i;
        rx.push(data, 1);
    }
    CHECK(rx.dropped == 32 && rx.count == 8);
    for (int i = 32; i < 40; ++i) {
        CHECK(rx.pop(out, sizeof(out), &n) && n == 1 && out[0] == i);
    }
    memset(data, 0xA5, sizeof(data));
    rx.push(data, sizeof(data));
    CHECK(rx.pop(out, sizeof(out), &n) && n == sizeof(data) && memcmp(data, out, n) == 0);
    rx.push(data, 4);
    rx.reset();
    CHECK(rx.dropped == 32 && !rx.pop(out, sizeof(out), &n));

    // A fila selada limpa inclusive a cauda de uma mensagem truncada ou substituida.
    linkstate::Inbox<2, CelerLink::MAX_SEALED, true> sealed{};
    sealed.push(data, CelerLink::MAX_SEALED);
    sealed.push(data, 9);
    sealed.push(data, 1);
    CHECK(sealed.dropped == 1 && sealed.slots[0].data[1] == 0);
    CHECK(sealed.pop(out, 2, &n) && n == 2 && sealed.slots[1].data[8] == 0);
    sealed.reset();
    CHECK(!sealed.count && sealed.slots[0].data[0] == 0);
}

static void testLinkWrite() {
    using namespace linkwifi;
    const uint8_t frame[] = {4, 1, 0, 3, 4};
    uint32_t ms = UINT32_MAX - 2;
    auto clock = [&] { return ms; };
    auto wait = [&] { ++ms; };
    size_t accepted = 0, step = 0;
    const int results[] = {kWait, 2, kWait, kWait, 1, 2};
    auto send = [&](const uint8_t* p, size_t n) {
        CHECK(p == frame + accepted && n == sizeof(frame) - accepted);
        if (step >= sizeof(results) / sizeof(*results)) return 0;
        const int r = results[step++];
        if (r > 0) accepted += r;
        return r;
    };
    CHECK(writeFrame(frame, sizeof(frame), send, clock, wait));
    CHECK(accepted == sizeof(frame) && ms == 0 && step == 6);

    // Um unico prazo, inclusive com progresso parcial e volta do relogio.
    ms = UINT32_MAX - 2;
    unsigned calls = 0;
    auto blocked = [&](const uint8_t*, size_t) {
        ++calls;
        return calls == 4 ? 1 : kWait;
    };
    CHECK(!writeFrame(frame, sizeof(frame), blocked, clock, wait));
    CHECK(calls == kWriteBudgetMs + 1);
    for (int status : {0, -2, 6}) {
        calls = 0;
        auto failed = [&](const uint8_t*, size_t) { ++calls; return status; };
        CHECK(!writeFrame(frame, sizeof(frame), failed, clock, wait) && calls == 1);
    }
}

// CelerNet v3 (NetFrame.h): quadro seguro — round-trip cifrado, ofuscacao,
// MIC adulterado, rede errada, relay sem recifrar, janela anti-replay, dedup
// e remontagem por seqZero (juntando copias). A cifra e FALSA (o PSA do
// firmware tem o self-test no device: shell "mesh selftest").
namespace fakenet {
struct Key { uint8_t k; };
uint8_t mixOf(const Key* key, const uint8_t n[13], const uint8_t* aad, size_t aadLen,
              const uint8_t* data, size_t len, int salt) {
    uint32_t h = 2166136261u ^ key->k ^ (uint32_t)salt;
    for (int i = 0; i < 13; i++) h = (h ^ n[i]) * 16777619u;
    for (size_t i = 0; i < aadLen; i++) h = (h ^ aad[i]) * 16777619u;
    for (size_t i = 0; i < len; i++) h = (h ^ data[i]) * 16777619u;
    return (uint8_t)(h ^ (h >> 8) ^ (h >> 16));
}
bool seal(void* ctx, const uint8_t n[13], const uint8_t* aad, size_t aadLen, const uint8_t* in, size_t len,
          uint8_t* out) {
    const Key* key = (const Key*)ctx;
    for (size_t i = 0; i < len; i++) out[i] = (uint8_t)(in[i] ^ key->k ^ n[i % 13]);
    for (int m = 0; m < 4; m++) out[len + m] = mixOf(key, n, aad, aadLen, in, len, m);
    return true;
}
bool open(void* ctx, const uint8_t n[13], const uint8_t* aad, size_t aadLen, const uint8_t* in, size_t len,
          uint8_t* out) {
    const Key* key = (const Key*)ctx;
    for (size_t i = 0; i < len; i++) out[i] = (uint8_t)(in[i] ^ key->k ^ n[i % 13]);
    for (int m = 0; m < 4; m++) {
        if (in[len + m] != mixOf(key, n, aad, aadLen, out, len, m)) return false;
    }
    return true;
}
void ecb(void* ctx, const uint8_t in[16], uint8_t out[16]) {
    const Key* key = (const Key*)ctx;
    for (int i = 0; i < 16; i++) out[i] = (uint8_t)(in[i] * 7 + key->k + i);
}
netframe::Cipher cipher(Key* k, uint8_t nid) {
    netframe::Cipher c;
    c.ctx = k;
    c.nid = nid;
    c.seal = seal;
    c.open = open;
    c.ecb = ecb;
    return c;
}
}  // namespace fakenet

static void testNetFrame() {
    using namespace netframe;
    // Repetidor a cada 3 s e HELLO intercalado: a rota direta expira
    // em 2 BEATs mesmo com o no vivo. Inclui a volta do contador de ms.
    for (uint32_t start : {0u, 0xfffff000u}) {
        Presence peer{};
        peer.observe(start, 1, -42, 6000);
        peer.observe(start + 3000, 2, -71, 6000);
        CHECK(peer.hops == 1 && peer.rssi == -42 && peer.lastMs == start + 3000);
        peer.lastMs = start + 5000;  // HELLO ESP-NOW
        CHECK(peer.routeMs == start);
        peer.observe(start + 6000, 2, -73, 6000);
        CHECK(peer.hops == 2 && peer.rssi == -73 && peer.routeMs == start + 6000);
        peer.observe(start + 6010, 1, -51, 6000);
        CHECK(peer.hops == 1 && peer.rssi == -51);
        peer.observe(start + 9010, 1, -50, 6000);
        peer.observe(start + 12010, 3, -80, 6000);
        CHECK(peer.hops == 1 && peer.rssi == -50 && peer.lastMs == start + 12010);
    }

    fakenet::Key ka{0x5A}, kb{0x3C};
    Cipher na = fakenet::cipher(&ka, 0x11), nb = fakenet::cipher(&kb, 0x22);
    Cipher nbSameNid = fakenet::cipher(&kb, 0x11);  // colisao de nid, chave diferente

    uint8_t buf[ADV_MAX];
    Frame f;
    f.type = TYPE_DATA;
    f.src = 0x1234;
    f.dst = 0xA1B2;
    f.seq = 0xABCDEF;
    f.ttl = 4;
    f.hops = 2;
    const uint8_t payload[DATA_MAX] = "0123456789ABCDE";
    f.dlen = DATA_MAX;
    f.data = payload;
    size_t n = encode(f, na, buf, sizeof(buf));
    CHECK(n == ADV_MAX);
    CHECK(buf[0] == 'C' && (buf[1] >> 4) == 3 && buf[2] == 0x11 && buf[3] == 0x42);
    // seq/src/dst nao aparecem em claro
    CHECK(!(buf[7] == 0x12 && buf[8] == 0x34 && buf[9] == 0xA1 && buf[10] == 0xB2));
    CHECK(memcmp(buf + HDR, payload, DATA_MAX) != 0);
    Frame g;
    uint8_t plain[DATA_MAX];
    int net = -1;
    Cipher both[2] = {nb, na};
    CHECK(decode(buf, n, both, 2, &g, plain, &net) && net == 1);
    CHECK(g.type == TYPE_DATA && g.src == 0x1234 && g.dst == 0xA1B2 && g.seq == 0xABCDEF);
    CHECK(g.ttl == 4 && g.hops == 2 && g.dlen == DATA_MAX && memcmp(g.data, payload, DATA_MAX) == 0);
    // outra rede (nid diferente) e chave errada com o mesmo nid: nao decifra
    CHECK(!decode(buf, n, &nb, 1, &g, plain, &net));
    CHECK(!decode(buf, n, &nbSameNid, 1, &g, plain, &net));
    // MIC adulterado / dado adulterado / cabecalho ofuscado adulterado
    uint8_t bad[ADV_MAX];
    memcpy(bad, buf, n); bad[n - 1] ^= 1;  CHECK(!decode(bad, n, &na, 1, &g, plain, &net));
    memcpy(bad, buf, n); bad[HDR] ^= 1;    CHECK(!decode(bad, n, &na, 1, &g, plain, &net));
    memcpy(bad, buf, n); bad[8] ^= 1;      CHECK(!decode(bad, n, &na, 1, &g, plain, &net));
    memcpy(bad, buf, n); bad[1] ^= 1;      CHECK(!decode(bad, n, &na, 1, &g, plain, &net));  // tipo no AAD
    // relay: so o byte de ttl/saltos muda e o quadro segue autenticando
    memcpy(bad, buf, n);
    CHECK(relayPatch(bad, n) && bad[3] == 0x33);
    CHECK(memcmp(bad + 4, buf + 4, n - 4) == 0);
    CHECK(decode(bad, n, &na, 1, &g, plain, &net) && g.ttl == 3 && g.hops == 3 && g.seq == 0xABCDEF);
    bad[3] = 0x10;
    CHECK(!relayPatch(bad, n));  // ttl 1 nao repete
    // rejeicoes de encode e lixo no ar
    Frame e = f; e.dlen = DATA_MAX + 1; CHECK(encode(e, na, buf, sizeof(buf)) == 0);
    e = f; e.ttl = 0;            CHECK(encode(e, na, buf, sizeof(buf)) == 0);
    e = f; e.ttl = TTL_MAX + 1;  CHECK(encode(e, na, buf, sizeof(buf)) == 0);
    e = f; e.seq = SEQ_MAX + 1;  CHECK(encode(e, na, buf, sizeof(buf)) == 0);
    CHECK(!looksLike(buf, HDR + MIC - 1));
    n = encode(f, na, buf, sizeof(buf));
    buf[1] = (uint8_t)((2 << 4) | TYPE_DATA);  // v2 no ar
    CHECK(!decode(buf, n, &na, 1, &g, plain, &net));
    // BEAT curto (1 byte de dados): mascara com menos de 7 bytes cifrados
    Frame bt;
    bt.type = TYPE_BEAT;
    bt.src = 0x0E0E;
    bt.seq = 1;
    const uint8_t caps = CAPS_MIC;
    bt.data = &caps;
    bt.dlen = 1;
    n = encode(bt, na, buf, sizeof(buf));
    CHECK(n == HDR + 1 + MIC && decode(buf, n, &na, 1, &g, plain, &net) && g.dlen == 1 && plain[0] == CAPS_MIC);

    // anti-replay: janela de 64 com reordenacao
    Rpl<4> rpl;
    CHECK(rpl.check(0, 0xAA, 100) == Rpl<4>::NEW);
    rpl.commit(0, 0xAA, 100, 1);
    CHECK(rpl.check(0, 0xAA, 100) == Rpl<4>::REPLAY);
    CHECK(rpl.check(0, 0xAA, 99) == Rpl<4>::NEW);     // chegou fora de ordem: vale
    rpl.commit(0, 0xAA, 99, 2);
    CHECK(rpl.check(0, 0xAA, 99) == Rpl<4>::REPLAY);
    rpl.commit(0, 0xAA, 180, 3);                       // janela andou
    CHECK(rpl.check(0, 0xAA, 116) == Rpl<4>::REPLAY);  // 64 atras: velho demais
    CHECK(rpl.check(0, 0xAA, 117) == Rpl<4>::NEW);
    CHECK(rpl.check(1, 0xAA, 100) == Rpl<4>::NEW);     // outra rede, outra janela
    for (uint16_t s = 1; s <= 4; s++) rpl.commit(2, s, 5, 10 + s);  // enche: recicla o mais velho
    CHECK(rpl.check(0, 0xAA, 180) == Rpl<4>::NEW);     // (0,AA) era o mais antigo
    // chave MAC (ESP-NOW): 48 bits nao colidem nos 16 de baixo
    Rpl<4, uint64_t> rm;
    rm.commit(0, 0x24A1600112ABull, 7, 1);
    CHECK(rm.check(0, 0x24A1600112ABull, 7) == (Rpl<4, uint64_t>::REPLAY));
    CHECK(rm.check(0, 0x30AE000112ABull, 7) == (Rpl<4, uint64_t>::NEW));

    // dedup por (src, seq)
    DedupRing<4> d;
    CHECK(!d.seen(1, 10) && d.seen(1, 10) && !d.seen(1, 11) && !d.seen(2, 10));

    // remontagem: 40 B em 3 fragmentos, 2 copias; seqs consecutivos
    uint8_t msg[40];
    for (int i = 0; i < 40; i++) msg[i] = (uint8_t)(i * 3);
    const uint8_t total = 3;
    const uint32_t seqZero = 500;
    Reassembler ra;
    uint8_t outMsg[MSG_MAX];
    size_t outLen = 0;
    auto chunkOf = [&](uint8_t i) { return msg + i * CHUNK_MAX; };
    auto lenOf = [&](uint8_t i) { return (uint8_t)(i + 1 < total ? CHUNK_MAX : 40 - CHUNK_MAX * (total - 1)); };
    // copia 0 perde o frag 1; a copia 1 traz o frag 1 com seq proprio
    CHECK(fragSeqZero(seqZero + 0, 0, total) == seqZero);
    CHECK(!ra.feed(7, fragSeqZero(500, 0, total), 0, total, chunkOf(0), lenOf(0), 1, outMsg, sizeof(outMsg), &outLen));
    CHECK(!ra.feed(7, fragSeqZero(502, 2, total), 2, total, chunkOf(2), lenOf(2), 2, outMsg, sizeof(outMsg), &outLen));
    const uint8_t idxCopy1 = (uint8_t)(1 | (1 << FRAG_COPY_SHIFT));
    CHECK(fragSeqZero(seqZero + total + 1, idxCopy1, total) == seqZero);
    CHECK(ra.feed(7, fragSeqZero(seqZero + total + 1, idxCopy1, total), idxCopy1, total, chunkOf(1), lenOf(1), 3,
                  outMsg, sizeof(outMsg), &outLen));
    CHECK(outLen == 40 && memcmp(outMsg, msg, 40) == 0);
    // a mesma mensagem nao remonta de novo (resto das copias)
    CHECK(!ra.feed(7, seqZero, 0, total, chunkOf(0), lenOf(0), 4, outMsg, sizeof(outMsg), &outLen));
    // fragmento perdido: o slot vence no prune
    Reassembler rb;
    CHECK(!rb.feed(8, 900, 0, total, chunkOf(0), lenOf(0), 0, outMsg, sizeof(outMsg), &outLen));
    rb.prune(10000, 6000);
    CHECK(!rb.feed(8, 900, 1, total, chunkOf(1), lenOf(1), 10001, outMsg, sizeof(outMsg), &outLen));
    CHECK(!rb.feed(8, 900, 2, total, chunkOf(2), lenOf(2), 10002, outMsg, sizeof(outMsg), &outLen));

    // Fragmentos truncados nao reservam os 4 slots. A mensagem seguinte
    // chega ao contrario, com o fim curto antes dos demais.
    Reassembler rc;
    for (int i = 0; i < 4; ++i) {
        CHECK(!rc.feed(1, 100 + i, 0, 3, msg, 1, i, outMsg, sizeof(outMsg), &outLen));
    }
    CHECK(!validFrag(fragSeqZero(1, 2, 3), 2, 3, 1));
    CHECK(!validFrag(100, 2, 3, 0));
    uint8_t full[MSG_MAX];
    for (size_t i = 0; i < MSG_MAX; ++i) full[i] = (uint8_t)i;
    for (int i = MAX_FRAGS - 1; i >= 0; --i) {
        CHECK(rc.feed(1, 200, i, MAX_FRAGS, full + i * CHUNK_MAX, CHUNK_MAX,
                      50 - i, outMsg, sizeof(outMsg), &outLen) == (i == 0));
    }
    CHECK(outLen == MSG_MAX && memcmp(outMsg, full, MSG_MAX) == 0);
    for (int i = 2; i >= 0; --i) {
        CHECK(rc.feed(1, 300, i, 3, chunkOf(i), lenOf(i), 60 - i,
                      outMsg, sizeof(outMsg), &outLen) == (i == 0));
    }
    CHECK(outLen == sizeof(msg) && memcmp(outMsg, msg, sizeof(msg)) == 0);
}

static void testNetTx() {
    nettx::Slots q;
    for (int i = 0; i < 96; ++i) CHECK(q.acquire() == i);
    CHECK(q.size() == 96 && q.acquire() == -1);
    q.each([&](int i) {
        if (i != 31 && i != 32 && i != 95) q.release(i);
    });
    CHECK(q.size() == 3);
    // Falha de cifra no ultimo quadro de 3 copias. Preserva os quadros
    // antigos e consome a reserva inteira, sem reciclar nonces.
    uint8_t msg[netframe::MSG_MAX] = {};
    uint32_t seq = 100;
    int pushed = 0;
    auto reserve = [&](int n) {
        const uint32_t first = seq;
        seq += n;
        return first;
    };
    auto failLast = [&](const netframe::Frame& f, uint32_t first, uint8_t copy) {
        CHECK(first == 100 && f.seq == first + pushed && copy == pushed / 31);
        CHECK(f.type == netframe::TYPE_FRAG && f.dlen == 16);
        CHECK(netframe::fragSeqZero(f.seq, f.data[0], f.data[1]) == first);
        return ++pushed < 93 && q.acquire() >= 0;
    };
    CHECK(!nettx::enqueue(q, msg, sizeof(msg), 3, reserve, failLast));
    CHECK(pushed == 93 && seq == 193 && q.size() == 3);
    std::vector<int> visited;
    q.each([&](int i) { visited.push_back(i); });
    CHECK(visited == (std::vector<int>{31, 32, 95}));
    CHECK(q.acquire() == 0);
    CHECK(!nettx::enqueue(q, msg, sizeof(msg), 3, reserve, failLast));
    CHECK(pushed == 93 && seq == 193 && q.size() == 4);  // sem vagas: nem reserva
    q = {};
    CHECK(nettx::enqueue(q, msg, 16, 2, reserve,
        [&](const netframe::Frame& f, uint32_t first, uint8_t copy) {
            CHECK(f.type == netframe::TYPE_DATA && f.seq == first && first == 193u + copy);
            CHECK(f.dlen == 16 && f.data == msg);
            return q.acquire() == copy;
        }));
    CHECK(q.size() == 2 && seq == 195);
    CHECK(nettx::enqueue(q, msg, 29, 1, reserve,
        [&](const netframe::Frame& f, uint32_t first, uint8_t copy) {
            CHECK(f.type == netframe::TYPE_FRAG && first == 195 && !copy && f.data[1] == 3);
            CHECK(f.dlen == (f.data[0] == 2 ? 3 : 16));
            return q.acquire() >= 0;
        }));
    CHECK(q.size() == 5 && seq == 198);

    nettx::Burst b;
    const auto old = b.begin(UINT32_MAX - 1009);
    CHECK(b.active() && b.pending() && !b.timedOut(UINT32_MAX - 10));
    CHECK(b.timedOut(UINT32_MAX - 9));
    b.rest(UINT32_MAX - 9);
    CHECK(!b.active() && b.resting(14) && !b.resting(15));
    const auto next = b.begin(16);
    b.complete(old);  // COMPLETE atrasado apos o watchdog
    CHECK(b.pending());
    b.complete(next);
    // O host pode reanunciar o Link antes que o tick recolha o burst.
    CHECK(b.active() && !b.pending());
    b.reset();
    const auto restart = b.begin(17);
    b.complete(next);
    CHECK(b.pending());
    b.complete(restart);
    CHECK(!b.pending());
    // A posse comeca antes do stop do Link. Se set_data ou start falha,
    // a malha precisa devolver o anunciante sem esperar pelo watchdog.
    b.begin(18);
    CHECK(b.pending());
    b.rest(18);
    CHECK(!b.pending() && !b.active() && b.resting(19));
}

static void testPackDirect() {
    DataLink::Rx rx{};
    rx.kind = DataLink::KIND_ENV;
    rx.len = 6;
    rx.sid = 7;
    rx.token = 1;
    CHECK(DataLink::forPack(rx, 1, 0));
    rx.token = 0xFF01;
    CHECK(!DataLink::forPack(rx, 1, 0));
    CHECK(DataLink::forPack(rx, 1, 0xFF01));
    rx.net = 1;
    CHECK(!DataLink::forPack(rx, 1, 0xFF01));
    rx.net = 0;
    rx.token = 0x1FF01;
    CHECK(!DataLink::forPack(rx, 1, 0xFF01));
    rx.token = 1;
    rx.sid = 1;
    CHECK(!DataLink::forPack(rx, 1, 0));
    rx.sid = 7;
    rx.kind = DataLink::KIND_CTRL;
    CHECK(!DataLink::forPack(rx, 1, 0));
}

// System.sfx (API 32): voz de efeito misturada por cima da trilha
static void testSfxVoice() {
    using namespace MusicEngine;
    SfxVoice v;
    const SfxTone mel[] = {{880, 10}, {0, 5}, {440, 10}};
    CHECK(v.load(mel, 3, 44100) == 3);
    CHECK(v.active());
    // 25 ms a 44,1 kHz = 1102 amostras (441 + 220 + 441)
    int n = 0, nonzero = 0, pauseNonzero = 0;
    while (v.active() && n < 5000) {
        const int32_t s = v.next();
        if (s != 0) nonzero++;
        if (n >= 445 && n < 657 && s != 0) pauseNonzero++;  // miolo da pausa
        if (s > 256 || s < -256) nonzero = -100000;          // fora da faixa
        n++;
    }
    CHECK(n == 441 + 220 + 441);
    CHECK(nonzero > 800);
    CHECK(pauseNonzero == 0);
    CHECK(!v.active());
    CHECK(v.next() == 0);

    // clamps: freq fora da faixa pula, ms > 1000 corta, total 3 s
    const SfxTone ruim[] = {{5, 100}, {30000, 100}, {500, 5000}, {600, 1000},
                            {700, 1000}, {800, 1000}, {900, 50}};
    CHECK(v.load(ruim, 7, 16000) == 3);   // 500(1000) 600(1000) 700(1000) = 3 s
    CHECK(v.tones[0].ms == 1000);
    CHECK(v.load(nullptr, 3, 44100) == 0);
    CHECK(v.load(mel, 3, 1000) == 0);     // taxa absurda

    // mix: trilha abaixa (sidechain) e o efeito soma; nunca estoura
    int16_t buf[64];
    for (int i = 0; i < 64; i++) buf[i] = 20000;
    const SfxTone alto[] = {{1000, 100}};
    v.load(alto, 1, 44100);
    v.mix(buf, 64, 100 * 200);
    bool okRange = true, ducked = false;
    for (int i = 0; i < 64; i++) {
        if (buf[i] > 24000 || buf[i] < -24000) okRange = false;
        if (buf[i] < 20000) ducked = true;
    }
    CHECK(okRange);
    CHECK(ducked);
    // sem efeito ativo o mix nao toca no bloco
    v.stop();
    for (int i = 0; i < 64; i++) buf[i] = 1234;
    v.mix(buf, 64, 20000);
    CHECK(buf[0] == 1234 && buf[63] == 1234);
}

// K do quadro (FrameSprite::kMaxDirty = 32): estrelas/poeira espalhadas
// (30 pixels pela tela) continuam caixas PEQUENAS — com 8 vagas elas viravam
// uniões de quase a tela inteira e o present empurrava ~200 mil px por
// quadro (Supernova, bancada 2026-10-18)
static void testDirtyRectsScattered() {
    celer::DirtyRects<32> d;
    celer::ClippedRect out[32];
    for (int i = 0; i < 30; i++) {
        const int x = (i * 97) % 470, y = (i * 61) % 470;
        d.add(x, y, x, y);
    }
    const int n = d.take(out, 480, 480);
    long area = 0;
    for (int k = 0; k < n; k++) area += (long)(out[k].r - out[k].l + 1) * (out[k].b - out[k].t + 1);
    CHECK(n > 1);
    CHECK(area < 480L * 480L / 10);   // < 10% da tela (com K=8 dava 44%)

    // Grade cheia + indicador isolado: antes movimentava 128548 pixels.
    for (int i = 0; i < 32; ++i) {
        const int x = (i % 8) * 20, y = (i / 8) * 20;
        d.add(x, y, x + 7, y + 7);
    }
    d.add(450, 450, 457, 457);
    const int grid = d.take(out, 480, 480);
    area = 0;
    for (int i = 0; i < grid; ++i)
        area += (out[i].r - out[i].l + 1) * (out[i].b - out[i].t + 1);
    CHECK(area <= 2304);
    for (int i = 0; i <= 32; ++i) {
        const int x = i == 32 ? 450 : (i % 8) * 20;
        const int y = i == 32 ? 450 : (i / 8) * 20;
        bool covered = false;
        for (int k = 0; k < grid; ++k)
            covered |= out[k].l <= x && out[k].r >= x + 7 && out[k].t <= y && out[k].b >= y + 7;
        CHECK(covered);
    }

    for (int i = 0; i < 480; i++) d.add(i, i, i, i);
    const int diagonal = d.take(out, 480, 480);
    area = 0;
    for (int k = 0; k < diagonal; k++) area += (out[k].r - out[k].l + 1) * (out[k].b - out[k].t + 1);
    CHECK(area < 480L * 480L / 10);
    for (int i = 0; i < 480; i++) {
        bool covered = false;
        for (int k = 0; k < diagonal; k++)
            covered |= out[k].l <= i && out[k].r >= i && out[k].t <= i && out[k].b >= i;
        CHECK(covered);
    }
}

static void testTextLayout() {
    using namespace kui::textLayout;
    size_t measured = 0;
    auto width = [&](const char* text) {
        int glyphs = 0;
        for (; *text; ++text) {
            if (((uint8_t)*text & 0xC0) != 0x80) glyphs++;
            measured++;
        }
        return glyphs;
    };
    CHECK(wrap("", 8, 4, width).empty());
    CHECK(wrap("abc", 8, 0, width).empty());
    CHECK(wrap("um  dois três", 5, 4, width) == (std::vector<std::string>{"um ", "dois", "três"}));
    CHECK(wrap("éíó", 1, 3, width) == (std::vector<std::string>{"é", "í", "ó"}));
    CHECK(wrap("Ação", 0, 3, width) == (std::vector<std::string>{"A", "ç", ""}));
    CHECK(ellipsize("Ação e café", 5, width) == "Açã..");
    CHECK(ellipsize("abc", 1, width) == ".");
    measured = 0;
    CHECK(wrap(std::string(16384, 'x'), 12, 2, width) ==
          (std::vector<std::string>{std::string(12, 'x'), std::string(10, 'x') + ".."}));
    CHECK(measured < 512);  // o custo acompanha as linhas visiveis
}

// FrameSprite: varias caixas sujas no lugar da uniao (tremor da 4848)
static void testDirtyRects() {
    celer::DirtyRects<8> d;
    celer::DirtyRect out[8];
    CHECK(d.take(out, 480, 480) == 0);

    // A reducao para 16 bits so ocorre DEPOIS de recortar ao painel.
    celer::ClippedRect clipped[8];
    d.add(-70000, -70000, 0, 0);
    d.add(65000, 64000, 90000, 80000);
    d.add(70000, 200, 71000, 500);
    CHECK(d.take(clipped, UINT16_MAX, UINT16_MAX) == 2);
    CHECK(clipped[0].l == 0 && clipped[0].t == 0 && clipped[0].r == 0 && clipped[0].b == 0);
    CHECK(clipped[1].l == 65000 && clipped[1].t == 64000 && clipped[1].r == 65534 && clipped[1].b == 65534);
    CHECK(!d.any());

    // dois sprites em cantos opostos: 2 caixas, nao o vidro inteiro
    d.add(0, 0, 31, 31);
    d.add(440, 440, 479, 479);
    CHECK(d.count() == 2);
    CHECK(d.touchesAbove(10));
    int n = d.take(out, 480, 480);
    CHECK(n == 2);
    CHECK(!d.any());

    // Moldura de 1 px: os cantos se tocam; enviar o miolo vazio estourava
    // o orcamento do quadro. Cada lado inteiro tem que chegar ao vidro.
    d.add(0, 0, 479, 0);
    d.add(479, 0, 479, 479);
    d.add(0, 479, 479, 479);
    d.add(0, 0, 0, 479);
    n = d.take(out, 480, 480);
    int pixels = 0;
    for (int i = 0; i < n; i++) pixels += (out[i].r - out[i].l + 1) * (out[i].b - out[i].t + 1);
    CHECK(n == 4 && pixels == 4 * 480);
    auto containsSide = [&](int l, int t, int r, int b) {
        for (int i = 0; i < n; i++) {
            if (out[i].l == l && out[i].t == t && out[i].r == r && out[i].b == b) return true;
        }
        return false;
    };
    CHECK(containsSide(0, 0, 479, 0) && containsSide(479, 0, 479, 479));
    CHECK(containsSide(0, 479, 479, 479) && containsSide(0, 0, 0, 479));

    d.add(0, 0, 479, 0);
    d.add(0, 7, 479, 7);         // seis linhas inteiras de espaco: duas transferencias
    CHECK(d.take(out, 480, 480) == 2);

    // vizinhas (gap < 8) e sobrepostas fundem; contida nao cria caixa
    d.add(100, 100, 120, 120);
    d.add(125, 100, 140, 120);   // 4 px de folga: funde
    d.add(105, 105, 110, 110);   // contida
    CHECK(d.count() == 1);
    n = d.take(out, 480, 480);
    CHECK(n == 1 && out[0].l == 100 && out[0].r == 140);

    // cascata: uma caixa que cresce engole as que passou a tocar
    d.add(0, 0, 10, 10);
    d.add(40, 0, 50, 10);
    d.add(80, 0, 90, 10);
    CHECK(d.count() == 3);
    d.add(5, 0, 85, 10);         // ponte entre as tres
    CHECK(d.count() == 1);
    d.clear();

    // estouro de K: funde na que menos cresce, nunca perde area
    for (int i = 0; i < 12; i++) d.add(i * 40, i * 40, i * 40 + 4, i * 40 + 4);
    CHECK(d.count() <= 8);
    n = d.take(out, 480, 480);
    bool covered = true;
    for (int i = 0; i < 12; i++) {
        const int x = i * 40 + 2, y = i * 40 + 2;
        bool in = false;
        for (int k = 0; k < n; k++)
            if (x >= out[k].l && x <= out[k].r && y >= out[k].t && y <= out[k].b) in = true;
        if (!in) covered = false;
    }
    CHECK(covered);

    // recorte ao painel + caixas que ja cobrem a uniao saem como 1 push
    d.add(-20, -20, 300, 479);
    d.add(310, 0, 600, 479);
    n = d.take(out, 480, 480);
    CHECK(n == 1 && out[0].l == 0 && out[0].t == 0 && out[0].r == 479 && out[0].b == 479);

    d.markAll(480, 480);
    CHECK(d.count() == 1);
    d.add(10, 10, 20, 20);       // caminho quente: contida na ultima
    CHECK(d.count() == 1);
}

// deps.json (API 30): o parser antigo devolvia 0 pares para qualquer objeto
static void testJsonMap() {
    JsonStringPair p[8];
    int n = celer::parseJsonStringMap("{\"celeros.engine\": \"1.2.0\", \"celeros.physics\": \"1.3.0\"}", p, 8);
    CHECK(n == 2);
    CHECK(p[0].key == "celeros.engine" && p[0].value == "1.2.0");
    CHECK(p[1].key == "celeros.physics" && p[1].value == "1.3.0");
    n = celer::parseJsonStringMap("{\"a\":\"1\",\"b\":\"2\"}", p, 8);   // compacto
    CHECK(n == 2 && p[1].key == "b" && p[1].value == "2");
    n = celer::parseJsonStringMap("{\n  \"a\": 3,\n  \"b\": {\"x\": 1},\n  \"c\": \"ok\"\n}", p, 8);
    CHECK(n == 1 && p[0].key == "c" && p[0].value == "ok");   // nao-strings pulados
    n = celer::parseJsonStringMap(R"({"meta":{"x":"}"},"b":"2"})", p, 8);
    CHECK(n == 1 && p[0].key == "b" && p[0].value == "2");
    CHECK(celer::parseJsonStringMap("{}", p, 8) == 0);
    CHECK(celer::parseJsonStringMap("", p, 8) == 0);
    CHECK(celer::parseJsonStringMap("{\"a\":\"1\",\"b\":\"2\",\"c\":\"3\"}", p, 2) == 2);   // teto
    n = celer::parseJsonStringMap("{\"k\\\"q\": \"v\"}", p, 8);   // aspa escapada na chave
    CHECK(n == 1 && p[0].value == "v");
    CHECK(celer::parseJsonStringMap("{\"a\":\"1\"", p, 8) == 1);   // truncado: o que deu
}

// Corpo rigido (API 33): o mesmo header do System.rigid* — pilha estavel
// que dorme, tiro que derruba sem atravessar, anti-tunel e indice estavel
static void testRigid2D() {
    using namespace celer::rigid;
    static World W;
    worldInit(&W, 10);
    int chao = addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
    CHECK(chao == 0);
    float y = 260;
    int ids[9];
    for (int f = 0; f < 3; f++) {
        ids[f * 3] = addBody(&W, BOX, 200, y - 15, 3, 15, 0, 1, 0.7f, 0.1f);
        ids[f * 3 + 1] = addBody(&W, BOX, 236, y - 15, 3, 15, 0, 1, 0.7f, 0.1f);
        ids[f * 3 + 2] = addBody(&W, BOX, 218, y - 33, 24, 3, 0, 1, 0.7f, 0.1f);
        y -= 36;
    }
    int bola = addBody(&W, CIRCLE, 218, y - 7, 7, 7, 0, 0.6f, 0.6f, 0.2f);
    CHECK(bola == 10);
    for (int t = 0; t < 120; t++) step(&W, 1 / 30.f, 0, 400, 12);
    float maxDy = 0;
    int acordados = 0;
    y = 260;
    for (int f = 0; f < 3; f++) {
        float d1 = fabsf(W.bodies[ids[f * 3]].y - (y - 15));
        float d2 = fabsf(W.bodies[ids[f * 3 + 2]].y - (y - 33));
        if (d1 > maxDy) maxDy = d1;
        if (d2 > maxDy) maxDy = d2;
        y -= 36;
    }
    for (int i = 1; i <= 10; i++) acordados += W.bodies[i].awake;
    CHECK(maxDy < 1.0f);          // torre de pe (compressao ~ slop)
    CHECK(acordados == 0);        // e dormindo
    CHECK(fabsf(W.bodies[bola].y - (y - 7)) < 1.0f);

    int pedra = addBody(&W, CIRCLE, 40, 200, 6, 6, 0, 3, 0.6f, 0.3f);
    setBody(&W, pedra, 40, 200, 0, 420, -40, 0);
    float hitMax = 0;
    for (int t = 0; t < 30; t++) {
        step(&W, 1 / 30.f, 0, 400, 12);
        for (int i = 1; i <= 10; i++) if (W.bodies[i].hit > hitMax) hitMax = W.bodies[i].hit;
    }
    CHECK(hitMax > 1000);         // impacto vira impulso p/ o dano
    CHECK(W.bodies[pedra].x < 330);
    int caidos = 0;
    for (int i = 1; i <= 9; i++) if (fabsf(W.bodies[i].a) > 0.5f) caidos++;
    CHECK(caidos >= 3);           // o tiro derrubou de verdade
    for (int t = 0; t < 300; t++) step(&W, 1 / 30.f, 0, 400, 12);
    acordados = 0;
    for (int i = 1; i < W.nBodies; i++) acordados += W.bodies[i].awake;
    CHECK(acordados == 0);        // escombro assenta e dorme (sem tremor eterno)

    // anti-tunel: tabua estatica de 5 x pedra a 900 u/s
    static World T;
    worldInit(&T, 10);
    addBody(&T, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
    addBody(&T, BOX, 150, 230, 2.5f, 30, 0, 0, 0.5f, 0);
    int q = addBody(&T, CIRCLE, 40, 230, 5, 5, 0, 3, 0.5f, 0.2f);
    setBody(&T, q, 40, 230, 0, 900, 0, 0);
    int subMax = 0;
    for (int t = 0; t < 30; t++) {
        int sub = step(&T, 1 / 30.f, 0, 400, 12);
        if (sub > subMax) subMax = sub;
    }
    CHECK(T.bodies[q].x < 150);
    CHECK(subMax > 4);            // sub-passos subiram com a pedra rapida

    // indice estavel: remover libera o slot, o add reaproveita; remover
    // acorda o mundo (o que estava em cima cai)
    CHECK(removeBody(&W, ids[4]));
    CHECK(!removeBody(&W, ids[4]));
    CHECK(addBody(&W, BOX, 10, 10, 2, 2, 0, 1, 0.5f, 0) == ids[4]);
    CHECK(addBody(&W, BOX, 0, 0, 0, 2, 0, 1, 0.5f, 0) == -1);   // medida invalida

    // setBody (teleporte) acorda quem estava em cima do ANTIGO lugar: pilha
    // dormida nao tem arbitro nenhum (a fase larga pula par todo dormindo e
    // o contato morre na compactacao), entao acordar so os parceiros de
    // arbitro nao pegaria o carona — o vizinho e achado por proximidade
    static World S;
    worldInit(&S, 10);
    int suporte = addBody(&S, BOX, 160, 200, 40, 10, 0, 0, 0.7f, 0);
    int carona = addBody(&S, BOX, 160, 180, 10, 10, 0, 1, 0.7f, 0);
    for (int t = 0; t < 120; t++) step(&S, 1 / 30.f, 0, 400, 12);
    CHECK(!S.bodies[carona].awake);      // assentou em cima do suporte e dormiu
    CHECK(S.nArb == 0);                  // sem arbitro: o par e todo dormente
    float ySono = S.bodies[carona].y;
    CHECK(setBody(&S, suporte, 400, 300, 0, 0, 0, 0));  // suporte sai de baixo
    CHECK(S.bodies[carona].awake);       // acordou na hora do teleporte
    for (int t = 0; t < 120; t++) step(&S, 1 / 30.f, 0, 400, 12);
    CHECK(S.bodies[carona].y > ySono + 40);   // e caiu de verdade (sem flutuar)

    // cache de cos/sin (so quem girou recalcula) e do raio envolvente: o
    // cache sempre vale para o angulo ca, parado/estatico fica no angulo
    // atual, e o teleporte com giro novo e' visto no proximo sub-passo
    bool cacheOk = true;
    for (int i = 0; i < S.nBodies; i++) {
        const Body& b = S.bodies[i];
        if (!b.alive) continue;
        if (b.c != cosf(b.ca) || b.s != sinf(b.ca)) cacheOk = false;
        if (b.shape == BOX && b.br != sqrtf(b.hw * b.hw + b.hh * b.hh)) cacheOk = false;
        if ((!b.awake || b.invM == 0) && b.ca != b.a) cacheOk = false;
    }
    CHECK(cacheOk);
    CHECK(setBody(&S, suporte, 400, 300, 0.7f, 0, 0, 0));
    step(&S, 1 / 30.f, 0, 400, 12);
    CHECK(fabsf(S.bodies[suporte].c - cosf(S.bodies[suporte].ca)) < 1e-7f &&
          fabsf(S.bodies[suporte].ca - 0.7f) < 0.05f);
}

// Martelo do Rigid2D: sequencias adversarias (remove/setBody teleporte/
// steps criando e destruindo contatos) num mundo denso, milhares de
// ciclos com PRNG semeado (deterministico). Confere APOS CADA mutacao e
// CADA step: arbitros estritamente ordenados por (a,b) sem duplicata,
// apontando so pra corpo vivo, dentro do teto — e nenhum corpo vivo com
// posicao/velocidade nao-finitas (o veneno que acordaria o mundo para
// sempre). Acha quebra do findArb binario (busca em array nao ordenado
// criava arbitro duplicado do mesmo par)
static void testRigid2DHammer() {
    using namespace celer::rigid;
    static World W;
    worldInit(&W, 10);
    // cenario: arena fechada densa — chao, teto e paredes estaticas
    addBody(&W, BOX, 120, 310, 240, 10, 0, 0, 0.7f, 0);
    addBody(&W, BOX, 120, -10, 240, 10, 0, 0, 0.7f, 0);
    addBody(&W, BOX, -10, 150, 10, 320, 0, 0, 0.7f, 0);
    addBody(&W, BOX, 250, 150, 10, 320, 0, 0, 0.7f, 0);
    auto addRandom = [&]() {
        uint32_t r = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        uint32_t r2 = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        uint32_t r3 = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        bool circ = (r & 1) != 0;
        float hw = 2.0f + (r % 900) / 100.0f;         // 2..11
        float hh = circ ? hw : 2.0f + ((r >> 8) % 900) / 100.0f;
        float x = 4.0f + (r2 % 22000) / 100.0f;       // 4..224
        float y = 4.0f + ((r2 >> 8) % 28000) / 100.0f;  // 4..284
        float dens = (r3 % 7) == 0 ? 0.0f : 0.2f + (r3 % 500) / 100.0f;
        float mu = (r3 % 11) / 10.0f;
        float e = (r3 % 6) / 10.0f;
        return addBody(&W, circ ? CIRCLE : BOX, x, y, hw, hh,
                       ((r >> 12) % 628) / 100.0f, dens, mu, e);
    };
    int vivos = 0;
    for (int i = 0; i < 56; i++) if (addRandom() >= 0) vivos++;
    CHECK(vivos > 50);                 // mundo denso de verdade
    CHECK(arbOk(&W));
    // 9000 ciclos (0,2 s no host): remove aleatoria, teleporte pelo mapa
    // (as vezes EM CIMA de outro corpo — sobreposicao funda), impulso,
    // repondo corpo, step com dt/gravidade variando
    int telep = 0, remov = 0, addcnt = 0;
    for (int it = 0; it < 9000; it++) {
        uint32_t op = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        if ((op % 100) < 10 && W.nBodies > 6) {      // removeBody aleatorio
            int i = (int)((op >> 8) % (uint32_t)W.nBodies);
            if (removeBody(&W, i)) remov++;
            CHECK(arbOk(&W));
        }
        op = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        if ((op % 100) < 14) {                       // teleporte cross-map
            int i = (int)((op >> 8) % (uint32_t)W.nBodies);
            float x = 4.0f + (op % 21000) / 100.0f;
            float y = 4.0f + ((op >> 12) % 27000) / 100.0f;
            float a = ((op >> 4) % 628) / 100.0f;
            float vx = ((int)(op % 4000) - 2000) / 10.0f;
            float vy = ((int)((op >> 6) % 4000) - 2000) / 10.0f;
            if (setBody(&W, i, x, y, a, vx, vy, 0)) telep++;
            CHECK(arbOk(&W));
        }
        op = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        if ((op % 100) < 8 && W.nBodies < kMaxBodies - 1) {
            if (addRandom() >= 0) addcnt++;
            CHECK(arbOk(&W));
        }
        op = g_rng;
        g_rng = g_rng * 1664525u + 1013904223u;
        if ((op % 100) < 10) {                       // impulso (acorda)
            int i = (int)((op >> 8) % (uint32_t)W.nBodies);
            impulse(&W, i, ((int)(op % 2000) - 1000) / 2.0f, ((int)((op >> 5) % 2000) - 1000) / 2.0f);
        }
        float dt = 1.0f / (25.0f + (op % 75));       // 1/100..1/25 s
        float gy = (op & 0x100) ? 400.0f : 0.0f;     // as vezes sem gravidade
        float gx = (op & 0x200) ? 60.0f : 0.0f;
        step(&W, dt, gx, gy, 8);
        CHECK(arbOk(&W));
        bool finite = true;
        for (int i = 0; i < W.nBodies; i++) {
            const Body& b = W.bodies[i];
            if (!b.alive) continue;
            if (!finf(b.x) || !finf(b.y) || !finf(b.a) || !finf(b.vx) || !finf(b.vy)) finite = false;
        }
        CHECK(finite);
    }
    CHECK(telep > 100 && remov > 100 && addcnt > 50);  // a sequencia exercitou
}

// Sondas de matematica do solver (round 3b): (a) hit fantasma em repouso,
// (b) restituicao em razao de massa extrema, (c) correcao de posicao sob
// compressao, (d) rolamento consistente entre contagens de sub-passo,
// (e) varredura de divisao por zero, (f) bordas do anti-tunel
static void testRigid2DMath() {
    using namespace celer::rigid;

    // (a) contato em repouso NAO e' impacto: o corpo chega ao pre-step com
    // g*dt do sub-passo e o hit gravava o "peso" TODO step (792 u/s*peso na
    // pilha do probe). Acordar do sono idem — o hit so abre com aproximacao
    // de verdade (kBounceMin)
    {
        static World W;
        worldInit(&W, 10);
        addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        int pilha[4];
        for (int i = 0; i < 4; i++)
            pilha[i] = addBody(&W, BOX, 160, 249 - i * 10, 12, 5, 0, 1, 0.7f, 0.1f);
        for (int t = 0; t < 120; t++) step(&W, 1 / 30.f, 0, 400, 12);
        int acordados = 0;
        for (int i = 0; i < 4; i++) acordados += W.bodies[pilha[i]].awake;
        CHECK(acordados == 0);                     // assentou e dormiu
        float hitMax = 0;
        for (int t = 0; t < 30; t++) {             // removeBody distante = wakeAll
            step(&W, 1 / 30.f, 0, 400, 12);
            for (int i = 0; i < 4; i++)
                if (W.bodies[pilha[i]].hit > hitMax) hitMax = W.bodies[pilha[i]].hit;
        }
        CHECK(hitMax == 0);                        // repouso acordado: sem hit
    }

    // (b) corpo LEVE preso entre pesado e chao (razao 75x..37500x): sem as
    // valvulas, o alvo de restituicao repetido por sub-passo crescia (1+e)
    // por ciclo — probe antigo: saida a 6369 u/s e tunel pelo chao
    for (float dens : {1.0f, 60.0f, 500.0f}) {
        static World W;
        worldInit(&W, 10);
        addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        addBody(&W, BOX, 160, 200, 20, 8, 0, 0.05f, 0.6f, 0.5f);
        addBody(&W, BOX, 160, 100, 30, 30, 0, dens, 0.6f, 0.5f);
        for (int t = 0; t < 300; t++) step(&W, 1 / 30.f, 0, 400, 12);
        // o leve fica EM CIMA do chao (nao atravessa, nao ejetado ao espaco)
        CHECK(W.bodies[1].y > 240 && W.bodies[1].y < 266);
        CHECK(finf(W.bodies[1].y) && finf(W.bodies[2].y));
    }
    // ...e o quique LEGITIMO segue fisico: bola e=0.75 cai 132, sai a ~0.75v
    {
        static World W;
        worldInit(&W, 10);
        addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        int b = addBody(&W, CIRCLE, 160, 120, 8, 8, 0, 1, 0.6f, 0.75f);
        float vySaida = 0;
        float vyPrev = 0;
        for (int t = 0; t < 40 && vySaida == 0; t++) {
            step(&W, 1 / 30.f, 0, 400, 12);
            if (vyPrev > 200 && W.bodies[b].vy < 0) vySaida = -W.bodies[b].vy;
            vyPrev = W.bodies[b].vy;
        }
        CHECK(vySaida > 200 && vySaida < 280);     // teorico 244 (0.75 de 325)
    }

    // (c) compressao 1000x (pesado em cima do leve no chao): a correcao em
    // pseudo-velocidade e' limitada a kBiasFactor da penetracao POR
    // sub-passo — equilibrio born, nao cresce sem limite
    {
        static World W;
        worldInit(&W, 10);
        addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        addBody(&W, BOX, 160, 254, 30, 6, 0, 0.05f, 0.6f, 0);
        addBody(&W, BOX, 160, 236, 40, 18, 0, 50, 0.6f, 0);
        float penMax = 0;
        for (int t = 0; t < 600; t++) {
            step(&W, 1 / 30.f, 0, 400, 12);
            float pen = 250 - (W.bodies[1].y - 6);   // base do leve vs topo do chao
            if (pen > penMax) penMax = pen;
        }
        CHECK(penMax < 8);                          // born (probe: ~5), sem fuga
        CHECK(fabsf(W.bodies[1].y - 263) < 8);      // e o leve segue em pe
    }

    // (d) rolamento: atrito do contato gira a bola, e o resultado nao
    // depende de quantos sub-passos o mesmo tempo leva (kRollDamp e'
    // geometrico por sub-passo -> exponencial por segundo)
    {
        float dx[2] = {0, 0}, w[2] = {0, 0};
        for (int mode = 0; mode < 2; mode++) {
            static World W;
            worldInit(&W, 10);
            addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.9f, 0);
            int bola = addBody(&W, CIRCLE, 60, 258, 7, 7, 0, 1, 0.9f, 0);
            setBody(&W, bola, 60, 258, 0, 120, 0, 0);
            float x0 = W.bodies[bola].x;
            if (mode == 0) { for (int t = 0; t < 60; t++) subStep(&W, 1 / 60.f, 0, 400); }
            else { for (int t = 0; t < 120; t++) subStep(&W, 1 / 120.f, 0, 400); }
            dx[mode] = W.bodies[bola].x - x0;
            w[mode] = W.bodies[bola].w;
        }
        CHECK(fabsf(w[0]) > 0.5f);                  // atrito gira (rola, nao desliza)
        CHECK(fabsf(dx[0] - dx[1]) < 6.0f);         // 1s nos dois modos: mesmo lugar
        CHECK(fabsf(w[0] - w[1]) < 0.35f);          // ...e mesma rotacao
    }

    // (e) varredura de divisao por zero
    {
        static World W;
        worldInit(&W, 10);
        CHECK(step(&W, 0, 0, 400, 12) == 0);        // dt 0
        CHECK(step(&W, -1, 0, 400, 12) == 0);       // negativo
        CHECK(step(&W, NAN, 0, 400, 12) == 0);      // NaN
        CHECK(step(&W, 1e-45f, 0, 400, 12) == 0);   // denormal: invDt seria inf
        int a = addBody(&W, BOX, 160, 200, 20, 10, 0, 1, 0.6f, 0);
        addBody(&W, BOX, 160, 240, 20, 10, 0, 0, 0.6f, 0);
        step(&W, 1e-45f, 0, 400, 12);               // com contato: mundo intacto
        CHECK(finf(W.bodies[a].y) && W.bodies[a].y == 200);
        // densidade denormal: invM seria inf e o warm start NaN — vira estatico
        CHECK(addBody(&W, BOX, 100, 10, 4, 4, 0, 1e-45f, 0.6f, 0) >= 0);
        CHECK(W.bodies[W.nBodies - 1].invM == 0);
        // medida zero / NaN nem entra
        CHECK(addBody(&W, BOX, 10, 10, 0, 0, 0, 1, 0.6f, 0) == -1);
        CHECK(addBody(&W, BOX, 10, 10, 10, 0, 0, 1, 0.6f, 0) == -1);
        CHECK(addBody(&W, CIRCLE, 10, 10, 0, 0, 0, 1, 0.6f, 0) == -1);
        CHECK(addBody(&W, BOX, NAN, 10, 4, 4, 0, 1, 0.6f, 0) == -1);
        // gravidade NaN nao envenena velocidade
        step(&W, 1 / 30.f, NAN, 400, 12);
        CHECK(finf(W.bodies[a].vx));
        // maxSub NaN (comparacoes falsas): cai no piso 1, nao estoura kMaxSub
        CHECK(step(&W, 1 / 30.f, 0, 400, (int)NAN) >= 1);
        // impulso em corpo dormindo ACORDA (rigidImpulse do jogo de arrasto)
        static World S;
        worldInit(&S, 10);
        addBody(&S, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        int c = addBody(&S, BOX, 160, 249, 12, 5, 0, 1, 0.7f, 0);
        for (int t = 0; t < 120; t++) step(&S, 1 / 30.f, 0, 400, 12);
        CHECK(!S.bodies[c].awake);
        CHECK(impulse(&S, c, 30, 0));
        CHECK(S.bodies[c].awake && S.bodies[c].vx > 0);
    }

    // (f) bordas do anti-tunel: dt EXATAMENTE kMaxSubDt (base = 1.0 ->
    // ceilf(1 - eps) = 1 sub-passo), o dobro (2), e o teto do maxSub
    {
        static World W;
        worldInit(&W, 10);
        addBody(&W, BOX, 160, 270, 200, 10, 0, 0, 0.7f, 0);
        addBody(&W, CIRCLE, 160, 200, 5, 5, 0, 1, 0.6f, 0.2f);
        CHECK(step(&W, kMaxSubDt, 0, 400, 12) == 1);
        CHECK(step(&W, 2 * kMaxSubDt + 1e-6f, 0, 400, 12) == 2);
        CHECK(step(&W, 0.1f, 0, 400, 12) == 12);    // 0.1/(1/120) = 12
        // velocidade absurda + maxSub generoso: pede mais que 16, o teto
        // segura (o clamp dos 64 antes do cast tambem passa por aqui)
        setBody(&W, 1, 160, 200, 0, 0, 3000, 0);
        int s = step(&W, 0.1f, 0, 400, 100);
        CHECK(s == kMaxSub);
    }
}

// Verlet nativo (API 31): Utils/Verlet2D.h — o mesmo codigo do
// System.verlet* (JsPhysics.cpp). O corte do vinculo (delStick) devolve a
// colisao ao par: a bitmask de vinculados e' recompute (relinkAll); o
// swap-remove antigo nao limpava a marca e o pedaco cortado parava de
// colidir para sempre
static void testVerlet2D() {
    using namespace celer::verlet;
    // layout do malloc do binding: VWorld + bitmask linked no mesmo buffer
    static uint8_t mem[sizeof(VWorld) + kLinkBytes];
    memset(mem, 0, sizeof(mem));
    VWorld* w = (VWorld*)mem;
    w->iterations = 4;
    w->radius = 5;
    w->linked = mem + sizeof(VWorld);
    auto addPt = [&](float x, float y) {
        VerletPoint& p = w->pts[w->nPts];
        p.x = p.px = x; p.y = p.py = y; p.pin = false;
        return w->nPts++;
    };
    int p0 = addPt(100, 100), p1 = addPt(103, 100);   // dist 3 < 2r = 10
    int p2 = addPt(200, 100), p3 = addPt(203, 100);   // par de controle

    // sem vinculo: o par se separa ate 2r (gravidade 0, pontos em repouso)
    stepWorld(w, 1 / 30.f, 0, 0, 1, 0, 0, 0, 0, 0.5f);
    float d01 = fabsf(w->pts[p1].x - w->pts[p0].x);
    CHECK(d01 > 9 && d01 < 11);

    // volta a sobrepor e liga os DOIS pares: vinculo suprime a colisao
    w->pts[p0].x = w->pts[p0].px = 100; w->pts[p1].x = w->pts[p1].px = 103;
    w->pts[p2].x = w->pts[p2].px = 200; w->pts[p3].x = w->pts[p3].px = 203;
    w->sticks[w->nSticks++] = VerletStick{(int16_t)p0, (int16_t)p1, 3.0f};
    w->sticks[w->nSticks++] = VerletStick{(int16_t)p2, (int16_t)p3, 3.0f};
    linkSet(w, p0, p1); linkSet(w, p1, p0);
    linkSet(w, p2, p3); linkSet(w, p3, p2);
    stepWorld(w, 1 / 30.f, 0, 0, 1, 0, 0, 0, 0, 0.5f);
    CHECK(fabsf(w->pts[p1].x - w->pts[p0].x) < 3.5f);   // colisao suprimida
    CHECK(fabsf(w->pts[p3].x - w->pts[p2].x) < 3.5f);
    CHECK(linked(w, p0, p1) && linked(w, p1, p0));

    // corta o vinculo 0 (o swap-remove traz o ultimo p/ o lugar): o par
    // volta a colidir, o vinculo que sobrou segue segurando o seu par
    CHECK(delStick(w, 0));
    CHECK(!linked(w, p0, p1) && !linked(w, p1, p0));    // bitmask limpa
    CHECK(linked(w, p2, p3) && linked(w, p3, p2));      // a outra marca fica
    stepWorld(w, 1 / 30.f, 0, 0, 1, 0, 0, 0, 0, 0.5f);
    d01 = fabsf(w->pts[p1].x - w->pts[p0].x);
    CHECK(d01 > 9 && d01 < 11);                         // colisao voltou
    CHECK(fabsf(w->pts[p3].x - w->pts[p2].x) < 3.5f);   // o par ligado nao
    CHECK(!delStick(w, -1) && !delStick(w, 1));         // indice invalido

    // guardas de parametro (round 3b): dt NaN/infinito/<= 0 nao roda o
    // passo (o mundo fica intocado em vez de px/py virarem NaN); gravidade
    // e damp estranhos caem no default; bounds com NaN desligam sozinhos
    float sx = w->pts[p0].x, sy = w->pts[p0].y;
    CHECK(!stepWorld(w, NAN, 0, 900, 1, 0, 0, 0, 0, 0.5f));
    CHECK(!stepWorld(w, 0.0f, 0, 900, 1, 0, 0, 0, 0, 0.5f));
    CHECK(!stepWorld(w, -1.0f / 30.0f, 0, 900, 1, 0, 0, 0, 0, 0.5f));
    CHECK(w->pts[p0].x == sx && w->pts[p0].y == sy);    // nada mexeu
    CHECK(stepWorld(w, 1.0f / 30.0f, NAN, 900, -5.0f, 0, 0, 240, 320, NAN));
    CHECK(w->pts[p1].y > sy + 0.1f);                    // caiu (gravidade e
                                                        // damp consertados)
}

// Recursos da matilha (API 36): codec do controle e leases do servidor.
static void testResProto() {
    using namespace resproto;
    uint8_t b[ENV_PAYLOAD];
    // LIST round-trip
    Entry e[2];
    e[0].type = TYPE_MIC;
    e[0].flags = FLAG_BUSY;
    snprintf(e[0].name, sizeof(e[0].name), "mic");
    e[1].type = TYPE_DATA;
    e[1].flags = FLAG_SHARED | FLAG_READY;
    snprintf(e[1].name, sizeof(e[1].name), "temperatura");
    size_t n = encodeList(e, 2, b, sizeof(b));
    CHECK(n == 2 + (3 + 3) + (3 + 11));
    CHECK(b[0] == OP_LIST);
    Entry got[4];
    CHECK(decodeList(b + 1, n - 1, got, 4) == 2);
    CHECK(got[0].type == TYPE_MIC && got[0].flags == FLAG_BUSY && strcmp(got[0].name, "mic") == 0);
    CHECK(strcmp(got[1].name, "temperatura") == 0 && got[1].flags == (FLAG_SHARED | FLAG_READY));
    CHECK(decodeList(b + 1, n - 2, got, 4) == -1);  // truncado
    CHECK(decodeList(b + 1, n - 1, got, 1) == 1);   // max respeitado
    // nome longo demais nao entra
    Entry big[LIST_MAX + 1];
    CHECK(encodeList(big, LIST_MAX + 1, b, sizeof(b)) == 0);
    // OPEN por nome
    const uint8_t params[] = {'{', '}'};
    Link lk;
    lk.flags = LINK_UP | LINK_LOCKED;
    lk.chan = 6;
    for (int i = 0; i < 6; i++) lk.mac[i] = (uint8_t)(0xA0 + i);
    n = encodeOpen(0x2B, "camera", params, 2, lk, b, sizeof(b));
    CHECK(n == 1 + 1 + 1 + 6 + 1 + 2 + LINK_LEN);
    OpenReq rq;
    CHECK(decodeOpen(b + 1, n - 1, &rq));
    CHECK(rq.req == 0x2B && strcmp(rq.name, "camera") == 0 && rq.plen == 2 && rq.params[0] == '{');
    CHECK(rq.link.flags == (LINK_UP | LINK_LOCKED) && rq.link.chan == 6 && rq.link.mac[5] == 0xA5);
    CHECK(!decodeOpen(b + 1, n - 2, &rq));  // truncado
    CHECK(encodeOpen(1, "", nullptr, 0, lk, b, sizeof(b)) == 0);
    CHECK(encodeOpen(1, "nome-com-mais-de-15", nullptr, 0, lk, b, sizeof(b)) == 0);
    uint8_t bigp[PARAMS_MAX + 1] = {0};
    CHECK(encodeOpen(1, "mic", bigp, sizeof(bigp), lk, b, sizeof(b)) == 0);
    // ACCEPT / DATA
    Accept ac;
    ac.req = 7;
    ac.sid = 0xBEEF;
    ac.leaseDs = LEASE_DS_DEFAULT;
    ac.transport = TRANSPORT_ESPNOW;
    ac.chan = 11;
    ac.mac[0] = 0x24;
    ac.token = 0xDEADBEEF;
    n = encodeAccept(ac, b, sizeof(b));
    CHECK(n == 18 && b[0] == OP_ACCEPT && b[2] == 0xBE && b[3] == 0xEF);
    Accept ad;
    CHECK(decodeAccept(b + 1, n - 1, &ad));
    CHECK(ad.sid == 0xBEEF && ad.transport == TRANSPORT_ESPNOW && ad.chan == 11 && ad.mac[0] == 0x24 &&
          ad.token == 0xDEADBEEF);
    CHECK(!decodeAccept(b + 1, n - 2, &ad));
    // escolha do transporte
    Link sv, cl;
    uint8_t ch = 99;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_MESH && ch == 0);  // ninguem tem ESP-NOW
    sv.flags = LINK_UP; sv.chan = 1;
    cl.flags = LINK_UP; cl.chan = 6;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_ESPNOW && ch == 1);   // livres: canal do servidor
    cl.flags |= LINK_LOCKED;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_ESPNOW && ch == 6);   // cliente no AP manda
    sv.flags |= LINK_LOCKED;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_MESH);                // os dois presos, canais != 
    cl.chan = 1;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_ESPNOW && ch == 1);   // mesmo AP
    cl.flags = 0;
    CHECK(chooseTransport(sv, cl, &ch) == TRANSPORT_MESH);                // cliente sem ESP-NOW
    n = encodeData(0x0102, 9, "oi", 2, b, sizeof(b));
    CHECK(n == 7 && b[0] == OP_DATA && b[5] == 'o');
    uint8_t huge[MAX_DATA + 1] = {0};
    CHECK(encodeData(1, 1, huge, MAX_DATA, b, sizeof(b)) == ENV_PAYLOAD);
    CHECK(encodeData(1, 1, huge, MAX_DATA + 1, b, sizeof(b)) == 0);
    CHECK(encodeData(1, 1, "x", 1, b, 4) == 0);  // buffer pequeno
    // leases
    LeaseTable<2> lt;
    lt.seed(100);
    auto* a = lt.open(0xA1, 0, 1000, 10000);
    CHECK(a != nullptr && a->sid == 101);
    auto* a2 = lt.open(0xA1, 0, 2000, 10000);  // OPEN repetido: mesmo slot
    CHECK(a2 == a && a2->sid == 101 && lt.countRid(0) == 1);
    auto* c = lt.open(0xC3, 0, 2000, 10000);
    CHECK(c != nullptr && c->sid == 102 && lt.countRid(0) == 2);
    CHECK(lt.open(0xD4, 1, 2000, 10000) == nullptr);  // cheia
    CHECK(!lt.keep(0xC3, 101, 3000));  // sid de outro cliente nao renova
    CHECK(lt.keep(0xA1, 101, 9000));   // vence em 19000
    LeaseTable<2>::Lease dead;
    CHECK(lt.expireOne(12001, &dead) && dead.sid == 102);  // c vencia em 12000
    CHECK(!lt.expireOne(12001, &dead));
    CHECK(lt.expireOne(19001, &dead) && dead.sid == 101);
    CHECK(lt.countRid(0) == 0);
    a = lt.open(0xA1, 2, 19500, 10000);
    a->transport = TRANSPORT_ESPNOW;
    a->token = 77;
    lt.close(0xA1, a->sid);
    auto* d = lt.open(0xD4, 1, 20000, 10000);
    CHECK(d->transport == TRANSPORT_MESH && d->token == 0);  // slot reaproveitado limpo
    CHECK(d != nullptr && !lt.close(0xA1, d->sid) && lt.close(0xD4, d->sid) && lt.find(d->sid) == nullptr);
    CHECK(strcmp(typeName(TYPE_CAMERA), "camera") == 0 && strcmp(reasonName(REASON_POLICY), "denied") == 0);
    CHECK(strcmp(reasonName(REASON_EXPIRED), "expired") == 0);
    CHECK(strcmp(reasonName(REASON_NO_LINK), "noLink") == 0);
    // HELLO (presenca pelo ESP-NOW)
    n = encodeHello(0x70, "qrnode", b, sizeof(b));
    CHECK(n == 3 + 6 && b[0] == OP_HELLO);
    uint8_t hc = 0;
    char hn[RES_NAME_MAX + 1];
    CHECK(decodeHello(b + 1, n - 1, &hc, hn) && hc == 0x70 && strcmp(hn, "qrnode") == 0);
    CHECK(!decodeHello(b + 1, n - 2, &hc, hn));
}

// API 38 (recursos genericos): metadados no catalogo (LIST_META/TLV) e os
// tipos novos gpio/sensor
static void testResMeta() {
    using namespace resproto;
    uint8_t b[ENV_PAYLOAD];
    // round-trip cheio: sensor com unidade+faixa, gpio com esquema
    Entry e[2];
    Meta m[2];
    e[0].type = TYPE_SENSOR;
    e[0].flags = FLAG_SHARED | FLAG_READY;
    snprintf(e[0].name, sizeof(e[0].name), "lum");
    snprintf(m[0].unit, sizeof(m[0].unit), "%%");
    m[0].rangeMin = 0.0f;
    m[0].rangeMax = 100.0f;
    m[0].hasRange = true;
    m[0].ver = 1;
    e[1].type = TYPE_GPIO;
    snprintf(e[1].name, sizeof(e[1].name), "rele1");
    snprintf(m[1].schema, sizeof(m[1].schema), "{\"off\":0|1}");
    m[1].ver = 1;
    const size_t n = encodeListMeta(e, m, 2, b, sizeof(b));
    CHECK(n == 2 + (3 + 3 + 1 + (2 + 1) + (2 + 8) + (2 + 1)) + (3 + 5 + 1 + (2 + 11) + (2 + 1)));
    CHECK(b[0] == OP_LIST_META);
    Entry got[4];
    Meta gm[4];
    CHECK(decodeListMeta(b + 1, n - 1, got, gm, 4) == 2);
    CHECK(got[0].type == TYPE_SENSOR && strcmp(got[0].name, "lum") == 0);
    CHECK(strcmp(gm[0].unit, "%") == 0 && gm[0].hasRange && gm[0].rangeMin == 0.0f &&
          gm[0].rangeMax == 100.0f && gm[0].ver == 1);
    CHECK(got[1].type == TYPE_GPIO && strcmp(got[1].name, "rele1") == 0);
    CHECK(gm[1].unit[0] == '\0' && !gm[1].hasRange && strcmp(gm[1].schema, "{\"off\":0|1}") == 0 &&
          gm[1].ver == 1);
    CHECK(decodeListMeta(b + 1, n - 2, got, gm, 4) == -1);   // truncado
    CHECK(decodeListMeta(b + 1, n - 1, got, gm, 1) == 1);    // max respeitado
    CHECK(decodeListMeta(b + 1, n - 1, got, nullptr, 4) == 2);  // sem Meta (so Entries)
    // servidor sem metas: encodeListMeta(nullptr) e o mesmo fio, meta vazio
    const size_t n0 = encodeListMeta(e, nullptr, 2, b, sizeof(b));
    CHECK(n0 > 0 && decodeListMeta(b + 1, n0 - 1, got, gm, 4) == 2 && !gm[0].hasRange);
    // TLV de tag desconhecido e pulado (o futuro nao quebra o presente):
    // 1 entrada "x" com TAG_UNIT e um 0x7F de 2 bytes desconhecido
    const uint8_t hand[] = {1,  TYPE_SENSOR, 0, 1, 'x',
                            7,  TAG_UNIT,   1, 'C', 0x7F, 2, 0xAB, 0xCD};
    CHECK(decodeListMeta(hand, sizeof(hand), got, gm, 4) == 1);
    CHECK(strcmp(got[0].name, "x") == 0 && strcmp(gm[0].unit, "C") == 0 && !gm[0].hasRange);
    // TLV com len maior que o resto da entrada: malformado
    const uint8_t bad[] = {1, (uint8_t)TYPE_GPIO, 0, 1, 'g', 1, TAG_VER, 4};
    CHECK(decodeListMeta(bad, sizeof(bad), got, gm, 4) == -1);
    // DESCRIBE_META e os nomes dos tipos novos
    CHECK(encodeDescribeMeta(b, sizeof(b)) == 1 && b[0] == OP_DESCRIBE_META);
    CHECK(strcmp(typeName(TYPE_GPIO), "gpio") == 0 && strcmp(typeName(TYPE_SENSOR), "sensor") == 0);
    // catalogo inteiro com esquema nao cabe no envelope: 0 = cai para o LIST
    Entry many[LIST_MAX];
    Meta mm[LIST_MAX];
    for (int i = 0; i < LIST_MAX; i++) mm[i] = Meta{};
    for (int i = 0; i < LIST_MAX; i++) {
        many[i].type = TYPE_DATA;
        many[i].flags = FLAG_READY;
        snprintf(many[i].name, sizeof(many[i].name), "canal%02dxxxxx", i);
        snprintf(mm[i].schema, sizeof(mm[i].schema), "{\"a\":1,\"b\":\"padding\"}");
    }
    CHECK(encodeListMeta(many, mm, LIST_MAX, b, sizeof(b)) == 0);
    uint8_t small[8];
    CHECK(encodeListMeta(e, m, 2, small, sizeof(small)) == 0);
    // paramInt (copia unica no ResProto.h): valor colado no fim do params,
    // valor ausente, params que acaba na chave e lixo depois do numero
    const uint8_t p1[] = "{\"pin\":21}";
    CHECK(paramInt(p1, sizeof(p1) - 1, "pin", -1) == 21);   // fim exato: sem NUL
    const uint8_t p2[] = "{\"q\":12,\"x\":1}";
    CHECK(paramInt(p2, sizeof(p2) - 1, "q", 0) == 12 && paramInt(p2, sizeof(p2) - 1, "pin", -5) == -5);
    const uint8_t p3[] = "a\"rate\":";
    CHECK(paramInt(p3, sizeof(p3) - 1, "rate", 7) == 7);    // chave sem valor
    const uint8_t p4[] = "{\"off\":1xxx";
    CHECK(paramInt(p4, sizeof(p4) - 1, "off", 0) == 1);     // atoi para no lixo
}

// API 47: comandos do DATA de um atuador (write/read/pulso/pwm) — o codec
// compartilhado entre o firmware (Resources/GpioRes), o celerctl e o meshsim
static void testResGpioOps() {
    using namespace resproto;
    uint8_t d[4];
    CHECK(encodeGpioWrite(true, d) == 2 && d[0] == GPIO_WRITE && d[1] == 1);
    CHECK(encodeGpioWrite(false, d) == 2 && d[1] == 0);
    CHECK(encodeGpioRead(d) == 1 && d[0] == GPIO_READ);
    // PULSO: ms u16 LE (GpioRes le com decodeGpioPulse; 0 = valor invalido)
    CHECK(encodeGpioPulse(0x1234, d) == 3 && d[0] == GPIO_PULSE && d[1] == 0x34 && d[2] == 0x12);
    uint16_t ms = 0;
    CHECK(decodeGpioPulse(d, 3, &ms) && ms == 0x1234);
    CHECK(!decodeGpioPulse(d, 2, &ms));                 // curto
    d[0] = GPIO_WRITE;
    CHECK(!decodeGpioPulse(d, 3, &ms));                 // outro op
    CHECK(encodeGpioPulse(1, d) == 3 && decodeGpioPulse(d, 3, &ms) && ms == 1);
    CHECK(encodeGpioPulse(0xFFFF, d) == 3 && decodeGpioPulse(d, 3, &ms) && ms == 0xFFFF);
    // PWM: duty limitado a 100 no encoder (o servidor recusa > 100 com RES_ERR)
    CHECK(encodeGpioPwm(50, d) == 2 && d[0] == GPIO_PWM && d[1] == 50);
    CHECK(encodeGpioPwm(100, d) == 2 && d[1] == 100);
    CHECK(encodeGpioPwm(200, d) == 2 && d[1] == 100);
    CHECK(RES_ERR == 0xFF);
}

// Reflexos (API 47): transicao com histerese + cooldown e o blob do NVS
static void testReflex() {
    using namespace reflex;
    Rule r{};
    r.used = true;
    r.op = OP_GT;
    r.value = 30.0f;
    r.hyst = 2.0f;
    r.armed = true;
    CHECK(evaluate(&r, 25.0f, 1000) == EV_NONE);  // abaixo do limiar
    CHECK(evaluate(&r, 30.0f, 2000) == EV_ON);    // cruzou
    CHECK(evaluate(&r, 31.0f, 3000) == EV_NONE);  // ja desarmado
    CHECK(evaluate(&r, 29.0f, 4000) == EV_NONE);  // 29 > 28: nao re-arma
    CHECK(evaluate(&r, 28.0f, 5000) == EV_OFF);   // histerese vencida: desfaz
    CHECK(evaluate(&r, 30.0f, 6000) == EV_ON);    // cruza de novo
    // cooldown de 1 s entre transicoes
    r.armed = true;
    r.lastMs = 0;
    CHECK(evaluate(&r, 40.0f, 10000) == EV_ON);
    CHECK(evaluate(&r, 10.0f, 10500) == EV_NONE);  // < 1 s: bloqueado
    CHECK(evaluate(&r, 10.0f, 11000) == EV_OFF);
    // OP_LT espelhado
    Rule l{};
    l.op = OP_LT;
    l.value = 20.0f;
    l.armed = true;
    CHECK(evaluate(&l, 25.0f, 1000) == EV_NONE);
    CHECK(evaluate(&l, 20.0f, 2000) == EV_ON);
    CHECK(evaluate(&l, 21.0f, 3000) == EV_OFF);
    // blob persistido: round-trip completo (write remoto)
    Rule a{};
    a.used = true;
    a.id = 3;
    a.enabled = true;
    a.op = OP_LT;
    a.value = 15.5f;
    a.hyst = 1.0f;
    a.action = ACT_WRITE;
    a.targetNode = 0xA1B2;
    a.on = true;
    snprintf(a.sensor, sizeof(a.sensor), "lum");
    snprintf(a.target, sizeof(a.target), "rele2");
    Wire w;
    ruleToWire(a, &w);
    Rule b{};
    wireToRule(w, &b);
    CHECK(b.used && b.id == 3 && b.enabled && b.op == OP_LT && b.value == 15.5f &&
          b.hyst == 1.0f && b.action == ACT_WRITE && b.targetNode == 0xA1B2 && b.on);
    CHECK(strcmp(b.sensor, "lum") == 0 && strcmp(b.target, "rele2") == 0);
    CHECK(b.armed && b.handle == -1);  // estado de runtime nasce limpo
    // notify: texto viaja, alvo fica vazio
    Rule n{};
    n.used = true;
    n.id = 9;
    n.action = ACT_NOTIFY;
    n.op = OP_GT;
    n.value = 35.0f;
    snprintf(n.text, sizeof(n.text), "escuro na sala");
    ruleToWire(n, &w);
    wireToRule(w, &b);
    CHECK(b.action == ACT_NOTIFY && strcmp(b.text, "escuro na sala") == 0 && b.target[0] == '\0');
}

// Onda B: o tunel ResProto pelo cabo (USBDevice/UsbRes.h)
static void testUsbRes() {
    using namespace usbres;
    using namespace resproto;
    uint8_t b[512];
    // envelope do CTL: req e resp
    const size_t n = encodeReq(SUB_OPEN, 0x2A, "xyz", 3, b, sizeof(b));
    CHECK(n == 7 && b[0] == SUB_OPEN && b[1] == 0x2A && b[2] == 0 && b[3] == 3 && b[4] == 'x');
    Req rq;
    CHECK(decodeReq(b, n, &rq) && rq.subop == SUB_OPEN && rq.reqId == 0x2A && rq.len == 3 &&
          rq.body[0] == 'x');
    CHECK(!decodeReq(b, 3, &rq));  // curto
    CHECK(!decodeReq(b, 6, &rq));  // len maior que o resto
    CHECK(encodeReq(SUB_KEEP, 1, "aaaa", 5, b, 8) == 0);  // nao coube
    const size_t m = encodeResp(0, 0x2A, "ok", 2, b, sizeof(b));
    CHECK(m == 6 && b[0] == 0 && b[1] == 0x2A && b[2] == 0 && b[3] == 2 && b[4] == 'o');
    // DATA: [sid u16][seq u16][bytes] (o mesmo do KL_RES_DATA)
    const size_t d = encodeDataFrame(0x1234, 7, "oi", 2, b, sizeof(b));
    CHECK(d == 6 && b[0] == 0x12 && b[1] == 0x34 && b[2] == 0 && b[3] == 7);
    DataHdr dh;
    CHECK(decodeDataFrame(b, d, &dh) && dh.sid == 0x1234 && dh.seq == 7 && dh.len == 2 &&
          dh.data[0] == 'o');
    CHECK(!decodeDataFrame(b, 3, &dh));
    // catalogo da malha: no + entrada + meta (schema e unit/range)
    MeshEntry me[2];
    me[0].node = 0x1CAE;
    snprintf(me[0].nodeName, sizeof(me[0].nodeName), "Celer-1CAE");
    me[0].e.type = TYPE_GPIO;
    snprintf(me[0].e.name, sizeof(me[0].e.name), "rele1");
    snprintf(me[0].m.schema, sizeof(me[0].m.schema), "{\"off\":0|1}");
    me[0].m.ver = 1;
    me[1].node = 0xAB3E;
    snprintf(me[1].nodeName, sizeof(me[1].nodeName), "Sensor");
    me[1].e.type = TYPE_SENSOR;
    me[1].e.flags = FLAG_SHARED | FLAG_READY;
    snprintf(me[1].e.name, sizeof(me[1].e.name), "lum");
    snprintf(me[1].m.unit, sizeof(me[1].m.unit), "%%");
    me[1].m.rangeMin = 0.0f;
    me[1].m.rangeMax = 100.0f;
    me[1].m.hasRange = true;
    const size_t g = encodeMeshList(me, 2, b, sizeof(b));
    CHECK(g > 0 && b[0] == 2);
    MeshEntry gm[4];
    CHECK(decodeMeshList(b, g, gm, 4) == 2);
    CHECK(gm[0].node == 0x1CAE && strcmp(gm[0].nodeName, "Celer-1CAE") == 0 &&
          gm[0].e.type == TYPE_GPIO && strcmp(gm[0].e.name, "rele1") == 0 &&
          strcmp(gm[0].m.schema, "{\"off\":0|1}") == 0 && gm[0].m.ver == 1);
    CHECK(gm[1].node == 0xAB3E && strcmp(gm[1].e.name, "lum") == 0 &&
          gm[1].e.flags == (FLAG_SHARED | FLAG_READY) && gm[1].m.hasRange &&
          gm[1].m.rangeMax == 100.0f && strcmp(gm[1].m.unit, "%") == 0);
    CHECK(decodeMeshList(b, g - 1, gm, 4) == -1);  // truncado
    CHECK(decodeMeshList(b, g, gm, 1) == 1);       // max respeitado
}

// ------------------------------------------------------------- shell (shl)

#include <cstdarg>

// Cenario do sh: variaveis + linhas executadas + saida do interpretador.
struct ShTVar {
    std::string name, val;
};
static std::vector<ShTVar> g_shVars;
static std::vector<std::string> g_shRan;
static std::string g_shPrinted;

static const char* shTGet(const char* n) {
    for (auto& v : g_shVars) {
        if (v.name == n) return v.val.c_str();
    }
    return nullptr;
}
static void shTSet(const std::string& n, const std::string& v) {
    for (auto& v2 : g_shVars) {
        if (v2.name == n) {
            v2.val = v;
            return;
        }
    }
    g_shVars.push_back({n, v});
}
static const char* shTLookup(void*, const char* n) { return shTGet(n); }

static void shTestPrint(void*, const char* fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    g_shPrinted += b;
}

// Executor falso: expande $, trata set (com aritmetica), [ test ],
// true/false — o mesmo contrato do CelerShell::execute do device. A
// CONDICAO de if/while passa por aqui tambem (sem gravar em g_shRan).
static int shExecRaw(void*, const char* raw) {
    char exp[512];
    shl::expandVars(raw, exp, sizeof(exp), shTLookup, nullptr, 0);
    std::vector<char*> tok;
    char buf[512];
    strcpy(buf, exp);
    for (char* t = strtok(buf, " \t"); t != nullptr; t = strtok(nullptr, " \t")) tok.push_back(t);
    if (tok.empty()) return 0;
    if (strcmp(tok[0], "set") == 0 && tok.size() >= 2) {
        std::string a = tok[1];
        for (size_t i = 2; i < tok.size(); i++) a += std::string(" ") + tok[i];
        size_t eq = a.find('=');
        if (eq == std::string::npos) return 1;
        std::string val = a.substr(eq + 1);
        long r = 0;
        if (shl::arithEval(val.c_str(), &r) == shl::Arith::Ok) {
            char nb[24];
            snprintf(nb, sizeof(nb), "%ld", r);
            val = nb;
        }
        shTSet(a.substr(0, eq), val);
        return 0;
    }
    if ((strcmp(tok[0], "[") == 0 || strcmp(tok[0], "test") == 0) && tok.size() == 5) {
        const std::string a = tok[1], op = tok[2], b = tok[3];
        if (op == "=") return (a == b) ? 0 : 1;
        if (op == "!=") return (a != b) ? 0 : 1;
        const long x = atol(a.c_str()), y = atol(b.c_str());
        if (op == "-lt") return (x < y) ? 0 : 1;
        if (op == "-ge") return (x >= y) ? 0 : 1;
        return 2;
    }
    if (strcmp(tok[0], "true") == 0) return 0;
    if (strcmp(tok[0], "false") == 0) return 1;
    return 0;
}

// Linha de corpo: grava a linha crua antes de rodar
static int shTestExec(void* ctx, const char* raw) {
    g_shRan.push_back(raw);
    return shExecRaw(ctx, raw);
}

static FILE* shScriptFile(const std::string& text) {
    FILE* f = tmpfile();
    if (f == nullptr) return nullptr;
    fwrite(text.data(), 1, text.size(), f);
    rewind(f);
    return f;
}

static int shRun(const std::string& text, const shl::ScriptOpts& o = shl::ScriptOpts()) {
    FILE* f = shScriptFile(text);
    if (f == nullptr) return -99;
    const int rc = shl::runScript(f, o, shTestExec, shExecRaw, nullptr, shTestPrint, nullptr);
    fclose(f);
    return rc;
}

static void testShellResolveWild() {
    using S = std::string;
    CHECK(shl::resolvePath("/local/apps", "/sd/x.js") == S("/sd/x.js"));
    CHECK(shl::resolvePath("/local/apps", "Meu/main.js") == S("/local/apps/Meu/main.js"));
    CHECK(shl::resolvePath("/local/apps/A", "../B/x") == S("/local/apps/B/x"));
    // ".." ate sair da jail vira caminho absoluto normal: o pathAllowed do
    // CelerShell barre na sequencia — aqui e so texto
    CHECK(shl::resolvePath("/local", "../../etc/passwd") == S("/etc/passwd"));
    CHECK(shl::resolvePath("/local", "./x") == S("/local/x"));
    CHECK(shl::resolvePath("/", "//local//x") == S("/local/x"));
    CHECK(shl::resolvePath("/", "local/x") == S("/local/x"));
    CHECK(shl::resolvePath("/local/apps", "..") == S("/local"));
    CHECK(shl::resolvePath("/local/apps", ".") == S("/local/apps"));
    CHECK(shl::resolvePath("/sd", "a/b/../../c") == S("/sd/c"));

    CHECK(shl::wildMatch("main.js", "main.js"));
    CHECK(shl::wildMatch("*.js", "main.js"));
    CHECK(!shl::wildMatch("*.js", "main.json"));
    CHECK(shl::wildMatch("ma?n.js", "main.js"));
    CHECK(!shl::wildMatch("ma?n.js", "man.js"));
    CHECK(shl::wildMatch("*", "qualquer.coisa"));
    CHECK(shl::wildMatch("*", ""));
    CHECK(shl::wildMatch("a*c", "aXYZc"));
    CHECK(!shl::wildMatch("a*c", "aXY"));
    CHECK(shl::wildMatch("app*", "app.json"));
    CHECK(shl::wildMatch("", ""));
    CHECK(shl::containsCI("Erro GRAVE no boot", "grave"));
    CHECK(shl::containsCI("boot", "GRAVE") == false);
}

static void testShellTail() {
    // comeco das ultimas n linhas via FILE* real (tmpfile: sem arquivo no
    // disco do CI)
    auto ts = [](const std::string& data, long n) -> long {
        FILE* f = shScriptFile(data);
        if (f == nullptr) return -99;
        long r = shl::tailStart(f, n);
        char buf[512] = {0};
        if (r >= 0) fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        // devolve o offset so se o resto bater (offset + conteudo)
        std::string got = (r >= 0) ? std::string(buf) : std::string("ERR");
        return (got == data.substr((size_t)(r < 0 ? 0 : r))) ? r : -1000;
    };
    CHECK(ts("a\nb\nc\n", 2) == 2);        // "b\nc\n"
    CHECK(ts("a\nb\nc", 2) == 2);          // sem \n final
    CHECK(ts("a\nb\nc\n", 5) == 0);        // pede mais do que ha
    CHECK(ts("a\nb\nc\n", 1) == 4);        // so "c\n"
    CHECK(ts("a\nb\nc", 1) == 4);          // so "c"
    CHECK(ts("", 3) == 0);
    CHECK(ts("solinha\n", 1) == 0);
    CHECK(ts("solinha", 1) == 0);
    CHECK(ts("1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n", 3) == 14);  // "8\n9\n10\n"
}

static void testShellVarsArith() {
    g_shVars = {{"MSG", "oi"}, {"I", "5"}};
    char out[128];
    shl::expandVars("echo $MSG", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "echo oi");
    shl::expandVars("a${MSG}b", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "aoib");
    shl::expandVars("custa $5", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "custa $5");
    shl::expandVars("rc=$?", out, sizeof(out), shTLookup, nullptr, 7);
    CHECK(std::string(out) == "rc=7");
    shl::expandVars("vazia=[${NAO_EXISTE}]", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "vazia=[]");
    shl::expandVars("trio $MSG $I $MSG", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "trio oi 5 oi");
    shl::expandVars("${SEM_FECHANTE", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "${SEM_FECHANTE");
    shl::expandVars("$$ I$", out, sizeof(out), shTLookup, nullptr, 0);
    CHECK(std::string(out) == "$$ I$");

    long r = 0;
    CHECK(shl::arithEval("5 + 1", &r) == shl::Arith::Ok && r == 6);
    CHECK(shl::arithEval("4+1", &r) == shl::Arith::Ok && r == 5);
    CHECK(shl::arithEval("-5 - 3", &r) == shl::Arith::Ok && r == -8);
    CHECK(shl::arithEval("6 * 7", &r) == shl::Arith::Ok && r == 42);
    CHECK(shl::arithEval("7 % 3", &r) == shl::Arith::Ok && r == 1);
    CHECK(shl::arithEval("5 + 1 ", &r) == shl::Arith::Ok && r == 6);  // espaco final ok
    // data e texto NAO viram conta; lixo no fim tambem nao
    CHECK(shl::arithEval("2026-10-10", &r) == shl::Arith::None);
    CHECK(shl::arithEval("oi tudo", &r) == shl::Arith::None);
    CHECK(shl::arithEval("42", &r) == shl::Arith::None);
    CHECK(shl::arithEval("5 + 1 x", &r) == shl::Arith::None);
    CHECK(shl::arithEval("5 / 0", &r) == shl::Arith::DivZero);
}

static void testShScript() {
    // if/else: dois caminhos
    g_shVars.clear();
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("if [ a = a ]\necho sim\nelse\necho nao\nend\n"
                "if [ a = b ]\necho sim\nelse\necho nao\nend\n") == 0);
    CHECK(g_shRan.size() == 2 && g_shRan[0] == "echo sim" && g_shRan[1] == "echo nao");

    // bloco morto: if interno NAO avalia condicao, nada roda
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("if false\nif true\necho x\nend\necho y\nend\necho z\n") == 0);
    CHECK(g_shRan.size() == 1 && g_shRan[0] == "echo z");

    // while com contador via aritmetica do set (3 voltas, I termina em 3)
    g_shVars = {{"I", "0"}};
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("set I=0\nwhile [ $I -lt 3 ]\necho volta $I\nset I=$I + 1\nend\necho fim\n") == 0);
    CHECK(g_shRan.size() == 8 && g_shRan[7] == "echo fim");
    CHECK(shTGet("I") != nullptr && std::string(shTGet("I")) == "3");

    // break saindo do while por condicao do if interno
    g_shVars = {{"I", "0"}};
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("while true\nset I=$I + 1\nif [ $I -ge 2 ]\nbreak\nend\necho antes\nend\n"
                "echo depois $I\n") == 0);
    CHECK(g_shRan.size() == 4 && g_shRan[3] == "echo depois $I");
    CHECK(shTGet("I") != nullptr && std::string(shTGet("I")) == "2");

    // continue pula o resto do corpo enquanto I < 3
    g_shVars = {{"I", "0"}};
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("while [ $I -lt 4 ]\nset I=$I + 1\nif [ $I -lt 3 ]\ncontinue\nend\n"
                "echo grande $I\nend\n") == 0);
    int ecos = 0;
    for (auto& x : g_shRan) {
        if (x.rfind("echo grande", 0) == 0) ecos++;
    }
    CHECK(g_shRan.size() == 6 && ecos == 2);
    CHECK(shTGet("I") != nullptr && std::string(shTGet("I")) == "4");

    // erros estruturais: mensagem certa e rc 1
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("echo x\nend\n") == 1 && g_shPrinted.find("end sem bloco") != std::string::npos);
    g_shPrinted.clear();
    CHECK(shRun("if true\necho x\n") == 1 && g_shPrinted.find("bloco(s) aberto") != std::string::npos);
    g_shPrinted.clear();
    CHECK(shRun("else\necho x\n") == 1 && g_shPrinted.find("else sem if") != std::string::npos);
    g_shPrinted.clear();
    CHECK(shRun("break\n") == 1 && g_shPrinted.find("break fora de while") != std::string::npos);

    // "echo if" nao abre bloco
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("echo if\necho while de verdade\n") == 0 && g_shRan.size() == 2);

    // -e: para no primeiro erro com a linha; -x ecoa o trace
    g_shVars.clear();
    g_shRan.clear();
    g_shPrinted.clear();
    shl::ScriptOpts e;
    e.stopErr = true;
    CHECK(shRun("echo a\nfalse\necho c\n", e) == 1);
    CHECK(g_shRan.size() == 2 && g_shPrinted.find("parou na linha 2") != std::string::npos);
    g_shRan.clear();
    g_shPrinted.clear();
    shl::ScriptOpts x;
    x.trace = true;
    CHECK(shRun("echo a\n", x) == 0 && g_shPrinted.find("+ echo a") != std::string::npos);

    // comentario/comentario indentado/CRLF: so as 2 linhas de comando rodam
    g_shRan.clear();
    g_shPrinted.clear();
    CHECK(shRun("# comentario\r\n\r\necho oi\r\n   # indentado\nls /local\n") == 0);
    CHECK(g_shRan.size() == 2 && g_shRan[0] == "echo oi" && g_shRan[1] == "ls /local");
}

static void testHelloHunt() {
    using namespace resproto;
    uint8_t b[32];
    // sem flags: o fio de sempre (nos velhos leem igual)
    size_t n = encodeHello(0x24, "Celer-1CAE", b, sizeof(b));
    CHECK(n == 1 + 2 + 10 && b[0] == OP_HELLO);
    uint8_t caps = 0, fl = 9;
    char nm[RES_NAME_MAX + 1];
    CHECK(decodeHello(b + 1, n - 1, &caps, nm, &fl) && caps == 0x24 && strcmp(nm, "Celer-1CAE") == 0 && fl == 0);
    // com HELLO_HUNT: 1 byte a mais no fim; o decoder velho (sem flags) segue lendo
    n = encodeHello(0x40, "qrnode", b, sizeof(b), HELLO_HUNT);
    CHECK(n == 1 + 2 + 6 + 1 && b[n - 1] == HELLO_HUNT);
    CHECK(decodeHello(b + 1, n - 1, &caps, nm) && caps == 0x40 && strcmp(nm, "qrnode") == 0);
    CHECK(decodeHello(b + 1, n - 1, &caps, nm, &fl) && fl == HELLO_HUNT);
    // A caca na secundaria pode receber resposta, sem tocar presenca,
    // aprender MAC ou roubar a vaga de um comando na caixa.
    Hello hello;
    CHECK(routeControl(b, n, false, hello) == ControlRoute::HuntOnly);
    CHECK(routeControl(b, n, true, hello) == ControlRoute::Presence);
    CHECK(hello.flags == HELLO_HUNT && hello.caps == 0x40 && strcmp(hello.name, "qrnode") == 0);
    CHECK(routeControl(b, n - 2, true, hello) == ControlRoute::Drop);
    CHECK(routeControl(b, 0, true, hello) == ControlRoute::Drop);
    CHECK(routeControl(b, ENV_PAYLOAD + 1, true, hello) == ControlRoute::Drop);
    n = encodeHello(1, "vizinho", b, sizeof(b));
    CHECK(routeControl(b, n, false, hello) == ControlRoute::Drop);
    CHECK(routeControl(b, n, true, hello) == ControlRoute::Presence && hello.flags == 0);
    n = encodeSid(OP_KEEP, 42, b, sizeof(b));
    CHECK(routeControl(b, n, false, hello) == ControlRoute::Drop);
    CHECK(routeControl(b, n, true, hello) == ControlRoute::Command);
    LeaseTable<4> lt;
    CHECK(lt.count() == 0);
    lt.open(1, 0, 0, 1000);
    lt.open(2, 1, 0, 1000);
    CHECK(lt.count() == 2);
}

static void testUsbMedia() {
    using namespace usbres;
    uint8_t b[4];
    CHECK(encodeMediaAt(0x5C26, 12, b, sizeof(b)) == 3 && b[0] == 0x5C && b[1] == 0x26 && b[2] == 12);
    uint16_t node = 0;
    uint8_t arg = 0;
    CHECK(decodeMediaAt(b, 3, true, &node, &arg) && node == 0x5C26 && arg == 12);
    CHECK(!decodeMediaAt(b, 2, true, &node, &arg));   // faltou o argumento
    CHECK(encodeMediaAt(0xAB3E, -1, b, sizeof(b)) == 2);
    CHECK(decodeMediaAt(b, 2, false, &node, &arg) && node == 0xAB3E);
    CHECK(!decodeMediaAt(b, 3, false, &node, &arg));  // play nao leva argumento
    CHECK(encodeMediaAt(0xFFFF, -1, b, sizeof(b)) == 2 && !decodeMediaAt(b, 2, false, &node, &arg));
    CHECK(SUB_SNAP_AT == 18 && SUB_REC_AT == 19 && SUB_PLAY_AT == 20);
    CHECK(PC_PLAY_MAX == 960000u);
}

static void testUsbJoin() {
    using namespace usbres;
    uint8_t b[96];
    const size_t n = encodeJoin("bancada", "senha-forte-1", b, sizeof(b));
    CHECK(n == 2 + 7 + 13 && b[0] == 7 && b[8] == 13);
    char nm[JOIN_NAME_MAX + 1], pw[JOIN_PASS_MAX + 1];
    CHECK(decodeJoin(b, n, nm, pw) && strcmp(nm, "bancada") == 0 && strcmp(pw, "senha-forte-1") == 0);
    CHECK(!decodeJoin(b, n - 1, nm, pw));        // senha truncada
    CHECK(!decodeJoin(b, 0, nm, pw));
    CHECK(encodeJoin("", "12345678", b, sizeof(b)) == 0);
    CHECK(encodeJoin("x123456789012345", "12345678", b, sizeof(b)) == 0);  // 16 > 15
    CHECK(encodeJoin("ab", "curta", b, sizeof(b)) == 0);
    CHECK(encodeJoin("ab", "12345678", b, 5) == 0);                        // nao coube
    uint8_t bad[96];
    memcpy(bad, b, n);
    const size_t m = encodeJoin("ab", "12345678", bad, sizeof(bad));
    bad[4] = 0;                                  // NUL no meio da senha
    CHECK(!decodeJoin(bad, m, nm, pw));
    CHECK(SUB_JOIN == 8 && SUB_LEAVE == 9 && SUB_NET == 10);
}

// No virtual (API 41): eventos do KL_RES_DATA sid 0, OPEN_AT e o BEAT proxy
static void testUsbVirtualNode() {
    using namespace usbres;
    uint8_t b[600];
    size_t n = encodeEvMsg(0xBB02, "W", false, "oi pc", 5, b, sizeof(b));
    CHECK(n == 1 + 2 + 1 + 1 + 1 + 5 && b[0] == EV_MSG && b[1] == 0xBB && b[2] == 0x02 && b[3] == 1 &&
          b[4] == 'W' && b[5] == 0 && memcmp(b + 6, "oi pc", 5) == 0);
    n = encodeEvMsg(0xBB02, "", true, "x", 1, b, sizeof(b));
    CHECK(n == 6 && b[3] == 0 && b[4] == 1 && b[5] == 'x');
    CHECK(encodeEvMsg(1, "W", false, "abc", 3, b, 5) == 0);
    n = encodeEvState(3, 2, 0, 0x1CAE, b, sizeof(b));
    CHECK(n == 6 && b[0] == EV_STATE && b[1] == 3 && b[2] == 2 && b[4] == 0x1C && b[5] == 0xAE);
    CHECK(encodeEvState(3, 2, 0, 1, b, 5) == 0);
    n = encodeEvData(1, "\x02\x01", 2, b, sizeof(b));
    CHECK(n == 4 && b[0] == EV_DATA && b[1] == 1 && b[2] == 2 && b[3] == 1);
    // o evento viaja como DATA de sid 0 (nunca e uma sessao)
    uint8_t f[64];
    const size_t fl = encodeDataFrame(EVENT_SID, 9, b, n, f, sizeof(f));
    DataHdr dh;
    CHECK(decodeDataFrame(f, fl, &dh) && dh.sid == 0 && dh.seq == 9 && dh.data[0] == EV_DATA);
    // OPEN_AT
    n = encodeOpenAt(0x1CAE, "rele1", "{\"off\":1}", 9, b, sizeof(b));
    CHECK(n == 4 + 5 + 9 && b[0] == 0x1C && b[1] == 0xAE && b[2] == 5 && b[8] == 9);
    OpenAt oa;
    CHECK(decodeOpenAt(b, n, &oa) && oa.node == 0x1CAE && strcmp(oa.name, "rele1") == 0 &&
          oa.plen == 9 && oa.params[0] == '{');
    CHECK(!decodeOpenAt(b, n - 1, &oa));
    CHECK(encodeOpenAt(0x1CAE, "", nullptr, 0, b, sizeof(b)) == 0);
    CHECK(encodeOpenAt(0x1CAE, "x", "0123456789012345678901234567890123456789012345678", 49, b,
                       sizeof(b)) == 0);  // params > 48
    n = encodeOpenAt(0xFFFF, "rele1", nullptr, 0, b, sizeof(b));
    CHECK(n > 0 && !decodeOpenAt(b, n, &oa));  // broadcast nao e dono
    CHECK(SUB_SEND == 11 && SUB_OPEN_AT == 12 && SUB_HWRITE == 13 && SUB_HCLOSE == 14);
    // BEAT proxy: src = id do PC, flag BFLAG_PROXY, decifra como qualquer BEAT
    using namespace netframe;
    fakenet::Key k{0x5A};
    Cipher c = fakenet::cipher(&k, 0x11);
    const uint16_t pc = packid::pcNodeOf(0x1CAE);
    uint8_t beat[DATA_MAX] = {CAPS_HUB, BFLAG_PROXY, 'p', 'c', '-', '1', 'C', 'A', 'E'};
    Frame fr;
    fr.type = TYPE_BEAT;
    fr.src = pc;
    fr.dst = DST_BROADCAST;
    fr.seq = 77;
    fr.ttl = 4;
    fr.hops = 0;
    fr.dlen = 9;
    fr.data = beat;
    uint8_t air[ADV_MAX];
    const size_t al = encode(fr, c, air, sizeof(air));
    Frame g;
    uint8_t plain[DATA_MAX];
    int net = -1;
    CHECK(al > 0 && decode(air, al, &c, 1, &g, plain, &net) && g.src == 0xFFAE && g.type == TYPE_BEAT &&
          g.data[1] == BFLAG_PROXY && g.data[0] == CAPS_HUB && memcmp(g.data + 2, "pc-1CAE", 7) == 0);
    CHECK((BFLAG_PROXY & (BFLAG_UNPROV | BFLAG_ADMIN)) == 0);
}

static void testPackId() {
    using namespace packid;
    const uint8_t mac[6] = {0x24, 0x0A, 0xC4, 0x12, 0x1C, 0xAE};
    CHECK(nodeFromMac(mac) == 0x1CAE);
    // elo bond do CelerLink -> no da malha (MAC publica, MSB primeiro)
    CHECK(nodeFromLinkId("24:0A:C4:12:1C:AE") == 0x1CAE);
    CHECK(nodeFromLinkId("24:0a:c4:12:1c:ae") == 0x1CAE);
    CHECK(nodeFromLinkId("") == 0);
    CHECK(nodeFromLinkId(nullptr) == 0);
    CHECK(nodeFromLinkId("24:0A:C4:12:1C") == 0);
    CHECK(nodeFromLinkId("24:0A:C4:12:1C:AE:") == 0);
    CHECK(nodeFromLinkId("24:0A:C4:12:1C:AG") == 0);
    // PC no gateway: faixa virtual, nunca o broadcast
    CHECK(pcNodeOf(0x1CAE) == 0xFFAE);
    CHECK(pcNodeOf(0x12FF) == 0xFFFE);
    CHECK(pcNodeOf(0x0000) == 0xFF00);
    CHECK(isVirtual(0xFFAE) && isVirtual(0xFF00) && !isVirtual(0xFFFF) && !isVirtual(0x1CAE));
    char b[16];
    defaultName(0x1CAE, b, sizeof(b));
    CHECK(strcmp(b, "Celer-1CAE") == 0 && strlen(b) <= NAME_LEN);
    pcName(0x1CAE, b, sizeof(b));
    CHECK(strcmp(b, "pc-1CAE") == 0);
}

static void testProvProto() {
    using namespace provproto;
    Invite iv;
    memset(&iv, 0, sizeof(iv));
    snprintf(iv.name, sizeof(iv.name), "bancada");
    for (int i = 0; i < 16; i++) {
        iv.netKey[i] = (uint8_t)i;
        iv.adminKey[i] = (uint8_t)(0xA0 + i);
    }
    uint8_t b[INVITE_MAX + 4];
    const size_t n = encodeInvite(iv, b, sizeof(b));
    CHECK(n == HDR + 1 + 7 + 32 && b[0] == 'C' && b[1] == 'N' && b[2] == 'J' && b[3] == VERSION &&
          b[4] == OP_INVITE && b[5] == 7);
    CHECK(n <= 209);  // cabe no selo do CelerLink (MAX_SEALED)
    CHECK(isProv(b, n));
    Invite out;
    CHECK(decodeInvite(b, n, &out) && strcmp(out.name, "bancada") == 0 &&
          memcmp(out.netKey, iv.netKey, 16) == 0 && memcmp(out.adminKey, iv.adminKey, 16) == 0);
    CHECK(!decodeInvite(b, n - 1, &out));  // truncado
    uint8_t bad[sizeof(b)];
    memcpy(bad, b, n);
    bad[3] = 2;
    CHECK(!isProv(bad, n) && !decodeInvite(bad, n, &out));  // versao errada
    memcpy(bad, b, n);
    bad[5] = 0;
    CHECK(!decodeInvite(bad, n, &out));  // nome vazio
    memcpy(bad, b, n);
    bad[7] = 0;
    CHECK(!decodeInvite(bad, n, &out));  // NUL no meio do nome
    CHECK(encodeInvite(iv, b, n - 1) == 0);  // nao coube
    Invite longo;
    memset(&longo, 0, sizeof(longo));
    memset(longo.name, 'x', sizeof(longo.name));  // 16 sem NUL: > 15
    CHECK(encodeInvite(longo, b, sizeof(b)) == 0);
    // ACK
    uint8_t a[ACK_LEN];
    CHECK(encodeAck(ACK_OK, a, sizeof(a)) == ACK_LEN);
    uint8_t st = 9;
    CHECK(decodeAck(a, ACK_LEN, &st) && st == ACK_OK);
    CHECK(!decodeInvite(a, ACK_LEN, &out));
    CHECK(!decodeAck(b, n, &st));
    CHECK(!isProv((const uint8_t*)"hello", 5));  // selado comum do app passa direto
}

// ------------------------------------------------------------------- AppZip
// Leitor de zip do pacote de app: Utils/AppZip.cpp (POSIX + tinfl do miniz
// vendored; as implementacoes entram na TU do AppZip via CELER_HOST_TEST).
#include "../../main/Utils/AppZip.h"
#include "../../components/LovyanGFX/src/lgfx/utility/lgfx_miniz.h"  // tdefl p/ gerar entrada deflada
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static void zPush16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back((uint8_t)(x & 0xFF));
    v.push_back((uint8_t)(x >> 8));
}
static void zPush32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; i++) v.push_back((uint8_t)((x >> (8 * i)) & 0xFF));
}

struct ZipTEntry {
    const char* name;
    const uint8_t* data;
    uint32_t len;
    bool deflate;
    bool isDir;
};

// Escritor minimalista de zip (só para o teste; o device nunca escreve zip):
// cabecalhos locais com tamanhos no proprio header (sem data descriptor) +
// central directory + EOCD sem comentario.
static bool buildZip(const char* path, const ZipTEntry* es, int n) {
    std::vector<uint8_t> z, cd;
    for (int i = 0; i < n; i++) {
        const ZipTEntry& e = es[i];
        uint32_t off = (uint32_t)z.size();
        std::vector<uint8_t> payload;
        uint16_t method = 0;
        if (e.deflate) {
            method = 8;
            payload.resize(e.len + 64);
            size_t got = tdefl_compress_mem_to_mem(payload.data(), payload.size(), e.data, e.len, 128);
            if (got == 0) return false;
            payload.resize(got);
        } else {
            payload.assign(e.data, e.data + e.len);
        }
        uint32_t crc = e.isDir ? 0 : hostframe::crc32(e.data, e.len);  // CRC do NAO comprimido
        uint16_t nameLen = (uint16_t)strlen(e.name);
        zPush32(z, 0x04034b50);
        zPush16(z, 20); zPush16(z, 0); zPush16(z, method);
        zPush16(z, 0); zPush16(z, 0x21);
        zPush32(z, crc);
        zPush32(z, (uint32_t)payload.size());
        zPush32(z, e.isDir ? 0 : e.len);
        zPush16(z, nameLen); zPush16(z, 0);
        z.insert(z.end(), e.name, e.name + nameLen);
        z.insert(z.end(), payload.begin(), payload.end());

        zPush32(cd, 0x02014b50);
        zPush16(cd, 20); zPush16(cd, 20); zPush16(cd, 0); zPush16(cd, method);
        zPush16(cd, 0); zPush16(cd, 0x21);
        zPush32(cd, crc);
        zPush32(cd, (uint32_t)payload.size());
        zPush32(cd, e.isDir ? 0 : e.len);
        zPush16(cd, nameLen);
        zPush16(cd, 0); zPush16(cd, 0); zPush16(cd, 0); zPush16(cd, 0);
        zPush32(cd, e.isDir ? 0x10 : 0);
        zPush32(cd, off);
        cd.insert(cd.end(), e.name, e.name + nameLen);
    }
    uint32_t cdOff = (uint32_t)z.size();
    z.insert(z.end(), cd.begin(), cd.end());
    zPush32(z, 0x06054b50);
    zPush16(z, 0); zPush16(z, 0);
    zPush16(z, (uint16_t)n); zPush16(z, (uint16_t)n);
    zPush32(z, (uint32_t)cd.size());
    zPush32(z, cdOff);
    zPush16(z, 0);
    FILE* f = fopen(path, "wb");
    if (f == nullptr) return false;
    fwrite(z.data(), 1, z.size(), f);
    fclose(f);
    return true;
}

static void testAppZip() {
    using namespace celer::appzip;
    bool isDir = false;
    CHECK(nameSafe("Pkg/main.js", &isDir) && !isDir);
    CHECK(nameSafe("Pkg/data/", &isDir) && isDir);
    CHECK(nameSafe("main.js", nullptr));
    CHECK(!nameSafe("", nullptr));
    CHECK(!nameSafe("/abs.js", nullptr));
    CHECK(!nameSafe("../x", nullptr));
    CHECK(!nameSafe("a/../b.js", nullptr));
    CHECK(!nameSafe("a/b/../../c", nullptr));
    CHECK(nameSafe("a..b.js", nullptr));  // ".." so e traversal como segmento
    CHECK(!nameSafe("a\\b.js", nullptr));
    CHECK(!nameSafe("a//b.js", nullptr));
    std::string longo(kMaxName, 'x');
    CHECK(!nameSafe(longo.c_str(), nullptr));
    CHECK(!nameSafe("acento\xe7.txt", nullptr));  // fora do ASCII imprimivel

    mkdir("/tmp/celeros_zt", 0755);
    mkdir("/tmp/celeros_zt/out", 0755);
    static const uint8_t JS[] = "System.println('oi do pacote');\n";
    uint8_t pad[400];
    for (int i = 0; i < 400; i++) pad[i] = (uint8_t)('A' + (i % 26));  // repetitivo: LZ abrevia

    ZipTEntry es[] = {
        {"Pkg/", nullptr, 0, false, true},
        {"Pkg/main.js", JS, (uint32_t)(sizeof(JS) - 1), false, false},
        {"Pkg/padrao.bin", pad, sizeof(pad), true, false},
        {"Pkg/vazio.bin", (const uint8_t*)"", 0, false, false},
    };
    const char* zpath = "/tmp/celeros_zt/app.zip";
    CHECK(buildZip(zpath, es, 4));

    Reader z;
    CHECK(z.open(zpath));
    CHECK(z.count() == 4);
    Entry e;
    CHECK(z.stat(0, &e) && e.isDir && strcmp(e.name, "Pkg/") == 0);
    CHECK(z.stat(1, &e) && !e.isDir && e.method == 0 && e.uncompSize == sizeof(JS) - 1);
    CHECK(z.stat(2, &e) && e.method == 8 && e.uncompSize == sizeof(pad));
    CHECK(z.stat(3, &e) && e.uncompSize == 0 && !e.isDir);

    CHECK(z.extractTo(1, "/tmp/celeros_zt/out/main.js"));
    CHECK(z.extractTo(2, "/tmp/celeros_zt/out/padrao.bin"));
    CHECK(z.extractTo(3, "/tmp/celeros_zt/out/vazio.bin"));
    uint8_t back[512];
    FILE* f = fopen("/tmp/celeros_zt/out/main.js", "rb");
    size_t got = f ? fread(back, 1, sizeof(back), f) : 0;
    if (f) fclose(f);
    CHECK(got == sizeof(JS) - 1 && memcmp(back, JS, got) == 0);
    f = fopen("/tmp/celeros_zt/out/padrao.bin", "rb");
    got = f ? fread(back, 1, sizeof(back), f) : 0;
    if (f) fclose(f);
    CHECK(got == sizeof(pad) && memcmp(back, pad, got) == 0);  // deflate ida e volta
    f = fopen("/tmp/celeros_zt/out/vazio.bin", "rb");
    got = f ? fread(back, 1, sizeof(back), f) : 0;
    if (f) fclose(f);
    CHECK(got == 0);
    z.close();

    // CRC quebrado: extrai falha e NAO deixa o arquivo truncado para tras
    CHECK(buildZip(zpath, es, 4));
    {
        FILE* g = fopen(zpath, "r+b");
        fseek(g, 60, SEEK_SET);  // dentro do dado de main.js (local comeca em 41)
        int c = fgetc(g);
        fseek(g, 60, SEEK_SET);
        fputc(c ^ 0xFF, g);
        fclose(g);
    }
    CHECK(z.open(zpath));
    CHECK(!z.extractTo(1, "/tmp/celeros_zt/out/main.js"));
    struct stat st;
    CHECK(stat("/tmp/celeros_zt/out/main.js", &st) != 0);
    z.close();

    // zip truncado (sem EOCD) nao abre
    CHECK(buildZip(zpath, es, 4));
    {
        struct stat sz;
        stat(zpath, &sz);
        FILE* g = fopen(zpath, "r+b");
        ftruncate(fileno(g), (off_t)sz.st_size - 10);
        fclose(g);
    }
    CHECK(!z.open(zpath));

    // traversal no nome rejeita na abertura
    ZipTEntry evil[] = {{"../evil.txt", JS, (uint32_t)(sizeof(JS) - 1), false, false}};
    CHECK(buildZip("/tmp/celeros_zt/evil.zip", evil, 1));
    CHECK(!z.open("/tmp/celeros_zt/evil.zip"));

    // metodo desconhecido (12: implosionado) rejeita na abertura
    ZipTEntry one[] = {{"Pkg/x.js", JS, (uint32_t)(sizeof(JS) - 1), false, false}};
    CHECK(buildZip("/tmp/celeros_zt/m.zip", one, 1));
    {
        FILE* g = fopen("/tmp/celeros_zt/m.zip", "r+b");
        fseek(g, 8, SEEK_SET);           // method no cabecalho local
        fputc(12, g);
        fseek(g, -22 - 46 - 8 + 10, SEEK_END);  // method no central directory
        fputc(12, g);
        fclose(g);
    }
    CHECK(!z.open("/tmp/celeros_zt/m.zip"));

    // mentira no tamanho declarado: bomba guardada pelo teto do uncomp
    ZipTEntry infl[] = {{"Pkg/p.bin", pad, sizeof(pad), true, false}};
    CHECK(buildZip("/tmp/celeros_zt/b.zip", infl, 1));
    {
        FILE* g = fopen("/tmp/celeros_zt/b.zip", "r+b");
        fseek(g, -22 - 46 - 9 + 24, SEEK_END);  // uncomp no central directory ("Pkg/p.bin" = 9)
        fputc(5, g); fputc(0, g); fputc(0, g); fputc(0, g);
        fclose(g);
    }
    CHECK(z.open("/tmp/celeros_zt/b.zip"));
    CHECK(z.count() == 1);
    CHECK(!z.extractTo(0, "/tmp/celeros_zt/out/p.bin"));
    z.close();

    // zip vazio (so EOCD) abre com 0 entradas
    {
        std::vector<uint8_t> ev;
        zPush32(ev, 0x06054b50);
        zPush16(ev, 0); zPush16(ev, 0); zPush16(ev, 0); zPush16(ev, 0);
        zPush32(ev, 0); zPush32(ev, 0); zPush16(ev, 0);
        FILE* g = fopen("/tmp/celeros_zt/vazio.zip", "wb");
        fwrite(ev.data(), 1, ev.size(), g);
        fclose(g);
    }
    CHECK(z.open("/tmp/celeros_zt/vazio.zip"));
    CHECK(z.count() == 0);
    z.close();

    // entrada demais (tetos do pacote) rejeita
    {
        ZipTEntry muitos[65];
        static uint8_t dot[1] = {'x'};
        static char nomes[65][16];
        for (int i = 0; i < 65; i++) {
            snprintf(nomes[i], sizeof(nomes[i]), "Pkg/f%d.js", i);
            muitos[i] = {nomes[i], dot, 1, false, false};
        }
        CHECK(buildZip("/tmp/celeros_zt/muitos.zip", muitos, 65));
        CHECK(!z.open("/tmp/celeros_zt/muitos.zip"));
    }
}

// ------------------------------------------------------------- AppZip adversarial
// O leitor de zip e um parser de entrada NAO CONFIavel (vem do hub, do OTA e
// do cabo): cada caso aqui mente de um jeito diferente e espera a recusa
// EXATA que o AppZip.cpp promete no header — sem estouro de alocacao, sem
// escrita fora do lugar e sem arquivo truncado deixado para tras.

// Escritor de zip de UMA entrada a partir de um payload CRU (o buildZip
// comprime sempre; aqui o teste controla o stream exato que vai no ar,
// para poder truncar o deflate no meio de um bloco)
static bool buildZipRaw(const char* path, const char* name, const uint8_t* payload,
                        uint32_t plen, uint32_t uncomp, uint32_t crc) {
    std::vector<uint8_t> z;
    uint16_t nameLen = (uint16_t)strlen(name);
    zPush32(z, 0x04034b50);
    zPush16(z, 20); zPush16(z, 0); zPush16(z, 8);   // metodo 8 (deflate)
    zPush16(z, 0); zPush16(z, 0x21);
    zPush32(z, crc);
    zPush32(z, plen);
    zPush32(z, uncomp);
    zPush16(z, nameLen); zPush16(z, 0);
    z.insert(z.end(), name, name + nameLen);
    z.insert(z.end(), payload, payload + plen);
    uint32_t cdOff = (uint32_t)z.size();
    zPush32(z, 0x02014b50);
    zPush16(z, 20); zPush16(z, 20); zPush16(z, 0); zPush16(z, 8);
    zPush16(z, 0); zPush16(z, 0x21);
    zPush32(z, crc);
    zPush32(z, plen);
    zPush32(z, uncomp);
    zPush16(z, nameLen);
    zPush16(z, 0); zPush16(z, 0); zPush16(z, 0); zPush16(z, 0);
    zPush32(z, 0);
    zPush32(z, 0);
    z.insert(z.end(), name, name + nameLen);
    uint32_t cdSize = (uint32_t)z.size() - cdOff;
    zPush32(z, 0x06054b50);
    zPush16(z, 0); zPush16(z, 0);
    zPush16(z, 1); zPush16(z, 1);
    zPush32(z, cdSize);
    zPush32(z, cdOff);
    zPush16(z, 0);
    FILE* f = fopen(path, "wb");
    if (f == nullptr) return false;
    fwrite(z.data(), 1, z.size(), f);
    fclose(f);
    return true;
}

// Patch de um uint32 LE em offset absoluto (o zip mentiroso do teste)
static void zipPatch32(const char* path, long off, uint32_t v) {
    FILE* g = fopen(path, "r+b");
    if (g == nullptr) return;
    fseek(g, off, SEEK_SET);
    for (int i = 0; i < 4; i++) fputc((int)((v >> (8 * i)) & 0xFF), g);
    fclose(g);
}

// Inicio do central directory de um zip de 1 entrada sem comentario
// (buildZip/buildZipRaw): local + CD + EOCD de 22 no fim
static long zipCdOff(const char* path, long nameLen) {
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size - 22 - (46 + nameLen) : -1;
}

static bool zipAbsent(const char* p) {
    struct stat st;
    return stat(p, &st) != 0;
}

static void testAppZipAdversarial() {
    using namespace celer::appzip;
    mkdir("/tmp/celeros_zt", 0755);
    mkdir("/tmp/celeros_zt/out", 0755);
    static uint8_t PAD[400];  // padrao LZ-friendly, igual ao pad do testAppZip
    for (int i = 0; i < 400; i++) PAD[i] = (uint8_t)('A' + (i % 26));
    static uint8_t big[100 * 1024];
    for (size_t i = 0; i < sizeof(big); i++) big[i] = (uint8_t)('a' + (i % 7));
    static uint8_t back[100 * 1024 + 16];
    ZipTEntry one[] = {{"Pkg/x.js", PAD, sizeof(PAD), true, false}};
    const char* zpath = "/tmp/celeros_zt/adv.zip";
    const char* out = "/tmp/celeros_zt/out/adv.bin";
    Reader z;

    // ---- metodo desconhecido (6 = implode, 7 = reservado) rejeita na
    // abertura, com a mentira gravada nos DOIS cabecalhos (local e CD)
    for (int method = 6; method <= 7; method++) {
        CHECK(buildZip(zpath, one, 1));
        long cd = zipCdOff(zpath, 8);
        CHECK(cd > 0);
        FILE* g = fopen(zpath, "r+b");
        fseek(g, 8, SEEK_SET); fputc(method, g);        // method do cabecalho local
        fseek(g, cd + 10, SEEK_SET); fputc(method, g);  // method do central directory
        fclose(g);
        CHECK(!z.open(zpath));
    }

    // ---- nomes venenosos no central directory: nameSafe recusa na abertura
    // (barra inicial, barra invertida, nao-ASCII; o ".." em segmento ja tem
    // caso proprio no testAppZip com o evil.zip)
    const char* evilNames[] = {"/absoluto.txt", "Pkg\\x.js", "acento\xe7.txt"};
    for (int i = 0; i < 3; i++) {
        ZipTEntry evil[] = {{evilNames[i], PAD, sizeof(PAD), true, false}};
        CHECK(buildZip(zpath, evil, 1));
        CHECK(!z.open(zpath));
    }

    // ---- zip truncado no meio do deflate: cabecalhos HONESTOS com um stream
    // que acaba antes da hora (falta o fim do bloco final). A abertura passa
    // (o CD nao mente) e a extracao falha sem deixar o destino para tras
    {
        uint8_t stream[1024];
        size_t clen = tdefl_compress_mem_to_mem(stream, sizeof(stream), PAD, sizeof(PAD), 128);
        CHECK(clen > 12 && clen < sizeof(stream));
        CHECK(buildZipRaw(zpath, "Pkg/t.bin", stream, (uint32_t)(clen - 6), sizeof(PAD),
                          hostframe::crc32(PAD, sizeof(PAD))));
        CHECK(z.open(zpath));
        Entry e;
        CHECK(z.stat(0, &e) && e.uncompSize == sizeof(PAD) && e.method == 8);
        CHECK(!z.extractTo(0, out));
        CHECK(zipAbsent(out));  // truncado: nada de lixo parcial
        z.close();
    }

    // ---- compSize passado do fim do arquivo (so o CD mente): abre, a
    // extracao bate no EOF do dado comprimido e falha limpa
    CHECK(buildZip(zpath, one, 1));
    zipPatch32(zpath, zipCdOff(zpath, 8) + 20, 100000);  // comp no CD
    CHECK(z.open(zpath));
    CHECK(!z.extractTo(0, out));
    CHECK(zipAbsent(out));
    z.close();

    // ---- EOCD depois de comentario de 4 KB EXATOS: a janela de busca
    // (kEocdScan = 22 + 4096) pega na borda; um byte a mais rejeita
    CHECK(buildZip(zpath, one, 1));
    {
        struct stat st;
        stat(zpath, &st);
        long base = (long)st.st_size;
        FILE* g = fopen(zpath, "ab");
        for (int i = 0; i < 4096; i++) fputc('A', g);
        fclose(g);
        zipPatch32(zpath, base - 2, 4096);  // comment length do EOCD
    }
    CHECK(z.open(zpath));
    CHECK(z.count() == 1);
    z.close();
    CHECK(buildZip(zpath, one, 1));
    {
        struct stat st;
        stat(zpath, &st);
        long base = (long)st.st_size;
        FILE* g = fopen(zpath, "ab");
        for (int i = 0; i < 4097; i++) fputc('A', g);
        fclose(g);
        zipPatch32(zpath, base - 2, 4097);  // fora da janela de 4 KB: sem EOCD
    }
    CHECK(!z.open(zpath));

    // ---- stored com compSize != uncompSize: o CRC do conteudo BATE (os
    // bytes sao os mesmos); so a conferencia dos tamanhos pega a mentira
    ZipTEntry stored[] = {{"Pkg/s.bin", PAD, sizeof(PAD), false, false}};
    CHECK(buildZip(zpath, stored, 1));
    zipPatch32(zpath, zipCdOff(zpath, 9) + 24, sizeof(PAD) + 1);  // uncomp no CD
    CHECK(z.open(zpath));
    {
        Entry e;
        CHECK(z.stat(0, &e) && e.uncompSize == sizeof(PAD) + 1);  // stat reflete a mentira do CD
        CHECK(!z.extractTo(0, out));
        CHECK(zipAbsent(out));
    }
    z.close();

    // ---- bomba pela mentira ALTA no uncomp (deflate honesto de 400 B que
    // "descomprimiria" 15 MB): o streaming nunca aloca pelo declarado; a
    // extracao falha no done != uncompSize, sem estourar nada
    CHECK(buildZip(zpath, one, 1));
    zipPatch32(zpath, zipCdOff(zpath, 8) + 24, 0x00F00000u);
    CHECK(z.open(zpath));
    CHECK(!z.extractTo(0, out));
    CHECK(zipAbsent(out));
    z.close();

    // ---- streaming acima da janela de 32 KB (entrada de 100 KB): o dicionario
    // LZ descarrega e recomeca no meio da entrada — round-trip integral
    {
        ZipTEntry Grande[] = {{"Pkg/big.bin", big, sizeof(big), true, false}};
        CHECK(buildZip(zpath, Grande, 1));
        CHECK(z.open(zpath));
        Entry e;
        CHECK(z.stat(0, &e) && e.uncompSize == sizeof(big));
        CHECK(z.extractTo(0, out));
        FILE* f = fopen(out, "rb");
        size_t got = f ? fread(back, 1, sizeof(back), f) : 0;
        if (f) fclose(f);
        CHECK(got == sizeof(big) && memcmp(back, big, sizeof(big)) == 0);
        z.close();
    }
}

// ------------------------------------------------------------- AppPackage
// Instalacao do pacote .zip (Utils/AppPackage.cpp): validacao, staging e
// troca com rollback.
#include "../../main/Utils/AppPackage.h"
#include "../../main/Utils/InstallMarker.h"
#include <filesystem>

static bool existsPathSt(const char* p) {
    struct stat st;
    return stat(p, &st) == 0;
}

static std::string slurpZip(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == nullptr) return "<ausente>";
    std::string out;
    char buf[256];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return out;
}

static void testAppPackage() {
    using namespace celer::apppkg;
    mkdir("/tmp/celeros_zt", 0755);
    static const uint8_t JS1[] = "var v = 1;\nSystem.println('zip v1');\n";
    static const uint8_t JS2[] = "System.println('zip v2');\n";
    static const uint8_t BIN[] = "asset0123456789asset0123456789";
    const char* meta =
        "{\"name\":\"Teste Zip\",\"packageName\":\"teste.zip\",\"version\":\"1.0.0\","
        "\"author\":\"eu\",\"description\":\"t\"}";
    ZipTEntry es1[] = {
        {"app.json", (const uint8_t*)meta, (uint32_t)strlen(meta), false, false},
        {"main.js", JS1, (uint32_t)(sizeof(JS1) - 1), false, false},
        {"arte.bin", BIN, (uint32_t)(sizeof(BIN) - 1), true, false},
    };
    ZipTEntry es2[] = {
        {"app.json", (const uint8_t*)meta, (uint32_t)strlen(meta), false, false},
        {"main.js", JS2, (uint32_t)(sizeof(JS2) - 1), false, false},
        {"arte.bin", BIN, (uint32_t)(sizeof(BIN) - 1), true, false},
    };
    const char* dest = "/tmp/celeros_zt/pkg";
    const char* zpath = "/tmp/celeros_zt/pkg.zip";

    // 1a instalacao
    CHECK(buildZip(zpath, es1, 3));
    Result res;
    CHECK(installZip(zpath, dest, &res));
    CHECK(res.ok && res.files == 3);
    CHECK(slurpZip("/tmp/celeros_zt/pkg/main.js") == (const char*)JS1);
    CHECK(slurpZip("/tmp/celeros_zt/pkg/arte.bin") == (const char*)BIN);
    CHECK(slurpZip("/tmp/celeros_zt/pkg/app.json") == meta);
    CHECK(!existsPathSt("/tmp/celeros_zt/pkg.new") && !existsPathSt("/tmp/celeros_zt/pkg.old"));

    // update: v2 substitui o main.js inteiro
    CHECK(buildZip(zpath, es2, 3));
    CHECK(installZip(zpath, dest, &res));
    CHECK(res.ok && slurpZip("/tmp/celeros_zt/pkg/main.js") == (const char*)JS2);

#if CONFIG_IDF_TARGET_ESP32S31
    // A extracao e por fluxo. O limite de expansao independe da taxa de compressao.
    std::vector<uint8_t> native(kMaxNativeS31 + 1, 0);
    ZipTEntry large[] = {es1[0], es1[1], {"core.bin", native.data(), kMaxNativeS31, true, false}};
    CHECK(buildZip(zpath, large, 3));
    CHECK(installZip(zpath, dest, &res));
    CHECK(res.bytes == kMaxNativeS31 + strlen(meta) + sizeof(JS1) - 1);
    large[2] = {"core.bin", native.data(), kMaxNativeS31 + 1, true, false};
    CHECK(buildZip(zpath, large, 3));
    CHECK(!installZip(zpath, dest, &res));
    large[2] = {"icon.png", native.data(), kMaxFileUncompPsram + 1, true, false};
    CHECK(buildZip(zpath, large, 3));
    CHECK(!installZip(zpath, dest, &res));
    CHECK(buildZip(zpath, es2, 3));
    CHECK(installZip(zpath, dest, &res));
#endif

    // falha no meio (CRC do app.json): app antigo INTACTO e sem lixo de staging
    CHECK(buildZip(zpath, es1, 3));
    {
        FILE* g = fopen(zpath, "r+b");
        fseek(g, 50, SEEK_SET);  // dado do app.json (local: 30 de header + 8 de nome)
        int c = fgetc(g);
        fseek(g, 50, SEEK_SET);
        fputc(c ^ 0xFF, g);
        fclose(g);
    }
    CHECK(!installZip(zpath, dest, &res));
    CHECK(slurpZip("/tmp/celeros_zt/pkg/main.js") == (const char*)JS2);
    CHECK(!existsPathSt("/tmp/celeros_zt/pkg.new") && !existsPathSt("/tmp/celeros_zt/pkg.old"));

    // sem app.json nao e pacote
    ZipTEntry semMeta[] = {{"main.js", JS1, (uint32_t)(sizeof(JS1) - 1), false, false}};
    CHECK(buildZip(zpath, semMeta, 1));
    CHECK(!installZip(zpath, dest, &res));
    CHECK(slurpZip("/tmp/celeros_zt/pkg/main.js") == (const char*)JS2);

    // mentira no tamanho declarado: teto por arquivo rejeita ANTES de extrair
    CHECK(buildZip(zpath, es1, 3));
    {
        FILE* g = fopen(zpath, "r+b");
        // CD: 3 entradas (app.json=8, main.js=7, arte.bin=8) + EOCD 22
        long cdStart = (long)slurpZip(zpath).size() - 22 - (46 + 8) - (46 + 7) - (46 + 8);
        fseek(g, cdStart + (46 + 8) + (46 + 7) + 24, SEEK_SET);  // uncomp da arte.bin
        fputc(0xFF, g); fputc(0xFF, g); fputc(0xFF, g); fputc(0x7F, g);
        fclose(g);
    }
    CHECK(!installZip(zpath, dest, &res));
    CHECK(slurpZip("/tmp/celeros_zt/pkg/main.js") == (const char*)JS2);
}

// ------------------------------------------------ AppPackage: recuperacao
// Queda de energia entre os renames da troca: o boot seguinte tem que devolver
// a ultima versao que rodou. Cobre os quatro estados possiveis do staging.
static void writeTextSt(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "w");
    if (f == nullptr) return;
    fputs(text, f);
    fclose(f);
}

static void testModuleRefs() {
    namespace fs = std::filesystem;
    celer::ModuleRefs refs;
    CHECK(refs.add(" \n {} \r"));
    CHECK(refs.add(R"({"engine":"1.0", "ui" : "2"})"));
    CHECK(refs.needed("engine", "1.0") && !refs.needed("engine", "1"));
    CHECK(refs.needed("ui", "2") && !refs.needed("ui2", "2"));
    for (const char* bad : {"", "{", R"({"a":"1")", R"({"a":"1",})", R"({"a":"1","b":)",
                            R"({"a":"1"}x)", R"({"a":true})", R"({"a":[]})", R"({"a":"\"b"})"}) {
        CHECK(!refs.add(bad));
    }
    CHECK(!refs.add(std::string("{}\0", 3)));
    std::string many = "{";
    for (int i = 0; i < 32; ++i) {
        if (i) many += ",";
        many += "\"mod" + std::to_string(i) + "\":\"1\"";
    }
    CHECK(refs.add(many + "}") && refs.needed("mod31", "1"));
    CHECK(!refs.add(many + ",\"extra\":\"1\"}"));
    celer::ModuleRefs full;
    for (int i = 0; i < 128; ++i) {
        CHECK(full.add("{\"lib\":\"" + std::to_string(i) + "\"}"));
    }
    CHECK(full.add(R"({"lib":"0"})"));
    CHECK(!full.add(R"({"lib":"128"})"));

    char temp[] = "/tmp/celeros_refs_XXXXXX";
    const char* root = mkdtemp(temp);
    CHECK(root != nullptr);
    if (!root) return;
    const std::string apps = std::string(root) + "/apps";
    CHECK(refs.collect(apps.c_str(), slurpZip));  // cartao novo
    fs::create_directories(apps + "/A");
    const std::string deps = apps + "/A/deps.json";
    writeTextSt(deps, R"({"shared":"3.1"})");
    CHECK(refs.collect(apps.c_str(), slurpZip) && refs.needed("shared", "3.1"));
    CHECK(!refs.collect(deps.c_str(), slurpZip));  // opendir falhou
    CHECK(!refs.collect(apps.c_str(), [](const char*) { return std::string(); }));
    writeTextSt(deps, R"({"shared":"3.1","other":)");
    CHECK(!refs.collect(apps.c_str(), slurpZip));
    fs::remove(deps);
    fs::create_directories(apps + "/.install/A.old");
    CHECK(!refs.collect(apps.c_str(), slurpZip));
    fs::remove_all(apps + "/.install");
    for (int i = 1; i < 50; ++i) fs::create_directory(apps + "/" + std::to_string(i));
    CHECK(refs.collect(apps.c_str(), slurpZip));
    fs::create_directory(apps + "/extra");
    writeTextSt(apps + "/extra/deps.json", R"({"extra":"7"})");
    CHECK(!refs.collect(apps.c_str(), slurpZip));
    fs::remove_all(root);
}

static void testSdFormat() {
    using namespace celer::sd_format;
    constexpr uint32_t sectors = 30 * 1024 * 1024;
    Request request;
    CHECK(!request.matches(0, 0));
    request = {Mode::Initialize, 27, sectors};
    CHECK(!request.matches(27, sectors));
    request.mode = Mode::Erase;
    CHECK(request.matches(27, sectors));
    CHECK(!request.matches(28, sectors));
    CHECK(!request.matches(27, sectors / 2));
    request.mode = Mode::ProbeAndErase;
    CHECK(request.matches(27, sectors));
    // Apenas os setores da amostra existem neste cartao simulado.
    uint32_t buffer[128];
    std::map<uint32_t, std::array<uint32_t,128>> disk;
    uint32_t capacity = sectors;
    auto store = [&](uint32_t n, const uint32_t* data) {
        CHECK(n >= 16384 && n < sectors);
        memcpy(disk[n % capacity].data(), data, sizeof(buffer));
        return true;
    };
    auto load = [&](uint32_t n, uint32_t* data) {
        memcpy(data, disk.at(n % capacity).data(), sizeof(buffer));
        return true;
    };
    CHECK(probe(100, 42, buffer, store, load).checked == 0 && disk.empty());
    auto ok = probe(sectors, 42, buffer, store, load);
    CHECK(ok.checked == disk.size() && ok.checked > 20 && !ok.errors && !ok.aliases);
    CHECK(disk.count(sectors - 1) == 1);
    capacity = 2 * 1024 * 1024;
    disk.clear();
    auto wrapped = probe(sectors, 98, buffer, store, load);
    CHECK(wrapped.errors && wrapped.aliases == wrapped.errors && wrapped.firstBad == 16384);
    capacity = sectors;
    auto corrupt = [&](uint32_t n, uint32_t* data) {
        load(n, data);
        if (n == sectors - 1) data[36] ^= 1;
        return true;
    };
    auto bad = probe(sectors, 123, buffer, store, corrupt);
    CHECK(bad.errors == 1 && bad.firstBad == sectors - 1 && bad.aliases == 0);
    auto fail = [](uint32_t, uint32_t*) { return false; };
    CHECK(probe(sectors, 1, buffer, fail, load).errors == 1);
    CHECK(probe(sectors, 1, buffer, store, fail).errors == 1);

    CHECK(parseLimit("256MB") == 500000 && parseLimit("64MB") == 125000);
    for (const auto* arg : {"", "0", "-1MB", "255mb", "63MB", "257MB", "256MBx", "999999999MB"})
        CHECK(!parseLimit(arg));
    request = {Mode::Limited, 27, sectors, maxSectors};
    CHECK(request.matches(27, sectors) && !request.matches(28, sectors));
    request.limit++;
    CHECK(!request.matches(27, sectors));
    disk.clear();
    auto confined = [&](uint32_t n, const uint32_t* data) {
        CHECK(n >= 127 && n < maxSectors);
        memcpy(disk[n].data(), data, sizeof(buffer));
        return true;
    };
    auto small = probePrefix(maxSectors, 24, buffer, confined, load);
    CHECK(small.checked == 3907 && !small.errors && disk.count(499999));
    auto defective = [&](uint32_t n, uint32_t* data) {
        load(n, data);
        if (n >= 262144) data[127] ^= 7;
        return true;
    };
    auto edge = probePrefix(maxSectors, 45, buffer, confined, defective);
    CHECK(edge.errors && edge.firstBad == 262271);
    const uint32_t reduced = smallerPrefix(maxSectors, edge.firstBad);
    CHECK(reduced == 120 * 2048);
    CHECK(!probePrefix(reduced, 56, buffer, confined, defective).errors);
    CHECK(!smallerPrefix(minSectors, 0) && smallerPrefix(maxSectors, 127) == 250000);
    uint8_t mbr[512] = {};
    mbr[510] = 0x55; mbr[511] = 0xaa; mbr[450] = 12; mbr[454] = 63;
    for (unsigned i = 0; i < 4; ++i) mbr[458+i] = (maxSectors-63) >> (8*i);
    CHECK(partitionEnd(mbr, maxSectors) == maxSectors);
    CHECK(!partitionEnd(mbr, maxSectors - 1));
    mbr[466] = 12;
    CHECK(!partitionEnd(mbr, maxSectors));
    mbr[466] = 0;
    mbr[461] = 255;
    CHECK(!partitionEnd(mbr, maxSectors));
}

static void testFileReplace() {
    using namespace celer::file_replace;
    namespace fs = std::filesystem;
    const std::string root = "/tmp/celeros_replace";
    fs::remove_all(root);
    fs::create_directory(root);
    const std::string from = root + "/novo", to = root + "/dados";
    const std::string backup = to + ".bak";
    writeTextSt(from, "novo");
    writeTextSt(to, "anterior");
    writeTextSt(to + ".tmp", "original");

    // O temporario pode ter o tamanho correto e setores corrompidos.
    const std::string staged = root + "/sd.tmp";
    CHECK(!matches(staged.c_str(), 0, 0));
    writeTextSt(staged, "");
    CHECK(matches(staged.c_str(), 0, 0));
    std::string data(8192+17, 'a');
    data[4096] = 'b';
    const auto crc = hostframe::crc32(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    writeTextSt(staged, data.c_str());
    CHECK(matches(staged.c_str(), data.size(), crc));
    CHECK(!matches(staged.c_str(), data.size()+1, crc));
    CHECK(!matches(staged.c_str(), 0, 0));
    data[4096] = 'a';
    writeTextSt(staged, data.c_str());
    CHECK(!matches(staged.c_str(), data.size(), crc));

    // Duas gravacoes simultaneas e uma sobra (ou origem) com nome .tmp.
    Path a, b;
    FILE* fa = openTemp(to.c_str(), a);
    FILE* fb = openTemp(to.c_str(), b);
    CHECK(fa && fb && strcmp(a.get(), b.get()) != 0);
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    CHECK(slurpZip((to + ".tmp").c_str()) == "original");

    // O host sobrescreve por rename. Simula a recusa do FAT e falhas
    // em cada etapa, executando os demais renames em arquivos reais.
    int calls = 0, firstError = EXDEV, failAt = 0;
    bool failRestore = false;
    auto move = [&](const char* src, const char* dst) {
        ++calls;
        if (calls == 1 && firstError) { errno = firstError; return -1; }
        if (calls == failAt || (calls == 4 && failRestore)) { errno = EIO; return -1; }
        return rename(src, dst);
    };
    auto replace = [&]() {
        calls = 0;
        return replaceFat(from.c_str(), to.c_str(), move);
    };
    for (int error : {EXDEV, EIO, EACCES, ENOSPC}) {
        firstError = error;
        CHECK(!replace() && calls == 1);
        CHECK(slurpZip(to.c_str()) == "anterior" && slurpZip(from.c_str()) == "novo");
    }
    firstError = EEXIST;
    fs::create_directory(root + "/pasta");
    calls = 0;
    CHECK(!replaceFat(from.c_str(), (root + "/pasta").c_str(), move) && calls == 1);
    CHECK(fs::is_directory(root + "/pasta") && slurpZip(from.c_str()) == "novo");
    writeTextSt(backup, "reserva");
    failAt = 3;
    CHECK(!replace() && calls == 4);
    CHECK(slurpZip(backup.c_str()) == "reserva");
    CHECK(!fs::exists(to + ".ba1") && slurpZip(to.c_str()) == "anterior");
    fs::remove(backup);
    for (int step : {2, 3}) {
        failAt = step;
        CHECK(!replace());
        CHECK(slurpZip(to.c_str()) == "anterior" && slurpZip(from.c_str()) == "novo");
        CHECK(!fs::exists(backup));
    }
    failRestore = true;
    CHECK(!replace() && calls == 4);
    CHECK(slurpZip(backup.c_str()) == "anterior" && slurpZip(from.c_str()) == "novo");
    fs::rename(backup, to);
    failAt = 0;
    failRestore = false;
    CHECK(replace() && calls == 3);
    CHECK(slurpZip(to.c_str()) == "novo" && !fs::exists(backup) && !fs::exists(from));
    firstError = 0;
    writeTextSt(from, "direto");
    CHECK(replace() && calls == 1 && slurpZip(to.c_str()) == "direto");
    fs::remove_all(root);
}

static void makeAppSt(const std::string& dir, const char* js) {
    mkdir(dir.c_str(), 0755);
    writeTextSt(dir + "/app.json", "{\"name\":\"X\",\"packageName\":\"x\",\"version\":\"1.0.0\"}");
    writeTextSt(dir + "/main.js", js);
}

static void testAppPackageRecover() {
    using namespace celer::apppkg;
    namespace fs = std::filesystem;
    const fs::path root = "/tmp/celeros_rec";
    fs::remove_all(root);
    const std::string apps = (root / "apps").string();
    const std::string stage = apps + "/.install";
    mkdir(root.string().c_str(), 0755);
    mkdir(apps.c_str(), 0755);
    mkdir(stage.c_str(), 0755);

    // 1. queda entre rename(dest->.old) e rename(.new->dest): o .old volta
    //    (ultima versao que rodou); o .new nao confirmado e descartado
    makeAppSt(stage + "/A.old", "var v = 'antigo';\n");
    makeAppSt(stage + "/A.new", "var v = 'novo';\n");
    Recovery r = recover(apps.c_str());
    CHECK(r.restored == 1 && r.dropped == 1);
    CHECK(existsPathSt((apps + "/A/main.js").c_str()));
    CHECK(slurpZip((apps + "/A/main.js").c_str()) == "var v = 'antigo';\n");
    CHECK(!existsPathSt((stage + "/A.old").c_str()) && !existsPathSt((stage + "/A.new").c_str()));

    // 2. troca concluida, so o .old sobrou: limpa sem tocar no destino
    mkdir(stage.c_str(), 0755);
    makeAppSt(apps + "/B", "var v = 'b';\n");
    makeAppSt(stage + "/B.old", "var v = 'velho';\n");
    r = recover(apps.c_str());
    CHECK(r.completed == 1);
    CHECK(slurpZip((apps + "/B/main.js").c_str()) == "var v = 'b';\n");
    CHECK(!existsPathSt((stage + "/B.old").c_str()));

    // 3. extracao incompleta (.new sozinho, sem destino): descarta
    mkdir(stage.c_str(), 0755);
    makeAppSt(stage + "/C.new", "var v = 'c';\n");
    r = recover(apps.c_str());
    CHECK(r.dropped == 1);
    CHECK(!existsPathSt((apps + "/C").c_str()) && !existsPathSt((stage + "/C.new").c_str()));

    // 4. .new de tentativa antiga com destino ja no lugar: descarta o .new
    mkdir(stage.c_str(), 0755);
    makeAppSt(apps + "/D", "var v = 'd';\n");
    makeAppSt(stage + "/D.new", "var v = 'd2';\n");
    r = recover(apps.c_str());
    CHECK(r.dropped == 1);
    CHECK(slurpZip((apps + "/D/main.js").c_str()) == "var v = 'd';\n");

    // 5. journal e idempotencia: o segundo boot nao acha mais nada
    mkdir(stage.c_str(), 0755);
    writeTextSt(stage + "/journal.txt", "base=E\nphase=swap\n");
    r = recover(apps.c_str());
    CHECK(r.restored == 0 && r.completed == 0 && r.dropped == 0);
    CHECK(!existsPathSt((stage + "/journal.txt").c_str()));

    // 6. installZip resolve o staging pendente ANTES de apagar o .old: o app
    //    antigo nao pode sumir por causa da instalacao nova
    mkdir(stage.c_str(), 0755);
    makeAppSt(stage + "/F.old", "var v = 'antigo';\n");
    const char* meta = "{\"name\":\"F\",\"packageName\":\"f\",\"version\":\"2.0.0\"}";
    ZipTEntry z1[] = {
        {"app.json", (const uint8_t*)meta, (uint32_t)strlen(meta), false, false},
        {"main.js", (const uint8_t*)"var v = 'novo';\n", 16, false, false},
    };
    const std::string zpath = (root / "f.zip").string();
    CHECK(buildZip(zpath.c_str(), z1, 2));
    Result res;
    CHECK(installZip(zpath.c_str(), (apps + "/F").c_str(), &res));
    CHECK(res.ok);
    CHECK(slurpZip((apps + "/F/main.js").c_str()) == "var v = 'novo';\n");
    CHECK(!existsPathSt((stage + "/F.old").c_str()));
}

// ------------------------------------------- AppPackage: update em trial
// App de sistema atualizado guarda a versao anterior ate a nova abrir limpa;
// boot instavel (ou erro no primeiro lancamento) devolve a que rodava.
static void testAppPackageTrial() {
    using namespace celer::apppkg;
    namespace fs = std::filesystem;
    const fs::path root = "/tmp/celeros_trial";
    fs::remove_all(root);
    const std::string apps = (root / "apps").string();
    mkdir(root.string().c_str(), 0755);
    mkdir(apps.c_str(), 0755);
    const std::string dest = apps + "/Sys";
    const std::string zpath = (root / "sys.zip").string();
    const std::string zplain = (root / "plain.zip").string();

    auto buildSys = [&](const char* ver, const char* js) {
        const std::string meta =
            std::string("{\"name\":\"Settings\",\"packageName\":\"celeros.settings\","
                        "\"version\":\"") + ver + "\",\"system\":true}";
        ZipTEntry es[] = {
            {"app.json", (const uint8_t*)meta.c_str(), (uint32_t)meta.size(), false, false},
            {"main.js", (const uint8_t*)js, (uint32_t)strlen(js), false, false},
        };
        return buildZip(zpath.c_str(), es, 2);
    };
    Result res;

    // v1: primeira instalacao de app de sistema nao tem o que reverter
    CHECK(buildSys("1.0.0", "var v = 1;\n"));
    CHECK(installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(!trialPending(dest.c_str()));

    // v2: guarda .old + marcador de trial
    CHECK(buildSys("2.0.0", "var v = 2;\n"));
    CHECK(installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(trialPending(dest.c_str()));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");

    // boot anterior instavel: volta a v1
    Recovery r = recover(apps.c_str(), true);
    CHECK(r.reverted == 1 && r.revertedName[0] != '\0');
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 1;\n");
    CHECK(!trialPending(dest.c_str()));

    // v2 de novo; boot estavel mantem o trial aguardando o primeiro lançamento
    CHECK(buildSys("2.0.0", "var v = 2;\n"));
    CHECK(installZip(zpath.c_str(), dest.c_str(), &res));
    r = recover(apps.c_str(), false);
    CHECK(r.pending == 1 && r.reverted == 0);
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");
    CHECK(trialPending(dest.c_str()));

    // primeiro lancamento limpo confirma e libera o .old
    CHECK(commitTrial(dest.c_str()));
    CHECK(!trialPending(dest.c_str()));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");

    // v3 instalada, ainda sem primeiro lancamento.
    CHECK(buildSys("3.0.0", "var v = 3;\n"));
    CHECK(installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(trialPending(dest.c_str()));

    // Outra tentativa, recusada: nem confirma a v3 nem perde a v2.
    const std::string stage = apps + "/.install";
    const std::string old = stage + "/Sys.old";
    const std::string marker = stage + "/Sys.trial";
    writeTextSt(zpath, "zip incompleto");
    CHECK(!installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(trialPending(dest.c_str()));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 3;\n");
    CHECK(slurpZip((old + "/main.js").c_str()) == "var v = 2;\n");

    // Atualizacoes seguidas sem abrir: a v4 ainda deve voltar a v2.
    CHECK(buildSys("4.0.0", "var v = 4;\n"));
    CHECK(installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 4;\n");
    CHECK(recover(apps.c_str()).pending == 1);
    CHECK(!fs::exists(stage + "/Sys.bad"));
    CHECK(revertTrial(dest.c_str()));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");
    CHECK(!trialPending(dest.c_str()));

    // Falha ao criar o marcador: nao publica sem protecao.
    fs::create_directories(marker);
    CHECK(!installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");
    CHECK(!fs::exists(old) && !fs::exists(stage + "/Sys.new"));

    // Se a confirmacao nao remove o marcador, preserva o backup inteiro.
    makeAppSt(old, "var v = 2;\n");
    CHECK(!commitTrial(dest.c_str()));
    CHECK(slurpZip((old + "/main.js").c_str()) == "var v = 2;\n");
    fs::remove_all(marker);

    // Queda no meio de outra troca em trial: so a v2 foi confirmada.
    writeTextSt(dest + "/main.js", "var v = 4;\n");
    writeTextSt(marker, "base=Sys\n");
    fs::rename(dest, stage + "/Sys.bad");
    makeAppSt(stage + "/Sys.new", "var v = 5;\n");
    r = recover(apps.c_str());
    CHECK(r.restored == 1 && r.dropped == 1);
    CHECK(slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");
    CHECK(!fs::exists(stage));

    // Queda apos preparar o marcador e antes de mover o app atual.
    fs::create_directories(stage);
    writeTextSt(marker, "base=Sys\n");
    makeAppSt(stage + "/Sys.new", "var v = 6;\n");
    r = recover(apps.c_str(), true);
    CHECK(r.reverted == 0 && r.pending == 0 && r.dropped == 1);
    CHECK(!fs::exists(stage) && slurpZip((dest + "/main.js").c_str()) == "var v = 2;\n");

    // Uma pasta com o nome do entry nao e um programa executavel.
    ZipTEntry dirMain[] = {
        {"app.json", (const uint8_t*)"{}", 2, false, false},
        {"main.js/", (const uint8_t*)"", 0, false, true},
    };
    CHECK(buildZip(zpath.c_str(), dirMain, 2));
    CHECK(!installZip(zpath.c_str(), dest.c_str(), &res));
    CHECK(fs::is_regular_file(dest + "/main.js"));

    // app comum: update NAO guarda .old (LittleFS da CYD e apertado)
    const std::string dest2 = apps + "/Plain";
    auto buildPlain = [&](const char* ver, const char* js) {
        const std::string meta =
            std::string("{\"name\":\"Plain\",\"packageName\":\"p.plain\",\"version\":\"") + ver +
            "\"}";
        ZipTEntry es[] = {
            {"app.json", (const uint8_t*)meta.c_str(), (uint32_t)meta.size(), false, false},
            {"main.js", (const uint8_t*)js, (uint32_t)strlen(js), false, false},
        };
        return buildZip(zplain.c_str(), es, 2);
    };
    CHECK(buildPlain("1.0.0", "var v = 'p1';\n"));
    CHECK(installZip(zplain.c_str(), dest2.c_str(), &res));
    CHECK(buildPlain("2.0.0", "var v = 'p2';\n"));
    CHECK(installZip(zplain.c_str(), dest2.c_str(), &res));
    CHECK(!trialPending(dest2.c_str()));
    CHECK(!existsPathSt((apps + "/.install/Plain.old").c_str()));
    CHECK(slurpZip((dest2 + "/main.js").c_str()) == "var v = 'p2';\n");

    // system: true FORA do caminho de reparo tambem nao guarda .old
    const std::string dest3 = apps + "/Other";
    auto buildOther = [&](const char* ver, const char* js) {
        const std::string meta =
            std::string("{\"name\":\"Other\",\"packageName\":\"x.other\",\"version\":\"") + ver +
            "\",\"system\":true}";
        ZipTEntry es[] = {
            {"app.json", (const uint8_t*)meta.c_str(), (uint32_t)meta.size(), false, false},
            {"main.js", (const uint8_t*)js, (uint32_t)strlen(js), false, false},
        };
        return buildZip(zplain.c_str(), es, 2);
    };
    CHECK(buildOther("1.0.0", "var v = 'o1';\n"));
    CHECK(installZip(zplain.c_str(), dest3.c_str(), &res));
    CHECK(buildOther("2.0.0", "var v = 'o2';\n"));
    CHECK(installZip(zplain.c_str(), dest3.c_str(), &res));
    CHECK(!trialPending(dest3.c_str()));
    CHECK(!existsPathSt((apps + "/.install/Other.old").c_str()));
}

// Politica de atualizacao (API 56): o "quando" saiu do Nucleo/policy.js para
// o UpdateService nativo. Mesmos gates e mesma semver tolerante do JS.
static void testUpdatePolicy() {
    using celer::UpdatePolicyState;
    UpdatePolicyState st;
    st.wifiConnected = true;
    st.graceOk = true;
    st.intervalOk = true;
    CHECK(celer::updateShouldCheck(st));
    st.appOpen = true; CHECK(!celer::updateShouldCheck(st)); st.appOpen = false;
    st.busy = true; CHECK(!celer::updateShouldCheck(st)); st.busy = false;
    st.shell = true; CHECK(!celer::updateShouldCheck(st)); st.shell = false;
    st.wifiConnected = false; CHECK(!celer::updateShouldCheck(st)); st.wifiConnected = true;
    st.graceOk = false; CHECK(!celer::updateShouldCheck(st)); st.graceOk = true;
    st.intervalOk = false; CHECK(!celer::updateShouldCheck(st)); st.intervalOk = true;
    CHECK(celer::updateShouldCheck(st));

    CHECK(celer::updateSemverGreater("1.2.3", "1.2.2"));
    CHECK(!celer::updateSemverGreater("1.2.3", "1.2.3"));
    CHECK(!celer::updateSemverGreater("1.2.3", "1.2.4"));
    CHECK(celer::updateSemverGreater("2.0.0", "1.9.9"));
    CHECK(!celer::updateSemverGreater("1.0.0", "1.0.10"));  // 10 > 9, nao string
    CHECK(celer::updateSemverGreater("1.0.10", "1.0.9"));
    CHECK(!celer::updateSemverGreater("v1.2.3", "1.2.3"));  // 'v' ignorado
    CHECK(!celer::updateSemverGreater("1.0.0-rc1", "1.0.0"));
    CHECK(!celer::updateSemverGreater("junk", "0.0.0"));

    CHECK(celer::updateShouldNotify("", "1.0.0"));
    CHECK(!celer::updateShouldNotify("1.0.0", "1.0.0"));
    CHECK(celer::updateShouldNotify("1.0.0", "1.0.1"));
    CHECK(!celer::updateShouldNotify("1.0.0", "0.9.9"));
    CHECK(!celer::updateShouldNotify("1.0.0", ""));
    CHECK(!celer::updateShouldNotify("1.0.0", nullptr));
    CHECK(celer::updateShouldNotify(nullptr, "1.0.0"));
}

static void testUsbDesc() {
    using namespace usbdesc;

    // Impressora ESC/POS: 1 interface (classe 7/1/2), bulk OUT 0x01 + bulk IN
    // 0x82, com um descritor de classe no meio (deve ser pulado).
    const uint8_t printer[] = {
        9,  0x02, 41, 0, 1, 1, 0, 0x80, 0x32,       // config (41 bytes, 1 iface)
        9,  0x04, 0,  0, 2, 7, 1, 2, 0,             // interface 0, 2 EPs, 7/1/2
        9,  0x24, 0,  1, 0, 0, 0, 0, 0,             // CS_INTERFACE (ignorar)
        7,  0x05, 0x01, 0x02, 64, 0, 0,             // EP 0x01 OUT bulk
        7,  0x05, 0x82, 0x02, 64, 0, 0,             // EP 0x82 IN bulk
    };
    DevDesc d;
    CHECK(parseConfig(printer, sizeof(printer), d));
    CHECK(d.nIfs == 1);
    CHECK(d.ifs[0].num == 0);
    CHECK(d.ifs[0].cls == 7);
    CHECK(d.ifs[0].subcls == 1);
    CHECK(d.ifs[0].proto == 2);
    CHECK(d.ifs[0].nEps == 2);
    CHECK(d.ifs[0].eps[0].addr == 0x01);
    CHECK(d.ifs[0].eps[0].type == kEpBulk);
    CHECK(d.ifs[0].eps[0].mps == 64);
    CHECK(d.ifs[0].eps[1].addr == 0x82);
    CHECK(d.ifs[0].eps[1].type == kEpBulk);
    CHECK(d.ifs[1].nEps == 0);  // fora do range: zerado

    // Teclado boot: interface 3/1/1, interrupt IN 0x81 mps 8, 2 alts.
    const uint8_t kbd[] = {
        9, 0x02, 43, 0, 2, 1, 0, 0x80, 0x32,
        9, 0x04, 0, 0, 0, 3, 1, 1, 0,               // alt 0, sem EP
        9, 0x04, 0, 1, 1, 3, 1, 1, 0,               // alt 1, 1 EP
        7, 0x05, 0x81, 0x03, 8, 0, 10,              // INT IN 0x81, mps 8, 10ms
    };
    DevDesc h;
    CHECK(parseConfig(kbd, sizeof(kbd), h));
    CHECK(h.nIfs == 2);
    CHECK(h.ifs[1].alt == 1);
    CHECK(h.ifs[1].nEps == 1);
    CHECK(h.ifs[1].eps[0].type == kEpInterrupt);
    CHECK(h.ifs[1].eps[0].addr == 0x81);
    CHECK(h.ifs[1].eps[0].interval == 10);

    // Teto de interfaces: 7 no blob -> 6 guardadas, sem estourar.
    uint8_t many[9 + 7 * 9] = {9, 0x02, (uint8_t)(sizeof(many) & 0xFF),
                               (uint8_t)(sizeof(many) >> 8), 7, 1, 0, 0x80, 0x32};
    for (int i = 0; i < 7; i++) {
        uint8_t* p = many + 9 + i * 9;
        p[0] = 9; p[1] = 0x04; p[2] = (uint8_t)i; p[3] = 0; p[4] = 0;
        p[5] = 0xFF; p[6] = 0; p[7] = 0; p[8] = 0;
    }
    DevDesc m;
    CHECK(parseConfig(many, sizeof(many), m));
    CHECK(m.nIfs == kMaxIfaces);

    // Blobs invalidos: null, curto, tipo errado, total quebrado.
    DevDesc bad;
    CHECK(!parseConfig(nullptr, 0, bad));
    CHECK(!parseConfig(printer, 4, bad));
    const uint8_t notCfg[] = {9, 0x01, 9, 0, 0, 0, 0, 0, 0};
    CHECK(!parseConfig(notCfg, sizeof(notCfg), bad));
    const uint8_t noIf[] = {9, 0x02, 9, 0, 0, 0, 0, 0, 0};
    CHECK(!parseConfig(noIf, sizeof(noIf), bad));

    // Endpoint de 9 bytes (audio) e bloco truncado: para sem ler alem do total.
    const uint8_t trunc[] = {9, 0x02, 40, 0, 1, 1, 0, 0x80, 0x32,
                             9, 0x04, 0, 0, 2, 7, 1, 2, 0,
                             7, 0x05, 0x01, 0x02, 64, 0, 0};  // diz 40, tem 26
    DevDesc t;
    CHECK(parseConfig(trunc, sizeof(trunc), t));
    CHECK(t.ifs[0].nEps == 1);
}

static void testInstallMarker() {
    using namespace celer::setup;
    CHECK(due("1.0.0", ""));        // nunca rodou
    CHECK(due("1.1.0", "1.0.0"));   // versao nova
    CHECK(!due("1.0.0", "1.0.0"));  // mesma versao
    CHECK(!due("1.0.0", "2.0.0"));  // downgrade nao re-roda
    CHECK(!due("", "1.0.0"));       // sem versao no app.json: nunca roda
    CHECK(!due("", ""));
}

// ==== ErrorCodes: id e contrato de campo (devices comparam NUMEROS) — a
// tabela abaixo trava cada constante na descricao certa; reordenar,
// renumerar ou trocar descricao quebra o par id<->linha em producao.
static void testErrorCode() {
    struct DescCase { ErrorCode code; const char* desc; };
    const DescCase kCases[] = {
        {CommonErrorCodes::Invalid, "Invalid error code"},
        {CommonErrorCodes::None, "No error occurred"},
        {CommonErrorCodes::UnknownError, "An unexpected error occurred"},
        {CommonErrorCodes::OperationFailed, "The requested operation failed"},
        {CommonErrorCodes::NotImplemented, "Functionality not implemented yet"},
        {CommonErrorCodes::NotInitialized, "Component not initialized"},
        {CommonErrorCodes::ArgumentError, "Invalid argument provided"},
        {CommonErrorCodes::Timeout, "Operation timed out"},
        {CommonErrorCodes::CommandAlreadyRegistered, "Command already registered"},
        {CommonErrorCodes::InvalidCommand, "Invalid command received"},
        {CommonErrorCodes::ConnectionClosed, "Connection is closed"},
        {CommonErrorCodes::ListIsEmpty, "The list is empty"},
        {CommonErrorCodes::NetworkDown, "Network connection is down"},
        {CommonErrorCodes::HostUnreachable, "Host is unreachable"},
        {CommonErrorCodes::ConnectionRefused, "Connection refused"},
        {CommonErrorCodes::AddressInUse, "Network address is in use"},
        {CommonErrorCodes::SocketClosed, "Socket is closed"},
        {CommonErrorCodes::SocketSendFailed, "Failed to send data through socket"},
        {CommonErrorCodes::SocketReceiveFailed, "Failed to receive data from socket"},
        {CommonErrorCodes::SocketCreationFailed, "Failed to create socket"},
        {CommonErrorCodes::SocketConnectFailed, "Failed to connect socket"},
        {CommonErrorCodes::SocketBindFailed, "Failed to bind socket"},
        {CommonErrorCodes::SocketListenFailed, "Failed to listen on socket"},
        {CommonErrorCodes::SocketAcceptFailed, "Failed to accept connection on socket"},
        {CommonErrorCodes::WifiInitFailed, "WiFi initialization failed"},
        {CommonErrorCodes::WifiConnectionFailed, "Failed to connect to WiFi network"},
        {CommonErrorCodes::WifiAPStartFailed, "Failed to start WiFi Access Point"},
        {CommonErrorCodes::WifiScanFailed, "WiFi scan for networks failed"},
        {CommonErrorCodes::WifiNetworkNotFound, "The specified WiFi network was not found"},
        {CommonErrorCodes::WifiAuthFailed, "WiFi authentication failed"},
        {CommonErrorCodes::WifiStopFailed, "Failed to stop WiFi"},
        {CommonErrorCodes::BluetoothInitFailed, "Bluetooth initialization failed"},
        {CommonErrorCodes::BluetoothConnectionFailed, "Failed to establish Bluetooth connection"},
        {CommonErrorCodes::BluetoothServiceCreationFailed, "Failed to create Bluetooth service"},
        {CommonErrorCodes::BluetoothCharacteristicCreationFailed, "Failed to create Bluetooth characteristic"},
        {CommonErrorCodes::FileNotFound, "File not found"},
        {CommonErrorCodes::FileOpenError, "Error opening file"},
        {CommonErrorCodes::FileReadError, "Error reading from file"},
        {CommonErrorCodes::FileWriteError, "Error writing to file"},
        {CommonErrorCodes::FileExists, "File already exists"},
        {CommonErrorCodes::FileIsEmpty, "File is empty"},
        {CommonErrorCodes::StorageInitFailed, "Storage device initialization failed"},
        {CommonErrorCodes::StorageReadError, "Error reading from storage device"},
        {CommonErrorCodes::StorageWriteError, "Error writing to storage device"},
        {CommonErrorCodes::StorageNotMounted, "Storage device not mounted"},
        {CommonErrorCodes::StorageFull, "Storage device is full"},
        {CommonErrorCodes::AuthenticationFailed, "User authentication failed"},
        {CommonErrorCodes::UserNotFound, "User not found"},
        {CommonErrorCodes::UserAlreadyExists, "User already exists"},
        {CommonErrorCodes::SensorError, "Sensor reading failed or is invalid"},
        {CommonErrorCodes::DeviceNotResponding, "Hardware device not responding"},
        {CommonErrorCodes::CommunicationError, "A communication error occurred"},
        {CommonErrorCodes::CommunicationTimeout, "Communication timeout"},
        {CommonErrorCodes::ChecksumError, "Checksum or CRC verification failed"},
    };
    CHECK(sizeof(kCases) / sizeof(kCases[0]) == 54);  // teto documentado

    for (const DescCase& c : kCases) {
        CHECK(c.code.isValid());
        CHECK(strcmp(c.code.description(), c.desc) == 0);
    }

    // Id 0 (default) e ids fora da tabela: invalidos, descricao nunca nula.
    ErrorCode invalid;
    CHECK(!invalid.isValid());
    CHECK(strcmp(invalid.description(), "Invalid Error Code") == 0);
    const uint16_t kBadIds[] = {0, 55, 200, 65535};
    for (uint16_t bad : kBadIds) {
        ErrorCode e(bad);
        CHECK(!e.isValid());
        CHECK(strcmp(e.description(), "Invalid Error Code") == 0);
    }

    // Construtor explicito e comparacao por id.
    CHECK(ErrorCode(2) == CommonErrorCodes::None);
    CHECK(CommonErrorCodes::None != CommonErrorCodes::UnknownError);
    CHECK(ErrorCode(54) == CommonErrorCodes::ChecksumError);
}

// ==== Event: snapshot em disparo, remocao idempotente, teto, reentrancia
// e a fila de pendentes cheia (slot aposentado; antes era destroy imediato
// sobre um box que o snapshot em voo ainda referenciava).
static void testEvent() {
    using HandlerId = EventBase::HandlerId;

    // Sem handler: trigger vazio nao explode.
    { Event<> ev; ev.trigger(); }

    // Dois handlers: ambos rodam, na ordem de registro; remove por id.
    {
        Event<int> ev;
        std::vector<int> seen;
        HandlerId h1 = ev.addHandler([&](int v) { seen.push_back(v * 2); });
        HandlerId h2 = ev.addHandler([&](int v) { seen.push_back(v * 10); });
        CHECK(h1 != 0 && h2 != 0 && h1 != h2);
        ev.trigger(3);
        CHECK(seen.size() == 2 && seen[0] == 6 && seen[1] == 30);
        ev.removeHandler(h1);
        ev.trigger(5);
        CHECK(seen.size() == 3 && seen[2] == 50);
        ev.removeHandler(h2);
        ev.trigger(7);
        CHECK(seen.size() == 3);
    }

    // removeHandler com id invalido/zero/desconhecido: no-op.
    {
        Event<> ev;
        int calls = 0;
        HandlerId id = ev.addHandler([&] { ++calls; });
        ev.removeHandler(0);
        ev.removeHandler(id + 999);
        ev.trigger();
        CHECK(calls == 1);
    }

    // Handler vazio = id 0.
    { Event<> ev; CHECK(ev.addHandler(nullptr) == 0); }

    // Referencia: handler enxerga o MESMO objeto do chamador.
    {
        Event<std::string&> ev;
        ev.addHandler([](std::string& s) { s += "!"; });
        std::string s = "oi";
        ev.trigger(s);
        CHECK(s == "oi!");
    }

    // Teto de 16: o 17o devolve 0; slot liberado volta a aceitar.
    {
        Event<> ev;
        HandlerId ids[16];
        int calls = 0;
        bool allOk = true;
        for (int i = 0; i < 16; ++i) {
            ids[i] = ev.addHandler([&] { ++calls; });
            allOk = allOk && ids[i] != 0;
        }
        CHECK(allOk);
        CHECK(ev.addHandler([&] { ++calls; }) == 0);  // teto cheio
        ev.removeHandler(ids[5]);
        HandlerId re = ev.addHandler([&] { ++calls; });
        CHECK(re != 0);
        ev.trigger();
        CHECK(calls == 16);  // 15 vivos + o re-atribuido
    }

    // Removido DURANTE o disparo: roda naquele disparo, nao no seguinte.
    {
        Event<> ev;
        int a = 0, b = 0;
        ev.addHandler([&] { ++a; });
        HandlerId idB = ev.addHandler([&] { ++b; ev.removeHandler(idB); });
        (void)idB;
        ev.trigger();
        CHECK(a == 1 && b == 1);
        ev.trigger();
        CHECK(a == 2 && b == 1);
    }

    // Re-entrancia: handler dispara o MESMO evento de volta (sem deadlock;
    // no host o lock e no-op, o que se prova e o aninhamento de snapshots).
    {
        Event<int> ev;
        std::vector<int> order;
        bool reentered = false;
        ev.addHandler([&](int depth) {
            order.push_back(depth);
            if (depth == 1 && !reentered) {
                reentered = true;
                ev.trigger(2);
            }
        });
        ev.trigger(1);
        CHECK(order.size() == 2 && order[0] == 1 && order[1] == 2);
    }

    // addHandler durante o disparo: o novo NAO roda naquele disparo.
    {
        Event<> ev;
        int first = 0, late = 0;
        ev.addHandler([&] {
            ++first;
            ev.addHandler([&] { ++late; });
        });
        ev.trigger();
        CHECK(first == 1 && late == 0);
        ev.trigger();
        CHECK(first == 2 && late == 1);
    }

    // Fila de pendentes cheia (16 pares add+remove dentro do handler e a
    // remocao de um handler vivo do snapshot): slot aposentado em vez de
    // destroy imediato. E2 roda NAQUELE disparo e nunca mais; o evento
    // morre no fim do escopo com o box aposentado pendurado.
    {
        Event<> ev;
        int fired = 0, e2 = 0;
        HandlerId idE2 = ev.addHandler([&] { ++e2; });
        HandlerId idE1 = ev.addHandler([&] {
            for (int k = 0; k < 16; ++k) {
                HandlerId t = ev.addHandler([&fired] { ++fired; });
                ev.removeHandler(t);
            }
            ev.removeHandler(idE2);  // fila cheia: aposenta o slot
        });
        (void)idE1;
        for (int i = 0; i < 14; ++i) ev.addHandler([&fired] { ++fired; });

        ev.trigger();
        CHECK(fired == 14 && e2 == 1);   // E2 ainda roda no disparo da remocao
        ev.trigger();
        CHECK(fired == 28 && e2 == 1);   // aposentado nao roda mais
    }

    // Dois argumentos (valor + const ref).
    {
        Event<int, const std::string&> ev;
        int sum = 0;
        std::string msg;
        ev.addHandler([&](int v, const std::string& s) { sum += v; msg = s; });
        ev.trigger(5, "ok");
        CHECK(sum == 5 && msg == "ok");
    }
}

// ==== Timeout: default parado, borda >= (mesmo instante = expirado nos
// dois metodos), wrap de uint32 e ciclo Stop/Start/SetTimeout. O relogio
// e congelado via timeoutHostClock() (shim host do Timeout.h).
static void testTimeout() {
    // Nao iniciado: TrueUntil=true, Occurred=false.
    {
        Timeout t;
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
    }

    TimeoutHostClock& clk = timeoutHostClock();
    clk.fixed = true;
    clk.value = 1000;

    // Borda exata: em now-start == timeout TrueUntil ja e false e
    // TimeoutOccurred ja e true (o >= dos dois lados).
    {
        Timeout t(100, true);            // ancora em 1000
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 1099;
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 1100;
        CHECK(!t.TrueUntilTimeout());
        CHECK(t.TimeoutOccurred());
        clk.value = 1050;
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());     // 50 < 100: ainda dentro
    }

    // Wrap de uint32: diff sem sinal atravessa o rollover do tick.
    {
        clk.value = 0xFFFFFFF0u;
        Timeout t(0x20u, true);          // expira em (start+0x20) mod 2^32
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 0x00000008u;         // rolou: diff = 0x18 < 0x20
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 0x00000010u;         // diff = 0x20: limite exato
        CHECK(!t.TrueUntilTimeout());
        CHECK(t.TimeoutOccurred());
    }

    // Stop congela; Start re-ancora; SetTimeout muda a duracao da ancora.
    {
        clk.value = 500;
        Timeout t(100, true);
        t.Stop();
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 5000;
        CHECK(t.TrueUntilTimeout());     // parado ignora o relogio
        t.Start();                       // re-ancora em 5000
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
        clk.value = 5099;
        CHECK(t.TrueUntilTimeout());
        clk.value = 5100;
        CHECK(t.TimeoutOccurred());
        t.SetTimeout(200);               // ancora continua em 5000
        CHECK(!t.TimeoutOccurred());     // 100 < 200
        clk.value = 5200;
        CHECK(t.TimeoutOccurred());      // 200 >= 200
    }

    // Ctor com start=false: mesmo contrato do default.
    {
        clk.value = 42;
        Timeout t(100, false);
        CHECK(t.TrueUntilTimeout());
        CHECK(!t.TimeoutOccurred());
    }

    clk.fixed = false;  // devolve o relogio real (higiene para os outros testes)
}

// ---------------------------------------------------------------------------
// HidDesc (API 62): classificacao do Report Map do BT HID. Os descriptors
// abaixo sao os reais (teclado boot HOGP, mouse 3 botoes + roda, o Xbox BLE
// do teste da dep celeros.gamepad e um combo teclado+mouse).
// ---------------------------------------------------------------------------
static void testHidDesc() {
    using namespace HidDesc;

    // Teclado HOGP: report id 1, 8 mods (0xE0..0xE7) + 6 slots de 8 bits
    const uint8_t kbd[] = {
        0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,
        0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
        0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
        0x95, 0x01, 0x75, 0x08, 0x81, 0x03,
        0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
        0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
        0xC0,
    };
    CHECK(classify(kbd, sizeof(kbd)) == kKeyboard);
    CHECK(std::strcmp(kindName(kKeyboard), "kbd") == 0);

    // Mouse: 3 botoes + padding + X/Y/roda assinados (-127..127)
    const uint8_t mouse[] = {
        0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x01, 0xA1, 0x00,
        0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01,
        0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
        0x95, 0x01, 0x75, 0x05, 0x81, 0x03,
        0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
        0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
        0xC0, 0xC0,
    };
    CHECK(classify(mouse, sizeof(mouse)) == kMouse);
    CHECK(std::strcmp(kindName(kMouse), "mouse") == 0);

    // Gamepad Xbox BLE: sticks 0..255, hat 4 bits, 15 botoes, gatilhos 10 bits.
    // X/Y sozinhos ate pareceriam mouse; o hat + os botoes decidem pad.
    const uint8_t pad[] = {
        0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0xA1, 0x00,
        0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,
        0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02,
        0xC0,
        0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42,
        0x05, 0x09, 0x19, 0x01, 0x29, 0x0F, 0x15, 0x00, 0x25, 0x01,
        0x75, 0x01, 0x95, 0x0F, 0x81, 0x02,
        0x05, 0x01, 0x09, 0x33, 0x09, 0x34,
        0x15, 0x00, 0x27, 0xFF, 0x03, 0x00, 0x00, 0x75, 0x0A, 0x95, 0x02, 0x81, 0x02,
        0xC0,
    };
    CHECK(classify(pad, sizeof(pad)) == kPad);
    CHECK(std::strcmp(kindName(kPad), "pad") == 0);

    // Combo (K400 e afins): as duas colecoes no MESMO mapa
    uint8_t combo[sizeof(kbd) + sizeof(mouse)];
    std::memcpy(combo, kbd, sizeof(kbd));
    std::memcpy(combo + sizeof(kbd), mouse, sizeof(mouse));
    CHECK(classify(combo, sizeof(combo)) == kCombo);
    CHECK(std::strcmp(kindName(kCombo), "combo") == 0);

    // Consumer control (page 0x0C) sem teclado/mouse: nao e nada nosso
    const uint8_t media[] = {
        0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01,
        0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03,
        0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xC0,
    };
    CHECK(classify(media, sizeof(media)) == kOther);
    CHECK(kindName(kOther)[0] == '\0');
    CHECK(classify(nullptr, 0) == kOther);
    CHECK(classify(kbd, 0) == kOther);

    // appearance do ADV: so uma dica antes de conectar
    CHECK(fromAppearance(0x03C1) == kKeyboard);
    CHECK(fromAppearance(0x03C2) == kMouse);
    CHECK(fromAppearance(0x03C3) == kPad);
    CHECK(fromAppearance(0x03C4) == kPad);
    CHECK(fromAppearance(0x0000) == kOther);
}

static void testSplitKeyboard() {
    using kui::SplitKeyboard;
    const SplitKeyboard layout{1024, 17, 8};
    CHECK(layout.keyWidth() == 67);
    CHECK(!layout.inGap(383) && layout.inGap(384));
    CHECK(layout.inGap(639) && !layout.inGap(640));

    auto checkRow = [&](const std::string& keys, SplitKeyboard::Row type, const char* expected) {
        std::string actual;
        int edge = 0;
        layout.row((int)keys.size(), type, [&](int i, int x, int w) {
            CHECK(i >= 0 && i < (int)keys.size());
            CHECK(w >= layout.keyWidth() && x >= edge + layout.gap);
            CHECK(x + w <= 384 || x >= 640);
            if (x == 640) {
                CHECK(edge == 384);
                actual += '|';
            }
            actual += keys.at(i);
            edge = x + w;
        });
        CHECK(edge == 1024 - layout.margin);
        CHECK(actual == expected);
    };
    checkRow("qwertyuiop", SplitKeyboard::Normal, "qwert|yuiop");
    checkRow("asdfghjkl", SplitKeyboard::Normal, "asdfg|ghjkl");
    checkRow("^zxcvbnm<", SplitKeyboard::Normal, "^zxcv|vbnm<");
    checkRow("?, .!", SplitKeyboard::Space, "?, | .!");
    checkRow("1234", SplitKeyboard::Normal, "12|34");
    checkRow("12345", SplitKeyboard::Normal, "123|345");
    checkRow("123", SplitKeyboard::Dial, "123|123");
    checkRow("A0<!", SplitKeyboard::Dial, "A0<!|A0<!");
}

// ---------------------------------------------------------------------------
// KeyboardMap (API 62): usage HID -> caractere no teclado fisico. Layout US.
// ---------------------------------------------------------------------------
static void testKeyboardMap() {
    using namespace KeyboardMap;
    const uint8_t kShiftL = 0x02, kShiftR = 0x20;

    Key k = map(0x04, 0, false);          // A
    CHECK(k.action == kChar && k.ch == 'a');
    k = map(0x04, kShiftL, false);
    CHECK(k.action == kChar && k.ch == 'A');
    k = map(0x04, 0, true);               // caps
    CHECK(k.action == kChar && k.ch == 'A');
    k = map(0x04, kShiftR, true);         // shift XOR caps
    CHECK(k.action == kChar && k.ch == 'a');
    k = map(0x1D, 0, false);              // Z
    CHECK(k.ch == 'z');

    k = map(0x1E, 0, false);              // 1
    CHECK(k.ch == '1');
    k = map(0x1E, kShiftL, false);        // !
    CHECK(k.ch == '!');
    k = map(0x27, kShiftL, false);        // 0 shiftado = )
    CHECK(k.ch == ')');
    k = map(0x2D, kShiftL, false);        // _ (hifen shiftado)
    CHECK(k.ch == '_');
    k = map(0x38, 0, false);              // /
    CHECK(k.ch == '/');

    k = map(0x2C, 0, false);              // espaco
    CHECK(k.action == kChar && k.ch == ' ');
    k = map(0x28, 0, false);              // Enter
    CHECK(k.action == kEnter);
    k = map(0x58, 0, false);              // Enter do keypad
    CHECK(k.action == kEnter);
    k = map(0x2A, 0, false);              // Backspace
    CHECK(k.action == kBackspace);
    k = map(0x29, 0, false);              // Esc
    CHECK(k.action == kEscape);
    k = map(0x39, 0, false);              // Caps Lock
    CHECK(k.action == kCapsLock);
    k = map(0xE1, 0, false);              // Shift esquerdo: so estado
    CHECK(k.action == kNone);
    k = map(0x35, 0, false);              // `
    CHECK(k.ch == '`');
    k = map(0x5A, 0, false);              // keypad 2
    CHECK(k.ch == '2');
    k = map(0x62, 0, false);              // keypad 0
    CHECK(k.ch == '0');
    k = map(0x2B, 0, false);              // Tab: sem foco, sem efeito
    CHECK(k.action == kNone);
    k = map(0x4F, 0, false);              // seta direita: sem foco, sem efeito
    CHECK(k.action == kNone);

    CHECK(shiftDown(kShiftL) && shiftDown(kShiftR));
    CHECK(!shiftDown(0x00));
    CHECK(ctrlDown(0x01) && ctrlDown(0x10));
}



// ============================================================
static void testBtPcm() {
    CHECK(BtAudio::staleSamples(0, 44100) == 0);
    CHECK(BtAudio::staleSamples(2822, 44100) == 0);
    CHECK(BtAudio::staleSamples(2823, 44100) == 2823 - 1411);
    CHECK(BtAudio::staleSamples(22050, 44100) == 22050 - 1411);
    CHECK(BtAudio::staleSamples(48000, 48000) == 48000 - 1536);
    BtAudio::Reconnect boot;
    CHECK(!boot.due(4999999) && boot.due(5000000));
    boot.attempted(5000000);
    CHECK(!boot.due(29999999) && boot.due(30000000));
    boot.attempted(30000000);
    CHECK(!boot.due(89999999) && boot.due(90000000));
    boot.attempted(90000000);
    CHECK(!boot.due(180000000));
    boot = {};
    boot.cancel();
    CHECK(!boot.due(6000000));
    BtAudio::Media wake;
    CHECK(wake.writeTimeout() > 1333000 && wake.requestStart(0));
    CHECK(!wake.requestStart(1333000) && !wake.requestPause(2500000, 0));
    CHECK(wake.requestStart(2500000));
    wake.started(2600000);
    CHECK(wake.writeTimeout() == 900000);
    BtAudio::Media media;
    CHECK(!media.requestPause(3000000, 0)); // conectou sem tocar
    CHECK(media.requestStart(3100000));
    CHECK(!media.requestStart(3110000));
    media.started(3200000);
    CHECK(!media.requestStart(4400000));
    CHECK(!media.requestPause(4400000, 16)); // ainda ha PCM na fila
    media.started(4400000); // ultimo bloco entregue ao codec
    CHECK(!media.requestPause(5599999, 0));
    CHECK(media.requestPause(5600000, 0));
    CHECK(!media.requestStart(5600010)); // espera a confirmacao
    media.paused();
    CHECK(!media.requestPause(8000000, 0));
    CHECK(media.requestStart(8000001));
    int16_t stereo[480][2];
    for (int i = 0; i < 480; i++) { stereo[i][0] = i; stereo[i][1] = -i; }
    for (uint32_t rate : {8000u, 16000u, 22050u, 44100u, 48000u}) {
        BtAudio::Converter c{rate, 44100};
        int n = 0;
        bool valid = true;
        auto emit = [&](int16_t l, int16_t r) {
            if (l != -r || (rate == 44100 && l != n)) valid = false;
            ++n;
            return true;
        };
        CHECK(c.convert(stereo, 13 * 4, emit));
        CHECK(c.convert(stereo+13, sizeof(stereo) - 13 * 4, emit));
        CHECK(valid && n == int((480 * 44100 + rate - 1) / rate));
        CHECK(!c.convert(stereo, 3, emit));
        CHECK(!c.convert(stereo, sizeof(stereo), [](int16_t, int16_t) { return false; }));
    }
}

static void testLcdStandby() {
    using namespace LcdStandby;
    CHECK(!dimDue(UINT32_MAX, 0));  // "Sempre"
    CHECK(!dimDue(14999, defaultTimeoutMs));
    CHECK(dimDue(15000, defaultTimeoutMs));
    CHECK(dimDue(15000, 600000));
    CHECK(!dimDue(4999, 10000));
    CHECK(dimDue(5000, 10000));
    CHECK(dimRaw(defaultBrightness) == 44);
    CHECK(dimRaw(100) == 63);
    for (int level = 5; level <= 100; ++level) {
        CHECK(dimRaw(level) >= 5 * 255 / 100);
        CHECK(dimRaw(level) <= level * 255 / 100);
    }
}

static void testS31Battery() {
    using Guition::batteryCellMv;
    Guition::UsbDetection usb;
    CHECK(usb.update(true, -1) == 2);  // host mesmo sem leitura do ADC
    CHECK(usb.update(true, 3300) == 2);
    CHECK(usb.update(false, 4200) == 0);
    CHECK(usb.update(false, 4331) == 0);
    CHECK(usb.update(false, 4274) == 0);  // interrompe a sequencia
    CHECK(usb.update(false, 4275) == 0);
    CHECK(usb.update(false, 4300) == 0);
    CHECK(usb.update(false, 4331) == 8);  // suspeita, sem marcar carga
    CHECK(usb.update(false, 4220) == 8);
    CHECK(usb.update(false, 4219) == 0);
    CHECK(usb.update(false, 4451) == 0);
    CHECK(usb.update(true, 4331) == 2);
    CHECK(usb.update(false, 4331) == 0);
    CHECK(usb.update(false, -1) == 0);
    CHECK(batteryCellMv(1600, 0, "") == 3747);
    CHECK(batteryCellMv(0, 0, "") == -1);
    CHECK(batteryCellMv(2177, 790, "") == -1);  // saturado, sem referencia
    CHECK(batteryCellMv(2177, 790, "0") == -1);
    CHECK(batteryCellMv(2177, 800, "3800,800") == 3800);
    CHECK(batteryCellMv(2177, 760, "3800,800") == 3610);
    CHECK(batteryCellMv(1600, 760, "3800,800") == 3610);
    CHECK(batteryCellMv(2177, 0, "3800,800") == -1);
    CHECK(batteryCellMv(2177, 990, "3800,800") == -1);
    for (auto bad : {"3800", "3800,0", "3800,800x", "5000,800", "3800,-1", "3800,99999999999999"})
        CHECK(batteryCellMv(2177, 800, bad) == -1);
}

static void testVolumeBar() {
    using Bar = AudioControls::VolumeBar;
    Bar b;
    CHECK(!b.begin(0, 0));
    CHECK(b.layout(204, 854, 33)); // S31, sem chips
    CHECK(!b.begin(854, 16) && !b.begin(960, 16)); // X
    CHECK(!b.begin(b.start(), 33)); // area do app
    CHECK(b.begin(b.left + 20, 16));
    CHECK(b.update(false, 0, 0) == Bar::Mute);
    CHECK(b.begin(b.start() + b.width()/2, 15));
    CHECK(b.update(false, 0, 0) == 50);
    CHECK(b.begin(b.start(), 15));
    CHECK(b.update(true, b.start(), 60) == Bar::Unchanged); // gesto de borda
    CHECK(b.update(false, 0, 0) == Bar::Unchanged);
    CHECK(b.begin(b.start(), 15));
    CHECK(b.update(true, b.right, 15) == 100);
    CHECK(b.update(true, 1023, 200) == 100);
    CHECK(b.update(true, 0, 200) == 0);
    CHECK(b.update(false, 0, 0) == Bar::Unchanged);
    CHECK(b.layout(204, 512, 33)); // chips a direita
    CHECK(!b.begin(512, 12));
    CHECK(!b.layout(204, 256, 33)); // tres chips longos
    CHECK(!b.begin(220, 16));
}

static void testServoAlloc() {
    uint8_t ch[kServoMax] = {};

    // Placa de robo / headless sem backlight PWM, sem buzzer LEDC e sem LED RGB
    // (devkit-s3, esp32-cam, spotpear-dog): todos os 8 canais LEDC disponiveis.
    int n = buildServoChannels(false, false, false, ch);
    CHECK(n == 8);
    const uint8_t full[8] = {7, 6, 5, 4, 3, 0, 1, 2};
    for (int i = 0; i < 8; i++) CHECK(ch[i] == full[i]);

    // Placa com backlight PWM apenas (guition-s31, smartdisplay, waveshare-watch):
    // 7 canais; canal 7 do backlight preservado.
    n = buildServoChannels(true, false, false, ch);
    CHECK(n == 7);
    const uint8_t blOnly[7] = {6, 5, 4, 3, 0, 1, 2};
    for (int i = 0; i < 7; i++) CHECK(ch[i] == blOnly[i]);

    // CYD (backlight PWM + buzzer LEDC + LED RGB): somente 0..2; 3..7 protegidos.
    n = buildServoChannels(true, true, true, ch);
    CHECK(n == 3);
    CHECK(ch[0] == 0 && ch[1] == 1 && ch[2] == 2);

    // Duty de 14 bits arredondado ao inteiro mais proximo + clamp 400..2600 us.
    CHECK(servoDuty(0) == servoDuty(400));
    CHECK(servoDuty(400) == 328u);
    CHECK(servoDuty(500) == 410u);
    CHECK(servoDuty(1500) == 1229u);
    CHECK(servoDuty(2500) == 2048u);
    CHECK(servoDuty(2600) == 2130u);
    CHECK(servoDuty(5000) == servoDuty(2600));

    // Fase escalonada (hpoint): 8 slots distintos, espacados de 2048 (2,5 ms em 20 ms).
    for (int s = 0; s < kServoMax; s++) {
        CHECK(servoHpoint(s) == (uint32_t)s * 2048u);
        CHECK(servoHpoint(s) < kServoDutyRes);
    }

    // analogWrite: 3 canais com LED RGB, 6 sem LED RGB; timers 0/1 sem tocar em 2/3.
    CHECK(analogWriteChannelLimit(true) == 3);
    CHECK(analogWriteChannelLimit(false) == 6);
    CHECK(analogWriteTimer(0) == 0 && analogWriteTimer(1) == 0);
    for (int c = 2; c < 6; c++) CHECK(analogWriteTimer(c) == 1);
}

static void testI2cRecover() {
    using namespace celer;
    I2cHealth h;
    CHECK(h.resets == 0 && h.consecBusErrors == 0);

    // NACK normal (endereco ausente) nunca dispara reset de barramento.
    for (int i = 0; i < 5; i++) CHECK(!h.onError(false, i * 10000));
    CHECK(h.resets == 0 && h.consecBusErrors == 0);

    // Glitch isolado seguido de sucesso ou NACK zera o contador.
    CHECK(!h.onError(true, 10000));
    CHECK(h.consecBusErrors == 1);
    h.onSuccess();
    CHECK(h.consecBusErrors == 0);
    CHECK(!h.onError(true, 20000));
    CHECK(!h.onError(false, 30000));
    CHECK(h.consecBusErrors == 0 && h.resets == 0);

    // Duas falhas consecutivas de barramento disparam recuperacao (9 pulsos SCL).
    CHECK(!h.onError(true, 100000));
    CHECK(h.onError(true, 105000));
    CHECK(h.resets == 1 && h.consecBusErrors == 0);

    // Dentro do cooldown (500 ms): segura tempestade de resets.
    CHECK(!h.onError(true, 200000));
    CHECK(!h.onError(true, 300000));
    CHECK(!h.onError(true, 604999));
    CHECK(h.resets == 1);

    // Passado o cooldown (>= 500 ms desde 105000 = 605000): libera novo reset.
    CHECK(h.onError(true, 605000));
    CHECK(h.resets == 2 && h.consecBusErrors == 0);

    // reset() (ex.: begin/end) zera estado e permite recuperacao ja em t=0.
    h.reset();
    CHECK(h.resets == 0 && h.consecBusErrors == 0);
    CHECK(!h.onError(true, 0));
    CHECK(h.onError(true, 1000));
    CHECK(h.resets == 1);
}

static void testSealCache() {
    linkstate::SealCache sc;
    uint8_t out[16];
    memset(out, 0xAA, sizeof(out));
    CHECK(!sc.get(1, out));
    CHECK(!sc.get(0, out));  // invalido mesmo para sessao 0

    uint8_t keyA[16], keyB[16];
    for (int i = 0; i < 16; i++) {
        keyA[i] = (uint8_t)(0x10 + i);
        keyB[i] = (uint8_t)(0x80 + i);
    }
    sc.put(7, keyA);
    CHECK(sc.get(7, out) && memcmp(out, keyA, 16) == 0);
    CHECK(!sc.get(8, out));  // outra sessao nao reaproveita chave

    // Troca de sessao substitui o cache.
    sc.put(8, keyB);
    CHECK(!sc.get(7, out));
    CHECK(sc.get(8, out) && memcmp(out, keyB, 16) == 0);

    // invalidate() apaga os 16 bytes da chave e zera estado.
    sc.invalidate();
    CHECK(!sc.valid && sc.session == 0);
    CHECK(!sc.get(8, out));
    CHECK(!sc.get(0, out));
    for (int i = 0; i < 16; i++) CHECK(sc.key[i] == 0);
}

static std::string semChangelog(const std::string& in, size_t step) {
    celer::ManifestFilter f;
    std::string out;
    for (size_t i = 0; i < in.size(); i += step)
        f.feed(in.data() + i, std::min(step, in.size() - i), [&](char c) { out += c; });
    return out;
}

// Todas as fatias possiveis: a chave e o escape podem cair na emenda.
static void testManifestFilter() {
    const struct { const char *in, *out; } casos[] = {
        {R"({"a":"1","changelog":"x \"permissions\": [\"fs\"] \\","version":"2"})", R"({"a":"1","changelog":"","version":"2"})"},
        {"{\n  \"changelog\" : \"linha\\nduas\",\n  \"b\": 3\n}", "{\n  \"changelog\" : \"\",\n  \"b\": 3\n}"},
        {R"({"d":"changelog","x":{"changelog":"fica"},"changelogs":"fica"})", R"({"d":"changelog","x":{"changelog":"fica"},"changelogs":"fica"})"},
        {R"({"changelog":["a","b"],"n":"changelog: x"})", R"({"changelog":["a","b"],"n":"changelog: x"})"},
        {R"({"change\log":"fica","changelog":"","z":1})", R"({"change\log":"fica","changelog":"","z":1})"},
        {"", ""}, {"{\"changelog\":\"cortado", "{\"changelog\":\""},
    };
    for (const auto& c : casos)
        for (size_t step = 1; step <= strlen(c.in) + 1; step++) CHECK(semChangelog(c.in, step) == c.out);
}

static void testManifestReader() {
    // Sonda controlada: a segunda alocacao indica que precisou reler.
    auto read = [](const std::string& in, size_t available, int probes) {
        FILE* f = tmpfile();
        CHECK(f != nullptr);
        if (!f) return std::string{};
        CHECK(fwrite(in.data(), 1, in.size(), f) == in.size());
        rewind(f);
        int calls = 0;
        auto text = celer::readFilteredManifest(f, [&](size_t n) {
            ++calls;
            return n <= available;
        });
        CHECK(calls == probes);
        fclose(f);
        return text;
    };
    const std::string longLog = "{\"changelog\":\"" + std::string(70000, 'x') +
                                "\\\"fim\",\"permissions\":[\"fs\"]}";
    const std::string expected = R"({"changelog":"","permissions":["fs"]})";
    CHECK(read(longLog, 1025, 1) == expected);
    CHECK(read(longLog, expected.size() + 1, 2) == expected);
    CHECK(read(longLog, expected.size(), 2).empty());
    for (size_t n : {1023, 1024, 1025, 65536, 65537}) {
        const std::string doc = "{\"x\":\"" + std::string(n - 8, 'y') + "\"}";
        CHECK(doc.size() == n);
        CHECK(read(doc, 100000, n > 1024 && n <= 65536 ? 2 : 1) ==
              (n > 65536 ? std::string{} : doc));
    }
    CHECK(read("", 0, 1).empty());
}

static void testScrollPhysics() {
    for (uint32_t ms = 0; ms <= 51; ++ms) {
        float offset = 200, v = -2;
        kui::advanceScroll(offset, v, ms);
        const float dt = (float)std::min(ms, uint32_t(50));
        CHECK(offset == 200 - 2 * dt);
        CHECK(std::fabs(v + 2 * std::pow(0.995f, dt)) < 0.000001f);
    }
    float offset = 0, v = 3;
    kui::advanceScroll(offset, v, UINT32_MAX);
    CHECK(offset == 150 && v > 0 && v < 3);
}

static void testSpeechEnd() {
    // PCM sintetico a 16 kHz: voz na banda util, motor grave e chiado.
    // Cortes assimetricos verificam a acumulacao de leituras I2S parciais.
    uint32_t seed = 42;
    auto feed = [&](celer::SpeechEnd& detector, int frames, int voice, int motor, int hiss) {
        int16_t pcm[256];
        for (int k = 1; k <= frames; ++k) {
            for (int i = 0; i < 256; ++i) {
                seed = 1664525u * seed + 1013904223u;
                const double phase = 6.28318530718 * i / 256;
                pcm[i] = (int16_t)(voice * std::sin(phase * 12) + motor * std::sin(phase * 2)
                                   + hiss * ((int)(seed >> 16) - 32768) / 32768);
            }
            if (detector.capture(pcm, 73) || detector.capture(pcm + 73, 183)) return k;
        }
        return 0;
    };
    celer::SpeechEnd detector(900);
    CHECK(!feed(detector, 3, 8000, 0, 0));  // estalo ao abrir
    CHECK(!feed(detector, 100, 0, 0, 0));
    CHECK(!feed(detector, 1, 8000, 0, 0));  // clique isolado
    CHECK(!feed(detector, 100, 0, 0, 0));
    CHECK(!feed(detector, 12, 5000, 0, 0));
    CHECK(!feed(detector, 56, 0, 0, 0));  // pausa de 896 ms
    CHECK(!feed(detector, 6, 700, 0, 0)); // retomada fraca
    CHECK(feed(detector, 60, 0, 0, 0) == 57);

    celer::SpeechEnd noisy(900);
    CHECK(!feed(noisy, 160, 0, 3000, 1800));  // fundo forte antes de falar
    CHECK(!feed(noisy, 24, 4200, 3000, 1800));
    CHECK(!feed(noisy, 28, 0, 3300, 2000));
    CHECK(!feed(noisy, 1, 9500, 3300, 2000)); // impacto durante a pausa
    int end = feed(noisy, 64, 0, 3000, 1800);
    CHECK(end >= 28 && end <= 38);
    celer::SpeechEnd manual(0);
    CHECK(!feed(manual, 20, 5000, 0, 0));
    CHECK(!feed(manual, 550, 0, 0, 0));
    celer::SpeechEnd curto(1);
    CHECK(!feed(curto, 20, 3000, 0, 0));  // fala imediata
    CHECK(feed(curto, 20, 0, 0, 0) == 19);
    celer::SpeechEnd longo(8000);
    CHECK(!feed(longo, 20, 3000, 0, 0));
    CHECK(feed(longo, 320, 0, 0, 0) == 313);
}

static void testPadSequence() {
    InputBus::PadState channel, report;
    report.buttons = 1;
    channel.publish(report);
    CHECK(channel.seq == 1 && channel.buttons == 1);
    report.seq = 99;
    report.buttons = 0;
    channel.publish(report);
    CHECK(channel.seq == 2 && channel.buttons == 0);
    channel.seq = UINT32_MAX;
    channel.publish(report);
    CHECK(channel.seq == 1);
}

static void testNativeAppArena() {
    constexpr uint32_t count = 1536u * 1024;
    constexpr uint32_t begin = 3265408;
    constexpr uint32_t tag = NativeAppArena::magic;
    NativeAppArena arena;
    CHECK(!arena.plan(0, count, 64, count));
    CHECK(!arena.plan(tag, 0, 64, count));
    CHECK(!arena.plan(tag, count + 64, 64, count));
    CHECK(!arena.plan(tag, count - 1, 64, count));
    CHECK(!arena.plan(tag, count, 65, count));
    CHECK(!arena.plan(tag, count, 0xffffffc0u, count));
    CHECK(!arena.bytes && !arena.bound);
    CHECK(arena.plan(tag, count, 509472, 4328800));
    CHECK(arena.start == begin && arena.bytes == count);
    uint32_t words[] = {tag, count, begin};
    auto *image = reinterpret_cast<uint8_t*>(words);
    CHECK(!arena.bind(image, 8, false, begin));
    CHECK(!arena.bind(image, 0, true, begin));
    CHECK(!arena.bind(image, 8, true, begin + 4));
    words[1] = count + 64;
    CHECK(!arena.bind(image, 8, true, begin));
    words[1] = count;
    words[0] = 0;
    CHECK(!arena.bind(image, 8, true, begin));
    words[0] = tag;
    CHECK(!arena.bound);
    CHECK(arena.bind(image, 8, true, begin));
    CHECK(arena.bound && !arena.bind(image, 8, true, begin));
    NativeAppArena first, second;
    constexpr uint32_t both = (7203u << 16) | (count / 256);
    CHECK(!first.layout(second, NativeAppArena::pair, both, 64, count));
    CHECK(!first.layout(second, NativeAppArena::pair, 7203u << 16, 64, 4328832));
    CHECK(!second.bytes && !first.bytes);
    CHECK(first.layout(second, NativeAppArena::pair, both, 518208, 4328832));
    CHECK(first.bytes == count && second.bytes == 7203u * 256);
    CHECK(!first.contains(first.start - 1) && first.contains(first.start));
    CHECK(first.contains(second.start - 1) && !first.contains(second.start));
    CHECK(second.contains(second.start) && !second.contains(second.start + second.bytes));
    // A fragmented S31 can have 7 MiB free, but no block above 2.75 MiB.
    for (int fail = 0; fail <= 3; ++fail) {
        uint8_t pool[3] = {};
        uint8_t *code = nullptr, *scratch = nullptr, *render = nullptr;
        unsigned previous = 2883584;
        int calls = 0, live = 0;
        auto allocate = [&](unsigned size) -> uint8_t* {
            CHECK(size && size <= previous);
            previous = size;
            if (calls == fail) return nullptr;
            ++live;
            return &pool[calls++];
        };
        auto release = [&](uint8_t* p) { CHECK(p == &pool[live - 1]); --live; };
        bool ok = first.reserve(second, 4096, code, scratch, render, allocate, release);
        CHECK(ok == (fail == 3));
        if (ok) {
            CHECK(live == 3 && code == pool + 2 && scratch == pool + 1 && render == pool);
        } else {
            CHECK(!live && !code && !scratch && !render);
        }
    }
}

int main() {
    testNativeAppArena();
    testPadSequence();
    testSpeechEnd();
    testScrollPhysics();
    testManifestReader();
    testManifestFilter();
    testServoAlloc();
    testI2cRecover();
    testSealCache();
    testLcdStandby();
    testS31Battery();
    testVolumeBar();
    testBtPcm();
    testMillis32();
    testSemVer();
    testFsJail();
    testPermissions();
    testAppManifest();
    testJsStrip();
    testJsStripInPlaceApps();
    testJsSourceRecovery();
    testHostFrame();
    testLogRing();
    testAlarmCalc();
    testGbProto();
    testDeviceStatsJson();
    testIdleDelay();
    testMemWatch();
    testServiceHealth();
    testJsHealth();
    testDisplayMetrics();
    testControlCenter();
    testAppNavigation();
    testBottomNavigation();
    testLauncherHome();
    testSettings();
    testMusicEngine();
    testMusicHandoff();
    testSfxVoice();
    testTextLayout();
    testDirtyRects();
    testDirtyRectsScattered();
    testJsonMap();
    testCelerLink();
    testLinkWrite();
    testNetFrame();
    testNetTx();
    testPackDirect();
    testResProto();
    testResMeta();
    testResGpioOps();
    testReflex();
    testUsbRes();
    testHelloHunt();
    testUsbMedia();
    testUsbJoin();
    testUsbVirtualNode();
    testPackId();
    testProvProto();
    testRigid2D();
    testRigid2DHammer();
    testRigid2DMath();
    testVerlet2D();
    testShellResolveWild();
    testShellTail();
    testShellVarsArith();
    testShScript();
    testAppZip();
    testAppZipAdversarial();
    testModuleRefs();
    testSdFormat();
    testFileReplace();
    testAppPackage();
    testAppPackageRecover();
    testAppPackageTrial();
    testUpdatePolicy();
    testInstallMarker();
    testErrorCode();
    testEvent();
    testTimeout();
    testUsbDesc();
    testHidDesc();
    testSplitKeyboard();
    testKeyboardMap();
    if (g_failed == 0) {
        printf("OK: %d checks passaram\n", g_total);
        return 0;
    }
    printf("%d/%d falharam\n", g_failed, g_total);
    return 1;
}
