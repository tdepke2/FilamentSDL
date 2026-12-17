# Import spdlog for logging utilities.
fetch_archive_declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog
    GIT_TAG v1.17.0
    GIT_SHALLOW TRUE
)
list(APPEND FETCH_PENDING "spdlog")

# Populate all of the pending content.
foreach(CONTENT_NAME IN LISTS FETCH_PENDING)
    message(STATUS "Fetching sources for ${CONTENT_NAME}...")
    fetch_archive_make_available(${CONTENT_NAME})
    message("")
endforeach()
unset(FETCH_PENDING)

set(RESOURCE_BINS "")

filament_compile_materials(
    OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/material"
    OUTPUT_VAR "RESOURCE_BINS"
    PROG_FLAGS -a vulkan -p desktop
    SOURCES
    materials/texturedLit.mat
)

filament_compile_materials(
    OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/material"
    OUTPUT_VAR "RESOURCE_BINS"
    PROG_FLAGS -a vulkan -p desktop
    SOURCES
    materials/bakedColor.mat
)

filament_resource_gen(
    OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/resources"
    OUTPUT_VAR "RESGEN_SOURCE"
    ARCHIVE_NAME "resources"
    RESOURCES ${RESOURCE_BINS}
)

add_library(demo_engine_src
    DebugNormals.h
    FilamentMmdLoader.cpp
    FilamentMmdLoader.h
    FileInputStream.cpp
    FileInputStream.h
    GltfTest.cpp
    GltfTest.h
    InputStream.h
    MemoryInputStream.cpp
    MemoryInputStream.h
    MmdLoader.cpp
    MmdLoader.h
    StbUsage.cpp
    ${RESGEN_SOURCE}
)

# Specify where to find the header files to include.
target_include_directories(demo_engine_src PUBLIC .)

target_include_directories(demo_engine_src PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")

# Link to libraries and set C++ compilation version.
target_link_libraries(demo_engine_src PUBLIC
    fsdl_filament_app
    Filament::Basis_transcoder
    Filament::Camutils
    Filament::Dracodec
    Filament::Filamat
    Filament::Filameshio
    Filament::Geometry
    Filament::Gltfio
    Filament::Gltfio_core
    Filament::Ktxreader
    Filament::Shaders
    Filament::Uberzlib
    spdlog::spdlog
)
fsdl_add_cxx_properties(demo_engine_src)

add_executable(demo_engine
    main.cpp
)
target_link_libraries(demo_engine PRIVATE demo_engine_src)
fsdl_add_cxx_properties(demo_engine)

# Add tests if this is the main project and testing is enabled.
if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME AND BUILD_TESTING)
    add_subdirectory(tests)
endif()
