cmake_minimum_required(VERSION 3.16)
project(ReplicantMiniPeak VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(RMP_BUILD_APP   "Build the SDL2 handheld application" ON)
option(RMP_BUILD_TOOLS "Build headless tools (rmp_test + rmp_render)" ON)
option(RMP_TARGET_A53  "Tune C code for Cortex-A53/A55 (RK3566, H700, A133P)" OFF)
set(RMP_RUST_LIB "" CACHE FILEPATH "Path to prebuilt libpeak_ffi.a (defaults to target/release/libpeak_ffi.a)")

add_compile_options(-Wall -Wextra -Wno-unused-parameter)
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  add_compile_options(-Wno-format-truncation)
endif()
add_compile_definitions(_POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
if(RMP_TARGET_A53)
  add_compile_options(-mcpu=cortex-a53 -O2 -fno-math-errno)
endif()

if(NOT RMP_RUST_LIB)
  set(RMP_RUST_LIB "${CMAKE_SOURCE_DIR}/target/release/libpeak_ffi.a")
endif()

add_library(peak_ffi STATIC IMPORTED GLOBAL)
set_target_properties(peak_ffi PROPERTIES
  IMPORTED_LOCATION "${RMP_RUST_LIB}"
  INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/crates/peak-ffi/include"
)

find_package(Threads REQUIRED)
set(RMP_SYS_LIBS m Threads::Threads)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(APPEND RMP_SYS_LIBS dl)
endif()
if(APPLE)
  find_library(SECURITY_FW Security)
  if(SECURITY_FW)
    list(APPEND RMP_SYS_LIBS ${SECURITY_FW})
  endif()
endif()

if(RMP_BUILD_TOOLS)
  add_executable(rmp_test tools/rmp_test.c)
  target_link_libraries(rmp_test PRIVATE peak_ffi ${RMP_SYS_LIBS})

  add_executable(rmp_render tools/rmp_render.c)
  target_link_libraries(rmp_render PRIVATE peak_ffi ${RMP_SYS_LIBS})

  enable_testing()
  add_test(NAME ffi_core COMMAND rmp_test)
endif()

if(RMP_BUILD_APP)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED sdl2)
  add_executable(replicantminipeak
    platform/linux/main.c
    platform/linux/ui.c
    platform/linux/gfx.c
    platform/linux/input.c
    platform/linux/midi_linux.c
  )
  target_include_directories(replicantminipeak PRIVATE ${SDL2_INCLUDE_DIRS})
  target_compile_options(replicantminipeak PRIVATE ${SDL2_CFLAGS_OTHER})
  target_link_libraries(replicantminipeak PRIVATE peak_ffi ${SDL2_LDFLAGS} ${RMP_SYS_LIBS})
endif()
