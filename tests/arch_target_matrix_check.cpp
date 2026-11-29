// FILENAME: tests/arch_target_matrix_check.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#if defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 0)
#include <theta/arch/detail/defs.hpp>
#else
#include <theta/arch.hpp>
#endif

#if defined(__znver4__)
inline constexpr bool kDefinedZnver4Arch = true;
#else
inline constexpr bool kDefinedZnver4Arch = false;
#endif

namespace theta::arch::matrix_check {

// Universal invariants across every target in the matrix
static_assert((THETA_ARCH_X86_64 == 0) || (THETA_ARCH_X86_64 == 1));
static_assert((THETA_ARCH_AARCH64 == 0) || (THETA_ARCH_AARCH64 == 1));
static_assert(kIsX86_64 && !kIsAarch64);
static_assert(kHasSse2);
static_assert(!(kX86VendorAmd && kHasFastFsrm),
              "__FSRM__ must never bypass !kX86VendorAmd");
static_assert(!kAvx512DoublePumped || kX86VendorAmd ||
              (THETA_ARCH_AVX512_DOUBLE_PUMPED != 0));

#if defined(THETA_MATRIX_X86_BASE)
static_assert(THETA_TIER_X86_64 == 1);
static_assert(THETA_TIER_SSE42 == 0);
static_assert(THETA_TIER_AVX2 == 0);
static_assert(THETA_TIER_AVX512 == 0);
static_assert(!kHasFastFsrm);
static_assert(!kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
static_assert(kHasSysvRedZone);
#endif

#if defined(THETA_MATRIX_X86_V2)
static_assert(kHasSse42 && kHasPopcnt && !kHasPclmul);
static_assert(THETA_TIER_SSE42 == 0);
static_assert(THETA_TIER_AVX2 == 0);
static_assert(!kHasFastFsrm);
static_assert(!kX86VendorAmd);
#endif

#if defined(THETA_MATRIX_X86_V2_PCLMUL)
static_assert(THETA_TIER_SSE42 == 1);
static_assert(THETA_TIER_AVX2 == 0);
static_assert(kBestIsaTier == Tier::kSse42);
#endif

#if defined(THETA_MATRIX_X86_V3)
static_assert(kHasAvx2 && kHasBmi && kHasBmi2 && kHasLzcnt);
static_assert(!kHasPclmul);
static_assert(THETA_TIER_AVX2 == 0);
static_assert(!kHasFastFsrm);
#endif

#if defined(THETA_MATRIX_X86_V3_PCLMUL)
static_assert(THETA_TIER_AVX2 == 1);
static_assert(THETA_TIER_AVX512 == 0);
static_assert(kBestIsaTier == Tier::kAvx2);
#endif

#if defined(THETA_MATRIX_SKYLAKE_AVX512)
static_assert(THETA_TIER_AVX2 == 1);
static_assert(kHasAvx512F && kHasAvx512Bw && kHasAvx512Vl && kHasAvx512Dq);
static_assert(!kHasAvx512Vbmi2 && !kHasVpclmulqdq);
static_assert(THETA_TIER_AVX512 == 0);
static_assert(!kHasFastFsrm,
              "Skylake-X lacks hardware FSRM; short REP MOVSB costs ~40c");
static_assert(!kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
#endif

#if defined(THETA_MATRIX_CASCADELAKE)
static_assert(THETA_TIER_AVX2 == 1);
static_assert(THETA_TIER_AVX512 == 0);
static_assert(!kHasFastFsrm,
              "Cascade Lake lacks hardware FSRM; short REP MOVSB costs ~40c");
static_assert(!kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
#endif

#if defined(THETA_MATRIX_ICELAKE_SERVER)
static_assert(THETA_TIER_AVX512 == 1);
static_assert(kBestIsaTier == Tier::kAvx512);
static_assert(kHasFastFsrm);
static_assert(!kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
static_assert(kHasEvexHighRegs);
#endif

#if defined(THETA_MATRIX_ALDERLAKE)
static_assert(THETA_TIER_AVX2 == 1);
static_assert(THETA_TIER_AVX512 == 0);
static_assert(kHasFastFsrm);
static_assert(!kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
#endif

#if defined(THETA_MATRIX_ZNVER4)
static_assert(THETA_TIER_AVX512 == 1);
static_assert(kBestIsaTier == Tier::kAvx512);
static_assert(kX86VendorAmd);
static_assert(kAvx512DoublePumped);
static_assert(!kHasFastFsrm);
#endif

#if defined(THETA_MATRIX_ZNVER5)
static_assert(THETA_TIER_AVX512 == 1);
static_assert(kBestIsaTier == Tier::kAvx512);
static_assert(kX86VendorAmd);
static_assert(!kAvx512DoublePumped);
static_assert(!kHasFastFsrm);
#endif

#if defined(THETA_MATRIX_V4_TUNE_ZNVER4_MACRO)
// Verifies `<theta/arch.hpp>` Layer-1 `__tune_znver4__` detection when a
// compiler (such as GCC `-march=x86-64-v4 -mtune=znver4`) defines
// `__tune_znver4__` without `__znver4__`.
static_assert(!kDefinedZnver4Arch,
              "__znver4__ must not be set on -march=x86-64-v4");
static_assert(kHasAvx512F && kHasAvx512Bw && kHasAvx512Vl && kHasAvx512Dq);
static_assert(kX86VendorAmd, "__tune_znver4__ must set kX86VendorAmd");
static_assert(kAvx512DoublePumped,
              "__tune_znver4__ must set kAvx512DoublePumped");
static_assert(!kHasFastFsrm);
#endif

#if defined(THETA_MATRIX_WIN64_MSVC)
static_assert(kIsX86_64);
static_assert(kHasSse2);
static_assert(!kHasSysvRedZone);
static_assert(!kHasRedZoneStlfPause,
              "Windows x64 ABI has 0B stack red zone below %rsp");
#endif

}  // namespace theta::arch::matrix_check
