#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "test/W3dScript.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropList.h"
#include "ViewPorts/Properties.h"
#include "io/SaveW3D.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include "objects/Gamepad.h"
#include "WhiskUI/objects/Text2D.h"
#include "objects/Collection.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "ConstraintPanel.h"
#include "ConstraintChecks.h"

bool ScriptConstraintToolsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  HERRAMIENTAS COMPARTIDAS de la familia "leer en efectiva y escribir en base"
    //  (conssnap / constransf / conscam / consperf). Las cuatro necesitan lo mismo:
    //  colgar un Copy Location al 100%, y colgar un objeto de otro sin dejarlo en dos
    //  listas de hijos a la vez (ver el comentario largo de conshijo).
    // ============================================================================
    struct W3dConstraintEsc {
        // Copy Location al 100% en los 3 ejes desde 'fuente' (o desde la VISTA si fuente==NULL).
        static W3dConstraint* CopyLoc(Object* owner, Object* source) {
            W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
            c->axisX = c->axisY = c->axisZ = true;
            c->influence = 100.0f;   // se edita y se guarda en 0..100 (Weight() la baja a 0..1)
            if (source) { c->sourceObj = source; c->sourceName = source->name; }
            else        { c->sourceType = W3dConstraintSource::View; }
            owner->constraints.push_back(c);
            return c;
        }
        // cuelga 'h' de 'p'. Un top-level nace con Parent NULL pero YA esta en
        // SceneCollection->Childrens, asi que hay que sacarlo de ahi o queda en dos listas y el
        // proximo RestartScene lo libera dos veces (se cae el test SIGUIENTE, no este).
        static void Hang(Object* h, Object* p) {
            Object* previous = h->Parent ? h->Parent : SceneCollection;
            if (previous) {
                std::vector<Object*>& hs = previous->Childrens;
                for (size_t i = 0; i < hs.size(); i++) if (hs[i] == h) { hs.erase(hs.begin() + i); break; }
            }
            h->Parent = p; p->Childrens.push_back(h);
        }
        static bool PosEqual(const Vector3& a, const Vector3& b) {   // EXACTA: no hay cuenta que ensucie
            return (a.x == b.x && a.y == b.y && a.z == b.z);
        }
        static void Sel(Object* o) { o->select = true; ObjSelects.push_back(o); }
        // el objeto de la escena que se llama asi (NULL si no esta). Los tests de guardado lo
        // necesitan DESPUES de reabrir, cuando los punteros de antes ya no valen para nada.
        static Object* Find(const std::string& n) {
            std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
            while (!stack.empty()) {
                Object* o = stack.back(); stack.pop_back();
                if (o != SceneCollection && o->name == n) return o;
                for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]);
            }
            return NULL;
        }
    };

    // ============================================================================
    //  conssnap : EL SNAP LEE LA BASE, PORQUE ESCRIBE LA BASE.
    //
    //  Las tres entradas del menu Snap (to Grid / to Cursor / to Active) terminan todas en
    //  SetInGlobal, que baja una posicion de MUNDO a 'pos' por la cadena BASE del padre.
    //  Medir de donde SALE con la posicion EFECTIVA y escribir por la BASE no es una
    //  inconsistencia teorica: le mete al .w3d el salto que el constraint estaba haciendo AL
    //  VUELO, y ademas rompe la unica propiedad que el snap tiene que cumplir siempre, que es
    //  que "poner el objeto donde ya esta" sea la IDENTIDAD.
    //  Los tres casos de abajo son numeros reales, no simbolicos: si alguien vuelve a poner un
    //  GetGlobalPosition() en cualquiera de los tres caminos, los tres dan el numero de la
    //  FUENTE en vez del numero del objeto y se ve de una.
    // ============================================================================
    if (cmd == "conssnap") {
        bool ok = true;
        extern void RestartScene();

        // --- A: SNAP TO GRID. Cubo en 0.3 con Copy Location a una fuente en 10.4.
        //     La grilla tiene que redondear SU 0.3 (-> 0), no el 10.4 que le presta la fuente.
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente"); source->pos = Vector3(10.4f, 0.0f, 0.0f);
            Mesh* cube = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            cube->SetNameObj("Cubo");     cube->pos = Vector3(0.3f, 0.0f, 0.0f);
            W3dConstraintEsc::CopyLoc(cube, source);
            // sin esto el test no probaria nada: el constraint TIENE que estar corriendo el objeto
            const Vector3 ef = cube->GetGlobalPosition();
            const bool shifted = (ef.x == 10.4f);
            DeselectAll(); W3dConstraintEsc::Sel(cube); ActiveObj = cube;
            SnapSelectionToGrid();
            const bool good = W3dConstraintEsc::PosEqual(cube->pos, Vector3(0.0f, 0.0f, 0.0f));
            printf("      [conssnap] A to grid: el cubo se DIBUJA en x=%.3f | pos=(%.3f,%.3f,%.3f) esperado (0,0,0) %s\n",
                   ef.x, cube->pos.x, cube->pos.y, cube->pos.z,
                   (good && shifted) ? "OK" : "<-- MAL (la grilla redondeo la posicion de la fuente)");
            if (!good || !shifted) ok = false;
        }

        // --- B: SNAP SELECTION TO CURSOR conservando offsets. El activo (sin constraint) esta en
        //     el origen y el cursor en x=5, o sea que TODA la seleccion se corre +5. El
        //     acompaniante esta en 2 y su Copy Location lo dibuja en 10: tiene que terminar en 7.
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente"); source->pos = Vector3(10.0f, 0.0f, 0.0f);
            Mesh* act = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            act->SetNameObj("Activo");    act->pos = Vector3(0.0f, 0.0f, 0.0f);
            Mesh* acomp = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            acomp->SetNameObj("Acompania"); acomp->pos = Vector3(2.0f, 0.0f, 0.0f);
            W3dConstraintEsc::CopyLoc(acomp, source);
            const bool shifted = (acomp->GetGlobalPosition().x == 10.0f);
            cursor3D.pos = Vector3(5.0f, 0.0f, 0.0f);
            DeselectAll(); W3dConstraintEsc::Sel(act); W3dConstraintEsc::Sel(acomp); ActiveObj = act;
            SnapSelectionToCursor(true);
            const bool good = W3dConstraintEsc::PosEqual(act->pos,   Vector3(5.0f, 0.0f, 0.0f)) &&
                              W3dConstraintEsc::PosEqual(acomp->pos, Vector3(7.0f, 0.0f, 0.0f));
            printf("      [conssnap] B to cursor (+5): activo x=%.3f (esperado 5) acompaniante x=%.3f (esperado 7) %s\n",
                   act->pos.x, acomp->pos.x,
                   (good && shifted) ? "OK" : "<-- MAL (el offset se midio sobre la posicion prestada)");
            if (!good || !shifted) ok = false;
        }

        // --- C: SNAP SELECTION TO ACTIVE. El activo esta en 1 y su Copy Location lo dibuja en 20:
        //     el otro tiene que ir al 1 -que es lo que el activo ES en el archivo- y no al 20.
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente"); source->pos = Vector3(20.0f, 0.0f, 0.0f);
            Mesh* act = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            act->SetNameObj("Activo");    act->pos = Vector3(1.0f, 0.0f, 0.0f);
            W3dConstraintEsc::CopyLoc(act, source);
            Mesh* other = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            other->SetNameObj("Otro");     other->pos = Vector3(-4.0f, 0.0f, 0.0f);
            const bool shifted = (act->GetGlobalPosition().x == 20.0f);
            DeselectAll(); W3dConstraintEsc::Sel(act); W3dConstraintEsc::Sel(other); ActiveObj = act;
            SnapSelectionToActive();
            const bool good = W3dConstraintEsc::PosEqual(other->pos, Vector3(1.0f, 0.0f, 0.0f));
            printf("      [conssnap] C to active: el otro quedo en x=%.3f (esperado 1, el activo se dibuja en 20) %s\n",
                   other->pos.x, (good && shifted) ? "OK" : "<-- MAL (se copio la posicion prestada)");
            if (!good || !shifted) ok = false;
        }

        // --- D: LA IDENTIDAD del cursor 3D. "Cursor to Selected" seguido de "Selection to
        //     Cursor" tiene que dejar la escena EXACTAMENTE como estaba, y esa es la razon por
        //     la que el cursor tambien se mide en BASE (ver el bloque de SnapCursorToSelected).
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente"); source->pos = Vector3(-7.0f, 3.0f, 11.0f);
            Mesh* cube = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            cube->SetNameObj("Cubo");     cube->pos = Vector3(1.5f, -2.25f, 0.75f);
            W3dConstraintEsc::CopyLoc(cube, source);
            const Vector3 before = cube->pos;
            DeselectAll(); W3dConstraintEsc::Sel(cube); ActiveObj = cube;
            SnapCursorToSelected();
            SnapSelectionToCursor(false);
            const bool good = W3dConstraintEsc::PosEqual(cube->pos, before);
            printf("      [conssnap] D ida y vuelta por el cursor: (%.3f,%.3f,%.3f) -> (%.3f,%.3f,%.3f) %s\n",
                   before.x, before.y, before.z, cube->pos.x, cube->pos.y, cube->pos.z,
                   good ? "OK" : "<-- MAL (el par cursor/snap dejo de ser la identidad)");
            if (!good) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "conssnap: el snap mide la posicion efectiva y escribe la base"; return false; }
        printf("      [conssnap] OK (los tres snaps y el cursor 3D miden la transform base)\n");
        return true;
    }

    // ============================================================================
    //  constransf : R Y S NO HORNEAN EL CONSTRAINT.
    //
    //  El pipeline de rotar/scale en Object Mode es: saveState() fotografia la posicion
    //  de MUNDO de cada seleccionado (SaveState::worldPos), SetTransformPivotPoint calcula el
    //  pivote, y despues de cada paso ApplyPivotToTransform los vuelve a poner en
    //  pivote + (worldPos - pivote) girado, bajandolo a 'pos' con SetInGlobal (BASE).
    //  Con UN solo objeto seleccionado y el pivote por defecto (Median), worldPos ES el pivote:
    //  la resta da cero y "rotar" no puede mover el origen NI UN FLOAT. Esa es la propiedad que
    //  fija este test, y es exactamente la que se rompia: midiendo las dos puntas en EFECTIVA y
    //  escribiendo por la BASE, apretar R y mover un pixel le reescribia al cubo su 'pos' con la
    //  posicion de la fuente del constraint. Un pixel de mouse = el objeto se muda al .w3d.
    // ============================================================================
    if (cmd == "constransf") {
        bool ok = true;
        extern void RestartScene();
        extern int g_transformPivot;

        // arranca un transform de objetos igual que la tecla R/S (saveState + estado), aplica
        // 'q'/'k' a mano -que es lo unico que hacen BeginRotate/BeginScale- y corre el pivote.
        struct Xf {
            static void Rotate(Object* o, float degrees) {
                if (!saveState()) return;
                state = rotation;
                o->SetRot(Quaternion::FromAxisAngle(Vector3(0, 1, 0), degrees) * o->Rot());
                ApplyPivotToTransform();
                UndoTransformCancel(); state = editNavigation; objectState.clear();
            }
            static void Scale(Object* o, float k) {
                if (!saveState()) return;
                state = EditScale;
                o->scale = o->scale * k;
                ApplyPivotToTransform();
                UndoTransformCancel(); state = editNavigation; objectState.clear();
            }
        };

        // --- A: cubo TOP-LEVEL con Copy Location al 100%: R y S no le tocan la pos ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            g_transformPivot = PivotMedian;   // el default, y el que reportaba el bug
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente"); source->pos = Vector3(10.4f, 2.5f, -3.0f);
            Mesh* cube = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            cube->SetNameObj("Cubo");     cube->pos = Vector3(0.3f, 0.0f, 0.0f);
            W3dConstraintEsc::CopyLoc(cube, source);
            const bool shifted = (cube->GetGlobalPosition().x == 10.4f);
            DeselectAll(); W3dConstraintEsc::Sel(cube); ActiveObj = cube;

            const Vector3 p0 = cube->pos;
            const Quaternion r0 = cube->Rot();
            Xf::Rotate(cube, 3.0f);
            const bool posStill = W3dConstraintEsc::PosEqual(cube->pos, p0);
            // ...y el transform SI hizo algo (si no rotara nada el test seria vacio)
            const bool turn = !(cube->Rot().x == r0.x && cube->Rot().y == r0.y &&
                                cube->Rot().z == r0.z && cube->Rot().w == r0.w);
            printf("      [constransf] A rotar: pos (%.4f,%.4f,%.4f) -> (%.4f,%.4f,%.4f) | giro=%s %s\n",
                   p0.x, p0.y, p0.z, cube->pos.x, cube->pos.y, cube->pos.z, turn ? "si" : "NO",
                   (posStill && turn && shifted) ? "OK" : "<-- MAL (R le hornea la fuente en pos)");
            if (!posStill || !turn || !shifted) ok = false;

            const Vector3 s0 = cube->scale;
            Xf::Scale(cube, 2.0f);
            const bool posStill2 = W3dConstraintEsc::PosEqual(cube->pos, p0);
            const bool scaled = (cube->scale.x == s0.x * 2.0f);
            printf("      [constransf] A escalar: pos (%.4f,%.4f,%.4f) | escalo=%s %s\n",
                   cube->pos.x, cube->pos.y, cube->pos.z, scaled ? "si" : "NO",
                   (posStill2 && scaled) ? "OK" : "<-- MAL (S le hornea la fuente en pos)");
            if (!posStill2 || !scaled) ok = false;
        }

        // --- B: HIJO de un padre con BILLBOARD. Aca la fuente del horneado no es un constraint
        //     propio sino el de un ANCESTRO, o sea que la cadena entera tiene que medirse cruda.
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            g_transformPivot = PivotMedian;
            Mesh* parent = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            parent->SetNameObj("Cartel");  parent->pos = Vector3(0.0f, 0.0f, 0.0f);
            Mesh* child = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            child->SetNameObj("Colgante"); child->pos = Vector3(0.0f, 0.0f, 2.0f);
            W3dConstraintEsc::Hang(child, parent);
            W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
            bb->bbYaw = true; bb->bbPitch = false;
            parent->constraints.push_back(bb);
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 90.0f, 0.0f);   // el billboard gira 90+180
            // el hijo tiene que estar DIBUJANDOSE lejos de su posicion cruda, si no el test es vacio
            const Vector3 ef = child->GetGlobalPosition(), ba = child->GetGlobalPositionBase();
            const bool shifted = ((ef - ba).Length() > 1.0f);

            DeselectAll(); W3dConstraintEsc::Sel(child); ActiveObj = child;
            const Vector3 p0 = child->pos;
            Xf::Rotate(child, 3.0f);
            const bool posStill = W3dConstraintEsc::PosEqual(child->pos, p0);
            printf("      [constransf] B hijo de billboard: se dibuja a %.3f de su base | pos (%.4f,%.4f,%.4f) -> (%.4f,%.4f,%.4f) %s\n",
                   (ef - ba).Length(), p0.x, p0.y, p0.z, child->pos.x, child->pos.y, child->pos.z,
                   (posStill && shifted) ? "OK" : "<-- MAL (R le hornea el billboard del padre en pos)");
            if (!posStill || !shifted) ok = false;
        }

        g_transformPivot = PivotMedian;
        DeselectAll(); UndoClear();
        if (!ok) { err = "constransf: rotar/escalar hornea el constraint en pos"; return false; }
        printf("      [constransf] OK (R y S no mueven el origen de un objeto constrenido)\n");
        return true;
    }

    // ============================================================================
    //  conscam : LA POSICION GUARDADA DE LA CAMARA NO DEPENDE DE QUE VIEWPORT DIBUJO ULTIMO.
    //
    //  Camera::UpdatePosition ESCRIBE this->pos -que se serializa en el .w3d- y la llama el
    //  camino de DIBUJO, una vez por viewport y por frame. Ese horneado es viejo y no se
    //  redisenia aca; lo que si tiene que valer es que las dos cosas que lee (la posicion del
    //  TARGET y la del RIEL) salgan de la BASE. Si salieran de la efectiva, un constraint en
    //  cualquiera de los dos -o en un ancestro- meteria la camara del ultimo viewport dibujado
    //  adentro de un campo que va a disco: con dos vistas abiertas, guardar el mismo proyecto
    //  dos veces daria dos archivos distintos y el usuario no tendria como saberlo.
    //  Por eso las fuentes de los constraints de este test son la VISTA: es la unica manera de
    //  que "que viewport dibujo ultimo" sea literalmente el dato que cambia.
    // ============================================================================
    if (cmd == "conscam") {
        bool ok = true;
        extern void RestartScene();

        const std::string curvePath = W3dDebugFile("conscam_riel.txt");
        { FILE* fc = fopen(curvePath.c_str(), "w");
          if (!fc) { err = "conscam: no pude escribir " + curvePath; return false; }
          fputs("count 5\np 0 0 0\np 2 0 0\np 4 0 0\np 6 0 0\np 8 0 0\n", fc); fclose(fc); }

        // arma la escena, bindea la vista pedida, corre UpdatePosition (que es lo que hace el
        // dibujo de un viewport) y devuelve lo que quedo escrito en Camera::pos.
        struct C {
            static bool Run(const std::string& path, bool consInTarget, bool consInRail,
                               const Vector3& camPos, Vector3& writtenPos, Vector3& effectiveTarget,
                               std::string& err) {
                extern void RestartScene();
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
                UndoClear();
                Mesh* tgt = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                tgt->SetNameObj("Objetivo"); tgt->pos = Vector3(2.1f, 0.0f, 0.0f);
                Curve* cv = new Curve(NULL);
                if (!cv->LoadFromFile(path)) { err = "conscam: no cargo el riel de prueba"; return false; }
                cv->SetNameObj("Riel"); cv->pos = Vector3(0.0f, 0.0f, 0.0f);
                if (consInTarget) W3dConstraintEsc::CopyLoc(tgt, NULL);   // fuente = LA VISTA
                if (consInRail)   W3dConstraintEsc::CopyLoc(cv,  NULL);
                Camera* cam = new Camera(NULL, Vector3(0, 0, 5), Vector3(0, 0, 0));
                cam->SetNameObj("Camara");
                cam->SetTarget("Objetivo"); cam->ReloadTarget(cam);
                cam->SetRail("Riel");       cam->ReloadRail(cam);
                W3dConstraintTest::Bind(camPos, 0.0f, 0.0f, 0.0f);
                effectiveTarget = tgt->GetGlobalPosition();
                cam->UpdatePosition();
                writtenPos = cam->pos;
                return true;
            }
        };

        // --- A: el constraint esta en el TARGET ---
        {
            Vector3 p1, p2, e1, e2;
            if (!C::Run(curvePath, true, false, Vector3(-40.0f, 0.0f, 0.0f), p1, e1, err)) return false;
            if (!C::Run(curvePath, true, false, Vector3( 40.0f, 0.0f, 0.0f), p2, e2, err)) return false;
            // sin esto el test seria vacio: el target TIENE que dibujarse en dos lados distintos
            const bool changes = ((e1 - e2).Length() > 1.0f);
            const bool equal   = W3dConstraintEsc::PosEqual(p1, p2);
            printf("      [conscam] A target constrenido: se dibuja en x=%.1f y en x=%.1f | pos guardada (%.3f,%.3f,%.3f) vs (%.3f,%.3f,%.3f) %s\n",
                   e1.x, e2.x, p1.x, p1.y, p1.z, p2.x, p2.y, p2.z,
                   (equal && changes) ? "OK" : "<-- MAL (la pos de la camara depende del viewport)");
            if (!equal || !changes) ok = false;
        }

        // --- B: el constraint esta en el RIEL (la otra lectura de UpdatePosition) ---
        {
            Vector3 p1, p2, e1, e2;
            if (!C::Run(curvePath, false, true, Vector3(-40.0f, 6.0f, 0.0f), p1, e1, err)) return false;
            if (!C::Run(curvePath, false, true, Vector3( 40.0f, -6.0f, 0.0f), p2, e2, err)) return false;
            const bool equal = W3dConstraintEsc::PosEqual(p1, p2);
            printf("      [conscam] B riel constrenido: pos guardada (%.3f,%.3f,%.3f) vs (%.3f,%.3f,%.3f) %s\n",
                   p1.x, p1.y, p1.z, p2.x, p2.y, p2.z,
                   equal ? "OK" : "<-- MAL (la pos de la camara se lleva puesta la vista del riel)");
            if (!equal) ok = false;
        }

        // --- C: y lo que queda escrito es lo MISMO que sin constraints (no "estable pero raro") ---
        {
            Vector3 pConstraint, pNo, e1, e2;
            if (!C::Run(curvePath, true, true, Vector3(-40.0f, 0.0f, 0.0f), pConstraint, e1, err)) return false;
            if (!C::Run(curvePath, false, false, Vector3(-40.0f, 0.0f, 0.0f), pNo, e2, err)) return false;
            const bool equal = W3dConstraintEsc::PosEqual(pConstraint, pNo);
            printf("      [conscam] C contra la misma escena SIN constraints: (%.3f,%.3f,%.3f) vs (%.3f,%.3f,%.3f) %s\n",
                   pConstraint.x, pConstraint.y, pConstraint.z, pNo.x, pNo.y, pNo.z,
                   equal ? "OK" : "<-- MAL (lo escrito no es la transform base)");
            if (!equal) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "conscam: la posicion guardada de la camara depende de la vista"; return false; }
        printf("      [conscam] OK (el riel y el target se miden en base: la pos guardada es unica)\n");
        return true;
    }

    // ============================================================================
    //  consperf : EL EVALUADOR TIENE QUE SER LINEAL EN LA PROFUNDIDAD.
    //
    //  Esto NO se ve mirando el resultado: la version exponencial daba exactamente los mismos
    //  numeros, solo que sacandolos 2^N veces. La recurrencia era M(n) = 1 + W(n-1) (el
    //  evaluador de un eslabon pedia el MUNDO de su padre) con W(n) = suma de M(0..n), o sea
    //  M(n) = 2^n: diez padres con constraint son 1024 corridas del evaluador para UNA consulta,
    //  por vista y por frame. En el N95 eso no existe. El arreglo es bajar la cadena pasando la
    //  matriz de mundo del padre como parametro (Object::GetWorldMatrix) en vez de re-pedirla.
    //  El unico testigo honesto es CONTAR el trabajo, y por eso existe g_consEvalRuns.
    //  Con la version vieja este test da 255 donde espera 8 y falla solo.
    //  NO se mide tiempo a proposito: seria flaky y ademas no dice nada de la forma de la curva.
    // ============================================================================
    if (cmd == "consperf") {
        bool ok = true;
        extern void RestartScene();

        // cadena de 'n' objetos (cada uno hijo del anterior), todos con un Copy Location a una
        // fuente suelta. Devuelve cuantas veces corrio el evaluador para UNA consulta de mundo
        // sobre el ULTIMO de la cadena.
        struct P {
            static unsigned long Runs(int n, bool& applied) {
                extern void RestartScene();
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
                UndoClear();
                Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                source->SetNameObj("Fuente"); source->pos = Vector3(5.0f, 1.0f, -2.0f);
                Object* last = NULL;
                for (int i = 0; i < n; i++) {
                    Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                    m->pos = Vector3(0.0f, 1.0f, 0.0f);
                    if (last) W3dConstraintEsc::Hang(m, last);
                    // influencia intermedia: el constraint aplica de verdad PERO no aplasta la
                    // cadena en un punto, asi que cada eslabon sigue aportando algo distinto
                    W3dConstraintEsc::CopyLoc(m, source)->influence = 50.0f;
                    last = m;
                }
                Matrix4 W, B;
                last->GetWorldMatrixBase(B);
                g_consEvalRuns = 0;
                last->GetWorldMatrix(W);
                const unsigned long count = g_consEvalRuns;
                applied = !W3dConstraintTest::EqualMatExact(W, B);   // el stack tiene que estar haciendo algo
                return count;
            }
        };

        bool ap4 = false, ap8 = false;
        const unsigned long c4 = P::Runs(4, ap4);
        const unsigned long c8 = P::Runs(8, ap8);

        // LINEAL: una corrida por eslabon. Se deja aire (2*n) para no atarse a la cuenta exacta,
        // pero 2^n queda MUY afuera: 16 vs 255.
        const bool linear4 = (c4 <= 8);
        const bool linear8 = (c8 <= 16);
        // y el crecimiento tiene que ser ADITIVO, no multiplicativo: duplicar la cadena suma, no eleva
        const bool grows = (c8 <= c4 * 3);
        printf("      [consperf] cadena de 4: %lu corridas (exponencial daria 15) %s\n",
               c4, linear4 ? "OK" : "<-- MAL");
        printf("      [consperf] cadena de 8: %lu corridas (exponencial daria 255) %s\n",
               c8, linear8 ? "OK" : "<-- MAL");
        printf("      [consperf] 4 -> 8 duplica la profundidad: %lu -> %lu %s\n", c4, c8,
               grows ? "OK" : "<-- MAL (el costo se eleva, no se suma)");
        printf("      [consperf] el stack SI cambia la matriz (si no, no se estaria evaluando nada): 4=%s 8=%s\n",
               ap4 ? "si" : "NO", ap8 ? "si" : "NO");
        if (!linear4 || !linear8 || !grows || !ap4 || !ap8) ok = false;

        // --- EL AVISO DE "NADIE BINDEO" ES UNA SOLA VEZ POR PROCESO ---
        // El runtime de un juego que se olvida de publicar su vista tiene que enterarse, pero el
        // evaluador corre por objeto, POR VISTA y POR FRAME: un log sin bandera son 60 lineas por
        // segundo por objeto y el aviso se vuelve el problema. Esto se puede afirmar ACA y no en
        // otro lado porque los tests corren un comando por proceso y consperf no bindea ninguna
        // vista, o sea que el flag global arranca apagado de verdad.
        {
            extern void RestartScene();
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* dialog = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            dialog->SetNameObj("Cartel");
            W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
            bb->bbYaw = true; bb->bbPitch = true;
            dialog->constraints.push_back(bb);
            const int before = W3dConstraintTest::LinesContaining("nadie llamo a W3dVistaBind");
            for (int f = 0; f < 40; f++) { Matrix4 M; dialog->GetWorldMatrix(M); }   // 40 "frames"
            const int after = W3dConstraintTest::LinesContaining("nadie llamo a W3dVistaBind");
            const bool once = (before == 0 && after == 1);
            printf("      [consperf] aviso 'nadie bindeo' tras 40 consultas: %d linea(s) %s\n",
                   after, once ? "OK" : "<-- MAL (el aviso sale por frame)");
            if (!once) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "consperf: el evaluador de constraints no es lineal en la profundidad"; return false; }
        printf("      [consperf] OK (una corrida del evaluador por ancestro con constraint)\n");
        return true;
    }


    // ============================================================================
    //  conssave: EL STACK VA Y VUELVE DEL .w3d ENTERO.
    //
    //  Un constraint que no se guarda no es un constraint: el usuario arma el billboard,
    //  cierra el proyecto y al reabrirlo no esta. Lo que se chequea es el ROUND-TRIP campo
    //  por campo (con == y no epsilon: 'influencia' sale y entra por el mismo texto) mas
    //  las tres decisiones del formato que se pagan caro si se rompen:
    //   - el 'tipo' viaja como STRING. Si fuera el numero del enum, meter un tipo nuevo en
    //     el MEDIO de W3dConstraintType reinterpretaria los archivos ya guardados.
    //   - la FUENTE viaja por NOMBRE, y el PUNTERO se resuelve al final de la carga
    //     (W3dConstraintsResolveNames): la fuente puede venir DESPUES en el archivo.
    //   - un objeto SIN constraints no escribe ni la clave: el .w3d de un proyecto que no
    //     los usa tiene que salir BYTE A BYTE igual que antes de que esto existiera.
    // ============================================================================
    // ============================================================================
    //  consvered: "VER EN MODO EDICION".
    //  Con la tilde APAGADA -que es el default- el objeto EN EDICION tiene que dibujarse y
    //  editarse con su transform REAL, y con la tilde PRENDIDA con la del constraint. Y solo
    //  le pasa AL QUE SE EDITA: los demas objetos siguen constrenidos.
    //  Ademas: el flag viaja al .w3d (clave "vered", ausente = apagado).
    // ============================================================================
    if (cmd == "consverdict") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        AddCube();
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m) { err = "consverdict: no se creo el cubo"; return false; }
        m->SetRawName("CuboEdit");
        Object* guide = new Object(SceneCollection, "Guia");
        guide->pos = Vector3(7.0f, 3.0f, -2.0f);
        // OTRO objeto con constraint, para comprobar que a el NO le pasa nada
        Mesh* other = new Mesh(SceneCollection);
        other->SetRawName("OtroCubo");
        W3dConstraint* cOther = W3dConstraintEsc::CopyLoc(other, guide);
        W3dConstraint* c = W3dConstraintEsc::CopyLoc(m, guide);
        (void)cOther;

        Matrix4 W;
        m->GetWorldMatrix(W);
        const Vector3 withCons(W.m[12], W.m[13], W.m[14]);
        const bool runs = !W3dConstraintEsc::PosEqual(withCons, m->pos);
        printf("      [consvered] precondicion: en Object Mode el constraint corre el cubo a (%.3f,%.3f,%.3f) %s\n",
               withCons.x, withCons.y, withCons.z, runs ? "OK" : "MAL");
        if (!runs) ok = false;

        // --- A: EN EDICION, con la tilde APAGADA (default) -> transform REAL ---
        if (c->showEdit) { printf("      [consvered] el default de mostrarEdit no es OFF MAL\n"); ok = false; }
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        m->GetWorldMatrix(W);
        const Vector3 inEdit(W.m[12], W.m[13], W.m[14]);
        const bool baseOK = W3dConstraintEsc::PosEqual(inEdit, m->pos);
        printf("      [consvered] A tilde OFF en Edit Mode: (%.3f,%.3f,%.3f) vs pos real (%.3f,%.3f,%.3f) %s\n",
               inEdit.x, inEdit.y, inEdit.z, m->pos.x, m->pos.y, m->pos.z, baseOK ? "OK" : "MAL");
        if (!baseOK) ok = false;

        // ...y al OTRO objeto, que no se esta editando, el constraint le sigue corriendo
        Matrix4 Wo; other->GetWorldMatrix(Wo);
        const Vector3 otherPos(Wo.m[12], Wo.m[13], Wo.m[14]);
        const bool otherStill = !W3dConstraintEsc::PosEqual(otherPos, other->pos);
        printf("      [consvered] A2 el otro objeto sigue constrenido: (%.3f,%.3f,%.3f) %s\n",
               otherPos.x, otherPos.y, otherPos.z, otherStill ? "OK" : "MAL");
        if (!otherStill) ok = false;

        // --- B: con la tilde PRENDIDA -> vuelve a verse constrenido en Edit Mode ---
        c->showEdit = true;
        m->GetWorldMatrix(W);
        const Vector3 inEdit2(W.m[12], W.m[13], W.m[14]);
        const bool consOK = W3dConstraintEsc::PosEqual(inEdit2, withCons);
        printf("      [consvered] B tilde ON en Edit Mode: (%.3f,%.3f,%.3f) vs esperado (%.3f,%.3f,%.3f) %s\n",
               inEdit2.x, inEdit2.y, inEdit2.z, withCons.x, withCons.y, withCons.z, consOK ? "OK" : "MAL");
        if (!consOK) ok = false;

        // --- C: al SALIR de Edit Mode, con la tilde apagada, vuelve a aplicarse ---
        c->showEdit = false;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        m->GetWorldMatrix(W);
        const Vector3 outside(W.m[12], W.m[13], W.m[14]);
        const bool outsideOK = W3dConstraintEsc::PosEqual(outside, withCons);
        printf("      [consvered] C fuera de Edit Mode vuelve a aplicarse: %s\n", outsideOK ? "OK" : "MAL");
        if (!outsideOK) ok = false;

        // --- D: el flag viaja al .w3d (ausente = apagado) ---
        c->showEdit = true;
        const std::string f1 = W3dDebugFile("consverdict") + ".w3d";
        if (!SaveW3D(f1)) { err = "consverdict: fallo el guardado"; return false; }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(f1);
        Object* re = FindObjectByName(SceneCollection, "CuboEdit");
        const bool returned = (re && re->ConstraintsCount() == 1 && re->constraints[0]->showEdit);
        printf("      [consvered] D round-trip de la tilde: %s\n", returned ? "OK" : "MAL");
        if (!returned) ok = false;

        if (!ok) { err = "consverdict: 'ver en modo edicion' no hace lo que dice (ver arriba)"; return false; }
        printf("      [consvered] OK\n");
        return true;
    }

    if (cmd == "conssave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("conssave");
        const std::string fw3d = pref + ".w3d";
        const std::string fvac = pref + "_vacio.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        bool ok = true;

        // --- A: una escena con los tres tipos + un objeto limpio -------------------
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        {
            Mesh* clean = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            clean->SetNameObj("Limpio");
            // el SEGUIDOR se crea ANTES que su fuente a proposito: al leer el archivo, cuando
            // aparece su constraint el objeto 'Guia' TODAVIA NO EXISTE. Si el puntero se
            // resolviera en el momento de leer, quedaria NULL para siempre.
            Mesh* seg = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            seg->SetNameObj("Seguidor");
            Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            guide->SetNameObj("Guia"); guide->pos = Vector3(10.4f, 2.5f, -3.0f);

            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->name = "Sigue a Guia";
            cl->influence = 62.5f;
            cl->axisX = true; cl->axisY = false; cl->axisZ = true;
            cl->sourceObj = guide; cl->sourceName = guide->name;
            seg->constraints.push_back(cl);

            Mesh* dialog = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            dialog->SetNameObj("Cartel");
            W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
            bb->name   = "Mira a la vista";
            bb->active = false;            // el "ojito" apagado tambien es dato
            bb->influence = 40.0f;
            bb->bbYaw = true; bb->bbPitch = true;
            dialog->constraints.push_back(bb);

            Mesh* sight = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            sight->SetNameObj("Mirilla");
            W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
            cr->sourceType = W3dConstraintSource::View;   // fuente VISTA: no lleva nombre
            cr->influence  = 100.0f;
            cr->axisX = false; cr->axisY = true; cr->axisZ = false;
            sight->constraints.push_back(cr);

            if (!SaveW3D(fw3d)) { err = "conssave: fallo el guardado"; return false; }
        }

        // el 'tipo' en el ARCHIVO tiene que ser el string, no el numero del enum
        {
            std::string js;
            if (!DtSceneJson(fw3d, js)) { err = "conssave: no pude leer la escena del .w3d"; return false; }
            const bool hasBlock = js.find("\"constraints\"") != std::string::npos;
            const bool strTypes = js.find("\"copyLocation\"") != std::string::npos &&
                                   js.find("\"copyRotation\"") != std::string::npos &&
                                   js.find("\"billboard\"")    != std::string::npos;
            printf("      [conssave] A el .w3d trae el bloque \"constraints\": %s | los tipos como STRING: %s\n",
                   hasBlock ? "si OK" : "NO <-- MAL (el stack no se guarda)",
                   strTypes ? "si OK" : "NO <-- MAL (viajan como numero de enum)");
            if (!hasBlock || !strTypes) ok = false;
        }

        // --- B: reabrir y comparar campo por campo --------------------------------
        OpenProjectNow(fw3d);
        {
            Object* guide = W3dConstraintEsc::Find("Guia");
            Object* seg   = W3dConstraintEsc::Find("Seguidor");
            Object* ch    = W3dConstraintEsc::Find("Cartel");
            Object* mir   = W3dConstraintEsc::Find("Mirilla");
            Object* lim   = W3dConstraintEsc::Find("Limpio");
            if (!guide || !seg || !ch || !mir || !lim) { err = "conssave: no volvieron los objetos"; return false; }

            const bool nSeg  = (seg->constraints.size() == 1);
            const bool nChar = (ch->constraints.size() == 1);
            const bool nMir  = (mir->constraints.size() == 1);
            const bool nLim  = (lim->constraints.empty());
            printf("      [conssave] B constraints tras reabrir: Seguidor=%d Cartel=%d Mirilla=%d Limpio=%d %s\n",
                   (int)seg->constraints.size(), (int)ch->constraints.size(),
                   (int)mir->constraints.size(), (int)lim->constraints.size(),
                   (nSeg && nChar && nMir && nLim) ? "OK" : "<-- MAL (esperaba 1 1 1 0)");
            if (!nSeg || !nChar || !nMir || !nLim) { ok = false; }
            else {
                const W3dConstraint* cl = seg->constraints[0];
                const bool clOk = (cl->type == W3dConstraintType::CopyLocation &&
                                   cl->name == "Sigue a Guia" && cl->active &&
                                   cl->influence == 62.5f &&
                                   cl->axisX && !cl->axisY && cl->axisZ &&
                                   cl->sourceType == W3dConstraintSource::Object &&
                                   cl->sourceName == "Guia");
                // EL PUNTERO: lo tiene que haber resuelto la pasada del final de la carga, y
                // tiene que caer en el objeto REABIERTO (no en cualquier cosa que no sea NULL)
                const bool ptrOk = (cl->sourceObj == guide);
                printf("      [conssave] B copyLocation: name='%s' influencia=%.4f ejes=(%d,%d,%d) fuente='%s' %s | puntero resuelto: %s\n",
                       cl->name.c_str(), cl->influence, cl->axisX?1:0, cl->axisY?1:0, cl->axisZ?1:0,
                       cl->sourceName.c_str(), clOk ? "OK" : "<-- MAL",
                       ptrOk ? "si (a Guia) OK" : "NO <-- MAL (la fuente quedo colgada)");
                if (!clOk || !ptrOk) ok = false;

                const W3dConstraint* bb = ch->constraints[0];
                const bool bbOk = (bb->type == W3dConstraintType::Billboard &&
                                   bb->name == "Mira a la vista" && !bb->active &&
                                   bb->influence == 40.0f && bb->bbYaw && bb->bbPitch);
                printf("      [conssave] B billboard: name='%s' activo=%d influencia=%.4f yaw=%d pitch=%d %s\n",
                       bb->name.c_str(), bb->active?1:0, bb->influence, bb->bbYaw?1:0, bb->bbPitch?1:0,
                       bbOk ? "OK" : "<-- MAL");
                if (!bbOk) ok = false;

                const W3dConstraint* cr = mir->constraints[0];
                // 'Vista' es un tipo EXPLICITO: sin el, un puntero en NULL se leeria como
                // "segui a la camara" y borrar la fuente convertiria un Copy Rotation en un billboard
                const bool crOk = (cr->type == W3dConstraintType::CopyRotation &&
                                   cr->sourceType == W3dConstraintSource::View &&
                                   cr->sourceObj == NULL && cr->sourceName.empty() &&
                                   !cr->axisX && cr->axisY && !cr->axisZ);
                printf("      [conssave] B copyRotation fuente=VISTA: fuenteTipo=%d obj=%s ejes=(%d,%d,%d) %s\n",
                       cr->sourceType, cr->sourceObj ? "something" : "NULL",
                       cr->axisX?1:0, cr->axisY?1:0, cr->axisZ?1:0, crOk ? "OK" : "<-- MAL");
                if (!crOk) ok = false;

                // identidad estable: cada uno nace con SU serial y ninguno es 0
                const bool beOk = (cl->serial.v != 0 && bb->serial.v != 0 && cr->serial.v != 0 &&
                                    cl->serial.v != bb->serial.v && bb->serial.v != cr->serial.v &&
                                    cl->serial.v != cr->serial.v);
                printf("      [conssave] B seriales de los cargados: %u %u %u %s\n",
                       cl->serial.v, bb->serial.v, cr->serial.v,
                       beOk ? "OK (distintos y != 0)" : "<-- MAL");
                if (!beOk) ok = false;
            }
        }

        // --- C: SIN constraints, el archivo sale IGUAL que siempre -----------------
        //     La unica prueba honesta es comparar BYTES: guardar la misma escena antes de
        //     tener constraints, con uno, y despues de sacarlo. El primero y el tercero
        //     tienen que ser identicos; el del medio, distinto (si no, no se guardo nada).
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* a = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); a->SetNameObj("Uno");
            Mesh* b = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); b->SetNameObj("Dos");
            b->pos = Vector3(3.0f, 0.0f, 0.0f);

            std::vector<unsigned char> b0, b1, b2;
            if (!SaveW3D(fvac) || !W3dConstraintTest::Bytes(fvac, b0)) { err = "conssave: fallo el guardado sin constraints"; return false; }
            W3dConstraint* c = new W3dConstraint(W3dConstraintType::Billboard);
            a->constraints.push_back(c);
            if (!SaveW3D(fvac) || !W3dConstraintTest::Bytes(fvac, b1)) { err = "conssave: fallo el guardado con constraint"; return false; }
            delete c; a->constraints.clear(); a->activeConstraint = -1;
            if (!SaveW3D(fvac) || !W3dConstraintTest::Bytes(fvac, b2)) { err = "conssave: fallo el guardado tras sacarlo"; return false; }

            const bool change   = (b0.size() != b1.size() || memcmp(&b0[0], &b1[0], b0.size()) != 0);
            const bool returned = (b0.size() == b2.size() && memcmp(&b0[0], &b2[0], b0.size()) == 0);
            printf("      [conssave] C sin constraints=%d bytes, con uno=%d, tras sacarlo=%d | cambia al ponerlo: %s | vuelve identico: %s\n",
                   (int)b0.size(), (int)b1.size(), (int)b2.size(),
                   change ? "si OK" : "NO <-- MAL (no se guardo nada)",
                   returned ? "si OK" : "NO <-- MAL (escribe la clave vacia)");
            if (!change || !returned) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "conssave: el stack de constraints no sobrevive al guardar y reabrir"; return false; }
        printf("      [conssave] OK (round-trip completo, fuente resuelta por nombre y archivo intacto sin constraints)\n");
        return true;
    }

    // ============================================================================
    //  conssavecol : LOS CONSTRAINTS DE UNA **COLECCION**.
    //
    //  Este test existe por UN detalle de donde se llama al escritor. Los constraints son
    //  una propiedad de Object, asi que la tentacion es escribirlos en CommonFields, que
    //  es la funcion "de todos". No lo es: la rama 'coleccion' de WriteObject NO llama a
    //  CommonFields (escribe tipo + nombre y nada mas, porque una coleccion no tiene
    //  transform propia). Colgado de ahi, el stack de una Coleccion se perderia al guardar
    //  SIN UN SOLO AVISO, y una coleccion es justo lo que uno agrupa para moverlo todo
    //  junto con un constraint. Por eso el escritor se llama desde WriteObject, al lado
    //  de WriteChildren, que ya tuvo exactamente este mismo fallo.
    // ============================================================================
    if (cmd == "conssavecol") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("conssavecol");
        const std::string fw3d = pref + ".w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        bool ok = true;

        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        {
            Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            guide->SetNameObj("Guia"); guide->pos = Vector3(0.0f, 7.0f, 0.0f);
            Collection* col = new Collection(NULL, Vector3(0, 0, 0));
            col->SetNameObj("Grupo");
            Mesh* inside = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            inside->SetNameObj("Adentro");
            W3dConstraintEsc::Hang(inside, col);

            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->name = "Grupo sigue a Guia";
            cl->influence = 33.0f;
            cl->sourceObj = guide; cl->sourceName = guide->name;
            col->constraints.push_back(cl);

            if (!SaveW3D(fw3d)) { err = "conssavecol: fallo el guardado"; return false; }
        }

        OpenProjectNow(fw3d);
        {
            Object* col = W3dConstraintEsc::Find("Grupo");
            Object* guide = W3dConstraintEsc::Find("Guia");
            Object* inside = W3dConstraintEsc::Find("Adentro");
            if (!col || !guide) { err = "conssavecol: no volvieron la coleccion y su guia"; return false; }
            const bool isCol = (col->getType() == ObjectType::collection);
            const bool has   = (col->constraints.size() == 1);
            printf("      [conssavecol] la coleccion volvio (tipo coleccion=%d) con %d constraint(s) %s\n",
                   isCol?1:0, (int)col->constraints.size(),
                   (isCol && has) ? "OK" : "<-- MAL (la rama 'coleccion' no llama a CamposComunes: el stack se perdio)");
            if (!isCol || !has) { ok = false; }
            else {
                const W3dConstraint* c = col->constraints[0];
                const bool good = (c->type == W3dConstraintType::CopyLocation &&
                                   c->name == "Grupo sigue a Guia" && c->influence == 33.0f &&
                                   c->sourceName == "Guia" && c->sourceObj == guide);
                printf("      [conssavecol] su constraint: name='%s' influencia=%.4f fuente='%s' puntero=%s %s\n",
                       c->name.c_str(), c->influence, c->sourceName.c_str(),
                       (c->sourceObj == guide) ? "a Guia" : "MAL", good ? "OK" : "<-- MAL");
                if (!good) ok = false;
            }
            // y la coleccion no perdio su contenido por el camino (el bloque nuevo se
            // escribe justo antes que los hijos: si se cuela una coma de mas, esto lo ve)
            const bool childOk = (inside != NULL && inside->Parent == col);
            printf("      [conssavecol] el hijo de la coleccion sigue adentro: %s\n",
                   childOk ? "si OK" : "NO <-- MAL");
            if (!childOk) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "conssavecol: los constraints de una Coleccion no se guardan"; return false; }
        printf("      [conssavecol] OK (el escritor cubre TODAS las ramas, no solo las que pasan por CamposComunes)\n");
        return true;
    }

    // ============================================================================
    //  consdesconocido : UN .w3d DE UNA VERSION MAS NUEVA (o editado a mano).
    //
    //  El archivo es del USUARIO y lo puede haber escrito otra version de Whisk3D u otra
    //  persona. Un constraint de un tipo que esta version no conoce se SALTEA con log y el
    //  objeto abre igual: perder un constraint es perder un efecto, pero abortar el nodo
    //  seria perder el objeto Y SU SUBARBOL, que es incomparablemente peor.
    //  De paso se fija lo que el lector tiene que aguantar de un archivo cualquiera:
    //  influencias fuera de rango (clamp a [0,100]) y un billboard que no gira en ningun
    //  eje (no es representable: lo arregla Normalizar). El JSON se escribe A MANO justo
    //  porque el guardado del editor nunca produciria ninguna de estas cosas.
    // ============================================================================
    if (cmd == "consunknown") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("consunknown");
        const std::string fw3d = pref + ".w3d";
        extern void RestartScene();
        extern void OpenProjectNow(const std::string&);
        bool ok = true;

        {   // el .w3d ES el json cuando arranca con '{' (ver la entrada unica de OpenW3D)
            FILE* f = fopen(fw3d.c_str(), "wb");
            if (!f) { err = "consunknown: no pude escribir " + fw3d; return false; }
            fputs("{\n  \"scene\": { \"objects\": [\n"
                  "    { \"type\": \"object\", \"name\": \"Guia\", \"pos\": [4, 0, 0], \"rot\": [0,0,0], \"scale\": [1,1,1] },\n"
                  "    { \"type\": \"object\", \"name\": \"Raro\", \"pos\": [0,0,0], \"rot\": [0,0,0], \"scale\": [1,1,1],\n"
                  "      \"constraints\": [\n"
                  "        { \"type\": \"teleport\", \"name\": \"Del futuro\", \"influence\": 100 },\n"
                  "        { \"type\": \"copyLocation\", \"name\": \"Sigue\", \"influence\": 250, \"font\": \"object\", \"object\": \"Guia\", \"axes\": [true, false, true] },\n"
                  "        { \"type\": \"billboard\", \"name\": \"Plano\", \"influence\": -40, \"yaw\": false, \"pitch\": false },\n"
                  "        { \"type\": \"copyRotation\", \"name\": \"Fantasma\", \"influence\": 50, \"font\": \"object\", \"object\": \"NoExiste\" }\n"
                  "      ],\n"
                  "      \"children\": [\n"
                  "        { \"type\": \"object\", \"name\": \"HijoDelRaro\", \"pos\": [0,1,0], \"rot\": [0,0,0], \"scale\": [1,1,1] }\n"
                  "      ]\n"
                  "    }\n"
                  "  ] }\n}\n", f);
            fclose(f);
        }

        RestartScene();
        OpenProjectNow(fw3d);
        {
            Object* rare  = W3dConstraintEsc::Find("Raro");
            Object* guide = W3dConstraintEsc::Find("Guia");
            Object* child = W3dConstraintEsc::Find("HijoDelRaro");
            if (!rare || !guide) { err = "consunknown: el objeto con el constraint raro no abrio"; return false; }

            // LO MAS IMPORTANTE: el nodo y su subarbol siguen enteros
            const bool treeOk = (child != NULL && child->Parent == rare);
            printf("      [consdesconocido] el objeto y su hijo abrieron igual: %s\n",
                   treeOk ? "si OK" : "NO <-- MAL (un tipo desconocido se llevo puesto el subarbol)");
            if (!treeOk) ok = false;

            const bool count = (rare->constraints.size() == 3);   // 4 en el archivo, uno desconocido
            printf("      [consdesconocido] constraints cargados: %d de 4 (uno es de un tipo del futuro) %s\n",
                   (int)rare->constraints.size(),
                   count ? "OK" : "<-- MAL (esperaba 3)");
            if (!count) { ok = false; }
            else {
                const W3dConstraint* a = rare->constraints[0];
                const W3dConstraint* b = rare->constraints[1];
                const W3dConstraint* c = rare->constraints[2];
                // el orden del archivo es el orden de la lista (el stack se evalua en orden)
                const bool clamp1 = (a->type == W3dConstraintType::CopyLocation && a->influence == 100.0f);
                const bool clamp2 = (b->type == W3dConstraintType::Billboard && b->influence == 0.0f);
                printf("      [consdesconocido] influencia clampeada: 250 -> %.2f (esperado 100) %s | -40 -> %.2f (esperado 0) %s\n",
                       a->influence, clamp1 ? "OK" : "<-- MAL", b->influence, clamp2 ? "OK" : "<-- MAL");
                if (!clamp1 || !clamp2) ok = false;

                // billboard sin yaw NI pitch: no es representable, Normalizar lo deja en yaw
                const bool normOk = (b->bbYaw && !b->bbPitch);
                printf("      [consdesconocido] billboard sin ningun eje: yaw=%d pitch=%d %s\n",
                       b->bbYaw?1:0, b->bbPitch?1:0,
                       normOk ? "OK (Normalizar lo dejo en yaw)" : "<-- MAL (un billboard que no hace nada)");
                if (!normOk) ok = false;

                const bool axesOk = (a->axisX && !a->axisY && a->axisZ);
                const bool ligOk  = (a->sourceObj == guide && a->sourceName == "Guia");
                printf("      [consdesconocido] el copyLocation valido: ejes=(%d,%d,%d) %s | ligado a Guia: %s\n",
                       a->axisX?1:0, a->axisY?1:0, a->axisZ?1:0, axesOk ? "OK" : "<-- MAL",
                       ligOk ? "si OK" : "NO <-- MAL");
                if (!axesOk || !ligOk) ok = false;

                // fuente que NO esta en la escena: puntero NULL, pero el NOMBRE se conserva
                // (si el objeto vuelve -undo del borrado- el vinculo se recupera solo)
                const bool ghostOk = (c->sourceObj == NULL && c->sourceName == "NoExiste");
                printf("      [consdesconocido] fuente inexistente: puntero=%s name='%s' %s\n",
                       c->sourceObj ? "algo <-- MAL" : "NULL", c->sourceName.c_str(),
                       ghostOk ? "OK" : "<-- MAL (el nombre no se conserva)");
                if (!ghostOk) ok = false;
            }

            // y los dos problemas quedaron DICHOS (nada se pierde en silencio)
            const int avType = W3dConstraintTest::LinesContaining("constraint de tipo desconocido");
            const int avFuen = W3dConstraintTest::LinesContaining("que no esta en la escena");
            printf("      [consdesconocido] avisos en el log: tipo desconocido=%d fuente perdida=%d %s\n",
                   avType, avFuen, (avType >= 1 && avFuen >= 1) ? "OK" : "<-- MAL (se pierde callado)");
            if (avType < 1 || avFuen < 1) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "consunknown: un constraint que no se entiende no se saltea limpio"; return false; }
        printf("      [consdesconocido] OK (se saltea lo que no se entiende, se clampea lo imposible y se avisa)\n");
        return true;
    }

    // ============================================================================
    //  consdup : DUPLICAR SE LLEVA EL STACK, Y SE LO LLEVA **UNA** VEZ.
    //
    //  Los constraints son punteros de los que el objeto es DUENO (~Object los borra), o
    //  sea que hay dos formas de equivocarse y las dos son caras:
    //   - no copiarlos: Shift+D sobre un cartel billboard da un cartel que no gira, y el
    //     usuario lo descubre recien cuando mueve la camara.
    //   - copiarlos PLANO (el mismo puntero en dos objetos): dos duenos del mismo
    //     constraint, y el segundo destructor libera memoria ya liberada.
    //  Ademas la copia tiene que tener SERIAL PROPIO (si no, el undo del original le
    //  escribiria encima a la copia) y seguir mirando a la MISMA fuente.
    //  La segunda mitad cubre el Separate, que clona por W3dDuplicateOne: el pedazo tiene
    //  que salir con UNA copia del stack, no con dos.
    // ============================================================================
    if (cmd == "consdup") {
        extern void RestartScene();
        extern void DuplicatedObject();
        bool ok = true;

        // --- A: Shift+D (el camino real de la tecla y del menu Object > Duplicate) ---
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        {
            Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            guide->SetNameObj("Guia"); guide->pos = Vector3(6.0f, 0.0f, 0.0f);
            Mesh* orig = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            orig->SetNameObj("Original");
            W3dConstraint* cl = W3dConstraintEsc::CopyLoc(orig, guide);
            cl->name = "Sigue"; cl->influence = 70.0f;
            cl->axisX = true; cl->axisY = false; cl->axisZ = true;
            W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
            bb->name = "Gira"; bb->influence = 30.0f; bb->bbYaw = true; bb->bbPitch = true;
            orig->constraints.push_back(bb);
            const unsigned int s0 = cl->serial.v, s1 = bb->serial.v;

            DeselectAll(); ActiveObj = orig; orig->Select();
            ObjSelects.clear(); ObjSelects.push_back(orig);
            std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
            DuplicatedObject();
            state = editNavigation;   // Shift+D deja un MOVE agarrado: se suelta
            Object* cp = NULL;
            { std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
              for (size_t i = 0; i < now.size() && !cp; i++) {
                  bool was = false;
                  for (size_t k = 0; k < before.size(); k++) if (before[k] == now[i]) was = true;
                  if (!was && now[i]->getType() == ObjectType::mesh) cp = now[i];
              } }
            if (!cp) { err = "consdup: Shift+D no dejo ninguna malla nueva"; return false; }

            const bool count = (cp->constraints.size() == 2 && orig->constraints.size() == 2);
            printf("      [consdup] A copia '%s': %d constraint(s) (el original conserva %d) %s\n",
                   cp->name.c_str(), (int)cp->constraints.size(), (int)orig->constraints.size(),
                   count ? "OK" : "<-- MAL (esperaba 2 y 2)");
            if (!count) { ok = false; }
            else {
                const W3dConstraint* a = cp->constraints[0];
                const W3dConstraint* b = cp->constraints[1];
                // PUNTEROS PROPIOS: si son los mismos, hay dos duenos y un doble free esperando
                const bool own = (a != cl && b != bb && a != b);
                printf("      [consdup] A la copia tiene constraints PROPIOS (no el mismo puntero): %s\n",
                       own ? "si OK" : "NO <-- MAL (copia plana: dos duenos del mismo objeto)");
                if (!own) ok = false;

                // SERIAL NUEVO: la identidad no se recicla (ver W3dConstraintSerial)
                const bool serials = (a->serial.v != 0 && b->serial.v != 0 &&
                                       a->serial.v != s0 && a->serial.v != s1 &&
                                       b->serial.v != s0 && b->serial.v != s1 &&
                                       a->serial.v != b->serial.v &&
                                       cl->serial.v == s0 && bb->serial.v == s1);
                printf("      [consdup] A seriales: original %u/%u, copia %u/%u %s\n",
                       s0, s1, a->serial.v, b->serial.v,
                       serials ? "OK (nuevos, y el original no cambio)" : "<-- MAL");
                if (!serials) ok = false;

                // el CONTENIDO viaja, y la fuente es la MISMA (como el target de un modificador)
                const bool data = (a->type == W3dConstraintType::CopyLocation &&
                                    a->name == "Sigue" && a->influence == 70.0f &&
                                    a->axisX && !a->axisY && a->axisZ &&
                                    a->sourceObj == guide && a->sourceName == "Guia" &&
                                    b->type == W3dConstraintType::Billboard &&
                                    b->name == "Gira" && b->influence == 30.0f &&
                                    b->bbYaw && b->bbPitch);
                printf("      [consdup] A contenido de la copia: '%s' inf=%.2f ejes=(%d,%d,%d) fuente=%s | '%s' inf=%.2f yaw=%d pitch=%d %s\n",
                       a->name.c_str(), a->influence, a->axisX?1:0, a->axisY?1:0, a->axisZ?1:0,
                       (a->sourceObj == guide) ? "Guia" : "MAL",
                       b->name.c_str(), b->influence, b->bbYaw?1:0, b->bbPitch?1:0,
                       data ? "OK" : "<-- MAL");
                if (!data) ok = false;

                // y se DIBUJA distinto que sin stack: la copia no quedo con una lista decorativa
                Matrix4 W, B;
                cp->GetWorldMatrix(W); cp->GetWorldMatrixBase(B);
                const bool applies = !W3dConstraintTest::EqualMatExact(W, B);
                printf("      [consdup] A el stack de la copia SI corre (matriz efectiva != base): %s\n",
                       applies ? "si OK" : "NO <-- MAL (el test no probaria nada)");
                if (!applies) ok = false;
            }
        }

        // --- B: SEPARATE. El pedazo sale por el mismo W3dDuplicateOne, o sea que el stack
        //        ya viene con el clon: si alguien ademas lo copiara a mano ahi, el pedazo
        //        quedaria con el stack DOS VECES (dos Copy Location identicos y la lista
        //        del panel duplicada). Este es el unico lugar donde eso se ve.
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            guide->SetNameObj("Guia"); guide->pos = Vector3(0.0f, 4.0f, 0.0f);
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->SetNameObj("Entero");
            W3dConstraintEsc::CopyLoc(m, guide)->name = "Sigue";

            DeselectAll(); ActiveObj = m; m->Select();
            LayoutToggleEditMode();
            if (InteractionMode != EditMode) { err = "consdup: no se pudo entrar a Edit Mode"; return false; }
            std::string e2;
            if (!W3dRunCommand("selmode face", e2))  { err = "consdup: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))   { err = "consdup: " + e2; return false; }
            if (!W3dRunCommand("select face 0", e2)) { err = "consdup: " + e2; return false; }
            std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
            if (!W3dRunCommand("separate", e2))      { err = "consdup: " + e2; return false; }
            LayoutToggleEditMode();

            Object* p = NULL;
            { std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
              for (size_t i = 0; i < now.size() && !p; i++) {
                  bool was = false;
                  for (size_t k = 0; k < before.size(); k++) if (before[k] == now[i]) was = true;
                  if (!was && now[i]->getType() == ObjectType::mesh) p = now[i];
              } }
            if (!p) { err = "consdup: Separate no dejo ninguna malla nueva"; return false; }

            const bool one = (p->constraints.size() == 1 && m->constraints.size() == 1);
            printf("      [consdup] B parte separada '%s': %d constraint(s) (el original sigue con %d) %s\n",
                   p->name.c_str(), (int)p->constraints.size(), (int)m->constraints.size(),
                   one ? "OK" : "<-- MAL (esperaba 1 y 1: 2 = se copio dos veces, 0 = no se copio)");
            if (!one) { ok = false; }
            else {
                const W3dConstraint* c = p->constraints[0];
                const bool good = (c != m->constraints[0] && c->name == "Sigue" && c->sourceObj == guide);
                printf("      [consdup] B su constraint es propio y sigue mirando a Guia: %s\n",
                       good ? "si OK" : "NO <-- MAL");
                if (!good) ok = false;
            }
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "consdup: duplicar no copia (bien) el stack de constraints"; return false; }
        printf("      [consdup] OK (una copia propia por duplicado, con serial nuevo y la misma fuente)\n");
        return true;
    }

    // ============================================================================
    //  consrename : LOS DOS VINCULOS POR NOMBRE QUE TOCAN AL CONSTRAINT.
    //
    //  A) La FUENTE se guarda POR NOMBRE, asi que renombrar el objeto fuente tiene que
    //     arrastrar el 'sourceName' de todos los constraints que lo nombraban, EN EL
    //     MISMO paso de undo (con pasos separados, el Ctrl+Z del medio deja el vinculo
    //     roto). Antes esto lo resolvia un switch por ObjectType que listaba a mano las
    //     cinco clases con target; los constraints no estaban ahi y no podian estar (los
    //     tiene CUALQUIER objeto). Ahora las dos puntas -la que junta y la que valida el
    //     destino del undo- entran por la puerta generica de refs (Object::RefObjectName).
    //     Si solo se arregla la que junta, el rename anda pero el Ctrl+Z NO: el objeto
    //     vuelve a llamarse como antes y el constraint se queda con el nombre nuevo.
    //
    //  B) El NOMBRE del constraint es un espacio de nombres propio y su scope es POR
    //     OBJETO (como los modificadores de una malla). Dos billboards en el mismo objeto
    //     tienen que quedar "Billboard" y "Billboard.001"; dos objetos distintos pueden
    //     tener cada uno el suyo y no se pisan.
    // ============================================================================
    if (cmd == "consrename") {
        extern void RestartScene();
        bool ok = true;

        // --- A: renombrar la fuente re-liga el constraint, y el Ctrl+Z lo devuelve ---
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        {
            Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            guide->SetNameObj("Guia"); guide->pos = Vector3(2.0f, 0.0f, 0.0f);
            Mesh* seg = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            seg->SetNameObj("Seguidor");
            W3dConstraint* c = W3dConstraintEsc::CopyLoc(seg, guide);
            // un objeto que SI estaba cubierto por el switch viejo, para que se vea que el
            // camino generico no perdio nada de lo que ya andaba
            Camera* cam = new Camera(NULL, Vector3(0, 0, 5), Vector3(0, 0, 0));
            cam->SetNameObj("Camara"); cam->SetTarget("Guia"); cam->ReloadTarget(cam);

            const int prevNotice = W3dConstraintTest::LinesContaining("NO es un nombre de Object");
            const std::string newValue = W3dRenameObject(guide, "Riel Nuevo", false);
            const bool dragged = (guide->name == newValue && c->sourceName == newValue && newValue != "Guia");
            const bool camSize = (cam->targetName == newValue);
            printf("      [consrename] A rename 'Guia' -> '%s': fuente del constraint='%s' %s | target de la camara='%s' %s\n",
                   newValue.c_str(), c->sourceName.c_str(),
                   dragged ? "OK" : "<-- MAL (el constraint quedo apuntando a un nombre que ya no existe)",
                   cam->targetName.c_str(), camSize ? "OK" : "<-- MAL");
            if (!dragged || !camSize) ok = false;

            // el destino tiene que ser RECONOCIBLE: si no, W3dDestName lo avisa y el paso
            // de undo nace muerto (no restaura nada, sin que nadie se entere)
            const int afterNotice = W3dConstraintTest::LinesContaining("NO es un nombre de Object");
            const bool noComplaint = (afterNotice == prevNotice);
            printf("      [consrename] A el undo reconoce el destino (sin el aviso de 'no es un nombre de Object'): %s\n",
                   noComplaint ? "si OK" : "NO <-- MAL (el paso de rename va a ser un no-op mudo)");
            if (!noComplaint) ok = false;

            UndoUndo();
            const bool returned = (guide->name == "Guia" && c->sourceName == "Guia" && cam->targetName == "Guia");
            printf("      [consrename] A Ctrl+Z: objeto='%s' fuente='%s' target camara='%s' %s\n",
                   guide->name.c_str(), c->sourceName.c_str(), cam->targetName.c_str(),
                   returned ? "OK" : "<-- MAL (el rename y su arrastre no vuelven juntos)");
            if (!returned) ok = false;

            // y el vinculo VIVO sigue en pie: el puntero nunca dependio del nombre
            const bool ptrOk = (c->sourceObj == guide);
            printf("      [consrename] A el puntero a la fuente sobrevivio a la ida y vuelta: %s\n",
                   ptrOk ? "si OK" : "NO <-- MAL");
            if (!ptrOk) ok = false;
        }

        // --- B: el espacio de nombres CONSTRAINT, con scope POR OBJETO ---------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
            UndoClear();
            Mesh* one = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            one->SetNameObj("Uno");
            Mesh* two = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            two->SetNameObj("Dos");
            // DOS billboards en el MISMO objeto, los dos con el nombre por defecto: es lo que
            // sale de apretar "Add > Billboard" dos veces
            one->constraints.push_back(new W3dConstraint(W3dConstraintType::Billboard));
            one->constraints.push_back(new W3dConstraint(W3dConstraintType::Billboard));
            // y uno en el OTRO objeto, tambien "Billboard": este NO se tiene que tocar
            two->constraints.push_back(new W3dConstraint(W3dConstraintType::Billboard));

            W3dNamesRepairScene(false);

            const bool same = (one->constraints[0]->name == "Billboard" &&
                                one->constraints[1]->name == "Billboard.001");
            printf("      [consrename] B dos billboards en 'Uno': '%s' y '%s' %s\n",
                   one->constraints[0]->name.c_str(), one->constraints[1]->name.c_str(),
                   same ? "OK" : "<-- MAL (el espacio CONSTRAINT no existe: quedan dos con el mismo nombre)");
            if (!same) ok = false;

            const bool other = (two->constraints[0]->name == "Billboard");
            printf("      [consrename] B el billboard de 'Dos' conserva su nombre (scope POR OBJETO): '%s' %s\n",
                   two->constraints[0]->name.c_str(),
                   other ? "OK" : "<-- MAL (el espacio se hizo global y renumera entre objetos distintos)");
            if (!other) ok = false;

            // el accesor que usa el panel tiene que ver lo mismo (no hay una copia por ahi)
            const bool panel = (one->ConstraintsCount() == 2 &&
                                one->ConstraintName(1) == "Billboard.001");
            printf("      [consrename] B lo que ve el panel: %d entradas, la segunda '%s' %s\n",
                   one->ConstraintsCount(), one->ConstraintName(1).c_str(), panel ? "OK" : "<-- MAL");
            if (!panel) ok = false;
        }

        DeselectAll(); UndoClear();
        if (!ok) { err = "consrename: los nombres y los vinculos de los constraints no se mantienen"; return false; }
        printf("      [consrename] OK (la fuente se re-liga al renombrar -y vuelve con el undo- y los nombres son unicos por objeto)\n");
        return true;
    }


    // ============================================================================
    //  constab : LA PESTANIA "Constraints" (tab 7) Y LA TARJETA DEL STACK.
    //
    //  Tres cosas que solo se ven desde afuera:
    //   - la pestania es la ULTIMA (indice 7) y no una intercalada. 'activeTab' son
    //     numeros literales en decenas de lugares y los tests indexan BarTabs[1]/[5]/[6]:
    //     meter la pestania en el medio los corre TODOS, en silencio.
    //   - se ve para cualquier objeto 3D (la MISMA condicion que el tab "Objeto") y NO para
    //     los elementos 2D ni para el Script, que no tienen transform que un constraint pueda
    //     modificar. Y sin seleccion no hay pestania: el panel cae a la 0.
    //   - el BINDEO va en UpdateTabs. RefreshTargetProperties tiene un early-out por
    //     objeto ('if (ActiveObj == target) return') y el stack cambia SIN cambiar de objeto:
    //     colgado de ahi, la 2da tarjeta se quedaria mostrando el constraint anterior.
    // ============================================================================
    if (cmd == "constab") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        Mesh*  cube  = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); cube->SetNameObj("Cubo");
        Light* light = Light::Create(NULL, 0.0f, 0.0f, 3.0f); light->SetNameObj("Luz");
        Text2D* txt = new Text2D(NULL); txt->SetNameObj("Text");
        ObjectScript* pad = new ObjectScript(NULL); pad->SetNameObj("Control");

        Properties* pr = W3dConstraintPanel::Open();

        // --- A: la pestania esta AL FINAL y recicla el icono que ya existia ---
        {
            // 9 pestanias: la 7 es Constraints y la 8 (la ULTIMA) es Scripts, que se agrego
            // despues. Lo que este test cuida es que Constraints siga SIENDO la 7 y que las
            // que otros tests indexan por numero no se hayan corrido.
            const bool end  = (pr->BarTabs.size() >= 9);   // 9 = Scripts; despues vino la 10 (Animacion), tambien AL FINAL
            const bool icon = end && (pr->BarTabs[7]->icon == (int)IconType::constraint);
            // y las que los otros tests indexan por numero siguen donde estaban
            const bool old  = end && (pr->BarTabs[1]->icon == (int)IconType::object) &&
                                 (pr->BarTabs[6]->icon == (int)IconType::armature);
            printf("      [constab] A pestanias=%d (esperado >= 9) | icono de la 7 = constraint %s | 1 y 6 sin correrse %s\n",
                   (int)pr->BarTabs.size(), icon ? "OK" : "MAL", old ? "OK" : "MAL");
            if (!end || !icon || !old) ok = false;
            // sin la pestania no tiene sentido seguir: todo lo de abajo indexa BarTabs[7] y el
            // test moriria de un segfault en vez de contar que es lo que falta
            if (!end) {
                W3dConstraintPanel::Close(pr);
                DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
                err = "constab: no existe la pestania 7 (Constraints)"; return false;
            }
        }

        // --- B: quien la ve. Cualquier objeto 3D si; los 2D y el Script no; sin seleccion tampoco ---
        {
            W3dConstraintPanel::Stop(pr, cube, 7);
            const bool withMesh = pr->BarTabs[7]->visible && pr->activeTab == 7;
            W3dConstraintPanel::Stop(pr, light, 7);
            const bool withLight  = pr->BarTabs[7]->visible && pr->activeTab == 7;
            // parado en la 7 y pasando a un elemento 2D: la pestania desaparece y NO puede quedar
            // parado en la 1 (que para un 2D tampoco existe: seria el panel fantasma de palcard)
            W3dConstraintPanel::Stop(pr, cube, 7);
            ActiveObj = txt; pr->UpdateTabs();
            const bool with2D = !pr->BarTabs[7]->visible && pr->activeTab == 2;
            ActiveObj = pad; pr->activeTab = 7; pr->UpdateTabs();
            const bool withScript = !pr->BarTabs[7]->visible && pr->activeTab == 2;
            W3dConstraintPanel::Stop(pr, NULL, 7);
            const bool noNothing = !pr->BarTabs[7]->visible && pr->activeTab == 0;
            printf("      [constab] B visible: mesh %s luz %s | oculta: texto2D %s (cae a %d) script %s | sin seleccion %s (cae a %d)\n",
                   withMesh?"OK":"MAL", withLight?"OK":"MAL", with2D?"OK":"MAL", pr->activeTab,
                   withScript?"OK":"MAL", noNothing?"OK":"MAL", pr->activeTab);
            if (!withMesh || !withLight || !with2D || !withScript || !noNothing) ok = false;
        }

        // --- C: las tarjetas. La del stack SOLO en la 7; la del constraint SOLO con uno elegido ---
        {
            W3dConstraintPanel::Stop(pr, cube, 1);
            const bool outside = pr->propConstraints && !pr->propConstraints->visible &&
                               pr->propConstraintProps && !pr->propConstraintProps->visible;
            W3dConstraintPanel::Stop(pr, cube, 7);
            const bool stackEmpty = pr->propConstraints->visible && !pr->propConstraintProps->visible &&
                                    pr->propListConstraints->ListCount() == 0;
            printf("      [constab] C tarjetas fuera de la pestania %s | stack vacio: lista %s, 2da tarjeta oculta %s\n",
                   outside?"OK":"MAL", stackEmpty?"OK":"MAL", pr->propConstraintProps->visible?"MAL":"OK");
            if (!outside || !stackEmpty) ok = false;
        }

        // --- D: Add / Remove / Move por LA PUERTA de los botones, con su Ctrl+Z ---
        {
            // el "Add" del menu termina en UndoConstraintAdd (la puerta unica: deja paso de undo)
            UndoConstraintAdd(cube, W3dConstraintType::CopyLocation);
            pr->UpdateTabs();
            const bool one = (cube->ConstraintsCount() == 1 && cube->activeConstraint == 0 &&
                              pr->propListConstraints->ListCount() == 1 &&
                              pr->propListConstraints->ListName(0) == "Copy Location");
            PropListMeshParts* list = pr->propListConstraints;
            const bool rows1 = pr->propRowConstraint->buttons.size() == 1 && list->sideButtonsLeft &&
                list->SideEnabled(2) && !list->SideEnabled(0) && !list->SideEnabled(1);
            if (!one || !rows1) ok = false;

            UndoConstraintAdd(cube, W3dConstraintType::Billboard);
            pr->UpdateTabs();
            const unsigned int beBB = cube->constraints[1]->serial.v;
            const bool rows2 = list->SideEnabled(0) && !list->SideEnabled(1);
            if (!rows2) ok = false;

            const int top = W3dConstraintPanel::ListTop(pr);
            const int baseX = pr->x + pr->PosX + 2 * borderGS;
            pr->ClickIn(baseX + RowHeightGS / 2, top + RowHeightGS / 2);
            const bool uploaded = (cube->constraints[0]->serial.v == beBB && cube->activeConstraint == 0);
            printf("      [constab] D Move Up: el billboard queda primero y SIGUE elegido %s\n", uploaded?"OK":"MAL");
            if (!uploaded) ok = false;

            // Ctrl+Z del movimiento: vuelve el ORDEN y vuelve elegido el MISMO constraint. Se
            // comprueba por SERIAL y no por posicion: con la posicion, "volvio" seria cierto
            // aunque el Ctrl+Z hubiera devuelto la otra entrada al mismo lugar.
            UndoUndo();
            const bool returned = (cube->constraints[1]->serial.v == beBB && cube->activeConstraint == 1);
            printf("      [constab] D Ctrl+Z del Move: orden restaurado y elegido el mismo %s\n",
                   returned?"OK":"MAL");
            if (!returned) ok = false;

            pr->UpdateTabs();
            const int rowX = baseX + list->RowsXOffset() + IconSizeGS;
            const int rowY = top + borderGS + RowHeightGS / 2;
            const bool removed = pr->MenuContext(rowX, rowY) && W3dConstraintPanel::DeleteFromMenu() &&
                cube->ConstraintsCount() == 1 && cube->constraints[0]->serial.v == beBB;
            UndoUndo();
            const bool gaveBack = (cube->ConstraintsCount() == 2 &&
                                   cube->constraints[1]->serial.v == beBB &&
                                   cube->activeConstraint == 0);
            printf("      [constab] D Remove -> %d, Ctrl+Z -> %d con el MISMO serial y elegido %s\n",
                   removed?1:cube->ConstraintsCount(), cube->ConstraintsCount(), gaveBack?"OK":"MAL");
            if (!removed || !gaveBack) ok = false;
            pr->UpdateTabs();
            if (!pr->ListGrab(rowX, rowY)) ok = false;
            else {
                pr->ListGrabRelease(rowX, rowY, rowX, rowY);
                if (!W3dConstraintPanel::DeleteFromMenu() || cube->ConstraintsCount() != 1) ok = false;
                else UndoUndo();
            }
            pr->UpdateTabs();
            pr->focusInTabs = false;
            for (size_t i = 0; i < pr->GroupProperties.size(); ++i)
                if (pr->GroupProperties[i] == pr->propConstraints) pr->selectIndex = (int)i;
            pr->propConstraints->selectIndex = 0;
            if (!pr->MenuContextKeyboard() || !W3dConstraintPanel::DeleteFromMenu() || cube->ConstraintsCount() != 1) ok = false;
            else UndoUndo();
            pr->UpdateTabs();
            const int bh = list->sideBtn[2]->height;
            pr->ClickIn(baseX + RowHeightGS / 2, top - GlobalScale + 2 * (bh + gapGS) + bh / 2);
            if (!W3dConstraintPanel::DeleteFromMenu() || cube->ConstraintsCount() != 1) ok = false;
            else UndoUndo();
        }

        // --- E: el bindeo NO puede colgar de RefreshTargetProperties ---
        //     Se fuerza su early-out (target == ActiveObj) y se agrega un constraint SIN cambiar
        //     de objeto: solo UpdateTabs puede dejar la 2da tarjeta apuntando al nuevo.
        {
            pr->target = ActiveObj;                    // el early-out de RefreshTargetProperties
            UndoConstraintAdd(cube, W3dConstraintType::CopyRotation);
            W3dConstraint* newValue = cube->constraints[cube->activeConstraint];
            pr->UpdateTabs();
            const bool bind = pr->propConstraintProps->visible &&
                              W3dConstraintPanel::BoundA(pr->propConstraintActive, &newValue->active) &&
                              pr->propConstraintProps->name == newValue->name;
            printf("      [constab] E stack cambiado SIN cambiar de objeto: la 2da tarjeta sigue al nuevo ('%s') %s\n",
                   pr->propConstraintProps->name.c_str(), bind?"OK":"MAL (el bindeo quedo en RefreshTargetProperties)");
            if (!bind) ok = false;
        }

        // --- F: la lista SIGUE al objeto. Cambiar de objeto no puede dejar el stack del anterior ---
        {
            UndoConstraintAdd(light, W3dConstraintType::Billboard);
            W3dConstraintPanel::Stop(pr, light, 7);
            pr->Resize(300, 700);
            const bool own = (pr->propListConstraints->obj == (Object*)light &&
                               pr->propListConstraints->ListCount() == 1 &&
                               pr->propListConstraints->selectIndex == 0);
            printf("      [constab] F al pasar a la luz la lista muestra SU stack (%d entradas, fila %d) %s\n",
                   pr->propListConstraints->ListCount(), pr->propListConstraints->selectIndex, own?"OK":"MAL");
            if (!own) ok = false;
            // y fuera de la pestania la lista suelta el objeto (Resize mide TODOS los grupos,
            // visibles o no: dejarle el puntero seria leerlo despues de que lo borren)
            W3dConstraintPanel::Stop(pr, light, 1);
            const bool loose = (pr->propListConstraints->obj == NULL);
            printf("      [constab] F fuera de la pestania la lista suelta el objeto: %s\n", loose?"OK":"MAL");
            if (!loose) ok = false;
        }

        W3dConstraintPanel::Close(pr);
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
        if (!ok) { err = "constab: la pestania Constraints no se comporta como la de Modificadores"; return false; }
        printf("      [constab] OK (pestania 7 al final, visible para objetos 3D, stack con Add/Remove/Move + Ctrl+Z)\n");
        return true;
    }

    // ============================================================================
    //  constipos: QUE MUESTRA LA TARJETA "Constraint" SEGUN EL TIPO.
    //
    //  Copy Location y Copy Rotation tienen fuente y ejes; el Billboard tiene modo y ninguna
    //  de las dos cosas. Lo que NO aplica se OCULTA (value = NULL en PropBool/PropFloat,
    //  oculto = true en PropButton/PropLabel) y no de otra forma: es lo unico que mantiene
    //  coherentes el dibujo, el hit-test del mouse y el recorrido del teclado. Una fila
    //  "deshabilitada" pero presente sigue ocupando renglon y sigue siendo navegable.
    //
    //  Y el texto del boton "Source" se refresca POR FRAME: cuando borran el objeto fuente, la
    //  puerta de refs deja el puntero en NULL y el boton tiene que pasar a decir "None" solo.
    // ============================================================================
    // ============================================================================
    //  consejes: LOS CHECKBOX Copy X/Y/Z APUNTAN AL EJE QUE DICE EL PANEL, NO AL INTERNO.
    //
    //  probando el .deb: "el copiar X, Y y Z estan al revez. apreto
    //  copiar Z y copia el Y. y el Y es el Z".
    //  La causa: el panel muestra la POSICION en Z-ARRIBA (el campo "Y" de la tarjeta
    //  Transform apunta a pos.z y el "Z" a pos.y; ver BuildGroups), y desde el 2026-11-11
    //  tambien la ROTACION y la ESCALA. Lo que este test fija:
    //     Copy LOCATION  -> "Copy Y" enmascara axisZ y "Copy Z" enmascara axisY
    //     Copy ROTATION  -> igual (antes iban derecho, cuando la rotacion se mostraba derecha)
    //  Se compara contra la tarjeta Transform EN VIVO (no contra una constante escrita a
    //  mano): si algun dia se unifica el criterio de display, este test acompania solo.
    // ============================================================================
    if (cmd == "consaxes") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        AddCube();
        Object* o = ActiveObj;
        if (!o) { err = "consaxes: no se creo el cubo"; return false; }

        Properties* pr = W3dConstraintPanel::Open();

        // A) PRECONDICION: la tarjeta Transform muestra la posicion en Z-arriba. Si esto deja de
        //    ser cierto, el cruce de abajo sobra y el test tiene que avisarlo, no taparlo.
        W3dConstraintPanel::Stop(pr, o, 1);
        pr->RefreshTargetProperties();   // es la que bindea la tarjeta Transform al objeto activo
        PropFloat* fY = static_cast<PropFloat*>(pr->propTransform->properties[1]);
        PropFloat* fZ = static_cast<PropFloat*>(pr->propTransform->properties[2]);
        const bool displayZup = (fY->value == &o->pos.z && fZ->value == &o->pos.y);
        printf("      [consejes] A el panel muestra la posicion Z-arriba (campo \"Y\" -> pos.z): %s\n",
               displayZup ? "SI" : "NO");
        if (!displayZup) {
            printf("      [consejes]   (si el panel dejo de cruzar Y/Z, hay que sacar el cruce de los checkbox)\n");
            ok = false;
        }

        // B) COPY LOCATION: "Copy Y" tiene que ir a axisZ y "Copy Z" a axisY
        W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
        cl->sourceType = W3dConstraintSource::View;
        o->constraints.push_back(cl);
        o->activeConstraint = 0;
        W3dConstraintPanel::Stop(pr, o, 7);
        const bool locOK = (pr->propConstraintAxisX->value == &cl->axisX &&
                            pr->propConstraintAxisY->value == &cl->axisZ &&
                            pr->propConstraintAxisZ->value == &cl->axisY);
        printf("      [consejes] B Copy Location: X->ejeX %d | Y->ejeZ %d | Z->ejeY %d %s\n",
               pr->propConstraintAxisX->value == &cl->axisX ? 1 : 0,
               pr->propConstraintAxisY->value == &cl->axisZ ? 1 : 0,
               pr->propConstraintAxisZ->value == &cl->axisY ? 1 : 0, locOK ? "OK" : "MAL");
        if (!locOK) ok = false;

        // B2) LA PRUEBA DE VERDAD: destildar SOLO el checkbox "Z" del panel tiene que dejar de
        //     copiar el eje VERTICAL de la pantalla, que en el motor es pos.y.
        cl->axisX = cl->axisY = cl->axisZ = true;
        *pr->propConstraintAxisZ->value = false;             // el usuario destilda "Copy Z"
        const bool uncheckedY = (!cl->axisY && cl->axisX && cl->axisZ);
        printf("      [consejes] B2 destildar \"Copy Z\" apaga el eje interno Y: %s\n", uncheckedY ? "OK" : "MAL");
        if (!uncheckedY) ok = false;

        // C) COPY ROTATION: desde el 2026-11-11 la rotacion TAMBIEN se muestra Z-arriba -> cruzados como la posicion
        W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
        cr->sourceType = W3dConstraintSource::View;
        o->constraints.push_back(cr);
        o->activeConstraint = 1;
        pr->UpdateTabs();
        const bool rotOK = (pr->propConstraintAxisX->value == &cr->axisX &&
                            pr->propConstraintAxisY->value == &cr->axisZ &&
                            pr->propConstraintAxisZ->value == &cr->axisY);
        printf("      [consejes] C Copy Rotation: Y y Z cruzados (Z-arriba) %s\n", rotOK ? "OK" : "MAL");
        if (!rotOK) ok = false;

        W3dConstraintPanel::Close(pr);
        if (!ok) { err = "consaxes: los checkbox de eje no coinciden con lo que muestra el panel"; return false; }
        printf("      [consejes] OK\n");
        return true;
    }

    if (cmd == "constypes") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        Mesh* guide = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); guide->SetNameObj("Guia");
        Mesh* seg   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); seg->SetNameObj("Seguidor");
        Mesh* child = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); child->SetNameObj("Hijo");
        W3dConstraintEsc::Hang(child, seg);

        Properties* pr = W3dConstraintPanel::Open();
        W3dConstraintPanel::Stop(pr, seg, 7);

        // --- A: LA TABLA. Por cada tipo, que fila se ve y cual no ---
        {
            struct Row { const char* name; bool copy; bool bb; };
            const Row expected[3] = { { "Copy Location", true, false },
                                       { "Copy Rotation", true, false },
                                       { "Billboard",     false, true } };
            const int types[3] = { W3dConstraintType::CopyLocation,
                                   W3dConstraintType::CopyRotation,
                                   W3dConstraintType::Billboard };
            for (int t = 0; t < 3; t++) {
                // un stack de UNO por vuelta: el activo es el que acabamos de agregar
                while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
                UndoConstraintAdd(seg, types[t]);
                pr->UpdateTabs();
                W3dConstraint* c = seg->constraints[0];
                // Enabled e Influence: en los TRES. Y bindeados al campo real del constraint
                const bool common = (pr->propConstraintActive->value == &c->active) &&
                                     (pr->propConstraintInfluence->value == &c->influence);
                // Source y los 3 ejes: solo en los Copy*
                const bool source = (pr->propConstraintSource->hidden != expected[t].copy);
                const bool axes   = ((pr->propConstraintAxisX->value != NULL) == expected[t].copy) &&
                                    ((pr->propConstraintAxisY->value != NULL) == expected[t].copy) &&
                                    ((pr->propConstraintAxisZ->value != NULL) == expected[t].copy);
                // Mode: solo en el billboard
                const bool mode = (pr->propConstraintBBMode->hidden != expected[t].bb);
                printf("      [constipos] A %-13s: Enabled+Influence %s | Source %s | Copy X/Y/Z %s | Mode %s\n",
                       expected[t].name, common?"OK":"MAL", source?"OK":"MAL", axes?"OK":"MAL", mode?"OK":"MAL");
                if (!common || !source || !axes || !mode) ok = false;
            }
        }

        // --- B: el desplegable de Source. Lo que se puede elegir y lo que dice el boton ---
        {
            while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
            UndoConstraintAdd(seg, W3dConstraintType::CopyLocation);
            W3dConstraint* c = seg->constraints[0];
            pr->UpdateTabs();
            // recien agregado no tiene fuente: el boton dice "None" y sale el aviso
            const bool starts = (pr->propConstraintSource->button->text == std::string(T("None"))) &&
                                 !pr->propConstraintNoticeSource->hidden;
            printf("      [constipos] B sin fuente: boton '%s' + aviso visible %s\n",
                   pr->propConstraintSource->button->text.c_str(), starts?"OK":"MAL");
            if (!starts) ok = false;

            // la opcion "la vista" es un TIPO de fuente, no un puntero: el boton lo dice y el
            // aviso de "sin fuente" NO sale (una vista siempre esta)
            c->sourceType = W3dConstraintSource::View; c->sourceObj = NULL; c->sourceName.clear();
            pr->UpdateTabs();
            const bool curView = (pr->propConstraintSource->button->text == std::string(T("View"))) &&
                               pr->propConstraintNoticeSource->hidden;
            printf("      [constipos] B fuente = la vista: boton '%s' sin aviso %s\n",
                   pr->propConstraintSource->button->text.c_str(), curView?"OK":"MAL");
            if (!curView) ok = false;

            // un objeto: el boton muestra su nombre
            c->sourceType = W3dConstraintSource::Object; c->sourceObj = guide; c->sourceName = guide->name;
            pr->UpdateTabs();
            const bool withObj = (pr->propConstraintSource->button->text == "Guia") && pr->propConstraintNoticeSource->hidden;
            printf("      [constipos] B fuente = 'Guia': boton '%s' %s\n",
                   pr->propConstraintSource->button->text.c_str(), withObj?"OK":"MAL");
            if (!withObj) ok = false;

            // --- borrar el objeto fuente. La puerta de refs deja el
            //     puntero (y el nombre) en NULL y el boton pasa a decir "None" SOLO, por frame.
            DtDelete(guide);
            W3dConstraintPanel::Stop(pr, seg, 7);
            const bool isShort = (c->sourceObj == NULL) &&
                               (pr->propConstraintSource->button->text == std::string(T("None"))) &&
                               !pr->propConstraintNoticeSource->hidden;
            printf("      [constipos] B borrado el objeto fuente: puntero=%s boton '%s' + aviso %s\n",
                   c->sourceObj ? "SIGUE (MAL)" : "NULL", pr->propConstraintSource->button->text.c_str(),
                   isShort?"OK":"MAL (el boton no se refresca por frame)");
            if (!isShort) ok = false;
            UndoUndo(); // devolver la guia a la escena (el resto del test la usa como candidata)
            W3dConstraintPanel::Stop(pr, seg, 7);
        }

        // --- C: el desplegable EXCLUYE al propio objeto y a sus DESCENDIENTES (1ra barrera de ciclos) ---
        {
            // se recolecta con la MISMA funcion que arma el menu: un cubo 'Nieto' colgado del hijo
            // tampoco puede aparecer (si apareciera, elegirlo armaria un ciclo padre-hijo)
            Mesh* grandchild = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); grandchild->SetNameObj("Nieto");
            W3dConstraintEsc::Hang(grandchild, child);
            W3dConstraintPanel::Stop(pr, seg, 7);  // crear un objeto lo deja ACTIVO: volver al Seguidor
            pr->propConstraintSource->action();   // abre el menu de verdad: recolecta los candidatos
            bool hasOwn = false, hasChild = false, hasGrandchild = false, hasGuide = false, hasView = false;
            if (!OpenMenu) { err = "constypes: el boton Source no abrio el desplegable"; return false; }
            for (size_t i = 0; i < OpenMenu->items.size(); i++) {
                const std::string& t = OpenMenu->items[i]->text;
                if (t == "Seguidor") hasOwn = true;
                if (t == "Hijo")     hasChild = true;
                if (t == "Nieto")    hasGrandchild = true;
                if (t == "Guia")     hasGuide = true;
                if (t == std::string(T("View"))) hasView = true;
            }
            if (!hasView) { ok = false; printf("      [constipos] C falta la opcion 'la vista' en el desplegable MAL\n"); }
            OpenMenu->Close(); OpenMenu = NULL;
            printf("      [constipos] C candidatos: propio %s | hijo %s | nieto %s | ajeno ('Guia') %s\n",
                   hasOwn?"APARECE (MAL)":"fuera OK", hasChild?"APARECE (MAL)":"fuera OK",
                   hasGrandchild?"APARECE (MAL)":"fuera OK", hasGuide?"aparece OK":"FALTA (MAL)");
            if (hasOwn || hasChild || hasGrandchild || !hasGuide) ok = false;
        }

        // --- D: el billboard. Modo (2 opciones) + el aviso del giro de 180 ---
        {
            while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
            UndoConstraintAdd(seg, W3dConstraintType::Billboard);
            W3dConstraint* c = seg->constraints[0];
            pr->UpdateTabs();
            // por defecto es "tipo arbol" (yaw sin pitch) y a influencia 100 no hay aviso
            const bool tree = !c->bbPitch && pr->propConstraintNoticeBB->hidden;
            const std::string txtTree = pr->propConstraintBBMode->button->text;
            // el modo "mira a la camara" prende el pitch (y de paso normaliza el yaw)
            c->bbYaw = false; c->bbPitch = false;   // estado que un archivo a mano podria traer
            pr->propConstraintBBMode->action();     // abre el menu de modos
            if (!OpenMenu) { err = "constypes: el boton Mode no abrio el desplegable"; return false; }
            OpenMenu->Run(1);               // "mira a la camara"
            OpenMenu->Close(); OpenMenu = NULL;
            pr->UpdateTabs();
            const bool looks = (c->bbYaw && c->bbPitch) && (pr->propConstraintBBMode->button->text != txtTree);
            printf("      [constipos] D modo: por defecto '%s' | elegir 'mira a la camara' -> yaw=%d pitch=%d, boton '%s' %s\n",
                   txtTree.c_str(), c->bbYaw?1:0, c->bbPitch?1:0,
                   pr->propConstraintBBMode->button->text.c_str(), (tree && looks)?"OK":"MAL");
            if (!tree || !looks) ok = false;

            // el aviso del giro de 180 sale SOLO con influencia intermedia
            c->influence = 50.0f; pr->UpdateTabs();
            const bool notifies = !pr->propConstraintNoticeBB->hidden;
            c->influence = 100.0f; pr->UpdateTabs();
            const bool silences = pr->propConstraintNoticeBB->hidden;
            printf("      [constipos] D aviso del giro de 180: con 50%% %s | con 100%% %s\n",
                   notifies?"sale OK":"NO SALE (MAL)", silences?"no sale OK":"SALE (MAL)");
            if (!notifies || !silences) ok = false;
        }

        // --- E: Influence es 0..100 CON el "%" y clampea (viene de un campo tipeable) ---
        {
            W3dConstraint* c = seg->constraints[0];
            const bool unit = (pr->propConstraintInfluence->unit == "%");
            pr->propConstraintInfluence->Set(250.0f); const float height = c->influence;
            pr->propConstraintInfluence->Set(-40.0f); const float under = c->influence;
            printf("      [constipos] E unidad '%s' | 250 -> %.1f | -40 -> %.1f %s\n",
                   pr->propConstraintInfluence->unit.c_str(), height, under,
                   (unit && height == 100.0f && under == 0.0f) ? "OK" : "MAL");
            if (!unit || height != 100.0f || under != 0.0f) ok = false;
        }

        // --- F: EL AVISO DE "SIN EJES". Destildar Copy X/Y/Z apaga el constraint (W3dConstraintEffective,
        //     Objects.cpp: "sin ejes no copia nada") y hasta ahora no lo decia NADIE: la entrada
        //     seguia en la lista, con el ojito prendido y la influencia al 100, sin hacer nada.
        {
            const int types[2]  = { W3dConstraintType::CopyLocation, W3dConstraintType::CopyRotation };
            const char* name[2] = { "Copy Location", "Copy Rotation" };
            for (int t = 0; t < 2; t++) {
                while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
                UndoConstraintAdd(seg, types[t]);
                W3dConstraint* c = seg->constraints[0];
                c->sourceType = W3dConstraintSource::View;   // con fuente: el UNICO motivo que queda son los ejes
                pr->UpdateTabs();
                const bool withAxes = pr->propConstraintNoticeAxes && pr->propConstraintNoticeAxes->hidden;  // arranca con los 3
                c->axisX = c->axisY = c->axisZ = false;
                pr->UpdateTabs();
                const bool noAxes = pr->propConstraintNoticeAxes && !pr->propConstraintNoticeAxes->hidden;
                c->axisY = true;   // con UNO alcanza para que copie algo
                pr->UpdateTabs();
                const bool oneOnly = pr->propConstraintNoticeAxes && pr->propConstraintNoticeAxes->hidden;
                printf("      [constipos] F %-13s aviso de 'sin ejes': con los 3 %s | con ninguno %s | con 1 %s\n",
                       name[t], withAxes?"no sale OK":"SALE (MAL)", noAxes?"sale OK":"NO SALE (MAL)",
                       oneOnly?"no sale OK":"SALE (MAL)");
                if (!withAxes || !noAxes || !oneOnly) ok = false;
            }
            // y en el BILLBOARD no sale nunca: no tiene ejes que tildar (sus bools son otros)
            while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
            UndoConstraintAdd(seg, W3dConstraintType::Billboard);
            pr->UpdateTabs();
            const bool bb = pr->propConstraintNoticeAxes && pr->propConstraintNoticeAxes->hidden;
            printf("      [constipos] F en el Billboard el aviso de 'sin ejes' %s\n", bb?"no sale OK":"SALE (MAL)");
            if (!bb) ok = false;
        }

        // --- G: EL CANDIDATO DEL MENU "Source" SE VALIDA ANTES DE USARLO.
        //     La lista de candidatos se llena al ABRIR el menu y se lee al ELEGIR una fila: son
        //     dos frames distintos, y en el medio guarda Object* crudos que no pasan por la
        //     puerta de refs. Si el objeto se fue de la escena, elegirlo NO puede escribirlo
        //     como fuente (seria una fuente detachada, y con un borrado de verdad, memoria
        //     liberada). Se fuerza el hueco a mano: menu abierto -> borrar -> elegir.
        {
            while (seg->ConstraintsCount()) UndoConstraintRemove(seg);
            UndoConstraintAdd(seg, W3dConstraintType::CopyLocation);
            W3dConstraint* c = seg->constraints[0];
            W3dConstraintPanel::Stop(pr, seg, 7);
            pr->propConstraintSource->action();          // abre el menu DE VERDAD: recolecta los candidatos
            if (!OpenMenu) { err = "constypes: el boton Source no abrio el desplegable (G)"; return false; }
            int idGuide = -1;
            for (size_t i = 0; i < OpenMenu->items.size(); i++)
                if (OpenMenu->items[i]->text == "Guia") idGuide = OpenMenu->items[i]->id;
            if (idGuide < 0) { err = "constypes: 'Guia' no esta entre los candidatos del Source (G)"; return false; }
            DtDelete(guide);                       // el objeto se va CON el menu abierto
            // borrar mueve la seleccion: se devuelve el panel al Seguidor, o el elegir de abajo
            // no llegaria ni a mirar el candidato y el test pasaria sin probar nada
            W3dConstraintPanel::Stop(pr, seg, 7);
            seg->SetActiveConstraint(0);
            const bool built = (ActiveObj == (Object*)seg && seg->activeConstraint == 0);
            OpenMenu->Run(idGuide);        // y recien ahi se elige
            OpenMenu->Close(); OpenMenu = NULL;
            const bool sane = (c->sourceObj == NULL) && c->sourceName.empty();
            printf("      [constipos] G elegir un candidato que ya se fue de la escena: armado %s | fuenteObj=%s name='%s' %s\n",
                   built ? "OK" : "MAL (el test no probaria nada)",
                   c->sourceObj ? "APUNTA (MAL)" : "NULL", c->sourceName.c_str(),
                   sane ? "OK" : "<-- MAL (el menu escribio un objeto que no esta en la escena)");
            if (!sane || !built) ok = false;
            UndoUndo();                       // devolver la guia
            W3dConstraintPanel::Stop(pr, seg, 7);
        }

        W3dConstraintPanel::Close(pr);
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
        if (!ok) { err = "constypes: la tarjeta del constraint no muestra lo que corresponde a su tipo"; return false; }
        printf("      [constipos] OK (cada tipo muestra lo suyo, el Source se refresca solo y el ciclo padre-hijo no se puede elegir)\n");
        return true;
    }

    // ============================================================================
    //  conslistanomesh : LA LISTA DEL STACK CON UN OBJETO QUE NO ES UNA MALLA.
    //
    //  Los constraints los tiene CUALQUIER objeto (Objects.h), pero el componente de lista que
    //  reusa la tarjeta nacio para las listas de la Mesh y lleva un Mesh* adentro. El atajo
    //  evidente -propListConstraints->mesh = (Mesh*)ActiveObj- COMPILA y anda de casualidad con
    //  una malla: con una luz, una camara o una coleccion es un downcast invalido y la lista
    //  lee campos que en ese objeto no existen (basura, o directamente fuera del bloque).
    //  Por eso la lista tiene un Object* propio y su modo propio. Este test es el que no deja
    //  volver al atajo: pide que la lista de una LUZ muestre sus constraints Y que el campo
    //  'mesh' siga en NULL.
    // ============================================================================
    if (cmd == "conslistnomesh") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        Light*      light = Light::Create(NULL, 1.0f, 2.0f, 3.0f); light->SetNameObj("Luz");
        Camera*     cam   = new Camera(NULL, Vector3(0,0,5), Vector3(0,0,0)); cam->SetNameObj("Cam");
        Collection* col   = new Collection(NULL, Vector3(0,0,0)); col->SetNameObj("Grupo");

        Properties* pr = W3dConstraintPanel::Open();

        struct Case { const char* name; Object* o; };
        Case cases[3] = { { "light", (Object*)light }, { "camera", (Object*)cam }, { "collection", (Object*)col } };
        for (int i = 0; i < 3; i++) {
            Object* o = cases[i].o;
            UndoConstraintAdd(o, W3dConstraintType::Billboard);
            UndoConstraintAdd(o, W3dConstraintType::CopyLocation);
            W3dConstraintPanel::Stop(pr, o, 7);
            pr->Resize(300, 700);   // el camino real: mide la lista (y ahi es donde leeria basura)

            const bool byObj  = (pr->propListConstraints->obj == o);
            // *** LA prueba del downcast: si alguien vuelve a meter el objeto por 'mesh', esto cae ***
            const bool noMesh = (pr->propListConstraints->mesh == NULL);
            const bool count  = (pr->propListConstraints->ListCount() == 2);
            const bool names  = (pr->propListConstraints->ListName(0) == "Billboard" &&
                                  pr->propListConstraints->ListName(1) == "Copy Location");
            // y elegir una fila escribe el activo DEL OBJETO (no el de ninguna malla)
            pr->propListConstraints->ListSelect(0);
            const bool picked = (o->activeConstraint == 0);
            pr->propListConstraints->ListSelect(1);
            const bool picked2 = (o->activeConstraint == 1);
            // fuera de rango no puede dejar un indice invalido (el accesor clampea a -1)
            pr->propListConstraints->ListSelect(7);
            const bool clamp = (o->activeConstraint == -1);
            pr->propListConstraints->ListSelect(1);

            printf("      [conslistanomesh] %-10s obj %s | mesh en NULL %s | %d entradas %s | nombres %s | elegir %s | fuera de rango %s\n",
                   cases[i].name, byObj?"OK":"MAL", noMesh?"OK":"MAL (DOWNCAST)",
                   pr->propListConstraints->ListCount(), count?"OK":"MAL",
                   names?"OK":"MAL", (picked && picked2)?"OK":"MAL", clamp?"OK":"MAL");
            if (!byObj || !noMesh || !count || !names || !picked || !picked2 || !clamp) ok = false;
        }

        // y la tarjeta del constraint elegido tambien anda con un objeto que no es malla
        {
            W3dConstraintPanel::Stop(pr, (Object*)light, 7);
            W3dConstraint* c = light->constraints[light->activeConstraint];
            const bool card = pr->propConstraintProps->visible &&
                                 (pr->propConstraintActive->value == &c->active) &&
                                 (pr->propConstraintInfluence->value == &c->influence);
            printf("      [conslistanomesh] la 2da tarjeta se bindea al constraint de la LUZ: %s\n", card?"OK":"MAL");
            if (!card) ok = false;
        }

        W3dConstraintPanel::Close(pr);
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
        if (!ok) { err = "conslistnomesh: la lista del stack no funciona con objetos que no son mallas"; return false; }
        printf("      [conslistanomesh] OK (luz, camara y coleccion listan su stack sin pasar por Mesh*)\n");
        return true;
    }

    handled = false;
    return false;
}
