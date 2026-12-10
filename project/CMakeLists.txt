# jd2015 - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(jd2015 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.14.0 REQUIRED CONFIG)
endif ()
rexglue_project(jd2015 OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(JD2015_HOST_SOURCES src/jd2015_hooks.cpp src/ldi.cpp src/nui_bridge.cpp src/native_object.cpp src/native_tuner.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(jd2015_common OBJECT ${JD2015_HOST_SOURCES})
rexglue_setup_host_library(jd2015_common)
set(JD2015_XENIA "${CMAKE_CURRENT_SOURCE_DIR}/../deps/xenia" CACHE PATH "Patched Xenia checkout")
set(JD2015_SDK_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../deps/rexglue-sdk" CACHE PATH "Pinned SDK source")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(JD2015_WEBCAM_SOURCE "${JD2015_XENIA}/src/xenia/kernel/nui/webcam_kinect.cc")
set(JD2015_DIRECT_WEBCAM "${CMAKE_CURRENT_BINARY_DIR}/native-webcam/webcam_direct.cc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${JD2015_WEBCAM_SOURCE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_direct_webcam.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_direct_webcam.py"
  "${JD2015_WEBCAM_SOURCE}" "${JD2015_DIRECT_WEBCAM}" COMMAND_ERROR_IS_FATAL ANY)
add_library(jd2015_lzx STATIC "${JD2015_XENIA}/third_party/mspack/lzxd.c")
target_include_directories(jd2015_lzx PRIVATE "${JD2015_XENIA}/third_party/mspack")
target_include_directories(jd2015_common PRIVATE "${JD2015_XENIA}/third_party/mspack" "${JD2015_SDK_SOURCE}/src")

add_library(jd2015_camera STATIC src/native_camera.cpp
  "${JD2015_XENIA}/src/xenia/kernel/nui/kinect_camera.cc"
  "${JD2015_DIRECT_WEBCAM}"
  "${JD2015_XENIA}/src/xenia/kernel/nui/pose_estimator.cc"
  "${JD2015_XENIA}/src/xenia/kernel/nui/onnx_model.cc"
  "${JD2015_XENIA}/src/xenia/kernel/nui/nui_data_store.cc"
  "${JD2015_XENIA}/src/xenia/kernel/nui/body_renderer.cc")
target_include_directories(jd2015_camera PUBLIC compat src "${JD2015_XENIA}/src" "${JD2015_XENIA}")
target_compile_definitions(jd2015_camera PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(jd2015_camera PUBLIC SDL3::SDL3)
target_link_libraries(jd2015_common PRIVATE jd2015_camera)
add_executable(jd2015_camera_smoke src/camera_smoke.cpp)
add_executable(jd2015_direct_pose_tests src/direct_pose_test.cpp)

target_link_libraries(jd2015_camera_smoke PRIVATE jd2015_camera)
add_custom_command(TARGET jd2015_camera_smoke POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:jd2015_camera_smoke>")

if (WIN32)
  add_executable(jd2015 WIN32 src/main.cpp)
else ()
  add_executable(jd2015 src/main.cpp)
endif ()

rexglue_setup_target(jd2015)
set(JD2015_PATCHED_GPU "${JD2015_SDK_SOURCE}/out/win-amd64/rexgpu-xenos-vulkan.dll" CACHE FILEPATH "Patched Vulkan runtime")
if(EXISTS "${JD2015_PATCHED_GPU}")
  # The SDK's normal runtime-copy step provides the stock module. Apply our
  # local Kinect GPU fixes afterwards, without changing the installed SDK.
  add_custom_command(TARGET jd2015 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${JD2015_PATCHED_GPU}" "$<TARGET_FILE_DIR:jd2015>")
endif()
target_link_libraries(jd2015 PRIVATE jd2015_common jd2015_lzx jd2015_camera)
if(WIN32)
  target_link_options(jd2015 PRIVATE "LINKER:/MAP:${CMAKE_CURRENT_BINARY_DIR}/jd2015.map")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(jd2015_fix_codegen
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/fix_codegen.py"
  DEPENDS jd2015_codegen
  VERBATIM)
add_dependencies(jd2015_recompiled jd2015_fix_codegen)
add_dependencies(jd2015_common jd2015_fix_codegen)
add_dependencies(jd2015 jd2015_fix_codegen)

add_executable(jd2015_ldi_tests src/ldi_test.cpp src/ldi.cpp)
rexglue_apply_target_settings(jd2015_ldi_tests)
target_include_directories(jd2015_ldi_tests PRIVATE "${JD2015_XENIA}/third_party/mspack")
target_link_libraries(jd2015_ldi_tests PRIVATE rex::sdk jd2015_lzx)
rexglue_configure_target(jd2015_ldi_tests)

# Game artwork is extracted locally from the owner's container, never distributed.
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../private/icon/jd2015.ico")
  enable_language(RC)
  file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../private/icon/jd2015.ico" JD2015_ICON)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/jd2015_icon.rc" "1 ICON \"${JD2015_ICON}\"\n")
  target_sources(jd2015 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/jd2015_icon.rc")
endif()
enable_testing()
add_test(NAME direct_pose COMMAND jd2015_direct_pose_tests)
add_test(NAME ldi COMMAND jd2015_ldi_tests)
