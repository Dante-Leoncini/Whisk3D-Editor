#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"
script_dir="$PWD"
work="$PWD/build_ffmpeg"
version=8.1.4
archive="ffmpeg-$version.tar.xz"
checksum=8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
compat=()
case "${1:-x64}" in
    x64) arch=x86_64; prefix=x86_64-w64-mingw32- ;;
    x86) arch=x86; prefix=i686-w64-mingw32- ;;
    x86-xp) arch=x86; prefix=i686-w64-mingw32-
        compat=(--disable-w32threads --enable-pthreads
                '--extra-cflags=-D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -DPSAPI_VERSION=1'
                '--extra-ldflags=-static -Wl,--subsystem,console:5.01') ;;
    *) echo "Usage: $0 [x64|x86|x86-xp]" >&2; exit 1 ;;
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
source_root="$work"
if [ "${1:-x64}" = x86-xp ]; then
    source_root="$work/xp-source"
    mkdir -p "$source_root"
fi
tar -xf "$archive" -C "$source_root"
source_dir="$source_root/ffmpeg-$version"
if [ "${1:-x64}" = x86-xp ]; then
    sed -i '/^check_lib bcrypt/{N;s/.*/disable bcrypt/;}' "$source_dir/configure"
    sed -i 's/DWORD flags = code_page == CP_UTF8 ? WC_ERR_INVALID_CHARS : 0;/DWORD flags = 0;/' \
        "$source_dir/libavutil/wchar_filename.h"
    sed -i '/^#include <psapi.h>/i #undef PSAPI_VERSION\n#define PSAPI_VERSION 1' "$source_dir/fftools/ffmpeg.c"
    git -C "$source_dir" apply --no-index - <<'XP_RANDOM_PATCH'
--- a/libavutil/random_seed.c
+++ b/libavutil/random_seed.c
@@ -29,4 +29,4 @@
-#if HAVE_BCRYPT
+#ifdef _WIN32
 #include <windows.h>
-#include <bcrypt.h>
+#include <wincrypt.h>
 #endif
@@ -163,11 +163,10 @@
-#if HAVE_BCRYPT
-    BCRYPT_ALG_HANDLE algo_handle;
-    NTSTATUS ret = BCryptOpenAlgorithmProvider(&algo_handle, BCRYPT_RNG_ALGORITHM,
-                                               MS_PRIMITIVE_PROVIDER, 0);
-    if (BCRYPT_SUCCESS(ret)) {
-        NTSTATUS ret = BCryptGenRandom(algo_handle, (PUCHAR)buf, len, 0);
-        BCryptCloseAlgorithmProvider(algo_handle, 0);
-        if (BCRYPT_SUCCESS(ret))
+#ifdef _WIN32
+    HCRYPTPROV provider;
+    if (len <= UINT32_MAX && CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_FULL,
+                                                 CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) {
+        BOOL ok = CryptGenRandom(provider, (DWORD)len, buf);
+        CryptReleaseContext(provider, 0);
+        if (ok)
             return 0;
     }
 #endif
XP_RANDOM_PATCH
fi
mkdir -p "native-${1:-x64}"
cd "native-${1:-x64}"

"$source_dir/configure" \
    --target-os=mingw32 --arch="$arch" --cc="${prefix}gcc" \
    --disable-autodetect --disable-everything --disable-doc --disable-debug \
    --disable-ffplay --disable-avdevice --disable-network --disable-x86asm \
    --enable-protocol=file,pipe \
    --enable-demuxer=rawvideo,wav,mov,matroska,mp3,ogg,flac \
    --enable-muxer=mp4,mov,matroska,flac,ipod,opus,rawvideo,pcm_s16le,image2 \
    --enable-decoder=rawvideo,pcm_s16le,mpeg4,aac,alac,h264,hevc,vp8,vp9,opus,vorbis,mp3,prores,flac \
    --enable-encoder=mpeg4,prores_ks,aac,alac,flac,opus,pcm_s16le,rawvideo,png \
    --enable-filter=pad,scale,format,aformat,aresample,anull,null,trim,atrim,transpose,hflip,vflip,fps \
    --enable-zlib \
    --enable-bsf=aac_adtstoasc \
    --extra-ldflags=-static "${compat[@]}"
make -j "${JOBS:-8}" ffmpeg.exe ffprobe.exe

cp ffmpeg.exe ffprobe.exe "$bundle/"
cp "../$archive" "$bundle/"
cp "$source_dir/COPYING.LGPLv2.1" "$bundle/"
cp "$work/../build_ffmpeg.sh" "$bundle/"
