// FILENAME: tests/mixed_flags_odr_avx2.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#include "mixed_flags_odr_probe.hpp"

namespace theta::arch::test_odr {

#if THETA_ARCH_X86_64
#if defined(THETA_DIAMONDRAPIDS_MODE)
static_assert(THETA_TIER_AVX512 == 1);
static_assert(avx512::kCompileTimeSupported);
static_assert(kBestIsaTier == Tier::kAvx512);
#else
static_assert(THETA_TIER_AVX2 == 1);
static_assert(avx2::kCompileTimeSupported);
static_assert(avx2::compile_time_supported());
static_assert(compile_time_supported<avx2::Tag>());
static_assert(compile_time_supported(Tier::kAvx2));
static_assert(kHasAvx2);
static_assert(kBestIsaTier == Tier::kAvx2);
#endif
#endif

static_assert(detail::fallback_non_linux_arm_caps().raw_bits() ==
              (detail::kCapTierPortable | detail::kCapTierAarch64 |
               detail::kCapNeon));

constexpr Tier kAvx2TuBestIsa = kBestIsaTier;
constexpr bool kAvx2TuCompileHasAvx2 = avx2::kCompileTimeSupported;

THETA_PUSH_X86_BASELINE_TARGET

MixedOdrSnapshot capture_avx2_tu_baseline_snapshot() noexcept {
  cpu_relax();
  detail::g_runtime_caps_cache.store_relaxed(0ULL);
  MixedOdrSnapshot s{};
  s.raw_caps = runtime_caps().raw_bits();
  s.compile_best_isa = kAvx2TuBestIsa;
  s.runtime_best_isa = best_runtime_isa_tier();
  s.compile_has_avx2 = kAvx2TuCompileHasAvx2;
  s.runtime_avx2_supported = avx2::supported();
  s.probe_avx2_supported = MixedOdrProbe<avx2::Tag>::query_supported();
  s.probe_sse42_supported = MixedOdrProbe<sse42::Tag>::query_supported();
  s.probe_x86_64_supported = MixedOdrProbe<x86_64::Tag>::query_supported();
  return s;
}

THETA_POP_X86_BASELINE_TARGET

// Unwrapped enhanced caller (compiled with the TU's full flags): calls
// `cpu_relax()`, `g_runtime_caps_cache.store(...)`, and `runtime_caps()` across
// the baseline/enhanced target boundary.
MixedOdrSnapshot capture_avx2_tu_enhanced_snapshot() noexcept {
  cpu_relax();
  detail::g_runtime_caps_cache.store_relaxed(0ULL);
  MixedOdrSnapshot s{};
  s.raw_caps = runtime_caps().raw_bits();
  s.compile_best_isa = kBestIsaTier;
  s.runtime_best_isa = best_runtime_isa_tier();
  s.compile_has_avx2 = avx2::kCompileTimeSupported;
  s.runtime_avx2_supported = avx2::supported();
  s.probe_avx2_supported = MixedOdrProbe<avx2::Tag>::query_supported();
  s.probe_sse42_supported = MixedOdrProbe<sse42::Tag>::query_supported();
  s.probe_x86_64_supported = MixedOdrProbe<x86_64::Tag>::query_supported();
  return s;
}

#if THETA_CAN_MULTIVERSION_X86_64
[[gnu::target("no-pclmul")]]
#endif
std::uint64_t probe_avx2_tu_no_pclmul_boundary() noexcept {
  cpu_relax();
  detail::g_runtime_caps_cache.store_relaxed(0ULL);
  return runtime_caps().raw_bits();
}

}  // namespace theta::arch::test_odr
