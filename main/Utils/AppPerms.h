#pragma once

/**
 * @file AppPerms.h
 * @brief Capabilities declaradas no app.json (F4), header-only e testável
 * no host (F5). Extraído do JSBindings.h para o CI não puxar headers do
 * Duktape.
 */

#include <string>
#include <cstdint>
#include "AppManifest.h"

namespace celer {

enum AppPerm : uint32_t {
    PERM_FS     = 1u << 0,
    PERM_NET    = 1u << 1,
    PERM_GPIO   = 1u << 2,
    PERM_SYSTEM = 1u << 3,   // restart/factoryReset/OTA/web/wifiConnect
    PERM_MIC    = 1u << 4,   // gravacao de microfone (Mic.*, API 19)
    PERM_CAMERA = 1u << 5,   // captura de camera (Camera.*, API 35)
    PERM_USB    = 1u << 6,   // USB Host cru (USB.*, API 48)
    PERM_INPUT  = 1u << 7,   // ler/injetar teclado e mouse (Input.*, API 48)
    PERM_ALL    = 0xFFFFFFFFu,
};

// Compat: app.json SEM "permissions" ganha so as capabilities que existiam
// antes da API 48. USB/input sao poderosas demais para herdar em silencio
// (um app antigo sem declaracao passaria a falar com qualquer USB); quem
// quer o recurso declara explicitamente e o launcher pede consentimento.
constexpr uint32_t PERM_LEGACY = PERM_ALL & ~(PERM_USB | PERM_INPUT);

// "permissions": ["fs","net","gpio","system","mic","camera","usb","input"]
// — campo ausente (ou array mal formado) = PERM_LEGACY (compat; o
// consentimento do launcher pede as seis antigas). Array VALIDO sem nenhuma
// capability conhecida ("[]") = nenhuma: e o que o autor quis dizer — antes
// virava PERM_ALL.
inline uint32_t parsePermissions(const std::string& appJson) {
    static constexpr app_manifest_detail::Flag flags[] = {
        {"fs", PERM_FS}, {"net", PERM_NET}, {"gpio", PERM_GPIO}, {"system", PERM_SYSTEM},
        {"mic", PERM_MIC}, {"camera", PERM_CAMERA}, {"usb", PERM_USB}, {"input", PERM_INPUT},
        {nullptr, 0}
    };
    return app_manifest_detail::arrayFlags(appJson, "permissions", flags, PERM_LEGACY);
}

// Um dialogo pendente so autoriza o conjunto mostrado. A revogacao de
// uma concessao anterior tambem muda o que precisa ser perguntado.
inline bool matchesConsent(const std::string& shownPkg, uint32_t shown,
                           const std::string& pkg, uint32_t declared, uint32_t granted) {
    return shownPkg == pkg && shown == (declared & ~granted);
}

}  // namespace celer
