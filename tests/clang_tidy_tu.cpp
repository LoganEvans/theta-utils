// FILENAME: tests/clang_tidy_tu.cpp
// Copyright (c) 2026 Logan Evans
// SPDX-License-Identifier: MIT

#include <theta/arch.hpp>
#include <theta/arch/detail/defs.hpp>
#include <theta/arch/detail/runtime_caps.hpp>

#include "clang_tidy_fixture.hpp"

namespace theta::tidy_fixture {
namespace {

[[maybe_unused]] constexpr std::uint64_t verify_fixture() noexcept {
  BoundedCounter counter{kDefaultStripeBytes};
  counter.increment();
  const SlotRecord rec{
      .sequence = counter.load(),
      .payload_bytes = 16U,
      .state = QueueState::kOccupied,
  };
  return rec.sequence + (kTargetsX86_64 ? 1ULL : 0ULL);
}

static_assert(verify_fixture() >= 65ULL);

}  // namespace
}  // namespace theta::tidy_fixture
