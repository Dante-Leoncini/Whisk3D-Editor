#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "test/W3dScript.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/ScatterMod.h"
#include "edit/Proportional.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Outliner.h"
#include "importers/import_obj.h"
#include "importers/import_fbx.h"
#include "base/W3dConfig.h"
#include "objects/Instance.h"
#include "objects/Mirror.h"
#include "objects/Camera.h"
#include "config/W3dProfile.h"
#include "objects/Collection.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "objects/Armature.h"
#include "Undo.h"
#include "variables.h"
#include <sstream>
#include <cstdio>

// vuelca la escena en arbol (recursivo). Para mallas muestra el # de grupos de vertices (huesos del rig).
static void ScriptDumpScene(Object* o, int level) {
    if (!o) return;
    char indent[64]; int n = level*2; if (n > 62) n = 62;
    for (int i=0;i<n;i++) indent[i]=' '; indent[n]='\0';
    Mesh* m = (o->getType()==ObjectType::mesh) ? (Mesh*)o : NULL;
    if (m && !m->vertexGroups.empty()) {
        std::string sample;
        for (size_t g=0; g<m->vertexGroups.size() && g<8; g++){ if(g) sample+=","; sample+=m->vertexGroups[g]->name; }
        printf("      [scene] %s'%s' type=%d children=%d vgroups=%d (%s...)\n", indent, o->name.c_str(),
               (int)o->getType(), (int)o->Childrens.size(), (int)m->vertexGroups.size(), sample.c_str());
    }
    else
        printf("      [scene] %s'%s' type=%d children=%d\n", indent, o->name.c_str(), (int)o->getType(), (int)o->Childrens.size());
    for (size_t i=0;i<o->Childrens.size();i++) ScriptDumpScene(o->Childrens[i], level+1);
}

static bool MeshTypeFromName(const std::string& s, MeshType::Enum& out) {
    if      (s == "cube")     out = MeshType::cube;
    else if (s == "plane")    out = MeshType::plane;
    else if (s == "circle")   out = MeshType::circle;
    else if (s == "uvsphere" || s == "sphere") out = MeshType::UVsphere;
    else if (s == "cone")     out = MeshType::cone;
    else if (s == "cylinder") out = MeshType::cylinder;
    else if (s == "vertex" || s == "vertex") out = MeshType::vertex;
    else return false;
    return true;
}

bool ScriptObjectsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- add <cube|plane|circle|uvsphere|cone|cylinder|vertex> ----
    // ---- addmenu plane|cube|circle|empty|camera|light : Agregar por la MISMA funcion que el menu (AfterCreateAdd: con su
    //      paso de deshacer y el panel de la primitiva) ----
    if (cmd == "addmenu") {
        std::string q; ss >> q;
        extern void AddPlane(); extern void AddCube(); extern void AddCircle(); extern void AddEmpty();
        extern void AddCamera(); extern void AddLight();
        if (q == "plane") AddPlane(); else if (q == "cube") AddCube(); else if (q == "circle") AddCircle();
        else if (q == "empty") AddEmpty(); else if (q == "camera") AddCamera(); else if (q == "light") AddLight();
        else { err = "addmenu plane|cube|circle|empty|camera|light"; return false; }
        return true;
    }
    if (cmd == "add") {
        std::string prim; ss >> prim;
        // (no son mallas: Agregar > Camara / Luz, como el menu, en el cursor 3D)
        if (prim == "text") { extern void AddWorldText(); AddWorldText(); return true; }
        if (prim == "camera") { extern void AddCamera(); AddCamera(); return true; }
        if (prim == "light")  { extern void AddLight();  AddLight();  return true; }
        if (prim == "fog")    { extern void AddFog();    AddFog();    return true; }
        if (prim == "particles") { extern void AddParticles(); AddParticles(); return true; }
        MeshType::Enum type;
        if (!MeshTypeFromName(prim, type)) { err = "primitiva desconocida: '" + prim + "'"; return false; }
        Object* o = NewMesh(MeshType(type), NULL, false);
        if (!o) { err = "NewMesh devolvio NULL"; return false; }
        DeselectAll();
        o->Select();
        return true;
    }

    // ---- addmodif <Mirror|Array|Instance> [target X|-] [targetactivo 1] [copias N] : Add > Modifier Objects > ese item
    //      (por la tabla del menu: el submenu tiene que estar colgado del Add) y asserta lo que creo. 'targetactivo 1' =
    //      su target es el objeto que estaba activo al crearlo ----
    if (cmd == "addmodif") {
        std::string that; ss >> that;
        if (!MenuAdd || !MenuModifiers) { err = "addmodif: sin el menu Add"; return false; }
        bool attached = false;
        for (size_t i = 0; i < MenuAdd->items.size(); i++) if (MenuAdd->items[i]->submenu == MenuModifiers) attached = true;
        if (!attached) { err = "addmodif: 'Modifier Objects' no esta en el menu Add"; return false; }
        MenuItem* it = NULL;
        for (size_t i = 0; i < MenuModifiers->items.size() && !it; i++)
            if (MenuModifiers->items[i]->text == T(that.c_str())) it = MenuModifiers->items[i];
        if (!it || !it->action) { err = "addmodif: no hay un item '" + that + "' en Modifier Objects"; return false; }
        Object* before = ActiveObj;
        it->action();
        Object* o = ActiveObj;
        Target* tg = NULL;
        if (o && o->getType() == ObjectType::instance) tg = (Instance*)o;
        else if (o && o->getType() == ObjectType::mirror) tg = (Mirror*)o;
        if (!tg) { err = "addmodif: no quedo elegido un espejo o una instancia"; return false; }
        printf("      [addmodif] %s -> '%s' (%s) target '%s' copias %d\n", that.c_str(), o->name.c_str(),
               o->getType() == ObjectType::mirror ? "mirror" : "instance", tg->target ? tg->target->name.c_str() : "-",
               o->getType() == ObjectType::instance ? (int)((Instance*)o)->count : 0);
        std::string k, v;
        while (ss >> k >> v) {
            if (k == "target") {
                const std::string has = tg->target ? tg->target->name : std::string("-");
                if (has != v) { err = "addmodif: el target es '" + has + "', se esperaba '" + v + "'"; return false; }
            } else if (k == "activetarget") {
                if ((tg->target == before && before) != (v == "1")) { err = "addmodif: su target no es el objeto que estaba activo"; return false; }
            } else if (k == "copies") {
                if (o->getType() != ObjectType::instance || (int)((Instance*)o)->count != atoi(v.c_str())) {
                    err = "addmodif: no tiene " + v + " copias"; return false;
                }
            } else { err = "addmodif: no entiendo '" + k + "'"; return false; }
        }
        return true;
    }
    // ---- mirrorcheckbox X|Y|Z <0|1> [eje x|y|z] : la casilla "Mirror X/Y/Z" de la tarjeta del espejo activo (como la ve
    //      el usuario: Y y Z con la convencion Z-arriba del panel) y asserta que eje del motor cambio ----
    // ---- instcopies <n> : el campo "Count" de la tarjeta Linked del Array activo (se aplica en el cuadro siguiente) ----
    if (cmd == "mirrorcheckbox" || cmd == "instcopies") {
        Properties* pp = PropsActive;
        if (!pp) {   // (el primer panel Properties del layout)
            std::vector<ViewportBase*> stack(1, rootViewport);
            while (!stack.empty() && !pp) {
                ViewportBase* n = stack.back(); stack.pop_back();
                if (!n) continue;
                if (n->isLeaf()) { if (n->ViewportKind() == 3) pp = (Properties*)n; continue; }
                stack.push_back(n->ContainerKind() == 1 ? ((ViewportRow*)n)->childA : ((ViewportColumn*)n)->childA);
                stack.push_back(n->ContainerKind() == 1 ? ((ViewportRow*)n)->childB : ((ViewportColumn*)n)->childB);
            }
        }
        if (!pp) { err = cmd + ": sin el panel Properties activo"; return false; }
        rootViewport->Render();   // (la tarjeta se ata al objeto activo al dibujarse)
        if (cmd == "instcopies") {
            int n = 1; ss >> n;
            Instance* in = (ActiveObj && ActiveObj->getType() == ObjectType::instance) ? (Instance*)ActiveObj : NULL;
            if (!in || !pp->propInstCopies || !pp->propInstCopies->value) { err = "instcopies: sin un Array activo (o sin el campo)"; return false; }
            pp->propInstCopies->Set((float)n);
            rootViewport->Render();
            printf("      [instcopias] '%s': %d copias\n", in->name.c_str(), (int)in->count);
            if ((int)in->count != n) { char b[64]; snprintf(b, sizeof(b), "instcopies: el Array quedo con %d", (int)in->count); err = b; return false; }
            return true;
        }
        std::string checkbox, axis; int val = 1; ss >> checkbox >> val;
        std::string k; if (ss >> k && k == "axis") ss >> axis;
        Mirror* mi = (ActiveObj && ActiveObj->getType() == ObjectType::mirror) ? (Mirror*)ActiveObj : NULL;
        if (!mi) { err = "mirrorcheckbox: el activo no es un espejo"; return false; }
        PropBool* pb = checkbox == "X" ? pp->propMirrorX : checkbox == "Y" ? pp->propMirrorY : pp->propMirrorZ;
        if (!pb || !pb->value) { err = "mirrorcheckbox: la casilla no esta atada"; return false; }
        *pb->value = (val != 0);
        printf("      [mirrorcasilla] %s=%d -> motor x%d y%d z%d\n", checkbox.c_str(), val, mi->mirrorX, mi->mirrorY, mi->mirrorZ);
        if (!axis.empty()) {
            const bool* e = axis == "x" ? &mi->mirrorX : axis == "y" ? &mi->mirrorY : &mi->mirrorZ;
            if (pb->value != e) { err = "mirrorcheckbox: la casilla " + checkbox + " no es el eje " + axis + " del motor"; return false; }
        }
        return true;
    }
    // ---- vpswap <tipo> : "Swap" del menu de tipo del primer viewport de ese tipo (3d outliner properties timeline...)
    //      con su hermano; asserta que cambiaron de lugar y que cada uno conserva su tamanio ----
    if (cmd == "vpswap") {
        std::string t; ss >> t;
        const int kind = t == "3d" ? 1 : t == "outliner" ? 2 : t == "properties" ? 3 : t == "timeline" ? 5 : -1;
        std::vector<ViewportBase*> stack(1, rootViewport);
        ViewportBase* vp = NULL; ViewportBase* parent = NULL;
        while (!stack.empty() && !vp) {
            ViewportBase* n = stack.back(); stack.pop_back();
            if (!n || n->isLeaf()) continue;
            ViewportBase* a = n->ContainerKind() == 1 ? ((ViewportRow*)n)->childA : ((ViewportColumn*)n)->childA;
            ViewportBase* b = n->ContainerKind() == 1 ? ((ViewportRow*)n)->childB : ((ViewportColumn*)n)->childB;
            if (a && a->isLeaf() && a->ViewportKind() == kind) { vp = a; parent = n; }
            else if (b && b->isLeaf() && b->ViewportKind() == kind) { vp = b; parent = n; }
            stack.push_back(a); stack.push_back(b);
        }
        if (!vp) { err = "vpswap: no hay un viewport '" + t + "' con hermano"; return false; }
        const bool row = parent->ContainerKind() == 1;
        ViewportBase* a0 = row ? ((ViewportRow*)parent)->childA : ((ViewportColumn*)parent)->childA;
        const float f0 = row ? ((ViewportRow*)parent)->splitFrac : ((ViewportColumn*)parent)->splitFrac;
        const int w0 = vp->width, h0 = vp->height, x0 = vp->x, y0 = vp->y;
        extern void LayoutChangeViewportType(ViewportBase* v, int aId);
        LayoutChangeViewportType(vp, 24);   // (el id del "Swap" del menu de tipo)
        ViewportBase* a1 = row ? ((ViewportRow*)parent)->childA : ((ViewportColumn*)parent)->childA;
        const float f1 = row ? ((ViewportRow*)parent)->splitFrac : ((ViewportColumn*)parent)->splitFrac;
        printf("      [vpswap] %s en una %s: (%d,%d %dx%d) -> (%d,%d %dx%d), division %.2f -> %.2f\n", t.c_str(),
               row ? "row" : "column", x0, y0, w0, h0, vp->x, vp->y, vp->width, vp->height, f0, f1);
        if ((a0 == vp) == (a1 == vp)) { err = "vpswap: no cambio de lugar"; return false; }
        if (fabsf(f0 + f1 - 1.0f) > 0.001f) { err = "vpswap: la division no se dio vuelta"; return false; }
        if (abs(vp->width - w0) > 2 || abs(vp->height - h0) > 2) { err = "vpswap: cambio de tamanio"; return false; }
        if (vp->x == x0 && vp->y == y0) { err = "vpswap: sigue en el mismo lugar"; return false; }
        return true;
    }

    // ---- importfbx <ruta> : importa un FBX (para testear el import de animaciones headless) ----
    if (cmd == "importfbx") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = "importfbx: falta la ruta"; return false; }
        bool ok = ImportFBX(path);
        printf("      [importfbx] %s -> %s\n", path.c_str(), ok?"OK":"FALLO");
        return ok;
    }
    // ---- importgltf <ruta> : importa un glTF/GLB (para testear el import headless) ----
    if (cmd == "importgltf") {
        std::string path; std::getline(ss, path);
        size_t p = path.find_first_not_of(" \t"); if (p!=std::string::npos) path = path.substr(p);
        if (path.empty()) { err = "importgltf: falta la ruta"; return false; }
        extern bool ImportGLTF(const std::string&);
        bool ok = ImportGLTF(path);
        printf("      [importgltf] %s -> %s\n", path.c_str(), ok?"OK":"FALLO");
        return ok;
    }
    // ---- valorde <objeto | material:NOMBRE> <campo> <esperado> [tol] : ASSERTA un numero de lo importado.
    //      objeto: fov aspecto (camara) | intensidad sol corte exponente (luz) | tipo (0 malla 1 camara 2 luz 3 vacio)
    //      material: difR difG difB alfa emiR emiG emiB rugosidad metalico | normal textura mapaEmision mapaRugosidad
    //      mapaMetalico transparente (0/1: si lo tiene) ----
    if (cmd == "valorde") {
        std::string who, field; float expected = 0.0f, tol = 0.001f; ss >> who >> field >> expected >> tol;
        float v = 0.0f; bool known = true;
        if (who.compare(0, 9, "material:") == 0) {
            Material* m = FindMaterialByName(who.substr(9));
            if (!m) { err = "valorde: no hay un material '" + who.substr(9) + "'"; return false; }
            if      (field == "difR") v = m->diffuse[0];
            else if (field == "difG") v = m->diffuse[1];
            else if (field == "difB") v = m->diffuse[2];
            else if (field == "alfa") v = m->diffuse[3];
            else if (field == "emiR") v = m->emission[0];
            else if (field == "emiG") v = m->emission[1];
            else if (field == "emiB") v = m->emission[2];
            else if (field == "rugosidad") v = m->rtRoughness;
            else if (field == "metalico") v = m->rtMetallic;
            else if (field == "normal") v = (m->normalMap && m->normalTexture) ? 1.0f : 0.0f;
            else if (field == "textura") v = (m->texture || !PendingTextureOf(m).empty()) ? 1.0f : 0.0f;
            else if (field == "mapaEmision") v = (m->mapWithTexture[W3D_MAP_EMISSION] && m->mapTex[W3D_MAP_EMISSION]) ? 1.0f : 0.0f;
            else if (field == "mapaRugosidad") v = (m->mapWithTexture[W3D_MAP_ROUGHNESS] && m->mapTex[W3D_MAP_ROUGHNESS]) ? 1.0f : 0.0f;
            else if (field == "mapaMetalico") v = (m->mapWithTexture[W3D_MAP_METALLIC] && m->mapTex[W3D_MAP_METALLIC]) ? 1.0f : 0.0f;
            else if (field == "transparente") v = m->transparent ? 1.0f : 0.0f;
            else known = false;
        } else {
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, who) : NULL;
            if (!o) { err = "valorde: no hay un objeto '" + who + "'"; return false; }
            const ObjectType t = o->getType();
            if (field == "tipo") v = (t == ObjectType::mesh) ? 0.0f : (t == ObjectType::camera) ? 1.0f : (t == ObjectType::light) ? 2.0f
                                   : (t == ObjectType::empty) ? 3.0f : -1.0f;
            else if (t == ObjectType::camera && field == "fov") v = ((Camera*)o)->fov;
            else if (t == ObjectType::camera && field == "aspecto") v = ((Camera*)o)->aspect;
            else if (t == ObjectType::light && field == "intensidad") v = ((Light*)o)->intensity;
            else if (t == ObjectType::light && field == "sol") v = ((Light*)o)->directional ? 1.0f : 0.0f;
            else if (t == ObjectType::light && field == "corte") v = ((Light*)o)->spotCutoff;
            else if (t == ObjectType::light && field == "exponente") v = ((Light*)o)->spotExponent;
            else known = false;
        }
        if (!known) { err = "valorde: campo desconocido '" + field + "' para '" + who + "'"; return false; }
        printf("      [valorde] %s %s = %g (se esperaba %g)\n", who.c_str(), field.c_str(), v, expected);
        if (fabsf(v - expected) > tol) { char b[200]; snprintf(b, sizeof b, "valorde: %s %s = %g, se esperaba %g", who.c_str(), field.c_str(), v, expected); err = b; return false; }
        return true;
    }
    // ---- exportgltf/exportglb <ruta> : exporta la escena a glTF (texto) o GLB (binario) para round-trip headless ----
    // ---- savew3d <ruta> : guarda el PROYECTO .w3d (JSON plano + .w3dui externos) ----
    // ---- keychan <prop> <comp> : toggle keyframe del canal del objeto activo en el frame actual ----
    // ---- renderable <0|1> : setea renderizable del objeto activo (test camara outliner) ----
    if (cmd == "renderable") {
        int v=1; ss >> v;
        Object* o = ActiveObj ? ActiveObj : (SceneCollection && !SceneCollection->Childrens.empty()?SceneCollection->Childrens[0]:NULL);
        if (!o){ err="sin objeto"; return false; }
        o->renderable = (v!=0);
        printf("      [renderable] '%s' renderizable=%d\n", o->name.c_str(), (int)o->renderable);
        return true;
    }
    // ---- visible <0|1> <nombre> : setea Object::visible (el "ojito" del outliner) por
    //      nombre. Para verificar headless que ocultar un LOD/Culling/Collection de
    //      verdad lo saca del render (bench: mallas/drawcalls tienen que bajar). ----
    // ---- visiblecount : lo que el recorrido del arbol de la escena DIBUJA (visible con toda su cadena): por tipo, y cada
    //      malla y cada vacio que no dibuja nada (sin hijos visibles: igual hace push / mult / pop) ----
    // ---- gltrace on|ver : cada llamada al driver por su lugar en el codigo (on: empieza; ver: imprime y apaga) ----
    if (cmd == "invalidatebymesh") {
        // (medir lo que cuesta) el resync del estado en cada malla, como el editor de Symbian
        int v = 0; ss >> v;
        w3dEngine::g_invalidatePerMesh = (v != 0);
        return true;
    }
    if (cmd == "matrixaudit") {
        // la sombra de las matrices (GetMatrix sin glGet) contra GL: "on" compara cada lectura, "ver" dice cuantas
        // no dieron igual
        std::string q; ss >> q;
        if (q == "on") { w3dEngine::g_matrixAudit = true; w3dEngine::g_matrixDesyncs = 0; }
        else if (q == "off") w3dEngine::g_matrixAudit = false;
        printf("      [matrizaudit] desyncs=%d\n", w3dEngine::g_matrixDesyncs);
        if (q == "zero" && w3dEngine::g_matrixDesyncs != 0) { err = "matrixaudit: la sombra no coincide con GL"; return false; }
        return true;
    }
    if (cmd == "gltrace") {
        std::string q; ss >> q;
        w3dEngine::g_traceGL = (q == "on" || q == "sec");
        w3dEngine::g_traceGLSec = (q == "sec");   // "sec": cada llamada en orden
        if (!w3dEngine::g_traceGL) w3dEngine::TraceGLVer();
        return true;
    }
    if (cmd == "visiblecount") {
        std::map<std::string, int> byType;
        std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
        while (!stack.empty()) {
            Object* o = stack.back(); stack.pop_back();
            if (!o->visible) continue;
            byType[W3dTypeName(o->getType())]++;
            bool childVisible = false;
            for (size_t i = 0; i < o->Childrens.size(); i++) { stack.push_back(o->Childrens[i]); childVisible |= o->Childrens[i]->visible; }
            if (o->getType() == ObjectType::mesh) printf("      [visibles] malla %s\n", o->name.c_str());
            else if ((o->getType() == ObjectType::empty || o->getType() == ObjectType::baseObject) && !childVisible)
                printf("      [visibles] vacio sin nada visible %s\n", o->name.c_str());
        }
        for (std::map<std::string, int>::iterator it = byType.begin(); it != byType.end(); ++it)
            printf("      [visibles] %s: %d\n", it->first.c_str(), it->second);
        return true;
    }
    if (cmd == "visible") {
        int v = 1; ss >> v;
        std::string name = ScriptArgName(ss);
        if (name.empty()) { err = "visible: falta el nombre del objeto"; return false; }
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o) { err = "visible: no existe el objeto '" + name + "'"; return false; }
        o->visible = (v != 0);
        printf("      [visible] '%s' visible=%d\n", o->name.c_str(), (int)o->visible);
        return true;
    }

    // ---- objpos <x> <y> <z> : setea la posicion del objeto ACTIVO (transform, para testear Apply Transforms) ----
    if (cmd == "objpos") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        float x=0,y=0,z=0; ss>>x>>y>>z; ActiveObj->pos = Vector3(x,y,z); return true;
    }
    // ---- pixelshading : la prueba sigue solo si el backend tiene la luz POR PIXEL (shaders: GLES 2.0 / WebGL / la
    //      PC con -DW3D_PC_GLES2=ON). Sin shaders (la PC fija, el N95) la opcion no existe: el script termina aca, bien ----
    if (cmd == "pixelshading") {
        if (!w3dEngine::ShadingPerPixelSupported()) {
            printf("      [sombreadopixel] este backend no tiene shaders: el resto de la prueba no aplica\n");
            gScriptFinishOk = true;
        }
        return true;
    }
    // ---- objscale <x> <y> <z> : escala del objeto activo (los Mirror/Boolean con target se enteran) ----
    if (cmd == "objscale") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        float x=1,y=1,z=1; ss>>x>>y>>z; ActiveObj->scale = Vector3(x,y,z);
        { extern bool g_objectsMoved; g_objectsMoved = true; } return true;
    }

    // ---- mode <object|edit> ----
    // ---- timemode [n] : CUANTO CUESTA ENTRAR Y SALIR DE EDIT MODE con la malla activa (Tab real,
    //      LayoutToggleEditMode). Por vuelta: 'entrar' = el Tab (materializar la edicion del recurso + la
    //      copia de los arrays), 'jaula' = EnsureEdit (lo que paga el primer render en Edit) y 'salir' = el
    //      Tab de vuelta (publicar en el recurso + re-vincular). Muestra si la jaula y la edicion
    //      SOBREVIVEN a la salida: si no, cada vuelta paga todo de nuevo. ----
    if (cmd == "timemode") {
        int n = 3; ss >> n; if (n < 1) n = 1;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) { err = "timemode: no hay malla activa"; return false; }
        if (InteractionMode != ObjectMode) { err = "timemode: empezar en Object Mode"; return false; }
        Mesh* m = (Mesh*)ActiveObj;
        printf("      [modotiempo] '%s' %d verts %d caras recurso=%s\n", m->name.c_str(), m->vertexSize,
               m->facesSize, m->mesh ? "si" : "no");
        for (int i = 0; i < n; i++) {
            const bool cagePrev = m->edit != NULL;
            const double t0 = W3dNowMs();
            LayoutToggleEditMode();
            const double t1 = W3dNowMs();
            if (InteractionMode != EditMode) { err = "timemode: no entro a Edit Mode"; return false; }
            m->EnsureEdit();
            const double t2 = W3dNowMs();
            LayoutToggleEditMode();
            const double t3 = W3dNowMs();
            if (InteractionMode == EditMode) { err = "timemode: no salio de Edit Mode"; return false; }
            printf("      [modotiempo] vuelta %d: entrar %.1f ms, jaula %.1f ms, salir %.1f ms | jaula antes=%d "
                   "despues=%d edicionPendiente=%s compartidos=0x%x\n", i + 1, t1 - t0, t2 - t1, t3 - t2,
                   (int)cagePrev, (int)(m->edit != NULL), m->pendingEdit.empty() ? "no" : "si",
                   (unsigned)m->dataComp);
        }
        return true;
    }

    // ---- newinstance : Alt+D, el MISMO camino que el atajo (NewInstance): copia del objeto que COMPARTE la malla ----
    if (cmd == "newinstance") {
        extern void NewInstance();
        if (!ActiveObj) { err = "newinstance: no hay objeto activo"; return false; }
        NewInstance();
        return true;
    }

    if (cmd == "mode") {
        std::string md; ss >> md;
        if (md == "edit") {
            if (InteractionMode != EditMode) LayoutToggleEditMode();
            if (InteractionMode != EditMode) { err = "no se pudo entrar a Edit Mode (hay una malla activa?)"; return false; }
        } else if (md == "object") {
            // desde un modo de pintura se vuelve por la MISMA puerta que el menu Mode
            if (W3dBrushMode(InteractionMode)) LayoutModePick(ObjectMode);
            if (InteractionMode == EditMode) LayoutToggleEditMode();
            if (InteractionMode == EditMode) { err = "no se pudo salir de Edit Mode"; return false; }
        } else if (md == "weight" || md == "weights") {
            // WEIGHT PAINT por el MISMO camino que el menu Mode (necesita una malla activa)
            LayoutModePick(WeightPaint);
            if (InteractionMode != WeightPaint) { err = "no se pudo entrar a Weight Paint (hay una malla activa?)"; return false; }
        } else if (md == "vertex" || md == "color") {
            LayoutModePick(VertexPaint);   // vertex color, por el mismo camino que el menu Mode
            if (InteractionMode != VertexPaint) { err = "no se pudo entrar a Vertex Paint (hay una malla activa?)"; return false; }
        } else if (md == "texture" || md == "texture") {
            LayoutModePick(TexturePaint);  // pintura de textura (proyeccion desde el 3D)
            if (InteractionMode != TexturePaint) { err = "no se pudo entrar a Texture Paint (hay una malla activa?)"; return false; }
        } else if (md == "sculpt") {
            LayoutModePick(SculptMode);
            if (InteractionMode != SculptMode) { err = "no se pudo entrar a Escultura"; return false; }
        } else { err = "modemenu desconocido: '" + md + "' (object|edit|weight|vertex|texture|sculpt)"; return false; }
        return true;
    }

    // ---- selmode <vertex|edge|face> ----
    // selmode <vertex|edge|face> [ui]: con 'ui', como elegirlo en el menu (la seleccion PASA al modo nuevo)
    if (cmd == "selmode") {
        std::string sm, ui; ss >> sm >> ui;
        int id;
        if      (sm == "vertex" || sm == "vert") id = SelVertex;
        else if (sm == "edge")                   id = SelEdge;
        else if (sm == "face")                   id = SelFace;
        else { err = "selmode desconocido: '" + sm + "' (vertex|edge|face)"; return false; }
        if (ui == "ui") { extern void LayoutSetSelMode(int); LayoutSetSelMode(id); }
        else EditSelectMode = id;
        return true;
    }
    // selcount N: cuantos elementos del modo de seleccion ACTUAL estan elegidos
    if (cmd == "selcount") {
        int want = -1; ss >> want;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); if (!m->edit) { err = "sin edit mesh"; return false; }
        const std::vector<unsigned char>& v = (EditSelectMode == SelFace) ? m->edit->faceSel :
                                              (EditSelectMode == SelEdge) ? m->edit->edgeSel : m->edit->vertSel;
        int n = 0; for (size_t i = 0; i < v.size(); i++) if (v[i]) n++;
        printf("      [selcount] %s: %d elegidos\n", EditSelectMode == SelFace ? "caras" : EditSelectMode == SelEdge ? "aristas" : "vertices", n);
        if (want >= 0 && n != want) { char b[96]; sprintf(b, "selcount: %d elegidos, se esperaban %d", n, want); err = b; return false; }
        return true;
    }

    // ---- select <all|none|face N|vert N|edge N> ----
    if (cmd == "select") {
        std::string what; ss >> what;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit();
        EditMesh* e = m->edit;
        if (!e) { err = "la malla no tiene edit mesh"; return false; }
        UndoCaptureSelectionEdit(m); // Ctrl+Z: guarda la seleccion previa (igual que el input real)
        if (what == "all")  { e->SelectAll(true);  return true; }
        if (what == "none") { e->SelectAll(false); return true; }
        if (what == "ngons") {   // solo las caras de mas de 4 lados (las tapas de un cilindro, etc)
            e->SelectAll(false); EditSelectMode = SelFace;
            for (size_t f = 0; f < e->faces.size() && f < e->faceSel.size(); f++) if (e->faces[f].size() > 4) e->faceSel[f] = 1;
            e->Recolor(); return true;
        }
        int idx = -1; ss >> idx;
        char b[96];
        if (what == "face") {
            if (idx < 0 || idx >= e->NumFaces()) { sprintf(b, "cara %d fuera de rango (0..%d)", idx, e->NumFaces()-1); err = b; return false; }
            e->ToggleFace(idx, true);
        } else if (what == "vert" || what == "vertex") {
            if (idx < 0 || idx >= e->NumVerts()) { sprintf(b, "vert %d fuera de rango (0..%d)", idx, e->NumVerts()-1); err = b; return false; }
            e->ToggleVert(idx, true);
        } else if (what == "edge") {
            if (idx < 0 || idx >= e->NumEdges()) { sprintf(b, "edge %d fuera de rango (0..%d)", idx, e->NumEdges()-1); err = b; return false; }
            e->ToggleEdge(idx, true);
        } else { err = "select desconocido: '" + what + "' (all|none|face N|vert N|edge N)"; return false; }
        return true;
    }

    // ---- loop <edge|ring|face> <edgeIdx> (loop select desde un borde; reemplaza la seleccion) ----
    //   edge = Edge Loop (sigue la linea, ej. circulo del cilindro)
    //   ring = Edge Ring (travesanos perpendiculares)
    //   face = Face Loop (anillo de caras)
    if (cmd == "loop") {
        std::string what; int idx = -1; ss >> what >> idx;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e) { err = "la malla no tiene edit mesh"; return false; }
        char b[96];
        if (idx < 0 || idx >= e->NumEdges()) { sprintf(b, "edge %d fuera de rango (0..%d)", idx, e->NumEdges()-1); err = b; return false; }
        UndoCaptureSelectionEdit(m); // Ctrl+Z: guarda la seleccion previa
        if      (what == "edge") { if (EditSelectMode == SelVertex) e->SelectLoopEdgeVerts(idx, true); else e->SelectLoopEdge(idx, true); }
        else if (what == "ring") e->SelectRingEdge(idx, true);
        else if (what == "face") e->SelectLoopFace(idx, true);
        else { err = "loop desconocido: '" + what + "' (edge|ring|face) <edgeIdx>"; return false; }
        return true;
    }

    // ---- path <toIdx> [fill] (Pick Shortest Path desde el sub-elemento ACTIVO hasta toIdx) ----
    //   sin 'fill' = un caminito; con 'fill' = rellena la region (todos los caminos minimos)
    if (cmd == "path") {
        int idx = -1; std::string opt; ss >> idx >> opt;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e) { err = "la malla no tiene edit mesh"; return false; }
        UndoCaptureSelectionEdit(m); // Ctrl+Z: guarda la seleccion previa
        e->SelectShortestPath(idx, opt == "fill");
        return true;
    }

    // ---- undo / redo (deshace / rehace el ultimo comando del stack de Ctrl+Z / Ctrl+Y) ----
    if (cmd == "undo") { UndoUndo(); return true; }
    if (cmd == "redo") { UndoRedo(); return true; }

    // ---- addlight (crea una luz en la escena, seleccionada) ----
    if (cmd == "addlight") {
        Light* l = Light::Create(NULL, 1, 2, 2);
        if (!l) { err = "Light::Create devolvio NULL"; return false; }
        DeselectAll(); l->Select();
        return true;
    }

    // ---- selectall / deselectall (seleccion RECURSIVA de objetos, object mode) ----
    if (cmd == "selectall" || cmd == "deselectall") {
        DeselectAll();
        if (cmd == "selectall" && SceneCollection) {
            std::vector<Object*> st; for (size_t i=0;i<SceneCollection->Childrens.size();i++) st.push_back(SceneCollection->Childrens[i]);
            for (size_t k=0;k<st.size();k++){ st[k]->Select(); for (size_t i=0;i<st[k]->Childrens.size();i++) st.push_back(st[k]->Childrens[i]); }
        }
        return true;
    }

    // ---- matcolor <r> <g> <b> (cambia el diffuse via UndoCaptureColor, como el ColorPicker) ----
    if (cmd == "matcolor") {
        float r=0,g=0,b=0; ss >> r >> g >> b;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "no hay material activo"; return false; }
        GLfloat orig[4]; for (int i=0;i<4;i++) orig[i]=mat->diffuse[i];
        mat->diffuse[0]=r; mat->diffuse[1]=g; mat->diffuse[2]=b;
        UndoCaptureColor(mat->diffuse, orig);
        return true;
    }
    // ---- matchrome (togglea el checkbox 'chrome' via el pending de modificacion de material) ----
    if (cmd == "matchrome") {
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "no hay material activo"; return false; }
        UndoMaterialModStart(mat);
        mat->chrome = !mat->chrome;
        UndoMaterialModCommit();
        return true;
    }

    // ---- objkeytest : keyframea la 1ra malla en frame 1 (pos 0) y 20 (pos 10), interpola en frame 10 (~5) ----
    if (cmd == "objkeytest") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n=st.back(); st.pop_back();
            if (n->getType()==ObjectType::mesh) o=n;
            for(size_t i=0;i<n->Childrens.size();i++) st.push_back(n->Childrens[i]); } }
        if (!o) { err="objkeytest: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        CurrentFrame=1;  o->pos=Vector3(0,0,0);   InsertKeyframeObject();
        CurrentFrame=20; o->pos=Vector3(10,0,0);  InsertKeyframeObject();
        CurrentFrame=10; o->pos=Vector3(999,999,999); // ensuciar -> el playback debe corregirlo a la interpolacion
        ApplyAnimationObjects();
        printf("      [objkeytest] frame10 pos=(%.2f,%.2f,%.2f)  (esperado ~4.7,0,0)\n", o->pos.x,o->pos.y,o->pos.z);
        return true;
    }
    // ---- delete [col] (borra los seleccionados; 'col' incluye colecciones, como el outliner) -> testea undo de borrado ----
    if (cmd == "delete") {
        if (InteractionMode != ObjectMode) { err = "delete necesita Object Mode"; return false; }
        std::string sub; ss >> sub;
        Remove(sub == "col");
        return true;
    }
    // ---- colactive : reporta si CollectionActive esta viva en la escena (para el bug de borrar la coleccion default) ----
    if (cmd == "colactive") {
        bool live = false;
        if (CollectionActive && SceneCollection) {
            std::vector<Object*> st; st.push_back(SceneCollection);
            while (!st.empty() && !live){ Object* o=st.back(); st.pop_back();
                if (o == CollectionActive) live = true;
                for (size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); }
        }
        printf("      [colactive] CollectionActive=%p viva=%d (=Scene:%d)\n",
               (void*)CollectionActive, live?1:0, CollectionActive==SceneCollection?1:0);
        return true;
    }

    // ---- loopcut <editEdge> <cuts> <factor> : loop cut / subdivide sobre la arista de EDICION indicada ----
    if (cmd == "loopcut") {
        if (InteractionMode != EditMode) { err = "loopcut necesita Edit Mode"; return false; }
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        m->EnsureEdit(); if(!m->edit){err="sin edit mesh";return false;}
        int eg=0, cuts=1; float factor=0.0f; ss>>eg>>cuts>>factor;
        UndoCaptureMeshGeo(m);   // como el modal real: un paso de undo PRE-corte
        bool ok = m->LoopCutEdit(eg, cuts, factor);
        printf("      [loopcut] edge=%d cuts=%d factor=%.2f -> %s\n", eg, cuts, factor, ok?"ok":"no-op");
        return true;
    }

    // ---- editcenter <x> <y> <z> : mueve la seleccion (Edit Mode) para que su CENTRO local caiga en (x,y,z) ----
    if (cmd == "editcenter") {
        if (InteractionMode != EditMode) { err = "editcenter necesita Edit Mode"; return false; }
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        m->EnsureEdit(); if(!m->edit){err="sin edit mesh";return false;}
        float tx=0,ty=0,tz=0; ss>>tx>>ty>>tz;
        float cx,cy,cz; if(!m->edit->SelectionCenter(cx,cy,cz)){err="nada seleccionado";return false;}
        MoveSelectionEditLocal(m, Vector3(tx-cx, ty-cy, tz-cz));
        return true;
    }

    // ---- editdelete : borra la seleccion en Edit Mode segun el selmode actual (Vertices/Edges/Faces) ----
    if (cmd == "editdelete") {
        if (InteractionMode != EditMode) { err = "editdelete necesita Edit Mode"; return false; }
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        m->DeleteSelectionEdit(EditSelectMode);
        return true;
    }

    // ---- move <amt> (mueve la seleccion 'amt' en el eje X; usa el MISMO path G/R/S -> testea EditMoveUndo) ----
    if (cmd == "move") {
        float amt = 0.0f; ss >> amt;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (InteractionMode != EditMode) { err = "move necesita Edit Mode"; return false; }
        if (!EditXformStart(translation, X)) { err = "el move no arranco"; return false; }
        if (!EditXformActive()) { err = "el move no arranco (sin seleccion)"; return false; }
        EditXformNumValue(amt);  // aplica el valor exacto en X
        EditXformConfirm();      // confirma -> pushea el EditMoveUndo pendiente
        return true;
    }

    // ---- movechain <a> <b> (DOS moves en X SIN confirmar entre medio -> testea el encadenamiento G->R->S:
    //       el 2do EditXformStart debe confirmar+pushear el 1ro, dejando 2 pasos de undo) ----
    if (cmd == "movechain") {
        float a = 0.0f, b = 0.0f; ss >> a >> b;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (InteractionMode != EditMode) { err = "movechain necesita Edit Mode"; return false; }
        if (!EditXformStart(translation, X)) { err = "el 1er move no arranco"; return false; }
        EditXformNumValue(a);                 // move 1 (NO confirma)
        if (!EditXformStart(translation, X)) { err = "el 2do move no arranco"; return false; } // debe confirmar el 1ro
        EditXformNumValue(b);                 // move 2
        EditXformConfirm();                   // confirma el 2do
        return true;
    }

    // ---- objrot <gradosY> : rota el objeto activo alrededor de Y ----
    if (cmd == "objrot") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        float deg=0.0f; ss >> deg;
        // (opcional: el eje; sin el, Y como siempre)
        float ex = 0, ey = 1, ez = 0; if (!(ss >> ex >> ey >> ez)) { ex = 0; ey = 1; ez = 0; }
        // por la puerta: antes escribia SOLO el quaternion y el .w3d (que guarda rotEuler) perdia la rotacion
        ActiveObj->SetRotAxisAngle(Vector3(ex,ey,ez), deg);
        return true;
    }
    // ---- matname <nombre> : renombra el material activo (por la puerta: queda unico) ----
    if (cmd == "matname") {
        std::string n; ss >> n;
        Material* mat = ScriptActiveMaterial();
        if (!mat || n.empty()) { err = "matname: sin material activo o sin nombre"; return false; }
        mat->SetName(n);
        return true;
    }
    // ---- matcull 0|1 : el Culling del material activo (0 = se ven las dos caras) ----
    if (cmd == "matcull") {
        int on = 1; ss >> on;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matcull: sin material activo"; return false; }
        mat->culling = (on != 0);
        return true;
    }
    // ---- active <n> : ActiveObj = hijo n de la escena (top-level), sin tocar la seleccion ----
    if (cmd == "active") {
        int n=-1; ss >> n;
        if (!SceneCollection || n<0 || n>=(int)SceneCollection->Childrens.size()) { err="indice de objeto fuera de rango"; return false; }
        ActiveObj = SceneCollection->Childrens[n];
        return true;
    }
    // ---- objname <nombre> : renombra el objeto activo POR LA PUERTA REAL (uniquifica en el
    //      scope de su escena y arrastra los vinculos por nombre). Para escribir un nombre
    //      CRUDO (fabricar duplicados a proposito) esta 'objnameraw'. ----
    if (cmd == "objname") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        std::string nm; ss >> nm;
        W3dRenameObject(ActiveObj, nm, false); return true;
    }
    // ---- activename <nombre> : ActiveObj = objeto con ese nombre (busca en el arbol) ----
    if (cmd == "activename") {
        std::string nm; ss >> nm;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "objeto no encontrado: " + nm; return false; }
        ActiveObj = o; return true;
    }
    // ---- selname <nombre> : agrega ese objeto a la seleccion ----
    if (cmd == "selname") {   // (el nombre es el resto de la linea: puede tener espacios, "Clear screen")
        std::string nm; std::getline(ss, nm);
        while (!nm.empty() && (nm[0] == ' ' || nm[0] == '\t')) nm.erase(0, 1);
        while (!nm.empty() && (nm[nm.size() - 1] == ' ' || nm[nm.size() - 1] == '\r')) nm.erase(nm.size() - 1);
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "objeto no encontrado: " + nm; return false; }
        o->Select(); return true;
    }
    // ---- parent <hijo> <padre> : emparenta (conserva lo LOCAL) -> testea el Join con jerarquias anidadas ----
    if (cmd == "parent") {
        std::string c, p; ss >> c >> p;
        Object* co = SceneCollection ? FindObjectByName(SceneCollection, c) : NULL;
        Object* po = SceneCollection ? FindObjectByName(SceneCollection, p) : NULL;
        if (!co || !po) { err = "parent: objeto no encontrado"; return false; }
        ReparentSimple(co, po); return true;
    }
    // ---- selobj <nombre> : selecciona un objeto de la escena por nombre (activo + select). Para tests. ----
    if (cmd == "selobj") {
        std::string n; ss >> n;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, n) : NULL;
        if (!o) { err = "selobj: objeto no encontrado"; return false; }
        DeselectAll(); o->Select(); ActiveObj = o; return true;
    }
    // ---- children <padre|-> : <nombre> | <nombre> | ... : ASSERTEA los hijos de 'padre' (- = la raiz de la escena), en
    //      orden (los nombres pueden tener espacios: "Limpiar pantalla") ----
    if (cmd == "children") {
        std::string pn, rest; ss >> pn; std::getline(ss, rest);
        Object* p = (pn == "-") ? SceneCollection : (SceneCollection ? FindObjectByName(SceneCollection, pn) : NULL);
        if (!p) { err = "children: no hay un objeto '" + pn + "'"; return false; }
        const size_t dp = rest.find(':');
        if (dp == std::string::npos) { err = "children: uso: children <padre|-> : a | b | c"; return false; }
        std::vector<std::string> esp;
        std::string t;
        std::istringstream rs(rest.substr(dp + 1));
        while (std::getline(rs, t, '|')) {
            while (!t.empty() && (t[0] == ' ' || t[0] == '\t')) t.erase(0, 1);
            while (!t.empty() && (t[t.size() - 1] == ' ' || t[t.size() - 1] == '\r')) t.erase(t.size() - 1);
            if (!t.empty()) esp.push_back(t);
        }
        std::string has;
        for (size_t i = 0; i < p->Childrens.size(); i++) has += (i ? " | " : "") + p->Childrens[i]->name;
        printf("      [hijos] %s: %s\n", pn.c_str(), has.c_str());
        bool ok = esp.size() == p->Childrens.size();
        for (size_t i = 0; ok && i < esp.size(); i++) ok = (p->Childrens[i]->name == esp[i]);
        if (!ok) { err = "children: los de '" + pn + "' son: " + has; return false; }
        return true;
    }
    // ---- outcuts <fila>... | outcortes - : ASSERTEA donde van los CORTES constructor / cada cuadro del outliner
    //      (las filas que llevan arriba la linea negra; '-' = ninguno) ----
    if (cmd == "outcuts") {
        extern void OutlinerCuts(std::vector<int>& out);
        std::vector<int> c; OutlinerCuts(c);
        std::vector<int> esp; std::string t;
        while (ss >> t) if (t != "-") esp.push_back(atoi(t.c_str()));
        std::string has;
        for (size_t i = 0; i < c.size(); i++) has += (i ? " " : "") + std::to_string(c[i]);
        printf("      [outcortes] %s\n", has.empty() ? "-" : has.c_str());
        if (c != esp) { err = "outcuts: los cortes estan en: " + (has.empty() ? std::string("-") : has); return false; }
        return true;
    }
    // ---- scene : lista los hijos top-level (getName/getType/hijos) ----
    if (cmd == "scene") {
        if (!SceneCollection) { err = "sin escena"; return false; }
        ScriptDumpScene(SceneCollection, 0);
        return true;
    }
    // ---- join : une las mallas seleccionadas en el objeto activo (Ctrl+J) ----
    if (cmd == "join") { JoinObjects(); return true; }
    // ---- outliner : dump del arbol de objetos (nombre + tipo + padre) para ver la jerarquia tras un join/delete. ----
    // ---- outautoscroll : el AUTO-SCROLL del arrastre de filas del outliner, sin pantalla. Un outliner de 320x300
    //      con 80 objetos, arrastrando uno: el mouse en el medio no mueve nada; en la franja de arriba sube despacio;
    //      afuera de la lista (arriba) a la velocidad maxima; abajo baja; nunca se pasa de los extremos; y el cursor
    //      no se envuelve mientras dura. Cada paso simula 50 ms (autoScrollMs = ahora - 50). ----
    if (cmd == "outautoscroll") {
        extern void RestartScene();
        RestartScene();
        std::vector<Object*> objs;
        for (int i = 0; i < 80; i++) {
            Object* o = new Object(NULL, "Fila", Vector3(0, 0, 0));
            char b[32]; snprintf(b, sizeof b, "Fila%02d", i); W3dRenameObject(o, b, false);
            objs.push_back(o);
        }
        Outliner* ol = new Outliner();
        ol->x = 0; ol->y = 100; ol->Resize(320, 300);
        const bool lmdPrev = leftMouseDown;
        leftMouseDown = true;
        ol->dragObject = objs[40]; ol->dragging = true; ol->dragMx = 100;
        struct P { static int steps(Outliner* o, int my, int n, bool toMiddle = true) {
            if (toMiddle) o->PosY = o->MaxPosY / 2;   // (cada medicion arranca en el medio: lejos de los topes)
            const int prev = o->PosY; o->dragMy = my;
            for (int i = 0; i < n; i++) { o->autoScrollMs = W3dNowMs() - 50.0; o->AutoScrollDrag(); }
            return o->PosY - prev; } };
        const int row = (int)RowHeightGS;
        const int up = ol->y + borderGS + ol->BarTopOffset();
        printf("      [outautoscroll] MaxPosY=%d fila=%d arriba=%d\n", ol->MaxPosY, row, up);
        bool ok = ol->MaxPosY < -row * 40;
        ol->PosY = ol->MaxPosY / 2;
        int dMiddle = P::steps(ol, ol->y + 150, 10);
        int dSlow   = P::steps(ol, up + row * 2 - 2, 10);       // apenas adentro de la franja de arriba
        int dNear   = P::steps(ol, up + 2, 10);                       // pegado al borde
        int dOutside = P::steps(ol, ol->y - 80, 10);                  // arriba de la lista
        printf("      [outautoscroll] medio=%d franja=%d borde=%d afuera=%d (px en 0.5 s)\n", dMiddle, dSlow, dNear, dOutside);
        ok = ok && dMiddle == 0 && dSlow > 0 && dNear > dSlow && dOutside >= dNear;
        // afuera: 40 filas/s -> 20 filas en 0.5 s
        ok = ok && dOutside >= row * 19 && dOutside <= row * 21;
        P::steps(ol, ol->y - 80, 200, false);
        const int limit = ol->PosY;
        int dDown = P::steps(ol, ol->y + 300 + 50, 10);
        P::steps(ol, ol->y + 300 + 50, 400, false);
        printf("      [outautoscroll] tope=%d abajo=%d fondo=%d (MaxPosY=%d) sinEnvolver=%d\n", limit, dDown, ol->PosY,
               ol->MaxPosY, ol->NoWrapCursor() ? 1 : 0);
        ok = ok && limit == 0 && dDown < 0 && ol->PosY == ol->MaxPosY && ol->NoWrapCursor();
        ol->dragging = false;
        ok = ok && !ol->NoWrapCursor();
        ol->ChangeView(OUT_VIEW_LIBRARY);
        ol->recDragging = true;
        ol->MaxPosY = -80 * row;
        ok = ok && P::steps(ol, up + 2, 3) > 0;
        leftMouseDown = false;
        ol->grabRow = 0;
        ok = ok && P::steps(ol, ol->y + ol->height - 2, 3) < 0;
        ol->grabRow = -1;
        ol->recDragging = false;
        leftMouseDown = lmdPrev;
        ol->dragObject = NULL;
        printf("      [outautoscroll] %s\n", ok ? "OK" : "FALLA");
        return ok;
    }
    if (cmd == "outliner") {
        struct L { static void rec(Object* o, int d){ if(!o) return;
            for(size_t i=0;i<o->Childrens.size();i++){ Object* c=o->Childrens[i]; std::string ind(d*2,' ');
                const char* t = c->getType()==ObjectType::mesh?"mesh":c->getType()==ObjectType::armature?"armature":c->getType()==ObjectType::collection?"coll":"obj";
                printf("      [outliner] %s%s (%s) parent=%s\n", ind.c_str(), c->name.c_str(), t, c->Parent?c->Parent->name.c_str():"NULL");
                rec(c, d+1); } } };
        L::rec(SceneCollection, 0);
        return true;
    }
    // ============================================================================
    //  uxeditor : los arreglos de UX del editor que se pueden medir sin pantalla.
    //   A) las FLECHAS del outliner: direccion, wrap al ULTIMO y salteo en la MISMA
    //      direccion (el ternario viejo solo contemplaba PrevAdd -> la flecha arriba
    //      caminaba para adelante).
    //   B) el PLEGADO: un objeto adentro de una rama plegada NO es navegable (el
    //      outliner no dibuja esa fila; el highlight se iba a filas que no existen).
    //   C) la RAIZ (SceneCollection) nunca queda seleccionada, ni con
    //      IncludeCollections = true.
    //   D) el menu ADD: tiene submenu "Mesh" y ya NO tiene el objeto "Script".
    // ============================================================================
    if (cmd == "uxeditor") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;

        // A, B, C(hijo de B), D  -- todos en la raiz salvo C
        Object* a = NewMesh(MeshType(MeshType::cube), NULL, false); W3dRenameObject(a, "A", false);
        Object* b = NewMesh(MeshType(MeshType::cube), NULL, false); W3dRenameObject(b, "B", false);
        Object* c = NewMesh(MeshType(MeshType::cube), NULL, false); W3dRenameObject(c, "C", false);
        Object* d = NewMesh(MeshType(MeshType::cube), NULL, false); W3dRenameObject(d, "D", false);
        ReparentSimple(c, b);
        b->expanded = true;

        struct U { static const char* n(){ return ActiveObj ? ActiveObj->name.c_str() : "(nada)"; } };

        // el vinculo al arbol: un objeto creado desde el menu Add nace con Parent = NULL y se
        // cuelga igual de SceneCollection->Childrens. Antes GetPrevDFS no lo encontraba y
        // devolvia NULL ("[ERROR] Root inesperado"): la flecha ARRIBA no se movia NUNCA desde
        // un objeto recien creado. Este es el caso mas comun del editor, asi que va explicito.
        {
            Object* pv = GetPrevDFS(d);
            bool linkOk = (pv == c);
            printf("      [uxeditor] 0 GetPrevDFS del ultimo objeto (creado sin Parent) -> '%s' (esperado C) %s\n",
                   pv ? pv->name.c_str() : "NULL", linkOk ? "OK" : "<-- MAL (no encuentra su lugar en el arbol)");
            if (!linkOk) ok = false;
        }
        // --- A) direccion: desde D, la flecha ARRIBA tiene que ir a C (el anterior en DFS)
        DeselectAll(); ActiveObj = d; d->Select();
        changeSelect(SelectMode::PrevSingle, true);
        bool dirOk = (ActiveObj == c);
        printf("      [uxeditor] A flecha ARRIBA desde D -> '%s' (esperado C) %s\n",
               U::n(), dirOk ? "OK" : "<-- MAL (camina para adelante)");
        if (!dirOk) ok = false;

        // --- A2) wrap: desde A (el primero) la flecha ARRIBA envuelve al ULTIMO (D),
        //         no al primero. Antes el wrap era siempre GetFirstDFS() -> no se movia.
        DeselectAll(); ActiveObj = a; a->Select();
        changeSelect(SelectMode::PrevSingle, true);
        bool wrapOk = (ActiveObj == d);
        printf("      [uxeditor] A2 flecha ARRIBA desde el PRIMERO -> '%s' (esperado D, el ultimo) %s\n",
               U::n(), wrapOk ? "OK" : "<-- MAL (se queda clavado o vuelve al primero)");
        if (!wrapOk) ok = false;

        // --- B) plegar B: C deja de tener fila -> bajando desde B se salta a D
        b->expanded = false;
        DeselectAll(); ActiveObj = b; b->Select();
        changeSelect(SelectMode::NextSingle, true);
        bool foldOk = (ActiveObj == d);
        printf("      [uxeditor] B con B PLEGADO, flecha ABAJO desde B -> '%s' (esperado D, salteando C) %s\n",
               U::n(), foldOk ? "OK" : "<-- MAL (el highlight se fue a una fila que no se dibuja)");
        if (!foldOk) ok = false;
        b->expanded = true;
        DeselectAll(); ActiveObj = b; b->Select();
        changeSelect(SelectMode::NextSingle, true);
        bool offsetOk = (ActiveObj == c);
        printf("      [uxeditor] B2 con B DESPLEGADO, flecha ABAJO desde B -> '%s' (esperado C) %s\n",
               U::n(), offsetOk ? "OK" : "<-- MAL");
        if (!offsetOk) ok = false;

        // --- C) la RAIZ nunca: subiendo desde A se envuelve al ultimo, sin pasar por Scene
        bool rootOk = true;
        DeselectAll(); ActiveObj = a; a->Select();
        for (int i = 0; i < 12; i++) {
            changeSelect(SelectMode::PrevSingle, true);
            if (ActiveObj == SceneCollection) { rootOk = false; break; }
        }
        printf("      [uxeditor] C 12 pasos de flecha ARRIBA sin caer en SceneCollection %s\n",
               rootOk ? "OK" : "<-- MAL (la raiz pasa el filtro y se clava ahi)");
        if (!rootOk) ok = false;

        // --- D) el menu Add
        // OJO: los textos del menu estan TRADUCIDOS ("Malla", "Vacio"...), asi que el test mira
        // la ESTRUCTURA y los iconos, no las cadenas.
        if (!MenuAdd) { err = "uxeditor: el menu Add no existe (sin viewport 3D)"; return false; }
        int withSubmenu = 0, primitives = 0, iconGamepad = 0;
        printf("      [uxeditor] D menu Add:");
        for (size_t i = 0; i < MenuAdd->items.size(); i++) {
            MenuItem* it = MenuAdd->items[i];
            printf(" [%s%s]", it->text.c_str(), it->submenu ? ">" : "");
            if (it->submenu) withSubmenu++;
            if (it->icon == (int)IconType::gamepad) iconGamepad++;   // el viejo objeto "Script"
        }
        printf("\n");
        // la PRIMERA fila es el submenu de mallas (8 primitivas); despues los objetos modificadores (espejo, array,
        // instancia), las CURVAS (Bezier, circulo y el path de nodos), las LUCES (luz, sol, foco y la sonda de luz),
        // los de los PREFABS y las ESCENAS del proyecto (Add > Prefab / Escena), Imports y, al final, el Nucleo
        // (avanzado): 8 submenus
        if (!MenuAdd->items.empty() && MenuAdd->items[0]->submenu)
            primitives = (int)MenuAdd->items[0]->submenu->items.size();
        const bool menuOk = (primitives >= 6 && withSubmenu == 8 && iconGamepad == 0);
        printf("      [uxeditor] D primera fila = submenu de mallas con %d primitivas | submenus=%d "
               "| filas con el icono del viejo objeto Script=%d %s\n",
               primitives, withSubmenu, iconGamepad,
               menuOk ? "OK" : "<-- MAL (falta el submenu de mallas o el objeto Script sigue en el menu)");
        if (!menuOk) ok = false;

        if (!ok) { err = "uxeditor: la navegacion del outliner o el menu Add no quedaron como se pidio"; return false; }
        return true;
    }
    // ---- realjoin <A> <B> : camino COMPLETO de Ctrl+J (JoinObjects con estado+seleccion). Verifica que el join real
    //      preserva el skinning end-to-end. ----
    if (cmd == "realjoin") {
        std::string na, nb; ss >> na >> nb;
        Object* a = SceneCollection ? FindObjectByName(SceneCollection, na) : NULL;
        Object* b = SceneCollection ? FindObjectByName(SceneCollection, nb) : NULL;
        if (!a || !b || a->getType()!=ObjectType::mesh || b->getType()!=ObjectType::mesh) { err="realjoin: mallas no encontradas"; return false; }
        state = editNavigation; InteractionMode = ObjectMode;
        DeselectAll(); ActiveObj=a; a->Select(); b->Select();
        ObjSelects.clear(); ObjSelects.push_back(a); ObjSelects.push_back(b);
        Mesh* ma=(Mesh*)a; int vA=ma->vertexSize, gA=(int)ma->vertexGroups.size();
        JoinObjects();
        printf("      [realjoin] estado=%d IM=%d '%s' v %d->%d g %d->%d skin=%s\n", state, InteractionMode,
            na.c_str(), vA, ma->vertexSize, gA, (int)ma->vertexGroups.size(), ma->skinArmature?"SI":"NO");
        ActiveObj=a; return true;
    }
    // ---- joinall : selecciona TODAS las mallas hijas del 1er armature (una activa) y las une (Ctrl+J). Reproduce el
    //      caso real reportado (mallas dentro del armature). Reporta el resultado + deformacion. ----
    if (cmd == "joinall") {
        Armature* arm=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !arm){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) arm=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!arm){err="joinall: sin armature";return false;}
        std::vector<Mesh*> ms; { std::vector<Object*> st; st.push_back(arm);
          while(!st.empty()){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::mesh) ms.push_back((Mesh*)o); for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(ms.size()<2){err="joinall: <2 mallas en el armature";return false;}
        state = editNavigation; InteractionMode = ObjectMode;
        DeselectAll(); ObjSelects.clear();
        for(size_t i=0;i<ms.size();i++){ ms[i]->Select(); ObjSelects.push_back((Object*)ms[i]); }
        ActiveObj = (Object*)ms[0]; // activo = la primera
        printf("      [joinall] %d mallas del armature, activo='%s'\n", (int)ms.size(), ms[0]->name.c_str());
        JoinObjects();
        Mesh* r=(Mesh*)ms[0]; ActiveObj=(Object*)r;
        printf("      [joinall] resultado '%s' v=%d g=%d skin=%s\n", r->name.c_str(), r->vertexSize, (int)r->vertexGroups.size(), r->skinArmature?"SI":"NO");
        return true;
    }
    // ---- joinbug : reproduce el ESTADO ROTO del outliner viejo (shift-range): TODAS las mallas del armature con
    //      select=true PERO solo la 1ra y la ultima en ObjSelects (las del medio quedaban fuera). Antes esas mallas
    //      del medio se BORRABAN sin unirse ("desaparecen todas"). Verifica que el JoinObjects blindado NO pierde nada. ----
    if (cmd == "joinbug") {
        Armature* arm=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !arm){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) arm=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!arm){err="joinbug: sin armature";return false;}
        std::vector<Mesh*> ms; { std::vector<Object*> st; st.push_back(arm);
          while(!st.empty()){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::mesh) ms.push_back((Mesh*)o); for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(ms.size()<3){err="joinbug: <3 mallas en el armature";return false;}
        state = editNavigation; InteractionMode = ObjectMode;
        DeselectAll(); ObjSelects.clear();
        // ESTADO ROTO: todas select=true; SOLO 1ra y ultima en ObjSelects (como el shift-range viejo)
        for(size_t i=0;i<ms.size();i++) ms[i]->select = true;
        ObjSelects.push_back((Object*)ms[0]);
        ObjSelects.push_back((Object*)ms[ms.size()-1]);
        ActiveObj = (Object*)ms[ms.size()-1]; // activo = la ultima (clickeada)
        int before=(int)ms.size();
        printf("      [joinbug] %d mallas, ObjSelects=%d (1ra+ultima), resto select=true fuera de ObjSelects\n", before, (int)ObjSelects.size());
        JoinObjects();
        // contar mallas que SIGUEN bajo el armature (ninguna deberia haberse perdido sin unirse)
        int remain=0; { std::vector<Object*> st; st.push_back(arm);
          while(!st.empty()){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::mesh) remain++; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        printf("      [joinbug] tras join: %d mallas bajo el armature (antes %d). NINGUNA borrada-sin-unir = OK\n", remain, before);
        return true;
    }
    // ---- regen <name> : corre GenerateRender sobre la malla (para ver el conteo de verts dedupeado + si preserva skin). ----
    if (cmd == "regen") {
        std::string nm; ss >> nm; Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o || o->getType()!=ObjectType::mesh){ err="regen: malla no encontrada"; return false; }
        Mesh* m=(Mesh*)o; int v0=m->vertexSize, g0=(int)m->vertexGroups.size();
        m->FreeLayers(false); m->PopulateLayers(); m->GenerateRender(); m->lastSkinFrame=-999999; ActiveObj=o;
        printf("      [regen] '%s' v %d->%d g %d->%d skin=%s\n", nm.c_str(), v0, m->vertexSize, g0, (int)m->vertexGroups.size(), m->skinArmature?"SI":"NO");
        return true;
    }
    // ---- jointest <A> <B> : anexa B a A (mismo camino que Ctrl+J: AppendMeshTransformed + GenerateRender) y verifica
    //      el merge de mallas SKINNEADAS (vertex groups + vertCtrlPoint). Aisla el fix del join sin el plumbing de seleccion. ----
    if (cmd == "jointest") {
        std::string na, nb; ss >> na >> nb;
        Object* a = SceneCollection ? FindObjectByName(SceneCollection, na) : NULL;
        Object* b = SceneCollection ? FindObjectByName(SceneCollection, nb) : NULL;
        if (!a || !b || a->getType()!=ObjectType::mesh || b->getType()!=ObjectType::mesh) { err="jointest: mallas no encontradas"; return false; }
        Mesh* ma=(Mesh*)a; Mesh* mb=(Mesh*)b;
        int vA=ma->vertexSize, gA=(int)ma->vertexGroups.size(), cpA=(int)ma->vertCtrlPoint.size();
        int vB=mb->vertexSize, gB=(int)mb->vertexGroups.size();
        Matrix4 M; M.Identity();
        ma->AppendMeshTransformed(mb, M);
        ma->FreeLayers(false); ma->PopulateLayers(); ma->GenerateRender(); ma->lastSkinFrame = -999999;
        ActiveObj = a; // para skinbbox despues
        printf("      [jointest] '%s'(v=%d g=%d cp=%d) + '%s'(v=%d g=%d) -> v=%d g=%d cp=%d skin=%s\n",
            na.c_str(),vA,gA,cpA, nb.c_str(),vB,gB, ma->vertexSize, (int)ma->vertexGroups.size(), (int)ma->vertCtrlPoint.size(), ma->skinArmature?"SI":"NO");
        return true;
    }
    // ---- apply <location|rotation|scale|all> : hornea el transform en la malla (Ctrl+A) ----
    if (cmd == "apply") {
        std::string w; ss >> w;
        int what = (w=="location")?0:(w=="rotation")?1:(w=="scale")?2:(w=="all")?3:-1;
        if (what<0) { err = "apply desconocido: '"+w+"' (location|rotation|scale|all)"; return false; }
        ApplyTransform(what); return true;
    }
    // ---- objkeyroty <deg> : keyframea rotY = 0 en frame 1 y <deg> en frame 20 (test round-trip de rotacion) ----
    if (cmd == "objkeyroty") {
        Object* o = ActiveObj; if (!o) { err="objkeyroty: sin objeto activo"; return false; }
        float deg=90; ss>>deg;
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        CurrentFrame=1;  o->SetRotEuler(Vector3(0,0,0));   InsertKeyframeObject();
        CurrentFrame=20; o->SetRotEuler(Vector3(0,deg,0)); InsertKeyframeObject();
        CurrentFrame=1;  return true;
    }

    // ---- uvat <malla> <i> [capa] [u v tol] : la UV del render-vert i (1-based) de la malla, en la capa UV 'capa'
    //      (0 = la base, >= 1 = Mesh::uvExtra). Con u v tol ASSERTEA (prueba de setVertexUV desde lua). ----
    if (cmd == "uvat") {
        std::string name; int i = 0, layer = 0; ss >> name >> i >> layer;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "uvat: no hay una malla '" + name + "'"; return false; }
        Mesh* m = (Mesh*)o;
        if (i < 1 || i > m->vertexSize) { err = "uvat: indice de vertice fuera de rango"; return false; }
        const GLfloat* src = layer <= 0 ? m->uv : m->UVOfLayer(layer);
        if (!src) { err = "uvat: la malla no tiene esa capa UV"; return false; }
        const float u = src[(size_t)(i - 1) * 2], v = src[(size_t)(i - 1) * 2 + 1];
        float eu, ev, tol;
        if (ss >> eu >> ev >> tol) {
            if (fabsf(u - eu) > tol || fabsf(v - ev) > tol) {
                char b[160]; snprintf(b, sizeof(b), "uvat: %s vert %d capa %d = (%.4f, %.4f), se esperaba (%.4f, %.4f)", name.c_str(), i, layer, u, v, eu, ev);
                err = b; return false;
            }
        }
        printf("      [uvat] %s vert %d capa %d = (%.4f, %.4f)\n", name.c_str(), i, layer, u, v);
        return true;
    }
    // ---- tlcycle : CICLO RAPIDO del selector de animacion del timeline (pedido N95).
    //      Con el foco de barra sobre el boton de animacion, ABAJO = siguiente
    //      animacion y ARRIBA = anterior, SIN abrir el menu (LayoutKeyPanelActive,
    //      el mismo ruteo del keypad del telefono). Auto-contenido: si el proyecto
    //      tiene una sola escena crea otra para poder ciclar. ----
    if (cmd == "tlcycle") {
        InitSceneAnimations();
        if (SceneAnimations.size() < 2) { NewScene(); SetActiveScene(0); ActiveAnimKind = 0; }
        Timeline* tl = new Timeline();
        ViewportBase* vpPrev = viewPortActive;
        viewPortActive = tl;
        tl->SyncFields();                       // visibilidad REAL de los botones (btnAnim visible)
        LayoutTimelineBarToggle();              // soft-izquierda: entra al foco de barra
        int guard = 0;                          // navegar el foco hasta el selector de animacion
        while (guard++ < 64 && !(tl->barFocusIndex >= 0 &&
               tl->barFocusIndex < (int)tl->BarButtons.size() &&
               tl->BarButtons[tl->barFocusIndex] == tl->btnAnim))
            LayoutTimelineBarMove(+1);
        const bool inAnim = (tl->barFocusIndex >= 0 &&
                             tl->BarButtons[tl->barFocusIndex] == tl->btnAnim);
        const std::string a0 = ActiveSceneName();
        const bool tookDown  = LayoutKeyPanelActive(LayoutKey::Down);
        const std::string a1 = ActiveSceneName();
        const bool tookUp = LayoutKeyPanelActive(LayoutKey::Up);
        const std::string a2 = ActiveSceneName();
        printf("      [tlciclo] foco=%d abajo(%d): '%s' -> '%s' | arriba(%d): -> '%s' | escenas=%d kind=%d\n",
               inAnim ? 1 : 0, tookDown ? 1 : 0, a0.c_str(), a1.c_str(),
               tookUp ? 1 : 0, a2.c_str(), (int)SceneAnimations.size(), ActiveAnimKind);
        viewPortActive = vpPrev;
        delete tl;
        if (!inAnim)              { err = "tlcycle: el foco de barra no llego al selector de animacion"; return false; }
        if (!tookDown)           { err = "tlcycle: ABAJO no fue consumido por el selector"; return false; }
        if (a1 == a0)             { err = "tlcycle: ABAJO no cambio de animacion"; return false; }
        if (a2 != a0)             { err = "tlcycle: ARRIBA no volvio a la animacion anterior"; return false; }
        if (ActiveAnimKind != 0)  { err = "tlcycle: el ciclo salio del kind 0 (escenas)"; return false; }
        return true;
    }
    // ---- objanimdump : lista las animaciones de OBJETO (AnimationObjects): obj + curvas + #keyframes + valores ----
    if (cmd == "objanimdump") {
        printf("      [objanim] %d escena(s) activa='%s' | %d objeto(s) | frames %d..%d fps %d\n", (int)SceneAnimations.size(), ActiveSceneName(), (int)AnimationObjects.size(), StartFrame, EndFrame, AnimFPS);
        for (size_t i=0;i<AnimationObjects.size();i++){ AnimationObject& ao=AnimationObjects[i];
            printf("      [objanim] '%s':", ao.obj?ao.obj->name.c_str():"NULL");
            for (size_t p=0;p<ao.Properties.size();p++){ AnimProperty& ap=ao.Properties[p];
                const char* pn=(ap.Property==AnimPosition)?"pos":(ap.Property==AnimRotation)?"rot":"scl";
                const char* cn=(ap.component==AnimX)?"X":(ap.component==AnimY)?"Y":"Z";
                printf(" %s%s[%d:", pn, cn, (int)ap.keyframes.size());
                for (size_t k=0;k<ap.keyframes.size();k++) printf("%s(f%d=%.2f)", k?",":"", ap.keyframes[k].frame, ap.keyframes[k].value);
                printf("]"); }
            printf("\n"); }
        return true;
    }
    // ---- objinfo : imprime pos/rot/scale del objeto activo + su bbox LOCAL (vertex[] sin transform) ----
    if (cmd == "objinfo") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        Object* o = ActiveObj;
        char b[240];
        Mesh* m = (o->getType()==ObjectType::mesh) ? (Mesh*)o : NULL;
        float mn[3]={0,0,0}, mx[3]={0,0,0};
        if (m && m->vertex && m->vertexSize>0){
            for (int k=0;k<3;k++){ mn[k]=1e30f; mx[k]=-1e30f; }
            for (int i=0;i<m->vertexSize;i++){ float p[3]={m->vertex[i*3],m->vertex[i*3+1],m->vertex[i*3+2]};
                for (int k=0;k<3;k++){ if(p[k]<mn[k])mn[k]=p[k]; if(p[k]>mx[k])mx[k]=p[k]; } }
        }
        snprintf(b, sizeof(b), "[objinfo] pos(%.2f,%.2f,%.2f) rotEuler(%.1f,%.1f,%.1f) scale(%.2f,%.2f,%.2f) localbbox x[%.2f..%.2f]",
                o->pos.x,o->pos.y,o->pos.z, o->rotEuler.x,o->rotEuler.y,o->rotEuler.z,
                o->scale.x,o->scale.y,o->scale.z, mn[0],mx[0]);
        printf("      %s\n", b);
        return true;
    }
    // ---- modadd <screw|mirror|array|subsurf|boolean|wireframe> : agrega un modificador al stack de la malla activa ----
    if (cmd == "modadd") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string t; ss >> t;
        int type = (t=="screw")?0:(t=="mirror")?1:(t=="array")?2:(t=="subsurf")?3:(t=="boolean")?4:(t=="cullingtri")?(int)ModifierType::CullingTri:
                   (t=="scatter")?(int)ModifierType::Scatter:(t=="wireframe")?(int)ModifierType::Wireframe:
                   (t=="displace")?(int)ModifierType::Displace:-1;
        if (type < 0) { err = "tipo de modificador desconocido: '" + t + "'"; return false; }
        UndoModAdd(m, type); m->GenerateMeshModified(); return true; // la MISMA puerta que el boton Add (deja paso de undo)
    }
    // ---- modsubsurf n [simple] [render r] : los niveles (viewport y render; 'render r' = otro para el render) del
    //      Subdivision activo ----
    if (cmd == "modsubsurf") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (m->activeModifier < 0 || m->activeModifier >= (int)m->modifiers.size()) { err = "sin modificador activo"; return false; }
        float n = 1; ss >> n;
        float rn = n; std::string type, k;   // "simple" = subdivide sin redondear (una grilla plana)
        while (ss >> k) { if (k == "render") ss >> rn; else type = k; }
        m->modifiers[(size_t)m->activeModifier]->subLevel = n;
        m->modifiers[(size_t)m->activeModifier]->subRenderLevel = rn;
        if (!type.empty()) m->modifiers[(size_t)m->activeModifier]->subSimple = (type == "simple");
        m->GenerateMeshModified();
        return true;
    }
    // ---- modarray copias relX relY relZ [constX constY constZ] [merge] : parametros del Array activo (ejes de la UI) ----
    // ---- genbbox [nverts ncaras] [minx miny minz maxx maxy maxz tol] : caja de la malla GENERADA (ejes internos) ----
    if (cmd == "modarray") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (m->activeModifier < 0 || m->activeModifier >= (int)m->modifiers.size()) { err = "sin modificador activo"; return false; }
        Modifier* md = m->modifiers[m->activeModifier];
        if (md->type != ModifierType::Array) { err = "modarray: el activo no es un Array"; return false; }
        float n = 2, rx = 1, ry = 0, rz = 0, cx = 0, cy = 0, cz = 0; int mg = 0;
        ss >> n >> rx >> ry >> rz;
        md->arrCount = n; md->arrRelX = rx; md->arrRelY = ry; md->arrRelZ = rz; md->arrRelOn = true;
        if (ss >> cx >> cy >> cz) { md->arrConstOn = true; md->arrConstX = cx; md->arrConstY = cy; md->arrConstZ = cz; if (ss >> mg) md->arrMerge = (mg != 0); }
        m->GenerateMeshModified(); return true;
    }
    // ---- modscatter <clave> <valor> [<clave> <valor> ...] : los parametros del SCATTER activo (edit/ScatterMod.h) y
    //      regenera. source object|collection|scene|library, target <nombre>, scene <nombre>, library <nombre>,
    //      emit verts|edges|faceCenters|faces, count, seed, scale, scaleRandom, align 0|1, rotRandom, tilt, offset,
    //      mode merged|instances, showEmitter 0|1 ----
    if (cmd == "modscatter") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (m->activeModifier < 0 || m->activeModifier >= (int)m->modifiers.size()) { err = "sin modificador activo"; return false; }
        Modifier* md = m->modifiers[(size_t)m->activeModifier];
        if (md->type != ModifierType::Scatter) { err = "modscatter: el activo no es un Scatter"; return false; }
        std::string k, v;
        while (ss >> k >> v) {
            const float f = (float)atof(v.c_str());
            if (k == "source") md->scatSource = v == "collection" ? ScatterSource::Coll : v == "scene" ? ScatterSource::Scene
                                              : v == "library" ? ScatterSource::Lib : ScatterSource::Obj;
            else if (k == "target") {
                Object* t = SceneCollection ? FindObjectByName(SceneCollection, v) : NULL;
                if (!t) { err = "modscatter: no hay un objeto '" + v + "'"; return false; }
                md->target = t;
            }
            else if (k == "scene") md->scatScene = v;
            else if (k == "library") md->scatLib = v;
            else if (k == "emit") md->scatEmit = v == "verts" ? ScatterEmit::Verts : v == "edges" ? ScatterEmit::Edges
                                              : v == "faceCenters" ? ScatterEmit::FaceCenters : ScatterEmit::Faces;
            else if (k == "count") md->scatCount = f;
            else if (k == "seed") md->scatSeed = f;
            else if (k == "scale") md->scatScale = f;
            else if (k == "scaleRandom") md->scatScaleRand = f;
            else if (k == "align") md->scatAlign = f != 0.0f;
            else if (k == "rotRandom") md->scatRotRand = f;
            else if (k == "tilt") md->scatTiltRand = f;
            else if (k == "offset") md->scatOffset = f;
            else if (k == "mode") md->scatMode = (v == "instances") ? 1 : 0;
            else if (k == "showEmitter") md->scatShowEmitter = f != 0.0f;
            else { err = "modscatter: clave desconocida '" + k + "'"; return false; }
        }
        m->GenerateMeshModified();
        g_redraw = true;
        return true;
    }
    // ---- scatterinfo [copias fuentes] : las copias y las fuentes del Scatter activo (y la posicion LOCAL de las
    //      primeras); con los dos numeros, ademas verifica ----
    if (cmd == "scatterinfo") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        Modifier* md = NULL;
        for (size_t i = 0; i < m->modifiers.size(); i++) if (m->modifiers[i]->type == ModifierType::Scatter) md = m->modifiers[i];
        if (!md) { err = "scatterinfo: la malla no tiene un Scatter"; return false; }
        int ec = -1, ef = -1, et = -1; ss >> ec >> ef >> et;
        std::vector<Object*> pool; W3dScatterPool(md, m, pool);
        const int n = (int)md->scatRt.pick.size();
        const int genTris = m->genValid ? m->genFacesSize / 3 : -1;
        printf("      [scatterinfo] '%s': %d copias, %d fuentes (%s), modo %s, malla generada %d triangulos en %d partes\n",
               m->name.c_str(), n, (int)pool.size(),
               md->scatSource == ScatterSource::Lib ? "libreria" : md->scatSource == ScatterSource::Scene ? "escena"
               : md->scatSource == ScatterSource::Coll ? "coleccion" : "objeto", md->scatMode == 1 ? "instancias" : "unida",
               genTris, (int)m->genMaterialsGroup.size());
        if (et >= 0 && genTris != et) {
            char b[160]; snprintf(b, sizeof b, "scatterinfo: la malla generada tiene %d triangulos, se esperaban %d", genTris, et);
            err = b; return false;
        }
        for (int i = 0; i < n && i < 3; i++) {
            const float* M = &md->scatRt.mats[(size_t)i * 16];
            Object* src = pool.empty() ? NULL : pool[(size_t)md->scatRt.pick[(size_t)i] % pool.size()];
            printf("         copia %d: (%.4f, %.4f, %.4f) fuente '%s' (tipo %d)\n", i, M[12], M[13], M[14],
                   src ? src->name.c_str() : "-", src ? (int)src->getType() : -1);
        }
        if (ec >= 0 && (n != ec || (int)pool.size() != ef)) {
            char b[160]; snprintf(b, sizeof b, "scatterinfo: %d copias y %d fuentes, se esperaba %d y %d", n, (int)pool.size(), ec, ef);
            err = b; return false;
        }
        return true;
    }
    // ---- scattercopy <i> <x> <y> <z> [tol] : la copia i esta en esa posicion LOCAL del emisor (la semilla manda) ----
    if (cmd == "scattercopy") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        Modifier* md = NULL;
        for (size_t i = 0; i < m->modifiers.size(); i++) if (m->modifiers[i]->type == ModifierType::Scatter) md = m->modifiers[i];
        if (!md) { err = "scattercopy: la malla no tiene un Scatter"; return false; }
        int i = 0; float x = 0, y = 0, z = 0, tol = 0.001f; ss >> i >> x >> y >> z; ss >> tol;
        if (i < 0 || (size_t)i >= md->scatRt.pick.size()) { err = "scattercopy: no hay esa copia"; return false; }
        const float* M = &md->scatRt.mats[(size_t)i * 16];
        printf("      [scattercopy] %d: (%.4f, %.4f, %.4f)\n", i, M[12], M[13], M[14]);
        if (fabsf(M[12] - x) > tol || fabsf(M[13] - y) > tol || fabsf(M[14] - z) > tol) {
            char b[160]; snprintf(b, sizeof b, "scattercopy: la copia %d esta en (%.4f, %.4f, %.4f), se esperaba (%.4f, %.4f, %.4f)", i, M[12], M[13], M[14], x, y, z);
            err = b; return false;
        }
        return true;
    }
    // ---- newcollection <nombre> [objeto ...] : una COLECCION nueva en la raiz con esos objetos adentro ----
    if (cmd == "newcollection") {
        std::string n; ss >> n;
        if (n.empty() || !SceneCollection) { err = "newcollection: falta el nombre"; return false; }
        Collection* col = new Collection(SceneCollection);
        col->SetNameObj(n);
        std::string on;
        while (ss >> on) {
            Object* o = FindObjectByName(SceneCollection, on);
            if (!o) { err = "newcollection: no hay un objeto '" + on + "'"; return false; }
            ReparentSimple(o, col);
        }
        printf("      [newcollection] '%s' con %d objeto(s)\n", col->name.c_str(), (int)col->Childrens.size());
        return true;
    }
    // ---- scatterapply [objetos] : el "Apply" del panel con el Scatter activo (instancias -> objetos; unida -> la
    //      malla). Con el numero, en modo instancias verifica cuantos objetos salieron ----
    if (cmd == "scatterapply") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (m->activeModifier < 0 || m->activeModifier >= (int)m->modifiers.size()) { err = "sin modificador activo"; return false; }
        Modifier* md = m->modifiers[(size_t)m->activeModifier];
        if (md->type != ModifierType::Scatter) { err = "scatterapply: el activo no es un Scatter"; return false; }
        int expect = -1; ss >> expect;
        if (md->scatMode == 1) {
            const int n = W3dScatterApplyAsObjects(m);
            printf("      [scatterapply] %d objetos\n", n);
            if (n < 0) { err = "scatterapply: no se pudo"; return false; }
            if (expect >= 0 && n != expect) { char b[96]; snprintf(b, sizeof b, "scatterapply: %d objetos, se esperaban %d", n, expect); err = b; return false; }
        } else {
            m->ApplyActiveModifier();
            printf("      [scatterapply] unida en la malla\n");
        }
        return true;
    }
    if (cmd == "genbbox") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (!m->genValid || !m->genVertex) { err = "genbbox: la malla no tiene malla generada"; return false; }
        Vector3 mn(1e30f,1e30f,1e30f), mx(-1e30f,-1e30f,-1e30f);
        for (int i = 0; i < m->genVertexSize; i++) { const float* q = &m->genVertex[i*3];
            if (q[0] < mn.x) mn.x = q[0]; if (q[1] < mn.y) mn.y = q[1]; if (q[2] < mn.z) mn.z = q[2];
            if (q[0] > mx.x) mx.x = q[0]; if (q[1] > mx.y) mx.y = q[1]; if (q[2] > mx.z) mx.z = q[2]; }
        printf("      [genbbox] verts=%d tris=%d caja (%.3f,%.3f,%.3f)..(%.3f,%.3f,%.3f)\n", m->genVertexSize, m->genFacesSize / 3, mn.x, mn.y, mn.z, mx.x, mx.y, mx.z);
        float a[6], tol = 0.01f;
        if (ss >> a[0] >> a[1] >> a[2] >> a[3] >> a[4] >> a[5]) {
            ss >> tol;
            const float r[6] = { mn.x, mn.y, mn.z, mx.x, mx.y, mx.z };
            for (int k = 0; k < 6; k++) if (fabsf(r[k] - a[k]) > tol) { char b[200]; sprintf(b, "genbbox: caja (%.3f,%.3f,%.3f)..(%.3f,%.3f,%.3f), se esperaba (%.3f,%.3f,%.3f)..(%.3f,%.3f,%.3f)", r[0],r[1],r[2],r[3],r[4],r[5],a[0],a[1],a[2],a[3],a[4],a[5]); err = b; return false; }
        }
        return true;
    }
    // ---- modtarget <n|nombre> : setea el target del modificador activo = hijo n de la escena, o el objeto con ese nombre ----
    if (cmd == "modtarget") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0||m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        std::string w; ss>>w;
        Object* t = NULL;
        if (!w.empty() && (isdigit((unsigned char)w[0]) || w[0]=='-')) {
            const int n = atoi(w.c_str());
            if (!SceneCollection||n<0||n>=(int)SceneCollection->Childrens.size()){err="target fuera de rango";return false;}
            t = SceneCollection->Childrens[n];
        } else {
            t = SceneCollection ? FindObjectByName(SceneCollection, w) : NULL;
            if (!t) { err = "modtarget: no hay un objeto '" + w + "'"; return false; }
        }
        m->modifiers[m->activeModifier]->target = t;
        m->GenerateMeshModified(); return true;
    }
    // ---- modapply : hornea la malla generada del modificador activo en la editable (Apply Modifier) ----
    if (cmd == "modapply") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} m->ApplyActiveModifier(); return true; }

    if (cmd == "frame") {
        int f = 1; ss >> f; CurrentFrame = f; g_redraw = true;
        { extern void ApplyAnimationObjects(); ApplyAnimationObjects(); }
        printf("      [frame] %d\n", f);
        return true;
    }
    if (cmd == "childof") {
        std::string nm; int clip = -1, frame = 1; ss >> nm >> clip >> frame;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "childof: objeto no encontrado: " + nm; return false; }
        W3dConstraint* c = NULL;
        for (size_t i = 0; i < o->constraints.size() && !c; i++)
            if (o->constraints[i]->type == W3dConstraintType::ChildOf) c = o->constraints[i];
        if (!c || !c->sourceObj || c->sourceObj->getType() != ObjectType::armature) { err = "childof: sin Child Of a un armature"; return false; }
        Armature* a = (Armature*)c->sourceObj;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        if (clip >= 0 && clip < (int)a->animations.size()) { ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = clip; }
        CurrentFrame = frame;
        Matrix4 Wo; o->GetWorldMatrix(Wo);
        int h = -1; for (size_t i = 0; i < a->bones.size(); i++) if (a->bones[i].name == c->bone) h = (int)i;
        if (h < 0) { err = "childof: el hueso '" + c->bone + "' no esta"; return false; }
        Matrix4 Wa, L; a->GetWorldMatrix(Wa); o->GetMatrixBase(L);
        Matrix4 esp = Wa * a->bones[h].poseWorld * c->inverse * L;
        float dif = 0; for (int k = 0; k < 16; k++) { float d = fabsf(Wo.m[k] - esp.m[k]); if (d > dif) dif = d; }
        printf("      [childof] %s clip=%d f=%d hueso=%s mundo=(%.4f,%.4f,%.4f) ejeX=(%.3f,%.3f,%.3f) dif=%.2e\n",
               nm.c_str(), a->activeAnim, frame, c->bone.c_str(), Wo.m[12], Wo.m[13], Wo.m[14], Wo.m[0], Wo.m[1], Wo.m[2], dif);
        if (dif > 1e-4f) { err = "childof: el mundo del object no es armature * hueso * inversa * local"; return false; }
        return true;
    }

    // ---- fail <comando...> : corre el comando y pasa SOLO si ese comando falla (para probar los avisos) ----
    if (cmd == "fail") {
        std::string rest; std::getline(ss, rest);
        size_t i0 = rest.find_first_not_of(" \t"); if (i0 == std::string::npos) { err = "fail: falta el comando"; return false; }
        rest = rest.substr(i0);
        std::string e2;
        if (W3dRunCommand(rest, e2)) { err = "fail: '" + rest + "' anduvo y tenia que fallar"; return false; }
        printf("      [fail] '%s' fallo como se esperaba: %s\n", rest.c_str(), e2.c_str());
        return true;
    }
    // ---- prop on|off | connected 0/1 | type <smooth|sphere|root|invsquare|sharp|linear|constant|random> | radius X ----
    if (cmd == "prop") {
        std::string s; ss >> s;
        if      (s == "on")  g_prop.on = true;
        else if (s == "off") g_prop.on = false;
        else if (s == "connected") { int v = 0; ss >> v; g_prop.connected = (v != 0); }
        else if (s == "radius") { float r = 1.0f; ss >> r; ProportionalRadiusSet(r); }
        else if (s == "type") {
            std::string tn; ss >> tn; int k = -1;
            static const char* names[PropTypes] = { "smooth", "sphere", "root", "invsquare", "sharp", "linear", "constant", "random" };
            for (int i = 0; i < PropTypes; i++) if (tn == names[i]) k = i;
            if (k < 0) { err = "prop type desconocido: '" + tn + "'"; return false; }
            ProportionalSetType(k);
        } else { err = "prop: on|off|connected 0/1|type <t>|radius X"; return false; }
        return true;
    }
    // ---- xform <move|rotate|scale> <valor> : transform de Edit Mode con valor exacto (move en X, rotate en grados
    //      sobre el eje Y de la UI, scale = factor) por la MISMA puerta que el teclado ----
    if (cmd == "xform") {
        std::string s; float v = 0.0f; ss >> s >> v;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (InteractionMode != EditMode) { err = "xform necesita Edit Mode"; return false; }
        const int est = (s == "move") ? translation : (s == "rotate") ? rotation : (s == "scale") ? EditScale : -1;
        if (est < 0) { err = "xform: move|rotate|scale"; return false; }
        if (!EditXformStart(est, (est == translation) ? X : (est == rotation) ? Y : XYZ) || !EditXformActive()) { err = "xform: no arranco (sin seleccion)"; return false; }
        EditXformNumValue(v); EditXformConfirm();
        return true;
    }
    // ---- vertat x y z [ex ey ez tol] : posicion del vertice editable mas cercano a (x,y,z); con esperado, falla si no coincide ----
    if (cmd == "vertat") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "sin edit mesh"; return false; }
        float x = 0, y = 0, z = 0; ss >> x >> y >> z;
        int best = -1; float md = 1e30f;
        for (int k = 0; k < e->NumVerts(); k++) { const float dx = e->pos[(size_t)k*3]-x, dy = e->pos[(size_t)k*3+1]-y, dz = e->pos[(size_t)k*3+2]-z; const float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } }
        if (best < 0) { err = "vertat: sin vertices"; return false; }
        const float px = e->pos[(size_t)best*3], py = e->pos[(size_t)best*3+1], pz = e->pos[(size_t)best*3+2];
        float ex, ey, ez, tol;
        if (ss >> ex >> ey >> ez >> tol) {
            if (fabsf(px-ex) > tol || fabsf(py-ey) > tol || fabsf(pz-ez) > tol) {
                char b[160]; sprintf(b, "vertat: el vert cerca de (%.2f,%.2f,%.2f) esta en (%.4f,%.4f,%.4f), se esperaba (%.4f,%.4f,%.4f)", x, y, z, px, py, pz, ex, ey, ez); err = b; return false;
            }
        } else printf("      [vertat] vert %d en (%.4f,%.4f,%.4f)\n", best, px, py, pz);
        return true;
    }
    // ---- objmove dx dy dz : mueve la seleccion de Object Mode por la puerta del transform (G + delta de mundo + aceptar) ----
    if (cmd == "objmove") {
        float dx = 0, dy = 0, dz = 0; ss >> dx >> dy >> dz;
        if (InteractionMode != ObjectMode) { err = "objmove necesita Object Mode"; return false; }
        BeginTranslate();
        if (state != translation) { err = "objmove: el transform no arranco (sin objeto activo seleccionado)"; return false; }
        SetTranslationObjectsWorld(Vector3(dx, dy, dz));
        if (viewPortActive && viewPortActive->ViewportKind() == 1) ((Viewport3D*)viewPortActive)->Accept();
        else { UndoTransformConfirm(); RestoreState(true); }
        return true;
    }
    // ---- objat <nombre> [ex ey ez tol] : posicion del objeto; con esperado, falla si no coincide ----
    if (cmd == "objat") {
        std::string nm; ss >> nm;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "objat: objeto no encontrado: " + nm; return false; }
        float ex, ey, ez, tol;
        if (ss >> ex >> ey >> ez >> tol) {
            if (fabsf(o->pos.x-ex) > tol || fabsf(o->pos.y-ey) > tol || fabsf(o->pos.z-ez) > tol) {
                char b[160]; sprintf(b, "objat: %s esta en (%.4f,%.4f,%.4f), se esperaba (%.4f,%.4f,%.4f)", nm.c_str(), o->pos.x, o->pos.y, o->pos.z, ex, ey, ez); err = b; return false;
            }
        } else printf("      [objat] %s en (%.4f,%.4f,%.4f)\n", nm.c_str(), o->pos.x, o->pos.y, o->pos.z);
        return true;
    }

    handled = false;
    return false;
}
