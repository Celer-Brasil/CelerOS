#pragma once
#include "../../tools/native/common/celer_app.h"
#include "../Hardware/InputBus.h"

// Sem opt-in, nao drenar a fila do launcher e dos demais consumidores.
// A permissao vem do executor, nunca dos campos que o aplicativo escreve.
static inline void nativeInput(CelerAppFrameInput& api, bool allowed) {
    api.inputAbi = allowed ? CELER_APP_INPUT_V1 : 0;
    api.keyCount = 0;
    api.pad = {};
    if (!allowed || api.requestInput != CELER_APP_INPUT_V1) return;
    InputBus::KeyEvent event;
    while (api.keyCount < sizeof(api.keys) / sizeof(api.keys[0]) && InputBus::popKey(event)) {
        api.keys[api.keyCount++] = {event.usage, event.mods, uint8_t(event.down), 0};
    }
    auto pad = InputBus::pad();
    api.pad = {pad.seq, pad.buttons, pad.dpad, pad.lx, pad.ly, pad.rx, pad.ry, {}};
}
