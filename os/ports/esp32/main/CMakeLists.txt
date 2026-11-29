set(OS ${CMAKE_CURRENT_LIST_DIR}/../../..)
file(GLOB CORE ${OS}/core/src/*.c)

idf_component_register(
    SRCS main.c ${CORE} ${OS}/drivers/epd/ink_epd.c
    INCLUDE_DIRS ${OS}/core/include ${OS}/drivers/epd
    PRIV_REQUIRES driver fatfs sdmmc wear_levelling esp_timer esp_adc)

target_compile_definitions(${COMPONENT_LIB} PRIVATE INK_FONT_DIR="${OS}/core/fonts")
foreach(pack ${CONFIG_INK_FONT_PACKS})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE INK_PACK_${pack})
endforeach()

# Books in ports/esp32/books go into the internal FAT partition at flash time.
fatfs_create_spiflash_image(storage ${CMAKE_CURRENT_LIST_DIR}/../books FLASH_IN_PROJECT)
