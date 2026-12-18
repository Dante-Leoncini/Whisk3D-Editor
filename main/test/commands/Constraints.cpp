#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "WhiskUI/core/UI.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/WeightPaint.h"
#include "edit/BoneEdit.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PoseTransform.h"
#include "importers/import_obj.h"
#include "objects/Instance.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "ConstraintChecks.h"
#include "test/W3dScript.h"
#include "base/W3dNoNearFar.h"

bool ScriptConstraintsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  consdato : LA ESTRUCTURA DE DATOS DEL CONSTRAINT (objects/W3dConstraint.h).
    //  El Core es C++03 ESTRICTO: no hay inicializadores de miembro en la clase, asi que
    //  cada campo del constraint depende de que el ctor se acuerde de ponerlo en su lista.
    //  Olvidarse de uno no da ni un warning y el sintoma llega lejos: 'influencia' con
    //  basura del stack hace que el objeto aparezca a medio camino de su fuente, y un
    //  bbYaw/bbPitch sin inicializar da un billboard que se inclina o no segun el dia.
    //  Chequea tambien que el stack no toca la transform (los constraints NO posan campos)
    //  y los accesores que usa el panel sin ver la clase.
    // ============================================================================
    if (cmd == "consdata") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Base");
        Mesh* clean = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        clean->SetNameObj("SinConstraints");

        // la transform de ANTES: el stack no la puede tocar nunca
        const Vector3 pos0 = m->pos, sca0 = m->scale, eul0 = m->rotEuler;
        const Quaternion rot0 = m->Rot();

        // --- A: un objeto nace SIN constraints y los accesores lo dicen ---
        {
            const bool empty = (m->ConstraintsCount() == 0 && clean->ConstraintsCount() == 0 &&
                                m->activeConstraint == -1 && m->ConstraintName(0).empty());
            printf("      [consdato] A recien creado: count=%d activo=%d %s\n",
                   m->ConstraintsCount(), m->activeConstraint, empty ? "OK" : "<-- MAL");
            if (!empty) ok = false;
        }

        m->constraints.push_back(new W3dConstraint(W3dConstraintType::Billboard));
        m->constraints.push_back(new W3dConstraint(W3dConstraintType::CopyLocation));
        m->constraints.push_back(new W3dConstraint(W3dConstraintType::CopyRotation));
        W3dConstraint* bb = m->constraints[0];
        W3dConstraint* cl = m->constraints[1];
        W3dConstraint* cr = m->constraints[2];

        // --- B: count + nombre por defecto de cada tipo ---
        {
            const bool name = (m->ConstraintsCount() == 3 &&
                              m->ConstraintName(0) == "Billboard" &&
                              m->ConstraintName(1) == "Copy Location" &&
                              m->ConstraintName(2) == "Copy Rotation" &&
                              m->ConstraintName(3).empty() && m->ConstraintName(-1).empty());
            printf("      [consdato] B count=%d nombres=\"%s\" \"%s\" \"%s\" %s\n",
                   m->ConstraintsCount(), m->ConstraintName(0).c_str(),
                   m->ConstraintName(1).c_str(), m->ConstraintName(2).c_str(),
                   name ? "OK" : "<-- MAL");
            if (!name) ok = false;
        }

        // --- C: LOS DEFAULTS (esto es lo que se cae si el ctor se olvida de un campo) ---
        {
            std::string bad;
            for (int i = 0; i < 3; i++) {
                W3dConstraint* c = m->constraints[i];
                if (!c->active)                       bad += " activo";
                if (c->influence != 100.0f)          bad += " influencia";
                if (c->Weight() != 1.0f)                bad += " Peso";
                if (c->sourceType != W3dConstraintSource::Object) bad += " fuenteTipo";
                if (c->sourceObj != NULL)             bad += " fuenteObj";
                if (!c->sourceName.empty())         bad += " fuenteNombre";
                if (!c->axisX || !c->axisY || !c->axisZ) bad += " ejes";
                if (!c->bbYaw || c->bbPitch)          bad += " bbYaw/bbPitch";
                if (c->noticeCycle)                    bad += " avisoCiclo";
            }
            const bool types = (bb->type == W3dConstraintType::Billboard &&
                                cl->type == W3dConstraintType::CopyLocation &&
                                cr->type == W3dConstraintType::CopyRotation);
            if (!types) bad += " tipo";
            printf("      [consdato] C defaults del ctor: %s\n",
                   bad.empty() ? "todos OK" : ("<-- MAL, campos sin inicializar:" + bad).c_str());
            if (!bad.empty()) ok = false;
        }

        // --- D: el SERIAL es identidad: nunca 0, nunca repetido, y una COPIA nace con otro ---
        {
            const bool distinct = (bb->serial.v && cl->serial.v && cr->serial.v &&
                                    bb->serial.v != cl->serial.v && cl->serial.v != cr->serial.v &&
                                    bb->serial.v != cr->serial.v);
            W3dConstraint copy(*bb);                 // el copy-ctor IMPLICITO: otro constraint
            const bool newCopy = (copy.serial.v != bb->serial.v && copy.serial.v != 0);
            printf("      [consdato] D seriales %u/%u/%u distintos=%s  copia=%u nueva=%s\n",
                   bb->serial.v, cl->serial.v, cr->serial.v, distinct ? "si" : "NO",
                   copy.serial.v, newCopy ? "si" : "NO");
            if (!distinct || !newCopy) ok = false;
        }

        // --- E: Weight() clampea EXACTO en los dos extremos (viene de un campo editable) ---
        {
            cl->influence = 0.0f;      const bool p0  = (cl->Weight() == 0.0f);
            cl->influence = 100.0f;    const bool p1  = (cl->Weight() == 1.0f);
            cl->influence = 50.0f;     const bool p50 = (fabsf(cl->Weight() - 0.5f) < 0.0001f);
            cl->influence = -5.0f;     const bool pn  = (cl->Weight() == 0.0f);
            cl->influence = 900.0f;    const bool pm  = (cl->Weight() == 1.0f);
            printf("      [consdato] E Peso(): 0->%s 100->%s 50->%s -5->%s 900->%s\n",
                   p0 ? "0" : "MAL", p1 ? "1" : "MAL", p50 ? "0.5" : "MAL",
                   pn ? "0" : "MAL", pm ? "1" : "MAL");
            if (!p0 || !p1 || !p50 || !pn || !pm) ok = false;
        }

        // --- F: Normalize() deja lo que viene del archivo en un estado representable ---
        {
            cl->influence = 900.0f;  cl->Normalize();  const bool height = (cl->influence == 100.0f);
            cl->influence = -7.0f;   cl->Normalize();  const bool under = (cl->influence == 0.0f);
            cl->influence = 100.0f;
            bb->bbYaw = false; bb->bbPitch = false; bb->Normalize();
            const bool bill = (bb->bbYaw && !bb->bbPitch);   // un billboard que no hace nada no existe
            cr->bbYaw = false; cr->bbPitch = false; cr->Normalize();
            const bool onlyBill = (!cr->bbYaw && !cr->bbPitch); // no es Billboard: no se toca
            printf("      [consdato] F Normalizar: 900->%s -7->%s billboard sin modos->%s no-billboard intacto=%s\n",
                   height ? "100" : "MAL", under ? "0" : "MAL", bill ? "yaw" : "MAL",
                   onlyBill ? "si" : "NO");
            if (!height || !under || !bill || !onlyBill) ok = false;
        }

        // --- G: SetActiveConstraint NO se sale de la lista (el panel indexa con esto) ---
        {
            m->SetActiveConstraint(1);   const bool a1 = (m->activeConstraint == 1);
            m->SetActiveConstraint(3);   const bool af = (m->activeConstraint == -1);
            m->SetActiveConstraint(2);   const bool a2 = (m->activeConstraint == 2);
            m->SetActiveConstraint(-4);  const bool an = (m->activeConstraint == -1);
            printf("      [consdato] G SetConstraintActivo 1->%s 3(fuera)->%s 2->%s -4->%s\n",
                   a1 ? "1" : "MAL", af ? "-1" : "MAL", a2 ? "2" : "MAL", an ? "-1" : "MAL");
            if (!a1 || !af || !a2 || !an) ok = false;
        }

        // --- H: ConstraintBySerial (por donde entra el undo, nunca por indice) ---
        {
            const bool found = (m->ConstraintBySerial(bb->serial.v) == bb &&
                                   m->ConstraintBySerial(cr->serial.v) == cr);
            const bool zero = (m->ConstraintBySerial(0) == NULL);            // 0 = "no es un constraint"
            const bool foreign = (clean->ConstraintBySerial(bb->serial.v) == NULL); // es de OTRO objeto
            printf("      [consdato] H ConstraintPorSerial: encuentra=%s serial 0->NULL=%s de otro objeto->NULL=%s\n",
                   found ? "si" : "NO", zero ? "si" : "NO", foreign ? "si" : "NO");
            if (!found || !zero || !foreign) ok = false;
        }

        // --- I: la transform del objeto no se movio un pelo ---
        {
            const bool still = (m->pos.x == pos0.x && m->pos.y == pos0.y && m->pos.z == pos0.z &&
                                 m->scale.x == sca0.x && m->scale.y == sca0.y && m->scale.z == sca0.z &&
                                 m->rotEuler.x == eul0.x && m->rotEuler.y == eul0.y && m->rotEuler.z == eul0.z &&
                                 m->Rot().x == rot0.x && m->Rot().y == rot0.y &&
                                 m->Rot().z == rot0.z && m->Rot().w == rot0.w);
            printf("      [consdato] I pos/rot/rotEuler/scale sin tocar: %s\n", still ? "OK" : "<-- MAL");
            if (!still) ok = false;
        }

        if (!ok) { err = "consdata: la estructura del constraint no cumple sus defaults/invariantes"; return false; }
        printf("      [consdato] OK (defaults del ctor, seriales, Peso/Normalizar, accesores y transform intacta)\n");
        return true;
    }

    // ============================================================================
    //  consnull : SI SE BORRA EL OBJETO FUENTE, EL CONSTRAINT QUEDA EN NULL.
    //  Los constraints se guardan un Object* igual que la familia Target, asi que entran
    //  por la MISMA puerta generica (Object::RefsObject/RefObject, Objects.h) y el borrado
    //  los suelta solo. Pero la puerta era VIRTUAL y cinco clases la overrideaban: una
    //  Instance decia "tengo 1 ref" y con eso TAPABA las refs de constraints de su base,
    //  en silencio -> puntero colgado al objeto liberado (el panel dibuja el nombre de la
    //  fuente por frame: crash o, peor, el nombre de otro objeto reciclado en la direccion).
    //  Por eso la puerta se partio: la de arriba RUTEA y no es virtual, las subclases
    //  overridean OwnRefs/OwnRef/... y el bloque de constraints ya no se puede tapar.
    //  Este test cubre las tres formas: objeto pelado (0 refs propias), Instance (1) y
    //  Camera con riel (2), que es la que prueba la aritmetica del corrimiento.
    // ============================================================================
    if (cmd == "consnull") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        // la curva del riel de la camara (el segundo puntero PROPIO de la Camera)
        const std::string curvePath = W3dDebugFile("consnull_curva.txt");
        { FILE* fc = fopen(curvePath.c_str(), "w");
          if (!fc) { err = "consnull: no pude escribir " + curvePath; return false; }
          fputs("count 3\np 0 0 0\np 1 0 0\np 2 1 0\n", fc); fclose(fc); }

        Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        source->SetNameObj("Fuente");
        Curve* cv = new Curve(NULL);
        if (!cv->LoadFromFile(curvePath)) { err = "consnull: no cargo la curva de prueba"; return false; }
        cv->SetNameObj("RielCurva");

        // los tres duenios de constraints, con 0 / 1 / 2 refs PROPIAS
        Mesh* bare = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        bare->SetNameObj("Pelado");
        Instance* inst = new Instance(NULL, source); inst->SetNameObj("Copia");
        inst->SetTarget("Fuente"); inst->ReloadTarget(inst);
        Camera* cam = new Camera(NULL, Vector3(0,0,5), Vector3(0,0,0)); cam->SetNameObj("Cam");
        cam->SetTarget("Fuente"); cam->ReloadTarget(cam);
        cam->SetRail("RielCurva");  cam->ReloadRail(cam);

        // helper: colgarle un constraint ligado a 'Fuente' por el camino que usa el panel
        struct CnHelp {
            static W3dConstraint* Hang(Object* owner, int type, Object* f) {
                W3dConstraint* c = new W3dConstraint(type);
                c->sourceObj = f;
                c->sourceName = f ? f->name : std::string();
                owner->constraints.push_back(c);
                return c;
            }
            static bool Loose(const W3dConstraint* c) { return c && c->sourceObj == NULL && c->sourceName.empty(); }
            static bool Placed(const W3dConstraint* c, const Object* q) { return c && c->sourceObj == q && c->sourceName == "Fuente"; }
        };
        W3dConstraint* cP  = CnHelp::Hang(bare, W3dConstraintType::CopyLocation, source);
        W3dConstraint* cI0 = CnHelp::Hang(inst,   W3dConstraintType::CopyLocation, source);
        W3dConstraint* cI1 = CnHelp::Hang(inst,   W3dConstraintType::CopyRotation, source);
        W3dConstraint* cC  = CnHelp::Hang(cam,    W3dConstraintType::CopyRotation, source);

        // --- A: la puerta enumera las propias Y las de constraints, en ese orden ---
        {
            const bool counts = (bare->OwnRefs() == 0 && bare->RefsObject() == 1 &&
                                  inst->OwnRefs()   == 1 && inst->RefsObject()   == 3 &&
                                  cam->OwnRefs()    == 2 && cam->RefsObject()    == 3);
            const bool order = (bare->RefObject(0) == source &&
                                inst->RefObject(0) == source && inst->RefObject(1) == source && inst->RefObject(2) == source &&
                                cam->RefObject(0) == source && cam->RefObject(1) == (Object*)cv && cam->RefObject(2) == source &&
                                cam->RefObjectName(2) == &cC->sourceName);
            printf("      [consnull] A refs: pelado %d(+%d) instancia %d(+%d) camara %d(+%d) | orden y nombres %s\n",
                   bare->OwnRefs(), bare->ConstraintsCount(),
                   inst->OwnRefs(), inst->ConstraintsCount(),
                   cam->OwnRefs(), cam->ConstraintsCount(),
                   (counts && order) ? "OK" : "<-- MAL (la subclase esta TAPANDO las refs de constraints)");
            if (!counts || !order) ok = false;
        }

        // --- B: borrar la fuente los suelta a TODOS (puntero Y nombre) ---
        DtDelete(source);
        {
            const bool loose = (CnHelp::Loose(cP) && CnHelp::Loose(cI0) &&
                                  CnHelp::Loose(cI1) && CnHelp::Loose(cC));
            const bool tgt = (inst->target == NULL && inst->targetName.empty() &&
                              cam->target == NULL && cam->targetName.empty());
            const bool rail = (cam->Rail == cv && cam->RailName == "RielCurva"); // borramos la fuente, no la curva
            printf("      [consnull] B borrada 'Fuente': constraints en null=%s  targets sueltos=%s  riel intacto=%s\n",
                   loose ? "los 4" : "<-- MAL, alguno sigue apuntando al objeto liberado",
                   tgt ? "si" : "NO", rail ? "si" : "NO");
            if (!loose || !tgt || !rail) ok = false;
        }

        // --- C: Ctrl+Z devuelve el objeto y los CUATRO vinculos ---
        UndoUndo();
        {
            Object* f2 = SceneCollection ? FindObjectByName(SceneCollection, "Fuente") : NULL;
            const bool returnValue = (f2 == (Object*)source &&
                                  CnHelp::Placed(cP, f2) && CnHelp::Placed(cI0, f2) &&
                                  CnHelp::Placed(cI1, f2) && CnHelp::Placed(cC, f2) &&
                                  inst->target == f2 && inst->targetName == "Fuente" &&
                                  cam->target == f2 && cam->targetName == "Fuente");
            printf("      [consnull] C undo: 'Fuente' vuelve=%s y los 4 constraints + los 2 targets se re-ligan %s\n",
                   f2 ? "si" : "NO", returnValue ? "OK" : "<-- MAL");
            if (!returnValue) ok = false;
        }

        // --- D: borrar la CURVA toca el riel y NO los constraints (bloques separados) ---
        DtDelete(cv);
        {
            const bool railLoose = (cam->Rail == NULL && cam->RailName.empty());
            const bool consIntact = CnHelp::Placed(cC, (Object*)source);
            printf("      [consnull] D borrada la curva: riel suelto=%s  el constraint de la camara sigue ligado=%s\n",
                   railLoose ? "si" : "NO", consIntact ? "si" : "NO");
            if (!railLoose || !consIntact) ok = false;
            UndoUndo();
            const bool railReturns = (cam->Rail == cv && cam->RailName == "RielCurva");
            printf("      [consnull] D undo del borrado de la curva: el riel vuelve %s\n", railReturns ? "OK" : "<-- MAL");
            if (!railReturns) ok = false;
        }

        if (!ok) { err = "consnull: un constraint queda apuntando a un objeto borrado"; return false; }
        printf("      [consnull] OK (objeto pelado, Instance y Camera con riel: los constraints sueltan al borrar y vuelven al deshacer)\n");
        return true;
    }

    // ============================================================================
    //  consundoslot : EL UNDO DE LA FUENTE DE UN CONSTRAINT VA POR SERIAL, NO POR SLOT.
    //  La puerta de refs le da a cada constraint un slot DESPUES de las refs propias de la
    //  clase, y el comando de borrado se guarda ese numero. Pero el stack de constraints se
    //  agrega, se borra y se mueve: entre que el borrado captura la ref y el Ctrl+Z la
    //  devuelve, el mismo slot puede estar ocupado por OTRO constraint. Escribir ahi es la
    //  familia de 'modtargetuaf': el vinculo aparece en una entrada que nunca lo tuvo y se
    //  GUARDA asi en el .w3d. Por eso RefEntry lleva withSerial y resuelve con
    //  ConstraintBySerial(), ignorando el slot; y si el constraint ya no existe, no escribe
    //  en ningun lado (nunca "en cualquier lado").
    // ============================================================================
    if (cmd == "consundoslot") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        struct CuHelp {
            static W3dConstraint* Hang(Object* owner, int type, Object* f) {
                W3dConstraint* c = new W3dConstraint(type);
                c->sourceObj = f;
                c->sourceName = f ? f->name : std::string();
                owner->constraints.push_back(c);
                return c;
            }
            static bool Loose(const W3dConstraint* c) { return c && c->sourceObj == NULL && c->sourceName.empty(); }
        };

        // --- A: MOVE DOWN entre la captura y el Ctrl+Z: el target vuelve al constraint CORRECTO ---
        Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        source->SetNameObj("Fuente");
        Mesh* owner = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        owner->SetNameObj("Duenio");
        W3dConstraint* c0 = CuHelp::Hang(owner, W3dConstraintType::CopyLocation, source); // el ligado
        W3dConstraint* c1 = CuHelp::Hang(owner, W3dConstraintType::CopyRotation, NULL);
        W3dConstraint* c2 = CuHelp::Hang(owner, W3dConstraintType::Billboard,    NULL);
        (void)c2;

        DtDelete(source);                       // captura la ref (slot 0) y la suelta
        {
            const bool released = CuHelp::Loose(c0);
            printf("      [consundoslot] A borrada 'Fuente': el constraint queda suelto=%s\n", released ? "si" : "NO");
            if (!released) ok = false;
        }
        // "Move Down" del primero: ahora el slot 0 es c1 y el ligado (c0) esta en el 1
        std::swap(owner->constraints[0], owner->constraints[1]);

        UndoUndo();
        {
            Object* f2 = SceneCollection ? FindObjectByName(SceneCollection, "Fuente") : NULL;
            const bool toCorrect  = (c0->sourceObj == f2 && f2 != NULL && c0->sourceName == "Fuente");
            const bool otherClean = CuHelp::Loose(c1);   // el que quedo en el slot 0 NO se tiene que enterar
            printf("      [consundoslot] A undo tras mover: vuelve al constraint del serial=%s  el del slot 0 sigue vacio=%s\n",
                   toCorrect ? "OK" : "<-- MAL (escribio por SLOT, en el constraint equivocado)",
                   otherClean ? "si" : "NO (le metio la fuente a otra entrada)");
            if (!toCorrect || !otherClean) ok = false;
        }

        // --- B: el constraint SE BORRO entre medio: el undo no escribe en ningun lado ---
        RestartScene();
        UndoClear();
        Mesh* sourceB = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        sourceB->SetNameObj("FuenteB");
        Mesh* ownerB = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        ownerB->SetNameObj("DuenioB");
        W3dConstraint* b0 = CuHelp::Hang(ownerB, W3dConstraintType::CopyLocation, sourceB);
        W3dConstraint* b1 = CuHelp::Hang(ownerB, W3dConstraintType::CopyRotation, NULL);
        (void)b0;

        DtDelete(sourceB);
        // "Remove" del primero (el que tenia la ref): su serial ya no existe en el objeto
        delete ownerB->constraints[0];
        ownerB->constraints.erase(ownerB->constraints.begin());

        UndoUndo();
        {
            const bool clean = CuHelp::Loose(b1);
            const bool only1 = (ownerB->ConstraintsCount() == 1 && ownerB->constraints[0] == b1);
            printf("      [consundoslot] B borrado el constraint antes del undo: el que queda sigue vacio=%s (count=%d)\n",
                   (clean && only1) ? "si" : "<-- MAL (le escribio la fuente del constraint que ya no existe)",
                   ownerB->ConstraintsCount());
            if (!clean || !only1) ok = false;
        }

        if (!ok) { err = "consundoslot: el undo de la fuente de un constraint se resuelve por slot y cae en otra entrada"; return false; }
        printf("      [consundoslot] OK (la ref se resuelve por serial; mover o borrar entradas no la desvia)\n");
        return true;
    }

    // ============================================================================
    //  camrender : LA VISTA QUE SE PUBLICA AL CORE (W3dViewBind, objects/CameraBase.cpp).
    //  Las cuatro asignaciones que hacia a mano el viewport (g_renderCamPos/Right/Up/Forward)
    //  pasaron a UNA funcion del Core, para que la vista tambien la pueda publicar el runtime
    //  del juego y para que haya UN solo lugar donde se define "hacia donde mira esta vista".
    //  Lo que se rompe si esa funcion se equivoca no da error: el MATCAP por software (el
    //  sphere-map del N95, Mesh.cpp:300) lleva pos y normal a espacio de OJO con esa base, y
    //  el CHROME equirect (:251) refleja respecto de esa posicion. Con la base mal armada
    //  -sin ortonormalidad, o con el forward al reves- el reflejo se ve corrido o dado vuelta
    //  y nadie lo asocia con la camara. Por eso se chequean las dos puntas: la base en si, y
    //  que las UV que salen de la malla sean IDENTICAS a las de la vieja asignacion a mano.
    // ============================================================================
    if (cmd == "camrender") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        struct CrHelp {
            static bool Near(float a, float b, float tol) { float d = a - b; return (d < 0 ? -d : d) <= tol; }
            static bool NearV(const Vector3& a, const Vector3& b, float tol) {
                return Near(a.x, b.x, tol) && Near(a.y, b.y, tol) && Near(a.z, b.z, tol);
            }
            static bool Equal(const Vector3& a, const Vector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
            static float Dot(const Vector3& a, const Vector3& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
            // la MISMA base pero por otro camino: la matriz de VISTA es la inversa del transform de
            // la camara, asi que sus FILAS son right/up/back en mundo. Si el bind y la matriz de
            // vista no coinciden, lo que se dibuja y lo que se refleja no son la misma camara.
            static void BaseOfView(const CameraBase& cam, Vector3& r, Vector3& u, Vector3& f) {
                Matrix4 V = cam.ViewMatrix();
                r = Vector3(V.m[0], V.m[4], V.m[8]);
                u = Vector3(V.m[1], V.m[5], V.m[9]);
                f = Vector3(-V.m[2], -V.m[6], -V.m[10]);   // fila 2 = +Z de la camara = ATRAS
            }
        };

        // --- A: sin girar, la vista mira al -Z del mundo, EXACTO ---
        {
            CameraBase cam;
            cam.pos = Vector3(1.5f, -2.0f, 3.25f);
            W3dViewBind(cam);
            const bool posOk = CrHelp::Equal(g_renderCamPos, cam.pos);
            const bool axes = (CrHelp::Equal(g_renderCamRight, Vector3(1,0,0)) &&
                               CrHelp::Equal(g_renderCamUp, Vector3(0,1,0)) &&
                               CrHelp::Equal(g_renderCamForward, Vector3(0,0,-1)));
            const bool rotOk = (g_renderCamRot.w == 1.0f && g_renderCamRot.x == 0.0f &&
                                g_renderCamRot.y == 0.0f && g_renderCamRot.z == 0.0f);
            printf("      [camrender] A identidad: pos=%s base=(%.3f,%.3f,%.3f)/(%.3f,%.3f,%.3f)/(%.3f,%.3f,%.3f) rot=%s %s\n",
                   posOk ? "OK" : "MAL",
                   g_renderCamRight.x, g_renderCamRight.y, g_renderCamRight.z,
                   g_renderCamUp.x, g_renderCamUp.y, g_renderCamUp.z,
                   g_renderCamForward.x, g_renderCamForward.y, g_renderCamForward.z,
                   rotOk ? "identity" : "MAL",
                   (posOk && axes && rotOk) ? "OK" : "<-- MAL");
            if (!posOk || !axes || !rotOk) ok = false;
            if (!g_viewBound) { printf("      [camrender] A g_vistaBindeada sigue en false <-- MAL\n"); ok = false; }
        }

        // --- B: girada, la base es ORTONORMAL, DERECHA y coincide con la matriz de vista ---
        CameraBase cam2;
        cam2.pos = Vector3(4.0f, 3.0f, -6.0f);
        cam2.rot = Quaternion::FromEulerYXZ(-24.0f, 137.0f, 11.0f);
        {
            W3dViewBind(cam2);
            const Vector3 r = g_renderCamRight, u = g_renderCamUp, f = g_renderCamForward;
            const float lr = sqrtf(CrHelp::Dot(r,r)), lu = sqrtf(CrHelp::Dot(u,u)), lf = sqrtf(CrHelp::Dot(f,f));
            const bool unit = (CrHelp::Near(lr,1,1e-4f) && CrHelp::Near(lu,1,1e-4f) && CrHelp::Near(lf,1,1e-4f));
            const bool perp = (CrHelp::Near(CrHelp::Dot(r,u),0,1e-4f) &&
                               CrHelp::Near(CrHelp::Dot(r,f),0,1e-4f) &&
                               CrHelp::Near(CrHelp::Dot(u,f),0,1e-4f));
            // mano DERECHA con el forward hacia la escena: right x up = -forward (el +Z del eye space)
            const Vector3 cross = Vector3::Cross(r, u);
            const bool hand = CrHelp::NearV(cross, Vector3(-f.x, -f.y, -f.z), 1e-4f);
            Vector3 rv, uv, fv; CrHelp::BaseOfView(cam2, rv, uv, fv);
            const bool coincide = (CrHelp::NearV(r, rv, 1e-4f) && CrHelp::NearV(u, uv, 1e-4f) &&
                                   CrHelp::NearV(f, fv, 1e-4f));
            printf("      [camrender] B girada: |r|=%.5f |u|=%.5f |f|=%.5f perp=%s mano derecha=%s coincide con ViewMatrix=%s\n",
                   lr, lu, lf, perp ? "si" : "NO", hand ? "si" : "NO", coincide ? "si" : "NO");
            if (!unit || !perp || !hand || !coincide) ok = false;
        }

        // --- C: el CHROME y el MATCAP salen igual que con la asignacion a mano de siempre ---
        {
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->SetNameObj("Espejito");
            m->pos = Vector3(0.5f, 0.25f, -1.0f);
            m->SetRot(Quaternion::FromEulerXYZ(15.0f, 40.0f, 5.0f));
            if (!m->vertex || !m->normals || !m->faces || m->facesSize <= 0) {
                err = "camrender: el cubo de prueba no tiene geometria para el reflejo"; return false;
            }
            // las UV del reflejo con la vista publicada por el bind
            std::vector<float> withBind[2], aHand[2], otherCam[2];
            for (int mode = 0; mode < 2; mode++) {          // 0 = matcap (usa la BASE), 1 = equirect (usa la POS)
                W3dViewBind(cam2);
                m->chromeUVValid = false;                    // el cache es por camara+mundo: forzar el recalculo
                m->UpdateChromeUV(mode == 1);
                withBind[mode].assign(m->chromeExpUV, m->chromeExpUV + m->chromeExpCount * 2);
            }
            // ...y con las CUATRO asignaciones que hacia a mano el viewport antes de que existiera
            // W3dViewBind. Este es el contrato: la funcion tiene que publicar exactamente eso.
            for (int mode = 0; mode < 2; mode++) {
                g_renderCamPos     = cam2.pos;
                g_renderCamRight   = cam2.rot * Vector3(1, 0, 0);
                g_renderCamUp      = cam2.rot * Vector3(0, 1, 0);
                g_renderCamForward = cam2.rot * Vector3(0, 0, -1);
                m->chromeUVValid = false;
                m->UpdateChromeUV(mode == 1);
                aHand[mode].assign(m->chromeExpUV, m->chromeExpUV + m->chromeExpCount * 2);
            }
            // y con OTRA vista tienen que dar distinto (sino lo de arriba no probaria nada)
            CameraBase cam3;
            cam3.pos = Vector3(-5.0f, 1.0f, 2.0f);
            cam3.rot = Quaternion::FromEulerYXZ(30.0f, -70.0f, 0.0f);
            for (int mode = 0; mode < 2; mode++) {
                W3dViewBind(cam3);
                m->chromeUVValid = false;
                m->UpdateChromeUV(mode == 1);
                otherCam[mode].assign(m->chromeExpUV, m->chromeExpUV + m->chromeExpCount * 2);
            }

            for (int mode = 0; mode < 2; mode++) {
                const char* name = mode ? "chrome equirect" : "matcap";
                bool equal = (withBind[mode].size() == aHand[mode].size() && !withBind[mode].empty());
                for (size_t i = 0; equal && i < withBind[mode].size(); i++)
                    if (withBind[mode][i] != aHand[mode][i]) equal = false;
                bool changes = (otherCam[mode].size() == withBind[mode].size());
                bool any     = false;
                for (size_t i = 0; changes && i < withBind[mode].size(); i++)
                    if (otherCam[mode][i] != withBind[mode][i]) { any = true; break; }
                changes = changes && any;
                printf("      [camrender] C %s: %d UV, igual que la asignacion a mano=%s, cambia con otra vista=%s\n",
                       name, (int)(withBind[mode].size() / 2),
                       equal ? "si" : "<-- MAL (el bind publica una vista distinta)",
                       changes ? "si" : "<-- MAL (no depende de la vista)");
                if (!equal || !changes) ok = false;
            }
            // el bind es la vista y nada mas: no le toco la transform a la malla
            const bool still = (m->pos.x == 0.5f && m->pos.y == 0.25f && m->pos.z == -1.0f);
            printf("      [camrender] C la malla no se movio: %s\n", still ? "OK" : "<-- MAL");
            if (!still) ok = false;
        }

        if (!ok) { err = "camrender: W3dVistaBind no publica la vista que esperan el chrome y el matcap"; return false; }
        printf("      [camrender] OK (base ortonormal y derecha, forward al -Z, y el reflejo por software identico)\n");
        return true;
    }

    // ============================================================================
    //  conseval : LAS FORMULAS (W3dEvaluateConstraints, libs/Whisk3DCore/objects/Objects.cpp).
    //  El billboard "tipo arbol" gira SOLO en horizontal y "mira a la camara" ademas se
    //  inclina; el Copy Location con fuente=vista copia SOLO los ejes tildados. Pero lo que
    //  de verdad fija este test es la fase D: con influencia 100 la formula nueva tiene que
    //  dar EXACTAMENTE lo mismo que el objeto Constraint viejo (dado de baja), que es el que
    //  le da su look a una escena con billboards. Si el orden de los euler
    //  deja de ser YXZ, o si el pitch cambia de signo, o si el atan2 cambia de argumentos,
    //  nada explota: los arboles quedan mirando para otro lado y eso solo se ve abriendo la
    //  demo. Por eso la formula vieja esta COPIADA en el harness (W3dConstraintTest::OldBillboard)
    //  y se compara contra ella, y no contra numeros escritos a mano.
    // ============================================================================
    if (cmd == "conseval") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Arbol");
        m->pos = Vector3(2.0f, 1.0f, -3.0f);
        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        m->constraints.push_back(bb);

        // --- A: "tipo arbol" (solo yaw): gira en horizontal y NO se inclina ---
        {
            W3dConstraintTest::Bind(Vector3(6, 4, 0), -35.0f, 90.0f, 0.0f);
            bb->bbYaw = true; bb->bbPitch = false;
            Matrix4 M; m->GetMatrix(M);
            const Vector3 e = W3dConstraintTest::EulerOf(M);
            const float yawEsp = atan2f(g_renderCamForward.x, g_renderCamForward.z) * (180.0f / M_PI);
            // el billboard NO mueve al objeto: la traslacion tiene que salir EXACTA
            const Vector3 tr = W3dConstraintTest::Translation(M);
            const bool still = (tr.x == m->pos.x && tr.y == m->pos.y && tr.z == m->pos.z);
            const bool good = (W3dConstraintTest::Near(e.y, yawEsp, 0.01f) &&
                               W3dConstraintTest::Near(e.x, 0.0f, 0.01f) &&
                               W3dConstraintTest::Near(e.z, 0.0f, 0.01f) && still);
            printf("      [conseval] A tipo arbol: yaw=%.3f (esperado %.3f) pitch=%.3f roll=%.3f pos intacta=%s %s\n",
                   e.y, yawEsp, e.x, e.z, still ? "si" : "NO", good ? "OK" : "<-- MAL");
            if (!good) ok = false;
        }

        // --- B: "mira a la camara" (yaw + pitch): con la camara alta, AHORA si se inclina ---
        {
            W3dConstraintTest::Bind(Vector3(0, 8, 1), -80.0f, 15.0f, 0.0f);
            bb->bbYaw = true; bb->bbPitch = true;
            Matrix4 M; m->GetMatrix(M);
            const Vector3 e = W3dConstraintTest::EulerOf(M);
            const float pitchEsp = -asinf(g_renderCamForward.y) * (180.0f / M_PI);
            const bool good = (W3dConstraintTest::Near(e.x, pitchEsp, 0.01f) && fabsf(e.x) > 1.0f);
            printf("      [conseval] B mira a la camara: pitch=%.3f (esperado %.3f, y != 0) %s\n",
                   e.x, pitchEsp, good ? "OK" : "<-- MAL");
            if (!good) ok = false;
        }

        // --- C: COPY LOCATION con fuente = la vista y SOLO el eje Y ---
        {
            bb->active = false;                       // dejar solo el Copy Location
            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->sourceType = W3dConstraintSource::View;
            cl->axisX = false; cl->axisY = true; cl->axisZ = false;
            m->constraints.push_back(cl);
            W3dConstraintTest::Bind(Vector3(6.5f, 4.25f, -9.0f), 0.0f, 0.0f, 0.0f);
            Matrix4 M; m->GetMatrix(M);
            const Vector3 tr = W3dConstraintTest::Translation(M);
            const bool good = (tr.x == m->pos.x && tr.z == m->pos.z && tr.y == g_renderCamPos.y);
            printf("      [conseval] C copy location solo Y: (%.3f,%.3f,%.3f) esperado (%.3f,%.3f,%.3f) %s\n",
                   tr.x, tr.y, tr.z, m->pos.x, g_renderCamPos.y, m->pos.z, good ? "OK" : "<-- MAL");
            if (!good) ok = false;
            cl->active = false;
            bb->active = true;
        }

        // --- D: EL CONTRATO CON EL OBJETO VIEJO (influencia 100) ---
        {
            // pitch/yaw de camara variados y NUNCA a plomo (ese caso el codigo nuevo lo trata
            // distinto A PROPOSITO: ver consnan). Los 3 combos de modos que sabe leer el formato viejo.
            const float pit[5] = { 0.0f, -35.0f, 22.0f, -70.0f, 55.0f };
            const float yaw[5] = { 0.0f, 90.0f, -137.0f, 179.0f, 44.0f };
            const bool mYaw[3]   = { true,  true,  false };
            const bool mPitch[3] = { false, true,  true  };
            int exact = 0, total = 0;
            float worstPer = 0.0f;
            for (int i = 0; i < 5; i++) {
                W3dConstraintTest::Bind(Vector3(1.0f * i, 2.0f, -1.0f * i), pit[i], yaw[i], 0.0f);
                for (int k = 0; k < 3; k++) {
                    bb->bbYaw = mYaw[k]; bb->bbPitch = mPitch[k];
                    Matrix4 M; m->GetMatrix(M);
                    const Matrix4 esp = W3dLocalTRS(m->pos,
                            W3dConstraintTest::OldBillboard(g_renderCamForward, mYaw[k], mPitch[k]), m->scale);
                    total++;
                    if (W3dConstraintTest::EqualMatExact(M, esp)) exact++;
                    for (int j = 0; j < 16; j++) {
                        const float d = fabsf(M.m[j] - esp.m[j]);
                        if (d > worstPer) worstPer = d;
                    }
                }
            }
            // el umbral no es 0 a proposito: el codigo viejo hacia atan2f(x/len, z/len) y el nuevo
            // atan2f(x, z) -sale lo mismo, la division es por un positivo- pero esa division puede
            // mover el ULTIMO bit. Lo que importa es que la rotacion sea la misma, no el ulp.
            const bool good = (worstPer <= 1e-5f);
            printf("      [conseval] D vs el Constraint viejo: %d casos, %d bit a bit, peor diferencia %.9f %s\n",
                   total, exact, worstPer, good ? "OK" : "<-- MAL (la escena con billboards se ve distinta)");
            if (!good) ok = false;
        }

        if (!ok) { err = "conseval: la evaluacion no reproduce la formula del constraint viejo"; return false; }
        printf("      [conseval] OK (tipo arbol, mira a la camara, copy location por eje, e identico al objeto viejo)\n");
        return true;
    }

    // ============================================================================
    //  consinflu : LA INFLUENCIA, Y SOBRE TODO EL CERO.
    //  "Apagado" e "influencia 0" tienen que devolver la transform BASE **BIT A BIT**, no
    //  "casi". Y eso no sale solo: el evaluador trabaja en MUNDO, asi que con padre haria
    //  local -> mundo -> mezcla -> InvertAffine -> local, y ese viaje de ida y vuelta ensucia
    //  el ultimo decimal. Un objeto que se corre 1e-7 al apagar un constraint es un objeto que
    //  se movio, y el .w3d guardado lo va a decir. Por eso W3dEvaluateConstraints tiene un
    //  PRE-PASE que sale ANTES de tocar la matriz del padre.
    //  El otro extremo es igual de importante: con influencia 100 el objetivo se aplica EXACTO
    //  (Weight() clampea a 1.0f), sino el billboard queda "casi" alineado y no se ve igual que antes.
    // ============================================================================
    if (cmd == "consinfluence") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* parent = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        parent->SetNameObj("Padre");
        parent->pos = Vector3(-4.0f, 2.5f, 7.0f);
        parent->SetRotEuler(Vector3(17.0f, -63.0f, 9.0f));
        parent->scale = Vector3(2.0f, 2.0f, 2.0f);
        Mesh* child = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        child->SetNameObj("Hijo");
        child->pos = Vector3(0.75f, -1.25f, 0.5f);
        child->SetRotEuler(Vector3(-11.0f, 27.0f, 3.0f));
        // colgarlo del padre a mano. El 'Parent ? Parent : SceneCollection' NO es defensivo: un
        // objeto de PRIMER NIVEL nace con Parent NULL pero SI esta en SceneCollection->Childrens
        // (ver el ctor de Object), asi que mirando solo Parent no se lo saca de ahi y queda en DOS
        // listas -> W3dFreeSubtree lo libera dos veces y el proceso se cae en el proximo
        // RestartScene, o sea en el test SIGUIENTE y no en este.
        { Object* previous = child->Parent ? child->Parent : SceneCollection;
          if (previous) { std::vector<Object*>& hs = previous->Childrens;
            for (size_t i = 0; i < hs.size(); i++) if (hs[i] == child) { hs.erase(hs.begin() + i); break; } } }
        child->Parent = parent; parent->Childrens.push_back(child);
        Mesh* loose   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        loose->SetNameObj("Suelto");
        loose->pos = Vector3(1.0f, 2.0f, 3.0f);
        loose->SetRotEuler(Vector3(5.0f, 12.0f, -8.0f));

        W3dConstraint* cH = new W3dConstraint(W3dConstraintType::Billboard);
        child->constraints.push_back(cH);
        W3dConstraint* cS = new W3dConstraint(W3dConstraintType::Billboard);
        loose->constraints.push_back(cS);
        W3dConstraintTest::Bind(Vector3(9, 6, -2), -28.0f, 143.0f, 0.0f);

        // --- A: influencia 0 y constraint APAGADO devuelven la base, los 16 floats iguales ---
        {
            Matrix4 bH, bS; child->GetMatrixBase(bH); loose->GetMatrixBase(bS);
            cH->influence = 0.0f; cS->influence = 0.0f;
            Matrix4 zero1, zero2; child->GetMatrix(zero1); loose->GetMatrix(zero2);
            const bool zeroOk = (W3dConstraintTest::EqualMatExact(zero1, bH) && W3dConstraintTest::EqualMatExact(zero2, bS));
            cH->influence = 100.0f; cS->influence = 100.0f;
            cH->active = false; cS->active = false;
            Matrix4 apa1, apa2; child->GetMatrix(apa1); loose->GetMatrix(apa2);
            const bool apaOk = (W3dConstraintTest::EqualMatExact(apa1, bH) && W3dConstraintTest::EqualMatExact(apa2, bS));
            // ...y lo mismo por la puerta de mundo, que es la que usan el foco y el pick
            Matrix4 wA, wB; child->GetWorldMatrix(wA); child->GetWorldMatrixBase(wB);
            const bool worldOk = W3dConstraintTest::EqualMatExact(wA, wB);
            cH->active = true; cS->active = true;
            printf("      [consinflu] A influencia 0 = base bit a bit: con padre y suelto=%s | apagado=%s | mundo=%s\n",
                   zeroOk ? "si" : "<-- MAL (el pre-pase no esta: viaja por la matriz del padre)",
                   apaOk ? "si" : "<-- MAL", worldOk ? "si" : "<-- MAL");
            if (!zeroOk || !apaOk || !worldOk) ok = false;
        }

        // --- B: influencia 100 aplica el objetivo EXACTO (Weight() clampea a 1.0f) ---
        {
            cS->influence = 100.0f; cS->bbYaw = true; cS->bbPitch = true;
            Matrix4 M; loose->GetMatrix(M);
            const Matrix4 esp = W3dLocalTRS(loose->pos,
                    W3dConstraintTest::OldBillboard(g_renderCamForward, true, true), loose->scale);
            const bool good = W3dConstraintTest::MatNear(M, esp, 1e-5f);
            // 99.9998 NO puede dar el objetivo exacto: si diera, el clamp estaria mintiendo
            cS->influence = 99.9998f;
            Matrix4 almost; loose->GetMatrix(almost);
            const bool distinct = !W3dConstraintTest::MatNear(almost, esp, 1e-9f);
            cS->influence = 100.0f;
            printf("      [consinflu] B influencia 100 = objetivo exacto=%s | 99.9998 no llega al objetivo=%s\n",
                   good ? "si" : "<-- MAL", distinct ? "si" : "no (queda dentro del epsilon)");
            if (!good) ok = false;
        }

        // --- C: influencia 50 sobre 90 grados da 45 ---
        {
            cS->active = false;
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente");
            source->SetRotEuler(Vector3(0.0f, 90.0f, 0.0f));
            Mesh* middle = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            middle->SetNameObj("Medio");
            W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
            cr->sourceObj = (Object*)source;
            cr->sourceName = source->name;
            cr->influence = 50.0f;
            middle->constraints.push_back(cr);
            Matrix4 M; middle->GetMatrix(M);
            const Vector3 e = W3dConstraintTest::EulerOf(M);
            const bool good = (W3dConstraintTest::Near(e.y, 45.0f, 0.01f) &&
                               W3dConstraintTest::Near(e.x, 0.0f, 0.01f) && W3dConstraintTest::Near(e.z, 0.0f, 0.01f));
            printf("      [consinflu] C 50%% sobre 90 grados: yaw=%.4f (esperado 45) %s\n",
                   e.y, good ? "OK" : "<-- MAL");
            if (!good) ok = false;
        }

        // --- D: los campos del objeto no se movieron NUNCA (un constraint no posa nada) ---
        {
            const bool still = (child->pos.x == 0.75f && child->pos.y == -1.25f && child->pos.z == 0.5f &&
                                 W3dConstraintTest::Near(child->rotEuler.y, 27.0f, 1e-4f) &&
                                 loose->pos.x == 1.0f && loose->pos.y == 2.0f && loose->pos.z == 3.0f);
            printf("      [consinflu] D pos/rotEuler de los objetos sin tocar: %s\n", still ? "OK" : "<-- MAL");
            if (!still) ok = false;
        }

        if (!ok) { err = "consinfluence: la influencia no devuelve la base en 0 ni el objetivo exacto en 100"; return false; }
        printf("      [consinflu] OK (0 = base bit a bit con y sin padre, 100 = objetivo exacto, 50 = la mitad)\n");
        return true;
    }

    // ============================================================================
    //  consslerp350 : "350 GRADOS AL 50%" DA 355, NO 175.
    //  Un quaternion codifica una ORIENTACION, no vueltas: 350 grados y -10 grados son el
    //  MISMO quaternion, asi que el camino corto hasta 0 son 5 grados para adelante. Es la
    //  respuesta correcta y la que se ve bien (el objeto no pega una vuelta entera), pero es
    //  la que sorprende, y el que la vea sin este test la va a "arreglar" pasando la mezcla a
    //  lerp de euler o sacando el 'if (dot < 0)' del Slerp. Este test existe para que ese
    //  arreglo se ponga rojo.
    //  OJO CON EL ARMADO: los 350 tienen que estar en el OBJETO, no en la fuente. La
    //  orientacion de una fuente-objeto se saca de su matriz de mundo (W3dMatrixQuat ->
    //  Quaternion::FromMatrix), y de ahi sale siempre la forma canonica: los 350 se vuelven
    //  -10 antes de llegar a la mezcla y el dot ya no da negativo. O sea que con la vuelta
    //  del lado de la fuente el test pasa aunque le saquen el arco corto: no probaria nada.
    // ============================================================================
    if (cmd == "conslerp350") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        source->SetNameObj("Fuente");                       // la fuente, sin rotar
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Seguidor");
        m->SetRotEuler(Vector3(0.0f, 0.0f, 350.0f));        // = -10 grados: es el mismo quaternion
        W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
        cr->sourceObj = (Object*)source;
        cr->sourceName = source->name;
        cr->influence = 50.0f;
        m->constraints.push_back(cr);

        Matrix4 M; m->GetMatrix(M);
        const Vector3 e = W3dConstraintTest::EulerOf(M);
        const bool isShort = W3dConstraintTest::Near(e.z, -5.0f, 0.02f);      // -5 == 355
        const bool noLength = !W3dConstraintTest::Near(e.z, 175.0f, 1.0f);
        printf("      [consslerp350] de 350 a 0 al 50%%: roll=%.4f (esperado -5, o sea 355) arco corto=%s no dio 175=%s\n",
               e.z, isShort ? "si" : "NO", noLength ? "si" : "NO");
        if (!isShort || !noLength) ok = false;

        // y en los extremos el slerp devuelve las puntas EXACTAS (no "casi")
        {
            cr->influence = 100.0f;
            Matrix4 M100; m->GetMatrix(M100);
            Matrix4 esp = W3dLocalTRS(m->pos, source->Rot(), m->scale);
            const bool hundred = W3dConstraintTest::MatNear(M100, esp, 1e-5f);
            cr->influence = 0.0f;
            Matrix4 M0, base; m->GetMatrix(M0); m->GetMatrixBase(base);
            const bool zero = W3dConstraintTest::EqualMatExact(M0, base);
            printf("      [consslerp350] extremos: 100 = la orientacion de la fuente=%s  0 = la base=%s\n",
                   hundred ? "si" : "<-- MAL", zero ? "si" : "<-- MAL");
            if (!hundred || !zero) ok = false;
        }

        if (!ok) { err = "conslerp350: la mezcla de rotacion no toma el arco corto"; return false; }
        printf("      [consslerp350] OK (350 al 50%% da 355: un quaternion es una orientacion, no vueltas)\n");
        return true;
    }

    // ============================================================================
    //  consbb180 : EL SALTO DE 180 GRADOS DEL BILLBOARD CON INFLUENCIA INTERMEDIA.
    //  Con influencia < 100 el billboard mezcla los ANGULOS contra un objetivo ABSOLUTO que
    //  gira con la camara, y esa mezcla va por la diferencia CORTA. Cuando la diferencia
    //  cruza los 180 grados el camino corto se da vuelta y el objeto pega un giro: la camara
    //  se movio 2 grados y el objeto giro 179. Es INHERENTE (suavizarlo pide acumular vueltas,
    //  o sea estado POR VISTA, que es justo lo que este diseno elimina), asi que se acepta,
    //  se documenta en W3dConstraint.h y se CLAVA aca: el que lo vea y quiera arreglarlo
    //  metiendo estado en el objeto se encuentra con este test en rojo.
    // ============================================================================
    if (cmd == "consbb180") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("MitadDeCamino");   // base sin rotar: el yaw objetivo se mide desde 0
        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        bb->bbYaw = true; bb->bbPitch = false;
        bb->influence = 50.0f;
        m->constraints.push_back(bb);

        // con la camara en yaw -1 el objetivo del billboard es 179; con yaw +1 es -179.
        // (el forward de una camara con yaw Y da atan2f(f.x, f.z) = Y + 180)
        W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, -1.0f, 0.0f);
        Matrix4 A; m->GetMatrix(A);
        const Vector3 ea = W3dConstraintTest::EulerOf(A);
        W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 1.0f, 0.0f);
        Matrix4 B; m->GetMatrix(B);
        const Vector3 eb = W3dConstraintTest::EulerOf(B);

        const bool before  = W3dConstraintTest::Near(ea.y,  89.5f, 0.05f);   // media vuelta hacia un lado
        const bool after= W3dConstraintTest::Near(eb.y, -89.5f, 0.05f);      // ...y hacia el otro
        printf("      [consbb180] camara yaw -1 -> objeto %.3f (esperado 89.5) | camara yaw +1 -> objeto %.3f (esperado -89.5)\n",
               ea.y, eb.y);
        printf("      [consbb180] la camara se movio 2 grados y el objeto giro %.3f: es EL SALTO, aceptado y documentado %s\n",
               fabsf(W3dShortDifAng(eb.y, ea.y)), (before && after) ? "OK" : "<-- MAL");
        if (!before || !after) ok = false;

        // --- la otra cara del MISMO mecanismo: la mezcla va por la diferencia CORTA ---
        // Con el objeto ya en 170 y el objetivo en -170 la resta cruda da -340 y llevaria al
        // objeto a 0 (media vuelta para el lado largo, atravesando toda la escena). El camino
        // corto son +20 grados, o sea +10 al 50%: 180. Es lo mismo que produce el salto de
        // arriba, mirado del otro lado, y es lo que se cae si alguien saca W3dShortDifAng.
        {
            m->SetRotEuler(Vector3(0.0f, 170.0f, 0.0f));
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 10.0f, 0.0f);   // objetivo del billboard: -170
            Matrix4 E; m->GetMatrix(E);
            const Vector3 ee = W3dConstraintTest::EulerOf(E);
            const bool near  = (fabsf(W3dShortDifAng(ee.y, 180.0f)) < 0.05f);
            printf("      [consbb180] de 170 hacia -170 al 50%%: objeto %.3f (esperado 180 por el lado corto, NO 0) %s\n",
                   ee.y, near ? "OK" : "<-- MAL (la mezcla se fue por el lado largo)");
            if (!near) ok = false;
            m->SetRotEuler(Vector3(0.0f, 0.0f, 0.0f));
        }

        // con influencia 100 NO hay salto: el objetivo se asigna entero, sin mezclar
        {
            bb->influence = 100.0f;
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, -1.0f, 0.0f);
            Matrix4 C; m->GetMatrix(C);
            const Vector3 ec = W3dConstraintTest::EulerOf(C);
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 1.0f, 0.0f);
            Matrix4 D; m->GetMatrix(D);
            const Vector3 ed  = W3dConstraintTest::EulerOf(D);
            const float turn  = fabsf(W3dShortDifAng(ed.y, ec.y));
            const bool smooth = (turn < 3.0f);
            printf("      [consbb180] con influencia 100 el mismo movimiento gira %.3f grados (sin salto) %s\n",
                   turn, smooth ? "OK" : "<-- MAL");
            if (!smooth) ok = false;
        }

        if (!ok) { err = "consbb180: el salto de 180 del billboard mezclado no es el esperado"; return false; }
        printf("      [consbb180] OK (el salto esta clavado como conducta esperada, y solo con influencia intermedia)\n");
        return true;
    }

    // ============================================================================
    //  consnan : LA CAMARA A PLOMO NO PUEDE HACER DESAPARECER AL OBJETO.
    //  Dos agujeros del objeto Constraint viejo (dado de baja), los dos MUDOS:
    //   - asinf(forward.y) SIN clamp. 'forward' sale de rotar un unitario por un quaternion,
    //     asi que un 1.0000001 es normal; asinf(1.0000001) es NaN, la matriz entera queda en
    //     NaN y el objeto desaparece de la pantalla sin un solo error en ningun lado.
    //   - con la camara mirando derecho para abajo el yaw es INDETERMINADO: el codigo viejo
    //     normalizaba el vector (0,0,0), se comia un atan2f(0,0) = 0 y el objeto pegaba un
    //     salto a mirar al +Z. Ahora se queda como estaba, que es lo unico estable.
    // ============================================================================
    if (cmd == "consnan") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Cartel");
        m->SetRotEuler(Vector3(0.0f, 33.0f, 0.0f));      // un yaw propio bien reconocible
        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        m->constraints.push_back(bb);

        // --- A: forward.y apenas pasado de 1 (deriva de punto flotante pura) ---
        {
            bb->bbYaw = false; bb->bbPitch = true;
            W3dConstraintTest::Bind(Vector3(0, 5, 0), -90.0f, 0.0f, 0.0f);
            g_renderCamForward = Vector3(0.0f, 1.0000001f, 0.0f);   // lo que pasa de verdad, en float
            Matrix4 M; m->GetMatrix(M);
            const bool sane = W3dConstraintTest::MatFinite(M);
            printf("      [consnan] A forward.y = 1.0000001 con pitch: matriz sin NaN=%s %s\n",
                   sane ? "si" : "NO", sane ? "OK" : "<-- MAL (asinf sin clamp: el objeto DESAPARECE)");
            if (!sane) ok = false;
            // y el pitch queda pegado al limite, no en cualquier lado
            const Vector3 e  = W3dConstraintTest::EulerOf(M);
            const bool limit = W3dConstraintTest::Near(e.x, -90.0f, 0.05f);
            printf("      [consnan] A pitch resultante %.3f (clampeado al tope -90) %s\n",
                   e.x, limit ? "OK" : "<-- MAL");
            if (!limit) ok = false;
        }

        // --- B: la camara a plomo con yaw: el yaw INDETERMINADO se queda como estaba ---
        {
            bb->bbYaw = true; bb->bbPitch = false;
            W3dConstraintTest::Bind(Vector3(0, 5, 0), -90.0f, 0.0f, 0.0f);
            g_renderCamForward = Vector3(0.0f, -1.0f, 0.0f);        // derecho para abajo: XZ = 0
            Matrix4 M; m->GetMatrix(M);
            const Vector3 e = W3dConstraintTest::EulerOf(M);
            const bool remains = (W3dConstraintTest::MatFinite(M) && W3dConstraintTest::Near(e.y, 33.0f, 0.02f));
            printf("      [consnan] B camara a plomo con yaw: el objeto queda en %.3f (esperado su 33) %s\n",
                   e.y, remains ? "OK" : "<-- MAL (salto a 0: el atan2f(0,0) del codigo viejo)");
            if (!remains) ok = false;
        }

        // --- C: los dos modos juntos, mirando para arriba, y con influencia intermedia ---
        {
            bb->bbYaw = true; bb->bbPitch = true; bb->influence = 50.0f;
            g_renderCamForward = Vector3(0.0f, 1.0f, 0.0f);
            Matrix4 M; m->GetMatrix(M);
            const bool sane = W3dConstraintTest::MatFinite(M);
            printf("      [consnan] C a plomo para arriba, yaw+pitch al 50%%: matriz sin NaN=%s\n", sane ? "si" : "NO");
            if (!sane) ok = false;
        }

        if (!ok) { err = "consnan: una camara a plomo mete NaN o hace saltar al billboard"; return false; }
        printf("      [consnan] OK (clamp del asinf y yaw estable con la camara a plomo)\n");
        return true;
    }

    // ============================================================================
    //  consmulti : DOS VIEWPORTS, DOS CAMARAS, UN SOLO OBJETO. **EL TEST CENTRAL.**
    //  Todo este diseno existe por esto: el constraint viejo ESCRIBIA target->rot en el render,
    //  asi que con dos viewports abiertos ganaba el ultimo que dibujo (y lo que quedaba escrito
    //  era lo que se guardaba en el .w3d). Ahora la respuesta es una FUNCION de la vista
    //  bindeada: se pregunta dos veces con dos vistas y salen dos matrices distintas, sin que
    //  el objeto haya cambiado un solo campo. Y sin cachear nada: preguntar de nuevo con la
    //  primera vista devuelve la primera respuesta, BIT A BIT.
    // ============================================================================
    if (cmd == "consmulti") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Fruta");
        m->pos = Vector3(1.0f, 0.5f, -2.0f);
        m->SetRotEuler(Vector3(0.0f, 0.0f, 0.0f));
        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        bb->bbYaw = true; bb->bbPitch = true;
        m->constraints.push_back(bb);
        W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
        cl->sourceType = W3dConstraintSource::View;
        cl->axisX = true; cl->axisY = false; cl->axisZ = false;
        m->constraints.push_back(cl);

        // la foto de los campos ANTES de dibujar nada
        const Vector3 pos0 = m->pos, eul0 = m->rotEuler, sca0 = m->scale;
        const Quaternion rot0 = m->Rot();

        // --- viewport A ---
        W3dConstraintTest::Bind(Vector3(10.0f, 3.0f, 0.0f), -20.0f, 95.0f, 0.0f);
        Matrix4 A; m->GetWorldMatrix(A);
        // --- viewport B ---
        W3dConstraintTest::Bind(Vector3(-6.0f, -4.0f, 8.0f), 40.0f, -30.0f, 0.0f);
        Matrix4 B; m->GetWorldMatrix(B);
        // --- otra vez el A: la respuesta tiene que volver IDENTICA (no hay cache ni histeresis) ---
        W3dConstraintTest::Bind(Vector3(10.0f, 3.0f, 0.0f), -20.0f, 95.0f, 0.0f);
        Matrix4 A2; m->GetWorldMatrix(A2);

        const bool distinct   = !W3dConstraintTest::MatNear(A, B, 1e-4f);
        const bool repeatable = W3dConstraintTest::EqualMatExact(A, A2);
        const bool fieldsStill =
            (m->pos.x == pos0.x && m->pos.y == pos0.y && m->pos.z == pos0.z &&
             m->rotEuler.x == eul0.x && m->rotEuler.y == eul0.y && m->rotEuler.z == eul0.z &&
             m->scale.x == sca0.x && m->scale.y == sca0.y && m->scale.z == sca0.z &&
             m->Rot().w == rot0.w && m->Rot().x == rot0.x && m->Rot().y == rot0.y && m->Rot().z == rot0.z);

        printf("      [consmulti] vista A pos=(%.3f,%.3f,%.3f) | vista B pos=(%.3f,%.3f,%.3f) distintas=%s\n",
               A.m[12], A.m[13], A.m[14], B.m[12], B.m[13], B.m[14],
               distinct ? "si" : "<-- MAL (la vista no influye: el bind no llega)");
        printf("      [consmulti] volver a la vista A da la MISMA matriz bit a bit=%s\n",
               repeatable ? "si" : "<-- MAL (hay estado cacheado entre llamadas)");
        printf("      [consmulti] pos/Rot()/rotEuler/scale del objeto sin tocar en ningun momento=%s\n",
               fieldsStill ? "si" : "<-- MAL (el constraint esta ESCRIBIENDO el objeto: es el bug viejo)");
        if (!distinct || !repeatable || !fieldsStill) ok = false;

        // ...y lo mismo intercalando las dos vistas muchas veces (es lo que hace el editor por frame)
        {
            bool stable = true;
            for (int i = 0; i < 20 && stable; i++) {
                W3dConstraintTest::Bind(Vector3(-6.0f, -4.0f, 8.0f), 40.0f, -30.0f, 0.0f);
                Matrix4 b2; m->GetWorldMatrix(b2);
                if (!W3dConstraintTest::EqualMatExact(b2, B)) stable = false;
                W3dConstraintTest::Bind(Vector3(10.0f, 3.0f, 0.0f), -20.0f, 95.0f, 0.0f);
                Matrix4 a3; m->GetWorldMatrix(a3);
                if (!W3dConstraintTest::EqualMatExact(a3, A)) stable = false;
            }
            const bool stillStill = (m->rotEuler.y == eul0.y && m->pos.x == pos0.x);
            printf("      [consmulti] 20 alternancias A/B: cada vista devuelve siempre lo suyo=%s campos quietos=%s\n",
                   stable ? "si" : "<-- MAL", stillStill ? "si" : "<-- MAL");
            if (!stable || !stillStill) ok = false;
        }

        if (!ok) { err = "consmulti: la transform depende de algo mas que la vista bindeada, o escribe el objeto"; return false; }
        printf("      [consmulti] OK (dos vistas, dos respuestas, cero estado en el objeto)\n");
        return true;
    }

    // ============================================================================
    //  consciclo : A COPIA DE B Y B COPIA DE A.
    //  El menu de Source no deja elegirse a uno mismo ni a un descendiente, pero un ancestro SI
    //  se puede (y es seguro), y un .w3d escrito a mano puede traer cualquier cosa: la barrera
    //  de verdad tiene que estar en el evaluador. Es 'consEval', un bool por objeto: la SEGUNDA
    //  entrada devuelve la transform base y corta. Sin el, esto es un stack overflow.
    //  La otra mitad del test es el AVISO: el evaluador corre por objeto, POR VISTA y POR
    //  FRAME, asi que un log sin bandera son 60 lineas por segundo. Tiene que ser UNA.
    // ============================================================================
    if (cmd == "conscycle") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* A = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        A->SetNameObj("Ida");
        A->pos = Vector3(3.0f, 0.0f, 0.0f);
        Mesh* B = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        B->SetNameObj("Vuelta");
        B->pos = Vector3(-7.0f, 2.0f, 1.0f);
        { W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
          c->sourceObj = (Object*)B; c->sourceName = B->name; A->constraints.push_back(c); }
        { W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
          c->sourceObj = (Object*)A; c->sourceName = A->name; B->constraints.push_back(c); }
        W3dConstraintTest::Bind(Vector3(0, 0, 10), 0.0f, 0.0f, 0.0f);

        // --- A: TERMINA, y el que pregunta se lleva su propia base ---
        {
            Matrix4 mA, mB, bA, bB;
            A->GetWorldMatrix(mA); A->GetWorldMatrixBase(bA);
            B->GetWorldMatrix(mB); B->GetWorldMatrixBase(bB);
            const bool finite = (W3dConstraintTest::MatFinite(mA) && W3dConstraintTest::MatFinite(mB));
            const bool base = (W3dConstraintTest::MatNear(mA, bA, 1e-5f) && W3dConstraintTest::MatNear(mB, bB, 1e-5f));
            printf("      [consciclo] A termino sin recursion infinita=%s y cada uno da su base=(%.2f,%.2f,%.2f)/(%.2f,%.2f,%.2f) %s\n",
                   finite ? "si" : "NO", mA.m[12], mA.m[13], mA.m[14], mB.m[12], mB.m[13], mB.m[14],
                   base ? "OK" : "<-- MAL");
            if (!finite || !base) ok = false;
            // la guardia se apaga sola: si quedara prendida, el objeto no vuelve a evaluar nunca
            const bool guard = (!A->consEval && !B->consEval);
            printf("      [consciclo] A la guardia consEval quedo apagada en los dos: %s\n", guard ? "OK" : "<-- MAL");
            if (!guard) ok = false;
        }

        // --- B: el aviso es UNO, no uno por frame ---
        {
            const int before = W3dConstraintTest::LinesContaining("ciclo entre");
            for (int i = 0; i < 30; i++) { Matrix4 t1, t2; A->GetWorldMatrix(t1); B->GetWorldMatrix(t2); }
            const int after = W3dConstraintTest::LinesContaining("ciclo entre");
            const bool notice = (before >= 1);
            const bool notFloods = (after == before);
            printf("      [consciclo] B avisos de ciclo: %d tras la primera vuelta, %d tras 30 vueltas mas (aviso=%s, no inunda=%s)\n",
                   before, after, notice ? "si" : "NO", notFloods ? "si" : "NO");
            if (!notice || !notFloods) ok = false;
        }

        // --- C: "UNA sola vez" es POR FUENTE, no por proceso ---
        //  'noticeCycle' significa "ya avise para ESTA fuente". Si nadie lo apaga, el usuario que
        //  rompe el ciclo (Source = None) y lo vuelve a armar se queda SIN aviso para siempre en
        //  esa sesion, y el comentario del evaluador (Objects.cpp) promete lo contrario. El unico
        //  lugar donde se elige la fuente es el desplegable del panel, asi que el reset va ahi.
        //  Se maneja el menu DE VERDAD (propConstraintSource->action() + OpenMenu->Run) para que
        //  el test entre por la misma puerta que el usuario.
        {
            Properties* pr = new Properties();
            PropsActive = pr;
            pr->Resize(300, 700);
            DeselectAll(); ObjSelects.clear();
            A->Select(); ObjSelects.push_back((Object*)A); ActiveObj = (Object*)A;
            A->activeConstraint = 0;
            pr->activeTab = 7;
            pr->UpdateTabs();

            W3dConstraint* cA = A->constraints[0];
            const bool notified = cA->noticeCycle;   // lo prendio la vuelta de arriba (B->GetWorldMatrix)
            if (!pr->propConstraintSource) {
                delete pr; DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
                err = "conscycle: el panel no tiene el boton Source"; return false;
            }

            // 1) Source = None: se corta el ciclo y el flag TIENE que quedar disponible
            pr->propConstraintSource->action();
            bool opened = (OpenMenu != NULL);
            if (opened) { OpenMenu->Run(0); OpenMenu->Close(); OpenMenu = NULL; }
            const bool isShort = opened && (cA->sourceObj == NULL) && !cA->noticeCycle;

            // 2) volver a elegir 'Vuelta' como fuente: el ciclo vuelve
            pr->propConstraintSource->action();
            int idTurn = -1;
            if (OpenMenu) {
                for (size_t i = 0; i < OpenMenu->items.size(); i++)
                    if (OpenMenu->items[i]->text == "Vuelta") idTurn = OpenMenu->items[i]->id;
                if (idTurn >= 0) OpenMenu->Run(idTurn);
                OpenMenu->Close(); OpenMenu = NULL;
            }
            const bool rebuilt = (idTurn >= 0) && (cA->sourceObj == (Object*)B) && !cA->noticeCycle;

            // 3) el ciclo esta de vuelta -> tiene que avisar DE NUEVO. Se pregunta por B: asi el
            //    que detecta la reentrada es el constraint de A, que es el que se reseteo.
            const int before = W3dConstraintTest::LinesContaining("ciclo entre");
            { Matrix4 t; B->GetWorldMatrix(t); }
            const int after = W3dConstraintTest::LinesContaining("ciclo entre");
            const bool returnedToNotify = (after > before);

            printf("      [consciclo] C aviso previo=%s | Source=None corta y resetea el flag=%s | volver a ponerla rearma=%s | avisa de nuevo=%s\n",
                   notified ? "si" : "NO", isShort ? "OK" : "MAL", rebuilt ? "OK" : "MAL",
                   returnedToNotify ? "OK" : "MAL (el flag no se resetea nunca: el comentario de Objects.cpp miente)");
            if (!notified || !isShort || !rebuilt || !returnedToNotify) ok = false;

            delete pr;
            DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        }

        if (!ok) { err = "conscycle: el ciclo no corta en la base o el aviso se repite por frame"; return false; }
        printf("      [consciclo] OK (la 2da entrada devuelve la base y el aviso se da una sola vez POR FUENTE)\n");
        return true;
    }

    // ============================================================================
    //  consbind : EL QUE MIDE EN LA EFECTIVA TIENE QUE DECIR EN QUE VISTA MIDE.
    //
    //  La transform EFECTIVA no es pura: sale de la ULTIMA vista bindeada (Objects.h). Un
    //  editor con dos viewports 3D abiertos re-bindea cada vez que dibuja, o sea VARIAS veces
    //  por segundo y sin que el usuario toque nada. Todo lo que mide en pantalla entre dos
    //  frames y ESCRIBE datos que se guardan tiene que bindear SU vista primero, o el mismo
    //  gesto reparte su trabajo entre dos espacios distintos segun quien dibujo ultimo.
    //
    //  Los tres sitios que arregla este test escriben, respectivamente: head/tail de huesos,
    //  pesos de vertex group y la pose. Los tres van al .w3d.
    //
    //  LA FORMA DEL TEST, en los tres: se corre el MISMO gesto dos veces desde el viewport A,
    //  cambiando solo QUIEN BINDEO ANTES (A o B, o sea "quien dibujo el ultimo frame"). El
    //  resultado tiene que ser IDENTICO. Y para que la igualdad no sea vacia se comprueba
    //  aparte que la matriz efectiva del objeto SI depende de la vista (si no dependiera,
    //  cualquier implementacion pasaria).
    // ============================================================================
    if (cmd == "consbind") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        // dos viewports con camaras DISTINTAS (mismo tamanio: lo unico que cambia es la mirada)
        Viewport3D* vpA = new Viewport3D(); vpA->Resize(600, 400);
        Viewport3D* vpB = new Viewport3D(); vpB->Resize(600, 400);
        vpA->pivot = Vector3(0, 0, 0); vpA->orbitDistance = 8.0f;
        vpB->pivot = Vector3(0, 0, 0); vpB->orbitDistance = 8.0f;
        vpA->viewRot = Quaternion::FromAxisAngle(Vector3(0, 1, 0), 0.0f);   vpA->viewRot.normalize();
        vpB->viewRot = Quaternion::FromAxisAngle(Vector3(0, 1, 0), 70.0f);  vpB->viewRot.normalize();
        vpA->RecalcOrbitPosition(); vpB->RecalcOrbitPosition();
        Viewport3D* vpPrevious = (Viewport3D*)Viewport3DActive;

        // ---- A: el arrastre de HEAD/TAIL (BoneGrabMotion3D) ----
        //  Su hermana BoneGrabStartEx ya bindea; el motion recalculaba la matriz del armature en
        //  CADA evento sin bindear. Se le pone al armature un Billboard a influencia 50: a 100 el
        //  objeto gira SOLIDARIO con la camara y la ida y vuelta world->local se cancela sola (el
        //  arrastre daria lo mismo desde cualquier vista y el test no probaria nada); a la mitad
        //  la orientacion depende de verdad de CUAL es la camara.
        Armature* arm = new Armature(NULL, Vector3(0, 0, 0)); arm->SetNameObj("Rig");
        { W3dBone b; b.name = "Bone"; b.parent = -1; b.head = Vector3(0, 0, 0); b.tail = Vector3(0, 0.5f, 0);
          arm->bones.push_back(b); }
        { W3dConstraint* c = new W3dConstraint(W3dConstraintType::Billboard);
          c->bbYaw = true; c->bbPitch = false; c->influence = 50.0f;
          arm->constraints.push_back(c); }
        DeselectAll(); ObjSelects.clear();
        arm->Select(); ObjSelects.push_back((Object*)arm); ActiveObj = (Object*)arm;
        arm->activeBone = 0; BoneSelBone(arm, 0, true);

        // la matriz efectiva del armature DEPENDE de la vista: sin esto, todo lo de abajo pasaria
        // solo (y el test seria un adorno)
        {
            Matrix4 wA, wB;
            vpA->BindView(); arm->GetWorldMatrix(wA);
            vpB->BindView(); arm->GetWorldMatrix(wB);
            const bool dependsFromView = !W3dConstraintTest::MatNear(wA, wB, 1e-4f);
            printf("      [consbind] 0 la matriz efectiva del armature cambia con la vista bindeada: %s\n",
                   dependsFromView ? "si (el test mide algo)" : "NO (el test seria vacio) <-- MAL");
            if (!dependsFromView) ok = false;
        }

        struct CBGrab {
            // un arrastre entero de head desde 'vpUser'. 'vpLast' es el viewport que dibujo (o
            // sea: bindeo) el ultimo frame, ANTES del arranque y otra vez entre arranque y motion.
            static Vector3 Run(Armature* a, Viewport3D* vpUser, Viewport3D* vpLast) {
                a->bones[0].head = Vector3(0, 0, 0); a->bones[0].tail = Vector3(0, 0.5f, 0);
                Viewport3DActive = vpUser;
                lastMouseX = 0.0f; lastMouseY = 0.0f;
                vpLast->BindView();
                BoneGrabStartSelection(a, true);
                vpLast->BindView();          // el OTRO viewport dibujo un frame en el medio
                BoneGrabMotion3D(vpUser, 40, 25);
                Vector3 r = a->bones[0].head;
                BoneGrabCancel();
                return r;
            }
        };
        {
            const Vector3 hAA  = CBGrab::Run(arm, vpA, vpA);   // el usuario en A, dibujo A
            const Vector3 hBB  = CBGrab::Run(arm, vpB, vpB);   // el usuario en B, dibujo B
            const Vector3 hMix = CBGrab::Run(arm, vpA, vpB);   // el usuario en A, dibujo B
            const bool distinct = ((hAA - hBB).Length() > 1e-4f);
            const bool equalAA  = ((hMix - hAA).Length() <= 1e-6f);
            printf("      [consbind] A head desde A=(%.4f,%.4f,%.4f) desde B=(%.4f,%.4f,%.4f) distintas=%s\n",
                   hAA.x, hAA.y, hAA.z, hBB.x, hBB.y, hBB.z, distinct ? "si" : "NO <-- MAL");
            printf("      [consbind] A con el OTRO viewport dibujando en el medio: (%.4f,%.4f,%.4f) %s\n",
                   hMix.x, hMix.y, hMix.z,
                   equalAA ? "OK (mismo arrastre, un solo espacio local)"
                           : "<-- MAL (BoneGrabMotion3D mide en la vista del otro y eso va a head/tail)");
            if (!distinct || !equalAA) ok = false;
        }

        // ---- C: el transform de POSE (PoseW2N) ----
        //  Mismo armature. El transform de pose arranca por TECLADO (G/R/S) sin dibujar nada en
        //  el medio, asi que la matriz efectiva que agarra puede ser la del otro viewport.
        {
            InteractionMode = PoseMode; state = editNavigation;
            struct CBPose {
                static Vector3 Run(Armature* a, Viewport3D* vpUser, Viewport3D* vpLast) {
                    a->bones[0].poseT = Vector3(0, 0, 0);
                    Viewport3DActive = vpUser;
                    lastMouseX = 0.0f; lastMouseY = 0.0f;
                    state = editNavigation;
                    vpLast->BindView();      // el OTRO viewport dibujo el ultimo frame
                    PoseXformStart(1);
                    PoseXformMotion(40, 25);
                    Vector3 r = a->bones[0].poseT;
                    PoseXformCancel();
                    return r;
                }
            };
            const Vector3 pAA  = CBPose::Run(arm, vpA, vpA);
            const Vector3 pBB  = CBPose::Run(arm, vpB, vpB);
            const Vector3 pMix = CBPose::Run(arm, vpA, vpB);
            const bool distinct = ((pAA - pBB).Length() > 1e-4f);
            const bool equalAA  = ((pMix - pAA).Length() <= 1e-6f);
            printf("      [consbind] C poseT desde A=(%.4f,%.4f,%.4f) desde B=(%.4f,%.4f,%.4f) distintas=%s\n",
                   pAA.x, pAA.y, pAA.z, pBB.x, pBB.y, pBB.z, distinct ? "si" : "NO <-- MAL");
            printf("      [consbind] C con el OTRO viewport dibujando antes del G: (%.4f,%.4f,%.4f) %s\n",
                   pMix.x, pMix.y, pMix.z,
                   equalAA ? "OK (el mundo->nodo sale de la vista del usuario)"
                           : "<-- MAL (PoseW2N toma la matriz del otro viewport y la pose se guarda)");
            if (!distinct || !equalAA) ok = false;
            InteractionMode = ObjectMode;
        }

        // ---- B: el PINCEL de weight paint (WP3DPaint) ----
        //  Proyecta los vertices a pantalla con la matriz efectiva para saber cual esta abajo del
        //  cursor, y lo que escribe son PESOS de vertex group, que se serializan. Aca el constraint
        //  es un Copy Location de fuente "la vista" en el eje X: el objeto se planta en la X de la
        //  camara bindeada, asi que con la vista equivocada la malla ni siquiera cae abajo del
        //  pincel. (Un Billboard no serviria de sonda: al 100% se ve IGUAL desde cualquier vista,
        //  que es justo para lo que existe.)
        {
            Mesh* painted = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            painted->SetNameObj("Pintado");
            painted->GenerateRender();
            { W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
              c->sourceType = W3dConstraintSource::View;
              c->axisX = true; c->axisY = false; c->axisZ = false;
              painted->constraints.push_back(c); }
            DeselectAll(); ObjSelects.clear();
            painted->Select(); ObjSelects.push_back((Object*)painted); ActiveObj = (Object*)painted;
            InteractionMode = WeightPaint; state = editNavigation;
            WeightPaintEnsureMap(painted);
            // el cubo del editor proyecta sus esquinas a ~98 px del centro del viewport: con el
            // radio por defecto (40) el pincel no llegaria a ninguna y el trazo no escribiria nada
            const float previousRadius = BrushGet().radiusPx;
            BrushGet().radiusPx = 150.0f;

            struct CBPaint {
                // un trazo entero (click + un motion) desde 'vpUser', con 'vpLast' dibujando en
                // el medio. Devuelve los pesos del grupo 0, que es lo que termina en el archivo.
                static void Run(Mesh* m, Viewport3D* vpUser, Viewport3D* vpLast,
                                   std::vector<int>& verts, std::vector<float>& weights) {
                    for (size_t g = 0; g < m->vertexGroups.size(); g++) {
                        m->vertexGroups[g]->verts.clear(); m->vertexGroups[g]->weights.clear();
                    }
                    Viewport3DActive = vpUser;
                    leftMouseDown = true;
                    vpLast->BindView();
                    vpUser->button_left();                  // arranca el trazo (1ra pasada del pincel)
                    vpLast->BindView();                     // el OTRO viewport dibujo un frame
                    vpUser->event_mouse_motion(300, 200);   // 2da pasada: el centro del viewport
                    WeightPaintStrokeEnd();
                    leftMouseDown = false;
                    verts.clear(); weights.clear();
                    if (!m->vertexGroups.empty()) { verts = m->vertexGroups[0]->verts; weights = m->vertexGroups[0]->weights; }
                }
            };
            std::vector<int> vAA, vMix; std::vector<float> wAA, wMix;
            CBPaint::Run(painted, vpA, vpA, vAA, wAA);
            CBPaint::Run(painted, vpA, vpB, vMix, wMix);
            bool equal = (vAA.size() == vMix.size() && wAA.size() == wMix.size());
            for (size_t i = 0; equal && i < vAA.size(); i++) if (vAA[i] != vMix[i]) equal = false;
            for (size_t i = 0; equal && i < wAA.size(); i++) if (wAA[i] != wMix[i]) equal = false;
            const bool didPaint = !vAA.empty();
            printf("      [consbind] B pincel desde A: %d control-points pintados %s\n",
                   (int)vAA.size(), didPaint ? "OK" : "<-- MAL (el trazo no toco nada: el test seria vacio)");
            printf("      [consbind] B con el OTRO viewport dibujando en el medio: %d control-points %s\n",
                   (int)vMix.size(),
                   equal ? "OK (los pesos no dependen de quien dibujo ultimo)"
                           : "<-- MAL (WP3DPintar proyecta con la matriz de la otra vista y los pesos se guardan)");
            if (!didPaint || !equal) ok = false;
            BrushGet().radiusPx = previousRadius;
            InteractionMode = ObjectMode;
        }

        Viewport3DActive = vpPrevious;
        delete vpA; delete vpB;
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
        if (!ok) { err = "consbind: un sitio que mide en la transform EFECTIVA no bindea su vista"; return false; }
        printf("      [consbind] OK (huesos, pose y pincel miden en la vista del usuario, no en la del que dibujo ultimo)\n");
        return true;
    }

    // ============================================================================
    //  consedit: EL G/R/S DE EDIT MODE MIDE Y ESCRIBE EN EL MISMO ESPACIO.
    //
    //  El transform de sub-elementos toma el arrastre de la CAMARA (camRight/camUp), lo suma a
    //  la posicion de MUNDO de cada vertice y lo baja de vuelta a local para escribirlo. Si la
    //  ida sale de la transform BASE y la malla se DIBUJA con la EFECTIVA, lo que se ve moverse
    //  es R_efectiva * R_base^-1 * (el arrastre): con un billboard el vertice se va por el DOBLE
    //  del yaw de la camara y solo coincide con el mouse cuando el yaw es 0. Los arboles, la
    //  los coleccionables y los postes de una escena real son exactamente ese caso; con el objeto
    //  Constraint viejo -que ESCRIBIA la rotacion en el objeto- las dos eran la misma y no
    //  pasaba, o sea que es una regresion de la feature y deja el Edit Mode inusable.
    //
    //  LA FORMA DEL TEST: se pide lo unico que el usuario puede comprobar mirando la pantalla,
    //  que es que el vertice termine DONDE APUNTA EL MOUSE. Se compara la posicion DIBUJADA (la
    //  matriz efectiva por la posicion editable, con la vista del usuario bindeada) contra la
    //  cuenta de pantalla: para G el arrastre de la camara, para S/R el pivote y el eje que se
    //  DIBUJAN, y para el snap el punto al que se engancha el iman. Y se agrega lo que la
    //  efectiva obliga a cambio: el resultado no puede depender de que viewport dibujo ultimo.
    //  El billboard va a influencia 50 a proposito: al 100 el objeto gira solidario con la
    //  camara, la ida y vuelta se cancelaria sola y el test no probaria nada.
    // ============================================================================
    // ============================================================================
    //  recalcnorm: RECALCULATE NORMALS (Shift+N) Y SU TILDE "INSIDE".
    //
    //  probando el .deb: "recalcular normales le pongo shift+n y nada
    //  ocurre. le tildo interior y nada ocurre". Este test separa las dos mitades del camino
    //  para que la proxima vez no haya que adivinar cual fallo:
    //    A) la OPERACION del Core (Mesh::RecalculateOrientationEdit): con las caras dadas
    //       vuelta a mano, recalcular tiene que devolverlas a mirar para AFUERA;
    //    B) la tilde INSIDE: con inside=true las mismas caras tienen que quedar mirando para
    //       ADENTRO (que es lo que el panel "redo" re-corre al togglear la tilde);
    //    C) la puerta del EDITOR (LayoutRecalcNormals, la que cuelga de Shift+N y del menu):
    //       tiene que hacer lo mismo que llamar a la operacion directo.
    //  Se mide con el producto punto de la normal de cada cara contra la direccion "del centro
    //  de la malla hacia la cara", que es la definicion de "afuera" que usa el algoritmo.
    // ============================================================================
    if (cmd == "recalcnorm") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        AddCube();
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m) { err = "recalcnorm: no se creo el cubo"; return false; }
        InteractionMode = EditMode; UpdateActiveEditMesh();
        m->EnsureEdit();
        if (!m->edit || m->faces3d.empty() || !m->vertex) { err = "recalcnorm: el cubo no armo edit mesh"; return false; }

        // cuantas caras miran para AFUERA (normal Newell . direccion center->face > 0)
        struct Count {
            static int Outside(Mesh* mm) {
                int n = 0;
                for (size_t f = 0; f < mm->faces3d.size(); f++) {
                    const std::vector<int>& idx = mm->faces3d[f].idx;
                    if (idx.size() < 3) continue;
                    float nx=0, ny=0, nz=0; Vector3 fc(0,0,0);
                    for (size_t k = 0; k < idx.size(); k++) {
                        GLfloat* a = &mm->vertex[idx[k]*3];
                        GLfloat* b = &mm->vertex[idx[(k+1)%idx.size()]*3];
                        nx += (a[1]-b[1])*(a[2]+b[2]);
                        ny += (a[2]-b[2])*(a[0]+b[0]);
                        nz += (a[0]-b[0])*(a[1]+b[1]);
                        fc.x += a[0]; fc.y += a[1]; fc.z += a[2];
                    }
                    fc = fc * (1.0f/(float)idx.size());
                    Vector3 d(fc.x - mm->centerGeom.x, fc.y - mm->centerGeom.y, fc.z - mm->centerGeom.z);
                    if (nx*d.x + ny*d.y + nz*d.z > 0.0f) n++;
                }
                return n;
            }
            static void GiveTurn(Mesh* mm) {   // invierte el winding de TODAS las caras
                for (size_t f = 0; f < mm->faces3d.size(); f++) {
                    std::vector<int>& idx = mm->faces3d[f].idx;
                    for (int a = 0, b = (int)idx.size()-1; a < b; a++, b--) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
                }
            }
        };
        const int nFaces = (int)m->faces3d.size();
        const int base = Count::Outside(m);
        printf("      [recalcnorm] cubo recien creado: %d/%d caras para AFUERA\n", base, nFaces);

        // --- A: la OPERACION. Doy vuelta todo y recalculo: tienen que volver todas para afuera ---
        Count::GiveTurn(m);
        const int toReverse = Count::Outside(m);
        const bool didA = m->RecalculateOrientationEdit(false);
        const int afterA = Count::Outside(m);
        printf("      [recalcnorm] A operacion: %d afuera tras darlas vuelta -> recalcular (devolvio %d) -> %d/%d %s\n",
               toReverse, didA ? 1 : 0, afterA, nFaces, (didA && afterA == nFaces) ? "OK" : "MAL");
        if (!didA || afterA != nFaces) ok = false;

        // --- B: la tilde INSIDE. Con inside=true tienen que quedar TODAS para adentro ---
        const bool didB = m->RecalculateOrientationEdit(true);
        const int afterB = Count::Outside(m);
        printf("      [recalcnorm] B tilde Inside: (devolvio %d) -> %d/%d caras afuera (esperado 0) %s\n",
               didB ? 1 : 0, afterB, nFaces, (didB && afterB == 0) ? "OK" : "MAL");
        if (!didB || afterB != 0) ok = false;

        // --- C: LA PUERTA DEL EDITOR (la que usa Shift+N y el menu Face > Recalculate Normals) ---
        //     Desde el estado de B (todas para adentro), LayoutRecalcNormals tiene que dejarlas afuera.
        extern void LayoutRecalcNormals();
        LayoutRecalcNormals();
        const int afterC = Count::Outside(m);
        printf("      [recalcnorm] C puerta del editor (Shift+N): %d/%d caras afuera (esperado %d) %s\n",
               afterC, nFaces, nFaces, (afterC == nFaces) ? "OK" : "MAL");
        if (afterC != nFaces) ok = false;

        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        if (!ok) { err = "recalcnorm: recalcular normales no hace lo que dice (ver arriba)"; return false; }
        printf("      [recalcnorm] OK\n");
        return true;
    }

    if (cmd == "consedit") {
        bool ok = true;
        extern void RestartScene();
        const int pivotPrev = g_transformPivot;
        const int orientPrev = transformOrientation;
        const Vector3 cursorPrev = cursor3D.pos;

        // dos viewports con camaras DISTINTAS (mismo tamanio: lo unico que cambia es la mirada)
        Viewport3D* vpPrevious = (Viewport3D*)Viewport3DActive;
        Viewport3D* vpA = new Viewport3D(); vpA->Resize(600, 400);
        Viewport3D* vpB = new Viewport3D(); vpB->Resize(600, 400);
        vpA->pivot = Vector3(0, 0, 0); vpA->orbitDistance = 8.0f;
        vpB->pivot = Vector3(0, 0, 0); vpB->orbitDistance = 8.0f;
        vpA->viewRot = Quaternion::FromAxisAngle(Vector3(0, 1, 0), 90.0f); vpA->viewRot.normalize();
        vpB->viewRot = Quaternion::FromAxisAngle(Vector3(0, 1, 0), 20.0f); vpB->viewRot.normalize();
        vpA->RecalcOrbitPosition(); vpB->RecalcOrbitPosition();

        struct CEd {
            // cubo "Arbol" con un constraint de ROTACION, ya en Edit Mode y con la seleccion hecha.
            // tipo 0 = Billboard yaw a influencia 50; 2 = el mismo al 100 (el caso de los arboles del
            // billboards); 1 = Copy Rotation al 100 de una fuente girada (esa NO depende de la camara:
            // sirve para separar "constraint" de "vista"). NULL si algo no se pudo armar. 'target'
            // (opcional) devuelve un cubo SIN constraints para el snap.
            static Mesh* Scene(int type, bool all, Mesh** target) {
                extern void RestartScene();
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
                UndoClear();
                Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                m->SetNameObj("Arbol");
                if (type == 0 || type == 2) {
                    W3dConstraint* c = new W3dConstraint(W3dConstraintType::Billboard);
                    // ESTE test mide justamente el G/R/S CON el constraint puesto, asi que necesita
                    // que se aplique EN Edit Mode: la tilde arranca APAGADA (W3dConstraint.h) y sin
                    // esto el objeto se editaria en su transform real y el test no probaria nada.
                    c->showEdit = true;
                    c->bbYaw = true; c->bbPitch = false;
                    c->influence = (type == 2) ? 100.0f : 50.0f;
                    m->constraints.push_back(c);
                } else {
                    Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                    source->SetNameObj("Fuente");
                    source->SetRotEuler(Vector3(0.0f, 60.0f, 0.0f));
                    W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyRotation);
                    c->showEdit = true;   // idem: se mide el transform CON el constraint aplicado
                    c->axisX = c->axisY = c->axisZ = true; c->influence = 100.0f;
                    c->sourceType = W3dConstraintSource::Object;
                    c->sourceObj = source; c->sourceName = source->name;
                    m->constraints.push_back(c);
                }
                if (target) {
                    Mesh* t = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                    t->SetNameObj("Target");
                    t->pos = Vector3(0.0f, 0.5f, 2.0f);   // al costado de la malla, dentro de la vista A
                    t->GenerateRender();                  // el snap lee vertex[] (los GPU verts)
                    *target = t;
                }
                DeselectAll(); ObjSelects.clear();
                m->Select(); ObjSelects.push_back((Object*)m); ActiveObj = (Object*)m;
                LayoutToggleEditMode();
                if (InteractionMode != EditMode) return NULL;
                m->EnsureEdit();
                if (!m->edit || m->edit->pos.size() < 3) return NULL;
                EditSelectMode = SelVertex;
                m->edit->SelectAll(all);
                if (!all) m->edit->ToggleVert(0, true);
                return m;
            }
            // posicion DIBUJADA del vertice editable k: la matriz EFECTIVA (la misma con la que se
            // dibuja la malla, con la vista del usuario bindeada) por su posicion EDITABLE.
            static Vector3 Drawn(Mesh* m, Viewport3D* vp, int k) {
                vp->BindView();
                Matrix4 W; m->GetWorldMatrix(W);
                return W * Vector3(m->edit->pos[k*3], m->edit->pos[k*3+1], m->edit->pos[k*3+2]);
            }
            static void Exit() { if (InteractionMode == EditMode) LayoutToggleEditMode(); }
        };

        // --- A: G LIBRE con un Billboard. El vertice tiene que terminar donde apunta el mouse. ---
        {
            Mesh* m = CEd::Scene(0, false, NULL);
            if (!m) { printf("      [consedit] A no se pudo armar la escena <-- MAL\n"); ok = false; }
            else {
                // sin esto el test seria un adorno: la matriz efectiva TIENE que depender de la vista
                Matrix4 wA, wB;
                vpA->BindView(); m->GetWorldMatrix(wA);
                vpB->BindView(); m->GetWorldMatrix(wB);
                const bool depends = !W3dConstraintTest::MatNear(wA, wB, 1e-4f);

                Viewport3DActive = vpA; vpA->RecalcOrbitPosition(); // los ejes de camara son los de ESTA vista
                const Vector3 before = CEd::Drawn(m, vpA, 0);
                const int dx = 40, dy = -25; const float sp = 0.01f;
                const Vector3 camR = vpA->viewRot * Vector3(1, 0, 0);
                const Vector3 camU = vpA->viewRot * Vector3(0, 1, 0);
                const Vector3 expected = before + camR*((float)dx*sp) + camU*(-(float)dy*sp);
                g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
                EditXformStart(translation, ViewAxis);
                EditXformTranslation(dx, dy, sp);
                const Vector3 after = CEd::Drawn(m, vpA, 0);
                EditXformCancel();
                const float e = (after - expected).Length();
                const bool good = (e < 1e-4f);
                printf("      [consedit] A la efectiva depende de la vista: %s\n",
                       depends ? "si (el test mide algo)" : "NO (el test seria vacio) <-- MAL");
                printf("      [consedit] A G libre: el vertice se dibuja en (%.4f,%.4f,%.4f), el mouse pide (%.4f,%.4f,%.4f) error=%.5f %s\n",
                       after.x, after.y, after.z, expected.x, expected.y, expected.z, e,
                       good ? "OK" : "<-- MAL (el arrastre se convierte a local con otra rotacion que la que dibuja)");
                if (!good || !depends) ok = false;
                CEd::Exit();
            }
        }

        // --- B: el MISMO arrastre desde el viewport A, cambiando solo quien dibujo (o sea: quien
        //     bindeo) el ultimo frame. Lo que se escribe -y se guarda- tiene que ser IDENTICO. ---
        {
            struct CDrag {
                // un arrastre entero desde 'vpUser' con 'vpLast' dibujando justo antes del G.
                // Devuelve las posiciones EDITABLES, que son lo que va al .w3d.
                static std::vector<float> Run(Viewport3D* vpUser, Viewport3D* vpLast) {
                    Mesh* m = CEd::Scene(0, false, NULL);   // escena nueva: arranca siempre igual
                    if (!m) return std::vector<float>();
                    Viewport3DActive = vpUser; vpUser->RecalcOrbitPosition();
                    vpLast->BindView();                   // el OTRO viewport dibujo el ultimo frame
                    EditXformStart(translation, ViewAxis);
                    EditXformTranslation(40, -25, 0.01f);
                    std::vector<float> r = m->edit->pos;
                    EditXformCancel();
                    Exit();
                    return r;
                }
                static void Exit() { if (InteractionMode == EditMode) LayoutToggleEditMode(); }
            };
            g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
            const std::vector<float> pAA  = CDrag::Run(vpA, vpA);
            const std::vector<float> pBB  = CDrag::Run(vpB, vpB);
            const std::vector<float> pMix = CDrag::Run(vpA, vpB);
            float dif = 0.0f;
            bool sameLength = (!pAA.empty() && pAA.size() == pBB.size() && pAA.size() == pMix.size());
            if (sameLength) for (size_t i = 0; i < pAA.size(); i++) {
                float d = pAA[i] - pBB[i]; if (d < 0) d = -d; if (d > dif) dif = d;
            }
            bool equal = sameLength;
            for (size_t i = 0; equal && i < pAA.size(); i++) if (pAA[i] != pMix[i]) equal = false;
            const bool distinct = sameLength && (dif > 1e-4f);
            printf("      [consedit] B el mismo arrastre desde dos vistas escribe distinto: %s (peor %.5f)\n",
                   distinct ? "si (el test mide algo)" : "NO (el test seria vacio) <-- MAL", dif);
            printf("      [consedit] B con el OTRO viewport dibujando antes del G: %s\n",
                   equal ? "OK (un solo espacio local: el de la view del usuario)"
                           : "<-- MAL (el snapshot toma la matriz efectiva del otro viewport y eso va a los vertices)");
            if (!equal || !distinct) ok = false;
        }

        // --- C: lo mismo con COPY ROTATION (una fuente girada 60 grados, sin camara de por medio):
        //     el problema no es "el billboard", es que la malla se dibuje girada. ---
        {
            Mesh* m = CEd::Scene(1, false, NULL);
            if (!m) { printf("      [consedit] C no se pudo armar la escena <-- MAL\n"); ok = false; }
            else {
                Viewport3DActive = vpA; vpA->RecalcOrbitPosition();
                const Vector3 before = CEd::Drawn(m, vpA, 0);
                const int dx = -30, dy = 18; const float sp = 0.01f;
                const Vector3 camR = vpA->viewRot * Vector3(1, 0, 0);
                const Vector3 camU = vpA->viewRot * Vector3(0, 1, 0);
                const Vector3 expected = before + camR*((float)dx*sp) + camU*(-(float)dy*sp);
                g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
                EditXformStart(translation, ViewAxis);
                EditXformTranslation(dx, dy, sp);
                const Vector3 after = CEd::Drawn(m, vpA, 0);
                EditXformCancel();
                const float e = (after - expected).Length();
                const bool good = (e < 1e-4f);
                printf("      [consedit] C G libre con Copy Rotation: error contra el mouse=%.5f %s\n", e,
                       good ? "OK" : "<-- MAL");
                if (!good) ok = false;
                CEd::Exit();
            }
        }

        // --- D: ESCALA por el eje X y ROTACION por el eje de la vista, con todos los verts
        //     seleccionados (con uno solo el pivote ES el vertice y no se moveria nada). El pivote
        //     y el eje son los que se DIBUJAN, asi que la cuenta esperada se arma con ellos. ---
        {
            Mesh* m = CEd::Scene(0, true, NULL);
            if (!m) { printf("      [consedit] D no se pudo armar la escena <-- MAL\n"); ok = false; }
            else {
                Viewport3DActive = vpA; vpA->RecalcOrbitPosition();
                g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
                const int nK = (int)m->edit->pos.size() / 3;
                std::vector<Vector3> before((size_t)nK);
                for (int k = 0; k < nK; k++) before[(size_t)k] = CEd::Drawn(m, vpA, k);
                // pivote DIBUJADO = promedio de los verts dibujados (la matriz es afin: el promedio conmuta)
                Vector3 piv(0, 0, 0);
                for (int k = 0; k < nK; k++) piv += before[(size_t)k];
                piv = piv * (1.0f / (float)nK);

                EditXformStart(EditScale, X);
                const Vector3 axisS = AxisOriented(*(Object*)m, X); // el eje que se dibuja (ya con estado=EditScale)
                EditXformScale(10, 0, 0.05f);
                const float amt = EditXformScaleFactor() - 1.0f;
                float worstS = 0.0f;
                for (int k = 0; k < nK; k++) {
                    const Vector3 off = before[(size_t)k] - piv;
                    const Vector3 esp = piv + off + axisS*(off.Dot(axisS)*amt);
                    const float e = (CEd::Drawn(m, vpA, k) - esp).Length();
                    if (e > worstS) worstS = e;
                }
                EditXformCancel();
                const bool goodS = (worstS < 1e-4f) && (amt > 0.1f);
                printf("      [consedit] D scale por el eje X (factor %.2f): peor error contra el eje dibujado=%.5f %s\n",
                       1.0f + amt, worstS, goodS ? "OK" : "<-- MAL (la malla se estira por un eje que no es el que se ve)");
                if (!goodS) ok = false;

                const Vector3 camF = vpA->viewRot * Vector3(0, 0, -1);
                EditXformStart(rotation, ViewAxis);
                EditXformRotAxis(30, 0);            // el angulo del drag: (dx+dy)*0.1 grados
                const Quaternion q = Quaternion::FromAxisAngle(camF, 3.0f);
                float worstR = 0.0f;
                for (int k = 0; k < nK; k++) {
                    const Vector3 esp = piv + q*(before[(size_t)k] - piv);
                    const float e = (CEd::Drawn(m, vpA, k) - esp).Length();
                    if (e > worstR) worstR = e;
                }
                EditXformCancel();
                const bool goodR = (worstR < 1e-4f);
                printf("      [consedit] D rotar 3 grados por el eje de la vista: peor error=%.5f %s\n",
                       worstR, goodR ? "OK" : "<-- MAL (la seleccion no gira alrededor del pivote que se dibuja)");
                if (!goodR) ok = false;
                CEd::Exit();
            }
        }

        // --- E: el SNAP. SnapFindTarget devuelve un punto del mundo EFECTIVO (proyecta a pantalla
        //     lo que se DIBUJA) y se compara contra world0: si world0 fuera de otro espacio, el iman
        //     se veria enganchar en un lado y el vertice quedaria en otro. ---
        {
            Mesh* tgt = NULL;
            Mesh* m = CEd::Scene(0, false, &tgt);
            if (!m || !tgt || !tgt->vertex || tgt->vertexSize <= 0) {
                printf("      [consedit] E no se pudo armar la escena del snap <-- MAL\n"); ok = false;
            } else {
                vpA->BindView();
                Matrix4 Wt; tgt->GetWorldMatrix(Wt);
                const Vector3 wp = Wt * Vector3(tgt->vertex[0], tgt->vertex[1], tgt->vertex[2]);
                float sx = 0, sy = 0;
                const bool inScreen = vpA->ProjectPoint(wp, sx, sy);
                const SnapCfg snapPrevious = g_snap;
                g_snap.enabled = true; g_snap.afMove = true;
                g_snap.base = SNAP_CLOSEST; g_snap.target = SNAP_VERTEX;
                g_snap.tsEdited = false; g_snap.tsActive = false; g_snap.tsNonEdited = true;
                g_snap.faceProject = false; g_snap.faceNearest = false;
                g_snapCurX = (int)(sx + (float)vpA->x); g_snapCurY = (int)(sy + (float)vpA->y);
                Viewport3DActive = vpA; vpA->RecalcOrbitPosition();
                g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
                EditXformStart(translation, ViewAxis);
                EditXformTranslation(5, 0, 0.01f);
                const bool hooked = g_snapHit;
                const Vector3 draw = CEd::Drawn(m, vpA, 0);
                EditXformCancel();
                g_snap = snapPrevious;
                const float e = (draw - wp).Length();
                const bool good = inScreen && hooked && (e < 1e-4f);
                printf("      [consedit] E snap a un vertice: engancho=%s | el vertice se dibuja a %.5f del target %s\n",
                       hooked ? "si" : "NO", e,
                       good ? "OK" : "<-- MAL (el iman y el vertice viven en espacios distintos)");
                if (!good) ok = false;
                CEd::Exit();
            }
        }

        // --- F: el argumento de que la EFECTIVA no hornea la camara, con numeros. Con un billboard
        //     al 100 (los billboards de un nivel) la orientacion del objeto ES la de la camara, asi que
        //     R_efectiva^-1 * camRight da (1,0,0) EXACTO: el mismo arrastre escribe lo mismo desde
        //     cualquier vista. Es la version BASE la que deja la camara adentro del vertice
        //     (R_base^-1 * camRight depende del yaw), o sea que la efectiva es MAS determinista. ---
        {
            struct CDrag100 {
                static std::vector<float> Run(Viewport3D* vp) {
                    Mesh* m = CEd::Scene(2, false, NULL);
                    if (!m) return std::vector<float>();
                    Viewport3DActive = vp; vp->RecalcOrbitPosition();
                    EditXformStart(translation, ViewAxis);
                    EditXformTranslation(40, -25, 0.01f);
                    std::vector<float> r = m->edit->pos;
                    EditXformCancel();
                    if (InteractionMode == EditMode) LayoutToggleEditMode();
                    return r;
                }
            };
            g_transformPivot = PivotMedian; transformOrientation = GlobalOrient;
            const std::vector<float> pA = CDrag100::Run(vpA);
            const std::vector<float> pB = CDrag100::Run(vpB);
            float worstPer = 0.0f;
            const bool sameLength = (!pA.empty() && pA.size() == pB.size());
            if (sameLength) for (size_t i = 0; i < pA.size(); i++) {
                float d = pA[i] - pB[i]; if (d < 0) d = -d; if (d > worstPer) worstPer = d;
            }
            const bool good = sameLength && (worstPer < 1e-5f);
            printf("      [consedit] F billboard al 100: el mismo arrastre desde dos camaras escribe la misma malla (peor %.7f) %s\n",
                   worstPer, good ? "OK (la vista se cancela: no queda horneada en el vertice)"
                              : "<-- MAL (lo que se guarda depende de donde estaba mirando la camara)");
            if (!good) ok = false;
        }

        // Ctrl temporarily inverts the magnet, including when the pointer stays still.
        for (int mode = ObjectMode; mode <= EditMode; ++mode) {
            Mesh* target = NULL;
            Mesh* mesh = CEd::Scene(0, true, &target);
            if (!mesh || !target) { ok = false; break; }
            if (mode == ObjectMode) CEd::Exit();
            else {
                mesh->edit->ToggleVert(0, true);
                mesh->edit->ToggleVert(1, false);
            }
            Viewport3DActive = vpA;
            vpA->BindView();
            Matrix4 world; target->GetWorldMatrix(world);
            const Vector3 point = world * Vector3(target->vertex[0], target->vertex[1], target->vertex[2]);
            float sx = 0.0f, sy = 0.0f;
            if (!vpA->ProjectPoint(point, sx, sy)) { ok = false; break; }
            const SnapCfg snapBefore = g_snap;
            const bool ctrlBefore = LCtrlPressed;
            g_snap.base = SNAP_CLOSEST; g_snap.target = SNAP_VERTEX;
            g_snap.tsEdited = g_snap.tsActive = false; g_snap.tsNonEdited = true;
            g_snap.afMove = g_snap.afRot = g_snap.afScale = true;
            g_snap.faceProject = g_snap.faceNearest = false;
            g_transformPivot = PivotCursor3D;
            cursor3D.pos = Vector3();
            transformOrientation = GlobalOrient;
            const int operations[] = {translation, rotation, EditScale};
            for (int i = 0; i < 3; ++i) {
                const int op = operations[i];
                g_snap.enabled = LCtrlPressed = false;
                const int axis = op == EditScale ? XYZ : ViewAxis;
                if (mode == EditMode) EditXformStart(op, axis);
                else if (op == translation) BeginTranslate();
                else if (op == rotation) BeginRotate();
                else BeginScale();
                g_snapCurX = vpA->x + (int)sx; g_snapCurY = vpA->y + (int)sy;
                if (mode == EditMode) EditXformNumValue(op == rotation ? 17.0f : 1.2f, true);
                else SetNumericTransform(op == rotation ? 17.0f : 1.2f, true);
                g_xformFirstMov = false;
                const std::vector<float> rawVertices = mode == EditMode ? mesh->edit->pos : std::vector<float>();
                const Vector3 rawPos = mesh->pos, rawScale = mesh->scale;
                const Quaternion rawRot = mesh->Rot();
                std::string keyError;
                const bool pressed = W3dRunCommand("key Left_Ctrl down", keyError);
                const bool temporaryOn = g_snapHit && !g_snap.enabled;
                const bool released = W3dRunCommand("key Left_Ctrl up", keyError);
                const bool restored = !g_snapHit && (mode == EditMode ? rawVertices == mesh->edit->pos :
                    (mesh->pos - rawPos).Length() < 1e-6f && (mesh->scale - rawScale).Length() < 1e-6f &&
                    (mesh->Rot() * Vector3(1, 2, 3) - rawRot * Vector3(1, 2, 3)).Length() < 1e-6f);
                g_snap.enabled = true;
                W3dRefresh3DTransformSnap();
                const bool persistentOn = g_snapHit;
                LCtrlPressed = true;
                W3dRefresh3DTransformSnap();
                const bool temporaryOff = !g_snapHit && g_snap.enabled;
                LCtrlPressed = false;
                W3dRefresh3DTransformSnap();
                const bool persistentRestored = g_snapHit && g_snap.enabled;
                const bool pass = pressed && released && temporaryOn && restored && persistentOn &&
                                  temporaryOff && persistentRestored;
                printf("      [consedit] Ctrl snap mode=%d op=%d on=%d raw=%d enabled=%d off=%d restored=%d\n",
                       mode, op, temporaryOn, restored, persistentOn, temporaryOff, persistentRestored);
                if (!pass) ok = false;
                if (mode == EditMode) EditXformCancel();
                else Cancel();
            }
            g_snap = snapBefore;
            LCtrlPressed = ctrlBefore;
        }
        CEd::Exit();
        Viewport3DActive = vpPrevious;
        delete vpA; delete vpB;
        g_transformPivot = pivotPrev; transformOrientation = orientPrev;
        cursor3D.pos = cursorPrev;
        state = editNavigation;
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; UndoClear();
        if (!ok) { err = "consedit: el transform de Edit Mode no escribe en el espacio en el que dibuja"; return false; }
        printf("      [consedit] OK (G/R/S y el snap de Edit Mode caen donde apunta el mouse, con cualquier viewport dibujando)\n");
        return true;
    }

    // ============================================================================
    //  conshijo : LOS HIJOS DE UN BILLBOARD LO SIGUEN.
    //  Un constraint modifica la matriz LOCAL del objeto, y GetWorldMatrix compone la cadena
    //  entera con GetMatrix de cada eslabon: o sea que el hijo de un billboard gira con el
    //  padre sin saber que existen los constraints, y sin que su propio 'pos' local cambie.
    //  Lo que atrapa: alguien que "optimiza" GetWorldMatrix salteando la evaluacion de los
    //  ancestros. No se rompe nada visible en el padre; los hijos se quedan clavados.
    // ============================================================================
    if (cmd == "conschild") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* parent = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        parent->SetNameObj("Cartel");
        parent->pos = Vector3(0.0f, 0.0f, 0.0f);
        Mesh* child = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        child->SetNameObj("Colgante");
        child->pos = Vector3(0.0f, 0.0f, 2.0f);
        // colgarlo del padre a mano. El 'Parent ? Parent : SceneCollection' NO es defensivo: un
        // objeto de PRIMER NIVEL nace con Parent NULL pero SI esta en SceneCollection->Childrens
        // (ver el ctor de Object), asi que mirando solo Parent no se lo saca de ahi y queda en DOS
        // listas -> W3dFreeSubtree lo libera dos veces y el proceso se cae en el proximo
        // RestartScene, o sea en el test SIGUIENTE y no en este.
        { Object* previous = child->Parent ? child->Parent : SceneCollection;
          if (previous) { std::vector<Object*>& hs = previous->Childrens;
            for (size_t i = 0; i < hs.size(); i++) if (hs[i] == child) { hs.erase(hs.begin() + i); break; } } }
        child->Parent = parent; parent->Childrens.push_back(child);

        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        bb->bbYaw = true; bb->bbPitch = false;
        parent->constraints.push_back(bb);

        W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 90.0f, 0.0f);    // objetivo del billboard: yaw 90+180
        Matrix4 h1; child->GetWorldMatrix(h1);
        W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 0.0f, 0.0f);
        Matrix4 h2; child->GetWorldMatrix(h2);

        // el hijo se movio EN MUNDO al girar el padre (esta a 2 de distancia del pivote)
        const Vector3 p1 = W3dConstraintTest::Translation(h1), p2 = W3dConstraintTest::Translation(h2);
        const float dist = (p1 - p2).Length();
        const bool continued = (dist > 1.0f);
        // ...y su 'pos' LOCAL no cambio ni un pelo
        const bool localStill = (child->pos.x == 0.0f && child->pos.y == 0.0f && child->pos.z == 2.0f);
        printf("      [conshijo] mundo del hijo (%.3f,%.3f,%.3f) -> (%.3f,%.3f,%.3f), se movio %.3f=%s local intact=%s\n",
               p1.x, p1.y, p1.z, p2.x, p2.y, p2.z, dist,
               continued ? "si" : "<-- MAL (GetWorldMatrix no compone la matriz constrenida del padre)",
               localStill ? "si" : "NO");
        if (!continued || !localStill) ok = false;

        // el mundo del hijo ES la composicion padre-efectivo * hijo-local, sin atajos
        {
            Matrix4 Wp, Lh, expected, real;
            parent->GetMatrix(Wp); child->GetMatrix(Lh);
            expected = Wp * Lh;
            child->GetWorldMatrix(real);
            const bool composes = W3dConstraintTest::EqualMatExact(expected, real);
            printf("      [conshijo] mundo(hijo) == GetMatrix(padre) * GetMatrix(hijo): %s\n",
                   composes ? "OK" : "<-- MAL");
            if (!composes) ok = false;
        }

        // y la version BASE ignora el billboard del padre en las dos vistas (es la que se hornea)
        {
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 90.0f, 0.0f);
            Matrix4 b1; child->GetWorldMatrixBase(b1);
            W3dConstraintTest::Bind(Vector3(0, 0, 0), 0.0f, 0.0f, 0.0f);
            Matrix4 b2; child->GetWorldMatrixBase(b2);
            const bool raw = W3dConstraintTest::EqualMatExact(b1, b2);
            printf("      [conshijo] la matriz de mundo BASE del hijo no depende de la vista: %s\n",
                   raw ? "OK" : "<-- MAL (la cadena Base esta llamando a GetMatrix en algun eslabon)");
            if (!raw) ok = false;
        }

        if (!ok) { err = "conschild: el hijo no sigue la transform constrenida de su padre"; return false; }
        printf("      [conshijo] OK (el hijo gira con el billboard del padre y su local no cambia)\n");
        return true;
    }

    // ============================================================================
    //  consskin : EL SKINNING NO SE ENTERA DE LA CAMARA.
    //  El skinning deforma vertices en el espacio de la MALLA con las matrices de los huesos,
    //  y su cache va por (frame, poseSerial) (SkinMesh, libs/Whisk3DCore/animation/
    //  SkeletalAnimation.cpp). Un constraint solo cambia la matriz del NODO, o sea la de
    //  afuera: los vertices skineados tienen que salir IDENTICOS mire quien mire. Si alguien
    //  mete la vista en esa cuenta, el cache pasa a ser invalido una vez por viewport y por
    //  frame y el N95 se cae de rendimiento sin que nada se vea mal.
    // ============================================================================
    if (cmd == "consskin") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigCartel");
        { W3dBone r; r.name = "root";  r.parent = -1; r.head = Vector3(0,0,0); r.tail = Vector3(0,1,0); a->bones.push_back(r); }
        { W3dBone c; c.name = "child"; c.parent = 0;  c.head = Vector3(0,1,0); c.tail = Vector3(0,2,0); a->bones.push_back(c); }
        PrepareAuthoredSkin(a);
        // una POSE de verdad, para que "los vertices salen iguales" no sea una frase vacia: en
        // reposo el skinning es la identidad y comparar dos identidades no prueba nada.
        EvaluatePoseSkeleton(a, CurrentFrame);           // fija el frame y deja la pose en rest
        a->bones[1].poseR = Vector3(0.0f, 0.0f, 35.0f);  // el hueso de arriba, doblado
        a->poseDirty = true;                             // "posado a mano": no se relee de la curva

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Piel");
        m->GenerateRender();
        WeightPaintEnsureMap(m);
        VertexGroup* vgr = new VertexGroup("root");
        VertexGroup* vgc = new VertexGroup("child");
        { std::vector<char> done(m->vertexSize, 0);
          for (int i = 0; i < m->vertexSize; i++) {
              int cp = (i < (int)m->vertCtrlPoint.size()) ? m->vertCtrlPoint[i] : -1;
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1;
              if (m->vertex[i*3+1] > 0.0f) { vgc->verts.push_back(cp); vgc->weights.push_back(1.0f); }
              else                          { vgr->verts.push_back(cp); vgr->weights.push_back(1.0f); }
          } }
        m->vertexGroups.push_back(vgr); m->vertexGroups.push_back(vgc);
        m->skinArmature = a;

        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        bb->bbYaw = true; bb->bbPitch = true;
        m->constraints.push_back(bb);

        // --- vista A ---
        W3dConstraintTest::Bind(Vector3(7, 2, 0), -15.0f, 100.0f, 0.0f);
        m->lastSkinFrame = -999999; SkinMesh(m);
        if (!m->skinVertex) { err = "consskin: la malla no se skineo (sin skinVertex)"; return false; }
        std::vector<float> vA(m->skinVertex, m->skinVertex + m->vertexSize * 3);
        Matrix4 nodeA; m->GetMatrix(nodeA);

        // --- vista B: se fuerza el re-skinning para que NO conteste el cache ---
        W3dConstraintTest::Bind(Vector3(-3, -5, 9), 48.0f, -62.0f, 0.0f);
        m->lastSkinFrame = -999999; SkinMesh(m);
        std::vector<float> vB(m->skinVertex, m->skinVertex + m->vertexSize * 3);
        Matrix4 nodeB; m->GetMatrix(nodeB);

        int distinct = 0;
        for (size_t i = 0; i < vA.size(); i++) if (vA[i] != vB[i]) distinct++;
        const bool skinEqual = (distinct == 0 && !vA.empty());
        const bool nodeChanges = !W3dConstraintTest::MatNear(nodeA, nodeB, 1e-4f);
        // y la deformacion existe: si la malla saliera sin skinnear, "iguales" no probaria nada
        double maxd = 0;
        for (int i = 0; i < m->vertexSize * 3; i++) {
            const double d = fabs((double)vA[i] - (double)m->vertex[i]);
            if (d > maxd) maxd = d;
        }
        printf("      [consskin] %d vertices, floats distintos entre las dos vistas=%d (esperado 0) %s\n",
               m->vertexSize, distinct, skinEqual ? "OK" : "<-- MAL (la vista se metio en el skinning)");
        printf("      [consskin] la matriz del NODO si cambia con la vista=%s | deformacion maxima %.4f (>0: si skinneo) %s\n",
               nodeChanges ? "si" : "NO", maxd, (nodeChanges && maxd > 1e-4) ? "OK" : "<-- MAL");
        if (!skinEqual || !nodeChanges || maxd <= 1e-4) ok = false;

        // el cache sigue contestando con la MISMA pose aunque cambie la vista: se ensucia un
        // vertice a mano y si nadie lo pisa es que no se re-skinneo (la vista no invalida nada)
        {
            m->skinVertex[0] = -12345.0f;
            W3dConstraintTest::Bind(Vector3(0, 0, 12), 0.0f, 0.0f, 0.0f);   // tercera vista
            SkinMesh(m);
            const bool cached = (m->skinVertex[0] == -12345.0f);
            printf("      [consskin] tercera vista sin cambiar la pose: el cache contesta (no re-skinnea)=%s\n",
                   cached ? "OK" : "<-- MAL (algo invalida el cache del skinning por vista)");
            if (!cached) ok = false;
        }

        if (!ok) { err = "consskin: el resultado del skinning depende de la vista"; return false; }
        printf("      [consskin] OK (los vertices skineados son los mismos en las dos vistas; solo cambia el nodo)\n");
        return true;
    }

    // ============================================================================
    //  consescala : PADRE CON ESCALA NO UNIFORME Y PADRE ESPEJADO.
    //  El evaluador trabaja en MUNDO, asi que necesita la ORIENTACION del padre, y sacarla de
    //  una matriz de mundo no siempre se puede: Quaternion::FromMatrix (Quaternion.cpp:100)
    //  ASUME una base ortonormal y con cualquier otra devuelve basura EN SILENCIO, que es la
    //  peor forma de fallar. W3dMatrixQuat normaliza las columnas (o sea que se come la
    //  escala, que es lo que se quiere) y se RINDE cuando el determinante es negativo: una
    //  base espejada no es una rotacion y no hay quaternion que la describa. En ese caso los
    //  constraints de ROTACION se saltean con un aviso y los de POSICION siguen andando.
    // ============================================================================
    if (cmd == "consscale") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        source->SetNameObj("Fuente");
        source->pos = Vector3(5.0f, 1.0f, -2.0f);
        source->SetRotEuler(Vector3(0.0f, 70.0f, 0.0f));

        struct IsHelp {
            static Mesh* Hang(Mesh* parent, const char* name) {
                Mesh* h = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                h->SetNameObj(name);
                h->pos = Vector3(0.5f, 0.25f, -0.75f);
                // 'Parent ? Parent : SceneCollection': un objeto de primer nivel nace con Parent
                // NULL pero SI esta en SceneCollection->Childrens (ver el ctor de Object). Sin esto
                // queda en DOS listas y se libera dos veces (ver conshijo).
                { Object* previous = h->Parent ? h->Parent : SceneCollection;
                  if (previous) { std::vector<Object*>& hs = previous->Childrens;
                    for (size_t i = 0; i < hs.size(); i++) if (hs[i] == h) { hs.erase(hs.begin() + i); break; } } }
                h->Parent = (Object*)parent; parent->Childrens.push_back((Object*)h);
                return h;
            }
        };

        // --- A: escala NO UNIFORME. Normalizando las columnas la base sigue siendo una
        //        rotacion honesta: el constraint tiene que APLICARSE, sin basura. ---
        {
            Mesh* p = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            p->SetNameObj("PadreEstirado");
            p->pos = Vector3(-1.0f, 0.0f, 3.0f);
            p->SetRotEuler(Vector3(12.0f, 40.0f, -5.0f));
            p->scale = Vector3(1.0f, 3.0f, 0.5f);
            Mesh* h = IsHelp::Hang(p, "HijoEstirado");
            W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
            cr->sourceObj = (Object*)source; cr->sourceName = source->name;
            h->constraints.push_back(cr);
            Matrix4 M, base;
            h->GetMatrix(M); h->GetMatrixBase(base);
            const bool sane = W3dConstraintTest::MatFinite(M);
            const bool applied = !W3dConstraintTest::MatNear(M, base, 1e-3f);
            printf("      [consescala] A padre con escala (1,3,0.5): matriz finita=%s el constraint aplico=%s %s\n",
                   sane ? "si" : "NO", applied ? "si" : "NO", (sane && applied) ? "OK" : "<-- MAL");
            if (!sane || !applied) ok = false;
        }

        // --- B: padre ESPEJADO (det < 0). La rotacion se saltea, la posicion no. ---
        {
            Mesh* p = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            p->SetNameObj("PadreEspejo");
            p->pos = Vector3(2.0f, -1.0f, 0.0f);
            p->SetRotEuler(Vector3(0.0f, 25.0f, 0.0f));
            p->scale = Vector3(-1.0f, 1.0f, 1.0f);          // determinante negativo
            Mesh* h = IsHelp::Hang(p, "HijoEspejo");
            W3dConstraint* cr = new W3dConstraint(W3dConstraintType::CopyRotation);
            cr->sourceObj = (Object*)source; cr->sourceName = source->name;
            h->constraints.push_back(cr);

            Matrix4 M, base;
            h->GetMatrix(M); h->GetMatrixBase(base);
            const bool sane = W3dConstraintTest::MatFinite(M);
            // la rotacion queda como la base (el constraint se salteo), sin basura
            const bool skip    = W3dConstraintTest::Rot3x3Near(M, base, 1e-4f);
            const int notices1 = W3dConstraintTest::LinesContaining("mirrored");
            for (int i = 0; i < 25; i++) { Matrix4 t; h->GetMatrix(t); }
            const int notices2 = W3dConstraintTest::LinesContaining("mirrored");
            const bool noticeUnique = (notices1 >= 1 && notices2 == notices1);
            printf("      [consescala] B padre espejado: finita=%s rotacion = la base (salteado)=%s avisos %d -> %d (uno solo)=%s\n",
                   sane ? "si" : "NO", skip ? "si" : "<-- MAL (FromMatrix devolvio basura)",
                   notices1, notices2, noticeUnique ? "si" : "NO");
            if (!sane || !skip || !noticeUnique) ok = false;

            // ...pero el Copy Location bajo el MISMO padre espejado sigue funcionando
            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->sourceObj = (Object*)source; cl->sourceName = source->name;
            h->constraints.push_back(cl);
            Matrix4 M2; h->GetMatrix(M2);
            Matrix4 W; h->GetWorldMatrix(W);
            const Vector3 world = W3dConstraintTest::Translation(W), destination = source->GetGlobalPosition();
            const bool posOk = (W3dConstraintTest::MatFinite(M2) &&
                                W3dConstraintTest::Near(world.x, destination.x, 1e-3f) &&
                                W3dConstraintTest::Near(world.y, destination.y, 1e-3f) &&
                                W3dConstraintTest::Near(world.z, destination.z, 1e-3f));
            printf("      [consescala] B con padre espejado la POSICION si se copia: (%.3f,%.3f,%.3f) vs (%.3f,%.3f,%.3f) %s\n",
                   world.x, world.y, world.z, destination.x, destination.y, destination.z, posOk ? "OK" : "<-- MAL");
            if (!posOk) ok = false;
        }

        // --- C: escala CERO en un eje: no hay orientacion que sacar, W3dMatrixQuat se rinde ---
        {
            Matrix4 flat; flat.Identity(); flat.m[5] = 0.0f;
            Quaternion q(0.5f, 0.5f, 0.5f, 0.5f);           // un valor reconocible
            const bool performed = !W3dMatrixQuat(flat, q);
            const bool intact = (q.w == 0.5f && q.x == 0.5f && q.y == 0.5f && q.z == 0.5f);
            Matrix4 mirror; mirror.Identity(); mirror.m[0] = -1.0f;
            Quaternion q2;
            const bool performed2 = !W3dMatrixQuat(mirror, q2);
            printf("      [consescala] C W3dQuatDeMatriz: columna cero -> false=%s (deja 'out' intacto=%s) | det<0 -> false=%s\n",
                   performed ? "si" : "NO", intact ? "si" : "NO", performed2 ? "si" : "NO");
            if (!performed || !intact || !performed2) ok = false;
        }

        if (!ok) { err = "consscale: una base espejada o degenerada mete basura en la rotacion"; return false; }
        printf("      [consescala] OK (escala no uniforme si, espejada se saltea con aviso, degenerada se rinde)\n");
        return true;
    }

    // ============================================================================
    //  conshornea : EL CONTROL DE REGRESION DE TODA LA FAMILIA "QUIEN HORNEA".
    //
    //  La regla del repo (Objects.h) es una sola: lo que DIBUJA o MIDE EN PANTALLA usa
    //  GetMatrix; lo que HORNEA GEOMETRIA o ESCRIBE A DISCO usa la variante *Base. Este
    //  test la mira desde el lado del usuario y no desde el de la funcion: dibuja de
    //  verdad (con la vista bindeada, que es lo unico que hace el viewport antes de
    //  llamar a GetMatrix), guarda, reabre, y exige que los campos esten como se
    //  autoraron. Es EL bug del objeto Constraint viejo: escribia target->rot en el
    //  render, asi que guardar despues de dibujar dejaba la ultima camara adentro del
    //  .w3d y el arbol volvia torcido para siempre.
    //
    //  Las cuatro fases son los cuatro caminos por los que la vista puede colarse:
    //    A: los campos despues de dibujar + guardar + reabrir.
    //    B: el ARCHIVO entero con dos camaras distintas (byte a byte).
    //    C: el world->local que ESCRIBE pos (Snap Selection to Cursor, Object Mode).
    //    D: el world->local que ESCRIBE VERTICES (el transform de Edit Mode).
    //  C y D usan Copy Location y no billboard a proposito: son los dos unicos sitios
    //  de esta familia donde lo que cambia es la POSICION y no la orientacion.
    // ============================================================================
    if (cmd == "consbake") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("consbake");
        const std::string fw3d = pref + ".w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        bool ok = true;
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        // --- A y B: billboard + camara girada + render + guardar + reabrir ---
        {
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->SetNameObj("Arbol");
            m->pos = Vector3(2.0f, 0.5f, -3.0f);
            m->SetRotEuler(Vector3(0.0f, 0.0f, 0.0f));
            m->scale = Vector3(1.0f, 1.0f, 1.0f);
            W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
            bb->bbYaw = true; bb->bbPitch = true;
            m->constraints.push_back(bb);

            // "dibujar": el viewport bindea su vista y pide la matriz. Nada mas.
            W3dConstraintTest::Bind(Vector3(7.0f, 3.0f, -9.0f), -25.0f, 130.0f, 0.0f);
            Matrix4 M1; m->GetMatrix(M1);
            const Vector3 e1 = W3dConstraintTest::EulerOf(M1);
            if (!SaveW3D(fw3d)) { err = "consbake: fallo el guardado con la vista 1"; return false; }
            std::vector<unsigned char> b1;
            if (!W3dConstraintTest::Bytes(fw3d, b1)) { err = "consbake: no pude releer " + fw3d; return false; }

            // la MISMA escena, otra camara, y al MISMO archivo (asi ni el nombre entra en la cuenta)
            W3dConstraintTest::Bind(Vector3(-4.0f, -2.0f, 6.0f), 40.0f, -70.0f, 0.0f);
            Matrix4 M2; m->GetMatrix(M2);
            const Vector3 e2 = W3dConstraintTest::EulerOf(M2);
            if (!SaveW3D(fw3d)) { err = "consbake: fallo el guardado con la vista 2"; return false; }
            std::vector<unsigned char> b2;
            if (!W3dConstraintTest::Bytes(fw3d, b2)) { err = "consbake: no pude releer " + fw3d; return false; }

            // el test no prueba nada si el billboard no hizo efecto: las dos vistas tienen que dar
            // matrices DISTINTAS (esto es lo que se ve en pantalla y esta bien que cambie)
            const bool drawingChanges = !W3dConstraintTest::EqualMatExact(M1, M2);
            printf("      [conshornea] A el billboard SI se dibuja distinto en cada vista: yaw %.2f vs %.2f %s\n",
                   e1.y, e2.y, drawingChanges ? "OK" : "<-- MAL (el test no probaria nada)");
            if (!drawingChanges) ok = false;

            const bool equal = (b1.size() == b2.size() && !b1.empty() &&
                                  memcmp(&b1[0], &b2[0], b1.size()) == 0);
            printf("      [conshornea] B el .w3d es IDENTICO con las dos vistas: %d vs %d bytes %s\n",
                   (int)b1.size(), (int)b2.size(),
                   equal ? "OK" : "<-- MAL (la camara se guardo adentro del archivo)");
            if (!equal) ok = false;

            // ...y reabriendo, los campos son EXACTAMENTE los autorados (==, no epsilon)
            OpenProjectNow(fw3d);
            Mesh* r = NULL;
            { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
              while (!stack.empty() && !r) { Object* o = stack.back(); stack.pop_back();
                if (o->getType() == ObjectType::mesh && o->name == "Arbol") r = (Mesh*)o;
                for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]); } }
            if (!r) { err = "consbake: el objeto 'Arbol' no volvio del .w3d"; return false; }
            const bool rotZero = (r->rotEuler.x == 0.0f && r->rotEuler.y == 0.0f && r->rotEuler.z == 0.0f);
            const bool posOk   = (r->pos.x == 2.0f && r->pos.y == 0.5f && r->pos.z == -3.0f);
            const bool escOk   = (r->scale.x == 1.0f && r->scale.y == 1.0f && r->scale.z == 1.0f);
            printf("      [conshornea] A tras dibujar+guardar+reabrir: rotEuler=(%.4f,%.4f,%.4f) %s | pos=(%.3f,%.3f,%.3f) %s | escala %s | constraints=%d\n",
                   r->rotEuler.x, r->rotEuler.y, r->rotEuler.z,
                   rotZero ? "OK" : "<-- MAL (el billboard se HORNEO en el archivo)",
                   r->pos.x, r->pos.y, r->pos.z, posOk ? "OK" : "MAL", escOk ? "OK" : "MAL",
                   (int)r->constraints.size());
            if (!rotZero || !posOk || !escOk) ok = false;
        }

        // --- C: Snap Selection to Cursor en OBJECT MODE. Escribe o->pos convirtiendo un punto de
        //        MUNDO al espacio del padre, y esa conversion tiene que entrar por la cadena BASE
        //        del padre: la rotacion y la escala con las que se acompana (RotGlobalOf /
        //        ScaleGlobalOf) leen los CAMPOS, o sea que ya son base. La rama de EDIT MODE de
        //        esta misma funcion ya lo hacia; la de Object Mode entra por SetInGlobal. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente");
            source->pos  = Vector3(10.0f, 0.0f, 0.0f);
            Mesh* parent = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            parent->SetNameObj("Padre");
            parent->pos = Vector3(0.0f, 0.0f, 0.0f);
            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->sourceType = W3dConstraintSource::Object;
            cl->sourceObj  = source;
            cl->sourceName = source->name;
            parent->constraints.push_back(cl);
            Mesh* child = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            child->SetNameObj("Hijo");
            // 'Parent ? Parent : SceneCollection': ver conshijo (un top-level nace con Parent NULL
            // pero vive en SceneCollection->Childrens; sin esto queda en DOS listas y se libera dos veces)
            { Object* previous = child->Parent ? child->Parent : SceneCollection;
              if (previous) { std::vector<Object*>& hs = previous->Childrens;
                for (size_t i = 0; i < hs.size(); i++) if (hs[i] == child) { hs.erase(hs.begin() + i); break; } } }
            child->Parent = parent; parent->Childrens.push_back(child);

            // el padre esta EN el origen y se DIBUJA a 10 metros: si no, el test no prueba nada
            const Vector3 gEf = parent->GetGlobalPosition();
            const Vector3 gBa = parent->GetGlobalPositionBase();
            const bool differs = (gEf.x != gBa.x || gEf.y != gBa.y || gEf.z != gBa.z);
            printf("      [conshornea] C el padre constrenido: mundo efectivo=(%.2f,%.2f,%.2f) base=(%.2f,%.2f,%.2f) %s\n",
                   gEf.x, gEf.y, gEf.z, gBa.x, gBa.y, gBa.z,
                   differs ? "OK" : "<-- MAL (el test no probaria nada)");
            if (!differs) ok = false;

            cursor3D.pos = Vector3(1.0f, 2.0f, 3.0f);
            DeselectAll(); ActiveObj = child; child->Select();
            SnapSelectionToCursor(false);
            // el cursor es un punto de MUNDO y el padre base esta en el origen -> pos = el cursor tal cual
            const bool good = (W3dConstraintTest::Near(child->pos.x, 1.0f, 1e-4f) &&
                               W3dConstraintTest::Near(child->pos.y, 2.0f, 1e-4f) &&
                               W3dConstraintTest::Near(child->pos.z, 3.0f, 1e-4f));
            printf("      [conshornea] C snap al cursor -> hijo->pos=(%.3f,%.3f,%.3f) (esperado 1,2,3) %s\n",
                   child->pos.x, child->pos.y, child->pos.z,
                   good ? "OK" : "<-- MAL (el constraint del padre se horneo en el pos del hijo)");
            if (!good) ok = false;
        }

        // --- D: el transform de EDIT MODE, del lado del CONSTRAINT DE POSICION. La ida y vuelta
        //        mundo<->local va por la transform EFECTIVA, porque ese transform MIDE EN PANTALLA
        //        (lo fija 'consedit'), pero lo que escribe son VERTICES: el desplazamiento que un
        //        Copy Location le esta haciendo al objeto AL VUELO no puede terminar adentro de la
        //        geometria. Lo que lo impide es que el pivote del cursor 3D -que es un punto del
        //        mundo BASE- entre a la cuenta corrido por ESE MISMO desplazamiento (gEVoffCons en
        //        LayoutInput.cpp), asi que se cancela. Se escala desde el CURSOR 3D justamente
        //        porque con el pivote en la seleccion el origen se cancela solo y no se veria nada. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* source = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            source->SetNameObj("Fuente");
            source->pos = Vector3(10.0f, 0.0f, 0.0f);
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->SetNameObj("Malla");
            m->pos = Vector3(0.0f, 0.0f, 0.0f);
            W3dConstraint* cl = new W3dConstraint(W3dConstraintType::CopyLocation);
            cl->sourceType = W3dConstraintSource::Object;
            cl->sourceObj  = source;
            cl->sourceName = source->name;
            m->constraints.push_back(cl);

            DeselectAll(); ActiveObj = m; m->Select();
            LayoutToggleEditMode();
            if (InteractionMode != EditMode) { err = "consbake: no se pudo entrar a Edit Mode"; return false; }
            m->EnsureEdit();
            if (!m->edit) { err = "consbake: la malla no tiene edit mesh"; return false; }
            m->edit->SelectAll(true);
            const std::vector<float> before = m->edit->pos;

            const int pivotPrev = g_transformPivot;
            const int orientPrev = transformOrientation;
            g_transformPivot = PivotCursor3D;
            transformOrientation = GlobalOrient;
            cursor3D.pos = Vector3(0.0f, 0.0f, 0.0f);   // el cursor EN el origen base de la malla
            EditXformStart(EditScale, XYZ);
            if (!EditXformActive()) { err = "consbake: el scale de Edit Mode no arranco"; return false; }
            EditXformNumValue(2.0f);                     // escala x2 desde el cursor
            EditXformConfirm();
            g_transformPivot = pivotPrev;
            transformOrientation = orientPrev;
            LayoutToggleEditMode();

            // cada vertice queda al DOBLE respecto del cursor, exactamente igual que si el
            // constraint no existiera. Si el cursor entrara SIN corregir, se le sumaria ademas el
            // desplazamiento del Copy Location (10 en X) y eso quedaria escrito en la malla.
            float worstPer = 0.0f;
            const std::vector<float>& offset = m->edit->pos;
            const bool same = (offset.size() == before.size() && !before.empty());
            if (same) for (size_t i = 0; i < before.size(); i++) {
                const float d = offset[i] - before[i] * 2.0f;
                if (d > worstPer)  worstPer = d;
                if (-d > worstPer) worstPer = -d;
            }
            const bool good = same && (worstPer < 1e-3f);
            printf("      [conshornea] D scale x2 desde el cursor en Edit Mode: %d floats, peor diferencia contra la base %.6f %s\n",
                   (int)offset.size(), worstPer,
                   good ? "OK" : "<-- MAL (el constraint se horneo en los vertices)");
            if (!good) ok = false;
        }

        if (!ok) { err = "consbake: la vista (o un constraint) se esta horneando en lo que se guarda"; return false; }
        printf("      [conshornea] OK (dibujar no ensucia los campos, ni el archivo, ni el pos del hijo, ni los vertices)\n");
        return true;
    }

    // ============================================================================
    //  consexport : LOS EXPORTADORES (glTF y .obj) ESCRIBEN LA TRANSFORM **BASE**.
    //
    //  El export es el caso mas caro de descubrir tarde: el archivo se va a otra
    //  herramienta y ahi ya no hay con que comparar. Un billboard exportado con la
    //  transform efectiva le mete al nodo del .gltf la orientacion de la CAMARA que
    //  habia cuando el usuario apreto Exportar, y en el .obj (que hornea las posiciones
    //  a mundo) se la mete a CADA VERTICE.
    //
    //  Dos afirmaciones, y ninguna necesita parsear el formato:
    //    1) el mismo proyecto exportado con DOS vistas distintas da el MISMO archivo;
    //    2) el archivo es el MISMO que si el constraint no existiera (apagado). Esta es
    //       la fuerte: no dice solo "no depende de la camara", dice "es la base".
    //  Se exporta siempre a la MISMA ruta para que el nombre (que el .obj escribe en su
    //  linea mtllib) no participe de la comparacion.
    // ============================================================================
    if (cmd == "consexport") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("consexport");
        const std::string fglb = pref + ".glb";
        const std::string fobj = pref + ".obj";
        extern void RestartScene();
        extern bool ExportGLTF(const std::string&, bool, bool);
        bool ok = true;
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Arbol");
        m->pos = Vector3(1.5f, 0.25f, -2.0f);
        m->SetRotEuler(Vector3(0.0f, 0.0f, 0.0f));
        W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
        bb->bbYaw = true; bb->bbPitch = true;
        m->constraints.push_back(bb);

        // las dos vistas, bien distintas (y el chequeo de que el billboard hace algo)
        W3dConstraintTest::Bind(Vector3(8.0f, 5.0f, -6.0f), -30.0f, 120.0f, 0.0f);
        Matrix4 M1; m->GetMatrix(M1);
        std::vector<unsigned char> g1, o1;
        if (!ExportGLTF(fglb, false, true)) { err = "consexport: fallo el export glTF con la vista 1"; return false; }
        if (!W3dConstraintTest::Bytes(fglb, g1))   { err = "consexport: no pude releer " + fglb; return false; }
        if (!ExportOBJ(fobj, false, true, true)) { err = "consexport: fallo el export .obj con la vista 1"; return false; }
        if (!W3dConstraintTest::Bytes(fobj, o1))   { err = "consexport: no pude releer " + fobj; return false; }

        W3dConstraintTest::Bind(Vector3(-3.0f, -1.0f, 7.0f), 45.0f, -80.0f, 0.0f);
        Matrix4 M2; m->GetMatrix(M2);
        std::vector<unsigned char> g2, o2;
        if (!ExportGLTF(fglb, false, true)) { err = "consexport: fallo el export glTF con la vista 2"; return false; }
        if (!W3dConstraintTest::Bytes(fglb, g2))   { err = "consexport: no pude releer " + fglb; return false; }
        if (!ExportOBJ(fobj, false, true, true)) { err = "consexport: fallo el export .obj con la vista 2"; return false; }
        if (!W3dConstraintTest::Bytes(fobj, o2))   { err = "consexport: no pude releer " + fobj; return false; }

        const bool drawingChanges = !W3dConstraintTest::EqualMatExact(M1, M2);
        printf("      [consexport] el billboard SI cambia con la vista: %s\n",
               drawingChanges ? "OK" : "<-- MAL (el test no probaria nada)");
        if (!drawingChanges) ok = false;

        // ...y el MISMO archivo con el constraint APAGADO (la transform base pelada)
        bb->active = false;
        std::vector<unsigned char> g0, o0;
        if (!ExportGLTF(fglb, false, true)) { err = "consexport: fallo el export glTF sin constraint"; return false; }
        if (!W3dConstraintTest::Bytes(fglb, g0))   { err = "consexport: no pude releer " + fglb; return false; }
        if (!ExportOBJ(fobj, false, true, true)) { err = "consexport: fallo el export .obj sin constraint"; return false; }
        if (!W3dConstraintTest::Bytes(fobj, o0))   { err = "consexport: no pude releer " + fobj; return false; }
        bb->active = true;

        struct Cmp {
            static bool Equal(const std::vector<unsigned char>& a, const std::vector<unsigned char>& b) {
                return (a.size() == b.size() && !a.empty() && memcmp(&a[0], &b[0], a.size()) == 0);
            }
        };
        const char* name[2] = { "glTF (.glb)", "OBJ (a mundo)" };
        const std::vector<unsigned char>* v1[2] = { &g1, &o1 };
        const std::vector<unsigned char>* v2[2] = { &g2, &o2 };
        const std::vector<unsigned char>* v0[2] = { &g0, &o0 };
        for (int k = 0; k < 2; k++) {
            const bool byView = Cmp::Equal(*v1[k], *v2[k]);
            const bool isBase = Cmp::Equal(*v1[k], *v0[k]);
            printf("      [consexport] %s: %d bytes | mismo con las dos vistas=%s | identico al del constraint APAGADO=%s\n",
                   name[k], (int)v1[k]->size(),
                   byView ? "si" : "<-- MAL (la camara se exporto adentro)",
                   isBase   ? "si" : "<-- MAL (lo exportado no es la transform base)");
            if (!byView || !isBase) ok = false;
        }

        if (!ok) { err = "consexport: el export no escribe la transform base"; return false; }
        printf("      [consexport] OK (glTF y .obj salen identicos con cualquier camara, y son los de la base)\n");
        return true;
    }

    // ============================================================================
    //  consjoin : EL JOIN DA LO MISMO CON CUALQUIER CAMARA.
    //
    //  El Join HORNEA los vertices de las otras mallas dentro de la activa con
    //  inv(mundo del activo) * world(otra). Es la operacion mas irreversible del editor
    //  -despues de confirmar no queda rastro de las mallas originales-, asi que si esas
    //  dos matrices fueran las efectivas, juntar dos objetos daria una geometria
    //  DISTINTA segun donde estaba mirando la camara, y el usuario no tendria como
    //  saberlo hasta orbitar.
    //
    //  Se corre la MISMA escena tres veces (dos camaras + una sin constraint) y se
    //  comparan los vertices resultantes float a float. La tercera corrida es la que
    //  fija que el resultado sea la BASE y no "cualquier cosa estable".
    // ============================================================================
    if (cmd == "consjoin") {
        extern void RestartScene();
        bool ok = true;

        struct J {
            // arma la escena, bindea la vista, junta, y devuelve los vertices horneados.
            // 'efectiva' sale con la matriz de mundo de la malla anexada TAL COMO SE DIBUJA
            // (o sea, con el constraint puesto): es la que prueba que la vista importa.
            static bool Run(bool withConstraint, const Vector3& camPos, float pitch, float yaw,
                               std::vector<float>& verts, Matrix4& effective) {
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation;
                PlayAnimation = false;
                Mesh* active = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                active->SetNameObj("Base");
                active->pos = Vector3(1.0f, 0.0f, 0.0f);
                active->SetRotEuler(Vector3(0.0f, 20.0f, 0.0f));
                Mesh* appends = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                appends->SetNameObj("Anexa");
                appends->pos = Vector3(-2.0f, 1.0f, 3.0f);
                if (withConstraint) {
                    W3dConstraint* bb = new W3dConstraint(W3dConstraintType::Billboard);
                    bb->bbYaw = true; bb->bbPitch = true;
                    appends->constraints.push_back(bb);   // SOLO en una: si estuviera en las dos se cancelaria
                }
                W3dConstraintTest::Bind(camPos, pitch, yaw, 0.0f);
                appends->GetWorldMatrix(effective);
                DeselectAll();
                active->Select(); appends->Select(); ActiveObj = active;
                JoinObjects();
                Mesh* j = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
                if (!j || !j->vertex || j->vertexSize <= 0) return false;
                verts.assign(j->vertex, j->vertex + (size_t)j->vertexSize * 3);
                return true;
            }
            // la peor diferencia absoluta entre dos tandas de vertices (-1 = no son comparables)
            static float Worst(const std::vector<float>& a, const std::vector<float>& b) {
                if (a.size() != b.size() || a.empty()) return -1.0f;
                float worst = 0.0f;
                for (size_t i = 0; i < a.size(); i++) {
                    const float d = a[i] - b[i];
                    if (d > worst)  worst = d;
                    if (-d > worst) worst = -d;
                }
                return worst;
            }
        };

        std::vector<float> vA, vB, vNo;
        Matrix4 mA, mB, mNo;
        if (!J::Run(true,  Vector3(6.0f, 4.0f, -5.0f), -30.0f, 110.0f, vA, mA))
            { err = "consjoin: el join con la vista 1 no dejo geometria"; return false; }
        if (!J::Run(true,  Vector3(-5.0f, -2.0f, 8.0f), 35.0f, -75.0f, vB, mB))
            { err = "consjoin: el join con la vista 2 no dejo geometria"; return false; }
        if (!J::Run(false, Vector3(6.0f, 4.0f, -5.0f), -30.0f, 110.0f, vNo, mNo))
            { err = "consjoin: el join sin constraint no dejo geometria"; return false; }

        // sin esto el test seria vacio: el billboard tiene que estar cambiando el dibujo
        const bool drawingChanges = !W3dConstraintTest::EqualMatExact(mA, mB);
        printf("      [consjoin] la malla anexada SI se dibuja distinto en cada vista: %s\n",
               drawingChanges ? "OK" : "<-- MAL (el test no probaria nada)");
        if (!drawingChanges) ok = false;

        const float pView = J::Worst(vA, vB);
        const float pBase = J::Worst(vA, vNo);
        printf("      [consjoin] %d floats horneados | peor diferencia entre las dos vistas=%.9f %s\n",
               (int)vA.size(), pView,
               (pView == 0.0f) ? "OK" : "<-- MAL (el join se lleva la camara puesta)");
        printf("      [consjoin] contra el join SIN constraint: peor diferencia=%.9f %s\n", pBase,
               (pBase == 0.0f) ? "OK" : "<-- MAL (lo horneado no es la transform base)");
        if (pView != 0.0f || pBase != 0.0f) ok = false;

        if (!ok) { err = "consjoin: el Join no hornea la transform base"; return false; }
        printf("      [consjoin] OK (mismos vertices con cualquier camara, y son los de la base)\n");
        return true;
    }

    handled = false;
    return false;
}
