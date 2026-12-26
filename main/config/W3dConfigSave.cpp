#include "ui/ViewPorts/TransformUI.h"
// ============================================================================
//  Guardar el config.start. El load vive en main.cpp desde siempre; el SAVE no existia -- el config se editaba a mano
//  con un editor de texto. La tarjeta "Ajustes" de Properties necesita escribirlo, asi que aca esta el otro lado.
//
//  Se escriben TODAS las claves que el load sabe leer, no solo las que toca la UI: si se escribieran solo algunas,
//  guardar borraria lo que el usuario haya puesto a mano en el resto.
// ============================================================================
#include "variables.h"
#include "graphics/w3dGraphics.h"
#include "graphics/w3dBackend.h"
#include "app/W3dWindowsTitleBar.h"
#include "W3dLang.h"
#include "w3dFilesystem.h"
#include "ui/W3dColors.h"
#include <stdio.h>
#include <string>
#ifdef W3D_SYMBIAN
#include <sstream>
#endif

int W3dViewportAABackend() {
#ifdef W3D_MULTIBACKEND
    return w3dEngine::ActiveBackend();
#else
    return w3dEngine::PassesWithShader() ? w3dEngine::BackendGLES2 : w3dEngine::BackendOpenGL;
#endif
}

bool W3dViewportMSAAAvailable(int backend) {
#if defined(W3D_MULTIBACKEND) || defined(__ANDROID__)
    return backend != w3dEngine::BackendVulkan;
#else
    (void)backend;
    return false;
#endif
}

int Config::ViewportAA(int backend) const {
    const int mode = viewportAntialias[backend];
    if (mode == -1) return enableAntialiasing && W3dViewportMSAAAvailable(backend) ? W3dViewportMSAA : W3dViewportAAOff;
    if (mode == W3dViewportMSAA && W3dViewportMSAAAvailable(backend)) return mode;
    if (backend != w3dEngine::BackendOpenGL && mode >= W3dRenderOpt::FXAAFast && mode <= W3dRenderOpt::TemporalAA)
        return mode;
    return W3dViewportAAOff;
}

// Donde escribirlo: la carpeta ESCRIBIBLE del usuario (SDL_GetPrefPath; main.cpp lo lee de ahi si existe). res/ puede
// ser de solo lectura: el AppImage monta la imagen, el .deb instala en /usr/share, Android lo tiene adentro del APK.
// WEB: la carpeta del usuario (SDL_GetPrefPath = /libsdl/Whisk3D/Whisk3D/) esta montada sobre IndexedDB (IDBFS, ver el
// preRun de platform/web/shell.html). Escribir un archivo lo deja en la RAM de la pagina; esto lo vuelca a IndexedDB
// (en un rato, juntando varias escrituras) para que sobreviva a recargar la URL. Fuera del navegador no hace nada.
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
void W3dWebPersist(){
#ifdef __EMSCRIPTEN__
    EM_ASM({
        if (typeof FS === 'undefined' || !FS.syncfs) return;
        if (Module.__w3dSync) clearTimeout(Module.__w3dSync);
        Module.__w3dSync = setTimeout(function () {
            Module.__w3dSync = 0;
            FS.syncfs(false, function (err) { if (err) console.warn('w3d: no se pudo guardar en IndexedDB', err); });
        }, 250);
    });
#endif
}

static std::string W3dConfigPath(){
    return w3dFileSystem::GetUserDataDir() + "/config.ini";
}

#ifdef W3D_SYMBIAN
void W3dConfigLoadEditorPreferences() {
    std::istringstream config(w3dFileSystem::ReadTextFile(W3dConfigPath()));
    std::string line;
    while (std::getline(config, line)) {
        std::istringstream entry(line);
        std::string key, separator, value;
        if (!(entry >> key >> separator >> value) || separator != "=") continue;
        if (key == "theme") cfg.themeKey = W3dThemeKey(W3dThemeFromKey(value));
        else if (key == "transformSensitivity") SetTransformSensitivity((float)atof(value.c_str()));
        else if (key == "liveTextureModifiers") cfg.liveTextureModifiers = (value == "true" || value == "1");
        else W3dThemeReadVideoColor(key, value);
    }
    W3dThemeApply(W3dThemeFromKey(cfg.themeKey));
}
#endif

// true = se escribio. false = no se pudo (disco lleno, carpeta de solo lectura, Android sin permiso...).
// NO se toca cfg: el que llama ya la dejo como quiere; aca solo se vuelca.
bool W3dConfigSave(){
    const std::string path = W3dConfigPath();
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;

    fprintf(f, "fullscreen = %s\n",         cfg.fullscreen ? "true" : "false");
    fprintf(f, "enableAntialiasing = %s\n", cfg.enableAntialiasing ? "true" : "false");
    fprintf(f, "viewportAAOpenGL = %d\n", cfg.viewportAntialias[w3dEngine::BackendOpenGL]);
    fprintf(f, "viewportAAGLES2 = %d\n", cfg.viewportAntialias[w3dEngine::BackendGLES2]);
    fprintf(f, "viewportAAVulkan = %d\n", cfg.viewportAntialias[w3dEngine::BackendVulkan]);
    fprintf(f, "mipmaps = %s\n",            cfg.mipmaps ? "true" : "false");
    fprintf(f, "transformSensitivity = %.9g\n", (double)TransformSensitivity());
    fprintf(f, "liveTextureModifiers = %s\n", cfg.liveTextureModifiers ? "true" : "false");
    fprintf(f, "scale = %d\n",              cfg.scale);
    fprintf(f, "width = %d\n",              cfg.width);
    fprintf(f, "height = %d\n",             cfg.height);
    fprintf(f, "displayIndex = %d\n",       cfg.displayIndex);
    fprintf(f, "newUser = %s\n",            cfg.newUser ? "true" : "false");
    // AUTO KEY: preferencia del EDITOR (ver el comentario en variables.h). Se escribe desde el
    // boton del timeline para que quede prendido de una sesion a la otra.
    fprintf(f, "autoKey = %s\n",            cfg.autoKey ? "true" : "false");
    fprintf(f, "SkinName = %s\n",           cfg.SkinName.c_str());
    fprintf(f, "theme = %s\n",              cfg.themeKey.c_str());
    W3dThemeWriteVideoColors(f);
#ifdef _WIN32
    fprintf(f, "titleBarTheme = %s\n",      W3dTitleBarThemeKey(g_windowsTitleBarTheme));
#endif
    fprintf(f, "graphicsAPI = %s\n",        cfg.graphicsAPI.c_str());
    // raiz del repo para Compilar (la fija el usuario en Ajustes cuando el editor corre instalado). Solo se
    // escribe si hay una: sin valor no se escribe la clave, asi un editor "desde el arbol" no la clava vacia.
    if (!cfg.repoPath.empty()) fprintf(f, "repoPath = %s\n", cfg.repoPath.c_str());
    fprintf(f, "logs = %d\n",               cfg.logs);
    fprintf(f, "systemKeyboard = %s\n",     cfg.keyboardSystem ? "true" : "false");
    // "auto" = seguir al sistema (lo que hace si la clave no esta). Un idioma explicito PISA la deteccion: el que
    // quiere el editor en ingles con Windows en espaniol tiene que poder. Si el usuario NUNCA eligio idioma
    // (g_languageForced false), se escribe "auto": guardar otro ajuste no debe clavar el idioma detectado.
    fprintf(f, "language = %s\n",           g_languageForced ? W3dLanguageCode(g_language) : "auto");

    // el ferror/fclose es parte del resultado: con stdio bufferado el disco lleno recien
    // aparece en el FLUSH de fclose, y descartarlo devolvia true con el config a medio escribir
    bool ok = (ferror(f) == 0);
    if (fclose(f) != 0) ok = false;
    W3dWebPersist();   // web: que sobreviva a recargar la pagina
    return ok;
}
