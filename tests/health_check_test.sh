#!/usr/bin/env bash
# FILENAME: tests/health_check_test.sh
#
# Adversarial fixture suite for scripts/theta-health-check.sh:
# Verifies healthy fixtures pass (with Lean 4 retired) and broken fixtures
# fail closed across every health-check gate.

set -euo pipefail

SOURCE_DIR="$1"
CXX_COMPILER="$2"
HEALTH_SCRIPT="${SOURCE_DIR}/scripts/theta-health-check.sh"
UTILS_LOCK="${SOURCE_DIR}/flake.lock"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-hc-suite.XXXXXX")"
export TMPDIR="${WORK_DIR}/tmp"
mkdir -p "${TMPDIR}"
trap 'rm -rf "${WORK_DIR}"' EXIT

# 1. CLI --help and invalid option handling
HELP_OUT="$(bash "${HEALTH_SCRIPT}" --help)"
if [[ ${HELP_OUT} != *"Usage: theta-health-check.sh"* ]]; then
  echo "ERROR: --help did not print usage!" >&2
  exit 1
fi
if bash "${HEALTH_SCRIPT}" --definitely-invalid-flag >/dev/null 2>&1; then
  echo "ERROR: Unknown CLI option should have failed!" >&2
  exit 1
fi

EXPECTED_REV="$(python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
print(d["nodes"]["nixpkgs"]["locked"]["rev"])
' "${UTILS_LOCK}")"

create_healthy_fixture() {
  local dst="$1"
  rm -rf "${dst}"
  mkdir -p "${dst}/include/theta" "${dst}/src" "${dst}/tests" "${dst}/verification"

  # Intentionally place 8 extra JSON keys before "rev" so fragile `grep -A 6`
  # line-offset scrapers would fail while structural JSON parsing succeeds.
  cat >"${dst}/flake.lock" <<JSON
{
  "nodes": {
    "nixpkgs": {
      "locked": {
        "a_extra_1": 1,
        "a_extra_2": 2,
        "a_extra_3": 3,
        "a_extra_4": 4,
        "a_extra_5": 5,
        "a_extra_6": 6,
        "a_extra_7": 7,
        "owner": "nixos",
        "repo": "nixpkgs",
        "rev": "${EXPECTED_REV}",
        "type": "github"
      }
    },
    "root": {
      "inputs": {
        "nixpkgs": "nixpkgs",
        "theta-utils": "theta-utils"
      }
    }
  },
  "root": "root",
  "version": 7
}
JSON

  # Retired Lean 4 proof containing `sorry` — must NOT block health check.
  cat >"${dst}/verification/retired_proof.lean" <<'LEAN'
theorem retired_gate : True := by sorry
LEAN

  cat >"${dst}/include/theta/healthy.hpp" <<'CPP'
// FILENAME: include/theta/healthy.hpp
#pragma once
namespace theta::healthy {
int value() noexcept;
}  // namespace theta::healthy
CPP

  cat >"${dst}/src/healthy.cpp" <<'CPP'
// FILENAME: src/healthy.cpp
#include <theta/healthy.hpp>
namespace theta::healthy {
int value() noexcept { return 7; }
}  // namespace theta::healthy
CPP

  cat >"${dst}/tests/healthy_test.cpp" <<'CPP'
// FILENAME: tests/healthy_test.cpp
#include <theta/healthy.hpp>
int main() { return (theta::healthy::value() == 7) ? 0 : 1; }
CPP

  cat >"${dst}/CMakeLists.txt" <<CMAKE
# FILENAME: CMakeLists.txt
cmake_minimum_required(VERSION 3.25)
project(theta-healthy VERSION 0.1.0 LANGUAGES CXX)
include("${SOURCE_DIR}/cmake/ThetaBuild.cmake")
theta_enable_strict_warnings()
add_library(theta-healthy SHARED src/healthy.cpp)
add_library(theta-healthy-plugin MODULE src/healthy.cpp)
target_include_directories(
  theta-healthy PUBLIC \$<BUILD_INTERFACE:\${CMAKE_CURRENT_SOURCE_DIR}/include>
                       \$<INSTALL_INTERFACE:\${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(
  theta-healthy-plugin PRIVATE \${CMAKE_CURRENT_SOURCE_DIR}/include)
theta_add_header_check(TARGETS theta-healthy)
if(BUILD_TESTING)
  add_executable(healthy_test tests/healthy_test.cpp)
  target_link_libraries(healthy_test PRIVATE theta-healthy)
  add_test(NAME healthy_unit COMMAND healthy_test)
endif()
theta_install_package(TARGETS theta-healthy theta-healthy-plugin)
CMAKE
}

run_hc() {
  local dir="$1"
  shift
  CXX="${CXX_COMPILER}" bash "${HEALTH_SCRIPT}" \
    --skip-nix-build \
    --skip-treefmt \
    --skip-sanitizers \
    --theta-utils-lock "${UTILS_LOCK}" \
    "$@" \
    "${dir}" >/dev/null 2>&1
}

expect_hc_fail() {
  local label="$1"
  local dir="$2"
  shift 2
  if run_hc "${dir}" "$@"; then
    echo "ERROR: Adversarial fixture '${label}' unexpectedly PASSED theta-health-check.sh!" >&2
    exit 1
  fi
}

# 2. Verify baseline healthy fixture passes (including retired Lean 4 dir)
HEALTHY="${WORK_DIR}/theta-healthy"
create_healthy_fixture "${HEALTHY}"
CXX="${CXX_COMPILER}" bash "${HEALTH_SCRIPT}" \
  --skip-nix-build \
  --skip-treefmt \
  --skip-sanitizers \
  --theta-utils-lock "${UTILS_LOCK}" \
  "${HEALTHY}" >/dev/null

# 3a. Mismatched nixpkgs revision in flake.lock
BAD_REV="${WORK_DIR}/bad-rev"
create_healthy_fixture "${BAD_REV}"
sed -i "s/${EXPECTED_REV}/0000000000000000000000000000000000000000/" "${BAD_REV}/flake.lock"
expect_hc_fail "mismatched-nixpkgs-rev" "${BAD_REV}"

# 3b. Duplicate nixpkgs_2 node in flake.lock
BAD_DUP="${WORK_DIR}/bad-nixpkgs2"
create_healthy_fixture "${BAD_DUP}"
python3 - "${BAD_DUP}/flake.lock" "${EXPECTED_REV}" <<'PY'
import json, pathlib, sys
p = pathlib.Path(sys.argv[1])
d = json.loads(p.read_text())
d["nodes"]["nixpkgs_2"] = {
    "locked": {"owner": "nixos", "repo": "nixpkgs", "rev": sys.argv[2], "type": "github"}
}
p.write_text(json.dumps(d, indent=2))
PY
expect_hc_fail "duplicate-nixpkgs_2" "${BAD_DUP}"

# 3c. Missing // FILENAME: banner on header or bench/ source
BAD_BANNER="${WORK_DIR}/bad-banner"
create_healthy_fixture "${BAD_BANNER}"
cat >"${BAD_BANNER}/include/theta/healthy.hpp" <<'CPP'
#pragma once
namespace theta::healthy {
int value() noexcept;
}
CPP
expect_hc_fail "missing-filename-banner" "${BAD_BANNER}"

BAD_BENCH_BANNER="${WORK_DIR}/bad-bench-banner"
create_healthy_fixture "${BAD_BENCH_BANNER}"
mkdir -p "${BAD_BENCH_BANNER}/bench"
cat >"${BAD_BENCH_BANNER}/bench/missing_banner.cpp" <<'CPP'
int unused_bench_helper() { return 0; }
CPP
expect_hc_fail "missing-bench-dir-banner" "${BAD_BENCH_BANNER}"

# 3d. Missing #pragma once in header
BAD_PRAGMA="${WORK_DIR}/bad-pragma"
create_healthy_fixture "${BAD_PRAGMA}"
cat >"${BAD_PRAGMA}/include/theta/healthy.hpp" <<'CPP'
// FILENAME: include/theta/healthy.hpp
namespace theta::healthy {
int value() noexcept;
}
CPP
expect_hc_fail "missing-pragma-once" "${BAD_PRAGMA}"

# 3e. Header-scope `using namespace`
BAD_USING="${WORK_DIR}/bad-using-ns"
create_healthy_fixture "${BAD_USING}"
cat >"${BAD_USING}/include/theta/healthy.hpp" <<'CPP'
// FILENAME: include/theta/healthy.hpp
#pragma once
namespace std {}
using namespace std;
namespace theta::healthy {
int value() noexcept;
}
CPP
expect_hc_fail "header-using-namespace" "${BAD_USING}"

# 3f. Missing `theta_add_header_check` when `include/theta/` exists
BAD_NO_HDR_CHECK="${WORK_DIR}/bad-no-hdr-check"
create_healthy_fixture "${BAD_NO_HDR_CHECK}"
sed -i '/theta_add_header_check/d' "${BAD_NO_HDR_CHECK}/CMakeLists.txt"
expect_hc_fail "missing-theta_add_header_check" "${BAD_NO_HDR_CHECK}"

# 3g. Zero registered CTest tests
BAD_ZERO_TESTS="${WORK_DIR}/bad-zero-tests"
create_healthy_fixture "${BAD_ZERO_TESTS}"
sed -i '/add_test(/d' "${BAD_ZERO_TESTS}/CMakeLists.txt"
expect_hc_fail "zero-ctest-tests" "${BAD_ZERO_TESTS}"

# 3h. Broken `.pc` linking nonexistent library (passes `pkg-config --validate`,
#     caught by consumer link gate!)
BAD_PC_GHOST="${WORK_DIR}/bad-pc-ghost"
create_healthy_fixture "${BAD_PC_GHOST}"
cat >>"${BAD_PC_GHOST}/CMakeLists.txt" <<'CMAKE'
install(CODE "file(WRITE \"\${CMAKE_INSTALL_PREFIX}/lib/pkgconfig/theta-healthy.pc\" \"Name: theta-healthy\nDescription: broken\nVersion: 0.1.0\nLibs: -lnonexistent_ghost_lib_xyz\n\")")
CMAKE
expect_hc_fail "broken-pc-nonexistent-lib" "${BAD_PC_GHOST}"

# 3i. Broken `.pc` leaking `*-preload` interposer into normal consumer `Libs:`
BAD_PC_PRELOAD="${WORK_DIR}/bad-pc-preload"
create_healthy_fixture "${BAD_PC_PRELOAD}"
cat >>"${BAD_PC_PRELOAD}/CMakeLists.txt" <<'CMAKE'
install(CODE "file(WRITE \"\${CMAKE_INSTALL_PREFIX}/lib/pkgconfig/theta-healthy.pc\" \"Name: theta-healthy\nDescription: preload-leak\nVersion: 0.1.0\nLibs: -ltheta-healthy-preload\n\")")
CMAKE
expect_hc_fail "broken-pc-preload-leak" "${BAD_PC_PRELOAD}"

# 3j. Broken `*-config.cmake` failing downstream `find_package`
BAD_CMAKE_CFG="${WORK_DIR}/bad-cmake-cfg"
create_healthy_fixture "${BAD_CMAKE_CFG}"
cat >>"${BAD_CMAKE_CFG}/CMakeLists.txt" <<'CMAKE'
install(CODE "file(APPEND \"\${CMAKE_INSTALL_PREFIX}/lib/cmake/theta-healthy/theta-healthy-config.cmake\" \"\nmessage(FATAL_ERROR \\\"Corrupted config\\\")\n\")")
CMAKE
expect_hc_fail "broken-cmake-config" "${BAD_CMAKE_CFG}"

# 4. Verify EXIT trap left zero leaked temp dirs inside ${TMPDIR}
LEAKED="$(find "${TMPDIR}" -mindepth 1 -maxdepth 1)"
if [[ -n ${LEAKED} ]]; then
  echo "ERROR: theta-health-check.sh leaked temporary artifacts on exit: ${LEAKED}" >&2
  exit 1
fi
