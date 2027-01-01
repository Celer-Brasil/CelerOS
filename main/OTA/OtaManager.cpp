#include "OtaManager.h"
#include "OtaDelta.h"
#include "OtaPublicKey.h"
#include <string>
#include <cstdio>
#include <cstring>
#include <new>
#include <atomic>
#include <Arduino.h>
#include "esp_http_client.h"
#include "esp_ota_ops.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "OtaGuard.h"
#include "OtaTarget.h"
#include "esp_crt_bundle.h"
#include <psa/crypto.h>
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "HttpClient.h"
#include "NetworkManager.h"
#include "../FileSystem/FileSystem.h"
#include "../Kernel/Notifications.h"
#include "../Launcher/LauncherUI.h"
#include "../USBDevice/DebugBridge.h"
#include "../Utils/CelerSettings.h"
#include "../Utils/StrUtils.h"
#include "../Utils/SemVer.h"
#include "../Utils/Mem.h"
#include "../Boards/Board.h"

OtaUpdateInfo OtaManager::info;
std::string OtaManager::lastError;

namespace {

// Um check/instalacao POR VEZ (guarda compartilhada pelos tres caminhos:
// check manual do Ajustes, check automatico e performUpdate): o TLS do
// HttpClient nao e reentrante e a RAM do CYD (sem PSRAM) nao comporta dois
// TLS vivos.
std::atomic<bool> s_busy{false};

// Instante (millis) do ultimo check CONCLUIDO. Cache de 5 min: o
// UpdateService nativo e o Nucleo antigo (service.js) checam na mesma janela;
// sem isto seriam duas TLS no hub por rodada (e duas na RAM da CYD).
std::atomic<uint32_t> s_lastCheckMs{0};
constexpr uint32_t kCheckCacheMs = 5 * 60 * 1000;

// Guarda da task de progresso do performUpdate. O AGENDAMENTO do check
// automatico agora e do UpdateService nativo (Kernel/UpdateService.cpp); o
// antigo servico "updcheck" saiu e o Nucleo/JS virou painel.
std::atomic<bool> s_taskRunning{false};

// Id fixo da nota de update: o push com extId != 0 SUBSTITUI a nota anterior
// em vez de empilhar uma por check (mesmo truque do K_NOTE_BASE da Matilha).
constexpr uint32_t kOtaNoteId = 0x4F544100u;  // "OTA\0"

}  // namespace

// Canal de updates da placa (perfil em Boards/<placa>/Board.cpp)
static const char* CELEROS_UPDATE_CHANNEL = Board::profile().otaChannel;

// Fonte canonica dos updates do CelerOS (hub proprio). Trocar aqui (ou usar
// /local/ota_url.txt no dispositivo) para apontar outro servidor.
static const char* CELEROS_UPDATE_BASE =
    "https://os.celer.tec.br/updates";

std::string OtaManager::getUpdateJsonUrl() {
    // Override para testes com servidor local (tools/ota_server.py). Artefato
    // de dev por design: continua como ARQUIVO (gravavel pelo file manager
    // com auth), lido no momento do check — NVS exigiria reboot para trocar
    if (FileSystem::exists("/local/ota_url.txt")) {
        std::string url_Override = kstr::trim(FileSystem::readTextFile("/local/ota_url.txt"));
        // BOM UTF-8 (arquivo salvo no Bloco de Notas do Windows): sem remover,
        // a URL comeca com EF BB BF e nem https:// nem http:// casam — o OTA
        // morre com o erro enganoso de "http:// requer ota_allow_http.txt".
        if (url_Override.size() >= 3 &&
            (unsigned char)url_Override[0] == 0xEF &&
            (unsigned char)url_Override[1] == 0xBB &&
            (unsigned char)url_Override[2] == 0xBF) {
            url_Override.erase(0, 3);
            // BOM + espaco ("\xEF\xBB\xBF http://..."): re-trimar depois do
            // erase, senao o branco inicial segue na frente do scheme.
            url_Override = kstr::trim(url_Override);
        }
        if (url_Override.length() > 2048) {
            // Teto da URL (esp_http_client): um ota_url.txt gigante (acidente
            // no file manager) nao pode nascer inteiro na heap apertada da
            // CYD so para falhar depois — override ignorado, segue o hub.
            ESP_LOGW("celer.ota", "ota_url.txt maior que 2048 chars: ignorado");
            url_Override = "";
        }
        if (url_Override.length() > 0) {
            if (!kstr::endsWith(url_Override, ".json")) {
                if (!kstr::endsWith(url_Override, "/")) url_Override += "/";
                url_Override += "update.json";
            }
            return url_Override;
        }
    }
    return std::string(CELEROS_UPDATE_BASE) + "/" + CELEROS_UPDATE_CHANNEL + "/update.json";
}

// Flash de firmware so por HTTPS, ou HTTP com opt-in local explicito
// (/local/ota_allow_http.txt — criado pelo dono via celerctl/file manager
// para o fluxo dev com tools/ota_server.py). Sem isso, gravar
// /local/ota_url.txt apontando para um servidor do atacante bastava para
// instalar firmware arbitrario na proxima atualizacao.
static bool urlSchemeAllowed(const std::string& url) {
    if (kstr::startsWith(url, "https://")) return true;
    return kstr::startsWith(url, "http://") &&
           FileSystem::exists("/local/ota_allow_http.txt");
}

static const char* HTTP_BLOCKED_MSG =
    "OTA bloqueado: http:// requer /local/ota_allow_http.txt no aparelho";

// Formato canonico assinado pelo publicador (tools/ota_sign.py do
// CelerOS-Server). Cada campo em uma linha, com o prefixo de versao do
// esquema; mudar isto exige republicar tudo e bumpar o prefixo.
static std::string manifestCanonical(const OtaUpdateInfo& info,
                                     const std::string& variant) {
    return std::string("CelerOS-OTA-v1\n") + info.version + "\n" +
           std::to_string(info.apiVersion) + "\n" + info.firmwareSha256 + "\n" +
           variant + "\n";
}

static bool hexToBytes(const std::string& hex, uint8_t* out, size_t outLen) {
    if (hex.size() != outLen * 2) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < outLen; i++) {
        int hi = nibble(hex[i * 2]);
        int lo = nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

bool otaSignatureOk(const uint8_t digest[32], const uint8_t sig[64]) {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_HASH);
    psa_key_id_t key = 0;
    if (psa_import_key(&attr, kOtaPublicKey, sizeof(kOtaPublicKey), &key) !=
        PSA_SUCCESS) {
        return false;
    }
    const bool ok = psa_verify_hash(key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), digest,
                                    32, sig, 64) ==
                    PSA_SUCCESS;
    psa_destroy_key(key);
    return ok;
}

// Verifica ECDSA P-256 (SECP256R1) do manifesto contra a chave publica
// embutida. A assinatura e raw r||s (64 bytes), nao DER — o publicador
// converte. O texto assinado e o SHA-256 do formato canonico acima.
static bool verifyManifestSignature(const std::string& canonical,
                                    const std::string& sigHex) {
    uint8_t sig[64];
    if (!hexToBytes(sigHex, sig, sizeof(sig))) return false;
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    uint8_t digest[32];
    size_t digestLen = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, (const uint8_t*)canonical.data(),
                         canonical.size(), digest, sizeof(digest),
                         &digestLen) != PSA_SUCCESS ||
        digestLen != sizeof(digest)) {
        return false;
    }
    return otaSignatureOk(digest, sig);
}

bool OtaManager::checkForUpdates(bool useCache) {
    if (useCache) {
        const uint32_t last = s_lastCheckMs.load();
        if (last != 0 && (int32_t)(millis() - last) >= 0 &&
            (int32_t)(millis() - last) < (int32_t)kCheckCacheMs) {
            ESP_LOGI("celer.ota", "check: resultado de ha %u ms (cache)",
                     (unsigned)(millis() - last));
            return info.available;
        }
    }
    // Guarda compartilhada: outro check/instalacao em curso devolve o
    // resultado corrente (fresco: so pode ter sido escrito ha poucos s)
    bool freeSlot = false;
    if (!s_busy.compare_exchange_strong(freeSlot, true)) {
        ESP_LOGW("celer.ota", "check ignorado: outro check/instalacao em curso");
        return info.available;
    }
    const bool available = runCheck();
    s_lastCheckMs = millis();
    s_busy = false;
    return available;
}

bool OtaManager::runCheck() {
    info = OtaUpdateInfo();
    lastError = "";  // erro de um performUpdate anterior nao pode vazar no check novo
    std::string url = getUpdateJsonUrl();
    if (!urlSchemeAllowed(url)) {
        info.fetchFailed = true;
        lastError = HTTP_BLOCKED_MSG;
        ESP_LOGE("celer.ota", "%s (url: %s)", HTTP_BLOCKED_MSG, url.c_str());
        return false;
    }

    HttpClient http;
    // 10 s como o netFetch: o fetch roda na main task inscrita no Task
    // Watchdog (15 s com PANIC) — timeout maior que a janela do TWDT
    // reiniciava o aparelho antes de devolver o erro.
    http.setTimeout(10000);
    HttpResponse resp = http.get(url);
    if (!resp.isOk()) {
        info.fetchFailed = true;
        return false;
    }
    std::string payload = resp.body;

    info.version = FileSystem::parseJsonValue(payload, "version");
    info.changelog = FileSystem::parseJsonValue(payload, "changelog");
    info.guide = FileSystem::parseJsonValue(payload, "guide");
    info.firmwareUrl = FileSystem::parseJsonValue(payload, "firmware_url");
    info.firmwareSha256 = FileSystem::parseJsonValue(payload, "firmware_sha256");
    for (char& c : info.firmwareSha256) {
        if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
    }
    info.signature = FileSystem::parseJsonValue(payload, "firmware_signature");
    for (char& c : info.signature) {
        if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
    }

    info.changelog = kstr::replaceAll(info.changelog, "\\n", "\n");
    info.guide = kstr::replaceAll(info.guide, "\\n", "\n");

    bool major = FileSystem::parseJsonValue(payload, "major_update") == "true";
    bool minor = FileSystem::parseJsonValue(payload, "minor_update") == "true";
    bool security = FileSystem::parseJsonValue(payload, "security_update") == "true";

    if (major) info.type = "Major System Update Available!";
    else if (minor) info.type = "Minor Update Available!";
    else if (security) info.type = "Security Update Available!";
    else info.type = "Update Available!";

    // firmware_url relativa resolve contra o diretorio do update.json
    // (conveniente para o servidor local de testes)
    if (info.firmwareUrl.length() > 0 && !kstr::startsWith(info.firmwareUrl, "http")) {
        int slash = kstr::lastIndexOf(url, '/');
        if (slash >= 0) info.firmwareUrl = url.substr(0, slash + 1) + info.firmwareUrl;
    }
    info.hasFirmware = info.firmwareUrl.length() > 0;

    // Integridade do firmware: o hub grava firmware_sha256 no manifesto.
    // Hash ilegivel e recusado; HTTPS sem hash tambem (manifesto suspeito).
    // HTTP local (ota_allow_http) pode omitir para bancada antiga.
    if (info.hasFirmware) {
        bool shaOk = info.firmwareSha256.size() == 64;
        for (size_t i = 0; shaOk && i < info.firmwareSha256.size(); i++) {
            char c = info.firmwareSha256[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) shaOk = false;
        }
        if (!info.firmwareSha256.empty() && !shaOk) {
            info.available = false;
            info.hasFirmware = false;
            info.rejected = true;
            info.type = "Manifest com firmware_sha256 invalido";
            info.changelog = "O update.json trouxe firmware_sha256 ilegivel; "
                             "a atualizacao foi recusada.";
            info.guide = "";
            ESP_LOGW("celer.ota", "firmware_sha256 invalido no manifest");
            return false;
        }
        if (info.firmwareSha256.empty() && kstr::startsWith(url, "https://")) {
            info.available = false;
            info.hasFirmware = false;
            info.rejected = true;
            info.type = "Manifest sem firmware_sha256";
            info.changelog = "O update.json HTTPS nao declara firmware_sha256; "
                             "a atualizacao foi recusada.";
            info.guide = "";
            ESP_LOGW("celer.ota", "manifest HTTPS sem firmware_sha256: recusado");
            return false;
        }
    }

    // Variante (API da SKU): update.json pode declarar "variant" e o
    // dispositivo recusa firmware de outra variante — o caso real e a
    // SmartDisplay "Y" (reles): o canal generico desinstalaria o suporte a
    // rele (os pinos voltam a ser I2S/alto-falante). Dispositivo COM reles
    // tambem recusa manifest SEM variant (a imagem generica e que tira os
    // reles); dispositivo padrao aceita manifest sem variant (retrocompat).
    std::string manifestVariant = FileSystem::parseJsonValue(payload, "variant");
    std::string mine = Board::profile().relay.count > 0
                           ? std::string("smartdisplay-y") +
                                 std::to_string(Board::profile().relay.count)
                           : std::string("");
    if (!mine.empty() && manifestVariant != mine) {
        info.available = false;
        info.hasFirmware = false;
        info.rejected = true;
        info.type = "Atualizacao para outra variante";
        info.changelog = "Este aparelho e a variante " + mine +
                         " e a atualizacao publicada e para outra variante (" +
                         (manifestVariant.empty() ? std::string("padrao") : manifestVariant) +
                         "). Nao instalar.";
        info.guide = "";
        ESP_LOGW("celer.ota", "variante %s != %s: update recusado",
                 manifestVariant.c_str(), mine.c_str());
        return false;
    }

    // api_version (nivel de API do firmware ofertado): o manifest do hub
    // sempre declara. Sem o campo — ou lixo no lugar — o manifest e
    // suspeito (nao veio do publicador) e o update e recusado. Abaixo do
    // nivel atual tambem recusa: OTA nao toca na LittleFS, os apps
    // instalados que ja exigem API maior parariam de rodar.
    {
        std::string apiStr = FileSystem::parseJsonValue(payload, "api_version");
        int api = 0;
        bool apiOk = !apiStr.empty() && apiStr.length() <= 3;
        for (size_t i = 0; i < apiStr.length(); i++) {
            if (apiStr[i] < '0' || apiStr[i] > '9') apiOk = false;
        }
        if (apiOk) api = atoi(apiStr.c_str());
        if (!apiOk || api <= 0) {
            info.available = false;
            info.hasFirmware = false;
            info.rejected = true;
            info.type = "Manifest sem api_version valido";
            info.changelog = "O update.json oferecido nao declara api_version "
                             "(ou veio com valor ilegivel) e foi recusado.";
            info.guide = "";
            ESP_LOGW("celer.ota", "api_version ausente/invalido no manifest: update recusado");
            return false;
        }
        if (api < CELEROS_API_LEVEL) {
            info.available = false;
            info.hasFirmware = false;
            info.rejected = true;
            info.type = "Atualizacao com API menor que a atual";
            info.changelog = "O firmware oferecido tem API " + std::to_string(api) +
                             " e este aparelho roda API " + std::to_string(CELEROS_API_LEVEL) +
                             ": apps instalados que exigem API maior parariam de rodar.";
            info.guide = "";
            ESP_LOGW("celer.ota", "api_version %d < atual %d: update recusado",
                     api, (int)CELEROS_API_LEVEL);
            return false;
        }
        info.apiVersion = api;
    }

    // Autenticidade do manifesto: ECDSA P-256 sobre version/api_version/
    // firmware_sha256/variant, com a chave publica embutida. HTTPS com
    // firmware SEM assinatura e recusado; assinatura invalida tambem. HTTP
    // local (ota_allow_http, bancada) continua aceitando manifesto antigo
    // sem assinatura para nao travar aparelho de desenvolvimento.
    {
        const bool httpsManifest = kstr::startsWith(url, "https://");
        if (info.signature.empty()) {
            if (httpsManifest && info.hasFirmware) {
                info.available = false;
                info.hasFirmware = false;
                info.rejected = true;
                info.type = "Manifest sem assinatura";
                info.changelog = "O update.json HTTPS nao declara firmware_signature; "
                                 "a atualizacao foi recusada.";
                info.guide = "";
                ESP_LOGW("celer.ota", "manifest HTTPS sem firmware_signature: recusado");
                return false;
            }
        } else {
            const std::string canonical = manifestCanonical(info, manifestVariant);
            if (!verifyManifestSignature(canonical, info.signature)) {
                info.available = false;
                info.hasFirmware = false;
                info.rejected = true;
                info.type = "Assinatura do manifesto invalida";
                info.changelog = "A assinatura ECDSA do update.json nao confere "
                                 "com a chave do CelerOS; a atualizacao foi recusada.";
                info.guide = "";
                ESP_LOGW("celer.ota", "firmware_signature nao confere: recusado");
                return false;
            }
            info.manifestVerified = true;
            ESP_LOGI("celer.ota", "manifesto assinado: assinatura confere");
        }
    }

    if (celer::versionGreater(info.version, CELEROS_VERSION)) {
        info.available = true;
    }
    return info.available;
}

static void setOtaError(const char* stage, esp_err_t err) {
    char msg[64];
    snprintf(msg, sizeof(msg), "OTA failed: %s (0x%X)", stage, (unsigned)err);
    OtaManager::lastError = msg;
    ESP_LOGE("celer.ota", "%s", msg);
}

// Veja OtaManager.h. O pedido (requestAppExit) vira saida limpa no proximo
// ponto de cedida do runtime (delay/getTouch — um jogo cede a cada quadro,
// tipicamente <100 ms); app preso numa chamada nativa longa expira o prazo
// e a gravacao segue do jeito que esta (melhor esforco, como o shell exit).
void OtaManager::evictRunningApp() {
    if (!LauncherUI::appRunning()) return;
    ESP_LOGW("celer.ota", "app aberto: encerrando antes de gravar o slot OTA");
    LauncherUI::requestAppExit();
    for (int i = 0; i < 20 && LauncherUI::appRunning(); i++) vTaskDelay(pdMS_TO_TICKS(100));
    if (LauncherUI::appRunning())
        ESP_LOGW("celer.ota", "app nao saiu em 2 s: gravando com ele aberto");
}

// Alimenta o Task Watchdog se (e so se) a task corrente esta inscrita nele —
// mesma guarda do AudioPlayer::feedWatchdog (o reset sem inscricao loga
// "task not found" por chamada). O download do performUpdate roda minutos na
// main task e antes so era alimentado nos limites de porcentagem do
// onProgress, que ainda exigia callback E Content-Length: TWDT de 15 s com
// PANIC reiniciava o aparelho no meio de um download lento.
static void feedWatchdog() {
    if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
}

namespace {

// Destino da atualizacao: o slot inativo e o SHA-256 do que foi gravado nele.
// O slot so vira o de boot em finish(), depois do hash e do esp_ota_end; ate
// la, qualquer desistencia deixa o sistema atual como estava.
struct OtaSlot {
    const esp_partition_t* part = nullptr;
    const std::string& expectedSha;  // vazio: HTTP de bancada sem hash
    esp_ota_handle_t ota = 0;
    psa_hash_operation_t sha = PSA_HASH_OPERATION_INIT;
    size_t written = 0;
    esp_err_t err = ESP_OK;
    bool signedOnly = false;  // so no pacote in-place

    explicit OtaSlot(const std::string& expected) : expectedSha(expected) {}
    ~OtaSlot() {
        psa_hash_abort(&sha);
        if (ota != 0) OtaTarget::abort(ota);
    }

    bool begin() {
        part = OtaTarget::partition();
        err = part == nullptr ? ESP_ERR_NOT_FOUND : OtaTarget::begin(part, &ota);
        // IDF 6.1 usa mbedTLS 4/TF-PSA (nao ha mbedtls/sha256.h)
        if (err == ESP_OK && (psa_crypto_init() != PSA_SUCCESS ||
                              psa_hash_setup(&sha, PSA_ALG_SHA_256) != PSA_SUCCESS))
            err = ESP_FAIL;
        return err == ESP_OK;
    }

    bool write(const void* data, size_t n) {
        err = psa_hash_update(&sha, (const uint8_t*)data, n) == PSA_SUCCESS
                  ? OtaTarget::write(ota, data, n)
                  : ESP_FAIL;
        written += n;
        return err == ESP_OK;
    }

    bool finish() {
        uint8_t want[32], got[32];
        size_t len = 0;
        if (psa_hash_finish(&sha, got, sizeof(got), &len) != PSA_SUCCESS ||
            (!expectedSha.empty() && (!hexToBytes(expectedSha, want, sizeof(want)) ||
                                      memcmp(want, got, sizeof(got)) != 0))) {
            OtaManager::lastError = "OTA failed: firmware_sha256 nao confere";
            ESP_LOGE("celer.ota", "%s", OtaManager::lastError.c_str());
            return false;
        }
        err = OtaTarget::end(ota, signedOnly);  // valida a imagem inteira
        ota = 0;
        if (err == ESP_OK) err = OtaTarget::activate(part);
        if (err == ESP_OK) return true;
        setOtaError("finish", err);
        return false;
    }
};

// Memoria do delta: ~11 KB do tinfl + 4 KB de janela + ~1,2 KB de estado, em
// blocos separados por causa do heap fragmentado da CYD. Com PSRAM, tudo la: na
// RAM interna o TLS chegou a 7 KB livres na SmartDisplay. A excecao e o estado
// (~1 KB), origem das gravacoes: da PSRAM o IDF grava em pedacos de 32 B.
void* deltaAlloc(size_t n, mem::Want want = mem::Want::Psram) {
    void* p = mem::alloc(n, want, mem::Want::Internal);
#if CONFIG_ESP32_IRAM_AS_8BIT_ACCESSIBLE_MEMORY
    if (p == nullptr) p = heap_caps_malloc(n, MALLOC_CAP_IRAM_8BIT);  // mais lenta, mas livre
#endif
    return p;
}

struct DeltaJob {
    OtaSlot& slot;
    const esp_partition_t* base;
    uint8_t baseId[32];
    void* inflater = deltaAlloc(sizeof(lgfx_tinfl_decompressor));
    void* window = deltaAlloc(OtaDelta::kWindow);
    void* state = deltaAlloc(sizeof(OtaDelta), mem::Want::Internal);
    OtaDelta* delta = nullptr;

    // O hash da imagem em execucao e RECALCULADO pelo IDF aqui: alem de dizer
    // qual delta pedir, garante que a base lida da flash esta integra.
    explicit DeltaJob(OtaSlot& s) : slot(s), base(esp_ota_get_running_partition()) {
        if (inflater == nullptr || window == nullptr || state == nullptr || base == nullptr ||
            esp_partition_get_sha256(base, baseId) != ESP_OK)
            return;
        const OtaDelta::Io io = {this, onBegin, onRead, onWrite};
        delta = new (state) OtaDelta(io, (lgfx_tinfl_decompressor*)inflater, (uint8_t*)window);
    }
    ~DeltaJob() {
        free(state);
        free(window);
        free(inflater);
    }

    // So aqui o slot inativo e apagado: delta ausente ou de outra versao nao
    // custa ciclo de flash.
    static bool onBegin(void* ctx, const OtaDeltaHeader& h) {
        DeltaJob& j = *(DeltaJob*)ctx;
        uint8_t want[32];
        return memcmp(h.baseId, j.baseId, sizeof(h.baseId)) == 0 && h.baseLen <= j.base->size &&
               hexToBytes(j.slot.expectedSha, want, sizeof(want)) &&
               memcmp(h.target, want, sizeof(want)) == 0 &&
               j.slot.begin();
    }
    static bool onRead(void* ctx, uint32_t off, void* dst, size_t n) {
        DeltaJob& j = *(DeltaJob*)ctx;
        j.slot.err = esp_partition_read(j.base, off, dst, n);
        return j.slot.err == ESP_OK;
    }
    static bool onWrite(void* ctx, const void* src, size_t n) {
        return ((DeltaJob*)ctx)->slot.write(src, n);
    }

    // <pasta do firmware>/delta/<base>-<alvo>.bin, 16 hex de cada hash. O
    // cabecalho traz os hashes inteiros; o nome so localiza o arquivo.
    std::string url(const std::string& firmwareUrl) const {
        char name[48];
        size_t k = snprintf(name, sizeof(name), "delta/");
        for (int i = 0; i < 8; i++) k += snprintf(name + k, sizeof(name) - k, "%02x", baseId[i]);
        snprintf(name + k, sizeof(name) - k, "-%.16s.bin", slot.expectedSha.c_str());
        return firmwareUrl.substr(0, firmwareUrl.rfind('/') + 1) + name;
    }
};

// Download RETOMAVEL direto na particao OTA (bloqueante). Era um unico
// esp_https_ota sem retentativa: ~2,5 MB pelo WiFi — que divide o radio com
// o BLE (malha, Phone Link) — e qualquer soluco no meio jogava fora o que ja
// tinha baixado. Agora uma conexao que cai e reaberta com "Range: bytes=N-"
// e o download continua do byte N (servidor que ignora Range devolve 200:
// pulamos os N bytes ja gravados; o 206 "atrasado", cujo corpo e maior que
// o que faltava, recebe a mesma cura de pular bytes). Dois tetos: 6 falhas
// SEGUIDAS sem progresso (espera crescente) e um total de 50 conexoes — sem
// o segundo, um servidor que entrega 1 byte por conexao e fecha (progresso
// "real" que zera a conta de falhas) prenderia o aparelho no download para
// sempre, com o watchdog alimentado. HTTPS valida o servidor contra o
// bundle de CAs; o esp_ota_end confere a imagem inteira (checksum/SHA/chip)
// antes de marcar o boot — falha em qualquer etapa deixa o slot atual
// intacto.
//
// Baixa a URL para o slot: direto (imagem completa) ou pelo delta. Os bytes
// contados aqui (Range, progresso) sao os do arquivo BAIXADO.
bool download(const std::string& firmwareUrl, OtaSlot& slot, OtaDelta* delta,
              void (*onProgress)(int percent)) {
    // O delta ja ocupa ~16 KB e e pequeno: buffer menor para a CYD.
    const size_t kBuf = delta != nullptr ? 2048 : 8192;
    char* buf = (char*)mem::alloc(kBuf, mem::Want::Psram);
    if (buf == nullptr) {
        setOtaError("buffer", ESP_ERR_NO_MEM);
        return false;
    }

    constexpr int kMaxFails = 6;   // falhas SEGUIDAS sem progresso
    constexpr int kMaxConns = 50;  // teto TOTAL de conexoes da tentativa
    size_t written = 0;
    int64_t total = -1;
    int fails = 0, conns = 0, lastPct = -1;
    bool done = false, fatal = false;  // fatal: flash/imagem — repetir nao ajuda
    esp_err_t err = ESP_FAIL;
    // Delta que nem comecou desiste cedo: pode faltar RAM para o TLS com os
    // buffers dele alocados, e a imagem completa vem com esse espaco livre.
    while (!done && !fatal && conns < kMaxConns &&
           fails < (delta != nullptr && written == 0 ? 2 : kMaxFails)) {
        conns++;
        feedWatchdog();  // TWDT: open/fetch_headers bloqueiam por conta do timeout
        if (fails > 0) {
            ESP_LOGW("celer.ota", "retomando do byte %u (falha %d/%d)", (unsigned)written, fails, kMaxFails);
            vTaskDelay(pdMS_TO_TICKS(1000 * fails));
            feedWatchdog();  // a espera de backoff ja passou, a tentativa comeca alimentada
        }
        esp_http_client_config_t http = {};
        http.url = firmwareUrl.c_str();
        // 10 s (nao 15): o watchdog e alimentado por chunk, mas um unico
        // esp_http_client_read travado bloqueia por timeout_ms — colinear
        // com a janela do TWDT (15 s) era corrida para o PANIC. O loop de
        // retomada Range acima torna a reconexao barata.
        http.timeout_ms = 10000;
        http.buffer_size = 4096;
        if (kstr::startsWith(firmwareUrl, "https://")) http.crt_bundle_attach = esp_crt_bundle_attach;
        esp_http_client_handle_t cli = esp_http_client_init(&http);
        if (cli == nullptr) { fails++; err = ESP_ERR_NO_MEM; continue; }
        char range[40];
        if (written > 0) {
            snprintf(range, sizeof(range), "bytes=%u-", (unsigned)written);
            esp_http_client_set_header(cli, "Range", range);
        }
        err = esp_http_client_open(cli, 0);
        int64_t len = err == ESP_OK ? esp_http_client_fetch_headers(cli) : -1;
        const int status = err == ESP_OK ? esp_http_client_get_status_code(cli) : 0;
        // 416 "Range Not Satisfiable" com o corpo inteiro ja gravado: a conexao
        // caiu entre o ultimo byte e o EOF e a retomada pediu bytes=%u- alem do
        // fim. O firmware esta completo (e o SHA confere adiante): tratar como
        // fim de corpo em vez de queimar as 6 retentativas e descartar o slot.
        const bool rangeDone = status == 416 && total > 0 && (int64_t)written >= total;
        size_t skip = 0;  // 200 apos Range: o servidor mandou do inicio
        if (err != ESP_OK || (status != 200 && status != 206 && !rangeDone)) {
            if (err == ESP_OK) err = ESP_ERR_INVALID_RESPONSE;
            esp_http_client_cleanup(cli);
            // Sem delta para esta base (404) ou hub com problema: a imagem
            // completa resolve, insistir so atrasaria.
            if (delta != nullptr && status != 0) break;
            // 404 nao muda em segundos (slot unico: o hub nao tem pacote para
            // esta base): falha ja, sem ~28 s de retentativas.
            if (status == 404) { err = ESP_ERR_NOT_FOUND; break; }
            fails++;
            continue;
        }
        if (rangeDone) {
            // Fecha ANTES do loop de leitura: sem isto o CORPO do 416 (pagina
            // de erro do servidor) era lido como firmware, hasheado e gravado
            // alem do total — o SHA "nao conferia" e um download ja completo
            // era jogado fora. written == total e o stream esta inteiro.
            esp_http_client_cleanup(cli);
            done = true;
            break;
        }
        if (status == 200) {
            skip = written;
            if (len > 0) total = len;
        } else if (len > 0) {
            if (total < 0) {
                total = (int64_t)written + len;  // 206 honesto: falta exatamente len
            } else if ((int64_t)len > total - (int64_t)written) {
                // 206 "atrasado": corpo maior que o que faltava gravar — o
                // servidor comecou antes do byte pedido; pula o trecho ja
                // gravado (mesma cura do 200 sem Range)
                skip = (size_t)((int64_t)len - (total - (int64_t)written));
            }
        }
        bool progressed = false;
        for (;;) {
            feedWatchdog();  // read + esp_ota_write nunca deixam a task bloquear: alimenta por chunk
            int n = esp_http_client_read(cli, buf, kBuf);
            if (n < 0) { err = ESP_FAIL; break; }  // conexao caiu: retoma
            if (n == 0) {
                // fim do corpo: completo se bateu o tamanho (ou se o
                // servidor nao informou e a conexao fechou limpa)
                if (esp_http_client_is_complete_data_received(cli) &&
                    (total < 0 || (int64_t)written >= total)) done = true;
                else err = ESP_FAIL;
                break;
            }
            const char* data = buf;
            if (skip > 0) {  // pula o que ja esta gravado (servidor sem Range)
                size_t k = (size_t)n < skip ? (size_t)n : skip;
                skip -= k;
                data += k;
                n -= (int)k;
                if (n == 0) continue;
            }
            const bool taken = delta != nullptr ? delta->feed((const uint8_t*)data, (size_t)n)
                                                : slot.write(data, (size_t)n);
            if (!taken) {
                fatal = true;
                err = slot.err != ESP_OK ? slot.err : ESP_ERR_INVALID_RESPONSE;
                break;
            }
            written += (size_t)n;
            progressed = true;
            if (total > 0 && onProgress != nullptr) {
                int pct = (int)((int64_t)written * 100 / total);
                if (pct > 100) pct = 100;  // servidor que manda a mais nao passa de 100%
                if (pct != lastPct) {
                    lastPct = pct;
                    onProgress(pct);
                }
            }
        }
        esp_http_client_cleanup(cli);
        // falhas SEGUIDAS sem progresso: conexao que andou e caiu zera a conta
        if (!done && !fatal) fails = progressed ? 1 : fails + 1;
    }
    free(buf);
    if (done && (delta == nullptr || delta->finished())) {
        ESP_LOGI("celer.ota", "%u bytes baixados, %u gravados", (unsigned)written, (unsigned)slot.written);
        return true;
    }
    if (conns >= kMaxConns)
        ESP_LOGE("celer.ota", "download nao fecha apos %d conexoes "
                 "(servidor entregando migalhas com progresso?)", conns);
    setOtaError("download", err);
    return false;
}

}  // namespace

bool OtaManager::performUpdate(const std::string& firmwareUrl, void (*onProgress)(int percent)) {
    // Mesma guarda do check: instalar com um check em voo briga pelo TLS/RAM
    bool freeSlot = false;
    if (!s_busy.compare_exchange_strong(freeSlot, true)) {
        lastError = "OTA failed: verificacao/instalacao em curso";
        ESP_LOGE("celer.ota", "%s", lastError.c_str());
        return false;
    }
    const bool ok = runUpdate(firmwareUrl, onProgress);
    s_busy = false;
    return ok;
}

bool OtaManager::runUpdate(const std::string& firmwareUrl, void (*onProgress)(int percent)) {
    lastError = "";

    // Hash do manifesto so vale para a URL que o check ofertou; um
    // performUpdate direto (sem check) nao herda hash de outro firmware.
    const std::string expectedSha =
        (firmwareUrl == info.firmwareUrl) ? info.firmwareSha256 : std::string();
    if (expectedSha.empty() && kstr::startsWith(firmwareUrl, "https://")) {
        lastError = "OTA failed: firmware_sha256 ausente no manifesto";
        ESP_LOGE("celer.ota", "%s", lastError.c_str());
        return false;
    }
    // A assinatura so vale para a URL que o check verificou; HTTPS direto
    // (sem check) ja cai no hash ausente acima. Rejeitar aqui fecha o
    // caminho de um manifesto com hash valido e assinatura ruim.
    if (firmwareUrl == info.firmwareUrl &&
        (info.rejected ||
         (kstr::startsWith(firmwareUrl, "https://") && !info.manifestVerified))) {
        lastError = "OTA failed: manifesto sem assinatura valida";
        ESP_LOGE("celer.ota", "%s", lastError.c_str());
        return false;
    }

    if (!urlSchemeAllowed(firmwareUrl)) {
        lastError = HTTP_BLOCKED_MSG;
        ESP_LOGE("celer.ota", "%s (url: %s)", HTTP_BLOCKED_MSG, firmwareUrl.c_str());
        return false;
    }
    if (!OtaGuard::acquire()) {  // celerctl/upload web gravando o slot agora
        lastError = "OTA failed: outra gravacao OTA em curso (celerctl/web?)";
        ESP_LOGE("celer.ota", "%s", lastError.c_str());
        return false;
    }
    // 1a tentativa: so a diferenca para a imagem em execucao. Exige o hash do
    // manifesto (assinado no hub), que decide se o resultado pode dar boot.
    // Qualquer problema cai na imagem completa, o caminho de sempre.
    bool ok = false;
    if (OtaTarget::inPlace()) {
        // Slot unico: nao ha onde por a imagem completa. O pacote traz os
        // proprios hashes e, vindo do hub, a assinatura. Ele leva a proxima
        // versao publicada para ESTA base, que pode ser um degrau.
        const std::string none;
        const std::string url = OtaTarget::url(firmwareUrl);
        OtaSlot slot(none);
        slot.signedOnly = kstr::startsWith(url, "https://");
        if (!slot.begin()) setOtaError("begin", slot.err);
        else ok = download(url, slot, nullptr, onProgress) && slot.finish();
        OtaGuard::release();
        return ok;
    }
    if (!expectedSha.empty()) {
        OtaSlot slot(expectedSha);
        DeltaJob job(slot);
        ok = job.delta != nullptr &&
             download(job.url(firmwareUrl), slot, job.delta, onProgress) && slot.finish();
        if (!ok) ESP_LOGW("celer.ota", "sem delta utilizavel: baixando a imagem completa");
    }
    if (!ok) {
        lastError = "";
        OtaSlot slot(expectedSha);
        if (!slot.begin()) setOtaError("begin", slot.err);
        else ok = download(firmwareUrl, slot, nullptr, onProgress) && slot.finish();
    }
    OtaGuard::release();
    return ok;
}

// ========================= Verificacao automatica ==========================
// A POLITICA (quando checar, quando notificar) migraram para o servico JS
// do app "Nucleo" (data/apps/Nucleo/service.js + policy.js, API 42): o
// update.json vem pelo System.otaCheck (o fetch nativo de sempre, task de
// 16 KB) e a notificacao 1x por versao e do proprio servico (Storage
// "noted_ver"). Quem sobrou aqui e so o gate: checkBusy() para o servico
// nao disparar check em cima do check manual/OTA em curso.

bool OtaManager::checkBusy() {
    return s_busy || s_taskRunning;
}
