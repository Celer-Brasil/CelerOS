# O duktape.c oficial fica intocado; o celeros_patch.py aplica os atalhos do
# CelerOS (ToInt32 por bits) numa copia no build dir.
set(duk_src "${CMAKE_CURRENT_LIST_DIR}/duktape.c")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(duk_patch "${CMAKE_CURRENT_LIST_DIR}/celeros_patch.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${duk_src}" "${duk_patch}")
    idf_build_get_property(python PYTHON)
    set(duk_out "${CMAKE_CURRENT_BINARY_DIR}/duktape.c")
    execute_process(COMMAND ${python} "${duk_patch}" "${duk_src}" "${duk_out}" RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "celeros_patch.py nao aplicou no duktape.c")
    endif()
    set(duk_src "${duk_out}")
endif()
idf_component_register(SRCS "${duk_src}"
                       INCLUDE_DIRS ".")
# Builtins em ROM (DUK_USE_ROM_OBJECTS/STRINGS): as tabelas geradas omitem
# campos zerados de proposito (clen etc.)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
# Placas em -Os (CYD, devkit, esp32-cam: slot de 1,6MB): o arquivo inteiro vai
# em -Oz e so o caminho quente (interpretador, operadores, chamadas e
# refcount; lista HOT do celeros_patch.py) em -O2. O -O2 no arquivo todo
# custa 23 KB e estoura a folga de 64 KB do slot OTA da CYD. As placas S3 e
# S31 ja compilam tudo em -O2/-O3 (CONFIG_COMPILER_OPTIMIZATION_PERF).
if(CONFIG_COMPILER_OPTIMIZATION_SIZE)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Oz -fno-inline-functions -fno-inline-small-functions)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CELER_DUK_HOT_SPEED)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE CELER_DUK_IRAM=${CONFIG_CELEROS_DUK_IRAM})
if(CONFIG_CELEROS_JS_CODE_FLASH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CELER_DUK_CODE_FLASH=1)
endif()
