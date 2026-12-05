cmake_minimum_required(VERSION 3.15)
project(windows_qr_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WINDOWS_QR_ENGINE_BUILD_TESTS "Build standalone C++17 engine unit tests" ON)

add_library(windows_qr_engine STATIC
  src/result_deduplicator.cpp
  src/decode_worker.cpp
)

add_library(windows_qr_scanner::engine ALIAS windows_qr_engine)

target_include_directories(windows_qr_engine
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

if(MSVC)
  target_compile_options(windows_qr_engine PRIVATE /W4 /permissive- /EHsc)
else()
  target_compile_options(windows_qr_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)
target_link_libraries(windows_qr_engine PUBLIC Threads::Threads)

if(WINDOWS_QR_ENGINE_BUILD_TESTS)
  enable_testing()

  add_executable(windows_qr_engine_tests
    tests/engine_core_tests.cpp
  )
  target_link_libraries(windows_qr_engine_tests PRIVATE windows_qr_engine)

  if(MSVC)
    target_compile_options(windows_qr_engine_tests PRIVATE /W4 /permissive- /EHsc)
  else()
    target_compile_options(windows_qr_engine_tests PRIVATE -Wall -Wextra -Wpedantic)
  endif()

  add_test(NAME engine_core_tests COMMAND windows_qr_engine_tests)
endif()
