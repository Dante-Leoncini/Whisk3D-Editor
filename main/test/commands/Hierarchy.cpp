#include "Helpers.h"
#include <cmath>
#include <thread>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Outliner.h"
#include "ViewPorts/Parent.h"
#include "ViewPorts/PopUp/ProgressPopup.h"
#include "W3dDock.h"
#include "WhiskUI/objects/UI.h"
#include "io/W3dZip.h"
#include "objects/Instance.h"
#include "objects/Mirror.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include "objects/Gamepad.h"
#include "WhiskUI/objects/Rect2D.h"
#include "objects/Empty.h"
#include "objects/Collection.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "objects/Armature.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

// ---------------------------------------------------------------------------
//  helpers de 'deltree' / 'deltreew3d' / 'delcomposite'
//  (el comando de borrado es dueno del SUBARBOL, no solo de la raiz)
//
//  Para saber si un objeto se LIBERO DE VERDAD no hace falta ASAN ni tocar el Core:
//  ~Object avisa por la lista de ganchos (W3dUnlinkRegister, Objects.h), asi que
//  el test registra el suyo y anota las direcciones que pasaron por ahi. Solo se
//  COMPARAN punteros (nunca se desreferencian), asi que estos tests son validos
//  tambien con el bug puesto. El gancho queda registrado para siempre -no hay baja- y
//  por eso esta apagado salvo mientras un test mira (g_dlLooking).
// ---------------------------------------------------------------------------
static std::vector<Object*> g_dlFreed;
static bool g_dlLooking = false;
static void DlHook(Object* o) { if (g_dlLooking) g_dlFreed.push_back(o); }
static void DlLook()  { g_dlFreed.clear(); g_dlLooking = true; W3dUnlinkRegister(DlHook); }
static void DlRelease() { g_dlLooking = false; g_dlFreed.clear(); }
static bool DlFreed(const Object* o) {
    for (size_t i = 0; i < g_dlFreed.size(); i++) if (g_dlFreed[i] == o) return true;
    return false;
}

// cuantos objetos cuelgan de la escena (sin contar SceneCollection)
static int DlInScene() {
    int n = 0;
    std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
    while (!stack.empty()) { Object* o = stack.back(); stack.pop_back();
        if (o != SceneCollection) n++;
        for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]); }
    return n;
}
// el MISMO Object* alcanzado por DOS caminos del arbol (o sea: esta en dos listas de
// hijos a la vez). Devuelve el primero repetido, o NULL si el arbol esta sano. SOLO
// compara punteros -nunca desreferencia uno muerto- asi que sirve tambien con el bug
// puesto. Es el sintoma de 'delreparent': el outliner lo lista dos veces, el .w3d lo
// guarda duplicado y el destructor del comando de undo lo libera estando vivo.
static Object* DrAliasInScene() {
    std::vector<Object*> seen, stack;
    if (SceneCollection) stack.push_back(SceneCollection);
    while (!stack.empty()) {
        Object* o = stack.back(); stack.pop_back();
        for (size_t i = 0; i < seen.size(); i++) if (seen[i] == o) return o;
        seen.push_back(o);
        for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]);
    }
    return NULL;
}

// empuja pasos de undo BARATOS hasta que el fondo del stack se desaloja (MAXU=100):
// ese desalojo es el que dispara el destructor del comando de borrado
static void DlEvict(int n) { for (int i = 0; i < n; i++) UndoCaptureSelection(); }

bool ScriptHierarchyCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  delredo : el REDO de un borrado tiene que dejar el MISMO estado que el borrado
    //  real (Eliminar): ni ActiveObj ni ObjSelects pueden quedar apuntando a objetos
    //  DETACHADOS, porque de esos el DeleteUndo es DUENO y los libera cuando se cae
    //  del tope del stack (MAXU=100) -> punteros colgados -> SEGV.
    //  REPRO: add cube / selobj Cubo / delete / undo / redo + 110 acciones (la 100
    //  evicta el DeleteUndo y libera el cubo; la primera lectura de ActiveObj muere).
    // ============================================================================
    // ============================================================================
    //  w3dhijos : LOS HIJOS SOBREVIVEN AL .w3d BAJO **CUALQUIER** TIPO DE PADRE
    //
    //  El guardado llamaba a WriteChildren rama por rama y se OLVIDABA de la mitad:
    //  coleccion/espejo/instancia/constraint/curva/armature si, y ui/script/camara/luz/
    //  mesh(modelo y glb)/generico NO. El lector era igual de asimetrico. O sea que
    //  "add cube / parent Cubo.001 Cubo / guardarw3d" dejaba a Cubo.001 FUERA DEL
    //  ARCHIVO, sin un solo aviso (el contador gNotCovered solo mira curvas sin
    //  origen): PERDIDA DE DATOS MUDA en el primer minuto de uso.
    //  Ahora los hijos se escriben y se leen en UN solo lugar (WriteChildren al final de
    //  WriteObject / JsonObject sobre JsonObjectCreate), asi que una rama nueva hereda
    //  la jerarquia sin que su autor tenga que acordarse de nada. Este test pone UN hijo
    //  bajo CADA tipo de padre y exige que vuelvan TODOS.
    //
    //  EL CASO ESPECIAL ES LA UI: sus elementos 2D viajan en el .w3dui, NO en el .w3d.
    //  Escribirlos en los dos lados los DUPLICA al reabrir. Por eso el test le cuelga a
    //  la UI las dos cosas -un Rect2D (va al .w3dui) y una malla (va al .w3d)- y verifica
    //  que las dos vuelvan UNA sola vez.
    // ============================================================================
    if (cmd == "w3dchildren") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        const std::string f = W3dDebugFile("w3dhijos.w3d");
        // curva CON archivo de origen (el caso real: el riel de camara sale de un .txt)
        const std::string curvePath = W3dDebugFile("w3dhijos_curva.txt");
        { FILE* fc = fopen(curvePath.c_str(), "w");
          if (!fc) { err = "w3dchildren: no pude escribir " + curvePath; return false; }
          fputs("count 3\np 0 0 0\np 1 0 0\np 2 1 0\n", fc); fclose(fc); }

        // --- un padre de CADA tipo, cada uno con un hijo de nombre unico ---
        std::vector<Object*> parents;
        std::vector<std::string> nameParent, nameChild;
        std::vector<int> parentType;
        Object* pMesh = NewMesh(MeshType(MeshType::cube), NULL, false); pMesh->SetNameObj("PMalla");
        Camera* pCam = new Camera(NULL, Vector3(0, 0, 5), Vector3(0, 0, 0)); pCam->SetNameObj("PCam");
        Light* pLight = Light::Create(NULL, 1, 2, 2); if (!pLight) { err = "w3dchildren: Light::Create dio NULL"; return false; }
        pLight->SetNameObj("PLuz");
        ObjectScript* pScr = new ObjectScript(NULL); pScr->SetNameObj("PScript");
        UI* pUI = new UI(NULL, Vector3(0, 0, 0)); pUI->SetNameObj("PUI");
        Collection* pCol = new Collection(SceneCollection); pCol->SetNameObj("PCol");
        Armature* pArm = new Armature(NULL, Vector3(0, 0, 0)); pArm->SetNameObj("PArm");
        Curve* pCur = new Curve(NULL);
        if (!pCur->LoadFromFile(curvePath)) { err = "w3dchildren: no cargo la curva de prueba"; return false; }
        pCur->SetNameObj("PCurva");
        Curve* pCurNo  = new Curve(NULL); pCurNo->SetNameObj("PCurvaSin");   // SIN origen: el nodo igual vuelve
        Instance* pIns = new Instance(NULL, (Mesh*)pMesh); pIns->SetNameObj("PInst");
        Mirror* pEsp = new Mirror(NULL); pEsp->SetNameObj("PEspejo");
        // el objeto Constraint viejo se dio de baja. El caso que este test cuidaba -"un padre
        // de este tipo no puede perder sus hijos al guardar"- sigue vivo con un Empty que
        // ADEMAS lleva un constraint encima: es el nodo que mas cerca queda del viejo y de
        // paso comprueba que escribir el stack no se coma el bloque "hijos".
        Empty* pCons = new Empty(NULL); pCons->SetNameObj("PCons");
        pCons->constraints.push_back(new W3dConstraint(W3dConstraintType::Billboard));
        Empty* pGen = new Empty(NULL); pGen->SetNameObj("PGenerico");

        parents.push_back(pMesh);  nameParent.push_back("PMalla");     nameChild.push_back("HMalla");
        parents.push_back(pCam);    nameParent.push_back("PCam");       nameChild.push_back("HCam");
        parents.push_back(pLight);    nameParent.push_back("PLuz");       nameChild.push_back("HLuz");
        parents.push_back(pScr);    nameParent.push_back("PScript");    nameChild.push_back("HScript");
        parents.push_back((Object*)pUI); nameParent.push_back("PUI");   nameChild.push_back("HUI");
        parents.push_back(pCol);    nameParent.push_back("PCol");       nameChild.push_back("HCol");
        parents.push_back(pArm);    nameParent.push_back("PArm");       nameChild.push_back("HArm");
        parents.push_back(pCur);    nameParent.push_back("PCurva");     nameChild.push_back("HCurva");
        parents.push_back(pCurNo); nameParent.push_back("PCurvaSin");  nameChild.push_back("HCurvaSin");
        parents.push_back(pIns);    nameParent.push_back("PInst");      nameChild.push_back("HInst");
        parents.push_back(pEsp);    nameParent.push_back("PEspejo");    nameChild.push_back("HEspejo");
        parents.push_back(pCons);   nameParent.push_back("PCons");      nameChild.push_back("HCons");
        parents.push_back(pGen);    nameParent.push_back("PGenerico");  nameChild.push_back("HGenerico");
        for (size_t i = 0; i < parents.size(); i++) {
            Object* h = NewMesh(MeshType(MeshType::cube), NULL, false);
            h->SetNameObj(nameChild[i]);
            ReparentSimple(h, parents[i]);
            parentType.push_back((int)parents[i]->getType());
        }
        // el objeto Script se dio de baja igual que el Constraint viejo: al ABRIR,
        // el .w3d lo MIGRA a un objeto vacio con el mismo nombre, sus hijos y sus scripts.
        // Asi que su hijo tiene que volver igual, pero bajo un padre de tipo 'empty'.
        for (size_t i = 0; i < parents.size(); i++)
            if (nameParent[i] == "PScript") parentType[i] = (int)ObjectType::empty;
        // la UI lleva ADEMAS un elemento 2D: ese va SOLO en el .w3dui (no se duplica)
        Rect2D* w = new Rect2D(pUI); w->SetNameObj("HWidget");
        (void)w;
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;

        if (!SaveW3D(f)) { err = "w3dchildren: fallo el guardado"; return false; }
        OpenProjectNow(f);

        // --- verificar: cada hijo volvio UNA vez y bajo un padre del MISMO getType/getName ---
        std::string missing, loose;
        for (size_t i = 0; i < nameChild.size(); i++) {
            int n = DlCountName(nameChild[i]);
            Object* h = NULL;
            { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
              while (!st.empty()) { Object* o = st.back(); st.pop_back();
                  if (o != SceneCollection && o->name == nameChild[i]) { h = o; break; }
                  for (size_t k = 0; k < o->Childrens.size(); k++) st.push_back(o->Childrens[k]); } }
            const bool good = (n == 1 && h && h->Parent && h->Parent->name == nameParent[i] &&
                               (int)h->Parent->getType() == parentType[i]);
            if (!good) {
                ok = false;
                if (n == 0) missing += (missing.empty() ? "" : " ") + nameChild[i];
                else loose += (loose.empty() ? "" : " ") + nameChild[i] + "(" +
                                (h && h->Parent ? h->Parent->name : std::string("NULL")) + ")";
            }
        }
        // el elemento 2D: por PREFIJO, no por nombre exacto. Si se escribe en los DOS
        // archivos, la copia del .w3d entra con el nombre ya tomado y la reparacion de
        // carga la renombra a "HWidget.001": el nombre exacto seguiria dando 1.
        int widgets = 0;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o != SceneCollection && o->name.compare(0, 7, "HWidget") == 0) widgets++;
              for (size_t k = 0; k < o->Childrens.size(); k++) st.push_back(o->Childrens[k]); } }
        printf("      [w3dhijos] %d padres (malla/camara/luz/script/ui/coleccion/armature/curva/"
               "curva-sin-origen/instancia/espejo/con-constraint/generico): perdidos='%s' mal colgados='%s' | "
               "elemento 2D de la UI: %d (esperado 1) %s\n",
               (int)nameChild.size(), missing.c_str(), loose.c_str(), widgets,
               (ok && widgets == 1) ? "OK" : "<-- MAL");
        if (widgets != 1) ok = false;
        if (!ok) { err = "w3dchildren: guardar/reabrir pierde (o duplica) los hijos de algun tipo de padre"; return false; }
        printf("      [w3dhijos] OK (el subarbol sobrevive al .w3d bajo TODOS los tipos de padre)\n");
        return true;
    }

    // ============================================================================
    //  delreparent : UN HIJO PRESERVADO NO PUEDE QUEDAR EN DOS LISTAS DE HIJOS
    //
    //  Al borrar un objeto, sus hijos NO seleccionados se PRESERVAN subiendolos al abuelo
    //  (RepEntry). El undo/redo replayaba esas replicas asumiendo que el hijo seguia donde
    //  el comando lo dejo... y REPARENTAR NO ERA DESHACIBLE (ObjectMode.cpp, W3dAttachTo),
    //  o sea que no vaciaba el stack de redo y el usuario podia mudarlo en el medio. Como
    //  RemoveChild(p,c) solo saca 'c' de p->Childrens, sacarlo del padre EQUIVOCADO era un
    //  no-op y el push_back metia el MISMO Object* en una SEGUNDA lista de hijos. De ahi
    //  salen las cuatro fases, que son los repros del usuario tal cual:
    //
    //  *** ACTUALIZADO EN LA RONDA 14 (cambio DELIBERADO) ***
    //  Reparentar AHORA es deshacible (ver el test 'reparentundo'), asi que el Ctrl+P de este
    //  test empuja su propio paso y VACIA el stack de redo. Cambian dos cosas y las dos a
    //  proposito: (1) en la fase A el primer Ctrl+Z deshace la MUDANZA -antes deshacia el
    //  borrado- y hace falta un segundo para devolver el objeto borrado; (2) en la fase C el
    //  Ctrl+Y ya no tiene nada que rehacer. Lo que este test sigue midiendo -y es su razon de
    //  ser- es que NINGUN Object* termina en dos listas de hijos por ninguno de los caminos.
    //    A  (Supr + Ctrl+P + Ctrl+Z)          -> el outliner listaba 'Hijo' DOS VECES
    //    A' (lo mismo + guardar)              -> el .w3d salia con 'Hijo' DUPLICADO
    //    B  (A + borrar + desalojar el stack) -> W3dFreeSubtree liberaba al hijo
    //                                            aliaseado con la escena VIVA apuntandolo:
    //                                            use-after-free en la primera pasada
    //    C  (con Ctrl+Y en vez de Ctrl+Z, y despues abrir otro proyecto) -> doble free en
    //       RestartScene. Ademas el redo NO recomputaba las replicas, asi que lo que el
    //       usuario parentaba bajo el borrado DESPUES del Ctrl+Z se iba detachado y se perdia.
    // ============================================================================
    if (cmd == "delreparent") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);

        // ---------- A: Supr / Ctrl+P / Ctrl+Z ----------
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        Object* parent = NewMesh(MeshType(MeshType::cube), NULL, false); parent->SetNameObj("Padre");
        Object* child  = NewMesh(MeshType(MeshType::cube), NULL, false); child->SetNameObj("Hijo");
        Object* other  = NewMesh(MeshType(MeshType::cube), NULL, false); other->SetNameObj("Otro");
        ReparentSimple(child, parent);
        UndoClear();
        DtDelete(parent);                  // Supr: 'Hijo' se PRESERVA subiendo al abuelo (la raiz)
        ReparentSimple(child, other);      // Ctrl+P: el usuario lo muda a mano (deshacible: vacia el redo)
        UndoUndo();                        // Ctrl+Z 1: deshace la MUDANZA -> 'Hijo' vuelve a la raiz
        int nChild = DlCountName("Hijo");
        Object* alias = DrAliasInScene();
        bool aOk = (nChild == 1 && alias == NULL && child->Parent == SceneCollection);
        printf("      [delreparent] A (Supr/Ctrl+P/Ctrl+Z): 'Hijo' en la escena=%d (esperado 1) "
               "padre='%s' (esperado la raiz: el Ctrl+Z deshace el Ctrl+P) aliaseado=%s %s\n",
               nChild, child->Parent ? child->Parent->name.c_str() : "NULL",
               alias ? "SI" : "no", aOk ? "OK" : "<-- MAL (el mismo objeto en dos listas de hijos)");
        if (!aOk) ok = false;
        UndoUndo();                  // Ctrl+Z 2: AHORA si vuelve el borrado, con 'Hijo' adentro
        int nChild2 = DlCountName("Hijo");
        Object* alias2 = DrAliasInScene();
        bool a2Ok = (nChild2 == 1 && alias2 == NULL && child->Parent == parent);
        printf("      [delreparent] A2 (+ Ctrl+Z): 'Hijo'=%d (esperado 1) padre='%s' (esperado Padre) "
               "aliaseado=%s %s\n", nChild2, child->Parent ? child->Parent->name.c_str() : "NULL",
               alias2 ? "SI" : "no", a2Ok ? "OK" : "<-- MAL");
        if (!a2Ok) ok = false;

        // ---------- A': lo mismo, pero GUARDADO ----------
        {
            const std::string f = W3dDebugFile("delreparent.w3d");
            if (!SaveW3D(f)) { err = "delreparent: fallo el guardado"; return false; }
            std::string js;
            if (!DtSceneJson(f, js)) { err = "delreparent: no pude leer la escena del .w3d"; return false; }
            DtOnlyScene(js);
            std::vector<std::string> names; DtValues(js, "name", names);
            int inFile = 0; std::string repeated;
            for (size_t i = 0; i < names.size(); i++) {
                if (names[i] == "Hijo") inFile++;
                for (size_t k = i + 1; k < names.size(); k++)
                    if (names[k] == names[i] && repeated.empty()) repeated = names[i];
            }
            bool apOk = (inFile == 1 && repeated.empty());
            printf("      [delreparent] A' (+ guardar): 'Hijo' en el .w3d=%d (esperado 1) repetido='%s' %s\n",
                   inFile, repeated.c_str(),
                   apOk ? "OK" : "<-- MAL (el archivo queda corrupto: al reabrir salen Hijo y Hijo.001)");
            if (!apOk) ok = false;
        }

        // ---------- B: seguir borrando y DESALOJAR el historial (use-after-free) ----------
        DtDelete(other);                  // 'Hijo' se preserva otra vez (ahora a la raiz)
        DlEvict(240);                     // los comandos se caen del stack y liberan lo detachado
        {   // caminar el arbol VIVO: con el bug, aca se lee memoria liberada (SEGV)
            const int live = DlInScene();
            const int nH = DlCountName("Hijo");
            Object* to = DrAliasInScene();
            bool bOk = (nH == 1 && to == NULL);
            printf("      [delreparent] B (+ borrar + %d pasos que desalojan el stack): objetos=%d "
                   "'Hijo'=%d aliaseado=%s %s\n", 240, live, nH, to ? "SI" : "no",
                   bOk ? "OK" : "<-- MAL (el hijo aliaseado se libero con la escena apuntandolo)");
            if (!bOk) ok = false;
        }

        // ---------- C: el mismo patron con Ctrl+Y, y despues ABRIR OTRO PROYECTO ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Object* p2 = NewMesh(MeshType(MeshType::cube), NULL, false); p2->SetNameObj("Padre");
            Object* h2 = NewMesh(MeshType(MeshType::cube), NULL, false); h2->SetNameObj("Hijo");
            Object* o2 = NewMesh(MeshType(MeshType::cube), NULL, false); o2->SetNameObj("Otro");
            ReparentSimple(h2, p2);
            UndoClear();
            DtDelete(p2);
            UndoUndo();                     // 'Padre' vuelve con 'Hijo' adentro
            ReparentSimple(h2, o2);         // el usuario lo muda: AHORA vacia el stack de redo
            const bool redoEmpty = !UndoHasRedo();   // <- la ventana del fallo A, cerrada de raiz
            UndoRedo();                  // Ctrl+Y: ya no hay nada que rehacer
            int nH = DlCountName("Hijo");
            Object* to = DrAliasInScene();
            bool cOk = (nH == 1 && to == NULL && h2->Parent == o2 && redoEmpty);
            printf("      [delreparent] C (Ctrl+Y): 'Hijo' en la escena=%d (esperado 1) padre='%s' "
                   "(esperado Otro) redo vaciado por el Ctrl+P=%s aliaseado=%s %s\n",
                   nH, h2->Parent ? h2->Parent->name.c_str() : "NULL", redoEmpty ? "si" : "NO",
                   to ? "SI" : "no", cOk ? "OK" : "<-- MAL");
            if (!cOk) ok = false;
            // y ahora ABRIR OTRO PROYECTO: RestartScene camina el arbol y libera (doble free)
            const std::string f2 = W3dDebugFile("delreparent_otro.w3d");
            if (!SaveW3D(f2)) { err = "delreparent: fallo el guardado del segundo proyecto"; return false; }
            OpenProjectNow(f2);
            const int nH2 = DlCountName("Hijo");
            Object* to2 = DrAliasInScene();
            bool dOk = (nH2 == 1 && to2 == NULL);
            printf("      [delreparent] C (+ abrir otro proyecto): 'Hijo'=%d (esperado 1) aliaseado=%s %s\n",
                   nH2, to2 ? "SI" : "no", dOk ? "OK" : "<-- MAL (doble free en ReiniciarEscena)");
            if (!dOk) ok = false;
        }

        if (!ok) { err = "delreparent: el replay de los hijos preservados aliasea el objeto en dos padres"; return false; }
        printf("      [delreparent] OK (A/A'/B/C: ningun objeto queda en dos listas de hijos)\n");
        return true;
    }

    // ============================================================================
    //  reparentundo: MUDAR UN OBJETO ES UN PASO DE UNDO (fallo A de la ronda 14)
    //
    //  EL BUG, EN UNA LINEA: un comando parado en el stack de REDO guarda POSICIONES DEL
    //  ARBOL y las replaya al rehacer; mientras reparentar no empujaba ningun paso, el redo
    //  La seleccion retenia objetos de la escena anterior y permitia moverlos. El caso de regresion,
    //  cinco teclas: "add cube; selobj Cubo; delete; undo; parent Cubo Cubo.001; redo"
    //  (Supr, Ctrl+Z, Ctrl+P, Ctrl+Y). El Ctrl+Y buscaba la raiz borrada SOLO en
    //  e.parent->Childrens, no la encontraba, no la sacaba de ningun lado... y aun asi ponia
    //  inScene=false: el comando pasaba a creerse DUENO de un objeto que seguia VIVO y
    //  colgado en la escena. De ahi salian los cuatro sintomas: Ctrl+Y mudo, el MISMO
    //  Object* en dos listas de hijos.w3d corrupto con el nombre repetido, y SEGV cuando
    //  el historial desalojaba al comando (110 renombres despues).
    //  La ronda 13 blindo el HIJO PRESERVADO (test 'delreparent'); la RAIZ seguia abierta.
    //
    //  QUE PRUEBA ESTE TEST (y por que en este orden):
    //   A. el caso de regresion por las CUATRO puertas de usuario y con RAIZ Y con HIJO: mover
    //      VACIA el stack de redo, asi que no queda ningun comando esperando un arbol viejo.
    //   B. ciclos delete/reparent/undo/redo en varios ordenes: ningun alias, nunca.
    //   C. Ctrl+Z deshace un Ctrl+P: vuelve el PADRE, el ORDEN entre hermanos y el TRANSFORM
    //      local (los caminos Keep Transform reescriben pos/rot/getScale: sin guardarlas, el
    //      objeto volvia a su padre pero saltaba de lugar).
    //   D. N objetos emparentados de una = UN SOLO Ctrl+Z.
    //   E. una mudanza que deja al objeto donde estaba NO ensucia el historial.
    //   F. CINTURON Y TIRADORES: mover por un camino que NO deja paso de undo (la puerta
    //      W3dNamesLoading, la de los loaders y el modal) y rehacer el borrado igual: el
    //      redo tiene que resolver el padre REAL, no aliasear y no liberar un objeto vivo.
    //      Esta fase es la que falla si se saca el guard de Detachar (paso 0).
    // ============================================================================
    if (cmd == "reparentundo") {
        bool ok = true;
        extern void RestartScene();
        static const char* DOOR[4] = { "Ctrl+P (menu Set Parent)", "drag&drop del outliner",
                                         "modemenu mover del outliner",  "Set Parent de la seleccion" };
        struct P {
            // fila del outliner donde vive 'o': se busca con el MISMO click que usa el usuario
            // (asi no hay que replicar el layout de las filas en el test)
            static int RowOf(Outliner& ol, Object* o) {
                for (int f = 0; f < 64; f++) {
                    DeselectAll(); ActiveObj = NULL;
                    ol.ClickSelect(ol.x + ol.width / 2, RowY(ol, f));
                    if (ActiveObj == o) return f;
                }
                return -1;
            }
            static int RowY(Outliner& ol, int row) {
                return ol.y + borderGS + ol.PosY + ol.BarTopOffset() +
                       row * RowHeightGS + RowHeightGS / 2;   // el CENTRO de la fila
            }
            // mueve 'o' bajo 'destino' por la puerta del usuario numero 'puerta' (0..3).
            // 'destino' tiene que ser el hermano ANTERIOR de 'o' para la puerta 2 (asi es el
            // "adentro" del modo mover: hijo del hermano de arriba).
            static bool Move(int door, Object* o, Object* destination, Outliner& ol) {
                if (door == 0) {                      // menu Set Parent > Object (Parent.cpp)
                    DeselectAll(); o->Select(); destination->Select(); ActiveObj = destination;
                    ActionSetParent(0);
                } else if (door == 1) {               // drag&drop al CENTRO de la fila destino
                    int f = RowOf(ol, destination);
                    if (f < 0) return false;
                    ol.dragObject = o; ol.dragging = true;
                    ol.ReleaseDrag(ol.x + ol.width / 2, RowY(ol, f));
                } else if (door == 2) {               // modo MOVER (teclado): 3 = adentro
                    DeselectAll(); o->Select(); ActiveObj = o;
                    ol.MoveStart(); ol.MoveStep(3); ol.MoveConfirm();
                } else {                                // Ctrl+P sobre la seleccion (ObjectMode.h)
                    DeselectAll(); o->Select(); destination->Select(); ActiveObj = destination;
                    SetParentSelection();
                }
                return o->Parent == destination;
            }
        };
        Outliner ol; ol.x = 0; ol.y = 0; ol.Resize(320, 600);

        // ---------- A: el caso de regresion, por las CUATRO puertas, con RAIZ y con HIJO ----------
        for (int door = 0; door < 4 && ok; door++) {
            for (int withChild = 0; withChild < 2 && ok; withChild++) {
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
                UndoClear();
                // ORDEN: 'Destino' ANTES que 'Raiz' (el modo mover mete al objeto adentro del
                // hermano de ARRIBA). 'Hijo' cuelga de 'Raiz' cuando toca la variante con hijo.
                Object* destination = NewMesh(MeshType(MeshType::cube), NULL, false); destination->SetNameObj("Destino");
                Object* root        = NewMesh(MeshType(MeshType::cube), NULL, false); root->SetNameObj("Raiz");
                Object* child = NULL, *neighbor = NULL;
                if (withChild) { neighbor = NewMesh(MeshType(MeshType::cube), NULL, false); neighbor->SetNameObj("Vecino");
                               ReparentSimple(neighbor, root);
                               child = NewMesh(MeshType(MeshType::cube), NULL, false); child->SetNameObj("Hijo");
                               ReparentSimple(child, root); }
                UndoClear();
                Object* moved = withChild ? child : root;   // el que el usuario mueve DESPUES del Ctrl+Z
                // el modo mover solo sabe meter al objeto adentro de su hermano ANTERIOR, asi que
                // ahi el destino es ese hermano ('Destino' para la raiz, 'Vecino' para el hijo)
                Object* dest = (withChild && door == 2) ? neighbor : destination;
                DtDelete(root);                           // Supr (con hijo: 'Hijo' sube al abuelo)
                UndoUndo();                               // Ctrl+Z: el comando queda en el REDO
                bool didMove = P::Move(door, moved, dest, ol);   // Ctrl+P / drag / mover / Set Parent
                bool redoEmpty = !UndoHasRedo();          // <-- LA RAIZ DEL FALLO A, cerrada
                UndoRedo();                               // Ctrl+Y: ya no hay nada que rehacer
                Object* alias = DrAliasInScene();
                int nMov = DlCountName(withChild ? "Hijo" : "Raiz");
                bool fOk = (didMove && redoEmpty && alias == NULL && nMov == 1 && moved->Parent == dest);
                // y el sintoma S4: al desalojarse el historial, el comando NO puede liberar un
                // objeto que sigue vivo en la escena
                DlLook(); DlEvict(240);
                bool freed = DlFreed(moved);
                int live = DlInScene();                 // camina el arbol: con el bug es memoria liberada
                DlRelease();
                if (freed || live <= 0) fOk = false;
                printf("      [reparentundo] A puerta '%s' (%s): movio=%s redo vaciado=%s aliaseado=%s "
                       "'%s'=%d padre='%s' liberado con el objeto vivo=%s %s\n",
                       DOOR[door], withChild ? "hijo preservado" : "root borrada",
                       didMove ? "si" : "NO", redoEmpty ? "si" : "NO", alias ? "SI" : "no",
                       withChild ? "Hijo" : "Raiz", nMov,
                       moved->Parent ? moved->Parent->name.c_str() : "NULL",
                       freed ? "SI" : "no", fOk ? "OK" : "<-- MAL");
                if (!fOk) ok = false;
            }
        }

        // ---------- B: ciclos delete/reparent/undo/redo en varios ordenes ----------
        for (int order = 0; order < 3 && ok; order++) {
            RestartScene();
            InteractionMode     = ObjectMode; state = editNavigation; PlayAnimation = false;
            Object* destination = NewMesh(MeshType(MeshType::cube), NULL, false); destination->SetNameObj("Destino");
            Object* root        = NewMesh(MeshType(MeshType::cube), NULL, false); root->SetNameObj("Raiz");
            UndoClear();
            if (order == 0) {          // mudar ANTES de borrar, y deshacer las dos cosas
                ReparentSimple(root, destination); DtDelete(root); UndoUndo(); UndoUndo();
                UndoRedo(); UndoRedo();
            } else if (order == 1) {   // borrar, deshacer, rehacer, deshacer, mudar, rehacer
                DtDelete(root); UndoUndo(); UndoRedo(); UndoUndo();
                ReparentSimple(root, destination); UndoRedo();
            } else {                   // mudar, deshacer, mudar de nuevo, borrar, deshacer
                ReparentSimple(root, destination); UndoUndo(); ReparentSimple(root, destination);
                DtDelete(root); UndoUndo();
            }
            Object* alias = DrAliasInScene();
            int nRoot = DlCountName("Raiz");
            bool bOk = (alias == NULL && nRoot <= 1);
            DlLook(); DlEvict(240);
            if (DlInScene() <= 0) bOk = false;   // el arbol se camina entero (no hay punteros muertos)
            DlRelease();
            printf("      [reparentundo] B ciclo %d: 'Raiz' en la escena=%d aliaseado=%s %s\n",
                   order, nRoot, alias ? "SI" : "no", bOk ? "OK" : "<-- MAL");
            if (!bOk) ok = false;
        }

        // ---------- C: Ctrl+Z deshace un Ctrl+P (padre + ORDEN entre hermanos + transform) ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            Object* a = NewMesh(MeshType(MeshType::cube), NULL, false); a->SetNameObj("Uno");
            Object* b = NewMesh(MeshType(MeshType::cube), NULL, false); b->SetNameObj("Dos");
            Object* c = NewMesh(MeshType(MeshType::cube), NULL, false); c->SetNameObj("Tres");
            b->pos = Vector3(3.0f, 0.0f, 0.0f);
            c->pos = Vector3(0.0f, 5.0f, 0.0f);
            UndoClear();
            Object* parentPrev = b->Parent;
            int idxPrev  = -1;
            Object* cont = b->Parent ? b->Parent : SceneCollection;
            for (size_t i = 0; i < cont->Childrens.size(); i++) if (cont->Childrens[i] == b) idxPrev = (int)i;
            const Vector3 posPrev = b->pos;
            ReparentKeepTransform(b, c);     // Keep Transform: REESCRIBE pos (b queda global igual)
            const bool changePos = (b->pos.x != posPrev.x || b->pos.y != posPrev.y || b->pos.z != posPrev.z);
            UndoUndo();
            int idxAfter = -1;
            Object* cont2 = b->Parent ? b->Parent : SceneCollection;
            for (size_t i = 0; i < cont2->Childrens.size(); i++) if (cont2->Childrens[i] == b) idxAfter = (int)i;
            bool cOk = (b->Parent == parentPrev && idxAfter == idxPrev && !UndoHasSomething() &&
                        b->pos.x == posPrev.x && b->pos.y == posPrev.y && b->pos.z == posPrev.z);
            printf("      [reparentundo] C Ctrl+Z de un Ctrl+P: padre='%s' fila=%d (era %d) pos=(%g,%g,%g) "
                   "(era (%g,%g,%g); el keep-transform la habia reescrito=%s) %s\n",
                   b->Parent ? b->Parent->name.c_str() : "root", idxAfter, idxPrev,
                   b->pos.x, b->pos.y, b->pos.z, posPrev.x, posPrev.y, posPrev.z,
                   changePos ? "si" : "no", cOk ? "OK" : "<-- MAL");
            if (!cOk) ok = false;
            (void)a;
        }

        // ---------- D: N objetos emparentados de una vez = UN SOLO Ctrl+Z ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            Object* parent = NewMesh(MeshType(MeshType::cube), NULL, false); parent->SetNameObj("Papa");
            Object* h[3];
            for (int i = 0; i < 3; i++) { h[i] = NewMesh(MeshType(MeshType::cube), NULL, false);
                                          char n[16]; sprintf(n, "H%d", i); h[i]->SetNameObj(n); }
            UndoClear();
            DeselectAll();
            for (int i = 0; i < 3; i++) h[i]->Select();
            parent->Select(); ActiveObj = parent;
            ActionSetParent(0);                       // Ctrl+P sobre los 3
            bool all = (h[0]->Parent == parent && h[1]->Parent == parent && h[2]->Parent == parent);
            bool had = UndoHasSomething();
            UndoUndo();                           // UN solo Ctrl+Z devuelve los 3
            bool cameBack = (h[0]->Parent != parent && h[1]->Parent != parent && h[2]->Parent != parent);
            bool step = (had && !UndoHasSomething());
            printf("      [reparentundo] D 3 objetos con un Ctrl+P: emparentados=%s | 1 Ctrl+Z los devuelve=%s | "
                   "el historial queda vacio (fue UN paso)=%s %s\n",
                   all ? "si" : "NO", cameBack ? "si" : "NO", step ? "si" : "NO",
                   (all && cameBack && step) ? "OK" : "<-- MAL");
            if (!all || !cameBack || !step) ok = false;
        }

        // ---------- E: una mudanza que no mueve nada NO ensucia el historial ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            Object* x = NewMesh(MeshType(MeshType::cube), NULL, false); x->SetNameObj("Quieto");
            Object* y = NewMesh(MeshType(MeshType::cube), NULL, false); y->SetNameObj("Vecino");
            UndoClear();
            MoveNextTo(x, y, false);          // ya estaba justo antes de 'y': no se mueve
            bool clean = !UndoHasSomething();
            MoveNextTo(x, y, true);           // ahora SI cambia el orden
            bool hasStep = UndoHasSomething();
            UndoUndo();
            Object* cont = SceneCollection;
            int ix = -1, iy = -1;
            for (size_t i = 0; i < cont->Childrens.size(); i++) {
                if (cont->Childrens[i] == x) ix = (int)i;
                if (cont->Childrens[i] == y) iy = (int)i;
            }
            bool eOk = (clean && hasStep && ix >= 0 && iy >= 0 && ix < iy);
            printf("      [reparentundo] E reordenar: el no-op no deja paso=%s | el reorden si=%s | "
                   "el Ctrl+Z lo devuelve (fila %d antes que %d)=%s %s\n",
                   clean ? "si" : "NO", hasStep ? "si" : "NO", ix, iy,
                   (ix < iy) ? "si" : "NO", eOk ? "OK" : "<-- MAL");
            if (!eOk) ok = false;
        }

        // ---------- F: CINTURON Y TIRADORES (mudanza SIN paso de undo) ----------
        //  La puerta W3dNamesLoading (la de los loaders y la del modal "mover" del outliner)
        //  mueve SIN dejar historial, asi que el stack de redo sigue vivo: es exactamente el
        //  escenario que el guard del paso 0 de Detachar tiene que aguantar. Sin ese guard, el
        //  Ctrl+Y no saca la raiz de ningun lado, se declara su dueno igual y el Ctrl+Z siguiente
        //  la mete en una SEGUNDA lista de hijos (alias -> doble free).
        {
            RestartScene();
            InteractionMode     = ObjectMode; state = editNavigation; PlayAnimation = false;
            Object* destination = NewMesh(MeshType(MeshType::cube), NULL, false); destination->SetNameObj("Destino");
            Object* root        = NewMesh(MeshType(MeshType::cube), NULL, false); root->SetNameObj("Raiz");
            UndoClear();
            DtDelete(root);
            UndoUndo();                         // el DeleteUndo espera en el stack de REDO
            {   // mudanza sin paso de undo (la puerta de los loaders / del modal)
                bool prev = W3dNamesLoading; W3dNamesLoading = true;
                ReparentSimple(root, destination);
                W3dNamesLoading = prev;
            }
            bool hasRedo = UndoHasRedo();           // sigue habiendo redo: la ventana esta ABIERTA
            UndoRedo();                             // Ctrl+Y sobre un arbol movido
            Object* alias1 = DrAliasInScene();
            int nRoot1 = DlCountName("Raiz");    // se borro de verdad (0), sacandola de su padre REAL
            UndoUndo();                          // y vuelve, sin quedar en dos listas de hijos
            Object* alias2 = DrAliasInScene();
            int nRoot2 = DlCountName("Raiz");
            bool fOk = (hasRedo && alias1 == NULL && nRoot1 == 0 && alias2 == NULL && nRoot2 == 1);
            DlLook(); DlEvict(240);
            bool freed = DlFreed(root);
            if (DlInScene() <= 0 || freed) fOk = false;
            DlRelease();
            printf("      [reparentundo] F mudanza SIN paso de undo: redo vivo=%s | Ctrl+Y: 'Raiz'=%d "
                   "(esperado 0) aliaseado=%s | Ctrl+Z: 'Raiz'=%d (esperado 1) aliaseado=%s | "
                   "liberada estando viva=%s %s\n",
                   hasRedo ? "si" : "NO", nRoot1, alias1 ? "SI" : "no", nRoot2, alias2 ? "SI" : "no",
                   freed ? "SI" : "no", fOk ? "OK" : "<-- MAL");
            if (!fOk) ok = false;
        }

        if (!ok) { err = "reparentundo: reparentar no deja un paso de undo sano (el redo replaya sobre un arbol movido)"; return false; }
        printf("      [reparentundo] OK (A-F: mudar es un paso de undo y el redo nunca aliasea)\n");
        return true;
    }

    // ============================================================================
    //  uihuesped : EL CRUCE 3D <-> 2D NO PUEDE PERDER NADA EN SILENCIO (fallo B)
    //
    //  El proyecto se guarda en DOS archivos: el .w3d (la escena) y un .w3dui por escena UI
    //  (los elementos 2D, que ademas es lo que consume el runtime de los juegos). El .w3d
    //  cortaba la recursion al llegar a un elemento 2D (ChildVaInOtherFile) y el .w3dui
    //  escribe SOLO tipos 2D (lista blanca), asi que un objeto 3D emparentado bajo un widget
    //  -por Ctrl+P, por el drag&drop del outliner, por el modo mover o por la tarjeta Parent-
    //  no lo escribia NINGUNO de los dos: DESAPARECIA al guardar, sin un solo aviso.
    //
    //  Los dos sentidos se arreglan distinto, y el test los mide a los dos:
    //   A. 3D bajo 2D -> viaja en el .w3d (archivo maestro) con el campo "padre2d", y al
    //      abrir vuelve a colgar del elemento EXACTO. Se chequea el archivo Y el reabierto.
    //   B. 2D bajo 3D -> se BLOQUEA en el reparent con aviso: no hay archivo que lo pueda
    //      guardar y el .w3d lo devolvia convertido en un Empty (perdia tipo, tamano, anclas,
    //      paleta y su lugar en el layout). Se chequea que la mudanza no ocurre y que el
    //      elemento sigue siendo un elemento 2D despues de un round-trip.
    //   C. el .w3dui NO se lleva al huesped 3D (seria un objeto que el runtime no sabe crear).
    // ============================================================================
    if (cmd == "uihost") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);

        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UI* esc = new UI(NULL, Vector3(0,0,0)); esc->SetNameObj("Escena");
        Rect2D* panel = new Rect2D(esc);   panel->SetNameObj("Panel");
        Rect2D* icon  = new Rect2D(panel); icon->SetNameObj("Icono");
        Object* cube = NewMesh(MeshType(MeshType::cube), NULL, false); cube->SetNameObj("Cubo3D");
        ReparentSimple(cube, panel);       // objeto 3D bajo un ELEMENTO 2D
        bool hung = (cube->Parent == (Object*)panel);

        // ---------- A: viaja en el .w3d, con su padre 2D ----------
        const std::string f = W3dDebugFile("uihuesped.w3d");
        if (!SaveW3D(f)) { err = "uihost: fallo el guardado"; return false; }
        std::string js;
        if (!DtSceneJson(f, js)) { err = "uihost: no pude leer la escena del .w3d"; return false; }
            DtOnlyScene(js);
        std::vector<std::string> names, parents2d;
        DtValues(js, "name", names);
        DtValues(js, "parent2d", parents2d);
        int inFile = 0;
        for (size_t i = 0; i < names.size(); i++) if (names[i] == "Cubo3D") inFile++;
        bool hasParent2d = false;
        for (size_t i = 0; i < parents2d.size(); i++) if (parents2d[i] == "Panel") hasParent2d = true;
        bool aOk = (hung && inFile == 1 && hasParent2d);
        printf("      [uihuesped] A guardado: 'Cubo3D' en el .w3d=%d (esperado 1) con \"parent2d\":\"Panel\"=%s %s\n",
               inFile, hasParent2d ? "si" : "NO",
               aOk ? "OK" : "<-- MAL (el objeto 3D bajo un widget se pierde al guardar)");
        if (!aOk) ok = false;

        // ---------- C: el .w3dui NO se lo lleva (el runtime de la UI no crea objetos 3D) ----------
        {
            // v4: el .w3dui vive ADENTRO del .w3d, como entrada "scenes/<slug>.w3dui"
            std::string txt;
            std::vector<W3dZipEntry> zents;
            if (W3dZipRead(f, &zents))
                for (size_t i = 0; i < zents.size(); i++)
                    if (zents[i].name == esc->fileW3dui)
                        txt.assign(zents[i].data.begin(), zents[i].data.end());
            bool clean = !txt.empty() && txt.find("Cubo3D") == std::string::npos &&
                          txt.find("Panel") != std::string::npos;
            printf("      [uihuesped] C el .w3dui (%s) trae 'Panel' y NO trae 'Cubo3D': %s\n",
                   esc->fileW3dui.c_str(), clean ? "OK" : "<-- MAL");
            if (!clean) ok = false;
        }

        // ---------- A': al reabrir vuelve a colgar del elemento 2D exacto ----------
        OpenProjectNow(f);
        Object* cube2  = SceneCollection ? FindObjectByName(SceneCollection, "Cubo3D") : NULL;
        Object* panel2 = SceneCollection ? FindObjectByName(SceneCollection, "Panel")  : NULL;
        Object* icon2  = SceneCollection ? FindObjectByName(SceneCollection, "Icono")  : NULL;
        bool apOk = (cube2 && panel2 && cube2->Parent == panel2 &&
                     cube2->getType() == ObjectType::mesh && DrAliasInScene() == NULL);
        printf("      [uihuesped] A' reabierto: 'Cubo3D'=%s padre='%s' (esperado Panel) tipo=%d (esperado %d) %s\n",
               cube2 ? "is" : "NO ESTA",
               (cube2 && cube2->Parent) ? cube2->Parent->name.c_str() : "NULL",
               cube2 ? (int)cube2->getType() : -1, (int)ObjectType::mesh,
               apOk ? "OK" : "<-- MAL");
        if (!apOk) ok = false;

        // ---------- B: el sentido contrario se BLOQUEA (y sobrevive al round-trip) ----------
        if (!icon2 || !cube2) { err = "uihost: el reabierto no tiene los objetos del caso simetrico"; return false; }
        Object* parentIcon = icon2->Parent;
        ReparentSimple(icon2, cube2);                      // elemento 2D bajo un objeto 3D
        bool lock = (icon2->Parent == parentIcon);
        // y por el drag&drop del outliner (la otra puerta): mismo bloqueo
        ReparentKeepTransform(icon2, cube2);
        if (icon2->Parent != parentIcon) lock = false;
        const std::string f2 = W3dDebugFile("uihuesped2.w3d");
        if (!SaveW3D(f2)) { err = "uihost: fallo el segundo guardado"; return false; }
        OpenProjectNow(f2);
        Object* icon3 = SceneCollection ? FindObjectByName(SceneCollection, "Icono") : NULL;
        bool still2d = (icon3 && icon3->getType() == ObjectType::rect2d);
        bool bOk = (lock && still2d);
        printf("      [uihuesped] B elemento 2D bajo un objeto 3D: bloqueado=%s | despues del round-trip "
               "'Icono' sigue siendo un elemento 2D (tipo %d, esperado %d)=%s %s\n",
               lock ? "si" : "NO", icon3 ? (int)icon3->getType() : -1, (int)ObjectType::rect2d,
               still2d ? "si" : "NO", bOk ? "OK" : "<-- MAL");
        if (!bOk) ok = false;

        if (!ok) { err = "uihost: el cruce entre el mundo 3D y los elementos 2D pierde datos al guardar"; return false; }
        printf("      [uihuesped] OK (A/A'/B/C: nada se pierde en silencio al cruzar 3D <-> 2D)\n");
        return true;
    }

    // ============================================================================
    //  compjobs : EL EDITOR NUNCA LANZA UN BUILD CON PARALELISMO ILIMITADO
    //
    //  El boton "Compilar juego" armaba "cmake --build out -j" con el -j PELADO: ~75
    //  unidades de compilacion (40 .cpp del Core/UI + ~35 .c de lua) arrancando a la vez,
    //  a -std=c++17. En una maquina de 15 GB eso dispara el OOM killer y le cierra TODO al
    //  usuario. Android hacia lo mismo (ndk-build -j$(nproc)) y ademas por CADA ABI.
    //  Ahora TODO generador de comandos usa W3dCompileJobsFlag(), asi que alcanza con
    //  fijar aca el contrato: el flag SIEMPRE trae un numero, acotado.
    // ============================================================================
    if (cmd == "compjobs") {
        extern int W3dCompileJobs();
        extern std::string W3dCompileJobsFlag();
        const int j = W3dCompileJobs();
        const std::string flag = W3dCompileJobsFlag();
        int cores = 0;
#ifndef __EMSCRIPTEN__
        cores = (int)std::thread::hardware_concurrency();
#endif
        const int limit = (cores > 0) ? ((cores / 2 < 1) ? 1 : (cores / 2)) : 2;
        bool numOk = (j >= 1 && j <= 8 && j <= limit);
        // el flag tiene que ser "-j" + AL MENOS UN DIGITO (un "-j" pelado es el bug)
        bool flagOk = (flag.size() >= 3 && flag[0] == '-' && flag[1] == 'j');
        for (size_t i = 2; i < flag.size() && flagOk; i++)
            if (flag[i] < '0' || flag[i] > '9') flagOk = false;
        if (flagOk && atoi(flag.c_str() + 2) != j) flagOk = false;
        printf("      [compjobs] nucleos=%d jobs=%d (max %d, tope duro 8) flag='%s' %s\n",
               cores, j, limit, flag.c_str(), (numOk && flagOk) ? "OK" : "<-- MAL");
        if (!numOk || !flagOk) { err = "compjobs: el editor lanzaria un build con paralelismo sin acotar"; return false; }
        return true;
    }

    // ---- dockprog: barra de progreso en el ICONO del dock (com.canonical.Unity.LauncherEntry).
    // Lo que se prueba es lo que NO se puede mirar a ojo: 1) sin la libreria de D-Bus todo es
    // no-op silencioso y el editor sigue vivo; 2) la barra se APAGA en el camino de error (una
    // operacion que arranca y sale por un return de fallo no puede dejar el icono a medias);
    // 3) apagar sin haber prendido no rompe. En el harness no hay dock: se mira la maquina de
    // estados, que es logica y no depende de que el bus conteste.
    if (cmd == "dockprog") {
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        bool ok = true;
        // 1) SIN LIBRERIA: apuntamos el dlopen a una libreria que no existe ANTES del primer
        // uso (la carga es diferida, asi que esto la desarma de verdad).
        setenv("W3D_DOCK_LIB", "libw3d-no-existe-a-proposito.so.0", 1);
        W3dDockProgressEnd();                       // apagar sin haber prendido: no-op, no crashea
        bool noTurnOn = !W3dDockProgressOn();
        W3dDockProgress(0.50f);               // pide barra: la libreria no esta -> no se emite nada
        bool noDisp = !W3dDockAvailable();    // no-op silencioso
        bool turnedOn = W3dDockProgressOn();  // pero el estado LOGICO si cambia
        W3dDockProgressEnd();
        bool turnedOff = !W3dDockProgressOn();
        printf("      [dockprog] sin libreria: disponible=%d (esperado 0) apagar-sin-prender=%s prender=%s apagar=%s\n",
               W3dDockAvailable() ? 1 : 0, noTurnOn ? "OK" : "MAL", turnedOn ? "OK" : "MAL", turnedOff ? "OK" : "MAL");
        if (!noTurnOn || !noDisp || !turnedOn || !turnedOff) ok = false;

        // 2) CAMINO DE ERROR: ProgressStart + ProgressEnd es lo que hace un importador que
        // se va por un return false. La barra del icono tiene que quedar APAGADA.
        W3dDockProgress(0.30f);
        ProgressEnd();                              // <- lo que llaman los caminos de error
        bool errTurnsOff = !W3dDockProgressOn();
        // 3) RED DE SEGURIDAD del loop (main.cpp): sin operacion en curso, apagar igual.
        W3dDockProgress(0.77f);
        if (!ProgressActive()) W3dDockProgressEnd();
        bool netTurnsOff = !W3dDockProgressOn();
        printf("      [dockprog] error->ProgresoFin apaga=%s | red de seguridad del loop apaga=%s\n",
               errTurnsOff ? "OK" : "MAL", netTurnsOff ? "OK" : "MAL");
        if (!errTurnsOff || !netTurnsOff) ok = false;

        unsetenv("W3D_DOCK_LIB");
        if (!ok) { err = "dockprog: la barra del dock puede quedar prendida o rompe sin la libreria"; return false; }
#else
        // fuera del Linux de escritorio la API ni existe (son inline vacias): lo unico que se
        // comprueba es justamente eso, que se pueda llamar y no haga nada.
        W3dDockProgress(0.5f); W3dDockProgressEnd();
        if (W3dDockProgressOn() || W3dDockAvailable()) { err = "dockprog: fuera de Linux tiene que ser no-op"; return false; }
        printf("      [dockprog] plataforma sin dock: no-op OK\n");
#endif
        return true;
    }

    if (cmd == "delredo") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        Object* c = NewMesh(MeshType(MeshType::cube), NULL, false);
        const std::string name = c->name;
        DeselectAll(); c->Select(); ActiveObj = c; ObjSelects.clear(); ObjSelects.push_back(c);

        Remove(false);          // borrado real: detacha + deja ActiveObj/ObjSelects limpios
        UndoUndo();             // vuelve a la escena
        bool returned = (ActiveObj == c);
        UndoRedo();            // REDO: se va otra vez, y el comando pasa a ser su dueno

        bool actSane = (ActiveObj == NULL);
        bool selSane = true;
        for (size_t i = 0; i < ObjSelects.size(); i++) if (ObjSelects[i] == c) selSane = false;
        printf("      [delredo] tras el redo: ObjActivo=%s ObjSelects=%d (el borrado sigue detachado) %s\n",
               ActiveObj ? "<colgado>" : "NULL", (int)ObjSelects.size(),
               (actSane && selSane) ? "OK" : "<-- MAL (apunta a un objeto detachado)");
        if (!returned || !actSane || !selSane) ok = false;

        // 110 pasos nuevos: el 100 evicta el DeleteUndo del fondo del stack y su
        // destructor hace delete del cubo detachado.
        for (int k = 0; k < 110; k++) UndoCaptureSelection();

        // LECTURA de los globales. Con el bug esto es el use-after-free (SEGV / ASAN).
        std::string act = ActiveObj ? ActiveObj->name : std::string("(ninguno)");
        size_t sum = 0;
        for (size_t i = 0; i < ObjSelects.size(); i++) if (ObjSelects[i]) sum += ObjSelects[i]->name.size();
        printf("      [delredo] tras evictar el paso (%s liberado): ObjActivo='%s' sel=%d/%d chars %s\n",
               name.c_str(), act.c_str(), (int)ObjSelects.size(), (int)sum, ok ? "OK" : "MAL");

        if (!ok) { err = "delredo: el redo del borrado deja ObjActivo/ObjSelects colgados"; return false; }
        return true;
    }

    // ============================================================================
    //  delarbol : EL OBJETO BORRADO VUELVE SOLO, 100 ACCIONES DESPUES
    //
    //  El comando de borrado se lleva RAICES (DelEntry) y adentro de cada raiz viaja TODO
    //  el subarbol: los descendientes que TAMBIEN estaban seleccionados (CollectDelete
    //  corta la recursion en el primer nodo borrable), los elementos 2D de un UI y todo el
    //  contenido de una coleccion borrada con 'delete col'. Su destructor hacia "delete
    //  raiz" y nada mas, y ~Object NO borra a sus hijos: LOS PROMUEVE al padre. Con la
    //  raiz detachada eso daba dos desastres, los dos mudos y los dos disparados por el
    //  desalojo del historial (MAXU=100), o sea 100 acciones DESPUES del borrado:
    //    A) con Parent VIVO los nietos se promueven a la escena viva -> el objeto borrado
    //       RESUCITA, sin ningun paso de undo que lo explique y sin su animacion ni sus
    //       vinculos (el destructor descarta las curvas y Detachar ya puso las refs en NULL);
    //    B) con Parent == NULL -no es raro: TODO objeto de primer nivel nace asi, ver
    //       Object::Object- no hay a quien promover y el subarbol queda inalcanzable: FUGA.
    //  Las tres fases son los repros de usuario, en el mismo orden:
    //    A = "add cube / parent / selectall / delete" + 120 acciones (el hijo vuelve solo)
    //    B = "selectall / delete col" + 120 acciones (la coleccion no vuelve, su contenido si)
    //    C = raiz UI de primer nivel (Parent NULL): el subarbol tiene que LIBERARSE
    // ============================================================================
    if (cmd == "deltree") {
        bool ok = true;
        extern void RestartScene();

        // ---------- A: padre VIVO -> resurreccion silenciosa ----------
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        Object* trunk  = NewMesh(MeshType(MeshType::cube), NULL, false); trunk->SetNameObj("Tronco");
        Object* branch = NewMesh(MeshType(MeshType::cube), NULL, false); branch->SetNameObj("Rama");
        Object* leaf   = NewMesh(MeshType(MeshType::cube), NULL, false); leaf->SetNameObj("Hoja");
        ReparentSimple(branch, trunk);
        ReparentSimple(leaf, branch);
        UndoClear();                         // el historial arranca aca (armar la escena no es el test)
        // los DOS seleccionados: 'Rama' es la raiz del borrado y 'Hoja' viaja ADENTRO de su
        // subarbol (CollectDelete no baja: nunca es raiz propia)
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        branch->Select(); leaf->Select(); ActiveObj = branch;
        Remove(false);
        const bool trunkEmpty = trunk->Childrens.empty();
        DlLook();
        DlEvict(110);                        // el desalojo llama al destructor del comando
        const bool stillEmpty = trunk->Childrens.empty();
        const bool freed      = DlFreed(branch) && DlFreed(leaf);
        printf("      [delarbol] A borrado padre+hijo: Tronco sin hijos=%d; tras desalojar el paso: sin hijos=%d "
               "(Hoja resucitada=%d) liberados rama+hoja=%d %s\n",
               trunkEmpty?1:0, stillEmpty?1:0, DlCountName("Hoja"), freed?1:0,
               (trunkEmpty && stillEmpty && freed) ? "OK" : "<-- MAL (el borrado vuelve solo a la escena)");
        if (!trunkEmpty || !stillEmpty || !freed) ok = false;
        DlRelease();

        // ---------- B: 'delete col' -> el contenido entero viaja adentro de la coleccion ----------
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        Collection* col = new Collection(SceneCollection); col->SetNameObj("Bolsa");
        Object* c1 = NewMesh(MeshType(MeshType::cube), NULL, false);  c1->SetNameObj("Uno");
        Object* c2 = NewMesh(MeshType(MeshType::cube), NULL, false);  c2->SetNameObj("Dos");
        ReparentSimple(c1, col); ReparentSimple(c2, col);
        UndoClear();
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        col->Select(); c1->Select(); c2->Select(); ActiveObj = col;
        Remove(true);                        // 'delete col': la coleccion es la raiz
        const int afterDelete = DlInScene();
        DlLook();
        DlEvict(110);
        const int afterEviction = DlInScene();
        const bool freedB = DlFreed(col) && DlFreed(c1) && DlFreed(c2);
        printf("      [delarbol] B 'delete col': objetos en escena tras borrar=%d, tras desalojar el paso=%d "
               "(esperado 0 y 0) liberados los 3=%d %s\n",
               afterDelete, afterEviction, freedB?1:0,
               (afterDelete==0 && afterEviction==0 && freedB) ? "OK" : "<-- MAL (el borrado de la coleccion se deshace solo)");
        if (afterDelete != 0 || afterEviction != 0 || !freedB) ok = false;
        DlRelease();

        // ---------- C: raiz de primer nivel (Parent == NULL) -> el subarbol tiene que liberarse ----------
        // Un objeto de primer nivel NO se pone de Parent (Object::Object solo mete el puntero
        // en SceneCollection->Childrens), asi que ~Object no tiene a quien promover: sin borrar
        // el subarbol a mano, los hijos quedan inalcanzables para siempre. Se usa una raiz UI
        // porque ademas es el caso donde el subarbol viaja ENTERO a proposito (Detachar se
        // saltea el reparentado: los elementos 2D son PARTE de la interfaz).
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        UI* screen  = new UI(NULL, Vector3(0,0,0)); screen->SetNameObj("Pantalla");
        Object* wid = new Empty(screen, Vector3(0,0,0)); wid->SetNameObj("Widget");
        Object* sub = new Empty(wid, Vector3(0,0,0));      sub->SetNameObj("SubWidget");
        UndoClear();
        const bool isRootLoose = (screen->Parent == NULL);   // la premisa del caso B
        DtDelete(screen);
        DlLook();
        DlEvict(110);
        const bool freedC = DlFreed(screen) && DlFreed(wid) && DlFreed(sub);
        const int remain = DlInScene();
        printf("      [delarbol] C raiz de primer nivel (Parent NULL=%d): liberados los 3=%d objetos en escena=%d %s\n",
               isRootLoose?1:0, freedC?1:0, remain,
               (isRootLoose && freedC && remain==0) ? "OK" : "<-- MAL (el subarbol queda inalcanzable: fuga)");
        if (!isRootLoose || !freedC || remain != 0) ok = false;
        DlRelease();

        // ---------- D: CERRAR EL PROYECTO (RestartScene) tiene el MISMO agujero ----------
        // Vacia la escena borrando "el ultimo hijo del tope" en un while, confiando en que
        // ~Object PROMUEVE los nietos a SceneCollection y la vuelta siguiente los agarra. Eso
        // no pasa cuando el hijo del tope tiene Parent == NULL, que es como nace TODO objeto
        // de primer nivel: sus hijos quedan con Parent NULL y fuera de la lista de todos ->
        // el subarbol entero se fuga en cada "abrir otro proyecto".
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        Object* ceiling = NewMesh(MeshType(MeshType::cube), NULL, false); ceiling->SetNameObj("Techo");
        Object* floor   = NewMesh(MeshType(MeshType::cube), NULL, false); floor->SetNameObj("Piso");
        ReparentSimple(floor, ceiling);
        UndoClear();
        const bool ceilingLoose = (ceiling->Parent == NULL);
        DlLook();
        RestartScene();                     // = abrir otro proyecto
        const bool freedD = DlFreed(ceiling) && DlFreed(floor);
        printf("      [delarbol] D cerrar el proyecto (padre de primer nivel, Parent NULL=%d): liberados padre+hijo=%d %s\n",
               ceilingLoose?1:0, freedD?1:0,
               (ceilingLoose && freedD) ? "OK" : "<-- MAL (el subarbol se fuga al abrir otro proyecto)");
        if (!ceilingLoose || !freedD) ok = false;
        DlRelease();

        if (!ok) { err = "deltree: el comando de borrado libera solo las raices (el subarbol resucita o se fuga)"; return false; }
        printf("      [delarbol] OK (el comando libera el SUBARBOL entero, con padre vivo y con padre NULL)\n");
        return true;
    }

    // ============================================================================
    //  delarbolw3d : LA RESURRECCION SE PERSISTE EN EL .w3d COMO NOMBRES REPETIDOS
    //
    //  Mientras el subarbol esta detachado sus nombres quedan LIBRES, asi que los objetos
    //  nuevos los toman (es lo correcto: el undo del borrado re-uniquifica al volver). Pero
    //  si el que vuelve no vuelve por el undo sino por la promocion de ~Object, nadie
    //  re-uniquifica nada: la escena queda con DOS objetos del mismo nombre y eso se GUARDA.
    //  A partir de ahi TODO lo que resuelve por nombre (FindObjectByName, object("...") de
    //  lua, targetName, RailName, hueso<->vertex group) cae en el primero en pre-orden, y el
    //  archivo ya esta roto en disco. Repro: el de 'deltree' fase A + dos objetos nuevos
    //  ANTES de los desalojos + guardar.
    // ============================================================================
    if (cmd == "deltreew3d") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        // el que SOBREVIVE al borrado es una COLECCION: es la forma del caso de regresion
        // ("add cube / parent / delete" en la escena default, donde el cubo cuelga de
        // 'Coleccion') y ademas el guardado escribe los hijos de una coleccion, asi que la
        // resurreccion se ve EN EL ARCHIVO y no solo en memoria.
        Collection* nest = new Collection(SceneCollection); nest->SetNameObj("Nido");
        Object* branch = NewMesh(MeshType(MeshType::cube), NULL, false); branch->SetNameObj("Rama");
        Object* leaf   = NewMesh(MeshType(MeshType::cube), NULL, false); leaf->SetNameObj("Hoja");
        ReparentSimple(branch, nest);
        ReparentSimple(leaf, branch);
        UndoClear();
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        branch->Select(); leaf->Select(); ActiveObj = branch;
        Remove(false);
        // los nombres quedaron libres: dos objetos nuevos se los llevan (camino normal)
        Object* n1 = NewMesh(MeshType(MeshType::cube), NULL, false); n1->SetNameObj("Rama");
        Object* n2 = NewMesh(MeshType(MeshType::cube), NULL, false); n2->SetNameObj("Hoja");
        const bool took = (n1->name == "Rama" && n2->name == "Hoja");
        DlEvict(110);                        // aca resucitaba 'Hoja' encima del nombre ya tomado
        const int liveBranch = DlCountName("Rama"), liveLeaf = DlCountName("Hoja");
        const int live = DlInScene();

        const std::string f = W3dDebugFile("delarbolw3d.w3d");
        if (!SaveW3D(f)) { err = "deltreew3d: fallo el guardado"; return false; }
        std::string js;
        if (!DtSceneJson(f, js)) { err = "deltreew3d: no pude leer la escena del .w3d"; return false; }
            DtOnlyScene(js);
        std::vector<std::string> names; DtValues(js, "name", names);
        int inFileBranch = 0, inFileLeaf = 0;
        std::string repeated;
        for (size_t i = 0; i < names.size(); i++) {
            if (names[i] == "Rama") inFileBranch++;
            if (names[i] == "Hoja") inFileLeaf++;
            for (size_t k = i + 1; k < names.size(); k++)
                if (names[k] == names[i] && repeated.empty()) repeated = names[i];
        }
        // el archivo tiene que tener EXACTAMENTE los objetos de la escena y ni un nombre
        // repetido (el objeto que resucita no siempre llega al JSON -depende de si su padre
        // escribe hijos-, y ahi la corrupcion es al reves: se pierde en silencio al guardar)
        const bool sane = (took && liveBranch == 1 && liveLeaf == 1 &&
                           inFileBranch == 1 && inFileLeaf == 1 &&
                           repeated.empty() && (int)names.size() == live);
        printf("      [delarbolw3d] nombres nuevos tomados=%d | escena viva: objetos=%d Rama=%d Hoja=%d | "
               "guardado: objetos=%d Rama=%d Hoja=%d repetido='%s' %s\n",
               took?1:0, live, liveBranch, liveLeaf,
               (int)names.size(), inFileBranch, inFileLeaf, repeated.c_str(),
               sane ? "OK" : "<-- MAL (el archivo queda con nombres repetidos: los vinculos por nombre caen en el equivocado)");
        if (!sane) ok = false;

        if (!ok) { err = "deltreew3d: el .w3d guardado tiene dos objetos con el mismo nombre"; return false; }
        printf("      [delarbolw3d] OK (nada resucita: el archivo respeta la regla de nombres unicos)\n");
        return true;
    }

    // ============================================================================
    //  delcompuesto : UN COMANDO CONTENEDOR TIENE QUE REENVIAR **TODOS** LOS VIRTUALES
    //
    //  Los comandos "N adentro de uno" (CompositeUndo -el de UndoMergeLast-,
    //  MultiRenameUndo, JoinUndo, ApplyUndo, Bone2DRenameUndo) reenviaban Aplicar y
    //  RemapList pero NO UnlinkDetached, que es el aviso de "este objeto se esta
    //  LIBERANDO". O sea que meter adentro de un compuesto un comando que es DUENO de
    //  memoria (DeleteUndo, ModStackUndo) lo dejaba sin el aviso: puntero muerto adentro
    //  del contenedor, y con la direccion reciclada la referencia cae sobre OTRO objeto en
    //  silencio. Y no es hipotetico: el Apply Modifier arma su paso con UndoMergeLast
    //  y adentro va un ModStackUndo.
    //
    //  El escenario se ARMA A MANO (se le vuelve a poner el target al objeto DETACHADO): con
    //  el desalojo FIFO de hoy es dificil que un referenciador detachado sobreviva a su
    //  target, pero eso es una propiedad del ORDEN DE DESALOJO de hoy y no del diseno -es
    //  textual el comentario de UndoUnlinkDetached-. Lo que el test fija es la
    //  PROPIEDAD: el aviso entra al contenedor. Solo se comparan punteros (no se
    //  desreferencia nada), asi que corre igual con el bug puesto.
    // ============================================================================
    if (cmd == "delcomposite") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); base->SetNameObj("Blanco");
        Instance* copy = new Instance(NULL, base); copy->SetNameObj("Copia");
        copy->SetTarget("Blanco"); copy->ReloadTarget(copy);
        if (copy->target != base) { err = "delcomposite: la instancia no quedo ligada"; return false; }

        DtDelete(base);       // comando 1 (el mas VIEJO): es el dueno de 'Blanco'
        DtDelete(copy);       // comando 2: 'Copia' se va detachada
        copy->target = base;  // el estado que el gancho tiene que limpiar (ver el bloque de arriba)
        UndoCaptureSelection();
        UndoMergeLast(2);  // comando 2 + la seleccion = UN paso COMPUESTO (como el Apply Modifier)

        // 99 pasos mas -> 101 comandos: el desalojo se lleva SOLO al del frente (el dueno de
        // 'Blanco') y lo libera. El compuesto sigue en el stack y tiene que recibir el aviso.
        DlLook();
        DlEvict(99);
        const bool freedBase = DlFreed(base);
        const bool released  = (copy->target == NULL);
        printf("      [delcompuesto] 'Blanco' liberado=%d -> el DeleteUndo de adentro del compuesto suelta el puntero: %s %s\n",
               freedBase?1:0, released ? "si" : "NO (colgado)",
               (freedBase && released) ? "OK" : "<-- MAL (el contenedor no reenvia DesvincularDetachados)");
        if (!freedBase || !released) ok = false;
        DlRelease();

        if (!ok) { err = "delcomposite: el comando compuesto no reenvia el aviso de liberacion a sus partes"; return false; }
        printf("      [delcompuesto] OK (el aviso entra al contenedor y llega a sus partes)\n");
        return true;
    }

    handled = false;
    return false;
}
