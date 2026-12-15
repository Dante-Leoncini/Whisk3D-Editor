#ifndef W3D_COLORS_H
#define W3D_COLORS_H

#include <string>
#include <cstdio>

#ifdef _WIN32
#ifndef W3D_SYMBIAN
    #include <windows.h>
#endif
#endif

#ifdef W3D_SYMBIAN
    #include <GLES/gl.h>
#else
    #include <GL/gl.h>
#endif

// Colores propios del editor 3D (ejes, piso, gizmos de transformacion, overlays de
// normales, seleccion). No van en Whisk3D-UI (que es una libreria de UI generica).
enum W3dColorID {
    W3dColor_orangeFace = 0,
    W3dColor_redAxis,
    W3dColor_LineFloor,
    W3dColor_LineFloorRed,
    W3dColor_LineFloorGreen,
    W3dColor_ColorTransformX,
    W3dColor_ColorTransformY,
    W3dColor_ColorTransformZ,
    W3dColor_normalVertex,
    W3dColor_normalCustom,
    W3dColor_normalFace,
    W3dColor_selectionInactive,
    W3dColor_COUNT
};

extern float   W3dColors[W3dColor_COUNT][4];
extern GLubyte W3dColorsUbyte[W3dColor_COUNT][4];

// Devuelve el W3dColorID del nombre, o -1 si no es un color del editor.
int  editorColorIdByName(const char* name);

// Carga los colores del editor desde un skin.start (ignora nombres que no reconoce).
bool loadEditorColorsW3d(const char* aPath);

// Copia la paleta (UI + editor) a la paleta de RENDER del core (gRenderColors).
void SyncRenderColors();

enum { W3dThemeOriginal = 0 };
int W3dThemeCount();
const char* W3dThemeKey(int theme);
const char* W3dThemeLabel(int theme);
int W3dThemeFromKey(const std::string& key);
int W3dThemeActive();
void W3dThemeApply(int theme);

enum W3dVideoColor { VideoColorClip, VideoColorImage, VideoColorAudio, VideoColorObject, VideoColorCache, VideoColorCount };
float* W3dThemeVideoColor(W3dVideoColor role);
void W3dThemeReadVideoColor(const std::string& key, const std::string& value);
void W3dThemeWriteVideoColors(FILE* config);

#endif // W3D_COLORS_H
