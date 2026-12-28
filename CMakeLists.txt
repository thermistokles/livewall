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

find_package(X11 REQUIRED)
find_package(OpenGL REQUIRED) # libGL provides both GL and GLX
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv) # Video playback

# Platform-independent logic, shared by the program and the tests.
add_library(livewall_core STATIC
  src/frame_pacer.cpp
  src/media_kind.cpp
  src/pause_policy.cpp
)
target_include_directories(livewall_core PUBLIC src)
target_compile_options(livewall_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(livewall
  src/main.cpp
  src/shader_renderer.cpp
  src/video_player.cpp
  src/x11_backend.cpp
)

target_compile_definitions(livewall PRIVATE LIVEWALL_VERSION="${PROJECT_VERSION}")
target_compile_options(livewall PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(livewall PRIVATE livewall_core X11::X11 OpenGL::GL PkgConfig::MPV)

include(CTest)
if(BUILD_TESTING)
  foreach(name frame_pacer media_kind pause_policy)
    add_executable(${name}_test tests/${name}_test.cpp)
    target_link_libraries(${name}_test PRIVATE livewall_core)
    target_compile_options(${name}_test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME ${name} COMMAND ${name}_test)
  endforeach()
endif()

if(LIVEWALL_SANITIZE)
  foreach(target livewall livewall_core)
    target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  endforeach()
  target_link_options(livewall PRIVATE -fsanitize=address,undefined)
  if(BUILD_TESTING)
    foreach(target frame_pacer_test media_kind_test pause_policy_test)
      target_compile_options(${target} PRIVATE -fsanitize=address,undefined)
      target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endforeach()
  endif()
endif()

install(TARGETS livewall RUNTIME DESTINATION bin)
