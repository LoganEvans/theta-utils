// FILENAME: include/theta/arch/detail/runtime_caps.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <theta/arch/detail/defs.hpp>

#if !(defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 0))
#include <atomic>
#include <cstdint>
#endif

#if THETA_HAS_LINUX_RSEQ
#include <sys/rseq.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#if __has_include(<linux/membarrier.h>)
#include <linux/membarrier.h>
#endif
#endif

#if THETA_OS_LINUX && THETA_ARCH_AARCH64 && __has_include(<sys/auxv.h>)
#include <sys/auxv.h>

#include <cerrno>
#endif

#if THETA_ARCH_X86_64 && defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

// Ensure pre-dispatch CPUID / XCR0 / rseq runtime probes (`init_runtime_caps`,
// `probe_arch_runtime_caps`, `runtime_caps`) emit pure baseline x86-64 SSE2
// instructions even when their prevailing `linkonce_odr` COMDAT is emitted from
// an `-mavx2` / `-march=x86-64-v3` translation unit.
THETA_PUSH_X86_BASELINE_TARGET

namespace theta::arch {

// Pure register/auxv snapshot types for deterministic cross-platform unit
// testing of CPUID + XCR0 and Linux AArch64 HWCAP/HWCAP2 decoding.
struct CpuidRegs {
  detail::ArchU32 eax = 0;
  detail::ArchU32 ebx = 0;
  detail::ArchU32 ecx = 0;
  detail::ArchU32 edx = 0;
};

struct X86CpuSnapshot {
  CpuidRegs leaf0{};
  CpuidRegs leaf1{};
  CpuidRegs leaf7_0{};
  CpuidRegs ext_leaf0{};
  CpuidRegs ext_leaf1{};
  detail::ArchU64 xcr0 = 0;
};

struct ArmHwcapSnapshot {
  detail::ArchU64 hwcap = 0;
  detail::ArchU64 hwcap2 = 0;
};

// Documented Linux AArch64 UAPI `AT_HWCAP` & `AT_HWCAP2` bit positions
// (`arch/arm64/include/uapi/asm/hwcap.h`), independent of sysroot header age.
inline constexpr detail::ArchU64 kArmHwcapFp = 1ULL << 0U;
inline constexpr detail::ArchU64 kArmHwcapAsimd = 1ULL << 1U;
inline constexpr detail::ArchU64 kArmHwcapPmull = 1ULL << 4U;
inline constexpr detail::ArchU64 kArmHwcapCrc32 = 1ULL << 7U;
inline constexpr detail::ArchU64 kArmHwcapAtomics = 1ULL << 8U;
// Linux emulates EL0 `MRS ID_AA64*_EL1`. Dispatch uses HWCAP/HWCAP2 only.
inline constexpr detail::ArchU64 kArmHwcapCpuid = 1ULL << 11U;
inline constexpr detail::ArchU64 kArmHwcapLrcpc = 1ULL << 15U;
inline constexpr detail::ArchU64 kArmHwcapSha3 = 1ULL << 17U;
inline constexpr detail::ArchU64 kArmHwcapSve = 1ULL << 22U;

inline constexpr detail::ArchU64 kArmHwcap2Sve2 = 1ULL << 1U;
inline constexpr detail::ArchU64 kArmHwcap2SveBitperm = 1ULL << 4U;

// Documented Linux `enum membarrier_cmd` bit positions
// (`include/uapi/linux/membarrier.h`).
inline constexpr int kLinuxMembarrierCmdQuery = 0;
inline constexpr detail::ArchU64 kLinuxMembarrierPrivateExpeditedMask =
    (1ULL << 3U) | (1ULL << 4U) | (1ULL << 7U) | (1ULL << 8U);

namespace detail {

inline constexpr ArchU64 kCapTierPortable =
    1ULL << static_cast<ArchU8>(Tier::kPortable);
inline constexpr ArchU64 kCapTierLinuxRseq =
    1ULL << static_cast<ArchU8>(Tier::kLinuxRseq);
inline constexpr ArchU64 kCapTierX86_64 = 1ULL
                                          << static_cast<ArchU8>(Tier::kX86_64);
inline constexpr ArchU64 kCapTierSse42 = 1ULL
                                         << static_cast<ArchU8>(Tier::kSse42);
inline constexpr ArchU64 kCapTierAvx2 = 1ULL
                                        << static_cast<ArchU8>(Tier::kAvx2);
inline constexpr ArchU64 kCapTierAvx512 = 1ULL
                                          << static_cast<ArchU8>(Tier::kAvx512);
inline constexpr ArchU64 kCapTierAarch64 =
    1ULL << static_cast<ArchU8>(Tier::kAarch64);
inline constexpr ArchU64 kCapTierSve2 = 1ULL
                                        << static_cast<ArchU8>(Tier::kSve2);

inline constexpr ArchU64 kCapSse2 = 1ULL << 8U;
inline constexpr ArchU64 kCapSsse3 = 1ULL << 9U;
inline constexpr ArchU64 kCapSse41 = 1ULL << 10U;
inline constexpr ArchU64 kCapSse42 = 1ULL << 11U;
inline constexpr ArchU64 kCapPopcnt = 1ULL << 12U;
inline constexpr ArchU64 kCapPclmul = 1ULL << 13U;
inline constexpr ArchU64 kCapLzcnt = 1ULL << 14U;
inline constexpr ArchU64 kCapBmi = 1ULL << 15U;
inline constexpr ArchU64 kCapBmi2 = 1ULL << 16U;
inline constexpr ArchU64 kCapAvx = 1ULL << 17U;
inline constexpr ArchU64 kCapAvx2 = 1ULL << 18U;
inline constexpr ArchU64 kCapAvx512F = 1ULL << 19U;
inline constexpr ArchU64 kCapAvx512Bw = 1ULL << 20U;
inline constexpr ArchU64 kCapAvx512Vl = 1ULL << 21U;
inline constexpr ArchU64 kCapAvx512Dq = 1ULL << 22U;
inline constexpr ArchU64 kCapAvx512Vbmi = 1ULL << 23U;
inline constexpr ArchU64 kCapAvx512Vbmi2 = 1ULL << 24U;
inline constexpr ArchU64 kCapVpclmulqdq = 1ULL << 25U;
inline constexpr ArchU64 kCapFastFsrm = 1ULL << 26U;
inline constexpr ArchU64 kCapX86Amd = 1ULL << 27U;

inline constexpr ArchU64 kCapNeon = 1ULL << 28U;
inline constexpr ArchU64 kCapArmLse = 1ULL << 29U;
inline constexpr ArchU64 kCapArmRcpc = 1ULL << 30U;
inline constexpr ArchU64 kCapArmCrc32 = 1ULL << 31U;
inline constexpr ArchU64 kCapArmPmull = 1ULL << 32U;
inline constexpr ArchU64 kCapArmSha3 = 1ULL << 33U;
inline constexpr ArchU64 kCapSve = 1ULL << 34U;
inline constexpr ArchU64 kCapSve2 = 1ULL << 35U;
inline constexpr ArchU64 kCapSve2Bitperm = 1ULL << 36U;

inline constexpr ArchU64 kCapInitializedBit = 1ULL << 63U;

}  // namespace detail

class RuntimeCaps {
 public:
  constexpr RuntimeCaps() noexcept = default;
  explicit constexpr RuntimeCaps(detail::ArchU64 bits) noexcept
      : bits_(bits & ~detail::kCapInitializedBit) {}

  [[nodiscard]] constexpr detail::ArchU64 raw_bits() const noexcept {
    return bits_;
  }

  [[nodiscard]] constexpr bool operator==(
      const RuntimeCaps& other) const noexcept = default;

  [[nodiscard]] constexpr bool supports(Tier tier) const noexcept {
    const auto idx = static_cast<detail::ArchU8>(tier);
    return (idx < 8U) && ((bits_ & (1ULL << idx)) != 0ULL);
  }

  [[nodiscard]] constexpr bool has_linux_rseq() const noexcept {
    return (bits_ & detail::kCapTierLinuxRseq) != 0ULL;
  }

  [[nodiscard]] constexpr bool has_sse2() const noexcept {
    return (bits_ & detail::kCapSse2) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_ssse3() const noexcept {
    return (bits_ & detail::kCapSsse3) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_sse41() const noexcept {
    return (bits_ & detail::kCapSse41) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_sse42() const noexcept {
    return (bits_ & detail::kCapSse42) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_popcnt() const noexcept {
    return (bits_ & detail::kCapPopcnt) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_pclmul() const noexcept {
    return (bits_ & detail::kCapPclmul) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_lzcnt() const noexcept {
    return (bits_ & detail::kCapLzcnt) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_bmi() const noexcept {
    return (bits_ & detail::kCapBmi) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_bmi2() const noexcept {
    return (bits_ & detail::kCapBmi2) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx() const noexcept {
    return (bits_ & detail::kCapAvx) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx2() const noexcept {
    return (bits_ & detail::kCapAvx2) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512f() const noexcept {
    return (bits_ & detail::kCapAvx512F) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512bw() const noexcept {
    return (bits_ & detail::kCapAvx512Bw) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512vl() const noexcept {
    return (bits_ & detail::kCapAvx512Vl) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512dq() const noexcept {
    return (bits_ & detail::kCapAvx512Dq) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512vbmi() const noexcept {
    return (bits_ & detail::kCapAvx512Vbmi) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_avx512vbmi2() const noexcept {
    return (bits_ & detail::kCapAvx512Vbmi2) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_vpclmulqdq() const noexcept {
    return (bits_ & detail::kCapVpclmulqdq) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_fast_fsrm() const noexcept {
    return (bits_ & detail::kCapFastFsrm) != 0ULL;
  }
  [[nodiscard]] constexpr bool is_x86_amd() const noexcept {
    return (bits_ & detail::kCapX86Amd) != 0ULL;
  }

  [[nodiscard]] constexpr bool has_neon() const noexcept {
    return (bits_ & detail::kCapNeon) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_lse() const noexcept {
    return (bits_ & detail::kCapArmLse) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_rcpc() const noexcept {
    return (bits_ & detail::kCapArmRcpc) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_crc32() const noexcept {
    return (bits_ & detail::kCapArmCrc32) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_pmull() const noexcept {
    return (bits_ & detail::kCapArmPmull) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_sha3() const noexcept {
    return (bits_ & detail::kCapArmSha3) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_arm_eor3() const noexcept {
    return has_arm_sha3();
  }
  [[nodiscard]] constexpr bool has_sve() const noexcept {
    return (bits_ & detail::kCapSve) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_sve2() const noexcept {
    return (bits_ & detail::kCapSve2) != 0ULL;
  }
  [[nodiscard]] constexpr bool has_sve2_bitperm() const noexcept {
    return (bits_ & detail::kCapSve2Bitperm) != 0ULL;
  }

 private:
  detail::ArchU64 bits_ = detail::kCapTierPortable;
};

// Pure `constexpr` x86-64 CPUID + XCR0 decoder enforcing leaf bounds and OS
// save-state (`XCR0`) prerequisites to prevent `#UD` (`SIGILL`) on guests/VMs
// with disabled YMM/ZMM context switching.
[[nodiscard]] constexpr RuntimeCaps decode_x86_caps(
    const X86CpuSnapshot& snap) noexcept {
  detail::ArchU64 bits = detail::kCapTierPortable;

  const detail::ArchU32 max_basic = snap.leaf0.eax;
  // "AuthenticAMD": EBX="Auth" (0x68747541), EDX="enti" (0x69746E65),
  // ECX="cAMD" (0x444D4163).
  const bool is_amd = (snap.leaf0.ebx == 0x68747541U) &&
                      (snap.leaf0.edx == 0x69746E65U) &&
                      (snap.leaf0.ecx == 0x444D4163U);
  if (is_amd) {
    bits |= detail::kCapX86Amd;
  }

  if (max_basic < 1U) {
    return RuntimeCaps{bits};
  }

  const bool sse2 = ((snap.leaf1.edx >> 26U) & 1U) != 0U;
  const bool pclmul = ((snap.leaf1.ecx >> 1U) & 1U) != 0U;
  const bool ssse3 = ((snap.leaf1.ecx >> 9U) & 1U) != 0U;
  const bool sse41 = ((snap.leaf1.ecx >> 19U) & 1U) != 0U;
  const bool sse42 = ((snap.leaf1.ecx >> 20U) & 1U) != 0U;
  const bool popcnt = ((snap.leaf1.ecx >> 23U) & 1U) != 0U;
  const bool osxsave = ((snap.leaf1.ecx >> 27U) & 1U) != 0U;
  const bool cpu_avx = ((snap.leaf1.ecx >> 28U) & 1U) != 0U;

  if (sse2) {
    bits |= detail::kCapSse2 | detail::kCapTierX86_64;
  }
  if (ssse3) {
    bits |= detail::kCapSsse3;
  }
  if (sse41) {
    bits |= detail::kCapSse41;
  }
  if (sse42) {
    bits |= detail::kCapSse42;
  }
  if (popcnt) {
    bits |= detail::kCapPopcnt;
  }
  if (pclmul) {
    bits |= detail::kCapPclmul;
  }

  const bool tier_sse42 = sse2 && ssse3 && sse41 && sse42 && popcnt && pclmul;
  if (tier_sse42) {
    bits |= detail::kCapTierSse42;
  }

  // Extended leaf 0x80000001 ECX[5]: LZCNT (`ABM`)
  const bool lzcnt = (snap.ext_leaf0.eax >= 0x80000001U) &&
                     (((snap.ext_leaf1.ecx >> 5U) & 1U) != 0U);
  if (lzcnt) {
    bits |= detail::kCapLzcnt;
  }

  // OS XCR0 bit 1 (XMM) + bit 2 (YMM) == 0x6; bits 5..7 (opmask + ZMM) == 0xE6.
  const bool xmm_ymm_state_ok = osxsave && ((snap.xcr0 & 0x6ULL) == 0x6ULL);
  const bool zmm_state_ok = osxsave && ((snap.xcr0 & 0xE6ULL) == 0xE6ULL);
  const bool avx_usable = cpu_avx && xmm_ymm_state_ok;
  if (avx_usable) {
    bits |= detail::kCapAvx;
  }

  if (max_basic >= 7U) {
    const bool bmi1 = ((snap.leaf7_0.ebx >> 3U) & 1U) != 0U;
    const bool cpu_avx2 = ((snap.leaf7_0.ebx >> 5U) & 1U) != 0U;
    const bool bmi2 = ((snap.leaf7_0.ebx >> 8U) & 1U) != 0U;
    const bool fsrm_hw = ((snap.leaf7_0.edx >> 4U) & 1U) != 0U;

    if (bmi1) {
      bits |= detail::kCapBmi;
    }
    if (bmi2) {
      bits |= detail::kCapBmi2;
    }
    if (fsrm_hw && !is_amd) {
      bits |= detail::kCapFastFsrm;
    }

    const bool avx2_usable = avx_usable && cpu_avx2;
    if (avx2_usable) {
      bits |= detail::kCapAvx2;
    }

    const bool cpu_vpclmulqdq = ((snap.leaf7_0.ecx >> 10U) & 1U) != 0U;
    if (avx_usable && cpu_vpclmulqdq) {
      bits |= detail::kCapVpclmulqdq;
    }

    const bool tier_avx2 = tier_sse42 && avx2_usable && bmi1 && bmi2 && lzcnt;
    if (tier_avx2) {
      bits |= detail::kCapTierAvx2;
    }

    if (avx_usable && zmm_state_ok) {
      const bool avx512f = ((snap.leaf7_0.ebx >> 16U) & 1U) != 0U;
      const bool avx512dq = ((snap.leaf7_0.ebx >> 17U) & 1U) != 0U;
      const bool avx512bw = ((snap.leaf7_0.ebx >> 30U) & 1U) != 0U;
      const bool avx512vl = ((snap.leaf7_0.ebx >> 31U) & 1U) != 0U;
      const bool avx512vbmi = ((snap.leaf7_0.ecx >> 1U) & 1U) != 0U;
      const bool avx512vbmi2 = ((snap.leaf7_0.ecx >> 6U) & 1U) != 0U;

      if (avx512f) {
        bits |= detail::kCapAvx512F;
        if (avx512bw) {
          bits |= detail::kCapAvx512Bw;
        }
        if (avx512vl) {
          bits |= detail::kCapAvx512Vl;
        }
        if (avx512dq) {
          bits |= detail::kCapAvx512Dq;
        }
        if (avx512vbmi) {
          bits |= detail::kCapAvx512Vbmi;
        }
        if (avx512vbmi2) {
          bits |= detail::kCapAvx512Vbmi2;
        }
      }

      if (tier_avx2 && avx512f && avx512bw && avx512vl && avx512dq &&
          avx512vbmi && avx512vbmi2 && cpu_vpclmulqdq) {
        bits |= detail::kCapTierAvx512;
      }
    }
  }

  return RuntimeCaps{bits};
}

// Pure `constexpr` Linux AArch64 `AT_HWCAP` / `AT_HWCAP2` decoder.
[[nodiscard]] constexpr RuntimeCaps decode_arm_caps(
    const ArmHwcapSnapshot& snap) noexcept {
  detail::ArchU64 bits = detail::kCapTierPortable;

  const bool asimd = (snap.hwcap & kArmHwcapAsimd) != 0ULL;
  const bool pmull = (snap.hwcap & kArmHwcapPmull) != 0ULL;
  const bool crc32 = (snap.hwcap & kArmHwcapCrc32) != 0ULL;
  const bool lse = (snap.hwcap & kArmHwcapAtomics) != 0ULL;
  const bool rcpc = (snap.hwcap & kArmHwcapLrcpc) != 0ULL;
  const bool sha3 = (snap.hwcap & kArmHwcapSha3) != 0ULL;
  const bool sve = (snap.hwcap & kArmHwcapSve) != 0ULL;
  const bool sve2 = sve && ((snap.hwcap2 & kArmHwcap2Sve2) != 0ULL);
  const bool sve2_bitperm =
      sve2 && ((snap.hwcap2 & kArmHwcap2SveBitperm) != 0ULL);

  if (asimd) {
    bits |= detail::kCapNeon | detail::kCapTierAarch64;
  }
  if (lse) {
    bits |= detail::kCapArmLse;
  }
  if (rcpc) {
    bits |= detail::kCapArmRcpc;
  }
  if (crc32) {
    bits |= detail::kCapArmCrc32;
  }
  if (pmull) {
    bits |= detail::kCapArmPmull;
  }
  if (sha3) {
    bits |= detail::kCapArmSha3;
  }
  if (sve) {
    bits |= detail::kCapSve;
  }
  if (sve2) {
    bits |= detail::kCapSve2;
  }
  if (sve2_bitperm) {
    bits |= detail::kCapSve2Bitperm;
  }
  if (asimd && sve && sve2 && sha3) {
    bits |= detail::kCapTierSve2;
  }

  return RuntimeCaps{bits};
}

namespace detail {

[[nodiscard]] constexpr bool decode_linux_rseq_caps_impl(
    ArchU32 rseq_size, ArchI64 membarrier_query_mask, bool tsan_enabled,
    bool has_compile_time_rseq) noexcept {
  if (tsan_enabled || !has_compile_time_rseq) {
    return false;
  }
  if (rseq_size == 0U || membarrier_query_mask < 0) {
    return false;
  }
  const auto mask_u64 = static_cast<ArchU64>(membarrier_query_mask);
  return (mask_u64 & kLinuxMembarrierPrivateExpeditedMask) ==
         kLinuxMembarrierPrivateExpeditedMask;
}

}  // namespace detail

inline namespace THETA_ARCH_TRAITS_CT_NS {

// Pure `constexpr` Linux `linux_rseq` eligibility check: requires compile-time
// `<sys/rseq.h>`, TSan disabled, active glibc TLS `rseq` area (`rseq_size >
// 0`), and kernel support for private-expedited (+ rseq) `SYS_membarrier`.
[[nodiscard]] constexpr bool decode_linux_rseq_caps(
    detail::ArchU32 rseq_size, detail::ArchI64 membarrier_query_mask,
    bool tsan_enabled = kTsanEnabled,
    bool has_compile_time_rseq = kHasLinuxRseq) noexcept {
  return detail::decode_linux_rseq_caps_impl(
      rseq_size, membarrier_query_mask, tsan_enabled, has_compile_time_rseq);
}

}  // namespace THETA_ARCH_TRAITS_CT_NS

namespace detail {

// Use compiler `__atomic_*` builtins under Clang/GCC rather than libstdc++
// `std::atomic` (`__attribute__((__always_inline__))`), which inherits the
// enclosing TU's `-mavx2` target features when `<atomic>` is included prior to
// `runtime_caps.hpp` and triggers `always_inline` target-feature mismatches.
struct RuntimeCapsCacheCell {
#if defined(__clang__) || defined(__GNUC__)
  ArchU64 v{0ULL};

  [[nodiscard]] inline ArchU64 load_relaxed() const noexcept {
    return __atomic_load_n(&v, __ATOMIC_RELAXED);
  }

  inline void store_relaxed(ArchU64 x) noexcept {
    __atomic_store_n(&v, x, __ATOMIC_RELAXED);
  }
#else
  std::atomic<ArchU64> v{0ULL};

  [[nodiscard]] inline ArchU64 load_relaxed() const noexcept {
    return v.load(std::memory_order_relaxed);
  }

  inline void store_relaxed(ArchU64 x) noexcept {
    v.store(x, std::memory_order_relaxed);
  }
#endif
};

inline constinit RuntimeCapsCacheCell g_runtime_caps_cache{};

// Non-Linux AArch64 fallback (e.g. Darwin / freestanding without Linux
// `getauxval`): report only the mandatory ARMv8.0-A architectural FP+ASIMD
// baseline so `probe_arch_runtime_caps()` stays 100% TU-flag-invariant across
// mixed `-march=armv8-a` and `-march=armv9-a+sha3` translation units and never
// claims SVE2 on an ARMv8 host.
[[nodiscard]] constexpr RuntimeCaps fallback_non_linux_arm_caps() noexcept {
  return decode_arm_caps({kArmHwcapFp | kArmHwcapAsimd, 0ULL});
}

#if THETA_ARCH_X86_64
inline CpuidRegs query_cpuid(ArchU32 leaf, ArchU32 subleaf = 0U) noexcept {
  CpuidRegs r{};
#if defined(__clang__) || defined(__GNUC__)
  // WHY ASM: (b) Query x86-64 `cpuid` directly without pulling `<cpuid.h>`'s
  // unprefixed global `bit_*` / `signature_*` macros into every consumer TU.
  asm("cpuid"
      : "=a"(r.eax), "=b"(r.ebx), "=c"(r.ecx), "=d"(r.edx)
      : "a"(leaf), "c"(subleaf));
#elif defined(_MSC_VER)
  int regs[4] = {0, 0, 0, 0};
  __cpuidex(regs, static_cast<int>(leaf), static_cast<int>(subleaf));
  r.eax = static_cast<ArchU32>(regs[0]);
  r.ebx = static_cast<ArchU32>(regs[1]);
  r.ecx = static_cast<ArchU32>(regs[2]);
  r.edx = static_cast<ArchU32>(regs[3]);
#endif
  return r;
}

inline ArchU64 query_xcr0() noexcept {
#if defined(__clang__) || defined(__GNUC__)
  ArchU32 lo = 0U;  // NOLINT(misc-const-correctness)
  ArchU32 hi = 0U;  // NOLINT(misc-const-correctness)
  // WHY ASM: (b) Read `XCR0` via `xgetbv(0)` on baseline `-march=x86-64` builds
  // without requiring `-mxsave` or pulling `<immintrin.h>` into
  // `<theta/arch.hpp>`.
  asm("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0U));
  return (static_cast<ArchU64>(hi) << 32U) | lo;
#elif defined(_MSC_VER)
  return _xgetbv(0U);
#else
  return 0ULL;
#endif
}

[[nodiscard]] inline RuntimeCaps probe_arch_runtime_caps() noexcept {
  X86CpuSnapshot snap{};
  snap.leaf0 = query_cpuid(0U);
  if (snap.leaf0.eax >= 1U) {
    snap.leaf1 = query_cpuid(1U);
    if (((snap.leaf1.ecx >> 27U) & 1U) != 0U) {
      snap.xcr0 = query_xcr0();
    }
  }
  if (snap.leaf0.eax >= 7U) {
    snap.leaf7_0 = query_cpuid(7U, 0U);
  }
  snap.ext_leaf0 = query_cpuid(0x80000000U);
  if (snap.ext_leaf0.eax >= 0x80000001U) {
    snap.ext_leaf1 = query_cpuid(0x80000001U);
  }
  return decode_x86_caps(snap);
}
#elif THETA_ARCH_AARCH64
[[nodiscard]] inline RuntimeCaps probe_arch_runtime_caps() noexcept {
#if THETA_OS_LINUX && __has_include(<sys/auxv.h>) && \
    !(defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 0))
  const int saved_errno = errno;
#if defined(AT_HWCAP)
  constexpr unsigned long kAtHwcap = AT_HWCAP;
#else
  constexpr unsigned long kAtHwcap = 16UL;
#endif
#if defined(AT_HWCAP2)
  constexpr unsigned long kAtHwcap2 = AT_HWCAP2;
#else
  constexpr unsigned long kAtHwcap2 = 26UL;
#endif
  ArmHwcapSnapshot snap{};
  snap.hwcap = static_cast<ArchU64>(::getauxval(kAtHwcap));
  snap.hwcap2 = static_cast<ArchU64>(::getauxval(kAtHwcap2));
  errno = saved_errno;
  return decode_arm_caps(snap);
#else
  return fallback_non_linux_arm_caps();
#endif
}
#else
[[nodiscard]] inline RuntimeCaps probe_arch_runtime_caps() noexcept {
  return RuntimeCaps{kCapTierPortable};
}
#endif

#if THETA_HAS_LINUX_RSEQ && (defined(__clang__) || defined(__GNUC__)) && \
    defined(__ELF__)
extern "C"
    __attribute__((weak)) void theta_tsan_init_probe() __asm__("__tsan_init");
#endif

[[nodiscard]] inline bool probe_linux_rseq_runtime() noexcept {
#if THETA_HAS_LINUX_RSEQ && defined(SYS_membarrier) && \
    !(defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 0))
#if (defined(__clang__) || defined(__GNUC__)) && defined(__ELF__)
  if (reinterpret_cast<ArchUintptr>(&theta_tsan_init_probe) != 0U) {
    return false;
  }
#endif
  const ArchU32 rseq_sz = __rseq_size;
  if (rseq_sz == 0U) {
    return false;
  }
  const int saved_errno = errno;
  const auto mask = static_cast<ArchI64>(
      ::syscall(SYS_membarrier, kLinuxMembarrierCmdQuery, 0, 0));
  errno = saved_errno;
  return decode_linux_rseq_caps_impl(rseq_sz, mask, /*tsan_enabled=*/false,
                                     /*has_compile_time_rseq=*/true);
#else
  return false;
#endif
}

[[nodiscard]] inline THETA_COLD_NOINLINE ArchU64 init_runtime_caps() noexcept {
  ArchU64 bits = probe_arch_runtime_caps().raw_bits();
  if (probe_linux_rseq_runtime()) {
    bits |= kCapTierLinuxRseq;
  }
  const ArchU64 cached = bits | kCapInitializedBit;
  g_runtime_caps_cache.store_relaxed(cached);
  return cached;
}

}  // namespace detail

[[nodiscard]] THETA_BASELINE_HOT_INLINE RuntimeCaps runtime_caps() noexcept {
  detail::ArchU64 cached = detail::g_runtime_caps_cache.load_relaxed();
  if (cached == 0ULL) [[unlikely]] {
    cached = detail::init_runtime_caps();
  }
  return RuntimeCaps{cached};
}

}  // namespace theta::arch

THETA_POP_X86_BASELINE_TARGET
