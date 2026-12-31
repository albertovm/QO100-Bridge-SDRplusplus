cmake_minimum_required(VERSION 3.20)
project(qo100_bridge LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(SDRPP_SDK "" CACHE PATH "SDR++ source checkout")
set(VOLK_GENERATED "" CACHE PATH "Directory containing generated volk/volk.h")
set(VOLK_SOURCE "" CACHE PATH "VOLK source checkout")
set(SDRPP_APP "/Applications/ Radio/SDR++.app" CACHE PATH "Target SDR++ app")
set(FW "${SDRPP_APP}/Contents/Frameworks")
foreach(required "${SDRPP_SDK}/core/src/module.h" "${VOLK_GENERATED}/volk/volk.h"
                 "${FW}/libsdrpp_core.dylib" "${FW}/libportaudio.2.dylib")
  if(NOT EXISTS "${required}")
    message(FATAL_ERROR "Missing ${required}; see scripts/prepare-sdk.sh")
  endif()
endforeach()
add_library(qo100_bridge SHARED src/module.cpp src/cat.cpp src/engine.cpp src/log.cpp)
set_target_properties(qo100_bridge PROPERTIES PREFIX "" SUFFIX ".dylib")
target_include_directories(qo100_bridge PRIVATE include "${SDRPP_SDK}/core/src"
  "${SDRPP_SDK}/core/src/imgui" "${VOLK_GENERATED}" "${VOLK_SOURCE}/include" /opt/homebrew/include)
target_link_libraries(qo100_bridge PRIVATE "${FW}/libsdrpp_core.dylib"
  "${FW}/libportaudio.2.dylib" "${FW}/iio")
set_target_properties(qo100_bridge PROPERTIES
  BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@loader_path/../Frameworks")

# Pluto source with a saved-IP fallback for hosts without Bonjour discovery.
add_library(qo100_plutosdr_source SHARED pluto-source/main.cpp)
set_target_properties(qo100_plutosdr_source PROPERTIES PREFIX "" OUTPUT_NAME "plutosdr_source" SUFFIX ".dylib"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/pluto-source"
  BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@loader_path/../Frameworks")
target_include_directories(qo100_plutosdr_source PRIVATE include "${SDRPP_SDK}/core/src"
  "${SDRPP_SDK}/core/src/imgui" "${VOLK_GENERATED}" "${VOLK_SOURCE}/include" /opt/homebrew/include)
target_link_libraries(qo100_plutosdr_source PRIVATE "${FW}/libsdrpp_core.dylib"
  "${FW}/iio" "${FW}/ad9361" "${FW}/libvolk.3.3.dylib")
