#include "Helpers.h"
#include "script/W3dScript.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/MeshEdit.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "io/W3dZip.h"
#include "objects/Instance.h"
#include "objects/Mirror.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include "objects/Gamepad.h"
#include "WhiskUI/objects/Rect2D.h"
#include "ViewPorts/PopUp/ColorPicker.h"
#include "ViewPorts/PopUp/RedoMeshPanel.h"
#include "objects/Empty.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "animation/Armature2DAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptUndoCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  deltarget : BORRAR EL OBJETO AL QUE APUNTA OTRO. La familia Target
    //  (Instance / Mirror objeto / Camera / ObjectScript), el RIEL de la camara y la FUENTE de
    //  cada constraint guardan un Object* del apuntado. El comando de borrado solo conocia las refs de la
    //  MALLA (modificador y skinArmature), asi que la familia entera quedaba afuera:
    //   - la instancia seguia DIBUJANDO el cubo borrado (Instance::RenderObject solo mira
    //     "if (!target) return"): un fantasma que el outliner no lista y que no se puede
    //     seleccionar ni volver a borrar;
    //   - el .w3d guardado escribia "target": "<el borrado>", que NO esta en el archivo -> al
    //     reabrir el vinculo se pierde MUDO.
    //  Contraste que probaba que era un olvido y no un criterio: el MODIFICADOR mirror, que si
    //  estaba cubierto, se guarda sin campo "target". Ahora las dos referencias al mismo tipo
    //  de cosa se comportan igual, y el Ctrl+Z devuelve puntero Y nombre.
    // ============================================================================
    if (cmd == "deltarget") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        base->SetNameObj("Base");
        // curva de riel (el segundo puntero de la camara)
        const std::string curvePath = W3dDebugFile("deltarget_curva.txt");
        { FILE* fc = fopen(curvePath.c_str(), "w");
          if (!fc) { err = "deltarget: no pude escribir " + curvePath; return false; }
          fputs("count 3\np 0 0 0\np 1 0 0\np 2 1 0\n", fc); fclose(fc); }
        Curve* cv = new Curve(NULL);
        if (!cv->LoadFromFile(curvePath)) { err = "deltarget: no cargo la curva de prueba"; return false; }
        cv->SetNameObj("RielCurva");

        // UNO POR TIPO de la familia, todos apuntando a 'Base' por el camino normal
        // (SetTarget escribe el nombre, ReloadTarget resuelve el puntero)
        Instance*   in = new Instance(NULL, base); in->SetNameObj("Copia");
        Mirror*     eo = new Mirror(NULL);         eo->SetNameObj("Espejo");
        ObjectScript* gp = new ObjectScript(NULL);   gp->SetNameObj("Pad");
        Camera*     cm = new Camera(NULL, Vector3(0,0,5), Vector3(0,0,0)); cm->SetNameObj("Cam");
        in->SetTarget("Base"); in->ReloadTarget(in);
        eo->SetTarget("Base"); eo->ReloadTarget(eo);
        gp->SetTarget("Base"); gp->ReloadTarget(gp);
        cm->SetTarget("Base"); cm->ReloadTarget(cm);
        cm->SetRail("RielCurva"); cm->ReloadRail(cm);
        cm->offsetRail = 7;
        // el QUINTO puntero al apuntado ya no es un objeto Constraint (se dio de baja) sino la
        // FUENTE de un constraint, que entra a la misma puerta de refs por el segundo bloque
        // (Objects.h): tiene que soltarse y volver EXACTAMENTE igual que los otros cuatro.
        Empty* cn = new Empty(NULL); cn->SetNameObj("Atado");
        W3dConstraint* cnc = new W3dConstraint(W3dConstraintType::CopyLocation);
        cnc->sourceName = "Base"; cnc->sourceObj = base;
        cn->constraints.push_back(cnc);

        struct DtFam {
            const char* name; Target* t;
            static bool Loose(const Target* t) { return t && t->target == NULL && t->targetName.empty(); }
            static bool Placed(const Target* t, const Object* q) { return t && t->target == q && t->targetName == "Base"; }
        };
        DtFam fam[4] = { { "instance", (Target*)in }, { "mirror", (Target*)eo },
                         { "gamepad", (Target*)gp }, { "camera", (Target*)cm } };
        for (int i = 0; i < 4; i++)
            if (!DtFam::Placed(fam[i].t, base)) { err = std::string("deltarget: no quedo ligado el ") + fam[i].name; return false; }
        if (cm->Rail != cv) { err = "deltarget: la camara no quedo con el riel"; return false; }

        // --- A: borrar el TARGET: los cuatro (mas el constraint) sueltan puntero Y nombre ---
        DtDelete(base);
        {
            std::string bad; int release = 0;
            for (int i = 0; i < 4; i++) {
                if (DtFam::Loose(fam[i].t)) release++;
                else { if (!bad.empty()) bad += " "; bad += fam[i].name; }
            }
            printf("      [deltarget] A borrado el target: sueltan %d/4 %s%s\n",
                   release, bad.empty() ? "OK" : "<-- MAL, siguen apuntando: ", bad.c_str());
            if (!bad.empty()) ok = false;
            const bool withLoose = (cnc->sourceObj == NULL && cnc->sourceName.empty());
            printf("      [deltarget] A la FUENTE del constraint suelta puntero y nombre: %s\n",
                   withLoose ? "OK" : "<-- MAL");
            if (!withLoose) ok = false;
            // el riel NO se toca (borramos el target, no la curva)
            bool railOk = (cm->Rail == cv && cm->RailName == "RielCurva");
            printf("      [deltarget] A el riel de la camara sigue puesto: %s\n", railOk ? "OK" : "<-- MAL");
            if (!railOk) ok = false;
        }

        // --- B: el .w3d guardado no puede tener un vinculo a un objeto ausente ---
        {
            const std::string f = W3dDebugFile("deltarget_sinbase.w3d");
            if (!SaveW3D(f)) { err = "deltarget: fallo el guardado sin el target"; return false; }
            std::string js, bad;
            if (!DtSceneJson(f, js)) { err = "deltarget: no pude leer escena.json del .w3d"; return false; }
            DtOnlyScene(js);
            const bool sane = DtRefsSane(js, bad);
            const bool noBase = (js.find("\"target\": \"Base\"") == std::string::npos);
            printf("      [deltarget] B guardado: vinculos a objetos ausentes=%s  \"target\":\"Base\"=%s %s\n",
                   sane ? "none" : bad.c_str(), noBase ? "no" : "SI",
                   (sane && noBase) ? "OK" : "<-- MAL (el .w3d apunta a un objeto que no esta en el archivo)");
            if (!sane || !noBase) ok = false;
        }

        // --- C: Ctrl+Z devuelve el objeto Y los cinco vinculos (puntero + nombre) ---
        UndoUndo();
        {
            Object* base2 = SceneCollection ? FindObjectByName(SceneCollection, "Base") : NULL;
            std::string bad;
            for (int i = 0; i < 4; i++) if (!DtFam::Placed(fam[i].t, base2)) { if (!bad.empty()) bad += " "; bad += fam[i].name; }
            const bool withReturns = (cnc->sourceObj == base2 && cnc->sourceName == "Base");
            if (!withReturns) { if (!bad.empty()) bad += " "; bad += "constraint"; }
            printf("      [deltarget] C undo: 'Base' vuelve=%s  vinculos restaurados=%s %s\n",
                   base2 ? "si" : "NO", bad.empty() ? "los 5 (4 targets + la fuente del constraint)" : bad.c_str(),
                   (base2 == base && bad.empty()) ? "OK" : "<-- MAL");
            if (base2 != base || !bad.empty()) ok = false;
        }

        // --- D: el RIEL es el otro puntero de la camara: borrar la curva lo suelta, el undo lo devuelve ---
        DtDelete(cv);
        {
            const bool loose = (cm->Rail == NULL && cm->RailName.empty());
            printf("      [deltarget] D borrada la curva: el riel se suelta %s\n",
                   loose ? "OK" : "<-- MAL (la camara sigue con un riel borrado)");
            if (!loose) ok = false;
            UndoUndo();
            const bool returns = (cm->Rail == cv && cm->RailName == "RielCurva" && cm->offsetRail == 7);
            printf("      [deltarget] D undo del borrado de la curva: el riel vuelve %s\n",
                   returns ? "OK" : "<-- MAL");
            if (!returns) ok = false;
        }

        if (!ok) { err = "deltarget: la familia Target queda apuntando a objetos borrados"; return false; }
        printf("      [deltarget] OK (instancia/espejo/gamepad/camara + la fuente de un constraint + riel: sueltan al borrar, vuelven al deshacer, y el .w3d no guarda fantasmas)\n");
        return true;
    }

    // ============================================================================
    //  deltargetuaf : LA MISMA REFERENCIA, PERO CON EL HISTORIAL LLENO (el caso grave).
    //  Borrar 'Base' la manda DETACHADA con su comando; borrar 'Copia' idem. A los 101
    //  comandos el stack desaloja el del FRENTE y su destructor LIBERA 'Base' de verdad.
    //  ~Object desvincula caminando SOLO EL ARBOL VIVO, y 'Copia' esta detachada: no la
    //  alcanzaba. El objeto siguiente cae en la direccion liberada y la instancia termina
    //  guardada apuntando a OTRO objeto ("target": "Cubo" donde decia "Base"): corrupcion
    //  del archivo, sin crash y sin un solo aviso.
    //  El test mira el PUNTERO (comparar con NULL no desreferencia nada, asi que es valido
    //  correrlo con el bug puesto) y despues el .w3d guardado.
    // ============================================================================
    if (cmd == "deltargetuaf") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        PlayAnimation = false;
        UndoClear();

        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        base->SetNameObj("Base");
        Instance* in = new Instance(NULL, base); in->SetNameObj("Copia");
        in->SetTarget("Base"); in->ReloadTarget(in);
        const void* dirBase = (const void*)base;
        if (in->target != base) { err = "deltargetuaf: la instancia no quedo ligada"; return false; }

        DtDelete(base);          // comando 1: el TARGET se va detachado
        DtDelete(in);            // comando 2: la INSTANCIA se va detachada
        // 99 borrados mas -> 101 comandos: MAXU=100 desaloja el del frente (el de 'Base')
        // y ahi recien se hace el delete de verdad del objeto.
        for (int k = 0; k < 99; k++) {
            Object* c = NewMesh(MeshType(MeshType::cube), NULL, false);
            DtDelete(c);
        }
        // el puntero guardado: con el bug NO es NULL (apunta a memoria liberada)
        const bool released = (in->target == NULL);
        printf("      [deltargetuaf] tras desalojar el paso que libera 'Base': Copia->target=%s %s\n",
               released ? "NULL" : "<colgado>",
               released ? "OK" : "<-- MAL (puntero a memoria liberada)");
        if (!released) ok = false;

        // deshacer todo: 'Copia' vuelve a la escena. Guardar AHORA es el use-after-free
        // (SaveW3D lee in->target->name) -> es el caso para ASAN.
        for (int k = 0; k < 100; k++) UndoUndo();
        Object* copy2 = SceneCollection ? FindObjectByName(SceneCollection, "Copia") : NULL;
        if (!copy2) { err = "deltargetuaf: el undo no devolvio la instancia"; return false; }
        {
            const std::string f = W3dDebugFile("deltargetuaf_1.w3d");
            if (!SaveW3D(f)) { err = "deltargetuaf: fallo el guardado 1"; return false; }
            std::string js, bad;
            if (!DtSceneJson(f, js)) { err = "deltargetuaf: no pude leer escena.json"; return false; }
            DtOnlyScene(js);
            const bool sane = DtRefsSane(js, bad);
            printf("      [deltargetuaf] guardado tras el undo: vinculos a objetos ausentes=%s %s\n",
                   sane ? "none" : bad.c_str(), sane ? "OK" : "<-- MAL");
            if (!sane) ok = false;
        }

        // y ahora el objeto NUEVO, que puede caer en la direccion liberada: con el bug la
        // instancia pasa a apuntar a EL (un cubo sin ninguna relacion) y eso se GUARDA.
        Object* newValue = NewMesh(MeshType(MeshType::cube), NULL, false);
        newValue->SetNameObj("CuboNuevo");
        const bool recycled = ((const void*)newValue == dirBase);
        {
            const std::string f = W3dDebugFile("deltargetuaf_2.w3d");
            if (!SaveW3D(f)) { err = "deltargetuaf: fallo el guardado 2"; return false; }
            std::string js, bad;
            if (!DtSceneJson(f, js)) { err = "deltargetuaf: no pude leer escena.json (2)"; return false; }
            DtOnlyScene(js);
            const bool sane     = DtRefsSane(js, bad);
            const bool foreign  = (js.find("\"target\": \"CuboNuevo\"") != std::string::npos);
            printf("      [deltargetuaf] direccion reciclada por el cubo nuevo=%s -> \"target\":\"CuboNuevo\"=%s "
                   "vinculos a objetos ausentes=%s %s\n",
                   recycled ? "si" : "no", foreign ? "SI" : "no", sane ? "none" : bad.c_str(),
                   (!foreign && sane) ? "OK" : "<-- MAL (la instancia quedo apuntando a un objeto ajeno)");
            if (foreign || !sane) ok = false;
        }

        if (!ok) { err = "deltargetuaf: la referencia sobrevive al free y cae sobre otro objeto"; return false; }
        printf("      [deltargetuaf] OK (el target se suelta al borrar y ningun objeto nuevo hereda el vinculo)\n");
        return true;
    }


    // ============================================================================
    //  modtargetuaf : EL UNDO ESCRIBE EL TARGET ENCIMA DEL MODIFICADOR DE OTRA MALLA
    //
    //  DeleteUndo se guarda un Modifier* (RefEntry::mod) para devolverle su target al
    //  deshacer. Ese modificador NO es suyo: vive en el stack de una malla ajena. Hasta la
    //  ronda 11 el stack estaba 100% fuera del undo (el boton "Remove" hacia delete a secas),
    //  asi que el puntero se podia LIBERAR y el allocator reciclaba la direccion -> el Ctrl+Z
    //  escribia 'target' encima del modificador de OTRA malla y eso se GUARDABA en el .w3d
    //  ("tipo": "mirror", "target": "Base" en una malla que nunca tuvo target). Corrupcion
    //  muda, persistida en disco: el espejo de esa malla pasa a espejar por el origen ajeno.
    //
    //  Van las TRES fases, y cada una prueba un arreglo distinto:
    //   A) el camino REAL del usuario (delete + Remove + Add en otra malla + Ctrl+Z): con el
    //      stack DESHACIBLE el modificador quitado no se libera (lo adopta el paso de undo),
    //      asi que ni se recicla la direccion NI se pierde el trabajo del usuario.
    //   B) el camino que NO deja paso de undo y que va a existir siempre (FreeModifiers
    //      / AddModifier crudos: los usan ~Mesh y la carga del .w3d): el modificador se
    //      libera igual y la direccion la toma un modificador de OTRA malla -> el NO-OP SEGURO
    //      de RefWrite (LiveModIn) es el que tiene que frenar la escritura.
    //   C) lo mismo pero reciclando la direccion DENTRO DE LA MISMA MALLA: ahi "esta en el
    //      stack de su malla" da true y lo unico que salva es el SERIAL (W3dModSerial).
    // ============================================================================
    if (cmd == "modtargetuaf") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);

        // --- FASE A: el camino real del usuario -------------------------------------
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); base->SetNameObj("Base");
        Mesh* m1   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m1->SetNameObj("Malla1");
        UndoModAdd(m1, ModifierType::Mirror);
        Modifier* M1 = m1->modifiers[0];
        M1->target = base;                       // el Mirror de Malla1 espeja por el origen de Base
        M1->axisY = true;                        // un parametro cualquiera: el Remove no puede perderlo
        Mesh* m2   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m2->SetNameObj("Malla2");
        UndoClear();                           // el historial arranca ACA: lo de arriba es "el archivo abierto"

        DtDelete(base);                          // DeleteUndo: M1->target = NULL + RefEntry{Malla1, M1}
        ObjSelects.clear(); ActiveObj = m1;
        UndoModRemove(m1);                       // boton "Remove"
        const bool m1Empty = m1->modifiers.empty();
        ObjSelects.clear(); ActiveObj = m2;
        UndoModAdd(m2, ModifierType::Mirror);
        Modifier* M2 = m2->modifiers[0];
        const bool noRecycle = (M2 != M1);        // con el stack deshacible M1 sigue vivo -> otra direccion
        while (UndoHasSomething()) UndoUndo();    // Ctrl+Z hasta el fondo
        const bool returned = (m1->modifiers.size() == 1 && m1->modifiers[0] == M1);
        const bool params   = returned && M1->axisY;                // el trabajo del usuario, entero
        const bool tgtOk    = returned && (M1->target == base);     // y su target restaurado
        const bool m2Clean  = m2->modifiers.empty();
        printf("      [modtargetuaf] A Remove deshacible: quito=%s no reciclo=%s vuelve el MISMO=%s params=%s target=%s Malla2 limpia=%s %s\n",
               m1Empty?"si":"NO", noRecycle?"si":"NO", returned?"si":"NO", params?"si":"NO", tgtOk?"si":"NO", m2Clean?"si":"NO",
               (m1Empty&&noRecycle&&returned&&params&&tgtOk&&m2Clean)?"OK":"<-- MAL");
        if (!(m1Empty && noRecycle && returned && params && tgtOk && m2Clean)) ok = false;

        // --- FASE B: direccion reciclada por el modificador de OTRA malla ------------
        RestartScene();
        UndoClear();
        base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); base->SetNameObj("Base");
        m1   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m1->SetNameObj("Malla1");
        m1->AddModifier(ModifierType::Mirror);
        M1 = m1->modifiers[0]; M1->target = base;
        m2   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m2->SetNameObj("Malla2");
        DtDelete(base);                          // DeleteUndo con RefEntry{Malla1, M1}
        const void* dirM1 = (const void*)M1;
        m1->FreeModifiers();              // libera M1 SIN paso de undo (camino de ~Mesh / la carga)
        m2->AddModifier(ModifierType::Mirror); // ...y el allocator recicla su direccion
        Modifier* M2b = m2->modifiers[0];
        const bool recycled = ((const void*)M2b == dirM1);
        while (UndoHasSomething()) UndoUndo();    // el undo del borrado escribe la ref guardada
        const bool foreign = (M2b->target != NULL);
        {
            const std::string f = W3dDebugFile("modtargetuaf.w3d");
            if (!SaveW3D(f)) { err = "modtargetuaf: fallo el guardado"; return false; }
            std::string js;
            if (!DtSceneJson(f, js)) { err = "modtargetuaf: no pude leer escena.json"; return false; }
            DtOnlyScene(js);
            std::vector<std::string> tgts; DtValues(js, "target", tgts);
            printf("      [modtargetuaf] B direccion reciclada por el Mirror de Malla2=%s -> su target=%s "
                   "\"target\" en el .w3d=%d %s\n",
                   recycled?"si":"no", foreign?"BASE (ajeno)":"none", (int)tgts.size(),
                   (!foreign && tgts.empty())?"OK":"<-- MAL (el undo escribio sobre el modificador de otra malla)");
            if (foreign || !tgts.empty()) ok = false;
            if (!recycled) printf("      [modtargetuaf] B OJO: el allocator no reciclo la direccion; la fase no probo nada\n");
        }

        // --- FASE C: direccion reciclada DENTRO DE LA MISMA MALLA (solo el serial salva) ---
        RestartScene();
        UndoClear();
        base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); base->SetNameObj("Base");
        m1   = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m1->SetNameObj("Malla1");
        m1->AddModifier(ModifierType::Mirror);
        M1 = m1->modifiers[0]; M1->target = base;
        const unsigned int beM1 = M1->serial.v;
        DtDelete(base);
        const void* dirM1c = (const void*)M1;
        m1->FreeModifiers();
        m1->AddModifier(ModifierType::Mirror);   // MISMA malla: el chequeo "esta en el stack" pasa
        Modifier* M1b = m1->modifiers[0];
        const bool recycledC = ((const void*)M1b == dirM1c);
        const bool serialDistinct = (M1b->serial.v != beM1);
        while (UndoHasSomething()) UndoUndo();
        const bool foreignC = (M1b->target != NULL);
        printf("      [modtargetuaf] C misma malla: reciclada=%s serial distinto=%s -> target del modificador nuevo=%s %s\n",
               recycledC?"si":"no", serialDistinct?"si":"NO", foreignC?"BASE (ajeno)":"none",
               (!foreignC && serialDistinct)?"OK":"<-- MAL");
        if (foreignC || !serialDistinct) ok = false;
        if (!recycledC) printf("      [modtargetuaf] C OJO: el allocator no reciclo la direccion; la fase no probo nada\n");

        if (!ok) { err = "modtargetuaf: el undo del borrado escribe el target sobre un modificador equivocado"; return false; }
        printf("      [modtargetuaf] OK (el Remove es deshacible y el undo del borrado nunca escribe sobre otro modificador)\n");
        return true;
    }

    // ============================================================================
    //  modundo : EL STACK DE MODIFICADORES ES DESHACIBLE (Ctrl+Z de Add / Remove / orden)
    //  Antes el boton "Remove" hacia 'delete modificadores[i]' a secas: un modificador con
    //  todos sus parametros se iba de un click y no habia forma de recuperarlo. Y los botones
    //  subir/bajar reordenaban sin dejar paso, con el orden del stack -que CAMBIA EL
    //  RESULTADO- perdido para siempre.
    // ============================================================================
    if (cmd == "modundo") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->SetNameObj("Malla");

        // ADD: deshacer lo saca, rehacer lo devuelve
        UndoModAdd(m, ModifierType::Mirror);
        const bool add1 = (m->modifiers.size() == 1);
        UndoUndo(); const bool addUndo = m->modifiers.empty();
        UndoRedo();  const bool addRedo = (m->modifiers.size() == 1);
        printf("      [modundo] Add: agrego=%s undo lo saca=%s redo lo devuelve=%s %s\n",
               add1?"si":"NO", addUndo?"si":"NO", addRedo?"si":"NO",
               (add1&&addUndo&&addRedo)?"OK":"<-- MAL");
        if (!(add1 && addUndo && addRedo)) ok = false;

        // REMOVE: deshacer devuelve EL MISMO modificador con sus parametros
        Modifier* mod = m->modifiers[0];
        mod->axisZ = true; mod->mergeDist = 0.25f; mod->name = "MiEspejo";
        UndoModRemove(m);
        const bool removed = m->modifiers.empty();
        // el quitado NO se libero: si se hubiera liberado, el proximo modificador cae en su
        // direccion (y leer sus parametros de abajo seria un use-after-free que "anda")
        Mesh* other = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); other->SetNameObj("Otra");
        UndoModAdd(other, ModifierType::Mirror);
        const bool notRecycled = (other->modifiers[0] != mod);
        UndoUndo();                          // deshace el Add de 'Otra'
        UndoUndo();
        const bool returns = (m->modifiers.size() == 1 && m->modifiers[0] == mod);
        const bool intact = returns && mod->axisZ && mod->mergeDist == 0.25f && mod->name == "MiEspejo";
        printf("      [modundo] Remove: quito=%s no lo libero (no reciclo la direccion)=%s undo devuelve el MISMO=%s con sus parametros=%s %s\n",
               removed?"si":"NO", notRecycled?"si":"NO", returns?"si":"NO", intact?"si":"NO",
               (removed&&notRecycled&&returns&&intact)?"OK":"<-- MAL (el Remove perdia el trabajo del usuario)");
        if (!(removed && notRecycled && returns && intact)) ok = false;

        // ORDEN: subir/bajar tambien deja paso (el orden del stack cambia el resultado)
        UndoModAdd(m, ModifierType::SubdivisionSurface);
        Modifier* sub = m->modifiers[1];
        m->activeModifier = 1;
        UndoModMove(m, -1);                    // el Subdivision sube al frente
        const bool didMove = (m->modifiers.size() == 2 && m->modifiers[0] == sub);
        UndoUndo();
        const bool orderOk = (m->modifiers.size() == 2 && m->modifiers[0] == mod && m->modifiers[1] == sub);
        printf("      [modundo] Orden: subio=%s undo lo devuelve a su lugar=%s %s\n",
               didMove?"si":"NO", orderOk?"si":"NO", (didMove&&orderOk)?"OK":"<-- MAL");
        if (!(didMove && orderOk)) ok = false;

        // el modificador que quedo FUERA del stack lo libera el comando al caer del historial:
        // 101 pasos desalojan el del frente. Aca solo se comprueba que nada explota ni se pierde
        // el stack vivo (el leak/doble free no se ve desde el script, pero el crash si).
        m->activeModifier = 0;               // se va el Mirror; queda el Subdivision
        UndoModRemove(m);
        for (int k = 0; k < 105; k++) UndoCaptureSelection();
        const bool live = (m->modifiers.size() == 1 && m->modifiers[0] == sub);
        printf("      [modundo] historial lleno tras un Remove: la malla queda con %d modificador(es) %s\n",
               (int)m->modifiers.size(), live?"OK":"<-- MAL");
        if (!live) ok = false;

        if (!ok) { err = "modundo: el stack de modificadores no es deshacible"; return false; }
        printf("      [modundo] OK (Add / Remove / orden dejan paso de undo y el Remove no pierde el modificador)\n");
        return true;
    }

    // ============================================================================
    //  uipunteros : LOS PUNTEROS QUE LA UI SE GUARDA NO PUEDEN SOBREVIVIR AL BORRADO
    //
    //  Misma familia que el resto de las rondas, pero fuera del undo: un panel/popup se guarda
    //  un Object* (o un puntero a un MIEMBRO de ese objeto) y lo sigue usando despues de que lo
    //  borran. Con la direccion reciclada por el objeto siguiente, el efecto cae sobre el
    //  EQUIVOCADO, en silencio. Van los tres casos y los tres criterios distintos:
    //   (a) ColorPicker: 'target' (el float[4] del color, que ESCRIBE), 'palRef' y 'palObj'
    //       apuntan adentro del elemento -> se sueltan al cerrar Y cuando destruyen al dueno.
    //   (b) RedoMeshPanel: sus campos apuntan a MIEMBROS de la malla (&m->meshSize...) y el
    //       arrastre los escribe -> el panel se CIERRA cuando destruyen su malla.
    //   (c) W3D_OVERRIDE de textura del editor UV: nunca se desreferencia, es IDENTIDAD -> pasa a
    //       ir por Object::serial, que no se recicla.
    //  El borrado es el REAL (Eliminar -> DeleteUndo) MAS el desalojo del historial, que es lo
    //  que hace el free de verdad: sin desalojar no se libera nada y el test no probaria nada.
    // ============================================================================
    if (cmd == "uipointers") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();

        // ---- (a) ColorPicker ----
        if (!colorPicker) colorPicker = new ColorPicker();
        {
            Rect2D* r = new Rect2D(NULL);  r->SetNameObj("RectA");   // cuelga de la escena
            colorPicker->Open(r->color, 0, 0);
            colorPicker->SetPalette(&r->palColor, r, NULL);
            const bool opened = (colorPicker->target == r->color && colorPicker->palObj == (Object*)r);
            colorPicker->Close();
            const bool released = (colorPicker->target == NULL && colorPicker->palObj == NULL &&
                                colorPicker->palRef == NULL);
            printf("      [uipunteros] a1 ColorPicker cerrado: engancho=%s suelta target/palRef/palObj=%s %s\n",
                   opened?"si":"NO", released?"si":"NO", (opened&&released)?"OK":"<-- MAL (quedan colgados hasta la proxima apertura)");
            if (!(opened && released)) ok = false;

            // ...y con el picker ABIERTO, borrar el elemento
            colorPicker->Open(r->color, 0, 0);
            colorPicker->SetPalette(&r->palColor, r, NULL);
            DtDelete(r);
            for (int k = 0; k < 105; k++) UndoCaptureSelection(); // desaloja el paso -> free de verdad
            const bool releasedLive = (colorPicker->target == NULL && colorPicker->palObj == NULL &&
                                    colorPicker->palRef == NULL && PopUpActive != colorPicker);
            printf("      [uipunteros] a2 ColorPicker abierto y borran su elemento: suelta todo y cierra=%s %s\n",
                   releasedLive?"si":"NO", releasedLive?"OK":"<-- MAL (escribe el color de la memoria liberada)");
            if (!releasedLive) ok = false;
        }

        // ---- (b) RedoMeshPanel ----
        UndoClear();
        {
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->SetNameObj("MallaPanel");
            OpenMeshOperationPanel(m, RedoMeshPanel::Primitive, NULL);
            const bool opened = RedoMeshPanelActive();
            DtDelete(m);
            for (int k = 0; k < 105; k++) UndoCaptureSelection();
            const bool closed = !RedoMeshPanelActive();
            printf("      [uipunteros] b RedoMeshPanel: abrio=%s y al borrar SU malla se cierra=%s %s\n",
                   opened?"si":"NO", closed?"si":"NO",
                   (opened&&closed)?"OK":"<-- MAL (sus campos apuntan a miembros de la malla liberada y el drag los escribe)");
            if (!(opened && closed)) ok = false;
        }

        // ---- (c) W3D_OVERRIDE de textura del editor UV (identidad, no puntero) ----
        UndoClear();
        {
            Mesh* a = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); a->SetNameObj("UVa");
            NewMeshPart(a);                       // dos partes: la 0 (auto) y la 1 (a mano)
            UVSetTexOverride(a, 1);
            const bool fixed = (UVShownPart(a) == 1);
            const void* dirA = (const void*)a;
            DtDelete(a);
            for (int k = 0; k < 105; k++) UndoCaptureSelection();
            // forzar el RECICLADO de la direccion: la malla nueva tiene que caer en el mismo bloque
            Mesh* b = NULL; bool recycled = false;
            for (int k = 0; k < 8 && !recycled; k++) {
                b = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                recycled = ((const void*)b == dirA);
                if (!recycled && k < 7) { DtDelete(b); for (int j = 0; j < 105; j++) UndoCaptureSelection(); b = NULL; }
            }
            if (b) { b->SetNameObj("UVb"); NewMeshPart(b); }
            const int shown = b ? UVShownPart(b) : -1;
            const bool clean = (shown != 1);    // la malla nueva NO hereda el override de la vieja
            printf("      [uipunteros] c override de textura UV: fijado en la parte 1=%s direccion reciclada=%s "
                   "-> la malla NUEVA muestra la parte %d %s\n",
                   fixed?"si":"NO", recycled?"si":"no", shown, (fixed&&clean)?"OK":"<-- MAL (el override se quedo pegado a otra malla)");
            if (!(fixed && clean)) ok = false;
            if (!recycled) printf("      [uipunteros] c OJO: el allocator no reciclo la direccion; el caso no se probo\n");
        }

        if (!ok) { err = "uipointers: un puntero de la UI sobrevivio al borrado de su objeto"; return false; }
        printf("      [uipunteros] OK (picker, panel Add y override de textura sueltan/cierran al borrar su objeto)\n");
        return true;
    }

    // ============================================================================
    //  vaproxima : 'nextAnimation' es un INDICE a Mesh::animations (la cadena "cuando
    //  termina esta, segui con aquella"), se GUARDA en el .w3d ("proxima") y lo usa el
    //  runtime (VertexAnimation.cpp) y el lua animate(). El "-" de la tarjeta hace un erase
    //  que CORRE los indices: le avisaba al undo y al dope, pero NO a las referencias
    //  internas de la propia lista, asi que toda cadena que apuntaba mas arriba que la
    //  borrada pasaba a encadenar con la animacion DE AL LADO, en silencio, y se guardaba asi.
    // ============================================================================
    if (cmd == "vanext") {
        bool ok = true;
        extern void RestartScene();
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void _DeleteVertexFwdAnim(Mesh*);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        for (int i = 0; i < 5; i++) {
            char n[8]; sprintf(n, "V%d", i);
            NewActiveVertexAnimation(m, new VertexAnimation(m, n));
        }
        if (m->animations.size() != 5) { err = "vanext: no pude armar las 5 anims"; return false; }
        // cadenas cruzadas a proposito: una por ENCIMA de la borrada (se corre), una A la
        // borrada (queda sin destino) y una por DEBAJO (no se mueve).
        m->animations[0]->nextAnimation = 4;   // V0 -> V4  (encima: 4 -> 3)
        m->animations[1]->nextAnimation = 2;   // V1 -> V2  (la que se borra: -> -1)
        m->animations[2]->nextAnimation = 0;   // V2 -> V0  (se va con V2)
        m->animations[3]->nextAnimation = 1;   // V3 -> V1  (debajo: queda en 1)
        m->animations[4]->nextAnimation = 3;   // V4 -> V3  (encima: 3 -> 2)
        UndoClear();
        AnimSelVertex(m, 2);                      // la activa es la 2: el "-" borra ESA
        _DeleteVertexFwdAnim(m);

        std::string list;
        for (size_t i = 0; i < m->animations.size(); i++) {
            char b[64]; snprintf(b, sizeof(b), "%s%s->%d", i ? " " : "",
                                 m->animations[i]->name.c_str(), m->animations[i]->nextAnimation);
            list += b;
        }
        const int expected[4] = { 3, -1, 1, 2 };     // V0 V1 V3 V4
        const char* name[4]   = { "V0", "V1", "V3", "V4" };
        bool good = (m->animations.size() == 4);
        for (size_t i = 0; good && i < 4; i++)
            good = (m->animations[i]->name == name[i] && m->animations[i]->nextAnimation == expected[i]);
        printf("      [vaproxima] borrada la 2: %s (esperado V0->3 V1->-1 V3->1 V4->2) %s\n",
               list.c_str(), good ? "OK" : "<-- MAL (las cadenas quedaron apuntando a la animacion de al lado)");
        if (!good) ok = false;

        if (!ok) { err = "vanext: borrar una vertex anim no remapea los 'proxima' de las demas"; return false; }
        return true;
    }

    // ============================================================================
    //  zipfull : W3dZipWriter::Guardar NO puede devolver true con el archivo sin
    //  escribir. Consultaba ferror() ANTES de cerrar y descartaba el retorno de
    //  fclose; con un zip mas chico que el buffer de stdio (4 KB) todavia no hubo
    //  flush, asi que ferror da 0 y el ENOSPC recien aparece en el fclose.
    //  Se prueba contra /dev/full (escribe OK, falla al cerrar). Donde no exista
    //  (Windows / Symbian) el caso se saltea y queda el control del zip bueno.
    // ============================================================================
    if (cmd == "zipfull") {
        bool ok = true;
        // control: un zip normal se escribe y se relee
        {
            std::string zOk = W3dDebugFile("zipfull") + ".zip";
            W3dZipWriter w;
            w.AddText("scene.json", "{\"hola\":1}");
            bool g = w.Save(zOk);
            std::vector<W3dZipEntry> ents;
            bool l = g && W3dZipRead(zOk, &ents);
            printf("      [zipfull] control: guardar=%d releer=%d entradas=%d %s\n",
                   g ? 1 : 0, l ? 1 : 0, (int)ents.size(), (g && l && ents.size() == 1) ? "OK" : "MAL");
            if (!g || !l || ents.size() != 1) ok = false;
        }
        // el caso: destino que ACEPTA los bytes y falla al cerrar (disco lleno)
        {
            const char* full = "/dev/full";
            FILE* test = fopen(full, "wb");
            if (!test) {
                printf("      [zipfull] /dev/full no existe en esta plataforma: caso salteado\n");
            } else {
                fclose(test);
                W3dZipWriter w;
                // 630 bytes: MENOS que el buffer de stdio, o sea que sin el fclose
                // chequeado ferror() da 0 y Guardar devolvia TRUE
                w.AddText("scene.json", std::string(600, 'x'));
                bool g = w.Save(full);
                printf("      [zipfull] escribir a /dev/full -> Guardar=%s %s\n",
                       g ? "TRUE" : "FALSE",
                       g ? "<-- MAL (dice que guardo y no escribio nada)" : "OK");
                if (g) ok = false;
            }
        }
        if (!ok) { err = "zipfull: Guardar devuelve true con el archivo no escrito"; return false; }
        return true;
    }

    // ============================================================================
    //  capaorden : REORDENAR una lista con nombre de la malla (botones subir/bajar
    //  de las tarjetas Vertex Groups / UV Groups). Dos cosas:
    //   (1) tiene que dejar paso de undo (antes el orden se perdia sin Ctrl+Z);
    //   (2) los destinos de rename YA capturados van por INDICE: sin remapearlos, el
    //       Ctrl+Z de un rename anterior escribia el nombre viejo ENCIMA del elemento
    //       de al lado (corrupcion SILENCIOSA, ni crash ni aviso).
    // ============================================================================
    if (cmd == "layerorder") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        m->uvGroups.push_back(new UVGroup("A"));
        m->uvGroups.push_back(new UVGroup("B"));
        m->uvActiveGroup = 0;
        UndoClear();

        UVGroupRename(m, 0, "X");                 // [X, B], el undo apunta al INDICE 0
        MoveActiveUVGroup(m, +1);                 // baja el activo: [B, X]
        bool didMove = (m->uvGroups[0]->name == "B" && m->uvGroups[1]->name == "X" &&
                      m->uvActiveGroup == 1);
        printf("      [capaorden] mover: ['%s','%s'] activo=%d %s\n",
               m->uvGroups[0]->name.c_str(), m->uvGroups[1]->name.c_str(), m->uvActiveGroup,
               didMove ? "OK" : "MAL");
        if (!didMove) ok = false;

        UndoUndo();                              // (1) deshace el MOVER: [X, B]
        bool desMov = (m->uvGroups[0]->name == "X" && m->uvGroups[1]->name == "B" &&
                       m->uvActiveGroup == 0);
        printf("      [capaorden] undo mover: ['%s','%s'] activo=%d %s\n",
               m->uvGroups[0]->name.c_str(), m->uvGroups[1]->name.c_str(), m->uvActiveGroup,
               desMov ? "OK" : "<-- MAL (el reordenar no dejo paso de undo)");
        if (!desMov) ok = false;

        UndoUndo();                              // (2) deshace el RENAME: [A, B]
        bool desRow = (m->uvGroups[0]->name == "A" && m->uvGroups[1]->name == "B");
        printf("      [capaorden] undo rename: ['%s','%s'] %s\n",
               m->uvGroups[0]->name.c_str(), m->uvGroups[1]->name.c_str(),
               desRow ? "OK" : "<-- MAL (escribio el nombre viejo en el elemento equivocado)");
        if (!desRow) ok = false;

        // y con el REDO todo vuelve a [B, X] (el remapeo va en los dos sentidos)
        UndoRedo(); UndoRedo();
        bool reh = (m->uvGroups[0]->name == "B" && m->uvGroups[1]->name == "X");
        printf("      [capaorden] redo x2: ['%s','%s'] %s\n",
               m->uvGroups[0]->name.c_str(), m->uvGroups[1]->name.c_str(), reh ? "OK" : "MAL");
        if (!reh) ok = false;

        if (!ok) { err = "layerorder: reordenar una capa rompe el undo de los renames"; return false; }
        return true;
    }

    // ============================================================================
    //  capaindices : LAS OTRAS listas con destino de rename POR INDICE. 'layerorder' cubre
    //  vertex groups / UV groups; el comentario de Undo.h decia que eran "las unicas listas
    //  con botones de reordenar" y era FALSO. Habia TRES mas cuyos botones corrian los
    //  indices SIN paso de undo y SIN remapeo -> el Ctrl+Z de un rename anterior no deshacia
    //  el rename Y ADEMAS escribia el nombre viejo ENCIMA del elemento de al lado:
    //    A) UV maps        (boton subir/bajar de la tarjeta UV Maps)
    //    B) capas de color (idem tarjeta Color)
    //    C/D) clips 3D del esqueleto (Armature::animations): BORRAR y REORDENAR
    //    E) vertex anims   (boton "-" de la tarjeta Animation)
    //    F) clips 2D del armature 2D (idem)
    //
    //  OJO CON EL BORRADO (C/E/F): borrar tambien corre los indices, y es la mitad del fallo.
    //  El bloque F de 'nameslayers' NO lo detectaba porque borra el ULTIMO clip (indice fuera
    //  de rango despues del erase = no-op por casualidad). Lo que rompe es borrar uno de
    //  ABAJO, que DESPLAZA a los de arriba: por eso estos tres borran el indice 0.
    // ============================================================================
    if (cmd == "layerindices") {
        bool ok = true;
        extern void RestartScene();
        extern void _DeleteVertexFwdAnim(Mesh*);   // el boton "-" real de la vertex anim (Properties.cpp)
        struct Loc {
            static std::string ClipList(Armature* a) {
                std::string s;
                for (size_t i = 0; i < a->animations.size(); i++) { if (i) s += " "; s += "'" + a->animations[i]->name + "'"; }
                return s;
            }
            static std::string ListAnims(Mesh* m) {
                std::string s;
                for (size_t i = 0; i < m->animations.size(); i++) { if (i) s += " "; s += "'" + m->animations[i]->name + "'"; }
                return s;
            }
            static std::string ClipList2D(Mesh* m) {
                std::string s;
                for (size_t i = 0; i < m->Arm2DAnims().size(); i++) { if (i) s += " "; s += "'" + m->Arm2DAnims()[i]->name + "'"; }
                return s;
            }
        };

        // --- A: UV MAPS. renombrar la capa 0, BAJARLA con el boton, Ctrl+Z x2. Sin el
        //     arreglo el mover no dejaba paso de undo y el primer Ctrl+Z aplicaba el rename
        //     con el indice viejo -> escribia el nombre en la OTRA capa. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            DuplicateActiveUVMap(m);                       // 2 UV maps
            const std::string n0 = m->uvMaps[0]->name, n1 = m->uvMaps[1]->name;
            m->uvActiveMap = 0;
            UndoClear();
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::UVMap, 0));
            m->uvMaps[0]->name = "X";                   // ['X', n1]
            MoveActiveUVMap(m, +1);                     // el boton "bajar": [n1, 'X']
            bool didMove = (m->uvMaps.size() == 2 && m->uvMaps[0]->name == n1 &&
                          m->uvMaps[1]->name == "X" && m->uvActiveMap == 1);
            UndoUndo();                               // (1) deshace el MOVER
            bool desMov = (m->uvMaps[0]->name == "X" && m->uvMaps[1]->name == n1 && m->uvActiveMap == 0);
            const std::string after1 = "'" + m->uvMaps[0]->name + "','" + m->uvMaps[1]->name + "'";
            UndoUndo();                               // (2) deshace el RENAME
            bool desRow = (m->uvMaps[0]->name == n0 && m->uvMaps[1]->name == n1);
            const std::string after2 = "'" + m->uvMaps[0]->name + "','" + m->uvMaps[1]->name + "'";
            UndoRedo(); UndoRedo();                 // y el redo devuelve todo al estado movido
            bool reh = (m->uvMaps[0]->name == n1 && m->uvMaps[1]->name == "X");
            printf("      [capaindices] A uv maps mover+undo: movio=%s undoMover=%s undoRename=%s redo=%s "
                   "(esperado 'X','%s' / '%s','%s') %s\n",
                   didMove ? "si" : "NO", after1.c_str(), after2.c_str(), reh ? "si" : "NO",
                   n1.c_str(), n0.c_str(), n1.c_str(),
                   (didMove && desMov && desRow && reh) ? "OK" : "<-- MAL (el mover no deja undo / no remapea)");
            if (!(didMove && desMov && desRow && reh)) ok = false;
        }

        // --- B: CAPAS DE COLOR, mismo repro (misma tarjeta, otra lista) ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            DuplicateActiveColorLayer(m);                  // 2 capas de color
            const std::string n0 = m->colorLayers[0]->name, n1 = m->colorLayers[1]->name;
            m->activeColor = 0;
            UndoClear();
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::ColorLayer, 0));
            m->colorLayers[0]->name = "Y";
            MoveActiveColorLayer(m, +1);                 // [n1, 'Y']
            bool didMove = (m->colorLayers.size() == 2 && m->colorLayers[0]->name == n1 &&
                          m->colorLayers[1]->name == "Y" && m->activeColor == 1);
            UndoUndo();
            bool desMov = (m->colorLayers[0]->name == "Y" && m->colorLayers[1]->name == n1 && m->activeColor == 0);
            UndoUndo();
            bool desRow = (m->colorLayers[0]->name == n0 && m->colorLayers[1]->name == n1);
            printf("      [capaindices] B capas de color mover+undo: movio=%s undoMover=%s final='%s','%s' "
                   "(esperado '%s','%s') %s\n",
                   didMove ? "si" : "NO", desMov ? "si" : "NO",
                   m->colorLayers[0]->name.c_str(), m->colorLayers[1]->name.c_str(),
                   n0.c_str(), n1.c_str(),
                   (didMove && desMov && desRow) ? "OK" : "<-- MAL (el mover no deja undo / no remapea)");
            if (!(didMove && desMov && desRow)) ok = false;
        }

        // --- C: CLIPS 3D, BORRANDO UNO DE ABAJO. El "-" de la tarjeta Animation no empuja
        //     ningun paso de undo, asi que el indice stale pega de lleno: se renombra el clip
        //     1 y se borra el 0. El destino tiene que SEGUIR a su clip (que ahora es el 0) y
        //     el Ctrl+Z devolverle SU nombre, no pisar al vecino. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigBorrar");
            CreateAnimation(a); CreateAnimation(a); CreateAnimation(a);
            a->animations[0]->name = "C0"; a->animations[1]->name = "C1"; a->animations[2]->name = "C2";
            UndoClear();
            UndoCaptureRename(W3dDestClipArm(a, 1));
            a->animations[1]->name = "Trotar";            // ['C0','Trotar','C2']
            a->activeAnim = 0;
            UndoDeleteClipArm(a);                         // el "-" borra el de ABAJO: ['Trotar','C2']
            UndoUndo();                                   // el rename vuelve a SU clip: ['C1','C2']
            bool repC = (a->animations.size() == 2 && a->animations[0]->name == "C1" &&
                         a->animations[1]->name == "C2");
            printf("      [capaindices] C clip 3D borrando el de abajo + undo: %s (esperado 'C1' 'C2') %s\n",
                   Loc::ClipList(a).c_str(),
                   repC ? "OK" : "<-- MAL (el undo escribio el nombre viejo en el clip de al lado)");
            if (!repC) ok = false;
        }

        // --- D: CLIPS 3D, REORDENANDO. Mismo patron que A/B pero la lista vive en el
        //     Armature (no es una capa de la malla): el boton tiene que dejar paso de undo
        //     y remapear. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigMover");
            CreateAnimation(a); CreateAnimation(a);
            a->animations[0]->name = "C0"; a->animations[1]->name = "C1";
            UndoClear();
            UndoCaptureRename(W3dDestClipArm(a, 1));
            a->animations[1]->name = "Trotar";            // ['C0','Trotar']
            a->activeAnim = 1;
            bool didMove = UndoMoveClipArm(a, 1, 0);       // el boton "subir": ['Trotar','C0']
            didMove = didMove && a->animations[0]->name == "Trotar" && a->animations[1]->name == "C0" &&
                    a->activeAnim == 0;
            UndoUndo();                               // (1) deshace el MOVER: ['C0','Trotar']
            bool desMov = (a->animations[0]->name == "C0" && a->animations[1]->name == "Trotar" &&
                           a->activeAnim == 1);
            UndoUndo();                               // (2) deshace el RENAME: ['C0','C1']
            bool desRow = (a->animations.size() == 2 && a->animations[0]->name == "C0" &&
                           a->animations[1]->name == "C1");
            printf("      [capaindices] D clip 3D mover + undo x2: movio=%s undoMover=%s final=%s "
                   "(esperado 'C0' 'C1') %s\n",
                   didMove ? "si" : "NO", desMov ? "si" : "NO", Loc::ClipList(a).c_str(),
                   (didMove && desMov && desRow) ? "OK" : "<-- MAL (el mover no deja undo / no remapea)");
            if (!(didMove && desMov && desRow)) ok = false;
        }

        // --- E: VERTEX ANIMS (Mesh::animations). El "-" tampoco empuja nada: mismo borrado
        //     de uno de ABAJO. Sin VertexAnimationActive registrado, el boton borra la 0. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->animations.push_back(new VertexAnimation(m, "V0"));
            m->animations.push_back(new VertexAnimation(m, "V1"));
            m->animations.push_back(new VertexAnimation(m, "V2"));
            UndoClear();
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::VertAnim, 1));
            m->animations[1]->name = "Trotar";            // ['V0','Trotar','V2']
            _DeleteVertexFwdAnim(m);                      // borra la 0: ['Trotar','V2']
            UndoUndo();                                   // ['V1','V2']
            bool repE = (m->animations.size() == 2 && m->animations[0]->name == "V1" &&
                         m->animations[1]->name == "V2");
            printf("      [capaindices] E vertex anim borrando la de abajo + undo: %s (esperado 'V1' 'V2') %s\n",
                   Loc::ListAnims(m).c_str(),
                   repE ? "OK" : "<-- MAL (el undo escribio el nombre viejo en la anim de al lado)");
            if (!repE) ok = false;
        }

        // --- F: CLIPS 2D del armature 2D (Armature2D::anims): idem, borrando el de abajo ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->Arm2DAdd("Rig2D");
            Arm2DCreateAnimation(m); Arm2DCreateAnimation(m); Arm2DCreateAnimation(m);
            Armature2D* arm = m->Arm2DActiveP();
            if (!arm || m->Arm2DAnims().size() != 3) { err = "layerindices: no pude armar los clips 2D"; return false; }
            const std::string c1 = m->Arm2DAnims()[1]->name, c2 = m->Arm2DAnims()[2]->name;
            UndoClear();
            UndoCaptureRename(W3dDestClip2D(m, arm, 1));
            m->Arm2DAnims()[1]->name = "Trotar";
            m->Arm2DActiveAnim() = 0;
            UndoDeleteClip2D(m);                          // borra el de abajo
            UndoUndo();
            bool repF = (m->Arm2DAnims().size() == 2 && m->Arm2DAnims()[0]->name == c1 &&
                         m->Arm2DAnims()[1]->name == c2);
            printf("      [capaindices] F clip 2D borrando el de abajo + undo: %s (esperado '%s' '%s') %s\n",
                   Loc::ClipList2D(m).c_str(), c1.c_str(), c2.c_str(),
                   repF ? "OK" : "<-- MAL (el undo escribio el nombre viejo en el clip de al lado)");
            if (!repF) ok = false;
        }

        if (!ok) { err = "layerindices: mover/borrar una lista con nombre rompe el undo de los renames"; return false; }
        return true;
    }

    // ============================================================================
    //  escenaborra : las ANIMACIONES DE ESCENA (SceneAnimations, lista GLOBAL) eran la
    //  lista que faltaba de la familia (2) de Undo.h. Su rename SI se captura por indice
    //  (W3dDestGlobal(SceneAnimG, ActiveSceneAnim), Properties.cpp) y el "-" de la tarjeta
    //  Animation caia en DeleteActiveScene(), que hace erase(begin()+ActiveSceneAnim) SIN
    //  empujar ningun paso y SIN avisar -> borrar una escena de ABAJO corria los indices y
    //  el Ctrl+Z del rename escribia el nombre viejo ENCIMA de la escena de al lado.
    //  Es 100% alcanzable por UI: el selector deja elegir cualquier escena y borrarla.
    //  El bloque B cubre la CONDICION del arreglo: con UNA sola escena el Core NO borra
    //  (solo vacia sus curvas), asi que avisar ahi correria los indices sin borrado.
    // ============================================================================
    if (cmd == "scenedelete") {
        bool ok = true;
        extern void RestartScene();
        extern void _AnimOfCardFwd();   // el "-" REAL de la tarjeta Animation (Properties.cpp)
        struct Loc {
            static std::string List() {
                std::string s;
                for (size_t i = 0; i < SceneAnimations.size(); i++) { if (i) s += " "; s += "'" + SceneAnimations[i]->name + "'"; }
                return s;
            }
        };

        // --- A: UNA SOLA escena. El Core NO borra (siempre queda una): avisar aca correria
        //     los indices SIN borrado y el undo del rename quedaria apuntando a la nada.
        //     Va PRIMERO porque la lista de escenas NO la resetea RestartScene (es global
        //     de proyecto) y al arrancar el proceso esta vacia = arranca con una sola. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            InitSceneAnimations();
            if (SceneAnimations.size() != 1) { err = "scenedelete: la escena nueva no arranca con 1 animacion"; return false; }
            SceneAnimations[0]->name = "Unica";
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            ActiveSceneAnim = 0;
            UndoClear();
            UndoCaptureRename(W3dDestGlobal(W3dRenameDest::SceneAnimG, 0));
            SceneAnimations[0]->name = "Vuelo";
            _AnimOfCardFwd();                       // no borra nada (solo vacia las curvas)
            UndoUndo();
            bool repA = (SceneAnimations.size() == 1 && SceneAnimations[0]->name == "Unica");
            printf("      [escenaborra] A con UNA sola escena el '-' no borra: %s (esperado 'Unica') %s\n",
                   Loc::List().c_str(),
                   repA ? "OK" : "<-- MAL (se aviso un borrado que no paso: el undo quedo apuntando a la nada)");
            if (!repA) ok = false;
        }

        // --- B: CUATRO escenas E0..E3, renombrar E2, activar E0 y apretar "-" ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            InitSceneAnimations();
            while ((int)SceneAnimations.size() < 4) NewScene();
            if ((int)SceneAnimations.size() != 4) { err = "scenedelete: no pude armar las 4 escenas"; return false; }
            for (int i = 0; i < 4; i++) { char n[8]; sprintf(n, "E%d", i); SceneAnimations[i]->name = n; }
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;  // la tarjeta muestra la ESCENA
            ActiveSceneAnim = 2;
            UndoClear();
            UndoCaptureRename(W3dDestGlobal(W3dRenameDest::SceneAnimG, 2));
            SceneAnimations[2]->name = "Vuelo";      // ['E0','E1','Vuelo','E3']
            ActiveSceneAnim = 0;                     // el selector deja elegir CUALQUIERA
            _AnimOfCardFwd();                        // el "-": borra E0 -> ['E1','Vuelo','E3']
            // (fase 6) el borrado es DESHACIBLE: el primer Ctrl+Z devuelve E0 a su lugar, el segundo el rename
            // a SU escena (la de al lado no se toca)
            UndoUndo();
            const bool turn = (SceneAnimations.size() == 4 && SceneAnimations[0]->name == "E0" &&
                                 SceneAnimations[2]->name == "Vuelo" && ActiveSceneAnim == 0);
            printf("      [escenaborra] B Ctrl+Z del '-': %s (esperado 'E0' 'E1' 'Vuelo' 'E3', activa 0) %s\n",
                   Loc::List().c_str(), turn ? "OK" : "<-- MAL (el borrado no volvio a su lugar)");
            if (!turn) ok = false;
            UndoUndo();                          // el rename vuelve a SU escena
            bool repB = (SceneAnimations.size() == 4 && SceneAnimations[0]->name == "E0" && SceneAnimations[1]->name == "E1" &&
                         SceneAnimations[2]->name == "E2" && SceneAnimations[3]->name == "E3");
            printf("      [escenaborra] B borrar la escena de abajo + undo x2: %s (esperado 'E0' 'E1' 'E2' 'E3') %s\n",
                   Loc::List().c_str(),
                   repB ? "OK" : "<-- MAL (el undo escribio el nombre viejo en la escena de al lado)");
            if (!repB) ok = false;
            UndoRedo(); UndoRedo();            // ...y Ctrl+Y dos veces: el rename y el borrado otra vez
            const bool redone = (SceneAnimations.size() == 3 && SceneAnimations[0]->name == "E1" &&
                                  SceneAnimations[1]->name == "Vuelo" && SceneAnimations[2]->name == "E3");
            printf("      [escenaborra] B Ctrl+Y x2: %s (esperado 'E1' 'Vuelo' 'E3') %s\n",
                   Loc::List().c_str(), redone ? "OK" : "<-- MAL");
            if (!redone) ok = false;
        }

        if (!ok) { err = "scenedelete: borrar una animacion de escena rompe el undo de los renames"; return false; }
        return true;
    }

    // ============================================================================
    //  luaquitar : las REFS DE LOS SCRIPTS LUA. El destino es (objeto + INDICE de script +
    //  indice de ref). Las refs solo crecen, pero la LISTA DE SCRIPTS se borra desde la
    //  tarjeta (la ultima fila, "quitar") y eso corre el .i de los destinos ya capturados.
    //  Sin el aviso, el Ctrl+Z de un rename de objeto no deshacia la ref Y ADEMAS escribia
    //  el nombre viejo encima de la ref de OTRO script: vinculo roto en silencio.
    // ============================================================================
    if (cmd == "luaremove") {
        bool ok = true;
        extern void RestartScene();
        extern void _RemoveObjectFwdScript(Object*, int);  // la ultima fila REAL de la tarjeta (Properties.cpp)
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;

        Object* ball = NewMesh(MeshType(MeshType::UVsphere), NULL, false);
        W3dRenameObject(ball, "Pelota", false);
        Object* camera = NewMesh(MeshType(MeshType::plane), NULL, false);
        W3dRenameObject(camera, "Camara", false);
        Object* ctrl = NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dRenameObject(ctrl, "Ctrl", false);
        ctrl->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = "a.lua"; e.refs.push_back(std::make_pair(std::string("uno"),      std::string("Ctrl")));
          ctrl->scriptData->scripts.push_back(e); }
        { W3dScriptEntry e; e.path = "b.lua"; e.refs.push_back(std::make_pair(std::string("objetivo"), std::string("Pelota")));
          ctrl->scriptData->scripts.push_back(e); }
        { W3dScriptEntry e; e.path = "c.lua"; e.refs.push_back(std::make_pair(std::string("riel"),     std::string("Camara")));
          ctrl->scriptData->scripts.push_back(e); }
        UndoClear();

        // el rename ARRASTRA la ref de b.lua (indice de script 1) y la captura por indice
        W3dRenameObject(ball, "Bola", false);
        std::vector<W3dScriptEntry>& sc = ctrl->scriptData->scripts;
        bool row = (sc.size() == 3 && sc[1].refs[0].second == "Bola");
        printf("      [luaquitar] rename Pelota->Bola: b.lua:'%s' %s\n",
               sc[1].refs[0].second.c_str(), row ? "OK" : "MAL");
        if (!row) ok = false;

        _RemoveObjectFwdScript(ctrl, 0);       // quitar a.lua: [b.lua, c.lua]
        UndoUndo();                            // la ref tiene que volver a SU script
        bool rep = (sc.size() == 2 && sc[0].path == "b.lua" && sc[1].path == "c.lua" &&
                    sc[0].refs[0].second == "Pelota" && sc[1].refs[0].second == "Camara");
        printf("      [luaquitar] quitar a.lua + undo: 'b.lua:%s' 'c.lua:%s' (esperado 'b.lua:Pelota' 'c.lua:Camara') %s\n",
               sc.size() > 0 && !sc[0].refs.empty() ? sc[0].refs[0].second.c_str() : "?",
               sc.size() > 1 && !sc[1].refs.empty() ? sc[1].refs[0].second.c_str() : "?",
               rep ? "OK" : "<-- MAL (el undo escribio la ref vieja encima de la ref de OTRO script)");
        if (!rep) ok = false;

        if (!ok) { err = "luaremove: quitar un script rompe el undo de las refs de lua"; return false; }
        return true;
    }

    // ============================================================================
    //  luamover : la tarjeta "Control" ahora REORDENA scripts (Move Up / Move Down) y el
    //  orden de la lista ES el orden de ejecucion. Mover corre los indices igual que
    //  borrar, asi que el destino de rename de las refs de lua -(objeto, INDICE de script,
    //  indice de ref)- tiene que remapearse (UndoMovedList). Sin eso, el Ctrl+Z de un
    //  rename anterior escribe el nombre viejo encima de la ref del OTRO script.
    // ============================================================================
    if (cmd == "luamove") {
        bool ok = true;
        extern void RestartScene();
        extern void _MoveObjectFwdScript(Object*, int, int);  // el boton REAL (Properties.cpp)
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;

        Object* ball = NewMesh(MeshType(MeshType::UVsphere), NULL, false);
        W3dRenameObject(ball, "Pelota", false);
        Object* camera = NewMesh(MeshType(MeshType::plane), NULL, false);
        W3dRenameObject(camera, "Camara", false);
        Object* ctrl = NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dRenameObject(ctrl, "Ctrl", false);
        ctrl->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = "a.lua"; e.refs.push_back(std::make_pair(std::string("uno"),      std::string("Ctrl")));
          ctrl->scriptData->scripts.push_back(e); }
        { W3dScriptEntry e; e.path = "b.lua"; e.refs.push_back(std::make_pair(std::string("objetivo"), std::string("Pelota")));
          ctrl->scriptData->scripts.push_back(e); }
        { W3dScriptEntry e; e.path = "c.lua"; e.refs.push_back(std::make_pair(std::string("riel"),     std::string("Camara")));
          ctrl->scriptData->scripts.push_back(e); }
        UndoClear();

        // el rename ARRASTRA la ref de b.lua (indice de script 1) y la captura por indice
        W3dRenameObject(ball, "Bola", false);
        std::vector<W3dScriptEntry>& sc = ctrl->scriptData->scripts;

        _MoveObjectFwdScript(ctrl, 1, 0);     // b.lua sube: [b.lua, a.lua, c.lua]
        bool order = (sc.size() == 3 && sc[0].path == "b.lua" && sc[1].path == "a.lua" && sc[2].path == "c.lua");
        printf("      [luamover] Move Up de b.lua: [%s, %s, %s] %s\n",
               sc[0].path.c_str(), sc[1].path.c_str(), sc[2].path.c_str(), order ? "OK" : "MAL");
        if (!order) ok = false;
        bool act = (ctrl->scriptData->active == 0);
        printf("      [luamover] el ACTIVO viaja con el script movido: activo=%d %s\n",
               ctrl->scriptData->active, act ? "OK" : "MAL");
        if (!act) ok = false;

        UndoUndo();                          // la ref tiene que volver a SU script (ahora en 0)
        bool rep = (sc.size() == 3 && sc[0].path == "b.lua" && sc[0].refs[0].second == "Pelota" &&
                    sc[1].refs[0].second == "Ctrl" && sc[2].refs[0].second == "Camara");
        printf("      [luamover] undo del rename tras mover: 'b.lua:%s' 'a.lua:%s' 'c.lua:%s' (esperado Pelota/Ctrl/Camara) %s\n",
               sc[0].refs[0].second.c_str(), sc[1].refs[0].second.c_str(), sc[2].refs[0].second.c_str(),
               rep ? "OK" : "<-- MAL (el undo escribio la ref vieja encima de la ref de OTRO script)");
        if (!rep) ok = false;

        if (!ok) { err = "luamove: reordenar scripts rompe el undo de las refs de lua"; return false; }
        return true;
    }

    // ============================================================================
    //  cliporden : los pasos de REORDENAR tambien guardan INDICES. LayerOrderUndo y
    //  ClipOrderUndo se quedan con (a,b)/(i,j), asi que un borrado NO deshacible en el
    //  medio -justo el caso de los clips 3D, que tienen los dos botones- los deja stale y
    //  el Ctrl+Z intercambia el PAR EQUIVOCADO: no corrompe nombres, pero deja un orden
    //  que NUNCA existio. Por eso los dos comandos implementan RemapList.
    // ============================================================================
    if (cmd == "cliporder") {
        bool ok = true;
        extern void RestartScene();
        struct Loc {
            static std::string ClipList(Armature* a) {
                std::string s;
                for (size_t i = 0; i < a->animations.size(); i++) { if (i) s += " "; s += "'" + a->animations[i]->name + "'"; }
                return s;
            }
        };
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigOrden");
        CreateAnimation(a); CreateAnimation(a); CreateAnimation(a); CreateAnimation(a);
        if (a->animations.size() != 4) { err = "cliporder: no pude armar los 4 clips"; return false; }
        for (int i = 0; i < 4; i++) { char n[8]; sprintf(n, "K%d", i); a->animations[i]->name = n; }
        a->activeAnim = 1;
        UndoClear();

        bool didMove = UndoMoveClipArm(a, 1, 2);          // el boton "bajar" K1: ['K0','K2','K1','K3']
        didMove = didMove && a->animations[1]->name == "K2" && a->animations[2]->name == "K1" &&
                a->activeAnim == 2;
        printf("      [cliporden] bajar K1: %s activo=%d %s\n",
               Loc::ClipList(a).c_str(), a->activeAnim, didMove ? "OK" : "MAL");
        if (!didMove) ok = false;

        a->activeAnim = 0;
        UndoDeleteClipArm(a);                            // el "-" borra K0: ['K2','K1','K3']
        bool deleted = (a->animations.size() == 3 && a->animations[0]->name == "K2");
        if (!deleted) ok = false;

        UndoUndo();                                  // deshace el MOVER, ya corrido
        bool rep = (a->animations.size() == 3 && a->animations[0]->name == "K1" &&
                    a->animations[1]->name == "K2" && a->animations[2]->name == "K3");
        printf("      [cliporden] borrar K0 + undo del mover: %s (esperado 'K1' 'K2' 'K3') %s\n",
               Loc::ClipList(a).c_str(),
               rep ? "OK" : "<-- MAL (el undo intercambio el PAR EQUIVOCADO: orden que nunca existio)");
        if (!rep) ok = false;

        // y si el borrado se lleva UNA DE LAS DOS PUNTAS del intercambio, el paso MUERE
        // (no-op seguro) en vez de mover un par que ya no significa nada.
        {
            RestartScene();
            Armature* b = new Armature(NULL, Vector3(0,0,0)); b->SetNameObj("RigOrden2");
            CreateAnimation(b); CreateAnimation(b); CreateAnimation(b);
            b->animations[0]->name = "K0"; b->animations[1]->name = "K1"; b->animations[2]->name = "K2";
            b->activeAnim = 1;
            UndoClear();
            UndoMoveClipArm(b, 1, 2);                   // ['K0','K2','K1']
            b->activeAnim = 2;                          // el clip movido (K1)
            UndoDeleteClipArm(b);                       // se borra UNA punta: ['K0','K2']
            UndoUndo();
            bool dead = (b->animations.size() == 2 && b->animations[0]->name == "K0" &&
                           b->animations[1]->name == "K2");
            printf("      [cliporden] borrar una PUNTA del intercambio + undo: %s (esperado 'K0' 'K2', paso muerto) %s\n",
                   Loc::ClipList(b).c_str(), dead ? "OK" : "<-- MAL (el paso stale reordeno igual)");
            if (!dead) ok = false;
        }

        if (!ok) { err = "cliporder: un borrado deja stale el paso de reordenar"; return false; }
        return true;
    }

    handled = false;
    return false;
}
