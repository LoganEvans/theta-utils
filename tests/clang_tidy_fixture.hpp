// FILENAME: tests/clang_tidy_fixture.hpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <cstdint>
#include <theta/arch.hpp>

namespace theta::tidy_fixture {

inline constexpr std::size_t kDefaultStripeBytes = arch::kCacheLineBytes;
inline constexpr bool kTargetsX86_64 = arch::kIsX86_64;

enum class QueueState : std::uint8_t {
  kEmpty = 0,
  kOccupied = 1,
  kClosedX86_64 = 2,
};

// Public aggregate struct fields must NOT require a trailing underscore.
struct SlotRecord {
  std::uint64_t sequence = 0;
  std::uint32_t payload_bytes = 0;
  QueueState state = QueueState::kEmpty;
};

// STL-compatible snake_case tag/policy structs and aliases must be permitted.
struct portable_backend_tag {};

class BoundedCounter {
 public:
  static constexpr std::uint64_t kMaxLimit = 1024ULL;

  constexpr explicit BoundedCounter(std::uint64_t initial) noexcept
      : value_(initial) {}

  [[nodiscard]] constexpr std::uint64_t load() const noexcept { return value_; }

  constexpr void increment() noexcept {
    const std::uint64_t next_val = value_ + 1ULL;
    if (next_val <= kMaxLimit) {
      value_ = next_val;
    }
  }

 private:
  std::uint64_t value_ = 0;
};

using bounded_counter = BoundedCounter;

}  // namespace theta::tidy_fixture
