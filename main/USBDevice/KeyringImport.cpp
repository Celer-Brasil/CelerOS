#include "CelerShell.h"
#include "../Utils/Keyring.h"
#include "psa/crypto.h"
#include "esp_timer.h"
#include <mutex>
#include <cstring>
#include <cstdio>

// O HostLink pareado autentica o cliente mas nao cifra o TCP. O envelope
// protege contra escuta passiva. A identidade do aparelho ainda depende
// do canal de bancada (USB ou rede local confiavel).
namespace {
std::mutex lock;
psa_key_id_t pending = 0;
int64_t expires = 0;
constexpr uint8_t info[] = "CelerOS/Keyring/1";
constexpr char path[] = "/local/keyring.box";

bool begin(CelerShell::PrintFn print, void* ctx) {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&a, 256);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&a, PSA_ALG_ECDH);
    uint8_t pub[65];
    size_t n;
    if (psa_generate_key(&a, &pending) != PSA_SUCCESS ||
        psa_export_public_key(pending, pub, sizeof(pub), &n) != PSA_SUCCESS || n != sizeof(pub)) return false;
    char hex[131];
    for (size_t i = 0; i < n; ++i) snprintf(hex + 2*i, 3, "%02x", pub[i]);
    expires = esp_timer_get_time() + 60000000;
    print(ctx, "KEYRING1 %s\r\n", hex);
    return true;
}

// pub P-256 | nonce | AES-256-GCM(nome NUL url NUL token) com HKDF-SHA256.
bool unpack(psa_key_id_t id, uint8_t* plain, size_t cap) {
    uint8_t box[560];
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    size_t n = fread(box, 1, sizeof(box), file);
    fclose(file);
    std::remove(path);
    if (n < 97 || n == sizeof(box) || !id || esp_timer_get_time() > expires) return false;
    uint8_t secret[32];
    size_t len;
    if (psa_raw_key_agreement(PSA_ALG_ECDH, id, box, 65, secret, sizeof(secret), &len) != PSA_SUCCESS)
        return false;
    psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&a, 256);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&a, PSA_ALG_GCM);
    psa_key_id_t aes = 0;
    bool ok = psa_key_derivation_setup(&op, PSA_ALG_HKDF(PSA_ALG_SHA_256)) == PSA_SUCCESS &&
        psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT, box+65, 12) == PSA_SUCCESS &&
        psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SECRET, secret, len) == PSA_SUCCESS &&
        psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_INFO, info, sizeof(info)-1) == PSA_SUCCESS;
    uint8_t key[32];
    ok = ok && psa_key_derivation_output_bytes(&op, key, sizeof(key)) == PSA_SUCCESS &&
        psa_import_key(&a, key, sizeof(key), &aes) == PSA_SUCCESS;
    psa_key_derivation_abort(&op);
    explicit_bzero(secret, sizeof(secret));
    explicit_bzero(key, sizeof(key));
    if (!ok) return false;
    ok = psa_aead_decrypt(aes, PSA_ALG_GCM, box+65, 12, info, sizeof(info)-1,
                          box+77, n-77, plain, cap-1, &len) == PSA_SUCCESS;
    psa_destroy_key(aes);
    if (!ok) return false;
    plain[len] = 0;
    const char* name = (char*)plain;
    const char* end = name + len;
    const char* url = name + strlen(name) + 1;
    if (url >= end) return false;
    const char* token = url + strlen(url) + 1;
    return token < end && token + strlen(token) == end && Keyring::save(name, url, token);
}
}

int cmdKeyring(int argc, char** argv, CelerShell::PrintFn print, void* ctx) {
    std::lock_guard<std::mutex> guard(lock);
    psa_key_id_t old = pending;
    pending = 0;
    bool ok = false;
    if (argc == 2 && !strcmp(argv[1], "begin")) {
        ok = begin(print, ctx);
    } else if (argc == 2 && !strcmp(argv[1], "import")) {
        uint8_t plain[480];
        ok = unpack(old, plain, sizeof(plain));
        explicit_bzero(plain, sizeof(plain));
        if (ok) print(ctx, "KEYRING OK\r\n");
    }
    if (old) psa_destroy_key(old);
    if (!ok) print(ctx, "chaveiro: falha (use tools/keyring.py)\r\n");
    return ok ? 0 : 1;
}
