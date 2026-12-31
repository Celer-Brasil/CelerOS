# Guition JC1060F570C, 7-inch ESP32-S31

This bench target uses a 1024 × 600 RGB565 panel in landscape orientation, a six-column launcher and native USB Serial/JTAG. The tested board has 16 MiB of flash and 16 MiB of octal PSRAM. The CPU runs at 320 MHz and PSRAM runs at 200 MHz. Existing Xtensa native app binaries are incompatible with this RISC-V processor. The JavaScript runtime is enabled.

The wide launcher moves adjacent pages together while keeping the header and page indicator fixed. To check dragging on the device, start on the first page with at least two pages of apps and run `python3 tools/native/bench_s31/display/drag.py "$PORT"`. The test compares six intermediate positions against the two stationary pages, reverses direction, and checks cancellation and the first-page boundary.

## Build and install

Use [ESP-IDF v6.2-beta1](https://github.com/espressif/esp-idf/releases/tag/v6.2-beta1) and initialize the LovyanGFX submodule. ESP32-S31 is a standard target in this SDK. Use a new build directory if you have an earlier bench build. The default firmware preserves PSRAM execution protection and omits the native loader API.

The six I2S microphone DMA buffers live in PSRAM, freeing 3 KiB of internal RAM during capture. LittleFS uses memory-mapped reads to avoid temporary internal buffers during app startup. NimBLE keeps recently used bonds when the three slots fill and rejects weaker re-pairing. HID and Celer Link share the GAP scanner with CelerNet. The mesh scans for 30 ms per 100 ms while GATT is connected or Celer Link is listening. It pauses scans and new broadcasts during OTA writes.

```sh
idf.py -B build-guition-s31-62 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 build
```

For a first install, select the board's USB Serial/JTAG port and back up the complete 16 MiB flash twice. Compare the two files before writing. The first command below installs the bootloader, partition table, OTA metadata and firmware. The second replaces the internal LittleFS contents, including installed apps and settings. Keep the microSD separate from this operation.

```sh
idf.py -B build-guition-s31-62 -p "$PORT" flash
tools/flash_data.sh guition-s31 "$PORT"
```

Use the generated flash arguments for this target. The bootloader starts at 0x2000. For a running CelerOS install, use `python3 tools/celerctl.py -p "$PORT" ota push build-guition-s31-62/CelerOS.bin` to update just the firmware.

## Experimental CLRN loader from microSD or LittleFS

Use this profile only on a bench with trusted apps and storage. The loader
copies RV32 CLRN v2 files to PSRAM. With `sdkconfig.clrn`, the
[S31 memory map in v6.2-beta1](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_hw_support/port/esp32s31/cpu_region_protect.c#L225-L277)
grants read, write and execute access to **all cached PSRAM**, including
firmware instructions and constants. Internal RAM retains PMP protection.
Any app can run privileged native code. The blob hash checks integrity
without authenticating its author.

Use a separate build directory for each profile. For the S31 game bench
with NimBLE, keep `sdkconfig.clrn` last on every firmware rebuild. A regular
OTA can disable native loading even if the API number increases and the
game files remain on the microSD. SalmouraGodot ships the C3D renderer in
its own `c3d.bin`. The firmware provides the generic loader.

```sh
idf.py -B build-guition-clrn -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.clrn" build
grep -qx 'CONFIG_CELEROS_JS_NATIVE=y' build-guition-clrn/sdkconfig &&
  grep -qx '# CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION is not set' build-guition-clrn/sdkconfig &&
  python3 tools/celerctl.py -p "$PORT" ota push build-guition-clrn/CelerOS.bin
```

For the Bluetooth audio profile, use a separate build with both overlays.

```sh
idf.py -B build-guition-clrn-audio -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.audio;boards/guition-s31/sdkconfig.clrn" build
python3 tools/celerctl.py -p "$PORT" ota push build-guition-clrn-audio/CelerOS.bin
```

Anemoia loads `nes_core_s31.bin` from its app directory using this profile.
Install it with `python3 tools/celerctl.py -p "$PORT" apps install --deps-local hub_apps/Anemoia`
and place your own NES cartridge dumps in `/sd/roms`.

Run the [synthetic ROM bench](../../tools/native/README.md#comparacao-na-placa)
to check loading from the card. To restore protection, install the firmware
from the standard or Bluetooth audio build directory by OTA.

## Native games profile (APP1)

With `sdkconfig.app` (after `sdkconfig.clrn`), the S31 also runs native apps
whose `app.json` declares `"main": "main.clrn"`: GDScript and the scene tree
compiled by the C3D exporter with GDNC, without a Duktape heap. The Store
(3.5.1+) installs these packages (`requires: ["psram", "native"]`), such as
the six C3D Godot games. `sdkconfig.jobs` adds the optional JOB1 parallel
helpers for games.

```sh
idf.py -B build-guition-app -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.app;boards/guition-s31/sdkconfig.jobs;boards/guition-s31/sdkconfig.clrn" build
python3 tools/celerctl.py -p "$PORT" ota push build-guition-app/CelerOS.bin
```

Use it only on the trusted bench: like the CLRN profile it disables the PSRAM
execution protection of the standard firmware. A standard OTA restores the
default protection and stops loading `main.clrn` apps.

## Bluetooth audio profile

The default firmware uses NimBLE for Celer Link, CelerNet, Pack and BLE HID.
For Classic A2DP headphones plus one BLE HID device, use Bluedroid in a
separate build directory. Celer Link, CelerNet and Pack are unavailable
while this profile is installed. A standard firmware OTA restores NimBLE.
The host stacks keep separate pairing records. This profile reserves 128 KiB
of internal memory and reduces Wi-Fi buffers and IRAM use. Wi-Fi throughput
may be lower. With no preferred headphones or saved HID, Bluetooth
starts on demand.

```sh
idf.py -B build-guition-btaudio -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.audio" build
python3 tools/celerctl.py -p "$PORT" ota push build-guition-btaudio/CelerOS.bin
python3 tools/celerctl.py -p "$PORT" apps install "boards/guition-s31/data/apps/Controle BT"
python3 tools/celerctl.py -p "$PORT" apps install data/apps/Settings
```

On an existing install, open Controle BT once and approve its input and
system permissions so the background driver can use them.
Open **Ajustes → Bluetooth → Fones de ouvido → Procurar fones** with
the headphones in pairing mode. Select the device, lower its volume and use
**Testar som** when connected. **Adicionar HID** scans separately for BLE
keyboards, mice and gamepads.

The launcher shows the volume beside Wi-Fi. An amber headphone icon
indicates a Bluetooth operation in progress. A blue icon and device name
indicate that the headphones are ready, even between sounds. Tap the
audio area to open quick settings. Drag the volume slider or tap the
speaker to mute and restore the previous level.

In apps with enough space beside the title and buttons, the system bar
has its own volume slider and mute button. In full screen, swipe down
from the top-right third to reveal it without leaving the app. Volume
changes apply to ongoing playback and are saved on the board. The
speaker and headphones share this setting. Headphone hardware volume
remains separate.

To check audio cleanup, start Detona with paired headphones, wait for
the menu music and close the app with the system X. Repeat using the
top-left swipe to quick settings. In both cases, `celerctl stats` should
show `celermusic` suspended (`S`). Allow one last five-second report for
samples delivered before exit. Further `A2DP PCM` reports in
`celerctl logcat --dump --grep A2DP` should stop until the next sound.
Reopen the game to verify that the same headphones can play again.

The last headphones to reach A2DP ready are remembered. After a reboot
the board checks for their Classic bond and attempts to reconnect at
about 5, 30 and 90 seconds. Opening a scan or selecting a device stops
the retries. **Desconectar** disables automatic reconnection and keeps
the bond. **Esquecer** also removes the bond. For headphones paired on
older firmware, choose **Fones pareados → Conectar** once.

On 2026-12-18 the audio build on the JC1060F570C completed both scans
with Wi-Fi on. Free internal memory was 74.7 KiB after the HID scan and
71.6 KiB with the A2DP output active. The initial build logged repeated
L2CAP congestion callbacks while encoding silence. The updated source
starts media on the first PCM block and requests suspension after the
queue has been empty for 1.2 seconds. The connection remains available
for the next sound. With the CLRN audio profile, Galaxy Buds3 Pro
reconnected after the firmware restart and played NES audio. Leaving
sniff mode took up to 1.33 seconds on the bench. The first PCM write
allows up to 5 seconds for startup. For native games the Bluetooth
player trims a backlog over 64 ms to the newest 32 ms and queues
up to 35 ms of stereo PCM for the encoder. Transport and headphone
latency add to those figures. Speech and file playback keep their full
buffers. Physical HID input and simultaneous playback and input remain
unverified.
The bench below uses the default profile.

## Bluetooth bench

Use a PC with Bluetooth LE, Python 3 and `bleak`. Set `PORT` to the serial port and `BLE_ADDRESS` to the board's Bluetooth address. Leave CelerNet enabled and disconnect any HID device. The temporary app alternates ten HID scans and ten Celer Link scans, then opens an unpaired echo service for at most 100 seconds. It accepts only the test sequence. The PC checks ten replies per connection and discovers the service again before each reconnect.

```sh
ctl() { python3 tools/celerctl.py -p "$PORT" "$@"; }
ctl apps install tools/bench_ble/BT62Check
ctl shell "grant BT62Check"
ctl apps run BT62Check
sleep 15  # allow the board to finish both sets of scans
python3 tools/bench_ble/check.py "$BLE_ADDRESS"
ctl logcat --dump | grep -E 'BT62CHECK|telemetria|scanner:'
ctl apps rm BT62Check
```

Look for `scans=10+10`, `respostas=50` and five successful client cycles. Check that uptime increases, the scanner returns to continuous mode and the mesh transmission counter advances. If the client fails, wait for the app to exit before removing it. The test checks discovery and GATT messaging. HID pairing requires a physical accessory.

On 2026-12-18, three runs on the same boot with ESP-IDF v6.2-beta1 completed 30 HID scans, 30 Celer Link scans and 150 verified replies over 15 connections. CelerNet reported 59 advertising starts and zero failures at 193 seconds, down from three failures before the advertising fix. The scanner returned to continuous mode after every run. These counters measure local starts, not reception by another mesh node. Internal RAM recovered to 54.1 KiB after cleanup, with a reported minimum of 652 bytes. Long-duration operation under memory pressure remains unverified.

## Hardware map

| Function | Wiring |
| --- | --- |
| RGB565 | D0–15 on GPIO 36, 37, 38, 39, 46, 7, 35, 48, 49, 50, 51, 4, 5, 0, 1, 6. PCLK 40, DE 43, HSYNC 44, VSYNC 45 |
| Backlight | GPIO 52, 20 kHz PWM |
| I²C | SDA 2, SCL 3. GT911 touch, RX8025 RTC and ES8389 codec |
| I²S | BCLK 54, WS 47, speaker data 56, microphone data 16, amplifier enable 42 |
| SDMMC | Slot 0, CLK 24, CMD 25, D0–3 on 20–23. Uses D0 at 10 MHz for compatibility |
| Ethernet | RMII clock input 13, TX enable 12, TX data 8/9, CRS/DV 15, RX data 19/18, MDC 53, MDIO 10, reset 17 |
| RS485 | UART1 TX 14, RX 11. Run `celerctl shell "rs485 115200"` to listen for 250 ms. An optional second argument sends up to 128 bytes in hexadecimal before listening. |
| Battery voltage | BAT+ through R52 (100 kΩ) and R57 (68 kΩ) to GPIO 57, ADC2 channel 7 |
| Buttons | SW1 is BOOT on GPIO 61. SW2 resets the module. SW3 goes through R48 (10 kΩ) to KEY on the IP5306. |

### Battery and power

The [Guition V1.0 schematic](https://pan.jczn1688.com/directlink/1/HMI%20display/JC1060F570C_I_W_Y.zip)
(`5-Schematic/JC1060F570C_I_W_Y-V1.0.pdf`, blocks Battery and JC-ESP32S31-1U)
shows no GPIO connection to SW3 and no I²C connection to U5. The firmware
cannot press the power button, read charge status or turn off the converter
directly. A reset or CPU sleep can leave the board powered.

Run `python3 tools/celerctl.py -p "$PORT" shell bat` to inspect the ADC and
the estimate. Each of 16 samples is calibrated before averaging. The
[factory calibration](https://github.com/Guition-JC/Guition/blob/df479feaa903231bcdd60217b66647a6c8fce183/example/FactoryDemo/JC1060F570-FactoryDemo/Docs/settings.en.md#battery-estimate)
uses a gain of 0.933 and a divider factor of 2.510. Check the estimate against
a meter at BAT+ with stable brightness. Load and USB power affect the estimate.
The ADC alone cannot reliably detect a missing cell or tell whether it is charging.

The launcher and app bars show a battery icon with the estimated percentage
when space permits. In full screen, swipe down from the top right to see it.
A question mark in place of the percentage means the voltage is unavailable.
On the bench the ADC reached
its maximum code (131071, about 2177 mV reported by the SDK). Applying the
factory gain at that point would imply over 5 V for a single cell.

The **USB** label indicates an active computer on the full-speed Serial/JTAG
port. ESP-IDF detects USB start-of-frame packets even with the serial terminal
closed. The same status sets `System.batteryInfo().usb` when a battery reading
is available. The IP5306 charge current and charge completion are unknown,
so the firmware leaves `charging` and `full` false.

A power-only adapter or suspended host may send no packets. **USB?** is a
visual hint when three consecutive cell estimates reach at least 4,275 mV
without a host. It clears below 4,220 mV or on an invalid estimate. The
thresholds come from one board with provisional calibration. This hint can
miss a charger with a depleted cell or appear on a miscalibrated unit.
It never sets the USB flag. The `bat` command distinguishes both cases.

On a board with this symptom, `bat` also reports **PD**, the voltage on
GPIO 57 with its weak internal pull-down enabled briefly. Calibrate using
the actual cell voltage and the simultaneous PD reading on the same board.
Keep the load stable and USB disconnected. Use both values in millivolts.

```sh
python3 tools/celerctl.py -p "$PORT" shell bat
python3 tools/celerctl.py -p "$PORT" shell "cfg bat_pd $CELL_MV,$PD_MV"
sleep 4
python3 tools/celerctl.py -p "$PORT" shell bat
```

This one-point approximation assumes a proportional response. Check it
against a second meter reading at a different charge level. The setting
persists across reboots. Use `cfg bat_pd 0` to restore the factory conversion.

### Idle power

With no saved settings the backlight starts at 70%. After 15 seconds
without input it drops to a quarter of the selected brightness (5% floor).
At 60 seconds the PWM duty reaches zero and the OS stops presenting app
frames. Settings controls brightness and the timeout. A timeout below 30
seconds moves dimming to its midpoint. “Sempre” (zero) disables both stages.
Apps can hold the screen on with `System.keepAwake(true)`.

Touch or press BOOT to wake. The wake contact is consumed until release.
The GT911 stays available and Wi-Fi stays connected by default.
The LCD has no software-controlled sleep pin. In standby the RGB controller
continues scanning at a requested 28 MHz. Wake restores the previous pixel
clock, including any fallback after a FIFO underrun.

The board enables [dynamic frequency scaling](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/system/power_management.html)
with a 160 MHz minimum and 320 MHz maximum, plus Bluetooth controller modem
sleep. The scheduler and peripheral locks determine the actual clock.
The RGB driver holds `ESP_PM_NO_LIGHT_SLEEP` for the lifetime of the panel.
Automatic standby keeps the OS running. Compare current at BAT under the
same network and display load to measure savings.

The 160 MHz floor keeps MEM_CLK at 160 MHz at both ends of the range on
ESP-IDF 6.2-beta1. A 40 MHz floor caused repeated RGB FIFO underruns on
the battery-powered board, even after recovery reduced the pixel clock
to 28 MHz. With the 160 MHz floor the first 4,000 VSYNC events included
standby and wake at the 46 Hz profile with zero underruns or timeouts.
The estimated charge rose when the backlight dimmed. The voltage-based
estimate varies with load and cannot measure the change in current.

### RGB display

The [RGB LCD controller](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/peripherals/lcd/rgb_lcd.html) uses two RGB565 framebuffers in PSRAM. By default the panel scans continuously at the [Guition BSP's 34 MHz pixel clock](https://github.com/Guition-JC/Guition/blob/df479feaa903231bcdd60217b66647a6c8fce183/components/board/guition_boards/jc1060f570c/board_devices.yaml), about 39.8 Hz including blanking. At maximum brightness the backlight stays high for all 1,024 timer counts. AXI-GDMA reads have priority over DMA2D copies. PPA and DMA2D transfers use 16-byte bursts to limit contention for PSRAM.

The display task and RGB interrupts run on core 1. The Bluetooth controller, Bluedroid and JavaScript run on core 0. The audio profile also keeps the RGB interrupt handler in IRAM. A shared interrupt handler counts FIFO underruns before ESP-IDF clears the status. On an underrun or a 75 ms timeout the display task realigns the FIFO and DMA on the selected buffer. Each recovery from a new underrun lowers the pixel clock one step from 39.6 to 34 to 28 MHz. Rebooting restores the configured clock.

For opaque DMA2D updates spanning the full width and at least half the height, the compositor prepares the next buffer, copies the rows above and below the update with DMA2D (CPU fallback for fewer than eight rows or a failed transfer) and waits for the GDMA link switch before reusing the old buffer. The DMA may still be reading it at VSYNC. Small updates and direct drawing still target the current buffer. The second framebuffer costs 1,228,800 bytes. The RGB data lines are mapped in byte-swapped order to avoid a full-frame conversion.

### Display refresh profiles

The Guition reads `rgb_hz` at boot. The setting controls scanout on the 1024 × 600 panel. Game rendering speed and full-screen copies are separate measurements.

| `rgb_hz` | Requested pixel clock | Total pixels per line × lines per frame | Nominal refresh |
| --- | ---: | ---: | ---: |
| 40 (default) | 34 MHz | 1344 × 635 | 39.84 Hz |
| 46 | 39.6 MHz | 1344 × 635 | 46.40 Hz |
| 60 (bench only, failed physical validation) | 39.6 MHz | 1080 × 610 | 60.11 Hz |

Both faster profiles keep the pixel clock below [Espressif's 40 MHz recommendation for the 16-bit bus](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/peripherals/lcd/rgb_lcd.html). The 46 Hz setting retains the board's original sync pulses and porches. Check the entire physical screen for flicker, shifting, stripes and clipped edges.

**Avoid the 60 Hz timing on the JC1060F570C tested here.** Shortening the inactive intervals produced 4,000 VSYNC events in 66.552 seconds and passed all 16 swipe checks. Under subsequent load the controller reported two underruns and a timeout. The person observing the screen reported a black panel. Switching to the default profile and rebooting restored the image.

On 2026-12-18 the CLRN + Bluetooth audio build at `rgb_hz=46` passed the six intermediate drag positions, cancellation, boundary and 16-swipe checks. The controller recorded 5,000 VSYNC events in 107.768 seconds (46.40 Hz), 266 buffer switches, a longest interval of 23.469 ms, zero underruns and zero timeouts. Anemoia was running during the last 2,000 events. Keep PPA and DMA2D bursts at 16 bytes. An earlier 64-byte test produced six underruns and one timeout.

Save any game in progress before rebooting. To enable the 46 Hz profile over USB, run

```sh
python3 tools/celerctl.py -p "$PORT" shell "cfg rgb_hz 46"
python3 tools/celerctl.py -p "$PORT" reboot
```

To recover even if the screen is unreadable, repeat both commands with `40` in place of `46`. Safe mode, an unreadable NVS and unrecognized settings use the original board timing.

Run `python3 tools/native/bench_s31/display/drag.py "$PORT" --cycles 8` and watch the physical panel during the last 16 swipes. The header and page indicator must remain fixed during motion, with no horizontal split or wraparound. The script checks pixels in memory and listens for raw USB `LCD underrun` warnings between gestures. A physical check is still needed to detect a scanout offset. Check `celerctl logcat --dump --grep 'RGB vsync|RGB realinhado'` for missed refreshes.

With IDF 6.1.1, the same 12 fast swipes produced 17 LCD underrun warnings at 34 MHz with long bursts and zero at 28 MHz with short bursts. At the 100th buffer switch the new configuration recorded 1,631 VSYNC events in 49.828 seconds (32.7 Hz including idle time), with zero 75 ms timeouts.

With on-demand refresh at 28 MHz on IDF 6.2-beta1 and the RGB interrupt on core 1, 5,000 VSYNC events took 152.639 seconds. The longest interval was 35.682 ms with zero timeouts. The panel still flickered visibly on a static Bluetooth screen.

On 2026-12-18 the audio build with continuous refresh at 34 MHz and full backlight duty passed the 16-swipe test and completed Classic discovery. It recorded 5,000 VSYNC events in 125.505 seconds (39.84 Hz), 244 buffer switches, a maximum interval of 27.310 ms, zero underruns and zero timeouts. Four captures of the idle Bluetooth screen matched. The person observing that same screen confirmed the flicker had stopped. This run did not test audio playback.

The default profile reserves 64 KiB of internal RAM for allocations such as DMA descriptors, task stacks and the Bluetooth controller. Ordinary allocations over 128 bytes prefer PSRAM. The previous 32 KiB reserve coincided with an early Bluetooth fault and rollback during testing.

Check the physical display, touch, `shell sd`, `shell date` across a reset and the microphone level. A wired DHCP lease shows **LAN** in the launcher. Test audio playback with a connected speaker, RS485 with a second endpoint and battery voltage with a known cell.

Pin assignments follow the [Guition board description](https://github.com/Guition-JC/Guition/tree/df479feaa903231bcdd60217b66647a6c8fce183/components/board/guition_boards/jc1060f570c) and [factory demo](https://github.com/Guition-JC/Guition/tree/df479feaa903231bcdd60217b66647a6c8fce183/example/FactoryDemo/JC1060F570-FactoryDemo).

## microSD

A 16 GB FAT32 card on the bench mounted at 20 MHz in 4-bit mode and passed a 32 KiB transfer, then timed out during a longer write. The profile uses 1-bit SDR at 10 MHz. After inserting a card at runtime, use `python3 tools/celerctl.py -p "$PORT" shell "sd mount"` to mount it without formatting. The `sd` command reports available space. If a card stays busy after a failed write, stop all card activity before removing power. A CPU reset alone can leave the card powered.

To check writes before installing an app, run `python3 tools/celerctl.py -p "$PORT" sd-check`. The command creates a 16-byte file and then an 8,209-byte file under `/sd`, each with a fresh name and random data. It reads each file back, compares every byte and checks removal. This samples small and multi-sector transfers. It cannot certify the entire card or guarantee persistence across power loss.

If readback fails, stop writes. Once the board is idle, disconnect all power for ten seconds and repeat the check. If it still fails, preserve the original card for recovery and try a known-good FAT32 card. Avoid launching a partially updated app.

**Every form of `sd format` erases the card.** Back up all readable files first. Check that shell help on the running firmware lists the chosen option. Older firmware may ignore extra arguments and still schedule formatting. On a mounted card the firmware records the card ID checksum and sector count, consumes the request once on software restart and reformats only a matching card. When no filesystem is mounted, plain `sd format` only initializes a volume if mounting fails. The size-limited form on the S31 can identify the card directly through SDMMC, even with a damaged filesystem. Leave the same card inserted throughout.

The optional `probe` requires a mounted card. Before formatting, the firmware writes distinct patterns to selected 512-byte sectors, then reads the entire sample back. After the reboot, use `sd` to inspect the result. `sobreposicoes` counts reads that returned another sampled sector's pattern. Other mismatches also count toward `erros`. If any sample fails, the OS leaves the card unmounted for that boot. A successful sample does not verify every address. Use a full write and read test on a PC to establish usable capacity.

For a disposable test card, `sd format 256MB` limits the entire layout to the first 256,000,000 bytes, including the partition offset. The command accepts integer sizes from 64MB to 256MB. This option requires a native raw SD slot. The S31 tests eight sectors with immediate readback before creating the volume. On failure it retries at 400 kHz and may issue an erase command confined to the selected range. If the test still fails, it stops without creating the filesystem. Otherwise, it tests one sector per 64 KiB within the requested range, writes all patterns before reading them back and tries a smaller range if a mismatch occurs. The firmware verifies the resulting FAT32 partition against the limit in the MBR. Check `sd` for the resulting sector count and errors before installing, then verify again after a reboot. The filesystem has less space available than the raw limit. This layout follows the card and does not restrict a replacement card. Keep all valuable files on reliable storage.

With verification enabled by default, `apps install --sd` skips identical files and stages all changed package files on the card before replacing any of them. Leave enough free space for the staged files. The installer verifies each replacement and processes the package manifest last. Each file is replaced separately. If the connection drops during replacement, rerun the install with the complete package after checking the card. The installer removes obsolete files from the app folder, so keep saves in app data.

## Rendering and CPU optimizations

The performance profile uses the IDF toolchain's S31 ISA, tuning and single-precision floating-point ABI. It builds the OS, renderer and Duktape with `-O3`, keeps IEEE floating-point behavior and uses the performance setting for mbedTLS. The standalone RV32 CLRN builder also uses `-O3` and XespV on its optimized path. The reference and Xtensa builds retain `-O2`.

The renderer aligns PSRAM sprites to 64 bytes. For rectangles at least 64 pixels wide covering 8,192 pixels or more, it uses the [Pixel Processing Accelerator](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/peripherals/ppa.html) for fills and DMA2D for opaque RGB565 copies. The driver handles cache synchronization and completes the transfer before either buffer is reused. Short aligned fills can use XespV stores of eight pixels. The software renderer handles rotation, transparency, unsupported layouts and unavailable accelerators.

On the native canvas, `System.drawJPG` can use the [hardware JPEG decoder](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/peripherals/jpeg.html) for baseline color images with dimensions divisible by 16, up to 2 megapixels and 1 MiB of compressed input. The streaming decoder remains available for scaled images and when memory is tight.

### Reproduce the display test

Use Python with Pillow and pyserial. Start with a fresh host directory and an unused device app name. The test draws for about nine seconds, writes timings in milliseconds to the device log and returns to the launcher. The captured pattern checks JPEG channel order, rectangle boundaries and adjacent pixels.

```sh
bench=tools/native/bench_s31/display
work=$(mktemp -d)
python3 "$bench/check.py" --build "$work/S31Bench"
ctl() { python3 tools/celerctl.py -p "$PORT" "$@" ; }
ctl shell "mkdir /local/apps/S31Bench"
for f in main.js app.json test.jpg; do
    ctl push "$work/S31Bench/$f" "/local/apps/S31Bench/$f"
done
ctl shell rescan
sleep 1
# Wait until the final frame is on the panel. USB reads it in strips.
display_ready() { ctl logcat --dump | grep "PERF31 pronto" | tail -1; }
previous=$(display_ready)
ctl apps run S31Bench
for n in {1..12}; do
    sleep 1
    ready=$(display_ready)
    if [ -n "$ready" ] && [ "$ready" != "$previous" ]; then break; fi
done
test -n "$ready" && test "$ready" != "$previous" || exit 1
ctl screencap "$work/display.png"
python3 "$bench/check.py" --check "$work/display.png"
ctl logcat --dump | grep PERF31
```

After the app exits, remove the temporary copy with `ctl rm -r /local/apps/S31Bench` and `ctl shell rescan`.

### Bench results before the dual-buffer change (2026-12-18)

Guition JC1060F570C, IDF 6.1.1, CPU at 320 MHz and PSRAM at 200 MHz. The baseline is the previous firmware on this board. The optimized column shows medians from three runs after the final update. Each rectangle test uses 12 fill-and-present cycles after one warm-up. Present includes OS work. The measured time covers the application and compositor workload.

| Workload | Baseline | Optimized |
| --- | ---: | ---: |
| 1024 × 600 | 935 ms | 556 ms |
| 510 × 300 at (25, 51) | 149 ms | 70 ms |
| 160 × 120 at (311, 134) | 25 ms | 14 ms |
| Four 800 × 384 JPEG draws from LittleFS | 383 ms | 123 ms |

The three synchronized PNG captures were byte-identical. Each passed the RGB565 rectangle and JPEG checks. During earlier concurrent OTA testing, crash records pointed to Bluetooth controller code. This did not recur in the final bench run. Long-duration Bluetooth reliability remains unverified.
