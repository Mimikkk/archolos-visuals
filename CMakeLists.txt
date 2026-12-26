cmake_minimum_required(VERSION 3.21)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
project(zVisuals CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(GENERATE_UNION_API_LIB ON CACHE BOOL "" FORCE)
# one build for each engine: -DENGINE=G2A (Gothic II Night of the Raven, Archolos) or -DENGINE=G1 (Gothic I)
set(ENGINE G2A CACHE STRING "G2A or G1")
set(GOTHIC_API_${ENGINE} ON CACHE BOOL "" FORCE)
add_subdirectory(deps/union-api)
add_subdirectory(deps/gothic-api)

add_library(zVisuals SHARED src/Plugin.cpp src/Light.cpp src/Post.cpp src/Post11.cpp src/Scene.cpp src/Shadow.cpp src/Grass.cpp src/Litter.cpp src/Rock.cpp src/Profile.cpp src/Sparks.cpp src/zVisuals.rc)
set_property(SOURCE src/zVisuals.rc PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Shader.hlsl;${CMAKE_CURRENT_SOURCE_DIR}/art/grass.dxt;${CMAKE_CURRENT_SOURCE_DIR}/art/detail0.dxt;${CMAKE_CURRENT_SOURCE_DIR}/art/detail1.dxt;${CMAKE_CURRENT_SOURCE_DIR}/art/detail2.dxt;${CMAKE_CURRENT_SOURCE_DIR}/art/detail3.dxt")
target_link_libraries(zVisuals PRIVATE gothic_api union_api_lib)
target_compile_options(zVisuals PRIVATE /bigobj /W3 /wd4005 /wd4996 /utf-8)
target_compile_definitions(zVisuals PRIVATE _CRT_SECURE_NO_WARNINGS)

