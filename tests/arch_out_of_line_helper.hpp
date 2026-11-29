// FILENAME: tests/arch_out_of_line_helper.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>

namespace theta::arch::test_detail {

// Out-of-line functions defined in `arch_out_of_line_helper.cpp` using
// `THETA_NOINLINE`, `THETA_ALIGNED_NOINLINE`, and `THETA_COLD_NOINLINE` (with
// zero internal callers in that `.cpp` file) to verify external linkage symbol
// emission and 64-byte code alignment.
[[nodiscard]] std::uint64_t out_of_line_noinline_mix(std::uint64_t x) noexcept;
[[nodiscard]] std::uint64_t out_of_line_aligned64_mix(std::uint64_t x) noexcept;
[[nodiscard]] std::uint64_t out_of_line_cold_mix(std::uint64_t x) noexcept;

}  // namespace theta::arch::test_detail
