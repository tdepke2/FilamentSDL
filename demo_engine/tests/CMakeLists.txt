# Import catch2 for unit testing.
fetch_archive_declare(
    catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE
)
message(STATUS "Fetching sources for catch2...")
fetch_archive_make_available(catch2)
message("")

list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
include(Catch)

add_executable(demo_engine_src_test
    FileInputStream.test.cpp
)
target_link_libraries(demo_engine_src_test PRIVATE
    demo_engine_src
    Catch2::Catch2WithMain
)
fsdl_add_cxx_properties(demo_engine_src_test)

catch_discover_tests(demo_engine_src_test)
