// FILENAME: include/theta/arch/detail/defs.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#if defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 0)
#include <stddef.h>  // NOLINT(modernize-deprecated-headers)
#include <stdint.h>  // NOLINT(modernize-deprecated-headers)
namespace theta::arch::detail {
using ArchSize = ::size_t;
using ArchU8 = ::uint8_t;
using ArchU32 = ::uint32_t;
using ArchU64 = ::uint64_t;
using ArchI64 = ::int64_t;
using ArchUintptr = ::uintptr_t;
}  // namespace theta::arch::detail
#else
#include <cstddef>
#include <cstdint>
namespace theta::arch::detail {
using ArchSize = std::size_t;
using ArchU8 = std::uint8_t;
using ArchU32 = std::uint32_t;
using ArchU64 = std::uint64_t;
using ArchI64 = std::int64_t;
using ArchUintptr = std::uintptr_t;
}  // namespace theta::arch::detail
#endif

// ============================================================================
// Layer 1: -Wundef-safe 0/1 Preprocessor Macros
// Use ONLY at `#include` dispatch boundaries and target-gated intrinsic /
// inline-`asm` blocks. Inside C++ logic, prefer `theta::arch::*` constexprs.
// ============================================================================

#if defined(__x86_64__) || defined(_M_X64)
#define THETA_ARCH_X86_64 1
#else
#define THETA_ARCH_X86_64 0
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
#define THETA_ARCH_AARCH64 1
#else
#define THETA_ARCH_AARCH64 0
#endif

#if defined(__linux__)
#define THETA_OS_LINUX 1
#else
#define THETA_OS_LINUX 0
#endif

#if THETA_OS_LINUX && __has_include(<sys/rseq.h>)
#define THETA_HAS_LINUX_RSEQ 1
#else
#define THETA_HAS_LINUX_RSEQ 0
#endif

// System V AMD64 ABI provides a 128-byte stack red zone below `%rsp`.
// Windows x64 (`_WIN64`), Cygwin (`__CYGWIN__`), MS ABI, UEFI/PE, kernel, and
// explicit `-DTHETA_NO_RED_ZONE` builds have 0 bytes of stack red zone.
#if THETA_ARCH_X86_64 && !defined(_WIN32) && !defined(_WIN64) &&         \
    !defined(__CYGWIN__) && !defined(__MS_ABI__) && !defined(__EFI__) && \
    !defined(__PE__) && !defined(__KERNEL__) && !defined(THETA_NO_RED_ZONE)
#define THETA_HAS_SYSV_RED_ZONE 1
#else
#define THETA_HAS_SYSV_RED_ZONE 0
#endif

// Sanitizer detection (Clang `__has_feature` + GCC/Clang `__SANITIZE_*__`)
#if defined(__SANITIZE_THREAD__)
#define THETA_TSAN_ENABLED 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define THETA_TSAN_ENABLED 1
#else
#define THETA_TSAN_ENABLED 0
#endif
#else
#define THETA_TSAN_ENABLED 0
#endif

#if defined(__SANITIZE_ADDRESS__)
#define THETA_ASAN_ENABLED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define THETA_ASAN_ENABLED 1
#else
#define THETA_ASAN_ENABLED 0
#endif
#else
#define THETA_ASAN_ENABLED 0
#endif

#if defined(__SANITIZE_HWADDRESS__)
#define THETA_HWASAN_ENABLED 1
#elif defined(__has_feature)
#if __has_feature(hwaddress_sanitizer)
#define THETA_HWASAN_ENABLED 1
#else
#define THETA_HWASAN_ENABLED 0
#endif
#else
#define THETA_HWASAN_ENABLED 0
#endif

#if defined(__SANITIZE_MEMORY__)
#define THETA_MSAN_ENABLED 1
#elif defined(__has_feature)
#if __has_feature(memory_sanitizer)
#define THETA_MSAN_ENABLED 1
#else
#define THETA_MSAN_ENABLED 0
#endif
#else
#define THETA_MSAN_ENABLED 0
#endif

#if defined(__SANITIZE_UNDEFINED__)
#define THETA_UBSAN_ENABLED 1
#elif defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer)
#define THETA_UBSAN_ENABLED 1
#else
#define THETA_UBSAN_ENABLED 0
#endif
#else
#define THETA_UBSAN_ENABLED 0
#endif

#if THETA_TSAN_ENABLED || THETA_ASAN_ENABLED || THETA_HWASAN_ENABLED || \
    THETA_MSAN_ENABLED || THETA_UBSAN_ENABLED
#define THETA_SANITIZER_ENABLED 1
#else
#define THETA_SANITIZER_ENABLED 0
#endif

// x86-64 SIMD & ISA feature macros
#if THETA_ARCH_X86_64 && (defined(__SSE2__) || defined(_M_X64))
#define THETA_SIMD_SSE2 1
#else
#define THETA_SIMD_SSE2 0
#endif

#if THETA_ARCH_X86_64 && defined(__SSSE3__)
#define THETA_SIMD_SSSE3 1
#else
#define THETA_SIMD_SSSE3 0
#endif

#if THETA_ARCH_X86_64 && defined(__SSE4_1__)
#define THETA_SIMD_SSE4_1 1
#else
#define THETA_SIMD_SSE4_1 0
#endif

#if THETA_ARCH_X86_64 && defined(__SSE4_2__)
#define THETA_SIMD_SSE4_2 1
#else
#define THETA_SIMD_SSE4_2 0
#endif

#if THETA_ARCH_X86_64 && defined(__POPCNT__)
#define THETA_ARCH_X86_POPCNT 1
#else
#define THETA_ARCH_X86_POPCNT 0
#endif

#if THETA_ARCH_X86_64 && defined(__PCLMUL__)
#define THETA_ARCH_X86_PCLMUL 1
#else
#define THETA_ARCH_X86_PCLMUL 0
#endif

#if THETA_ARCH_X86_64 && defined(__LZCNT__)
#define THETA_ARCH_X86_LZCNT 1
#else
#define THETA_ARCH_X86_LZCNT 0
#endif

#if THETA_ARCH_X86_64 && defined(__BMI__)
#define THETA_ARCH_X86_BMI 1
#else
#define THETA_ARCH_X86_BMI 0
#endif

#if THETA_ARCH_X86_64 && defined(__BMI2__)
#define THETA_ARCH_X86_BMI2 1
#else
#define THETA_ARCH_X86_BMI2 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX__)
#define THETA_SIMD_AVX 1
#else
#define THETA_SIMD_AVX 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX2__)
#define THETA_SIMD_AVX2 1
#else
#define THETA_SIMD_AVX2 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512F__)
#define THETA_SIMD_AVX512F 1
#else
#define THETA_SIMD_AVX512F 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512BW__)
#define THETA_SIMD_AVX512BW 1
#else
#define THETA_SIMD_AVX512BW 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512VL__)
#define THETA_SIMD_AVX512VL 1
#else
#define THETA_SIMD_AVX512VL 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512DQ__)
#define THETA_SIMD_AVX512DQ 1
#else
#define THETA_SIMD_AVX512DQ 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512VBMI__)
#define THETA_SIMD_AVX512VBMI 1
#else
#define THETA_SIMD_AVX512VBMI 0
#endif

#if THETA_ARCH_X86_64 && defined(__AVX512VBMI2__)
#define THETA_SIMD_AVX512VBMI2 1
#else
#define THETA_SIMD_AVX512VBMI2 0
#endif

#if THETA_ARCH_X86_64 && defined(__VPCLMULQDQ__)
#define THETA_ARCH_X86_VPCLMULQDQ 1
#else
#define THETA_ARCH_X86_VPCLMULQDQ 0
#endif

// AArch64 SIMD & ISA feature macros
#if THETA_ARCH_AARCH64 && (defined(__ARM_NEON) || defined(_M_ARM64))
#define THETA_SIMD_NEON 1
#else
#define THETA_SIMD_NEON 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_ATOMICS)
#define THETA_ARM_HAS_LSE 1
#else
#define THETA_ARM_HAS_LSE 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_QRCPC)
#define THETA_ARM_HAS_RCPC 1
#else
#define THETA_ARM_HAS_RCPC 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_CRC32)
#define THETA_ARM_HAS_CRC32 1
#else
#define THETA_ARM_HAS_CRC32 0
#endif

#if THETA_ARCH_AARCH64 && \
    (defined(__ARM_FEATURE_CRYPTO) || defined(__ARM_FEATURE_AES))
#define THETA_ARM_HAS_PMULL 1
#else
#define THETA_ARM_HAS_PMULL 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_SHA3)
#define THETA_ARM_HAS_SHA3 1
#else
#define THETA_ARM_HAS_SHA3 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_SVE)
#define THETA_SIMD_SVE 1
#else
#define THETA_SIMD_SVE 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_SVE2)
#define THETA_SIMD_SVE2 1
#else
#define THETA_SIMD_SVE2 0
#endif

#if THETA_ARCH_AARCH64 && defined(__ARM_FEATURE_SVE2_BITPERM)
#define THETA_SIMD_SVE2_BITPERM 1
#else
#define THETA_SIMD_SVE2_BITPERM 0
#endif

// Microarchitectural vendor & tuning hints:
// Clang/GCC define `__tune_znver*__` for BOTH `-march=znver*` (default tune)
// AND `-march=x86-64-v* -mtune=znver*`, while omitting `__tune_znver*__` if
// an explicit non-AMD `-mtune=` override was requested.
#if defined(THETA_X86_VENDOR_AMD)
#if THETA_ARCH_X86_64 && (THETA_X86_VENDOR_AMD != 0)
#define THETA_ARCH_X86_AMD 1
#else
#define THETA_ARCH_X86_AMD 0
#endif
#elif THETA_ARCH_X86_64 &&                                   \
    (defined(__tune_znver1__) || defined(__tune_znver2__) || \
     defined(__tune_znver3__) || defined(__tune_znver4__) || \
     defined(__tune_znver5__) || defined(__tune_znver6__))
#define THETA_ARCH_X86_AMD 1
#else
#define THETA_ARCH_X86_AMD 0
#endif

#if defined(THETA_AVX512_DOUBLE_PUMPED)
#if THETA_ARCH_X86_64 && (THETA_AVX512_DOUBLE_PUMPED != 0)
#define THETA_ARCH_AVX512_DOUBLE_PUMPED 1
#else
#define THETA_ARCH_AVX512_DOUBLE_PUMPED 0
#endif
#elif THETA_ARCH_X86_64 && defined(__tune_znver4__)
#define THETA_ARCH_AVX512_DOUBLE_PUMPED 1
#else
#define THETA_ARCH_AVX512_DOUBLE_PUMPED 0
#endif

// True ONLY on Intel cores with hardware Fast Short REP MOVSB (`FSRM`).
// Note: Clang 23's `X86TargetInfo` does not predefine `__FSRM__` (unlike GCC),
// whereas every Intel microarchitecture with hardware `FSRM` (Sunny Cove /
// Ice Lake+, Alder Lake / Gracemont+, Sapphire Rapids+, Sierra Forest+, Arrow
// Lake+) enables `GFNI + VAES + VPCLMULQDQ`, while pre-Ice-Lake Intel AVX-512
// (`skylake-avx512`, `cascadelake`, `cooperlake`, `knl`, `x86-64-v4`) does not,
// and `!THETA_ARCH_X86_AMD` excludes AMD Zen 3/4/5 microcoded short `rep
// movsb`.
#if defined(THETA_FAST_FSRM)
#if THETA_ARCH_X86_64 && (THETA_FAST_FSRM != 0)
#define THETA_HAS_FAST_FSRM 1
#else
#define THETA_HAS_FAST_FSRM 0
#endif
#elif THETA_ARCH_X86_64 && !THETA_ARCH_X86_AMD && \
    (defined(__FSRM__) ||                         \
     (defined(__GFNI__) && defined(__VAES__) && defined(__VPCLMULQDQ__)))
#define THETA_HAS_FAST_FSRM 1
#else
#define THETA_HAS_FAST_FSRM 0
#endif

#if THETA_HAS_SYSV_RED_ZONE && !THETA_TSAN_ENABLED && !THETA_MSAN_ENABLED && \
    !THETA_HWASAN_ENABLED
#define THETA_HAS_RED_ZONE_STLF_PAUSE 1
#else
#define THETA_HAS_RED_ZONE_STLF_PAUSE 0
#endif

#if THETA_ARCH_X86_64 && THETA_SIMD_AVX512VL
#define THETA_HAS_EVEX_HIGH_REGS 1
#else
#define THETA_HAS_EVEX_HIGH_REGS 0
#endif

// Canonical workspace tier compile-time capability macros (`0`/`1`)
#define THETA_TIER_PORTABLE 1

#if THETA_HAS_LINUX_RSEQ && !THETA_TSAN_ENABLED
#define THETA_TIER_LINUX_RSEQ 1
#else
#define THETA_TIER_LINUX_RSEQ 0
#endif

#if THETA_ARCH_X86_64 && THETA_SIMD_SSE2
#define THETA_TIER_X86_64 1
#else
#define THETA_TIER_X86_64 0
#endif

#if THETA_TIER_X86_64 && THETA_SIMD_SSSE3 && THETA_SIMD_SSE4_1 && \
    THETA_SIMD_SSE4_2 && THETA_ARCH_X86_POPCNT && THETA_ARCH_X86_PCLMUL
#define THETA_TIER_SSE42 1
#else
#define THETA_TIER_SSE42 0
#endif

#if THETA_TIER_SSE42 && THETA_SIMD_AVX && THETA_SIMD_AVX2 && \
    THETA_ARCH_X86_BMI && THETA_ARCH_X86_BMI2 && THETA_ARCH_X86_LZCNT
#define THETA_TIER_AVX2 1
#else
#define THETA_TIER_AVX2 0
#endif

#if THETA_TIER_AVX2 && THETA_SIMD_AVX512F && THETA_SIMD_AVX512BW &&        \
    THETA_SIMD_AVX512VL && THETA_SIMD_AVX512DQ && THETA_SIMD_AVX512VBMI && \
    THETA_SIMD_AVX512VBMI2 && THETA_ARCH_X86_VPCLMULQDQ
#define THETA_TIER_AVX512 1
#else
#define THETA_TIER_AVX512 0
#endif

#if THETA_ARCH_AARCH64 && THETA_SIMD_NEON
#define THETA_TIER_AARCH64 1
#else
#define THETA_TIER_AARCH64 0
#endif

#if THETA_TIER_AARCH64 && THETA_SIMD_SVE && THETA_SIMD_SVE2 && \
    THETA_ARM_HAS_SHA3
#define THETA_TIER_SVE2 1
#else
#define THETA_TIER_SVE2 0
#endif

// Multi-versioning target attribute support
// clang-format off
// Single-source baseline feature lists. The fragments below are composed per
// compiler and stringized via `#__VA_ARGS__`, so they contain ZERO whitespace:
// no space after commas and continuation lines start at column 0 (stringizing
// would otherwise emit `", "`, which Clang's `target(...)` attribute rejects
// with `-Wignored-attributes`). Single-token per-compiler deltas are spelled
// inline at their composition site so no macro replacement list is a bare
// `no-xyz` expression (`bugprone-macro-parentheses`).
#define THETA_DETAIL_STR_IMPL(...) #__VA_ARGS__
#define THETA_DETAIL_STR(...) THETA_DETAIL_STR_IMPL(__VA_ARGS__)
#define THETA_DETAIL_DO_PRAGMA_IMPL(...) _Pragma(#__VA_ARGS__)
#define THETA_DETAIL_DO_PRAGMA(...) THETA_DETAIL_DO_PRAGMA_IMPL(__VA_ARGS__)

// Shared by every C++23-capable Clang (17+) and GCC (11+) branch; restricted
// strictly to long-standing LLVM <= 12 / GCC <= 11 feature names.
#define THETA_DETAIL_X86_BASE_CORE \
no-sse3,no-ssse3,no-sse4.1,no-sse4.2,no-sse4a,no-crc32,no-pclmul,no-aes,\
no-vaes,no-vpclmulqdq,no-gfni,no-sha,no-kl,no-widekl,no-amx-tile,no-amx-int8,\
no-amx-bf16,no-avx,no-avx2,no-avx512f,no-fma,no-fma4,no-xop,\
no-f16c,no-shstk,no-rdrnd,no-rdseed,no-prfchw,no-rdpid,no-waitpkg,\
no-clflushopt,no-clwb,no-cldemote,no-movdiri,no-movdir64b,no-enqcmd,\
no-serialize,no-tsxldtrk,no-uintr,no-bmi,no-bmi2,no-lzcnt,no-popcnt,no-tbm,\
no-xsave,no-movbe,no-adx,no-cx16,no-sahf,no-fsgsbase,no-xsaveopt,no-xsavec,\
no-xsaves,no-rtm,no-pku,no-lwp,no-mwaitx,no-clzero,no-wbnoinvd,no-ptwrite

// Shared additions for Clang 19+ and GCC 15+:
#define THETA_DETAIL_X86_BASE_EXT19 \
no-sha512,no-sm3,no-sm4,no-amx-fp16,no-amx-complex,no-avx512cd,no-avx512dq,\
no-avx512bw,no-avx512vl,no-avx512ifma,no-avx512vbmi,no-avx512vbmi2,\
no-avx512vnni,no-avx512bitalg,no-avx512vpopcntdq,no-avx512bf16,\
no-avx512vp2intersect,no-avx512fp16,no-avxvnni,no-avxvnniint8,no-avxvnniint16,\
no-avxifma,no-avxneconvert,no-cmpccxadd,no-raoint,no-usermsr,no-prefetchi,\
no-hreset,no-sgx,no-pconfig

// Shared Diamond Rapids / MOVRS additions for Clang 21+ and GCC 15+:
#define THETA_DETAIL_X86_BASE_EXT21 \
no-amx-fp8,no-amx-movrs,no-amx-avx512,no-movrs

// Shared unsuffixed AVX10 / APX umbrella additions for Clang 22+ and GCC 15+:
#define THETA_DETAIL_X86_BASE_MODERN_COMMON \
THETA_DETAIL_X86_BASE_EXT19,THETA_DETAIL_X86_BASE_EXT21,\
no-avx10.1,no-avx10.2,no-apxf

// Per-compiler deltas:
#define THETA_DETAIL_X86_CLANG19_DELTA \
no-invpcid,no-rdpru,no-egpr,no-ndd,no-ccmp,no-nf,no-cf,no-zu,no-push2pop2,no-ppx
#define THETA_DETAIL_X86_CLANG21_AVX10_AMX \
no-avx10.1-256,no-avx10.1-512,no-avx10.2-256,no-avx10.2-512,\
no-amx-tf32,no-amx-transpose
#define THETA_DETAIL_X86_CLANG22_DELTA \
THETA_DETAIL_X86_CLANG19_DELTA,no-jmpabs,no-avx512bmm
#define THETA_DETAIL_X86_GCC_BASE_DELTA no-abm,no-hle,no-3dnow,no-3dnowa
#define THETA_DETAIL_X86_GCC15_PLUS_DELTA no-amx-tf32,no-mwait

#define THETA_DETAIL_X86_CLANG_PUSH(...) THETA_DETAIL_DO_PRAGMA(clang attribute push(__attribute__((target(THETA_DETAIL_STR(arch=x86-64,__VA_ARGS__)))), apply_to = function))
#define THETA_DETAIL_X86_GCC_PUSH(...) _Pragma("GCC push_options") THETA_DETAIL_DO_PRAGMA(GCC target(THETA_DETAIL_STR(arch=x86-64,__VA_ARGS__)))

// Toolchain target-attribute exceptions documented for exhaustiveness gates:
// - Clang 23 lists `avx5124fmaps` and `avx5124vnniw` in `X86TargetParser.def`
//   as deprecated Knights Mill aliases, rejects `no-avx5124fmaps` /
//   `no-avx5124vnniw` in `__attribute__((target(...)))`, and ignores them as
//   backend codegen toggles. Clang 21 uses `-256`/`-512` AVX10 target-attr
//   tokens plus `no-movrs`, while Clang 19 uses `no-avx10.1-256,no-avx10.1-512`
//   (preventing `+avx512f` / `+avx10.1-*` feature-combination conflicts);
//   Clang < 19 predates AVX10/MOVRS and uses the legacy core list.
// - GCC 15/16 reject `no-rdpru` in `#pragma GCC target(...)` (reset via
//   `arch=x86-64`), while accepting `no-amx-tf32,no-mwait` (and GCC 15-only
//   `no-amx-transpose`, which GCC 16 removed after Intel dropped AMX-TRANSPOSE).
//   Inside `THETA_PUSH_X86_BASELINE_TARGET`, `THETA_BASELINE_HOT_INLINE` uses
//   `always_inline` on GCC (bypassing `ix86_can_inline_p`'s `arch`/`tune`
//   equality check while preserving subset-ISA compatibility) and `inline` on
//   Clang (avoiding Clang's `arch=x86-64` `always_inline` `cmov` diagnostic).
#if THETA_ARCH_X86_64 && defined(__clang__)
#if __clang_major__ >= 22
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_CLANG_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_BASE_MODERN_COMMON,THETA_DETAIL_X86_CLANG22_DELTA)
#elif __clang_major__ == 21
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_CLANG_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_BASE_EXT19,THETA_DETAIL_X86_BASE_EXT21,THETA_DETAIL_X86_CLANG19_DELTA,THETA_DETAIL_X86_CLANG21_AVX10_AMX)
#elif __clang_major__ >= 19
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_CLANG_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_BASE_EXT19,THETA_DETAIL_X86_CLANG19_DELTA,no-avx10.1-256,no-avx10.1-512)
#else
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_CLANG_PUSH(THETA_DETAIL_X86_BASE_CORE,no-invpcid)
#endif
#define THETA_POP_X86_BASELINE_TARGET _Pragma("clang attribute pop")
#elif THETA_ARCH_X86_64 && defined(__GNUC__)
#if __GNUC__ >= 16
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_GCC_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_BASE_MODERN_COMMON,THETA_DETAIL_X86_GCC_BASE_DELTA,THETA_DETAIL_X86_GCC15_PLUS_DELTA)
#elif __GNUC__ == 15
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_GCC_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_BASE_MODERN_COMMON,THETA_DETAIL_X86_GCC_BASE_DELTA,THETA_DETAIL_X86_GCC15_PLUS_DELTA,no-amx-transpose)
#else
#define THETA_PUSH_X86_BASELINE_TARGET THETA_DETAIL_X86_GCC_PUSH(THETA_DETAIL_X86_BASE_CORE,THETA_DETAIL_X86_GCC_BASE_DELTA)
#endif
#define THETA_POP_X86_BASELINE_TARGET _Pragma("GCC pop_options")
#else
#define THETA_PUSH_X86_BASELINE_TARGET
#define THETA_POP_X86_BASELINE_TARGET
#endif
// clang-format on

#if THETA_ARCH_X86_64 && (defined(__clang__) || defined(__GNUC__))
#define THETA_CAN_MULTIVERSION_X86_64 1
#define THETA_TARGET_X86_64 [[gnu::target("sse2")]]
#define THETA_TARGET_SSE42 [[gnu::target("sse4.2,pclmul,popcnt,ssse3,sse4.1")]]
#define THETA_TARGET_AVX2 \
  [[gnu::target("avx2,bmi,bmi2,lzcnt,pclmul,popcnt,sse4.2")]]
#define THETA_TARGET_AVX512                                                   \
  [[gnu::target(                                                              \
      "avx512f,avx512bw,avx512vl,avx512dq,avx512vbmi,avx512vbmi2,vpclmulqdq," \
      "avx2,bmi,bmi2,lzcnt,pclmul,popcnt")]]
#else
#define THETA_CAN_MULTIVERSION_X86_64 0
#define THETA_TARGET_X86_64
#define THETA_TARGET_SSE42
#define THETA_TARGET_AVX2
#define THETA_TARGET_AVX512
#endif

#if THETA_ARCH_AARCH64 && (defined(__clang__) || defined(__GNUC__))
#define THETA_CAN_MULTIVERSION_AARCH64 1
#define THETA_TARGET_AARCH64 [[gnu::target("+simd")]]
#define THETA_TARGET_SVE2 [[gnu::target("+sve+sve2+sha3")]]
#else
#define THETA_CAN_MULTIVERSION_AARCH64 0
#define THETA_TARGET_AARCH64
#define THETA_TARGET_SVE2
#endif

// Shared compiler codegen & loop-control attributes:
// - `THETA_FORCE_INLINE` bundles `inline` (`always_inline` requires inline
//   visibility at every call site and triggers `-Wattributes` without it).
// - `THETA_NOINLINE`, `THETA_ALIGNED_NOINLINE`, and `THETA_COLD_NOINLINE` are
//   pure linkage-neutral attributes (zero implicit `inline` keyword) so they
//   work uniformly on out-of-line `src/*.cpp` definitions, class methods,
//   lambdas, and `inline` header functions without eliding `.cpp` symbols.
#ifndef THETA_FORCE_INLINE
#if defined(__clang__) || defined(__GNUC__)
#define THETA_FORCE_INLINE __attribute__((always_inline)) inline
#else
#define THETA_FORCE_INLINE inline
#endif
#endif

#ifndef THETA_NOINLINE
#if defined(__clang__) || defined(__GNUC__)
#define THETA_NOINLINE __attribute__((noinline))
#else
#define THETA_NOINLINE
#endif
#endif

#ifndef THETA_ALIGNED_NOINLINE
#if defined(__clang__) || defined(__GNUC__)
#define THETA_ALIGNED_NOINLINE __attribute__((noinline, aligned(64)))
#else
#define THETA_ALIGNED_NOINLINE
#endif
#endif

#ifndef THETA_COLD_NOINLINE
#if defined(__clang__) || defined(__GNUC__)
#define THETA_COLD_NOINLINE __attribute__((noinline, cold))
#else
#define THETA_COLD_NOINLINE
#endif
#endif

#ifndef THETA_MUSTTAIL
#if defined(__has_cpp_attribute)
#if defined(__clang__) && __has_cpp_attribute(clang::musttail)
#define THETA_MUSTTAIL [[clang::musttail]]
#elif defined(__GNUC__) && __has_cpp_attribute(gnu::musttail)
#define THETA_MUSTTAIL [[gnu::musttail]]
#else
#define THETA_MUSTTAIL
#endif
#else
#define THETA_MUSTTAIL
#endif
#endif

#ifndef THETA_DISABLE_UNROLL
#if defined(__clang__)
#define THETA_DISABLE_UNROLL _Pragma("clang loop unroll(disable)")
#define THETA_SCALAR_LOOP \
  _Pragma("clang loop vectorize(disable) unroll(disable)")
#elif defined(__GNUC__)
#define THETA_DISABLE_UNROLL _Pragma("GCC unroll 0")
#define THETA_SCALAR_LOOP _Pragma("GCC novector") _Pragma("GCC unroll 0")
#else
#define THETA_DISABLE_UNROLL
#define THETA_SCALAR_LOOP
#endif
#endif

// Per-TU inline-namespace token helpers so compile-time capability constants
// and `SelectCompileTimeTier` preserve external linkage (`[basic.link]` — zero
// TU-local exposure) while placing TUs with distinct target flags into
// disjoint inline namespaces (`[basic.def.odr]` / `[temp.over.link]`).
#define THETA_DETAIL_CAT2_IMPL(a, b) a##b
#define THETA_DETAIL_CAT2(a, b) THETA_DETAIL_CAT2_IMPL(a, b)
#define THETA_PORTABLE_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_PORTABLE)
#define THETA_LINUX_RSEQ_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_LINUX_RSEQ)
#define THETA_X86_64_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_X86_64)
#define THETA_SSE42_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_SSE42)
#define THETA_AVX2_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_AVX2)
#define THETA_AVX512_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_AVX512)
#define THETA_AARCH64_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_AARCH64)
#define THETA_SVE2_CT_NS THETA_DETAIL_CAT2(ct_, THETA_TIER_SVE2)
#define THETA_DETAIL_TIER_CFG_IMPL(p, r, x, s4, a2, a5, arm, sv2) \
  ct_##p##r##x##s4##a2##a5##arm##sv2
#define THETA_DETAIL_TIER_CFG_NS(p, r, x, s4, a2, a5, arm, sv2) \
  THETA_DETAIL_TIER_CFG_IMPL(p, r, x, s4, a2, a5, arm, sv2)
#define THETA_ARCH_CT_NS                                               \
  THETA_DETAIL_TIER_CFG_NS(THETA_TIER_PORTABLE, THETA_TIER_LINUX_RSEQ, \
                           THETA_TIER_X86_64, THETA_TIER_SSE42,        \
                           THETA_TIER_AVX2, THETA_TIER_AVX512,         \
                           THETA_TIER_AARCH64, THETA_TIER_SVE2)

#define THETA_DETAIL_TRAITS_NS_IMPL(                                           \
    srz, tsan, asan, hwasan, msan, ubsan, s2, ss3, s41, s42, pop, pcl, lz, b1, \
    b2, avx, a2, f, bw, vl, dq, vb1, vb2, vp, neon, lse, rcpc, crc, pm, sha3,  \
    sve, sve2, bp, rz, evex, amd, dp, fsrm)                                    \
  traits_##srz##tsan##asan##hwasan##msan##ubsan##s2##ss3##s41##s42##pop##pcl##lz##b1##b2##avx##a2##f##bw##vl##dq##vb1##vb2##vp##neon##lse##rcpc##crc##pm##sha3##sve##sve2##bp##rz##evex##amd##dp##fsrm
#define THETA_DETAIL_TRAITS_NS(srz, tsan, asan, hwasan, msan, ubsan, s2, ss3,  \
                               s41, s42, pop, pcl, lz, b1, b2, avx, a2, f, bw, \
                               vl, dq, vb1, vb2, vp, neon, lse, rcpc, crc, pm, \
                               sha3, sve, sve2, bp, rz, evex, amd, dp, fsrm)   \
  THETA_DETAIL_TRAITS_NS_IMPL(srz, tsan, asan, hwasan, msan, ubsan, s2, ss3,   \
                              s41, s42, pop, pcl, lz, b1, b2, avx, a2, f, bw,  \
                              vl, dq, vb1, vb2, vp, neon, lse, rcpc, crc, pm,  \
                              sha3, sve, sve2, bp, rz, evex, amd, dp, fsrm)
#define THETA_ARCH_TRAITS_CT_NS                                                \
  THETA_DETAIL_TRAITS_NS(                                                      \
      THETA_HAS_SYSV_RED_ZONE, THETA_TSAN_ENABLED, THETA_ASAN_ENABLED,         \
      THETA_HWASAN_ENABLED, THETA_MSAN_ENABLED, THETA_UBSAN_ENABLED,           \
      THETA_SIMD_SSE2, THETA_SIMD_SSSE3, THETA_SIMD_SSE4_1, THETA_SIMD_SSE4_2, \
      THETA_ARCH_X86_POPCNT, THETA_ARCH_X86_PCLMUL, THETA_ARCH_X86_LZCNT,      \
      THETA_ARCH_X86_BMI, THETA_ARCH_X86_BMI2, THETA_SIMD_AVX,                 \
      THETA_SIMD_AVX2, THETA_SIMD_AVX512F, THETA_SIMD_AVX512BW,                \
      THETA_SIMD_AVX512VL, THETA_SIMD_AVX512DQ, THETA_SIMD_AVX512VBMI,         \
      THETA_SIMD_AVX512VBMI2, THETA_ARCH_X86_VPCLMULQDQ, THETA_SIMD_NEON,      \
      THETA_ARM_HAS_LSE, THETA_ARM_HAS_RCPC, THETA_ARM_HAS_CRC32,              \
      THETA_ARM_HAS_PMULL, THETA_ARM_HAS_SHA3, THETA_SIMD_SVE,                 \
      THETA_SIMD_SVE2, THETA_SIMD_SVE2_BITPERM, THETA_HAS_RED_ZONE_STLF_PAUSE, \
      THETA_HAS_EVEX_HIGH_REGS, THETA_ARCH_X86_AMD,                            \
      THETA_ARCH_AVX512_DOUBLE_PUMPED, THETA_HAS_FAST_FSRM)

// ============================================================================
// Layer 2: `theta::arch` Compile-Time Capability & Behavioral Traits
// ============================================================================
namespace theta::arch {

inline constexpr bool kIsX86_64 = (THETA_ARCH_X86_64 != 0);
inline constexpr bool kIsAarch64 = (THETA_ARCH_AARCH64 != 0);
inline constexpr bool kIsLinux = (THETA_OS_LINUX != 0);
inline constexpr bool kHasLinuxRseq = (THETA_HAS_LINUX_RSEQ != 0);

// Preserved at 64B on Linux x86-64/AArch64 for ABI layout stability across
// `alignas(kCacheLineBytes)` public structs.
inline constexpr detail::ArchSize kCacheLineBytes = 64U;

inline namespace THETA_ARCH_TRAITS_CT_NS {

inline constexpr bool kHasSysvRedZone = (THETA_HAS_SYSV_RED_ZONE != 0);

inline constexpr bool kTsanEnabled = (THETA_TSAN_ENABLED != 0);
inline constexpr bool kAsanEnabled = (THETA_ASAN_ENABLED != 0);
inline constexpr bool kHwasanEnabled = (THETA_HWASAN_ENABLED != 0);
inline constexpr bool kMsanEnabled = (THETA_MSAN_ENABLED != 0);
inline constexpr bool kUbsanEnabled = (THETA_UBSAN_ENABLED != 0);
inline constexpr bool kAnySanitizerEnabled = (THETA_SANITIZER_ENABLED != 0);
inline constexpr bool kAddressOrMemorySanitizerEnabled =
    kAsanEnabled || kHwasanEnabled || kMsanEnabled;

inline constexpr bool kHasSse2 = (THETA_SIMD_SSE2 != 0);
inline constexpr bool kHasSsse3 = (THETA_SIMD_SSSE3 != 0);
inline constexpr bool kHasSse41 = (THETA_SIMD_SSE4_1 != 0);
inline constexpr bool kHasSse42 = (THETA_SIMD_SSE4_2 != 0);
inline constexpr bool kHasPopcnt = (THETA_ARCH_X86_POPCNT != 0);
inline constexpr bool kHasPclmul = (THETA_ARCH_X86_PCLMUL != 0);
inline constexpr bool kHasLzcnt = (THETA_ARCH_X86_LZCNT != 0);
inline constexpr bool kHasBmi = (THETA_ARCH_X86_BMI != 0);
inline constexpr bool kHasBmi2 = (THETA_ARCH_X86_BMI2 != 0);
inline constexpr bool kHasAvx = (THETA_SIMD_AVX != 0);
inline constexpr bool kHasAvx2 = (THETA_SIMD_AVX2 != 0);
inline constexpr bool kHasAvx512F = (THETA_SIMD_AVX512F != 0);
inline constexpr bool kHasAvx512Bw = (THETA_SIMD_AVX512BW != 0);
inline constexpr bool kHasAvx512Vl = (THETA_SIMD_AVX512VL != 0);
inline constexpr bool kHasAvx512Dq = (THETA_SIMD_AVX512DQ != 0);
inline constexpr bool kHasAvx512Vbmi = (THETA_SIMD_AVX512VBMI != 0);
inline constexpr bool kHasAvx512Vbmi2 = (THETA_SIMD_AVX512VBMI2 != 0);
inline constexpr bool kHasVpclmulqdq = (THETA_ARCH_X86_VPCLMULQDQ != 0);

inline constexpr bool kHasNeon = (THETA_SIMD_NEON != 0);
inline constexpr bool kHasArmLse = (THETA_ARM_HAS_LSE != 0);
inline constexpr bool kHasArmRcpc = (THETA_ARM_HAS_RCPC != 0);
inline constexpr bool kHasArmCrc32 = (THETA_ARM_HAS_CRC32 != 0);
inline constexpr bool kHasArmPmull = (THETA_ARM_HAS_PMULL != 0);
inline constexpr bool kHasArmSha3 = (THETA_ARM_HAS_SHA3 != 0);
inline constexpr bool kHasArmEor3 = kHasArmSha3;
inline constexpr bool kHasSve = (THETA_SIMD_SVE != 0);
inline constexpr bool kHasSve2 = (THETA_SIMD_SVE2 != 0);
inline constexpr bool kHasSve2Bitperm = (THETA_SIMD_SVE2_BITPERM != 0);

// Behavioral microarchitecture traits (strictly derived from Layer-1 macros)
inline constexpr bool kHasRedZoneStlfPause =
    (THETA_HAS_RED_ZONE_STLF_PAUSE != 0);
inline constexpr bool kHasEvexHighRegs = (THETA_HAS_EVEX_HIGH_REGS != 0);
inline constexpr bool kX86VendorAmd = (THETA_ARCH_X86_AMD != 0);
inline constexpr bool kAvx512DoublePumped =
    (THETA_ARCH_AVX512_DOUBLE_PUMPED != 0);
inline constexpr bool kHasFastFsrm = (THETA_HAS_FAST_FSRM != 0);

}  // namespace THETA_ARCH_TRAITS_CT_NS

// Canonical workspace backend tiers (`CONVENTIONS.md` §1)
enum class Tier : detail::ArchU8 {
  kPortable = 0,
  kLinuxRseq = 1,
  kX86_64 = 2,
  kSse42 = 3,
  kAvx2 = 4,
  kAvx512 = 5,
  kAarch64 = 6,
  kSve2 = 7,
};

[[nodiscard]] constexpr const char* tier_name(Tier tier) noexcept {
  switch (tier) {
    case Tier::kPortable:
      return "portable";
    case Tier::kLinuxRseq:
      return "linux_rseq";
    case Tier::kX86_64:
      return "x86_64";
    case Tier::kSse42:
      return "sse42";
    case Tier::kAvx2:
      return "avx2";
    case Tier::kAvx512:
      return "avx512";
    case Tier::kAarch64:
      return "aarch64";
    case Tier::kSve2:
      return "sve2";
  }
  return "unknown";
}

#ifndef THETA_BASELINE_HOT_INLINE
#if defined(__clang__)
#define THETA_BASELINE_HOT_INLINE inline
#else
#define THETA_BASELINE_HOT_INLINE THETA_FORCE_INLINE
#endif
#endif

// Zero-header-bloat polite SMT / spin-loop pipeline yield hint (`pause` on
// x86-64, low-latency `yield` on AArch64).
THETA_PUSH_X86_BASELINE_TARGET
THETA_BASELINE_HOT_INLINE void cpu_relax() noexcept {
#if THETA_ARCH_X86_64
  __builtin_ia32_pause();
#elif THETA_ARCH_AARCH64
  __builtin_arm_yield();
#else
  __atomic_signal_fence(__ATOMIC_SEQ_CST);
#endif
}
THETA_POP_X86_BASELINE_TARGET

}  // namespace theta::arch
