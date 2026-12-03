// FILENAME: tests/mixed_flags_odr_probe.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <theta/arch.hpp>

namespace theta::arch::test_odr {

THETA_PUSH_X86_BASELINE_TARGET

template <TierTag Tag>
struct MixedOdrProbe {
  static constexpr Tier kTagTier = Tag::kTier;
  static constexpr bool kCanMv = Tag::kCanMultiversion;

  [[nodiscard]] static bool query_supported() noexcept {
    return Tag::supported();
  }
};

THETA_POP_X86_BASELINE_TARGET

struct MixedOdrSnapshot {
  std::uint64_t raw_caps = 0;
  Tier compile_best_isa = Tier::kPortable;
  Tier runtime_best_isa = Tier::kPortable;
  bool compile_has_avx2 = false;
  bool runtime_avx2_supported = false;
  bool probe_avx2_supported = false;
  bool probe_sse42_supported = false;
  bool probe_x86_64_supported = false;
};

// Baseline-ISA-safe probe compiled inside the AVX2+PCLMUL(+APX) translation
// unit so even an SSE2-only host can safely verify cold `init_runtime_caps()`
// when the enhanced TU supplies the prevailing inline COMDATs.
[[nodiscard]] MixedOdrSnapshot capture_avx2_tu_baseline_snapshot() noexcept;

// Enhanced-target callers inside the AVX2+PCLMUL TU that cross target-option
// boundaries without `THETA_PUSH_X86_BASELINE_TARGET` (guard at runtime with
// `avx2::supported()` before invoking).
[[nodiscard]] MixedOdrSnapshot capture_avx2_tu_enhanced_snapshot() noexcept;
[[nodiscard]] std::uint64_t probe_avx2_tu_no_pclmul_boundary() noexcept;

}  // namespace theta::arch::test_odr
