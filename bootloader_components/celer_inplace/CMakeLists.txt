# Aplicador de OTA das placas de slot unico (CONFIG_CELEROS_OTA_INPLACE).
# Nas demais o arquivo compila vazio e o bootloader fica como era.
idf_component_register(SRCS "celer_inplace.c"
                       PRIV_INCLUDE_DIRS "../../main/OTA"
                       PRIV_REQUIRES bootloader_support esp_rom esp_hal_wdt)
