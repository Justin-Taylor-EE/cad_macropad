# Toolchain file for the GNU Arm toolchain shipped with STM32CubeCLT.
#
# Finds arm-none-eabi-gcc in this order:
#   1. -DARM_TOOLCHAIN_DIR=<dir containing arm-none-eabi-gcc>
#   2. the newest C:/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin
#   3. PATH
# and Ninja from the newest C:/ST/STM32CubeCLT_*/Ninja/bin unless CMAKE_MAKE_PROGRAM is set.

set(CMAKE_SYSTEM_NAME      Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

if(NOT ARM_TOOLCHAIN_DIR)
  file(GLOB _clt_dirs "C:/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin")
  if(_clt_dirs)
    list(SORT _clt_dirs COMPARE NATURAL ORDER DESCENDING)
    list(GET _clt_dirs 0 ARM_TOOLCHAIN_DIR)
  endif()
endif()

# Use CubeCLT's Ninja too, so the build does not depend on PATH.
if(NOT CMAKE_MAKE_PROGRAM)
  file(GLOB _clt_ninja "C:/ST/STM32CubeCLT_*/Ninja/bin/ninja.exe")
  if(_clt_ninja)
    list(SORT _clt_ninja COMPARE NATURAL ORDER DESCENDING)
    list(GET _clt_ninja 0 _ninja)
    set(CMAKE_MAKE_PROGRAM "${_ninja}" CACHE FILEPATH "Ninja from STM32CubeCLT")
  endif()
endif()

if(ARM_TOOLCHAIN_DIR)
  set(_prefix "${ARM_TOOLCHAIN_DIR}/arm-none-eabi-")
else()
  set(_prefix "arm-none-eabi-")
endif()

if(CMAKE_HOST_WIN32)
  set(_exe ".exe")
endif()

set(CMAKE_C_COMPILER   "${_prefix}gcc${_exe}")
set(CMAKE_ASM_COMPILER "${_prefix}gcc${_exe}")
set(CMAKE_CXX_COMPILER "${_prefix}g++${_exe}")
set(CMAKE_OBJCOPY      "${_prefix}objcopy${_exe}" CACHE FILEPATH "objcopy")
set(CMAKE_SIZE         "${_prefix}size${_exe}"    CACHE FILEPATH "size")

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
