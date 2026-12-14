cmake_minimum_required(VERSION 3.24)

project(FastTravelThinkTwice VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

set(FTTT_COMMONLIB_SOURCE_DIR "" CACHE PATH "Path to CommonLibSSE-NG source (3.7.0 or newer)")
if(FTTT_COMMONLIB_SOURCE_DIR)
    set(BUILD_TESTS OFF CACHE BOOL "Disable CommonLibSSE-NG tests" FORCE)
    set(ENABLE_SKYRIM_SE ON CACHE BOOL "Build Skyrim SE support" FORCE)
    set(ENABLE_SKYRIM_AE ON CACHE BOOL "Build Skyrim AE support" FORCE)
    set(ENABLE_SKYRIM_VR OFF CACHE BOOL "Disable Skyrim VR support" FORCE)
    add_subdirectory("${FTTT_COMMONLIB_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/CommonLibSSE-NG")
    set(CommonLibSSE_INCLUDE_DIRS "${FTTT_COMMONLIB_SOURCE_DIR}/include")
    include("${FTTT_COMMONLIB_SOURCE_DIR}/cmake/CommonLibSSE.cmake")
else()
    find_package(CommonLibSSE CONFIG REQUIRED)
endif()

add_commonlibsse_plugin(${PROJECT_NAME}
    NAME "FastTravelThinkTwice"
    AUTHOR "Fast Travel Think Twice"
    VERSION ${PROJECT_VERSION}
    USE_ADDRESS_LIBRARY
    SOURCES
        src/Plugin.cpp
        src/Menu.cpp
        src/MapTravelHook.cpp
        src/RiskManager.cpp
        src/Config.cpp
        src/TravelState.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE include)
target_precompile_headers(${PROJECT_NAME} PRIVATE include/PCH.h)
target_compile_definitions(${PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /permissive- /Zc:preprocessor /utf-8 /W4)
endif()
