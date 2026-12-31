cmake_minimum_required(VERSION 3.16)

# Placa alvo: veja boards/boards.json (default smartdisplay).
# Passar no configure: idf.py -DCELEROS_BOARD=cyd ...
set(CELEROS_BOARD "smartdisplay" CACHE STRING "CelerOS target board")

# sdkconfig POR DIRETORIO DE BUILD. Sem -DSDKCONFIG o IDF usa o sdkconfig da
# RAIZ, compartilhado por todo build dir configurado assim: em 2026-11-06 o
# build do watch gravou nele USB_NATIVE/PHONE_LINK/32MB e o build seguinte do
# 4848 herdou tudo — o TinyUSB tomou o GPIO19 (SDA do GT911) e o touch morreu.
# Aqui o default vira <build>/sdkconfig e os defaults da placa entram sozinhos;
# -DSDKCONFIG/-DSDKCONFIG_DEFAULTS explicitos (CI, comandos do AGENTS) vencem.
if(NOT SDKCONFIG)
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig" CACHE STRING "sdkconfig deste build dir")
endif()
if(NOT SDKCONFIG_DEFAULTS AND NOT DEFINED ENV{SDKCONFIG_DEFAULTS})
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;boards/${CELEROS_BOARD}/sdkconfig.defaults")
endif()


if(CELEROS_BOARD STREQUAL "guition-s31")
    list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/main/Boards/guition-s31/CelerFramebuffer")
    list(APPEND EXCLUDE_COMPONENTS LovyanGFX)
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
if("${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}" VERSION_LESS "6.2")
    message(FATAL_ERROR "CelerOS usa NimBLE e I2S do ESP-IDF 6.2. Ative v6.2-beta1 (ver .tool-versions) e use um novo diretorio de build.")
endif()
project(CelerOS VERSION 1.23.1)

# O IDF ja fornece -march (inclui XespV e XespLoop), -mtune e ABI ilp32f
# para o S31. Preservar essas flags e a semantica IEEE do JavaScript.
if(IDF_TARGET STREQUAL "esp32s31" AND CONFIG_COMPILER_OPTIMIZATION_PERF)
    foreach(component main CelerFramebuffer duktape)
        idf_component_get_property(lib ${component} COMPONENT_LIB)
        target_compile_options(${lib} PRIVATE -O3)
    endforeach()
endif()

# O DAC do IDF 6.2 mudou. Nenhuma placa usa video composto. Remover
# apenas o painel CVBS da unidade de plataformas, sem alterar o submodulo.
if(IDF_TARGET STREQUAL "esp32")
    idf_component_get_property(lgfx LovyanGFX COMPONENT_LIB)
    idf_component_get_property(lgfx_dir LovyanGFX COMPONENT_DIR)
    set(v1 "${lgfx_dir}/src/lgfx/v1")
    set(platforms "${v1}/lgfx_v1_platforms.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${platforms}")
    file(READ "${platforms}" drivers)
    string(REPLACE "#include \"platforms/esp32/Panel_CVBS.inl\"" "" drivers "${drivers}")
    set(filtered "${CMAKE_BINARY_DIR}/lgfx_platforms.cpp")
    file(GENERATE OUTPUT "${filtered}" CONTENT "${drivers}")
    get_target_property(sources ${lgfx} SOURCES)
    list(FILTER sources EXCLUDE REGEX "(^|/)lgfx_v1_platforms[.]cpp$")
    set_property(TARGET ${lgfx} PROPERTY SOURCES "${sources};${filtered}")
    target_include_directories(${lgfx} PRIVATE "${v1}")
endif()

# GCC 16: -Oz recupera flash na CYD, mantendo a folga de 64 KiB no slot OTA.
# O duktape cuida do proprio nivel (components/duktape/CMakeLists.txt).
if(IDF_TARGET STREQUAL "esp32" AND CONFIG_COMPILER_OPTIMIZATION_SIZE)
    foreach(component main LovyanGFX)
        idf_component_get_property(lib ${component} COMPONENT_LIB)
        target_compile_options(${lib} PRIVATE -Oz)
    endforeach()
    # Sem isto cada arquivo ganha copias proprias das mesmas funcoes de
    # std::string (21 so de _M_create): 4 KB. So no main; o desenho fica igual.
    idf_component_get_property(lib main COMPONENT_LIB)
    target_compile_options(${lib} PRIVATE -fno-ipa-sra)
endif()
