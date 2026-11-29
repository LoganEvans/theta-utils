#!/usr/bin/env bash
# FILENAME: tests/clang_tidy_test.sh

set -euo pipefail

CLANG_TIDY_BIN="$1"
SOURCE_DIR="$2"
BUILD_DIR="$3"

# 1. Positive check: `<theta/arch.hpp>`, detail headers, and representative
#    `theta` constants/structs/classes/snake_case tags pass `.clang-tidy` with
#    zero warnings (`WarningsAsErrors: '*'`).
"${CLANG_TIDY_BIN}" \
  --config-file="${SOURCE_DIR}/.clang-tidy" \
  --header-filter='(include/theta/.*|tests/clang_tidy_fixture\.hpp)' \
  --warnings-as-errors='*' \
  -p "${BUILD_DIR}" \
  "${SOURCE_DIR}/tests/clang_tidy_tu.cpp"

# 2. Negative check: a private class member missing its trailing `_` must still
#    be rejected by `.clang-tidy`.
WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/theta-tidy-neg.XXXXXX")"
trap 'rm -rf "${WORK_DIR}"' EXIT

mkdir -p "${WORK_DIR}/include/theta"
cat >"${WORK_DIR}/include/theta/bad_naming.hpp" <<'CPP'
// FILENAME: include/theta/bad_naming.hpp
#pragma once
namespace theta {
class BadClass {
 public:
  [[nodiscard]] int get() const noexcept { return missing_underscore; }
 private:
  int missing_underscore = 0;
};
}  // namespace theta
CPP

cat >"${WORK_DIR}/bad.cpp" <<'CPP'
#include "include/theta/bad_naming.hpp"
int main() { return theta::BadClass{}.get(); }
CPP

if "${CLANG_TIDY_BIN}" \
  --config-file="${SOURCE_DIR}/.clang-tidy" \
  --header-filter='include/theta/.*' \
  --warnings-as-errors='*' \
  "${WORK_DIR}/bad.cpp" -- -std=c++23 -I"${WORK_DIR}" >/dev/null 2>&1; then
  echo "ERROR: clang-tidy unexpectedly passed private member missing '_' suffix!" >&2
  exit 1
fi
