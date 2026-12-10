set shell := ["/bin/sh", "-eu", "-c"]
set positional-arguments

arm_toolchain := justfile_directory() / "cmake/arm-none-eabi.cmake"
fuzzer := "build/fuzz/tests/fuzz/fuzz-parser"
cppcheck := "cppcheck;--enable=warning,style,performance,portability;--check-level=exhaustive;--std=c99;--error-exitcode=1;--suppress=missingIncludeSystem"
coverage_flags := "-fprofile-instr-generate -fcoverage-mapping"
cbmc_input_size := "8"
cbmc_focused_input_size := "24"
cbmc_max_sysex_buffer_size := "16"
cbmc_checks := "--unsigned-overflow-check --pointer-overflow-check --conversion-check --memory-leak-check --unwinding-assertions --compact-trace"
pico_board := "pico2"
on_device_testing := env("ON_DEVICE_TESTING_PATH", justfile_directory() / "tests/lib/on-device-testing")

# List commands.
default:
  @just --list --unsorted

# Run the host tests under AddressSanitizer and UndefinedBehaviorSanitizer, passing any arguments to ctest.
test *args:
  cmake -S . -B build/tests -DCMAKE_BUILD_TYPE=Debug
  cmake --build build/tests
  ctest --test-dir build/tests --output-on-failure --no-tests=error "$@"

# Check the library with clang-tidy, cppcheck, and GCC's static analyzer.
analyze:
  cmake -S . -B build/analysis-host -DCMAKE_C_COMPILER=clang -DSIGNALETIC_MIDI_PARSER_BUILD_TESTS=OFF -DCMAKE_C_CLANG_TIDY=clang-tidy '-DCMAKE_C_CPPCHECK={{cppcheck}}'
  cmake --build build/analysis-host --clean-first
  CFLAGS='-fanalyzer -Werror' cmake -S . -B build/analysis-arm '-DCMAKE_TOOLCHAIN_FILE={{arm_toolchain}}' -DCMAKE_BUILD_TYPE=Release
  cmake --build build/analysis-arm --clean-first

# Run the tests on an RP2350 connected over USB, passing any arguments to the on-device-testing harness's runner.
test-device *args: build-device
  for test in build/device/test-*.elf; do '{{on_device_testing}}/pico/run-tests.sh' --usb "$@" "$test"; done

# Measure the parser's time per byte on an RP2350 connected over USB, passing any arguments to the on-device-testing harness's runner.
benchmark-device *args: build-device
  '{{on_device_testing}}/pico/run-tests.sh' --usb "$@" build/device/benchmark-parser.elf

# Compile the library with the host compiler, passing any arguments to CMake.
compile *args:
  cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release -DSIGNALETIC_MIDI_PARSER_BUILD_TESTS=OFF "$@"
  cmake --build build/host

# Compile the library for a Cortex-M33 and print its size, passing any arguments to CMake.
compile-arm *args:
  cmake -S . -B build/arm '-DCMAKE_TOOLCHAIN_FILE={{arm_toolchain}}' -DCMAKE_BUILD_TYPE=Release "$@"
  cmake --build build/arm
  arm-none-eabi-size build/arm/libsignaletic_midi_parser.a

# Use CBMC to check that the parser stays within memory bounds and doesn't overflow.
model-check: (run-model-check cbmc_input_size) (run-model-check cbmc_focused_input_size "-DFIXED_SYSEX_BUFFER_SIZE=4") (run-model-check cbmc_focused_input_size "-DFIXED_SYSEX_BUFFER_SIZE=16")

# Compile and run the tests, the static analysis, and the model check.
check: test analyze model-check compile compile-arm

# Run the fuzzer for a time limit in seconds, passing any other arguments to libFuzzer.
fuzz seconds="60" *args: (build-fuzzer "build/fuzz" "address,undefined")
  mkdir -p build/fuzz/corpus build/fuzz/artifacts
  shift; '{{fuzzer}}' '-max_total_time={{seconds}}' -max_len=4096 -dict=tests/fuzz/status-bytes.dict -artifact_prefix=build/fuzz/artifacts/ "$@" build/fuzz/corpus tests/fuzz/corpus

# Run the fuzzer under MemorySanitizer for a time limit in seconds, passing any other arguments to libFuzzer. Only supported on Linux.
fuzz-memory seconds="60" *args: (build-fuzzer "build/fuzz-memory" "memory" "-fsanitize-memory-track-origins")
  mkdir -p build/fuzz-memory/corpus build/fuzz-memory/artifacts
  shift; build/fuzz-memory/tests/fuzz/fuzz-parser '-max_total_time={{seconds}}' -max_len=4096 -dict=tests/fuzz/status-bytes.dict -artifact_prefix=build/fuzz-memory/artifacts/ "$@" build/fuzz-memory/corpus tests/fuzz/corpus

# Add the fuzzer's inputs that reach new edges to the corpus in tests/fuzz/corpus/.
merge-corpus: (build-fuzzer "build/fuzz" "address,undefined")
  '{{fuzzer}}' -merge=1 -use_counters=0 -max_len=4096 tests/fuzz/corpus build/fuzz/corpus

# Measure the tests' branch coverage of the library's source and header.
coverage:
  #!/bin/sh
  set -eu
  cmake -S . -B build/coverage -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ '-DCMAKE_C_FLAGS={{coverage_flags}}' '-DCMAKE_CXX_FLAGS={{coverage_flags}}' -DCMAKE_EXE_LINKER_FLAGS=-fprofile-instr-generate
  cmake --build build/coverage
  rm -rf build/coverage/profiles
  LLVM_PROFILE_FILE="$PWD/build/coverage/profiles/%p.profraw" ctest --test-dir build/coverage --output-on-failure --no-tests=error
  llvm-profdata merge -sparse -o build/coverage/tests.profdata build/coverage/profiles/*.profraw
  set --
  for test in build/coverage/tests/test-*; do
      if [ -f "$test" ] && [ -x "$test" ]; then
          set -- "$@" "-object=$test"
      fi
  done
  llvm-cov show -format=html -output-dir=build/coverage/html -show-branches=count -instr-profile=build/coverage/tests.profdata "$@" -sources src include
  llvm-cov report -show-branch-summary -instr-profile=build/coverage/tests.profdata "$@" -sources src include
  echo "The annotated source is in build/coverage/html/index.html."

# Evaluate the flake on every platform without building.
check-flake:
  nix flake check --no-build --all-systems

# Remove the build directories.
clean:
  rm -rf build

[private]
build-fuzzer dir sanitizers cflags="":
  cmake -S . -B '{{dir}}' -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang -DSIGNALETIC_MIDI_PARSER_BUILD_TESTS=OFF -DSIGNALETIC_MIDI_PARSER_BUILD_FUZZERS=ON '-DSIGNALETIC_MIDI_PARSER_FUZZ_SANITIZERS={{sanitizers}}' '-DCMAKE_C_FLAGS={{cflags}}'
  cmake --build '{{dir}}'

[private]
build-device:
  cmake -S tests/device -B build/device -DCMAKE_BUILD_TYPE=Release '-DPICO_BOARD={{pico_board}}' '-DON_DEVICE_TESTING_PATH={{on_device_testing}}'
  cmake --build build/device

[private]
run-model-check input_size options="":
  cbmc tests/model-check/feed-bytes.c -I include -I src --c99 '-DINPUT_SIZE={{input_size}}' '-DMAX_SYSEX_BUFFER_SIZE={{cbmc_max_sysex_buffer_size}}' {{options}} --unwind "$(({{input_size}} + 1))" --unwindset sig_MidiParser_nextEvent.0:2 {{cbmc_checks}}
