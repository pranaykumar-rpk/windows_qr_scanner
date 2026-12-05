cmake_minimum_required(VERSION 3.16)
project(windows_qr_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WINDOWS_QR_ENGINE_BUILD_TESTS "Build standalone C++17 engine unit tests" ON)
option(WINDOWS_QR_ENGINE_BUILD_BENCHMARKS "Build standalone C++17 benchmarks" ON)

# Vendored ZXing-C++ v2.3.0 (zero external network fetches at build time).
set(ZXING_READERS ON CACHE BOOL "" FORCE)
set(ZXING_WRITERS OFF CACHE BOOL "" FORCE)
set(ZXING_C_API OFF CACHE BOOL "" FORCE)
set(ZXING_EXPERIMENTAL_API OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(
  "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/zxing-cpp/core"
  "${CMAKE_CURRENT_BINARY_DIR}/zxing_core"
  EXCLUDE_FROM_ALL
)

add_library(windows_qr_engine STATIC
  src/result_deduplicator.cpp
  src/decode_worker.cpp
  src/metrics_collector.cpp
  src/zxing_cpp_decoder.cpp
)

add_library(windows_qr_scanner::engine ALIAS windows_qr_engine)

target_include_directories(windows_qr_engine
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(windows_qr_engine
  PUBLIC
    Threads::Threads
  PRIVATE
    ZXing::ZXing
)

if(MSVC)
  target_compile_options(windows_qr_engine PRIVATE /W4 /permissive- /EHsc)
else()
  target_compile_options(windows_qr_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

if(WINDOWS_QR_ENGINE_BUILD_TESTS)
  enable_testing()

  add_executable(windows_qr_engine_tests
    tests/engine_core_tests.cpp
  )
  target_link_libraries(windows_qr_engine_tests PRIVATE windows_qr_engine)
  add_test(NAME engine_core_tests COMMAND windows_qr_engine_tests)

  add_executable(windows_qr_zxing_tests
    tests/zxing_decoder_tests.cpp
  )
  target_link_libraries(windows_qr_zxing_tests PRIVATE windows_qr_engine ZXing::ZXing)
  add_test(NAME zxing_decoder_tests COMMAND windows_qr_zxing_tests)
endif()

if(WINDOWS_QR_ENGINE_BUILD_BENCHMARKS)
  add_executable(windows_qr_phase2_benchmark
    benchmarks/phase2_zxing_benchmark.cpp
  )
  target_link_libraries(windows_qr_phase2_benchmark PRIVATE windows_qr_engine ZXing::ZXing)
endif()
