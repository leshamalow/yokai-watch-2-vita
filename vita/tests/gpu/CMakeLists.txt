# The GPU test card (main.cpp): an application of its own, installed beside the game.
#   cmake -S vita/tests/gpu -B build-gpu -G Ninja && ninja -C build-gpu
cmake_minimum_required(VERSION 3.24)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(NOT DEFINED ENV{VITASDK})
        message(FATAL_ERROR "Set VITASDK to the VitaSDK folder")
    endif()
    file(TO_CMAKE_PATH "$ENV{VITASDK}" vitasdk)
    set(CMAKE_TOOLCHAIN_FILE "${vitasdk}/share/vita.toolchain.cmake" CACHE PATH "")
endif()
project(clockwork_gpu_test C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
get_filename_component(VITA "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RT "${VITA}/../runtime")

add_executable(eboot main.cpp ${VITA}/src/gxm/device.cpp ${VITA}/src/gxm/compiler.cpp ${VITA}/src/stdio_vita.cpp)
target_include_directories(eboot PRIVATE ${VITA}/src ${RT}/src ${RT}/include)
target_compile_options(eboot PRIVATE -Wall -Wextra)
# the same precautions as the game's (vita/CMakeLists.txt)
target_link_options(eboot PRIVATE -Wl,--undefined=sceUserMainThreadStackSize -Wl,--wrap=fopen -Wl,--wrap=fclose)
target_link_libraries(eboot PRIVATE
    -Wl,--whole-archive pthread -Wl,--no-whole-archive m
    SceCtrl_stub SceDisplay_stub SceGxm_stub ScePower_stub SceShaccCg_stub)
add_custom_command(TARGET eboot POST_BUILD VERBATIM
    COMMAND "${CMAKE_COMMAND}" "-DNM=${CMAKE_NM}" "-DELF=$<TARGET_FILE:eboot>" -P "${VITA}/check_weak.cmake")
vita_create_self(eboot.bin eboot)
vita_create_vpk(clockwork_gpu.vpk CLKW00003 eboot.bin VERSION "00.01" NAME "Clockwork GPU test")
