// FILENAME: tests/mixed_flags_odr_test.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#include "mixed_flags_odr_probe.hpp"

#ifndef THETA_STANDALONE_ODR_MAIN
#include <gtest/gtest.h>
#endif

namespace theta::arch::test_odr {

#if THETA_ARCH_X86_64
static_assert(THETA_TIER_AVX2 == 0);
static_assert(!avx2::kCompileTimeSupported);
static_assert(!avx2::compile_time_supported());
static_assert(!compile_time_supported<avx2::Tag>());
static_assert(!compile_time_supported(Tier::kAvx2));
static_assert(!kHasAvx2);
static_assert(kBestIsaTier == Tier::kX86_64);
#endif

static_assert(detail::fallback_non_linux_arm_caps().raw_bits() ==
              (detail::kCapTierPortable | detail::kCapTierAarch64 |
               detail::kCapNeon));

[[nodiscard]] MixedOdrSnapshot capture_baseline_tu_snapshot() noexcept {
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

}  // namespace theta::arch::test_odr

#ifdef THETA_STANDALONE_ODR_MAIN
int main() {
  const auto base = theta::arch::test_odr::capture_baseline_tu_snapshot();
  const auto avx2_base =
      theta::arch::test_odr::capture_avx2_tu_baseline_snapshot();

#if THETA_ARCH_X86_64
  if (base.compile_has_avx2 || !avx2_base.compile_has_avx2) {
    return 1;
  }
  constexpr theta::arch::Tier kExpectedEnhBest =
#if defined(THETA_DIAMONDRAPIDS_MODE)
      theta::arch::Tier::kAvx512;
#else
      theta::arch::Tier::kAvx2;
#endif
  if (base.compile_best_isa != theta::arch::Tier::kX86_64 ||
      avx2_base.compile_best_isa != kExpectedEnhBest) {
    return 2;
  }
#endif

  if (base.raw_caps != avx2_base.raw_caps ||
      base.runtime_best_isa != avx2_base.runtime_best_isa ||
      base.runtime_avx2_supported != avx2_base.runtime_avx2_supported ||
      base.probe_avx2_supported != avx2_base.probe_avx2_supported ||
      base.probe_sse42_supported != avx2_base.probe_sse42_supported ||
      base.probe_x86_64_supported != avx2_base.probe_x86_64_supported) {
    return 3;
  }

#if !defined(THETA_SKIP_ENHANCED_RUNTIME_EXEC) && \
    !defined(THETA_DIAMONDRAPIDS_MODE)
  if (theta::arch::avx2::supported()) {
    const auto avx2_enh =
        theta::arch::test_odr::capture_avx2_tu_enhanced_snapshot();
    const std::uint64_t cross_bits =
        theta::arch::test_odr::probe_avx2_tu_no_pclmul_boundary();
    if (avx2_enh.raw_caps != base.raw_caps || cross_bits != base.raw_caps) {
      return 4;
    }
  }
#endif
  return 0;
}
#else
namespace theta::arch::test_odr {
namespace {

TEST(ArchMixedFlagsOdrTest, BaselineAndAvx2PclmulTusAgreeAndPreserveOdr) {
  const MixedOdrSnapshot base = capture_baseline_tu_snapshot();
  const MixedOdrSnapshot avx2_base = capture_avx2_tu_baseline_snapshot();

#if THETA_ARCH_X86_64
  EXPECT_FALSE(base.compile_has_avx2);
  EXPECT_TRUE(avx2_base.compile_has_avx2);
  EXPECT_EQ(base.compile_best_isa, Tier::kX86_64);
  EXPECT_EQ(avx2_base.compile_best_isa, Tier::kAvx2);
#endif

  EXPECT_EQ(base.raw_caps, avx2_base.raw_caps);
  EXPECT_EQ(base.runtime_best_isa, avx2_base.runtime_best_isa);
  EXPECT_EQ(base.runtime_avx2_supported, avx2_base.runtime_avx2_supported);
  EXPECT_EQ(base.probe_avx2_supported, avx2_base.probe_avx2_supported);
  EXPECT_EQ(base.probe_sse42_supported, avx2_base.probe_sse42_supported);
  EXPECT_EQ(base.probe_x86_64_supported, avx2_base.probe_x86_64_supported);

  if (avx2::supported()) {
    const MixedOdrSnapshot avx2_enh = capture_avx2_tu_enhanced_snapshot();
    const std::uint64_t cross_bits = probe_avx2_tu_no_pclmul_boundary();
    EXPECT_EQ(avx2_enh.raw_caps, base.raw_caps);
    EXPECT_EQ(cross_bits, base.raw_caps);
  }
}

}  // namespace
}  // namespace theta::arch::test_odr
#endif
