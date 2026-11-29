# FILENAME: CMakeLists.txt

cmake_minimum_required(VERSION 3.25)
project(
  theta-utils
  VERSION 0.1.0
  LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ThetaBuild.cmake")

option(
  THETA_UTILS_CMAKE_ONLY
  "Install only CMake/linter/health-check utilities under theta-cmake package name"
  OFF)

install(
  PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/theta-health-check.sh"
  DESTINATION "${CMAKE_INSTALL_BINDIR}"
  RENAME "theta-health-check")

add_library(theta-cmake INTERFACE)
add_library(theta::theta-cmake ALIAS theta-cmake)
target_include_directories(
  theta-cmake INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(THETA_UTILS_CMAKE_ONLY)
  theta_install_package(
    PACKAGE_NAME
    theta-cmake
    TARGETS
    theta-cmake
    DESCRIPTION
    "Shared CMake, <theta/arch.hpp> traits, & health-check utilities for theta"
    EXTRA_CMAKE_INCLUDE
    "ThetaBuild.cmake"
    EXTRA_CMAKE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ThetaBuild.cmake")
  return()
endif()

theta_enable_strict_warnings()
theta_add_header_check()

add_library(theta-utils INTERFACE)
add_library(theta::theta-utils ALIAS theta-utils)
target_include_directories(
  theta-utils INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(BUILD_TESTING)
  find_package(GTest REQUIRED)
  include(GoogleTest)

  add_executable(arch_test tests/arch_test.cpp
                           tests/arch_out_of_line_helper.cpp)
  target_link_libraries(arch_test PRIVATE theta::theta-utils GTest::gtest_main)
  gtest_discover_tests(arch_test)

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT THETA_ENABLE_TSAN)
    add_test(
      NAME ArchLinuxRseqDisabledViaGlibcTunables
      COMMAND
        $<TARGET_FILE:arch_test>
        --gtest_filter=ArchGroupingsTest.LinuxRseqRespectsGlibcTunablesEnvironment
    )
    set_tests_properties(
      ArchLinuxRseqDisabledViaGlibcTunables
      PROPERTIES
        ENVIRONMENT
        "GLIBC_TUNABLES=glibc.pthread.rseq=0;THETA_TEST_EXPECT_RSEQ_DISABLED=1")
  endif()

  add_library(clang_tidy_tu_obj OBJECT tests/clang_tidy_tu.cpp)
  target_link_libraries(clang_tidy_tu_obj PRIVATE theta::theta-utils)

  find_program(THETA_CLANG_TIDY_BIN clang-tidy)
  if(THETA_CLANG_TIDY_BIN)
    add_test(
      NAME ClangTidySelfTest
      COMMAND
        bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/clang_tidy_test.sh"
        "${THETA_CLANG_TIDY_BIN}" "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}")
  endif()

  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_SYSTEM_PROCESSOR MATCHES
                                               "^(x86_64|AMD64)$")
    function(_theta_add_arch_matrix_obj suffix define_name)
      add_library("arch_matrix_${suffix}" OBJECT
                  tests/arch_target_matrix_check.cpp)
      target_include_directories("arch_matrix_${suffix}"
                                 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
      target_compile_definitions("arch_matrix_${suffix}"
                                 PRIVATE "${define_name}=1")
      target_compile_options(
        "arch_matrix_${suffix}"
        PRIVATE -Wundef -Werror -UTHETA_X86_VENDOR_AMD
                -UTHETA_AVX512_DOUBLE_PUMPED -UTHETA_FAST_FSRM ${ARGN})
    endfunction()

    _theta_add_arch_matrix_obj(x86_base THETA_MATRIX_X86_BASE -march=x86-64)
    _theta_add_arch_matrix_obj(x86_v2 THETA_MATRIX_X86_V2 -march=x86-64-v2)
    _theta_add_arch_matrix_obj(x86_v2_pclmul THETA_MATRIX_X86_V2_PCLMUL
                               -march=x86-64-v2 -mpclmul)
    _theta_add_arch_matrix_obj(x86_v3 THETA_MATRIX_X86_V3 -march=x86-64-v3)
    _theta_add_arch_matrix_obj(x86_v3_pclmul THETA_MATRIX_X86_V3_PCLMUL
                               -march=x86-64-v3 -mpclmul)
    _theta_add_arch_matrix_obj(skylake_avx512 THETA_MATRIX_SKYLAKE_AVX512
                               -march=skylake-avx512)
    _theta_add_arch_matrix_obj(cascadelake THETA_MATRIX_CASCADELAKE
                               -march=cascadelake)
    _theta_add_arch_matrix_obj(icelake_server THETA_MATRIX_ICELAKE_SERVER
                               -march=icelake-server)
    _theta_add_arch_matrix_obj(alderlake THETA_MATRIX_ALDERLAKE
                               -march=alderlake)
    _theta_add_arch_matrix_obj(znver4 THETA_MATRIX_ZNVER4 -march=znver4)
    _theta_add_arch_matrix_obj(znver5 THETA_MATRIX_ZNVER5 -march=znver5)
    _theta_add_arch_matrix_obj(v4_tune_znver4 THETA_MATRIX_V4_TUNE_ZNVER4_MACRO
                               -march=x86-64-v4 -D__tune_znver4__=1)

    add_test(
      NAME ArchWin64TargetRedZoneCheck
      COMMAND
        ${CMAKE_COMMAND} -E env NIX_HARDENING_ENABLE=
        NIX_HARDENING_ENABLE_x86_64_unknown_linux_gnu= "${CMAKE_CXX_COMPILER}"
        -std=c++23 -Wundef -Werror -Wno-unused-command-line-argument
        -DTHETA_MATRIX_WIN64_MSVC=1 -I${CMAKE_CURRENT_SOURCE_DIR}/include
        --target=x86_64-pc-windows-msvc -ffreestanding -fsyntax-only
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/arch_target_matrix_check.cpp")
  endif()

  add_test(
    NAME ThetaBuildPackagingAndConsumerTest
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake_packaging_test.sh"
            "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CXX_COMPILER}")

  add_test(
    NAME ThetaHealthCheckAdversarialSuite
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/health_check_test.sh"
            "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CXX_COMPILER}")
endif()

theta_install_package(
  TARGETS
  theta-utils
  theta-cmake
  DESCRIPTION
  "Shared <theta/arch.hpp> capability traits, CMake build helpers, and health checks for theta"
  EXTRA_CMAKE_FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ThetaBuild.cmake")
