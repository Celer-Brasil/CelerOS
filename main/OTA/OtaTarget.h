#pragma once
/**
 * @file OtaTarget.h
 * @brief Destino de uma atualizacao: slot inativo (A/B) ou pacote in-place.
 *
 * Os tres escritores (hub, celerctl, web) usam estas funcoes no lugar das
 * esp_ota_*. Placa com a particao "update" (slot unico) recebe um PACOTE de
 * delta (tools/ota_inplace.py) e o bootloader o aplica; as outras recebem a
 * imagem, como sempre. O mesmo binario serve aos dois: decide a tabela de
 * particoes gravada na placa.
 */
#include <esp_ota_ops.h>
#include <stdint.h>

#include <string>

/** ECDSA P-256 (r||s) contra a chave publica do firmware (OtaManager.cpp). */
bool otaSignatureOk(const uint8_t digest[32], const uint8_t sig[64]);

namespace OtaTarget {

#if CONFIG_CELEROS_OTA_INPLACE

/** Placa de slot unico? */
bool inPlace();
const esp_partition_t* partition();
esp_err_t begin(const esp_partition_t* part, esp_ota_handle_t* out);
esp_err_t write(esp_ota_handle_t h, const void* data, size_t n);
/** Confere tudo sem tocar no firmware. signedOnly: exige a assinatura. */
esp_err_t end(esp_ota_handle_t h, bool signedOnly = false);
void abort(esp_ota_handle_t h);
/** Marca o que o end() aprovou para o proximo boot. */
esp_err_t activate(const esp_partition_t* part);
/** Boot de teste ainda sem confirmacao (equivale ao PENDING_VERIFY). */
bool pending();
void confirm();
/** "<pasta>/inplace/<16 hex da imagem em execucao>.bin" */
std::string url(const std::string& firmwareUrl);

#else

inline bool inPlace() { return false; }
inline const esp_partition_t* partition() { return esp_ota_get_next_update_partition(nullptr); }
inline esp_err_t begin(const esp_partition_t* part, esp_ota_handle_t* out) {
    return esp_ota_begin(part, OTA_SIZE_UNKNOWN, out);
}
inline esp_err_t write(esp_ota_handle_t h, const void* data, size_t n) { return esp_ota_write(h, data, n); }
inline esp_err_t end(esp_ota_handle_t h, bool = false) { return esp_ota_end(h); }
inline void abort(esp_ota_handle_t h) { esp_ota_abort(h); }
inline esp_err_t activate(const esp_partition_t* part) { return esp_ota_set_boot_partition(part); }
inline bool pending() { return false; }
inline void confirm() {}
inline std::string url(const std::string& u) { return u; }

#endif

}  // namespace OtaTarget
