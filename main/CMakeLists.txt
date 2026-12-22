idf_component_register(
    SRCS
        "main.c"
        "settings.c"
        "net.c"
        "weather.c"
        "almanac.c"
        "face.c"
        "alarm.c"
        "brightness.c"
        "rim.c"
        "kbd_decode.c"
        "usb_kbd.c"
        "geo.c"
        "setup_ui.c"
        "setup.c"
        "mt_font_time.c"
        "mt_font_mono.c"
    INCLUDE_DIRS ".")

# Default alarm sound(s): everything in ../spiffs is flashed to the "storage" partition.
spiffs_create_partition_image(storage ../spiffs FLASH_IN_PROJECT)

# esp-audio-player needs the I2S driver types (same fix as Waveshare's examples).
idf_build_get_property(build_components BUILD_COMPONENTS)
if("chmorgan__esp-audio-player" IN_LIST build_components AND "esp_driver_i2s" IN_LIST build_components)
    idf_component_get_property(AUDIO_PLAYER_LIB chmorgan__esp-audio-player COMPONENT_LIB)
    if(TARGET ${AUDIO_PLAYER_LIB})
        target_link_libraries(${AUDIO_PLAYER_LIB} PUBLIC idf::esp_driver_i2s)
    endif()
endif()
