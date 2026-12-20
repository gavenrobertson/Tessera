cmake_minimum_required(VERSION 3.20)
project(tessera VERSION 0.1.0 DESCRIPTION "Cursor on Target (CoT) messages in modern C++" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

string(COMPARE EQUAL "${CMAKE_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}" TESSERA_TOP_LEVEL)
option(TESSERA_TLS "Support TAK Server over TLS (needs OpenSSL)" ON)
option(TESSERA_BUILD_TOOLS "Build the tessera command-line tool" ${TESSERA_TOP_LEVEL})
option(TESSERA_BUILD_TESTS "Build the tests" ${TESSERA_TOP_LEVEL})
option(TESSERA_WERROR "Treat warnings as errors" OFF)
option(TESSERA_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(TESSERA_FUZZ "Build the libFuzzer parser target (Clang only)" OFF)

include(FetchContent)

# Fuzz build: every target below, including the fetched pugixml, gets coverage
# instrumentation and ASan/UBSan, so libFuzzer sees edges inside the parser and
# memory errors there are caught. Only fuzz_parse links the libFuzzer runtime.
if(TESSERA_FUZZ)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "TESSERA_FUZZ needs Clang (set CXX=clang++)")
  endif()
  add_compile_options(-fsanitize=fuzzer-no-link,address,undefined
                      -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# pugixml: use an installed copy if there is one, otherwise fetch it.
# The fuzz build always fetches it, since an installed copy isn't instrumented.
if(NOT TESSERA_FUZZ)
  find_package(pugixml 1.11 CONFIG QUIET)
endif()
if(NOT pugixml_FOUND)
  FetchContent_Declare(pugixml
    GIT_REPOSITORY https://github.com/zeux/pugixml.git
    GIT_TAG v1.14
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(pugixml)
endif()

add_library(tessera_warnings INTERFACE)
if(MSVC)
  target_compile_options(tessera_warnings INTERFACE /W4 $<$<BOOL:${TESSERA_WERROR}>:/WX>)
else()
  target_compile_options(tessera_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    $<$<BOOL:${TESSERA_WERROR}>:-Werror>)
endif()
if(TESSERA_SANITIZE)
  target_compile_options(tessera_warnings INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(tessera_warnings INTERFACE -fsanitize=address,undefined)
endif()

add_library(tessera src/cot.cpp src/net.cpp)
add_library(tessera::tessera ALIAS tessera)
target_include_directories(tessera PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(tessera PUBLIC cxx_std_20)
target_link_libraries(tessera PRIVATE pugixml::pugixml $<BUILD_INTERFACE:tessera_warnings>)

set(TESSERA_HAS_TLS 0)
if(TESSERA_TLS)
  find_package(OpenSSL 1.1.1)
  if(OpenSSL_FOUND)
    target_link_libraries(tessera PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    set(TESSERA_HAS_TLS 1)
  else()
    message(WARNING "OpenSSL not found: building without TLS (tls:// endpoints will be refused)")
  endif()
endif()
target_compile_definitions(tessera PRIVATE TESSERA_HAS_TLS=${TESSERA_HAS_TLS})

if(TESSERA_BUILD_TOOLS)
  add_executable(tessera_cli tools/tessera_cli.cpp)
  set_target_properties(tessera_cli PROPERTIES OUTPUT_NAME tessera)
  target_link_libraries(tessera_cli PRIVATE tessera tessera_warnings)

  add_executable(position_report examples/position_report.cpp)
  target_link_libraries(position_report PRIVATE tessera tessera_warnings)
endif()

if(TESSERA_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(TESSERA_FUZZ)
  add_executable(fuzz_parse tests/fuzz_parse.cpp)
  target_compile_options(fuzz_parse PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_parse PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_parse PRIVATE tessera)
endif()

include(GNUInstallDirs)
install(TARGETS tessera)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(TESSERA_BUILD_TOOLS)
  install(TARGETS tessera_cli)
endif()
