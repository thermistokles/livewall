cmake_minimum_required(VERSION 3.20)
project(livewall VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

option(LIVEWALL_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# Milestone 1: an X11 desktop window with an OpenGL shader rendered into it.
find_package(X11 REQUIRED)
find_package(OpenGL REQUIRED) # libGL provides both GL and GLX

add_executable(livewall
  src/main.cpp
  src/shader_renderer.cpp
  src/x11_backend.cpp
)

target_compile_definitions(livewall PRIVATE LIVEWALL_VERSION="${PROJECT_VERSION}")
target_compile_options(livewall PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(livewall PRIVATE X11::X11 OpenGL::GL)

if(LIVEWALL_SANITIZE)
  target_compile_options(livewall PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(livewall PRIVATE -fsanitize=address,undefined)
endif()

install(TARGETS livewall RUNTIME DESTINATION bin)
