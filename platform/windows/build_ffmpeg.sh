#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"
script_dir="$PWD"
work="$PWD/build_ffmpeg"
version=8.1.4
archive="ffmpeg-$version.tar.xz"
checksum=8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
case "${1:-x64}" in
    x64) arch=x86_64; prefix=x86_64-w64-mingw32- ;;
    x86) arch=x86; prefix=i686-w64-mingw32- ;;
    *) echo "Usage: $0 [x64|x86]" >&2; exit 1 ;;
esac
bundle="$work/bundle-${1:-x64}"
mkdir -p "$work" "$bundle"
cd "$work"

if [ ! -f "$archive" ]; then
    if [ -f "$script_dir/$archive" ]; then
        cp "$script_dir/$archive" "$archive"
    else
        curl --fail --location --retry 2 -o "$archive.part" "https://ffmpeg.org/releases/$archive"
        mv "$archive.part" "$archive"
    fi
fi
printf '%s  %s\n' "$checksum" "$archive" | sha256sum -c -
tar -xf "$archive"
mkdir -p "native-${1:-x64}"
cd "native-${1:-x64}"

../ffmpeg-"$version"/configure \
    --target-os=mingw32 --arch="$arch" --cc="${prefix}gcc" \
    --disable-autodetect --disable-everything --disable-doc --disable-debug \
    --disable-ffplay --disable-avdevice --disable-network --disable-x86asm \
    --enable-protocol=file,pipe \
    --enable-demuxer=rawvideo,wav,mov,matroska \
    --enable-muxer=mp4,matroska,flac,ipod,opus \
    --enable-decoder=rawvideo,pcm_s16le,mpeg4,aac,alac \
    --enable-encoder=mpeg4,aac,alac,flac,opus,pcm_s16le \
    --enable-filter=pad,scale,format,aformat,aresample,anull,null,trim,atrim,transpose,hflip,vflip \
    --enable-bsf=aac_adtstoasc \
    --extra-ldflags=-static
make -j "${JOBS:-8}" ffmpeg.exe ffprobe.exe

cp ffmpeg.exe "$bundle/"
cp "../$archive" "$bundle/"
cp "../ffmpeg-$version/COPYING.LGPLv2.1" "$bundle/"
cp "$work/../build_ffmpeg.sh" "$bundle/"
