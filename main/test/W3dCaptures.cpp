#include "ViewPorts/PopUp/ViewportOperationPanel.h"
#include "ViewPorts/PopUp/PhotoTexturePopup.h"
#include "edit/NormalEdit.h"
#include "ViewPorts/NumInput.h"
// Comandos de harness para las capturas de los tutoriales (ver W3dCaptures.h y tools/capturas/README.md).
#include "test/W3dCaptures.h"
#include "test/W3dHistory.h"          // W3dHistoryFrame (la grabadora de pasos, tambien en el harness)
#include "app/controls.h"             // SDL_Event + InputUserSDL3: la puerta real de la entrada
#include "app/variables.h"            // window
#include "ViewPorts/ViewPorts.h"      // ViewportBase / ViewportColumn (el arbol del layout)
#include "w3dTexture.h"                // SavePNG (buffershot)
#include "ViewPorts/ViewPort3D.h"     // Viewport3D (layoutpordefecto)
#include "WhiskUI/widgets/PopupMenu.h"
#include "WhiskUI/core/UI.h"         // RowHeightGS, gapGS, borderGS (las filas del menu)
#include "render/RenderOptions.h"    // g_redraw
#include "render/RayTracer.h"        // g_rt / RTInvalidate (vista3d trazado)
#include "objects/Objects.h"         // g_editMesh, EditSelectMode (caras)
#include "objects/Mesh.h"            // Mesh (caras)
#include "graphics/w3dGraphics.h"     // w3dEngine::g_indices16 (indices16)
#include "graphics/w3dBackend.h"
#include "ViewPorts/Pick3D.h"          // el cuchillo (Knife*)
#include "edit/Modifier.h"           // Modifier (modeje)
#include "edit/MeshEdit.h"
#include "edit/PolyMesh.h"
#include "io/ProjectResources.h"
#include "edit/MeshParts.h"
#include "objects/Empty.h"           // el dibujo del Vacio (vaciodibujo)
#include "objects/Textures.h"        // la imagen de la referencia (emptyimage)
#include "objects/Materials.h"
#include "animation/Animation.h"     // las curvas de los keyframes (keyinterp)
#include "script/W3dScript.h"        // W3dScriptData / W3dScriptEntry (scriptval: los valores de un script)
#include "physics/W3dRigid.h"        // W3dRigidDef (objfisica)
#include "objects/Armature.h"        // tiraesqueleto / esqueletoclip
#include "animation/SkeletalAnimation.h"   // W3dArmatureClipByName (tiraesqueleto)
// el centro del ojo de un script de la lista (Properties.cpp): capinfo y ojoscript
class Properties;
bool PropsEyeScriptCenter(Properties* p, int row, int* cx, int* cy);
class Button;
Button* PropsHelpIn(Properties* p, int mx, int my);   // el cartelito de ayuda de Propiedades (Properties.cpp)
#include "WhiskUI/text/font.h"         // WhiskFont->Supports (cobertura)
#include "config/W3dLang.h"           // los idiomas (cobertura)
#include "w3dFilesystem.h"            // leer res/languages (cobertura)
#include <set>
#include "objects/EditMesh.h"         // EditMesh (caras)
#include <stdio.h>
#include <string.h>
#include <map>
#include <math.h>
#include "importers/stl.h"         // ExportSTL (stl)
#include "objects/ObjectMode.h"     // BeginTranslate / BeginRotate / SetScale / CycleAxisTransform (n95 transformar)
#include "ViewPorts/Gizmo.h"         // GizmoHandleInScreen (capinfo: las manijas)
#include "edit/Stencil.h"            // fingerstencil: el stencil de la pintura con el dedo
#include "ViewPorts/ViewportTabs.h"   // tabs: el modo pestanias de un viewport
#include "ViewPorts/UVEditor.h"   // uvopt / uvui: el editor UV (sus opciones, sus botones)
#include "ViewPorts/UVTextureKeypad.h"
#include "WhiskUI/Propieties/PropFloat.h"
#include "ViewPorts/PaintBar.h"
#include "edit/BrushEngine.h"
#include "edit/WeightPaint.h"
#include "edit/Sculpt.h"
#include "io/EditedTexture.h"
#include "io/TextureModifiers.h"
#include "ViewPorts/TextureModifiersPanel.h"
#include "ViewPorts/PopUp/FalloffEditor.h"
#include "ViewPorts/PopUp/ColorPicker.h"
#include "ViewPorts/PopUp/RedoMeshPanel.h"   // slideuv: el panel Vertex Slide
#include "test/W3dScript.h"   // slideuv: W3dRunCommand
#include "WhiskUI/widgets/Tab.h"
#include "ViewPorts/Properties.h"    // PropsActive y los tildes de los pases (renderpases / propsolvidar)
#include "WhiskUI/Propieties/PropButton.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "WhiskUI/Propieties/PropBool.h"
#include "WhiskUI/Propieties/PropList.h"
#include "stb/stb_image.h"            // leer un PNG del render (pngpx; la implementacion esta en constructor.cpp)
#include "importers/import_obj.h"   // LoadAllPendingTextures (texturas)
#include "undo/Undo.h"               // UndoConstraintAdd / UndoModAdd (agregar)
#include "ViewPorts/Outliner.h"      // las filas (capinfo)
#include <filesystem>
#include "input/W3dClipboard.h"
#include "ViewPorts/PopUp/FileBrowser.h"   // el explorador de archivos (capinfo: sus archivos y botones)
#include "ViewPorts/PopUp/SaveAsPopup.h"   // guardarcomofijar: llenar el "Guardar como..." sin guardar
#include "ViewPorts/Timeline.h"      // la linea de tiempo (tl, tlframes)
#include "ViewPorts/Properties.h"    // las tarjetas y filas (capinfo)
#include "ViewPorts/PopUp/NumPad.h"  // NumPadKeyCenter (capinfo)
#include "ViewPorts/IDE.h"
#include "ViewPorts/LayoutInput.h"   // LayoutKey (tecladotocar: el OK del QWERTY)
#include "WhiskUI/draw/icons.h"     // IconIndex (dedotoque boton <icono>)
#include "WhiskUI/widgets/Tab.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#ifdef _MSC_VER   // (ffprobe de mediapistas / videocuadros: en Visual C++ popen se llama _popen)
#define popen  _popen
#define pclose _pclose
#endif
extern int OutlinerObjectRow(Object* o);   // Outliner.cpp: la fila visible de un objeto en la escena (-1)
extern int OutlinerYOfRow(int row);        // Outliner.cpp: su Y desde arriba del arbol (con los cortes del constructor)

extern ViewportBase* rootViewport;
extern void ControlsTick();
extern int MenuScreenW, MenuScreenH;
extern int W3dScreenHeight;
// la tecla VERDE del N95 (platform/symbian/src/Whisk3DContainer.cpp): las MISMAS funciones que llama el telefono
void LayoutCycleActiveViewport(int dir);                            // verde sola (al soltarla)
void LayoutResizeActiveViewport(int dx, int dy, float step);        // verde + flecha, una vez por cuadro
ViewportBase* LayoutDefault(int w, int h, Viewport3D** vp3dOut);    // LayoutInput.cpp: el del arranque
extern Viewport3D* Viewport3DActive;
extern bool LShiftPressed, LAltPressed, LCtrlPressed;   // controls.cpp (los modificadores que mira el viewport 3D)
void LayoutRenderMenu(int w, int h);
void SetGlobalScale(int scale);        // ViewPorts.cpp: re-deriva las metricas *GS   // LayoutInput.cpp: los desplegables y popups (van encima de todo)

namespace {
    // la ultima posicion de cada puntero: SDL manda el desplazamiento (xrel/yrel) en cada movimiento, y el
    // arrastre del boton de la esquina redimensiona con ESO, no con la posicion
    int gMouseX = 0, gMouseY = 0;
    Uint32 gMouseButtons = 0;
    std::map<int, std::pair<int, int> > gFingers;   // la ultima posicion de cada dedo apoyado (por id)
    int gModeN95 = 0;   // el transform del keypad en curso (n95 transformar): 0 nada, 1 mover, 2 rotar, 3 escalar

    // UN CUADRO, como el loop del editor entre evento y evento: el hit-test de los botones usa la posicion
    // que les dejo el ultimo dibujado (sin esto, el primer click no le acertaba a la esquina: sx/sy en 0)
    void Frame() {
        if (!rootViewport) return;
        W3dPhotoTextureTick();
        // como el loop del editor (main.cpp): los keyframes se aplican al cuadro actual. Sin esto, un click en los
        // numeros de la Linea de tiempo cambiaba el cuadro pero el objeto seguia con la pose del cuadro anterior (y una
        // S despues escalaba esa pose). Solo trabaja al cambiar de cuadro
        ::ApplyAnimationObjects();   // (ObjectMode.h)
        // (como el loop: navegando una vista 3D, los paneles de la imagen guardada y solo las vistas 3D)
        const bool only3D = W3dViewCacheBegin(rootViewport, MenuScreenW, W3dScreenHeight);
        if (only3D) W3dViewCacheRender3D(rootViewport);
        else rootViewport->Render();
        W3dViewCacheEnd(MenuScreenW, W3dScreenHeight, only3D);
        LayoutRenderMenu(MenuScreenW, MenuScreenH);
#ifdef W3D_MCP
        W3dHistoryFrame();   // la grabadora de pasos (W3D_HISTORY): como en el loop del editor
#endif
    }

    bool gFirst = true;
    void Dispatch(SDL_Event& e) {
        if (gFirst) { gFirst = false; Frame(); }
        g_redraw = true;
        InputUserSDL3(e);
        Frame();
    }

    int ButtonOf(const std::string& s) {
        if (s == "right") return SDL_BUTTON_RIGHT;
        if (s == "middle") return SDL_BUTTON_MIDDLE;
        return SDL_BUTTON_LEFT;
    }

    // el editor lee la posicion del mouse de SDL (SDL_GetMouseState) al apretar un boton (SaveMousePos): el delta
    // del arrastre se mide desde ahi. Los eventos sintetizados no la tocan: se lleva el cursor de SDL a mano (en el
    // driver 'offscreen' solo cambia ese estado). Sin esto el primer movimiento de un arrastre venia desde (0, 0)
    // y la vista pegaba un salto enorme.
    void TakeCursor(int x, int y) { if (window) SDL_WarpMouseInWindow(window, (float)x, (float)y); }

    void Moved(Uint32 which, Uint32 state, int x, int y, int px, int py) {
        TakeCursor(x, y);
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEMOTION;
        e.motion.timestamp = SDL_GetTicks();
        e.motion.which = which;
        e.motion.state = state;
        e.motion.x = x; e.motion.y = y; e.motion.xrel = x - px; e.motion.yrel = y - py;
        Dispatch(e);
    }

    int gClicks = 1;   // 'mouse doble': el 2do click llega con clicks = 2 (SDL), que es lo que controls.cpp mira
    void SendButton(Uint32 which, int b, bool down, int x, int y) {
        TakeCursor(x, y);
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.timestamp = SDL_GetTicks();
        e.button.which = which;
        e.button.button = (Uint8)b;
        e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.button.clicks = (Uint8)gClicks;
        e.button.x = x; e.button.y = y;
        Dispatch(e);
    }

    void SendFinger(Uint32 type, int id, int x, int y, int px, int py) {
        int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
        if (ww <= 0 || hh <= 0) { ww = MenuScreenW; hh = MenuScreenH; }
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = type;
        e.tfinger.timestamp = SDL_GetTicks();
        e.tfinger.fingerId = (SDL_FingerID)id;
        // controls.cpp lo pasa a pixeles con el tamanio de la VENTANA: se normaliza con el mismo
        // (+0.5: que el (int) de vuelta caiga en el mismo pixel)
        e.tfinger.x = ((float)x + 0.5f) / (float)ww;  e.tfinger.y = ((float)y + 0.5f) / (float)hh;
        e.tfinger.dx = (float)(x - px) / (float)ww;   e.tfinger.dy = (float)(y - py) / (float)hh;
        e.tfinger.pressure = (type == SDL_FINGERUP) ? 0.0f : 1.0f;
        Dispatch(e);
    }

    // la rueda va al viewport bajo el cursor, y controls.cpp lo lee de SDL_GetMouseState: se lleva el
    // cursor ahi primero (en el driver 'offscreen' no hay cursor de verdad: solo cambia el estado de SDL)
    void Wheel(int steps, int x, int y) {
        if (window) SDL_WarpMouseInWindow(window, x, y);
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEWHEEL;
        e.wheel.timestamp = SDL_GetTicks();
        e.wheel.which = 0;
        e.wheel.y = steps;
        Dispatch(e);
    }

    // la misma cuenta que el harness del Outliner (W3dTestsOutliner.cpp, PointByName): el centro del NOMBRE de la fila
    void InfoRows(Outliner* o, Object* root) {
        if (!root) return;
        for (size_t i = 0; i < root->Childrens.size(); i++) {
            Object* ob = root->Childrens[i];
            const int row = OutlinerObjectRow(ob);
            if (row >= 0) {
                int prof = 0;
                for (Object* p = ob->Parent; p && p != SceneCollection; p = p->Parent) prof++;
                const int x = o->x + marginGS + o->PosX + (prof + 2) * (IconSizeGS + gapGS) + LetterWidthGS;
                const int y = o->y + borderGS + o->PosY + o->BarTopOffset() + OutlinerYOfRow(row) + (int)RowHeightGS / 2;
                const int reserve = o->scrollY ? (GlobalScale * 9 + gapGS) : 0;   // (Outliner.cpp: la barra de desplazamiento)
                const int eye = o->x + o->width - 2 * IconSizeGS - gapGS - marginGS - borderGS - reserve + IconSizeGS / 2;
                const int cam = o->x + o->width - IconSizeGS - marginGS - borderGS - reserve + IconSizeGS / 2;
                const int arrow = o->x + marginGS + o->PosX + prof * (IconSizeGS + gapGS) + IconSizeGS / 2;
                if (y >= o->y && y < o->y + o->height)
                    printf("@cap fila x=%d y=%d prof=%d ojo=%d camara=%d flecha=%d elegido=%d name=%s\n", x, y, prof, eye, cam, arrow,
                           ob->select ? 1 : 0, ob->name.c_str());
            }
            InfoRows(o, ob);
        }
    }

    void InfoObjects(Viewport3D* vp, Object* root) {
        if (!root) return;
        for (size_t i = 0; i < root->Childrens.size(); i++) {
            Object* ob = root->Childrens[i];
            float sx = 0, sy = 0;
            if (ob->getType() != ObjectType::collection && vp->ProjectPoint(ob->GetGlobalPositionBase(), sx, sy))
                printf("@cap objeto x=%d y=%d elegido=%d name=%s\n", vp->x + (int)(sx + 0.5f), vp->y + (int)(sy + 0.5f),
                       ob->select ? 1 : 0, ob->name.c_str());
            InfoObjects(vp, ob);
        }
    }

    // el nombre de una curva en las recetas -> la Interpolation del keyframe (-1 = no existe)
    int InterpByName(const std::string& q) {
        if (q == "linear") return KfLinear;
        if (q == "bezier") return KfBezier;
        if (q == "in") return KfInterpWith(KfCubic, KfEaseIn);
        if (q == "out") return KfInterpWith(KfCubic, KfEaseOut);
        if (q == "inout") return KfInterpWith(KfCubic, KfEaseInOut);
        if (q == "cuadratica") return KfQuad;                 // (Automatica: Al arrancar)
        if (q == "bounce") return KfBounce;                   // (Automatica: Al llegar)
        if (q == "elastica") return KfElastic;                // (Automatica: Al llegar)
        return -1;
    }
    void InfoLeaves(ViewportBase* n) {
        if (!n) return;
        if (!n->isLeaf()) {
            InfoLeaves(((ViewportColumn*)n)->childA);
            InfoLeaves(((ViewportColumn*)n)->childB);
            return;
        }
        n->UpdateBar();
        int bx = -1, by = -1, bw = 0, bh = 0;
        if (!n->BarButtons.empty()) {
            Button* b = n->BarButtons[0];
            bx = b->sx; by = b->sy; bw = b->width; bh = b->height;
        }
        printf("@cap vp kind=%d x=%d y=%d w=%d h=%d esquina=%d,%d,%d,%d barra=%d botones=%d activo=%d\n",
               n->ViewportKind(), n->x, n->y, n->width, n->height, bx, by, bw, bh,
               n->BarHeight(), (int)n->BarButtons.size(), n == viewPortActive ? 1 : 0);
        // el boton del menu View de la Vista 3D (en la PC es solo un icono: no se lo encuentra por el texto)
        if (n->ViewportKind() == 1) {
            Button* bv = BarRoleBtn(n->BarButtons, BR_View);
            if (bv && bv->visible) printf("@cap botonvista x=%d y=%d w=%d h=%d\n", bv->sx, bv->sy, bv->width, bv->height);
        }
        // el candado de la vista de camara (si se ve): para apuntarle con el mouse o el dedo
        if (n->ViewportKind() == 1 && ((Viewport3D*)n)->LockCameraVisible()) {
            int rx, ry, side;
            if (((Viewport3D*)n)->LockCameraRect(rx, ry, side))
                printf("@cap candado x=%d y=%d lado=%d\n", n->x + rx, n->y + ry, side);
            else if (n->ToolbarVisible()) {
                n->ToolbarUpdate();
                Button* lock = BarRoleBtn(n->ToolButtons, TBR_CameraLock);
                if (lock && lock->visible)
                    printf("@cap candado x=%d y=%d lado=%d\n", lock->sx, lock->sy, lock->width);
            }
        }
        for (size_t i = 0; i < n->BarButtons.size(); i++) {
            Button* b = n->BarButtons[i];
            printf("@cap boton kind=%d i=%d rol=%d visible=%d x=%d y=%d w=%d h=%d texto=%s\n",
                   n->ViewportKind(), (int)i, b->role, b->visible ? 1 : 0, b->sx, b->sy, b->width, b->height, b->text.c_str());
        }
        // la BARRA DE ABAJO (toolbar): Mover / Rotar / Escalar... (las ultimas acciones), la tilde y la cruz
        if (n->ToolbarVisible()) {
            n->ToolbarUpdate();
            for (size_t i = 0; i < n->ToolButtons.size(); i++) {
                Button* b = n->ToolButtons[i];
                if (!b->visible) continue;
                printf("@cap herramienta kind=%d i=%d rol=%d x=%d y=%d w=%d h=%d name=%s texto=%s\n",
                       n->ViewportKind(), (int)i, b->role, b->sx, b->sy, b->width, b->height, b->help.c_str(), b->text.c_str());
            }
        }
        // las MANIJAS del gizmo (coords de PANTALLA): 0..2 ejes X/Y/Z, 3..5 planos, 6 centro, 7 anillo de la vista, 8 libre
        if (n->ViewportKind() == 1) {
            for (int k = GizmoAxisX; k <= GizmoFree; k++) {
                float sx = 0, sy = 0;
                if (GizmoHandleInScreen((Viewport3D*)n, k, sx, sy))
                    printf("@cap gizmo manija=%d x=%d y=%d modo=%d\n", k, n->x + (int)(sx + 0.5f), n->y + (int)(sy + 0.5f), GizmoMode());
            }
        }
        // los OBJETOS en la Vista 3D: donde cae el origen de cada uno en pantalla (para apuntarles: cajas, clicks)
        if (n->ViewportKind() == 1) InfoObjects((Viewport3D*)n, SceneCollection);
        if (n->ViewportKind() == 1) {   // el cursor 3D, en pantalla
            float sx = 0, sy = 0;
            if (((Viewport3D*)n)->ProjectPoint(cursor3D.pos, sx, sy))
                printf("@cap cursor3d x=%d y=%d\n", n->x + (int)(sx + 0.5f), n->y + (int)(sy + 0.5f));
        }
        // la LINEA DE TIEMPO: el panel de filas (Summary / objeto / canales), donde cae cada fila y cada keyframe (en el
        // dope sheet, sobre la fila; en el editor de curvas, sobre su curva) y la barra de numeros (para cambiar de
        // cuadro con un click). Para filmarla con el mouse: elegir un keyframe, una curva, borrar una fila
        if (n->ViewportKind() == 5) {
            Timeline* tl = (Timeline*)n;
            tl->BuildDopeRows();
            const bool curves = (tl->mode == Timeline::TL_MODE_CURVES);
            printf("@cap tlpanel x=%d y=%d w=%d ojo=%d curvas=%d numeros=%d f1=%d f11=%d\n", n->x, n->y + tl->stripY, tl->panelW,
                   n->x + tl->DopeEyeX(), curves ? 1 : 0, n->y + tl->numY + tl->barH2 / 2,
                   n->x + (int)(tl->FrameToX(1.0f) + 0.5f), n->x + (int)(tl->FrameToX(11.0f) + 0.5f));
            const int rh = tl->rowH > 0 ? tl->rowH : 1;
            for (size_t r = 0; r < tl->dopeRows.size(); r++) {
                const Timeline::DopeRow& d = tl->dopeRows[r];
                const int ry = n->y + tl->stripY + tl->PosY + (int)r * rh + rh / 2;
                printf("@cap tlfila r=%d y=%d tipo=%d prop=%d comp=%d name=%s\n", (int)r, ry, d.type, d.propId, d.compId,
                       d.name.c_str());
                const AnimProperty* ap = (curves && d.propId >= 0) ? tl->RowCurve(d, false) : NULL;
                for (size_t k = 0; k < d.keys.size(); k++) {
                    const int f = d.keys[k];
                    const int ky = ap ? n->y + (int)(tl->ValueToY(ap->Eval(f, 0.0f)) + 0.5f) : ry;
                    printf("@cap tlkey r=%d f=%d x=%d y=%d\n", (int)r, f, n->x + (int)(tl->FrameToX((float)f) + 0.5f), ky);
                }
            }
        }
        // las FILAS del Outliner (la vista Escena): donde cae el nombre de cada objeto que se ve
        if (n->ViewportKind() == 2 && ((Outliner*)n)->view == OUT_VIEW_SCENE) InfoRows((Outliner*)n, SceneCollection);
        // PROPIEDADES: las pestanias, las tarjetas (su titulo) y las filas, con el centro del valor y del rombo.
        // El MISMO recorrido que Properties::ClickIn (si no, un click del harness cae en otra fila).
        if (n->ViewportKind() == 3) {
            Properties* P = (Properties*)n;
            for (size_t i = 0; i < P->BarTabs.size(); i++) {
                Tab* t = P->BarTabs[i];
                if (t->visible) printf("@cap pestania i=%d x=%d y=%d w=%d h=%d activa=%d\n", (int)i, t->sx, t->sy, t->width, t->height, t->active ? 1 : 0);
            }
            int yCursor = P->y + P->BarTopOffset() + P->PosY + borderGS + RowHeightGS + gapGS;
            for (size_t i = 0; i < P->GroupProperties.size(); i++) {
                GroupPropertie* g = P->GroupProperties[i];
                if (!g->visible) continue;
                const int hCab = borderGS + RowHeightGS + gapGS;
                const int x0 = P->x + P->PosX + borderGS;
                printf("@cap tarjeta i=%d x=%d y=%d w=%d h=%d abierta=%d titulo=%s\n", (int)i, x0, yCursor, g->width, hCab, g->open ? 1 : 0, g->name.c_str());
                if (g->open) {
                    int yRow = yCursor + hCab;
                    const int xRight = P->x + P->PosX + borderGS * 2 + g->width - bordersGS;
                    for (size_t j = 0; j < g->properties.size(); j++) {
                        PropertieBase* prop = g->properties[j];
                        const int hRow = g->ResizeRow(prop);
                        if (hRow > 0) {
                            const int endValue   = xRight - (g->keyBtnCol > 0 ? g->keyBtnCol : 0);
                            const int startValue = x0 + g->colLabel;
                            const int rx = (prop->AnimProp() >= 0 && g->keyBtnCol > 0) ? xRight - g->keyBtnCol / 2 : -1;
                            printf("@cap prop g=%d j=%d y=%d h=%d tipo=%d valor=%d rombo=%d name=%s\n", (int)i, (int)j, yRow + hRow / 2, hRow,
                                   (int)prop->GetType(), (startValue + endValue) / 2, rx, prop->name.c_str());
                        }
                        yRow += hRow;
                    }
                }
                yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
            }
            // el OJO de cada script de la lista (tarjeta Control): donde tocar para prenderlo / apagarlo
            if (ActiveObj && ActiveObj->scriptData) {
                for (size_t f = 0; f < ActiveObj->scriptData->scripts.size(); f++) {
                    int ox, oy;
                    if (PropsEyeScriptCenter(P, (int)f, &ox, &oy))
                        printf("@cap ojoscript fila=%d x=%d y=%d apagado=%d\n", (int)f, ox, oy,
                               ActiveObj->scriptData->scripts[f].off ? 1 : 0);
                }
            }
        }
    }

    void InfoMenu(PopupMenu* m, int level) {
        if (!m || !m->open) return;
        printf("@cap menu nivel=%d x=%d y=%d w=%d h=%d filas=%d scroll=%d sel=%d titulo=%s\n",
               level, m->x, m->y, m->width, m->height, (int)m->items.size(), m->scroll, m->selectIndex, m->title.c_str());
        const int row = RowHeightGS + gapGS;
        const int oy = m->title.empty() ? 0 : row;
        const int visible = m->VisibleRows();
        for (int i = 0; i < (int)m->items.size(); i++) {
            const int v = i - m->scroll;
            if (v < 0 || v >= visible) continue;
            const int cy = m->y + borderGS + oy + v * row + RowHeightGS / 2;
            printf("@cap item nivel=%d i=%d id=%d cx=%d cy=%d texto=%s\n",
                   level, i, m->items[i]->id, m->x + m->width / 2, cy, m->items[i]->text.c_str());
        }
        if (m->openSubmenu) InfoMenu(m->openSubmenu, level + 1);
    }
}

// ============================================================================================================
//  CONTROLES de las pruebas de regresion de lo BASICO (tools/pruebas/prueba_basicos_tutoriales.w3s). Se comprueba el mismo resultado al ejecutar los flujos de los tutoriales en cada plataforma.
//  Cada error se prueba por la MISMA puerta que usa la persona (clicks, teclas, dedos), no por la funcion de adentro.
// ============================================================================================================
namespace {
    ViewportBase* TypeLeaf(ViewportBase* n, int kind) {
        if (!n) return NULL;
        if (!n->isLeaf()) {
            ViewportBase* a = TypeLeaf(((ViewportColumn*)n)->childA, kind);
            return a ? a : TypeLeaf(((ViewportColumn*)n)->childB, kind);
        }
        return n->ViewportKind() == kind ? n : NULL;
    }
    void ClickIn(int x, int y, int clicks) {
        if (x != gMouseX || y != gMouseY) Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
        gMouseX = x; gMouseY = y;
        for (int k = 1; k <= clicks; k++) {
            gClicks = k;
            SendButton(0, SDL_BUTTON_LEFT, true, x, y);
            SendButton(0, SDL_BUTTON_LEFT, false, x, y);
        }
        gClicks = 1;
    }
    void KeyEv(SDL_Keycode k, bool down, Uint16 mod) {
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.timestamp = SDL_GetTicks();
        e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.sym = k;
        e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
        e.key.keysym.mod = mod;
        Dispatch(e);
    }
    // como una persona en un teclado: Shift apretado para las mayusculas, la tecla, la letra (TEXTINPUT) y soltar
    void Write(const std::string& s) {
        for (size_t i = 0; i < s.size(); i++) {
            const char ch = s[i];
            const bool caps = (ch >= 'A' && ch <= 'Z');
            const char low = caps ? (char)(ch - 'A' + 'a') : ch;
            if (caps) KeyEv(SDLK_LSHIFT, true, KMOD_LSHIFT);
            KeyEv((SDL_Keycode)low, true, caps ? KMOD_LSHIFT : 0);
            SDL_Event t; memset(&t, 0, sizeof(t)); t.type = SDL_TEXTINPUT; t.text.timestamp = SDL_GetTicks();
            t.text.text[0] = ch; Dispatch(t);
            KeyEv((SDL_Keycode)low, false, caps ? KMOD_LSHIFT : 0);
            if (caps) KeyEv(SDLK_LSHIFT, false, 0);
        }
    }
    std::string Rest(std::istringstream& ss) {
        std::string r; std::getline(ss, r);
        const size_t p = r.find_first_not_of(" \t");
        return p == std::string::npos ? std::string() : r.substr(p);
    }
    // la fila de Propiedades llamada 'nombre' (ya traducido): el centro de su valor. El MISMO recorrido que capinfo
    // y que Properties::ClickIn. false = no esta, o esta fuera de la pantalla
    // las filas que se ven en Propiedades (para el mensaje de una fila que no esta: que hay en su lugar)
    std::string VisibleRows() {
        Properties* P = (Properties*)TypeLeaf(rootViewport, 3);
        if (!P) return " (no hay panel de Propiedades)";
        std::string r = " (se ven:";
        for (size_t i = 0; i < P->GroupProperties.size(); i++) {
            GroupPropertie* g = P->GroupProperties[i];
            if (!g->visible) continue;
            r += " [" + g->name + "]";
            if (!g->open) { r += " cerrada"; continue; }
            for (size_t j = 0; j < g->properties.size(); j++)
                if (g->ResizeRow(g->properties[j]) > 0) r += " '" + g->properties[j]->name + "'";
        }
        return r + ")";
    }
    bool RowProperties(const std::string& name, int& x, int& y, PropertieBase** out) {
        Properties* P = (Properties*)TypeLeaf(rootViewport, 3);
        if (!P) return false;
        int yCursor = P->y + P->BarTopOffset() + P->PosY + borderGS + RowHeightGS + gapGS;
        for (size_t i = 0; i < P->GroupProperties.size(); i++) {
            GroupPropertie* g = P->GroupProperties[i];
            if (!g->visible) continue;
            const int hCab = borderGS + RowHeightGS + gapGS;
            const int x0 = P->x + P->PosX + borderGS;
            // Existing scripts address the original shader by bare row name. Both cards have a Shader row.
            const bool searchCard = g != P->propBakedCard || name == P->propBakedMaterial->name ||
                                    name.find(" / ") != std::string::npos;
            if (g->open && searchCard) {
                int yRow = yCursor + hCab;
                const int xRight = P->x + P->PosX + borderGS * 2 + g->width - bordersGS;
                for (size_t j = 0; j < g->properties.size(); j++) {
                    PropertieBase* prop = g->properties[j];
                    const int hRow = g->ResizeRow(prop);
                    if (hRow > 0 && prop->GetType() == PropertyType::Button) {
                        PropButton* row = static_cast<PropButton*>(prop);
                        for (int k = 0; k < row->nExtras; ++k) {
                            Button* extra = row->extras[k];
                            const std::string label = prop->name + " | " + T(extra->help.c_str());
                            if (!extra->visible || (name != label && name != g->name + " / " + label)) continue;
                            x = P->x + P->PosX + borderGS*2 + row->ExtraX(k) + extra->width/2;
                            y = yRow + RowHeightGS/2;
                            if (out) *out = prop;
                            return y >= P->y && y < P->y + P->height;
                        }
                    }
                    if (hRow > 0 && prop->GetType() == PropertyType::List) {
                        PropListMeshParts* list = static_cast<PropListMeshParts*>(prop);
                        if (list->buttonsSide) for (int k = 0; k < list->SideCount(); k++) {
                            Button* button = list->sideBtn[k];
                            const std::string label = T(button->help.c_str());
                            if (name != prop->name + " | " + label && !(k == 3 && name == label)) continue;
                            x = P->x + P->PosX + borderGS * 2 + list->SideButtonX(button->width) + button->width / 2;
                            y = yRow - GlobalScale + k * (button->height + gapGS) + button->height / 2;
                            if (out) *out = prop;
                            return y >= P->y && y < P->y + P->height;
                        }
                        if (prop->name == name && list->ListCount() > 0) {
                            int row = list->selectIndex;
                            if (row < list->scrollRow || row >= list->scrollRow + list->RowsHeight()) row = list->scrollRow;
                            x = P->x + P->PosX + borderGS * 2 + list->RowsXOffset() + list->width / 2;
                            y = yRow + borderGS + (row - list->scrollRow) * (RowHeightGS + gapGS) + RowHeightGS / 2;
                            if (out) *out = prop;
                            return y >= P->y && y < P->y + P->height;
                        }
                    }
                    if (hRow > 0 && (prop->name == name || g->name + " / " + prop->name == name)) {
                        const int endValue = xRight - (g->keyBtnCol > 0 ? g->keyBtnCol : 0);
                        x = (x0 + g->colLabel + endValue) / 2; y = yRow + hRow / 2;
                        if (out) *out = prop;
                        return y >= P->y && y < P->y + P->height;
                    }
                    yRow += hRow;
                }
            }
            yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
        }
        return false;
    }
    bool RowOutlinerOf(Outliner* o, Object* root, const std::string& name, int& x, int& y) {
        if (!root) return false;
        for (size_t i = 0; i < root->Childrens.size(); i++) {
            Object* ob = root->Childrens[i];
            const int row = OutlinerObjectRow(ob);
            if (row >= 0 && ob->name == name) {
                int prof = 0;
                for (Object* p = ob->Parent; p && p != SceneCollection; p = p->Parent) prof++;
                x = o->x + marginGS + o->PosX + (prof + 2) * (IconSizeGS + gapGS) + LetterWidthGS;
                y = o->y + borderGS + o->PosY + o->BarTopOffset() + OutlinerYOfRow(row) + (int)RowHeightGS / 2;
                return true;
            }
            if (RowOutlinerOf(o, ob, name, x, y)) return true;
        }
        return false;
    }
    Mesh* MeshCall(const std::string& name) {
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        return (o && o->getType() == ObjectType::mesh) ? (Mesh*)o : NULL;
    }

    bool TestKeyboardRepeat(std::string& err) {
        IDE* ide = (IDE*)TypeLeaf(rootViewport, 8);
        if (!ide || PopUpActive) { err = "keyboardrepeat: hace falta un IDE sin popup"; return false; }
        // El reloj arranca cerca de la vuelta del contador. Un tick por milisegundo
        // permite medir la aceleracion sin depender de los FPS de la maquina.
        static unsigned now;
        now = ~0u - 200;
        W3dSetClock([]() { return now; });
        auto advance = [](int ms) { while (ms-- > 0) { ++now; KeyboardPad::RepeatTick(); } };
        auto finger = [](bool down, int x, int y) {
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, down, x, y);
            SendFinger(down ? SDL_FINGERDOWN : SDL_FINGERUP, 1, x, y, x, y);
        };
        auto check = [&](bool ok, const char* detail) {
            printf("      [keyboardrepeat] %s %s\n", detail, ok ? "OK" : "ERROR");
            if (!ok && err.empty()) err = detail;
        };
        const int last = MenuScreenH - borderGS - gapGS - RowHeightGS;
        const int above = last - 2 * RowHeightGS - gapGS;
        const int left = MenuScreenW * 68 / 100, right = MenuScreenW * 77 / 100, del = MenuScreenW * 93 / 100;
        static TextField field;
        field.numeric = true;
        field.SetText("12345");
        TextFieldFocus(&field);
        NumPadOpenField("Test");
        int x = 0, y = 0;
        check(NumPadKeyCenter("DEL", x, y), "tecla DEL en el teclado numerico");
        SendButton(0, SDL_BUTTON_LEFT, true, x, y);
        now += 400;
        ControlsTick();
        SendButton(0, SDL_BUTTON_LEFT, false, x, y);
        advance(800);
        check(field.text == "123", "borrar con el mouse en el teclado numerico");
        PopUpActive->Close();

        field.numeric = false;
        field.SetText(std::string(160, 'a') + "ñ");
        TextFieldFocus(&field);
        QwertyOpen();
        finger(true, del, above);
        advance(399);
        check(field.text == std::string(160, 'a') && KeyboardPad::RepeatWait(200) == 1, "un toque borra una letra UTF-8");
        advance(500);
        int slow = 160 - field.caret;
        advance(2000);
        int start = field.caret;
        advance(500);
        int fast = start - field.caret;
        printf("      [keyboardrepeat] acciones en 500 ms al inicio y al final: %d y %d\n", slow, fast);
        check(slow > 1 && fast > slow * 2, "el borrado acelera");
        finger(false, del, above);
        start = field.caret;
        advance(700);
        check(field.caret == start, "soltar detiene el borrado");
        finger(true, del, above);
        advance(399);
        check(field.caret == start - 1, "la segunda pulsacion vuelve a empezar despacio");
        SendFinger(SDL_FINGERMOTION, 1, left, last, del, above);
        advance(600);
        check(field.caret == start - 1, "salir de la tecla cancela");
        finger(false, left, last);
        finger(true, left, last);
        advance(400);
        finger(false, left, last);
        check(field.caret == start - 3, "izquierda en campo de texto");
        finger(true, right, last);
        advance(400);
        finger(false, right, last);
        check(field.caret == start - 1, "derecha en campo de texto");
        finger(true, del, above);
        SDL_Event lost = {};
        lost.type = SDL_WINDOWEVENT;
        lost.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
        Dispatch(lost);
        advance(600);
        finger(false, del, above);
        check(field.caret == start - 2, "perder el foco cancela");
        const int q = MenuScreenW / 20, first = above - 2 * (2 * RowHeightGS + gapGS);
        finger(true, q, first);
        advance(1000);
        finger(false, q, first);
        check(field.caret == start - 1, "una letra no se repite");
        PopUpActive->Close();

        ide->SetText("ab\nñ");
        ide->CursorA(1, 2, false);
        QwertyOpenIDE(ide);
        finger(true, left, last);
        advance(400);
        finger(false, left, last);
        check(ide->curLin == 0 && ide->curCol == 2, "izquierda cruza de linea");
        finger(true, right, last);
        advance(400);
        finger(false, right, last);
        check(ide->curLin == 1 && ide->curCol == 2, "derecha cruza de linea");
        finger(true, del, above);
        advance(400);
        finger(false, del, above);
        check(ide->GetText() == "ab", "borrar une las lineas del IDE");
        ide->UndoText();
        check(ide->GetText() == "ab\nñ", "el borrado seguido se deshace junto");
        PopUpActive->Close();
        W3dSetClock([]() -> unsigned { return SDL_GetTicks(); });
        return err.empty();
    }
}

bool W3dCapturesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "mouse") {
        std::string that, which; int x = 0, y = 0; ss >> that >> x >> y >> which;
        const int b = ButtonOf(which);
        if (that == "move") {
            Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
        } else if (that == "down" || that == "up") {
            if (x != gMouseX || y != gMouseY) Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
            const bool down = (that == "down");
            if (down) gMouseButtons |= SDL_BUTTON(b); else gMouseButtons &= ~SDL_BUTTON(b);
            SendButton(0, b, down, x, y);
        } else if (that == "double") {   // doble click: dos clicks seguidos, el segundo con clicks = 2
            if (x != gMouseX || y != gMouseY) Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
            for (int k = 1; k <= 2; k++) {
                gClicks = k;
                gMouseButtons |= SDL_BUTTON(b); SendButton(0, b, true, x, y);
                gMouseButtons &= ~SDL_BUTTON(b); SendButton(0, b, false, x, y);
            }
            gClicks = 1;
        } else { err = "mouse: uso: mouse down|move|up|doble <x> <y> [izq|medio|der]"; return false; }
        gMouseX = x; gMouseY = y;
        return true;
    }
    // 'eyescript <fila>': un click de verdad en el OJO de ese script (la lista de la tarjeta Control, en Propiedades)
    // 'scriptoff <fila> 0|1': el script de esa fila del objeto activo esta apagado (1) o prendido (0)
    // 'saveasfill <nombre> <interno 0|1>': llena el "Guardar como..." abierto (el nombre y la casilla "Dentro del
    // .w3d") SIN guardar: para la captura del formulario (guardarcomo, en W3dScript.cpp, lo llena y guarda)
    if (cmd == "saveasfill") {
        std::string name; int internal = -1; ss >> name >> internal;
        if (!SaveAsOpen()) { err = "saveasfill: el formulario no esta abierto"; return false; }
        SaveAsSet(name, internal, std::string(), std::string());
        g_redraw = true; Frame();
        return true;
    }
    // 'scriptadd': el boton Aniadir de la tarjeta Control (objeto activo): abre su menu (los scripts del proyecto y
    // "Cargar .lua..."); despues se elige con menuelegir <nombre>
    if (cmd == "scriptadd") {
        if (!ActiveObj) { err = "scriptadd: no hay objeto activo"; return false; }
        extern void _ScriptAddFwd(); _ScriptAddFwd();
        g_redraw = true; Frame();
        return true;
    }
    if (cmd == "eyescript" || cmd == "scriptoff") {
        int row = -1, expected = -1; ss >> row >> expected;
        if (!ActiveObj || !ActiveObj->scriptData || row < 0 || row >= (int)ActiveObj->scriptData->scripts.size()) {
            err = cmd + ": el objeto activo no tiene el script " + std::to_string(row); return false;
        }
        if (cmd == "scriptoff") {
            const int ap = ActiveObj->scriptData->scripts[row].off ? 1 : 0;
            printf("      [scriptapagado] fila %d: %s\n", row, ap ? "APAGADO" : "on");
            if (expected >= 0 && ap != expected) { err = "scriptoff: se esperaba " + std::to_string(expected); return false; }
            return true;
        }
        Properties* P = NULL;
        struct VK { static ViewportBase* Find(ViewportBase* n) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == 3 ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA); if (a) return a; return Find(((ViewportColumn*)n)->childB); } };
        P = (Properties*)VK::Find(rootViewport);
        int x = 0, y = 0;
        if (!P || !PropsEyeScriptCenter(P, row, &x, &y)) { err = "eyescript: no se ve el ojo de la fila " + std::to_string(row); return false; }
        Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
        gMouseButtons |= SDL_BUTTON(1); SendButton(0, 1, true, x, y);
        gMouseButtons &= ~SDL_BUTTON(1); SendButton(0, 1, false, x, y);
        gMouseX = x; gMouseY = y;
        return true;
    }
    // 'help [texto en ingles]': el cartelito de ayuda (Button::ayuda, el que muestra W3dHelpRender despues de un
    // momento quieto) de lo que esta bajo el mouse en Propiedades; con texto, falla si no es ese. (El cartelito en si no
    // sale en las capturas: el harness no dibuja la capa de los avisos)
    if (cmd == "help") {
        std::string expected; std::getline(ss, expected);
        const size_t p0 = expected.find_first_not_of(" \t"); expected = (p0 == std::string::npos) ? "" : expected.substr(p0);
        struct VK { static ViewportBase* Find(ViewportBase* n) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == 3 ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA); if (a) return a; return Find(((ViewportColumn*)n)->childB); } };
        Properties* P = (Properties*)VK::Find(rootViewport);
        Button* b = P ? PropsHelpIn(P, gMouseX, gMouseY) : NULL;
        const std::string has = b ? b->help : std::string();
        printf("      [ayuda] (%d, %d): '%s'\n", gMouseX, gMouseY, has.c_str());
        if (!expected.empty() && has != expected) { err = "help: se esperaba '" + expected + "'"; return false; }
        return true;
    }
    // 'tbtap <rol>': un toque con el DEDO en el boton de la barra de herramientas de la Vista 3D que tenga ese rol
    // (accept, cancel, individual, boundary, outset, depth, segless, segmore, vertices): el tilde, la cruz y las
    // opciones de la operacion en curso, por el mismo camino que un dedo de verdad
    if (cmd == "tbtap") {
        std::string r; ss >> r;
        const int role = r == "pivot" ? TBR_Pivot : r == "orbit" ? TBR_Orbit : r == "axisx" ? TBR_AxisX :
                         r == "accept" ? TBR_Accept : r == "cancel" ? TBR_Cancel : r == "individual" ? TBR_InsetIndividual :
                         r == "boundary" ? TBR_InsetBoundary : r == "outset" ? TBR_InsetOutset : r == "depth" ? TBR_InsetDepth :
                         r == "segless" ? TBR_BevelSegLess : r == "segmore" ? TBR_BevelSegMore : r == "vertices" ? TBR_BevelVertices : -1;
        Viewport3D* v3 = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (role < 0 || !v3) { err = "tbtap: uso: tbtap pivot|orbit|axisx|accept|cancel|individual|boundary|outset|depth|segless|segmore|vertices"; return false; }
        Frame();   // (la barra se arma al dibujar)
        Button* b = BarRoleBtn(v3->ToolButtons, role);
        if (!b || !b->visible) { err = "tbtap: el boton '" + r + "' no esta en la barra"; return false; }
        const int x = b->sx + b->width / 2, y = b->sy + b->height / 2;
        Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y);
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);  SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x, y); SendFinger(SDL_FINGERUP, 1, x, y, x, y);
        Frame();
        return true;
    }
    if (cmd == "finger") {
        std::string that; int x = -1, y = -1, id = 1; ss >> that >> x >> y; if (!(ss >> id)) id = 1;
        // 'finger up' sin lugar: donde esta ese dedo (el que apoyo 'propfinger', por ejemplo)
        if (x < 0 && y < 0 && that == "up" && gFingers.count(id)) { x = gFingers[id].first; y = gFingers[id].second; }
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        // el orden de SDL: primero el mouse sintetizado (which = SDL_TOUCH_MOUSEID), despues el del dedo. SDL
        // sintetiza el mouse solo con el PRIMER dedo (id 1): los demas (dos dedos = zoom y paneo) son solo dedo
        const bool first = (id == 1);
        std::map<int, std::pair<int, int> >::iterator ant = gFingers.find(id);
        const int px = (ant != gFingers.end()) ? ant->second.first : x;
        const int py = (ant != gFingers.end()) ? ant->second.second : y;
        if (that == "down") {
            if (first) { Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y); SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y); }
            SendFinger(SDL_FINGERDOWN, id, x, y, x, y);
        } else if (that == "move") {
            if (first) Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x, y, px, py);
            SendFinger(SDL_FINGERMOTION, id, x, y, px, py);
        } else if (that == "up") {
            if (first) SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x, y);
            SendFinger(SDL_FINGERUP, id, x, y, px, py);
        } else { err = "finger: uso: finger down|move|up <x> <y> [id]"; return false; }
        if (that == "up") gFingers.erase(id); else gFingers[id] = std::make_pair(x, y);
        return true;
    }
    // 'fingertouch esquina <tipo>' / 'fingertouch item <opcion en ingles>': un TOQUE con el dedo (bajar y levantar, como
    // 'finger') en el boton de la esquina del primer viewport de ese tipo, o en una opcion del menu abierto
    // 'menuadd <x> <y>': abre el menu Anadir (el MISMO de la barra del 3D) en ese lugar, como Shift+A
    if (cmd == "menuadd") {
        int x = 0, y = 0; ss >> x >> y;
        extern void LayoutMenuAdd(int, int); LayoutMenuAdd(x, y);
        extern PopupMenu* OpenMenu;
        printf("      [menuadd] abierto en (%d, %d) ancho %d (pantalla %d)\n", OpenMenu ? OpenMenu->x : -1,
               OpenMenu ? OpenMenu->y : -1, OpenMenu ? OpenMenu->width : -1, MenuScreenW);
        g_redraw = true; Frame();
        return true;
    }
    if (cmd == "fingertouch") {
        std::string that; ss >> that;
        int x = -1, y = -1;
        if (that == "corner") {
            int kind = 0; ss >> kind;
            ViewportBase* v = TypeLeaf(rootViewport, kind);
            if (v) { v->UpdateBar(); if (!v->BarButtons.empty()) { Button* b = v->BarButtons[0]; x = b->sx + b->width / 2; y = b->sy + b->height / 2; } }
            if (x < 0) { err = "fingertouch: no hay un viewport de tipo " + std::to_string(kind) + " con su esquina"; return false; }
        } else if (that == "button") {   // 'fingertouch boton <icono> [tipo]': el boton de la barra con ese icono ("mas" = Anadir)
            std::string ic; int kind = 1; ss >> ic; if (!(ss >> kind)) kind = 1;
            ViewportBase* v = TypeLeaf(rootViewport, kind);
            const int idx = IconIndex(ic.c_str());
            if (v) { v->UpdateBar();
                     for (size_t i = 0; i < v->BarButtons.size() && x < 0; i++)
                         if (v->BarButtons[i] && v->BarButtons[i]->icon == idx) { Button* b = v->BarButtons[i]; x = b->sx + b->width / 2; y = b->sy + b->height / 2; } }
            if (x < 0) { err = "fingertouch: no hay un boton '" + ic + "' en la barra del viewport de tipo " + std::to_string(kind); return false; }
        } else if (that == "item" || that == "itemleft" || that == "subitem") {   // itemizq: sobre el TEXTO (a la izquierda), como
            const std::string t = T(Rest(ss).c_str());                         // el dedo de verdad; subitem: en el submenu
            extern PopupMenu* OpenMenu;                                        // abierto mas hondo
            PopupMenu* m = (OpenMenu && OpenMenu->open) ? OpenMenu : NULL;
            if (that == "subitem") while (m && m->openSubmenu && m->openSubmenu->open) m = m->openSubmenu;
            const int row = RowHeightGS + gapGS;
            if (m) for (int i = 0; i < (int)m->items.size(); i++) {
                const int v = i - m->scroll;
                if (m->items[i]->text != t || v < 0 || v >= m->VisibleRows()) continue;
                x = (that == "itemleft") ? m->x + IconSizeGS * 3 : m->x + m->width / 2;
                y = m->y + borderGS + (m->title.empty() ? 0 : row) + v * row + RowHeightGS / 2;
            }
            if (x < 0) { err = "fingertouch: el menu abierto no tiene '" + t + "' a la vista"; return false; }
        } else { err = "fingertouch: uso: fingertouch esquina <tipo> | dedotoque boton <icono> [tipo] | dedotoque item|itemizq <opcion>"; return false; }
        printf("      [dedotoque] %s en (%d, %d)\n", that.c_str(), x, y);
        Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y); SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
        SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
        Frame();   // (un toque de verdad dura algunos cuadros: el editor dibuja con el dedo apoyado)
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x, y);
        SendFinger(SDL_FINGERUP, 1, x, y, x, y);
        gFingers.erase(1);
        g_redraw = true; Frame();
        return true;
    }
    // 'vptype <tipo> <id>': el primer viewport de ese tipo pasa a ser otro, por la misma puerta que el menu de tipos (ids
    // del menu: 0 Vista 3D, 1 Outliner, 2 Propiedades, 3 Editor UV, 4 Linea de tiempo, 5 2D, 6 Consola, 7 IDE, 8 Biblioteca)
    if (cmd == "vptype") {
        int kind = 0, id = 0; ss >> kind >> id;
        ViewportBase* v = TypeLeaf(rootViewport, kind);
        if (!v) { err = "vptype: no hay un viewport de tipo " + std::to_string(kind); return false; }
        extern void LayoutChangeViewportType(ViewportBase* v, int aId);
        LayoutChangeViewportType(v, id);
        g_redraw = true; Frame();
        return true;
    }
    // 'root <tipo>': el viewport que ocupa toda la ventana es de ese tipo (1 = 3D, 5 = linea de tiempo...; 0 = el layout
    // entero, sin nada maximizado)
    if (cmd == "root") {
        int kind = 0; ss >> kind;
        const int has = (rootViewport && rootViewport->isLeaf()) ? rootViewport->ViewportKind() : 0;
        printf("      [raiz] %d\n", has);
        if (has != kind) { err = "root: es de tipo " + std::to_string(has) + ", se esperaba " + std::to_string(kind); return false; }
        return true;
    }
    // las teclas modificadoras MANTENIDAS mientras se usa el mouse: 'mod shift', 'mod alt shift', 'mod' (ninguna).
    // El viewport 3D las lee del estado de SDL (Shift + boton del medio = desplazar; Alt + izquierdo = orbitar), que
    // los eventos de tecla sintetizados no tocan
    if (cmd == "mod") {
        int m = KMOD_NONE; bool shift = false, alt = false, ctrl = false; std::string t;
        while (ss >> t) {
            if (t == "shift") { m |= KMOD_LSHIFT; shift = true; }
            else if (t == "alt") { m |= KMOD_LALT; alt = true; }
            else if (t == "ctrl") { m |= KMOD_LCTRL; ctrl = true; }
            else { err = "mod: uso: mod [shift] [alt] [ctrl]  (sin nada: ninguna)"; return false; }
        }
        SDL_SetModState((SDL_Keymod)m);
        LShiftPressed = shift; LAltPressed = alt; LCtrlPressed = ctrl;   // (Ctrl + A mira LCtrlPressed)
        return true;
    }
    if (cmd == "wheel") {
        int steps = 0, x = gMouseX, y = gMouseY; ss >> steps >> x >> y;
        if (steps == 0) { err = "wheel: uso: wheel <pasos> <x> <y> (positivo = arriba)"; return false; }
        Wheel(steps, x, y);
        return true;
    }
    if (cmd == "key") {
        std::string name, as; ss >> name >> as;
        for (size_t i = 0; i < name.size(); i++) if (name[i] == '_') name[i] = ' ';   // "Keypad_7" = "Keypad 7"
        const SDL_Keycode k = SDL_GetKeyFromName(name.c_str());
        if (k == SDLK_UNKNOWN) { err = "key: SDL no conoce '" + name + "'"; return false; }
        // 'repeat' = la REPETICION de una tecla mantenida (otro keydown con repeat=1, sin soltarla): la Z mantenida abre el
        // menu de los modos de vista
        const bool rep = (as == "repeat");
        for (int step = 0; step < 2; step++) {
            const bool down = (step == 0);
            if ((as == "down" && !down) || (as == "up" && down) || (rep && !down)) continue;
            SDL_Event e; memset(&e, 0, sizeof(e));
            e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
            e.key.timestamp = SDL_GetTicks();
            e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
            e.key.repeat = rep ? 1 : 0;
            e.key.keysym.sym = k;
            e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
            e.key.keysym.mod = (Uint16)SDL_GetModState();   // los que dejo 'mod' (Ctrl + A = 'mod ctrl' y 'key a')
            Dispatch(e);
        }
        return true;
    }
    if (cmd == "drawframe") { Frame(); return true; }
    // 'modemenu <objeto|edicion|pose|vertices|pesos|textura>': el modo del objeto activo, por la MISMA puerta que el menu
    // del boton de modo (LayoutModePick). El 'mode' de las pruebas no tiene el Modo Pose.
    if (cmd == "modemenu") {
        std::string q; ss >> q;
        const int m = (q == "object") ? ObjectMode : (q == "edit") ? EditMode : (q == "pose") ? PoseMode :
                      (q == "vertices") ? VertexPaint : (q == "weights") ? WeightPaint : (q == "texture") ? TexturePaint : -1;
        if (m < 0) { err = "modemenu: objeto|edicion|pose|vertices|pesos|textura"; return false; }
        extern void LayoutModePick(int mode); LayoutModePick(m);
        if (InteractionMode != m) { err = "modemenu: el objeto activo no tiene ese modo"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'outliner n95 mover|visible|render': las teclas 1 / 2 / 3 del N95 con el Outliner activo (las MISMAS llamadas que
    // platform/symbian/src/w3dlayout.cpp: W3dOutlinerMoveToggle / ToggleVisible / ToggleRender).
    // 'outliner tecla <Up|Down|Left|Right|Enter|Cancel>': una tecla del N95 al panel activo (LayoutKeyPanelActive).
    if (cmd == "outliner") {
        std::string that, which; ss >> that >> which;
        if (!viewPortActive || !viewPortActive->isLeaf() || viewPortActive->ViewportKind() != 2) { err = "outliner: el viewport activo no es un Outliner"; return false; }
        Outliner* out = (Outliner*)viewPortActive;
        if (that == "n95") {
            if (which == "move") {
                if (out->ModeMove()) out->MoveConfirm();
                else if (out->movingRec) out->MoveRecConfirm();
                else out->MoveStart();
            } else if (which == "visible") { extern void ChangeVisibilityObj(); ChangeVisibilityObj(); }
            else if (which == "render") { extern void ChangeRenderableObj(); ChangeRenderableObj(); }
            else { err = "outliner n95: mover|visible|render"; return false; }
        } else if (that == "key") {   // (LayoutKey, LayoutInput.h: los codigos propios del panel, no los de SDL)
            const int k = (which == "Up") ? 0 : (which == "Down") ? 1 : (which == "Left") ? 2 : (which == "Right") ? 3 :
                          (which == "Enter") ? 4 : (which == "Cancel") ? 5 : -1;
            if (k < 0) { err = "outliner tecla: Up|Down|Left|Right|Enter|Cancel"; return false; }
            { extern bool LayoutKeyPanelActive(int key); LayoutKeyPanelActive(k); }
        } else { err = "outliner: uso: outliner n95 <mover|visible|render> | outliner tecla <tecla>"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'tick': el reloj de los controles (ControlsTick: las pulsaciones largas tactiles), como en cada cuadro del editor
    if (cmd == "tick") { extern void ControlsTick(); ControlsTick(); g_redraw = true; Frame(); return true; }
    // 'menuopen si|no': que haya (o no) un menu desplegado ahora (la pulsacion larga abre el contextual)
    if (cmd == "menuopen") {
        std::string q; ss >> q;
        extern PopupMenu* OpenMenu;
        const bool has = OpenMenu && OpenMenu->open;
        printf("      [menuabierto] %s%s%s\n", has ? "si" : "no", has ? ": " : "", has ? OpenMenu->title.c_str() : "");
        if ((q == "si") != has) { err = std::string("menuopen: esperaba ") + q; return false; }
        return true;
    }
    // 'text <caracteres>': lo tipeado (SDL_TEXTINPUT, como el teclado de verdad despues de la tecla): los numeros de
    // un transform ("R Z 90"), un nombre... Las teclas sueltas ('key') no escriben: solo mandan la tecla.
    if (cmd == "text") {
        std::string t; ss >> t;
        if (t.empty()) { err = "text: uso: text <caracteres>"; return false; }
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = SDL_TEXTINPUT;
        e.text.timestamp = SDL_GetTicks();
        strncpy(e.text.text, t.c_str(), sizeof(e.text.text) - 1);
        Dispatch(e);
        return true;
    }
    // 'origin cursor|geometria': Objeto > Definir Origen > Origen al Cursor 3D / Origen a Geometria, sin pasar por el
    // menu (para preparar una escena: en el N95 la barra de menus no entra entera en la pantalla)
    if (cmd == "origin") {
        std::string that; ss >> that;
        extern void SetOriginToCursor(); extern void SetOriginOriginToGeometry();
        if (that == "cursor") SetOriginToCursor();
        else if (that == "geometry") SetOriginOriginToGeometry();
        else { err = "origin: uso: origin cursor|geometria"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'pivot <0..3>': el punto de pivote (TransformPivot: 0 Cursor 3D, 1 Origenes individuales, 2 Punto medio,
    // 3 Elemento activo). El boton de la barra de la Vista 3D muestra su icono.
    if (cmd == "pivot") {
        int v = -1; ss >> v;
        if (v < 0 || v > 3) { err = "pivot: uso: pivot <0..3>"; return false; }
        g_transformPivot = v;
        g_redraw = true; Frame();
        return true;
    }
    if (cmd == "worldclick" || cmd == "checkcursor3d") {
        Vector3 point;
        if (!(ss >> point.x >> point.y >> point.z)) { err = cmd + ": faltan las coordenadas"; return false; }
        if (cmd == "checkcursor3d") {
            const Vector3& actual = cursor3D.pos;
            printf("      [cursor3d] (%g, %g, %g)\n", actual.x, actual.y, actual.z);
            if ((actual - point).LengthSq() < 1e-8f) return true;
            err = "el cursor no coincide con el punto esperado"; return false;
        }
        Frame();
        Viewport3D* vp = static_cast<Viewport3D*>(TypeLeaf(rootViewport, 1));
        float px, py;
        if (!vp || !vp->ProjectPoint(point, px, py)) { err = "worldclick: punto fuera de vista"; return false; }
        ClickIn(vp->x + (int)(px + 0.5f), vp->y + (int)(py + 0.5f), 1);
        return true;
    }
    // 'cursor3d <x> <y> <z>': lleva el cursor 3D a ese punto (como el iman, sin pasar por el menu)
    if (cmd == "cursor3d") {
        float x = 0, y = 0, z = 0;
        if (!(ss >> x >> y >> z)) { err = "cursor3d: uso: cursor3d <x> <y> <z>"; return false; }
        cursor3D.pos = Vector3(x, y, z);
        g_redraw = true; Frame();
        return true;
    }
    // 'addui sonido': Anadir > Sonido (en el cursor 3D, elegido). 'addui restriccion <0..3>': la restriccion de ese
    // tipo (W3dConstraintType) en el objeto activo, por la puerta del boton Anadir de Propiedades. 'addui
    // modificador <n>': el modificador de ese ModifierType en la malla activa (tambien Esqueleto, que 'modadd' no tiene).
    if (cmd == "addui") {
        std::string that; ss >> that;
        if (that == "sound") { extern void AddSound(); AddSound(); }
        else if (that == "empty") { extern void AddEmpty(); AddEmpty(); }   // Aniadir > Vacio (en el cursor 3D)
        else if (that == "reflectionprobe") { extern void AddReflectionProbe(); AddReflectionProbe(); }   // Aniadir > Sonda de reflejo
        else if (that == "constraint" || that == "modifier") {
            int t = -1; ss >> t;
            if (!ActiveObj || t < 0) { err = "addui: sin objeto activo o sin tipo"; return false; }
            if (that == "constraint") UndoConstraintAdd(ActiveObj, t);
            else {
                if (ActiveObj->getType() != ObjectType::mesh) { err = "addui modificador: el activo no es una malla"; return false; }
                UndoModAdd((Mesh*)ActiveObj, t);
                ((Mesh*)ActiveObj)->GenerateMeshModified();
            }
        } else { err = "addui: uso: addui sonido | vacio | sondareflejo | restriccion <tipo> | modificador <tipo>"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'view3d sombreado <n>': el modo de la Vista 3D activa (RenderType: 0 Solido, 1 Vista previa de material,
    // 2 Renderizado...). 'view3d huesos <0|1>': dibujar o no los esqueletos (Superposiciones > Objetos).
    // 'view3d gizmo <0|1>': Superposiciones > Gizmo (el N95 arranca sin gizmo). 'view3d barra <0|1>': la barra de
    // abajo (en el N95 viene apagada: cfg.newUser).
    if (cmd == "view3d") {
        std::string that; int v = -1; ss >> that >> v;
        if (!Viewport3DActive && rootViewport) rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "view3d: no hay viewport 3D"; return false; }
        if (that == "shading" && v >= 0 && v <= (int)RenderType::Vectors) vp->view.v = (RenderType::Enum)v;
        else if (that == "bones" && (v == 0 || v == 1)) vp->showArmature = (v == 1);
        else if (that == "gizmo" && (v == 0 || v == 1)) g_gizmoOn = (v == 1);   // (en el N95 arranca apagado)
        else if (that == "bar" && (v == 0 || v == 1)) { extern bool g_captureNoBar3D; g_captureNoBar3D = (v == 0); }
        else if (that == "overlays" && (v == 0 || v == 1)) vp->showOverlays = (v == 1);   // Superposiciones > Mostrar
        // 'view3d trazado <0|1> [pases]': la vista Render con el TRAZADO DE RAYOS progresivo (el de Propiedades > Render);
        // despues 'tick N' lo deja juntar pases (las capturas de la tienda: la imagen trazada adentro del editor)
        else if (that == "raytraced" && (v == 0 || v == 1)) {
            int passes = 0; ss >> passes;
            g_rt.on = (v == 1);
            if (passes > 0) g_rt.passes = passes;
            if (g_rt.on) vp->view = RenderType::Rendered;
            RTInvalidate();
        }
        else { err = "view3d: uso: view3d sombreado <n> | vista3d huesos <0|1> | vista3d gizmo <0|1> | vista3d barra <0|1> | vista3d overlays <0|1> | vista3d trazado <0|1> [pases]"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'textures': carga YA las texturas que el import dejo en la cola (el editor carga una por cuadro: en una foto
    // sacada enseguida, un modelo recien importado se veria sin textura)
    if (cmd == "textures") { LoadAllPendingTextures(); g_redraw = true; Frame(); return true; }
    // la escala de la interfaz, como la de Ajustes (1 = como se ve en el N95)
    if (cmd == "scale") {
        int v = 0; ss >> v;
        if (v < 1 || v > 6) { err = "scale: uso: scale <1..6>"; return false; }
        SetGlobalScale(v);
        if (rootViewport) rootViewport->Resize(MenuScreenW, MenuScreenH);
        Frame();
        return true;
    }
    // el layout por defecto PARA EL TAMANIO ACTUAL, como si el editor hubiera arrancado asi (el harness abre con
    // otro tamanio y 'window' solo lo redimensiona): en 320x240 son 2 viewports, la Vista 3D y Propiedades, como
    // en el N95. El arbol viejo no se borra (algun puntero del input podria seguir mirandolo; el harness dura poco).
    if (cmd == "layoutdefault") {
        Viewport3D* vp3d = NULL;
        rootViewport = LayoutDefault(MenuScreenW, MenuScreenH, &vp3d);
        viewPortActive = vp3d;
        Viewport3DActive = vp3d;
        rootViewport->Resize(MenuScreenW, MenuScreenH);
        g_redraw = true;
        Frame();
        return true;
    }
    // la division de la raiz del layout (0..1, lo que ocupa el de la izquierda / el de arriba). En el N95 las
    // demos van con 2 viewports: la Vista 3D al 55 % y Propiedades al 45 %.
    if (cmd == "division") {
        float f = 0; ss >> f;
        if (!rootViewport || rootViewport->isLeaf()) { err = "division: la raiz del layout no esta dividida"; return false; }
        if (f < 0.05f || f > 0.95f) { err = "division: uso: division <0.05..0.95>"; return false; }
        if (rootViewport->ContainerKind() == 1) ((ViewportRow*)rootViewport)->splitFrac = f;
        else                                    ((ViewportColumn*)rootViewport)->splitFrac = f;
        rootViewport->Resize(MenuScreenW, MenuScreenH);
        Frame();
        return true;
    }
    // 'divisionof <kind> <0.05..0.95>': la division que contiene a la hoja de ese tipo (5 = la Linea de tiempo): cuanto
    // ocupa su PRIMER hijo. Para que la Linea de tiempo se vea grande en los tutoriales de animacion
    if (cmd == "divisionof") {
        int k = -1; float f = 0; ss >> k >> f;
        if (f < 0.05f || f > 0.95f) { err = "divisionof: uso: divisionof <kind> <0.05..0.95>"; return false; }
        struct B {
            static ViewportBase* Parent(ViewportBase* n, int kind) {
                if (!n || n->isLeaf()) return NULL;
                ViewportColumn* c = (ViewportColumn*)n;
                if ((c->childA && c->childA->isLeaf() && c->childA->ViewportKind() == kind) ||
                    (c->childB && c->childB->isLeaf() && c->childB->ViewportKind() == kind)) return n;
                ViewportBase* r = Parent(c->childA, kind);
                return r ? r : Parent(c->childB, kind);
            }
        };
        ViewportBase* p = B::Parent(rootViewport, k);
        if (!p) { err = "divisionof: no hay una division con una hoja de ese tipo"; return false; }
        if (p->ContainerKind() == 1) ((ViewportRow*)p)->splitFrac = f;
        else                         ((ViewportColumn*)p)->splitFrac = f;
        rootViewport->Resize(MenuScreenW, MenuScreenH);
        Frame();
        return true;
    }
    // la tecla VERDE del N95: 'green' = un toque (pasa al viewport siguiente); 'green <dx> <dy> [cuadros]' = verde
    // mantenida + una flecha durante esos cuadros (el telefono redimensiona un paso de 0.01 por cuadro)
    if (cmd == "green") {
        int dx = 0, dy = 0, frames = 1;
        if (!(ss >> dx >> dy)) { LayoutCycleActiveViewport(1); g_redraw = true; Frame(); return true; }
        if (!(ss >> frames)) frames = 1;
        for (int i = 0; i < frames; i++) { LayoutResizeActiveViewport(dx, dy, 0.01f); g_redraw = true; Frame(); }
        return true;
    }
    // el KEYPAD del N95 (platform/symbian/src/Whisk3DContainer.cpp + w3dnewscene.cpp): las MISMAS llamadas al
    // viewport 3D activo que hace el telefono. Lo que se mantiene apretado se aplica una vez por cuadro, como alla:
    //   n95 orbitar <dx> <dy> [cuadros]   las flechas mantenidas (8 por cuadro)
    //   n95 zoom <dy> [cuadros]           0 + arriba / abajo (dy -1 = arriba = acercar)
    //   n95 panear <dx> <dy> [cuadros]    * + las flechas
    //   n95 vista <dx> <dy>               # + una flecha (una vista por pulsacion)
    //   n95 perspectiva                   # solo, sin flecha
    //   n95 encuadrar                     0 solo, sin flecha
    //   n95 camara                        8 (fuera del Modo Edicion): mirar por la camara activa / volver
    //   n95 bloquearorbita                9: bloquear la orbita (lo que orbitaba, desplaza) / desbloquearla
    if (cmd == "n95") {
        std::string that; ss >> that;
        if (!Viewport3DActive && rootViewport) rootViewport->Render();   // (lo puebla el dibujado)
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "n95: no hay viewport 3D"; return false; }
        int a = 0, b = 0, frames = 1;
        if (that == "orbit" || that == "pan") {
            if (!(ss >> a >> b)) { err = "n95: uso: n95 " + that + " <dx> <dy> [cuadros]"; return false; }
            if (!(ss >> frames)) frames = 1;
            for (int i = 0; i < frames; i++) {
                if (that == "orbit") vp->OrbitArrow(a * 8, b * 8);
                else                  vp->PanArrow(-a * 8, -b * 8);
                g_redraw = true; Frame();
            }
        } else if (that == "zoom") {
            if (!(ss >> b)) { err = "n95: uso: n95 zoom <dy> [cuadros]"; return false; }
            if (!(ss >> frames)) frames = 1;
            for (int i = 0; i < frames; i++) { vp->Zoom((float)(-b)); g_redraw = true; Frame(); }
        } else if (that == "view") {
            if (!(ss >> a >> b)) { err = "n95: uso: n95 vista <dx> <dy>"; return false; }
            vp->QuadrantViewNav(a, b);
        } else if (that == "perspective") vp->ChangePerspective();
        else if (that == "focus") vp->FocusObject();
        else if (that == "camera") vp->SetViewFromCameraActive(!vp->ViewFromCameraActive);
        else if (that == "lockorbit") { extern bool LayoutLockOrbitToggle(); LayoutLockOrbitToggle(); }
        // MOVER / ROTAR / ESCALAR con el keypad (platform/symbian/src/w3dnewscene.cpp, W3dNewTransform*), en Modo Objeto:
        //   n95 transformar <1|2|3>              1 / 2 / 3 sin transform en curso: mover / rotar / escalar
        //   n95 eje <0|1|2>                      1 / 2 / 3 durante el transform: eje X / Y / Z (otra vez: cicla la orientacion)
        //   n95 transflechas <dx> <dy> [cuadros] las flechas mantenidas (mover: 4 por cuadro; rotar y escalar: 8)
        //   n95 aceptar | n95 cancelar           OK (el centro del pad) / C
        else if (that == "transform") {
            int m = 0; ss >> m;
            if (m < 1 || m > 3) { err = "n95: uso: n95 transformar <1|2|3>"; return false; }
            // MODO EDICION: como W3dNewTransformStart del telefono (platform/symbian/src/w3dnewscene.cpp): el transform
            // es de los vertices, aristas o caras elegidos (el EditXform compartido), no del objeto entero
            if (InteractionMode == EditMode && g_editMesh) {
                extern void EditXformSnapshot(); extern bool EditXformActive();
                if (m == 1)      { state = translation; axisSelect = ViewAxis; }
                else if (m == 2) { state = rotation;    axisSelect = ViewAxis; }
                else             { state = EditScale;   axisSelect = XYZ; }
                EditXformSnapshot();
                if (!EditXformActive()) { state = editNavigation; err = "n95 transformar: nada elegido en el Modo Edicion"; return false; }
                gModeN95 = m;
                g_redraw = true; Frame();
                return true;
            }
            if (!ActiveObj || !ActiveObj->select) { err = "n95 transformar: no hay un objeto activo seleccionado"; return false; }
            if (m == 1) BeginTranslate();
            else {
                if (!saveState()) { err = "n95 transformar: no se pudo guardar el estado"; return false; }
                state = (m == 2) ? rotation : EditScale;
                axisSelect = ViewAxis;
            }
            gModeN95 = m;
        } else if (that == "extrude") {   // la 7 del N95 en el Modo Edicion: extruye y queda moviendo (el lapiz + el numero)
            extern void LayoutExtrudeFaces(); LayoutExtrudeFaces();
            if (state == editNavigation) { err = "n95 extruir: no arranco (hay caras elegidas en el Modo Edicion?)"; return false; }
            gModeN95 = 1;
        } else if (that == "axis") {
            int e = 0; ss >> e;
            if (!gModeN95) { err = "n95 eje: no hay un transform en curso"; return false; }
            CycleAxisTransform(e);
        } else if (that == "transarrows") {
            if (!gModeN95) { err = "n95 transflechas: no hay un transform en curso"; return false; }
            if (!(ss >> a >> b)) { err = "n95: uso: n95 transflechas <dx> <dy> [cuadros]"; return false; }
            if (!(ss >> frames)) frames = 1;
            const int d = (gModeN95 == 1) ? 4 : 8;
            for (int i = 0; i < frames; i++) {
                if (gModeN95 == 1) SetTranslationObjects(a * d, b * d, vp->DragVelocityWorld());
                else if (gModeN95 == 2) SetRotation(a * d, b * d);
                else SetScale(a * d, b * d, 0.001f);
                g_redraw = true; Frame();
            }
        } else if (that == "accept" || that == "cancel") {
            if (!gModeN95) { err = "n95 " + that + ": no hay un transform en curso"; return false; }
            if (that == "accept") vp->Accept(); else { Cancel(); state = editNavigation; }
            gModeN95 = 0;
        }
        else { err = "n95: accion desconocida '" + that + "' (orbitar|zoom|panear|vista|perspectiva|encuadrar|camara|bloquearorbita|transformar|eje|transflechas|aceptar|cancelar)"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'faces <n> <n> ...': en Modo Edicion, ELEGIR esas caras (solo esas, todas juntas). El 'select face' de los
    // tests deja una sola: cada una reemplaza a la anterior
    if (cmd == "faces") {
        Mesh* m = (Mesh*)g_editMesh;
        if (!m) { err = "faces: no hay una malla en Modo Edicion"; return false; }
        m->EnsureEdit();
        EditMesh* e = m->edit;
        if (!e) { err = "faces: la malla no tiene edit mesh"; return false; }
        EditSelectMode = SelFace;
        e->SelectAll(false);
        int f = 0, n = 0;
        while (ss >> f) {
            if (f < 0 || f >= e->NumFaces()) { err = "faces: cara fuera de rango"; return false; }
            e->ToggleFace(f, false);
            n++;
        }
        if (!n) { err = "faces: uso: faces <n> <n> ..."; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'stl exportar <ruta> [sel]': ExportSTL (todas las mallas o las seleccionadas), igual que Propiedades > Exportar.
    // 'stl revisar <malla> <puntos> <triangulos> <ymin> <ymax>': la malla (por nombre) tiene esos puntos UNICOS (los
    // vertices soldados), esos triangulos y esa altura en Y (en local): asi se ve que el STL entro unido y parado.
    // 'stl archivo <ruta> <triangulos> <zmax>': el .stl tiene esos triangulos y su Z mas alta es esa (Z arriba).
    if (cmd == "stl") {
        std::string that; ss >> that;
        if (that == "export") {
            std::string path, sel; ss >> path >> sel;
            if (!ExportSTL(path, sel == "sel", true, true)) { err = "stl exportar: fallo"; return false; }
            return true;
        }
        if (that == "check") {
            std::string name; int points = -1, tris = -1; float ymin = 0, ymax = 0; ss >> name >> points >> tris >> ymin >> ymax;
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
            if (!o || o->getType() != ObjectType::mesh) { err = "stl revisar: no hay una malla '" + name + "'"; return false; }
            Mesh* m = (Mesh*)o;
            std::set<std::string> unique;
            float y0 = 1e30f, y1 = -1e30f;
            for (int i = 0; i < m->vertexSize; i++) {
                unique.insert(std::string((const char*)&m->vertex[i * 3], 12));
                if (m->vertex[i * 3 + 1] < y0) y0 = m->vertex[i * 3 + 1];
                if (m->vertex[i * 3 + 1] > y1) y1 = m->vertex[i * 3 + 1];
            }
            char b[200];
            snprintf(b, sizeof b, "stl revisar: '%s' tiene %d puntos, %d triangulos, Y de %.3f a %.3f (esperaba %d, %d, %.3f a %.3f)",
                     name.c_str(), (int)unique.size(), m->facesSize / 3, y0, y1, points, tris, ymin, ymax);
            printf("      %s\n", b);
            if ((int)unique.size() != points || m->facesSize / 3 != tris || fabsf(y0 - ymin) > 1e-3f || fabsf(y1 - ymax) > 1e-3f) {
                err = b; return false;
            }
            return true;
        }
        if (that == "file") {
            std::string path; int tris = -1; float zmax = 0; ss >> path >> tris >> zmax;
            std::vector<unsigned char> d;
            if (!w3dFileSystem::ReadFileBytes(path, d) || d.size() < 84) { err = "stl archivo: no pude leer " + path; return false; }
            const unsigned int n = (unsigned int)d[80] | ((unsigned int)d[81] << 8) | ((unsigned int)d[82] << 16) | ((unsigned int)d[83] << 24);
            if (d.size() != 84 + (size_t)n * 50) { err = "stl archivo: el largo no cuadra con la cantidad de triangulos"; return false; }
            float z1 = -1e30f;
            for (unsigned int t = 0; t < n; t++)
                for (int v = 0; v < 3; v++) {
                    float z; memcpy(&z, &d[84 + (size_t)t * 50 + 12 + 12 * v + 8], 4);
                    if (z > z1) z1 = z;
                }
            char b[160];
            snprintf(b, sizeof b, "stl archivo: %u triangulos, Z max %.3f (esperaba %d, %.3f)", n, z1, tris, zmax);
            printf("      %s\n", b);
            if ((int)n != tris || fabsf(z1 - zmax) > 1e-3f) { err = b; return false; }
            return true;
        }
        err = "stl: uso: stl exportar|revisar|archivo ...";
        return false;
    }
    // 'coverage': que la FUENTE de la interfaz pueda dibujar cada caracter de cada traduccion (res/languages/*.txt).
    // Usa la fuente de verdad (Font::Soporta: font.png + font-ext.png + las compuestas), no una lista aparte.
    if (cmd == "coverage") {
        extern Font* WhiskFont;
        if (!WhiskFont) { err = "coverage: no hay fuente"; return false; }
        int missing = 0;
        for (int idi = 1; idi < (int)W3dLangCount; idi++) {
            std::vector<unsigned char> b;
            const std::string path = w3dFileSystem::GetResDir() + "/languages/" + W3dLanguageCode((W3dLanguage)idi) + ".txt";
            if (!w3dFileSystem::ReadFileBytes(path, b) || b.empty()) { printf("@cap cobertura %s: sin archivo\n", W3dLanguageCode((W3dLanguage)idi)); continue; }
            b.push_back(0);
            std::set<unsigned> bad;
            size_t i = 0;
            while (b[i]) {
                const uint16_t cp = UTF8_Char((const char*)&b[0], i);
                if (cp == '\n' || cp == '\t' || cp == '\r') continue;
                if (!WhiskFont->Supports(cp)) bad.insert(cp);
            }
            printf("@cap cobertura %s: %d caracter(es) sin dibujo", W3dLanguageCode((W3dLanguage)idi), (int)bad.size());
            for (std::set<unsigned>::iterator it = bad.begin(); it != bad.end(); ++it) printf(" U+%04X", *it);
            printf("\n");
            missing += (int)bad.size();
        }
        if (missing) { err = "coverage: la fuente no tiene todos los caracteres de las traducciones"; return false; }
        return true;
    }
    if (cmd == "capinfo") {
        if (!rootViewport) { err = "capinfo: no hay layout de viewports"; return false; }
        printf("@cap pantalla w=%d h=%d\n", MenuScreenW, MenuScreenH);
        InfoLeaves(rootViewport);
        InfoMenu(OpenMenu, 0);
        // la VENTANA EMERGENTE abierta (un "Guardar como...", el explorador...): su rectangulo (para recortar una captura)
        if (PopUpActive && PopUpActive->popUpWindow)
            printf("@cap popup x=%d y=%d w=%d h=%d name=%s\n", PopUpActive->x, PopUpActive->y, (int)PopUpActive->popUpWindow->width,
                   (int)PopUpActive->popUpWindow->height, PopUpActive->name.c_str());
        // el EXPLORADOR DE ARCHIVOS, si esta abierto: cada archivo / carpeta de la grilla (su rectangulo en la pantalla y
        // su nombre) y los botones de abajo (la accion, como "Abrir", y Cancelar)
        if (FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive)) {
            printf("@cap explorador ruta=%s\n", fb->currentPath.c_str());
            const int cols = fb->cols > 0 ? fb->cols : 1;
            for (size_t k = 0; k < fb->entries.size(); k++) {
                const int ex = fb->fileX + (int)(k % cols) * fb->cellW, ey = fb->fileY + (int)(k / cols) * fb->cellH;
                printf("@cap archivo i=%d x=%d y=%d w=%d h=%d sel=%d name=%s\n", (int)k, ex, ey, fb->cellW, fb->cellH,
                       fb->selected == (int)k ? 1 : 0, fb->entries[k].name.c_str());
            }
            Button* bs[2] = { fb->btnAction, fb->btnCancel };
            for (int k = 0; k < 2; k++)
                if (bs[k]) printf("@cap exploradorboton x=%d y=%d w=%d h=%d texto=%s\n", bs[k]->sx, bs[k]->sy, bs[k]->width,
                                  bs[k]->height, bs[k]->text.c_str());
        }
        // el TECLADO NUMERICO tactil, si esta abierto: el centro de cada tecla
        {
            static const char* kTec[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "*", "/", "+", "-", "(", ")", "DEL", "<", ">", "X", "OK" };
            for (size_t k = 0; k < sizeof(kTec) / sizeof(kTec[0]); k++) {
                int tx = 0, ty = 0;
                if (NumPadKeyCenter(kTec[k], tx, ty)) printf("@cap numpad x=%d y=%d texto=%s\n", tx, ty, kTec[k]);
            }
        }
        // el RELOJ de la Linea de tiempo, si esta abierto: el centro de cada campo (Cuadro actual / Inicio / Fin / FPS)
        {
            extern bool TimePopupField(int j, int& cx, int& cy, std::string& name);
            int cx = 0, cy = 0; std::string name;
            for (int j = 0; j < 4 && TimePopupField(j, cx, cy, name); j++)
                printf("@cap tiempo j=%d x=%d y=%d name=%s\n", j, cx, cy, name.c_str());
        }
        return true;
    }
    // ---- CONTROLES (ver arriba): las pruebas de lo basico ----
    // 'topology <malla> <puntos> <aristas> <caras> [sueltas]': posiciones distintas, aristas, caras y lineas sueltas.
    // Asi se ve que una operacion no dejo restos (Separar) ni le falto una cara (Extruir un plano)
    if (cmd == "topology") {
        std::string name; int p = -1, a = -1, c = -1, su = -1; ss >> name >> p >> a >> c; if (!(ss >> su)) su = -1;
        Mesh* m = MeshCall(name);
        if (!m) { err = "topology: no hay una malla '" + name + "'"; return false; }
        std::set<std::string> u;
        for (int i = 0; i < m->vertexSize; i++) u.insert(std::string((const char*)&m->vertex[i * 3], 12));
        const int np = (int)u.size(), na = (int)(m->edges.size() / 2), nc = (int)m->faces3d.size(), ns = (int)(m->looseEdges.size() / 2);
        char b[240];
        snprintf(b, sizeof b, "topology '%s': %d puntos, %d aristas, %d caras, %d sueltas (esperaba %d, %d, %d, %d)", name.c_str(), np, na, nc, ns, p, a, c, su);
        printf("      %s\n", b);
        if (np != p || na != a || nc != c || (su >= 0 && ns != su)) { err = b; return false; }
        return true;
    }
    // 'volume <malla> <min> <max>': el volumen con signo (en local) de una malla cerrada. Positivo = todas las caras
    // miran para AFUERA; una cara dada vuelta o que falta lo cambia
    if (cmd == "volume") {
        std::string name; float mn = 0, mx = 0; ss >> name >> mn >> mx;
        Mesh* m = MeshCall(name);
        if (!m) { err = "volume: no hay una malla '" + name + "'"; return false; }
        double v = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& ix = m->faces3d[f].idx;
            for (size_t k = 1; k + 1 < ix.size(); k++) {
                const GLfloat* a = &m->vertex[ix[0] * 3]; const GLfloat* b = &m->vertex[ix[k] * 3]; const GLfloat* c = &m->vertex[ix[k + 1] * 3];
                v += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0;
            }
        }
        printf("      [volumen] '%s' = %.4f (esperaba %.4f a %.4f)\n", name.c_str(), v, mn, mx);
        if (v < mn || v > mx) { char b[160]; snprintf(b, sizeof b, "volume '%s': %.4f, fuera de %.4f a %.4f", name.c_str(), v, mn, mx); err = b; return false; }
        return true;
    }
    // 'worldbox <malla> <xmin> <ymin> <zmin> <xmax> <ymax> <zmax> <tol>': donde esta la malla EN EL MUNDO (interno, Y
    // arriba). Lo que no se tiene que mover (Origen al Cursor 3D mueve el origen, no la geometria)
    if (cmd == "worldbox") {
        std::string name; float e[6] = { 0, 0, 0, 0, 0, 0 }, tol = 0.001f; ss >> name >> e[0] >> e[1] >> e[2] >> e[3] >> e[4] >> e[5] >> tol;
        Mesh* m = MeshCall(name);
        if (!m || m->vertexSize <= 0) { err = "worldbox: no hay una malla '" + name + "'"; return false; }
        Matrix4 W; m->GetWorldMatrixBase(W);
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        for (int i = 0; i < m->vertexSize; i++) {
            const GLfloat* q = &m->vertex[i * 3];
            const float w[3] = { W.m[0] * q[0] + W.m[4] * q[1] + W.m[8] * q[2] + W.m[12],
                                 W.m[1] * q[0] + W.m[5] * q[1] + W.m[9] * q[2] + W.m[13],
                                 W.m[2] * q[0] + W.m[6] * q[1] + W.m[10] * q[2] + W.m[14] };
            for (int k = 0; k < 3; k++) { if (w[k] < mn[k]) mn[k] = w[k]; if (w[k] > mx[k]) mx[k] = w[k]; }
        }
        char b[240];
        snprintf(b, sizeof b, "worldbox '%s': %.3f %.3f %.3f a %.3f %.3f %.3f (esperaba %.3f %.3f %.3f a %.3f %.3f %.3f)", name.c_str(),
                 mn[0], mn[1], mn[2], mx[0], mx[1], mx[2], e[0], e[1], e[2], e[3], e[4], e[5]);
        printf("      %s\n", b);
        for (int k = 0; k < 3; k++) if (fabsf(mn[k] - e[k]) > tol || fabsf(mx[k] - e[k + 3]) > tol) { err = b; return false; }
        return true;
    }
    // 'checkactive <nombre>': el objeto activo es ese
    // 'propsforget': ningun panel de Propiedades es el activo (como recien abierto el editor, antes de tocar uno)
    if (cmd == "propsforget") { PropsActive = NULL; return true; }
    // 'renderpasses <zbuffer> <normal> <alfa>': los tildes de los pases extra de la tarjeta Render (0/1)
    if (cmd == "renderpasses") {
        int z = 0, n = 0, a = 0; ss >> z >> n >> a;
        g_render.zbuffer = (z != 0); g_render.normal = (n != 0); g_render.alpha = (a != 0);
        extern void RenderRowsFormat(Properties* P); RenderRowsFormat(PropsActive);
        return true;
    }
    // 'renderformat <png|jpg|mkv|mp4|mov|webm> [calidad]': el formato de la tarjeta Render (como el menu Formato)
    if (cmd == "renderformat") {
        std::string f; float q = -1.0f; ss >> f >> q;
        const int id = (f == "png") ? 0 : (f == "jpg") ? 1 : (f == "mkv") ? 2 : (f == "mp4") ? 3 :
                       (f == "mov") ? 4 : (f == "webm") ? 5 : -1;
        if (id < 0) { err = "renderformat: png|jpg|mkv|mp4|mov|webm"; return false; }
        g_render.format = id;
        if (q > 0.0f) g_render.quality = q;
        extern void RenderRowsFormat(Properties* P); RenderRowsFormat(PropsActive);
        return true;
    }
    if (cmd == "renderanimation") {
        extern void W3dRenderAtStart(bool animation);
        Frame();
        W3dRenderAtStart(true);
        return true;
    }
    // 'renderaudio <wav|flac|mp3|aac|opus> [kbps] [sonido 0|1]': el formato de audio de la tarjeta Render (el del boton
    // "Renderizar audio" y el del sonido de los videos) y el tilde "Con sonido"
    if (cmd == "renderaudio") {
        std::string f; float k = -1.0f; int so = -1; ss >> f >> k >> so;
        const int id = (f == "wav") ? 0 : (f == "flac") ? 1 : (f == "mp3") ? 2 : (f == "aac") ? 3 : (f == "opus") ? 4 : -1;
        if (id < 0) { err = "renderaudio: wav|flac|mp3|aac|opus"; return false; }
        g_render.audioFormat = id;
        if (k > 0.0f) g_render.audioKbps = k;
        if (so >= 0) g_render.sound = (so != 0);
        extern void RenderRowsFormat(Properties* P); RenderRowsFormat(PropsActive);
        return true;
    }
    // 'renderaudiobutton <carpeta> <nombre>': el boton "Renderizar audio" (con la ruta y el nombre del render)
    if (cmd == "renderaudiobutton") {
        std::string d, n; ss >> d >> n;
        if (!d.empty()) g_render.folder = d;
        if (!n.empty()) g_render.name = n;
        extern void W3dHarnessRenderAudio(); W3dHarnessRenderAudio();
        return true;
    }
    // 'wavinfo <ruta> <segundos> [tol] [rms minimo]': un WAV de 16 bits estereo: cuanto dura y que no sea silencio
    if (cmd == "wavinfo") {
        std::string path; float seg = 0, tol = 0.02f, rmsMin = 50.0f; ss >> path >> seg >> tol >> rmsMin;
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) { err = "wavinfo: no se puede abrir " + path; return false; }
        unsigned char cab[44]; const bool read = fread(cab, 1, 44, f) == 44;
        if (!read || memcmp(cab, "RIFF", 4) || memcmp(cab + 8, "WAVE", 4)) { fclose(f); err = "wavinfo: no es un WAV"; return false; }
        const int rate = cab[24] | (cab[25] << 8) | (cab[26] << 16) | (cab[27] << 24);
        const unsigned data = cab[40] | (cab[41] << 8) | (cab[42] << 16) | ((unsigned)cab[43] << 24);
        std::vector<short> m(data / 2);
        const size_t n = m.empty() ? 0 : fread(&m[0], 2, m.size(), f);
        fclose(f);
        double sum = 0; for (size_t i = 0; i < n; i++) sum += (double)m[i] * m[i];
        const double rms = n ? sqrt(sum / n) : 0.0, dur = rate > 0 ? (double)data / 4.0 / rate : 0.0;
        printf("      [wavinfo] %s: %d Hz, %.3f s, rms %.1f\n", path.c_str(), rate, dur, rms);
        if (fabs(dur - seg) > tol) { err = "wavinfo: no dura lo esperado"; return false; }
        if (rms < rmsMin) { err = "wavinfo: es silencio"; return false; }
        return true;
    }
    // 'mediatracks <ruta> <video 0|1> <audio 0|1> [segundos tol]': las pistas de un archivo (ffprobe). Sin ffmpeg en la
    // maquina se SALTEA con "SIN FFMPEG:"
    if (cmd == "mediatracks") {
        std::string path; int v = 0, a = 0; float seg = -1, tol = 0.1f; ss >> path >> v >> a >> seg >> tol;
        if (system("ffprobe -version >/dev/null 2>&1") != 0) { printf("      SIN FFMPEG: se saltea el control de %s\n", path.c_str()); return true; }
        FILE* p = popen(("ffprobe -v error -show_entries stream=codec_type:format=duration -of csv=p=0 \"" + path + "\" 2>/dev/null").c_str(), "r");
        if (!p) { err = "mediatracks: no se pudo correr ffprobe"; return false; }
        char line[256]; int hv = 0, ha = 0; double dur = -1;
        while (fgets(line, sizeof(line), p)) {
            if (strstr(line, "video")) hv++; else if (strstr(line, "audio")) ha++; else dur = atof(line);
        }
        pclose(p);
        printf("      [mediapistas] %s: %d de video, %d de audio, %.3f s\n", path.c_str(), hv, ha, dur);
        if ((hv > 0) != (v != 0) || (ha > 0) != (a != 0)) { err = "mediatracks: las pistas no son las esperadas"; return false; }
        if (seg >= 0 && fabs(dur - seg) > tol) { err = "mediatracks: no dura lo esperado"; return false; }
        return true;
    }
    // 'renderfinal <composicion final> <con alfa> <postprocesado>': los tildes de la tarjeta Render (0/1)
    if (cmd == "renderfinal") {
        int f = 1, a = 0, po = 1; ss >> f >> a >> po;
        g_render.final = (f != 0); g_render.finalAlpha = (a != 0); g_render.post = (po != 0);
        extern void RenderRowsFormat(Properties* P); RenderRowsFormat(PropsActive);
        return true;
    }
    // 'videoframes <ruta> <cuadros> <ancho> <alto>': el video que escribio ffmpeg (ffprobe cuenta sus cuadros). Sin ffmpeg
    // en la maquina se SALTEA con "SIN FFMPEG:" (los videos del render son con el ffmpeg instalado)
    if (cmd == "videoframes") {
        std::string path; int n = 0, w = 0, h = 0; ss >> path >> n >> w >> h;
        FILE* p = popen(("ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames,width,height "
                         "-of csv=p=0 \"" + path + "\" 2>/dev/null").c_str(), "r");
        char line[256]  = { 0 };
        const bool read = p && fgets(line, sizeof(line), p);
        const int end = p ? pclose(p) : -1;
        if (!read && end != 0 && system("ffprobe -version >/dev/null 2>&1") != 0) {
            printf("      SIN FFMPEG: se saltea el control de %s\n", path.c_str());
            return true;
        }
        int vw = 0, vh = 0, vn = 0;
        if (!read || sscanf(line, "%d,%d,%d", &vw, &vh, &vn) != 3) { err = "videoframes: no se puede leer el video " + path; return false; }
        printf("      [videocuadros] %s: %dx%d, %d cuadros\n", path.c_str(), vw, vh, vn);
        if (vn != n || vw != w || vh != h) { err = "videoframes: el video no es el esperado"; return false; }
        return true;
    }
    // 'renders <campo> <valor>': ASSERTA una opcion de la tarjeta Render (g_render): formato calidad ancho alto final
    // finalAlpha post zbuffer normal alfa sonido audio kbps nombre
    if (cmd == "renders") {
        std::string c, v; ss >> c; v = Rest(ss);
        const W3dRenderOpt& r = g_render;
        char b[64]; std::string has;
        if (c == "format") { snprintf(b, sizeof b, "%d", r.format); has = b; }
        else if (c == "quality") { snprintf(b, sizeof b, "%g", r.quality); has = b; }
        else if (c == "width") { snprintf(b, sizeof b, "%g", r.w); has = b; }
        else if (c == "height") { snprintf(b, sizeof b, "%g", r.h); has = b; }
        else if (c == "kbps") { snprintf(b, sizeof b, "%g", r.audioKbps); has = b; }
        else if (c == "audio") { snprintf(b, sizeof b, "%d", r.audioFormat); has = b; }
        else if (c == "final") has = r.final ? "1" : "0";
        else if (c == "finalAlpha") has = r.finalAlpha ? "1" : "0";
        else if (c == "post") has = r.post ? "1" : "0";
        else if (c == "zbuffer") has = r.zbuffer ? "1" : "0";
        else if (c == "normal") has = r.normal ? "1" : "0";
        else if (c == "alpha") has = r.alpha ? "1" : "0";
        else if (c == "sound") has = r.sound ? "1" : "0";
        else if (c == "name") has = r.name;
        else { err = "renders: campo desconocido " + c; return false; }
        printf("      [renderes] %s = %s (esperado %s)\n", c.c_str(), has.c_str(), v.c_str());
        if (has != v) { err = "renders: " + c + " es " + has + ", se esperaba " + v; return false; }
        return true;
    }
    // 'meshbbox <x0> <x1> <y0> <y1> <z0> <z1> [tol]': la caja de los vertices de la malla ACTIVA (en su espacio local)
    if (cmd == "meshbbox") {
        float e[6], tol = 0.001f; for (int k = 0; k < 6; k++) ss >> e[k]; ss >> tol;
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->vertex || m->vertexSize <= 0) { err = "meshbbox: no hay malla activa"; return false; }
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        for (int i = 0; i < m->vertexSize; i++) for (int k = 0; k < 3; k++) { const float v = m->vertex[i * 3 + k]; if (v < mn[k]) mn[k] = v; if (v > mx[k]) mx[k] = v; }
        printf("      [meshbbox] '%s': x[%.3f..%.3f] y[%.3f..%.3f] z[%.3f..%.3f], escala %.2f %.2f %.2f\n", m->name.c_str(), mn[0], mx[0], mn[1], mx[1], mn[2], mx[2],
               m->scale.x, m->scale.y, m->scale.z);
        const float got[6] = { mn[0], mx[0], mn[1], mx[1], mn[2], mx[2] };
        for (int k = 0; k < 6; k++) if (fabsf(got[k] - e[k]) > tol) { err = "meshbbox: la caja no es la esperada"; return false; }
        return true;
    }
    // 'orient <global|local|view|normal>': la ORIENTACION de los transforms (el menu de la barra) es esa
    if (cmd == "orient") {
        std::string q; ss >> q;
        extern int transformOrientation;
        const char* now = (transformOrientation == LocalOrient) ? "local" : (transformOrientation == ViewOrient) ? "view" :
                          (transformOrientation == NormalOrient) ? "normal" : "global";
        printf("      [orient] %s\n", now);
        if (!q.empty() && q != now) { err = std::string("orient: es ") + now + ", se esperaba " + q; return false; }
        return true;
    }
    // 'gentris <n>': los triangulos de la malla GENERADA por los modificadores de la malla activa (0 = no hay)
    if (cmd == "gentris") {
        int n = -1; ss >> n;
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m) { err = "gentris: no hay malla activa"; return false; }
        const int got = m->genValid ? m->genFacesSize / 3 : 0;
        printf("      [gentris] '%s': %d triangulos generados\n", m->name.c_str(), got);
        if (n >= 0 && got != n) { char b[96]; snprintf(b, sizeof b, "gentris: hay %d, se esperaban %d", got, n); err = b; return false; }
        return true;
    }
    // 'emptyimage <ancho> <alto> [opacidad]': el Vacio ACTIVO es una referencia (forma Imagen) con su imagen cargada, y su
    // cuadro mide eso (y su opacidad, si se pide)
    if (cmd == "emptyimage") {
        float ew = -1, eh = -1, eo = -1; ss >> ew >> eh >> eo;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::empty) { err = "emptyimage: el activo no es un Vacio"; return false; }
        Empty* e = (Empty*)ActiveObj;
        float hw = 0, hh = 0; e->ImageHalfSize(hw, hh);
        Texture* t = e->ImageAlive();
        printf("      [emptyimage] '%s': forma %d, imagen %s (%dx%d), cuadro %.3f x %.3f, opacidad %.2f\n", e->name.c_str(), e->shape,
               t ? t->path.c_str() : "(ninguna)", e->imageW, e->imageH, 2 * hw, 2 * hh, e->imageOpacity);
        if (e->shape != EmptyImage || !t) { err = "emptyimage: no es una referencia con imagen"; return false; }
        if (ew >= 0 && (fabsf(2 * hw - ew) > 0.01f || fabsf(2 * hh - eh) > 0.01f)) { err = "emptyimage: el cuadro no mide lo esperado"; return false; }
        if (eo >= 0 && fabsf(e->imageOpacity - eo) > 0.01f) { err = "emptyimage: la opacidad no es la esperada"; return false; }
        return true;
    }
    // 'cage': la jaula de la malla activa: cada vertice (posicion) y cada cara (sus vertices), y que las capas por esquina
    // (UV, color) midan lo que dice la topologia de faces3d
    if (cmd == "cage") {
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m) { err = "cage: no hay malla activa"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "cage: sin jaula"; return false; }
        for (int k = 0; k < e->NumVerts(); k++) printf("      [cage] v%d (%.3f, %.3f, %.3f)\n", k, e->pos[(size_t)k*3], e->pos[(size_t)k*3+1], e->pos[(size_t)k*3+2]);
        for (int f = 0; f < e->NumFaces(); f++) { std::string t; for (size_t c = 0; c < e->faces[f].size(); c++) { char b[16]; snprintf(b, sizeof b, " %d", e->faces[f][c]); t += b; } printf("      [cage] f%d:%s\n", f, t.c_str()); }
        int corners = 0; for (size_t f = 0; f < m->faces3d.size(); f++) corners += (int)m->faces3d[f].idx.size();
        bool ok = true;
        for (size_t k = 0; k < m->uvMaps.size(); k++) if ((int)m->uvMaps[k]->uv.size() != corners * 2) { ok = false; printf("      [cage] capa UV %d mide %d, las esquinas piden %d\n", (int)k, (int)m->uvMaps[k]->uv.size() / 2, corners); }
        printf("      [cage] %d vertices de render, %d esquinas, capas %s\n", m->vertexSize, corners, ok ? "bien" : "DESPAREJAS");
        if (!ok) { err = "cage: las capas por esquina no miden lo que la topologia"; return false; }
        return true;
    }
    // 'selverts <i> <j> ...': en Edit Mode, elige SOLO esos vertices de la jaula (por su indice), en modo vertice
    if (cmd == "selverts") {
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || InteractionMode != EditMode) { err = "selverts: hace falta una malla en Edit Mode"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "selverts: sin jaula"; return false; }
        e->vertSel.assign((size_t)e->NumVerts(), 0); e->edgeSel.assign((size_t)e->NumEdges(), 0); e->faceSel.assign((size_t)e->NumFaces(), 0);
        int k; std::string lst;
        while (ss >> k) { if (k < 0 || k >= e->NumVerts()) { err = "selverts: vertice fuera de rango"; return false; } e->vertSel[(size_t)k] = 1; }
        e->activeIdx = -1; e->Recolor(); g_redraw = true;
        return true;
    }
    if (cmd == "selfaces") {
        Mesh* m = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!m || InteractionMode != EditMode) { err = "selfaces: hace falta una malla en Edit Mode"; return false; }
        m->EnsureEdit();
        EditMesh* e = m->edit;
        if (!e) { err = "selfaces: sin jaula"; return false; }
        EditSelectMode = SelFace;
        e->SelectAll(false);
        int face;
        while (ss >> face) {
            if (face < 0 || face >= e->NumFaces()) { err = "selfaces: cara fuera de rango"; return false; }
            e->faceSel[face] = 1;
        }
        e->Recolor();
        return true;
    }
    // 'windingcheck [n]': cuantas aristas compartidas por DOS caras las recorren las dos en el MISMO sentido (una de las
    // dos caras quedo dada vuelta respecto de su vecina). Falla si no son n (0 por defecto: todo coherente)
    if (cmd == "windingcheck") {
        int want = 0; ss >> want;
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->vertex) { err = "windingcheck: no hay malla activa"; return false; }
        const bool hasRep = ((int)m->posRep.size() == m->vertexSize);
        std::map<std::pair<int,int>, int> dir;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& idx = m->faces3d[f].idx; const int n = (int)idx.size(); if (n < 3) continue;
            for (int c = 0; c < n; c++) {
                int a = idx[(size_t)c], b = idx[(size_t)((c + 1) % n)];
                if (a < 0 || b < 0 || a >= m->vertexSize || b >= m->vertexSize) continue;
                if (hasRep) { a = m->posRep[(size_t)a]; b = m->posRep[(size_t)b]; }
                if (a != b) dir[std::make_pair(a, b)]++;
            }
        }
        int bad = 0;
        // (una arista recorrida DOS veces en el mismo sentido = dos caras vecinas incoherentes)
        for (std::map<std::pair<int,int>, int>::const_iterator it = dir.begin(); it != dir.end(); ++it) if (it->second >= 2) {
            bad++;
            const float* A = &m->vertex[it->first.first * 3]; const float* B = &m->vertex[it->first.second * 3];
            printf("      [windingcheck] arista (%.2f %.2f %.2f)->(%.2f %.2f %.2f) recorrida %d veces igual\n", A[0], A[1], A[2], B[0], B[1], B[2], it->second);
        }
        printf("      [windingcheck] '%s': %d aristas con dos caras en el mismo sentido\n", m->name.c_str(), bad);
        if (bad != want) { err = "windingcheck: hay caras dadas vuelta respecto de su vecina"; return false; }
        return true;
    }
    // 'proxyfit <proxy> <adentro> <objeto>': pone el PROXY (o cualquier objeto) donde su objeto generado <adentro> (buscado
    // en lo que cuelga de el) quede EXACTO donde esta <objeto> de la escena: P = S * L^-1, con L = la matriz de <adentro>
    // relativa al proxy. Para armar una escena con PROXIES de assets en el lugar de los objetos locales (la Scene_7 de
    // Bongo Cat, 2026-11-28). Escala por eje (sin cizalla). Imprime el error que queda (en metros)
    if (cmd == "proxyfit") {
        std::string pn, in, tn, mode; ss >> pn >> in >> tn >> mode;
        const bool onlyCheck = (mode == "check");   // (solo mide cuanto difieren: no mueve nada)
        Object* px = SceneCollection ? FindObjectByName(SceneCollection, pn) : NULL;
        Object* tg = SceneCollection ? FindObjectByName(SceneCollection, tn) : NULL;
        if (!px || !tg) { err = "proxyfit: no encuentro '" + pn + "' o '" + tn + "'"; return false; }
        struct F { static Object* Find(Object* o, const std::string& n) {
            for (size_t i = 0; i < o->Childrens.size(); i++) { Object* c = o->Childrens[i];
                if (c->name == n) return c; Object* r = Find(c, n); if (r) return r; }
            return NULL; } };
        Object* g = F::Find(px, in);
        if (!g) { err = "proxyfit: '" + pn + "' no genera '" + in + "'"; return false; }
        Matrix4 Pw, Gw, Sw; px->GetWorldMatrix(Pw); g->GetWorldMatrix(Gw); tg->GetWorldMatrix(Sw);
        if (onlyCheck) {
            float e = 0.0f;
            for (int k = 0; k < 4; k++) { const Vector3 v(k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f, k == 3 ? 1.0f : 0.0f);
                const float dd = ((Gw * v) - (Sw * v)).Length(); if (dd > e) e = dd; }
            printf("      [proxyfit] '%s' -> '%s' contra '%s': error %.5f (rot %.2f %.2f %.2f escala %.4f)\n", pn.c_str(), in.c_str(),
                   tn.c_str(), e, px->rotEuler.x, px->rotEuler.y, px->rotEuler.z, px->scale.x);
            return true;
        }
        const Matrix4 L = Pw.Inverse() * Gw;
        Matrix4 Pn = Sw * L.Inverse();
        if (px->Parent) { Matrix4 Q; px->Parent->GetWorldMatrix(Q); Pn = Q.Inverse() * Pn; }
        const float sx = sqrtf(Pn.m[0]*Pn.m[0] + Pn.m[1]*Pn.m[1] + Pn.m[2]*Pn.m[2]);
        const float sy = sqrtf(Pn.m[4]*Pn.m[4] + Pn.m[5]*Pn.m[5] + Pn.m[6]*Pn.m[6]);
        const float sz = sqrtf(Pn.m[8]*Pn.m[8] + Pn.m[9]*Pn.m[9] + Pn.m[10]*Pn.m[10]);
        if (sx < 1e-12f || sy < 1e-12f || sz < 1e-12f) { err = "proxyfit: escala nula"; return false; }
        Matrix4 R = Pn;
        for (int k = 0; k < 3; k++) { R.m[k] /= sx; R.m[4 + k] /= sy; R.m[8 + k] /= sz; }
        R.m[12] = R.m[13] = R.m[14] = 0.0f;
        px->pos = Vector3(Pn.m[12], Pn.m[13], Pn.m[14]);
        px->scale = Vector3(sx, sy, sz);
        px->SetRot(Quaternion::FromMatrix(R));
        // el error que queda: el origen y un punto a 1 m del generado contra el objeto
        Matrix4 Gw2; g->GetWorldMatrix(Gw2);
        float e = 0.0f;
        for (int k = 0; k < 4; k++) { const Vector3 v(k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f, k == 3 ? 1.0f : 0.0f);
            const Vector3 a = Gw2 * v, b = Sw * v; const float d = (a - b).Length(); if (d > e) e = d; }
        printf("      [proxyfit] '%s' -> '%s' sobre '%s': pos (%.3f %.3f %.3f) escala (%.4f %.4f %.4f) error %.5f\n",
               pn.c_str(), in.c_str(), tn.c_str(), px->pos.x, px->pos.y, px->pos.z, sx, sy, sz, e);
        g_redraw = true;
        return true;
    }
    // 'paktest <archivo>...': EL PAK de un juego compilado (Assets: Empaquetados). Arma uno con el escritor de verdad
    // (W3dPakBuildBytes, CompileGame.cpp) con esos archivos como "assets/<nombre>", lo registra en el Core y compara
    // contra los originales: leer entero, leer TRAMOS (de a pedacitos, en offsets que no caen en multiplos de 4, el
    // ultimo byte, largo 0) y "existe?" (sin descifrar). Al final lo desregistra. Imprime cuanto tardo leer a pedacitos
    if (cmd == "paktest") {
        extern void W3dPakBuildBytes(const std::vector<std::string>&, const std::vector< std::vector<unsigned char> >&,
                                     unsigned, std::vector<unsigned char>&);
        std::vector<std::string> names; std::vector< std::vector<unsigned char> > datas; std::string f;
        while (ss >> f) {
            std::vector<unsigned char> d;
            if (!w3dFileSystem::ReadFileBytes(f, d)) { err = "paktest: no pude leer " + f; return false; }
            const size_t sl = f.find_last_of("/\\");
            names.push_back("assets/" + (sl == std::string::npos ? f : f.substr(sl + 1))); datas.push_back(d);
        }
        if (names.empty()) { err = "paktest: faltan archivos"; return false; }
        static std::vector<unsigned char> pak;   // (vive mientras esta registrado)
        W3dPakBuildBytes(names, datas, 0x1234567u, pak);
        w3dFileSystem::W3dPakRegister(&pak[0], (unsigned)pak.size());
        int bad = 0; double tChunks = 0;
        for (size_t i = 0; i < names.size(); i++) {
            const std::vector<unsigned char>& d = datas[i];
            std::vector<unsigned char> got;
            if (!w3dFileSystem::FileExists(names[i])) { printf("      [paktest] %s: no existe\n", names[i].c_str()); bad++; }
            if (!w3dFileSystem::ReadFileBytes(names[i], got) || got != d) { printf("      [paktest] %s: entero distinto\n", names[i].c_str()); bad++; }
            const unsigned n = (unsigned)d.size();
            // los literales en u: con int, clang (web, Android) corta por "narrowing" dentro de las llaves
            const unsigned tries[][2] = { {0, 0}, {0, n}, {1, n > 1 ? n - 1 : 0u}, {3, n > 10 ? 7u : 0u}, {n / 2 + 1, n - (n / 2 + 1)},
                                          {n > 0 ? n - 1 : 0u, n > 0 ? 1u : 0u}, {n > 5 ? 5u : 0u, n > 9 ? 4u : 0u} };
            for (size_t t = 0; t < sizeof(tries) / sizeof(tries[0]); t++) {
                const unsigned from = tries[t][0], len = tries[t][1];
                if (from > n || n - from < len) continue;
                if (!w3dFileSystem::ReadFileRange(names[i], from, len, got) || got.size() != len ||
                    (len && memcmp(&got[0], &d[from], len) != 0)) { printf("      [paktest] %s: tramo %u+%u distinto\n", names[i].c_str(), from, len); bad++; }
            }
            // a PEDACITOS de 1 KB, como un lector de mallas: todo lo leido tiene que armar el archivo
            const double t0 = w3dGetTicks();
            std::vector<unsigned char> all;
            for (unsigned from = 0; from < n; from += 1024) {
                const unsigned len = (n - from < 1024u) ? n - from : 1024u;
                if (!w3dFileSystem::ReadFileRange(names[i], from, len, got)) { bad++; break; }
                all.insert(all.end(), got.begin(), got.end());
            }
            tChunks += w3dGetTicks() - t0;
            if (all != d) { printf("      [paktest] %s: a pedacitos distinto\n", names[i].c_str()); bad++; }
        }
        const bool fake = w3dFileSystem::FileExists("assets/no_esta_en_el_pak.xyz");
        if (fake) { printf("      [paktest] un archivo que no esta EXISTE\n"); bad++; }
        printf("      [paktest] %d archivo(s) en un pak de %u bytes: %d diferencias; a pedacitos de 1 KB en %.1f ms\n",
               (int)names.size(), (unsigned)pak.size(), bad, tChunks);
        w3dFileSystem::W3dPakRegister(NULL, 0);   // (desregistra: vuelve el disco de siempre)
        if (bad) { err = "paktest: el pak no devuelve lo mismo"; return false; }
        return true;
    }
    // 'gizmoon 0|1' prende / apaga el gizmo de transformacion (Overlays > Gizmo). 'workopts <gizmo 0|1> <automerge 0|1>
    // [distancia]': verifica las OPCIONES DE TRABAJO que el proyecto recuerda en su sesion
    if (cmd == "gizmoon") { extern bool g_gizmoOn; int v = 1; ss >> v; g_gizmoOn = (v != 0); return true; }
    if (cmd == "workopts") {
        extern bool g_gizmoOn; extern bool g_autoMerge; extern float g_autoMergeThreshold;
        int g = -1, a = -1; float d = -1.0f; ss >> g >> a >> d;
        printf("      [workopts] gizmo %d, fusion automatica %d (%.4f)\n", (int)g_gizmoOn, (int)g_autoMerge, g_autoMergeThreshold);
        if ((g >= 0 && (int)g_gizmoOn != g) || (a >= 0 && (int)g_autoMerge != a) || (d > 0.0f && fabsf(g_autoMergeThreshold - d) > 1e-5f)) {
            err = "workopts: no son esas opciones"; return false; }
        return true;
    }
    // 'facecam n': cuantas caras de la malla activa le MUESTRAN su frente a la camara del 3D (la normal por el orden
    // de sus vertices apunta al ojo). Falla si no son n
    if (cmd == "facecam") {
        int want = -1; ss >> want;
        extern Viewport3D* Viewport3DActive;
        if (rootViewport) rootViewport->Render();
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->vertex || !Viewport3DActive) { err = "facecam: hace falta una malla y un 3D"; return false; }
        Matrix4 W, Wi; m->GetWorldMatrix(W); if (!Matrix4::InvertAffine(W, Wi)) { err = "facecam: matriz"; return false; }
        const Viewport3D::Lens L = Viewport3DActive->CurrentLens();
        const Vector3 eye = Wi * L.pos; Vector3 fw = (Wi * (L.pos + L.fwd)) - eye; fw = fw.Normalized();
        int n = 0, tot = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& idx = m->faces3d[f].idx; const int k = (int)idx.size(); if (k < 3) continue;
            float nx = 0, ny = 0, nz = 0, cx = 0, cy = 0, cz = 0;
            for (int c = 0; c < k; c++) {
                const float* a = &m->vertex[idx[(size_t)c]*3]; const float* b = &m->vertex[idx[(size_t)((c+1)%k)]*3];
                nx += (a[1]-b[1])*(a[2]+b[2]); ny += (a[2]-b[2])*(a[0]+b[0]); nz += (a[0]-b[0])*(a[1]+b[1]);
                cx += a[0] / k; cy += a[1] / k; cz += a[2] / k;
            }
            const float d = L.ortho ? -(nx*fw.x + ny*fw.y + nz*fw.z) : (nx*(eye.x-cx) + ny*(eye.y-cy) + nz*(eye.z-cz));
            tot++; if (d > 0) n++;
        }
        printf("      [facecam] '%s': %d de %d caras miran a la camara\n", m->name.c_str(), n, tot);
        if (want >= 0 && n != want) { err = "facecam: no son esas"; return false; }
        return true;
    }
    if (cmd == "uvpreserve") {
        std::string operation; ss >> operation;
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!mesh || !mesh->uv || mesh->faces3d.empty()) { err = "uvpreserve: falta una malla con UV"; return false; }
        if (operation == "shade") {
            // Use a fresh primitive here. Opening the UV editor or triangulating first
            // would populate corner layers and hide the render-only UV regression.
            if (!mesh->uvMaps.empty()) { err = "uvpreserve: el cubo ya tiene capas UV editables"; return false; }
            mesh->uvExtra.resize(2);
            mesh->uvExtra[1].resize((size_t)mesh->vertexSize * 2);
            for (int v = 0; v < mesh->vertexSize; ++v) {
                mesh->uvExtra[1][v*2] = 0.01f * v;
                mesh->uvExtra[1][v*2+1] = mesh->uv[v*2+1];
            }
            const auto capture = [](const Mesh& m) {
                std::vector<float> uv;
                for (size_t f = 0; f < m.faces3d.size(); ++f)
                    for (size_t c = 0; c < m.faces3d[f].idx.size(); ++c) {
                        const int v = m.faces3d[f].idx[c];
                        uv.insert(uv.end(), m.uv + v*2, m.uv + v*2+2);
                        uv.insert(uv.end(), m.uvExtra[1].begin() + v*2, m.uvExtra[1].begin() + v*2+2);
                    }
                return uv;
            };
            const std::vector<float> before = capture(*mesh);
            PolyMesh displacedBefore;
            W3dMeshPolyEvaluated(mesh, displacedBefore);
            extern void LayoutShade(bool);
            LayoutShade(true);
            if (mesh->uvExtra.size() < 2 || mesh->uvExtra[1].size() != (size_t)mesh->vertexSize * 2 ||
                before != capture(*mesh)) { err = "uvpreserve: Sombreado suave cambió las coordenadas UV"; return false; }
            PolyMesh displacedAfter;
            W3dMeshPolyEvaluated(mesh, displacedAfter);
            if (!mesh->genValid || displacedBefore.Fuv != displacedAfter.Fuv ||
                displacedBefore.F.size() != displacedAfter.F.size() || displacedBefore.F.size() != mesh->faces3d.size()) {
                err = "uvpreserve: el mapa UV del modificador cambió con el sombreado"; return false;
            }
            for (size_t f = 0; f < displacedBefore.F.size(); ++f) {
                if (mesh->faces3d[f].smooth != 1) { err = "uvpreserve: no se suavizó el cubo"; return false; }
                for (size_t c = 0; c < displacedBefore.F[f].size(); ++c)
                    if ((displacedBefore.P[displacedBefore.F[f][c]] - displacedAfter.P[displacedAfter.F[f][c]]).LengthSq() > 1e-8f) {
                        err = "uvpreserve: el relieve se deformó con el sombreado"; return false;
                    }
            }
            return true;
        }
        if (operation == "subdivision") {
            DuplicateActiveUVMap(mesh);
            if (mesh->uvMaps.size() < 2) { err = "uvpreserve: no se pudieron preparar las dos capas"; return false; }
            for (size_t i = 0; i < mesh->uvMaps[0]->uv.size(); i += 2)
                mesh->uvMaps[0]->uv[i] = mesh->uvMaps[0]->uv[i] * 0.5f + 0.04f * (i / 2);
            std::vector<UVMap> expected;
            for (size_t k = 0; k < mesh->uvMaps.size(); ++k) {
                const UVMap& source = *mesh->uvMaps[k];
                expected.push_back(UVMap(source.name));
                std::vector<float>& result = expected.back().uv;
                size_t offset = 0;
                for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
                    const size_t n = mesh->faces3d[f].idx.size();
                    for (size_t c = 0; c < n; ++c) {
                        float quad[8];
                        for (int axis = 0; axis < 2; ++axis) {
                            const float center = source.uv[offset + c*2 + axis];
                            float sum = 0.0f;
                            for (size_t i = 0; i < n; ++i) sum += source.uv[offset + i*2 + axis];
                            quad[axis] = center;
                            quad[2+axis] = 0.5f * (center + source.uv[offset + ((c+1)%n)*2 + axis]);
                            quad[4+axis] = sum / n;
                            quad[6+axis] = 0.5f * (center + source.uv[offset + ((c+n-1)%n)*2 + axis]);
                        }
                        result.insert(result.end(), quad, quad + 8);
                    }
                    offset += n*2;
                }
            }
            const int active = mesh->uvActiveMap;
            mesh->ApplyActiveModifier();
            if (mesh->uvActiveMap != active || mesh->uvMaps.size() != expected.size()) {
                err = "uvpreserve: Aplicar Subdivisión perdió una capa o cambió la capa activa"; return false;
            }
            for (size_t k = 0; k < expected.size(); ++k) {
                const UVMap& actual = *mesh->uvMaps[k];
                if (expected[k].name != actual.name || expected[k].uv.size() != actual.uv.size()) {
                    err = "uvpreserve: cambió el nombre o el tamaño de una capa"; return false;
                }
                if ((int)k != active &&
                    (k >= mesh->uvExtra.size() || mesh->uvExtra[k].size() != (size_t)mesh->vertexSize * 2)) {
                    err = "uvpreserve: falta una capa secundaria en la vista previa"; return false;
                }
                size_t corner = 0;
                for (size_t f = 0; f < mesh->faces3d.size(); ++f)
                    for (size_t c = 0; c < mesh->faces3d[f].idx.size(); ++c, ++corner) {
                        const int v = mesh->faces3d[f].idx[c];
                        const float* visible = (int)k == active ? mesh->uv + v*2 : &mesh->uvExtra[k][v*2];
                        for (int axis = 0; axis < 2; ++axis)
                            if (fabsf(expected[k].uv[corner*2+axis] - actual.uv[corner*2+axis]) > 1e-6f ||
                                visible[axis] != actual.uv[corner*2+axis]) {
                                err = "uvpreserve: Subdivisión alteró una isla UV o la soldó con otra"; return false;
                            }
                    }
            }
            return true;
        }
        err = "uvpreserve: falta shade o subdivision";
        return false;
    }
    if (cmd == "displaceui") {
        std::string action; ss >> action;
        Properties* panel = (Properties*)TypeLeaf(rootViewport, 3);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!panel || !mesh) { err = "displaceui: faltan Propiedades y una malla"; return false; }
        PropsActive = panel;
        panel->activeTab = 4;
        panel->UpdateTabs();
        Frame();
        if (action == "add") { panel->propRowMod->actions[0](); return true; }
        if (action == "baked") {
            int faces, remaining;
            if (ss >> faces >> remaining && mesh->faces3d.size() == (size_t)faces &&
                mesh->modifiers.size() == (size_t)remaining) return true;
            err = "displaceui: Aplicar modificó otros elementos de la pila"; return false;
        }
        const int active = mesh->activeModifier;
        Modifier* mod = active >= 0 && active < (int)mesh->modifiers.size() ? mesh->modifiers[active] : NULL;
        if (!mod || mod->type != ModifierType::Displace) { err = "displaceui: falta Desplazar"; return false; }
        if (action == "apply") { panel->propBtnApplyMod->EditPropertie(); return true; }
        if (action == "actions") {
            PropListMeshParts* list = panel->propListModifiers;
            panel->propModifiers->open = true;
            panel->PosY = 0;
            extern void PropsLayoutDirty();
            PropsLayoutDirty();
            Frame();
            if (list->sideButtonsLeft || list->SideButtonX(list->sideBtn[2]->width) < list->width) {
                err = "displaceui: los botones deberían estar a la derecha"; return false;
            }
            for (int y = panel->y; y < panel->y + panel->height; ++y) {
                int top = 0;
                if (panel->ListIn(y, &top, NULL, NULL) != list) continue;
                const Button* options = list->sideBtn[2];
                const int x = panel->x + panel->PosX + borderGS * 2 + list->SideButtonX(options->width) + options->width / 2;
                const int optionY = top - GlobalScale + 2 * (list->sideBtn[0]->height + gapGS) + options->height / 2;
                panel->ClickIn(x, optionY);
                if (OpenMenu) return true;
                break;
            }
            err = "displaceui: no se abrió el menú de la lista"; return false;
        }
        if (action == "texture" || action == "material") {
            const unsigned char pixels[] = {0,0,0,255, 255,255,255,255, 0,0,0,255, 255,255,255,255};
            const char* path = action == "material" ? "mapa_altura_material_qa.png" : "mapa_altura_desplazar_qa.png";
            if (!w3dEngine::SavePNG(path, pixels, 2, 2, false)) {
                err = "displaceui: no se pudo preparar el mapa de altura"; return false;
            }
            if (action == "material") {
                Texture* loaded = TextureTake(path);
                if (!loaded || mesh->materialsGroup.empty() || !mesh->materialsGroup[0].material) {
                    TextureRelease(loaded);
                    err = "displaceui: no se pudo cargar la imagen desde material"; return false;
                }
                TextureSetIn(mesh->materialsGroup[0].material->texture, loaded);
                TextureRelease(loaded);
            }
            panel->propDisplaceTexture->EditPropertie();
            return true;
        }
        if (action == "acceptfile") {
            FileBrowser* browser = static_cast<FileBrowser*>(PopUpActive);
            if (!browser) { err = "displaceui: falta el explorador de texturas"; return false; }
            browser->Navigate(".", true);
            const std::string file = "mapa_altura_desplazar_qa.png";
            for (size_t i = 0; i < browser->entries.size(); ++i) {
                if (browser->entries[i].isDir || browser->entries[i].name != file) continue;
                browser->selected = (int)i;
                browser->AcceptNow();
                const std::string key = W3dTextureKey(W3dDisplaceTexturePath(*mod));
                W3dResourceItem resource;
                if (W3dViewRecInfo(W3D_VIEW_TEXTURES, key, &resource) && resource.loaded && resource.users > 0)
                    return true;
                err = "displaceui: Cargar no registró la imagen en la biblioteca"; return false;
            }
            err = "displaceui: el explorador no encontró el mapa de prueba"; return false;
        }
        if (action == "thumbnail") {
            panel->propDisplaceTexture->EditPropertie();
            extern void PropsUpdatePickerThumbnails();
            Frame();
            PropsUpdatePickerThumbnails();
            if (OpenMenu)
                for (size_t i = 0; i < OpenMenu->items.size(); ++i) {
                    const MenuItem* item = OpenMenu->items[i];
                    if (item->id >= 2 && item->green && item->thumb) return true;
                }
            err = "displaceui: falta la miniatura de la textura elegida"; return false;
        }
        if (action == "changed") {
            if (!mesh->genValid || !mod->displaceImage.source) {
                err = "displaceui: faltan textura o preview"; return false;
            }
            PolyMesh displaced, flat;
            W3dMeshPolyEvaluated(mesh, displaced);
            const bool shown = mod->showViewport;
            mod->showViewport = false;
            W3dMeshPolyEvaluated(mesh, flat);
            mod->showViewport = shown;
            if (flat.P.size() == displaced.P.size())
                for (size_t i = 0; i < flat.P.size(); ++i)
                    if ((flat.P[i] - displaced.P[i]).LengthSq() > 0.00001f) return true;
            err = "displaceui: el relieve desapareció tras editar la malla"; return false;
        }
        if (action == "coords") { panel->propDisplaceCoords->EditPropertie(); return true; }
        if (action == "direction") { panel->propDisplaceDirection->EditPropertie(); return true; }
        if (action == "strength") {
            float value;
            if (ss >> value && panel->propDisplaceStrength->value) { panel->propDisplaceStrength->Set(value); return true; }
        }
        if (action == "midlevel") {
            float value;
            if (ss >> value && panel->propDisplaceMidlevel->value) { panel->propDisplaceMidlevel->Set(value); return true; }
        }
        if (action == "group") {
            VertexGroup* group = new VertexGroup("Mascara QA");
            std::set<int> controls;
            for (int v = 0; v < mesh->vertexSize; ++v) {
                if (mesh->vertex[3*v] <= 0.0f) continue;
                const int cp = mesh->vertCtrlPoint.size() == (size_t)mesh->vertexSize ? mesh->vertCtrlPoint[v] :
                    mesh->posRep.size() == (size_t)mesh->vertexSize ? mesh->posRep[v] : v;
                if (controls.insert(cp).second) { group->verts.push_back(cp); group->weights.push_back(1.0f); }
            }
            mesh->vertexGroups.push_back(group);
            panel->propDisplaceGroup->EditPropertie();
            return true;
        }
        if (action == "invert" && panel->propDisplaceInvert->value) {
            panel->propDisplaceInvert->EditPropertie();
            return true;
        }
        if (action == "packed") {
            const DisplaceOptions& d = mod->displace;
            if (d.coordinates == DisplaceOptions::UV && d.direction == DisplaceOptions::Z &&
                fabsf(d.strength - 0.4f) < 0.0001f && fabsf(d.midlevel - 0.35f) < 0.0001f &&
                d.texture.find("textures/") == 0 && d.group == "Mascara QA" && d.invertGroup &&
                !mod->displaceImage.heightmap.empty()) return true;
            err = "displaceui: la textura integrada o los parámetros no se recuperaron"; return false;
        }
        if (action == "relief") {
            float expectedMin, expectedMax;
            if (ss >> expectedMin >> expectedMax && mesh->genValid && mesh->faces3d.size() == 1) {
                float low = 0.0f, high = 0.0f;
                for (int v = 0; v < mesh->genVertexSize; ++v) {
                    low = (std::min)(low, mesh->genVertex[v * 3 + 1]);
                    high = (std::max)(high, mesh->genVertex[v * 3 + 1]);
                }
                printf("      [displaceui] relieve %.4f a %.4f\n", low, high);
                if (fabsf(low - expectedMin) < 0.001f && fabsf(high - expectedMax) < 0.001f &&
                    mesh->genFacesSize == 96) return true;
            }
            err = "displaceui: relieve o subdivisión distintos de lo esperado"; return false;
        }
        err = "displaceui: control no disponible"; return false;
    }
    if (cmd == "wireframeui") {
        std::string action; ss >> action;
        Properties* panel = (Properties*)TypeLeaf(rootViewport, 3);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!panel || !mesh) { err = "wireframeui: faltan Propiedades y una malla"; return false; }
        PropsActive = panel;
        panel->activeTab = 4;
        panel->UpdateTabs();
        Frame();
        if (action == "add") { panel->propRowMod->actions[0](); return true; }
        if (action == "apply") { panel->propBtnApplyMod->EditPropertie(); return true; }
        const int index = mesh->activeModifier;
        Modifier* mod = index >= 0 && index < (int)mesh->modifiers.size() ? mesh->modifiers[index] : NULL;
        if (!mod || mod->type != ModifierType::Wireframe) { err = "wireframeui: falta Wireframe"; return false; }
        if (action == "triangles") {
            int count;
            if (ss >> count && mesh->genValid && mesh->genFacesSize == count * 3) return true;
            err = "wireframeui: triángulos generados = " + std::to_string(mesh->genFacesSize / 3);
            return false;
        }
        if (action == "check") {
            float thickness, offset;
            int boundary, replace, even, relative;
            const WireframeOptions& wire = mod->wireframe;
            if (ss >> thickness >> offset >> boundary >> replace >> even >> relative) {
                if (fabsf(wire.thickness - thickness) < 1e-5f && fabsf(wire.offset - offset) < 1e-5f &&
                    wire.boundary == (boundary != 0) && wire.replace == (replace != 0) &&
                    wire.even == (even != 0) && wire.relative == (relative != 0)) return true;
            }
            err = "wireframeui: parámetros distintos"; return false;
        }
        PropFloat* value = action == "thickness" ? panel->propWireThickness : action == "offset" ? panel->propWireOffset : NULL;
        float number;
        if (value && value->value && ss >> number) { value->Set(number); return true; }
        PropBool* flag = action == "boundary" ? panel->propWireBoundary : action == "replace" ? panel->propWireReplace :
            action == "even" ? panel->propWireEven : action == "relative" ? panel->propWireRelative : NULL;
        if (flag && flag->value) { flag->EditPropertie(); return true; }
        err = "wireframeui: control no disponible"; return false;
    }
    if (cmd == "decimateui") {
        std::string action; ss >> action;
        Properties* panel = (Properties*)TypeLeaf(rootViewport, 3);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!panel || !mesh) { err = "decimateui: hacen falta Propiedades y una malla activa"; return false; }
        PropsActive = panel;
        panel->activeTab = 4;
        panel->UpdateTabs();
        Frame();
        if (action == "add") { panel->propRowMod->actions[0](); return true; }
        if (action == "stack") {
            size_t count; if (!(ss >> count) || mesh->modifiers.size() != count) {
                err = "decimateui: cantidad de modificadores distinta"; return false;
            }
            return true;
        }
        if (action == "select") {
            size_t index; if (!(ss >> index) || index >= mesh->modifiers.size()) {
                err = "decimateui: índice de modificador inválido"; return false;
            }
            mesh->activeModifier = (int)index;
            return true;
        }
        const int index = mesh->activeModifier;
        Modifier* mod = index >= 0 && index < (int)mesh->modifiers.size() ? mesh->modifiers[index] : NULL;
        if (!mod || mod->type != ModifierType::Decimate) { err = "decimateui: Reducir malla no está activo"; return false; }
        if (action == "mode") { panel->propDecMode->EditPropertie(); return true; }
        if (action == "apply") { panel->propBtnApplyMod->EditPropertie(); return true; }
        if (action == "faces") {
            int want; if (!(ss >> want) || mod->decimateFaces != want) {
                err = "decimateui: caras evaluadas = " + std::to_string(mod->decimateFaces); return false;
            }
            return true;
        }
        PropFloat* field = action == "ratio" ? panel->propDecRatio :
            action == "iterations" ? panel->propDecIterations : action == "angle" ? panel->propDecAngle : NULL;
        if (field && field->value) {
            float value; if (!(ss >> value)) { err = "decimateui: falta el valor"; return false; }
            field->Set(value);
            return true;
        }
        PropBool* flag = action == "symmetry" ? panel->propDecSymmetry :
            action == "triangulate" ? panel->propDecTriangulate :
            action == "boundaries" ? panel->propDecPlanar[5] : NULL;
        if (flag && flag->value) { flag->EditPropertie(); return true; }
        err = "decimateui: el control no está visible"; return false;
    }
    if (cmd == "propertycolumnscheck") {
        Frame();
        Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
        if (!props) { err = "propertycolumnscheck: falta Propiedades"; return false; }
        GroupPropertie* card = props->propMaterial;
        PropButton* color = props->propBtnTexture;
        const std::vector<GroupPropertie*>::iterator group =
            std::find(props->GroupProperties.begin(), props->GroupProperties.end(), card);
        const std::vector<PropertieBase*>::iterator row =
            std::find(card->properties.begin(), card->properties.end(), color);
        if (group == props->GroupProperties.end() || row == card->properties.end() || !card->visible ||
            !card->open || !color->Selectable()) {
            err = "propertycolumnscheck: falta la fila de color del material";
            return false;
        }
        viewPortActive = props;
        props->focusInTabs = false;
        props->selectIndex = (int)(group - props->GroupProperties.begin());
        card->selectIndex = (int)(row - card->properties.begin());
        color->focusKb = -1;
        LayoutKeyPanelActive(LayoutKey::Right);
        const bool right = color->focusKb == 0;
        LayoutKeyPanelActive(LayoutKey::Left);
        const bool left = color->focusKb == -1;
        LayoutKeyPanelActive(LayoutKey::Left);
        const bool ok = right && left && card->open && card->selectIndex >= 0;
        if (!ok) err = "propertycolumnscheck: las flechas no recorren las columnas o cierran la tarjeta";
        return ok;
    }
    if (cmd == "texturefilterscheck") {
        std::string action;
        ss >> action;
        if (action == "invertcreate") {
            const unsigned char sample[] = {65, 127, 241, 177};
            std::vector<unsigned char> pixels;
            for (int i = 0; i < 4; ++i) pixels.insert(pixels.end(), sample, sample + 4);
            if (TexEditCreate("invert_test", pixels, 2, 2, true)) return true;
            err = "texturefilterscheck: falta la textura de prueba de Invertir colores";
            return false;
        }
        if (action == "inverted") {
            const std::string path = "textures/invert_test.png";
            Texture* texture = TextureTake(path);
            const TextureModifierStack& stack = TexModsGet(path);
            TexPixels source, result;
            const unsigned char original[] = {65, 127, 241, 177};
            const unsigned char inverse[] = {190, 128, 14, 177};
            const bool ok = texture && stack.size() == 1 && stack[0].type == TextureInvertColors &&
                TexEditSourcePixels(texture, source) && std::equal(original, original + 4, source.px) &&
                TexEditPixels(texture, result) && std::equal(inverse, inverse + 4, result.px);
            if (texture) TextureRelease(texture);
            if (!ok) err = "texturefilterscheck: RGB invertido, alfa, original o pila incorrectos";
            return ok;
        }
        const std::string basePath = "textures/filterbase.png";
        const std::string inputPath = "textures/filterinput.png";
        const size_t center = (2 * 7 + 3) * 4;
        if (action == "create") {
            std::vector<unsigned char> source(7 * 5 * 4, 64);
            for (size_t i = 3; i < source.size(); i += 4) source[i] = 255;
            for (int c = 0; c < 3; ++c) source[center + c] = 120;
            std::vector<unsigned char> input(2 * 2 * 4, 128);
            for (size_t i = 3; i < input.size(); i += 4) input[i] = 255;
            Texture* base = TexEditCreate("filterbase", source, 7, 5, false);
            Texture* over = TexEditCreate("filterinput", input, 2, 2, false);
            if (!base || !over) { err = "texturefilterscheck: no se crearon las texturas"; return false; }
            const TextureModifierType types[] = {TextureBlur, TextureGaussianBlur, TextureSharpen, TexturePixelate};
            for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); ++i) {
                TextureModifier filter(types[i]);
                filter.radiusX = i == 0 ? 1 : 2;
                filter.radiusY = 0;
                filter.blockSize = 3;
                TexPixels preview;
                if (!TexModsSet(base, TextureModifierStack(1, filter), false) || !TexEditPixels(base, preview)) {
                    err = "texturefilterscheck: no se evaluó el filtro";
                    return false;
                }
                bool ok;
                if (types[i] == TexturePixelate) {
                    int gpuW = 0, gpuH = 0;
                    TexPixels original;
                    ok = preview.w == 2 && preview.h == 2 && preview.px[0] == 66 && preview.px[3] == 255 &&
                        w3dEngine::TextureSize(base->iID, gpuW, gpuH) && gpuW == 2 && gpuH == 2 &&
                        w3dEngine::TexUsesNearest(base->iID) && TexEditSourcePixels(base, original) &&
                        original.w == 7 && original.h == 5 && original.px[center] == 120;
                } else {
                    const unsigned char* p = preview.px + center;
                    const unsigned char* adjacent = p - 4;
                    ok = p[3] == 255;
                    if (i == 0) ok = ok && p[0] == 83 && adjacent[0] == 83 && p[7 * 4] == 64;
                    if (i == 1) ok = ok && p[0] > adjacent[0] && adjacent[0] > p[-8] && p[-8] > 64;
                    if (i == 2) ok = ok && p[0] == 176 && adjacent[0] == 50;
                }
                if (!ok) {
                    err = std::string("texturefilterscheck: resultado inesperado de ") + TexModName(types[i]);
                    return false;
                }
            }
            TextureModifier mix(TextureMix);
            mix.mixSource = inputPath;
            mix.factor = 0.5f;
            const int expected[] = {96, 128, 32, 48, 112, 64, 96};
            for (int mode = 0; mode < 7; ++mode) {
                mix.blend = mode;
                TexPixels preview;
                if (!TexModsSet(base, TextureModifierStack(1, mix), false) || !TexEditPixels(base, preview) ||
                    abs(preview.px[0] - expected[mode]) > 1) {
                    err = std::string("texturefilterscheck: mezcla incorrecta en ") + TexModBlendName(mode);
                    return false;
                }
            }
            mix.blend = 3;
            mix.factor = 0;
            TexPixels factorZero;
            if (!TexModsSet(base, TextureModifierStack(1, mix), false) ||
                !TexEditPixels(base, factorZero) || !std::equal(source.begin(), source.end(), factorZero.px)) {
                err = "texturefilterscheck: factor cero cambió el original";
                return false;
            }
            mix.factor = 0.5f;
            if (!TexModsSet(base, TextureModifierStack(1, mix), false) ||
                TexModsCanMix(inputPath, basePath) || TexModsCanMix(basePath, basePath)) {
                err = "texturefilterscheck: se permitió el ciclo de texturas";
                return false;
            }
            TextureModifier loop(TextureMix);
            loop.mixSource = basePath;
            if (TexModsSet(over, TextureModifierStack(1, loop), false)) {
                err = "texturefilterscheck: se pudo guardar un ciclo indirecto";
                return false;
            }
            TextureModifier brighter(TextureBrightnessContrast);
            brighter.brightness = 0.25f;
            const unsigned previous = base->iID;
            TexPixels preview;
            if (!TexModsSet(over, TextureModifierStack(1, brighter), false) ||
                previous == base->iID || !TexEditPixels(base, preview) || abs(preview.px[0] - 56) > 1) {
                err = "texturefilterscheck: el cambio de entrada no llegó a la vista previa";
                return false;
            }
            return true;
        }
        Texture* base = TextureTake(basePath);
        if (!base) { err = "texturefilterscheck: no existe la textura del filtro"; return false; }
        const TextureModifierStack& stack = TexModsGet(basePath);
        const std::string expectedSource = action == "renamed" ? "textures/filterinputedit.png" : inputPath;
        if (action == "pixelate") {
            const TextureModifierStack before = stack;
            TextureModifier pixelate(TexturePixelate);
            pixelate.blockSize = 3;
            TextureModifier bright(TextureBrightnessContrast);
            bright.brightness = 0.25f;
            TextureModifierStack reduced(1, pixelate);
            reduced.push_back(bright);
            TexPixels original, preview, baked, restored;
            bool ok = TexModsSet(base, reduced, false) && TexEditPixels(base, preview) &&
                      preview.w == 2 && preview.h == 2 && preview.px[0] == 130 &&
                      TexModsBake(base, -1) && TexEditSourcePixels(base, baked) && baked.w == 2 &&
                      baked.h == 2 && baked.px[0] == 130;
            if (ok) {
                UndoUndo();
                ok = TexEditSourcePixels(base, original) && original.w == 7 && original.h == 5 &&
                     TexEditPixels(base, restored) && restored.w == 2 && restored.h == 2 &&
                     restored.px[0] == 130;
            }
            if (ok) ok = TexModsSet(base, before, false);
            TextureRelease(base);
            if (!ok) err = "texturefilterscheck: Pixelar no propago o no restauro las dimensiones";
            return ok;
        }
        if (action == "fit") {
            TextureModifier mix(TextureMix);
            mix.mixSource = inputPath;
            mix.mixFit = TextureContain;
            TexPixels contain, cover, repeated, moved, wrapped, clamped;
            bool ok = TexModsSet(base, TextureModifierStack(1, mix), false) && TexEditPixels(base, contain) &&
                      contain.px[0] == 64 && contain.px[center] >= 191;
            mix.mixFit = TextureCover;
            ok = ok && TexModsSet(base, TextureModifierStack(1, mix), false) && TexEditPixels(base, cover) &&
                cover.px[0] >= 191;
            mix.mixScaleX = mix.mixScaleY = 0.4f;
            mix.mixRotation = 90;
            mix.mixX = mix.mixY = 0.2f;
            ok = ok && TexModsSet(base, TextureModifierStack(1, mix), false) && TexEditPixels(base, moved) &&
                moved.px[0] == 64 && moved.px[(3 * 7 + 5) * 4] >= 191;
            mix.mixRepeat = true;
            ok = ok && TexModsSet(base, TextureModifierStack(1, mix), false) && TexEditPixels(base, repeated) &&
                repeated.px[0] >= 191;
            for (int i = 0; i < 2 && ok; ++i) {
                TextureModifier blur(i ? TextureGaussianBlur : TextureBlur);
                blur.radiusX = 4; blur.radiusY = 0;
                ok = TexModsSet(base, TextureModifierStack(1, blur), false) &&
                     TexEditPixels(base, clamped);
                blur.blurRepeat = true;
                ok = ok && TexModsSet(base, TextureModifierStack(1, blur), false) &&
                    TexEditPixels(base, wrapped) && wrapped.px[2 * 7 * 4] > clamped.px[2 * 7 * 4];
            }
            TextureModifier blur(TextureBlur);
            blur.blurRepeat = true;
            TextureModifierStack stack;
            stack.push_back(blur);
            stack.push_back(mix);
            ok = ok && TexModsSet(base, stack, false);
            TextureRelease(base);
            if (!ok) err = "texturefilterscheck: ajuste de imagen, transformacion o bordes repetidos incorrectos";
            return ok;
        }
        if (action == "fitpersist") {
            TexPixels preview;
            const bool ok = stack.size() == 2 && stack[0].blurRepeat &&
                stack[1].mixFit == TextureCover && stack[1].mixRepeat && stack[1].mixSource == inputPath &&
                stack[1].mixRotation == 90 && fabsf(stack[1].mixScaleY - 0.4f) < 0.001f &&
                fabsf(stack[1].mixX - 0.2f) < 0.001f && TexEditPixels(base, preview) && preview.px[0] >= 191;
            TextureRelease(base);
            if (!ok) err = "texturefilterscheck: no se guardaron los ajustes";
            return ok;
        }
        if (action == "arrows") {
            Frame();
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            PropertieBase* factor = NULL;
            int x = 0, y = 0;
            const bool visible = RowProperties(T("Factor"), x, y, &factor);
            GroupPropertie* card = NULL;
            int row = -1;
            if (props && visible) {
                for (size_t i = 0; i < props->GroupProperties.size(); ++i) {
                    GroupPropertie* candidate = props->GroupProperties[i];
                    const std::vector<PropertieBase*>::iterator found =
                        std::find(candidate->properties.begin(), candidate->properties.end(), factor);
                    if (found == candidate->properties.end()) continue;
                    props->selectIndex = (int)i;
                    card = candidate;
                    row = (int)(found - card->properties.begin());
                    break;
                }
            }
            if (!card || stack.size() != 1 || stack[0].factor != 1) {
                TextureRelease(base);
                err = "texturefilterscheck: falta el factor de mezcla";
                return false;
            }
            props->focusInTabs = false;
            card->selectIndex = row;
            viewPortActive = props;
            TexPixels original;
            const bool haveOriginal = TexEditPixels(base, original);
            LayoutKeyUI(LayoutKey::Left, x, y, false);
            LayoutKeyUI(LayoutKey::Left, x, y, true);
            const float tap = TexModsGet(basePath)[0].factor;
            SDL_Delay(1000);
            const bool held = LayoutPropertyArrowRepeat(-1);
            const float afterHold = TexModsGet(basePath)[0].factor;
            TexPixels live;
            const bool preview = haveOriginal && TexEditPixels(base, live) && live.px[0] > original.px[0];
            LayoutPropertyArrowRelease(-1);
            const float accepted = TexModsGet(basePath)[0].factor;
            const bool timing = cfg.liveTextureModifiers ?
                (preview && fabsf(tap - 0.99f) < 0.001f && afterHold < tap - 0.02f && afterHold == accepted) :
                (!preview && tap == 1 && afterHold == 1);
            const bool adjusted = card->open && held && timing && accepted < 0.97f;
            UndoUndo();
            const bool undone = TexModsGet(basePath)[0].factor == 1;

            Frame();
            viewPortActive = props;
            card->selectIndex = row;
            LayoutKeyPanelActive(LayoutKey::Left);
            LayoutPropertyArrowRelease(-1);
            const bool keypadTap = fabsf(TexModsGet(basePath)[0].factor - 0.99f) < 0.001f;
            LayoutKeyPanelActive(LayoutKey::Right);
            LayoutPropertyArrowRelease(+1);
            const bool keypad = keypadTap && TexModsGet(basePath)[0].factor == 1 && card->open;

            card->selectIndex = -1;
            LayoutKeyPanelActive(LayoutKey::Left);
            const bool closed = !card->open;
            LayoutKeyPanelActive(LayoutKey::Right);
            const bool ok = adjusted && undone && keypad && closed && card->open;
            TextureRelease(base);
            if (!ok) {
                std::ostringstream detail;
                detail << "texturefilterscheck: paso " << tap << ", mantenida " << afterHold
                       << ", repeticion " << held << ", vista previa " << preview << ", deshacer " << undone
                       << ", teclado " << keypad << ", cierre " << closed << ", apertura " << card->open;
                err = detail.str();
            }
            return ok;
        }
        if (action == "numeric") {
            int x, y;
            if (!RowProperties(T("Factor"), x, y, NULL)) return false;
            const auto typeNumber = []() {
                return TextFieldInputChar('0') && TextFieldInputChar('.') && TextFieldInputChar('3') && g_propFloatEditing;
            };
            ClickIn(x, y, 1);
            const float duringEdit = cfg.liveTextureModifiers ? 0.3f : 1.0f;
            const bool typed = typeNumber() && fabsf(TexModsGet(basePath)[0].factor - duringEdit) < 0.001f;
            NumEditCancel();
            const bool canceled = TexModsGet(basePath)[0].factor == 1;
            ClickIn(x, y, 1);
            const bool entered = typeNumber() && LayoutKeyPanelActive(LayoutKey::Enter) &&
                fabsf(TexModsGet(basePath)[0].factor - 0.3f) < 0.001f;
            UndoUndo();
            const bool undone = TexModsGet(basePath)[0].factor == 1;
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            bool slider = props && props->TouchSliderBuild(x, y);
            if (slider) {
                props->TouchSliderMove(-16, 0);
                slider = (TexModsGet(basePath)[0].factor < 1) == cfg.liveTextureModifiers;
                Frame();
                props->TouchSliderRelease();
                slider = slider && TexModsGet(basePath)[0].factor < 1;
                UndoUndo();
            }
            const bool ok = typed && canceled && entered && undone && slider && TexModsGet(basePath)[0].factor == 1;
            TextureRelease(base);
            if (!ok) err = "texturefilterscheck: el valor no se previsualizo o no se pudo cancelar";
            return ok;
        }
        if (action == "selector") {
            TextureModifier mix(TextureMix);
            const bool ok = TexModsSet(base, TextureModifierStack(1, mix), false);
            TextureRelease(base);
            return ok;
        }
        TexPixels original, preview;
        const int expected = action == "picked" ? 48 : 56;
        const bool ok = stack.size() == 1 && stack[0].type == TextureMix && stack[0].blend == 3 &&
            stack[0].mixSource == expectedSource && TexEditSourcePixels(base, original) &&
            TexEditPixels(base, preview) && original.px[0] == 64 && abs(preview.px[0] - expected) <= 1;
        TextureRelease(base);
        if (!ok) err = "texturefilterscheck: la referencia o el resultado de la mezcla no se conservaron";
        return ok;
    }
    if (cmd == "uvcanvascheck") {
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        if (!uv) { err = "uvcanvascheck: falta el editor UV"; return false; }
        std::string action;
        ss >> action;
        if (action == "saved") return fabsf(uv->canvasRotation - 30) < 0.01f;
        if (action == "texturekeys") {
            std::string texture;
            ss >> texture;
            Frame();
            const int button = BarRoleIdx(uv->BarButtons, BRUV_Texture);
            viewPortActive = uv;
            LayoutToggleBarActiveViewport();
            if (!LayoutMenuOpen()) LayoutKeyUI(LayoutKey::Down, 0, 0);
            for (size_t i = 0; i < uv->BarButtons.size() && uv->barFocusIndex != button; ++i)
                LayoutKeyUI(LayoutKey::Right, 0, 0);
            PopupMenu* grid = OpenMenu;
            if (button < 0 || uv->barFocusIndex != button || !grid || grid->gridCell <= 0 || grid->selectIndex != -1) {
                err = "uvcanvascheck: falta el selector de texturas en la barra";
                return false;
            }
            LayoutKeyUI(LayoutKey::Right, 0, 0);
            const bool toRight = OpenMenu != grid && uv->barFocusIndex != button;
            LayoutKeyUI(LayoutKey::Left, 0, 0);
            const bool back = OpenMenu == grid && grid->selectIndex == -1;
            LayoutKeyUI(LayoutKey::Left, 0, 0);
            const bool toLeft = OpenMenu != grid && uv->barFocusIndex != button;
            LayoutKeyUI(LayoutKey::Right, 0, 0);
            LayoutKeyUI(LayoutKey::Down, 0, 0);
            const bool entered = OpenMenu == grid && grid->selectIndex == 0;
            LayoutKeyUI(LayoutKey::Right, 0, 0);
            const bool inGrid = OpenMenu == grid && grid->selectIndex == 1;
            LayoutKeyUI(LayoutKey::Up, 0, 0);
            const bool toBar = OpenMenu == grid && grid->selectIndex == -1;
            LayoutKeyUI(LayoutKey::Down, 0, 0);
            const size_t slash = texture.find_last_of("/\\");
            const std::string name = slash == std::string::npos ? texture : texture.substr(slash + 1);
            int pos = -1;
            for (size_t i = 0; i < grid->items.size(); ++i)
                if (grid->items[i]->text == name || grid->items[i]->text == name + "*") { pos = (int)i; break; }
            for (int i = 0; i < pos; ++i) LayoutKeyUI(LayoutKey::Right, 0, 0);
            const bool picked = pos >= 0 && OpenMenu == grid && grid->selectIndex == pos;
            if (picked) LayoutKeyUI(LayoutKey::Enter, 0, 0);
            const bool ok = toRight && back && toLeft && entered && inGrid && toBar && picked &&
                            !LayoutMenuOpen() && UVTexProjectPath() == texture;
            if (!ok) err = "uvcanvascheck: no se pudo recorrer la barra y elegir una textura con las flechas";
            return ok;
        }
        if (action == "keys") {
            viewPortActive = uv;
            const int mode = uv->uvMode;
            const int interaction = InteractionMode;
            uv->canvasRotation = 7.5f;
            LayoutKeyViewport(W3dK_6, false);
            bool ok = uv->canvasRotation == 23;
            LayoutKeyViewport(W3dK_KP_4, false);
            ok = ok && uv->canvasRotation == 8;
            LayoutKeyViewport(W3dK_5, false);
            ok = ok && uv->canvasRotation == 0;
            ok = ok && UVObjectKeypadRotate(+1) && uv->canvasRotation == 15;
            ok = ok && UVObjectKeypadRotate(-1) && uv->canvasRotation == 0;
            LayoutKeyViewport(W3dK_TAB, false);
            ok = ok && uv->uvMode == UVModeTexture && InteractionMode == interaction;
            ok = ok && !UVObjectKeypadRotate(+1);
            LayoutKeyViewport(W3dK_TAB, false);
            if (!(ok && uv->uvMode == mode)) err = "uvcanvascheck: rotacion por teclas, numeral o Tab incorrectos";
            return ok && uv->uvMode == mode;
        }
        if (action == "menu") {
            Frame();
            uv->canvasRotation = 30;
            Button* view = BarRoleBtn(uv->BarButtons, BRUV_View);
            if (!view || !view->visible) { err = "uvcanvascheck: falta Vista"; return false; }
            ClickIn(view->sx + view->width / 2, view->sy + view->height / 2, 1);
            if (!OpenMenu || !OpenMenu->open) { err = "uvcanvascheck: Vista no abrio"; return false; }
            PopupMenu* menu = OpenMenu;
            const struct { const char* text; IconType icon; } expected[] = {
                { "Sync Selection", IconType::swap },
                { "Repeat Texture", IconType::texture },
                { "Unfiltered Texture", IconType::texture },
                { "Frame Selected", IconType::selection },
                { "Frame All", IconType::selection }
            };
            for (const auto& entry : expected) {
                bool found = false;
                for (const MenuItem* item : menu->items)
                    if (item->text == T(entry.text) && item->icon == (int)entry.icon) { found = true; break; }
                if (!found) { err = std::string("uvcanvascheck: icono de Vista incorrecto para ") + entry.text; return false; }
            }
            for (size_t i = 0; i < menu->items.size(); ++i) {
                if (menu->items[i]->text != T("Canvas Rotation")) continue;
                menu->selectIndex = (int)i;
                menu->EnsureVisible();
                const int x = menu->x + menu->width - borderGS - RowHeightGS - gapGS - 40 * GlobalScale;
                const int y = menu->y + borderGS + (menu->title.empty() ? 0 : RowHeightGS + gapGS) +
                    ((int)i - menu->scroll) * (RowHeightGS + gapGS) + RowHeightGS / 2;
                ClickIn(x, y, 1);
                if (NumEditActive() || !PopUpActive || !g_activeTextField || !g_activeTextField->numeric ||
                    !TextFieldInputChar('0')) break;
                PopUpActive->KeyInText(true);
                if (uv->canvasRotation == 0 && !NumEditActive()) return true;
                break;
            }
            err = "uvcanvascheck: un clic no permitio escribir cero";
            return false;
        }
        const float cx = uv->x + uv->width * 0.5f, cy = uv->y + 0.5f * (uv->height + uv->BarTopOffset());
        uv->ResetPinchRotation();
        uv->canvasRotation = 0;
        uv->event_finger_pinch(cx, cy, 0, 0, 100, 0, 98.4808f, 17.3648f);
        if (uv->canvasRotation != 0) { err = "uvcanvascheck: roto antes del umbral"; return false; }
        uv->event_finger_pinch(cx, cy, 0, 0, 98.4808f, 17.3648f, 70.7107f, 70.7107f);
        if (fabsf(uv->canvasRotation - 30) > 0.01f) { err = "uvcanvascheck: falta giro libre del lienzo"; return false; }
        int centerX, centerY, u, v;
        UVScreenOfUV(uv, 0.5f, 0.5f, centerX, centerY);
        UVScreenOfUV(uv, 1, 0.5f, u, v);
        if (u <= centerX || v <= centerY) { err = "uvcanvascheck: no giro la proyeccion UV"; return false; }
        return true;
    }
    if (cmd == "texturemodscheck") {
        std::string action;
        ss >> action;
        const std::string original = "textures/modsource.png", duplicate = "textures/modsource_2.png";
        std::vector<unsigned char> source(8 * 8 * 4);
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            unsigned char* px = &source[(y * 8 + x) * 4];
            px[0] = (unsigned char)(16 + x * 26);
            px[1] = (unsigned char)(32 + y * 22);
            px[2] = 64;
            px[3] = 177;
        }
        if (action == "create") {
            Texture* tex = TexEditCreate("modsource", source, 8, 8, true);
            if (tex && tex->path == original) return true;
            err = "texturemodscheck: no se creó el original";
            return false;
        }
        if (action == "heightmap") {
            Texture* height = TexEditCreate("modheightmemory", source, 8, 8, true);
            TextureModifier modifier(TextureBrightnessContrast);
            modifier.brightness = 0.25f;
            if (!height || !TexModsSet(height, TextureModifierStack(1, modifier), false)) {
                err = "texturemodscheck: no se creó el mapa de altura en memoria";
                return false;
            }
            TexPixels pixels;
            if (!TexEditPixels(height, pixels)) { err = "texturemodscheck: sin píxeles evaluados"; return false; }
            Modifier displace(ModifierType::Displace, "Displace");
            const int luminance = (54 * pixels.px[0] + 183 * pixels.px[1] + 19 * pixels.px[2] + 128) >> 8;
            if (!W3dDisplaceSetTexture(displace, height->path) ||
                displace.displaceImage.width != 8 || displace.displaceImage.height != 8 ||
                displace.displaceImage.heightmap[0] != luminance) {
                err = "texturemodscheck: Desplazar no leyó el mapa evaluado que todavía está en memoria";
                return false;
            }
            return true;
        }
        if (action == "only" || action == "combined") {
            int view = -1;
            std::string id;
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            if (props) props->UpdateTabs();
            const bool selected = W3dResourceActive(&view, &id) && view == W3D_VIEW_TEXTURES && id == duplicate;
            const bool only = action == "only";
            if (selected && (only ? (!ActiveObj && ObjSelects.empty()) : ActiveObj != NULL) &&
                UVTexProjectPath() == duplicate && UVShownTextureId(NULL) && props && props->BarTabs[4]->visible)
                return true;
            err = "texturemodscheck: selección, editor UV o pestaña de modificadores incorrecta";
            return false;
        }
        if (action == "count") {
            size_t expected = 0;
            ss >> expected;
            if (TexModsGet(duplicate).size() == expected) return true;
            err = "texturemodscheck: cantidad de modificadores incorrecta";
            return false;
        }
        if (action == "stackmenu") {
            Frame();
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            if (props) {
                const int x = props->x + props->width / 2;
                for (int y = props->y; y < props->y + props->height; ++y) {
                    PropertieBase* row = props->PropInPoint(x, y);
                    if (!row || row->GetType() != PropertyType::List ||
                        row->name != T("Texture Modifiers")) continue;
                    if (props->MenuContext(x, y + borderGS + RowHeightGS / 2)) return true;
                    break;
                }
            }
            err = "texturemodscheck: no abrió el menú de la pila";
            return false;
        }
        if (action == "dropdown" || action == "paintmode") {
            Frame();
            UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
            const bool paintMode = action == "paintmode";
            Button* button = uv ? BarRoleBtn(uv->BarButtons, paintMode ? BRUV_Mode : BRUV_Texture) : NULL;
            if (button) {
                ClickIn(button->sx + button->width / 2, button->sy + button->height / 2, 1);
                Frame();
                if (paintMode && LayoutMenuOpen()) return true;
                if (OpenMenu) for (size_t i = 0; i < OpenMenu->items.size(); ++i) {
                    MenuItem* item = OpenMenu->items[i];
                    if (item->id >= 9001 && item->thumb && item->thumbW == 8 && item->thumbH == 8) return true;
                }
            }
            err = paintMode ? "texturemodscheck: falta el menú de modo de la textura" :
                              "texturemodscheck: no aparece la vista previa en el desplegable";
            return false;
        }
        Texture* a = TextureTake(original);
        Texture* b = TextureTake(duplicate);
        TexPixels aPixels, base, evaluated;
        if (!a || !b || a == b || !TexEditSourcePixels(a, aPixels) || !TexEditSourcePixels(b, base) ||
            aPixels.w != 8 || aPixels.h != 8 || base.w != 8 || base.h != 8 ||
            !std::equal(source.begin(), source.end(), aPixels.px) ||
            !std::equal(source.begin(), source.end(), base.px) || TexModsActive(a->path)) {
            err = "texturemodscheck: la copia o el original cambiaron sus píxeles base";
            return false;
        }
        if (action == "beginramp" || action == "begincurve" || action == "beginnormal") {
            const TextureModifierType type = action == "beginramp" ? TextureColorRamp :
                                             action == "begincurve" ? TextureRGBCurve : TextureHeightToNormal;
            const bool ok = TexModsSet(b, TextureModifierStack(1, TextureModifier(type)), false);
            TextureRelease(a); TextureRelease(b);
            if (!ok) err = "texturemodscheck: no se pudo preparar el modificador";
            return ok;
        }
        if (action == "ramp") {
            Frame();
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            if (!props) { err = "texturemodscheck: no hay Propiedades"; return false; }
            const int x = props->x + props->width / 2;
            int top = -1;
            for (int y = props->y; y < props->y + props->height; ++y)
                if (TextureRampRow(*props, props->PropInPoint(x, y))) { top = y; break; }
            if (top < 0 || !LayoutDoubleClickUI(x, top + GlobalScale * 4)) {
                err = "texturemodscheck: el doble clic no agregó un punto en la rampa";
                return false;
            }
            const TextureModifierStack& stack = TexModsGet(duplicate);
            if (stack[0].points[0].size() != 3) { err = "texturemodscheck: cantidad de puntos incorrecta"; return false; }
            const float before = stack[0].points[0][1].x;
            ClickIn(x, top + GlobalScale * 15, 1);
            props->button_right();
            props->key_down_return();
            props->button_left();
            props->key_down_return();
            if (stack[0].points[0][1].x != before || stack[0].points[0][2].x >= 1.0f) {
                err = "texturemodscheck: no se pudo elegir y mover un punto con las flechas";
                return false;
            }
            if (!props->TouchSliderBuild(x, top + GlobalScale * 15)) {
                err = "texturemodscheck: el punto no respondió al arrastre táctil";
                return false;
            }
            props->TouchSliderMove(props->width, 0);
            const bool live = stack[0].points[0][2].x == 1.0f && stack[0].points[0][1].x >= 0.98f;
            if (cfg.liveTextureModifiers ? !live : stack[0].points[0][1].x != before) {
                err = "texturemodscheck: la rampa se recalculó en el momento incorrecto";
                return false;
            }
            Frame();
            props->TouchSliderRelease();
            const bool applied = stack[0].points[0][2].x == 1.0f && stack[0].points[0][1].x >= 0.98f &&
                TexEditPixels(b, evaluated) && evaluated.px[48] != source[48];
            TextureRelease(a); TextureRelease(b);
            if (!applied) { err = "texturemodscheck: la rampa no se aplicó al soltar"; return false; }
            return true;
        }
        if (action == "curve") {
            Frame();
            Properties* props = (Properties*)TypeLeaf(rootViewport, 3);
            if (!props) return false;
            int top = -1, span = 0;
            int center = props->x + props->width / 2;
            for (int y = props->y; y < props->y + props->height; ++y) {
                PropertieBase* row = props->PropInPoint(center, y);
                if (TextureCurveRow(*props, row)) { top = y; span = row->width; break; }
            }
            if (top < 0 || FalloffEditorActive()) { err = "texturemodscheck: falta la curva en Propiedades"; return false; }
            const int pad = 7 * GlobalScale;
            span -= bordersGS + 2 * pad;
            CurveGraph box(props->x + props->PosX + 2 * borderGS + pad, top + pad, span,
                           (std::max)(76 * GlobalScale, (std::min)(128 * GlobalScale, span)));
            int x, y; box.ToScreen(0, 0, x, y);
            props->ClickIn(x, y);
            props->event_mouse_motion(x, y - box.height * 2 / 3);
            if (!TexEditPixels(b, evaluated) || (evaluated.px[0] > source[0] + 30) != cfg.liveTextureModifiers) {
                err = "texturemodscheck: la curva se recalculó en el momento incorrecto";
                return false;
            }
            Frame();
            TextureCurveRelease(*props);
            TexPixels applied;
            if (!TexEditPixels(b, applied) || applied.px[0] <= source[0] + 30) {
                err = "texturemodscheck: la curva no se aplicó al soltar";
                return false;
            }
            UndoUndo();
            TexPixels restored;
            if (!TexEditPixels(b, restored) || !std::equal(source.begin(), source.end(), restored.px)) {
                err = "texturemodscheck: Deshacer no restaur? la curva";
                return false;
            }
            UndoRedo();
            Frame();
            float hx, hy;
            TexModCurve(TexModsGet(duplicate)[0], 0).HandlePosition(0, 1, hx, hy);
            box.ToScreen(hx, hy, x, y);
            props->ClickIn(x, y);
            props->event_mouse_motion(x, y - 10);
            TextureCurveRelease(*props);
            if (!TexModsGet(duplicate)[0].points[0][0].handles[1].manual) {
                err = "texturemodscheck: no guard? el manejador arrastrado";
                return false;
            }
            box.ToScreen(0.55f, 0.2f, x, y);
            if (!props->DoubleClick(x, y) || TexModsGet(duplicate)[0].points[0].size() != 3) {
                err = "texturemodscheck: no insert? un punto con doble clic";
                return false;
            }
            Frame();
            const W3dFalloff curve = TexModCurve(TexModsGet(duplicate)[0], 0);
            box.ToScreen(0.8f, curve.Eval(0.8f), x, y);
            props->ClickIn(x, y);
            Frame();
            bool set = false;
            for (size_t g = 0; g < props->GroupProperties.size() && !set; ++g) {
                GroupPropertie* group = props->GroupProperties[g];
                if (!group->visible || !group->open) continue;
                for (size_t r = 0; r < group->properties.size() && !set; ++r) {
                    PropertieBase* row = group->properties[r];
                    if (row->GetType() != PropertyType::ButtonRow) continue;
                    PropButtonRow* buttons = static_cast<PropButtonRow*>(row);
                    for (size_t k = 0; k < buttons->buttons.size(); ++k) {
                        Button* button = buttons->buttons[k];
                        if (button->visible && button->icon == IconType::interp_constant) {
                            buttons->Fire((int)k);
                            set = true;
                            break;
                        }
                    }
                }
            }
            if (!set || TexModsGet(duplicate)[0].points[0][1].segment != CurveSegmentConstant) {
                err = "texturemodscheck: no se pudo hacer constante solo el tramo seleccionado";
                return false;
            }
            TextureRelease(a); TextureRelease(b);
            return true;
        }
        if (action == "rampcolor") {
            if (!TexEditPixels(b, evaluated)) return false;
            if (!colorPicker || !colorPicker->target) { err = "texturemodscheck: no abri? el color"; return false; }
            const unsigned before = b->iID;
            if (!colorPicker->HexApply("FF5500") || (b->iID != before) != cfg.liveTextureModifiers) {
                err = "texturemodscheck: el color se recalculó en el momento incorrecto";
                return false;
            }
            colorPicker->Key(LayoutKey::Cancel);
            TexPixels canceled;
            if (!TexEditPixels(b, canceled) || !std::equal(evaluated.px, evaluated.px + source.size(), canceled.px)) {
                err = "texturemodscheck: cancelar no restaur? la rampa";
                return false;
            }
            TextureRelease(a); TextureRelease(b);
            return true;
        }
        if (action == "bake") {
            const size_t count = TexModsGet(duplicate).size();
            if (count < 2 || !TexModsBake(b, 0) || TexModsGet(duplicate).size() + 1 != count) {
                err = "texturemodscheck: aplicar uno cambió la cantidad de modificadores restante";
                return false;
            }
            UndoUndo();
            if (!TexEditPixels(b, evaluated) || !TexModsBake(b, -1) || !TexModsGet(duplicate).empty()) {
                err = "texturemodscheck: no se pudo hornear la pila";
                return false;
            }
            TexPixels baked;
            if (!TexEditSourcePixels(b, baked) || !std::equal(evaluated.px, evaluated.px + source.size(), baked.px) ||
                std::equal(source.begin(), source.end(), baked.px)) {
                err = "texturemodscheck: el original no tomó el resultado de la pila";
                return false;
            }
            UndoUndo();
            TexPixels restored;
            if (TexModsGet(duplicate).empty() || !TexEditSourcePixels(b, restored) ||
                !std::equal(source.begin(), source.end(), restored.px)) {
                err = "texturemodscheck: Deshacer no restauró el original y la pila";
                return false;
            }
            TextureRelease(a); TextureRelease(b);
            return true;
        }
        if (action == "curvepersist" || action == "method") {
            const TextureModifierStack& stack = TexModsGet(duplicate);
            const bool ok = stack.size() == 1 && (action == "method" ?
                stack[0].type == TextureHeightToNormal && stack[0].method == 1 :
                stack[0].type == TextureRGBCurve && stack[0].points[0].size() == 3 &&
                stack[0].points[0][1].segment == CurveSegmentConstant &&
                stack[0].points[0][0].handles[1].manual &&
                TexEditPixels(b, evaluated) && evaluated.px[0] > source[0] + 30);
            TextureRelease(a); TextureRelease(b);
            if (!ok) err = "texturemodscheck: no se conservó el ajuste";
            return ok;
        }
        const int sample = (3 * 8 + 3) * 4;
        if (action == "evaluate") {
            if (TexModsGet(duplicate).size() != 1 || TexModsGet(duplicate)[0].type != TextureGrayscale) {
                err = "texturemodscheck: el menú de Propiedades no agregó Escala de grises";
                return false;
            }
            for (int i = 0; i <= TextureHeightToNormal; ++i) {
                TextureModifier m((TextureModifierType)i);
                if (m.type == TextureColorRamp) {
                    m.points[0][0].rgba[0] = m.points[0][1].rgba[0] = 1;
                    m.points[0][0].rgba[1] = m.points[0][1].rgba[1] = 0;
                    m.points[0][0].rgba[2] = m.points[0][1].rgba[2] = 0;
                }
                if (m.type == TextureRGBCurve) {
                    m.points[0][0] = TextureControlPoint(0, 1);
                    m.points[0][1] = TextureControlPoint(1, 0);
                }
                if (m.type == TextureBrightnessContrast) m.brightness = 0.1f;
                if (m.type == TextureHueSaturationValue) m.saturation = 0;
                if (!TexModsSet(b, TextureModifierStack(1, m), false) || !TexEditPixels(b, evaluated)) {
                    err = "texturemodscheck: error al evaluar el modificador";
                    return false;
                }
                const unsigned char* p = evaluated.px + sample;
                bool ok = p[3] == 177;
                switch (m.type) {
                    case TextureGrayscale: ok = ok && p[0] == p[1] && p[0] == p[2]; break;
                    case TextureColorRamp: ok = ok && p[0] == 255 && p[1] == 0 && p[2] == 0; break;
                    case TextureRGBCurve: ok = ok && abs(p[0] + source[sample] - 255) <= 1; break;
                    case TextureBrightnessContrast: ok = ok && abs(p[0] - source[sample] - 26) <= 1; break;
                    case TextureHueSaturationValue: ok = ok && p[0] == source[sample + 1] && p[1] == p[0] && p[2] == p[0]; break;
                    case TextureHeightToNormal: ok = ok && p[0] < 128 && p[1] < 128 && p[2] > 245; break;
                    default: ok = false;
                }
                if (!ok) { err = std::string("texturemodscheck: resultado incorrecto de ") + TexModName(m.type); return false; }
            }
            TextureModifierStack stack;
            for (int i = 0; i <= TextureHeightToNormal; ++i) stack.push_back(TextureModifier((TextureModifierType)i));
            stack[TextureBrightnessContrast].contrast = 0.15f;
            stack[TextureHeightToNormal].method = 1;
            stack[TextureHeightToNormal].strength = 3.5f;
            if (!TexModsSet(b, stack)) { err = "texturemodscheck: no se aplicó la pila"; return false; }
            UndoUndo();
            if (TexModsGet(b->path).size() != 1) { err = "texturemodscheck: no deshizo la pila"; return false; }
            UndoRedo();
        }
        const TextureModifierStack& stack = TexModsGet(b->path);
        if (stack.size() != TextureHeightToNormal + 1 || stack[TextureHeightToNormal].method != 1 ||
            stack[TextureHeightToNormal].strength != 3.5f || stack[TextureBrightnessContrast].contrast != 0.15f ||
            !TexEditPixels(b, evaluated) || evaluated.px[sample] >= 128 || evaluated.px[sample+1] >= 128) {
            err = "texturemodscheck: faltan parámetros o cambió la salida de la pila";
            return false;
        }
        TextureRelease(a);
        TextureRelease(b);
        return true;
    }
    if (cmd == "sculptslantcheck") {
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        Mesh* mesh = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!vp || !mesh || InteractionMode != SculptMode || !mesh->uv || mesh->faces3d.size() != 256) {
            err = "sculptslantcheck: falta el plano subdividido en Escultura";
            return false;
        }
        vp->SetViewpoint(Viewpoint::top);
        Frame();
        vp->BindView();
        Matrix4 world;
        mesh->GetWorldMatrix(world);
        float startX, startY, endX, endY;
        if (!vp->ProjectPoint(world * Vector3(0, 0, -0.85f), startX, startY) ||
            !vp->ProjectPoint(world * Vector3(0, 0, 0.85f), endX, endY)) {
            err = "sculptslantcheck: no se pudo proyectar el trazo";
            return false;
        }
        const int x = vp->x + (int)roundf(startX);
        const int y0 = vp->y + (int)roundf(startY), y1 = vp->y + (int)roundf(endY);
        if (abs(y0 - y1) < 60 || fabsf(startX - endX) > 1.0f) {
            err = "sculptslantcheck: proyección inesperada del plano";
            return false;
        }
        // Compare corners so flat-shading splits in the render vertices do not count as topology changes.
        const auto captureCorners = [&mesh](int width) {
            std::vector<GLfloat> result;
            const GLfloat* data = width == 3 ? mesh->vertex : mesh->uv;
            for (const MeshFace& face : mesh->faces3d) {
                for (int v : face.idx)
                    result.insert(result.end(), data + v * width, data + (v + 1) * width);
            }
            return result;
        };
        const std::vector<GLfloat> original = captureCorners(3);
        const std::vector<GLfloat> uv = captureCorners(2);
        SculptDyntopo() = false;
        SculptSelectBrush(SculptDraw);
        BrushGet().radiusPx = 14.0f;
        BrushGet().force = 0.7f;
        extern bool LayoutMoveVirtualPaint(int, int);
        std::vector<GLfloat> dense;
        for (int stride : {1, abs(y0 - y1)}) {
            if (!LayoutClickViewport(x, y0)) {
                err = "sculptslantcheck: no comenzó el trazo";
                return false;
            }
            const int direction = y1 > y0 ? 1 : -1;
            for (int i = stride; i < abs(y0 - y1); i += stride)
                LayoutMoveVirtualPaint(x, y0 + direction * i);
            LayoutMoveVirtualPaint(x, y1);
            LayoutReleaseViewport(x, y1);
            const std::vector<GLfloat> current = captureCorners(3);
            if (mesh->faces3d.size() != 256 || current.size() != original.size() ||
                captureCorners(2) != uv) {
                err = "sculptslantcheck: el trazo cambió la topología o las UV";
                return false;
            }
            const bool first = dense.empty();
            int covered = 0, expected = 0;
            for (size_t i = 0; i < original.size(); i += 3) {
                if (fabsf(original[i]) > 1e-5f || fabsf(original[i + 2]) > 0.76f) continue;
                ++expected;
                if (current[i + 1] - original[i + 1] > 0.001f) ++covered;
            }
            printf("      [sculptslantcheck] salto %d px, cobertura %d/%d\n", stride, covered, expected);
            if (expected < 10 || covered < expected) {
                err = "sculptslantcheck: quedaron huecos en el centro del trazo";
                return false;
            }
            if (first) dense = current;
            else if (!std::equal(dense.begin(), dense.end(), current.begin(), [](float a, float b) {
                return fabsf(a - b) < 1e-5f;
            })) {
                err = "sculptslantcheck: el trazo depende del espaciado de los eventos del puntero";
                return false;
            }
            UndoUndo();
            if (captureCorners(3) != original) {
                err = "sculptslantcheck: Deshacer no restauró la superficie";
                return false;
            }
        }
        return true;
    }
    if (cmd == "sculptdyntopocheck") {
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        Mesh* mesh = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!vp || !mesh || InteractionMode != SculptMode || mesh->faces3d.size() != 1) {
            err = "sculptdyntopocheck: falta un plano sin subdividir en Escultura"; return false;
        }
        vp->SetViewpoint(Viewpoint::top);
        Frame();
        const float halfSize = fabsf(mesh->vertex[0]);
        const int x = vp->x + vp->width / 2, y = vp->y + vp->height / 2;
        const int path[][2] = {{-132, 52}, {-68, -105}, {64, -70}, {124, 38}, {42, 112}};
        BrushGet().radiusPx = 37.0f;
        BrushGet().force = 1.0f;
        SculptDyntopo() = true;
        if (!LayoutClickViewport(x + path[0][0], y + path[0][1])) {
            err = "sculptdyntopocheck: no empezó el trazo"; return false;
        }
        const size_t first = mesh->faces3d.size();
        extern bool LayoutMoveVirtualPaint(int, int);
        for (size_t leg = 1; leg < sizeof(path) / sizeof(path[0]); ++leg) {
            for (int step = 1; step <= 12; ++step) {
                const int px = x + (path[leg - 1][0] * (12 - step) + path[leg][0] * step) / 12;
                const int py = y + (path[leg - 1][1] * (12 - step) + path[leg][1] * step) / 12;
                LayoutMoveVirtualPaint(px, py);
            }
        }
        LayoutReleaseViewport(x + path[4][0], y + path[4][1]);

        struct Use { int count = 0; int winding = 0; };
        std::map<std::pair<int, int>, Use> edges;
        std::set<int> verts;
        float quality = 1.0f, height = 0.0f;
        for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
            const std::vector<int>& ring = mesh->faces3d[f].idx;
            if (ring.size() != 3) { err = "sculptdyntopocheck: quedaron caras sin triangular"; return false; }
            Vector3 p[3];
            for (int k = 0; k < 3; ++k) {
                const int a = mesh->posRep[ring[k]], b = mesh->posRep[ring[(k + 1) % 3]];
                if (a == b) { err = "sculptdyntopocheck: triángulo degenerado"; return false; }
                const std::pair<int, int> edge((std::min)(a, b), (std::max)(a, b));
                ++edges[edge].count;
                edges[edge].winding += a < b ? 1 : -1;
                verts.insert(a);
                p[k] = Vector3(mesh->vertex[3*a], mesh->vertex[3*a + 1], mesh->vertex[3*a + 2]);
                height = (std::max)(height, fabsf(p[k].y));
            }
            const Vector3 a = p[1] - p[0], b = p[2] - p[0];
            const float q = 3.464101615f * Vector3::Cross(a, b).Length() /
                (a.LengthSq() + b.LengthSq() + (p[2] - p[1]).LengthSq());
            quality = (std::min)(quality, q);
        }
        for (const auto& edge : edges) {
            if (edge.second.count == 2 && edge.second.winding == 0) continue;
            const GLfloat* a = mesh->vertex + edge.first.first * 3;
            const GLfloat* b = mesh->vertex + edge.first.second * 3;
            bool perimeter = false;
            for (int k = 0; k < 3; k += 2) {
                if (fabsf(a[k] - b[k]) < 1e-4f && fabsf(fabsf(a[k]) - halfSize) < 1e-4f)
                    perimeter = true;
            }
            if (edge.second.count != 1 || !perimeter) {
                err = "sculptdyntopocheck: arista interior abierta o con conectividad incorrecta"; return false;
            }
        }
        const size_t faces = mesh->faces3d.size();
        printf("      [sculptdyntopocheck] primer toque %d caras, trazo %d caras, calidad mínima %.3f, relieve %.4f\n",
               (int)first, (int)faces, quality, height);
        if (first > 10 || faces <= 8 || faces > 240 || quality < 0.56f || height < 0.01f ||
            (int)verts.size() - (int)edges.size() + (int)faces != 1) {
            err = "sculptdyntopocheck: refinamiento, calidad o deformación fuera de rango"; return false;
        }
        UndoUndo();
        if (mesh->faces3d.size() != 1 || mesh->faces3d[0].idx.size() != 4) {
            err = "sculptdyntopocheck: deshacer no restauró el plano en un paso"; return false;
        }
        return true;
    }
    if (cmd == "sculptcheck") {
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        Mesh* mesh = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!vp || !mesh || InteractionMode != SculptMode) { err = "sculptcheck: falta el plano activo en Escultura"; return false; }
        if (SculptDyntopo() || SculptDetailPixels() != 24.0f || SculptSubtract() ||
            SculptRefinement() != SculptSplitCollapse || SculptCurrentBrush() != SculptDraw) {
            err = "sculptcheck: valores iniciales del pincel incorrectos"; return false;
        }
        vp->SetViewpoint(Viewpoint::top);
        Frame();
        const size_t original = mesh->faces3d.size();
        const int x = vp->x + vp->width / 2, y = vp->y + vp->height / 2;
        BrushGet().radiusPx = 78.0f;
        BrushGet().force = 0.2f;
        SculptDyntopo() = true;
        ClickIn(x, y, 1);
        const size_t split = mesh->faces3d.size();
        float up = 0.0f;
        for (int i = 0; i < mesh->vertexSize; ++i) up = (std::max)(up, mesh->vertex[i * 3 + 1]);
        printf("      [sculptcheck] caras %d -> %d, altura %.4f\n", (int)original, (int)split, up);
        if (split <= original || split > original + 4 || up <= 0.0001f) {
            err = "sculptcheck: Dyntopo no refinó el plano con el presupuesto de un toque"; return false;
        }
        for (size_t f = 0; f < split; ++f)
            if (mesh->faces3d[f].idx.size() != 3) { err = "sculptcheck: la zona no quedó triangulada"; return false; }
        UndoUndo();
        if (mesh->faces3d.size() != original) { err = "sculptcheck: deshacer no restauró la topología"; return false; }
        for (int i = 0; i < mesh->vertexSize; ++i)
            if (fabsf(mesh->vertex[i * 3 + 1]) > 0.0001f) { err = "sculptcheck: deshacer no restauró la superficie"; return false; }

        const SculptBrush newBrushes[] = {SculptClay, SculptDrawSharp};
        for (size_t b = 0; b < sizeof newBrushes / sizeof newBrushes[0]; ++b) {
            SculptSelectBrush(newBrushes[b]);
            for (int inverted = 0; inverted < 2; ++inverted) {
                if (inverted) KeyEv(SDLK_LCTRL, true, KMOD_LCTRL);
                ClickIn(x, y, 1);
                if (inverted) KeyEv(SDLK_LCTRL, false, KMOD_NONE);
                const float direction = ((b == 0) != (inverted != 0)) ? 1.0f : -1.0f;
                float relief = 0.0f;
                for (int i = 0; i < mesh->vertexSize; ++i)
                    relief = (std::max)(relief, mesh->vertex[i * 3 + 1] * direction);
                if (relief <= 0.0001f) {
                    err = "sculptcheck: Clay o Draw Sharp no respondió al sentido del pincel"; return false;
                }
                UndoUndo();
            }
        }
        SculptSelectBrush(SculptDraw);
        SculptSubtract() = true;
        ClickIn(x, y, 1);
        float down = 0.0f;
        for (int i = 0; i < mesh->vertexSize; ++i) down = (std::min)(down, mesh->vertex[i * 3 + 1]);
        printf("      [sculptcheck] altura en Restar %.4f\n", down);
        if (down >= -0.0001f) { err = "sculptcheck: Restar no hundió la superficie"; return false; }
        const auto low = [mesh]() {
            float value = 0.0f;
            for (int i = 0; i < mesh->vertexSize; ++i) value = (std::min)(value, mesh->vertex[i * 3 + 1]);
            return value;
        };
        SculptDyntopo() = false;
        SculptSubtract() = false;
        SculptSelectBrush(SculptFill);
        ClickIn(x, y, 1);
        if (low() <= down + 0.0001f) { err = "sculptcheck: Rellenar no levantó el pozo"; return false; }
        UndoUndo();
        KeyEv(SDLK_s, true, 0);
        KeyEv(SDLK_s, false, 0);
        if (SculptCurrentBrush() != SculptSmooth) { err = "sculptcheck: S no selecciona Smooth"; return false; }
        ClickIn(x, y, 1);
        if (low() <= down + 0.0001f) { err = "sculptcheck: Smooth no suavizó el pozo"; return false; }
        UndoUndo();
        SculptSelectBrush(SculptFlatten);
        ClickIn(x, y, 1);
        if (low() <= down + 0.0001f) { err = "sculptcheck: Aplanar no acercó la superficie al plano"; return false; }
        UndoUndo();
        KeyEv(SDLK_i, true, 0);
        KeyEv(SDLK_i, false, 0);
        if (SculptCurrentBrush() != SculptInflate) { err = "sculptcheck: I no selecciona Inflate"; return false; }
        SculptSubtract() = false;
        ClickIn(x, y, 1);
        if (low() <= down + 0.0001f) { err = "sculptcheck: Inflate no levantó la superficie"; return false; }
        UndoUndo();
        SculptSelectBrush(SculptDraw);
        SculptDyntopo() = true;
        BrushGet().force = 0.02f;
        for (int i = 0; i < 8; ++i) ClickIn(x, y, 1);
        SculptDetailPixels() = 128.0f;
        const size_t dense = mesh->faces3d.size();
        for (int i = 0; i < 5; ++i) ClickIn(x, y, 1);
        printf("      [sculptcheck] simplificación %d -> %d caras\n", (int)dense, (int)mesh->faces3d.size());
        if (mesh->faces3d.size() >= dense) { err = "sculptcheck: Dyntopo no redujo la malla densa"; return false; }
        if (mesh->uv && mesh->posRep.size() == (size_t)mesh->vertexSize) {
            for (int i = 0; i < mesh->vertexSize; ++i) {
                const int r = mesh->posRep[i];
                if (fabsf(mesh->uv[2*i] - mesh->uv[2*r]) > 1e-5f ||
                    fabsf(mesh->uv[2*i + 1] - mesh->uv[2*r + 1]) > 1e-5f) {
                    err = "sculptcheck: el refinamiento introdujo costuras en las UV del plano"; return false;
                }
            }
        }
        SculptDetailPixels() = 24.0f;
        SculptDyntopo() = false;
        if (!mesh->uv || mesh->uvActiveMap < 0) { err = "sculptcheck: la malla no tiene UV"; return false; }
        mesh->meshSmooth = true;
        for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
            const std::vector<int>& ring = mesh->faces3d[f].idx;
            for (size_t k = 0; k < ring.size(); ++k) {
                const std::string key = Mesh::SharpEdgeKey(mesh->vertex + ring[k] * 3,
                    mesh->vertex + ring[(k + 1) % ring.size()] * 3);
                mesh->sharpEdges.insert(key);
                if (f == 0) mesh->seamEdges.insert(key);
            }
        }
        for (size_t k = 0; k < mesh->faces3d[0].idx.size(); ++k)
            mesh->uvMaps[mesh->uvActiveMap]->uv[k * 2] += 0.25f;
        mesh->GenerateRender();
        const std::vector<GLfloat> beforeUV = mesh->uvMaps[mesh->uvActiveMap]->uv;
        const std::vector<GLfloat> beforeTouch(mesh->vertex, mesh->vertex + mesh->vertexSize * 3);
        const Vector3 beforeTouchView = vp->CurrentLens().fwd;
        SculptSelectBrush(SculptClay);
        Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y);
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
        SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
        for (int i = 1; i <= 3; ++i) {
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x + i * 19, y, x + (i - 1) * 19, y);
            SendFinger(SDL_FINGERMOTION, 1, x + i * 19, y, x + (i - 1) * 19, y);
        }
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x + 57, y);
        SendFinger(SDL_FINGERUP, 1, x + 57, y, x + 57, y);
        extern Uint32 g_lastFingerTicks;
        g_lastFingerTicks = 0; // The following steps use a mouse, not a synthesized duplicate.
        if ((vp->CurrentLens().fwd - beforeTouchView).LengthSq() > 1e-6f ||
            beforeUV != mesh->uvMaps[mesh->uvActiveMap]->uv ||
            (beforeTouch.size() == (size_t)mesh->vertexSize * 3 &&
             std::equal(beforeTouch.begin(), beforeTouch.end(), mesh->vertex))) {
            err = "sculptcheck: el trazo táctil no movió la superficie, cambió la cámara o alteró las UV"; return false;
        }
        for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
            const std::vector<int>& ring = mesh->faces3d[f].idx;
            const GLfloat* a = mesh->vertex + ring[0] * 3;
            const GLfloat* b = mesh->vertex + ring[1] * 3;
            const GLfloat* c = mesh->vertex + ring[2] * 3;
            const Vector3 expected = Vector3::Cross(Vector3(b[0]-a[0], b[1]-a[1], b[2]-a[2]),
                                                    Vector3(c[0]-a[0], c[1]-a[1], c[2]-a[2])).Normalized();
            for (size_t k = 0; k < ring.size(); ++k) {
                const GLbyte* n = mesh->normals + ring[k] * 3;
                if (expected.Dot(Vector3(n[0], n[1], n[2]).Normalized()) < 0.9998f) {
                    err = "sculptcheck: el sombreado suave cruzó un borde afilado durante el trazo"; return false;
                }
            }
        }
        UndoUndo();
        BrushGet().force = 1.0f;
        SculptSelectBrush(SculptGrab);
        SculptCursor cursor;
        SculptCursorProject(*vp, x, y, cursor);
        if (!cursor.hasCircle || !cursor.hasMarker) { err = "sculptcheck: falta el cursor o la marca de Grab"; return false; }
        const size_t triangles = mesh->faces3d.size();
        const std::vector<GLfloat> before(mesh->vertex, mesh->vertex + mesh->vertexSize * 3);
        if (!LayoutClickViewport(x - 20, y)) { err = "sculptcheck: OK no inicia el trazo"; return false; }
        extern bool LayoutMoveVirtualPaint(int, int);
        const bool dragged = LayoutMoveVirtualPaint(x + 20, y);
        LayoutReleaseViewport(x + 20, y);
        if (!dragged || triangles != mesh->faces3d.size() ||
            before.size() != (size_t)mesh->vertexSize * 3 ||
            std::equal(before.begin(), before.end(), mesh->vertex)) {
            err = "sculptcheck: el cursor de Symbian no esculpió sobre la topología existente";
            return false;
        }
        UndoUndo();
        if (before.size() != (size_t)mesh->vertexSize * 3 ||
            !std::equal(before.begin(), before.end(), mesh->vertex)) {
            err = "sculptcheck: Grab no se deshizo en un paso"; return false;
        }
        vp->ToolbarUpdate();
        Button* monitor = BarRoleBtn(vp->ToolButtons, TBR_View);
        if (!monitor || !monitor->visible) { err = "sculptcheck: falta el monitor con mouse"; return false; }
        const int mX = monitor->sx + monitor->width / 2, mY = monitor->sy + monitor->height / 2;
        ClickIn(mX, mY, 1);
        extern bool g_viewEditMode;
        if (!g_viewEditMode) { err = "sculptcheck: el monitor no cambió al modo vista"; return false; }
        const Vector3 forward = vp->CurrentLens().fwd;
        Moved(0, 0, x, y, gMouseX, gMouseY);
        SendButton(0, SDL_BUTTON_LEFT, true, x, y);
        for (int i = 1; i <= 4; ++i)
            Moved(0, SDL_BUTTON_LMASK, x + i * 12, y + i * 9, x + (i - 1) * 12, y + (i - 1) * 9);
        SendButton(0, SDL_BUTTON_LEFT, false, x + 48, y + 36);
        Frame();
        if ((vp->CurrentLens().fwd - forward).LengthSq() <= 1e-6f ||
            !std::equal(before.begin(), before.end(), mesh->vertex)) {
            err = "sculptcheck: el monitor no navegó la vista con el mouse"; return false;
        }
        ClickIn(mX, mY, 1);
        vp->SetViewpoint(Viewpoint::top);
        SculptSelectBrush(SculptDraw);
        return true;
    }
    if (cmd == "meshmenu") {
        Frame();
        ViewportBase* vp = TypeLeaf(rootViewport, 1);
        if (!vp) { err = "meshmenu: falta una Vista 3D"; return false; }
        vp->UpdateBar();
        Button* b = BarRoleBtn(vp->BarButtons, BR_Mesh);
        extern bool LayoutOpenBarMenu(ViewportBase* vp, int mx, int my);
        if (!b || !b->visible || !LayoutOpenBarMenu(vp, b->sx + b->width/2, b->sy + b->height/2)) {
            err = "meshmenu: el menú Malla no abre"; return false;
        }
        return true;
    }
    if (cmd == "quadpanelrow" || cmd == "meshpanelrow") {
        int row = -1; ss >> row;
        Frame();
        ViewportOperationPanel* panel = ViewportOperationPanel::Current();
        if (!panel || !panel->group || row < 0 || row >= (int)panel->group->properties.size() ||
            (cmd == "quadpanelrow" && panel->group->name != T("Triangles to Quads"))) {
            err = "meshpanelrow: no se encuentra la fila"; return false;
        }
        if (panel->Collapsed()) {
            panel->Click(panel->x + borderGS, panel->y + RowHeightGS/2);
            Frame();
        }
        panel->dz.ToView(panel->group->RowTop(row), RowHeightGS);
        Frame();
        const int x = panel->x + panel->popUpWindow->width * 4/5;
        const int y = panel->y + panel->group->RowTop(row) - panel->dz.scroll + RowHeightGS/2;
        Moved(0, 0, x, y, gMouseX, gMouseY); gMouseX = x; gMouseY = y;
        SendButton(0, SDL_BUTTON_LEFT, true, x, y);
        SendButton(0, SDL_BUTTON_LEFT, false, x, y);
        return true;
    }
    // Comprobar ambas barras al cambiar entre las dos formas de editar una malla.
    if (cmd == "normalbar") {
        std::string mode, action; ss >> mode >> action;
        const bool normals = mode == "normals";
        Frame();
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp || InteractionMode != EditMode || NormalEditActive() != normals) {
            err = "normalbar: se esperaba el modo " + mode; return false;
        }
        const int geometry[] = { BR_Mesh, BR_UV, BR_Pivot, BR_Snap, BR_Proportional };
        for (size_t i = 0; i < sizeof(geometry)/sizeof(geometry[0]); ++i) {
            Button* b = BarRoleBtn(vp->BarButtons, geometry[i]);
            if (!b || b->visible == normals) { err = "normalbar: herramientas de malla en el modo incorrecto"; return false; }
        }
        Button* button = BarRoleBtn(vp->BarButtons, BR_Normals);
        if (!button || button->visible != normals) { err = "normalbar: visibilidad del menu Normales"; return false; }
        vp->ToolbarSync();
        if (normals) {
            Button* snap = BarRoleBtn(vp->ToolButtons, TBR_Snap);
            Button* prop = BarRoleBtn(vp->ToolButtons, TBR_Proportional);
            if ((snap && snap->visible) || (prop && prop->visible)) {
                err = "normalbar: iman o proporcional en la barra inferior"; return false;
            }
        } else {
            button = BarRoleBtn(vp->BarButtons, BR_Mesh);
        }
        if (action == "open") {
            extern bool LayoutOpenBarMenu(ViewportBase*, int, int);
            vp->UpdateBar();
            if (!LayoutOpenBarMenu(vp, button->sx + button->width/2, button->sy + button->height/2)) {
                err = "normalbar: no se pudo abrir el menu"; return false;
            }
        }
        return true;
    }
    // 'selmodebar <vertex|edge|face>': el boton alargado VERTICE / ARISTA / CARA de la barra del 3D (Edit Mode de una
    // malla): clickea el segmento por el camino REAL del click de la barra y verifica el modo, que el verde este SOLO en
    // ese y que el boton de contexto (Vertex/Edge/Face, repetido adentro de "Mesh") no este en la barra
    if (cmd == "selmodebar") {
        std::string q; ss >> q;
        extern Viewport3D* Viewport3DActive;
        if (rootViewport) rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp || InteractionMode != EditMode) { err = "selmodebar: hace falta Edit Mode en un 3D"; return false; }
        vp->UpdateBar();
        const int roles[3] = { BR_SelMode, BR_SelEdge, BR_SelFace }, modes[3] = { SelVertex, SelEdge, SelFace };
        const char* names[3] = { "vertex", "edge", "face" };
        int want = -1; for (int i = 0; i < 3; i++) if (q == names[i]) want = i;
        if (want < 0) { err = "selmodebar: vertex | edge | face"; return false; }
        Button* b = BarRoleBtn(vp->BarButtons, roles[want]);
        if (!b || !b->visible) { err = "selmodebar: el boton no esta en la barra"; return false; }
        viewPortActive = vp;
        const int adjacent = want == 0 ? 1 : want - 1;
        const int previousMode = EditSelectMode;
        vp->barFocusIndex = BarRoleIdx(vp->BarButtons, roles[adjacent]);
        const int key = adjacent < want ? LayoutKey::Right : LayoutKey::Left;
        if (!LayoutKeyPanelActive(key) || vp->barFocusIndex != BarRoleIdx(vp->BarButtons, roles[want]) ||
            EditSelectMode != previousMode) { err = "selmodebar: la flecha debe mover solo el foco"; return false; }
        if (!LayoutKeyPanelActive(LayoutKey::Enter)) { err = "selmodebar: el foco no recibe OK"; return false; }
        if (rootViewport) rootViewport->Render();   // (el verde lo pone RenderUI)
        int green = -1, nGreen = 0;
        for (int i = 0; i < 3; i++) { Button* x = BarRoleBtn(vp->BarButtons, roles[i]); if (x && x->tint) { green = i; nGreen++; } }
        Button* bObj = BarRoleBtn(vp->BarButtons, BR_Object);
        printf("      [selmodebar] modo %d, verde %s, boton de contexto %s\n", EditSelectMode, green >= 0 ? names[green] : "ninguno",
               (bObj && bObj->visible) ? "VISIBLE" : "oculto");
        if (EditSelectMode != modes[want]) { err = "selmodebar: no cambio el modo"; return false; }
        if (nGreen != 1 || green != want) { err = "selmodebar: el verde no esta solo en el elegido"; return false; }
        if (bObj && bObj->visible) { err = "selmodebar: el boton de contexto sigue en la barra"; return false; }
        return true;
    }
    // 'knife start | at x y z [vertex|edge|face] | through | back | ok | cancel | points N': EL CUCHILLO de verdad (el modal
    // de K, ver Pick3D.cpp). 'at' lleva el mouse al punto x y z (LOCAL de la malla en edicion, ejes del motor) y clickea;
    // con el tipo, falla si el enganche no es ese
    if (cmd == "knife") {
        std::string q; ss >> q;
        extern Viewport3D* Viewport3DActive;
        if (rootViewport) rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (q == "start") { if (!vp) { err = "knife: no hay viewport 3D"; return false; } KnifeStart(vp->x + vp->width / 2, vp->y + vp->height / 2);
            if (!KnifeActive()) { err = "knife: no arranco (Edit Mode con una malla?)"; return false; } return true; }
        if (q == "through") { KnifeToggleThrough(); return true; }
        if (q == "back") { KnifeBack(); return true; }
        if (q == "ok") { KnifeConfirm(); return true; }
        if (q == "cancel") { KnifeCancel(); return true; }
        if (q == "points") { int want = -1; ss >> want; printf("      [knife] %d puntos\n", KnifePoints());
            if (want >= 0 && KnifePoints() != want) { err = "knife: no son esos puntos"; return false; } return true; }
        if (q == "at") {
            float x = 0, y = 0, z = 0; std::string kind; ss >> x >> y >> z >> kind;
            Mesh* m = (Mesh*)g_editMesh;
            if (!vp || !m || !KnifeActive()) { err = "knife at: el cuchillo no esta activo"; return false; }
            Matrix4 W; m->GetWorldMatrix(W);
            float sx, sy; if (!vp->ProjectPoint(W * Vector3(x, y, z), sx, sy)) { err = "knife at: el punto no se ve"; return false; }
            const int mx = vp->x + (int)(sx + 0.5f), my = vp->y + (int)(sy + 0.5f);
            KnifeMotion(mx, my);
            const int hk = KnifeHoverKind();
            const char* names[] = { "vertex", "edge", "face" };
            printf("      [knife] en (%.2f, %.2f, %.2f) -> pantalla (%d, %d): %s\n", x, y, z, mx, my, hk >= 0 && hk <= 2 ? names[hk] : "nada");
            if (!kind.empty() && (hk < 0 || hk > 2 || kind != names[hk])) { err = "knife at: engancho otra cosa (se esperaba " + kind + ")"; return false; }
            KnifeClickLeft(mx, my);
            return true;
        }
        err = "knife: start | at x y z [vertex|edge|face] | through | back | ok | cancel | points N"; return false;
    }
    // 'editactive [none | x y z [tol]]': el ACTIVO de la edicion (en el modo de seleccion): imprime su indice y el centro
    // de sus vertices (local, ejes del motor). Con 'none' falla si hay activo; con x y z, si no lo hay o esta en otro lado
    if (cmd == "editactive") {
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || InteractionMode != EditMode) { err = "editactive: hace falta una malla en Edit Mode"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "editactive: sin jaula"; return false; }
        std::string a; ss >> a;
        const int k = e->activeIdx;
        std::vector<int> vs;
        if (k >= 0) {
            if (EditSelectMode == SelVertex && k < e->NumVerts()) vs.push_back(k);
            else if (EditSelectMode == SelEdge && k < e->NumEdges()) { vs.push_back(e->lineIdx[(size_t)k * 2]); vs.push_back(e->lineIdx[(size_t)k * 2 + 1]); }
            else if (EditSelectMode == SelFace && k < e->NumFaces()) { const IntRows::Row p = e->faces[(size_t)k]; for (size_t c = 0; c < p.size(); c++) vs.push_back(p[c]); }
        }
        float c[3] = { 0, 0, 0 };
        for (size_t i = 0; i < vs.size(); i++) for (int q = 0; q < 3; q++) c[q] += e->pos[(size_t)vs[i] * 3 + q] / (float)vs.size();
        printf("      [editactive] %d (%s) en (%.3f, %.3f, %.3f)\n", k, vs.empty() ? "ninguno" : "elegido", c[0], c[1], c[2]);
        if (a == "none") { if (!vs.empty()) { err = "editactive: no tendria que haber activo"; return false; } return true; }
        if (a.empty()) return true;
        float x = (float)atof(a.c_str()), y = 0, z = 0, tol = 0.01f; ss >> y >> z >> tol;
        if (vs.empty()) { err = "editactive: no hay activo"; return false; }
        if (fabsf(c[0] - x) > tol || fabsf(c[1] - y) > tol || fabsf(c[2] - z) > tol) { err = "editactive: el activo esta en otro lado"; return false; }
        return true;
    }
    // 'vpshading <solid|material|rendered|wire|zbuffer|normal|alpha|vectors> [xray 0|1]': ASSERTA el modo de vista del 3D
    // activo (y los rayos X, que van aparte)
    if (cmd == "vpshading") {
        std::string q, k; int xr = -1; ss >> q >> k >> xr;
        extern bool g_xray;
        if (!Viewport3DActive && rootViewport) rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "vpshading: no hay viewport 3D"; return false; }
        const RenderType::Enum v = vp->view.v;
        const char* name = (v == RenderType::Solid) ? "solid" : (v == RenderType::MaterialPreview) ? "material" :
                           (v == RenderType::Rendered) ? "rendered" : (v == RenderType::Wireframe) ? "wire" :
                           (v == RenderType::ZBuffer) ? "zbuffer" : (v == RenderType::NormalView) ? "normal" :
                           (v == RenderType::Alpha) ? "alpha" : (v == RenderType::Vectors) ? "vectors" : "?";
        printf("      [vpshading] %s, rayos X %d\n", name, (int)g_xray);
        if (!q.empty() && q != name) { err = "vpshading: el modo es '" + std::string(name) + "', no '" + q + "'"; return false; }
        if (k == "xray" && xr >= 0 && (int)g_xray != xr) { err = "vpshading: los rayos X no son los esperados"; return false; }
        return true;
    }
    // 'facesout [all]': de la malla ACTIVA (una cerrada y convexa, como el cubo), cuantas caras tienen el ORDEN de sus
    // vertices mirando hacia AFUERA (la normal de Newell contra el centro de la malla) y cuantas tienen su normal
    // guardada (la del render, en sus esquinas) del mismo lado que ese orden. Con 'all' las exige a todas: despues de
    // aplicar una escala negativa (Apply Scale) las caras no pueden quedar al reves
    if (cmd == "facesout") {
        std::string q; ss >> q;
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->vertex || m->vertexSize <= 0) { err = "facesout: no hay malla activa"; return false; }
        double c[3] = { 0, 0, 0 };
        for (int i = 0; i < m->vertexSize; i++) for (int a = 0; a < 3; a++) c[a] += m->vertex[i * 3 + a];
        for (int a = 0; a < 3; a++) c[a] /= m->vertexSize;
        int n = 0, out = 0, agree = 0;
        const bool list = (q == "list");   // (cada cara: su centro y si mira afuera)
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& idx = m->faces3d[f].idx; const int k = (int)idx.size();
            if (k < 3) continue;
            double nw[3] = { 0, 0, 0 }, fc[3] = { 0, 0, 0 }, ns[3] = { 0, 0, 0 };
            for (int j = 0; j < k; j++) {
                const float* p = &m->vertex[idx[j] * 3]; const float* p2 = &m->vertex[idx[(j + 1) % k] * 3];
                nw[0] += (p[1] - p2[1]) * (p[2] + p2[2]); nw[1] += (p[2] - p2[2]) * (p[0] + p2[0]); nw[2] += (p[0] - p2[0]) * (p[1] + p2[1]);
                for (int a = 0; a < 3; a++) fc[a] += p[a] / k;
                if (m->normals) for (int a = 0; a < 3; a++) ns[a] += m->normals[idx[j] * 3 + a];
            }
            n++;
            const bool o = nw[0] * (fc[0] - c[0]) + nw[1] * (fc[1] - c[1]) + nw[2] * (fc[2] - c[2]) > 0;
            if (o) out++;
            if (list) printf("      [facesout] cara %d: centro (%.2f, %.2f, %.2f) %s\n", (int)f, fc[0], fc[1], fc[2], o ? "afuera" : "ADENTRO");
            if (nw[0] * ns[0] + nw[1] * ns[1] + nw[2] * ns[2] > 0) agree++;
        }
        printf("      [facesout] '%s': %d caras, %d con el orden hacia afuera, %d con la normal del mismo lado que el orden\n",
               m->name.c_str(), n, out, agree);
        if (q == "all" && (out != n || agree != n)) { err = "facesout: hay caras al reves"; return false; }
        return true;
    }
    // 'rendersize <ancho> <alto>': el tamano del render a archivo (las filas Ancho / Alto de la tarjeta Render)
    // ---- renderaa <1..4> : el ANTIALIASING del render rasterizado (supermuestreo; 1 = apagado) ----
    if (cmd == "renderaa") { int v = 1; ss >> v; g_render.antialias = v < 1 ? 1 : (v > 4 ? 4 : v); return true; }
    if (cmd == "rendersize") { float w = 0, h = 0; ss >> w >> h; if (w < 1 || h < 1) { err = "rendersize: <ancho> <alto>"; return false; } g_render.w = w; g_render.h = h; return true; }
    // 'renderstripes <0|1>': 0 = el render a archivo con la imagen entera en memoria (para comparar con las franjas)
    if (cmd == "renderstripes") { int v = 1; ss >> v; extern bool g_renderNoStripes; g_renderNoStripes = (v == 0); return true; }
    // 'pngdiff <a> <b> <media maxima> [maximo]': dos imagenes del mismo tamano: la diferencia media por canal (0..255) y la
    // mayor. Rasterizadas por franjas y enteras tienen que ser iguales; trazadas, iguales salvo el ruido
    // 'buffershot <archivo.png>': lo que hay en la pantalla AHORA, sin volver a dibujar (uishot redibuja todo): el
    // cuadro que dejo el ultimo tick, por ejemplo uno de los paneles guardados mientras se navega
    if (cmd == "buffershot") {
        std::string path; ss >> path;
        const int w = MenuScreenW, h = W3dScreenHeight;
        if (path.empty() || w < 1 || h < 1) { err = "buffershot: falta la ruta o la pantalla no tiene tamano"; return false; }
        w3dEngine::Finish();
        std::vector<unsigned char> px((size_t)w * h * 4, 0);
        w3dEngine::ReadPixelsRGBA(0, 0, w, h, &px[0]);
        if (!w3dEngine::SavePNG(path.c_str(), &px[0], w, h, true)) { err = "buffershot: no se pudo escribir " + path; return false; }
        printf("      [buffershot] %dx%d -> %s\n", w, h, path.c_str());
        return true;
    }
    // 'viewcache <n>': cuantos cuadros salieron de la imagen guardada de los paneles desde el ultimo 'viewcache' (tiene
    // que ser n)
    if (cmd == "viewcache") {
        int want = -1; ss >> want;
#if defined(_WIN32) && !defined(_WIN64)
        int win32Count = 0;
        if (ss >> win32Count) want = win32Count;
#endif
        extern int g_viewCacheFrames;
        const int got = g_viewCacheFrames; g_viewCacheFrames = 0;
        printf("      [viewcache] %d cuadro(s) con los paneles guardados\n", got);
        if (want >= 0 && got != want) { err = "viewcache: se esperaban " + std::to_string(want); return false; }
        return true;
    }
    if (cmd == "pngdiff") {
        std::string a, b; float meanMax = 0, maxMax = 255; ss >> a >> b >> meanMax >> maxMax;
        int wa = 0, ha = 0, wb = 0, hb = 0, c = 0;
        unsigned char* pa = stbi_load(a.c_str(), &wa, &ha, &c, 4);
        unsigned char* pb = stbi_load(b.c_str(), &wb, &hb, &c, 4);
        if (!pa || !pb || wa != wb || ha != hb) {
            if (pa) stbi_image_free(pa); if (pb) stbi_image_free(pb);
            err = "pngdiff: no se pueden leer o no son del mismo tamano"; return false;
        }
        double sum = 0; int mx = 0;
        const size_t n = (size_t)wa * ha;
        for (size_t i = 0; i < n; i++) for (int k = 0; k < 3; k++) { const int d = abs((int)pa[i * 4 + k] - (int)pb[i * 4 + k]); sum += d; if (d > mx) mx = d; }
        stbi_image_free(pa); stbi_image_free(pb);
        const double mean = sum / (n * 3.0);
        printf("      [pngdif] %dx%d: media %.3f, mayor %d\n", wa, ha, mean, mx);
        if (mean > meanMax || mx > maxMax) { err = "pngdiff: las imagenes son distintas"; return false; }
        return true;
    }
    // 'pngpx <ruta> <x> <y> <r> <g> <b> [a|-] [tol]': el color de un pixel de un PNG guardado (x, y desde arriba a la
    // izquierda), con tolerancia por canal (2 si no se dice). '-' = no mirar el alfa
    if (cmd == "pngpx") {
        std::string path, sa; int x = 0, y = 0, r = 0, g = 0, b = 0, tol = 2; ss >> path >> x >> y >> r >> g >> b >> sa >> tol;
        int w = 0, h = 0, c = 0;
        unsigned char* px = stbi_load(path.c_str(), &w, &h, &c, 4);
        if (!px) { err = "pngpx: no se puede leer " + path; return false; }
        if (x < 0 || y < 0 || x >= w || y >= h) { stbi_image_free(px); err = "pngpx: el pixel esta afuera de la imagen"; return false; }
        const unsigned char* q = px + ((size_t)y * w + x) * 4;
        const int has[4] = { q[0], q[1], q[2], q[3] };
        stbi_image_free(px);
        printf("      [pngpx] %s (%d,%d) = %d %d %d %d (%dx%d, %d canales)\n", path.c_str(), x, y, has[0], has[1], has[2], has[3], w, h, c);
        const int esp[3] = { r, g, b };
        for (int k = 0; k < 3; k++) if (abs(has[k] - esp[k]) > tol) { err = "pngpx: el color no es el esperado"; return false; }
        if (!sa.empty() && sa != "-" && abs(has[3] - atoi(sa.c_str())) > tol) { err = "pngpx: el alfa no es el esperado"; return false; }
        return true;
    }
    if (cmd == "checkactive") {
        const std::string name = Rest(ss);
        const std::string has  = ActiveObj ? ActiveObj->name : std::string("(ninguno)");
        printf("      [activo] %s (esperaba %s)\n", has.c_str(), name.c_str());
        if (has != name) { err = "checkactive: es '" + has + "', se esperaba '" + name + "'"; return false; }
        return true;
    }
    // 'mouseview3d [dx dy]': moves the mouse relative to the center of the 3D viewport.
    if (cmd == "mouseview3d") {
        ViewportBase* v = TypeLeaf(rootViewport, 1);
        if (!v) { err = "mouseview3d: no hay una Vista 3D"; return false; }
        int dx = 0, dy = 0; ss >> dx >> dy;
        const int x = v->x + v->width / 2 + dx, y = v->y + v->height / 2 + dy;
        Moved(0, gMouseButtons, x, y, gMouseX, gMouseY); gMouseX = x; gMouseY = y;
        return true;
    }
    if (cmd == "camlooktarget") {
        std::string name; ss >> name;
        if (!CameraActive || name.empty()) { err = "camlooktarget: falta la cámara activa o el objetivo"; return false; }
        CameraActive->SetTarget(name);
        CameraActive->Reload();
        return true;
    }
    // 'checkcameraworld <x y z> <fx fy fz> [ux uy uz]': pose usada al dibujar desde la cámara activa.
    if (cmd == "checkcameraworld") {
        Vector3 position, direction;
        if (!(ss >> position.x >> position.y >> position.z >> direction.x >> direction.y >> direction.z)) {
            err = "checkcameraworld: falta la posición o la dirección esperada";
            return false;
        }
        Vector3 up;
        const bool checkUp = !!(ss >> up.x >> up.y >> up.z);
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp || !vp->ViewFromCameraActive || !CameraActive) {
            err = "checkcameraworld: la vista no está mirando por la cámara activa";
            return false;
        }
        vp->Render();
        const Vector3 forward = direction.Normalized();
        Matrix4 world;
        CameraActive->GetWorldMatrix(world);
        const Vector3 gizmoPosition(world.m[12], world.m[13], world.m[14]);
        const Vector3 gizmoForward = Vector3(-world.m[8], -world.m[9], -world.m[10]).Normalized();
        printf("      [checkcameraworld] posición=(%.4f, %.4f, %.4f), dirección=(%.4f, %.4f, %.4f)\n",
               g_renderCamPos.x, g_renderCamPos.y, g_renderCamPos.z,
               g_renderCamForward.x, g_renderCamForward.y, g_renderCamForward.z);
        if ((g_renderCamPos - position).Length() > 1e-3f || (g_renderCamForward - forward).Length() > 1e-3f ||
            (g_renderCamPos - gizmoPosition).Length() > 1e-3f ||
            (g_renderCamForward - gizmoForward).Length() > 1e-3f ||
            (checkUp && (g_renderCamUp - up.Normalized()).Length() > 0.01f)) {
            err = "checkcameraworld: la vista, el gizmo y la pose esperada no coinciden";
            return false;
        }
        return true;
    }
    // 'menuitem <texto en ingles>': el menu abierto tiene esa opcion (traducida al idioma del editor)
    if (cmd == "menuitem" || cmd == "menuthumb") {
        const std::string t = T(Rest(ss).c_str());
        extern PopupMenu* OpenMenu;
        bool has = false;
        if (OpenMenu && OpenMenu->open)
            for (size_t i = 0; i < OpenMenu->items.size(); i++) if (OpenMenu->items[i]->text == t &&
                    (cmd != "menuthumb" || OpenMenu->items[i]->thumb)) has = true;
        printf("      [menuitem] '%s': %s\n", t.c_str(), has ? "is" : "NO esta");
        if (!has) { err = "menuitem: el menu abierto no tiene '" + t + "'"; return false; }
        return true;
    }
    // 'propclick <fila en ingles>' o 'propclick <lista> | <boton lateral>'.
    if (cmd == "propclick" || cmd == "propuvclick" || cmd == "propvertexclick") {
        const std::string query = Rest(ss);
        const size_t sep = query.find(" | ");
        const std::string t = sep == std::string::npos ? std::string(T(query.c_str())) :
            std::string(T(query.substr(0, sep).c_str())) + " | " + T(query.substr(sep + 3).c_str());
        int x = 0, y = 0;
        // si la fila esta pero fuera de la vista, se desplaza Propiedades con la rueda hasta que se vea (como la persona)
        Properties* P = (Properties*)TypeLeaf(rootViewport, 3);
        for (int turn = 0; turn < 40; turn++) {
            PropertieBase* pb = NULL;
            if (RowProperties(t, x, y, &pb)) break;
            if (!pb || !P) break;                              // no existe: no hay nada que desplazar
            P->event_mouse_wheel(y > P->y + P->height / 2 ? -1.0f : 1.0f, P->x + P->width / 2, P->y + P->height / 2);
            Frame();
        }
        PropertieBase* row = NULL;
        if (!RowProperties(t, x, y, &row)) { err = "propclick: no se ve la fila '" + t + "' en Propiedades" + VisibleRows(); return false; }
        // una fila de MAPA del material (su numero o su textura en el medio, los botones chicos a la derecha): el click,
        // sobre el boton grande (como proprightclick)
        if (sep == std::string::npos && row && row->GetType() == PropertyType::Button && P) {
            PropButton* pb = (PropButton*)row;
            if (pb->withLabel && pb->nExtras > 0 && pb->colExtras > pb->colPrefix)
                x = P->x + P->PosX + borderGS * 2 + (pb->ColButton() + pb->colExtras) / 2;
        }
        if (cmd == "propuvclick" || cmd == "propvertexclick") {
            if (!P || !row || row->GetType()!=PropertyType::Button) { err="propuvclick: falta la fila"; return false; }
            PropButton* button=static_cast<PropButton*>(row);
            if (!button->nExtras) { err="propuvclick: falta el selector UV"; return false; }
            int side=button->nExtras-1;
            if (cmd=="propvertexclick") {
                while (side>=0 && button->extras[side]->help!="Vertex Color") --side;
                if (side<0) { err="propvertexclick: falta el selector de color"; return false; }
            }
            x=P->x+P->PosX+borderGS*2+button->ExtraX(side)+button->extras[side]->width/2;
        }
        ClickIn(x, y, 1);
        return true;
    }
    // 'listcheck <cantidad> <activo> <lista>': -1 ignora la seleccion (por ejemplo con una lista vacia).
    if (cmd == "listcheck") {
        int count, active; ss >> count >> active;
        const std::string name = T(Rest(ss).c_str());
        int x = 0, y = 0; PropertieBase* prop = NULL;
        RowProperties(name, x, y, &prop);
        if (!prop || prop->GetType() != PropertyType::List) { err = "listcheck: falta '" + name + "'"; return false; }
        PropListMeshParts* list = static_cast<PropListMeshParts*>(prop);
        printf("      [listcheck] %s: %d items, activo %d\n", name.c_str(), list->ListCount(), list->selectIndex);
        if (list->ListCount() != count || (active >= 0 && list->selectIndex != active)) {
            err = "listcheck: cantidad o seleccion incorrecta"; return false;
        }
        return true;
    }
    if (cmd == "listrow") {
        int row; ss >> row;
        const std::string name = T(Rest(ss).c_str());
        Properties* panel = (Properties*)TypeLeaf(rootViewport, 3);
        int x = 0, y = 0, top = 0; PropertieBase* prop = NULL;
        if (!panel || !RowProperties(name, x, y, &prop) || !prop || prop->GetType() != PropertyType::List) {
            err = "listrow: falta la lista visible"; return false;
        }
        PropListMeshParts* list = static_cast<PropListMeshParts*>(prop);
        if (row < 0 || row >= list->ListCount() || panel->ListIn(y, &top, NULL, NULL) != list) {
            err = "listrow: fila incorrecta"; return false;
        }
        list->SnapScroll();
        if (row < list->scrollRow) list->scrollRow = row;
        if (row >= list->scrollRow + list->RowsHeight()) list->scrollRow = row - list->RowsHeight() + 1;
        ClickIn(x, top + borderGS + (row - list->scrollRow) * (RowHeightGS + gapGS) + RowHeightGS / 2, 1);
        Frame();
        if (list->selectIndex != row) { err = "listrow: no se selecciono la fila"; return false; }
        return true;
    }
    if (cmd == "listscrolltest") {
        const std::string name = T(Rest(ss).c_str());
        Properties* panel = (Properties*)TypeLeaf(rootViewport, 3);
        int x = 0, y = 0; PropertieBase* prop = NULL;
        if (!panel || !RowProperties(name, x, y, &prop) || !prop || prop->GetType() != PropertyType::List) {
            err = "listscrolltest: falta la lista visible"; return false;
        }
        PropListMeshParts* list = static_cast<PropListMeshParts*>(prop);
        const int rowH = RowHeightGS + gapGS;
        if (list->SideCount() != 4 || list->RowsHeight() != 4 || list->ScrollLimit() < rowH) {
            err = "listscrolltest: se esperaba una lista de cuatro filas con scroll"; return false;
        }
        PropertiesTouchScrollEnd(); PropertiesListScrollStop();
        list->SetScrollPosition(0.0f);
        RowProperties(name, x, y, NULL);
        const int dy = rowH / 2;
        panel->event_finger_scroll(x, y, 0, -dy);
        if (list->scrollRow != 0 || fabsf(list->scrollOffset - dy) > 0.01f) {
            err = "listscrolltest: el scroll tactil salto por filas"; return false;
        }
        Frame();
        panel->event_finger_scroll(x, y, 0, rowH * 2);
        if (!list->Overscrolled() || list->ScrollPosition() >= 0.0f) {
            err = "listscrolltest: falta el rebote superior"; return false;
        }
        Frame();
        PropertiesTouchScrollEnd();
        unsigned now = SDL_GetTicks();
        for (int k = 0; k < 40; ++k) PropertiesListScrollTick(now += 16);
        if (list->ScrollPosition() != 0.0f) { err = "listscrolltest: no volvio al inicio"; return false; }
        panel->event_finger_scroll(x, y, 0, -(int)list->ScrollLimit() - rowH * 2);
        if (!list->Overscrolled() || list->ScrollPosition() <= list->ScrollLimit()) {
            err = "listscrolltest: falta el rebote inferior"; return false;
        }
        Frame();
        PropertiesTouchScrollEnd();
        now = SDL_GetTicks();
        for (int k = 0; k < 40; ++k) PropertiesListScrollTick(now += 16);
        if (list->ScrollPosition() != list->ScrollLimit()) { err = "listscrolltest: no volvio al final"; return false; }
        list->SetScrollPosition(0.0f);
        panel->event_mouse_wheel(-1, x, y);
        if (list->scrollRow <= 0 || list->scrollOffset != 0.0f) { err = "listscrolltest: fallo la rueda"; return false; }
        list->heightFixed = true;
        list->heightPx = 5 * rowH - gapGS;
        list->rowsMax = list->RowsHeight();
        extern void PropsLayoutDirty();
        PropsLayoutDirty(); Frame();
        if (list->RowsHeight() != 5 || list->SideCount() != 5) { err = "listscrolltest: falta el tacho al ampliar"; return false; }
        list->SetScrollPosition(0.0f);
        RowProperties(name, x, y, NULL);
        int top = 0, track = 0, thumb = 0, at = 0;
        if (panel->ListIn(y, &top, NULL, NULL) != list || !list->ScrollGeo(&track, &thumb, &at)) {
            err = "listscrolltest: falta el scrollbar"; return false;
        }
        const int sx = panel->x + panel->PosX + borderGS * 2 + gapGS + list->RowsXOffset() + list->ScrollRight() - GlobalScale;
        const int sy = top + borderGS + at + thumb / 2;
        Moved(0, 0, sx, sy, x, y); Frame();
        if (list->sbState != 1) { err = "listscrolltest: falta el hover del scrollbar"; return false; }
        SendButton(0, SDL_BUTTON_LEFT, true, sx, sy); Frame();
        const bool pressed = list->sbState == 2;
        const int dest = sy + track - thumb;
        Moved(0, SDL_BUTTON_LMASK, sx, dest, sx, sy); Frame();
        const bool moved = list->scrollRow > 0;
        SendButton(0, SDL_BUTTON_LEFT, false, sx, dest); Frame();
        printf("      [list scrollbar] pressed=%d moved=%d state=%d\n", pressed, moved, list->sbState);
        if (!pressed || !moved || list->sbState != 1) { err = "listscrolltest: fallo el agarre del scrollbar"; return false; }
        return true;
    }
    if (cmd == "panelbounce") {
        std::string kind; ss >> kind;
        const int type = kind == "props" ? 3 : kind == "outliner" ? 2 : -1;
        Frame();
        ViewportBase* panel = TypeLeaf(rootViewport, type);
        Scrollable* sc = panel ? panel->AsScrollable() : NULL;
        if (!sc || !sc->scrollY) { err = "panelbounce: falta un panel con scroll"; return false; }
        const int amount = (std::min)(3 * (RowHeightGS + gapGS), panel->height / 4);
        const int x = panel->x + panel->width / 2;
        for (int end = 0; end < 2; ++end) {
            const int target = end ? sc->MaxPosY : 0;
            sc->SnapTouchScroll(); sc->PosY = target;
            Frame();
            const int y = panel->y + (end ? panel->height - 2 * (RowHeightGS + gapGS) : panel->BarTopOffset() + RowHeightGS / 2 + borderGS);
            const int to = y + (end ? -amount : amount);
            Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
            SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x, to, x, y);
            SendFinger(SDL_FINGERMOTION, 1, x, to, x, y);
            printf("      [panelbounce drag] %s at (%d,%d) to %d PosY=%d elastic=%d viewport=(%d,%d %dx%d)\n", kind.c_str(), x, y, to, sc->PosY, sc->touchElastic, panel->x, panel->y, panel->width, panel->height);
            Frame();
            const bool bounced = sc->TouchOverscrolled() && (end ? sc->PosY < target : sc->PosY > target);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x, to);
            SendFinger(SDL_FINGERUP, 1, x, to, x, to);
            extern bool W3dInertiaActive();
            for (int k = 0; k < 80 && W3dInertiaActive(); ++k) { SDL_Delay(16); ControlsTick(); Frame(); }
            printf("      [panelbounce] %s: bounced=%d PosY=%d target=%d\n", kind.c_str(), bounced, sc->PosY, target);
            if (!bounced || sc->PosY != target || sc->TouchOverscrolled()) {
                err = end ? "panelbounce: fallo el rebote inferior" : "panelbounce: fallo el rebote superior"; return false;
            }
        }
        return true;
    }
    if (cmd == "colorlayerdomain") {
        std::string expected; ss >> expected;
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!mesh || mesh->activeColor < 0 || mesh->activeColor >= (int)mesh->colorLayers.size()) {
            err = "colorlayerdomain: falta la capa de color activa"; return false;
        }
        const bool perVertex = mesh->colorLayers[mesh->activeColor]->perVertex;
        if (expected != (perVertex ? "vertex" : "corner")) { err = "colorlayerdomain: dominio incorrecto"; return false; }
        return true;
    }
    // 'proprightclick <fila en ingles>': un click DERECHO de verdad en esa fila de Propiedades (su menu contextual:
    // restablecer, copiar, pegar, los keyframes). 'propfinger <fila>': el DEDO apoyado ahi (y no se levanta: despues
    // 'wait' + 'tick' es la pulsacion larga, y 'finger up' lo suelta)
    // 'propdrag <dx> <fila>': arrastra el campo con cuatro movimientos del mouse.
    if (cmd == "proprightclick" || cmd == "propfinger" || cmd == "propfingerdrag" || cmd == "propdrag") {
        int dxArr = 0;
        if (cmd == "propfingerdrag" || cmd == "propdrag") ss >> dxArr;
        const std::string t = T(Rest(ss).c_str());
        int x = 0, y = 0;
        // (como propclic: si la fila esta fuera de la vista, se desplaza Propiedades con la rueda hasta que se vea BIEN:
        // con el centro en el ultimo renglon, el toque caia en el borde del panel)
        Properties* P = (Properties*)TypeLeaf(rootViewport, 3);
        for (int turn = 0; turn < 40; turn++) {
            PropertieBase* pb = NULL;
            if (RowProperties(t, x, y, &pb) && P && y < P->y + P->height - RowHeightGS) break;
            if (!pb || !P) break;
            P->event_mouse_wheel(y > P->y + P->height / 2 ? -1.0f : 1.0f, P->x + P->width / 2, P->y + P->height / 2);
            Frame();
        }
        PropertieBase* row = NULL;
        if (!RowProperties(t, x, y, &row)) { err = cmd + ": no se ve la fila '" + t + "' en Propiedades" + VisibleRows(); return false; }
        // una fila BOTON con su numero en el medio (los mapas del material): el dedo, sobre el numero
        if (row && row->GetType() == PropertyType::Button && P) {
            PropButton* pb = (PropButton*)row;
            if (pb->colExtras > pb->colPrefix) x = P->x + P->PosX + borderGS * 2 + (pb->colPrefix + pb->colExtras) / 2;
        }
        if (cmd == "propdrag") {
            Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
            SendButton(0, SDL_BUTTON_LEFT, true, x, y);
            int px = x;
            for (int k = 1; k <= 4; k++) {
                const int nx = x + dxArr * k / 4;
                Moved(0, SDL_BUTTON_LMASK, nx, y, px, y);
                px = nx;
            }
            SendButton(0, SDL_BUTTON_LEFT, false, px, y);
            gMouseX = px; gMouseY = y;
        } else if (cmd == "proprightclick") {
            if (x != gMouseX || y != gMouseY) Moved(0, gMouseButtons, x, y, gMouseX, gMouseY);
            gMouseX = x; gMouseY = y;
            SendButton(0, SDL_BUTTON_RIGHT, true, x, y);
            SendButton(0, SDL_BUTTON_RIGHT, false, x, y);
        } else {
            Moved(SDL_TOUCH_MOUSEID, 0, x, y, x, y); SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
            SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
            gFingers[1] = std::make_pair(x, y);
            if (cmd == "propfingerdrag") {   // de a 4 pasos, como un dedo de verdad, y se levanta al final
                int px = x;
                for (int k = 1; k <= 4; k++) {
                    const int nx = x + dxArr * k / 4;
                    Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, nx, y, px, y); SendFinger(SDL_FINGERMOTION, 1, nx, y, px, y);
                    px = nx;
                }
                SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, px, y); SendFinger(SDL_FINGERUP, 1, px, y, px, y);
                gFingers.erase(1);
            }
        }
        printf("      [%s] '%s' en (%d, %d)\n", cmd.c_str(), t.c_str(), x, y);
        Frame();
        return true;
    }
    // 'propvalue <valor> <fila en ingles>': el valor que muestra esa fila (un numero, o 0/1 de una casilla)
    if (cmd == "propvalue") {
        float expected = 0; ss >> expected;
        const std::string t = T(Rest(ss).c_str());
        int x = 0, y = 0; PropertieBase* pb = NULL;
        RowProperties(t, x, y, &pb);
        float has = -12345.0f;
        if (pb && pb->GetType() == PropertyType::Float && ((PropFloat*)pb)->value) has = *((PropFloat*)pb)->value;
        else if (pb && pb->GetType() == PropertyType::Bool && ((PropBool*)pb)->value) has = *((PropBool*)pb)->value ? 1.0f : 0.0f;
        else if (pb && pb->GetType() == PropertyType::Button && !((PropButton*)pb)->hidden) {   // (un mapa en modo numero: su texto)
            const std::string& tx = ((PropButton*)pb)->button->text;
            char* end = NULL; const double d = strtod(tx.c_str(), &end);
            if (end && end != tx.c_str()) has = (float)d;
        }
        printf("      [propvalor] '%s' = %g (esperaba %g)\n", t.c_str(), has, expected);
        if (fabsf(has - expected) > 1e-4f) { err = "propvalue: '" + t + "' no tiene el valor esperado"; return false; }
        return true;
    }
    // 'layout <sub>': LOS LAYOUTS (la esquina de un viewport -> Layout; getConfig/W3dLayouts.h) y Rotar:
    //    layout structure <forma>    el arbol como texto corto: F(a,b) = fila (lado a lado), C(a,b) = columna (apilados);
    //                                hojas: 3D, TL (timeline), OUT, BIB, PROP, UV, 2D, CON, IDE
    //    layout save <nombre>        guarda el actual (lo mismo que la ventanita del nombre)
    //    layout set <nombre|default>     lo pide y lo pone (como el menu: al empezar el cuadro)
    //    layout delete <nombre> | layout count <n>
    //    layout rotate <tipo>        Rotar en el primer viewport de ese tipo (1 = 3D, 5 = timeline...)
    //    layout expand|close <tipo>  Expandir / Cerrar viewport en el primer viewport de ese tipo
    //    layout phone 0|1            como si fuera un telefono (un layout por orientacion) o no
    //    layout screen <w> <h>       la ventana cambia de tamano (girar el telefono)
    if (cmd == "layout") {
        std::string sub; ss >> sub;
        if (sub == "structure") {
            std::string esp; ss >> esp;
            struct F { static std::string Of(ViewportBase* v) {
                if (!v) return "?";
                // un grupo de PESTANIAS: T(la1,la2,...:activa)
                if (!v->isLeaf() && v->ContainerKind() == 2 && ((ViewportColumn*)v)->IsTabs()) {
                    ViewportTabs* t = (ViewportTabs*)v;
                    std::string r = "T(";
                    for (int i = 0; i < t->Count(); i++) { if (i) r += ","; r += Of(t->Content(i)); }
                    char b[16]; snprintf(b, sizeof b, ":%d)", t->active); r += b;
                    return r;
                }
                if (!v->isLeaf()) {
                    ViewportBase* a = (v->ContainerKind() == 1) ? ((ViewportRow*)v)->childA : ((ViewportColumn*)v)->childA;
                    ViewportBase* b = (v->ContainerKind() == 1) ? ((ViewportRow*)v)->childB : ((ViewportColumn*)v)->childB;
                    return std::string(v->ContainerKind() == 1 ? "F(" : "C(") + Of(a) + "," + Of(b) + ")";
                }
                switch (v->ViewportKind()) { case 1: return "3D"; case 2: return "OUT"; case 3: return "PROP"; case 4: return "UV";
                    case 5: return "TL"; case 6: return "2D"; case 7: return "CON"; case 8: return "IDE"; case 9: return "BIB"; }
                return "?"; } };
            extern ViewportBase* LayoutCompleteRoot();
            const std::string has = F::Of(LayoutCompleteRoot());
            printf("      [layout] estructura %s (esperaba %s)\n", has.c_str(), esp.c_str());
            if (!esp.empty() && has != esp) { err = "layout estructura: es " + has; return false; }
            return true;
        }
        if (sub == "save" || sub == "set" || sub == "delete") {
            std::string n = Rest(ss);
            extern void LayoutRequest(const std::string&); extern void ProcessPendingProject();
            extern std::string W3dLayoutTextOf(ViewportBase*);
            extern bool W3dLayoutSave(const std::string&, const std::string&); extern bool W3dLayoutDelete(const std::string&);
            if (sub == "save") { if (!W3dLayoutSave(n, W3dLayoutTextOf(NULL))) { err = "layout guardar: no se guardo"; return false; } }
            else if (sub == "delete") { if (!W3dLayoutDelete(n)) { err = "layout borrar: no existe '" + n + "'"; return false; } }
            else { LayoutRequest(n == "default" ? std::string() : n); ProcessPendingProject(); Frame(); }
            return true;
        }
        if (sub == "count") {
            int esp = -1; ss >> esp;
            extern std::vector<std::string> W3dLayoutsNames();
            std::vector<std::string> ns = W3dLayoutsNames();
            std::string l; for (size_t i = 0; i < ns.size(); i++) l += (i ? ", " : "") + ns[i];
            printf("      [layout] %d guardados: %s\n", (int)ns.size(), l.c_str());
            if (esp >= 0 && (int)ns.size() != esp) { err = "layout cuantos: no son los esperados"; return false; }
            return true;
        }
        if (sub == "rotate") {
            int kind = 1; ss >> kind;
            ViewportBase* v = TypeLeaf(rootViewport, kind);
            if (!v) { err = "layout rotate: no hay un viewport de ese tipo"; return false; }
            extern void LayoutRotateViewport(ViewportBase*); LayoutRotateViewport(v); Frame();
            return true;
        }
        // layout expand <tipo> | layout close <tipo>: Expandir / Cerrar viewport del menu de la esquina en el primer
        // viewport de ese tipo. Despues, el activo tiene que ser un viewport que sigue en el arbol
        if (sub == "expand" || sub == "close") {
            int kind = 1; ss >> kind;
            ViewportBase* v = TypeLeaf(rootViewport, kind);
            if (!v) { err = "layout " + sub + ": no hay un viewport de ese tipo"; return false; }
            extern void LayoutChangeViewportType(ViewportBase* v, int aId);
            LayoutChangeViewportType(v, sub == "expand" ? 20 : 27); Frame();
            struct E { static bool In(ViewportBase* n, ViewportBase* x) {
                if (!n) return false;
                if (n == x) return true;
                if (n->isLeaf()) return false;
                return n->ContainerKind() == 1 ? (In(((ViewportRow*)n)->childA, x) || In(((ViewportRow*)n)->childB, x))
                                               : (In(((ViewportColumn*)n)->childA, x) || In(((ViewportColumn*)n)->childB, x)); } };
            if (!viewPortActive || !viewPortActive->isLeaf() || !E::In(rootViewport, viewPortActive)) {
                err = "layout " + sub + ": el viewport activo no quedo en el arbol"; return false;
            }
            return true;
        }
        if (sub == "phone") {
            int v = 1; ss >> v;
            extern bool g_w3dPhone; g_w3dPhone = (v != 0);
            extern void LayoutOrientationForget(); LayoutOrientationForget();
            extern void LayoutScreenSize(int, int); LayoutScreenSize(MenuScreenW, MenuScreenH);   // (la de ahora)
            return true;
        }
        if (sub == "screen") {
            int w = 0, h = 0; ss >> w >> h;
            if (w <= 0 || h <= 0) { err = "layout pantalla <w> <h>"; return false; }
            extern int W3dScreenHeight;
            if (window) SDL_SetWindowSize(window, w, h);
            MenuScreenW = w; MenuScreenH = h; W3dScreenHeight = h;
            rootViewport->Resize(w, h);
            extern void LayoutScreenSize(int, int); LayoutScreenSize(w, h);
            Frame();
            return true;
        }
        if (sub == "menu") {   // 'layout menu save|delete': esa opcion del submenu Layout (la ventanita / la lista)
            std::string q; ss >> q;
            extern void LayoutMenuLayoutsAction(int); LayoutMenuLayoutsAction(q == "delete" ? 901 : 900); Frame();
            return true;
        }
        err = "layout: uso: layout structure|save|set|delete|count|rotate|expand|close|phone|screen|menu"; return false;
    }
    // EL TECLADO EN PANTALLA (Ajustes > "Use system keyboard"):
    //  'keyboard sistema|whisk3d'               la opcion (sin guardar el config)
    //  'keyboardopen qwerty|numpad|ninguno'  el teclado de Whisk3D que quedo abierto (el popup activo)
    //  'keyboardtouch <tecla>...'               toca esas teclas del teclado abierto ("0" "." "2" "OK"...; QWERTY: solo OK)
    if (cmd == "keyboard") {
        std::string q; ss >> q;
        if (q != "system" && q != "whisk3d") { err = "keyboard: uso: keyboard sistema|whisk3d"; return false; }
        cfg.keyboardSystem = (q == "system");
        return true;
    }
    if (cmd == "keyboardopen") {
        std::string q; ss >> q;
        const std::string has = !PopUpActive ? std::string("none") : PopUpActive->name == "Qwerty" ? std::string("qwerty")
                              : PopUpActive->name == "NumPad" ? std::string("numpad") : std::string("otro (") + PopUpActive->name + ")";
        printf("      [tecladoabierto] %s\n", has.c_str());
        const bool isKeyboard = PopUpActive && PopUpActive->IsKeyboard();
        if (q == "none" ? isKeyboard : has != q) { err = "keyboardopen: esta abierto '" + has + "', se esperaba '" + q + "'"; return false; }
        return true;
    }
    if (cmd == "keyboardrepeat") return TestKeyboardRepeat(err);
    if (cmd == "keyboardtouch") {
        std::string t;
        while (ss >> t) {
            if (!PopUpActive || !PopUpActive->IsKeyboard()) { err = "keyboardtouch: no hay un teclado de Whisk3D abierto"; return false; }
            if (PopUpActive->name == "Qwerty") {
                if (t != "OK") { err = "keyboardtouch: en el QWERTY solo se toca OK"; return false; }
                PopUpActive->Key(LayoutKey::Accept);   // (Enter = Aceptar)
            } else {
                int cx = 0, cy = 0;
                if (!NumPadKeyCenter(t.c_str(), cx, cy)) { err = "keyboardtouch: el teclado no tiene la tecla '" + t + "'"; return false; }
                PopUpBase* pad = PopUpActive;
                pad->Click(cx, cy);
                if (PopUpActive == pad) pad->Release();
            }
            Frame();
        }
        return true;
    }
    // 'diamond camactiva|camchk [toggle] [<estado>]': el rombo de la CAMARA ACTIVA como lo ve el panel (W3dKeyframeState):
    // camactiva = el de la tarjeta Camara activa de la animacion; camchk = el de la casilla "Camara activa" de la camara
    // activa en Propiedades. 'toggle' es el click en el rombo. Estado: 0 nada, 1 verde oscuro, 2 verde, 3 cambio sin guardar
    if (cmd == "propdiamond") {
        std::string label, operation; ss >> label >> operation;
        PropertieBase* row = NULL;
        int x = 0, y = 0;
        RowProperties(label, x, y, &row);
        if (!row || row->AnimProp() < 0 || !W3dKeyframeToggle || !W3dKeyframeState) {
            err = "propdiamond: no hay rombo para " + label; return false;
        }
        if (operation == "toggle") { W3dKeyframeToggle(row->AnimProp(), row->AnimComp()); Frame(); }
        else if (W3dKeyframeState(row->AnimProp(), row->AnimComp()) != atoi(operation.c_str())) {
            err = "propdiamond: estado inesperado para " + label; return false;
        }
        return true;
    }
    if (cmd == "diamond") {
        std::string that, q2; ss >> that;
        const int comp = (that == "camchk") ? AnimY : AnimX;
        int esp = -1;
        if (ss >> q2) { if (q2 == "toggle") { if (W3dKeyframeToggle) W3dKeyframeToggle(AnimCamActive, comp); ss >> esp; } else esp = atoi(q2.c_str()); }
        const int has = W3dKeyframeState ? W3dKeyframeState(AnimCamActive, comp) : -1;
        printf("      [rombo] %s = %d (esperaba %d)\n", that.c_str(), has, esp);
        if (esp >= 0 && has != esp) { err = "diamond: el estado no es el esperado"; return false; }
        return true;
    }
    // 'channelstate <prop> <comp> <estado>': el keyframe del canal del objeto activo en el frame actual (como el rombo):
    // 0 sin animacion, 1 animado sin key aca, 2 key aca. prop: 0 posicion, 1 rotacion, 2 escala, 3 visible...
    if (cmd == "channelstate") {
        int prop = 0, comp = 0, esp = 0; ss >> prop >> comp >> esp;
        extern int AnimChannelState(Object*, int, int, int); extern int CurrentFrame;
        const int has = AnimChannelState(ActiveObj, prop, comp, CurrentFrame);
        printf("      [canalestado] %d %d en el frame %d = %d (esperaba %d)\n", prop, comp, CurrentFrame, has, esp);
        if (has != esp) { err = "channelstate: el estado no es el esperado"; return false; }
        return true;
    }
    // 'propbutton <fila en ingles> | <texto>': lo que dice el boton de esa fila (el eje del Tornillo: 'Eje | Z')
    if (cmd == "propbutton") {
        const std::string r = Rest(ss); const size_t bar = r.find('|');
        if (bar == std::string::npos) { err = "propbutton: uso: propbutton <fila> | <texto>"; return false; }
        std::string row = r.substr(0, bar), txt = r.substr(bar + 1);
        while (!row.empty() && row[row.size() - 1] == ' ') row.erase(row.size() - 1);
        while (!txt.empty() && txt[0] == ' ') txt.erase(0, 1);
        int x = 0, y = 0; PropertieBase* pb = NULL;
        RowProperties(T(row.c_str()), x, y, &pb);
        if (!pb || pb->GetType() != PropertyType::Button) { err = "propbutton: no hay un boton '" + row + "'"; return false; }
        const std::string has = ((PropButton*)pb)->button->text;
        printf("      [propboton] %s = '%s' (esperaba '%s')\n", row.c_str(), has.c_str(), txt.c_str());
        if (has != txt) { err = "propbutton: '" + row + "' dice '" + has + "', se esperaba '" + txt + "'"; return false; }
        return true;
    }
    // 'modaxis <x|y|z> <0|1>': el eje INTERNO (Y arriba) del modificador activo de la malla activa (Mirror)
    if (cmd == "modaxis") {
        std::string e; int v = -1; ss >> e >> v;
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || m->modifiers.empty()) { err = "modaxis: la malla activa no tiene modificadores"; return false; }
        int ia = m->activeModifier; if (ia < 0 || ia >= (int)m->modifiers.size()) ia = (int)m->modifiers.size() - 1;
        Modifier* mod = m->modifiers[ia];
        const bool has = (e == "x") ? mod->axisX : (e == "y") ? mod->axisY : mod->axisZ;
        printf("      [modeje] %s interno = %d (esperaba %d)\n", e.c_str(), has ? 1 : 0, v);
        if ((has ? 1 : 0) != v) { err = "modaxis: el eje interno " + e + " no quedo como se esperaba"; return false; }
        return true;
    }
    // 'renamerow <objeto> <nombre nuevo>': como una persona: doble click en la fila del Outliner, escribe el
    // nombre (Shift en las mayusculas) y Enter
    if (cmd == "renamerow") {
        std::string name, newValue; ss >> name >> newValue;
        Outliner* o = (Outliner*)TypeLeaf(rootViewport, 2);
        int x = 0, y = 0;
        if (!o || !RowOutlinerOf(o, SceneCollection, name, x, y)) { err = "renamerow: no se ve la fila '" + name + "'"; return false; }
        ClickIn(x, y, 2);
        Write(newValue);
        KeyEv(SDLK_RETURN, true, 0); KeyEv(SDLK_RETURN, false, 0);
        return true;
    }
    if (cmd == "meshtapmodes") {
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        float px, py;
        Frame();
        if (!vp || InteractionMode != ObjectMode || !GizmoHandleInScreen(vp, GizmoCenter, px, py)) {
            err = "meshtapmodes: se necesita un objeto con el gizmo visible"; return false;
        }
        int x = vp->x + (int)(px + 0.5f), y = vp->y + (int)(py + 0.5f);
        auto tap = [&](bool touch) {
            Uint32 device = touch ? SDL_TOUCH_MOUSEID : 0;
            Moved(device, 0, x, y, x, y);
            SendButton(device, SDL_BUTTON_LEFT, true, x, y);
            if (touch) SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
            SendButton(device, SDL_BUTTON_LEFT, false, x, y);
            if (touch) SendFinger(SDL_FINGERUP, 1, x, y, x, y);
        };
        Object* selected = ActiveObj;
        const Vector3 position = selected->pos;
        extern void LayoutSetSelMode(int);
        extern void LayoutModePick(int);
        // Send both input sources over the mesh, the background and a transform handle.
        for (bool touch : {false, true}) {
            for (int target = 0; target < 3; ++target) {
                g_gizmoOn = target == 2;
                const int modes[] = {ObjectMode, EditMode, NormalEditModeItem};
                for (int mode : modes) {
                    LayoutModePick(ObjectMode);
                    selected->Select();
                    LayoutModePick(mode);
                    for (int selection : {SelVertex, SelEdge, SelFace}) {
                        if (mode == ObjectMode && selection != SelVertex) continue;
                        if (mode != ObjectMode) {
                            LayoutSetSelMode(selection);
                            Mesh* mesh = static_cast<Mesh*>(g_editMesh);
                            mesh->EnsureEdit();
                            mesh->edit->SelectAll(true);
                        }
                        GizmoSetMode(GizmoModeMove);
                        Frame();
                        if (target == 2) {
                            if (!GizmoHandleInScreen(vp, GizmoAxisX, px, py)) {
                                err = "meshtapmodes: falta la manija"; return false;
                            }
                        } else if (!vp->ProjectPoint(selected->GetGlobalPositionBase(), px, py)) {
                            err = "meshtapmodes: la malla está fuera de la vista"; return false;
                        }
                        x = vp->x + (target == 1 ? vp->width/8 : (int)(px+0.5f));
                        y = vp->y + (target == 1 ? vp->height/3 : (int)(py+0.5f));
                        if (touch) { tap(true); tap(true); }
                        else ClickIn(x, y, 2);
                        if (InteractionMode != (mode == ObjectMode ? ObjectMode : EditMode) ||
                            (mode != ObjectMode && EditSelectMode != selection) ||
                            NormalEditActive() != (mode == NormalEditModeItem)) {
                            err = touch ? "el doble toque cambió de modo" : "el doble clic cambió de modo";
                            return false;
                        }
                    }
                }
            }
        }
        LayoutModePick(ObjectMode);
        selected->Select();
        GizmoSetMode(GizmoModeMove);
        g_gizmoOn = true;
        const void* undo = UndoLast();
        const int nextTools[] = { GizmoModeRotate, GizmoModeScale, GizmoModeMove };
        for (int tool : nextTools) {
            Frame();
            const int handle = GizmoMode() == GizmoModeRotate ? GizmoFree : GizmoCenter;
            if (!GizmoHandleInScreen(vp, handle, px, py)) { err = "meshtapmodes: falta el centro del gizmo"; return false; }
            x = vp->x + (int)(px + 0.5f); y = vp->y + (int)(py + 0.5f);
            tap(true);
            if (GizmoMode() != tool || InteractionMode != ObjectMode || ActiveObj != selected ||
                !selected->select || (selected->pos - position).Length() > 1e-5f || UndoLast() != undo) {
                err = "el toque del gizmo no cambio inmediatamente de herramienta"; return false;
            }
        }
        x = vp->x + vp->width / 8;
        y = vp->y + vp->height / 3;
        tap(true);
        if (selected->select || InteractionMode != ObjectMode) {
            err = "el toque simple en el fondo debe deseleccionar al levantar el dedo"; return false;
        }
        return true;
    }
    // Click real sobre un punto local de la malla, en coordenadas internas.
    if (cmd == "facepick" || cmd == "vertexclick" || cmd == "partclick") {
        float x, y, z;
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        Mesh* m = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!vp || !m || !(ss >> x >> y >> z)) {
            err = cmd + ": hace falta un visor 3D y un punto local de la malla activa"; return false;
        }
        if (cmd == "facepick" && (m != g_editMesh || EditSelectMode != SelFace)) {
            err = "facepick: hace falta una malla en modo cara"; return false;
        }
        if (cmd == "vertexclick" && (m != g_editMesh || EditSelectMode != SelVertex)) {
            err = "vertexclick: hace falta una malla en modo vértice"; return false;
        }
        Frame();
        Matrix4 world; m->GetWorldMatrix(world);
        float px, py;
        if (!vp->ProjectPoint(world * Vector3(x, y, z), px, py)) { err = cmd + ": punto fuera de vista"; return false; }
        ClickIn(vp->x + (int)(px + 0.5f), vp->y + (int)(py + 0.5f), 1);
        if (cmd == "partclick") {
            if (ActiveObj == m && m->select) return true;
            err = "partclick: no quedó seleccionada la malla"; return false;
        }
        const EditMesh* edit = m->edit;
        if (cmd == "vertexclick") {
            float vx, vy, vz;
            if (!(ss >> vx >> vy >> vz) || !edit || edit->activeIdx < 0 || edit->activeIdx >= edit->NumVerts()) {
                err = "vertexclick: sin vértice activo o sin posición esperada"; return false;
            }
            const GLfloat* p = &edit->pos[(size_t)edit->activeIdx * 3];
            printf("      [vertexclick] vértice (%g,%g,%g)\n", p[0], p[1], p[2]);
            if ((Vector3(p[0], p[1], p[2]) - Vector3(vx, vy, vz)).Length() <= 0.0001f) return true;
            err = "vertexclick: el clic eligió otro vértice"; return false;
        }
        int expected = -1; ss >> expected;
        const int actual = edit && edit->activeIdx >= 0 ? edit->faceSrc[edit->activeIdx] : -1;
        printf("      [facepick] (%g,%g,%g) en (%g,%g): cara %d\n", x, y, z, px, py, actual);
        if (actual != expected) { err = "facepick: el clic eligio otra cara"; return false; }
        return true;
    }
    if (cmd == "meshparts") {
        Mesh* m = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!m) { err = "meshparts: falta la malla activa"; return false; }
        std::string op; ss >> op;
        if (op == "active" || op == "visible") {
            Frame();
            Properties* p = (Properties*)TypeLeaf(rootViewport, 3);
            if (!p || !p->propMeshParts) { err = "meshparts active: falta Propiedades"; return false; }
            const PropListMeshParts* list = static_cast<PropListMeshParts*>(p->propMeshParts->properties[0]);
            int expected = -1; ss >> expected;
            printf("      [meshparts] parte activa %d (esperaba %d)\n", list->selectIndex, expected);
            if (op == "visible" && (expected < list->scrollRow || expected >= list->scrollRow + list->RowsHeight())) {
                err = "meshparts: parte fuera de la lista visible"; return false;
            }
            if (list->mesh == m && list->selectIndex == expected) return true;
            err = "meshparts: la parte activa no coincide"; return false;
        }
        if (op == "purge" || op == "merge") {
            int active = 0, wantActive = 0; ss >> active >> wantActive;
            if (op == "purge") W3dPurgeEmptyMeshParts(m, active);
            else W3dMergeMatchingMeshParts(m, active);
            if (active != wantActive) { err = "meshparts: la parte activa no coincide"; return false; }
            return true;
        }
        std::vector<int> actual, expected;
        int count;
        while (ss >> count) expected.push_back(count);
        if (op == "faces") W3dMeshPartFaceCounts(m, actual);
        else if (op == "occupied") {
            std::vector<char> occupied;
            W3dMeshPartFaceCounts(m, actual, &occupied);
            actual.assign(occupied.begin(), occupied.end());
        }
        else if (op == "drawcounts" && m->edit) actual = m->edit->visCount;
        else if (op == "generated")
            for (size_t i = 0; i < m->genMaterialsGroup.size(); ++i) actual.push_back(m->genMaterialsGroup[i].indicesDrawnCount);
        else { err = "meshparts: operacion desconocida o sin datos de edicion"; return false; }
        printf("      [meshparts] %s:", op.c_str());
        for (size_t i = 0; i < actual.size(); ++i) printf(" %d", actual[i]);
        printf("\n");
        if (actual != expected) { err = "meshparts: los conteos no coinciden"; return false; }
        return true;
    }
    // 'viewportstats <vertices> <caras> <triangulos>': topologia visible en el overlay del visor.
    if (cmd == "viewportstats") {
        int verts, faces, tris;
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp || !(ss >> verts >> faces >> tris)) { err = "viewportstats: falta el visor o la topologia esperada"; return false; }
        const bool hadVerts = vp->OverlayStatVertices, hadFaces = vp->OverlayStatFaces;
        vp->OverlayStatVertices = vp->OverlayStatFaces = true;
        Frame();
        vp->OverlayStatVertices = hadVerts;
        vp->OverlayStatFaces = hadFaces;
        printf("      [viewportstats] %d vertices, %d caras, %d triangulos, %d llamadas GL\n",
               vp->statVisibleVerts, vp->statVisibleFaces, vp->statVisibleTris, vp->statSceneGL);
        if (vp->statVisibleVerts != verts || vp->statVisibleFaces != faces || vp->statVisibleTris != tris) {
            err = "viewportstats: no coincide la topologia visible";
            return false;
        }
        return true;
    }
    // 'viewlocal <objeto> <0|1>': ese objeto se ve (1) o no (0) en la vista local de la Vista 3D activa. Lo que
    // nace mientras dura (Separar con P) se tiene que ver: si no, desaparece y parece un error
    if (cmd == "viewlocal") {
        std::string name; int v = -1; ss >> name >> v;
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!vp || !o) { err = "viewlocal: sin Vista 3D o sin objeto '" + name + "'"; return false; }
        Frame();
        if (!vp->localViewActive) { err = "vistalocal: la Vista 3D no esta en view local"; return false; }
        const int has = vp->localViewSet.count(o) ? 1 : 0;
        printf("      [vistalocal] '%s' %s en la view local (esperaba %d)\n", name.c_str(), has ? "se ve" : "NO se ve", v);
        if (has != v) { err = "viewlocal: '" + name + "' no quedo como se esperaba en la view local"; return false; }
        return true;
    }
    // 'pickvertex abajo|arriba': en el Modo Edicion, elige SOLO el vertice mas bajo (o mas alto) de la malla, como
    // un click sobre el (el polo de abajo de una esfera: ahi va el cursor 3D para aplastarla desde el piso)
    if (cmd == "pickvertex") {
        std::string q; ss >> q;
        Mesh* m = (Mesh*)g_editMesh;
        if (!m) { err = "pickvertex: no hay una malla en Modo Edicion"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e || e->NumVerts() <= 0) { err = "pickvertex: la malla no tiene vertices"; return false; }
        int best = 0;
        for (int k = 1; k < e->NumVerts(); k++) {
            const float y = e->pos[(size_t)k * 3 + 1], yb = e->pos[(size_t)best * 3 + 1];
            if (q == "up" ? y > yb : y < yb) best = k;
        }
        EditSelectMode = SelVertex;
        e->SelectAll(false);
        e->ToggleVert(best, true);
        g_redraw = true; Frame();
        return true;
    }
    // 'picknear <x> <y> <z>': en el Modo Edicion elige SOLO el elemento del modo actual (vertice, arista o cara) mas
    // cercano a ese punto de la malla (en local, como Propiedades: Z arriba). Es el click de la persona sobre "la cara de
    // adelante" o "la arista de afuera", sin depender de la camara
    if (cmd == "picknear") {
        float ux = 0, uy = 0, uz = 0; std::string add; ss >> ux >> uy >> uz >> add;
        const bool sum = (add == "+");           // '+': se suma a lo que ya estaba elegido (Shift + click)
        const float px = ux, py = uz, pz = uy;   // Z arriba -> interno (Y arriba)
        Mesh* m = (Mesh*)g_editMesh;
        if (!m) { err = "picknear: no hay una malla en Modo Edicion"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e) { err = "picknear: sin edit mesh"; return false; }
        int best = -1; float dBest = 1e30f;
        if (EditSelectMode == SelFace) {
            for (int f = 0; f < e->NumFaces(); f++) {
                const float* c = &e->faceCenter[(size_t)f * 3];
                const float d = (c[0]-px)*(c[0]-px) + (c[1]-py)*(c[1]-py) + (c[2]-pz)*(c[2]-pz);
                if (d < dBest) { dBest = d; best = f; }
            }
            if (!sum) e->SelectAll(false); if (best >= 0) e->ToggleFace(best, !sum);
        } else if (EditSelectMode == SelEdge) {
            for (int a = 0; a < e->NumEdges(); a++) {
                const int k0 = e->lineIdx[(size_t)a * 2], k1 = e->lineIdx[(size_t)a * 2 + 1];
                const float* p0 = &e->pos[(size_t)k0 * 3]; const float* p1 = &e->pos[(size_t)k1 * 3];
                const float cx = (p0[0]+p1[0])*0.5f, cy = (p0[1]+p1[1])*0.5f, cz = (p0[2]+p1[2])*0.5f;
                const float d = (cx-px)*(cx-px) + (cy-py)*(cy-py) + (cz-pz)*(cz-pz);
                if (d < dBest) { dBest = d; best = a; }
            }
            if (!sum) e->SelectAll(false); if (best >= 0) e->ToggleEdge(best, !sum);
        } else {
            for (int k = 0; k < e->NumVerts(); k++) {
                const float* q = &e->pos[(size_t)k * 3];
                const float d = (q[0]-px)*(q[0]-px) + (q[1]-py)*(q[1]-py) + (q[2]-pz)*(q[2]-pz);
                if (d < dBest) { dBest = d; best = k; }
            }
            if (!sum) e->SelectAll(false); if (best >= 0) e->ToggleVert(best, !sum);
        }
        if (best < 0) { err = "picknear: no hay elementos"; return false; }
        printf("      [elegircerca] elemento %d a %.4f m\n", best, sqrtf(dBest));
        g_redraw = true; Frame();
        return true;
    }
    // 'linked': agranda lo elegido a toda la pieza conectada (Seleccionar Vinculado, la L)
    if (cmd == "linked") {
        Mesh* m = (Mesh*)g_editMesh;
        if (!m) { err = "linked: no hay una malla en Modo Edicion"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        int k = -1;
        for (int i = 0; i < e->NumVerts() && k < 0; i++) if (i < (int)e->vertSel.size() && e->vertSel[i]) k = i;
        if (k < 0) for (int f = 0; f < e->NumFaces() && k < 0; f++) if (f < (int)e->faceSel.size() && e->faceSel[f] && !e->faces[f].empty()) k = e->faces[f][0];
        if (k < 0) for (int a = 0; a < e->NumEdges() && k < 0; a++) if (a < (int)e->edgeSel.size() && e->edgeSel[a]) k = e->lineIdx[(size_t)a * 2];
        if (k < 0) { err = "linked: no hay nada elegido"; return false; }
        e->SelectLinked(k, EditSelectMode, false);
        g_redraw = true; Frame();
        return true;
    }
    // 'proxyw3d <archivo.w3d>': Add > Proxy W3D como si el explorador hubiera elegido ese .w3d (queda abierto el .w3d por
    // dentro). 'fbenter <nombre>': en el explorador abierto, entra a esa carpeta o elige ese archivo. 'fbaccept': el
    // boton verde. 'fbshow': lo que muestra (la ruta, las entradas y el boton)
    if (cmd == "proxyw3d") {
        std::string r; ss >> r;
        extern void LayoutProxyW3dFrom(const std::string&);
        LayoutProxyW3dFrom(r);
        if (!PopUpActive) { err = "proxyw3d: no se abrio el explorador de la libreria"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    if (cmd == "fbenter" || cmd == "fbaccept" || cmd == "fbshow") {
        FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!fb) { err = cmd + ": no hay un explorador abierto"; return false; }
        if (cmd == "fbenter") { const std::string n = Rest(ss); if (!fb->EnterName(n)) { err = "fbenter: no hay '" + n + "'"; return false; } }
        else if (cmd == "fbaccept") fb->AcceptNow();
        else {
            printf("      [fbver] '%s':", fb->currentPath.c_str());
            for (size_t i = 0; i < fb->entries.size(); i++) printf(" [%s%s]", fb->entries[i].name.c_str(), fb->entries[i].isDir ? "/" : "");
            printf(" -> boton '%s'\n", fb->LabelAction().c_str());
        }
        g_redraw = true; Frame();
        return true;
    }
    // 'minimemory <KB>': la RAM libre que las vistas previas de la biblioteca dejan (con una enorme: "no hay memoria")
    if (cmd == "minimemory") {
        long kb = 0; ss >> kb;
        extern void W3dThumbnailsMinKB(long);
        W3dThumbnailsMinKB(kb);
        return true;
    }
    // 'menukeyboard <3d|outliner|props|timeline> [abajos]': el OK MANTENIDO del N95 en ese viewport (lo hace activo): el
    // menu contextual de su elemento con foco (antes, 'abajos' veces la flecha abajo del N95). Imprime sus opciones
    if (cmd == "menukeyboard") {
        std::string q; int downs = 0; ss >> q >> downs;
        const int kind = q == "3d" ? 1 : q == "outliner" ? 2 : q == "props" ? 3 : q == "timeline" ? 5 : q == "library" ? 9 : -1;
        if (kind < 0) { err = "menukeyboard: 3d|outliner|biblioteca|props|timeline"; return false; }
        ViewportBase* vp = TypeLeaf(rootViewport, kind);
        if (!vp) { err = "menukeyboard: no hay ese viewport en el layout"; return false; }
        viewPortActive = vp;
        { extern bool LayoutKeyPanelActive(int key); for (int i = 0; i < downs; i++) LayoutKeyPanelActive(1); }
        extern bool LayoutMenuContextKeyboard();
        extern PopupMenu* OpenMenu;
        if (!LayoutMenuContextKeyboard() || !OpenMenu) { err = "menukeyboard: no se abrio ningun menu"; return false; }
        printf("      [menuteclado] %s: '%s' en %d,%d:", q.c_str(), OpenMenu->title.c_str(), OpenMenu->x, OpenMenu->y);
        for (size_t i = 0; i < OpenMenu->items.size(); i++) printf(" [%s]", OpenMenu->items[i]->text.c_str());
        printf("\n");
        g_redraw = true; Frame();
        return true;
    }
    // 'menupick <texto en ingles>': elige esa opcion del menu abierto, como Enter sobre ella (Shift+S y despues
    // "Cursor to Selected")
    if (cmd == "menupick" || cmd == "menuclick") {
        const std::string t = T(Rest(ss).c_str());
        extern PopupMenu* OpenMenu;
        PopupMenu* m = (OpenMenu && OpenMenu->open) ? OpenMenu : NULL;
        int row = -1;
        if (m) for (size_t i = 0; i < m->items.size(); i++) if (m->items[i]->text == t) row = (int)i;
        if (row < 0) {
            err = "menupick: " + std::string(m ? "el menu abierto no tiene '" + t + "' (tiene:" : "no hay ningun menu abierto");
            if (m) { for (size_t i = 0; i < m->items.size(); i++) err += " '" + m->items[i]->text + "'"; err += ")"; }
            return false;
        }
        if (cmd == "menuclick") {
            if (m->gridCell>0) {
                // Hit an actual visible cell, using the widget's own hit test.
                for (int y=m->y; y<m->y+m->height; ++y)
                    for (int x=m->x; x<m->x+m->width; x+=std::max(1,m->gridCell/2))
                        if (m->GridItemAt(x,y)==row) { ClickIn(x,y,1); return true; }
                err="menuclick: la celda está fuera de la vista"; return false;
            }
            const int header = m->title.empty() ? 0 : RowHeightGS + gapGS;
            const int y = m->y + borderGS + header + (row - m->scroll) * (RowHeightGS + gapGS) + RowHeightGS/2;
            ClickIn(m->x + m->width/2, y, 1);
            return true;
        }
        m->selectIndex = row;
        const int id = m->Enter();
        if (id >= 0) m->Run(id);
        g_redraw = true; Frame();
        return true;
    }
    // 'emptyset <forma> <tamanio> <rx> <ry> <rz> [opacidad]': prepara el dibujo del Vacio activo (para armar una escena, como
    // 'cursor3d' u 'origin'; lo que hace la persona se prueba con propclic + menuelegir)
    if (cmd == "emptyset") {
        int fo = 2; float t = 1, rx = 0, ry = 0, rz = 0, op = -1; ss >> fo >> t >> rx >> ry >> rz >> op;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::empty) { err = "emptyset: el activo no es un Vacio"; return false; }
        Empty* e = (Empty*)ActiveObj;
        if (fo >= 0 && fo < EmptyShapes) e->shape = fo;
        e->drawingSize = t; e->rotDrawing = Vector3(rx, ry, rz);
        if (op >= 0) e->imageOpacity = op;   // (6to, opcional: la opacidad de la imagen de una referencia)
        g_redraw = true; Frame();
        return true;
    }
    // 'emptydraw <forma> <tamanio> <rx> <ry> <rz>': el dibujo del Vacio activo (forma: 0 cruz, 1 cuadrado, 2 circulo,
    // 3 esfera). Lo que se elige en Propiedades y lo que vuelve al abrir el .w3d
    if (cmd == "emptydraw") {
        int fo = -1; float t = 0, rx = 0, ry = 0, rz = 0; ss >> fo >> t >> rx >> ry >> rz;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::empty) { err = "emptydraw: el activo no es un Vacio"; return false; }
        const Empty* e = (const Empty*)ActiveObj;
        char b[200];
        snprintf(b, sizeof b, "emptydraw '%s': forma %d, tamanio %.3f, giro %.1f %.1f %.1f (esperaba %d, %.3f, %.1f %.1f %.1f)",
                 e->name.c_str(), e->shape, e->drawingSize, e->rotDrawing.x, e->rotDrawing.y, e->rotDrawing.z, fo, t, rx, ry, rz);
        printf("      %s\n", b);
        if (e->shape != fo || fabsf(e->drawingSize - t) > 1e-3f || fabsf(e->rotDrawing.x - rx) > 0.05f || fabsf(e->rotDrawing.y - ry) > 0.05f ||
            fabsf(e->rotDrawing.z - rz) > 0.05f) { err = b; return false; }
        return true;
    }
    // 'keyobj <frame> <x>': el objeto activo en X = x (interno) y un keyframe de todo en ese cuadro (la I)
    if (cmd == "keyobj") {
        int f = 1; float px = 0; ss >> f >> px;
        if (!ActiveObj) { err = "keyobj: sin objeto activo"; return false; }
        extern int CurrentFrame; extern void InsertKeyframeObject(int);
        CurrentFrame = f; ActiveObj->pos.x = px; InsertKeyframeObject(0);
        g_redraw = true; Frame();
        return true;
    }
    // 'curvepoints <tipo> <n>': la forma de una curva (la MISMA cuenta del motor, KfEasing): n+1 puntos t -> fraccion
    // del camino. Para dibujarla al lado de la pelota que la usa
    if (cmd == "curvepoints") {
        std::string q; int n = 32; ss >> q >> n;
        const int v = InterpByName(q);
        if (v < 0 || n < 2) { err = "curvepoints: uso: curvepoints <tipo> <n>"; return false; }
        for (int i = 0; i <= n; i++) {
            const float t = (float)i / (float)n;
            const float y = (v == KfLinear) ? t : (v == KfBezier) ? t * t * (3.0f - 2.0f * t) : KfEasing(v, t);
            printf("      [curvapuntos] %.5f %.5f\n", t, y);
        }
        return true;
    }
    // 'keyset <frame> <loc|esc> <x> <y> <z>': el objeto activo con esa posicion o esa escala (como Propiedades: Z
    // arriba) y un keyframe SOLO de eso en ese cuadro (I > Solo Localizacion / Solo Escala). Para armar una demo
    if (cmd == "keyset") {
        int f = 1; std::string q; float ux = 0, uy = 0, uz = 0; ss >> f >> q >> ux >> uy >> uz;
        if (!ActiveObj) { err = "keyset: sin objeto activo"; return false; }
        extern int CurrentFrame; extern void InsertKeyframeObject(int);
        CurrentFrame = f;
        if (q == "loc") { ActiveObj->pos.x = ux; ActiveObj->pos.y = uz; ActiveObj->pos.z = uy; InsertKeyframeObject(KfChannelLoc); }
        else if (q == "esc") { ActiveObj->scale.x = ux; ActiveObj->scale.y = uz; ActiveObj->scale.z = uy; InsertKeyframeObject(KfChannelScl); }
        else { err = "keyset: uso: keyset <frame> loc|esc <x> <y> <z>"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'curvemod <loc|rot|esc> <x|y|z> <ciclos|ruido|escalon|suave> [campo valor]...': agrega un MODIFICADOR DE CURVA
    // (Animation.h, KfModifier) a esa curva del objeto activo (Z arriba, como Propiedades), lo mismo que Agregar en la
    // tarjeta "Modificadores de curva". Campos: fuerza, escala, fase, profundidad, paso, ancho, sigma, influencia y
    // antes / despues (los ciclos: 0 sin ciclos, 1 repetir, 2 con desplazamiento, 3 en espejo)
    if (cmd == "curvemod") {
        std::string q, e, t; ss >> q >> e >> t;
        if (!ActiveObj) { err = "curvemod: sin objeto activo"; return false; }
        const int prop = (q == "loc") ? AnimPosition : (q == "rot") ? AnimRotation : (q == "esc") ? AnimScale : -1;
        const int comp = (e == "x") ? AnimX : (e == "y") ? AnimZ : (e == "z") ? AnimY : -1;   // (Y de la UI = z interno)
        const int type = (t == "cycles") ? KfModCycles : (t == "noise") ? KfModNoise : (t == "step") ? KfModStep
                       : (t == "smooth") ? KfModSmooth : -1;
        if (prop < 0 || comp < 0 || type < 0) { err = "curvemod: uso: curvemod <loc|rot|esc> <x|y|z> <ciclos|ruido|escalon|suave> [campo valor]..."; return false; }
        AnimProperty* ap = NULL;
        for (size_t i = 0; i < AnimationObjects.size() && !ap; i++) {
            if (AnimationObjects[i].obj != ActiveObj) continue;
            for (size_t k = 0; k < AnimationObjects[i].Properties.size(); k++) {
                AnimProperty& c = AnimationObjects[i].Properties[k];
                if (c.Property == prop && c.component == comp) { ap = &c; break; }
            }
        }
        if (!ap) { err = "curvemod: el objeto activo no tiene esa curva (keyframes primero)"; return false; }
        KfModifier m(type);
        std::string field; float v = 0;
        while (ss >> field >> v) {
            if (field == "force") m.force = v; else if (field == "scale") m.scale = v; else if (field == "phase") m.phase = v;
            else if (field == "depth") m.depth = v; else if (field == "step") m.step = v; else if (field == "width") m.width = v;
            else if (field == "sigma") m.sigma = v; else if (field == "before") m.prevMode = (int)v; else if (field == "after") m.afterMode = (int)v;
            else if (field == "influence") { m.useInfluence = true; m.influence = v; }
            else { err = "curvemod: campo desconocido '" + field + "'"; return false; }
        }
        ap->mods.push_back(m);
        extern void ApplyAnimationObjects(); ApplyAnimationObjects();
        g_redraw = true; Frame();
        return true;
    }
    // 'keyinterp <lineal|bezier|in|out|inout> [frame] [loc|rot|esc]': la CURVA de los keyframes del objeto activo (Key >
    // Interpolacion / Easing): lineal (robotico), bezier, o cubica que acelera al arrancar (in), frena al llegar (out) o
    // las dos (inout). Con un cuadro, solo el tramo que SALE de ese cuadro; con loc/rot/esc, solo esas curvas
    // 'scriptval "<objeto>" <tarjeta> <prop> <valor>': lo MISMO que el panel de Propiedades al cambiar un valor de un
    // script (ScriptValSave): lo guarda en el objeto y, con el juego andando, se lo avisa a la sim (SimReresolve)
    // para que el script lo vea en ese momento,
    if (cmd == "scriptval") {
        std::string rest; std::getline(ss, rest);
        size_t a = rest.find('"'), b2 = (a == std::string::npos) ? a : rest.find('"', a + 1);
        if (b2 == std::string::npos) { err = "scriptval: el objeto va entre comillas"; return false; }
        const std::string name = rest.substr(a + 1, b2 - a - 1);
        std::istringstream r2(rest.substr(b2 + 1));
        int card = 0; std::string prop, value; r2 >> card >> prop >> value;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || !o->scriptData || card < 0 || card >= (int)o->scriptData->scripts.size()) {
            err = "scriptval: '" + name + "' no tiene la tarjeta de script " + std::to_string(card); return false;
        }
        W3dScriptEntry& e = o->scriptData->scripts[card];
        bool has = false;
        for (size_t i = 0; i < e.refs.size(); i++) if (e.refs[i].first == prop) { e.refs[i].second = value; has = true; }
        if (!has) e.refs.push_back(std::make_pair(prop, value));
        extern bool SimActive(); extern void SimReresolve(Object*);
        if (SimActive()) SimReresolve(o);
        printf("      [scriptval] '%s' %s = %s%s\n", name.c_str(), prop.c_str(), value.c_str(), SimActive() ? " (en vivo)" : "");
        g_redraw = true; Frame();
        return true;
    }
    // 'scriptref "<objeto>" <tarjeta> <prop> [esperado]': el valor guardado de una propiedad de ese script (lo del
    // inspector); '-' = no tiene valor propio (usa el de fabrica). Con 'esperado', falla si no es ese
    if (cmd == "scriptref") {
        std::string rest; std::getline(ss, rest);
        size_t a = rest.find('"'), b2 = (a == std::string::npos) ? a : rest.find('"', a + 1);
        if (b2 == std::string::npos) { err = "scriptref: el objeto va entre comillas"; return false; }
        const std::string name = rest.substr(a + 1, b2 - a - 1);
        std::istringstream r2(rest.substr(b2 + 1));
        int card = 0; std::string prop, expected; r2 >> card >> prop >> expected;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || !o->scriptData || card < 0 || card >= (int)o->scriptData->scripts.size()) {
            err = "scriptref: '" + name + "' no tiene la tarjeta de script " + std::to_string(card); return false;
        }
        std::string has = "-";
        const W3dScriptEntry& e = o->scriptData->scripts[card];
        for (size_t i = 0; i < e.refs.size(); i++) if (e.refs[i].first == prop) has = e.refs[i].second;
        printf("      [scriptref] '%s' [%d] %s = %s\n", name.c_str(), card, prop.c_str(), has.c_str());
        if (!expected.empty() && has != expected) { err = "scriptref: se esperaba " + expected; return false; }
        return true;
    }
    if (cmd == "keyinterp") {
        std::string q, qp; int fsolo = -1; ss >> q; if (!(ss >> fsolo)) fsolo = -1; ss >> qp;
        const int psolo = (qp == "loc") ? AnimPosition : (qp == "rot") ? AnimRotation : (qp == "esc") ? AnimScale : -1;
        const int v = InterpByName(q);
        if (v < 0) { err = "keyinterp: lineal|bezier|in|out|inout|cuadratica|rebote|elastica [frame] [loc|rot|esc]"; return false; }
        int n = 0;
        for (size_t a = 0; a < AnimationObjects.size(); a++) {
            if (AnimationObjects[a].obj != ActiveObj) continue;
            for (size_t p = 0; p < AnimationObjects[a].Properties.size(); p++) {
                if (psolo >= 0 && AnimationObjects[a].Properties[p].Property != psolo) continue;
                for (size_t k = 0; k < AnimationObjects[a].Properties[p].keyframes.size(); k++) {
                    if (fsolo >= 0 && AnimationObjects[a].Properties[p].keyframes[k].frame != fsolo) continue;
                    AnimationObjects[a].Properties[p].keyframes[k].Interpolation = v; n++;
                }
            }
        }
        if (!n) { err = "keyinterp: el objeto activo no tiene keyframes"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'tl selframe <f> | duplicar | copiar | pegar | valor <texto> | aceptar | cancelar | frame <f>': la LINEA DE TIEMPO
    // por sus funciones de siempre (las de Shift+D, Ctrl+C, Ctrl+V, el numero tipeado mientras se mueve, Enter, Esc)
    if (cmd == "tl") {
        std::string q; ss >> q;
        Timeline* tl = (Timeline*)TypeLeaf(rootViewport, 5);
        if (!tl) { err = "tl: no hay una Linea de tiempo"; return false; }
        extern int CurrentFrame;
        tl->BuildDopeRows();
        if (q == "selframe") { int f = 0; ss >> f; tl->DopeSelectNone(); tl->DopeSelFrame(f, true); }
        else if (q == "duplicate") tl->DopeDuplicateSelection();
        else if (q == "copy") tl->DopeCopySelection();
        else if (q == "paste") tl->DopePaste();
        else if (q == "value") { std::string t; ss >> t; for (size_t i = 0; i < t.size(); i++) NumInputChar((unsigned char)t[i]); }
        else if (q == "accept") tl->DopeMoveConfirm();
        else if (q == "cancel") tl->DopeMoveCancel();
        else if (q == "frame") { int f = 0; ss >> f; CurrentFrame = f; }
        else if (q == "expectframe") {
            int f = 0; ss >> f;
            if (CurrentFrame != f) {
                char message[96];
                snprintf(message, sizeof(message), "tl: fotograma %d, se esperaba %d", CurrentFrame, f);
                err = message;
                return false;
            }
        }
        else if (q == "curves") tl->ChangeMode(true);    // el EDITOR DE CURVAS (View > Curvas)
        else if (q == "dope") tl->ChangeMode(false);
        else if (q == "end") { int f = 0; ss >> f; tl->fEnd = (float)f; tl->ApplyEnd(); }   // el Fin del reloj
        else if (q == "focus") {   // el editor de curvas encuadra TODAS sus curvas (tiempo y valor), como View
            float f0 = 0, f1 = 0, v0 = 0, v1 = 0;
            if (tl->CurveViewRange(false, f0, f1, v0, v1)) tl->CurveFrame(f0, f1, v0, v1);
        }
        else if (q == "view") {   // 'tl vista <frame izq> <frame der> [valor abajo] [valor arriba]': el encuadre
            float f0 = 0, f1 = 30, v0 = 0, v1 = 0; ss >> f0 >> f1; const bool withV = (bool)(ss >> v0 >> v1);
            const float widthStrip = (float)(tl->width - tl->panelW);
            const float zf = widthStrip / ((f1 - f0) > 0.5f ? (f1 - f0) : 0.5f);
            float zv = tl->pxPerUnit, cv = tl->viewCenterV;
            if (withV && v1 > v0) { zv = (float)(tl->height - tl->stripY) / (v1 - v0); cv = (v0 + v1) * 0.5f; }
            tl->ViewApply(zf, f0, zv, cv);
        }
        else if (q == "deletecurve") {   // 'tl borrarcurva <loc|rot|esc> <x|y|z>' (eje como Propiedades: Z arriba)
            std::string qp, qe; ss >> qp >> qe;
            const int p = (qp == "loc") ? AnimPosition : (qp == "rot") ? AnimRotation : (qp == "esc") ? AnimScale : -1;
            const int c = (qe == "x") ? AnimX : (qe == "y") ? AnimZ : (qe == "z") ? AnimY : -1;   // Z arriba -> Y interno
            int n = 0;
            for (size_t a = 0; a < AnimationObjects.size(); a++) {
                if (AnimationObjects[a].obj != ActiveObj) continue;
                for (size_t k = 0; k < AnimationObjects[a].Properties.size(); k++)
                    if (AnimationObjects[a].Properties[k].Property == p && AnimationObjects[a].Properties[k].component == c) {
                        AnimationObjects[a].Properties[k].keyframes.clear(); n++;
                    }
            }
            if (!n) { err = "tl borrarcurva: el objeto activo no tiene esa curva"; return false; }
        }
        else { err = "tl: uso: tl selframe <f>|duplicar|copiar|pegar|valor <texto>|aceptar|cancelar|frame <f>|fin <f>|borrarcurva <p> <eje>"; return false; }
        g_redraw = true; Frame();
        return true;
    }
    // 'keyvalue <loc|rot|esc> <x|y|z> <cuadro> <valor> [interp]': el objeto activo tiene un keyframe en ese cuadro de
    // esa curva, con ese valor (+-0.001) y, si se pasa, esa interpolacion (el int tal cual: 2 bezier, 261 cubica al
    // arrancar, 517 cubica al llegar). El eje es el de la Vista 3D (Z arriba: S Z escala lo vertical). Lo que deja un
    // tutorial de animacion
    if (cmd == "keyvalue") {
        std::string qp, qe; int f = 0; float val = 0; int interp = -1; ss >> qp >> qe >> f >> val; if (!(ss >> interp)) interp = -1;
        if (!ActiveObj) { err = "keyvalue: sin objeto activo"; return false; }
        const int p = (qp == "loc") ? AnimPosition : (qp == "rot") ? AnimRotation : (qp == "esc") ? AnimScale : -1;
        const int c = (qe == "x") ? AnimX : (qe == "y") ? AnimZ : (qe == "z") ? AnimY : -1;   // Z arriba -> Y interno
        const keyFrame* kf = NULL;
        for (size_t a = 0; a < AnimationObjects.size() && !kf; a++) {
            if (AnimationObjects[a].obj != ActiveObj) continue;
            for (size_t k = 0; k < AnimationObjects[a].Properties.size() && !kf; k++) {
                const AnimProperty& ap = AnimationObjects[a].Properties[k];
                if (ap.Property != p || ap.component != c) continue;
                for (size_t i = 0; i < ap.keyframes.size(); i++) if (ap.keyframes[i].frame == f) { kf = &ap.keyframes[i]; break; }
            }
        }
        char b[200];
        if (!kf) { snprintf(b, sizeof b, "keyvalue: no hay keyframe de %s %s en el cuadro %d", qp.c_str(), qe.c_str(), f); err = b; return false; }
        snprintf(b, sizeof b, "keyvalue %s %s @%d = %.4f/%d (esperaba %.4f/%d)", qp.c_str(), qe.c_str(), f, kf->value, kf->Interpolation, val, interp);
        printf("      %s\n", b);
        if (fabsf(kf->value - val) > 0.001f || (interp >= 0 && kf->Interpolation != interp)) { err = b; return false; }
        return true;
    }
    // 'keyshow': imprime las curvas del objeto activo (propiedad, eje interno, y cada keyframe: cuadro=valor/interp).
    // Para comparar lo que deja el tutorial con el .w3d de la persona
    if (cmd == "keyshow") {
        if (!ActiveObj) { err = "keyshow: sin objeto activo"; return false; }
        for (size_t a = 0; a < AnimationObjects.size(); a++) {
            if (AnimationObjects[a].obj != ActiveObj) continue;
            for (size_t k = 0; k < AnimationObjects[a].Properties.size(); k++) {
                const AnimProperty& ap = AnimationObjects[a].Properties[k];
                if (ap.keyframes.empty()) continue;
                printf("      [keyver] p=%d c=%d:", ap.Property, ap.component);
                for (size_t i = 0; i < ap.keyframes.size(); i++)
                    printf(" %d=%.3f/%d", ap.keyframes[i].frame, ap.keyframes[i].value, ap.keyframes[i].Interpolation);
                printf("\n");
            }
        }
        extern int StartFrame, EndFrame;
        printf("      [keyver] rango %d a %d\n", StartFrame, EndFrame);
        return true;
    }
    // 'objkeys <objeto> [n]': cuantos keyframes de ESCENA tiene el objeto (de la raiz activa) sumando TODAS sus
    // animaciones de escena (la activa vive en AnimationObjects; las otras, en su lista). Con n, falla si no son esos.
    // ("Convert to Game": la copia del juego no tiene ninguno y la escena conserva los suyos)
    if (cmd == "objkeys") {
        std::string nm; int expected = -1; ss >> nm >> expected;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "objkeys: no hay un objeto '" + nm + "'"; return false; }
        struct K { static int Of(const std::vector<AnimationObject>& v, Object* o) {
            int n = 0;
            for (size_t a = 0; a < v.size(); a++)
                if (v[a].obj == o)
                    for (size_t k = 0; k < v[a].Properties.size(); k++) n += (int)v[a].Properties[k].keyframes.size();
            return n;
        } };
        int n = K::Of(AnimationObjects, o);
        for (size_t e = 0; e < SceneAnimations.size(); e++)
            if ((int)e != ActiveSceneAnim && SceneAnimations[e]) n += K::Of(SceneAnimations[e]->objects, o);
        printf("      [objkeys] %s: %d keyframe(s) de escena (%d animacion(es) de escena)\n", nm.c_str(), n,
               (int)SceneAnimations.size());
        if (expected >= 0 && n != expected) {
            err = "objkeys: " + nm + " tiene " + std::to_string(n) + " keyframe(s), se esperaban " + std::to_string(expected);
            return false;
        }
        return true;
    }
    // 'objscript <objeto> <fila> [ruta R] [apagado 0|1] [ref P V]...': el script de esa fila de un objeto de la raiz
    // activa: su .lua, su ojo y sus valores (los asserta)
    if (cmd == "objscript") {
        std::string nm; int row = -1; ss >> nm >> row;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o || !o->scriptData || row < 0 || row >= (int)o->scriptData->scripts.size()) {
            err = "objscript: '" + nm + "' no tiene el script " + std::to_string(row); return false;
        }
        const W3dScriptEntry& e = o->scriptData->scripts[(size_t)row];
        printf("      [objscript] %s #%d: %s%s, %d valor(es)\n", nm.c_str(), row, e.path.c_str(), e.off ? " (APAGADO)" : "",
               (int)e.refs.size());
        std::string k;
        while (ss >> k) {
            if (k == "path") {
                std::string r; ss >> r;
                if (e.path != r) { err = "objscript: el script es '" + e.path + "', se esperaba '" + r + "'"; return false; }
            } else if (k == "off") {
                int a = -1; ss >> a;
                if ((e.off ? 1 : 0) != a) { err = std::string("objscript: el script esta ") + (e.off ? "off" : "on"); return false; }
            } else if (k == "ref") {
                std::string p, v; ss >> p >> v;
                bool has = false;
                for (size_t r = 0; r < e.refs.size(); r++)
                    if (e.refs[r].first == p) {
                        has = true;
                        if (e.refs[r].second != v) { err = "objscript: " + p + " = '" + e.refs[r].second + "', se esperaba '" + v + "'"; return false; }
                    }
                if (!has) { err = "objscript: el script no tiene el valor '" + p + "'"; return false; }
            } else { err = "objscript: no entiendo '" + k + "'"; return false; }
        }
        return true;
    }
    // 'objphysics <objeto> poner <estatico|dinamico|personaje|malla> <masa>': le pone un cuerpo rigido (lo de la tarjeta
    // Fisica); 'objphysics <objeto> <tipo|-> [masa M]': asserta el que tiene ('-' = ninguno)
    if (cmd == "objphysics") {
        static const char* kTypes[4] = { "static", "dynamic", "character", "mesh" };
        std::string nm, t; ss >> nm >> t;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o) { err = "objphysics: no hay un objeto '" + nm + "'"; return false; }
        if (t == "set") {
            std::string q; float mass = 1.0f; ss >> q >> mass;
            int type = -1;
            for (int i = 0; i < 4; i++) if (q == kTypes[i]) type = i;
            if (type < 0) { err = "objphysics: uso: objphysics <objeto> poner estatico|dinamico|personaje|malla <masa>"; return false; }
            if (!o->physics) o->physics = new W3dRigidDef();
            o->physics->type = type; o->physics->mass = mass;
            return true;
        }
        const std::string has = o->physics ? std::string(kTypes[o->physics->type & 3]) : std::string("-");
        printf("      [objfisica] %s: %s", nm.c_str(), has.c_str());
        if (o->physics) printf(" masa %.3f", o->physics->mass);
        printf("\n");
        if (has != t) { err = "objfisica: " + nm + " tiene '" + has + "', se esperaba '" + t + "'"; return false; }
        std::string k;
        while (ss >> k) {
            float m = 0.0f; ss >> m;
            if (k == "mass" && o->physics && fabsf(o->physics->mass - m) > 1e-4f) { err = "objphysics: otra masa"; return false; }
        }
        return true;
    }
    // 'armaturestrip <armature> <clip> <frame> [scale S] [repeat R] [clipStart A clipEnd B]': una TIRA de esqueleto en
    // la animacion de escena activa (el armature toca ese clip desde ese frame de la escena: una cinematica), con su
    // escala, sus repeticiones y el pedazo del clip,
    // 'armatureclip <armature> <clip|-> [cabezal F]': el clip ACTIVO del armature (el que reproduce en "Juego") y su
    // cabezal de juego (gameFrame: frames desde el inicio del clip)
    if (cmd == "armaturestrip" || cmd == "armatureclip") {
        std::string nm, clip; ss >> nm >> clip;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o || o->getType() != ObjectType::armature) { err = cmd + ": no hay un armature '" + nm + "'"; return false; }
        Armature* a = (Armature*)o;
        if (cmd == "armaturestrip") {
            int f = 1; ss >> f;
            InitSceneAnimations();
            if (ActiveSceneAnim < 0 || ActiveSceneAnim >= (int)SceneAnimations.size() || W3dArmatureClipByName(a, clip) < 0) {
                err = "armaturestrip: '" + nm + "' no tiene el clip '" + clip + "'"; return false;
            }
            SceneAnimation::SkeletonTrack p; p.armature = a->name; p.clip = clip; p.frame = f;
            std::string k; float v = 0.0f;
            while (ss >> k >> v) { if (k == "scale") p.scale = v; else if (k == "repeat") p.repeat = v;
                                   else if (k == "clipStart") p.clipStart = (int)v; else if (k == "clipEnd") p.clipEnd = (int)v;
                                   else { err = "armaturestrip: no conozco '" + k + "' (scale / repeat / clipStart / clipEnd)";
                                          return false; } }
            SceneAnimations[(size_t)ActiveSceneAnim]->skeletons.push_back(p);
            return true;
        }
        const std::string has = (a->activeAnim >= 0 && a->activeAnim < (int)a->animations.size() && a->animations[(size_t)a->activeAnim])
                                    ? a->animations[(size_t)a->activeAnim]->name : std::string("-");
        printf("      [esqueletoclip] %s: clip %s cabezal %.3f\n", nm.c_str(), has.c_str(), a->gameFrame);
        if (has != clip) { err = "armatureclip: el clip activo de " + nm + " es '" + has + "', se esperaba '" + clip + "'"; return false; }
        std::string k; float v = 0.0f;
        if (ss >> k >> v && k == "playhead" && fabsf(a->gameFrame - v) > 1e-3f) {
            err = "armatureclip: el cabezal de " + nm + " es " + std::to_string(a->gameFrame) + ", se esperaba " + std::to_string(v);
            return false;
        }
        return true;
    }
    // 'trackframe <armature> <cuadro de escena> <cuadro del clip>': la TIRA de la escena activa pone al armature en ESE
    // cuadro de su clip (con fraccion: la escala, las repeticiones y el pedazo del clip). Mira la
    // cuenta (W3dSkeletonTrackClipFrame) y la POSE: las cabezas de los huesos con la tira contra el clip tocado directo
    // en ese cuadro (el cabezal de juego, que interpola), a 1 mm
    if (cmd == "trackframe") {
        std::string nm; int F = 1; float want = 0.0f; ss >> nm >> F >> want;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o || o->getType() != ObjectType::armature) { err = "trackframe: no hay un armature '" + nm + "'"; return false; }
        Armature* a = (Armature*)o;
        InitSceneAnimations();
        const SceneAnimation* e = (ActiveSceneAnim >= 0 && ActiveSceneAnim < (int)SceneAnimations.size())
                                      ? SceneAnimations[(size_t)ActiveSceneAnim] : NULL;
        const SceneAnimation::SkeletonTrack* tr = NULL;
        if (e) for (size_t t = 0; t < e->skeletons.size() && !tr; t++)
            if (W3dSkeletonTrackIs(e->skeletons[t].armature, a)) tr = &e->skeletons[t];
        if (!tr) { err = "trackframe: '" + nm + "' no tiene tira en la escena activa"; return false; }
        const int c = W3dArmatureClipByName(a, tr->clip);
        if (c < 0 || !a->animations[(size_t)c]) { err = "trackframe: '" + nm + "' no tiene el clip '" + tr->clip + "'"; return false; }
        const SkeletalAnimation* cl = a->animations[(size_t)c];
        const bool part = tr->clipEnd >= tr->clipStart;
        const float cf = W3dSkeletonTrackClipFrame(tr->frame, tr->scale, tr->repeat, part ? tr->clipStart : cl->startFrame,
                                                   part ? tr->clipEnd : cl->endFrame, (float)F);
        printf("      [trackframe] %s: cuadro %d de la escena -> %.3f del clip '%s' (desde %d, escala %g, %g vez/veces, clip %d..%d)\n",
               nm.c_str(), F, cf, tr->clip.c_str(), tr->frame, tr->scale, tr->repeat,
               part ? tr->clipStart : cl->startFrame, part ? tr->clipEnd : cl->endFrame);
        if (fabsf(cf - want) > 1e-3f) {
            char m[200]; snprintf(m, sizeof m, "trackframe: %s en el cuadro %d toca el %.3f del clip, se esperaba el %.3f",
                                  nm.c_str(), F, cf, want);
            err = m; return false;
        }
        extern int ActiveAnimKind;
        const int kindWas = ActiveAnimKind, animWas = a->activeAnim; const float gameWas = a->gameFrame;
        ActiveAnimKind = 0; CurrentFrame = F; a->lastPoseFrame = -999999; a->poseDirty = false; EvaluatePoseSkeleton(a, F);
        std::vector<Vector3> byTrack;
        for (size_t b = 0; b < a->bones.size(); b++) byTrack.push_back(a->bones[b].poseHead);
        ActiveAnimKind = 2; a->activeAnim = c; a->gameFrame = cf - (float)cl->startFrame;
        a->lastPoseFrame = -999999; EvaluatePoseSkeleton(a, F);
        float d = 0.0f;
        for (size_t b = 0; b < a->bones.size(); b++) { const float q = (a->bones[b].poseHead - byTrack[b]).Length(); if (q > d) d = q; }
        ActiveAnimKind = kindWas; a->activeAnim = animWas; a->gameFrame = gameWas; a->lastPoseFrame = -999999;
        if (d > 0.001f) {
            char m[200]; snprintf(m, sizeof m, "trackframe: la pose de %s con la tira difiere %.4f del clip en el %.3f", nm.c_str(), d, cf);
            err = m; return false;
        }
        return true;
    }
    // 'genver <malla> save|same|changed': la version de la malla GENERADA por sus modificadores (Mesh::genVersion, sube
    // cada vez que se regenera): 'save' la anota, 'same' / 'changed' asertan que no / si se regenero desde entonces
    if (cmd == "genver") {
        static unsigned saved = 0; static std::string savedOf;
        std::string nm, what; ss >> nm >> what;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "genver: no hay una malla '" + nm + "'"; return false; }
        const unsigned v = ((Mesh*)o)->genVersion;
        printf("      [genver] %s: version %u\n", nm.c_str(), v);
        if (what == "save") { saved = v; savedOf = nm; return true; }
        if (savedOf != nm) { err = "genver: primero 'genver " + nm + " save'"; return false; }
        if (what == "same" && v != saved) { err = "genver: '" + nm + "' se regenero (" + std::to_string(saved) + " -> " + std::to_string(v) + ")"; return false; }
        if (what == "changed" && v == saved) { err = "genver: '" + nm + "' no se regenero"; return false; }
        if (what != "same" && what != "changed") { err = "genver: uso genver <malla> save|same|changed"; return false; }
        return true;
    }
    // 'gles2tramos on|off' / 'gles2tramos minimo <n>': el backend ES2 hace como un GL ES SIN OES_element_index_uint (las
    // mallas de mas de 65536 vertices van en tramos de 16 bits) / la ultima que subio asi armo al menos <minimo> tramos
    if (cmd == "gles2tramos") {
        std::string w; ss >> w;
        if (w == "on" || w == "off") { w3dEngine::g_indices16 = (w == "on"); printf("      [gles2tramos] %s\n", w.c_str()); return true; }
        if (w == "minimo") {
            int mn = 1; ss >> mn;
            printf("      [gles2tramos] la ultima malla grande fue en %d tramo(s)\n", w3dEngine::g_indexChunks);
            if (w3dEngine::g_indexChunks < mn) { err = "gles2tramos: " + std::to_string(w3dEngine::g_indexChunks) + " tramo(s), se esperaban " + std::to_string(mn); return false; }
            return true;
        }
        err = "gles2tramos: uso gles2tramos on|off | gles2tramos minimo <n>"; return false;
    }
    // 'trackpose <objeto> <f0> <f1> [paso]': la pose que le dan las TIRAS de la escena (con su escala y repeticiones) al
    // armature <objeto> -o al primero que cuelga de el: un proxy-, cuadro por cuadro: "TPOSE <cuadro> <hueso> x y z" con
    // la cabeza de cada hueso en el MUNDO. Para comparar una escena con proxies contra la original (Scene_7, 2026-11-28)
    if (cmd == "trackpose") {
        std::string nm; int f0 = 1, f1 = 1, step = 1; ss >> nm >> f0 >> f1 >> step; if (step < 1) step = 1;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        struct F { static Armature* Find(Object* o) {
            if (!o) return NULL;
            if (o->getType() == ObjectType::armature) return (Armature*)o;
            for (size_t i = 0; i < o->Childrens.size(); i++) { Armature* r = Find(o->Childrens[i]); if (r) return r; }
            return NULL; } };
        Armature* a = F::Find(o);
        if (!a) { err = "trackpose: '" + nm + "' no es ni tiene un armature"; return false; }
        extern int ActiveAnimKind;
        InitSceneAnimations();
        ActiveAnimKind = 0;
        for (size_t c = 0; c < a->animations.size(); c++) if (a->animations[c])   // (los rangos de sus clips)
            printf("      [trackpose] '%s': clip '%s' de %d a %d\n", nm.c_str(), a->animations[c]->name.c_str(),
                   a->animations[c]->startFrame, a->animations[c]->endFrame);
        Matrix4 W; a->GetWorldMatrix(W);
        for (int f = f0; f <= f1; f += step) {
            CurrentFrame = f; a->lastPoseFrame = -999999; a->poseDirty = false; EvaluatePoseSkeleton(a, f);
            for (size_t b = 0; b < a->bones.size(); b++) {
                const Vector3 p = W * a->bones[b].poseHead;
                printf("TPOSE %d %d %.5f %.5f %.5f\n", f, (int)b, p.x, p.y, p.z);
            }
        }
        return true;
    }
    // 'tlframes <f1> <f2> ...': la Linea de tiempo tiene keyframes EXACTAMENTE en esos cuadros
    if (cmd == "tlframes") {
        Timeline* tl = (Timeline*)TypeLeaf(rootViewport, 5);
        if (!tl) { err = "tlframes: no hay una Linea de tiempo"; return false; }
        tl->BuildDopeRows();
        std::vector<int> has; tl->DopeFramesNav(has);
        std::vector<int> esp; int f; while (ss >> f) esp.push_back(f);
        std::string sh, se; char b[16];
        for (size_t i = 0; i < has.size(); i++) { snprintf(b, sizeof b, "%d ", has[i]); sh += b; }
        for (size_t i = 0; i < esp.size(); i++) { snprintf(b, sizeof b, "%d ", esp[i]); se += b; }
        printf("      [tlframes] hay: %s(esperaba: %s)\n", sh.c_str(), se.c_str());
        if (has != esp) { err = "tlframes: hay keyframes en " + sh + "y se esperaba " + se; return false; }
        return true;
    }
    if (cmd == "checkgizmomode") {
        int expected;
        if (!(ss >> expected) || expected != GizmoMode()) {
            err = "el modo del gizmo no coincide con el esperado"; return false;
        }
        return true;
    }
    // 'gizmomode <0|1|2>': el gizmo en mover / rotar / escalar
    if (cmd == "gizmomode") { int mo = 0; ss >> mo; GizmoSetMode(mo); g_redraw = true; Frame(); return true; }
    // 'fingergizmo <manija> <dx> <dy> <pasos>': el DEDO agarra esa manija del gizmo y la arrastra despacio, con la espera
    // de un toque de verdad. La camara NO se tiene que mover en ningun momento (antes orbitaba hasta pasar el umbral y
    // recien ahi giraba el objeto) y el objeto si tiene que cambiar
    if (cmd == "fingergizmo") {
        int man = -1, dx = 0, dy = 0, steps = 10; ss >> man >> dx >> dy >> steps;
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp || !ActiveObj) { err = "fingergizmo: sin Vista 3D o sin objeto activo"; return false; }
        Frame();
        float sx = 0, sy = 0;
        if (!GizmoHandleInScreen(vp, man, sx, sy)) { err = "fingergizmo: la manija no se ve"; return false; }
        const int x0 = vp->x + (int)(sx + 0.5f), y0 = vp->y + (int)(sy + 0.5f);
        const Vector3 cam0 = vp->viewPos;
        Vector3 initialAngles;
        const bool normals = NormalEditAngles(initialAngles);
        const Quaternion r0 = ActiveObj->Rot(); const Vector3 p0 = ActiveObj->pos, e0 = ActiveObj->scale;
        Moved(SDL_TOUCH_MOUSEID, 0, x0, y0, x0, y0); SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x0, y0); SendFinger(SDL_FINGERDOWN, 1, x0, y0, x0, y0);
        SDL_Delay(250);   // (pasada la espera anti-gesto: un dedo que se queda un momento antes de arrastrar)
        int px = x0, py = y0; bool cameraStill = true;
        if (steps < 1) steps = 1;
        for (int k = 1; k <= steps; k++) {
            const int x = x0 + dx * k / steps, y = y0 + dy * k / steps;
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x, y, px, py); SendFinger(SDL_FINGERMOTION, 1, x, y, px, py);
            px = x; py = y;
            const Vector3 d = vp->viewPos - cam0;
            if (fabsf(d.x) + fabsf(d.y) + fabsf(d.z) > 1e-4f) cameraStill = false;
            SDL_Delay(15);
        }
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, px, py); SendFinger(SDL_FINGERUP, 1, px, py, px, py);
        const Quaternion r1 = ActiveObj->Rot();
        const bool change = fabsf(r1.w - r0.w) + fabsf(r1.x - r0.x) + fabsf(r1.y - r0.y) + fabsf(r1.z - r0.z) > 1e-4f ||
                            (ActiveObj->pos - p0).Length() > 1e-4f || (ActiveObj->scale - e0).Length() > 1e-4f;
        printf("      [dedogizmo] la camara %s, el objeto %s\n", cameraStill ? "still" : "SE MOVIO", change ? "change" : "NO cambio");
        if (!cameraStill) { err = "fingergizmo: la camara orbito mientras el dedo arrastraba el gizmo"; return false; }
        if (normals) {
            Vector3 angles;
            if (change || !NormalEditAngles(angles) || (angles-initialAngles).Length() < 0.1f) {
                err = "fingergizmo: debian girar las normales y quedar fijo el objeto"; return false;
            }
            return true;
        }
        if (!change) { err = "fingergizmo: el objeto no cambio"; return false; }
        return true;
    }
    // 'gridmenu <sub>': EL MENU EN CUADRICULA abierto (los pinceles, el stencil), por las mismas puertas que el mouse. <celda>
    // = su numero o su texto (sin mayusculas: "classic")
    //    gridmenu hover <celda>        el mouse pasa por esa celda
    //    gridmenu click <celda>        un click en esa celda
    //    gridmenu sub <titulo|none>    ASSERT: el submenu abierto (su titulo) o ninguno
    //    gridmenu thumbs <n|more>      ASSERT: cuantas celdas del menu o submenu visible tienen su vista previa (unos cuadros despues)
    if (cmd == "gridmenu") {
        extern PopupMenu* OpenMenu;
        std::string sub, arg; ss >> sub >> arg;
        PopupMenu* m = OpenMenu;
        if (!m || !m->open || m->gridCell <= 0) { err = "gridmenu: no hay un menu en cuadricula abierto"; return false; }
        struct G {
            static std::string Low(std::string t) { for (size_t i = 0; i < t.size(); i++) if (t[i] >= 'A' && t[i] <= 'Z') t[i] = (char)(t[i] - 'A' + 'a'); return t; }
            static int Index(PopupMenu* mm, const std::string& a) {
                if (!a.empty() && a[0] >= '0' && a[0] <= '9') return atoi(a.c_str());
                for (size_t i = 0; i < mm->items.size(); i++) if (Low(mm->items[i]->text) == Low(a)) return (int)i;
                return -1; }
            static bool Point(PopupMenu* mm, int i, int& px, int& py) {   // un punto ADENTRO de la celda i
                for (int yy = mm->y; yy < mm->y + mm->height; yy += 2) for (int xx = mm->x; xx < mm->x + mm->width; xx += 2)
                    if (mm->GridItemAt(xx, yy) == i) { px = xx + 6; py = yy + 6; return true; }
                return false; } };
        if (sub == "hover" || sub == "click") {
            const int i = G::Index(m, arg); int px = 0, py = 0;
            if (i < 0 || !G::Point(m, i, px, py)) { err = "gridmenu: no hay esa celda a la vista"; return false; }
            if (sub == "hover") m->MouseMove(px, py);
            else { const int id = m->Click(px, py); if (id >= 0) m->Run(id); }
            Frame(); return true;
        }
        if (sub == "sub") {
            const std::string has = (m->openSubmenu && m->openSubmenu->open) ? m->openSubmenu->title : std::string("none");
            printf("      [gridmenu] submenu abierto: %s (esperaba %s)\n", has.c_str(), arg.c_str());
            if (G::Low(has) != G::Low(arg)) { err = "gridmenu sub: el submenu abierto es " + has; return false; }
            return true;
        }
        if (sub == "thumbs") {
            PopupMenu* sm = (m->openSubmenu && m->openSubmenu->open) ? m->openSubmenu : m;
            int n = 0;
            for (int f = 0; f < 30; f++) {   // (se cargan de a poco, unas por cuadro)
                g_redraw = true; Frame();
                n = 0; for (size_t i = 0; i < sm->items.size(); i++) if (sm->items[i]->thumb) n++;
                if (n == (int)sm->items.size()) break;
            }
            printf("      [gridmenu] %d de %d celdas con su vista previa\n", n, (int)sm->items.size());
            if (arg == "all" ? n != (int)sm->items.size() : arg == "more" ? n == 0 : n != atoi(arg.c_str())) { err = "gridmenu thumbs: no son esas"; return false; }
            return true;
        }
        err = "gridmenu: hover | click | sub | thumbs"; return false;
    }
    // 'painteye 0|1': EL OJO de la pintura (lo oculto con H en Edit Mode a la vista o no; Mesh.h g_w3dPaintShowHidden)
    if (cmd == "painteye") { int v = 0; ss >> v; g_w3dPaintShowHidden = (v != 0); Frame(); return true; }
    if (cmd == "paintcache") {
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp || InteractionMode != TexturePaint) { err = "paintcache: falta Texture Paint"; return false; }
        extern unsigned WP3DOcclusionRevision();
        viewPortActive = vp;
        Viewport3DActive = vp;
        Frame();
        const unsigned before = WP3DOcclusionRevision();
        Frame();
        if (!before || WP3DOcclusionRevision() != before) { err = "paintcache: no reutilizo el mapa"; return false; }
        for (int i = 0; i < 3; i++) {
            vp->OrbitArrow(12, 5);
            Frame();
            if (WP3DOcclusionRevision() != before) { err = "paintcache: recalculo durante la orbita"; return false; }
        }
        SDL_Delay(150);
        Frame();
        if (WP3DOcclusionRevision() != before + 1) { err = "paintcache: no preparo el mapa al parar"; return false; }
        Frame();
        if (WP3DOcclusionRevision() != before + 1) { err = "paintcache: no reutilizo el mapa preparado"; return false; }
        return true;
    }
    if (cmd == "paint3dkeypad") {
        ViewportBase* vp = TypeLeaf(rootViewport, 1);
        if (!vp || !vp->BrushBarVisible()) { err = "paint3dkeypad: falta el pincel 3D"; return false; }
        viewPortActive = vp;
        extern bool LayoutToolbarKey(int);
        extern bool LayoutToolbarFocusActive();
        extern bool LayoutToolbarFocusToggle();
        extern bool LayoutMoveVirtualPaint(int, int);
        std::string action; ss >> action;
        bool ok = false;
        if (action == "paint") {
            Frame();
            const int x = vp->x + vp->width / 2, y = vp->y + vp->height / 2;
            ok = LayoutClickViewport(x - 12, y) && LayoutMoveVirtualPaint(x, y);
            LayoutReleaseViewport(x, y);
        } else if (action == "blank") {
            TextureEditable* texture = ActiveObj && ActiveObj->getType() == ObjectType::mesh
                ? TexEditFind(UVShownTexture((Mesh*)ActiveObj)) : NULL;
            ok = texture && !texture->rgba.empty();
            for (size_t i = 0; ok && i + 3 < texture->rgba.size(); i += 4)
                ok = texture->rgba[i] == 128 && texture->rgba[i + 1] == 128 && texture->rgba[i + 2] == 128;
        } else if (action == "softleft") {
            const bool focused = LayoutToolbarFocusActive() || BrushBarFocus() >= 0;
            const bool wasOpen = LayoutMenuOpen();
            LayoutToggleBarActiveViewport();
            ok = !LayoutToolbarFocusActive() && BrushBarFocus() < 0 &&
                 LayoutMenuOpen() == (!focused && !wasOpen);
        } else if (action == "softright") {
            ok = LayoutToolbarFocusToggle() && LayoutToolbarFocusActive();
        } else if (action == "softrightheader") {
            extern bool LayoutPaintControlsFromHeader();
            LayoutToggleBarActiveViewport();
            ok = LayoutMenuOpen() && LayoutPaintControlsFromHeader() && !LayoutMenuOpen() &&
                 !LayoutToolbarFocusActive() && BrushBarFocus() == 0;
            LayoutToolbarKey(LayoutKey::Cancel);
        } else if (action == "clone") {
            extern bool Viewport3DCloneSource(Viewport3D*, int, int);
            Frame();
            ok = Viewport3DCloneSource(static_cast<Viewport3D*>(vp), vp->x + vp->width / 2, vp->y + vp->height / 2)
                 && BrushCloneHasSource();
        } else if (action == "stencilkeys") {
            extern bool StencilKeypadStart(int);
            extern bool StencilKeypadActive();
            extern void StencilKeypadArrow(int, int);
            extern void StencilKeypadExactValue();
            Texture* texture = ActiveObj && ActiveObj->getType() == ObjectType::mesh
                ? UVShownTexture(static_cast<Mesh*>(ActiveObj)) : NULL;
            StencilSet(texture);
            StencilEditing() = true;
            const StencilXform before = StencilTransform();
            ok = StencilKeypadStart(0) && StencilKeypadActive();
            StencilKeypadArrow(1, -1);
            ok = ok && StencilTransform().cx > before.cx && StencilTransform().cy < before.cy;
            StencilKeypadExactValue();
            ok = ok && PopUpActive && TextFieldInputChar('1') && TextFieldInputChar('2');
            LayoutKeyPanelActive(LayoutKey::Enter);
            ok = ok && PopUpActive && TextFieldInputChar('-') && TextFieldInputChar('6');
            LayoutKeyPanelActive(LayoutKey::Enter);
            float x, y, width, height;
            StencilFrame(vp, x, y, width, height);
            ok = ok && !PopUpActive && fabsf((StencilTransform().cx - before.cx) * width - 12.0f) < 0.001f &&
                 fabsf((StencilTransform().cy - before.cy) * height + 6.0f) < 0.001f;
            StencilKeyCancel();
            ok = ok && StencilTransform().cx == before.cx && StencilTransform().cy == before.cy;
            ok = StencilKeypadStart(1) && ok;
            StencilKeypadArrow(1, 0);
            ok = ok && StencilTransform().rot > before.rot;
            StencilKeyConfirm();
            ok = StencilKeypadStart(2) && ok;
            StencilKeypadArrow(0, -1);
            ok = ok && StencilTransform().height > before.height;
            StencilSet(NULL);
        } else if (action == "shortcuts") {
            const float radius = BrushGet().radiusPx;
            PaintBarResizeBrush(+1);
            ok = BrushGet().radiusPx > radius && PaintBarKeypadShortcut(vp, '8') && PopUpActive;
            if (PopUpActive) LayoutKeyUI(LayoutKey::Cancel, 0, 0);
            ok = ok && PaintBarKeypadShortcut(vp, '9') && LayoutMenuOpen() && OpenMenu->gridCell > 0;
            if (LayoutMenuOpen()) LayoutKeyUI(LayoutKey::Cancel, 0, 0);
        } else if (action == "brushgrid") {
            if (!PaintBarKeypadShortcut(vp, '7') || !LayoutMenuOpen() || OpenMenu->gridCell <= 0) {
                err = "paint3dkeypad: falta la cuadricula de pinceles";
                return false;
            }
            PopupMenu* menu = OpenMenu;
            const int count = (int)menu->items.size();
            int group = 0;
            while (group < count && !menu->items[group]->submenu) ++group;
            if (group < count) {
                menu->selectIndex = group;
                LayoutKeyUI(LayoutKey::Right, 0, 0);
                ok = menu->selectIndex == (group + 1) % count && !menu->openSubmenu;
                LayoutKeyUI(LayoutKey::Left, 0, 0);
                LayoutKeyUI(LayoutKey::Enter, 0, 0);
                PopupMenu* submenu = menu->openSubmenu;
                ok = ok && submenu && submenu->open && submenu->gridCell > 0;
                if (ok) {
                    submenu->selectIndex = 0;
                    LayoutKeyUI(LayoutKey::Left, 0, 0);
                    ok = submenu->open && submenu->selectIndex == (int)submenu->items.size() - 1;
                }
            }
            LayoutKeyUI(LayoutKey::Cancel, 0, 0);
        } else if (action == "radius" || action == "value") {
            std::string digits; ss >> digits;
            const int index = action == "radius" ? 0 : 1;
            ok = LayoutToolbarKey(index == 0 ? LayoutKey::Up : LayoutKey::Right) &&
                BrushBarFocus() == index && LayoutToolbarKey(LayoutKey::Enter) && NumEditActive();
            if (ok) {
                for (size_t i = 0; i < digits.size(); ++i) TextFieldInputChar(digits[i]);
                LayoutKeyPanelActive(LayoutKey::Enter);
                const float value = index == 0 ? BrushGet().radiusPx : BrushGet().force * 100.0f;
                ok = !NumEditActive() && fabsf(value - (float)atoi(digits.c_str())) < 0.01f;
            }
        } else if (action == "cancel") {
            ok = LayoutToolbarKey(LayoutKey::Cancel) && BrushBarFocus() < 0;
        } else {
            const int role = action == "brush" ? PB_Brush : action == "texel" ? PB_Texel :
                             action == "stencil" ? PB_Stencil : action == "history" ? PB_Source : PB_Swatch0;
            const bool texel = BrushTexelPreview();
            if (action == "swatch") {
                const float sample[4] = { 0, 1, 0, 1 };
                PaintColorUsed(sample);
            }
            vp->ToolbarUpdate();
            for (size_t i = 0; LayoutToolbarFocusActive() && i < vp->ToolButtons.size(); ++i) {
                if (vp->ToolButtons[vp->toolFocus]->role == role) {
                    ok = LayoutToolbarKey(LayoutKey::Enter);
                    break;
                }
                LayoutToolbarKey(LayoutKey::Right);
            }
            if (action == "texel") ok = ok && BrushTexelPreview() != texel;
            else if (action == "swatch") ok = ok && BrushGet().color[1] == 1.0f && BrushGet().color[0] == 0.0f;
            else {
                ok = ok && LayoutMenuOpen();
                if (ok) LayoutKeyUI(LayoutKey::Cancel, 0, 0);
            }
        }
        if (!ok) err = "paint3dkeypad: falló " + action;
        return ok;
    }
#if defined(W3D_MULTIBACKEND)
    if (cmd == "texfiltercache") {
        if (w3dEngine::ActiveBackend() != w3dEngine::BackendOpenGL) {
            err = "texfiltercache: requiere OpenGL";
            return false;
        }
        const unsigned char pixels[16] = { 25, 125, 225, 255, 0, 0, 0, 255,
                                          0, 0, 0, 255, 25, 125, 225, 255 };
        const unsigned int id = w3dEngine::UploadRGBA(pixels, 2, 2, true, false);
        if (!id) { err = "texfiltercache: no subió la textura"; return false; }
        w3dEngine::BindTexture(id);
        w3dEngine::TexFilter(true);
        w3dEngine::Invalidate();
        w3dEngine::TexFilter(false);
        GLint nearest = 0, linear = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &nearest);
        w3dEngine::BindTexture(id);
        w3dEngine::TexFilter(true);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &linear);
        w3dEngine::DeleteTexture(id);
        if (nearest != GL_NEAREST || linear != GL_LINEAR) {
            err = "texfiltercache: el filtrado real no coincide tras invalidar el estado";
            return false;
        }
        return true;
    }
#endif
    if (cmd == "uvmix") {
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        Texture* base = UVShownTexture(mesh);
        if (!uv || !base || uv->uvMode != UVModeTexture) { err = "uvmix: falta una textura en Edición de textura"; return false; }
        std::string action;
        ss >> action;
        if (action == "setup") {
            std::vector<unsigned char> pixels(64 * 32 * 4, 255);
            for (size_t i = 0; i < pixels.size(); i += 4) {
                pixels[i] = 16; pixels[i + 1] = 64; pixels[i + 2] = 128;
            }
            Texture* input = TexEditCreate("uv_mix_source", pixels, 64, 32, false);
            Texture* other = TexEditCreate("uv_mix_other", pixels, 64, 32, false);
            if (!input || !other) { err = "uvmix: no se crearon las entradas"; return false; }
            TextureModifier invert(TextureInvertColors);
            if (!TexModsSet(input, TextureModifierStack(1, invert), false)) { err = "uvmix: invertir la entrada"; return false; }
            TextureModifier mix(TextureMix);
            mix.mixSource = input->path; mix.mixX = 0.25f; mix.mixScaleX = 0.5f;
            TextureModifierStack stack(1, mix);
            mix.mixSource = other->path; mix.enabled = false;
            stack.push_back(mix);
            uv->showUV = false;
            if (TexModsSet(base, stack, false)) return true;
            err = "uvmix: no se pudo crear la mezcla"; return false;
        }
        Frame();
        if (action == "pick") {
            int choice = -1;
            ss >> choice;
            Button* b = BarRoleBtn(uv->BarButtons, BRUV_Texture);
            if (!b || !b->visible) { err = "uvmix: no se ve el selector al editar"; return false; }
            ClickIn(b->sx + b->width / 2, b->sy + b->height / 2, 1);
            PopupMenu* menu = LayoutMenuOpen() ? OpenMenu : NULL;
            if (menu) for (size_t i=0; i<menu->items.size(); ++i) {
                if (menu->items[i]->text != T("Mix") || !menu->items[i]->submenu) continue;
                menu->selectIndex=(int)i;
                menu->Enter();
                break;
            }
            if (!menu || !menu->openSubmenu || menu->openSubmenu->items.size()!=3 || choice<0 || choice>=3) {
                err = "uvmix: faltan la base y las dos entradas de mezcla"; return false;
            }
            menu->openSubmenu->selectIndex=choice;
            menu->Enter();
            if (uv->EditMixSlot(mesh) == choice - 1) return true;
            err = "uvmix: no cambió la entrada"; return false;
        }
        if (action == "toggle") {
            Button* b = BarRoleBtn(uv->ToolButtons, TBR_UVMixPreview);
            if (!b || !b->visible) { err = "uvmix: falta el botón Mix"; return false; }
            const bool before = uv->uvMixPreview;
            ClickIn(b->sx + b->width / 2, b->sy + b->height / 2, 1);
            if (uv->uvMixPreview != before) return true;
            err = "uvmix: el botón no cambió la vista"; return false;
        }
        err = "uvmix: acción desconocida"; return false;
    }
    if (cmd == "filebrowsergestures") {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / ("whisk3d-filebrowser-" + std::to_string(SDL_GetTicks()));
        const fs::path folder = root / std::string(180, 'r');
        std::error_code ec;
        if (!fs::create_directories(folder, ec)) { err = "filebrowsergestures: no se pudo crear la carpeta de prueba"; return false; }
        struct RemoveFixture {
            fs::path root;
            ~RemoveFixture() { std::error_code error; fs::remove_all(root, error); }
        } cleanup = { root };
        for (int i = 0; i < 160; ++i)
            w3dFileSystem::WriteTextFile((folder / (std::to_string(i) + ".txt")).string(), "");
        OpenFileBrowser(T("Open"), T("Open"), "", NULL, false, folder.string());
        FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!fb) { err = "filebrowsergestures: falta el explorador"; return false; }
        Frame();
        const int mx = fb->fileX + fb->fileW / 2, my = fb->fileY + fb->fileH / 2;
        const int startSelection = fb->selected;
        const float original = fb->gridZoom;
        SendFinger(SDL_FINGERDOWN, 1, mx - 40, my, mx - 40, my);
        SendFinger(SDL_FINGERDOWN, 2, mx + 40, my, mx + 40, my);
        SendFinger(SDL_FINGERMOTION, 2, mx + 85, my, mx + 40, my);
        SendFinger(SDL_FINGERUP, 2, mx + 85, my, mx + 85, my);
        SendFinger(SDL_FINGERUP, 1, mx - 40, my, mx - 40, my);
        if (fb->gridZoom <= original || fb->selected != startSelection) { err = "pellizcar cambió la selección o no hizo zoom"; return false; }

        float zoom = fb->gridZoom;
        fb->WheelAt(-1, mx, my, true);
        if (fb->gridZoom >= zoom) { err = "Ctrl+rueda no alejó"; return false; }
        zoom = fb->gridZoom;
        fb->KeyZoom(LayoutKey::Up);
        if (fb->gridZoom <= zoom) { err = "0+arriba no acercó"; return false; }

        extern void ControlsTick();
        fb->PosY = 0;
        SendFinger(SDL_FINGERDOWN, 1, mx, my, mx, my);
        for (int i = 1; i <= 3; ++i) {
            SDL_Delay(10);
            SendFinger(SDL_FINGERMOTION, 1, mx, my - i * 24, mx, my - (i - 1) * 24);
        }
        SendFinger(SDL_FINGERUP, 1, mx, my - 72, mx, my - 72);
        const int afterDrag = fb->PosY;
        SDL_Delay(24);
        ControlsTick();
        if (afterDrag >= 0 || fb->PosY >= afterDrag || fb->selected != startSelection) { err = "el explorador no siguió con inercia"; return false; }
        const int stopped = fb->PosY;
        SendFinger(SDL_FINGERDOWN, 1, mx, my, mx, my);
        SendFinger(SDL_FINGERUP, 1, mx, my, mx, my);
        SDL_Delay(24);
        ControlsTick();
        if (fb->PosY != stopped || fb->selected != startSelection) { err = "el toque para frenar seleccionó un archivo"; return false; }

        int tx = fb->btnNewFolder->sx + fb->btnNewFolder->width + gapGS + 4 * GlobalScale;
        int ty = fb->btnNewFolder->sy + fb->btnNewFolder->height / 2;
        if (!fb->TextAt(tx, ty)) { tx = 8 * GlobalScale; ty += fb->btnNewFolder->height + gapGS; }
        SendFinger(SDL_FINGERDOWN, 1, tx, ty, tx, ty);
        SendFinger(SDL_FINGERMOTION, 1, tx - 80, ty, tx, ty);
        SendFinger(SDL_FINGERUP, 1, tx - 80, ty, tx - 80, ty);
        fb->EditTextAt(tx, ty, false);
        if (!g_activeTextField || g_activeTextField->viewFirst <= 0) { err = "no se desplazó la ruta"; return false; }
        fb->KeyInText(false);
        w3dEngine::W3dClipboardSet(root.string());
        SendFinger(SDL_FINGERDOWN, 1, tx, ty, tx, ty);
        SDL_Delay(530);
        ControlsTick();
        SendFinger(SDL_FINGERUP, 1, tx, ty, tx, ty);
        PopupMenu* menu = LayoutMenuOpen() ? OpenMenu : NULL;
        int paste = -1;
        for (size_t i = 0; menu && i < menu->items.size(); ++i)
            if (menu->items[i]->text == T("Paste")) paste = (int)i;
        if (paste < 0) { err = "la pulsación larga en la ruta no mostró Pegar"; return false; }
        menu->selectIndex = paste;
        const int choice = menu->Enter();
        if (choice >= 0) menu->Run(choice);
        if (!g_activeTextField || g_activeTextField->text != root.string() ||
            !fb->KeyInText(true) || fb->currentPath != root.string()) {
            err = "la dirección pegada no se abrió"; return false;
        }
        for (int i = 0; i < 125; ++i) fs::create_directory(root / ("0-" + std::to_string(i)), ec);
        fb->Update();
        Frame();
        Button* create = fb->btnNewFolder;
        fb->Click(create->sx + create->width / 2, create->sy + create->height / 2);
        Frame();
        if (!g_activeTextField || g_activeTextField->text != T("New Folder") ||
            !g_activeTextField->HasSelection() || fb->selected < 0 || fb->PosY >= 0) {
            err = "la carpeta nueva no apareció visible con el nombre seleccionado"; return false;
        }
        const auto finishName = [&](const char* name) {
            if (!g_activeTextField) return false;
            g_activeTextField->SetText(name);
            if (!PopUpActive->KeyInText(true)) return false;
            return PopUpActive == fb && fb->currentPath == root.string() &&
                fb->selected >= 0 && fb->entries[fb->selected].name == name;
        };
        if (!finishName("carpeta nueva") || !fs::is_directory(root / "carpeta nueva")) {
            err = "crear la carpeta no dejó seleccionada la entrada en el directorio actual"; return false;
        }
        w3dFileSystem::WriteTextFile((root / "carpeta nueva" / ".oculto").string(), "contenido");
        const auto pick = [](const char* name) {
            PopupMenu* menu = LayoutMenuOpen() ? OpenMenu : NULL;
            for (size_t i = 0; menu && i < menu->items.size(); ++i) {
                if (menu->items[i]->text != T(name)) continue;
                menu->selectIndex = (int)i;
                const int choice = menu->Enter();
                if (choice < 0) return false;
                menu->Run(choice);
                return true;
            }
            return false;
        };
        const auto contextOnEntry = [&](int entry, bool touch) {
            Frame();
            const int x = fb->fileX + borderGS + (entry % fb->cols) * fb->cellW + fb->cellW / 2;
            const int y = fb->fileY + borderGS + fb->PosY + (entry / fb->cols) * fb->cellH + fb->cellH / 2;
            bool hoverCleared = true;
            if (touch) {
                fb->Motion(x, y);
                const int previous = fb->selected;
                SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
                SendFinger(SDL_FINGERMOTION, 1, x + 1, y, x, y);
                hoverCleared = fb->hover == -1 && fb->selected == previous;
                SDL_Delay(530);
                ControlsTick();
                SendFinger(SDL_FINGERUP, 1, x, y, x, y);
            } else {
                SendButton(0, SDL_BUTTON_RIGHT, true, x, y);
                SendButton(0, SDL_BUTTON_RIGHT, false, x, y);
            }
            return hoverCleared && LayoutMenuOpen();
        };
        const int folderEntry = fb->selected;
        fb->selected = folderEntry > 0 ? folderEntry - 1 : folderEntry + 1;
        if (!contextOnEntry(folderEntry, true) || fb->selected != folderEntry ||
            fb->focusZone != FileBrowser::FZ_FILES || OpenMenu->title != fb->entries[folderEntry].name ||
            fb->currentPath != root.string()) {
            err = "el menú táctil y el resaltado no apuntaron a la misma carpeta"; return false;
        }
        const auto dismissOutside = [&](bool touch) {
            PopupMenu* menu = OpenMenu;
            if (!menu || !menu->open) return false;
            for (int y = fb->fileY + 2 * gapGS; y < fb->fileY + fb->fileH; y += fb->cellH / 2) {
                for (int x = fb->fileX + fb->cellW / 2; x < fb->fileX + fb->fileW; x += fb->cellW) {
                    if (menu->ContainsWithSubmenus(x, y) || !fb->CanContextAt(x, y)) continue;
                    if (touch) {
                        SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
                        SendFinger(SDL_FINGERUP, 1, x, y, x, y);
                    } else {
                        extern Uint32 g_lastFingerTicks;
                        g_lastFingerTicks = 0;
                        SendButton(0, SDL_BUTTON_LEFT, true, x, y);
                        SendButton(0, SDL_BUTTON_LEFT, false, x, y);
                    }
                    return !LayoutMenuOpen() && PopUpActive == fb &&
                        fb->selected == folderEntry && fb->currentPath == root.string();
                }
            }
            return false;
        };
        if (!dismissOutside(true) || !contextOnEntry(folderEntry, false) || !dismissOutside(false) ||
            !contextOnEntry(folderEntry, true)) {
            err = "tocar o pulsar fuera del menú no lo cerró sin activar el elemento de abajo"; return false;
        }
        // La copia conserva también las entradas ocultas.
        if (!pick("Add Bookmark") || fb->bookmarks.back().path != (root / "carpeta nueva").string()) {
            err = "la pulsación larga en la carpeta no permitió marcarla"; return false;
        }
        fb->selected = folderEntry > 0 ? folderEntry - 1 : folderEntry + 1;
        if (!contextOnEntry(folderEntry, false) || fb->selected != folderEntry ||
            !pick("Duplicate") || !fs::is_regular_file(root / "carpeta nueva.001" / ".oculto")) {
            err = "el menú de click derecho no duplicó la carpeta completa"; return false;
        }
        if (!fb->ContextFocus() || !pick("Rename") || !finishName("copia renombrada") ||
            fs::exists(root / "carpeta nueva.001") || !fs::is_directory(root / "copia renombrada")) {
            err = "el menú de teclado no renombró la carpeta"; return false;
        }
        if (!fb->ContextFocus() || !pick("Delete") || !fb->confirming || !fs::is_directory(root / "copia renombrada")) {
            err = "el borrado no mostró la confirmación"; return false;
        }
        fb->Key(LayoutKey::Enter);
        if (fs::exists(root / "copia renombrada")) { err = "el borrado no eliminó la copia"; return false; }
        const auto openBookmarkContext = [&]() {
            Frame();
            int x = fb->panelX + gapGS + GlobalScale;
            for (int y = fb->panelY + gapGS; y < fb->panelY + fb->panelH; ++y) {
                if (!fb->CanContextAt(x, y)) continue;
                SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
                SDL_Delay(530);
                ControlsTick();
                SendFinger(SDL_FINGERUP, 1, x, y, x, y);
                return LayoutMenuOpen();
            }
            return false;
        };
        const w3dFileSystem::Bookmark first = fb->bookmarks.back();
        w3dFileSystem::Bookmark other;
        other.name = "Otra carpeta"; other.path = folder.string(); other.user = true;
        fb->bookmarks.clear();
        fb->bookmarks.push_back(first);
        fb->bookmarks.push_back(other);
        Frame();
        if (!openBookmarkContext() || fb->currentPath != root.string() ||
            fb->focusZone != FileBrowser::FZ_BOOKMARKS || fb->selBm != 0 || !pick("Move Down") ||
            fb->bookmarks.front().path != other.path || fb->bookmarks.back().path != first.path) {
            err = "el menú táctil del marcador no permitió reordenarlo"; return false;
        }
        fb->focusZone = FileBrowser::FZ_BOOKMARKS; fb->selBm = 1;
        if (!fb->ContextFocus() || !pick("Open") || fb->currentPath != first.path) {
            err = "Abrir del marcador no entró a la carpeta"; return false;
        }
        Frame();
        Button* back = fb->btnBack;
        fb->Click(back->sx + back->width / 2, back->sy + back->height / 2);
        if (fb->currentPath != root.string() || fb->selBm != -1) {
            err = "Atrás dejó el marcador anterior activo"; return false;
        }
        fb->focusZone = FileBrowser::FZ_BOOKMARKS; fb->selBm = 0;
        if (!fb->ContextFocus() || !pick("Remove Bookmark") || fb->bookmarks.size() != 1) {
            err = "no se pudo quitar el marcador desde el menú"; return false;
        }
        fb->Close();
        struct FilePick {
            static std::string& Path() { static std::string path; return path; }
            static void Pick(const std::string& path) { Path() = path; }
        };
        w3dFileSystem::WriteTextFile((root / "entrada.txt").string(), "archivo");
        w3dFileSystem::WriteTextFile((root / "entrada.obj").string(), "ignorado");
        OpenFileBrowser(T("Open"), T("Open"), ".txt", FilePick::Pick, false, root.string());
        fb = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!fb || fb->EnterName("entrada.obj") || !fb->EnterName("entrada.txt") ||
            !fb->ContextFocus() || !pick("Select") || FilePick::Path() != (root / "entrada.txt").string()) {
            err = "el menú no devolvió el archivo que coincide con el filtro"; return false;
        }
        return true;
    }
    if (cmd == "uvtouch") {
        std::string action; ss >> action;
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        if (!uv || !mesh || !mesh->uv) { err = "uvtouch: falta el editor UV con malla"; return false; }
        viewPortActive = uv;
        extern Uint32 g_lastFingerTicks;
        extern bool LShiftPressed, LCtrlPressed;
        const auto finger = [](unsigned type, int id, int x, int y, int px, int py) {
            if (id == 1) {
                if (type == SDL_FINGERMOTION) Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x, y, px, py);
                else SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, type == SDL_FINGERDOWN, x, y);
            }
            SendFinger(type, id, x, y, px, py);
        };
        const auto tap = [&](int x, int y) {
            finger(SDL_FINGERDOWN, 1, x, y, x, y);
            finger(SDL_FINGERUP, 1, x, y, x, y);
        };
        const auto two = [&](int x, int y, bool move) {
            const int dx = 23 * GlobalScale;
            finger(SDL_FINGERDOWN, 1, x - dx, y, x - dx, y);
            if (move) finger(SDL_FINGERMOTION, 1, x - dx - 22, y, x - dx, y);
            finger(SDL_FINGERDOWN, 2, x + dx, y, x + dx, y);
            if (move) finger(SDL_FINGERMOTION, 2, x + 2 * dx, y + dx, x + dx, y);
            finger(SDL_FINGERUP, 2, x + dx, y, x + dx, y);
            finger(SDL_FINGERUP, 1, x - dx, y, x - dx, y);
        };
        if (action == "import") {
            Frame();
            Button* button = BarRoleBtn(uv->BarButtons, BRUV_Texture);
            if (!button || !button->visible) { err = "uvtouch: falta el selector de texturas"; return false; }
            extern bool LayoutClickBarUV(UVEditor*, int, int);
            LayoutClickBarUV(uv, button->sx + button->width / 2, button->sy + button->height / 2);
            PopupMenu* menu = OpenMenu;
            int load = -1;
            bool plus = false;
            for (size_t i = 0; menu && i < menu->items.size(); ++i) {
                MenuItem* item = menu->items[i];
                if (item->text == T("New Texture...")) plus = item->icon == IconType::plus;
                if (item->text == T("Load Texture") && item->icon == IconType::folder) load = (int)i;
            }
            if (!plus || load < 0) { err = "uvtouch: faltan el + o la carpeta"; return false; }
            const char* name = "whisk3d_uv_import_test.png";
            const std::string path = std::string("/tmp/") + name;
            unsigned char pixels[4] = { 12, 34, 56, 255 };
            if (!w3dEngine::SavePNG(path.c_str(), pixels, 1, 1, false)) return false;
            menu->selectIndex = load;
            const int id = menu->Enter();
            if (id >= 0) menu->Run(id);
            FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive);
            if (!fb) { err = "uvtouch: Cargar textura no abrió el explorador"; return false; }
            fb->Navigate("/tmp", true);
            if (!fb->EnterName(name)) { err = "uvtouch: no se vio la imagen para importar"; return false; }
            fb->AcceptNow();
            Texture* loaded = UVTexActiveProject();
            TextureEditable* te = loaded ? TexEditGet(loaded) : NULL;
            if (te && te->w == 1 && te->h == 1 && te->rgba[0] == 12) {
                UVSetTexProject("");
                return true;
            }
            err = "uvtouch: Cargar textura no mostró la imagen elegida"; return false;
        }
        if (action == "context") {
            Frame();
            int x, y;
            UVScreenOfUV(uv, 0.35f, 0.35f, x, y);
            const auto selected = mesh->uvSelVert;
            finger(SDL_FINGERDOWN, 1, x, y, x, y);
            SDL_Delay(535);
            extern void ControlsTick();
            ControlsTick();
            finger(SDL_FINGERUP, 1, x, y, x, y);
            const char* expected[] = { "Undo", "Redo", "Move", "Rotate", "Scale", "Slide Vertices", "Cursor" };
            for (const char* label : expected) {
                bool found = false;
                for (size_t i = 0; LayoutMenuOpen() && i < OpenMenu->items.size(); ++i) {
                    const MenuItem* item = OpenMenu->items[i];
                    if (item->text != T(label)) continue;
                    found = strcmp(label, "Rotate") != 0 || item->icon == IconType::rotate;
                    if (strcmp(label, "Cursor") == 0)
                        found = item->submenu && item->submenu->items.size() == 3;
                }
                if (!found) { err = std::string("falta en el menú UV: ") + label; return false; }
            }
            tap(uv->x + 3 * GlobalScale, uv->y + 3 * GlobalScale);
            if (LayoutMenuOpen()) { err = "tocar fuera no cerró el menú UV"; return false; }
            if (mesh->uvSelVert != selected) { err = "la pulsación larga cambió la selección UV"; return false; }
            return true;
        }
        if (action == "transform") {
            uv->showGizmo = false;
            uv->uvSnapEnabled = false;
            uv->panX = uv->panY = uv->canvasRotation = 0;
            uv->zoom = 0.7f;
            uv->SelectAllUV(mesh, true);
            const auto tool = [&](int role, int icon) {
                Frame();
                for (size_t i = 0; i < uv->ToolButtons.size(); ++i) {
                    Button* b = uv->ToolButtons[i];
                    if (!b->visible || (role >= 0 ? b->role != role : b->icon != icon)) continue;
                    tap(b->sx + b->width / 2, b->sy + b->height / 2);
                    return true;
                }
                return false;
            };
            const auto drag = [&](int ax, int ay, int bx, int by) {
                finger(SDL_FINGERDOWN, 1, ax, ay, ax, ay);
                finger(SDL_FINGERMOTION, 1, bx, by, ax, ay);
                finger(SDL_FINGERUP, 1, bx, by, bx, by);
            };
            if (!tool(-1, IconType::rotate) || uv->uvXform != 2) {
                err = "el botón Rotar no inició el transform UV"; return false;
            }
            Frame();
            int px, py;
            UVScreenOfUV(uv, uv->uvXPivotU, uv->uvXPivotV, px, py);
            const int r = 50 * GlobalScale;
            const float pan = uv->panX;
            drag(px + r, py, px, py + r);
            if (fabsf(uv->uvXValAng - 90.0f) > 1.0f || uv->panX != pan || uv->lastMx != px) {
                err = "la rotación táctil no siguió el ángulo del dedo"; return false;
            }
            float angle = uv->uvXValAng;
            const float zoom = uv->zoom;
            two(px, py, true);
            if (uv->zoom != zoom || uv->panX != pan || uv->uvXValAng != angle ||
                !tool(TBR_View, -1) || !uv->uvXformNavigation) {
                err = "el monitor no controló el acceso a la vista"; return false;
            }
            drag(px + r, py, px + 2 * r, py);
            two(px, py, true);
            if (uv->panX == pan || uv->zoom == zoom || uv->uvXValAng != angle ||
                !tool(TBR_View, -1) || uv->uvXformNavigation) {
                err = "navegar con el monitor no preservó el giro"; return false;
            }
            UVScreenOfUV(uv, uv->uvXPivotU, uv->uvXPivotV, px, py);
            finger(SDL_FINGERDOWN, 1, px + r, py, px + r, py);
            const bool noJump = uv->uvXValAng == angle;
            finger(SDL_FINGERMOTION, 1, px, py + r, px + r, py);
            finger(SDL_FINGERUP, 1, px, py + r, px, py + r);
            if (!noJump || fabsf(uv->uvXValAng - 180.0f) > 1.0f) {
                err = "volver a tocar tras navegar hizo saltar la rotación"; return false;
            }
            Frame();
            tap(uv->x + uv->width / 2, uv->y + uv->BarHeight() / 2);
            const char* keys[] = { "4", "5", "OK" };
            for (const char* key : keys) {
                int x, y;
                if (!NumPadKeyCenter(key, x, y)) { err = "faltó el teclado numérico del UV"; return false; }
                tap(x, y);
            }
            if (PopUpActive || uv->uvXform != 2 || fabsf(uv->uvXValAng - 45.0f) > 0.01f || !tool(TBR_Cancel, -1)) {
                err = "el teclado numérico no aplicó 45 grados"; return false;
            }

            uv->panX = uv->panY = uv->canvasRotation = 0;
            uv->zoom = 0.7f;
            if (!tool(-1, IconType::scale) || uv->uvXform != 3 || !tool(TBR_AxisX, -1) || uv->uvXAxis != 1) {
                err = "faltó la escala o el bloqueo X"; return false;
            }
            Frame();
            UVScreenOfUV(uv, uv->uvXPivotU, uv->uvXPivotV, px, py);
            const int index = uv->uvXIdx.front();
            const float startU = mesh->uv[index*2], startV = mesh->uv[index*2+1];
            drag(px + r, py, px + 2 * r, py + r);
            if (fabsf(uv->uvXValFac - 2.0f) > 0.03f || fabsf(mesh->uv[index*2] - startU) < 0.1f ||
                mesh->uv[index*2+1] != startV || !tool(TBR_AxisY, -1) || uv->uvXAxis != 2 ||
                fabsf(mesh->uv[index*2] - startU) > 0.001f || fabsf(mesh->uv[index*2+1] - startV) < 0.1f ||
                !tool(TBR_Cancel, -1)) {
                err = "la escala no respetó los bloqueos X/Y"; return false;
            }
            if (!tool(-1, IconType::move) || uv->uvXform != 1 || !tool(TBR_AxisY, -1) || uv->uvXAxis != 2) {
                err = "faltó Mover o su bloqueo Y"; return false;
            }
            UVScreenOfUV(uv, uv->uvXPivotU, uv->uvXPivotV, px, py);
            drag(px + r, py, px + 2 * r, py + r);
            if (fabsf(uv->uvXValU) > 0.001f || fabsf(uv->uvXValV) < 0.01f || !tool(TBR_Cancel, -1)) {
                err = "el movimiento táctil no quedó limitado a Y"; return false;
            }

            finger(SDL_FINGERDOWN, 1, px, py, px, py);
            SDL_Delay(190);
            finger(SDL_FINGERMOTION, 1, px + r, py, px, py);
            SDL_Delay(15);
            finger(SDL_FINGERMOTION, 1, px + 2 * r, py, px + r, py);
            finger(SDL_FINGERUP, 1, px + 2 * r, py, px + 2 * r, py);
            const float stopped = uv->panX;
            extern bool W3dInertiaActive();
            extern void ControlsTick();
            SDL_Delay(24);
            ControlsTick();
            if (stopped == 0.0f || uv->panX != stopped || W3dInertiaActive()) {
                err = "el lienzo UV siguió con inercia después de soltar"; return false;
            }
            uv->panX = uv->panY = 0;
            uv->showGizmo = true;
            Gizmo2DSetMode(GizmoModeRotate);
            Frame();
            float gx, gy;
            if (!uv->Gizmo2DPivot(gx, gy)) { err = "faltó el pivote del gizmo UV"; return false; }
            px = uv->x + (int)gx; py = uv->y + (int)gy;
            const int handleRadius = 33 * GlobalScale;
            finger(SDL_FINGERDOWN, 1, px + handleRadius, py, px + handleRadius, py);
            SDL_Delay(190);
            finger(SDL_FINGERMOTION, 1, px, py + handleRadius, px + handleRadius, py);
            const bool rotated = Gizmo2DDragging() && uv->uvXform == 2 &&
                fabsf(uv->uvXValAng - 90.0f) < 3.0f && uv->lastMy == py + handleRadius;
            finger(SDL_FINGERUP, 1, px, py + handleRadius, px, py + handleRadius);
            if (!rotated || uv->uvXform) { err = "el anillo UV no giró con el dedo o no soltó el transform"; return false; }
            UndoUndo();
            Gizmo2DSetMode(GizmoModeMove);
            return true;
        }
        if (action == "paint") {
            TextureEditable* te = TexEditGet(uv->EditTexture(mesh));
            if (!te) return false;
            const std::vector<unsigned char> before = te->rgba;
            int x, y; UVScreenOfUV(uv, 0.5f, 0.5f, x, y);
            const float zoom = uv->zoom;
            two(x, y, true);
            if (te->rgba != before || uv->zoom == zoom) {
                err = "uvtouch: el gesto de dos dedos pintó o no cambió la vista"; return false;
            }
            UVScreenOfUV(uv, 0.5f, 0.5f, x, y);
            tap(x, y);
            if (te->rgba != before) return true;
            err = "uvtouch: un toque solo no pintó"; return false;
        }
        const auto vertex = [&](float u, float v) {
            for (int i = 0; i < mesh->vertexSize; ++i)
                if (fabsf(mesh->uv[i*2] - u) < 0.001f && fabsf(mesh->uv[i*2+1] - v) < 0.001f) return i;
            return -1;
        };
        const int a = vertex(0, 1), b = vertex(1, 0), c = vertex(0, 0);
        if (a < 0 || b < 0 || c < 0 || uv->uvMode != UVModeEdit) {
            err = "uvtouch: se espera un plano con UVs en los cuatro extremos"; return false;
        }
        uv->showGizmo = false;
        uv->zoom = 0.7f; uv->panX = uv->panY = uv->canvasRotation = 0;
        Frame();
        const auto screen = [&](int i, int& x, int& y) { UVScreenOfUV(uv, mesh->uv[i*2], mesh->uv[i*2+1], x, y); };
        int ax, ay, bx, by, cx, cy;
        screen(a, ax, ay); screen(b, bx, by); screen(c, cx, cy);
        LShiftPressed = LCtrlPressed = false;
        uv->SelectAllUV(mesh, false);
        if (action == "select") {
            const int gap = 8 * GlobalScale;
            g_lastFingerTicks = 0;
            SendButton(0, SDL_BUTTON_LEFT, true, ax + gap, ay);
            SendButton(0, SDL_BUTTON_LEFT, false, ax + gap, ay);
            const bool mouseMissed = !mesh->uvSelVert[a];
            finger(SDL_FINGERDOWN, 1, ax + gap, ay, ax + gap, ay);
            const bool waited = !mesh->uvSelVert[a];
            finger(SDL_FINGERUP, 1, ax + gap, ay, ax + gap, ay);
            const auto modifier = [&](int role) {
                Frame();
                Button* button = BarRoleBtn(uv->ToolButtons, role);
                if (!button || !button->visible) return false;
                tap(button->sx + button->width / 2, button->sy + button->height / 2);
                return true;
            };
            const bool shift = modifier(TBR_Shift) && LShiftPressed;
            tap(bx, by);
            const bool added = mesh->uvSelVert[a] && mesh->uvSelVert[b];
            const bool ctrl = modifier(TBR_Shift) && !LShiftPressed && modifier(TBR_Ctrl) && LCtrlPressed;
            tap(cx, cy);
            const bool three = mesh->uvSelVert[a] && mesh->uvSelVert[b] && mesh->uvSelVert[c];
            modifier(TBR_Ctrl);
            if (mouseMissed && waited && shift && added && ctrl && three && !LCtrlPressed) return true;
            err = "uvtouch: falló el área táctil o la selección múltiple"; return false;
        }
        mesh->uvSelVert[a] = 1;
        if (action == "frame") {
            const std::vector<unsigned char> selected = mesh->uvSelVert;
            const int x = uv->x + uv->width / 2, y = uv->y + uv->height / 2;
            two(x, y, true);
            const float afterPinch = uv->zoom;
            two(x, y, false);
            const bool firstTap = uv->zoom == afterPinch;
            two(x, y, false);
            if (firstTap && uv->zoom > afterPinch * 2 && selected == mesh->uvSelVert) return true;
            err = "uvtouch: el doble toque no encuadró sin cambiar la selección"; return false;
        }
        if (action == "snap") {
            uv->showGizmo = uv->uvSnapEnabled = true;
            uv->uvSnapTarget = UVEditor::SnapVertex;
            g_lastFingerTicks = SDL_GetTicks();
            Gizmo2DSetMode(GizmoModeMove);
            float gx, gy;
            if (!Gizmo2DHandleInScreen(uv, Gizmo2DAxisY, gx, gy)) { err = "uvtouch: falta manija Y"; return false; }
            const int x = uv->x + (int)(gx + 0.5f), y = uv->y + (int)(gy + 0.5f);
            finger(SDL_FINGERDOWN, 1, x, y, x, y);
            finger(SDL_FINGERMOTION, 1, bx, by, x, y);
            finger(SDL_FINGERUP, 1, bx, by, bx, by);
            if (fabsf(mesh->uv[a*2]) < 0.001f && fabsf(mesh->uv[a*2+1] - mesh->uv[b*2+1]) < 0.001f)
                return true;
            err = "uvtouch: la manija Y no encajó a la altura del vértice"; return false;
        }
        err = "uvtouch: acción desconocida"; return false;
    }
    if (cmd == "uvstencilscale") {
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        Mesh* mesh = ActiveObj && ActiveObj->getType() == ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
        Texture* t = UVShownTexture(mesh);
        if (!uv || !t || uv->uvMode != UVModeTexture) { err = "uvstencilscale: falta el UV en pintura"; return false; }
        const auto drag = [&](int handle, int dx, int dy) {
            Frame();
            float px, py;
            if (!Gizmo2DHandleInScreen(uv, handle, px, py)) return false;
            const int x = uv->x + (int)(px + 0.5f), y = uv->y + (int)(py + 0.5f);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
            SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
            if (dx || dy) {
                Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x + dx, y + dy, x, y);
                SendFinger(SDL_FINGERMOTION, 1, x + dx, y + dy, x, y);
            }
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x + dx, y + dy);
            SendFinger(SDL_FINGERUP, 1, x + dx, y + dy, x + dx, y + dy);
            return true;
        };
        StencilSet(t);
        StencilEditing() = true;
        Gizmo2DSetMode(GizmoModeMove);
        const bool cycled = drag(Gizmo2DCenter, 0, 0) && Gizmo2DMode() == GizmoModeRotate &&
                            drag(Gizmo2DCenter, 0, 0) && Gizmo2DMode() == GizmoModeScale;
        const float before = StencilTransform().height;
        const bool scaleX = drag(Gizmo2DAxisX, 60, 0) && StencilTransform().widthFactor > 1.0f &&
                            StencilTransform().height == before;
        const float width = StencilTransform().height * StencilTransform().widthFactor;
        const bool scaleY = drag(Gizmo2DAxisY, 0, -60) && StencilTransform().height > before &&
                            fabsf(StencilTransform().height * StencilTransform().widthFactor - width) < 0.001f;
        const float h = StencilTransform().height, ratio = StencilTransform().widthFactor;
        const bool center = drag(Gizmo2DCenter, 45, -45) && StencilTransform().height > h &&
                            StencilTransform().widthFactor == ratio;
        StencilSet(NULL);
        if (cycled && scaleX && scaleY && center) return true;
        err = std::string("uvstencilscale: falló ") + (!cycled ? "cambiar de modo por toque" :
              !scaleX ? "escalar en X" : !scaleY ? "escalar en Y" : "escalar desde el centro");
        return false;
    }
    if (cmd == "uvkeypad") {
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        if (!uv || uv->uvMode != UVModeTexture) { err = "uvkeypad: falta Edición de textura"; return false; }
        viewPortActive = uv;
        std::string action; ss >> action;
        if (action == "maximize") { LayoutMaximize(); return LayoutIsMaximized(); }
        if (action == "view") {
            if (ss >> uv->zoom >> uv->panX >> uv->panY >> uv->canvasRotation) return true;
            err = "uvkeypad view: se esperan zoom, paneo X/Y y ángulo"; return false;
        }
        if (action == "guide") {
            float u, v;
            if (!(ss >> u >> v)) { err = "uvkeypad guide: se esperan U y V"; return false; }
            std::string state; ss >> state;
            int x, y; UVScreenOfUV(uv, u, v, x, y);
            uv->Render();
            w3dEngine::Finish();
            unsigned char pixels[5 * 5 * 4];
            w3dEngine::ReadPixelsRGBA(x - 2, W3dScreenHeight - y - 3, 5, 5, pixels);
            bool visible = false;
            for (unsigned i = 0; i < sizeof pixels; i += 4)
                if (pixels[i] > 245 && pixels[i + 1] > 245 && pixels[i + 2] > 245) { visible = true; break; }
            if (visible == (state != "off")) return true;
            err = visible ? "uvkeypad guide: la guía quedó en la posición anterior" :
                            "uvkeypad guide: no se ve la guía en la posición del lienzo";
            return false;
        }
        if (action == "clonecontrols") {
            extern Uint32 g_lastFingerTicks;
            const auto tap = [](int x, int y) {
                SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
                SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
                SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, x, y);
                SendFinger(SDL_FINGERUP, 1, x, y, x, y);
            };
            const auto tool = [&](int role) {
                Frame();
                Button* b = BarRoleBtn(uv->ToolButtons, role);
                if (!b || !b->visible) return false;
                tap(b->sx + b->width / 2, b->sy + b->height / 2);
                return true;
            };
            const auto origin = [](float u, float v) {
                float actualU, actualV;
                return BrushCloneSource(actualU, actualV) &&
                       fabsf(actualU - u) < 0.01f && fabsf(actualV - v) < 0.01f;
            };
            g_lastFingerTicks = SDL_GetTicks();
            if (!tool(PB_CloneOrigin) || !BrushCloneSourceMode()) {
                err = "uvkeypad: el botón de origen no activó Clonar"; return false;
            }
            int x, y, endX, endY;
            UVScreenOfUV(uv, 0.375f, 0.5f, x, y);
            UVScreenOfUV(uv, 0.5f, 0.5f, endX, endY);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x, y);
            SendFinger(SDL_FINGERDOWN, 1, x, y, x, y);
            SDL_Delay(190);
            { extern void ControlsTick(); ControlsTick(); }
            const bool chose = origin(0.375f, 0.5f);
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, endX, endY, x, y);
            SendFinger(SDL_FINGERMOTION, 1, endX, endY, x, y);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, endX, endY);
            SendFinger(SDL_FINGERUP, 1, endX, endY, endX, endY);
            const bool dragged = origin(0.5f, 0.5f);
            UVTextureKeypadMove(-1, 0, false, false, false, endX - x);
            const bool movedByKey = origin(0.375f, 0.5f);
            g_lastFingerTicks = 0;
            SendButton(0, SDL_BUTTON_LEFT, true, endX, endY);
            SendButton(0, SDL_BUTTON_LEFT, false, endX, endY);
            if (!chose || !dragged || !movedByKey || !origin(0.5f, 0.5f)) {
                err = "uvkeypad: el origen no siguió el toque, arrastre, flechas o mouse"; return false;
            }
            g_lastFingerTicks = SDL_GetTicks();
            if (!tool(TBR_View) || !uv->uvTextureNavigation || BrushCloneSourceMode()) {
                err = "uvkeypad: el monitor no activó la navegación"; return false;
            }
            const float pan = uv->panX;
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, endX, endY);
            SendFinger(SDL_FINGERDOWN, 1, endX, endY, endX, endY);
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, endX + 32, endY, endX, endY);
            SendFinger(SDL_FINGERMOTION, 1, endX + 32, endY, endX, endY);
            SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, endX + 32, endY);
            SendFinger(SDL_FINGERUP, 1, endX + 32, endY, endX + 32, endY);
            if (uv->panX == pan) {
                err = "uvkeypad: el dedo no paneó con el monitor activo"; return false;
            }
            if (!tool(TBR_View) || uv->uvTextureNavigation) {
                err = "uvkeypad: el monitor no devolvió el control al pincel"; return false;
            }
            UVScreenOfUV(uv, 0.625f, 0.625f, x, y);
            tap(x, y);
            g_lastFingerTicks = 0;
            return true;
        }
        if (action == "cursor" || action == "preview" || action == "moveuv") {
            float u, v;
            if (!(ss >> u >> v)) { err = "uvkeypad: se esperan U y V"; return false; }
            extern void UVEditorUVToScreen(UVEditor*, float, float, int&, int&);
            int x, y;
            UVEditorUVToScreen(uv, u, v, x, y);
            if (action == "cursor") { uv->lastMx = x; uv->lastMy = y; return true; }
            if (action == "moveuv") { UVTextureKeypadMove(x - uv->lastMx, y - uv->lastMy, false, false, false, 1); return true; }
            int red, green, blue;
            if (!(ss >> red >> green >> blue)) { err = "uvkeypad preview: se espera un color RGB"; return false; }
            uv->Render();
            w3dEngine::Finish();
            unsigned char rgb[4];
            w3dEngine::ReadPixelsRGBA(x, W3dScreenHeight - y - 1, 1, 1, rgb);
            if (abs(rgb[0] - red) > 10 || abs(rgb[1] - green) > 10 || abs(rgb[2] - blue) > 10) {
                char color[48]; snprintf(color, sizeof color, "(%d, %d, %d)", rgb[0], rgb[1], rgb[2]);
                err = std::string("uvkeypad preview: color en pantalla ") + color;
                return false;
            }
            return true;
        }
        bool ok = true;
        if (action == "down") ok = UVTextureKeypadPress(LayoutKey::Enter);
        else if (action == "up") UVTextureKeypadRelease();
        else if (action == "move" || action == "zoom" || action == "pan" || action == "radius") {
            int dx, dy, speed = 1;
            if (!(ss >> dx >> dy)) { err = "uvkeypad: se espera la dirección"; return false; }
            ss >> speed;
            const float zoom = uv->zoom, panX = uv->panX, panY = uv->panY;
            const int x = uv->lastMx, y = uv->lastMy;
            UVTextureKeypadMove(dx, dy, action == "zoom", action == "pan", action == "radius", speed);
            if (action == "move") ok = x != uv->lastMx || y != uv->lastMy;
            if (action == "zoom") ok = uv->zoom != zoom && x == uv->lastMx && y == uv->lastMy;
            if (action == "pan") ok = (uv->panX != panX || uv->panY != panY) && x == uv->lastMx && y == uv->lastMy;
        } else if (action == "dismiss") {
            extern bool LayoutToolbarFocusToggle();
            extern bool LayoutToolbarKey(int);
            ok = BrushBarKey(uv, LayoutKey::Down) && BrushBarFocus() == 0 &&
                 LayoutToolbarKey(LayoutKey::Enter) && NumEditActive() &&
                 UVTextureKeypadDismissControls(true) && BrushBarFocus() == -1 && !NumEditActive();
            ok = ok && BrushBarKey(uv, LayoutKey::Down) && BrushBarKey(uv, LayoutKey::Down) &&
                 BrushBarFocus() == 1 && UVTextureKeypadDismissControls(false) && BrushBarFocus() == -1;
            ok = ok && LayoutToolbarFocusToggle();
            for (size_t i = 0; ok && i < uv->ToolButtons.size() && uv->ToolButtons[uv->toolFocus]->role != PB_Brush; ++i)
                ok = uv->ToolbarFocusMove(+1);
            ok = ok && uv->toolFocus >= 0 && uv->ToolButtons[uv->toolFocus]->role == PB_Brush &&
                 LayoutToolbarKey(LayoutKey::Enter) && LayoutMenuOpen() &&
                 UVTextureKeypadDismissControls(true) && !LayoutMenuOpen() && uv->toolFocus == -1 && UVTextureKeypadActive();
        } else if (action == "palette") {
            extern bool LayoutToolbarFocusToggle();
            extern bool LayoutToolbarKey(int);
            ok = LayoutToolbarFocusToggle();
            for (size_t i = 0; ok && i < uv->ToolButtons.size() && uv->ToolButtons[uv->toolFocus]->role != PB_Source; ++i)
                ok = uv->ToolbarFocusMove(+1);
            ok = ok && uv->ToolButtons[uv->toolFocus]->role == PB_Source && LayoutToolbarKey(LayoutKey::Enter) && LayoutMenuOpen();
            if (ok) OpenMenu->Close();
            LayoutToolbarFocusToggle();
        } else if (action == "closemenu") {
            ok = LayoutMenuOpen();
            if (ok) OpenMenu->Close();
        } else {
            char key;
            if (action != "key" || !(ss >> key)) { err = "uvkeypad: se espera una tecla"; return false; }
            ok = UVTextureKeypadPress(key);
            if (key == '1') ok = ok && BrushCloneHasSource();
            else if (key == '8') ok = ok && PopUpActive;
            else ok = ok && LayoutMenuOpen();
        }
        if (!ok) err = "uvkeypad: falló " + action;
        return ok;
    }
    // 'uvopt <campo> 0|1' | 'uvopt is <campo> 0|1' | 'uvopt mode object|edit|weights' | 'uvopt modeis object|edit':
    // EL EDITOR UV (el primero que se ve): lo que se ve (su menu View: showUV, showArm2D, showCursor2D, showGizmo,
    // syncSelection, repeatTexture) y su selector de MODO (por la accion del menu)
    if (cmd == "uvopt") {
        std::string a; ss >> a;
        Frame();
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        if (!uv) { err = "uvopt: no se ve un editor UV"; return false; }
        struct F { static bool* Of(UVEditor* u, const std::string& n) {
            if (n == "showGizmo") return &u->showGizmo;
            if (n == "showUV") return &u->showUV;
            if (n == "showArm2D") return &u->showArm2D;
            if (n == "showCursor2D") return &u->showCursor2D;
            if (n == "syncSelection") return &u->syncSelection;
            if (n == "repeatTexture") return &u->repeatTexture;
            if (n == "unfilteredTexture") return &u->unfilteredTexture;
            if (n == "snap3D") return &g_snap.enabled;
            if (n == "snapEnabled") return &u->uvSnapEnabled;
            if (n == "snapClosest") return &u->uvSnapClosest;
            if (n == "onlySelected") return &u->uvOnlySel;
            if (n == "showHidden") return &u->uvShowHidden;
            return NULL; } };
        if (a == "accentat") {
            float u, v; int expected;
            if (!(ss >> u >> v >> expected)) { err = "uvopt accentat: U V 0|1"; return false; }
            int x, y; UVScreenOfUV(uv,u,v,x,y);
            uv->Render();
            unsigned char pixels[5*5*4];
            w3dEngine::ReadPixelsRGBA(x-2,W3dScreenHeight-y-3,5,5,pixels);
            // El tema de prueba usa verde. El antialiasing mezcla las líneas de un píxel con el fondo.
            for (size_t i = 0; i < sizeof pixels; i += 4) {
                if (pixels[i+1] < pixels[i]+60 || pixels[i+1] < pixels[i+2]+60) continue;
                if (expected) return true;
                err = "uvopt accentat: elemento sin seleccionar resaltado"; return false;
            }
            if (!expected) return true;
            err = "uvopt accentat: falta el resaltado UV"; return false;
        }
        if (a == "snapTarget" || a == "snapTargetIs") {
            int target = -1; ss >> target;
            if (target < UVEditor::SnapVertex || target > UVEditor::SnapTexelCenters) {
                err = "uvopt: destino de imán inválido"; return false;
            }
            if (a == "snapTarget") uv->uvSnapTarget = (UVEditor::SnapTarget)target;
            else if (uv->uvSnapTarget != target) { err = "uvopt: destino de imán distinto"; return false; }
            return true;
        }
        if (a == "movecheck") {
            int axis; float u, v, expectedU, expectedV;
            if (!(ss >> axis >> u >> v >> expectedU >> expectedV)) {
                err = "uvopt movecheck: eje, movimiento U/V y resultado U/V"; return false;
            }
            Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
            uv->StartXform(m, 1);
            if (!uv->uvXform) { err = "uvopt movecheck: falta una selección UV"; return false; }
            uv->uvXAxis = axis;
            uv->ApplyXform(m, uv->uvXStartU + u, uv->uvXStartV + v);
            const float actualU = uv->uvXValU, actualV = uv->uvXValV;
            uv->CancelXform(m);
            printf("      [uvopt] desplazamiento %.6f %.6f (esperaba %.6f %.6f)\n", actualU, actualV, expectedU, expectedV);
            if (fabsf(actualU - expectedU) > 0.00001f || fabsf(actualV - expectedV) > 0.00001f) {
                err = "uvopt movecheck: el desplazamiento no coincide"; return false;
            }
            return true;
        }
        // 'uvopt press onlysel|showhidden': el boton de la barra de abajo (el cuadrado punteado / el ojo)
        if (a == "press") {
            std::string w; ss >> w;
            uv->ToolbarSync();
            const int role = (w == "onlysel") ? TBR_UVOnlySel : (w == "showhidden") ? TBR_UVShowHidden : -1;
            Button* b = (role < 0) ? NULL : BarRoleBtn(uv->ToolButtons, role);
            if (!b || !b->visible) { err = "uvopt press: el boton '" + w + "' no se ve"; return false; }
            uv->ToolbarActionRole(role); Frame(); return true;
        }
        if (a == "textureis") {
            std::string name; ss >> name;
            Mesh* mesh=ActiveObj && ActiveObj->getType()==ObjectType::mesh ? (Mesh*)ActiveObj : NULL;
            Texture* target=uv->EditTexture(mesh);
            if (target && W3dTextureKey(target)==W3dTextureKey("textures/"+name)) return true;
            err="uvopt: textura activa inesperada"; return false;
        }
        // 'uvopt bar <texture|mode|add|uv|snap|vert|edge|face|select>': pulsa ese botón de la barra superior.
        if (a == "bar") {
            std::string w; ss >> w;
            uv->SyncBar(); uv->UpdateBar();
            const int role = (w == "texture") ? BRUV_Texture : (w == "mode") ? BRUV_Mode : (w == "add") ? BRUV_Add : (w == "uv") ? BRUV_UV : (w == "snap") ? BRUV_Snap : (w == "vert") ? BRUV_SelMode :
                             (w == "edge") ? BRUV_SelEdge : (w == "face") ? BRUV_SelFace : (w == "select") ? BRUV_Select : -1;
            Button* b = (role < 0) ? NULL : BarRoleBtn(uv->BarButtons, role);
            if (!b || !b->visible) { err = "uvopt bar: el boton '" + w + "' no se ve"; return false; }
            extern bool LayoutClickBarUV(UVEditor* uv, int mx, int my);
            if (!LayoutClickBarUV(uv, b->sx + b->width / 2, b->sy + b->height / 2)) {
                err = "uvopt bar: el botón '" + w + "' no respondió"; return false;
            }
            if (role == BRUV_UV && LayoutMenuOpen()) {
                for (const MenuItem* item : OpenMenu->items)
                    if (item->text == T("Snap")) { err = "uvopt bar: el imán sigue en el menú UV"; return false; }
            }
            Frame(); return true;
        }
        // 'uvopt selis vert|edge|face': el modo de seleccion del editor UV
        if (a == "selis") {
            std::string w; ss >> w;
            const int want = (w == "edge") ? SelEdge : (w == "face") ? SelFace : SelVertex;
            printf("      [uvopt] seleccion del UV: %d (esperaba %d)\n", uv->UVMode(), want);
            if (uv->UVMode() != want) { err = "uvopt selis: no coincide"; return false; }
            return true;
        }
        // 'uvopt objarm 0|1': lo elegido en el Modo Objeto del UV (1 = un esqueleto 2D, 0 = la geometria)
        if (a == "objarm") {
            int v = 0; ss >> v;
            printf("      [uvopt] objeto del UV: %s (esperaba %s)\n", uv->uvObjArm ? "esqueleto 2D" : "geometria", v ? "esqueleto 2D" : "geometria");
            if ((uv->uvObjArm ? 1 : 0) != v) { err = "uvopt objarm: no coincide"; return false; }
            return true;
        }
        // 'uvopt bonestoggle': los modos de objeto, edicion y huesos del UV.
        if (a == "bonestoggle") {
            if (!uv->TabToggleBones()) { err = "uvopt bonestoggle: no se pudo cambiar el modo"; return false; }
            Frame(); return true;
        }
        // 'uvopt click <u> <v> [left|right|shiftright]': un click de verdad (los eventos del mouse) en ese punto del mapa
        if (a == "click") {
            float u = 0, v = 0; std::string w; ss >> u >> v >> w;
            extern void UVEditorUVToScreen(UVEditor* uv, float u, float v, int& sx, int& sy);
            int sx = 0, sy = 0; UVEditorUVToScreen(uv, u, v, sx, sy);
            const int b = (w == "right" || w == "shiftright") ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            const bool shiftPrev = LShiftPressed;
            if (w == "shiftright") LShiftPressed = true;
            Moved(0, gMouseButtons, sx, sy, gMouseX, gMouseY); gMouseX = sx; gMouseY = sy;
            gMouseButtons |= SDL_BUTTON(b); SendButton(0, b, true, sx, sy);
            gMouseButtons &= ~SDL_BUTTON(b); SendButton(0, b, false, sx, sy);
            LShiftPressed = shiftPrev;
            Frame(); return true;
        }
        // 'uvopt shown <n>': cuantas caras muestra (y deja tocar) el editor UV
        if (a == "shown") {
            int n = 0; ss >> n;
            Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
            extern int UVFacesShownCount(UVEditor* uv, Mesh* m);
            const int got = UVFacesShownCount(uv, m);
            printf("      [uv] se ven %d cara(s) (esperaba %d)\n", got, n);
            if (got != n) { err = "uvopt shown: no coincide"; return false; }
            return true;
        }
        if (a == "mode") {
            std::string m; ss >> m;
            const int id = (m == "edit") ? UVModeEdit : (m == "weights") ? UVModeWeights : (m == "texture") ? UVModeTexture : UVModeObject;
            extern void LayoutUVModePick(UVEditor* uv, int id);
            LayoutUVModePick(uv, id); Frame(); return true;
        }
        if (a == "uvmodeis") {   // el modo PROPIO del editor UV
            std::string m; ss >> m;
            const int want = (m == "edit") ? UVModeEdit : (m == "weights") ? UVModeWeights : (m == "texture") ? UVModeTexture :
                             (m == "bones") ? UVModeBones : (m == "pose") ? UVModePose : UVModeObject;
            printf("      [uvopt] el modo del editor UV: %d (esperaba %d)\n", uv->uvMode, want);
            if (uv->uvMode != want) { err = "uvopt uvmodeis: el editor UV no esta en ese modo"; return false; }
            return true;
        }
        if (a == "modeis") {
            std::string m; ss >> m;
            const int want = (m == "edit") ? EditMode : ObjectMode;
            printf("      [uvopt] el modo de la Vista 3D: %d (esperaba %d)\n", InteractionMode, want);
            if (InteractionMode != want) { err = "uvopt modeis: la malla no esta en ese modo"; return false; }
            return true;
        }
        if (a == "is") {
            std::string n; int v = 0; ss >> n >> v;
            bool* p = F::Of(uv, n);
            if (!p) { err = "uvopt: no existe '" + n + "'"; return false; }
            printf("      [uvopt] %s = %d (esperaba %d)\n", n.c_str(), *p ? 1 : 0, v);
            if ((*p ? 1 : 0) != (v ? 1 : 0)) { err = "uvopt is: " + n + " no tiene ese valor"; return false; }
            return true;
        }
        int v = 0; ss >> v;
        bool* p = F::Of(uv, a);
        if (!p) { err = "uvopt: no existe '" + a + "'"; return false; }
        *p = (v != 0); Frame(); return true;
    }
    // 'uvui bar <mode|uvmap|mipmap|texture> 0|1' | 'uvui tool <uvmapsel|group> 0|1': ASSERT de si ese boton del editor UV
    // se ve (la barra de arriba / la de herramientas de abajo)
    if (cmd == "uvui") {
        std::string where, what; int v = 0; ss >> where >> what >> v;
        Frame();
        UVEditor* uv = (UVEditor*)TypeLeaf(rootViewport, 4);
        if (!uv) { err = "uvui: no se ve un editor UV"; return false; }
        uv->SyncBar(); uv->ToolbarSync();
        int role = -1;
        if (where == "bar") role = (what == "mode") ? BRUV_Mode : (what == "uvmap") ? BRUV_UVMap : (what == "snap") ? BRUV_Snap : (what == "mipmap") ? BRUV_Mipmap : (what == "texture") ? BRUV_Texture : (what == "edit") ? BRUV_Edit : (what == "add") ? BRUV_Add : -1;
        else role = (what == "brush") ? PB_Brush : (what == "group") ? TBR_Group :
                    (what == "onlysel") ? TBR_UVOnlySel : (what == "showhidden") ? TBR_UVShowHidden : -1;
        Button* b = (role < 0) ? NULL : BarRoleBtn(where == "bar" ? uv->BarButtons : uv->ToolButtons, role);
        if (!b) { err = "uvui: no existe ese boton"; return false; }
        printf("      [uvui] %s %s: %s (esperaba %s)\n", where.c_str(), what.c_str(), b->visible ? "se ve" : "oculto", v ? "se ve" : "oculto");
        if (b->visible != (v != 0)) { err = "uvui: " + what + (b->visible ? " se ve" : " no se ve"); return false; }
        if (role == BRUV_Snap && b->visible && (b->icon != (int)IconType::snap || (b->tint != NULL) != uv->uvSnapEnabled)) {
            err = "uvui: el icono del imán o su resaltado no coincide"; return false;
        }
        if (role == PB_Brush && b->visible && (!b->square || !b->text.empty() || PaintPreviewsLoaded() == 0)) {
            err = "uvui: el boton de pincel debe ser cuadrado y mostrar solo la miniatura"; return false;
        }
        return true;
    }
    // 'loopcutmodal <arista> | loopcutmodal cancel': el LOOP CUT modal desde la arista activa (sin clickear: queda en
    // curso) y cancelarlo
    if (cmd == "loopcutmodal") {
        std::string a; ss >> a;
        extern void LayoutLoopCutFromActive(); extern void LoopCutCancel(); extern bool LoopCutActive();
        if (a == "cancel") { LoopCutCancel(); Frame(); return true; }
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || InteractionMode != EditMode) { err = "loopcutmodal: hace falta una malla en Edit Mode"; return false; }
        m->EnsureEdit(); EditMesh* e = m->edit;
        const int eg = atoi(a.c_str());
        if (!e || eg < 0 || eg >= e->NumEdges()) { err = "loopcutmodal: arista fuera de rango"; return false; }
        EditSelectMode = SelEdge; e->edgeSel.assign((size_t)e->NumEdges(), 0); e->edgeSel[(size_t)eg] = 1; e->activeIdx = eg; e->Recolor();
        LayoutLoopCutFromActive();
        if (!LoopCutActive()) { err = "loopcutmodal: no arranco"; return false; }
        Frame(); return true;
    }
    // 'slideuv': DESLIZAR VERTICES con su panel "Vertex Slide" y CORRECT UVs, de punta a punta, en un cubo nuevo: un vertice
    // de la tapa hacia su vecino; las esquinas de las caras que tienen esa arista llevan su UV hacia la del vecino en la
    // misma fraccion; el panel rehace con otro factor; sin Correct UVs el UV queda como estaba; Ctrl+Z vuelve todo
    if (cmd == "slideuv") {
        bool ok = true; std::string e2;
        extern Viewport3D* Viewport3DActive;
        Frame();
        if (!Viewport3DActive) { err = "slideuv: no hay vista 3D"; return false; }
        viewPortActive = Viewport3DActive;
        Viewport3D* vp = Viewport3DActive; vp->BindView();
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "slideuv: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
        if (!W3dRunCommand("mode edit", e2)) { err = "slideuv: " + e2; return false; }
        W3dRunCommand("selmode vert", e2);
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e || !m->uv) { err = "slideuv: sin edit o sin uv"; return false; }
        struct SL { static int Near(EditMesh* ed, float x, float y, float z) { int best = -1; float md = 1e30f;
            for (int k = 0; k < ed->NumVerts(); k++) { float dx = ed->pos[(size_t)k*3]-x, dy = ed->pos[(size_t)k*3+1]-y, dz = ed->pos[(size_t)k*3+2]-z;
                float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } } return best; } };
        const int a = SL::Near(e, -1, 1, -1), b = SL::Near(e, 1, 1, -1);
        const Vector3 la(e->pos[(size_t)a*3], e->pos[(size_t)a*3+1], e->pos[(size_t)a*3+2]);
        const Vector3 lb(e->pos[(size_t)b*3], e->pos[(size_t)b*3+1], e->pos[(size_t)b*3+2]);
        const std::vector<GLfloat> uv0(m->uv, m->uv + m->vertexSize * 2);
        // los pares (esquina del vertice, esquina del vecino) en las caras que tienen la arista a-b
        const bool hasRep = ((int)m->posRep.size() == m->vertexSize);
        const int repA = hasRep ? m->posRep[(size_t)e->editVerts[(size_t)a]] : e->editVerts[(size_t)a];
        const int repB = hasRep ? m->posRep[(size_t)e->editVerts[(size_t)b]] : e->editVerts[(size_t)b];
        std::vector<std::pair<int,int> > pairs;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& id = m->faces3d[f].idx; const int n = (int)id.size();
            for (int j = 0; j < n; j++) {
                const int r = id[(size_t)j]; if ((hasRep ? m->posRep[(size_t)r] : r) != repA) continue;
                for (int sd = -1; sd <= 1; sd += 2) { const int rn = id[(size_t)((j + sd + n) % n)];
                    if ((hasRep ? m->posRep[(size_t)rn] : rn) == repB) pairs.push_back(std::make_pair(r, rn)); }
            }
        }
        if (pairs.empty()) { err = "slideuv: el cubo no tiene caras con esa arista"; return false; }
        VertexSlideOptions& op = VertexSlideCurrentOptions();
        op.even = false; op.flipped = false; op.clamp = true; op.correctUV = true;
        e->SelectAll(false); e->ToggleVert(a, true);
        Matrix4 Wm; m->GetWorldMatrix(Wm);
        float ax, ay, bx, by;
        if (!vp->ProjectPoint(Wm * la, ax, ay) || !vp->ProjectPoint(Wm * lb, bx, by)) { err = "slideuv: no proyectan"; return false; }
        LayoutSlideVerticesEdit();
        EditSlideMouse((int)((bx - ax) * 0.5f), (int)((by - ay) * 0.5f));
        EditXformConfirm();
        struct CK { static float T(EditMesh* ed, int k, const Vector3& p0, const Vector3& p1) {
            const Vector3 p(ed->pos[(size_t)k*3], ed->pos[(size_t)k*3+1], ed->pos[(size_t)k*3+2]);
            const Vector3 d = p1 - p0; const float L2 = d.Dot(d); return L2 > 1e-9f ? (p - p0).Dot(d) / L2 : 0.0f; }
            static float UVErr(const Mesh* mm, const std::vector<GLfloat>& u0, const std::vector<std::pair<int,int> >& pr, float t) {
            float worst = 0.0f;
            for (size_t q = 0; q < pr.size(); q++) { const int r = pr[q].first, rn = pr[q].second;
                const float eu = u0[(size_t)r*2] + t * (u0[(size_t)rn*2] - u0[(size_t)r*2]), ev = u0[(size_t)r*2+1] + t * (u0[(size_t)rn*2+1] - u0[(size_t)r*2+1]);
                const float d = fabsf(mm->uv[r*2] - eu) + fabsf(mm->uv[r*2+1] - ev); if (d > worst) worst = d; }
            return worst; } };
        e = m->edit;
        const bool panel = RedoMeshPanelActive();
        float t = CK::T(e, a, la, lb);
        float du = CK::UVErr(m, uv0, pairs, t);
        printf("      [slideuv] deslizo t=%.3f, panel=%s, %d esquinas, error UV %.5f (Correct UVs)\n", t, panel ? "si" : "no", (int)pairs.size(), du);
        if (!panel) { e2 = "no aparecio el panel Vertex Slide"; ok = false; }
        if (t < 0.2f || t > 0.8f) { e2 = "el vertice no deslizo hasta la mitad"; ok = false; }
        if (du > 1e-3f) { e2 = "el UV no acompanio al vertice"; ok = false; }
        // el PANEL: otro factor
        op.factor = 0.25f; VertexSlideRedoApply(); e = m->edit;
        t = CK::T(e, a, la, lb); du = CK::UVErr(m, uv0, pairs, 0.25f);
        printf("      [slideuv] panel factor 0.25 -> t=%.3f, error UV %.5f\n", t, du);
        if (fabsf(t - 0.25f) > 1e-3f || du > 1e-3f) { e2 = "el panel no rehizo con el factor nuevo"; ok = false; }
        // sin Correct UVs: el UV como estaba
        op.correctUV = false; VertexSlideRedoApply(); e = m->edit;
        du = CK::UVErr(m, uv0, pairs, 0.0f);
        printf("      [slideuv] sin Correct UVs -> el UV como estaba: error %.5f\n", du);
        if (du > 1e-6f) { e2 = "sin Correct UVs el UV cambio"; ok = false; }
        op.correctUV = true; VertexSlideRedoApply();
        // CTRL+Z: la posicion y el UV vuelven
        { extern void UndoUndo(); UndoUndo(); }
        m->EnsureEdit(); e = m->edit;
        const Vector3 pz(e->pos[(size_t)a*3], e->pos[(size_t)a*3+1], e->pos[(size_t)a*3+2]);
        du = CK::UVErr(m, uv0, pairs, 0.0f);
        printf("      [slideuv] Ctrl+Z -> el vertice a %.4f de donde estaba, error UV %.5f\n", (pz - la).Length(), du);
        if ((pz - la).Length() > 1e-4f || du > 1e-5f) { e2 = "Ctrl+Z no devolvio la posicion y el UV"; ok = false; }
        { std::string e3; W3dRunCommand("mode object", e3); }
        if (!ok) { err = "slideuv: " + e2; return false; }
        return true;
    }
    // 'tabs <sub>': EL MODO PESTANIAS (ViewportTabs.h), por las mismas puertas que la interfaz. <tipo> = el tipo de un
    // viewport (1 = 3D, 3 = Propiedades, 5 = timeline...): el primero de ese tipo que se VE
    //    tabs toggle <tipo>                 el tilde "Modo pestanias" de su menu de la esquina
    //    tabs add <tipo> <id>               el "+" de su grupo: una pestania nueva (id = el del menu: 0 3D, 2 Props, 3 UV...)
    //    tabs click <tipo> <i> [close]      un click en la pestania i de la tira (o en su cruz), por LayoutClickUI
    //    tabs plus <tipo>                   un click en el "+" (abre el menu de los tipos)
    //    tabs count <tipo> <n> [activa]     ASSERT: su grupo tiene n pestanias (y esa activa)
    if (cmd == "tabs") {
        std::string sub; int kind = 0; ss >> sub >> kind;
        Frame();
        ViewportBase* v = TypeLeaf(rootViewport, kind);
        if (!v) { err = "tabs: no se ve un viewport de ese tipo"; return false; }
        ViewportTabs* t = LayoutTabsOf(v);
        if (sub == "toggle") { LayoutTabsToggle(v); Frame(); return true; }
        if (sub == "split") {
            std::string axis, choice; ss >> axis >> choice;
            const bool columns = axis == "columns";
            struct Tree {
                static ViewportBase* A(ViewportBase* n) {
                    return n->ContainerKind() == 1 ? ((ViewportRow*)n)->childA : ((ViewportColumn*)n)->childA;
                }
                static ViewportBase* B(ViewportBase* n) {
                    return n->ContainerKind() == 1 ? ((ViewportRow*)n)->childB : ((ViewportColumn*)n)->childB;
                }
                static ViewportBase* Parent(ViewportBase* n, ViewportBase* target) {
                    if (!n || n->isLeaf()) return NULL;
                    ViewportBase* a = A(n), *b = B(n);
                    if (a == target || b == target) return n;
                    ViewportBase* parent = Parent(a, target);
                    return parent ? parent : Parent(b, target);
                }
            };
            for (ViewportBase* node = v; node && !t; node = Tree::Parent(rootViewport, node)) t = LayoutTabsOf(node);
            const int active = t ? t->active : -1, count = t ? t->Count() : 0;
            ViewportBase* content = t ? t->childB : NULL;
            ViewportBase* previousParent = Tree::Parent(rootViewport, v);
            viewPortActive = v;
            extern void LayoutOpenMenuType(ViewportBase*);
            LayoutOpenMenuType(v);
            PopupMenu* menu = OpenMenu;
            size_t item = 0;
            const int splitId = columns ? 21 : 22;
            while (item < menu->items.size() && menu->items[item]->id != splitId) ++item;
            if (item == menu->items.size()) { err = "tabs split: falta la acción de dividir"; return false; }
            menu->selectIndex = (int)item;
            LayoutKeyUI(LayoutKey::Enter, 0, 0);
            if (t) {
                PopupMenu* prompt = menu->openSubmenu;
                if (!prompt || !prompt->open || prompt->items.size() != 2) {
                    err = "tabs split: falta la elección de dónde dividir"; return false;
                }
                if (choice == "cancel") {
                    LayoutKeyUI(LayoutKey::Cancel, 0, 0);
                    if (!menu->open && Tree::Parent(rootViewport, v) == previousParent && t->childB == content) return true;
                    err = "tabs split: Cancelar modificó el layout"; return false;
                }
                if (choice == "outside") LayoutKeyUI(LayoutKey::Down, 0, 0);
                LayoutKeyUI(LayoutKey::Enter, 0, 0);
                if (t->Count() != count || t->active != active || (choice == "outside" && t->childB != content)) {
                    err = "tabs split: cambió el grupo de pestañas"; return false;
                }
            } else if (choice != "direct") { err = "tabs split: se esperaba un grupo"; return false; }
            ViewportBase* split = choice == "outside" ? (ViewportBase*)t : v;
            ViewportBase* parent = Tree::Parent(rootViewport, split);
            if (parent && parent->ContainerKind() == (columns ? 1 : 2) && Tree::A(parent) == split &&
                Tree::B(parent)->ViewportKind() == kind && viewPortActive == v) return true;
            err = "tabs split: la división no quedó en el lugar pedido"; return false;
        }
        if (!t) { err = "tabs: ese viewport no esta en un grupo de pestanias"; return false; }
        if (sub == "menuwrap") {
            viewPortActive = v;
            extern void LayoutOpenMenuType(ViewportBase*);
            LayoutOpenMenuType(v);
            PopupMenu* menu = OpenMenu;
            if (!menu || !menu->open || menu->items.empty()) {
                err = "tabs menuwrap: no se abrio el menu de viewport"; return false;
            }
            menu->selectIndex = 0;
            LayoutKeyUI(LayoutKey::Up, 0, 0);
            if (!menu->open || menu->selectIndex != (int)menu->items.size() - 1) {
                err = "tabs menuwrap: Arriba no llevo a la ultima opcion"; return false;
            }
            LayoutKeyUI(LayoutKey::Down, 0, 0);
            if (!menu->open || menu->selectIndex != 0) {
                err = "tabs menuwrap: Abajo no llevo a la primera opcion"; return false;
            }
            LayoutKeyUI(LayoutKey::Cancel, 0, 0);
            if (menu->open || viewPortActive != t->Strip()) {
                err = "tabs menuwrap: Cancelar no devolvio el foco a la tira"; return false;
            }
            Frame(); return true;
        }
        if (sub == "maximize") {
            if (LayoutIsMaximized()) { err = "tabs maximize: el layout ya esta maximizado"; return false; }
            ViewportBase* const full = rootViewport;
            const int x = full->width / 4, y = full->height / 4;
            ViewportBase* const previousTarget = FindViewportUnderMouse(full, x, y);
            if (!previousTarget || previousTarget == v) {
                err = "tabs maximize: el punto de prueba debe estar en otro viewport"; return false;
            }
            static ViewportBase* cachedRoot;
            cachedRoot = full;
            void (*previousHook)() = LayoutChangedTree;
            LayoutChangedTree = []() { cachedRoot = rootViewport; };
            viewPortActive = t->Strip();
            LayoutMaximize();
            const bool maximized = cachedRoot == v && viewPortActive == v &&
                                   FindViewportUnderMouse(cachedRoot, x, y) == v;
            if (LayoutIsMaximized()) LayoutMaximize();
            const bool restored = cachedRoot == full && viewPortActive == v &&
                                  FindViewportUnderMouse(cachedRoot, x, y) == previousTarget;
            LayoutChangedTree = previousHook;
            cachedRoot = NULL;
            if (!maximized || !restored) {
                err = "tabs maximize: el puntero no siguio el layout visible"; return false;
            }
            Frame(); return true;
        }
        if (sub == "keypad") {
            int expected = 0; std::string action; ss >> expected >> action;
            if (expected < 0 || expected >= t->Count()) {
                err = "tabs keypad: indice de pestania invalido"; return false;
            }
            viewPortActive = v;
            LayoutToggleBarActiveViewport();
            if (LayoutMenuOpen() || viewPortActive != t->Strip() || t->Strip()->barFocusIndex != t->active) {
                err = "tabs keypad: el softkey izquierdo no enfoco la pestania activa"; return false;
            }
            if (action == "menu") {
                if (!LayoutKeyUI(LayoutKey::Down, 0, 0) || !LayoutMenuOpen() || viewPortActive != v) {
                    err = "tabs keypad: Abajo no abrio el menu del viewport"; return false;
                }
                LayoutKeyUI(LayoutKey::Cancel, 0, 0);
                if (LayoutMenuOpen() || viewPortActive != t->Strip() || t->active != expected) {
                    err = "tabs keypad: Cancelar no volvio a la pestania activa"; return false;
                }
                Frame(); return true;
            }
            for (int i = t->active; i != expected; i += i < expected ? 1 : -1)
                LayoutKeyUI(i < expected ? LayoutKey::Right : LayoutKey::Left, 0, 0);
            if (action == "close") {
                const int before = t->Count();
                if (!LayoutKeyUI(LayoutKey::Backspace, 0, 0) || t->Count() != before - 1 || viewPortActive != t->Strip()) {
                    err = "tabs keypad: C no cerro la pestania enfocada"; return false;
                }
                Frame(); return true;
            }
            if (!LayoutKeyUI(LayoutKey::Enter, 0, 0) || t->active != expected || viewPortActive != t->Strip()) {
                err = "tabs keypad: OK no activo la pestania elegida"; return false;
            }
            if (action == "activate_close") {
                const int before = t->Count();
                if (!LayoutKeyUI(LayoutKey::Backspace, 0, 0) || t->Count() != before - 1) {
                    err = "tabs keypad: C no cerro la pestania despues de OK"; return false;
                }
            }
            Frame(); return true;
        }
        if (sub == "add") {
            int id = 0; ss >> id;
            extern bool LayoutTabsAddKind(ViewportTabs* t, int id);
            if (!LayoutTabsAddKind(t, id)) { err = "tabs add: no se pudo"; return false; }
            Frame(); return true;
        }
        if (sub == "click" || sub == "plus") {
            ViewportTabStrip* s = t->Strip();
            s->Layout();
            int mx = 0, my = s->y + s->height / 2;
            bool closeWithKey = false;
            if (sub == "plus") mx = s->plus->sx + s->plus->width / 2;
            else {
                int i = 0; std::string w; ss >> i >> w;
                if (i < 0 || i >= (int)s->tabs.size()) { err = "tabs click: no hay esa pestania"; return false; }
                const Tab* tb = s->tabs[(size_t)i];
                mx = (w == "rightedge") ? tb->sx + tb->width - gapGS : tb->sx + gapGS * 2;
                closeWithKey = w == "backspace";
            }
            extern bool LayoutClickUI(int mx, int my);
            leftMouseDown = true; ViewPortClickDown = true;
            LayoutClickUI(mx, my);
            LayoutReleaseViewport(mx, my);
            ViewPortClickDown = false;
            if (sub == "click" && !t->ContentFocused()) {
                err = "tabs click: el contenido de la pestania no quedo activo"; return false;
            }
            if (closeWithKey) {
                const int before = t->Count();
                if (!LayoutKeyUI(LayoutKey::Backspace, mx, my) || t->Count() != before - 1) {
                    err = "tabs click: C no cerro la pestania seleccionada con el cursor"; return false;
                }
            }
            Frame(); return true;
        }
        // 'tabs drag <kind> <de> <a>': agarrar la pestania <de> (un click de verdad), moverla con el boton apretado hasta
        // el lugar de <a> y soltar (como el mouse: el movimiento va a la tira mientras el contenido conserva el foco)
        if (sub == "drag") {
            int from = 0, to = 0; ss >> from >> to;
            ViewportTabStrip* s = t->Strip();
            s->Layout();
            if (from < 0 || from >= (int)s->tabs.size() || to < 0 || to >= (int)s->tabs.size()) { err = "tabs drag: no hay esa pestania"; return false; }
            const int my = s->y + s->height / 2;
            int mx = s->tabs[(size_t)from]->sx + gapGS * 2;
            const Tab* dst = s->tabs[(size_t)to];
            const int goal = (to > from) ? dst->sx + dst->width - gapGS * 2 : dst->sx + gapGS;
            extern bool LayoutClickUI(int mx, int my);
            leftMouseDown = true; ViewPortClickDown = true;
            LayoutClickUI(mx, my);
            if (s->dragIndex != from || !t->ContentFocused()) {
                LayoutReleaseViewport(mx, my);
                err = "tabs drag: no se agarro la pestania o su contenido perdio el foco"; return false;
            }
            extern bool LayoutMotionUI(int mx, int my);
            const int step = (goal > mx) ? 4 * GlobalScale : -4 * GlobalScale;
            for (int k = 0; k < 400 && ((step > 0) ? mx < goal : mx > goal); k++) {
                mx += step; if ((step > 0) ? mx > goal : mx < goal) mx = goal;
                LayoutMotionUI(mx, my);
            }
            LayoutReleaseViewport(mx, my);
            Frame(); return true;
        }
        if (sub == "count") {
            int n = 0, act = -1; ss >> n; if (!(ss >> act)) act = -1;
            printf("      [pestanias] %d pestania(s), activa la %d\n", t->Count(), t->active);
            if (t->Count() != n || (act >= 0 && t->active != act)) { err = "tabs count: no coincide"; return false; }
            return true;
        }
        err = "tabs: subcomando desconocido"; return false;
    }
    // 'fingerstencil <free|0..N> <dx> <dy> [pasos]': EL DEDO mueve el STENCIL de la pintura (con el tilde de mover): 'free'
    // arrastra desde su centro, un numero agarra esa manija del gizmo 2D. El stencil tiene que cambiar y la camara NO
    // moverse (el dedo no orbita mientras arrastra el stencil)
    if (cmd == "fingerstencil") {
        std::string what; int dx = 0, dy = 0, steps = 10; ss >> what >> dx >> dy >> steps;
        Viewport3D* vp = (Viewport3D*)TypeLeaf(rootViewport, 1);
        if (!vp) { err = "fingerstencil: sin Vista 3D"; return false; }
        Frame();
        float lx = 0, ly = 0;
        if (what == "free") { float xy[8]; StencilCorners(vp, xy, lx, ly); }
        else if (!Gizmo2DHandleInScreen(vp, atoi(what.c_str()), lx, ly)) { err = "fingerstencil: esa manija del gizmo no se ve"; return false; }
        const int x0 = vp->x + (int)(lx + 0.5f), y0 = vp->y + (int)(ly + 0.5f);
        const Vector3 cam0 = vp->viewPos;
        const StencilXform t0 = StencilTransform();
        Moved(SDL_TOUCH_MOUSEID, 0, x0, y0, x0, y0); SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, true, x0, y0); SendFinger(SDL_FINGERDOWN, 1, x0, y0, x0, y0);
        SDL_Delay(250);
        int px = x0, py = y0; bool cameraStill = true;
        if (steps < 1) steps = 1;
        for (int k = 1; k <= steps; k++) {
            const int x = x0 + dx * k / steps, y = y0 + dy * k / steps;
            Moved(SDL_TOUCH_MOUSEID, SDL_BUTTON_LMASK, x, y, px, py); SendFinger(SDL_FINGERMOTION, 1, x, y, px, py);
            px = x; py = y;
            const Vector3 d = vp->viewPos - cam0;
            if (fabsf(d.x) + fabsf(d.y) + fabsf(d.z) > 1e-4f) cameraStill = false;
            SDL_Delay(15);
        }
        SendButton(SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, false, px, py); SendFinger(SDL_FINGERUP, 1, px, py, px, py);
        Frame();
        const StencilXform t1 = StencilTransform();
        const bool change = fabsf(t1.cx - t0.cx) + fabsf(t1.cy - t0.cy) + fabsf(t1.height - t0.height) + fabsf(t1.rot - t0.rot) > 1e-4f;
        printf("      [dedostencil] %s: (%.3f,%.3f h %.3f giro %.3f) -> (%.3f,%.3f h %.3f giro %.3f); la camara %s\n", what.c_str(),
               t0.cx, t0.cy, t0.height, t0.rot, t1.cx, t1.cy, t1.height, t1.rot, cameraStill ? "quieta" : "SE MOVIO");
        if (!cameraStill) { err = "fingerstencil: la camara orbito mientras el dedo movia el stencil"; return false; }
        if (!change) { err = "fingerstencil: el stencil no cambio"; return false; }
        return true;
    }
    handled = false;
    return false;
}
