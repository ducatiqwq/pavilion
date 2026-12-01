cmake_minimum_required(VERSION 3.16)
project(pavilion_pt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(OpenMP REQUIRED)

set(SOURCES
    src/main.cpp
    src/core/image.cpp
    src/accel/bvh.cpp
    src/texture/texture.cpp
    src/texture/mipmap.cpp
    src/texture/procedural.cpp
    src/texture/mapping.cpp
    src/material/basic_bsdf.cpp
    src/material/principled.cpp
    src/material/layered.cpp
    src/light/light.cpp
    src/light/envmap.cpp
    src/medium/medium.cpp
    src/camera/camera.cpp
    src/integrator/denoiser.cpp
    src/integrator/pathtracer.cpp
    src/scene/ply_loader.cpp
    src/scene/pbrt_loader.cpp
    src/scene/scene.cpp
    src/scene/test_scenes.cpp
)

add_executable(pavilion_pt ${SOURCES})
target_include_directories(pavilion_pt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pavilion_pt PRIVATE OpenMP::OpenMP_CXX)
target_compile_options(pavilion_pt PRIVATE
    -O3
    -march=native
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-missing-field-initializers
)
