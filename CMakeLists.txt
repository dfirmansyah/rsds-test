# Minimum required version for modern CMake practices
cmake_minimum_required(VERSION 3.10)

set(CMAKE_BUILD_TYPE "DEBUG" CACHE STRING "Sets debug build by default")

# Project definition
project(UDPProcessor CXX)

# Set the C++ standard to C++11
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

find_package( OpenGL REQUIRED )

# GLFW CMake option
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
# set(GLFW_LIBRARY_TYPE "SHARED" CACHE BOOL "" FORCE)

# GLEW CMake option
set(BUILD_UTILS OFF CACHE BOOL "" FORCE)

# Zlib CMake option
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

set(ROOTDIR "${CMAKE_SOURCE_DIR}")

add_subdirectory(${ROOTDIR}/libs/zlib-1.3.1)
add_subdirectory(${ROOTDIR}/libs/glew-2.1.0/build/cmake glew)
add_subdirectory(${ROOTDIR}/libs/glfw-3.4 glfw)

set(APP_INCLUDES
    "${ROOTDIR}/libs/zlib-1.3.1"
    "${ROOTDIR}/libs/glew-2.1.0/include"
    "${ROOTDIR}/libs/glfw-3.4/include"
    "${ROOTDIR}/src/include"
)

set(APP_SRC
    "${ROOTDIR}/src/packet_processor.cpp"
    "${ROOTDIR}/src/spx_packet_processor.cpp"
)

include_directories(udp_processor PRIVATE ${APP_INCLUDES})

# add_library(udp_processor_lib STATIC ${APP_SRC})

# Define the executable
add_executable(udp_processor
    ${APP_SRC}
    # src/udp_processor.cpp
    src/main.cpp
)

# Check if compiling on Windows (MSVC or MinGW)
if(WIN32)
    target_link_libraries(udp_processor PRIVATE zlib glew glfw)
    message(STATUS "Compiling for Windows (MinGW/MSVC). Linking Winsock.")
    # Link the Winsock library (ws2_32)
    target_link_libraries(udp_processor PRIVATE ws2_32)
else()
    target_link_libraries(udp_processor PRIVATE zlib glew glfw)
    # Assume POSIX-like system (Linux, macOS, etc.)
    message(STATUS "Compiling for POSIX-like system (Linux/macOS).")
    # No extra libraries needed for standard POSIX sockets and pthreads (handled by C++ standard library)
endif()

# The final executable will be named 'udp_processor' (or 'udp_processor.exe' on Windows)