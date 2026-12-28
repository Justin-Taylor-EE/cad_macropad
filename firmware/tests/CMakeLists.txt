cmake_minimum_required(VERSION 3.22)

# Unit tests for the hardware-independent part of the macro firmware. They run on the PC:
#   cmake -S tests -B build/tests -G Ninja && cmake --build build/tests && build/tests/macropad_tests
project(macropad_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(APP ${CMAKE_CURRENT_LIST_DIR}/../App)

add_executable(macropad_tests
  test_main.c
  fakes.c
  ${APP}/Src/app.c
  ${APP}/Src/kbd.c
  ${APP}/Src/led.c
  ${APP}/Src/macro_text.c
  ${APP}/Src/player.c
  ${APP}/Src/storage.c
)
target_include_directories(macropad_tests PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${APP}/Inc ../Core/Inc)
target_compile_options(macropad_tests PRIVATE -O1 -g -Wall -Wextra)

enable_testing()
add_test(NAME macropad_tests COMMAND macropad_tests)
