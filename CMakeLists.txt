cmake_minimum_required(VERSION 3.21)
project(joycon_openvr_driver LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

include(FetchContent)

set(OPENVR_SDK_PATH "" CACHE PATH "Path to OpenVR SDK root (contains headers and lib/win64/openvr_api.lib)")

if(NOT OPENVR_SDK_PATH AND DEFINED ENV{OPENVR_SDK_PATH})
    set(OPENVR_SDK_PATH "$ENV{OPENVR_SDK_PATH}")
endif()

if(OPENVR_SDK_PATH)
    find_path(OPENVR_INCLUDE_DIR
        NAMES openvr_driver.h
        PATHS
            "${OPENVR_SDK_PATH}/headers"
            "${OPENVR_SDK_PATH}"
        NO_DEFAULT_PATH
    )

    find_library(OPENVR_API_LIB
        NAMES openvr_api
        PATHS
            "${OPENVR_SDK_PATH}/lib/win64"
            "${OPENVR_SDK_PATH}/lib"
        NO_DEFAULT_PATH
    )
endif()

if(NOT OPENVR_INCLUDE_DIR OR NOT OPENVR_API_LIB)
    message(STATUS "OPENVR_SDK_PATH not set or incomplete; fetching OpenVR from GitHub")
    FetchContent_Declare(
        openvr_sdk
        GIT_REPOSITORY https://github.com/ValveSoftware/openvr.git
        GIT_TAG master
    )
    FetchContent_MakeAvailable(openvr_sdk)

    set(OPENVR_INCLUDE_DIR "${openvr_sdk_SOURCE_DIR}/headers")
    set(OPENVR_API_LIB "${openvr_sdk_SOURCE_DIR}/lib/win64/openvr_api.lib")
    set(OPENVR_API_TARGET "")
    if(TARGET openvr_api)
        set(OPENVR_API_TARGET openvr_api)
    elseif(TARGET openvr_api64)
        set(OPENVR_API_TARGET openvr_api64)
    endif()

    if(NOT EXISTS "${OPENVR_INCLUDE_DIR}/openvr_driver.h")
        message(FATAL_ERROR "Fetched OpenVR but openvr_driver.h was not found")
    endif()

    if(NOT EXISTS "${OPENVR_API_LIB}")
        message(FATAL_ERROR "Fetched OpenVR but openvr_api.lib was not found at ${OPENVR_API_LIB}")
    endif()
endif()

find_package(hidapi CONFIG QUIET)

if(NOT hidapi_FOUND)
    find_path(HIDAPI_INCLUDE_DIR NAMES hidapi/hidapi.h)
    find_library(HIDAPI_LIB NAMES hidapi hidapi-hidraw hidapi-libusb)
    if(NOT HIDAPI_INCLUDE_DIR OR NOT HIDAPI_LIB)
        message(STATUS "hidapi not found in system paths; fetching hidapi from GitHub")
        FetchContent_Declare(
            hidapi_src
            GIT_REPOSITORY https://github.com/libusb/hidapi.git
            GIT_TAG master
        )
        FetchContent_MakeAvailable(hidapi_src)
        set(HIDAPI_INCLUDE_DIR "${hidapi_src_SOURCE_DIR}/hidapi")

        set(HIDAPI_TARGET "")
        if(TARGET hidapi::hidapi)
            set(HIDAPI_TARGET hidapi::hidapi)
        elseif(TARGET hidapi::hidapi-winapi)
            set(HIDAPI_TARGET hidapi::hidapi-winapi)
        elseif(TARGET hidapi)
            set(HIDAPI_TARGET hidapi)
        endif()

        if(NOT HIDAPI_TARGET)
            message(FATAL_ERROR "Fetched hidapi but no expected CMake target was found")
        endif()
    endif()
endif()

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(driver_joyconinput SHARED
    src/driver_main.cpp
    src/JoyconConfig.cpp
    src/JoyconCalibration.cpp
    src/JoyconHid.cpp
)

target_include_directories(driver_joyconinput PRIVATE
    include
    ${OPENVR_INCLUDE_DIR}
)

if(hidapi_FOUND)
    target_link_libraries(driver_joyconinput PRIVATE hidapi::hidapi)
elseif(HIDAPI_TARGET)
    target_link_libraries(driver_joyconinput PRIVATE ${HIDAPI_TARGET})
else()
    if(EXISTS "${HIDAPI_INCLUDE_DIR}/hidapi/hidapi.h")
        target_include_directories(driver_joyconinput PRIVATE "${HIDAPI_INCLUDE_DIR}/hidapi")
    else()
        target_include_directories(driver_joyconinput PRIVATE ${HIDAPI_INCLUDE_DIR})
    endif()
    target_link_libraries(driver_joyconinput PRIVATE ${HIDAPI_LIB})
endif()

if(OPENVR_API_TARGET)
    target_link_libraries(driver_joyconinput PRIVATE ${OPENVR_API_TARGET})
else()
    target_link_libraries(driver_joyconinput PRIVATE ${OPENVR_API_LIB})
endif()

target_link_libraries(driver_joyconinput PRIVATE nlohmann_json::nlohmann_json)

target_compile_definitions(driver_joyconinput PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

set_target_properties(driver_joyconinput PROPERTIES
    OUTPUT_NAME "driver_joyconinput"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/win64"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/win64"
)

# ---------------------------------------------------------------------------
# Calibration tool
# ---------------------------------------------------------------------------
add_executable(joycon_calibrate
    tools/joycon_calibrate.cpp
)

target_include_directories(joycon_calibrate PRIVATE
    include
)

if(hidapi_FOUND)
    target_link_libraries(joycon_calibrate PRIVATE hidapi::hidapi)
elseif(HIDAPI_TARGET)
    target_link_libraries(joycon_calibrate PRIVATE ${HIDAPI_TARGET})
else()
    if(EXISTS "${HIDAPI_INCLUDE_DIR}/hidapi/hidapi.h")
        target_include_directories(joycon_calibrate PRIVATE "${HIDAPI_INCLUDE_DIR}/hidapi")
    else()
        target_include_directories(joycon_calibrate PRIVATE ${HIDAPI_INCLUDE_DIR})
    endif()
    target_link_libraries(joycon_calibrate PRIVATE ${HIDAPI_LIB})
endif()

target_link_libraries(joycon_calibrate PRIVATE nlohmann_json::nlohmann_json)

target_compile_definitions(joycon_calibrate PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

set_target_properties(joycon_calibrate PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/win64"
)
