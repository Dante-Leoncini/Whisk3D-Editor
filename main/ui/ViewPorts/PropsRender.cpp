#include "ViewPorts/TextureSourceMenu.h"
#include "Properties.h"
#include "PropertiesInternal.h"

#include "app/W3dWindowsTitleBar.h"
#include "edit/MeshEdit.h"
#include "graphics/w3dTexture.h"
#include "importers/export_gltf.h"
#include "importers/import_obj.h"
#include "importers/stl.h"
#include "io/ProjectMeshes.h"
#include "io/StripMedia.h"
#include "io/W3dContainer.h"
#include "io/W3dFfmpegWindows.h"
#include "io/W3dWeb.h"
#include "objects/MeshResource.h"
#include "objects/PostProcessObj.h"
#include "objects/Sound.h"
#include "PopUp/ColorPicker.h"
#include "PopUp/ConfirmPopup.h"
#include "PopUp/FileBrowser.h"
#include "PopUp/ProgressPopup.h"
#include "render/Denoiser.h"
#include "render/MotionVectors.h"
#include "render/PostProcess.h"
#include "render/RayTracer.h"
#include "render/RTGpu.h"
#include "Undo.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/TextureModifiersPanel.h"
#include "ViewPorts/ViewPort3D.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "variables.h"
#include "W3dLang.h"
#include "w3dFilesystem.h"
#include "w3dlog.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <map>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif


struct PSXSettings {
    float snap;
    bool dithering, affineTextures, textureCorrection;
    PSXSettings() : snap(g_render.psxSnap), dithering(g_render.psxDithering),
                    affineTextures(g_render.psxAffineTextures), textureCorrection(g_render.psxTextureCorrection) {}
};
static void SwapPSXSettings(void* saved) {
    PSXSettings& previous = *static_cast<PSXSettings*>(saved);
    std::swap(previous.snap, g_render.psxSnap);
    std::swap(previous.dithering, g_render.psxDithering);
    std::swap(previous.affineTextures, g_render.psxAffineTextures);
    std::swap(previous.textureCorrection, g_render.psxTextureCorrection);
    g_redraw = true;
}
static void FreePSXSettings(void* saved) { delete static_cast<PSXSettings*>(saved); }
static void BeforePSXChange(PropertieBase*) {
    UndoExternal command;
    command.apply = SwapPSXSettings;
    command.free = FreePSXSettings;
    UndoPushExternal(command, new PSXSettings());
}

static void ActionBackgroundMode();
static void ActionMainBackground();
static void ActionBackgroundRot();
void PropsShadowsBuild(Properties* p);
// LA LUZ DEL FONDO en % para su fila (g_renderLightBackground va de 0 a 2)
static float gLightBackgroundPct = 100.0f;
static void ActionLightBackground() {
    g_renderLightBackground = gLightBackgroundPct < 0.0f ? 0.0f : gLightBackgroundPct * 0.01f;
    RTInvalidate();
    g_redraw = true;
}

// MIPMAPPING del PROYECTO (tarjeta Render): pisa el global SOLO en esta sesion y se
// guarda en la cabecera del .w3d (`mipmaps: false` cuando esta apagado).
static bool g_renderMipmaps = true;
// TEXTURAS DE 16 BITS del proyecto (tarjeta Render): se guarda en el .w3d ("texturas16") y vale desde la proxima carga
static bool g_renderTex16 = false;
static void ActionTex16Project(){
    w3dEngine::SetTextures16Always(g_renderTex16);
    Notify(T("Reload the project to upload the textures again"), false);
    g_redraw = true;
}
// MALLAS SOLO EN GPU del proyecto (tarjeta Render): se guarda en el .w3d ("mallasSoloGPU") y vale en el acto (las que
// solo dibujan rutinas sueltan su RAM en la proxima corrida; apagarla las devuelve a RAM). Ver objects/MeshResource.h
static bool g_renderMeshesOnlyGPU = false;
static void ActionMeshesOnlyGPU(){
    W3dMeshesOnlyGPUActivate(g_renderMeshesOnlyGPU);
    g_redraw = true;
}
static void ActionMipmapsProject(){
    w3dEngine::SetMipmapsGlobal(g_renderMipmaps);
    if (g_renderMipmaps)
        Notify(T("Reload the project to generate mipmaps"), false);
    g_redraw = true;
}

// solo el nombre de archivo de una ruta (sin carpetas)
static std::string OnlyName(const std::string& p){
    size_t s = p.find_last_of("/\\");
    return (s == std::string::npos) ? p : p.substr(s + 1);
}
// une el campo Path (carpeta) + el campo File name en una ruta completa. Path vacio -> carpeta
// de salida por defecto (Android: Descargas); Path RELATIVO -> contra la carpeta del proyecto.
// NO duplica logica: delega en W3dPathInFolder (FileBrowser), la unica que pega carpeta+nombre
// en todo el editor (antes esta funcion era una segunda implementacion y export/render se
// quedaban afuera de los arreglos que se le hacian a la otra).
std::string W3dOutputPathFields(const std::string& dir, const std::string& name, const char* defaultName){
    std::string nm = OnlyName(name);
    // nombre vacio (o solo espacios) -> el default del flujo ("model.obj" / "render.png")
    if (nm.find_first_not_of(" \t") == std::string::npos) nm = defaultName ? defaultName : "";
    return W3dPathInFolder(dir, nm, "");   // sin ext: el nombre ya la trae
}

// ---------- EXPORT (dropdown de formato: OBJ / FBX / glTF / GLB / STL + Path + File name) ----------
// Formato: 0=OBJ 1=FBX 2=glTF 3=GLB 4=STL. OBJ y STL solo malla (avisan que pierden rig/animaciones); glTF/GLB
// llevan el rig y sus clips SIN hornear el skinning (import_gltf es su inverso). FBX (binario) todavia no exporta.
// STL = solo los triangulos (sin UV, color ni materiales): para imprimir en 3D o pasar a un programa de CAD.
static const char* ExtOfFormat(int f){ return (f==0)?".obj":(f==1)?".fbx":(f==2)?".gltf":(f==3)?".glb":(f==5||f==6)?".vrm":".stl"; }
static const char* FormatName(int f){ return (f==0)?"Wavefront .obj":(f==1)?"FBX":(f==2)?"glTF":(f==3)?"GLB":(f==5)?"VRM 0.x":(f==6)?"VRM 1.0":"STL"; }

// cambia la extension del File name al formato elegido (respeta el nombre base)
static void UpdateExtensionExport(){
    if (!PropsActive || !PropsActive->propExportName) return;
    std::string name = PropsActive->propExportName->field.text;
    size_t dot = name.find_last_of('.');
    std::string base = (dot == std::string::npos) ? name : name.substr(0, dot);
    if (base.empty()) base = "model";
    PropsActive->propExportName->field.SetText(base + ExtOfFormat(PropsActive->exportFormat));
}

// true si el modelo a exportar tiene rig (skinArmature) o vertex groups -> el OBJ los perderia (aviso).
static bool ExportMeshLosesRig(Object* o, bool selOnly){
    if (!o) return false;
    for (size_t i = 0; i < o->Childrens.size(); i++) { Object* c = o->Childrens[i];
        if (c->getType() == ObjectType::mesh && (!selOnly || c->select)) { Mesh* m = (Mesh*)c;
            if (m->skinArmature || !m->vertexGroups.empty()) return true; }
        if (ExportMeshLosesRig(c, selOnly)) return true; }
    return false;
}

// ConfirmPopup::onYes no lleva argumentos -> se guarda la ruta pendiente en un estatico.
static std::string g_pendingExportPath;
static void DoExportCurrent(){
    if (!PropsActive) return;
    std::string path = g_pendingExportPath;
    int f = PropsActive->exportFormat;
    if (f == 1) { Notify(T("FBX export: not available yet"), true); return; } // el exportador FBX binario todavia no esta
    bool ok = false;
    if (f == 0) {
        ok = ExportOBJ(path, PropsActive->exportSelectedOnly, PropsActive->exportApplyModifiers, PropsActive->exportApplyTransforms);
        if (ok) Notify(T("OBJ saved successfully!"), false); else Notify(T("Error: could not save the OBJ"), true);
        if (ok) {   // navegador: bajan el .obj y el .mtl (las texturas ya bajaron desde ExportOBJ)
            const size_t sl = path.find_last_of("/\\");
            W3dDownloadIfWeb(path);
            W3dDownloadIfWeb((sl == std::string::npos ? std::string() : path.substr(0, sl + 1)) + ExtractBaseName(path) + ".mtl");
        }
    } else if (f == 4) {
        ok = ExportSTL(path, PropsActive->exportSelectedOnly, PropsActive->exportApplyModifiers, PropsActive->exportApplyTransforms);
        // ExportSTL ya tira su propia notificacion + autodescarga en web
    } else if (f == 5 || f == 6) {
        ok = (f == 6) ? ExportVRM1(path, PropsActive->exportSelectedOnly) : ExportVRM(path, PropsActive->exportSelectedOnly);   // avisan por su cuenta
    } else {
        ok = ExportGLTF(path, PropsActive->exportSelectedOnly, f == 3, PropsActive->exportCompress); // f==2 glTF (texto), f==3 GLB (binario)
        // ExportGLTF ya tira su propia notificacion + autodescarga en web
    }
    (void)ok;
}
// boton "Export": arma Path + File name segun formato. OBJ avisa la perdida del rig; sino pide sobrescritura.
static void ActionExport(){
    if (!PropsActive || !PropsActive->propExportName) return;
    int f = PropsActive->exportFormat;
    std::string dir  = PropsActive->propExportPath ? PropsActive->propExportPath->field.text : std::string();
    std::string name = PropsActive->propExportName->field.text;
    std::string defaultValue = std::string("model") + ExtOfFormat(f);
#ifdef W3D_SYMBIAN
    if (w3dPath.empty() && (dir.empty() || dir == ".")) dir = "E:/whisk3d/models/";
#endif
    const std::string full = W3dOutputPathFields(dir, name, defaultValue.c_str());
    g_pendingExportPath = full;
    // OBJ con rig: un SOLO cartel que avisa la perdida (y que se sobrescribe si existe) -> Continuar = exportar.
    if (f == 0 && ExportMeshLosesRig(SceneCollection, PropsActive->exportSelectedOnly)) {
        if (!confirmPopup) confirmPopup = new ConfirmPopup();
        confirmPopup->Open(T("OBJ does not store the skeleton or animations: only the mesh will be exported (vertex groups, armature and clips will be lost). It will overwrite the file if it already exists. Continue?"), DoExportCurrent);
        return;
    }
    if (f == 4 && ExportMeshLosesRig(SceneCollection, PropsActive->exportSelectedOnly)) {
        if (!confirmPopup) confirmPopup = new ConfirmPopup();
        confirmPopup->Open(T("STL only stores the triangles: the skeleton, animations, UVs and materials will be lost. It will overwrite the file if it already exists. Continue?"), DoExportCurrent);
        return;
    }
#ifndef W3D_SYMBIAN
    if (w3dFileSystem::FileExists(full)) {
        if (!confirmPopup) confirmPopup = new ConfirmPopup();
        confirmPopup->Open(std::string(T("The file \"")) + OnlyName(full) + T("\" already exists. Do you want to replace it?"), DoExportCurrent);
        return;
    }
#endif
    DoExportCurrent();
}
// dropdown de formato: elige OBJ/FBX/glTF/GLB/STL y ajusta la extension del File name.
static PopupMenu* MenuExportFormat = NULL;
static void ActionExportPickedFormat(int id){
    if (!PropsActive) return;
    if (id >= 0 && id <= 6) { PropsActive->exportFormat = id; UpdateExtensionExport(); PropsActive->SyncExportFormat(); }
    PropsLayoutDirty(); g_redraw = true;
}
static void ActionMenuExportFormat(){
    if (!PropsActive || !PropsActive->propExportFormat) return;
    if (!MenuExportFormat) { MenuExportFormat = new PopupMenu(); MenuExportFormat->action = ActionExportPickedFormat; }
    MenuExportFormat->Clear();
    MenuExportFormat->Add("Wavefront .obj", 0, IconType::mesh);
    MenuExportFormat->Add("FBX", 1, IconType::armature);
    MenuExportFormat->Add("glTF", 2, IconType::mesh);
    MenuExportFormat->Add("GLB", 3, IconType::mesh);
    MenuExportFormat->Add("STL", 4, IconType::mesh);
    MenuExportFormat->Add("VRM 0.x", 5, IconType::armature);
    MenuExportFormat->Add("VRM 1.0", 6, IconType::armature);
    PropsOpenMenuUnderButton(MenuExportFormat, PropsActive->propExportFormat->button);
}
// el explorador (modo guardar) devolvio una CARPETA: se pone en el campo Path (el nombre no se toca).
static void ExportPickedFolder(const std::string& picked){
    if (!PropsActive || !PropsActive->propExportPath) return;
    // si el usuario eligio un archivo de modelo existente -> separar carpeta y nombre.
    // Se pregunta al disco (IsDir) en vez de mirar si hay un punto: una carpeta con
    // punto en el nombre ("v1.2") se tomaba como archivo.
    bool isFile = !picked.empty() && !w3dFileSystem::IsDir(picked);
    if (isFile) {
        PropsActive->propExportPath->field.SetText(W3dOutputFolderFromPicker(w3dFileSystem::ParentPath(picked)));
        if (PropsActive->propExportName) PropsActive->propExportName->field.SetText(OnlyName(picked));
    } else {
        PropsActive->propExportPath->field.SetText(W3dOutputFolderFromPicker(picked));
    }
}
// boton de la carpeta: abre el explorador para elegir la carpeta de salida
static void ActionBrowseExport(){
    OpenFileBrowser(T("Export to..."), T("Use this file"), ".obj .gltf .glb .fbx .stl", ExportPickedFolder, true);
}

// ---------- RENDER (Path + File name + confirmacion) ----------
// base del render = Path/FileName-sin-extension (seteada por ActionRenderImage); RenderFileNamePNG
// le agrega "[_tag]_0001.png". El _0001 es CurrentFrame (para secuencias mas adelante).
static std::string g_pendingRenderBase;
static std::string RenderFolder() {
    if (!g_render.folder.empty()) return g_render.folder;
    if (!w3dPath.empty()) return ".";
#ifdef W3D_SYMBIAN
    return "E:/whisk3d/render/";
#else
    return w3dFileSystem::GetDefaultOutputDir();
#endif
}
// El texto en edicion se aplica al confirmar. Los otros paneles muestran el destino confirmado.
void RenderRowsFormat(Properties* P);
void SyncFieldsRender(Properties* P){
    if (!P) return;
    if (P->renderSeenGen != g_renderGen) { P->renderSeenGen = g_renderGen; RenderRowsFormat(P); }
    if (P->propRenderPath && g_activeTextField != &P->propRenderPath->field && P->propRenderPath->field.text != RenderFolder())
        P->propRenderPath->field.SetText(RenderFolder());
    if (P->propRenderOutput && g_activeTextField != &P->propRenderOutput->field && P->propRenderOutput->field.text != g_render.name)
        P->propRenderOutput->field.SetText(g_render.name);
}

struct RenderDestinationUndo {
    std::string folder, name;
    int format;
    bool alpha, changeFolder, changeName, changeFormat, changeAlpha;
};

static void SwapRenderDestination(void* data) {
    RenderDestinationUndo& saved = *static_cast<RenderDestinationUndo*>(data);
    if (saved.changeFolder) saved.folder.swap(g_render.folder);
    if (saved.changeName) saved.name.swap(g_render.name);
    if (saved.changeFormat) std::swap(saved.format, g_render.format);
    if (saved.changeAlpha) std::swap(saved.alpha, g_render.finalAlpha);
    if (saved.changeFormat || saved.changeAlpha) RenderRowsFormat(PropsActive);
    g_redraw = true;
}

static void FreeRenderDestination(void* data) { delete static_cast<RenderDestinationUndo*>(data); }

static void SetRenderDestination(const std::string& folder, const std::string& name, int format, bool alpha) {
    const RenderDestinationUndo change = { folder, name, format, alpha, folder != g_render.folder,
        name != g_render.name, format != g_render.format, alpha != g_render.finalAlpha };
    if (!change.changeFolder && !change.changeName && !change.changeFormat && !change.changeAlpha) return;
    RenderDestinationUndo* saved = new RenderDestinationUndo(change);
    SwapRenderDestination(saved);
    UndoExternal command;
    command.apply = SwapRenderDestination;
    command.free = FreeRenderDestination;
    UndoPushExternal(command, saved);
}

void PropsSetRenderOutputText(bool folder, const std::string& value) {
    SetRenderDestination(folder ? value : g_render.folder, folder ? g_render.name : value,
                         g_render.format, g_render.finalAlpha);
}
// los VIDEOS segun la plataforma: en la PC, el ffmpeg de la maquina; en Android, el codificador del telefono; en la
// web, el del navegador (WebCodecs)
#if defined(__EMSCRIPTEN__)
#define W3D_VIDEO_WEB 1       // el codificador H.264 del navegador (io/W3dWebVideo.h) + el contenedor W3dMp4 + el AAC propio
#elif (defined(__linux__) && !defined(__ANDROID__)) || defined(_WIN32) || defined(__APPLE__)
#define W3D_VIDEO_FFMPEG 1
#elif defined(__ANDROID__)
#define W3D_VIDEO_ANDROID 1
#elif defined(W3D_SYMBIAN)
#define W3D_VIDEO_SYMBIAN 1   // el codificador del telefono (DevVideoRecord: H.264 o MPEG-4) + el contenedor W3dMp4
#endif
// The first four IDs are stored in existing .w3d projects.
enum { RenderPng, RenderJpg, RenderMkv, RenderMp4, RenderMov, RenderWebm, RenderFormatCount };
static const char* const kRenderFormats[RenderFormatCount] = {
    "PNG", "JPG", "MKV", "MP4", "MOV (ProRes 4444)", "WebM (VP9)"
};
static const char* const kRenderExtensions[RenderFormatCount] = {
    ".png", ".jpg", ".mkv", ".mp4", ".mov", ".webm"
};
static bool g_renderSequenceVideo = false;
static bool IsAlphaVideoFormat(int f) { return f == RenderMov || f == RenderWebm; }
static int RenderFormat() {
    const int f = g_render.format;
#if defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN) || defined(W3D_VIDEO_WEB)
    if (f == RenderMkv) return RenderMp4;
#endif
    return (f >= 0 && f < RenderFormatCount) ? f : RenderPng;
}
static int RenderQuality() {
    int q = (int)(g_render.quality + 0.5f);
    return q < 1 ? 1 : (q > 100 ? 100 : q);
}
// EL VIDEO: el codec que esta maquina sabe hacer (0 H.264, 1 MPEG-4) y el bitrate de la tarjeta
static bool VideoCodecOffered(int c);
static int VideoCodec() {
    const int c = g_render.videoCodec == 1 ? 1 : 0;
    if (VideoCodecOffered(c)) return c;
    return VideoCodecOffered(1 - c) ? 1 - c : c;
}
static int PickedVideoKbps() { int k = (int)(g_render.videoKbps + 0.5f); return k < 64 ? 64 : (k > 100000 ? 100000 : k); }
static const char* const kVideoCodecs[] = { "H.264", "MPEG-4" };
// UN VIDEO es solo la composicion final (con el postprocesado si esta tildado): sin pases. Los pases son de las
// secuencias de imagenes (PNG / JPG)
static bool RenderIsVideo() { return RenderFormat() >= RenderMkv; }
static bool RenderWithFinal() { return RenderIsVideo() || g_render.final; }
static bool RenderPassZ()   { return !RenderIsVideo() && g_render.zbuffer; }
static bool RenderPassN()   { return !RenderIsVideo() && g_render.normal; }
static bool RenderPassA()   { return !RenderIsVideo() && g_render.alpha; }
static bool RenderPassVec() { return !RenderIsVideo() && g_render.vectors; }
static bool RenderAllowsFinalAlpha() {
#ifdef W3D_SYMBIAN
    return false;
#else
    const int format = RenderFormat();
    return (g_render.final && format == RenderPng) || IsAlphaVideoFormat(format);
#endif
}
bool W3dRenderFinalWithAlpha() {
    return g_render.finalAlpha && RenderAllowsFinalAlpha();
}

bool W3dRenderCleanVideoAlpha() {
    return IsAlphaVideoFormat(RenderFormat()) && W3dRenderFinalWithAlpha() && !g_rt.on;
}

static std::string RenderFileNamePNG(const char* tag){
    std::string base = g_pendingRenderBase;
    if (base.empty()) base = "render";
    if (tag && tag[0]) { base += "_"; base += tag; }
    const int fmt = RenderFormat();
    if (g_renderSequenceVideo && RenderIsVideo()) return base + kRenderExtensions[fmt];
    int frame = 0;
#ifndef W3D_SYMBIAN
    extern int CurrentFrame; // frame de animacion actual (Animation.cpp; en N95 no se linkea todavia)
    frame = CurrentFrame;
#endif
    char suf[24];
    snprintf(suf, sizeof(suf), "_%04d.%s", frame, fmt == RenderJpg ? "jpg" : "png");
    base += suf;
    return base;
}

static std::string g_renderAudioTmp;   // el audio de la escena ya renderizado (WAV) que va adentro del video
// ===== LOS VIDEOS: en la PC, ffmpeg recibe los cuadros crudos (RGBA) por un pipe; en Android, el codificador del
// telefono (W3dVideo.java); en Symbian, el del telefono por DevVideoRecord; en la web, el del navegador (WebCodecs).
// Sin ninguno (las consolas): PNG y JPG =====
#ifdef W3D_VIDEO_FFMPEG
#ifndef _WIN32
#include <signal.h>
#endif
struct FfmpegPipe {
    FILE* file;
#ifdef _WIN32
    void* process;
#endif
    bool Open(const std::string& args, bool write = false) {
#ifdef _WIN32
        file = W3dFfmpegOpenWindows(args, write, process);
#else
        file = popen(("ffmpeg " + args + " 2>/dev/null").c_str(), write ? "w" : "r");
#endif
        return file != NULL;
    }
    int Close() {
#ifdef _WIN32
        return W3dFfmpegCloseWindows(file, process);
#else
        return pclose(file);
#endif
    }
};
struct W3dVideoOutput { FfmpegPipe pipe; int w, h; bool ok; };
static std::string Quotes(const std::string& r);
static std::string AudioArgsFfmpeg(int f, bool mp4);
static int AudioFormat();
static int AudioKbps();
static std::map<std::string, W3dVideoOutput> g_videos;   // pase -> su ffmpeg abierto
// lo que sabe hacer el ffmpeg de la maquina: -1 = no se pregunto; 0 = no hay; 1 = hay; 2 = hay y trae H.264. Sus
// codificadores quedan en g_ffmpegCod (los de audio: libmp3lame, aac, libopus, flac...)
static std::set<std::string> g_ffmpegCod;
static int FfmpegState() {
    static int state = -1;
    if (state >= 0) return state;
    state = 0;
    FfmpegPipe pipe;
    if (!pipe.Open("-hide_banner -encoders")) return state;
    char line[512];
    bool any = false;
    while (fgets(line, sizeof(line), pipe.file)) {
        any = true;
        char marks[32], name[128];   // " V....D libx264   libx264 H.264 ..."
        if (sscanf(line, " %31s %127s", marks, name) == 2 && strlen(marks) == 6) g_ffmpegCod.insert(name);
    }
    const int end = pipe.Close();
    if (any && end == 0) state = g_ffmpegCod.count("libx264") ? 2 : 1;
    return state;
}
static bool FfmpegHas(const char* cod) { return FfmpegState() > 0 && g_ffmpegCod.count(cod) > 0; }
// corre ffmpeg con 'args' y espera a que termine; true si salio bien
static bool FfmpegRun(const std::string& args) {
    const std::string cmd = "-hide_banner -loglevel error -y " + args;
    w3dLogf("[render] ffmpeg %s", cmd.c_str());
    FfmpegPipe pipe;
    if (!pipe.Open(cmd)) return false;
    char b[256]; while (fgets(b, sizeof(b), pipe.file)) {}
    return pipe.Close() == 0;
}
static const char* WebmAudioEncoder() {
    if (FfmpegHas("libopus")) return "libopus";
    if (FfmpegHas("libvorbis")) return "libvorbis";
    return NULL;
}

static bool VideoFrame(const char* tag, const unsigned char* rgba, int w, int h) {
    const std::string key = tag ? tag : "";
    std::map<std::string, W3dVideoOutput>::iterator it = g_videos.find(key);
    if (it == g_videos.end()) {
        // el primer cuadro de este pase: arranca su ffmpeg
        extern int AnimFPS;
        const int fps = AnimFPS > 0 ? AnimFPS : 24;   // (los de la animacion activa: los de la tarjeta Render)
        const int format = RenderFormat();
        const bool mov = format == RenderMov;
        const bool webm = format == RenderWebm;
        const bool alpha = W3dRenderFinalWithAlpha();
        char codec[160];
        const int kb = PickedVideoKbps();
        if (mov) {
            snprintf(codec, sizeof(codec), "-c:v prores_ks -profile:v 4444 -pix_fmt %s -alpha_bits %d",
                     alpha ? "yuva444p10le" : "yuv444p10le", alpha ? 16 : 0);
        } else if (webm) {
            snprintf(codec, sizeof(codec),
                     "-c:v libvpx-vp9 -deadline good -cpu-used 4 -row-mt 1 -auto-alt-ref 0 -b:v %dk -pix_fmt %s",
                     kb, alpha ? "yuva420p" : "yuv420p");
        } else if (VideoCodec() == 0) {
            snprintf(codec, sizeof(codec), "-c:v libx264 -preset medium -b:v %dk -maxrate %dk -bufsize %dk -pix_fmt yuv420p",
                     kb, kb * 2, kb * 2);
        } else {
            snprintf(codec, sizeof(codec), "-c:v mpeg4 -b:v %dk -maxrate %dk -bufsize %dk -pix_fmt yuv420p",
                     kb, kb * 2, kb * 2);
        }
        std::string audio;
        if (!g_renderAudioTmp.empty()) {
            audio = " -i " + Quotes(g_renderAudioTmp) + " -map 0:v:0 -map 1:a:0 ";
            if (webm) {
                const char* encoder = WebmAudioEncoder();
                if (!encoder) return false;
                char options[64];
                snprintf(options, sizeof(options), "-c:a %s -b:a %dk", encoder, AudioKbps());
                audio += options;
            } else {
                const int af = AudioFormat();
                audio += AudioArgsFfmpeg(mov && (af == 1 || af == 4) ? 0 : af, format == RenderMp4);
            }
            audio += " -shortest";
        }
        char input[160];
        snprintf(input, sizeof(input), "-hide_banner -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -framerate %d -i pipe:0", w, h, fps);
        const std::string padding = (mov || webm) ? " " : " -vf " + Quotes("pad=ceil(iw/2)*2:ceil(ih/2)*2") + " ";
        const std::string args = std::string(input) + audio + padding + codec
                               + ((mov || format == RenderMp4) ? " -movflags +faststart " : " ")
                               + Quotes(RenderFileNamePNG(tag));
        w3dLogf("[render] video: ffmpeg %s", args.c_str());
        W3dVideoOutput v; v.w = w; v.h = h; v.ok = true;
        if (!v.pipe.Open(args, true)) return false;
        it = g_videos.insert(std::make_pair(key, v)).first;
    }
    W3dVideoOutput& v = it->second;
    if (!v.ok || v.w != w || v.h != h) { v.ok = false; return false; }
#ifndef _WIN32
    void (*prev)(int) = signal(SIGPIPE, SIG_IGN);   // (si ffmpeg se cae, escribir no tiene que tirar el editor)
#endif
    const size_t n = (size_t)w * h * 4;
    if (fwrite(rgba, 1, n, v.pipe.file) != n) v.ok = false;
#ifndef _WIN32
    signal(SIGPIPE, prev);
#endif
    return v.ok;
}
// cierra los videos de la secuencia (ffmpeg termina de escribir); cuenta los que fallaron
static void VideosClose(int& failed) {
#ifndef _WIN32
    void (*prev)(int) = signal(SIGPIPE, SIG_IGN);
#endif
    for (std::map<std::string, W3dVideoOutput>::iterator it = g_videos.begin(); it != g_videos.end(); ++it) {
        const int r = it->second.pipe.Close();
        if (!it->second.ok || r != 0) { failed++; w3dLogfE("[render] el video '%s' fallo (ffmpeg devolvio %d)", it->first.c_str(), r); }
    }
#ifndef _WIN32
    signal(SIGPIPE, prev);
#endif
    g_videos.clear();
}
#endif // W3D_VIDEO_FFMPEG

#if defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN)
// EL CODIFICADOR PROPIO, compartido por los telefonos: en Symbian cuando el del telefono no llega (H.264 o mas de
// 720x576) y en Android cuando el telefono no tiene MediaCodec (Android 2.3: la actividad de platform/android-viejo no
// trae video*). Sin el, Render Animation a MP4 fallaba en el Galaxy Ace
#include "io/W3dH264.h"
#include "io/W3dMp4.h"
#include "io/W3dAac.h"
#include <cstdio>
static int AudioKbps();
static void RenderRange(int& f0, int& f1, int& fps);
// (io/W3dH264.h): H.264 a CUALQUIER resolucion (720p, 1080p, 4K), sin el codificador del telefono. Mas lento, pero
// sale. El sonido, con el AAC propio (io/W3dAac.h)
struct W3dOwnVideo {
    W3dH264Encoder cod; W3dMp4Writer mp4; std::vector<unsigned char> nal; bool failed;
    W3dOwnVideo() : failed(false) {}
};
static W3dOwnVideo* g_ownVideo = NULL;
static bool VideoOwnFrame(const unsigned char* rgba, int w, int h) {
    if (!g_ownVideo) {
        int f0, f1, fps; RenderRange(f0, f1, fps);
        g_ownVideo = new W3dOwnVideo();
#ifdef W3D_SYMBIAN
        const bool streamMp4 = true;
#else
        const bool streamMp4 = false;
#endif
        if (!g_ownVideo->mp4.Open(RenderFileNamePNG(""), W3D_MP4_H264, w & ~1, h & ~1, fps, streamMp4)) {
            w3dLogfE("[video] no se pudo empezar el MP4: %s", g_ownVideo->mp4.error.c_str());
            g_ownVideo->failed = true;
        } else if (!g_ownVideo->cod.Open(w, h, fps, PickedVideoKbps(), fps)) {
            w3dLogfE("[video] no se pudo abrir el codificador H.264 propio");
            g_ownVideo->failed = true;
        }
        w3dLogf("[video] H.264 propio: %dx%d a %d fps, %d kbps", w, h, fps, PickedVideoKbps());
    }
    W3dOwnVideo* v = g_ownVideo;
    if (v->failed) return false;
    if (!v->cod.Frame(rgba, v->nal) || v->nal.empty() || !v->mp4.Frame(&v->nal[0], v->nal.size())) { v->failed = true; return false; }
    return true;
}
static bool OwnVideoClose() {
    W3dOwnVideo* v = g_ownVideo;
    if (!v) return true;
    g_ownVideo = NULL;
    bool ok = !v->failed;
    if (v->mp4.IsOpen()) {
        // el sonido: el WAV del render a AAC (el codificador propio)
        if (!g_renderAudioTmp.empty()) {
            std::vector<unsigned char> wav;
            FILE* f = fopen(g_renderAudioTmp.c_str(), "rb");
            if (f) { unsigned char b[16384]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) wav.insert(wav.end(), b, b + n); fclose(f); }
            W3dAacEncoder aac; int fr = 0, ch = 0;
            if (!wav.empty() && W3dAacFromWav(wav, AudioKbps(), aac, fr, ch))
                v->mp4.AudioAac(aac.asc, aac.data, aac.sizes, fr, ch, AudioKbps(), aac.delay, aac.samples);
            else w3dLogf("[video] el sonido no se pudo codificar: %s", aac.error.c_str());
        }
        w3dLogf("[video] H.264 propio: %d cuadros al MP4", v->mp4.Frames());
        if (!v->mp4.Close()) { w3dLogf("[video] el MP4 no se escribio: %s", v->mp4.error.c_str()); ok = false; }
    }
    delete v;
    return ok;
}
#endif // W3D_VIDEO_ANDROID || W3D_VIDEO_SYMBIAN

#ifdef W3D_VIDEO_ANDROID
// ANDROID: H.264 y AAC con el codificador del TELEFONO (MediaCodec), por JNI a la actividad (Whisk3DActivity.video*,
// W3dVideo.java). Solo MP4 (MediaMuxer no escribe MKV)
#include <jni.h>
#include <SDL2/SDL.h>
static int AudioKbps();
static void RenderRange(int& f0, int& f1, int& fps);
namespace {
struct W3dJni {   // el JNIEnv del hilo de SDL y la actividad, con sus referencias locales liberadas al salir
    JNIEnv* env; jobject act; jclass cls;
    W3dJni() : env((JNIEnv*)SDL_AndroidGetJNIEnv()), act(NULL), cls(NULL) {
        if (env) { act = (jobject)SDL_AndroidGetActivity(); if (act) cls = env->GetObjectClass(act); }
    }
    ~W3dJni() {
        if (!env) return;
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (cls) env->DeleteLocalRef(cls);
        if (act) env->DeleteLocalRef(act);
    }
    jmethodID M(const char* n, const char* f) { jmethodID m = cls ? env->GetMethodID(cls, n, f) : NULL; if (env && env->ExceptionCheck()) { env->ExceptionClear(); m = NULL; } return m; }
    bool Good(jboolean r) { if (env->ExceptionCheck()) { env->ExceptionClear(); return false; } return r != JNI_FALSE; }
};
}
static bool g_openVideoAndroid = false, g_videoAndroidOk = true;
static jbyteArray g_videoAndroidFrame = NULL;   // (referencia global: el mismo arreglo para todos los cuadros)
static int g_videoAndroidBytes = 0;
// el bitrate del video: el de la tarjeta
static int VideoKbps(int, int, int) { return PickedVideoKbps(); }
static bool VideoFrame(const char* tag, const unsigned char* rgba, int w, int h) {
    (void)tag;   // (un video es la composicion final)
    if (g_ownVideo) return VideoOwnFrame(rgba, w, h);
    W3dJni j;
    if (!j.cls) return false;
    if (!g_openVideoAndroid) {
        jmethodID m = j.M("videoOpen", "(Ljava/lang/String;IIII)Z");
        if (!m) {
            // el telefono no tiene codificador de video: Android 2.3 (sin MediaCodec ni MediaMuxer, que son de la 4.1 /
            // 4.3) y su actividad (platform/android-viejo) no trae video*. Va el H.264 propio, con el AAC propio
            w3dLogf("[video] sin el codificador del telefono (MediaCodec): va el propio");
            return VideoOwnFrame(rgba, w, h);
        }
        int f0, f1, fps; RenderRange(f0, f1, fps);
        jstring r = j.env->NewStringUTF(RenderFileNamePNG("").c_str());
        g_videoAndroidOk = j.Good(j.env->CallBooleanMethod(j.act, m, r, (jint)w, (jint)h, (jint)fps, (jint)VideoKbps(w, h, fps)));
        j.env->DeleteLocalRef(r);
        g_openVideoAndroid = true;
    }
    if (!g_videoAndroidOk) return false;
    const int n = w * h * 4;
    if (!g_videoAndroidFrame || g_videoAndroidBytes != n) {
        if (g_videoAndroidFrame) j.env->DeleteGlobalRef(g_videoAndroidFrame);
        jbyteArray loc = j.env->NewByteArray(n);
        g_videoAndroidFrame = loc ? (jbyteArray)j.env->NewGlobalRef(loc) : NULL;
        if (loc) j.env->DeleteLocalRef(loc);
        g_videoAndroidBytes = g_videoAndroidFrame ? n : 0;
        if (!g_videoAndroidFrame) { g_videoAndroidOk = false; return false; }
    }
    j.env->SetByteArrayRegion(g_videoAndroidFrame, 0, n, (const jbyte*)rgba);
    jmethodID m = j.M("videoFrame", "([BII)Z");
    g_videoAndroidOk = m && j.Good(j.env->CallBooleanMethod(j.act, m, g_videoAndroidFrame, (jint)w, (jint)h));
    return g_videoAndroidOk;
}
static void VideosClose(int& failed) {
    if (g_ownVideo && !OwnVideoClose()) failed++;   // (el propio: Android 2.3)
    if (!g_openVideoAndroid) return;
    bool ok = false;
    W3dJni j;
    if (j.cls) {
        jstring wav = j.env->NewStringUTF(g_renderAudioTmp.c_str());
        jmethodID m = j.M("videoClose", "(Ljava/lang/String;I)Z");
        ok = m && j.Good(j.env->CallBooleanMethod(j.act, m, wav, (jint)AudioKbps()));
        j.env->DeleteLocalRef(wav);
        if (g_videoAndroidFrame) { j.env->DeleteGlobalRef(g_videoAndroidFrame); g_videoAndroidFrame = NULL; g_videoAndroidBytes = 0; }
    }
    if (!ok || !g_videoAndroidOk) failed++;
    g_openVideoAndroid = false; g_videoAndroidOk = true;
}
// "Renderizar audio" en AAC: el WAV de la escena al codificador del telefono
static bool AndroidAudioAac(const std::string& wav, const std::string& output) {
    W3dJni j;
    if (!j.cls) return false;
    jstring a = j.env->NewStringUTF(wav.c_str()), b = j.env->NewStringUTF(output.c_str());
    jmethodID m = j.M("audioAac", "(Ljava/lang/String;Ljava/lang/String;I)Z");
    const bool ok = m && j.Good(j.env->CallBooleanMethod(j.act, m, a, b, (jint)AudioKbps()));
    j.env->DeleteLocalRef(a); j.env->DeleteLocalRef(b);
    return ok;
}
#endif // W3D_VIDEO_ANDROID

#ifdef W3D_VIDEO_SYMBIAN
// SYMBIAN: el codificador del telefono (platform/symbian/src/w3dvideoenc.cpp: MPEG-4 hasta 720x576) o el PROPIO
// (io/W3dH264.h: H.264 a cualquier resolucion), y el contenedor (io/W3dMp4.h). El SONIDO: el AAC propio (io/W3dAac.h)
#include <e32def.h>
TBool W3dVideoSymbianHas();
TInt W3dVideoSymbianCodecs();   // 1 = H.264, 2 = MPEG-4 (los que tiene el telefono)
TBool W3dVideoSymbianFrame(const char* path, const unsigned char* rgba, TInt w, TInt h, TInt fps, TInt kbps, TInt codec);
TBool W3dVideoSymbianAudio(const char* wav, TInt frequency, TInt kbps);
TBool W3dAudioSymbianAac(const char* wav, const char* output, TInt frequency, TInt kbps);
TBool W3dVideoSymbianClose();
namespace w3dEngine { int W3dAudioRate(); }
static int AudioKbps();
static void RenderRange(int& f0, int& f1, int& fps);
static bool g_openVideoSymbian = false;
// el bitrate del video: el de la tarjeta
static int VideoKbps(int, int, int) { return PickedVideoKbps(); }
// el telefono codifica MPEG-4 hasta 720x576 (DevVideoRecord); H.264 o algo mas grande, el propio
static bool VideoUsesOwn(int w, int h) {
    return VideoCodec() == 0 || w > 720 || h > 576 || !(W3dVideoSymbianCodecs() & 2);
}
static bool VideoFrame(const char* tag, const unsigned char* rgba, int w, int h) {
    (void)tag;
    if (g_ownVideo || VideoUsesOwn(w, h)) return VideoOwnFrame(rgba, w, h);
    int f0, f1, fps; RenderRange(f0, f1, fps);
    g_openVideoSymbian = true;
    return W3dVideoSymbianFrame(RenderFileNamePNG("").c_str(), rgba, w, h, fps, VideoKbps(w, h, fps), 1) ? true : false;
}
static void VideosClose(int& failed) {
    if (g_ownVideo && !OwnVideoClose()) failed++;
    if (!g_openVideoSymbian) return;
    g_openVideoSymbian = false;
    // el sonido (si "Con sonido" dejo su WAV): a AAC y a la pista del MP4. Si el telefono no puede, el video sale igual
    if (!g_renderAudioTmp.empty() &&
        !W3dVideoSymbianAudio(g_renderAudioTmp.c_str(), w3dEngine::W3dAudioRate(), AudioKbps()))
        Notify(T("The phone could not encode the sound to AAC: the video has no sound"), true);
    if (!W3dVideoSymbianClose()) failed++;
}
#endif

#ifdef W3D_VIDEO_WEB
// LA WEB: H.264 con el codificador del NAVEGADOR (WebCodecs, io/W3dWebVideo.h) y el contenedor propio (io/W3dMp4.h); el
// SONIDO, con el codificador AAC propio (io/W3dAac.h). WebCodecs es asincronico: el render de la animacion a MP4 va de
// a unos cuadros por vuelta del bucle del navegador (W3dWebRenderTick, mas abajo) y aca solo se codifica cada cuadro
#include <emscripten.h>
#include "io/W3dWebVideo.h"
#include "io/W3dMp4.h"
#include "io/W3dAac.h"
static int AudioKbps();
static W3dMp4Writer g_webMp4;                    // el video en curso (los cuadros que ya codifico el navegador)
static bool g_webVidOk = true;
static int g_webVidW = 0, g_webVidH = 0, g_webVidN = 0, g_webVidFps = 24;   // (ancho y alto PARES: los del codificador)
static std::vector<unsigned char> g_webYuv, g_webChunk;
// RGBA (de arriba hacia abajo, w x h) a I420 de W x H (pares: la ultima fila o columna se repite). Rango limitado,
// BT.709 desde 720 lineas y BT.601 abajo (lo que dice la etiqueta del cuadro: W3dWebVideo.cpp)
static void RgbaAI420(const unsigned char* rgba, int w, int h, int W, int H, unsigned char* out) {
    const bool hd = H >= 720;
    const int yr = hd ? 47 : 66, yg = hd ? 157 : 129, yb = hd ? 16 : 25;
    const int ur = hd ? -26 : -38, ug = hd ? -87 : -74, ub = 112;
    const int vr = 112, vg = hd ? -102 : -94, vb = hd ? -10 : -18;
    unsigned char* Y = out;
    unsigned char* U = out + (size_t)W * H;
    unsigned char* V = U + (size_t)(W / 2) * (H / 2);
    for (int y = 0; y < H; y++) {
        const unsigned char* row = rgba + (size_t)(y < h ? y : h - 1) * w * 4;
        unsigned char* dy = Y + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            const unsigned char* p = row + (size_t)(x < w ? x : w - 1) * 4;
            dy[x] = (unsigned char)(((yr * p[0] + yg * p[1] + yb * p[2] + 128) >> 8) + 16);
        }
    }
    for (int y = 0; y < H / 2; y++) {
        const int y0 = 2 * y < h ? 2 * y : h - 1, y1 = 2 * y + 1 < h ? 2 * y + 1 : h - 1;
        const unsigned char* a = rgba + (size_t)y0 * w * 4;
        const unsigned char* b = rgba + (size_t)y1 * w * 4;
        for (int x = 0; x < W / 2; x++) {
            const int x0 = (2 * x < w ? 2 * x : w - 1) * 4, x1 = (2 * x + 1 < w ? 2 * x + 1 : w - 1) * 4;
            const int r = (a[x0] + a[x1] + b[x0] + b[x1] + 2) >> 2;          // (el promedio de los 4)
            const int g = (a[x0 + 1] + a[x1 + 1] + b[x0 + 1] + b[x1 + 1] + 2) >> 2;
            const int bl = (a[x0 + 2] + a[x1 + 2] + b[x0 + 2] + b[x1 + 2] + 2) >> 2;
            int u = ((ur * r + ug * g + ub * bl + 128) >> 8) + 128, v = ((vr * r + vg * g + vb * bl + 128) >> 8) + 128;
            u = u < 0 ? 0 : (u > 255 ? 255 : u); v = v < 0 ? 0 : (v > 255 ? 255 : v);
            U[(size_t)y * (W / 2) + x] = (unsigned char)u;
            V[(size_t)y * (W / 2) + x] = (unsigned char)v;
        }
    }
}
// lo que ya codifico el navegador, al contenedor
static void WebVideoDrain() {
    for (;;) {
        bool cfg = false;
        if (g_webChunk.size() < 65536) g_webChunk.resize(65536);
        int n = W3dWebVideoRemove(&g_webChunk[0], (int)g_webChunk.size(), cfg);
        if (n < 0) { g_webChunk.resize((size_t)(-n)); n = W3dWebVideoRemove(&g_webChunk[0], (int)g_webChunk.size(), cfg); }
        if (n <= 0) break;
        if (cfg) g_webMp4.Config(&g_webChunk[0], (size_t)n);
        else if (!g_webMp4.Frame(&g_webChunk[0], (size_t)n)) {
            if (g_webVidOk) w3dLogfE("[render] un cuadro del navegador no entro al MP4: %s", g_webMp4.error.c_str());
            g_webVidOk = false;
        }
    }
}
static bool VideoFrame(const char* tag, const unsigned char* rgba, int w, int h) {
    (void)tag;   // (un video es la composicion final)
    if (!g_webVidOk || !rgba) return false;
    const int W = (w + 1) & ~1, H = (h + 1) & ~1;
    if (W != g_webVidW || H != g_webVidH) { g_webVidOk = false; return false; }
    g_webYuv.resize((size_t)W * H * 3 / 2);
    RgbaAI420(rgba, w, h, W, H, &g_webYuv[0]);
    const int i = g_webVidN++;
    // (un cuadro clave cada 2 segundos: el reproductor puede saltar a cualquier lado)
    if (!W3dWebVideoFrame(&g_webYuv[0], W, H, i, i % (g_webVidFps * 2) == 0)) { g_webVidOk = false; return false; }
    return true;
}
// (la web no cierra aca: el video lo termina W3dWebRenderTick cuando el navegador entrego todo)
static void VideosClose(int& failed) { (void)failed; }
// un WAV entero a AAC con el codificador propio. false (y el motivo al log) si no se pudo
static bool WebWavAac(const std::string& wav, W3dAacEncoder& cod, int& freq, int& can) {
    std::vector<unsigned char> d;
    FILE* f = fopen(wav.c_str(), "rb");
    if (f) {
        fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
        if (n > 0) { d.resize((size_t)n); if (fread(&d[0], 1, d.size(), f) != d.size()) d.clear(); }
        fclose(f);
    }
    if (d.empty()) { w3dLogfE("[render] no se pudo leer el WAV del render: %s", wav.c_str()); return false; }
    if (!W3dAacFromWav(d, AudioKbps(), cod, freq, can)) { w3dLogfE("[render] el sonido no paso a AAC: %s", cod.error.c_str()); return false; }
    return true;
}
// "Renderizar audio" en AAC: el WAV de la escena a un .m4a
static bool WebAudioAac(const std::string& wav, const std::string& output) {
    W3dAacEncoder cod; int freq = 0, can = 0;
    if (!WebWavAac(wav, cod, freq, can)) return false;
    W3dMp4Writer m4a;
    m4a.Open(output, W3D_MP4_ONLY_AUDIO, 0, 0, 0);
    m4a.AudioAac(cod.asc, cod.data, cod.sizes, freq, can, AudioKbps(), cod.delay, cod.samples);
    if (!m4a.Close()) { w3dLogfE("[render] el .m4a no se escribio: %s", m4a.error.c_str()); return false; }
    return true;
}
#endif // W3D_VIDEO_WEB

#if defined(W3D_VIDEO_FFMPEG) || defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN) || defined(W3D_VIDEO_WEB)
#define W3D_VIDEO 1
#endif
// lo que esta maquina sabe hacer: los videos (MKV con ffmpeg; MP4 con ffmpeg o con el telefono) y los formatos de
// audio (WAV siempre; FLAC, MP3 y Opus con ffmpeg; AAC con ffmpeg o con el telefono)
static bool VideoAvailable() {
#if defined(W3D_VIDEO_FFMPEG)
    return FfmpegState() > 0;
#elif defined(W3D_VIDEO_ANDROID)
    return true;
#elif defined(W3D_VIDEO_SYMBIAN)
    return true;   // (el H.264 propio sirve siempre; el del telefono, si lo tiene)
#elif defined(W3D_VIDEO_WEB)
    return W3dWebVideoHas();   // (WebCodecs con H.264: lo pregunto el arranque)
#else
    return false;
#endif
}
static bool FormatOffered(int f) {
    if (f < 0 || f >= RenderFormatCount) return false;
    if (f <= RenderJpg) return true;
#if defined(W3D_VIDEO_FFMPEG)
    if (f == RenderMov) return FfmpegHas("prores_ks");
    if (f == RenderWebm) return FfmpegHas("libvpx-vp9");
    return true;
#elif defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN)
    return f == RenderMp4;
#elif defined(W3D_VIDEO_WEB)
    return f == RenderMp4 && W3dWebVideoHas();
#else
    return false;
#endif
}
static bool VideoCodecOffered(int c) {
#if defined(W3D_VIDEO_FFMPEG)
    return c == 1 || FfmpegState() == 2;   // (MPEG-4 lo trae cualquier ffmpeg; H.264, con libx264)
#elif defined(W3D_VIDEO_ANDROID)
    return c == 0;                          // (MediaCodec: H.264)
#elif defined(W3D_VIDEO_SYMBIAN)
    return c == 0 || (W3dVideoSymbianCodecs() & 2) != 0;   // (H.264: el propio; MPEG-4: el del telefono)
#elif defined(W3D_VIDEO_WEB)
    return c == 0 && W3dWebVideoHas();      // (WebCodecs: H.264; MPEG-4 parte 2 no)
#else
    (void)c; return false;
#endif
}
static bool AudioOffered(int f) {
    if (f == 0) return true;
#if defined(W3D_VIDEO_FFMPEG)
    switch (f) {
        case 1: return FfmpegHas("flac");
        case 2: return FfmpegHas("libmp3lame") || FfmpegHas("libshine");
        case 3: return FfmpegHas("aac");
        case 4: return FfmpegHas("libopus") || FfmpegHas("opus");
        default: return false;
    }
#elif defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN) || defined(W3D_VIDEO_WEB)
    return f == 3;   // (AAC: el del telefono o el propio)
#else
    return false;
#endif
}

// ===== EL AUDIO DE LA ESCENA ("Renderizar audio" y el sonido de los videos) =====
// el WAV lo escribe Whisk3D (en todos lados, tambien el N95); FLAC, MP3, AAC y Opus, el ffmpeg de la maquina (AAC
// tambien el telefono, y en la web el codificador propio)
static const char* const kAudioFormats[] = { "WAV", "FLAC", "MP3", "AAC", "Opus" };
static const char* const kAudioExt[] = { ".wav", ".flac", ".mp3", ".m4a", ".opus" };
static const int kAudioFormatsN = 5;
// (un formato que esta maquina no tiene -FLAC, MP3 u Opus en la web, en Android o en el N95- va en WAV)
static int AudioFormat() {
    const int f = g_render.audioFormat; return (f >= 0 && f < kAudioFormatsN && AudioOffered(f)) ? f : 0;
}
static bool AudioWithBitrate(int f) { return f >= 2; }   // (WAV y FLAC no pierden: no tienen bitrate)
static int AudioKbps() { int k = (int)(g_render.audioKbps + 0.5f); return k < 32 ? 32 : (k > 512 ? 512 : k); }
#ifdef W3D_VIDEO_FFMPEG
// el codificador de ffmpeg para el formato de audio (en un video MP4, el WAV va sin perdida como ALAC)
static std::string AudioCodecFfmpeg(int f, bool mp4) {
    switch (f) {
        case 0: return mp4 ? "alac" : "pcm_s16le";
        case 1: return "flac";
        case 2: return FfmpegHas("libmp3lame") ? "libmp3lame" : "libshine";
        case 3: return "aac";
        default: return FfmpegHas("libopus") ? "libopus" : "opus";
    }
}
static std::string AudioArgsFfmpeg(int f, bool mp4) {
    char b[64]; b[0] = 0;
    if (AudioWithBitrate(f)) snprintf(b, sizeof(b), " -b:a %dk", AudioKbps());
    return "-c:a " + AudioCodecFfmpeg(f, mp4) + b + " -strict -2";
}
static std::string Quotes(const std::string& r) {
#ifdef _WIN32
    std::string s = "\"";
    for (size_t i = 0; i < r.size(); i++) { if (r[i] == '"') s += '\\'; s += r[i]; }
    return s + "\"";
#else
    std::string s = "'";
    for (size_t i = 0; i < r.size(); ++i) {
        if (r[i] == '\'') s += "'\\''";
        else s += r[i];
    }
    return s + "'";
#endif
}
#endif
namespace w3dEngine { int W3dAudioRate(); bool W3dAudioRecord(short* out, int frames); void W3dAudioPause(bool pause); bool W3dAudioPaused(); }
// el RANGO de la secuencia y sus FPS: los de la escena / animacion activa (los mismos que muestra la tarjeta Render)
static void RenderRange(int& f0, int& f1, int& fps) {
    extern int StartFrame, EndFrame, AnimFPS;
    f0 = StartFrame;
    f1 = EndFrame;
    if (f1 < f0) { int t = f0; f0 = f1; f1 = t; }
    fps = AnimFPS > 0 ? AnimFPS : 24;
}
// el audio de la escena de f0 a f1 en un WAV (PCM de 16 bits estereo, al rate del mixer). Cuadro por cuadro: la
// animacion en ese cuadro (los sonidos 3D y la camara se mueven), los sonidos como si sonara la escena y lo que dura
// el cuadro mezclado sin la salida (el mixer en pausa: no se escucha nada mientras tanto). false si no hay mixer
static void WavU32(unsigned char* p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static bool RenderAudioWav(const std::string& path, int f0, int f1, int fps) {
    const int rate = w3dEngine::W3dAudioRate();
    if (rate <= 0 || fps <= 0) return false;
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    unsigned char cab[44] = { 'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 2,0,
                              0,0,0,0, 0,0,0,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0 };
    WavU32(cab + 24, (unsigned)rate); WavU32(cab + 28, (unsigned)rate * 4);
    bool ok = fwrite(cab, 1, 44, f) == 44;
    extern int CurrentFrame;
    const int saved = CurrentFrame;
    const bool pause = w3dEngine::W3dAudioPaused();
    w3dEngine::W3dAudioPause(true);
    W3dSoundsSilence();
    std::vector<short> buf;
    std::vector<unsigned char> le;
    long done = 0;
    for (int fr = f0; fr <= f1 && ok; fr++) {
        CurrentFrame = fr; ApplyObjectAnimationPose();
        W3dSoundsRenderFrame((float)fr, fr == f0);
        const long until = (long)((double)(fr - f0 + 1) * rate / fps + 0.5);
        int n = (int)(until - done);
        while (n > 0 && ok) {
            const int k = n > 4096 ? 4096 : n;
            buf.resize((size_t)k * 2);
            if (!w3dEngine::W3dAudioRecord(&buf[0], k)) { ok = false; break; }
            le.resize((size_t)k * 4);   // (el WAV es little endian, en cualquier maquina)
            for (int i = 0; i < k * 2; i++) { le[(size_t)i * 2] = (unsigned char)(buf[(size_t)i] & 0xFF); le[(size_t)i * 2 + 1] = (unsigned char)((buf[(size_t)i] >> 8) & 0xFF); }
            if (fwrite(&le[0], 1, le.size(), f) != le.size()) ok = false;
            n -= k;
        }
        done = until;
    }
    W3dSoundsSilence();
    w3dEngine::W3dAudioPause(pause);
    CurrentFrame = saved; ApplyObjectAnimationPose();
    const unsigned data = (unsigned)done * 4;
    WavU32(cab + 4, 36 + data); WavU32(cab + 40, data);
    if (ok && fseek(f, 0, SEEK_SET) == 0) ok = fwrite(cab, 1, 44, f) == 44; else ok = false;
    if (fclose(f) != 0) ok = false;
    return ok;
}
static bool ComputeRenderBase();
// EL RENDER POR FRANJAS DIRECTO AL ARCHIVO: el PNG se escribe a medida que se dibuja, sin la imagen entera en memoria (el
// N95 y el N8 renderizan en 4K escribiendo en la tarjeta; en la PC, menos memoria). Va cuando el formato es PNG y lo que
// se guarda no necesita la imagen entera: un pase, o la composicion final sin postprocesado, sin desenfoque por vectores
// y sin el alfa del pase de alfa (los tres miran pixeles de alrededor o juntan dos imagenes). JPG y video, con la
// imagen entera (en la PC y en Android sobra memoria)
static void WebLower(const std::string& path);
bool g_renderNoStripes = false;   // (el harness: la imagen entera, para comparar con las franjas)
static bool RenderStripesPossible() { return RenderFormat() == 0 && !g_renderSequenceVideo && !g_renderNoStripes; }
static void PixelScaleChanged() {
    g_render.pixelScale = (float)(int)(g_render.pixelScale + 0.5f);
}
// Expand one RGBA scanline into a band of identical output rows.
static void EnlargePixelRow(const unsigned char* src, unsigned char* band, int width, int scale) {
    unsigned char* dst = band;
    for (int x = 0; x < width; ++x, src += 4) {
        for (int i = 0; i < scale; ++i, dst += 4) memcpy(dst, src, 4);
    }
    const size_t stride = (size_t)width * scale * 4;
    for (int i = 1; i < scale; ++i) memcpy(band + i * stride, band, stride);
}
struct RenderPngStripes {
    w3dEngine::PNGStripes png;
    int width, scale;
    std::vector<unsigned char> row;
};
static bool StripeToPng(void* context, const unsigned char* px, int, int rows) {
    RenderPngStripes& out = *(RenderPngStripes*)context;
    if (out.scale == 1) return w3dEngine::PNGStripesRows(out.png, px, rows);
    const size_t stride = (size_t)out.png.w * 4;
    out.row.resize(stride * out.scale);
    for (int y = 0; y < rows; ++y, px += (size_t)out.width * 4) {
        EnlargePixelRow(px, &out.row[0], out.width, out.scale);
        if (!w3dEngine::PNGStripesRows(out.png, &out.row[0], out.scale)) return false;
    }
    return true;
}
// lo que se traza por CPU va de a franjas de 32 filas (con la GPU de Vulkan, de 256: cada franja sube su imagen)
static int RTStripeHeight() { return g_rt.gpu ? 256 : 32; }
// un pase rasterizado (o la composicion final, trazada o no) directo a su PNG por franjas
static bool PassToFile(Viewport3D* vp, int w, int h, RenderType::Enum t, const char* tag, bool traced, int base, int progTotal) {
    RenderPngStripes out;
    out.width = w;
    out.scale = (int)g_render.pixelScale;
    const std::string path = RenderFileNamePNG(tag);
    if (w > INT_MAX / out.scale || h > INT_MAX / out.scale) return false;
    if (!w3dEngine::PNGStripesOpen(out.png, path.c_str(), w * out.scale, h * out.scale, false)) return false;
    std::string msg;
    const bool ok = traced ? RTRenderStripes(vp, w, h, RTStripeHeight(), StripeToPng, &out, msg)
                            : vp->RenderStripes(w, h, t, StripeToPng, &out, base, progTotal);
    const bool closed = w3dEngine::PNGStripesClose(out.png);
    if (ok && closed) WebLower(path);
    return ok && closed;
}
// "RENDERIZAR AUDIO": el audio de la escena del rango del render, en el formato elegido (base + .wav/.flac/.mp3/.m4a/.opus)
static void ActionRenderAudio() {
    if (!ComputeRenderBase()) return;
    if (W3dSoundsInScene() == 0) { Notify(T("The scene has no sounds"), true); return; }
    if (w3dEngine::W3dAudioRate() <= 0) { Notify(T("There is no audio: the mixer did not start"), true); return; }
    int f0, f1, fps; RenderRange(f0, f1, fps);
    const int fmt = AudioFormat();
    const std::string path = g_pendingRenderBase + kAudioExt[fmt];
    bool ok;
    ProgressStart(T("Rendering audio..."));
    if (fmt == 0) ok = RenderAudioWav(path, f0, f1, fps);
    else {
        const std::string tmp = g_pendingRenderBase + ".audio.tmp.wav";
#if defined(W3D_VIDEO_FFMPEG)
        if (FfmpegState() == 0) { ProgressEnd(); Notify(T("This format needs ffmpeg installed"), true); return; }
        ok = RenderAudioWav(tmp, f0, f1, fps) && FfmpegRun("-i " + Quotes(tmp) + " " + AudioArgsFfmpeg(fmt, false) + " " + Quotes(path));
#elif defined(W3D_VIDEO_ANDROID)
        ok = RenderAudioWav(tmp, f0, f1, fps) && AndroidAudioAac(tmp, path);
#elif defined(W3D_VIDEO_SYMBIAN)
        ok = RenderAudioWav(tmp, f0, f1, fps) && W3dAudioSymbianAac(tmp.c_str(), path.c_str(), w3dEngine::W3dAudioRate(), AudioKbps());
#elif defined(W3D_VIDEO_WEB)
        ok = RenderAudioWav(tmp, f0, f1, fps) && WebAudioAac(tmp, path);
#else
        ok = false;
#endif
        remove(tmp.c_str());
    }
    ProgressEnd();
    if (ok) WebLower(path);
    if (ok) Notify(T("Audio rendered!"), false);
    else    Notify(T("Error rendering audio"), true);
}
void W3dHarnessRenderAudio() { ActionRenderAudio(); }   // (el harness: el boton)

// la WEB: lo que se guarda en el sistema de archivos del navegador (virtual) se baja al disco de la persona
#ifdef __EMSCRIPTEN__
extern "C" void WebUnloadFile(const char* path, const char* name);   // main.cpp (EM_JS)
static void WebLower(const std::string& path) { WebUnloadFile(path.c_str(), OnlyName(path).c_str()); }
#else
static void WebLower(const std::string&) {}
#endif
// GUARDA una imagen del render (el pase 'tag'; "" = la composicion final) en el formato de la tarjeta. 'rgba' de arriba
// hacia abajo. 'withAlpha' = PNG RGBA
static bool EncodeRenderImage(const char* tag, const unsigned char* rgba, int w, int h, bool withAlpha) {
#ifndef W3D_SYMBIAN
    const int fmt = RenderFormat();
#ifdef W3D_VIDEO
    if (g_renderSequenceVideo && fmt >= 2) return VideoFrame(tag, rgba, w, h);
#endif
    const std::string path = RenderFileNamePNG(tag);
    bool ok;
    if (fmt == 1) ok = w3dEngine::SaveJPG(path.c_str(), rgba, w, h, RenderQuality(), false);
    else if (withAlpha) ok = w3dEngine::SavePNGRGBA(path.c_str(), rgba, w, h, false);
    else ok = w3dEngine::SavePNG(path.c_str(), rgba, w, h, false);
    if (ok) WebLower(path);
    return ok;
#else
    (void)withAlpha;
    if (g_renderSequenceVideo && RenderFormat() >= 2) return VideoFrame(tag, rgba, w, h);
    if (RenderFormat() == 1) return w3dEngine::SaveJPG(RenderFileNamePNG(tag).c_str(), rgba, w, h, RenderQuality(), false);
    return w3dEngine::SavePNG(RenderFileNamePNG(tag).c_str(), rgba, w, h, false);
#endif
}
// Keep shading, AA, post-processing and compositing at the original resolution.
static bool SaveImageRender(const char* tag, const unsigned char* rgba, int w, int h, bool withAlpha) {
    const int scale = (int)g_render.pixelScale;
    if (scale == 1) return EncodeRenderImage(tag, rgba, w, h, withAlpha);
    if (w <= 0 || h <= 0 || w > INT_MAX / scale || h > INT_MAX / scale) return false;
    const int width = w * scale, height = h * scale;
    // Some encoders use a signed 32-bit RGBA byte count (including Android JNI).
    if (width > INT_MAX / 4 / height) return false;
    const size_t stride = (size_t)width * 4;
    unsigned char* enlarged = (unsigned char*)malloc(stride * height);
    if (!enlarged) return false;
    unsigned char* row = enlarged;
    for (int y = 0; y < h; ++y, rgba += (size_t)w * 4) {
        EnlargePixelRow(rgba, row, w, scale);
        row += stride * scale;
    }
    const bool ok = EncodeRenderImage(tag, enlarged, width, height, withAlpha);
    free(enlarged);
    return ok;
}
// arma g_pendingRenderBase (Path/FileName-sin-ext) desde la carpeta y el nombre del render (g_render: los campos Ruta y
// Nombre de la tarjeta los editan, pero no hace falta ningun panel)
static std::string RenderOutputPath() {
    return W3dOutputPathFields(RenderFolder(), g_render.name, "render.png");
}

static bool ComputeRenderBase(){
    const std::string full = RenderOutputPath();
    const std::string dir = w3dFileSystem::ParentPath(full);
#ifdef W3D_SYMBIAN
    extern bool W3dSymbianEnsureDirectory(const char*);
    const bool ready = W3dSymbianEnsureDirectory(dir.c_str());
#else
    const bool ready = w3dFileSystem::DiskEnsureDirectory(dir);
#endif
    if (!ready) {
        Notify(std::string(T("Cannot open render folder")) + " " + dir, true);
        return false;
    }
    // sacar la extension -> queda dir/nombre
    size_t dot = full.find_last_of('.'), sl = full.find_last_of("/\\");
    g_pendingRenderBase = (dot != std::string::npos && dot > (sl == std::string::npos ? 0 : sl + 1))
        ? full.substr(0, dot) : full;
    return true;
}
// carpeta elegida para el render -> al campo Path
static void RenderPickedFolder(const std::string& picked){
    // igual que el export: se pregunta al disco, no por la extension
    const bool isFile = !picked.empty() && !w3dFileSystem::IsDir(picked);
    const std::string folder = isFile ? w3dFileSystem::ParentPath(picked) : picked;
    SetRenderDestination(W3dOutputFolderFromPicker(folder), isFile ? OnlyName(picked) : g_render.name,
                         g_render.format, g_render.finalAlpha);
}
static void ActionBrowseRender(){
    const std::string dir = w3dFileSystem::ParentPath(RenderOutputPath());
    OpenFileBrowser(T("Render to..."), T("Use this file"), kRenderExtensions[RenderFormat()], RenderPickedFolder, true,
                    w3dFileSystem::IsDir(dir) ? dir : std::string());
}

// boton "Render Image": guarda el pase beauty (siempre) + los pases tildados (zbuffer/normal)
// como PNG a la resolucion pedida. El render por tiles permite tamanos mayores que la ventana.
// regenera la malla modificada de las mallas de la escena a las que les cambia algo con el nivel viewport<->render
// (W3dStackNeedsRender: las demas salen IGUALES y regenerarlas era lo mas lento del render -el piso de Marte, 3 s-)
static void RegenerateModsScene(Object* node){
    if (!node) return;
    for (size_t i=0; i<node->Childrens.size(); i++){ Object* o = node->Childrens[i]; if (!o) continue;
        if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o; if (W3dStackNeedsRender(m)) m->GenerateMeshModified(); }
        RegenerateModsScene(o); }
}

// al cambiar Width/Height del render -> actualiza el aspecto global (la geometria de las camaras lo sigue,
// responsive: 1:1 cuadrada, 4:3 en 4:3, etc.). onChange de propRenderW/propRenderH.
static void UpdateAspectRender(){
    float w = g_render.w, h = g_render.h;
    g_renderAspect = (h > 0.5f) ? (w / h) : 1.0f;
    g_redraw = true;
}

// pases activos a guardar: beauty (siempre) + los tildados (zbuffer/normal/alpha) + el de vectores (tambien si solo
// se usa para el desenfoque)
// (con el trazado de rayos y SU desenfoque, el de los vectores no va: el trazado ya sale desenfocado)
static bool BlurVectors(){ return g_render.blur && g_render.shutter > 0.0f && !(g_rt.on && g_rt.blur); }
// (el desenfoque de movimiento del POSTPROCESADO tambien lee los vectores)
// EL POSTPROCESADO del render a imagen: los objetos Postproceso del arbol, en su orden, sobre la imagen entera (el render
// a archivo va por tiles: no se puede cortar a mitad del recorrido como en el viewport)
static bool PostFile(int that) {   // 0 = alguno hace algo, 1 = alguno lee la profundidad, 2 = el movimiento
    std::vector<PostProcess*> ps; W3dPostProcessesOf(SceneCollection, ps);
    bool r = false;
    for (size_t i = 0; i < ps.size() && !r; i++) {
        W3dPostUse(&ps[i]->opt);
        r = (that == 0) ? W3dPostHas() : (that == 1) ? W3dPostNeedsDepth() : W3dPostNeedsMotion();
    }
    W3dPostUse(NULL);
    return r;
}
// el POSTPROCESADO de la composicion final: con su tilde y algun objeto Postproceso que haga algo
static bool PostFinal(){ return RenderWithFinal() && g_render.post && PostFile(0); }
// (el desenfoque y el postprocesado son de la composicion final: sin ella, los vectores solo si se pide su pase)
static bool WithVectors(){
    return RenderPassVec() ||
           (RenderWithFinal() && (BlurVectors() || (g_render.post && PostFile(2))));
}
// el pase de alfa se renderiza para guardarlo y/o para el alfa de la composicion final (PNG RGBA)
static bool WithAlpha(){ return RenderPassA() || W3dRenderFinalWithAlpha(); }
static int ActivePasses(){
    return (RenderWithFinal()?1:0) + (RenderPassZ()?1:0) + (RenderPassN()?1:0) +
           (WithAlpha()?1:0) + (WithVectors()?1:0);
}
// LOS VECTORES necesitan el cuadro ANTERIOR: la escena en f-1 (con el nivel de render de los modificadores), recordada
static void RememberFrame(Viewport3D* vp, int w, int h){
    float VP[16]; vp->MatrixImage(w, h, VP);
    W3dVecRemember(SceneCollection, VP);
}
static void PreparePrev(Viewport3D* vp, int w, int h, int frame){
    extern int CurrentFrame; extern bool g_modRenderMode;
    W3dVecForget();
    if (!WithVectors()) return;
    const int saved = CurrentFrame;
    CurrentFrame = frame - 1; ApplyObjectAnimationPose();
    g_modRenderMode = true; RegenerateModsScene(SceneCollection);
    RememberFrame(vp, w, h);
    g_modRenderMode = false;
    CurrentFrame = saved; ApplyObjectAnimationPose();
    RegenerateModsScene(SceneCollection);
}
struct RenderTemporalHistory {
    std::vector<unsigned char> rgba;
    float camera[16];
    const Camera* activeCamera;
    int samples, phase;
    RenderTemporalHistory() : activeCamera(NULL), samples(0), phase(0) {}
    void Reset() { samples = phase = 0; rgba.clear(); }
};

// rendea los pases de UN frame, avanzando la barra de progreso desde 'progBase' hacia 'progTotal' (contados en
// TILES). Devuelve cuantos tiles consumio (para que el caller acumule el base entre frames). Suma a 'fallos'.
// El 'total' NO se resetea aca -> Render Image usa 1 frame; Render Animation usa frames x pases x tiles.
struct FileCavityContext {
    Viewport3D* vp;
    int w, h;
    const unsigned char* matte;
};
static bool CavityAtFileEffect(void* ctx, const W3dPostEffect& e, unsigned char* rgba) {
    FileCavityContext& f = *(FileCavityContext*)ctx;
    return f.vp->ApplyFileCavity(f.w, f.h, rgba, W3dPostCavitySettings(e), f.matte);
}
static int RenderPassesFrame(Viewport3D* vp, int w, int h, int progBase, int progTotal, int& failed,
                             RenderTemporalHistory* taa = NULL){
    const bool doZ = RenderPassZ(), doN = RenderPassN(), doA = RenderPassA();
    const bool final = RenderWithFinal(), alphaFinal = W3dRenderFinalWithAlpha();
    int tpp = vp->NeededTiles(w, h);
    // Subdivision (y cualquier modificador con nivel de render): regenerar con el nivel de RENDER antes de renderizar
    extern bool g_modRenderMode;
    g_modRenderMode = true; RegenerateModsScene(SceneCollection);
    const int mode = g_render.antialias;
    const bool temporal = final && !g_rt.on && w3dEngine::PassesWithShader() && mode == W3dRenderOpt::TemporalAA;
    if (temporal && taa) {
        float camera[16];
        vp->MatrixImage(w, h, camera);
        if (taa->samples && (taa->activeCamera != CameraActive || memcmp(taa->camera, camera, sizeof(camera)) != 0))
            taa->Reset();
        memcpy(taa->camera, camera, sizeof(camera));
        taa->activeCamera = CameraActive;
        vp->rasterTemporalBlend = taa->samples > 0;
        W3dTAAJitter(taa->phase, vp->rasterJitter[0], vp->rasterJitter[1]);
    }
    int base = progBase;
    // un pase de ANALISIS a su archivo (Z-Buffer, Normal, Alfa): al buffer y de ahi al formato de la tarjeta
    // (sin 'quiero' -la imagen no hace falta en memoria- y en PNG, va POR FRANJAS directo al archivo)
    struct P { static void Pass(Viewport3D* vp, int w, int h, RenderType::Enum t, const char* tag, std::vector<unsigned char>& buf,
                                bool want, int& base, int tpp, int progTotal, int& failed) {
        if (tag && !want && RenderStripesPossible()) { if (!PassToFile(vp, w, h, t, tag, false, base, progTotal)) failed++; }
        else if (!vp->RenderABuffer(w, h, t, buf, base, progTotal) || buf.size() != (size_t)w * h * 4) { failed++; buf.clear(); }
        else if (tag && !SaveImageRender(tag, &buf[0], w, h, false)) failed++;
        base += tpp;
    } };
    // los VECTORES DE MOVIMIENTO primero (desde lo recordado del cuadro anterior): el pase _vectores y/o el desenfoque
    const bool blur = final && BlurVectors();
    std::vector<unsigned char> vec;
    const bool post = final && PostFinal();
    if (WithVectors()) P::Pass(vp, w, h, RenderType::Vectors, RenderPassVec() ? "vectors" : NULL, vec, blur || post, base, tpp, progTotal, failed);
    // el ALFA: su pase y/o el canal alfa de la composicion final (PNG RGBA)
    std::vector<unsigned char> alpha;
    if (WithAlpha()) P::Pass(vp, w, h, RenderType::Alpha, doA ? "alpha" : NULL, alpha, alphaFinal, base, tpp, progTotal, failed);
    // LA COMPOSICION FINAL (el beauty): rasterizada o trazada, desenfocada a lo largo de sus vectores, con el
    // POSTPROCESADO (tarjeta "Post Processing", la misma pila que la vista Rendered, por CPU sobre la imagen entera) y
    // con el alfa del pase de alfa
    const bool stripComposite = final && W3dStripHasComposite();
    if (final && RenderStripesPossible() && !blur && !post && !alphaFinal && !stripComposite && !(temporal && taa)) {
        // por FRANJAS directo al PNG (trazada o rasterizada)
        // (trazada: el trazador cuenta de 0 a 1 SU imagen; la barra, su parte de todo el render)
        if (g_rt.on && progTotal > 0) ProgressRange((float)base / progTotal, (float)(base + tpp) / progTotal);
        if (!PassToFile(vp, w, h, RenderType::Rendered, "", g_rt.on, base, progTotal)) failed++;
        ProgressRange(0.0f, 1.0f);
        base += tpp;
    } else if (final) {
        std::vector<unsigned char> img; std::string msg;
        if (g_rt.on && progTotal > 0) ProgressRange((float)base / progTotal, (float)(base + tpp) / progTotal);
        bool ok = g_rt.on ? RTRenderToBuffer(vp, w, h, img, msg) : vp->RenderABuffer(w, h, RenderType::Rendered, img, base, progTotal);
        ProgressRange(0.0f, 1.0f);
        if (!ok || img.size() != (size_t)w * h * 4 || (alphaFinal && alpha.size() != img.size())) {
            if (taa) taa->Reset();
            failed++;
        }
        else {
            if (blur && img.size() == vec.size())
                W3dMotionBlur(&img[0], &vec[0], w, h, g_render.shutter, 12, &img[0]);
            if (post) {
                // la PROFUNDIDAD de cada pixel (m) sale del pase ZBuffer: la niebla lineal de nearClip (blanco) a 40 m
                std::vector<float> prof; std::vector<unsigned char> zb;
                if (PostFile(1) && vp->RenderABuffer(w, h, RenderType::ZBuffer, zb, base, progTotal) &&
                    zb.size() == img.size()) {
                    prof.resize((size_t)w * h);
                    const float n0 = vp->nearClip, range = 40.0f - vp->nearClip;
                    for (size_t i = 0; i < prof.size(); i++) prof[i] = n0 + (1.0f - zb[i * 4] / 255.0f) * range;
                }
                extern int CurrentFrame;
                const unsigned char* matte = alphaFinal && W3dRenderCleanVideoAlpha() ? &alpha[0] : NULL;
                std::vector<PostProcess*> ps; W3dPostProcessesOf(SceneCollection, ps);
                for (size_t k = 0; k < ps.size(); k++) {
                    W3dPostUse(&ps[k]->opt);
                    FileCavityContext holder = {vp, w, h, matte};
                    if (!W3dPostCPU(&img[0], w, h, prof.empty() ? NULL : &prof[0],
                                    vec.size() == img.size() ? &vec[0] : NULL, (unsigned)CurrentFrame * 7919u + 17u,
                                    false, matte, CavityAtFileEffect, &holder)) {
                        ok = false;
                        break;
                    }
                }
                W3dPostUse(NULL);
            }
            if (alphaFinal) {
                const bool straight = W3dRenderCleanVideoAlpha();
                for (size_t i = 0; i < img.size(); i += 4) {
                    const unsigned a = alpha[i];
                    img[i + 3] = (unsigned char)a;
                    if (straight && a < 255u) {
                        // Beauty is over black. Convert its premultiplied RGB to straight alpha for compositing.
                        for (int c = 0; c < 3; ++c)
                            img[i + c] = a ? (unsigned char)(std::min)(255u, (img[i + c] * 255u + a / 2u) / a) : 0;
                    }
                }
                const bool fxaa = mode == W3dRenderOpt::FXAAFast || mode == W3dRenderOpt::FXAAQuality ||
                                  (temporal && !vp->rasterTemporalBlend);
                if (fxaa && !g_rt.on && w3dEngine::PassesWithShader() &&
                    !W3dFXAAImage(img, alpha, w, h, vp->width, vp->height, mode != W3dRenderOpt::FXAAFast))
                    w3dLogfW("[render] FXAA could not filter the alpha image");
            }
            if (temporal && taa) {
                W3dTAAImage(img, taa->rgba, w, h, taa->samples, alphaFinal, vp->rasterTemporalBlend);
                taa->phase = (taa->phase + 1) % W3dTAAJitterSamples;
                if (taa->samples < W3dTAAJitterSamples - 1) ++taa->samples;
            }
            const bool mediaOK = !stripComposite || W3dStripComposite(&img[0], w, h, alphaFinal);
            if (!ok || !mediaOK || !SaveImageRender("", &img[0], w, h, alphaFinal)) failed++;
        }
        base += tpp;
    }
    if (doZ) { std::vector<unsigned char> b; P::Pass(vp, w, h, RenderType::ZBuffer,    "zbuffer", b, false, base, tpp, progTotal, failed); }
    if (doN) { std::vector<unsigned char> b; P::Pass(vp, w, h, RenderType::NormalView, "normal",  b, false, base, tpp, progTotal, failed); }
    vp->rasterTemporalBlend = false;
    vp->rasterJitter[0] = vp->rasterJitter[1] = 0.0f;
    if (WithVectors()) RememberFrame(vp, w, h);   // este cuadro es el "anterior" del que sigue (Render Animation)
    g_modRenderMode = false; RegenerateModsScene(SceneCollection); // volver al nivel de VIEWPORT
    return base - progBase; // tiles consumidos por este frame (nPases * tpp)
}

// "Ray Tracing" (tarjeta Render): con el tilde se muestran Rays/Samples/Passes; sin el, las filas no ocupan lugar.
void RTRowsPanel(Properties* P){
    if (!P || !P->propRT || !P->propRTRays) return;
    if (P->propRenderAntialias) { P->propRenderAntialias->hidden = g_rt.on; PropsLayoutDirty(); }   // (sin trazado)
    P->rtRays = (float)g_rt.rays; P->rtSamples = (float)g_rt.samples; P->rtPasses = (float)g_rt.passes; P->rtLayers = (float)g_rt.layers;
    P->rtBounces = (float)g_rt.bounces;
    if (P->propRTLayers) P->propRTLayers->value = g_rt.on ? &P->rtLayers : NULL;
    if (P->propRTBounces) P->propRTBounces->value = g_rt.on ? &P->rtBounces : NULL;
    P->propRTRays->value    = g_rt.on ? &P->rtRays   : NULL;
    P->propRTSamples->value = g_rt.on ? &P->rtSamples : NULL;
    P->propRTPasses->value  = g_rt.on ? &P->rtPasses   : NULL;
    if (P->propRTScale) {
        if (P->propRTScale->hidden != !g_rt.on) { P->propRTScale->hidden = !g_rt.on; PropsLayoutDirty(); }
        char b[16]; if (g_rt.scale > 1) snprintf(b, sizeof(b), "x%d", g_rt.scale); else snprintf(b, sizeof(b), "%s", T("Off"));
        P->propRTScale->button->text = b;
    }
    if (P->propRTUpscaler) {
#ifdef W3D_SYMBIAN
        const bool show = false;   // (en el telefono el reescalado va siempre lineal)
#else
        const bool show = g_rt.on && g_rt.scale > 1;
#endif
        if (P->propRTUpscaler->hidden != !show) { P->propRTUpscaler->hidden = !show; PropsLayoutDirty(); }
        P->propRTUpscaler->button->text = T(RTUpscalerName(g_rt.upscaler));
    }
    if (P->propRTOnlyFinal) {
        P->propRTOnlyFinal->value = g_rt.on ? &g_rt.onlyFinal : NULL;
        if (P->propRTSeed) P->propRTSeed->value = g_rt.on ? &g_rt.seedVariable : NULL;
    }
    // el DESENFOQUE TRAZADO: el tilde con el trazado; el obturador y su posicion solo con el tilde puesto
    if (P->propRTBlur) {
        P->propRTBlur->value = g_rt.on ? &g_rt.blur : NULL;
        const bool show = g_rt.on && g_rt.blur;
        if (P->propRTShutter) P->propRTShutter->value = show ? &g_rt.shutter : NULL;
        if (P->propRTObtPos) {
            if (P->propRTObtPos->hidden != !show) { P->propRTObtPos->hidden = !show; PropsLayoutDirty(); }
            P->propRTObtPos->button->text = T(RTShutterPosName(g_rt.shutterPos));
        }
    }
    if (P->propRTGpu) {
        // (la GPU se prueba recien con el trazado prendido: probarla arranca Vulkan y compila sus shaders, 24 MB de RAM y
        //  el arranque mas lento en la PC, y en la PC 'gpu' viene prendido de fabrica. Con el trazado apagado la fila ni
        //  se ve, y su texto no importa)
        const bool show = g_rt.on && RTGpuAvailable();
        if (P->propRTGpu->hidden != !show) { P->propRTGpu->hidden = !show; PropsLayoutDirty(); }
        if (show) P->propRTGpu->button->text = g_rt.gpu ? std::string("GPU (") + RTGpuName() + (RTGpuWithCoresRT() ? ", RTX)" : ")") : std::string("CPU");
    }
    if (P->propRTDenoiser) {
        // (solo si en ESTA maquina hay alguno ademas de "Ninguno": en Symbian, la web o un Android sin el de la GPU la
        //  opcion no lleva a nada. Cada uno se prueba una vez, y recien con el trazado de rayos prendido: probar el de
        //  la GPU arranca Vulkan y compila sus shaders -24 MB de RAM y el arranque mas lento en la PC- y el de Intel
        //  carga su biblioteca, para una fila que con el trazado apagado ni se ve)
        bool has = false;
        for (int d = W3D_DENOISER_NONE + 1; g_rt.on && d < W3D_DENOISERS && !has; d++) has = W3dDenoiserAvailable(d);
        const bool show = g_rt.on && has;
        if (P->propRTDenoiser->hidden != !show) { P->propRTDenoiser->hidden = !show; PropsLayoutDirty(); }
        P->propRTDenoiser->button->text = T(W3dDenoiserName(g_rt.denoiser));
    }
}
// EL REESCALADO: trazar a la mitad (x2), un tercio (x3) o un cuarto (x4) de la resolucion del viewport y agrandar
static PopupMenu* MenuRTScale = NULL;
static void ActionRTPickedScale(int id) {
    g_rt.scale = (id >= 1 && id <= 4) ? id : 1;
    RTRowsPanel(PropsActive);
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuRTScale() {
    if (!PropsActive || !PropsActive->propRTScale) return;
    if (!MenuRTScale) { MenuRTScale = new PopupMenu(); MenuRTScale->action = ActionRTPickedScale; }
    MenuRTScale->Clear();
    MenuRTScale->title = T("Upscaling");
    const char* name[4] = { "Off", "x2", "x3", "x4" };
    for (int i = 1; i <= 4; i++) {
        MenuItem* it = MenuRTScale->Add(i == 1 ? std::string(T(name[0])) : std::string(name[i - 1]), i);
        if (it) it->green = (g_rt.scale == i || (i == 1 && g_rt.scale < 1));
    }
    PropsOpenMenuUnderButton(MenuRTScale, PropsActive->propRTScale->button);
}
// EL REESCALADOR: lineal (la textura estirada) o FSR 1 de AMD (bordes nitidos, por CPU)
static PopupMenu* MenuRTUpscaler = NULL;
static void ActionRTUpscalerPicked(int id) {
    g_rt.upscaler = (id == 1) ? 1 : 0;
    RTRowsPanel(PropsActive);
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuRTUpscaler() {
    if (!PropsActive || !PropsActive->propRTUpscaler) return;
    if (!MenuRTUpscaler) { MenuRTUpscaler = new PopupMenu(); MenuRTUpscaler->action = ActionRTUpscalerPicked; }
    MenuRTUpscaler->Clear();
    MenuRTUpscaler->title = T("Upscaler");
    for (int i = 0; i < 2; i++) { MenuItem* it = MenuRTUpscaler->Add(T(RTUpscalerName(i)), i); if (it) it->green = (g_rt.upscaler == i); }
    PropsOpenMenuUnderButton(MenuRTUpscaler, PropsActive->propRTUpscaler->button);
}
// "solo la imagen final": el viewport no muestra como se va formando (el valor ya lo escribio la tilde en g_rt)
static void ActionRTOnlyFinal() { g_redraw = true; }
// ===== tarjeta "Post Processing": la pila de efectos (render/PostProcess.h) =====
// la pila del objeto Postproceso ACTIVO (la tarjeta es suya); sin uno, una vacia y apagada (la tarjeta no se ve)
static W3dPostOptions gEmptyPostPanel;
static W3dPostOptions& PostPanel() {
    if (ActiveObj && ActiveObj->getType() == ObjectType::postProcess) return ((PostProcess*)ActiveObj)->opt;
    gEmptyPostPanel = W3dPostOptions();
    return gEmptyPostPanel;
}
#define g_post PostPanel()
// las filas del efecto ELEGIDO apuntan a SUS numeros (la lista es un vector: al agregar o quitar se vuelven a enlazar)
void PostRowsPanel(Properties* P) {
    if (!P || !P->propPost) return;
    const bool hasObj = ActiveObj && ActiveObj->getType() == ObjectType::postProcess;
    if (P->propPostOn) P->propPostOn->value = hasObj ? &g_post.on : NULL;
    const int n = (int)g_post.effects.size();
    if (g_post.active >= n) g_post.active = n - 1;
    if (g_post.active < 0 && n > 0) g_post.active = 0;
    W3dPostEffect* e = (g_post.on && g_post.active >= 0) ? &g_post.effects[(size_t)g_post.active] : NULL;
    const int t = e ? e->type : -1;
    if (P->propCavitySpace) {
        P->propCavitySpace->hidden = t != W3dPostCavity;
        if (t == W3dPostCavity)
            P->propCavitySpace->button->text = T(W3dCavity::SpaceName((int)e->v[2]));
        P->propCavityRidge->value = t == W3dPostCavity ? &e->v[0] : NULL;
        P->propCavityValley->value = t == W3dPostCavity ? &e->v[1] : NULL;
    }
    if (P->propPostCPU) {
        const bool show = g_post.on && W3dPostByCPU();
        if (P->propPostCPU->hidden != !show) { P->propPostCPU->hidden = !show; PropsLayoutDirty(); }
    }
    if (P->propListPost) {
        if (P->propListPost->hidden == g_post.on) { P->propListPost->hidden = !g_post.on; PropsLayoutDirty(); }
        if (P->propListPost->selectIndex != g_post.active) { P->propListPost->selectIndex = g_post.active; P->propListPost->FitWindow(); }
    }
    if (P->propRowPost && !P->propRowPost->buttons.empty()) {
        VisibleIfChanges(P->propRowPost->buttons[0], false);
    }
    if (P->propRowPostMove && P->propRowPostMove->buttons.size() >= 2) {
        VisibleIfChanges(P->propRowPostMove->buttons[0], g_post.on && n >= 2);
        VisibleIfChanges(P->propRowPostMove->buttons[1], g_post.on && n >= 2);
    }
    P->propPostActive->value     = e ? &e->active : NULL;
    P->propPostGrainInt->value   = (t == W3dPostGrain) ? &e->v[0] : NULL;
    P->propPostGrainSize->value  = (t == W3dPostGrain) ? &e->v[1] : NULL;
    P->propPostGrainColor->value = (t == W3dPostGrain) ? &e->opt : NULL;
    P->propPostFocusCam->value   = (t == W3dPostFocus) ? &e->opt : NULL;
    // (con el foco de la camara la distancia la pone ella: la fila se esconde)
    P->propPostFocusDist->value   = (t == W3dPostFocus && !e->opt) ? &e->v[0] : NULL;
    P->propPostFocusRange->value  = (t == W3dPostFocus) ? &e->v[1] : NULL;
    // (y el desenfoque lo da la APERTURA de la camara)
    P->propPostFocusBlur->value = (t == W3dPostFocus && !e->opt) ? &e->v[2] : NULL;
    P->propPostMovObt->value    = (t == W3dPostMotion) ? &e->v[0] : NULL;
    for (int k = 0; k < 6; k++) if (P->propPostBloom[k]) P->propPostBloom[k]->value = (t == W3dPostBloom) ? &e->v[k] : NULL;
    if (P->propPostBloomColor)  P->propPostBloomColor->value  = (t == W3dPostBloom) ? e->col : NULL;
    if (P->propPostFastBloom) P->propPostFastBloom->value = (t == W3dPostBloom) ? &e->opt : NULL;
    P->propPostColorFactor->value = W3dPostColor(t) ? &e->v[0] : NULL;
    UpdatePostColorPanel(*P);
    PropsLayoutDirty();
}
static void ActionPostChange() { PostRowsPanel(PropsActive); g_redraw = true; }
static int PostCount() { return (int)g_post.effects.size(); }
static std::string PostText(int i) {
    if (i < 0 || i >= (int)g_post.effects.size()) return std::string();
    const W3dPostEffect& e = g_post.effects[(size_t)i];
    return std::string(T(W3dPostName(e.type))) + (e.active ? "" : std::string(" (") + T("off") + ")");
}
static void PostPick(int i) { g_post.active = i; PostRowsPanel(PropsActive); g_redraw = true; }
struct RegisterPostList { RegisterPostList() { PostRowsCount = PostCount; PostRowText = PostText; PostRowSelect = PostPick; } };
static RegisterPostList gRegisterPostList;
static PopupMenu* MenuAddPost = NULL;
static void ActionAddPickedPost(int type) {
    if (type < 0 || type >= W3dPostTypes) return;
    W3dPostEffect e; W3dPostDefaults(e, type);
    g_post.effects.push_back(e);
    g_post.active = (int)g_post.effects.size() - 1;
    PostRowsPanel(PropsActive); g_redraw = true;
}
static void ActionMenuAddPost() {
    if (!PropsActive || !PropsActive->propListPost || !g_post.on) return;
    if (!MenuAddPost) {
        MenuAddPost = new PopupMenu(); MenuAddPost->action = ActionAddPickedPost;
        for (int t = 0; t < W3dPostTypes; t++) MenuAddPost->Add(T(W3dPostName(t)), t);
    }
    PropsOpenMenuUnderButton(MenuAddPost, PropsActive->propListPost->sideBtn[3]);
}
static void ActionRemovePost() {
    if (g_post.active < 0 || g_post.active >= (int)g_post.effects.size()) return;
    g_post.effects.erase(g_post.effects.begin() + g_post.active);
    if (g_post.active >= (int)g_post.effects.size()) g_post.active = (int)g_post.effects.size() - 1;
    PostRowsPanel(PropsActive); g_redraw = true;
}
static void MovePost(int d) {
    const int i = g_post.active, j = i + d;
    if (i < 0 || j < 0 || i >= (int)g_post.effects.size() || j >= (int)g_post.effects.size()) return;
    std::swap(g_post.effects[(size_t)i], g_post.effects[(size_t)j]);
    g_post.active = j;
    PostRowsPanel(PropsActive); g_redraw = true;
}
static void ActionPostUpload() { MovePost(-1); }
static void ActionPostLower() { MovePost(1); }
#undef g_post

// EL DESENFOQUE TRAZADO: el tilde muestra el obturador (0.5 de fabrica) y su posicion en el cuadro
static void ActionRTBlur() {
    if (g_rt.blur && (g_rt.shutter < 0.01f || g_rt.shutter > 1.0f)) g_rt.shutter = 0.5f;
    RTRowsPanel(PropsActive);
    PropsLayoutDirty();
    RTInvalidate();
    g_redraw = true;
}
static PopupMenu* MenuRTObtPos = NULL;
static void ActionRTPickedObtPos(int id) {
    g_rt.shutterPos = (id >= 0 && id <= 2) ? id : 0;
    RTRowsPanel(PropsActive);
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuRTObtPos() {
    if (!PropsActive || !PropsActive->propRTObtPos) return;
    if (!MenuRTObtPos) { MenuRTObtPos = new PopupMenu(); MenuRTObtPos->action = ActionRTPickedObtPos; }
    MenuRTObtPos->Clear();
    MenuRTObtPos->title = T("Shutter position");
    for (int i = 0; i < 3; i++) { MenuItem* it = MenuRTObtPos->Add(T(RTShutterPosName(i)), i); if (it) it->green = (g_rt.shutterPos == i); }
    PropsOpenMenuUnderButton(MenuRTObtPos, PropsActive->propRTObtPos->button);
}
// DONDE se traza: la CPU (cualquier maquina) o la GPU (Vulkan: NVIDIA, AMD, Intel)
static PopupMenu* MenuRTGpu = NULL;
static void ActionRTPickedGpu(int id) {
    g_rt.gpu = (id == 1) && RTGpuAvailable();
    RTRowsPanel(PropsActive);
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuRTGpu() {
    if (!PropsActive || !PropsActive->propRTGpu) return;
    if (!MenuRTGpu) { MenuRTGpu = new PopupMenu(); MenuRTGpu->action = ActionRTPickedGpu; }
    MenuRTGpu->Clear();
    MenuRTGpu->title = T("Device");
    MenuItem* c = MenuRTGpu->Add("CPU", 0);
    if (c) c->green = !g_rt.gpu;
    if (RTGpuAvailable()) { MenuItem* g = MenuRTGpu->Add(std::string("GPU (") + RTGpuName() + (RTGpuWithCoresRT() ? ", RTX)" : ")"), 1); if (g) g->green = g_rt.gpu; }
    PropsOpenMenuUnderButton(MenuRTGpu, PropsActive->propRTGpu->button);
}
// el DENOISER: solo se ofrecen los que hay en ESTA maquina (todos opcionales: se cargan al usarse)
static PopupMenu* MenuDenoiser = NULL;
static void ActionPickedDenoiser(int id) {
    if (id < 0 || id >= W3D_DENOISERS || !W3dDenoiserAvailable(id)) return;
    g_rt.denoiser = id;
    RTRowsPanel(PropsActive);
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuDenoiser() {
    if (!PropsActive || !PropsActive->propRTDenoiser) return;
    if (!MenuDenoiser) { MenuDenoiser = new PopupMenu(); MenuDenoiser->action = ActionPickedDenoiser; }
    MenuDenoiser->Clear();
    MenuDenoiser->title = T("Denoiser");
    for (int d = 0; d < W3D_DENOISERS; d++) {
        if (!W3dDenoiserAvailable(d)) continue;
        MenuItem* it = MenuDenoiser->Add(T(W3dDenoiserName(d)), d);
        if (it) it->green = (g_rt.denoiser == d);
    }
    PropsOpenMenuUnderButton(MenuDenoiser, PropsActive->propRTDenoiser->button);
}
// las filas que dependen del FORMATO y de la COMPOSICION FINAL: la calidad (JPG y video), el alfa RGBA (PNG) y el
// postprocesado. Sin la composicion final, solo se guardan los pases tildados. Un VIDEO es solo la composicion final:
// sin los tildes de los pases ni el de la composicion (queda el postprocesado)
static const char* AntialiasText(int s);   // (el menu del antialiasing: mas abajo)
void RenderRowsFormat(Properties* P){
    if (!P || !P->propRenderFormat) return;
    if (g_render.format < 0 || g_render.format >= RenderFormatCount) g_render.format = RenderPng;
    const bool video = RenderIsVideo();
    const bool alphaVideo = IsAlphaVideoFormat(RenderFormat());
    P->propRenderFormat->button->text = kRenderFormats[g_render.format];
    P->propRenderQuality->value = (RenderFormat() == 1) ? &g_render.quality : NULL;   // (JPG; el video va por su bitrate)
    if (P->propRenderVideoCodec) { P->propRenderVideoCodec->hidden = !video || alphaVideo;
        if (!P->propRenderVideoCodec->hidden) P->propRenderVideoCodec->button->text = kVideoCodecs[VideoCodec()]; }
    if (P->propRenderVideoKbps) P->propRenderVideoKbps->value = (video && RenderFormat() != RenderMov) ? &g_render.videoKbps : NULL;
    // el ANTIALIASING: solo sin trazado de rayos (el trazado ya promedia sus muestras)
    if (P->propRenderAntialias) { P->propRenderAntialias->hidden = g_rt.on; P->propRenderAntialias->button->text = AntialiasText(g_render.antialias); }
    if (P->propRenderZbuffer)  P->propRenderZbuffer->value  = video ? NULL : &g_render.zbuffer;
    if (P->propRenderNormal)   P->propRenderNormal->value   = video ? NULL : &g_render.normal;
    if (P->propRenderAlpha)    P->propRenderAlpha->value    = video ? NULL : &g_render.alpha;
    if (P->propRenderVectors) P->propRenderVectors->value = video ? NULL : &g_render.vectors;
    P->propRenderFinal->value = video ? NULL : &g_render.final;
    P->propRenderFinalAlpha->value = RenderAllowsFinalAlpha() ? &g_render.finalAlpha : NULL;
    P->propRenderPost->value = (video || g_render.final) ? &g_render.post : NULL;
    // el AUDIO: "Con sonido" es de los videos; el formato y el bitrate, del sonido del video y de "Renderizar audio"
    if (P->propRenderSound) P->propRenderSound->value = video ? &g_render.sound : NULL;
    if (P->propRenderAudioFmt) P->propRenderAudioFmt->button->text = kAudioFormats[AudioFormat()];
    // (el bitrate: el del formato elegido; en el telefono y en la web, tambien el del sonido de su MP4, que va siempre
    // en AAC)
    bool withKbps = AudioWithBitrate(AudioFormat());
#if defined(W3D_VIDEO_ANDROID) || defined(W3D_VIDEO_SYMBIAN) || defined(W3D_VIDEO_WEB)
    if (video) withKbps = true;   // (el sonido del MP4 va siempre en AAC)
#endif
    if (P->propRenderAudioKbps) P->propRenderAudioKbps->value = withKbps ? &g_render.audioKbps : NULL;
    PropsLayoutDirty();
    g_redraw = true;
}
static void ActionRenderFinal(){ RenderRowsFormat(PropsActive); }
// el menu del FORMATO DE AUDIO (WAV siempre; los demas con el ffmpeg de la maquina)
static PopupMenu* MenuAudioFormat = NULL;
static void ActionAudioPickedFormat(int id){
    if (id < 0 || id >= kAudioFormatsN) return;
    if (!AudioOffered(id)) return;
#ifdef W3D_VIDEO_FFMPEG
    if (id > 0 && FfmpegState() == 0) { Notify(T("This format needs ffmpeg installed"), true); return; }
#endif
    g_render.audioFormat = id;
    RenderRowsFormat(PropsActive);
}
static void ActionMenuAudioFormat(){
    if (!PropsActive || !PropsActive->propRenderAudioFmt) return;
    if (!MenuAudioFormat) { MenuAudioFormat = new PopupMenu(); MenuAudioFormat->action = ActionAudioPickedFormat; }
    MenuAudioFormat->Clear();
    MenuAudioFormat->title = T("Audio format");
    for (int i = 0; i < kAudioFormatsN; i++) {
        if (!AudioOffered(i)) continue;
        MenuItem* it = MenuAudioFormat->Add(kAudioFormats[i], i); if (it) it->green = (AudioFormat() == i);
    }
    PropsOpenMenuUnderButton(MenuAudioFormat, PropsActive->propRenderAudioFmt->button);
}
// Antialiasing del render rasterizado.
static PopupMenu* MenuAntialias = NULL;
static const char* AntialiasText(int s) {
    static const char* const labels[] = { "2x", "3x", "4x" };
    if (s >= 2 && s <= 4) return labels[s - 2];
    if (w3dEngine::PassesWithShader()) {
        if (s == W3dRenderOpt::FXAAFast) return T("FXAA Fast");
        if (s == W3dRenderOpt::FXAAQuality) return T("FXAA Quality");
        if (s == W3dRenderOpt::TemporalAA) return T("Temporal (TAA)");
    }
    return T("Off");
}
static void ActionPickedAntialias(int id){
    if (id < 1 || id > W3dRenderOpt::TemporalAA || (id > 4 && !w3dEngine::PassesWithShader())) return;
    g_render.antialias = id;
    RenderRowsFormat(PropsActive);
}
static W3dPostEffect* SelectedCavity() {
    W3dPostOptions& options = PostPanel();
    if (!options.on || options.active < 0 || options.active >= (int)options.effects.size())
        return NULL;
    W3dPostEffect& e = options.effects[options.active];
    return e.type == W3dPostCavity ? &e : NULL;
}
static void PickCavitySpace(int id) {
    W3dPostEffect* e = SelectedCavity();
    if (!e || id < 0 || id > 2)
        return;
    e->v[2] = (float)id;
    PostRowsPanel(PropsActive);
    g_redraw = true;
}
static void MenuCavitySpace() {
    W3dPostEffect* e = SelectedCavity();
    if (!e || !PropsActive)
        return;
    static PopupMenu menu;
    menu.Clear();
    menu.action = PickCavitySpace;
    for (int i = 0; i < 3; ++i)
        menu.Add(T(W3dCavity::SpaceName(i)), i)->green = i == (int)e->v[2];
    PropsOpenMenuUnderButton(&menu, PropsActive->propCavitySpace->button);
}
static void ActionMenuAntialias(){
    if (!PropsActive || !PropsActive->propRenderAntialias) return;
    if (!MenuAntialias) { MenuAntialias = new PopupMenu(); MenuAntialias->action = ActionPickedAntialias; }
    MenuAntialias->Clear();
    MenuAntialias->title = T("Antialiasing");
    const int last = w3dEngine::PassesWithShader() ? (int)W3dRenderOpt::TemporalAA : 4;
    const int current = g_render.antialias >= 1 && g_render.antialias <= last ? g_render.antialias : 1;
    for (int i = 1; i <= last; ++i) {
        MenuItem* item = MenuAntialias->Add(AntialiasText(i), i);
        if (item) item->green = (current == i);
    }
    PropsOpenMenuUnderButton(MenuAntialias, PropsActive->propRenderAntialias->button);
}
// el menu del CODEC del video (los que esta maquina tiene)
static PopupMenu* MenuVideoCodec = NULL;
static void ActionPickedVideoCodec(int id){
    if (id < 0 || id > 1 || !VideoCodecOffered(id)) return;
    g_render.videoCodec = id;
    RenderRowsFormat(PropsActive);
}
static void ActionMenuVideoCodec(){
    if (!PropsActive || !PropsActive->propRenderVideoCodec) return;
    if (!MenuVideoCodec) { MenuVideoCodec = new PopupMenu(); MenuVideoCodec->action = ActionPickedVideoCodec; }
    MenuVideoCodec->Clear();
    MenuVideoCodec->title = T("Codec");
    for (int i = 0; i < 2; i++) {
        if (!VideoCodecOffered(i)) continue;
        MenuItem* it = MenuVideoCodec->Add(kVideoCodecs[i], i); if (it) it->green = (VideoCodec() == i);
    }
    PropsOpenMenuUnderButton(MenuVideoCodec, PropsActive->propRenderVideoCodec->button);
}
static PopupMenu* MenuRenderFormat = NULL;
static void ActionRenderPickedFormat(int id){
    if (!PropsActive || id < 0 || id >= RenderFormatCount) return;
    if (!FormatOffered(id)) return;
#ifdef W3D_VIDEO_SYMBIAN
    if (id >= 2 && !VideoAvailable()) { Notify(T("This phone has no video encoder for MP4"), true); return; }
#endif
#ifdef W3D_VIDEO_WEB
    if (id >= 2 && !VideoAvailable()) { Notify(T("This browser cannot encode MP4 video"), true); return; }
#endif
    if (id >= 2 && !VideoAvailable()) { Notify(T("MKV and MP4 need ffmpeg installed"), true); return; }
    // el NOMBRE del archivo sigue al formato (render.png -> render.jpg)
    std::string name = g_render.name;
    const size_t point = name.find_last_of('.');
    if (point != std::string::npos) name.resize(point);
    if (!name.empty()) name += kRenderExtensions[id];
    const bool alpha = g_render.finalAlpha || (IsAlphaVideoFormat(id) && !IsAlphaVideoFormat(g_render.format));
    SetRenderDestination(g_render.folder, name, id, alpha);
}
static void ActionMenuRenderFormat(){
    if (!PropsActive || !PropsActive->propRenderFormat) return;
    if (!MenuRenderFormat) { MenuRenderFormat = new PopupMenu(); MenuRenderFormat->action = ActionRenderPickedFormat; }
    MenuRenderFormat->Clear();
    MenuRenderFormat->title = T("Format");
    for (int i = 0; i < RenderFormatCount; i++) {
        if (!FormatOffered(i)) continue;   // (los videos: con ffmpeg en la PC; MP4 con el telefono en Android)
        MenuItem* it = MenuRenderFormat->Add(kRenderFormats[i], i); if (it) it->green = (RenderFormat() == i);
    }
    PropsOpenMenuUnderButton(MenuRenderFormat, PropsActive->propRenderFormat->button);
}
static void ActionRTToggle(){
    RTRowsPanel(PropsActive);
    RebindMaterialMeshPart(); // Roughness / Metallic de la tarjeta Material se ven solo con el tilde puesto
    RTInvalidate(); // el viewport en modo Rendered arranca (o deja de) trazar
}
void ActionRTValues(){
    if (!PropsActive) return;
    Properties* P = PropsActive;
    g_rt.rays = (int)(P->rtRays + 0.5f); if (g_rt.rays < 1) g_rt.rays = 1;
    g_rt.samples = (int)(P->rtSamples + 0.5f); if (g_rt.samples < 1) g_rt.samples = 1;
    g_rt.passes = (int)(P->rtPasses + 0.5f); if (g_rt.passes < 1) g_rt.passes = 1;
    g_rt.layers = (int)(P->rtLayers + 0.5f); if (g_rt.layers < 1) g_rt.layers = 1; if (g_rt.layers > 64) g_rt.layers = 64;
    g_rt.bounces = (int)(P->rtBounces + 0.5f); if (g_rt.bounces < 0) g_rt.bounces = 0; if (g_rt.bounces > 8) g_rt.bounces = 8;
    RTInvalidate();
}
// LA VISTA con la que se renderiza (su camara, o su vista si no hay camara): la Vista 3D activa; si no hay, la primera
// del layout; y si el layout no tiene ninguna, una propia que no se ve (el render a archivo dibuja por tiles fuera de la
// pantalla: no necesita que la vista este a la vista)
static void RenderViewFind(ViewportBase* n, Viewport3D*& out){
    if (!n || out) return;
    if (!n->isLeaf()) { RenderViewFind(((ViewportColumn*)n)->childA, out); RenderViewFind(((ViewportColumn*)n)->childB, out); return; }
    if (n->ViewportKind() == 1) out = (Viewport3D*)n;
}
static Viewport3D* RenderView(){
    if (Viewport3DActive) return Viewport3DActive;
    Viewport3D* v = NULL;
    extern ViewportBase* LayoutCompleteRoot();
    RenderViewFind(LayoutCompleteRoot(), v);
    if (v) return v;
    static Viewport3D* hidden = NULL;
    if (!hidden) hidden = new Viewport3D();
    const int w = rootViewport ? rootViewport->width : 640, h = rootViewport ? rootViewport->height : 480;
    if (hidden->width != w || hidden->height != h) { hidden->x = 0; hidden->y = 0; hidden->Resize(w, h); }
    return hidden;
}
// EL RENDER A ARCHIVO CON TODAS LAS TEXTURAS. Al abrir, el editor decodifica las texturas de a una por cuadro (el
// proyecto abre en el acto y las texturas "aparecen"); un render apenas abierto -o el de --render-animation, o en un
// telefono donde la cola tarda- salia con las que todavia faltaban en gris. Como el Play (GameWaitTextures): la cola se
// vacia antes de dibujar, con los materiales que una malla paso a usar recien despertados
static void RenderWaitTextures(){
    TexturesWakeUsed();
    const int pend = PendingTextures();
    if (pend <= 0) return;
    w3dLogf("[render] cargando %d textura(s) antes de renderizar", pend);
    LoadAllPendingTextures();
}
// hace el render REAL de UNA imagen (llamado directo, o desde el "Si" de la confirmacion de sobrescritura).
static void DoRenderImage(){
    RenderWaitTextures();
    Viewport3D* vp = RenderView();
    int w = (int)(g_render.w + 0.5f); if (w < 1) w = 1;
    int h = (int)(g_render.h + 0.5f); if (h < 1) h = 1;
    int total = ActivePasses() * vp->NeededTiles(w, h); // 1 frame: PASES x TILES
    if (total <= 0) { Notify(T("Nothing to render: tick Final composite or a pass"), true); return; }
    ProgressStart(T("Rendering..."));
    ProgressWithCancel(true);
    int failed = 0;
    extern int CurrentFrame;
    PreparePrev(vp, w, h, CurrentFrame);   // (los vectores: el movimiento desde el cuadro anterior)
    RenderPassesFrame(vp, w, h, 0, total, failed);
    const bool canceled = ProgressCanceled();
    ProgressEnd();
    if (canceled) Notify(T("Render cancelled"), false);
    else if (failed == 0) Notify(T("Render saved!"), false);
    else             Notify(T("Error: could not save the render"), true);
}
// boton "Render Image": arma Path + File name; si el PNG (pase beauty) ya existe, pide confirmacion.
// harness: el boton "Render Image" sin confirmacion de sobrescritura (prueba del trazado de rayos a PNG)
void W3dHarnessRenderImage(){ if (ComputeRenderBase()) DoRenderImage(); }
// el PRIMER archivo que va a escribir el render (la composicion final o, sin ella, el primer pase tildado): el de la
// pregunta de "ya existe". "" = no hay nada que renderizar
static std::string RenderFirstFile(){
    if (RenderWithFinal()) return RenderFileNamePNG("");
    if (RenderPassVec()) return RenderFileNamePNG("vectors");
    if (RenderPassA()) return RenderFileNamePNG("alpha");
    if (RenderPassZ()) return RenderFileNamePNG("zbuffer");
    if (RenderPassN()) return RenderFileNamePNG("normal");
    return std::string();
}
static void ActionRenderImage(){
    if (!ComputeRenderBase()) return;
    if (RenderFirstFile().empty()) { Notify(T("Nothing to render: tick Final composite or a pass"), true); return; }
#ifndef W3D_SYMBIAN
    std::string beauty = RenderFirstFile(); // (con un formato de video, la imagen va en PNG)
    if (w3dFileSystem::FileExists(beauty)) {
        if (!confirmPopup) confirmPopup = new ConfirmPopup();
        confirmPopup->Open(std::string(T("The file \"")) + OnlyName(beauty) + T("\" already exists. Do you want to replace it?"), DoRenderImage);
        return;
    }
#endif
    DoRenderImage();
}

// "Render Animation": rendea la SECUENCIA de PNGs de StartFrame..EndFrame (loop del timeline). Cada frame evalua la
// animacion (esqueleto + transform de objetos) y guarda base_0001.png, base_0002.png, ... (RenderFileNamePNG usa
// CurrentFrame). Se restaura el frame al terminar.
// RANGO DEL RENDER (tarjeta Render): Inicio, Fin y FPS son LOS MISMOS de la escena / animacion activa (StartFrame,
// EndFrame, AnimFPS: los del timeline y la tarjeta Animacion). Cambiarlos en un lado los cambia en el otro. (Antes el
// render tenia un rango propio, 0 = el del timeline, y los campos se veian en cero: lo de los .w3d viejos se ignora.)
// Espejos float propios: cada campo se sincroniza con los globales salvo mientras se lo edita (SyncRenderGame)
static float g_renderStartF = 1.0f, g_renderEndF = 250.0f, g_renderFpsF = 30.0f;
static void ActionRenderStart(){ int v = (int)(g_renderStartF + 0.5f); if (v < 0) v = 0; AnimSetStart(v); g_redraw = true; }
static void ActionRenderEnd(){ int v = (int)(g_renderEndF + 0.5f); if (v < 1) v = 1; AnimSetEnd(v); g_redraw = true; }
static void ActionRenderFps(){ int f = (int)(g_renderFpsF + 0.5f); if (f < 1) f = 1; if (f > 120) f = 120; AnimSetFps(f); g_renderFpsF = (float)f; g_redraw = true; }

// el timeline en "Juego" (ver W3dRoots.h): un juego no tiene keyframes ni graba su pasado, asi que no hay
// animacion que renderizar. Solo Render Image (el cuadro actual); Render Animation queda en gris.
bool RenderIsGame(){ return ActiveAnimKind == 2 && AnimIsGame; }

#ifdef W3D_VIDEO_WEB
// EL VIDEO DE LA WEB (Render Animation a MP4): el codificador del navegador entrega los cuadros recien cuando el
// navegador recupera el control, asi que la secuencia no puede ir de corrido como en la PC (el navegador se congelaria
// con todos los cuadros esperando en memoria). Va de a unos cuadros por vuelta de su bucle (main.cpp llama a
// W3dWebRenderTick en vez de dibujar el editor; lo que hace el usuario se descarta mientras tanto): configurar el
// codificador, renderizar sin llenarle la cola, esperar a que entregue todo y armar el MP4 con su sonido
struct WebRenderVideo {
    bool active; int phase;   // 0 = configurando el codificador, 1 = renderizando, 2 = esperando los ultimos cuadros
    Viewport3D* vp; int w, h, f0, f1, f, saved, total, base, failed;
    bool canceled;          // (Cancelar / Escape: el video sale con los cuadros que se llegaron a hacer)
    double from; std::string path;
    RenderTemporalHistory taa;
};
static WebRenderVideo g_webRV;
bool W3dWebRenderInProgress() { return g_webRV.active; }
static void WebVideoEnd() {
    WebRenderVideo& t = g_webRV;
    extern int CurrentFrame; extern void ApplyAnimationObjects();
    const bool canceled = t.canceled || ProgressCanceled();
    bool ok = t.failed == 0 && g_webVidOk && W3dWebVideoState() == W3D_WEBVID_FINISHED;
    if (!ok && W3dWebVideoState() == W3D_WEBVID_FAILED) w3dLogfE("[render] el codificador del navegador fallo: %s", W3dWebVideoError().c_str());
    W3dWebVideoClose();
    // EL SONIDO: el WAV de la escena a AAC y a la pista del MP4 (si no se puede, el video sale igual, sin sonido)
    if (ok && !g_renderAudioTmp.empty()) {
        W3dAacEncoder cod; int freq = 0, can = 0;
        if (WebWavAac(g_renderAudioTmp, cod, freq, can)) {
            // (cancelado: el sonido dura lo que el video, como el -shortest de ffmpeg en la PC)
            long samples = cod.samples;
            const long ofVideo = (long)((double)g_webMp4.Frames() * freq / (g_webVidFps > 0 ? g_webVidFps : 24) + 0.5);
            if (canceled && ofVideo < samples) samples = ofVideo;
            g_webMp4.AudioAac(cod.asc, cod.data, cod.sizes, freq, can, AudioKbps(), cod.delay, samples);
        }
        else Notify(T("Could not encode the sound to AAC: the video has no sound"), true);
    }
    if (ok) {
        w3dLogf("[render] video de la web: %d cuadros de %dx%d -> %s", g_webMp4.Frames(), g_webVidW, g_webVidH, t.path.c_str());
        if (g_webMp4.Frames() == 0) ok = false;
        else if (!g_webMp4.Close()) { w3dLogfE("[render] el MP4 no se escribio: %s", g_webMp4.error.c_str()); ok = false; }
    }
    g_webMp4.Reset();
    std::vector<unsigned char>().swap(g_webYuv);
    if (!g_renderAudioTmp.empty()) { remove(g_renderAudioTmp.c_str()); g_renderAudioTmp.clear(); }
    g_renderSequenceVideo = false;
    t.active = false;
    t.taa.Reset();
    std::vector<unsigned char>().swap(t.taa.rgba);
    RTSequenceEnd();
    ProgressEnd();
    CurrentFrame = t.saved;
    ApplyAnimationObjects();   // (la escena vuelve al cuadro que estaba)
    if (ok) WebLower(t.path);
    if (canceled) Notify(T("Render cancelled"), false);   // (el video queda con lo que se llego a hacer)
    else if (ok) Notify(T("Animation rendered!"), false);
    else Notify(T("Error rendering animation"), true);
    g_redraw = true;
}
static void WebVideoBegin(Viewport3D* vp, int w, int h, int f0, int f1, int total, int saved) {
    WebRenderVideo& t = g_webRV;
    t.active = true; t.phase = 0; t.vp = vp; t.w = w; t.h = h; t.f0 = f0; t.f1 = f1; t.f = f0;
    t.saved = saved; t.total = total; t.base = 0; t.failed = 0; t.canceled = false;
    t.from = emscripten_get_now();
    t.path = RenderFileNamePNG("");   // (base.mp4)
    int a0, a1, fps; RenderRange(a0, a1, fps);
    const int scale = (int)g_render.pixelScale;
    if (w > (INT_MAX - 1) / scale || h > (INT_MAX - 1) / scale) { g_webVidOk = false; return; }
    g_webVidW = (w * scale + 1) & ~1; g_webVidH = (h * scale + 1) & ~1; g_webVidN = 0; g_webVidFps = fps; g_webVidOk = true;
    if (!g_webMp4.Open(t.path, W3D_MP4_H264, g_webVidW, g_webVidH, fps)) { g_webVidOk = false; return; }
    W3dWebVideoOpen(g_webVidW, g_webVidH, fps, PickedVideoKbps());
}
// UNA VUELTA del bucle del navegador con el video en curso. false = no hay ninguno (el editor sigue como siempre)
bool W3dWebRenderTick() {
    WebRenderVideo& t = g_webRV;
    if (!t.active) return false;
    extern int CurrentFrame; extern void ApplyAnimationObjects();
    WebVideoDrain();
    const int est = W3dWebVideoState();
    if (est == W3D_WEBVID_FAILED || !g_webVidOk) { WebVideoEnd(); return true; }
    if (t.phase == 0) {
        if (ProgressCanceled()) { t.canceled = true; WebVideoEnd(); return true; }   // (antes del primer cuadro)
        if (est != W3D_WEBVID_READY) {
            if (emscripten_get_now() - t.from > 20000.0) { w3dLogfE("[render] el codificador del navegador no respondio"); t.failed++; WebVideoEnd(); }
            return true;
        }
        t.phase = 1;
        PreparePrev(t.vp, t.w, t.h, t.f0);   // (los vectores del primer cuadro: desde f0-1)
        RTSequenceBegin();   // (el trazado arma la escena una vez: ver DoRenderAnimation)
    }
    if (t.phase == 1) {
        // unos cuadros por vuelta (hasta ~40 ms: el navegador respira y la barra avanza), sin llenarle la cola al
        // codificador: con mas de 2 esperando, se espera a la proxima vuelta
        const double t0 = emscripten_get_now();
        while (t.f <= t.f1 && g_webVidOk && W3dWebVideoQueue() <= 2) {
            ProgressFrame(t.f - t.f0 + 1, t.f1 - t.f0 + 1);   // "Cuadro N de M", lo que tarda cada uno y lo que falta
            if (ProgressCanceled()) { t.canceled = true; break; }
            CurrentFrame = t.f;
            ApplyAnimationObjects();
            t.base += RenderPassesFrame(t.vp, t.w, t.h, t.base, t.total, t.failed, &t.taa);
            t.f++;
            if (emscripten_get_now() - t0 > 40.0) break;
        }
        if (!g_webVidOk) { WebVideoEnd(); return true; }
        // (cancelado: el codificador entrega lo que tiene y el video sale con esos cuadros, como en la PC)
        if (t.f > t.f1 || t.canceled) { W3dWebVideoFinish(); t.phase = 2; }
        return true;
    }
    if (est == W3D_WEBVID_FINISHED) { WebVideoDrain(); WebVideoEnd(); }
    return true;
}
#endif // W3D_VIDEO_WEB

static void DoRenderAnimation(){
    if (RenderIsGame()) return;   // (el boton esta en gris: un juego no tiene animacion)
    if (IsAlphaVideoFormat(RenderFormat()) && !FormatOffered(RenderFormat())) {
        Notify(std::string(T("Video encoder unavailable")) + " (" + kRenderFormats[RenderFormat()] + ")", true);
        return;
    }
    RenderWaitTextures();
    Viewport3D* vp = RenderView();
    extern int CurrentFrame, StartFrame, EndFrame;
    extern void ApplyAnimationObjects();
    int w = (int)(g_render.w + 0.5f); if (w < 1) w = 1;
    int h = (int)(g_render.h + 0.5f); if (h < 1) h = 1;
    // el rango de la escena / animacion activa (el de la tarjeta Render)
    int f0 = StartFrame;
    int f1 = EndFrame;
    if (f1 < f0){ int t=f0; f0=f1; f1=t; }
    int nFrames = f1 - f0 + 1;
    // barra de progreso UNICA para TODA la secuencia: total = FRAMES x PASES x TILES. Cada imagen (frame+pase)
    // es una fraccion del total -> 50 frames x 2 pases = 100 imagenes, cada una ~1%. (Antes iba 0..100 por frame.)
    int total = nFrames * ActivePasses() * vp->NeededTiles(w, h);
    int saved = CurrentFrame;
    if (ActivePasses() == 0) { Notify(T("Nothing to render: tick Final composite or a pass"), true); return; }
    // MKV / MP4: un video por pase, con el ffmpeg de la maquina
    if (RenderFormat() >= 2) {
#ifdef W3D_VIDEO
#ifdef W3D_VIDEO_SYMBIAN
        if (!VideoAvailable()) { Notify(T("This phone has no video encoder for MP4"), true); return; }
#endif
#ifdef W3D_VIDEO_WEB
        if (!VideoAvailable()) { Notify(T("This browser cannot encode MP4 video"), true); return; }
#endif
        if (!VideoAvailable()) { Notify(T("MKV and MP4 need ffmpeg installed"), true); return; }
        // CON SONIDO (y la escena tiene sonidos): su audio primero, a un WAV que ffmpeg mete en el video
        g_renderAudioTmp.clear();
        if (g_render.sound && W3dSoundsInScene() > 0 && w3dEngine::W3dAudioRate() > 0) {
#ifdef W3D_VIDEO_FFMPEG
            if (RenderFormat() == RenderWebm && !WebmAudioEncoder()) {
                Notify(std::string(T("Video encoder unavailable")) + " (Opus / Vorbis)", true);
                return;
            }
#endif
            int a0, a1, afps; RenderRange(a0, a1, afps);
            g_renderAudioTmp = g_pendingRenderBase + ".audio.tmp.wav";
            if (!RenderAudioWav(g_renderAudioTmp, a0, a1, afps)) { remove(g_renderAudioTmp.c_str()); g_renderAudioTmp.clear(); Notify(T("Error rendering audio"), true); return; }
        }
        g_renderSequenceVideo = true;
#else
        Notify(T("MKV and MP4 need ffmpeg installed"), true); return;
#endif
    }
    ProgressStart(T("Rendering animation..."));
    ProgressWithCancel(true);
#ifdef W3D_VIDEO_WEB
    // la WEB: el codificador del navegador es asincronico; la secuencia sigue de a unos cuadros por vuelta del bucle
    if (g_renderSequenceVideo) { WebVideoBegin(vp, w, h, f0, f1, total, saved); return; }
#endif
    int failed = 0, base = 0;
    bool canceled = false;
    PreparePrev(vp, w, h, f0);   // (los vectores del primer cuadro: desde f0-1; los demas, del que se acaba de renderizar)
    RTSequenceBegin();   // (el trazado arma la escena una vez y despues solo renueva lo que se mueve)
    RenderTemporalHistory taa;
    for (int f = f0; f <= f1; f++){
        ProgressFrame(f - f0 + 1, nFrames);   // "Cuadro N de M", lo que tarda cada uno y lo que falta
        if (ProgressCanceled()) { canceled = true; break; }
        CurrentFrame = f;
        ApplyAnimationObjects(); // transform de objetos al frame f
        base += RenderPassesFrame(vp, w, h, base, total, failed, &taa);
    }
    RTSequenceEnd();
#ifdef W3D_VIDEO
    if (g_renderSequenceVideo) {
        VideosClose(failed); g_renderSequenceVideo = false;
        if (!g_renderAudioTmp.empty()) { remove(g_renderAudioTmp.c_str()); g_renderAudioTmp.clear(); }
    }
#endif
    if (ProgressCanceled()) canceled = true;
    ProgressEnd();
    CurrentFrame = saved;
    ApplyAnimationObjects(); // volver la escena al frame que estaba
    if (canceled)        Notify(T("Render cancelled"), false);   // (el video queda con lo que se llego a hacer)
    else if (failed == 0) Notify(T("Animation rendered!"), false);
    else                  Notify(T("Error rendering animation"), true);
    g_redraw = true;
}
static void ActionRenderAnimation(){
    if (!ComputeRenderBase()) return;
    // UN VIDEO que ya existe: preguntar antes de pisarlo (Si = se reemplaza; Cancelar = nada)
    if (RenderFormat() >= 2 && !RenderIsGame()) {
        const std::string video = g_pendingRenderBase + kRenderExtensions[RenderFormat()];
        if (w3dFileSystem::FileExists(video)) {
            if (!confirmPopup) confirmPopup = new ConfirmPopup();
            confirmPopup->Open(std::string(T("The video \"")) + OnlyName(video) + T("\" already exists. Do you want to replace it?"), DoRenderAnimation);
            return;
        }
    }
    DoRenderAnimation();
}
// "whisk3d --open x.w3d --render-animation" (o --render-image): renderiza al abrir, con la tarjeta Render del proyecto
// (tamanio, formato, sonido, carpeta), sin preguntar si pisa el archivo. En un telefono
// sin pantalla a mano es la forma de lanzarlo por adb (platform/android-viejo: el extra "args" del intent)
void W3dRenderAtStart(bool animation){
    if (!ComputeRenderBase()) return;
    if (!animation) { if (RenderFirstFile().empty()) { Notify(T("Nothing to render: tick Final composite or a pass"), true); return; } DoRenderImage(); return; }
    if (RenderIsGame()) { Notify(T("A game has no animation to render"), true); return; }
    DoRenderAnimation();
}
// los atajos F12 / Ctrl+F12 (app/W3dShortcuts.cpp): lo mismo que los botones, con o sin panel de Propiedades (las opciones
// del render son de g_render; antes hacia falta un panel ACTIVO y recien abierto el editor no habia ninguno)
void W3dShortcutRender(bool animation){
    if (animation) {
        if (RenderIsGame()) { Notify(T("A game has no animation to render"), true); return; }
        ActionRenderAnimation();
    } else ActionRenderImage();
}

// la tarjeta Render en un JUEGO (timeline en "Juego"): no hay animacion que renderizar, asi que no hay rango
// (Inicio/Fin se ocultan) y Render Animation queda en gris; solo Render Image. Fuera del juego, el rango de la escena /
// animacion activa: Inicio, Fin y FPS siguen a StartFrame, EndFrame y AnimFPS (salvo el campo que se esta editando)
void SyncRenderGame(Properties* P){
    if (!P || !P->propRenderStart || !P->propRenderEnd) return;
    extern int StartFrame, EndFrame, AnimFPS;
    if (g_propFloatEditing != P->propRenderStart) g_renderStartF = (float)StartFrame;
    if (g_propFloatEditing != P->propRenderEnd) g_renderEndF = (float)EndFrame;
    if (P->propRenderFps && g_propFloatEditing != P->propRenderFps) g_renderFpsF = (float)AnimFPS;
    const bool game = RenderIsGame();
    float* vStart = game ? NULL : &g_renderStartF;
    float* vEnd   = game ? NULL : &g_renderEndF;
    if (P->propRenderStart->value != vStart || P->propRenderEnd->value != vEnd) {
        P->propRenderStart->value = vStart; P->propRenderEnd->value = vEnd;
        PropsLayoutDirty(); g_redraw = true;
    }
    if (game && P->propBtnAnimRender && !P->propBtnAnimRender->gray) {
        P->propBtnAnimRender->gray = true;
        PropsLayoutDirty(); g_redraw = true;
    }
}

// ---- EL FONDO del render (tarjeta Render): color o textura 360 ----
static void BackgroundChange() { RTInvalidate(); PropsLayoutDirty(); g_redraw = true; }
static void ActionBackgroundRot() { BackgroundChange(); }
static void ActionBackgroundMode() { g_renderBgMode = g_renderBgMode == 1 ? 0 : 1; BackgroundChange(); }
static PopupMenu* MenuTexturesBackground = NULL;
static void BackgroundPickedTexture(const std::string& picked) {
    const std::string path = W3dLoadExternal(picked);   // (cargar de afuera = queda afuera, externo)
    Texture* t = TextureTake(path);
    if (!t) { Notify(T("The texture couldn't be loaded"), true); return; }
    W3dBackgroundSetTexture(t);
    TextureRelease(t);   // (la lista del fondo retuvo la suya)
    g_renderBgMode = 1;
    BackgroundChange();
}
static void ActionTexturePickedBackground(int id) {
    if (OpenIndexedTextureSource(id, ActionTexturePickedBackground)) return;
    if (id == SourceValue) { ActionBackgroundMode(); return; }
    if (id == 0) { g_renderBgTex = NULL; BackgroundChange(); return; }
    if (id == 1) { OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .hdr", BackgroundPickedTexture); return; }
    const size_t i = 5 + (size_t)(id - 2);
    if (i < Textures.size()) { W3dBackgroundSetTexture(Textures[i]); g_renderBgMode = 1; BackgroundChange(); }
}
static void ActionMainBackground() {
    if (!PropsActive || !PropsActive->propRenderBg) return;
    Button* b = PropsActive->propRenderBg->button;
    if (g_renderBgMode != 1) {   // el COLOR: su selector
        if (!colorPicker) colorPicker = new ColorPicker();
        colorPicker->Open(g_renderBg, b->sx, b->sy + b->height);
        return;
    }
    // la TEXTURA 360: ninguna, cargar una, o una de las que ya estan
    if (!MenuTexturesBackground) { MenuTexturesBackground = new PopupMenu(); MenuTexturesBackground->action = ActionTexturePickedBackground; }
    MenuTexturesBackground->Clear();
    PickerGrid(MenuTexturesBackground);
    MenuTexturesBackground->Add(T("Color"), SourceValue, IconType::number);
    MenuTexturesBackground->Add(T("None"), 0, IconType::close);
    AddTextureSources(MenuTexturesBackground, 1);
    for (size_t i = 5; i < Textures.size(); i++) {
        MenuItem* it = MenuTexturesBackground->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
        if (it && Textures[i] == g_renderBgTex) it->green = true;
    }
    PropsOpenMenuUnderButton(MenuTexturesBackground, b);
}

bool PropsIsBackgroundTextureMenu(const PopupMenu* menu) {
    return menu && menu == MenuTexturesBackground;
}

// cada cuadro: el boton del fondo (el color o el nombre de la textura, el icono del boton de la derecha) y las filas de
// la rotacion (solo con textura). Sigue a la animacion, a un Ctrl+Z y al abrir otro proyecto
void SyncBackground(Properties* p) {
    if (!p || !p->propRenderBg) return;
    PropButton* b = p->propRenderBg;
    const bool tex = g_renderBgMode == 1;
    VisibleIfChanges(b->extras[0], !tex);
    b->button->dropdown = tex; b->button->caretMenu = tex;
    b->button->fill = tex ? NULL : g_renderBg;
    const std::string t = tex ? (g_renderBgTex ? TextureName(g_renderBgTex) : std::string(T("None"))) : std::string();
    if (b->button->text != t) { b->button->text = t; g_redraw = true; }
    for (int k = 0; k < 3; k++) {
        float* want = tex ? &g_renderBgRot[k] : NULL;
        if (p->propRenderBgRot[k] && p->propRenderBgRot[k]->value != want) { p->propRenderBgRot[k]->value = want; PropsLayoutDirty(); }
    }
    // (la luz del fondo: sigue al proyecto abierto, menos mientras se edita)
    if (p->propRenderLightBackground && g_propFloatEditing != p->propRenderLightBackground) gLightBackgroundPct = g_renderLightBackground * 100.0f;
}

void Properties::BuildRenderGroups() {
    propRender = new GroupPropertie(T("Render"));
    propRender->valueWidth = 0.62f; // columna de valor ANCHA (paths)
    // salida partida en dos campos: Path (carpeta) + File name (nombre.png).
    propRenderPath = new PropText(T("Path"), RenderFolder());
    propRender->properties.push_back(propRenderPath);
    PropButton* browseRender = new PropButton(T("Browse render folder"));
    browseRender->action = ActionBrowseRender;
    propRender->properties.push_back(browseRender);
    propRenderOutput = new PropText(T("Name"), g_render.name);
    propRender->properties.push_back(propRenderOutput);
    // resolucion editable. Puede ser MAYOR que la ventana: se rinde por tiles.
    g_renderAspect = g_render.w / g_render.h; // arranca con el aspecto por defecto
    propRenderW = new PropFloat(T("Width"));
    propRenderW->SetRange(1.0f, 8192.0f); propRenderW->integer = true;
    propRenderW->fineStep = 1.0f; propRenderW->thickStep = 16.0f; propRenderW->dragStep = 1.0f;
    propRenderW->value = &g_render.w; propRenderW->onChange = UpdateAspectRender; // geometria de camaras responsive
    propRender->properties.push_back(propRenderW);
    propRenderH = new PropFloat(T("Height"));
    propRenderH->SetRange(1.0f, 8192.0f); propRenderH->integer = true;
    propRenderH->fineStep = 1.0f; propRenderH->thickStep = 16.0f; propRenderH->dragStep = 1.0f;
    propRenderH->value = &g_render.h; propRenderH->onChange = UpdateAspectRender;
    propRender->properties.push_back(propRenderH);
    PropFloat* pixelScale = new PropFloat(T("Pixelate render"));
    pixelScale->SetRange(1, 6);
    pixelScale->integer = true;
    pixelScale->fineStep = pixelScale->thickStep = pixelScale->dragStep = 1;
    pixelScale->value = &g_render.pixelScale;
    pixelScale->onChange = PixelScaleChanged;
    propRender->properties.push_back(pixelScale);
    // el ANTIALIASING del render rasterizado (no / 2x / 3x / 4x: supermuestreo)
    propRenderAntialias = new PropButton(T("Antialiasing"));
    propRenderAntialias->withLabel = true;
    propRenderAntialias->button->dropdown = true;
    propRenderAntialias->action = ActionMenuAntialias;
    propRenderAntialias->inColumn = true;
    propRender->properties.push_back(propRenderAntialias);
    // el FORMATO: PNG, JPG y (con el ffmpeg de la maquina) los videos MKV y MP4 de Render Animation; la CALIDAD, del
    // JPG y de los videos (100 = sin perdida)
    propRenderFormat = new PropButton(T("Format"));
    propRenderFormat->withLabel = true;
    propRenderFormat->button->dropdown = true;
    propRenderFormat->action = ActionMenuRenderFormat;
    propRenderFormat->inColumn = true;   // (alineado con Nombre y Ancho: misma columna, mismo ancho)
    propRender->properties.push_back(propRenderFormat);
    propRenderQuality = new PropFloat(T("Quality"));
    propRenderQuality->SetRange(1.0f, 100.0f); propRenderQuality->integer = true;
    propRenderQuality->fineStep = 1.0f; propRenderQuality->thickStep = 10.0f; propRenderQuality->dragStep = 1.0f;
    propRenderQuality->value = NULL;   // (solo JPG: RenderRowsFormat)
    propRender->properties.push_back(propRenderQuality);
    // EL VIDEO: el codec (H.264 / MPEG-4: los que tiene la maquina) y el bitrate (solo con MKV / MP4)
    propRenderVideoCodec = new PropButton(T("Codec"));
    propRenderVideoCodec->withLabel = true;
    propRenderVideoCodec->button->dropdown = true;
    propRenderVideoCodec->action = ActionMenuVideoCodec;
    propRenderVideoCodec->inColumn = true;
    propRenderVideoCodec->hidden = true;
    propRender->properties.push_back(propRenderVideoCodec);
    propRenderVideoKbps = new PropFloat(T("Video bitrate"));   // (en kbps)
    propRenderVideoKbps->SetRange(64.0f, 100000.0f); propRenderVideoKbps->integer = true;
    propRenderVideoKbps->fineStep = 50.0f; propRenderVideoKbps->thickStep = 500.0f; propRenderVideoKbps->dragStep = 10.0f;
    propRenderVideoKbps->value = NULL;
    propRender->properties.push_back(propRenderVideoKbps);
    // un VIDEO puede llevar el AUDIO de la escena (los objetos Sonido, tambien los 3D, con la camara de oyente)
    propRenderSound = new PropBool(T("With sound")); propRenderSound->value = NULL;   // (solo video)
    propRender->properties.push_back(propRenderSound);
    // EL AUDIO DE LA ESCENA: el formato (WAV; FLAC, MP3, AAC y Opus con el ffmpeg de la maquina) y el bitrate (justo
    // debajo de "Con sonido") valen para el sonido de los videos y para "Renderizar audio" (el rango del render, a un
    // archivo). En el telefono: WAV o AAC; el sonido de su MP4 va siempre en AAC
    propRenderAudioFmt = new PropButton(T("Audio"));   // (el formato del audio)
    propRenderAudioFmt->withLabel = true;
    propRenderAudioFmt->button->dropdown = true;
    propRenderAudioFmt->action = ActionMenuAudioFormat;
    propRenderAudioFmt->inColumn = true;   // (alineado con el Bitrate de abajo)
    propRender->properties.push_back(propRenderAudioFmt);
    propRenderAudioKbps = new PropFloat(T("Bitrate"));   // (del audio, en kbps)
    propRenderAudioKbps->SetRange(32.0f, 512.0f); propRenderAudioKbps->integer = true;
    propRenderAudioKbps->fineStep = 8.0f; propRenderAudioKbps->thickStep = 32.0f; propRenderAudioKbps->dragStep = 1.0f;
    propRender->properties.push_back(propRenderAudioKbps);
    // (el FPS de reproduccion se movio a la tarjeta Animation, junto a Start/End)
    // pases EXTRA a exportar (el beauty/render siempre se guarda). Nombre: base_zbuffer_0001.png, etc.
    propRenderZbuffer = new PropBool(T("Z-Buffer")); propRenderZbuffer->value = &g_render.zbuffer;
    propRender->properties.push_back(propRenderZbuffer);
    propRenderNormal = new PropBool(T("Normal")); propRenderNormal->value = &g_render.normal;
    propRender->properties.push_back(propRenderNormal);
    propRenderAlpha = new PropBool(T("Alpha")); propRenderAlpha->value = &g_render.alpha;
    propRender->properties.push_back(propRenderAlpha);
    // VECTORES DE MOVIMIENTO (base_vectores_0001.png) y DESENFOQUE DE MOVIMIENTO del beauty, con su obturador (0..1)
    propRenderVectors = new PropBool(T("Motion vectors")); propRenderVectors->value = &g_render.vectors;
    propRender->properties.push_back(propRenderVectors);
    // TRAZADO DE RAYOS por CPU (render/RayTracer): apagado por defecto. Con el tilde aparecen los rayos de sombra por
    // luz, las muestras por pixel (bajas) y los pases hasta "done" (16). Las filas se ocultan (value NULL) si esta apagado.
    propRT = new PropBool(T("Ray Tracing")); propRT->value = &g_rt.on; propRT->onChange = ActionRTToggle;
    propRender->properties.push_back(propRT);
    // el DESENFOQUE DE MOVIMIENTO por trazado: el obturador 0.01..1 y donde cae en el cuadro
    propRTBlur = new PropBool(T("Motion blur"));
    propRTBlur->onChange = ActionRTBlur;
    propRender->properties.push_back(propRTBlur);
    propRTShutter = new PropFloat(T("Shutter")); propRTShutter->SetRange(0.01f, 1.0f);
    propRTShutter->fineStep = 0.05f; propRTShutter->thickStep = 0.25f; propRTShutter->dragStep = 0.01f;
    propRTShutter->value = NULL;   // (la fila solo con el tilde puesto)
    propRTShutter->onChange = RTInvalidate;
    propRender->properties.push_back(propRTShutter);
    propRTObtPos = new PropButton(T("Position"));   // (debajo de "Shutter": la posicion del obturador)
    propRTObtPos->withLabel = true;
    propRTObtPos->button->dropdown = true;
    propRTObtPos->action = ActionMenuRTObtPos;
    propRTObtPos->hidden = true;
    propRender->properties.push_back(propRTObtPos);
    propRTRays = new PropFloat(T("Rays")); propRTRays->SetRange(1.0f, 64.0f); propRTRays->integer = true;
    propRTRays->fineStep = 1.0f; propRTRays->thickStep = 4.0f; propRTRays->dragStep = 1.0f; propRTRays->onChange = ActionRTValues;
    propRender->properties.push_back(propRTRays);
    propRTSamples = new PropFloat(T("Samples")); propRTSamples->SetRange(1.0f, 16.0f); propRTSamples->integer = true;
    propRTSamples->fineStep = 1.0f; propRTSamples->thickStep = 2.0f; propRTSamples->dragStep = 1.0f; propRTSamples->onChange = ActionRTValues;
    propRender->properties.push_back(propRTSamples);
    propRTPasses = new PropFloat(T("Passes")); propRTPasses->SetRange(1.0f, 1024.0f); propRTPasses->integer = true;
    propRTPasses->fineStep = 1.0f; propRTPasses->thickStep = 8.0f; propRTPasses->dragStep = 1.0f; propRTPasses->onChange = ActionRTValues;
    propRender->properties.push_back(propRTPasses);
    propRTLayers = new PropFloat(T("Transparency layers")); propRTLayers->SetRange(1.0f, 64.0f); propRTLayers->integer = true;
    propRTLayers->fineStep = 1.0f; propRTLayers->thickStep = 4.0f; propRTLayers->dragStep = 1.0f; propRTLayers->onChange = ActionRTValues;
    propRender->properties.push_back(propRTLayers);
    // los REBOTES DE LA LUZ: 0 (de fabrica) = solo la luz directa; con mas, la luz rebota en varias superficies antes
    // de ir a la luz (cada rebote suma ruido: hacen falta mas pases)
    propRTBounces = new PropFloat(T("Light bounces")); propRTBounces->SetRange(0.0f, 8.0f); propRTBounces->integer = true;
    propRTBounces->fineStep = 1.0f; propRTBounces->thickStep = 1.0f; propRTBounces->dragStep = 1.0f; propRTBounces->onChange = ActionRTValues;
    propRender->properties.push_back(propRTBounces);
    propRTScale = new PropButton(T("Upscaling"));
    propRTScale->withLabel = true;
    propRTScale->button->dropdown = true;
    propRTScale->action = ActionMenuRTScale;
    propRTScale->inColumn = true;   // (alineado con los numeros de la tarjeta)
    propRender->properties.push_back(propRTScale);
    propRTUpscaler = new PropButton(T("Upscaler"));
    propRTUpscaler->withLabel = true;
    propRTUpscaler->button->dropdown = true;
    propRTUpscaler->action = ActionMenuRTUpscaler;
    propRTUpscaler->hidden = true;
    propRender->properties.push_back(propRTUpscaler);
    propRTOnlyFinal = new PropBool(T("Only the final image"));
    propRTOnlyFinal->onChange = ActionRTOnlyFinal;
    propRender->properties.push_back(propRTOnlyFinal);
    propRTSeed = new PropBool(T("New noise each image"));   // (prendido de fabrica)
    propRTSeed->onChange = RTInvalidate;
    propRender->properties.push_back(propRTSeed);
    propRTGpu = new PropButton(T("Device"));
    propRTGpu->withLabel = true;
    propRTGpu->button->dropdown = true;
    propRTGpu->action = ActionMenuRTGpu;
    propRender->properties.push_back(propRTGpu);
    propRTDenoiser = new PropButton(T("Denoiser"));
    propRTDenoiser->withLabel = true;
    propRTDenoiser->button->dropdown = true;
    propRTDenoiser->action = ActionMenuDenoiser;
    propRender->properties.push_back(propRTDenoiser);
    RTRowsPanel(this); // bindea (o esconde) las filas segun el estado inicial
    // EL FONDO del render (la vista Render, el render a archivo y el trazado de rayos): un COLOR o una TEXTURA 360
    // (equirectangular), con el boton de la derecha, como un mapa del material. Con textura, su ROTACION. Todo se anima:
    // el rombo del fondo keyea el color y QUE fondo es; los de la rotacion, cada eje (las curvas son de la coleccion)
    propRender->reserveKeyBtn = true;
    propRenderBg = new PropButton(T("Background"));
    propRenderBg->withLabel = true;
    propRenderBg->AddExtra(IconType::number, ActionBackgroundMode, "Color / Texture");
    propRenderBg->action = ActionMainBackground;
    propRenderBg->animProp = AnimBackground; propRenderBg->animComp = AnimX;
    propRender->properties.push_back(propRenderBg);
    { const char* axes[3] = { "Rotation X", "Y", "Z" };
      for (int k = 0; k < 3; k++) {
          PropFloat* pr = new PropFloat(T(axes[k]), "\xC2\xB0");
          pr->value = &g_renderBgRot[k];
          pr->fineStep = 1.0f; pr->thickStep = 15.0f; pr->dragStep = 1.0f;
          pr->onChange = ActionBackgroundRot;
          pr->animProp = AnimBackgroundRot; pr->animComp = AnimX + k;
          pr->value = NULL;   // (se ve solo con textura: SyncBackground)
          propRenderBgRot[k] = pr;
          propRender->properties.push_back(pr);
      } }
    // LA LUZ DEL FONDO: el fondo es la luz ambiente (el color, o la irradiancia del 360) por este factor
    propRenderLightBackground = new PropFloat(T("Background light"), "%");
    propRenderLightBackground->SetRange(0.0f, 200.0f);
    propRenderLightBackground->integer = true;
    propRenderLightBackground->fineStep = 1.0f; propRenderLightBackground->thickStep = 10.0f; propRenderLightBackground->dragStep = 0.5f;
    propRenderLightBackground->onChange = ActionLightBackground;
    propRenderLightBackground->value = &gLightBackgroundPct;
    propRender->properties.push_back(propRenderLightBackground);
    // MIPMAPPING del PROYECTO: el estado vigente (el .w3d lo declara en su cabecera y
    // SaveW3D escribe `mipmaps: false` si esta apagado). ActualizarPropiedades lo
    // sincroniza con MipmapsGlobal al cambiar de proyecto.
    { PropBool* pm = new PropBool(T("Mipmaps"));
      g_renderMipmaps = w3dEngine::MipmapsGlobal();
      pm->value = &g_renderMipmaps;
      pm->onChange = ActionMipmapsProject;
      propRender->properties.push_back(pm); }
    // TEXTURAS DE 16 BITS: apagado = solo las que entran sin perdida; prendido = siempre (la mitad de memoria)
    { PropBool* pt = new PropBool(T("16-bit textures"));
      g_renderTex16 = w3dEngine::Textures16Always();
      pt->value = &g_renderTex16;
      pt->onChange = ActionTex16Project;
      propRender->properties.push_back(pt); }
    // MALLAS SOLO EN GPU: las mallas que solo dibujan rutinas no guardan otra copia en RAM (la mitad en el N95)
    { PropBool* pg = new PropBool(T("GPU-only meshes"));
      g_renderMeshesOnlyGPU = W3dMeshesOnlyGPUActive();
      pg->value = &g_renderMeshesOnlyGPU;
      pg->onChange = ActionMeshesOnlyGPU;
      propRender->properties.push_back(pg); }
    // LA COMPOSICION FINAL (la imagen de la escena, el "beauty"): sin el tilde solo se guardan los pases. Con el:
    // con ALFA (PNG RGBA: el alfa sale del pase de alfa) y con el POSTPROCESADO (los objetos Postproceso)
    propRenderFinal = new PropBool(T("Final composite")); propRenderFinal->value = &g_render.final;
    propRenderFinal->onChange = ActionRenderFinal;
    propRender->properties.push_back(propRenderFinal);
    propRenderFinalAlpha = new PropBool(T("With alpha (RGBA)")); propRenderFinalAlpha->value = NULL;
    propRender->properties.push_back(propRenderFinalAlpha);
    propRenderPost = new PropBool(T("Post Processing")); propRenderPost->value = NULL;
    propRender->properties.push_back(propRenderPost);
    RenderRowsFormat(this);
    // la SECUENCIA: el rango y los fps de la escena / animacion activa (los mismos del timeline y de la tarjeta
    // Animacion: cambiar uno cambia el otro)
    propRenderStart = new PropFloat(T("Start"));
    propRenderStart->SetRange(0.0f, 100000.0f); propRenderStart->integer = true; propRenderStart->value = &g_renderStartF;
    propRenderStart->fineStep = 1; propRenderStart->thickStep = 10; propRenderStart->dragStep = 1; propRenderStart->onChange = ActionRenderStart;
    propRender->properties.push_back(propRenderStart);
    propRenderEnd = new PropFloat(T("End"));
    propRenderEnd->SetRange(1.0f, 100000.0f); propRenderEnd->integer = true; propRenderEnd->value = &g_renderEndF;
    propRenderEnd->fineStep = 1; propRenderEnd->thickStep = 10; propRenderEnd->dragStep = 1; propRenderEnd->onChange = ActionRenderEnd;
    propRender->properties.push_back(propRenderEnd);
    propRenderFps = new PropFloat(T("FPS"));
    propRenderFps->SetRange(1.0f, 120.0f); propRenderFps->integer = true; propRenderFps->value = &g_renderFpsF;
    propRenderFps->fineStep = 1; propRenderFps->thickStep = 5; propRenderFps->dragStep = 1; propRenderFps->onChange = ActionRenderFps;
    propRender->properties.push_back(propRenderFps);
    GroupProperties.push_back(propRender);
    PropsShadowsBuild(this);   // LAS SOMBRAS EN TIEMPO REAL, debajo de la tarjeta Render (PropsShadows.cpp)

    propPSX = new GroupPropertie("PSX");
    PropFloat* snap = new PropFloat(T("PSX snap"));
    snap->SetRange(0.0f, 32.0f);
    snap->fineStep = 0.05f;
    snap->thickStep = 0.25f;
    snap->dragStep = 0.01f;
    snap->value = &g_render.psxSnap;
    snap->onBeforeChange = BeforePSXChange;
    propPSX->properties.push_back(snap);

    PropBool* dithering = new PropBool(T("Dithering"));
    dithering->value = &g_render.psxDithering;
    dithering->onBeforeChange = BeforePSXChange;
    propPSX->properties.push_back(dithering);
    PropBool* affine = new PropBool(T("Affine textures"));
    affine->value = &g_render.psxAffineTextures;
    affine->onBeforeChange = BeforePSXChange;
    propPSX->properties.push_back(affine);
    PropBool* correction = propPSXCorrection = new PropBool(T("Adaptive texture correction"));
    correction->value = &g_render.psxTextureCorrection;
    correction->onBeforeChange = BeforePSXChange;
    propPSX->properties.push_back(correction);
    GroupProperties.push_back(propPSX);

    // tarjeta "Post Processing" (debajo de Render): la pila de efectos de la vista Rendered y del render a archivo
    propPost = new GroupPropertie(T("Post Processing"));
    propPostOn = new PropBool(T("Post Processing")); propPostOn->value = NULL; propPostOn->onChange = ActionPostChange;   // (PostRowsPanel)
    propPost->properties.push_back(propPostOn);
    propPostCPU = new PropLabel(T("Done by CPU on this graphics backend (slow)"), true);   // (GLES 1.1: sin shaders)
    propPostCPU->hidden = true;
    propPost->properties.push_back(propPostCPU);
    // LA LISTA DE EFECTOS, IGUAL que la de las capas de material: subir / bajar / opciones al costado, el tacho en cada
    // fila, su menu (click derecho, mantener el dedo, el OK mantenido o la derecha en el telefono) y arrastrar para
    // reordenar. Abajo, "Agregar" (como "Nuevo material"). Antes eran dos filas de botones aparte
    propListPost = new PropListMeshParts(T("Effects"));
    propListPost->mode = 15;
    propListPost->SetCollectionActions(ActionPostUpload, ActionPostLower, ActionRemovePost, ActionMenuAddPost);
    propPost->properties.push_back(propListPost);
    propRowPost = new PropButtonRow();
    { Button* b = propRowPost->Add(T("Add"), ActionMenuAddPost); if (b) { b->dropdown = true; b->visible = false; } }
    propPost->properties.push_back(propRowPost);
    propRowPostMove = NULL;
    propPostActive = new PropBool(T("Enabled")); propPostActive->onChange = ActionPostChange;
    propPost->properties.push_back(propPostActive);
    // GRANO
    propCavitySpace = new PropButton(T("Type"));
    propCavitySpace->withLabel = true;
    propCavitySpace->button->dropdown = true;
    propCavitySpace->action = MenuCavitySpace;
    propPost->properties.push_back(propCavitySpace);
    propCavityRidge = new PropFloat("Ridge");
    propCavityValley = new PropFloat("Valley");
    PropFloat* amounts[] = {propCavityRidge, propCavityValley};
    for (int i = 0; i < 2; ++i) {
      amounts[i]->SetRange(0, 2.5f);
      amounts[i]->fineStep = .05f;
      amounts[i]->dragStep = .01f;
      propPost->properties.push_back(amounts[i]);
    }
    propPostGrainInt = new PropFloat(T("Intensity")); propPostGrainInt->SetRange(0.0f, 1.0f);
    propPostGrainInt->fineStep = 0.01f; propPostGrainInt->thickStep = 0.1f; propPostGrainInt->dragStep = 0.005f;
    propPost->properties.push_back(propPostGrainInt);
    propPostGrainSize = new PropFloat(T("Grain size")); propPostGrainSize->SetRange(1.0f, 8.0f); propPostGrainSize->integer = true;
    propPostGrainSize->fineStep = 1.0f; propPostGrainSize->thickStep = 1.0f; propPostGrainSize->dragStep = 1.0f;
    propPost->properties.push_back(propPostGrainSize);
    propPostGrainColor = new PropBool(T("Colored grain"));
    propPost->properties.push_back(propPostGrainColor);
    // DESENFOQUE DE CAMPO
    propPostFocusCam = new PropBool(T("Use camera focus")); propPostFocusCam->onChange = ActionPostChange;
    propPost->properties.push_back(propPostFocusCam);
    propPostFocusDist = new PropFloat(T("Focus distance")); propPostFocusDist->SetRange(0.01f, 10000.0f);
    propPostFocusDist->fineStep = 0.1f; propPostFocusDist->thickStep = 1.0f; propPostFocusDist->dragStep = 0.05f; propPostFocusDist->unit = "m";
    propPost->properties.push_back(propPostFocusDist);
    propPostFocusRange = new PropFloat(T("Sharp range")); propPostFocusRange->SetRange(0.01f, 1000.0f);
    propPostFocusRange->fineStep = 0.1f; propPostFocusRange->thickStep = 1.0f; propPostFocusRange->dragStep = 0.05f; propPostFocusRange->unit = "m";
    propPost->properties.push_back(propPostFocusRange);
    propPostFocusBlur = new PropFloat(T("Blur")); propPostFocusBlur->SetRange(0.0f, 10.0f);
    propPostFocusBlur->fineStep = 0.1f; propPostFocusBlur->thickStep = 1.0f; propPostFocusBlur->dragStep = 0.05f; propPostFocusBlur->unit = "%";
    propPost->properties.push_back(propPostFocusBlur);
    // DESENFOQUE DE MOVIMIENTO
    propPostMovObt = new PropFloat(T("Shutter")); propPostMovObt->SetRange(0.0f, 1.0f);
    propPostMovObt->fineStep = 0.05f; propPostMovObt->thickStep = 0.25f; propPostMovObt->dragStep = 0.01f;
    propPost->properties.push_back(propPostMovObt);
    // BLOOM: intensidad, umbral, rodilla suave, tope, difusion, relacion anamorfica + el tinte + el modo rapido
    {
        struct Row { const char* name; float mn, mx, fine, thick, drag; };
        static const Row kF[6] = {
            { "Intensity",        0.0f, 10.0f, 0.05f, 0.5f, 0.01f },
            { "Threshold",        0.0f,  1.0f, 0.01f, 0.1f, 0.005f },
            { "Soft Knee",        0.0f,  1.0f, 0.01f, 0.1f, 0.005f },
            { "Clamp",            0.0f,  1.0f, 0.01f, 0.1f, 0.005f },
            { "Diffusion",        1.0f, 10.0f, 0.1f,  1.0f, 0.05f },
            { "Anamorphic Ratio", -1.0f, 1.0f, 0.01f, 0.1f, 0.005f } };
        for (int k = 0; k < 6; k++) {
            propPostBloom[k] = new PropFloat(T(kF[k].name)); propPostBloom[k]->SetRange(kF[k].mn, kF[k].mx);
            propPostBloom[k]->fineStep = kF[k].fine; propPostBloom[k]->thickStep = kF[k].thick; propPostBloom[k]->dragStep = kF[k].drag;
            propPostBloom[k]->value = NULL;
            propPost->properties.push_back(propPostBloom[k]);
        }
        propPostBloomColor = new PropColor(T("Color")); propPostBloomColor->value = NULL;
        propPost->properties.push_back(propPostBloomColor);
        propPostFastBloom = new PropBool(T("Simplify in viewport"));
        propPost->properties.push_back(propPostFastBloom);
    }
    propPostColorFactor = new PropFloat(T("Factor"));
    propPostColorFactor->SetRange(0.0f, 1.0f);
    propPostColorFactor->fineStep = propPostColorFactor->dragStep = 0.01f;
    propPostColorFactor->thickStep = 0.1f;
    propPost->properties.push_back(propPostColorFactor);
    BuildPostColorPanel(*this, *propPost);
    GroupProperties.push_back(propPost);
    PostRowsPanel(this);
    // LOS TRES BOTONES juntos, abajo de todo: Renderizar Imagen, Renderizar Animacion (la secuencia es del RENDER) y
    // Renderizar audio
    PropButton* pbRenderImg = new PropButton(T("Render Image"), IconType::photo); // foto: renderiza una imagen
    pbRenderImg->action = ActionRenderImage;
    propRender->properties.push_back(pbRenderImg);
    propBtnAnimRender = new PropButton(T("Render Animation"), IconType::camera);
    propBtnAnimRender->action = ActionRenderAnimation;
    propRender->properties.push_back(propBtnAnimRender);
    { PropButton* pa = new PropButton(T("Render Audio"), IconType::sound); pa->action = ActionRenderAudio; propRender->properties.push_back(pa); }
    RenderRowsFormat(this);
}

void Properties::BuildExportGroup() {
    propExport = new GroupPropertie(T("Export"));
    propExport->valueWidth = 0.62f;
    // dropdown de FORMATO (arriba de todo): OBJ / FBX / glTF / GLB. La etiqueta muestra el formato activo.
    propExportFormat = new PropButton(FormatName(exportFormat), IconType::mesh);
    propExportFormat->button->dropdown = true;
    propExportFormat->button->caretMenu = true; // flechita: es un selector de formato
    propExportFormat->action = ActionMenuExportFormat;
    propExport->properties.push_back(propExportFormat);
    PropBool* pbSel = new PropBool(T("Selected only"));
    pbSel->value = &exportSelectedOnly;
    propExport->properties.push_back(pbSel);
    propExportCompress=new PropBool(T("Meshopt compression"));
    propExportCompress->value = (exportFormat == 2 || exportFormat == 3) ? &exportCompress : NULL;
    propExport->properties.push_back(propExportCompress);
    PropBool* pbMods = new PropBool(T("Apply Modifiers")); // OBJ: ON = exporta la malla generada por los modificadores
    pbMods->value = &exportApplyModifiers;
    propExport->properties.push_back(pbMods);
    PropBool* pbXf = new PropBool(T("Apply Transforms")); // OBJ: ON = hornea el transform del objeto en el .obj (mundo)
    pbXf->value = &exportApplyTransforms;
    propExport->properties.push_back(pbXf);
    // salida partida en dos: Path (carpeta) + File name (nombre + extension del formato). Default: Descargas en Android.
    propExportPath = new PropText(T("Path"), ".");
    propExportPath->onClick = ActionBrowseExport; // el campo Path ES el "Browse folder": al clickear abre el explorador
    propExport->properties.push_back(propExportPath);
    propExportName = new PropText(T("File name"), std::string("model") + ExtOfFormat(exportFormat));
    propExport->properties.push_back(propExportName);
    PropButton* pbExp = new PropButton(T("Export"), IconType::save);
    pbExp->action = ActionExport;
    propExport->properties.push_back(pbExp);
    GroupProperties.push_back(propExport);
}

void Properties::SyncRenderOptions() {
    // espejo del checkbox Mipmaps de la tarjeta Render: el proyecto abierto pudo
    // cambiar el global (cabecera `mipmaps:` del .w3d)
    g_renderMipmaps = w3dEngine::MipmapsGlobal();
    g_renderTex16 = w3dEngine::Textures16Always();
    g_renderMeshesOnlyGPU = W3dMeshesOnlyGPUActive();
}

void Properties::SyncExportSelection() {
    // File name del export por defecto = nombre de lo SELECCIONADO a exportar (mesh/armature) + extension del formato.
    // Sigue la SELECCION (ObjSelects), no solo ActiveObj: al importar, ActiveObj suele quedar en el Cube por defecto, y
    // el export mostraba "cube" en vez del modelo seleccionado. Prioriza el 1er mesh/armature seleccionado.
    { extern std::vector<Object*> ObjSelects;
      Object* expObj = NULL;
      for (size_t i = 0; i < ObjSelects.size() && !expObj; i++) if (ObjSelects[i] && (ObjSelects[i]->getType()==ObjectType::mesh || ObjSelects[i]->getType()==ObjectType::armature)) expObj = ObjSelects[i];
      if (!expObj && ActiveObj && (ActiveObj->getType()==ObjectType::mesh || ActiveObj->getType()==ObjectType::armature)) expObj = ActiveObj;
      // "es el MISMO de la vez pasada?" va por SERIAL (Object::serial), no por puntero: borrar
      // el objeto y crear otro recicla la direccion y el campo se quedaba con el nombre del
      // objeto VIEJO (se exportaba con un File name que no es el del modelo elegido).
      if (propExportName && expObj && expObj->serial != exportLastSerial){
          propExportName->field.SetText(expObj->name + ExtOfFormat(exportFormat));
          exportLastSerial = expObj->serial;
      }
    }
}

void Properties::SyncExportFormat() {
        if (propExportCompress) {
            propExportCompress->value = (exportFormat == 2 || exportFormat == 3) ? &exportCompress : NULL;
            PropsLayoutDirty();
        }
        // dropdown de formato del export: la etiqueta refleja el formato activo
        if (propExportFormat && propExportFormat->button)
            propExportFormat->button->text = FormatName(exportFormat);
}
