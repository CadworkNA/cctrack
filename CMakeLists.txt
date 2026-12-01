cmake_minimum_required(VERSION 3.25)
# std::format of floating point numbers needs macOS 13.3.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "The oldest macOS cctrack runs on")
project(cctrack LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CCTRACK_VERSION "0.0.0" CACHE STRING "The version X.Y.Z stamped into the executables")
string(REPLACE "." "," CCTRACK_VERSION_COMMAS "${CCTRACK_VERSION}")

# What the programs call themselves: the version and, as a build number, the commit it was built from
# ("0.2.0 (d04cc3c)"); the version alone outside a git checkout. Read when CMake configures, as build.ps1 does each time.
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE CCTRACK_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set(CCTRACK_VERSION_TEXT "${CCTRACK_VERSION}")
if(CCTRACK_COMMIT)
  string(APPEND CCTRACK_VERSION_TEXT " (${CCTRACK_COMMIT})")
endif()

# The icon and the version information of an executable (Windows).
function(cctrack_resources aTarget aDescription)
  if(WIN32)
    configure_file(res/cctrack.rc.in ${CMAKE_CURRENT_BINARY_DIR}/${aTarget}.rc @ONLY)
    target_sources(${aTarget} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${aTarget}.rc)
  endif()
endfunction()

if(MSVC)
  set(CCTRACK_WARNINGS /W4 /utf-8)
else()
  set(CCTRACK_WARNINGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

include(FetchContent)
find_package(OpenGL REQUIRED)

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
# Every dependency is pinned by a hash or a commit, never by a tag, which its repository could move.
FetchContent_Declare(glfw
  URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
  URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
  SYSTEM)
# Dear ImGui and stb have no CMake project of their own: their sources are used directly.
# Dear ImGui v1.92.9b: it publishes no release file, so this is GitHub's archive of the tag's commit.
FetchContent_Declare(imgui
  URL https://github.com/ocornut/imgui/archive/f1cc2ae15e53a861a874c3034aae6798fde194ab.tar.gz
  URL_HASH SHA256=f30be7f3e2136615b1848a9afb72f6dfd8a60820ddf1c1a85997bf3b722e7cfc
  SYSTEM)
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
  SYSTEM)
FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)
FetchContent_Declare(sqlite
  URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
  URL_HASH SHA3_256=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30)
FetchContent_MakeAvailable(glfw imgui stb json sqlite)

# SQLite without what cctrack does not use; one thread, initialised by cctrack before the first open.
add_library(sqlite3 STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 SYSTEM PUBLIC ${sqlite_SOURCE_DIR})
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=0 SQLITE_DQS=0 SQLITE_DEFAULT_MEMSTATUS=0
  SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_DEPRECATED SQLITE_OMIT_SHARED_CACHE SQLITE_OMIT_PROGRESS_CALLBACK SQLITE_OMIT_DECLTYPE
  SQLITE_OMIT_AUTOINIT SQLITE_LIKE_DOESNT_MATCH_BLOBS SQLITE_MAX_EXPR_DEPTH=0 SQLITE_USE_ALLOCA)

# The view and the engine, without ImGui and GLFW: the status line command starts on every refresh.
add_library(cctrack-core STATIC
  src/cctrack-view.cc
  src/cctrack-engine.cc
  src/cctrack-settings.cc
  src/cctrack-tray-icon.cc)
target_include_directories(cctrack-core PUBLIC src)
target_compile_options(cctrack-core PRIVATE ${CCTRACK_WARNINGS})
target_link_libraries(cctrack-core PRIVATE nlohmann_json::nlohmann_json sqlite3)

add_executable(cctrack-line src/cctrack-line.cc)
target_compile_options(cctrack-line PRIVATE ${CCTRACK_WARNINGS})
target_compile_definitions(cctrack-line PRIVATE CCTRACK_VERSION="${CCTRACK_VERSION_TEXT}")
target_link_libraries(cctrack-line PRIVATE cctrack-core)
cctrack_resources(cctrack-line "cctrack status line command")

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

add_executable(cctrack WIN32 MACOSX_BUNDLE
  src/cctrack-chart.cc
  src/cctrack-gui.cc
  src/cctrack-tray.cc)
target_include_directories(cctrack SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_options(cctrack PRIVATE ${CCTRACK_WARNINGS})
target_compile_definitions(cctrack PRIVATE CCTRACK_VERSION="${CCTRACK_VERSION_TEXT}")
target_link_libraries(cctrack PRIVATE cctrack-core imgui)
cctrack_resources(cctrack "cctrack usage monitor")
if(MSVC)
  # A window without a console; main() stays the entry point.
  target_link_options(cctrack PRIVATE /ENTRY:mainCRTStartup)
endif()
if(APPLE)
  # cctrack.app, with its icon and cctrack-line next to cctrack, signed ad hoc as a whole once both are in.
  configure_file(res/Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist @ONLY)
  target_sources(cctrack PRIVATE res/cctrack.icns)
  set_source_files_properties(res/cctrack.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(cctrack PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)
  target_compile_definitions(cctrack PRIVATE GL_SILENCE_DEPRECATION)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/cctrack-bundle.stamp
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:cctrack-line> $<TARGET_FILE_DIR:cctrack>/cctrack-line
    COMMAND codesign --force --sign - --timestamp=none $<TARGET_FILE_DIR:cctrack>/cctrack-line
    COMMAND codesign --force --sign - --timestamp=none $<TARGET_BUNDLE_DIR:cctrack>
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/cctrack-bundle.stamp
    DEPENDS cctrack cctrack-line ${CMAKE_CURRENT_SOURCE_DIR}/res/cctrack.icns ${CMAKE_CURRENT_BINARY_DIR}/Info.plist
    VERBATIM)
  add_custom_target(cctrack-bundle ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/cctrack-bundle.stamp)
endif()

enable_testing()
add_executable(cctrack-test tests/cctrack-test.cc)
target_compile_options(cctrack-test PRIVATE ${CCTRACK_WARNINGS})
target_link_libraries(cctrack-test PRIVATE cctrack-core)
add_test(NAME cctrack-test COMMAND cctrack-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/statusline.json)
add_test(NAME cctrack-line
  COMMAND ${CMAKE_COMMAND} -DLINE=$<TARGET_FILE:cctrack-line> -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/statusline.json
          -DWORK=${CMAKE_CURRENT_BINARY_DIR}/line-test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/line-test.cmake)
# The demo drawn in a window that is never shown, and saved. Skipped where there is no OpenGL 3 (exit status 3).
add_test(NAME cctrack-window COMMAND cctrack --demo --screenshot ${CMAKE_CURRENT_BINARY_DIR}/window-test.png)
set_tests_properties(cctrack-window PROPERTIES SKIP_RETURN_CODE 3)
# The tray icon at several sizes, saved without any window.
add_test(NAME cctrack-tray-shot COMMAND cctrack --tray-shot ${CMAKE_CURRENT_BINARY_DIR}/tray-test.png)
