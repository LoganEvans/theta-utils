<!-- FILENAME: README.md -->

# `theta-utils` — Shared `<theta/arch.hpp>` Tiers, Runtime CPU/OS Detection, Nix/CMake Infrastructure & Health Checks

Central zero-runtime-dependency infrastructure repository for the `theta` C++23 suite.

*(Note: C++ scoped debug tracing, `WelfordStats`, Calling Context Trees, and `stacktrace-signal-handlers` live in the standalone `theta-debug-utils` repository under `<theta/debug_utils.hpp>` and `<theta/debug.hpp>`.)*

## Components (`packages.<system>.cmake`, `packages.<system>.default`, & `lib.mkThetaFlake`)

1. **`include/theta/arch.hpp`** (and `include/theta/arch/detail/*.hpp`):
   - **Layer 1 (`0`/`1` `-Wundef`-safe Preprocessor Macros)**: `THETA_ARCH_X86_64`, `THETA_ARCH_AARCH64`, `THETA_OS_LINUX`, `THETA_HAS_LINUX_RSEQ`, `THETA_HAS_SYSV_RED_ZONE`, sanitizer flags (`THETA_TSAN_ENABLED`, `THETA_ASAN_ENABLED`, `THETA_HWASAN_ENABLED`, `THETA_MSAN_ENABLED`, `THETA_UBSAN_ENABLED`), granular x86-64 & AArch64 ISA flags (`THETA_SIMD_*`, `THETA_ARCH_X86_*`, `THETA_ARM_HAS_*`), `THETA_TIER_*`, multi-versioning attributes (`THETA_TARGET_*`), and linkage-neutral codegen attributes (`THETA_NOINLINE`, `THETA_ALIGNED_NOINLINE`, `THETA_COLD_NOINLINE`, plus `THETA_FORCE_INLINE`).
   - **Layer 2 (`namespace theta::arch` Traits & Runtime Capability Detection)**:
     - Compile-time capability & behavioral traits (`kIsX86_64`, `kIsAarch64`, `kCacheLineBytes`, `kHasRedZoneStlfPause`, `kHasEvexHighRegs`, `kX86VendorAmd`, `kAvx512DoublePumped`, `kHasFastFsrm`, `cpu_relax()`).
     - All **8 canonical workspace groupings** (`theta::arch::portable`, `theta::arch::linux_rseq`, `theta::arch::x86_64`, `theta::arch::sse42`, `theta::arch::avx2`, `theta::arch::avx512`, `theta::arch::aarch64`, `theta::arch::sve2`), providing open sub-namespaces, `TierTag` policy descriptors (`<tier>::Tag`), `kCompileTimeSupported`, `kCanMultiversion`, race-free zero-allocation runtime CPU/OS probing (`<tier>::supported()`, `runtime_caps()`, x86-64 `CPUID` + `XCR0` OS state checks, Linux AArch64 `AT_HWCAP`/`AT_HWCAP2`, and Linux `__rseq_size` + `SYS_membarrier` checks), and `SelectCompileTimeTier` / `select_runtime_tier` resolvers.
2. **`cmake/ThetaBuild.cmake`**:
   - `theta_enable_strict_warnings()`: Enables C++23, strict `-Werror` flags, standardized sanitizer options (`THETA_ENABLE_{ASAN,UBSAN,TSAN,MSAN}` with `-fno-sanitize-recover=all`), ThinLTO/CS-PGO options, RAM-aware Ninja `theta_link_pool`, and `compile_commands.json` without leaking global side effects into external `find_package(theta-utils)` consumers.
   - `theta_add_header_check()`: Verifies every header under `include/theta/` compiles standalone and is `#pragma once`-idempotent.
   - `theta_install_package(TARGETS ...)`: Installs headers, libraries, `lib/cmake/<pkg>/<pkg>-config.cmake` (`NAMESPACE theta::`), and `lib/pkgconfig/<pkg>.pc` (honoring `OUTPUT_NAME`, `PC_TARGETS`, `PC_REQUIRES`, `PC_LIBS_PRIVATE`, and automatically excluding `*-preload` `LD_PRELOAD` interposers and non-linkable target types).
3. **`nix/mkThetaFlake.nix` & `nix/devTools.nix`**:
   - Wires `packages.{default,test,benchmark,benchmark-lto,pgo-profdata,benchmark-pgo}`, `devShells.default`, `formatter` (`nix fmt`), and `checks` (`nix flake check`) with shared LLVM 23 / `clang-tools` / `statix` / `deadnix` linters.
4. **`scripts/theta-health-check.sh`** (`theta-health-check`):
   - Runs the 7-stage repository health check: structural `flake.lock` single-`nixpkgs` pin verification, `FILENAME:` banner + header hygiene + `treefmt` linters, `-Werror` Ninja build, mandatory `theta_header_check`, `ctest --no-tests=error`, `ASan+UBSan` & `TSan` sanitizer passes, benchmark smoke runs, and `nix build` + downstream CMake `find_package` & `pkg-config` consumer link verification.
