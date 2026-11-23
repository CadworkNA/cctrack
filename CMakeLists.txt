cmake_minimum_required(VERSION 3.25)
project(cctrackw LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CCTRACKW_VERSION "0.0.0" CACHE STRING "The version X.Y.Z stamped into the executables")
string(REPLACE "." "," CCTRACKW_VERSION_COMMAS "${CCTRACKW_VERSION}")

# What the programs call themselves: the version and, as a build number, the commit it was built from
# ("0.2.0 (d04cc3c)"); the version alone outside a git checkout. Read when CMake configures, as build.ps1 does each time.
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE CCTRACKW_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set(CCTRACKW_VERSION_TEXT "${CCTRACKW_VERSION}")
if(CCTRACKW_COMMIT)
  string(APPEND CCTRACKW_VERSION_TEXT " (${CCTRACKW_COMMIT})")
endif()

# The icon and the version information of an executable (Windows).
function(cctrackw_resources aTarget aDescription)
  if(WIN32)
    configure_file(res/cctrackw.rc.in ${CMAKE_CURRENT_BINARY_DIR}/${aTarget}.rc @ONLY)
    target_sources(${aTarget} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${aTarget}.rc)
  endif()
endfunction()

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
FetchContent_Declare(json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.12.0
  GIT_SHALLOW TRUE
  SYSTEM)
FetchContent_Declare(sqlite
  URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
  URL_HASH SHA3_256=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30)
FetchContent_MakeAvailable(glfw imgui stb json sqlite)

# SQLite without what cctrackw does not use; one thread, initialised by cctrackw before the first open.
add_library(sqlite3 STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 SYSTEM PUBLIC ${sqlite_SOURCE_DIR})
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=0 SQLITE_DQS=0 SQLITE_DEFAULT_MEMSTATUS=0
  SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_DEPRECATED SQLITE_OMIT_SHARED_CACHE SQLITE_OMIT_PROGRESS_CALLBACK SQLITE_OMIT_DECLTYPE
  SQLITE_OMIT_AUTOINIT SQLITE_LIKE_DOESNT_MATCH_BLOBS SQLITE_MAX_EXPR_DEPTH=0 SQLITE_USE_ALLOCA)

# The view and the engine, without ImGui and GLFW: the status line command starts on every refresh.
add_library(cctrackw-core STATIC
  src/cctrackw-view.cc
  src/cctrackw-engine.cc
  src/cctrackw-tray-icon.cc)
target_include_directories(cctrackw-core PUBLIC src)
target_compile_options(cctrackw-core PRIVATE ${CCTRACKW_WARNINGS})
target_link_libraries(cctrackw-core PRIVATE nlohmann_json::nlohmann_json sqlite3)

add_executable(cctrackw-line src/cctrackw-line.cc)
target_compile_options(cctrackw-line PRIVATE ${CCTRACKW_WARNINGS})
target_compile_definitions(cctrackw-line PRIVATE CCTRACKW_VERSION="${CCTRACKW_VERSION_TEXT}")
target_link_libraries(cctrackw-line PRIVATE cctrackw-core)
cctrackw_resources(cctrackw-line "cctrackw status line command")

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
  src/cctrackw-chart.cc
  src/cctrackw-gui.cc
  src/cctrackw-tray.cc)
target_include_directories(cctrackw SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_options(cctrackw PRIVATE ${CCTRACKW_WARNINGS})
target_compile_definitions(cctrackw PRIVATE CCTRACKW_VERSION="${CCTRACKW_VERSION_TEXT}")
target_link_libraries(cctrackw PRIVATE cctrackw-core imgui)
cctrackw_resources(cctrackw "cctrackw usage monitor")
if(MSVC)
  # A window without a console; main() stays the entry point.
  target_link_options(cctrackw PRIVATE /ENTRY:mainCRTStartup)
endif()

enable_testing()
add_executable(cctrackw-test tests/cctrackw-test.cc)
target_compile_options(cctrackw-test PRIVATE ${CCTRACKW_WARNINGS})
target_link_libraries(cctrackw-test PRIVATE cctrackw-core)
add_test(NAME cctrackw-test COMMAND cctrackw-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/statusline.json)
add_test(NAME cctrackw-line
  COMMAND ${CMAKE_COMMAND} -DLINE=$<TARGET_FILE:cctrackw-line> -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/statusline.json
          -DWORK=${CMAKE_CURRENT_BINARY_DIR}/line-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/line-test.cmake)
# The demo drawn in a window that is never shown, and saved. Skipped where there is no OpenGL 3 (exit status 3).
add_test(NAME cctrackw-window COMMAND cctrackw --demo --screenshot ${CMAKE_CURRENT_BINARY_DIR}/window-test.png)
set_tests_properties(cctrackw-window PROPERTIES SKIP_RETURN_CODE 3)
# The tray icon at several sizes, saved without any window.
add_test(NAME cctrackw-tray-shot COMMAND cctrackw --tray-shot ${CMAKE_CURRENT_BINARY_DIR}/tray-test.png)
