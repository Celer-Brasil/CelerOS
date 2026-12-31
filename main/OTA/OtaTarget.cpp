#include "OtaTarget.h"

#if CONFIG_CELEROS_OTA_INPLACE

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_partition.h>
#include <esp_task_wdt.h>
#include <psa/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../components/LovyanGFX/src/lgfx/utility/lgfx_miniz.h"

#define IP_TINFL lgfx_tinfl_decompressor
#define ip_tinfl_init(r) lgfx_tinfl_init(r)
static int ip_tinfl(IP_TINFL* r, const uint8_t* in, size_t* inLen, uint8_t* base, uint8_t* out, size_t* outLen) {
    return (int)lgfx_tinfl_decompress(r, in, inLen, base, out, outLen, TINFL_FLAG_HAS_MORE_INPUT);
}
#include "OtaInPlace.h"

namespace {

// Cabecalho do pacote. A assinatura cobre os campos anteriores a ela; o blob
// (ida + volta) e o resultado do ensaio entram pelos hashes.
struct Package {
    char magic[4];       // "CUP1"
    uint32_t reserved;   // 0
    uint8_t base[32];    // SHA-256 anexado a imagem em execucao
    uint8_t target[32];  // idem, da imagem nova
    uint8_t emitted[32]; // SHA-256 dos setores novos na ordem dos passos
    uint8_t blob[32];    // SHA-256 de ida + volta
    IpDelta fwd, rev;
    uint8_t signature[64];  // ECDSA P-256 r||s
};
static_assert(sizeof(Package) == 232 && sizeof(Package) % 4 == 0, "cabecalho do pacote");

const char* const TAG = "celer.ota";
constexpr esp_ota_handle_t kHandle = 0xCE1E;

// Um pacote por vez: o OtaGuard ja serializa os escritores.
struct Job {
    Package pkg;
    size_t got;       // bytes recebidos, com o cabecalho
    size_t erased;    // fim da area ja apagada
    uint8_t tail[4];  // a flash so aceita multiplos de 4
    psa_hash_operation_t sha;
    bool approved;
};
Job* s_job = nullptr;

const esp_partition_t* app() { return esp_ota_get_running_partition(); }

const esp_partition_t* upd() {
    static const esp_partition_t* p = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)CONFIG_CELEROS_OTA_INPLACE_SUBTYPE, nullptr);
    return p;
}

bool ioRead(void*, int area, uint32_t off, void* dst, uint32_t n) {
    return esp_partition_read(area ? upd() : app(), off, dst, n) == ESP_OK;
}
bool ioWrite(void*, int area, uint32_t off, const void* src, uint32_t n) {
    return area == 1 && esp_partition_write(upd(), off, src, n) == ESP_OK;
}
bool ioErase(void*, int area, uint32_t off) {
    return area == 1 && esp_partition_erase_range(upd(), off, IP_SECTOR) == ESP_OK;
}
bool ioEmit(void* ctx, const uint8_t* data, uint32_t n) {
    return psa_hash_update((psa_hash_operation_t*)ctx, data, n) == PSA_SUCCESS;
}
void ioTick(void*) {
    if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
}
IpIo io() { return {nullptr, ioRead, ioWrite, ioErase, nullptr, ioTick, app()->size, upd()->size}; }

bool hashIs(psa_hash_operation_t* op, const uint8_t want[32]) {
    uint8_t got[32];
    size_t len = 0;
    return psa_hash_finish(op, got, sizeof(got), &len) == PSA_SUCCESS && len == 32 && memcmp(got, want, 32) == 0;
}

bool signatureOk(const Package& p) {
    uint8_t digest[32];
    size_t len = 0;
    return psa_hash_compute(PSA_ALG_SHA_256, (const uint8_t*)&p, offsetof(Package, signature), digest, 32, &len) ==
               PSA_SUCCESS &&
           otaSignatureOk(digest, p.signature);
}

// Reconstroi a imagem nova inteira na RAM, setor a setor, sem gravar: o
// bootloader so recebe um pacote que ja deu certo nesta placa.
bool rehearse(const Package& p) {
    IpWork* w = (IpWork*)heap_caps_malloc(sizeof(IpWork), MALLOC_CAP_8BIT);
#if CONFIG_ESP32_IRAM_AS_8BIT_ACCESSIBLE_MEMORY
    if (w == nullptr) w = (IpWork*)heap_caps_malloc(sizeof(IpWork), MALLOC_CAP_IRAM_8BIT);
#endif
    if (w == nullptr) {
        ESP_LOGE(TAG, "sem RAM para o ensaio");
        return false;
    }
    psa_hash_operation_t sha = PSA_HASH_OPERATION_INIT;
    IpIo dry = io();
    dry.ctx = &sha;
    dry.emit = ioEmit;
    const bool ok = psa_hash_setup(&sha, PSA_ALG_SHA_256) == PSA_SUCCESS && ip_apply(w, &dry, &p.fwd, 0) &&
                    hashIs(&sha, p.emitted);
    psa_hash_abort(&sha);
    free(w);
    return ok;
}

}  // namespace

namespace OtaTarget {

bool inPlace() { return upd() != nullptr; }

const esp_partition_t* partition() { return inPlace() ? upd() : esp_ota_get_next_update_partition(nullptr); }

esp_err_t begin(const esp_partition_t* part, esp_ota_handle_t* out) {
    if (!inPlace()) return esp_ota_begin(part, OTA_SIZE_UNKNOWN, out);
    if (pending()) return ESP_ERR_OTA_ROLLBACK_INVALID_STATE;  // o pacote atual ainda pode ser desfeito
    abort(kHandle);
    s_job = (Job*)heap_caps_calloc(1, sizeof(Job), MALLOC_CAP_8BIT);
    if (s_job == nullptr) return ESP_ERR_NO_MEM;
    s_job->sha = PSA_HASH_OPERATION_INIT;
    if (psa_crypto_init() != PSA_SUCCESS || psa_hash_setup(&s_job->sha, PSA_ALG_SHA_256) != PSA_SUCCESS) {
        abort(kHandle);
        return ESP_FAIL;
    }
    // Desarma o pacote anterior e limpa os dois diarios
    const esp_err_t e = esp_partition_erase_range(upd(), 0, IP_BLOB_OFF);
    if (e != ESP_OK) {
        abort(kHandle);
        return e;
    }
    s_job->erased = IP_BLOB_OFF;
    *out = kHandle;
    return ESP_OK;
}

esp_err_t write(esp_ota_handle_t h, const void* data, size_t n) {
    if (!inPlace()) return esp_ota_write(h, data, n);
    Job* j = s_job;
    if (j == nullptr) return ESP_ERR_INVALID_STATE;
    const uint8_t* p = (const uint8_t*)data;
    if (j->got < sizeof(Package)) {
        size_t k = sizeof(Package) - j->got;
        if (k > n) k = n;
        memcpy((uint8_t*)&j->pkg + j->got, p, k);
        j->got += k, p += k, n -= k;
        if (j->got < sizeof(Package)) return ESP_OK;
        uint8_t id[32];
        // Imagem completa (0xE9) ou pacote de outra versao: recusa ja aqui
        if (memcmp(j->pkg.magic, "CUP1", 4) != 0 || j->pkg.reserved != 0) return ESP_ERR_OTA_VALIDATE_FAILED;
        if (esp_partition_get_sha256(app(), id) != ESP_OK || memcmp(id, j->pkg.base, 32) != 0)
            return ESP_ERR_INVALID_VERSION;
    }
    if (n == 0) return ESP_OK;
    if (psa_hash_update(&j->sha, p, n) != PSA_SUCCESS) return ESP_FAIL;
    size_t off = IP_BLOB_OFF + (j->got - sizeof(Package));
    if (n > upd()->size - off) return ESP_ERR_INVALID_SIZE;
    j->got += n;
    while (j->erased < off + n) {
        const esp_err_t e = esp_partition_erase_range(upd(), j->erased, IP_SECTOR);
        if (e != ESP_OK) return e;
        j->erased += IP_SECTOR;
    }
    while (n > 0) {
        if (off % 4 == 0 && n >= 4) {
            const size_t k = n & ~(size_t)3;
            const esp_err_t e = esp_partition_write(upd(), off, p, k);
            if (e != ESP_OK) return e;
            off += k, p += k, n -= k;
            continue;
        }
        j->tail[off % 4] = *p++;
        off++, n--;
        // Palavra incompleta fica em FF no resto: completar depois so baixa bits
        uint8_t word[4] = {0xFF, 0xFF, 0xFF, 0xFF};
        memcpy(word, j->tail, (off - 1) % 4 + 1);
        const esp_err_t e = esp_partition_write(upd(), (off - 1) & ~(size_t)3, word, 4);
        if (e != ESP_OK) return e;
    }
    return ESP_OK;
}

esp_err_t end(esp_ota_handle_t h, bool signedOnly) {
    if (!inPlace()) return esp_ota_end(h);
    Job* j = s_job;
    if (j == nullptr) return ESP_ERR_INVALID_STATE;
    const Package& p = j->pkg;
    esp_err_t e = ESP_OK;
    if (j->got < sizeof(Package) || p.fwd.off != 0 || p.rev.off != p.fwd.len ||
        (uint64_t)p.fwd.len + p.rev.len != j->got - sizeof(Package) || p.rev.targetLen != p.fwd.baseLen ||
        p.rev.baseLen != p.fwd.targetLen || !hashIs(&j->sha, p.blob))
        e = ESP_ERR_INVALID_SIZE;
    else if (signedOnly && !signatureOk(p))
        e = ESP_ERR_OTA_VALIDATE_FAILED;
    else if (!rehearse(p))
        e = ESP_ERR_INVALID_CRC;
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "pacote recusado: %s", esp_err_to_name(e));
        abort(h);
        return e;
    }
    j->approved = true;
    return ESP_OK;
}

void abort(esp_ota_handle_t h) {
    if (!inPlace()) {
        esp_ota_abort(h);
        return;
    }
    if (s_job != nullptr) psa_hash_abort(&s_job->sha);
    free(s_job);
    s_job = nullptr;
}

esp_err_t activate(const esp_partition_t* part) {
    if (!inPlace()) return esp_ota_set_boot_partition(part);
    if (s_job == nullptr || !s_job->approved) return ESP_ERR_INVALID_STATE;
    IpControl c = {{'C', 'I', 'P', '1'}, s_job->pkg.fwd, s_job->pkg.rev, 0};
    c.crc = ip_crc(&c, offsetof(IpControl, crc));
    abort(kHandle);
    const esp_err_t e = esp_partition_write(upd(), 0, &c, sizeof(c));
    IpControl r;
    const IpIo i = io();
    return e != ESP_OK ? e : ip_control(&i, &r) ? ESP_OK : ESP_FAIL;
}

bool pending() {
    if (!inPlace()) return false;
    const IpIo i = io();
    IpControl c;
    return ip_control(&i, &c) && ip_phase(&i, IP_TRIAL) && !ip_phase(&i, IP_CONFIRMED) && !ip_phase(&i, IP_REV_DONE);
}

void confirm() {
    if (!pending()) return;
    const IpIo i = io();
    ip_set(&i, IP_CONFIRMED);
}

std::string url(const std::string& firmwareUrl) {
    uint8_t id[32];
    if (esp_partition_get_sha256(app(), id) != ESP_OK) return "";
    char name[32];
    size_t k = snprintf(name, sizeof(name), "inplace/");
    for (int i = 0; i < 8; i++) k += snprintf(name + k, sizeof(name) - k, "%02x", id[i]);
    return firmwareUrl.substr(0, firmwareUrl.rfind('/') + 1) + name + ".bin";
}

}  // namespace OtaTarget

#endif  // CONFIG_CELEROS_OTA_INPLACE
