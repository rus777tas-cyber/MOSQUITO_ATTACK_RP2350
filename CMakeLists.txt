# Standalone RP2350 game module targets.
# The parent project owns Pico SDK, FatFs, DVI, audio output, and launcher APIs.

if(NOT DEFINED GAME_ENGINE_ROOT OR GAME_ENGINE_ROOT STREQUAL "")
    message(FATAL_ERROR "Set GAME_ENGINE_ROOT to the GAME_ENGINE_RP2350 source directory")
endif()

function(add_mosquito_attack_rp2350_target target_name)
    add_library(${target_name} STATIC
        src/game.c
        src/ticket_dispenser.c
        src/audio.cpp
        src/audio_files.cpp
        src/native_game.cpp
        src/mosquito_setup.cpp
    )

    target_include_directories(${target_name}
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/src
        PRIVATE
            ${GAME_ENGINE_ROOT}/include
            ${GAME_ENGINE_ROOT}/src/platform/rp2350
    )

    target_compile_features(${target_name} PRIVATE c_std_11 cxx_std_17)
    target_compile_definitions(${target_name} PRIVATE
        MOSQUITO_GPKG_ASSETS_ONLY=1
    )
    target_link_libraries(${target_name} PRIVATE
        pico_stdlib
        hardware_gpio
        pico_sync
        pico-fatfs-sd
    )
endfunction()

add_mosquito_attack_rp2350_target(mosquito_attack_rp2350)
add_mosquito_attack_rp2350_target(mosquito_attack_rp2350_usb_host)
target_compile_definitions(mosquito_attack_rp2350_usb_host PRIVATE
    GAME_ENGINE_USB_HOST_ENABLED=1
)
