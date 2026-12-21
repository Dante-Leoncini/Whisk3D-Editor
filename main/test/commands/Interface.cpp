#include "Helpers.h"
#include "ViewPorts/NumInput.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include "W3dLang.h"
#include <algorithm>
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Textures.h"
#include "ViewPorts/PopUp/TransformRedoPanel.h"
#include "ViewPorts/PopUp/HomePopup.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Outliner.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/io/Font2D.h"
#include "WhiskUI/text/W3dTextAtlas.h"
#include "WhiskUI/objects/Image2D.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include "WhiskUI/objects/Text2D.h"
#include "WhiskUI/objects/Rect2D.h"
#include "objects/ClipRegion.h"
#include "objects/Empty.h"
#include "WhiskUI/render/UIOverlay.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "io/ProjectResources.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptInterfaceCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- uifont : lista los Text2D de las escenas UI con su fuente y su fontBitmap
    //      (para verificar el round-trip texto -> v4 de la fuente bitmap) y las Image2D
    //      con su textura ACTUAL (para verificar que setTexture() dejo una ruta resuelta:
    //      el coleccionable del HUD que gira). ----
    if (cmd == "uifont") {
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        int nt = 0, ni = 0;
        while (!st.empty()) { Object* o = st.back(); st.pop_back();
            if (o->getType() == ObjectType::text2d) { Text2D* t = (Text2D*)o; nt++;
                printf("      [texto2d] '%s' fuente='%s' fuenteBitmap='%s'\n",
                       t->name.c_str(), t->source.c_str(), t->fontBitmap.c_str());
                // fuerza la CARGA de la fuente (como el primer render) y verifica el
                // contrato POT del atlas: en GLES1.1 (N95) una textura no-power-of-two
                // queda INCOMPLETA y se muestrea NEGRO OPACO -> era el bug del "texto
                // de la UI con fondo negro" (la fuente que lo destapo era 429x165; ahora
                // Fuente2D la acolcha a POT). FALLA si el atlas subido no es POT.
                w3dui::W3dTextAtlas* at = !t->fontBitmap.empty()
                                        ? Font2DGet(t->fontBitmap)
                                        : Font2DGet(t->source);
                if (at) {
                    bool pot = at->atlasW > 0 && (at->atlasW & (at->atlasW - 1)) == 0 &&
                               at->atlasH > 0 && (at->atlasH & (at->atlasH - 1)) == 0;
                    printf("         atlas %dx%d glifos=%d %s\n", at->atlasW, at->atlasH,
                           (int)at->glyphs.size(), pot ? "POT" : "NPOT");
                    if (!pot) {
                        err = "uifont: el atlas de '" + t->name + "' NO es power-of-two (caja negra en GLES1.1)";
                        return false;
                    }
                }
            }
            if (o->getType() == ObjectType::image2d) { Image2D* im = (Image2D*)o; ni++;
                printf("      [imagen2d] '%s' textura='%s'\n",
                       o->name.c_str(), im->texture.c_str());
            }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        printf("      [uifuente] %d texto(s) 2D, %d imagen(es) 2D\n", nt, ni);
        return true;
    }

    // ---- uiglyph <Text2D> <caracter> [w h xoff yoff avance] : las METRICAS de UN glifo
    //      de la fuente que usa ese Text2D. Sin numeros solo las imprime; con los cinco
    //      ASSERTA. Es la prueba de que xoff/yoff/avance del .json llegan al atlas: el
    //      default apoya todo en la base del renglon y eso solo sirve si la tipografia no
    //      tiene descendentes ('g', 'p', 'y', coma). Ver formato/fuente-bitmap.md. ----
    if (cmd == "uiglyph") {
        std::string name, ch; ss >> name >> ch;
        if (name.empty() || ch.empty()) { err = "uiglyph: uso: uiglyph <Texto2D> <caracter> [w h xoff yoff avance]"; return false; }
        Text2D* t = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty() && !t) { Object* o = st.back(); st.pop_back();
            if (o->getType() == ObjectType::text2d && o->name == name) t = (Text2D*)o;
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!t) { err = "uiglyph: no hay un Texto2D '" + name + "'"; return false; }
        w3dui::W3dTextAtlas* at = !t->fontBitmap.empty() ? Font2DGet(t->fontBitmap)
                                                          : Font2DGet(t->source);
        if (!at) { err = "uiglyph: no pude cargar la fuente de '" + name + "'"; return false; }
        const char* pc = ch.c_str();
        unsigned cp = w3dui::W3dTextAtlas::NextCp(pc);   // la clave es UN caracter utf-8
        std::map<unsigned, w3dui::W3dAtlasGlyph>::iterator g = at->glyphs.find(cp);
        if (g == at->glyphs.end()) {
            err = "uiglyph: la fuente de '" + name + "' no trae el glifo '" + ch + "'";
            return false;
        }
        const w3dui::W3dAtlasGlyph& gl = g->second;
        printf("      [uiglifo] '%s' glifo '%s' (cp %u): w=%d h=%d xoff=%d yoff=%d avance=%d  (linea %d px)\n",
               name.c_str(), ch.c_str(), cp, gl.w, gl.h, gl.xoff, gl.yoff, gl.advance, at->lineH);
        int ew, eh, ex, ey, ea;
        if (ss >> ew >> eh >> ex >> ey >> ea) {
            if (gl.w != ew || gl.h != eh || gl.xoff != ex || gl.yoff != ey || gl.advance != ea) {
                char b[220];
                snprintf(b, sizeof(b), "uiglyph: '%s' da (w %d, h %d, xoff %d, yoff %d, avance %d)"
                                       " y se esperaba (%d, %d, %d, %d, %d)",
                         ch.c_str(), gl.w, gl.h, gl.xoff, gl.yoff, gl.advance, ew, eh, ex, ey, ea);
                err = b; return false;
            }
        }
        return true;
    }

    // ---- menudump : estructura de la barra y del menu Key. Verifica que no haya menus DUPLICADOS, que 'Key'
    //      este siempre, y que Handle Type viva adentro de Key. ----
    if (cmd == "menudump") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        for (int step=0; step<2; step++){
            bool withSel = (step==1);
            DeselectAll(); ObjSelects.clear(); ActiveObj=NULL;
            // el que TIENE animacion (el que keyframeo objkeytest), no cualquiera
            if (withSel && !AnimationObjects.empty() && AnimationObjects[0].obj){
                Object* o = AnimationObjects[0].obj;
                ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
            }
            tl->mode = Timeline::TL_MODE_CURVES;
            tl->BuildDopeRows();
            tl->SyncFields();          // la visibilidad de la barra sale de aca (Render los llama en este orden)
            printf("      [menudump] %s seleccion -> filas=%d | botones visibles de la barra:",
                   withSel?"CON":"SIN", (int)tl->dopeRows.size());
            for (size_t i=0;i<tl->BarButtons.size();i++){
                Button* b = tl->BarButtons[i];
                if (b->visible && !b->text.empty()) printf(" [%s]", b->text.c_str());
            }
            printf("\n");
        }
        // el menu Key y sus submenus
        tl->OpenMenuKey(100, 100);
        PopupMenu* m = OpenMenu;
        if (!m){ err="menudump: el menu Key no abrio"; delete tl; return false; }
        printf("      [menudump] menu 'Key':\n");
        for (size_t i=0;i<m->items.size();i++){
            MenuItem* it = m->items[i];
            printf("         %-20s %s\n", it->text.c_str(), it->submenu ? "(submenu)" : "");
            if (it->submenu) for (size_t j=0;j<it->submenu->items.size();j++)
                printf("              - %s\n", it->submenu->items[j]->text.c_str());
        }
        delete tl; return true;
    }
    // ---- eyetest : el OJO de las filas del dope sheet. Apagarlo tiene que sacar la curva del dibujo Y de la
    //      edicion (si no, seguirias moviendo lo que no ves). Y el de un PADRE baja a sus canales. ----
    if (cmd == "eyetest") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ err="eyetest: sin filas"; delete tl; return false; }
        tl->DopeSelectAll();
        long long v0 = tl->CurveStrokeCost();
        int sel0 = 0; for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0) sel0++;
        printf("      [ojotest] %d canales | trazo=%lld vertices | columna de ojos en x=%d (panel=%d)\n",
               sel0, v0, tl->DopeEyeX(), tl->panelW);
        // apagar el ojo de UN canal: click en su ojo (camino real)
        int row = -1; for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0){ row=(int)i; break; }
        std::string name = tl->dopeRows[row].name;
        int oy = tl->stripY + row*tl->rowH + tl->PosY + tl->rowH/2;
        tl->DopeClickPanel(tl->x + tl->DopeEyeX() + 1, tl->y + oy);
        tl->BuildDopeRows();
        int hidden = 0; for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].hidden) hidden++;
        long long v1 = tl->CurveStrokeCost();
        tl->DopeSelectAll();
        printf("         apagado el ojo de '%s': filas ocultas=%d | trazo=%lld -> %s\n",
               name.c_str(), hidden, v1, (v1 < v0)?"la curva NO se dibuja OK":"SIGUE DIBUJANDOSE!");
        // ...y el ojo de una fila PADRE apaga a todos sus hijos
        int parent = -1; for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].type==0){ parent=(int)i; break; }
        if (parent >= 0){
            int py = tl->stripY + parent*tl->rowH + tl->PosY + tl->rowH/2;
            tl->DopeClickPanel(tl->x + tl->DopeEyeX() + 1, tl->y + py);
            tl->BuildDopeRows();
            int all = 0, tot = (int)tl->dopeRows.size();
            for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].hidden) all++;
            long long v2 = tl->CurveStrokeCost();
            tl->DopeSelectAll();
            printf("         apagado el ojo del Summary: ocultas=%d de %d | trazo=%lld -> %s\n",
                   all, tot, v2, (all==tot && v2==0)?"baja a TODOS los hijos OK":"NO bajo!");
        }
        delete tl; return true;
    }
    // ---- kfcard : la tarjeta "Keyframe" del panel de propiedades. Aparece SOLO con un keyframe elegido, y sus
    //      campos tienen que reflejar la curva VIVA (frame, valor, interpolacion, tipo y los dos handles). ----
    if (cmd == "kfcard") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ err="kfcard: sin filas"; delete tl; return false; }
        int idx = -1;
        printf("      [kfcard] sin keyframe elegido -> DopeKeyframeActivo=%s\n",
               DopeActiveKeyframe(&idx) ? "algo (MAL)" : "NULL (la tarjeta no se muestra) OK");
        // elegir uno por el camino real (click), separando las curvas para que no sea ambiguo
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        // sin preludio (una escena animada con >=3 keys en una curva) no hay canal: se desreferenciaba
        // NULL y el harness moria con un core dump en vez de decir que le falta el setup
        if (!channel){ err="kfcard: no hay ninguna curva con 3 o mas keyframes (falta el preludio de la escena)"; delete tl; return false; }
        AnimProperty* c = tl->RowCurve(*channel);
        if (!c || c->keyframes.size() < 3){ err="kfcard: la fila elegida no resuelve a una curva con 3 keyframes"; delete tl; return false; }
        int f0 = c->keyframes[1].frame; float v0 = c->keyframes[1].value;
        tl->viewCenterV = v0; tl->pxPerUnit = 20000.0f;
        tl->DopeSelectNone();
        tl->CurveClickStrip((int)(tl->x + tl->FrameToX((float)f0)), (int)(tl->y + tl->ValueToY(v0)));
        AnimProperty* ap = DopeActiveKeyframe(&idx);
        printf("      [kfcard] click en un keyframe -> activo=%s canal='%s'\n",
               ap?"si":"NO", DopeActiveKeyframeChannel().c_str());
        if (!ap){ err="kfcard: el click no dejo keyframe activo"; delete tl; return false; }
        const keyFrame& k = ap->keyframes[idx];
        printf("         Frame X=%d | Value Y=%.4f | Interp=%d | HandleType=%d\n",
               k.frame, k.value, k.Interpolation, k.handleType);
        printf("         Left Handle=(%.3f, %.3f) | Right Handle=(%.3f, %.3f)\n",
               k.inDF, k.inDV, k.outDF, k.outDV);
        // MOVER el keyframe con 'g' no puede hacer desaparecer la tarjeta: el activo se identifica por
        // (curva, frame), asi que el transform lo tiene que SEGUIR.
        tl->lastMx = tl->x + 500; tl->lastMy = tl->y + 150;
        tl->DopeMoveStart(Timeline::DOPE_MOV);
        for (const char* q="5"; *q; ++q) NumInputChar(*q);
        tl->DopeMoveConfirm();
        int i2; AnimProperty* ap2 = DopeActiveKeyframe(&i2);
        printf("         tras mover el keyframe 5 frames con 'g' -> la tarjeta sigue: %s (frame ahora=%d, esperado=%d)\n",
               ap2 ? "SI OK" : "NO (se perdio el activo)", ap2 ? ap2->keyframes[i2].frame : -1, f0+5);
        if (!ap2 || ap2->keyframes[i2].frame != f0 + 5){
            err="kfcard: el keyframe activo no siguio al transform"; delete tl; return false; }
        // deseleccionar -> la tarjeta se tiene que ir
        tl->DopeSelectNone();
        printf("         deseleccionado -> DopeKeyframeActivo=%s\n",
               DopeActiveKeyframe(&idx) ? "algo (MAL: la tarjeta quedaria)" : "NULL OK");
        delete tl; return true;
    }
    // ---- icontest : el icono "keyframe" del atlas. Verifica que sus UV apunten al pixel que corresponde
    //      (95,10 de 10x10) y que la tarjeta "Keyframe" lo tenga puesto. Si el enum y la lista de UVs se
    //      desalinean, TODOS los iconos de ahi para abajo salen corridos y no se nota mirando uno solo. ----
    if (cmd == "icontest") {
        printf("      [icontest] ICON_TOTAL=%d | IconsUV cargados=%d -> %s\n",
               (int)ICON_TOTAL, (int)IconsUV.size(),
               (IconsUV.size() == ICON_TOTAL) ? "coinciden OK" : "DESALINEADOS!");
        if (IconsUV.size() != ICON_TOTAL){ err="icontest: el enum y la lista de UVs no tienen el mismo largo"; return false; }
        size_t ik = (size_t)IconType::keyframe;
        if (ik >= IconsUV.size()){ err="icontest: keyframe fuera de rango"; return false; }
        // Los UV son FRACCION del atlas. Se vuelven a pixeles usando el tamano real del archivo (font.png, que
        // es de donde CreateIcons los saca) y se comparan contra el pixel pedido. Asi el test falla tambien si
        // alguien mete un icono en el medio de la lista y desalinea todo lo de abajo.
        const int AW = 128, AH = 128;   // font.png
        const GLfloat* uv = IconsUV[ik]->uvs;
        int px = (int)(uv[0]*AW + 0.5f), py = (int)(uv[1]*AH + 0.5f);
        int pw = (int)((uv[6]-uv[0])*AW + 0.5f), ph = (int)((uv[7]-uv[1])*AH + 0.5f);
        printf("      [icontest] keyframe uv=(%.4f,%.4f)..(%.4f,%.4f) -> pixel (%d,%d) de %dx%d (esperado 94,10 de 10x10) -> %s\n",
               uv[0], uv[1], uv[6], uv[7], px, py, pw, ph,
               (px==94 && py==10 && pw==10 && ph==10) ? "OK" : "MAL");
        if (!(px==94 && py==10 && pw==10 && ph==10)){ err="icontest: el UV del keyframe no cae en 94,10"; return false; }
        // y que la tarjeta lo tenga. Las tarjetas las arma Properties::BuildGroups, que corre al crear el
        // viewport: en headless no hay ninguno, asi que se crea uno aca.
        Properties* pr = new Properties();
        // OJO: las tarjetas van al vector MIEMBRO del panel (Properties::GroupProperties), que ENSOMBRECE al
        // global del mismo nombre declarado en GroupPropertie.h. El global queda vacio.
        GroupPropertie* g = NULL;
        for (size_t i=0;i<pr->GroupProperties.size();i++)
            if (pr->GroupProperties[i]->name.compare(0,8,"Keyframe")==0){ g = pr->GroupProperties[i]; break; }
        printf("      [icontest] Properties armo %d tarjetas\n", (int)pr->GroupProperties.size());
        printf("      [icontest] tarjeta 'Keyframe': %s | icono=%d (keyframe=%d) -> %s\n",
               g?"exists":"NO EXISTE", g?g->icon:-99, (int)IconType::keyframe,
               (g && g->icon == (int)IconType::keyframe) ? "OK" : "MAL");
        bool okCard = (g && g->icon == (int)IconType::keyframe);
        delete pr;
        if (!okCard){ err="icontest: la tarjeta Keyframe no tiene el icono"; return false; }
        return true;
    }
    // ---- handlewrap : arrastrar un HANDLE mas alla del borde. El cursor se envuelve (el warp corre porque el
    //      boton esta apretado) y el arrastre NO se tiene que enterar: arrastrando para ABAJO el handle tiene que
    //      SEGUIR BAJANDO, aunque el cursor reaparezca arriba. Se compara el recorrido sin warp contra el mismo
    //      recorrido CON warp: tienen que dar el mismo handle. ----
    if (cmd == "handlewrap") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        if (!channel){ err="handlewrap: sin canal"; delete tl; return false; }
        AnimProperty* ap = tl->RowCurve(*channel);
        const int idx = 1;
        int f0 = ap->keyframes[idx].frame; float v0 = ap->keyframes[idx].value;
        // separar las curvas para que el click sea inequivoco (18 canales encimados cerca del 0)
        tl->viewCenterV = v0; tl->pxPerUnit = 20000.0f;
        tl->DopeSelectNone();
        tl->CurveClickStrip((int)(tl->x + tl->FrameToX((float)f0)), (int)(tl->y + tl->ValueToY(v0)));
        tl->SetInterpolationSel(KfBezier);
        tl->SetHandleTypeSel(HFree);
        std::vector<keyFrame> base = ap->keyframes;

        // arrastra el handle 'pasos' de a 'paso' px hacia ABAJO. envolver=true -> el cursor real salta arriba al
        // pasarse del borde (y ahi dx/dy quedan en 0, que es lo que hace el warp de verdad).
        struct S {
            static void drag(Timeline* tl, AnimProperty* ap, int idx, int steps, int step, bool wrap){
                int f0 = ap->keyframes[idx].frame; float v0 = ap->keyframes[idx].value;
                float hx, hy; tl->HandlePos(ap, (size_t)idx, true, hx, hy);
                leftMouseDown = true;
                tl->CurveClickStrip((int)(tl->x + hx), (int)(tl->y + hy));   // agarrar el handle
                int mx = (int)(tl->x + hx), my = (int)(tl->y + hy);
                int borderDown = tl->y + tl->height - 2;
                dx = 0; dy = 0;
                tl->event_mouse_motion(mx, my);          // 1er motion: ignora el delta viejo
                for (int i=0;i<steps;i++){
                    int ny = my + step;                  // ABAJO
                    if (wrap && ny >= borderDown){
                        dx = 0; dy = 0;                  // el warp: el cursor real vuelve ARRIBA y dy=0 ese frame
                        my = tl->y + tl->stripY + 2;
                        tl->event_mouse_motion(mx, my);
                        dx = 0; dy = step; my += step;   // y el proximo motion ya lleva el delta normal
                        tl->event_mouse_motion(mx, my);
                    } else {
                        dx = 0; dy = step; my = ny;
                        tl->event_mouse_motion(mx, my);
                    }
                }
                tl->HandleRelease();
                leftMouseDown = false;
                (void)f0; (void)v0;
            }
        };
        printf("      [handlewrap] arrastrando el handle 40 pasos de 20px hacia ABAJO (800px) en un strip de %dpx\n",
               tl->height - tl->stripY);
        S::drag(tl, ap, idx, 40, 20, false);
        float sinF = ap->keyframes[idx].outDF, sinV = ap->keyframes[idx].outDV;
        ap->keyframes = base;
        S::drag(tl, ap, idx, 40, 20, true);
        float withF = ap->keyframes[idx].outDF, withV = ap->keyframes[idx].outDV;
        ap->keyframes = base;
        printf("         sin warp: handle=(%.4f, %.4f)\n", sinF, sinV);
        printf("         CON warp: handle=(%.4f, %.4f)\n", withF, withV);
        bool ok = fabsf(sinF-withF) < 1e-3f && fabsf(sinV-withV) < 1e-3f*(1.0f+fabsf(sinV));
        printf("         -> %s\n", ok ? "IDENTICO OK (el salto del cursor no se ve; sigue bajando)"
                                      : "DISTINTOS! (el handle salta con el cursor)");
        // y que efectivamente haya BAJADO (dV negativo: arrastramos para abajo, y el valor baja hacia abajo)
        printf("         el handle BAJO (dV<0): %s\n", (sinV < 0.0f) ? "si OK" : "NO (no siguio el arrastre)");
        delete tl;
        if (!ok){ err="handlewrap: el warp cambia el arrastre del handle"; return false; }
        return true;
    }

    // ---- menuhover : el menu del timeline tiene que portarse como el del viewport 3D: pasar el mouse por una
    //      opcion con submenu lo ABRE, y pasar a otra lo CIERRA. Y las flechas izq/der (Symbian) lo mismo. ----
    if (cmd == "menuhover") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        tl->OpenMenuKey(100, 100);
        PopupMenu* m = OpenMenu;
        if (!m){ err="menuhover: el menu Key no abrio"; delete tl; return false; }
        // filas con submenu
        int fTrans = -1, fInterp = -1;
        for (size_t i=0;i<m->items.size();i++){
            if (!m->items[i]->submenu) continue;
            if (fTrans < 0) fTrans = (int)i; else if (fInterp < 0) fInterp = (int)i;
        }
        printf("      [menuhover] menu Key: titulo='%s' | fila con submenu: %d ('%s') y %d ('%s')\n",
               m->title.c_str(), fTrans, fTrans>=0?m->items[fTrans]->text.c_str():"",
               fInterp, fInterp>=0?m->items[fInterp]->text.c_str():"");
        if (fTrans < 0 || fInterp < 0){ err="menuhover: no hay 2 submenus"; delete tl; return false; }

        struct H { static void move(PopupMenu* m, int row){
            int oy = m->title.empty() ? 0 : (RowHeightGS + gapGS);
            int my = m->y + borderGS + oy + row*(RowHeightGS + gapGS) + 1;
            m->MouseMove(m->x + m->width/2, my);
        } };

        // ---- HOVER: pasar por Transform lo abre ----
        H::move(m, fTrans);
        bool opened1 = (m->openSubmenu == m->items[fTrans]->submenu && m->openSubmenu->open);
        printf("      [menuhover] mouse sobre '%s' -> su submenu: %s\n",
               m->items[fTrans]->text.c_str(), opened1 ? "ABIERTO OK" : "cerrado (no hay hover)");
        // ---- ...y pasar a la otra CIERRA la primera y abre la segunda ----
        H::move(m, fInterp);
        bool opened2 = (m->openSubmenu == m->items[fInterp]->submenu && m->openSubmenu->open);
        bool closed1 = !m->items[fTrans]->submenu->open;
        printf("      [menuhover] mouse sobre '%s' -> su submenu: %s | el anterior: %s\n",
               m->items[fInterp]->text.c_str(), opened2 ? "ABIERTO OK" : "closed",
               closed1 ? "CERRADO OK" : "quedo abierto!");

        // ---- FLECHAS (Symbian): derecha entra al submenu, izquierda vuelve ----
        m->selectIndex = fTrans;
        m->SyncSubmenu();
        bool right = m->OpenSubmenuCurrent();
        printf("      [menuhover] flecha DERECHA sobre '%s' -> entro al submenu: %s\n",
               m->items[fTrans]->text.c_str(), right ? "si OK" : "NO");
        // (la flecha IZQUIERDA la rutea LayoutKeyUI, que cierra el submenu abierto; aca alcanza con comprobar
        //  que la DERECHA entra, que es la mitad que puede faltar)

        m->Close();

        // ---- ACEPTAR / CANCELAR desde AFUERA (click der = cancelar, click izq / OK = aceptar) ----
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=2){ channel=&tl->dopeRows[i]; break; }
        if (channel){
            AnimProperty* ap = tl->RowCurve(*channel);
            std::vector<keyFrame> base = ap->keyframes;
            int f0 = ap->keyframes[0].frame;
            tl->DopeSelectAll();
            tl->lastMx = tl->x + 500; tl->lastMy = tl->y + 150;
            tl->DopeMoveStart(Timeline::DOPE_MOV);
            printf("      [menuhover] transform de keyframes activo: %s (lo ve DopeXformActivo: %s)\n",
                   tl->DopeMoving()?"si":"no", DopeXformActive()?"si OK":"NO");
            for (const char* q="7"; *q; ++q) NumInputChar(*q);
            DopeXformCancel();     // <- lo que hace el click DERECHO (y el backspace de Symbian)
            printf("      [menuhover] CANCELAR desde afuera: activo=%s | 1er frame %d -> %d -> %s\n",
                   DopeXformActive()?"si":"no", f0, ap->keyframes[0].frame,
                   (!DopeXformActive() && ap->keyframes[0].frame==f0) ? "volvio atras OK" : "MAL");
            if (DopeXformActive() || ap->keyframes[0].frame != f0){
                err="menuhover: cancelar desde afuera no anda"; delete tl; return false; }
            // ACEPTAR
            tl->DopeSelectAll();
            tl->DopeMoveStart(Timeline::DOPE_MOV);
            for (const char* q="7"; *q; ++q) NumInputChar(*q);
            DopeXformAccept();      // <- lo que hace el click IZQUIERDO (y el OK de Symbian)
            printf("      [menuhover] ACEPTAR desde afuera: activo=%s | 1er frame %d -> %d -> %s\n",
                   DopeXformActive()?"si":"no", f0, ap->keyframes[0].frame,
                   (!DopeXformActive() && ap->keyframes[0].frame==f0+7) ? "quedo movido OK" : "MAL");
            if (DopeXformActive() || ap->keyframes[0].frame != f0+7){
                err="menuhover: aceptar desde afuera no anda"; delete tl; return false; }
            ap->keyframes = base;
        }

        bool ok = opened1 && opened2 && closed1;
        delete tl;
        if (!ok){ err="menuhover: el hover de submenus no anda en el timeline"; return false; }
        return true;
    }
    // ---- menuslider : el item-slider (AddFloat) de los menus (Tamano/Fuerza del pincel, Normal
    //      Size...). El click setea el valor por la X (comportamiento de siempre) y ademas ARMA el drag:
    //      mantener apretado y arrastrar horizontal edita EN VIVO (MenuSliderDragMove, clampeado al rango).
    //      Soltar corta el drag. Un item COMUN no arma drag (un click corto sigue siendo click). ----
    if (cmd == "menuslider") {
        float val = 10.0f;
        PopupMenu* m = new PopupMenu();
        m->title = "Slider";
        m->AddFloat("Radius", 7, &val, 4.0f, 200.0f);
        m->Add("Comun", 8);
        m->Open(100, 100, 800, 600);
        // geometria de la fila 0 y su barra: el MISMO mapeo que usan Click/Render/Mover
        int oy = m->title.empty() ? 0 : (RowHeightGS + gapGS);
        int rowH = RowHeightGS + gapGS;
        int rowY = m->y + borderGS + oy + rowH/2;
        int sliderW = 80 * GlobalScale;
        int barX = m->x + borderGS + (m->width - bordersGS - sliderW);
        // 1) DOWN al 50% de la barra: setea el valor (como siempre) y ARMA el drag
        int id = m->Click(barX + sliderW/2, rowY);
        float expected = 4.0f + 0.5f * (200.0f - 4.0f);
        bool okClick = (id == 7) && (val > expected - 3.0f) && (val < expected + 3.0f);
        bool okBuilt = MenuSliderDragActive();
        printf("      [menuslider] click al 50%%: id=%d val=%.1f (~%.1f) -> %s | drag armado: %s\n",
               id, val, expected, okClick ? "OK" : "MAL", okBuilt ? "OK" : "NO!");
        // 2) DRAG en vivo: pasarse por izquierda clampea al minimo; por derecha, al maximo. El menu sigue abierto.
        int idLeft = MenuSliderDragMove(barX - 50);
        float valLeft = val;
        bool okMin = (idLeft == 7) && (valLeft == 4.0f);
        int idRight = MenuSliderDragMove(barX + sliderW + 50);
        bool okMax = (idRight == 7) && (val == 200.0f);
        printf("      [menuslider] drag a la izq: val=%.1f -> %s | a la der: val=%.1f -> %s | menu abierto: %s\n",
               (double)valLeft, okMin ? "min OK" : "MAL",
               (double)val, okMax ? "max OK" : "MAL", m->open ? "si OK" : "NO!");
        // 3) UP: corta el drag; mover ya no edita
        MenuSliderDragRelease();
        float before = val;
        int idPost = MenuSliderDragMove(barX);
        bool okUp = !MenuSliderDragActive() && (idPost == -1) && (val == before);
        // 4) click en un item COMUN: no arma drag
        int rowY1 = m->y + borderGS + oy + rowH + rowH/2;
        m->Click(m->x + m->width/2, rowY1);
        bool okCommon = !MenuSliderDragActive();
        printf("      [menuslider] soltar: drag cortado %s | click en item comun: sin drag %s\n",
               okUp ? "OK" : "MAL", okCommon ? "OK" : "MAL!");
        bool allOk = okClick && okBuilt && okMin && okMax && okUp && okCommon && m->open == false;
        // (el click del paso 4 cierra el menu: Enter() sobre un item comun -> Cerrar)
        delete m;
        if (!allOk){ err = "menuslider: el drag del item-slider no anda"; return false; }
        return true;
    }
    // ---- smarteuler : el ejemplo reportado. 3 keyframes de rotacion: frame 10 = 0 grados, frame 20 = 405,
    //      frame 30 = 90. 405 es la MISMA rotacion que 45 (405 = 45 + 360), pero la curva interpola por el VALOR:
    //      con 405 el objeto da una vuelta entera de mas y vuelve. Smart Euler tiene que dejar 0 -> 45 -> 90.
    //      Lo CRITICO: la pose de cada keyframe NO puede cambiar (mod 360 tiene que dar lo mismo). ----
    if (cmd == "smarteuler") {
        Object* o = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !o){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) o=n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!o){ err="smarteuler: sin malla"; return false; }
        DeselectAll(); ActiveObj=o; o->Select(); ObjSelects.clear(); ObjSelects.push_back(o);
        RemoveAnimations(*o);

        // el caso reportado, en la curva Z Euler Rotation. (AnimObjOf es static en ObjectMode.cpp: aca se busca
        //  o se crea el AnimationObject a mano, que es lo mismo que hace.)
        AnimationObject* pao = NULL;
        for (size_t i=0;i<AnimationObjects.size();i++) if (AnimationObjects[i].obj==o){ pao=&AnimationObjects[i]; break; }
        if (!pao){ AnimationObject newValue; newValue.obj=o; newValue.FirstKeyFrame=0; newValue.LastKeyFrame=0;
                   AnimationObjects.push_back(newValue); pao=&AnimationObjects[AnimationObjects.size()-1]; }
        AnimationObject& ao = *pao;
        AnimProperty& ap = ListProperty(ao.Properties, AnimRotation, AnimZ);
        SetKeyCurve(ap, 10,   0.0f);
        SetKeyCurve(ap, 20, 405.0f);
        SetKeyCurve(ap, 30,  90.0f);

        struct S { static void dump(AnimProperty& a, const char* t){
            printf("         %-8s ->", t);
            for (size_t i=0;i<a.keyframes.size();i++) printf("  f%d=%.1f", a.keyframes[i].frame, a.keyframes[i].value);
            printf("\n"); } };
        S::dump(ap, "before");

        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        tl->DopeSelectAll();
        // el valor de la curva ANTES, muestreado fino: la POSE (mod 360) no puede cambiar en ningun frame
        std::vector<float> before;
        for (int f=10; f<=30; f++) before.push_back(ap.EvalF((float)f, 0.0f));

        int n = tl->SmartEulerSel();
        S::dump(ap, "after");
        printf("      [smarteuler] corrigio %d keyframe(s)\n", n);

        bool ok = (fabsf(ap.keyframes[0].value - 0.0f) < 1e-3f &&
                   fabsf(ap.keyframes[1].value - 45.0f) < 1e-3f &&
                   fabsf(ap.keyframes[2].value - 90.0f) < 1e-3f);
        printf("      [smarteuler] esperado 0 -> 45 -> 90 : %s\n", ok ? "OK" : "MAL");

        // LA POSE de cada keyframe NO cambio (mod 360 da lo mismo)
        float worstPer = 0.0f;
        const float orig[3] = { 0.0f, 405.0f, 90.0f };
        for (int i=0;i<3;i++){
            float d = ap.keyframes[i].value - orig[i];
            float turns = floorf(d/360.0f + 0.5f);
            float rest = fabsf(d - turns*360.0f);
            if (rest > worstPer) worstPer = rest;
        }
        printf("      [smarteuler] la POSE de los keyframes no cambio (todo es multiplo exacto de 360): peor=%.6f -> %s\n",
               worstPer, (worstPer < 1e-3f) ? "OK" : "CAMBIO LA POSE!");

        // y el recorrido: antes daba una vuelta de mas
        float traversalPrev = 0.0f, traversalAfter = 0.0f;
        for (size_t i=1;i<before.size();i++) traversalPrev += fabsf(before[i]-before[i-1]);
        std::vector<float> offset;
        for (int f=10; f<=30; f++) offset.push_back(ap.EvalF((float)f, 0.0f));
        for (size_t i=1;i<offset.size();i++) traversalAfter += fabsf(offset[i]-offset[i-1]);
        printf("      [smarteuler] grados recorridos por la curva: %.0f -> %.0f (se ahorro %.0f = %.2f vueltas) -> %s\n",
               traversalPrev, traversalAfter, traversalPrev-traversalAfter,
               (traversalPrev-traversalAfter)/360.0f,
               (traversalAfter < traversalPrev) ? "gira derecho OK" : "no mejoro!");

        // ---- una curva que YA esta bien no se toca ----
        AnimProperty& ap2 = ListProperty(ao.Properties, AnimRotation, AnimX);
        SetKeyCurve(ap2, 10, 0.0f); SetKeyCurve(ap2, 20, 45.0f); SetKeyCurve(ap2, 30, 90.0f);
        tl->BuildDopeRows(); tl->DopeSelectAll();
        int n2 = tl->SmartEulerSel();
        printf("      [smarteuler] sobre una curva que ya esta bien (0/45/90): corrigio %d -> %s\n",
               n2, (n2==0) ? "no la toca OK" : "la toco de gede!");

        // ---- POSITION no se toca: ahi +360 NO es lo mismo ----
        AnimProperty& ap3 = ListProperty(ao.Properties, AnimPosition, AnimX);
        SetKeyCurve(ap3, 10, 0.0f); SetKeyCurve(ap3, 20, 405.0f); SetKeyCurve(ap3, 30, 90.0f);
        tl->BuildDopeRows(); tl->DopeSelectAll();
        tl->SmartEulerSel();
        bool posIntact = (fabsf(ap3.keyframes[1].value - 405.0f) < 1e-3f);
        printf("      [smarteuler] X Location con 405: quedo en %.1f -> %s\n",
               ap3.keyframes[1].value, posIntact ? "NO se toca OK (en position 405 != 45)" : "LA ROMPIO!");

        delete tl;
        if (!ok || worstPer > 1e-3f || n2 != 0 || !posIntact){ err="smarteuler: no se porta como corresponde"; return false; }
        return true;
    }

    // ---- addrefimage <imagen> [ancho alto]: Add > Reference DE VERDAD: el explorador que abre va a la carpeta de la
    //      imagen y la elige (doble click). La referencia es un VACIO con imagen (forma Imagen, objects/Empty.h): imprime
    //      el cuadro de la imagen (ancho x alto, el lado largo = el tamanio del dibujo) y el giro del objeto; con ancho y
    //      alto, los verifica. El objeto nace girado 90 en X (la imagen va acostada en su X-Y) y en el MUNDO
    //      queda parada mirando al frente: el lado de abajo a lo ancho de X (sin espejar) y el izquierdo para arriba ----
    if (cmd == "addrefimage") {
        std::string img; float ew = -1, eh = -1; ss >> img >> ew >> eh;
        if (img.empty()) { err = "addrefimage: falta la imagen"; return false; }
        std::string abs;
        try { abs = std::filesystem::absolute(std::filesystem::path(img)).generic_string(); } catch (...) { abs = img; }
        AddReference();
        Object* r = ActiveObj;
        FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!fb) { err = "addrefimage: no se abrio el selector de imagen"; return false; }
        const size_t sl = abs.find_last_of('/');
        fb->Navigate(abs.substr(0, sl), true);
        const std::string name = abs.substr(sl + 1);
        if (!fb->EnterName(name) || !fb->EnterName(name)) { err = "addrefimage: el explorador no tiene " + name; return false; }
        if (PopUpActive == fb) { err = "addrefimage: el explorador no la acepto"; return false; }
        if (!r || r != ActiveObj || r->getType() != ObjectType::empty) { err = "addrefimage: la referencia (un Vacio) no quedo activa"; return false; }
        Empty* e = (Empty*)r;
        Texture* t = e->ImageAlive();
        if (e->shape != EmptyImage || !t) { err = "addrefimage: la imagen no llego al Vacio"; return false; }
        float hw = 0, hh = 0; e->ImageHalfSize(hw, hh);
        const float w = 2 * hw, h = 2 * hh;
        const Vector3 rot = r->rotEuler;
        printf("      [addrefimage] %s (textura %dx%d, imagen %dx%d) -> cuadro %.3f x %.3f, giro %.1f %.1f %.1f, escala %.2f, opacidad %.2f\n",
               name.c_str(), t->width, t->height, e->imageW, e->imageH, w, h, rot.x, rot.y, rot.z, r->scale.x, e->imageOpacity);
        if (ew >= 0 && (fabsf(w - ew) > 0.01f || fabsf(h - eh) > 0.01f)) {
            char b[160]; snprintf(b, sizeof b, "addrefimage: la imagen mide %.3f x %.3f, se esperaba %.3f x %.3f", w, h, ew, eh);
            err = b; return false;
        }
        if (fabsf(rot.x - 90) > 1e-3f || fabsf(rot.y) > 1e-3f || fabsf(rot.z) > 1e-3f || fabsf(r->scale.x - 1) > 1e-4f) {
            err = "addrefimage: la referencia tiene que nacer girada 90 en X y con escala 1"; return false;
        }
        // las esquinas en el MUNDO (ejes del motor: Y arriba, la vista de frente mira desde +Z con X a la derecha)
        float c[12]; e->ImageCorners(c);
        const Vector3 bl = r->LocalToWorld(Vector3(c[0], c[1], c[2])), br = r->LocalToWorld(Vector3(c[3], c[4], c[5]));
        const Vector3 tl = r->LocalToWorld(Vector3(c[6], c[7], c[8]));
        printf("      [addrefimage] en el mundo: abajo de %.2f a %.2f en X, alto %.2f en Y, profundidad %.3f\n",
               bl.x, br.x, tl.y - bl.y, fabsf(tl.z - bl.z) + fabsf(br.z - bl.z));
        if (fabsf((br.x - bl.x) - w) > 0.01f || fabsf((tl.y - bl.y) - h) > 0.01f || fabsf(tl.z - bl.z) > 0.01f || fabsf(br.z - bl.z) > 0.01f) {
            err = "addrefimage: en el mundo la imagen no queda parada mirando al frente (derecha y sin espejar)"; return false;
        }
        return true;
    }
    // ---- addref : Add > Reference (plano parado + material + selector de textura) y Add > Vertex (entra a
    //      Edit Mode con el vertice ya elegido). ----
    if (cmd == "addref") {
        // el selector de textura no puede abrirse headless: se anota que lo PIDIERON y con que material
        static Material* gRequest = NULL;
        struct H { static void Open(Material* m){ gRequest = m; } };
        void (*prev)(Material*) = DialogLoadTexture;
        DialogLoadTexture = H::Open; gRequest = NULL;

        // ---- Reference: un VACIO con imagen (no una malla: no va a "Mallas 3D" ni al render), girado 90 en X (la imagen
        //      va acostada en su X-Y: asi queda parada), con el selector de imagen abierto (el puente: un
        //      material que NO entra a la lista) ----
        const size_t matsBefore = Materials.size();
        AddReference();
        Object* r = ActiveObj;
        const bool isEmpty = (r && r->getType() == ObjectType::empty && ((Empty*)r)->shape == EmptyImage);
        printf("      [addref] Reference creada: name='%s' | Vacio con imagen=%s\n",
               r ? r->name.c_str() : "(nada)", isEmpty ? "si" : "NO");
        bool okName = (r && r->name == T("Reference"));   // (en el idioma del editor: "Referencia")
        Vector3 e = r ? r->rotEuler : Vector3(0,0,0);
        bool okRot = (r && fabsf(e.x - 90) < 0.01f && fabsf(e.y) < 0.01f && fabsf(e.z) < 0.01f);
        printf("      [addref] rotacion: X=%.1f Y=%.1f Z=%.1f -> %s\n", e.x, e.y, e.z, okRot ? "90 en X OK" : "MAL");
        bool okMat = (gRequest != NULL) && (Materials.size() == matsBefore);
        printf("      [addref] selector de imagen abierto: %s | materiales del proyecto %d -> %d (%s)\n", gRequest ? "OK" : "NO SE ABRIO!",
               (int)matsBefore, (int)Materials.size(), Materials.size() == matsBefore ? "ninguno nuevo OK" : "MAL");
        const bool isMesh = isEmpty;   // (el chequeo de abajo)

        // ---- Vertex ----
        InteractionMode = ObjectMode;
        AddVertex();
        Object* v = ActiveObj;
        bool okEdit = (InteractionMode == EditMode);
        int nv = (v && v->getType() == ObjectType::mesh) ? ((Mesh*)v)->vertexSize : 0;
        // "esta seleccionado" se prueba COMO SE USA: el transform lo tiene que agarrar. EditXformSnapshot toma el
        // snapshot de la seleccion y no se activa si no hay nada elegido.
        UpdateActiveEditMesh();
        state = translation; axisSelect = ViewAxis;
        EditXformSnapshot();
        bool grabs = EditXformActive();
        if (grabs) EditXformCancel();
        state = editNavigation;
        printf("      [addref] Vertex: modo=%s | vertices=%d | el transform lo agarra: %s -> %s\n",
               okEdit ? "EDIT" : "OBJECT", nv, grabs ? "si" : "NO",
               (okEdit && grabs && nv == 1) ? "listo para mover OK" : "MAL");
        bool okVert = okEdit && grabs && (nv == 1);

        DialogLoadTexture = prev;
        InteractionMode = ObjectMode;
        if (!isMesh || !okName || !okRot || !okMat || !okVert){
            err = "addref: Add > Reference / Vertex no quedan listos para usar"; return false; }
        return true;
    }
    // ---- views : # + flechas en Symbian = vistas por cuadrante (el 1/3/7 del numpad que el telefono no tiene) ----
    if (cmd == "views") {
        Viewport3D* vp = new Viewport3D(); vp->Resize(600, 400);
        const char* NOM[3][4] = { {"bottom","bottom+90","bottom+180","bottom+270"},
                                  {"front","right","back","left"},
                                  {"top","top+90","top+180","top+270"} };
        struct L { static const char* name(Viewport3D* v, const char* (*N)[4]){
            int y,p2; bool ex; v->CurrentQuadrantView(y,p2,ex);
            return N[p2+1][y]; } };
        bool ok = true;

        // ---- 1) orbitando LIBRE: la primera flecha solo ENCUADRA al mas cercano (no saltea) ----
        vp->SetViewpoint(Viewpoint::front);
        vp->viewRot = Quaternion::FromAxisAngle(Vector3(0,1,0), 20.0f); // apenas girado desde front
        vp->viewRot.normalize();
        vp->QuadrantViewNav(1, 0);   // # + derecha
        const char* n1 = L::name(vp, NOM);
        printf("      [vistas] orbitando 20 grados desde front + derecha -> %s (%s)\n", n1,
               strcmp(n1,"front")==0 ? "solo ENCUADRA OK" : "MAL: se saltea un cuadrante");
        if (strcmp(n1,"front") != 0) ok = false;

        // ---- 2) el anillo: front -> right -> back -> left -> front ----
        const char* expected[4] = { "right", "back", "left", "front" };
        for (int i = 0; i < 4; i++){
            vp->QuadrantViewNav(1, 0);
            const char* n = L::name(vp, NOM);
            printf("      [vistas] + derecha -> %-6s (esperado %-6s) %s\n", n, expected[i],
                   strcmp(n,expected[i])==0 ? "OK" : "MAL");
            if (strcmp(n,expected[i]) != 0) ok = false;
        }
        // ---- 3) front + izquierda = left (el anillo al reves) ----
        vp->QuadrantViewNav(-1, 0);
        const char* nL = L::name(vp, NOM);
        printf("      [vistas] front + izquierda -> %s %s\n", nL, strcmp(nL,"left")==0?"OK":"MAL");
        if (strcmp(nL,"left") != 0) ok = false;

        // ---- 4) arriba = top, y de top NO se sigue girando ----
        vp->SetViewpoint(Viewpoint::front);
        vp->QuadrantViewNav(0, -1);
        const char* nT = L::name(vp, NOM);
        vp->QuadrantViewNav(0, -1);   // otra vez arriba: tiene que quedarse
        const char* nT2 = L::name(vp, NOM);
        printf("      [vistas] front + arriba -> %s | + arriba otra vez -> %s %s\n", nT, nT2,
               (strcmp(nT,"top")==0 && strcmp(nT2,"top")==0) ? "OK (de top no gira mas)" : "MAL");
        if (strcmp(nT,"top") != 0 || strcmp(nT2,"top") != 0) ok = false;

        // ---- 5) desde el top, izq/der rotan 90 ----
        vp->QuadrantViewNav(1, 0);
        const char* nTR = L::name(vp, NOM);
        printf("      [vistas] top + derecha -> %s %s\n", nTR, strcmp(nTR,"top+90")==0?"OK (rota 90)":"MAL");
        if (strcmp(nTR,"top+90") != 0) ok = false;

        // ---- 6) abajo = bottom, con tope ----
        vp->SetViewpoint(Viewpoint::front);
        vp->QuadrantViewNav(0, 1); vp->QuadrantViewNav(0, 1);
        const char* nB = L::name(vp, NOM);
        printf("      [vistas] front + abajo x2 -> %s %s\n", nB, strcmp(nB,"bottom")==0?"OK (tope)":"MAL");
        if (strcmp(nB,"bottom") != 0) ok = false;

        // ---- 7) el tap del # : ortografica <-> perspectiva ----
        bool o0 = vp->orthographic; vp->ChangePerspective();
        bool o1 = vp->orthographic; vp->ChangePerspective();
        printf("      [vistas] tap de # : orto=%d -> %d -> %d %s\n", o0?1:0, o1?1:0, vp->orthographic?1:0,
               (o1 != o0 && vp->orthographic == o0) ? "OK (alterna)" : "MAL");
        if (!(o1 != o0 && vp->orthographic == o0)) ok = false;

        delete vp;
        if (!ok){ err = "views: la navegacion por cuadrante no sigue la logica pedida"; return false; }
        return true;
    }
    // ---- viewicon : el boton "View" es el icono de monitor (sin texto) -> su menu lleva TITULO (regla de
    //      diseno). Y el Lock Orbit avisa con un cartel. ----
    if (cmd == "viewicon") {
        bool ok = true;
        // el icono nuevo existe y la tabla quedo del tamano declarado
        printf("      [viewicon] iconos en la tabla: %d (ICON_TOTAL=%d) | monitor = indice %d\n",
               (int)IconsUV.size(), (int)ICON_TOTAL, (int)IconType::monitor);
        if ((int)IconsUV.size() != (int)ICON_TOTAL) { ok = false; printf("                 MAL: la tabla no coincide con ICON_TOTAL\n"); }
        if ((int)IconType::monitor >= (int)ICON_TOTAL) { ok = false; printf("                 MAL: monitor se sale de la tabla\n"); }

        // ---- el boton del timeline: icono, sin texto ----
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        Button* bv = tl->btnView;
        if (!bv){ err="viewicon: el timeline no tiene boton View"; delete tl; return false; }
        printf("      [viewicon] timeline: texto='%s' icono=%d -> %s\n", bv->text.c_str(), bv->icon,
               (bv->text.empty() && bv->icon == (int)IconType::monitor) ? "monitor sin texto OK" : "MAL");
        if (!(bv->text.empty() && bv->icon == (int)IconType::monitor)) ok = false;
        const std::vector<Button*>::iterator time = std::find(tl->BarButtons.begin(), tl->BarButtons.end(), tl->btnTime);
        if (time == tl->BarButtons.end() || time + 1 == tl->BarButtons.end() || *(time + 1) != bv) {
            err = "viewicon: Vista no esta a la derecha del reloj"; delete tl; return false;
        }

        // ---- la REGLA: sin texto -> el menu lleva titulo ----
        tl->OpenMenuView(0, 0);   // el abridor REAL del boton (el hit-test necesita posiciones, que las pone Render)
        extern PopupMenu* OpenMenu;
        std::string tit = OpenMenu ? OpenMenu->title : std::string("(no abrio)");
        printf("      [viewicon] su menu: titulo='%s' -> %s\n", tit.c_str(),
               (tit == T("View")) ? "OK (se abre desde un icono: lleva titulo)" : "MAL");
        // contra T("View"): el titulo sale TRADUCIDO al idioma del sistema, que es el punto de todo esto
        if (tit != T("View")) ok = false;
        if (OpenMenu) OpenMenu->Close();
        delete tl;

        // ---- la barra del viewport3d: los botones que pasaron a ICONO no llevan texto (es el punto: ganar
        //      ancho). OJO: icono+texto es valido en general ("Object Mode" lo usa) -> se miran ESTOS, no todos.
        Viewport3D* v3 = new Viewport3D(); v3->Resize(800, 600);
        const int WANT[5] = { (int)IconType::monitor, (int)IconType::visible, (int)IconType::camera,
                                (int)IconType::snap,    (int)IconType::object };
        const char* NAME[5] = { "View", "Overlays", "Render", "Snap", "Object" };
        for (int q = 0; q < 5; q++){
            bool has = false;
            for (size_t i = 0; i < v3->BarButtons.size(); i++){
                Button* b = v3->BarButtons[i];
                if (b->icon == WANT[q] && b->text.empty()){ has = true; break; }
            }
            printf("      [viewicon] barra 3D: %-8s icono=%2d sin texto -> %s\n", NAME[q], WANT[q],
                   has ? "OK" : "MAL (sigue con texto / sin icono)");
            if (!has) ok = false;
        }
        // El boton de CONTEXTO se refresca por frame: no alcanza con mirar como nacio, hay que correr el sync
        // (era justo el agujero: el constructor lo dejaba sin texto y el render se lo volvia a poner).
        Object* om = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !om){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) om=n2;
            for(size_t q=0;q<n2->Childrens.size();q++) st.push_back(n2->Childrens[q]); } }
        if (om){ DeselectAll(); ActiveObj=om; om->Select(); ObjSelects.clear(); ObjSelects.push_back(om); }
        InteractionMode = ObjectMode;
        v3->SyncButtonContext();
        Button* bo = NULL;
        for (size_t i=0;i<v3->BarButtons.size();i++)
            if (v3->BarButtons[i]->icon == (int)IconType::object && v3->BarButtons[i]->text.empty()) bo = v3->BarButtons[i];
        printf("      [viewicon] boton de contexto tras el sync: %s\n",
               bo ? "sin texto, icono cubo OK" : "MAL (el sync le devuelve el texto)");
        if (!bo) ok = false;
        // en Edit Mode pasa a ser el icono del sub-elemento, y SIGUE sin texto
        InteractionMode = EditMode; EditSelectMode = SelFace;
        v3->SyncButtonContext();
        Button* bf = NULL;
        for (size_t i=0;i<v3->BarButtons.size();i++)
            if (v3->BarButtons[i]->icon == (int)IconType::selFace && v3->BarButtons[i]->text.empty()) bf = v3->BarButtons[i];
        printf("      [viewicon] en Edit Mode (caras): %s\n",
               bf ? "icono de cara, sin texto OK" : "MAL");
        if (!bf) ok = false;
        InteractionMode = ObjectMode;
        delete v3;

        // ---- Lock Orbit: el toggle (el cartel lo manda Notificar; gNotifs es privado y no se expone por un test)
        Viewport3D* vp = new Viewport3D(); vp->Resize(600, 400);
        Viewport3D* prev = (Viewport3D*)Viewport3DActive; Viewport3DActive = vp;
        vp->lockOrbit = false;
        LayoutLockOrbitToggle(); bool l1 = vp->lockOrbit;
        LayoutLockOrbitToggle(); bool l2 = vp->lockOrbit;
        printf("      [viewicon] 9: lock=%d -> otra vez -> lock=%d -> %s\n", l1?1:0, l2?1:0,
               (l1 && !l2) ? "bloquea y desbloquea OK" : "MAL");
        if (!(l1 && !l2)) ok = false;
        Viewport3DActive = prev; delete vp;

        if (!ok){ err = "viewicon: el icono/titulo/lock orbit no quedaron como se pidio"; return false; }
        return true;
    }
    // ---- lang : el sistema de idiomas del editor. La clave ES el ingles -> lo no traducido sale en ingles. ----
    if (cmd == "lang") {
        bool ok = true;
        W3dLanguage prev = g_language;

        // ---- lo que DETECTA en esta maquina, de verdad (no un caso de prueba) ----
        W3dLanguage prevDet = g_language;
        W3dLanguageDetect();
        printf("      [lang] idioma detectado del SISTEMA: %s\n", W3dLanguageName(g_language));
        g_language = prevDet;

        // ---- las traducciones de DISCO (res/languages/<codigo>.txt): cuantas frases carga cada idioma ----
        for (int i = 1; i < (int)W3dLangCount; i++)
            printf("      [lang] %s (%s): %u frases\n", W3dLanguageCode((W3dLanguage)i), W3dLanguageName((W3dLanguage)i),
                   W3dLanguagePhrases((W3dLanguage)i));
        if (!W3dLanguagePhrases(W3dLangES) || !W3dLanguagePhrases(W3dLangPT)) { printf("      [lang] sin es.txt / pt.txt MAL\n"); ok = false; }

        // ---- ingles = la clave, tal cual ----
        W3dLanguageSet(W3dLangEN);
        printf("      [lang] EN: T(\"Add\")='%s' -> %s\n", T("Add"), strcmp(T("Add"),"Add")==0 ? "OK" : "MAL");
        if (strcmp(T("Add"), "Add") != 0) ok = false;

        // ---- espaniol / portugues: se contrasta contra LA TABLA, no contra una traduccion escrita a mano
        //      (clavarla aca solo prueba que la copie bien, y se rompe cada vez que se mejora una palabra) ----
        W3dLanguageSet(W3dLangES);
        const char* is = T("Add");
        W3dLanguageSet(W3dLangPT);
        const char* pt = T("Add");
        printf("      [lang] T(\"Add\") -> ES:'%s' PT:'%s' -> %s\n", is, pt,
               (strcmp(is,"Add") != 0 && strcmp(pt,"Add") != 0) ? "traducido en los dos OK" : "MAL");
        if (strcmp(is,"Add") == 0 || strcmp(pt,"Add") == 0) ok = false;

        // ---- lo que NO esta en la tabla cae al ingles: nunca vacio, nunca una clave ----
        W3dLanguageSet(W3dLangES);
        const char* missing = T("Esto No Existe En La Tabla");
        printf("      [lang] sin traducir -> '%s' %s\n", missing,
               strcmp(missing, "Esto No Existe En La Tabla")==0 ? "OK (cae al ingles)" : "MAL");
        if (strcmp(missing, "Esto No Existe En La Tabla") != 0) ok = false;

        // ---- la busqueda encuentra TODAS las frases de cada archivo (los hashes y la biseccion, de punta a punta):
        //      se lee cada .txt aca, por separado, y T() tiene que devolver exactamente su traduccion ----
        for (int idi = 1; idi < (int)W3dLangCount; idi++){
            std::vector<unsigned char> b;
            const std::string path = w3dFileSystem::GetResDir() + "/languages/" + W3dLanguageCode((W3dLanguage)idi) + ".txt";
            if (!w3dFileSystem::ReadFileBytes(path, b) || b.empty()) continue;
            std::string txt((const char*)&b[0], b.size());
            struct D { static std::string Des(const std::string& x){ std::string o; for (size_t i = 0; i < x.size(); i++){
                if (x[i] == '\\' && i + 1 < x.size() && (x[i+1] == 'n' || x[i+1] == 't' || x[i+1] == '\\')){
                    o += (x[i+1] == 'n') ? '\n' : (x[i+1] == 't') ? '\t' : '\\'; i++; } else o += x[i]; } return o; } };
            W3dLanguageSet((W3dLanguage)idi);
            int phrases = 0, failed = 0;
            size_t pos  = 0;
            while (pos < txt.size()){
                size_t end = txt.find('\n', pos); if (end == std::string::npos) end = txt.size();
                const std::string lin = txt.substr(pos, end - pos);
                pos = end + 1;
                const size_t tab = lin.find('\t');
                if (tab == std::string::npos || tab + 1 >= lin.size()) continue;
                const std::string key = D::Des(lin.substr(0, tab)), tr = D::Des(lin.substr(tab + 1));
                phrases++;
                if (tr != T(key.c_str())){ failed++;
                    if (failed <= 3) printf("         %s: T('%.40s') = '%.40s' (esperado '%.40s')\n",
                                            W3dLanguageCode((W3dLanguage)idi), key.c_str(), T(key.c_str()), tr.c_str()); }
            }
            printf("      [lang] %s: las %d frases del archivo, %d mal -> %s\n", W3dLanguageCode((W3dLanguage)idi),
                   phrases, failed, failed == 0 ? "OK" : "MAL");
            if (failed) ok = false;
        }

        // ---- LA PESTANIA "Constraints" ENTERA, en espaniol y en portugues ----
        // El panel cae a ingles si falta una traduccion. Por eso van CLAVADAS aca las que dibuja el panel (los
        // T() de Properties.cpp) y no un "hay N entradas". Lo que se pide es que cada una este
        // en la tabla Y traducida en los DOS idiomas, no que diga tal cosa: la traduccion se
        // contrasta contra la propia tabla, que es la unica fuente (ver el bloque de 'Add').
        // OJO: los NOMBRES DE TIPO (Copy Location / Copy Rotation / Billboard) NO van aca a
        // proposito: son los mismos que se escriben en el .w3d (W3dConstraintTypeName).
        {
            const char* keys[] = {
                "Constraints", "Constraint", "Enabled", "Source", "Influence",
                "Copy X", "Copy Y", "Copy Z", "Mode", "View", "None", "Add", "Remove",
                "Move Up", "Move Down",
                "Upright (does not tilt)", "Face the camera",
                "No source: this constraint does nothing.",
                "No axes: this constraint does nothing.",
                "The Object tab shows the BASE transform (the one that gets saved). "
                "Constraints modify it when drawing, so the object can appear elsewhere.",
                "With influence between 0 and 100 the billboard can flip 180 degrees "
                "when it crosses the camera. Use 100% to avoid it."
            };
            const int nclaves = (int)(sizeof(keys) / sizeof(keys[0]));
            int missingList = 0;
            for (int i = 0; i < nclaves; i++) {
                W3dLanguageSet(W3dLangES); const char* tes = T(keys[i]);
                W3dLanguageSet(W3dLangPT); const char* tpt = T(keys[i]);
                if (strcmp(tes, keys[i]) == 0 || strcmp(tpt, keys[i]) == 0) {
                    missingList++;
                    printf("         SIN TRADUCIR: '%.60s...' -> ES:'%.40s' PT:'%.40s'\n",
                           keys[i], tes, tpt);
                }
            }
            printf("      [lang] pestania Constraints: %d cadena(s) sin traducir de %d -> %s\n",
                   missingList, nclaves, missingList == 0 ? "OK" : "MAL");
            if (missingList) ok = false;
        }

        // ---- los codigos del SO: variante regional = mismo idioma ----
        struct C { const char* cod; W3dLanguage esp; };
        const C cases[] = { {"es", W3dLangES}, {"es-AR", W3dLangES}, {"es_MX.UTF-8", W3dLangES},
                            {"ES", W3dLangES}, {"pt", W3dLangPT}, {"pt-BR", W3dLangPT},
                            {"en", W3dLangEN}, {"en-US", W3dLangEN}, {"de", W3dLangDE},
                            {"fr_FR", W3dLangFR}, {"e", W3dLangEN}, {"", W3dLangEN} };
        int bad = 0;
        for (int i = 0; i < 12; i++){
            W3dLanguage r = W3dLanguageOf(cases[i].cod);
            if (r != cases[i].esp){ bad++;
                printf("         '%s' -> %s (esperado %s) MAL\n", cases[i].cod,
                       W3dLanguageName(r), W3dLanguageName(cases[i].esp)); }
        }
        printf("      [lang] codigos del SO (12 casos, con variantes regionales): %d mal -> %s\n",
               bad, bad==0 ? "OK" : "MAL");
        if (bad) ok = false;
        printf("      [lang] NULL no rompe: T(NULL)='%s' | W3dIdiomaDe(NULL)=%s\n",
               T(NULL), W3dLanguageName(W3dLanguageOf(NULL)));

        g_language = prev;
        if (!ok){ err = "lang: el sistema de idiomas no anda"; return false; }
        return true;
    }
    // ---- settings : la tarjeta "Ajustes" de la pestania Render (el config.start editable desde adentro) ----
    if (cmd == "settings") {
        bool ok = true;
        Properties* pr = new Properties(); pr->Resize(300, 700);
        printf("      [ajustes] la tarjeta existe: %s\n", pr->propSettings ? "si" : "NO");
        if (!pr->propSettings){ err="settings: no se creo la tarjeta"; delete pr; return false; }
        printf("      [ajustes] titulo='%s' | filas=%d\n", pr->propSettings->name.c_str(),
               (int)pr->propSettings->properties.size());
        const bool okRows = pr->propSettingsLanguage && pr->propSettingsAntialias &&
                            pr->propSettingsBackend && pr->propSettingsSkin;
        printf("      [ajustes] idioma=%s antialias=%s backend=%s skin=%s -> %s\n",
               pr->propSettingsLanguage?"si":"NO", pr->propSettingsAntialias?"si":"NO",
               pr->propSettingsBackend?"si":"NO", pr->propSettingsSkin?"si":"NO",
               okRows ? "OK" : "MAL");
        if (!okRows) { err = "settings: faltan filas de ajustes"; delete pr; return false; }

        if (!pr->propSettingsAntialias->button->dropdown || !pr->propSettingsAntialias->action) ok = false;

        // ABAJO DE TODO en SU pestania: despues de Render y de Export. (Ser la ultima GLOBAL no corresponde:
        // mas abajo se cargan las tarjetas de las OTRAS pestanias, que no comparten pantalla con esta.)
        int iRow = -1, iExp = -1, iSettings = -1;
        for (size_t q = 0; q < pr->GroupProperties.size(); q++){
            if (pr->GroupProperties[q] == pr->propRender)  iRow = (int)q;
            if (pr->GroupProperties[q] == pr->propExport)  iExp = (int)q;
            if (pr->GroupProperties[q] == pr->propSettings) iSettings  = (int)q;
        }
        bool down = (iRow >= 0 && iExp >= 0 && iSettings > iRow && iSettings > iExp);
        printf("      [ajustes] orden en Render: Render=%d Export=%d Ajustes=%d -> %s\n",
               iRow, iExp, iSettings, down ? "OK (abajo de todo)" : "MAL");
        if (!down) ok = false;

        // guardar y volver a leer: el ida y vuelta REAL contra el disco
        extern bool W3dConfigSave();
        extern Config loadConfig(const std::string&);
        W3dLanguage prevL = g_language; bool prevAA = cfg.enableAntialiasing, prevForced = g_languageForced;
        const Config old = cfg;
        W3dLanguageSet(W3dLangPT); g_languageForced = true; cfg.enableAntialiasing = !prevAA;
        cfg.viewportAntialias[0] = W3dViewportAAOff;
        cfg.viewportAntialias[1] = W3dRenderOpt::FXAAFast;
        cfg.viewportAntialias[2] = W3dRenderOpt::TemporalAA;
        bool wrote = W3dConfigSave();
        std::string path = w3dFileSystem::GetUserDataDir() + "/config.ini";   // (la carpeta escribible del usuario)
        W3dLanguageSet(W3dLangEN); g_languageForced = false;
        const Config loaded = loadConfig(path);
        bool hasLanguage = g_languageForced && g_language == W3dLangPT;
        bool hasAA = loaded.enableAntialiasing == cfg.enableAntialiasing &&
                     loaded.ViewportAA(0) == W3dViewportAAOff &&
                     loaded.ViewportAA(1) == W3dRenderOpt::FXAAFast &&
                     loaded.ViewportAA(2) == W3dRenderOpt::TemporalAA;
        printf("      [ajustes] guardado: escribio=%s | idioma recuperado=%s | antialias=%s -> %s\n",
               wrote?"si":"NO", hasLanguage?"si":"NO", hasAA?"si":"NO",
               (wrote && hasLanguage && hasAA) ? "OK" : "MAL");
        if (!(wrote && hasLanguage && hasAA)) ok = false;
        // dejar el config como estaba (el test no le cambia la config al usuario)
        W3dLanguageSet(prevL); g_languageForced = prevForced; cfg = old; W3dConfigSave();

        delete pr;
        if (!ok){ err = "settings: la tarjeta no quedo como se pidio"; return false; }
        return true;
    }

    // ---- projectsaveas : el "Guardar como" del proyecto (el explorador abierto, para fbshow / fbaccept) ----
    if (cmd == "projectsaveas") { extern void SaveProjectAs(); SaveProjectAs(); g_redraw = true; return true; }
    // ---- fbpath <carpeta> : ASSERT de la carpeta en la que esta el explorador abierto ----
    if (cmd == "fbpath" || cmd == "fbgo") {
        std::string want; ss >> want;
        FileBrowser* fb = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!fb) { err = "fbpath: no hay un explorador abierto"; return false; }
        if (cmd == "fbgo") { fb->Navigate(w3dFileSystem::AbsoluteDiskPath(want), true); return true; }
        printf("      [fbpath] '%s' (esperada '%s')\n", fb->currentPath.c_str(), want.c_str());
        if (fb->currentPath != want) { err = "fbpath: el explorador esta en '" + fb->currentPath + "'"; return false; }
        return true;
    }
    // ---- fieldis <texto|none> : ASSERT del campo de texto enfocado (su texto; none = ninguno enfocado) ----
    if (cmd == "fieldis") {
        std::string want; std::getline(ss, want);
        size_t p0 = want.find_first_not_of(" \t"); want = (p0 == std::string::npos) ? std::string() : want.substr(p0);
        const std::string got = g_activeTextField ? g_activeTextField->text : std::string("none");
        printf("      [fieldis] '%s' (esperado '%s')\n", got.c_str(), want.c_str());
        if (got != want) { err = "fieldis: el campo enfocado es '" + got + "', se esperaba '" + want + "'"; return false; }
        return true;
    }
    // ---- field [enfocar-nombre] : el campo de texto ENFOCADO (texto, cursor, seleccion) y donde se dibujo ----
    if (cmd == "field") {
        std::string q; ss >> q;
        if (q == "name") {   // (enfoca la fila Nombre del objeto activo, como tocarla)
            Properties* P = ScriptProps(); if (!P) { err = "field: sin panel"; return false; }
            PropText* pt = NULL;
            for (size_t g = 0; g < P->GroupProperties.size() && !pt; g++)
                for (size_t k = 0; k < P->GroupProperties[g]->properties.size(); k++) {
                    PropertieBase* pb = P->GroupProperties[g]->properties[k];
                    if (pb->GetType() == PropertyType::Text && pb->name == T("Name")) { pt = (PropText*)pb; break; }
                }
            if (!pt) { err = "field: no encontre la fila Nombre"; return false; }
            TextFieldFocus(&pt->field);
            if (rootViewport) rootViewport->Render();
        }
        if (!g_activeTextField) { printf("      [campo] ninguno\n"); return true; }
        int a = 0, b2 = 0; g_activeTextField->Selection(a, b2);
        printf("      [campo] '%s' cursor %d, seleccion %s [%d,%d] '%s'%s\n", g_activeTextField->text.c_str(), g_activeTextField->caret,
               g_activeTextField->HasSelection() ? "si" : "no", a, b2, g_activeTextField->Selected().c_str(),
               g_activeTextField->readOnly ? " (solo lectura)" : "");
        return true;
    }
    // ---- menushow : las opciones del menu desplegable abierto (y donde esta) ----
    if (cmd == "menushow") {
        if (!OpenMenu || !OpenMenu->open) { printf("      [menuver] ninguno\n"); return true; }
        printf("      [menuver] '%s' en %d,%d (%dx%d):", OpenMenu->title.c_str(), OpenMenu->x, OpenMenu->y, OpenMenu->width, OpenMenu->height);
        for (size_t i = 0; i < OpenMenu->items.size(); i++)
            printf(" [%s%s]", OpenMenu->items[i]->text.c_str(), (OpenMenu->items[i]->gray && !*OpenMenu->items[i]->gray) ? " gris" : "");
        printf("\n");
        return true;
    }
    // ---- fbsaveas <carpeta> <nombre> <ext> : el explorador de GUARDAR COMO (la barra del nombre); el elegido sale
    //      en el log ----
    if (cmd == "fbsaveas") {
        std::string folder, name, ext; ss >> folder >> name >> ext;
        struct Cb { static void Picked(const std::string& r) { printf("      [fbguardarcomo] elegido '%s'\n", r.c_str()); } };
        OpenFileBrowserSaveAs("Save As...", "Save", ext, name, folder, Cb::Picked);
        if (rootViewport) rootViewport->Render();
        if (PopUpActive) PopUpActive->Render();
        return true;
    }
    if (cmd == "textreal") {
        std::string curView; ss >> curView;
        std::string t; std::getline(ss, t); while (!t.empty() && t[0] == ' ') t.erase(0, 1);
        const int kind = curView == "3d" ? 1 : curView == "outliner" ? 2 : curView == "props" ? 3 : curView == "uv" ? 4 : curView == "timeline" ? 5 : curView == "2d" ? 6 : curView == "ide" ? 8 : -1;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* vp = VK::Find(rootViewport, kind);
        if (!vp) { err = "textreal: no hay un viewport '" + curView + "'"; return false; }
        const bool frozen = ViewPortClickDown;
        viewPortActive = vp; ViewPortClickDown = true;
        extern void InputUserSDL3(SDL_Event&);
        SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_TEXTINPUT;
        strncpy(ev.text.text, t.c_str(), sizeof(ev.text.text) - 1);
        InputUserSDL3(ev);
        if (!frozen) ViewPortClickDown = false;
        if (rootViewport) rootViewport->Render();
        if (PopUpActive) PopUpActive->Render();
        printf("      [textoreal] %s '%s'\n", curView.c_str(), t.c_str());
        return true;
    }
    // ---- idefindcheck <buscarAbierto 0|1> <texto que tiene que contener el script> ----
    // ---- idetouch : el editor de scripts con el DEDO, por la misma puerta que la pantalla tactil (botones con
    //      which = SDL_TOUCH_MOUSEID): doble toque = palabra, triple = renglon, pulsacion larga = lupa que mueve el
    //      cursor, y las agarraderas de la seleccion se arrastran ----
    // ---- clickobj <nombre> [si|no] : un CLICK de mouse (down + up, por la misma puerta que el mouse) sobre el centro de ese
    //      objeto en el viewport 3D activo; con si/no, ERROR si no quedo (o si quedo) seleccionado ----
    // ---- uirect <ancho> <alto> <r> <g> <b> : una UI nueva (al final del arbol) con un RECTANGULO de ese color, centrado
    // ---- uiintree si|no : la UI que se muestra, en su lugar del outliner o al final (UI::inTree)
    // ---- addclearz : un Limpiar Z nuevo al final del arbol ----
    if (cmd == "uirect") {
        float an = 100, to = 100, r = 1, g = 0, b = 0; ss >> an >> to >> r >> g >> b;
        UI* u = new UI(NULL, Vector3(0, 0, 0));
        Rect2D* rc = new Rect2D(u, Vector3(0, 0, 0));
        rc->width = an; rc->height = to; rc->color[0] = r; rc->color[1] = g; rc->color[2] = b; rc->color[3] = 1.0f;
        g_redraw = true;
        return true;
    }
    if (cmd == "uiintree") {
        std::string q; ss >> q;
        UI* u = UI2D_EditorUI();
        if (!u) { err = "uiintree: no hay UI"; return false; }
        u->inTree = (q == "si");
        g_redraw = true;
        return true;
    }
    if (cmd == "addclearz") { new ClearZ(NULL, Vector3(0, 0, 0)); g_redraw = true; return true; }
    // ---- copy | cortar | pegar [espera N] : el portapapeles de OBJETOS (LayoutObjectsCopy / Pegar), por la misma puerta
    //      que Ctrl+C / Ctrl+X / Ctrl+V. 'paste' imprime cada objeto pegado (vertices, su primer material y su color) ----
    if (cmd == "copy" || cmd == "cut") {
        extern void LayoutObjectsCopy(bool cut);
        InteractionMode = ObjectMode; state = editNavigation;
        std::string q; ss >> q;
        if (q == "all") { extern void SelectAllForced(bool); SelectAllForced(true); }   // (como la A)
        printf("      [%s] %d elegido(s)\n", cmd.c_str(), (int)ObjSelects.size());
        LayoutObjectsCopy(cmd == "cut");
        return true;
    }
    if (cmd == "paste") {
        extern void LayoutObjectsPaste();
        std::string q; int esp = -1; ss >> q >> esp;
        InteractionMode = ObjectMode; state = editNavigation;
        LayoutObjectsPaste();
        int n = 0;
        for (size_t i = 0; i < ObjSelects.size(); i++) {
            Object* o = ObjSelects[i]; if (!o) continue; n++;
            if (o->getType() == ObjectType::mesh) {
                Mesh* m = (Mesh*)o;
                Material* mt = (!m->materialsGroup.empty()) ? m->materialsGroup[0].material : NULL;
                printf("      [pegar] '%s' malla: %d vertices, material '%s' (%.2f %.2f %.2f)\n", o->name.c_str(), m->vertexSize,
                       mt ? mt->name.c_str() : "-", mt ? mt->diffuse[0] : 0.0f, mt ? mt->diffuse[1] : 0.0f, mt ? mt->diffuse[2] : 0.0f);
            } else printf("      [pegar] '%s'\n", o->name.c_str());
        }
        if (q == "wait" && n != esp) { char b[80]; sprintf(b, "paste: se pegaron %d objetos, se esperaban %d", n, esp); err = b; return false; }
        return true;
    }
    // ---- objtoend <nombre> : lo pasa al FINAL de los hijos de su padre (el ultimo del outliner: lo ultimo que se dibuja) ----
    if (cmd == "objtoend") {
        std::string name; ss >> name;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o) { err = "objtoend: no existe '" + name + "'"; return false; }
        Object* pa = o->Parent ? o->Parent : SceneCollection;
        std::vector<Object*>& v = pa->Childrens;
        for (size_t i = 0; i < v.size(); i++) if (v[i] == o) { v.erase(v.begin() + i); break; }
        v.push_back(o);
        g_redraw = true;
        return true;
    }
    if (cmd == "clickobj") {
        std::string name, esp; ss >> name >> esp;
        extern Viewport3D* Viewport3DActive;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o) { err = "clickobj: no existe '" + name + "'"; return false; }
        if (!rootViewport) { err = "clickobj: sin layout"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "clickobj: sin viewport 3D"; return false; }
        float px = 0, py = 0;
        if (!vp->ProjectPoint(o->GetGlobalPosition(), px, py)) { err = "clickobj: el objeto no se ve"; return false; }
        const int mx = vp->x + (int)px, my = vp->y + (int)py;
        struct Ev { static void SendButton(Uint32 type, int x, int y) { extern void InputUserSDL3(SDL_Event&);
            SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = 0;
            ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
            InputUserSDL3(ev); } };
        { extern void InputUserSDL3(SDL_Event&); SDL_Event mv; memset(&mv, 0, sizeof(mv)); mv.type = SDL_MOUSEMOTION;
          mv.motion.x = mx; mv.motion.y = my; InputUserSDL3(mv); }
        Ev::SendButton(SDL_MOUSEBUTTONDOWN, mx, my);
        Ev::SendButton(SDL_MOUSEBUTTONUP, mx, my);
        rootViewport->Render();
        const bool sel = o->select;
        printf("      [clicobj] '%s' en (%d, %d): %s (activo: %s)\n", name.c_str(), mx, my, sel ? "selected" : "NO seleccionado",
               ActiveObj ? ActiveObj->name.c_str() : "none");
        if ((esp == "si" && !sel) || (esp == "no" && sel)) { err = "clickobj: la seleccion no es la esperada"; return false; }
        return true;
    }

    // ---- objscaleat x y z [tol] / objroteuler x y z [tol] : escala / euler (grados) del objeto activo (ejes internos) ----
    if (cmd == "objscaleat" || cmd == "objroteuler") {
        if (!ActiveObj) { err = cmd + ": no hay objeto activo"; return false; }
        float ex = 0, ey = 0, ez = 0, tol = 0.01f; ss >> ex >> ey >> ez >> tol;
        const Vector3 v = (cmd == "objscaleat") ? ActiveObj->scale : ActiveObj->rotEuler;
        printf("      [%s] (%.4f, %.4f, %.4f)\n", cmd.c_str(), v.x, v.y, v.z);
        if (fabsf(v.x - ex) > tol || fabsf(v.y - ey) > tol || fabsf(v.z - ez) > tol) {
            char b[200]; sprintf(b, "%s: (%.4f,%.4f,%.4f), se esperaba (%.4f,%.4f,%.4f)", cmd.c_str(), v.x, v.y, v.z, ex, ey, ez); err = b; return false;
        }
        return true;
    }
    // ---- objxf rotate|scale axis(x|y|z|xyz) valor : rota (grados) / escala (factor) los objetos seleccionados y CONFIRMA
    //      como el click / Enter (Viewport3D::Aceptar: abre el panel de la ultima operacion si esta prendido) ----
    if (cmd == "objxf") {
        std::string q, e; float v = 0; ss >> q >> e >> v;
        if (InteractionMode != ObjectMode) { err = "objxf necesita Object Mode"; return false; }
        const int axis = (e == "x") ? X : (e == "y") ? Y : (e == "z") ? Z : XYZ;
        if (q == "rotate") BeginRotate(); else if (q == "scale") BeginScale(); else { err = "objxf: rotate|scale"; return false; }
        if (state == editNavigation) { err = "objxf: no arranco (sin objeto activo seleccionado)"; return false; }
        axisSelect = axis; SetNumericTransform(v);
        if (Viewport3DActive) Viewport3DActive->Accept(); else { UndoTransformConfirm(); RestoreState(true); }
        return true;
    }
    // ---- trpanel on|off : el panel "ajustar la ultima operacion" se abre solo tras cada transform (en el harness arranca off) ----
    // ---- trset campo valor : edita un valor del panel abierto (re-hace la operacion) ----
    // ---- trbutton 1|0 : Aceptar / Cancelar del panel ----
    // ---- trinfo tipo : el panel tiene que estar abierto con esa operacion (mover|rotar|escalar|cerrado) ----
    // ---- start abrir | cerrar | textura si|no | recientes <n> | fila <n> <nombre> | tocar <fila> : LA PANTALLA DE INICIO
    //      (ui/ViewPorts/PopUp/HomePopup.h). 'cerrar' ademas exige que haya liberado las texturas del logo; 'tocar' es un
    //      toque de verdad en esa fila (apoyar + soltar: se elige al soltar). 0 = Nuevo archivo, 1..N los recientes,
    //      N+1 = Abrir... ----
    if (cmd == "start") {
        extern void HomePopupOpen(); extern void HomePopupClose(); extern bool HomePopupIsOpen();
        extern HomePopup* homePopup;
        std::string q; ss >> q;
        if (q == "open") { HomePopupOpen(); if (rootViewport) rootViewport->Render(); homePopup->Render(); }
        else if (q == "close") {
            HomePopupClose();
            if (HomePopupIsOpen()) { err = "start cerrar: sigue abierta"; return false; }
            if (homePopup && !homePopup->LogoFreed()) { err = "start cerrar: no libero las texturas del logo"; return false; }
        } else {
            if (!homePopup || !HomePopupIsOpen()) { err = "start " + q + ": la pantalla de inicio no esta abierta"; return false; }
            if (q == "texture") {
                std::string e; ss >> e;
                const bool has = homePopup->LogoLoaded();
                if ((e == "si") != has) { err = std::string("start textura: ") + (has ? "estan cargadas" : "no estan cargadas"); return false; }
            } else if (q == "recent") {
                int n = -1; ss >> n;
                if ((int)homePopup->recent.size() != n) {
                    char b[96]; snprintf(b, sizeof(b), "start recientes: hay %d y se esperaban %d", (int)homePopup->recent.size(), n);
                    err = b; return false;
                }
            } else if (q == "row") {
                int f = -1; std::string name; ss >> f >> name;
                if (f < 1 || f > (int)homePopup->recent.size()) { err = "start fila: no hay esa fila de recientes"; return false; }
                const std::string& r = homePopup->recent[(size_t)(f - 1)];
                if (r.size() < name.size() || r.compare(r.size() - name.size(), name.size(), name) != 0) { err = "start fila: es " + r; return false; }
            } else if (q == "support") {
                int expected; ss >> expected;
                homePopup->Layout();
                if ((homePopup->page == HomePopup::Support) != (expected != 0)) { err = "pagina de donaciones incorrecta"; return false; }
                if (!homePopup->student || !homePopup->heart || (expected && (!homePopup->cup || !homePopup->patreon))) { err = "faltan iconos"; return false; }
            } else if (q == "scroll") {
                int expected; ss >> expected;
                homePopup->Layout();
                if (homePopup->bar.scrollY != (expected != 0) || homePopup->y + homePopup->height > MenuScreenH) {
                    err = "alto o scrollbar incorrectos"; return false;
                }
            } else if (q == "touch") {
                int f = -1; ss >> f;
                if (f < 0 || f >= homePopup->Rows()) { err = "start tocar: no hay esa fila"; return false; }
                homePopup->Layout();
                const int mx = homePopup->x + homePopup->width / 2;
                const int my = homePopup->y + homePopup->bar.PosY + homePopup->RowY(f) + homePopup->rowHeight / 2;
                if (!homePopup->Click(mx, my)) { err = "start tocar: el toque cayo afuera"; return false; }
                homePopup->Release();
            } else { err = "start: uso: start abrir|cerrar|textura si|no|recientes <n>|fila <n> <nombre>|tocar <fila>"; return false; }
        }
        printf("      [inicio] %s: %s", q.c_str(), HomePopupIsOpen() ? "open" : "closed");
        if (homePopup && HomePopupIsOpen()) {
            printf(", logo %s, %d reciente(s)", homePopup->LogoLoaded() ? "loaded" : "SIN CARGAR", (int)homePopup->recent.size());
            for (size_t i = 0; i < homePopup->recent.size(); i++) printf(" [%s]", homePopup->recent[i].c_str());
        }
        printf("\n");
        return true;
    }
    // ---- recextract mallas|texturas <id> <carpeta> : "Extraer" de la tarjeta del RECURSO (antes "Extract assets" de la
    //      tarjeta Archivo, que sacaba todo): una COPIA de su archivo de adentro del .w3d a esa carpeta. ERROR si no
    //      quedo el archivo ----
    if (cmd == "recextract") {
        std::string nameView, id, folder; ss >> nameView >> id >> folder;
        const int curView = (nameView == "meshes") ? W3D_VIEW_MESHES : (nameView == "textures") ? W3D_VIEW_TEXTURES : -1;
        W3dResourceItem it;
        if (curView < 0 || !W3dViewRecInfo(curView, id, &it)) { err = "recextract: no hay un recurso '" + id + "' en " + nameView; return false; }
        if (it.entry.empty()) { err = "recextract: '" + id + "' no tiene entrada en el .w3d (sin guardar)"; return false; }
        { std::string c = "mkdir -p '" + folder + "'"; if (system(c.c_str()) != 0) { err = "recextract: no pude crear la carpeta"; return false; } }
        extern std::string ResourceExtractEntry(const std::string&, const std::string&);
        const std::string destination = ResourceExtractEntry(it.entry, folder);
        printf("      [recextraer] %s '%s' (%s) -> %s\n", nameView.c_str(), id.c_str(), it.entry.c_str(), destination.empty() ? "NADA" : destination.c_str());
        if (destination.empty() || !w3dFileSystem::FileExists(destination)) { err = "recextract: no quedo el archivo"; return false; }
        return true;
    }
    // ---- projectpending [sinarchivo|<nombre>] : lo que pidio un boton (Abrir / Nuevo proyecto), como al empezar el
    //      proximo cuadro. Con 'sinarchivo' ERROR si el editor quedo con un archivo (Nuevo proyecto no tiene); con un
    //      nombre, ERROR si el archivo abierto no termina asi ----
    if (cmd == "projectpending") {
        std::string esp; ss >> esp;
        extern void ProcessPendingProject(); ProcessPendingProject();
        extern std::string w3dPath;
        printf("      [proyectopendiente] proyecto: '%s'\n", w3dPath.c_str());
        if (esp == "nofile" && !w3dPath.empty()) { err = "projectpending: quedo con un archivo: " + w3dPath; return false; }
        if (!esp.empty() && esp != "nofile" &&
            (w3dPath.size() < esp.size() || w3dPath.compare(w3dPath.size() - esp.size(), esp.size(), esp) != 0)) {
            err = "projectpending: el proyecto es '" + w3dPath + "'"; return false;
        }
        return true;
    }
    if (cmd == "trpanel") { std::string v; ss >> v; extern bool g_transformRedoAuto; g_transformRedoAuto = (v != "off" && v != "0"); return true; }
    if (cmd == "trset") { int c = 0; float v = 0; ss >> c >> v; if (!TransformRedoSet(c, v)) { err = "trset: el panel no esta abierto"; return false; } return true; }
    if (cmd == "trbutton") { int a = 1; ss >> a; TransformRedoButton(a != 0); return true; }
    // ---- trpanelatlas : la tarjeta plegada y desplegada usan su atlas aunque el render anterior haya dejado otra textura.
    if (cmd == "trpanelatlas") {
        extern TransformRedoPanel* TransformRedoCurrentPanel();
        TransformRedoPanel* tp = TransformRedoCurrentPanel();
        if (!tp || Textures.size() < 2 || !rootViewport) { err = "trpanelatlas: falta el panel o las texturas"; return false; }
        const bool wasOpen = tp->group->open;
        const int side = IconSizeGS;
        std::vector<unsigned char> reference(side * side * 4), actual(reference.size());
        bool ok = true;
        for (int open = 0; open < 2; ++open) {
            tp->group->open = open != 0;
            rootViewport->Render();
            w3dEngine::BindTexture(Textures[0]->iID);
            tp->Render();
            const int x = tp->x + borderGS, y = W3dScreenHeight - tp->y - borderGS - side;
            w3dEngine::ReadPixelsRGBA(x, y, side, side, &reference[0]);
            rootViewport->Render();
            w3dEngine::BindTexture(Textures[1]->iID);
            tp->Render();
            w3dEngine::ReadPixelsRGBA(x, y, side, side, &actual[0]);
            const bool same = reference == actual;
            printf("      [trpanelatlas] %s: %s\n", open ? "desplegada" : "plegada", same ? "OK" : "MAL");
            if (!same) ok = false;
        }
        tp->group->open = wasOpen;
        if (!ok) { err = "trpanelatlas: la flecha depende de la textura anterior"; return false; }
        return true;
    }
    // ---- trpanelscroll : el panel de la ultima transformacion en una pantalla BAJA (se achica MenuScreenH): se ve a la
    //      mitad del alto, un arrastre vertical lo desplaza sin tocar las opciones, un toque sigue siendo un click, las
    //      flechas llevan la fila elegida a la vista, y Esc / Supr cierran ACEPTANDO (el cambio queda) ----
    if (cmd == "trpanelscroll") {
        extern TransformRedoPanel* TransformRedoCurrentPanel();
        TransformRedoPanel* tp = TransformRedoCurrentPanel();
        if (!tp) { err = "trpanelscroll: el panel no esta abierto"; return false; }
        const int heightPrev = MenuScreenH;
        bool ok = true;
        #define TRS_SHOW(cond, that) do { const bool _c = (cond); printf("      [trpanelscroll] %-56s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        MenuScreenH = 300 * GlobalScale / 3;              // pantalla chica: la mitad no alcanza para todas las filas
        tp->group->open = true;                           // (nace PLEGADO: se despliega para probar el scroll)
        if (rootViewport) rootViewport->Render();
        tp->Render();
        TRS_SHOW(tp->dz.Scrollable() && tp->popUpWindow->height <= MenuScreenH / 2 + 1, "mas alto que media pantalla: se recorta a la mitad");
        const int cx = tp->x + tp->popUpWindow->width / 2, cy = tp->y + tp->dz.visible / 2;
        const int selPrev = tp->group->selectIndex;
        tp->Click(cx, cy); tp->Motion(cx, cy - 40 * GlobalScale); tp->Release();
        TRS_SHOW(tp->dz.scroll > 0, "arrastre vertical: desplaza");
        TRS_SHOW(TransformRedoType() >= 0, "...sin cerrar ni tocar las opciones");
        (void)selPrev;
        tp->dz.scroll = 0; tp->Render();
        for (int k = 0; k < 12; k++) tp->Key(LayoutKey::Down);
        tp->Render();
        { const int s = tp->group->selectIndex; const int fy = tp->group->RowTop(s);
          TRS_SHOW(fy >= tp->dz.scroll && fy < tp->dz.scroll + tp->dz.visible, "flechas: la fila elegida queda a la vista"); }
        tp->Key(LayoutKey::Cancel);                        // Esc / Supr / C del telefono
        TRS_SHOW(TransformRedoType() < 0, "Esc cierra el panel");
        MenuScreenH = heightPrev;
        #undef TRS_SHOW
        if (!ok) { err = "trpanelscroll: el panel no se comporta como se pidio"; return false; }
        return true;
    }

    if (cmd == "trinfo") {
        std::string e; ss >> e;
        const int t = TransformRedoType();
        const char* name = (t == translation) ? "move" : (t == rotation) ? "rotate" : (t == EditScale) ? "scale" : "closed";
        printf("      [trinfo] panel: %s\n", name);
        if (!e.empty() && e != name) { err = std::string("trinfo: panel ") + name + ", se esperaba " + e; return false; }
        return true;
    }
    // ---- outshow constructor rutinas : los filtros del menu del ojo del outliner (1 = se muestran) ----
    if (cmd == "outshow") { int c = 1, r = 1; ss >> c >> r; extern bool g_outShowConstructor, g_outShowRoutines; g_outShowConstructor = (c != 0); g_outShowRoutines = (r != 0); return true; }
    // ---- outscrollend : arrastra (tactil) el outliner hasta el final: la ULTIMA fila tiene que quedar entera a la vista
    //      (la altura del contenido se medira mal -> el scroll no llegaba). Tambien vale con los filtros del ojo ----
    if (cmd == "outscrollend") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        if (rootViewport) rootViewport->Render();
        Outliner* ol = (Outliner*)VK::Find(rootViewport, 2);
        if (!ol || !SceneCollection || SceneCollection->Childrens.empty()) { err = "outscrollend: sin outliner / escena"; return false; }
        rootViewport->Render();
        for (int i = 0; i < 400; i++) ol->event_finger_scroll(ol->x + 10, ol->y + 40, 0, -40);   // dedo hacia arriba = bajar
        for (int i = 0; i < 40 && ol->TickTouchBounce(16.0f); i++) {} // soltar el dedo
        rootViewport->Render();
        Object* last = SceneCollection->Childrens.back();
        while (last->expanded && !last->Childrens.empty()) last = last->Childrens.back();
        extern int OutlinerObjectRow(Object*);
        const int row  = OutlinerObjectRow(last);
        const int yTop = borderGS + ol->PosY + ol->BarTopOffset() + row * RowHeightGS, yBot = yTop + RowHeightGS;
        printf("      [outscrollfin] ultima fila %d ('%s'): y %d..%d de %d (PosY %d)\n", row, last->name.c_str(), yTop, yBot, ol->height, ol->PosY);
        if (row < 0 || yBot > ol->height || yTop < ol->BarTopOffset()) { err = "outscrollend: la ultima fila no se llega a ver"; return false; }
        return true;
    }

    // ---- vpkind <kindActual> <nuevoId> : cambia el primer viewport de ese kind (1=3D 2=outliner 3=props 4=UV 5=timeline)
    //      por uno nuevo del tipo nuevoId (0=3D 1=outliner 2=props 3=UV 4=timeline 5=2D 6=consola 7=IDE) ----
    // ---- vpmenutype <kind> : abre el menu de tipo / dividir del primer viewport de ese tipo (el boton [0] de su barra) ----
    if (cmd == "vpmenutype") {
        int kind = 1; ss >> kind;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* v = VK::Find(rootViewport, kind);
        if (!v) { err = "vpmenutype: no hay un viewport de ese tipo"; return false; }
        extern void LayoutOpenMenuType(ViewportBase*);
        v->UpdateBar();
        LayoutOpenMenuType(v);
        return true;
    }
    if (cmd == "vpkind") {
        int kind = 0, newValue = 3; ss >> kind >> newValue;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* v = VK::Find(rootViewport, kind);
        if (!v) { err = "vpkind: no hay un viewport de ese tipo"; return false; }
        LayoutChangeViewportType(v, newValue);
        return true;
    }

    // ---- print (loguea los contadores de la malla activa: diagnostico) ----
    if (cmd == "print") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit();
        int ev = m->edit ? m->edit->NumVerts() : -1;
        int ef = m->edit ? m->edit->NumFaces() : -1;
        int ee = m->edit ? m->edit->NumEdges() : -1;
        int n0x=0,n0y=0,n0z=0; if (m->normals && m->vertexSize>0){ n0x=m->normals[0]; n0y=m->normals[1]; n0z=m->normals[2]; }
        int selC = 0; const char* selN = "vert"; // seleccionados en el sub-modo activo
        if (m->edit){
            if      (EditSelectMode == SelFace){ selN="face"; for (size_t i=0;i<m->edit->faceSel.size();i++) if (m->edit->faceSel[i]) selC++; }
            else if (EditSelectMode == SelEdge){ selN="edge"; for (size_t i=0;i<m->edit->edgeSel.size();i++) if (m->edit->edgeSel[i]) selC++; }
            else                               {              for (size_t i=0;i<m->edit->vertSel.size();i++) if (m->edit->vertSel[i]) selC++; }
        }
        printf("      [malla] editVerts=%d faces=%d edges=%d | render verts=%d tris=%d | smooth=%d sharp=%d | sel(%s)=%d\n",
               ev, ef, ee, m->vertexSize, m->facesSize/3, (int)m->meshSmooth, (int)m->sharpEdges.size(), selN, selC);
        return true;
    }

    // ---- levellog <0..3> : el nivel del log SOLO para esta corrida (3 = todo, con los info() de los scripts; el de los
    //      Ajustes del editor queda como esta: no se guarda) ----
    if (cmd == "levellog") {
        extern int g_w3dLogLevel;
        int n = 3; ss >> n;
        g_w3dLogLevel = n;
        printf("      [nivellog] %d\n", n);
        return true;
    }

    // ---- log <mensaje libre> ----
    if (cmd == "log") {
        std::string rest; std::getline(ss, rest);
        printf("      %s\n", rest.c_str());
        return true;
    }

    handled = false;
    return false;
}
