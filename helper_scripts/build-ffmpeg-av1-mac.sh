#!/bin/bash
# ---------------------------------------------------------------------------
# Build a UNIVERSAL (arm64 + x86_64) FFmpeg n9.0.1 with AV1 (dav1d + libaom)
# for macOS, for the XTPlayer Qt FFmpeg media backend.
#
# The dylibs are dropped into XTPlayer.app/Contents/Frameworks/ BEFORE
# macdeployqt runs, so macdeployqt fixes up their install names and bundles
# them. VideoToolbox hwaccel is enabled automatically by FFmpeg on macOS.
#
# Build strategy:
#   dav1d:  built twice (arm64, x86_64) and lipo'd — meson has no fat mode.
#   aom:    CMake universal build (CMAKE_OSX_ARCHITECTURES).
#   x264:   built twice (arm64, x86_64), static-only, and lipo'd — its configure
#           has no universal mode and runs its test programs.
#   ffmpeg: built per-arch (arm64, x86_64) and lipo'd — no fat mode.
#
# Usage:   helper_scripts/build-ffmpeg-av1-mac.sh [--clean|--reuse]
# Env:     CODEC_PREFIX  install prefix (default: $HOME/git/ffmpeg-n9.0.1-av1-mac)
#          FFMPEG_SRC    FFmpeg source dir (default: $HOME/git/ffmpeg)
#          JOBS          parallel make jobs (default: nproc)
#
# CI-safe: never prompts; fails fast with install hints when deps are missing.
# ---------------------------------------------------------------------------
set -e

FFMPEG_TAG=n9.0.1
DAV1D_TAG=1.5.1
AOM_TAG=v3.15.2
X264_TAG=stable
FFMPEG_SRC="${FFMPEG_SRC:-${HOME}/git/ffmpeg}"
CODEC_PREFIX="${CODEC_PREFIX:-${HOME}/git/ffmpeg-n9.0.1-av1-mac}"
# A relative CODEC_PREFIX (e.g. from CI) is resolved against the current
# directory: FFmpeg's configure --prefix must be absolute.
case "$CODEC_PREFIX" in
    /*) ;;
    *) CODEC_PREFIX="$(pwd)/${CODEC_PREFIX}" ;;
esac
JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

CLEAN=0
REUSE=0
for arg in "$@"; do
    case "$arg" in
        --clean) CLEAN=1 ;;
        --reuse) REUSE=1 ;;
    esac
done

# CI cache: skip the whole build only when the COMPLETE artifact set is already
# in place (restored from actions/cache). Checking just libavcodec would let a
# partial/stale cache skip the build and then fail downstream on the ffmpeg CLI
# or libavdevice/libavfilter - so require every piece the workflow stages.
# --clean forces a rebuild.
if [ "${CLEAN}" -eq 0 ] \
   && [ -f "${CODEC_PREFIX}/lib/libavcodec.63.dylib" ] \
   && [ -f "${CODEC_PREFIX}/lib/libavdevice.63.dylib" ] \
   && [ -f "${CODEC_PREFIX}/lib/libavfilter.12.dylib" ] \
   && [ -f "${CODEC_PREFIX}/bin/ffmpeg" ]; then
    echo "==> ${CODEC_PREFIX} complete (libs + ffmpeg CLI) present — skipping build"
    exit 0
fi

echo "==> Preflight checks"

MISSING_TOOLS=()
for tool in git make nasm pkg-config xcrun lipo meson ninja; do
    command -v "$tool" >/dev/null 2>&1 || MISSING_TOOLS+=("$tool")
done
if [ ${#MISSING_TOOLS[@]} -gt 0 ]; then
    echo "ERROR: missing dependencies: ${MISSING_TOOLS[*]}"
    echo "Install them:  brew install nasm meson ninja"
    exit 1
fi

# Handle an existing deploy dir (CODEC_PREFIX).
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

WORKDIR="$(pwd)"
DAV1D_SRC="${WORKDIR}/dav1d-src"
AOM_SRC="${WORKDIR}/aom-src"
X264_SRC="${WORKDIR}/x264-src"

# ---------------------------------------------------------------------------
# dav1d (two native builds + lipo)
# ---------------------------------------------------------------------------
if [ ! -f "${CODEC_PREFIX}/lib/libdav1d.dylib" ]; then
    echo "==> Building dav1d ${DAV1D_TAG} (arm64 + x86_64)"
    if [ ! -d "${DAV1D_SRC}/.git" ]; then
        git clone --depth 1 --branch "${DAV1D_TAG}" \
            https://code.videolan.org/videolan/dav1d.git "${DAV1D_SRC}"
    fi
    for arch in arm64 x86_64; do
        echo "==> dav1d: ${arch}"
        rm -rf "${WORKDIR}/dav1d-build-${arch}"
        # Pin cpu_family via a cross file: on Apple Silicon runners,
        # `cc -dumpmachine` reports arm64 even with -arch x86_64, which
        # makes meson compile the ARM asm into the x86_64 slice.
        case "${arch}" in
            arm64)  cpu=aarch64 ;;
            x86_64) cpu=x86_64 ;;
        esac
        cat > "${WORKDIR}/dav1d-${arch}.txt" <<EOF
[binaries]
c = 'cc'
cpp = 'c++'
ar = 'ar'
strip = 'strip'
[host_machine]
system = 'darwin'
cpu_family = '${cpu}'
cpu = '${cpu}'
endian = 'little'
EOF
        CFLAGS="-arch ${arch}" CXXFLAGS="-arch ${arch}" \
        meson setup "${WORKDIR}/dav1d-build-${arch}" "${DAV1D_SRC}" \
            --cross-file="${WORKDIR}/dav1d-${arch}.txt" \
            --prefix="${WORKDIR}/dav1d-prefix-${arch}" --libdir=lib \
            -Denable_asm=true -Denable_docs=false
        ninja -C "${WORKDIR}/dav1d-build-${arch}" -j"${JOBS}"
        ninja -C "${WORKDIR}/dav1d-build-${arch}" install
    done
    mkdir -p "${CODEC_PREFIX}/lib" "${CODEC_PREFIX}/include"
    lipo -create -output "${CODEC_PREFIX}/lib/libdav1d.dylib" \
        "${WORKDIR}/dav1d-prefix-arm64/lib/libdav1d.dylib" \
        "${WORKDIR}/dav1d-prefix-x86_64/lib/libdav1d.dylib"
    cp -R "${WORKDIR}/dav1d-prefix-arm64/include/." "${CODEC_PREFIX}/include/"
    # dav1d's .pc from the per-arch prefixes points at the wrong prefix;
    # write one that points at the merged universal prefix.
    mkdir -p "${CODEC_PREFIX}/lib/pkgconfig"
    cat > "${CODEC_PREFIX}/lib/pkgconfig/dav1d.pc" <<EOF
prefix=${CODEC_PREFIX}
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: dav1d
Description: AV1 decoding library
Version: ${DAV1D_TAG}
Libs: -L\${libdir} -ldav1d
Cflags: -I\${includedir}
EOF
else
    echo "==> dav1d already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# aom (CMake universal)
# ---------------------------------------------------------------------------
if [ ! -f "${CODEC_PREFIX}/lib/libaom.dylib" ]; then
    echo "==> Building aom ${AOM_TAG} (universal)"
    if [ ! -d "${AOM_SRC}/.git" ]; then
        git clone --depth 1 --branch "${AOM_TAG}" \
            https://aomedia.googlesource.com/aom "${AOM_SRC}"
    fi
    # aom's CMake enables NEON intrinsics whenever arm64 is in the arch
    # list, so a single universal build compiles NEON C for x86_64 and
    # fails. Build per-arch (each picks its own intrinsics) and lipo.
    # AOM_TARGET_CPU must be pinned too: aom auto-detects from
    # CMAKE_SYSTEM_PROCESSOR, which is the HOST cpu (arm64 on Apple
    # Silicon) even when cross-building the x86_64 slice.
    for arch in arm64 x86_64; do
        rm -rf "${WORKDIR}/aom-build-${arch}"
        cmake -S "${AOM_SRC}" -B "${WORKDIR}/aom-build-${arch}" \
            -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_SHARED_LIBS=ON \
            -DCMAKE_OSX_ARCHITECTURES="${arch}" \
            -DAOM_TARGET_CPU="${arch}" \
            -DCMAKE_INSTALL_PREFIX="${WORKDIR}/aom-prefix-${arch}"
        cmake --build "${WORKDIR}/aom-build-${arch}" -j"${JOBS}"
        cmake --install "${WORKDIR}/aom-build-${arch}"
    done
    mkdir -p "${CODEC_PREFIX}/lib" "${CODEC_PREFIX}/include"
    lipo -create -output "${CODEC_PREFIX}/lib/libaom.dylib" \
        "${WORKDIR}/aom-prefix-arm64/lib/libaom.dylib" \
        "${WORKDIR}/aom-prefix-x86_64/lib/libaom.dylib"
    cp -R "${WORKDIR}/aom-prefix-arm64/include/." "${CODEC_PREFIX}/include/"
    # aom's .pc from the per-arch prefixes points at the wrong prefix;
    # write one that points at the merged universal prefix.
    mkdir -p "${CODEC_PREFIX}/lib/pkgconfig"
    cat > "${CODEC_PREFIX}/lib/pkgconfig/aom.pc" <<EOF
prefix=${CODEC_PREFIX}
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: aom
Description: AV1 encoding and decoding library
Version: ${AOM_TAG#v}
Libs: -L\${libdir} -laom
Cflags: -I\${includedir}
EOF
else
    echo "==> aom already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# x264 (universal, static-only) - the H.264 encoder for the web transcode
# ---------------------------------------------------------------------------
# STATIC-ONLY on purpose. FFmpeg's --enable-libx264 puts "-lx264" on
# libavcodec's link line; a shared libx264.dylib would leave libavcodec.63.dylib
# with a dylib reference that then has to be shipped AND rewritten with
# install_name_tool into the bundle (the same dance dav1d/aom need). With only
# libx264.a present, -lx264 resolves to the archive and x264 is baked into
# libavcodec with no new runtime dependency at all.
#
# x264's configure has no universal mode and detects the target arch from
# `config.guess` (the BUILD machine) unless --host is given, so each arch is
# built separately with CC="cc -arch <arch>" and --host=<arch>-apple-darwin
# pinned, then the two archives are lipo'd together - the same strategy dav1d
# uses. x264 generates its Makefile in-source, so the arches are built
# sequentially and each archive is copied out before the tree is cleaned for
# the next one. (configure's cc_check probes only compile/link - they never
# RUN - so cross-compiling the x86_64 slice on an arm64 runner needs no
# Rosetta.) If this section ever fails on CI, the fallback is to drop it and
# let FFmpeg's built-in h264_videotoolbox encoder serve as the H.264 path on
# macOS (it needs no external library).
if [ ! -f "${CODEC_PREFIX}/lib/libx264.a" ]; then
    echo "==> Building x264 ${X264_TAG} (universal, static)"
    if [ ! -d "${X264_SRC}/.git" ]; then
        git clone --depth 1 --branch "${X264_TAG}" \
            https://code.videolan.org/videolan/x264.git "${X264_SRC}"
    fi
    cd "${X264_SRC}"
    for arch in arm64 x86_64; do
        echo "==> x264: ${arch}"
        make distclean >/dev/null 2>&1 || true
        # x264's configure picks the target arch from `config.guess` (the BUILD
        # machine) when no --host is given: on an Apple Silicon runner that is
        # arm64 even while cross-compiling the x86_64 slice. It then defines
        # ARCH_AARCH64 and appends `-arch arm64` to CFLAGS, so the AArch64-only
        # vector code in common/rectangle.h gets compiled in x86_64 mode and dies
        # with "use of undeclared identifier 'v4si'". Pin --host per slice so
        # configure detects the right ARCH. (x264's cc_check only compiles/links
        # its probes - it never RUNS them - so cross-compiling needs no Rosetta.)
        # --disable-asm for the x86_64 slice keeps it off nasm/macho64 (the C
        # fallback is fully functional); the arm64 slice keeps full NEON asm.
        _x264_extra=""
        [ "$arch" = "x86_64" ] && _x264_extra="--disable-asm"
        CC="cc -arch ${arch}" \
        CFLAGS="-arch ${arch} -O3" \
        ./configure --prefix="${WORKDIR}/x264-prefix-${arch}" \
            --host="${arch}-apple-darwin" \
            --disable-shared \
            --enable-static \
            --enable-pic \
            --disable-cli \
            ${_x264_extra}
        make -j"${JOBS}"
        make install
        # x264 installs into ${prefix}/lib (its configure default is
        # ${exec_prefix}/lib); do NOT pass --libdir=lib here - x264 uses an
        # explicit --libdir verbatim without joining it to the prefix, so a
        # relative value installs into the source tree instead.
        cp "${WORKDIR}/x264-prefix-${arch}/lib/libx264.a" "${WORKDIR}/libx264-${arch}.a"
    done
    make distclean >/dev/null 2>&1 || true
    mkdir -p "${CODEC_PREFIX}/lib" "${CODEC_PREFIX}/include"
    lipo -create -output "${CODEC_PREFIX}/lib/libx264.a" \
        "${WORKDIR}/libx264-arm64.a" "${WORKDIR}/libx264-x86_64.a"
    # x264's own .pc points at the per-arch prefix; write one for the merged
    # universal prefix so FFmpeg's configure finds it via PKG_CONFIG_LIBDIR.
    mkdir -p "${CODEC_PREFIX}/lib/pkgconfig"
    cat > "${CODEC_PREFIX}/lib/pkgconfig/x264.pc" <<EOF
prefix=${CODEC_PREFIX}
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: x264
Description: H.264 (MPEG-4 Part 10/AVC) encoder
Version: ${X264_TAG}
Libs: -L\${libdir} -lx264
Cflags: -I\${includedir}
EOF
    # Headers: take whichever slice installed them (the C headers are arch-independent).
    for arch in arm64 x86_64; do
        if [ -d "${WORKDIR}/x264-prefix-${arch}/include" ]; then
            cp -R "${WORKDIR}/x264-prefix-${arch}/include/." "${CODEC_PREFIX}/include/"
            break
        fi
    done
    cd "${WORKDIR}"
else
    echo "==> x264 already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# FFmpeg n9.0.1 (universal)
# ---------------------------------------------------------------------------
echo "==> FFmpeg source: ${FFMPEG_SRC} (tag ${FFMPEG_TAG})"
if [ ! -d "${FFMPEG_SRC}/.git" ]; then
    git clone --depth 1 --branch "${FFMPEG_TAG}" \
        https://git.ffmpeg.org/ffmpeg.git "${FFMPEG_SRC}"
fi
git -C "${FFMPEG_SRC}" fetch --tags origin 2>/dev/null || true
git -C "${FFMPEG_SRC}" checkout "${FFMPEG_TAG}"

# FFmpeg's configure has no universal mode: build each arch against the
# universal dav1d/aom, then lipo the dylibs together.
for arch in arm64 x86_64; do
    BUILD_DIR="${FFMPEG_SRC}/build-av1-mac-${arch}"
    echo "==> Configuring ${arch} (prefix: ${WORKDIR}/ffmpeg-prefix-${arch})"
    rm -rf "${BUILD_DIR}"
    mkdir -p "${BUILD_DIR}"
    cd "${BUILD_DIR}"
    PKG_CONFIG_PATH="${CODEC_PREFIX}/lib/pkgconfig" \
    PKG_CONFIG_LIBDIR="${CODEC_PREFIX}/lib/pkgconfig" \
    CFLAGS="-arch ${arch}" CXXFLAGS="-arch ${arch}" LDFLAGS="-arch ${arch}" \
    ../configure --prefix="${WORKDIR}/ffmpeg-prefix-${arch}" \
        --arch="${arch}" \
        --enable-shared \
        --enable-gpl \
        --enable-libdav1d \
        --enable-libaom \
        --enable-libx264 \
        --enable-network \
        --disable-doc
    # NOTE: no --extra-ldflags rpath here. XTEngine's Transcoder puts the lib
    #   dir on LD_LIBRARY_PATH for the ffmpeg child process, which covers the
    #   bundle layout without relying on linker-flag escaping (see the x64
    #   script for the details).

    echo "==> Building ${arch} with ${JOBS} jobs"
    make -j"${JOBS}"
    make install

    # FFmpeg stamps darwin dylibs with the BUILD DIR's absolute path as the
    # install name (and as the cross-references between its own libs).
    # Rewrite to @rpath so the app bundle is self-contained and macdeployqt
    # can resolve them (left as-is, the DMG references /Users/runner/...
    # paths that don't exist on the user's Mac and dyld refuses to launch).
    FF_PREFIX_DIR="${WORKDIR}/ffmpeg-prefix-${arch}"
    # libavdevice/libavfilter are normalized too: the ffmpeg CLI (web transcoder)
    # links them, and like the five core libs they get stamped with an absolute
    # build path that must become @rpath. Guarded with [ -f ] so a config that
    # drops them degrades loudly at the lipo/verify step instead of here.
    _ff_libs="libavcodec.63 libavformat.63 libavutil.61 libswscale.10 libswresample.7 libavdevice.63 libavfilter.12"
    for lib in ${_ff_libs}; do
        [ -f "${FF_PREFIX_DIR}/lib/${lib}.dylib" ] || continue
        install_name_tool -id "@rpath/${lib}.dylib" "${FF_PREFIX_DIR}/lib/${lib}.dylib"
    done
    for lib in ${_ff_libs}; do
        [ -f "${FF_PREFIX_DIR}/lib/${lib}.dylib" ] || continue
        for other in ${_ff_libs}; do
            [ "$lib" = "$other" ] && continue
            [ -f "${FF_PREFIX_DIR}/lib/${other}.dylib" ] || continue
            install_name_tool -change "${FF_PREFIX_DIR}/lib/${other}.dylib" \
                "@rpath/${other}.dylib" "${FF_PREFIX_DIR}/lib/${lib}.dylib" 2>/dev/null || true
        done
    done
done
cd "${WORKDIR}"

echo "==> Lipo'ing FFmpeg dylibs into ${CODEC_PREFIX}"
mkdir -p "${CODEC_PREFIX}/lib" "${CODEC_PREFIX}/include" "${CODEC_PREFIX}/bin"
# FFmpeg's darwin SLIBNAME_WITH_MAJOR is lib<name>.<major>.dylib (SLIBPREF=lib).
# libavdevice/libavfilter are included because XTEngine's web transcoder ships
# the ffmpeg CLI, which links them (the Qt FFmpeg backend does not). Their
# install names + absolute refs were normalized to @rpath per-arch above; the
# workflow's Package DMG step restages them into the bundle.
for lib in libavcodec.63 libavformat.63 libavutil.61 libswscale.10 libswresample.7 libavdevice.63 libavfilter.12; do
    lipo -create -output "${CODEC_PREFIX}/lib/${lib}.dylib" \
        "${WORKDIR}/ffmpeg-prefix-arm64/lib/${lib}.dylib" \
        "${WORKDIR}/ffmpeg-prefix-x86_64/lib/${lib}.dylib"
done
# ffmpeg CLI (universal): the web-transcoder binary. The workflow stages it into
# Contents/MacOS/ and rewrites its absolute dylib refs to @rpath there. FFmpeg's
# `make install` puts it at ${prefix}/bin/ffmpeg per arch.
lipo -create -output "${CODEC_PREFIX}/bin/ffmpeg" \
    "${WORKDIR}/ffmpeg-prefix-arm64/bin/ffmpeg" \
    "${WORKDIR}/ffmpeg-prefix-x86_64/bin/ffmpeg"
cp -R "${WORKDIR}/ffmpeg-prefix-arm64/include/." "${CODEC_PREFIX}/include/"

# ---------------------------------------------------------------------------
# Verify
# ---------------------------------------------------------------------------
AVCODEC_LIB="${CODEC_PREFIX}/lib/libavcodec.63.dylib"
if [ ! -f "${AVCODEC_LIB}" ]; then
    echo "ERROR: libavcodec.63.dylib not found in ${CODEC_PREFIX}/lib"
    exit 1
fi
archs="$(lipo -archs "${AVCODEC_LIB}")"
if [[ "${archs}" == *arm64* && "${archs}" == *x86_64* ]]; then
    echo "OK: libavcodec.63.dylib is universal (${archs})"
else
    echo "ERROR: libavcodec.63.dylib is NOT universal: ${archs}"
    exit 1
fi
if nm -gU "${AVCODEC_LIB}" 2>/dev/null | grep -q dav1d || \
   otool -L "${AVCODEC_LIB}" | grep -q libdav1d; then
    echo "OK: AV1 (dav1d) decoder present in libavcodec.63.dylib"
else
    echo "ERROR: dav1d missing from libavcodec.63.dylib"
    exit 1
fi

# x264 must be STATICALLY linked. A libx264 dylib reference would have to be
# shipped into the bundle AND rewritten with install_name_tool (the dav1d/aom
# dance); static linking avoids that entirely. Verify both halves: no dylib
# reference, and the encoder actually compiled in.
if [ ! -f "${CODEC_PREFIX}/lib/libx264.a" ]; then
    echo "ERROR: libx264.a missing from ${CODEC_PREFIX}/lib"
    exit 1
fi
if otool -L "${AVCODEC_LIB}" 2>/dev/null | grep -qi 'libx264'; then
    echo "ERROR: libavcodec.63.dylib references libx264 - x264 must be static."
    exit 1
fi
# `make install` may strip the dylib, and x264 is linked in with hidden
# visibility, so nm cannot see it either way. The encoder's name strings
# survive stripping - grep the binary instead (as the Windows script does).
if strings "${AVCODEC_LIB}" 2>/dev/null | grep -q 'libx264'; then
    echo "OK: H.264 (libx264) encoder statically linked into libavcodec.63.dylib"
else
    echo "ERROR: libx264 strings missing from libavcodec.63.dylib"
    exit 1
fi
# ---- Required-capability audit: the last thing this script prints ----
# On macOS the hardware path is VideoToolbox (system framework, autodetected
# by FFmpeg - no nv-codec-headers / NVENC involved). Both the vt hwaccel and
# the h264_videotoolbox encoder live in libavcodec's videotoolbox.c, so the
# encoder's name string in the dylib proves both made it in (strings, not nm:
# the dylib is stripped - same reasoning as the libx264 check above). A build
# without VT is not a usable mac pack, and a CI cache hit would skip this
# audit on later runs, so its absence is fatal.
if strings "${AVCODEC_LIB}" 2>/dev/null | grep -q 'h264_videotoolbox'; then
    echo "OK: VideoToolbox present (videotoolbox hwaccel + h264_videotoolbox)"
else
    echo "ERROR: no h264_videotoolbox strings in ${AVCODEC_LIB} - VideoToolbox did"
    echo "       not make it into this build; refusing to produce a pack that cannot"
    echo "       hardware-transcode."
    exit 1
fi

# The web transcoder ships the ffmpeg CLI + the libavdevice/libavfilter it links
# (the Qt FFmpeg backend does not). The workflow's Package DMG step stages all
# three and hard-fails if any is missing, so verify here too - a missing piece
# would otherwise only surface after the (slow) DMG build.
for _f in "${CODEC_PREFIX}/bin/ffmpeg" \
          "${CODEC_PREFIX}/lib/libavdevice.63.dylib" \
          "${CODEC_PREFIX}/lib/libavfilter.12.dylib"; do
    [ -f "${_f}" ] || { echo "ERROR: ${_f} missing (web transcoder needs it)"; exit 1; }
done
echo "OK: ffmpeg CLI + libavdevice/libavfilter present in ${CODEC_PREFIX}"

echo "==> Done. Codec libs: ${CODEC_PREFIX}/lib"

