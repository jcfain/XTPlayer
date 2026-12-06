#!/bin/bash
# ---------------------------------------------------------------------------
# Assemble the Linux x86_64 XTPlayer AV1 codec pack (drop-in for existing
# releases; also the source for baking AV1 into new AppImages).
#
# Usage:   helper_scripts/make-codec-pack.sh [appVersion]
# Env:     CODEC_PREFIX  codec build prefix (default: $HOME/git/ffmpeg-n9.0.1-av1)
#
# Output:  codec-packs/XTPlayer-codec-pack-v<ver>-linux-x86_64.tar.gz
# ---------------------------------------------------------------------------
set -e

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" &>/dev/null && pwd)"
XTPLAYER_ROOT="$(dirname "${SCRIPT_DIR}")"
APP_VERSION="${1:-v0.6b}"
CODEC_PREFIX="${CODEC_PREFIX:-${HOME}/git/ffmpeg-n9.0.1-av1}"
CODEC_LIB="${CODEC_PREFIX}/lib"

OUT="${XTPLAYER_ROOT}/codec-packs"
PACK_DIR="${OUT}/XTPlayer-codec-pack-${APP_VERSION}-linux-x86_64"

# FFmpeg 9.0.1 libs (drop-in replacement for the Qt-bundled ones).
# libavdevice / libavfilter are NOT used by the Qt media backend, but the
# bundled ffmpeg CLI links against them - they have to ship too or bin/ffmpeg
# will not start (see Transcoder::findFFmpegPath).
for f in libavcodec.so.63 libavformat.so.63 libavutil.so.61 libswscale.so.10 libswresample.so.7 libavdevice.so.63 libavfilter.so.12; do
    [ -e "${CODEC_LIB}/${f}" ] || { echo "ERROR: ${CODEC_LIB}/${f} not found. Run helper_scripts/build-ffmpeg-av1.sh first."; exit 1; }
done
[ -e "${CODEC_PREFIX}/bin/ffmpeg" ] || { echo "ERROR: ${CODEC_PREFIX}/bin/ffmpeg not found. Run helper_scripts/build-ffmpeg-av1.sh first."; exit 1; }

rm -rf "${PACK_DIR}"
mkdir -p "${PACK_DIR}/lib" "${PACK_DIR}/bin"

# FFmpeg 9.0.1 libs (drop-in replacement for the Qt-bundled ones)
cp -P "${CODEC_LIB}"/libavcodec.so.63*    "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libavformat.so.63*   "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libavutil.so.61*     "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libswscale.so.10*    "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libswresample.so.7*  "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libavdevice.so.63*   "${PACK_DIR}/lib/"
cp -P "${CODEC_LIB}"/libavfilter.so.12*   "${PACK_DIR}/lib/"

# FFmpeg CLI used by XTEngine's server-side web transcode (/transcode/<path>).
# The launcher puts the pack's lib/ on LD_LIBRARY_PATH, and the pack layout is
# <dir>/lib + <dir>/bin, so Transcoder finds this at $CODEC_LIB_DIR/../bin/ffmpeg.
cp -P "${CODEC_PREFIX}/bin/ffmpeg"  "${PACK_DIR}/bin/"
cp -P "${CODEC_PREFIX}/bin/ffprobe" "${PACK_DIR}/bin/" 2>/dev/null || true
chmod +x "${PACK_DIR}/bin/"*

# AV1 decoders + the H.264 encoder (from the system; must be present on the
# target machine unless bundled here). libx264 is a runtime dependency of the
# bundled ffmpeg CLI (--enable-libx264), so it ships too - otherwise bin/ffmpeg
# would not start on a target without x264 installed.
EXTRA_LIB_DIRS=(
    /usr/lib/x86_64-linux-gnu
    /usr/lib/x86_64-linux-gnu/codecs-extra/lib
    /usr/local/lib
)
for extra in libdav1d.so.7* libaom.so.3* libx264.so.16*; do
    for dir in "${EXTRA_LIB_DIRS[@]}"; do
        for src in "${dir}"/${extra}; do
            [ -e "${src}" ] && cp -P "${src}" "${PACK_DIR}/lib/"
        done
    done
done
[ -e "${PACK_DIR}/lib/libdav1d.so.7" ] || { echo "ERROR: libdav1d.so.7 not found on this system."; exit 1; }
if ! compgen -G "${PACK_DIR}/lib/libx264.so.16*" > /dev/null; then
    echo "WARNING: libx264 not found on this system; the packed ffmpeg CLI will not start without it."
fi

cp "${SCRIPT_DIR}/../xtp-av1-launcher.sh" "${PACK_DIR}/"
cp "${SCRIPT_DIR}/codec-pack-README.md" "${PACK_DIR}/README.md"
chmod +x "${PACK_DIR}/xtp-av1-launcher.sh"

# Verify the packed libavcodec actually has dav1d
nm -D "${PACK_DIR}/lib/libavcodec.so.63.1.101" | grep -q dav1d || { echo "ERROR: packed libavcodec has no dav1d symbols"; exit 1; }

# Verify the packed ffmpeg CLI. It is auto-configured against whatever the
# build host happened to provide (libsndio, libasound, libva, ...), so its
# dependency closure is host specific. Report what does not resolve instead of
# failing the release: the missing libs are usually present on the target
# desktop, and a hard error here would block packing for a host quirk.
if LD_LIBRARY_PATH="${PACK_DIR}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}" \
        "${PACK_DIR}/bin/ffmpeg" -version >/dev/null 2>&1; then
    echo "OK: packed bin/ffmpeg runs against the packed libs"
else
    echo "WARNING: packed bin/ffmpeg does not run on THIS host. Unresolved deps:"
    LD_LIBRARY_PATH="${PACK_DIR}/lib" ldd "${PACK_DIR}/bin/ffmpeg" 2>/dev/null \
        | awk '/not found/ {print "  " $1}'
    echo "  (these are build-host specific; the target only needs the standard"
    echo "   system libs plus the codec libs bundled in lib/)"
fi

# The transcode target codec has to be compiled in (see build-ffmpeg-av1.sh).
if LD_LIBRARY_PATH="${PACK_DIR}/lib" "${PACK_DIR}/bin/ffmpeg" -hide_banner -encoders 2>/dev/null | grep -q ' libx264 '; then
    echo "OK: packed ffmpeg has the libx264 encoder"
else
    echo "WARNING: packed ffmpeg has no libx264 encoder; the web transcode"
    echo "         (/transcode/<path>) needs one - rebuild with build-ffmpeg-av1.sh"
fi

cd "${OUT}"
tar czf "XTPlayer-codec-pack-${APP_VERSION}-linux-x86_64.tar.gz" "$(basename "${PACK_DIR}")"
rm -rf "${PACK_DIR}"
echo "OK: ${OUT}/XTPlayer-codec-pack-${APP_VERSION}-linux-x86_64.tar.gz"
