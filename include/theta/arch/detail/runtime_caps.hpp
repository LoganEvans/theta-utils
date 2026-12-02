// FILENAME: include/theta/arch/detail/runtime_caps.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <atomic>
#include <cstdint>
#include <theta/arch/detail/defs.hpp>

#if THETA_TIER_LINUX_RSEQ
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
#if THETA_ARCH_X86_64 && defined(__clang__)
#pragma clang attribute push( \
    __attribute__((target(THETA_X86_BASELINE_FEATURES))), apply_to = function)
#elif THETA_ARCH_X86_64 && defined(__GNUC__)
#pragma GCC push_options
#pragma GCC target(THETA_X86_BASELINE_FEATURES)
#endif

namespace theta::arch {

// Pure register/auxv snapshot types for deterministic cross-platform unit
// testing of CPUID + XCR0 and Linux AArch64 HWCAP/HWCAP2 decoding.
struct CpuidRegs {
  std::uint32_t eax = 0;
  std::uint32_t ebx = 0;
  std::uint32_t ecx = 0;
  std::uint32_t edx = 0;
};

struct X86CpuSnapshot {
  CpuidRegs leaf0{};
  CpuidRegs leaf1{};
  CpuidRegs leaf7_0{};
  CpuidRegs ext_leaf0{};
  CpuidRegs ext_leaf1{};
  std::uint64_t xcr0 = 0;
};

struct ArmHwcapSnapshot {
  std::uint64_t hwcap = 0;
  std::uint64_t hwcap2 = 0;
};

// Documented Linux AArch64 UAPI `AT_HWCAP` & `AT_HWCAP2` bit positions
// (`arch/arm64/include/uapi/asm/hwcap.h`), independent of sysroot header age.
inline constexpr std::uint64_t kArmHwcapFp = 1ULL << 0U;
inline constexpr std::uint64_t kArmHwcapAsimd = 1ULL << 1U;
inline constexpr std::uint64_t kArmHwcapPmull = 1ULL << 4U;
inline constexpr std::uint64_t kArmHwcapCrc32 = 1ULL << 7U;
inline constexpr std::uint64_t kArmHwcapAtomics = 1ULL << 8U;
// Linux emulates EL0 `MRS ID_AA64*_EL1`. Dispatch uses HWCAP/HWCAP2 only.
inline constexpr std::uint64_t kArmHwcapCpuid = 1ULL << 11U;
inline constexpr std::uint64_t kArmHwcapLrcpc = 1ULL << 15U;
inline constexpr std::uint64_t kArmHwcapSha3 = 1ULL << 17U;
inline constexpr std::uint64_t kArmHwcapSve = 1ULL << 22U;

inline constexpr std::uint64_t kArmHwcap2Sve2 = 1ULL << 1U;
inline constexpr std::uint64_t kArmHwcap2SveBitperm = 1ULL << 4U;

// Documented Linux `enum membarrier_cmd` bit positions
// (`include/uapi/linux/membarrier.h`).
inline constexpr int kLinuxMembarrierCmdQuery = 0;
inline constexpr std::uint64_t kLinuxMembarrierPrivateExpeditedMask =
    (1ULL << 3U) | (1ULL << 4U) | (1ULL << 7U) | (1ULL << 8U);

namespace detail {

inline constexpr std::uint64_t kCapTierPortable =
    1ULL << static_cast<std::uint8_t>(Tier::kPortable);
inline constexpr std::uint64_t kCapTierLinuxRseq =
    1ULL << static_cast<std::uint8_t>(Tier::kLinuxRseq);
inline constexpr std::uint64_t kCapTierX86_64 =
    1ULL << static_cast<std::uint8_t>(Tier::kX86_64);
inline constexpr std::uint64_t kCapTierSse42 =
    1ULL << static_cast<std::uint8_t>(Tier::kSse42);
inline constexpr std::uint64_t kCapTierAvx2 =
    1ULL << static_cast<std::uint8_t>(Tier::kAvx2);
inline constexpr std::uint64_t kCapTierAvx512 =
    1ULL << static_cast<std::uint8_t>(Tier::kAvx512);
inline constexpr std::uint64_t kCapTierAarch64 =
    1ULL << static_cast<std::uint8_t>(Tier::kAarch64);
inline constexpr std::uint64_t kCapTierSve2 =
    1ULL << static_cast<std::uint8_t>(Tier::kSve2);

inline constexpr std::uint64_t kCapSse2 = 1ULL << 8U;
inline constexpr std::uint64_t kCapSsse3 = 1ULL << 9U;
inline constexpr std::uint64_t kCapSse41 = 1ULL << 10U;
inline constexpr std::uint64_t kCapSse42 = 1ULL << 11U;
inline constexpr std::uint64_t kCapPopcnt = 1ULL << 12U;
inline constexpr std::uint64_t kCapPclmul = 1ULL << 13U;
inline constexpr std::uint64_t kCapLzcnt = 1ULL << 14U;
inline constexpr std::uint64_t kCapBmi = 1ULL << 15U;
inline constexpr std::uint64_t kCapBmi2 = 1ULL << 16U;
inline constexpr std::uint64_t kCapAvx = 1ULL << 17U;
inline constexpr std::uint64_t kCapAvx2 = 1ULL << 18U;
inline constexpr std::uint64_t kCapAvx512F = 1ULL << 19U;
inline constexpr std::uint64_t kCapAvx512Bw = 1ULL << 20U;
inline constexpr std::uint64_t kCapAvx512Vl = 1ULL << 21U;
inline constexpr std::uint64_t kCapAvx512Dq = 1ULL << 22U;
inline constexpr std::uint64_t kCapAvx512Vbmi = 1ULL << 23U;
inline constexpr std::uint64_t kCapAvx512Vbmi2 = 1ULL << 24U;
inline constexpr std::uint64_t kCapVpclmulqdq = 1ULL << 25U;
inline constexpr std::uint64_t kCapFastFsrm = 1ULL << 26U;
inline constexpr std::uint64_t kCapX86Amd = 1ULL << 27U;

inline constexpr std::uint64_t kCapNeon = 1ULL << 28U;
inline constexpr std::uint64_t kCapArmLse = 1ULL << 29U;
inline constexpr std::uint64_t kCapArmRcpc = 1ULL << 30U;
inline constexpr std::uint64_t kCapArmCrc32 = 1ULL << 31U;
inline constexpr std::uint64_t kCapArmPmull = 1ULL << 32U;
inline constexpr std::uint64_t kCapArmSha3 = 1ULL << 33U;
inline constexpr std::uint64_t kCapSve = 1ULL << 34U;
inline constexpr std::uint64_t kCapSve2 = 1ULL << 35U;
inline constexpr std::uint64_t kCapSve2Bitperm = 1ULL << 36U;

inline constexpr std::uint64_t kCapInitializedBit = 1ULL << 63U;

}  // namespace detail

class RuntimeCaps {
 public:
  constexpr RuntimeCaps() noexcept = default;
  explicit constexpr RuntimeCaps(std::uint64_t bits) noexcept
      : bits_(bits & ~detail::kCapInitializedBit) {}

  [[nodiscard]] constexpr std::uint64_t raw_bits() const noexcept {
    return bits_;
  }

  [[nodiscard]] constexpr bool operator==(
      const RuntimeCaps& other) const noexcept = default;

  [[nodiscard]] constexpr bool supports(Tier tier) const noexcept {
    const auto idx = static_cast<std::uint8_t>(tier);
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
  std::uint64_t bits_ = detail::kCapTierPortable;
};

// Pure `constexpr` x86-64 CPUID + XCR0 decoder enforcing leaf bounds and OS
// save-state (`XCR0`) prerequisites to prevent `#UD` (`SIGILL`) on guests/VMs
// with disabled YMM/ZMM context switching.
[[nodiscard]] constexpr RuntimeCaps decode_x86_caps(
    const X86CpuSnapshot& snap) noexcept {
  std::uint64_t bits = detail::kCapTierPortable;

  const std::uint32_t max_basic = snap.leaf0.eax;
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
  std::uint64_t bits = detail::kCapTierPortable;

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

// Pure `constexpr` Linux `linux_rseq` eligibility check: requires compile-time
// `<sys/rseq.h>`, TSan disabled, active glibc TLS `rseq` area (`rseq_size >
// 0`), and kernel support for private-expedited (+ rseq) `SYS_membarrier`.
[[nodiscard]] constexpr bool decode_linux_rseq_caps(
    std::uint32_t rseq_size, std::int64_t membarrier_query_mask,
    bool tsan_enabled = kTsanEnabled,
    bool has_compile_time_rseq = kHasLinuxRseq) noexcept {
  if (tsan_enabled || !has_compile_time_rseq) {
    return false;
  }
  if (rseq_size == 0U || membarrier_query_mask < 0) {
    return false;
  }
  const auto mask_u64 = static_cast<std::uint64_t>(membarrier_query_mask);
  return (mask_u64 & kLinuxMembarrierPrivateExpeditedMask) ==
         kLinuxMembarrierPrivateExpeditedMask;
}

namespace detail {

// Use compiler `__atomic_*` builtins under Clang/GCC rather than libstdc++
// `std::atomic` (`__attribute__((__always_inline__))`), which inherits the
// enclosing TU's `-mavx2` target features when `<atomic>` is included prior to
// `runtime_caps.hpp` and triggers `always_inline` target-feature mismatches.
struct RuntimeCapsCacheCell {
#if defined(__clang__) || defined(__GNUC__)
  std::uint64_t v{0ULL};

  [[nodiscard]] THETA_FORCE_INLINE std::uint64_t load(
      std::memory_order) const noexcept {
    return __atomic_load_n(&v, __ATOMIC_RELAXED);
  }

  THETA_FORCE_INLINE void store(std::uint64_t x, std::memory_order) noexcept {
    __atomic_store_n(&v, x, __ATOMIC_RELAXED);
  }
#else
  std::atomic<std::uint64_t> v{0ULL};

  [[nodiscard]] THETA_FORCE_INLINE std::uint64_t load(
      std::memory_order order) const noexcept {
    return v.load(order);
  }

  THETA_FORCE_INLINE void store(std::uint64_t x,
                                std::memory_order order) noexcept {
    v.store(x, order);
  }
#endif
};

inline constinit RuntimeCapsCacheCell g_runtime_caps_cache{};

#if THETA_ARCH_X86_64
THETA_FORCE_INLINE CpuidRegs query_cpuid(std::uint32_t leaf,
                                         std::uint32_t subleaf = 0U) noexcept {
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
  r.eax = static_cast<std::uint32_t>(regs[0]);
  r.ebx = static_cast<std::uint32_t>(regs[1]);
  r.ecx = static_cast<std::uint32_t>(regs[2]);
  r.edx = static_cast<std::uint32_t>(regs[3]);
#endif
  return r;
}

THETA_FORCE_INLINE std::uint64_t query_xcr0() noexcept {
#if defined(__clang__) || defined(__GNUC__)
  std::uint32_t lo = 0U;
  std::uint32_t hi = 0U;
  // WHY ASM: (b) Read `XCR0` via `xgetbv(0)` on baseline `-march=x86-64` builds
  // without requiring `-mxsave` or pulling `<immintrin.h>` into
  // `<theta/arch.hpp>`.
  asm("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0U));
  return (static_cast<std::uint64_t>(hi) << 32U) | lo;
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
#if THETA_OS_LINUX && __has_include(<sys/auxv.h>)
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
  snap.hwcap = static_cast<std::uint64_t>(::getauxval(kAtHwcap));
  snap.hwcap2 = static_cast<std::uint64_t>(::getauxval(kAtHwcap2));
  errno = saved_errno;
  return decode_arm_caps(snap);
#else
  // Non-Linux AArch64 (e.g. Apple Silicon Darwin): derive from static target
  // macros so `aarch64` NEON baseline reports supported without Linux auxv.
  ArmHwcapSnapshot snap{};
  if constexpr (kHasNeon) {
    snap.hwcap |= kArmHwcapAsimd;
  }
  if constexpr (kHasArmLse) {
    snap.hwcap |= kArmHwcapAtomics;
  }
  if constexpr (kHasArmRcpc) {
    snap.hwcap |= kArmHwcapLrcpc;
  }
  if constexpr (kHasArmCrc32) {
    snap.hwcap |= kArmHwcapCrc32;
  }
  if constexpr (kHasArmPmull) {
    snap.hwcap |= kArmHwcapPmull;
  }
  if constexpr (kHasArmSha3) {
    snap.hwcap |= kArmHwcapSha3;
  }
  if constexpr (kHasSve) {
    snap.hwcap |= kArmHwcapSve;
  }
  if constexpr (kHasSve2) {
    snap.hwcap2 |= kArmHwcap2Sve2;
  }
  if constexpr (kHasSve2Bitperm) {
    snap.hwcap2 |= kArmHwcap2SveBitperm;
  }
  return decode_arm_caps(snap);
#endif
}
#else
[[nodiscard]] inline RuntimeCaps probe_arch_runtime_caps() noexcept {
  return RuntimeCaps{kCapTierPortable};
}
#endif

[[nodiscard]] inline bool probe_linux_rseq_runtime() noexcept {
#if THETA_TIER_LINUX_RSEQ && defined(SYS_membarrier)
  const std::uint32_t rseq_sz = __rseq_size;
  if (rseq_sz == 0U) {
    return false;
  }
  const int saved_errno = errno;
  const auto mask = static_cast<std::int64_t>(
      ::syscall(SYS_membarrier, kLinuxMembarrierCmdQuery, 0, 0));
  errno = saved_errno;
  return decode_linux_rseq_caps(rseq_sz, mask, false, true);
#else
  return false;
#endif
}

[[nodiscard]] inline THETA_COLD_NOINLINE std::uint64_t
init_runtime_caps() noexcept {
  std::uint64_t bits = probe_arch_runtime_caps().raw_bits();
  if (probe_linux_rseq_runtime()) {
    bits |= kCapTierLinuxRseq;
  }
  const std::uint64_t cached = bits | kCapInitializedBit;
  g_runtime_caps_cache.store(cached, std::memory_order_relaxed);
  return cached;
}

}  // namespace detail

[[nodiscard]] THETA_FORCE_INLINE RuntimeCaps runtime_caps() noexcept {
  std::uint64_t cached =
      detail::g_runtime_caps_cache.load(std::memory_order_relaxed);
  if (cached == 0ULL) [[unlikely]] {
    cached = detail::init_runtime_caps();
  }
  return RuntimeCaps{cached};
}

}  // namespace theta::arch

#if THETA_ARCH_X86_64 && defined(__clang__)
#pragma clang attribute pop
#elif THETA_ARCH_X86_64 && defined(__GNUC__)
#pragma GCC pop_options
#endif
