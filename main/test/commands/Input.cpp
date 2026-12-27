#include "ViewPorts/TransformUI.h"
#include "ViewPorts/PoseTransform.h"
#include "edit/BoneEdit.h"
#include "Helpers.h"
#include "ViewPorts/PopUp/ShortcutsPopup.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "app/W3dShortcuts.h"
#include "test/W3dScript.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "ViewPorts/PopUp/TransformRedoPanel.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "input/W3dTouch.h"
#include "app/W3dTouchEditor.h"
#include "ViewPorts/Pick3D.h"
#include "edit/BoxSelect.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/SpatialAnimation.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/Gizmo.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "base/W3dNoNearFar.h"

extern int W3dActiveFingers();

bool ScriptInputCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "sensitivityis") {
        float expected;
        if (!(ss >> expected) || !(fabsf(TransformSensitivity() - expected) < 0.0001f)) {
            err = "Unexpected transform sensitivity: " + std::to_string(TransformSensitivity());
            return false;
        }
        return true;
    }
    if (cmd == "scalegesturevalue") {
        float expected;
        if (!(ss >> expected) || state != EditScale) { err = "No active scale gesture"; return false; }
        float value = 0;
        if (PoseHeaderMode()) value = PoseHeaderValue();
        else if (BoneXformMode()) value = BoneXformHeaderValue();
        else if (EditXformActive()) value = EditXformScaleFactor();
        else if (ActiveObj) value = ActiveObj->scale.x;
        if (fabsf(value - expected) > 0.001f) {
            printf("      scale %.6g, expected %.6g\n", value, expected);
            err = "Incorrect scale after pointer gesture";
            return false;
        }
        return true;
    }
    // ---- touchpaint : pintura TACTIL en el viewport 3D: al apoyar un dedo el trazo queda pendiente; un 2do dedo
    //      lo cancela (gesto de camara), el movimiento respeta la espera, soltar sin mover pinta una pasada; con
    //      mouse se pinta al instante ----
    if (cmd == "touchpaint") {
        bool ok = true; std::string e2;
        extern bool g_lastDownTouch; extern void W3dSimulateFingers(int); extern int WP3DPaintState(); extern void WP3DPaintTick(Viewport3D*);
        extern bool leftMouseDown; extern int lastMouseX, lastMouseY;
        if (!W3dRunCommand("add cube", e2)) { err = "touchpaint: " + e2; return false; }
        if (!W3dRunCommand("selobj Cubo.001", e2) && !W3dRunCommand("selobj Cubo", e2)) { err = "touchpaint: sin cubo"; return false; }
        if (!W3dRunCommand("mode vertex", e2)) { err = "touchpaint: " + e2; return false; }
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "touchpaint: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        const int x0 = vp->x + vp->width / 2, y0 = vp->y + vp->height / 2;
        struct TP { static void Down(Viewport3D* vp, int x, int y, bool touch) { extern bool g_lastDownTouch; extern bool leftMouseDown; extern int lastMouseX, lastMouseY;
                lastMouseX = x; lastMouseY = y; leftMouseDown = true; g_lastDownTouch = touch; vp->button_left(); }
                    static void Up(Viewport3D* vp) { extern bool leftMouseDown; leftMouseDown = false; vp->mouse_button_up(1); } };
        // (A) 2do dedo durante la espera: no se pinta nada
        W3dSimulateFingers(1); TP::Down(vp, x0, y0, true); const int eA1 = WP3DPaintState();
        W3dSimulateFingers(2); vp->event_mouse_motion(x0 + 1, y0); const int eA2 = WP3DPaintState();
        TP::Up(vp); const int eA3 = WP3DPaintState();
        { const bool good = eA1 == 1 && eA2 == 0 && eA3 == 0;
          printf("      [touchpaint] dedo + 2do dedo: al apoyar=%d (esp 1 esperando), con 2 dedos=%d (esp 0), al soltar=%d (esp 0: no pinto) -> %s\n", eA1, eA2, eA3, good ? "OK" : "MAL"); if (!good) ok = false; }
        // (B) un movimiento rápido no se adelanta al posible segundo dedo
        W3dSimulateFingers(1); TP::Down(vp, x0, y0, true); const int eB1 = WP3DPaintState();
        vp->event_mouse_motion(x0 + 40, y0); const int eB2 = WP3DPaintState();
        TP::Up(vp); const int eB3 = WP3DPaintState();
        { const bool good = eB1 == 1 && eB2 == 1 && eB3 == 0;
          printf("      [touchpaint] dedo que se mueve: apoyar=%d, mover=%d (esp 1 esperando), soltar=%d -> %s\n", eB1, eB2, eB3, good ? "OK" : "MAL"); if (!good) ok = false; }
        // (C) el dedo se queda quieto: pasada la espera arranca solo
        TP::Down(vp, x0, y0, true); const int eC1 = WP3DPaintState();
        SDL_Delay(230); WP3DPaintTick(vp); const int eC2 = WP3DPaintState();
        TP::Up(vp); const int eC3 = WP3DPaintState();
        { const bool good = eC1 == 1 && eC2 == 2 && eC3 == 0;
          printf("      [touchpaint] dedo quieto: apoyar=%d, tras la espera=%d (esp 2), soltar=%d -> %s\n", eC1, eC2, eC3, good ? "OK" : "MAL"); if (!good) ok = false; }
        // (D) tap: soltar sin mover pinta una pasada y cierra
        TP::Down(vp, x0, y0, true); const int eD1 = WP3DPaintState(); TP::Up(vp); const int eD2 = WP3DPaintState();
        { const bool good = eD1 == 1 && eD2 == 0;
          printf("      [touchpaint] tap: apoyar=%d, soltar=%d (esp 1, 0) -> %s\n", eD1, eD2, good ? "OK" : "MAL"); if (!good) ok = false; }
        // (E) mouse: pinta al instante
        W3dSimulateFingers(-1); TP::Down(vp, x0, y0, false); const int eE1 = WP3DPaintState(); TP::Up(vp);
        { const bool good = eE1 == 2;
          printf("      [touchpaint] mouse: al apretar=%d (esp 2: pinta al instante) -> %s\n", eE1, good ? "OK" : "MAL"); if (!good) ok = false; }
        g_lastDownTouch = false; leftMouseDown = false; W3dSimulateFingers(-1);
        W3dRunCommand("mode object", e2);
        UndoClear();
        if (!ok) { err = "touchpaint: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- gizmotest : el gizmo de mover: agarrar una flecha mueve solo en ese eje, un cuadrado en su plano,
    //      el circulo libre; soltar confirma (con undo); en Edit Mode mueve los verts seleccionados ----
    // ---- gizmocamtest : mirando POR LA CAMARA el gizmo mide lo mismo en pantalla aunque cambie la orbita del
    //      visor (orbitDistance) o el zoom de inspeccion. Antes las cuentas usaban la lente del visor y no la de
    //      la camara: al zoomear el gizmo se agrandaba/achicaba mal.
    if (cmd == "gizmocamtest") {
        std::string e2;
        if (!W3dRunCommand("selobj Cubo", e2)) { err = "gizmocamtest: sin cubo"; return false; }
        if (!W3dRunCommand("vpcamera on", e2)) { err = "gizmocamtest: " + e2; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        struct GZ { static float Length(Viewport3D* vp) { float cx, cy, ax, ay;
            if (!GizmoHandleInScreen(vp, GizmoCenter, cx, cy) || !GizmoHandleInScreen(vp, GizmoAxisZ, ax, ay)) return -1.0f;
            return sqrtf((ax - cx) * (ax - cx) + (ay - cy) * (ay - cy)); } };
        const float l0 = GZ::Length(vp);
        const float od = vp->orbitDistance; vp->orbitDistance = od * 4.0f;
        const float l1 = GZ::Length(vp);
        vp->orbitDistance = od; const float z0 = vp->camViewZoom; vp->camViewZoom = 2.5f;
        const float l2 = GZ::Length(vp);
        vp->camViewZoom = z0;
        W3dRunCommand("vpcamera off", e2);
        // tolerancia 3%: el gizmo cambia de tamanio en MUNDO y la perspectiva lo escorza un poquito distinto
        const bool ok = l0 > 1.0f && fabsf(l1 - l0) < l0 * 0.03f && fabsf(l2 - l0) < l0 * 0.03f;
        printf("      [gizmocamtest] largo en px: base=%.2f orbita x4=%.2f zoom 2.5=%.2f -> %s\n", l0, l1, l2, ok ? "OK" : "MAL");
        if (!ok) { err = "gizmocamtest: el gizmo cambia de tamanio en pantalla mirando por la camara"; return false; }
        return true;
    }
    // gizmo2d: el GIZMO 2D (Gizmo.h) en las CURVAS del timeline, el DOPE SHEET y el editor UV. Aparece sobre el pivote
    // del menu Pivot; las flechas mueven en UN eje; el anillo rota; las puntas cuadradas escalan; un toque quieto pasa al
    // modo siguiente; soltar confirma y deshacer vuelve. Escena: posX con claves en 1 / 10 / 20 (valores 0 / 10 / 0)
    if (cmd == "gizmo2d") {
        extern bool leftMouseDown; extern int CurrentFrame;
        bool ok = true; std::string e2;
        #define G2_SHOW(cond, that) do { const bool _c = (cond); printf("      [gizmo2d] %-70s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        const bool gizmoPrev = g_gizmoOn; g_gizmoOn = true;
        struct G2 {
            // apretar (lx, ly LOCALES), arrastrar (ddx, ddy) en 4 pasos y soltar
            static void Drag(ViewportBase* vp, float lx, float ly, float ddx, float ddy) {
                const int mx = vp->x + (int)(lx + 0.5f), my = vp->y + (int)(ly + 0.5f);
                vp->event_mouse_motion(mx, my);
                leftMouseDown = true; vp->button_left();
                for (int k = 1; k <= 4; k++) vp->event_mouse_motion(mx + (int)(ddx * k / 4.0f), my + (int)(ddy * k / 4.0f));
                leftMouseDown = false; vp->mouse_button_up(1);
            }
            static std::string Keys(const AnimProperty* ap) {
                char b[160]; b[0] = 0; std::string r;
                for (size_t i = 0; i < ap->keyframes.size(); i++) { snprintf(b, sizeof b, "%s(%d, %.2f)", i ? " " : "", ap->keyframes[i].frame, ap->keyframes[i].value); r += b; }
                return r;
            }
        };
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(1200, 500);
        tl->ChangeMode(true); tl->BuildDopeRows(); tl->Render();
        int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
        AnimProperty* ap = rx >= 0 ? tl->RowCurve(tl->dopeRows[(size_t)rx]) : NULL;
        if (!ap || ap->keyframes.size() != 3) { delete tl; g_gizmoOn = gizmoPrev; err = "gizmo2d: la curva posX no tiene 3 claves"; return false; }
        tl->ViewApply(40.0f, -2.0f, 20.0f, 5.0f);   // 40 px por frame desde el -2; 20 px por unidad, el 5 al medio
        tl->DopeSetPivot(0); tl->DopeSelectAll(); tl->Render();
        const std::string orig = G2::Keys(ap);
        float lx = 0, ly = 0;
        // 1) el gizmo esta en el CENTRO de las claves elegidas
        { const bool has = Gizmo2DHandleInScreen(tl, Gizmo2DCenter, lx, ly);
          G2_SHOW(has && fabsf(lx - tl->FrameToX(10.5f)) < 1.0f && fabsf(ly - tl->ValueToY(5.0f)) < 1.0f,
                 "curvas: el gizmo esta en el centro de las claves (frame 10.5, valor 5)"); }
        // 2) MOVER con la flecha X: +3 frames, el valor quieto; soltar confirma; deshacer vuelve
        Gizmo2DSetMode(0);
        { Gizmo2DHandleInScreen(tl, Gizmo2DAxisX, lx, ly);
          G2::Drag(tl, lx, ly, tl->pxPerFrame * 3.0f, 25.0f);
          const bool good = ap->keyframes[0].frame == 4 && ap->keyframes[1].frame == 13 && ap->keyframes[2].frame == 23 &&
                            fabsf(ap->keyframes[1].value - 10.0f) < 1e-4f && !DopeXformActive() && !Gizmo2DDragging();
          printf("      [gizmo2d]   flecha X: %s\n", G2::Keys(ap).c_str());
          G2_SHOW(good, "flecha X (roja): +3 frames, el valor no cambia, soltar confirma");
          W3dRunCommand("undo", e2);
          G2_SHOW(G2::Keys(ap) == orig, "deshacer vuelve las claves");
          tl->DopeSelectAll(); }   // (deshacer deja los keyframes sin elegir)
        // 3) MOVER con la flecha Y: 40 px para arriba = +2 en el valor, los frames quietos
        { tl->Render(); Gizmo2DHandleInScreen(tl, Gizmo2DAxisY, lx, ly);
          G2::Drag(tl, lx, ly, 15.0f, -40.0f);
          const bool good = ap->keyframes[0].frame == 1 && ap->keyframes[2].frame == 20 &&
                            fabsf(ap->keyframes[0].value - 2.0f) < 1e-3f && fabsf(ap->keyframes[1].value - 12.0f) < 1e-3f;
          printf("      [gizmo2d]   flecha Y: %s\n", G2::Keys(ap).c_str());
          G2_SHOW(good, "flecha Y (verde): +2 en el valor, los frames no cambian");
          W3dRunCommand("undo", e2); tl->DopeSelectAll(); }
        // 4) un TOQUE quieto sobre el gizmo pasa al modo siguiente (mover -> rotar) y no toca nada
        { tl->Render(); Gizmo2DHandleInScreen(tl, Gizmo2DCenter, lx, ly);
          G2::Drag(tl, lx, ly, 0.0f, 0.0f);
          G2_SHOW(Gizmo2DMode() == 1 && G2::Keys(ap) == orig && !DopeXformActive(), "toque quieto en el centro: pasa a ROTAR sin mover nada"); }
        // 5) ROTAR con el anillo: 20 grados alrededor del pivote (con un cuarto de vuelta dos claves caerian en el mismo
        //    frame y se pisarian, como con la R)
        { tl->Render(); float px, py; Gizmo2DHandleInScreen(tl, Gizmo2DCenter, px, py); Gizmo2DHandleInScreen(tl, Gizmo2DRing, lx, ly);
          const int mx = tl->x + (int)lx, my = tl->y + (int)ly;
          tl->event_mouse_motion(mx, my); leftMouseDown = true; tl->button_left();
          const float r = sqrtf((lx - px) * (lx - px) + (ly - py) * (ly - py)), a0 = atan2f(ly - py, lx - px);
          for (int k = 1; k <= 8; k++) { const float a = a0 + 0.3490659f * k / 8.0f;
              tl->event_mouse_motion(tl->x + (int)(px + cosf(a) * r), tl->y + (int)(py + sinf(a) * r)); }
          leftMouseDown = false; tl->mouse_button_up(1);
          const bool turn = G2::Keys(ap) != orig && ap->keyframes.size() == 3;
          printf("      [gizmo2d]   rotar: %s\n", G2::Keys(ap).c_str());
          G2_SHOW(turn, "anillo (azul): rota las claves alrededor del pivote");
          W3dRunCommand("undo", e2);
          G2_SHOW(G2::Keys(ap) == orig, "deshacer vuelve las claves");
          tl->DopeSelectAll(); }   // (deshacer deja los keyframes sin elegir)
        // 6) ESCALAR con la punta cuadrada X: x2 en el tiempo desde el frame 10.5, el valor quieto
        { Gizmo2DSetMode(2); tl->Render(); float px, py; Gizmo2DHandleInScreen(tl, Gizmo2DCenter, px, py); Gizmo2DHandleInScreen(tl, Gizmo2DAxisX, lx, ly);
          G2::Drag(tl, lx, ly, lx - px, 0.0f);
          const bool good = ap->keyframes[0].frame <= -7 && ap->keyframes[2].frame >= 29 && fabsf(ap->keyframes[1].value - 10.0f) < 1e-4f;
          printf("      [gizmo2d]   escalar X: %s\n", G2::Keys(ap).c_str());
          G2_SHOW(good, "punta cuadrada X: x2 en el tiempo desde el pivote, el valor no cambia");
          W3dRunCommand("undo", e2); tl->DopeSelectAll(); }
        // 7) el menu PIVOT mueve el gizmo: Current Frame / Median Point
        { CurrentFrame = 1; tl->DopeSetPivot(1); tl->Render(); Gizmo2DHandleInScreen(tl, Gizmo2DCenter, lx, ly);
          G2_SHOW(fabsf(lx - tl->FrameToX(1.0f)) < 1.0f && fabsf(ly - tl->ValueToY(5.0f)) < 1.0f, "Pivot = Current Frame: el gizmo va al frame actual");
          tl->DopeSetPivot(2); tl->Render(); Gizmo2DHandleInScreen(tl, Gizmo2DCenter, lx, ly);
          G2_SHOW(fabsf(lx - tl->FrameToX(31.0f / 3.0f)) < 1.0f && fabsf(ly - tl->ValueToY(10.0f / 3.0f)) < 1.0f, "Pivot = Median Point: el promedio de las claves");
          tl->DopeSetPivot(0); }
        // 8) DOPE SHEET: sin eje Y ni rotar; la flecha X mueve en el tiempo
        { tl->ChangeMode(false); tl->BuildDopeRows(); tl->DopeSelectAll(); Gizmo2DSetMode(1); tl->Render();
          float yx, yy;
          G2_SHOW(!Gizmo2DHandleInScreen(tl, Gizmo2DAxisY, yx, yy), "dope sheet: no hay flecha Y (solo el eje del tiempo)");
          Gizmo2DSetMode(0); tl->Render(); Gizmo2DHandleInScreen(tl, Gizmo2DAxisX, lx, ly);
          G2::Drag(tl, lx, ly, tl->pxPerFrame * 2.0f, 0.0f);
          G2_SHOW(ap->keyframes[0].frame == 3 && ap->keyframes[2].frame == 22, "dope sheet: la flecha X corre las claves 2 frames");
          W3dRunCommand("undo", e2); tl->DopeSelectAll(); }
        delete tl;
        // 9) EDITOR UV: la flecha X mueve los UVs elegidos solo en U
        { Mesh* m = ScriptActiveMesh();
          if (!m || !m->uv) { ok = false; printf("      [gizmo2d] UV: sin malla con UVs MAL\n"); }
          else {
              W3dRunCommand("mode edit", e2); m->EnsureEdit();
              if (m->edit) m->edit->SelectAll(true);
              UVEditor* uv = new UVEditor(); uv->uvMode = UVModeEdit; uv->x = 0; uv->y = 0; uv->Resize(900, 600);
              uv->uvSelMode = SelVertex; uv->SyncFilter3D(m);
              for (int i = 0; i < m->vertexSize; i++) m->uvSelVert[i] = 1;
              std::vector<float> before(m->uv, m->uv + m->vertexSize * 2);
              float cx, cy, sc; uv->ParamsUV(cx, cy, sc);
              const bool has = Gizmo2DHandleInScreen(uv, Gizmo2DAxisX, lx, ly);
              Gizmo2DSetMode(0);
              G2::Drag(uv, lx, ly, sc * 0.25f, 30.0f);   // un cuarto de la textura a la derecha
              bool onlyU = has;
              for (int i = 0; i < m->vertexSize && onlyU; i++)
                  onlyU = fabsf(m->uv[i*2] - (before[i*2] + 0.25f)) < 0.01f && fabsf(m->uv[i*2+1] - before[i*2+1]) < 1e-5f;
              G2_SHOW(onlyU && !uv->uvXform, "editor UV: la flecha X corre los UVs 1/4 en U, la V no cambia, soltar confirma");
              W3dRunCommand("undo", e2);
              bool returned = true; for (int i = 0; i < m->vertexSize * 2 && returned; i++) returned = fabsf(m->uv[i] - before[i]) < 1e-5f;
              G2_SHOW(returned, "editor UV: deshacer vuelve los UVs");
              delete uv;
              W3dRunCommand("mode object", e2);
          } }
        Gizmo2DSetMode(0); g_gizmoOn = gizmoPrev;
        #undef G2_SHOW
        if (!ok) { err = "gizmo2d: ver los MAL de arriba"; return false; }
        return true;
    }
    // gizmoescalalocal: la ESCALA de un objeto es siempre local, asi que el gizmo de ESCALAR va con los ejes del objeto
    // aunque el menu diga Global (un objeto girado 45 grados: la flecha roja apunta a SU X), y arrastrarla estira solo
    // su X. Los de mover siguen el menu (Global: la X del mundo)
    if (cmd == "gizmoscalelocal") {
        bool ok = true; std::string e2;
        Object* o = ActiveObj;
        if (!o || !viewPortActive || viewPortActive->ViewportKind() != 1) { err = "gizmoscalelocal: sin objeto activo o sin vista 3D activa"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        const int orientPrev = transformOrientation; const int modePrev = GizmoMode(); const bool onPrev = g_gizmoOn;
        g_gizmoOn = true; transformOrientation = GlobalOrient;
        o->SetRotAxisAngle(Vector3(0, 1, 0), 45.0f);
        // direccion en pantalla de la flecha X del gizmo (del centro a la manija) contra la de un eje del mundo
        struct GE { static bool Dir(Viewport3D* vp, const Vector3& c, const Vector3& e, float& ax, float& ay) {
                        float x0, y0, x1, y1; if (!vp->ProjectPoint(c, x0, y0) || !vp->ProjectPoint(c + e, x1, y1)) return false;
                        ax = x1 - x0; ay = y1 - y0; const float l = sqrtf(ax * ax + ay * ay); if (l < 1e-4f) return false; ax /= l; ay /= l; return true; }
                    static float Degrees(float ax, float ay, float bx, float by) { float d = ax * bx + ay * by; if (d > 1) d = 1; if (d < -1) d = -1; return acosf(d) * 57.29578f; } };
        Matrix4 W; o->GetWorldMatrix(W);
        const Vector3 xLocal = Vector3(W.m[0], W.m[1], W.m[2]).Normalized();
        float cx, cy, hx, hy, lx, ly, gx, gy;
        GizmoSetMode(GizmoModeScale);
        const bool has = GizmoHandleInScreen(vp, GizmoCenter, cx, cy) && GizmoHandleInScreen(vp, GizmoAxisX, hx, hy);
        float fx = hx - cx, fy = hy - cy; { const float l = sqrtf(fx * fx + fy * fy); if (l > 1e-4f) { fx /= l; fy /= l; } }
        const bool dl = GE::Dir(vp, o->pos, xLocal, lx, ly), dg = GE::Dir(vp, o->pos, Vector3(1, 0, 0), gx, gy);
        const float aLocal = GE::Degrees(fx, fy, lx, ly), aGlobal = GE::Degrees(fx, fy, gx, gy);
        const bool stillLocal = has && dl && dg && aLocal < 3.0f && aGlobal > 10.0f;
        printf("      [gizmoescalalocal] escalar con el menu en Global: la flecha roja esta a %.1f grados de la X del objeto y a %.1f de la del mundo -> %s\n",
               aLocal, aGlobal, stillLocal ? "OK" : "MAL");
        if (!stillLocal) ok = false;
        // arrastrar la flecha roja hacia afuera: crece SOLO la escala X del objeto
        { const Vector3 s0 = o->scale;
          const int mx = vp->x + (int)(hx + 0.5f), my = vp->y + (int)(hy + 0.5f);
          const bool grabbed = GizmoDown(vp, mx, my);
          for (int k = 1; k <= 4; k++) GizmoMotion(vp, mx + (int)(fx * 15.0f * k), my + (int)(fy * 15.0f * k));
          vp->mouse_button_up(1);
          const Vector3 s1 = o->scale;
          const bool onlyX = grabbed && s1.x > s0.x * 1.1f && fabsf(s1.y - s0.y) < 1e-4f && fabsf(s1.z - s0.z) < 1e-4f && state == editNavigation;
          printf("      [gizmoescalalocal] arrastrar la flecha roja: escala (%.2f,%.2f,%.2f) -> (%.2f,%.2f,%.2f) -> %s\n",
                 s0.x, s0.y, s0.z, s1.x, s1.y, s1.z, onlyX ? "OK" : "MAL");
          if (!onlyX) ok = false;
          W3dRunCommand("undo", e2); }
        // MOVER sigue el menu: en Global, la X del mundo
        { GizmoSetMode(GizmoModeMove);
          GizmoHandleInScreen(vp, GizmoCenter, cx, cy); GizmoHandleInScreen(vp, GizmoAxisX, hx, hy);
          float mx2 = hx - cx, my2 = hy - cy; const float l = sqrtf(mx2 * mx2 + my2 * my2); if (l > 1e-4f) { mx2 /= l; my2 /= l; }
          const bool global = GE::Degrees(mx2, my2, gx, gy) < 3.0f;
          printf("      [gizmoescalalocal] mover con el menu en Global: la flecha roja sigue la X del mundo -> %s\n", global ? "OK" : "MAL");
          if (!global) ok = false; }
        transformOrientation = orientPrev; GizmoSetMode(modePrev); g_gizmoOn = onPrev;
        UndoClear();
        if (!ok) { err = "gizmoscalelocal: ver los MAL de arriba"; return false; }
        return true;
    }
    // menudedo: el MENU DESPLEGABLE con el DEDO (eventos tactiles reales, la misma puerta que SDL): apoyar no elige; la
    // opcion de abajo del dedo se resalta al deslizar y SOLTAR elige esa; soltar afuera cierra sin elegir; en un menu
    // largo, el dedo en el borde de abajo lo scrollea solo; un toque simple sigue eligiendo.
    // + las PESTANIAS de Propiedades: si la barra entra entera, deslizar el dedo las va mostrando; si no, la scrollea.
    // skincull: la MALLA SKINNEADA no desaparece despues de un SALTO de cuadro (arrastrar la linea de tiempo rapido).
    //  El autocull la probaba con la caja de la pose de ANTES: si esa caja estaba fuera de cuadro (el personaje se
    //  habia ido de la vista) la descartaba sin re-skinnearla, y recien 30 cuadros despues volvia (se veia el
    //  esqueleto y no la malla). Arma el caso a mano con la primera malla skinneada de la escena:
    //    1) en PAUSA, la caja vieja lejisimo + saltar 7 cuadros: la malla se dibuja EN ESE cuadro
    //    2) reproduciendo, avanzar UNO con la caja vieja: no se re-skinnea (el ahorro del N95 sigue)
    //    3) reproduciendo, un salto de 5 (la vuelta del loop): se dibuja
    if (cmd == "skincull") {
        namespace gfx = w3dEngine;
        extern bool PlayAnimation; extern int CurrentFrame;
        Mesh* m = NULL;
        struct B { static Mesh* Find(Object* o) {
            if (!o) return NULL;
            if (o->getType() == ObjectType::mesh && ((Mesh*)o)->skinArmature) return (Mesh*)o;
            for (size_t i = 0; i < o->Childrens.size(); i++) { Mesh* r = Find(o->Childrens[i]); if (r) return r; }
            return NULL; } };
        m = B::Find(SceneCollection);
        Viewport3D* vp = Viewport3DActive;
        if (!vp) {   // (el layout del juego minimo no deja uno activo: el primero del arbol)
            struct R { static Viewport3D* Rec(ViewportBase* v) {
                if (!v) return NULL;
                const int ck = v->ContainerKind();
                if (ck == 1) { Viewport3D* r = Rec(((ViewportRow*)v)->childA); return r ? r : Rec(((ViewportRow*)v)->childB); }
                if (ck == 2) { Viewport3D* r = Rec(((ViewportColumn*)v)->childA); return r ? r : Rec(((ViewportColumn*)v)->childB); }
                return v->ViewportKind() == 1 ? (Viewport3D*)v : NULL; } };
            vp = R::Rec(rootViewport);
        }
        if (!m) { err = "skincull: no hay malla skinneada en la escena"; return false; }
        if (!vp) { err = "skincull: no hay viewport 3D en el layout"; return false; }
        bool ok = true;
        #define SC_SHOW(cond, that) do { const bool _c = (cond); printf("      [skincull] %-70s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        const bool playPrev = PlayAnimation; const int framePrev = CurrentFrame;
        struct L { static void Far(Mesh* mm) {
            mm->skinAabbMin = Vector3(5000.0f, 5000.0f, 5000.0f); mm->skinAabbMax = Vector3(5001.0f, 5001.0f, 5001.0f);
            mm->skinAabbOk = true; mm->consecutiveSkinCull = 0;
            mm->skinIncOk = false; } };   // (y la pose de ANTES era otra: la caja vieja es de esa, no de la de ahora)
        PlayAnimation = false; CurrentFrame = 10;
        rootViewport->Render(); vp->Render();   // (pose + caja de este cuadro)
        gfx::StatsReset(); vp->Render(); const int base = gfx::g_statMeshes;
        // 1) pausa + salto
        L::Far(m); CurrentFrame = 17;
        gfx::StatsReset(); vp->Render(); const int after = gfx::g_statMeshes;
        printf("      [skincull]   mallas dibujadas: %d de base, %d tras el salto (caja %.1f..%.1f)\n", base, after, m->skinAabbMin.x, m->skinAabbMax.x);
        SC_SHOW(base >= 1, "la malla skinneada se ve de entrada");
        SC_SHOW(after == base && m->skinAabbMin.x < 1000.0f, "pausa: tras un salto de cuadro la malla se dibuja en ESE cuadro");
        // 2) reproduciendo, un cuadro: sigue el ahorro (no re-skinnea con la caja vieja)
        PlayAnimation = true;
        L::Far(m); CurrentFrame = 18;
        gfx::StatsReset(); vp->Render(); const int one = gfx::g_statMeshes;
        SC_SHOW(one == base - 1 && m->skinAabbMin.x > 1000.0f, "reproduciendo de a un cuadro: no re-skinnea fuera de cuadro (ahorro)");
        // 3) reproduciendo, un salto (la vuelta del loop)
        CurrentFrame = 23;
        gfx::StatsReset(); vp->Render(); const int jump = gfx::g_statMeshes;
        SC_SHOW(jump == base && m->skinAabbMin.x < 1000.0f, "reproduciendo, un salto de cuadros: se dibuja en ese cuadro");
        PlayAnimation = playPrev; CurrentFrame = framePrev;
        #undef SC_SHOW
        if (!ok) { err = "skincull: ver los MAL de arriba"; return false; }
        return true;
    }
    if (cmd == "menufinger") {
        extern void InputUserSDL3(SDL_Event&); extern void LayoutMenuTouchTick(unsigned);
        extern bool LayoutMenuTouchStart(int, int, bool);
        extern void LayoutMenuTouchMove(int, int);
        extern void LayoutMenuTouchRelease(int, int);
        bool ok = true;
        #define MD_SHOW(cond, that) do { const bool _c = (cond); printf("      [menudedo] %-72s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        struct EV {
            static void SendButton(Uint32 type, int x, int y) {
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = SDL_TOUCH_MOUSEID;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y, int rx, int ry) {
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = SDL_TOUCH_MOUSEID; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; ev.motion.xrel = rx; ev.motion.yrel = ry; InputUserSDL3(ev); }
            static int& Picked() { static int e = -1; return e; }   // (una clase local no puede tener estaticos propios)
            static void Action(int id) { Picked() = id; }
            static int RowY(PopupMenu* m, int row) { const int rowH = RowHeightGS + gapGS; const int oy = m->title.empty() ? 0 : rowH;
                                                      return m->y + borderGS + oy + (row - m->scroll) * rowH + rowH / 2; }
            static void Drag(int x0, int y0, int x1, int y1) {   // en pasos, con su delta (como SDL)
                int px = x0, py = y0;
                for (int k = 1; k <= 6; k++) { const int x = x0 + (x1 - x0) * k / 6, y = y0 + (y1 - y0) * k / 6; Move(x, y, x - px, y - py); px = x; py = y; } }
        };
        EV::Picked() = -1;
        PopupMenu* m = new PopupMenu(); m->action = EV::Action;
        for (int i = 0; i < 6; i++) { char b[16]; snprintf(b, sizeof b, "Opcion %d", i); m->Add(b, i); }
        // 1) apoyar en la 1, deslizar a la 4, soltar: elige la 4 (y no la 1)
        m->Open(200, 100, MenuScreenW, MenuScreenH); OpenMenu = m;
        { const int x = m->x + m->width / 2;
          EV::SendButton(SDL_MOUSEBUTTONDOWN, x, EV::RowY(m, 1));
          const bool nothingOnRest = EV::Picked() == -1 && m->open && m->selectIndex == 1;
          EV::Drag(x, EV::RowY(m, 1), x, EV::RowY(m, 4));
          const bool highlights = m->selectIndex == 4 && EV::Picked() == -1;
          EV::SendButton(SDL_MOUSEBUTTONUP, x, EV::RowY(m, 4));
          MD_SHOW(nothingOnRest, "apoyar el dedo sobre una opcion no la elige (solo la resalta)");
          MD_SHOW(highlights, "deslizando, se resalta la opcion de abajo del dedo");
          MD_SHOW(EV::Picked() == 4 && !m->open, "soltar elige la opcion de abajo del dedo y cierra el menu"); }
        // 2) apoyar adentro, salir del menu y soltar afuera: no elige y cierra
        EV::Picked() = -1; m->Open(200, 100, MenuScreenW, MenuScreenH); OpenMenu = m;
        { const int x = m->x + m->width / 2, xa = m->x + m->width + 80 * GlobalScale;
          EV::SendButton(SDL_MOUSEBUTTONDOWN, x, EV::RowY(m, 2));
          EV::Drag(x, EV::RowY(m, 2), xa, EV::RowY(m, 2));
          const bool noHighlight = m->selectIndex == -1;
          EV::SendButton(SDL_MOUSEBUTTONUP, xa, EV::RowY(m, 2));
          MD_SHOW(noHighlight, "con el dedo afuera del menu no queda nada resaltado");
          MD_SHOW(EV::Picked() == -1 && !m->open && OpenMenu == NULL, "soltar afuera cierra el menu sin elegir nada"); }
        // 3) un toque simple sigue eligiendo
        EV::Picked() = -1; m->Open(200, 100, MenuScreenW, MenuScreenH); OpenMenu = m;
        { const int x = m->x + m->width / 2;
          EV::SendButton(SDL_MOUSEBUTTONDOWN, x, EV::RowY(m, 3)); EV::SendButton(SDL_MOUSEBUTTONUP, x, EV::RowY(m, 3));
          MD_SHOW(EV::Picked() == 3, "un toque simple elige la opcion"); }
        // 3b) TELEFONO ANGOSTO: tocar una opcion con SUBMENU ("Mallas" del menu Anadir) abre el submenu ENCIMA del dedo;
        //     soltar no elige su primera opcion (queda abierto). Despues, un toque en el submenu elige
        { PopupMenu* sub = new PopupMenu(); sub->action = EV::Action;
          for (int i = 0; i < 4; i++) { char b[16]; snprintf(b, sizeof b, "Malla %d", i); sub->Add(b, 10 + i); }
          PopupMenu* p = new PopupMenu(); p->action = EV::Action;
          p->Add("Vacio", 0); p->Add("Mallas", 0, IconType::mesh, sub); p->Add("Luz", 2);
          const int wPrev = MenuScreenW;
          EV::Picked() = -1; p->Open(0, 100, MenuScreenW, MenuScreenH); OpenMenu = p;
          MenuScreenW = p->width + 4 * GlobalScale;   // (el submenu no entra ni a la derecha ni a la izquierda)
          const int x = p->x + p->width * 2 / 3, y = EV::RowY(p, 1);
          MD_SHOW(LayoutMenuTouchStart(x, y, true), "la pulsacion larga captura el toque que abrio el menu");
          MD_SHOW(p->selectIndex == -1 && !sub->open, "el dedo que abrio el menu no abre el submenu debajo");
          LayoutMenuTouchMove(x, EV::RowY(p, 2));
          LayoutMenuTouchTick(1000u);
          LayoutMenuTouchRelease(x, EV::RowY(p, 2));
          MD_SHOW(EV::Picked() == -1 && p->open && p->selectIndex == -1 && !sub->open,
                  "al levantar el dedo original, incluso tras moverlo, queda abierto el menu sin elegir");
          EV::SendButton(SDL_MOUSEBUTTONDOWN, x, y);
          const bool onTop = sub->open && sub->Contains(x, y);
          EV::SendButton(SDL_MOUSEBUTTONUP, x, y);
          MD_SHOW(onTop, "angosto: el submenu de \"Mallas\" se abre encima del dedo");
          MD_SHOW(EV::Picked() == -1 && sub->open && OpenMenu == p, "un toque en \"Meshes\": soltar no elige la opcion del submenu de abajo del dedo");
          { const int xs = sub->x + sub->width / 2, ys = EV::RowY(sub, 2);
            EV::SendButton(SDL_MOUSEBUTTONDOWN, xs, ys); EV::SendButton(SDL_MOUSEBUTTONUP, xs, ys); }
          MD_SHOW(EV::Picked() == 12, "despues, un toque en el submenu elige esa opcion");
          MenuScreenW = wPrev;
          if (OpenMenu == p) p->Close();
          delete p; delete sub; }
        // 4) un menu LARGO: el dedo en el borde de abajo lo scrollea solo; soltar elige la que quedo abajo del dedo
        { PopupMenu* l = new PopupMenu(); l->action = EV::Action;
          for (int i = 0; i < 200; i++) { char b[16]; snprintf(b, sizeof b, "Clip %d", i); l->Add(b, i); }
          EV::Picked() = -1; l->Open(200, 20, MenuScreenW, MenuScreenH); OpenMenu = l;
          const bool length = l->MaxScroll() > 0;
          const int x = l->x + l->width / 2, yDown = l->y + l->height - borderGS - 2;
          EV::SendButton(SDL_MOUSEBUTTONDOWN, x, EV::RowY(l, 2));
          EV::Drag(x, EV::RowY(l, 2), x, yDown);
          const int s0 = l->scroll;
          for (int k = 1; k <= 20; k++) LayoutMenuTouchTick(1000u + (unsigned)k * 60u);
          const int s1 = l->scroll, under = l->selectIndex;
          EV::SendButton(SDL_MOUSEBUTTONUP, x, yDown);
          printf("      [menudedo]   menu largo: scroll %d -> %d, resaltada %d, elegida %d\n", s0, s1, under, EV::Picked());
          MD_SHOW(length && s1 > s0 + 5, "menu largo: el dedo en el borde de abajo lo va scrolleando");
          MD_SHOW(EV::Picked() == under && under >= s1, "soltar elige la opcion que quedo abajo del dedo");
          if (OpenMenu == l) l->Close();
          delete l; }
        if (OpenMenu == m) m->Close();
        delete m;
        // 5) PESTANIAS de Propiedades con el dedo
        { ViewportBase* rootPrev = rootViewport; Properties* propsPrev = PropsActive;
          Properties* p = new Properties(); p->x = 0; p->y = 0; p->Resize(MenuScreenW, 600);
          rootViewport = p; p->Render();
          std::vector<int> vis; for (size_t i = 0; i < p->BarTabs.size(); i++) if (p->BarTabs[i]->visible) vis.push_back((int)i);
          if (vis.size() >= 3) {
              Tab* ta = p->BarTabs[(size_t)vis[0]]; Tab* tb = p->BarTabs[(size_t)vis[1]]; Tab* tc = p->BarTabs[(size_t)vis[2]];
              const int yb = ta->sy + ta->height / 2;
              p->activeTab = vis[0];
              EV::SendButton(SDL_MOUSEBUTTONDOWN, ta->sx + ta->width / 2, yb);
              EV::Drag(ta->sx + ta->width / 2, yb, tb->sx + tb->width / 2, yb);
              const bool inB = p->activeTab == vis[1];
              EV::Drag(tb->sx + tb->width / 2, yb, tc->sx + tc->width / 2, yb);
              const bool inC = p->activeTab == vis[2];
              EV::SendButton(SDL_MOUSEBUTTONUP, tc->sx + tc->width / 2, yb);
              MD_SHOW(inB && inC && p->activeTab == vis[2], "pestanias (la barra entra): deslizar las va mostrando y soltar deja la ultima");
              // angosta: la barra no entra -> deslizar la scrollea (no cambia de pestania)
              p->Resize(140 * GlobalScale, 600); p->Render();
              Tab* t0 = NULL; for (size_t i = 0; i < p->BarTabs.size() && !t0; i++) if (p->BarTabs[i]->visible && p->BarTabs[i]->sx >= p->x && p->BarTabs[i]->sx + p->BarTabs[i]->width <= p->x + p->width) t0 = p->BarTabs[i];
              const int before = p->activeTab, scrollPrev = p->barScrollX;
              if (t0) { const int y0 = t0->sy + t0->height / 2, x0 = t0->sx + t0->width / 2;
                        EV::SendButton(SDL_MOUSEBUTTONDOWN, x0, y0); EV::Drag(x0, y0, x0 - 60 * GlobalScale, y0); EV::SendButton(SDL_MOUSEBUTTONUP, x0 - 60 * GlobalScale, y0); }
              MD_SHOW(t0 && p->activeTab == before && p->barScrollX != scrollPrev, "pestanias (la barra no entra): deslizar scrollea la barra");
          } else MD_SHOW(false, "pestanias: hay por lo menos tres visibles");
          rootViewport = rootPrev; PropsActive = propsPrev;
          delete p; }
        #undef MD_SHOW
        if (!ok) { err = "menufinger: ver los MAL de arriba"; return false; }
        return true;
    }
    // tldedo: el TIMELINE con el dedo y el boton verde del frame. Eventos reales (la misma puerta que SDL):
    //  - el boton VERDE del frame actual: arrastrarlo (con el mouse) corre el frame; un click sin arrastrar lo edita
    //  - el PANEL de canales: un dedo lo scrollea en vertical y en horizontal
    //  - el strip con el MONITOR de la toolbar (el de fabrica): un dedo mueve la vista; con la flecha de SELECCION
    //    arma la caja, como con el mouse
    //  - el Shift de la toolbar prende y apaga el Shift (un toque suma a la seleccion)
    if (cmd == "tlfinger") {
        extern void InputUserSDL3(SDL_Event&); extern TextField* g_activeTextField; extern int CurrentFrame;
        bool ok = true;
        #define TD_SHOW(cond, that) do { const bool _c = (cond); printf("      [tldedo] %-74s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        struct EV {
            static void SendButton(Uint32 type, int x, int y, bool finger) {
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = finger ? SDL_TOUCH_MOUSEID : 0;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y, int rx, int ry, bool finger) {
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = finger ? SDL_TOUCH_MOUSEID : 0; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; ev.motion.xrel = rx; ev.motion.yrel = ry; InputUserSDL3(ev); }
            // apoyar, esperar la espera anti-gesto, arrastrar en pasos y soltar
            static void Drag(int x0, int y0, int x1, int y1, bool finger) {
                Move(x0, y0, 0, 0, finger); SendButton(SDL_MOUSEBUTTONDOWN, x0, y0, finger);
                if (finger) SDL_Delay(220);
                int px = x0, py = y0;
                for (int k = 1; k <= 8; k++) { const int x = x0 + (x1 - x0) * k / 8, y = y0 + (y1 - y0) * k / 8; Move(x, y, x - px, y - py, finger); px = x; py = y; }
                SendButton(SDL_MOUSEBUTTONUP, x1, y1, finger); }
        };
        extern Uint32 g_lastFingerTicks; const Uint32 fingerPrev = g_lastFingerTicks;
        g_lastFingerTicks = 0;   // (1: con el mouse; despues se pasa a una sesion con el dedo)
        ViewportBase* rootPrev = rootViewport;
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 220);   // (bajo: las filas del panel no entran; la toolbar de abajo se come lo suyo)
        rootViewport = tl;
        tl->ChangeMode(false); tl->BuildDopeRows(); tl->Render();
        // 1) el boton VERDE: arrastrarlo con el mouse corre el frame (antes abria la edicion y no se movia)
        { CurrentFrame = 5; g_activeTextField = NULL; tl->Render();
          const int bx = tl->x + tl->curBtnX + tl->curBtnW / 2, by = tl->y + tl->numY + tl->barH2 / 2;
          EV::Drag(bx, by, bx + (int)(tl->pxPerFrame * 6.0f), by, false);
          TD_SHOW(CurrentFrame == 11 && g_activeTextField == NULL, "boton verde: arrastrarlo con el mouse corre el frame (5 -> 11)");
          tl->Render();
          const int bx2 = tl->x + tl->curBtnX + tl->curBtnW / 2;
          EV::Drag(bx2, by, bx2, by, false);
          TD_SHOW(CurrentFrame == 11 && g_activeTextField != NULL, "boton verde: un click sin arrastrar edita el numero");
          g_activeTextField = NULL; }
        // (de aca en adelante, una sesion con el DEDO, como el telefono: la toolbar esta siempre)
        g_lastFingerTicks = SDL_GetTicks();
        // 2) el PANEL con un dedo: vertical (filas) y horizontal (el texto)
        { tl->panelWUser = 40 * GlobalScale; tl->BuildDopeRows(); tl->Render();
          const int py0 = tl->PosY, px0 = tl->panelPosX;
          const int x0 = tl->x + tl->panelW / 2, y0 = tl->y + tl->stripY + tl->rowH + tl->rowH / 2;   // (sobre las filas, no la toolbar)
          EV::Drag(x0, y0, x0, y0 - 60 * GlobalScale, true);
          const bool vert = tl->PosY < py0;
          EV::Drag(x0, y0, x0 - 30 * GlobalScale, y0, true);
          const bool horiz = tl->panelPosX < px0;
          printf("      [tldedo]   panel: PosY %d -> %d, texto %d -> %d (tope %d)\n", py0, tl->PosY, px0, tl->panelPosX, tl->PanelMaxX());
          TD_SHOW(vert, "panel: un dedo lo scrollea en vertical");
          TD_SHOW(horiz, "panel: un dedo lo scrollea en horizontal");
          tl->panelWUser = 0; tl->BuildDopeRows(); tl->Render(); }
        // 3) el strip con el MONITOR (de fabrica): un dedo mueve la vista, sin armar la caja
        { g_tlViewMode = true; CurrentFrame = 300;   // (la linea del frame actual, lejos: agarrarla es el scrub)
          tl->Render();
          const float v0 = tl->viewStartF;
          const int x0 = tl->x + tl->panelW + (tl->width - tl->panelW) / 2, y0 = tl->y + tl->stripY + (tl->height - tl->stripY) / 3;
          EV::Drag(x0, y0, x0 + 80 * GlobalScale, y0, true);
          TD_SHOW(tl->viewStartF < v0 - 1.0f && !BoxSelectActive(), "monitor: arrastrar el strip con un dedo mueve la vista (sin caja)");
          // 4) con la flecha de SELECCION: el mismo arrastre arma la caja (y no mueve la vista)
          g_tlViewMode = false; tl->Render();
          const float v1 = tl->viewStartF; bool boxDuring = false;
          const int xs = tl->x + (int)tl->FrameToX(15.0f);   // (entre dos rombos: apoyar cerca de uno lo agarra)
          EV::Move(xs, y0, 0, 0, true); EV::SendButton(SDL_MOUSEBUTTONDOWN, xs, y0, true); SDL_Delay(220);
          for (int k = 1; k <= 6; k++) { EV::Move(xs + 4 * GlobalScale * k, y0 + 3 * k, 4 * GlobalScale, 3, true); boxDuring = boxDuring || BoxSelectActive(); }
          EV::SendButton(SDL_MOUSEBUTTONUP, xs + 24 * GlobalScale, y0 + 18, true);
          if (BoxSelectActive()) { extern void TimelineBoxRelease(bool, int, int, int, int, bool, bool); TimelineBoxRelease(false, 0, 0, 0, 0, false, false); BoxSelectCancel(); }
          printf("      [tldedo]   seleccion: caja durante el arrastre %d, vista %.2f -> %.2f\n", boxDuring ? 1 : 0, v1, tl->viewStartF);
          TD_SHOW(boxDuring && fabsf(tl->viewStartF - v1) < 1e-4f, "selection: el mismo arrastre arma la caja y no mueve la vista");
          g_tlViewMode = true; CurrentFrame = 1; }
        // 5) el Shift de la toolbar
        { extern bool LShiftPressed; const bool before = LShiftPressed;
          tl->ToolbarActionRole(462); const bool on = LShiftPressed != before;
          tl->ToolbarActionRole(462);
          TD_SHOW(on && LShiftPressed == before, "el Shift de la toolbar prende y apaga el Shift");
          tl->ToolbarActionRole(463); const bool sel = !g_tlViewMode; tl->ToolbarActionRole(464);
          TD_SHOW(sel && g_tlViewMode, "selection / monitor: uno o el otro"); }
        rootViewport = rootPrev;
        delete tl;
        g_lastFingerTicks = fingerPrev;
        #undef TD_SHOW
        if (!ok) { err = "tlfinger: ver los MAL de arriba"; return false; }
        return true;
    }
    if (cmd == "gizmotest") {
        bool ok = true; std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "gizmotest: " + e2; return false; }
        if (!W3dRunCommand("selobj Cubo.001", e2) && !W3dRunCommand("selobj Cubo", e2)) { err = "gizmotest: sin cubo"; return false; }
        Object* cube = ActiveObj; Mesh* m = ScriptActiveMesh(); if (!m) { err = "gizmotest: sin malla"; return false; }
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "gizmotest: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        struct GZ { static bool Grab(Viewport3D* vp, int handle, int& mx, int& my) { float sx, sy; if (!GizmoHandleInScreen(vp, handle, sx, sy)) return false; mx = vp->x + (int)(sx + 0.5f); my = vp->y + (int)(sy + 0.5f); return GizmoDown(vp, mx, my); }
                    // el transform lee las GLOBALES dx/dy (las carga controles desde el motion de SDL): aca se setean a mano.
                    // La primera motion de un transform siempre arranca en cero (g_xformFirstMov), por eso van dos.
                    static void Move(Viewport3D* vp, int mx, int my, int ddx, int ddy) { extern int dx, dy;
                        dx = ddx / 2; dy = ddy / 2; vp->event_mouse_motion(mx + ddx / 2, my + ddy / 2);
                        dx = ddx / 2; dy = ddy / 2; vp->event_mouse_motion(mx + ddx, my + ddy); dx = 0; dy = 0; } };
        // (1) flecha X: solo x cambia; soltar confirma; undo vuelve
        { int mx, my; const bool ag = GZ::Grab(vp, GizmoAxisX, mx, my);
          const bool started = ag && state == translation && axisSelect == X && GizmoDragging();
          GZ::Move(vp, mx, my, 60, 25);
          const Vector3 p = cube->pos;
          vp->mouse_button_up(1);
          const bool end = (state == editNavigation) && !GizmoDragging();
          const bool solox = fabsf(p.x) > 1e-4f && fabsf(p.y) < 1e-5f && fabsf(p.z) < 1e-5f;
          W3dRunCommand("undo", e2);
          const bool returned = fabsf(cube->pos.x) < 1e-5f;
          const bool good = started && solox && end && returned;
          printf("      [gizmotest] flecha X: agarro=%d arranco=%d, pos=(%.2f,%.2f,%.2f) solo x=%s, soltar confirma=%s, undo vuelve=%s -> %s\n", ag ? 1 : 0, started ? 1 : 0, p.x, p.y, p.z, solox ? "si" : "no", end ? "si" : "no", returned ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (2) cuadrado Z: mueve en X/Y, nunca en Z
        { int mx, my; const bool ag = GZ::Grab(vp, GizmoPlaneZ, mx, my);
          const bool started = ag && state == translation && axisSelect == PlaneZ;
          GZ::Move(vp, mx, my, 50, 40);
          const Vector3 p = cube->pos; vp->mouse_button_up(1);
          // el cuadrado "Z" (azul, el eje de ARRIBA de la UI = y interno) mueve en X y en el "Y" de la UI (z interno), nunca en altura
          const bool plane = (fabsf(p.x) > 1e-4f || fabsf(p.z) > 1e-4f) && fabsf(p.y) < 1e-5f;
          W3dRunCommand("undo", e2);
          const bool good = started && plane && state == editNavigation;
          printf("      [gizmotest] cuadrado Z (azul): arranco=%d (eje %d, esp PlaneZ=%d), pos=(%.2f,%.2f,%.2f) sin altura=%s -> %s\n", started ? 1 : 0, (int)axisSelect, (int)PlaneZ, p.x, p.y, p.z, plane ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (3) circulo: libre (vista)
        { int mx, my; const bool ag = GZ::Grab(vp, GizmoCenter, mx, my);
          const bool started = ag && state == translation && axisSelect == ViewAxis;
          GZ::Move(vp, mx, my, 30, 0); const Vector3 p = cube->pos;
          // 1:1: el pivote (agarrado justo en el centro) tiene que quedar BAJO el puntero, 30 px a la derecha
          float px = 0, py = 0; const bool proj = vp->ProjectPoint(p, px, py);
          const bool still = proj && fabsf(px - (float)(mx - vp->x) - 30.0f) < 1.5f && fabsf(py - (float)(my - vp->y)) < 1.5f;
          vp->mouse_button_up(1);
          const bool didMove = p.Length() > 1e-4f; W3dRunCommand("undo", e2);
          const bool good = started && didMove && still && state == editNavigation;
          printf("      [gizmotest] circulo 1:1: puntero en (%d,%d), pivote proyectado en (%.1f,%.1f) -> %s\n", mx - vp->x + 30, my - vp->y, px, py, still ? "OK" : "MAL");
          printf("      [gizmotest] circulo: arranco=%d (eje %d, esp ViewAxis=%d), movio=%s -> %s\n", started ? 1 : 0, (int)axisSelect, (int)ViewAxis, didMove ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (4) Edit Mode: la flecha Y mueve los verts seleccionados en y
        { W3dRunCommand("mode edit", e2); m->EnsureEdit(); W3dRunCommand("selmode vert", e2); if (m->edit) m->edit->SelectAll(true);
          const float y0 = m->vertex[2];   // la flecha "Y" (verde) es el z interno
          int mx, my; const bool ag = GZ::Grab(vp, GizmoAxisY, mx, my);
          const bool started = ag && state == translation && axisSelect == Y && EditXformActive();
          GZ::Move(vp, mx, my, 0, -50);
          vp->mouse_button_up(1);
          const float y1 = m->vertex[2];
          const bool didMove = fabsf(y1 - y0) > 1e-4f && state == editNavigation && !EditXformActive();
          W3dRunCommand("undo", e2);
          const bool good = started && didMove;
          printf("      [gizmotest] edit, flecha Y (verde): arranco=%d, coord %.2f -> %.2f, movio y confirmo al soltar=%s -> %s\n", started ? 1 : 0, y0, y1, didMove ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false;
          W3dRunCommand("mode object", e2); }
        UndoClear();
        if (!ok) { err = "gizmotest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- touchtest : la pantalla tactil de las plataformas SIN SDL (Symbian), por TouchGetFinger del Core (pixeles por dedo)
    //      del Core -> los mismos eventos que SDL en Android -> controls.cpp. Es exactamente lo que hace el N8/5800: si esto
    //      pasa en la PC, los gestos del telefono son los de Android. ----
    // ---- fingeroutside : UN DEDO QUE SALE DEL VIEWPORT (controls.cpp, CheckWarpMouseInViewport). Con el mouse el cursor se
    //      envuelve en el borde del viewport; un dedo no se puede teletransportar: el gesto que arranco en la Vista 3D
    //      (orbitar con 1 dedo, panear con 2) sigue en ella aunque los dedos pasen a otro panel, sin saltos. Necesita la
    //      Vista 3D activa y otro panel a su derecha (el layout de fabrica) ----
    if (cmd == "fingeroutside") {
        using namespace w3dEngine;
        bool ok = true;
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "fingeroutside: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
        if (ww <= 0 || hh <= 0) { err = "fingeroutside: sin ventana"; return false; }
        // (arranca en el fondo vacio, abajo a la izquierda: en el medio esta el cubo y apoyar ahi no es orbitar)
        const int y0 = vp->y + vp->height * 2 / 3;
        const int x0 = vp->x + vp->width / 8, xEnd = vp->x + vp->width + (MenuScreenW - vp->x - vp->width) / 2;   // (hasta el medio del panel de al lado)
        if (xEnd <= vp->x + vp->width + 10) { err = "fingeroutside: no hay un panel a la derecha de la Vista 3D"; return false; }
        ViewportBase* other = FindViewportUnderMouse(rootViewport, xEnd, y0);
        printf("      [dedofuera] la Vista 3D en (%d, %d) %dx%d, la ventana %dx%d (pantalla %dx%d); a la derecha (%d, %d): %s\n",
               vp->x, vp->y, vp->width, vp->height, ww, hh, MenuScreenW, MenuScreenH, xEnd, y0,
               other ? (other == (ViewportBase*)vp ? "la misma Vista 3D" : "otro panel") : "none");
        struct D { static void SendFinger(int id, int phase, int x, int y, int w, int h) { TouchGetFinger(id, phase, x, y, w, h); }
                   static float Rot(const Quaternion& a, const Quaternion& b) { return fabsf(a.w - b.w) + fabsf(a.x - b.x) + fabsf(a.y - b.y) + fabsf(a.z - b.z); } };
        #define DFU_SHOW(cond, that) do { const bool _c = (cond); printf("      [dedofuera] %-60s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        DFU_SHOW(other && other != (ViewportBase*)vp, "a la derecha de la Vista 3D hay otro panel");
        // (1) ORBITAR con 1 dedo: arranca en el medio de la Vista 3D y se va hasta el panel de al lado, de a pasos iguales
        const int steps = 24, step = (xEnd - x0) / steps;
        float maxStep = 0.0f, sumStep = 0.0f; int stepsOutside = 0; float turnOutside = 0.0f; bool always3D = true;
        D::SendFinger(0, FingerDown, x0, y0, ww, hh); SDL_Delay(220);   // (pasada la espera anti-gesto: es un arrastre)
        Quaternion before = vp->viewRot;
        for (int i = 1; i <= steps; i++) {
            const int x = x0 + i * step;
            D::SendFinger(0, FingerMoved, x, y0, ww, hh);
            const float d = D::Rot(vp->viewRot, before); before = vp->viewRot;
            if (i > 2) { if (d > maxStep) maxStep = d; sumStep += d; }   // (los primeros arrancan el gesto)
            if (x > vp->x + vp->width) { stepsOutside++; turnOutside += d; }
            if (viewPortActive != (ViewportBase*)vp) always3D = false;
        }
        D::SendFinger(0, FingerUp, x0 + steps * step, y0, ww, hh);
        const float middle = sumStep / (float)(steps - 2);
        char line[160];
        DFU_SHOW(always3D, "1 dedo: la Vista 3D sigue activa con el dedo en el otro panel");
        snprintf(line, sizeof(line), "1 dedo: sigue orbitando afuera (%d pasos, giro %.4f)", stepsOutside, turnOutside);
        DFU_SHOW(stepsOutside > 3 && turnOutside > 1e-3f, line);
        snprintf(line, sizeof(line), "1 dedo: sin saltos al cruzar el borde (paso max %.4f, medio %.4f)", maxStep, middle);
        DFU_SHOW(middle > 0.0f && maxStep < middle * 3.0f, line);
        // (2) PANEAR con 2 dedos: arrancan en la Vista 3D y los dos se van al panel de al lado
        { const Vector3 piv0 = vp->pivot; bool always = true;
          D::SendFinger(0, FingerDown, x0 - 20, y0, ww, hh); D::SendFinger(1, FingerDown, x0 + 20, y0, ww, hh);
          for (int i = 1; i <= steps; i++) {
              D::SendFinger(0, FingerMoved, x0 - 20 + i * step, y0, ww, hh); D::SendFinger(1, FingerMoved, x0 + 20 + i * step, y0, ww, hh);
              if (viewPortActive != (ViewportBase*)vp) always = false;
          }
          D::SendFinger(1, FingerUp, x0 + 20 + steps * step, y0, ww, hh); D::SendFinger(0, FingerUp, x0 - 20 + steps * step, y0, ww, hh);
          const float mov = fabsf(vp->pivot.x - piv0.x) + fabsf(vp->pivot.y - piv0.y) + fabsf(vp->pivot.z - piv0.z);
          DFU_SHOW(always, "2 dedos: la Vista 3D sigue activa con los dedos en el otro panel");
          snprintf(line, sizeof(line), "2 dedos: paneo la Vista 3D (el centro se movio %.3f)", mov);
          DFU_SHOW(mov > 1e-3f, line); }
        // (3) un toque NUEVO en el otro panel si lo elige (el candado es solo mientras dura el gesto)
        D::SendFinger(0, FingerDown, xEnd, y0, ww, hh); D::SendFinger(0, FingerUp, xEnd, y0, ww, hh);
        DFU_SHOW(viewPortActive == other, "un toque nuevo en el otro panel lo deja activo");
        #undef DFU_SHOW
        if (!ok) { err = "fingeroutside: el gesto con el dedo afuera del viewport no se comporta como se pidio"; return false; }
        return true;
    }
    if (cmd == "touchtest") {
        using namespace w3dEngine;
        bool ok = true; std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "tactiltest: " + e2; return false; }   // (en el centro de la vista)
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "touchtest: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
        if (ww <= 0 || hh <= 0) { err = "touchtest: sin ventana"; return false; }
        const int cx = vp->x + vp->width / 2, cy = vp->y + vp->height / 2;           // el cubo (en el centro de la vista)
        const int fx = vp->x + vp->width / 8, fy = vp->y + vp->height * 2 / 3;       // fondo vacio
        struct D { static void SendFinger(int id, int phase, int x, int y, int w, int h) { TouchGetFinger(id, phase, x, y, w, h); } };
        // (1) TAP en el fondo: deselecciona. TAP en el cubo: lo selecciona al levantar el dedo.
        D::SendFinger(0, FingerDown, fx, fy, ww, hh); D::SendFinger(0, FingerUp, fx, fy, ww, hh);
        const bool empty = ObjSelects.empty();
        D::SendFinger(0, FingerDown, cx, cy, ww, hh);
        const bool noInElDown = ObjSelects.empty();   // (en el down todavia no: puede ser una orbita)
        D::SendFinger(0, FingerUp, cx, cy, ww, hh);
        Object* cube = ActiveObj;   // (el que eligio el tap: hay mas de un cubo en el origen)
        const bool picked = (cube && ObjSelects.size() == 1);
        { const bool good = empty && noInElDown && picked;
          printf("      [tactiltest] tap en el fondo deselecciona=%s, en el down no elige=%s, tap en el cubo lo elige=%s -> %s\n", empty ? "si" : "no", noInElDown ? "si" : "no", picked ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (2) ARRASTRE de 1 dedo (pasada la espera anti-gesto): orbita y NO cambia la seleccion
        { const Quaternion r0 = vp->viewRot;
          D::SendFinger(0, FingerDown, fx, fy, ww, hh); SDL_Delay(220);
          for (int i = 1; i <= 10; i++) D::SendFinger(0, FingerMoved, fx + i * 6, fy, ww, hh);
          D::SendFinger(0, FingerUp, fx + 60, fy, ww, hh);
          const float dr = fabsf(vp->viewRot.w - r0.w) + fabsf(vp->viewRot.x - r0.x) + fabsf(vp->viewRot.y - r0.y) + fabsf(vp->viewRot.z - r0.z);
          const bool still = (ActiveObj == cube && ObjSelects.size() == 1);
          const bool good = dr > 1e-3f && still;
          printf("      [tactiltest] arrastre de 1 dedo: orbito=%s (cambio %.4f), la seleccion sigue=%s -> %s\n", dr > 1e-3f ? "si" : "no", dr, still ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (3) PINCH de 2 dedos: abrirlos acerca (orbitDistance baja), sin orbitar ni seleccionar nada
        { const float d0 = vp->orbitDistance; const Quaternion r0 = vp->viewRot;
          D::SendFinger(0, FingerDown, cx - 20, cy, ww, hh); D::SendFinger(1, FingerDown, cx + 20, cy, ww, hh);
          const bool two = (TouchGetFingers() == 2 && W3dActiveFingers() == 2);
          for (int i = 1; i <= 8; i++) { D::SendFinger(0, FingerMoved, cx - 20 - i * 8, cy, ww, hh); D::SendFinger(1, FingerMoved, cx + 20 + i * 8, cy, ww, hh); }
          D::SendFinger(1, FingerUp, cx + 84, cy, ww, hh); D::SendFinger(0, FingerUp, cx - 84, cy, ww, hh);
          const float dr = fabsf(vp->viewRot.w - r0.w) + fabsf(vp->viewRot.x - r0.x) + fabsf(vp->viewRot.y - r0.y) + fabsf(vp->viewRot.z - r0.z);
          const bool still = (ActiveObj == cube && ObjSelects.size() == 1);
          const bool good = two && vp->orbitDistance < d0 - 1e-3f && dr < 1e-4f && still;
          printf("      [tactiltest] pinch: 2 dedos=%s, acerco=%s (%.3f -> %.3f), no orbito=%s, la seleccion sigue=%s -> %s\n", two ? "si" : "no", vp->orbitDistance < d0 - 1e-3f ? "si" : "no", d0, vp->orbitDistance, dr < 1e-4f ? "si" : "no", still ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (4) PERDER EL FOCO con 2 dedos apoyados: se levantan todos y no queda nada trabado
        { D::SendFinger(3, FingerDown, fx, fy, ww, hh); D::SendFinger(4, FingerDown, fx + 30, fy, ww, hh);
          TouchReleaseAll();
          extern bool leftMouseDown;
          const bool clean = TouchGetFingers() == 0 && W3dActiveFingers() == 0 && !leftMouseDown && !W3dEventTouch();
          printf("      [tactiltest] perder el foco con 2 dedos: todo levantado y sin boton trabado=%s -> %s\n", clean ? "si" : "no", clean ? "OK" : "MAL"); if (!clean) ok = false; }
        // Un pinch puede empezar cuando el primer dedo ya está arrastrando la vista de cámara.
        if (!W3dRunCommand("vpcamera on", e2) || !W3dRunCommand("vpstate camera save", e2)) { err = "touchtest: " + e2; return false; }
        D::SendFinger(0, FingerDown, fx, fy, ww, hh);
        SDL_Delay(220);
        D::SendFinger(0, FingerMoved, fx + 60, fy, ww, hh);
        D::SendFinger(0, FingerMoved, fx + 66, fy, ww, hh);
        const float panAfterDrag = vp->camViewPanX;
        const bool singlePan = vp->ViewFromCameraActive && panAfterDrag > 1e-3f && vp->camViewZoom == 1.0f;
        D::SendFinger(1, FingerDown, fx + 106, fy, ww, hh);
        for (int i = 1; i <= 6; i++) D::SendFinger(1, FingerMoved, fx + 106 + i * 8, fy, ww, hh);
        D::SendFinger(1, FingerUp, fx + 154, fy, ww, hh);
        D::SendFinger(0, FingerUp, fx + 66, fy, ww, hh);
        const bool twoFingerPanZoom = vp->ViewFromCameraActive && vp->camViewZoom > 1.0f && vp->camViewPanX > panAfterDrag + 1e-3f;
        if (!singlePan || !twoFingerPanZoom || ActiveObj != cube || !W3dRunCommand("vpstate camera equal", e2)) {
            err = "touchtest: el arrastre y el pinch deben panear y acercar en la vista de cámara: " + e2;
            return false;
        }
        if (!ok) { err = "touchtest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- tap2test : doble tap de 2 dedos sobre el viewport 3D = encuadrar la seleccion (eventos de dedo reales) ----
    if (cmd == "tap2test") {
        bool ok = true; std::string e2;
        extern void InputUserSDL3(SDL_Event&);
        if (!W3dRunCommand("add cube", e2)) { err = "tap2test: " + e2; return false; }
        if (!W3dRunCommand("selobj Cubo.001", e2) && !W3dRunCommand("selobj Cubo", e2)) { err = "tap2test: sin cubo"; return false; }
        Object* cube = ActiveObj;
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "tap2test: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive;
        int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
        if (ww <= 0 || hh <= 0) { err = "tap2test: sin ventana"; return false; }
        struct T2 { static void SendFinger(Uint32 type, SDL_FingerID id, float x, float y) { extern void InputUserSDL3(SDL_Event&);
                        SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.tfinger.fingerId = id; ev.tfinger.x = x; ev.tfinger.y = y;
                        ev.tfinger.timestamp = SDL_GetTicks(); InputUserSDL3(ev); } };
        const float fx = (float)(vp->x + vp->width / 2) / (float)ww, fy = (float)(vp->y + vp->height / 2) / (float)hh;
        const Vector3 far(4.0f, 3.0f, 2.0f);
        // (1) dos taps seguidos de 2 dedos quietos: encuadra (el pivote de la vista va al cubo). Con UNO solo, no.
        vp->pivot = far; bool oneNo = false;
        for (int rep = 0; rep < 2; rep++) {
            T2::SendFinger(SDL_FINGERDOWN, 1, fx, fy); T2::SendFinger(SDL_FINGERDOWN, 2, fx + 0.05f, fy);
            T2::SendFinger(SDL_FINGERUP, 1, fx, fy);   T2::SendFinger(SDL_FINGERUP, 2, fx + 0.05f, fy);
            if (rep == 0) { oneNo = (vp->pivot - far).Length() < 1e-4f; SDL_Delay(80); }
        }
        { const bool framed = (vp->pivot - cube->pos).Length() < 1e-3f;
          const bool good = oneNo && framed;
          printf("      [tap2test] doble tap de 2 dedos: con uno solo no encuadra=%s, con el doble el pivote va al cubo=%s (pivote %.2f,%.2f,%.2f) -> %s\n", oneNo ? "si" : "no", framed ? "si" : "no", vp->pivot.x, vp->pivot.y, vp->pivot.z, good ? "OK" : "MAL"); if (!good) ok = false; }
        // Eventos completos, incluido el mouse sintetizado por el primer dedo. Los dos
        // toques pueden caer en zonas distintas de la vista, con las manijas apagadas.
        const bool gizmoWasOn = g_gizmoOn;
        g_gizmoOn = false;
        for (bool edit : {false, true}) {
            Vector3 target = cube->GetGlobalPositionBase();
            if (edit) {
                LayoutModePick(EditMode);
                extern void LayoutSetSelMode(int);
                LayoutSetSelMode(SelVertex);
                Mesh* mesh = static_cast<Mesh*>(cube);
                mesh->EnsureEdit();
                mesh->edit->ToggleVert(0, true);
                const GLfloat* p = &mesh->edit->pos[0];
                target = mesh->LocalToWorld(Vector3(p[0], p[1], p[2]));
            }
            vp->pivot = far;
            for (int tap = 0; tap < 2; ++tap) {
                const int x = vp->x + (tap == 0 ? vp->width / 6 : vp->width * 3 / 4);
                const int y = vp->y + (tap == 0 ? vp->height / 3 : vp->height * 2 / 3);
                w3dEngine::TouchGetFinger(0, w3dEngine::FingerDown, x, y, ww, hh);
                w3dEngine::TouchGetFinger(1, w3dEngine::FingerDown, x + 12, y, ww, hh);
                w3dEngine::TouchGetFinger(1, w3dEngine::FingerUp, x + 12, y, ww, hh);
                w3dEngine::TouchGetFinger(0, w3dEngine::FingerUp, x, y, ww, hh);
                if ((vp->pivot - (tap == 0 ? far : target)).Length() > 1e-3f || ActiveObj != cube) {
                    err = "tap2test: el doble toque fuera del gizmo no encuadró la selección correcta"; return false;
                }
            }
            if (edit) LayoutModePick(ObjectMode);
        }
        g_gizmoOn = gizmoWasOn;
        // (2) dos gestos de 2 dedos que se MUEVEN (pinch): no encuadra
        vp->pivot = far;
        for (int rep = 0; rep < 2; rep++) {
            T2::SendFinger(SDL_FINGERDOWN, 1, fx, fy); T2::SendFinger(SDL_FINGERDOWN, 2, fx + 0.05f, fy);
            T2::SendFinger(SDL_FINGERMOTION, 2, fx + 0.10f, fy); T2::SendFinger(SDL_FINGERMOTION, 2, fx + 0.15f, fy);
            T2::SendFinger(SDL_FINGERUP, 1, fx, fy);   T2::SendFinger(SDL_FINGERUP, 2, fx + 0.15f, fy);
            SDL_Delay(80);
        }
        { // (el pinch panea/zoomea la vista, asi que el pivote se corre un poco: lo que NO tiene que pasar es que caiga en el cubo)
          const bool still = (vp->pivot - cube->pos).Length() > 1e-3f;
          printf("      [tap2test] dos pinch seguidos: no encuadra=%s (pivote %.2f,%.2f,%.2f) -> %s\n", still ? "si" : "no", vp->pivot.x, vp->pivot.y, vp->pivot.z, still ? "OK" : "MAL"); if (!still) ok = false; }
        // (3) dos taps de 2 dedos pero LEJOS en el tiempo: no es doble
        vp->pivot = far;
        for (int rep = 0; rep < 2; rep++) {
            T2::SendFinger(SDL_FINGERDOWN, 1, fx, fy); T2::SendFinger(SDL_FINGERDOWN, 2, fx + 0.05f, fy);
            T2::SendFinger(SDL_FINGERUP, 1, fx, fy);   T2::SendFinger(SDL_FINGERUP, 2, fx + 0.05f, fy);
            if (rep == 0) SDL_Delay(650);
        }
        { const bool still = (vp->pivot - far).Length() < 1e-4f;
          printf("      [tap2test] dos taps separados por 650 ms: no encuadra=%s -> %s\n", still ? "si" : "no", still ? "OK" : "MAL"); if (!still) ok = false; }
        // (4) En Curvas de animacion el mismo gesto encuadra el tramo elegido, no el objeto en el frame actual.
        SDL_Delay(550);
        PlayAnimation = false;
        ActiveAnimKind = 0;
        InteractionMode = ObjectMode;
        DeselectAll(); cube->Select(); ActiveObj = cube;
        CurrentFrame = 1; cube->pos = Vector3(-4, 0, 0); InsertKeyframeObject(KfChannelAxis(KfChannelLoc, AnimX));
        CurrentFrame = 11; cube->pos.x = 2; InsertKeyframeObject(KfChannelAxis(KfChannelLoc, AnimX));
        CurrentFrame = 21; cube->pos.x = 10; InsertKeyframeObject(KfChannelAxis(KfChannelLoc, AnimX));
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(cube, refs);
        if (refs.size() != 1) {err = "tap2test: falta curva de posicion X"; return false;}
        Object* other = NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); other->Select(); ActiveObj = other;
        CurrentFrame = 1; other->pos = Vector3(0, 8, 0); InsertKeyframeObject(KfChannelAxis(KfChannelLoc, AnimX));
        CurrentFrame = 21; other->pos.x = 4; InsertKeyframeObject(KfChannelAxis(KfChannelLoc, AnimX));
        DeselectAll();
        if (SpatialAnimationCanEdit(vp)) {err = "tap2test: modo curvas sin objeto elegido";return false;}
        other->Select(); cube->Select(); ActiveObj = cube;
        SpatialAnimationSetMode(vp, true);
        vp->FocusObject();
        if ((vp->pivot-Vector3(3,0,0)).Length()>1e-3f) {err="tap2test: se mezclaron las curvas de otro objeto";return false;}
        const AnimProperty* curve = SpatialResolveCurve(refs[0]);
        float sx, sy;
        if (!curve || !vp->ProjectPoint(Vector3(curve->Eval(6,0),0,0),sx,sy)) {err="tap2test: tramo fuera de pantalla";return false;}
        ViewportTap3D(vp, vp->x+(int)(sx+0.5f), vp->y+(int)(sy+0.5f));
        if (!SpatialKeySelected(refs[0],1) || !SpatialKeySelected(refs[0],11) || SpatialKeySelected(refs[0],21)) {
            err="tap2test: un toque no selecciono el tramo";return false;
        }
        vp->pivot = far;
        for (int rep = 0; rep < 2; ++rep) {
            T2::SendFinger(SDL_FINGERDOWN, 1, fx, fy); T2::SendFinger(SDL_FINGERDOWN, 2, fx + 0.05f, fy);
            T2::SendFinger(SDL_FINGERUP, 1, fx, fy);   T2::SendFinger(SDL_FINGERUP, 2, fx + 0.05f, fy);
            if (rep == 0) { oneNo = (vp->pivot - far).Length() < 1e-4f; SDL_Delay(80); }
        }
        const bool framedCurve = (vp->pivot - Vector3(-1, 0, 0)).Length() < 1e-3f;
        const bool keptKeys = SpatialKeySelected(refs[0], 1) && SpatialKeySelected(refs[0], 11) && !SpatialKeySelected(refs[0], 21);
        if (!oneNo || !framedCurve || !keptKeys) {
            printf("      [tap2test] tramo elegido: pivote %.2f %.2f %.2f, seleccion %s\n", vp->pivot.x, vp->pivot.y, vp->pivot.z, keptKeys ? "OK" : "MAL");
            err = "tap2test: no encuadro la curva elegida"; return false;
        }
        if (!vp->ProjectPoint(Vector3(2,0,0),sx,sy)) {err="tap2test: keyframe fuera de pantalla";return false;}
        ViewportTap3D(vp,vp->x+(int)(sx+0.5f),vp->y+(int)(sy+0.5f));
        if (!SpatialKeySelected(refs[0],11) || SpatialKeySelected(refs[0],1)) {err="tap2test: el tramo le quito prioridad al keyframe";return false;}
        SpatialClearSelection();
        vp->FocusObject();
        if ((vp->pivot - Vector3(3, 0, 0)).Length() > 1e-3f) {err = "tap2test: no encuadro la curva completa"; return false;}
        ViewportTap3D(vp, vp->x + vp->width/8, vp->y + vp->height*2/3);
        if (ActiveObj != cube || !cube->select || !other->select) {err="tap2test: un toque fuera de las curvas cambio los objetos";return false;}
        // El rastro alterna claro/oscuro por frame y sigue dibujado cuando la animacion se reproduce.
        PlayAnimation = true;
        vp->Render();
        w3dEngine::Finish();
        curve = SpatialResolveCurve(refs[0]);
        bool stripe[2] = {false, false};
        for (int i = 0; i < 2; ++i) {
            float ax, ay, bx, by;
            const int f = 5 + i;
            if (!vp->ProjectPoint(Vector3(curve->Eval(f,0),0,0),ax,ay) ||
                !vp->ProjectPoint(Vector3(curve->Eval(f+1,0),0,0),bx,by)) continue;
            const int px = vp->x + (int)((ax+bx)*0.5f+0.5f), py = vp->y + (int)((ay+by)*0.5f+0.5f);
            unsigned char pixels[3*3*4];
            w3dEngine::ReadPixelsRGBA(px-1,W3dScreenHeight-py-2,3,3,pixels);
            const int expectedR = i == 0 ? 242 : 78, expectedB = i == 0 ? 255 : 82;
            for (size_t p = 0; p < sizeof pixels; p += 4)
                if (abs((int)pixels[p]-expectedR)<12 && abs((int)pixels[p+1]-expectedR)<12 && abs((int)pixels[p+2]-expectedB)<12)
                    stripe[i] = true;
        }
        PlayAnimation = false;
        if (!stripe[0] || !stripe[1]) {err="tap2test: el rastro alternado no se ve durante Play";return false;}
        // Primer toque en el medio del tramo: aparece el gizmo. El segundo divide la curva.
        SDL_Delay(510);  // Termina el filtro de mouse sintetizado del gesto tactil anterior.
        g_gizmoOn = true;
        GizmoSetMode(GizmoModeMove);
        for (int touch = 0; touch < 2; ++touch) {
            SpatialClearSelection();
            vp->Render();
            if (!vp->ProjectPoint(Vector3(-1,0,0),sx,sy)) {err="tap2test: centro fuera de pantalla";return false;}
            const int mx = vp->x + (int)(sx+0.5f), my = vp->y + (int)(sy+0.5f);
            for (int tap = 1; tap <= 2; ++tap) {
                SDL_Event ev = {};
                ev.button.which = touch ? SDL_TOUCH_MOUSEID : 0;
                ev.button.button = SDL_BUTTON_LEFT;
                ev.button.clicks = touch ? 1 : tap;
                ev.button.x = mx;
                ev.button.y = my;
                ev.type = SDL_MOUSEBUTTONDOWN;
                ev.button.state = SDL_PRESSED;
                InputUserSDL3(ev);
                ev.type = SDL_MOUSEBUTTONUP;
                ev.button.state = SDL_RELEASED;
                InputUserSDL3(ev);
                if (tap == 1) {
                    vp->Render();
                    if (!SpatialKeySelected(refs[0],1) || !SpatialKeySelected(refs[0],11) || !GizmoOver(vp,mx,my)) {
                        printf("      [tap2test] touch=%d keys=%d,%d gizmo=%d xy=%d,%d vp=%d,%d,%d,%d\n",touch,SpatialKeySelected(refs[0],1),SpatialKeySelected(refs[0],11),GizmoOver(vp,mx,my),mx,my,vp->x,vp->y,vp->width,vp->height);
                        err="tap2test: falta el gizmo encima del tramo seleccionado";return false;
                    }
                }
            }
            curve = SpatialResolveCurve(refs[0]);
            if (!curve || curve->keyframes.size()!=4 || !SpatialKeySelected(refs[0],curve->keyframes.Frame(1)) ||
                curve->keyframes.Frame(1)<=1 || curve->keyframes.Frame(1)>=11 || GizmoMode()!=GizmoModeMove) {
                err=touch ? "tap2test: el doble toque no dividio el tramo" : "tap2test: el doble clic no dividio el tramo";return false;
            }
            UndoUndo();
            curve = SpatialResolveCurve(refs[0]);
            if (!curve || curve->keyframes.size()!=3 || curve->keyframes.Frame(1)!=11) {
                err="tap2test: deshacer no restauro el tramo";return false;
            }
        }
        SpatialAnimationSetMode(vp, false);
        printf("      [tap2test] doble tap de 2 dedos encuadra el tramo y conserva los keyframes; sin seleccion encuadra toda la curva\n");
        if (!ok) { err = "tap2test: ver los MAL de arriba"; return false; }
        return true;
    }

    // ---- boxsel cruz <x> <y> | caja <x0> <y0> <x1> <y1> : deja el box select EN CURSO (sin
    //      soltar) para poder mirarlo con uishot. Es la unica forma de capturar un overlay que
    //      solo existe mientras el mouse esta apretado. ----
    if (cmd == "boxsel") {
        std::string sub; ss >> sub;
        if (sub == "cross") { int x = 0, y = 0; ss >> x >> y; BoxSelectBuild(); BoxSelectMove(x, y); }
        else if (sub == "box") {
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0; ss >> x0 >> y0 >> x1 >> y1;
            BoxSelectBuild(); BoxSelectDown(x0, y0); BoxSelectMove(x1, y1);
        } else { err = "boxsel: uso: boxsel cruz <x> <y> | boxsel caja <x0> <y0> <x1> <y1>"; return false; }
        g_redraw = true;
        return true;
    }

    // ---- boxtest : BOX SELECT. Verifica las DOS reglas sobre geometria real (el cubo de la
    //      escena, proyectado con la camara del viewport):
    //        VERDE (left->right): entra solo lo que esta ENTERO adentro
    //        AZUL  (right->left): alcanza con rozar
    //      ...en los tres tipos de elemento: objeto, vertice y arista. Todo por el MISMO camino
    //      que el mouse (BoxSelectBuild/Down/Mover/Soltar + BoxSelectApply3D).
    if (cmd == "boxtest") {
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "boxtest: no hay layout"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "boxtest: no hay viewport 3D"; return false; }
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || m->vertexSize <= 0) { err = "boxtest: hace falta una malla activa"; return false; }
        bool ok = true;

        // caja en PANTALLA de la malla (proyectando sus vertices con la vista real)
        vp->BindView();
        Matrix4 W; m->GetWorldMatrix(W);
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (int i = 0; i < m->vertexSize; i++) {
            float sx, sy;
            Vector3 w = W * Vector3(m->vertex[i*3], m->vertex[i*3+1], m->vertex[i*3+2]);
            if (!vp->ProjectPoint(w, sx, sy)) continue;
            if (sx < minX) minX = sx; if (sx > maxX) maxX = sx;
            if (sy < minY) minY = sy; if (sy > maxY) maxY = sy;
        }
        if (maxX <= minX || maxY <= minY) { err = "boxtest: la malla no proyecta"; return false; }
        // el helper: arma, arrastra y suelta como lo haria el mouse. El SENTIDO del arrastre
        // (x0 > x1 = derecha a izquierda) es lo que elige la regla azul.
        struct BX { static void Run(int x0, int y0, int x1, int y1) {
            BoxSelectBuild(); BoxSelectDown(x0, y0); BoxSelectMove(x1, y1);
            int rx0, ry0, rx1, ry1; bool touch = false;
            if (BoxSelectRelease(rx0, ry0, rx1, ry1, touch))
                BoxSelectApply3D(rx0, ry0, rx1, ry1, touch, false);
        } };

        // ---- 1) OBJETO: caja que lo envuelve entero (verde) -> entra ----
        InteractionMode = ObjectMode;
        DeselectAll();
        BX::Run((int)minX - 20, (int)minY - 20, (int)maxX + 20, (int)maxY + 20);
        const bool integer = m->select;
        // ---- 2) OBJETO: caja que lo corta al medio (verde) -> NO entra (un pixel afuera basta) ----
        DeselectAll();
        const int middleX = (int)((minX + maxX) * 0.5f);
        BX::Run((int)minX - 20, (int)minY - 20, middleX, (int)maxY + 20);
        const bool cutGreen = m->select;
        // ---- 3) el MISMO corte pero de DERECHA a IZQUIERDA (azul) -> entra por rozarlo ----
        DeselectAll();
        BX::Run(middleX, (int)maxY + 20, (int)minX - 20, (int)minY - 20);
        const bool cutBlue = m->select;
        printf("      [boxtest] objeto: entero+verde=%s | cortado+verde=%s (esp NO) | cortado+azul=%s\n",
               integer?"OK":"MAL", cutGreen?"MAL":"OK", cutBlue?"OK":"MAL");
        if (!integer || cutGreen || !cutBlue) ok = false;

        // ---- 4) EDIT MODE ----
        DeselectAll(); ActiveObj = m; m->Select();
        LayoutModePick(EditMode);
        if (InteractionMode != EditMode) { err = "boxtest: no se pudo entrar a Edit Mode"; return false; }
        m->EnsureEdit();
        EditMesh* e = m->edit;
        if (!e || e->pos.empty()) { err = "boxtest: sin edit mesh"; return false; }
        // proyectar los verts editables (para poner las cajas donde se quiere)
        const int nV = e->NumVerts();
        std::vector<float> px((size_t)nV, 0.0f), py((size_t)nV, 0.0f);
        std::vector<char> vis((size_t)nV, 0);
        for (int k = 0; k < nV; k++) {
            float sx, sy;
            Vector3 w = W * Vector3(e->pos[k*3], e->pos[k*3+1], e->pos[k*3+2]);
            if (vp->ProjectPoint(w, sx, sy)) { px[(size_t)k] = sx; py[(size_t)k] = sy; vis[(size_t)k] = 1; }
        }
        // VERTICE: una caja chica alrededor de UNO -> ese y solo ese
        EditSelectMode = SelVertex;
        int v0 = -1; for (int k = 0; k < nV && v0 < 0; k++) if (vis[(size_t)k]) v0 = k;
        BX::Run((int)px[(size_t)v0] - 6, (int)py[(size_t)v0] - 6,
                   (int)px[(size_t)v0] + 6, (int)py[(size_t)v0] + 6);
        int selV = 0; for (int k = 0; k < nV; k++) if (e->vertSel[(size_t)k]) selV++;
        printf("      [boxtest] vertice: caja chica sobre uno -> %d seleccionado(s) (esp 1)\n", selV);
        if (selV != 1) ok = false;

        // ARISTA: una caja sobre el MEDIO de una arista, SIN tocar sus puntas.
        //   verde -> no entra (las puntas quedan afuera) | azul -> entra (la caja la cruza)
        EditSelectMode = SelEdge;
        int eIdx = -1;
        for (int i = 0; i < e->NumEdges() && eIdx < 0; i++) {
            const int a = e->lineIdx[(size_t)i*2], b = e->lineIdx[(size_t)i*2+1];
            if (a < nV && b < nV && vis[(size_t)a] && vis[(size_t)b]) {
                const float d = fabsf(px[(size_t)a]-px[(size_t)b]) + fabsf(py[(size_t)a]-py[(size_t)b]);
                if (d > 40.0f) eIdx = i;   // una arista larga: entra una caja en el medio
            }
        }
        if (eIdx < 0) { err = "boxtest: no encontre una arista larga para el caso del medio"; return false; }
        { const int a = e->lineIdx[(size_t)eIdx*2], b = e->lineIdx[(size_t)eIdx*2+1];
          const int cx = (int)((px[(size_t)a] + px[(size_t)b]) * 0.5f);
          const int cy = (int)((py[(size_t)a] + py[(size_t)b]) * 0.5f);
          e->SelectAll(false);
          BX::Run(cx - 8, cy - 8, cx + 8, cy + 8);            // verde
          int greenSel = 0; for (size_t i = 0; i < e->edgeSel.size(); i++) if (e->edgeSel[i]) greenSel++;
          e->SelectAll(false);
          BX::Run(cx + 8, cy + 8, cx - 8, cy - 8);            // azul (der -> izq)
          int blueSel = 0; for (size_t i = 0; i < e->edgeSel.size(); i++) if (e->edgeSel[i]) blueSel++;
          printf("      [boxtest] arista por el MEDIO: verde=%d (esp 0: las puntas quedan afuera) | azul=%d (esp >=1: la roza)\n",
                 greenSel, blueSel);
          if (greenSel != 0 || blueSel < 1) ok = false; }

        // ---- 5) LO QUE ESTA ATRAS: sin X-Ray la caja NO lo agarra; con X-Ray si ----
        //    Una caja que cubre todo el cubo: de frente se ven 7 de sus 8 vertices (el de atras
        //    de todo queda tapado). Con X-Ray prendido entran los 8.
        {
            EditSelectMode = SelVertex;
            const bool xrayPrev = g_xray;
            g_xray = false;
            e->SelectAll(false);
            BX::Run((int)minX - 20, (int)minY - 20, (int)maxX + 20, (int)maxY + 20);
            int noXray = 0; for (int k = 0; k < nV; k++) if (e->vertSel[(size_t)k]) noXray++;
            g_xray = true;
            e->SelectAll(false);
            BX::Run((int)minX - 20, (int)minY - 20, (int)maxX + 20, (int)maxY + 20);
            int withXray = 0; for (int k = 0; k < nV; k++) if (e->vertSel[(size_t)k]) withXray++;
            g_xray = xrayPrev;
            e->SelectAll(false);
            const bool okXray = (noXray < withXray) && (withXray == nV);
            printf("      [boxtest] X-Ray: sin=%d de %d (esp MENOS: lo de atras no se ve) | con=%d (esp %d: todos) -> %s\n",
                   noXray, nV, withXray, nV, okXray?"OK":"MAL");
            if (!okXray) ok = false;
        }

        // ---- 6) X-RAY + CARAS: se agarran por el PUNTITO (su centro), no por la superficie ----
        //    Con X-Ray lo que se ve y se apunta son los puntitos: una caja que pasa por encima de
        //    la cara pero NO por su centro no la tiene que agarrar.
        if (!e->faceCenter.empty()) {
            EditSelectMode = SelFace;
            const bool xrayPrev2 = g_xray;
            g_xray = true;
            // centro de la cara 0 en pantalla
            int fc = -1; float fx = 0.0f, fy = 0.0f;
            for (int f = 0; f < e->NumFaces() && fc < 0; f++) {
                float sx, sy;
                Vector3 w = W * Vector3(e->faceCenter[f*3], e->faceCenter[f*3+1], e->faceCenter[f*3+2]);
                if (vp->ProjectPoint(w, sx, sy)) { fc = f; fx = sx; fy = sy; }
            }
            if (fc >= 0) {
                e->SelectAll(false);
                BX::Run((int)fx - 8, (int)fy - 8, (int)fx + 8, (int)fy + 8);   // sobre el puntito
                int withPoint = 0; for (size_t i = 0; i < e->faceSel.size(); i++) if (e->faceSel[i]) withPoint++;
                // ...y una caja LEJOS de todos los puntitos, pero encima de la malla
                e->SelectAll(false);
                int farX = (int)fx, farY = (int)fy;
                { // buscar un punto de la malla que este a mas de 25px de TODOS los centros
                  for (int k = 0; k < nV; k++) {
                      if (!vis[(size_t)k]) continue;
                      float best = 1e9f;
                      for (int f = 0; f < e->NumFaces(); f++) {
                          float sx, sy;
                          Vector3 w = W * Vector3(e->faceCenter[f*3], e->faceCenter[f*3+1], e->faceCenter[f*3+2]);
                          if (!vp->ProjectPoint(w, sx, sy)) continue;
                          const float d = fabsf(sx - px[(size_t)k]) + fabsf(sy - py[(size_t)k]);
                          if (d < best) best = d;
                      }
                      if (best > 25.0f) { farX = (int)px[(size_t)k]; farY = (int)py[(size_t)k]; break; }
                  } }
                BX::Run(farX - 5, farY - 5, farX + 5, farY + 5);
                int noPoint = 0; for (size_t i = 0; i < e->faceSel.size(); i++) if (e->faceSel[i]) noPoint++;
                printf("      [boxtest] X-Ray + caras: caja sobre el puntito -> %d (esp 1) | caja sin puntito -> %d (esp 0)\n",
                       withPoint, noPoint);
                if (withPoint != 1 || noPoint != 0) ok = false;
            }
            g_xray = xrayPrev2;
            e->SelectAll(false);
        }

        LayoutModePick(ObjectMode);
        if (!ok) { err = "boxtest: ver los MAL de arriba"; return false; }
        return true;
    }

    // ---- symbnav : lo de Symbian que se puede medir desde PC. (1) el paso de las flechas del timeline depende
    //      del ZOOM; (2) el lapiz+flechas navega KEYFRAMES; (3) en Pose el lapiz cicla HUESOS, no objetos. ----
    if (cmd == "symbnav") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();

        // ---- 1) la velocidad del scrub con la flecha mantenida, segun el zoom ----
        // Se aplica cada frame de la UI: lo que importa es cuanto se corre EN PANTALLA por tick, no en frames.
        printf("      [symbnav] scrub con la flecha mantenida (30 ticks), segun el zoom:\n");
        const float zooms[5] = { 40.0f, 14.0f, 4.0f, 1.0f, 0.2f };
        bool okVel = true;
        for (int i=0;i<5;i++){
            tl->pxPerFrame = zooms[i];
            CurrentFrame = 500; EndFrame = 100000; StartFrame = -100000;
            int f0 = CurrentFrame;
            for (int t=0;t<30;t++) tl->ScrubArrow(1);
            float px = (float)(CurrentFrame - f0) * zooms[i] / 30.0f;   // pixeles de pantalla por tick
            printf("         pxPerFrame=%5.1f -> %4d frames en 30 ticks = %.2f px por tick\n",
                   zooms[i], CurrentFrame - f0, px);
            if (px < 2.3f || px > 4.3f) okVel = false;                  // ~3.3 px/tick con CUALQUIER zoom
        }
        printf("         ~3 px por tick con cualquier zoom: %s\n", okVel ? "OK" : "MAL");
        // con mucho zoom un frame cuesta VARIOS ticks (control fino). Antes se redondeaba a 1 frame minimo por
        // tick -> con zoom alto volaba (era el "se mueve muy rapido").
        tl->pxPerFrame = 40.0f; CurrentFrame = 500;
        int ticks = 0; while (CurrentFrame == 500 && ticks < 100){ tl->ScrubArrow(1); ticks++; }
        printf("      [symbnav] con zoom alto (40 px/frame): %d ticks para correr 1 frame -> %s\n",
               ticks, (ticks > 1) ? "control fino OK" : "MAL (1 frame por tick: volaba)");
        bool okFine = (ticks > 1 && ticks < 100);
        CurrentFrame = 1;

        // ---- 2) el lapiz navega keyframes ----
        if (tl->dopeRows.empty()){ err="symbnav: sin filas"; delete tl; return false; }
        std::vector<int> fr; tl->DopeFramesNav(fr);
        printf("      [symbnav] frames navegables (los del summary) = %d (de %d filas)\n",
               (int)fr.size(), (int)tl->dopeRows.size());
        tl->DopeSelectNone();
        int mn, mx;
        bool a1 = tl->DopeSelAdvance(1, false);
        bool has1 = tl->DopeSelectionRange(mn, mx);
        printf("         lapiz (avanzar): eligio keyframes: %s (frame %d)\n", has1?"si":"NO", has1?mn:-1);
        // + derecha con extender: se SUMA otro, la seleccion crece
        tl->DopeSelAdvance(1, true);
        int mn2, mx2; tl->DopeSelectionRange(mn2, mx2);
        printf("         + derecha (mantener y sumar): rango [%d..%d] -> %s\n", mn2, mx2,
               (mx2 > mx) ? "la seleccion CRECIO OK" : "no crecio");
        bool okExt = (mx2 > mx);
        // arriba = todos / abajo = ninguno
        tl->DopeSelAllNav();
        bool okAll = tl->DopeSelectionRange(mn, mx);
        tl->DopeSelNothingNav();
        bool okNothing = !tl->DopeSelectionRange(mn, mx);
        printf("         + arriba (todos): %s | + abajo (ninguno): %s\n",
               okAll?"OK":"MAL", okNothing?"OK":"MAL");
        delete tl;
        if (!okVel || !okFine || !a1 || !has1 || !okExt || !okAll || !okNothing){
            err="symbnav: la navegacion por teclado no anda"; return false; }
        return true;
    }

    // ---- symbkeys : las teclas del timeline en Symbian. (1) 1/2/3 transforman los KEYFRAMES, no el objeto;
    //      (2) * + arriba/abajo panea (antes no hacia nada); (3) flechas arriba/abajo saltan keyframes;
    //      (5) 0 + arriba/abajo es zoom VERTICAL, no horizontal. ----
    if (cmd == "symbkeys") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="symbkeys: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);
        for (int f = 5; f <= 25; f += 10){ CurrentFrame = f; o->pos.x = (float)f; InsertKeyframeObject(); }
        CurrentFrame = 1;

        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        ViewportBase* vpPrev = viewPortActive;
        viewPortActive = tl;                                  // el timeline es el viewport ACTIVO

        // ---- [5] 0 + flechas: cada eje su zoom ----
        tl->mode = Timeline::TL_MODE_CURVES;
        float f0 = tl->pxPerFrame, u0 = tl->pxPerUnit;
        LayoutTimelineNavFrame(1, 0, true, false);            // 0 + derecha
        float f1 = tl->pxPerFrame, u1 = tl->pxPerUnit;
        printf("      [symbkeys] 0+derecha : pxPerFrame %.2f -> %.2f | pxPerUnit %.2f -> %.2f\n", f0,f1,u0,u1);
        bool okZH = (f1 > f0 + 1e-4f) && (fabsf(u1 - u0) < 1e-4f);
        printf("                 zoom HORIZONTAL y el vertical intacto: %s\n", okZH?"OK":"MAL");
        LayoutTimelineNavFrame(0, -1, true, false);           // 0 + arriba
        float f2 = tl->pxPerFrame, u2 = tl->pxPerUnit;
        printf("      [symbkeys] 0+arriba  : pxPerFrame %.2f -> %.2f | pxPerUnit %.2f -> %.2f\n", f1,f2,u1,u2);
        bool okZV = (u2 > u1 + 1e-4f) && (fabsf(f2 - f1) < 1e-4f);
        printf("                 zoom VERTICAL y el horizontal intacto: %s\n",
               okZV ? "OK" : "MAL (arriba/abajo tocaba el zoom horizontal!)");

        // ---- [2] * + arriba/abajo: panea (antes: nada) ----
        float v0 = tl->viewCenterV;
        LayoutTimelineNavFrame(0, -1, false, true);           // * + arriba
        printf("      [symbkeys] *+arriba  : centro del valor %.3f -> %.3f -> %s\n", v0, tl->viewCenterV,
               (fabsf(tl->viewCenterV - v0) > 1e-5f) ? "PANEA OK" : "NO HACE NADA!");
        bool okPan = (fabsf(tl->viewCenterV - v0) > 1e-5f);

        // ---- [3] flechas arriba/abajo = tecla al VIEWPORT ACTIVO (en el timeline: saltar de keyframe) ----
        CurrentFrame = 1;
        bool okJump1 = LayoutKeyViewport(W3dK_DOWN, false);
        int fr1 = CurrentFrame;
        LayoutKeyViewport(W3dK_DOWN, false);
        int fr2 = CurrentFrame;
        LayoutKeyViewport(W3dK_UP, false);
        int fr3 = CurrentFrame;
        printf("      [symbkeys] tecla arriba/abajo al viewport activo: frame 1 -> %d -> %d -> %d (keys en 5/15/25)\n",
               fr1, fr2, fr3);
        bool okJump = okJump1 && fr1 == 5 && fr2 == 15 && fr3 == 5;
        printf("                 salta a los keyframes: %s\n", okJump?"OK":"MAL");
        // la repeticion de flecha mantenida NO salta (corre cada frame: serian 30 saltos por segundo)
        CurrentFrame = 1;
        LayoutTimelineNavFrame(0, -1, false, false);
        printf("      [symbkeys] flecha MANTENIDA (cada frame): frame %d -> %s\n", CurrentFrame,
               (CurrentFrame == 1) ? "no salta OK" : "SALTA EN LA REPETICION!");
        bool okNoRep = (CurrentFrame == 1);

        // ---- [1] el '1' del telefono ES la g de PC: va al VIEWPORT ACTIVO y mueve los KEYFRAMES ----
        tl->DopeSelectAll();
        int framePrev = CurrentFrame;
        bool took = LayoutKeyViewport(W3dK_G, false);
        printf("      [symbkeys] '1' del telefono = tecla g al viewport activo -> transform de keyframes: %s\n",
               (took && DopeXformActive()) ? "OK" : "MAL (movia el objeto del viewport3d!)");
        bool okXf = (took && DopeXformActive());
        printf("                 el frame actual quedo QUIETO: %s\n",
               (CurrentFrame == framePrev) ? "OK" : "MAL");
        bool okStill = (CurrentFrame == framePrev);
        if (DopeXformActive()) DopeXformCancel();

        viewPortActive = vpPrev;
        delete tl;
        RemoveAnimations(*o); CurrentFrame = 1;
        if (!okZH || !okZV || !okPan || !okJump || !okNoRep || !okXf || !okStill){
            err="symbkeys: las teclas del timeline en symbian no andan"; return false; }
        return true;
    }

    // ---- ATAJOS REASIGNABLES (app/W3dShortcuts.h). En --script el archivo es /tmp/w3d_prueba_atajos.start y arranca
    //      con los de fabrica (main.cpp), asi las pruebas nunca tocan el shortcuts.start del usuario.
    //   atajoscheck                    la tabla: sin combinaciones por defecto repetidas en un contexto, todas leibles,
    //                                  y cada nombre de tecla ida y vuelta
    //   atajo <id> <lista>             fija las combinaciones ("Ctrl+M, G"; vacio = ninguna)
    //   atajoagregar <id> <combo>      agrega una (como la ventana): se la saca a la otra funcion del contexto
    //   atajover <id> <lista>          ERROR si la funcion no tiene exactamente esa lista ("" = ninguna)
    //   atajoreset [id]                vuelve a fabrica (una o todas)
    //   atajosguardar / atajoscargar   escribe / relee el archivo
    //   atajocapturar <id> <combo>     la ventana esperando tecla + la tecla apretada por la puerta real
    //   teclareal <vista> <combo>      la combinacion por la MISMA puerta que el teclado (InputUserSDL3), con el foco
    //                                  en el viewport <vista> (3d uv timeline outliner 2d props ide)
    //   objvisible <0|1>               ERROR si el objeto activo no esta asi
    //   xformactivo <0|1>              ERROR si (no) hay un transform de objetos/malla en curso en el 3D
    if (cmd == "shortcutscheck") {
        int bad = 0;
        for (int i = 0; i < W3dShortcutsCount(); i++) {
            const W3dShortcutDef& a = W3dShortcutInfo(i);
            std::vector<W3dCombo> v = W3dShortcutCombos(i);
            // (las operaciones SIN tecla de fabrica -defecto ""- no tienen nada que leer, pero si una accion propia
            //  y alguien registrado que la corra)
            const bool noKey = !a.defaultValue || !a.defaultValue[0];
            if (v.empty() && !noKey) { printf("      [atajoscheck] %s: el defecto '%s' no se pudo leer\n", a.id, a.defaultValue); bad++; }
            if (noKey && !a.action) { printf("      [atajoscheck] %s: sin tecla y sin accion (no haria nada)\n", a.id); bad++; }
            if (a.action && !W3dShortcutHasDispatch(a.action)) { printf("      [atajoscheck] %s: nadie corre '%s'\n", a.id, a.action); bad++; }
            for (int j = 0; j < i; j++) {
                if (!W3dShortcutSameScope(W3dShortcutInfo(j).ctx, a.ctx)) continue;
                const std::vector<W3dCombo>& w = W3dShortcutCombos(j);
                for (size_t x = 0; x < v.size(); x++) for (size_t y = 0; y < w.size(); y++)
                    if (v[x] == w[y]) { printf("      [atajoscheck] %s y %s comparten %s\n", a.id, W3dShortcutInfo(j).id, W3dComboText(v[x]).c_str()); bad++; }
                if (!strcmp(W3dShortcutInfo(j).id, a.id)) { printf("      [atajoscheck] id repetido %s\n", a.id); bad++; }
            }
            for (size_t x = 0; x < v.size(); x++) {
                W3dCombo c; if (!W3dComboFromText(W3dComboText(v[x]), c) || !(c == v[x])) { printf("      [atajoscheck] %s: '%s' no vuelve\n", a.id, W3dComboText(v[x]).c_str()); bad++; }
            }
        }
        const int keys[] = { W3dK_RETURN, W3dK_ESCAPE, W3dK_DELETE, W3dK_TAB, W3dK_SPACE, W3dK_KP_PERIOD, W3dK_KP_0, W3dK_F1, W3dK_F12, ',', '+', '/', '.', 'q', '7' };
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
            W3dCombo c(keys[k], W3dMOD_CTRL | W3dMOD_SHIFT), d;
            if (!W3dComboFromText(W3dComboText(c), d) || !(c == d)) { printf("      [atajoscheck] '%s' no vuelve\n", W3dComboText(c).c_str()); bad++; }
        }
        printf("      [atajoscheck] %d funciones, %d problemas\n", W3dShortcutsCount(), bad);
        if (bad) { err = "shortcutscheck: la tabla tiene problemas"; return false; }
        return true;
    }
    if (cmd == "shortcut" || cmd == "shortcutadd" || cmd == "shortcutshow") {
        std::string id; ss >> id;
        std::string rest; std::getline(ss, rest);
        while (!rest.empty() && (rest[0] == ' ' || rest[0] == '\t')) rest.erase(0, 1);
        if (rest.size() >= 2 && rest[0] == '"' && rest[rest.size() - 1] == '"') rest = rest.substr(1, rest.size() - 2);
        const int i = W3dShortcutFind(id.c_str());
        if (i < 0) { err = cmd + ": no existe la funcion '" + id + "'"; return false; }
        if (cmd == "shortcut") {
            if (!W3dShortcutsSet(i, rest.c_str())) { err = "shortcut: no se entiende '" + rest + "'"; return false; }
        } else if (cmd == "shortcutadd") {
            W3dCombo c; if (!W3dComboFromText(rest, c)) { err = "shortcutadd: no se entiende '" + rest + "'"; return false; }
            int removed = -1; W3dShortcutAdd(i, c, &removed);
            if (removed >= 0) printf("      [atajoagregar] %s se la saco a %s\n", rest.c_str(), W3dShortcutInfo(removed).id);
        } else if (W3dShortcutText(i) != rest) {
            err = "atajover: " + id + " tiene '" + W3dShortcutText(i) + "', se esperaba '" + rest + "'"; return false;
        }
        printf("      [%s] %s = %s\n", cmd.c_str(), id.c_str(), W3dShortcutText(i).c_str());
        return true;
    }
    if (cmd == "shortcutreset") {
        std::string id; ss >> id;
        if (id.empty()) { W3dShortcutsResetAll(); printf("      [atajoreset] todos\n"); return true; }
        const int i = W3dShortcutFind(id.c_str());
        if (i < 0) { err = "shortcutreset: no existe '" + id + "'"; return false; }
        W3dShortcutReset(i);
        printf("      [atajoreset] %s = %s\n", id.c_str(), W3dShortcutText(i).c_str());
        return true;
    }
    if (cmd == "shortcutssave") {
        if (!W3dShortcutsSave()) { err = "shortcutssave: no se pudo escribir " + W3dShortcutsPath(); return false; }
        printf("      [atajosguardar] %s\n", W3dShortcutsPath().c_str());
        return true;
    }
    if (cmd == "shortcutsload") {
        if (!W3dShortcutsLoad()) { err = "shortcutsload: no se pudo leer " + W3dShortcutsPath(); return false; }
        printf("      [atajoscargar] %s\n", W3dShortcutsPath().c_str());
        return true;
    }
    if (cmd == "keyreal" || cmd == "shortcutcapture") {
        std::string curView; ss >> curView;
        std::string rest; std::getline(ss, rest);
        while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        int kind = 1;
        if (cmd == "shortcutcapture") {
            const int i = W3dShortcutFind(curView.c_str());
            if (i < 0) { err = "shortcutcapture: no existe '" + curView + "'"; return false; }
            g_shortcutCapturing = i;
        } else {
            kind = curView == "3d" ? 1 : curView == "outliner" ? 2 : curView == "props" ? 3 : curView == "uv" ? 4 :
                   curView == "timeline" ? 5 : curView == "2d" ? 6 : curView == "ide" ? 8 : -1;
            if (kind < 0) { err = "keyreal: vista desconocida '" + curView + "'"; return false; }
        }
        W3dCombo c; if (!W3dComboFromText(rest, c)) { err = cmd + ": no se entiende '" + rest + "'"; return false; }
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* vp = VK::Find(rootViewport, kind);
        if (!vp) { err = cmd + ": no hay un viewport '" + curView + "' en el layout"; return false; }
        extern void InputUserSDL3(SDL_Event&);
        // el foco por hover sale de la posicion REAL del mouse: se congela en el viewport pedido mientras dura la tecla
        const bool frozen = ViewPortClickDown;
        viewPortActive = vp; ViewPortClickDown = true;
        struct Ev { static void Key(Uint32 type, SDL_Keycode k, Uint16 mod) { extern void InputUserSDL3(SDL_Event&);
            SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.key.keysym.sym = k; ev.key.keysym.mod = mod;
            ev.key.keysym.scancode = SDL_GetScancodeFromKey(k); ev.key.state = (type == SDL_KEYDOWN) ? SDL_PRESSED : SDL_RELEASED;
            InputUserSDL3(ev); } };
        Uint16 mod = 0;
        if (c.mods & W3dMOD_CTRL)  { mod |= KMOD_LCTRL;  Ev::Key(SDL_KEYDOWN, SDLK_LCTRL, mod); }
        if (c.mods & W3dMOD_SHIFT) { mod |= KMOD_LSHIFT; Ev::Key(SDL_KEYDOWN, SDLK_LSHIFT, mod); }
        if (c.mods & W3dMOD_ALT)   { mod |= KMOD_LALT;   Ev::Key(SDL_KEYDOWN, SDLK_LALT, mod); }
        extern SDL_Keycode W3dKeyPublicASDL(int);
        const SDL_Keycode k = W3dKeyPublicASDL(c.key);
        if (k == SDLK_UNKNOWN) { err = cmd + ": la tecla no existe en SDL"; return false; }
        Ev::Key(SDL_KEYDOWN, k, mod);
        Ev::Key(SDL_KEYUP, k, mod);
        if (c.mods & W3dMOD_ALT)   { mod &= ~KMOD_LALT;   Ev::Key(SDL_KEYUP, SDLK_LALT, mod); }
        if (c.mods & W3dMOD_SHIFT) { mod &= ~KMOD_LSHIFT; Ev::Key(SDL_KEYUP, SDLK_LSHIFT, mod); }
        if (c.mods & W3dMOD_CTRL)  { mod &= ~KMOD_LCTRL;  Ev::Key(SDL_KEYUP, SDLK_LCTRL, mod); }
        if (!frozen) ViewPortClickDown = false;
        if (rootViewport) rootViewport->Render();
        printf("      [%s] %s %s\n", cmd.c_str(), curView.c_str(), W3dComboText(c).c_str());
        return true;
    }
    // ---- shortcutswindow [contexto] [fila] : abre la ventana de atajos en ese contexto (W3dShortcutCtx) y fila ----
    if (cmd == "shortcutswindow") {
        int c = -1, f = -1; ss >> c >> f;
        extern void OpenShortcutsPopup(); OpenShortcutsPopup();
        ShortcutsPopup* ap = ShortcutsCurrentPopup();
        if (!ap) { err = "shortcutswindow: no abrio"; return false; }
        if (c >= 0) { ap->ctx = c; ap->sel = 0; ap->BuildRows(); }
        if (f >= 0) { ap->sel = f; ap->EnsureVisible(); }
        if (rootViewport) rootViewport->Render();
        printf("      [atajosventana] contexto %d, %d funciones, fila %d (%s)\n", ap->ctx, (int)ap->rows.size(), ap->sel,
               ap->Selected() >= 0 ? W3dShortcutInfo(ap->Selected()).id : "-");
        return true;
    }
    // ---- menushortcut <hint> <esperado...> : lo que muestra un item de menu con ese hint ("@3d.move"), por la misma
    //      puerta que el dibujo del menu (MenuShortcutVisible). "-" = vacio ----
    if (cmd == "menushortcut") {
        std::string hint; ss >> hint;
        std::string esp; std::getline(ss, esp);
        while (!esp.empty() && esp[0] == ' ') esp.erase(0, 1);
        if (esp == "-") esp.clear();
        MenuItem it("x", 0);
        it.shortcut = hint;
        const std::string ve = MenuShortcutVisible(&it);
        printf("      [menuatajo] %s -> '%s'\n", hint.c_str(), ve.c_str());
        if (ve != esp) { err = "menuatajo: " + hint + " muestra '" + ve + "', se esperaba '" + esp + "'"; return false; }
        return true;
    }
    // ---- textreal <vista> <texto> : texto TIPEADO por la misma puerta que el teclado (SDL_TEXTINPUT), con el foco en
    //      el viewport <vista> (3d uv timeline outliner 2d props ide) ----
    // ---- evmouse down|up|move <x> <y> [left|right|middle] [clicks] : un evento de mouse REAL por la entrada de siempre
    //      (InputUserSDL3), en coordenadas de la ventana. En 'move' el 4to argumento es lo que SDL dice que esta
    //      apretado (e.motion.state): left (el de siempre), right, middle o none (el mouse SIN boton: el soltar ya paso) ----
    if (cmd == "evmouse") {
        std::string q, b = "left"; int x = 0, y = 0, clicks = 1; ss >> q >> x >> y >> b >> clicks;
        extern void InputUserSDL3(SDL_Event&);
        SDL_Event ev; memset(&ev, 0, sizeof(ev));
        const Uint8 button = (b == "right") ? SDL_BUTTON_RIGHT : (b == "middle") ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
        static int prevX = 0, prevY = 0;   // (el xrel / yrel del movimiento: desde el evento anterior)
        if (q == "move") {
            ev.type = SDL_MOUSEMOTION; ev.motion.x = x; ev.motion.y = y; ev.motion.xrel = x - prevX; ev.motion.yrel = y - prevY;
            ev.motion.state = (b == "none") ? 0 : (b == "right") ? SDL_BUTTON_RMASK : (b == "middle") ? SDL_BUTTON_MMASK : SDL_BUTTON_LMASK;
        }
        else { ev.type = (q == "down") ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; ev.button.x = x; ev.button.y = y;
               ev.button.button = button; ev.button.clicks = (Uint8)clicks; ev.button.state = (q == "down") ? SDL_PRESSED : SDL_RELEASED; }
        prevX = x; prevY = y;
        InputUserSDL3(ev);
        if (rootViewport) rootViewport->Render();
        if (PopUpActive) PopUpActive->Render();
        return true;
    }

    // trtactil orbitar|otro: el panel de la ultima operacion con el DEDO. Tocar AFUERA del panel lo acepta y el toque
    // SIGUE siendo del viewport: 'orbitar' = arrastrar en la Vista 3D ya orbita con el PRIMER toque; 'otro' = un toque
    // en otro viewport (el outliner) es de ese viewport. Antes el primer toque solo cerraba el panel y se perdia (el
    // mouse sintetizado del touch se descartaba con un popup abierto y el FINGERDOWN lo consumia al cerrarlo).
    // Los eventos van en el orden de SDL: el mouse sintetizado (which = SDL_TOUCH_MOUSEID) y despues el del dedo.
    if (cmd == "trtouch") {
        std::string that; ss >> that;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        struct Touch {
            static void SendTo(SDL_Event& e) { extern void InputUserSDL3(SDL_Event&); InputUserSDL3(e); }
            static void Mouse(Uint32 type, int x, int y, int px, int py) {
                SDL_Event e; memset(&e, 0, sizeof(e)); e.type = type;
                if (type == SDL_MOUSEMOTION) { e.motion.which = SDL_TOUCH_MOUSEID; e.motion.state = SDL_BUTTON_LMASK;
                    e.motion.x = x; e.motion.y = y; e.motion.xrel = x - px; e.motion.yrel = y - py; }
                else { e.button.which = SDL_TOUCH_MOUSEID; e.button.button = SDL_BUTTON_LEFT; e.button.clicks = 1;
                    e.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED; e.button.x = x; e.button.y = y; }
                if (window) SDL_WarpMouseInWindow(window, (float)x, (float)y);
                SendTo(e);
            }
            static void SendFinger(Uint32 type, int x, int y, int px, int py) {
                int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
                if (ww <= 0 || hh <= 0) { ww = MenuScreenW; hh = MenuScreenH; }
                SDL_Event e; memset(&e, 0, sizeof(e)); e.type = type; e.tfinger.fingerId = 1;
                e.tfinger.x = ((float)x + 0.5f) / (float)ww; e.tfinger.y = ((float)y + 0.5f) / (float)hh;
                e.tfinger.dx = (float)(x - px) / (float)ww;  e.tfinger.dy = (float)(y - py) / (float)hh;
                e.tfinger.pressure = (type == SDL_FINGERUP) ? 0.0f : 1.0f;
                SendTo(e);
            }
            static void Down(int x, int y)  { Mouse(SDL_MOUSEBUTTONDOWN, x, y, x, y); SendFinger(SDL_FINGERDOWN, x, y, x, y); }
            static void Move(int x, int y, int px, int py) { Mouse(SDL_MOUSEMOTION, x, y, px, py); SendFinger(SDL_FINGERMOTION, x, y, px, py); }
            static void Up(int x, int y) { Mouse(SDL_MOUSEBUTTONUP, x, y, x, y); SendFinger(SDL_FINGERUP, x, y, x, y); }
        };
        bool ok = true;
        #define TRT_SHOW(cond, that) do { const bool _c = (cond); printf("      [trtactil] %-62s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        if (!rootViewport) { err = "trtouch: sin layout"; return false; }
        rootViewport->Render();
        if (!ViewportOperationPanel::Current()) { err = "trtouch: el panel de la ultima operacion no esta abierto"; return false; }
        if (that == "orbit") {
            Viewport3D* v3 = (Viewport3D*)VK::Find(rootViewport, 1);
            if (!v3) { err = "trtouch: sin Vista 3D"; return false; }
            // un punto de la Vista 3D lejos del panel (el panel va abajo a la izquierda)
            const int x0 = v3->x + v3->width * 3 / 4, y0 = v3->y + v3->height / 3;
            if (PopUpActive->Contains(x0, y0)) { err = "trtouch: el punto de prueba cae sobre el panel"; return false; }
            const Quaternion before = v3->viewRot;
            const int step = 25 * GlobalScale;
            Touch::Down(x0, y0);
            SDL_Delay(220);   // la ventana anti-gesto del tactil (kWaitGestureMs = 180 en controls.cpp): antes no arrastra
            int px = x0, py = y0;
            for (int k = 1; k <= 4; k++) { const int x = x0 + k * step, y = y0 + k * step / 3; Touch::Move(x, y, px, py); px = x; py = y; }
            Touch::Up(px, py);
            const Quaternion r = v3->viewRot;
            const float d = fabsf(r.w - before.w) + fabsf(r.x - before.x) + fabsf(r.y - before.y) + fabsf(r.z - before.z);
            printf("      [trtactil] la vista giro %.4f\n", d);
            TRT_SHOW(TransformRedoType() < 0, "arrastrar el dedo en la Vista 3D acepta el panel");
            TRT_SHOW(d > 1e-3f, "...y el PRIMER toque ya orbita (no se pierde)");
        } else if (that == "cancel" || that == "accept" || that == "mousecancel" || that == "mouseaccept") {
            Viewport3D* v3 = (Viewport3D*)VK::Find(rootViewport,1);
            if (!v3 || !ActiveObj) { err="trtouch: sin vista u objeto activo";return false; }
            v3->ToolbarUpdate();
            Button* btn = BarRoleBtn(v3->ToolButtons,(that == "cancel" || that == "mousecancel") ? TBR_Cancel : TBR_Accept);
            if (!btn || !btn->visible || !v3->ToolbarVisible()) { err="trtouch: falta el boton";return false; }
            int mx=btn->sx+btn->width/2, my=btn->sy+btn->height/2;
            if(PopUpActive->Contains(mx,my)){err="trtouch: la tarjeta tapa la barra";return false;}
            Button* undo = BarRoleBtn(v3->ToolButtons, TBR_Undo);
            Button* redo = BarRoleBtn(v3->ToolButtons, TBR_Redo);
            TRT_SHOW(undo && redo && !undo->visible && !redo->visible, "la barra reemplaza el historial");
            TRT_SHOW(PopUpActive->y + PopUpActive->popUpWindow->height <= v3->y + v3->height - v3->ToolbarHeight(),
                     "la tarjeta queda arriba de la barra");
            if (that == "mousecancel" || that == "mouseaccept") {
                LayoutClickUI(mx, my);
            } else {
                Touch::Down(mx,my);
                TRT_SHOW(ViewportOperationPanel::Current(v3),"apoyar el dedo sobre la barra conserva la tarjeta");
                Touch::Up(mx,my);
            }
            TRT_SHOW(!ViewportOperationPanel::Current(v3),"la barra ejecuta aceptar/cancelar");
        } else if (that == "other") {
            ViewportBase* other = VK::Find(rootViewport, 2);   // el outliner
            if (!other) other = VK::Find(rootViewport, 3);
            if (!other) { err = "trtouch: hace falta el outliner o las propiedades"; return false; }
            const int x0 = other->x + other->width / 2, y0 = other->y + other->height / 2;
            Touch::Down(x0, y0);
            TRT_SHOW(TransformRedoType() < 0, "un toque en otro viewport acepta el panel");
            TRT_SHOW(viewPortActive == other, "...y el toque es de ESE viewport");
            Touch::Up(x0, y0);
        } else { err = "trtouch: uso: trtouch orbit|other|accept|cancel"; return false; }
        #undef TRT_SHOW
        if (!ok) { err = "trtouch: el primer toque con el panel abierto no hace lo que se toco"; return false; }
        return true;
    }
    // trfoco: con el panel de la ultima operacion abierto (semi-modal), el viewport ACTIVO sigue al mouse por los
    // eventos reales (antes quedaba clavado en el 3D) y un click en OTRO viewport confirma el panel y el click es
    // de ese viewport (antes el 3D seguia activo y le envolvia el cursor: saltaba a la esquina opuesta)
    if (cmd == "trfocus") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        struct Ev {
            static void Move(int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event mv; memset(&mv, 0, sizeof(mv)); mv.type = SDL_MOUSEMOTION; mv.motion.x = x; mv.motion.y = y; InputUserSDL3(mv); }
            static void SendButton(Uint32 type, int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = 0;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); } };
        bool ok = true;
        #define TRF_SHOW(cond, that) do { const bool _c = (cond); printf("      [trfoco] %-62s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        if (!rootViewport) { err = "trfocus: sin layout"; return false; }
        rootViewport->Render();
        ViewportBase* v3 = VK::Find(rootViewport, 1);
        ViewportBase* other = VK::Find(rootViewport, 2);   // el outliner
        if (!other) other = VK::Find(rootViewport, 3);
        if (!v3 || !other) { err = "trfocus: hace falta un viewport 3D y otro (outliner o propiedades)"; return false; }
        if (TransformRedoType() < 0) { err = "trfocus: el panel de la ultima operacion no esta abierto"; return false; }
        const int c3x = v3->x + v3->width / 2, c3y = v3->y + v3->height / 3;
        const int cox = other->x + other->width / 2, coy = other->y + other->height / 2;
        Ev::Move(c3x, c3y);
        TRF_SHOW(viewPortActive == v3, "mouse en el 3D: el 3D es el activo");
        Ev::Move(cox, coy);
        TRF_SHOW(viewPortActive == other, "mouse en el otro viewport: el activo lo SIGUE (panel abierto)");
        TRF_SHOW(TransformRedoType() >= 0, "...y el panel sigue abierto (solo pasar no confirma)");
        Ev::Move(c3x, c3y);
        TRF_SHOW(viewPortActive == v3, "vuelve al 3D");
        Ev::Move(cox, coy);
        Ev::SendButton(SDL_MOUSEBUTTONDOWN, cox, coy);
        TRF_SHOW(TransformRedoType() < 0, "click en el otro viewport: el panel se confirma (se cierra)");
        TRF_SHOW(viewPortActive == other, "...y el click es de ESE viewport (no del 3D)");
        Ev::Move(cox + 3, coy + 2);
        TRF_SHOW(viewPortActive == other, "...arrastrando no vuelve al 3D");
        Ev::SendButton(SDL_MOUSEBUTTONUP, cox + 3, coy + 2);
        #undef TRF_SHOW
        if (!ok) { err = "trfocus: el panel de la ultima operacion traba el viewport activo"; return false; }
        return true;
    }

    // ---- viewtouch 0|1 : el toggle "vista" de la barra tactil (el dedo navega en Edit Mode / pintura) ----
    if (cmd == "viewtouch") { int v = 0; ss >> v; extern bool g_viewEditMode; g_viewEditMode = (v != 0); return true; }
    // ---- gizmomode n : fija el modo del gizmo (0 mover, 1 rotar, 2 escalar) ----
    if (cmd == "gizmomode") { int m = 0; ss >> m; GizmoSetMode(m); return true; }
    // ---- orient <0..3> : la orientacion del transform (0 Global, 1 Local, 2 View, 3 Normal), como el menu ----
    if (cmd == "orient") { int o = 0; ss >> o; transformOrientation = (TransformOrient)(o < 0 ? 0 : o > 3 ? 3 : o); g_redraw = true; return true; }
    // ---- gizmomodes : el gizmo con sus 3 modos, con eventos de mouse REALES. Click rapido = modo siguiente (sin
    //      cambio ni paso de undo); rotar con el semicirculo de un eje (el punto agarrado queda bajo el puntero);
    //      escalar con la punta cuadrada; un toque (dedo) tambien cambia de modo ----
    // ---- gizmocenter : el gizmo de ROTAR agarrado en el CENTRO = R R (giro libre / orbital), no un eje. Un anillo
    //      visto de canto pasa por el centro y antes se llevaba el click ----
    if (cmd == "gizmocenter") {
#ifndef W3D_SYMBIAN
        if (!rootViewport) { err = "gizmocenter: sin layout"; return false; }
        rootViewport->Render();
        extern Viewport3D* Viewport3DActive;
        Viewport3D* vp = Viewport3DActive;
        if (!vp || !ActiveObj) { err = "gizmocenter: sin viewport 3D / objeto activo"; return false; }
        struct EV {
            static void SendButton(Uint32 type, int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = 0;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y, int rx, int ry) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = 0; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; ev.motion.xrel = rx; ev.motion.yrel = ry; InputUserSDL3(ev); }
        };
        GizmoSetMode(GizmoModeRotate);
        rootViewport->Render();
        float cx = 0, cy = 0;
        if (!vp->ProjectPoint(ActiveObj->pos, cx, cy)) { err = "gizmocenter: el objeto no se ve"; return false; }
        const Quaternion r0 = ActiveObj->Rot();
        const int X0 = vp->x + (int)cx, Y0 = vp->y + (int)cy;
        EV::Move(X0, Y0, 0, 0); EV::SendButton(SDL_MOUSEBUTTONDOWN, X0, Y0);
        for (int i = 1; i <= 12; i++) EV::Move(X0 + i * 5, Y0 + i * 2, 5, 2);
        const int grabbedAxis = axisSelect;
        const int edge = vp->x + vp->width - 1;
        EV::Move(edge, Y0, edge - X0 - 60, -24);
        const int wrapped = lastMouseX;
        const Quaternion atEdge = ActiveObj->Rot();
        EV::Move(wrapped + 12, Y0, 12, 0);
        const Quaternion after = ActiveObj->Rot();
        EV::SendButton(SDL_MOUSEBUTTONUP, wrapped + 12, Y0);
        const float stepDot = fabsf(atEdge.w*after.w + atEdge.x*after.x + atEdge.y*after.y + atEdge.z*after.z);
        const float degrees = 2.0f * acosf(stepDot > 1.0f ? 1.0f : stepDot) * 57.2957795f;
        if (wrapped > vp->x + vp->width / 4 || fabsf(degrees - 1.2f) > 0.1f) {
            err = "gizmocenter: el mouse no envolvio o salto la rotacion"; return false;
        }
        const float dot = fabsf(r0.w*ActiveObj->Rot().w + r0.x*ActiveObj->Rot().x + r0.y*ActiveObj->Rot().y + r0.z*ActiveObj->Rot().z);
        const float turn = 2.0f * acosf(dot > 1.0f ? 1.0f : dot) * 57.2957795f;
        printf("      [gizmocentro] eje=%d (orbital=%d) giro=%.1f grados\n", grabbedAxis, (int)OrbitalAxis, turn);
        GizmoSetMode(GizmoModeMove);
        if (grabbedAxis != OrbitalAxis) { err = "gizmocenter: el centro agarro un eje, no el giro libre"; return false; }
        if (turn < 1.0f) { err = "gizmocenter: el arrastre no giro el objeto"; return false; }
        return true;
#else
        return true;
#endif
    }
    if (cmd == "gizmomodes") {
#ifndef W3D_SYMBIAN
        if (!rootViewport) { err = "gizmomodes: sin layout"; return false; }
        rootViewport->Render();
        extern Viewport3D* Viewport3DActive;
        Viewport3D* vp = Viewport3DActive;
        if (!vp || !ActiveObj) { err = "gizmomodes: sin viewport 3D / objeto activo"; return false; }
        struct EV {
            static void SendButton(Uint32 type, int x, int y, Uint32 who) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = who;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = 0; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; InputUserSDL3(ev); }
        };
        bool ok = true;
        GizmoSetMode(GizmoModeMove);
        rootViewport->Render();
        float sx = 0, sy = 0;
        // (1) click rapido en el centro: pasa a ROTAR, nada se mueve y no queda paso de undo
        if (!GizmoHandleInScreen(vp, GizmoCenter, sx, sy)) { err = "gizmomodes: no hay gizmo"; return false; }
        const Vector3 pos0 = ActiveObj->pos; const void* undo0 = UndoLast();
        int X0 = vp->x + (int)sx, Y0 = vp->y + (int)sy;
        EV::Move(X0, Y0); EV::SendButton(SDL_MOUSEBUTTONDOWN, X0, Y0, 0); EV::SendButton(SDL_MOUSEBUTTONUP, X0, Y0, 0);
        const bool aRotate = GizmoMode() == GizmoModeRotate, still = (ActiveObj->pos - pos0).Length() < 1e-5f && UndoLast() == undo0;
        printf("      [gizmomodos] click rapido -> modo=%d (rotar=1) sin cambios=%d\n", GizmoMode(), still);
        if (!aRotate || !still) ok = false;
        // (2) ROTAR: arrastrar el semicirculo del eje Z (vertical) 30 grados antihorario alrededor del centro
        rootViewport->Render();
        float cx = 0, cy = 0;
        Vector3 c = ActiveObj->pos; vp->ProjectPoint(c, cx, cy);
        if (!GizmoHandleInScreen(vp, GizmoAxisZ, sx, sy)) { err = "gizmomodes: no encuentro el semicirculo Z"; return false; }
        const Quaternion r0 = ActiveObj->Rot();
        const float rad = sqrtf((sx - cx) * (sx - cx) + (sy - cy) * (sy - cy)), a0 = atan2f(-(sy - cy), sx - cx);
        EV::Move(vp->x + (int)sx, vp->y + (int)sy); EV::SendButton(SDL_MOUSEBUTTONDOWN, vp->x + (int)sx, vp->y + (int)sy, 0);
        float axf = sx, ayf = sy;
        for (int i = 1; i <= 15; i++) {
            const float a = a0 + (30.0f * i / 15.0f) * 3.14159265f / 180.0f;
            axf = cx + rad * cosf(a); ayf = cy - rad * sinf(a);
            EV::Move(vp->x + (int)(axf + 0.5f), vp->y + (int)(ayf + 0.5f));
        }
        EV::SendButton(SDL_MOUSEBUTTONUP, vp->x + (int)(axf + 0.5f), vp->y + (int)(ayf + 0.5f), 0);
        const float turn = 2.0f * acosf(fabsf(r0.w*ActiveObj->Rot().w + r0.x*ActiveObj->Rot().x + r0.y*ActiveObj->Rot().y + r0.z*ActiveObj->Rot().z) > 1.0f ? 1.0f :
                                        fabsf(r0.w*ActiveObj->Rot().w + r0.x*ActiveObj->Rot().x + r0.y*ActiveObj->Rot().y + r0.z*ActiveObj->Rot().z)) * 57.2957795f;
        // (el puntero recorre 30 grados de un circulo EN PANTALLA; en el plano del circulo, visto en perspectiva como
        //  una elipse, son menos: lo que se pide es que gire y que el punto agarrado siga al puntero)
        printf("      [gizmomodos] rotar: giro %.1f grados\n", turn);
        if (turn < 5.0f) ok = false;
        // el SENTIDO: el punto del arco agarrado, girado con la rotacion del objeto, cae bajo el puntero final
        {
            Vector3 o, d0;   // punto agarrado en el mundo: se reconstruye proyectando el arco (el centro del semicirculo)
            CameraBase cam = vp->ViewCam(); Vector3 hc = (cam.pos - c).Normalized();
            Vector3 dir = hc - Vector3(0, 1, 0) * hc.Dot(Vector3(0, 1, 0)); dir = dir.Normalized();   // el +Z de la UI es el Y interno
            float s1x, s1y; vp->ProjectPoint(c + dir, s1x, s1y);
            const float R = sqrtf((s1x - cx) * (s1x - cx) + (s1y - cy) * (s1y - cy));
            const Vector3 Pw = c + dir * (rad / (R > 1e-4f ? R : 1.0f));
            const Quaternion dq = ActiveObj->Rot() * r0.Inverted();
            const Vector3 Pr = c + dq * (Pw - c);
            float px, py; vp->ProjectPoint(Pr, px, py);
            const float dist = sqrtf((px - axf) * (px - axf) + (py - ayf) * (py - ayf));
            printf("      [gizmomodos] rotar: el punto agarrado quedo a %.1f px del puntero\n", dist);
            if (dist > 6.0f * GlobalScale) ok = false;
            (void)o; (void)d0;
        }
        // (3) click rapido -> ESCALAR; arrastrar la punta X hacia afuera: escala X sube, Y/Z no
        rootViewport->Render();
        GizmoHandleInScreen(vp, GizmoCenter, sx, sy);
        X0 = vp->x + (int)sx; Y0 = vp->y + (int)sy;
        EV::Move(X0, Y0); EV::SendButton(SDL_MOUSEBUTTONDOWN, X0, Y0, 0); EV::SendButton(SDL_MOUSEBUTTONUP, X0, Y0, 0);
        printf("      [gizmomodos] click rapido -> modo=%d (escalar=2)\n", GizmoMode());
        if (GizmoMode() != GizmoModeScale) ok = false;
        rootViewport->Render();
        vp->ProjectPoint(ActiveObj->pos, cx, cy);
        if (!GizmoHandleInScreen(vp, GizmoAxisX, sx, sy)) { err = "gizmomodes: no encuentro la punta X"; return false; }
        const Vector3 s0 = ActiveObj->scale;
        const float ux = 120.0f * GlobalScale, uy = 0.0f;   // un arrastre a la derecha duplica X
        EV::Move(vp->x + (int)sx, vp->y + (int)sy); EV::SendButton(SDL_MOUSEBUTTONDOWN, vp->x + (int)sx, vp->y + (int)sy, 0);
        for (int i = 1; i <= 10; i++) EV::Move(vp->x + (int)(sx + ux * i / 10.0f), vp->y + (int)(sy + uy * i / 10.0f));
        EV::SendButton(SDL_MOUSEBUTTONUP, vp->x + (int)(sx + ux), vp->y + (int)(sy + uy), 0);
        printf("      [gizmomodos] escalar X: %.3f -> %.3f (y %.3f -> %.3f)\n", s0.x, ActiveObj->scale.x, s0.z, ActiveObj->scale.z);
        if (fabsf(ActiveObj->scale.x - s0.x * 2.0f) > 1e-3f || fabsf(ActiveObj->scale.z - s0.z) > 1e-3f) ok = false;
        // (4) un TOQUE con el dedo sobre el gizmo: modo siguiente (vuelve a mover)
        rootViewport->Render();
        GizmoHandleInScreen(vp, GizmoCenter, sx, sy);
        X0 = vp->x + (int)sx; Y0 = vp->y + (int)sy;
        EV::SendButton(SDL_MOUSEBUTTONDOWN, X0, Y0, SDL_TOUCH_MOUSEID); EV::SendButton(SDL_MOUSEBUTTONUP, X0, Y0, SDL_TOUCH_MOUSEID);
        printf("      [gizmomodos] toque -> modo=%d (mover=0)\n", GizmoMode());
        if (GizmoMode() != GizmoModeMove) ok = false;
        SDL_Delay(510); // Dejar pasar el filtro de eventos de mouse sintetizados tras un toque.
        // (5) un click "torpe" con el mouse (como con el touchpad): el puntero se corre unos pixeles y queda apretado
        //     medio segundo. Sigue siendo un click: modo siguiente, sin mover nada ni dejar paso de undo
        rootViewport->Render();
        GizmoHandleInScreen(vp, GizmoCenter, sx, sy);
        X0 = vp->x + (int)sx; Y0 = vp->y + (int)sy;
        {
            const Vector3 posT = ActiveObj->pos; const void* undoT = UndoLast();
            const int corr = 6 * (GlobalScale > 0 ? GlobalScale : 1);
            EV::Move(X0, Y0); EV::SendButton(SDL_MOUSEBUTTONDOWN, X0, Y0, 0);
            EV::Move(X0 + corr / 2, Y0); EV::Move(X0 + corr, Y0);
            SDL_Delay(500);
            EV::SendButton(SDL_MOUSEBUTTONUP, X0 + corr, Y0, 0);
            const bool stillT = (ActiveObj->pos - posT).Length() < 1e-5f && UndoLast() == undoT;
            printf("      [gizmomodos] click torpe (%d px, 500 ms) -> modo=%d (rotar=1) sin cambios=%d\n", corr, GizmoMode(), stillT);
            if (GizmoMode() != GizmoModeRotate || !stillT) ok = false;
            GizmoSetMode(GizmoModeMove);
        }
        if (!ok) { err = "gizmomodes: el gizmo no se comporto como se esperaba"; return false; }
        return true;
#else
        err = "gizmomodes: sin mouse de PC"; return false;
#endif
    }
    // ---- altnavtest : navegacion con Alt inyectando eventos de mouse REALES (la misma puerta que SDL):
    //      Alt+arrastre orbita sin tocar la seleccion; Alt+Shift+arrastre desplaza; sin Alt el arrastre es la caja de
    //      seleccion (no navega); Alt+click quieto sigue pickeando ----
    if (cmd == "altnavtest") {
#ifndef W3D_SYMBIAN
        if (!rootViewport) { err = "altnavtest: sin layout"; return false; }
        rootViewport->Render();
        extern Viewport3D* Viewport3DActive;
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "altnavtest: sin viewport 3D"; return false; }
        struct EV {
            static void SendButton(Uint32 type, int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = 0;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y, int xr, int yr) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = 0; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; ev.motion.xrel = xr; ev.motion.yrel = yr; InputUserSDL3(ev); }
            static void Drag(int cx, int cy) {
                SendButton(SDL_MOUSEBUTTONDOWN, cx, cy);
                for (int i = 1; i <= 12; i++) Move(cx + i * 6, cy + i * 2, 6, 2);
                SendButton(SDL_MOUSEBUTTONUP, cx + 72, cy + 24);
            }
            static int Selected(Object* o) { if (!o) return 0; int n = o->select ? 1 : 0; for (size_t i = 0; i < o->Childrens.size(); i++) n += Selected(o->Childrens[i]); return n; }
            static float Turn(const Quaternion& a, const Quaternion& b) { float d = a.w*b.w + a.x*b.x + a.y*b.y + a.z*b.z; return d < 0 ? -d : d; }
        };
        const int cx = vp->x + vp->width / 2, cy = vp->y + vp->height / 2;
        EV::Move(cx, cy, 0, 0); SDL_Delay(1);
        bool ok = true; char b[200];
        // (1) Alt + arrastre: orbita, el pivote queda, la seleccion no cambia, no hay caja
        const int sel0 = EV::Selected(SceneCollection);
        Quaternion r0 = vp->viewRot; Vector3 p0 = vp->pivot;
        SDL_SetModState(KMOD_LALT); LAltPressed = true;
        EV::Drag(cx, cy);
        const bool orbited = EV::Turn(r0, vp->viewRot) < 0.9999f, pivStill = (vp->pivot - p0).Length() < 1e-4f;
        const bool selStill = EV::Selected(SceneCollection) == sel0;
        sprintf(b, "      [altnav] Alt+arrastre: orbito=%d pivote_quieto=%d seleccion_igual=%d caja=%d\n", orbited, pivStill, selStill, BoxSelectActive() ? 1 : 0);
        printf("%s", b); if (!orbited || !pivStill || !selStill || BoxSelectActive()) ok = false;
        // (2) Alt + Shift + arrastre: desplaza (el pivote se mueve) sin girar
        Quaternion r1 = vp->viewRot; Vector3 p1 = vp->pivot;
        SDL_SetModState((SDL_Keymod)(KMOD_LALT | KMOD_LSHIFT)); LShiftPressed = true;
        EV::Drag(cx, cy);
        const bool scrolled = (vp->pivot - p1).Length() > 1e-4f, noTurn = EV::Turn(r1, vp->viewRot) > 0.99999f;
        printf("      [altnav] Alt+Shift+arrastre: desplazo=%d sin_giro=%d\n", scrolled, noTurn);
        if (!scrolled || !noTurn) ok = false;
        // (3) sin Alt: el arrastre izquierdo NO navega (es la caja de seleccion)
        Quaternion r2 = vp->viewRot; Vector3 p2 = vp->pivot;
        SDL_SetModState(KMOD_NONE); LAltPressed = false; LShiftPressed = false;
        EV::Drag(cx, cy);
        const bool still = EV::Turn(r2, vp->viewRot) > 0.99999f && (vp->pivot - p2).Length() < 1e-4f;
        printf("      [altnav] arrastre sin Alt: la vista no se movio=%d\n", still);
        if (!still) ok = false;
        // (4) Alt + click QUIETO sobre el centro (el cubo): sigue pickeando
        DeselectAll(); ActiveObj = NULL;
        vp->pivot = Vector3(0, 0, 0); vp->RecalcOrbitPosition(); rootViewport->Render();
        SDL_SetModState(KMOD_LALT); LAltPressed = true;
        EV::SendButton(SDL_MOUSEBUTTONDOWN, cx, cy); EV::SendButton(SDL_MOUSEBUTTONUP, cx, cy);
        const int selClick = EV::Selected(SceneCollection);
        printf("      [altnav] Alt+click quieto: seleccionados=%d (activo %s)\n", selClick, ActiveObj ? ActiveObj->name.c_str() : "-");
        if (selClick < 1) ok = false;
        SDL_SetModState(KMOD_NONE); LAltPressed = false; LShiftPressed = false;
        if (!ok) { err = "altnavtest: la navegacion con Alt no se comporto como se esperaba"; return false; }
        return true;
#else
        err = "altnavtest: sin mouse de PC"; return false;
#endif
    }

    handled = false;
    return false;
}
