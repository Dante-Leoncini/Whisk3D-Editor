#include "io/W3dWeb.h"   // navegador: abrir con su selector, guardar = descargar
#include "W3dLang.h"   // T()
#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "FileBrowser.h"
#include "ViewPorts/PopUp/NumPad.h"
#include "ViewPorts/MenuText.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "ViewPorts/LayoutInput.h" // LayoutKey
#include "WhiskUI/core/UI.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/draw/icons.h"
#include "WhiskUI/draw/glesdraw.h" // W3dDrawStrip4 / W3dScreenHeight
#include "objects/Textures.h"
#include "w3dTexture.h"
#include "WhiskUI/io/Font2D.h"   // vista previa de .ttf (rasteriza con la fuente misma)  // miniaturas: DecodeThumbnail / UploadRGBA / DeleteTexture / FreeImage
#ifndef W3D_SYMBIAN
#include "WhiskUI/io/Texture2D.h"     // Texture2DDecodablePath (webp -> png para el thumb)
#endif
#include "io/Video2DCache.h"
#include "variables.h"
#include "io/Libraries.h"         // una libreria por dentro (el proxy W3D: sus escenas, objetos y prefabs)
#include "io/ProjectResources.h"   // el proyecto por dentro: las carpetas de la biblioteca y los recursos de un tipo
#include "io/Thumbnails.h"         // (sus miniaturas: las de la biblioteca)
#include "io/W3dContainer.h"       // (el nombre del .w3d en la barra)
#include "ViewPorts/Notifications.h"
#ifdef __ANDROID__
#include <SDL2/SDL.h>
#include <jni.h>
#endif
#include <algorithm>
#include <cstring>
#include <map>
#include <cmath>
#include "app/W3dKeyboard.h"

extern bool leftMouseDown;
extern bool ViewPortClickDown; // lo usa Scrollable para el verde al arrastrar
extern bool MouseWheel;        // lo usa Scrollable::ScrollY (rama de la rueda)

namespace {
    enum BrowserAction { FBOpen = 1, FBSelect, FBRename, FBDuplicate, FBDelete, FBBookmark, FBRemoveBookmark, FBBmUp, FBBmDown };
    PopupMenu* gFBContext = NULL;
}

#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
// Solo el hilo SDL guarda el explorador. El callback Java envia un token, nunca un puntero.
static FileBrowser* permissionBrowser = NULL;
static unsigned int folderToken = 0;
static std::string pendingFolder;
static bool pendingHistory;
static const int storageEvent = 0x57334641;

extern "C" JNIEXPORT void JNICALL Java_com_whisk3d_Whisk3DActivity_nativeStorageGranted(JNIEnv*, jclass, jint token) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_USEREVENT;
    e.user.code = storageEvent;
    e.user.windowID = (Uint32)token;
    SDL_PushEvent(&e);
}

bool W3dFileBrowserPermissionEvent(const SDL_Event& e) {
    if (e.type != SDL_USEREVENT || e.user.code != storageEvent) return false;
    if (permissionBrowser && PopUpActive == permissionBrowser && e.user.windowID == folderToken) {
        const std::string dir = pendingFolder;
        permissionBrowser->Navigate(dir, pendingHistory);
    }
    return true;
}

static bool BrowseAndroidFolder(FileBrowser* browser, const std::string& dir, bool history) {
    permissionBrowser = NULL;
    const unsigned int token = ++folderToken;
    if (SDL_GetAndroidSDKVersion() < 23) return true;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env || env->PushLocalFrame(6) < 0) return true;
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    jclass cls = activity ? env->GetObjectClass(activity) : NULL;
    jmethodID method = cls ? env->GetMethodID(cls, "w3dBrowseFolder", "([BZI)Z") : NULL;
    jbyteArray path = method ? env->NewByteArray((jsize)dir.size()) : NULL;
    bool ready = true;
    if (path) {
        env->SetByteArrayRegion(path, 0, (jsize)dir.size(), (const jbyte*)dir.data());
        ready = env->CallBooleanMethod(activity, method, path, (jboolean)browser->modeSave, (jint)token);
    }
    if (env->ExceptionCheck()) { env->ExceptionClear(); ready = true; }
    env->PopLocalFrame(NULL);
    if (!ready) { permissionBrowser = browser; pendingFolder = dir; pendingHistory = history; }
    return ready;
}
#endif

static void DiskBookmarks(std::vector<w3dFileSystem::Bookmark>& bookmarks) {
    w3dFileSystem::GetBookmarks(bookmarks);
#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
    // Si Home cayó en la carpeta privada, el almacenamiento compartido debe seguir accesible para pedir permiso.
    if (SDL_GetAndroidSDKVersion() >= 23 && w3dFileSystem::GetHomeDir() == w3dFileSystem::GetUserDataDir()) {
        w3dFileSystem::Bookmark shared; shared.name = T("Shared storage"); shared.path = "/sdcard"; shared.user = false;
        bookmarks.insert(bookmarks.begin(), shared);
    }
#endif
#ifdef __ANDROID__
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env || env->PushLocalFrame(8) < 0) return;
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (activity) {
        jclass cls = env->GetObjectClass(activity);
        jmethodID method = env->GetMethodID(cls, "w3dStorageBookmarks", "()[Ljava/lang/String;");
        jobjectArray pairs = method ? static_cast<jobjectArray>(env->CallObjectMethod(activity, method)) : NULL;
        if (env->ExceptionCheck()) env->ExceptionClear();
        else if (pairs) {
            size_t pos = bookmarks.empty() ? 0 : 1;
            for (jsize i = 0, n = env->GetArrayLength(pairs); i + 1 < n; i += 2) {
                jstring label = static_cast<jstring>(env->GetObjectArrayElement(pairs, i));
                jstring path = static_cast<jstring>(env->GetObjectArrayElement(pairs, i + 1));
                const char* name = env->GetStringUTFChars(label, NULL);
                const char* dir = env->GetStringUTFChars(path, NULL);
                if (name && dir) {
                    w3dFileSystem::Bookmark card;
                    card.name = name;
                    card.path = dir;
                    bookmarks.insert(bookmarks.begin() + pos++, card);
                }
                if (dir) env->ReleaseStringUTFChars(path, dir);
                if (name) env->ReleaseStringUTFChars(label, name);
                env->DeleteLocalRef(label);
                env->DeleteLocalRef(path);
            }
        }
    }
    env->PopLocalFrame(NULL);
#endif
}

static const float kFolder[3] = { 0.86f, 0.68f, 0.30f };

static inline const float* COL(ColorID::Enum c) { return ColorList[static_cast<int>(c)]; }

// cuenta caracteres (UTF-8) para centrar (la fuente es monoespaciada)
static int CharCount(const std::string& s) {
    size_t i = 0; int n = 0;
    while (i < s.size()) { UTF8_Char(s.c_str(), i); n++; }
    return n;
}
// 's' termina en 'ext' (case-insensitive)
static bool FinishesIn(const std::string& s, const char* ext) {
    size_t n = strlen(ext);
    if (s.size() < n) return false;
    size_t off = s.size() - n;
    for (size_t i = 0; i < n; i++) {
        char a = s[off + i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return false;
    }
    return true;
}
// es una imagen que podemos previsualizar? (los formatos que stb decodifica)
static bool IsImage(const std::string& name) {
    return FinishesIn(name, ".png") || FinishesIn(name, ".jpg") || FinishesIn(name, ".jpeg") ||
           FinishesIn(name, ".bmp") || FinishesIn(name, ".tga") || FinishesIn(name, ".gif") ||
           FinishesIn(name, ".webp");
}
// es una FUENTE tipografica? (vista previa: el nombre de la letra dibujado con la letra misma,
// como hace el gestor de archivos de Linux)
static bool IsFont(const std::string& name) {
    return FinishesIn(name, ".ttf") || FinishesIn(name, ".otf");
}
// es un VIDEO? (vista previa: un frame extraido con ffmpeg, como hace nautilus)
static bool IsVideo(const std::string& name) {
    return FinishesIn(name, ".mp4") || FinishesIn(name, ".webm") || FinishesIn(name, ".mov") ||
           FinishesIn(name, ".avi") || FinishesIn(name, ".mkv");
}
// icono segun el tipo de archivo
static int IconEntry(const w3dFileSystem::DirEntry& e) {
    if (e.isDir) return (int)IconType::folder;
    if (FinishesIn(e.name, ".obj") || FinishesIn(e.name, ".fbx") || FinishesIn(e.name, ".gltf") || FinishesIn(e.name, ".glb") || FinishesIn(e.name, ".stl")) return (int)IconType::mesh;
    if (IsImage(e.name)) return (int)IconType::photo;
    if (IsVideo(e.name))  return (int)IconType::camera;  // video (mientras carga su preview)
    if (IsFont(e.name)) return (int)IconType::list;      // fuente (mientras carga su preview)
    // los SONIDOS con el parlante (el mismo icono que el objeto Sonido y la vista de sonidos de la biblioteca)
    if (FinishesIn(e.name, ".wav") || FinishesIn(e.name, ".ogg") || FinishesIn(e.name, ".mp3") || FinishesIn(e.name, ".flac") ||
        FinishesIn(e.name, ".opus") || FinishesIn(e.name, ".aac") || FinishesIn(e.name, ".m4a") || FinishesIn(e.name, ".amr")) return (int)IconType::sound;
    return (int)IconType::archive;
}

// MINIATURAS del browser. LIVIANO: pocas por frame (no traba el scroll), la foto full nunca queda entera en RAM
// (DecodeThumbnail la libera adentro), y se LIBERAN TODAS al cambiar de carpeta o cerrar. tex=0 = intento fallido.
namespace { struct FBThumb { unsigned int tex; int w, h; }; }
static std::map<std::string, FBThumb> gFBThumbs;
static int gFBThumbsFrame = 0;          // generadas en el frame actual
static const int kFBThumbMax = 48;      // lado maximo de la miniatura (px)
static const int kFBThumbPerFrame = 2;  // tope de generaciones por frame

static void FBFreeThumbs() {
    for (std::map<std::string, FBThumb>::iterator it = gFBThumbs.begin(); it != gFBThumbs.end(); ++it)
        if (it->second.tex) w3dEngine::DeleteTexture(it->second.tex);
    gFBThumbs.clear();
}
// miniatura _PAlbTN del gestor de fotos de Symbian (N95): <dir>/_PAlbTN/170x128/<archivo>_170x128. Son JPEG SIN
// extension (stb e ICL las decodifican por contenido). Se prefiere ESA a decodificar la foto entera de 5MP. El
// 56x42 es MBM propietario (no stb) -> se ignora. "" si no existe.
static std::string FBThumbPAlbTN(const std::string& imgPath) {
    size_t s = imgPath.find_last_of("/\\");
    std::string dir  = (s == std::string::npos) ? std::string() : imgPath.substr(0, s + 1);
    std::string name = (s == std::string::npos) ? imgPath : imgPath.substr(s + 1);
    std::string cand = dir + "_PAlbTN/170x128/" + name + "_170x128";
    return w3dFileSystem::FileExists(cand) ? cand : std::string();
}
static const FBThumb* FBGetThumb(const std::string& path) {
    std::map<std::string, FBThumb>::iterator it = gFBThumbs.find(path);
    if (it != gFBThumbs.end()) return it->second.tex ? &it->second : 0;
    if (gFBThumbsFrame >= kFBThumbPerFrame) return 0; // se generara en un frame proximo
    gFBThumbsFrame++;
    FBThumb t; t.tex = 0; t.w = t.h = 0;
    unsigned char* rgba = 0; int tw = 0, th = 0;
    std::string pal = FBThumbPAlbTN(path); // JPEG chico del N95, si esta
#ifdef W3D_SYMBIAN
    // Symbian (N95): SOLO via _PAlbTN. Decodificar la foto de 5MP con ICL seria una locura; el JPEG chico si (ICL).
    if (IsVideo(path)) {
        std::vector<unsigned char> pixels;
        if (W3dVideoFirstFrame(path, kFBThumbMax, pixels, tw, th) == W3dFirstFrameReady && !pixels.empty()) {
            t.tex = w3dEngine::UploadRGBA(&pixels[0], tw, th, true, false, true); t.w = tw; t.h = th;
        }
    } else if (!pal.empty() && w3dEngine::DecodeImage(pal.c_str(), &rgba, &tw, &th) && rgba) {
        t.tex = w3dEngine::UploadRGBA(rgba, tw, th, true, false, true); t.w = tw; t.h = th; w3dEngine::FreeImage(rgba);
    }
#else
    // PC/Android/Web: si hay _PAlbTN (copiado del N95) se decodifica ESE (mas rapido); si no, la imagen entera reducida.
    if (IsFont(path)) {
        // vista previa de la TIPOGRAFIA: "AaBb" rasterizado con la fuente misma (stb_truetype)
        if (Font2DThumb(path, kFBThumbMax, &rgba, &tw, &th) && rgba) {
            t.tex = w3dEngine::UploadRGBA(rgba, tw, th, true); t.w = tw; t.h = th; delete[] rgba; rgba = 0;
        }
    } else {
        // stb no decodifica webp ni videos: se normaliza a un png cacheado (ffmpeg).
        // Un video muestra un frame del medio, como hace nautilus.
        std::string src = pal.empty() ? path : pal;
        if (IsVideo(path)) src = Video2DFramePng(path);
        else src = Texture2DDecodablePath(src);
        if (!src.empty() && w3dEngine::DecodeThumbnail(src.c_str(), kFBThumbMax, &rgba, &tw, &th) && rgba) {
            t.tex = w3dEngine::UploadRGBA(rgba, tw, th, true); t.w = tw; t.h = th; w3dEngine::FreeImage(rgba);
        }
    }
#endif
    gFBThumbs[path] = t;
    return t.tex ? &gFBThumbs[path] : 0;
}
// dibuja la miniatura encajada (aspecto) en el cuadro (ix,iy,isz). Rebindea el atlas de iconos al salir.
static void FBDrawThumb(const FBThumb* th, int ix, int iy, int isz) {
    int dw = isz, dh = isz;
    if (th->w >= th->h) { if (th->w) dh = th->h * isz / th->w; } else { if (th->h) dw = th->w * isz / th->h; }
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    int ox = ix + (isz - dw) / 2, oy = iy + (isz - dh) / 2;
    GLshort v[8] = { (GLshort)ox,(GLshort)oy, (GLshort)(ox+dw),(GLshort)oy, (GLshort)ox,(GLshort)(oy+dh), (GLshort)(ox+dw),(GLshort)(oy+dh) };
    static const GLfloat uv[8] = { 0,0, 1,0, 0,1, 1,1 };
    w3dEngine::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    w3dEngine::BindTexture(th->tex);
    W3dDrawStrip4(v, uv);
    w3dEngine::BindTexture(Textures[0]->iID); // atlas de iconos para los siguientes
}

// parte 's' en hasta 'maxLines' renglones de <= maxChars. Corta en un espacio
// si puede; si no, parte la palabra. (byte-based: los nombres son casi ASCII)
static void WrapText(const std::string& s, int maxChars, int maxLines,
                     std::vector<std::string>& out) {
    out.clear();
    if (maxChars < 1) maxChars = 1;
    size_t pos = 0;
    while (pos < s.size() && (int)out.size() < maxLines) {
        while (pos < s.size() && s[pos] == ' ') pos++;       // saltar espacios
        if (pos >= s.size()) break;
        if ((int)(s.size() - pos) <= maxChars) { out.push_back(s.substr(pos)); break; }
        size_t brk = s.rfind(' ', pos + maxChars);            // espacio mas a la derecha
        if (brk != std::string::npos && brk > pos) { out.push_back(s.substr(pos, brk - pos)); pos = brk + 1; }
        else { out.push_back(s.substr(pos, maxChars)); pos += maxChars; } // partir palabra
    }
}

// ViewportBase minimo: el Scrollable necesita uno (su ctor es liviano)
namespace { class FBPane : public ViewportBase { public: void Render() {} }; }

// la MINIATURA de la entrada i: del disco (imagenes, videos, fuentes) o, en el proyecto por dentro, la de la biblioteca
static const FBThumb* FBThumbOf(const FileBrowser* fb, int i) {
    if (i < 0 || i >= (int)fb->entries.size() || fb->entries[(size_t)i].isDir) return 0;
    if (!fb->libBrowse.empty()) return 0;   // (una libreria: los iconos de cada cosa)
    if (fb->projectView >= 0) {
        static FBThumb t;   // (la textura es de la biblioteca: no se guarda ni se libera aca)
        if (i >= (int)fb->idsProject.size() || fb->idsProject[(size_t)i].empty()) return 0;
        t.w = t.h = 0;
        t.tex = W3dThumbnail(fb->projectView, fb->idsProject[(size_t)i], &t.w, &t.h);
        if (t.w <= 0 || t.h <= 0) t.w = t.h = 1;
        return t.tex ? &t : 0;
    }
    const std::string& n = fb->entries[(size_t)i].name;
    if (!(IsImage(n) || IsVideo(n) || IsFont(n))) return 0;
    return FBGetThumb(w3dFileSystem::JoinPath(fb->currentPath, n));
}
// el nombre del .w3d abierto (la barra de la ruta del proyecto por dentro)
static std::string ProjectNameUrl() {
    std::string r = W3dContainerMountedPath();
    const size_t b = r.find_last_of("/\\");
    if (b != std::string::npos) r = r.substr(b + 1);
    return r.empty() ? std::string(T("Project")) : r;
}

// ============================================================================

FileBrowser::FileBrowser(const std::string& title, const std::string& newActionLabel,
                         const std::string& filter, void (*accept)(const std::string&))
    : PopUpBase(title) {
    onAccept = accept; actionLabel = newActionLabel; filterExt = filter;
    foldersOnly = false;
    modeSave = false;
    withName = false; confirming = false; nameX = nameY = nameW = nameH = 0;
    projectView = -1;
    histPos = -1; selected = -1; hover = -1; hoverBm = -1; selBm = -1; hoverRec = -1; dragSplit = false;
    gridView = true; horizontal = true;
    gridZoom = 1.0f; gridIconSize = 0;
    pathX = pathY = pathW = 0; creatingFolder = deletingEntry = false;
    editX = editY = editW = editH = 0;
    entryEdit = bmPressed = contextEntry = contextBookmark = -1;
    bmScrollRow = bmPressX = bmPressY = 0;
    bmDragging = false;
    dragMy = listPressY = listLastY = 0;
    listPressEntry = -1; listPressed = listDragging = false;
    focusZone = FZ_NONE; focusIdx = 0;
    topH = botH = 0; panelX = panelY = panelW = panelH = 0;
    fileX = fileY = fileW = fileH = 0; cellW = cellH = cols = 0; bmCols = 1;

    card = new Card(NULL, 10, 10);
    pane = new FBPane();

    btnBack = new Button("", (int)IconType::arrowRight, false); btnBack->iconFlip = 1; btnBack->centered = true;
    btnFwd  = new Button("", (int)IconType::arrowRight, false); btnFwd->centered = true;
    btnUp   = new Button("", (int)IconType::arrow, false);      btnUp->iconFlip = 2; btnUp->centered = true;
    btnRefresh = new Button("", (int)IconType::reload, false); btnRefresh->centered = true;
    btnView = new Button("", (int)IconType::list, false);      btnView->centered = true;
    btnNewFolder = new Button("", (int)IconType::folder, false); btnNewFolder->centered = true;
    btnBmAdd = new Button("+", -1, false); btnBmAdd->centered = true;
    btnBmDel = new Button("-", -1, false); btnBmDel->centered = true;
    btnCancel = new Button(T("Cancel"), -1, false); btnCancel->centered = true;
    btnAction = new Button(newActionLabel, -1, false); btnAction->centered = true;
    btnAction->textColor = COL(ColorID::black); // texto negro sobre el verde
    btnOverwrite = new Button(T("Overwrite"), -1, false); btnOverwrite->centered = true;
    btnOverwrite->textColor = COL(ColorID::black);
    btnNotOverwrite = new Button(T("Cancel"), -1, false); btnNotOverwrite->centered = true;

}

FileBrowser::~FileBrowser() {
#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
    if (permissionBrowser == this) permissionBrowser = NULL;
#endif
    delete card; delete pane;
    delete btnBack; delete btnFwd; delete btnUp; delete btnRefresh; delete btnView; delete btnNewFolder;
    delete btnBmAdd; delete btnBmDel; delete btnCancel; delete btnAction;
    delete btnOverwrite; delete btnNotOverwrite;
    if (g_activeTextField == &fileName || g_activeTextField == &pathField || g_activeTextField == &entryName) g_activeTextField = NULL;
}

bool FileBrowser::fileSelected() const {
    return selected >= 0 && selected < (int)entries.size() && !entries[selected].isDir;
}

// MODO ELEGIR CARPETA: el boton dice QUE va a pasar. Parado en una carpeta (sin archivo
// seleccionado) confirma ESA carpeta -> "Usar carpeta actual"; si tocaste un archivo pasa
// a la accion del caller (Guardar/Elegir = sobrescribir ese archivo).
std::string FileBrowser::LabelAction() const {
    if (withName || foldersOnly) return actionLabel;
    if (!libBrowse.empty()) {   // (la libreria: dice QUE se va a agregar)
        std::string e = PickedLib();
        if (e.empty()) return actionLabel;
        const size_t d = e.find_last_of("/#:");
        return actionLabel + ": " + (d == std::string::npos ? e : e.substr(d + 1));
    }
    if (modeSave && !fileSelected()) return std::string(T(kUseCurrentFolder));
    return actionLabel;
}

// el nombre tipeado, limpio: solo el ultimo tramo (sin carpetas) y sin espacios al borde
static std::string BarName(const std::string& t) {
    std::string n = t;
    const size_t b = n.find_last_of("/\\");
    if (b != std::string::npos) n = n.substr(b + 1);
    while (!n.empty() && (n[0] == ' ' || n[0] == '\t')) n.erase(0, 1);
    while (!n.empty() && (n[n.size() - 1] == ' ' || n[n.size() - 1] == '\t')) n.erase(n.size() - 1);
    return n;
}
bool FileBrowser::selectionValid() const {
    if (withName) return !BarName(fileName.text).empty();
    if (!libBrowse.empty()) return !PickedLib().empty();
    if (modeSave || foldersOnly) return true; // guardar: el boton "elige la carpeta actual" (siempre activo)
    return fileSelected();
}

bool FileBrowser::PassesFilter(const w3dFileSystem::DirEntry& e) const {
    if (e.isDir) return true;
    if (foldersOnly) return false;
    if (filterExt.empty()) return true;
    // filterExt = lista de extensiones separadas por espacio (".png .jpg ...")
    size_t pos = 0;
    while (pos < filterExt.size()) {
        size_t sp = filterExt.find(' ', pos);
        std::string ext = (sp == std::string::npos) ? filterExt.substr(pos) : filterExt.substr(pos, sp - pos);
        if (!ext.empty() && FinishesIn(e.name, ext.c_str())) return true;
        if (sp == std::string::npos) break;
        pos = sp + 1;
    }
    return false;
}

// ---------------------------------------------------------------- recientes
// (recent_folders.txt en la carpeta de datos del usuario, una por linea, la mas nueva primero; hasta 12)
static std::vector<std::string>& RecentList() {
    static std::vector<std::string> v; static bool loaded = false;
    if (!loaded) {
        loaded = true;
        FILE* f = fopen((w3dFileSystem::GetUserDataDir() + "/recent_folders.txt").c_str(), "r");
        if (f) { char line[4096];
            while (fgets(line, sizeof line, f)) { std::string l(line); while (!l.empty() && (l[l.size()-1] == '\n' || l[l.size()-1] == '\r')) l.erase(l.size()-1);
                if (!l.empty()) v.push_back(l); }
            fclose(f); }
    }
    return v;
}
const std::vector<std::string>& W3dRecentFolders() { return RecentList(); }
void W3dRecentFolderAdd(const std::string& folderOrFile) {
    if (folderOrFile.empty()) return;
    std::string d = w3dFileSystem::IsDir(folderOrFile) ? folderOrFile : w3dFileSystem::ParentPath(folderOrFile);
    if (d.empty() || !w3dFileSystem::IsDir(d)) return;
    std::vector<std::string>& v = RecentList();
    for (size_t i = 0; i < v.size(); i++) if (v[i] == d) { v.erase(v.begin() + (long)i); break; }
    v.insert(v.begin(), d);
    if (v.size() > 12) v.resize(12);
    FILE* f = fopen((w3dFileSystem::GetUserDataDir() + "/recent_folders.txt").c_str(), "w");
    if (f) { for (size_t i = 0; i < v.size(); i++) fprintf(f, "%s\n", v[i].c_str()); fclose(f); }
}
// DONDE ARRANCA el explorador: la carpeta del proyecto abierto (Guardar como...), sino la ultima usada, sino el home
static std::string StartFolder() {
    extern std::string w3dPath;
    if (!w3dPath.empty()) { const std::string d = w3dFileSystem::ParentPath(w3dPath); if (w3dFileSystem::IsDir(d)) return d; }
    const std::vector<std::string>& r = RecentList();
    for (size_t i = 0; i < r.size(); i++) if (w3dFileSystem::IsDir(r[i])) return r[i];
#ifdef W3D_3DS
    return w3dFileSystem::GetDefaultOutputDir();
#else
#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
    if (SDL_GetAndroidSDKVersion() >= 23 && w3dFileSystem::IsDir("/sdcard")) return "/sdcard";
#endif
    return w3dFileSystem::GetHomeDir();
#endif
}
std::string W3dFileBrowserStartFolder() { return StartFolder(); }
static float gFBSplit = 0.5f;   // la proporcion recientes / accesos (se recuerda mientras corre el editor)
// el nombre que se muestra de una carpeta reciente: su ultimo tramo
static std::string RecentLabel(const std::string& d) {
    const size_t p = d.find_last_of("/\\");
    return (p == std::string::npos || p + 1 >= d.size()) ? d : d.substr(p + 1);
}

void FileBrowser::Open(const std::string& startDir) {
    DiskBookmarks(bookmarks);
    std::string dir = startDir.empty() ? w3dFileSystem::GetHomeDir() : startDir;
    history.clear(); histPos = -1; Navigate(dir, true);
}
// las sub-carpetas de la biblioteca de 'dir' y los recursos del tipo 'vista' que estan en ella (las partes de otro, no)
static void FBListProject(int view, const std::string& dir, std::vector<w3dFileSystem::DirEntry>& out,
                             std::vector<std::string>& ids) {
    out.clear(); ids.clear();
    std::vector<std::string> folders;
    W3dFoldersAll(folders);
    std::vector<std::string> children;
    for (size_t i = 0; i < folders.size(); i++) if (!folders[i].empty() && W3dFolderParent(folders[i]) == dir) children.push_back(W3dFolderLeaf(folders[i]));
    std::sort(children.begin(), children.end());
    children.erase(std::unique(children.begin(), children.end()), children.end());
    for (size_t i = 0; i < children.size(); i++) {
        w3dFileSystem::DirEntry e; e.name = children[i]; e.isDir = true;
        out.push_back(e); ids.push_back(std::string());
    }
    std::vector<W3dResourceItem> items;
    W3dViewRecList(view, items);
    for (size_t i = 0; i < items.size(); i++) {
        if (items[i].folder != dir || !items[i].parent.empty()) continue;
        if (W3dViewRecLocation(view, items[i].id) == 1) continue;   // (lo externo no esta ADENTRO del .w3d)
        w3dFileSystem::DirEntry e; e.name = items[i].name; e.isDir = false;
        out.push_back(e); ids.push_back(items[i].id);
    }
}
// UNA LIBRERIA POR DENTRO: en la raiz sus escenas (carpetas) y sus prefabs; adentro de una escena, sus objetos (los que
// tienen hijos tambien son carpetas). Los objetos llevan el CUBO (no se confunden con una malla); luces y camaras, el suyo
static void FBListLib(const std::string& lib, const std::string& dir, std::vector<w3dFileSystem::DirEntry>& out,
                             std::vector<int>& icons) {
    out.clear(); icons.clear();
    if (dir.empty()) {
        std::vector<std::string> is, ps;
        W3dLibsElements(lib, W3D_LIB_SCENE, is);
        W3dLibsElements(lib, W3D_LIB_PREFAB, ps);
        for (size_t i = 0; i < is.size(); i++) { w3dFileSystem::DirEntry e; e.name = is[i]; e.isDir = true; out.push_back(e); icons.push_back((int)IconType::camera); }
        for (size_t i = 0; i < ps.size(); i++) { w3dFileSystem::DirEntry e; e.name = ps[i]; e.isDir = false; out.push_back(e); icons.push_back((int)IconType::prefab); }
        return;
    }
    const size_t b = dir.find('/');
    const std::string scene = (b == std::string::npos) ? dir : dir.substr(0, b);
    std::vector<W3dLibObject> os;
    W3dLibsSceneObjects(lib, scene, b == std::string::npos ? std::string() : dir.substr(b + 1), os);
    for (size_t i = 0; i < os.size(); i++) {
        w3dFileSystem::DirEntry e; e.name = os[i].name; e.isDir = os[i].withChildren;
        out.push_back(e);
        const std::string& t = os[i].type;
        icons.push_back(t == "light" ? (int)IconType::light : t == "camera" ? (int)IconType::camera :
                         t == "armature" || t == "armature" ? (int)IconType::armature : (int)IconType::object);
    }
}
std::string FileBrowser::PickedLib() const {
    if (libBrowse.empty()) return std::string();
    const size_t b = currentPath.find('/');
    const std::string scene = (b == std::string::npos) ? currentPath : currentPath.substr(0, b);
    const std::string rest = (b == std::string::npos) ? std::string() : currentPath.substr(b + 1);
    if (fileSelected()) {
        const std::string& n = entries[(size_t)selected].name;
        if (currentPath.empty()) return "prefab:" + n;
        return scene + "#" + (rest.empty() ? n : rest + "/" + n);
    }
    if (currentPath.empty()) return std::string();   // (en la raiz sin nada elegido no hay que agregar)
    return rest.empty() ? "scene:" + scene : scene + "#" + rest;
}
std::string FileBrowser::Join(const std::string& dir, const std::string& name) const {
    if (!Virtual()) return w3dFileSystem::JoinPath(dir, name);
    return dir.empty() ? name : dir + "/" + name;
}
void FileBrowser::Reload() {
    if (!libBrowse.empty()) { FBListLib(libBrowse, currentPath, entries, iconsEntry); idsProject.clear(); selected = -1; PosY = 0; return; }
    if (projectView >= 0) { FBListProject(projectView, currentPath, entries, idsProject); selected = -1; PosY = 0; return; }
    std::vector<w3dFileSystem::DirEntry> all;
    w3dFileSystem::ListDir(currentPath, all);
    entries.clear();
    for (size_t i = 0; i < all.size(); i++) if (PassesFilter(all[i])) entries.push_back(all[i]);
    selected = -1; PosY = 0;
}
void FileBrowser::Update() {
#ifdef __ANDROID__
    if (!Virtual()) {
        DiskBookmarks(bookmarks);
        selBm = hoverBm = contextBookmark = -1;
    }
#endif
    const std::string picked = (selected >= 0 && selected < (int)entries.size()) ? entries[selected].name : std::string();
    const int y = PosY;
    FBFreeThumbs();   // (las miniaturas se rehacen: una imagen editada afuera se ve como quedo)
    Reload();         // (deja selected = -1 y el scroll arriba)
    for (int i = 0; i < (int)entries.size(); i++) if (!picked.empty() && entries[i].name == picked) { selected = i; break; }
    PosY = y;
    Layout();
    ScrollByTouch(0, 0);
}
void FileBrowser::Navigate(const std::string& requested, bool pushHistory) {
#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
    std::string dir = requested;
    if (!Virtual() && !BrowseAndroidFolder(this, dir, pushHistory)) {
        if (!currentPath.empty()) return;
        dir = w3dFileSystem::GetUserDataDir();
        pushHistory = false;
    }
#else
    const std::string& dir = requested;
#endif
    std::vector<w3dFileSystem::DirEntry> test;
    if (!Virtual() && !w3dFileSystem::ListDir(dir, test)) return;
    FBFreeThumbs(); // cambiar de carpeta libera TODAS las miniaturas (no acumular RAM/VRAM)
    currentPath = dir;
    selBm = hoverBm = -1;
    if (focusZone == FZ_BOOKMARKS) focusZone = FZ_NONE;
    pathField.SetText(DisplayPath());
    if (pushHistory) {
        while ((int)history.size() > histPos + 1) history.pop_back();
        history.push_back(dir); histPos = (int)history.size() - 1;
    }
    Reload(); // deja selected = -1
    // ENTRAR a una carpeta (OK sobre carpeta / bookmark / arriba): deja el 1er
    // item ya seleccionado, asi no hay que bajar una vez. ATRAS/ADELANTE
    // (pushHistory=false) NO: el foco se queda en la barra de navegacion.
    // (No se llama EnsureVisible: el item 0 esta arriba y PosY=0 ya lo muestra;
    // ademas Navegar corre ANTES del 1er Resize -> cols=0 crasheaba en /0.)
    // En MODO ELEGIR CARPETA no se auto-selecciona: si el item 0 fuera un ARCHIVO el
    // boton verde pasaria solo a "sobrescribir ese" en vez de "Usar carpeta actual"
    // (y confirmar guardaria en el archivo equivocado). Las flechas siguen entrando
    // a la zona de archivos por MoveFocus.
    if (pushHistory && !entries.empty() && !modeSave && !foldersOnly) {
        focusZone = FZ_FILES; selected = 0;
    }
}
void FileBrowser::Back()    { if (histPos > 0) { histPos--; Navigate(history[histPos], false); } }
void FileBrowser::Forward() { if (histPos + 1 < (int)history.size()) { histPos++; Navigate(history[histPos], false); } }
// con ruta sin '/' ParentPath ahora devuelve "" (carpeta actual): no navegamos a una ruta vacia
void FileBrowser::Up()   {
    if (Virtual()) { if (!currentPath.empty()) Navigate(W3dFolderParent(currentPath), true); return; }   // (hasta la raiz del proyecto)
    std::string p = w3dFileSystem::ParentPath(currentPath); if (!p.empty() && p != currentPath) Navigate(p, true);
}
void FileBrowser::OpenEntry(int idx) {
    if (idx < 0 || idx >= (int)entries.size()) return;
    if (entries[idx].isDir) {
        Navigate(Join(currentPath, entries[idx].name), true);
    } else if (selected == idx) {
        // segundo click sobre el archivo YA seleccionado = doble click =
        // importar / cargar (no hace falta ir al boton verde de abajo)
        Accept();
    } else {
        selected = idx; // primer click: solo seleccionar
        if (withName) fileName.SetText(entries[idx].name);   // (guardar como: su nombre, para pisarlo o cambiarlo)
    }
}
bool FileBrowser::EnterName(const std::string& n) {
    for (int i = 0; i < (int)entries.size(); i++) if (entries[(size_t)i].name == n) { OpenEntry(i); return true; }
    return false;
}
void FileBrowser::Accept() {
    std::string full;
    if (!libBrowse.empty()) {
        full = PickedLib();
        if (full.empty()) return;
        void (*cb)(const std::string&) = onAccept;
        if (!Virtual()) W3dRecentFolderAdd(full);
        Close(); if (cb) cb(full);
        return;
    }
    if (withName) {
        // GUARDAR COMO: la carpeta + el nombre de la barra (+ la extension, si no la tiene)
        std::string n = BarName(fileName.text);
        if (n.empty()) return;
        if (!extName.empty()) {
            std::string under = n; for (size_t i = 0; i < under.size(); i++) under[i] = (char)tolower((unsigned char)under[i]);
            std::string e = extName; for (size_t i = 0; i < e.size(); i++) e[i] = (char)tolower((unsigned char)e[i]);
            if (!FinishesIn(under, e.c_str())) n += extName;
        }
        full = Join(currentPath, n);
        // ADENTRO DEL PROYECTO: un recurso de ese tipo que ya se llama asi no se pisa (sus usuarios lo perderian): se avisa
        // y se puede cambiar el nombre
        if (projectView >= 0) {
            std::vector<W3dResourceItem> items;
            W3dViewRecList(projectView, items);
            std::string under = n; for (size_t i = 0; i < under.size(); i++) under[i] = (char)tolower((unsigned char)under[i]);
            for (size_t i = 0; i < items.size(); i++) {
                if (W3dViewRecLocation(projectView, items[i].id) == 1) continue;   // (uno externo no ocupa el nombre adentro)
                std::string o = items[i].name; for (size_t k = 0; k < o.size(); k++) o[k] = (char)tolower((unsigned char)o[k]);
                if (o == under) { Notify(std::string(T("A resource with that name already exists")) + ": " + n, true); return; }
            }
            if (g_activeTextField == &fileName) g_activeTextField = NULL;
            void (*cb)(const std::string&) = onAccept;
            Close(); if (cb) cb(full);
            return;
        }
        // ya existe: primero el cartel (Sobrescribir / Cancelar)
        if (!confirming && w3dFileSystem::FileExists(full)) {
            confirming = true; pathOverwrite = full;
            if (g_activeTextField == &fileName) g_activeTextField = NULL;
            return;
        }
        confirming = false;
        if (g_activeTextField == &fileName) g_activeTextField = NULL;
        void (*cb)(const std::string&) = onAccept;
        if (!Virtual()) W3dRecentFolderAdd(full);
        Close(); if (cb) cb(full);
        return;
    }
    if (foldersOnly) {
        full = selected >= 0 && selected < (int)entries.size() ?
            w3dFileSystem::JoinPath(currentPath, entries[selected].name) : currentPath;
    } else if (modeSave) {
        // guardar: si hay un archivo sel -> su ruta (sobrescribir); si no -> la carpeta actual
        if (fileSelected())
            full = w3dFileSystem::JoinPath(currentPath, entries[selected].name);
        else
            full = currentPath; // la carpeta destino (el caller le agrega el nombre
                                // con W3dOutputPath)
    } else {
        if (!selectionValid()) return;
        full = w3dFileSystem::JoinPath(currentPath, entries[selected].name);
    }
    void (*cb)(const std::string&) = onAccept;
    if (!Virtual()) W3dRecentFolderAdd(full);
    Close(); if (cb) cb(full);
}
void FileBrowser::AddBookmark(const std::string& path) {
    if (Virtual()) return;
    w3dFileSystem::Bookmark b;
    b.name = RecentLabel(path);
    b.path = path; b.user = true;
    for (size_t i = 0; i < bookmarks.size(); i++) if (bookmarks[i].path == path) return;
    bookmarks.push_back(b);
    w3dFileSystem::SaveUserBookmarks(bookmarks);
    ScrollBookmarks((int)bookmarks.size());
}
void FileBrowser::RemoveBookmark() {
    if (Virtual()) return;
    if (selBm < 0) {
        for (int i = 0; i < (int)bookmarks.size(); ++i)
            if (bookmarks[i].user && bookmarks[i].path == currentPath) { selBm = i; break; }
    }
    if (selBm >= 0 && selBm < (int)bookmarks.size()) {
        if (!bookmarks[selBm].user) return; // Home/drives/carpetas NO se borran (se regeneran)
        bookmarks.erase(bookmarks.begin() + selBm); selBm = -1;
        w3dFileSystem::SaveUserBookmarks(bookmarks);
    }
}

void FileBrowser::MoveBookmark(int direction) {
    if (selBm < 0 || selBm >= (int)bookmarks.size() || !bookmarks[selBm].user) return;
    const int other = selBm + direction;
    if (other < 0 || other >= (int)bookmarks.size() || !bookmarks[other].user) return;
    std::swap(bookmarks[selBm], bookmarks[other]);
    selBm = other;
    EnsureBookmarkVisible(selBm);
    w3dFileSystem::SaveUserBookmarks(bookmarks);
}

void FileBrowser::EnsureBookmarkVisible(int index) {
    if (index < 0) return;
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    const int visible = (std::max)(1, (bmBottom - bmTop) / (RowHeightGS + bordersGS));
    const int row = index / bmCols;
    if (row < bmScrollRow) ScrollBookmarks(row - bmScrollRow);
    else if (row >= bmScrollRow + visible) ScrollBookmarks(row - (bmScrollRow + visible - 1));
}

bool FileBrowser::BookmarksUnder(int mx, int my) const {
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    return mx >= panelX && mx < panelX + panelW && my >= bmTop && my < bmBottom;
}

void FileBrowser::ScrollBookmarks(int rows) {
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    const int visibleRows = (std::max)(1, (bmBottom - bmTop) / (RowHeightGS + bordersGS));
    const int totalRows = ((int)bookmarks.size() + bmCols - 1) / bmCols;
    const int next = (std::max)(0, (std::min)(bmScrollRow + rows, totalRows - visibleRows));
    if (next != bmScrollRow) { bmScrollRow = next; g_redraw = true; }
}

int FileBrowser::ContentH() const {
    int n = (int)entries.size();
    if (gridView) { int c = (cols < 1) ? 1 : cols; int rows = (n + c - 1) / c; return rows * cellH + 2 * marginGS; }
    return n * (RowHeightGS + GlobalScale) + 2 * marginGS; // renglones casi pegados (1px)
}

// ---------------------------------------------------------------- layout
void FileBrowser::Layout() {
    x = 0; y = 0; popUpWindow->Resize(winW, winH);
    horizontal = (winW >= winH);
    int barH = RowHeightGS + bordersGS, m = gapGS;
    topH = barH + 2 * m; botH = barH + 2 * m;
    pathY = m;
    pathX = m + NavCount() * (barH + m);
    pathW = winW - pathX - m;
    if (pathW < 12 * CharacterWidthGS) {
        pathX = m; pathY = barH + 2 * m; pathW = winW - 2 * m;
        topH += barH + m;
    }
    if (withName) botH += barH + m;   // (guardar como: la barra del NOMBRE arriba de los botones)
    int bodyY = topH, bodyH = winH - topH - botH;
    int pmin = 80 * GlobalScale;
    if (horizontal) {
        panelW = winW / 4;
        if (panelW < pmin) panelW = pmin;
        if (panelW > winW / 3) panelW = winW / 3; // no se come la ventana
        panelX = m; panelY = bodyY; panelH = bodyH - m;
        fileX = panelX + panelW + m; fileY = bodyY; fileW = winW - fileX - m; fileH = bodyH - m;
    } else {
        fileX = m; fileY = bodyY; fileW = winW - 2 * m; fileH = (bodyH * 64) / 100;
        panelX = m; panelY = bodyY + fileH + m; panelW = winW - 2 * m; panelH = bodyH - fileH - 2 * m;
    }
    // ancho util: reservar el area de la barra de scroll a la derecha + un gap
    int contentW = fileW - (borderGS + 9 * GlobalScale) - gapGS;
    // alto: icono (26) + hasta 3 renglones de nombre
    cellW = (int)(74 * GlobalScale * gridZoom);
    cols = (std::max)(1, contentW / cellW);
    cellW = (std::max)(1, contentW / cols);
    gridIconSize = (std::min)((int)(26 * GlobalScale * gridZoom), (std::max)(1, cellW - 2 * gapGS));
    cellH = gridIconSize + 3 * gapGS + 3 * (LetterHeightGS + GlobalScale);

    // accesos: en horizontal el panel es angosto -> 1 columna (lista). En
    // vertical es ancho y bajo -> varias columnas para que entren todas las
    // unidades (C: D: E: ...) sin quedar cortadas abajo.
    int bmChipMin = 64 * GlobalScale;
    bmCols = horizontal ? 1 : (panelW - 2 * gapGS) / bmChipMin;
    if (bmCols < 1) bmCols = 1;

    if (EditingEntry()) {
        int covered = W3dKeyboardCovered();
        QwertyPad* keyboard = dynamic_cast<QwertyPad*>(PopUpActive);
        if (keyboard && keyboard->prevPopup == this) covered = keyboard->Height();
        if (covered > 0) fileH = (std::max)(RowHeightGS, (std::min)(fileH, winH - covered - fileY));
    }
    pane->x = fileX; pane->y = fileY; pane->width = fileW; pane->height = fileH;
    ResizeScrollbar(fileW, fileH, 0, -ContentH(), 0);
    if (EditingEntry()) EnsureVisible(entryEdit);
    ScrollBookmarks(0);
}

// dibuja una Card (9-patch) en (x,y,w,h)
void FileBrowser::CardIn(int X, int Y, int W, int H, const float* bg, const float* bd) {
    if (W <= 0 || H <= 0) return;
    card->Resize(W, H);
    w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)X, (GLfloat)Y, 0);
    w3dEngine::Color4f(bg[0], bg[1], bg[2], 1.0f); card->RenderObject(false);
    if (bd) { w3dEngine::Color4f(bd[0], bd[1], bd[2], 1.0f); card->RenderBorder(false); }
    w3dEngine::PopMatrix();
}

// ---------------------------------------------------------------- render
void FileBrowser::Render() {
    Layout();
    initView();
    w3dEngine::BindTexture(Textures[0]->iID);

    const float* background = COL(ColorID::background);
    const float* gray       = COL(ColorID::gray);
    const float* grayUI     = COL(ColorID::grayUI);
    const float* white      = COL(ColorID::white);
    const float* accent     = COL(ColorID::accent);
    const float* accentDark = COL(ColorID::accentDark);
    // hover de los items: gris MEDIO (grayUI era muy blanco)
    float hov[3] = { (background[0]+grayUI[0])*0.5f, (background[1]+grayUI[1])*0.5f, (background[2]+grayUI[2])*0.5f };

    // reflejar el foco de teclado en el resaltado: el boton enfocado se pinta
    // como hover; el accent de archivos/accesos solo se ve en su zona (o con
    // el mouse). Asi solo hay UNA cosa resaltada donde apuntan las flechas.
    if (focusZone == FZ_TOP) {
        Button* nav[] = { btnBack, btnFwd, btnUp, btnRefresh, btnView, btnNewFolder };
        if (focusIdx >= 0 && focusIdx < NavCount()) nav[focusIdx]->hover = true;
    } else if (focusZone == FZ_BMBTN) {
        (focusIdx == 0 ? btnBmAdd : btnBmDel)->hover = true;
    } else if (focusZone == FZ_BOTTOM) {
        (focusIdx == 0 ? btnCancel : btnAction)->hover = true;
    }
    bool showSelFile = (focusZone == FZ_FILES || focusZone == FZ_NONE);
    const bool showBmFocus = focusZone == FZ_BOOKMARKS;
    const bool bookmarkMenu = contextBookmark >= 0 && gFBContext && OpenMenu == gFBContext && gFBContext->open;

    // fondo normal (gris): toda la ventana es una card gris
    CardIn(0, 0, winW, winH, gray, NULL);

    // --- barra superior: nav + toggle + URL ---
    int m = gapGS, navSz = RowHeightGS + bordersGS, ny = m;
    bool canBack = histPos > 0, canForward = histPos + 1 < (int)history.size();
    Button* nav[] = { btnBack, btnFwd, btnUp, btnRefresh, btnView, btnNewFolder };
    int nx = m;
    for (int k = 0; k < NavCount(); k++) {
        Button* b = nav[k];
        b->Resize(navSz); b->width = navSz; b->height = navSz; b->card->Resize(navSz, navSz);
        b->sx = nx; b->sy = ny;
        if (k == 4) b->icon = gridView ? (int)IconType::list : (int)IconType::grid;
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)nx, (GLfloat)ny, 0); b->Render(); w3dEngine::PopMatrix();
        nx += navSz + m;
    }
    const bool pathFocused = g_activeTextField == &pathField;
    CardIn(pathX, pathY, pathW, navSz, background, pathFocused ? accent : grayUI);
    if (pathW > 2 * (gapGS + borderGS)) {
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(pathX + gapGS + borderGS), (GLfloat)(pathY + (navSz - LetterHeightGS) / 2), 0);
        w3dEngine::Color4fv(white);
        RenderTextField(pathField, pathFocused, textAlign::left, pathW - 2 * (gapGS + borderGS));
        w3dEngine::PopMatrix();
    }

    // --- panel de bookmarks (card oscura con margen) + items ---
    CardIn(panelX, panelY, panelW, panelH, background, NULL);
    int bmH = RowHeightGS + bordersGS;
    int botRow = RowHeightGS + bordersGS; // fila de +/- abajo
    int bmChipW = (panelW - 2 * gapGS) / bmCols; // ancho de cada acceso
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    (void)botRow;
    // RECIENTES (arriba): las ultimas carpetas usadas; abajo, el divisor que reparte el panel (se arrastra)
    if (!Virtual()) {
        const std::vector<std::string>& rec = W3dRecentFolders();
        // el titulo
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(panelX + 2 * gapGS), (GLfloat)(recTop + (bmH - LetterHeightGS) / 2), 0);
        w3dEngine::Color4f(grayUI[0], grayUI[1], grayUI[2], 1.0f);
        RenderBitmapText(T("Recent"), textAlign::left, panelW - 4 * gapGS);
        w3dEngine::PopMatrix();
        for (int i = 0; i < (int)rec.size(); i++) {
            int col = i % bmCols, row = i / bmCols;
            int bx = panelX + gapGS + col * bmChipW;
            int by = recTop + bmH + row * bmH;
            if (by + bmH > divY) break;
            int cw = bmChipW - gapGS;
            if (i == hoverRec) CardIn(bx, by, cw, bmH - gapGS / 2, hov, NULL);
            w3dEngine::PushMatrix();
            w3dEngine::Translatef((GLfloat)(bx + gapGS), (GLfloat)(by + (bmH - gapGS / 2 - LetterHeightGS) / 2), 0);
            w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
            RenderBitmapText(RecentLabel(rec[(size_t)i]), textAlign::left, cw - 2 * gapGS);
            w3dEngine::PopMatrix();
        }
        // el divisor: una linea (mas clara al arrastrarlo)
        const float* lc = dragSplit ? accent : grayUI;
        CardIn(panelX + gapGS, divY + gapGS / 2 - GlobalScale, panelW - 2 * gapGS, 2 * GlobalScale, lc, NULL);
    }
    for (int i = bmScrollRow * bmCols; i < (int)bookmarks.size(); i++) {
        int col = i % bmCols, row = i / bmCols - bmScrollRow;
        int bx = panelX + gapGS + col * bmChipW;
        int by = bmTop + row * bmH;
        if (by + bmH > bmBottom) break; // no entra (mas filas que alto)
        int cw = bmChipW - gapGS;
        // sin recuadro normal: solo hover (gris) o seleccionado (accent)
        const bool active = bookmarkMenu ? i == contextBookmark : bookmarks[i].path == currentPath;
        if (active) CardIn(bx, by, cw, bmH - gapGS / 2, accentDark, accent);
        else if (i == hoverBm || (showBmFocus && i == selBm)) CardIn(bx, by, cw, bmH - gapGS / 2, hov, NULL);
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(bx + gapGS), (GLfloat)(by + (bmH - gapGS / 2 - LetterHeightGS) / 2), 0);
        w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
        RenderBitmapText(T(bookmarks[i].name.c_str()), textAlign::left, cw - 2 * gapGS);
        w3dEngine::PopMatrix();
    }
    // botones + / -
    int half = (panelW - 2 * gapGS - gapGS) / 2;
    int byBot = panelY + panelH - botRow - gapGS / 2;
    btnBmAdd->Resize(half); btnBmAdd->width = half; btnBmAdd->card->Resize(half, btnBmAdd->height);
    btnBmDel->Resize(half); btnBmDel->width = half; btnBmDel->card->Resize(half, btnBmDel->height);
    btnBmAdd->sx = panelX + gapGS;             btnBmAdd->sy = byBot;
    btnBmDel->sx = panelX + gapGS + half + gapGS; btnBmDel->sy = byBot;
    if (!Virtual()) {   // (el proyecto por dentro no guarda accesos)
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)btnBmAdd->sx, (GLfloat)byBot, 0); btnBmAdd->Render(); w3dEngine::PopMatrix();
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)btnBmDel->sx, (GLfloat)byBot, 0); btnBmDel->Render(); w3dEngine::PopMatrix();
    }

    // --- area de archivos (card oscura) + entradas (cards) + scroll ---
    CardIn(fileX, fileY, fileW, fileH, background, NULL);
    int glY = W3dScreenHeight - (fileY + fileH);
    w3dEngine::Enable(w3dEngine::ScissorTest);
    w3dEngine::Scissor(fileX, glY, fileW, fileH);
    int baseY = fileY + borderGS + PosY; // PosY: offset del Scrollable (<=0)
    int rowPitch = RowHeightGS + GlobalScale; // 1px de gap entre renglones
    int contentW = fileW - (borderGS + 9 * GlobalScale) - gapGS; // sin pisar el scroll
    gFBThumbsFrame = 0; // limite de miniaturas nuevas por frame (se rearma cada frame)
    editW = 0;
    for (int i = 0; i < (int)entries.size(); i++) {
        int cx, cy, cw, ch;
        if (gridView) { cx = fileX + borderGS + (i % cols) * cellW; cy = baseY + (i / cols) * cellH; cw = cellW; ch = cellH; }
        else { cx = fileX + borderGS; cy = baseY + i * rowPitch; cw = contentW; ch = RowHeightGS; }
        if (cy + ch < fileY || cy > fileY + fileH) continue;

        // SIN recuadro normal: solo aparece al pasar el mouse (gris) o al
        // seleccionar (accent). En grilla el recuadro deja margen; en lista
        // ocupa el renglon (gap de 1px hacia abajo).
        int ex, ey, ew, eh;
        if (gridView) { ex = cx + gapGS / 2; ey = cy + gapGS / 2; ew = cw - gapGS; eh = ch - gapGS; }
        else { ex = cx; ey = cy; ew = cw; eh = ch; }
        if ((showSelFile && i == selected) || i == entryEdit) CardIn(ex, ey, ew, eh, accentDark, accent);
        else if (i == hover) CardIn(ex, ey, ew, eh, hov, NULL);

        const float* iconCol = entries[i].isDir ? kFolder : grayUI;
        int iconIdx = (i < (int)iconsEntry.size() && iconsEntry[(size_t)i] >= 0) ? iconsEntry[(size_t)i] : IconEntry(entries[i]);
        if (gridView) {
            int isz = gridIconSize, ix = cx + (cw - isz) / 2, iy = cy + gapGS * 2;
            const FBThumb* thmb = FBThumbOf(this, i);
            if (thmb) FBDrawThumb(thmb, ix, iy, isz);
            else
            {
                GLshort v[8] = { (GLshort)ix,(GLshort)iy,(GLshort)(ix+isz),(GLshort)iy,(GLshort)ix,(GLshort)(iy+isz),(GLshort)(ix+isz),(GLshort)(iy+isz) };
                w3dEngine::Color4f(iconCol[0], iconCol[1], iconCol[2], 1.0f);
                W3dDrawStrip4(v, IconsUV[iconIdx]->uvs);
            }
            // nombre: hasta 3 renglones, cada uno CENTRADO en la celda
            if (i == entryEdit) {
                editW = (std::min)(fileW - 2 * gapGS, (std::max)(20 * CharacterWidthGS, cw - 2 * gapGS));
                editX = (std::max)(fileX + gapGS, (std::min)(cx + (cw - editW) / 2, fileX + fileW - editW - gapGS));
                editY = iy + isz + gapGS; editH = RowHeightGS;
                continue;
            }
            int textW = cw - 2 * gapGS, maxChars = textW / CharacterWidthGS;
            std::vector<std::string> lines; WrapText(entries[i].name, maxChars, 3, lines);
            int lineH = LetterHeightGS + GlobalScale, ty = iy + isz + gapGS;
            for (size_t l = 0; l < lines.size(); l++) {
                int lw = CharCount(lines[l]) * CharacterWidthGS, lx = cx + (cw - lw) / 2;
                w3dEngine::PushMatrix();
                w3dEngine::Translatef((GLfloat)lx, (GLfloat)(ty + (int)l * lineH), 0);
                w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
                RenderBitmapText(lines[l], textAlign::left, lw + CharacterWidthGS);
                w3dEngine::PopMatrix();
            }
        } else {
            int isz = IconSizeGS, iy = cy + (ch - isz) / 2, ix = ex + gapGS;
            const FBThumb* thmb = FBThumbOf(this, i);
            if (thmb) FBDrawThumb(thmb, ix, iy, isz);
            else
            {
                GLshort v[8] = { (GLshort)ix,(GLshort)iy,(GLshort)(ix+isz),(GLshort)iy,(GLshort)ix,(GLshort)(iy+isz),(GLshort)(ix+isz),(GLshort)(iy+isz) };
                w3dEngine::Color4f(iconCol[0], iconCol[1], iconCol[2], 1.0f);
                W3dDrawStrip4(v, IconsUV[iconIdx]->uvs);
            }
            if (i == entryEdit) {
                editX = ix + isz + gapGS; editY = cy; editW = cw - isz - 3 * gapGS; editH = ch;
                continue;
            }
            w3dEngine::PushMatrix();
            w3dEngine::Translatef((GLfloat)(ix + isz + gapGS), (GLfloat)(cy + (ch - LetterHeightGS) / 2), 0);
            w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
            RenderBitmapText(entries[i].name, textAlign::left, ew - (isz + 3 * gapGS));
            w3dEngine::PopMatrix();
        }
    }
    if (EditingEntry() && editW > 0) RenderEntryName(editX, editY, editW, editH);
    w3dEngine::Disable(w3dEngine::ScissorTest);
    // la barra de scroll REAL (misma textura/comportamiento que el outliner)
    w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)fileX, (GLfloat)fileY, 0); DrawScrollbar(pane); w3dEngine::PopMatrix();

    // --- GUARDAR COMO: la barra "Nombre de archivo" (la caja es una caja de texto: tocarla la enfoca) ---
    if (withName) {
        const int barH = RowHeightGS + bordersGS, ny = winH - botH + m;
        const std::string et = std::string(T("File name")) + ":";
        const int ew = (CharCount(et) + 1) * CharacterWidthGS;
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)m, (GLfloat)(ny + (barH - LetterHeightGS) / 2), 0);
        w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
        RenderBitmapText(et, textAlign::left, ew);
        w3dEngine::PopMatrix();
        nameX = m + ew; nameY = ny; nameW = winW - nameX - m; nameH = barH;
        const bool focus = (g_activeTextField == &fileName);
        CardIn(nameX, nameY, nameW, nameH, COL(ColorID::black), focus ? accent : grayUI);
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(nameX + gapGS * 2), (GLfloat)(nameY + (barH - LetterHeightGS) / 2), 0);
        w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
        RenderTextField(fileName, focus, 0, nameW - gapGS * 4);
        w3dEngine::PopMatrix();
    }
    // --- barra inferior: Cancelar (50%) + Accion (50%, verde si valida) ---
    int by = winH - botH + m + (withName ? RowHeightGS + bordersGS + m : 0), botW = (winW - 2 * m - m) / 2;
    const bool acceptsPath = g_activeTextField == &pathField;
    btnAction->text = EditingEntry() ? T(creatingFolder ? "Create Folder" : "Rename") : acceptsPath ? T("Open") : LabelAction();
    if (EditingEntry() || acceptsPath || selectionValid()) { // listo: verde, texto negro, borde normal
        btnAction->tint = accent; btnAction->textColor = COL(ColorID::black); btnAction->borderColor = NULL;
    } else {                 // apagado: gris plano, borde = el mismo fondo (sin remarcar)
        btnAction->tint = grayUI; btnAction->textColor = gray; btnAction->borderColor = grayUI;
    }
    btnCancel->Resize(botW); btnCancel->width = botW; btnCancel->card->Resize(botW, btnCancel->height);
    btnAction->Resize(botW); btnAction->width = botW; btnAction->card->Resize(botW, btnAction->height);
    btnCancel->sx = m;              btnCancel->sy = by;
    btnAction->sx = m + botW + m;   btnAction->sy = by;
    w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)m, (GLfloat)by, 0); btnCancel->Render(); w3dEngine::PopMatrix();
    w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)(m + botW + m), (GLfloat)by, 0); btnAction->Render(); w3dEngine::PopMatrix();

    // --- EL CARTEL: "Sobrescribir archivo?" con el nombre, Sobrescribir (verde) / Cancelar ---
    if (confirming) {
        const int barH = RowHeightGS + bordersGS;
        std::string arch = pathOverwrite; { const size_t b = arch.find_last_of("/\\"); if (b != std::string::npos) arch = arch.substr(b + 1); }
        const std::string tit = T(deletingEntry ? "Delete selected?" : "Overwrite file?");
        btnOverwrite->text = T(deletingEntry ? "Delete" : "Overwrite");
        int cw = (CharCount(arch) > CharCount(tit) ? CharCount(arch) : CharCount(tit)) * CharacterWidthGS + 6 * gapGS;
        if (cw < 200 * GlobalScale) cw = 200 * GlobalScale;
        if (cw > winW - 4 * m) cw = winW - 4 * m;
        const int ch = 2 * (LetterHeightGS + gapGS) + barH + 5 * gapGS;
        const int cx = (winW - cw) / 2, cy = (winH - ch) / 2;
        CardIn(cx, cy, cw, ch, background, accent);
        w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)(cx + 3 * gapGS), (GLfloat)(cy + 2 * gapGS), 0);
        RenderBitmapText(tit, textAlign::left, cw - 6 * gapGS); w3dEngine::PopMatrix();
        w3dEngine::Color4f(grayUI[0], grayUI[1], grayUI[2], 1.0f);   // (el nombre del archivo, en el gris claro de la UI)
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)(cx + 3 * gapGS), (GLfloat)(cy + 3 * gapGS + LetterHeightGS), 0);
        RenderBitmapText(arch, textAlign::left, cw - 6 * gapGS); w3dEngine::PopMatrix();
        const int bw = (cw - 3 * 2 * gapGS) / 2, bby = cy + ch - barH - 2 * gapGS;
        btnNotOverwrite->Resize(bw); btnNotOverwrite->width = bw; btnNotOverwrite->card->Resize(bw, btnNotOverwrite->height);
        btnOverwrite->Resize(bw); btnOverwrite->width = bw; btnOverwrite->card->Resize(bw, btnOverwrite->height);
        static const float danger[3] = { 0.77f, 0.21f, 0.17f };
        btnOverwrite->tint = deletingEntry ? danger : accent;
        btnOverwrite->textColor = deletingEntry ? white : COL(ColorID::black);
        btnNotOverwrite->sx = cx + 2 * gapGS; btnNotOverwrite->sy = bby;
        btnOverwrite->sx = cx + cw - 2 * gapGS - bw; btnOverwrite->sy = bby;
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)btnNotOverwrite->sx, (GLfloat)bby, 0); btnNotOverwrite->Render(); w3dEngine::PopMatrix();
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)btnOverwrite->sx, (GLfloat)bby, 0); btnOverwrite->Render(); w3dEngine::PopMatrix();
    }

    endView();
}

// ---------------------------------------------------------------- input
int FileBrowser::EntryAt(int mx, int my) {
    if (mx < fileX + borderGS || mx >= fileX + fileW - 9 * GlobalScale - gapGS ||
        my < fileY || my >= fileY + fileH) return -1;
    int rel = my - (fileY + borderGS + PosY);
    if (rel < 0) return -1;   // franja del borde superior: -3/40 daba 0 y "clickeaba" el item 0
    int idx;
    if (gridView) {
        int col = (mx - fileX - borderGS) / cellW; if (col < 0 || col >= cols) return -1;
        idx = (rel / cellH) * cols + col;
    } else idx = rel / (RowHeightGS + GlobalScale);
    return (idx >= 0 && idx < (int)entries.size()) ? idx : -1;
}
void FileBrowser::PanelZones(int& recTop, int& divY, int& bmTop, int& bmBottom) const {
    const int botRow = RowHeightGS + bordersGS;
    recTop = panelY + gapGS;
    bmBottom = panelY + panelH - botRow - gapGS;
    if (Virtual()) { divY = recTop; bmTop = recTop; return; }   // (el proyecto por dentro: sin recientes)
    const int total = bmBottom - recTop;
    divY = recTop + (int)((float)total * gFBSplit);
    bmTop = divY + gapGS;
}
int FileBrowser::RecentAt(int mx, int my) {
    if (Virtual() || mx < panelX + gapGS || mx >= panelX + panelW - gapGS) return -1;
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    if (my < recTop || my >= divY) return -1;
    const int bmH = RowHeightGS + bordersGS;
    recTop += bmH;   // (el titulo "Recientes")
    if (my < recTop) return -1;
    const int chipW = (panelW - 2 * gapGS) / bmCols;
    const int col = (mx - (panelX + gapGS)) / chipW; if (col < 0 || col >= bmCols) return -1;
    const int idx = ((my - recTop) / bmH) * bmCols + col;
    return (idx >= 0 && idx < (int)W3dRecentFolders().size()) ? idx : -1;
}
int FileBrowser::BookmarkAt(int mx, int my) {
    int bmH = RowHeightGS + bordersGS;
    int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
    if (mx < panelX + gapGS || mx >= panelX + panelW - gapGS || my < bmTop) return -1;
    // borde INFERIOR (misma bmZone que el render): sin esto se podian clickear
    // bookmarks NO dibujados (o el hueco antes de los botones +/-)
    if (my >= bmBottom) return -1;
    int bmChipW = (panelW - 2 * gapGS) / bmCols;
    int col = (mx - (panelX + gapGS)) / bmChipW; if (col < 0 || col >= bmCols) return -1;
    int row = (my - bmTop) / bmH;
    if (bmTop + (row + 1) * bmH > bmBottom) return -1;
    int idx = (row + bmScrollRow) * bmCols + col;
    return (idx >= 0 && idx < (int)bookmarks.size()) ? idx : -1;
}

bool FileBrowser::Click(int mx, int my) {
    // el cartel de sobrescribir: solo sus dos botones
    if (confirming) {
        if (btnOverwrite->Contains(mx, my)) ConfirmEntry(true);
        else if (btnNotOverwrite->Contains(mx, my)) ConfirmEntry(false);
        return true;
    }
    if (TextAt(mx, my)) {
#ifdef W3D_3DS
        EditTextAt(mx, my, true);
#else
        EditTextAt(mx, my, false);
#endif
        return true;
    }
    if (EditingEntry()) {
        if (btnAction->Contains(mx, my)) FinishEntryName(true);
        else if (btnCancel->Contains(mx, my)) FinishEntryName(false);
        return true;
    }
    if (g_activeTextField == &pathField) {
        if (btnAction->Contains(mx, my)) return KeyInText(true);
        if (btnCancel->Contains(mx, my)) return KeyInText(false);
        g_activeTextField = NULL;
        pathField.SetText(DisplayPath());
    }
    if (g_activeTextField == &fileName) g_activeTextField = NULL;
    if (btnBack->Contains(mx, my)) { Back(); return true; }
    if (btnFwd->Contains(mx, my)) { Forward(); return true; }
    if (btnUp->Contains(mx, my)) { Up(); return true; }
    if (btnRefresh->Contains(mx, my)) { Update(); return true; }
    if (NavCount() == 6 && btnNewFolder->Contains(mx, my)) { BeginFolder(); return true; }
    if (btnView->Contains(mx, my)) { gridView = !gridView; PosY = 0; return true; }
    if (btnCancel->Contains(mx, my)) { Close(); return true; }
    if (btnAction->Contains(mx, my)) { Accept(); return true; }
    if (btnBmAdd->Contains(mx, my)) { AddBookmark(currentPath); return true; }
    if (btnBmDel->Contains(mx, my)) { RemoveBookmark(); return true; }
    // arrastre del scroll
    ScrollMouseOver(pane, mx - fileX, my - fileY);
    if (mouseOverScrollY) { mouseOverScrollYpress = true; dragMy = my; return true; }
    // el DIVISOR recientes / accesos: se agarra cerca de la linea
    if (!Virtual() && mx >= panelX && mx < panelX + panelW) {
        int recTop, divY, bmTop, bmBottom; PanelZones(recTop, divY, bmTop, bmBottom);
        if (my >= divY - 2 * GlobalScale && my <= bmTop + 2 * GlobalScale) { dragSplit = true; return true; }
    }
    int rc = RecentAt(mx, my);
    if (rc >= 0) { const std::string d = W3dRecentFolders()[(size_t)rc]; if (d != currentPath && w3dFileSystem::IsDir(d)) Navigate(d, true); return true; }
    int bm = BookmarkAt(mx, my);
    if (BookmarksUnder(mx, my)) {
        bmPressed = bm; bmPressX = mx; bmPressY = my; bmDragging = true;
        return true;
    }
    // Press dentro del area de la lista: NO abrir ahora. Se guarda y se abre al SOLTAR
    // (si fue un tap). Si el dedo se arrastra, Motion() lo convierte en scroll y no abre.
    int e = EntryAt(mx, my);
    listPressed = InFiles(mx, my); listPressEntry = e;
    listPressY = my; listLastY = my; listDragging = false;
    return true;
}

bool FileBrowser::Motion(int mx, int my) {
    return Motion(mx, my, false);
}

bool FileBrowser::Motion(int mx, int my, bool touch) {
    if (touch) ClearHoverMouse();
    focusZone = FZ_NONE; // el mouse se movio: manda el mouse, no las flechas
    if (dragSplit && leftMouseDown) {   // (arrastrando el divisor: la proporcion entre recientes y accesos)
        ViewPortClickDown = true;
        const int botRow = RowHeightGS + bordersGS;
        const int top = panelY + gapGS, bottom = panelY + panelH - botRow - gapGS;
        if (bottom > top) { float f = (float)(my - top) / (float)(bottom - top); if (f < 0.1f) f = 0.1f; if (f > 0.9f) f = 0.9f; gFBSplit = f; }
        return true;
    }
    if (bmDragging && leftMouseDown) {
        const int dy = bmPressY - my;
        if (abs(mx - bmPressX) + abs(dy) >= 8 * GlobalScale) bmPressed = -1;
        const int line = RowHeightGS + bordersGS;
        const int rows = dy / line;
        if (rows) {
            ScrollBookmarks(rows);
            bmPressY -= rows * line;
        }
        return true;
    }
    ScrollMouseOver(pane, mx - fileX, my - fileY);
    if (leftMouseDown && mouseOverScrollYpress) {
        ViewPortClickDown = true;
        int d = my - dragMy; dragMy = my;
        ScrollY(d);
        return true;
    }
    // arrastre con el dedo/mouse SOBRE LA LISTA -> scrollear (y cancelar el tap: no abre)
    if (leftMouseDown && listPressed) {
        if (!listDragging && abs(my - listPressY) > 8 * GlobalScale) listDragging = true;
        if (listDragging) {
            ViewPortClickDown = true;
            // arrastre del CONTENIDO 1:1 (ScrollY solo mueve sobre la barra o con la rueda)
            ScrollByTouch(0, my - listLastY); listLastY = my;
            return true;
        }
    }
    if (touch) return true;
    hover = EntryAt(mx, my);
    hoverBm = BookmarkAt(mx, my);
    hoverRec = RecentAt(mx, my);
    btnBack->hover = btnBack->Contains(mx, my); btnFwd->hover = btnFwd->Contains(mx, my);
    btnUp->hover = btnUp->Contains(mx, my); btnView->hover = btnView->Contains(mx, my);
    btnRefresh->hover = btnRefresh->Contains(mx, my);
    btnNewFolder->hover = NavCount() == 6 && btnNewFolder->Contains(mx, my);
    btnBmAdd->hover = btnBmAdd->Contains(mx, my); btnBmDel->hover = btnBmDel->Contains(mx, my);
    btnCancel->hover = btnCancel->Contains(mx, my); btnAction->hover = btnAction->Contains(mx, my);
    btnOverwrite->hover = confirming && btnOverwrite->Contains(mx, my); btnNotOverwrite->hover = confirming && btnNotOverwrite->Contains(mx, my);
    return true;
}

void FileBrowser::Wheel(int delta) {
    if (EditingEntry() || confirming) return;
    MouseWheel = true;
    ScrollY(delta * 6 * GlobalScale); // mismo paso que el outliner
    MouseWheel = false;
}

void FileBrowser::Release() {
    mouseOverScrollYpress = false; ViewPortClickDown = false; dragSplit = false;
    // fue un TAP (press + soltar sin arrastrar) sobre una entrada -> recien ahi se abre
    const int entry = listPressed && !listDragging ? listPressEntry : -1;
    const int bookmark = bmPressed;
    CancelPress();
    if (bookmark >= 0 && bookmark < (int)bookmarks.size()) {
        if (bookmarks[bookmark].path != currentPath) Navigate(bookmarks[bookmark].path, true);
    } else if (entry >= 0) OpenEntry(entry);
}

void FileBrowser::CancelPress() {
    mouseOverScrollYpress = false;
    dragSplit = bmDragging = false;
    listPressed = listDragging = false;
    listPressEntry = bmPressed = -1;
}

int FileBrowser::NavCount() const { return libBrowse.empty() ? 6 : 5; }

std::string FileBrowser::DisplayPath() const {
    if (!libBrowse.empty()) return libBrowse + ".w3d/" + currentPath;
    if (projectView >= 0) return ProjectNameUrl() + "/" + currentPath;
    return currentPath;
}

bool FileBrowser::InFiles(int mx, int my) const {
    return !EditingEntry() && !confirming &&
        mx >= fileX && mx < fileX + fileW && my >= fileY && my < fileY + fileH;
}

void FileBrowser::ZoomGrid(float factor, int mx, int my) {
    if (!gridView || EditingEntry() || confirming || factor <= 0.0f) return;
    const float next = (std::max)(0.6f, (std::min)(2.7f, gridZoom * factor));
    if (next == gridZoom) return;
    Layout();
    if (!InFiles(mx, my)) { mx = fileX + borderGS; my = fileY + borderGS; }
    int entry = EntryAt(mx, my);
    if (entry < 0) entry = (std::min)((int)entries.size() - 1, (-PosY / cellH) * cols);
    const float rowOffset = entry < 0 ? 0.0f :
        (float)(my - fileY - borderGS - PosY - (entry / cols) * cellH) / cellH;
    gridZoom = next;
    Layout();
    if (entry >= 0) {
        PosY = my - fileY - borderGS - (entry / cols) * cellH - (int)(rowOffset * cellH);
        ScrollByTouch(0, 0);
    }
    g_redraw = true;
}

void FileBrowser::WheelAt(int delta, int mx, int my, bool ctrl) {
    if (TextAt(mx, my) && !ctrl) ScrollText(mx, my, delta * CharacterWidthGS * 3);
    else if (ctrl) ZoomGrid(powf(1.15f, (float)delta), mx, my);
    else if (BookmarksUnder(mx, my)) ScrollBookmarks(-delta);
    else Wheel(delta);
}

TextField* FileBrowser::FieldAt(int mx, int my) {
    if (EditingEntry()) {
        return mx >= editX && mx < editX + editW && my >= editY && my < editY + editH ? &entryName : NULL;
    }
    if (mx >= pathX && mx < pathX + pathW && my >= pathY && my < pathY + RowHeightGS + bordersGS) return &pathField;
    if (withName && mx >= nameX && mx < nameX + nameW && my >= nameY && my < nameY + nameH)
        return &fileName;
    return NULL;
}

bool FileBrowser::TextAt(int mx, int my) {
    return !confirming && FieldAt(mx, my) != NULL;
}

bool FileBrowser::ScrollText(int mx, int my, int dx) {
    TextField* field = FieldAt(mx, my);
    if (!field || confirming) return false;
    const int width = field == &pathField ? pathW - 2 * (gapGS + borderGS) :
        field == &entryName ? editW - 2 * borderGS : nameW - 4 * gapGS;
    ScrollTextField(*field, -dx, width);
    return true;
}

void FileBrowser::EditTextAt(int mx, int my, bool keyboard) {
    TextField* field = FieldAt(mx, my);
    if (!field || confirming || (field == &pathField && Virtual())) return;
    if (g_activeTextField != field) { TextFieldFocus(field); field->SelectAll(); }
    else { TextFieldMouseDown(mx, my, false, false); TextFieldMouseUp(); }
    if (keyboard) KeyboardTextOpen();
}

bool FileBrowser::CanContextAt(int mx, int my) {
    if (confirming) return false;
    TextField* field = FieldAt(mx, my);
    if (field) return field != &pathField || !Virtual();
    return !EditingEntry() && (BookmarkAt(mx, my) >= 0 || EntryAt(mx, my) >= 0);
}

bool FileBrowser::ClickRight(int mx, int my) {
    if (!CanContextAt(mx, my)) return false;
    if (TextField* field = FieldAt(mx, my)) {
        if (g_activeTextField != field) { TextFieldFocus(field); field->SelectAll(); }
        return MenuTextForActiveField(mx, my);
    }
    const int bookmark = BookmarkAt(mx, my);
    ContextMenu(bookmark >= 0 ? -1 : EntryAt(mx, my), bookmark, mx, my);
    return true;
}

bool FileBrowser::CanContextFocus() const {
    return !EditingEntry() && !confirming &&
        ((focusZone == FZ_FILES && selected >= 0 && selected < (int)entries.size()) ||
         (focusZone == FZ_BOOKMARKS && selBm >= 0 && selBm < (int)bookmarks.size()));
}

bool FileBrowser::ContextFocus() {
    if (!CanContextFocus()) return false;
    Layout();
    if (focusZone == FZ_BOOKMARKS) ContextMenu(-1, selBm, panelX + panelW / 2, panelY + panelH / 2);
    else {
        EnsureVisible(selected);
        const int pitch = gridView ? cellH : RowHeightGS + GlobalScale;
        const int col = gridView ? selected % cols : 0;
        const int row = gridView ? selected / cols : selected;
        ContextMenu(selected, -1, fileX + borderGS + col * cellW + gapGS,
                    fileY + borderGS + PosY + row * pitch + pitch / 2);
    }
    return true;
}

void FileBrowser::ContextMenu(int entry, int bookmark, int mx, int my) {
    CancelPress();
    contextEntry = entry; contextBookmark = bookmark;
    if (g_activeTextField == &pathField) { g_activeTextField = NULL; pathField.SetText(DisplayPath()); }
    if (g_activeTextField == &fileName) g_activeTextField = NULL;
    if (!gFBContext) gFBContext = new PopupMenu();
    PopupMenu* menu = gFBContext;
    if (OpenMenu) OpenMenu->Close();
    menu->Clear();
    menu->action = ContextPicked;
    if (bookmark >= 0) {
        menu->title = T(bookmarks[bookmark].name.c_str());
        menu->Add(T("Open"), FBOpen, (int)IconType::folder);
        if (bookmarks[bookmark].user) {
            menu->Add(T("Remove Bookmark"), FBRemoveBookmark, (int)IconType::minus);
            if (bookmark > 0 && bookmarks[bookmark - 1].user)
                menu->Add(T("Move Up"), FBBmUp);
            if (bookmark + 1 < (int)bookmarks.size() && bookmarks[bookmark + 1].user)
                menu->Add(T("Move Down"), FBBmDown);
        }
    } else {
        const w3dFileSystem::DirEntry& item = entries[entry];
        menu->title = item.name;
        if (item.isDir) menu->Add(T("Open"), FBOpen, (int)IconType::folder);
        else if (onAccept && PassesFilter(item)) menu->Add(T("Select"), FBSelect, (int)IconType::selection);
        if (!Virtual()) {
            menu->Add(T("Rename"), FBRename);
            menu->Add(T("Duplicate"), FBDuplicate, (int)IconType::copy);
            menu->Add(T("Delete"), FBDelete, (int)IconType::trash);
            if (item.isDir) menu->Add(T("Add Bookmark"), FBBookmark, (int)IconType::plus);
        }
    }
    if (menu->items.empty()) return;
    ClearHoverMouse();
    if (bookmark >= 0) {
        focusZone = FZ_BOOKMARKS;
        selBm = bookmark;
    } else {
        focusZone = FZ_FILES;
        if (withName && selected != entry && !entries[entry].isDir) fileName.SetText(entries[entry].name);
        selected = entry;
    }
    menu->Open(mx, my, MenuScreenW, MenuScreenH);
    OpenMenu = menu;
    g_redraw = true;
}

void FileBrowser::ContextPicked(int action) {
    if (FileBrowser* browser = dynamic_cast<FileBrowser*>(PopUpActive)) browser->ContextAction(action);
}

void FileBrowser::ContextAction(int action) {
    if (contextBookmark >= 0 && contextBookmark < (int)bookmarks.size()) {
        const int index = contextBookmark;
        if (action == FBOpen) {
            if (bookmarks[index].path != currentPath) Navigate(bookmarks[index].path, true);
        } else {
            selBm = index;
            if (action == FBRemoveBookmark) RemoveBookmark();
            else if (action == FBBmUp || action == FBBmDown) MoveBookmark(action == FBBmUp ? -1 : 1);
        }
        g_redraw = true;
        return;
    }
    if (contextEntry < 0 || contextEntry >= (int)entries.size()) return;
    const int index = contextEntry;
    const w3dFileSystem::DirEntry item = entries[index];
    const std::string path = Join(currentPath, item.name);
    if (action == FBOpen && item.isDir) OpenEntry(index);
    else if (action == FBSelect && !item.isDir && PassesFilter(item) && onAccept) {
        selected = index;
        if (withName) fileName.SetText(item.name);
        Accept();
        return;
    } else if (!Virtual()) {
        if (action == FBRename) BeginEntryName(index, false);
        else if (action == FBBookmark && item.isDir) AddBookmark(path);
        else if (action == FBDelete) {
            confirming = deletingEntry = true;
            pathOverwrite = path;
        } else if (action == FBDuplicate) {
            const std::string copy = AvailableName(item.name, item.isDir);
            if (w3dFileSystem::DiskDuplicate(path, Join(currentPath, copy))) SelectEntryNamed(copy);
            else Notify(T("Could not duplicate the entry"), true);
        }
    }
    g_redraw = true;
}

std::string FileBrowser::AvailableName(const std::string& name, bool folder) const {
    const size_t dot = folder ? std::string::npos : name.find_last_of('.');
    const std::string base = dot != std::string::npos && dot != 0 ? name.substr(0, dot) : name;
    const std::string ext = dot != std::string::npos && dot != 0 ? name.substr(dot) : std::string();
    std::string candidate = name;
    for (unsigned suffix = 1; ; ++suffix) {
        bool occupied = !Virtual() && w3dFileSystem::DiskEntryExists(Join(currentPath, candidate));
        for (size_t i = 0; i < entries.size() && !occupied; ++i) occupied = entries[i].name == candidate;
        if (!occupied) return candidate;
        char serial[24];
        snprintf(serial, sizeof(serial), ".%03u", suffix);
        candidate = base + serial + ext;
    }
}

void FileBrowser::BeginFolder() {
    w3dFileSystem::DirEntry draft;
    draft.name = AvailableName(T("New Folder"), true);
    draft.isDir = true;
    int index = 0;
    while (index < (int)entries.size() && entries[index].isDir && entries[index].name < draft.name) ++index;
    entries.insert(entries.begin() + index, draft);
    if (projectView >= 0) idsProject.insert(idsProject.begin() + index, std::string());
    BeginEntryName(index, true);
}

void FileBrowser::BeginEntryName(int entry, bool create) {
    entryEdit = selected = entry;
    creatingFolder = create;
    focusZone = FZ_FILES;
    entryName.SetText(entries[entry].name);
    TextFieldFocus(&entryName);
    entryName.SelectAll();
    Layout();
    extern bool ToolbarUsesTouch();
    if (ToolbarUsesTouch()) KeyboardTextOpen();
    g_redraw = true;
}

void FileBrowser::RenderEntryName(int x, int y, int w, int h) {
    CardIn(x, y, w, h, COL(ColorID::background), COL(ColorID::accent));
    w3dEngine::PushMatrix();
    w3dEngine::Translatef((GLfloat)(x + borderGS), (GLfloat)(y + (h - LetterHeightGS) / 2), 0);
    w3dEngine::Color4fv(COL(ColorID::white));
    RenderTextField(entryName, g_activeTextField == &entryName, textAlign::left, w - 2 * borderGS);
    w3dEngine::PopMatrix();
}

void FileBrowser::FinishEntryName(bool confirm) {
    if (!EditingEntry()) return;
    const std::string old = entries[entryEdit].name;
    std::string name = old;
    if (confirm) {
        const size_t first = entryName.text.find_first_not_of(" \t");
        const size_t last = entryName.text.find_last_not_of(" \t");
        name = first == std::string::npos ? std::string() : entryName.text.substr(first, last - first + 1);
        bool ok = !name.empty() && name[0] != '.' && name.find_first_of("/\\:") == std::string::npos;
        if (ok && creatingFolder && projectView >= 0) {
            std::string path;
            ok = W3dNewFolder(currentPath, name, &path);
            if (ok) name = W3dFolderLeaf(path);
        } else if (ok && creatingFolder) {
            ok = w3dFileSystem::DiskCreateDirectory(Join(currentPath, name));
        } else if (ok && name != old) {
            ok = w3dFileSystem::DiskRename(Join(currentPath, old), Join(currentPath, name));
            if (ok && entries[entryEdit].isDir) {
                const std::string source = Join(currentPath, old), dest = Join(currentPath, name);
                bool changed = false;
                for (size_t i = 0; i < bookmarks.size(); ++i) {
                    if (!bookmarks[i].user) continue;
                    std::string& path = bookmarks[i].path;
                    if (path == source || path.compare(0, source.size() + 1, source + "/") == 0) {
                        if (path == source) bookmarks[i].name = name;
                        path = dest + path.substr(source.size());
                        changed = true;
                    }
                }
                if (changed) w3dFileSystem::SaveUserBookmarks(bookmarks);
            }
        }
        if (!ok) {
            Notify(T(creatingFolder ? "Could not create folder" : "Could not rename the entry"), true);
            entryName.SelectAll();
            g_redraw = true;
            return;
        }
    }
    if (!confirm && creatingFolder) name.clear();
    creatingFolder = false;
    entryEdit = -1;
    if (g_activeTextField == &entryName) g_activeTextField = NULL;
    SelectEntryNamed(name);
    g_redraw = true;
}

void FileBrowser::SelectEntryNamed(const std::string& name) {
    const int oldY = PosY;
    FBFreeThumbs();
    Reload();
    for (int i = 0; i < (int)entries.size(); ++i)
        if (entries[i].name == name) { selected = i; break; }
    PosY = oldY;
    Layout();
    if (selected >= 0) {
        focusZone = FZ_FILES;
        EnsureVisible(selected);
    }
}

void FileBrowser::ConfirmEntry(bool confirm) {
    if (!confirming) return;
    if (deletingEntry) {
        deletingEntry = confirming = false;
        if (confirm) {
            if (!w3dFileSystem::DiskDelete(pathOverwrite)) Notify(T("Could not delete the entry"), true);
            Update();
        }
    } else if (confirm) Accept();
    else {
        confirming = false;
        TextFieldFocus(&fileName);
        fileName.SelectAll();
    }
    g_redraw = true;
}

void FileBrowser::EnsureVisible(int idx) {
    if (idx < 0) return;
    int top, bottom;
    if (gridView) { int c = (cols < 1) ? 1 : cols; int row = idx / c; top = row * cellH; bottom = top + cellH; } // cols=0 antes del 1er Resize -> /0
    else { int rh = RowHeightGS + GlobalScale; top = idx * rh; bottom = top + rh; } // MISMO paso que el render/hit-test (antes usaba bordersGS y el foco quedaba fuera de vista)
    if (top + PosY < 0) PosY = -top;
    if (bottom + borderGS + PosY > fileH) PosY = fileH - borderGS - bottom;
    if (PosY > 0) PosY = 0; if (MaxPosY > PosY) PosY = MaxPosY;
}

// limpia todos los hovers de mouse (las flechas toman el control del foco)
void FileBrowser::ClearHoverMouse() {
    hover = hoverBm = hoverRec = -1;
    btnOverwrite->hover = btnNotOverwrite->hover = false;
    btnBack->hover = btnFwd->hover = btnUp->hover = btnRefresh->hover = btnView->hover = false;
    btnBmAdd->hover = btnBmDel->hover = false;
    btnCancel->hover = btnAction->hover = btnNewFolder->hover = false;
}

// mueve el foco con las flechas. Salta entre zonas segun la orientacion:
//  vertical:   TOP <-(arriba) FILES <-(arriba) -> (abajo) BOOKMARKS -> BMBTN -> BOTTOM
//  horizontal: BOOKMARKS <-(izq)/(der)-> FILES ; arriba=TOP, abajo=BOTTOM/BMBTN
void FileBrowser::MoveFocus(int dir) {
    ClearHoverMouse();
    // primera tecla (o foco perdido por el mouse): revelar sin moverse aun
    if (focusZone == FZ_NONE) {
        if (!entries.empty()) { focusZone = FZ_FILES; if (selected < 0) selected = 0; EnsureVisible(selected); }
        else { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : 0; }
        return;
    }
    // normalizar indices invalidos (p.ej. tras navegar a otra carpeta)
    if (focusZone == FZ_FILES && (selected < 0 || selected >= (int)entries.size())) {
        if (entries.empty()) { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : 0; return; }
        selected = 0; EnsureVisible(selected); return;
    }
    if (focusZone == FZ_BOOKMARKS && (selBm < 0 || selBm >= (int)bookmarks.size())) {
        selBm = bookmarks.empty() ? -1 : 0; return;
    }

    int nCols = gridView ? cols : 1; if (nCols < 1) nCols = 1;
    switch (focusZone) {
    case FZ_TOP:
        if (dir == LayoutKey::Left)       { if (focusIdx > 0) focusIdx--; }
        else if (dir == LayoutKey::Right) { if (focusIdx < NavCount() - 1) focusIdx++; }
        else if (dir == LayoutKey::Down) {
            if (horizontal && focusIdx == 0) { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : 0; }
            else { focusZone = FZ_FILES; if (selected < 0) selected = 0; EnsureVisible(selected); }
        }
        break;
    case FZ_FILES:
        if (dir == LayoutKey::Up) {
            if (selected - nCols >= 0) { selected -= nCols; EnsureVisible(selected); }
            else { focusZone = FZ_TOP; focusIdx = 0; }            // arriba de todo: barra superior
        } else if (dir == LayoutKey::Down) {
            if (selected + nCols < (int)entries.size()) { selected += nCols; EnsureVisible(selected); }
            else if (horizontal) { focusZone = FZ_BOTTOM; focusIdx = 1; } // a Cancelar/Accion
            else { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : 0; } // vertical: a los accesos
        } else if (dir == LayoutKey::Left) {
            if (gridView && (selected % nCols) != 0) { selected--; EnsureVisible(selected); }
            else if (horizontal) { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : 0; } // izq: a los accesos
            else if (!gridView && selected > 0) { selected--; EnsureVisible(selected); }
        } else if (dir == LayoutKey::Right) {
            if (gridView && (selected % nCols) != nCols - 1 && selected + 1 < (int)entries.size()) { selected++; EnsureVisible(selected); }
        }
        break;
    case FZ_BOOKMARKS: {
        int bc = (bmCols < 1) ? 1 : bmCols; // 1=lista (horizontal), N=grilla (vertical)
        if (dir == LayoutKey::Up) {
            if (selBm - bc >= 0) selBm -= bc;
            else if (horizontal) { focusZone = FZ_TOP; focusIdx = 0; }   // horizontal: arriba=barra
            else if (entries.empty()) { focusZone = FZ_TOP; focusIdx = 0; } // carpeta VACIA: no hay ficheros que atravesar -> directo a la barra (Back/Up), sino quedabas atrapado
            else { focusZone = FZ_FILES; if (selected < 0) selected = (int)entries.size() - 1; EnsureVisible(selected); } // vertical: arriba=ficheros
        } else if (dir == LayoutKey::Down) {
            if (selBm + bc < (int)bookmarks.size()) selBm += bc;
            else { focusZone = FZ_BMBTN; focusIdx = 0; }                 // abajo: botones + / -
        } else if (dir == LayoutKey::Left) {
            if (bc > 1 && (selBm % bc) != 0) selBm--;                  // grilla: dentro de la fila
        } else if (dir == LayoutKey::Right) {
            if (bc > 1) { if ((selBm % bc) != bc - 1 && selBm + 1 < (int)bookmarks.size()) selBm++; }
            else { focusZone = FZ_FILES; if (selected < 0) selected = 0; EnsureVisible(selected); } // lista: derecha=ficheros
        }
        break; }
    case FZ_BMBTN:
        if (dir == LayoutKey::Left)       focusIdx = 0;
        else if (dir == LayoutKey::Right) focusIdx = 1;
        else if (dir == LayoutKey::Up)    { focusZone = FZ_BOOKMARKS; selBm = bookmarks.empty() ? -1 : (int)bookmarks.size() - 1; }
        else if (dir == LayoutKey::Down)  { focusZone = FZ_BOTTOM; focusIdx = 0; }
        break;
    case FZ_BOTTOM:
        if (dir == LayoutKey::Left)       focusIdx = 0;
        else if (dir == LayoutKey::Right) focusIdx = 1;
        else if (dir == LayoutKey::Up) {
            if (horizontal) { focusZone = FZ_FILES; if (selected < 0) selected = 0; EnsureVisible(selected); }
            else { focusZone = FZ_BMBTN; focusIdx = 0; }
        }
        break;
    default: break;
    }
    if (focusZone == FZ_BOOKMARKS) EnsureBookmarkVisible(selBm);
}

// Enter / OK: activa el elemento enfocado (abre carpeta, importa archivo,
// pulsa el boton). NO hace falta doble click: OK sobre un archivo lo abre.
void FileBrowser::ActivateFocus() {
    switch (focusZone) {
    case FZ_TOP:
        if (focusIdx == 0) Back();
        else if (focusIdx == 1) Forward();
        else if (focusIdx == 2) Up();
        else if (focusIdx == 3) Update();
        else if (focusIdx == 5) BeginFolder();
        else { gridView = !gridView; PosY = 0; }
        break;
    case FZ_BOOKMARKS:
        if (selBm >= 0 && selBm < (int)bookmarks.size()) Navigate(bookmarks[selBm].path, true);
        break;
    case FZ_BMBTN:
        if (focusIdx == 0) AddBookmark(currentPath); else RemoveBookmark();
        break;
    case FZ_BOTTOM:
        if (focusIdx == 0) Close(); else Accept();
        break;
    case FZ_FILES:
    default:
        if (selected >= 0 && selected < (int)entries.size()) {
            if (entries[selected].isDir) OpenEntry(selected); // OK en carpeta: entra
            else Accept();                                    // OK en archivo: lo abre
        }
        break;
    }
}

bool FileBrowser::KeyZoom(int key, bool repeat) {
    if (!gridView || (key != LayoutKey::Up && key != LayoutKey::Down)) return false;
    const float factor = repeat ? 1.025f : 1.15f;
    ZoomGrid(key == LayoutKey::Up ? factor : 1.0f / factor, fileX + fileW / 2, fileY + fileH / 2);
    return true;
}

bool FileBrowser::KeyRepeat(int key) {
#ifdef W3D_SYMBIAN
    extern bool W3dSymbianZeroHeld();
    return W3dSymbianZeroHeld() && !g_activeTextField && KeyZoom(key, true);
#else
    (void)key;
    return false;
#endif
}

bool FileBrowser::Key(int key) {
    if (confirming) {
        if (key == LayoutKey::Cancel) ConfirmEntry(false);
        else if (key == LayoutKey::Enter || key == LayoutKey::Accept) ConfirmEntry(true);
        return true;
    }
    if (EditingEntry()) {
        if (key == LayoutKey::Cancel) FinishEntryName(false);
        else if (key == LayoutKey::Enter || key == LayoutKey::Accept) FinishEntryName(true);
        return true;
    }
#ifdef W3D_SYMBIAN
    extern bool W3dSymbianZeroHeld();
    if (W3dSymbianZeroHeld() && !g_activeTextField && KeyZoom(key)) return true;
#endif
    if (key == LayoutKey::Up || key == LayoutKey::Down ||
        key == LayoutKey::Left || key == LayoutKey::Right) { MoveFocus(key); return true; }
    if (key == LayoutKey::Enter)  { ActivateFocus(); return true; }
    if (key == LayoutKey::Cancel) { Close(); return true; }   // soft IZQ (Symbian)
    if (key == LayoutKey::Accept) { Accept(); return true; }  // soft DER = Import/abrir
    return true;
}

// Enter en la barra del nombre = guardar; Esc = cerrar el explorador
bool FileBrowser::KeyInText(bool enter) {
    if (g_activeTextField == &entryName && EditingEntry()) {
        FinishEntryName(enter);
        return true;
    }
    if (g_activeTextField == &pathField) {
        if (enter) {
            const std::string path = w3dFileSystem::IsAbsolutePath(pathField.text) ?
                pathField.text : w3dFileSystem::JoinPath(currentPath, pathField.text);
            std::vector<w3dFileSystem::DirEntry> test;
            if (pathField.text.empty() || !w3dFileSystem::ListDir(path, test)) {
                Notify(T("Folder not found"), true);
                pathField.SelectAll();
                return true;
            }
            if (path != currentPath) Navigate(path);
        }
        g_activeTextField = NULL;
        pathField.SetText(DisplayPath());
        return true;
    }
    if (!withName || g_activeTextField != &fileName) return false;
    if (enter) Accept(); else Close();
    return true;
}

void FileBrowser::Close() {
    if (OpenMenu == gFBContext && gFBContext) gFBContext->Close();
    if (MenuTextOpen() && (g_activeTextField == &fileName || g_activeTextField == &pathField || g_activeTextField == &entryName)) OpenMenu->Close();
    FBFreeThumbs(); // cerrar el explorador libera TODAS las miniaturas
    if (PopUpActive == this) { PopUpActive = NULL; delete this; }
}

// ============================================================================
#ifdef W3D_SYMBIAN
const char* const kUseCurrentFolder = "Use this folder";     // pantalla angosta (240px). En INGLES: es la clave de T()
#else
const char* const kUseCurrentFolder = "Use current folder";
#endif

void OpenFolderBrowser(const std::string& title, const std::string& actionLabel, void (*accept)(const std::string&)) {
    if (PopUpActive) PopUpActive->Close();
    FileBrowser* fb = new FileBrowser(title, actionLabel, "", accept);
    fb->foldersOnly = true;
    PopUpActive = fb;
    fb->Open(StartFolder());
}

void OpenFileBrowser(const std::string& title, const std::string& actionLabel,
                      const std::string& filter, void (*accept)(const std::string&),
                      bool save, const std::string& folder) {
#ifdef __EMSCRIPTEN__
    // NAVEGADOR: el explorador del editor mostraria el disco virtual en memoria, que no le sirve a nadie. Abrir usa
    // el selector de archivos del navegador; guardar escribe en /descargas y cada punto de escritura lo descarga.
    if (save) {
        if (PopUpActive) PopUpActive->Close();
        accept(W3dWebFolderDownloads());
        return;
    }
    if (W3dWebOpenFile(title, filter, accept)) { if (PopUpActive) PopUpActive->Close(); return; }
#endif
    if (PopUpActive) PopUpActive->Close();
    FileBrowser* fb = new FileBrowser(title, actionLabel, filter, accept);
    fb->modeSave    = save;
    PopUpActive = fb;
    fb->Open((!folder.empty() && w3dFileSystem::IsDir(folder)) ? folder : StartFolder());
}

void OpenFileBrowserSaveAs(const std::string& title, const std::string& actionLabel, const std::string& ext,
                                 const std::string& name, const std::string& folder, void (*accept)(const std::string&)) {
#ifdef __EMSCRIPTEN__
    // (el navegador: se guarda en /descargas con ese nombre y cada punto de escritura lo descarga)
    if (PopUpActive) PopUpActive->Close();
    accept(w3dFileSystem::JoinPath(W3dWebFolderDownloads(), name + ext));
    return;
#endif
    if (PopUpActive) PopUpActive->Close();
    FileBrowser* fb = new FileBrowser(title, actionLabel, ext, accept);
    fb->modeSave    = true;
    fb->withName = true;
    fb->extName  = ext;
    fb->fileName.SetText(name);
    PopUpActive = fb;
    fb->Open((!folder.empty() && w3dFileSystem::IsDir(folder)) ? folder : StartFolder());
#ifndef W3D_SYMBIAN
    TextFieldFocus(&fb->fileName);   // (listo para tipear: el nombre entero seleccionado)
    fb->fileName.SelectAll();
#endif
}

void OpenFileBrowserProject(const std::string& title, const std::string& actionLabel, int view, const std::string& ext,
                              const std::string& name, const std::string& folder, void (*accept)(const std::string&)) {
    // (tambien en el navegador: lo que se recorre es el proyecto, no el disco)
    if (PopUpActive) PopUpActive->Close();
    FileBrowser* fb = new FileBrowser(title, actionLabel, std::string(), accept);
    fb->projectView = view;
    fb->modeSave = true;
    fb->withName = true;
    fb->extName  = ext;
    fb->fileName.SetText(name);
    // UN acceso: la raiz del proyecto (los del disco no van aca)
    fb->bookmarks.clear();
    w3dFileSystem::Bookmark b; b.name = ProjectNameUrl(); b.path = std::string(); b.user = false;
    fb->bookmarks.push_back(b);
    PopUpActive = fb;
    fb->history.clear(); fb->histPos = -1;
    fb->Navigate(W3dFolderNormalize(folder), true);
#ifndef W3D_SYMBIAN
    TextFieldFocus(&fb->fileName);
    fb->fileName.SelectAll();
#endif
}

void OpenFileBrowserLib(const std::string& title, const std::string& actionLabel, const std::string& lib,
                              void (*accept)(const std::string&)) {
    if (PopUpActive) PopUpActive->Close();
    FileBrowser* fb = new FileBrowser(title, actionLabel, std::string(), accept);
    fb->libBrowse   = lib;
    fb->modeSave    = true;   // (aceptar sin nada elegido = la carpeta actual: la escena entera o el objeto con hijos)
    fb->bookmarks.clear();
    w3dFileSystem::Bookmark b; b.name = lib + ".w3d"; b.path = std::string(); b.user = false;
    fb->bookmarks.push_back(b);
    PopUpActive = fb;
    fb->history.clear(); fb->histPos = -1;
    fb->Navigate(std::string(), true);
}

// ============================================================================
//  carpeta elegida -> ruta de salida (ver el comentario del .h). UNICO lugar
//  donde se pega carpeta + nombre + extension: antes cada caller lo hacia a mano
//  (uno le pegaba ".w3d" a la CARPETA -> "/ruta/Documentos.w3d", otro
//  concatenaba con "/" a pelo -> "//nombre.w3dui").
// ============================================================================
// limpia el nombre tipeado: solo el ultimo tramo (por si viniera "carpeta/archivo")
// y sin espacios al borde. Vacio -> "sin_titulo" (nunca un archivo ".w3d" pelado).
static std::string CleanName(const std::string& name) {
    std::string base = name;
    size_t s = base.find_last_of("/\\");
    if (s != std::string::npos) base = base.substr(s + 1);
    size_t a = base.find_first_not_of(" \t");
    size_t b = base.find_last_not_of(" \t");
    base = (a == std::string::npos) ? std::string() : base.substr(a, b - a + 1);
    if (base.empty()) base = "untitled";
    return base;
}

std::string W3dFolderBaseOutput() {
    // con un proyecto abierto, "al lado del proyecto" es lo que espera el usuario
    // (tipear "renders" guarda en <carpeta del .w3d>/renders, no en el CWD del editor)
    if (!w3dPath.empty()) return w3dFileSystem::AbsoluteDiskPath(w3dFileSystem::ParentPath(w3dPath));
    return w3dFileSystem::GetDefaultOutputDir();
}

std::string W3dOutputFolderFromPicker(const std::string& folder) {
    return w3dPath.empty() ? folder : w3dFileSystem::RelativeDiskPath(folder, W3dFolderBaseOutput());
}

std::string W3dPathInFolder(const std::string& folder, const std::string& name,
                             const std::string& ext) {
    std::string dir = folder;
    // sin carpeta -> la de salida por defecto (nunca una ruta relativa rota)
    if (dir.empty()) dir = w3dFileSystem::GetDefaultOutputDir();
    // carpeta RELATIVA tipeada a mano ("renders", "../salida"): se resuelve contra la
    // carpeta del PROYECTO abierto (o la de salida por defecto si no hay ninguno). Antes
    // colgaba del CWD del editor y el archivo aparecia dentro del arbol de Whisk3D.
    else if (!w3dFileSystem::IsAbsolutePath(dir)) dir = w3dFileSystem::JoinPath(W3dFolderBaseOutput(), dir);
    // JoinPath normaliza: nunca quedan barras duplicadas ni "./"
    std::string path = w3dFileSystem::JoinPath(dir, CleanName(name));
    if (!ext.empty() && !FinishesIn(path, ext.c_str())) path += ext;
    return path;
}

std::string W3dOutputPath(const std::string& picked, const std::string& name,
                            const std::string& ext) {
    // vacio o CARPETA (existente, o terminada en barra): carpeta + nombre + ext
    bool isFolder = picked.empty() || w3dFileSystem::IsDir(picked) ||
                     picked[picked.size() - 1] == '/' || picked[picked.size() - 1] == '\\';
    if (isFolder) return W3dPathInFolder(picked, name, ext);
    // ARCHIVO existente elegido a mano: se respeta (sobrescribir), forzando la extension
    std::string path = picked;
    // ... pero si vino RELATIVO (tipeado, no del explorador) se resuelve igual que una carpeta
    // relativa: contra el proyecto abierto, nunca contra el CWD del editor
    if (!w3dFileSystem::IsAbsolutePath(path)) path = w3dFileSystem::JoinPath(W3dFolderBaseOutput(), path);
    if (!ext.empty() && !FinishesIn(path, ext.c_str())) path += ext;
    return path;
}
