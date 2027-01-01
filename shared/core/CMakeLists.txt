cmake_minimum_required(VERSION 3.22)

project(acl_core VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(DEFINED ENV{ACL_DEPS_ROOT} AND NOT "$ENV{ACL_DEPS_ROOT}" STREQUAL "")
  set(ACL_DEPS_ROOT "$ENV{ACL_DEPS_ROOT}" CACHE PATH "ACL dependency root")
elseif(WIN32)
  set(ACL_DEPS_ROOT "D:/works/yilai" CACHE PATH "ACL dependency root")
elseif(APPLE)
  set(ACL_DEPS_ROOT "$ENV{HOME}/opt/acl-yilai" CACHE PATH "ACL dependency root")
else()
  set(ACL_DEPS_ROOT "$ENV{HOME}/opt/acl-yilai" CACHE PATH "ACL dependency root")
endif()

find_path(NLOHMANN_JSON_INCLUDE_DIR
  NAMES nlohmann/json.hpp
  PATHS "${ACL_DEPS_ROOT}/nlohmann/include"
  NO_DEFAULT_PATH
  NO_CMAKE_FIND_ROOT_PATH
)
if(NOT NLOHMANN_JSON_INCLUDE_DIR)
  find_path(NLOHMANN_JSON_INCLUDE_DIR
    NAMES nlohmann/json.hpp
    HINTS /opt/homebrew/include /usr/local/include /usr/include
    NO_CMAKE_FIND_ROOT_PATH
  )
endif()
if(NOT NLOHMANN_JSON_INCLUDE_DIR)
  message(FATAL_ERROR "nlohmann/json.hpp not found. Install it into ${ACL_DEPS_ROOT}/nlohmann/include or via Homebrew / system packages.")
endif()

set(ACL_PLATFORM_SOURCES src/platform/posix/platform_posix.cpp)
if(WIN32)
  set(ACL_PLATFORM_SOURCES src/platform/win32/platform_win32.cpp)
elseif(APPLE)
  set(ACL_PLATFORM_SOURCES src/platform/posix/platform_posix.cpp)
endif()

set(ACL_PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_library(acl_core STATIC
  src/core.cpp
  src/bedrock_runtime.cpp
  "${ACL_PROJECT_ROOT}/All craft launcher-Windows/src/bedrock_backend_windows.cpp"
  "${ACL_PROJECT_ROOT}/All craft launcher-Linux/src/bedrock_backend_linux.cpp"
  "${ACL_PROJECT_ROOT}/All craft launcher-MacOS/src/bedrock_backend_macos.cpp"
  ${ACL_PLATFORM_SOURCES}
)

target_include_directories(acl_core
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_include_directories(acl_core SYSTEM PRIVATE "${NLOHMANN_JSON_INCLUDE_DIR}")

target_compile_features(acl_core PUBLIC cxx_std_20)

if(WIN32)
  target_link_libraries(acl_core PUBLIC ws2_32 shell32 advapi32)
endif()

target_compile_definitions(acl_core PRIVATE ACL_CORE_VERSION="${PROJECT_VERSION}")

if(NOT WIN32)
  set_target_properties(acl_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

if(MSVC)
  target_compile_options(acl_core PRIVATE /W4 /WX)
else()
  target_compile_options(acl_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(acl_core PRIVATE -Wno-error=return-type-c-linkage -Wno-error=unused-const-variable -Wno-error=unused-function)
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(acl_core PRIVATE -Wno-error=unused-function -Wno-error=cast-function-type)
  endif()
endif()

add_executable(acl_core_smoke tools/acl_core_smoke.cpp)
target_link_libraries(acl_core_smoke PRIVATE acl_core)
target_compile_features(acl_core_smoke PRIVATE cxx_std_20)
if(NOT MSVC)
  target_compile_options(acl_core_smoke PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

option(ACL_BUILD_TESTS "Build acl_core unit tests" ON)

if(ACL_BUILD_TESTS)
  enable_testing()
  set(ACL_GTEST_ROOT "${ACL_DEPS_ROOT}/googletest")
  if(EXISTS "${ACL_GTEST_ROOT}/CMakeLists.txt")
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory("${ACL_GTEST_ROOT}" "${CMAKE_BINARY_DIR}/googletest" EXCLUDE_FROM_ALL)
  else()
    find_package(GTest REQUIRED)
  endif()
  add_executable(acl_core_tests tests/acl_api_test.cpp tests/acl_m1_test.cpp tests/acl_compat_test.cpp)
  if(WIN32)
    add_executable(acl_fake_java tests/fake_java_windows.cpp)
    target_compile_features(acl_fake_java PRIVATE cxx_std_20)
    if(NOT MSVC)
      target_compile_options(acl_fake_java PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
  endif()
  target_link_libraries(acl_core_tests PRIVATE acl_core GTest::gtest_main)
  target_include_directories(acl_core_tests SYSTEM PRIVATE "${NLOHMANN_JSON_INCLUDE_DIR}")
  target_include_directories(acl_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_features(acl_core_tests PRIVATE cxx_std_20)
  if(NOT MSVC)
    target_compile_options(acl_core_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      target_compile_options(acl_core_tests PRIVATE -Wno-error)
    endif()
  endif()
  if(CMAKE_CROSSCOMPILING)
    add_test(NAME acl_core_tests COMMAND acl_core_tests)
  else()
    include(GoogleTest)
    gtest_discover_tests(acl_core_tests)
  endif()
endif()