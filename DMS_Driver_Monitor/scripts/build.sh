#!/usr/bin/env bash
set -Eeuo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
SDK_DIR="$ROOT_DIR/sdk"
BUILD_DIR="$ROOT_DIR/build"

run_privileged() {
    if [[ "$EUID" -eq 0 ]]; then
        "$@"
    else
        command -v sudo >/dev/null 2>&1 || {
            printf 'Error: sudo is required to repair build directory permissions.\n' >&2
            exit 1
        }
        sudo "$@"
    fi
}

ensure_build_permissions() {
    if [[ ! -w "$ROOT_DIR" ]]; then
        printf 'Repairing project root ownership so build output stays inside the project.\n'
        sudo -v
        run_privileged chown "$(id -u):$(id -g)" "$ROOT_DIR"
        run_privileged chmod u+rwx "$ROOT_DIR"
    fi
    [[ ! -L "$BUILD_DIR" ]] || {
        printf 'Error: build directory must not be a symlink.\n' >&2
        exit 1
    }
    if [[ -d "$BUILD_DIR" ]]; then
        if find "$BUILD_DIR" -type l -print -quit | grep -q .; then
            printf 'Error: build directory contains symlinks; remove them before building.\n' >&2
            exit 1
        fi
        local inaccessible
        inaccessible="$(find "$BUILD_DIR" ! -writable -print -quit 2>/dev/null || true)"
        if [[ ! -w "$BUILD_DIR" || -n "$inaccessible" ]]; then
            printf 'Repairing permissions for generated build files only: %s\n' "$BUILD_DIR"
            if [[ "$EUID" -ne 0 ]]; then
                sudo -v
            fi
            run_privileged chown -R "$(id -u):$(id -g)" "$BUILD_DIR"
            run_privileged chmod -R u+rwX "$BUILD_DIR"
        fi
    fi
    mkdir -p "$BUILD_DIR" || {
        printf 'Error: cannot create writable build directory: %s\n' "$BUILD_DIR" >&2
        exit 1
    }
}

resolved_sdk="$(realpath -e "$SDK_DIR")"
case "$resolved_sdk" in
    "$ROOT_DIR"/*) ;;
    *) printf 'Error: sdk must resolve inside DMS_Driver_Monitor.\n' >&2; exit 1 ;;
esac

[[ -f "$SDK_DIR/include/DMSEngine.h" ]] || {
    printf 'Error: DMS SDK is missing. Run bash scripts/download_toolchain.sh first.\n' >&2
    exit 1
}
command -v cmake >/dev/null 2>&1 || {
    printf 'Error: cmake is not installed.\n' >&2
    exit 1
}

cmake_args=(-S "$ROOT_DIR" -B "$BUILD_DIR")
case "$(uname -m)" in
    aarch64|arm64)
        command -v g++ >/dev/null 2>&1 || { printf 'Error: g++ is not installed.\n' >&2; exit 1; }
        cmake_args+=(-DCMAKE_CXX_COMPILER="$(command -v g++)" -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64)
        ;;
    x86_64)
        toolchain_dir="$ROOT_DIR/toolchains/gcc-linaro-13.0.0-2022.09-x86_64_aarch64-linux-gnu"
        compiler="$toolchain_dir/bin/aarch64-linux-gnu-g++"
        [[ -x "$compiler" ]] || { printf 'Error: cross compiler is missing. Run bash scripts/download_toolchain.sh first.\n' >&2; exit 1; }
        cmake_args+=(-DCMAKE_CXX_COMPILER="$compiler" -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64)
        ;;
    *)
        printf 'Error: unsupported build host architecture %s.\n' "$(uname -m)" >&2
        exit 1
        ;;
esac

ensure_build_permissions
cmake "${cmake_args[@]}"
cmake --build "$BUILD_DIR" --parallel 1
chmod u+x "$BUILD_DIR/DMS_Driver_Monitor"
printf '\nBuild succeeded: %s\n' "$BUILD_DIR/DMS_Driver_Monitor"