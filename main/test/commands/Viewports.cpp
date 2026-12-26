#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "script/W3dScript.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Eyedropper.h"
#include "w3dTexture.h"
#include "objects/Particles.h"
#include "WhiskUI/objects/Image2D.h"
#include "base/W3dConfig.h"
#include "objects/Mirror.h"
#include "objects/Camera.h"
#include "objects/Gamepad.h"
#include "ViewPorts/ExternalScreens.h"
#include "WhiskUI/render/UIOverlay.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "variables.h"
#include <cstdio>

bool ScriptViewportsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- vpstate [guardar|comparar]: la VISTA del viewport 3D activo (orbita: pivot,
    //      rotacion, distancia = zoom; e inspeccion de la vista de camara: camViewZoom /
    //      camViewPanX / camViewPanY). Sin argumento solo la imprime.
    //        vpestado guardar   -> se acuerda del estado actual
    //        vpestado comparar  -> ERROR si algo cambio desde el 'guardar'
    //      Es la prueba de la regresion que Se guarda, se
    //      juega (juego on + simplay N + juego off) y se compara: tiene que dar igual. ----
    // ---- green [n]: la tecla VERDE del N95 (tap): cicla el viewport activo n veces (LayoutCycleActiveViewport) ----
    // ---- propsrow g p | propsfila espera g p: elige la fila p del grupo g del panel de Propiedades (como las
    //      flechas; p = -1 la cabecera) / ERROR si la seleccion no es esa ----
    if (cmd == "green") {
        int n = 1; ss >> n;
        extern void LayoutCycleActiveViewport(int dir);
        for (int i = 0; i < n; i++) LayoutCycleActiveViewport(1);
        printf("      [verde] activo: tipo %d\n", viewPortActive ? viewPortActive->ViewportKind() : -1);
        return true;
    }
    if (cmd == "propsrow") {
        Properties* P = ScriptProps();
        if (!P) { err = "propsrow: no hay panel de Propiedades"; return false; }
        std::string q; ss >> q;
        if (q.empty()) {   // sin argumentos: los grupos (visible / abierto / filas)
            for (size_t i = 0; i < P->GroupProperties.size(); i++)
                printf("      [propsfila] grupo %d: %s %s %d filas\n", (int)i, P->GroupProperties[i]->visible ? "visible" : "hidden",
                       P->GroupProperties[i]->open ? "open" : "closed", (int)P->GroupProperties[i]->properties.size());
            return true;
        }
        const bool wait = (q == "wait");
        int g = wait ? -1 : atoi(q.c_str()), pf = -1;
        if (wait) ss >> g;
        ss >> pf;
        if (g < 0 || g >= (int)P->GroupProperties.size()) { err = "propsrow: grupo fuera de rango"; return false; }
        if (wait) {
            printf("      [propsfila] seleccion: grupo %d fila %d\n", P->selectIndex,
                   (P->selectIndex >= 0 && P->selectIndex < (int)P->GroupProperties.size()) ? P->GroupProperties[P->selectIndex]->selectIndex : -9);
            if (P->selectIndex != g || P->GroupProperties[g]->selectIndex != pf) { err = "propsrow espera: la seleccion es otra"; return false; }
            return true;
        }
        P->focusInTabs = false; P->selectIndex = g; P->GroupProperties[g]->selectIndex = pf;
        return true;
    }
    if (cmd == "vpstate") {
        std::string sub; ss >> sub;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "vpstate: no hay layout de viewports"; return false; }
        rootViewport->Render();   // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vpstate: no hay viewport 3D"; return false; }
        // 10 numeros: pivot(3) + viewRot(4) + orbitDistance + camViewZoom + pan(2) = 11
        static bool  hasSaved = false;
        static float g[11];
        float a[11];
        a[0] = vp->pivot.x;  a[1] = vp->pivot.y;  a[2] = vp->pivot.z;
        a[3] = vp->viewRot.w; a[4] = vp->viewRot.x; a[5] = vp->viewRot.y; a[6] = vp->viewRot.z;
        a[7] = vp->orbitDistance;
        a[8] = vp->camViewZoom; a[9] = vp->camViewPanX; a[10] = vp->camViewPanY;
        printf("      [vpestado] pivot=(%.4f, %.4f, %.4f) rot=(%.4f, %.4f, %.4f, %.4f) dist=%.4f "
               "camZoom=%.4f camPan=(%.4f, %.4f) vistaDeCamara=%s\n",
               a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10],
               vp->ViewFromCameraActive ? "si" : "no");
        // 'inspeccion z px py': planta el zoom/paneo de la VISTA DE CAMARA (lo que el
        // usuario se arma a mano con la rueda y el arrastre en vista de camara). Sin
        // esto no se puede probar la regresion: con los valores por defecto (1,0,0)
        // un reseteo pasa desapercibido.
        // 'flecha dx dy' / 'wheel d': el paneo de las FLECHAS (el keypad del N95) y la rueda, por la misma puerta
        if (sub == "arrow") { int fx = 0, fy = 0; ss >> fx >> fy; vp->PanArrow(fx, fy); return true; }
        // 'encuadrar': el "." (Frame Selected) sobre la seleccion
        if (sub == "focus") { vp->FocusObject(); return true; }
        // 'orbitar dx dy': el arrastre de orbitar (mouse / dedo / keypad del N95)
        if (sub == "orbit") { int fx = 0, fy = 0; ss >> fx >> fy; vp->OrbitArrow(fx, fy); return true; }
        // 'key izq|der [frame]': la flecha del TECLADO (PC / teclado Bluetooth) sobre el viewport 3D; con frame, ERROR
        // si no quedo en ese cuadro
        if (sub == "key") {
            std::string t; int esp = -999999; ss >> t >> esp;
            vp->event_key_down(t == "left" ? W3dK_LEFT : W3dK_RIGHT, false);
            printf("      [vpestado] tecla %s -> frame %d\n", t.c_str(), CurrentFrame);
            if (esp != -999999 && CurrentFrame != esp) { err = "vpstate tecla: el frame no es el esperado"; return false; }
            return true;
        }
        // 'ejes': ERROR si los ejes con los que se mueve / rota / escala (camRight/camUp/camForward) no son los de lo
        //  que se ve (mirando por la camara activa: los de la camara)
        if (sub == "axes") {
            vp->Render();
            const Quaternion r = (vp->ViewFromCameraActive && CameraActive) ? CameraActive->Rot() : vp->viewRot;
            const Vector3 er = r * Vector3(1, 0, 0), eu = r * Vector3(0, 1, 0);
            const float d = fabsf(er.x - camRight.x) + fabsf(er.y - camRight.y) + fabsf(er.z - camRight.z) +
                            fabsf(eu.x - camUp.x) + fabsf(eu.y - camUp.y) + fabsf(eu.z - camUp.z);
            printf("      [vpestado] ejes: derecha=(%.3f, %.3f, %.3f) arriba=(%.3f, %.3f, %.3f) %s\n", camRight.x, camRight.y,
                   camRight.z, camUp.x, camUp.y, camUp.z, d < 1e-3f ? "(los de la vista)" : "(NO son los de la vista)");
            if (d >= 1e-3f) { err = "vpstate ejes: no son los de la vista"; return false; }
            return true;
        }
        // 'vista si|no': ERROR si no se esta (o si se esta) mirando por la camara activa
        if (sub == "view") {
            std::string q; ss >> q;
            if ((q == "si") != vp->ViewFromCameraActive) {
                err = std::string("vpstate vista: ") + (vp->ViewFromCameraActive ? "mira por la camara" : "no mira por la camara");
                return false;
            }
            return true;
        }
        // 'candado [si|no]': un click en el CANDADO de la vista de camara; con si/no, ERROR si no quedo asi
        if (sub == "lock") {
            std::string esp, placement; ss >> esp >> placement;
            if (!vp->LockCameraVisible()) { err = "vpstate candado: no se ve"; return false; }
            int rx, ry, side;
            const bool outside = vp->LockCameraRect(rx, ry, side);
            if ((!outside && placement == "outside") || (outside && placement == "toolbar")) {
                err = "vpstate candado: ubicación distinta de la esperada";
                return false;
            }
            int mx, my;
            if (outside) {
                mx = vp->x + rx + side / 2; my = vp->y + ry + side / 2;
                const float cx = (0.5f + vp->camViewPanX * 0.5f) * vp->width;
                const float cy = (0.5f - vp->camViewPanY * 0.5f) * vp->height;
                const float hw = vp->camFrameNX * vp->camViewZoom * vp->width * 0.5f;
                const float hh = vp->camFrameNY * vp->camViewZoom * vp->height * 0.5f;
                if (rx < cx + hw && rx + side > cx - hw && ry < cy + hh && ry + side > cy - hh) {
                    err = "vpstate candado: el botón invade el encuadre";
                    return false;
                }
            } else {
                vp->ToolbarUpdate();
                Button* lock = BarRoleBtn(vp->ToolButtons, TBR_CameraLock);
                if (!lock || !lock->visible || !vp->ToolbarVisible()) { err = "vpstate candado: no se ve en la barra"; return false; }
                mx = lock->sx + lock->width / 2; my = lock->sy + lock->height / 2;
            }
            if (!LayoutClickUI(mx, my)) { err = "vpstate candado: no recibió el clic"; return false; }
            printf("      [vpestado] candado %s\n", vp->CameraToView ? "closed" : "open");
            if ((esp == "si" && !vp->CameraToView) || (esp == "no" && vp->CameraToView)) { err = "vpstate candado: quedo al reves"; return false; }
            return true;
        }
        // 'camara': imprime la pose de la camara activa; 'camara guardar' / 'camara igual|movida': ERROR si no
        if (sub == "camera") {
            std::string q; ss >> q;
            static Vector3 gp; static Quaternion gr;
            if (!CameraActive) { err = "vpstate camara: sin camara activa"; return false; }
            const Vector3 cp = CameraActive->pos; const Quaternion cr = CameraActive->Rot();
            printf("      [vpestado] camara pos=(%.3f, %.3f, %.3f) rot=(%.4f, %.4f, %.4f, %.4f)\n", cp.x, cp.y, cp.z, cr.w, cr.x, cr.y, cr.z);
            if (q == "save") { gp = cp; gr = cr; return true; }
            if (q == "panned" || q == "turned") {
                float threshold = 0.05f; ss >> threshold;
                const float distance = (cp - gp).Length();
                const Vector3 forward(0, 0, -1);
                const float aim = (cr * forward - gr * forward).Length();
                const float rotation = fabsf(cr.w - gr.w) + fabsf(cr.x - gr.x) + fabsf(cr.y - gr.y) + fabsf(cr.z - gr.z);
                if (q == "panned" && (distance < threshold || rotation > 1e-4f)) {
                    err = "vpstate camara: el paneo no desplazó la cámara sin girarla";
                    return false;
                }
                if (q == "turned" && (aim < threshold || distance > 1e-4f)) {
                    err = "vpstate camara: la cámara no cambió su dirección desde su origen";
                    return false;
                }
                return true;
            }
            const float d = fabsf(cp.x - gp.x) + fabsf(cp.y - gp.y) + fabsf(cp.z - gp.z) +
                            fabsf(cr.w - gr.w) + fabsf(cr.x - gr.x) + fabsf(cr.y - gr.y) + fabsf(cr.z - gr.z);
            if (q == "equal" && d > 1e-4f) { err = "vpstate camara: se movio"; return false; }
            if (q == "moved" && d <= 1e-4f) { err = "vpstate camara: no se movio"; return false; }
            return true;
        }
        if (sub == "wheel") { float d = 0.0f; ss >> d; vp->Zoom(d); return true; }
        // 'espera z px py': ERROR si el zoom/paneo de inspeccion no es ese ('!0' en vez de un numero: distinto de 0)
        if (sub == "wait") {
            std::string t[3]; ss >> t[0] >> t[1] >> t[2];
            bool bad = false;
            for (int k = 0; k < 3; k++) {
                if (t[k] == "!0") bad = bad || fabsf(a[8 + k] - (k == 0 ? 1.0f : 0.0f)) < 1e-3f;
                else bad = bad || fabsf(a[8 + k] - (float)atof(t[k].c_str())) > 1e-3f;
            }
            const float z = (float)atof(t[0].c_str()), px = (float)atof(t[1].c_str()), py = (float)atof(t[2].c_str());
            if (bad) {
                char b[160]; sprintf(b, "vpstate espera: camZoom=%.4f camPan=(%.4f, %.4f), se esperaba %.4f (%.4f, %.4f)",
                                     a[8], a[9], a[10], z, px, py);
                err = b; return false;
            }
            return true;
        }
        // 'marco nx ny': las medias-extensiones del marco de la camara (1 1 = llena el viewport)
        if (sub == "frame") {
            float nx = 1.0f, ny = 1.0f; ss >> nx >> ny;
            vp->Render();
            printf("      [vpestado] marco %s NX=%.4f NY=%.4f\n", vp->camFrameOn ? "si" : "no", vp->camFrameNX, vp->camFrameNY);
            if (!vp->camFrameOn || fabsf(vp->camFrameNX - nx) > 0.01f || fabsf(vp->camFrameNY - ny) > 0.01f) {
                char b[128]; sprintf(b, "vpstate marco: NX=%.4f NY=%.4f, se esperaba %.4f %.4f", vp->camFrameNX, vp->camFrameNY, nx, ny);
                err = b; return false;
            }
            return true;
        }
        if (sub == "inspeccion") {
            float z = 1.0f, px = 0.0f, py = 0.0f; ss >> z >> px >> py;
            vp->camViewZoom = z; vp->camViewPanX = px; vp->camViewPanY = py;
            printf("      [vpestado] inspeccion camZoom=%.4f camPan=(%.4f, %.4f)\n", z, px, py);
            return true;
        }
        if (sub == "save") { for (int i = 0; i < 11; i++) g[i] = a[i]; hasSaved = true; return true; }
        if (sub == "compare") {
            if (!hasSaved) { err = "vpstate comparar: no se llamo antes a 'vpestado guardar'"; return false; }
            static const char* NOM[11] = { "pivot.x","pivot.y","pivot.z","rot.w","rot.x","rot.y","rot.z",
                                           "orbitDistance","camViewZoom","camViewPanX","camViewPanY" };
            for (int i = 0; i < 11; i++) {
                // IDENTICOS: la vista del usuario no se toca, no se "aproxima"
                if (a[i] != g[i]) {
                    char b[180];
                    snprintf(b, sizeof(b), "vpstate: la vista del viewport CAMBIO: %s era %.6f y quedo %.6f",
                             NOM[i], g[i], a[i]);
                    err = b; return false;
                }
            }
            printf("      [vpestado] identico al guardado (la vista del usuario no se toco)\n");
            return true;
        }
        if (!sub.empty()) { err = "vpstate: uso: vpstate [guardar|comparar]"; return false; }
        return true;
    }
    // ---- vppx <dx> <dy> <es|noes> <r> <g> <b> [tol] : el PIXEL del viewport 3D activo
    //      en coords LOCALES (dx desde la izquierda, dy desde ARRIBA; NEGATIVOS = desde
    //      el borde opuesto, p.ej. dy -15 = 15 px sobre el borde de abajo), tras un
    //      render real del frame entero. Es la sonda del CHROME del viewport (barra,
    //      botones): escenapx/espejopx proyectan puntos de MUNDO y no ven la UI 2D. ----
    if (cmd == "vppx") {
        int dx = 0, dy = 0; std::string mode; int er = 0, eg = 0, eb = 0, tol = 10;
        ss >> dx >> dy >> mode >> er >> eg >> eb; ss >> tol;
        extern Viewport3D* Viewport3DActive;
        extern int W3dScreenHeight;
        if (!rootViewport) { err = "vppx: no hay layout de viewports"; return false; }
        if (mode != "es" && mode != "noes") {
            err = "vppx: uso: vppx <dx> <dy> es|noes <r> <g> <b> [tol]"; return false;
        }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vppx: no hay viewport 3D"; return false; }
        vp->Render();
        w3dEngine::Finish();
        if (dx < 0) dx += vp->width;    // negativo = desde el borde derecho
        if (dy < 0) dy += vp->height;   // negativo = desde el borde de abajo
        if (dx < 0 || dy < 0 || dx >= vp->width || dy >= vp->height) { err = "vppx: el punto cae fuera del viewport"; return false; }
        const int vpGLY = W3dScreenHeight - vp->y - vp->height;
        unsigned char pix[4] = { 0, 0, 0, 0 };
        w3dEngine::ReadPixelsRGBA(vp->x + dx, vpGLY + (vp->height - 1 - dy), 1, 1, pix);
        printf("      [vppx] local(%d, %d) = %d,%d,%d,%d [viewport %dx%d]\n",
               dx, dy, pix[0], pix[1], pix[2], pix[3], vp->width, vp->height);
        const bool coincide = (pix[0] >= er - tol && pix[0] <= er + tol &&
                               pix[1] >= eg - tol && pix[1] <= eg + tol &&
                               pix[2] >= eb - tol && pix[2] <= eb + tol);
        if (mode == "es" && !coincide) {
            char b[160]; snprintf(b, sizeof(b), "vppx: pixel %d,%d,%d NO es (%d, %d, %d +-%d)",
                                  pix[0], pix[1], pix[2], er, eg, eb, tol);
            err = b; return false;
        }
        if (mode == "noes" && coincide) {
            char b[160]; snprintf(b, sizeof(b), "vppx: pixel %d,%d,%d ES (%d, %d, %d +-%d) y no debia",
                                  pix[0], pix[1], pix[2], er, eg, eb, tol);
            err = b; return false;
        }
        printf("      [vppx] assert OK\n");
        return true;
    }
    // ---- pad <sub> ...: el MANDO del juego, por script (no hay joystick en el CI).
    //        pad dpad <arriba|abajo|izquierda|derecha> <on|off> la CRUCETA del control
    //        pad boton <a|b|x|y> <on|off> un boton
    //        pad stick <x> <y> el analogico izquierdo
    //        pad flecha <arriba|abajo|izquierda|derecha> <on|off> una flecha del TECLADO
    //        pad ejes [x y [tol]] lee (y aserta) lo que ve el
    //                                                             script en stick("izq")
    //        pad soltar suelta todo
    //      Los inputs se aplican en el tick, asi que entre setear y leer va un `simplay 1`.
    //      ----
    if (cmd == "pad") {
        std::string sub; ss >> sub;
        extern void SimKeySDL(int, bool);
        struct L { static int DirButton(const std::string& d) {
            if (d == "up")    return SDL_CONTROLLER_BUTTON_DPAD_UP;
            if (d == "down")     return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
            if (d == "left") return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
            if (d == "right")   return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
            return -1; }
          static int DirKey(const std::string& d) {
            if (d == "up")    return SDLK_UP;
            if (d == "down")     return SDLK_DOWN;
            if (d == "left") return SDLK_LEFT;
            if (d == "right")   return SDLK_RIGHT;
            return 0; } };
        if (sub == "dpad") {
            std::string dir, on; ss >> dir >> on;
            int b = L::DirButton(dir);
            if (b < 0) { err = "pad dpad: direccion desconocida '" + dir + "'"; return false; }
            buttonState[b] = (on != "off");
            printf("      [pad] dpad %s=%s\n", dir.c_str(), buttonState[b] ? "on" : "off");
            return true;
        }
        if (sub == "button") {
            std::string name, on; ss >> name >> on;
            int b = -1;
            if      (name == "a") b = SDL_CONTROLLER_BUTTON_A;
            else if (name == "b") b = SDL_CONTROLLER_BUTTON_B;
            else if (name == "x") b = SDL_CONTROLLER_BUTTON_X;
            else if (name == "y") b = SDL_CONTROLLER_BUTTON_Y;
            else if (name == "l1") b = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
            else if (name == "r1") b = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
            else { err = "pad boton: boton desconocido '" + name + "'"; return false; }
            buttonState[b] = (on != "off");
            printf("      [pad] boton %s=%s\n", name.c_str(), buttonState[b] ? "on" : "off");
            return true;
        }
        if (sub == "stick") {
            float x = 0, y = 0; ss >> x >> y;
            axisState[SDL_CONTROLLER_AXIS_LEFTX] = x;
            axisState[SDL_CONTROLLER_AXIS_LEFTY] = y;
            printf("      [pad] stick izq=(%.3f, %.3f)\n", x, y);
            return true;
        }
        if (sub == "arrow") {
            std::string dir, on; ss >> dir >> on;
            int k = L::DirKey(dir);
            if (!k) { err = "pad flecha: direccion desconocida '" + dir + "'"; return false; }
            SimKeySDL(k, on != "off");
            printf("      [pad] flecha %s=%s\n", dir.c_str(), (on != "off") ? "on" : "off");
            return true;
        }
        if (sub == "release") {
            for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) buttonState[i] = false;
            for (int i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++)   axisState[i] = 0.0f;
            SimKeySDL(SDLK_UP, false);   SimKeySDL(SDLK_DOWN, false);
            SimKeySDL(SDLK_LEFT, false); SimKeySDL(SDLK_RIGHT, false);
            printf("      [pad] todo suelto\n");
            return true;
        }
        if (sub == "axes") {
            float x = 0, y = 0; W3dScriptStickRead(0, &x, &y);
            printf("      [pad] el script ve stick(\"izq\") = (%.4f, %.4f)  arriba=%d abajo=%d izq=%d der=%d\n",
                   x, y, W3dScriptButtonPadRead("up") ? 1 : 0, W3dScriptButtonPadRead("down") ? 1 : 0,
                   W3dScriptButtonPadRead("left") ? 1 : 0, W3dScriptButtonPadRead("right") ? 1 : 0);
            float ex, ey, tol = 0.001f;
            if (ss >> ex >> ey) {
                ss >> tol;
                float dx = x - ex, dy = y - ey;
                if (dx < 0) dx = -dx; if (dy < 0) dy = -dy;
                if (dx > tol || dy > tol) {
                    char b[180];
                    snprintf(b, sizeof(b), "pad ejes: el script ve (%.4f, %.4f) y se esperaba (%.4f, %.4f)", x, y, ex, ey);
                    err = b; return false;
                }
            }
            return true;
        }
        err = "pad: uso: pad dpad|boton|stick|flecha|ejes|soltar ...";
        return false;
    }
    // ---- vastate <malla> [playFrame [tol]]: el REPRODUCTOR de vertex animation de
    //      una malla (playFrame = la cabeza lectora en cuadros, clip actual, clip
    //      pedido por animate) + el primer vertice de la malla, que es LA POSE que
    //      se ve. Con playFrame ASERTA (tol default 0.01).
    //      Es la prueba del -> al hacer scrub el playFrame (y la pose) tienen que
    //      volver a los del frame al que se viajo. ----
    if (cmd == "vastate") {
        std::string name; ss >> name;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "vastate: no hay una malla '" + name + "'"; return false; }
        Mesh* m = (Mesh*)o;
        VertexAnimationActive* va = FindTargetAnim(m);
        if (!va) { err = "vastate: la malla '" + name + "' no tiene vertex animation activa"; return false; }
        float v0x = (m->vertex && m->vertexSize > 0) ? m->vertex[0] : 0.0f;
        float v0y = (m->vertex && m->vertexSize > 1) ? m->vertex[1] : 0.0f;
        float v0z = (m->vertex && m->vertexSize > 2) ? m->vertex[2] : 0.0f;
        printf("      [vaestado] '%s' playFrame=%.4f anim=%d proxima=%d anims=%d  v[0]=(%.4f, %.4f, %.4f)\n",
               name.c_str(), va->playFrame, va->currentAnim, va->nextAnim,
               (int)m->animations.size(), v0x, v0y, v0z);
        float expected = -1.0f, tol = 0.01f;
        if (ss >> expected) {
            ss >> tol;
            float d = va->playFrame - expected; if (d < 0) d = -d;
            if (d > tol) {
                char b[170];
                snprintf(b, sizeof(b), "vastate: '%s' esta en el frame %.4f y se esperaba %.4f (tol %.4f)",
                         name.c_str(), va->playFrame, expected, tol);
                err = b; return false;
            }
        }
        return true;
    }
    // ---- partinfo [objeto [liveMin [liveMax]]] : los emisores del objeto Particulas de la
    //      escena: config completa + cuantas particulas VIVAS tiene cada uno. Con nombre lista
    //      solo ese (error si no existe o no es Particulas). liveMin/liveMax son ASSERTS
    //      opcionales sobre las vivas de ese emisor (fallan el script si no se cumplen):
    //      es lo que usa prueba_particulas.w3s para verificar la emision y el emit() de lua. ----
    if (cmd == "partinfo") {
        std::string name; ss >> name;
        long liveMin = -1, liveMax = -1; ss >> liveMin >> liveMax;
        Particles* picked = NULL;
        if (!name.empty()) {
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
            if (!o || o->getType() != ObjectType::particles) {
                err = "partinfo: no hay un objeto Particulas '" + name + "'"; return false;
            }
            picked = (Particles*)o;
        }
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        int np = 0;
        while (!st.empty()) { Object* o = st.back(); st.pop_back();
            if (o->getType() == ObjectType::particles && (!picked || o == picked)) {
                Particles* pt = (Particles*)o; np++;
                printf("      [particulas] '%s' textura=\"%s\" cantidad=%g vida=%g tam=%g vel=%g "
                       "dispersion=%g gravedad=%g mezcla=%d color=\"%s\" desvanecer=%s activo=%s "
                       "filtrado=%s variacion=%g turbulencia=%g rotacion=%s velRotacion=%g\n",
                       pt->name.c_str(), pt->texture.c_str(), pt->count, pt->life, pt->size,
                       pt->vel, pt->dispersion, pt->gravity, pt->mix,
                       pt->TextColor().c_str(), pt->fade ? "true" : "false",
                       pt->active ? "true" : "false", pt->filtered ? "true" : "false",
                       pt->variation, pt->turbulence,
                       pt->rotation ? "true" : "false", pt->velRotation);
                printf("      [particulas] '%s' vivas=%d (tope=%d)\n",
                       pt->name.c_str(), (int)pt->sys.parts.size(), pt->sys.maxParts);
            }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        if (picked && liveMin >= 0) {
            int live = (int)picked->sys.parts.size();
            if (live < liveMin || (liveMax >= 0 && live > liveMax)) {
                char buf[160];
                snprintf(buf, sizeof(buf), "partinfo: '%s' tiene %d vivas (esperaba %ld..%s)",
                         picked->name.c_str(), live, liveMin,
                         liveMax >= 0 ? std::to_string(liveMax).c_str() : "inf");
                err = buf; return false;
            }
            printf("      [partinfo] '%s' vivas dentro de lo esperado OK\n", picked->name.c_str());
        }
        if (!picked) printf("      [partinfo] %d emisor(es)\n", np);
        return true;
    }
    // ---- partpos <emisor> <índice> [x y z [tolerancia]] : posición de mundo de una partícula viva.
    if (cmd == "partpos") {
        std::string name;
        int index = -1;
        ss >> name >> index;
        Object* object = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!object || object->getType() != ObjectType::particles) {
            err = "partpos: no se encontró el emisor '" + name + "'";
            return false;
        }
        const std::vector<w3dEngine::Particle>& parts = static_cast<Particles*>(object)->sys.parts;
        if (index < 0 || (size_t)index >= parts.size()) { err = "partpos: falta la partícula"; return false; }
        const w3dEngine::Particle& p = parts[index];
        printf("      [partpos] '%s' %d = (%.6f, %.6f, %.6f)\n", name.c_str(), index, p.x, p.y, p.z);
        Vector3 expected;
        if (ss >> expected.x >> expected.y >> expected.z) {
            float tolerance = 0.001f;
            if (!(ss >> tolerance)) tolerance = 0.001f;
            if ((Vector3(p.x, p.y, p.z) - expected).Length() > tolerance) {
                err = "partpos: la posición de mundo es distinta de la esperada";
                return false;
            }
        }
        return true;
    }
    // ---- vporbit <x> <y> <z> [dist] : apunta la ORBITA del viewport 3D a ese punto
    //      (pivot + distancia). Para las pruebas de pixeles (partpx) en proyectos cuyo
    //      layout guardado mira a otro lado. ----
    if (cmd == "vporbit") {
        float x = 0, y = 0, z = 0, dist = -1; ss >> x >> y >> z >> dist;
        // ANGULOS opcionales (grados, mismo idioma que el ctor del viewport:
        // Quaternion::FromEulerYXZ(pitch, yaw, 0)). Sin ellos queda el angulo que
        // tenga el viewport. Con ellos la vista es REPRODUCIBLE: una prueba de
        // pixeles no puede depender del layout guardado del usuario.
        float pitch = 0, yaw = 0; bool hasAng = false;
        if (ss >> pitch) { ss >> yaw; hasAng = true; }
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "vporbit: no hay layout de viewports"; return false; }
        rootViewport->Render();   // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vporbit: no hay viewport 3D"; return false; }
        vp->ViewFromCameraActive = false;   // orbita libre (no mirar por la camara del juego)
        vp->pivot = Vector3(x, y, z);
        if (dist > 0.0f) vp->orbitDistance = dist;
        if (hasAng) vp->viewRot = Quaternion::FromEulerYXZ(pitch, yaw, 0.0f);
        vp->RecalcOrbitPosition();
        printf("      [vporbita] pivot=(%g, %g, %g) dist=%g%s\n", x, y, z, vp->orbitDistance,
               hasAng ? " (angulos fijados)" : "");
        return true;
    }
    // ---- partpx <emisor> <u> <v> [r g b [tol] | fondo [tol] | fondomas r g b [tol]] :
    //      renderiza el viewport 3D real y LEE con glReadPixels el pixel donde la PRIMERA
    //      particula viva del emisor dibujo su uv (u,v) (0..1 dentro del quad; 0.25/0.75 =
    //      centros de cuadrantes). Proyecta con la MISMA vista bindeada del render
    //      (g_renderCam*), o sea que el punto leido es exactamente ese texel del billboard.
    //      Asserts opcionales (tol default 10): r g b espera ese color; "fondo" espera EL
    //      FONDO (medido afuera del quad: el cuadrante transparente deja ver el fondo);
    //      "fondomas r g b" espera fondo + (r,g,b) saturado (mezcla ADITIVA). ----
    if (cmd == "partpx") {
        std::string name; float u = 0.5f, v = 0.5f;
        ss >> name >> u >> v;
        std::string mode; ss >> mode;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::particles) { err = "partpx: no hay un objeto Particulas '" + name + "'"; return false; }
        Particles* pt = (Particles*)o;
        if (pt->sys.parts.empty()) { err = "partpx: '" + name + "' no tiene particulas vivas"; return false; }
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        extern int W3dScreenHeight;
        if (!rootViewport) { err = "partpx: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();               // puebla Viewport3DActive + carga texturas
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "partpx: no hay viewport 3D"; return false; }
        vp->Render();                         // el render REAL (con el pase de particulas)
        gfx::Finish();
        // el punto del billboard en MUNDO: centro +- (right,up) girados por p.rot (el
        // mismo quad que DrawBillboard) con la uv pedida
        const w3dEngine::Particle& p = pt->sys.parts[0];
        float lt = 1.0f - p.life / p.lifeMax;
        float s = p.size + (p.sizeEnd - p.size) * lt;
        float c = cosf(p.rot), sn = sinf(p.rot);
        Vector3 ex = g_renderCamRight * c + g_renderCamUp * sn;
        Vector3 ey = g_renderCamUp * c + g_renderCamRight * (-sn);
        Vector3 base(p.x + pt->sys.offsetX, p.y + pt->sys.offsetY, p.z + pt->sys.offsetZ);
        CameraBase cam;
        cam.pos = g_renderCamPos; cam.rot = g_renderCamRot; cam.fov = g_renderCamFov;
        cam.nearZ = g_renderCamNear; cam.farZ = g_renderCamFar;
        float aspect = (g_renderCamAspect > 1e-4f) ? g_renderCamAspect : 1.0f;
        Matrix4 M = cam.ProjectionMatrix(aspect) * cam.ViewMatrix();
        const int vpGLY = W3dScreenHeight - vp->y - vp->height;   // arbol arriba-izq -> GL
        // proyecta el punto (u,v) del quad al framebuffer; false = fuera de vista
        struct Local {
            static bool Pixel(const Matrix4& M, const Vector3& P, Viewport3D* vp, int vpGLY,
                              int* fx, int* fy) {
                const float* m = M.m;   // column-major (como screenOf)
                float cx = m[0]*P.x + m[4]*P.y + m[8]*P.z  + m[12];
                float cy = m[1]*P.x + m[5]*P.y + m[9]*P.z  + m[13];
                float cw = m[3]*P.x + m[7]*P.y + m[11]*P.z + m[15];
                if (cw < 1e-4f) return false;
                float nx = cx / cw, ny = cy / cw;
                int px = vp->x + (int)((nx * 0.5f + 0.5f) * (float)vp->width);
                int py = vpGLY + (int)((ny * 0.5f + 0.5f) * (float)vp->height);
                if (px < vp->x || px >= vp->x + vp->width) return false;
                if (py < vpGLY || py >= vpGLY + vp->height) return false;
                *fx = px; *fy = py; return true;
            }
        };
        // v = 0 es la fila de ARRIBA del PNG y va ARRIBA del quad (ey +): el quad muestra la textura derecha
        // (antes el vertice de abajo tomaba v 0 y todas las particulas salian cabeza abajo)
        Vector3 P = base + ex * ((2.0f*u - 1.0f) * s) + ey * ((1.0f - 2.0f*v) * s);
        int fx = 0, fy = 0;
        if (!Local::Pixel(M, P, vp, vpGLY, &fx, &fy)) { err = "partpx: el punto queda fuera de la vista"; return false; }
        unsigned char pix[4] = { 0, 0, 0, 0 };
        gfx::ReadPixelsRGBA(fx, fy, 1, 1, pix);
        printf("      [partpx] '%s' uv=(%.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d,%d\n",
               name.c_str(), u, v, fx, fy, pix[0], pix[1], pix[2], pix[3]);
        if (mode.empty()) return true;
        // el FONDO medido: EL MISMO pixel (fx, fy) pero re-dibujando el frame con
        // TODOS los emisores ocultos -> es exactamente lo que hay DETRAS de ese
        // texel. Antes se sondeaba un punto "bien afuera del quad" en el plano del
        // billboard, pero con los billboards ya DERECHOS por default (feature
        // getRotation/velRotation) ese sondeo fijo caia sobre el quad del emisor
        // vecino de la escena (antes lo salvaba el rot azaroso, que lo desviaba).
        unsigned char fon[4] = { 0, 0, 0, 0 };
        {
            std::vector<Object*> hidden;
            std::vector<Object*> st2; if (SceneCollection) st2.push_back(SceneCollection);
            while (!st2.empty()) { Object* o2 = st2.back(); st2.pop_back();
                if (o2->getType() == ObjectType::particles && o2->visible) { o2->visible = false; hidden.push_back(o2); }
                for (size_t i2 = 0; i2 < o2->Childrens.size(); i2++) st2.push_back(o2->Childrens[i2]); }
            vp->Render();
            gfx::Finish();
            gfx::ReadPixelsRGBA(fx, fy, 1, 1, fon);
            for (size_t i2 = 0; i2 < hidden.size(); i2++) hidden[i2]->visible = true;
            vp->Render();   // dejar el frame como estaba (con las particulas)
            gfx::Finish();
        }
        float esp[3]; float tol = 10.0f;
        if (mode == "background") {
            esp[0] = fon[0]; esp[1] = fon[1]; esp[2] = fon[2];
            ss >> tol;
        } else if (mode == "backgroundplus") {
            float r = 0, g = 0, b = 0; ss >> r >> g >> b; ss >> tol;
            esp[0] = fon[0] + r; esp[1] = fon[1] + g; esp[2] = fon[2] + b;
            for (int i = 0; i < 3; i++) if (esp[i] > 255.0f) esp[i] = 255.0f;
        } else {
            esp[0] = (float)atof(mode.c_str());
            float g = 0, b = 0; ss >> g >> b; esp[1] = g; esp[2] = b;
            ss >> tol;
        }
        for (int i = 0; i < 3; i++) {
            float d = (float)pix[i] - esp[i]; if (d < 0) d = -d;
            if (d > tol) {
                char buf[160];
                snprintf(buf, sizeof(buf), "partpx: canal %c = %d (esperaba %.0f +-%.0f)",
                         "rgb"[i], pix[i], esp[i], tol);
                err = buf; return false;
            }
        }
        printf("      [partpx] color esperado OK (%.0f, %.0f, %.0f +-%.0f)\n", esp[0], esp[1], esp[2], tol);
        return true;
    }
    // ---- vpview <solid|material|rendered|wire|zbuffer|normal> : modo de dibujo del
    //      viewport 3D. Las pruebas de PIXELES lo necesitan: el layout guardado del
    //      usuario puede venir en "Solid" (todo gris plano) y ahi no se puede medir
    //      ningun color. 'material' = MaterialPreview (colores del material/vertice).
    //      `vpvista wire [visible|todo]` ademas fija el filtro del alambre: "visible"
    //      (default del motor) = solo las aristas de la lista activa del Culling por
    //      triangulo; "todo" = el wireframe clasico (todas las aristas). Es el mismo
    //      toggle del menu Render ("Wireframe: Only Visible"). ----
    if (cmd == "vpview") {
        std::string mode; ss >> mode;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "vpview: no hay layout de viewports"; return false; }
        rootViewport->Render();   // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vpview: no hay viewport 3D"; return false; }
        if      (mode == "solid")    vp->view = RenderType::Solid;
        else if (mode == "material") vp->view = RenderType::MaterialPreview;
        else if (mode == "rendered") vp->view = RenderType::Rendered;
        else if (mode == "wire")     vp->view = RenderType::Wireframe;
        else if (mode == "zbuffer")  vp->view = RenderType::ZBuffer;
        else if (mode == "normal")   vp->view = RenderType::NormalView;
        else if (mode == "vectors") vp->view = RenderType::Vectors;   // la vista "Motion vectors"
        else { err = "vpview: modo desconocido '" + mode + "'"; return false; }
        if (mode == "wire") {
            std::string filter; ss >> filter;
            if (filter == "visible")   w3dRenderWireframeOnlyVisible = true;
            else if (filter == "all") w3dRenderWireframeOnlyVisible = false;
            else if (!filter.empty()) { err = "vpview wire: filtro desconocido '" + filter + "' (visible|todo)"; return false; }
            printf("      [vpvista] wire (filtro %s)\n", w3dRenderWireframeOnlyVisible ? "visible" : "all");
            return true;
        }
        printf("      [vpvista] %s\n", mode.c_str());
        return true;
    }
    // ---- mirrorpx <espejo> <sub> ... : evidencia por PIXELES del reflejo (objeto Mirror).
    //      Renderiza el viewport 3D REAL (misma vista bindeada que partpx) y lee con
    //      glReadPixels el pixel donde cae un punto de mundo. Subcomandos:
    //        info                      -> target, ejes, plano Y, rect de limites, y si el
    //                                     target esta adentro (lo que decide si hay reflejo)
    //        reflejo <x> <y> <z> [ass] -> (x,y,z) es un punto de MUNDO del target; se lo pasa
    //                                     por Mirror::MatrixMirror (la MISMA del render) y se
    //                                     lee el pixel del REFLEJO de ese punto
    //        hundimiento <u>           -> fija sinkMax (0 = espejo exacto): el A/B\n    //                                     del reflejo del que salta\n    //        mundo   <x> <y> <z> [ass] -> proyecta (x,y,z) tal cual (sondear la orilla, el
    //                                     fondo del estanque, la geometria de adelante...)
    //      Asserts [ass]:  es <r> <g> <b> [tol]        el pixel tiene ESE color
    //                      noes <r> <g> <b> [tol]      el pixel NO tiene ese color
    //                      comoen <x> <y> <z> [tol]    igual al pixel de OTRO punto de mundo
    //                      distintode <x> <y> <z> [tol] distinto al pixel de otro punto ----
    if (cmd == "mirrorpx") {
        std::string name, sub; ss >> name >> sub;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mirror) { err = "mirrorpx: no hay un objeto Mirror '" + name + "'"; return false; }
        Mirror* mi = (Mirror*)o;
        if (sub == "info") {
            Matrix4 R; mi->MatrixMirror(R);
            printf("      [espejopx] '%s' target='%s'%s ejes=%c%c%c planoY=%.4f sinProfundidad=%s\n",
                   name.c_str(), mi->targetName.c_str(), mi->target ? "" : " (SIN RESOLVER)",
                   mi->mirrorX?'X':'-', mi->mirrorY?'Y':'-', mi->mirrorZ?'Z':'-',
                   mi->PlaneY(), mi->noDepth ? "true" : "false");
            printf("      [espejopx] recorte=%s planos=%d estencil=%d bits%s%s\n",
                   mi->Crops() ? "si" : "no", w3dEngine::PlanesClipMax(),
                   w3dEngine::StencilBits(),
                   w3dEngine::StencilBits() > 0
                       ? " (recorte = la SILUETA del agua en pantalla + 1 plano bajo la superficie)"
                       : " (SIN mascara: fallback por planos de mundo)",
                   mi->sinkMax > 0.0f ? " hundimientoMaximo=DEPRECADO(sin efecto)" : "");
            for (int k = 0; k < mi->LiveTargets(); k++) {
                Object* tg = mi->LiveTarget(k);
                Vector3 c = tg->PointFocus(); float r = tg->FocusRadius();
                // LA MISMA PUERTA QUE EL RENDER: TargetReflects (visible y no
                // enteramente hundido; el rectangulo NO descarta targets -- que
                // pixeles se ven lo decide la silueta del agua en pantalla).
                printf("      [espejopx] target[%d] '%s' visible=%s foco=(%.2f, %.2f, %.2f) radio=%.2f"
                       " -> %s\n",
                       k, tg->name.c_str(), tg->visible ? "si" : "no", c.x, c.y, c.z, r,
                       mi->TargetReflects(tg) ? "se dibuja" : "DESCARTADO por el gate");
            }
            if (mi->usesLimits)
                printf("      [espejopx] rect u=[%.2f, %.2f] v=[%.2f, %.2f] (u/v = los ejes del PLANO del espejo)\n",
                       mi->limU0, mi->limU1, mi->limV0, mi->limV1);
            else
                printf("      [espejopx] SIN limites (el reflejo se dibuja en todo el nivel)\n");
            return true;
        }
        // ---- mirrorpx <espejo> recorte <0|1> : fuerza/apaga el recorte del reflejo
        //      (mascara + planos) sin tocar el archivo. Sirve para AISLAR: si el
        //      reflejo aparece con recorte 0 y no con recorte 1, el problema es el
        //      recorte y no el pase de dibujo. ----
        if (sub == "clip") {
            int v = 1; ss >> v;
            mi->clipDeclared = true; mi->clip = (v != 0);
            printf("      [espejopx] '%s' recorte=%s (forzado)\n", name.c_str(), mi->clip ? "si" : "no");
            return true;
        }
        // ---- mirrorpx <espejo> hundimiento <u> : DEPRECADO. Se acepta para que
        //      los .w3s viejos no revienten, pero NO tiene ningun efecto: la
        //      reflexion es geometrica pura (el que salta hunde su reflejo la
        //      distancia exacta) y el recorte es la silueta del agua. ----
        if (sub == "sink") {
            float v = 0; ss >> v;
            mi->sinkMax = v;
            printf("      [espejopx] '%s' hundimiento=%.4f DEPRECADO: sin efecto "
                   "(reflexion geometrica pura)\n", name.c_str(), v);
            return true;
        }
        if (sub != "reflection" && sub != "world" && sub != "photo") { err = "mirrorpx: uso: mirrorpx <espejo> info|reflejo|mundo|foto|recorte|hundimiento ..."; return false; }
        float qx = 0, qy = 0, qz = 0; std::string snapshot;
        if (sub == "photo") ss >> snapshot; else ss >> qx >> qy >> qz;
        std::string mode; ss >> mode;
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        extern int W3dScreenHeight;
        if (!rootViewport) { err = "mirrorpx: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();               // puebla Viewport3DActive + carga texturas
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "mirrorpx: no hay viewport 3D"; return false; }
        vp->Render();                         // el render REAL (con el pase del espejo)
        gfx::Finish();
        CameraBase cam;
        cam.pos = g_renderCamPos; cam.rot = g_renderCamRot; cam.fov = g_renderCamFov;
        cam.nearZ = g_renderCamNear; cam.farZ = g_renderCamFar;
        float aspect = (g_renderCamAspect > 1e-4f) ? g_renderCamAspect : 1.0f;
        Matrix4 MVP = cam.ProjectionMatrix(aspect) * cam.ViewMatrix();
        const int vpGLY = W3dScreenHeight - vp->y - vp->height;
        struct LocalE {
            static bool Pixel(const Matrix4& M, const Vector3& P, Viewport3D* vp, int vpGLY,
                              int* fx, int* fy) {
                const float* m = M.m;
                float cx = m[0]*P.x + m[4]*P.y + m[8]*P.z  + m[12];
                float cy = m[1]*P.x + m[5]*P.y + m[9]*P.z  + m[13];
                float cw = m[3]*P.x + m[7]*P.y + m[11]*P.z + m[15];
                if (cw < 1e-4f) return false;
                float nx = cx / cw, ny = cy / cw;
                int px = vp->x + (int)((nx * 0.5f + 0.5f) * (float)vp->width);
                int py = vpGLY + (int)((ny * 0.5f + 0.5f) * (float)vp->height);
                if (px < vp->x || px >= vp->x + vp->width) return false;
                if (py < vpGLY || py >= vpGLY + vp->height) return false;
                *fx = px; *fy = py; return true;
            }
        };
        if (sub == "photo") {   // volcado del viewport a PPM (diagnostico a ojo)
            std::vector<unsigned char> buf((size_t)vp->width * vp->height * 4);
            gfx::ReadPixelsRGBA(vp->x, vpGLY, vp->width, vp->height, &buf[0]);
            FILE* f = fopen(snapshot.c_str(), "wb");
            if (!f) { err = "mirrorpx foto: no pude escribir '" + snapshot + "'"; return false; }
            fprintf(f, "P6\n%d %d\n255\n", vp->width, vp->height);
            for (int y = vp->height - 1; y >= 0; y--)          // GL crece hacia arriba
                for (int x = 0; x < vp->width; x++) {
                    const unsigned char* p = &buf[((size_t)y * vp->width + x) * 4];
                    fwrite(p, 1, 3, f);
                }
            fclose(f);
            printf("      [espejopx] foto %dx%d -> %s\n", vp->width, vp->height, snapshot.c_str());
            return true;
        }
        Vector3 P(qx, qy, qz);
        // MatrixMirrorTarget, no MatrixMirror: con sinkMax el reflejo de
        // cada target sube segun SU altura sobre el plano, y la medicion tiene que
        // salir de la misma cuenta que el render.
        if (sub == "reflection") { Matrix4 R; mi->MatrixMirrorTarget(mi->LiveTarget(0), R); P = R * P; }
        int fx = 0, fy = 0;
        if (!LocalE::Pixel(MVP, P, vp, vpGLY, &fx, &fy)) { err = "mirrorpx: el punto queda fuera de la vista"; return false; }
        unsigned char pix[4] = { 0, 0, 0, 0 };
        gfx::ReadPixelsRGBA(fx, fy, 1, 1, pix);
        printf("      [espejopx] '%s' %s (%.2f, %.2f, %.2f) -> mundo (%.2f, %.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d,%d [vista %d,%d %dx%d]\n",
               name.c_str(), sub.c_str(), qx, qy, qz, P.x, P.y, P.z, fx, fy, pix[0], pix[1], pix[2], pix[3],
               vp->x, vpGLY, vp->width, vp->height);
        if (mode.empty()) return true;
        float esp[3] = { 0, 0, 0 }; float tol = 10.0f; bool negated = false;
        if (mode == "es" || mode == "noes") {
            negated = (mode == "noes");
            float r = 0, g = 0, b = 0; ss >> r >> g >> b; if (!(ss >> tol)) tol = 10.0f;
            esp[0] = r; esp[1] = g; esp[2] = b;
        } else if (mode == "sameas" || mode == "distintode") {
            negated = (mode == "distintode");
            float rx = 0, ry = 0, rz = 0; ss >> rx >> ry >> rz; if (!(ss >> tol)) tol = 10.0f;
            int gx = 0, gy = 0;
            if (!LocalE::Pixel(MVP, Vector3(rx, ry, rz), vp, vpGLY, &gx, &gy)) { err = "mirrorpx: el punto de referencia queda fuera de la vista"; return false; }
            unsigned char ref[4] = { 0, 0, 0, 0 };
            gfx::ReadPixelsRGBA(gx, gy, 1, 1, ref);
            esp[0] = ref[0]; esp[1] = ref[1]; esp[2] = ref[2];
            printf("      [espejopx] referencia (%.2f, %.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d\n",
                   rx, ry, rz, gx, gy, ref[0], ref[1], ref[2]);
        } else { err = "mirrorpx: assert desconocido '" + mode + "' (es/noes/comoen/distintode)"; return false; }
        bool equal = true;
        for (int i = 0; i < 3; i++) {
            float d = (float)pix[i] - esp[i]; if (d < 0) d = -d;
            if (d > tol) { equal = false; break; }
        }
        if (equal == negated) {
            char buf[200];
            snprintf(buf, sizeof(buf), "mirrorpx: pixel %d,%d,%d %s (%.0f, %.0f, %.0f +-%.0f)",
                     pix[0], pix[1], pix[2], negated ? "IGUAL a" : "distinto de", esp[0], esp[1], esp[2], tol);
            err = buf; return false;
        }
        printf("      [espejopx] assert OK (%s %.0f, %.0f, %.0f +-%.0f)\n",
               negated ? "distinto de" : "igual a", esp[0], esp[1], esp[2], tol);
        return true;
    }
    // ---- scenepx <x> <y> <z> [assert] : el MISMO glReadPixels que espejopx pero SIN
    //      necesitar un Mirror. Renderiza el viewport 3D real y lee el pixel donde cae el
    //      punto de mundo (x,y,z). Es la evidencia de los materiales: z-fighting del decal,
    //      brillo del aditivo, orden de pasada.
    //        escenapx foto <archivo.ppm>       -> volcado del viewport (diagnostico a ojo)
    //      Asserts: es|noes <r> <g> <b> [tol] · comoen|distintode <x> <y> <z> [tol]
    //               masclaroque <x> <y> <z> [margen]  (suma de canales; prueba del ADITIVO) ----
    if (cmd == "scenepx") {
        std::string sub; ss >> sub;
        float qx = 0, qy = 0, qz = 0; std::string snapshot;
        if (sub == "photo") { ss >> snapshot; }
        else {
            // el primer token ya es la X (no hay subcomando)
            qx = (float)atof(sub.c_str()); ss >> qy >> qz;
        }
        std::string mode; ss >> mode;
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        extern int W3dScreenHeight;
        if (!rootViewport) { err = "scenepx: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();               // puebla Viewport3DActive + carga texturas
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "scenepx: no hay viewport 3D"; return false; }
        vp->Render();                         // el render REAL
        gfx::Finish();
        CameraBase cam;
        cam.pos = g_renderCamPos; cam.rot = g_renderCamRot; cam.fov = g_renderCamFov;
        cam.nearZ = g_renderCamNear; cam.farZ = g_renderCamFar;
        float aspect = (g_renderCamAspect > 1e-4f) ? g_renderCamAspect : 1.0f;
        Matrix4 MVP = cam.ProjectionMatrix(aspect) * cam.ViewMatrix();
        const int vpGLY = W3dScreenHeight - vp->y - vp->height;
        struct LocalP {
            static bool Pixel(const Matrix4& M, const Vector3& P, Viewport3D* vp, int vpGLY,
                              int* fx, int* fy) {
                const float* m = M.m;
                float cx = m[0]*P.x + m[4]*P.y + m[8]*P.z  + m[12];
                float cy = m[1]*P.x + m[5]*P.y + m[9]*P.z  + m[13];
                float cw = m[3]*P.x + m[7]*P.y + m[11]*P.z + m[15];
                if (cw < 1e-4f) return false;
                float nx = cx / cw, ny = cy / cw;
                int px, py;
                if (vp->camFrameOn) {
                    // vista de camara: el render ocupa el MARCO del passepartout (aspecto
                    // del juego, letterbox), no el viewport entero. Mismo mapeo que
                    // RenderCamPassepartout (zoom/pan de inspeccion incluidos); en y, el
                    // marco esta en coords de ARBOL (baja) y aca se pasa a GL (sube).
                    float W = (float)vp->width, H = (float)vp->height;
                    float fcx = (vp->camViewPanX * 0.5f + 0.5f) * W;
                    float fcyTree = (0.5f - vp->camViewPanY * 0.5f) * H;
                    float hw = vp->camFrameNX * vp->camViewZoom * W * 0.5f;
                    float hh = vp->camFrameNY * vp->camViewZoom * H * 0.5f;
                    px = vp->x + (int)(fcx + nx * hw);
                    py = vpGLY + (int)((H - fcyTree) + ny * hh);
                } else {
                    px = vp->x + (int)((nx * 0.5f + 0.5f) * (float)vp->width);
                    py = vpGLY + (int)((ny * 0.5f + 0.5f) * (float)vp->height);
                }
                if (px < vp->x || px >= vp->x + vp->width) return false;
                if (py < vpGLY || py >= vpGLY + vp->height) return false;
                *fx = px; *fy = py; return true;
            }
        };
        if (sub == "photo") {
            std::vector<unsigned char> buf((size_t)vp->width * vp->height * 4);
            gfx::ReadPixelsRGBA(vp->x, vpGLY, vp->width, vp->height, &buf[0]);
            FILE* f = fopen(snapshot.c_str(), "wb");
            if (!f) { err = "scenepx foto: no pude escribir '" + snapshot + "'"; return false; }
            fprintf(f, "P6\n%d %d\n255\n", vp->width, vp->height);
            for (int y = vp->height - 1; y >= 0; y--)
                for (int x = 0; x < vp->width; x++) {
                    const unsigned char* p = &buf[((size_t)y * vp->width + x) * 4];
                    fwrite(p, 1, 3, f);
                }
            fclose(f);
            printf("      [escenapx] foto %dx%d -> %s\n", vp->width, vp->height, snapshot.c_str());
            return true;
        }
        int fx = 0, fy = 0;
        if (!LocalP::Pixel(MVP, Vector3(qx, qy, qz), vp, vpGLY, &fx, &fy)) { err = "scenepx: el punto queda fuera de la vista"; return false; }
        unsigned char pix[4] = { 0, 0, 0, 0 };
        gfx::ReadPixelsRGBA(fx, fy, 1, 1, pix);
        printf("      [escenapx] (%.2f, %.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d,%d [vista %d,%d %dx%d]\n",
               qx, qy, qz, fx, fy, pix[0], pix[1], pix[2], pix[3], vp->x, vpGLY, vp->width, vp->height);
        if (mode.empty()) return true;
        // masclaroque: el ADITIVO SUMA. Contra el mismo fondo, el pixel del material aditivo
        // tiene que dar una suma de canales MAYOR que el punto de referencia (con alpha comun
        // sobre una textura oscura da MENOR: esa es justamente la diferencia que se prueba).
        if (mode == "lighterthan" || mode == "darkerthan") {
            bool moreLight = (mode == "lighterthan");
            float rx = 0, ry = 0, rz = 0, margin = 10.0f;
            ss >> rx >> ry >> rz; if (!(ss >> margin)) margin = 10.0f;
            int gx = 0, gy = 0;
            if (!LocalP::Pixel(MVP, Vector3(rx, ry, rz), vp, vpGLY, &gx, &gy)) { err = "scenepx: el punto de referencia queda fuera de la vista"; return false; }
            unsigned char ref[4] = { 0, 0, 0, 0 };
            gfx::ReadPixelsRGBA(gx, gy, 1, 1, ref);
            int sa = pix[0] + pix[1] + pix[2], sb = ref[0] + ref[1] + ref[2];
            printf("      [escenapx] referencia (%.2f, %.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d suma=%d contra suma=%d\n",
                   rx, ry, rz, gx, gy, ref[0], ref[1], ref[2], sb, sa);
            bool ok = moreLight ? (sa >= sb + (int)margin) : (sa + (int)margin <= sb);
            if (!ok) {
                char buf[200];
                snprintf(buf, sizeof(buf), "scenepx: suma %d NO es %s que %d (margen %.0f)",
                         sa, moreLight ? "greater" : "less", sb, margin);
                err = buf; return false;
            }
            printf("      [escenapx] assert OK (%s por %d, margen %.0f)\n",
                   moreLight ? "mas claro" : "mas oscuro", sa - sb, margin);
            return true;
        }
        float esp[3] = { 0, 0, 0 }; float tol = 10.0f; bool negated = false;
        if (mode == "es" || mode == "noes") {
            negated = (mode == "noes");
            float r = 0, g = 0, b = 0; ss >> r >> g >> b; if (!(ss >> tol)) tol = 10.0f;
            esp[0] = r; esp[1] = g; esp[2] = b;
        } else if (mode == "sameas" || mode == "distintode") {
            negated = (mode == "distintode");
            float rx = 0, ry = 0, rz = 0; ss >> rx >> ry >> rz; if (!(ss >> tol)) tol = 10.0f;
            int gx = 0, gy = 0;
            if (!LocalP::Pixel(MVP, Vector3(rx, ry, rz), vp, vpGLY, &gx, &gy)) { err = "scenepx: el punto de referencia queda fuera de la vista"; return false; }
            unsigned char ref[4] = { 0, 0, 0, 0 };
            gfx::ReadPixelsRGBA(gx, gy, 1, 1, ref);
            esp[0] = ref[0]; esp[1] = ref[1]; esp[2] = ref[2];
            printf("      [escenapx] referencia (%.2f, %.2f, %.2f) px=(%d, %d) rgba=%d,%d,%d\n",
                   rx, ry, rz, gx, gy, ref[0], ref[1], ref[2]);
        } else { err = "scenepx: assert desconocido '" + mode + "' (es/noes/comoen/distintode/masclaroque/masoscuroque)"; return false; }
        bool equal = true;
        for (int i = 0; i < 3; i++) {
            float d = (float)pix[i] - esp[i]; if (d < 0) d = -d;
            if (d > tol) { equal = false; break; }
        }
        if (equal == negated) {
            char buf[200];
            snprintf(buf, sizeof(buf), "scenepx: pixel %d,%d,%d %s (%.0f, %.0f, %.0f +-%.0f)",
                     pix[0], pix[1], pix[2], negated ? "IGUAL a" : "distinto de", esp[0], esp[1], esp[2], tol);
            err = buf; return false;
        }
        printf("      [escenapx] assert OK (%s %.0f, %.0f, %.0f +-%.0f)\n",
               negated ? "distinto de" : "igual a", esp[0], esp[1], esp[2], tol);
        return true;
    }

    // ---- uihudpx <w> <h> <elemento> [wEsp hEsp] : dibuja la UI activa como PANTALLA DE
    //      JUEGO de w x h px (lienzo = pantalla, escala 1: la misma rama que el modo juego
    //      con UI dinamica en Viewport3D::RenderUI) y mide el RECT REAL del elemento con
    //      glReadPixels del centro (prueba de que de verdad se dibujo ahi). wEsp/hEsp son
    //      ASSERTS opcionales (+-1.5 px) del tamano dibujado: corriendolo a DOS
    //      resoluciones de aspecto distinto se verifica que el elemento conserva su
    //      proporcion y escala con la pantalla (el fix de la "UI aplastada"). ----
    if (cmd == "uihudpx") {
        int vw = 0, vh = 0; std::string name; ss >> vw >> vh >> name;
        float wEsp = -1.0f, hEsp = -1.0f; ss >> wEsp >> hEsp;
        if (vw < 8 || vh < 8 || name.empty()) { err = "uihudpx: uso: uihudpx <w> <h> <elemento> [wEsp hEsp]"; return false; }
        namespace gfx = w3dEngine;
        static int ownerHud;   // dueno estable del override (ver UI2D_OverrideWindow)
        UI2D_OverrideWindow(&ownerHud, (float)vw, (float)vh);
        // pantalla simulada en la esquina inferior-izquierda del framebuffer real
        gfx::Viewport(0, 0, vw, vh);
        gfx::MatrixMode(gfx::Projection); gfx::LoadIdentity();
        gfx::Ortho(0, (float)vw, (float)vh, 0, -1, 1);
        gfx::MatrixMode(gfx::ModelView); gfx::LoadIdentity();
        gfx::Disable(gfx::DepthTest); gfx::Disable(gfx::Lighting); gfx::Disable(gfx::Fog);
        gfx::Disable(gfx::CullFace); gfx::Enable(gfx::ColorMaterial);
        gfx::Enable(gfx::Texture2D); gfx::Enable(gfx::Blend); gfx::BlendAlpha();
        gfx::EnableArray(gfx::VertexArray); gfx::EnableArray(gfx::TexCoordArray);
        gfx::DisableArray(gfx::NormalArray); gfx::DisableArray(gfx::ColorArray);
        gfx::ClearColor(0, 0, 0, 1);
        gfx::Clear(gfx::ColorBuffer | gfx::DepthBuffer);
        UI2D_BaseClip(0, 0, vw, vh);
        std::vector<UI2DPos> posres;
        UI2D_DrawOverlay(0.0f, 0.0f, (float)vw, (float)vh, 1.0f, &posres);
        UI2D_OverrideWindowRemove(&ownerHud);
        const UI2DPos* found = NULL;
        for (size_t i = 0; i < posres.size(); i++)
            if (posres[i].obj && posres[i].obj->name == name) { found = &posres[i]; break; }
        if (!found) { err = "uihudpx: el elemento '" + name + "' no se dibujo (no existe u oculto)"; return false; }
        float bw = found->bx1 - found->bx0, bh = found->by1 - found->by0;
        printf("      [uihudpx] %dx%d '%s' rect=(%.1f, %.1f)-(%.1f, %.1f) tam=%.1fx%.1f ratio=%.3f\n",
               vw, vh, name.c_str(), found->bx0, found->by0, found->bx1, found->by1,
               bw, bh, (bh > 0.0f) ? bw / bh : 0.0f);
        // el pixel del CENTRO del rect, leido del framebuffer (y de GL crece hacia arriba)
        int cxp = (int)((found->bx0 + found->bx1) * 0.5f);
        int cyp = (int)((found->by0 + found->by1) * 0.5f);
        if (cxp >= 0 && cyp >= 0 && cxp < vw && cyp < vh) {
            unsigned char pix[4] = { 0, 0, 0, 0 };
            gfx::Finish();
            gfx::ReadPixelsRGBA(cxp, vh - 1 - cyp, 1, 1, pix);
            printf("      [uihudpx] pixel centro (%d, %d) = %d,%d,%d,%d -> %s\n",
                   cxp, cyp, pix[0], pix[1], pix[2], pix[3],
                   (pix[0] || pix[1] || pix[2]) ? "DIBUJADO" : "NEGRO (nada?)");
        }
        if (wEsp >= 0.0f) {
            float dw = bw - wEsp, dh = bh - hEsp;
            if (dw < 0) dw = -dw; if (dh < 0) dh = -dh;
            if (dw > 1.5f || (hEsp >= 0.0f && dh > 1.5f)) {
                char buf[160];
                snprintf(buf, sizeof(buf), "uihudpx: '%s' dibujado %.1fx%.1f (esperaba %.1fx%.1f)",
                         name.c_str(), bw, bh, wEsp, hEsp);
                err = buf; return false;
            }
            printf("      [uihudpx] tam esperado OK\n");
        }
        return true;
    }
    // ---- window <w> <h> : re-arma el LAYOUT del editor a ese tamano (dentro de la
    //      ventana real). Para probar encuadres que dependen del ASPECTO del viewport
    //      (letterbox 40:27 en una ventana 2:1) sin depender del config del usuario. ----
    if (cmd == "window") {
        int w = 0, h = 0; ss >> w >> h;
        if (w < 64 || h < 64) { err = "window: uso: window <w> <h> (minimo 64x64)"; return false; }
        if (!rootViewport) { err = "window: no hay layout de viewports"; return false; }
        extern int W3dScreenHeight; extern int MenuScreenW; extern int MenuScreenH;
        W3dScreenHeight = h; MenuScreenW = w; MenuScreenH = h;
        // ...y el tamanio de la ventana (winW/winH): lo usa el explorador de archivos para armarse (sin esto quedaba
        // armado para la ventana de arranque y sus botones caian afuera de la captura)
        extern int winW; extern int winH; winW = w; winH = h;
        rootViewport->Resize(w, h);
        printf("      [ventana] layout %dx%d (los reads de pixel usan este alto)\n", w, h);
        return true;
    }
    // ---- framingpx [<x> <y> <z>] : verifica POR PIXELES el encuadre declarado
    //      (Camera::aspecto / cabecera `aspecto` del .cap). Renderiza el frame REAL y:
    //        1) las BARRAS del letterbox/pillarbox (afuera del marco) son NEGRO puro;
    //        2) con un punto de mundo: cae DENTRO de la ventana pero FUERA del marco
    //           (o sea, fuera del frustum declarado) y su pixel es negro (no se dibujo).
    //      Requiere vista desde la camara (vpcamara on) y el juego en marcha (juego on):
    //      es exactamente "lo que ve el jugador". ----
    if (cmd == "framingpx") {
        std::string sx; ss >> sx;
        bool hasPoint = !sx.empty();
        float qx = hasPoint ? (float)atof(sx.c_str()) : 0.0f, qy = 0, qz = 0;
        if (hasPoint) { ss >> qy >> qz; }
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        extern int W3dScreenHeight;
        if (!rootViewport) { err = "framingpx: no hay layout de viewports"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "framingpx: no hay viewport 3D"; return false; }
        vp->Render();
        gfx::Finish();
        if (!vp->camFrameOn) { err = "framingpx: el viewport no esta en vista de camara (vpcamara on)"; return false; }
        if (!vp->camFrameLetterbox) { err = "framingpx: sin letterbox duro (falta aspecto declarado o el juego no corre)"; return false; }
        const float W = (float)vp->width, H = (float)vp->height;
        // el MISMO marco que RenderCamPassepartout (zoom/pan de inspeccion incluidos)
        float cx = (vp->camViewPanX * 0.5f + 0.5f) * W;
        float cy = (0.5f - vp->camViewPanY * 0.5f) * H;
        float hw = vp->camFrameNX * vp->camViewZoom * W * 0.5f;
        float hh = vp->camFrameNY * vp->camViewZoom * H * 0.5f;
        const int vpGLY = W3dScreenHeight - vp->y - vp->height;
        printf("      [encuadrepx] marco=(%.1f, %.1f)-(%.1f, %.1f) en viewport %dx%d\n",
               cx - hw, cy - hh, cx + hw, cy + hh, vp->width, vp->height);
        // 1) BARRAS: un pixel en el medio de cada banda que exista (>2 px de ancho)
        struct LocalB { static bool Black(int px, int glY, unsigned char* out) {
            unsigned char p[4] = { 255, 255, 255, 255 };
            w3dEngine::ReadPixelsRGBA(px, glY, 1, 1, p);
            if (out) { out[0]=p[0]; out[1]=p[1]; out[2]=p[2]; out[3]=p[3]; }
            return p[0] <= 2 && p[1] <= 2 && p[2] <= 2;
        } };
        int bars = 0; unsigned char pixb[4];
        float bx0 = cx - hw, bx1 = cx + hw, by0 = cy - hh, by1 = cy + hh;
        int midY = vpGLY + vp->height / 2, midX = vp->x + vp->width / 2;
        if (bx0 > 2.5f) { // banda IZQUIERDA
            int px = vp->x + (int)(bx0 * 0.5f);
            if (!LocalB::Black(px, midY, pixb)) { char b[160]; snprintf(b, sizeof(b), "framingpx: banda izquierda NO es negra (%d,%d,%d)", pixb[0], pixb[1], pixb[2]); err = b; return false; }
            bars++;
        }
        if (bx1 < W - 2.5f) { // banda DERECHA
            int px = vp->x + (int)((bx1 + W) * 0.5f);
            if (!LocalB::Black(px, midY, pixb)) { char b[160]; snprintf(b, sizeof(b), "framingpx: banda derecha NO es negra (%d,%d,%d)", pixb[0], pixb[1], pixb[2]); err = b; return false; }
            bars++;
        }
        if (by0 > 2.5f) { // banda de ARRIBA (y de arbol crece hacia abajo -> GL arriba)
            int gy = vpGLY + vp->height - 1 - (int)(by0 * 0.5f);
            if (!LocalB::Black(midX, gy, pixb)) { char b[160]; snprintf(b, sizeof(b), "framingpx: banda de arriba NO es negra (%d,%d,%d)", pixb[0], pixb[1], pixb[2]); err = b; return false; }
            bars++;
        }
        if (by1 < H - 2.5f) { // banda de ABAJO
            int gy = vpGLY + (int)((H - by1) * 0.5f) ;
            if (!LocalB::Black(midX, gy, pixb)) { char b[160]; snprintf(b, sizeof(b), "framingpx: banda de abajo NO es negra (%d,%d,%d)", pixb[0], pixb[1], pixb[2]); err = b; return false; }
            bars++;
        }
        if (bars == 0) { err = "framingpx: no hay bandas (el aspecto declarado coincide con el viewport: proba con `ventana`)"; return false; }
        printf("      [encuadrepx] %d banda(s) negras OK\n", bars);
        // 2) el punto de mundo: fuera del FRUSTUM DECLARADO pero dentro de la ventana
        if (hasPoint) {
            CameraBase cam;
            cam.pos = g_renderCamPos; cam.rot = g_renderCamRot; cam.fov = g_renderCamFov;
            cam.nearZ = g_renderCamNear; cam.farZ = g_renderCamFar;
            float aDecl = (g_renderCamAspect > 1e-4f) ? g_renderCamAspect : 1.0f;
            Matrix4 M = cam.ProjectionMatrix(aDecl) * cam.ViewMatrix();
            const float* m = M.m;
            float ccx = m[0]*qx + m[4]*qy + m[8]*qz  + m[12];
            float ccy = m[1]*qx + m[5]*qy + m[9]*qz  + m[13];
            float ccw = m[3]*qx + m[7]*qy + m[11]*qz + m[15];
            if (ccw < 1e-4f) { err = "framingpx: el punto queda detras de la camara"; return false; }
            float nx = ccx / ccw, ny = ccy / ccw;
            // px por el MISMO mapeo del render: NDC declarado -> marco del passepartout
            float fpx = cx + nx * hw, fpy = cy - ny * hh; // (y de arbol baja)
            bool outsideFrame = (nx < -1.0f || nx > 1.0f || ny < -1.0f || ny > 1.0f);
            bool inWindow     = (fpx >= 0.0f && fpx < W && fpy >= 0.0f && fpy < H);
            printf("      [encuadrepx] punto (%.2f, %.2f, %.2f) ndc=(%.3f, %.3f) px=(%.1f, %.1f) fueraDelMarco=%s enVentana=%s\n",
                   qx, qy, qz, nx, ny, fpx, fpy, outsideFrame ? "si" : "NO", inWindow ? "si" : "NO");
            if (!outsideFrame) { err = "framingpx: el punto cae DENTRO del encuadre declarado (elegi otro)"; return false; }
            if (!inWindow)  { err = "framingpx: el punto cae fuera de la ventana (elegi otro)"; return false; }
            unsigned char p[4] = { 255, 255, 255, 255 };
            gfx::ReadPixelsRGBA(vp->x + (int)fpx, vpGLY + vp->height - 1 - (int)fpy, 1, 1, p);
            printf("      [encuadrepx] pixel del punto = %d,%d,%d,%d\n", p[0], p[1], p[2], p[3]);
            if (p[0] > 2 || p[1] > 2 || p[2] > 2) {
                char b[200];
                snprintf(b, sizeof(b), "framingpx: un objeto FUERA del encuadre declarado se dibujo igual (pixel %d,%d,%d)", p[0], p[1], p[2]);
                err = b; return false;
            }
            printf("      [encuadrepx] fuera del encuadre = barra negra OK (no se dibuja)\n");
        }
        return true;
    }
    // ---- hudanimpx <elemento> <n> [umbral] : caza el FRAME NEGRO de un elemento 2D
    //      animado. Corre n ticks REALES del juego (el mismo tick que simplay) y en cada
    //      uno dibuja el FRAME COMPLETO del viewport (pase 3D + HUD, con el estado GL que
    //      el 3D deje) y lee el pixel del CENTRO del elemento. Si en ALGUN tick el centro
    //      sale negro (r,g,b <= umbral, default 20) la prueba FALLA e imprime el tick, la
    //      textura que tenia puesta el elemento y la auditoria del cache de estado GL.
    //      Es la prueba de "la fruta del HUD parpadea a negro". ----
    if (cmd == "hudanimpx") {
        std::string name; int n = 0; int threshold = 20;
        ss >> name >> n; ss >> threshold;
        if (name.empty() || n < 1) { err = "hudanimpx: uso: hudanimpx <elemento> <n> [umbral]"; return false; }
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        extern std::vector<UI2DPos>* g_hudCapturePos;
        extern int W3dScreenHeight;
        extern void SimTickPlay(float);
        if (!rootViewport) { err = "hudanimpx: no hay layout de viewports"; return false; }
        int black = 0, firstBlack = -1, seen = 0;
        std::string blackTex;
        for (int i = 0; i < n; i++) {
            // EL MISMO tick que simplay (sim + particulas + zonas + anims reproduciendo)
            SimTickPlay(1.0f / 30.0f);
            W3dParticlesTick(1.0f / 30.0f);
            { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            if (PlayAnimation) UpdateAnimations(1.0f / 30.0f);
            // EL FRAME REAL: arbol entero + viewport 3D (pase 3D y despues su HUD)
            rootViewport->Render();
            Viewport3D* vp = Viewport3DActive;
            if (!vp) { err = "hudanimpx: no hay viewport 3D"; return false; }
            std::vector<UI2DPos> posres;
            g_hudCapturePos = &posres;
            vp->Render();
            g_hudCapturePos = NULL;
            gfx::Finish();
            const UI2DPos* el = NULL;
            for (size_t k = 0; k < posres.size(); k++)
                if (posres[k].obj && posres[k].obj->name == name) { el = &posres[k]; break; }
            if (!el) continue;   // el elemento puede no estar visible todavia (intro del HUD)
            int cxp = vp->x + (int)((el->bx0 + el->bx1) * 0.5f);
            int cyp = vp->y + (int)((el->by0 + el->by1) * 0.5f);
            // el HUD se desliza desde afuera: solo cuenta cuando el centro cae
            // DENTRO de la pantalla del juego (el rect donde RenderUI dibujo el
            // HUD). Afuera lo tapan la barra del viewport o las bandas del
            // letterbox (chrome del editor): no hay pixel del elemento que leer.
            if (vp->hudW < 1.0f) continue;
            if (cxp < vp->x + (int)vp->hudX0 + 2 || cxp >= vp->x + (int)(vp->hudX0 + vp->hudW) - 2 ||
                cyp < vp->y + (int)vp->hudY0 + 2 || cyp >= vp->y + (int)(vp->hudY0 + vp->hudH) - 2) continue;
            seen++;
            unsigned char pix[4] = { 0, 0, 0, 0 };
            gfx::ReadPixelsRGBA(cxp, W3dScreenHeight - 1 - cyp, 1, 1, pix);
            if (pix[0] <= threshold && pix[1] <= threshold && pix[2] <= threshold) {
                black++;
                if (firstBlack < 0) firstBlack = i;
                std::string tex = (el->obj->getType() == ObjectType::image2d)
                                  ? ((Image2D*)el->obj)->texture : std::string("(no imagen)");
                if (blackTex.empty()) blackTex = tex;
                printf("      [hudanimpx] tick %d NEGRO: pixel(%d, %d)=%d,%d,%d,%d textura='%s'\n",
                       i, cxp, cyp, pix[0], pix[1], pix[2], pix[3], tex.c_str());
                { int d = gfx::AuditState();
                  printf("      [hudanimpx] auditoria del cache GL: %d desync(s)\n", d); }
            }
        }
        printf("      [hudanimpx] '%s': %d tick(s), %d con el elemento dibujado, %d negros\n",
               name.c_str(), n, seen, black);
        if (seen == 0) { err = "hudanimpx: '" + name + "' no se dibujo en ningun tick (no existe u oculto)"; return false; }
        if (black > 0) {
            char b[240];
            snprintf(b, sizeof(b), "hudanimpx: '%s' salio NEGRO en %d de %d ticks (primero en el tick %d, textura '%s')",
                     name.c_str(), black, seen, firstBlack, blackTex.c_str());
            err = b; return false;
        }
        return true;
    }

    // ---- uishot <archivo.png> : guarda la PANTALLA ENTERA (la UI dibujada, no la escena) a PNG.
    //      Es el companiero visual de vppx: vppx asierta UN pixel, esto deja mirar el resultado.
    //      Sirve para revisar trabajo de UI sin tener que manejar la ventana a mano. ----
    // ---- hudrect : donde dibujo el viewport 3D activo el lienzo de la UI del juego (px de pantalla, origen arriba-izq;
    //      el rect del HUD es relativo al viewport). Para ubicar el lienzo en una captura de uishot ----
    if (cmd == "hudrect") {
        extern Viewport3D* Viewport3DActive;
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "hudrect: no hay viewport 3D"; return false; }
        printf("      [hudrect] viewport %d %d %d %d hud %.2f %.2f %.2f %.2f esc %.4f\n", vp->x, vp->y, vp->width, vp->height,
               vp->hudX0, vp->hudY0, vp->hudW, vp->hudH, vp->hudEsc);
        return true;
    }
    // ---- screen <sub> : PANTALLAS EXTERNAS (ExternalScreens.cpp; en el telefono las avisa w3dpantallas.cpp)
    //        conectar <id> <w> <h> [soloclona]  -> como si se enchufara una (abre el popup)
    //        menu                               -> lista el popup abierto
    //        menuelegir <fila>                  -> elige esa fila del popup (como el OK del keypad)
    //        elegir <id> <modo>                 -> 1 clonar, 2 viewport 3D, 3 propiedades (sin popup)
    //        render [png]                       -> dibuja las que tienen viewport (sin ganchos: en la ventana de
    //                                              la PC, abajo a la izquierda) y cuenta los pixeles no-fondo
    //        desconectar <id> | info
    if (cmd == "screen") {
        std::string sub; ss >> sub;
        if (sub == "connect") {
            int id = 0, w = 0, h = 0; std::string sc; ss >> id >> w >> h >> sc;
            if (id <= 0 || w <= 0 || h <= 0) { err = "screen conectar <id> <w> <h> [soloclona]"; return false; }
            ScreenExternalConnected(id, w, h, sc != "soloclona");
            return true;
        }
        if (sub == "disconnect") { int id = 0; ss >> id; ScreenExternalDisconnected(id); return true; }
        if (sub == "pick") { int id = 0, mode = 0; ss >> id >> mode; ExternalScreenPick(id, mode); return true; }
        if (sub == "menu" || sub == "menupick") {
            PopupMenu* m = OpenMenu;
            if (!m || !m->open) { printf("      [pantalla] no hay popup abierto\n"); return sub == "menu"; }
            if (sub == "menu") {
                printf("      [pantalla] popup '%s' en %d,%d %dx%d (pantalla %dx%d)\n", m->title.c_str(), m->x, m->y,
                       m->width, m->height, MenuScreenW, MenuScreenH);
                for (size_t i = 0; i < m->items.size(); i++)
                    printf("      [pantalla] %d. %s%s\n", (int)i, m->items[i]->text.c_str(),
                           (m->items[i]->gray && !*m->items[i]->gray) ? " (gris)" : "");
                return true;
            }
            int row = -1; ss >> row;
            if (row < 0 || row >= (int)m->items.size()) { err = "screen menuelegir: fila fuera de rango"; return false; }
            m->selectIndex = row;
            const int id = m->Enter();
            if (id >= 0) m->Run(id);
            if (OpenMenu == m && !m->open) OpenMenu = NULL;
            return true;
        }
        if (sub == "info") {
            printf("      [pantalla] %d pantalla(s) externa(s)\n", ExternalScreensCount());
            for (int i = 0; i < ExternalScreensCount(); i++) {
                int id, w, h, mode; ExternalScreenInfo(i, &id, &w, &h, &mode);
                printf("      [pantalla] id %d: %dx%d modo %d\n", id, w, h, mode);
            }
            return true;
        }
        if (sub == "render") {
            std::string path; ss >> path;
            extern int W3dScreenHeight;
            const int heightPrev = W3dScreenHeight, wPrev = MenuScreenW, hPrev = MenuScreenH;
            const int n = ExternalScreensRender();
            if (W3dScreenHeight != heightPrev || MenuScreenW != wPrev || MenuScreenH != hPrev) {
                err = "screen render: no restauro los globales de pantalla"; return false;
            }
            printf("      [pantalla] dibujo %d pantalla(s)\n", n);
            int id, w, h, mode;
            if (n > 0 && ExternalScreenInfo(0, &id, &w, &h, &mode)) {
                w3dEngine::Finish();
                // (sin ganchos se dibujo en la ventana, abajo a la izquierda: se lee lo que entre)
                const int lw = w < wPrev ? w : wPrev, lh = h < heightPrev ? h : heightPrev;
                std::vector<unsigned char> px((size_t)lw * lh * 4, 0);
                w3dEngine::ReadPixelsRGBA(0, 0, lw, lh, &px[0]);
                int distinct = 0;
                for (size_t i = 0; i + 4 <= px.size(); i += 4)
                    if (px[i] != px[0] || px[i + 1] != px[1] || px[i + 2] != px[2]) distinct++;
                printf("      [pantalla] %dx%d leidos, %d pixeles distintos del fondo\n", lw, lh, distinct);
                if (!path.empty()) w3dEngine::SavePNG(path.c_str(), &px[0], lw, lh, true);
            }
            return true;
        }
        err = "screen: subcomando desconocido '" + sub + "'"; return false;
    }

    if (cmd == "uishot") {
        std::string path; ss >> path;
        if (path.empty()) { err = "uishot: falta la ruta del .png"; return false; }
        if (!rootViewport) { err = "uishot: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        extern int W3dScreenHeight;
        const int w = MenuScreenW, h = W3dScreenHeight;
        rootViewport->Render();
        // los popups y los desplegables se dibujan APARTE del arbol de viewports (van encima de
        // todo): sin esta llamada la captura no mostraba el popup que se queria mirar.
        LayoutRenderMenu(w, h);
        { extern void LoadFingerRender(int, int); LoadFingerRender(w, h); }   // (el circulo de carga de la pulsacion larga)
        EyedropAfterRender(w, h);
        w3dEngine::Finish();
        if (w < 1 || h < 1) { err = "uishot: pantalla sin tamano"; return false; }
        std::vector<unsigned char> px((size_t)w * h * 4, 0);
        w3dEngine::ReadPixelsRGBA(0, 0, w, h, &px[0]);
        if (!w3dEngine::SavePNG(path.c_str(), &px[0], w, h, true)) { err = "uishot: no se pudo escribir " + path; return false; }
        printf("      [uishot] %dx%d -> %s\n", w, h, path.c_str());
        return true;
    }

    // ---- vpcamera on|off : el viewport 3D dibuja DESDE LA CAMARA ACTIVA del juego
    //      (lo mismo que Num 0 en el editor) en vez de desde su orbita. Sin esto no
    //      hay forma de medir por script lo que ve el JUGADOR: `vporbita` justamente
    //      lo apaga. Lo necesita la prueba del LOD (que conmuta segun donde esta la
    //      camara del juego) y cualquier assert de pixel "como se ve jugando". ----
    // ---- vpprobes <luz 0|1> <reflejo 0|1> : las SONDAS de la Vista 3D (el menu Overlays: "Light Probes" / "Reflection
    //      Probes", el antes y despues). Abre el menu Overlays de verdad y ASSERTA que los dos items esten y apunten a esas
    //      banderas; despues las pone como se pide ----
    if (cmd == "vpprobes") {
        int lu = 1, re = 1; ss >> lu >> re;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "vpprobes: no hay layout de viewports"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vpprobes: no hay viewport 3D"; return false; }
        vp->OpenMenuOverlays(0, 0);
        extern PopupMenu* OpenMenu;
        PopupMenu* m = OpenMenu;
        bool itLight = false, itRefl = false;
        if (m) for (size_t i = 0; i < m->items.size(); i++) {
            const MenuItem* it = m->items[i];
            if (it->text == T("Light Probes") && it->checkbox == &vp->useLightProbes) itLight = true;
            if (it->text == T("Reflection Probes") && it->checkbox == &vp->useReflectionProbes) itRefl = true;
        }
        if (m) m->Close();
        if (!itLight || !itRefl) { err = "vpprobes: el menu Overlays no tiene los items de las sondas"; return false; }
        vp->useLightProbes = (lu != 0); vp->useReflectionProbes = (re != 0);
        g_redraw = true;
        printf("      [vpsondas] luz=%s reflejo=%s (menu Overlays OK)\n", lu ? "si" : "no", re ? "si" : "no");
        return true;
    }
    // ---- bakelightnamed <nombre> <ancho> <alto> <muestras> [capaUV] [shadowmask 0|1] : como bakelight, en una textura NUEVA
    //      con ese nombre (una por objeto, para hornear la escena entera), en esa capa UV (-1 o sin ella: la activa) y, con
    //      shadowmask 1, las SOMBRAS del sol + la indirecta con la luz de tiempo real (TexLayer::shadowmask) ----
    if (cmd == "bakelightnamed") {
        std::string name; int w = 256, h = 256, mu = 32, uv = -1, smk = 0; ss >> name >> w >> h >> mu >> uv >> smk;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bakelightnamed: no hay malla activa"; return false; }
        if (name.empty()) { err = "bakelightnamed: falta el nombre"; return false; }
        extern std::string W3dCreateTextureProject(const std::string&, int, int, int, const float*, bool, std::string&);
        static const float white[4] = { 1, 1, 1, 1 };
        std::string msg;
        const std::string path = W3dCreateTextureProject(name, 0, w, h, white, false, msg);
        Texture* t = path.empty() ? NULL : TextureFind(path);
        if (!t) { err = "bakelightnamed: no pude crear la textura: " + msg; return false; }
        extern bool PropsBakeNowMode(Mesh*, Texture*, int, int, int, std::string*);
        extern unsigned int w3dGetTicks();
        const unsigned int t0 = w3dGetTicks();
        std::string reason;
        if (!PropsBakeNowMode(m, t, uv, mu, smk ? 1 : 0, &reason)) { err = "bakelightnamed: " + reason; return false; }
        printf("      [hornearluz] '%s' en '%s' %dx%d, capa UV %d, %d muestras%s: %u ms\n", m->name.c_str(), t->path.c_str(), w, h, uv, mu,
               smk ? ", shadowmask" : "", w3dGetTicks() - t0);
        return true;
    }
    if (cmd == "vpcamera") {
        std::string sub; ss >> sub;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "vpcamera: no hay layout de viewports"; return false; }
        rootViewport->Render();                   // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vpcamera: no hay viewport 3D"; return false; }
        if (sub == "on") {
            if (!CameraActive) { err = "vpcamera on: no hay camara activa en la escena"; return false; }
            vp->SetViewFromCameraActive(true);
        } else if (sub == "off") {
            vp->SetViewFromCameraActive(false);
        } else { err = "vpcamera: uso: vpcamera on|off"; return false; }
        printf("      [vpcamara] vista desde la camara del juego=%s\n",
               vp->ViewFromCameraActive ? "si" : "no");
        return true;
    }
    // ---- letterboxblack on|off : el toggle "Letterbox Negro" del menu Overlays. Con
    //      encuadre declarado + juego corriendo, ON pinta las bandas de afuera del
    //      marco NEGRO OPACO (la vista del dispositivo: lo que asserta encuadrepx);
    //      OFF (default del editor) las deja ATENUADAS para auditar el culling. ----
    if (cmd == "letterboxblack") {
        std::string sub; ss >> sub;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "letterboxblack: no hay layout de viewports"; return false; }
        rootViewport->Render();                   // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "letterboxblack: no hay viewport 3D"; return false; }
        if      (sub == "on")  vp->letterboxBlack = true;
        else if (sub == "off") vp->letterboxBlack = false;
        else { err = "letterboxblack: uso: letterboxblack on|off"; return false; }
        printf("      [letterboxnegro] bandas opacas=%s\n", vp->letterboxBlack ? "si" : "no");
        return true;
    }

    if (cmd == "objvisible") {
        int v = 1; ss >> v;
        if (!ActiveObj) { err = "objvisible: no hay objeto activo"; return false; }
        printf("      [objvisible] '%s' visible=%d\n", ActiveObj->name.c_str(), (int)ActiveObj->visible);
        if ((int)ActiveObj->visible != (v != 0)) { err = "objvisible: '" + ActiveObj->name + "' no tiene la visibilidad esperada"; return false; }
        return true;
    }
    if (cmd == "xformactive") {
        int v = 1; ss >> v;
        const bool has = (state != editNavigation) || EditXformActive();
        printf("      [xformactivo] %d (estado %d)\n", (int)has, state);
        std::string axis;
        if (ss >> axis && axis == "orbital" && (state != rotation || axisSelect != OrbitalAxis)) {
            err = "xformactive: expected orbital rotation";
            return false;
        }
        if ((int)has != (v != 0)) { err = "xformactive: no es lo esperado"; return false; }
        return true;
    }
    // ---- tris3d [delta] : triangulos de ESCENA del viewport 3D activo en este cuadro; con 'delta' compara contra el
    //      llamado anterior (cuantos triangulos mas / menos se dibujaron) ----
    if (cmd == "tris3d") {
        static int previous = -1;
        int delta = 0; const bool hasDelta = (bool)(ss >> delta);
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "tris3d: sin layout"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive; if (!vp) { err = "tris3d: sin viewport 3D"; return false; }
        const int t = vp->statTrisFrame;
        printf("      [tris3d] %d (antes %d)\n", t, previous);
        if (hasDelta && previous >= 0 && t - previous != delta) { char b[120]; sprintf(b, "tris3d: %d -> %d (%+d), se esperaba %+d", previous, t, t - previous, delta); err = b; previous = t; return false; }
        previous = t;
        return true;
    }
    // ---- facestotal <esperado> : el TOTAL del overlay "faces: dibujadas/total" (mallas + lo que dibujan las rutinas,
    //      sin recorte) ----
    if (cmd == "facestotal") {
        int expected = -1; ss >> expected;
        extern void W3dCountMeshes(Object* o, int& vAdd, int& vReal, int& fLog, int& fTri);
        int vAdd = 0, vReal = 0, fLog = 0, fTri = 0;
        W3dCountMeshes(SceneCollection, vAdd, vReal, fLog, fTri);
        printf("      [carastotal] %d (vertices %d)\n", fTri, vReal);
        if (expected >= 0 && fTri != expected) { char b[120]; sprintf(b, "facestotal: %d, se esperaba %d", fTri, expected); err = b; return false; }
        return true;
    }
    if (cmd == "statslive") {
        long mn = -1, mx = -1; ss >> mn >> mx;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "statslive: no hay layout de viewports"; return false; }
        // el CUADRO COMPLETO (toda la ventana: escena + HUD del juego + interfaz del editor + menus), por categoria
        w3dEngine::StatsFrame();
        rootViewport->Render();
        { extern int MenuScreenW, MenuScreenH; LayoutRenderMenu(MenuScreenW, MenuScreenH); }
        w3dEngine::StatsFrame();
        { const w3dEngine::FrameStats& c = w3dEngine::g_statFrame;
          printf("      [statsvivo] cuadro: gl=%d (escena %d, particulas %d, ui %d, editor %d) draws=%d binds=%d estados=%d tris=%d\n",
                 c.total, c.calls[w3dEngine::StatCatScene], c.calls[w3dEngine::StatCatParticles],
                 c.calls[w3dEngine::StatCatUI], c.calls[w3dEngine::StatCatEditor], c.draws, c.binds, c.states, c.tris); }
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "statslive: no hay viewport 3D"; return false; }
        vp->Render();   // el frame que se mide (deja stat*Frame frescos: solo el pase de escena)
        printf("      [statsvivo] escena: tris=%d draws=%d binds=%d estados=%d otras=%d (gl=%d)\n",
               vp->statTrisFrame, vp->statDrawsFrame, vp->statBindsFrame, vp->statStatesFrame, vp->statOtherFrame,
               vp->statDrawsFrame + vp->statBindsFrame + vp->statStatesFrame + vp->statOtherFrame);
        if (mn >= 0 && vp->statTrisFrame < mn) {
            char b[140]; snprintf(b, sizeof(b), "statslive: se dibujaron %d tris y el minimo era %ld", vp->statTrisFrame, mn);
            err = b; return false;
        }
        if (mx >= 0 && vp->statTrisFrame > mx) {
            char b[140]; snprintf(b, sizeof(b), "statslive: se dibujaron %d tris y el maximo era %ld", vp->statTrisFrame, mx);
            err = b; return false;
        }
        return true;
    }
    // ---- partrot <emisor> <idx> [esperado tol | distinto <emisor2> <idx2>] : la ROTACION
    //      (grados) de la particula idx del emisor. Sin args extra la imprime; con
    //      esperado+tol la asserta; con "distinto" exige que difiera de la otra en mas
    //      de 5 grados (la prueba de "dos particulas con rotacion distinta"). ----
    if (cmd == "partrot") {
        struct L { static Particles* Emitter(const std::string& n, std::string* e) {
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, n) : NULL;
            if (!o || o->getType() != ObjectType::particles) { *e = "partrot: no hay un objeto Particulas '" + n + "'"; return NULL; }
            return (Particles*)o; } };
        std::string name; int idx = 0; ss >> name >> idx;
        Particles* pt = L::Emitter(name, &err); if (!pt) return false;
        if (idx < 0 || idx >= (int)pt->sys.parts.size()) { err = "partrot: '" + name + "' no tiene particula " + std::to_string(idx); return false; }
        const float k = 57.29577951f;
        float rot = pt->sys.parts[(size_t)idx].rot * k;
        float spin = pt->sys.parts[(size_t)idx].spin * k;
        printf("      [partrot] '%s'[%d] rot=%.2f grados spin=%.2f grados/s\n", name.c_str(), idx, rot, spin);
        std::string sub; ss >> sub;
        if (sub.empty()) return true;
        if (sub == "distinct") {
            std::string n2; int i2 = 0; ss >> n2 >> i2;
            Particles* p2 = L::Emitter(n2, &err); if (!p2) return false;
            if (i2 < 0 || i2 >= (int)p2->sys.parts.size()) { err = "partrot: '" + n2 + "' no tiene particula " + std::to_string(i2); return false; }
            float rot2 = p2->sys.parts[(size_t)i2].rot * k;
            float d = rot - rot2; while (d > 180.0f) d -= 360.0f; while (d < -180.0f) d += 360.0f;
            if (d < 0) d = -d;
            printf("      [partrot] contra '%s'[%d] rot=%.2f -> difieren %.2f grados\n", n2.c_str(), i2, rot2, d);
            if (d < 5.0f) { char b[160]; snprintf(b, sizeof(b), "partrot: rotaciones casi iguales (%.2f vs %.2f)", rot, rot2); err = b; return false; }
            return true;
        }
        float expected = (float)atof(sub.c_str()); float tol = 0.5f; ss >> tol;
        float d = rot - expected; while (d > 180.0f) d -= 360.0f; while (d < -180.0f) d += 360.0f;
        if (d < 0) d = -d;
        if (d > tol) { char b[160]; snprintf(b, sizeof(b), "partrot: rot=%.2f (esperaba %.2f +-%.2f)", rot, expected, tol); err = b; return false; }
        printf("      [partrot] rot OK (%.2f +-%.2f)\n", expected, tol);
        return true;
    }

    handled = false;
    return false;
}
