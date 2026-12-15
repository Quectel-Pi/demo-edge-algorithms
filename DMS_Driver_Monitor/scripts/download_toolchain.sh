#!/usr/bin/env bash
set -Eeuo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
DOWNLOAD_DIR="$ROOT_DIR/.downloads"
TOOLCHAIN_DIR="$ROOT_DIR/toolchains/gcc-linaro-13.0.0-2022.09-x86_64_aarch64-linux-gnu"
TOOLCHAIN_ARCHIVE="$DOWNLOAD_DIR/gcc-linaro-13.0.0-2022.09-x86_64_aarch64-linux-gnu.tar.xz"
TOOLCHAIN_URL="https://releases.linaro.org/components/toolchain/binaries/13.0-2022.09/aarch64-linux-gnu/gcc-linaro-13.0.0-2022.09-x86_64_aarch64-linux-gnu.tar.xz"

# CMakeLists.txt requires CMake >= 3.16 for Qt6, and Qt 6.2 is the first LTS.
MIN_CMAKE_VERSION="3.16"
MIN_QT6_VERSION="6.2"

ARCH="$(uname -m)"
missing_packages=()

fail() {
    printf 'Error: %s\n' "$1" >&2
    exit 1
}

# version_ge A B -> true when A >= B
version_ge() {
    [[ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1)" == "$2" ]]
}

package_installed() {
    dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q 'install ok installed'
}

install_packages() {
    local packages=("$@")
    [[ ${#packages[@]} -eq 0 ]] && return

    command -v apt-get >/dev/null 2>&1 ||
        fail "Missing packages (${packages[*]}), and apt-get is unavailable."

    printf 'Installing missing packages: %s\n' "${packages[*]}"
    if [[ "$EUID" -eq 0 ]]; then
        apt-get update
        DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${packages[@]}"
    else
        command -v sudo >/dev/null 2>&1 || fail 'sudo is required to install missing packages.'
        sudo -v
        sudo apt-get update
        sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${packages[@]}"
    fi
}

require_cxx_compiler() {
    if ! command -v g++ >/dev/null 2>&1 || ! command -v make >/dev/null 2>&1; then
        printf 'g++/make not found; build-essential will be installed.\n'
        missing_packages+=(build-essential)
        return
    fi
    if ! printf 'int main() { if constexpr (true) { return 0; } }\n' |
        g++ -std=c++17 -x c++ -fsyntax-only - >/dev/null 2>&1; then
        printf 'g++ does not accept C++17; build-essential will be reinstalled.\n'
        missing_packages+=(build-essential)
    fi
}

require_cmake() {
    if ! command -v cmake >/dev/null 2>&1; then
        printf 'cmake not found; it will be installed.\n'
        missing_packages+=(cmake)
        return
    fi
    local version
    version="$(cmake --version | head -n1 | awk '{print $3}')"
    if ! version_ge "$version" "$MIN_CMAKE_VERSION"; then
        printf 'cmake %s is older than %s; it will be upgraded.\n' "$version" "$MIN_CMAKE_VERSION"
        missing_packages+=(cmake)
    fi
}

require_common_tools() {
    command -v curl >/dev/null 2>&1 || missing_packages+=(curl)
    command -v tar >/dev/null 2>&1 || missing_packages+=(tar)
    package_installed libssl-dev || missing_packages+=(libssl-dev)
    package_installed libcurl4-openssl-dev || missing_packages+=(libcurl4-openssl-dev)
    if [[ "$ARCH" == "x86_64" ]] && ! command -v xz >/dev/null 2>&1; then
        missing_packages+=(xz-utils)
    fi
}

# Qt 6 is installed for a native board build only. When cross compiling on an
# x86_64 host, apt would install host libraries that cannot be linked against
# the aarch64 target; provide an aarch64 sysroot instead.
require_qt6() {
    local version
    if ! command -v pkg-config >/dev/null 2>&1; then
        printf 'pkg-config not found; it will be installed.\n'
        missing_packages+=(pkg-config)
    fi

    if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Widgets 2>/dev/null; then
        version="$(pkg-config --modversion Qt6Widgets 2>/dev/null || echo 0)"
        if version_ge "$version" "$MIN_QT6_VERSION"; then
            printf 'Qt6Widgets %s detected.\n' "$version"
        else
            printf 'Qt6Widgets %s is older than %s; qt6-base-dev will be upgraded.\n' \
                "$version" "$MIN_QT6_VERSION"
            missing_packages+=(qt6-base-dev)
        fi
    else
        printf 'Qt6Widgets not found; qt6-base-dev will be installed.\n'
        missing_packages+=(qt6-base-dev)
    fi

    # The xcb platform plugin needs this at runtime; --no-install-recommends skips it.
    package_installed libxcb-cursor0 || missing_packages+=(libxcb-cursor0)
}

verify_after_install() {
    command -v g++ >/dev/null 2>&1 || fail 'Dependency installation did not provide g++.'
    command -v make >/dev/null 2>&1 || fail 'Dependency installation did not provide make.'
    command -v cmake >/dev/null 2>&1 || fail 'Dependency installation did not provide cmake.'
    command -v curl >/dev/null 2>&1 || fail 'Dependency installation did not provide curl.'
    command -v tar >/dev/null 2>&1 || fail 'Dependency installation did not provide tar.'
    if [[ "$ARCH" == "x86_64" ]]; then
        command -v xz >/dev/null 2>&1 || fail 'Dependency installation did not provide xz.'
    fi
    if [[ "$ARCH" != "x86_64" ]]; then
        pkg-config --exists Qt6Widgets 2>/dev/null || fail 'Qt6Widgets is still missing after installation.'
    fi
}

case "$ARCH" in
    aarch64|arm64)
        require_cxx_compiler
        require_cmake
        require_common_tools
        require_qt6
        ;;
    x86_64)
        require_cxx_compiler
        require_cmake
        require_common_tools
        ;;
    *)
        fail "Unsupported build host architecture: $ARCH. Use x86_64 Linux or build natively on RK3576 ARM64."
        ;;
esac

if [[ ${#missing_packages[@]} -gt 0 ]]; then
    install_packages "${missing_packages[@]}"
    verify_after_install
else
    printf 'Build dependencies are already satisfied.\n'
fi

mkdir -p "$DOWNLOAD_DIR" "$ROOT_DIR/toolchains"

case "$ARCH" in
    aarch64|arm64)
        printf 'ARM64 detected; the device native C++ toolchain will be used.\n'
        ;;
    x86_64)
        printf 'x86_64 host: Qt 6 for aarch64 must come from an aarch64 sysroot or the board image;\n'
        printf 'the host qt6-base-dev package is not used when cross compiling.\n'
        if [[ ! -x "$TOOLCHAIN_DIR/bin/aarch64-linux-gnu-g++" ]]; then
            if [[ ! -f "$TOOLCHAIN_ARCHIVE" ]]; then
                printf 'Downloading the Linaro AArch64 cross toolchain...\n'
                curl --fail --location --retry 3 --silent --show-error "$TOOLCHAIN_URL" --output "$TOOLCHAIN_ARCHIVE"
            fi
            tar -xJf "$TOOLCHAIN_ARCHIVE" -C "$ROOT_DIR/toolchains"
        fi
        [[ -x "$TOOLCHAIN_DIR/bin/aarch64-linux-gnu-g++" ]] ||
            fail 'aarch64-linux-gnu-g++ was not found after extraction.'
        printf 'Cross toolchain ready: %s\n' "$TOOLCHAIN_DIR/bin/aarch64-linux-gnu-g++"
        ;;
esac

printf 'Next: run scripts/build.sh\n'
