cmake_minimum_required(VERSION 3.21)
project(xlCANdemo_qt6 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
# set(CMAKE_GENERATOR_PLATFORM x64 CACHE STRING "Platform for generator")
set(CMAKE_AUTOMOC ON)

# Configuration options
option(ENABLE_CAN_FD "Enable CAN-FD support (default: auto-detect)" ON)
option(ENABLE_TX_BATCHING "Enable transmit batching (improves performance)" ON)
option(ENABLE_SELFTEST "Include self-test functionality" OFF)

# Set UTF-8 encoding for MSVC compiler
if(MSVC)
    add_compile_options("/utf-8")
endif()

# Try to detect Vector XL Driver Library installation
# 1. Check environment variable
if(DEFINED ENV{VXLAPI_DIR})
  set(VXLAPI_DIR "$ENV{VXLAPI_DIR}" CACHE PATH "Vector XL Driver Library installation directory")
else()
  # 2. Try default installation path
  set(VXLAPI_DIR "C:/Vector/XL Driver Library 25.20.14.0" CACHE PATH "Vector XL Driver Library installation directory")
endif()

# Set library search paths
set(VXLAPI_LIB_DIR "${VXLAPI_DIR}/lib" CACHE PATH "Path to Vector XL Driver lib folder")
set(VXLAPI_BIN_DIR "${VXLAPI_DIR}/bin" CACHE PATH "Path to Vector XL Driver bin folder")

# Try to find Qt6
# First try to find Qt6 using CMAKE_PREFIX_PATH if set
if(DEFINED ENV{Qt6_DIR})
    set(Qt6_DIR "$ENV{Qt6_DIR}" CACHE PATH "Path to Qt6 cmake config")
endif()

if(DEFINED ENV{CMAKE_PREFIX_PATH})
    set(CMAKE_PREFIX_PATH "$ENV{CMAKE_PREFIX_PATH};${CMAKE_PREFIX_PATH}")
endif()

# Try to find Qt6 using qmake
find_program(QMAKE_EXECUTABLE NAMES qmake qmake6 PATHS ENV PATH)
if(QMAKE_EXECUTABLE)
    execute_process(
        COMMAND "${QMAKE_EXECUTABLE}" -query QT_INSTALL_PREFIX
        OUTPUT_VARIABLE QT_INSTALL_PREFIX
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(QT_INSTALL_PREFIX)
        list(APPEND CMAKE_PREFIX_PATH "${QT_INSTALL_PREFIX}")
        set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" CACHE STRING "CMake prefix path" FORCE)
        message(STATUS "Found Qt installation at: ${QT_INSTALL_PREFIX}")
    endif()
endif()

# 添加 Qt5 的明确路径
set(QT5_ROOT "C:/Qt/Qt5.15.2/5.15.2/msvc2019_64")
if(EXISTS "${QT5_ROOT}")
    list(APPEND CMAKE_PREFIX_PATH "${QT5_ROOT}")
    message(STATUS "Added Qt5 root path: ${QT5_ROOT}")
endif()

# For bridge configuration, we need Qt Core and Json modules
# Note: In Qt5, Json is part of QtCore, but we still need to find it
find_package(Qt6 COMPONENTS Core QUIET)
if(Qt6_FOUND)
    message(STATUS "Found Qt6 Core")
    # Check if Qt6 Json module exists
    find_package(Qt6 COMPONENTS Json QUIET)
    if(NOT Qt6_Json_FOUND)
        message(WARNING "Qt6 Json module not found, but Json functionality is required for bridge configuration")
    endif()
else()
    message(STATUS "Qt6 not found, trying Qt5...")
    # Try to find Qt5 as fallback
    find_package(Qt5 COMPONENTS Core QUIET)
    if(Qt5_FOUND)
        message(STATUS "Found Qt5 Core as fallback")
        set(QT_USE_QT5 TRUE)
        # In Qt5, Json is part of QtCore, so we don't need a separate module
    else()
        message(FATAL_ERROR "Neither Qt6 nor Qt5 found. Please install Qt6 or set Qt6_DIR.")
    endif()
endif()

# Find the appropriate import library
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  # 64-bit build
  set(_VXLAPI_NAMES vxlapi64 vxlapi)
  set(_PREFERRED_DLL_NAME "vxlapi64.dll")
  set(_FALLBACK_DLL_NAME "vxlapi.dll")
else()
  # 32-bit build
  set(_VXLAPI_NAMES vxlapi vxlapi64)
  set(_PREFERRED_DLL_NAME "vxlapi.dll")
  set(_FALLBACK_DLL_NAME "vxlapi64.dll")
endif()

find_library(VXLAPI_LIB NAMES ${_VXLAPI_NAMES} 
  PATHS 
    "${VXLAPI_LIB_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
  NO_DEFAULT_PATH
)

if(NOT VXLAPI_LIB)
  # try common locations inside the source tree as fallback
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi64.lib")
    set(VXLAPI_LIB "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi64.lib")
    message(STATUS "Found vxlapi64.lib in source directory")
  elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi.lib")
    set(VXLAPI_LIB "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi.lib")
    message(STATUS "Found vxlapi.lib in source directory")
  else()
    message(WARNING "Could not find vxlapi import lib. Set VXLAPI_LIB_DIR to your Vector lib folder.")
    message(STATUS "Looked in: ${VXLAPI_LIB_DIR}")
    message(STATUS "Looked in: ${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endif()

if(VXLAPI_LIB)
  message(STATUS "Found Vector XL Driver library: ${VXLAPI_LIB}")
endif()

# Find ZLG CAN library
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(ZLGCAN_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/zlgcan/zlgcan_x64")
else()
  set(ZLGCAN_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/zlgcan/zlgcan_x86")
endif()

find_library(ZLGCAN_LIB NAMES zlgcan
  PATHS 
    "${ZLGCAN_LIB_DIR}"
  NO_DEFAULT_PATH
)

if(ZLGCAN_LIB)
  message(STATUS "Found ZLG CAN library: ${ZLGCAN_LIB}")
else()
  message(WARNING "ZLG CAN library not found at ${ZLGCAN_LIB_DIR}. Bridge functionality may not work.")
endif()

add_executable(xlCANdemo_qt6
  src/main.cpp
  src/driver.cpp
  src/bridge.cpp
  src/vxlservice.cpp
  src/appcontroller.cpp
  # Bridge functionality files
  src/zlgcan_simple_driver.cpp
  src/bridge_service.cpp
  src/bridge_config.cpp
  src/bridge_controller.cpp
)

target_include_directories(xlCANdemo_qt6 PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${ZLGCAN_LIB_DIR}
)

# Add Qt include directories if found
if(QT_USE_QT5 AND Qt5_FOUND)
    target_include_directories(xlCANdemo_qt6 PRIVATE 
        ${Qt5Core_INCLUDE_DIRS}
        ${Qt5Core_INCLUDE_DIRS}/../..
    )
elseif(Qt6_FOUND)
    target_include_directories(xlCANdemo_qt6 PRIVATE 
        ${Qt6Core_INCLUDE_DIRS}
        ${Qt6Core_INCLUDE_DIRS}/../..
    )
endif()

# Add compile definitions for configuration options
if(ENABLE_CAN_FD)
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_CAN_FD=1)
else()
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_CAN_FD=0)
endif()

if(ENABLE_TX_BATCHING)
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_TX_BATCHING=1)
else()
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_TX_BATCHING=0)
endif()

if(ENABLE_SELFTEST)
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_SELFTEST=1)
else()
  target_compile_definitions(xlCANdemo_qt6 PRIVATE ENABLE_SELFTEST=0)
endif()

# Handle Qt linking based on version found
if(QT_USE_QT5 AND Qt5_FOUND)
    target_link_libraries(xlCANdemo_qt6 PRIVATE Qt5::Core ${VXLAPI_LIB} ${ZLGCAN_LIB})
elseif(Qt6_FOUND)
    target_link_libraries(xlCANdemo_qt6 PRIVATE Qt6::Core ${VXLAPI_LIB} ${ZLGCAN_LIB})
endif()



# Try to copy the appropriate vxlapi DLL based on architecture
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  # 64-bit build: prefer vxlapi64.dll
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi64.dll")
    add_custom_command(TARGET xlCANdemo_qt6 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/vxlapi64.dll"
        $<TARGET_FILE_DIR:xlCANdemo_qt6>
      COMMENT "Copy vxlapi64.dll (64-bit) from source directory to output folder"
    )
  elseif(EXISTS "${VXLAPI_BIN_DIR}/${_PREFERRED_DLL_NAME}")
    add_custom_command(TARGET xlCANdemo_qt6 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${VXLAPI_BIN_DIR}/${_PREFERRED_DLL_NAME}"
        $<TARGET_FILE_DIR:xlCANdemo_qt6>
      COMMENT "Copy ${_PREFERRED_DLL_NAME} (64-bit) from Vector bin directory to output folder"
    )
  elseif(EXISTS "${VXLAPI_BIN_DIR}/${_FALLBACK_DLL_NAME}")
    add_custom_command(TARGET xlCANdemo_qt6 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${VXLAPI_BIN_DIR}/${_FALLBACK_DLL_NAME}"
        $<TARGET_FILE_DIR:xlCANdemo_qt6>
      COMMENT "Copy ${_FALLBACK_DLL_NAME} (fallback) from Vector bin directory to output folder"
    )
  else()
    message(WARNING "Could not find ${_PREFERRED_DLL_NAME} or ${_FALLBACK_DLL_NAME} for 64-bit build")
    message(STATUS "Looked in: ${CMAKE_CURRENT_SOURCE_DIR}")
    message(STATUS "Looked in: ${VXLAPI_BIN_DIR}")
  endif()
else()
  # 32-bit build: prefer vxlapi.dll
  if(EXISTS "${VXLAPI_BIN_DIR}/${_PREFERRED_DLL_NAME}")
    add_custom_command(TARGET xlCANdemo_qt6 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${VXLAPI_BIN_DIR}/${_PREFERRED_DLL_NAME}"
        $<TARGET_FILE_DIR:xlCANdemo_qt6>
      COMMENT "Copy ${_PREFERRED_DLL_NAME} (32-bit) from Vector bin directory to output folder"
    )
  elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_PREFERRED_DLL_NAME}")
    add_custom_command(TARGET xlCANdemo_qt6 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/${_PREFERRED_DLL_NAME}"
        $<TARGET_FILE_DIR:xlCANdemo_qt6>
      COMMENT "Copy ${_PREFERRED_DLL_NAME} (32-bit) from source directory to output folder"
    )
  else()
    message(WARNING "Could not find ${_PREFERRED_DLL_NAME} for 32-bit build")
    message(STATUS "Looked in: ${VXLAPI_BIN_DIR}")
    message(STATUS "Looked in: ${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endif()
