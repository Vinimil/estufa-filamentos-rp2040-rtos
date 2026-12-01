cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.2.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_BOARD pico CACHE STRING "Board type")

include(pico_sdk_import.cmake)

# FreeRTOS-Kernel: pasta "FreeRTOS-Kernel" dentro do projeto (sem git, baixada como .zip)
set(FREERTOS_KERNEL_PATH ${CMAKE_CURRENT_LIST_DIR}/FreeRTOS-Kernel)
if (NOT EXISTS ${FREERTOS_KERNEL_PATH}/tasks.c)
    message(FATAL_ERROR "FreeRTOS-Kernel nao encontrado em ${FREERTOS_KERNEL_PATH}. Extraia o zip do FreeRTOS-Kernel V11.2.0 e renomeie a pasta para FreeRTOS-Kernel dentro do projeto.")
endif()
include(${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake)

project(Estufa_TCC C CXX ASM)

pico_sdk_init()

add_executable(Estufa
    main.c
    sensor_temperatura_ntc.c
    sensor_umidade_htu21d.c
    controle_pid_cascata.c
    interface_ihm_oled.c
    display_oled_ssd1306.c
    inteligencia_artificial.c
)

# FreeRTOSConfig.h fica na pasta do projeto
target_include_directories(Estufa PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(Estufa
    pico_stdlib
    hardware_adc
    hardware_pwm
    hardware_i2c
    hardware_gpio
    hardware_sync
    hardware_watchdog
    FreeRTOS-Kernel
    FreeRTOS-Kernel-Heap4
)

pico_enable_stdio_usb(Estufa 1)
pico_enable_stdio_uart(Estufa 0)
pico_add_extra_outputs(Estufa)