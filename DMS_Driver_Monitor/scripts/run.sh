#!/usr/bin/env bash
set -Eeuo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
SDK_DIR="$ROOT_DIR/sdk"
BUILD_DIR="$ROOT_DIR/build"
APP="$BUILD_DIR/DMS_Driver_Monitor"
cd "$ROOT_DIR"

resolved_sdk="$(realpath -e "$SDK_DIR")"
case "$resolved_sdk" in
    "$ROOT_DIR"/*) ;;
    *) printf 'Error: sdk must resolve inside DMS_Driver_Monitor.\n' >&2; exit 1 ;;
esac

if [[ -f "$ROOT_DIR/.env" ]]; then
    while IFS='=' read -r key value || [[ -n "${key:-}" ]]; do
        key="${key%$'\r'}"
        value="${value%$'\r'}"
        [[ -z "$key" || "$key" == \#* ]] && continue
        case "$key" in
            DMS_AUTH_CODE|DMS_APP_ID|DMS_LICENSE_FILE) export "$key=$value" ;;
            *) printf 'Ignoring unsupported .env key: %s\n' "$key" >&2 ;;
        esac
    done < "$ROOT_DIR/.env"
fi

export DMS_AUTH_CODE="${DMS_AUTH_CODE:-A962EAA4-4EB2-47FB-9068-FFA335365401}"
export DMS_APP_ID="${DMS_APP_ID:-147}"

[[ -f "$SDK_DIR/lib/libdms_v2.so" ]] || { printf 'Error: DMS SDK runtime is missing.\n' >&2; exit 1; }
[[ -n "${DMS_AUTH_CODE:-}" ]] || { printf 'Error: set DMS_AUTH_CODE in .env.\n' >&2; exit 1; }
[[ "${DMS_APP_ID:-}" =~ ^[0-9]+$ ]] || { printf 'Error: set numeric DMS_APP_ID in .env.\n' >&2; exit 1; }

# Root is only needed to repair file ownership; a normal start never asks for a
# password. as_root() is called from the ownership checks below.
as_root() {
    if [[ "${EUID:-$(id -u)}" -eq 0 ]]; then
        "$@"
        return
    fi
    if ! command -v sudo >/dev/null 2>&1; then
        printf 'Error: sudo is required to repair file ownership (%s).\n' "$*" >&2
        exit 1
    fi
    printf 'Fixing file ownership, sudo password required once: %s\n' "$*" >&2
    sudo "$@"
}

if [[ ! -w "$ROOT_DIR" ]]; then
    as_root chown "$(id -u):$(id -g)" "$ROOT_DIR"
    as_root chmod u+rwx "$ROOT_DIR"
fi

if [[ -d "$BUILD_DIR" ]]; then
    [[ ! -L "$BUILD_DIR" ]] || { printf 'Error: build directory must not be a symlink.\n' >&2; exit 1; }
    if find "$BUILD_DIR" -type l -print -quit | grep -q .; then
        printf 'Error: build directory contains symlinks; rebuild before running.\n' >&2
        exit 1
    fi
    inaccessible="$(find "$BUILD_DIR" ! -writable -print -quit 2>/dev/null || true)"
    if [[ ! -w "$BUILD_DIR" || -n "$inaccessible" ]]; then
        printf 'Repairing permissions for generated build files only: %s\n' "$BUILD_DIR"
        as_root chown -R "$(id -u):$(id -g)" "$BUILD_DIR"
        as_root chmod -R u+rwX "$BUILD_DIR"
    fi
fi

if [[ -f "$APP" && ! -x "$APP" ]]; then
    if [[ ! -w "$APP" ]]; then
        as_root chown "$(id -u):$(id -g)" "$APP"
    fi
    chmod u+x "$APP"
fi
[[ -x "$APP" ]] || { printf 'Error: executable not found or not executable. Run bash scripts/build.sh first.\n' >&2; exit 1; }

license_input="${DMS_LICENSE_FILE:-.runtime/dms_license.ini}"
if [[ "$license_input" == /* ]]; then
    license_candidate="$license_input"
else
    license_candidate="$ROOT_DIR/$license_input"
fi
license_path="$(realpath -m -- "$license_candidate")"
case "$license_path" in
    "$ROOT_DIR"/*) ;;
    *) printf 'Error: DMS_LICENSE_FILE must resolve inside DMS_Driver_Monitor.\n' >&2; exit 1 ;;
esac
export DMS_LICENSE_FILE="$license_path"
license_dir="$(dirname -- "$DMS_LICENSE_FILE")"
mkdir -p "$license_dir" || {
    printf 'Error: cannot create license directory: %s\n' "$license_dir" >&2
    exit 1
}
if [[ ! -w "$license_dir" ]]; then
    as_root chown "$(id -u):$(id -g)" "$license_dir"
    chmod u+rwx "$license_dir"
fi
if [[ -f "$DMS_LICENSE_FILE" && ! -w "$DMS_LICENSE_FILE" ]]; then
    as_root chown "$(id -u):$(id -g)" "$DMS_LICENSE_FILE"
    chmod u+rw "$DMS_LICENSE_FILE"
fi
export DMS_PROJECT_ROOT="$ROOT_DIR"

if getent group video >/dev/null 2>&1; then
    current_user="$(id -un)"
    has_readable_camera=false
    needs_video_group=false
    for device in /dev/video*; do
        [[ -e "$device" ]] || continue
        if [[ -r "$device" && -w "$device" ]]; then
            has_readable_camera=true
            break
        fi
        if [[ "$(stat -c '%G' -- "$device" 2>/dev/null || true)" == "video" ]]; then
            needs_video_group=true
        fi
    done
    if [[ "$has_readable_camera" == false && "$needs_video_group" == true ]] &&
       ! id -nG "$current_user" | tr ' ' '\n' | grep -Fxq video; then
        printf 'Error: camera nodes require video-group access. This script only changes files inside DMS_Driver_Monitor; ask the device administrator to grant camera access.\n' >&2
        exit 5
    fi
fi

export LD_LIBRARY_PATH="$SDK_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$APP" "$@"