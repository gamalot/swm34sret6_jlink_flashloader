cmake_minimum_required(VERSION 3.20)

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(TOOLCHAIN_PREFIX arm-none-eabi)
set(CMAKE_C_COMPILER ${TOOLCHAIN_PREFIX}-gcc)
set(CMAKE_ASM_COMPILER ${TOOLCHAIN_PREFIX}-gcc)
set(CMAKE_AR ${TOOLCHAIN_PREFIX}-ar)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(swm34sret6_jlink_flashloader C)

add_executable(SWM34SRET6_JLinkFlashLoader.elf
    SWM34SRET6_FlashPrg.c
)

target_compile_options(SWM34SRET6_JLinkFlashLoader.elf PRIVATE
    -mcpu=cortex-m33
    -mthumb
    -mfpu=fpv5-sp-d16
    -mfloat-abi=hard
    -ffunction-sections
    -fdata-sections
    -fno-builtin
    -fno-common
    -Os
    -Wall
    -Wextra
)

target_link_options(SWM34SRET6_JLinkFlashLoader.elf PRIVATE
    -mcpu=cortex-m33
    -mthumb
    -mfpu=fpv5-sp-d16
    -mfloat-abi=hard
    -nostartfiles
    -nostdlib
    -Wl,--gc-sections
    -T${CMAKE_CURRENT_LIST_DIR}/swm34sret6_flashloader.ld
)

