LOCAL_PATH := $(call my-dir)
MY_PATH := $(LOCAL_PATH)
# jni/ vive en platform/android/jni -> la raiz del repo esta 3 niveles arriba
PROJECT_ROOT := $(MY_PATH)/../../..

# ============================================================================
#  jni/Android.mk - build nativo de Whisk3D para Android via ndk-build
# ----------------------------------------------------------------------------
#  Analogo a build_web.sh pero en formato ndk-build, porque SDL2 (thirdparty/SDL2)
#  ya trae su propio Android.mk pensado para compilarse asi.
# ============================================================================

include $(CLEAR_VARS)

LOCAL_MODULE := main
# ^ "main" por convencion de SDLActivity.java (carga libmain.so via System.loadLibrary("main")).

CORE := Whisk3DCore

# Archivos incluidos

SRC_FILES := $(shell find $(PROJECT_ROOT)/main $(PROJECT_ROOT)/libs/$(CORE)/objects \
$(PROJECT_ROOT)/libs/$(CORE)/animation $(PROJECT_ROOT)/libs/$(CORE)/render $(PROJECT_ROOT)/libs/$(CORE)/config $(PROJECT_ROOT)/libs/$(CORE)/edit $(PROJECT_ROOT)/libs/$(CORE)/importers $(PROJECT_ROOT)/libs/WhiskUI \
-name '*.cpp')
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/w3dFilesystem.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/graphics/w3dTexture.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/ar/W3dQrTracking.cpp $(PROJECT_ROOT)/libs/$(CORE)/ar/W3dCameraTexture.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/ar/W3dPatternMarker.cpp
SRC_FILES += $(wildcard $(PROJECT_ROOT)/libs/$(CORE)/thirdparty/quirc/*.c)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/w3dCompress.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dZip.cpp
# formato v4 (el .w3d contenedor). Los .cpp del Core de io/ NO entran por el find de arriba, van a
# mano igual que en el CMakeLists: W3dTexto = round-trip exacto de floats, W3dMalla = el .w3dm,
# W3dAlmacen = el montaje del zip. Sin ellos el LINK falla con "undefined symbol: AlmacenCarpeta::Leer"
# y "W3dEscribirFloat". Al agregar un .cpp al Core hay que compararlo contra el CMakeLists del editor.
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dText.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dMesh.cpp
# W3dMallaBin = el .w3db (la misma geometria en binario, el formato por defecto). Va siempre con W3dMalla.
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dMeshBin.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dStore.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dResources.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/Libraries.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/Prefabs.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/Streaming.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/io/W3dContainer.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/script/BindsGame.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/W3dRoots.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/W3dScene.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/base/w3dlog.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/base/W3dInteractionState.cpp
# config/mute del Core: W3dScript.cpp lo usa (ConfigMudo/ConfigSetMudo/ConfigGetStr...).
# Faltaba en el build del editor -> undefined symbols al linkear.
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/base/W3dConfig.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/input/W3dTouch.cpp      # pantalla tactil sin SDL (el editor engancha su receptor)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/input/W3dVibrate.cpp      # la vibracion (vibrar() de la actividad, por JNI)
# SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/w3dGraphics.cpp #1.1
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/graphics/gles2/w3dGraphicsGLES2.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/math/Vector3.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/math/Quaternion.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/math/Matrix4.cpp
# scripts lua: el modulo del Core + el interprete vendorizado (C plano, compila en NDK)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/script/W3dScript.cpp
# fisica minima del Core (velocidad + rebotes AABB): va SIEMPRE junto a W3dScript.cpp (registra sus binds)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dPhysics.cpp
# AUDIO (efectos de los juegos: beep()). Mixer del Core + salida SDL2 (el celular tiene sonido)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/audio/W3dAudio.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/audio/W3dAudioSDL.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/audio/W3dSynth.cpp
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/audio/W3dVolume.cpp        # volumen del proyecto (VolumenAplicarProyecto)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/input/W3dClipboardSDL.cpp     # portapapeles del IDE (SDL_SetClipboardText)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dRigid.cpp        # cuerpos rigidos (W3dRigidos*)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dColMesh.cpp      # colision contra mallas (colSuelo/colPared)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dHitbox.cpp        # hitbox + eventos alEntrar/alSalir/alTocar
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dRagdoll.cpp       # ragdolls + IK
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/physics/W3dNav.cpp                # navegacion (caminos)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/net/W3dNet.cpp                # jugar en red (binds red*)
SRC_FILES += $(PROJECT_ROOT)/libs/$(CORE)/audio/W3dMusic.cpp   # musica (W3dMusicRefrescarVolumenes)
SRC_FILES += $(filter-out %/lua.c %/luac.c,$(wildcard $(PROJECT_ROOT)/libs/Whisk3DCore/thirdparty/lua/src/*.c))

# El APK normal no necesita el interprete de pruebas de escritorio (--script).
# El interprete Lua del proyecto, en Whisk3DCore/script, siempre se incluye.
ifneq ($(W3D_BUILD_TESTS),1)
SRC_FILES := $(filter-out $(PROJECT_ROOT)/main/test/%,$(SRC_FILES))
endif

SRC_FILES += $(shell find $(PROJECT_ROOT)/thirdparty/draco -name '*.cc')
SRC_FILES += $(PROJECT_ROOT)/thirdparty/basisu/transcoder/basisu_transcoder.cpp $(PROJECT_ROOT)/thirdparty/basisu/zstd/zstddeclib.c
LOCAL_SRC_FILES := $(patsubst $(MY_PATH)/%,%,$(SRC_FILES)) AndroidVideoPreview.cpp

# shim:
LOCAL_C_INCLUDES := \
$(MY_PATH)/shim \
$(PROJECT_ROOT) \
$(PROJECT_ROOT)/main \
$(PROJECT_ROOT)/main/app \
$(PROJECT_ROOT)/main/config \
$(PROJECT_ROOT)/main/io \
$(PROJECT_ROOT)/main/undo \
$(PROJECT_ROOT)/main/ui \
$(PROJECT_ROOT)/main/ui/ViewPorts \
$(PROJECT_ROOT)/main/ui/GeometriaUI \
$(PROJECT_ROOT)/libs/$(CORE) \
$(PROJECT_ROOT)/libs/$(CORE)/base \
$(PROJECT_ROOT)/libs/$(CORE)/graphics \
$(PROJECT_ROOT)/libs/$(CORE)/io \
$(PROJECT_ROOT)/libs/$(CORE)/objects \
$(PROJECT_ROOT)/libs/$(CORE)/render \
$(PROJECT_ROOT)/libs/$(CORE)/config \
$(PROJECT_ROOT)/libs/$(CORE)/edit \
$(PROJECT_ROOT)/libs/$(CORE)/script \
$(PROJECT_ROOT)/libs/$(CORE)/importers \
$(PROJECT_ROOT)/libs/$(CORE)/thirdparty \
$(PROJECT_ROOT)/libs/$(CORE)/thirdparty/quirc \
$(PROJECT_ROOT)/libs \
$(PROJECT_ROOT)/libs/WhiskUI/widgets \
$(PROJECT_ROOT)/libs/WhiskUI/text \
$(PROJECT_ROOT)/libs/WhiskUI/draw \
$(PROJECT_ROOT)/libs/WhiskUI/theme \
$(PROJECT_ROOT)/libs/WhiskUI/core \
$(PROJECT_ROOT)/thirdparty \
$(PROJECT_ROOT)/libs/Whisk3DCore/thirdparty/lua/src \
$(PROJECT_ROOT)/thirdparty/SDL2/include $(PROJECT_ROOT)/thirdparty/draco

LOCAL_CPP_FEATURES := exceptions rtti
# lua (C): Android es linux -> posix, sin readline
# FIX 32-bit: en armeabi-v7a con -D_FILE_OFFSET_BITS=64 (NDK 27), fseeko/ftello quedan
# detras de __INTRODUCED_IN(24) pero APP_PLATFORM es android-21 -> 'call to undeclared
# function fseeko/ftello'. Forzamos a Lua a su version long-based (fseek/ftell), que solo
# afecta a los .c de Lua (l_fseek/l_ftell/l_seeknum solo se usan en liolib.c).
LOCAL_CFLAGS := -DLUA_USE_POSIX -DW3D_ENABLE_AUDIO '-Dl_fseek(f,o,w)=fseek(f,o,w)' '-Dl_ftell(f)=ftell(f)' -Dl_seeknum=long
# El APK toma la version de Gradle. La fecha nativa sirve de respaldo.
LOCAL_CPPFLAGS := -DW3D_GLTF_CODECS=1 -std=c++17 -DW3D_VERSION=\"$(shell date +%y.%m.%d)\"

ifneq ($(W3D_BUILD_TESTS),1)
LOCAL_CPPFLAGS += -DW3D_NO_TESTS
endif

LOCAL_SHARED_LIBRARIES := SDL2
#LOCAL_LDLIBS := -lGLESv1_CM -llog -landroid # Descomentar si en un futuro se necesitan builds 1.1
LOCAL_LDLIBS := -lGLESv2 -llog -landroid -lmediandk

include $(BUILD_SHARED_LIBRARY)

# Los directorios cambian al quitar una fuente. En ese caso hay que volver a enlazar.
$(LOCAL_BUILT_MODULE): $(sort $(dir $(SRC_FILES)))

# El NDK atribuye los objetos al ultimo Android.mk incluido. Cargar SDL2 al
# final para que los cambios en las opciones de main invaliden sus objetos.
include $(PROJECT_ROOT)/thirdparty/SDL2/Android.mk
