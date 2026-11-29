# FILENAME: cmake/ThetaBuild.cmake

include_guard(GLOBAL)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# ------------------------------------------------------------------------------
# Internal: RAM-aware Ninja link pool (`2` on <= 20 GiB hosts, up to `8` on 60+
# GiB cloud builders; honors `-DCMAKE_JOB_POOLS` and clamps >= 1).
# ------------------------------------------------------------------------------
function(_theta_setup_ninja_link_pool)
  # Consume `CMAKE_JOB_POOLS` even on non-Ninja generators if passed on CLI.
  if(DEFINED CMAKE_JOB_POOLS AND NOT "${CMAKE_JOB_POOLS}" STREQUAL "")
    get_property(_theta_existing_pools GLOBAL PROPERTY JOB_POOLS)
    foreach(_pool_spec IN LISTS CMAKE_JOB_POOLS)
      string(REGEX REPLACE "=.*$" "" _pool_name "${_pool_spec}")
      if(NOT _theta_existing_pools MATCHES "(^|;)${_pool_name}=")
        set_property(GLOBAL APPEND PROPERTY JOB_POOLS "${_pool_spec}")
        list(APPEND _theta_existing_pools "${_pool_spec}")
      endif()
    endforeach()
  endif()

  if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
    return()
  endif()

  cmake_host_system_information(RESULT _theta_mem_mib
                                QUERY TOTAL_PHYSICAL_MEMORY)
  if(_theta_mem_mib GREATER 0)
    math(EXPR _theta_default_link_jobs "${_theta_mem_mib} / 7168")
  else()
    set(_theta_default_link_jobs 2)
  endif()
  if(_theta_default_link_jobs LESS 2)
    set(_theta_default_link_jobs 2)
  elseif(_theta_default_link_jobs GREATER 8)
    set(_theta_default_link_jobs 8)
  endif()

  set(THETA_LINK_POOL_JOBS
      "${_theta_default_link_jobs}"
      CACHE
        STRING
        "Maximum concurrent Ninja link jobs to cap ThinLTO/debug memory spikes")

  if(NOT "${THETA_LINK_POOL_JOBS}" MATCHES "^[0-9]+$" OR THETA_LINK_POOL_JOBS
                                                         LESS 1)
    set(_theta_eff_link_jobs 1)
  else()
    set(_theta_eff_link_jobs "${THETA_LINK_POOL_JOBS}")
  endif()

  get_property(_theta_job_pools GLOBAL PROPERTY JOB_POOLS)
  if(NOT _theta_job_pools MATCHES "(^|;)theta_link_pool=")
    set_property(GLOBAL APPEND
                 PROPERTY JOB_POOLS "theta_link_pool=${_theta_eff_link_jobs}")
  endif()
  if(NOT DEFINED CMAKE_JOB_POOL_LINK)
    set(CMAKE_JOB_POOL_LINK
        "theta_link_pool"
        CACHE STRING "Default Ninja job pool for linking")
  endif()
endfunction()

# ------------------------------------------------------------------------------
# Internal: Expose `<theta/arch.hpp>` for `theta-*` builds that `include()`
# `ThetaBuild.cmake` directly without linking `theta::theta-cmake`.
# ------------------------------------------------------------------------------
function(_theta_setup_arch_include_fallback)
  foreach(_theta_arch_candidate
          "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../include"
          "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../../include")
    if(EXISTS "${_theta_arch_candidate}/theta/arch.hpp")
      get_filename_component(_theta_arch_inc "${_theta_arch_candidate}"
                             REALPATH)
      include_directories("${_theta_arch_inc}")
      break()
    endif()
  endforeach()
endfunction()

# ------------------------------------------------------------------------------
# 1. Strict, high-signal compiler warnings + -Werror + CTest + Ninja link pool
# ------------------------------------------------------------------------------
macro(theta_enable_strict_warnings)
  include(CTest)
  _theta_setup_ninja_link_pool()
  _theta_setup_arch_include_fallback()

  if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 23)
  endif()
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

  add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Werror
    -Wthread-safety
    -Wconversion
    -Wsign-conversion
    $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>
    $<$<COMPILE_LANGUAGE:CXX>:-Woverloaded-virtual>
    -Wshadow
    -Wnull-dereference
    -Wdouble-promotion
    -Wformat=2
    -Wimplicit-fallthrough
    -Wundef
    -fzero-call-used-regs=skip
    -fdiagnostics-color=always
    -Wno-unused-command-line-argument)
  add_link_options(-Wno-unused-command-line-argument)

  theta_configure_optimization()
endmacro()

# ------------------------------------------------------------------------------
# 1b. Sanitizers, ThinLTO & 2-Stage Context-Sensitive PGO (IR PGO + CS-PGO)
# ------------------------------------------------------------------------------
macro(theta_configure_optimization)
  option(BUILD_BENCHMARK "Build benchmark targets" OFF)
  option(THETA_ENABLE_ASAN "Enable AddressSanitizer (-fsanitize=address)" OFF)
  option(
    THETA_ENABLE_UBSAN
    "Enable UndefinedBehaviorSanitizer (-fsanitize=undefined -fno-sanitize-recover=all)"
    OFF)
  option(THETA_ENABLE_TSAN "Enable ThreadSanitizer (-fsanitize=thread)" OFF)
  option(THETA_ENABLE_MSAN "Enable MemorySanitizer (-fsanitize=memory)" OFF)

  option(THETA_ENABLE_LTO "Enable Clang ThinLTO for Release builds" OFF)
  option(THETA_PGO_GENERATE
         "Enable Stage-1 LLVM IR PGO instrumentation (-fprofile-generate)" OFF)
  option(THETA_CSPGO_GENERATE
         "Enable Stage-2 LLVM Context-Sensitive PGO (-fcs-profile-generate)"
         OFF)
  set(THETA_PGO_PROFILE
      ""
      CACHE FILEPATH "Path to merged .profdata profile for -fprofile-use")
  set(THETA_PGO_PROFILE_LIST
      ""
      CACHE FILEPATH "Optional Clang -fprofile-list= allowlist file")

  if(THETA_ENABLE_TSAN AND (THETA_ENABLE_ASAN OR THETA_ENABLE_MSAN))
    message(
      FATAL_ERROR
        "THETA_ENABLE_TSAN cannot be combined with THETA_ENABLE_ASAN or THETA_ENABLE_MSAN"
    )
  endif()
  if(THETA_ENABLE_ASAN AND THETA_ENABLE_MSAN)
    message(
      FATAL_ERROR "THETA_ENABLE_ASAN cannot be combined with THETA_ENABLE_MSAN")
  endif()
  if(THETA_PGO_GENERATE AND THETA_CSPGO_GENERATE)
    message(
      FATAL_ERROR
        "THETA_PGO_GENERATE (Stage 1) and THETA_CSPGO_GENERATE (Stage 2) are mutually exclusive"
    )
  endif()
  if(THETA_PGO_GENERATE AND NOT "${THETA_PGO_PROFILE}" STREQUAL "")
    message(
      FATAL_ERROR
        "THETA_PGO_GENERATE cannot be combined with THETA_PGO_PROFILE (-fprofile-use)"
    )
  endif()

  set(_theta_san_list "")
  if(THETA_ENABLE_ASAN)
    list(APPEND _theta_san_list "address")
  endif()
  if(THETA_ENABLE_UBSAN)
    list(APPEND _theta_san_list "undefined")
  endif()
  if(THETA_ENABLE_TSAN)
    list(APPEND _theta_san_list "thread")
  endif()
  if(THETA_ENABLE_MSAN)
    list(APPEND _theta_san_list "memory")
  endif()

  if(_theta_san_list)
    list(JOIN _theta_san_list "," _theta_san_joined)
    add_compile_options(
      $<$<COMPILE_LANGUAGE:C,CXX>:-fsanitize=${_theta_san_joined}>
      $<$<COMPILE_LANGUAGE:C,CXX>:-fno-omit-frame-pointer>
      $<$<COMPILE_LANGUAGE:C,CXX>:-g>)
    add_link_options(-fsanitize=${_theta_san_joined})
    if(THETA_ENABLE_UBSAN)
      add_compile_options(
        $<$<COMPILE_LANGUAGE:C,CXX>:-fno-sanitize-recover=all>)
    endif()
  endif()
  unset(_theta_san_list)
  unset(_theta_san_joined)

  # Ensure raw `-fsanitize=undefined` passed via `CMAKE_CXX_FLAGS` also halts on
  # first error instead of silently exiting 0 under `ctest`.
  if("${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS}" MATCHES "-fsanitize=[^ ]*undefined"
     AND NOT "${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS}" MATCHES
         "-f(no-)?sanitize-recover")
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-fno-sanitize-recover=all>)
  endif()

  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Work around Clang's X86TargetInfo::getTargetDefines using TargetCPU
    # instead of TuneCPU for `__tune_*__` macros when `-mtune=` is passed in
    # `CMAKE_CXX_FLAGS` / `CMAKE_CXX_FLAGS_<CONFIG>` without an explicit
    # `-DTHETA_X86_VENDOR_AMD`. `-mtune=native`, `-mtune=generic`, and
    # `-mtune=x86-64*` must NEVER override `-march=`'s vendor/double-pumped
    # traits; only explicit AMD (`znver*`) or explicit known non-AMD CPU uarchs
    # set `THETA_X86_VENDOR_AMD`.
    set(_theta_combined_cxx_flags "${CMAKE_CXX_FLAGS}")
    if(DEFINED CMAKE_BUILD_TYPE AND NOT "${CMAKE_BUILD_TYPE}" STREQUAL "")
      string(TOUPPER "${CMAKE_BUILD_TYPE}" _theta_cfg_upper)
      if(DEFINED "CMAKE_CXX_FLAGS_${_theta_cfg_upper}")
        string(APPEND _theta_combined_cxx_flags
               " ${CMAKE_CXX_FLAGS_${_theta_cfg_upper}}")
      endif()
      unset(_theta_cfg_upper)
    endif()

    if("${_theta_combined_cxx_flags}" MATCHES "-mtune="
       AND NOT "${_theta_combined_cxx_flags}" MATCHES
           "-D[[:space:]]*THETA_X86_VENDOR_AMD")
      string(REGEX MATCHALL "-mtune=([A-Za-z0-9_-]+)" _theta_mtune_matches
                   "${_theta_combined_cxx_flags}")
      if(_theta_mtune_matches)
        list(GET _theta_mtune_matches -1 _theta_last_mtune)
        string(REGEX REPLACE "^-mtune=" "" _theta_tune_cpu
                             "${_theta_last_mtune}")
        if(_theta_tune_cpu MATCHES
           "^(znver[1-6]|bdver[1-4]|btver[12]|amdfam10)$")
          add_compile_definitions(THETA_X86_VENDOR_AMD=1)
          if(_theta_tune_cpu STREQUAL "znver4")
            add_compile_definitions(THETA_AVX512_DOUBLE_PUMPED=1)
          else()
            add_compile_definitions(THETA_AVX512_DOUBLE_PUMPED=0)
          endif()
        elseif(
          _theta_tune_cpu
          MATCHES
          "^(intel|core2|corei7(-avx)?|nehalem|westmere|sandybridge|ivybridge|haswell|broadwell|skylake(-avx512)?|cascadelake|cooperlake|icelake-(client|server)|tigerlake|rocketlake|alderlake|raptorlake|meteorlake|arrowlake(-s)?|lunarlake|pantherlake|sapphirerapids|emeraldrapids|graniterapids(-d)?|sierraforest|grandridge|clearwaterforest|bonnell|silvermont|goldmont(-plus)?|tremont|gracemont|crestmont|skymont|knl|knm)$"
        )
          add_compile_definitions(THETA_X86_VENDOR_AMD=0
                                  THETA_AVX512_DOUBLE_PUMPED=0)
        endif()
        unset(_theta_last_mtune)
        unset(_theta_tune_cpu)
      endif()
      unset(_theta_mtune_matches)
    endif()
    unset(_theta_combined_cxx_flags)

    set(_theta_pgo_list "${THETA_PGO_PROFILE_LIST}")
    if("${_theta_pgo_list}" STREQUAL ""
       AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/pgo-profile.list")
      set(_theta_pgo_list "${CMAKE_CURRENT_SOURCE_DIR}/pgo-profile.list")
    endif()
    if(NOT "${_theta_pgo_list}" STREQUAL ""
       AND (THETA_PGO_PROFILE
            OR THETA_PGO_GENERATE
            OR THETA_CSPGO_GENERATE))
      add_compile_options(
        $<$<COMPILE_LANGUAGE:C,CXX>:-fprofile-list=${_theta_pgo_list}>)
    endif()
    unset(_theta_pgo_list)

    if(THETA_ENABLE_LTO)
      add_compile_options(
        $<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>>:-flto=thin>
      )
      add_link_options(
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-flto=thin>)
      find_program(THETA_LLD_LINKER ld.lld)
      if(THETA_LLD_LINKER)
        add_link_options(
          $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-fuse-ld=lld>)
      endif()
    endif()

    if(THETA_PGO_PROFILE)
      add_compile_options(
        $<$<COMPILE_LANGUAGE:C,CXX>:-fprofile-use=${THETA_PGO_PROFILE}>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-profile-instr-out-of-date>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-profile-instr-unprofiled>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-backend-plugin>)
      add_link_options(-fprofile-use=${THETA_PGO_PROFILE})
    endif()

    if(THETA_PGO_GENERATE)
      add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-fprofile-generate>)
      add_link_options(-fprofile-generate)
    endif()

    if(THETA_CSPGO_GENERATE)
      add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-fcs-profile-generate>)
      add_link_options(-fcs-profile-generate)
    endif()
  endif()
endmacro()

# ------------------------------------------------------------------------------
# 1. Self-contained public header verification Compiles an isolated translation
#   unit per header under include/theta/ (included twice to verify both
#   self-containment and `#pragma once`).
# ------------------------------------------------------------------------------
function(theta_add_header_check)
  cmake_parse_arguments(THETA_HDR "" "" "TARGETS;LINK_LIBRARIES" ${ARGN})

  file(GLOB_RECURSE THETA_PUBLIC_HEADERS CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/include/theta/*.h"
       "${CMAKE_CURRENT_SOURCE_DIR}/include/theta/*.hpp")

  if(NOT THETA_PUBLIC_HEADERS)
    return()
  endif()

  list(SORT THETA_PUBLIC_HEADERS)

  set(HEADER_CHECK_DIR "${CMAKE_CURRENT_BINARY_DIR}/theta_header_check")
  file(MAKE_DIRECTORY "${HEADER_CHECK_DIR}")

  set(HEADER_CHECK_SRCS "")
  set(idx 0)
  foreach(hdr IN LISTS THETA_PUBLIC_HEADERS)
    file(RELATIVE_PATH rel_hdr "${CMAKE_CURRENT_SOURCE_DIR}/include" "${hdr}")
    set(gen_cc "${HEADER_CHECK_DIR}/header_${idx}.cc")
    file(
      CONFIGURE
      OUTPUT
      "${gen_cc}"
      CONTENT
      "// Auto-generated self-contained & idempotent header check\n#include <@rel_hdr@>\n#include <@rel_hdr@>\n"
      @ONLY)
    list(APPEND HEADER_CHECK_SRCS "${gen_cc}")
    math(EXPR idx "${idx} + 1")
  endforeach()

  file(GLOB _existing_gen_srcs "${HEADER_CHECK_DIR}/header_*.cc")
  foreach(_old_cc IN LISTS _existing_gen_srcs)
    if(NOT _old_cc IN_LIST HEADER_CHECK_SRCS)
      file(REMOVE "${_old_cc}")
    endif()
  endforeach()

  if(BUILD_TESTING)
    add_library(theta_header_check OBJECT ${HEADER_CHECK_SRCS})
  else()
    add_library(theta_header_check OBJECT EXCLUDE_FROM_ALL ${HEADER_CHECK_SRCS})
  endif()

  target_include_directories(theta_header_check
                             PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
  if(THETA_HDR_TARGETS OR THETA_HDR_LINK_LIBRARIES)
    target_link_libraries(
      theta_header_check PRIVATE ${THETA_HDR_TARGETS}
                                 ${THETA_HDR_LINK_LIBRARIES})
  endif()
endfunction()

# ------------------------------------------------------------------------------
# 1. Standard CMake & pkg-config installation helper Produces: -
#   $out/include/theta/... - $out/lib/lib... (if compiled targets) -
#   $out/lib/cmake/<pkg>/<pkg>-config.cmake -
#   $out/lib/cmake/<pkg>/<pkg>-config-version.cmake -
#   $out/lib/cmake/<pkg>/<pkg>-targets.cmake (NAMESPACE theta::) -
#   $out/lib/pkgconfig/<pkg>.pc
# ------------------------------------------------------------------------------
function(theta_install_package)
  set(options NO_HEADERS NO_PC_LIBS)
  set(oneValueArgs PACKAGE_NAME DESCRIPTION EXTRA_CMAKE_INCLUDE)
  set(multiValueArgs TARGETS PC_TARGETS PC_REQUIRES PC_LIBS_PRIVATE
                     EXTRA_CMAKE_FILES FIND_DEPENDENCIES)
  cmake_parse_arguments(THETA_PKG "${options}" "${oneValueArgs}"
                        "${multiValueArgs}" ${ARGN})

  if(NOT THETA_PKG_TARGETS)
    message(FATAL_ERROR "theta_install_package requires TARGETS")
  endif()

  if(THETA_PKG_PACKAGE_NAME)
    set(PKG_NAME "${THETA_PKG_PACKAGE_NAME}")
  else()
    set(PKG_NAME "${PROJECT_NAME}")
  endif()

  if(NOT THETA_PKG_DESCRIPTION)
    set(THETA_PKG_DESCRIPTION "${PKG_NAME} library from the theta C++ suite")
  endif()

  if(NOT PROJECT_VERSION)
    set(PKG_VERSION "0.1.0")
  else()
    set(PKG_VERSION "${PROJECT_VERSION}")
  endif()

  install(
    TARGETS ${THETA_PKG_TARGETS}
    EXPORT ${PKG_NAME}Targets
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    INCLUDES
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

  set(_has_installed_headers FALSE)
  if(NOT THETA_PKG_NO_HEADERS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include")
    set(_has_installed_headers TRUE)
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
  endif()

  set(CMAKE_CONFIG_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/${PKG_NAME}")

  install(
    EXPORT ${PKG_NAME}Targets
    FILE ${PKG_NAME}-targets.cmake
    NAMESPACE theta::
    DESTINATION "${CMAKE_CONFIG_INSTALL_DIR}")

  set(FIND_DEP_LINES "")
  foreach(_dep IN LISTS THETA_PKG_FIND_DEPENDENCIES)
    string(APPEND FIND_DEP_LINES "find_dependency(${_dep})\n")
  endforeach()

  set(EXTRA_INCLUDE_LINE "")
  if(THETA_PKG_EXTRA_CMAKE_INCLUDE)
    set(EXTRA_INCLUDE_LINE
        "include(\"\${CMAKE_CURRENT_LIST_DIR}/${THETA_PKG_EXTRA_CMAKE_INCLUDE}\")"
    )
  endif()

  set(CONFIG_FILE "${CMAKE_CURRENT_BINARY_DIR}/${PKG_NAME}-config.cmake")
  file(
    WRITE "${CONFIG_FILE}"
    "include(CMakeFindDependencyMacro)
${FIND_DEP_LINES}include(\"\${CMAKE_CURRENT_LIST_DIR}/${PKG_NAME}-targets.cmake\")
${EXTRA_INCLUDE_LINE}
")

  set(VERSION_FILE
      "${CMAKE_CURRENT_BINARY_DIR}/${PKG_NAME}-config-version.cmake")
  write_basic_package_version_file(
    "${VERSION_FILE}"
    VERSION "${PKG_VERSION}"
    COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)

  install(FILES "${CONFIG_FILE}" "${VERSION_FILE}"
                ${THETA_PKG_EXTRA_CMAKE_FILES}
          DESTINATION "${CMAKE_CONFIG_INSTALL_DIR}")

  # Resolve `.pc` link targets: - `NO_PC_LIBS` suppresses all `-l` flags. -
  # Explicit `PC_TARGETS` selects the exact primary link targets. - Otherwise
  # default to `TARGETS`, excluding `*-preload` LD_PRELOAD DSOs.
  set(_pc_candidates "")
  if(NOT THETA_PKG_NO_PC_LIBS)
    if(DEFINED THETA_PKG_PC_TARGETS)
      set(_pc_candidates ${THETA_PKG_PC_TARGETS})
    else()
      foreach(tgt IN LISTS THETA_PKG_TARGETS)
        if(NOT tgt MATCHES "-preload$")
          list(APPEND _pc_candidates "${tgt}")
        endif()
      endforeach()
    endif()
  endif()

  set(PC_LIBS "")
  foreach(tgt IN LISTS _pc_candidates)
    if(NOT TARGET "${tgt}")
      message(
        FATAL_ERROR
          "theta_install_package(${PKG_NAME}): PC_TARGETS entry '${tgt}' is not a CMake target"
      )
    endif()
    get_target_property(tgt_type "${tgt}" TYPE)
    if(tgt_type STREQUAL "SHARED_LIBRARY" OR tgt_type STREQUAL "STATIC_LIBRARY")
      get_target_property(_out_name "${tgt}" OUTPUT_NAME)
      if(NOT _out_name)
        if(tgt_type STREQUAL "SHARED_LIBRARY")
          get_target_property(_out_name "${tgt}" LIBRARY_OUTPUT_NAME)
        else()
          get_target_property(_out_name "${tgt}" ARCHIVE_OUTPUT_NAME)
        endif()
      endif()
      if(NOT _out_name)
        set(_out_name "${tgt}")
      endif()
      if(DEFINED THETA_PKG_PC_TARGETS OR NOT _out_name MATCHES "-preload$")
        string(APPEND PC_LIBS " -l${_out_name}")
      endif()
    endif()
  endforeach()

  if(_has_installed_headers)
    set(PC_CFLAGS_LINE "Cflags: -I\${includedir}")
  else()
    set(PC_CFLAGS_LINE "Cflags:")
  endif()

  if(NOT "${PC_LIBS}" STREQUAL "")
    set(PC_LIBS_LINE "Libs: -L\${libdir}${PC_LIBS}")
  else()
    set(PC_LIBS_LINE "Libs:")
  endif()

  set(PC_EXTRA_LINES "")
  if(THETA_PKG_PC_REQUIRES)
    list(JOIN THETA_PKG_PC_REQUIRES " " _pc_req_joined)
    string(APPEND PC_EXTRA_LINES "Requires: ${_pc_req_joined}\n")
  endif()
  if(THETA_PKG_PC_LIBS_PRIVATE)
    list(JOIN THETA_PKG_PC_LIBS_PRIVATE " " _pc_priv_joined)
    string(APPEND PC_EXTRA_LINES "Libs.private: ${_pc_priv_joined}\n")
  endif()

  if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    set(_pc_libdir "${CMAKE_INSTALL_LIBDIR}")
  else()
    set(_pc_libdir "\${prefix}/${CMAKE_INSTALL_LIBDIR}")
  endif()

  if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
    set(_pc_includedir "${CMAKE_INSTALL_INCLUDEDIR}")
  else()
    set(_pc_includedir "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
  endif()

  set(PC_FILE "${CMAKE_CURRENT_BINARY_DIR}/${PKG_NAME}.pc")
  file(
    WRITE "${PC_FILE}"
    "prefix=${CMAKE_INSTALL_PREFIX}
exec_prefix=\${prefix}
libdir=${_pc_libdir}
includedir=${_pc_includedir}

Name: ${PKG_NAME}
Description: ${THETA_PKG_DESCRIPTION}
Version: ${PKG_VERSION}
${PC_EXTRA_LINES}${PC_CFLAGS_LINE}
${PC_LIBS_LINE}
")

  install(FILES "${PC_FILE}" DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endfunction()
