#include "Helpers.h"
#include "script/W3dScript.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/objects/Image2D.h"
#include "io/SaveW3D.h"
#include "io/W3dZip.h"
#include "io/W3dContainer.h"
#include <set>
#include "io/W3dStore.h"
#include "WhiskUI/io/UI2DFormat.h"
#include "objects/Instance.h"
#include "objects/Camera.h"
#include "WhiskUI/objects/Text2D.h"
#include "WhiskUI/objects/Button2D.h"
#include "WhiskUI/objects/Slice9.h"
#include "WhiskUI/objects/Video2D.h"
#include "W3dScene.h"
#include "objects/ObjectMode.h"
#include "variables.h"
#include <sstream>
#include <chrono>
#include <cstdio>

// ---------------------------------------------------------------------------
//  'zipidx': memoria RESIDENTE del proceso en KB. Es la unica forma honesta de
//  demostrar que abrir un .w3d NO levanta el archivo entero (que es lo que hace
//  posible montar el contenedor en Android/Symbian). -1 = no se puede medir aca.
// ---------------------------------------------------------------------------
static long ZiRssKb() {
#if defined(__linux__)
    FILE* f = fopen("/proc/self/statm", "r");
    if (!f) return -1;
    unsigned long total = 0, resid = 0;
    int n = fscanf(f, "%lu %lu", &total, &resid);
    fclose(f);
    if (n != 2) return -1;
    return (long)(resid * 4u);   // paginas de 4 KB
#else
    return -1;
#endif
}

// ---------------------------------------------------------------------------
//  HUELLA del arbol EN MEMORIA (test 'migrate'): tipo + nombre + transform de cada
//  objeto, y para los widgets 2D ademas sus rutas de asset (textura/fuente/icono/
//  video) y sus scripts. Es lo que tiene que quedar IDENTICO despues de migrar el
//  proyecto a contenedor y reabrirlo: si una textura o un .lua se pierde en el
//  camino, la huella cambia y el test lo dice.
// ---------------------------------------------------------------------------
// una ruta -> su NOMBRE PELADO. La migracion CAMBIA el envase de cada referencia
// ("content/assets/icono.png" -> "project/icono.png"): eso es justamente lo que
// tiene que pasar. Lo que NO puede cambiar es QUE assets usa cada widget, y eso es
// lo que compara la huella.
static std::string MgBase(const std::string& r) {
    if (r.empty()) return r;
    size_t s = r.find_last_of("/\\");
    return (s == std::string::npos) ? r : r.substr(s + 1);
}
static void MgNode(Object* o, std::string& out, int prof) {
    if (!o) return;
    char b[256];
    snprintf(b, sizeof(b), "%*s[%d]%s p(%.3f,%.3f,%.3f) r(%.3f,%.3f,%.3f) e(%.3f,%.3f,%.3f)",
             prof, "", (int)o->getType(), o->name.c_str(),
             o->pos.x, o->pos.y, o->pos.z, o->rotEuler.x, o->rotEuler.y, o->rotEuler.z,
             o->scale.x, o->scale.y, o->scale.z);
    out += b;
    // las rutas de asset de cada tipo de widget (las que el contenedor reescribe)
    switch (o->getType()) {
        case ObjectType::image2d: out += " tex=" + MgBase(((Image2D*)o)->texture); break;
        case ObjectType::slice9:   out += " tex=" + MgBase(((Slice9*)o)->texture);   break;
        case ObjectType::text2d:  out += " fnt=" + MgBase(((Text2D*)o)->source);   break;
        case ObjectType::button2d:  out += " ico=" + MgBase(((Button2D*)o)->icon) +
                                          " fnt=" + MgBase(((Button2D*)o)->source) +
                                          " texf=" + MgBase(((Button2D*)o)->textureBackground); break;
        case ObjectType::video2d:  out += " vid=" + MgBase(((Video2D*)o)->video);    break;
        default: break;
    }
    if (o->scriptData)
        for (size_t i = 0; i < o->scriptData->scripts.size(); i++)
            out += " lua=" + MgBase(o->scriptData->scripts[i].path);
    out += "\n";
    for (size_t i = 0; i < o->Childrens.size(); i++) MgNode(o->Childrens[i], out, prof + 1);
}
static void MgFootprint(std::string& out) {
    out.clear();
    out += "icono=" + MgBase(g_projIcon) + "\n";
    out += "initialScene=" + W3dInitialScene() + "\n";
    if (SceneCollection)
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
            MgNode(SceneCollection->Childrens[i], out, 0);
}

// ---------------------------------------------------------------------------
//  helpers de 'w3dbounds' (un .w3d CORRUPTO tiene que fallar limpio, no colgar)
// ---------------------------------------------------------------------------
// copia 'src' a 'dst' cambiando el numero del campo "<campo>": <n> por 'valor'
static bool CtPatchNum(const std::string& src, const std::string& dst, const char* field, const char* value) {
    std::string s; if (!QsReadText(src, s)) return false;
    std::string key = std::string("\"") + field + "\": ";
    size_t p = s.find(key); if (p == std::string::npos) return false;
    size_t start = p + key.size();
    size_t end   = s.find_first_of(",}\n", start); if (end == std::string::npos) return false;
    s.replace(start, end - start, value);
    return QsWriteText(dst, s);
}
// idem cambiando el PRIMER indice de la primera cara de "topologia" (para sacarlo de rango)
static bool CtPatchIndex(const std::string& src, const std::string& dst, const char* value) {
    std::string s; if (!QsReadText(src, s)) return false;
    size_t p = s.find("\"faces\":"); if (p == std::string::npos) return false;
    size_t c0 = s.find('[', p); if (c0 == std::string::npos) return false;
    c0 = s.find('[', c0 + 1); if (c0 == std::string::npos) return false;   // primera cara
    size_t c1 = s.find_first_of(",]", c0); if (c1 == std::string::npos) return false;
    s.replace(c0 + 1, c1 - c0 - 1, value);
    return QsWriteText(dst, s);
}
// segundos de pared (un cuelgue no se mide con clock(): no gasta CPU)
static double CtSeconds(const std::chrono::steady_clock::time_point& t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// ---------------------------------------------------------------------------
//  helpers de 'ziphard' (el .w3d pasa a ser un CONTENEDOR ZIP: el lector recibe
//  archivos ajenos, corruptos y adversariales. Estos helpers fabrican zips
//  envenenados parcheando bytes de uno valido).
// ---------------------------------------------------------------------------
static unsigned ZhR16(const std::vector<unsigned char>& d, size_t p) {
    return d[p] | ((unsigned)d[p + 1] << 8);
}
static unsigned ZhR32(const std::vector<unsigned char>& d, size_t p) {
    return d[p] | ((unsigned)d[p + 1] << 8) | ((unsigned)d[p + 2] << 16) | ((unsigned)d[p + 3] << 24);
}
static void ZhW16(std::vector<unsigned char>& d, size_t p, unsigned v) {
    d[p] = (unsigned char)(v & 0xFF); d[p + 1] = (unsigned char)((v >> 8) & 0xFF);
}
static void ZhW32(std::vector<unsigned char>& d, size_t p, unsigned v) {
    ZhW16(d, p, v & 0xFFFF); ZhW16(d, p + 2, (v >> 16) & 0xFFFF);
}
static size_t ZhFindNext(const std::vector<unsigned char>& d, unsigned next, size_t from) {
    for (size_t i = from; i + 4 <= d.size(); i++) if (ZhR32(d, i) == next) return i;
    return (size_t)-1;
}
static bool ZhWrite(const std::string& r, const std::vector<unsigned char>& d) {
    FILE* f = fopen(r.c_str(), "wb");
    if (!f) return false;
    if (!d.empty()) fwrite(&d[0], 1, d.size(), f);
    return fclose(f) == 0;
}
// pisa TODAS las apariciones de 'de' por 'a' (mismo largo): el nombre de una
// entrada aparece DOS veces, en el local header y en el directorio central
static int ZhReplace(std::vector<unsigned char>& d, const std::string& of, const std::string& a) {
    if (of.size() != a.size() || of.empty()) return 0;
    int n = 0;
    for (size_t i = 0; i + of.size() <= d.size(); i++)
        if (memcmp(&d[i], of.c_str(), of.size()) == 0) {
            memcpy(&d[i], a.c_str(), a.size());
            n++;
        }
    return n;
}
// arma la variante 'id' a partir del zip valido. false = no se pudo fabricar
// (el test lo trata como fallo: el caso tiene que existir de verdad)
static bool ZhMake(int id, const std::vector<unsigned char>& base, std::vector<unsigned char>& d) {
    d = base;
    size_t cd = ZhFindNext(d, 0x02014B50, 0);          // primer header central
    size_t eo = ZhFindNext(d, 0x06054B50, 0);          // EOCD
    if (cd == (size_t)-1 || eo == (size_t)-1) return false;
    size_t lName = ZhR16(d, 26), lExtra = ZhR16(d, 28);  // del primer local header (offset 0)
    switch (id) {
        case 1:  ZhW32(d, cd + 42, 0xFFFFFFF0u); return true;   // offset del local header al borde del u32
        case 2:  ZhW32(d, eo + 16, 0xFFFFFFF0u); return true;   // arranque del directorio central idem
        case 3:  ZhW32(d, cd + 20, 0xFFFFFFF0u); return true;   // largo comprimido enorme
        case 4:  ZhW16(d, cd + 10, 8); ZhW32(d, cd + 24, 0xFFFFFFF0u); return true; // DEFLATE con origLen de 4 GB
        case 5:  d[30 + lName + lExtra] ^= 0xFF; return true;    // un byte de los DATOS: el CRC ya no da
        case 6:  return ZhReplace(d, "aa/bb.txt", "../bb.txt") == 2;
        case 7:  return ZhReplace(d, "aa/bb.txt", "/a/bb.txt") == 2;      // ruta ABSOLUTA
        case 8:  return ZhReplace(d, "cc/dd.txt", "AA/BB.TXT") == 2;      // duplicado case-folded
        case 9:  d.resize(d.size() / 2); return true;                     // truncado a la mitad
        case 10: d.clear(); return true;                                  // archivo vacio
        case 11: d.resize(eo); return true;                               // sin EOCD
        case 12: ZhW16(d, eo + 10, 0xFFFFu); return true;                 // cantidad de entradas mentirosa
        case 13: return ZhReplace(d, "aa/bb.txt", "aa\\bb.txt") == 2;     // separador de Windows
        case 14: return ZhReplace(d, "aa/bb.txt", "aa/b\x01.txt") == 2;   // caracter de control
        case 15: memcpy(&d[30], "zz", 2); return true;   // el nombre del local header no es el del central
    }
    return false;
}

bool ScriptContainerCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- w3dbounds [prefijo] : el .w3d se promociona como JSON EDITABLE A MANO, asi que un
    //      archivo corrupto (o adversarial) tiene que fallar LIMPIO: aviso + default sensato,
    //      NUNCA colgar el editor ni comerse la RAM. Cubre:
    //        1) "topologia.verts" GIGANTE  -> antes reservaba 2 x nGlb enteros (con 2e9 = 16 GB)
    //        2) "topologia.verts" NEGATIVO -> se deduce de los indices
    //        3) un indice de "topologia" FUERA DE RANGO
    //        4) "count" NEGATIVO de una instancia (size_t: era un for de ~1.8e19 vueltas)
    //        5) "padding" de una vertex anim (va a un std::setw: era una cadena de ese tamano)
    //        6) TIEMPO de apertura acotado (un cuelgue no vuelve; el tope lo delata)
    //        7) carpeta RELATIVA tipeada -> se resuelve contra el PROYECTO, no contra el CWD,
    //           y export/render arman la ruta con la MISMA funcion que guardar
    //        8) sin riel, la camara NO escupe "RailTarget '' no encontrado" en cada apertura
    if (cmd == "w3dbounds") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("w3dbounds");
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        bool ok = true;
        const double kLimit = 15.0;   // segundos por apertura (con el bug no volvia nunca)

        // ---- proyecto base: cubo (6 quads -> bloque "topologia") + instancia + camara ----
        std::string f1 = pref + "_base.w3d";
        RestartScene();
        PlayAnimation = false;
        { Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
          m->name = "CotaCubo"; m->GenerateRender();
          Instance* in = new Instance(NULL, m);
          in->name = "CotaCopia"; in->count = 3;
          Camera* cam = new Camera(NULL, Vector3(0, 0, 5), Vector3(0, 0, 0));
          cam->name = "CotaCam"; }   // SIN riel: no tiene que avisar nada al abrir
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(f1)) { err = "w3dbounds: fallo el guardado base"; return false; }

        // ---- 1/2/3) el bloque "topologia" ENVENENADO de un .w3d VIEJO (geometria en GLB) ----
        //  Ese bloque ya no se ESCRIBE, pero se sigue LEYENDO para migrar los proyectos que lo
        //  tienen, asi que sus cotas siguen siendo parte del contrato. La base sale del CORPUS DE
        //  ORO (formato/corpus): un .w3d con la geometria en GLB no se puede fabricar guardando.
        //  (Las cotas del .w3dm de HOY las cubre el test 'w3dm', T1.6.)
        if (!W3dSkipNoCorpus("w3dbounds", "1/2/3 (el bloque topologia envenenado de un .w3d con GLB)")) {
            std::string legacy = W3dCorpusFile("v4_glb_quads.w3d");
            if (legacy.empty()) { err = "w3dbounds: falta formato/corpus/v4_glb_quads.w3d (corpus de oro)"; return false; }
            const char* names[3]    = { "verts GIGANTE (2000000000)", "verts NEGATIVO (-5)", "index FUERA DE RANGO" };
            const char* suffixes[3] = { "_vgig.w3d", "_vneg.w3d", "_idx.w3d" };
            for (int c = 0; c < 3; c++) {
                std::string f = pref + suffixes[c];
                bool done = (c == 0) ? CtPatchNum(legacy, f, "verts", "2000000000")
                           : (c == 1) ? CtPatchNum(legacy, f, "verts", "-5")
                                      : CtPatchIndex(legacy, f, "999999");
                if (!done) { err = std::string("w3dbounds: no pude fabricar el .w3d con ") + names[c]; return false; }
                std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
                OpenProjectNow(f);
                double seg = CtSeconds(t0);
                Mesh* r = QsFindMesh("Mixta");
                int nv = r ? r->vertexSize : -1, nf = r ? (int)r->faces3d.size() : -1;
                // 'verts' negativo NO es destructivo: se deduce de los indices y los poligonos vuelven
                // (29 verts / 7 caras). Los otros dos son inconsistentes -> fallback triangulado: 15 tris
                // con los 29 verts del GLB (las esquinas de un mismo vertice del glTF comparten su vertice
                // de render; antes del import indexado salian 45). En los tres casos la malla queda USABLE
                // y abre rapido.
                bool usable = r && ((nv == 29 && nf == 15) || (nv == 29 && nf == 7));
                bool fast   = (seg < kLimit);
                printf("      [w3dcotas] %-28s -> abre=%s verts=%d faces3d=%d %.2fs %s\n",
                       names[c], r?"OK":"MAL", nv, nf, seg, (usable && fast)?"OK":"MAL");
                if (!usable || !fast) ok = false;
            }
        }

        // ---- 4) "count" negativo de la instancia: acotado, no ~1.8e19 vueltas en el render ----
        {
            std::string f = pref + "_count.w3d";
            if (!CtPatchNum(f1, f, "count", "-1")) { err = "w3dbounds: no pude fabricar el .w3d con count negativo"; return false; }
            OpenProjectNow(f);
            Instance* in = NULL;
            { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
              while (!st.empty()) { Object* o = st.back(); st.pop_back();
                  if (o->getType() == ObjectType::instance) in = (Instance*)o;
                  for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
            bool cntOk = in && in->count <= 4096;
            printf("      [w3dcotas] instancia con \"count\": -1 -> count=%llu (acotado a <=4096) %s\n",
                   in ? (unsigned long long)in->count : 0ull, cntOk?"OK":"MAL");
            if (!cntOk) ok = false;
        }

        // ---- 5) "padding" de una vertex anim: va a un std::setw (cadena de ese tamano) ----
        {
            std::string f = pref + "_pad.w3d";
            std::string s; if (!QsReadText(f1, s)) { err = "w3dbounds: no pude releer el .w3d base"; return false; }
            // se inyecta una vertex anim legacy (sin blob) con padding absurdo
            std::string mark = "\"type\": \"mesh\"";
            size_t p = s.find(mark);
            if (p == std::string::npos) { err = "w3dbounds: el .w3d base no trae la malla"; return false; }
            s.insert(p + mark.size(),
                     ", \"anims\": [{ \"name\": \"legacy\", \"base\": \"noexiste/\", "
                     "\"padding\": 2000000000, \"frames\": 2000000000 }]");
            if (!QsWriteText(f, s)) { err = "w3dbounds: no pude escribir el .w3d con padding absurdo"; return false; }
            std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
            OpenProjectNow(f);
            double seg = CtSeconds(t0);
            Mesh* r = QsFindMesh("CotaCubo");
            int pad = (r && !r->animations.empty()) ? r->animations[0]->padding : -1;
            int frs = (r && !r->animations.empty()) ? r->animations[0]->frameCount : -1;
            bool padOk = r && pad >= 0 && pad <= 16 && frs >= 0 && frs <= 100000 && seg < kLimit;
            printf("      [w3dcotas] vertex anim con padding/frames absurdos -> padding=%d frames=%d %.2fs %s\n",
                   pad, frs, seg, padOk?"OK":"MAL");
            if (!padOk) ok = false;
        }

        // ---- 7) carpeta RELATIVA: contra el PROYECTO abierto, nunca contra el CWD del editor ----
        {
            OpenProjectNow(f1);                       // deja w3dPath = f1
            std::string dirProj = w3dFileSystem::ParentPath(w3dPath);
            std::string expected = w3dFileSystem::JoinPath(dirProj, "relproy/x.w3d");
            std::string path = W3dPathInFolder("relproy", "x", ".w3d");
            bool relOk = (path == expected);
            // EXPORT y RENDER (tarjetas de Properties) pasan por la MISMA funcion
            std::string exp = W3dOutputPathFields("relproy", "model.obj", "model.obj");
            std::string row = W3dOutputPathFields("relproy", "", "render.png");
            bool expOk = (exp == w3dFileSystem::JoinPath(dirProj, "relproy/model.obj"));
            bool rowOk = (row == w3dFileSystem::JoinPath(dirProj, "relproy/render.png"));
            printf("      [w3dcotas] carpeta relativa 'relproy' -> guardar='%s' %s | export=%s render=%s\n",
                   path.c_str(), relOk?"OK":"MAL", expOk?"OK":"MAL", rowOk?"OK":"MAL");
            if (!relOk || !expOk || !rowOk) ok = false;
            // absoluta: se respeta tal cual (no se le cuelga la base del proyecto)
            bool absOk = (W3dPathInFolder("/tmp", "x", ".w3d") == "/tmp/x.w3d");
            // sin proyecto abierto cae en la carpeta de salida por defecto
            std::string saved = w3dPath; w3dPath.clear();
            std::string noProj = W3dPathInFolder("relproy", "x", ".w3d");
            bool defOk = (noProj == w3dFileSystem::JoinPath(w3dFileSystem::GetDefaultOutputDir(), "relproy/x.w3d"));
            w3dPath = saved;
            printf("      [w3dcotas] carpeta absoluta=%s | sin proyecto -> '%s' %s\n",
                   absOk?"OK":"MAL", noProj.c_str(), defOk?"OK":"MAL");
            if (!absOk || !defOk) ok = false;
        }

        // ---- 8) RUIDO: sin riel la camara no avisa nada; con un riel que NO existe, si ----
        {
            std::ostringstream cap;
            std::streambuf* old = std::cout.rdbuf(cap.rdbuf());
            OpenProjectNow(f1);
            std::cout.rdbuf(old);
            bool noNoise = (cap.str().find("RielTarget") == std::string::npos);
            printf("      [w3dcotas] camara SIN riel: no loguea \"RielTarget\" al abrir %s\n", noNoise?"OK":"MAL");
            if (!noNoise) ok = false;
            // el aviso NO se borro: una camara con riel inexistente lo sigue diciendo
            std::string f = pref + "_riel.w3d";
            { Camera* cam = NULL;
              std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
              while (!st.empty()) { Object* o = st.back(); st.pop_back();
                  if (o->getType() == ObjectType::camera) cam = (Camera*)o;
                  for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
              if (!cam) { err = "w3dbounds: la camara no volvio del .w3d"; return false; }
              cam->SetRail("NoExiste"); }
            if (!SaveW3D(f)) { err = "w3dbounds: fallo el guardado con riel inexistente"; return false; }
            std::ostringstream cap2;
            old = std::cout.rdbuf(cap2.rdbuf());
            OpenProjectNow(f);
            std::cout.rdbuf(old);
            bool notifies = (cap2.str().find("RielTarget 'NoExiste'") != std::string::npos);
            printf("      [w3dcotas] camara con riel INEXISTENTE: sigue avisando %s\n", notifies?"OK":"MAL");
            if (!notifies) ok = false;
        }

        if (!ok) { err = "w3dbounds: alguna cota del lector o del armado de rutas no cierra"; return false; }
        printf("      [w3dcotas] OK (un .w3d corrupto falla limpio y rapido; las rutas relativas cuelgan del proyecto)\n");
        return true;
    }

    // ========================================================================
    //  contenedor <prefijo> : EL .w3d ES UN ARCHIVO (formato v4).
    //
    //  Es el contrato del formato, no un detalle: cada uno de estos casos, si se
    //  rompe, se lleva puesto trabajo del usuario.
    //    1) el .w3d guardado es un ZIP ESTILO OPENDOCUMENT: "mimetype" PRIMERA y
    //       sin comprimir (su contenido cae en el offset 38, que es donde file(1)
    //       busca la firma), project.json segundo, README.txt para el humano y el
    //       arbol de carpetas normativo adentro; NADA queda suelto al lado
    //    2) round-trip: guardar -> abrir -> guardar da BYTES IDENTICOS
    //    3) se abren los TRES formatos viejos (v3 JSON plano, v2 zip, texto
    //       Whisk3D{}) y al GUARDARLOS quedan convertidos a contenedor
    //    4) un guardado que falla A MITAD no destruye el archivo anterior
    //    5) una referencia INTERNA sin entrada ABORTA el guardado (sin esto el
    //       proyecto abriria "sin la textura" y no fallaria nada)
    //    6) dos proyectos en la MISMA carpeta no se pisan nada
    //    7) "guardar como" a otra carpeta da una copia AUTOCONTENIDA
    //    8) una ref EXTERNA ("ext:") sobrevive al round-trip y aparece en
    //       EXTERNALS.txt; NO se copia adentro
    //    9) un .w3d escrito ANTES del mimetype abre igual y al guardarlo queda
    //       con el mimetype adelante SIN perder ninguna entrada
    // ========================================================================
    // ---- zipentry <archivo.w3d> <nombre> [no] : ASSERT de que el contenedor v4
    //      TIENE (o no tiene) esa entrada. Sirve para verificar que un asset viaja
    //      DE VERDAD adentro del paquete y no solo "anda porque el archivo sigue en
    //      disco al lado" -- que es como se perdian en silencio los sidecars
    //      (<modelo>.pvs.json) al mandar el .w3d a otra maquina. ----
    if (cmd == "zipentry") {
        std::string arch, name, neg; ss >> arch >> name; ss >> neg;
        if (arch.empty() || name.empty()) { err = "zipentry: uso: zipentry <archivo.w3d> <entrada> [no]"; return false; }
        std::vector<W3dZipEntry> z;
        if (!W3dZipRead(arch, &z)) { err = "zipentry: '" + arch + "' no es un contenedor v4"; return false; }
        bool has = false;
        for (size_t i = 0; i < z.size() && !has; i++) if (z[i].name == name) has = true;
        printf("      [zipentrada] '%s' %s '%s' (%d entradas)\n",
               arch.c_str(), has ? "TIENE" : "NO tiene", name.c_str(), (int)z.size());
        const bool waitNo = (neg == "no");
        if (has == waitNo) {
            err = "zipentry: '" + arch + "' " + (has ? "TIENE" : "NO tiene") +
                  " la entrada '" + name + "' y se esperaba lo contrario";
            return false;
        }
        return true;
    }

    if (cmd == "container") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("container");
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern void RestartScene();
        extern std::string w3dPath;
        std::error_code ec;
        std::string dirA = pref + "_a", dirB = pref + "_b";
        std::filesystem::remove_all(dirA, ec); std::filesystem::remove_all(dirB, ec);
        std::filesystem::create_directories(dirA, ec); std::filesystem::create_directories(dirB, ec);
        bool ok = true;

        // ---- un proyecto minimo pero REAL: una escena UI con textura y script ----
        std::string tex = dirA + "/pausa.png", lua = dirA + "/menu.lua", ext = pref + "_afuera.png";
        std::string ico = dirA + "/icono.png";
        { FILE* f = fopen(tex.c_str(), "wb"); if (f) { fputs("PNG-DE-MENTIRA", f); fclose(f); } }
        { FILE* f = fopen(ico.c_str(), "wb"); if (f) { fputs("PNG-DEL-ICONO", f); fclose(f); } }
        { FILE* f = fopen(lua.c_str(), "wb"); if (f) { fputs("function start() end\n", f); fclose(f); } }
        { FILE* f = fopen(ext.c_str(), "wb"); if (f) { fputs("PNG-DE-AFUERA", f); fclose(f); } }
        RestartScene(); PlayAnimation = false;
        w3dPath.clear();
        UI* u = new UI(NULL);
        W3dRenameObject(u, "Menu Principal", false);
        Image2D* img = new Image2D(u);
        W3dRenameObject(img, "Fondo", false);
        img->texture = tex;
        if (!u->scriptData) u->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = lua; u->scriptData->scripts.push_back(e); }
        g_projIcon = ico;
        DeselectAll(); ActiveObj = NULL;

        const std::string p1 = dirA + "/uno.w3d";
        if (!SaveW3D(p1)) { err = "container: fallo el guardado"; return false; }

        // ---- 1) es un ZIP con el arbol adentro y NADA suelto al lado ----
        {
            std::vector<W3dZipEntry> z;
            bool isZip = W3dZipRead(p1, &z);
            bool mimeFirst = !z.empty() && z[0].name == "mimetype";
            bool jsonFirst = z.size() > 1 && z[1].name == "project.json";
            bool hasEsc = false, hasScr = false, hasTex = false, hasIco = false;
            for (size_t i = 0; i < z.size(); i++) {
                const std::string& n = z[i].name;
                if (n.compare(0, 7, "scenes/") == 0)  hasEsc = true;
                if (n.compare(0, 8, "scripts/") == 0)  hasScr = true;
                if (n.compare(0, 9, "textures/") == 0) hasTex = true;
                if (n.compare(0, 8, "project/") == 0) hasIco = true;
            }
            // el slug del nombre visible: "Menu Principal" -> menu_principal.w3dui
            bool slug = false;
            for (size_t i = 0; i < z.size(); i++)
                if (z[i].name == "scenes/menu_principal.w3dui") slug = true;
            int loose = 0;
            for (const auto& it : std::filesystem::directory_iterator(dirA, ec))
                if (it.is_regular_file() && it.path().filename() != "uno.w3d" &&
                    it.path().filename() != "pausa.png" && it.path().filename() != "icono.png" &&
                    it.path().filename() != "menu.lua") loose++;
            printf("      [contenedor] 1) zip=%s mimetype primero=%s json segundo=%s escenas/=%s "
                   "scripts/=%s texturas/=%s proyecto/=%s slug=%s archivos nuevos al lado=%d\n",
                   isZip?"si":"NO", mimeFirst?"si":"NO", jsonFirst?"si":"NO", hasEsc?"si":"NO",
                   hasScr?"si":"NO", hasTex?"si":"NO", hasIco?"si":"NO", slug?"si":"NO", loose);
            if (!isZip || !mimeFirst || !jsonFirst || !hasEsc || !hasScr || !hasTex ||
                !hasIco || !slug || loose) ok = false;
        }

        // ---- 1b) ESTILO OPENDOCUMENT: los primeros 74 bytes del archivo ----
        //  El local header del writer mide 30 bytes FIJOS (campo extra en cero),
        //  asi que "mimetype" cae en el offset 30 y su contenido en el 38, que es
        //  donde file(1) y xdg-mime buscan la firma. Se compara BYTE A BYTE
        //  contra lo que tiene que haber ahi; no alcanza con "la entrada esta".
        {
            std::vector<unsigned char> b;
            w3dFileSystem::ReadFileBytes(p1, b);
            const std::string mt = kW3dMimetype;
            bool pk        = b.size() > 4 && b[0]=='P' && b[1]=='K' && b[2]==3 && b[3]==4;
            bool nameOk    = b.size() >= 38 && std::string((const char*)&b[30], 8) == "mimetype";
            bool signature = b.size() >= 38 + mt.size() &&
                         std::string((const char*)&b[38], mt.size()) == mt;
            // STORE (metodo 0 en el offset 8) y sin campo extra (offset 28)
            bool store = b.size() > 29 && b[8] == 0 && b[9] == 0 && b[28] == 0 && b[29] == 0;
            // el tipo EXACTO y SIN salto final: justo despues ya arranca el local header de la entrada siguiente
            // (el largo sale del tipo: con "proyecto" eran 36 bytes, con "project" 35)
            const size_t end = 38 + mt.size();
            bool exact = b.size() > end + 1 && b[end - 1] != '\n' && b[end] == 'P' && b[end + 1] == 'K';
            printf("      [contenedor] 1b) ODF: PK\\3\\4=%s | 'mimetype' en el offset 30=%s | "
                   "'%s' en el 38=%s | STORE sin extra=%s | %d bytes sin \\n (PK en el %d)=%s\n",
                   pk?"OK":"MAL", nameOk?"OK":"MAL", mt.c_str(), signature?"OK":"MAL",
                   store?"OK":"MAL", (int)mt.size(), (int)end, exact?"OK":"MAL");
            if (!pk || !nameOk || !signature || !store || !exact) ok = false;
            // el README.txt esta y describe el arbol
            std::vector<W3dZipEntry> z; W3dZipRead(p1, &z);
            std::string readme;
            for (size_t i = 0; i < z.size(); i++)
                if (z[i].name == "README.txt") readme.assign(z[i].data.begin(), z[i].data.end());
            bool readmeOk = readme.find("project.json") != std::string::npos &&
                           readme.find("scenes/") != std::string::npos &&
                           readme.find("meshes/") != std::string::npos;
            printf("      [contenedor] 1c) README.txt: %d bytes, describe el arbol=%s\n",
                   (int)readme.size(), readmeOk?"OK":"MAL");
            if (!readmeOk) ok = false;
        }

        // ---- 2) round-trip: guardar -> abrir -> guardar da los MISMOS bytes ----
        //  Se compara el 2do guardado contra el 3ro: el PRIMERO sale de una escena
        //  recien creada en memoria, que todavia no paso por ABRIR (ahi es donde se
        //  fijan cosas como la seleccion de paleta derivada o el archivo de la
        //  escena). De ahi en adelante el archivo tiene que ser estable para siempre.
        std::vector<unsigned char> b1, b2;
        OpenProjectNow(p1);
        if (!SaveW3D(p1)) { err = "container: fallo el re-guardado"; return false; }
        w3dFileSystem::ReadFileBytes(p1, b1);
        OpenProjectNow(p1);
        if (!SaveW3D(p1)) { err = "container: fallo el tercer guardado"; return false; }
        w3dFileSystem::ReadFileBytes(p1, b2);
        printf("      [contenedor] 2) round-trip guardar->abrir->guardar byte a byte: %s (%d vs %d)\n",
               (b1 == b2 && !b1.empty()) ? "OK" : "MAL", (int)b1.size(), (int)b2.size());
        if (b1 != b2 || b1.empty()) {
            ok = false;
            // diagnostico: que entrada aparecio, desaparecio o cambio de tamano
            std::vector<W3dZipEntry> zb;
            if (W3dZipRead(p1, &zb))
                for (size_t i = 0; i < zb.size(); i++)
                    printf("      [contenedor]    2do guardado: %6d  %s\n",
                           (int)zb[i].data.size(), zb[i].name.c_str());
        }

        // ---- 6) OTRO proyecto en la MISMA carpeta no le toca nada al primero ----
        {
            const std::string p2 = dirA + "/dos.w3d";
            if (!SaveW3D(p2)) { err = "container: fallo el segundo proyecto"; return false; }
            std::vector<unsigned char> b1b;
            w3dFileSystem::ReadFileBytes(p1, b1b);
            printf("      [contenedor] 6) dos proyectos en la misma carpeta: uno.w3d intacto=%s\n",
                   (b1b == b2) ? "OK" : "MAL");
            if (b1b != b2) ok = false;
        }

        // ---- 7) "guardar como" a OTRA carpeta: copia autocontenida, UN archivo ----
        {
            const std::string p3 = dirB + "/copia.w3d";
            OpenProjectNow(p1);
            w3dPath = p1;
            if (!SaveW3D(p3)) { err = "container: fallo el guardar-como"; return false; }
            std::vector<W3dZipEntry> z;
            bool zz = W3dZipRead(p3, &z);
            bool hasAll = false;
            for (size_t i = 0; i < z.size(); i++)
                if (z[i].name.compare(0, 9, "textures/") == 0) hasAll = true;
            int loose = 0;
            for (const auto& it : std::filesystem::directory_iterator(dirB, ec))
                if (it.is_regular_file() && it.path().filename() != "copia.w3d") loose++;
            printf("      [contenedor] 7) guardar como a otra carpeta: zip=%s con texturas=%s "
                   "archivos sueltos=%d (esperado 0)\n", zz?"si":"NO", hasAll?"si":"NO", loose);
            if (!zz || !hasAll || loose) ok = false;
            w3dPath.clear();
        }

        // ---- 4) un guardado que falla A MITAD deja el archivo ANTERIOR intacto ----
        {
            OpenProjectNow(p1);
            g_w3dFailWriting = true;
            bool failed = !SaveW3D(p1);
            g_w3dFailWriting = false;
            std::vector<unsigned char> b3;
            bool intact = w3dFileSystem::ReadFileBytes(p1, b3) && b3 == b2;
            bool noTmp = !w3dFileSystem::FileExists(p1 + ".w3dtmp");
            printf("      [contenedor] 4) guardado a medias: devuelve false=%s | uno.w3d intacto=%s | "
                   "sin .w3dtmp=%s\n", failed?"OK":"MAL", intact?"OK":"MAL", noTmp?"OK":"MAL");
            if (!failed || !intact || !noTmp) ok = false;
        }

        // ---- 5) una referencia INTERNA sin entrada ABORTA el guardado ----
        {
            OpenProjectNow(p1);
            g_w3dContForgetOne = true;
            bool abort = !SaveW3D(p1);
            g_w3dContForgetOne = false;
            std::vector<unsigned char> b4;
            bool intact = w3dFileSystem::ReadFileBytes(p1, b4) && b4 == b2;
            printf("      [contenedor] 5) ref interna sin entrada: ABORTA=%s | uno.w3d intacto=%s\n",
                   abort?"OK":"MAL", intact?"OK":"MAL");
            if (!abort || !intact) ok = false;
        }

        // ---- 3) los TRES formatos viejos abren y al guardar quedan convertidos ----
        {
            // (a) v3: JSON plano con la escena y el script sueltos al lado
            std::string dirV = pref + "_old";
            std::filesystem::remove_all(dirV, ec); std::filesystem::create_directories(dirV, ec);
            { FILE* f = fopen((dirV + "/tex.png").c_str(), "wb"); if (f) { fputs("PNG", f); fclose(f); } }
            std::string uiV =
                "{\n \"version\": 1,\n \"name\": \"EscenaVieja\",\n \"children\": [\n"
                "  { \"type\": \"image\", \"name\": \"Img\", \"texture\": \"tex.png\", \"children\": [] }\n ]\n}\n";
            { FILE* f = fopen((dirV + "/vieja.w3dui").c_str(), "wb"); if (f) { fputs(uiV.c_str(), f); fclose(f); } }
            std::string jsonV =
                "{\n \"version\": 3,\n \"fps\": 30,\n \"scene\": { \"objects\": [\n"
                "  { \"type\": \"ui\", \"file\": \"vieja.w3dui\" }\n ] },\n \"layout\": \"2d\"\n}\n";
            std::string pV3 = dirV + "/v3.w3d";
            { FILE* f = fopen(pV3.c_str(), "wb"); if (f) { fputs(jsonV.c_str(), f); fclose(f); } }
            OpenProjectNow(pV3);
            int uis3 = 0;
            if (SceneCollection) for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::ui) uis3++;
            bool g3 = SaveW3D(pV3);
            std::vector<W3dZipEntry> z3;
            bool conv3 = g3 && W3dZipRead(pV3, &z3);
            bool texInside = false;
            for (size_t i = 0; i < z3.size(); i++)
                if (z3[i].name.compare(0, 9, "textures/") == 0) texInside = true;
            printf("      [contenedor] 3a) v3 JSON plano: abre %d escena(s) | convertido a zip=%s | "
                   "la textura entro=%s\n", uis3, conv3?"OK":"MAL", texInside?"OK":"MAL");
            if (uis3 != 1 || !conv3 || !texInside) ok = false;

            // (b) v2: el zip viejo con scene.json adentro
            std::string pV2 = dirV + "/v2.w3d";
            { W3dZipWriter w;
              w.AddText("scene.json", jsonV);
              w.AddText("vieja.w3dui", uiV);
              w.AddText("tex.png", "PNG");
              if (!w.Save(pV2)) { err = "container: no pude fabricar el .w3d v2"; return false; } }
            OpenProjectNow(pV2);
            int uis2 = 0;
            if (SceneCollection) for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::ui) uis2++;
            bool g2 = SaveW3D(pV2);
            std::vector<W3dZipEntry> z2;
            bool conv2 = false;
            if (g2 && W3dZipRead(pV2, &z2))
                for (size_t i = 0; i < z2.size(); i++)
                    if (z2[i].name == "project.json") conv2 = true;
            printf("      [contenedor] 3b) v2 zip viejo: abre %d escena(s) | convertido a contenedor=%s\n",
                   uis2, conv2?"OK":"MAL");
            if (uis2 != 1 || !conv2) ok = false;

            // (c) el texto viejo Whisk3D { ... }
            std::string pTx = dirV + "/texto.w3d";
            { FILE* f = fopen(pTx.c_str(), "wb");
              if (f) { fputs("Whisk3D {\n  Scene {\n    Camera {\n      name: \"CamaraVieja\"\n    }\n  }\n"
                             "  Layout {\n    Viewport3D\n  }\n}\n", f); fclose(f); } }
            OpenProjectNow(pTx);
            int cams = 0;
            if (SceneCollection) for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::camera) cams++;
            bool gT = SaveW3D(pTx);
            std::vector<W3dZipEntry> zT;
            bool convT = false;
            if (gT && W3dZipRead(pTx, &zT))
                for (size_t i = 0; i < zT.size(); i++)
                    if (zT[i].name == "project.json") convT = true;
            printf("      [contenedor] 3c) texto viejo Whisk3D{}: abre %d camara(s) | convertido=%s\n",
                   cams, convT?"OK":"MAL");
            if (cams < 1 || !convT) ok = false;
        }

        // ---- 8) una ref EXTERNA ("ext:") sobrevive y NO se copia adentro ----
        {
            OpenProjectNow(p1);
            // marcar la textura del widget como externa (lo que hara la casilla
            // "Referenciar sin copiar" del file browser)
            Object* background = NULL;
            { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
              while (!st.empty()) { Object* o = st.back(); st.pop_back();
                  if (o->name == "Fondo") background = o;
                  for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
            if (!background) { err = "container: no encontre el widget Fondo al reabrir"; return false; }
            ((Image2D*)background)->texture = ext;
            W3dExternalRefMark(ext);
            if (!SaveW3D(p1)) { err = "container: fallo el guardado con externo"; return false; }
            std::vector<W3dZipEntry> z;
            std::string external, uiTxt;
            bool zz = W3dZipRead(p1, &z);
            for (size_t i = 0; i < z.size(); i++) {
                if (z[i].name == "EXTERNALS.txt") external.assign(z[i].data.begin(), z[i].data.end());
                if (z[i].name.compare(0, 7, "scenes/") == 0) uiTxt.assign(z[i].data.begin(), z[i].data.end());
            }
            bool hasList  = external.find(ext) != std::string::npos &&
                             external.find("EXISTE") != std::string::npos;
            bool refWithExt = uiTxt.find("\"ext:") != std::string::npos;
            // y el archivo externo NO viajo adentro
            bool notCopied = true;
            for (size_t i = 0; i < z.size(); i++)
                if (!z[i].data.empty() &&
                    std::string(z[i].data.begin(), z[i].data.end()) == "PNG-DE-AFUERA") notCopied = false;
            printf("      [contenedor] 8) externo: EXTERNALS.txt lo lista=%s | el .w3dui usa \"ext:\"=%s | "
                   "NO se copio adentro=%s\n", hasList?"OK":"MAL", refWithExt?"OK":"MAL", notCopied?"OK":"MAL");
            if (!zz || !hasList || !refWithExt || !notCopied) ok = false;
            // ...y al reabrir la ref vuelve a apuntar al archivo de disco
            OpenProjectNow(p1);
            Object* f2 = NULL;
            { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
              while (!st.empty()) { Object* o = st.back(); st.pop_back();
                  if (o->name == "Fondo") f2 = o;
                  for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
            bool returns = f2 && ((Image2D*)f2)->texture == ext;
            printf("      [contenedor] 8b) al reabrir, el externo apunta al archivo de disco: %s (%s)\n",
                   returns?"OK":"MAL", f2 ? ((Image2D*)f2)->texture.c_str() : "(sin widget)");
            if (!returns) ok = false;
        }

        // ---- 9) un .w3d escrito ANTES del mimetype (project.json primero) abre
        //         igual y al guardarlo queda con el mimetype adelante, SIN perder
        //         ninguna entrada. Es la migracion silenciosa del estilo ODF.
        {
            std::vector<W3dZipEntry> z0;
            if (!W3dZipRead(p1, &z0)) { err = "container: no pude releer uno.w3d"; return false; }
            const std::string p40 = dirA + "/viejo40.w3d";
            { W3dZipWriter w;
              for (size_t i = 0; i < z0.size(); i++)
                  if (z0[i].name == "project.json") w.Add(z0[i].name, z0[i].data);
              for (size_t i = 0; i < z0.size(); i++)
                  if (z0[i].name != "project.json" && z0[i].name != "mimetype" &&
                      z0[i].name != "README.txt") w.Add(z0[i].name, z0[i].data);
              if (!w.Save(p40)) { err = "container: no pude fabricar el .w3d sin mimetype"; return false; } }
            std::set<std::string> before;
            { std::vector<W3dZipEntry> za; W3dZipRead(p40, &za);
              for (size_t i = 0; i < za.size(); i++)
                  if (!W3dIsServiceEntry(za[i].name)) before.insert(za[i].name); }
            OpenProjectNow(p40);
            bool g40 = SaveW3D(p40);
            std::vector<W3dZipEntry> z4;
            bool read = g40 && W3dZipRead(p40, &z4);
            bool mimeForward = read && z4.size() > 1 && z4[0].name == "mimetype" &&
                                z4[1].name == "project.json";
            bool hasReadme = false;
            std::set<std::string> after;
            for (size_t i = 0; i < z4.size(); i++) {
                if (z4[i].name == "README.txt") hasReadme = true;
                if (!W3dIsServiceEntry(z4[i].name)) after.insert(z4[i].name);
            }
            bool nothingLost = (before == after) && !before.empty();
            printf("      [contenedor] 9) .w3d sin mimetype (formato anterior): abre y guarda=%s | "
                   "mimetype primero=%s | README.txt=%s | entradas %d->%d sin perder nada=%s\n",
                   g40?"OK":"MAL", mimeForward?"OK":"MAL", hasReadme?"OK":"MAL",
                   (int)before.size(), (int)after.size(), nothingLost?"OK":"MAL");
            if (!g40 || !mimeForward || !hasReadme || !nothingLost) {
                ok = false;
                for (std::set<std::string>::iterator it = before.begin(); it != before.end(); ++it)
                    if (!after.count(*it)) printf("      [contenedor]    se perdio: %s\n", it->c_str());
            }
        }

        g_projIcon.clear();
        RestartScene();
        if (!ok) { err = "container: el formato v4 no cumple su contrato (ver arriba)"; return false; }
        printf("      [contenedor] OK (zip estilo ODF con el mimetype primero y el arbol adentro, "
               "round-trip estable, 3 formatos viejos + el v4 sin mimetype migrados, fallo a mitad "
               "sin danio, verificacion previa, externos a la vista)\n");
        return true;
    }

    // ========================================================================
    //  migrar <carpeta ui de Whisk3D-Examples> <scratch>: LOS 4 PROYECTOS DEL
    //  DUENO abren, se guardan como contenedor y REABREN IGUALES.
    //
    //  Sobre COPIAS (nunca se toca el repo). Por cada proyecto:
    //    - abrir el .w3d v3 y tomar una HUELLA del arbol en memoria (objetos con
    //      su transform + el arbol 2D de cada escena con sus texturas, fuentes y
    //      scripts)
    //    - guardar (migra a contenedor), reabrir y exigir la MISMA huella
    //    - re-guardar y exigir BYTES IDENTICOS
    //    - que no quede ningun archivo NUEVO suelto al lado
    // ========================================================================
    if (cmd == "migrate") {
        std::string dirUi, dst; ss >> dirUi >> dst;
        if (dirUi.empty() || dst.empty()) { err = "migrate: uso: migrate <carpeta ui> <scratch>"; return false; }
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        std::error_code ec;
        std::filesystem::remove_all(dst, ec);
        std::filesystem::create_directories(dst, ec);
        const char* projs[] = { "calculadora", "console", "hola", "whiskpaddle", 0 };
        bool ok = true;
        for (int k = 0; projs[k]; k++) {
            std::string src = dirUi + "/" + projs[k];
            std::string dir = dst + "/" + projs[k];
            if (!std::filesystem::exists(src)) { err = std::string("migrate: no existe ") + src; return false; }
            // copia LIMPIA: el .w3d + content/ (nada de build/ ni platform-build/)
            std::filesystem::create_directories(dir, ec);
            for (const auto& it : std::filesystem::directory_iterator(src, ec))
                if (it.is_regular_file() && it.path().extension() == ".w3d")
                    std::filesystem::copy_file(it.path(), std::filesystem::path(dir) / it.path().filename(), ec);
            if (std::filesystem::exists(std::filesystem::path(src) / "content"))
                std::filesystem::copy(std::filesystem::path(src) / "content",
                                      std::filesystem::path(dir) / "content",
                                      std::filesystem::copy_options::recursive, ec);
            std::string w3d = dir + "/" + projs[k] + ".w3d";
            if (!w3dFileSystem::FileExists(w3d)) { err = std::string("migrate: falta ") + w3d; return false; }
            int prevLoose = 0;
            for (const auto& it : std::filesystem::directory_iterator(dir, ec))
                if (it.is_regular_file()) prevLoose++;

            OpenProjectNow(w3d);
            std::string h1; MgFootprint(h1);
            if (!SaveW3D(w3d)) { err = std::string("migrate: fallo el guardado de ") + projs[k]; return false; }
            std::vector<unsigned char> g1;
            w3dFileSystem::ReadFileBytes(w3d, g1);
            OpenProjectNow(w3d);
            std::string h2; MgFootprint(h2);
            if (!SaveW3D(w3d)) { err = std::string("migrate: fallo el re-guardado de ") + projs[k]; return false; }
            std::vector<unsigned char> g2;
            w3dFileSystem::ReadFileBytes(w3d, g2);

            std::vector<W3dZipEntry> z;
            bool isZip = W3dZipRead(w3d, &z);
            int afterLoose = 0;
            for (const auto& it : std::filesystem::directory_iterator(dir, ec))
                if (it.is_regular_file()) afterLoose++;
            bool footprintOk = (h1 == h2) && !h1.empty();
            bool stable      = (g1 == g2) && !g1.empty();
            // ESTILO ODF sobre los proyectos de prueba: mimetype primero y
            // con la firma en el offset 38 (es lo que mira el escritorio), LEEME
            // adentro y ninguna entrada suelta en la raiz que no sea de servicio
            bool orderOdf = z.size() > 1 && z[0].name == "mimetype" &&
                            z[1].name == "project.json";
            const std::string mt = kW3dMimetype;
            bool signature = g2.size() >= 38 + mt.size() &&
                         std::string((const char*)&g2[38], mt.size()) == mt;
            bool hasReadme = false; int foreignRoot = 0;
            for (size_t i = 0; i < z.size(); i++) {
                if (z[i].name == "README.txt") hasReadme = true;
                if (z[i].name.find('/') == std::string::npos &&
                    !W3dIsServiceEntry(z[i].name)) foreignRoot++;
            }
            printf("      [migrar] %-12s zip=%s entradas=%2d | ODF mimetype+json=%s firma en el 38=%s "
                   "LEEME=%s raiz ajena=%d | arbol identico tras reabrir=%s | "
                   "round-trip byte a byte=%s | archivos al lado %d->%d\n",
                   projs[k], isZip?"si":"NO", (int)z.size(), orderOdf?"OK":"MAL", signature?"OK":"MAL",
                   hasReadme?"OK":"MAL", foreignRoot, footprintOk?"OK":"MAL",
                   stable?"OK":"MAL", prevLoose, afterLoose);
            if (!footprintOk) {
                printf("      [migrar]   antes : %s\n      [migrar]   despues: %s\n", h1.c_str(), h2.c_str());
            }
            if (!isZip || z.empty() || !footprintOk || !stable || afterLoose != prevLoose ||
                !orderOdf || !signature || !hasReadme || foreignRoot) ok = false;
        }
        if (!ok) { err = "migrate: algun ejemplo no sobrevive la migracion (ver arriba)"; return false; }
        printf("      [migrar] OK (los 4 proyectos del repo abren, migran a contenedor y reabren identicos)\n");
        return true;
    }

    // ---- ziphard [prefijo] : ENDURECIMIENTO del zip del Core (W3dZip) + el prefijo de
    //      las rutas relativas del .w3dui. El .w3d pasa a ser un CONTENEDOR ZIP, asi que
    //      W3dZipRead va a ser LA entrada de datos del editor: tiene que aguantar zips
    //      ajenos, corruptos y adversariales sin crashear ni reventar la RAM. Cubre:
    //        1) el zip valido abre y devuelve los bytes intactos (round-trip)
    //        2) los nombres se marcan UTF-8 (bit 11 del general purpose: sin el, un
    //           nombre con acento sale mojibake en los descompresores de Windows)
    //        3) 15 zips ENVENENADOS (offsets al borde del u32, origLen de 4 GB, CRC malo,
    //           "..", ruta absoluta, duplicado que solo difiere en mayusculas, truncado,
    //           vacio, sin EOCD, ...): todos tienen que devolver false, ninguno crashear
    //        4) el WRITER tampoco deja escribir nombres peligrosos ni duplicados
    //        5) FUZZ: 10.000 zips con 1 bit dado vuelta -> false o lectura coherente
    //        6) el prefijo de PathToSave (.w3dui): una carpeta HERMANA que empieza
    //           igual que el proyecto ("/p/proj-x" vs "/p/proj") NO es una ruta relativa
    if (cmd == "ziphard") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("ziphard");
        bool ok = true;
        const std::string txtA(700, 'A'), txtB = "contenido de la segunda entrada";
        const std::string nameUtf8 = "man\xc3\xb1" "ana.txt";   // "manana" con enie (UTF-8)

        // ---- zip VALIDO de referencia (el editor escribe STORE) ----
        std::string zOk = pref + "_ok.zip";
        {
            W3dZipWriter w;
            w.AddText("aa/bb.txt", txtA);
            w.AddText("cc/dd.txt", txtB);
            w.AddText(nameUtf8, "con enie");
            if (!w.Save(zOk)) { err = "ziphard: no pude escribir el zip de referencia"; return false; }
        }
        std::vector<unsigned char> base;
        if (!w3dFileSystem::ReadFileBytes(zOk, base) || base.empty())
            { err = "ziphard: no pude releer el zip de referencia"; return false; }

        // ---- 1) round-trip: abre y los bytes son los mismos ----
        {
            std::vector<W3dZipEntry> e;
            bool read = W3dZipRead(zOk, &e);
            bool cont = read && e.size() == 3 &&
                        e[0].name == "aa/bb.txt" &&
                        std::string(e[0].data.begin(), e[0].data.end()) == txtA &&
                        std::string(e[1].data.begin(), e[1].data.end()) == txtB &&
                        e[2].name == nameUtf8;
            printf("      [ziphard] zip valido: abre=%s entradas=%d contenido=%s\n",
                   read?"OK":"MAL", (int)e.size(), cont?"OK":"MAL");
            if (!cont) ok = false;
        }
        // ---- 2) bit 11 (nombre UTF-8) en el local header Y en el central ----
        {
            size_t cd = ZhFindNext(base, 0x02014B50, 0);
            unsigned fLoc = ZhR16(base, 6), fCenter = (cd == (size_t)-1) ? 0 : ZhR16(base, cd + 8);
            bool utf8 = (fLoc & 0x800) && (fCenter & 0x800);
            printf("      [ziphard] flag UTF-8 (0x800): local=0x%03X central=0x%03X %s\n",
                   fLoc, fCenter, utf8?"OK":"MAL");
            if (!utf8) ok = false;
        }
        // ---- 3) los 15 zips envenenados: TODOS tienen que ser rechazados ----
        {
            const char* names[15] = {
                "offset local 0xFFFFFFF0", "cdIni 0xFFFFFFF0", "compLen 0xFFFFFFF0",
                "DEFLATE con origLen 4 GB", "CRC32 que no coincide", "nombre con '..'",
                "name ABSOLUTO", "duplicado solo en mayusculas", "truncado a la mitad",
                "archivo vacio", "sin EOCD", "cantidad de entradas 0xFFFF",
                "nombre con backslash", "nombre con caracter de control",
                "getName local != getName central"
            };
            std::string zM = pref + "_malo.zip";
            for (int c = 0; c < 15; c++) {
                std::vector<unsigned char> d;
                if (!ZhMake(c + 1, base, d))
                    { err = std::string("ziphard: no pude fabricar el caso ") + names[c]; return false; }
                if (!ZhWrite(zM, d)) { err = "ziphard: no pude escribir el zip envenenado"; return false; }
                std::vector<W3dZipEntry> e;
                bool read = W3dZipRead(zM, &e);
                printf("      [ziphard] %-32s -> %s\n", names[c],
                       read ? "ABRIO <-- MAL" : "rechazado OK");
                if (read) ok = false;
            }
        }
        // ---- 4) el WRITER tampoco escribe nombres peligrosos ni duplicados ----
        {
            std::string zW = pref + "_writer.zip";
            struct { const char* n1; const char* n2; const char* that; } cases[] = {
                { "../fuera.txt", NULL, "nombre con '..'" },
                { "/etc/passwd",  NULL, "name ABSOLUTO" },
                { "a\\b.txt",     NULL, "nombre con backslash" },
                { "Cubo.png", "cubo.png", "duplicado solo en mayusculas" },
            };
            for (int c = 0; c < 4; c++) {
                W3dZipWriter w;
                w.AddText(cases[c].n1, "x");
                if (cases[c].n2) w.AddText(cases[c].n2, "y");
                bool saved = w.Save(zW);
                printf("      [ziphard] writer: %-30s -> %s\n", cases[c].that,
                       saved ? "GUARDO <-- MAL" : "rechazado OK");
                if (saved) ok = false;
            }
            // ...y el caso normal sigue guardando
            W3dZipWriter w; w.AddText("Cubo.png", "x"); w.AddText("otra/cosa.png", "y");
            if (!w.Save(zW)) { err = "ziphard: el writer rechaza un zip que es VALIDO"; return false; }
        }
        // ---- 5) FUZZ: 10.000 zips con UN bit dado vuelta ----
        {
            std::string zF = pref + "_fuzz.zip";
            const size_t kLimit = 64u * 1024u * 1024u;   // ni un zip corrupto puede pedir mas
            unsigned seed = 20250803u;                   // determinista: un fallo se repite
            int opened = 0, equal = 0;
            size_t maxBytes = 0;
            std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
            for (int it = 0; it < 10000; it++) {
                std::vector<unsigned char> d = base;
                seed = seed * 1103515245u + 12345u;
                size_t bit = (seed >> 8) % (d.size() * 8);
                d[bit >> 3] ^= (unsigned char)(1u << (bit & 7));
                if (d == base) continue;
                if (!ZhWrite(zF, d)) { err = "ziphard: no pude escribir el zip del fuzz"; return false; }
                std::vector<W3dZipEntry> e;
                if (!W3dZipRead(zF, &e)) continue;      // rechazarlo SIEMPRE es valido
                opened++;
                size_t tot = 0;
                for (size_t i = 0; i < e.size(); i++) {
                    tot += e[i].data.size();
                    // lo que abrio tiene que ser COHERENTE: nombre usable (nada de
                    // absolutos ni "..") y datos adentro de la cota
                    const std::string& n = e[i].name;
                    if (n.empty() || n[0] == '/' || n.find("..") != std::string::npos ||
                        n.find('\\') != std::string::npos) {
                        printf("      [ziphard] fuzz it=%d: nombre PELIGROSO aceptado '%s'\n", it, n.c_str());
                        ok = false;
                    }
                }
                if (tot > maxBytes) maxBytes = tot;
                if (tot > kLimit) {
                    printf("      [ziphard] fuzz it=%d: %d bytes descomprimidos (tope %d)\n",
                           it, (int)tot, (int)kLimit);
                    ok = false;
                }
                if (e.size() == 3 && e[0].data.size() == txtA.size()) equal++;
            }
            printf("      [ziphard] fuzz 10000 bits: abrieron=%d (intactos=%d) maxBytes=%d %.2fs OK\n",
                   opened, equal, (int)maxBytes, CtSeconds(t0));
        }
        // ---- 6) el PREFIJO de las rutas relativas del .w3dui (carpeta hermana) ----
        {
            extern void RestartScene();
            std::string dir = pref + "_proj", dirX = pref + "_proj-x";
            try {
                std::filesystem::remove_all(dir); std::filesystem::remove_all(dirX);
                std::filesystem::create_directories(dir);
                std::filesystem::create_directories(dirX);
            } catch (...) { err = "ziphard: no pude preparar las carpetas del test de rutas"; return false; }
            RestartScene();
            PlayAnimation = false;
            UI* u = new UI(NULL);
            W3dRenameObject(u, "Rutas", false);
            Image2D* inside = new Image2D(u);
            inside->texture = dir + "/ok.png";        // ADENTRO del proyecto -> relativa
            Image2D* sibling = new Image2D(u);
            sibling->texture = dirX + "/a.png";       // carpeta HERMANA -> tiene que quedar ABSOLUTA
            DeselectAll(); ActiveObj = NULL;
            std::string w3dui = dir + "/rutas.w3dui";
            if (!UI2DSave(u, w3dui, dir)) { err = "ziphard: no pude guardar el .w3dui"; return false; }
            std::string txt;
            if (!QsReadText(w3dui, txt)) { err = "ziphard: no pude releer el .w3dui"; return false; }
            bool rel    = txt.find("\"texture\": \"ok.png\"") != std::string::npos;
            bool abs    = txt.find("\"texture\": \"" + dirX + "/a.png\"") != std::string::npos;
            bool broken = txt.find("\"texture\": \"-x/a.png\"") != std::string::npos;
            printf("      [ziphard] rutas .w3dui: adentro->relativa=%s hermana->absoluta=%s rota('-x/a.png')=%s\n",
                   rel?"OK":"MAL", abs?"OK":"MAL", broken?"SI <-- MAL":"no OK");
            if (!rel || !abs || broken) ok = false;
            // ...y la carga las resuelve de vuelta a las mismas rutas de disco
            UI* u2 = UI2DLoad(w3dui);
            bool returns = false;
            if (u2) {
                int n = 0;
                for (size_t i = 0; i < u2->Childrens.size(); i++)
                    if (u2->Childrens[i]->getType() == ObjectType::image2d) {
                        Image2D* im = (Image2D*)u2->Childrens[i];
                        if (im->texture == dir + "/ok.png" || im->texture == dirX + "/a.png") n++;
                    }
                returns = (n == 2);
            }
            printf("      [ziphard] rutas .w3dui: round-trip de la carga %s\n", returns?"OK":"MAL");
            if (!returns) ok = false;
        }
        if (!ok) { err = "ziphard: el zip o el prefijo de rutas no aguantan (ver arriba)"; return false; }
        printf("      [ziphard] OK (zip corrupto/adversarial rechazado sin crashear + rutas relativas con separador)\n");
        return true;
    }

    // ---- zipidx [prefijo] [carpeta con zips de verdad] : EL LECTOR POR INDICE
    //      (el .w3d que se MONTA en vez de extraerse). Verifica que ve exactamente lo
    //      mismo que el lector viejo entrada por entrada, que el escritor incremental
    //      y CopyFrom dan bytes IDENTICOS al escritor en lote, y —lo que justifica
    //      todo— que ABRIR no levanta el archivo entero a RAM. ----
    if (cmd == "zipidx") {
        std::string pref, scan; ss >> pref >> scan;
        if (pref.empty()) pref = W3dDebugFile("zipidx");
        bool ok = true;

        // --- el zip de referencia: un .w3d "v2" (scene.json + content/) con un
        //     asset binario grande y un nombre UTF-8. NOTA HONESTA: en el arbol no
        //     quedo ningun .w3d v2 de verdad (todos los de hoy son JSON plano), asi
        //     que el v2 se FABRICA; los zips reales se prueban con el 2do argumento.
        std::string zA = pref + "_a.zip";
        std::vector<std::string> names, data;
        names.push_back("scene.json");          data.push_back("{\n  \"version\": 3\n}\n");
        names.push_back("content/menu.w3dui"); data.push_back(std::string(30000, 'u'));
        names.push_back("content/menu.lua");   data.push_back("function start() end\n");
        {   // binario con TODOS los valores de byte (que no se coma un 0x00 ni un 0x1A)
            std::string bin; bin.reserve(262144);
            unsigned s = 12345u;
            for (int i = 0; i < 262144; i++) { s = s * 1103515245u + 12345u; bin += (char)(unsigned char)(s >> 24); }
            names.push_back("content/assets/icono.png"); data.push_back(bin);
        }
        names.push_back("man\xc3\xb1" "ana.txt"); data.push_back("nombre con enie");
        {
            W3dZipWriter w;
            for (size_t i = 0; i < names.size(); i++) w.AddText(names[i], data[i]);
            if (!w.Save(zA)) { err = "zipidx: no pude escribir el zip de referencia"; return false; }
        }

        // --- 1) ENTRADA POR ENTRADA contra el lector viejo ---
        {
            std::vector<W3dZipEntry> old;
            bool readOld = W3dZipRead(zA, &old);
            W3dZipReader L;
            bool opened = L.Open(zA);
            bool equal  = readOld && opened && L.Count() == old.size() && !old.empty();
            int compared = 0;
            for (size_t i = 0; equal && i < old.size(); i++) {
                std::vector<unsigned char> d;
                if (!L.Exists(old[i].name)) { equal = false; break; }
                if (L.Size(old[i].name) != (unsigned)old[i].data.size()) { equal = false; break; }
                if (!L.Read(old[i].name, d) || d != old[i].data) { equal = false; break; }
                compared++;
            }
            // el LISTADO respeta el orden del directorio central
            std::vector<std::string> list; L.List(list);
            bool order = (list.size() == old.size());
            for (size_t i = 0; order && i < list.size(); i++) if (list[i] != old[i].name) order = false;
            // una entrada que no esta: false y el 'out' queda LIMPIO (no a medias)
            std::vector<unsigned char> garbage(3, 0xAB);
            bool notIs = !L.Read("no/esta.txt", garbage) && garbage.empty();
            printf("      [zipidx] indice vs lector viejo: %d/%d entradas identicas orden=%s inexistente=%s\n",
                   compared, (int)old.size(), order?"OK":"MAL", notIs?"OK":"MAL");
            if (!equal || !order || !notIs) ok = false;
        }

        // --- 2) ESCRITOR INCREMENTAL: los mismos bytes que el escritor en lote ---
        std::string zB = pref + "_b.zip";
        {
            W3dZipWriter w;
            if (!w.OpenWriting(zB)) { err = "zipidx: no pude abrir el zip incremental"; return false; }
            for (size_t i = 0; i < names.size(); i++)
                if (!w.WriteText(names[i], data[i])) { err = "zipidx: fallo Escribir()"; return false; }
            if (!w.Close()) { err = "zipidx: fallo Cerrar() del incremental"; return false; }
            std::vector<unsigned char> a, b;
            bool law = w3dFileSystem::ReadFileBytes(zA, a) && w3dFileSystem::ReadFileBytes(zB, b);
            bool idem = law && !a.empty() && a == b;
            printf("      [zipidx] incremental vs lote: %d vs %d bytes, identicos=%s\n",
                   (int)a.size(), (int)b.size(), idem?"OK":"MAL");
            if (!idem) ok = false;
        }

        // --- 3) CopyFrom: reenvasar SIN recomprimir da el mismo archivo ---
        std::string zC = pref + "_c.zip";
        {
            W3dZipReader L;
            if (!L.Open(zA)) { err = "zipidx: no pude reabrir el zip para CopiarDe"; return false; }
            W3dZipWriter w;
            if (!w.OpenWriting(zC)) { err = "zipidx: no pude abrir el zip de CopiarDe"; return false; }
            for (size_t i = 0; i < names.size(); i++)
                if (!w.CopyFrom(L, names[i])) { err = "zipidx: fallo CopiarDe()"; return false; }
            if (!w.Close()) { err = "zipidx: fallo Cerrar() tras CopiarDe"; return false; }
            std::vector<unsigned char> a, c;
            bool law = w3dFileSystem::ReadFileBytes(zA, a) && w3dFileSystem::ReadFileBytes(zC, c);
            bool idem = law && !a.empty() && a == c;
            printf("      [zipidx] CopiarDe (sin recomprimir) byte a byte: %s\n", idem?"OK":"MAL");
            if (!idem) ok = false;
        }

        // --- 4) el incremental tampoco acepta nombres peligrosos, y no deja restos ---
        {
            std::string zM = pref + "_malo.zip";
            remove(zM.c_str());
            W3dZipWriter w;
            bool opened = w.OpenWriting(zM);
            bool r1 = w.WriteText("../fuera.txt", "x");     // tiene que fallar
            bool r2 = w.WriteText("ok.txt", "x");           // tras el fallo, TODO falla
            bool closed   = w.Close();
            bool remained = w3dFileSystem::FileExists(zM);
            printf("      [zipidx] incremental hostil: abrio=%s '..'=%s siguiente=%s cerro=%s archivo_a_medias=%s\n",
                   opened?"si":"no", r1?"ESCRIBIO <-- MAL":"rechazado OK", r2?"ESCRIBIO <-- MAL":"cortado OK",
                   closed?"CERRO <-- MAL":"fallo OK", remained?"QUEDO <-- MAL":"borrado OK");
            if (!opened || r1 || r2 || closed || remained) ok = false;
            // y el duplicado que solo difiere en mayusculas
            W3dZipWriter w2;
            bool ab2 = w2.OpenWriting(zM);
            bool d1 = w2.WriteText("Cubo.png", "x");
            bool d2 = w2.WriteText("cubo.png", "y");
            w2.Abort();
            printf("      [zipidx] incremental duplicado case-folded: primera=%s segunda=%s\n",
                   d1?"OK":"MAL", d2?"ESCRIBIO <-- MAL":"rechazado OK");
            if (!ab2 || !d1 || d2) ok = false;
        }

        // --- 5) LO QUE JUSTIFICA TODO: abrir NO levanta el archivo entero ---
        {
            std::string zG = pref + "_grande.zip";
            const int kEnt = 16, kSize = 512 * 1024;      // 8 MB en 16 entradas
            {
                std::string block((size_t)kSize, 'G');
                W3dZipWriter w;
                if (!w.OpenWriting(zG)) { err = "zipidx: no pude escribir el zip grande"; return false; }
                for (int i = 0; i < kEnt; i++) {
                    char n[64]; snprintf(n, sizeof(n), "textures/t%02d.bin", i);
                    block[0] = (char)('a' + i);          // que cada entrada sea distinta
                    if (!w.WriteText(n, block)) { err = "zipidx: fallo el zip grande"; return false; }
                }
                if (!w.Close()) { err = "zipidx: fallo el cierre del zip grande"; return false; }
            }
            long r0 = ZiRssKb();
            W3dZipReader* L = new W3dZipReader();
            bool opened = L->Open(zG);
            long r1 = ZiRssKb();
            std::vector<unsigned char> one;
            bool readOne = opened && L->Read("textures/t03.bin", one) && one.size() == (size_t)kSize;
            long r2 = ZiRssKb();
            delete L;
            // el lector VIEJO, para tener el numero contra que comparar
            long r3 = ZiRssKb();
            std::vector<W3dZipEntry>* all = new std::vector<W3dZipEntry>();
            bool readAll = W3dZipRead(zG, all);
            long r4 = ZiRssKb();
            delete all;
            long peakIndex = (r0 < 0 || r1 < 0) ? -1 : (r1 - r0);
            long oldPeak   = (r3 < 0 || r4 < 0) ? -1 : (r4 - r3);
            printf("      [zipidx] zip de %d MB: abrir por indice +%ld KB | una entrada +%ld KB | lector viejo +%ld KB\n",
                   (kEnt * kSize) / (1024 * 1024), peakIndex, (r2 < 0 || r1 < 0) ? -1 : (r2 - r1), oldPeak);
            if (!opened || !readOne || !readAll) ok = false;
            // cota: indexar 8 MB no puede costar mas de 1 MB (el directorio central
            // son ~50 bytes por entrada). Donde no se puede medir (peakIndex < 0) no se exige.
            if (peakIndex > 1024) {
                printf("      [zipidx] ABRIR levanto %ld KB: se esta cargando el archivo entero <-- MAL\n", peakIndex);
                ok = false;
            }
        }

        // --- 6) zips DE VERDAD (ej. el assets.zip que deja GuardarVersion) ---
        if (!scan.empty()) {
            std::vector<std::string> zips;
            try {
                for (std::filesystem::recursive_directory_iterator it(scan), end; it != end; ++it) {
                    if (!it->is_regular_file()) continue;
                    std::string p = it->path().string();
                    std::vector<unsigned char> cab;
                    FILE* fp = fopen(p.c_str(), "rb");
                    if (!fp) continue;
                    unsigned char m[4] = {0,0,0,0};
                    size_t n = fread(m, 1, 4, fp);
                    fclose(fp);
                    if (n == 4 && m[0]=='P' && m[1]=='K' && m[2]==3 && m[3]==4) zips.push_back(p);
                }
            } catch (...) { }
            int okZips = 0;
            for (size_t i = 0; i < zips.size(); i++) {
                std::vector<W3dZipEntry> old;
                W3dZipReader L;
                bool a = W3dZipRead(zips[i], &old), b = L.Open(zips[i]);
                bool equal = a && b && L.Count() == old.size();
                for (size_t k = 0; equal && k < old.size(); k++) {
                    std::vector<unsigned char> d;
                    if (!L.Read(old[k].name, d) || d != old[k].data) equal = false;
                }
                printf("      [zipidx] real: %-52s %d entradas %s\n",
                       zips[i].c_str(), (int)old.size(), equal?"identico OK":"DISTINTO <-- MAL");
                if (equal) okZips++; else ok = false;
            }
            printf("      [zipidx] zips reales encontrados en %s: %d (identicos: %d)\n",
                   scan.c_str(), (int)zips.size(), okZips);
        }

        if (!ok) { err = "zipidx: el lector por indice no coincide con el viejo (ver arriba)"; return false; }
        printf("      [zipidx] OK (indice == lector viejo, incremental y CopiarDe byte identicos, abrir no carga el archivo)\n");
        return true;
    }
    // ---- mount [prefijo] : EL CONTENEDOR MONTADO. Un archivo pedido por
    //      ReadFileBytes (el camino por el que cargan texturas, fuentes, lua, .w3dui
    //      y GLB) tiene que salir DE ADENTRO del .w3d y no del disco, sin que ningun
    //      cargador se entere. Y al desmontar, todo vuelve al disco. ----
    if (cmd == "mount") {
        std::string pref; ss >> pref;
        // RELATIVO al CWD a proposito: el nombre de entrada del zip y la ruta de
        // disco tienen que ser EL MISMO string (es lo que se esta probando), y una
        // entrada de zip no puede ser absoluta ni tener "..". Se borra al terminar
        // bien; si el test FALLA queda para poder mirarlo.
        if (pref.empty()) pref = "w3dmontaje_tmp";
        bool ok = true;
        std::error_code ec;
        std::filesystem::remove_all(pref, ec);
        std::filesystem::create_directories(pref + "/textures", ec);
        std::filesystem::create_directories(pref + "/carpeta/textures", ec);
        const std::string relTex  = pref + "/textures/pausa.png";
        const std::string relOnly = pref + "/textures/soloZip.png";
        const std::string relDisk = pref + "/textures/soloDisco.png";
        if (!w3dFileSystem::WriteTextFile(relTex, "DISCO") ||
            !w3dFileSystem::WriteTextFile(relDisk, "SOLO-DISCO"))
            { err = "mount: no pude preparar los archivos de disco"; return false; }
        // el mismo layout, en una carpeta (backend StoreFolder)
        if (!w3dFileSystem::WriteTextFile(pref + "/carpeta/textures/pausa.png", "CARPETA"))
            { err = "mount: no pude preparar la carpeta del almacen"; return false; }
        // el contenedor: las MISMAS rutas, con otro contenido
        std::string w3d = pref + "/proyecto.w3d";
        {
            W3dZipWriter w;
            w.AddText("project.json", "{ \"version\": 4 }");
            w.AddText(relTex,  "ZIP");
            w.AddText(relOnly, "SOLO-ZIP");
            if (!w.Save(w3d)) { err = "mount: no pude escribir el contenedor"; return false; }
        }
        std::string absTex;
        try { absTex = std::filesystem::absolute(relTex).string(); } catch (...) { }

        // texto que devuelve ReadFileBytes (vacio = no se pudo leer)
        struct L { static std::string Read(const std::string& p) {
            std::vector<unsigned char> b;
            if (!w3dFileSystem::ReadFileBytes(p, b)) return std::string();
            return std::string(b.begin(), b.end());
        } };

        // --- SIN montar: todo sale del disco ---
        std::string prevTex = L::Read(relTex), prevOnly = L::Read(relOnly);
        bool noMount = (prevTex == "DISCO") && prevOnly.empty();
        printf("      [montaje] sin montar: pausa.png='%s' soloZip='%s' %s\n",
               prevTex.c_str(), prevOnly.c_str(), noMount?"OK":"MAL");
        if (!noMount) ok = false;

        // --- MONTADO: gana el contenedor, y lo que no esta adentro cae al disco ---
        {
            StoreZip alm;
            if (!alm.Open(w3d)) { err = "mount: no pude montar el contenedor"; return false; }
            W3dStoreMount(&alm);
            std::string tex = L::Read(relTex), only = L::Read(relOnly), disk = L::Read(relDisk);
            std::string abs = absTex.empty() ? std::string("DISCO") : L::Read(absTex);
            // el CWD puede no ser la raiz esperada: si la ruta absoluta no coincide con
            // el nombre de entrada, igual tiene que salir del disco
            bool good = (tex == "ZIP")          // sale de ADENTRO, no del disco
                     && (only == "SOLO-ZIP")    // solo existe adentro
                     && (disk == "SOLO-DISCO")  // no esta adentro -> disco (assets "ext:")
                     && (abs == "DISCO");       // una ruta ABSOLUTA nunca es una entrada
            printf("      [montaje] montado: pausa='%s' soloZip='%s' soloDisco='%s' absoluta='%s' %s\n",
                   tex.c_str(), only.c_str(), disk.c_str(), abs.c_str(), good?"OK":"MAL");
            if (!good) ok = false;
            // ...y el editor puede listar/consultar el contenedor sin extraerlo
            std::vector<std::string> list; alm.List(list);
            bool ready = (list.size() == 3) && alm.Exists("project.json") &&
                         !alm.Exists("no/existe.png") && alm.Size(relTex) == 3;
            printf("      [montaje] almacen: %d entradas, Existe/Tam %s\n", (int)list.size(), ready?"OK":"MAL");
            if (!ready) ok = false;
            W3dStoreUnmount();
        }
        // --- DESMONTADO: vuelve todo al disco (nada quedo pegado) ---
        {
            std::string tex = L::Read(relTex), only = L::Read(relOnly);
            bool returns = (tex == "DISCO") && only.empty();
            printf("      [montaje] desmontado: pausa='%s' soloZip='%s' %s\n",
                   tex.c_str(), only.c_str(), returns?"OK":"MAL");
            if (!returns) ok = false;
        }
        // --- el MISMO layout servido por una CARPETA (backend StoreFolder) ---
        {
            StoreFolder alm;
            if (!alm.Open(pref + "/carpeta")) { err = "mount: no pude montar la carpeta"; return false; }
            std::vector<unsigned char> d;
            bool lee = alm.Read("textures/pausa.png", d) &&
                       std::string(d.begin(), d.end()) == "CARPETA";
            // no se puede salir del layout: los nombres se validan igual que en el zip
            std::vector<unsigned char> outside;
            bool escapes = alm.Read("../textures/pausa.png", outside) || alm.Read("/etc/passwd", outside);
            std::vector<std::string> list; alm.List(list);
            printf("      [montaje] carpeta: lee='%s' escapa=%s listado=%d\n",
                   lee?"OK":"MAL", escapes?"SI <-- MAL":"no OK", (int)list.size());
            if (!lee || escapes || list.size() != 1) ok = false;
        }
        if (!ok) { err = "mount: el contenedor montado no se resuelve como corresponde (ver arriba)"; return false; }
        std::filesystem::remove_all(pref, ec);   // sin restos: son rutas RELATIVAS al CWD
        printf("      [montaje] OK (ReadFileBytes sale del .w3d montado sin tocar ningun cargador)\n");
        return true;
    }

    // ---- w3dm: EL FORMATO DE GEOMETRIA PROPIO (.w3dm). Etapa 1 del
    //
    //      Lo que este test PRUEBA, una cosa por vez y con asserts concretos:
    //        T1.1 los float vuelven BIT A BIT (si no, las costuras se pierden en silencio)
    //        T1.2 una malla con TODO adentro va y vuelve EXACTA, campo por campo
    //        T1.3 round-trip BYTE A BYTE del .w3dm
    //        T1.4 un bloque INVENTADO (de una version futura) SOBREVIVE el round-trip
    //        T1.5 el gemelo negativo: si cambia la topologia, ese bloque se DESCARTA
    //              Y SALE EL AVISO (la perdida silenciosa tambien es un bug)
    //        T1.6 archivos corruptos / truncados / adversariales: fallan LIMPIO y RAPIDO
    //        T1.7 costuras (seam) y bordes marcados (sharp) byte a byte
    //        T1.8 vertex anims: RVMAP ancla los indices de render
    // ---- simulatenocorpus 1 | 0 [salteadas N]: el corpus de oro "no esta" (como en un clon
    //      limpio) aunque la carpeta exista. Con 0 vuelve a la normalidad y, con 'salteadas N',
    //      asserta cuantas partes se saltearon mientras estuvo simulado (que se salteen de verdad,
    //      no que corran igual contra el corpus real). ----
    if (cmd == "simulatenocorpus") {
        int v = -1; ss >> v;
        if (v != 0 && v != 1) { err = "simulatenocorpus: uso: simulatenocorpus 1 | 0 [salteadas N]"; return false; }
        std::string key; int expected = -1;
        if (ss >> key) {
            if (key != "skipped" || !(ss >> expected) || v != 0) {
                err = "simulatenocorpus: uso: simulatenocorpus 1 | 0 [salteadas N]"; return false;
            }
        }
        const int skipped = g_corpusSkips;
        g_simulateNoCorpus = (v == 1);
        if (v == 1) g_corpusSkips = 0;
        printf("      [simularsincorpus] %s (salteadas mientras estuvo simulado: %d)\n",
               v == 1 ? "corpus AUSENTE (simulado)" : "corpus normal", skipped);
        if (expected >= 0 && skipped != expected) {
            char b[160]; sprintf(b, "simulatenocorpus: se saltearon %d partes y se esperaban %d", skipped, expected);
            err = b; return false;
        }
        return true;
    }

    handled = false;
    return false;
}
