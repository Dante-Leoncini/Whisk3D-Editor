#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropList.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Outliner.h"
#include "ViewPorts/Parent.h"
#include <algorithm>
#include "objects/ObjectMode.h"
#include "animation/Armature2DAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptRig2DCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- uvarm2d [prefijo] : ARMATURE 2D DEL MESH (correccion de spec). Crea el armature DENTRO
    //      de la malla desde el editor UV (Armature2DCreate/extruir/duplicar/borrar/desconectar),
    //      pesa por NOMBRE (hueso = vertex group) con pesos sinteticos, posa en 2D (trasladar/
    //      rotar/scale, con jerarquia) -> asserts EXACTOS de los UV deformados, ejercita el
    //      transform modal del editor (start/delta/confirm/cancel) y cierra con el ROUND-TRIP
    //      del .w3d BYTE A BYTE (guardar -> reabrir -> verificar -> re-guardar -> comparar). ----
    if (cmd == "uvarm2d") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("uvarm2d");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Malla2D";
        m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);

        // 1) CREAR el armature 2D del mesh: 1 hueso + UV GROUP homonimo (binding 2D: hueso <->
        //    UV group, pesos por corner) + entra a modo huesos. NO crea vertex groups: esos son
        //    del armature 3D.
        uv->Armature2DCreate(m);
        bool groupBone = false;
        for (size_t g = 0; g < m->uvGroups.size(); g++) if (m->uvGroups[g]->name == "Bone") groupBone = true;
        bool noVg = m->vertexGroups.empty();
        bool createOk = (m->Arm2DBones().size() == 1 && m->Arm2DBones()[0].name == "Bone" &&
                        m->Arm2DActiveBone() == 0 && uv->uvMode == UVModeBones && groupBone && noVg);
        printf("      [uvarm2d] crear: huesos=%d name='%s' UV group homonimo=%d sin vertex groups=%d modo=%d (esperado 1/'Bone'/1/1/%d) %s\n",
               (int)m->Arm2DBones().size(), m->Arm2DBones().empty()?"":m->Arm2DBones()[0].name.c_str(),
               groupBone?1:0, noVg?1:0, uv->uvMode, UVModeBones, createOk?"OK":"MAL");
        if (!createOk) ok = false;

        // 2) EXTRUIR: hijo conectado desde el tail del activo, con su UV group
        int b1 = uv->Bone2DExtrude(m);
        bool extOk = (b1 == 1 && m->Arm2DBones().size() == 2 && m->Arm2DBones()[1].parent == 0 &&
                      fabsf(m->Arm2DBones()[1].headU - m->Arm2DBones()[0].tailU) < 1e-6f &&
                      fabsf(m->Arm2DBones()[1].headV - m->Arm2DBones()[0].tailV) < 1e-6f &&
                      m->Arm2DBones()[1].name == "Bone.001");
        bool groupChild = false;
        for (size_t g = 0; g < m->uvGroups.size(); g++) if (m->uvGroups[g]->name == "Bone.001") groupChild = true;
        printf("      [uvarm2d] extruir: idx=%d padre=%d head==tail(padre)=%d name='%s' UV group=%d %s\n",
               b1, (b1==1)?m->Arm2DBones()[1].parent:-99, extOk?1:0,
               (b1==1)?m->Arm2DBones()[1].name.c_str():"?", groupChild?1:0, (extOk&&groupChild)?"OK":"MAL");
        if (!extOk || !groupChild) ok = false;

        // 3) estructura: extruir desde el hijo, borrar el del medio (re-parenta al abuelo),
        //    duplicar (suelto) y borrarlo, desconectar y re-conectar
        m->Arm2DActiveBone() = 1;
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 1);
        int b2 = uv->Bone2DExtrude(m);                    // b2 = hijo de 1
        bool chain = (b2 == 2 && m->Arm2DBones()[2].parent == 1);
        // el extrude deja los huesos con LARGO CERO (el caller los arrastra): darles geometria real
        // A(0.5,0.5)-(0.5,0.4) -> B(0.5,0.4)-(0.5,0.3) -> C(0.5,0.3)-(0.5,0.2), toda la cadena soldada.
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.4f;
        m->Arm2DBones()[1].headU = 0.5f; m->Arm2DBones()[1].headV = 0.4f;
        m->Arm2DBones()[1].tailU = 0.5f; m->Arm2DBones()[1].tailV = 0.3f; m->Arm2DBones()[1].connected = true;
        m->Arm2DBones()[2].headU = 0.5f; m->Arm2DBones()[2].headV = 0.3f;
        m->Arm2DBones()[2].tailU = 0.5f; m->Arm2DBones()[2].tailV = 0.2f; m->Arm2DBones()[2].connected = true;
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 1);
        m->Arm2DActiveBone() = 1;
        uv->Bone2DDelete(m);                              // borra el del medio
        bool reparent = (m->Arm2DBones().size() == 2 && m->Arm2DBones()[1].parent == 0);
        // FLAG 'conectado' tras el re-parenteo al ABUELO: C no se movio, asi que su head (0.5,0.3) ya NO
        // cae en el tail de A (0.5,0.4) -> el flag tiene que quedar en FALSE. Antes quedaba en true y el
        // hueso decia "soldado" con las puntas separadas. Las POSICIONES no se tocan.
        bool flagOk = reparent && !m->Arm2DBones()[1].connected && !Bone2DIsConnected(m, 1) &&
                      fabsf(m->Arm2DBones()[1].headV - 0.3f) < 1e-6f &&
                      fabsf(m->Arm2DBones()[1].tailV - 0.2f) < 1e-6f &&
                      fabsf(m->Arm2DBones()[0].tailV - 0.4f) < 1e-6f;
        printf("      [uvarm2d] extruir cadena=%s | borrar el del medio: huesos=%d hijo re-parenta a %d (esperado 0) %s | conectado=%d (esperado 0, puntas separadas) posiciones intactas %s\n",
               chain?"OK":"MAL", (int)m->Arm2DBones().size(),
               m->Arm2DBones().size()>1?m->Arm2DBones()[1].parent:-99, reparent?"OK":"MAL",
               (m->Arm2DBones().size()>1 && m->Arm2DBones()[1].connected)?1:0, flagOk?"OK":"MAL");
        if (!chain || !reparent || !flagOk) ok = false;
        // el OTRO lado del invariante: si tras subir al abuelo las puntas SI coinciden (el del medio
        // era degenerado, head == tail) el hueso sigue soldado de verdad y el flag se CONSERVA.
        {
            W3dBone2D bmed;                                // B degenerado entre A y C
            bmed.name = "BoneCero"; bmed.parent = 0; bmed.connected = true;
            bmed.headU = 0.5f; bmed.headV = 0.4f; bmed.tailU = 0.5f; bmed.tailV = 0.4f;
            m->Arm2DBones().insert(m->Arm2DBones().begin() + 1, bmed);
            m->Arm2DBones()[2].parent = 1; m->Arm2DBones()[2].connected = true;   // C cuelga del degenerado
            m->Arm2DBones()[2].headU = 0.5f; m->Arm2DBones()[2].headV = 0.4f;     // head == tail de B == tail de A
            for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 1);
            m->Arm2DActiveBone() = 1;
            uv->Bone2DDelete(m);
            bool pegOk = (m->Arm2DBones().size() == 2 && m->Arm2DBones()[1].parent == 0 &&
                          m->Arm2DBones()[1].connected && Bone2DIsConnected(m, 1));
            printf("      [uvarm2d] ... con las puntas COINCIDIENDO el flag se conserva: conectado=%d (esperado 1) %s\n",
                   (m->Arm2DBones().size()>1 && m->Arm2DBones()[1].connected)?1:0, pegOk?"OK":"MAL");
            if (!pegOk) ok = false;
            // idempotente: sobre un armature que ya cumple el invariante no cambia nada
            bool idem = !Bone2DSanitizeConnected(m) && m->Arm2DBones()[1].connected;
            printf("      [uvarm2d] sanear conectado idempotente: %s\n", idem?"OK":"MAL");
            if (!idem) ok = false;
        }
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 1);
        m->Arm2DActiveBone() = 1;
        int bd = uv->Bone2DDuplicate(m);
        bool dupOk = (bd == 2 && m->Arm2DBones().size() == 3 && m->Arm2DBones()[2].parent == -1 &&
                      m->Arm2DBones()[2].name != m->Arm2DBones()[1].name);
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 2);
        m->Arm2DActiveBone() = 2;
        uv->Bone2DDelete(m);                              // limpia el duplicado
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 1);
        bool descOk = uv->Bone2DDisconnect(m) && m->Arm2DBones()[1].parent == -1;
        m->Arm2DBones()[1].parent = 0;                       // re-conectar para el test de jerarquia
        printf("      [uvarm2d] duplicar (suelto)=%s | desconectar=%s\n", dupOk?"OK":"MAL", descOk?"OK":"MAL");
        if (!dupOk || !descOk) ok = false;
        // el nombre 'Bone.001' quedo re-bindeado al hueso 1 (mismo nombre del extrude original)
        if (m->Arm2DBones()[1].name != "Bone.001") { printf("      [uvarm2d] OJO: hijo se llama '%s'\n", m->Arm2DBones()[1].name.c_str()); }

        // 3b) SELECCION DE PUNTA + SOLDADURA (lote de pulido): cadena conocida 0-1 conectada
        //     (head del hijo == tail del padre en (0.5,0.25)).
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.25f;
        m->Arm2DBones()[1].headU = 0.5f; m->Arm2DBones()[1].headV = 0.25f;
        m->Arm2DBones()[1].tailU = 0.5f; m->Arm2DBones()[1].tailV = 0.0f;
        m->Arm2DBones()[1].parent = 0; m->Arm2DBones()[1].connected = true;
        {
            extern PopupMenu* OpenMenu;
            // pick: replica del mapeo UV->px del editor (cubo sin textura -> aspecto 1:1)
            float cxp, cyp, sp; uv->ParamsUV(cxp, cyp, sp);
            #define UV2PX(u) (cxp + ((u) - 0.5f) * sp)
            #define UV2PY(v) (cyp + ((v) - 0.5f) * sp)
            int mk = 0;
            int pTail = uv->Bone2DPick(m, UV2PX(0.5f), UV2PY(0.0f) + 3.0f, false, &mk); // punta tail del hijo
            bool pickTail = (pTail == 1 && mk == 2);
            int pBody = uv->Bone2DPick(m, UV2PX(0.5f) + 4.0f, UV2PY(0.125f), false, &mk); // cuerpo del hijo
            bool pickBody = (pBody == 1 && mk == 3);
            int pComp = uv->Bone2DPick(m, UV2PX(0.5f), UV2PY(0.25f), false, &mk); // punta COMPARTIDA
            bool pickComp = (pComp >= 0 && mk != 3); // una punta (no el cuerpo)
            printf("      [uvarm2d] pick: tail hijo=(%d,mask %d) OK=%s | cuerpo=(%d,mask %d) OK=%s | compartida= punta %s\n",
                   pTail, pickTail?2:mk, pickTail?"OK":"MAL", pBody, pickBody?3:mk,
                   pickBody?"OK":"MAL", pickComp?"OK":"MAL");
            if (!pickTail || !pickBody || !pickComp) ok = false;
            // seleccionar la punta compartida = tail del padre + head del hijo (soldada)
            Bone2DSelClear(m);
            Bone2DSelTip(m, 1, 1, true);
            bool selComp = m->Arm2DBones()[1].selHead && m->Arm2DBones()[0].selTail &&
                           !m->Arm2DBones()[0].selHead && !m->Arm2DBones()[1].selTail;
            // moverla mueve LAS DOS puntas (siguen soldadas); las otras dos no se tocan
            uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;
            float mu0 = ((float)(uv->lastMx - uv->x) - cxp) / sp + 0.5f;
            float mv0 = ((float)(uv->lastMy - uv->y) - cyp) / sp + 0.5f;
            m->Arm2DActiveBone() = 1;
            uv->Bone2DXformStart(m, 1);
            uv->Bone2DXformDelta(m, mu0 + 0.1f, mv0 + 0.05f);
            uv->Bone2DXformConfirm(m);
            bool weld = fabsf(m->Arm2DBones()[0].tailU - 0.6f) < 1e-5f && fabsf(m->Arm2DBones()[0].tailV - 0.3f) < 1e-5f &&
                        fabsf(m->Arm2DBones()[1].headU - 0.6f) < 1e-5f && fabsf(m->Arm2DBones()[1].headV - 0.3f) < 1e-5f &&
                        fabsf(m->Arm2DBones()[0].headU - 0.5f) < 1e-6f && fabsf(m->Arm2DBones()[1].tailV - 0.0f) < 1e-6f;
            UndoUndo();
            bool weldUndo = fabsf(m->Arm2DBones()[0].tailU - 0.5f) < 1e-6f && fabsf(m->Arm2DBones()[1].headV - 0.25f) < 1e-6f;
            printf("      [uvarm2d] punta compartida: sel(tail0+head1)=%s mover-junta=%s undo=%s\n",
                   selComp?"OK":"MAL", weld?"OK":"MAL", weldUndo?"OK":"MAL");
            if (!selComp || !weld || !weldUndo) ok = false;
            // --- BLOQUEO DE EJE (X/Y) + ENTRADA NUMERICA en el MOVER de huesos 2D. El hook
            //     compartido XformToggleAxis ahora atiende TAMBIEN el transform de huesos: con un
            //     eje bloqueado el delta queda EXACTO en ese eje y CERO en el otro (mouse y
            //     numerico). Los botones X/Y de la toolbar aparecen en G y S, no en R.
            {
                Bone2DSelClear(m);
                Bone2DSelTip(m, 1, 2, true);           // solo el TAIL del hijo (0.5, 0.0)
                m->Arm2DActiveBone() = 1;
                uv->Bone2DXformStart(m, 1);              // G (mover)
                // toolbar: en MOVER se ven los botones de eje
                uv->ToolbarSync();
                Button* bx = BarRoleBtn(uv->ToolButtons, TBR_AxisX);
                Button* by = BarRoleBtn(uv->ToolButtons, TBR_AxisY);
                bool axesInG = (bx && bx->visible && by && by->visible);
                uv->XformToggleAxis(1);                  // X: bloquea horizontal
                uv->XformNumValue(0.25f);                // valor EXACTO tipeado
                bool lockX = (fabsf(m->Arm2DBones()[1].tailU - 0.75f) < 1e-6f &&
                              fabsf(m->Arm2DBones()[1].tailV - 0.00f) < 1e-6f &&
                              fabsf(m->Arm2DBones()[1].headU - 0.50f) < 1e-6f); // el head no se mueve
                uv->XformToggleAxis(2);                   // Y (el toggle libera X y bloquea Y)
                uv->XformNumValue(0.25f);
                bool lockY = (fabsf(m->Arm2DBones()[1].tailU - 0.50f) < 1e-6f &&
                              fabsf(m->Arm2DBones()[1].tailV - 0.25f) < 1e-6f);
                // el MOUSE con el eje bloqueado: delta diagonal -> solo entra la componente V
                uv->Bone2DXformDelta(m, mu0 + 0.10f, mv0 + 0.05f);
                bool lockMouse = (fabsf(m->Arm2DBones()[1].tailU - 0.50f) < 1e-6f &&
                                  fabsf(m->Arm2DBones()[1].tailV - 0.05f) < 1e-6f);
                uv->Bone2DXformCancel(m);
                bool cancelOk = (fabsf(m->Arm2DBones()[1].tailU - 0.50f) < 1e-6f &&
                                 fabsf(m->Arm2DBones()[1].tailV - 0.00f) < 1e-6f);
                // en ROTAR no hay eje en 2D -> los botones X/Y quedan OCULTOS
                uv->Bone2DXformStart(m, 2);
                uv->ToolbarSync();
                bool noAxesInR = (bx && !bx->visible && by && !by->visible);
                uv->Bone2DXformCancel(m);
                printf("      [uvarm2d] eje+numerico en huesos: X exacto(0.25,0)=%s Y exacto(0,0.25)=%s mouse con lock=%s cancel=%s | toolbar X/Y en G=%s ocultos en R=%s\n",
                       lockX?"OK":"MAL", lockY?"OK":"MAL", lockMouse?"OK":"MAL", cancelOk?"OK":"MAL",
                       axesInG?"OK":"MAL", noAxesInR?"OK":"MAL");
                if (!lockX || !lockY || !lockMouse || !cancelOk || !axesInG || !noAxesInR) ok = false;
                Bone2DSelClear(m);
            }
            // --- Alt+P (menu de 2 opciones): Disconnect Bone deja el padre con la soldadura
            // APAGADA (gap posible + linea punteada); Clear Parent = padre -1. Undo x2 restaura.
            Bone2DSelClear(m); Bone2DSelBone(m, 1, true); m->Arm2DActiveBone() = 1;
            LayoutMenuBoneAltP2D(m, 10, 10);
            bool menu2 = (OpenMenu == LayoutSubmenuBoneAltP() && OpenMenu->items.size() == 2);
            LayoutSubmenuBoneAltP()->Run(0);   // Disconnect Bone
            bool disc = (m->Arm2DBones()[1].parent == 0 && !m->Arm2DBones()[1].connected &&
                         !Bone2DIsConnected(m, 1));
            Bone2DSelClear(m);
            Bone2DSelTip(m, 1, 1, true);          // sin soldadura: SOLO el head del hijo
            bool noSold = m->Arm2DBones()[1].selHead && !m->Arm2DBones()[0].selTail;
            Bone2DSelClear(m); Bone2DSelBone(m, 1, true); m->Arm2DActiveBone() = 1;
            LayoutSubmenuBoneAltP()->Run(1);   // Clear Parent
            bool free = (m->Arm2DBones()[1].parent == -1);
            UndoUndo(); UndoUndo();
            bool altUndo = (m->Arm2DBones()[1].parent == 0 && m->Arm2DBones()[1].connected &&
                            Bone2DIsConnected(m, 1));
            if (OpenMenu) OpenMenu->Close();
            printf("      [uvarm2d] Alt+P: menu 2 items=%s disconnect(padre+gap)=%s sin soldadura=%s clear(-1)=%s undo x2=%s\n",
                   menu2?"OK":"MAL", disc?"OK":"MAL", noSold?"OK":"MAL", free?"OK":"MAL", altUndo?"OK":"MAL");
            if (!menu2 || !disc || !noSold || !free || !altUndo) ok = false;
            // --- Ctrl+P: los seleccionados se emparentan al ACTIVO (keep offset); ciclo rechazado
            int bR = uv->Bone2DAdd(m);          // raiz nueva (idx 2)
            std::string nameR = m->Arm2DBones()[bR].name; // su nombre real (los sufijos .NNN reusan huecos)
            Bone2DSelClear(m); Bone2DSelBone(m, bR, true); m->Arm2DActiveBone() = 1;
            bool ctrlP = Bone2DParentSelectionToActive(m) &&
                         m->Arm2DBones()[bR].parent == 1 && !m->Arm2DBones()[bR].connected;
            Bone2DSelClear(m); Bone2DSelBone(m, 0, true); m->Arm2DActiveBone() = 1; // 1 desciende de 0
            bool cycle = !Bone2DParentSelectionToActive(m) && m->Arm2DBones()[0].parent == -1;
            UndoUndo();                          // deshace el emparentado
            bool ctrlUndo = (m->Arm2DBones()[bR].parent == -1);
            printf("      [uvarm2d] Ctrl+P: sel->activo=%s ciclo rechazado=%s undo=%s\n",
                   ctrlP?"OK":"MAL", cycle?"OK":"MAL", ctrlUndo?"OK":"MAL");
            if (!ctrlP || !cycle || !ctrlUndo) ok = false;
            // --- Ctrl+P = MENU de 2 opciones (Keep Offset / Connected), mismo patron que Alt+P.
            //     Keep Offset deja la posicion INTACTA; Connected MUEVE el hueso para que su head
            //     caiga EXACTO en el tail del padre (conectado=true) conservando su largo.
            {
                float h0u = m->Arm2DBones()[bR].headU, h0v = m->Arm2DBones()[bR].headV;
                float t0u = m->Arm2DBones()[bR].tailU, t0v = m->Arm2DBones()[bR].tailV;
                Bone2DSelClear(m); Bone2DSelBone(m, bR, true); m->Arm2DActiveBone() = 1;
                LayoutMenuBoneCtrlP2D(m, 10, 10);
                bool menuCP = (OpenMenu == LayoutSubmenuBoneCtrlP() && OpenMenu->items.size() == 2);
                LayoutSubmenuBoneCtrlP()->Run(0);   // Keep Offset
                bool keep = (m->Arm2DBones()[bR].parent == 1 && !m->Arm2DBones()[bR].connected &&
                             m->Arm2DBones()[bR].headU == h0u && m->Arm2DBones()[bR].headV == h0v &&
                             m->Arm2DBones()[bR].tailU == t0u && m->Arm2DBones()[bR].tailV == t0v);
                float lu = m->Arm2DBones()[bR].tailU - m->Arm2DBones()[bR].headU;
                float lv = m->Arm2DBones()[bR].tailV - m->Arm2DBones()[bR].headV;
                Bone2DSelClear(m); Bone2DSelBone(m, bR, true); m->Arm2DActiveBone() = 1;
                LayoutSubmenuBoneCtrlP()->Run(1);   // Connected
                bool conn = (m->Arm2DBones()[bR].parent == 1 && m->Arm2DBones()[bR].connected &&
                             Bone2DIsConnected(m, bR) &&
                             m->Arm2DBones()[bR].headU == m->Arm2DBones()[1].tailU &&
                             m->Arm2DBones()[bR].headV == m->Arm2DBones()[1].tailV &&
                             fabsf((m->Arm2DBones()[bR].tailU - m->Arm2DBones()[bR].headU) - lu) < 1e-6f &&
                             fabsf((m->Arm2DBones()[bR].tailV - m->Arm2DBones()[bR].headV) - lv) < 1e-6f);
                UndoUndo(); UndoUndo();          // deshace Connected y Keep Offset
                bool cpU2 = (m->Arm2DBones()[bR].parent == -1 &&
                             m->Arm2DBones()[bR].headU == h0u && m->Arm2DBones()[bR].headV == h0v);
                if (OpenMenu) OpenMenu->Close();
                printf("      [uvarm2d] Ctrl+P menu 2 items=%s | Keep Offset (posicion intacta)=%s | Connected (head==tail del padre)=%s | undo x2=%s\n",
                       menuCP?"OK":"MAL", keep?"OK":"MAL", conn?"OK":"MAL", cpU2?"OK":"MAL");
                if (!menuCP || !keep || !conn || !cpU2) ok = false;
            }
            // --- checkbox "Connected" del panel: MISMO flag/camino (Bone2DSetConnected). Tildar
            //     pega el head al tail del padre y activa la SOLDADURA al mover; destildar la corta.
            {
                float hv0 = m->Arm2DBones()[1].headV;
                // DESTILDAR: mover el tail del PADRE ya NO arrastra el head del hijo
                bool off = Bone2DSetConnected(m, 1, false) && !Bone2DIsConnected(m, 1);
                Bone2DSelClear(m); Bone2DSelTip(m, 0, 2, true);
                Bone2DMoveSelection(m, 0.0f, 0.10f);
                bool noWeld = (fabsf(m->Arm2DBones()[1].headV - hv0) < 1e-6f);
                // TILDAR: pega el head al tail del padre (el hueso se MUEVE) y vuelve la soldadura
                bool on = Bone2DSetConnected(m, 1, true) && Bone2DIsConnected(m, 1) &&
                          m->Arm2DBones()[1].headU == m->Arm2DBones()[0].tailU &&
                          m->Arm2DBones()[1].headV == m->Arm2DBones()[0].tailV;
                float hv1 = m->Arm2DBones()[1].headV;
                Bone2DSelClear(m); Bone2DSelTip(m, 0, 2, true);
                Bone2DMoveSelection(m, 0.0f, 0.10f);
                bool withWeld = (fabsf(m->Arm2DBones()[1].headV - (hv1 + 0.10f)) < 1e-6f);
                UndoUndo(); UndoUndo(); UndoUndo(); UndoUndo();
                bool chkUndo = (Bone2DIsConnected(m, 1) && fabsf(m->Arm2DBones()[1].headV - hv0) < 1e-6f);
                printf("      [uvarm2d] checkbox Connected: destildar corta la soldadura=%s | tildar pega head al tail del padre=%s | soldadura de vuelta=%s | undo x4=%s\n",
                       (off && noWeld)?"OK":"MAL", on?"OK":"MAL", withWeld?"OK":"MAL", chkUndo?"OK":"MAL");
                if (!off || !noWeld || !on || !withWeld || !chkUndo) ok = false;
                Bone2DSelClear(m);
            }
            // --- A / Alt+A en modo huesos: todos los huesos seleccionados (con sus 2 puntas) / ninguno
            {
                Bone2DSelClear(m);
                uv->Bone2DSelectAll(m, true);
                int nSel = 0, nTips = 0;
                for (size_t i2 = 0; i2 < m->Arm2DBones().size(); i2++) {
                    if (m->Arm2DBones()[i2].select) nSel++;
                    if (m->Arm2DBones()[i2].selHead && m->Arm2DBones()[i2].selTail) nTips++;
                }
                bool all = (nSel == (int)m->Arm2DBones().size() &&
                              nTips == (int)m->Arm2DBones().size() && m->Arm2DActiveBone() >= 0);
                uv->Bone2DSelectAll(m, false);
                int nSel2 = 0;
                for (size_t i2 = 0; i2 < m->Arm2DBones().size(); i2++)
                    if (m->Arm2DBones()[i2].select || m->Arm2DBones()[i2].selHead || m->Arm2DBones()[i2].selTail) nSel2++;
                bool none = (nSel2 == 0 && m->Arm2DActiveBone() == -1);
                // y en EDICION de UVs (fuera de sync) A/Alt+A escriben uvSelVert entero
                int modePrev = uv->uvMode; bool syncPrev = uv->syncSelection;
                uv->uvMode = UVModeEdit; uv->syncSelection = false;
                uv->SelectAllUV(m, true);
                int nUV = 0;
                for (int i2 = 0; i2 < m->vertexSize; i2++) if (m->uvSelVert[i2]) nUV++;
                uv->SelectAllUV(m, false);
                int nUV2 = 0;
                for (int i2 = 0; i2 < m->vertexSize; i2++) if (m->uvSelVert[i2]) nUV2++;
                uv->uvMode = modePrev; uv->syncSelection = syncPrev;
                m->uvSelVert.clear();                    // estado original (el resto del test no la usa)
                bool uvOk = (nUV == m->vertexSize && nUV2 == 0);
                printf("      [uvarm2d] A / Alt+A: huesos sel=%d de %d %s | Alt+A deja %d %s | UVs sel=%d de %d, Alt+A deja %d %s\n",
                       nSel, (int)m->Arm2DBones().size(), all?"OK":"MAL", nSel2, none?"OK":"MAL",
                       nUV, m->vertexSize, nUV2, uvOk?"OK":"MAL");
                if (!all || !none || !uvOk) ok = false;
            }
            // --- re-parentar a un indice MAYOR reordena topologico (padre < hijo se conserva)
            bool rep = Bone2DReparent(m, 0, bR);   // "Bone" pasa a ser hijo de la raiz nueva
            int iRoot = -1, iBone = -1;
            for (size_t i2 = 0; i2 < m->Arm2DBones().size(); i2++) {
                if (m->Arm2DBones()[i2].name == "Bone")    iBone = (int)i2;
                if (m->Arm2DBones()[i2].name == nameR)   iRoot = (int)i2;
            }
            bool order = rep && iRoot >= 0 && iBone > iRoot && m->Arm2DBones()[iBone].parent == iRoot;
            for (size_t i2 = 0; i2 < m->Arm2DBones().size() && order; i2++)
                if (m->Arm2DBones()[i2].parent >= (int)i2 && m->Arm2DBones()[i2].parent != -1) order = false;
            UndoUndo();                          // deshace el re-parent (orden original)
            bool repUndo = (m->Arm2DBones()[0].name == "Bone" && m->Arm2DBones()[0].parent == -1);
            printf("      [uvarm2d] re-parent con reorden topologico: %s | undo=%s\n",
                   order?"OK":"MAL", repUndo?"OK":"MAL");
            if (!order || !repUndo) ok = false;
            // limpieza: borrar la raiz agregada (quedan los 2 huesos de siempre)
            Bone2DSelClear(m); Bone2DSelBone(m, bR, true); m->Arm2DActiveBone() = bR;
            uv->Bone2DDelete(m);
            bool clean = ((int)m->Arm2DBones().size() == 2 && m->Arm2DBones()[1].parent == 0);
            if (!clean) { printf("      [uvarm2d] MAL: la limpieza dejo %d huesos\n", (int)m->Arm2DBones().size()); ok = false; }
            // --- RENAME (tarjeta Armature 2D): renombra hueso + UV group homonimo juntos
            bool row = Bone2DRename(m, 0, "Root2D");
            bool rowVg = false;
            for (size_t g2 = 0; g2 < m->uvGroups.size(); g2++)
                if (m->uvGroups[g2]->name == "Root2D") rowVg = true;
            bool rowOk = row && m->Arm2DBones()[0].name == "Root2D" && rowVg;
            Bone2DRename(m, 0, "Bone");           // vuelve (el resto del test espera 'Bone')
            printf("      [uvarm2d] rename hueso 2D + UV group juntos: %s\n", rowOk?"OK":"MAL");
            if (!rowOk) ok = false;
            // --- barra: el menu ARMATURE aparece SOLO en Edit Bones y abre con 5 items
            uv->uvMode = UVModeBones; uv->SyncBar();
            Button* bArm = BarRoleBtn(uv->BarButtons, BRUV_Armature);
            bool armVis = bArm && bArm->visible;
            uv->uvMode = UVModeEdit; uv->SyncBar();
            bool armHidden = bArm && !bArm->visible;
            uv->uvMode = UVModeBones; uv->SyncBar();
            uv->UpdateBar();
            bool armOpens = false; int armItems = -1;
            if (bArm && LayoutClickBarUV(uv, bArm->sx + bArm->width/2, bArm->sy + bArm->height/2)) {
                armOpens = (OpenMenu != NULL);
                armItems = OpenMenu ? (int)OpenMenu->items.size() : -1;
                if (OpenMenu) OpenMenu->Close();
            }
            printf("      [uvarm2d] menu Armature: visible en huesos=%s oculto en edicion=%s abre con %d items (esperado 5) %s\n",
                   armVis?"OK":"MAL", armHidden?"OK":"MAL", armItems, (armOpens && armItems == 5)?"OK":"MAL");
            if (!armVis || !armHidden || !armOpens || armItems != 5) ok = false;
            // --- TAB EN EL UV EDITOR, por el CAMINO REAL: la tecla va al viewport ACTIVO (foco por
            //     hover) con LayoutKeyViewport, igual que en controls.cpp, y el toggle vive en
            //     UVEditor::event_key_down. Ademas se comprueba el predicado UVEditorTakeTab, que es
            //     lo que hace que el Tab GLOBAL no se dispare.
            //     CICLO ESPERADO (con el MODO OBJETO, ver UVEditor.h):
            //       Object(geometria) <-> Edicion de UVs | Object(armature) <-> Edit Bones
            //       Pose <-> Edit Bones | Edicion de UVs --Tab--> Objeto
            //     NUNCA toca el InteractionMode global (el modo del UV es propio del viewport).
            {
                ViewportBase* vpPrev = viewPortActive;
                const int imPrev = InteractionMode;
                viewPortActive = uv;
                // 1) desde OBJETO con la GEOMETRIA activa -> edicion de UVs, y vuelve a Objeto
                uv->uvMode = UVModeObject; uv->uvObjArm = false;
                bool take = UVEditorTakeTab(uv);                  // el Tab global NO va a correr
                uv->TabToggleBones();               // Objeto -> Edicion de UVs
                bool aUVs = (uv->uvMode == UVModeEdit);
                uv->TabToggleBones();               // Edicion -> Objeto
                bool returnsObj = (uv->uvMode == UVModeObject);
                // 2) desde OBJETO con el ARMATURE activo -> Edit Bones, y vuelve a Objeto
                uv->uvObjArm = true;
                uv->TabToggleBones();
                bool enters = (uv->uvMode == UVModeBones);
                uv->TabToggleBones();
                bool sale  = (uv->uvMode == UVModeObject);
                // 3) desde POSE: Tab entra a Huesos y el siguiente Tab DEVUELVE a Pose
                uv->uvMode = UVModePose;
                uv->TabToggleBones();
                bool poseToBones = (uv->uvMode == UVModeBones);
                uv->TabToggleBones();
                bool returnsToPose = (uv->uvMode == UVModePose);
                bool im3dIntact    = (InteractionMode == imPrev);    // el Tab del UV no toca el 3D
                // 4) Sin armature, el cambio de modo de huesos deja la edicion de UVs.
                uv->uvMode = UVModeEdit; uv->uvPreviousMode = UVModeEdit;
                std::vector<Armature2D*> guardTab; guardTab.swap(m->armatures2d);
                int actTab = m->armature2dActive; m->armature2dActive = -1;
                uv->TabToggleBones();
                bool noArm = uv->uvMode == UVModeEdit;
                m->armatures2d.swap(guardTab); m->armature2dActive = actTab;
                // y en cualquier otro viewport el predicado tampoco lo reclama
                Outliner* olTab = new Outliner();
                bool otherVp = !UVEditorTakeTab(olTab);
                delete olTab;
                viewPortActive = vpPrev;
                uv->uvMode = UVModeBones; uv->uvObjArm = true;
                printf("      [uvarm2d] Tab en el UV: lo reclama=%s objeto->UVs=%s UVs->objeto=%s | objeto(armature)->huesos=%s huesos->objeto=%s | pose->huesos=%s vuelve a pose=%s | InteractionMode intacto=%s | sin armature 2D conserva el modo=%s | otro viewport tampoco=%s\n",
                       take?"OK":"MAL", aUVs?"OK":"MAL", returnsObj?"OK":"MAL", enters?"OK":"MAL",
                       sale?"OK":"MAL", poseToBones?"OK":"MAL",
                       returnsToPose?"OK":"MAL", im3dIntact?"OK":"MAL", noArm?"OK":"MAL", otherVp?"OK":"MAL");
                if (!take || !aUVs || !returnsObj || !enters || !sale || !poseToBones || !returnsToPose ||
                    !im3dIntact || !noArm || !otherVp) ok = false;
            }
            // --- PANEL Properties: la tarjeta "Armature 2D" vive en su PROPIA pestania (6), que
            //     aparece SOLO editando/posando huesos 2D. Filas: Name/Parent/Connected/Pos X/Y
            //     siempre (con hueso activo); Rotation + Scale X/Y SOLO en Pose.
            { Properties* pr = new Properties();
              const size_t TAB_ARM2D = 6;
              // hueso activo CONOCIDO: el 1 es hijo del 0 -> tiene Parent y Connected para mirar
              Bone2DSelClear(m); Bone2DSelBone(m, 1, true); m->Arm2DActiveBone() = 1;
              uv->uvMode = UVModeBones;
              pr->activeTab = (int)TAB_ARM2D; pr->Resize(300, 700); // Resize -> UpdateTabs
              bool tabBones  = pr->BarTabs.size() > TAB_ARM2D && pr->BarTabs[TAB_ARM2D]->visible;
              bool cardBones = pr->propBones2D && pr->propBones2D->visible;
              // filas del hueso activo en EDICION de huesos: sin Rotation/Scale (value=NULL las oculta)
              bool rowsBones = pr->propBone2DName && !pr->propBone2DName->hidden &&
                                 pr->propBone2DParent && !pr->propBone2DParent->hidden &&
                                 pr->propBone2DConnected && pr->propBone2DConnected->value != NULL;
              uv->uvMode = UVModePose;    pr->UpdateTabs();
              bool tabPose  = pr->BarTabs.size() > TAB_ARM2D && pr->BarTabs[TAB_ARM2D]->visible;
              bool cardPose = pr->propBones2D && pr->propBones2D->visible;
              uv->uvMode = UVModeEdit; pr->UpdateTabs();
              bool cardHidden = pr->propBones2D && !pr->propBones2D->visible;
              bool tabHidden  = pr->BarTabs.size() > TAB_ARM2D && !pr->BarTabs[TAB_ARM2D]->visible;
              bool fell = (pr->activeTab != (int)TAB_ARM2D); // fallback al salir de huesos
              // entrar a huesos vuelve a poner el panel activo en la pestania del rig 2D
              Properties* propsPrev = PropsActive;
              PropsActive = pr;
              ViewportBase* vpTab = viewPortActive; viewPortActive = uv;
              // desde MODO OBJETO con el armature 2D como objeto activo, el Tab entra a Edit Bones
              // (y de paso lleva el panel a la pestania del rig 2D)
              uv->uvMode = UVModeObject; uv->uvObjArm = true; uv->uvPreviousMode = UVModeObject;
              LayoutKeyViewport(W3dK_TAB, false);  // Tab: Objeto -> Edit Bones + salto de pestania
              viewPortActive = vpTab;
              bool skips = (pr->activeTab == (int)TAB_ARM2D) && pr->propBones2D->visible;
              printf("      [uvarm2d] panel: tab+tarjeta en huesos=%s/%s pose=%s/%s | filas Name/Parent/Connected=%s | fuera de huesos se ocultan=%s/%s y cae de pestania=%s | Tab salta a la pestania=%s\n",
                     tabBones?"OK":"MAL", cardBones?"OK":"MAL", tabPose?"OK":"MAL", cardPose?"OK":"MAL",
                     rowsBones?"OK":"MAL", tabHidden?"OK":"MAL", cardHidden?"OK":"MAL",
                     fell?"OK":"MAL", skips?"OK":"MAL");
              if (!tabBones || !cardBones || !tabPose || !cardPose || !rowsBones ||
                  !tabHidden || !cardHidden || !fell || !skips) ok = false;
              // Pos X siempre (con hueso activo); Rotation SOLO posando (value = NULL oculta la fila)
              bool posAlways = pr->propBone2DPosX && pr->propBone2DPosX->value != NULL;
              bool rotHidden = pr->propBone2DRot  && pr->propBone2DRot->value == NULL; // en Huesos
              uv->uvMode = UVModePose; pr->UpdateTabs();
              bool rotVisible = pr->propBone2DRot && pr->propBone2DRot->value != NULL;
              bool posPose    = pr->propBone2DPosX && pr->propBone2DPosX->value != NULL;
              uv->uvMode = UVModeBones; pr->UpdateTabs();
              printf("      [uvarm2d] panel: fila Pos X en huesos=%s y en pose=%s | fila Rotation oculta en huesos=%s visible en pose=%s\n",
                     posAlways?"OK":"MAL", posPose?"OK":"MAL", rotHidden?"OK":"MAL", rotVisible?"OK":"MAL");
              if (!posAlways || !posPose || !rotHidden || !rotVisible) ok = false;
              PropsActive = propsPrev;
              delete pr; }
            // --- OUTLINER: el armature 2D se muestra con UNA SOLA fila VIRTUAL colgando de la malla
            //     (en azul). No es un Object: no se selecciona, no acepta drops y NO se despliega
            //     (ya no hay renglones por hueso ni flechita: los huesos van en el panel).
            {
                Outliner* ol = new Outliner();
                ol->x = 0; ol->y = 0; ol->Resize(320, 600);
                m->expanded = true;
                int mx0 = 0, my0 = 0; ol->ComputeRow((Object*)m, &mx0, &my0);  // con armature 2D
                std::vector<Armature2D*> guard; guard.swap(m->armatures2d);
                int actOl = m->armature2dActive; m->armature2dActive = -1;
                int mx1 = 0, my1 = 0; ol->ComputeRow((Object*)m, &mx1, &my1);  // sin armatures 2D
                m->armatures2d.swap(guard); m->armature2dActive = actOl;
                // UNA fila por ARMATURE 2D (no por hueso): con 1 armature es exactamente 1 renglon
                bool rowExtra = ((my1 - my0) == RowHeightGS * (int)m->armatures2d.size());
                const int fy = ol->y + borderGS + ol->PosY + ol->BarTopOffset();
                Object* actPrev = ActiveObj;
                int bonePrev = m->Arm2DActiveBone();
                // click en el TEXTO de la fila virtual: no cambia nada (no es seleccionable)
                ol->ClickSelect(ol->x + marginGS + 4*(IconSizeGS + gapGS), fy + 1*RowHeightGS + 1);
                bool notSelects = (ActiveObj == actPrev && ol->dragObject == NULL &&
                                     m->Arm2DActiveBone() == bonePrev);
                // click donde ANTES estaba la flechita: ya no despliega nada (misma cantidad de filas)
                ol->ClickSelect(ol->x + marginGS + 1*(IconSizeGS + gapGS) + IconSizeGS/2,
                                     fy + 1*RowHeightGS + 1);
                int mx2 = 0, my2 = 0; ol->ComputeRow((Object*)m, &mx2, &my2);
                bool notExpands = (my2 == my0);
                // la fila de ABAJO de la virtual NO es un hueso: con la malla sin hijos, ahi no hay nada
                ol->ClickSelect(ol->x + marginGS + 4*(IconSizeGS + gapGS), fy + 2*RowHeightGS + 1);
                bool noBones   = (m->Arm2DActiveBone() == bonePrev && ActiveObj == actPrev);
                ol->dragObject = (Object*)m; ol->dragging = true;
                Object* parentPrev = m->Parent;
                ol->ReleaseDrag(ol->x + marginGS + 4*(IconSizeGS + gapGS), fy + 1*RowHeightGS + 1);
                bool noDrop = (m->Parent == parentPrev);
                printf("      [uvarm2d] outliner: 1 fila virtual por armature 2D (%d huesos en 1 armature)=%s | no seleccionable=%s | ya no despliega=%s | sin renglones por hueso=%s | no acepta drop=%s\n",
                       (int)m->Arm2DBones().size(), rowExtra?"OK":"MAL", notSelects?"OK":"MAL",
                       notExpands?"OK":"MAL", noBones?"OK":"MAL", noDrop?"OK":"MAL");
                if (!rowExtra || !notSelects || !notExpands || !noBones || !noDrop) ok = false;
                delete ol;
            }
            // --- VARIOS ARMATURES 2D en la MISMA malla (Mesh::armatures2d). Se ejercita lo que
            //     NINGUN otro test toca: el ALTA de un segundo rig (independiente en huesos, clips
            //     y activos), el CLICK del MODO OBJETO eligiendo el rig bajo el cursor (o la
            //     geometria), el Tab entrando al rig ACTIVO, la tarjeta del panel operable EN MODO
            //     OBJETO (que es el default) y el UNDO del alta/baja del armature entero.
            //     El segundo rig queda VIVO (sin pesos: su UV group esta vacio, no deforma nada) y
            //     asi el round-trip del final del test guarda y reabre DOS armatures.
            {
                Armature2D* arm0 = m->armatures2d[0];
                const size_t bones0 = arm0->bones.size();           // 2 (Bone + Bone.001)
                const int nArmPrev = (int)m->armatures2d.size();    // 1
                int iNew = uv->Armature2DNew(m);                    // OTRO rig, activo, con 1 hueso
                Armature2D* arm1 = (iNew >= 0 && iNew < (int)m->armatures2d.size()) ? m->armatures2d[iNew] : NULL;
                if (arm1 && arm1->bones.size() == 1) {              // lejos del rig 0 (pick sin ambiguedad)
                    arm1->bones[0].headU = 0.15f; arm1->bones[0].headV = 0.85f;
                    arm1->bones[0].tailU = 0.15f; arm1->bones[0].tailV = 0.65f;
                }
                bool altaOk = (iNew == 1 && (int)m->armatures2d.size() == nArmPrev + 1 &&
                               m->armature2dActive == 1 && arm1 != NULL && arm1 != arm0 &&
                               arm1->name != arm0->name &&              // nombre UNICO en la malla
                               arm1->bones.size() == 1 && arm0->bones.size() == bones0 &&
                               arm1->bones[0].name != arm0->bones[0].name && // huesos unicos entre rigs
                               arm1->activeBone == 0 && arm0->activeBone != arm1->activeBone &&
                               arm1->anims.empty());                        // clips PROPIOS (vacios)
                // los accesores al ACTIVO ven los huesos del rig 1, no los del 0
                bool activeOk = (m->Arm2DBones().size() == 1 && m->Arm2DAnims().empty() &&
                                 m->Arm2DActiveAnim() == -1);
                printf("      [uvarm2d] multi: alta del 2do armature (huesos/clips/activos propios)=%s | los accesores miran al ACTIVO=%s\n",
                       altaOk?"OK":"MAL", activeOk?"OK":"MAL");
                if (!altaOk || !activeOk) ok = false;
                // --- CLICK en MODO OBJETO: elige el rig bajo el cursor (y lo deja ACTIVO) o la geometria
                const int modePrevMulti = uv->uvMode;
                uv->uvMode = UVModeObject;
                float a0u = (arm0->bones[0].headU + arm0->bones[0].tailU) * 0.5f;
                float a0v = (arm0->bones[0].headV + arm0->bones[0].tailV) * 0.5f;
                int pick0 = uv->PickObjectUV(m, UV2PX(a0u), UV2PY(a0v));
                bool pickA = (pick0 == 0 && m->armature2dActive == 0 && uv->uvObjArm && m->Arm2DActiveBone() == 0);
                int pick1 = uv->PickObjectUV(m, UV2PX(0.15f), UV2PY(0.75f));
                bool pickB = (pick1 == 1 && m->armature2dActive == 1 && uv->uvObjArm && m->Arm2DActiveBone() == 0);
                int pickG = uv->PickObjectUV(m, UV2PX(0.92f), UV2PY(0.06f));  // lejos de los dos rigs
                bool pickGeo = (pickG == -1 && !uv->uvObjArm && m->armature2dActive == 1); // no cambia el rig activo
                printf("      [uvarm2d] multi: click en modo objeto -> rig 0=%s rig 1=%s | fuera de todo queda la GEOMETRIA=%s\n",
                       pickA?"OK":"MAL", pickB?"OK":"MAL", pickGeo?"OK":"MAL");
                if (!pickA || !pickB || !pickGeo) ok = false;
                // --- TAB entra a editar el rig ACTIVO (el que se acaba de clickear), no el 0
                uv->PickObjectUV(m, UV2PX(0.15f), UV2PY(0.75f));   // rig 1 activo + objeto activo
                { ViewportBase* vpM = viewPortActive; viewPortActive = uv;
                  uv->uvPreviousMode = UVModeObject;
                  LayoutKeyViewport(W3dK_TAB, false);
                  bool tabToActive = (uv->uvMode == UVModeBones && m->armature2dActive == 1 &&
                                      m->Arm2DBones().size() == 1);
                  LayoutKeyViewport(W3dK_TAB, false);
                  bool tabReturns = (uv->uvMode == UVModeObject);
                  viewPortActive  = vpM;
                  printf("      [uvarm2d] multi: Tab entra al rig ACTIVO=%s y vuelve a objeto=%s\n",
                         tabToActive?"OK":"MAL", tabReturns?"OK":"MAL");
                  if (!tabToActive || !tabReturns) ok = false; }
                // --- OUTLINER: DOS filas virtuales (una por armature), sin desplegar huesos
                { Outliner* ol2 = new Outliner(); ol2->x = 0; ol2->y = 0; ol2->Resize(320, 600);
                  m->expanded = true;
                  int ax = 0, ay = 0; ol2->ComputeRow((Object*)m, &ax, &ay);
                  std::vector<Armature2D*> g2; g2.swap(m->armatures2d);
                  int ac = m->armature2dActive; m->armature2dActive = -1;
                  int bx = 0, by = 0; ol2->ComputeRow((Object*)m, &bx, &by);
                  m->armatures2d.swap(g2); m->armature2dActive = ac;
                  bool twoRows = ((by - ay) == RowHeightGS * 2);
                  printf("      [uvarm2d] multi: outliner con 2 filas virtuales (una por armature)=%s\n", twoRows?"OK":"MAL");
                  if (!twoRows) ok = false;
                  delete ol2; }
                // --- PANEL en MODO OBJETO: la tarjeta y la LISTA de armatures se ven (es el modo
                //     donde se elige entre rigs); las filas de HUESO no (ahi no se edita ninguno).
                { Properties* pr = new Properties();
                  Properties* prPrev = PropsActive; PropsActive = pr;
                  uv->uvMode = UVModeObject;
                  pr->activeTab = 6; pr->Resize(300, 700);   // Resize -> UpdateTabs
                  bool tabObj  = pr->BarTabs.size() > 6 && pr->BarTabs[6]->visible;
                  bool cardObj = pr->propBones2D && pr->propBones2D->visible;
                  bool listObj = pr->propListArm2Ds && pr->propListArm2Ds->mesh == m &&
                                  pr->propListArm2Ds->ListCount() == 2;
                  bool noBone = pr->propListBones2D && pr->propListBones2D->mesh == NULL &&
                                  pr->propBone2DParent && pr->propBone2DParent->hidden &&
                                  pr->propBone2DPosX && pr->propBone2DPosX->value == NULL;
                  // la lista elige el ACTIVO (lo mismo que hace el click en la fila)
                  pr->propListArm2Ds->ListSelect(0);
                  bool picksActive = (m->armature2dActive == 0);
                  pr->propListArm2Ds->ListSelect(1);
                  bool picksActive2 = (m->armature2dActive == 1);
                  printf("      [uvarm2d] multi: panel en MODO OBJETO tab=%s tarjeta=%s lista con 2 rigs=%s | sin filas de hueso=%s | la lista cambia el activo=%s\n",
                         tabObj?"OK":"MAL", cardObj?"OK":"MAL", listObj?"OK":"MAL", noBone?"OK":"MAL",
                         (picksActive && picksActive2)?"OK":"MAL");
                  if (!tabObj || !cardObj || !listObj || !noBone || !picksActive || !picksActive2) ok = false;
                  PropsActive = prPrev;
                  delete pr; }
                // --- UNDO del ALTA / BAJA del armature entero (lo unico que podia PERDER trabajo:
                //     antes el Delete del panel era irreversible). El undo devuelve el MISMO
                //     puntero, asi los pasos de undo de los huesos de ese rig siguen aplicando.
                m->armature2dActive = 1;
                Armature2D* ptrPrev = m->armatures2d[1];
                const std::string namePrev = ptrPrev->name;
                const size_t bonesPrev = ptrPrev->bones.size();
                bool ofOk = UndoArm2DDelete(m, 1) && (int)m->armatures2d.size() == 1 &&
                             m->armature2dActive == 0;
                UndoUndo();                       // Ctrl+Z: vuelve ENTERO y en su lugar
                bool undoOfOk = ((int)m->armatures2d.size() == 2 && m->armatures2d[1] == ptrPrev &&
                                  m->armatures2d[1]->name == namePrev &&
                                  m->armatures2d[1]->bones.size() == bonesPrev &&
                                  m->armature2dActive == 1);
                UndoRedo();                        // Ctrl+Y: se va de nuevo
                bool redoOfOk = ((int)m->armatures2d.size() == 1);
                UndoUndo();                       // y vuelve (el rig se queda para el round-trip)
                bool returnsOk = ((int)m->armatures2d.size() == 2 && m->armatures2d[1] == ptrPrev);
                printf("      [uvarm2d] multi: borrar armature=%s undo lo devuelve (mismo puntero)=%s redo=%s vuelve=%s\n",
                       ofOk?"OK":"MAL", undoOfOk?"OK":"MAL", redoOfOk?"OK":"MAL", returnsOk?"OK":"MAL");
                if (!ofOk || !undoOfOk || !redoOfOk || !returnsOk) ok = false;
                // el ALTA tambien es reversible: Armature2DNew deja 2 pasos (el hueso y el alta)
                int nPrevAlta = (int)m->armatures2d.size();
                uv->Armature2DNew(m);
                bool alta3 = ((int)m->armatures2d.size() == nPrevAlta + 1);
                UndoUndo(); UndoUndo();       // el hueso y despues el armature
                bool undoAlta = ((int)m->armatures2d.size() == nPrevAlta && m->armature2dActive < nPrevAlta);
                printf("      [uvarm2d] multi: undo del ALTA (hueso + armature)=%s\n",
                       (alta3 && undoAlta)?"OK":"MAL");
                if (!alta3 || !undoAlta) ok = false;
                // vuelve al estado que espera el resto del test: rig 0 activo, editando huesos
                m->armature2dActive = 0;
                uv->uvMode = (modePrevMulti == UVModeObject) ? UVModeBones : modePrevMulti;
                uv->uvObjArm = true;
            }
            Bone2DSelClear(m);
            m->Arm2DActiveBone() = 1;
            #undef UV2PX
            #undef UV2PY
        }

        // 4) PESOS SINTETICOS por CORNER en los UV GROUPS de los huesos (binding 2D POR NOMBRE:
        //    hueso <-> UV group): render-vert iA peso 1 en 'Bone', iB peso 0.5 en 'Bone',
        //    iC peso 1 en 'Bone.001' (el hijo), iD sin peso.
        WeightPaintEnsureMap(m);
        int gB = -1, gC = -1;
        for (size_t g = 0; g < m->uvGroups.size(); g++) {
            if (m->uvGroups[g]->name == m->Arm2DBones()[0].name) gB = (int)g;
            if (m->uvGroups[g]->name == m->Arm2DBones()[1].name) gC = (int)g;
        }
        if (gB < 0 || gC < 0) { err = "uvarm2d: faltan los UV groups de los huesos"; delete uv; return false; }
        int iA = 0, iB = 1, iC = 2, iD = 3;
        if (m->vertexSize < 4) { err = "uvarm2d: el cubo no dio render-verts suficientes"; delete uv; return false; }
        WeightUVAssign(m, gB, iA, 1.0f);
        WeightUVAssign(m, gB, iB, 0.5f);
        WeightUVAssign(m, gC, iC, 1.0f);
        // rest CONOCIDO en los verts de prueba (el resto del cubo conserva su UV)
        m->uv[iA*2] = 0.3f;  m->uv[iA*2+1] = 0.4f;
        m->uv[iB*2] = 0.8f;  m->uv[iB*2+1] = 0.8f;
        m->uv[iC*2] = 0.2f;  m->uv[iC*2+1] = 0.7f;
        float uD0 = m->uv[iD*2], vD0 = m->uv[iD*2+1];
        // el hueso 0 en el centro (head 0.5,0.5) para cuentas redondas
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.25f;
        m->Arm2DBones()[1].headU = 0.5f; m->Arm2DBones()[1].headV = 0.25f;
        m->Arm2DBones()[1].tailU = 0.5f; m->Arm2DBones()[1].tailV = 0.0f;
        m->uv2dRest.clear();                 // fuerza recaptura del rest con estos UV

        // 5) POSE 2D: TRASLADAR el padre -> peso 1 sigue exacto, peso 0.5 la mitad, el hijo
        //    (identidad local) HEREDA la traslacion (FK), el no pesado no se mueve
        m->Arm2DBones()[0].poseTU = 0.25f; m->Arm2DBones()[0].poseTV = -0.1f;
        m->Armature2DRestCapture();
        m->Armature2DApply();
        bool afterA = fabsf(m->uv[iA*2] - 0.55f) < 1e-5f && fabsf(m->uv[iA*2+1] - 0.3f)  < 1e-5f;
        bool afterB = fabsf(m->uv[iB*2] - 0.925f) < 1e-5f && fabsf(m->uv[iB*2+1] - 0.75f) < 1e-5f;
        bool afterC = fabsf(m->uv[iC*2] - 0.45f) < 1e-5f && fabsf(m->uv[iC*2+1] - 0.6f)  < 1e-5f;
        bool afterD = fabsf(m->uv[iD*2] - uD0) < 1e-6f && fabsf(m->uv[iD*2+1] - vD0) < 1e-6f;
        printf("      [uvarm2d] pose TRASLADAR: w1=(%.3f,%.3f) esp (0.55,0.30) %s | w0.5=(%.3f,%.3f) esp (0.925,0.75) %s | hijo FK=(%.3f,%.3f) esp (0.45,0.60) %s | sin peso quieto %s\n",
               m->uv[iA*2], m->uv[iA*2+1], afterA?"OK":"MAL",
               m->uv[iB*2], m->uv[iB*2+1], afterB?"OK":"MAL",
               m->uv[iC*2], m->uv[iC*2+1], afterC?"OK":"MAL", afterD?"OK":"MAL");
        if (!afterA || !afterB || !afterC || !afterD) ok = false;

        // 6) ROTAR 90 alrededor del head (0.5,0.5): (0.3,0.4) -> (0.6,0.3) exacto
        m->Arm2DBones()[0].poseTU = 0.0f; m->Arm2DBones()[0].poseTV = 0.0f;
        m->Arm2DBones()[0].poseRot = 90.0f;
        m->Armature2DApply();
        bool rotA = fabsf(m->uv[iA*2] - 0.6f) < 1e-4f && fabsf(m->uv[iA*2+1] - 0.3f) < 1e-4f;
        // 7) ESCALAR X x2 alrededor del head: (0.3,0.4) -> (0.1,0.4)
        m->Arm2DBones()[0].poseRot = 0.0f; m->Arm2DBones()[0].poseSX = 2.0f;
        m->Armature2DApply();
        bool sclA = fabsf(m->uv[iA*2] - 0.1f) < 1e-5f && fabsf(m->uv[iA*2+1] - 0.4f) < 1e-5f;
        // pose identidad -> vuelve el rest EXACTO
        m->Arm2DBones()[0].poseSX = 1.0f;
        m->Armature2DApply();
        bool identA = fabsf(m->uv[iA*2] - 0.3f) < 1e-7f && fabsf(m->uv[iA*2+1] - 0.4f) < 1e-7f;
        printf("      [uvarm2d] pose ROTAR 90=(%.3f,%.3f) esp (0.60,0.30) %s | ESCALAR X=(%.3f,%.3f) esp (0.10,0.40) %s | identidad restaura rest %s\n",
               0.6f, 0.3f, rotA?"OK":"MAL", 0.1f, 0.4f, sclA?"OK":"MAL", identA?"OK":"MAL");
        if (!rotA || !sclA || !identA) ok = false;

        // 8) el TRANSFORM MODAL del editor (start/delta/confirm + cancel restaura)
        uv->uvMode = UVModePose;
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 0);
        m->Arm2DActiveBone() = 0;
        uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;
        uv->Bone2DXformStart(m, 1);
        bool modal = uv->Bone2DXformActive();
        // replica el mapeo mouse->UV (ParamsUV; el cubo no tiene textura -> aspecto 1:1)
        float cxu, cyu, su; uv->ParamsUV(cxu, cyu, su);
        float mu = ((float)(uv->lastMx - uv->x) - cxu) / su + 0.5f;
        float mv = ((float)(uv->lastMy - uv->y) - cyu) / su + 0.5f;
        uv->Bone2DXformDelta(m, mu + 0.2f, mv + 0.1f);
        bool deltaOk = fabsf(m->Arm2DBones()[0].poseTU - 0.2f) < 1e-5f && fabsf(m->Arm2DBones()[0].poseTV - 0.1f) < 1e-5f;
        bool uvStill = fabsf(m->uv[iA*2] - 0.5f) < 1e-5f && fabsf(m->uv[iA*2+1] - 0.5f) < 1e-5f; // (0.3+0.2, 0.4+0.1)
        uv->Bone2DXformCancel(m);
        bool cancelOk = !uv->Bone2DXformActive() && fabsf(m->Arm2DBones()[0].poseTU) < 1e-6f &&
                        fabsf(m->uv[iA*2] - 0.3f) < 1e-6f;
        uv->Bone2DXformStart(m, 1);
        uv->Bone2DXformDelta(m, mu + 0.25f, mv - 0.125f);
        uv->Bone2DXformConfirm(m);
        bool confOk = !uv->Bone2DXformActive() && fabsf(m->Arm2DBones()[0].poseTU - 0.25f) < 1e-6f;
        printf("      [uvarm2d] modal: start=%s delta(pose 0.2,0.1)=%s uv sigue=%s cancel restaura=%s confirm deja (0.25,-0.125)=%s\n",
               modal?"OK":"MAL", deltaOk?"OK":"MAL", uvStill?"OK":"MAL", cancelOk?"OK":"MAL", confOk?"OK":"MAL");
        if (!modal || !deltaOk || !uvStill || !cancelOk || !confOk) ok = false;

        // 9) ROUND-TRIP del .w3d: pose EXACTA en binario (0.25/-0.125/90/1.5/1) + jerarquia
        m->Arm2DBones()[1].poseRot = 90.0f; m->Arm2DBones()[1].poseSX = 1.5f;
        m->Armature2DApply();
        float uvAEsp = m->uv[iA*2], uvAEspV = m->uv[iA*2+1];   // lo que debe verse al REABRIR
        float uvCEsp = m->uv[iC*2], uvCEspV = m->uv[iC*2+1];
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        DeselectAll(); ActiveObj = NULL;
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(f1)) { err = "uvarm2d: fallo el guardado 1"; delete uv; return false; }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(f1);
        Mesh* m2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh && o->name == "Malla2D") m2 = (Mesh*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!m2) { err = "uvarm2d: no se recargo la malla"; delete uv; return false; }
        // el .w3d viaja con LOS DOS armatures (el segundo lo dejo la seccion multi-armature): la
        // lista y el activo vuelven igual, y cada rig con SUS huesos.
        bool multiOk = (m2->armatures2d.size() == 2 && m2->armature2dActive == 0 &&
                        m2->armatures2d[0]->bones.size() == 2 && m2->armatures2d[1]->bones.size() == 1 &&
                        m2->armatures2d[0]->name != m2->armatures2d[1]->name);
        printf("      [uvarm2d] recarga multi-armature: rigs=%d activo=%d huesos %d/%d %s\n",
               (int)m2->armatures2d.size(), m2->armature2dActive,
               m2->armatures2d.empty()?-1:(int)m2->armatures2d[0]->bones.size(),
               (m2->armatures2d.size()<2)?-1:(int)m2->armatures2d[1]->bones.size(), multiOk?"OK":"MAL");
        if (!multiOk) ok = false;
        bool bonesOk = (m2->Arm2DBones().size() == 2 &&
                        m2->Arm2DBones()[0].name == "Bone" && m2->Arm2DBones()[1].parent == 0 &&
                        fabsf(m2->Arm2DBones()[0].poseTU - 0.25f) < 1e-6f &&
                        fabsf(m2->Arm2DBones()[0].poseTV + 0.125f) < 1e-6f &&
                        fabsf(m2->Arm2DBones()[1].poseRot - 90.0f) < 1e-6f &&
                        fabsf(m2->Arm2DBones()[1].poseSX - 1.5f) < 1e-6f);
        // la POSE guardada se ve al abrir: existe un vert con el UV posado esperado (el GLB
        // guarda el REST y Armature2DApply corre en la carga -> editor y runtime la ven)
        bool poseApplied = false, poseChild = false;
        for (int i = 0; i < m2->vertexSize; i++) {
            if (fabsf(m2->uv[i*2] - uvAEsp) < 1e-3f && fabsf(m2->uv[i*2+1] - uvAEspV) < 1e-3f) poseApplied = true;
            if (fabsf(m2->uv[i*2] - uvCEsp) < 1e-3f && fabsf(m2->uv[i*2+1] - uvCEspV) < 1e-3f) poseChild = true;
        }
        printf("      [uvarm2d] recarga: bones/pose=%s | pose aplicada al abrir: padre=%s hijo(FK)=%s\n",
               bonesOk?"OK":"MAL", poseApplied?"OK":"MAL", poseChild?"OK":"MAL");
        if (!bonesOk || !poseApplied || !poseChild) ok = false;
        if (!SaveW3D(f2)) { err = "uvarm2d: fallo el guardado 2"; delete uv; return false; }
        std::vector<unsigned char> d1, d2;
        if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "uvarm2d: no pude releer los .w3d"; delete uv; return false; }
        W3dNormalizeProj(d2, f1, f2);   // la carpeta de assets generados lleva el nombre del proyecto
        bool equal = (d1.size() == d2.size());
        size_t dif = 0;
        if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; dif = i; break; }
        printf("      [uvarm2d] round-trip byte a byte: %s (%d vs %d bytes)\n",
               equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
        if (!equal && d1.size() == d2.size()) {
            size_t from = (dif > 40) ? dif - 40 : 0;
            std::string c1((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)80));
            std::string c2((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)80));
            printf("      [uvarm2d] 1: ...%s...\n      [uvarm2d] 2: ...%s...\n", c1.c_str(), c2.c_str());
        }
        if (!equal) ok = false;
        delete uv;
        if (!ok) { err = "uvarm2d: el armature 2D del mesh no se porta como se espera"; return false; }
        printf("      [uvarm2d] OK (crear/extruir/borrar/duplicar/desconectar, skinning 2D exacto con jerarquia, modal, .w3d byte a byte)\n");
        return true;
    }

    // ---- arm2dtest : CLIPS PROPIOS del armature 2D. Crea un rig 2D de 1 hueso con su vertex group,
    //      keyframea la POSE en dos frames, evalua en un frame INTERMEDIO y verifica que (a) los
    //      canales interpolan, (b) el uv sale IGUAL que aplicar esa pose a mano (o sea: el UV se
    //      deforma por las CURVAS, no por la capa uv horneada), y (c) la mascara de canales aplica. ----
    if (cmd == "arm2dtest") {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Rig2DMalla"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO
        uv->Armature2DCreate(m);                       // 1 hueso "Bone" + UV group homonimo
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.3f;
        m->Arm2DBones()[0].select = true; m->Arm2DActiveBone() = 0;
        // pesar TODOS los corners con 1 en el UV GROUP del hueso -> el hueso mueve el mapeo
        // entero (assert simple). El binding 2D es hueso <-> UV group (por corner).
        UVGroup* vg = NULL;
        for (size_t g = 0; g < m->uvGroups.size(); g++)
            if (m->uvGroups[g] && m->uvGroups[g]->name == "Bone") vg = m->uvGroups[g];
        if (!vg) { err = "arm2dtest: no se creo el UV group del hueso"; return false; }
        extern void WeightPaintEnsureMap(Mesh*);
        WeightPaintEnsureMap(m);
        vg->verts.clear(); vg->weights.clear();
        for (int i = 0; i < m->vertexSize; i++) { vg->verts.push_back(i); vg->weights.push_back(1.0f); }
        m->Armature2DRestCapture();

        // KEYFRAME 1: pose identidad en el frame 1
        CurrentFrame = 1;
        InsertKeyframeArm2D(m, KfChannelAll);
        // KEYFRAME 2: trasladado (0.2, 0.1) en el frame 11
        CurrentFrame = 11;
        m->Arm2DBones()[0].poseTU = 0.2f; m->Arm2DBones()[0].poseTV = 0.1f;
        InsertKeyframeArm2D(m, KfChannelAll);
        Armature2DAnimation* clip = Arm2DActiveClip(m);
        bool clipOk = (clip && m->Arm2DAnims().size() == 1 && clip->tracks.size() == 1 &&
                       clip->tracks[0].bone == 0 && clip->startFrame == 1 && clip->endFrame == 11);
        int nCurves = clip ? (int)clip->tracks[0].Properties.size() : -1;
        printf("      [arm2dtest] clip: clips del rig=%d tracks=%d curvas=%d (esperado 1/1/5) rango %d-%d (esperado 1-11) %s\n",
               (int)m->Arm2DAnims().size(), clip?(int)clip->tracks.size():-1, nCurves,
               clip?clip->startFrame:-1, clip?clip->endFrame:-1, (clipOk && nCurves == 5)?"OK":"MAL");
        if (!clipOk || nCurves != 5) ok = false;

        // EVALUAR en el frame INTERMEDIO (6): la pose tiene que salir de la CURVA (mitad de camino),
        // no de una capa uv horneada. Se activa el clip (kind 4) para que el gating deje leerla.
        extern void AnimSelArm2D(Mesh*, int);
        AnimSelArm2D(m, 0);
        CurrentFrame = 6;
        m->Arm2DBones()[0].poseTU = 999.0f; m->Arm2DBones()[0].poseTV = 999.0f;  // basura: la curva la tiene que pisar
        m->last2dFrame = -999999; m->last2dAnim = -999; m->pose2dDirty = false;
        Armature2DEvaluate(m, 6);
        float tu = m->Arm2DBones()[0].poseTU, tv = m->Arm2DBones()[0].poseTV;
        bool interpOk = fabsf(tu - 0.1f) < 1e-4f && fabsf(tv - 0.05f) < 1e-4f;
        printf("      [arm2dtest] frame 6 (mitad): poseTU/TV=(%.4f,%.4f) esperado (0.1,0.05) %s\n", tu, tv, interpOk?"OK":"MAL");
        if (!interpOk) ok = false;
        // ... y el UV quedo deformado por ESA pose: comparar contra aplicar la pose a mano
        std::vector<GLfloat> uvCurve(m->uv, m->uv + (size_t)m->vertexSize * 2);
        m->Arm2DBones()[0].poseTU = 0.1f; m->Arm2DBones()[0].poseTV = 0.05f;
        m->Armature2DApply();
        float maxD = 0.0f, maxMov = 0.0f;
        for (int i = 0; i < m->vertexSize * 2; i++) {
            float d = fabsf(uvCurve[i] - m->uv[i]); if (d > maxD) maxD = d;
            float mv = fabsf(m->uv[i] - m->uv2dRest[i]); if (mv > maxMov) maxMov = mv;
        }
        bool uvOk = (maxD < 1e-5f && maxMov > 0.02f);
        printf("      [arm2dtest] uv por skinning: maxDelta vs pose a mano=%.6f (esp ~0) | desplazamiento vs rest=%.4f (esp > 0.02) %s\n",
               maxD, maxMov, uvOk?"OK":"MAL");
        if (!uvOk) ok = false;

        // MASCARA de canales: solo rotacion en un frame nuevo -> la curva de posicion NO gana keys
        int keysPosPrev = 0;
        for (size_t p = 0; p < clip->tracks[0].Properties.size(); p++)
            if (clip->tracks[0].Properties[p].Property == AnimPosition) keysPosPrev += (int)clip->tracks[0].Properties[p].keyframes.size();
        CurrentFrame = 21; m->Arm2DBones()[0].poseRot = 30.0f;
        InsertKeyframeArm2D(m, KfChannelRot);
        int keysPos = 0, keysRot = 0;
        for (size_t p = 0; p < clip->tracks[0].Properties.size(); p++) {
            const AnimProperty& ap = clip->tracks[0].Properties[p];
            if (ap.Property == AnimPosition) keysPos += (int)ap.keyframes.size();
            else if (ap.Property == AnimRotation) keysRot += (int)ap.keyframes.size();
        }
        bool mascOk = (keysPos == keysPosPrev && keysRot == 3);
        printf("      [arm2dtest] KfCanalRot en f21: keys posicion=%d (esperado %d, sin tocar) rotacion=%d (esperado 3) %s\n",
               keysPos, keysPosPrev, keysRot, mascOk?"OK":"MAL");
        if (!mascOk) ok = false;
        // RETROCOMPAT: una malla SIN anims2d no evalua nada (el camino viejo queda intacto)
        { Mesh* m2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m2->name = "SinClips2D"; m2->GenerateRender();
          bool empty = m2->Arm2DAnims().empty() && m2->Arm2DActiveAnim() == -1;
          Armature2DEvaluate(m2, 6);   // no-op (sin armature 2D ni clips)
          printf("      [arm2dtest] retrocompat: malla sin clips 2D -> Armature2D::anims vacio y animActiva=-1 %s\n", empty?"OK":"MAL");
          if (!empty) ok = false; }
        InteractionMode = ObjectMode;
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        if (!ok) { err = "arm2dtest: los clips del armature 2D no se comportan como se espera"; return false; }
        printf("      [arm2dtest] OK (clip + curvas por hueso + interpolacion + skinning 2D del frame)\n");
        return true;
    }

    // ---- arm2dbones : los CLIPS 2D siguen a SU hueso cuando el armature 2D se compacta o se
    //      reordena. Bone2DTrack::bone es un INDICE a los huesos del armature: borrar el hueso 0 movia
    //      todos los indices y las curvas quedaban manejando al hueso equivocado (y las del
    //      borrado seguian ahi, guardandose en el .w3d). Es el equivalente 2D de lo que
    //      BoneEditDelete ya hacia con los clips del armature 3D. Cubre borrar + reordenar
    //      topologico (re-parentar) + el undo de los dos. ----
    if (cmd == "arm2dbones") {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        // valor de la curva posU (frame 1) del track del hueso 'b'; -999 = no hay track/curva
        struct H { static float PosU(Armature2DAnimation* clip, int b) {
            if (!clip) return -999.0f;
            for (size_t t = 0; t < clip->tracks.size(); t++) {
                if (clip->tracks[t].bone != b) continue;
                const AnimProperty* p = clip->tracks[t].PropertyFind(AnimPosition, AnimX);
                if (!p || p->keyframes.empty()) return -999.0f;
                return p->Eval(1, -999.0f);
            }
            return -999.0f; }
          static int Idx(Mesh* m, const std::string& n) {
            for (size_t i = 0; i < m->Arm2DBones().size(); i++) if (m->Arm2DBones()[i].name == n) return (int)i;
            return -1; } };

        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Rig2DBorrar"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO
        uv->Armature2DCreate(m);           // hueso 0 "Bone"
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.3f;
        m->Arm2DBones()[0].select = true; m->Arm2DActiveBone() = 0;
        uv->Bone2DExtrude(m);             // hueso 1 "Bone.001" (hijo conectado del 0)
        if (m->Arm2DBones().size() != 2) { err = "arm2dbones: no se armaron los 2 huesos"; delete uv; return false; }
        const std::string n0 = m->Arm2DBones()[0].name, n1 = m->Arm2DBones()[1].name;

        // un valor de posU DISTINTO por hueso: asi se ve a que hueso quedo apuntando cada curva
        CurrentFrame = 1;
        m->Arm2DBones()[0].poseTU = 0.10f; m->Arm2DBones()[1].poseTU = 0.70f;
        Bone2DSelClear(m); Bone2DSelBone(m, 0, true); Bone2DSelBone(m, 1, true); m->Arm2DActiveBone() = 0;
        InsertKeyframeArm2D(m, KfChannelLoc);
        Armature2DAnimation* clip = Arm2DActiveClip(m);
        bool baseOk = clip && clip->tracks.size() == 2 &&
                      fabsf(H::PosU(clip, 0) - 0.10f) < 1e-4f && fabsf(H::PosU(clip, 1) - 0.70f) < 1e-4f;
        printf("      [arm2dbones] base: tracks=%d posU(hueso0)=%.3f posU(hueso1)=%.3f (esperado 2/0.100/0.700) %s\n",
               clip?(int)clip->tracks.size():-1, H::PosU(clip,0), H::PosU(clip,1), baseOk?"OK":"MAL");
        if (!baseOk) { err = "arm2dbones: no se pudieron keyframear los 2 huesos"; delete uv; return false; }

        // ---- BORRAR el hueso 0: el 1 pasa a ser el 0, y su curva (0.70) tiene que viajar con el.
        //      La curva del borrado (0.10) se va: no puede quedar manejando al sobreviviente.
        Bone2DSelClear(m); Bone2DSelBone(m, 0, true); m->Arm2DActiveBone() = 0;
        uv->Bone2DDelete(m);
        clip = Arm2DActiveClip(m);
        int nTracks = clip ? (int)clip->tracks.size() : -1;
        float v0 = H::PosU(clip, 0);
        bool orphan = false, attached = false;   // resto de la curva borrada / track a un indice inexistente
        if (clip) for (size_t t = 0; t < clip->tracks.size(); t++) {
            if (clip->tracks[t].bone < 0 || clip->tracks[t].bone >= (int)m->Arm2DBones().size()) attached = true;
            const AnimProperty* p = clip->tracks[t].PropertyFind(AnimPosition, AnimX);
            if (p && !p->keyframes.empty() && fabsf(p->Eval(1, -999.0f) - 0.10f) < 1e-4f) orphan = true;
        }
        bool ofOk = (m->Arm2DBones().size() == 1 && m->Arm2DBones()[0].name == n1 &&
                      nTracks == 1 && fabsf(v0 - 0.70f) < 1e-4f && !orphan && !attached);
        printf("      [arm2dbones] borrar el hueso 0: huesos=%d ('%s') tracks=%d posU(hueso0)=%.3f (esperado 1/'%s'/1/0.700) | curva del borrado sigue=%d track colgado=%d %s\n",
               (int)m->Arm2DBones().size(), m->Arm2DBones().empty()?"":m->Arm2DBones()[0].name.c_str(),
               nTracks, v0, n1.c_str(), orphan?1:0, attached?1:0, ofOk?"OK":"MAL");
        if (!ofOk) ok = false;

        // ---- UNDO: vuelven los 2 huesos Y sus 2 curvas apuntando a quien corresponde
        UndoUndo();
        clip = Arm2DActiveClip(m);
        bool undoOk = (m->Arm2DBones().size() == 2 && clip && clip->tracks.size() == 2 &&
                       fabsf(H::PosU(clip, H::Idx(m, n0)) - 0.10f) < 1e-4f &&
                       fabsf(H::PosU(clip, H::Idx(m, n1)) - 0.70f) < 1e-4f);
        printf("      [arm2dbones] undo del borrado: huesos=%d tracks=%d posU('%s')=%.3f posU('%s')=%.3f %s\n",
               (int)m->Arm2DBones().size(), clip?(int)clip->tracks.size():-1,
               n0.c_str(), H::PosU(clip, H::Idx(m, n0)), n1.c_str(), H::PosU(clip, H::Idx(m, n1)), undoOk?"OK":"MAL");
        if (!undoOk) ok = false;

        // ---- RE-PARENTAR a un indice MAYOR: dispara el REORDEN topologico (padre < hijo), que
        //      compacta/mueve todos los indices. Las curvas tienen que seguir a su hueso POR NOMBRE.
        Bone2DSelClear(m); Bone2DSelBone(m, 1, true); m->Arm2DActiveBone() = 1;
        int bNew = uv->Bone2DDuplicate(m);   // copia SUELTA (raiz) al final -> indice 2
        const std::string n2 = (bNew >= 0 && bNew < (int)m->Arm2DBones().size()) ? m->Arm2DBones()[bNew].name : std::string();
        bool repOk = false;
        if (bNew == 2) {
            bool rep = Bone2DReparent(m, 0, 2);   // el hueso 0 pasa a ser hijo del 2 -> reorden
            int i0 = H::Idx(m, n0), i1 = H::Idx(m, n1), i2 = H::Idx(m, n2);
            bool order = (i2 >= 0 && i0 > i2);      // el padre quedo antes que el hijo
            for (size_t i = 0; i < m->Arm2DBones().size() && order; i++)
                if (m->Arm2DBones()[i].parent >= (int)i && m->Arm2DBones()[i].parent != -1) order = false;
            repOk = rep && order && i0 >= 0 && i1 >= 0 &&
                    fabsf(H::PosU(clip, i0) - 0.10f) < 1e-4f && fabsf(H::PosU(clip, i1) - 0.70f) < 1e-4f;
            printf("      [arm2dbones] re-parentar (reorden topologico): '%s'->%d '%s'->%d | posU('%s')=%.3f posU('%s')=%.3f (esperado 0.100/0.700) %s\n",
                   n0.c_str(), i0, n1.c_str(), i1, n0.c_str(), H::PosU(clip, i0), n1.c_str(), H::PosU(clip, i1), repOk?"OK":"MAL");
        } else printf("      [arm2dbones] re-parentar: no pude duplicar el hueso (idx=%d) MAL\n", bNew);
        if (!repOk) ok = false;

        // ---- UNDO del re-parent: el orden vuelve y las curvas tambien
        UndoUndo();
        clip = Arm2DActiveClip(m);
        int j0 = H::Idx(m, n0), j1 = H::Idx(m, n1);
        bool undo2 = (j0 == 0 && j1 == 1 && clip &&
                      fabsf(H::PosU(clip, j0) - 0.10f) < 1e-4f && fabsf(H::PosU(clip, j1) - 0.70f) < 1e-4f);
        printf("      [arm2dbones] undo del re-parent: '%s'->%d '%s'->%d | posU=%.3f/%.3f %s\n",
               n0.c_str(), j0, n1.c_str(), j1, H::PosU(clip, j0), H::PosU(clip, j1), undo2?"OK":"MAL");
        if (!undo2) ok = false;

        delete uv;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        if (!ok) { err = "arm2dbones: los tracks de los clips 2D no siguen a su hueso"; return false; }
        printf("      [arm2dbones] OK (borrar + reordenar remapean Bone2DTrack::bone, con undo)\n");
        return true;
    }

    // ---- arm2ddup : DUPLICAR (Shift+D) una malla con RIG 2D. W3dDuplicateOne copiaba uvMaps /
    //      colorLayers / vertexGroups / modificadores pero NO los armatures 2D, NI los UV GROUPS
    //      (los pesos por corner del rig 2D), NI el uv2dRest -> el duplicado de un personaje
    //      rigueado salia SIN rig y SIN pesos, y encima con el uv POSADO como base (la pose
    //      quedaba horneada: volver a identidad ya no devolvia el mapeo original). ----
    if (cmd == "arm2ddup") {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "RigDup"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit;
        uv->Armature2DCreate(m);              // armature 0, hueso "Bone" + UV group homonimo
        uv->Armature2DNew(m);                 // armature 1 (independiente), hueso "Bone.001"
        if (m->armatures2d.size() != 2) { err = "arm2ddup: no se armaron los 2 armatures"; delete uv; return false; }
        // pesos: TODOS los corners al hueso del armature 0 (para que la pose mueva el mapeo entero)
        const std::string name0 = m->armatures2d[0]->bones[0].name;
        UVGroup* g0 = NULL;
        for (size_t g = 0; g < m->uvGroups.size(); g++) if (m->uvGroups[g]->name == name0) g0 = m->uvGroups[g];
        if (!g0) { err = "arm2ddup: no hay UV group del hueso"; delete uv; return false; }
        g0->verts.clear(); g0->weights.clear();
        for (int i = 0; i < m->vertexSize; i++) { g0->verts.push_back(i); g0->weights.push_back(1.0f); }
        // un CLIP en el armature 0 (para verificar que los clips se clonan y no se comparten)
        m->armature2dActive = 0;
        Arm2DCreateAnimation(m);
        CurrentFrame = 1; InsertKeyframeArm2D(m, KfChannelAll);
        // POSE: el hueso del armature 0 trasladado -> uv[] queda DEFORMADO sobre el rest
        m->Armature2DRestCapture();
        std::vector<GLfloat> restOrig = m->uv2dRest;
        m->armatures2d[0]->bones[0].poseTU = 0.25f;
        m->armatures2d[0]->bones[0].poseTV = -0.1f;
        m->Armature2DApply();
        std::vector<GLfloat> uvPosed(m->uv, m->uv + (size_t)m->vertexSize * 2);

        Mesh* d = (Mesh*)W3dDuplicateOne(m);
        if (!d) { err = "arm2ddup: W3dDuplicarUno devolvio NULL"; delete uv; return false; }

        // (1) el RIG viajo, y es una COPIA (punteros distintos, clips propios)
        bool rigOk = ((int)d->armatures2d.size() == 2 && d->armature2dActive == m->armature2dActive);
        for (size_t a = 0; a < d->armatures2d.size() && rigOk; a++) {
            if (!d->armatures2d[a] || d->armatures2d[a] == m->armatures2d[a]) rigOk = false;      // clon, no alias
            else if (d->armatures2d[a]->name != m->armatures2d[a]->name) rigOk = false;
            else if (d->armatures2d[a]->bones.size() != m->armatures2d[a]->bones.size()) rigOk = false;
        }
        bool clipOk = rigOk && d->armatures2d[0]->anims.size() == 1 &&
                      d->armatures2d[0]->anims[0] != m->armatures2d[0]->anims[0] &&        // clip clonado
                      d->armatures2d[0]->anims[0]->name == m->armatures2d[0]->anims[0]->name &&
                      d->armatures2d[0]->anims[0]->tracks.size() == m->armatures2d[0]->anims[0]->tracks.size() &&
                      !d->armatures2d[0]->anims[0]->tracks.empty() &&
                      d->armatures2d[0]->activeAnim == m->armatures2d[0]->activeAnim;
        bool poseOk = rigOk && fabsf(d->armatures2d[0]->bones[0].poseTU - 0.25f) < 1e-6f;
        printf("      [arm2ddup] rig clonado: armatures=%d (esp 2) punteros propios/nombres/huesos=%s | clips propios=%s | pose copiada=%s\n",
               (int)d->armatures2d.size(), rigOk?"OK":"MAL", clipOk?"OK":"MAL", poseOk?"OK":"MAL");
        if (!rigOk || !clipOk || !poseOk) ok = false;

        // (2) los UV GROUPS (pesos por corner del rig 2D) viajaron, y son copias
        UVGroup* dg0 = NULL;
        for (size_t g = 0; g < d->uvGroups.size(); g++) if (d->uvGroups[g]->name == name0) dg0 = d->uvGroups[g];
        bool weightsOk = (d->uvGroups.size() == m->uvGroups.size() && dg0 && dg0 != g0 &&
                        dg0->verts == g0->verts && dg0->weights == g0->weights &&
                        d->uvActiveGroup == m->uvActiveGroup);
        if (weightsOk) { dg0->weights[0] = 0.123f;              // tocar la copia NO puede tocar el original
                       if (g0->weights[0] != 1.0f) weightsOk = false;
                       dg0->weights[0] = 1.0f; }
        printf("      [arm2ddup] UV groups: %d (esp %d) copia independiente + pesos iguales=%s\n",
               (int)d->uvGroups.size(), (int)m->uvGroups.size(), weightsOk?"OK":"MAL");
        if (!weightsOk) ok = false;

        // (3) el REST viajo y el uv del duplicado es el MISMO (visualmente identico al original)
        bool restOk = ((int)d->uv2dRest.size() == d->vertexSize * 2);
        for (int i = 0; i < d->vertexSize * 2 && restOk; i++)
            if (fabsf(d->uv2dRest[i] - restOrig[i]) > 1e-5f) restOk = false;
        int uvEqual = 0;
        for (int i = 0; i < d->vertexSize * 2; i++) if (fabsf(d->uv[i] - uvPosed[i]) < 1e-5f) uvEqual++;
        bool uvOk = (uvEqual == d->vertexSize * 2);
        printf("      [arm2ddup] rest copiado (= el rest ORIGINAL, no el uv posado)=%s | uv del duplicado igual al original: %d/%d %s\n",
               restOk?"OK":"MAL", uvEqual, d->vertexSize * 2, uvOk?"OK":"MAL");
        if (!restOk || !uvOk) ok = false;

        // (4) LA PRUEBA DE FUEGO: des-posar la COPIA devuelve el mapeo ORIGINAL. Con el bug, el uv
        //     posado era la base del duplicado y volver a identidad lo dejaba donde estaba.
        int toRest = 0;
        if (rigOk && !d->armatures2d[0]->bones.empty()) {   // sin rig clonado no hay nada que des-posar
            d->armatures2d[0]->bones[0].poseTU = 0.0f;
            d->armatures2d[0]->bones[0].poseTV = 0.0f;
            d->Armature2DApply();
            for (int i = 0; i < d->vertexSize * 2; i++) if (fabsf(d->uv[i] - restOrig[i]) < 1e-5f) toRest++;
        }
        bool unposeOk = (toRest == d->vertexSize * 2);
        printf("      [arm2ddup] des-posar la COPIA devuelve el mapeo original: %d/%d %s\n",
               toRest, d->vertexSize * 2, unposeOk?"OK":"MAL");
        if (!unposeOk) ok = false;

        delete uv;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        if (!ok) { err = "arm2ddup: el duplicado de una malla rigueada en 2D pierde datos"; return false; }
        printf("      [arm2ddup] OK (rig + clips + UV groups + rest viajan al duplicado, y la pose no queda horneada)\n");
        return true;
    }

    // ---- arm2drange : cambiar de ARMATURE 2D ACTIVO con el timeline en kind 4 tiene que RECARGAR
    //      el rango (Start/End/FPS viven en el CLIP del rig activo). Sin eso, el Play usaba el
    //      rango del rig anterior y tocar el campo "End" lo ESCRIBIA en el clip del rig nuevo; y si
    //      el rig recien activado no tenia clips, el setter caia hasta la ANIMACION DE ESCENA y le
    //      pisaba el rango. Se cubren los 4 caminos que cambian el activo. ----
    if (cmd == "arm2drange") {
        extern void RestartScene();
        extern void AnimSelArm2DIn(Mesh*, int, int);
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "DosRigs"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit;
        // rig 0 "Cara" (clip 1-10 @24) y rig 1 "Cuerpo" (clip 1-100 @30), cada uno con SU hueso
        uv->Armature2DCreate(m);
        m->armatures2d[0]->name = "Cara";
        uv->Armature2DNew(m);
        m->armatures2d[1]->name = "Cuerpo";
        // los huesos, separados en el espacio UV (para pickearlos por separado)
        m->armatures2d[0]->bones[0].headU = 0.25f; m->armatures2d[0]->bones[0].headV = 0.25f;
        m->armatures2d[0]->bones[0].tailU = 0.25f; m->armatures2d[0]->bones[0].tailV = 0.15f;
        m->armatures2d[1]->bones[0].headU = 0.75f; m->armatures2d[1]->bones[0].headV = 0.75f;
        m->armatures2d[1]->bones[0].tailU = 0.75f; m->armatures2d[1]->bones[0].tailV = 0.85f;
        m->armature2dActive = 0; Arm2DCreateAnimation(m);
        Armature2DAnimation* cFace = Arm2DActiveClip(m);
        cFace->startFrame = 1; cFace->endFrame = 10; cFace->fps = 24;
        m->armature2dActive = 1; Arm2DCreateAnimation(m);
        Armature2DAnimation* cBody = Arm2DActiveClip(m);
        cBody->startFrame = 1; cBody->endFrame = 100; cBody->fps = 30;
        // el rango de la ESCENA, para verificar que NADIE se lo pisa
        InitSceneAnimations();
        SceneAnimation* esc = SceneAnimations[ActiveSceneAnim];
        esc->startFrame = 1; esc->endFrame = 250; esc->fps = 30;
        const int escEndPrev = esc->endFrame;

        struct R { // el rango que muestra el timeline coincide con el clip 'c'?
            static bool Equal(Armature2DAnimation* c){
                return c && StartFrame == c->startFrame && EndFrame == c->endFrame && AnimFPS == c->fps; }
            // ENSUCIA el rango del timeline con un centinela ANTES de cada camino: asi "quedo bien"
            // solo puede venir de una RECARGA de verdad y no de que el rango anterior coincidiera.
            static void MarkDirty(){ StartFrame = -77; EndFrame = -77; AnimFPS = -77; }
            // (u,v) -> pixel LOCAL del viewport: el mismo mapeo que UVtoScreen (privado del editor).
            // Sin textura el aspecto es 1:1, que es el caso de esta malla.
            static void AScreen(UVEditor* e, float u, float v, float& sx, float& sy){
                float cx, cy, s; e->ParamsUV(cx, cy, s);
                sx = cx + (u - 0.5f) * s; sy = cy + (v - 0.5f) * s; }
        };
        // ARRANQUE: el timeline en el clip de "Cara" (este camino ya andaba)
        AnimSelArm2DIn(m, 0, 0);
        bool baseOk = (ActiveAnimKind == 4 && ActiveAnimMesh == m && R::Equal(cFace));
        printf("      [arm2drango] base (clip de Cara): kind=%d rango %d-%d @%d (esperado 1-10 @24) %s\n",
               ActiveAnimKind, StartFrame, EndFrame, AnimFPS, baseOk?"OK":"MAL");
        if (!baseOk) { err = "arm2drange: no se pudo activar el clip de Cara"; delete uv; return false; }

        // (1) LISTA del panel (PropList modo 10): elegir "Cuerpo"
        { PropListMeshParts* lst = new PropListMeshParts("Armature 2D");
          lst->mesh = m; lst->mode = 10;
          R::MarkDirty();
          lst->ListSelect(1);
          bool p1 = (m->armature2dActive == 1 && R::Equal(cBody));
          // ...y AHORA editar "End" escribe en el clip de CUERPO, no en el de Cara
          AnimSetEnd(60);
          bool p1b = (cBody->endFrame == 60 && cFace->endFrame == 10 && esc->endFrame == escEndPrev);
          cBody->endFrame = 100; EndFrame = 100;
          printf("      [arm2drango] (1) lista del panel -> Cuerpo: activo=%d rango %d-%d @%d %s | End=60 va al clip propio (Cara intacta / escena intacta)=%s\n",
                 m->armature2dActive, StartFrame, EndFrame, AnimFPS, p1?"OK":"MAL", p1b?"OK":"MAL");
          if (!p1 || !p1b) ok = false;
          delete lst; }

        // (2) MODO OBJETO del editor UV (PickObjectUV): click sobre el hueso de "Cara"
        { AnimSelArm2DIn(m, 1, 0);            // dejar activo Cuerpo para que el pick cambie de rig
          uv->uvMode = UVModeObject;
          float sx, sy; R::AScreen(uv, 0.25f, 0.20f, sx, sy);  // mitad del hueso de Cara
          R::MarkDirty();
          int a = uv->PickObjectUV(m, sx, sy);
          bool p2 = (a == 0 && m->armature2dActive == 0 && R::Equal(cFace));
          printf("      [arm2drango] (2) PickObjetoUV (modo objeto) -> Cara: armature=%d rango %d-%d @%d %s\n",
                 a, StartFrame, EndFrame, AnimFPS, p2?"OK":"MAL");
          if (!p2) ok = false; }

        // (3) CTRL+CLICK en Weight Paint: engancha el hueso de "Cuerpo"
        { uv->uvMode = UVModeWeights;
          float sx, sy; R::AScreen(uv, 0.75f, 0.80f, sx, sy);  // mitad del hueso de Cuerpo
          R::MarkDirty();
          bool hooked = uv->Bone2DPickGroupByClick(m, sx, sy);
          bool p3 = (hooked && m->armature2dActive == 1 && R::Equal(cBody));
          printf("      [arm2drango] (3) Ctrl+click en Weight Paint -> Cuerpo: engancho=%d activo=%d rango %d-%d @%d %s\n",
                 hooked?1:0, m->armature2dActive, StartFrame, EndFrame, AnimFPS, p3?"OK":"MAL");
          if (!p3) ok = false; }

        // (4) UNDO del alta/baja de un armature (Arm2DListUndo reacomoda el indice activo)
        { UndoClear();
          R::MarkDirty();
          UndoArm2DDelete(m, 1);              // borrar "Cuerpo": queda activo "Cara"
          bool p4a = (m->armature2dActive == 0 && R::Equal(cFace));
          R::MarkDirty();
          UndoUndo();                     // vuelve "Cuerpo" y vuelve a ser el activo
          bool p4b = (m->armature2dActive == 1 && R::Equal(cBody));
          printf("      [arm2drango] (4) borrar el armature -> Cara %s | undo lo devuelve -> Cuerpo %s (rango %d-%d @%d)\n",
                 p4a?"OK":"MAL", p4b?"OK":"MAL", StartFrame, EndFrame, AnimFPS);
          if (!p4a || !p4b) ok = false; }

        // (5) BLINDAJE: kind 4 con un rig SIN CLIPS -> los setters no escriben en ningun lado
        //     (antes caian por la cadena de else hasta la animacion de ESCENA y le pisaban el rango)
        { const int emptyIdx = m->Arm2DAdd("SinClips");   // rig nuevo, activo, sin clips
          const int startPrev = StartFrame, endPrev = EndFrame, fpsPrev = AnimFPS;
          AnimSetEnd(7); AnimSetStart(3); AnimSetFps(5);
          bool p5 = (esc->endFrame == escEndPrev && esc->startFrame == 1 && esc->fps == 30 &&
                     cFace->endFrame == 10 && cBody->endFrame == 100 &&
                     StartFrame == startPrev && EndFrame == endPrev && AnimFPS == fpsPrev);
          printf("      [arm2drango] (5) rig sin clips (idx %d): Start/End/FPS son no-op | escena %d-%d @%d intacta | clips intactos %s\n",
                 emptyIdx, esc->startFrame, esc->endFrame, esc->fps, p5?"OK":"MAL");
          if (!p5) ok = false; }

        delete uv;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        UndoClear();
        if (!ok) { err = "arm2drange: cambiar de armature 2D activo no sincroniza el rango del timeline"; return false; }
        printf("      [arm2drango] OK (los 4 caminos recargan el rango; sin clip los setters no tocan nada)\n");
        return true;
    }

    // ---- uvsnapundo : "Cursor > Selection to Cursor" del editor UV escribe uv[] -> tiene que ir
    //      con SU paso de undo. Sin el par UndoUVStart/Confirmar, el Ctrl+Z de despues deshacia la
    //      operacion ANTERIOR y el snap quedaba pegado (imposible de deshacer). ----
    if (cmd == "uvsnapundo") {
        extern void RestartScene();
        RestartScene();
        UndoClear();
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        m->name = "PlanoSnap"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit;
        uv->syncSelection = false;             // seleccion PROPIA del UV (la que lee UVVertsSelEffective)
        const int nV = m->vertexSize;
        m->uvSelVert.assign((size_t)nV, 0);
        for (int i = 0; i < nV; i++) m->uvSelVert[i] = 1;   // todo seleccionado
        std::vector<GLfloat> uvInitial(m->uv, m->uv + (size_t)nV * 2);

        // OPERACION ANTERIOR (con su propio undo): mover todo +0.5 en U
        if (!UVMoveSelectionEdit(m, 0.5f, 0.0f)) { err = "uvsnapundo: el move previo no hizo nada"; delete uv; return false; }
        std::vector<GLfloat> uvAfterMove(m->uv, m->uv + (size_t)nV * 2);

        // SNAP: el cursor 2D a un lugar concreto y "Selection to Cursor"
        uv->uvCursorU = 0.8f; uv->uvCursorV = 0.2f;
        uv->SnapSelToCursor();
        std::vector<GLfloat> uvAfterSnap(m->uv, m->uv + (size_t)nV * 2);
        double su = 0, sv = 0;
        for (int i = 0; i < nV; i++) { su += m->uv[i*2]; sv += m->uv[i*2+1]; }
        bool centerOk = (nV > 0 && fabs(su/nV - 0.8) < 1e-4 && fabs(sv/nV - 0.2) < 1e-4);
        int moved = 0;
        for (int i = 0; i < nV * 2; i++) if (fabsf(uvAfterSnap[i] - uvAfterMove[i]) > 1e-6f) moved++;
        printf("      [uvsnapundo] snap: centro de la seleccion en el cursor (%.4f,%.4f esp 0.8,0.2)=%s | uv tocados=%d\n",
               nV?su/nV:0.0, nV?sv/nV:0.0, centerOk?"OK":"MAL", moved);
        if (!centerOk || moved == 0) ok = false;

        // CTRL+Z: tiene que deshacer EL SNAP (no el move de antes)
        UndoUndo();
        int returnedToMove = 0, remainedSnapped = 0;
        for (int i = 0; i < nV * 2; i++) {
            if (fabsf(m->uv[i] - uvAfterMove[i]) < 1e-5f) returnedToMove++;
            if (fabsf(m->uv[i] - uvAfterSnap[i]) < 1e-5f) remainedSnapped++;
        }
        bool undoOk = (returnedToMove == nV * 2);
        printf("      [uvsnapundo] Ctrl+Z: vuelve al estado PREVIO AL SNAP %d/%d %s (todavia snapeado en %d)\n",
               returnedToMove, nV * 2, undoOk?"OK":"MAL", remainedSnapped);
        if (!undoOk) ok = false;

        // ...y el SEGUNDO Ctrl+Z deshace el move (el paso anterior sigue en el stack, no se lo comio el snap)
        UndoUndo();
        int returnedToStart = 0;
        for (int i = 0; i < nV * 2; i++) if (fabsf(m->uv[i] - uvInitial[i]) < 1e-5f) returnedToStart++;
        bool undo2Ok = (returnedToStart == nV * 2);
        // REDO x2: se rehace el move y despues el snap
        UndoRedo(); UndoRedo();
        int redoOk = 0;
        for (int i = 0; i < nV * 2; i++) if (fabsf(m->uv[i] - uvAfterSnap[i]) < 1e-5f) redoOk++;
        printf("      [uvsnapundo] Ctrl+Z x2 deshace el move previo: %d/%d %s | redo x2 vuelve al snap: %d/%d %s\n",
               returnedToStart, nV * 2, undo2Ok?"OK":"MAL", redoOk, nV * 2, (redoOk == nV*2)?"OK":"MAL");
        if (!undo2Ok || redoOk != nV * 2) ok = false;

        delete uv;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        UndoClear();
        if (!ok) { err = "uvsnapundo: Selection to Cursor no tiene su paso de undo"; return false; }
        printf("      [uvsnapundo] OK (el snap es un paso de undo propio y no se come el anterior)\n");
        return true;
    }

    // ---- arm2dpaint : PINTAR PESOS con VARIOS rigs 2D. La re-aplicacion del skinning tras pintar
    //      estaba gateada por los huesos del armature ACTIVO, mientras el chequeo de pose mira
    //      TODOS -> con el rig activo vacio (o siendo otro), pintar el UV group de un SEGUNDO rig
    //      posado no re-deformaba nada y el pincel parecia no hacer efecto. ----
    if (cmd == "arm2dpaint") {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "DosRigsPaint"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeWeights;
        uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;   // el centro del viewport
        // rig 0: SIN huesos (es el ACTIVO). rig 1: un hueso POSADO, con su UV group vacio.
        uv->Armature2DCreate(m);                  // arma el armature 0 con 1 hueso...
        m->armatures2d[0]->bones.clear();         // ...y se lo vaciamos: el activo queda sin huesos
        const int idxRig1 = uv->Armature2DNew(m);
        const std::string nameB = m->armatures2d[idxRig1]->bones[0].name;
        m->armatures2d[idxRig1]->bones[0].headU = 0.5f; m->armatures2d[idxRig1]->bones[0].headV = 0.5f;
        m->armatures2d[idxRig1]->bones[0].tailU = 0.5f; m->armatures2d[idxRig1]->bones[0].tailV = 0.3f;
        m->armatures2d[idxRig1]->bones[0].poseTU = 0.3f;   // POSE REAL (no identidad)
        int gB = -1;
        for (size_t g = 0; g < m->uvGroups.size(); g++) if (m->uvGroups[g]->name == nameB) gB = (int)g;
        if (gB < 0) { err = "arm2dpaint: no hay UV group del hueso del rig 2"; delete uv; return false; }
        m->uvGroups[gB]->verts.clear(); m->uvGroups[gB]->weights.clear();   // sin pesos: la pose todavia no mueve nada
        m->uvActiveGroup = gB;
        m->Armature2DRestCapture();
        m->Armature2DApply();                    // sin pesos: uv == rest
        // EL CASO: el ACTIVO es el rig VACIO, el posado es el otro
        m->armature2dActive = 0;
        bool scenarioOk = (m->Arm2DBones().empty() && m->Arm2DAnyBone() && !m->Armature2DPoseIdentity());
        std::vector<GLfloat> uvPrev(m->uv, m->uv + (size_t)m->vertexSize * 2);

        // PINTAR: pincel gigante + fuerza 1 (pinta TODO), por el MISMO camino que el click real
        BrushState& br = BrushGet();
        const float radiusPrev = br.radiusPx, forcePrev = br.force; const int modePrev = br.mode;
        bool& onlySel = WeightPaintOnlySel(); const bool onlySelPrev = onlySel; onlySel = false;
        br.radiusPx = 100000.0f; br.force = 1.0f; br.mode = 0;   // modo 0 = agregar
        UVPaintWeights(uv, m);
        br.radiusPx = radiusPrev; br.force = forcePrev; br.mode = modePrev; onlySel = onlySelPrev;

        int withWeight = (int)m->uvGroups[gB]->verts.size();
        int deformed = 0;
        for (int i = 0; i < m->vertexSize; i++)
            if (fabsf(m->uv[i*2] - uvPrev[i*2]) > 1e-5f) deformed++;
        // el UV group del rig 2 ahora pesa -> los corners tienen que haberse ido con el hueso (+0.3 en U)
        int inLaPose = 0;
        for (int i = 0; i < m->vertexSize; i++)
            if (fabsf(m->uv[i*2] - m->uv2dRest[i*2] - 0.3f) < 1e-4f) inLaPose++;
        bool paintedOk = (scenarioOk && withWeight > 0 && deformed > 0 && inLaPose == withWeight);
        printf("      [arm2dpaint] activo SIN huesos + otro rig posado: escenario=%s | corners pesados=%d | uv re-deformados=%d | en la pose del hueso=%d %s\n",
               scenarioOk?"OK":"MAL", withWeight, deformed, inLaPose, paintedOk?"OK":"MAL");
        if (!paintedOk) ok = false;

        delete uv;
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        UndoClear();
        if (!ok) { err = "arm2dpaint: pintar pesos de un segundo rig posado no re-aplica el skinning 2D"; return false; }
        printf("      [arm2dpaint] OK (el gate del pincel mira TODOS los armatures, como el skinning)\n");
        return true;
    }

    // ---- arm2dsave [prefijo] : ROUND-TRIP del bloque "anims2d" por .w3d (espejo de armsave, que
    //      hace lo mismo para el armature 3D). Guarda -> reabre -> verifica curvas/rango -> re-guarda
    //      -> compara BYTE A BYTE. Ademas: un .w3d SIN "anims2d" abre con anims2d vacio (retrocompat). ----
    if (cmd == "arm2dsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("arm2dsave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Rig2DSave"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        UVEditor* uv = new UVEditor(); uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO
        uv->Armature2DCreate(m);
        m->Arm2DBones()[0].headU = 0.5f; m->Arm2DBones()[0].headV = 0.5f;
        m->Arm2DBones()[0].tailU = 0.5f; m->Arm2DBones()[0].tailV = 0.3f;
        m->Arm2DBones()[0].select = true; m->Arm2DActiveBone() = 0;
        CurrentFrame = 1;  InsertKeyframeArm2D(m, KfChannelAll);
        CurrentFrame = 12; m->Arm2DBones()[0].poseTU = 0.25f; m->Arm2DBones()[0].poseRot = 40.0f;
        InsertKeyframeArm2D(m, KfChannelAll);
        InteractionMode = ObjectMode;
        Armature2DAnimation* c1 = Arm2DActiveClip(m);
        std::string nameClip = c1 ? c1->name : "";
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(f1)) { err = "arm2dsave: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);
        Mesh* m2 = NULL;
        { struct L { static void rec(Object* o, Mesh** out){ if (!o) return;
              if (o->getType()==ObjectType::mesh && o->name=="Rig2DSave") *out=(Mesh*)o;
              for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], out); } };
          L::rec(SceneCollection, &m2); }
        if (!m2) { err = "arm2dsave: no se recargo la malla"; return false; }
        Armature2DAnimation* c2 = (m2->Arm2DActiveAnim() >= 0 && m2->Arm2DActiveAnim() < (int)m2->Arm2DAnims().size())
                                  ? m2->Arm2DAnims()[m2->Arm2DActiveAnim()] : NULL;
        int nk = 0, nc = 0;
        if (c2 && !c2->tracks.empty()) { nc = (int)c2->tracks[0].Properties.size();
            for (size_t p = 0; p < c2->tracks[0].Properties.size(); p++) nk += (int)c2->tracks[0].Properties[p].keyframes.size(); }
        bool loadOk = (c2 && c2->name == nameClip && c2->startFrame == 1 && c2->endFrame == 12 &&
                        c2->tracks.size() == 1 && c2->tracks[0].bone == 0 && nc == 5 && nk == 10);
        printf("      [arm2dsave] recarga: clips=%d name='%s' rango %d-%d curvas=%d keys=%d (esperado 1/'%s'/1-12/5/10) %s\n",
               (int)m2->Arm2DAnims().size(), c2?c2->name.c_str():"?", c2?c2->startFrame:-1, c2?c2->endFrame:-1,
               nc, nk, nameClip.c_str(), loadOk?"OK":"MAL");
        if (!loadOk) ok = false;
        // la curva vale lo mismo que antes de guardar (valor exacto del keyframe de rotacion)
        float rot12 = 0.0f;
        if (c2 && !c2->tracks.empty())
            for (size_t p = 0; p < c2->tracks[0].Properties.size(); p++)
                if (c2->tracks[0].Properties[p].Property == AnimRotation && c2->tracks[0].Properties[p].component == AnimX)
                    rot12 = c2->tracks[0].Properties[p].Eval(12, 0.0f);
        bool valOk = fabsf(rot12 - 40.0f) < 1e-3f;
        printf("      [arm2dsave] curva de rotacion en f12 = %.3f (esperado 40) %s\n", rot12, valOk?"OK":"MAL");
        if (!valOk) ok = false;
        if (!SaveW3D(f2)) { err = "arm2dsave: fallo el guardado 2"; return false; }
        std::vector<unsigned char> d1, d2;
        if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "arm2dsave: no pude releer los .w3d"; return false; }
        W3dNormalizeProj(d2, f1, f2);   // la carpeta de assets generados lleva el nombre del proyecto
        bool equal = (d1.size() == d2.size() && (d1.empty() || memcmp(&d1[0], &d2[0], d1.size()) == 0));
        printf("      [arm2dsave] round-trip byte a byte: %s (%d vs %d bytes)\n",
               equal?"OK":"MAL", (int)d1.size(), (int)d2.size());
        if (!equal) ok = false;
        // RETROCOMPAT: una malla sin clips 2D se guarda SIN el bloque "anims2d" (y abre igual que antes)
        RestartScene();
        { Mesh* mv = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mv->name = "SinAnims2D"; mv->GenerateRender(); }
        std::string f3 = pref + "3.w3d";
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(f3)) { err = "arm2dsave: fallo el guardado 3"; return false; }
        OpenProjectNow(f3);
        Mesh* m3 = NULL;
        { struct L { static void rec(Object* o, Mesh** out){ if (!o) return;
              if (o->getType()==ObjectType::mesh && o->name=="SinAnims2D") *out=(Mesh*)o;
              for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], out); } };
          L::rec(SceneCollection, &m3); }
        bool oldOk = (m3 && m3->Arm2DAnims().empty() && m3->Arm2DActiveAnim() == -1);
        printf("      [arm2dsave] .w3d SIN anims2d (proyecto viejo): clips=%d activo=%d (esperado 0/-1) %s\n",
               m3?(int)m3->Arm2DAnims().size():-1, m3?m3->Arm2DActiveAnim():-99, oldOk?"OK":"MAL");
        if (!oldOk) ok = false;

        // ================= DOS ARMATURES 2D en la MISMA malla + MIGRACION del formato viejo =====
        // (1) Round-trip byte a byte de una malla con DOS rigs, cada uno con SU clip (curvas
        //     independientes) y con el ACTIVO != 0 -- el unico caso que escribe "armature2dActive".
        // (2) El MISMO archivo degradado al FORMATO VIEJO ("armature2d" + "anims2d" +
        //     "anim2dActiva", un solo rig suelto) tiene que abrir MIGRADO al armature 0 y
        //     re-guardarse ya en el formato nuevo.
        RestartScene();
        PlayAnimation = false;
        std::string f4 = pref + "4.w3d", f5 = pref + "5.w3d", f6 = pref + "6.w3d", f7 = pref + "7.w3d";
        {
            Mesh* mm = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            mm->name = "Rig2DMulti"; mm->GenerateRender();
            DeselectAll(); mm->Select(); ActiveObj = mm;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            UVEditor* uvm = new UVEditor(); uvm->x = 0; uvm->y = 0; uvm->Resize(900, 600);
            uvm->uvMode = UVModeEdit;
            uvm->Armature2DCreate(mm);                       // ---- armature 0
            mm->armatures2d[0]->name = "Cara";
            mm->Arm2DBones()[0].select = true; mm->Arm2DActiveBone() = 0;
            CurrentFrame = 1;  InsertKeyframeArm2D(mm, KfChannelAll);
            CurrentFrame = 10; mm->Arm2DBones()[0].poseRot = 25.0f; InsertKeyframeArm2D(mm, KfChannelAll);
            if (Arm2DActiveClip(mm)) Arm2DActiveClip(mm)->name = "ClipCara";
            int iB = uvm->Armature2DNew(mm);              // ---- armature 1 (queda ACTIVO)
            if (iB == 1) mm->armatures2d[1]->name = "Cuerpo";
            mm->Arm2DBones()[0].headU = 0.2f; mm->Arm2DBones()[0].headV = 0.8f;
            mm->Arm2DBones()[0].tailU = 0.2f; mm->Arm2DBones()[0].tailV = 0.6f;
            mm->Arm2DBones()[0].select = true; mm->Arm2DActiveBone() = 0;
            CurrentFrame = 1;  InsertKeyframeArm2D(mm, KfChannelAll);
            CurrentFrame = 20; mm->Arm2DBones()[0].poseRot = -70.0f; InsertKeyframeArm2D(mm, KfChannelAll);
            if (Arm2DActiveClip(mm)) Arm2DActiveClip(mm)->name = "ClipCuerpo";
            bool indep = (iB == 1 && mm->armatures2d.size() == 2 && mm->armature2dActive == 1 &&
                          mm->armatures2d[0]->bones.size() == 1 && mm->armatures2d[1]->bones.size() == 1 &&
                          mm->armatures2d[0]->anims.size() == 1 && mm->armatures2d[1]->anims.size() == 1 &&
                          mm->armatures2d[0]->anims[0]->name == "ClipCara" &&
                          mm->armatures2d[1]->anims[0]->name == "ClipCuerpo" &&
                          mm->armatures2d[0]->anims[0]->endFrame == 10 &&
                          mm->armatures2d[1]->anims[0]->endFrame == 20);
            printf("      [arm2dsave] multi: 2 rigs con clips PROPIOS (rangos 1-10 / 1-20)=%s\n", indep?"OK":"MAL");
            if (!indep) ok = false;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            DeselectAll(); ActiveObj = NULL;
            delete uvm;
            if (!SaveW3D(f4)) { err = "arm2dsave: fallo el guardado 4"; return false; }
            OpenProjectNow(f4);
            Mesh* m4 = NULL;
            { struct L { static void rec(Object* o, Mesh** out){ if (!o) return;
                  if (o->getType()==ObjectType::mesh && o->name=="Rig2DMulti") *out=(Mesh*)o;
                  for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], out); } };
              L::rec(SceneCollection, &m4); }
            if (!m4) { err = "arm2dsave: no se recargo la malla multi-armature"; return false; }
            bool loadMulti = (m4->armatures2d.size() == 2 && m4->armature2dActive == 1 &&
                               m4->armatures2d[0]->name == "Cara" && m4->armatures2d[1]->name == "Cuerpo" &&
                               m4->armatures2d[0]->anims.size() == 1 && m4->armatures2d[1]->anims.size() == 1 &&
                               m4->armatures2d[0]->anims[0]->name == "ClipCara" &&
                               m4->armatures2d[1]->anims[0]->name == "ClipCuerpo" &&
                               m4->armatures2d[0]->anims[0]->endFrame == 10 &&
                               m4->armatures2d[1]->anims[0]->endFrame == 20 &&
                               m4->Arm2DAnims().size() == 1 && m4->Arm2DAnims()[0]->name == "ClipCuerpo");
            printf("      [arm2dsave] multi: recarga rigs=%d activo=%d clips='%s'/'%s' %s\n",
                   (int)m4->armatures2d.size(), m4->armature2dActive,
                   (m4->armatures2d.size()>0 && !m4->armatures2d[0]->anims.empty())?m4->armatures2d[0]->anims[0]->name.c_str():"?",
                   (m4->armatures2d.size()>1 && !m4->armatures2d[1]->anims.empty())?m4->armatures2d[1]->anims[0]->name.c_str():"?",
                   loadMulti?"OK":"MAL");
            if (!loadMulti) ok = false;
            if (!SaveW3D(f5)) { err = "arm2dsave: fallo el guardado 5"; return false; }
            std::vector<unsigned char> e1, e2;
            if (!w3dFileSystem::ReadFileBytes(f4, e1) || !w3dFileSystem::ReadFileBytes(f5, e2)) { err = "arm2dsave: no pude releer los .w3d multi"; return false; }
            W3dNormalizeProj(e2, f4, f5);
            bool equalM = (e1.size() == e2.size() && (e1.empty() || memcmp(&e1[0], &e2[0], e1.size()) == 0));
            printf("      [arm2dsave] multi: round-trip byte a byte con 2 armatures y activo=1: %s (%d vs %d bytes)\n",
                   equalM?"OK":"MAL", (int)e1.size(), (int)e2.size());
            if (!equalM) ok = false;

            // ---- MIGRACION: se degrada el JSON de f4 al FORMATO VIEJO (el primer rig suelto en
            //      "armature2d"/"anims2d"/"anim2dActiva", sin "armatures2d" ni "armature2dActive").
            //      El .w3d es JSON plano y referencia el .glb por ruta RELATIVA, asi que escribir el
            //      archivo degradado en la MISMA carpeta lo deja abrible.
            struct JBlock {   // recortes de JSON por conteo de llaves/corchetes (respeta strings)
                static size_t Close(const std::string& s, size_t start) {
                    if (start >= s.size()) return std::string::npos;
                    char ab = s[start], ce = (ab == '[') ? ']' : '}';
                    int prof = 0; bool str = false;
                    for (size_t i = start; i < s.size(); i++) {
                        char c = s[i];
                        if (str) { if (c == '\\') i++; else if (c == '"') str = false; continue; }
                        if (c == '"') { str = true; continue; }
                        if (c == ab) prof++;
                        else if (c == ce) { prof--; if (prof == 0) return i; }
                    }
                    return std::string::npos;
                }
                static std::string Arr(const std::string& s, size_t start, size_t end, const char* k) {
                    std::string key = std::string("\"") + k + "\":";
                    size_t p = s.find(key, start);
                    if (p == std::string::npos || p > end) return std::string();
                    size_t b = s.find('[', p + key.size());
                    if (b == std::string::npos || b > end) return std::string();
                    size_t e = Close(s, b);
                    if (e == std::string::npos) return std::string();
                    return s.substr(b, e - b + 1);
                }
            };
            std::string js;   // el .w3d es un CONTENEDOR: su "texto" es project.json
            if (!QsReadText(f4, js) || js.empty()) { err = "arm2dsave: no pude leer el .w3d multi"; return false; }
            size_t pArr = js.find("\"armatures2d\":");
            size_t bArr = (pArr == std::string::npos) ? std::string::npos : js.find('[', pArr);
            size_t eArr = (bArr == std::string::npos) ? std::string::npos : JBlock::Close(js, bArr);
            size_t o1 = (bArr == std::string::npos) ? std::string::npos : js.find('{', bArr);
            size_t o2 = (o1 == std::string::npos) ? std::string::npos : JBlock::Close(js, o1);
            if (eArr == std::string::npos || o2 == std::string::npos) { err = "arm2dsave: no encontre el bloque armatures2d"; return false; }
            std::string H = JBlock::Arr(js, o1, o2, "bones");
            std::string A = JBlock::Arr(js, o1, o2, "anims");
            if (H.empty()) { err = "arm2dsave: el bloque armatures2d no tiene huesos"; return false; }
            std::string old = "\"armature2d\": " + H;
            if (!A.empty()) old += ",\n        \"anims2d\": " + A + ",\n        \"activeAnim2d\": 0";
            std::string jsv = js.substr(0, pArr) + old + js.substr(eArr + 1);
            size_t pAct = jsv.find("\"activeArmature2d\":");   // no existe en el formato viejo
            if (pAct != std::string::npos) {
                size_t endL   = jsv.find('\n', pAct);            // fin de SU renglon (sin el salto)
                size_t startC = jsv.rfind(',', pAct);            // la coma que lo separa del bloque anterior
                if (startC != std::string::npos && endL != std::string::npos && endL > startC) {
                    // si el renglon terminaba en coma (hay mas claves despues) hay que DEJAR una
                    const bool continued = (jsv[endL - 1] == ',');
                    jsv.replace(startC, endL - startC, continued ? "," : "");
                }
            }
            bool gradient = (jsv.find("\"armatures2d\"") == std::string::npos &&
                              jsv.find("\"armature2d\"") != std::string::npos &&
                              jsv.find("\"anims2d\"") != std::string::npos);
            // el .w3d "viejo" hereda las entradas del multi (la malla sigue adentro)
            if (!QsWriteText(f6, jsv)) { err = "arm2dsave: no pude escribir el .w3d viejo"; return false; }
            RestartScene();
            OpenProjectNow(f6);
            Mesh* m6 = NULL;
            { struct L { static void rec(Object* o, Mesh** out){ if (!o) return;
                  if (o->getType()==ObjectType::mesh && o->name=="Rig2DMulti") *out=(Mesh*)o;
                  for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], out); } };
              L::rec(SceneCollection, &m6); }
            if (!m6) { err = "arm2dsave: no se recargo la malla del formato viejo"; return false; }
            // MIGRADO: un solo rig, en el indice 0, llamado "Armature 2D", con sus huesos y su clip
            bool migratesOk = (m6->armatures2d.size() == 1 && m6->armature2dActive == 0 &&
                            m6->armatures2d[0]->name == "Armature 2D" &&
                            m6->armatures2d[0]->bones.size() == 1 &&
                            m6->armatures2d[0]->anims.size() == 1 &&
                            m6->armatures2d[0]->anims[0]->name == "ClipCara" &&
                            m6->armatures2d[0]->anims[0]->endFrame == 10 &&
                            m6->Arm2DActiveAnim() == 0);
            printf("      [arm2dsave] migracion: archivo degradado=%s -> rigs=%d name='%s' clips=%d activo=%d %s\n",
                   gradient?"OK":"MAL", (int)m6->armatures2d.size(),
                   m6->armatures2d.empty()?"?":m6->armatures2d[0]->name.c_str(),
                   (int)m6->Arm2DAnims().size(), m6->Arm2DActiveAnim(), migratesOk?"OK":"MAL");
            if (!gradient || !migratesOk) ok = false;
            // y al re-guardar sale YA en el formato nuevo (el viejo se lee pero no se escribe)
            DeselectAll(); ActiveObj = NULL;
            if (!SaveW3D(f7)) { err = "arm2dsave: fallo el guardado 7"; return false; }
            std::vector<unsigned char> g7;
            if (!w3dFileSystem::ReadFileBytes(f7, g7) || g7.empty()) { err = "arm2dsave: no pude releer el .w3d migrado"; return false; }
            std::string js7((const char*)&g7[0], g7.size());
            bool rewritesNew = (js7.find("\"armatures2d\"") != std::string::npos &&
                                   js7.find("\"anims2d\"") == std::string::npos &&
                                   js7.find("\"activeAnim2d\"") == std::string::npos);
            printf("      [arm2dsave] migracion: re-guardado en formato NUEVO (sin anims2d/anim2dActiva)=%s\n",
                   rewritesNew?"OK":"MAL");
            if (!rewritesNew) ok = false;
        }
        if (!ok) { err = "arm2dsave: el round-trip de anims2d no cierra"; return false; }
        printf("      [arm2dsave] OK (anims2d va y vuelve por el .w3d byte a byte; 2 armatures con clips propios; migracion del formato viejo)\n");
        return true;
    }

    handled = false;
    return false;
}
