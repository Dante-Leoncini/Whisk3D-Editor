// ============================================================================
//  Init de la UI COMPARTIDO (los 4 OS). Ver W3dInitUI.h.
// ============================================================================
#include "W3dInitUI.h"
#include "W3dLang.h"                       // idioma del sistema (los textos salen traducidos desde el primer frame)

#include "objects/Textures.h"          // Textures (vector global)
#include "objects/Materials.h"         // MaterialsSetBase (marca base del registro de materiales)
#include "w3dTexture.h"                // w3dEngine::LoadTexture
#include "w3dGraphics.h"               // w3dEngine: estado de graficos
#include "WhiskUI/text/font.h"                   // Font, WhiskFont
#include "WhiskUI/draw/icons.h"                  // CreateIcons, SetIconScale
#include "WhiskUI/widgets/card.h"                   // CalcCardUV
#include "WhiskUI/core/UI.h"                     // GlobalScale
#include "ViewPorts/WithBorder.h"      // CalcBorderUV
#include "ViewPorts/PopUp/ColorPicker.h" // CalcColorWheelUV (el circulo cromatico sale del mismo atlas)
#include "WhiskUI/draw/glesdraw.h"       // CalcScrollUV
#include "WhiskUI/text/W3dFont.h"      // W3dFontSetTexSize (atlas dinamico)
#include "io/SkinAtlas.h"              // el atlas armado al arrancar (font.png + iconos)

// skinDir de la plataforma (PC: res/Skins/<skin>/ ; Symbian: la carpeta privada, flat). Se guarda para
// que otros modulos (Fuente2D) carguen font.png del MISMO lugar que el editor, no de una ruta armada a
// mano con GetResDir() (que en Symbian es "" -> daba "/Skins/Whisk3D/font.png" y la UI2D quedaba SIN texto).
std::string g_skinDir;
void W3dInitUI(const std::string& skinDir) {
    g_skinDir = skinDir;
    // El IDIOMA va primero: la UI que se arma abajo ya pide sus textos con T(), asi que tiene que estar resuelto
    // antes. Aca y no en cada plataforma: este init lo comparten las cinco, y el detector ya sabe preguntarle a
    // cada SO por su lado. Las traducciones estan en disco (res/languages/): T() carga la del idioma elegido la
    // primera vez que la necesita, y solo esa.
    W3dLanguageFolder(skinDir);
    W3dLanguageDetect();
    // los menus declarativos se traducen solos: el toolkit llama este hook. Aca es donde el editor se lo presta.
    { extern const char* (*W3dMenuTranslate)(const char*); W3dMenuTranslate = T; }
    // los hints de atajo de los menus salen de la tabla de atajos (lo configurado, o la tecla del telefono)
    { extern std::string (*W3dMenuShortcutText)(const std::string&); extern std::string W3dShortcutMenuLabel(const std::string&);
      W3dMenuShortcutText = W3dShortcutMenuLabel; }

    // mismo ORDEN que esperan el resto de los modulos (constructor.cpp de PC):
    // 0=font (atlas), 1=origen, 2=cursor3d, 3=relationshipLine, 4=lampara
    static const char* files[5] = {
        "font.png", "origin.png", "cursor3d.png", "relationshipLine.png", "lamp.png"
    };

    int atlasW = 128, atlasH = 128; // tamano del atlas (font.png); fallback 128
    for (int i = 0; i < 5; i++) {
        Texture* t = new Texture(files[i]);
        // skinDir ya trae el separador final (cada OS pone el suyo: '/' o '\')
        std::string path = skinDir + files[i];
        unsigned int id = 0;
        int w = 0, h = 0;
        if (w3dEngine::LoadTexture(path.c_str(), id, &w, &h)) {
            t->iID = id;
            if (i == 0) { atlasW = w; atlasH = h; } // del atlas salen los UV
        }
        Textures.push_back(t);
    }

    // ATLAS DINAMICO: si el skin trae iconos individuales (atlas/icons/*.png) se arma
    // UNA textura al vuelo: font.png entero en el (0,0) -que deja validas las coords de
    // siempre de borde/cards/scroll/glifos- y cada icono empaquetado en el espacio libre.
    // Agregar un icono = tirar el png y listo. Sin la carpeta: el camino clasico intacto.
    IconRect rectsAtlas[ICON_TOTAL];
    unsigned texAtlas = 0; int aw = 0, ah = 0;
    bool atlasDynamic = SkinAtlasBuild(skinDir, &texAtlas, &aw, &ah, rectsAtlas);
    if (atlasDynamic) {
        if (Textures[0]->iID) w3dEngine::DeleteTexture(Textures[0]->iID);
        Textures[0]->iID = texAtlas;
        atlasW = aw; atlasH = ah;
    }
    // La fuente, los iconos y los bordes comparten el atlas del editor.
    const unsigned int skinTexture = Textures[0]->iID;
    if (skinTexture) {
        w3dEngine::TexSetNearest(skinTexture, true);
        w3dEngine::BindTexture(skinTexture);
        w3dEngine::TexFilter(false);
        w3dEngine::BindTexture(0);
    }

    // ESTAS 5 SON DE LA UI y medio editor las indexa por POSICION (Textures[0],
    // Textures[3], el "Textures[5 + id - 2]" del desplegable de Properties).
    // Fijarlas le dice al cache de texturas que este prefijo NO se libera ni se
    // reordena aunque se cierre el proyecto. Va JUSTO aca: lo que se cargue
    // despues ya es contenido.
    TexturesSetBase();
    TexturesSetKeepOrphans(true);   // el EDITOR: una textura sin usuarios sigue en la biblioteca (Purge Orphans la saca)
    // ...y lo MISMO con los materiales: los que existan a esta altura son del
    // editor y no se podan al cerrar un proyecto (ver Materials.h). Sin esta marca
    // no habia forma de podar `Materials`, y reabrir un proyecto en el mismo
    // proceso duplicaba TODOS sus materiales con sufijo ".001".
    MaterialsSetBase();
    { extern bool g_shaderTimeTimeLine; g_shaderTimeTimeLine = true; }   // (w3d_time = la linea de tiempo)

    // UI armada sobre el atlas: UVs del 9-patch, scrollbar, tarjetas, iconos y la fuente
    CalcBorderUV(atlasW, atlasH);
    CalcScrollUV(atlasW, atlasH);
    CalcCardUV(atlasW, atlasH);
    CalcColorWheelUV(atlasW, atlasH);
    if (atlasDynamic) CreateIconsFrom(rectsAtlas, atlasW, atlasH);
    else               CreateIcons(atlasW, atlasH);
    W3dFontSetTexSize(atlasW, atlasH);
    SetIconScale(GlobalScale);

    WhiskFont = new Font(atlasW, atlasH, Textures[0]->iID);
    WhiskFont->SetScale(GlobalScale);
    // el atlas EXTENDIDO (acentos que no estan en font.png, ss, l con barra, el cirilico...): se carga recien cuando
    // un texto lo necesita. En ingles o en espaniol puede no cargarse nunca (ver tools/fuente_ext.py)
    WhiskFont->SetAtlasExtended(skinDir + "font-ext.png");
}

void W3dInitGraphics() {
    // baseline del pipeline fijo, COMUN a los 4 OS. El render por-frame ajusta
    // depth/textura/luz; esto es solo el estado inicial.
    w3dEngine::Enable(w3dEngine::DepthTest);
    w3dEngine::Enable(w3dEngine::CullFace);
    w3dEngine::Enable(w3dEngine::Texture2D);
    w3dEngine::Enable(w3dEngine::Lighting);
    w3dEngine::Enable(w3dEngine::Normalize);   // renormalizar tras escalar
    w3dEngine::SmoothShading(true);
    w3dEngine::FastPerspective();

    // matriz de textura en identidad (los UV ya vienen en [0,1])
    w3dEngine::MatrixMode(w3dEngine::TextureMatrix);
    w3dEngine::LoadIdentity();
    w3dEngine::MatrixMode(w3dEngine::ModelView);

    // arrays del pipeline fijo
    w3dEngine::EnableArray(w3dEngine::VertexArray);
    w3dEngine::EnableArray(w3dEngine::TexCoordArray);
    w3dEngine::EnableArray(w3dEngine::NormalArray);
}
