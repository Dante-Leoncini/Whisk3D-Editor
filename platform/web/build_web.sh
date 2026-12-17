#!/usr/bin/env bash
# ============================================================================
#  build_web.sh - compila el EDITOR Whisk3D para WebGL (Emscripten)
# ----------------------------------------------------------------------------
#  Requiere emsdk activado:  source /ruta/emsdk/emsdk_env.sh   (tener 'emcc' en el PATH)
#  Genera:  web/whisk3d.html + .js + .wasm + .data (res/ empaquetado adentro)
#  El .wasm NO carga por file:// -> hay que servirlo por http:
#      emrun web/whisk3d.html
#    o  python -m http.server --directory web      (y abrir http://localhost:8000/whisk3d.html)
#
#  El backend de graficos es graphics/gles2/w3dGraphicsGLES2.cpp (ES2/WebGL), NO el
#  w3dGraphics.cpp de escritorio. Todo el editor dibuja por w3dEngine.
# ============================================================================
set -euo pipefail
cd "$(dirname "$0")/../.." # el script vive en platform/web/ -> raiz del repo 2 niveles arriba

CORE=libs/Whisk3DCore
OUT=platform/web/build
mkdir -p "$OUT"

# --- fuentes: mismo set que el CMakeLists, pero con el backend ES2 en vez del de desktop ---
if [[ ${1:-} == --rebuild ]]; then
    rebuild=(-B)
    shift
else
    rebuild=()
fi
if (( $# )); then echo "Uso: $0 [--rebuild]" >&2; exit 2; fi
main_sources=(main)
if [[ ${W3D_BUILD_TESTS:-0} != 1 ]]; then
    main_sources+=(-not -path 'main/test/*')
fi
SRC=$(find "${main_sources[@]}" -name '*.cpp' | sort)
SRC="$SRC $(find "$CORE/objects" "$CORE/animation" "$CORE/render" "$CORE/config" "$CORE/edit" "$CORE/importers" libs/WhiskUI -name '*.cpp' | sort)"
SRC="$SRC $CORE/io/w3dFilesystem.cpp $CORE/graphics/w3dTexture.cpp $CORE/io/w3dCompress.cpp $CORE/io/W3dZip.cpp"
SRC="$SRC $CORE/ar/W3dQrTracking.cpp $CORE/ar/W3dPatternMarker.cpp $CORE/ar/W3dCameraTexture.cpp"
# OJO: los .cpp del Core de io/ NO entran por el find de arriba (que solo barre main/, objects/,
# animation/ y WhiskUI) -> van A MANO, igual que en el CMakeLists. Estos tres son el formato v4
# (el .w3d contenedor): W3dTexto = round-trip exacto de floats, W3dMalla = el .w3dm, W3dAlmacen =
# el montaje del zip. Sin ellos el LINK falla con "undefined symbol: AlmacenCarpeta::Leer" y
# "W3dEscribirFloat", y como el .wasm viejo queda en su lugar es facil creer que compilo.
# Si se agrega otro .cpp al Core, comparar contra el CMakeLists antes de dar por bueno el build.
SRC="$SRC $CORE/io/W3dText.cpp $CORE/io/W3dMesh.cpp $CORE/io/W3dStore.cpp"
# W3dMallaBin = el .w3db (la misma geometria en binario, el formato por defecto). Va siempre con W3dMalla.
SRC="$SRC $CORE/io/W3dMeshBin.cpp"
SRC="$SRC $CORE/io/W3dResources.cpp"
SRC="$SRC $CORE/io/Libraries.cpp $CORE/io/Prefabs.cpp $CORE/io/Streaming.cpp $CORE/io/W3dContainer.cpp $CORE/script/BindsGame.cpp $CORE/W3dRoots.cpp $CORE/W3dScene.cpp"
SRC="$SRC $CORE/base/w3dlog.cpp $CORE/base/W3dInteractionState.cpp $CORE/base/W3dConfig.cpp $CORE/input/W3dTouch.cpp"
SRC="$SRC $CORE/math/Vector3.cpp $CORE/math/Quaternion.cpp $CORE/math/Matrix4.cpp"
SRC="$SRC $CORE/graphics/gles2/w3dGraphicsGLES2.cpp"
# El motor Lua de los proyectos se compila siempre. Los .c van en el Makefile.
SRC="$SRC $CORE/script/W3dScript.cpp"
# fisica minima del Core (velocidad + rebotes AABB): va SIEMPRE junto a W3dScript.cpp (registra sus binds)
SRC="$SRC $CORE/physics/W3dPhysics.cpp"
# cuerpos rigidos + colision contra mallas: W3dScript.cpp registra SIEMPRE sus binds (fisicaVel,
# colSuelo...). Faltaban aca (el CMakeLists y el Android.mk ya los tenian).
SRC="$SRC $CORE/physics/W3dRigid.cpp $CORE/physics/W3dColMesh.cpp"
SRC="$SRC $CORE/physics/W3dHitbox.cpp"   # hitbox + eventos alEntrar/alSalir/alTocar
SRC="$SRC $CORE/physics/W3dRagdoll.cpp"  # ragdolls + IK
SRC="$SRC $CORE/physics/W3dNav.cpp"  # navegacion (caminos)
SRC="$SRC $CORE/net/W3dNet.cpp"          # binds red* (en el navegador: sin red por ahora)
# volumen del proyecto (VolumenAplicarProyecto, lo llama el lector) + el dispatcher de musica que
# W3dVolumen usa (sin W3D_ENABLE_MUSIC son stubs mudos). Mismo par que el CMakeLists.
SRC="$SRC $CORE/audio/W3dVolume.cpp $CORE/audio/W3dMusic.cpp"
# audio: el beep() de los juegos (efectos estilo WhiskPaddle). SDL2 audio anda en emscripten (-sUSE_SDL=2).
# Sin estas fuentes el link falla: W3dScript/main referencian W3dSoundBeep/W3dSoundPlay/W3dAudioInit.
SRC="$SRC $CORE/audio/W3dAudio.cpp $CORE/audio/W3dAudioSDL.cpp $CORE/audio/W3dSynth.cpp"
# portapapeles del sistema (Core): backend SDL (mapea al del navegador en emscripten)
SRC="$SRC $CORE/input/W3dClipboardSDL.cpp"
# la vibracion (navigator.vibrate o el "tic" de iOS): controls.cpp la llama al agarrar algo en la biblioteca
SRC="$SRC $CORE/input/W3dVibrate.cpp"
# --- includes: los mismos del CMakeLists + platform/web (shim de <GL/gl.h> -> ES2) ---
INC="-Iplatform/web -I. -Imain -Imain/app -Imain/config -Imain/io -Imain/undo"
INC="$INC -Imain/ui -Imain/ui/ViewPorts -Imain/ui/GeometriaUI"
INC="$INC -I$CORE -I$CORE/base -I$CORE/graphics -I$CORE/io -I$CORE/objects -I$CORE/render -I$CORE/config -I$CORE/edit -I$CORE/script -I$CORE/importers -I$CORE/thirdparty"
INC="$INC -Ilibs -Ilibs/WhiskUI/widgets -Ilibs/WhiskUI/text -Ilibs/WhiskUI/draw"
INC="$INC -Ilibs/WhiskUI/theme -Ilibs/WhiskUI/core -Ithirdparty -Ilibs/Whisk3DCore/thirdparty/lua/src"

# --- defines: solo el backend WebGL. OJO: NO va -DW3D_STB_IMPL: en el editor la
#     implementacion de stb_image ya la instancia constructor.cpp (una sola vez). Con
#     W3D_STB_IMPL w3dTexture.cpp la instanciaria de nuevo -> "duplicate symbol stbi_*". ---
DEF="-DW3D_WEBGL -DW3D_ENABLE_AUDIO -I$CORE/thirdparty/quirc"

if [[ ${W3D_BUILD_TESTS:-0} != 1 ]]; then DEF="$DEF -DW3D_NO_TESTS"; fi

# --- flags de Emscripten ---
#   -sUSE_SDL=2            ventana + eventos (mismo SDL2 que los ejemplos web)
#   -sINITIAL_MEMORY=128MB  memoria con la que ARRANCA. 128MB (antes 256): iOS Safari fallaba al alocar
#                           un bloque inicial de 256MB -> "no carga" (pantalla en blanco).
#   -sALLOW_MEMORY_GROWTH   ...y CRECE cuando hace falta: un proyecto grande (un nivel con animaciones, musica
#                           y texturas) no entra en 128MB fijos -> "Aborted(OOM)" al abrirlo.
#   -sGROWABLE_ARRAYBUFFERS=0  OJO, imprescindible con el growth: por defecto emcc 6 crece con un ArrayBuffer
#                           "resizable" y Chrome/Firefox rechazan TextDecoder.decode() sobre eso -> crash al
#                           arrancar (pantalla negra + cuelgue; por eso la memoria era FIJA). Con 0 crece a la
#                           antigua: cambia el buffer por uno NORMAL mas grande y TextDecoder anda.
#                           (el JS propio -EM_JS- lee HEAPU8 en el momento y copia: no guarda vistas viejas)
#   -sMAXIMUM_MEMORY=2GB    el tope del growth
#   --preload-file res@/res  empaqueta res/ y lo monta en /res (= GetResDir() en web)
#   --shell-file           HTML propio (canvas fullscreen + pantalla de carga)
EMFLAGS="-sUSE_SDL=2 -sINITIAL_MEMORY=134217728 -sALLOW_MEMORY_GROWTH=1 -sGROWABLE_ARRAYBUFFERS=0 -sMAXIMUM_MEMORY=2147483648"
#   -sMIN_SAFARI_VERSION=140100  Safari 14.1+: el emcc 6.x por defecto emite features wasm
#                           (bulk-memory, sign-ext, non-trapping fptoint, etc.) que Safari viejo
#                           no soporta -> "no carga". Con este flag emcc baja el target y el
#                           wasm vuelve a andar en Safari/iOS 14.1 en adelante.
EMFLAGS="$EMFLAGS -sMIN_SAFARI_VERSION=140100"
#   -sEXPORTED_RUNTIME_METHODS=ccall,FS,UTF8ToString  el picker (EM_JS) usa ccall (llamar a C) y FS
#                                        (leer/escribir archivos); la descarga usa UTF8ToString
EMFLAGS="$EMFLAGS -sEXPORTED_RUNTIME_METHODS=ccall,FS,UTF8ToString"
#   -lidbfs.js   IndexedDB como sistema de archivos: la carpeta del usuario (config.ini, atajos) sobrevive a recargar
#                la pagina (el preRun de shell.html la monta; W3dWebPersistir vuelca al guardar)
EMFLAGS="$EMFLAGS -lidbfs.js"
EMFLAGS="$EMFLAGS --preload-file res@/res --shell-file platform/web/shell.html"

# La lista ordenada tambien invalida el enlace si se quita un fuente.
# Las marcas conservan su fecha si no cambio el contenido.
update_stamp() {
    local file="$1"
    cat > "$file.tmp"
    if cmp -s "$file.tmp" "$file"; then rm "$file.tmp"; else mv "$file.tmp" "$file"; fi
}
CXXFLAGS="-std=c++17 -O2 -sUSE_SDL=2 $DEF $INC"
{ command -v emcc; emcc --version; echo "$CXXFLAGS"; } | update_stamp "$OUT/compile.flags"
printf '%s\n' "$SRC" "$EMFLAGS" | update_stamp "$OUT/link.flags"
date +%y.%m.%d | update_stamp "$OUT/version"
# Incluye los directorios para detectar recursos eliminados, incluso con espacios en el nombre.
if [[ ! -f "$OUT/resources" || -n "$(find res -newer "$OUT/resources" -print -quit)" ]]; then
    touch "$OUT/resources"
fi

jobs=${W3D_JOBS:-$(( $(nproc 2>/dev/null || echo 2) / 2 ))}
if (( jobs < 1 )); then jobs=1; fi
if [[ -z ${W3D_JOBS:-} ]] && (( jobs > 8 )); then jobs=8; fi
export SRC CORE OUT CXXFLAGS EMFLAGS
make -f platform/web/Makefile -j"$jobs" "${rebuild[@]}"
echo "Listo -> $OUT/whisk3d.html"
echo "Servir por http:  emrun $OUT/whisk3d.html   (o)   python -m http.server --directory $OUT"
