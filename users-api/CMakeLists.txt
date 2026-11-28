cmake_minimum_required(VERSION 3.20)
project(tecflix_users LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TECFLIX_COVERAGE "Enable gcov line coverage instrumentation" OFF)
option(TECFLIX_BUILD_TESTS "Build Users API tests" ON)

find_package(Threads REQUIRED)

add_library(tecflix_users_core STATIC
  src/ApiServer.cpp
  src/BTreeIndex.cpp
  src/Config.cpp
  src/DataLog.cpp
  src/FrameCodec.cpp
  src/NativeFileSystem.cpp
  src/PageFile.cpp
  src/PrometheusMetrics.cpp
  src/Types.cpp
  src/UserRepository.cpp
  src/UserService.cpp
  src/UserValidation.cpp
)
target_include_directories(tecflix_users_core PUBLIC include third_party)
target_link_libraries(tecflix_users_core PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(tecflix_users_core PUBLIC ws2_32)
endif()
if(MSVC)
  target_compile_options(tecflix_users_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(tecflix_users_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(tecflix_users src/main.cpp)
target_link_libraries(tecflix_users PRIVATE tecflix_users_core)

if(TECFLIX_COVERAGE)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tecflix_users_core PUBLIC --coverage -O0 -g)
    target_link_options(tecflix_users_core PUBLIC --coverage)
  else()
    message(FATAL_ERROR "TECFLIX_COVERAGE requires GCC or Clang")
  endif()
endif()

if(TECFLIX_BUILD_TESTS)
  enable_testing()
  include(FetchContent)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  file(GLOB USERS_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(tecflix_users_tests ${USERS_TEST_SOURCES})
  target_link_libraries(tecflix_users_tests PRIVATE tecflix_users_core GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(tecflix_users_tests DISCOVERY_TIMEOUT 60)
endif()
