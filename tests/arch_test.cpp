// FILENAME: tests/arch_test.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <theta/arch.hpp>
#include <thread>
#include <vector>

#include "arch_out_of_line_helper.hpp"

#if THETA_ARCH_X86_64
#include <immintrin.h>
#elif THETA_ARCH_AARCH64
#include <arm_neon.h>
#endif

#if THETA_HAS_LINUX_RSEQ
#include <sys/rseq.h>
#endif

#if THETA_TSAN_ENABLED
static_assert(!theta::arch::linux_rseq::kCanMultiversion);
static_assert(!theta::arch::linux_rseq::can_multiversion());
static_assert(!theta::arch::can_multiversion(theta::arch::Tier::kLinuxRseq));
static_assert(theta::arch::linux_rseq::Tag::kCanMultiversion ==
              (THETA_HAS_LINUX_RSEQ != 0));
#else
static_assert(theta::arch::linux_rseq::kCanMultiversion ==
              theta::arch::linux_rseq::Tag::kCanMultiversion);
#endif

// Verify that downstream libraries can freely reopen all 8 canonical
// `theta::arch::<grouping>` namespaces to expose explicit backend tiers.
namespace theta::arch::portable {
inline constexpr int kTestBackendMarker = 100;
}  // namespace theta::arch::portable
namespace theta::arch::linux_rseq {
inline constexpr int kTestBackendMarker = 101;
}  // namespace theta::arch::linux_rseq
namespace theta::arch::x86_64 {
inline constexpr int kTestBackendMarker = 102;
}  // namespace theta::arch::x86_64
namespace theta::arch::sse42 {
inline constexpr int kTestBackendMarker = 103;
}  // namespace theta::arch::sse42
namespace theta::arch::avx2 {
inline constexpr int kTestBackendMarker = 104;
}  // namespace theta::arch::avx2
namespace theta::arch::avx512 {
inline constexpr int kTestBackendMarker = 105;
}  // namespace theta::arch::avx512
namespace theta::arch::aarch64 {
inline constexpr int kTestBackendMarker = 106;
}  // namespace theta::arch::aarch64
namespace theta::arch::sve2 {
inline constexpr int kTestBackendMarker = 107;
}  // namespace theta::arch::sve2

namespace theta::arch {
namespace {

#define THETA_ASSERT_ZERO_ONE_EQUIV(macro_val, trait_val) \
  static_assert(((macro_val) == 0) || ((macro_val) == 1), \
                #macro_val " must be strictly 0 or 1");   \
  static_assert((trait_val) == ((macro_val) != 0),        \
                #trait_val " must match Layer-1 " #macro_val)

// ============================================================================
// 1. Layer-1 / Layer-2 Equivalence, Sanitizer Detection & Bug Reproducers
// ============================================================================

TEST(ArchTraitsTest, LayerOneAndLayerTwoAreCompleteAndConsistent) {
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_64, kIsX86_64);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_AARCH64, kIsAarch64);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_OS_LINUX, kIsLinux);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HAS_LINUX_RSEQ, kHasLinuxRseq);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HAS_SYSV_RED_ZONE, kHasSysvRedZone);

  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_TSAN_ENABLED, kTsanEnabled);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ASAN_ENABLED, kAsanEnabled);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HWASAN_ENABLED, kHwasanEnabled);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_MSAN_ENABLED, kMsanEnabled);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_UBSAN_ENABLED, kUbsanEnabled);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SANITIZER_ENABLED, kAnySanitizerEnabled);

  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SSE2, kHasSse2);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SSSE3, kHasSsse3);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SSE4_1, kHasSse41);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SSE4_2, kHasSse42);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_POPCNT, kHasPopcnt);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_PCLMUL, kHasPclmul);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_LZCNT, kHasLzcnt);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_BMI, kHasBmi);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_BMI2, kHasBmi2);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX, kHasAvx);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX2, kHasAvx2);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512F, kHasAvx512F);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512BW, kHasAvx512Bw);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512VL, kHasAvx512Vl);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512DQ, kHasAvx512Dq);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512VBMI, kHasAvx512Vbmi);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_AVX512VBMI2, kHasAvx512Vbmi2);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_VPCLMULQDQ, kHasVpclmulqdq);

  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_NEON, kHasNeon);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARM_HAS_LSE, kHasArmLse);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARM_HAS_RCPC, kHasArmRcpc);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARM_HAS_CRC32, kHasArmCrc32);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARM_HAS_PMULL, kHasArmPmull);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARM_HAS_SHA3, kHasArmSha3);
  static_assert(kHasArmEor3 == kHasArmSha3);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SVE, kHasSve);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SVE2, kHasSve2);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_SIMD_SVE2_BITPERM, kHasSve2Bitperm);

  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_X86_AMD, kX86VendorAmd);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_ARCH_AVX512_DOUBLE_PUMPED,
                              kAvx512DoublePumped);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HAS_FAST_FSRM, kHasFastFsrm);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HAS_RED_ZONE_STLF_PAUSE,
                              kHasRedZoneStlfPause);
  THETA_ASSERT_ZERO_ONE_EQUIV(THETA_HAS_EVEX_HIGH_REGS, kHasEvexHighRegs);

  static_assert(!(kIsX86_64 && kIsAarch64));
  static_assert(!kHasLinuxRseq || kIsLinux);
  static_assert(!kHasSysvRedZone || kIsX86_64);
  static_assert(!kHasRedZoneStlfPause || (kHasSysvRedZone && !kTsanEnabled &&
                                          !kMsanEnabled && !kHwasanEnabled));
  static_assert(!kHasAvx512F || (kHasAvx2 && kHasAvx && kHasSse42 && kHasSse2));
  static_assert(!kHasAvx2 || (kHasAvx && kHasSse42 && kHasSse41 && kHasSsse3 &&
                              kHasSse2 && kIsX86_64));
  static_assert(!kHasSve2 || (kHasSve && kHasNeon && kIsAarch64));
  static_assert(kCacheLineBytes == 64U);

  EXPECT_EQ(kCacheLineBytes, 64U);
}

TEST(ArchTraitsBugRepro, FastFsrmMatchesHardwareAndVendorInvariants) {
#if defined(__skylake_avx512__) || defined(__cascadelake__) || \
    defined(__cooperlake__)
  static_assert(!theta::arch::kHasFastFsrm,
                "Pre-Ice-Lake AVX-512 Intel targets do NOT have FSRM");
#endif
  static_assert(!(theta::arch::kX86VendorAmd && theta::arch::kHasFastFsrm),
                "__FSRM__ must not bypass !kX86VendorAmd on znver3/4/5");
  SUCCEED();
}

TEST(ArchTraitsBugRepro, RedZoneStlfPauseDisabledOnZeroRedZoneAbis) {
#if defined(_WIN64) || defined(__CYGWIN__)
  static_assert(!theta::arch::kHasRedZoneStlfPause,
                "Windows/Cygwin x64 ABI has 0B stack red zone below %rsp");
#endif
  SUCCEED();
}

TEST(ArchTraitsTest, SanitizerTraitsMatchCompilerFlags) {
#if defined(__SANITIZE_ADDRESS__)
  static_assert(kAsanEnabled && kAnySanitizerEnabled &&
                kAddressOrMemorySanitizerEnabled);
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
  static_assert(kAsanEnabled && kAnySanitizerEnabled &&
                kAddressOrMemorySanitizerEnabled);
#endif
#endif

#if defined(__SANITIZE_UNDEFINED__)
  static_assert(kUbsanEnabled && kAnySanitizerEnabled);
#elif defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer)
  static_assert(kUbsanEnabled && kAnySanitizerEnabled);
#endif
#endif

#if defined(__SANITIZE_THREAD__)
  static_assert(kTsanEnabled && kAnySanitizerEnabled);
  static_assert(!linux_rseq::kCompileTimeSupported);
  static_assert(!kHasRedZoneStlfPause);
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
  static_assert(kTsanEnabled && kAnySanitizerEnabled);
  static_assert(!linux_rseq::kCompileTimeSupported);
  static_assert(!kHasRedZoneStlfPause);
#endif
#endif

  if constexpr (kTsanEnabled) {
    EXPECT_FALSE(linux_rseq::supported());
    EXPECT_EQ(kBestConcurrencyTier, Tier::kPortable);
    EXPECT_EQ(best_runtime_concurrency_tier(), Tier::kPortable);
  }
  SUCCEED();
}

// ============================================================================
// 2. Canonical `theta::arch::<grouping>` Invariants & Runtime Coherence
// ============================================================================

struct CustomUnsupportedTag {
  static constexpr Tier kTier = Tier::kPortable;
  static constexpr std::string_view kName = "custom_unsupported";
  static constexpr bool kCompileTimeSupported = false;
  static constexpr bool kCanMultiversion = false;
  [[nodiscard]] static constexpr bool supported() noexcept { return false; }
};

TEST(ArchGroupingsTest,
     AllEightCanonicalGroupingsSatisfyConceptAndImplication) {
  static_assert(TierTag<portable::Tag>);
  static_assert(TierTag<linux_rseq::Tag>);
  static_assert(TierTag<x86_64::Tag>);
  static_assert(TierTag<sse42::Tag>);
  static_assert(TierTag<avx2::Tag>);
  static_assert(TierTag<avx512::Tag>);
  static_assert(TierTag<aarch64::Tag>);
  static_assert(TierTag<sve2::Tag>);

  // Verify namespace extensibility markers from above
  static_assert(portable::kTestBackendMarker == 100);
  static_assert(linux_rseq::kTestBackendMarker == 101);
  static_assert(x86_64::kTestBackendMarker == 102);
  static_assert(sse42::kTestBackendMarker == 103);
  static_assert(avx2::kTestBackendMarker == 104);
  static_assert(avx512::kTestBackendMarker == 105);
  static_assert(aarch64::kTestBackendMarker == 106);
  static_assert(sve2::kTestBackendMarker == 107);

  // Compile-time monotonic implication chains
  static_assert(portable::kCompileTimeSupported);
  static_assert(!avx512::kCompileTimeSupported || avx2::kCompileTimeSupported);
  static_assert(!avx2::kCompileTimeSupported || sse42::kCompileTimeSupported);
  static_assert(!sse42::kCompileTimeSupported || x86_64::kCompileTimeSupported);
  static_assert(!x86_64::kCompileTimeSupported ||
                portable::kCompileTimeSupported);
  static_assert(!sve2::kCompileTimeSupported || aarch64::kCompileTimeSupported);
  static_assert(!aarch64::kCompileTimeSupported ||
                portable::kCompileTimeSupported);

  // Foreign-ISA tiers must be statically false and non-multiversionable
  static_assert(!kIsX86_64 ||
                (!aarch64::kCompileTimeSupported &&
                 !aarch64::kCanMultiversion && !sve2::kCompileTimeSupported &&
                 !sve2::kCanMultiversion));
  static_assert(!kIsAarch64 ||
                (!x86_64::kCompileTimeSupported && !x86_64::kCanMultiversion &&
                 !sse42::kCompileTimeSupported && !sse42::kCanMultiversion &&
                 !avx2::kCompileTimeSupported && !avx2::kCanMultiversion &&
                 !avx512::kCompileTimeSupported && !avx512::kCanMultiversion));
  if constexpr (kIsX86_64) {
    EXPECT_FALSE(aarch64::supported());
    EXPECT_FALSE(sve2::supported());
  }
  if constexpr (kIsAarch64) {
    EXPECT_FALSE(x86_64::supported());
    EXPECT_FALSE(sse42::supported());
    EXPECT_FALSE(avx2::supported());
    EXPECT_FALSE(avx512::supported());
  }

  // Runtime monotonic implication chains
  EXPECT_TRUE(portable::supported());
  if (avx512::supported()) {
    EXPECT_TRUE(avx2::supported());
  }
  if (avx2::supported()) {
    EXPECT_TRUE(sse42::supported());
  }
  if (sse42::supported()) {
    EXPECT_TRUE(x86_64::supported());
  }
  if (sve2::supported()) {
    EXPECT_TRUE(aarch64::supported());
  }

  // Every ISA tier statically enabled in the running binary must be supported
  // at runtime on this host (`linux_rseq` additionally depends on runtime OS).
  for (const Tier t :
       {Tier::kPortable, Tier::kX86_64, Tier::kSse42, Tier::kAvx2,
        Tier::kAvx512, Tier::kAarch64, Tier::kSve2}) {
    EXPECT_EQ(compile_time_supported(t),
              (t == Tier::kPortable && portable::compile_time_supported()) ||
                  (t == Tier::kX86_64 && x86_64::compile_time_supported()) ||
                  (t == Tier::kSse42 && sse42::compile_time_supported()) ||
                  (t == Tier::kAvx2 && avx2::compile_time_supported()) ||
                  (t == Tier::kAvx512 && avx512::compile_time_supported()) ||
                  (t == Tier::kAarch64 && aarch64::compile_time_supported()) ||
                  (t == Tier::kSve2 && sve2::compile_time_supported()));
    if (compile_time_supported(t)) {
      EXPECT_TRUE(runtime_supported(t))
          << "Compile-time enabled tier " << tier_name(t)
          << " reported unsupported at runtime!";
    }
  }

  // Verify custom priority subset selection
  using CustomSubsetTag = SelectCompileTimeTier<avx512::Tag, avx2::Tag,
                                                aarch64::Tag, portable::Tag>;
  static_assert(compile_time_supported<CustomSubsetTag>());

  static_assert(TierTag<CustomUnsupportedTag>);
  static_assert(!compile_time_supported<CustomUnsupportedTag>());
  static_assert(
      std::is_same_v<SelectCompileTimeTier<CustomUnsupportedTag, portable::Tag>,
                     portable::Tag>);

  const Tier best_custom = select_runtime_tier<avx512::Tag, avx2::Tag,
                                               aarch64::Tag, portable::Tag>();
  EXPECT_TRUE(runtime_supported(best_custom));
  EXPECT_TRUE(runtime_supported(best_runtime_isa_tier()));
  EXPECT_TRUE(runtime_supported(best_runtime_concurrency_tier()));
}

TEST(ArchGroupingsTest, RuntimeCapsProbeIsThreadSafeAndPreservesErrno) {
  errno = 37;
  const std::uint64_t forced = detail::init_runtime_caps();
  EXPECT_EQ(errno, 37);
  const RuntimeCaps expected{forced};

  std::vector<std::thread> workers;
  workers.reserve(8U);
  for (int t = 0; t < 8; ++t) {
    workers.emplace_back([expected]() {
      for (int i = 0; i < 64; ++i) {
        detail::g_runtime_caps_cache.store_relaxed(0ULL);
        const RuntimeCaps got = runtime_caps();
        EXPECT_EQ(got, expected);
      }
    });
  }
  for (auto& th : workers) {
    th.join();
  }
}

TEST(ArchGroupingsTest, LinuxRseqRespectsGlibcTunablesEnvironment) {
  const char* expect_disabled = std::getenv("THETA_TEST_EXPECT_RSEQ_DISABLED");
  if (expect_disabled != nullptr && std::strcmp(expect_disabled, "1") == 0) {
#if THETA_HAS_LINUX_RSEQ
    EXPECT_EQ(__rseq_size, 0U);
#endif
    EXPECT_FALSE(linux_rseq::supported());
    EXPECT_EQ(best_runtime_concurrency_tier(), Tier::kPortable);
  }
}

// ============================================================================
// 3. Synthetic CPUID + XCR0, ARM HWCAP & Linux `rseq` Decoder Unit Tests
// ============================================================================

constexpr X86CpuSnapshot make_icelake_snapshot() noexcept {
  X86CpuSnapshot s{};
  // GenuineIntel, max basic leaf = 0x16
  s.leaf0 = {0x16U, 0x756E6547U, 0x6C65746EU, 0x49656E69U};
  // SSE2 (EDX[26]), PCLMUL(1), SSSE3(9), SSE4.1(19), SSE4.2(20), POPCNT(23),
  // XSAVE(26), OSXSAVE(27), AVX(28)
  s.leaf1.edx = (1U << 26U);
  s.leaf1.ecx = (1U << 1U) | (1U << 9U) | (1U << 19U) | (1U << 20U) |
                (1U << 23U) | (1U << 26U) | (1U << 27U) | (1U << 28U);
  // BMI1(3), AVX2(5), BMI2(8), AVX512F(16), AVX512DQ(17), AVX512BW(30),
  // AVX512VL(31)
  s.leaf7_0.ebx = (1U << 3U) | (1U << 5U) | (1U << 8U) | (1U << 16U) |
                  (1U << 17U) | (1U << 30U) | (1U << 31U);
  // AVX512_VBMI(1), AVX512_VBMI2(6), VPCLMULQDQ(10)
  s.leaf7_0.ecx = (1U << 1U) | (1U << 6U) | (1U << 10U);
  // FSRM(4)
  s.leaf7_0.edx = (1U << 4U);
  // LZCNT (`ABM` ECX[5])
  s.ext_leaf0.eax = 0x80000008U;
  s.ext_leaf1.ecx = (1U << 5U);
  // Full XMM + YMM + opmask + ZMM OS state
  s.xcr0 = 0xE6ULL;
  return s;
}

TEST(ArchDecoderTest, X86CpuidAndXcr0BoundaryMatrix) {
  // 1. Full Intel Ice Lake / Sapphire Rapids snapshot (`constexpr` + runtime)
  constexpr RuntimeCaps kIceLake = decode_x86_caps(make_icelake_snapshot());
  static_assert(kIceLake.supports(Tier::kPortable));
  static_assert(kIceLake.supports(Tier::kX86_64));
  static_assert(kIceLake.supports(Tier::kSse42));
  static_assert(kIceLake.supports(Tier::kAvx2));
  static_assert(kIceLake.supports(Tier::kAvx512));
  static_assert(!kIceLake.supports(Tier::kAarch64));
  static_assert(!kIceLake.supports(Tier::kSve2));
  static_assert(kIceLake.has_fast_fsrm());
  static_assert(!kIceLake.is_x86_amd());
  EXPECT_TRUE(kIceLake.supports(Tier::kAvx512));

  // 2. AMD Zen 4/5: sets `AuthenticAMD` AND leaf 7 `FSRM` bit, yet
  // `has_fast_fsrm()` MUST be false!
  {
    X86CpuSnapshot amd = make_icelake_snapshot();
    amd.leaf0.ebx = 0x68747541U;
    amd.leaf0.edx = 0x69746E65U;
    amd.leaf0.ecx = 0x444D4163U;
    const RuntimeCaps caps = decode_x86_caps(amd);
    EXPECT_TRUE(caps.is_x86_amd());
    EXPECT_FALSE(caps.has_fast_fsrm());
    EXPECT_TRUE(caps.supports(Tier::kAvx512));
  }

  // 3. `max_basic_leaf == 0`: only `portable` supported
  {
    X86CpuSnapshot s = make_icelake_snapshot();
    s.leaf0.eax = 0U;
    const RuntimeCaps caps = decode_x86_caps(s);
    EXPECT_TRUE(caps.supports(Tier::kPortable));
    EXPECT_FALSE(caps.supports(Tier::kX86_64));
    EXPECT_FALSE(caps.supports(Tier::kSse42));
    EXPECT_FALSE(caps.supports(Tier::kAvx2));
    EXPECT_FALSE(caps.supports(Tier::kAvx512));
  }

  // 4. `max_basic_leaf < 7` (`6`): `sse42` works, `avx2` & `avx512` MUST be
  // false
  {
    X86CpuSnapshot s = make_icelake_snapshot();
    s.leaf0.eax = 6U;
    const RuntimeCaps caps = decode_x86_caps(s);
    EXPECT_TRUE(caps.supports(Tier::kSse42));
    EXPECT_FALSE(caps.supports(Tier::kAvx2));
    EXPECT_FALSE(caps.supports(Tier::kAvx512));
  }

  // 5. `max_ext_leaf < 0x80000001` or missing `LZCNT`: `avx2` MUST be false!
  {
    X86CpuSnapshot s1 = make_icelake_snapshot();
    s1.ext_leaf0.eax = 0x80000000U;
    const RuntimeCaps c1 = decode_x86_caps(s1);
    EXPECT_FALSE(c1.has_lzcnt());
    EXPECT_TRUE(c1.supports(Tier::kSse42));
    EXPECT_FALSE(c1.supports(Tier::kAvx2));
    EXPECT_FALSE(c1.supports(Tier::kAvx512));

    X86CpuSnapshot s2 = make_icelake_snapshot();
    s2.ext_leaf1.ecx = 0U;
    const RuntimeCaps c2 = decode_x86_caps(s2);
    EXPECT_FALSE(c2.has_lzcnt());
    EXPECT_FALSE(c2.supports(Tier::kAvx2));
    EXPECT_FALSE(c2.supports(Tier::kAvx512));
  }

  // 6. `OSXSAVE == 0` (even when `xcr0 == 0xE6` and CPUID AVX2/AVX512 bits are
  // set): `avx2` and `avx512` MUST be false!
  {
    X86CpuSnapshot s = make_icelake_snapshot();
    s.leaf1.ecx &= ~(1U << 27U);
    const RuntimeCaps caps = decode_x86_caps(s);
    EXPECT_FALSE(caps.has_avx());
    EXPECT_FALSE(caps.has_avx2());
    EXPECT_FALSE(caps.has_avx512f());
    EXPECT_TRUE(caps.supports(Tier::kSse42));
    EXPECT_FALSE(caps.supports(Tier::kAvx2));
    EXPECT_FALSE(caps.supports(Tier::kAvx512));
  }

  // 7. `AVX2` CPUID bit set with `XCR0` missing `YMM` (`0x2` only): `avx2` MUST
  // be false (prevents guest `#UD` / `SIGILL`!)
  {
    X86CpuSnapshot s = make_icelake_snapshot();
    s.xcr0 = 0x2ULL;  // XMM only, YMM disabled by OS/hypervisor
    const RuntimeCaps caps = decode_x86_caps(s);
    EXPECT_TRUE(caps.supports(Tier::kSse42));
    EXPECT_FALSE(caps.has_avx());
    EXPECT_FALSE(caps.supports(Tier::kAvx2));
    EXPECT_FALSE(caps.supports(Tier::kAvx512));
  }

  // 8. `AVX-512` CPUID bits all set with `XCR0` missing any of bits `5..7`
  // (`opmask`, `ZMM_Hi256`, `Hi16_ZMM`): `avx512` MUST be false while `avx2`
  // remains true!
  for (const std::uint64_t partial_xcr0 :
       {0x06ULL, 0x26ULL, 0x46ULL, 0x66ULL, 0xA6ULL, 0xC6ULL}) {
    X86CpuSnapshot s = make_icelake_snapshot();
    s.xcr0 = partial_xcr0;
    const RuntimeCaps caps = decode_x86_caps(s);
    EXPECT_TRUE(caps.supports(Tier::kAvx2))
        << "xcr0=0x" << std::hex << partial_xcr0;
    EXPECT_FALSE(caps.has_avx512f()) << "xcr0=0x" << std::hex << partial_xcr0;
    EXPECT_FALSE(caps.supports(Tier::kAvx512))
        << "xcr0=0x" << std::hex << partial_xcr0;
  }

  // 9. Missing `VBMI2` or `VPCLMULQDQ` (e.g. Skylake-X / Cascade Lake):
  // `avx512` tier MUST be false while `avx2` remains true!
  {
    X86CpuSnapshot no_vbmi2 = make_icelake_snapshot();
    no_vbmi2.leaf7_0.ecx &= ~(1U << 6U);
    const RuntimeCaps c1 = decode_x86_caps(no_vbmi2);
    EXPECT_TRUE(c1.has_avx512f());
    EXPECT_FALSE(c1.has_avx512vbmi2());
    EXPECT_TRUE(c1.supports(Tier::kAvx2));
    EXPECT_FALSE(c1.supports(Tier::kAvx512));

    X86CpuSnapshot no_vpclmul = make_icelake_snapshot();
    no_vpclmul.leaf7_0.ecx &= ~(1U << 10U);
    const RuntimeCaps c2 = decode_x86_caps(no_vpclmul);
    EXPECT_FALSE(c2.has_vpclmulqdq());
    EXPECT_TRUE(c2.supports(Tier::kAvx2));
    EXPECT_FALSE(c2.supports(Tier::kAvx512));
  }
}

TEST(ArchDecoderTest, ArmHwcapAndLinuxRseqBoundaryMatrix) {
  // 1. Empty HWCAP: only `portable`
  constexpr RuntimeCaps kEmptyArm = decode_arm_caps({0ULL, 0ULL});
  static_assert(kEmptyArm.supports(Tier::kPortable));
  static_assert(!kEmptyArm.supports(Tier::kAarch64));
  static_assert(!kEmptyArm.supports(Tier::kSve2));
  static_assert(kArmHwcapCpuid == (1ULL << 11U));
  static_assert(decode_arm_caps({kArmHwcapCpuid, 0ULL}) == kEmptyArm);

  // 2. Neoverse-N1 (`ASIMD | LSE | LRCPC | CRC32 | PMULL`)
  constexpr ArmHwcapSnapshot kNeoverseN1{kArmHwcapAsimd | kArmHwcapAtomics |
                                             kArmHwcapLrcpc | kArmHwcapCrc32 |
                                             kArmHwcapPmull,
                                         0ULL};
  constexpr RuntimeCaps kN1Caps = decode_arm_caps(kNeoverseN1);
  constexpr std::uint64_t kN1Hwcap = kNeoverseN1.hwcap | kArmHwcapCpuid;
  static_assert(decode_arm_caps({kN1Hwcap, kNeoverseN1.hwcap2}) == kN1Caps);
  static_assert(kN1Caps.supports(Tier::kAarch64));
  static_assert(!kN1Caps.supports(Tier::kSve2));
  static_assert(kN1Caps.has_arm_lse() && kN1Caps.has_arm_rcpc() &&
                kN1Caps.has_arm_crc32() && kN1Caps.has_arm_pmull());
  EXPECT_TRUE(kN1Caps.supports(Tier::kAarch64));
  EXPECT_FALSE(kN1Caps.supports(Tier::kSve2));

  // 3. `SVE2` without `SHA3` (`EOR3`) -> `sve2` tier MUST be false
  {
    const RuntimeCaps no_eor3 =
        decode_arm_caps({kArmHwcapAsimd | kArmHwcapSve, kArmHwcap2Sve2});
    EXPECT_TRUE(no_eor3.supports(Tier::kAarch64));
    EXPECT_TRUE(no_eor3.has_sve2());
    EXPECT_FALSE(no_eor3.has_arm_eor3());
    EXPECT_FALSE(no_eor3.supports(Tier::kSve2));
  }

  // 4. Full ARMv9 (`ASIMD | SVE | SHA3` + `SVE2 | SVEBITPERM`) -> `sve2` true
  {
    constexpr std::uint64_t kHwcap =
        kArmHwcapAsimd | kArmHwcapSve | kArmHwcapSha3;
    constexpr std::uint64_t kHwcap2 = kArmHwcap2Sve2 | kArmHwcap2SveBitperm;
    constexpr RuntimeCaps kV9 = decode_arm_caps({kHwcap, kHwcap2});
    static_assert(decode_arm_caps({kHwcap | kArmHwcapCpuid, kHwcap2}) == kV9);
    EXPECT_TRUE(kV9.supports(Tier::kAarch64));
    EXPECT_TRUE(kV9.supports(Tier::kSve2));
    EXPECT_TRUE(kV9.has_sve2_bitperm());
  }

  // 5. Linux `rseq` runtime gate matrix
  static_assert(decode_linux_rseq_caps(32U, 0x3FF, false, true));
  static_assert(!decode_linux_rseq_caps(0U, 0x3FF, false, true));
  static_assert(!decode_linux_rseq_caps(32U, -1, false, true));
  static_assert(!decode_linux_rseq_caps(32U, (1LL << 3U), false, true));
  static_assert(!decode_linux_rseq_caps(32U, 0x3FF, true, true));
  static_assert(!decode_linux_rseq_caps(32U, 0x3FF, false, false));
  EXPECT_TRUE(decode_linux_rseq_caps(32U, 0x3FF, false, true));
  EXPECT_FALSE(decode_linux_rseq_caps(0U, 0x3FF, false, true));
}

// ============================================================================
// 4. Multi-Versioned Kernel Compilation & Live Host Execution
// ============================================================================

#if THETA_CAN_MULTIVERSION_X86_64
THETA_TARGET_X86_64 THETA_NOINLINE
    std::uint64_t kernel_x86_64_sse2(const std::uint8_t* p) noexcept {
  __m128i v{};
  std::memcpy(&v, p, sizeof(v));
  const __m128i sad = _mm_sad_epu8(v, _mm_setzero_si128());
  return static_cast<std::uint64_t>(_mm_cvtsi128_si64(sad)) +
         static_cast<std::uint64_t>(_mm_extract_epi16(sad, 4));
}

THETA_TARGET_SSE42 THETA_NOINLINE std::uint64_t kernel_sse42_pclmul(
    std::uint64_t x) noexcept {
  const std::uint64_t crc = _mm_crc32_u64(0xFFFFFFFFULL, x);
  const __m128i a = _mm_cvtsi64_si128(static_cast<long long>(x));
  const __m128i b = _mm_cvtsi64_si128(0x1EDC6F41LL);
  const __m128i prod = _mm_clmulepi64_si128(a, b, 0x00);
  return crc ^ static_cast<std::uint64_t>(_mm_cvtsi128_si64(prod)) ^
         static_cast<std::uint64_t>(_mm_popcnt_u64(x));
}

THETA_TARGET_AVX2 THETA_NOINLINE std::uint64_t kernel_avx2_bmi2(
    const std::uint8_t* p, std::uint64_t mask) noexcept {
  const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
  const __m256i sad = _mm256_sad_epu8(v, _mm256_setzero_si256());
  const auto sum_lo = static_cast<std::uint64_t>(
      _mm256_extract_epi64(sad, 0) + _mm256_extract_epi64(sad, 1) +
      _mm256_extract_epi64(sad, 2) + _mm256_extract_epi64(sad, 3));
  const std::uint64_t ext = _pext_u64(sum_lo ^ 0xF0F055AAULL, mask);
  const std::uint64_t blsr = _blsr_u64(mask | 1ULL);
  const std::uint64_t lz = _lzcnt_u64(mask | 1ULL);
  return sum_lo + ext + blsr + lz;
}

THETA_TARGET_AVX512 THETA_NOINLINE std::uint64_t kernel_avx512_icelake(
    const std::uint8_t* p) noexcept {
  const __m512i v = _mm512_loadu_si512(p);
  const __m512i perm = _mm512_permutexvar_epi8(v, v);   // VBMI
  const __m512i shrd = _mm512_shrdi_epi16(perm, v, 3);  // VBMI2
  const __m256i lo = _mm512_castsi512_si256(shrd);
  const __m256i cl = _mm256_clmulepi64_epi128(lo, lo, 0);  // VPCLMULQDQ + VL
  alignas(32) std::array<std::uint64_t, 4> lanes{};
  _mm256_store_si256(reinterpret_cast<__m256i*>(lanes.data()), cl);
  return lanes[0] ^ lanes[1] ^ lanes[2] ^ lanes[3];
}
#endif

#if THETA_CAN_MULTIVERSION_AARCH64
THETA_TARGET_AARCH64 THETA_NOINLINE
    std::uint64_t kernel_aarch64_neon(const std::uint8_t* p) noexcept {
  const uint8x16_t v = vld1q_u8(p);
  return vaddvq_u8(v);
}

THETA_TARGET_SVE2 THETA_NOINLINE std::uint64_t kernel_aarch64_sve2(
    std::uint64_t a, std::uint64_t b, std::uint64_t c) noexcept {
  std::uint64_t vl_bytes = 0ULL;
  uint64x2_t va = vdupq_n_u64(a);
  const uint64x2_t vb = vdupq_n_u64(b);
  const uint64x2_t vc = vdupq_n_u64(c);
  // WHY ASM: (b) Exercise SVE vector-length query (`cntb`) + SHA3 `eor3` inside
  // a multi-versioned function when baseline `-march=armv8-a` omits
  // `<arm_sve.h>`.
  asm("cntb %0\n\t"
      "eor3 %1.16b, %1.16b, %2.16b, %3.16b"
      : "=r"(vl_bytes), "+w"(va)
      : "w"(vb), "w"(vc));
  return vl_bytes + vgetq_lane_u64(va, 0);
}
#endif

TEST(ArchMultiversionTest, SupportedTiersCompileAndExecuteOnHost) {
  alignas(64) std::array<std::uint8_t, 64> buf{};
  for (std::size_t i = 0; i < buf.size(); ++i) {
    buf[i] = static_cast<std::uint8_t>(i + 1U);
  }

#if THETA_CAN_MULTIVERSION_X86_64
  ASSERT_TRUE(x86_64::supported());
  EXPECT_EQ(kernel_x86_64_sse2(buf.data()), 136ULL);
  if (sse42::supported()) {
    EXPECT_NE(kernel_sse42_pclmul(0x123456789ABCDEF0ULL), 0ULL);
  }
  if (avx2::supported()) {
    EXPECT_GT(kernel_avx2_bmi2(buf.data(), 0x0F0F0F0F0F0F0F0FULL), 528ULL);
  }
  if (avx512::supported()) {
    EXPECT_NE(kernel_avx512_icelake(buf.data()), 0xDEADULL);
  }
#elif THETA_CAN_MULTIVERSION_AARCH64
  ASSERT_TRUE(aarch64::supported());
  EXPECT_EQ(kernel_aarch64_neon(buf.data()), 136ULL);
  if (sve2::supported()) {
    EXPECT_EQ(kernel_aarch64_sve2(0xAAULL, 0x55ULL, 0x0FULL) & 0xFFULL,
              ((0xAAULL ^ 0x55ULL ^ 0x0FULL) + 0ULL) & 0xFFULL);
  }
#endif
}

// ============================================================================
// 5. `THETA_MUSTTAIL`, `THETA_NOINLINE` Attributes & Loop Control Pragmas
// ============================================================================

THETA_NOINLINE std::uint64_t musttail_sum(std::uint64_t remaining,
                                          std::uint64_t acc) noexcept {
  if (remaining == 0ULL) {
    return acc;
  }
  THETA_MUSTTAIL return musttail_sum(remaining - 1ULL, acc + remaining);
}

inline THETA_NOINLINE std::uint64_t header_inline_noinline_fn(
    std::uint64_t x) noexcept {
  return x + 7ULL;
}

inline THETA_ALIGNED_NOINLINE std::uint64_t header_inline_aligned_fn(
    std::uint64_t x) noexcept {
  return x + 13ULL;
}

inline THETA_COLD_NOINLINE std::uint64_t header_inline_cold_fn(
    std::uint64_t x) noexcept {
  return x + 29ULL;
}

struct StaticMethodHolder {
  static THETA_ALIGNED_NOINLINE std::uint64_t compute(
      std::uint64_t x) noexcept {
    return x * 5ULL + 2ULL;
  }
};

TEST(ArchCodegenMacrosTest, MusttailHandlesDeepRecursionInConstantStack) {
  constexpr std::uint64_t kDepth = 150000ULL;
  constexpr std::uint64_t kExpected = (kDepth * (kDepth + 1ULL)) / 2ULL;
  EXPECT_EQ(musttail_sum(kDepth, 0ULL), kExpected);
}

TEST(ArchCodegenMacrosTest, OutOfLineAttributesLambdasAndLoopPragmasWork) {
  EXPECT_NE(test_detail::out_of_line_noinline_mix(42ULL), 0ULL);
  EXPECT_NE(test_detail::out_of_line_aligned64_mix(42ULL), 0ULL);
  EXPECT_NE(test_detail::out_of_line_cold_mix(42ULL), 0ULL);

#if THETA_ARCH_X86_64 || THETA_ARCH_AARCH64
  const auto aligned_addr =
      reinterpret_cast<std::uintptr_t>(&test_detail::out_of_line_aligned64_mix);
  if constexpr (kUbsanEnabled) {
    // Clang `-fsanitize=function` (part of `-fsanitize=undefined`) prepends an
    // 8-byte RTTI signature header (`0xc105cafe` + type hash) at the 64B
    // boundary, placing the function entry symbol at `64k + 8`.
    EXPECT_TRUE((aligned_addr % 64U == 0U) || (aligned_addr % 64U == 8U));
  } else {
    EXPECT_EQ(aligned_addr % 64U, 0U);
  }
#endif

  EXPECT_EQ(header_inline_noinline_fn(10ULL), 17ULL);
  EXPECT_EQ(header_inline_aligned_fn(10ULL), 23ULL);
  EXPECT_EQ(header_inline_cold_fn(10ULL), 39ULL);
  EXPECT_EQ(StaticMethodHolder::compute(10ULL), 52ULL);

  // Verify linkage-neutral `THETA_NOINLINE` / `THETA_COLD_NOINLINE` work
  // cleanly on lambdas.
  const auto noinline_lambda = [](std::uint64_t v) THETA_NOINLINE noexcept {
    return v * 3ULL + 1ULL;
  };
  const auto cold_lambda = [](std::uint64_t v) THETA_COLD_NOINLINE noexcept {
    return v + 9ULL;
  };
  EXPECT_EQ(noinline_lambda(10ULL), 31ULL);
  EXPECT_EQ(cold_lambda(10ULL), 19ULL);

  std::uint64_t sum_a = 0ULL;
  THETA_DISABLE_UNROLL
  for (std::uint64_t i = 0; i < 16ULL; ++i) {
    sum_a += i;
  }
  EXPECT_EQ(sum_a, 120ULL);

  std::uint64_t sum_b = 0ULL;
  THETA_SCALAR_LOOP
  for (std::uint64_t i = 0; i < 16ULL; ++i) {
    sum_b += i * 2ULL;
  }
  EXPECT_EQ(sum_b, 240ULL);

  for (int i = 0; i < 8; ++i) {
    cpu_relax();
  }
}

}  // namespace
}  // namespace theta::arch
