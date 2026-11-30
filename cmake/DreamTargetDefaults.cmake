# Apply the project-wide compile settings to a target. Every dream target, and every translation unit
# of emitted game code, must go through here so that ADR 16 holds:
#   - no floating-point contraction (an FMA on ARM64 but not on x86-64 changes results in the last
#     bit), hence -ffp-contract=off and /fp:strict;
#   - no compile-time evaluation under the compiler's default rounding: the guest runs with
#     FPSCR.RM = round-toward-zero and switches modes at run time, so a folded 1.0f/3.0f (found by
#     the differential harness, docs/differential-harness.md) is wrong in the last bit. Hence
#     -frounding-math and /fp:strict, which make the compiler assume a dynamic rounding mode;
#   - warnings on, and as errors by default, so portability problems surface on the first platform
#     that sees them rather than the third.
function(dream_target_defaults tgt)
  target_compile_features(${tgt} PUBLIC cxx_std_20)
  if(MSVC)
    target_compile_options(${tgt} PRIVATE
      /W4 /permissive- /Zc:preprocessor /Zc:__cplusplus /utf-8
      /fp:strict /fp:except-
      /external:W0   # third-party headers (doctest, libchdr) are SYSTEM includes; do not warn on them
      $<$<BOOL:${DREAM_WERROR}>:/WX>)
    target_compile_definitions(${tgt} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  else()
    target_compile_options(${tgt} PRIVATE
      -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
      -ffp-contract=off -frounding-math
      $<$<BOOL:${DREAM_WERROR}>:-Werror>)
  endif()
  if(DREAM_DEV_INTERPRETER)
    target_compile_definitions(${tgt} PRIVATE DREAM_DEV_INTERPRETER=1)
  endif()
  set_target_properties(${tgt} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
endfunction()

# Compile settings for C++ that dream-translate emitted, on top of dream_target_defaults. Every
# target that compiles emitted code calls this on those sources: the game targets, the emitter
# tests and the SH-4 runner.
#   - MSVC: one function per guest function passes COFF's 65,279-section limit (C1128) on a large
#     binary (Seaman's unit is 2.4 million lines), so /bigobj. The emitter ends blocks with a
#     dispatch after a tail call or an exit, which MSVC 19.5x reports as unreachable (C4702).
#     Discovery also decodes some data as code, which can come out as a function that calls itself
#     on every path (C4717); it never runs, and translating it faithfully is right. Both are
#     expected in emitted code, and /WX would fail on them.
# Nothing else is silenced: the rest of the warning set stays on emitted code as feedback.
function(dream_generated_sources)
  if(MSVC)
    set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS /bigobj /wd4702 /wd4717)
  endif()
endfunction()
