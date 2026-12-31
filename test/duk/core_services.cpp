// Servicos reais com perifericos de host. A mesma fila atende os dois pumps.
#include <atomic>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <new>
#include <string_view>
#include <sys/stat.h>
#include <thread>
#include "duktape.h"
#include "../../main/Hardware/InputBus.h"
#include "../../main/Kernel/DeviceStats.h"
#include "../../main/Kernel/Notifications.h"
#include "../../main/Utils/GbProto.h"
#include "../../main/Utils/Settings.h"

using portMUX_TYPE = std::mutex;
#define portMUX_INITIALIZER_UNLOCKED {}
#define portENTER_CRITICAL(m) (m)->lock()
#define portEXIT_CRITICAL(m) (m)->unlock()
#define CONFIG_CELEROS_UI 0
namespace Backlight { void noteActivity() {} }
namespace LauncherUI {
std::atomic<int> exits{0};
bool appRunning() { return true; }
void requestAppExit() { ++exits; }
}
#include "InputBus.inc"
namespace DeviceStats {
#include "frames.inc"
}

static void checkPumps() {
    InputBus::PadState pad;
    pad.buttons = 1u << 10;
    InputBus::pushPad(pad);
    const auto pump = [](bool app) {
        for (int i = 0; i < 10000; ++i) {
            InputBus::sysTick(app);
            DeviceStats::notePresent(10, app);
            DeviceStats::noteLoopIter(3, 8);
            DeviceStats::noteKuiFrame(7, 2, app);
        }
    };
    std::thread ui(pump, false), js(pump, true);
    DeviceStats::Snapshot f{};
    for (int i = 0; i < 10000; ++i) {
        DeviceStats::readFrames(f);
        assert(f.uiFrameUs == f.uiPresents * 10 && f.uiFrames <= f.uiPresents);
        assert(f.loopBusyUs * 8 == f.loopTotalUs * 3);
        assert(f.kuiComposeUs == f.kuiPresents * 7 && f.kuiPartPushUs == f.kuiPartial * 2);
    }
    ui.join();
    js.join();
    DeviceStats::readFrames(f);
    assert(f.kuiFull == 10000 && f.kuiPartial == 10000 && f.kuiMaxUs == 9);
    assert(f.uiPresents == 20000 && f.uiFrames == 10000 && f.uiFrameUsMax == 10);
    assert(LauncherUI::exits == 1);
    InputBus::pushPad({});
    InputBus::sysTick(true);
    InputBus::pushPad(pad);
    InputBus::sysTick(false);
    assert(LauncherUI::exits == 2);
}

static uint32_t nowMs, reads;
static uint32_t millis() { ++reads; return nowMs; }
using StaticSemaphore_t = std::mutex;
using SemaphoreHandle_t = std::mutex*;
#define xSemaphoreCreateMutexStatic(m) (m)
#define xSemaphoreTake(m, timeout) (m)->lock()
#define xSemaphoreGive(m) (m)->unlock()
namespace CelerSettings {
static std::map<std::string, std::string> kv;
static bool fail;
static int writes;
bool set(const char* key, const char* val) {
    ++writes;
    if (fail) return false;
    kv[key] = val;
    return true;
}
std::string get(const char* key, const char* def) { return kv.count(key) ? kv[key] : def; }
void migrateLegacy() {}
}
#include "Settings.inc"

static void checkSettings() {
    using namespace Settings;
    using namespace CelerSettings;
    tick();
    assert(!reads && !writes);
    assert(!setIntDebounced("1234567890123456", 2) && !setIntDebounced("", 4));
    nowMs = UINT32_MAX - 250;
    for (int i = 0; i < 500; ++i) assert(setIntDebounced("brightness", i, 500));
    tick();
    nowMs += 300;
    tick();
    assert(!writes);
    fail = true;
    nowMs += 200;
    tick();
    assert(writes == 1 && kv.empty());
    fail = false;
    nowMs += 4800;
    tick();
    assert(writes == 1);
    nowMs += 200;
    tick();
    assert(writes == 2 && kv["brightness"] == "100");
    assert(setIntDebounced("volume", 30) && setInt("volume", 85));
    flush();
    assert(writes == 3 && kv["volume"] == "85");
    for (int i = 0; i < 9; ++i) assert(setIntDebounced(("k" + std::to_string(i)).c_str(), i));
    assert(writes == 4 && kv["k8"] == "8");
    flush();
    assert(writes == 12 && kv["k0"] == "0");
}

static int failAt = -1, blocks;
static void* allocateTest(size_t n) {
    if (failAt == 0) return nullptr;
    if (failAt > 0) --failAt;
    ++blocks;
    return malloc(n);
}
static void releaseTest(void* p) {
    if (p) --blocks;
    free(p);
}
static bool ioError;
static std::string disk;
static FILE* openHistory(const char*, const char*) {
    if (disk.empty()) { errno = ENOENT; return nullptr; }
    FILE* f = tmpfile();
    assert(f && fwrite(disk.data(), 1, disk.size(), f) == disk.size());
    rewind(f);
    return f;
}
namespace FileSystem {
bool deleteFile(const char*) {
    if (ioError) { errno = EIO; return false; }
    disk.clear();
    return true;
}
bool writeFileAtomic(const char*, const void* buf, size_t len) {
    if (ioError) return false;
    disk.assign(static_cast<const char*>(buf), len);
    return true;
}
}
namespace ScreenPower { void beep() {} }
#define ESP_LOGW(...) ((void)0)
#define celer_log_printf(...) ((void)0)
#define CONFIG_SPIRAM 0
#define malloc allocateTest
#define free releaseTest
#define fopen openHistory
#include "Notifications.inc"
#undef fopen
#undef free
#undef malloc

extern "C" duk_bool_t celer_exec_timeout_check(void*) { return 0; }
namespace JSBindings { duk_ret_t js_notifications(duk_context*); }
static bool throwJs;
static void putNum(duk_context* c, const char* k, double n) {
    duk_push_number(c, n);
    duk_put_prop_string(c, -2, k);
}
static void putStr(duk_context* c, const char* k, const char* s) {
    if (throwJs) duk_error(c, DUK_ERR_ERROR, "falha simulada");
    duk_push_string(c, s);
    duk_put_prop_string(c, -2, k);
}
static void putBool(duk_context* c, const char* k, bool v) {
    duk_push_boolean(c, v);
    duk_put_prop_string(c, -2, k);
}
#include "notifications_js.inc"

static void checkJs() {
    duk_context* c = duk_create_heap_default();
    duk_push_c_lightfunc(c, JSBindings::js_notifications, 0, 0, 0);
    duk_put_global_string(c, "list");
    const int live = blocks;
    assert(duk_peval_string(c, "var a=list(); a.length===2 && a[0].title==='antiga' && "
        "a[0].read && a[1].msg==='texto' && !a[1].read && a[1].src==='phone:app'") == 0);
    assert(duk_get_boolean(c, -1));
    duk_pop(c);
    throwJs = true;
    assert(duk_peval_string(c, "list()") != 0);
    throwJs = false;
    duk_pop(c);
    assert(blocks == live);
    duk_destroy_heap(c);
}

static void checkNotes() {
    using namespace Notifications;
    setDnd(true);
    disk = "1|antiga|oi\r\n2|longa|" + std::string(600, '|') + "\n3|nova|texto|phone:app|9|0";
    disk.insert(0, std::string("0|x|y\0z\n", 8));
    failAt = 2;  // linha e primeira entrada cabem, segunda nao
    Snapshot view;
    assert(!view.load() && !blocks);
    failAt = -1;
    assert(unread() == 1 && blocks == 2);
    checkJs();
    failAt = 0;
    assert(!view.load(Snapshot::Mode::OpenCenter) && unread() == 1);
    push("perdida", "", "", 9);
    failAt = -1;
    assert(view.load(Snapshot::Mode::LatestUnread) && view.size() == 1);
    assert(!strcmp(view[0].title, "nova") && view.unreadCount() == 1);
    nowMs = UINT32_MAX - 500;
    push("  a|b\n c ", "nova msg", "phone:app", 9);
    assert(!strcmp(view[0].title, "nova"));
    assert(view.load(Snapshot::Mode::OpenCenter) && view.size() == 2 && unread() == 0);
    assert(!view[0].read && !strcmp(view[0].title, "a/b c"));
    push("outra", "permanece");
    static uint32_t dismissed;
    setOnDismiss([](uint32_t id, bool) { dismissed = id; });
    assert(removeMatching(view[0].id, view[0].epoch, view[0].title) && dismissed == 9);
    const auto original = disk;
    nowMs += 1000;
    ioError = true;
    tick();
    ioError = false;
    nowMs += 1999;
    tick();
    assert(disk == original);
    failAt = 0;
    ++nowMs;
    tick();
    assert(disk == original);
    failAt = -1;
    nowMs += 4000;
    tick();
    assert(disk.find("outra|permanece") != std::string::npos && disk.find("nova|") == std::string::npos);
    for (int i = 1; i <= 25; ++i) push(std::string(90, 'a'), std::string(180, 'b'), "", i);
    assert(view.load() && view.size() == 20 && view[19].id == 6 && view[0].id == 25);
    assert(strlen(view[0].title) == 64 && strlen(view[0].msg) == 160);
    assert(removeAt(0) && !removeById(25) && removeById(6));
    ioError = true;
    clear();
    assert(!disk.empty() && !unread());
    ioError = false;
    nowMs += 1000;
    tick();
    assert(disk.empty() && view.load() && !view.size() && !blocks);
}

int main() {
    checkPumps();
    checkSettings();
    checkNotes();
}
