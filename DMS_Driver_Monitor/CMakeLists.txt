cmake_minimum_required(VERSION 3.16)
project(DMS_Driver_Monitor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Generate moc_*.cpp for every Q_OBJECT header automatically.
set(CMAKE_AUTOMOC ON)

get_filename_component(DMS_PROJECT_ROOT "${CMAKE_SOURCE_DIR}" REALPATH)
get_filename_component(DMS_BUILD_ROOT "${CMAKE_BINARY_DIR}" REALPATH)
string(FIND "${DMS_BUILD_ROOT}/" "${DMS_PROJECT_ROOT}/" DMS_BUILD_ROOT_PREFIX)
if(NOT DMS_BUILD_ROOT_PREFIX EQUAL 0)
    message(FATAL_ERROR "Build output must stay inside DMS_Driver_Monitor: ${DMS_PROJECT_ROOT}/build")
endif()

get_filename_component(DMS_SDK_DIR "${DMS_PROJECT_ROOT}/sdk" REALPATH)
string(FIND "${DMS_SDK_DIR}/" "${DMS_PROJECT_ROOT}/" DMS_SDK_ROOT_PREFIX)
if(NOT DMS_SDK_ROOT_PREFIX EQUAL 0)
    message(FATAL_ERROR "SDK path must resolve inside DMS_Driver_Monitor: ${DMS_PROJECT_ROOT}/sdk")
endif()

if(NOT EXISTS "${DMS_SDK_DIR}/include/DMSEngine.h")
    message(FATAL_ERROR "DMS SDK headers not found at ${DMS_SDK_DIR}/include")
endif()

foreach(required_library dms_v2 opencv_world rknnrt authorization file_decryption)
    find_library(${required_library}_LIBRARY
        NAMES ${required_library}
        PATHS "${DMS_SDK_DIR}/lib"
        NO_DEFAULT_PATH)
    if(NOT ${required_library}_LIBRARY)
        message(FATAL_ERROR "Missing lib${required_library}.so in ${DMS_SDK_DIR}/lib")
    endif()
    get_filename_component(resolved_library "${${required_library}_LIBRARY}" REALPATH)
    string(FIND "${resolved_library}" "${DMS_SDK_DIR}/" library_prefix)
    if(NOT library_prefix EQUAL 0)
        message(FATAL_ERROR "SDK library resolves outside DMS_Driver_Monitor/sdk: ${${required_library}_LIBRARY}")
    endif()
endforeach()

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(DMS_Driver_Monitor
    src/main.cpp
    src/camera_worker.h
    src/camera_worker.cpp
    src/dms_algorithm.h
    src/dms_algorithm.cpp
    src/main_window.h
    src/main_window.cpp)

target_include_directories(DMS_Driver_Monitor PRIVATE
    "${DMS_SDK_DIR}/include"
    "${CMAKE_SOURCE_DIR}/src")

target_link_libraries(DMS_Driver_Monitor PRIVATE
    Qt6::Widgets
    ${dms_v2_LIBRARY}
    ${opencv_world_LIBRARY}
    ${rknnrt_LIBRARY}
    ${authorization_LIBRARY}
    ${file_decryption_LIBRARY}
    pthread dl m)