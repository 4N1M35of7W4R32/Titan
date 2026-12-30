cmake_minimum_required(VERSION 3.20)
project(TITAN VERSION 1.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(TITAN_NATIVE "Optimise for this machine's CPU (binary is not portable)" OFF)
option(TITAN_POPCNT "Use the POPCNT instruction (x86-64 since about 2008)" OFF)
option(TITAN_PEXT "Use BMI2 PEXT for sliding attacks (slow on AMD before Zen 3)" OFF)
option(TITAN_SANITIZE "Build with address and undefined-behaviour sanitizers" OFF)

if(EXISTS ${CMAKE_SOURCE_DIR}/net/titan.nnue)
  set(TITAN_NET_DEPENDS ${CMAKE_SOURCE_DIR}/net/titan.nnue)
endif()
add_library(titan_core STATIC src/bitboard.cpp src/position.cpp src/movegen.cpp src/eval.cpp
  src/search.cpp src/tt.cpp src/uci.cpp src/book.cpp src/kbnk.cpp
  src/nnue.cpp src/tb.cpp src/datagen.cpp third_party/fathom/tbprobe.c
  ${CMAKE_BINARY_DIR}/embedded_net.cpp)
# The default network is compiled into the engine.
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/embedded_net.cpp
  COMMAND ${CMAKE_COMMAND} -DINPUT=${CMAKE_SOURCE_DIR}/net/titan.nnue
          -DOUTPUT=${CMAKE_BINARY_DIR}/embedded_net.cpp -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS cmake/embed.cmake ${TITAN_NET_DEPENDS}
  VERBATIM)
set_source_files_properties(third_party/fathom/tbprobe.c PROPERTIES C_STANDARD 11)
target_include_directories(titan_core PRIVATE third_party/fathom)
target_include_directories(titan_core PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(titan_core PUBLIC Threads::Threads)

if(MSVC)
  target_compile_options(titan_core PUBLIC /W4 /permissive-)
else()
  target_compile_options(titan_core PUBLIC $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wpedantic>)
endif()
if(TITAN_NATIVE)
  target_compile_options(titan_core PUBLIC $<IF:$<BOOL:${MSVC}>,/arch:AVX2,-march=native>)
endif()
if(TITAN_POPCNT AND NOT MSVC)
  target_compile_options(titan_core PUBLIC -mpopcnt)
endif()
if(TITAN_PEXT)
  target_compile_definitions(titan_core PUBLIC TITAN_PEXT)
  if(NOT MSVC)
    target_compile_options(titan_core PUBLIC -mbmi2)
  endif()
endif()
if(TITAN_SANITIZE AND NOT MSVC)
  set(SAN -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  target_compile_options(titan_core PUBLIC ${SAN})
  target_link_options(titan_core PUBLIC ${SAN})
endif()

set(TITAN_FEATURES "" CACHE STRING "Search feature set for A/B testing (empty = default)")
if(NOT TITAN_FEATURES STREQUAL "")
  target_compile_definitions(titan_core PUBLIC TITAN_FEATURES=${TITAN_FEATURES})
endif()

add_executable(titan src/main.cpp)
target_link_libraries(titan PRIVATE titan_core)
if(MINGW)
  target_link_options(titan PRIVATE -static)
endif()

# Link-time optimisation. Off by default for Clang, which needs llvm-ar or lld for it.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  set(lto_default OFF)
else()
  set(lto_default ON)
endif()
option(TITAN_LTO "Link-time optimisation" ${lto_default})
if(TITAN_LTO AND NOT TITAN_SANITIZE)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT ipo_ok)
  if(ipo_ok)
    set_target_properties(titan titan_core PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
endif()

enable_testing()
add_executable(titan_tests tests/test_main.cpp)
target_link_libraries(titan_tests PRIVATE titan_core)
add_test(NAME unit COMMAND titan_tests)
if(MINGW)
  target_link_options(titan_tests PRIVATE -static)
endif()
