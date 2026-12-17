#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.." # el script vive en platform/android/ -> raiz del repo 2 niveles arriba

ANDROID_NDK="${ANDROID_NDK:-/opt/android-ndk}"
NDK_BUILD="$ANDROID_NDK/ndk-build"
AAPK_PATH="${AAPK_PATH:-$(pwd)/platform/android/app/src/main/jniLibs}"
APROJECT_PATH="${APROJECT_PATH:-$(pwd)/platform/android}"

if [[ ! -x "$NDK_BUILD" ]]; then
	echo "ERROR: ndk-build no encontrado."
	exit 1
fi

if [[ ! -d thirdparty/SDL2 ]]; then
	echo "ERROR: ejecuta el script desde la raíz del repo."
	exit 1
fi

# -j ACOTADO, NUNCA $(nproc) pelado: son ~200 unidades de compilacion POR ABI y con
# paralelismo ilimitado el OOM killer cierra la sesion entera (mismo criterio que
# W3dCompilarJobs, main/io/CompileGame.h). Se puede pisar con W3D_JOBS=n.
if [[ -z "${W3D_JOBS:-}" ]]; then
	W3D_NPROC="$(nproc 2>/dev/null || echo 2)"
	W3D_JOBS=$(( W3D_NPROC / 2 ))
	if (( W3D_JOBS < 1 )); then W3D_JOBS=1; fi
	if (( W3D_JOBS > 8 )); then W3D_JOBS=8; fi
fi
echo "Compilando con -j${W3D_JOBS} (W3D_JOBS para cambiarlo)."

# ndk-build ya registra las cabeceras de cada objeto en archivos .d.
ndk_args=("W3D_BUILD_TESTS=${W3D_BUILD_TESTS:-0}")
if [[ ${1:-} == --rebuild ]]; then
    ndk_args+=(-B)
    shift
fi
# Los dos modos tienen objetos y enlaces distintos, incluso si se alternan.
native_libs="$APROJECT_PATH/libs"
if [[ ${W3D_BUILD_TESTS:-0} == 1 ]]; then
    native_libs="$APROJECT_PATH/obj/tests/libs"
    ndk_args+=("NDK_OUT=$APROJECT_PATH/obj/tests/obj" "NDK_LIBS_OUT=$native_libs")
fi

# Si no se especifica ninguna ABI, compilar todas.
if [[ $# -eq 0 ]]; then
	set -- arm64 arm32 amd64
fi

abis=()

for abi in "$@"; do
	case "$abi" in
		arm64-v8a|aarch64|arm64)
			abis+=(arm64-v8a)
			;;
		x86_64|amd64)
			abis+=(x86_64)
			;;
		armeabi-v7a|arm|arm32)
			abis+=(armeabi-v7a)
			;;
		*)
			echo "ABI desconocida: $abi"
			exit 1
			;;
	esac
done

mkdir -p "$AAPK_PATH"

# Recursos del editor -> assets del APK. Se REGENERA en cada build desde el res/
# canonico (esta gitignoreado y NO se commitea, para no duplicar/desactualizar).
echo "Copiando res/ al APK (assets)..."
mkdir -p "$APROJECT_PATH/app/src/main/assets"   # assets/ esta gitignoreado (no se commitea) -> crearlo si no existe
assets="$APROJECT_PATH/app/src/main/assets/res"
if command -v rsync >/dev/null; then
    rsync -a --delete res/ "$assets/"
else
    rm -rf "$assets"
    cp -r res "$assets"
fi

echo "[BUILD] ${abis[*]}"
"$NDK_BUILD" "${ndk_args[@]}" \
	-j"${W3D_JOBS}" \
	-s \
	APP_ABI="${abis[*]}" \
	NDK_PROJECT_PATH="$APROJECT_PATH" \
	APP_BUILD_SCRIPT="$APROJECT_PATH/jni/Android.mk" \
	NDK_APPLICATION_MK="$APROJECT_PATH/jni/Application.mk"

for abi in "${abis[@]}"; do
	mkdir -p "$AAPK_PATH/$abi"
	for lib in "$native_libs/$abi"/*.so; do
        cmp -s "$lib" "$AAPK_PATH/$abi/${lib##*/}" || cp "$lib" "$AAPK_PATH/$abi/"
    done
done

echo
echo "Bibliotecas copiadas a:"
echo "  $AAPK_PATH"

echo "Empaquetando con gradlew..."
cd "$APROJECT_PATH"
abi_list=$(IFS=,; echo "${abis[*]}")
./gradlew assembleDebug "-Pw3dAbis=$abi_list"
echo "Aplicación empaquetada con gradlew (firmada con el keystore de debug)."
# El nombre del APK lo arma gradle (app/build.gradle: whisk3d-editor-<fecha>-<abis>.apk) y cambia con la
# fecha y con las ABIs que se hayan compilado -> NO clavar un patron aca. Se toma el .apk mas NUEVO de la
# carpeta de salida. El '|| true' es por el 'set -euo pipefail': si el glob no encuentra nada el pipe falla
# y tumbaba el script con exit 2 aunque el APK estuviera bien empaquetado (este bloque es solo el reporte).
OUTDIR="$APROJECT_PATH/app/distribution/android/app/outputs/apk/debug"
APK=$(find "$OUTDIR" -maxdepth 1 -name "whisk3d-editor-??.??.??-${abi_list//,/_}.apk" -printf '%T@ %p\n' 2>/dev/null | sort -nr | head -1 | cut -d' ' -f2-) || true
if [[ -n "${APK:-}" ]]; then
	echo "output: $APK"
else
	echo "ERROR: gradlew termino pero no hay ningun .apk en $OUTDIR" >&2
	exit 1
fi
