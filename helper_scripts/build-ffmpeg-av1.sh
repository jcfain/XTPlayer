#!/bin/bash
# ---------------------------------------------------------------------------
# Build FFmpeg n9.0.1 with AV1 software decoding (dav1d + libaom) plus
# software H.264 encoding (libx264) and NVENC for the XTPlayer Qt FFmpeg
# media backend and XTEngine's server-side web transcoder.
#
# Why: the Qt 6.12 FFmpeg multimedia plugin (libffmpegmediaplugin.so) is
# linked against FFmpeg 9.0.x (libavcodec.so.63). The copy bundled with the
# Qt installation has no AV1 decoders, so AV1 videos play audio-only.
# This script produces a drop-in replacement build with AV1 decoders enabled.
#
# H.264 encoding (libx264 + NVENC) is enabled for XTEngine's live web
# transcoding: browsers that cannot play H.265/HEVC or DTS audio need a
# server-side transcode to H.264. libx264 is the portable software fallback
# (--enable-gpl); NVENC (ffnvcodec, built from source below - it is not in
# distro repos) accelerates it on NVIDIA GPUs. Hardware VA-API/V4L2 M2M H.264
# encoders are auto-detected from the libva/libvdpau dev packages already here.
#
# Usage:   helper_scripts/build-ffmpeg-av1.sh [--install-deps] [--clean|--reuse]
#          --install-deps  Install all build dependencies via the system
#                          package manager (apt/dnf/yum/pacman) first.
#          --clean         Delete the existing deploy dir before building.
#          --reuse         Reuse the existing deploy dir (default if present).
#                          (If the deploy dir exists and you're at a terminal,
#                           the script asks R/D; these flags skip the prompt.)
# Env:     CODEC_PREFIX  install prefix (default: $HOME/git/ffmpeg-n9.0.1-av1)
#          FFMPEG_SRC    FFmpeg source dir (default: $HOME/git/ffmpeg)
#          JOBS          parallel make jobs (default: nproc)
#
# CI-safe: never prompts; fails fast with install hints when deps are missing.
# ---------------------------------------------------------------------------
set -e

FFMPEG_TAG=n9.0.1
FFMPEG_SRC="${FFMPEG_SRC:-${HOME}/git/ffmpeg}"
CODEC_PREFIX="${CODEC_PREFIX:-${HOME}/git/ffmpeg-n9.0.1-av1}"
# A relative CODEC_PREFIX (e.g. from CI) is resolved against the current
# directory: FFmpeg's configure --prefix must be absolute.
case "$CODEC_PREFIX" in
    /*) ;;
    *) CODEC_PREFIX="$(pwd)/${CODEC_PREFIX}" ;;
esac
JOBS="${JOBS:-$(nproc)}"

# ---------------------------------------------------------------------------
# Optional one-shot dependency install (--install-deps)
# ---------------------------------------------------------------------------
INSTALL_DEPS=0
CLEAN=0
REUSE=0
for arg in "$@"; do
    case "$arg" in
        --install-deps) INSTALL_DEPS=1 ;;
        --clean)        CLEAN=1 ;;
        --reuse)        REUSE=1 ;;
    esac
done

# Package lists per distribution.
# x264 is deliberately NOT listed: it is built from source below, static-only,
# so that libavcodec does not pick up a DT_NEEDED on a shared libx264 (see the
# x264 section for why that matters). nasm is required for x264's asm.
APT_DEPS="build-essential nasm pkg-config git \
          libdav1d-dev libaom-dev \
          libva-dev libva-drm-dev libva-x11-dev \
          libvdpau-dev libvulkan-dev"

DNF_DEPS="gcc-c++ make nasm pkgconf-pkg-config git \
          dav1d-devel aom-devel \
          libva-devel \
          libvdpau-devel \
          vulkan-devel"

PACMAN_DEPS="base-devel nasm pkgconf git \
             dav1d aom \
             libva \
             libvdpau \
             vulkan-headers vulkan-loader"

if [ "$INSTALL_DEPS" -eq 1 ]; then
    if command -v apt-get >/dev/null 2>&1; then
        echo "==> Installing dependencies via apt-get"
        sudo apt-get update
        # noble (24.04)+ merged libva-drm-dev/libva-x11-dev into libva-dev
        # (which pulls in all the runtime libs); retry without them if the
        # distro no longer ships separate packages.
        sudo apt-get install -y $APT_DEPS || \
            sudo apt-get install -y $(echo "$APT_DEPS" | sed 's/ libva-drm-dev//; s/ libva-x11-dev//')
    elif command -v dnf >/dev/null 2>&1; then
        echo "==> Installing dependencies via dnf"
        sudo dnf install -y $DNF_DEPS
    elif command -v yum >/dev/null 2>&1; then
        echo "==> Installing dependencies via yum"
        sudo yum install -y $DNF_DEPS
    elif command -v pacman >/dev/null 2>&1; then
        echo "==> Installing dependencies via pacman"
        sudo pacman -S --noconfirm $PACMAN_DEPS
    else
        echo "ERROR: no supported package manager found (apt/dnf/yum/pacman)."
        echo "       Install dependencies manually:"
        echo "         Debian/Ubuntu: sudo apt-get install $APT_DEPS"
        echo "         Fedora:        sudo dnf install $DNF_DEPS"
        echo "         Arch:          sudo pacman -S $PACMAN_DEPS"
        exit 1
    fi
fi

# CI cache: if the final artifact is already in place (restored from
# actions/cache), skip the whole build. --clean forces a rebuild.
# Runs AFTER the dep install above: a restored prefix still needs the
# system runtime libs (libva-drm2, libvdpau1, ...) present for
# linuxdeploy's ldd pass; apt is a no-op when they're already installed.
if [ "${CLEAN}" -eq 0 ] && [ -f "${CODEC_PREFIX}/lib/libavcodec.so.63" ]; then
    echo "==> ${CODEC_PREFIX}/lib/libavcodec.so.63 present — skipping build"
    exit 0
fi

echo "==> Preflight checks"

# Collect ALL missing deps up front and report them in one shot, so you
# install everything in a single command (no more "fix one, re-run, find
# the next one missing" loop).
MISSING_TOOLS=()
for tool in git make gcc nasm pkg-config; do
    command -v "$tool" >/dev/null 2>&1 || MISSING_TOOLS+=("$tool")
done

# x264 is built from source below (static-only), so it is not a preflight
# dependency - only the distro-provided dav1d/aom are checked here.
MISSING_LIBS=()
pkg-config --exists dav1d 2>/dev/null || MISSING_LIBS+=("dav1d")
pkg-config --exists aom   2>/dev/null || MISSING_LIBS+=("aom")

if [ ${#MISSING_TOOLS[@]} -gt 0 ] || [ ${#MISSING_LIBS[@]} -gt 0 ]; then
    echo "ERROR: missing dependencies — install ALL of these at once:"
    if [ ${#MISSING_TOOLS[@]} -gt 0 ]; then echo "  build tools:   ${MISSING_TOOLS[*]}"; fi
    if [ ${#MISSING_LIBS[@]}  -gt 0 ]; then echo "  dev libraries: ${MISSING_LIBS[*]}"; fi
    echo
    echo "One command to install everything:"
    echo "  Debian/Ubuntu: sudo apt-get install $APT_DEPS"
    echo "  Fedora:        sudo dnf install $DNF_DEPS"
    echo "  Arch:          sudo pacman -S $PACMAN_DEPS"
    echo
    echo "Tip: re-run with --install-deps to install these automatically."
    exit 1
fi

# Handle an existing deploy dir (CODEC_PREFIX). `make install` overwrites
# files, so reuse is usually fine — but a clean start is safer if the build
# config changed (e.g. a backend was added/removed). Ask interactively when
# possible; --clean / --reuse skip the prompt (CI-safe).
if [ -d "${CODEC_PREFIX}" ]; then
    if [ -t 0 ] && [ "${CLEAN}" -eq 0 ] && [ "${REUSE}" -eq 0 ]; then
        read -r -p "Deploy dir ${CODEC_PREFIX} exists. Reuse [R] or Delete & rebuild [D]? [R]: " _ans
        case "${_ans}" in
            [Dd]*) echo "==> Deleting deploy dir"; rm -rf "${CODEC_PREFIX}" ;;
            *)     echo "==> Reusing existing deploy dir" ;;
        esac
    elif [ "${CLEAN}" -eq 1 ]; then
        echo "==> Deleting deploy dir (--clean)"
        rm -rf "${CODEC_PREFIX}"
    else
        echo "==> Reusing existing deploy dir"
    fi
fi

# ---------------------------------------------------------------------------
# nv-codec-headers (ffnvcodec) for NVENC/NVDEC - built from source
# ---------------------------------------------------------------------------
# FFmpeg auto-detects NVENC via pkg-config (ffnvcodec.pc), but the headers are
# not in distro repos. Build them into CODEC_PREFIX (no root needed) so the
# configure below finds them through PKG_CONFIG_PATH. Non-fatal: if this fails
# the build still produces a working FFmpeg with libx264/VA-API H.264 encoding;
# only the NVENC fast path is lost.
NVCH_SRC="$(pwd)/nv-codec-headers-src"
if [ ! -f "${CODEC_PREFIX}/lib/pkgconfig/ffnvcodec.pc" ]; then
    echo "==> Building nv-codec-headers (NVENC/NVDEC headers)"
    if [ ! -d "${NVCH_SRC}/.git" ]; then
        # git.videolan.org no longer serves this repo (ls-remote: "repository
        # not found"); the FFmpeg org mirror on GitHub is the canonical home and
        # is what the pre-bundling ffmpegBuild.sh cloned from.
        git clone --depth 1 https://github.com/FFmpeg/nv-codec-headers.git "${NVCH_SRC}" \
            || echo "WARNING: could not clone nv-codec-headers; NVENC will be disabled."
    fi
    if [ -d "${NVCH_SRC}" ]; then
        make -C "${NVCH_SRC}" install PREFIX="${CODEC_PREFIX}" LIBDIR=lib \
            || echo "WARNING: nv-codec-headers install failed; NVENC will be disabled."
    fi
else
    echo "==> ffnvcodec.pc already in ${CODEC_PREFIX} (skipping nv-codec-headers)"
fi

# ---------------------------------------------------------------------------
# x264 (static-only) - the H.264 encoder for XTEngine's web transcoder
# ---------------------------------------------------------------------------
# Built from source and STATIC-ONLY on purpose. FFmpeg's --enable-libx264 puts
# "-lx264" on libavcodec's link line; when a shared libx264.so is reachable the
# linker records it as a DT_NEEDED entry, and any target machine that lacks it
# then fails to load libavcodec.so.63 outright. That removes the Qt FFmpeg
# backend and breaks ALL video playback, not just transcoding - and it is
# invisible in CI, because the build runner has x264 installed. (This is the
# same hazard the dav1d/aom staging in build.yml exists to handle; x264 just
# has a cheaper fix.) Building with --disable-shared leaves only libx264.a, so
# -lx264 resolves to the archive and x264 is baked into libavcodec with no new
# runtime dependency. --enable-pic is mandatory: the archive is linked into a
# shared library.
X264_TAG=stable
ORIG_PWD="$(pwd)"
X264_SRC="${ORIG_PWD}/x264-src"
if [ ! -f "${CODEC_PREFIX}/lib/libx264.a" ]; then
    echo "==> Building x264 ${X264_TAG} (static)"
    if [ ! -d "${X264_SRC}/.git" ]; then
        git clone --depth 1 --branch "${X264_TAG}" \
            https://code.videolan.org/videolan/x264.git "${X264_SRC}"
    fi
    cd "${X264_SRC}"
    # --disable-cli: the x264 CLI is not used (FFmpeg drives the library) and
    # it would pull in readline.
    make distclean >/dev/null 2>&1 || true
    ./configure --prefix="${CODEC_PREFIX}" \
        --enable-static \
        --disable-shared \
        --enable-pic \
        --disable-cli
    make -j"${JOBS}"
    make install
    cd "${ORIG_PWD}"
else
    echo "==> x264 already in ${CODEC_PREFIX} (skipping)"
fi

echo "==> FFmpeg source: ${FFMPEG_SRC} (tag ${FFMPEG_TAG})"
if [ ! -d "${FFMPEG_SRC}/.git" ]; then
    git clone https://git.ffmpeg.org/ffmpeg.git "${FFMPEG_SRC}"
fi
git -C "${FFMPEG_SRC}" fetch --tags origin
git -C "${FFMPEG_SRC}" checkout "${FFMPEG_TAG}"

BUILD_DIR="${FFMPEG_SRC}/build-av1"
echo "==> Configuring (prefix: ${CODEC_PREFIX})"
rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"
# Prepend CODEC_PREFIX's pkgconfig dir so configure finds ffnvcodec.pc (NVENC)
# when it was built above; system dav1d/aom/x264 remain findable (PKG_CONFIG_PATH
# is additive, it does not replace the default search path).
PKG_CONFIG_PATH="${CODEC_PREFIX}/lib/pkgconfig${PKG_CONFIG_PATH:+:${PKG_CONFIG_PATH}}" \
../configure --prefix="${CODEC_PREFIX}" \
    --enable-shared \
    --enable-gpl \
    --enable-libdav1d \
    --enable-libaom \
    --enable-libx264 \
    --enable-network \
    --disable-libpulse \
    --disable-doc
# NOTE: deliberately no --extra-ldflags="-Wl,-rpath,$ORIGIN/../lib" here.
#
# The ffmpeg CLI does need an RPATH to find the codec libs once it is staged
# into an AppImage (linuxdeploy only patches binaries reachable from the Qt
# app, so a hand-staged CLI gets none). But it cannot be set through FFmpeg's
# configure: the value is stored verbatim in ffbuild/config.mak and then handed
# to /bin/sh by make, which does NOT apply make's $$ -> $ conversion on that
# path. Verified empirically - "$ORIGIN" arrives as "/../lib" (the shell eats
# the variable) and "$$ORIGIN" arrives as "<pid>ORIGIN" ($$ is the shell's PID).
# Neither yields a usable RPATH.
#
# Transcoder::startTranscode() in XTEngine instead puts the lib dir on
# LD_LIBRARY_PATH for the child process, which works for every packaging
# target and does not depend on FFmpeg's build internals.

echo "==> Building with ${JOBS} jobs"
make -j"${JOBS}"
make install

echo "==> Verifying"
AVCODEC_LIB="$(ls "${CODEC_PREFIX}"/lib/libavcodec.so.63* 2>/dev/null | head -1)"
if [ -z "${AVCODEC_LIB}" ]; then
    echo "ERROR: libavcodec.so.63 not found in ${CODEC_PREFIX}/lib"
    exit 1
fi
if nm -D "${AVCODEC_LIB}" | grep -q dav1d; then
    echo "OK: AV1 (dav1d) decoder present in ${AVCODEC_LIB}"
else
    echo "ERROR: dav1d symbols missing from ${AVCODEC_LIB}"
    exit 1
fi

# x264 must be STATICALLY linked into libavcodec. A DT_NEEDED entry here would
# make libavcodec.so.63 unloadable on any target without libx264 installed,
# which kills the Qt FFmpeg backend and all video playback (see the x264
# section above). This is the check that catches a shared libx264 having been
# linked in by mistake - it would otherwise pass CI and fail on user machines.
if [ ! -f "${CODEC_PREFIX}/lib/libx264.a" ]; then
    echo "ERROR: ${CODEC_PREFIX}/lib/libx264.a missing - x264 was not built static."
    echo "       Re-run with --clean to rebuild x264."
    exit 1
fi
if readelf -d "${AVCODEC_LIB}" 2>/dev/null | grep -q 'libx264'; then
    echo "ERROR: libavcodec records a DT_NEEDED on libx264 - x264 must be static."
    echo "       A shared libx264 was linked in by mistake. Re-run with --clean."
    exit 1
fi
echo "OK: libx264 statically linked (no DT_NEEDED on libx264)"

# Report the H.264 encoders available for XTEngine's web transcoder. Expect at
# least libx264 (software) plus whatever hwaccel backends were auto-detected
# (h264_vaapi / h264_v4l2m2m / h264_nvenc).
#
# CODEC_PREFIX is a non-standard prefix, so the freshly built ffmpeg cannot
# resolve its own libav* dependencies unless the prefix is on the loader path.
# Without this the binary fails to start and every check below reports a false
# negative. (The packaged app sets this up itself via CODEC_LIB_DIR /
# LD_LIBRARY_PATH; this is only for the build-time self-check.)
FFMPEG_BIN="${CODEC_PREFIX}/bin/ffmpeg"
if [ -x "${FFMPEG_BIN}" ]; then
    LD_LIBRARY_PATH="${CODEC_PREFIX}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}" \
    export LD_LIBRARY_PATH
fi

echo "==> H.264 encoders in this build"
if [ -x "${FFMPEG_BIN}" ]; then
    H264ENC=$("${FFMPEG_BIN}" -hide_banner -encoders 2>/dev/null | grep -iE '\bh264' | awk '{print $2}' | tr '\n' ' ' | sed 's/ *$//')
    if [ -n "${H264ENC}" ]; then
        echo "OK: ${H264ENC}"
        if ! echo "${H264ENC}" | grep -q 'libx264'; then
            echo "ERROR: software H.264 encoder (libx264) missing from this build."
            echo "       XTEngine's web transcoder needs it. Re-run with --clean."
            exit 1
        fi
    else
        echo "WARNING: no H.264 encoders detected."
    fi
else
    echo "WARNING: ${FFMPEG_BIN} not found; skipping encoder check."
fi

# Report which hwaccel backends made it into the build (auto-detected by
# FFmpeg). This is the confirmation you were missing: if libva/libvdpau/
# vulkan weren't installed, the corresponding backend is silently skipped.
echo "==> Hwaccel backends in this build"
if [ -x "${FFMPEG_BIN}" ]; then
    HWACCELS=$("${FFMPEG_BIN}" -hwaccels 2>/dev/null | tail -n +2 | tr '\n' ' ' | sed 's/ *$//')
    if [ -n "${HWACCELS}" ]; then
        echo "OK: ${HWACCELS}"
    else
        echo "WARNING: no hwaccel backends detected."
        echo "         Install the dev packages (libva/libvdpau/libvulkan) and rebuild for GPU acceleration."
    fi
else
    echo "WARNING: ${FFMPEG_BIN} not found; skipping hwaccel check."
fi

# ---- Required-capability audit: the last thing this script prints ----
# The codec pack's contract is hardware transcoding (NVDEC/NVENC via
# ffnvcodec). A software-only ffmpeg must never enter the CI cache quietly:
# actions/cache saves on success, and a cache hit skips this script - and
# every warning in it - on all later runs. So a missing cuda hwaccel or
# h264_nvenc is fatal here, not a warning.
if [ ! -x "${FFMPEG_BIN}" ]; then
    echo "ERROR: ${FFMPEG_BIN} not found - cannot audit the build's capabilities."
    exit 1
fi
if ! "${FFMPEG_BIN}" -hide_banner -hwaccels 2>/dev/null | grep -qx 'cuda'; then
    echo "ERROR: cuda hwaccel missing - nv-codec-headers (ffnvcodec) did not make it"
    echo "       into this build (the clone/install above must have failed)."
    echo "       A software-only pack would be cached and silently reused by every"
    echo "       later run; refusing to produce one. Re-run with --clean."
    exit 1
fi
if ! "${FFMPEG_BIN}" -hide_banner -encoders 2>/dev/null | grep -q 'h264_nvenc'; then
    echo "ERROR: h264_nvenc encoder missing - ffnvcodec did not make it into this build."
    exit 1
fi
echo "OK: NVDEC/NVENC present (cuda hwaccel + h264_nvenc)"
# scale_cuda is performance, not contract: without it XTEngine falls back to
# software transcoding, which still works - loud warning, not a failure.
if "${FFMPEG_BIN}" -hide_banner -filters 2>/dev/null | grep -q 'scale_cuda'; then
    echo "OK: scale_cuda filter present (NVDEC->NVENC GPU scaling available)"
else
    echo "WARNING: scale_cuda filter NOT present - XTEngine will fall back to"
    echo "         software transcoding (cuda_llvm autodetect needs clang+NVPTX)."
fi

echo "==> Done. Codec libs: ${CODEC_PREFIX}/lib"
