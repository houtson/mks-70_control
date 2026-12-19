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

add_executable(mks70_ssd1309_test ssd1309_test.cpp)
target_link_libraries(mks70_ssd1309_test PRIVATE pico_stdlib hardware_spi)
pico_add_extra_outputs(mks70_ssd1309_test)
