find_package(Catch2 3 CONFIG QUIET)
if(NOT Catch2_FOUND)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(Catch2)
endif()

add_executable(tessera_tests test_time.cpp test_parse.cpp test_validate.cpp test_write.cpp test_net.cpp)
target_link_libraries(tessera_tests PRIVATE tessera tessera_warnings Catch2::Catch2WithMain)
target_compile_definitions(tessera_tests PRIVATE TESSERA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

include(Catch)
catch_discover_tests(tessera_tests)

if(TESSERA_BUILD_TOOLS AND UNIX)
  add_test(NAME cli COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/cli_test.sh $<TARGET_FILE:tessera_cli> ${PROJECT_SOURCE_DIR}/examples)
endif()
