cmake_minimum_required(VERSION 3.25)

project(ruby_dui CXX)

# ---------------------------------------------------------------------------
# The dui source tree these bindings describe. Only the generator reads it; the
# extension itself links against the *installed* dui package (see below), because
# dui::app's link list names targets that exist only inside dui's build tree.
#
#   cmake --install <dui>/build --prefix <this dir>/.dui-prefix
# ---------------------------------------------------------------------------
if(NOT DEFINED DUI_ROOT)
  set(DUI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../dui")
  get_filename_component(DUI_ROOT "${DUI_ROOT}" ABSOLUTE)
endif()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "Prevented in-tree build. Run: cmake -S . -B build")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT DEFINED DUI_PREFIX)
  set(DUI_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/.dui-prefix")
endif()
if(NOT EXISTS "${DUI_PREFIX}/lib/cmake/dui/duiConfig.cmake")
  message(FATAL_ERROR
    "dui is not installed at DUI_PREFIX=${DUI_PREFIX}\n"
    "Build it first:\n"
    "  cmake --install ${DUI_ROOT}/build --prefix ${DUI_PREFIX}")
endif()

# On Unix outside Apple, dui links against pkg-config dependencies (Wayland, EGL,
# GLES, xkbcommon) whose imported targets its installed duiConfig.cmake refers to
# but does not recreate. Create them here first, or find_package(dui) fails with
# "the link interface of dui::dui contains PkgConfig::WAYLAND_CLIENT but the target
# was not found". Modules pkg-config does not know are skipped, so a dui built for
# another backend still resolves the rest.
if(UNIX AND NOT APPLE)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    # Prefix, module-name transform: WAYLAND_CLIENT -> PkgConfig::WAYLAND_CLIENT
    # from pkg-config module wayland-client.
    foreach(_ruby_dui_pc EGL GLESV2 WAYLAND_CLIENT WAYLAND_CURSOR WAYLAND_EGL XKBCOMMON)
      string(TOLOWER "${_ruby_dui_pc}" _ruby_dui_pc_module)
      string(REPLACE "_" "-" _ruby_dui_pc_module "${_ruby_dui_pc_module}")
      if(NOT TARGET PkgConfig::${_ruby_dui_pc})
        pkg_check_modules(${_ruby_dui_pc} QUIET IMPORTED_TARGET "${_ruby_dui_pc_module}")
      endif()
    endforeach()
  endif()
endif()

list(APPEND CMAKE_PREFIX_PATH "${DUI_PREFIX}")
find_package(dui CONFIG REQUIRED)

# ---------------------------------------------------------------------------
# Ruby and Rice
# ---------------------------------------------------------------------------
if(NOT DEFINED RUBY_EXECUTABLE)
  find_program(RUBY_EXECUTABLE NAMES ruby)
endif()
if(NOT RUBY_EXECUTABLE)
  message(FATAL_ERROR "ruby not found; set -DRUBY_EXECUTABLE=/path/to/ruby")
endif()
message(STATUS "ruby_dui: building for ${RUBY_EXECUTABLE}")

foreach(_var rubyhdrdir rubyarchhdrdir ruby_version DLEXT libdir LIBRUBYARG_SHARED)
  execute_process(
    COMMAND "${RUBY_EXECUTABLE}" -rrbconfig -e "print RbConfig::CONFIG['${_var}']"
    OUTPUT_VARIABLE "RUBY_${_var}"
    RESULT_VARIABLE _rc)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "could not read Ruby's ${_var}")
  endif()
endforeach()
message(STATUS "ruby_dui: Ruby ${RUBY_ruby_version}")

execute_process(
  COMMAND "${RUBY_EXECUTABLE}" -e "require 'rice/version'; print Gem.loaded_specs['rice'].gem_dir"
  OUTPUT_VARIABLE RICE_GEM_DIR
  RESULT_VARIABLE _rice_rc)
if(NOT _rice_rc EQUAL 0 OR NOT RICE_GEM_DIR)
  message(FATAL_ERROR "the rice gem is required: gem install rice")
endif()
message(STATUS "ruby_dui: Rice at ${RICE_GEM_DIR}")

# ---------------------------------------------------------------------------
# Target platform
#
# One value selects which generated binding directory is compiled. The names mirror
# dui's own backends: Linux and FreeBSD each have an X11 and a Wayland build, and the
# headers differ enough between them that the bindings are generated separately.
#
#   auto            detect from the host (the default)
#   macos
#   windows
#   linux-x11       linux-wayland
#   freebsd-x11     freebsd-wayland
# ---------------------------------------------------------------------------
set(DUI_RUBY_PLATFORM "auto" CACHE STRING
    "Target platform: auto, macos, windows, linux-x11, linux-wayland, freebsd-x11, freebsd-wayland")

set(_dui_ruby_platform "${DUI_RUBY_PLATFORM}")
if(_dui_ruby_platform STREQUAL "auto")
  if(APPLE)
    set(_dui_ruby_platform "macos")
  elseif(WIN32)
    set(_dui_ruby_platform "windows")
  elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    # dui's FreeBSD default is the Wayland backend; X11 is opt-in with DUI_ENABLE_WAYLAND=OFF.
    set(_dui_ruby_platform "freebsd-wayland")
  elseif(DEFINED ENV{WAYLAND_DISPLAY} OR "$ENV{XDG_SESSION_TYPE}" STREQUAL "wayland")
    set(_dui_ruby_platform "linux-wayland")
  else()
    set(_dui_ruby_platform "linux-x11")
  endif()
endif()

# Convenience spellings accepted from the command line.
if(_dui_ruby_platform STREQUAL "win")
  set(_dui_ruby_platform "windows")
elseif(_dui_ruby_platform STREQUAL "mac" OR _dui_ruby_platform STREQUAL "darwin")
  set(_dui_ruby_platform "macos")
elseif(_dui_ruby_platform STREQUAL "linux" OR _dui_ruby_platform STREQUAL "x11")
  set(_dui_ruby_platform "linux-x11")
elseif(_dui_ruby_platform STREQUAL "wayland")
  set(_dui_ruby_platform "linux-wayland")
elseif(_dui_ruby_platform STREQUAL "freebsd")
  set(_dui_ruby_platform "freebsd-wayland")
endif()

set(_dui_ruby_platforms macos windows linux-x11 linux-wayland freebsd-x11 freebsd-wayland)
if(NOT _dui_ruby_platform IN_LIST _dui_ruby_platforms)
  message(FATAL_ERROR
    "unknown DUI_RUBY_PLATFORM=${_dui_ruby_platform}; choose one of: "
    "auto, ${_dui_ruby_platforms}")
endif()
message(STATUS "ruby_dui: target platform ${_dui_ruby_platform}")
# Exposed to Ruby as Dui::PLATFORM, which the tests use to tell apart the features
# each dui backend actually implements (see tests/helper.rb).
set(DUI_RUBY_PLATFORM_NAME "${_dui_ruby_platform}")

# ---------------------------------------------------------------------------
# Generated bindings
#
# The generated sources are checked in per platform, so a build from a packaged gem
# -- where the dui source tree is not present -- selects its directory and never runs
# the generator. A development build regenerates its own platform from DUI_SRC.
# ---------------------------------------------------------------------------
if(NOT DEFINED DUI_SRC)
  set(DUI_SRC "${DUI_ROOT}" CACHE PATH "dui source tree")
endif()

option(DUI_RUBY_GENERATE "Regenerate this platform's bindings from DUI_SRC" ON)
if(DUI_RUBY_GENERATE AND EXISTS "${DUI_SRC}/include/dui/dui.h")
  execute_process(
    COMMAND "${RUBY_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_bindings.rb"
            --dui-src "${DUI_SRC}" --out "${CMAKE_CURRENT_SOURCE_DIR}/ext/gen"
            --platform "${_dui_ruby_platform}"
    RESULT_VARIABLE _gen_result
    ERROR_VARIABLE _gen_error)
  if(NOT _gen_result EQUAL 0)
    message(FATAL_ERROR "binding generation failed:\n${_gen_error}")
  endif()
else()
  message(STATUS "ruby_dui: using the checked-in bindings in ext/gen/${_dui_ruby_platform}")
endif()

set(DUI_RUBY_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ext/gen/${_dui_ruby_platform}")
if(NOT EXISTS "${DUI_RUBY_GENERATED_DIR}/register_all.inc")
  message(FATAL_ERROR
    "no checked-in bindings for platform ${_dui_ruby_platform} (${DUI_RUBY_GENERATED_DIR}).\n"
    "Generate them from a dui checkout:\n"
    "  ruby tools/gen_bindings.rb --dui-src <dui> --out ext/gen --all\n"
    "or pass -DDUI_SRC=<dui> -DDUI_RUBY_GENERATE=ON")
endif()

file(GLOB DUI_RUBY_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/*.cpp"
  "${DUI_RUBY_GENERATED_DIR}/*.cpp")

# ---------------------------------------------------------------------------
# The extension
# ---------------------------------------------------------------------------
add_library(dui_native MODULE ${DUI_RUBY_SOURCES})
target_include_directories(dui_native PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/ext"
  "${DUI_RUBY_GENERATED_DIR}"
  "${RUBY_rubyhdrdir}"
  "${RUBY_rubyarchhdrdir}"
  "${RICE_GEM_DIR}/include")
target_link_libraries(dui_native PRIVATE dui::dui)
target_compile_definitions(dui_native PRIVATE
  DUI_RUBY_PLATFORM_NAME="${DUI_RUBY_PLATFORM_NAME}")

set(DUI_RUBY_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/dui")
set_target_properties(dui_native PROPERTIES
  PREFIX ""
  OUTPUT_NAME "_native"
  SUFFIX ".${RUBY_DLEXT}"
  LIBRARY_OUTPUT_DIRECTORY "${DUI_RUBY_OUTPUT_DIR}/$<0:>"
  RUNTIME_OUTPUT_DIRECTORY "${DUI_RUBY_OUTPUT_DIR}/$<0:>")

if(APPLE)
  # A Ruby extension resolves Ruby's own symbols against the interpreter at load time.
  target_link_options(dui_native PRIVATE "-undefined" "dynamic_lookup")
  # Only the archives actually referenced get pulled out of libdui.a, which keeps the
  # unused CEF/WebView2 members off the link.
  target_link_options(dui_native PRIVATE "-Wl,-dead_strip")
elseif(WIN32)
  # Windows has no dynamic lookup: the extension links against the Ruby DLL's import
  # library, taken from the very interpreter that will load it.
  string(STRIP "${RUBY_LIBRUBYARG_SHARED}" RUBY_LIBRUBYARG_SHARED)
  string(REGEX REPLACE "^-l" "" RUBY_LIBRARY_NAME "${RUBY_LIBRUBYARG_SHARED}")
  if(RUBY_LIBRARY_NAME STREQUAL RUBY_LIBRUBYARG_SHARED)
    # Not in -lNAME form: treat it as a file name relative to Ruby's libdir.
    set(RUBY_LIBRARY_NAME "${RUBY_LIBRUBYARG_SHARED}")
  endif()
  set(RUBY_LIBRARY_CANDIDATES
    "${RUBY_LIBRUBYARG_SHARED}"
    "${RUBY_libdir}/${RUBY_LIBRUBYARG_SHARED}"
    "${RUBY_libdir}/lib${RUBY_LIBRARY_NAME}.dll.a"
    "${RUBY_libdir}/${RUBY_LIBRARY_NAME}.dll.a"
    "${RUBY_libdir}/lib${RUBY_LIBRARY_NAME}.a"
    "${RUBY_libdir}/${RUBY_LIBRARY_NAME}.lib"
    "${RUBY_libdir}/lib${RUBY_LIBRARY_NAME}.lib")
  foreach(_candidate IN LISTS RUBY_LIBRARY_CANDIDATES)
    if(EXISTS "${_candidate}")
      set(RUBY_LINK_LIBRARY "${_candidate}")
      break()
    endif()
  endforeach()
  if(NOT RUBY_LINK_LIBRARY)
    message(FATAL_ERROR
      "could not find Ruby's import library for ${RUBY_EXECUTABLE}\n"
      "  LIBRUBYARG_SHARED=${RUBY_LIBRUBYARG_SHARED}\n"
      "  libdir=${RUBY_libdir}")
  endif()
  message(STATUS "ruby_dui: linking Ruby from ${RUBY_LINK_LIBRARY}")
  target_link_libraries(dui_native PRIVATE "${RUBY_LINK_LIBRARY}")
  target_compile_definitions(dui_native PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
  if(MSVC)
    # Rice's templates need a larger object-file section count; /utf-8 keeps the
    # identifiers compatible with the UTF-8 headers.
    target_compile_options(dui_native PRIVATE /bigobj /utf-8 /permissive- /EHsc /Zc:__cplusplus)
  elseif(MINGW)
    target_compile_options(dui_native PRIVATE -Wa,-mbig-obj -Wno-array-bounds)
  endif()
endif()

# Used by ext/extconf.rb: install only the compiled extension into <prefix>/dui, which
# is the directory RubyGems treats as the gem's extension folder.
option(DUI_RUBY_INSTALL "Install the extension under <prefix>/dui (for gem install)" OFF)
if(DUI_RUBY_INSTALL)
  install(TARGETS dui_native LIBRARY DESTINATION dui RUNTIME DESTINATION dui)
endif()

# ---------------------------------------------------------------------------
# Resources
#
# dui resolves its default resource path from the *executable's* directory, which for a
# Ruby process is the interpreter. It can therefore never find anything inside a gem, so
# the bindings always pass an explicit path -- and this copy is what they pass by
# default.
# ---------------------------------------------------------------------------
set(DUI_RUBY_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/dui/resources")
add_custom_command(TARGET dui_native POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_directory
          "${DUI_PREFIX}/share/dui/resources" "${DUI_RUBY_RESOURCE_DIR}"
  COMMENT "Staging dui resources into the Ruby package")

# ---------------------------------------------------------------------------
# Tests
#
# The drift check matters most: the bindings are generated from another repository's
# source and checked in, so a dui that moved ahead would leave them describing classes
# that no longer exist -- with no other symptom. It checks every platform directory,
# not just the host's: generation reads text and dui's sources, so one host can verify
# all of them.
# ---------------------------------------------------------------------------
enable_testing()

add_test(NAME generated_bindings_up_to_date
  COMMAND "${RUBY_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_bindings.rb"
          --dui-src "${DUI_SRC}" --out "${CMAKE_CURRENT_SOURCE_DIR}/ext/gen"
          --all --check)

add_test(NAME ruby_dui_tests
  COMMAND "${RUBY_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_all.rb"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
