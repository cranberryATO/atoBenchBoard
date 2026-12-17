cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME atoBenchBoard)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    ${CMAKE_SOURCE_DIR}/Src/ato_error.c
    ${CMAKE_SOURCE_DIR}/Src/ato_app.c
    ${CMAKE_SOURCE_DIR}/Src/ato_cli.c
    ${CMAKE_SOURCE_DIR}/Src/ato_cli_test.c
    ${CMAKE_SOURCE_DIR}/Src/ato_uart.c
    ${CMAKE_SOURCE_DIR}/Src/ato_adc.c
    ${CMAKE_SOURCE_DIR}/Src/ato_analog.c
    ${CMAKE_SOURCE_DIR}/Src/ato_gpio.c
    ${CMAKE_SOURCE_DIR}/Src/ato_gpio_af_g47x.c
    ${CMAKE_SOURCE_DIR}/Src/ato_tim.c
    ${CMAKE_SOURCE_DIR}/Src/ato_usb.c
    ${CMAKE_SOURCE_DIR}/Src/ato_usb_cdc.c
    ${CMAKE_SOURCE_DIR}/Src/ato_usb_desc.c
    ${CMAKE_SOURCE_DIR}/Src/ato_can.c
    ${CMAKE_SOURCE_DIR}/Src/ato_can_publisher.c
)

# TinyUSB (USB device stack), copied by tools/tinyusb/update.sh;
# configuration: Inc/tusb_config.h
set(TINYUSB_DIR ${CMAKE_SOURCE_DIR}/Middlewares/Third_Party/tinyusb/src)
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${TINYUSB_DIR}/tusb.c
    ${TINYUSB_DIR}/common/tusb_fifo.c
    ${TINYUSB_DIR}/device/usbd.c
    ${TINYUSB_DIR}/class/cdc/cdc_device.c
    ${TINYUSB_DIR}/portable/st/stm32_fsdev/dcd_stm32_fsdev.c
    ${TINYUSB_DIR}/portable/st/stm32_fsdev/fsdev_common.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    ${CMAKE_SOURCE_DIR}/Drivers/BSP
    ${TINYUSB_DIR}
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
