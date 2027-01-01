# PROJECT KNOWLEDGE BASE

**Updated:** 2026-12-26
**Commit:** main @ CelerOS 1.24.2, API 71
**Branch:** main

## OVERVIEW
CelerOS: an ESP-IDF (C++) firmware OS for ESP32 devices (9 boards, from the headless 4MB devkit and the USB-host S3 devkit to the camera-node esp32-cam and the 32MB AMOLED smartwatch; most have touch displays). It has a LovyanGFX UI, runs user apps in Duktape JS (ES5) from LittleFS or SD, talks to Android via Gadgetbridge (Phone Link), and updates over the air from the hub `https://os.celer.tec.br`.

## STRUCTURE
```
CelerOS/
├── main/            # firmware core (boot, kernel, UI, launcher, BLE, power, OTA, board HAL)
│   └── Runtime/     # JS API surface: JSBindings core + Js*.cpp modules (own AGENTS.md)
├── components/      # everything here is built (Network, Http, System, Storage/NVS, Utility, ErrorCodes, duktape, LovyanGFX)
├── data/            # LittleFS package sources, icons and pinned modules
├── hub_apps/        # Store packages tied to native cores in this repository
├── open_apps/       # CelerOS-OpenApps submodule: apps/, tools/native/, studio_games/, studio_apps/ and projects/ (3D)
├── boards/<b>/      # per-board sdkconfig.defaults and optional data/ overlay
├── tools/           # celerctl, app_lint, sdk, studio (editor), flash_data.sh, ota_server, celerhub, generators
│   └── studio/      # Celer Studio: projeto/cena/prefab/meta + GUI + build ES5 (own AGENTS.md)
├── test/            # js_harness + meshsim (multi-node mesh) + app_lint fixtures + sdk/studio tests + host C++ + celerctl sim (own AGENTS.md)
├── wiki/            # GitHub wiki sources, published by CI (own AGENTS.md)
├── Documentation/   # JS_API_Guide + App_Development_Guide + App_Kit_Guide + Game_Engine_Guide + Studio_Guide (EN + .pt-BR)
└── partitions_{16MB,4MB,32MB}.csv
```

## WHERE TO LOOK
| Task | Location | Notes |
|------|----------|-------|
| Local Quadrupede robot and Guition S31 controller | `~/Modelos3D/Quadrupede/AGENTS.md` (when present) | Read the external project's `BANCADA.md` for wiring, S3 Zero OTA, CelerLink and S31 app installation. Check the installed GPIO map before any motion. |
| Boot flow, kernel, UI, launcher, BLE, power | `main/AGENTS.md` | entry `main/main.cpp` |
| Multitouch (fingers, injector, `System.getTouches`, `celerctl mtap`) | `main/AGENTS.md` "TOUCH PIPELINE" | primary = oldest finger; system chrome consumes ONLY the primary; call ONE of `getTouch`/`getTouches` per loop |
| Add or change a JS API call / API level | `main/Runtime/AGENTS.md` | bump `CELEROS_API_LEVEL` (now 71) |
| Physical keyboard / mouse / BT HID devices | `main/UI/Keyboard.{h,cpp}` + `main/Bluetooth/BleHid.*` + `tools/sdk/engine/celeros.hid.js` | keys go through `InputBus`; `BT.state().kind` is classified from the Report Map; one HID link at a time |
| Gamepad as OS input (API 61) | `main/Runtime/JsInput.cpp` + `main/Hardware/InputBus.*` + `main/Launcher/Screens.cpp` | `Input.pad`/`padState` = broadcast channel fed by the resident Controle BT driver (boards/*/data/apps); launcher focus/A/B/guide + right-stick pointer |
| CelerLink over Wi-Fi | `main/Bluetooth/LinkWifi.*`, `main/Runtime/JsLink.cpp` | API 64 central, v2 bond, `net` permission, sealed messages only. The peer runs a separate TLS server. |
| Emulator apps and native blobs (NES/Atari/SNES, CLRN) | `tools/native/{nes,a2600,snes,common}/` + `tools/native/build_core.py` + `tools/sdk/engine/celeros.emu.js` | cores host-tested in CI (`test/cpp/nes_*_test`, `test/cpp/a2600_test`, `test/cpp/snes_test`); blob format/loader documented in `Documentation/JS_API_Guide.md` §52; emulator shell is the `celeros.emu` dep; SNES perf/layout/bench method in `tools/native/README.md` |
| Change system edge gestures / panels | `main/Launcher/WatchPanels.*` + `main/Runtime/JSBindings.cpp` | the gesture map lives TWICE (native hook `edgeGestureHook` + in-app `pollWatchEdges`) and must stay in sync; see both AGENTS.md |
| Component membership, reviving archived code | `components/AGENTS.md` | git tag `archive/esp_components`; `components/README.md` (PT) = patch list |
| WiFi STA/AP, captive portal, credentials | `components/Network/AGENTS.md` | NetworkManager owns the radio; OTA flash is `main/OTA` |
| Boards, adding a board, per-board data image | `boards/AGENTS.md` | 8 boards |
| Test suites and what CI runs | `test/AGENTS.md` | |
| Wiki pages | `wiki/AGENTS.md` | CI publishes; never edit on the web |
| Firmware size / what costs flash | `python3 tools/size_report.py` | CYD OTA slot is the binding constraint |
| System apps, app.json rules | `data/AGENTS.md` | ES5 only |
| Device CLI, data flashing, local OTA server | `tools/AGENTS.md` | |
| Editor (Celer Studio): games AND programs, GUI, headless build/deploy, copiloto de IA | `tools/studio/AGENTS.md` + `Documentation/Studio_Guide*.md` + `open_apps/studio_games/README.md` + `open_apps/studio_apps/README.md` | file-first; GUI/CLI/HTTP/copilot share one op bus; `runtime:"studio"` = scenes+engine, `runtime:"app"` = telas Kui sem deps; Detona/Arrasa/Lenda/Supernova are native scenes |
| JS API docs for app authors | `Documentation/JS_API_Guide*.md` | keep EN and pt-BR in sync |

## CODE MAP
| Symbol | Type | Location | Role |
|--------|------|----------|------|
| `app_main` | fn | `main/main.cpp` | calls `celerSetup()` once, then `celerLoop()` forever |
| `celerLoop` | fn | `main/main.cpp` | `CelerServices::tickLoop()` + `delay(PowerPolicy::loopDelayMs())` |
| `CelerServices` | registry | `main/Kernel/Services.{h,cpp}` | ordered service list (LOOP/PRESENT/ALWAYS) driven by BOTH pumps: `celerLoop` (inApp=false) and `JSBindings::present()` (inApp=true); new services = one line in the table |
| `CelerKernel` | class | `main/Kernel/` | app/runtime kernel (Duktape heap, runs main.js); exec-timeout hook `celer_exec_timeout_check` (loop JS puro vira RangeError, nao reboot) |
| `TimeManager`, `Alarms`, `Notifications` | classes | `main/Kernel/` | NTP/tz; persistent alarms+timer+snooze; notification center (/local/notifications.txt) |
| `PowerPolicy` | class | `main/Hardware/` | DFS + light sleep when screen is off, idle WiFi off |
| `ScreenPower` | class | `main/Display/` | dim/AOD/off state ladder, raise-to-wake, glance on notification |
| `CelerLink`, `PhoneLink` | classes | `main/Bluetooth/` | NimBLE host: device-to-device link; Gadgetbridge (Bangle.js) phone link |
| `PackId`, `Provision`, `Resources` | namespaces | `main/Pack/` | the pack's three pillars glue: one identity, one key with three doors (password / CelerLink sealed invite / cable), resources + the PC as virtual member `pc-XXXX` (design: `Documentation/CelerNet_Design.pt-BR.md`) |
| `WatchPanels`, `AlarmScreen` | classes | `main/Launcher/` | edge-gesture shade — one rule per edge as on an Android tablet: top edge (full width) pull-down = notification center, second pull-down = quick settings, swipe up = collapse/close; a hidden retractable topbar takes the first pull; bottom edge = navigation (never a panel); full-screen alarm ring |
| `JSBindings::init` | fn | `main/Runtime/JSBindings.cpp` | registers the JS API from `kFnsN[]` tables |
| `Project`, `applyOps`, `buildProject` | classes/fns | `tools/studio/lib/` | Celer Studio: project/scene/prefab model, single op bus (GUI/CLI/HTTP) and deterministic flat build |
| `Kui` | class | `main/UI/` | immediate-mode UI: Canvas/Screen/Widget/TouchPump/Navigator |
| `kui::readTouches` | fn | `main/UI/Kui.cpp` | multi-touch read (API 43): up to `kTouchMax`=5 points, index 0 = PRIMARY (oldest finger, ordered by GT911/FT3168 track id); `readTouch(x,y)` is the primary wrapper — TouchPump/chrome/keyboard/launcher only ever see that one |
| `NetworkManager::instance()` | singleton | `components/Network` | sole WiFi radio owner |
| `SystemInfo::instance()` | singleton | `components/System` | device info |
| `Event<Args...>` | template | `components/Utility` | type-erased core; single static mutex; handlers only set flags |
| `ErrorCode` | registry type | `components/ErrorCodes` | fallible return type (not esp_err_t) |

Boot order: BootGuard::noteBoot (RTC boot counter / safe mode) -> Board::init -> ScreenCapture::init -> FileSystem::init -> AppPackage::recover(/local/apps, /sd/apps) (interrupted install) -> SerialLink (UART, or log-only hook on USB-native boards) -> USBDevice -> Buttons -> ScreenPower -> PowerPolicy -> TimeManager -> Alarms -> CelerKernel::init -> LauncherUI (+ applyAutostart) -> AppServices::init (svchost) -> WebManager::startAsync -> Navigator::begin -> WatchPanels::init (+ PhoneLink::init on the watch) -> push launcher (or the board's homeApp).

## WORKFLOW (HOW WE WORK HERE)
- **Human and AI pair on the same tree, often in parallel.** Re-read a file right before editing it and run `git status` before staging. Files that changed under you mid-task are the other side's in-flight work: leave them uncommitted and mention them in your report.
- **Selective staging only**: `git add <explicit paths>`, never `-A`/`-u`/`.`. When one file carries two features, split it by hunks (`git apply --cached` with a crafted patch is the reliable non-interactive way) — see 317c7d3 or the API 15 commits (ed70e10/4a04292).
- **Commit style**: Portuguese without accents, subject `Area: assunto` + a detailed body (what, why, bench evidence). One story per commit; its tests, stubs and lint updates ride along. No AI attribution footers.
- **Push discipline**: fast-forward only, never `--force` (history was filter-repo'd once; old hashes must never come back). On rejection, fetch and rebase your own unpushed commits.
- For independent apps, initialize `git submodule update --init open_apps`. Commit and publish sources in CelerOS-OpenApps first, then pin the tested revision here. Keep system apps in `data/apps` and board overlays.
- **Gates before any push** (CI repeats them in `.github/workflows/build.yml`): `node test/js_harness/run.js`, `node test/app_lint/run.js`, `node test/sdk/run.js` (inclui as deps `celeros.hw.*` via `hw_libs.js`), `node test/studio/run.js`, `node test/debug/run.js`, `node test/semver/run.js` (deps range/fecho iguais em celerhub.py x Loja x harness), `node test/meshsim/run.js`, `node tools/app_lint/lint.js data/apps hub_apps open_apps/apps boards/*/data/apps`, `node test/public_boundary/run.js` (sem termos de verticais fechadas), `node tools/sdk/celer.js check`, `python3 tools/celerhub.py deps-status` (dep drift blocks the push — publish-dep resolves it), `python3 tools/celerhub.py publish-pending` (app commitado sem bump/publish: exit 1; precisa do hub, por isso nao roda no CI), `python3 tools/sdkconfig_check.py` (chave morta no defaults da placa reprova), `g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -o celeros_tests test/cpp/run_tests.cpp main/Utils/AppZip.cpp main/Utils/AppPackage.cpp main/USBHost/UsbDesc.cpp && ./celeros_tests`, `g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/nes -Itools/native/nes/core -o nes_apu_test test/cpp/nes_apu_test.cpp tools/native/nes/core/apu2A03.cpp && ./nes_apu_test`, `g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/nes -o nes_core_test test/cpp/nes_core_test.cpp tools/native/nes/NesCore.cpp tools/native/nes/Nes.cpp && ./nes_core_test` (carts/PPU/CPU do core NES no host), `g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/common -Itools/native/a2600 -Itools/native/a2600/core -o a2600_test test/cpp/a2600_test.cpp tools/native/a2600/A2600Core.cpp && ./a2600_test`, `g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/common -Itools/native/snes -Itools/native/snes/core -o snes_test test/cpp/snes_test.cpp && ./snes_test`, `g++ -std=c++17 -Wall -Wextra -Itest/netstore/stubs -Icomponents/Network -Icomponents/ErrorCodes -o netstore_test test/netstore/netstore_test.cpp components/Network/NetworkCredentialStore.cpp components/ErrorCodes/ErrorCode.cpp && ./netstore_test`, `python3 test/duk/run.py`, `python3 test/test_celerctl.py` (pyserial), `python3 test/test_celerhub.py`, `python3 test/test_size_report.py`, `python3 test/test_boards.py`, `python3 test/test_matilha.py`, `python3 test/test_ota_delta.py`, `python3 test/test_ota_inplace.py`, `python3 test/test_flasher.py` (littlefs-python), `python3 test/test_dogtune.py`, `g++ -std=c++17 -Wall -Wextra -Itools/native -o detona_core_test test/cpp/test_detona_core.cpp open_apps/studio_games/Detona/native/detona_core.cpp && ./detona_core_test` (regras do core de lógica no host). Fora do CI mas antes do publish de dep: `node tools/sdk/factory_deps.js --check` (paridade das copias de fabrica). If the JS API moved, regenerate types first: `node tools/sdk/celer.js types` (commit `tools/sdk/types/celer.d.ts` alongside).
- **Apps and deps ship to the hub in the same task.** A fix that is committed but not published does not exist for any device. App changed (`data/apps/`, `hub_apps/`, `open_apps/apps/`, or a board overlay whose app is in the hub catalog): bump `version` + write `changelog` in `app.json`, commit, then `node tools/sdk/celer.js publish <Pasta>` — the hub rejects the same version again (`--force` is not a workaround) and `celerhub` refuses a dirty tree. Dep changed (`tools/sdk/engine/*.js`): bump the `version: 'x.y.z'` declared inside the module, commit, then `python3 tools/celerhub.py publish-dep tools/sdk/engine/<mod>.js`, and regenerate the factory copies it vendors into apps (`data/modules/<nome>/<versao>/` + `deps.json` — see `data/AGENTS.md`). Close the loop with `python3 tools/celerhub.py list` (apps) and `python3 tools/celerhub.py deps-status` (deps; exit 1 when behind). Board-only factory apps ship via `flash_data.sh` instead — no hub catalog entry.
- **Releases are cut by tag**: pushing `v*` triggers `release.yml` (per-board factory zips + CelerOS Flasher). Tag deliberately after bench validation, never as a side effect.
- **Release notes are in English** (audience: first-time flashers; the repo's public artifacts — README, wiki EN pages — are English). The annotated tag body becomes the notes' preamble, so write tag bodies in English too; the flash instructions template lives inside `release.yml` and must teach the Flasher workflow (download flasher + board zip, extract together, board -> port -> erase on first flash).
- **Bench**: hardware validation is manual (CI has no device) — and so are device-only features: an app's `install.sh` never runs in CI or lint, so it ships only after `celerctl shell "svc setup <pkg>"` passes on the bench (Regras 1.0.1 shipped "fixed" with a script that had never run green and failed every boot). Ports (the two CH340 boards swap with plug order — `celerctl devices -l` names each): `/dev/ttyUSB0` SmartDisplay, `/dev/ttyUSB1` CYD, `/dev/ttyACM0` dog or watch (flash id disambiguates: 16MB vs 32MB). The watch takes firmware over `celerctl ota push` (retry on timeout); esptool is for first load only.

## CONVENTIONS
- Board selected via CMake cache `-DCELEROS_BOARD=smartdisplay|cyd|cyd-vspi|spotpear-dog|waveshare-watch|devkit|devkit-s3|esp32-cam` (default smartdisplay; any other value is FATAL_ERROR). See `boards/AGENTS.md` for the differences.
- Version lives in TWO places: root `CMakeLists.txt` `project(CelerOS VERSION x)` and `main/CMakeLists.txt` `CELEROS_VERSION`. Keep them in sync.
- Subsystems compile out per board via Kconfig (the dormant remainder of the old shared `esp_components` lib left the tree in 2026-10; git tag `archive/esp_components` keeps it): `CELEROS_WEB_SERVER`, `CELEROS_SD_CARD`, `CELEROS_JS_GPIO`, `CELEROS_BLUETOOTH`, `CELEROS_PHONE_LINK` (watch), `CELEROS_USB_NATIVE` (watch), `CELEROS_LINK_ON_USJ` (dog), `CELEROS_USB_HOST` (devkit-s3: USB Host + the JS `USB` object), `CELEROS_UI` (off on headless boards — devkit, devkit-s3, esp32-cam — the whole display stack leaves the binary), `CELEROS_UI_EXTRAS` (API 52 `UI.custom`/`UI.clip`/`UI.extras`; default on S3, off on the CYD), `CELEROS_AUDIO` (digital I2S audio: playWav/QOA, playMusic, sfx, TTS feed — the analog LEDC tone stays on every board), `CELEROS_MIC` (capture I2S + `Mic` object; dog, watch), `CELEROS_JS_AI` (the `AI` LLM/TTS object, default y — off on the CYD, feature-detect with `typeof AI`), `CELEROS_JS_PHYSICS` (native verlet; feature-detected by the physics dep). Off-flags keep the JS contracts with inline header stubs; the **CYD lite profile** turns audio/mic/physics/web-server/AI off (the OTA slot gate is back at 64KB) — see `boards/cyd/sdkconfig.defaults` and `boards/AGENTS.md` "FEATURE MENU".
- Built with `-fno-exceptions` and an ES5-lean Duktape (`components/duktape/celeros_duk_config.yaml`) whose builtins live in ROM (base heap ~8KB); JS bindings are lightfuncs. A `std::string`/`new` that cannot grow **aborts** the device: on the no-PSRAM path use malloc/realloc (see `HttpClient::setBodySink`, `CelerKernel` source loader).
- CYD runs **unicore** with `CONFIG_ESP32_IRAM_AS_8BIT_ACCESSIBLE_MEMORY`: the free IRAM holds the app source during compile, the TLS buffers, and Duktape overflow past a 24KB DRAM reserve. Tasks must not be pinned to core 1 (use `portNUM_PROCESSORS - 1`).
- The littlefs partition has CSV subtype `spiffs` but is mounted as LittleFS at `/local`. The SD card is at `/sd`. Each board selects its `factory_apps` in `boards/boards.json`. Both bench and release use `tools/factory_data.py`.
- JS apps use a 240x320 virtual coordinate space, scaled by `UI::sx/sy` (`System.getInfo().inset/shape/screenW/screenH` describe the glass).
- Comments, logs, and CLI output are in Portuguese (no accents). Headers use Doxygen. Text shown on screen (UI, toasts, app strings) may use accents: the fonts cover Latin-1 (U+0020..U+00FF; no em dash, curly quotes or emoji). `tools/acentuar.py` restores accents inside string literals.
- Generated but committed: `main/Assets/Fonts/CelerFonts.{h,cpp}` (make_fonts.py: LovyanGFX ASCII verbatim + Latin-1 accents), `main/Assets/SplashLogo.h` (make_splash.py, PNG), `data/icons/*.png` (make_icons.py + icons.json), `tools/sdk/types/celer.d.ts` (celer.js types), `components/duktape/duktape.c|h`, `duk_config.h` (Duktape configure.py). Web pages are gzipped at build time from `main/WebManager/*.html`.

## ANTI-PATTERNS (THIS PROJECT)
- NEVER call `Storage::initialize()`: it mounts SPIFFS over `/local`. Use `main/FileSystem`.
- NEVER add board `#ifdef`s outside `main/Boards/<b>/`.
- NEVER enable `CONFIG_CELEROS_USB_NATIVE` on SmartDisplay (GPIO19/20 conflict).
- NEVER use ES6+ syntax in JS apps (Duktape = ES5).
- NEVER `git push --force` or edit the wiki through the GitHub web UI (CI generates it from `wiki/`).
- Do not assume OTA updates apps: OTA ships firmware only.

## COMMANDS
```bash
# WINDOWS (bancada deste repo): o caminho do clone tem acento
# (~/Desenvolvimento/projetos/.../Usuário/...), e o IDF/builds do CMake
# tropecam nisso. Se o configure falhar em "expected string or bytes-like
# object" ou em caminho com caracteres estranhos, compile a partir de um
# espelho em caminho ASCII (C:\fw), como o RibanenseESP faz. O
# sdkconfig_check.py e o celerctl doctor rodam no clone normal.
#
# Project default matches .tool-versions and both CI containers.
export IDF_PATH="$HOME/esp/v6.2-beta1/esp-idf"
source "$IDF_PATH/export.sh"
idf.py --version  # ESP-IDF v6.2-beta1
# Use a fresh build dir when changing SDKs. Keep existing bench builds.
# Never fullclean a bench dir to fix a mismatched Python or IDF version.
idf.py -B build-guition-s31-62 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 build

# SmartDisplay (ESP32-S3)
idf.py -B build -DSDKCONFIG=build/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/smartdisplay/sdkconfig.defaults" \
  -DCELEROS_BOARD=smartdisplay set-target esp32s3
idf.py -B build build flash -p /dev/ttyUSB0 monitor
# Other boards: same shape, build-<b>/ dir, boards/<b>/sdkconfig.defaults, -DCELEROS_BOARD=<b>, set-target esp32|esp32s3
# Since 6dcc17df the explicit flags above are optional: a bare `idf.py -B <dir>` derives
# SDKCONFIG=<dir>/sdkconfig and SDKCONFIG_DEFAULTS=sdkconfig.defaults + boards/<b>/sdkconfig.defaults
# itself. Before that, the IDF fell back to the repo-ROOT sdkconfig shared by every dir configured
# without -DSDKCONFIG — a watch build wrote USB_NATIVE/32MB there and the next 4848 build inherited
# it (TinyUSB took GPIO19 = GT911 SDA: touch died). The CONFIG_CELEROS_SDKCONFIG_BOARD stamp in
# every boards/<b>/sdkconfig.defaults makes the configure FAIL on a foreign sdkconfig;
# `python3 tools/sdkconfig_check.py` diagnoses stamp + drift per bench dir (read-only).

tools/flash_data.sh [smartdisplay|cyd|cyd-vspi|spotpear-dog|waveshare-watch|devkit|devkit-s3|esp32-cam] [PORT]  # LittleFS data partition (needs IDF env)
python3 tools/celerctl.py devices|shell|push|pull|logcat|apps install ...   # over UART/CDC
python3 tools/celerctl.py top -w                                             # profiling: CPU% por task, heap, app, fps (KL_STATS)
python3 tools/celerctl.py ota push build/CelerOS.bin                        # OTA without esptool (the watch's path)
python3 tools/celerctl.py debug MyApp                                       # JS debugger REPL (S3 boards: CELEROS_JS_DEBUGGER)

# Celer Studio (game AND program editor; project is NOT an app until `build`)
node tools/sdk/celer.js studio init ~/Jogo --name "Meu Jogo"   # project + starter scene
node tools/sdk/celer.js studio ~/Jogo serve --open            # Unity-style GUI (127.0.0.1:8421)
node tools/sdk/celer.js studio ~/Jogo describe --json         # discovery for humans/AI
node tools/sdk/celer.js studio ~/Jogo apply ops.json         # atomic op batch
node tools/sdk/celer.js studio ~/Jogo build                   # flat ES5 app in .studio/build
node tools/sdk/celer.js studio ~/Jogo run --frames 0,600      # host harness + PNGs
node tools/sdk/celer.js studio import-game open_apps/apps/Sentinela /tmp/Sentinela-legado  # bridge legada (app ainda nao portado)
node tools/sdk/celer.js studio "open_apps/studio_games/Detona" serve --open  # jogo nativo no editor
node tools/sdk/celer.js studio "open_apps/studio_games/Detona" run --frames 0,1200
node tools/sdk/celer.js studio "open_apps/studio_games/Detona" deploy   # app.zip enxuto
node tools/sdk/lib/jsstrip.js data/apps/Snake/main.js --min --top --stats   # mede minificado
node tools/sdk/celer.js studio init ~/Painel --app --name "Painel"  # programa (telas Kui, zero deps)
node tools/sdk/celer.js studio open_apps/studio_apps/Painel run --frames 0,900
node tools/sdk/celer.js studio open_apps/studio_apps/Painel ai "adicione um cartao de temperatura"  # copiloto

# Validation battery (run before any push; CI runs the same)
node test/js_harness/run.js
node test/app_lint/run.js
node test/sdk/run.js
node test/studio/run.js                 # editor: formato/ops/build/runtime/CLI x HTTP
node test/debug/run.js
node test/meshsim/run.js                 # E2E da malha: apps reais em N nos simulados
node test/public_boundary/run.js         # fronteira publico/privado (sem verticais fechadas)
node tools/app_lint/lint.js data/apps hub_apps open_apps/apps boards/*/data/apps
node tools/sdk/celer.js check            # drift; `celer.js types` regenerates celer.d.ts
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -o celeros_tests test/cpp/run_tests.cpp main/Utils/AppZip.cpp main/Utils/AppPackage.cpp main/USBHost/UsbDesc.cpp && ./celeros_tests
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/nes -Itools/native/nes/core -o nes_apu_test test/cpp/nes_apu_test.cpp tools/native/nes/core/apu2A03.cpp && ./nes_apu_test   # APU do blob NES em lote
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/nes -o nes_core_test test/cpp/nes_core_test.cpp tools/native/nes/NesCore.cpp tools/native/nes/Nes.cpp && ./nes_core_test   # carts/PPU/CPU do core NES no host
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/common -Itools/native/a2600 -Itools/native/a2600/core -o a2600_test test/cpp/a2600_test.cpp tools/native/a2600/A2600Core.cpp && ./a2600_test   # nucleo do Atari 2600 (CPU/TIA/RIOT/carts/quadro)
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/common -Itools/native/snes -Itools/native/snes/core -o snes_test test/cpp/snes_test.cpp && ./snes_test   # nucleo do SNES (ROM sintetica: APU/CPU/PPU/mapa/estado)
python3 test/duk/run.py                  # require() no Duktape real (gcc)

python3 tools/size_report.py --baseline f.json    # image vs OTA slot, per-library deltas (needs IDF env)
python3 tools/size_report.py --board cyd --per-object 20   # maiores objetos de main/libmain.a (flash+RAM)
python3 tools/size_report.py --board cyd --check-ledger tools/size_ledger.json   # orcamento POR OBJETO (gate do CI)
```

## NOTES
- **SECURITY:** the Supabase service_role key was removed from the tree AND purged from the whole git history with `git filter-repo` + force-push (2026-10-01; every commit hash changed). ROTATION in the Supabase dashboard is STILL MANDATORY: the old history remains reachable through old clones, forks and GitHub's PR refs (`refs/pull/1/head`). Its last local copy (`extras/esp_components/config/config/supabase_config.h`, gitignored, never committed) was deleted together with the `extras/` removal (2026-10-05).
- `components/duktape` and LovyanGFX are vendored third-party code. Do not edit or document them. CelerOS changes to Duktape live in `components/duktape/celeros_patch.py`, which patches a COPY of `duktape.c` in the build dir (bitwise ToInt32, `-O2` only on the hot files of `-Os` boards, `CONFIG_CELEROS_DUK_IRAM` = JS hot path in IRAM on the CYD). Each snippet must match exactly, so a Duktape upgrade fails the build instead of dropping the optimization; `test/duk/run.py` compiles the same patched copy.
- **JS heap placement:** with PSRAM the svchost heap is always in PSRAM (`CelerKernel::kBackgroundHeap`): services start before BLE and the mesh and used to fill internal RAM down to the reserve. `CONFIG_CELEROS_JS_HEAP_PSRAM` (SmartDisplay, Guition S31) extends that to the foreground app. Measured: no JS speed change on the S3; on the S31 internal RAM is up to 6x SLOWER than cached PSRAM for the interpreter.
- **JS bytecode in flash** (`CONFIG_CELEROS_JS_CODE_FLASH`, ESP32 without PSRAM): below 100 KB of free RAM, compiled functions keep their instructions in the unused tail of the RUNNING OTA slot (`main/Kernel/Core/CodeCache.cpp`; log format in `CodeLog.h`, tested against a simulated NOR by `test/duk/codelog.cpp`). A stored function is only used after a word-by-word compare with what the compiler just produced. This is one more reason for the 64 KB slot gate: a fuller slot means less room for app code.
- **Lazy `prototype`:** `celeros_patch.py` creates a function's `prototype` object on first access. Closures no longer form a reference cycle, so refcounting frees callbacks right away: native code must hold a JS function in a stash, never by raw pointer.
- **`fopen` buffer on boards without PSRAM:** the libc sizes the `FILE` buffer from `st_blksize`, and LittleFS reports 4096, so every open file needed 4 KB in one piece and nothing opened once the CYD heap was fragmented. `main/FileSystem/StdioBuffer.c` wraps `fstat` and caps it at 512 B.
- **Allocating in the Duktape API needs a protected call:** outside `duk_safe_call`/`duk_pcall`, running out of memory goes to the fatal handler and reboots the board. `AppServices::loadService` protects every step and treats refused allocations as "try again later", not as a service crash.
- **Native stack guard:** Duktape's own recursion limits assume megabytes of C stack; nested JSON, a long regexp or a recursive callback overflowed the 20 KB task stack and rebooted the board. `celeros_patch.py` checks the real stack (`celer_stack_base`, set by `CelerKernel::guardStack()`; keep 4 KB) and throws `RangeError`. Any new task that runs JS must call `guardStack()` first. `test/duk/stack.cpp` covers it.
- **An app error frees the JS heap before anything else:** `checkJSError` copies the text to the stack, destroys the heap, and only then writes the crash file and draws the screen. On boards without PSRAM the JS also stops 6 KB before the DRAM ends (`kSystemFloor`), because one failed `new` in Wi-Fi or a binding reboots the board.
- **Large temporary buffers on boards without PSRAM:** the CYD rarely has a 20 KB block of DRAM, but IRAM has ~58 KB. HTTP bodies go through `jsBigRealloc` (IRAM first, sized by `Content-Length`); file reads use `jsFileBuf` (DRAM first, because reading a file into IRAM is 8x slower). A body that becomes a JS string still needs two copies: apps must download anything above ~16 KB to a file and read it in blocks, as the App Store catalog does.
- **UART link above 115200:** the IDF raises the RX interrupt with 120 of the 128 FIFO bytes full, which leaves 174 us at 460800; `SerialLink` lowers it to 48 (serial OTA on the CYD lost ~10% of the frames). The firmware drops an idle UART session after 8 s and returns to 115200, so `celerctl` must resend before that.
- **LittleFS directories cost 8 KB each:** on the CYD, 31 directories take 248 KB of the 768 KB, and `modules/<name>/<version>/` uses two per dependency. Avoid small folders on boards with 4 MB.
- **CYD firmware in QEMU:** the full image boots in `qemu-system-xtensa -M esp32` with two test-only shims (enable the FPU before the global constructors, skip the Wi-Fi radio); the console works over a serial socket. Good for crash and memory tests, not for timing. A software reset leaves the timer interrupt pending, so only the first crash of a run counts.
- **A saved Wi-Fi password that fails to decrypt must be kept:** `NetworkCredentialStore` puts the original ciphertext back on every save. `test/netstore/` guards it.
- **Probing the heap needs `volatile`:** GCC deletes an unused `malloc`/`free` pair and assumes it succeeded, so the guard in front of a big `std::string` had vanished from every board's binary (`readTextFile` aborted the CYD). Use `void* volatile p`, as in `canAlloc()` of `main/FileSystem/FileSystem.cpp`.
- **Read `app.json` with `FileSystem::readManifest`**, not `readTextFile`: it drops the `changelog` value while reading (11 KB in the App Store), so the launcher does not need one block of that size on every rescan.
- **TLS on boards without PSRAM:** `main/Kernel/Core/TlsReserve.cpp` is the mbedTLS allocator; it keeps one 21 KB block aside from boot on (services use the network too) and gives it up only while an app without the `net` permission runs. `CONFIG_MBEDTLS_CUSTOM_MEM_ALLOC` alone does nothing: `TlsReserve::init()` must register the allocator (1.21.0 shipped without it and every HTTPS request failed on the CYD).
- **Never turn off `CONFIG_MBEDTLS_GCM_SUPPORT_NON_AES_CIPHER`:** the PSA wrapper uses the same fallback for AES-CCM, which encrypts the saved Wi-Fi passwords. With it off (1.21.0, `cyd` and `cyd-vspi`) the board cannot read its own password and stays offline. `test/test_boards.py` guards it. After any mbedTLS/Wi-Fi config change, check on the bench that the board gets an IP.
- **A service must be cheap while idle:** `service.js` stays loaded forever, and on the CYD every KB of it comes out of ~30 KB of free heap. Keep only the trigger there and `require()` the engine when there is work (Celer Agent `frota.js`, App Store `store.js`).
- **SmartDisplay screen shaking/scrambling**: read `boards/AGENTS.md` "SMARTDISPLAY RGB PANEL" first (display init pinned to core 1, never the 64 B data cache line, `lcddma` shell diagnostic). The fix took a day of bench time.
- CI: `build.yml` (tests above + firmware for all 8 boards with an OTA-slot size gate; hardware validation is manual), `wiki.yml` (publishes the wiki from `wiki/`), `release.yml` (tag `v*` -> factory zips + Flasher).
- **Orcamento de flash POR OBJETO:** `tools/size_ledger.json` guarda o tamanho (**codigo + RAM**, fora rodata) de cada objeto de `main/libmain.a` por placa. O CI falha se um objeto crescer mais de 512 B sem o ledger ser atualizado no MESMO commit (`python3 tools/size_report.py --board <b> --save-ledger tools/size_ledger.json`); placa fora do ledger e ignorada ate ser medida com build fresco. Existe porque a CYD vive perto do piso do CI: crescimento precisa aparecer no objeto, nao so na imagem. **Nao use o tamanho de rodata por objeto do mapa**: o linker atribui ao primeiro objeto de um grupo o vao inteiro (o `stdio_vfs.c.obj` aparece com 91 KB de rodata e tem 76 B de verdade), entao o ledger conta so `.text`/IRAM/DRAM; dados grandes ficam com o gate da imagem.
- **Tamanho de JS e medido MINIFICADO:** `tools/sdk/lib/jsstrip.js --min` (jsstrip + `jsmin`: comentarios/indentacao fora, nomes locais encurtados por escopo, espaco minimo entre tokens) e o que o publish/deploy sobe e o que o aparelho compila — as quebras de linha sao preservadas, entao o "line N" do Duktape continua igual ao fonte. Modulos (`any .js != main.js`) tem o topo manglado (o loader embrulha em `function(module,exports,require)`); o `main.js` so mangla o topo quando se passa `--reserved` com os globais que os irmaos leem (`--free-names`). Medir: `node tools/sdk/lib/jsstrip.js <arq>.js --min --top --stats`. Ganho tipico: 12-33% por app, 22% na engine.
- **Doutrina C++ x JS (migracao em curso):** logica de app, politica (retry/formato) e driver de protocolo sobre API crua vao para deps JS em `tools/sdk/engine/`, que vivem na LittleFS e **nao gastam o slot OTA**. Ficam em C++ driver/tempo real/seguranca/boot **e o substrato que todo app usa** (`UI.*`/Kui, gfx, fs, transporte de rede): em JS viraria custo de heap por app. Na CYD (sem PSRAM) a dep e recompilada no heap de cada app (teto de 64 KB somando app+deps) e o svchost e suspenso com app em foreground — **nada que desenhe por cima de um app pode ser JS**.
- TLS validates certificates (bundle: FULL on SmartDisplay, CMN on CYD). Hub/Google TLS needs `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y`.
- `sdkconfig.defaults` changes only reach an existing build dir after deleting `build*/sdkconfig` (it is regenerated). `python3 tools/sdkconfig_check.py` lists every bench build dir whose sdkconfig drifted from its board's defaults (in 2026-10 the watch and dog bench builds still ran a 32 KB main stack the defaults had cut to 24 KB). `dependencies.lock` flip-flops with the last-built target; don't commit build churn of it.
- OTA: device reads update.json v2 (`version`, `api_version`, `firmware_url`, `firmware_sha256`, `firmware_signature`, `changelog`) from the hub, or from the URL in `/local/ota_url.txt` when set. HTTPS requires a valid ECDSA P-256 signature (public key in `main/OTA/OtaPublicKey.h`; private key OUTSIDE the repo in `CelerOS-Server/env/ota_signing_private.pem`; `publish_firmware.py` signs automatically). HTTP local with `/local/ota_allow_http.txt` may omit it for the bench. The web UI `/update` also accepts uploads.
- **Delta OTA (hub path only):** `runUpdate` first asks for `delta/<base>-<target>.bin` next to `firmware.bin` (16 hex of the SHA-256 appended to the RUNNING image and of the new file) and rebuilds the image into the inactive slot from the running one (`main/OTA/OtaDelta.h`, streaming, ~18 KB of RAM, PSRAM when the board has it). Any problem falls back to the full image; the signed `firmware_sha256` still decides what may boot, so A/B and rollback are unchanged. The delta itself is untrusted input: keep every bound check and `test/test_ota_delta.py`. Generate with `tools/ota_delta.py` (needs `detools`) and publish with `publish_firmware.py --delta-dir` (CelerOS-Server); pass BOTH the hub and the factory binaries as bases, their hashes differ. `main/Utils/TinflRom.c` replaces LovyanGFX's inflate with the ROM's on ESP32 without PSRAM, which pays for the feature on the CYD.
- **Single-slot OTA (factory default on the CYD since 1.24.1 and the SmartDisplay since 1.24.2, decided by the partition table):** with `partitions_4MB_single.csv` (one 2 MB app, a 512 KB `update` partition, 1408 KB of LittleFS) or `partitions_16MB_single.csv` (4 MB, 1 MB, 10.9 MB) there is no slot B. The device receives a PACKAGE (`tools/ota_inplace.py`: forward + reverse delta, header signed for the hub), rehearses it in RAM against the running image, and the bootloader (`bootloader_components/celer_inplace`) rewrites the app sector by sector. `main/OTA/OtaInPlace.h` is the SAME code in the bootloader, the rehearsal and the host test; keep it that way. If the new firmware does not confirm its 30 s, the next boot applies the reverse delta. The same binary also runs on A/B boards: `OtaTarget::inPlace()` checks the partition table. Moving a board to this layout needs the cable: `tools/release/flasher.py` option 2 keeps the data (`test/test_flasher.py`); `idf.py flash` on a two-slot board loses the LittleFS. Two-slot boards stay in use, so every release still ships the normal delta and, on the CYD, must fit `0x190000`. A new chip needs a `WORK` address in `celer_inplace.c` and a real power-cut run. The next release needs packages for the FACTORY image too. A full image is never accepted: a jump whose package does not fit in `update` needs an intermediate version or the cable. After any change run `test/test_ota_inplace.py` and cut the power on a real CYD.
- **Celer Studio projects are file-first**: `celergame.project.json` + `Assets/**` (`*.meta` sidecars with stable GUIDs) + `*.scene.json`/`*.prefab.json`. `studio build` emits a flat ES5 app with the runtime inlined into `main.js` (no new hub dep); `.studio/` is cache. `runtime:"studio"` (game) uses the engine (`E.spr.meta/animOf/box`, `E.anchor`, `E.prof`) and `game.data.js`; `runtime:"app"` (program) emits **telas Kui** with zero engine deps (`app.data.js`, no psram, fits the CYD). GUI, CLI, `POST /api/command` and the built-in copilot (`studio ai`, env keys only) share `tools/studio/lib/ops.js`, so an agent can build an app without the browser. Docs: `Documentation/Studio_Guide.md` (+ `.pt-BR`).
- `test/README`, `include/`, `lib/` are stale PlatformIO leftovers.
- **Board guard on `ota push` (celerctl):** the tool reads the `chip_id` from the `.bin` header (`tools/fw_image.py`) and the board from the device INFO, mapping the firmware's `BoardProfile.id` (`smartdisplay_4in`, `waveshare-amoled206`) to the `boards/boards.json` key via `main/Boards/<b>/Board.cpp`. A bin of another chip is refused before any byte is written (`--force` overrides). A wrong-chip image is the one OTA mistake that costs a USB recovery — the bootloader refuses it and the board falls into rollback.
