#include "Helpers.h"
#include "importers/export_gltf.h"
#include "ViewPorts/PopUp/ConfirmPopup.h"
#include "net/W3dNet.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "ViewPorts/PopUp/SaveAsPopup.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/objects/UI.h"
#include "io/SaveW3D.h"
#include "io/W3dZip.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "io/ProjectResources.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

// vuelca el arbol de VIEWPORTS (contenedores con split + hojas con geometria).
// Lo usa layoutdump para verificar headless el clamp del layout restaurado.
static void ScriptDumpLayout(ViewportBase* v, int level) {
    if (!v) return;
    char sang[64]; int n = level*2; if (n > 62) n = 62;
    for (int i=0;i<n;i++) sang[i]=' '; sang[n]='\0';
    int ck = v->ContainerKind();
    if (ck == 1 || ck == 2) {
        ViewportBase* a = (ck==1) ? ((ViewportRow*)v)->childA    : ((ViewportColumn*)v)->childA;
        ViewportBase* b = (ck==1) ? ((ViewportRow*)v)->childB    : ((ViewportColumn*)v)->childB;
        float split     = (ck==1) ? ((ViewportRow*)v)->splitFrac : ((ViewportColumn*)v)->splitFrac;
        printf("      [layout] %s%s split=%.4f x=%d y=%d w=%d h=%d\n", sang,
               (ck==1)?"Row":"Column", split, v->x, v->y, v->width, v->height);
        ScriptDumpLayout(a, level+1);
        ScriptDumpLayout(b, level+1);
    } else {
        printf("      [layout] %skind=%d x=%d y=%d w=%d h=%d\n", sang,
               v->ViewportKind(), v->x, v->y, v->width, v->height);
    }
}

// true si TODOS los hijos de los contenedores respetan el minimo de viewport
// (el clamp de ViewportRow/Column::Resize tiene que dejar el arbol asi aunque
// el archivo traiga un split degenerado)
static bool ScriptLayoutRespectsMins(ViewportBase* v) {
    extern int MinViewportWidthGS, MinViewportHeightGS;
    if (!v) return true;
    int ck = v->ContainerKind();
    if (ck != 1 && ck != 2) return true;
    ViewportBase* a = (ck==1) ? ((ViewportRow*)v)->childA : ((ViewportColumn*)v)->childA;
    ViewportBase* b = (ck==1) ? ((ViewportRow*)v)->childB : ((ViewportColumn*)v)->childB;
    bool ok;
    if (ck == 1) ok = (!a || a->width  >= MinViewportWidthGS)  && (!b || b->width  >= MinViewportWidthGS);
    else         ok = (!a || a->height >= MinViewportHeightGS) && (!b || b->height >= MinViewportHeightGS);
    if (!ok)
        printf("      [layout] VIOLACION del minimo en %s (w=%d h=%d / hijos %dx%d y %dx%d)\n",
               (ck==1)?"Row":"Column", v->width, v->height,
               a?a->width:-1, a?a->height:-1, b?b->width:-1, b?b->height:-1);
    bool okA = ScriptLayoutRespectsMins(a);
    bool okB = ScriptLayoutRespectsMins(b);
    return ok && okA && okB;
}

// fbcarpeta: lo que devolvio el explorador (el callback del popup es una funcion suelta)
static std::string g_fbPicked;
static void PickedScriptFB(const std::string& p) { g_fbPicked = p; }

bool ScriptProjectsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "savew3d") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = "savew3d: falta la ruta"; return false; }
        extern bool SaveW3D(const std::string&);
        bool ok = SaveW3D(path);
        printf("      [guardarw3d] %s -> %s\n", path.c_str(), ok?"OK":"FALLO");
        return ok;
    }
    // ---- w3dpath <ruta> : la ruta del proyecto ACTUAL (lo que fija Guardar como / Abrir en la UI: el proximo "Guardar"
    //      de un archivo interno reescribe ese .w3d) ----
    if (cmd == "w3dpath") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p != std::string::npos) path = path.substr(p);
        extern std::string w3dPath; w3dPath = path;
        return true;
    }
    // ---- openw3d <ruta> : cierra el proyecto actual y abre otro EN CALIENTE ----
    // ---- netpermission <ruta.w3d> [olvidar] : abre un proyecto que juega en red COMO EL USUARIO (con la pregunta del
    //      permiso, que el arnes normalmente se saltea). "olvidar" borra antes lo decidido para ese archivo. Dice si
    //      pregunto (el cartel queda abierto: uishot lo captura) y el permiso de la red que quedo ----
    if (cmd == "netpermission") {
        std::string path, extra; ss >> path >> extra;
        if (path.empty()) { err = "netpermission: falta la ruta"; return false; }
        extern bool g_netAskInTests; extern void NetForget(const std::string&);
        extern void OpenProjectNow(const std::string&);
        if (extra == "forget") NetForget(path);
        if (PopUpActive) PopUpActive->Close();
        g_netAskInTests = true;
        OpenProjectNow(path);
        const bool asked = PopUpActive && PopUpActive == confirmPopup;
        printf("      [redpermiso] pregunto: %s%s%s; red permitida: %s\n", asked ? "si (\"" : "no",
               asked ? confirmPopup->message.c_str() : "", asked ? "\")" : "",
               w3dNet::Allowed() ? "si" : "no");
        if (!asked) g_netAskInTests = false;
        return true;
    }
    // ---- netrespond si|no [esperado] : contesta la pregunta del permiso (OK / Esc, como las teclas) y verifica
    //      que la red quede permitida o no, y la casilla de la tarjeta File igual ----
    if (cmd == "netrespond") {
        std::string r; ss >> r;
        extern bool g_netAskInTests; extern bool NetPermissionProject();
        if (!PopUpActive || PopUpActive != confirmPopup) { err = "netrespond: no hay pregunta abierta"; return false; }
        confirmPopup->Key(r == "si" ? LayoutKey::Accept : LayoutKey::Cancel);
        g_netAskInTests = false;
        const bool wants = r == "si";
        printf("      [redresponder] %s -> red permitida: %s, casilla: %s, juega: %s\n", r.c_str(),
               w3dNet::Allowed() ? "si" : "no", NetPermissionProject() ? "si" : "no", PlayAnimation ? "si" : "no");
        if (w3dNet::Allowed() != wants || NetPermissionProject() != wants) {
            err = "netrespond: el permiso no quedo como se respondio";
            return false;
        }
        return true;
    }
    if (cmd == "openw3d") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = "openw3d: falta la ruta"; return false; }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(path);
        printf("      [abrirw3d] %s\n", path.c_str());
        return true;
    }
    // ---- layoutdump : vuelca el arbol de viewports (splits + geometria) y verifica
    //      que ningun hijo quede por debajo del minimo (clamp del layout restaurado) ----
    if (cmd == "layoutdump") {
        extern int MinViewportWidthGS, MinViewportHeightGS;
        printf("      [layout] minimos: w=%d h=%d\n", MinViewportWidthGS, MinViewportHeightGS);
        ScriptDumpLayout(rootViewport, 0);
        bool ok = ScriptLayoutRespectsMins(rootViewport);
        printf("      [layoutdump] %s\n", ok?"OK":"FALLO");
        if (!ok) { err = "layoutdump: hay viewports por debajo del minimo"; return false; }
        return true;
    }
    // ---- compilegame [plataforma 0..3] [assets 0=sueltos 1=empaquetados] ----
    // el MISMO camino que el boton "Compilar juego" de la tarjeta Juego (con el
    // proyecto ya abierto via abrirw3d) y ESPERA al worker (el build es asincronico).
    // La config (modo ventana, orientacion, fisica/sound/debug, assets, plataforma)
    // sale de g_projCompile: el bloque "compilar" del .w3d abierto (o los defaults
    // si el archivo no lo trae); los argumentos opcionales la PISAN para el build.
    // Exito = la barra llego a 100 ("Listo"): el binario quedo en build/<plat>.
    if (cmd == "compilegame") {
        int platform = g_projCompile.platform, assets = g_projCompile.assetsMode;
        // 3er argumento OPCIONAL: modo debug (1 = W3D_DEV_LOG=1 en el juego -> deja su
        // whisk3d.log al lado del binario). Es lo que permite AUDITAR un .deb sin
        // adivinar: que ruta pidio, que asset no encontro, por que fallo.
        int debug = g_projCompile.debugMode ? 1 : 0;
        // 4to argumento OPCIONAL: el backend grafico donde la plataforma tiene dos (0 el fijo, 1 el de shaders)
        int backend = g_projCompile.backend;
        ss >> platform >> assets >> debug >> backend;
        g_projCompile.backend = backend;
        UI* u = NULL;   // la primera UI raiz de la escena (como UIToCompile)
        if (SceneCollection)
            for (size_t i = 0; i < SceneCollection->Childrens.size() && !u; i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::ui)
                    u = (UI*)SceneCollection->Childrens[i];
        // (sin UI tambien: un juego 3D no la necesita; CompileGame decide si hay un juego)
        extern bool CompileGame(UI*, int, int, int, bool, bool, bool, bool);
        extern bool CompileGameInProgress();
        extern int  CompileGameProgress(std::string*);
        extern void CompileGameTick();
        if (!CompileGame(u, platform, g_projCompile.windowMode,
                           g_projCompile.orientation, g_projCompile.usePhysics,
                           g_projCompile.useSound, debug != 0,
                           assets != 0)) {
            err = "compilegame: no arranco (ver la notificacion en el log)"; return false;
        }
        while (CompileGameInProgress()) { CompileGameTick(); SDL_Delay(100); }
        std::string stage; int pct = CompileGameProgress(&stage);
        printf("      [compilarjuego] plataforma=%d assets=%s -> %d%% (%s)\n",
               platform, assets ? "packed" : "loose", pct, stage.c_str());
        if (pct < 100) { err = "compilegame: fallo la compilacion (ver build.log)"; return false; }
        return true;
    }
    if (cmd == "exportvrm") {
        std::string version, scope, path;
        ss >> version >> scope;
        std::getline(ss >> std::ws, path);
        if ((version != "0" && version != "1") || (scope != "selected" && scope != "all") || path.empty()) {
            err = "exportvrm <0|1> <selected|all> <path>";
            return false;
        }
        return version == "1" ? ExportVRM1(path, scope == "selected") : ExportVRM(path, scope == "selected");
    }
    if (cmd == "exportgltf" || cmd == "exportglb" || cmd=="exportmeshopt") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = cmd + ": falta la ruta"; return false; }
        extern bool ExportGLTF(const std::string&, bool, bool);
        extern bool ExportGLTF(const std::string&,bool,bool,bool);
        bool ok = ExportGLTF(path,false,cmd!="exportgltf",cmd=="exportmeshopt");
        printf("      [%s] %s -> %s\n", cmd.c_str(), path.c_str(), ok?"OK":"FALLO");
        return ok;
    }
    // ---- exportglbsel <ruta> : export GLB SOLO de los objetos SELECCIONADOS (test de issue: 2 selec -> 1) ----
    if (cmd == "exportglbsel") {
        std::string path; std::getline(ss, path); size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = "exportglbsel: falta la ruta"; return false; }
        extern bool ExportGLTF(const std::string&, bool, bool);
        bool ok = ExportGLTF(path, true, true); // selectedOnly=true, binary=true
        printf("      [exportglbsel] %s -> %s\n", path.c_str(), ok?"OK":"FALLO");
        return ok;
    }
    // ---- armdeltest : borra el armature con una malla skinneada -> verifica que skinArmature queda NULL (no cuelga),
    //      que skinnear no crashea, y que el undo lo restaura. (bug: borrar esqueleto y la malla sigue animando/crash). ----
    if (cmd == "armdeltest") {
        Armature* a=NULL; Mesh* m=NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::armature && !a) a=(Armature*)o;
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m) m=(Mesh*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!a || !m) { err="armdeltest: falta armature o mesh skinneado"; return false; }
        printf("      [armdel] antes: skinArmature=%p armature=%p\n", (void*)m->skinArmature, (void*)a);
        if (InteractionMode != ObjectMode) {}
        DeselectAll(); ActiveObj=(Object*)a; a->Select();
        Remove(false); // borra el armature seleccionado (lo detacha al undo + limpia refs)
        printf("      [armdel] tras borrar: skinArmature=%p (0 = OK, no cuelga)\n", (void*)m->skinArmature);
        CurrentFrame=5; m->lastSkinFrame=-999999; SkinMesh(m); // NO debe crashear (skinArmature NULL -> no deforma)
        printf("      [armdel] SkinearMesh tras borrar: OK (sin crash)\n");
        UndoUndo(); // undo -> re-inserta el armature y restaura skinArmature
        printf("      [armdel] tras undo: skinArmature=%p (debe volver a %p)\n", (void*)m->skinArmature, (void*)a);
        m->lastSkinFrame=-999999; SkinMesh(m);
        printf("      [armdel] SkinearMesh tras undo: OK\n");
        return true;
    }

    // ---- w3dequal <a.w3d> <b.w3d> [prefijo] : los dos contenedores v4 tienen LAS MISMAS
    //      ENTRADAS con LOS MISMOS BYTES. Es el assert del round-trip (guardar -> abrir ->
    //      guardar da un archivo identico) al alcance de cualquier .w3s, sin salir a python.
    //      Con <prefijo> se comparan SOLO las entradas que empiezan asi ("textures/",
    //      "EXTERNALS.txt"): sirve para el round-trip DENTRO DEL MISMO PROCESO, donde los
    //      materiales del proyecto anterior siguen vivos (RestartScene no poda
    //      `Materials`, ver import_w3d.cpp) y el segundo guardado los nombra ".001". ----
    if (cmd == "w3dequal") {
        std::string a, b, pref; ss >> a >> b >> pref;
        if (a.empty() || b.empty()) { err = "w3dequal: uso: w3dequal <a.w3d> <b.w3d> [prefijo]"; return false; }
        std::vector<W3dZipEntry> za, zb;
        if (!W3dZipRead(a, &za)) { err = "w3dequal: no pude leer " + a; return false; }
        if (!W3dZipRead(b, &zb)) { err = "w3dequal: no pude leer " + b; return false; }
        std::map<std::string, const std::vector<unsigned char>*> ma, mb;
        for (size_t i = 0; i < za.size(); i++)
            if (pref.empty() || za[i].name.compare(0, pref.size(), pref) == 0) ma[za[i].name] = &za[i].data;
        for (size_t i = 0; i < zb.size(); i++)
            if (pref.empty() || zb[i].name.compare(0, pref.size(), pref) == 0) mb[zb[i].name] = &zb[i].data;
        if (ma.empty() && mb.empty()) { err = "w3dequal: ninguna entrada empieza con '" + pref + "'"; return false; }
        std::vector<std::string> distinct;
        for (std::map<std::string, const std::vector<unsigned char>*>::iterator it = ma.begin(); it != ma.end(); ++it) {
            std::map<std::string, const std::vector<unsigned char>*>::iterator o = mb.find(it->first);
            if (o == mb.end()) distinct.push_back(it->first + " (falta en b)");
            else if (*it->second != *o->second) distinct.push_back(it->first + " (bytes distintos)");
        }
        for (std::map<std::string, const std::vector<unsigned char>*>::iterator it = mb.begin(); it != mb.end(); ++it)
            if (ma.find(it->first) == ma.end()) distinct.push_back(it->first + " (sobra en b)");
        printf("      [w3diguales] %s%d vs %d entradas, %d diferencia(s)\n",
               pref.empty() ? "" : ("solo '" + pref + "': ").c_str(),
               (int)ma.size(), (int)mb.size(), (int)distinct.size());
        if (!distinct.empty()) {
            err = "w3dequal: NO son identicos: " + distinct[0];
            for (size_t i = 1; i < distinct.size() && i < 4; i++) err += ", " + distinct[i];
            return false;
        }
        return true;
    }

    // ============================================================================
    //  compcheck <carpeta del proyecto> <nombre del juego> : DE DONDE SACA SUS
    //  ARCHIVOS EL JUEGO COMPILADO desde un .w3d empaquetado.
    //
    //  Se corre DESPUES de 'compilegame 0 0' (Linux, assets sueltos). El runtime
    //  del juego no sabe que existe el .w3d: lee .w3dui + assets por ruta relativa
    //  contra su directorio. Entonces lo que hay que verificar es que el compilador
    //  se los HAYA DEJADO, y que los haya sacado del contenedor y de ningun otro
    //  lado. Chequea las tres etapas de la cadena:
    //     platform-build/linux/   el ESPEJO del contenedor (textures/, scripts/...)
    //     build/linux/            el ejecutable CON esos assets al lado
    //     y que no haya quedado ninguna carpeta de artefactos mezclada.
    // ============================================================================
    if (cmd == "compcheck") {
        std::string proj, name; ss >> proj >> name;
        if (proj.empty() || name.empty()) { err = "compcheck: uso: compcheck <carpeta> <nombre>"; return false; }
        const std::string stg = proj + "/platform-build/linux";
        const std::string res = proj + "/build/linux";
        bool ok = true;
        // 1) el staging es el espejo del contenedor
        int pngStaging = 0, luaStaging = 0;
        std::error_code ec;
        for (const auto& it : std::filesystem::recursive_directory_iterator(stg, ec)) {
            if (it.is_directory()) continue;
            std::string r = it.path().string();
            if (r.find("/out/") != std::string::npos) continue;      // build intermedio
            if (r.find("/textures/") != std::string::npos) pngStaging++;
            if (r.find("/scripts/")  != std::string::npos) luaStaging++;
        }
        printf("      [compcheck] staging: texturas/=%d scripts/=%d %s\n",
               pngStaging, luaStaging, (pngStaging > 0 && luaStaging > 0) ? "OK" : "<-- MAL");
        if (pngStaging <= 0 || luaStaging <= 0) ok = false;
        // scenes/ NO se vuelca (las re-exporta el compilador a la raiz)
        bool noScenes = !std::filesystem::exists(stg + "/scenes");
        int w3duiRoot = 0;
        for (const auto& it : std::filesystem::directory_iterator(stg, ec))
            if (it.is_regular_file() && it.path().extension() == ".w3dui") w3duiRoot++;
        printf("      [compcheck] escenas re-exportadas a la raiz=%d | sin escenas/ duplicada=%d %s\n",
               w3duiRoot, noScenes ? 1 : 0, (w3duiRoot > 0 && noScenes) ? "OK" : "<-- MAL");
        if (w3duiRoot <= 0 || !noScenes) ok = false;
        // 2) el ejecutable con sus assets AL LADO (asi se puede correr directo)
        const std::string bin = res + "/" + name;
        bool hasBin = w3dFileSystem::FileExists(bin);
        int pngRes = 0, luaRes = 0, w3duiRes = 0;
        for (const auto& it : std::filesystem::recursive_directory_iterator(res, ec)) {
            if (it.is_directory()) continue;
            std::string r = it.path().string();
            if (r.find("/textures/") != std::string::npos) pngRes++;
            if (r.find("/scripts/")  != std::string::npos) luaRes++;
            if (it.path().extension() == ".w3dui") w3duiRes++;
        }
        printf("      [compcheck] build/linux: binario=%d escenas=%d texturas=%d scripts=%d %s\n",
               hasBin ? 1 : 0, w3duiRes, pngRes, luaRes,
               (hasBin && w3duiRes > 0 && pngRes > 0 && luaRes > 0) ? "OK" : "<-- MAL");
        if (!hasBin || w3duiRes <= 0 || pngRes <= 0 || luaRes <= 0) ok = false;
        if (!ok) { err = "compcheck: al juego compilado le faltan archivos del proyecto"; return false; }
        printf("      [compcheck] OK (los assets salen del .w3d y llegan al lado del binario)\n");
        return true;
    }

    // ---- saveas nombre internal(0|1|-1) [folderDisk] [forzar] : completa el "Guardar como..." abierto y guarda ----
    if (cmd == "saveas") {
        std::string name, folderDisk; int internal = -1, force = 0; ss >> name >> internal >> folderDisk >> force;
        if (folderDisk == "-") folderDisk.clear();
        if (!SaveAsOpen()) { err = "saveas: el formulario no esta abierto"; return false; }
        SaveAsSet(name, internal, std::string(), folderDisk);
        std::string msg;
        const bool ok = SaveAsNow(force != 0, msg);
        printf("      [guardarcomo] %s %s\n", ok ? "OK" : "NO", msg.c_str());
        if (!ok) { err = "guardarcomo: " + msg; return false; }
        return true;
    }
    // ---- saveaspress nombre internal(0|1|-1) [folderDisk] : lo mismo pero con el BOTON Guardar (si ya existe, pregunta) ----
    if (cmd == "saveaspress") {
        std::string name, folderDisk; int internal = -1; ss >> name >> internal >> folderDisk;
        if (folderDisk == "-") folderDisk.clear();
        if (!SaveAsOpen()) { err = "saveaspress: el formulario no esta abierto"; return false; }
        SaveAsSet(name, internal, std::string(), folderDisk);
        SaveAsPress();
        const bool asked = PopUpActive && PopUpActive == confirmPopup;
        printf("      [guardarcomo] boton Guardar: %s%s\n", asked ? "pregunta: " : (SaveAsOpen() ? "el formulario sigue abierto" : "guardado"),
               asked ? confirmPopup->message.c_str() : "");
        return true;
    }
    // ---- confirm si|no [texto] : contesta la pregunta abierta (Si/No del cartel, como Enter/Esc). Con texto, la
    //      pregunta tiene que contenerlo ----
    if (cmd == "confirm") {
        std::string r, text; ss >> r; std::getline(ss, text);
        { const size_t a = text.find_first_not_of(" \t"); text = (a == std::string::npos) ? std::string() : text.substr(a); }
        if (!PopUpActive || PopUpActive != confirmPopup) { err = "confirm: no hay pregunta abierta"; return false; }
        if (!text.empty() && confirmPopup->message.find(text) == std::string::npos) {
            err = "confirm: la pregunta es '" + confirmPopup->message + "', se esperaba que dijera '" + text + "'"; return false;
        }
        printf("      [confirmar] %s a: %s\n", r.c_str(), confirmPopup->message.c_str());
        confirmPopup->Key(r == "si" ? LayoutKey::Accept : LayoutKey::Cancel);
        return true;
    }
    // ---- samefile a b : los dos archivos del disco tienen los mismos bytes ----
    if (cmd == "samefile") {
        std::string a, b; ss >> a >> b;
        std::vector<unsigned char> da, db;
        if (!w3dFileSystem::ReadFileBytes(a, da)) { err = "samefile: no se pudo leer " + a; return false; }
        if (!w3dFileSystem::ReadFileBytes(b, db)) { err = "samefile: no se pudo leer " + b; return false; }
        printf("      [mismoarchivo] %s (%d bytes) / %s (%d bytes)\n", a.c_str(), (int)da.size(), b.c_str(), (int)db.size());
        if (da != db) { err = "samefile: distintos"; return false; }
        return true;
    }

    // ---- fbupdate <carpeta> : abre el explorador en la carpeta, elige el primer archivo, crea uno nuevo AFUERA y
    //      aprieta ACTUALIZAR: el nuevo aparece y el elegido sigue elegido (queda abierto para un uishot)
    if (cmd == "fbupdate") {
        std::string dir; ss >> dir;
        if (dir.empty()) { err = "fbupdate: falta la carpeta"; return false; }
        OpenFileBrowser("Load Texture", "Open", "", PickedScriptFB, false);
        FileBrowser* fb = (FileBrowser*)PopUpActive;
        if (!fb) { err = "fbupdate: el explorador no quedo abierto"; return false; }
        fb->Navigate(dir, true);
        int prim = -1;
        for (int i = 0; i < (int)fb->entries.size() && prim < 0; i++) if (!fb->entries[i].isDir) prim = i;
        fb->selected = prim;
        const std::string picked = prim >= 0 ? fb->entries[(size_t)prim].name : std::string();
        const size_t before = fb->entries.size();
        const std::string newValue = dir + "/zz_nuevo_de_afuera.txt";
        w3dFileSystem::WriteTextFile(newValue, "x");
        fb->Update();
        const size_t after = fb->entries.size();
        const bool still = fb->selected >= 0 && fb->entries[(size_t)fb->selected].name == picked;
        printf("      [fbactualizar] %d -> %d entradas, el elegido ('%s') sigue elegido: %s\n",
               (int)before, (int)after, picked.c_str(), still ? "si" : "NO");
        remove(newValue.c_str());
        if (after != before + 1 || (prim >= 0 && !still)) { err = "fbupdate: no actualizo bien"; return false; }
        return true;
    }
    // ---- texupdate <ruta> [copiar <otra>] : "Reload Texture" de la textura cargada con esa ruta (la vuelve a leer
    //      del disco). Con 'copy', antes pisa el archivo con <otra> (la edicion "de afuera")
    if (cmd == "texupdate") {
        std::string path, q, other; ss >> path >> q >> other;
        if (q == "copy" && !other.empty()) {
            std::vector<unsigned char> d;
            if (!w3dFileSystem::ReadFileBytes(other, d) || d.empty()) { err = "texupdate: no pude leer " + other; return false; }
            FILE* f = fopen(path.c_str(), "wb");
            if (!f) { err = "texupdate: no pude escribir " + path; return false; }
            fwrite(&d[0], 1, d.size(), f); fclose(f);
        }
        Texture* t = NULL;
        for (size_t i = 0; i < Textures.size() && !t; i++) if (Textures[i] && Textures[i]->path == path) t = Textures[i];
        if (!t) { err = "texupdate: no hay una textura cargada con la ruta " + path; return false; }
        std::string reason, detail;
        const bool ok = W3dTextureUpdate(W3dTextureKey(t), &reason, &detail);
        printf("      [texactualizar] %s %s %s\n", ok ? "OK" : "FALLO", reason.c_str(), detail.c_str());
        if (!ok) { err = "texactualizar: " + reason; return false; }
        return true;
    }
    // ---- fbfolder : el explorador en modo "elegir carpeta" (boton "Usar carpeta actual")
    //      y el armado de la RUTA DE SALIDA (carpeta + nombre + extension). Sin GL: se
    //      usa la API publica del popup (Navegar / LabelAction / Key(Accept)).
    if (cmd == "fbfolder") {
        bool ok = true;
        // arbol de prueba: <debug>/fbtest/{sub, viejo.w3d}
        std::string root, sub;
        try {
            std::filesystem::path base = std::filesystem::path("..") / "debug" / "fbtest";
            std::filesystem::remove_all(base);
            std::filesystem::create_directories(base / "sub");
            // canonica: el JoinPath del Core normaliza los ".." y si no las rutas
            // esperadas no compararian
            root = std::filesystem::weakly_canonical(std::filesystem::absolute(base)).string();
            sub  = std::filesystem::weakly_canonical(std::filesystem::absolute(base / "sub")).string();
        } catch (...) { err = "fbfolder: no pude crear la carpeta de prueba"; return false; }
        if (!w3dFileSystem::WriteTextFile(root + "/viejo.w3d", "{}")) { err = "fbfolder: no pude escribir viejo.w3d"; return false; }
        // sub/ tiene SOLO un archivo: al entrar NO se tiene que auto-seleccionar
        // (si no, el boton verde dejaria de decir "Usar carpeta actual")
        if (!w3dFileSystem::WriteTextFile(sub + "/otro.w3d", "{}")) { err = "fbfolder: no pude escribir sub/otro.w3d"; return false; }

        // ---- 1) navegar y confirmar CON el boton "Usar carpeta actual" ----
        OpenFileBrowser("Guardar proyecto como", "Guardar", ".w3d", PickedScriptFB, true);
        FileBrowser* fb = (FileBrowser*)PopUpActive;
        if (!fb) { err = "fbfolder: el explorador no quedo abierto"; return false; }
        g_fbPicked = "(sin llamar)";
        fb->Navigate(root, true);
        fb->Navigate(sub, true);          // entrar a la subcarpeta (como un tap en la grilla)
        bool noAutoSel = (fb->selected < 0);
        printf("      [fbcarpeta] al entrar a una carpeta con archivos NO auto-selecciona (selected=%d) %s\n",
               fb->selected, noAutoSel?"OK":"MAL");
        if (!noAutoSel) ok = false;
        std::string label = fb->LabelAction();
        bool labelOk = (label == T(kUseCurrentFolder));   // la etiqueta sale traducida
        printf("      [fbcarpeta] boton verde sin seleccion = '%s' %s\n", label.c_str(), labelOk?"OK":"MAL");
        if (!labelOk) ok = false;
        fb->Key(LayoutKey::Accept);    // = pulsar el boton verde (cierra y llama al callback)
        bool returnedFolder = (g_fbPicked == sub);
        printf("      [fbcarpeta] devuelve la CARPETA actual: '%s' (esperado '%s') %s\n",
               g_fbPicked.c_str(), sub.c_str(), returnedFolder?"OK":"MAL");
        if (!returnedFolder) ok = false;

        // ---- 2) la ruta de salida que arma el caller ----
        std::string path = W3dOutputPath(g_fbPicked, "MiProyecto", ".w3d");
        std::string expected = sub + "/MiProyecto.w3d";
        bool pathOk = (path == expected) && (path.find("//") == std::string::npos);
        printf("      [fbcarpeta] ruta armada '%s' (esperada '%s') %s\n", path.c_str(), expected.c_str(), pathOk?"OK":"MAL");
        if (!pathOk) ok = false;
        // el nombre ya con extension NO se duplica; el nombre con carpeta pegada se limpia
        bool noDup = (W3dOutputPath(sub, "MiProyecto.w3d", ".w3d") == expected);
        bool clean = (W3dOutputPath(sub, "otra/carpeta/MiProyecto", ".w3d") == expected);
        bool bar   = (W3dOutputPath(sub + "/", "MiProyecto", ".w3d") == expected);
        bool empty = (W3dOutputPath(sub, "   ", ".w3d") == sub + "/untitled.w3d");
        printf("      [fbcarpeta] ext no duplicada=%s nombre con carpeta=%s barra final=%s nombre vacio=%s\n",
               noDup?"OK":"MAL", clean?"OK":"MAL", bar?"OK":"MAL", empty?"OK":"MAL");
        if (!noDup || !clean || !bar || !empty) ok = false;

        // ---- 3) con un ARCHIVO seleccionado: el boton pasa a la accion y se sobrescribe ESE ----
        OpenFileBrowser("Guardar proyecto como", "Guardar", ".w3d", PickedScriptFB, true);
        fb = (FileBrowser*)PopUpActive;
        if (!fb) { err = "fbfolder: el explorador no reabrio"; return false; }
        g_fbPicked = "(sin llamar)";
        fb->Navigate(root, true);
        int idx = -1;
        for (size_t i = 0; i < fb->entries.size(); i++)
            if (fb->entries[i].name == "viejo.w3d") idx = (int)i;
        if (idx < 0) { fb->Close(); err = "fbfolder: el explorador no listo viejo.w3d"; return false; }
        fb->selected = idx;
        std::string label2 = fb->LabelAction();
        bool label2Ok = (label2 == "Guardar");
        printf("      [fbcarpeta] boton verde con archivo elegido = '%s' %s\n", label2.c_str(), label2Ok?"OK":"MAL");
        if (!label2Ok) ok = false;
        fb->Key(LayoutKey::Accept);
        std::string archPath = W3dOutputPath(g_fbPicked, "MiProyecto", ".w3d");
        bool archOk = (g_fbPicked == root + "/viejo.w3d") && (archPath == root + "/viejo.w3d");
        printf("      [fbcarpeta] archivo elegido -> se respeta '%s' %s\n", archPath.c_str(), archOk?"OK":"MAL");
        if (!archOk) ok = false;

        // ---- 4) la RAIZ no genera barra doble ----
        bool rootOk = (W3dOutputPath("/", "MiProyecto", ".w3d") == "/MiProyecto.w3d");
        printf("      [fbcarpeta] raiz '/' -> '%s' %s\n",
               W3dOutputPath("/", "MiProyecto", ".w3d").c_str(), rootOk?"OK":"MAL");
        if (!rootOk) ok = false;

        // The render picker stores a project-relative folder while the browser
        // still returns a full disk path for the other workflows.
        {
            Properties* props = ScriptProps();
            PropButton* browse = NULL;
            if (props && props->propRender) {
                const std::vector<PropertieBase*>& rows = props->propRender->properties;
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i]->name == T("Browse render folder")) browse = dynamic_cast<PropButton*>(rows[i]);
            }
            const std::string oldPath = w3dPath, oldFolder = g_render.folder;
            w3dPath = root + "/viejo.w3d";
            g_render.folder.clear();
            bool portable = false;
            if (browse && browse->action) {
                browse->action();
                FileBrowser* renderBrowser = dynamic_cast<FileBrowser*>(PopUpActive);
                if (renderBrowser) {
                    renderBrowser->Navigate(sub, true);
                    renderBrowser->Key(LayoutKey::Accept);
                    portable = g_render.folder == "sub" &&
                               W3dOutputPathFields(g_render.folder, "test.png", "render.png") == sub + "/test.png";
                    w3dPath = root + "/relocated/viejo.w3d";
                    portable = portable && W3dOutputPathFields(g_render.folder, "test.png", "render.png") ==
                                           root + "/relocated/sub/test.png";
                }
            }
            w3dPath = oldPath;
            g_render.folder = oldFolder;
            using w3dFileSystem::RelativeDiskPath;
            bool volumes = RelativeDiskPath("E:/Whisk/renders", "e:/whisk/project") == "../renders" &&
                           RelativeDiskPath("D:/renders", "C:/project") == "D:/renders" &&
                           RelativeDiskPath("//Server/Share/renders", "//server/share/project") == "../renders" &&
                           RelativeDiskPath("//Server/Other/renders", "//server/share/project") == "//Server/Other/renders" &&
                           RelativeDiskPath(sub, sub) == ".";
            printf("      [fbcarpeta] ruta de render portátil=%s | volúmenes=%s\n",
                   portable ? "OK" : "MAL", volumes ? "OK" : "MAL");
            if (!portable || !volumes) ok = false;
        }

        if (!ok) { err = "fbfolder: el modo carpeta o el armado de la ruta no cierran"; return false; }
        printf("      [fbcarpeta] OK (boton 'Usar carpeta actual' devuelve la carpeta; la ruta sale carpeta+nombre+ext sin barras dobles)\n");
        return true;
    }

    handled = false;
    return false;
}
