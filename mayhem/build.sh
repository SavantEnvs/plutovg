#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# plutovg is 11 C files with no external deps (stb headers vendored in source/); upstream's CMake
# just compiles them into one library. We compile them directly into static archives (objects
# under mayhem/obj/, gitignored by mayhem/.gitignore) so there is no configure state to go stale.
OBJ="$SRC/mayhem/obj"
OUT="$SRC/mayhem/out"
mkdir -p "$OBJ/fuzz" "$OBJ/test" "$OUT"
SOURCES=(blend canvas font ft-math ft-raster ft-stroker matrix paint path rasterize surface)
DEFS="-DPLUTOVG_BUILD -DPLUTOVG_BUILD_STATIC -DHAVE_THREADS_H"

build_lib() {  # build_lib <objdir> <cflags...>
  local dir="$1"; shift
  local objs=() pids=()
  for s in "${SOURCES[@]}"; do
    "$CC" -std=gnu11 $DEFS -I"$SRC/include" -I"$SRC/source" "$@" -c "$SRC/source/plutovg-$s.c" -o "$dir/plutovg-$s.o" &
    pids+=($!)
    objs+=("$dir/plutovg-$s.o")
  done
  for p in "${pids[@]}"; do wait "$p"; done
  rm -f "$dir/libplutovg.a"
  ar rcs "$dir/libplutovg.a" "${objs[@]}"
}

# UBSan relaxations (ASan and the rest of UBSan stay on and halting): plutovg does NULL+0 pointer
# arithmetic on empty arrays (plutovg-rasterize.c span buffers) and memcpy(dst, NULL, 0) in the
# stroker (plutovg-ft-stroker.c) on every empty path. Both are benign and fire on the first input,
# which would mask every real finding, so pointer-overflow and nonnull-attribute are disabled.
UBSAN_RELAX="-fno-sanitize=pointer-overflow,nonnull-attribute"

# 1) The library, instrumented: sanitizers + libFuzzer coverage + DWARF 3.
# shellcheck disable=SC2086
build_lib "$OBJ/fuzz" -O1 $SANITIZER_FLAGS $UBSAN_RELAX -fsanitize=fuzzer-no-link $DEBUG_FLAGS

# shellcheck disable=SC2086
"$CXX" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OBJ/lsan_off.o"
# shellcheck disable=SC2086
"$CC" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"

# 2) Each harness twice: libFuzzer binary + run-once standalone reproducer.
#    <target name>:<harness file>
TARGETS=(
  plutovg-fuzz:fuzz_canvas.c
  plutovg-image:fuzz_image.c
  plutovg-image-base64:fuzz_image_base64.c
  plutovg-path:fuzz_path.c
  plutovg-parse:fuzz_parse.c
  plutovg-font:fuzz_font.c
  plutovg-font-cache:fuzz_font_cache.c
)
for t in "${TARGETS[@]}"; do
  name="${t%%:*}"; src="$SRC/mayhem/harnesses/${t#*:}"
  # shellcheck disable=SC2086
  "$CC" -std=gnu11 -O1 $SANITIZER_FLAGS $UBSAN_RELAX $DEBUG_FLAGS -DPLUTOVG_BUILD_STATIC -I"$SRC/include" \
    -c "$src" -o "$OBJ/$name.o" -fsanitize=fuzzer-no-link
  # shellcheck disable=SC2086
  "$CXX" $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$name.o" "$OBJ/lsan_off.o" \
    "$OBJ/fuzz/libplutovg.a" -lm -lpthread -o "$OUT/$name"
  # shellcheck disable=SC2086
  "$CXX" $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/standalone_main.o" "$OBJ/$name.o" "$OBJ/lsan_off.o" \
    "$OBJ/fuzz/libplutovg.a" -lm -lpthread -o "$OUT/$name-standalone"
done

# 3) The functional self-test with NORMAL flags (no sanitizers), run by mayhem/test.sh.
# shellcheck disable=SC2086
build_lib "$OBJ/test" -O2 $COVERAGE_FLAGS
# shellcheck disable=SC2086
"$CC" -std=gnu11 -O2 $COVERAGE_FLAGS -DPLUTOVG_BUILD_STATIC -I"$SRC/include" "$SRC/mayhem/selftest.c" \
  "$OBJ/test/libplutovg.a" -lm -lpthread -o "$OUT/plutovg-selftest"

echo "built: $(ls "$OUT" | tr '\n' ' ')"
