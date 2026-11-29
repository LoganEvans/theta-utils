#!/usr/bin/env bash
# FILENAME: tests/cmake_packaging_test.sh
#
# End-to-end CTest integration suite for ThetaBuild.cmake & theta-utils packaging:
#   1. `find_package(theta-utils CONFIG REQUIRED)` has zero global CTest /
#      `include_directories` / `JOB_POOLS` side effects in external consumers.
#   2. `theta-utils.pc` validates and omits dangling `-L${libdir}` on
#      header-only packages.
#   3. `theta_install_package` honors `OUTPUT_NAME`, excludes `*-preload`
#      `LD_PRELOAD` interposers and `MODULE`/`EXECUTABLE` targets from `.pc`
#      by default, honors explicit `PC_TARGETS`, `PC_REQUIRES`, and
#      `PC_LIBS_PRIVATE`, and exports all targets cleanly under `theta::`.
#   4. `theta_add_header_check` builds by default when `BUILD_TESTING=ON`,
#      checks `#pragma once` idempotence via double inclusion, and preserves
#      generated `.cc` mtimes across reconfigures.

set -euo pipefail

SOURCE_DIR="$1"
CXX_COMPILER="$2"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-cmake-pkg-test.XXXXXX")"
trap 'rm -rf "${WORK_DIR}"' EXIT

# ------------------------------------------------------------------------------
# 1. Install `theta-utils` and verify pure external CMake & pkg-config consumers
# ------------------------------------------------------------------------------
UTILS_BUILD="${WORK_DIR}/utils-build"
UTILS_PREFIX="${WORK_DIR}/utils-prefix"

cmake -S "${SOURCE_DIR}" -B "${UTILS_BUILD}" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="${UTILS_PREFIX}" \
  -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_INSTALL_INCLUDEDIR=include \
  -DBUILD_TESTING=OFF >/dev/null
cmake --build "${UTILS_BUILD}" >/dev/null
cmake --install "${UTILS_BUILD}" --prefix "${UTILS_PREFIX}" >/dev/null

pkg-config --validate "${UTILS_PREFIX}/lib/pkgconfig/theta-utils.pc"
UTILS_PC_LIBS="$(PKG_CONFIG_PATH="${UTILS_PREFIX}/lib/pkgconfig" pkg-config --libs theta-utils)"
if [[ -n ${UTILS_PC_LIBS} ]]; then
  echo "ERROR: Header-only theta-utils.pc emitted non-empty Libs: '${UTILS_PC_LIBS}'" >&2
  exit 1
fi

EXT_CONSUMER="${WORK_DIR}/ext-consumer"
mkdir -p "${EXT_CONSUMER}"
cat >"${EXT_CONSUMER}/main.cpp" <<'CPP'
#include <theta/arch.hpp>
int main() {
  return theta::arch::portable::supported() ? 0 : 1;
}
CPP

cat >"${EXT_CONSUMER}/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.25)
project(pure_external_consumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(theta-utils CONFIG REQUIRED)

# External consumers MUST NOT inherit CDash targets, BUILD_TESTING, global
# INCLUDE_DIRECTORIES, or global JOB_POOLS from `find_package(theta-utils)`.
if(TARGET Experimental OR TARGET Nightly OR DEFINED BUILD_TESTING)
  message(FATAL_ERROR "find_package(theta-utils) leaked CTest side effects into consumer!")
endif()

get_directory_property(_dir_incs INCLUDE_DIRECTORIES)
if(_dir_incs)
  message(FATAL_ERROR "find_package(theta-utils) polluted global INCLUDE_DIRECTORIES: ${_dir_incs}")
endif()

get_property(_pools GLOBAL PROPERTY JOB_POOLS)
if(_pools MATCHES "theta_link_pool=")
  message(FATAL_ERROR "find_package(theta-utils) mutated global JOB_POOLS: ${_pools}")
endif()

add_executable(ext_app main.cpp)
target_link_libraries(ext_app PRIVATE theta::theta-utils)
CMAKE

cmake -S "${EXT_CONSUMER}" -B "${EXT_CONSUMER}/build" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DCMAKE_PREFIX_PATH="${UTILS_PREFIX}" >/dev/null
cmake --build "${EXT_CONSUMER}/build" >/dev/null
"${EXT_CONSUMER}/build/ext_app"

# ------------------------------------------------------------------------------
# 2. Multi-target `theta_install_package` + `theta_add_header_check` fixture
# ------------------------------------------------------------------------------
SAMPLE_SRC="${WORK_DIR}/sample-src"
SAMPLE_BUILD="${WORK_DIR}/sample-build"
SAMPLE_PREFIX="${WORK_DIR}/sample-prefix"
mkdir -p "${SAMPLE_SRC}/include/theta" "${SAMPLE_SRC}/src"

cat >"${SAMPLE_SRC}/include/theta/sample.hpp" <<'CPP'
// FILENAME: include/theta/sample.hpp
#pragma once
namespace theta::sample {
int compute_answer() noexcept;
}  // namespace theta::sample
CPP

cat >"${SAMPLE_SRC}/src/sample.cpp" <<'CPP'
// FILENAME: src/sample.cpp
#include <theta/sample.hpp>
namespace theta::sample {
int compute_answer() noexcept { return 42; }
}  // namespace theta::sample
CPP

cat >"${SAMPLE_SRC}/src/preload.cpp" <<'CPP'
// FILENAME: src/preload.cpp
extern "C" int theta_sample_interposed_symbol() { return 99; }
CPP

cat >"${SAMPLE_SRC}/src/xray_opt.cpp" <<'CPP'
// FILENAME: src/xray_opt.cpp
extern "C" int theta_sample_xray_runtime() { return 7; }
CPP

cat >"${SAMPLE_SRC}/src/cli.cpp" <<'CPP'
// FILENAME: src/cli.cpp
int main() { return 0; }
CPP

cat >"${SAMPLE_SRC}/CMakeLists.txt" <<CMAKE
# FILENAME: CMakeLists.txt
cmake_minimum_required(VERSION 3.25)
project(theta-sample VERSION 0.2.0 LANGUAGES CXX)

include("${SOURCE_DIR}/cmake/ThetaBuild.cmake")
theta_enable_strict_warnings()

add_library(sample_core SHARED src/sample.cpp)
set_target_properties(sample_core PROPERTIES OUTPUT_NAME "theta-sample-custom")
target_include_directories(
  sample_core PUBLIC \$<BUILD_INTERFACE:\${CMAKE_CURRENT_SOURCE_DIR}/include>
                     \$<INSTALL_INTERFACE:\${CMAKE_INSTALL_INCLUDEDIR}>)

add_library(theta-sample-preload SHARED src/preload.cpp)
add_library(theta-sample-xray SHARED src/xray_opt.cpp)
add_library(theta-sample-plugin MODULE src/xray_opt.cpp)
add_executable(theta-sample-cli src/cli.cpp)

add_library(theta-sample-hdr INTERFACE)
target_include_directories(
  theta-sample-hdr INTERFACE \$<BUILD_INTERFACE:\${CMAKE_CURRENT_SOURCE_DIR}/include>
                             \$<INSTALL_INTERFACE:\${CMAKE_INSTALL_INCLUDEDIR}>)

theta_add_header_check(TARGETS sample_core)

# Package A: Default PC target selection (must include -ltheta-sample-custom,
# and automatically exclude theta-sample-preload, MODULE, and EXECUTABLE).
theta_install_package(
  PACKAGE_NAME theta-sample-default
  TARGETS sample_core theta-sample-preload theta-sample-plugin theta-sample-cli
  PC_LIBS_PRIVATE -pthread)

# Package B: Explicit PC_TARGETS (excludes optional theta-sample-xray too).
add_library(sample_explicit SHARED src/sample.cpp)
target_include_directories(
  sample_explicit PUBLIC \$<BUILD_INTERFACE:\${CMAKE_CURRENT_SOURCE_DIR}/include>
                         \$<INSTALL_INTERFACE:\${CMAKE_INSTALL_INCLUDEDIR}>)
theta_install_package(
  PACKAGE_NAME theta-sample-explicit
  TARGETS sample_explicit theta-sample-xray
  PC_TARGETS sample_explicit
  PC_REQUIRES theta-sample-hdr)

# Package C: Header-only INTERFACE package (must emit empty Libs: without -L).
theta_install_package(
  PACKAGE_NAME theta-sample-hdr
  TARGETS theta-sample-hdr)
CMAKE

# Also verify clamping of invalid `THETA_LINK_POOL_JOBS=0` and `CMAKE_JOB_POOLS`
cmake -S "${SAMPLE_SRC}" -B "${SAMPLE_BUILD}" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="${SAMPLE_PREFIX}" \
  -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_INSTALL_INCLUDEDIR=include \
  -DBUILD_TESTING=ON \
  -DTHETA_LINK_POOL_JOBS=0 >/dev/null

HDR_CC="${SAMPLE_BUILD}/theta_header_check/header_0.cc"
if [[ $(grep -c '#include <theta/sample.hpp>' "${HDR_CC}") -ne 2 ]]; then
  echo "ERROR: theta_add_header_check did not emit double #include for idempotence check!" >&2
  exit 1
fi

MTIME_BEFORE="$(stat -c %Y "${HDR_CC}")"
sleep 1
cmake -S "${SAMPLE_SRC}" -B "${SAMPLE_BUILD}" >/dev/null
MTIME_AFTER="$(stat -c %Y "${HDR_CC}")"
if [[ ${MTIME_BEFORE} != "${MTIME_AFTER}" ]]; then
  echo "ERROR: Reconfiguring rewrote unchanged ${HDR_CC} mtime (${MTIME_BEFORE} -> ${MTIME_AFTER})!" >&2
  exit 1
fi

# `cmake --build` without `--target` must compile `theta_header_check` when `BUILD_TESTING=ON`
cmake --build "${SAMPLE_BUILD}" >/dev/null
if ! find "${SAMPLE_BUILD}/CMakeFiles/theta_header_check.dir" -name '*.o' | grep . >/dev/null; then
  echo "ERROR: theta_header_check was not built by default under BUILD_TESTING=ON!" >&2
  exit 1
fi

cmake --install "${SAMPLE_BUILD}" --prefix "${SAMPLE_PREFIX}" >/dev/null

for pc_file in "${SAMPLE_PREFIX}"/lib/pkgconfig/*.pc; do
  pkg-config --validate "${pc_file}"
done

DEFAULT_LIBS="$(PKG_CONFIG_PATH="${SAMPLE_PREFIX}/lib/pkgconfig" pkg-config --libs theta-sample-default)"
if [[ ${DEFAULT_LIBS} != *"-ltheta-sample-custom"* ]]; then
  echo "ERROR: theta-sample-default.pc ignored OUTPUT_NAME (got '${DEFAULT_LIBS}')" >&2
  exit 1
fi
for forbidden in "-lsample_core" "-ltheta-sample-preload" "-ltheta-sample-plugin" "-ltheta-sample-cli"; do
  if [[ " ${DEFAULT_LIBS} " == *" ${forbidden} "* ]]; then
    echo "ERROR: theta-sample-default.pc leaked forbidden flag '${forbidden}' in '${DEFAULT_LIBS}'" >&2
    exit 1
  fi
done

DEFAULT_STATIC_LIBS="$(PKG_CONFIG_PATH="${SAMPLE_PREFIX}/lib/pkgconfig" pkg-config --libs --static theta-sample-default)"
if [[ ${DEFAULT_STATIC_LIBS} != *"-pthread"* ]]; then
  echo "ERROR: theta-sample-default.pc omitted Libs.private -pthread (got '${DEFAULT_STATIC_LIBS}')" >&2
  exit 1
fi

EXPLICIT_LIBS="$(PKG_CONFIG_PATH="${SAMPLE_PREFIX}/lib/pkgconfig" pkg-config --libs theta-sample-explicit)"
if [[ ${EXPLICIT_LIBS} != *"-lsample_explicit"* ]] || [[ ${EXPLICIT_LIBS} == *"-ltheta-sample-xray"* ]]; then
  echo "ERROR: PC_TARGETS filtering failed in theta-sample-explicit.pc (got '${EXPLICIT_LIBS}')" >&2
  exit 1
fi

HDR_LIBS="$(PKG_CONFIG_PATH="${SAMPLE_PREFIX}/lib/pkgconfig" pkg-config --libs theta-sample-hdr)"
if [[ -n ${HDR_LIBS} ]]; then
  echo "ERROR: Header-only theta-sample-hdr.pc emitted non-empty Libs: '${HDR_LIBS}'" >&2
  exit 1
fi

# Verify downstream CMake consumer can link both primary `theta::sample_core`
# and opt-in `theta::theta-sample-preload` explicitly.
DOWNSTREAM_DIR="${WORK_DIR}/downstream"
mkdir -p "${DOWNSTREAM_DIR}"
cat >"${DOWNSTREAM_DIR}/main.cpp" <<'CPP'
#include <theta/sample.hpp>
extern "C" int theta_sample_interposed_symbol();
int main() {
  return (theta::sample::compute_answer() == 42 &&
          theta_sample_interposed_symbol() == 99) ? 0 : 1;
}
CPP

cat >"${DOWNSTREAM_DIR}/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.25)
project(sample_downstream LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(theta-sample-default CONFIG REQUIRED)
add_executable(use_sample main.cpp)
target_link_libraries(use_sample PRIVATE theta::sample_core theta::theta-sample-preload)
CMAKE

cmake -S "${DOWNSTREAM_DIR}" -B "${DOWNSTREAM_DIR}/build" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DCMAKE_PREFIX_PATH="${SAMPLE_PREFIX}" >/dev/null
cmake --build "${DOWNSTREAM_DIR}/build" >/dev/null
"${DOWNSTREAM_DIR}/build/use_sample"

# ------------------------------------------------------------------------------
# 3. Verify mutually incompatible sanitizer / PGO options fail at configure time
# ------------------------------------------------------------------------------
if cmake -S "${SAMPLE_SRC}" -B "${WORK_DIR}/bad-san" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DTHETA_ENABLE_ASAN=ON -DTHETA_ENABLE_TSAN=ON >/dev/null 2>&1; then
  echo "ERROR: Expected ASan + TSan combination to be rejected!" >&2
  exit 1
fi

if cmake -S "${SAMPLE_SRC}" -B "${WORK_DIR}/bad-pgo" -G Ninja \
  -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
  -DTHETA_PGO_GENERATE=ON -DTHETA_CSPGO_GENERATE=ON >/dev/null 2>&1; then
  echo "ERROR: Expected THETA_PGO_GENERATE + THETA_CSPGO_GENERATE to be rejected!" >&2
  exit 1
fi

# ------------------------------------------------------------------------------
# 4. On x86_64, verify `-mtune=znver4` and `-mtune=icelake-server` in
#    `CMAKE_CXX_FLAGS` propagate accurately through `ThetaBuild.cmake` on Clang
# ------------------------------------------------------------------------------
if [[ "$(uname -m)" == "x86_64" ]]; then
  MTUNE_SRC="${WORK_DIR}/mtune-src"
  mkdir -p "${MTUNE_SRC}"
  cat >"${MTUNE_SRC}/check_amd.cpp" <<'CPP'
#include <theta/arch.hpp>
static_assert(theta::arch::kX86VendorAmd);
static_assert(theta::arch::kAvx512DoublePumped);
static_assert(!theta::arch::kHasFastFsrm);
int main() { return 0; }
CPP
  cat >"${MTUNE_SRC}/check_intel.cpp" <<'CPP'
#include <theta/arch.hpp>
static_assert(!theta::arch::kX86VendorAmd);
static_assert(!theta::arch::kAvx512DoublePumped);
static_assert(theta::arch::kHasFastFsrm);
int main() { return 0; }
CPP
  cat >"${MTUNE_SRC}/CMakeLists.txt" <<CMAKE
cmake_minimum_required(VERSION 3.25)
project(theta-mtune-check LANGUAGES CXX)
include("${SOURCE_DIR}/cmake/ThetaBuild.cmake")
theta_enable_strict_warnings()
option(EXPECT_AMD "Expect AMD tuning" ON)
if(EXPECT_AMD)
  add_executable(mtune_check check_amd.cpp)
else()
  add_executable(mtune_check check_intel.cpp)
endif()
CMAKE

  cmake -S "${MTUNE_SRC}" -B "${WORK_DIR}/mtune-amd" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
    -DCMAKE_CXX_FLAGS="-march=x86-64-v4 -mtune=znver4" \
    -DEXPECT_AMD=ON >/dev/null
  cmake --build "${WORK_DIR}/mtune-amd" >/dev/null

  cmake -S "${MTUNE_SRC}" -B "${WORK_DIR}/mtune-intel" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
    -DCMAKE_CXX_FLAGS="-march=znver4 -mtune=icelake-server" \
    -DEXPECT_AMD=OFF >/dev/null
  cmake --build "${WORK_DIR}/mtune-intel" >/dev/null

  # `-mtune=native` and `-mtune=generic` MUST NOT clobber `-march=znver4`'s
  # AMD vendor or double-pumped AVX-512 traits!
  NIX_ENFORCE_NO_NATIVE=0 NIX_ENFORCE_NO_NATIVE_x86_64_unknown_linux_gnu=0 \
    cmake -S "${MTUNE_SRC}" -B "${WORK_DIR}/mtune-native" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
    -DCMAKE_CXX_FLAGS="-march=znver4 -mtune=native" \
    -DEXPECT_AMD=ON >/dev/null
  NIX_ENFORCE_NO_NATIVE=0 NIX_ENFORCE_NO_NATIVE_x86_64_unknown_linux_gnu=0 \
    cmake --build "${WORK_DIR}/mtune-native" >/dev/null

  cmake -S "${MTUNE_SRC}" -B "${WORK_DIR}/mtune-generic" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
    -DCMAKE_CXX_FLAGS="-march=znver4 -mtune=generic" \
    -DEXPECT_AMD=ON >/dev/null
  cmake --build "${WORK_DIR}/mtune-generic" >/dev/null

  # Config-scoped `CMAKE_CXX_FLAGS_RELEASE` `-mtune=znver4` must also propagate.
  cmake -S "${MTUNE_SRC}" -B "${WORK_DIR}/mtune-cfg" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-march=x86-64-v4" \
    -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG -mtune=znver4" \
    -DEXPECT_AMD=ON >/dev/null
  cmake --build "${WORK_DIR}/mtune-cfg" >/dev/null
fi
