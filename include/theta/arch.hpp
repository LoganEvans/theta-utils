// FILENAME: include/theta/arch.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <concepts>
#include <string_view>
#include <theta/arch/detail/defs.hpp>
#include <theta/arch/detail/runtime_caps.hpp>
#include <type_traits>

THETA_PUSH_X86_BASELINE_TARGET

namespace theta::arch {

namespace detail {

[[nodiscard]] constexpr std::string_view tier_target_attr(Tier tier) noexcept {
  switch (tier) {
    case Tier::kPortable:
    case Tier::kLinuxRseq:
      return "";
    case Tier::kX86_64:
      return (THETA_CAN_MULTIVERSION_X86_64 != 0) ? "sse2" : "";
    case Tier::kSse42:
      return (THETA_CAN_MULTIVERSION_X86_64 != 0)
                 ? "sse4.2,pclmul,popcnt,ssse3,sse4.1"
                 : "";
    case Tier::kAvx2:
      return (THETA_CAN_MULTIVERSION_X86_64 != 0)
                 ? "avx2,bmi,bmi2,lzcnt,pclmul,popcnt,sse4.2"
                 : "";
    case Tier::kAvx512:
      return (THETA_CAN_MULTIVERSION_X86_64 != 0)
                 ? "avx512f,avx512bw,avx512vl,avx512dq,avx512vbmi,avx512vbmi2,"
                   "vpclmulqdq,avx2,bmi,bmi2,lzcnt,pclmul,popcnt"
                 : "";
    case Tier::kAarch64:
      return (THETA_CAN_MULTIVERSION_AARCH64 != 0) ? "+simd" : "";
    case Tier::kSve2:
      return (THETA_CAN_MULTIVERSION_AARCH64 != 0) ? "+sve+sve2+sha3" : "";
  }
  return "";
}

template <Tier kTierVal, bool kRuntimeProbeOk, bool kMultiversionOk>
struct TierDescriptor {
  static constexpr Tier kTier = kTierVal;
  static constexpr std::string_view kName = tier_name(kTierVal);
  static constexpr std::string_view kTargetAttr = tier_target_attr(kTierVal);
  static constexpr bool kCanMultiversion = kMultiversionOk;

  [[nodiscard]] static constexpr bool can_multiversion() noexcept {
    return kCanMultiversion;
  }

  [[nodiscard]] static THETA_BASELINE_HOT_INLINE bool supported() noexcept {
    if constexpr (kTierVal == Tier::kPortable) {
      return true;
    } else if constexpr (!kRuntimeProbeOk) {
      return false;
    } else {
      return runtime_caps().supports(kTierVal);
    }
  }
};

}  // namespace detail

// ============================================================================
// Canonical Workspace Architecture Groupings (`CONVENTIONS.md` §1)
//
// Each grouping is an open sub-namespace under `theta::arch::` so downstream
// libraries can expose explicit per-tier instantiations
// (`theta::arch::portable::*`, `theta::arch::linux_rseq::*`,
// `theta::arch::avx2::*`, etc.) while also querying compile-time,
// multi-versioning, and runtime host+OS support or parameterizing templates
// over `theta::arch::<grouping>::Tag`.
// ============================================================================

namespace portable {
struct Tag : detail::TierDescriptor<Tier::kPortable, true, true> {
  [[nodiscard]] static constexpr bool supported() noexcept { return true; }
};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_PORTABLE_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_PORTABLE != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_PORTABLE_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] constexpr bool supported() noexcept { return true; }
}  // namespace portable

namespace linux_rseq {
// `Tag` is a cross-TU dispatch tag type: its `TierDescriptor` base-class
// template arguments depend solely on TU-invariant `THETA_HAS_LINUX_RSEQ` so
// mixed ordinary + `-fsanitize=thread` LTO builds never violate `-Werror=odr`,
// whereas `linux_rseq::kCanMultiversion` / `can_multiversion()` live inside the
// per-TU `THETA_LINUX_RSEQ_CT_NS` inline namespace (`false` under TSan).
struct Tag
    : detail::TierDescriptor<Tier::kLinuxRseq, (THETA_HAS_LINUX_RSEQ != 0),
                             (THETA_HAS_LINUX_RSEQ != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline namespace THETA_LINUX_RSEQ_CT_NS {
inline constexpr bool kCanMultiversion = (THETA_TIER_LINUX_RSEQ != 0);
inline constexpr bool kCompileTimeSupported = (THETA_TIER_LINUX_RSEQ != 0);
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_LINUX_RSEQ_CT_NS
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace linux_rseq

namespace x86_64 {
struct Tag : detail::TierDescriptor<Tier::kX86_64, (THETA_ARCH_X86_64 != 0),
                                    (THETA_CAN_MULTIVERSION_X86_64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_X86_64_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_X86_64 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_X86_64_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace x86_64

namespace sse42 {
struct Tag : detail::TierDescriptor<Tier::kSse42, (THETA_ARCH_X86_64 != 0),
                                    (THETA_CAN_MULTIVERSION_X86_64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_SSE42_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_SSE42 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_SSE42_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace sse42

namespace avx2 {
struct Tag : detail::TierDescriptor<Tier::kAvx2, (THETA_ARCH_X86_64 != 0),
                                    (THETA_CAN_MULTIVERSION_X86_64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_AVX2_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_AVX2 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_AVX2_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace avx2

namespace avx512 {
struct Tag : detail::TierDescriptor<Tier::kAvx512, (THETA_ARCH_X86_64 != 0),
                                    (THETA_CAN_MULTIVERSION_X86_64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_AVX512_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_AVX512 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_AVX512_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace avx512

namespace aarch64 {
struct Tag : detail::TierDescriptor<Tier::kAarch64, (THETA_ARCH_AARCH64 != 0),
                                    (THETA_CAN_MULTIVERSION_AARCH64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_AARCH64_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_AARCH64 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_AARCH64_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace aarch64

namespace sve2 {
struct Tag : detail::TierDescriptor<Tier::kSve2, (THETA_ARCH_AARCH64 != 0),
                                    (THETA_CAN_MULTIVERSION_AARCH64 != 0)> {};
inline constexpr Tier kTier = Tag::kTier;
inline constexpr std::string_view kName = Tag::kName;
inline constexpr std::string_view kTargetAttr = Tag::kTargetAttr;
inline constexpr bool kCanMultiversion = Tag::kCanMultiversion;
inline namespace THETA_SVE2_CT_NS {
inline constexpr bool kCompileTimeSupported = (THETA_TIER_SVE2 != 0);
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  return kCompileTimeSupported;
}
}  // namespace THETA_SVE2_CT_NS
[[nodiscard]] constexpr bool can_multiversion() noexcept {
  return kCanMultiversion;
}
[[nodiscard]] THETA_BASELINE_HOT_INLINE bool supported() noexcept {
  return Tag::supported();
}
}  // namespace sve2

// ============================================================================
// Enum-Indexed & Policy-Parameterized Tier Queries & Selectors
// ============================================================================

[[nodiscard]] inline bool runtime_supported(Tier tier) noexcept {
  switch (tier) {
    case Tier::kPortable:
      return portable::supported();
    case Tier::kLinuxRseq:
      return linux_rseq::supported();
    case Tier::kX86_64:
      return x86_64::supported();
    case Tier::kSse42:
      return sse42::supported();
    case Tier::kAvx2:
      return avx2::supported();
    case Tier::kAvx512:
      return avx512::supported();
    case Tier::kAarch64:
      return aarch64::supported();
    case Tier::kSve2:
      return sve2::supported();
  }
  return false;
}

template <class T>
concept TierTag = requires {
  { T::kTier } -> std::convertible_to<Tier>;
  { T::kName } -> std::convertible_to<std::string_view>;
  { T::kCanMultiversion } -> std::convertible_to<bool>;
  { T::supported() } noexcept -> std::same_as<bool>;
};

namespace detail {

template <class Tag, bool kSupported>
struct TierCandidate {};

template <class... Candidates>
struct SelectCompileTimeTierImpl;

template <class First, bool kFirstSupported>
struct SelectCompileTimeTierImpl<TierCandidate<First, kFirstSupported>> {
  static_assert(kFirstSupported,
                "At least one fallback tier (e.g. portable::Tag) in "
                "SelectCompileTimeTier must be statically supported");
  using Type = First;
};

template <class First, bool kFirstSupported, class Second,
          bool kSecondSupported, class... Rest>
struct SelectCompileTimeTierImpl<TierCandidate<First, kFirstSupported>,
                                 TierCandidate<Second, kSecondSupported>,
                                 Rest...> {
  using Type = std::conditional_t<
      kFirstSupported, First,
      typename SelectCompileTimeTierImpl<
          TierCandidate<Second, kSecondSupported>, Rest...>::Type>;
};

}  // namespace detail

template <TierTag First, TierTag... Rest>
[[nodiscard]] inline Tier select_runtime_tier() noexcept {
  if (First::supported()) {
    return First::kTier;
  }
  if constexpr (sizeof...(Rest) > 0U) {
    return select_runtime_tier<Rest...>();
  } else {
    return Tier::kPortable;
  }
}

[[nodiscard]] inline Tier best_runtime_concurrency_tier() noexcept {
  return select_runtime_tier<linux_rseq::Tag, portable::Tag>();
}

[[nodiscard]] inline Tier best_runtime_isa_tier() noexcept {
  return select_runtime_tier<avx512::Tag, avx2::Tag, sse42::Tag, x86_64::Tag,
                             sve2::Tag, aarch64::Tag, portable::Tag>();
}

inline namespace THETA_ARCH_CT_NS {

[[nodiscard]] constexpr bool can_multiversion(Tier tier) noexcept {
  switch (tier) {
    case Tier::kPortable:
      return portable::kCanMultiversion;
    case Tier::kLinuxRseq:
      return linux_rseq::kCanMultiversion;
    case Tier::kX86_64:
      return x86_64::kCanMultiversion;
    case Tier::kSse42:
      return sse42::kCanMultiversion;
    case Tier::kAvx2:
      return avx2::kCanMultiversion;
    case Tier::kAvx512:
      return avx512::kCanMultiversion;
    case Tier::kAarch64:
      return aarch64::kCanMultiversion;
    case Tier::kSve2:
      return sve2::kCanMultiversion;
  }
  return false;
}

[[nodiscard]] constexpr bool compile_time_supported(Tier tier) noexcept {
  switch (tier) {
    case Tier::kPortable:
      return portable::kCompileTimeSupported;
    case Tier::kLinuxRseq:
      return linux_rseq::kCompileTimeSupported;
    case Tier::kX86_64:
      return x86_64::kCompileTimeSupported;
    case Tier::kSse42:
      return sse42::kCompileTimeSupported;
    case Tier::kAvx2:
      return avx2::kCompileTimeSupported;
    case Tier::kAvx512:
      return avx512::kCompileTimeSupported;
    case Tier::kAarch64:
      return aarch64::kCompileTimeSupported;
    case Tier::kSve2:
      return sve2::kCompileTimeSupported;
  }
  return false;
}

template <TierTag T>
[[nodiscard]] constexpr bool compile_time_supported() noexcept {
  if constexpr (requires {
                  { T::kCompileTimeSupported } -> std::convertible_to<bool>;
                }) {
    return T::kCompileTimeSupported;
  } else {
    return compile_time_supported(T::kTier);
  }
}

template <TierTag First, TierTag... Rest>
using SelectCompileTimeTier = typename detail::SelectCompileTimeTierImpl<
    detail::TierCandidate<First, compile_time_supported<First>()>,
    detail::TierCandidate<Rest, compile_time_supported<Rest>()>...>::Type;

using BestConcurrencyTag =
    SelectCompileTimeTier<linux_rseq::Tag, portable::Tag>;
inline constexpr Tier kBestConcurrencyTier = BestConcurrencyTag::kTier;

using BestIsaTag =
    SelectCompileTimeTier<avx512::Tag, avx2::Tag, sse42::Tag, x86_64::Tag,
                          sve2::Tag, aarch64::Tag, portable::Tag>;
inline constexpr Tier kBestIsaTier = BestIsaTag::kTier;

}  // namespace THETA_ARCH_CT_NS

}  // namespace theta::arch

THETA_POP_X86_BASELINE_TARGET
