#include "JSBindings.h"
#include "../Bluetooth/BtAudio.h"

duk_ret_t JSBindings::js_btAudio(duk_context* ctx) {
    const char* op = duk_require_string(ctx, 0);
    const char* addr = duk_get_string_default(ctx, 1, "");
    BtAudio::State state;
    bool ok = BtAudio::command(op, addr, state);
    auto put = [ctx](const char* key, const char* value) {
        duk_push_string(ctx, value);
        duk_put_prop_string(ctx, -2, key);
    };
    duk_push_object(ctx);
    duk_push_boolean(ctx, ok);
    duk_put_prop_string(ctx, -2, "ok");
    put("phase", state.phase);
    put("err", state.error);
    put("addr", state.active.addr);
    put("name", state.active.name);
    duk_push_array(ctx);
    for (int i = 0; i < state.count; ++i) {
        duk_push_object(ctx);
        put("addr", state.peers[i].addr);
        put("name", state.peers[i].name);
        duk_put_prop_index(ctx, -2, i);
    }
    duk_put_prop_string(ctx, -2, "peers");
    return 1;
}
