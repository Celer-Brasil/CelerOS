# So o renderizador em memoria. Os drivers LL de SPI/I2C/LCD do upstream
# ainda selecionam o ESP32 classico no S31. O original fica intocado.
set(src "${PROJECT_DIR}/components/LovyanGFX/src")
set(out "${CMAKE_BINARY_DIR}/lgfx-s31")
set(v1 "${out}/lgfx/v1")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    file(MAKE_DIRECTORY "${out}")
    # O GPIO do S31 tem os dois bancos com registradores .val como no P4.
    file(COPY "${src}/" DESTINATION "${out}" PATTERN "device.hpp" EXCLUDE
         PATTERN "esp32/common.hpp" EXCLUDE)
    file(READ "${src}/lgfx/v1/platforms/esp32/common.hpp" header)
    string(REPLACE "#if defined ( CONFIG_IDF_TARGET_ESP32P4 )" "#if defined ( CONFIG_IDF_TARGET_ESP32S31 )" header "${header}")
    # A saida do PPA precisa comecar em uma linha de cache da PSRAM.
    string(REPLACE "heap_caps_malloc((length + 3) & ~3, MALLOC_CAP_SPIRAM"
                   "heap_caps_aligned_alloc(64, (length + 3) & ~3, MALLOC_CAP_SPIRAM"
                   header "${header}")
    file(GENERATE OUTPUT "${v1}/platforms/esp32/common.hpp" CONTENT "${header}")
    file(GENERATE OUTPUT "${v1}/platforms/device.hpp" CONTENT "#include \"common.hpp\"\n")
endif()
idf_component_register(
    SRCS "${v1}/lgfx_v1.cpp" "${v1}/LGFXBase.cpp" "${v1}/lgfx_fonts.cpp"
         "Framebuffer.cpp"
         "${src}/lgfx/utility/lgfx_miniz.c" "${src}/lgfx/utility/lgfx_pngle.c"
         "${src}/lgfx/utility/lgfx_qoi.c" "${src}/lgfx/utility/lgfx_qrcode.c"
         "${src}/lgfx/utility/lgfx_tjpgd.c"
    INCLUDE_DIRS "${out}"
    REQUIRES driver esp_driver_gpio esp_driver_spi esp_driver_i2c esp_timer esp_mm esp_driver_ledc esp_driver_i2s hal)
