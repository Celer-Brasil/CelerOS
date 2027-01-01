<p align="center">
  <img src="Documentation/assets/celeros_logo.png" alt="CelerOS" width="480"/>
</p>

# CelerOS

**English** | [Português (BR)](README.pt-BR.md)

Build JavaScript apps for ESP32 boards, run them on your computer and install them over USB or through the [CelerOS Store](https://os.celer.tec.br/#loja). CelerOS is an open-source operating system for touch displays, watches and boards without screens.

[Flash a board](https://github.com/Celer-Brasil/CelerOS/releases/latest) · [Write your first app](Documentation/App_Development_Guide.md) · [Explore the examples](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps) · [Project tour (Portuguese)](https://os.celer.tec.br/docs/apresentacao.html) · [Try 3D on Linux](https://github.com/Celer-Brasil/C3D)

**Try Croqui CAD 1.10 on the Guition S31.** Draw a floor plan offline, set two walls perpendicular and change a dimension. Compare the preview with the original before exporting a DXF. [Follow the geometry exercise](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps/Croqui#teste-de-um-triângulo-com-três-medidas-travadas) (Portuguese).

## Real-time 3D on the ESP32-S31

On the **Guition S31**, Venturi 0.5.0 reached **46.4 FPS** in a **1024 × 464** flight viewport
using the SIMD renderer. That matches the panel refresh rate in this bench setup.

| Venturi · perspective flight | Salmoura · 3D characters | Visor 3D · GLB model |
| :---: | :---: | :---: |
| <img src="Documentation/assets/imgs/s31-venturi.png" width="320" alt="Ship banking through the valley with 46.4 FPS on the display"/> | <img src="Documentation/assets/imgs/s31-salmoura.png" width="320" alt="Dalva behind the generator in the engine room"/> | <img src="Documentation/assets/imgs/s31-aguia.png" width="320" alt="Eagle model with rendering statistics"/> |

[Venturi](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Venturi), [Salmoura](https://github.com/Celer-Brasil/Salmoura) and [Visor 3D](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Visor3D) now use [C3D](https://github.com/Celer-Brasil/C3D), our open-source 3D engine. Try the Orbit scene on Linux without a board.

These screenshots show prototypes running on the experimental native profile (CLRN), disabled in standard firmware.
[See full-size screenshots and benchmark details in the wiki](https://github.com/Celer-Brasil/CelerOS/wiki/3D-Rendering).

## What's new

**Firmware 1.24.2 · JS API 71**

* **10.9 MB of storage on the SmartDisplay** — up from 3.4 MB, with the same single-slot layout as the CYD. Run the **CelerOS Flasher** once over USB and pick option 2 to move a board you already use without losing apps, files or Wi-Fi. A SmartDisplay that stays on the old layout keeps updating over Wi-Fi.

**In 1.24.1**

* **1408 KB of storage on every CYD** — the single-slot layout is now the factory default, up from 768 KB. To move a CYD you already use, run the **CelerOS Flasher** once over USB and pick option 2: it backs up the whole board, keeps apps, files and Wi-Fi, and resumes if the cable drops. A CYD that stays on the old layout keeps getting updates over Wi-Fi.
* **The Flasher can update without erasing** — on any board that already runs CelerOS.
* **The App Store installs packages on the CYD again**, and the system leaves more RAM free for apps on that board.

**In 1.24.0**

* **Single-slot layout for the CYD** — with `partitions_4MB_single.csv`, storage for apps and files grows from 768 KB to 1408 KB and the firmware gets 2 MB instead of 1.6 MB. Each update is a signed package with a forward and a reverse delta. The device rehearses it before restarting, the bootloader resumes after a power cut, and a firmware that does not stay up for 30 seconds is undone.
* The CYD image is smaller than 1.23.1, even with the new update path.

**Firmware 1.23.1 · JS API 71**

* **First update delivered by delta** — a device on 1.23.0 downloads only the difference (3 to 61 KB, depending on the board, instead of 1.4 to 3.7 MB) and rebuilds the rest from the firmware it is running.
* **The CYD no longer restarts by itself in slow apps** — on the single-core board, an app that drew slower than its frame rate starved the idle task, and the watchdog rebooted the device after 15 seconds. Older versions of Settings always hit this.
* Installing firmware over the cable also works while the previous update is still waiting for its 30-second confirmation.

**Firmware 1.23.0 · JS API 71**

* **Memory diagnostics and service control** — `System.memoryInfo()` and `System.setServiceRunning()` (API 71) expose internal and PSRAM usage (free, largest block, fragmentation) and list the background services with their state. Settings gains a Memory page on PSRAM boards; under pressure the system pauses nonessential services and resumes them when memory returns.
* **OTA updates by delta** — the Hub publishes `<base>-<target>.bin` patches next to the full image; the device rebuilds the new firmware from the running partition plus the delta, then checks the SHA-256 of the whole image against the signed manifest before it can boot. If anything fails, it downloads the full image.
* **Native games without the JS engine** — with the bench profile (`sdkconfig.app`), an app whose `main` is `main.clrn` (APP1) starts through the CLRN loader with no Duktape heap; the C3D Godot games ship this way.
* **One rule per edge** — the bottom edge belongs to navigation (swipe up shows Back, Home and Recents), the top edge is the notification shade across its width (a second pull opens quick settings), in any app; in a full-screen app with the auto bar the first pull only reveals the bar.
* **Storage survives a full NVS** — app key-values that do not fit in the small NVS partition overflow into protected files under `/local` (`AppStore`), transparently to `Storage.*`.
* **Factory apps come from the board manifest** — `boards/boards.json` lists each board's `factory_apps`, replacing the `data-exclude.txt` files; the CYD keeps the tinfl decompressor in ROM.
* Update the App Store (3.5.1), Settings (2.10.0) and the games after the firmware; the Store now installs native APP1 games (`main.clrn`).

**Firmware 1.22.0 · JS API 68**

* The CYD can read saved Wi-Fi credentials and open HTTPS connections again. The App Store loads the catalog in smaller chunks to fit in RAM.
* Configure OpenRouter once in **Ajustes > Segurança > Chaveiro**. Chat IA, Qwen, Quiz IA and Croqui CAD can use the same token.
* After the firmware update, open the App Store to update your apps.

Earlier releases — 1.21: bytecode in flash on the CYD, battery on the S31; 1.20: CelerLink over Wi-Fi; 1.19: the S31 gets its own channel; 1.18: native rendering, gamepad and Bluetooth keyboards; 1.15: loadable native code (CLRN); 1.13: CelerKit UI 2.0 and Wi-Fi setup as a JS app; 1.12: crash forensics; 1.11: signed OTA and the fleet agent; 1.8: the game engine family and the BLE mesh; 1.5–1.7: on-device AI, voice and the UI toolkit. Full history in the [releases](https://github.com/Celer-Brasil/CelerOS/releases).

## Home screen and app drawer

On the Guition S31 and 480 × 480 SmartDisplay, swipe up from the middle of the screen or tap **Todos os apps** (**Apps** on SmartDisplay) to open the drawer. Swipe sideways to change pages. Swipe down from the middle of the grid or tap **Início** to go home. Swipe down from the middle of the home screen to open notifications.

* Tap **Buscar** or the search field at the top of the drawer. Search ignores case and Portuguese accents. A counter shows how many apps match. Tap the query to edit or the **x** to clear it.
* Tap **+** in Favorites and choose an app from the drawer. You can still search and swipe through pages. Numbered badges mark existing favorites. Picking one moves it to the empty slot. Tap **Cancelar** to leave without making changes.
* On the home screen, hold an icon for 600 ms and drag it to Favorites to preview the result. Drop it to move a shortcut, swap two favorites or replace one with a suggestion or recent app. Release outside the row to cancel.
* Hold an app and release without dragging to see **Fixar** or **Tirar**. When all four slots are full, **Fixar** lets you choose which shortcut to replace. **Remover** asks for separate confirmation and deletes the app and its data.
* **Recentes** shows cards for the last four drawer apps opened since boot, each with its launch time. Tap to reopen, swipe a card up or tap its **X** to dismiss it. **Limpar tudo** clears the history in RAM and keeps installed apps, data and favorites.
* Tap the three dots or hold an empty area of the home screen for 600 ms to customize it. Choose **Favoritos** or **Grade** to set the default view at startup and after exiting apps.

### Display size and readability

In **Tela inicial**, choose **Compacto**, **Padrão** or **Grande**. Under **Texto dos apps na grade**, choose **Auto**, **Menor** or **Maior**. The preview shows how many columns and rows fit in the drawer. Changes are saved as you make them. Tap **Pronto** to finish.

The system estimates pixel density from the nominal diagonal and resolution, using 160 dpi as the baseline for logical units. Available width, aspect ratio, icon size and font constrain the grid. By default, the 7" S31 shows 6 × 4 apps per page and the 4" SmartDisplay shows 4 × 3. Display sizing covers the launcher, notification shade and Kui dialogs. Apps retain the 240 × 320 virtual canvas and native pixel mode.

The firmware feature is optional (`CONFIG_CELEROS_LAUNCHER_HOME`). Other boards keep their existing launcher.

### Navigation gestures

The bottom edge belongs to navigation on every screen, as on an Android tablet. Inside an app with the automatic bar, swipe up from the bottom edge — anywhere along its width — to raise the Back, Home and Recents buttons; they hide three seconds after the last touch. With the fixed bar the buttons are always there. On the home screen, swiping up opens the app drawer. To open **Recentes**, swipe up and hold for half a second before lifting your finger. Save your work before leaving an app. Each app can restore only the state it saved.

### Notifications and quick settings

The top edge is the notification shade, across its whole width. Pull down from the status bar or the top edge, in any app, to see notifications and shortcuts for Wi-Fi, Do Not Disturb, the flashlight and settings. Tap a notification to read more or swipe the card sideways to dismiss it.

Pull down again (or tap **Expandir** or pull the header down) to adjust brightness and volume. Swipe up to collapse the controls and again to close; at the end of a long list, swiping up closes the shade. Tap **X** to close. In a full-screen app the first pull only reveals the app's top bar, as in Android's immersive mode; the next one opens the shade.

## Screenshots

| Launcher | App Store | Settings |
| :---: | :---: | :---: |
| <img src="Documentation/assets/imgs/celeros-launcher.png" width="260" alt="Launcher"/> | <img src="Documentation/assets/imgs/celeros-appstore.png" width="260" alt="App Store"/> | <img src="Documentation/assets/imgs/celeros-settings.png" width="260" alt="Settings"/> |
| **Terminal (docked keyboard)** | **Snake** | |
| <img src="Documentation/assets/imgs/celeros-terminal.png" width="260" alt="Terminal"/> | <img src="Documentation/assets/imgs/celeros-snake.png" width="260" alt="Snake"/> | |

*Screenshots captured from the real framebuffer of a SmartDisplay 4" (firmware 1.5) via `celerctl screencap`.*

### Waveshare AMOLED 2.06 watch

| Watchface (home screen) | Launcher |
| :---: | :---: |
| <img src="Documentation/assets/imgs/watch-watchface.png" width="220" alt="Watchface"/> | <img src="Documentation/assets/imgs/watch-launcher.png" width="220" alt="Watch launcher"/> |

*The watch boots into its watch face (wallpaper, steps, battery); swipe up opens the launcher. Since 1.5 the face also carries phone notifications, weather, music and plugin widgets. Same `celerctl screencap`, over the native USB.*

### CYD (2.8" 320x240, no PSRAM)

The CYD runs the same firmware and the same apps, but it is a much smaller
machine than the SmartDisplay (an ESP32 running on one core, ~320 KB of RAM
and no PSRAM, a 2.8" SPI panel and a resistive touch), so the experience is
noticeably simpler:

* **Stretched apps.** JS apps are designed for a 240x320 portrait canvas; on
  the 320x240 landscape glass they are scaled 1.33x wide and 0.75x tall, so
  text and shapes look squashed.
* **Apps can flicker.** There is no RAM for an off-screen frame, so JS apps
  draw straight to the panel (`System.isBuffered()` is `false`). The system
  UI (launcher, dialogs, app top bar) is composed in two small bands and does
  not flicker, but an app that clears and redraws the whole screen on every
  event will.
* **Slower.** A full-screen redraw is bound by the 40 MHz SPI bus (~31 ms);
  big apps take 1–2 s to compile when they open (Settings, App Store).
* **Tight memory.** An app gets ~220 KB of internal RAM (part of it slower
  IRAM); the practical ceiling is a `main.js` of ~60 KB, and big apps take a
  few seconds to open. Bigger apps are marked "Requer PSRAM" in the store.
* **Resistive touch.** It needs a firmer press and a calibration on first
  boot; targets are small (48 px icons, 20 px top bar). You can also drive
  the screen from the browser with the live mirror.
* **Board hardware still in JS.** The RGB LED on the back, the light sensor
  (auto-brightness) and the speaker connector all work through `System.led`
  / `lightLevel` / `beep`.
* **No SD card** for now (the slot shares the display bus).

## Features

* **JavaScript app runtime** — interactive apps written in ES5 run natively via Duktape (API level 64): canvas-style drawing, touch and coupled on-screen keyboard (`System.keypad*`), file system with per-app storage, timers, HTTP/JSON networking (blocking and async), and multi-file packages with `require()` (API 23).
* **On-device AI & voice** — `AI.chat()` talks to DeepSeek or OpenRouter from any app (async, TLS, function calling; keys stay outside the JS sandbox) and `AI.speak()` (API 24) turns text into **voice on the speaker**, streamed live from the TTS with nothing going through RAM. `Mic.*` records 16 kHz WAV behind a `mic` permission (leading/trailing silence trimmed on `stop`), and the bundled **Chat IA** and **Qwen** apps are a chat client and a push-to-talk voice assistant. On the robot dog, the wake word **"Hi Celer"** runs on-device (own microWakeWord detector, TFLite Micro) and voice commands ("hi celer, senta") drive the legs — which the LLM can also choreograph directly, down to writing its own script (`WakeWord.*`, API 20; `dog_script`, Dog Face 1.10).
* **JavaScript debugger** — `celerctl debug MyApp` attaches a Duktape debugger over USB: breakpoints (incl. conditional), step into/over/out, eval, watches, call stack, restart with source sync, and an automatic pause on uncaught errors (ESP32-S3 targets).
* **Immediate-mode UI** — adaptive layout (`main/Display/Layout.h`): the same apps scale from 240x320 up to 480x480, with PNG icons decoded to an RGB565+A4 cache.
* **Factory apps** — Boards with a display ship with App Store, Settings, Wi-Fi and Nucleo in LittleFS. The [board manifest](boards/boards.json) adds the SD installer, system panels, drivers and home app according to the hardware. Games, demos, tests, assistants and the fleet agent are optional. Firmware OTA preserves installed apps.
* **App Store & Installer** — browse and install apps from the [CelerOS Hub](https://os.celer.tec.br) over Wi-Fi, or sideload from the SD card.
* **Games & shared libraries** — a real game stack in the JS runtime: **CelerGame as a family of shared deps** (`celeros.game` + `.fx`/`.spr`/`.tilemap`/`.ui`; the old monolithic engine remains as a compat shim), native canvas with a sprite pool (`System.setNativeCanvas`, API 28), verlet physics in C++ (`System.verlet*`, API 31), native rigid bodies that rotate, stack and topple (`System.rigid*` + rotated sprites, API 33), sound effects mixed into the music (`System.sfx`, API 32) and shared dependencies on the hub (`deps.json`, API 30 — game family/physics/mesh/SFX/grid install once per device; app ceiling 1 MB). Supernova, Detona! (whose 1×1 duel plays over the mesh) and Arrasa! (slingshot vs. goblin fortresses) are built on it.
* **Native games (APP1) & memory control** — with the S31 bench profile an app whose `main` is `main.clrn` runs compiled GDScript through the CLRN loader with no Duktape heap; the six C3D Godot games ship this way. `System.memoryInfo()` and `System.setServiceRunning()` (API 71) report fragmentation and control background services.
* **Over-the-air updates** — firmware updates from the device (Settings → System Updates), from the browser (`/update` upload page), or via `celerctl ota push`. Manifests are ECDSA P-256 signed and the device checks the signature plus the stream SHA-256 before switching slots; see [tools/README_OTA.md](tools/README_OTA.md).
* **Fleet control in the background** — the `celeros.agent` app runs as a service: heartbeat with firmware/API/apps/capabilities and commands for signed OTA, app updates, self-update, reboot, sync and diagnostics. The queue survives reboots and `caps.ota_signed` tells the control plane whether the firmware verifies manifest signatures.
* **Captive portal Wi-Fi setup** — no credentials stored? The device opens a `CelerOS-Setup-XXXX` access point; you configure Wi-Fi from your phone. Wi-Fi auto-reconnects on router drops.
* **Live screen from the browser** — `/screen` mirrors the display over Wi-Fi (RLE frames served row-block by row-block, so the device keeps running smoothly) and forwards your clicks as touches.
* **Board hardware in JS** — RGB LED (`System.led`), light sensor with auto-brightness (`System.lightLevel`), speaker (`System.beep`), relay lines on the SmartDisplay "Y" SKUs (`System.relay`), servos (`System.gpio.servo`) and robot-board hardware — battery, microphone, capacitive touch pad, NeoPixel (`System.battery`/`micLevel`/`touchPad`/`neopixel`). The watch adds an IMU with pedometer and raise-to-wake (`Sensors.*`), battery, an RTC that keeps time without network and audio volume (`System.setVolume`). The headless devkit exposes the BOOT button (`System.button()`, API 17).
* **Watch-grade power management** — on the Waveshare watch the screen ladder dims after a few seconds, falls back to an always-on face with anti burn-in, then goes to automatic deep sleep guarded by a ULP-RISC-V sentinel that watches the buttons, the battery and the cable (PWR wakes it in ~100 ms, so does raising your wrist); the device boots straight into its watch face. The robot dog keeps a ULP battery watchdog running while it sleeps.
* **Celer Link (BLE)** — Bluetooth LE link between nearby CelerOS devices (API 9): put a board on a robot, drive it from another CelerOS app (`CelerLink.scan/connect/send` — the Celer Remote hub app does exactly that). Since API 11 it pairs with a 6-digit code and a challenge-response key per bond. Runs on the SmartDisplay, the watch and the robot dog.
* **The pack — BLE mesh (API 26–27)** — devices form a **multi-hop mesh** with zero configuration (`CelerNet.*`): every node relays on its own, presence carries each device's role (`caps`), messages go direct or broadcast up to 434 B / 8 hops, and fragmented unicast arrives (redundant copies patch each other's lost fragments). The **Pack** service on top (`Pack.*`) hands the playing chiptune to the neighbour with a speaker and delivers app envelopes with de-duplication. The mesh apps (Sonar, Batata Quente, Mural, Sentinela, Coral) live on it — see the [wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Pack-Mesh); a multi-node simulator (`test/meshsim`) keeps the whole thing honest in CI.
* **Phone Link (Gadgetbridge)** — the watch pairs with Android over BLE posing as a Bangle.js ([Gadgetbridge](https://gadgetbridge.org) app): notifications with a full-screen alert, music control, weather, incoming calls and find-my-phone (`Phone.*`, API 15).
* **Notifications & alarms** — a system notification center (apps raise toasts/history via `System.notify`; on the watch an incoming notification wakes the screen with a full-screen alert) and persistent alarms with their own ringing screen (API 15).
* **Watchface plugins** — installed apps can extend the watch face with widget lines (`watchface.js` + `System.launchApp`, API 16); see the [wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Watchface-Plugins).
* **Flash without a toolchain** — every [GitHub release](https://github.com/Celer-Brasil/CelerOS/releases) carries per-board packages (firmware + LittleFS image) and the **CelerOS Flasher**, a GUI flasher for Linux/Windows with esptool embedded.
* **App SDK** — `tools/sdk/celer.js`: scaffold, lint against the firmware's real API, editor typings, headless emulator (PNG snapshots, one PNG per clock milestone with pixel diffs), on-device dev loop and publishing, with zero npm dependencies.
* **`celerctl` companion, USB or Wi-Fi** — adb-style tool over the serial link **or over TCP/Wi-Fi** (the Celer Debug Bridge; `provision` sets a board up in one command): interactive shell, file push/pull, live logcat (timestamps, filters, non-destructive dump), the JS debugger, in-place firmware update, screencap and per-task profiling (`top`). Logs persist on the device (`/local/log/kern.log` + `apps.log`; `dmesg`/`appslog` in the Terminal), and the last app error persists to `/local/lastcrash.txt` (`lasterror` in the shell). See [tools/README_USBTOOL.md](tools/README_USBTOOL.md).
* **Settings PIN lock** — optional numeric PIN (salted SHA-256, handled natively) protects Settings, with a 60 s unlock session.
* **Web file manager with authentication** — files, text editor and firmware upload over the browser, guarded by HTTP Basic Auth (password shown in the Web Server app or `celerctl info`).
* **File management** — file explorer and text editor over LittleFS and SD card.

## Supported Boards

| SmartDisplay 4" | CYD |
| :---: | :---: |
| <img src="Documentation/assets/imgs/celeros-home.jpg" width="300" alt="SmartDisplay running CelerOS"/> | <img src="Documentation/assets/imgs/CYD2432S028R.jpg" width="300" alt="CYD"/> |

| Board | SoC | Display | Touch | Notes |
|---|---|---|---|---|
| [**Guition 7"** (JC1060F570C)](boards/guition-s31/README.md) | ESP32-S31 | 7" IPS 1024x600 RGB | Capacitive GT911 | 16 MB flash / 16 MB PSRAM, SDMMC microSD, RX8025, ES8389, Ethernet and RS485. Factory image and OTA |
| **SmartDisplay 4"** (Guition ESP32-S3-4848S040) | ESP32-S3-N16R8 | 4" IPS 480x480 RGB (ST7701) | Capacitive GT911 | 16 MB flash / 8 MB PSRAM, microSD (`/sd`), I2S speaker (NS4168 — `System.beep`); "Y" wall-switch SKUs with 1 or 3 relays (`System.relay`) |
| **CYD** (ESP32-2432S028R, "Cheap Yellow Display") | ESP32 | 2.8" ILI9341 240x320 SPI | Resistive XPT2046 | Classic witnessmenow variant (TFT on HSPI 14/13/12, touch on dedicated pins, backlight GPIO21); RGB LED, light sensor and speaker (GPIO26) in JS; SD slot off for now; touch calibration on first boot |
| **CYD-VSPI** (untested variant) | ESP32 | 2.8" ILI9341 240x320 SPI | Resistive XPT2046 | Legacy pinout (TFT on VSPI 18/23/19, shared touch bus, backlight GPIO22) kept for boards wired that way — **never tested on hardware**; build with `-DCELEROS_BOARD=cyd-vspi` |
| **Robot dog** (SpotPear ESP32-S3 AI Robot Dog, ZZPET `zzpet-s3`) | ESP32-S3R8 | 1.3" OLED SH1106 128x64 (face) | Capacitive pad (GPIO10) | 16 MB flash / 8 MB PSRAM (embedded), 4 leg servos, I²S mic + speaker, 2x WS2812, battery ADC; boots into the **Dog Face** app (expressive eyes, ramped gaits with a dead-man keepalive); driven from another CelerOS board over Celer Link BLE ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Robot-Dog)) |
| **Waveshare AMOLED 2.06 watch** (ESP32-S3-Touch-AMOLED-2.06) | ESP32-S3R8 | 2.06" round AMOLED 410x502 QSPI (CO5300) | Capacitive FT3168 | 32 MB flash / 8 MB PSRAM (embedded), AXP2101 PMU, PCF85063 RTC + QMI8658 IMU (pedometer) + ES8311 audio codec on I²C, microSD; boots into the **Watchface** app; screen ladder with always-on display and automatic deep sleep under a ULP-RISC-V sentinel (PWR wakes in ~100 ms); `celerctl` over native USB ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Waveshare-Watch)) |
| **Barebone devkit** (any plain ESP32 board, e.g. DOIT DevKit v1) | ESP32 | none — on-board LED (GPIO2) | BOOT button (GPIO0) | 4 MB flash, headless: apps run without a screen via `System.button()` + `System.led`; Wi-Fi from the serial shell; OTA channel `updates/devkit`; optional **Barebone** app ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Barebone-Devkit)) |
| **Headless ESP32-S3 devkit** (ESP32-S3 N16R8) | ESP32-S3 | none — headless | none | 16 MB flash / 8 MB PSRAM, `CELEROS_UI=n`; USB Host with the JS `USB`/`Input` objects (API 48), OTA channel `updates/devkit-s3`; fleet/agent reference board; build with `-DCELEROS_BOARD=devkit-s3` |
| **ESP32-CAM** (AI-Thinker, ESP32-S module) | ESP32 | none — the "glass" is the OV2640 sensor | none (flash LED on GPIO4 as torch) | 4 MB flash / 4 MB PSRAM; camera node of the CelerNet sensor network: `Camera.*` (API 35 — photos + on-device QR), apps and modules on the microSD, NimBLE mesh (`CAPS_CAMERA`), 1.81 MB OTA slots; sturdy 5 V supply (brownout is failure #1), GPIO0 to GND to flash; OTA channel `updates/esp32-cam` |

Board definitions live in `boards/<board>/` (sdkconfig defaults) and
`main/Boards/<board>/` (pin map and display driver). Select the target with
`-DCELEROS_BOARD=<board>` (the ids in the table). The UI is
resolution-adaptive, so adding a panel is mostly a new board profile.

## Building & Flashing

CelerOS builds with **ESP-IDF v6.2-beta1**. Use a fresh build directory when switching SDKs.

```bash
git clone https://github.com/Celer-Brasil/CelerOS.git && cd CelerOS
git submodule update --init          # LovyanGFX, C3D, OpenApps
source ~/esp/v6.2-beta1/esp-idf/export.sh  # ESP-IDF v6.2-beta1

# Guition JC1060F570C (ESP32-S31)
idf.py -B build-guition-s31 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 build

# SmartDisplay 4" (ESP32-S3)
idf.py -B build -DSDKCONFIG=build/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/smartdisplay/sdkconfig.defaults" \
  -DCELEROS_BOARD=smartdisplay set-target esp32s3
idf.py -B build build flash -p /dev/ttyUSB0 monitor

# CYD (classic ESP32)
idf.py -B build-cyd -DSDKCONFIG=build-cyd/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/cyd/sdkconfig.defaults" \
  -DCELEROS_BOARD=cyd set-target esp32
idf.py -B build-cyd build flash -p /dev/ttyUSB0 monitor

# Waveshare AMOLED 2.06 watch (ESP32-S3, native USB-Serial/JTAG)
idf.py -B build-watch -DSDKCONFIG=build-watch/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/waveshare-watch/sdkconfig.defaults" \
  -DCELEROS_BOARD=waveshare-watch set-target esp32s3
idf.py -B build-watch build flash -p /dev/ttyACM0 monitor

# SpotPear robot dog (ESP32-S3, native USB-Serial/JTAG)
idf.py -B build-dog -DSDKCONFIG=build-dog/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/spotpear-dog/sdkconfig.defaults" \
  -DCELEROS_BOARD=spotpear-dog set-target esp32s3
idf.py -B build-dog build flash -p /dev/ttyACM0 monitor

# Barebone devkit (headless classic ESP32)
idf.py -B build-devkit -DSDKCONFIG=build-devkit/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/devkit/sdkconfig.defaults" \
  -DCELEROS_BOARD=devkit set-target esp32
idf.py -B build-devkit build flash -p /dev/ttyUSB0 monitor

# LittleFS image from data/ (essential apps per board)
tools/flash_data.sh smartdisplay /dev/ttyUSB0    # or: cyd|spotpear-dog|waveshare-watch|devkit <port>

# Local OTA test server
python3 tools/ota_server.py --board smartdisplay
```

Third-party components (ArduinoJson, esp_littlefs, nlohmann/json) are pulled
in by the ESP-IDF component manager; LovyanGFX is a git submodule — clone with
`--recurse-submodules` or run `git submodule update --init`.

### Reproducibility & CI

* **Toolchain pinned**: ESP-IDF **v6.2-beta1** (see `.tool-versions`); LovyanGFX is
  pinned to an exact commit by the submodule.
* **CI** ([`.github/workflows/build.yml`](.github/workflows/build.yml)): the
  JS harness and the host C++ tests run on every push/PR, then the firmware for each board
  builds in the official ESP-IDF container and is uploaded as
  an artifact. Host tests cover the pure logic extracted to `main/Utils`
  (`g++ -std=c++17 test/cpp/run_tests.cpp`).

## JS Apps & Documentation

Find the [independent Store apps](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps) and [all three 3D projects](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects) in **CelerOS-OpenApps**. Factory apps live in `data/apps` and board overlays. Explore the [Studio games](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/studio_games), [sample programs](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/studio_apps) and [native Guition S31 games](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native). CelerOS maintains the SDK, emulators and native loader benchmark.

To test the app revision pinned by this checkout, run

```sh
git submodule update --init open_apps
node tools/sdk/celer.js test open_apps/apps/Cronometro --ms 600
```

* [Wiki](https://github.com/Celer-Brasil/CelerOS/wiki) — architecture, build, boards, tools and guides (CI-generated from [`wiki/`](wiki/) in the repo).
* [App Development Guide](Documentation/App_Development_Guide.md) ([em português](Documentation/App_Development_Guide.pt-BR.md)) — how to package a JS app (`app.json`, folder layout, icons).
* [Celer Studio Guide](Documentation/Studio_Guide.md) ([em português](Documentation/Studio_Guide.pt-BR.md)) — Unity-style game editor: project/scene/prefab/asset metadata formats, web GUI, headless CLI/API and the flat ES5 build. The four biggest games are native projects in `open_apps/studio_games/` (scenes/tilemaps/entities + controllers).
* [JavaScript API Guide](Documentation/JS_API_Guide.md) ([em português](Documentation/JS_API_Guide.pt-BR.md)) — full reference of the JS runtime and native bindings (AI, Mic, WakeWord included).
* [tools/README_USBTOOL.md](tools/README_USBTOOL.md) ([em português](tools/README_USBTOOL.pt-BR.md)) — `celerctl` command reference and the wire protocol.
* [tools/README_OTA.md](tools/README_OTA.md) ([em português](tools/README_OTA.pt-BR.md)) — OTA manifest scheme (`update.json`) and update channels.
* [components/README.md](components/README.md) — vendored helper components and local patches.

Desktop JS harness for the bundled apps (no hardware needed):

```bash
node test/js_harness/run.js
```

## Roadmap

* More boards (help with a bring-up is welcome — board profiles are small and self-contained; the [barebone devkit](https://github.com/Celer-Brasil/CelerOS/wiki/Barebone-Devkit), the [SpotPear robot dog](https://github.com/Celer-Brasil/CelerOS/wiki/Robot-Dog), the [Waveshare AMOLED 2.06 watch](https://github.com/Celer-Brasil/CelerOS/wiki/Waveshare-Watch) and the [ESP32-CAM camera node](https://github.com/Celer-Brasil/CelerOS/wiki/Supported-Boards) are the latest four to land).
* More hardware APIs in the JS runtime (I2C/SPI sensors), and voice/wake word on more boards.

## History & Credits

CelerOS started as a fork of [KryonOS](https://github.com/Haris16-code/KryonOS)
by Haris and has since diverged heavily: the Arduino/PlatformIO base was
replaced by ESP-IDF 6.1, the graphics stack moved to LovyanGFX, system apps
moved to JavaScript, and the tooling was rebuilt around `celerctl` and the
CelerOS Hub. Thanks, Haris, for the great starting point!

## License

CelerOS is licensed under the [GNU General Public License v3.0](./LICENSE).
