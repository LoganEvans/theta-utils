// FILENAME: tests/arch_out_of_line_helper.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#include "arch_out_of_line_helper.hpp"

#include <theta/arch.hpp>

namespace theta::arch::test_detail {

THETA_ATTR_NOINLINE std::uint64_t out_of_line_noinline_mix(
    std::uint64_t x) noexcept {
  return (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
}

THETA_ATTR_ALIGNED_NOINLINE std::uint64_t out_of_line_aligned64_mix(
    std::uint64_t x) noexcept {
  return (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
}

THETA_ATTR_COLD_NOINLINE std::uint64_t out_of_line_cold_mix(
    std::uint64_t x) noexcept {
  return x ^ (x >> 31U) ^ 0xA5A5A5A55A5A5A5AULL;
}

}  // namespace theta::arch::test_detail
