#include "edit/Proportional.h"
#include "ViewPorts/SpatialAnimation.h"
#include "ViewPorts/Pick3D.h"
#include "ViewPorts/W3dInput.h"
#include "ViewPorts/Gizmo.h"
#include "ViewPorts/PopUp/TransformRedoPanel.h"
#include "Helpers.h"
#include "ViewPorts/NumInput.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Editor2D.h"
#include "ViewPorts/TransformUI.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/objects/Rect2D.h"
#include "ViewPorts/UVEditor.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "animation/Armature2DAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool LayoutOpenBarMenu(ViewportBase* vp, int mx, int my);

bool ScriptTimelineCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "dopecovers") {
        struct C { const char* parent; const char* child; bool expected; };
        const C cases[] = {
            { "arm:rig/b3",  "arm:rig/b3",   true  },  // el hueso cubre sus propios canales (mismo ownerKey)
            { "arm:rig/b3",  "arm:rig/b30",  false },  // <- el bug: el hueso 3 se llevaba al 30
            { "arm:rig/b3",  "arm:rig/b31",  false },
            { "arm:rig",     "arm:rig/b3",   true  },  // el armature cubre a sus huesos
            { "arm:rig",     "arm:rig2/b1",  false },  // ...pero no a OTRO armature con nombre parecido
            { "obj:Cube",    "obj:Cube",     true  },
            { "obj:Cube",    "obj:Cube.001", false },  // <- el mismo bug con objetos
            { "",            "arm:rig/b7",   true  },  // el Summary cubre todo
        };
        int faults = 0;
        for (int i=0;i<8;i++){
            bool r = W3dScriptDopeCovers(cases[i].parent, cases[i].child);
            bool ok = (r == cases[i].expected);
            if (!ok) faults++;
            printf("      [dopecubre] '%s' cubre '%s' -> %s (esperado %s) %s\n",
                   cases[i].parent, cases[i].child, r?"si":"no", cases[i].expected?"si":"no", ok?"":"<-- MAL");
        }
        printf("      [dopecubre] %d/8 OK\n", 8-faults);
        if (faults){ err="dopecovers: el match de ownerKey esta mal"; return false; }
        return true;
    }
    // ---- dopewrap : al scale/rotar keyframes el cursor se ENVUELVE de un borde al otro del timeline para poder
    //      seguir sin quedarse sin pantalla. El transform NO puede enterarse del salto: usa un cursor VIRTUAL que
    //      acumula dx/dy (que CheckWarpMouseInViewport pone en 0 justo en el frame del salto).
    //      Se simula el recorrido del mouse SIN envolver y CON envolver: tienen que dar EXACTAMENTE lo mismo. ----
    if (cmd == "dopewrap") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        if (!channel){ err="dopewrap: sin canal con keyframes"; delete tl; return false; }
        std::string ck = channel->keyRow;

        // recorre 'pasos' de a 'paso' px hacia la derecha. envolver=true -> el cursor real salta al borde opuesto
        // cada vez que se pasa (y ahi dx=0, que es lo que hace el warp de verdad).
        struct S {
            // la curva viva de la fila 'ck' (para poder guardarla y restaurarla entre corridas)
            static AnimProperty* curve(Timeline* tl, const std::string& ck){
                for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].keyRow==ck) return tl->RowCurve(tl->dopeRows[i]);
                return NULL;
            }
            // TODAS las curvas: el pivote del escalado se calcula sobre la seleccion ENTERA (18 canales), asi que
            // restaurar solo la que se mira dejaria las otras movidas y el pivote saldria distinto.
            static void save(Timeline* tl, std::vector<std::vector<keyFrame> >& out){
                out.clear();
                for (size_t i=0;i<tl->dopeRows.size();i++){
                    AnimProperty* p = tl->RowCurve(tl->dopeRows[i]);
                    if (p) out.push_back(p->keyframes);
                }
            }
            static void restore(Timeline* tl, const std::vector<std::vector<keyFrame> >& in){
                size_t k = 0;
                for (size_t i=0;i<tl->dopeRows.size() && k<in.size();i++){
                    AnimProperty* p = tl->RowCurve(tl->dopeRows[i]);
                    if (p) p->keyframes = in[k++];
                }
            }
            static std::vector<int> run(Timeline* tl, const std::string& ck, int mode, int steps, int step, bool wrap){
                tl->BuildDopeRows(); tl->DopeSelectAll();
                tl->lastMx = tl->x + 500; tl->lastMy = tl->y + 150;
                tl->DopeMoveStart(mode);
                int mx = tl->lastMx, my = tl->lastMy;
                int borderRight = tl->x + tl->width - 2;
                tl->event_mouse_motion(mx, my);        // 1er motion: ignora el delta viejo (arranca en cero)
                for (int i=0;i<steps;i++){
                    int nx = mx + step;
                    bool jump = wrap && nx >= borderRight;
                    if (jump){
                        // el warp de verdad: el cursor real vuelve al otro borde y dx queda en 0 ese frame
                        dx = 0; dy = 0;
                        mx = tl->x + 2;
                        tl->event_mouse_motion(mx, my);
                        // ...y el proximo motion ya lleva el delta normal
                        dx = step; dy = 0; mx += step;
                        tl->event_mouse_motion(mx, my);
                    } else {
                        dx = step; dy = 0; mx = nx;
                        tl->event_mouse_motion(mx, my);
                    }
                }
                std::string txt = tl->DopeTextTransform();
                tl->DopeMoveConfirm();
                tl->BuildDopeRows();
                std::vector<int> fr;
                for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].keyRow==ck){
                    fr = tl->dopeRows[i].keys; break; }
                printf("         %-9s %s -> %s\n", wrap?"CON warp":"sin warp", txt.c_str(), "");
                return fr;
            }
        };
        // ---- El transform NO puede arrastrar la distancia que hoveraste desde el ultimo click ----
        // lastMouseX/Y globales solo los refrescan el CLICK y CheckWarpMouseInViewport; hoverando no corre ninguno.
        // Si al apretar 'g' no se sincronizan, el primer dx que calcula CheckWarp es (donde estas - ULTIMO CLICK) y
        // el cursor virtual se lo come: el transform arranca corrido esa distancia ENTERA, y para siempre.
        {
            std::vector<std::vector<keyFrame> > pre; S::save(tl, pre);
            tl->BuildDopeRows(); tl->DopeSelectAll();
            lastMouseX = (float)(tl->x + 100);      // el ultimo CLICK quedo lejos...
            lastMouseY = (float)(tl->y + 150);
            tl->lastMx = tl->x + 600;               // ...y el mouse hoveo hasta aca (500px a la derecha)
            tl->lastMy = tl->y + 150;
            tl->DopeMoveStart(Timeline::DOPE_MOV);
            // dos motions SIN mover el mouse: si el arranque se contamina, el 2do se come los 500px
            dx = 0; dy = 0;
            tl->event_mouse_motion(tl->x + 600, tl->y + 150);
            dx = (int)((float)(tl->x + 600) - lastMouseX); dy = 0;   // lo que calcularia CheckWarp si no se sincroniza
            tl->event_mouse_motion(tl->x + 600, tl->y + 150);
            std::string txt = tl->DopeTextTransform();
            tl->DopeMoveCancel();
            S::restore(tl, pre);
            printf("      [dopewrap] 'g' tras hoverear 500px desde el ultimo click, sin mover: %s\n", txt.c_str());
            char zero[96]; snprintf(zero, sizeof zero, T("Move: %d frames"), 0);   // (el texto sale en el idioma del sistema)
            printf("         tiene que decir 0 frames (si dice ~43 se comio el hover) -> %s\n",
                   (txt.find(zero) != std::string::npos) ? "OK" : "SE COMIO EL HOVER!");
            if (txt.find(zero) == std::string::npos){
                err="dopewrap: el transform arranca corrido por la distancia hovereada"; delete tl; return false;
            }
        }

        // OJO: cada corrida CONFIRMA y deja la curva movida -> hay que restaurarla, o la 2da arranca desde el
        // resultado de la 1ra y "difieren" por eso y no por el warp.
        AnimProperty* ap = S::curve(tl, ck);
        if (!ap){ err="dopewrap: no resolvio la curva"; delete tl; return false; }
        std::vector<std::vector<keyFrame> > base; S::save(tl, base);

        // el recorrido es MAS LARGO que el viewport a proposito: sin envolver te quedarias sin pantalla
        printf("      [dopewrap] MOVER: 40 pasos de 30px (1200px) en un timeline de %dpx de ancho\n", tl->width);
        std::vector<int> a = S::run(tl, ck, Timeline::DOPE_MOV, 40, 30, false);
        S::restore(tl, base);                                  // volver al estado inicial (TODAS las curvas)
        std::vector<int> b = S::run(tl, ck, Timeline::DOPE_MOV, 40, 30, true);
        S::restore(tl, base);
        bool ok1 = (a.size()==b.size() && !a.empty());
        for (size_t i=0;i<a.size() && ok1;i++) if (a[i]!=b[i]) ok1=false;
        printf("         primer/ultimo frame: sin warp [%d..%d] | CON warp [%d..%d] -> %s\n",
               a.empty()?0:a[0], a.empty()?0:a[a.size()-1], b.empty()?0:b[0], b.empty()?0:b[b.size()-1],
               ok1?"IDENTICO OK (el salto del cursor no se ve)":"DISTINTOS!");
        printf("      [dopewrap] ESCALAR: idem\n");
        std::vector<int> c = S::run(tl, ck, Timeline::DOPE_ESC, 40, 30, false);
        S::restore(tl, base);
        std::vector<int> d = S::run(tl, ck, Timeline::DOPE_ESC, 40, 30, true);
        S::restore(tl, base);
        bool ok2 = (c.size()==d.size() && !c.empty());
        for (size_t i=0;i<c.size() && ok2;i++) if (c[i]!=d[i]) ok2=false;
        printf("         primer/ultimo frame: sin warp [%d..%d] | CON warp [%d..%d] -> %s\n",
               c.empty()?0:c[0], c.empty()?0:c[c.size()-1], d.empty()?0:d[0], d.empty()?0:d[d.size()-1],
               ok2?"IDENTICO OK":"DISTINTOS!");
        delete tl;
        if (!ok1 || !ok2){ err="dopewrap: el warp cambia el resultado del transform"; return false; }
        return true;
    }
    // ---- handletest : los 5 tipos de handle y el transform de handles (r/s sobre UN solo keyframe). ----
    if (cmd == "handletest") {
        // curva en pico: 0 -> 10 -> 0. Es la que muestra la diferencia entre Automatic y Auto Clamped.
        AnimProperty ap; ap.Property = AnimPosition; ap.component = AnimX;
        SetKeyCurve(ap, 0, 0.0f); SetKeyCurve(ap, 10, 10.0f); SetKeyCurve(ap, 20, 0.0f);
        struct S { static void type(AnimProperty& ap, int t, const char* name){
            for (size_t i=0;i<ap.keyframes.size();i++){ ap.keyframes[i].Interpolation = KfBezier;
                ap.keyframes[i].handleType = t; }
            float mx = -1e9f;
            for (int f=0; f<=20; f++){ float v = ap.EvalF((float)f,0); if (v>mx) mx=v; }
            printf("      [handletest] %-13s f=5,10,15 -> %6.3f %6.3f %6.3f   maximo=%.3f\n", name,
                   ap.EvalF(5,0), ap.EvalF(10,0), ap.EvalF(15,0), mx);
        } };
        S::type(ap, HVector,      "Vector");
        S::type(ap, HAuto,        "Automatic");
        S::type(ap, HAutoClamped, "Auto Clamped");
        // VECTOR tiene que dar lo MISMO que lineal: los handles apuntan al vecino -> el tramo sale recto
        for (size_t i=0;i<ap.keyframes.size();i++) ap.keyframes[i].handleType = HVector;
        float vb = ap.EvalF(5,0);
        for (size_t i=0;i<ap.keyframes.size();i++) ap.keyframes[i].Interpolation = KfLinear;
        float vl = ap.EvalF(5,0);
        printf("         Vector=%.4f vs Linear=%.4f -> %s\n", vb, vl,
               (fabsf(vb-vl)<1e-3f)?"IGUAL OK (vector = recta)":"DIFIEREN!");
        // AUTO CLAMPED no puede pasarse del valor del keyframe (10); AUTOMATIC en este pico tampoco sobrepica,
        // asi que se prueba con un pico ASIMETRICO, que es donde Automatic si se pasa.
        // Pico ASIMETRICO y filoso: el keyframe de 10 tiene los dos vecinos abajo (es un maximo local) pero uno
        // muy cerca. Ahi Automatic apunta el handle hacia arriba y la curva SE PASA de 10; Auto Clamped lo aplana.
        // Se muestrea fino (0.05) porque el sobrepico cae ENTRE frames enteros.
        AnimProperty pk; pk.Property = AnimPosition; pk.component = AnimX;
        SetKeyCurve(pk, 0, 0.0f); SetKeyCurve(pk, 10, 10.0f); SetKeyCurve(pk, 11, 9.9f); SetKeyCurve(pk, 20, 0.0f);
        struct P { static float peak(AnimProperty& p, int t){
            for (size_t i=0;i<p.keyframes.size();i++){ p.keyframes[i].Interpolation = KfBezier; p.keyframes[i].handleType = t; }
            float mx=-1e9f; for (float f=0.0f; f<=20.0f; f+=0.05f){ float v=p.EvalF(f,0); if (v>mx) mx=v; } return mx;
        } };
        float pAuto = P::peak(pk, HAuto), pClamp = P::peak(pk, HAutoClamped);
        printf("         pico filoso (el keyframe mas alto vale 10): Automatic llega a %.4f (se pasa %.4f) | Auto Clamped a %.4f\n",
               pAuto, pAuto-10.0f, pClamp);
        printf("         -> Automatic SE PASA: %s | Auto Clamped NO se pasa: %s\n",
               (pAuto > 10.0f + 1e-3f)?"si (es lo esperado)":"no (el caso no lo dispara)",
               (pClamp <= 10.0f + 1e-3f)?"OK":"SE PASO!");

        // ---- ROTAR / ESCALAR los handles de UN solo keyframe ----
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        if (channel){
            AnimProperty* c = tl->RowCurve(*channel);
            const int idx = 1;
            int f0 = c->keyframes[idx].frame;
            float vf0 = c->keyframes[idx].value;
            // seleccionar SOLO ese keyframe (por el camino real: click) y ponerlo bezier
            // Hay 18 canales encimados cerca del valor 0: un click ahi elige el keyframe MAS CERCANO, que no tiene
            // por que ser el de esta curva. Se centra la vista en el valor del keyframe buscado y se estira el eje
            // vertical, asi los de las otras curvas quedan lejos y el click es inequivoco.
            tl->viewCenterV = vf0; tl->pxPerUnit = 20000.0f;
            tl->DopeSelectNone();
            bool sel1 = tl->CurveClickStrip((int)(tl->x + tl->FrameToX((float)f0)), (int)(tl->y + tl->ValueToY(vf0)));
            tl->SetInterpolationSel(KfBezier);
            tl->SetHandleTypeSel(HAligned);
            printf("         keyframe f=%d seleccionado=%s interp=%d tipoHandle=%d out=(%.4f,%.4f)\n",
                   f0, sel1?"si":"NO", c->keyframes[idx].Interpolation, c->keyframes[idx].handleType,
                   c->keyframes[idx].outDF, c->keyframes[idx].outDV);
            float oDF0 = c->keyframes[idx].outDF, oDV0 = c->keyframes[idx].outDV;
            float L0 = sqrtf(oDF0*oDF0*tl->pxPerFrame*tl->pxPerFrame + oDV0*oDV0*tl->pxPerUnit*tl->pxPerUnit);
            // ESCALAR x2: la DISTANCIA del handle se duplica
            tl->lastMx = tl->x + 500; tl->lastMy = tl->y + 150;
            tl->DopeMoveStart(Timeline::DOPE_ESC);
            for (const char* p="2"; *p; ++p) NumInputChar(*p);
            tl->DopeMoveConfirm();
            float oDF1 = c->keyframes[idx].outDF, oDV1 = c->keyframes[idx].outDV;
            float L1 = sqrtf(oDF1*oDF1*tl->pxPerFrame*tl->pxPerFrame + oDV1*oDV1*tl->pxPerUnit*tl->pxPerUnit);
            printf("         ESCALAR x2 el handle de un keyframe solo: largo %.2fpx -> %.2fpx (razon %.3f) -> %s\n",
                   L0, L1, L0>1e-6f?L1/L0:0.0f, (L0>1e-6f && fabsf(L1/L0 - 2.0f)<0.05f)?"OK":"MAL");
            printf("         el keyframe NO se movio: f=%d val=%.4f -> %s\n", c->keyframes[idx].frame, c->keyframes[idx].value,
                   (c->keyframes[idx].frame==f0 && fabsf(c->keyframes[idx].value-vf0)<1e-5f)?"OK":"SE MOVIO!");
            // ROTAR 180: el handle se da vuelta (pero el tiempo lo frena para que x siga siendo monotono)
            float aDF0 = c->keyframes[idx].inDF, aDV0 = c->keyframes[idx].inDV;
            tl->DopeMoveStart(Timeline::DOPE_ROT);
            for (const char* p="180"; *p; ++p) NumInputChar(*p);
            printf("         %s\n", tl->DopeTextTransform().c_str());
            tl->DopeMoveConfirm();
            printf("         ROTAR 180 el handle de ENTRADA: dV %.3f -> %.3f -> %s\n", aDV0, c->keyframes[idx].inDV,
                   (fabsf(c->keyframes[idx].inDV + aDV0) < 0.01f*(1.0f+fabsf(aDV0)))?"se dio vuelta OK":"?");
        }
        delete tl; return true;
    }
    // ---- objbezier : REPRO del crash. Animacion de OBJETO (mover un cubo y keyframearlo), modo curvas, y ponerle
    //      Bezier a los keyframes (lo que hace 't' -> Bezier). La animacion de objeto NO pasa por el mismo camino
    //      que la de armature. ----
    if (cmd == "objbezier") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        printf("      [objbezier] filas del dope sheet = %d\n", (int)tl->dopeRows.size());
        if (tl->dopeRows.empty()){ err="objbezier: sin filas (corre objkeytest antes)"; delete tl; return false; }
        tl->DopeSelectAll();
        printf("      [objbezier] poniendo Bezier a todo lo seleccionado...\n");
        tl->SetInterpolationSel(KfBezier);
        printf("      [objbezier] interpolacion aplicada OK\n");
        // evaluar la animacion (lo que hace el playback) y dibujar el trazo: aca es donde revienta si algo esta mal
        ApplyAnimationObjects();
        printf("      [objbezier] AplicarAnimacionObjetos OK\n");
        long long v = tl->CurveStrokeCost();
        printf("      [objbezier] trazo de las curvas OK (%lld vertices)\n", v);
        // y el handle type, que es lo otro que toca 'v'
        tl->SetHandleTypeSel(HAligned);
        ApplyAnimationObjects();
        printf("      [objbezier] Handle Type OK\n");

        // ---- EL CRASH DE VERDAD: por el camino REAL del menu. 't' abre Interpolation Mode SOLO (sin haber
        //      abierto nunca el menu Key), y al elegir un item Click() ya cierra el menu -> OpenMenu = NULL.
        //      Si la accion compara OpenMenu contra un menu que TAMBIEN es NULL, "NULL == NULL" da true y
        //      llama Close() sobre NULL. Se simula igual que LayoutMenuDragRelease: Click + action. ----
        struct M {
            static bool pick(PopupMenu* m, int row){        // click en la fila N, como lo calcula PopupMenu::Click
                int oy = m->title.empty() ? 0 : (RowHeightGS + gapGS);
                int my = m->y + borderGS + oy + row*(RowHeightGS + gapGS) + 1;
                int mx = m->x + m->width/2;
                int id = m->Click(mx, my);
                if (id >= 0 && m->action) m->action(id);       // <-- aca crasheaba
                return id >= 0;
            }
        };
        tl->DopeSelectAll();
        tl->OpenMenuInterp(100, 100);
        printf("      [objbezier] 't' abrio Interpolation Mode (menu Key nunca abierto)\n");
        if (!OpenMenu){ err="objbezier: el menu no quedo abierto"; delete tl; return false; }
        bool ok = M::pick(OpenMenu, 2);                   // fila 2 = Bezier
        printf("      [objbezier] elegido 'Bezier' desde el menu -> %s (si llegaste aca, no crasheo)\n",
               ok?"OK":"no se eligio nada");
        // y ahora el de Handle Type ('v'), por las dudas
        tl->OpenMenuHandle(100, 100);
        if (OpenMenu) M::pick(OpenMenu, 4);            // fila 4 = Auto Clamped
        printf("      [objbezier] elegido 'Auto Clamped' desde el menu 'v' -> OK\n");
        ApplyAnimationObjects();
        delete tl; return true;
    }

    // ---- autokeytest : AUTO KEY. Lo central: guardar SOLO los canales que CAMBIARON. Si solo se rota en X, tiene
    //      que quedar UN keyframe en "X Euler Rotation" y NADA en los otros 8 canales. ----
    if (cmd == "autokeytest") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n=st.back(); st.pop_back();
            if (n->getType()==ObjectType::mesh) o=n;
            for(size_t i=0;i<n->Childrens.size();i++) st.push_back(n->Childrens[i]); } }
        if (!o){ err="autokeytest: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);   // arrancar sin animacion

        struct S {
            // cuantos keyframes tiene cada canal del objeto
            static void dump(Object* o, const char* title){
                const char* nP[3] = {"X Location","Y Location","Z Location"};
                const char* nR[3] = {"X Euler Rotation","Y Euler Rotation","Z Euler Rotation"};
                const char* nS[3] = {"X Scale","Y Scale","Z Scale"};
                const char* const* names[3] = { nP, nR, nS };
                const int props[3] = { AnimPosition, AnimRotation, AnimScale };
                printf("         %s ->", title);
                bool something = false;
                for (size_t i=0;i<AnimationObjects.size();i++){
                    if (AnimationObjects[i].obj != o) continue;
                    for (int p=0;p<3;p++) for (int c=0;c<3;c++){
                        for (size_t q=0;q<AnimationObjects[i].Properties.size();q++){
                            AnimProperty& ap = AnimationObjects[i].Properties[q];
                            if (ap.Property!=props[p] || ap.component!=((c==0)?AnimX:(c==1)?AnimY:AnimZ)) continue;
                            if (ap.keyframes.empty()) continue;
                            printf(" %s(%d)", names[p][c], (int)ap.keyframes.size()); something = true;
                        }
                    }
                }
                if (!something) printf(" (nada)");
                printf("\n");
            }
            static int channels(Object* o){
                int n = 0;
                for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != o) continue;
                    for (size_t q=0;q<AnimationObjects[i].Properties.size();q++)
                        if (!AnimationObjects[i].Properties[q].keyframes.empty()) n++; }
                return n;
            }
            // simula un transform: snapshot -> cambiar -> confirmar (que es lo que llama al auto key)
            static void xform(Object* o){
                objectState.clear();
                SaveState st; st.obj=o; st.pos=o->pos; st.rot=o->Rot(); st.rotEuler=o->rotEuler;
                st.scale=o->scale; st.worldPos=o->pos;   // rotEuler tambien: el auto key se mide contra el
                objectState.push_back(st);
            }
        };

        // ---- AUTO KEY APAGADO: no tiene que guardar NADA ----
        AutoKeyOn = false;
        CurrentFrame = 1;
        S::xform(o);
        o->pos.x += 5.0f;
        AutoKeyObjects();
        printf("      [autokeytest] auto key APAGADO, movi en X: canales con keyframes=%d -> %s\n",
               S::channels(o), (S::channels(o)==0) ? "no guardo nada OK" : "GUARDO CON AUTOKEY APAGADO!");
        if (S::channels(o) != 0){ err="autokeytest: guardo con auto key apagado"; return false; }

        // ---- AUTO KEY PRENDIDO: solo el canal que cambio ----
        AutoKeyOn = true;
        RemoveAnimations(*o);
        CurrentFrame = 1;
        S::xform(o);
        o->pos.x += 5.0f;                       // SOLO position X
        int n1 = AutoKeyObjects();
        printf("      [autokeytest] movi SOLO en X: guardo %d canal(es)\n", n1);
        S::dump(o, "channels");
        bool ok1 = (n1 == 1 && S::channels(o) == 1);
        printf("         -> %s\n", ok1 ? "SOLO X Location OK" : "MAL (guardo canales que no cambiaron)");
        if (!ok1){ err="autokeytest: no guardo solo el canal que cambio"; return false; }

        // ---- otro frame, SOLO rotacion X: no puede tocar los canales de position ----
        CurrentFrame = 20;
        S::xform(o);
        // FromAxisAngle es ESTATICA y toma GRADOS (llamarla como metodo de instancia compila pero descarta el
        // resultado -> el quaternion quedaba identidad y no rotaba nada)
        { Quaternion qx = Quaternion::FromAxisAngle(Vector3(1,0,0), 30.0f); o->SetRot(qx * o->Rot()); }
        int n2 = AutoKeyObjects();
        printf("      [autokeytest] frame 20, rote SOLO en X: guardo %d canal(es)\n", n2);
        S::dump(o, "channels");
        // X Location sigue con 1 solo keyframe (el del frame 1): la rotacion no lo tiene que tocar
        int kfLocX = 0;
        for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q=0;q<AnimationObjects[i].Properties.size();q++){
                AnimProperty& ap = AnimationObjects[i].Properties[q];
                if (ap.Property==AnimPosition && ap.component==AnimX) kfLocX = (int)ap.keyframes.size(); } }
        printf("         X Location sigue con %d keyframe(s) (esperado 1: la rotacion no lo toca) -> %s\n",
               kfLocX, (kfLocX==1) ? "OK" : "MAL");
        if (kfLocX != 1){ err="autokeytest: la rotacion ensucio los canales de position"; return false; }

        // ---- transform que NO cambia nada: no guarda ----
        int before = S::channels(o);
        CurrentFrame = 30;
        S::xform(o);
        int n3 = AutoKeyObjects();     // sin tocar nada
        printf("      [autokeytest] confirmar SIN cambiar nada: guardo %d canal(es) -> %s\n",
               n3, (n3==0 && S::channels(o)==before) ? "no ensucia OK" : "GUARDO DE GEDE!");
        if (n3 != 0){ err="autokeytest: guardo sin que cambiara nada"; return false; }
        AutoKeyOn = false;
        objectState.clear();
        return true;
    }
    // ---- autoframetest : AUTO FRAME (View > Auto frame, prendido por defecto). Clickear una fila del panel tiene
    //      que elegir TODA su curva y encuadrarla sola, sin apretar numpad '.'. Apagado, la vista no se mueve. ----
    if (cmd == "autoframetest") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ err="autoframetest: sin filas"; delete tl; return false; }
        // el menu View: Frame Selected + el checkbox Auto frame
        tl->OpenMenuView(100, 100);
        PopupMenu* m = OpenMenu;
        if (!m){ err="autoframetest: el menu View no abrio"; delete tl; return false; }
        printf("      [autoframetest] menu 'View':\n");
        // OJO: el menu tiene VARIOS checkbox (Show Panel, Auto frame, Solo vertices seleccionados). Se busca el de
        // Auto frame POR SU TEXTO, no "el ultimo checkbox": agregar una opcion nueva no puede romper este test.
        bool hasCheck = false; bool* state = NULL; bool* onlySel = NULL;
        for (size_t i=0;i<m->items.size();i++){
            printf("         %-16s %s\n", m->items[i]->text.c_str(),
                   m->items[i]->checkbox ? (*m->items[i]->checkbox ? "[x] checkbox" : "[ ] checkbox") : "");
            if (!m->items[i]->checkbox) continue;
            hasCheck = true;
            if (m->items[i]->text == T("Auto frame"))              state  = m->items[i]->checkbox;
            if (m->items[i]->text == T("Only selected vertices"))  onlySel = m->items[i]->checkbox;
        }
        if (!hasCheck || !state){ err="autoframetest: no esta el checkbox 'Auto frame' en View"; delete tl; return false; }
        // el toggle "Solo vertices seleccionados" vive en el MISMO menu (dope y curvas) y arranca APAGADO
        printf("      [autoframetest] toggle 'Solo vertices seleccionados': %s -> %s\n",
               onlySel ? (*onlySel ? "PRENDIDO" : "off") : "NO ESTA",
               (onlySel && !*onlySel) ? "OK" : "MAL");
        if (!onlySel || *onlySel){ err="autoframetest: el toggle de vertices seleccionados falta o no arranca apagado"; delete tl; return false; }
        printf("      [autoframetest] Auto frame por defecto: %s -> %s\n",
               *state ? "PRENDIDO" : "off", *state ? "OK" : "MAL (tiene que venir prendido)");
        if (!*state){ err="autoframetest: Auto frame no viene prendido"; delete tl; return false; }
        m->Close();

        // buscar la fila de un CANAL y clickearla (el camino real)
        int row = -1;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=2){ row=(int)i; break; }
        if (row < 0){ err="autoframetest: sin canal"; delete tl; return false; }
        std::string name = tl->dopeRows[row].name;

        struct S {
            static void clickRow(Timeline* tl, int row){
                int fy = tl->stripY + row*tl->rowH + tl->PosY + tl->rowH/2;
                tl->DopeClickPanel(tl->x + tl->panelW/2, tl->y + fy);   // en el NOMBRE (no en la flecha ni el ojo)
            }
        };

        // ---- PRENDIDO: elige la curva Y encuadra ----
        tl->DopeSelectNone();
        tl->viewStartF = -500.0f; tl->pxPerFrame = 1.0f;   // vista lejos y desencuadrada
        float vs0 = tl->viewStartF, px0 = tl->pxPerFrame;
        S::clickRow(tl, row);
        int sel = 0, mn, mx;
        bool hasRange = tl->DopeSelectionRange(mn, mx);
        for (size_t i=0;i<tl->dopeRows.size();i++){} // (la seleccion se cuenta por el rango)
        printf("      [autoframetest] click en '%s' con Auto frame PRENDIDO:\n", name.c_str());
        printf("         curva elegida: %s (keyframes %d..%d)\n", hasRange?"si":"NO", hasRange?mn:0, hasRange?mx:0);
        printf("         vista: viewStartF %.1f -> %.1f | pxPerFrame %.2f -> %.2f -> %s\n",
               vs0, tl->viewStartF, px0, tl->pxPerFrame,
               (tl->viewStartF != vs0 || tl->pxPerFrame != px0) ? "ENCUADRO SOLO OK" : "no encuadro!");
        if (!hasRange){ err="autoframetest: el click no eligio la curva"; delete tl; return false; }
        bool framed = (tl->viewStartF != vs0 || tl->pxPerFrame != px0);
        if (!framed){ err="autoframetest: no encuadro con Auto frame prendido"; delete tl; return false; }
        // el 1er keyframe tiene que quedar DENTRO del strip (eso es "estar encuadrado")
        float xa = tl->FrameToX((float)mn), xb = tl->FrameToX((float)mx);
        printf("         1er keyframe en x=%.1f, ultimo en x=%.1f (strip=[%d..%d]) -> %s\n",
               xa, xb, tl->panelW, tl->width,
               (xa >= tl->panelW && xb <= tl->width) ? "los dos ENTRAN OK" : "quedaron fuera!");

        // ---- APAGADO: elige la curva pero NO mueve la vista ----
        *state = false;
        tl->DopeSelectNone();
        tl->viewStartF = -500.0f; tl->pxPerFrame = 1.0f;
        vs0 = tl->viewStartF; px0 = tl->pxPerFrame;
        S::clickRow(tl, row);
        bool hasRange2 = tl->DopeSelectionRange(mn, mx);
        printf("      [autoframetest] click con Auto frame APAGADO: curva elegida=%s | vista quieta=%s -> %s\n",
               hasRange2?"si":"no",
               (tl->viewStartF == vs0 && tl->pxPerFrame == px0) ? "si" : "NO",
               (hasRange2 && tl->viewStartF == vs0 && tl->pxPerFrame == px0) ? "OK" : "MAL");
        if (!(hasRange2 && tl->viewStartF == vs0 && tl->pxPerFrame == px0)){
            err="autoframetest: apagado no se porta bien"; delete tl; return false; }
        *state = true;   // dejarlo como estaba (default)
        (void)sel;
        delete tl; return true;
    }

    // ---- trailtest : MOTION TRAIL. Solo POSICION. Con keyframes en el frame 1 y el 20, el trail tiene que tener
    //      UN punto por frame (20) pero solo DOS keyframes marcados: contando los tramos claro/oscuro se sabe
    //      cuantos frames hay entre uno y otro. ----
    if (cmd == "trailtest") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="trailtest: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);

        std::vector<Vector3> pts; std::vector<int> keys; int from, until;
        // ---- sin animacion: no hay trail ----
        printf("      [trailtest] objeto SIN animacion -> trail: %s\n",
               MotionTrailOf(o, pts, keys, from, until) ? "hay (MAL)" : "no hay OK");
        if (MotionTrailOf(o, pts, keys, from, until)){ err="trailtest: dio trail sin animacion"; return false; }

        // ---- el caso reportado: keyframes en el frame 1 y el 20 ----
        CurrentFrame = 1;  o->pos = Vector3(0,0,0);   InsertKeyframeObject();
        CurrentFrame = 20; o->pos = Vector3(19,0,0);  InsertKeyframeObject();
        if (!MotionTrailOf(o, pts, keys, from, until)){ err="trailtest: no dio trail"; return false; }
        printf("      [trailtest] keyframes en 1 y 20 -> rango [%d..%d] | puntos del camino=%d | keyframes marcados=%d\n",
               from, until, (int)pts.size(), (int)keys.size());
        bool okPts = ((int)pts.size() == 20);   // un punto por FRAME (1..20)
        bool okKf  = ((int)keys.size() == 2);   // pero SOLO 2 keyframes
        printf("         un punto por frame (20): %s | solo 2 keyframes marcados: %s\n",
               okPts?"OK":"MAL", okKf?"OK":"MAL");
        // los tramos: 19 (uno por par de frames) -> alternando claro/oscuro se cuentan los frames
        printf("         tramos de la linea = %d (alternan claro/oscuro: contarlos dice cuantos frames hay)\n",
               (int)pts.size()-1);
        // la curva es LINEAL entre 0 y 19 -> el punto del frame 10 tiene que estar en x=9
        printf("         frame 1 en x=%.2f | frame 10 en x=%.2f (esperado 9) | frame 20 en x=%.2f\n",
               pts[0].x, pts[9].x, pts[19].x);
        bool okInterp = (fabsf(pts[0].x - 0.0f) < 1e-3f && fabsf(pts[9].x - 9.0f) < 1e-3f &&
                         fabsf(pts[19].x - 19.0f) < 1e-3f);
        printf("         el camino sigue la curva: %s\n", okInterp?"OK":"MAL");

        // ---- SOLO POSICION: rotar/scale no genera trail ----
        RemoveAnimations(*o);
        AnimationObject* pao = NULL;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj==o){ pao=&AnimationObjects[i]; break; }
        if (!pao){ AnimationObject nv; nv.obj=o; nv.FirstKeyFrame=0; nv.LastKeyFrame=0;
                   AnimationObjects.push_back(nv); pao=&AnimationObjects[AnimationObjects.size()-1]; }
        SetKeyCurve(ListProperty(pao->Properties, AnimRotation, AnimZ), 1, 0.0f);
        SetKeyCurve(ListProperty(pao->Properties, AnimRotation, AnimZ), 20, 90.0f);
        bool onlyRot = MotionTrailOf(o, pts, keys, from, until);
        printf("      [trailtest] objeto con SOLO rotacion animada -> trail: %s\n",
               onlyRot ? "hay (MAL: el trail es de POSICION)" : "no hay OK");

        if (!okPts || !okKf || !okInterp || onlyRot){ err="trailtest: el trail no se porta bien"; return false; }
        return true;
    }
    // ---- animmenu : el menu "Animation" de la barra del viewport 3D tiene que ABRIRSE al clickear su boton.
    //      Se va por el camino REAL (LayoutOpenBarMenu con las coords del boton), que es el que estaba roto:
    //      la rama del menu habia quedado ANIDADA adentro del Contains de "Object" -> pedia el cursor sobre los
    //      dos botones a la vez y no abria nunca. ----
    if (cmd == "animmenu") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="animmenu: sin malla"; return false; }
        // El viewport se crea ACA: en headless no hay ninguno. Render() es GL puro, asi que no se llama; lo que se
        // testea es el RUTEO del click (que es lo que estaba roto: la rama del menu habia quedado anidada adentro
        // del Contains de "Object"). El boton se posiciona a mano, como lo hace la barra al dibujarse.
        Viewport3D* vp = new Viewport3D();
        vp->Resize(900, 600);
        InteractionMode = ObjectMode;
        ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        Button* bAnim = BarRoleBtn(vp->BarButtons, BR_Animation);
        if (!bAnim){ err="animmenu: no existe el boton Animation en la barra"; delete vp; return false; }
        printf("      [animmenu] el boton 'Animation' existe en la barra (rol=%d)\n", bAnim->role);
        bAnim->visible = true; bAnim->sx = 200; bAnim->sy = 10; bAnim->width = 80; bAnim->height = 20;
        bool okNo = true;

        if (OpenMenu) OpenMenu->Close();
        // el camino REAL: click en el CENTRO del boton
        bool opened = LayoutOpenBarMenu(vp, bAnim->sx + bAnim->width/2, bAnim->sy + bAnim->height/2);
        printf("      [animmenu] click en el boton -> LayoutAbrirMenuDeBarra=%s | MenuAbierto=%s\n",
               opened?"true":"false",
               (OpenMenu == MenuAnimation) ? "el menu Animation OK" : (OpenMenu ? "OTRO menu!" : "NINGUNO"));
        bool okOpens = (opened && OpenMenu == MenuAnimation);
        if (okOpens){
            printf("      [animmenu] items:\n");
            for (size_t i=0;i<MenuAnimation->items.size();i++)
                printf("         %-16s %s\n", MenuAnimation->items[i]->text.c_str(),
                       MenuAnimation->items[i]->checkbox ? (*MenuAnimation->items[i]->checkbox?"[x]":"[ ]") : "");
        }
        if (OpenMenu) OpenMenu->Close();

        // ---- y el boton "Object" sigue abriendo SU menu (el nuevo no lo tapo) ----
        Button* bObj = BarRoleBtn(vp->BarButtons, BR_Object);
        bool okObj = false;
        if (bObj){
            bObj->visible = true; bObj->sx = 300; bObj->sy = 10; bObj->width = 60; bObj->height = 20;
            LayoutOpenBarMenu(vp, bObj->sx + bObj->width/2, bObj->sy + bObj->height/2);
            okObj = (OpenMenu == MenuObject);
            printf("      [animmenu] el boton 'Object' sigue abriendo SU menu: %s\n", okObj ? "OK" : "SE ROMPIO!");
            if (OpenMenu) OpenMenu->Close();
        }
        delete vp;
        if (!okNo || !okOpens || !okObj){ err="animmenu: el menu Animation no se porta bien"; return false; }
        return true;
    }

    // ---- trailparent : el motion trail de un objeto EMPARENTADO a un padre ANIMADO. El trail es el camino en
    //      MUNDO, asi que en cada frame hay que usar el world del padre EN ESE FRAME. Antes se usaba su world
    //      ACTUAL -> el camino del hijo salia pegado a donde el padre esta AHORA, no a donde estaba. ----
    if (cmd == "trailparent") {
        // dos mallas: la 1ra es el padre, la 2da el hijo
        std::vector<Object*> ms;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) ms.push_back(n2);
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (ms.size() < 2){ err="trailparent: hacen falta 2 mallas"; return false; }
        Object* parent = ms[0]; Object* child = ms[1];
        RemoveAnimations(*parent); RemoveAnimations(*child);

        // emparentar de verdad
        // 'Parent ? Parent : SceneCollection': ver conshijo (un top-level nace con Parent NULL pero
        // vive en SceneCollection->Childrens; sin esto queda en DOS listas y se libera dos veces)
        { Object* previous = child->Parent ? child->Parent : SceneCollection;
          if (previous){ std::vector<Object*>& hs = previous->Childrens;
            for (size_t i=0;i<hs.size();i++) if (hs[i]==child){ hs.erase(hs.begin()+i); break; } } }
        child->Parent = parent; parent->Childrens.push_back(child);
        parent->pos = Vector3(0,0,0); parent->SetRot(Quaternion(1,0,0,0)); parent->scale = Vector3(1,1,1);
        child->SetRot(Quaternion(1,0,0,0)); child->scale = Vector3(1,1,1);

        struct S { static void key(Object* o, int f, Vector3 p){
            DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
            CurrentFrame=f; o->pos=p; InsertKeyframeObject(); } };

        // el PADRE se mueve en X: 0 -> 100 (frames 1..10). El HIJO queda quieto en su local (5,0,0).
        S::key(parent, 1,  Vector3(0,0,0));
        S::key(parent, 10, Vector3(100,0,0));
        S::key(child,  1,  Vector3(5,0,0));
        S::key(child,  10, Vector3(5,0,0));

        DeselectAll(); ActiveObj=child; child->Select(); ObjSelects.clear(); ObjSelects.push_back(child);
        std::vector<Vector3> pts; std::vector<int> keys; int from, until;
        if (!MotionTrailOf(child, pts, keys, from, until)){ err="trailparent: sin trail"; return false; }
        printf("      [trailparent] padre animado 0->100 en X | hijo quieto en su local (5,0,0)\n");
        printf("         trail del hijo (MUNDO): f1 x=%.2f | f5 x=%.2f | f10 x=%.2f\n",
               pts[0].x, pts[4].x, pts[9].x);
        // el hijo en MUNDO tiene que ARRASTRARSE con el padre: 5 -> 105
        bool ok = (fabsf(pts[0].x - 5.0f) < 1e-2f && fabsf(pts[9].x - 105.0f) < 1e-2f);
        printf("         esperado f1=5 y f10=105 (el hijo se mueve CON el padre) -> %s\n",
               ok ? "OK" : "MAL (esta usando el world ACTUAL del padre, no el del frame)");
        // ...y el del medio tiene que seguir la curva del padre, no quedarse quieto
        printf("         f5 = %.2f (esperado ~49.4: la curva del padre en el frame 5, + 5) -> %s\n",
               pts[4].x, (pts[4].x > 5.5f && pts[4].x < 104.5f) ? "sigue al padre OK" : "NO lo sigue!");
        bool okMiddle = (pts[4].x > 5.5f && pts[4].x < 104.5f);

        // limpiar: desemparentar
        for (size_t i=0;i<parent->Childrens.size();i++) if (parent->Childrens[i]==child){ parent->Childrens.erase(parent->Childrens.begin()+i); break; }
        child->Parent = NULL;
        if (!ok || !okMiddle){ err="trailparent: el trail no respeta al padre animado"; return false; }
        return true;
    }
    // ---- trailbone : MOTION TRAIL de un HUESO (Pose Mode). Reusa EvaluatePoseSkeleton, que PISA la pose viva:
    //      lo critico es que al salir el esqueleto quede EXACTAMENTE como estaba. ----
    if (cmd == "trailbone") {
        Armature* a = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !a){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::armature) a=(Armature*)n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!a){ err="trailbone: sin armature"; return false; }
        if (a->activeAnim < 0){ err="trailbone: sin clip activo (corre skinbbox antes)"; return false; }

        // un hueso que tenga curvas de posicion
        int bone = -1;
        SkeletalAnimation* clip = a->animations[a->activeAnim];
        for (size_t t=0;t<clip->tracks.size() && bone<0;t++)
            for (size_t p2=0;p2<clip->tracks[t].Properties.size();p2++)
                if (clip->tracks[t].Properties[p2].Property==AnimPosition && !clip->tracks[t].Properties[p2].keyframes.empty()){
                    bone = clip->tracks[t].bone; break; }
        if (bone < 0){ err="trailbone: ningun hueso con curvas de posicion"; return false; }

        // ---- la pose VIVA antes: se posa un hueso a mano para que haya algo que perder ----
        CurrentFrame = 5;
        EvaluatePoseSkeleton(a, 5);
        a->bones[bone].poseR = Vector3(11.0f, 22.0f, 33.0f);   // pose "a mano"
        a->poseDirty = true;
        std::vector<Vector3> T0(a->bones.size()), R0(a->bones.size()), S0(a->bones.size());
        for (size_t i=0;i<a->bones.size();i++){ T0[i]=a->bones[i].poseT; R0[i]=a->bones[i].poseR; S0[i]=a->bones[i].poseS; }
        int lpf0 = a->lastPoseFrame;

        std::vector<Vector3> pts; std::vector<int> keys; int from, until;
        unsigned int t0 = w3dGetTicks();
        bool has = MotionTrailBoneNode(a, bone, pts, keys, from, until);
        unsigned int t1 = w3dGetTicks();
        printf("      [trailhueso] hueso %d ('%s') -> trail: %s | rango [%d..%d] | puntos=%d | keyframes=%d | %ums\n",
               bone, a->bones[bone].name.c_str(), has?"si":"no", from, until, (int)pts.size(), (int)keys.size(), t1-t0);
        if (!has){ err="trailbone: no dio trail"; return false; }
        bool okPts = ((int)pts.size() == until-from+1);
        printf("         un punto por frame (%d): %s\n", until-from+1, okPts?"OK":"MAL");
        // el camino tiene que MOVERSE (si diera todo el mismo punto, el FK no se estaria re-evaluando)
        float dmax = 0.0f;
        for (size_t i=1;i<pts.size();i++){ float d=(pts[i]-pts[0]).Length(); if (d>dmax) dmax=d; }
        printf("         el hueso RECORRE %.3f unidades -> %s\n", dmax,
               (dmax > 1e-4f) ? "el camino existe OK" : "todos los puntos iguales (no se evaluo)!");

        // ---- LO CRITICO: la pose viva quedo INTACTA ----
        float worstPer = 0.0f;
        for (size_t i=0;i<a->bones.size();i++){
            float d;
            d = (a->bones[i].poseT - T0[i]).Length(); if (d>worstPer) worstPer=d;
            d = (a->bones[i].poseR - R0[i]).Length(); if (d>worstPer) worstPer=d;
            d = (a->bones[i].poseS - S0[i]).Length(); if (d>worstPer) worstPer=d;
        }
        printf("         la POSE VIVA quedo intacta: peor diferencia=%.6f | lastPoseFrame %d -> %d -> %s\n",
               worstPer, lpf0, a->lastPoseFrame,
               (worstPer < 1e-4f && a->lastPoseFrame == lpf0) ? "OK (no pisa lo que estas editando)" : "LA PISO!");
        bool okPose = (worstPer < 1e-4f && a->lastPoseFrame == lpf0);
        if (!okPts || dmax <= 1e-4f || !okPose){ err="trailbone: no se porta bien"; return false; }
        return true;
    }
    // ---- simpltest : borrar un keyframe de un BEZIER manteniendo la forma. Se mide el ERROR contra la curva
    //      ORIGINAL: el borrado que ajusta los handles tiene que quedar MUCHO mas cerca que el borrado crudo. ----
    if (cmd == "simpltest") {
        struct S {
            // curva bezier en S: 0 -> 5 -> 10 con handles automaticos
            static void build(AnimProperty& a){
                a.keyframes.clear();
                SetKeyCurve(a, 0,  0.0f); SetKeyCurve(a, 10, 8.0f); SetKeyCurve(a, 20, 10.0f);
                for (size_t i=0;i<a.keyframes.size();i++){ a.keyframes[i].Interpolation = KfBezier;
                                                           a.keyframes[i].handleType = HAuto; }
            }
            static float error(AnimProperty& a, const std::vector<float>& orig, int f0, int f1){
                float worst = 0.0f; size_t k = 0;
                for (int f=f0; f<=f1; f++, k++){ float d = fabsf(a.EvalF((float)f,0) - orig[k]); if (d>worst) worst=d; }
                return worst;
            }
        };
        AnimProperty ap; ap.Property = AnimPosition; ap.component = AnimX;
        S::build(ap);
        // la curva ORIGINAL, frame a frame
        std::vector<float> orig;
        for (int f=0; f<=20; f++) orig.push_back(ap.EvalF((float)f, 0.0f));
        printf("      [simpltest] bezier 0/10/20 con valores 0 / 8 / 10\n");
        printf("         original f5=%.3f f10=%.3f f15=%.3f\n", orig[5], orig[10], orig[15]);

        // ---- borrado CRUDO (el de antes): erase y listo ----
        AnimProperty raw = ap;
        for (size_t i=0;i<raw.keyframes.size();i++) if (raw.keyframes[i].frame==10){ raw.keyframes.erase(raw.keyframes.begin()+i); break; }
        float eRaw = S::error(raw, orig, 0, 20);
        printf("         borrado CRUDO      -> f5=%.3f f15=%.3f | error maximo=%.4f\n",
               raw.EvalF(5,0), raw.EvalF(15,0), eRaw);

        // ---- borrado que MANTIENE LA FORMA ----
        DeleteKeyframeKeepingShape(ap, 10);
        float eFit = S::error(ap, orig, 0, 20);
        printf("         MANTENIENDO FORMA  -> f5=%.3f f15=%.3f | error maximo=%.4f\n",
               ap.EvalF(5,0), ap.EvalF(15,0), eFit);
        printf("         -> %.1fx mas parecido a la original -> %s\n",
               (eFit > 1e-6f) ? eRaw/eFit : 999.0f, (eFit < eRaw) ? "OK" : "NO MEJORO!");
        // los EXTREMOS no se tocan nunca
        bool okExt = (fabsf(ap.EvalF(0,0) - 0.0f) < 1e-3f && fabsf(ap.EvalF(20,0) - 10.0f) < 1e-3f);
        printf("         los extremos quedan intactos (0 y 10): %s\n", okExt?"OK":"MAL");
        printf("         keyframes: %d (el del medio se fue)\n", (int)ap.keyframes.size());
        // se exige una mejora REAL, no "por un pelo": si el ajuste no hace nada, el error queda igual al crudo
        if (eFit > eRaw*0.7f || !okExt || ap.keyframes.size()!=2){ err="simpltest: la simplificacion no mantiene la forma"; return false; }

        // ---- un tramo LINEAL no se toca: borrar deja la recta (no hay forma que mantener) ----
        AnimProperty li; li.Property = AnimPosition; li.component = AnimX;
        SetKeyCurve(li, 0, 0.0f); SetKeyCurve(li, 10, 8.0f); SetKeyCurve(li, 20, 10.0f);
        for (size_t i=0;i<li.keyframes.size();++i) li.keyframes[i].Interpolation=KfLinear;
        DeleteKeyframeKeepingShape(li, 10);
        printf("      [simpltest] curva LINEAL: keyframes=%d | f10=%.3f (esperado 5 = la recta 0->10) -> %s\n",
               (int)li.keyframes.size(), li.EvalF(10,0),
               (li.keyframes.size()==2 && fabsf(li.EvalF(10,0)-5.0f)<1e-3f) ? "OK (borrado comun)" : "MAL");
        if (li.keyframes.size()!=2 || fabsf(li.EvalF(10,0)-5.0f)>1e-3f){ err="simpltest: el lineal no se porta bien"; return false; }
        return true;
    }
    // ---- afcurve : el AUTO FRAME tiene que encuadrar LA CURVA, no solo los keyframes. Una bezier se PASA de los
    //      valores de sus keyframes (sobrepico), asi que midiendo solo los keyframes la curva sale RECORTADA. ----
    if (cmd == "afcurve") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="afcurve: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);

        AnimationObject* pao = NULL;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj==o){ pao=&AnimationObjects[i]; break; }
        if (!pao){ AnimationObject nv; nv.obj=o; nv.FirstKeyFrame=0; nv.LastKeyFrame=0;
                   AnimationObjects.push_back(nv); pao=&AnimationObjects[AnimationObjects.size()-1]; }
        // curva con SOBREPICO: keyframes en 0 y 10 los dos en valor 0, pero con handles enormes hacia arriba ->
        // la curva se dispara MUY por encima de 0 en el medio. Encuadrar por los keyframes daria un rango de
        // altura CERO y no se veria nada de la panza.
        AnimProperty& ap = ListProperty(pao->Properties, AnimPosition, AnimX);
        SetKeyCurve(ap, 0, 0.0f); SetKeyCurve(ap, 10, 0.0f);
        ap.keyframes[0].Interpolation = KfBezier; ap.keyframes[0].handleType = HFree;
        ap.keyframes[0].outDF = 3.0f; ap.keyframes[0].outDV = 40.0f;
        ap.keyframes[1].Interpolation = KfBezier; ap.keyframes[1].handleType = HFree;
        ap.keyframes[1].inDF = -3.0f; ap.keyframes[1].inDV = 40.0f;

        float peak = -1e30f, valley = 1e30f;
        for (int f=0; f<=10; f++){ float v = ap.EvalF((float)f,0); if (v>peak) peak=v; if (v<valley) valley=v; }
        printf("      [afcurva] keyframes: f0=0.0 f10=0.0 | pero LA CURVA llega a %.3f (sobrepico)\n", peak);

        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        tl->DopeSelectAll();
        tl->CurveFrameSelected();

        // donde cae el PICO de la curva en pantalla? Tiene que ENTRAR en el strip.
        float yPeak   = tl->ValueToY(peak);
        float yValley = tl->ValueToY(valley);
        printf("      [afcurva] tras Auto frame: pico en y=%.1f | valle en y=%.1f | strip=[%d..%d]\n",
               yPeak, yValley, tl->stripY, tl->height);
        bool enters = (yPeak >= (float)tl->stripY && yPeak <= (float)tl->height &&
                      yValley >= (float)tl->stripY && yValley <= (float)tl->height);
        printf("         la curva ENTERA entra en el strip: %s\n",
               enters ? "OK (encuadra la curva)" : "NO (sale recortada: esta midiendo solo los keyframes)");
        // ...y que no quede ridiculamente chica (que use el alto): el pico y el valle tienen que estar separados
        float uses = fabsf(yValley - yPeak) / (float)(tl->height - tl->stripY);
        printf("         usa el %.0f%% del alto del strip\n", uses*100.0f);
        delete tl;
        if (!enters){ err="afcurve: el auto frame recorta la curva"; return false; }
        return true;
    }
    // ---- rot360 : se puede animar una VUELTA ENTERA? El quaternion no distingue 0 de 360, asi que el euler tiene
    //      que conservar sus vueltas por su cuenta. Lo critico: conservarlas SIN cambiar la orientacion real.
    if (cmd == "rot360") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="rot360: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);

        // ---- 1) girar de a poco, como hace el transform (paso chico, muchas veces) ----
        o->SetRotEuler(Vector3(0,0,0));
        const float step = 10.0f;
        for (int i = 0; i < 36; i++)        // 36 x 10 = 360 grados
            o->SetRot(Quaternion::FromAxisAngle(Vector3(0,0,1), step) * o->Rot());
        printf("      [rot360] girando de a %.0f grados hasta completar una vuelta -> rotEuler.z = %.2f\n",
               step, o->rotEuler.z);
        bool okTurn = (fabsf(o->rotEuler.z - 360.0f) < 1.0f);
        printf("         esperado 360 (la vuelta se ACUMULA) -> %s\n", okTurn ? "OK" : "MAL (se perdio)");
        // ...y la ORIENTACION real tiene que seguir siendo la correcta (identidad tras una vuelta)
        Quaternion qOfEuler = Quaternion::FromEulerXYZ(o->rotEuler.x, o->rotEuler.y, o->rotEuler.z);
        Matrix4 A, B; o->Rot().ToMatrix(A.m); qOfEuler.ToMatrix(B.m);
        float dm = 0.0f; for (int i=0;i<16;i++){ float d = fabsf(A.m[i]-B.m[i]); if (d>dm) dm=d; }
        printf("         el euler con vueltas da la MISMA rotacion que el quaternion: maxdiff=%.6f -> %s\n",
               dm, (dm < 1e-3f) ? "OK" : "CAMBIO LA ORIENTACION!");
        bool okOrient = (dm < 1e-3f);

        // ---- 2) seguir girando: 2 vueltas ----
        for (int i = 0; i < 36; i++)
            o->SetRot(Quaternion::FromAxisAngle(Vector3(0,0,1), step) * o->Rot());
        printf("      [rot360] otra vuelta mas -> rotEuler.z = %.2f (esperado 720) -> %s\n",
               o->rotEuler.z, (fabsf(o->rotEuler.z - 720.0f) < 1.0f) ? "OK" : "MAL");
        bool ok2 = (fabsf(o->rotEuler.z - 720.0f) < 1.0f);

        // ---- 3) AUTO KEY: ahora una vuelta SI se guarda ----
        AutoKeyOn = true;
        RemoveAnimations(*o);
        o->SetRotEuler(Vector3(0,0,0));
        CurrentFrame = 1;
        objectState.clear();
        { SaveState st; st.obj=o; st.pos=o->pos; st.rot=o->Rot(); st.rotEuler=o->rotEuler; st.scale=o->scale; st.worldPos=o->pos;
          objectState.push_back(st); }
        for (int i = 0; i < 36; i++)       // la vuelta entera
            o->SetRot(Quaternion::FromAxisAngle(Vector3(0,0,1), step) * o->Rot());
        int n = AutoKeyObjects();
        float saved = 0.0f;
        for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q=0;q<AnimationObjects[i].Properties.size();q++){
                AnimProperty& ap = AnimationObjects[i].Properties[q];
                if (ap.Property==AnimRotation && ap.component==AnimZ && !ap.keyframes.empty())
                    saved = ap.keyframes[0].value; } }
        printf("      [rot360] AUTO KEY tras una vuelta: guardo %d canal(es), Z Euler Rotation = %.2f -> %s\n",
               n, saved, (n >= 1 && fabsf(saved - 360.0f) < 1.0f) ? "OK (la vuelta se guarda)" : "MAL");
        bool okKey = (n >= 1 && fabsf(saved - 360.0f) < 1.0f);
        AutoKeyOn = false; objectState.clear();

        // ---- 4) el caso que ROMPIA animaciones importadas: keyframear encima de una curva que ya tiene 405 ----
        RemoveAnimations(*o);
        AnimationObject* pao = NULL;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj==o){ pao=&AnimationObjects[i]; break; }
        if (!pao){ AnimationObject nv; nv.obj=o; nv.FirstKeyFrame=0; nv.LastKeyFrame=0;
                   AnimationObjects.push_back(nv); pao=&AnimationObjects[AnimationObjects.size()-1]; }
        SetKeyCurve(ListProperty(pao->Properties, AnimRotation, AnimZ), 1,  0.0f);
        SetKeyCurve(ListProperty(pao->Properties, AnimRotation, AnimZ), 20, 405.0f);   // como lo trae un FBX
        // scrollear al frame 20 (playback) y keyframear ahi SIN tocar nada
        CurrentFrame = 20;
        ApplyAnimationObjects();
        printf("      [rot360] curva importada con 405 | tras scrollear al frame 20: rotEuler.z = %.2f\n", o->rotEuler.z);
        InsertKeyframeObject();
        float after = 0.0f;
        for (size_t q=0;q<pao->Properties.size();q++){
            AnimProperty& ap = pao->Properties[q];
            if (ap.Property==AnimRotation && ap.component==AnimZ)
                for (size_t k=0;k<ap.keyframes.size();k++) if (ap.keyframes[k].frame==20) after = ap.keyframes[k].value; }
        printf("      [rot360] Insert Keyframe encima -> el keyframe del frame 20 quedo en %.2f -> %s\n",
               after, (fabsf(after - 405.0f) < 1.0f) ? "OK (la vuelta sobrevive)" : "APLASTO LA VUELTA!");
        bool okImp = (fabsf(after - 405.0f) < 1.0f);

        // ---- 5) EL CAMINO NUMERICO: tipear "r 360" + Enter. Rota DESDE EL SNAPSHOT de una sola vez (absoluto),
        //         no de a pasos chicos. Es el caso reportado.
        AutoKeyOn = true;
        RemoveAnimations(*o);
        o->SetRotEuler(Vector3(0,0,0));
        CurrentFrame = 1;
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        // AxisWorld: el eje "Y" del editor es el CRUDO (0,0,1) -> es el que mueve rotEuler.z (el resto del test
        // rota alrededor de (0,0,1) a mano, asi que asi queda todo mirando el mismo componente).
        state = rotation; axisSelect = Y; transformOrientation = GlobalOrient;
        objectState.clear(); saveRecState(SceneCollection);  // el snapshot, igual que el transform real
        SetNumericTransform(360.0f);           // <- lo que hace tipear "360" + Enter
        printf("      [rot360] camino NUMERICO (r 360 + Enter): rotEuler.z = %.2f\n", o->rotEuler.z);
        int nNum = AutoKeyObjects();
        float gNum = -1.0f;
        for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q=0;q<AnimationObjects[i].Properties.size();q++){
                AnimProperty& ap = AnimationObjects[i].Properties[q];
                if (ap.Property==AnimRotation && ap.component==AnimZ && !ap.keyframes.empty())
                    gNum = ap.keyframes[0].value; } }
        printf("      [rot360] auto key tras 'r 360': guardo %d canal(es), Z = %.2f -> %s\n",
               nNum, gNum, (nNum >= 1 && fabsf(gNum - 360.0f) < 1.0f) ? "OK" : "MAL (la vuelta se perdio)");
        bool okNum = (nNum >= 1 && fabsf(gNum - 360.0f) < 1.0f);
        state = editNavigation; objectState.clear();

        // ---- 6) el auto key NO puede inventar keyframes. Con el objeto YA en 360 (rot = identidad) y sin tocar
        //         nada, comparar contra el euler DERIVADO del snapshot daria "de 0 a 360" = un cambio FANTASMA.
        RemoveAnimations(*o);
        o->SetRotSnapshot(Quaternion(1,0,0,0), Vector3(0,0,360.0f));   // una vuelta dada: rot es identidad
        CurrentFrame = 5;
        objectState.clear(); saveRecState(SceneCollection);
        int nGhost = AutoKeyObjects();                 // sin mover NADA
        printf("      [rot360] objeto ya en 360 (rot=identidad), sin tocar nada -> auto key guardo %d canal(es) -> %s\n",
               nGhost, (nGhost == 0) ? "OK (no inventa keyframes)" : "KEYFRAME FANTASMA!");
        bool okGhost = (nGhost == 0);
        objectState.clear(); AutoKeyOn = false;

        RemoveAnimations(*o);
        o->SetRotEuler(Vector3(0,0,0));
        if (!okTurn || !okOrient || !ok2 || !okKey || !okImp || !okNum || !okGhost){ err="rot360: el euler no conserva las vueltas"; return false; }
        return true;
    }

    // ---- autokeyreal : el AUTO KEY por el camino COMPLETO y REAL, como se usa de verdad: apretar el BOTON del
    //      timeline, mover el cubo con el transform de verdad, y confirmar con Accept(). Los tests anteriores
    //      llamaban a AutoKeyObjects() a mano y se salteaban justo los eslabones que pueden estar rotos. ----
    // autokeyundo: mover el objeto activo con Auto Key y confirmar (Aceptar real) -> UN Ctrl+Z deshace el
    // movimiento Y el keyframe que dejo el auto key; Ctrl+Y los devuelve
    if (cmd == "autokeyundo") {
        extern void UndoUndo(); extern void UndoRedo();
        Object* o = ActiveObj; if (!o){ err = "autokeyundo: sin objeto activo"; return false; }
        InteractionMode = ObjectMode; AutoKeyOn = true; CurrentFrame = 7;
        struct K { static int Keys(Object* ob){ int n = 0;
            for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != ob) continue;
                for (size_t q=0;q<AnimationObjects[i].Properties.size();q++) n += (int)AnimationObjects[i].Properties[q].keyframes.size(); }
            return n; } };
        const int k0 = K::Keys(o); const float x0 = o->pos.x;
        state = translation; axisSelect = X; transformOrientation = GlobalOrient;
        objectState.clear(); saveRecState(SceneCollection); UndoTransformStart();
        SetNumericTransform(5.0f);
        { Viewport3D* v3 = Viewport3DActive ? NULL : new Viewport3D(); if (v3) v3->Resize(600, 400);
          (Viewport3DActive ? Viewport3DActive : v3)->Accept(); delete v3; }   // el confirm REAL (click / Enter)
        const int k1 = K::Keys(o); const float x1 = o->pos.x;
        UndoUndo();
        const int k2 = K::Keys(o); const float x2 = o->pos.x;
        UndoRedo();
        const int k3 = K::Keys(o); const float x3 = o->pos.x;
        printf("      [autokeyundo] claves %d -> %d (Ctrl+Z %d, Ctrl+Y %d) | x %.2f -> %.2f (Ctrl+Z %.2f, Ctrl+Y %.2f)\n",
               k0, k1, k2, k3, x0, x1, x2, x3);
        AutoKeyOn = false; state = editNavigation; objectState.clear();
        const bool ok = k1 > k0 && k2 == k0 && fabsf(x2 - x0) < 1e-3f && k3 == k1 && fabsf(x3 - x1) < 1e-3f;
        if (!ok){ err = "autokeyundo: un Ctrl+Z no deshace el movimiento y su keyframe juntos"; return false; }
        return true;
    }
    if (cmd == "autokeyreal") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="autokeyreal: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);
        InteractionMode = ObjectMode;
        AutoKeyOn = false;

        // ---- 1) el BOTON del timeline prende el auto key (camino real: ClickBarButton) ----
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows(); tl->SyncFields();     // la barra decide visibilidad al sincronizar
        Button* b = NULL;
        for (size_t i=0;i<tl->BarButtons.size();i++) if (tl->BarButtons[i]->text == "Auto Key"){ b = tl->BarButtons[i]; break; }
        if (!b){ err="autokeyreal: no existe el boton Auto Key"; delete tl; return false; }
        printf("      [autokeyreal] boton 'Auto Key': visible=%s\n", b->visible?"si":"NO");
        b->sx = 100; b->sy = 10; b->width = 70; b->height = 20;   // posicionarlo (Render es GL, no corre aca)
        bool took = tl->ClickBarButton(b->sx + b->width/2, b->sy + b->height/2);
        printf("      [autokeyreal] click en el boton -> consumido=%s | AutoKeyOn=%s -> %s\n",
               took?"si":"no", AutoKeyOn?"si":"NO", (took && AutoKeyOn) ? "OK" : "EL BOTON NO PRENDE EL AUTO KEY!");
        bool okButton = (took && AutoKeyOn);

        // ---- 2) mover el cubo con el TRANSFORM REAL y confirmar con Accept() ----
        CurrentFrame = 7;
        Vector3 before = o->pos;
        state = translation; axisSelect = X; transformOrientation = GlobalOrient;
        objectState.clear(); saveRecState(SceneCollection);
        printf("      [autokeyreal] snapshot: %d objeto(s) | estado=%d (translacion=%d)\n",
               (int)objectState.size(), state, (int)translation);
        SetNumericTransform(5.0f);                     // mover 5 en X (lo que hace tipear "5" + Enter)
        printf("      [autokeyreal] el cubo se movio: (%.2f) -> (%.2f)\n", before.x, o->pos.x);
        bool didMove = (fabsf(o->pos.x - before.x) > 1e-3f);

        // el CONFIRM real: lo mismo que hace el click / el Enter
        if (Viewport3DActive) Viewport3DActive->Accept();
        else { AutoKeyObjects(); state = editNavigation; }   // headless: sin viewport, el mismo par de llamadas

        // ---- 3) se guardo? ----
        int channels = 0; float kx = -999.0f;
        for (size_t i=0;i<AnimationObjects.size();i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q=0;q<AnimationObjects[i].Properties.size();q++){
                AnimProperty& ap = AnimationObjects[i].Properties[q];
                if (ap.keyframes.empty()) continue;
                channels++;
                if (ap.Property==AnimPosition && ap.component==AnimX) kx = ap.keyframes[0].value; } }
        printf("      [autokeyreal] tras confirmar: canales con keyframes=%d | X Location=%.2f -> %s\n",
               channels, kx, (channels >= 1 && fabsf(kx - o->pos.x) < 1e-2f) ? "GUARDO OK" : "NO GUARDO NADA!");
        bool okSaved = (channels >= 1 && fabsf(kx - o->pos.x) < 1e-2f);

        state = editNavigation; objectState.clear(); AutoKeyOn = false;
        RemoveAnimations(*o);
        delete tl;
        if (!okButton || !didMove || !okSaved){ err="autokeyreal: el auto key no guarda por el camino real"; return false; }
        return true;
    }

    // ---- animorphan : animar un cubo, BORRARLO y crear otro -> el nuevo NO tiene que heredar su animacion.
    //      (AnimationObjects referencia por PUNTERO; al morir el comando de undo se hace delete del objeto y el
    //      cubo nuevo puede caer en la MISMA direccion -> heredaba la animacion del muerto.) ----
    if (cmd == "animorphan") {
        bool ok = true;
        // 1) un cubo animado
        AddCube();
        Object* c1 = ActiveObj;
        if (!c1){ err="animorphan: no se creo el cubo"; return false; }
        for (int f = 1; f <= 20; f += 10){ CurrentFrame = f; c1->pos.x = (float)f; InsertKeyframeObject(); }
        int nAnim0 = 0;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj == c1) nAnim0++;
        printf("      [animhuerfana] cubo 1 animado: entradas suyas en AnimationObjects=%d\n", nAnim0);
        if (nAnim0 != 1) ok = false;

        // 2) borrarlo por el camino REAL (con su undo)
        DeselectAll(); ActiveObj = c1; c1->Select();
        ObjSelects.clear(); ObjSelects.push_back(c1);
        InteractionMode = ObjectMode;
        Remove(false);
        int after = (int)AnimationObjects.size();
        printf("      [animhuerfana] tras borrar: AnimationObjects=%d -> %s\n", after,
               (after == 0) ? "la animacion se fue con el objeto OK" : "QUEDO HUERFANA");
        if (after != 0) ok = false;

        // 3) el undo la devuelve (no se pierde: el comando es su dueño mientras vive)
        UndoUndo();
        int turn = 0;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj == c1) turn++;
        printf("      [animhuerfana] undo: la animacion volvio con el objeto: %s\n",
               (turn == 1) ? "OK" : "MAL (undo pierde la animacion)");
        if (turn != 1) ok = false;

        // 4) rehacer el borrado y VACIAR el undo -> ahora el objeto se libera de verdad
        UndoRedo();
        UndoClear();
        printf("      [animhuerfana] tras vaciar el undo (el objeto se libera): AnimationObjects=%d\n",
               (int)AnimationObjects.size());
        if (!AnimationObjects.empty()) ok = false;

        // 5) el cubo NUEVO: puede caer en la direccion del muerto. No tiene que traer nada.
        AddCube();
        Object* c2 = ActiveObj;
        int nAnim2 = 0;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj == c2) nAnim2++;
        printf("      [animhuerfana] cubo 2 (dir %s que el borrado): entradas=%d -> %s\n",
               (c2 == c1) ? "REUSADA, el caso jodido" : "distinct", nAnim2,
               (nAnim2 == 0) ? "nace SIN animacion OK" : "HEREDO LA DEL MUERTO!");
        if (nAnim2 != 0) ok = false;

        if (c2){ DeselectAll(); ActiveObj=c2; c2->Select();
                 ObjSelects.clear(); ObjSelects.push_back(c2); Remove(false); UndoClear(); }
        CurrentFrame = 1;

        // 6) LA OTRA MITAD (ronda 7): las curvas de objeto NO son una sola lista, hay UNA POR
        //    ANIMACION DE ESCENA y la de la ACTIVA es la que vive en el global AnimationObjects.
        //    Los pasos 1..5 miran solo el global, asi que pasaban aunque el borrado dejara la
        //    curva colgada en OTRA escena: el mismo puntero muerto y la misma herencia, escondidos
        //    un nivel mas abajo. Aca se anima en la escena 1 y se borra con la 0 activa.
        {
            struct H {
                static std::vector<AnimationObject>& Curves(int idx){
                    return (idx == ActiveSceneAnim) ? AnimationObjects : SceneAnimations[idx]->objects;
                }
                static int CountAll(Object* o){    // compara PUNTEROS: nunca desreferencia
                    int n = 0;
                    InitSceneAnimations();
                    for (size_t s = 0; s < SceneAnimations.size(); s++){
                        std::vector<AnimationObject>& l = Curves((int)s);
                        for (size_t i = 0; i < l.size(); i++) if (l[i].obj == o) n++;
                    }
                    return n;
                }
            };
            InitSceneAnimations();
            while (SceneAnimations.size() < 2) NewScene();
            SetActiveScene(1);
            AnimationObjects.clear();
            for (size_t i = 0; i < SceneAnimations.size(); i++)
                if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;

            AddCube();
            Object* c3 = ActiveObj;
            if (!c3){ err="animorphan: no se creo el cubo de la escena 1"; return false; }
            for (int f = 1; f <= 20; f += 10){ CurrentFrame = f; c3->pos.x = (float)f; InsertKeyframeObject(); }
            const int inEsc1 = H::CountAll(c3);
            printf("      [animhuerfana] cubo 3 animado en la escena 1: entradas suyas=%d\n", inEsc1);
            if (inEsc1 != 1) ok = false;

            SetActiveScene(0);                    // el usuario se va a la OTRA escena y borra ahi
            UndoClear();
            DeselectAll(); ActiveObj = c3; c3->Select();
            ObjSelects.clear(); ObjSelects.push_back(c3);
            InteractionMode = ObjectMode;
            Remove(false);
            const int remain = H::CountAll(c3);
            printf("      [animhuerfana] borrado con OTRA escena activa: curvas suyas que quedan=%d -> %s\n",
                   remain, (remain == 0) ? "se fueron con el objeto OK" : "QUEDARON HUERFANAS en la escena 1");
            if (remain != 0) ok = false;

            UndoUndo();                        // vuelven, y VUELVEN A SU ESCENA (no a la activa)
            const int returnsEsc0 = (int)H::Curves(0).size(), returnsEsc1 = (int)H::Curves(1).size();
            printf("      [animhuerfana] undo: curvas en esc0=%d esc1=%d (esperado 0 / 1) %s\n",
                   returnsEsc0, returnsEsc1, (returnsEsc0 == 0 && returnsEsc1 == 1) ? "OK" :
                   "<-- MAL (la curva volvio a la escena ACTIVA, no a la suya)");
            if (returnsEsc0 != 0 || returnsEsc1 != 1) ok = false;

            UndoRedo();
            UndoClear();                         // ahora si: el objeto se libera de verdad
            const int dead = H::CountAll(c3);
            printf("      [animhuerfana] tras liberar el objeto: curvas apuntando a el=%d (esperado 0)\n", dead);
            if (dead != 0) ok = false;

            AddCube();
            Object* c4 = ActiveObj;
            const int inherits = H::CountAll(c4);
            printf("      [animhuerfana] cubo 4 (dir %s que el borrado): entradas=%d -> %s\n",
                   (c4 == c3) ? "REUSADA, el caso jodido" : "distinct", inherits,
                   (inherits == 0) ? "nace SIN animacion OK" : "HEREDO LA DEL MUERTO!");
            if (inherits != 0) ok = false;
            if (c4){ DeselectAll(); ActiveObj=c4; c4->Select();
                     ObjSelects.clear(); ObjSelects.push_back(c4); Remove(false); UndoClear(); }
            CurrentFrame = 1;
        }

        if (!ok){ err = "animorphan: la animacion sobrevive al objeto"; return false; }
        return true;
    }

    // ---- kfmenu : el MENU DESPLEGABLE de Insert Keyframe. Verifica (a) que la mascara de canales
    //      llegue: InsertKeyframeObject(KfChannelRot) deja curvas SOLO en AnimRotation; (b) que el
    //      menu tenga los 4 items y los submenus por eje; (c) que en el contexto de VERTICES la 'i' NO abra menu (inserta
    //      directo) y que en Object/Pose Mode SI lo abra. ----
    // ---- kfmenukeyboard : "Insert Keyframe > All" del menu ANIMATION por TECLADO (como el N95, sin la tecla I: la
    //      I le ponia la accion al submenu y sin ella elegir "All" no hacia nada). ERROR si no hay keyframes ----
    if (cmd == "kfmenukeyboard") {
        extern PopupMenu* MenuInsertKey;
        extern void LayoutSyncInsertKeySubmenu(PopupMenu* menu, int idxItem, bool fromUV);
        if (!MenuAnimation || !MenuInsertKey) { err = "kfmenukeyboard: sin menus"; return false; }
        if (!ActiveObj) { err = "kfmenukeyboard: sin objeto activo"; return false; }
        InteractionMode = ObjectMode; state = editNavigation; ActiveAnimKind = 0;
        if (OpenMenu) OpenMenu->Close();
        MenuAnimation->Open(100, 100, MenuScreenW, MenuScreenH); OpenMenu = MenuAnimation;
        LayoutSyncInsertKeySubmenu(MenuAnimation, 0, false);
        MenuAnimation->selectIndex = 0;                                     // "Insert Keyframe"
        LayoutKeyUI(LayoutKey::Enter, 0, 0);                                // OK: abre el submenu de canales
        if (!MenuAnimation->openSubmenu) { err = "kfmenukeyboard: no se abrio el submenu"; return false; }
        MenuAnimation->openSubmenu->selectIndex = 0;                       // "All"
        LayoutKeyUI(LayoutKey::Enter, 0, 0);                               // OK: inserta
        int n = 0;
        for (size_t i = 0; i < AnimationObjects.size(); i++) {
            if (AnimationObjects[i].obj != ActiveObj) continue;
            for (size_t p = 0; p < AnimationObjects[i].Properties.size(); p++) n += (int)AnimationObjects[i].Properties[p].keyframes.size();
        }
        printf("      [kfmenuteclado] '%s' frame %d: %d keyframes\n", ActiveObj->name.c_str(), CurrentFrame, n);
        if (n == 0) { err = "kfmenukeyboard: no se inserto ningun keyframe"; return false; }
        return true;
    }
    if (cmd == "curverange") {
        std::string editor;
        ss >> editor;
        const bool spatial = editor == "spatial";
        Timeline tl;
        Viewport3D view(Vector3(0,0,0));
        tl.Resize(960,480);
        tl.mode = Timeline::TL_MODE_CURVES;
        tl.BuildDopeRows();
        tl.ViewApply(12,-2,25,4);
        view.Resize(960,600);
        view.FrameRadius(Vector3(4,1,0),6);
        if (spatial) SpatialAnimationSetMode(&view,true);
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(ActiveObj,refs);
        extern Matrix4 WorldInFrame(Object*,float);
        extern bool _DopeKeySelHasFwd(const std::string&,int,int,int);
        for (int pass = 0; pass < 3; ++pass) {
            tl.DopeSelectNone();
            SpatialClearSelection();
            const int start = pass == 1 ? 30 : 10, end = pass == 1 ? 10 : 30;
            for (int pick = 0; pick < 2; ++pick) {
                const int f = pick ? end : start;
                const Vector3 point = WorldInFrame(ActiveObj,(float)f) * Vector3();
                float x,y;
                if (spatial && !view.ProjectPoint(point,x,y)) { err="curverange: fuera de la vista"; return false; }
                LCtrlPressed = pick && pass != 2;
                LShiftPressed = pick && pass == 2;
                if (spatial) ViewportTap3D(&view,view.x+(int)roundf(x),view.y+(int)roundf(y));
                else {
                    tl.lastMx = tl.x+(int)roundf(tl.FrameToX((float)f));
                    tl.lastMy = tl.y+(int)roundf(tl.ValueToY(point.x));
                    tl.button_left();
                    tl.mouse_button_up(W3dMB_IZQ);
                }
                LCtrlPressed = LShiftPressed = false;
            }
            if (pass == 2) {
                if (spatial) {
                    view.Render();
                    Button* button = BarRoleBtn(view.BarButtons,BR_Select);
                    if (!button || !button->visible || !LayoutOpenBarMenu(&view,button->sx+1,button->sy+1)) {
                        err="curverange: falta Seleccionar en la barra 3D"; return false;
                    }
                } else tl.OpenMenuSelect(100,100);
                int action = -1;
                if (OpenMenu) for (size_t i=0; i<OpenMenu->items.size(); ++i)
                    if (OpenMenu->items[i]->text == T("Select Intermediate Keyframes")) action = OpenMenu->items[i]->id;
                if (action < 0 || !OpenMenu->Run(action)) { err="curverange: falta la accion de seleccion"; return false; }
                if (OpenMenu) OpenMenu->Close();
            }
            if (refs.empty()) { err="curverange: faltan curvas"; return false; }
            for (size_t c=0; c<refs.size(); ++c) {
                const SpatialCurveRef& ref = refs[c];
                const W3dKeys& keys = SpatialResolveCurve(ref)->keyframes;
                for (size_t k=0; k<keys.size(); ++k) {
                    const int f = keys.Frame(k);
                    const bool expected = f >= 10 && f <= 30 && ref.group == AnimPosition && (spatial || ref.axis == AnimX);
                    const bool selected = spatial ? SpatialKeySelected(ref,f) : _DopeKeySelHasFwd(ref.owner,ref.property,ref.component,f);
                    if (selected != expected) {
                        char msg[128];
                        snprintf(msg,sizeof msg,"curverange: pasada %d eje %d cuadro %d seleccionado %d",pass,ref.axis,f,selected);
                        err=msg; return false;
                    }
                }
            }
        }
        if (spatial) SpatialAnimationSetMode(&view,false);
        return true;
    }
    // Usar el mismo punto proyectado, selección y tecla que en el viewport del usuario.
    if (cmd == "spatialdelete") {
        int frame;
        if (!(ss >> frame) || !ActiveObj) { err="spatialdelete: falta el objeto o la clave"; return false; }
        extern Matrix4 WorldInFrame(Object*, float);
        const Matrix4 world = WorldInFrame(ActiveObj,(float)frame);
        const Vector3 point = world * Vector3();
        Viewport3D view(Vector3(0,0,0));
        view.Resize(900,600);
        view.FrameRadius(point,2);
        SpatialAnimationSetMode(&view,true);
        float x,y;
        if (!view.ProjectPoint(point,x,y)) { err="spatialdelete: punto fuera de la vista"; return false; }
        ViewportTap3D(&view,view.x+(int)(x+0.5f),view.y+(int)(y+0.5f));
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(ActiveObj,refs);
        bool found=false;
        for (size_t c=0;c<refs.size();++c) {
            if (refs[c].group!=AnimPosition) continue;
            const W3dKeys& keys=SpatialResolveCurve(refs[c])->keyframes;
            for (size_t k=0;k<keys.size();++k) if (keys.Frame(k)==frame) {
                if (!SpatialKeySelected(refs[c],frame)) { err="spatialdelete: clave sin seleccionar"; return false; }
                found=true;
            }
        }
        if (!found) { err="spatialdelete: falta la clave"; return false; }
        view.event_key_down(W3dK_DELETE,false);
        for (size_t c=0;c<refs.size();++c) {
            if (refs[c].group!=AnimPosition) continue;
            const AnimProperty* curve=SpatialResolveCurve(refs[c]);
            if (!curve) continue;
            for (size_t k=0;k<curve->keyframes.size();++k)
                if (curve->keyframes.Frame(k)==frame) { err="spatialdelete: la clave sigue en la curva"; return false; }
        }
        SpatialAnimationSetMode(&view,false);
        return true;
    }
    if (cmd == "spatialposition") {
        int frame, other;
        Vector3 delta;
        if (!(ss >> frame >> other >> delta.x >> delta.y >> delta.z) || !ActiveObj) {
            err="spatialposition: se necesita un objeto y dos frames, dx dy dz"; return false;
        }
        const bool proportional = g_prop.on;
        g_prop.on = false;
        Viewport3D view(Vector3(0,0,0));
        view.Resize(900,600);
        SpatialAnimationSetMode(&view,true);
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(ActiveObj,refs);
        std::vector<SpatialKeyRef> keys;
        for (size_t c=0; c<refs.size(); ++c) {
            if (refs[c].property != AnimPosition) continue;
            AnimProperty* ap = SpatialResolveCurve(refs[c]);
            for (size_t k=0; k<ap->keyframes.size(); ++k)
                if (ap->keyframes.Frame(k) == frame) {
                    SpatialKeyRef pick; pick.curve=refs[c]; pick.frame=frame; keys.push_back(pick);
                }
        }
        if (keys.empty()) { err="spatialposition: el objeto no tiene esa clave"; return false; }
        extern void _DopePickKeyFwd(const std::string&,int,int,int);
        extern bool _DopeKeySelHasFwd(const std::string&,int,int,int);
        const SpatialCurveRef& ref = keys[0].curve;
        SpatialEndSelection();
        _DopePickKeyFwd(ref.owner,ref.property,ref.component,other);
        SpatialSelectKeys(keys,false,false);
        SpatialEndSelection();
        if (!SpatialKeySelected(ref,frame) || SpatialKeySelected(ref,other) ||
            !_DopeKeySelHasFwd(ref.owner,ref.property,ref.component,other)) {
            err="spatialposition: se mezclaron las selecciones del timeline y del viewport"; return false;
        }
        Vector3 from;
        if (!SpatialAnimationPivot(&view,from)) { err="spatialposition: falta el pivote"; return false; }
        CurrentFrame = other;
        ApplyObjectAnimationPose();
        const Vector3 otherPosition = ActiveObj->GetGlobalPosition();
        SpatialAnimationStart(&view,1,100,100);
        SpatialAnimationApply(&view,delta,Vector3(),0,1);
        SpatialAnimationRelease(&view,true);
        if (CurrentFrame != other || (ActiveObj->GetGlobalPosition()-otherPosition).Length()>0.0001f) {
            err="spatialposition: arrastrar una clave cambió el cabezal o dejó la pose equivocada"; return false;
        }
        CurrentFrame = frame;
        ApplyObjectAnimationPose();
        SpatialAnimationStart(&view,1,100,100);
        SpatialAnimationApply(&view,delta,Vector3(),0,1);
        const Vector3 target = from+delta;
        if (CurrentFrame != frame || (ActiveObj->GetGlobalPosition()-target).Length()>0.0001f) {
            err="spatialposition: el cubo no alcanzó el punto del gizmo durante la vista previa"; return false;
        }
        SpatialAnimationRelease(&view,false);
        Vector3 end;
        if (!SpatialAnimationPivot(&view,end) || (end-target).Length()>0.0001f ||
            (ActiveObj->GetGlobalPosition()-end).Length()>0.0001f) {
            err="spatialposition: confirmar separó el cubo de la clave"; return false;
        }
        UndoUndo();
        if ((ActiveObj->GetGlobalPosition()-from).Length()>0.0001f) {
            err="spatialposition: deshacer dejó el cubo fuera de la clave"; return false;
        }
        UndoRedo();
        if ((ActiveObj->GetGlobalPosition()-target).Length()>0.0001f) {
            err="spatialposition: rehacer no recuperó la posición"; return false;
        }
        SpatialAnimationSetMode(&view,false);
        g_prop.on = proportional;
        return true;
    }
    if (cmd == "spatialobjectpose") {
        extern void RestartScene(); RestartScene();
        PlayAnimation = false;
        InteractionMode = ObjectMode;
        ActiveAnimKind = 0;
        Mesh* cube = static_cast<Mesh*>(NewMesh(MeshType(MeshType::cube), NULL, false));
        DeselectAll(); cube->Select();
        // X termina en 60, Y tiene una clave con tangente propia en 59.
        extern std::vector<AnimProperty>& ActiveCurves(Object*);
        std::vector<AnimProperty>& curves = ActiveCurves(cube);
        SetKeyCurve(ListProperty(curves,AnimPosition,AnimX),1,-5);
        SetKeyCurve(ListProperty(curves,AnimPosition,AnimX),60,3);
        AnimProperty& cy = ListProperty(curves,AnimPosition,AnimY);
        SetKeyCurve(cy,1,-2);
        SetKeyCurve(cy,59,1,HFree);
        cy.keyframes[1].inDV = 0.25f;
        CurrentFrame = 59;
        Viewport3D view(Vector3(0,0,0));
        view.Resize(900,600);
        SpatialAnimationSetMode(&view,true);
        const Vector3 start = cube->GetGlobalPosition();
        const Vector3 first(-5,-2,0);
        view.FrameRadius(first,2);
        float x,y;
        if (!view.ProjectPoint(first,x,y)) { err="spatialobjectpose: clave fuera de cámara"; return false; }
        ViewportTap3D(&view,view.x+(int)x,view.y+(int)y);
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(cube,refs);
        if (refs.empty() || !SpatialKeySelected(refs[0],1) || CurrentFrame!=59) {
            err="spatialobjectpose: seleccionar la clave 1 desplazó el cabezal de 59"; return false;
        }
        view.FrameRadius(start,2);
        if (!view.ProjectPoint(start,x,y)) { err="spatialobjectpose: cubo fuera de cámara"; return false; }
        ViewportTap3D(&view,view.x+(int)x+24,view.y+(int)y+24);
        if (!SpatialAnimationObjectTarget(&view)) { err="spatialobjectpose: el clic sobre el cubo no lo seleccionó"; return false; }
        const Vector3 offset(2,3,0);
        SpatialAnimationStart(&view,1,100,100);
        SpatialAnimationApply(&view,offset,Vector3(),0,1);
        SpatialAnimationRelease(&view,false);
        const AnimProperty& cx = ListProperty(curves,AnimPosition,AnimX);
        const AnimProperty& editedY = ListProperty(curves,AnimPosition,AnimY);
        if (CurrentFrame != 59 || cx.keyframes.size()!=3 || cx.keyframes.Frame(1)!=59 ||
            cx.keyframes.Frame(2)!=60 || cx.keyframes.Key(2).value!=3 ||
            editedY.keyframes.size()!=2 || editedY.keyframes.Key(1).value!=4 || editedY.keyframes.Key(1).inDV!=0.25f ||
            (cube->GetGlobalPosition()-start-offset).Length()>0.0001f) {
            err="spatialobjectpose: mover no respetó la clave de 59 y su vecina en 60"; return false;
        }
        UndoUndo();
        if (cx.keyframes.size()!=2 || (cube->GetGlobalPosition()-start).Length()>0.0001f) {
            err="spatialobjectpose: deshacer no restauró la posición"; return false;
        }
        UndoRedo();
        for (int mode=2; mode<=3; ++mode) {
            const int prop = mode==2 ? AnimRotation : AnimScale;
            const float original = mode==2 ? cube->rotEuler.x : cube->scale.x;
            SpatialAnimationStart(&view,mode,100,100,0);
            SpatialAnimationApply(&view,Vector3(),Vector3(1,0,0),45,2);
            SpatialAnimationRelease(&view,true);
            for (size_t c=0;c<curves.size();++c)
                if (curves[c].Property==prop && !curves[c].keyframes.empty()) {
                    err="spatialobjectpose: cancelar dejó una clave"; return false;
                }
            SpatialAnimationStart(&view,mode,100,100,0);
            SpatialAnimationApply(&view,Vector3(),Vector3(1,0,0),45,2);
            SpatialAnimationRelease(&view,false);
            const AnimProperty& channel = ListProperty(curves,prop,AnimX);
            if (channel.keyframes.size()!=1 || channel.keyframes.Frame(0)!=59 ||
                fabsf(channel.keyframes.Key(0).value-(mode==2 ? 45.0f : 2.0f))>0.0001f) {
                err="spatialobjectpose: rotar o escalar creó una clave incorrecta"; return false;
            }
            UndoUndo();
            if (fabsf((mode==2 ? cube->rotEuler.x : cube->scale.x)-original)>0.0001f) {
                err="spatialobjectpose: deshacer dejó la pose de la primera clave"; return false;
            }
            UndoRedo();
        }
        SpatialAnimationSetMode(&view,false);
        return true;
    }
    if (cmd == "spatialcurves") {
        extern void RestartScene(); RestartScene();
        PlayAnimation=false; InteractionMode=ObjectMode; ActiveAnimKind=0;
        Mesh* m=(Mesh*)NewMesh(MeshType(MeshType::cube),NULL,false);
        DeselectAll(); m->Select(); ActiveObj=m;
        CurrentFrame=1; m->pos=Vector3(1,0,0); InsertKeyframeObject(KfChannelAxis(KfChannelLoc,AnimX));
        CurrentFrame=21; m->pos.x=5; InsertKeyframeObject(KfChannelAxis(KfChannelLoc,AnimX));
        std::vector<SpatialCurveRef> refs; SpatialObjectCurves(m,refs);
        if(refs.size()!=1 || refs[0].component!=AnimX){err="spatialcurves: se crearon canales adicionales";return false;}
        AnimProperty* ap=SpatialResolveCurve(refs[0],true);
        float values[21];for(int i=0;i<21;++i)values[i]=ap->EvalF(1.0f+i,0);
        if(!AnimationCurveInsert(*ap,11)||ap->keyframes.size()!=3){err="spatialcurves: no se subdividio la curva";return false;}
        for(int i=0;i<21;++i)if(fabsf(values[i]-ap->EvalF(1.0f+i,0))>0.001f){err="spatialcurves: la subdivision altero la forma";return false;}
        AnimProperty reunited=*ap;
        DeleteKeyframeKeepingShape(reunited,11);
        for(int i=0;i<21;++i)if(fabsf(values[i]-reunited.EvalF(1.0f+i,0))>0.001f){
            err="spatialcurves: borrar una subdivision no reconstruyo la curva original";return false;
        }
        Viewport3D testView(Vector3(0,0,0));
        testView.Resize(900,600);
        Viewport3D* view=&testView;
        ViewportBase* savedActive = viewPortActive;
        SpatialAnimationSetMode(view,true);
        view->UpdateBar();
        Button* filters[3] = {NULL, NULL, NULL};
        const char* filterNames[] = {"Location", "Rotation", "Scale"};
        for (size_t i = 0; i < view->BarButtons.size(); ++i) {
            Button* b = view->BarButtons[i];
            for (int j = 0; j < 3; ++j)
                if (b->visible && b->help == filterNames[j]) filters[j] = b;
        }
        if (!filters[0] || !filters[1] || !filters[2] || !filters[0]->tint || filters[1]->tint || filters[2]->tint) {
            err="spatialcurves: faltan los filtros de curvas en la barra superior"; return false;
        }
        if (!SpatialAnimationBarClick(view, filters[1]->sx + filters[1]->width / 2, filters[1]->sy + filters[1]->height / 2) || !filters[1]->tint || filters[0]->tint) {
            err="spatialcurves: no se selecciono el filtro Rotacion"; return false;
        }
        SpatialAnimationBarClick(view, filters[0]->sx + filters[0]->width / 2, filters[0]->sy + filters[0]->height / 2);
        viewPortActive = savedActive;
        for (size_t i=0;i<view->ToolButtons.size();++i)
            if(view->ToolButtons[i]->help=="Curve")SpatialAnimationToolbarAction(view,view->ToolButtons[i]->role);
        std::vector<SpatialKeyRef> timingKeys(2);
        timingKeys[0].curve=timingKeys[1].curve=refs[0];timingKeys[0].frame=1;timingKeys[1].frame=11;
        SpatialSelectKeys(timingKeys,false,false);
        if(!SpatialAnimationTimingVisible(view)||view->BrushBarHeight()<=0){err="spatialcurves: faltan los controles de velocidad";return false;}
        // La misma fila del pincel debe editar la velocidad con un arrastre real.
        extern void BrushBarDragMove(int,int);extern void BrushBarDragRelease();
        const int rowY=view->y+view->height-view->ToolbarHeight()-view->BrushBarHeight()/2;
        const int cellWidth=(view->width-3*gapGS)/2;
        const int grabX = view->x+gapGS+cellWidth/2;
        const float initial = SpatialAnimationTimingValue(view,0);
        // Y spans two X segments. Its keys deliberately miss the selected end frame.
        SpatialCurveRef yRef = refs[0];
        yRef.component = yRef.axis = AnimY;
        extern std::vector<AnimProperty>& ActiveCurves(Object*);
        AnimProperty* yCurve = &ListProperty(ActiveCurves(m), AnimPosition, AnimY);
        keyFrame yKey;
        yKey.frame=1; yKey.value=8; yCurve->keyframes.push_back(yKey);
        yKey.frame=21; yKey.value=-12; yCurve->keyframes.push_back(yKey);
        ap=SpatialResolveCurve(refs[0],true);
        const AnimProperty originalX = *ap;
        if (!view->BrushBarClick(grabX,rowY)) {err="spatialcurves: falta la herramienta de velocidad";return false;}
        BrushBarDragMove(grabX+400*GlobalScale,rowY);
        BrushBarDragRelease();
        if (initial != 1 || SpatialAnimationTimingValue(view,0)!=5 || ap->mods.size()!=1 ||
            ap->EvalF(4,0)==values[3] || yCurve->mods.size()!=1) {
            err="spatialcurves: el arrastre no ajusto el tiempo del tramo en ambos ejes";return false;
        }
        SpatialAnimationTimingSet(view,1,0);
        for (int n=0;n<=80;++n) {
            const float frame=1+n*0.25f;
            // Y is a linear reference clock. Recover the original time from Y
            // and verify X is exactly on its original Bezier at that time.
            const float originalFrame=9-yCurve->EvalF(frame,0);
            if (fabsf(ap->EvalF(frame,0)-originalX.EvalF(originalFrame,0))>0.0002f ||
                ((n==0 || n>=40) && fabsf(originalFrame-frame)>0.0002f)) {
                err="spatialcurves: el cambio de velocidad deformo el recorrido";return false;
            }
        }
        const float beforeCancel = ap->EvalF(4,0);
        SpatialAnimationTimingBegin(view);
        SpatialAnimationTimingSet(view,0,0.5f);
        SpatialAnimationTimingEnd(view,true);
        if (ap->EvalF(4,0)!=beforeCancel) {err="spatialcurves: cancelar no restauro la velocidad";return false;}
        if (!SpatialAnimationTimingContext(view,grabX,rowY) || !OpenMenu || OpenMenu->items.size()!=1 ||
            !OpenMenu->Run(OpenMenu->items[0]->id)) {err="spatialcurves: falta borrar el modificador desde el slider";return false;}
        if(OpenMenu) OpenMenu->Close();
        if (!ap->mods.empty() || !yCurve->mods.empty() || ap->EvalF(4,0)!=originalX.EvalF(4,0)) {
            err="spatialcurves: borrar el modificador no restauro el tiempo original";return false;
        }
        UndoUndo();
        ap=SpatialResolveCurve(refs[0],true);
        if (ap->EvalF(4,0)!=beforeCancel) {err="spatialcurves: deshacer el borrado no restauro la velocidad";return false;}
        UndoRedo();
        SpatialResolveCurve(yRef,true)->keyframes.clear();
        m->pos.y = 0;
        ap=SpatialResolveCurve(refs[0],true);
        viewPortActive=savedActive;
        for(size_t i=0;i<view->ToolButtons.size();++i)
            if(view->ToolButtons[i]->help=="Keyframe")SpatialAnimationToolbarAction(view,view->ToolButtons[i]->role);
        SpatialKeyRef key;key.curve=refs[0];key.frame=11;
        std::vector<SpatialKeyRef> keys(1,key);SpatialSelectKeys(keys,false,false);
        CurrentFrame = 11;
        const int arrows[] = {W3dK_LEFT,W3dK_RIGHT,W3dK_DOWN,W3dK_UP,W3dK_UP,W3dK_UP,W3dK_DOWN};
        const int frames[] = {10,11,1,11,21,21,11};
        for (size_t i = 0; i < sizeof(arrows)/sizeof(arrows[0]); ++i) {
            view->event_key_down(arrows[i],false);
            if (CurrentFrame != frames[i] || !SpatialKeySelected(key.curve,11) ||
                fabsf(m->pos.x-ap->Eval(frames[i],0))>0.001f) {
                err="spatialcurves: las flechas no recorren la curva con el cabezal y el objeto";return false;
            }
        }
        {
            const Vector3 savedCursor=cursor3D.pos;
            Button* snap=NULL;
            view->ToolbarUpdate();
            for (size_t i=0;i<view->ToolButtons.size();++i)
                if (view->ToolButtons[i]->visible && view->ToolButtons[i]->help=="Snap") snap=view->ToolButtons[i];
            if(!snap || !snap->dropdown) {err="spatialcurves: el iman no abre las acciones del cursor";return false;}
            // El menu contextual y el iman de la barra deben compartir las acciones.
            SpatialAnimationContextMenu(view,100,100);
            int cursorRole=-1, selectionRole=-1;
            if(OpenMenu) for(size_t i=0;i<OpenMenu->items.size();++i){
                MenuItem* item=OpenMenu->items[i];
                if(item->text!=T("Snap") || !item->submenu) continue;
                for(size_t j=0;j<item->submenu->items.size();++j){
                    MenuItem* action=item->submenu->items[j];
                    if(action->text==T("Cursor to Selection")) cursorRole=action->id;
                    if(action->text==T("Selection to Cursor")) selectionRole=action->id;
                }
            }
            if(OpenMenu) OpenMenu->Close();
            if(cursorRole<0 || selectionRole<0){err="spatialcurves: faltan acciones del cursor en el menu contextual";return false;}
            SpatialAnimationToolbarAction(view,snap->role);
            if(!OpenMenu || !OpenMenu->Run(cursorRole)){err="spatialcurves: el iman no ejecuta cursor a seleccion";return false;}
            if(OpenMenu) OpenMenu->Close();
            if((cursor3D.pos-Vector3(values[10],0,0)).Length()>0.001f){
                err="spatialcurves: el cursor no quedo en el keyframe";return false;
            }
            std::vector<SpatialKeyRef> ends(2,key);ends[0].frame=1;ends[1].frame=21;
            SpatialSelectKeys(ends,false,false);
            cursor3D.pos=Vector3(4,0,0);
            const bool savedProp=g_prop.on;g_prop.on=true;
            SpatialAnimationToolbarAction(view,snap->role);
            if(!OpenMenu || !OpenMenu->Run(selectionRole)){err="spatialcurves: el iman no ejecuta seleccion a cursor";return false;}
            if(OpenMenu) OpenMenu->Close();
            ap=SpatialResolveCurve(refs[0],false);
            if(fabsf(ap->keyframes.Value(0)-2)>0.001f || fabsf(ap->keyframes.Value(2)-6)>0.001f ||
               fabsf(ap->keyframes.Value(1)-values[10])>0.001f || !g_prop.on){
                err="spatialcurves: el snap no traslado rigido solo los keyframes seleccionados";return false;
            }
            UndoUndo();
            ap=SpatialResolveCurve(refs[0],false);
            if(fabsf(ap->keyframes.Value(0)-1)>0.001f || fabsf(ap->keyframes.Value(2)-5)>0.001f){
                err="spatialcurves: deshacer el snap no restauro las claves";return false;
            }
            g_prop.on=savedProp;cursor3D.pos=savedCursor;
            SpatialSelectKeys(keys,false,false);
        }
        if (SpatialAnimationTimingMask(view) != 3 || !view->BrushBarHeight()) {
            err="spatialcurves: faltan los dos sliders de la clave intermedia";return false;
        }
        keys[0].frame=1;SpatialSelectKeys(keys,false,false);
        extern bool BrushBarCellCenter(ViewportBase*,int,int&,int&);
        int cellX,cellY;
        if (SpatialAnimationTimingMask(view)!=1 || !BrushBarCellCenter(view,0,cellX,cellY) ||
            abs(cellX-view->x-view->width/2)>2 || !view->BrushBarClick(cellX,cellY)) {
            err="spatialcurves: la primera clave no tiene un slider a todo el ancho";return false;
        }
        const float beforeDrag = SpatialAnimationTimingValue(view,0);
        BrushBarDragMove(cellX-50*GlobalScale,cellY);BrushBarDragRelease();
        if (fabsf(SpatialAnimationTimingValue(view,0)-beforeDrag+0.5f)>0.03f) {
            err="spatialcurves: el slider de salida no modifica el tramo correcto";return false;
        }
        SpatialAnimationTimingSet(view,0,beforeDrag);
        keys[0].frame=21;SpatialSelectKeys(keys,false,false);
        if (SpatialAnimationTimingMask(view)!=2 || !BrushBarCellCenter(view,1,cellX,cellY) ||
            abs(cellX-view->x-view->width/2)>2 || BrushBarCellCenter(view,0,cellX,cellY)) {
            err="spatialcurves: la ultima clave no tiene un slider de entrada a todo el ancho";return false;
        }
        keys[0].frame=11;SpatialSelectKeys(keys,false,false);
        SpatialAnimationToolbarSync(view);
        int transforms = 0;
        for (size_t i = 0; i < view->ToolButtons.size(); ++i) {
            Button* b = view->ToolButtons[i];
            if (b->visible && (b->help == "Move" || b->help == "Rotate" || b->help == "Scale")) ++transforms;
        }
        if (transforms != 3) {err="spatialcurves: faltan herramientas de transformacion abajo";return false;}
        Vector3 pivot;if(!SpatialAnimationPivot(view,pivot)){err="spatialcurves: sin pivote del keyframe";return false;}
        const bool prop=g_prop.on;g_prop.on=false;
        {
            const bool oldGizmo=g_gizmoOn;const int oldMode=GizmoMode();
            g_gizmoOn=true;GizmoSetMode(GizmoModeMove);
            float x,y;
            if (!GizmoHandleInScreen(view,GizmoAxisX,x,y)) { err="spatialcurves: falta la flecha X"; return false; }
            const int mx = view->x+(int)(x+0.5f), my = view->y+(int)(y+0.5f);
            Viewport3D* saved3D = Viewport3DActive;
            if (!GizmoDown(view,mx,my) || !GizmoMotion(view,mx+18,my)) { err="spatialcurves: no agarra la flecha X"; return false; }
            const float first = SpatialResolveCurve(refs[0])->Eval(11,0);
            view->event_mouse_motion(mx+36,my);
            const float second = SpatialResolveCurve(refs[0])->Eval(11,0);
            view->event_mouse_motion(mx+54,my);
            const float third = SpatialResolveCurve(refs[0])->Eval(11,0);
            GizmoRelease(view);
            if (fabsf(second-first)<0.001f || fabsf(third-second)<0.001f || SpatialAnimationMoving(view)) {
                err="spatialcurves: la flecha se detuvo durante el arrastre"; return false;
            }
            UndoUndo();
            Viewport3DActive=saved3D;
            SpatialSelectKeys(keys,false,false);
            if (!GizmoHandleInScreen(view,GizmoCenter,x,y) ||
                !SpatialAnimationTap(view,view->x+(int)(x+0.5f),view->y+(int)(y+0.5f)) ||
                GizmoMode()!=GizmoModeRotate) {
                err="spatialcurves: tocar el gizmo no cambio a rotacion";return false;
            }
            if (!SpatialAnimationTap(view,view->x+(int)(x+0.5f),view->y+(int)(y+0.5f)) ||
                GizmoMode()!=GizmoModeScale) {
                err="spatialcurves: tocar el gizmo no cambio a escala";return false;
            }
            g_gizmoOn=oldGizmo;GizmoSetMode(oldMode);
            ap=SpatialResolveCurve(refs[0],true);
            const keyFrame original=ap->keyframes.Key(1);
            ap->keyframes[1].handleType=HFree;
            ap->keyframes[1].inDF=-3;ap->keyframes[1].outDF=3;
            ap->keyframes[1].inDV=-1;ap->keyframes[1].outDV=1;
            SpatialAnimationStart(view,3,100,100);
            SpatialAnimationApply(view,Vector3(),Vector3(0,1,0),0,2);
            keyFrame changed=ap->keyframes.Key(1);
            if(fabsf(changed.value-original.value)>0.001f || fabsf(changed.inDV+2)>0.001f || fabsf(changed.outDV-2)>0.001f){
                err="spatialcurves: escalar la clave no escalo ambas manijas";return false;
            }
            SpatialAnimationRelease(view,true);
            SpatialAnimationStart(view,2,100,100);
            SpatialAnimationApply(view,Vector3(),Vector3(0,1,0),90,1);
            changed=ap->keyframes.Key(1);
            if(fabsf(changed.value-original.value)>0.001f || fabsf(changed.inDV)>0.001f || fabsf(changed.outDV)>0.001f){
                err="spatialcurves: rotar la clave no roto ambas manijas";return false;
            }
            SpatialAnimationRelease(view,true);
            ap->keyframes[1]=original;
        }
        // Los handles planos de las claves insertadas desde el viewport coinciden en el espacio 3D.
        // Comprobar que ambos controles visuales se pueden agarrar y editar sin mover la clave.
        {
            const keyFrame original = ap->keyframes.Key(1);
            ap->keyframes[1].handleType = HPlane;
            float sx, sy;
            if (!view->ProjectPoint(pivot, sx, sy)) {err="spatialcurves: clave fuera de la vista";return false;}
            extern Uint32 g_lastFingerTicks;
            const Uint32 savedFinger = g_lastFingerTicks;
            const bool savedShift = LShiftPressed;
            g_lastFingerTicks = 1;
            LShiftPressed = false;
            const int my = view->y + (int)(sy - 48.0f * 0.6f * GlobalScale + 0.5f);
            const int left = view->x + (int)(sx - 48.0f * 0.8f * GlobalScale + 0.5f);
            const int right = view->x + (int)(sx + 48.0f * 0.8f * GlobalScale + 0.5f);
            if (!SpatialAnimationDrag(view, right, my, true)) {err="spatialcurves: no se pudo agarrar el handle de salida";return false;}
            if (!SpatialAnimationHideGizmo(view)){err="spatialcurves: el gizmo tapa la manija durante un arrastre";return false;}
            SpatialAnimationApply(view, Vector3(1,0,0), Vector3(0,1,0), 0, 1);
            ap = SpatialResolveCurve(refs[0], false);
            keyFrame moved = ap->keyframes.Key(1);
            if (fabsf(moved.value-original.value)>0.001f || fabsf(moved.outDV-1)>0.001f || fabsf(moved.inDV)>0.001f) {
                err="spatialcurves: arrastrar la manija de salida modifico la clave u otro handle";return false;
            }
            // Two diagonal wraps must give the same tangent as a single uninterrupted drag.
            const int edgeX = view->x + view->width - borderGS, edgeY = view->y + borderGS;
            const int landingX = view->x + borderGS + 1, landingY = view->y + view->height - borderGS - 1;
            const int spanX = edgeX - landingX, spanY = edgeY - landingY;
            SpatialAnimationMotion(view, landingX + 20 + 2*spanX, landingY - 20 + 2*spanY);
            const float expected = ap->keyframes.Key(1).outDV;
            extern bool g_cursorIsFinger;
            const bool wasFinger = g_cursorIsFinger;
            g_cursorIsFinger = false;
            bool wrapped = true;
            for (int crossing = 0; crossing < 2; ++crossing) {
                SpatialAnimationMouseHandleMotion(view, edgeX, edgeY);
                wrapped = wrapped && lastMouseX == landingX && lastMouseY == landingY;
                const float atEdge = ap->keyframes.Key(1).outDV;
                SpatialAnimationMouseHandleMotion(view, landingX, landingY);
                wrapped = wrapped && fabsf(ap->keyframes.Key(1).outDV-atEdge) < 0.001f;
            }
            SpatialAnimationMouseHandleMotion(view, landingX + 20, landingY - 20);
            g_cursorIsFinger = wasFinger;
            if (!wrapped || fabsf(ap->keyframes.Key(1).outDV-expected) > 0.001f) {
                err="spatialcurves: el cruce del borde interrumpió el arrastre de la manija"; return false;
            }
            SpatialAnimationReleaseDrag(view, true);
            if (!SpatialAnimationTap(view, left, my)) {err="spatialcurves: no se pudo seleccionar la manija de entrada";return false;}
            LShiftPressed = true;
            if (!SpatialAnimationTap(view, right, my)) {err="spatialcurves: no se pudo sumar la manija de salida";return false;}
            LShiftPressed = false;
            SpatialAnimationStart(view, 1, right, my);
            SpatialAnimationApply(view, Vector3(2,0,0), Vector3(0,1,0), 0, 1);
            ap = SpatialResolveCurve(refs[0], false);
            moved = ap->keyframes.Key(1);
            if (fabsf(moved.value-original.value)>0.001f || fabsf(moved.outDV-2)>0.001f || fabsf(moved.inDV-2)>0.001f) {
                err="spatialcurves: no se movieron ambos handles seleccionados";return false;
            }
            SpatialAnimationRelease(view, true);
            ap = SpatialResolveCurve(refs[0], true);
            ap->keyframes[1] = original;
            g_lastFingerTicks = savedFinger;
            SpatialAnimationTap(view, view->x + (int)(sx + 0.5f), view->y + (int)(sy + 0.5f));
            LShiftPressed = savedShift;
        }
        SpatialAnimationStart(view,1,100,100);
        if(!SpatialAnimationMoving(view)){err="spatialcurves: no arranco el transform";return false;}
        view->ToolbarUpdate();
        std::vector<Button*> visibleTools;
        for (size_t i = 0; i < view->ToolButtons.size(); ++i)
            if (view->ToolButtons[i]->visible) visibleTools.push_back(view->ToolButtons[i]);
        if (visibleTools.size() < 5 || visibleTools[0]->role != TBR_Accept || visibleTools[1]->role != TBR_Cancel ||
            visibleTools[0]->tint != TbGreenBg() || visibleTools[1]->tint != TbRedBg() ||
            visibleTools[2]->role != TBR_AxisX || visibleTools[3]->role != TBR_AxisY || visibleTools[4]->role != TBR_AxisZ) {
            err="spatialcurves: la barra de transformacion no empieza con aceptar, cancelar y ejes"; return false;
        }
        SpatialAnimationToolbarAction(view, TBR_AxisY);
        Vector3 guideCenter, guideDirection; int guideAxis = -1;
        if (!SpatialAnimationAxisGuide(view, guideCenter, guideDirection, guideAxis) || guideAxis != 1 ||
            (guideDirection - Vector3(0,0,1)).Length() > 0.001f) {err="spatialcurves: falta la guia del eje Y";return false;}
        SpatialAnimationToolbarAction(view, TBR_AxisY);
        if (SpatialAnimationAxisGuide(view, guideCenter, guideDirection, guideAxis)) {err="spatialcurves: el eje no se desbloqueo";return false;}
        view->animationAxisLocked[0]=true;
        SpatialAnimationApply(view,Vector3(2,3,4),Vector3(0,1,0),0,1);
        ap=SpatialResolveCurve(refs[0],false);
        if(fabsf(ap->Eval(11,0)-values[10])>0.001f){err="spatialcurves: se movio un eje bloqueado";return false;}
        view->animationAxisLocked[0]=false;
        SpatialAnimationApply(view,Vector3(2,3,4),Vector3(0,1,0),0,1);
        ap=SpatialResolveCurve(refs[0],true);
        if(fabsf(ap->Eval(11,0)-values[10]-2)>0.001f){err="spatialcurves: el movimiento no actualizo X";return false;}
        if (CurrentFrame != 11 || (m->pos-Vector3(values[10]+2,3,4)).Length()>0.001f) {
            err="spatialcurves: el cubo no sigue la posición XYZ del gizmo durante el arrastre";return false;
        }
        SpatialAnimationRelease(view,true);
        ap=SpatialResolveCurve(refs[0],false);
        if(fabsf(ap->Eval(11,0)-values[10])>0.001f){err="spatialcurves: cancelar no restauro la curva";return false;}
        SpatialObjectCurves(m,refs);
        if (refs.size()!=1 || (m->pos-Vector3(values[10],0,0)).Length()>0.001f) {
            err="spatialcurves: cancelar dejó ejes o una pose del arrastre";return false;
        }
        const bool autoRedo = g_transformRedoAuto;
        g_transformRedoAuto = true;
        SpatialAnimationStart(view,1,100,100);
        SpatialAnimationTouchMotion(view,700,view->height-5,false);
        SpatialAnimationTouchMotion(view,700,view->height-5,true);
        ap=SpatialResolveCurve(refs[0],false);
        if(fabsf(ap->Eval(11,0)-values[10])>0.001f){err="spatialcurves: tocar la UI desplazo la clave";return false;}
        SpatialAnimationTouchAnchor(view,400,300);
        SpatialAnimationTouchMotion(view,400,300,true);
        if(fabsf(ap->Eval(11,0)-values[10])>0.001f){err="spatialcurves: apoyar de nuevo salto la clave";return false;}
        SpatialAnimationTouchEnd(view);
        SpatialAnimationApply(view,Vector3(2,3,4),Vector3(0,1,0),0,1);SpatialAnimationRelease(view,false);
        ap=SpatialResolveCurve(refs[0],false);
        if(fabsf(ap->Eval(11,0)-values[10]-2)>0.001f){err="spatialcurves: confirmar no guardo el movimiento";return false;}
        if (!TransformRedoOpen(view) || !view->ToolbarVisible() || !TransformRedoSet(0,3)) {
            err="spatialcurves: no se puede ajustar la ultima operacion";return false;
        }
        ap=SpatialResolveCurve(refs[0],false);
        if(fabsf(ap->Eval(11,0)-values[10]-3)>0.001f){err="spatialcurves: editar la tarjeta no reaplico el movimiento";return false;}
        SpatialAnimationToolbarAction(view,TBR_Cancel);
        ap=SpatialResolveCurve(refs[0],false);
        if(TransformRedoOpen(view) || fabsf(ap->Eval(11,0)-values[10])>0.001f){
            err="spatialcurves: cancelar desde la barra no restauro la clave";return false;
        }
        g_transformRedoAuto = autoRedo;
        SpatialAnimationStart(view,1,100,100);SpatialAnimationApply(view,Vector3(2,3,4),Vector3(0,1,0),0,1);SpatialAnimationRelease(view,false);
        ap=SpatialResolveCurve(refs[0],false);
        std::vector<AnimProperty*> picked;std::vector<int> indices;
        if(DopeKeysPicked(picked,indices,false)!=3){err="spatialcurves: Propiedades no ve las tres componentes de la clave espacial";return false;}
        DopeKeysSetInterp(KfLinear);ap=SpatialResolveCurve(refs[0],false);
        if(ap->keyframes.Key(1).Interpolation!=KfLinear){err="spatialcurves: la interpolacion compartida no cambio";return false;}
        view->animationAxisLocked[2]=true;
        g_prop.on=prop;SpatialAnimationSetMode(view,false);
        SpatialAnimationSetMode(view,true);
        if(!view->animationAxisLocked[2]){err="spatialcurves: se perdio el candado al cambiar de modo";return false;}
        view->animationAxisLocked[2]=false;
        SpatialAnimationSetMode(view,false);
        if (filters[0]->visible || filters[1]->visible || filters[2]->visible) {
            err="spatialcurves: los filtros siguen visibles fuera del modo curvas"; return false;
        }
        {
            Editor2D editor;
            editor.Resize(900, 600);
            if (SpatialAnimationCanEdit(&editor)) {err="spatialcurves: habilita curvas 2D con una malla 3D";return false;}
            UI* ui = new UI(NULL);
            Rect2D* rect = new Rect2D(ui, Vector3());
            DeselectAll(); rect->Select(); ActiveObj = rect;
            SpatialAnimationSetMode(&editor, true);
            editor.UpdateBar();
            Button* scale = NULL;
            for (size_t i = 0; i < editor.BarButtons.size(); ++i)
                if (editor.BarButtons[i]->visible && editor.BarButtons[i]->help == "Scale") scale = editor.BarButtons[i];
            if (!scale || !SpatialAnimationBarClick(&editor, scale->sx + scale->width / 2, scale->sy + scale->height / 2) || !scale->tint) {
                err="spatialcurves: no se pudo cambiar el filtro de curvas en 2D"; return false;
            }
            SpatialAnimationSetMode(&editor, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            viewPortActive = savedActive;
        }
        // Rotar el telefono y volver conserva el mismo viewport, su modo,
        // la seleccion y la operacion en curso.
        {
            extern bool g_w3dPhone;
            extern void LayoutOrientationForget();
            extern void LayoutScreenSize(int,int);
            const bool wasPhone = g_w3dPhone;
            ViewportBase* tree = rootViewport;
            extern Viewport3D* LayoutFirst3DOf(ViewportBase*);
            Viewport3D* live = LayoutFirst3DOf(tree);
            if (live && live != view && tree) {
                int w = tree->width, h = tree->height;
                g_w3dPhone = true; LayoutOrientationForget(); LayoutScreenSize(w,h);
                SpatialAnimationSetMode(live,true);
                SpatialSelectKeys(keys,false,false);
                SpatialAnimationStart(live,1,100,100);
                SpatialAnimationApply(live,Vector3(1,0,0),Vector3(0,1,0),0,1);
                const float pending = SpatialResolveCurve(refs[0])->Eval(11,0);
                tree->Resize(h,w); LayoutScreenSize(h,w);
                tree->Resize(w,h); LayoutScreenSize(w,h);
                if (rootViewport != tree || !SpatialAnimationMode(live) || !SpatialAnimationMoving(live) ||
                    fabsf(SpatialResolveCurve(refs[0])->Eval(11,0)-pending)>0.001f) {
                    err="spatialcurves: girar la pantalla perdio el transform";return false;
                }
                SpatialAnimationTouchAnchor(live,200,200);
                SpatialAnimationTouchMotion(live,200,200,true);
                if (fabsf(SpatialResolveCurve(refs[0])->Eval(11,0)-pending)>0.001f) {
                    err="spatialcurves: retomar tras girar movio la curva";return false;
                }
                SpatialAnimationRelease(live,true);
                SpatialAnimationSetMode(live,false);
                g_w3dPhone=wasPhone;LayoutOrientationForget();LayoutScreenSize(w,h);
                viewPortActive=savedActive;
            }
        }
        Timeline timeline;
        timeline.Resize(900,300); timeline.mode=Timeline::TL_MODE_CURVES; timeline.BuildDopeRows();
        bool grouped=false;
        for(size_t r=0;r<timeline.dopeRows.size();++r) {
            const Timeline::DopeRow& row=timeline.dopeRows[r];
            if(row.propId<0 && row.compId==AnimPosition && !row.keyExpansion.empty()) grouped=true;
        }
        if(!grouped){err="spatialcurves: falta el grupo Posicion";return false;}
        timeline.DopeSelectNone();
        key.frame=1; keys[0]=key; key.frame=11; keys.push_back(key);
        SpatialSelectKeys(keys,false,false);
        AnimationCurveCut(&timeline);
        if (SpatialResolveCurve(refs[0])->keyframes.size()!=3 || !SpatialKeySelected(key.curve,11)) {
            err="spatialcurves: la tijera del timeline usó o borró la selección 3D"; return false;
        }
        extern void _DopePickKeyFwd(const std::string&,int,int,int);
        _DopePickKeyFwd(key.curve.owner,key.curve.property,key.curve.component,1);
        _DopePickKeyFwd(key.curve.owner,key.curve.property,key.curve.component,11);
        AnimationCurveCut(&timeline);
        ap=SpatialResolveCurve(refs[0],false);
        if(ap->keyframes.size()!=4 || ap->keyframes.Frame(1)!=6){err="spatialcurves: tijera no corto en el punto medio";return false;}
        printf("      [spatialcurves] subdividir conserva la forma, mover solo X, cancelar, confirmar y propiedades OK\n");
        return true;
    }
    if (cmd == "kfmenu") {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "CuboKF"; m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = ObjectMode; state = editNavigation;
        ActiveAnimKind = 0; ActiveAnimMesh = NULL; ActiveAnimArm = NULL;
        // (a) MASCARA: solo rotacion -> ninguna curva de getPosition/getScale
        CurrentFrame = 7; m->pos.x = 3.0f; m->SetRotEuler(Vector3(0, 45.0f, 0)); m->scale.x = 2.0f;
        InsertKeyframeObject(KfChannelRot);
        int nPos = 0, nRot = 0, nScl = 0;
        for (size_t i = 0; i < AnimationObjects.size(); i++) {
            if (AnimationObjects[i].obj != (Object*)m) continue;
            for (size_t p = 0; p < AnimationObjects[i].Properties.size(); p++) {
                const AnimProperty& ap = AnimationObjects[i].Properties[p];
                int n = (int)ap.keyframes.size();
                if (ap.Property == AnimPosition) nPos += n;
                else if (ap.Property == AnimRotation) nRot += n;
                else if (ap.Property == AnimScale) nScl += n;
            }
        }
        bool maskOk = (nPos == 0 && nRot == 3 && nScl == 0);
        printf("      [kfmenu] KfCanalRot: keys pos=%d rot=%d scl=%d (esperado 0/3/0) %s\n", nPos, nRot, nScl, maskOk?"OK":"MAL");
        if (!maskOk) ok = false;
        // ... y "todos" agrega las otras dos (mismo frame, sin pisar la rotacion)
        InsertKeyframeObject(KfChannelAll);
        nPos = nRot = nScl = 0;
        for (size_t i = 0; i < AnimationObjects.size(); i++) {
            if (AnimationObjects[i].obj != (Object*)m) continue;
            for (size_t p = 0; p < AnimationObjects[i].Properties.size(); p++) {
                const AnimProperty& ap = AnimationObjects[i].Properties[p];
                int n = (int)ap.keyframes.size();
                if (ap.Property == AnimPosition) nPos += n;
                else if (ap.Property == AnimRotation) nRot += n;
                else if (ap.Property == AnimScale) nScl += n;
            }
        }
        bool allOk = (nPos == 3 && nRot == 3 && nScl == 3);
        printf("      [kfmenu] KfCanalTodos: keys pos=%d rot=%d scl=%d (esperado 3/3/3) %s\n", nPos, nRot, nScl, allOk?"OK":"MAL");
        if (!allOk) ok = false;
        // (b) las propiedades completas y los tres submenus por eje
        extern PopupMenu* MenuInsertKey;
        int nItems = MenuInsertKey ? (int)MenuInsertKey->items.size() : -1;
        bool itemsOk = (nItems == 7);
        printf("      [kfmenu] submenu de canales: items=%d (esperado 7:", nItems);
        if (MenuInsertKey) for (size_t i = 0; i < MenuInsertKey->items.size(); i++)
            printf(" '%s'(%d)", MenuInsertKey->items[i]->text.c_str(), MenuInsertKey->items[i]->id);
        printf(") %s\n", itemsOk?"OK":"MAL");
        if (!itemsOk) ok = false;
        if (!itemsOk || !MenuInsertKey->items[4]->lineUp) { err = "kfmenu: faltan los submenus de ejes"; return false; }
        const int props[] = { AnimPosition, AnimRotation, AnimScale };
        const int comps[] = { AnimX, AnimZ, AnimY };
        m->pos = Vector3(1, 2, 3);
        m->SetRotEuler(Vector3(10, 20, 30));
        m->scale = Vector3(2, 3, 4);
        for (int g = 0; g < 3; ++g) {
            for (int axis = 0; axis < 3; ++axis) {
                CurrentFrame = 30 + g * 3 + axis;
                LayoutMenuInsertKeyframe(100, 100);
                MenuInsertKey->selectIndex = 4 + g;
                LayoutKeyUI(LayoutKey::Enter, 0, 0);
                PopupMenu* sub = MenuInsertKey->openSubmenu;
                if (!sub || sub->items.size() != 3) { err = "kfmenu: submenu de ejes incompleto"; return false; }
                sub->selectIndex = axis;
                LayoutKeyUI(LayoutKey::Enter, 0, 0);
                int count = 0;
                bool correct = false;
                for (size_t i = 0; i < AnimationObjects.size(); ++i) {
                    if (AnimationObjects[i].obj != m) continue;
                    const std::vector<AnimProperty>& curves = AnimationObjects[i].Properties;
                    for (size_t p = 0; p < curves.size(); ++p) {
                        const AnimProperty& ap = curves[p];
                        for (size_t k = 0; k < ap.keyframes.size(); ++k) {
                            if (ap.keyframes.Frame(k) != CurrentFrame) continue;
                            ++count;
                            const Vector3& values = g == 0 ? m->pos : g == 1 ? m->rotEuler : m->scale;
                            if (ap.Property == props[g] && ap.component == comps[axis] &&
                                fabs(ap.Eval(CurrentFrame, 0.0f) - values[comps[axis]]) < 0.001f) correct = true;
                        }
                    }
                }
                if (count != 1 || !correct) { err = "kfmenu: el eje elegido no coincide con la curva insertada"; return false; }
            }
        }
        printf("      [kfmenu] los nueve ejes insertan una sola curva cada uno\n");
        // (c) OBJECT MODE: la 'i' ABRE el menu
        if (OpenMenu) OpenMenu->Close();
        LayoutMenuInsertKeyframe(100, 100);
        bool opensObj = (OpenMenu == MenuInsertKey);
        if (OpenMenu) OpenMenu->Close();
        // ... EDIT MODE (vertices): NO abre menu, inserta DIRECTO en la anim del objeto (que se crea sola)
        InteractionMode = EditMode; UpdateActiveEditMesh();
        CurrentFrame = 3;
        LayoutMenuInsertKeyframe(100, 100);
        bool notOpensVtx = (OpenMenu == NULL);
        int frames = (ActiveAnimKind == 3 && ActiveAnimMesh == m && !m->animations.empty() &&
                      m->animations[m->animations.size()-1]) ? (int)m->animations[m->animations.size()-1]->frames.size() : -1;
        bool insertedOk = (frames == 1);
        printf("      [kfmenu] I: ObjectMode abre menu=%d (esperado 1) | EditMode NO abre=%d (esperado 1) e inserta directo (frames=%d, esperado 1) %s\n",
               opensObj?1:0, notOpensVtx?1:0, frames, (opensObj && notOpensVtx && insertedOk)?"OK":"MAL");
        if (!opensObj || !notOpensVtx || !insertedOk) ok = false;
        // (c2) LAS TRES CAPAS de la MISMA animacion del objeto (pedido 1: "vertex animation",
        // "normal animation" y "animar los UV" no son tres tipos: son tres capas elegibles).
        {
            extern void VertexAnimInsertKeyframeNormals();
            extern void VertexAnimInsertKeyframeUV();
            CurrentFrame = 15; VertexAnimInsertKeyframeNormals();
            CurrentFrame = 25; VertexAnimInsertKeyframeUV();
            VertexAnimation* an = (ActiveAnimKind == 3 && ActiveAnimMesh == m && !m->animations.empty())
                                  ? m->animations[m->animations.size()-1] : NULL;
            int cPos = 0, cNrm = 0, cUV = 0;
            if (an) for (size_t k = 0; k < an->frames.size(); k++) {
                if (an->frames[k]->positions) cPos++;
                if (an->frames[k]->normals)   cNrm++;
                if (an->frames[k]->uvs)       cUV++;
            }
            // el keyframe de vertices captura posiciones + normales (UseNormals); el de normales suma
            // SOLO normales; el de UV solo el mapeo -> 1 / 2 / 1 y cada capa en su frame.
            bool layersOk = (an && cPos == 1 && cNrm == 2 && cUV == 1);
            printf("      [kfmenu] capas de la anim del objeto: frames con posiciones=%d normales=%d uv=%d (esperado 1/2/1) %s\n",
                   cPos, cNrm, cUV, layersOk?"OK":"MAL");
            if (!layersOk) ok = false;
        }
        InteractionMode = ObjectMode;
        // (d) POSE 3D: la I abre el menu y el canal elegido va al clip del armature
        {
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->name = "RigKF";
            { W3dBone b; b.name = "b0"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,1,0); a->bones.push_back(b); }
            PrepareAuthoredSkin(a);
            DeselectAll(); a->Select(); ActiveObj = (Object*)a;
            InteractionMode = PoseMode;
            a->bones[0].select = true; a->activeBone = 0;
            if (OpenMenu) OpenMenu->Close();
            LayoutMenuInsertKeyframe(100, 100);
            bool opensPose = (OpenMenu == MenuInsertKey);
            if (OpenMenu) OpenMenu->Close();
            CurrentFrame = 4; a->bones[0].poseR = Vector3(0, 20.0f, 0);
            InsertKeyframeContext(KfChannelRot);
            int kp = 0, kr = 0;
            if (a->activeAnim >= 0 && a->activeAnim < (int)a->animations.size()) {
                SkeletalAnimation* cl = a->animations[a->activeAnim];
                for (size_t t = 0; t < cl->tracks.size(); t++)
                    for (size_t q = 0; q < cl->tracks[t].Properties.size(); q++) {
                        int n = (int)cl->tracks[t].Properties[q].keyframes.size();
                        if (cl->tracks[t].Properties[q].Property == AnimPosition) kp += n;
                        else if (cl->tracks[t].Properties[q].Property == AnimRotation) kr += n;
                    }
            }
            bool poseOk = (opensPose && kp == 0 && kr == 3);
            printf("      [kfmenu] pose 3D: abre menu=%d | KfCanalRot -> keys pos=%d rot=%d (esperado 0/3) %s\n",
                   opensPose?1:0, kp, kr, poseOk?"OK":"MAL");
            if (!poseOk) { err = "kfmenu: no se crearon las curvas de la pose 3D"; return false; }
            CurrentFrame = 5;
            a->bones[0].poseT = Vector3(1, 2, 3);
            InsertKeyframeContext(KfChannelAxis(KfChannelLoc, AnimY));
            SkeletalAnimation* cl = a->animations[a->activeAnim];
            int poseAxisCount = 0;
            for (size_t t = 0; t < cl->tracks.size(); ++t) {
                const std::vector<AnimProperty>& curves = cl->tracks[t].Properties;
                for (size_t p = 0; p < curves.size(); ++p) {
                    const AnimProperty& ap = curves[p];
                    if (ap.Property != AnimPosition) continue;
                    if (ap.component != AnimZ || fabs(ap.Eval(5, 0.0f) - 3.0f) > 0.001f) {
                        err = "kfmenu: eje Y de la pose 3D incorrecto"; return false;
                    }
                    poseAxisCount += (int)ap.keyframes.size();
                }
            }
            if (poseAxisCount != 1) { err = "kfmenu: la pose 3D debe keyear una componente"; return false; }
            InteractionMode = ObjectMode;
        }
        // (e) POSE 2D (UV editor en modo Pose): la I abre el menu y el canal va al CLIP del rig 2D
        {
            Mesh* mp = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            mp->name = "Rig2DKF"; mp->GenerateRender();
            DeselectAll(); mp->Select(); ActiveObj = mp;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            UVEditor* uvp = new UVEditor(); uvp->x = 0; uvp->y = 0; uvp->Resize(900, 600);
            uvp->Armature2DCreate(mp);
            uvp->uvMode = UVModePose;
            mp->Arm2DBones()[0].select = true; mp->Arm2DActiveBone() = 0;
            if (OpenMenu) OpenMenu->Close();
            LayoutMenuInsertKeyframe(100, 100, true);   // true = lo pide el UV editor
            bool opens2D = (OpenMenu == LayoutInsertKeyMenu(true));
            if (OpenMenu) OpenMenu->Close();
            // ... y la MISMA I desde el 3D (que sigue en Edit Mode) keyframea VERTICES, no la pose 2D:
            // el contexto lo da QUIEN pide, no el estado global.
            if (OpenMenu) OpenMenu->Close();
            LayoutMenuInsertKeyframe(100, 100, false);
            bool notOpens3D = (OpenMenu == NULL);
            if (OpenMenu) OpenMenu->Close();
            CurrentFrame = 9; mp->Arm2DBones()[0].poseTU = 0.15f;
            InsertKeyframeContext(KfChannelLoc, true);
            Armature2DAnimation* c2d = Arm2DActiveClip(mp);
            int k2p = 0, k2r = 0, k2s = 0;
            if (c2d && !c2d->tracks.empty())
                for (size_t q = 0; q < c2d->tracks[0].Properties.size(); q++) {
                    const AnimProperty& ap = c2d->tracks[0].Properties[q];
                    int n = (int)ap.keyframes.size();
                    if (ap.Property == AnimPosition) k2p += n;
                    else if (ap.Property == AnimRotation) k2r += n;
                    else if (ap.Property == AnimScale) k2s += n;
                }
            bool pose2dOk = (opens2D && notOpens3D && c2d && k2p == 2 && k2r == 0 && k2s == 0 && ActiveAnimKind == 4 && ActiveAnimMesh == mp);
            printf("      [kfmenu] pose 2D: la I del UV abre menu=%d | la I del 3D (Edit Mode) NO abre=%d | KfCanalLoc -> keys posU/V=%d rot=%d escala=%d (esperado 2/0/0) | timeline kind=%d (esperado 4) %s\n",
                   opens2D?1:0, notOpens3D?1:0, k2p, k2r, k2s, ActiveAnimKind, pose2dOk?"OK":"MAL");
            if (!pose2dOk) { err = "kfmenu: no se crearon las curvas de la pose 2D"; return false; }
            CurrentFrame = 10;
            mp->Arm2DBones()[0].poseTV = 0.25f;
            LayoutMenuInsertKeyframe(100, 100, true);
            PopupMenu* menu2d = LayoutInsertKeyMenu(true);
            menu2d->selectIndex = 4;
            LayoutKeyUI(LayoutKey::Enter, 0, 0);
            if (!menu2d->openSubmenu || menu2d->openSubmenu->items.size() != 2) {
                err = "kfmenu: submenu UV incompleto"; return false;
            }
            menu2d->openSubmenu->selectIndex = 1;
            LayoutKeyUI(LayoutKey::Enter, 0, 0);
            int uvAxisCount = 0;
            for (size_t p = 0; p < c2d->tracks[0].Properties.size(); ++p) {
                const AnimProperty& ap = c2d->tracks[0].Properties[p];
                for (size_t k = 0; k < ap.keyframes.size(); ++k) {
                    if (ap.keyframes.Frame(k) != 10) continue;
                    if (ap.Property != AnimPosition || ap.component != AnimY || fabs(ap.Eval(10, 0.0f) - 0.25f) > 0.001f) {
                        err = "kfmenu: eje V de la pose 2D incorrecto"; return false;
                    }
                    ++uvAxisCount;
                }
            }
            if (uvAxisCount != 1) { err = "kfmenu: la pose 2D debe keyear una componente"; return false; }
            uvp->uvMode = UVModeEdit;
            InteractionMode = ObjectMode;
            ActiveAnimKind = 0; ActiveAnimMesh = NULL;
        }
        if (!ok) { err = "kfmenu: el menu/mascara de Insert Keyframe no se comporta como se espera"; return false; }
        printf("      [kfmenu] OK (mascara de canales + submenus por eje + contexto objeto/pose3D/pose2D + la I directa en vertices)\n");
        return true;
    }

    handled = false;
    return false;
}
