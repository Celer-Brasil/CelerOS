# Componente principal do CelerOS.
#
# FONTOs sao adicionados conforme os modulos sao portados do Arduino para o
# ESP-IDF (WiFi/httpd/OTA/FS ainda nao entram no build). O spike_main.cpp e
# o entry point provisorio ate main.cpp virar app_main().

# USB device nativo (TinyUSB, CDC dupla) so para placas com GPIO19/20 livres
# e habilitacao explicita (CELEROS_USB_NATIVE). Na SmartDisplay 4848S040 o
# GPIO19 e o SDA do touch GT911: o celerctl roda na UART via SerialLink.
set(CELEROS_SRCS
    "Assets/Fonts/CelerFonts.cpp"
    "Hardware/BoardIO.cpp"
    "Display/ScreenCapture.cpp"
    "main.cpp"
    "Compat/CelerCompat.cpp"
    "FileSystem/FileSystem.cpp"
    "Display/Backlight.cpp"
    "Display/Icon.cpp"
    "WebManager/WebManager.cpp"
    "WebManager/WebAuth.cpp"
    "WebManager/WifiSetupPortal.cpp"
    "OTA/OtaManager.cpp"
    "OTA/OtaTarget.cpp"
    "Kernel/Core/CelerKernel.cpp"
    "Kernel/Core/CodeCache.cpp"
    "Kernel/Core/TlsReserve.cpp"
    "Kernel/AppRunner.cpp"
    "Kernel/CrashRecord.cpp"
    "Kernel/TimeManager.cpp"
    "Kernel/Alarms.cpp"
    "Kernel/Notifications.cpp"
    "Kernel/Services.cpp"
    "Kernel/AppServices.cpp"
    "Kernel/DeviceStats.cpp"
    "Kernel/MemWatch.cpp"
    "Kernel/MemoryManager.cpp"
    "Kernel/BootGuard.cpp"
    "Kernel/UpdateService.cpp"
    "Launcher/LauncherUI.cpp"
    "Runtime/JSBindings.cpp"
    "Runtime/JsGfx.cpp"
    "Runtime/JsUi.cpp"
    "Runtime/JsSystem.cpp"
    "Runtime/JsNet.cpp"
    "Runtime/JsFs.cpp"
    "Runtime/JsKeypad.cpp"
    "Runtime/JsSystemApps.cpp"
    "Runtime/JsTimers.cpp"
    "Runtime/JsSvc.cpp"
    "Runtime/JsModules.cpp"
    "Runtime/JsStorage.cpp"
    "Runtime/JsSensors.cpp"
    "Settings/TouchCalibrator.cpp"
    "Utils/PinStore.cpp"
    "Utils/CelerSettings.cpp"
    "Utils/Settings.cpp"
    "Utils/AppGrants.cpp"
    "Utils/AppStore.cpp"
    "Utils/AppZip.cpp"
    "Utils/AppPackage.cpp"
    "USBDevice/USBDevice.cpp"
    "USBDevice/CelerShell.cpp"
    "USBDevice/DebugBridge.cpp"
    "USBDevice/HostLink.cpp"
    "USBDevice/JsDebugger.cpp"
    "USBDevice/LogPersist.cpp"
    "USBDevice/SerialLink.cpp"
    "UI/Kui.cpp"
    "UI/Keyboard.cpp"
    "Launcher/Screens.cpp"
    "Launcher/AlarmScreen.cpp"
    "Launcher/WatchPanels.cpp"
    "Launcher/NotificationAlert.cpp"
    "Hardware/Buttons.cpp"
    "Hardware/InputBus.cpp"
    "Runtime/JsInput.cpp"
    "Hardware/PowerPolicy.cpp"
    "Display/ScreenPower.cpp"
)
if(CONFIG_CELEROS_LAUNCHER_HOME)
    list(APPEND CELEROS_SRCS "Launcher/Home.cpp")
endif()
if(CONFIG_CELEROS_JS_GPIO)
    list(APPEND CELEROS_SRCS "Runtime/JsGpio.cpp")
endif()
# I2C generico (API 54): bus cru para apps + helper que adota o I2C0 do
# touch/PMU/OLED. O protocolo dos devices (PCA9685 etc.) e dep JS.
if(CONFIG_CELEROS_JS_I2C)
    list(APPEND CELEROS_SRCS "Hardware/I2cBus.cpp" "Runtime/JsI2c.cpp")
endif()
# Encoder de quadratura (API 55): hardware PCNT, contagem fora do JS.
if(CONFIG_CELEROS_JS_ENCODER)
    list(APPEND CELEROS_SRCS "Hardware/Encoder.cpp" "Runtime/JsEncoder.cpp")
endif()
# DHT11/DHT22 (API 55): protocolo de microssegundos no C++.
if(CONFIG_CELEROS_JS_DHT)
    list(APPEND CELEROS_SRCS "Hardware/Dht.cpp" "Runtime/JsDht.cpp")
endif()
# Audio digital (I2S) — CELEROS_AUDIO: player WAV/QOA (PcmFeed do AI.speak
# incluido), sintetizador chiptune e o decodificador QOA. O tom analogico
# (LEDC) do BoardIO fica no build: e o caminho do System.playTone em toda
# placa (a CYD tem alto-falante analogico). Sem a opcao, os stubs inline dos
# headers (AudioPlayer.h/MusicSynth.h/BoardIO.h) mantem os contratos JS.
if(CONFIG_CELEROS_AUDIO)
    list(APPEND CELEROS_SRCS "Hardware/AudioPlayer.cpp" "Hardware/MusicSynth.cpp" "Hardware/Audio/qoa.c")
endif()
# Microfone (I2S1 de captura + objeto Mic) — CELEROS_MIC: cao e watch.
if(CONFIG_CELEROS_MIC)
    list(APPEND CELEROS_SRCS "Runtime/JsMic.cpp")
endif()
# Fisica nativa (verlet) — CELEROS_JS_PHYSICS: a dep celeros.physics
# feature-detecta; sem o binding, P.verletFast sai e o P.verlet JS segue.
if(CONFIG_CELEROS_JS_PHYSICS)
    list(APPEND CELEROS_SRCS "Runtime/JsPhysics.cpp")
endif()
# Camera (API 35): bindings + driver esp32-camera (managed, entra pela regra
# do idf_component.yml) + quirc vendado. O objeto JS so nasce na placa com
# pinos de camera no perfil E app com a permission "camera".
set(CELEROS_CAMERA_REQUIRES)
if(CONFIG_CELEROS_JS_CAMERA)
    list(APPEND CELEROS_SRCS "Runtime/JsCamera.cpp")
    list(APPEND CELEROS_CAMERA_REQUIRES esp32-camera quirc)
endif()
# USB Host (API 48): core generico em C++ (pilha do IDF + transfers crus) e o
# objeto JS USB.*. Nenhum driver de dispositivo mora aqui — impressora/HID
# sao JS sobre a API. CELEROS_USB_HOST nunca convive com USB device (TinyUSB)
# nem com a USJ no mesmo OTG (Kconfig garante).
if(CONFIG_CELEROS_USB_HOST)
    list(APPEND CELEROS_SRCS "USBHost/UsbDesc.cpp" "USBHost/UsbHost.cpp" "Runtime/JsUsb.cpp")
endif()
# Perfil sem vidro (CELEROS_UI=n, placas headless): a pilha de video sai do
# build — Kui, launcher visual, capturas, icones, fontes e as bindings de
# desenho. O catalogo do LauncherUI (scan/launch/autostart) fica: sem ele o
# shell/web nao abre app nenhum. LovyanGFX fornece os headers comuns
# e o miniz do AppZip. O painel headless nao instancia o motor grafico.
if(NOT CONFIG_CELEROS_UI)
    list(REMOVE_ITEM CELEROS_SRCS
        "Assets/Fonts/CelerFonts.cpp"
        "Display/ScreenCapture.cpp"
        "Display/Icon.cpp"
        "UI/Kui.cpp"
        "UI/Keyboard.cpp"
        "Settings/TouchCalibrator.cpp"
        "Launcher/Screens.cpp"
        "Launcher/AlarmScreen.cpp"
        "Launcher/WatchPanels.cpp"
        "Launcher/NotificationAlert.cpp"
        "Runtime/JsGfx.cpp"
        "Runtime/JsUi.cpp"
        "Runtime/JsKeypad.cpp"
    )
endif()
# Aceleradores de jogo (API 33): corpo rigido nativo; o drawSprite vive no
# JsGfx.cpp atras do mesmo #if
if(CONFIG_CELEROS_JS_GAME_ACCEL)
    list(APPEND CELEROS_SRCS "Runtime/JsRigid.cpp")
endif()
# Spike de codigo nativo carregavel (API 57): blob Xtensa de arquivo -> PSRAM
# -> esp_cache_msync -> ponteiro. So e compilar em placa que ligar a flag
# (default n; o smartdisplay liga) — sem PSRAM nao ha rota de execucao.
if(CONFIG_CELEROS_JS_NATIVE)
    list(APPEND CELEROS_SRCS "Runtime/JsNative.cpp")
endif()

if(CONFIG_CELEROS_KEYRING)
    list(APPEND CELEROS_SRCS "Utils/Keyring.cpp" "USBDevice/KeyringImport.cpp")
endif()
# Objeto AI (API 18/24): ~10 KB de transporte LLM/TTS. Desligado na CYD, onde
# os apps de IA ja estao fora da imagem de dados (boards/boards.json).
if(CONFIG_CELEROS_JS_AI)
    list(APPEND CELEROS_SRCS "Runtime/JsAi.cpp")
endif()
# Wake word on-device "Hi Celer" (microWakeWord proprio sobre TFLite Micro):
# detector em task propria + objeto WakeWord + o frontend de features
# (vendored, mesma pipeline do treino). So no build da placa que ligar.
if(CONFIG_CELEROS_WAKE_WORD)
    # O kiss_fftr.cc do frontend inclui _kiss_fft_guts.h por nome. Preferir
    # a copia local antes dos headers diferentes do esp-tflite-micro.
    set(frontend_dir "${CMAKE_CURRENT_SOURCE_DIR}/Hardware/Wake/frontend/tensorflow/lite/experimental/microfrontend/lib")
    file(GLOB CELEROS_WAKE_FRONTEND CONFIGURE_DEPENDS "${frontend_dir}/*.cc")
    list(APPEND CELEROS_SRCS "Hardware/WakeWord.cpp" "Runtime/JsWake.cpp"
         ${CELEROS_WAKE_FRONTEND})
    # alocacoes pequenas do frontend na PSRAM (ver Hardware/Wake/psram_alloc.h)
    set_source_files_properties(${CELEROS_WAKE_FRONTEND} PROPERTIES COMPILE_OPTIONS
        "-iquote;${frontend_dir};-include;${CMAKE_CURRENT_SOURCE_DIR}/Hardware/Wake/psram_alloc.h")
endif()
# esp_driver_usb_serial_jtag: so e puxado pelo SerialLink com
# CELEROS_LINK_ON_USJ (dog); nas demais boards o linker descarta o driver
set(CELEROS_PRIV_REQUIRES esp-tls esp_driver_uart esp_driver_usb_serial_jtag)
# (depois do set acima: um append antes dele era sobrescrito)
if(CONFIG_CELEROS_JS_NATIVE)
    # System.nativeScreen (API 60): linhas do blob ate o framebuffer do
    # painel por GDMA (esp_async_memcpy)
    list(APPEND CELEROS_PRIV_REQUIRES esp_driver_dma)
endif()
if(CONFIG_CELEROS_WAKE_WORD)
    list(APPEND CELEROS_PRIV_REQUIRES esp-tflite-micro)
endif()
if(CONFIG_CELEROS_USB_NATIVE)
    list(APPEND CELEROS_PRIV_REQUIRES esp_tinyusb)
else()
    list(REMOVE_ITEM CELEROS_SRCS "USBDevice/USBDevice.cpp")
endif()
# Sem PSRAM: buffer do fopen de 512 B no lugar de 4 KB contiguos
if(NOT CONFIG_SPIRAM)
    list(APPEND CELEROS_SRCS "FileSystem/StdioBuffer.c")
endif()
if(CONFIG_IDF_TARGET_ESP32 AND NOT CONFIG_SPIRAM)
    list(APPEND CELEROS_SRCS "Utils/TinflRom.c")
endif()
# Celer Link (Bluetooth BLE entre CelerOS) + CelerNet (malha por flood de
# advertising, API 26) + Pack (matilha: caps/envelopes/handoff de musica,
# API 27): NimBLE C API do IDF, sem wrapper. As fontes somem do build
# quando o board nao liga o BT — os objetos JS CelerLink/CelerNet/Pack
# simplesmente nao existem. O bt vai no REQUIRES publico (padrao dos
# exemplos NimBLE do IDF): os headers do host entram no include path do main.
set(CELEROS_BT_REQUIRES)
if(CONFIG_CELEROS_BLUETOOTH)
    list(APPEND CELEROS_SRCS "Bluetooth/CelerLink.cpp" "Bluetooth/LinkWifi.cpp" "Bluetooth/CelerNet.cpp" "Bluetooth/NetKeys.cpp" "Pack/Pack.cpp" "Pack/PackId.cpp" "Pack/Provision.cpp" "Pack/Resources.cpp" "Pack/DataLink.cpp" "Pack/AudioRes.cpp" "Pack/CamRes.cpp" "Pack/GpioRes.cpp" "Pack/SensorRes.cpp" "Pack/Reflex.cpp" "Runtime/JsLink.cpp" "Runtime/JsMesh.cpp" "Runtime/JsPack.cpp")
    list(APPEND CELEROS_BT_REQUIRES bt esp_ringbuf)  # esp_ringbuf: RX do ESP-NOW (Pack/DataLink)
    if(CONFIG_CELEROS_PHONE_LINK)
        list(APPEND CELEROS_SRCS "Bluetooth/PhoneLink.cpp" "Runtime/JsPhone.cpp" "Launcher/PhoneScreens.cpp")
    endif()
    if(CONFIG_CELEROS_BLE_HID)
        # Gamepad BLE HID (API 57): transporte cru HOGP + bindings BT.*.
        list(APPEND CELEROS_SRCS "Bluetooth/BleHid.cpp" "Runtime/JsBt.cpp")
    endif()
elseif(CONFIG_CELEROS_A2DP)
    list(APPEND CELEROS_BT_REQUIRES bt esp_hid)
    list(APPEND CELEROS_SRCS "Bluetooth/BtAudio.cpp" "Runtime/JsBtAudio.cpp")
    if(CONFIG_CELEROS_BLE_HID)
        list(APPEND CELEROS_SRCS "Bluetooth/BluedroidHid.cpp" "Runtime/JsBt.cpp")
    endif()
endif()

# ---- HAL de placas: exatamente um Boards/<placa>/Board.cpp entra no build,
# e o diretorio da placa entra no include path (BoardDisplay.h resolve para
# a placa certa). Nenhum outro arquivo pode conter #ifdef de placa.
if(NOT CELEROS_BOARD)
    set(CELEROS_BOARD "smartdisplay" CACHE STRING "CelerOS target board")
endif()
set(CELEROS_GRAPHICS LovyanGFX)
if(IDF_TARGET STREQUAL "esp32s31")
    set(CELEROS_GRAPHICS CelerFramebuffer)
    list(APPEND CELEROS_PRIV_REQUIRES esp_lcd esp_driver_sdmmc esp_codec_dev esp_eth
         esp_driver_ppa esp_driver_dma esp_driver_jpeg)
endif()
if(CELEROS_BOARD STREQUAL "smartdisplay")
    set(CELEROS_BOARD_DIR Boards/smartdisplay)
    list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/Accelerators.cpp")
elseif(CELEROS_BOARD STREQUAL "guition-s31")
    set(CELEROS_BOARD_DIR Boards/guition-s31)
    list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/Accelerators.cpp" "${CELEROS_BOARD_DIR}/Fill.S")
elseif(CELEROS_BOARD STREQUAL "cyd")
    set(CELEROS_BOARD_DIR Boards/cyd)
elseif(CELEROS_BOARD STREQUAL "cyd-vspi")
    set(CELEROS_BOARD_DIR Boards/cyd-vspi)
elseif(CELEROS_BOARD STREQUAL "spotpear-dog")
    set(CELEROS_BOARD_DIR Boards/spotpear-dog)
    # Watchdog de bateria no deep sleep: ULP-RISC-V le o ADC1 do divisor
    list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/DogUlp.cpp")
    set(CELEROS_ULP_APP ulp_dog)
    set(CELEROS_ULP_SOURCES "Boards/spotpear-dog/ulp/ulp_main.c")
    set(CELEROS_ULP_REQUIRES ulp)
    set(CELEROS_ULP_EXP "${CELEROS_BOARD_DIR}/DogUlp.cpp")
elseif(CELEROS_BOARD STREQUAL "waveshare-watch")
    set(CELEROS_BOARD_DIR Boards/waveshare-watch)
    # Servico de movimento (QMI8658: pedometro + raise) e exclusivo do watch
    list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/Motion.cpp")
    # Sentinela ULP do deep sleep (ulp/): o WatchUlp.cpp inclui o header
    # gerado ulp_watch.h; o binario e embutido no app pela macro abaixo.
    list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/WatchUlp.cpp")
    set(CELEROS_ULP_APP ulp_watch)
    set(CELEROS_ULP_SOURCES "Boards/waveshare-watch/ulp/ulp_main.c")
    set(CELEROS_ULP_REQUIRES ulp)
    set(CELEROS_ULP_EXP "${CELEROS_BOARD_DIR}/WatchUlp.cpp")
elseif(CELEROS_BOARD STREQUAL "devkit")
    set(CELEROS_BOARD_DIR Boards/devkit)
elseif(CELEROS_BOARD STREQUAL "devkit-s3")
    set(CELEROS_BOARD_DIR Boards/devkit-s3)
elseif(CELEROS_BOARD STREQUAL "esp32-cam")
    set(CELEROS_BOARD_DIR Boards/esp32-cam)
else()
    message(FATAL_ERROR "CELEROS_BOARD='${CELEROS_BOARD}' desconhecida (opcoes: smartdisplay | guition-s31 | cyd | cyd-vspi | spotpear-dog | waveshare-watch | devkit | devkit-s3 | esp32-cam)")
endif()
list(APPEND CELEROS_SRCS "${CELEROS_BOARD_DIR}/Board.cpp")

if(CONFIG_CELEROS_LP_MIX)
    if(CELEROS_ULP_APP OR CONFIG_ULP_COPROC_RESERVE_MEM LESS 6144)
        message(FATAL_ERROR "LP mix requer ULP livre e reserva de pelo menos 6144 bytes")
    endif()
    set(CELEROS_ULP_REQUIRES ulp)
    set(CELEROS_ULP_APP ulp_mix)
    set(CELEROS_ULP_SOURCES "Hardware/ulp/mix.c")
    set(CELEROS_ULP_EXP "Hardware/LpMix.cpp")
    list(APPEND CELEROS_SRCS "${CELEROS_ULP_EXP}")
endif()

if(CONFIG_CELEROS_LP_GAME)
    if(CONFIG_ULP_COPROC_RESERVE_MEM LESS 16384)
        message(FATAL_ERROR "LP game requer reserva de pelo menos 16384 bytes")
    endif()
    set(CELEROS_ULP_REQUIRES ulp)
    list(APPEND CELEROS_SRCS "Hardware/LpGame.cpp")
endif()

# O sdkconfig tem que ser DESTA placa (carimbo dos boards/<b>/sdkconfig.defaults).
# Vazio = os defaults da placa nunca entraram neste sdkconfig.
# (a varredura de requisitos do IDF roda este arquivo SEM o sdkconfig carregado)
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT CONFIG_CELEROS_SDKCONFIG_BOARD STREQUAL CELEROS_BOARD)
    message(FATAL_ERROR
        "sdkconfig ${SDKCONFIG} e da placa '${CONFIG_CELEROS_SDKCONFIG_BOARD}', "
        "mas CELEROS_BOARD='${CELEROS_BOARD}'. Use um build dir por placa com "
        "-DSDKCONFIG=<dir>/sdkconfig e "
        "-DSDKCONFIG_DEFAULTS=\"sdkconfig.defaults;boards/${CELEROS_BOARD}/sdkconfig.defaults\" "
        "(sdkconfig antigo sem carimbo: apague-o para regenerar).")
endif()

idf_component_register(
    SRCS
        ${CELEROS_SRCS}
    INCLUDE_DIRS
        "."
        "Compat"
        "Hardware/Wake/frontend"
    REQUIRES
        ${CELEROS_GRAPHICS}
        driver
        esp_adc
        esp_driver_rmt
        esp_driver_pcnt  # System.encoder (API 55): PCNT do encoder A/B
        esp_driver_touch_sens
        esp_driver_tsens
        esp_timer
        spi_flash
        esp_hw_support
        fatfs
        sdmmc
        joltwallet__esp_littlefs
        mbedtls
        Network
        Http
        System
        esp_https_ota
        app_update
        espcoredump
        nvs_flash
        esp_wifi
        esp_coex  # CelerNet: bits de malha no agendador WiFi x BLE (sempre no build pelo WiFi)
        bblanchon__arduinojson
        lwip
        esp_netif
        duktape
        ${CELEROS_BT_REQUIRES}
        ${CELEROS_CAMERA_REQUIRES}
        ${CELEROS_ULP_REQUIRES}
    PRIV_REQUIRES
        ${CELEROS_PRIV_REQUIRES}
)

if(CONFIG_CELEROS_A2DP)
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::bt idf::esp_hid)
endif()

# No S31 o IDF 6.2-beta1 permite executar CLRN com o PMP interno ligado.
# Um sdkconfig reutilizado pode ter valores explicitos que vencem os defaults.
if(IDF_TARGET STREQUAL "esp32s31")
    if(SDKCONFIG_DEFAULTS MATCHES "(^|/)sdkconfig[.]clrn(;|$)" AND
       (CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION OR NOT CONFIG_CELEROS_JS_NATIVE OR
        NOT CONFIG_SPIRAM_XIP_FROM_PSRAM OR NOT CONFIG_ESP_SYSTEM_MEMPROT_PMP))
        message(FATAL_ERROR "Perfil CLRN incompativel com o sdkconfig. Use um diretorio de build novo com os defaults da Guition.")
    endif()
    if(CONFIG_SPIRAM AND NOT CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION)
        message(WARNING "S31 de bancada: toda a PSRAM cacheavel fica RWX, inclusive o firmware XIP. Use apenas apps confiaveis.")
    endif()
endif()

# O subprojeto ULP precisa dos includes na interface do main (IDF 6.2).
# TYPE riscv seleciona o runtime do S3 e nao se aplica ao LP Core do S31.
if(CELEROS_ULP_APP OR CONFIG_CELEROS_LP_GAME)
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::ulp)
    if(CONFIG_ULP_COPROC_TYPE_LP_CORE)
        set(ulp_dir lp_core)
        set(ulp_type)
        # O runtime LP tambem compila uart_wakeup.c e o timer RTC.
        target_include_directories(${COMPONENT_LIB} INTERFACE
            "$ENV{IDF_PATH}/components/esp_driver_uart/include"
            "$ENV{IDF_PATH}/components/esp_hal_rtc_timer/${IDF_TARGET}/include")
    else()
        set(ulp_dir ulp_riscv)
        set(ulp_type TYPE riscv)
    endif()
    target_include_directories(${COMPONENT_LIB} PUBLIC
        "$ENV{IDF_PATH}/components/ulp/ulp_common/include"
        "$ENV{IDF_PATH}/components/ulp/${ulp_dir}/include"
        "$ENV{IDF_PATH}/components/ulp/${ulp_dir}/shared/include")
    if(CELEROS_ULP_APP)
        ulp_embed_binary(${CELEROS_ULP_APP} "${CELEROS_ULP_SOURCES}"
                         "${CELEROS_ULP_EXP}" ${ulp_type})
    endif()
    if(CONFIG_CELEROS_LP_GAME)
        ulp_embed_binary(ulp_game "Hardware/ulp/game.c" "Hardware/LpGame.cpp")
    endif()
endif()

target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/${CELEROS_BOARD_DIR}")

# IDF 6.1: os includes do host NimBLE nao chegam ao main via REQUIRES bt
# (o alvo do bt registra a lista depois do main). Caminhos explicitos —
# o mesmo conjunto que bt/host/nimble/CMakeLists.txt exporta como publico.
if(CONFIG_CELEROS_BLUETOOTH)
    set(CELEROS_NIMBLE $ENV{IDF_PATH}/components/bt/host/nimble)
    if(IDF_TARGET STREQUAL "esp32s31")
        target_include_directories(${COMPONENT_LIB} PRIVATE
            "$ENV{IDF_PATH}/components/bt/porting_btdm/controller/ble/include"
            "$ENV{IDF_PATH}/components/bt/porting_btdm/controller/bredr/include")
    endif()
    # pasta do esp_bt.h por alvo: o bt mapeia S3 -> esp32c3 (TARGET_SRC_NAME
    # em components/bt/CMakeLists.txt; nao existe include/esp32s3)
    if(CONFIG_IDF_TARGET_ESP32S3)
        set(CELEROS_BT_CTRL_INC esp32c3)
    else()
        set(CELEROS_BT_CTRL_INC ${IDF_TARGET})
    endif()
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "${CELEROS_NIMBLE}/nimble/porting/nimble/include"
        "${CELEROS_NIMBLE}/nimble/porting/npl/esp-idf/include"
        "${CELEROS_NIMBLE}/nimble/nimble/host/include"
        "${CELEROS_NIMBLE}/nimble/nimble/include"
        "${CELEROS_NIMBLE}/nimble/nimble/host/services/gap/include"
        "${CELEROS_NIMBLE}/nimble/nimble/host/services/gatt/include"
        "${CELEROS_NIMBLE}/nimble/nimble/host/util/include"
        "${CELEROS_NIMBLE}/nimble/nimble/transport/include"
        "${CELEROS_NIMBLE}/port/include"
        "$ENV{IDF_PATH}/components/bt/porting/include"
        "$ENV{IDF_PATH}/components/bt/porting_btdm/controller/btdm_common/include"
        # esp_bt.h do controlador (potencia de TX no ESP32 classico, CelerLink)
        "$ENV{IDF_PATH}/components/bt/include/${CELEROS_BT_CTRL_INC}/include"
        # freertos/ringbuf.h: RX do ESP-NOW dos recursos (Pack/DataLink)
        "$ENV{IDF_PATH}/components/esp_ringbuf/include"
    )
endif()

# IDF 6.1: os includes do quirc nao chegam ao main pela via normal do
# REQUIRES (mesma quirk do bt/NimBLE acima) — caminho explicito.
if(CONFIG_CELEROS_JS_CAMERA)
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../components/quirc/lib")
endif()

# ---- Paginas web: o .html e a fonte; o build gera o .gz (servido com
# Content-Encoding: gzip) e embute so ele — ~4x menos flash que o texto cru.
idf_build_get_property(python PYTHON)
set(CELEROS_WEB_PAGES)
if(CONFIG_CELEROS_WEB_SERVER)
    set(CELEROS_WEB_PAGES WebManager/filemanager.html WebManager/ota_upload.html)
    if(CONFIG_CELEROS_UI)
        list(APPEND CELEROS_WEB_PAGES WebManager/screen.html)
    endif()
endif()
foreach(page ${CELEROS_WEB_PAGES})
    get_filename_component(page_name ${page} NAME)
    set(page_gz "${CMAKE_CURRENT_BINARY_DIR}/${page_name}.gz")
    add_custom_command(
        OUTPUT ${page_gz}
        COMMAND ${python} -c "import gzip,sys; open(sys.argv[2],'wb').write(gzip.compress(open(sys.argv[1],'rb').read(), 9, mtime=0))"
                "${CMAKE_CURRENT_SOURCE_DIR}/${page}" ${page_gz}
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${page}"
        VERBATIM)
    add_custom_target(celeros_web_${page_name} DEPENDS ${page_gz})
    add_dependencies(${COMPONENT_LIB} celeros_web_${page_name})
    target_add_binary_data(${COMPONENT_LIB} ${page_gz} BINARY)
endforeach()

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    CELEROS_VERSION="1.24.2"
    CELEROS_API_LEVEL=71
)

# F3: app JS em task propria ("celerapp") — opt-in via Kconfig
if(CONFIG_CELEROS_APP_TASK)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CELEROS_APP_TASK=1)
endif()

# Forense de crash (Kernel/CrashRecord): o wrap captura causa/endereco/
# backtrace em RAM RTC ANTES do handler de verdade imprimir e reiniciar.
idf_build_set_property(LINK_OPTIONS "-Wl,--wrap=esp_panic_handler" APPEND)
if(NOT CONFIG_SPIRAM)
    idf_build_set_property(LINK_OPTIONS "-Wl,--wrap=fstat" APPEND)
endif()
# tinfl da ROM no lugar da copia do LovyanGFX: 4 KB a menos no slot da CYD
if(CONFIG_IDF_TARGET_ESP32 AND NOT CONFIG_SPIRAM)
    idf_build_set_property(LINK_OPTIONS "-Wl,--wrap=lgfx_tinfl_decompress" APPEND)
endif()
