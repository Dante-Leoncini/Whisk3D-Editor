// ============================================================================
//  HomePopup.cpp - la pantalla de inicio (ver el .h)
// ============================================================================
#include "w3dGraphics.h"
#include "w3dTexture.h"
#include "W3dLang.h"
#include "HomePopup.h"
#include "ViewPorts/LayoutInput.h"   // LayoutKey
#include "WhiskUI/core/UI.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/draw/icons.h"
#include "WhiskUI/draw/glesdraw.h"    // W3dDrawStrip4
#include "objects/Textures.h"
#include "render/RenderOptions.h"   // g_redraw
#include "config/W3dRecent.h"
#include "config/W3dLayouts.h"        // los layouts guardados: la lista de "Nuevo archivo"
#include "config/W3dProfile.h"       // W3dNowMs (el giro del engranaje)
#include "config/w3dVersion.h"
#include "w3dFilesystem.h"
#include "WhiskUI/widgets/card.h"     // CardUV: el relleno liso
#include "input/W3dClipboard.h"
#include <algorithm>
#include <cstring>
#ifdef W3D_SYMBIAN
#include <apgcli.h>
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#elif defined(W3D_ANDROID_OLD)
#include <jni.h>
#include <SDL2/SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#include <cstdio>

HomePopup* homePopup = NULL;

static const int kRecent = 5;
static const char* kPage = "whisk3d.com.ar";

namespace {
const char* const providers[] = { "Cafecito", "Patreon" };
const char* const links[] = { "https://cafecito.app/danteleoncini", "https://www.patreon.com/c/dante_leoncini" };
const char* const supportText[] = {
    "Whisk3D IS and WILL REMAIN free software. We run no ads and never sell your personal data. We don't track your activity. Whisk3D is supported solely by its community and donations.",
    "Our goal is for anyone to be able to create 3D models, animations or games without having to spend thousands of dollars on hardware and licenses. Create whenever you want, however you want, with whatever you want.",
    "Donations help improve the editor, maintain the server, create tutorials and videos, and share Whisk3D online and at events."
};

bool OpenBrowserLink(const char* url) {
#ifdef W3D_SYMBIAN
    RApaLsSession apps;
    if (apps.Connect() != KErrNone) return false;
    TBuf<128> address;
    address.Copy(TPtrC8(reinterpret_cast<const TUint8*>(url)));
    TThreadId thread;
    const TInt error = apps.StartDocument(address, TUid::Uid(0x10008d39), thread);
    apps.Close();
    return error == KErrNone;
#elif defined(__EMSCRIPTEN__)
    return EM_ASM_INT({
        var tab = window.open('about:blank', '_blank');
        if (!tab) return 0;
        tab.opener = null;
        tab.location.href = UTF8ToString($0);
        return 1;
    }, url) != 0;
#elif defined(W3D_ANDROID_OLD)
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity) return false;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(cls, "openBrowserLink", "(Ljava/lang/String;)Z");
    jstring link = env->NewStringUTF(url);
    bool ok = method && link && env->CallBooleanMethod(activity, method, link);
    if (env->ExceptionCheck()) { env->ExceptionClear(); ok = false; }
    env->DeleteLocalRef(link);
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return ok;
#elif SDL_VERSION_ATLEAST(2, 0, 14)
    return SDL_OpenURL(url) == 0;
#else
    return false;
#endif
}

// Cuenta glifos de la fuente bitmap. Una URL larga también se puede leer en un teléfono angosto.
void WrapLines(const std::string& text, int cols, std::vector<std::string>& out) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = start, space = start;
        for (int n = 0; n < cols && end < text.size(); ++n) {
            if (text[end] == ' ') space = end;
            UTF8_Char(text.c_str(), end);
        }
        if (end < text.size() && text[end] != ' ' && space > start) end = space;
        out.push_back(text.substr(start, end - start));
        start = text.find_first_not_of(' ', end);
    }
}
} // namespace

HomePopup::HomePopup() : PopUpBase("Start") {
    texReflection = texMask = texBorder = texCenter = texText = 0;
    texTextW = texTextH = 0;
    sel = 0; pressed = -1; t0 = 0;
    page = Start;
    student = heart = cup = patreon = 0;
    down = sliding = false;
    startY = initialScroll = 0;
    measuredWidth = -1;
    rect = new Card(NULL, 1, 1);
    width = height = headerHeight = sideLogo = rowHeight = yRows = yRecentTitle = 0;
    yLogo = colX = colW = 0;
}
HomePopup::~HomePopup() { delete rect; }

// las texturas del logo, de res/ (en Android salen del APK, en la web del paquete)
static unsigned int LoadLogo(const char* name, int* pw = NULL, int* ph = NULL) {
    unsigned int id = 0;
    int w = 0, h = 0;
#ifdef W3D_SYMBIAN
    // (Symbian: GetResDir() es "": todo va en la carpeta privada, la de la skin -> <privada>\home\, ver los .pkg)
    extern std::string g_skinDir;
    const std::string path = g_skinDir + "home\\" + name;
#else
    const std::string path = w3dFileSystem::GetResDir() + "/home/" + name;
#endif
    if (!w3dEngine::LoadTexture(path.c_str(), id, &w, &h)) return 0;
    if (pw) *pw = w;
    if (ph) *ph = h;
    return id;
}

void HomePopup::Open() {
    recent = W3dRecent(kRecent);
    SetPage(Start, false);
    if (!student) student = LoadLogo("student.png");
    if (!heart) heart = LoadLogo("heart.png");
    if (!texReflection) texReflection = LoadLogo("reflection.png");
    if (!texMask) texMask = LoadLogo("mask.png");
    if (!texBorder) texBorder = LoadLogo("border.png");
    if (!texCenter) texCenter = LoadLogo("center.png");
    if (!texText) texText = LoadLogo("text.png", &texTextW, &texTextH);
    // "Nuevo archivo" RESALTADO al abrir: con el teclado se arranca con un OK / Enter. Con el DEDO (Android, un Symbian
    // tactil: HomePopupNoHighlight) sin resaltado, que parecia apretado
#if defined(__ANDROID__)
    sel = -1;
#else
    sel = 0;
#endif
    pressed = -1;
    t0 = W3dNowMs();
    PopUpActive = this;
    g_redraw = true;
}

// al cerrarse se LIBERA todo lo que trajo: las texturas del logo y la lista
void HomePopup::Close() {
    PopUpBase::Close();
    unsigned int* tex[] = { &texReflection, &texMask, &texBorder, &texCenter, &texText, &student, &heart, &cup, &patreon };
    for (size_t i = 0; i < sizeof(tex)/sizeof(*tex); i++) if (*tex[i]) { w3dEngine::DeleteTexture(*tex[i]); *tex[i] = 0; }
    std::vector<std::string>().swap(recent);
    std::vector<std::string>().swap(layouts);
    page = Start;
    pressed  = -1;
    g_redraw = true;
}

void HomePopupOpen() {
    if (!homePopup) homePopup = new HomePopup();
    if (PopUpActive && PopUpActive != homePopup) PopUpActive->Close();
    homePopup->Open();
}
void HomePopupClose() { if (homePopup && PopUpActive == homePopup) homePopup->Close(); }
bool HomePopupIsOpen() { return homePopup && PopUpActive == homePopup; }
void HomePopupNoHighlight() { if (homePopup) { homePopup->sel = -1; g_redraw = true; } }

// un RECTANGULO LISO (las lineas finas y el resaltado). Card es un 9-slice con esquinas de 2*GlobalScale: mas fino
// que eso se rompe (las lineas salian gruesas y claras). Las 4 esquinas toman el texel del medio de la tarjeta.
static void SmoothRect(int x0, int y0, int w, int h) {
    const GLfloat u = CardUV[5 * 2], v = CardUV[5 * 2 + 1];   // (el vertice 5 de la grilla 4x4: adentro del relleno)
    GLshort q[8] = { (GLshort)x0, (GLshort)y0, (GLshort)(x0 + w), (GLshort)y0,
                     (GLshort)x0, (GLshort)(y0 + h), (GLshort)(x0 + w), (GLshort)(y0 + h) };
    GLfloat uv[8] = { u, v, u, v, u, v, u, v };
    W3dDrawStrip4(q, uv);
}

// ---- el armado: una tarjeta AL MEDIO de la pantalla (con el borde redondeado y verde de las tarjetas de Whisk3D); el
//      ancho, el que entre (en un telefono parado, casi todo). Detras, el editor atenuado (kVeilStart) ----
static const float kVeilStart = 0.6f;   // lo negro del velo: el proyecto de fondo queda al 40%
void HomePopup::Layout() {
    width = std::max(1, std::min(46 * (int)CharacterWidthGS, MenuScreenW - 4 * gapGS));
    const int available = std::max(1, MenuScreenH - 4 * gapGS);
    if (measuredWidth != width || measuredHeight != available || measuredScale != GlobalScale) {
        measuredWidth = width;
        measuredHeight = available;
        measuredScale = GlobalScale;
        Measure(available);
    }
    popUpWindow->Resize(width, height);
    x = (MenuScreenW - width) / 2;
    y = (MenuScreenH - height) / 2;
    if (y < 2 * gapGS) y = 2 * gapGS;
}

void HomePopup::Measure(int available) {
    rowHeight = RowHeightGS + 2 * gapGS;
    colX = 0; colW = width;
    const int pad  = borderGS + gapGS * 2;
    const int foot = gapGS * 2 + RowHeightGS + pad;                // abajo del logo: la pagina y la version
    sideLogo = std::min(3 * rowHeight, colW * 38 / 100);
    yLogo = pad;
    headerHeight = page == Support ? 0 : pad + sideLogo + foot;
    yRows = headerHeight;
    yRecentTitle = yRows + 2 * rowHeight;
    tutorialsY = yRecentTitle + (recent.empty() ? 0 : ((int)recent.size() + 1) * rowHeight);
    copyY = page == Support ? pad : tutorialsY + rowHeight;
    // Primero medir sin riel. Si se necesita, reservar su ancho y envolver de nuevo.
    int content = 0;
    for (int pass = 0; pass < 2; ++pass) {
        WrapCopy(std::max(1, (colW - 2 * pad) / std::max(1, (int)CharacterWidthGS)));
        if (page == Support) yRows = copyY + (int)lines.size() * lineHeight() + gapGS;
        content = RowY(LastRow()) + rowHeight;
        height = std::min(content + 2 * borderGS, available);
        if (content + 2 * borderGS <= available || pass) break;
        colW -= borderGS + 8 * GlobalScale;
    }
    bar.ResizeScrollbar(width, height, 0, -content);
}
// EL ORDEN en pantalla: Nuevo archivo, Abrir... y despues el rotulo "Archivos recientes" con la lista (los numeros de
// fila no cambian: 0 = Nuevo archivo, 1..N = los recientes, N+1 = Abrir...)
int HomePopup::Rows() const {
    if (page == Support) return 3;
    if (page == Layouts) return 3 + (int)layouts.size();
    return 4 + (int)recent.size();
}

void HomePopup::WrapCopy(int cols) {
    lines.clear();
    if (page == Support) {
        for (size_t i = 0; i < sizeof(supportText)/sizeof(*supportText); ++i) {
            if (i) lines.push_back("");
            WrapLines(T(supportText[i]), cols, lines);
        }
    }
    if (!fallbackUrl.empty()) {
        lines.push_back("");
        WrapLines(T("Open this address in your browser"), cols, lines);
        WrapLines(fallbackUrl, cols, lines);
        if (page == Start) lines.push_back("");
    }
}

int HomePopup::RowY(int row) const {
    if (page == Support) return yRows + row * rowHeight;
    if (page == Layouts) return yRows + (row + 1) * rowHeight;
    const int n = (int)recent.size();
    if (row == n + 2) return tutorialsY;
    if (row == n + 3) return copyY + (int)lines.size() * lineHeight();
    if (row == n + 1) return yRows + rowHeight;
    return row == 0 ? yRows : yRecentTitle + row * rowHeight;
}
int HomePopup::LastRow() const { return Rows() - 1; }

static int OrderVisual(int row, int n) {
    return row == 0 || row >= n + 2 ? row : row == n + 1 ? 1 : row + 1;
}
static int OrderRow(int order, int n) {
    return order == 0 || order >= n + 2 ? order : order == 1 ? n + 1 : order - 1;
}
int HomePopup::RowIn(int mx, int my) const {
    if (!Contains(mx, my) || mx < x + colX || mx >= x + colX + colW) return -1;   // (solo en la columna)
    const int ly = my - y - bar.PosY;
    for (int f = 0; f < Rows(); f++) {
        const int fy = RowY(f);
        if (ly >= fy && ly < fy + rowHeight) return f;
    }
    return -1;
}

// la LISTA DE LAYOUTS (o de vuelta a la tarjeta de siempre). Se lee layouts.txt cada vez: uno recien guardado aparece
void HomePopup::SetPage(Page next, bool keyboard) {
    page = next;
    bar.PosY = 0;
    bar.mouseOverScrollYpress = down = sliding = false;
    measuredWidth = -1;
    fallbackUrl.clear();
    if (page == Support) {
        if (!cup) cup = LoadLogo("cafecito.png");
        if (!patreon) patreon = LoadLogo("patreon.png");
    }
    if (page == Layouts) layouts = W3dLayoutsNames();
    sel = keyboard && page != Support ? 0 : -1;
    pressed = -1;
    g_redraw = true;
}

void HomePopup::OpenLink(const char* url, int row) {
    if (OpenBrowserLink(url)) return;
    fallbackUrl = url;
    w3dEngine::W3dClipboardSet(fallbackUrl);
    measuredWidth = -1;
    Layout();
    Reveal(row);
    g_redraw = true;
}

void HomePopup::Pick(int row, bool keyboard) {
    if (row < 0 || row >= Rows()) return;
    if (page == Support) {
        if (row == 2) SetPage(Start, keyboard);
        else OpenLink(links[row], row);
        return;
    }
    if (page == Layouts) {
        const int L = (int)layouts.size();
        if (row == L + 2) { SetPage(Start, keyboard); return; }   // Ir atras
        if (row == 1) { Close(); NewVideoEditingProject(); return; }
        const std::string name = (row == 0) ? std::string() : layouts[(size_t)(row - 2)];
        Close();
        NewProjectWithLayout(name);
        return;
    }
    const int n = (int)recent.size();
    if (row == n + 2) {
        OpenLink("https://whisk3d.com.ar/manual.php?id=tutoriales", row);
        return;
    }
    if (row == n + 3) { SetPage(Support, keyboard); return; }
    if (row == 0) { SetPage(Layouts, keyboard); return; }   // a elegir el layout
    std::string path;
    if (row >= 1 && row <= n) path = recent[(size_t)(row - 1)];
    Close();   // (libera el logo; lo que sigue abre otra cosa)
    if (row <= n) { extern void OpenProjectFrom(const std::string&); OpenProjectFrom(path); }
    else { extern void ProjectOpenDialog(); ProjectOpenDialog(); }
}

// ---- dibujo ----
void HomePopup::Render() {
    // EL VELO: todo el editor atenuado detras (el proyecto se ve, mas oscuro)
    x = 0; y = 0;
    popUpWindow->Resize(MenuScreenW, MenuScreenH);
    initView();
    w3dEngine::BindTexture(Textures[0]->iID);   // el atlas de la UI (los rectangulos, los iconos y las letras)
    w3dEngine::Color4f(0.0f, 0.0f, 0.0f, kVeilStart);
    SmoothRect(0, 0, MenuScreenW, MenuScreenH);
    endView();
    // LA TARJETA, adelante
    Layout();
    initView();
    w3dEngine::BindTexture(Textures[0]->iID);
    const float* background = ColorList[static_cast<int>(ColorID::background)];
    const float* green      = ColorList[static_cast<int>(ColorID::accent)];
    w3dEngine::Color4f(background[0], background[1], background[2], 1.0f);
    popUpWindow->Render(false);
    w3dEngine::PushMatrix();
    w3dEngine::Translatef(0, (GLfloat)bar.PosY, 0);
    if (page != Support && headerHeight + bar.PosY > 0) DrawHeader();
    DrawRows();
    w3dEngine::PopMatrix();
    bar.DrawScrollbar(NULL);
    w3dEngine::Color4f(green[0], green[1], green[2], 1.0f);
    popUpWindow->RenderBorder(false);
    endView();
    if (texMask && page != Support && headerHeight + bar.PosY > 0) g_redraw = true;
}

void HomePopup::DrawHeader() {
    const int pad = borderGS + gapGS * 2;
    // LA CABECERA NEGRA (con las esquinas redondeadas de la tarjeta)
    w3dEngine::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
    rect->Resize(width, headerHeight); rect->RenderObject(false);
    // el logo y, a su derecha, "Whisk3D": los dos juntos, centrados. El texto, de un poco menos de la mitad del alto del
    // logo (o lo que entre a lo ancho de la columna)
    const int sep = gapGS * 3;
    int hText = sideLogo * 4 / 10, wText = 0;
    if (texText && texTextH > 0) {
        wText = hText * texTextW / texTextH;
        const int free = colW - 2 * pad - sideLogo - sep;
        if (wText > free) { wText = free; hText = wText * texTextH / texTextW; }
    } else {
        hText = 2 * LetterHeightGS;                                  // (sin la textura: la letra de la UI, al doble)
        wText = 2 * 7 * CharacterWidthGS;
    }
    const int x0 = (width - (sideLogo + sep + wText)) / 2;
    const float cx = (float)(x0 + sideLogo / 2), cy = (float)(yLogo + sideLogo / 2);
    GLshort v[8] = { 0, 0, (GLshort)sideLogo, 0, 0, (GLshort)sideLogo, (GLshort)sideLogo, (GLshort)sideLogo };
    GLfloat uv[8] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    w3dEngine::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    // EL ENGRANAJE, como en la intro de las demos (conversiones/intro_demos/make_intro_w3d.py): GIRA la forma (la
    // mascara y el borde, a 67,5 grados por segundo, como en la intro y en el sitio) y el REFLEJO QUEDA QUIETO
    const float ang = (float)((W3dNowMs() - t0) * 0.0675);
    if (texReflection && texMask) {
        // 1) el reflejo, quieto: el cuadrado verde con las franjas de luz (opaco, sobre la cabecera negra)
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)x0, (GLfloat)yLogo, 0);
        w3dEngine::BindTexture(texReflection);
        W3dDrawStrip4(v, uv);
        w3dEngine::PopMatrix();
        // 2) la mascara girando, MULTIPLICANDO: lo de afuera del engranaje queda negro (como la cabecera). Su quad es 1,5
        //    veces el cuadrado (las UV de -0,25 a 1,25 con la textura en Clamp: su borde es negro) para que, girada,
        //    lo tape siempre entero; y se recorta (scissor) al cuadrado del reflejo para no oscurecer nada mas
        const int top = std::max(0, yLogo + bar.PosY);
        const int bottom = std::min(height, yLogo + bar.PosY + sideLogo);
        w3dEngine::Scissor(x + x0, W3dScreenHeight - y - bottom, sideLogo, std::max(0, bottom - top));
        w3dEngine::BindTexture(texMask);
        w3dEngine::TexWrap(false);
        w3dEngine::BlendMode(1);
        const GLshort m = (GLshort)(sideLogo * 3 / 4);
        GLshort vm[8] = { (GLshort)-m, (GLshort)-m, m, (GLshort)-m, (GLshort)-m, m, m, m };
        GLfloat uvm[8] = { -0.25f, -0.25f, 1.25f, -0.25f, -0.25f, 1.25f, 1.25f, 1.25f };
        w3dEngine::PushMatrix();
        w3dEngine::Translatef(cx, cy, 0);
        w3dEngine::Rotatef(ang, 0, 0, 1);
        W3dDrawStrip4(vm, uvm);
        w3dEngine::PopMatrix();
        w3dEngine::BlendAlpha();
        w3dEngine::Scissor(x, W3dScreenHeight - y - popUpWindow->height, popUpWindow->width, popUpWindow->height);
    }
    if (texBorder) {       // 3) el borde, girando con la mascara
        w3dEngine::PushMatrix();
        w3dEngine::Translatef(cx, cy, 0);
        w3dEngine::Rotatef(ang, 0, 0, 1);
        w3dEngine::Translatef(-sideLogo * 0.5f, -sideLogo * 0.5f, 0);
        w3dEngine::BindTexture(texBorder);
        W3dDrawStrip4(v, uv);
        w3dEngine::PopMatrix();
    }
    if (texCenter) {      // 4) el emblema del medio, quieto
        w3dEngine::PushMatrix();
        w3dEngine::Translatef(cx - sideLogo * 0.5f, cy - sideLogo * 0.5f, 0);
        w3dEngine::BindTexture(texCenter);
        W3dDrawStrip4(v, uv);
        w3dEngine::PopMatrix();
    }
    // "Whisk3D" a la derecha del logo, a la altura de su centro
    const int xText = x0 + sideLogo + sep, yText = yLogo + (sideLogo - hText) / 2;
    if (texText) {
        GLshort vt[8] = { 0, 0, (GLshort)wText, 0, 0, (GLshort)hText, (GLshort)wText, (GLshort)hText };
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)xText, (GLfloat)yText, 0);
        w3dEngine::BindTexture(texText);
        W3dDrawStrip4(vt, uv);
        w3dEngine::PopMatrix();
    }
    w3dEngine::BindTexture(Textures[0]->iID);
    if (!texText) {
        SetColorID(ColorID::white);
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)xText, (GLfloat)yText, 0);
        w3dEngine::Scalef(2.0f, 2.0f, 1.0f);
        RenderBitmapText("Whisk3D", textAlign::left, wText);
        w3dEngine::PopMatrix();
    }
    // abajo del logo, en los bordes de la columna: la pagina a la izquierda y la version a la derecha
    const int yFoot = yLogo + sideLogo + gapGS * 2 + (RowHeightGS - LetterHeightGS) / 2;
    const int wShow = (int)strlen(W3dVersion()) * CharacterWidthGS;   // (la letra es de ancho fijo)
    const int wPage = (int)strlen(kPage) * CharacterWidthGS;
    // el margen, el de las opciones; en una pantalla angosta (un telefono parado) se achica para que entren las dos
    int margin = (colW - wPage - wShow - 2 * CharacterWidthGS) / 2;
    if (margin > pad) margin = pad;
    if (margin < 0) margin = 0;
    SetColorID(ColorID::grayUI);
    w3dEngine::PushMatrix();
    w3dEngine::Translatef((GLfloat)(colX + margin), (GLfloat)yFoot, 0);
    RenderBitmapText(kPage, textAlign::left, colW - 2 * margin - wShow - CharacterWidthGS);
    w3dEngine::PopMatrix();
    w3dEngine::PushMatrix();
    w3dEngine::Translatef((GLfloat)(colX + colW - margin - wShow), (GLfloat)yFoot, 0);
    RenderBitmapText(W3dVersion(), textAlign::left, wShow + CharacterWidthGS);
    w3dEngine::PopMatrix();

}

void HomePopup::DrawRows() {
    const int pad = borderGS + gapGS * 2;
    // LAS OPCIONES, en la columna del medio, cada una separada con una linea
    w3dEngine::PushMatrix();
    w3dEngine::Translatef((GLfloat)colX, 0, 0);
    const int n = (int)recent.size();
    const int colText = pad + IconSizeGS + gapGS * 2;
    const int wTxt = colW - colText - pad;
    struct Row {
        static void Line(int yLine, int w) {   // la linea que separa las opciones: fina, gris tenue
            SetColorID(ColorID::grayUI, 0.35f);
            SmoothRect(0, yLine, w, GlobalScale > 2 ? GlobalScale / 2 : 1);
        }
    };
    for (int f = 0; f < Rows(); f++) {
        const int fy = RowY(f);
        if (f == sel || f == pressed) {   // el resaltado
            SetColorID(ColorID::accent, f == pressed ? 0.5f : 0.25f);
            SmoothRect(0, fy, colW, rowHeight);
        }
        const int L = (int)layouts.size();
        const bool donate = page == Start && f == LastRow();
        const bool tutorials = page == Start && f == n + 2;
        unsigned int art = 0;
        if (tutorials) art = student;
        else if (donate) art = heart;
        else if (page == Support && f < 2) art = (f == 0) ? cup : patreon;
        int icon = IconType::undo;
        if (page == Layouts) {
            if (f == 0) icon = IconType::object;
            else if (f == 1) icon = IconType::camera;
            else if (f <= L + 1) icon = W3dSavedLayoutIcon(layouts[(size_t)(f - 2)]);
        }
        if (page == Start) icon = f == 0 ? IconType::plus : f <= n ? IconType::archive : IconType::folder;
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)pad, (GLfloat)(fy + (rowHeight - IconSizeGS) / 2), 0);
        if (art) {
            static const GLfloat uv[] = {0,0, 1,0, 0,1, 1,1};
            w3dEngine::BindTexture(art);
            w3dEngine::TexFilter(false);
            w3dEngine::Color4f(1,1,1,1);
            W3dDrawStrip4(IconMesh, uv);
            w3dEngine::BindTexture(Textures[0]->iID);
        } else {
            SetColorID(ColorID::accent);
            W3dDrawStrip4(IconMesh, IconsUV[(size_t)icon]->uvs);
        }
        w3dEngine::PopMatrix();
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)colText, (GLfloat)(fy + (rowHeight - LetterHeightGS) / 2), 0);
        if (tutorials) {
            w3dEngine::Color4f(0.40f, 0.74f, 1.0f, 1.0f);
            RenderBitmapText(T("Tutorials"), textAlign::left, wTxt);
        } else if (donate || page == Support) {
            SetColorID(ColorID::white);
            RenderBitmapText(donate ? T("Donate") : f < 2 ? providers[f] : T("Go back"), textAlign::left, wTxt);
        } else if (page == Layouts) {   // Por defecto, los guardados e Ir atras
            SetColorID(ColorID::white);
            const std::string t = (f == 0) ? std::string(T("Default")) : (f == 1) ? T("Video Editing") : (f <= L + 1) ? layouts[(size_t)(f - 2)] : std::string(T("Go back"));
            RenderBitmapText(t, textAlign::left, wTxt);
        } else if (f == 0 || f == n + 1) {
            SetColorID(ColorID::white);
            RenderBitmapText(T(f == 0 ? "New file" : "Open..."), textAlign::left, wTxt);
        } else {
            // el nombre del archivo y, en gris, su carpeta
            const std::string& r = recent[(size_t)(f - 1)];
            const size_t b = r.find_last_of("/\\");
            const std::string name = (b == std::string::npos) ? r : r.substr(b + 1);
            const std::string dir  = (b == std::string::npos) ? std::string() : r.substr(0, b);
            SetColorID(ColorID::white);
            const int wName = ((int)name.size() + 1) * CharacterWidthGS;
            RenderBitmapText(name, textAlign::left, wTxt);
            if (!dir.empty() && wName < wTxt) {
                SetColorID(ColorID::grayUI);
                w3dEngine::Translatef((GLfloat)wName, 0, 0);
                RenderBitmapText(dir, textAlign::left, wTxt - wName);
            }
        }
        w3dEngine::PopMatrix();
        if (f != LastRow()) Row::Line(fy + rowHeight - 1, colW);   // (la de mas abajo no: abajo ya esta el borde)
    }
    // la lista de layouts: arriba, el rotulo "Nuevo archivo" (lo que se esta por hacer)
    if (page == Layouts) {
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)pad, (GLfloat)(yRows + (rowHeight - LetterHeightGS) / 2), 0);
        SetColorID(ColorID::grayUI);
        RenderBitmapText(T("New file"), textAlign::left, colW - 2 * pad);
        w3dEngine::PopMatrix();
        Row::Line(yRows + rowHeight - 1, colW);
    }
    // despues de "Abrir...": el rotulo de los recientes (si no hay ninguno, ni el rotulo)
    else if (page == Start && n > 0) {
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)pad, (GLfloat)(yRecentTitle + (rowHeight - LetterHeightGS) / 2), 0);
        SetColorID(ColorID::grayUI);
        RenderBitmapText(T("Recent files"), textAlign::left, colW - 2 * pad);
        w3dEngine::PopMatrix();
        Row::Line(yRecentTitle + rowHeight - 1, colW);
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        const int ty = copyY + (int)i * lineHeight();
        if (ty + lineHeight() + bar.PosY <= 0 || ty + bar.PosY >= height || lines[i].empty()) continue;
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)pad, (GLfloat)ty, 0);
        SetColorID(ColorID::white);
        RenderBitmapText(lines[i], textAlign::left, colW - pad * 2);
        w3dEngine::PopMatrix();
    }
    w3dEngine::PopMatrix();
}

// ---- entrada: se elige AL SOLTAR (el dedo o el boton) donde se apoyo ----
bool HomePopup::Click(int mx, int my) {
    Layout();
    if (!Contains(mx, my)) return false;   // afuera: se cierra (y el toque no sigue)
    down = true;
    sliding = false;
    startY = my;
    bar.mouseOverScrollYpress = bar.scrollY && mx >= x + colW;
    if (bar.mouseOverScrollYpress) bar.TeleportY(my - y, height);
    initialScroll = bar.PosY;
    pressed = RowIn(mx, my);
    if (pressed >= 0) sel = pressed;
    g_redraw = true;
    return true;
}
bool HomePopup::Motion(int mx, int my) {
    Layout();
    bar.mouseOverScrollY = bar.scrollY && Contains(mx, my) && mx >= x + colW;
    if (down && bar.scrollY) {
        int dy = my - startY;
        if (bar.mouseOverScrollYpress || std::abs(dy) >= 4 * GlobalScale) sliding = true;
        if (sliding) {
            pressed = -1;
            bar.PosY = initialScroll;
            bar.ScrollByTouch(0, bar.mouseOverScrollYpress ? -(int)(dy * bar.scrollDragFactor) : dy);
            g_redraw = true;
            return true;
        }
    }
    const int f = RowIn(mx, my);
    if (pressed >= 0 && f != pressed) pressed = -1;
    if (f >= 0 && f != sel) { sel = f; g_redraw = true; }
    return true;
}
void HomePopup::Release() {
    const int f = pressed;
    pressed = -1;
    bar.mouseOverScrollYpress = down = sliding = false;
    if (f >= 0) Pick(f);
}
void HomePopup::Wheel(int delta) {
    bar.ScrollByTouch(0, delta * rowHeight * 2);
    pressed = -1;
    g_redraw = true;
}
void HomePopup::Reveal(int row) {
    const int top = RowY(row) + bar.PosY;
    if (top < borderGS) bar.ScrollByTouch(0, borderGS - top);
    else if (top + rowHeight > height - borderGS)
        bar.ScrollByTouch(0, height - borderGS - top - rowHeight);
}
bool HomePopup::Key(int key) {
    switch (key) {
        case LayoutKey::Up:
        case LayoutKey::Down: {   // en el orden en que se ven: Nuevo archivo, Abrir..., los recientes
            const int n = (int)recent.size();
            Layout();
            if (page == Support && bar.scrollY && sel <= 0) {
                const bool up = key == LayoutKey::Up && bar.PosY < 0;
                const bool read = key == LayoutKey::Down && RowY(0) + bar.PosY + rowHeight > height;
                if (up || read) {
                    sel = -1;
                    bar.ScrollByTouch(0, up ? rowHeight : -rowHeight);
                    g_redraw = true;
                    return true;
                }
            }
            int o = (sel < 0 || page != Start) ? sel : OrderVisual(sel, n);
            // (sin nada elegido: abajo = el primero, arriba = el ultimo)
            if (o < 0) o = (key == LayoutKey::Down) ? 0 : Rows() - 1;
            else o += (key == LayoutKey::Down) ? 1 : -1;
            // DA LA VUELTA: arriba desde el primero va al ultimo reciente, abajo desde el ultimo vuelve al primero
            if (o < 0) o = Rows() - 1;
            if (o > Rows() - 1) o = 0;
            sel = page == Start ? OrderRow(o, n) : o;
            Reveal(sel);
            g_redraw = true;
            return true;
        }
        case LayoutKey::Enter:
        case LayoutKey::Accept: if (sel >= 0) Pick(sel, true); return true;
        case LayoutKey::Cancel: if (page != Start) SetPage(Start, true); else Close(); return true;   // (de la lista, vuelve)
    }
    return true;
}
