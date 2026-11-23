cmake_minimum_required(VERSION 3.25)
project(cctrackw LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  set(CCTRACKW_WARNINGS /W4 /utf-8)
else()
  set(CCTRACKW_WARNINGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

include(FetchContent)
find_package(OpenGL REQUIRED)

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 3.4
  GIT_SHALLOW TRUE
  SYSTEM)
# Dear ImGui and stb have no CMake project of their own: their sources are used directly.
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.92.9b
  GIT_SHALLOW TRUE
  SYSTEM)
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
  SYSTEM)
FetchContent_MakeAvailable(glfw imgui stb)

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

add_executable(cctrackw WIN32
  src/cctrackw-view.cc
  src/cctrackw-chart.cc
  src/cctrackw-gui.cc)
target_include_directories(cctrackw SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_options(cctrackw PRIVATE ${CCTRACKW_WARNINGS})
target_link_libraries(cctrackw PRIVATE imgui)
if(MSVC)
  # A window without a console; main() stays the entry point.
  target_link_options(cctrackw PRIVATE /ENTRY:mainCRTStartup)
endif()
