#!/usr/bin/env bash
# ============================================================================
#  build_linux.sh - compila Whisk3D para GNU/Linux (SDL2 + OpenGL de escritorio)
#  Requiere las dependencias del sistema (ver platform/linux/README.md):
#    git build-essential cmake libgl1-mesa-dev libglu1-mesa-dev mesa-common-dev libsdl2-dev
#  Genera: platform/linux/build/whisk3d
#
#  Uso:  platform/linux/build_linux.sh            (Release)
#        BUILD_TYPE=Debug platform/linux/build_linux.sh
# ============================================================================
set -euo pipefail

cd "$(dirname "$0")/../.." # el script vive en platform/linux/ -> raiz del repo 2 niveles arriba

BUILD_TYPE="${BUILD_TYPE:-Release}"
build=platform/linux/build
build_args=()
package=true
for arg in "$@"; do
    case "$arg" in
        --rebuild) build_args+=(--clean-first) ;;
        --no-package) package=false ;;
        *) echo "Uso: $0 [--rebuild] [--no-package]" >&2; exit 2 ;;
    esac
done

for cmd in git cmake; do
    command -v "$cmd" >/dev/null 2>&1 || { echo "ERROR: falta '$cmd' en el PATH." >&2; exit 1; }
done

git submodule update --init --recursive

# -j ACOTADO, NUNCA "--parallel" pelado: el editor son ~200 unidades de compilacion a
# -std=c++17 y con paralelismo ilimitado el OOM killer cierra la sesion entera en una
# maquina de 15 GB (paso tres veces). La mitad de los nucleos, minimo 1, tope 8; se
# puede pisar con W3D_JOBS=n. Misma regla que W3dCompilarJobs (main/io/CompileGame.h).
if [ -z "${W3D_JOBS:-}" ]; then
    W3D_NPROC="$(nproc 2>/dev/null || echo 2)"
    W3D_JOBS=$(( W3D_NPROC / 2 ))
    if [ "${W3D_JOBS}" -lt 1 ]; then W3D_JOBS=1; fi
    if [ "${W3D_JOBS}" -gt 8 ]; then W3D_JOBS=8; fi
fi
echo "Compilando con -j${W3D_JOBS} (W3D_JOBS para cambiarlo)."

# CMake con CONFIGURE_DEPENDS ya revisa el listado de fuentes en cada build.
if [[ ! -f "$build/CMakeFiles/VerifyGlobs.cmake" || ${#build_args[@]} -gt 0 ]] ||
   ! grep -Fqx "CMAKE_BUILD_TYPE:STRING=$BUILD_TYPE" "$build/CMakeCache.txt"; then
    cmake -B "$build" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
fi
cmake --build "$build" -j"$W3D_JOBS" "${build_args[@]}"
echo "Whisk3D compilado -> $build/whisk3d"
if ! $package; then exit 0; fi

# Los directorios tambien cambian de fecha al quitar un recurso.
version=$(sed -n 's/^#define W3D_VERSION "\(.*\)"/\1/p' "$build/w3dVersionGen.h")
needs_package() {
    local output=$1
    shift
    [[ ! -s "$output" || -n $(find "$build/whisk3d" res CMakeLists.txt platform/linux/whisk3d.desktop \
        platform/linux/whisk3d-mime.xml "$@" -newer "$output" -print -quit) ]]
}

if needs_package "$build/whisk3d-$version-Linux.deb" platform/linux/CPackDate.cmake platform/linux/debian; then
    ( cd "$build" && cpack -G DEB ) || echo "AVISO: cpack fallo (el .deb no se genero)."
fi
if needs_package "$build/Whisk3D-$version-x86_64.AppImage" platform/linux/build_appimage.sh; then
    platform/linux/build_appimage.sh || echo "AVISO: no se pudo generar el AppImage."
fi
echo ".deb / AppImage   -> $build/"
