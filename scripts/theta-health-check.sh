#!/usr/bin/env bash
# FILENAME: scripts/theta-health-check.sh
#
# Standard 7-stage repository health check for a theta-* repository.
# Usage:
#   theta-health-check.sh [options] [repo-dir]

set -euo pipefail

usage() {
  cat <<'EOF'
Usage: theta-health-check.sh [options] [repo-dir]

Options:
  --skip-nix-build          Skip 'nix build' (still verifies CMake stage install)
  --skip-treefmt            Skip treefmt / nix fmt gate
  --skip-sanitizers         Skip ASan+UBSan and TSan CTest gates
  --theta-utils-lock <file> Explicit path to theta-utils/flake.lock
  -h, --help                Show this help message and exit
EOF
}

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR=""
SKIP_NIX_BUILD=0
SKIP_TREEFMT=0
SKIP_SANITIZERS=0
THETA_UTILS_LOCK=""

while [[ $# -gt 0 ]]; do
  case "$1" in
  -h | --help)
    usage
    exit 0
    ;;
  --skip-nix-build)
    SKIP_NIX_BUILD=1
    shift
    ;;
  --skip-treefmt)
    SKIP_TREEFMT=1
    shift
    ;;
  --skip-sanitizers)
    SKIP_SANITIZERS=1
    shift
    ;;
  --theta-utils-lock)
    if [[ $# -lt 2 ]]; then
      echo "ERROR: --theta-utils-lock requires a file path argument" >&2
      exit 2
    fi
    THETA_UTILS_LOCK="$2"
    shift 2
    ;;
  --*)
    echo "ERROR: Unknown option '$1'" >&2
    usage >&2
    exit 2
    ;;
  *)
    if [[ -n ${REPO_DIR} ]]; then
      echo "ERROR: Multiple repository directories specified ('${REPO_DIR}' and '$1')" >&2
      exit 2
    fi
    REPO_DIR="$1"
    shift
    ;;
  esac
done

REPO_DIR="${REPO_DIR:-.}"
if [[ ! -d ${REPO_DIR} ]]; then
  echo "ERROR: Repository directory '${REPO_DIR}' does not exist" >&2
  exit 1
fi

CLEANUP_PATHS=()
cleanup() {
  local p
  for p in "${CLEANUP_PATHS[@]}"; do
    rm -rf "${p}"
  done
}
trap cleanup EXIT

cd "${REPO_DIR}"
REPO_ABS="$(pwd)"
REPO_NAME="$(basename "${REPO_ABS}")"

echo "=================================================================="
echo "Running theta health check for: ${REPO_NAME} (${REPO_ABS})"
echo "=================================================================="

# ------------------------------------------------------------------------------
# 0. Verify single shared nixpkgs pin against theta-utils/flake.lock
# ------------------------------------------------------------------------------
if [[ -f "flake.lock" ]]; then
  if [[ -z ${THETA_UTILS_LOCK} ]]; then
    if [[ -f "../theta-utils/flake.lock" ]]; then
      THETA_UTILS_LOCK="../theta-utils/flake.lock"
    elif [[ -f "${SCRIPT_DIR}/../flake.lock" ]] && grep -q "theta-utils:" "${SCRIPT_DIR}/../flake.nix" 2>/dev/null; then
      THETA_UTILS_LOCK="${SCRIPT_DIR}/../flake.lock"
    fi
  fi

  if ! command -v python3 >/dev/null 2>&1; then
    echo "ERROR: 'python3' is required to parse flake.lock JSON structurally" >&2
    exit 1
  fi

  python3 - "${REPO_NAME}" "flake.lock" "${THETA_UTILS_LOCK}" <<'PY'
import json
import os
import pathlib
import sys

repo_name, repo_lock_str, utils_lock_str = sys.argv[1], sys.argv[2], sys.argv[3]
repo_lock_path = pathlib.Path(repo_lock_str).resolve()
repo_lock = json.loads(repo_lock_path.read_text(encoding="utf-8"))

nodes = repo_lock.get("nodes", {})
root_name = repo_lock.get("root", "root")
root_inputs = nodes.get(root_name, {}).get("inputs", {})

is_self_theta_utils = (
    repo_name == "theta-utils" and "theta-utils" not in root_inputs
) or (
    bool(utils_lock_str)
    and pathlib.Path(utils_lock_str).exists()
    and os.path.samefile(repo_lock_path, pathlib.Path(utils_lock_str))
)

nixpkgs_nodes = []
for name, node in nodes.items():
    locked = node.get("locked")
    if not isinstance(locked, dict):
        continue
    orig = node.get("original", {})
    if (
        name == "nixpkgs"
        or name.startswith("nixpkgs_")
        or locked.get("repo") == "nixpkgs"
        or (isinstance(orig, dict) and orig.get("repo") == "nixpkgs")
    ):
        nixpkgs_nodes.append((name, locked))

if len(nixpkgs_nodes) > 1:
    names = ", ".join(n for n, _ in nixpkgs_nodes)
    print(
        f"ERROR: {repo_name}/flake.lock locks multiple nixpkgs inputs ({names})! "
        "Ensure all inputs set `follows = \"theta-utils/nixpkgs\"`.",
        file=sys.stderr,
    )
    sys.exit(1)

if not is_self_theta_utils:
    if not utils_lock_str or not pathlib.Path(utils_lock_str).is_file():
        print(
            f"ERROR: Cannot locate theta-utils/flake.lock to verify {repo_name}/flake.lock nixpkgs pin!",
            file=sys.stderr,
        )
        sys.exit(1)
    utils_lock = json.loads(pathlib.Path(utils_lock_str).read_text(encoding="utf-8"))
    u_nodes = utils_lock.get("nodes", {})
    u_root = utils_lock.get("root", "root")
    u_np_key = u_nodes.get(u_root, {}).get("inputs", {}).get("nixpkgs", "nixpkgs")
    if isinstance(u_np_key, list):
        u_np_key = u_np_key[0]
    expected_rev = u_nodes[u_np_key]["locked"]["rev"]

    if not nixpkgs_nodes:
        print(
            f"ERROR: {repo_name}/flake.lock contains no locked nixpkgs node!",
            file=sys.stderr,
        )
        sys.exit(1)

    for name, locked in nixpkgs_nodes:
        if locked.get("type") == "path":
            print(
                f"ERROR: {repo_name}/flake.lock node '{name}' uses local path lock ({locked.get('path')})!",
                file=sys.stderr,
            )
            sys.exit(1)
        actual_rev = locked.get("rev", "<missing>")
        if actual_rev != expected_rev:
            print(
                f"ERROR: {repo_name}/flake.lock node '{name}' uses nixpkgs rev {actual_rev}, "
                f"expected {expected_rev} from theta-utils/flake.lock!",
                file=sys.stderr,
            )
            sys.exit(1)
    print(f"[0/7] Verified single nixpkgs pin matches theta-utils ({expected_rev[:12]}) ...")
else:
    print("[0/7] Verified theta-utils root flake.lock has a single nixpkgs pin ...")
PY
fi

# ------------------------------------------------------------------------------
# 1. File banners, header hygiene & linter/formatter gate
# ------------------------------------------------------------------------------
echo "[1/7] Checking file banners, public header hygiene, and linters ..."

check_file_banner() {
  local rel="$1"
  local expected_line=""
  case "${rel}" in
  *.h | *.hpp | *.c | *.cc | *.cpp)
    expected_line="// FILENAME: ${rel}"
    ;;
  CMakeLists.txt | */CMakeLists.txt | *.cmake | *.cmake.in | *.nix | *.sh | *.py)
    expected_line="# FILENAME: ${rel}"
    ;;
  *.md)
    expected_line="<!-- FILENAME: ${rel} -->"
    ;;
  *)
    return 0
    ;;
  esac

  local line1=""
  local line2=""
  {
    IFS= read -r line1 || true
    IFS= read -r line2 || true
  } <"${rel}"
  line1="${line1%$'\r'}"
  line2="${line2%$'\r'}"

  if [[ ${line1} == "${expected_line}" ]]; then
    return 0
  fi
  if [[ ${line1} == "#!"* ]] && [[ ${line2} == "${expected_line}" ]]; then
    return 0
  fi

  echo "ERROR: Missing or mismatched file banner in '${rel}' (expected '${expected_line}' on Line 1)" >&2
  exit 1
}

for top_file in CMakeLists.txt flake.nix package.nix treefmt.nix README.md; do
  if [[ -f ${top_file} ]]; then
    check_file_banner "${top_file}"
  fi
done

for sub_dir in include src tests bench benchmarks cmake nix scripts; do
  if [[ -d ${sub_dir} ]]; then
    while IFS= read -r -d '' f; do
      check_file_banner "${f}"
    done < <(find "${sub_dir}" -type f \
      \( -name '*.h' -o -name '*.hpp' -o -name '*.c' -o -name '*.cc' -o -name '*.cpp' \
      -o -name 'CMakeLists.txt' -o -name '*.cmake' -o -name '*.nix' -o -name '*.sh' \
      -o -name '*.py' -o -name '*.md' \) -print0)
  fi
done

HAS_PUBLIC_HEADERS=0
if [[ -d "include/theta" ]]; then
  while IFS= read -r -d '' hdr; do
    HAS_PUBLIC_HEADERS=1
    if ! grep -q "^#pragma once" "${hdr}"; then
      echo "ERROR: Missing '#pragma once' in ${hdr}" >&2
      exit 1
    fi
    if grep -Eq "^[[:space:]]*using[[:space:]]+namespace[[:space:]]+" "${hdr}"; then
      echo "ERROR: Forbidden header-scope 'using namespace' in ${hdr}" >&2
      exit 1
    fi
  done < <(find include/theta -type f \( -name '*.h' -o -name '*.hpp' \) -print0)
fi

if [[ ${SKIP_TREEFMT} -eq 0 ]]; then
  if command -v treefmt >/dev/null 2>&1; then
    treefmt --fail-on-change
  elif [[ -f "flake.nix" ]] && command -v nix >/dev/null 2>&1; then
    nix fmt -- --fail-on-change
  else
    echo "ERROR: Required formatter gate tool 'treefmt' (or 'nix') is missing from PATH!" >&2
    exit 1
  fi
else
  echo "      Skipping treefmt (--skip-treefmt)."
fi

# ------------------------------------------------------------------------------
# 2-6. CMake Configure, -Werror Build, Header Check, CTest, Sanitizers & Bench
# ------------------------------------------------------------------------------
BUILD_DIR=""
CXX_COMPILER="${CXX:-c++}"

if [[ -f "CMakeLists.txt" ]]; then
  echo "[2/7] Configuring and building with CMake + Ninja (-Werror) ..."
  BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-health-${REPO_NAME}.XXXXXX")"
  CLEANUP_PATHS+=("${BUILD_DIR}")

  BUILD_BENCHMARK=ON cmake -S . -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_LIBDIR=lib \
    -DCMAKE_INSTALL_INCLUDEDIR=include \
    -DBUILD_TESTING=ON

  if [[ -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    cached_cxx="$(grep -E '^CMAKE_CXX_COMPILER:(FILEPATH|STRING)=' "${BUILD_DIR}/CMakeCache.txt" | head -n 1 | cut -d= -f2- || true)"
    if [[ -n ${cached_cxx} ]]; then
      CXX_COMPILER="${cached_cxx}"
    fi
  fi

  cmake --build "${BUILD_DIR}"

  # 3. Self-contained header check (mandatory whenever include/theta/ has headers)
  echo "[3/7] Verifying self-contained public headers ..."
  NINJA_ALL_TARGETS="$(ninja -C "${BUILD_DIR}" -t targets all 2>/dev/null || true)"
  if [[ ${HAS_PUBLIC_HEADERS} -eq 1 ]]; then
    if ! grep "^theta_header_check:" <<<"${NINJA_ALL_TARGETS}" >/dev/null; then
      echo "ERROR: include/theta/ contains headers, but CMake target 'theta_header_check' is missing!" >&2
      echo "       Call theta_add_header_check() in CMakeLists.txt." >&2
      exit 1
    fi
    cmake --build "${BUILD_DIR}" --target theta_header_check
  elif grep "^theta_header_check:" <<<"${NINJA_ALL_TARGETS}" >/dev/null; then
    cmake --build "${BUILD_DIR}" --target theta_header_check
  fi

  # 4. Unit test suite (--no-tests=error prevents 0-test repos from silently passing)
  echo "[4/7] Running CTest unit test suite ..."
  ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error

  # 5. Sanitizer pass (ASan + UBSan and TSan)
  if [[ ${SKIP_SANITIZERS} -eq 0 ]]; then
    echo "[5/7] Running ASan+UBSan and TSan sanitizer test suites ..."
    USES_THETA_BUILD=0
    if grep -Eq '(^|[^a-zA-Z0-9_])(theta_enable_strict_warnings|theta_configure_optimization)[[:space:]]*\(' CMakeLists.txt 2>/dev/null; then
      USES_THETA_BUILD=1
    fi

    ASAN_BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-health-asan-${REPO_NAME}.XXXXXX")"
    CLEANUP_PATHS+=("${ASAN_BUILD_DIR}")
    if [[ ${USES_THETA_BUILD} -eq 1 ]]; then
      cmake -S . -B "${ASAN_BUILD_DIR}" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_TESTING=ON \
        -DTHETA_ENABLE_ASAN=ON \
        -DTHETA_ENABLE_UBSAN=ON
    else
      CXXFLAGS="${CXXFLAGS:+${CXXFLAGS} }-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g" \
        cmake -S . -B "${ASAN_BUILD_DIR}" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_TESTING=ON \
        -DTHETA_ENABLE_ASAN=ON \
        -DTHETA_ENABLE_UBSAN=ON
    fi
    cmake --build "${ASAN_BUILD_DIR}"
    ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" \
      UBSAN_OPTIONS="halt_on_error=1:abort_on_error=1:print_stacktrace=1" \
      ctest --test-dir "${ASAN_BUILD_DIR}" --output-on-failure --no-tests=error
    rm -rf "${ASAN_BUILD_DIR}"

    TSAN_BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-health-tsan-${REPO_NAME}.XXXXXX")"
    CLEANUP_PATHS+=("${TSAN_BUILD_DIR}")
    if [[ ${USES_THETA_BUILD} -eq 1 ]]; then
      cmake -S . -B "${TSAN_BUILD_DIR}" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_TESTING=ON \
        -DTHETA_ENABLE_TSAN=ON
    else
      CXXFLAGS="${CXXFLAGS:+${CXXFLAGS} }-fsanitize=thread -fno-omit-frame-pointer -g" \
        cmake -S . -B "${TSAN_BUILD_DIR}" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_TESTING=ON \
        -DTHETA_ENABLE_TSAN=ON
    fi
    cmake --build "${TSAN_BUILD_DIR}"
    TSAN_OPTIONS="halt_on_error=1" \
      ctest --test-dir "${TSAN_BUILD_DIR}" --output-on-failure --no-tests=error
    rm -rf "${TSAN_BUILD_DIR}"
  else
    echo "[5/7] Skipping sanitizer suites (--skip-sanitizers)."
  fi

  # 6. Benchmark smoke pass (excluding CMake compiler-probe artifacts)
  echo "[6/7] Running benchmark smoke checks ..."
  while IFS= read -r -d '' bench_bin; do
    echo "      Smoke-testing benchmark: $(basename "${bench_bin}")"
    "${bench_bin}" --benchmark_min_time=0.001s >/dev/null
  done < <(find "${BUILD_DIR}" -maxdepth 3 -not -path '*/CMakeFiles/*' -type f -executable \( -name '*bench*' -o -name '*_bm' \) -print0)
else
  echo "[2-6/7] No CMakeLists.txt found; skipping CMake build/test/sanitizer/benchmark steps."
fi

# ------------------------------------------------------------------------------
# 7. Install artifact & downstream consumer link gate (CMake + pkg-config)
# ------------------------------------------------------------------------------
verify_installed_prefix() {
  local prefix="$1"

  if ! command -v pkg-config >/dev/null 2>&1; then
    echo "ERROR: 'pkg-config' is required to validate installed .pc packages!" >&2
    exit 1
  fi

  if [[ ${HAS_PUBLIC_HEADERS} -eq 1 ]] && [[ ! -d "${prefix}/include/theta" ]]; then
    echo "ERROR: Install output missing ${prefix}/include/theta" >&2
    exit 1
  fi

  if [[ ! -d "${prefix}/lib/cmake" ]] || ! find "${prefix}/lib/cmake" -name '*-config.cmake' | grep . >/dev/null; then
    echo "ERROR: Install output missing CMake config in ${prefix}/lib/cmake/" >&2
    exit 1
  fi

  if [[ ! -d "${prefix}/lib/pkgconfig" ]] || ! find "${prefix}/lib/pkgconfig" -name '*.pc' | grep . >/dev/null; then
    echo "ERROR: Install output missing pkg-config (.pc) in ${prefix}/lib/pkgconfig/" >&2
    exit 1
  fi

  local consumer_work
  consumer_work="$(mktemp -d "${TMPDIR:-/tmp}/theta-consumer-${REPO_NAME}.XXXXXX")"
  CLEANUP_PATHS+=("${consumer_work}")
  cat >"${consumer_work}/main.cpp" <<'CPP'
int main() { return 0; }
CPP

  local pc
  for pc in "${prefix}"/lib/pkgconfig/*.pc; do
    pkg-config --validate "${pc}"
    local pc_name
    pc_name="$(basename "${pc}" .pc)"

    local pc_cflags=""
    local pc_libs=""
    pc_cflags="$(PKG_CONFIG_PATH="${prefix}/lib/pkgconfig:${PKG_CONFIG_PATH:-}" pkg-config --define-variable="prefix=${prefix}" --cflags "${pc_name}")"
    pc_libs="$(PKG_CONFIG_PATH="${prefix}/lib/pkgconfig:${PKG_CONFIG_PATH:-}" pkg-config --define-variable="prefix=${prefix}" --libs "${pc_name}")"

    if [[ ${pc_name} != *-preload ]] && [[ " ${pc_libs} " =~ [[:space:]]-l[^[:space:]]*-preload[[:space:]] ]]; then
      echo "ERROR: ${pc_name}.pc leaks LD_PRELOAD interposer library into Libs: (${pc_libs})" >&2
      exit 1
    fi

    local -a pc_flag_arr=()
    # shellcheck disable=SC2206
    pc_flag_arr=(${pc_cflags} ${pc_libs})
    "${CXX_COMPILER}" -std=c++23 "${consumer_work}/main.cpp" "${pc_flag_arr[@]}" -o "${consumer_work}/pc_smoke_${pc_name}"
  done

  local cfg_file
  while IFS= read -r -d '' cfg_file; do
    local cfg_dir
    cfg_dir="$(dirname "${cfg_file}")"
    local pkg_name
    pkg_name="$(basename "${cfg_file}" -config.cmake)"
    if [[ ${pkg_name} == "theta-cmake" ]]; then
      continue
    fi

    local targets_file="${cfg_dir}/${pkg_name}-targets.cmake"
    local -a exported_targets=()
    if [[ -f ${targets_file} ]]; then
      while IFS= read -r tgt_line; do
        if [[ -n ${tgt_line} ]] && [[ ${tgt_line} != *-preload ]]; then
          exported_targets+=("${tgt_line}")
        fi
      done < <(sed -nE 's/^add_library\((theta::[^[:space:])]+)[[:space:]]+(SHARED|STATIC|INTERFACE)[[:space:]]+IMPORTED.*/\1/p' "${targets_file}")
    fi

    local proj_dir="${consumer_work}/cmake_${pkg_name}"
    mkdir -p "${proj_dir}"
    cp "${consumer_work}/main.cpp" "${proj_dir}/main.cpp"

    local link_line=""
    if [[ ${#exported_targets[@]} -gt 0 ]]; then
      link_line="target_link_libraries(consumer_smoke PRIVATE ${exported_targets[*]})"
    elif [[ ${pkg_name} != *-preload ]]; then
      echo "ERROR: ${targets_file} exports zero linkable theta:: targets for ${pkg_name}" >&2
      exit 1
    fi

    cat >"${proj_dir}/CMakeLists.txt" <<CMAKE
cmake_minimum_required(VERSION 3.25)
project(theta_downstream_smoke LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(${pkg_name} CONFIG REQUIRED)
add_executable(consumer_smoke main.cpp)
${link_line}
CMAKE

    cmake -S "${proj_dir}" -B "${proj_dir}/build" -G Ninja \
      -DCMAKE_PREFIX_PATH="${prefix}" >/dev/null
    cmake --build "${proj_dir}/build" >/dev/null
  done < <(find "${prefix}/lib/cmake" -name '*-config.cmake' -print0)
}

if [[ ${SKIP_NIX_BUILD} -eq 0 ]] && [[ -f "flake.nix" ]]; then
  if ! command -v nix >/dev/null 2>&1; then
    echo "ERROR: 'nix' is required for the Step 7 build/artifact check (or pass --skip-nix-build)" >&2
    exit 1
  fi
  echo "[7/7] Running 'nix build' and verifying downstream CMake & pkg-config consumers ..."
  OUT_LINK="$(mktemp -u "${TMPDIR:-/tmp}/theta-nix-result-${REPO_NAME}.XXXXXX")"
  CLEANUP_PATHS+=("${OUT_LINK}")
  nix build -o "${OUT_LINK}"
  verify_installed_prefix "${OUT_LINK}"
elif [[ -n ${BUILD_DIR} ]] && grep -Eq '(^|[^a-zA-Z0-9_])(install|theta_install_package)[[:space:]]*\(' CMakeLists.txt 2>/dev/null; then
  echo "[7/7] Verifying staged CMake install & downstream CMake / pkg-config consumers ..."
  STAGE_PREFIX="$(mktemp -d "${TMPDIR:-/tmp}/theta-stage-${REPO_NAME}.XXXXXX")"
  CLEANUP_PATHS+=("${STAGE_PREFIX}")
  cmake --install "${BUILD_DIR}" --prefix "${STAGE_PREFIX}" >/dev/null
  verify_installed_prefix "${STAGE_PREFIX}"
else
  echo "[7/7] No installable package rules found; skipping artifact check."
fi

echo "✅ Health check PASSED for ${REPO_NAME}!"
