cmake_minimum_required(VERSION 3.24)
project(blackandwhite_revived C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The port's DLL: ddraw.dll next to runblack.exe.
add_library(ddraw SHARED src/main.c src/registry.c src/game.c src/background.c src/dd7_ddraw.c src/dd7_device.c src/gpu9.c src/log.c
            src/ddraw.def)
set_target_properties(ddraw PROPERTIES OUTPUT_NAME ddraw RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ddraw
                      ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ddraw)
target_compile_definitions(ddraw PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(ddraw PRIVATE /W3 /utf-8)
target_link_libraries(ddraw PRIVATE d3d9 dxguid winmm psapi)
