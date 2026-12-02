#include "W3dColors.h"
#include "WhiskUI/theme/colors.h"       // ColorList (colores genericos de la UI)
#include "objects/RenderColors.h"  // gRenderColors del core

#include <fstream>
#include <sstream>
#include <string>
#include <cstring>

float W3dColors[W3dColor_COUNT][4] = {
    { 0.94f,  0.59f,  0.17f,  0.25f },  // naranjaFace
    { 0.757f, 0.757f, 0.757f, 1.0f  },  // rojoEje
    { 0.22f,  0.22f,  0.22f,  1.0f  },  // LineaPiso
    { 0.56f,  0.23f,  0.28f,  1.0f  },  // LineaPisoRoja
    { 0.38f,  0.53f,  0.15f,  1.0f  },  // LineaPisoVerde
    { 0.88f,  0.48f,  0.54f,  1.0f  },  // ColorTransformX
    { 0.65f,  0.81f,  0.38f,  1.0f  },  // ColorTransformY
    { 0.46f,  0.67f,  0.89f,  1.0f  },  // ColorTransformZ
    { 1.0f,   1.0f,   0.0f,   1.0f  },  // normalVertex
    { 1.0f,   0.0f,   1.0f,   1.0f  },  // normalCustom
    { 0.0f,   1.0f,   1.0f,   1.0f  },  // normalFace
    { 0.55f,  0.85f,  0.0f,   1.0f  }   // seleccionInactiva
};

GLubyte W3dColorsUbyte[W3dColor_COUNT][4] = {
    { (GLubyte)(0.94*255),  (GLubyte)(0.59*255),  (GLubyte)(0.17*255),  (GLubyte)(0.25*255) },
    { (GLubyte)(0.757*255), (GLubyte)(0.757*255), (GLubyte)(0.757*255), 255 },
    { (GLubyte)(0.22*255),  (GLubyte)(0.22*255),  (GLubyte)(0.22*255),  255 },
    { (GLubyte)(0.56*255),  (GLubyte)(0.23*255),  (GLubyte)(0.28*255),  255 },
    { (GLubyte)(0.38*255),  (GLubyte)(0.53*255),  (GLubyte)(0.15*255),  255 },
    { (GLubyte)(0.88*255),  (GLubyte)(0.48*255),  (GLubyte)(0.54*255),  255 },
    { (GLubyte)(0.65*255),  (GLubyte)(0.81*255),  (GLubyte)(0.38*255),  255 },
    { (GLubyte)(0.46*255),  (GLubyte)(0.67*255),  (GLubyte)(0.89*255),  255 },
    { 255, 255, 0,   255 },
    { 255, 0,   255, 255 },
    { 0,   255, 255, 255 },
    { (GLubyte)(0.55*255), (GLubyte)(0.85*255), 0, 255 }
};

int editorColorIdByName(const char* name) {
    std::string n(name);
    if (n == "orangeFace") return W3dColor_orangeFace;
    if (n == "redAxis") return W3dColor_redAxis;
    if (n == "LineFloor") return W3dColor_LineFloor;
    if (n == "LineRedFloor") return W3dColor_LineFloorRed;
    if (n == "LineGreenFloor") return W3dColor_LineFloorGreen;
    if (n == "ColorTransformX") return W3dColor_ColorTransformX;
    if (n == "ColorTransformY") return W3dColor_ColorTransformY;
    if (n == "ColorTransformZ") return W3dColor_ColorTransformZ;
    if (n == "normalVertex") return W3dColor_normalVertex;
    if (n == "normalCustom") return W3dColor_normalCustom;
    if (n == "normalFace") return W3dColor_normalFace;
    if (n == "inactiveSelection") return W3dColor_selectionInactive;
    return -1;
}

bool loadEditorColorsW3d(const char* aPath) {
    std::ifstream file(aPath);
    if (!file.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream ls(line);
        std::string name;
        float r, g, b, a;
        if (!(ls >> name >> r >> g >> b >> a)) continue;
        int id = editorColorIdByName(name.c_str());
        if (id < 0) continue;
        W3dColors[id][0] = r;
        W3dColors[id][1] = g;
        W3dColors[id][2] = b;
        W3dColors[id][3] = a;
        W3dColorsUbyte[id][0] = (GLubyte)(r * 255.0f);
        W3dColorsUbyte[id][1] = (GLubyte)(g * 255.0f);
        W3dColorsUbyte[id][2] = (GLubyte)(b * 255.0f);
        W3dColorsUbyte[id][3] = (GLubyte)(a * 255.0f);
    }
    return true;
}

static void SyncRenderPalette() {
    for (int k = 0; k < 4; k++) {
        gRenderColors[RC_wireframe][k]    = ColorList[static_cast<int>(ColorID::grayUI)][k];
        gRenderColors[RC_selActive][k]    = ColorList[static_cast<int>(ColorID::accent)][k];
        gRenderColors[RC_selInactive][k]  = W3dColors[W3dColor_selectionInactive][k];
        gRenderColors[RC_normalFace][k]   = W3dColors[W3dColor_normalFace][k];
        gRenderColors[RC_normalVert][k]   = W3dColors[W3dColor_normalVertex][k];
        gRenderColors[RC_normalCustom][k] = W3dColors[W3dColor_normalCustom][k];
        gRenderColors[RC_gizmoDark][k]    = ColorList[static_cast<int>(ColorID::accentDark)][k];
        gRenderColors[RC_editEdge][k]     = W3dColors[W3dColor_LineFloor][k];   // la jaula del Edit Mode (EditMesh, Core)
    }
}

void SyncRenderColors() {
    SyncRenderPalette();
    // El importador de rutinas antiguas compara contra el fondo original del skin.
    std::memcpy(gRenderColors[RC_background], ColorList[ColorID::background], sizeof(gRenderColors[RC_background]));
}

namespace {
struct EditorTheme {
    const char* key;
    const char* label;
    unsigned long ui[ColorID::Count];
    unsigned long grid;
    unsigned long inactiveSelection;
};

// Paleta en el orden de ColorID. Las últimas dos filas de cada paleta son la regla/casillas y los controles.
const EditorTheme kThemes[] = {
    { "original", "Original", { 0 }, 0, 0 },
    { "light", "Light theme",
      { 0xE8EAF0, 0x20242E, 0x1A4FC4, 0xCCD9FF, 0xD6DAE3, 0xF5F6FA, 0xDFE4EF,
        0, 0x424B60, 0xABB4C6,
        0xD6E0F1, 0xD8DEE8, 0x2354BE, 0xF7FAFF,
        0xE8EAF0, 0xF5F6FA, 0x1A4FC4 }, 0xA0AABD, 0x5875B7 },
    { "dark-pink", "Dark pink theme",
      { 0x18131C, 0xFAEAF6, 0xF493C6, 0x713960, 0x100C14, 0x281D2B, 0x3B2B40,
        0, 0xD9C6D8, 0x5B435E,
        0x4B3449, 0x534953, 0xE992BF, 0x271329,
        0x18131C, 0x281D2B, 0xF493C6 }, 0x392943, 0xC077AA },
    { "dark-blue", "Dark blue theme",
      { 0x111924, 0xEDF5FF, 0x85B8FF, 0x294F86, 0x0B121B, 0x1A2636, 0x25374F,
        0, 0xBDCBDE, 0x415775,
        0x284460, 0x414F63, 0x82B0F2, 0x101B31,
        0x111924, 0x1A2636, 0x85B8FF }, 0x2B405B, 0x648DC7 },
    { "dark-red", "Dark red accent theme",
      { 0x171516, 0xFCF3F2, 0xFF7B7D, 0x703239, 0x100E0F, 0x252123, 0x37292C,
        0, 0xD9C8C8, 0x584348,
        0x4A3036, 0x514548, 0xF99093, 0x2D0E15,
        0x171516, 0x252123, 0xFF7B7D }, 0x403034, 0xCC6B72 }
};

int g_activeTheme = W3dThemeOriginal;
float g_originalUI[ColorID::Count][4];
GLubyte g_originalUIBytes[ColorID::Count][4];
float g_originalEditor[W3dColor_COUNT][4];
GLubyte g_originalEditorBytes[W3dColor_COUNT][4];

void SetPaletteRGB(unsigned long rgb, float* values, GLubyte* bytes) {
    for (int c = 0; c < 3; c++) {
        bytes[c] = (GLubyte)((rgb >> (16 - c * 8)) & 255);
        values[c] = bytes[c] / 255.0f;
    }
    bytes[3] = 255;
    values[3] = 1.0f;
}
}

int W3dThemeCount() { return sizeof(kThemes) / sizeof(kThemes[0]); }
const char* W3dThemeKey(int theme) { return kThemes[theme].key; }
const char* W3dThemeLabel(int theme) { return kThemes[theme].label; }
int W3dThemeActive() { return g_activeTheme; }

int W3dThemeFromKey(const std::string& key) {
    for (int i = 0; i < W3dThemeCount(); i++)
        if (key == kThemes[i].key) return i;
    return W3dThemeOriginal;
}

void W3dThemeApply(int theme) {
    if (theme < 0 || theme >= W3dThemeCount() || theme == g_activeTheme) return;
    if (g_activeTheme == W3dThemeOriginal) {
        std::memcpy(g_originalUI, ColorList, sizeof(ColorList));
        std::memcpy(g_originalUIBytes, ColorListUbyte, sizeof(ColorListUbyte));
        std::memcpy(g_originalEditor, W3dColors, sizeof(W3dColors));
        std::memcpy(g_originalEditorBytes, W3dColorsUbyte, sizeof(W3dColorsUbyte));
    }
    if (theme == W3dThemeOriginal) {
        std::memcpy(ColorList, g_originalUI, sizeof(ColorList));
        std::memcpy(ColorListUbyte, g_originalUIBytes, sizeof(ColorListUbyte));
        std::memcpy(W3dColors, g_originalEditor, sizeof(W3dColors));
        std::memcpy(W3dColorsUbyte, g_originalEditorBytes, sizeof(W3dColorsUbyte));
    } else {
        const EditorTheme& palette = kThemes[theme];
        for (int i = 0; i < ColorID::Count; i++)
            if (i != ColorID::blackTransparent)
                SetPaletteRGB(palette.ui[i], ColorList[i], ColorListUbyte[i]);
        SetPaletteRGB(palette.grid, W3dColors[W3dColor_LineFloor], W3dColorsUbyte[W3dColor_LineFloor]);
        SetPaletteRGB(palette.inactiveSelection, W3dColors[W3dColor_selectionInactive], W3dColorsUbyte[W3dColor_selectionInactive]);
    }
    g_activeTheme = theme;
    SyncRenderPalette();
}
