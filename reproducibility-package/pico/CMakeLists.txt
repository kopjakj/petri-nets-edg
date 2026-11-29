cmake_minimum_required(VERSION 3.13)

# All RP2040/RP2350 firmware of the study, built from ../lib.
#
#   export PICO_SDK_PATH=/abs/path/pico-sdk
#   export FREERTOS_KERNEL_PATH=/abs/path/FreeRTOS-Kernel   (Raspberry Pi fork)
#   cmake -S pico -B build-sim -G Ninja -DEDG_TARGET=sim -DPICO_NO_PICOTOOL=1
#   cmake --build build-sim
#
# EDG_TARGET=sim builds for the RP2040 (rp2040js, Wokwi), EDG_TARGET=hw for the
# RP2350 of the Pico 2 W. Every target produces .elf, .bin, .hex and .map.
#
# Targets: jobshop jobshop_rev levelcrossing parking sensorchoice
#          sensorchoice_v1 (version-1 offer rule) kitting mixer

set(EDG_LIB "${CMAKE_CURRENT_LIST_DIR}/../lib")
get_filename_component(EDG_LIB "${EDG_LIB}" ABSOLUTE)

if(NOT PICO_SDK_PATH AND DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH "$ENV{PICO_SDK_PATH}")
endif()
if(NOT FREERTOS_KERNEL_PATH AND DEFINED ENV{FREERTOS_KERNEL_PATH})
    set(FREERTOS_KERNEL_PATH "$ENV{FREERTOS_KERNEL_PATH}")
endif()

set(EDG_TARGET sim CACHE STRING "sim = RP2040, hw = RP2350 Pico 2 W")
if(EDG_TARGET STREQUAL "sim")
    set(PICO_PLATFORM rp2040)
    set(PICO_BOARD pico)
elseif(EDG_TARGET STREQUAL "hw")
    set(PICO_PLATFORM rp2350-arm-s)
    set(PICO_BOARD pico2_w)
else()
    message(FATAL_ERROR "EDG_TARGET must be sim or hw")
endif()
message(STATUS "EDG_TARGET=${EDG_TARGET} -> ${PICO_PLATFORM} ${PICO_BOARD}")

# The emulator does not reproduce tickless idle faithfully; all firmware uses
# the periodic 10 Hz tick of lib/FreeRTOSConfig.h.
add_compile_definitions(configUSE_TICKLESS_IDLE=0)

include(${EDG_LIB}/pico_sdk_import.cmake)
project(edg_pn_pico C CXX ASM)
pico_sdk_init()

set(FREERTOS_CONFIG_FILE_DIRECTORY ${EDG_LIB} CACHE STRING "")
include(${EDG_LIB}/FreeRTOS_Kernel_import.cmake)

add_library(edg STATIC ${EDG_LIB}/edg.c)
target_include_directories(edg PUBLIC ${EDG_LIB})
target_link_libraries(edg PUBLIC pico_stdlib FreeRTOS-Kernel-Heap4)

add_library(edg_pn STATIC ${EDG_LIB}/edg_pn.c)
target_include_directories(edg_pn PUBLIC ${EDG_LIB})
target_link_libraries(edg_pn PUBLIC edg)

function(edg_firmware name source)
    add_executable(${name} ${source})
    target_compile_definitions(${name} PRIVATE ${ARGN})
    target_link_libraries(${name} edg_pn edg pico_stdlib FreeRTOS-Kernel-Heap4)
    pico_enable_stdio_usb(${name} 0)
    pico_enable_stdio_uart(${name} 1)
    pico_add_extra_outputs(${name})
endfunction()

foreach(model jobshop jobshop_rev levelcrossing parking sensorchoice)
    edg_firmware(${model} models/main.c MODEL_${model}=1)
endforeach()
edg_firmware(sensorchoice_v1 models/main.c MODEL_sensorchoice=1 EDG_PN_V1=1)
edg_firmware(kitting samples/01-kitting-cell/main.c)
edg_firmware(mixer   samples/02-batch-mixer/main.c)
