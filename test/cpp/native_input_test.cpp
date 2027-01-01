#include <cassert>
#include <cstddef>
#include "../../main/Runtime/NativeInput.h"

static unsigned count, reports;
bool InputBus::popKey(KeyEvent& k) {
    k = {uint8_t(count+4),2,(count&1)==0};
    ++count;
    return true; // Even a continuously replenished queue must be bounded.
}
InputBus::PadState InputBus::pad() {
    ++reports;
    return {6,1,-110,98,30,-70,123};
}

int main() {
    static_assert(offsetof(CelerAppFrameInput,transfers)==0);
    static_assert(sizeof(CelerAppKey)==4 && sizeof(CelerAppPad)==16);
    CelerAppFrameInput api{};
    nativeInput(api,true);
    assert(api.inputAbi==CELER_APP_INPUT_V1 && !api.keyCount && !count && !reports);
    api.requestInput=api.inputAbi;
    nativeInput(api,false);
    assert(!api.inputAbi && !api.keyCount && !count && !reports);
    nativeInput(api,true);
    assert(count==16 && api.keyCount==16 && reports==1);
    assert(api.keys[0].usage==4 && api.keys[0].mods==2 && api.keys[0].down);
    assert(api.keys[15].usage==19 && !api.keys[15].down);
    assert(api.pad.seq==123 && api.pad.buttons==6 && api.pad.dpad==1);
    assert(api.pad.lx==-110 && api.pad.ly==98 && api.pad.rx==30 && api.pad.ry==-70);
    nativeInput(api,false);
    assert(!api.pad.seq && !api.keyCount && count==16 && reports==1);
}
