#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PICO_SDK_PATH="${PICO_SDK_PATH:-"$HOME/src/pico-sdk"}"
# Homebrew's compiler package can be installed without newlib headers. Prefer
# the complete Arm GNU Toolchain when it is available, while allowing callers
# to select another toolchain explicitly.
ARM_GCC_BIN="${ARM_GCC_BIN:-/Applications/ArmGNUToolchain/15.2.rel1/arm-none-eabi/bin}"
if [[ ! -x "$ARM_GCC_BIN/arm-none-eabi-gcc" ]]; then
    ARM_GCC_BIN="$(dirname "$(command -v arm-none-eabi-gcc || true)")"
fi

if [[ ! -f "$PICO_SDK_PATH/external/pico_sdk_import.cmake" ]]; then
    echo "Pico SDK not found at: $PICO_SDK_PATH"
    echo "Set PICO_SDK_PATH or install it under ~/src/pico-sdk."
    exit 1
fi

export PICO_SDK_PATH

for tool in cmake ninja "$ARM_GCC_BIN/arm-none-eabi-gcc" "$ARM_GCC_BIN/arm-none-eabi-g++"; do
    if ! command -v "$tool" >/dev/null; then
        echo "Missing tool: $tool"
        exit 1
    fi
done

build_target() {
    local name="$1"
    local board="$2"
    local platform="$3"
    local build_dir="$ROOT/build-$name"

    echo "== Building $name =="

    cmake -S "$ROOT" -B "$build_dir" -G Ninja \
        "-DPICO_SDK_PATH=$PICO_SDK_PATH" \
        "-DPICO_BOARD=$board" \
        "-DPICO_PLATFORM=$platform" \
        "-DCMAKE_C_COMPILER=$ARM_GCC_BIN/arm-none-eabi-gcc" \
        "-DCMAKE_CXX_COMPILER=$ARM_GCC_BIN/arm-none-eabi-g++" \
        "-DCMAKE_ASM_COMPILER=$ARM_GCC_BIN/arm-none-eabi-gcc"

    cmake --build "$build_dir"
}

build_target rp2040 ferretboard rp2040
# build_target rp2350 pico2 rp2350

cd "$ROOT/build-rp2040"

if [[ "${FLASH:-0}" == "1" ]]; then
    picotool load -f -x ferret.uf2
fi
