cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME "$ENV{USERPROFILE}")
else()
    set(USERHOME "$ENV{HOME}")
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode "${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake")
if(EXISTS "${picoVscode}")
    include("${picoVscode}")
endif()
# ====================================================================================

set(PICO_BOARD pico2 CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(mks70_pico2 C CXX ASM)
pico_sdk_init()

add_executable(mks70_pico2
    main.cpp
    ../../src/controller.cpp
    ../../src/vecoven.cpp
)
target_include_directories(mks70_pico2 PRIVATE ../../src)
target_link_libraries(mks70_pico2 PRIVATE pico_stdlib)

pico_enable_stdio_usb(mks70_pico2 1)
pico_enable_stdio_uart(mks70_pico2 0)
pico_add_extra_outputs(mks70_pico2)

add_executable(mks70_ssd1309_test ssd1309_test.cpp ssd1309.cpp)
target_link_libraries(mks70_ssd1309_test PRIVATE pico_stdlib hardware_spi)
pico_add_extra_outputs(mks70_ssd1309_test)

add_executable(mks70_display_echo midi_display.cpp display_echo.cpp ssd1309.cpp)
target_link_libraries(mks70_display_echo PRIVATE pico_stdlib hardware_spi hardware_uart hardware_irq)
pico_enable_stdio_uart(mks70_display_echo 0)
pico_enable_stdio_usb(mks70_display_echo 0)
pico_add_extra_outputs(mks70_display_echo)

# The same panel supports the original one-pot board and the VCF breadboard.
function(add_vcf_firmware target inputs)
    add_executable(${target}
        vcf_main.cpp vcf_panel.cpp display_echo.cpp ssd1309.cpp
        ../../src/controller.cpp ../../src/vecoven.cpp
    )
    target_include_directories(${target} PRIVATE ../../src)
    target_compile_definitions(${target} PRIVATE MKS70_ADC_INPUTS=${inputs})
    target_link_libraries(${target} PRIVATE pico_stdlib hardware_adc hardware_spi hardware_uart hardware_irq)
    pico_enable_stdio_uart(${target} 0)
    pico_enable_stdio_usb(${target} 0)
    pico_add_extra_outputs(${target})
endfunction()

add_vcf_firmware(mks70_cutoff 1)
add_vcf_firmware(mks70_vcf 3)
add_vcf_firmware(mks70_panel 3)
target_compile_definitions(mks70_panel PRIVATE MKS70_PANEL=1)

add_vcf_firmware(mks70_navigation 3)
target_sources(mks70_navigation PRIVATE navigation.cpp midi_debug.cpp)
target_compile_definitions(mks70_navigation PRIVATE MKS70_PANEL=1 MKS70_NAVIGATION=1)

target_link_libraries(mks70_navigation PRIVATE hardware_flash)
