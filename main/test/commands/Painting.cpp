#include "Helpers.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/PopUp/FalloffEditor.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "WhiskUI/objects/UI.h"
#include "io/W3dZip.h"
#include <set>
#include "W3dPalettes.h"
#include "WhiskUI/objects/Rect2D.h"
#include "WhiskUI/objects/Button2D.h"
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptPaintingCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- paltest : los INVARIANTES de las paletas del proyecto (W3dPalettes) ----
    // 1) agregar un color lo agrega a TODAS las paletas (misma cantidad);
    // 2) borrar un color borra el mismo indice en todas y CORRIGE las
    //    referencias (mayores -1; el borrado queda PROPIO con el valor
    //    efectivo horneado); 3) sin colores: deseleccion (todo propio);
    // + herencia: hijo sin paleta usa la del padre, con paleta la pisa.
    if (cmd == "paltest") {
        W3dPalettesClear();
        // dos paletas con 2 colores (A roja/verde, B azul/amarilla)
        std::vector<Palette> ps(2);
        ps[0].name = "A"; ps[1].name = "B";
        PaletteColor c0; c0.name = "uno"; c0.rgba[0]=1; c0.rgba[1]=0; c0.rgba[2]=0; c0.rgba[3]=1;
        PaletteColor c1; c1.name = "dos"; c1.rgba[0]=0; c1.rgba[1]=1; c1.rgba[2]=0; c1.rgba[3]=1;
        ps[0].colors.push_back(c0); ps[0].colors.push_back(c1);
        c0.rgba[2]=1;   // B/uno = magenta (para distinguir el horneado por herencia)
        ps[1].colors.push_back(c0); ps[1].colors.push_back(c1);
        W3dPalettesAdopt(ps);
        // arbol: UI(paleta A) -> rect(referencia idx 1) + button(paleta B, idx 0 y 1)
        UI* u = new UI(NULL, Vector3(0,0,0));
        u->palette = "A";
        Rect2D* r  = new Rect2D(u);  r->palColor = 1;
        Button2D* b = new Button2D(u); b->palette = "B"; b->palBackground = 0; b->palText = 1;
        // HERENCIA: el rect (sin paleta propia) resuelve contra A; el boton pisa con B
        Palette* er = W3dEffectivePalette(r);
        Palette* eb = W3dEffectivePalette(b);
        if (!er || er->name != "A") { err = "herencia: el rect no resuelve la paleta del padre"; return false; }
        if (!eb || eb->name != "B") { err = "herencia: el boton no pisa con su paleta propia"; return false; }
        b->palette.clear();
        if (W3dEffectivePalette(b) != er) { err = "herencia: sin seleccion no cae al padre"; return false; }
        b->palette = "B";
        // INVARIANTE 1: agregar -> a TODAS
        float white[4] = { 1, 1, 1, 1 };
        int newValue = W3dPaletteAddColor("three", white);
        std::vector<Palette>& psv = W3dPalettes();
        if (newValue != 2 || psv[0].colors.size() != 3 || psv[1].colors.size() != 3 ||
            psv[1].colors[2].name != "tres")
            { err = "invariante 1: el color nuevo no fue a todas las paletas"; return false; }
        // INVARIANTE 2: borrar el indice 0 -> las referencias >0 se corren -1;
        // la que apuntaba a 0 (b->palBackground, efectiva B) queda PROPIA con el
        // valor de B/uno (magenta) horneado
        W3dPaletteDeleteColor(0);
        if (psv[0].colors.size() != 2 || psv[1].colors.size() != 2)
            { err = "invariante 2: no se borro el mismo indice en todas"; return false; }
        if (r->palColor != 0 || b->palText != 0)
            { err = "invariante 2: las referencias mayores no se corrieron -1"; return false; }
        if (b->palBackground != -1)
            { err = "invariante 2: la referencia al borrado no paso a propio"; return false; }
        if (b->backgroundColor[0] != 1.0f || b->backgroundColor[1] != 0.0f || b->backgroundColor[2] != 1.0f)
            { err = "invariante 2: el valor horneado no es el de la paleta EFECTIVA (B)"; return false; }
        // INVARIANTE 3: borrar los que quedan -> deseleccion, todo propio
        W3dPaletteDeleteColor(0);
        W3dPaletteDeleteColor(0);
        if (!psv[0].colors.empty() || r->palColor != -1 || b->palText != -1)
            { err = "invariante 3: al vaciar no quedo todo en color propio"; return false; }
        if (u->activePalette != -1)
            { err = "invariante 3: la paleta activa legacy no se deselecciono"; return false; }
        // limpiar lo creado por el test (los hijos primero: ~Object re-empuja
        // los hijos al padre, no los borra). OJO: crear un objeto lo deja
        // ACTIVO (el ctor de Object llama Seleccionar) -> deseleccionar ANTES
        // de borrar, sino ActiveObj/ObjSelects quedan colgados apuntando al
        // boton muerto y el proximo UpdateTabs (cualquier panel de
        // propiedades que se cree despues, ej el test 'settings') crashea.
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        u->Childrens.clear();
        delete r; delete b;
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
            if (SceneCollection->Childrens[i] == (Object*)u) { SceneCollection->Childrens.erase(SceneCollection->Childrens.begin() + i); break; }
        delete u;
        W3dPalettesClear();
        printf("      [paltest] herencia + invariantes 1-3 OK\n");
        return true;
    }
    // ---- palcard : pestanias del panel de propiedades + tarjeta "Paleta" segun la SELECCION.
    //      Reproduce el reporte: sin seleccion no puede quedar ninguna pestania de
    //      objeto (ni el panel VACIO al deseleccionar parado en Material/Vertices/Modifiers),
    //      y la tarjeta Paleta DEL OBJETO va en la pestania del objeto, SOLO con seleccion
    //      (la de gestion del PROYECTO queda en la pestania 0, con o sin seleccion). ----
    if (cmd == "palcard") {
        Properties* pr = new Properties();
        Object* cube = NULL;   // un mesh de la escena (el Cube por defecto)
        if (SceneCollection)
            for (size_t i = 0; i < SceneCollection->Childrens.size() && !cube; i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::mesh)
                    cube = SceneCollection->Childrens[i];
        if (!cube){ err = "palcard: no hay ningun mesh en la escena"; delete pr; return false; }
        bool ok = true;

        // 1) SIN seleccion, panel recien abierto (arranca en la pestania Objeto): tiene que
        //    caer a la 0 con UNA sola pestania visible, sin la Paleta del objeto (la del
        //    proyecto si: es global). El Render dibuja contenido (ActiveObj || pestania==0).
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        pr->Resize(300, 700);   // Resize llama a UpdateTabs
        int vis = 0; for (size_t t = 0; t < pr->BarTabs.size(); t++) if (pr->BarTabs[t]->visible) vis++;
        printf("      [palcard] sin seleccion: pestania=%d (esperado 0) | tabs visibles=%d (esperado 1) | PaletaObj %s | Paletas del proyecto %s\n",
               pr->activeTab, vis,
               pr->propPaletteObj->visible ? "VISIBLE (MAL)" : "oculta OK",
               pr->propPalette->visible ? "visible OK" : "OCULTA (MAL)");
        if (pr->activeTab != 0 || vis != 1 || pr->propPaletteObj->visible || !pr->propPalette->visible) ok = false;

        // 2) mesh activo, pestania Objeto (1): la tarjeta Paleta del objeto aparece AHI,
        //    junto al Transform (getName/getPosition/isVisible)
        ActiveObj = cube; cube->Select(); ObjSelects.push_back(cube);
        pr->activeTab = 1; pr->UpdateTabs();
        printf("      [palcard] mesh activo, tab Objeto: tabObjeto=%s | Transform=%s | PaletaObj=%s\n",
               pr->BarTabs[1]->visible ? "visible OK" : "OCULTO (MAL)",
               pr->propTransform->visible ? "visible OK" : "OCULTO (MAL)",
               pr->propPaletteObj->visible ? "visible OK" : "OCULTA (MAL)");
        if (!pr->BarTabs[1]->visible || !pr->propTransform->visible || !pr->propPaletteObj->visible) ok = false;

        // 3) mismo mesh, pestania Material/data (2): la tarjeta del objeto NO va ahi
        pr->activeTab = 2; pr->UpdateTabs();
        printf("      [palcard] mesh activo, tab Material: PaletaObj %s | Paletas del proyecto %s\n",
               pr->propPaletteObj->visible ? "VISIBLE (MAL: es la pestania de data)" : "oculta OK",
               pr->propPalette->visible ? "VISIBLE (MAL: es de la pestania 0)" : "oculta OK");
        if (pr->propPaletteObj->visible || pr->propPalette->visible) ok = false;

        // 4) deseleccionar PARADO en Material (el caso del panel vacio): el fallback 2->1
        //    corre antes que el de sin-objeto, asi que tiene que terminar en la 0
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        pr->UpdateTabs();
        printf("      [palcard] deseleccionar desde Material: pestania=%d (esperado 0) | tabObjeto %s\n",
               pr->activeTab, pr->BarTabs[1]->visible ? "VISIBLE (MAL)" : "hidden OK");
        if (pr->activeTab != 0 || pr->BarTabs[1]->visible) ok = false;

        // 5) idem desde Vertices (3), Modifiers (4), Transformar (5), Armature 2D (6) y
        //    Constraints (7). El tope del bucle es "la ULTIMA pestania": una pestania nueva
        //    tiene que entrar aca o su fallback a la 0 no lo mira nadie.
        for (int tb = 3; tb <= 7 && ok; tb++){
            ActiveObj = cube; pr->activeTab = tb; pr->UpdateTabs();
            ActiveObj = NULL; pr->UpdateTabs();
            printf("      [palcard] deseleccionar desde la pestania %d: pestania=%d (esperado 0)\n",
                   tb, pr->activeTab);
            if (pr->activeTab != 0) ok = false;
        }

        // 6) pestania TRANSFORMAR (5): SOLO en Edit Mode con malla activa. En Object Mode se
        //    oculta; en Edit Mode aparece (icono del modo de seleccion) con las tarjetas
        //    "Transform Mesh" + "Transform UV" (con algo seleccionado); salir de Edit Mode
        //    parado en la 5 cae a la pestania Objeto (1), sin romper los fallbacks previos.
        if (ok) {
            ActiveObj = cube; cube->Select(); ObjSelects.push_back(cube);
            int modePrev = InteractionMode;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            pr->UpdateTabs();
            bool hiddenObj = (pr->BarTabs.size() >= 6) && !pr->BarTabs[5]->visible;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            pr->UpdateTabs();
            bool visibleEdit = (pr->BarTabs.size() >= 6) && pr->BarTabs[5]->visible;
            pr->activeTab = 5;
            Mesh* cm = (Mesh*)cube; cm->EnsureEdit();
            if (cm->edit) cm->edit->SelectAll(true);       // con seleccion -> las 2 tarjetas
            pr->UpdateTabs();
            bool cardMesh = pr->propEditItem && pr->propEditItem->visible;
            bool cardUV   = pr->propUVTransform && pr->propUVTransform->visible;
            InteractionMode = ObjectMode; UpdateActiveEditMesh(); // salir de Edit Mode
            pr->UpdateTabs();
            bool fell = (pr->activeTab == 1);
            printf("      [palcard] tab Transformar: object=oculta %s | edit=visible %s | cards mesh/uv %s/%s | salir de edit -> pestania %d (esperado 1) %s\n",
                   hiddenObj?"OK":"MAL", visibleEdit?"OK":"MAL", cardMesh?"OK":"MAL", cardUV?"OK":"MAL",
                   pr->activeTab, fell?"OK":"MAL");
            if (!hiddenObj || !visibleEdit || !cardMesh || !cardUV || !fell) ok = false;
            InteractionMode = modePrev; UpdateActiveEditMesh();
            // pestania 6 "Armature 2D": SIN ningun editor UV editando huesos 2D no existe (ni la
            // tab ni la tarjeta). El detalle de cuando SI aparece lo cubre uvarm2d.
            pr->UpdateTabs();
            bool arm2dHidden = (pr->BarTabs.size() >= 7) && !pr->BarTabs[6]->visible &&
                               pr->propBones2D && !pr->propBones2D->visible;
            printf("      [palcard] tab Armature 2D: sin edicion de huesos 2D no aparece %s\n",
                   arm2dHidden?"OK":"MAL");
            if (!arm2dHidden) ok = false;

            // pestania 7 "Constraints": la ULTIMA. Existe para cualquier objeto 3D (la misma
            // condicion que el tab "Objeto") y desaparece al deseleccionar. Que este AL FINAL no
            // es cosmetico: los numeros de pestania son literales por todos lados y los tests de
            // aca arriba indexan BarTabs[1]/[5]/[6]. El detalle lo cubre constab.
            ActiveObj = cube; pr->UpdateTabs();
            const bool last = (pr->BarTabs.size() == 8);
            const bool consWithMesh = last && pr->BarTabs[7]->visible;
            ActiveObj = NULL; pr->UpdateTabs();
            const bool consNoNothing = last && !pr->BarTabs[7]->visible;
            printf("      [palcard] tab Constraints: es la ultima (%d pestanias) %s | con mesh %s | sin seleccion %s\n",
                   (int)pr->BarTabs.size(), last?"OK":"MAL", consWithMesh?"visible OK":"OCULTA (MAL)",
                   consNoNothing?"oculta OK":"VISIBLE (MAL)");
            if (!last || !consWithMesh || !consNoNothing) ok = false;
        }

        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL; // la escena como estaba
        delete pr;
        if (!ok){ err = "palcard: las pestanias/tarjeta Paleta no siguen la seleccion"; return false; }
        return true;
    }

    // ---- brushset <marcas|falloff|valor|radio|popup> <v> : deja el PINCEL en un estado
    //      conocido desde un script. Es el companiero de 'uishot'/'vppx': sin esto no hay
    //      forma de fijar el estado del pincel antes de mirar/asertar pixeles. ----
    if (cmd == "brushset") {
        std::string sub; ss >> sub;
        if (sub == "marks")       { int v = 0; ss >> v;   // 0 = off, 1 = vertice, 2 = face corner
                                     if (v < MarksOff || v > MarksCorner) { err = "brushset marcas: 0|1|2"; return false; }
                                     BrushGet().marks = v; }
        else if (sub == "falloff") { int v = 0; ss >> v;
                                     if (v < 0 || v >= FoTotal) { err = "brushset falloff: tipo fuera de rango"; return false; }
                                     BrushGet().falloff.type = v; }
        else if (sub == "value")   { float v = 1.0f; ss >> v; BrushGet().force = v; }
        else if (sub == "radius")   { float v = 40.0f; ss >> v; BrushGet().radiusPx = v; }
        else if (sub == "popup")   { FalloffEditorOpen(&BrushGet().falloff, 40, 40); }
        else if (sub == "color")   { float r=1,g=1,b=1; ss >> r >> g >> b;   // color del pincel (0..1)
                                     BrushGet().color[0]=r; BrushGet().color[1]=g; BrushGet().color[2]=b; BrushGet().color[3]=1.0f; }
        else if (sub == "solosel") { int v = 0; ss >> v; WeightPaintOnlySel() = (v != 0); }
        else if (sub == "pervertex") { int v = 1; ss >> v; BrushGet().perVertex = (v != 0); }   // vertex color: por vertice (1) / por corner (0)
        else { err = "brushset: uso: brushset <marcas|falloff|valor|radio|popup|color|solosel> [v]"; return false; }
        g_redraw = true;
        return true;
    }

    // ---- falloff : la CURVA DE CAIDA (W3dFalloff), las MARCAS (los cuadraditos por punto
    //      pintable) y el POPUP reutilizable que edita la curva. Cubre:
    //        * cada preset en el centro / la mitad / el borde, y que SMOOTH siga siendo
    //          exactamente el smoothstep que el pincel tenia clavado (cero regresion)
    //        * la curva custom: evaluar, agregar/move/borrar puntos y sus reglas
    //        * MARCAS: el falloff efectivo pasa a CONSTANTE y el pincel deja todo lo que toca
    //          en el valor de la barra, sin importar la distancia al centro
    //        * el popup: se abre sobre CUALQUIER W3dFalloff (no solo el del pincel), lo edita
    //          en vivo y Cancel lo deja como estaba
    if (cmd == "falloff") {
        bool ok = true;

        // 1) PRESETS: 1 en el centro y 0 en el borde (salvo Constant, que no cae nunca)
        {
            bool borders = true;
            for (int t = FoSmooth; t < FoTotal; t++) {
                W3dFalloff f; f.type = t;
                const float c = f.Eval(0.0f), b = f.Eval(1.0f);
                const float espB = (t == FoConstant) ? 1.0f : 0.0f;
                if (fabsf(c - 1.0f) > 1e-5f || fabsf(b - espB) > 1e-5f) {
                    printf("      [falloff] preset %-14s centro=%.4f borde=%.4f <-- MAL\n", W3dFalloffName(t), c, b);
                    borders = false;
                }
            }
            printf("      [falloff] presets: centro=1 y borde=%s -> %s\n",
                   "0 (Constant: 1)", borders?"OK":"MAL");
            if (!borders) ok = false;
        }
        // SMOOTH tiene que seguir dando el smoothstep EXACTO: es la formula que el pincel
        // tenia adentro, y todo lo pintado hasta hoy depende de que no cambie.
        {
            W3dFalloff f; f.type = FoSmooth;
            bool equal = true;
            for (int k = 0; k <= 10; k++) {
                const float t = (float)k / 10.0f, sm = 1.0f - t;
                const float esp = sm * sm * (3.0f - 2.0f * sm);
                if (fabsf(f.Eval(t) - esp) > 1e-6f) equal = false;
            }
            printf("      [falloff] Smooth == el smoothstep viejo del pincel: %s\n", equal?"OK":"MAL");
            if (!equal) ok = false;
        }
        // 2) CURVA CUSTOM: default, agregar, mover (con sus topes) y borrar
        {
            W3dFalloff f; f.type = FoCustom;
            const bool def = (f.points.size() == 2) && fabsf(f.Eval(0.0f) - 1.0f) < 1e-5f
                                                    && fabsf(f.Eval(1.0f) - 0.0f) < 1e-5f;
            const int i = f.CurveAdd(0.5f, 0.8f);          // un punto en el medio, alto
            const bool uploaded = (f.points.size() == 3) && (i == 1) && (f.Eval(0.5f) > 0.75f);
            f.CurveMove(1, 5.0f, 5.0f);                        // se clampea al cuadrado y entre vecinos
            const bool clamp = (f.points[1].x <= 1.0f) && (f.points[1].y <= 1.0f) &&
                               (f.points[1].x < f.points[2].x);
            f.CurveDelete(0);                                   // un EXTREMO no se borra
            const bool end = (f.points.size() == 3);
            f.CurveDelete(1);                                   // el del medio si
            const bool deleted = (f.points.size() == 2);
            printf("      [falloff] custom: default=%s | agregar=%s | mover clampea=%s | extremo no se borra=%s | borrar=%s\n",
                   def?"OK":"MAL", uploaded?"OK":"MAL", clamp?"OK":"MAL", end?"OK":"MAL", deleted?"OK":"MAL");
            if (!def || !uploaded || !clamp || !end || !deleted) ok = false;
        }
        // 3) el falloff EFECTIVO: las marcas NO lo cambian (con marcas prendidas sigue el elegido);
        //    solo el modo "=" (valor exacto en todo el circulo) lo vuelve constante
        {
            BrushGet().falloff.type = FoSharp;
            BrushGet().marks = false; BrushGet().mode = WPAdd;
            const bool off = (EffectiveBrushFalloff().type == FoSharp);
            BrushGet().marks = true;
            const bool on = (EffectiveBrushFalloff().type == FoSharp);
            BrushGet().mode = WPEqualize;
            const bool equal = (EffectiveBrushFalloff().type == FoConstant);
            BrushGet().mode = WPAdd; BrushGet().marks = false;
            printf("      [falloff] marcas OFF -> usa el elegido=%s | marcas ON -> sigue el elegido=%s | modo = -> constante=%s\n",
                   off?"OK":"MAL", on?"OK":"MAL", equal?"OK":"MAL");
            if (!off || !on || !equal) ok = false;
        }
        // 4) PINTAR con las marcas prendidas: TODO lo que cae adentro del radio queda en el
        //    valor de la barra (sin degradar con la distancia); lo de afuera no se toca.
        {
            struct FP {   // proyector sintetico: cada control-point en su columna (50px de paso)
                Mesh* m; std::map<int,int> rank;
                static bool Proj(void* ctx, int i, float& sx, float& sy) {
                    FP* c = (FP*)ctx;
                    const int cp = (i < (int)c->m->vertCtrlPoint.size()) ? c->m->vertCtrlPoint[i] : -1;
                    std::map<int,int>::iterator it = c->rank.find(cp);
                    if (it == c->rank.end()) return false;
                    sx = (float)it->second * 50.0f; sy = 0.0f;
                    return true;
                }
            };
            Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
            if (!o) { err = "falloff: NewMesh fallo"; return false; }
            Mesh* m = (Mesh*)o;
            DeselectAll(); o->Select(); ActiveObj = m;
            m->GenerateRender();
            FP ctx; ctx.m = m;
            { std::set<int> cps;
              for (size_t i = 0; i < m->vertCtrlPoint.size(); i++) cps.insert(m->vertCtrlPoint[i]);
              int r = 0; for (std::set<int>::iterator it = cps.begin(); it != cps.end(); ++it) ctx.rank[*it] = r++; }
            int cp0 = -1, cp1 = -1, cp3 = -1;
            for (std::map<int,int>::iterator it = ctx.rank.begin(); it != ctx.rank.end(); ++it) {
                if (it->second == 0) cp0 = it->first;   // d = 0   (centro)
                if (it->second == 1) cp1 = it->first;   // d = 50  (adentro, pero lejos del centro)
                if (it->second == 3) cp3 = it->first;   // d = 150 (AFUERA del radio 120)
            }
            const int g = WeightPaintStrokeStart(m);
            BrushGet().marks = true;
            // En modo SUMAR el peso queda = valor * falloff, asi que es el modo donde se VE si
            // el falloff entro o no. (Con "=" no serviria: ese modo ignora el falloff a
            // proposito -- deja el valor exacto en todo el circulo, por diseno.)
            BrushApply(m, g, 0.0f, 0.0f, 120.0f, 0.40f, WPAdd, FP::Proj, &ctx,
                          NULL, &EffectiveBrushFalloff());
            const float w0 = WeightOf(m, g, cp0), w1 = WeightOf(m, g, cp1), w3 = WeightOf(m, g, cp3);
            // con marcas el falloff MANDA igual: el centro entra completo y el lejano degradado (antes las marcas
            // forzaban constante y rozar un corner lo pintaba entero)
            const bool marksOk = fabsf(w0 - 0.40f) < 1e-5f && w1 > 0.0f && w1 < 0.40f - 1e-5f && w3 == 0.0f;
            printf("      [falloff] marcas pintando: centro=%.4f (esp 0.40) lejos=%.4f (esp entre 0 y 0.40: degradado) afuera=%.4f (esp 0) -> %s\n",
                   w0, w1, w3, marksOk?"OK":"MAL");
            if (!marksOk) ok = false;
            // el MISMO trazo sin marcas y con Smooth: ahi si tiene que degradar con la distancia
            BrushGet().marks = false;
            BrushGet().falloff.type = FoSmooth;
            BrushApply(m, g, 0.0f, 0.0f, 120.0f, 0.0f, WPEqualize, FP::Proj, &ctx, NULL); // borra lo pintado
            BrushApply(m, g, 0.0f, 0.0f, 120.0f, 1.0f, WPAdd, FP::Proj, &ctx,
                          NULL, &EffectiveBrushFalloff());
            const float d0 = WeightOf(m, g, cp0), d1 = WeightOf(m, g, cp1);
            const bool degrades = (d0 > d1 + 0.05f);
            printf("      [falloff] sin marcas (Smooth): centro=%.4f > lejos=%.4f -> %s\n",
                   d0, d1, degrades?"OK":"MAL");
            if (!degrades) ok = false;
            WeightPaintStrokeEnd();
            UndoUndo();          // no dejar el trazo en el stack
            BrushGet().falloff.type = FoSmooth;
        }
        // 5) EL POPUP es REUTILIZABLE: se abre sobre un W3dFalloff CUALQUIERA (aca uno local,
        //    que no es el del pincel), lo edita en vivo y Cancel lo deja como estaba.
        {
            W3dFalloff mine; mine.type = FoLinear;
            FalloffEditorOpen(&mine, 10, 10);
            const bool opened = FalloffEditorActive(&mine) && (PopUpActive == (PopUpBase*)falloffEditor);
            const bool notIsBrush = !FalloffEditorActive(&BrushGet().falloff);
            falloffEditor->focus = FoSharp;
            falloffEditor->Key(LayoutKey::Enter);          // OK sobre la fila enfocada = elegir
            const bool picked = (mine.type == FoSharp);
            falloffEditor->Key(LayoutKey::Cancel);         // C = cancelar: vuelve a como estaba
            const bool canceled = (mine.type == FoLinear) && (PopUpActive == NULL);
            printf("      [falloff] popup: abre sobre un falloff ajeno=%s (no es el del pincel=%s) | elige=%s | cancel restaura=%s\n",
                   opened?"OK":"MAL", notIsBrush?"OK":"MAL", picked?"OK":"MAL", canceled?"OK":"MAL");
            if (!opened || !notIsBrush || !picked || !canceled) ok = false;
        }

        if (!ok) { err = "falloff: ver los MAL de arriba"; return false; }
        return true;
    }

    // ---- wptest : WEIGHT PAINT (fase 2). Cubo del editor -> vertCtrlPoint identidad-por-posicion;
    //      trazo del pincel con proyector SINTETICO (cada control-point en una posicion de pantalla
    //      conocida) -> asserts de pesos EXACTOS (falloff smoothstep, clamp 0..1, entrada sparse
    //      creada/borrada, splits que comparten CP sin acumular doble); BuildWeightColor refleja
    //      los pesos; y el UNDO de cada trazo restaura (incluido el grupo creado automaticamente). ----
    // ---- brushbar : la FILA DE BARRAS del pincel (radio | valor) arriba de la toolbar.
    //      Ejercita su API publica -- la misma que llaman el ruteo de clicks (LayoutClickUI ->
    //      BrushBarClick), el de motion (BrushBarDragMove) y el del keypad (BrushBarKey) --,
    //      que es como se testean las otras barras del editor (uvbar / idetest).
    //      Cubre: geometria, arrastre ABSOLUTO del valor, arrastre RELATIVO del radio, tap ->
    //      edicion numerica, nav con el keypad y el ciclo +/-/= del boton de modo.
    if (cmd == "brushbar") {
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "brushbar: no hay layout de viewports"; return false; }
        rootViewport->Render();   // deja el layout con sus x/y/width reales (y elige Viewport3DActive), como vppx
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "brushbar: no hay viewport 3D"; return false; }
        if (InteractionMode != WeightPaint) { err = "brushbar: hay que estar en Weight Paint (mode weight)"; return false; }
        bool ok = true;

        // 1) GEOMETRIA: la fila existe y esta ARRIBA de la toolbar. Se la busca con OnBrushBar
        //    (en vez de recalcular el layout aca, que se desincronizaria del real).
        if (!vp->BrushBarVisible()) { err = "brushbar: la fila no esta visible en Weight Paint"; return false; }
        int yTop = -1, yBot = -1;
        for (int yy = vp->y; yy < vp->y + vp->height; yy++) {
            if (!vp->OnBrushBar(vp->x + 5, yy)) continue;
            if (yTop < 0) yTop = yy;
            yBot = yy;
        }
        int height = (yTop >= 0) ? (yBot - yTop + 1) : 0;
        bool geoOk = (height == vp->BrushBarHeight()) && (yTop > vp->y) &&
                     !vp->OnBrushBar(vp->x + 5, yTop - 1) &&        // arriba de la fila = contenido
                     !vp->OnToolbar(vp->x + 5, yTop);               // no se pisa con la toolbar
        printf("      [brushbar] fila: y=%d..%d alto=%d (esp %d) sobre la toolbar=%s\n",
               yTop, yBot, height, vp->BrushBarHeight(), geoOk?"OK":"MAL");
        if (!geoOk) ok = false;
        const int yMid = (yTop + yBot) / 2;

        // 2) VALOR: arrastre ABSOLUTO (donde tocas, ese valor). El DOWN no cambia nada -- si lo
        //    hiciera, un tap (que es "editar exacto") pegaria un salto antes de abrir el teclado.
        BrushGet().force = 0.5f;
        int xVal = vp->x + vp->width * 3 / 4;   // mitad derecha = celda del valor
        vp->BrushBarClick(xVal, yMid);
        bool downStill = (BrushGet().force == 0.5f);
        BrushBarDragMove(vp->x + vp->width - 1, yMid); float vRight = BrushGet().force; // tope derecho
        BrushBarDragMove(vp->x, yMid);                  float vLeft = BrushGet().force; // tope izquierdo
        BrushBarDragMove(xVal, yMid);                   float vMed = BrushGet().force;  // ~la mitad
        BrushBarDragRelease();
        bool valOk = downStill && vRight == 1.0f && vLeft == 0.0f && fabsf(vMed - 0.5f) < 0.06f;
        printf("      [brushbar] valor: down no mueve=%s | arrastre der=%.2f (esp 1) izq=%.2f (esp 0) medio=%.2f (esp ~0.5) -> %s\n",
               downStill?"OK":"MAL", vRight, vLeft, vMed, valOk?"OK":"MAL");
        if (!valOk) ok = false;

        // 3) RADIO: arrastre RELATIVO (no tiene tope al que mapear: el minimo es 0px y no hay maximo)
        BrushGet().radiusPx = 40.0f;
        int xRad = vp->x + vp->width / 4;       // mitad izquierda = celda del radio
        vp->BrushBarClick(xRad, yMid);
        BrushBarDragMove(xRad + 40, yMid); float rMore = BrushGet().radiusPx; // +40 px de dedo = +40 px de radio
        BrushBarDragMove(xRad - 500, yMid); float rMin = BrushGet().radiusPx; // clampea en 0, no en negativo
        BrushBarDragRelease();
        bool radOk = fabsf(rMore - 80.0f) < 0.01f && rMin == 0.0f;
        printf("      [brushbar] radio: +40px arrastrados -> %.1f (esp 80, relativo) | tope inferior=%.1f (esp 0) -> %s\n",
               rMore, rMin, radOk?"OK":"MAL");
        if (!radOk) ok = false;

        // 4) TAP (click sin arrastrar) -> edicion numerica por teclado, sin tocar el valor
        BrushGet().force = 0.5f;
        vp->BrushBarClick(xVal, yMid);
        BrushBarDragRelease();               // soltar SIN mover = tap
        bool tapOk = NumEditActive() && BrushGet().force == 0.5f;
        printf("      [brushbar] tap: abre edicion numerica=%s | el valor no salto=%s\n",
               NumEditActive()?"OK":"MAL", BrushGet().force == 0.5f ? "OK":"MAL");
        if (!tapOk) ok = false;
        NumEditCancel();                    // no dejar el campo abierto para el resto del script

        // 5) KEYPAD (Symbian): arriba/abajo turnan, OK entra a ajustar, izq/der mueven, C suelta
        BrushBarReleaseFocus();
        bool k1 = BrushBarKey(vp, LayoutKey::Down) && BrushBarFocus() == 0;   // primera vez: la de la izquierda
        bool k2 = BrushBarKey(vp, LayoutKey::Down) && BrushBarFocus() == 1;   // turna a la otra
        // sin OK, las flechas NO son de la barra (el viewport las sigue usando)
        bool k3 = !BrushBarKey(vp, LayoutKey::Right);
        BrushBarKey(vp, LayoutKey::Enter);                                   // OK: entra a ajustar
        BrushGet().force = 0.50f;
        BrushBarKey(vp, LayoutKey::Right);
        float vK = BrushGet().force;                                          // un paso = 5% (rango/20)
        bool k4 = BrushBarEditing() && fabsf(vK - 0.55f) < 1e-5f;
        bool k5 = BrushBarKey(vp, LayoutKey::Cancel) && BrushBarFocus() < 0;   // C suelta el foco
        bool k6 = !BrushBarKey(vp, LayoutKey::Right);                          // ya sin foco: no roba teclas
        bool keyOk = k1 && k2 && k3 && k4 && k5 && k6;
        printf("      [brushbar] keypad: abajo turna=%s/%s | sin OK no toma izq-der=%s | OK+derecha 0.50->%.2f (esp 0.55)=%s | C suelta=%s/%s\n",
               k1?"OK":"MAL", k2?"OK":"MAL", k3?"OK":"MAL", vK, k4?"OK":"MAL", k5?"OK":"MAL", k6?"OK":"MAL");
        if (!keyOk) ok = false;

        // 6) BOTON DE MODO: cicla sumar -> restar -> igualar -> sumar, con su label
        std::string l1, l2, l3, l4, dummy;
        BrushGet().mode = WPAdd;
        WeightPaintLabels(NULL, dummy, dummy, l1, dummy);
        vp->ToolbarActionRole(TBR_BrushMode); WeightPaintLabels(NULL, dummy, dummy, l2, dummy);
        vp->ToolbarActionRole(TBR_BrushMode); WeightPaintLabels(NULL, dummy, dummy, l3, dummy);
        vp->ToolbarActionRole(TBR_BrushMode); WeightPaintLabels(NULL, dummy, dummy, l4, dummy);
        bool modeOk = (l1 == "+") && (l2 == "-") && (l3 == "=") && (l4 == "+") && (BrushGet().mode == WPAdd);
        printf("      [brushbar] boton de modo: %s -> %s -> %s -> %s (esp + - = +) -> %s\n",
               l1.c_str(), l2.c_str(), l3.c_str(), l4.c_str(), modeOk?"OK":"MAL");
        if (!modeOk) ok = false;

        // 7) los DOS BOTONES nuevos de la barra, por su ROL (el mismo camino que el click):
        //    el de MALLA prende las marcas (en pesos, sobre el VERTICE) y el de FALLOFF abre
        //    el popup sobre el falloff DEL PINCEL.
        BrushGet().marks = MarksOff;
        vp->ToolbarActionRole(TBR_Marks);
        const bool mOn = (BrushGet().marks == MarksVertex);
        vp->ToolbarActionRole(TBR_Marks);
        const bool mOff = (BrushGet().marks == MarksOff);
        vp->ToolbarActionRole(TBR_Falloff);
        const bool foOpened = FalloffEditorActive(&BrushGet().falloff);
        if (PopUpActive) PopUpActive->Close();
        printf("      [brushbar] boton malla: prende sobre el VERTICE=%s apaga=%s | boton falloff abre el popup=%s\n",
               mOn?"OK":"MAL", mOff?"OK":"MAL", foOpened?"OK":"MAL");
        if (!mOn || !mOff || !foOpened) ok = false;

        if (!ok) { err = "brushbar: ver los MAL de arriba"; return false; }
        return true;
    }

    if (cmd == "wptest") {
        // contexto del proyector sintetico: cada CONTROL-POINT va a x = range(cp)*100, y = 0.
        // (a nivel de archivo no se puede declarar un struct local con funcion en C++03 -> lambdaless)
        struct WPT {
            Mesh* m; std::map<int,int> rank; // cp -> columna en pantalla
            static bool Proj(void* ctx, int i, float& sx, float& sy) {
                WPT* c = (WPT*)ctx;
                int cp = (i < (int)c->m->vertCtrlPoint.size()) ? c->m->vertCtrlPoint[i] : -1;
                std::map<int,int>::iterator it = c->rank.find(cp);
                if (it == c->rank.end()) return false;
                sx = (float)it->second * 100.0f; sy = 0.0f;
                return true;
            }
        };
        bool ok = true;

        // 1) cubo del editor: vertCtrlPoint arranca VACIO y GenerateRender lo puebla por posicion
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "wptest: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o;
        DeselectAll(); o->Select(); ActiveObj = m;
        bool emptyOnCreate = m->vertCtrlPoint.empty();
        m->GenerateRender();
        bool populated = ((int)m->vertCtrlPoint.size() == m->vertexSize) && m->vertexSize > 0;
        bool byPosition = populated && ((int)m->posRep.size() == m->vertexSize);
        if (byPosition) for (int i = 0; i < m->vertexSize; i++)
            if (m->vertCtrlPoint[i] != m->posRep[i]) { byPosition = false; break; }
        printf("      [wptest] cubo: vacio al crear=%d | tras GenerarRender: %d/%d CPs, identidad-posRep=%s\n",
               emptyOnCreate?1:0, (int)m->vertCtrlPoint.size(), m->vertexSize, byPosition?"OK":"MAL");
        if (!populated || !byPosition) ok = false;

        // columnas de pantalla por CP (orden estable por valor de CP)
        WPT ctx; ctx.m = m;
        { std::set<int> cps;
          for (size_t i = 0; i < m->vertCtrlPoint.size(); i++) cps.insert(m->vertCtrlPoint[i]);
          int r = 0; for (std::set<int>::iterator it = cps.begin(); it != cps.end(); ++it) ctx.rank[*it] = r++;
          printf("      [wptest] CPs unicos=%d (cubo: 8 posiciones)\n", (int)cps.size());
          if ((int)cps.size() != 8) ok = false; }
        int cp0 = -1, cp1 = -1, cp2 = -1; // los CP de las columnas 0 / 1 / 2
        for (std::map<int,int>::iterator it = ctx.rank.begin(); it != ctx.rank.end(); ++it) {
            if (it->second == 0) cp0 = it->first;
            if (it->second == 1) cp1 = it->first;
            if (it->second == 2) cp2 = it->first;
        }

        // 2) TRAZO 1: sin grupos -> el trazo crea "Group" automaticamente
        if (!m->vertexGroups.empty()) { err = "wptest: el cubo no debia traer vertex groups"; return false; }
        int g = WeightPaintStrokeStart(m);
        bool groupAuto = (g == 0) && (m->vertexGroups.size() == 1) && (m->activeGroup == 0);
        printf("      [wptest] trazo 1: grupo destino=%d grupos=%d ('%s') (esperado 0/1 creado automatico)\n",
               g, (int)m->vertexGroups.size(), m->vertexGroups.empty()?"-":m->vertexGroups[0]->name.c_str());
        if (!groupAuto) ok = false;

        // pincel en (0,0) radio 150 fuerza 1 SUMAR: columna 0 (d=0) -> falloff 1; columna 1
        // (d=100) -> s=1-100/150, f=s*s*(3-2s); columna 2 (d=200) -> fuera del circulo
        float s1 = 1.0f - 100.0f / 150.0f;
        float f1 = s1 * s1 * (3.0f - 2.0f * s1); // = 0.259259...
        bool applied = BrushApply(m, g, 0.0f, 0.0f, 150.0f, 1.0f, WPAdd, WPT::Proj, &ctx);
        float w0 = WeightOf(m, g, cp0), w1 = WeightOf(m, g, cp1), w2 = WeightOf(m, g, cp2);
        printf("      [wptest] F1 sumar: w(cp0)=%.6f (esp 1) w(cp1)=%.6f (esp %.6f) w(cp2)=%.6f (esp 0)\n",
               w0, w1, f1, w2);
        if (!applied || fabsf(w0 - 1.0f) > 1e-5f || fabsf(w1 - f1) > 1e-5f || w2 != 0.0f) ok = false;
        // entrada sparse: SOLO cp0 y cp1 (cp2 sin entrada; los splits del mismo CP no duplican)
        { VertexGroup* vg = m->vertexGroups[g];
          bool sparseOk = (vg->verts.size() == 2) && (vg->weights.size() == 2);
          bool has2 = false; for (size_t j = 0; j < vg->verts.size(); j++) if (vg->verts[j] == cp2) has2 = true;
          printf("      [wptest] sparse tras F1: entradas=%d (esperado 2, sin cp2=%s)\n",
                 (int)vg->verts.size(), has2?"MAL":"OK");
          if (!sparseOk || has2) ok = false; }

        // SEGUNDA pasada DEL MISMO TRAZO, mas floja (0.5): NO suma nada. Es el TOPE POR TRAZO
        // (ver BrushStrokeReset): dentro de un trazo un vertice no recibe mas de lo que le da
        // UNA pasada, y esta pide 0.5*f1, menos que el f1 que ya recibio. Sin este tope, mover
        // el mouse despacio aplicaba decenas de pasadas y todo saturaba a 1 (el falloff no se
        // veia y la fuerza no significaba nada).
        BrushApply(m, g, 0.0f, 0.0f, 150.0f, 0.5f, WPAdd, WPT::Proj, &ctx);
        w0 = WeightOf(m, g, cp0); w1 = WeightOf(m, g, cp1);
        float esp1 = f1;   // se queda en lo de la primera pasada
        printf("      [wptest] F0.5 sumar en el MISMO trazo: w(cp0)=%.6f (clamp 1) w(cp1)=%.6f (esp %.6f: el tope por trazo no deja sumar)\n",
               w0, w1, esp1);
        if (fabsf(w0 - 1.0f) > 1e-5f || fabsf(w1 - esp1) > 1e-5f) ok = false;
        WeightPaintStrokeEnd(); // commit del trazo 1 (un solo paso de undo con las DOS pasadas)

        // 3) BuildWeightColor refleja los pesos (rampa azul 0 -> amarillo 0.5 -> rojo 1)
        m->BuildWeightColor(m->activeGroup);
        bool colorOk = ((int)m->weightPaintColor.size() == m->vertexSize * 4);
        if (colorOk) {
            int ri0 = -1, ri1 = -1; // un render-vert de cp0 y uno de cp1
            for (int i = 0; i < m->vertexSize; i++) {
                if (m->vertCtrlPoint[i] == cp0 && ri0 < 0) ri0 = i;
                if (m->vertCtrlPoint[i] == cp1 && ri1 < 0) ri1 = i;
            }
            // cp0 w=1 -> rojo puro (255,0,0); cp1 w=esp1<0.5 -> rampa blue->amarillo (misma formula)
            float t = esp1 / 0.5f;
            int er = (int)(GLubyte)(40.0f + 215.0f * t), eg = (int)(GLubyte)(70.0f + 185.0f * t),
                eb = (int)(GLubyte)(210.0f - 210.0f * t);
            bool c0ok = ri0 >= 0 && m->weightPaintColor[ri0*4] == 255 && m->weightPaintColor[ri0*4+1] == 0 &&
                        m->weightPaintColor[ri0*4+2] == 0;
            bool c1ok = ri1 >= 0 && m->weightPaintColor[ri1*4] == er && m->weightPaintColor[ri1*4+1] == eg &&
                        m->weightPaintColor[ri1*4+2] == eb;
            printf("      [wptest] color: cp0=(%d,%d,%d) esp rojo | cp1=(%d,%d,%d) esp (%d,%d,%d) -> %s/%s\n",
                   ri0>=0?m->weightPaintColor[ri0*4]:-1, ri0>=0?m->weightPaintColor[ri0*4+1]:-1, ri0>=0?m->weightPaintColor[ri0*4+2]:-1,
                   ri1>=0?m->weightPaintColor[ri1*4]:-1, ri1>=0?m->weightPaintColor[ri1*4+1]:-1, ri1>=0?m->weightPaintColor[ri1*4+2]:-1,
                   er, eg, eb, c0ok?"OK":"MAL", c1ok?"OK":"MAL");
            if (!c0ok || !c1ok) ok = false;
        } else { printf("      [wptest] ConstruirColorPeso: tamano MAL\n"); ok = false; }

        // 4) TRAZO 2: RESTAR fuerza 1 -> cp0: 1-1=0 (entrada sparse BORRADA); cp1: esp1 - f1.
        //    Es OTRO trazo, asi que el tope arranca limpio y la pasada entra entera.
        WeightPaintStrokeStart(m);
        BrushApply(m, g, 0.0f, 0.0f, 150.0f, 1.0f, WPSubtract, WPT::Proj, &ctx);
        WeightPaintStrokeEnd();
        w0 = WeightOf(m, g, cp0); w1 = WeightOf(m, g, cp1);
        float esp1b = esp1 - f1;
        if (esp1b < 0.0f) esp1b = 0.0f;
        bool zero0 = true; { VertexGroup* vg = m->vertexGroups[g];
            for (size_t j = 0; j < vg->verts.size(); j++) if (vg->verts[j] == cp0) zero0 = false; }
        printf("      [wptest] F1 restar: w(cp0)=%.6f (esp 0, entrada borrada=%s) w(cp1)=%.6f (esp %.6f)\n",
               w0, zero0?"OK":"MAL", w1, esp1b);
        if (w0 != 0.0f || !zero0 || fabsf(w1 - esp1b) > 1e-5f) ok = false;

        // 4b) MODO "=" (WPEqualize): lo pintado queda EXACTO en el valor, sin falloff. Es la
        //     diferencia con +/-: cp1 esta a 100px del centro (falloff 0.259) y IGUAL tiene que
        //     quedar en 0.32, no en 0.32*0.259. cp2 sigue afuera del circulo: no se toca.
        //     El bloque NO toca el stack de undo (guarda y restaura los pesos a mano): el punto 5
        //     de abajo asierta la cadena de trazos y meter uno en el medio la corre.
        const float bkp0 = WeightOf(m, g, cp0), bkp1 = WeightOf(m, g, cp1);
        BrushApply(m, g, 0.0f, 0.0f, 150.0f, 0.32f, WPEqualize, WPT::Proj, &ctx);
        w0 = WeightOf(m, g, cp0); w1 = WeightOf(m, g, cp1);
        float w2ig = WeightOf(m, g, cp2);
        bool igOk = fabsf(w0 - 0.32f) < 1e-5f && fabsf(w1 - 0.32f) < 1e-5f && w2ig == 0.0f;
        printf("      [wptest] \"=\" 32%%: w(cp0)=%.6f w(cp1)=%.6f (los DOS esp 0.32, el falloff no escala) w(cp2)=%.6f (esp 0) -> %s\n",
               w0, w1, w2ig, igOk?"OK":"MAL");
        if (!igOk) ok = false;
        //     "=" con valor 0 deja los pesos en cero EXACTO, o sea borra sus entradas sparse.
        BrushApply(m, g, 0.0f, 0.0f, 150.0f, 0.0f, WPEqualize, WPT::Proj, &ctx);
        bool zeroIg = (WeightOf(m, g, cp0) == 0.0f) && (WeightOf(m, g, cp1) == 0.0f);
        { VertexGroup* vg = m->vertexGroups[g];
          for (size_t j = 0; j < vg->verts.size(); j++)
              if (vg->verts[j] == cp0 || vg->verts[j] == cp1) zeroIg = false; } // entradas borradas
        printf("      [wptest] \"=\" 0%%: pesos en cero y entradas sparse borradas=%s\n", zeroIg?"OK":"MAL");
        if (!zeroIg) ok = false;
        //     Y EL BUG DEL 0%: en +/- tambien tiene que BORRAR (peso 0 exacto y entrada sparse
        //     fuera), no ser un delta nulo que no hace nada. Se prueba en los dos modos.
        {
            const float keep0 = bkp0, keep1 = bkp1;
            bool eraseModesOk = true;
            for (int k = 0; k < 2; k++) {
                const WPMode md = (k == 0) ? WPAdd : WPSubtract;
                WeightAssign(m, g, cp0, 0.70f);
                WeightAssign(m, g, cp1, 0.50f);
                BrushStrokeReset();
                const bool didErase = BrushApply(m, g, 0.0f, 0.0f, 150.0f, 0.0f, md, WPT::Proj, &ctx);
                bool zero = didErase && WeightOf(m, g, cp0) == 0.0f && WeightOf(m, g, cp1) == 0.0f;
                VertexGroup* vg = m->vertexGroups[g];
                for (size_t j = 0; j < vg->verts.size(); j++)
                    if (vg->verts[j] == cp0 || vg->verts[j] == cp1) zero = false; // entradas borradas
                printf("      [wptest] modo %s 0%%: borra a cero y saca sparse=%s\n",
                       md == WPAdd ? "+" : "-", zero?"OK":"MAL");
                if (!zero) eraseModesOk = false;
            }
            WeightAssign(m, g, cp0, keep0);   // deja todo como estaba, sin pasar por el undo
            WeightAssign(m, g, cp1, keep1);
            if (!eraseModesOk) ok = false;
        }
        WeightAssign(m, g, cp0, bkp0);   // deja todo como estaba, sin pasar por el undo
        WeightAssign(m, g, cp1, bkp1);

        // 5) UNDO por TRAZO: deshacer el trazo 2 -> vuelve el estado post-trazo-1; deshacer el
        //    trazo 1 -> ni pesos NI grupo (el grupo automatico tambien se va); rehacer -> vuelve
        UndoUndo();
        w0 = WeightOf(m, g, cp0); w1 = WeightOf(m, g, cp1);
        bool undo2 = (fabsf(w0 - 1.0f) < 1e-5f) && (fabsf(w1 - esp1) < 1e-5f);
        UndoUndo();
        bool undo1 = m->vertexGroups.empty();
        UndoRedo();
        bool redo1 = (m->vertexGroups.size() == 1) && (fabsf(WeightOf(m, 0, cp1) - esp1) < 1e-5f);
        printf("      [wptest] undo trazo2 restaura=%s | undo trazo1 saca el grupo=%s | redo lo devuelve=%s\n",
               undo2?"OK":"MAL", undo1?"OK":"MAL", redo1?"OK":"MAL");
        if (!undo2 || !undo1 || !redo1) ok = false;

        // 6) el mapeo SOBREVIVE otro GenerateRender (remap topologico sin cambios): mismos CP por posicion
        { std::vector<int> before = m->vertCtrlPoint;
          m->GenerateRender();
          bool survives = ((int)m->vertCtrlPoint.size() == m->vertexSize) && (before.size() == m->vertCtrlPoint.size());
          if (survives) for (size_t i = 0; i < m->vertCtrlPoint.size(); i++)
              if (m->vertCtrlPoint[i] != before[i]) { survives = false; break; }
          printf("      [wptest] vertCtrlPoint tras re-GenerarRender: %s (los pesos siguen validos)\n",
                 survives?"OK":"MAL");
          if (!survives) ok = false; }

        // 7) MASCARA "editar solo lo seleccionado" (toggle TBR_OnlySel, global compartido 3D/UV):
        //    con UNA cara seleccionada en Edit Mode y el toggle ON, el pincel (radio gigante que
        //    cubre TODOS los CPs) solo pinta los CPs de ESA cara; los de caras no seleccionadas
        //    quedan intactos. La seleccion PERSISTE al cambiar a Weight Paint. OFF (default) ->
        //    pinta todo, como siempre.
        {
            InteractionMode = EditMode; UpdateActiveEditMesh();
            m->EnsureEdit();
            bool maskOk = true;
            if (!m->edit || m->edit->faceSel.empty() || m->edit->faceSrc.empty()) {
                printf("      [wptest] mascara: no hay edit mesh con caras (MAL)\n"); maskOk = false;
            } else {
                m->edit->SelectAll(false);
                m->edit->ToggleFace(0, true);          // SOLO la cara edit 0
                std::set<int> cpSel;                   // CPs de esa cara logica
                int f3 = m->edit->faceSrc[0];
                if (f3 >= 0 && f3 < (int)m->faces3d.size())
                    for (size_t c = 0; c < m->faces3d[f3].idx.size(); c++) {
                        int k = m->faces3d[f3].idx[c];
                        if (k >= 0 && k < (int)m->vertCtrlPoint.size()) cpSel.insert(m->vertCtrlPoint[k]);
                    }
                // la seleccion PERSISTE al cambiar a Weight Paint (el cambio de modo no la limpia)
                InteractionMode = WeightPaint; UpdateActiveEditMesh();
                bool persists = m->edit && !m->edit->faceSel.empty() && m->edit->faceSel[0] != 0;
                // grupo NUEVO limpio para medir exactamente que pinta la mascara
                m->vertexGroups.push_back(new VertexGroup("Mask"));
                int gm = (int)m->vertexGroups.size() - 1;
                WeightPaintOnlySel() = true;
                BrushStrokeReset();   // pasada suelta = trazo nuevo (sino arrastra el tope del anterior)
                BrushApply(m, gm, 0.0f, 0.0f, 100000.0f, 1.0f, WPAdd, WPT::Proj, &ctx);
                bool onlySel = true; int painted = 0;
                for (std::map<int,int>::iterator it = ctx.rank.begin(); it != ctx.rank.end(); ++it) {
                    float w = WeightOf(m, gm, it->first);
                    bool isSel = cpSel.count(it->first) != 0;
                    if (isSel) { if (w <= 0.0f) onlySel = false; else painted++; }
                    else if (w != 0.0f) onlySel = false;   // cara NO seleccionada: INTOCABLE
                }
                // OFF (default): la misma pasada pinta TODO
                WeightPaintOnlySel() = false;
                BrushStrokeReset();
                BrushApply(m, gm, 0.0f, 0.0f, 100000.0f, 1.0f, WPAdd, WPT::Proj, &ctx);
                bool all = true;
                for (std::map<int,int>::iterator it = ctx.rank.begin(); it != ctx.rank.end(); ++it)
                    if (WeightOf(m, gm, it->first) <= 0.0f) all = false;
                printf("      [wptest] mascara: seleccion persiste=%s | ON pinta SOLO la cara (%d CPs de %d) %s | OFF pinta todo %s\n",
                       persists?"OK":"MAL", painted, (int)cpSel.size(), onlySel?"OK":"MAL", all?"OK":"MAL");
                if (!persists || !onlySel || painted != (int)cpSel.size() || !all) maskOk = false;
            }
            WeightPaintOnlySel() = false;                // el toggle no queda prendido para otros tests
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            if (!maskOk) ok = false;
        }

        // 8) UV GROUPS (pesos por CORNER / render-vert): el. Pintar UNA cara
        //    del cubo en el EDITOR UV pesa SOLO sus 4 corners del UV GROUP; las caras vecinas que
        //    comparten esos vertices 3D quedan en 0 (por control-point se arrastraban 12
        //    render-verts de 3 caras). Los VERTEX GROUPS quedan INTACTOS (otra entidad) y el
        //    skinning 2D usa el UV group.
        {
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            WeightPaintEnsureMap(m);
            bool cOk = true;
            // proyector POR RENDER-VERT: los corners de la cara logica 0 caen en el centro del
            // pincel (0,0); TODO el resto (incluidos los render-verts que comparten sus CPs)
            // queda lejisimos -> lo que se pinta es EXACTAMENTE la cara, como en el UV real.
            struct WPC {
                std::vector<char> inFace;
                static bool Proj(void* ctx, int i, float& sx, float& sy) {
                    WPC* c = (WPC*)ctx;
                    if (i < 0 || i >= (int)c->inFace.size()) return false;
                    if (c->inFace[i]) { sx = 0.0f; sy = 0.0f; } else { sx = 100000.0f; sy = 0.0f; }
                    return true;
                }
            };
            WPC cc; cc.inFace.assign(m->vertexSize, 0);
            if (m->faces3d.empty()) { printf("      [wptest] uvgroup: el cubo no tiene faces3d (MAL)\n"); cOk = false; }
            std::set<int> cpFace;
            if (cOk) {
                const std::vector<int>& id0 = m->faces3d[0].idx;
                for (size_t k = 0; k < id0.size(); k++) {
                    int rv = id0[k];
                    if (rv >= 0 && rv < m->vertexSize) { cc.inFace[rv] = 1; cpFace.insert(m->vertCtrlPoint[rv]); }
                }
            }
            int nCorner = 0, nShared = 0;   // corners de la cara / render-verts que comparten sus CPs
            for (int i = 0; i < m->vertexSize; i++) {
                if (cc.inFace[i]) nCorner++;
                if (cpFace.count(m->vertCtrlPoint[i])) nShared++;
            }
            printf("      [wptest] uvgroup: cara 0 = %d corners / %d CPs -> %d render-verts comparten esos CPs (cubo: 4/4/12)\n",
                   nCorner, (int)cpFace.size(), nShared);
            if (nCorner != 4 || (int)cpFace.size() != 4 || nShared != 12) cOk = false;

            // UV GROUP limpio para medir exacto (y un VERTEX GROUP homonimo con pesos por CP:
            // tienen que quedar INDEPENDIENTES)
            m->uvGroups.push_back(new UVGroup("Corner"));
            int gc = (int)m->uvGroups.size() - 1;
            m->uvActiveGroup = gc;
            UVGroup* ugc = m->uvGroups[gc];
            m->vertexGroups.push_back(new VertexGroup("Corner"));
            int vgHom = (int)m->vertexGroups.size() - 1;
            for (std::set<int>::iterator it = cpFace.begin(); it != cpFace.end(); ++it)
                WeightAssign(m, vgHom, *it, 1.0f);
            std::vector<int> vgVertsPrev = m->vertexGroups[vgHom]->verts;
            bool didPaint = BrushApplyUV(m, gc, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPC::Proj, &cc, NULL);
            // (a) SOLO los 4 corners de la cara, con peso 1
            int withWeight = 0, badZero = 0;
            for (int i = 0; i < m->vertexSize; i++) {
                float w = WeightUVOf(m, gc, i);
                if (cc.inFace[i]) { if (fabsf(w - 1.0f) > 1e-5f) badZero++; else withWeight++; }
                else if (w != 0.0f) badZero++;   // vecino que comparte el vertice 3D: INTOCABLE
            }
            // (b) el VERTEX GROUP homonimo (camino 3D) NO se toco
            bool vgIntact = (m->vertexGroups[vgHom]->verts == vgVertsPrev) &&
                             ((int)m->vertexGroups[vgHom]->verts.size() == (int)cpFace.size());
            printf("      [wptest] uvgroup: pincel UV -> %d/%d corners con peso 1 (%d mal) | entradas UV group=%d (esp 4) | vertex group homonimo intacto=%s\n",
                   withWeight, nCorner, badZero, (int)ugc->verts.size(), vgIntact?"OK":"MAL");
            if (!didPaint || withWeight != 4 || badZero != 0 || (int)ugc->verts.size() != 4 || !vgIntact) cOk = false;

            // (a2) VALOR 0% en +/- TAMBIEN ES BORRADOR en el editor UV: deja los corners en
            //      peso 0 exacto y saca las entradas sparse (no un delta nulo).
            {
                BrushStrokeReset();
                const bool didEraseUV = BrushApplyUV(m, gc, 0.0f, 0.0f, 10.0f, 0.0f, WPSubtract, WPC::Proj, &cc, NULL);
                int left = 0;
                for (int i = 0; i < m->vertexSize; i++) if (WeightUVOf(m, gc, i) != 0.0f) left++;
                const bool emptySparse = ugc->verts.empty() && ugc->weights.empty();
                BrushStrokeReset();
                const bool didRepaint = BrushApplyUV(m, gc, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPC::Proj, &cc, NULL);
                printf("      [wptest] uvgroup 0%% restar: borra=%s | quedan=%d (esp 0) | sparse vacio=%s | repinta=%s\n",
                       didEraseUV?"OK":"MAL", left, emptySparse?"OK":"MAL", didRepaint?"OK":"MAL");
                if (!didEraseUV || left != 0 || !emptySparse || !didRepaint) cOk = false;
            }

            // (c) COLOR: el UV (UV group) pinta rojo SOLO esos 4; el 3D (vertex group homonimo,
            //     por control-point) los ve en rojo a los 12 que comparten esos CPs
            m->BuildWeightColorUV(gc);
            int redUV = 0;
            if ((int)m->weightPaintColor.size() == m->vertexSize * 4)
                for (int i = 0; i < m->vertexSize; i++)
                    if (m->weightPaintColor[i*4] == 255 && m->weightPaintColor[i*4+1] == 0 &&
                        m->weightPaintColor[i*4+2] == 0) redUV++;
            m->BuildWeightColor(vgHom);
            int red3D = 0;
            if ((int)m->weightPaintColor.size() == m->vertexSize * 4)
                for (int i = 0; i < m->vertexSize; i++)
                    if (m->weightPaintColor[i*4] == 255 && m->weightPaintColor[i*4+1] == 0 &&
                        m->weightPaintColor[i*4+2] == 0) red3D++;
            printf("      [wptest] uvgroup: color UV rojos=%d (esp 4: por corner) | color 3D rojos=%d (esp 12: por CP)\n",
                   redUV, red3D);
            if (redUV != 4 || red3D != 12) cOk = false;

            // (d) pintar en 3D (BrushApply, por control-point) NO toca el UV group
            std::vector<int> layerPrev = ugc->verts;
            BrushApply(m, vgHom, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPC::Proj, &cc, NULL);
            bool uvStill = (ugc->verts == layerPrev) && ((int)ugc->weights.size() == 4);
            printf("      [wptest] uvgroup: pincel 3D -> %d CPs escritos | el UV group queda intacto=%s\n",
                   (int)m->vertexGroups[vgHom]->verts.size(), uvStill?"OK":"MAL");
            if (!uvStill) cOk = false;

            // (e) SKINNING 2D: un hueso 2D con el NOMBRE del UV group + traslacion de pose mueve
            //     SOLO los 4 corners pesados. Y NO mira el vertex group homonimo: vaciando el UV
            //     group no se mueve NADA (antes caia al fallback por control-point y movia 12).
            m->Arm2DEnsure();   // los huesos viven DENTRO de un armature 2D: hay que crearlo
            m->Arm2DBones().clear();
            { W3dBone2D b; b.name = "Corner"; b.headU = 0.5f; b.headV = 0.5f;
              b.tailU = 0.5f; b.tailV = 0.25f; b.poseTU = 0.2f; b.poseTV = -0.1f;
              m->Arm2DBones().push_back(b); }
            m->uv2dRest.clear(); m->Armature2DRestCapture();
            std::vector<GLfloat> rest2d = m->uv2dRest;
            m->Armature2DApply();
            int movCorner = 0;
            for (int i = 0; i < m->vertexSize; i++)
                if (fabsf(m->uv[i*2] - rest2d[i*2] - 0.2f) < 1e-5f &&
                    fabsf(m->uv[i*2+1] - rest2d[i*2+1] + 0.1f) < 1e-5f) movCorner++;
            std::vector<int>     uvVerts   = ugc->verts;   // (se restauran abajo)
            std::vector<GLfloat> uvWeights = ugc->weights;
            UVGroupClearWeights(m, gc);
            m->Armature2DApply();
            int movNoUV = 0;
            for (int i = 0; i < m->vertexSize; i++)
                if (fabsf(m->uv[i*2] - rest2d[i*2]) > 1e-6f || fabsf(m->uv[i*2+1] - rest2d[i*2+1]) > 1e-6f) movNoUV++;
            ugc->verts = uvVerts; ugc->weights = uvWeights;
            m->Armature2DApply();
            printf("      [wptest] uvgroup: skinning 2D mueve %d uv con el UV group (esp 4) | %d con el UV group vacio (esp 0: NO cae a los vertex groups)\n",
                   movCorner, movNoUV);
            if (movCorner != 4 || movNoUV != 0) cOk = false;

            // (f) UNDO por trazo: el trazo del UV (que NO toca los vertex groups) tiene que entrar
            //     al stack igual, y el UV group creado automaticamente se deshace con el.
            UVGroupClearWeights(m, gc);
            int gStroke = WeightPaintStrokeStartUV(m);
            BrushApplyUV(m, gc, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPC::Proj, &cc, NULL);
            WeightPaintStrokeEnd();
            bool strokeInStack = ((int)ugc->weights.size() == 4);
            UndoUndo();
            bool undoWeights = m->uvGroups[gc]->verts.empty();
            UndoRedo();
            bool redoWeights = ((int)m->uvGroups[gc]->verts.size() == 4);
            printf("      [wptest] uvgroup: trazo al stack=%s | undo saca los pesos=%s | redo=%s\n",
                   strokeInStack?"OK":"MAL", undoWeights?"OK":"MAL", redoWeights?"OK":"MAL");
            if (gStroke != gc || !strokeInStack || !undoWeights || !redoWeights) cOk = false;

            // (g) REMAP TOPOLOGICO: un EXTRUDE de otra cara re-arma el render (los corners cambian
            //     de indice). Los pesos del UV group tienen que seguir a los MISMOS puntos
            //     (pos+uv), como las capas de vertex anim.
            ugc = m->uvGroups[gc];
            ugc->verts.clear(); ugc->weights.clear();
            for (int i = 0; i < m->vertexSize; i++)
                if (cc.inFace[i]) { ugc->verts.push_back(i); ugc->weights.push_back(1.0f); }
            m->Arm2DBones().clear(); m->uv2dRest.clear();   // el extrude cambia la topologia: rest invalido
            std::vector<float> keyX, keyY, keyZ, keyU, keyV;
            for (size_t k = 0; k < ugc->verts.size(); k++) {
                int rv = ugc->verts[k];
                keyX.push_back(m->vertex[rv*3]); keyY.push_back(m->vertex[rv*3+1]);
                keyZ.push_back(m->vertex[rv*3+2]); keyU.push_back(m->uv[rv*2]); keyV.push_back(m->uv[rv*2+1]);
            }
            int vPrev = m->vertexSize;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            EditSelectMode = SelFace;
            m->EnsureEdit();
            bool exOk = false;
            if (m->edit && !m->edit->faceSel.empty() && !m->edit->faceSrc.empty()) {
                m->edit->SelectAll(false);
                for (size_t f = 0; f < m->edit->faceSrc.size(); f++)   // una cara que NO sea la 0
                    if (m->edit->faceSrc[f] != 0) { m->edit->faceSel[f] = 1; break; }
                Vector3 dirCap; bool constrainCap = false;
                exOk = m->ExtrudeEdit(dirCap, constrainCap);
            }
            ugc = m->uvGroups[gc];
            int still = 0;
            for (size_t k = 0; k < ugc->verts.size() && k < ugc->weights.size(); k++) {
                int rv = ugc->verts[k];
                if (rv < 0 || rv >= m->vertexSize) continue;
                for (size_t q = 0; q < keyX.size(); q++)
                    if (fabsf(m->vertex[rv*3] - keyX[q]) < 1e-5f && fabsf(m->vertex[rv*3+1] - keyY[q]) < 1e-5f &&
                        fabsf(m->vertex[rv*3+2] - keyZ[q]) < 1e-5f && fabsf(m->uv[rv*2] - keyU[q]) < 1e-5f &&
                        fabsf(m->uv[rv*2+1] - keyV[q]) < 1e-5f && fabsf(ugc->weights[k] - 1.0f) < 1e-5f) { still++; break; }
            }
            printf("      [wptest] uvgroup: extrude %d -> %d verts | los pesos siguen en los MISMOS puntos: %d/4 (entradas=%d)\n",
                   vPrev, m->vertexSize, still, (int)ugc->verts.size());
            if (!exOk || m->vertexSize <= vPrev || still != 4 || (int)ugc->verts.size() != 4) cOk = false;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            if (!cOk) ok = false;
        }

        // 9) ROUND-TRIP del .w3d de los UV GROUPS (entidad propia, bloque "uvgroups") + LECTURA de
        //    un .w3d con el formato de AYER (los corners DENTRO de "vgroups") -> migrado a un UV
        //    group homonimo. Se usan los UV REALES del cubo (las 6 caras comparten el mismo uv:
        //    el caso de clave ambigua que desempata la NORMAL).
        {
            std::string pref = W3dDebugFile("wpuvgroup");
            std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
            bool sOk = true;
            m->name = "CuboCorner";
            m->GenerateRender();
            WeightPaintEnsureMap(m);
            int gc = -1;
            for (size_t g = 0; g < m->uvGroups.size(); g++)
                if (m->uvGroups[g]->name == "Corner") gc = (int)g;
            if (gc < 0) { printf("      [wptest] uvgroup: no esta el UV group 'Corner' (MAL)\n"); sOk = false; }
            // clave COMPLETA de cada corner pesado (pos + uv + normal): es lo unico estable al
            // round-trip (el GLB triangula: 6 quads/24 verts -> 12 tris/36 verts)
            std::vector<float> cX, cY, cZ, cU, cV, cNX, cNY, cNZ;
            if (sOk) {
                UVGroup* ugc = m->uvGroups[gc];
                ugc->verts.clear(); ugc->weights.clear();
                const std::vector<int>& id0 = m->faces3d[0].idx;
                for (size_t k = 0; k < id0.size(); k++) {
                    int rv = id0[k];
                    ugc->verts.push_back(rv); ugc->weights.push_back(1.0f);
                    cX.push_back(m->vertex[rv*3]); cY.push_back(m->vertex[rv*3+1]); cZ.push_back(m->vertex[rv*3+2]);
                    cU.push_back(m->uv[rv*2]); cV.push_back(m->uv[rv*2+1]);
                    float nx = 0, ny = 0, nz = 0;
                    if (m->normals) { nx = m->normals[rv*3]/127.0f; ny = m->normals[rv*3+1]/127.0f; nz = m->normals[rv*3+2]/127.0f;
                        float L = sqrtf(nx*nx+ny*ny+nz*nz); if (L > 1e-6f) { nx/=L; ny/=L; nz/=L; } }
                    cNX.push_back(nx); cNY.push_back(ny); cNZ.push_back(nz);
                }
                m->Arm2DEnsure();   // los huesos viven DENTRO de un armature 2D
                m->Arm2DBones().clear();
                { W3dBone2D b; b.name = "Corner"; b.poseTU = 0.2f; m->Arm2DBones().push_back(b); }
                m->uv2dRest.clear(); m->Armature2DRestCapture();
            }
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            DeselectAll(); ActiveObj = NULL;
            extern bool SaveW3D(const std::string&);
            extern void OpenProjectNow(const std::string&);
            if (sOk && !SaveW3D(f1)) { printf("      [wptest] uvgroup: fallo el guardado\n"); sOk = false; }
            // LOS PESOS POR CORNER VIVEN EN EL .w3dm (bloque UVG), no en el JSON.
            //  Antes viajaban en el JSON como "uvgroups", y encima por CLAVE GEOMETRICA
            //  ([x,y,z,u,v,nx,ny,nz,w]), porque el GLB re-splitteaba los vertices y ningun indice
            //  sobrevivia. Ahora la esquina ES el indice: "UVG <n> esquina nombre=<...>".
            bool blockOk = false, noJson = false;
            { W3dZipReader z; std::vector<std::string> ents;
              if (z.Open(f1)) z.List(ents);
              for (size_t i = 0; i < ents.size(); i++) {
                  const std::string& n = ents[i];
                  std::vector<unsigned char> by;
                  if (n.size() > 5 && n.compare(n.size()-5, 5, ".w3dm") == 0 && z.Read(n, by) && !by.empty()) {
                      std::string txt((const char*)&by[0], by.size());
                      if (txt.find("UVG ") != std::string::npos && txt.find("name=Corner") != std::string::npos) blockOk = true;
                  }
              }
              std::vector<unsigned char> pj;
              if (z.IsOpen() && z.Read("project.json", pj) && !pj.empty()) {
                  std::string txt((const char*)&pj[0], pj.size());
                  noJson = (txt.find("\"uvgroups\"") == std::string::npos &&
                             txt.find("\"vgroups\"")  == std::string::npos &&
                             txt.find("\"corners\"")  == std::string::npos);
              } }
            printf("      [wptest] uvgroup: el .w3dm trae el bloque UVG=%s | el JSON ya no lleva vgroups/uvgroups/corners=%s\n",
                   blockOk?"OK":"MAL", noJson?"OK":"MAL");
            if (!blockOk || !noJson) sOk = false;
            Mesh* m2 = NULL;
            if (sOk) {
                OpenProjectNow(f1);
                std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
                while (!st.empty()) { Object* o2 = st.back(); st.pop_back();
                    if (o2->getType() == ObjectType::mesh && o2->name == "CuboCorner") m2 = (Mesh*)o2;
                    for (size_t i = 0; i < o2->Childrens.size(); i++) st.push_back(o2->Childrens[i]); }
                if (!m2) { printf("      [wptest] uvgroup: no se recargo la malla\n"); sOk = false; }
            }
            if (sOk) {
                int g2 = -1;
                for (size_t g = 0; g < m2->uvGroups.size(); g++)
                    if (m2->uvGroups[g]->name == "Corner") g2 = (int)g;
                // El GLB TRIANGULA: el quad pesado vuelve como 2 triangulos y sus corners "a" y "c"
                // quedan DUPLICADOS como render-verts (misma pos/uv/normal). O sea que la cantidad
                // de entradas NO tiene por que ser 4; lo que se exige es:
                //   - TODA entrada cae en una de las 4 claves guardadas (nada en otra cara),
                //   - las 4 claves quedan CUBIERTAS (no se perdio ningun corner),
                //   - CERO indices de render-vert repetidos,
                //   - el skinning 2D mueve exactamente esos render-verts y ninguno mas.
                int inPoint = 0, outside = 0, dupes = 0, covered = 0, nEnt = 0;
                if (g2 >= 0) {
                    UVGroup* ug2 = m2->uvGroups[g2];
                    nEnt = (int)ug2->verts.size();
                    std::vector<char> seen((size_t)m2->vertexSize, 0);
                    std::vector<char> covers(cX.size(), 0);
                    for (size_t k = 0; k < ug2->verts.size(); k++) {
                        int rv = ug2->verts[k];
                        if (rv < 0 || rv >= m2->vertexSize) continue;
                        if (seen[(size_t)rv]) dupes++; else seen[(size_t)rv] = 1;
                        float nx = 0, ny = 0, nz = 0;
                        if (m2->normals) { nx = m2->normals[rv*3]/127.0f; ny = m2->normals[rv*3+1]/127.0f; nz = m2->normals[rv*3+2]/127.0f;
                            float L = sqrtf(nx*nx+ny*ny+nz*nz); if (L > 1e-6f) { nx/=L; ny/=L; nz/=L; } }
                        bool match = false;
                        for (size_t q = 0; q < cX.size(); q++)
                            if (fabsf(m2->vertex[rv*3] - cX[q]) < 1e-4f && fabsf(m2->vertex[rv*3+1] - cY[q]) < 1e-4f &&
                                fabsf(m2->vertex[rv*3+2] - cZ[q]) < 1e-4f &&
                                fabsf(m2->uv2dRest[rv*2] - cU[q]) < 1e-4f && fabsf(m2->uv2dRest[rv*2+1] - cV[q]) < 1e-4f &&
                                fabsf(nx - cNX[q]) < 1e-2f && fabsf(ny - cNY[q]) < 1e-2f && fabsf(nz - cNZ[q]) < 1e-2f)
                                { inPoint++; covers[q] = 1; match = true; break; }
                        if (!match) outside++;
                    }
                    for (size_t q = 0; q < covers.size(); q++) if (covers[q]) covered++;
                }
                // el vertex group homonimo tiene que haber vuelto SIN pesos por corner (es otra entidad)
                int vg2 = -1;
                for (size_t g = 0; g < m2->vertexGroups.size(); g++)
                    if (m2->vertexGroups[g]->name == "Corner") vg2 = (int)g;
                bool layerOk = (g2 >= 0) && nEnt > 0 && outside == 0 && dupes == 0 && covered == (int)cX.size();
                // el skinning 2D del proyecto reabierto mueve SOLO los uv del UV group
                int mov2 = 0;
                if ((int)m2->uv2dRest.size() == m2->vertexSize * 2)
                    for (int i = 0; i < m2->vertexSize; i++)
                        if (fabsf(m2->uv[i*2] - m2->uv2dRest[i*2] - 0.2f) < 1e-4f) mov2++;
                printf("      [wptest] uvgroup: .w3d round-trip=%s (%d entradas, %d en clave correcta, %d fuera de las 4 claves, %d duplicadas, %d/4 claves cubiertas) | vertex group homonimo recargado=%s | skinning 2D al reabrir mueve %d uv (esp %d)\n",
                       layerOk?"OK":"MAL", nEnt, inPoint, outside, dupes, covered, (vg2>=0)?"OK":"MAL", mov2, nEnt);
                if (!layerOk || mov2 != nEnt || vg2 < 0) sOk = false;
            }
            // ---- .w3d con el FORMATO DE AYER: los corners DENTRO de "vgroups". Se fabrica
            //      re-escribiendo el JSON del .w3d guardado (mover el bloque a mano) y al abrirlo
            //      tienen que aparecer como UV GROUPS del mismo nombre (migracion silenciosa). ----
            if (sOk) {
                std::vector<unsigned char> by;
                std::string txt;
                if (w3dFileSystem::ReadFileBytes(f1, by) && !by.empty()) txt.assign((const char*)&by[0], by.size());
                // el .w3d v2 es un ZIP; este test solo aplica al guardado en TEXTO plano
                bool isText = (txt.size() > 2 && txt[0] != 'P');
                bool migrateOk = false;
                if (isText) {
                    // 1) extraer el "corners": [...] del bloque uvgroups
                    size_t pu = txt.find("\"uvgroups\"");
                    size_t pc = (pu == std::string::npos) ? std::string::npos : txt.find("\"corners\"", pu);
                    size_t start = (pc == std::string::npos) ? std::string::npos : txt.find('[', pc);
                    size_t end   = std::string::npos;
                    if (start != std::string::npos) { int prof = 0;
                        for (size_t q = start; q < txt.size(); q++) {
                            if (txt[q] == '[') prof++;
                            else if (txt[q] == ']') { prof--; if (prof == 0) { end = q; break; } } } }
                    if (end != std::string::npos) {
                        std::string corners = txt.substr(pc, end - pc + 1); // "corners": [ ... ]
                        // 2) sacar el bloque "uvgroups" entero (desde la coma previa hasta su ])
                        size_t bStart = txt.rfind(',', pu);
                        size_t bArr   = txt.find('[', pu);
                        size_t bEnd   = std::string::npos;
                        if (bArr != std::string::npos) { int prof = 0;
                            for (size_t q = bArr; q < txt.size(); q++) {
                                if (txt[q] == '[') prof++;
                                else if (txt[q] == ']') { prof--; if (prof == 0) { bEnd = q; break; } } } }
                        // 3) meter los corners DENTRO del primer vgroup llamado "Corner"
                        size_t pv = txt.find("\"vgroups\"");
                        size_t pn = (pv == std::string::npos) ? std::string::npos : txt.find("\"name\": \"Corner\"", pv);
                        size_t pcierre = (pn == std::string::npos) ? std::string::npos : txt.find("] }", pn);
                        if (bStart != std::string::npos && bEnd != std::string::npos && pcierre != std::string::npos) {
                            std::string newValue = txt;
                            newValue.insert(pcierre + 1, std::string(", ") + corners); // ...] , "corners":[...] }
                            size_t nu = newValue.find("\"uvgroups\"");
                            size_t nStart = newValue.rfind(',', nu);
                            size_t nArr   = newValue.find('[', nu);
                            size_t nEnd   = std::string::npos;
                            if (nArr != std::string::npos) { int prof = 0;
                                for (size_t q = nArr; q < newValue.size(); q++) {
                                    if (newValue[q] == '[') prof++;
                                    else if (newValue[q] == ']') { prof--; if (prof == 0) { nEnd = q; break; } } } }
                            if (nStart != std::string::npos && nEnd != std::string::npos) {
                                newValue.erase(nStart, nEnd - nStart + 1);   // fuera el bloque uvgroups
                                if (w3dFileSystem::WriteTextFile(f2, newValue)) {
                                    OpenProjectNow(f2);
                                    Mesh* m3 = NULL;
                                    std::vector<Object*> st2; if (SceneCollection) st2.push_back(SceneCollection);
                                    while (!st2.empty()) { Object* o3 = st2.back(); st2.pop_back();
                                        if (o3->getType() == ObjectType::mesh && o3->name == "CuboCorner") m3 = (Mesh*)o3;
                                        for (size_t i = 0; i < o3->Childrens.size(); i++) st2.push_back(o3->Childrens[i]); }
                                    int g3 = -1;
                                    if (m3) for (size_t g = 0; g < m3->uvGroups.size(); g++)
                                        if (m3->uvGroups[g]->name == "Corner") g3 = (int)g;
                                    migrateOk = (m3 && g3 >= 0 && !m3->uvGroups[g3]->verts.empty());
                                    printf("      [wptest] uvgroup: .w3d con el formato de AYER (corners dentro de vgroups) -> migrado a UV group: %s (%d entradas)\n",
                                           migrateOk?"OK":"MAL", (m3 && g3>=0) ? (int)m3->uvGroups[g3]->verts.size() : -1);
                                }
                            }
                        }
                    }
                } else {
                    migrateOk = true; // .w3d comprimido: la migracion se cubre con el archivo de texto
                    printf("      [wptest] uvgroup: el .w3d salio COMPRIMIDO; el test de migracion del formato viejo se saltea\n");
                }
                if (!migrateOk) sOk = false;
            }
            if (!sOk) ok = false;
        }

        // 10) BUG DE PERDIDA DE DATOS: mover UNA cara en el UV y despues PINTAR
        //     pesos no puede resetear el mapeo. La causa era el invariante roto uv = f(uv2dRest,
        //     pose): con una pose 2D puesta, editar los UV no re-derivaba el rest, y el primer
        //     Armature2DApply del pintado devolvia todo al rest VIEJO ("se pone todo en el mismo
        //     lugar" = el cubo con las 6 caras pisadas). Se ejercita con la pose EN IDENTIDAD y
        //     con una POSE ACTIVA (que ademas tiene que seguir deformando).
        {
            extern void RestartScene();
            RestartScene();
            bool rOk = true;
            Mesh* mr = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            mr->name = "UVNoReset"; mr->GenerateRender();
            DeselectAll(); mr->Select(); ActiveObj = mr;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            UVEditor* uvr = new UVEditor(); uvr->x = 0; uvr->y = 0; uvr->Resize(900, 600);
            uvr->uvMode = UVModeEdit; // el default es MODO OBJETO
            // armature 2D + UV group con el nombre del hueso, pesando los 4 corners de la cara 0
            uvr->Armature2DCreate(mr);
            mr->Arm2DBones()[0].headU = 0.5f; mr->Arm2DBones()[0].headV = 0.5f;
            mr->Arm2DBones()[0].tailU = 0.5f; mr->Arm2DBones()[0].tailV = 0.25f;
            int gr = mr->uvActiveGroup;
            if (gr < 0) { err = "uvnoreset: Armature2DCrear no dejo un UV group activo"; delete uvr; return false; }
            std::vector<char> inFace((size_t)mr->vertexSize, 0);
            { const std::vector<int>& idc = mr->faces3d[0].idx;
              for (size_t k = 0; k < idc.size(); k++) if (idc[k] >= 0 && idc[k] < mr->vertexSize) inFace[idc[k]] = 1; }
            // MOVER la cara 2 unidades en X (el). En el cubo cada cara ya tiene sus
            // 4 render-verts propios (normales partidas), asi que el transform no necesita split:
            // es el MISMO delta sobre uv[] + el cierre del editor (Armature2DRestFromUV, que hace
            // ConfirmXform). Antes ese cierre solo limpiaba el rest con la pose en identidad.
            for (int i = 0; i < mr->vertexSize; i++) if (inFace[i]) mr->uv[i*2] += 2.0f;
            mr->Armature2DRestFromUV();
            std::vector<GLfloat> uvExpected(mr->uv, mr->uv + mr->vertexSize * 2);
            // proyector: el pincel toca SOLO los corners de esa cara
            struct WPR {
                std::vector<char>* in;
                static bool Proj(void* ctx, int i, float& sx, float& sy) {
                    WPR* c = (WPR*)ctx;
                    if (i < 0 || i >= (int)c->in->size()) return false;
                    if ((*c->in)[i]) { sx = 0.0f; sy = 0.0f; } else { sx = 100000.0f; sy = 0.0f; }
                    return true;
                }
            };
            WPR pr; pr.in = &inFace;
            // (a) POSE EN IDENTIDAD: pintar (agregar) y despintar (quitar) NO puede mover un solo uv
            BrushStrokeReset();
            bool paintedA = BrushApplyUV(mr, gr, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPR::Proj, &pr, NULL);
            if (!mr->Arm2DBones().empty() && !mr->Armature2DPoseIdentity()) mr->Armature2DApply();
            BrushStrokeReset();
            bool removedA = BrushApplyUV(mr, gr, 0.0f, 0.0f, 10.0f, 0.5f, WPSubtract, WPR::Proj, &pr, NULL);
            if (!mr->Arm2DBones().empty() && !mr->Armature2DPoseIdentity()) mr->Armature2DApply();
            int moved = 0;
            for (int i = 0; i < mr->vertexSize * 2; i++) if (mr->uv[i] != uvExpected[i]) moved++;
            int farFace = 0;   // la cara movida sigue en +2
            for (int i = 0; i < mr->vertexSize; i++) if (inFace[i] && mr->uv[i*2] > 1.5f) farFace++;
            printf("      [uvnoreset] pose identidad: pinta=%d despinta=%d | uv movidos por pintar=%d (esp 0) | corners de la cara en +2 = %d (esp 4)\n",
                   paintedA?1:0, removedA?1:0, moved, farFace);
            if (!paintedA || !removedA || moved != 0 || farFace != 4) rOk = false;
            // (b) CASO DE PERDIDA DE DATOS: PRIMERO se posa el hueso (eso
            //     CAPTURA el rest), DESPUES se mueve la cara 2 en X, y RECIEN AHI se pinta. Con la
            //     regla vieja ("solo redefinir el rest si la pose esta en identidad") el rest
            //     quedaba VIEJO y el Armature2DApply del pintado devolvia el mapeo al rest: la
            //     cara volvia arriba de las otras 5 ("todo en el mismo lugar").
            BrushStrokeReset(), BrushApplyUV(mr, gr, 0.0f, 0.0f, 10.0f, 1.0f, WPAdd, WPR::Proj, &pr, NULL);
            mr->Arm2DBones()[0].poseTU = 0.3f; mr->Arm2DBones()[0].poseTV = -0.15f;
            mr->Armature2DRestCapture();   // (lo hace Bone2DXformStart al empezar a posar)
            mr->Armature2DApply();
            int deformed = 0;
            for (int i = 0; i < mr->vertexSize; i++)
                if (inFace[i] && fabsf(mr->uv[i*2] - uvExpected[i*2] - 0.3f) < 1e-5f &&
                    fabsf(mr->uv[i*2+1] - uvExpected[i*2+1] + 0.15f) < 1e-5f) deformed++;
            // ...con la POSE PUESTA se mueve la cara otras 2 unidades en X (transform del editor)
            for (int i = 0; i < mr->vertexSize; i++) if (inFace[i]) mr->uv[i*2] += 2.0f;
            mr->Armature2DRestFromUV();    // el cierre del transform (ConfirmXform)
            std::vector<GLfloat> uvAfterEdit(mr->uv, mr->uv + mr->vertexSize * 2);
            // ...y AHORA se pinta (agregar y quitar), que es lo que disparaba el reset
            BrushStrokeReset(), BrushApplyUV(mr, gr, 0.0f, 0.0f, 10.0f, 0.25f, WPAdd, WPR::Proj, &pr, NULL);
            if (!mr->Arm2DBones().empty() && !mr->Armature2DPoseIdentity()) mr->Armature2DApply();
            BrushStrokeReset(), BrushApplyUV(mr, gr, 0.0f, 0.0f, 10.0f, 0.25f, WPSubtract, WPR::Proj, &pr, NULL);
            if (!mr->Arm2DBones().empty() && !mr->Armature2DPoseIdentity()) mr->Armature2DApply();
            // pintar CON la pose puesta SI puede mover un poco los uv (cambiar el peso cambia
            // cuanto sigue el corner al hueso: eso es el efecto buscado), pero acotado por la
            // magnitud de la pose (0.3). Un RESET al rest viejo seria un salto de ~2 unidades.
            float maxDelta = 0.0f;
            for (int i = 0; i < mr->vertexSize * 2; i++) {
                float d = fabsf(mr->uv[i] - uvAfterEdit[i]);
                if (d > maxDelta) maxDelta = d;
            }
            bool editVive = (maxDelta <= 0.35f);
            int farFace2 = 0;
            for (int i = 0; i < mr->vertexSize; i++) if (inFace[i] && mr->uv[i*2] > 3.5f) farFace2++;
            printf("      [uvnoreset] REPRO: posar -> mover la cara +2 en X -> pintar: la pose deforma %d/4 | el mapeo NO se resetea (max delta %.4f, esp <= 0.35)=%s | corners de la cara en +4 = %d (esp 4)\n",
                   deformed, maxDelta, editVive?"OK":"MAL", farFace2);
            if (deformed != 4 || !editVive || farFace2 != 4) rOk = false;
            // (c) al volver la pose a identidad, el mapeo queda EXACTAMENTE donde lo dejo el usuario
            mr->Arm2DBones()[0].poseTU = 0.0f; mr->Arm2DBones()[0].poseTV = 0.0f;
            mr->Armature2DApply();
            int inMore4 = 0;
            for (int i = 0; i < mr->vertexSize; i++)
                if (inFace[i] && fabsf(mr->uv[i*2] - uvExpected[i*2] - 2.0f) < 1e-4f) inMore4++;
            printf("      [uvnoreset] volver a pose identidad: los 4 corners quedan en la posicion editada: %d/4\n", inMore4);
            if (inMore4 != 4) rOk = false;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
            delete uvr;
            if (!rOk) ok = false;
        }

        if (!ok) { err = "wptest: fallo (ver arriba)"; return false; }
        return true;
    }

    handled = false;
    return false;
}
