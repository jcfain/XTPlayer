#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Cross-build FFmpeg n9.0.1 with AV1 (dav1d + libaom) for Windows x86_64
# (MinGW), for the XTPlayer Qt FFmpeg media backend.
#
# Runs on a Windows machine (CI: windows-latest, via Git Bash). Uses Qt's
# bundled MinGW 13.1.0 toolchain (the same one that builds the app) as the
# cross compiler, so the DLLs match the app's ABI.
#
# Produces avcodec-63.dll, avformat-63.dll, avutil-61.dll, swscale-10.dll,
# swresample-7.dll + libdav1d.dll + libaom.dll (all in $CODEC_PREFIX/bin -
# meson and CMake install Windows DLLs into bindir; import libs + .pc files
# go to $CODEC_PREFIX/lib). Note: meson+gcc names the dav1d DLL libdav1d.dll
# and CMake+MinGW names the aom DLL libaom.dll (lib prefix), and the import
# libs embed those names, so avcodec-63.dll imports "libdav1d.dll" and
# "libaom.dll" - the DLLs must keep the lib prefix at runtime.
# Drop them NEXT TO XTPlayer.exe: the Windows DLL search
# finds the exe directory first, so they replace the AV1-less FFmpeg DLLs
# bundled by Qt automatically (no launcher needed; absent DLLs = old
# behavior, automatic fallback).
#
# H.264 encoding: libx264 is cross-built from source (MinGW has no x264 dev
# package) and enabled with --enable-gpl, plus NVENC via nv-codec-headers
# (header-only, built from source). This is what XTEngine's server-side web
# transcode (/transcode/<path>) encodes to, for browsers that cannot play the
# source codec (HEVC video, DTS audio, ...).
#
# Usage:   helper_scripts/build-ffmpeg-av1-win.sh [--clean|--reuse]
# Env:     CODEC_PREFIX  install prefix (default: $HOME/git/ffmpeg-n9.0.1-av1-win)
#          FFMPEG_SRC    FFmpeg source dir (default: $HOME/git/ffmpeg)
#          MINGW_PREFIX  MinGW root (default: $HOME/Qt/Tools/mingw1310_64)
#          JOBS          parallel make jobs (default: 4)
#
# CI-safe: never prompts; fails fast with install hints when deps are missing.
# ---------------------------------------------------------------------------
set -e

FFMPEG_TAG=n9.0.1
DAV1D_TAG=1.5.1
AOM_TAG=v3.15.2
X264_TAG=stable
FFMPEG_SRC="${FFMPEG_SRC:-${HOME}/git/ffmpeg}"
CODEC_PREFIX="${CODEC_PREFIX:-${HOME}/git/ffmpeg-n9.0.1-av1-win}"
# A relative CODEC_PREFIX (e.g. from CI) is resolved against the current
# directory: FFmpeg's configure --prefix must be absolute.
case "$CODEC_PREFIX" in
    /*) ;;
    *) CODEC_PREFIX="$(pwd)/${CODEC_PREFIX}" ;;
esac
MINGW_PREFIX="${MINGW_PREFIX:-${HOME}/Qt/Tools/mingw1310_64}"
# GitHub Actions injects env vars in Windows form (D:\a\...); Git Bash needs
# POSIX form (/d/a/...) for [ -e ] / PATH lookups. Normalize if necessary.
case "$MINGW_PREFIX" in
    [A-Za-z]:\\*|[A-Za-z]:/*)
        if command -v cygpath >/dev/null 2>&1; then
            MINGW_PREFIX="$(cygpath -u "$MINGW_PREFIX")"
        fi
        ;;
esac
JOBS="${JOBS:-4}"
XP=x86_64-w64-mingw32
export PATH="${MINGW_PREFIX}/bin:$PATH"

# FFmpeg's configure derives ${XP}-nm, ${XP}-ar, ${XP}-ranlib,
# ${XP}-dlltool, ${XP}-strip and ${XP}-pkg-config from --cross-prefix.
# Qt's MinGW ships the binutils as ${XP}-gcc-* wrappers (no plain
# ${XP}-nm), and doesn't ship dlltool/strip at all - copy them under the
# expected names, falling back to MSYS2's native MinGW binutils. MSYS2
# installs the prefixed tools under /mingw64/${XP}/bin/ (the unprefixed
# ones in /mingw64/bin are useless to FFmpeg, which wants the ${XP}-
# prefix). Safe to copy: native Win32 (unlike pkg-config.exe, which needs
# msys-2.0.dll).
for tool in ar nm ranlib dlltool strip; do
    if [ ! -e "${MINGW_PREFIX}/bin/${XP}-${tool}.exe" ]; then
        if [ -e "${MINGW_PREFIX}/bin/${XP}-gcc-${tool}.exe" ]; then
            cp "${MINGW_PREFIX}/bin/${XP}-gcc-${tool}.exe" "${MINGW_PREFIX}/bin/${XP}-${tool}.exe"
        elif [ -e "/c/msys64/mingw64/${XP}/bin/${tool}.exe" ]; then
            cp "/c/msys64/mingw64/${XP}/bin/${tool}.exe" "${MINGW_PREFIX}/bin/${XP}-${tool}.exe"
        fi
    fi
done
# x264's configure endian test runs ${STRINGS} (default ${cross_prefix}strings
# = ${XP}-strings) over a conftest object; without it the test dies with
# "endian test failed". Unlike ar/nm/dlltool/strip, MSYS2's binutils ships
# strings ONLY unprefixed in /mingw64/bin (the /mingw64/${XP}/bin dir the loop
# above uses has no strings), so copy that one under the prefixed name. Its
# runtime DLL deps are the same four the loop below copies for dlltool/strip.
if [ ! -e "${MINGW_PREFIX}/bin/${XP}-strings.exe" ] \
   && [ -e "/c/msys64/mingw64/bin/strings.exe" ]; then
    cp "/c/msys64/mingw64/bin/strings.exe" "${MINGW_PREFIX}/bin/${XP}-strings.exe"
fi
# The MSYS2-copied tools (dlltool, strip, strings) are native Win32, but their
# runtime DLL deps (libintl-8, libz-1, libzstd, libwinpthread-1 - all
# declared deps of the binutils package) live in /c/msys64/mingw64/bin/,
# NOT in Qt's MinGW bin dir - without them next to the exe the tools fail
# to start with 0xC0000135 (STATUS_DLL_NOT_FOUND). Copy them (all small,
# native Win32). FFmpeg itself is built without zlib, so none of these are
# needed by the shipped FFmpeg DLLs - they only serve the build tools.
for dll in libwinpthread-1.dll libintl-8.dll libz-1.dll libzstd.dll; do
    if [ ! -e "${MINGW_PREFIX}/bin/${dll}" ] && [ -e "/c/msys64/mingw64/bin/${dll}" ]; then
        cp "/c/msys64/mingw64/bin/${dll}" "${MINGW_PREFIX}/bin/"
    fi
done
# pkg-config: a COPIED pkg-config.exe does not work from Qt's MinGW bin dir
# (it cannot find its msys-2.0.dll there), so install a wrapper that delegates
# to the MSYS2 cross pkg-config in its native location. MSYS2 does not convert
# POSIX paths in environment variables, so convert PKG_CONFIG_PATH/LIBDIR.
rm -f "${MINGW_PREFIX}/bin/${XP}-pkg-config.exe"
cat > "${MINGW_PREFIX}/bin/${XP}-pkg-config" <<'EOF'
#!/usr/bin/env bash
[ -n "${PKG_CONFIG_PATH:-}" ]   && export PKG_CONFIG_PATH="$(cygpath -m "${PKG_CONFIG_PATH}")"
[ -n "${PKG_CONFIG_LIBDIR:-}" ] && export PKG_CONFIG_LIBDIR="$(cygpath -m "${PKG_CONFIG_LIBDIR}")"
exec /c/msys64/mingw64/bin/x86_64-w64-mingw32-pkg-config.exe "$@"
EOF
chmod +x "${MINGW_PREFIX}/bin/${XP}-pkg-config"
# makedef (FFmpeg's compat/windows/makedef) builds a temporary import
# library with `lib.exe` and dumps its symbols with `dumpbin.exe` -
# neither ships with Qt's MinGW. But if AR/NM are set it uses
# `$AR rcs` / `$NM --defined-only -g` instead, so point them at the
# cross tools (copied above) and the MSVC tools are never needed.
export AR="${XP}-ar"
export NM="${XP}-nm"

CLEAN=0
REUSE=0
for arg in "$@"; do
    case "$arg" in
        --clean) CLEAN=1 ;;
        --reuse) REUSE=1 ;;
    esac
done

# CI cache: if the final artifact is already in place (restored from
# actions/cache), skip the whole build. --clean forces a rebuild.
if [ "${CLEAN}" -eq 0 ] && [ -f "${CODEC_PREFIX}/bin/avcodec-63.dll" ]; then
    echo "==> ${CODEC_PREFIX}/bin/avcodec-63.dll present — skipping build"
    exit 0
fi

echo "==> Preflight checks"

MISSING_TOOLS=()
for tool in git make nasm meson ninja cmake; do
    command -v "$tool" >/dev/null 2>&1 || MISSING_TOOLS+=("$tool")
done
[ -x "${MINGW_PREFIX}/bin/${XP}-gcc.exe" ] || MISSING_TOOLS+=("${MINGW_PREFIX} (MinGW toolchain)")
command -v "${XP}-nm" >/dev/null 2>&1 || MISSING_TOOLS+=("${XP}-nm (cross binutils)")
command -v "${XP}-pkg-config" >/dev/null 2>&1 || MISSING_TOOLS+=("${XP}-pkg-config (install mingw-w64-x86_64-pkg-config)")

if [ ${#MISSING_TOOLS[@]} -gt 0 ]; then
    echo "ERROR: missing dependencies: ${MISSING_TOOLS[*]}"
    echo "Install them (GitHub windows-latest):"
    echo "  choco install nasm -y"
    echo "  pip install meson ninja"
    echo "  (MinGW comes with the Qt installer: Tools/mingw1310_64)"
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
NVCH_SRC="${WORKDIR}/nv-codec-headers-src"
# MSYS2 make (4.x) understands POSIX /c/... paths; the default `make` on
# the runner is GnuWin32 3.81 (native Win32). Defined here because the codec
# builds below all use it.
MAKE=/c/msys64/usr/bin/make.exe
[ -x "${MAKE}" ] || MAKE=make

# ---------------------------------------------------------------------------
# dav1d (cross, meson)
# ---------------------------------------------------------------------------
# meson (gcc cross) installs the DLL into BINDIR on Windows as
# libdav1d.dll (the import lib libdav1d.dll.a and dav1d.pc go to libdir).
# The import lib embeds the name "libdav1d.dll", so avcodec-63.dll imports
# that name - the DLL must keep the lib prefix at runtime.
if [ ! -f "${CODEC_PREFIX}/bin/libdav1d.dll" ] && [ ! -f "${CODEC_PREFIX}/bin/dav1d.dll" ]; then
    echo "==> Building dav1d ${DAV1D_TAG} (${XP})"
    if [ ! -d "${DAV1D_SRC}/.git" ]; then
        git clone --depth 1 --branch "${DAV1D_TAG}" \
            https://code.videolan.org/videolan/dav1d.git "${DAV1D_SRC}"
    fi
    cat > "${WORKDIR}/dav1d-mingw.txt" <<EOF
[binaries]
c = '${XP}-gcc'
cpp = '${XP}-g++'
ar = '${XP}-gcc-ar'
strip = '${XP}-strip'
[host_machine]
system = 'windows'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
EOF
    rm -rf "${WORKDIR}/dav1d-build"
    meson setup "${WORKDIR}/dav1d-build" "${DAV1D_SRC}" \
        --prefix="${CODEC_PREFIX}" --libdir=lib \
        --cross-file="${WORKDIR}/dav1d-mingw.txt" \
        -Denable_asm=true -Denable_docs=false
    ninja -C "${WORKDIR}/dav1d-build" -j"${JOBS}"
    ninja -C "${WORKDIR}/dav1d-build" install
    # Fallback: if the DLL landed in lib/ (older meson layout), copy it to
    # bin/ so verify + packaging have one canonical location. Print the
    # layout for diagnostics.
    for _dll in libdav1d.dll dav1d.dll; do
        if [ ! -f "${CODEC_PREFIX}/bin/${_dll}" ] && [ -f "${CODEC_PREFIX}/lib/${_dll}" ]; then
            cp "${CODEC_PREFIX}/lib/${_dll}" "${CODEC_PREFIX}/bin/"
        fi
    done
    echo "==> ${CODEC_PREFIX}/bin: $(ls "${CODEC_PREFIX}/bin" 2>/dev/null | tr '\n' ' ')"
    echo "==> ${CODEC_PREFIX}/lib: $(ls "${CODEC_PREFIX}/lib" 2>/dev/null | tr '\n' ' ')"
else
    echo "==> dav1d already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# aom (cross, CMake MinGW Makefiles)
# ---------------------------------------------------------------------------
# CMake+MinGW names the aom DLL libaom.dll (lib prefix) and installs it into
# BINDIR; the import lib libaom.dll.a embeds that name, so avcodec-63.dll
# imports "libaom.dll" - the DLL must keep the lib prefix at runtime.
if [ ! -f "${CODEC_PREFIX}/bin/libaom.dll" ] && [ ! -f "${CODEC_PREFIX}/bin/aom.dll" ]; then
    echo "==> Building aom ${AOM_TAG} (${XP})"
    if [ ! -d "${AOM_SRC}/.git" ]; then
        git clone --depth 1 --branch "${AOM_TAG}" \
            https://aomedia.googlesource.com/aom "${AOM_SRC}"
    fi
    rm -rf "${WORKDIR}/aom-build"
    cmake -S "${AOM_SRC}" -B "${WORKDIR}/aom-build" -G "MinGW Makefiles" \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=ON \
        -DCMAKE_C_COMPILER="${MINGW_PREFIX}/bin/${XP}-gcc.exe" \
        -DCMAKE_CXX_COMPILER="${MINGW_PREFIX}/bin/${XP}-g++.exe" \
        -DCMAKE_ASM_COMPILER="${MINGW_PREFIX}/bin/${XP}-gcc.exe" \
        -DCMAKE_INSTALL_PREFIX="${CODEC_PREFIX}"
    cmake --build "${WORKDIR}/aom-build" -j"${JOBS}"
    cmake --install "${WORKDIR}/aom-build"
    # Fallback: if the DLL landed in lib/ (older CMake layout), copy it to
    # bin/ so verify + packaging have one canonical location. Print the
    # layout for diagnostics.
    for _dll in libaom.dll aom.dll; do
        if [ ! -f "${CODEC_PREFIX}/bin/${_dll}" ] && [ -f "${CODEC_PREFIX}/lib/${_dll}" ]; then
            cp "${CODEC_PREFIX}/lib/${_dll}" "${CODEC_PREFIX}/bin/"
        fi
    done
    echo "==> ${CODEC_PREFIX}/bin: $(ls "${CODEC_PREFIX}/bin" 2>/dev/null | tr '\n' ' ')"
    # aom's CMake install doesn't ship a usable aom.pc for our prefix;
    # write one (FFmpeg's configure finds aom via pkg-config).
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
# x264 (cross, autotools MinGW) - the H.264 encoder for the web transcode
# ---------------------------------------------------------------------------
# Built from source: MinGW has no x264 dev package. --disable-cli: the x264
# CLI is not used (FFmpeg drives the library) and would need readline.
#
# STATIC-ONLY (--disable-shared) on purpose. FFmpeg's --enable-libx264 puts
# "-lx264" on avcodec's link line; if a shared libx264.dll is reachable the
# linker records an import entry for it, and LoadLibrary(avcodec-63.dll) then
# fails on any machine without that DLL -> "FFmpeg library not found" + the Qt
# FFmpeg plugin never loads, so NO video plays at all (not just transcoding).
# With only libx264.a present, -lx264 resolves to the archive and x264 is
# baked into avcodec-63.dll with no new runtime dependency.
if [ ! -f "${CODEC_PREFIX}/lib/libx264.a" ]; then
    echo "==> Building x264 ${X264_TAG} (${XP}, static)"
    if [ ! -d "${X264_SRC}/.git" ]; then
        git clone --depth 1 --branch "${X264_TAG}" \
            https://code.videolan.org/videolan/x264.git "${X264_SRC}"
    fi
    cd "${X264_SRC}"
    make distclean >/dev/null 2>&1 || true
    ./configure --cross-prefix="${XP}-" \
        --host="${XP}" \
        --prefix="${CODEC_PREFIX}" \
        --disable-shared \
        --enable-static \
        --enable-pic \
        --disable-cli
    "${MAKE}" -j"${JOBS}"
    # RANLIB= : skip the install step's ranlib. x264's install-lib-static rule
    # runs $(RANLIB) over the INSTALLED archive at an absolute MSYS path
    # (/d/a/...); the cross ranlib is a NATIVE Win32 exe and cannot resolve that
    # POSIX path, so it dies with "No such file" and `make install` fails. The
    # archive is ALREADY indexed by the build step's ranlib (Makefile runs it on
    # the relative path, which native ranlib resolves fine), and `install -m 644`
    # copies it byte-for-byte - so the install-step ranlib is redundant. Skipping
    # it (RANLIB empty makes the rule's $(if $(RANLIB),...) a no-op) is safe.
    "${MAKE}" install RANLIB=
    cd "${WORKDIR}"
else
    echo "==> x264 already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# nv-codec-headers (NVENC/NVDEC headers) - header only, built from source
# ---------------------------------------------------------------------------
# FFmpeg auto-detects NVENC via pkg-config (ffnvcodec.pc), but the headers are
# not in any package manager. Build them into CODEC_PREFIX (no admin needed) so
# configure finds them. If this fails the build still produces a working FFmpeg
# with libx264 H.264 encoding - only the NVENC fast path is lost.
if [ ! -f "${CODEC_PREFIX}/lib/pkgconfig/ffnvcodec.pc" ]; then
    echo "==> Building nv-codec-headers (NVENC/NVDEC headers)"
    if [ ! -d "${NVCH_SRC}/.git" ]; then
        # git.videolan.org no longer serves this repo (ls-remote: "repository
        # not found"); the FFmpeg org mirror on GitHub is the canonical home and
        # is what the pre-bundling ffmpegBuild.sh cloned from.
        git clone --depth 1 https://github.com/FFmpeg/nv-codec-headers.git "${NVCH_SRC}" \
            || echo "WARNING: could not clone nv-codec-headers; NVENC will be disabled."
    fi
    if [ -d "${NVCH_SRC}/.git" ]; then
        "${MAKE}" -C "${NVCH_SRC}" install PREFIX="${CODEC_PREFIX}" LIBDIR=lib \
            || echo "WARNING: nv-codec-headers install failed; NVENC will be disabled."
    fi
else
    echo "==> ffnvcodec.pc already in ${CODEC_PREFIX} (skipping)"
fi

# ---------------------------------------------------------------------------
# FFmpeg n9.0.1 (cross, MinGW)
# ---------------------------------------------------------------------------
echo "==> FFmpeg source: ${FFMPEG_SRC} (tag ${FFMPEG_TAG})"
if [ ! -d "${FFMPEG_SRC}/.git" ]; then
    git clone --depth 1 --branch "${FFMPEG_TAG}" \
        https://git.ffmpeg.org/ffmpeg.git "${FFMPEG_SRC}"
fi
git -C "${FFMPEG_SRC}" fetch --tags origin 2>/dev/null || true
git -C "${FFMPEG_SRC}" checkout "${FFMPEG_TAG}"

# In-tree build: an out-of-tree build dir gets a generated one-line
# Makefile "include <abs source path>/Makefile" (configure line 8587),
# which native Windows makes (GnuWin32 3.81, MinGW mingw32-make) cannot
# resolve - they are not MSYS binaries and don't translate /c/... paths.
# In-tree, the source Makefile is used directly and works with any make.
BUILD_DIR="${FFMPEG_SRC}"
echo "==> Tool diagnostics"
echo "MINGW_PREFIX=${MINGW_PREFIX}"
ls "${MINGW_PREFIX}/bin/" 2>/dev/null | grep -E "^${XP}-(gcc|g\+\+|ar|nm|ranlib|pkg-config)\.exe$" || echo "  (no cross tools listed!)"
command -v "${XP}-nm" "${XP}-ar" "${XP}-ranlib" "${XP}-pkg-config" || true
echo "==> Configuring (prefix: ${CODEC_PREFIX})"
cd "${BUILD_DIR}"
PKG_CONFIG_PATH="${CODEC_PREFIX}/lib/pkgconfig" \
PKG_CONFIG_LIBDIR="${CODEC_PREFIX}/lib/pkgconfig" \
./configure --prefix="${CODEC_PREFIX}" \
    --cross-prefix="${XP}-" \
    --arch=x86_64 \
    --target-os=mingw32 \
    --enable-shared \
    --enable-gpl \
    --enable-libdav1d \
    --enable-libaom \
    --enable-libx264 \
    --enable-network \
    --disable-doc

echo "==> Building with ${JOBS} jobs (${MAKE})"
"${MAKE}" -j"${JOBS}"
"${MAKE}" install

# ---------------------------------------------------------------------------
# Verify
# ---------------------------------------------------------------------------
AVCODEC_DLL="${CODEC_PREFIX}/bin/avcodec-63.dll"
if [ ! -f "${AVCODEC_DLL}" ]; then
    echo "ERROR: avcodec-63.dll not found in ${CODEC_PREFIX}/bin"
    exit 1
fi
# dav1d is linked into avcodec (statically, or as dav1d.dll imported by it) -
# either way the binary contains dav1d strings (version banner / import
# names). nm -D only shows the export table, which never contains dav1d
# symbols, so grep the binary directly.
if grep -qa "dav1d" "${AVCODEC_DLL}"; then
    echo "OK: AV1 (dav1d) decoder present in avcodec-63.dll"
else
    echo "ERROR: dav1d strings missing from avcodec-63.dll"
    exit 1
fi
for dll in avformat-63.dll avutil-61.dll swscale-10.dll swresample-7.dll; do
    [ -f "${CODEC_PREFIX}/bin/${dll}" ] || { echo "ERROR: ${dll} missing"; exit 1; }
done
if [ -f "${CODEC_PREFIX}/bin/libdav1d.dll" ]; then
    echo "OK: dav1d DLL: ${CODEC_PREFIX}/bin/libdav1d.dll"
elif [ ! -f "${CODEC_PREFIX}/bin/dav1d.dll" ]; then
    echo "ERROR: dav1d DLL (libdav1d.dll/dav1d.dll) missing from ${CODEC_PREFIX}/bin (layout printed above)"
    exit 1
fi
# aom: avcodec-63.dll imports the aom DLL (name per the import lib:
# libaom.dll). A missing aom DLL makes LoadLibrary(avcodec-63.dll) fail at
# runtime -> "FFmpeg library not found" + the Qt FFmpeg plugin won't load.
if [ -f "${CODEC_PREFIX}/bin/libaom.dll" ]; then
    echo "OK: aom DLL: ${CODEC_PREFIX}/bin/libaom.dll"
elif [ ! -f "${CODEC_PREFIX}/bin/aom.dll" ]; then
    echo "ERROR: aom DLL (libaom.dll/aom.dll) missing from ${CODEC_PREFIX}/bin (layout printed above)"
    exit 1
fi
# x264 is STATICALLY linked into avcodec-63.dll. Had it been built shared,
# avcodec-63.dll would carry an import entry for libx264.dll and
# LoadLibrary(avcodec-63.dll) would fail on any machine without that DLL ->
# "FFmpeg library not found" + the Qt FFmpeg plugin never loads, so no video
# plays at all. Verify the import table is clean rather than trusting the build.
if [ -f "${CODEC_PREFIX}/bin/libx264.dll" ] || [ -f "${CODEC_PREFIX}/bin/x264.dll" ]; then
    echo "ERROR: an x264 DLL is present - x264 must be built static, not shared."
    exit 1
fi
X264_IMPORTS_X264=1
for od in "${XP}-objdump" objdump; do
    if command -v "${od}" >/dev/null 2>&1; then
        if "${od}" -p "${AVCODEC_DLL}" 2>/dev/null | grep -qi 'DLL Name:.*x264'; then
            X264_IMPORTS_X264=0
        fi
        break
    fi
done
if [ "${X264_IMPORTS_X264}" -eq 0 ]; then
    echo "ERROR: avcodec-63.dll imports an x264 DLL - x264 must be static."
    exit 1
fi
echo "OK: libx264 statically linked into avcodec-63.dll (no x264 DLL import)"
# The H.264 encoder itself has to be compiled into avcodec (the web transcode
# /transcode/<path> targets libx264). Same reasoning as the dav1d check above:
# nm -D only shows the export table, so grep the binary for the encoder name.
if grep -qa "libx264" "${AVCODEC_DLL}"; then
    echo "OK: H.264 (libx264) encoder present in avcodec-63.dll"
else
    echo "ERROR: libx264 strings missing from avcodec-63.dll"
    exit 1
fi
# scale_cuda: the GPU resizer XTEngine's NVDEC->NVENC transcode chain needs.
# Autodetected via cuda_llvm (clang + NVPTX backend, no CUDA toolkit - FFmpeg
# compiles the device code with -nocudainc and its own compat shim). If the
# runner's clang lacks NVPTX the filter is simply absent and XTEngine falls
# back to software transcoding, which still works - hence a loud warning and
# not a hard failure.
_AVFILTER=""
for _cand in "${CODEC_PREFIX}/bin/avfilter-12.dll" "${CODEC_PREFIX}/bin/libavfilter-12.dll"; do
    [ -f "${_cand}" ] && _AVFILTER="${_cand}" && break
done
if [ -n "${_AVFILTER}" ] && grep -qa "scale_cuda" "${_AVFILTER}"; then
    echo "OK: scale_cuda filter present (NVDEC->NVENC GPU scaling available)"
else
    echo "WARNING: scale_cuda filter NOT in ${_AVFILTER:-<no avfilter dll>} -"
    echo "         XTEngine will fall back to software transcoding on Windows."
    echo "         (cuda_llvm autodetect needs a clang with the NVPTX backend.)"
fi

# ---- Required-capability audit: the last thing this script prints ----
# The codec pack's contract is hardware transcoding (NVDEC/NVENC via
# ffnvcodec). A software-only ffmpeg must never enter the CI cache quietly:
# actions/cache saves on success, and a cache hit skips this script - and
# every warning in it - on all later runs. So a missing ffnvcodec is fatal
# here, not a warning. Checked statically (pkgconfig file + strings in the
# stripped DLL), matching this script's existing audit style.
if [ ! -f "${CODEC_PREFIX}/lib/pkgconfig/ffnvcodec.pc" ]; then
    echo "ERROR: ffnvcodec.pc missing - nv-codec-headers did not make it into this"
    echo "       build (the clone/install above must have failed). A software-only"
    echo "       pack would be cached and silently reused by every later run;"
    echo "       refusing to produce one. Re-run with --clean."
    exit 1
fi
if grep -qa 'h264_nvenc' "${AVCODEC_DLL}"; then
    echo "OK: NVDEC/NVENC present (ffnvcodec + h264_nvenc in avcodec-63.dll)"
else
    echo "ERROR: h264_nvenc strings missing from avcodec-63.dll - ffnvcodec headers"
    echo "       were present but configure did not pick them up. Re-run with --clean."
    exit 1
fi

echo "==> Done. Codec DLLs in ${CODEC_PREFIX}/bin"

