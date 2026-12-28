cmake_minimum_required(VERSION 3.22)

# Firmware for the CAD macropad (STM32F405RGT6). Two programs:
#   macropad       the macro firmware (App/)
#   macropad_test  hardware bring-up / test firmware (Core/Src/main.c)
# Build:  cmake --preset debug  &&  cmake --build --preset debug
# The unit tests in tests/ run on the PC and are a separate CMake project.

if(NOT CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/gcc-arm-none-eabi.cmake")
endif()

project(macropad C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(LIB    ${CMAKE_CURRENT_LIST_DIR}/lib)
set(HAL    ${LIB}/stm32f4xx-hal-driver)
set(DEVICE ${LIB}/cmsis-device-f4)
set(TUSB   ${LIB}/tinyusb/src)

foreach(_lib cmsis-core cmsis-device-f4 stm32f4xx-hal-driver tinyusb)
  if(NOT EXISTS ${LIB}/${_lib}/.git)
    message(FATAL_ERROR "lib/${_lib} is missing. Run: git submodule update --init --depth 1")
  endif()
endforeach()

set(MCU_FLAGS -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)

# Used by both programs.
set(COMMON_SOURCES
  # Board support
  Core/Src/board.c
  Core/Src/inputs.c
  Core/Src/log.c
  Core/Src/syscalls.c

  # Device support
  ${DEVICE}/Source/Templates/gcc/startup_stm32f405xx.s
  ${DEVICE}/Source/Templates/system_stm32f4xx.c

  # HAL (only the modules enabled in stm32f4xx_hal_conf.h)
  ${HAL}/Src/stm32f4xx_hal.c
  ${HAL}/Src/stm32f4xx_hal_cortex.c
  ${HAL}/Src/stm32f4xx_hal_rcc.c
  ${HAL}/Src/stm32f4xx_hal_rcc_ex.c
  ${HAL}/Src/stm32f4xx_hal_gpio.c
  ${HAL}/Src/stm32f4xx_hal_pwr.c
  ${HAL}/Src/stm32f4xx_hal_pwr_ex.c
  ${HAL}/Src/stm32f4xx_hal_flash.c
  ${HAL}/Src/stm32f4xx_hal_flash_ex.c
  ${HAL}/Src/stm32f4xx_hal_dma.c
  ${HAL}/Src/stm32f4xx_hal_dma_ex.c
  ${HAL}/Src/stm32f4xx_hal_exti.c
  ${HAL}/Src/stm32f4xx_hal_i2c.c
  ${HAL}/Src/stm32f4xx_hal_i2c_ex.c
  ${HAL}/Src/stm32f4xx_hal_tim.c
  ${HAL}/Src/stm32f4xx_hal_tim_ex.c

  # TinyUSB: device (CDC, HID) on OTG_FS, host (hub + HID) on OTG_HS.
  # Each program's tusb_config.h picks the classes it uses.
  ${TUSB}/tusb.c
  ${TUSB}/common/tusb_fifo.c
  ${TUSB}/device/usbd.c
  ${TUSB}/class/cdc/cdc_device.c
  ${TUSB}/class/hid/hid_device.c
  ${TUSB}/host/usbh.c
  ${TUSB}/host/hub.c
  ${TUSB}/class/hid/hid_host.c
  ${TUSB}/portable/synopsys/dwc2/dwc2_common.c
  ${TUSB}/portable/synopsys/dwc2/dcd_dwc2.c
  ${TUSB}/portable/synopsys/dwc2/hcd_dwc2.c
)

# Library code is not ours: keep its warnings out of the build log.
file(GLOB _lib_sources ${DEVICE}/Source/Templates/system_stm32f4xx.c
  ${HAL}/Src/*.c ${TUSB}/*.c ${TUSB}/*/*.c ${TUSB}/*/*/*.c ${TUSB}/*/*/*/*.c)
set_source_files_properties(${_lib_sources} PROPERTIES COMPILE_OPTIONS "-w")

# add_firmware(<name> INCLUDES <dirs...> SOURCES <files...>)
# INCLUDES come before Core/Inc, so a program can bring its own tusb_config.h.
function(add_firmware NAME)
  cmake_parse_arguments(FW "" "" "INCLUDES;SOURCES" ${ARGN})

  add_executable(${NAME} ${FW_SOURCES} ${COMMON_SOURCES})
  target_include_directories(${NAME} PRIVATE
    ${FW_INCLUDES}
    Core/Inc
    ${LIB}/cmsis-core/Include
    ${DEVICE}/Include
    ${HAL}/Inc
    ${TUSB}
  )
  target_compile_definitions(${NAME} PRIVATE
    STM32F405xx
    USE_HAL_DRIVER
    HSE_VALUE=8000000U
    CFG_TUSB_MCU=OPT_MCU_STM32F4
    $<$<CONFIG:Debug>:DEBUG>
  )
  target_compile_options(${NAME} PRIVATE
    ${MCU_FLAGS}
    -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra -Wno-unused-parameter>
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-O2 -g>
  )
  target_link_options(${NAME} PRIVATE
    ${MCU_FLAGS}
    -T${CMAKE_CURRENT_LIST_DIR}/STM32F405RGTX_FLASH.ld
    --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${NAME}.map,--cref
    -Wl,--print-memory-usage
    -Wl,--no-warn-rwx-segments
  )
  set_target_properties(${NAME} PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/STM32F405RGTX_FLASH.ld)

  add_custom_command(TARGET ${NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${NAME}> ${NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${NAME}> ${NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${NAME}>
    COMMENT "Creating ${NAME}.hex and .bin")
endfunction()

add_firmware(macropad
  INCLUDES App/Inc
  SOURCES
    App/Src/main.c
    App/Src/app.c
    App/Src/flash_port.c
    App/Src/kbd.c
    App/Src/led.c
    App/Src/macro_text.c
    App/Src/player.c
    App/Src/storage.c
    App/Src/usb_descriptors.c
    App/Src/usb_ports.c
)

add_firmware(macropad_test
  SOURCES
    Core/Src/main.c
    Core/Src/ssd1306.c
    Core/Src/font5x7.c
    Core/Src/usb_app.c
    Core/Src/usb_descriptors.c
)
