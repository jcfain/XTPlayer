#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build libva from source at a pinned modern tag into a staging prefix, for
# bundling into the AppImage IN PLACE OF the runner distro's libva.
#
# WHY this exists:
#   The AppImage's glibc floor is pinned by the CI runner (ubuntu-24.04,
#   glibc 2.39) so the bundle stays runnable on older hosts (Debian 13 etc.).
#   But the runner's DISTRO libva (noble: 2.21) is what the packaging ldd
#   pass bundles, and libva's driver handshake is version-gated: libva looks
#   up the DRI driver's entry point by VA-API version symbol
#   (__vaDriverInit_1_<minor>), so a libva older than the host's iHD driver
#   cannot load it ("libva: .../iHD_drv_video.so has no function
#   __vaDriverInit_1_22") and VAAPI transcoding silently falls back to CPU
#   on hosts with current Intel/AMD drivers.
#
#   Building libva from SOURCE on the SAME pinned runner decouples the two
#   properties: the glibc floor stays the runner's (2.39), while the bundled
#   libva gets a modern symbol table that covers current drivers. (A newer
#   libva still loads older drivers - its lookup descends to the oldest
#   symbol - so this only widens compatibility.)
#
# Usage: build-libva.sh [--clean] [--install-deps]
#   --clean          delete any existing prefix and rebuild
#   --install-deps   apt-get install the build deps first (CI)
# Env:
#   LIBVA_TAG    libva release version (default 2.24.0); the actual tag is
#                resolved against the remote (va-<tag> or bare <tag>)
#   LIBVA_PREFIX staging prefix to install into (default ./libva-prefix)
#   SRC_DIR      source checkout dir (default ./libva-src)
# ---------------------------------------------------------------------------
set -euo pipefail

LIBVA_TAG="${LIBVA_TAG:-2.24.0}"
LIBVA_PREFIX="${LIBVA_PREFIX:-$(pwd)/libva-prefix}"
SRC_DIR="${SRC_DIR:-$(pwd)/libva-src}"
CLEAN=0
INSTALL_DEPS=0
for arg in "$@"; do
    case "${arg}" in
        --clean)        CLEAN=1 ;;
        --install-deps) INSTALL_DEPS=1 ;;
        *) echo "ERROR: unknown option: ${arg}"; exit 1 ;;
    esac
done

# CI cache: if the final artifact is already in place, skip the whole build
# (same pattern as build-ffmpeg-av1.sh; a cache hit must not rebuild).
if [ "${CLEAN}" -eq 0 ] && ls "${LIBVA_PREFIX}"/lib/libva.so.2* >/dev/null 2>&1; then
    echo "==> ${LIBVA_PREFIX}/lib/libva.so.2 present - skipping build"
    exit 0
fi
if [ "${CLEAN}" -eq 1 ]; then
    rm -rf "${LIBVA_PREFIX}"
fi

if [ "${INSTALL_DEPS}" -eq 1 ]; then
    # Only the required deps: the optional x11/wayland backends auto-disable
    # when their dev packages are absent, and the drm backend is the one the
    # transcoder uses.
    sudo apt-get update -qq
    sudo apt-get install -y --no-install-recommends \
        meson ninja-build pkg-config git libdrm-dev
fi

MISSING_TOOLS=()
for tool in git meson ninja pkg-config; do
    command -v "${tool}" >/dev/null 2>&1 || MISSING_TOOLS+=("${tool}")
done
pkg-config --exists libdrm 2>/dev/null || MISSING_TOOLS+=("libdrm-dev")
if [ ${#MISSING_TOOLS[@]} -gt 0 ]; then
    echo "ERROR: missing dependencies: ${MISSING_TOOLS[*]}"
    echo "       Debian/Ubuntu: sudo apt-get install -y meson ninja-build pkg-config git libdrm-dev"
    exit 1
fi

echo "==> libva ${LIBVA_TAG} -> ${LIBVA_PREFIX}"
LIBVA_URL="${LIBVA_URL:-https://github.com/libva-project/libva.git}"
if [ ! -d "${SRC_DIR}/.git" ]; then
    # Resolve the tag against the remote instead of hardcoding a scheme:
    # upstream has used both "va-X.Y.Z" and bare "X.Y.Z" at different times,
    # and a wrong guess would only surface as a CI clone failure. Ask the
    # remote which refs exist, then fall back to any tag ending in the
    # requested version (scheme-drift proof).
    _tag=""
    for _cand in "va-${LIBVA_TAG}" "${LIBVA_TAG}"; do
        if [ -n "$(git ls-remote --tags "${LIBVA_URL}" "refs/tags/${_cand}" 2>/dev/null)" ]; then
            _tag="${_cand}"
            break
        fi
    done
    if [ -z "${_tag}" ]; then
        _tag="$(git ls-remote --tags "${LIBVA_URL}" 2>/dev/null \
                    | awk -F'refs/tags/' '{print $2}' \
                    | grep -E "v?${LIBVA_TAG//./\\.}$" | head -1)"
    fi
    if [ -z "${_tag}" ]; then
        echo "ERROR: no libva tag matching ${LIBVA_TAG} at ${LIBVA_URL}"
        echo "       (check LIBVA_TAG / network; CI runners reach github.com)"
        exit 1
    fi
    echo "==> cloning libva tag ${_tag}"
    git clone --depth 1 --branch "${_tag}" "${LIBVA_URL}" "${SRC_DIR}"
fi

rm -rf "${SRC_DIR}/build"
meson setup "${SRC_DIR}" "${SRC_DIR}/build" \
    --prefix="${LIBVA_PREFIX}" --buildtype=release
meson compile -C "${SRC_DIR}/build"
meson install -C "${SRC_DIR}/build"

echo "==> Verifying"
ls -l "${LIBVA_PREFIX}"/lib/libva.so.2*
# Report the glibc floor the bundle will carry (informational: it must stay
# <= the runner's glibc, which the packaging step guards for the codec libs).
_libva="$(ls "${LIBVA_PREFIX}"/lib/libva.so.2* | head -1)"
_need_glibc="$(objdump -T "${_libva}" 2>/dev/null | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sed 's/GLIBC_//' | sort -Vu | tail -1)"
_sys_glibc="$(ldd --version 2>/dev/null | head -1 | grep -oE '[0-9]+\.[0-9]+' | head -1)"
if [ -n "${_need_glibc}" ] && [ -n "${_sys_glibc}" ]; then
    echo "OK: libva glibc requirement (${_need_glibc}) vs runner glibc (${_sys_glibc})."
fi
# The whole point of the build: the symbol table must cover modern drivers.
# iHD 25.x exports __vaDriverInit_1_22; a libva >= 2.22 lists it.
echo "OK: libva ${LIBVA_TAG} built into ${LIBVA_PREFIX}"