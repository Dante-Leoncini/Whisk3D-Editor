#include "Helpers.h"
#include "script/W3dScript.h"
#include "script/W3dEditorScript.h"
#include "script/ScriptChannels.h"
#include "animation/Animation.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "WhiskUI/objects/UI.h"
#include "w3dTexture.h"
#include "objects/Particles.h"
#include "io/SaveW3D.h"
#include "base/W3dConfig.h"
#include "objects/Camera.h"
#include "WhiskUI/objects/Text2D.h"
#include "WhiskUI/objects/Rect2D.h"
#include "objects/Empty.h"
#include "WhiskUI/objects/Container2D.h"
#include "script/BindsGame.h"
#include "physics/W3dPhysics.h"
#include "WhiskUI/render/UIOverlay.h"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "variables.h"
#include <cstdio>

bool UpdateFlipbooks(float dtSeg);

// ---------------------------------------------------------------------------------------------
//  Helpers del chocantest: llamar los binds de juego REALES sobre un lua_State propio, pasando
//  los objetos como lightuserdata (exactamente lo que espera W3dScriptParamObject). Asi el test
//  ejercita el MISMO camino que un script de juego, sin GUI ni SimJuego.
// ---------------------------------------------------------------------------------------------
// llama <fn>(a[, b]) y devuelve su primer resultado como bool (false si lua fallo)
static bool TstBoolBind(lua_State* L, const char* fn, Object* a, Object* b) {
    lua_getglobal(L, fn);
    lua_pushlightuserdata(L, a);
    int n = 1;
    if (b) { lua_pushlightuserdata(L, b); n = 2; }
    if (lua_pcall(L, n, 1, 0) != 0) {
        printf("      [chocantest] error lua en %s: %s\n", fn, lua_tostring(L, -1));
        lua_pop(L, 1);
        return false;
    }
    bool r = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return r;
}
// uiBox(o) -> c[0..3] = cx, cy, ancho, alto
static void TstBoxUI(lua_State* L, Object* o, float* c) {
    c[0] = c[1] = c[2] = c[3] = 0.0f;
    lua_getglobal(L, "uiBox");
    lua_pushlightuserdata(L, o);
    if (lua_pcall(L, 1, 4, 0) != 0) { lua_pop(L, 1); return; }
    for (int i = 0; i < 4; i++) c[i] = (float)lua_tonumber(L, -4 + i);
    lua_pop(L, 4);
}
// inside(o, x, y) -> bool
static bool TstInsideBind(lua_State* L, Object* o, float x, float y) {
    lua_getglobal(L, "inside");
    lua_pushlightuserdata(L, o);
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    if (lua_pcall(L, 3, 1, 0) != 0) { lua_pop(L, 1); return false; }
    bool r = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return r;
}
// llama <fn>(o, x, y) sin resultados (setPosPx / velocidad / limitar con bordes)
// misma llamada pero con un CUARTO argumento de texto: el eje de limit()
static void TstXYAxisBind(lua_State* L, const char* fn, Object* o, float x, float y, const char* axis) {
    lua_getglobal(L, fn);
    lua_pushlightuserdata(L, o);
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    lua_pushstring(L, axis);
    if (lua_pcall(L, 4, 0, 0) != 0) {
        printf("      [chocantest] error lua en %s: %s\n", fn, lua_tostring(L, -1));
        lua_pop(L, 1);
    }
}
static void TstXYBind(lua_State* L, const char* fn, Object* o, float x, float y) {
    lua_getglobal(L, fn);
    lua_pushlightuserdata(L, o);
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    if (lua_pcall(L, 3, 0, 0) != 0) {
        printf("      [chocantest] error lua en %s: %s\n", fn, lua_tostring(L, -1));
        lua_pop(L, 1);
    }
}

bool ScriptGameplayCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- scriptinfo [compartido <clave> <valor>] : dumpea los SCRIPTS de cada objeto
    //      (ruta + pares nombre=valor de refs/opciones/valores) y el mapa COMPARTIDO
    //      entre scripts. Con los argumentos opcionales ademas VERIFICA que la clave
    //      compartida valga exactamente eso (falla si no): es el assert de la prueba
    //      prueba_componentes.w3s (los val_ llegaron a lua y sumaron via setShared).
    if (cmd == "scriptinfo") {
        int nObj = 0;
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        while (!st.empty()) { Object* o = st.back(); st.pop_back();
            if (o->scriptData && !o->scriptData->scripts.empty()) { nObj++;
                for (size_t s = 0; s < o->scriptData->scripts.size(); s++) {
                    const W3dScriptEntry& e = o->scriptData->scripts[s];
                    printf("      [script] '%s' [%d] %s\n", o->name.c_str(), (int)s, e.path.c_str());
                    for (size_t r = 0; r < e.refs.size(); r++)
                        printf("         %s = \"%s\"\n", e.refs[r].first.c_str(), e.refs[r].second.c_str());
                }
            }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        int nc = W3dSharedScriptCount();
        printf("      [scriptinfo] %d objeto(s) con script; compartido: %d clave(s)\n", nObj, nc);
        for (int i = 0; i < nc; i++) {
            std::string k, v;
            if (W3dSharedScriptPair(i, &k, &v))
                printf("         compartido[%s] = %s\n", k.c_str(), v.c_str());
        }
        std::string sub; ss >> sub;
        if (sub == "shared") {
            std::string key, expected; ss >> key >> expected;
            std::string found; bool has = false;
            for (int i = 0; i < nc && !has; i++) {
                std::string k, v;
                if (W3dSharedScriptPair(i, &k, &v) && k == key) { found = v; has = true; }
            }
            if (!has) { err = "scriptinfo: la clave compartida '" + key + "' no existe"; return false; }
            if (found != expected) {
                err = "scriptinfo: compartido[" + key + "] = " + found + " (esperaba " + expected + ")";
                return false;
            }
            printf("      [scriptinfo] compartido[%s] = %s OK\n", key.c_str(), expected.c_str());
        }
        return true;
    }
    // ---- simplay <n> : corre n ticks de la SIMULACION del juego (el mismo SimTickPlay del
    //      Play del editor: el primer tick carga los scripts, resuelve refs/valores y llama
    //      start()). Deja la sim ANDANDO (el getShared() se puede inspeccionar); cerrarla
    //      con simstop, que ademas restaura la escena del editor. ----
    // ---- luarun "<objeto>" <codigo...> : corre codigo lua en el script de ese objeto (el juego tiene que estar
    //      corriendo: simplay). Para llevar al personaje a un lugar o a un estado y medir / capturar ahi ----
    // 'luaprops <archivo.lua> <propiedad> <valor>': corre el cuerpo del script como la tarjeta del script del editor
    // (W3dScriptReadProperties: las mismas librerias) y ASSERTEA el valor por defecto de una de sus propiedades.
    // 'luaprops <archivo.lua> error': la lectura TIENE que fallar (un script que no termina, uno con error)
    if (cmd == "editorrig") {
        extern void RestartScene();RestartScene();
        PlayAnimation=false;ActiveAnimKind=0;
        Empty* rig=new Empty(NULL);rig->name="Rig";
        Empty* eyes=new Empty(rig);eyes->name="Ojos";
        Empty* open=new Empty(eyes);open->name="Abiertos";
        Empty* closed=new Empty(eyes);closed->name="Cerrados";
        rig->scriptData=new W3dScriptData();
        W3dScriptEntry entry;ss>>entry.path;if(entry.path.empty())entry.path="../../examples/rig_ojos.lua";
        std::vector<W3dScriptProp> props;
        if(!W3dScriptReadProperties(entry.path,&props)||props.size()!=1||props[0].subtype!=ScriptBool){err=std::string("editorrig: falta checkbox: ")+W3dScriptLastError();return false;}
        entry.refs.push_back(std::make_pair(std::string("ojosAbiertos"),std::string("true")));
        rig->scriptData->scripts.push_back(entry);
        W3dEditorScriptsInvalidate();
        extern void ApplyObjectAnimationPose();
        CurrentFrame=1;ApplyObjectAnimationPose();
        if(!open->visible||closed->visible){err=std::string("editorrig: no se inicializo el rig: ")+W3dScriptLastError();return false;}
        rig->scriptData->scripts[0].refs[0].second="false";ApplyObjectAnimationPose();
        if(open->visible||!closed->visible){err="editorrig: el cambio del inspector no actualizo el rig";return false;}
        open->name="AbiertosRenombrado";
        rig->scriptData->scripts[0].refs[0].second="true";ApplyObjectAnimationPose();
        if(!open->visible||closed->visible){err="editorrig: no se conservo la referencia Lua guardada";return false;}
        const int channel=W3dScriptBindChannel(rig,rig,0,props[0]);
        if(channel<0){err="editorrig: no se pudo animar el checkbox";return false;}
        W3dScriptChannelValue(rig,channel,true);
        AnimationObject ao;ao.obj=rig;
        AnimProperty& curve=ListProperty(ao.Properties,AnimScript,channel);
        SetKeyCurve(curve,1,0);SetKeyCurve(curve,11,1);
        curve.keyframes[0].Interpolation=KfConstant;curve.keyframes[1].Interpolation=KfConstant;
        ao.UpdateFirstLastFrame();AnimationObjects.push_back(ao);W3dAnimCurvesInvalidate();
        CurrentFrame=1;ApplyObjectAnimationPose();
        if(open->visible||!closed->visible){err="editorrig: el frame 1 no oculto los ojos";return false;}
        CurrentFrame=11;ApplyObjectAnimationPose();
        if(!open->visible||closed->visible){err="editorrig: el frame 11 no abrio los ojos";return false;}
        CurrentFrame=1;ApplyObjectAnimationPose();
        if(open->visible||!closed->visible){err="editorrig: scrub hacia atras incorrecto";return false;}
        open->name="Abiertos";
        if(!W3dScriptLoad(rig)){err="editorrig: no cargo el script del juego";return false;}
        W3dScriptResolveValue(rig,0,"ojosAbiertos","true");W3dScriptStart(rig);
        W3dScriptEditValue(rig,0,"ojosAbiertos",ScriptBool,"false");
        W3dScriptUpdate(rig,0.016f);W3dScriptEndFrame();
        if(open->visible||!closed->visible){err="editorrig: updateAnimation no corrio en el juego";return false;}
        std::string luaError;
        if(!W3dScriptRun(rig,"assert(findPath('Ojos/Abiertos',self()) == find('Abiertos',self())); assert(#children(self(),true)==3); assert(#findAll('Abiertos',self())==1); assert(findPath('Ojos/NoExiste',self())==nil)",luaError)){
            err="editorrig: "+luaError;return false;
        }
        W3dScriptUnloadAll();
        printf("      [editorrig] checkbox, cache jerarquica, scrub, callbacks de juego y busquedas OK\n");
        return true;
    }
    if (cmd == "luaprops") {
        std::string file, name, expected; ss >> file >> name >> expected;
        if (file.empty() || name.empty()) { err = "luaprops: uso: luaprops <archivo.lua> <propiedad> <valor> | error"; return false; }
        std::vector<W3dScriptProp> props;
        const bool ok = W3dScriptReadProperties(file, &props);
        if (name == "error") {
            printf("      [luaprops] %s: %s\n", file.c_str(), ok ? "se leyo" : "fallo (como se esperaba)");
            if (ok) { err = "luaprops: la lectura de " + file + " tenia que fallar"; return false; }
            return true;
        }
        if (!ok) { err = "luaprops: no se pudo leer " + file + " (ver el log)"; return false; }
        for (size_t i = 0; i < props.size(); i++) if (props[i].name == name) {
            printf("      [luaprops] %s = %s\n", name.c_str(), props[i].defaultValue.c_str());
            if (props[i].defaultValue != expected) { err = "luaprops: " + name + " vale " + props[i].defaultValue + " y se esperaba " + expected; return false; }
            return true;
        }
        err = "luaprops: " + file + " no tiene la propiedad " + name; return false;
    }
    if (cmd == "luarun") {
        std::string rest; std::getline(ss, rest);
        size_t a = rest.find('"'), b2 = (a == std::string::npos) ? a : rest.find('"', a + 1);
        if (b2 == std::string::npos) { err = "luarun: el objeto va entre comillas"; return false; }
        const std::string name = rest.substr(a + 1, b2 - a - 1), code = rest.substr(b2 + 1);
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o) { err = "luarun: no hay un objeto '" + name + "'"; return false; }
        std::string e;
        if (!W3dScriptRun(o, code.c_str(), e)) { err = "luacorrer: " + e; return false; }
        return true;
    }
    if (cmd == "simplay") {
        int n = 1; ss >> n; if (n < 1) n = 1;
        extern void SimTickPlay(float); extern bool SimActive();
        for (int i = 0; i < n; i++) {
            SimTickPlay(1.0f / 30.0f);
            // el mismo tick de PARTICULAS que corre el main loop en cada frame
            // (emision + simulacion): asi emit() de lua y el rate se ven en partinfo
            W3dParticlesTick(1.0f / 30.0f);
            // ...y el de las VisZone (la celda elegida se aplica un tick despues de
            // que lua setee ancla/curveT, igual que en el main loop)
            { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            // ...y el mismo tick de ANIMACIONES. Headless no hay loop de render, y es
            // el loop de render el que hace correr las vertex anims mientras se juega
            // (main.cpp). Sin esto, `simplay` movia al personaje por el nivel con la malla
            // congelada en el primer cuadro y no habia forma de probar por script ni la
            // animacion ni su captura en el timeline. MISMA compuerta que el main loop:
            // solo con el juego REPRODUCIENDO (en pausa lo hace TickReal por su cuenta,
            // asi que nunca se avanza dos veces).
            if (PlayAnimation) UpdateAnimations(1.0f / 30.0f);
            // ...las animaciones de UV (la tira de una wumpa, los banderines: el primer cuadro lo aplica este tick; sin
            // el, la captura mostraba las UV base de la tira) y la OCLUSION del riel (el nodo de la camara), como el main loop
            if (PlayAnimation) { UpdateUVAnims(1.0f / 30.0f); UpdateFlipbooks(1.0f / 30.0f); }
            { extern bool W3dOcclusionTick(); W3dOcclusionTick(); }
        }
        printf("      [simplay] %d tick(s); sim %s\n", n, SimActive() ? "active" : "SIN scripts (no arranco)");
        return true;
    }

    // ---- simstop : para la simulacion (restaura la escena y limpia el estado compartido) ----
    if (cmd == "simstop") {
        extern void SimStop();
        SimStop();
        printf("      [simstop] ok\n");
        return true;
    }

    // ---- keygame <nombre> <on|off> : setea una TECLA DE JUEGO como la ve lua
    //      (key("espacio"), key("2")...) via W3dScriptKey, el MISMO camino del
    //      telefono. Complementa a `pad flecha` (que solo cubre las 4 flechas):
    //      con esto se prueban headless salto/disparo/entrar-al-auto. ----
    if (cmd == "keygame") {
        std::string n, e; ss >> n >> e;
        if (n.empty()) { err = "keygame: falta el nombre de la tecla"; return false; }
        W3dScriptKey(n.c_str(), e != "off");
        printf("      [teclajuego] '%s' %s\n", n.c_str(), e != "off" ? "on" : "off");
        return true;
    }
    // ---- touchgame <x> <y> on|off : el clic / dedo 1 del juego (tap() y finger(1) en lua) en px del LIENZO (centro 0,0,
    //      y hacia abajo), el mismo camino que SimTouchScreen. ratonjuego <x> <y> [0|1] : la posicion del mouse (mouse()) ----
    if (cmd == "touchgame") {
        float x = 0, y = 0; std::string e; ss >> x >> y >> e;
        extern void W3dScriptTouch(float, float, bool);
        W3dScriptTouch(x, y, e != "off");
        printf("      [toquejuego] %.1f %.1f %s\n", x, y, e != "off" ? "on" : "off");
        return true;
    }
    // ---- fingergame <n> <x> <y> on|off : un DEDO de verdad (finger(n) en lua, 1..4), el camino de SimTouchScreenFinger:
    //      a diferencia del clic, prende touch() (los controles en pantalla de los juegos) ----
    if (cmd == "fingergame") {
        int n = 1; float x = 0, y = 0; std::string e; ss >> n >> x >> y >> e;
        extern void W3dScriptFinger(int, float, float, bool);
        extern void BindsGamePoint(int, float, float, bool);
        W3dScriptFinger(n - 1, x, y, e != "off");
        BindsGamePoint(n - 1, x, y, e != "off");
        printf("      [dedojuego] %d %.1f %.1f %s\n", n, x, y, e != "off" ? "on" : "off");
        return true;
    }
    if (cmd == "mousegame") {
        float x = 0, y = 0; int d = 1; ss >> x >> y >> d;
        extern void W3dScriptMouse(float, float, bool);
        W3dScriptMouse(x, y, d != 0);
        return true;
    }
    // ---- mouserel <dx> <dy> : inyecta movimiento de mouse CAPTURADO (lo que main.cpp saca de SDL_GetRelativeMouseState)
    //      -> mouseRel() en lua. `ratonrel captura <0|1>` ASSERTEA si un script pidio captureMouse(true). ----
    if (cmd == "mouserel") {
        std::string a; ss >> a;
        extern void W3dScriptMouseRel(float, float); extern bool W3dScriptMouseCapture();
        if (a == "capture") {
            int esp = -1; ss >> esp;
            const bool cap = W3dScriptMouseCapture();
            printf("      [ratonrel] captura pedida=%s\n", cap ? "si" : "no");
            if (esp >= 0 && cap != (esp != 0)) { err = std::string("mouserel: la captura pedida es ") + (cap ? "si" : "no") + " y se esperaba lo contrario"; return false; }
            return true;
        }
        float dx = (float)atof(a.c_str()), dy = 0; ss >> dy;
        W3dScriptMouseRel(dx, dy);
        printf("      [ratonrel] +(%g, %g)\n", dx, dy);
        return true;
    }

    // ---- collidetest : la regla CRUDO-vs-RESUELTO de las colisiones 2D (collide/limit y la
    //      fisica del Core). Arma una escena UI headless (lienzo FIJO 640x480), la resuelve con
    //      el dibujador real (UI2D_DrawOverlay -> BindsGameRender, como un frame de juego) y
    //      ejercita los binds reales sobre un lua_State propio. Verifica:
    //        1) un objeto DENTRO de un contenedor flex choca DONDE SE DIBUJA (= uiBox); antes
    //           chocan usaba su pos cruda (basura) y no coincidia con lo visible;
    //        2) un objeto MOVIL (hijo directo de la raiz, ancla centro, layout libre) movido con
    //           setPosPx en el MISMO frame choca en su posicion NUEVA (sin 1 frame de lag);
    //        3) la fisica: bounce() contra un obstaculo del layout usa el rect resuelto, y
    //           contra una pala movida este mismo frame usa la pos cruda nueva (el pong);
    //        4) limit(): clampea al objeto anclado a un borde por su caja RESUELTA (delta
    //           sobre su pos), y al movil autoritativo por su caja cruda, como siempre. ----
    if (cmd == "collidetest") {
        extern void RestartScene();
        RestartScene();
        bool ok = true;
        // ---- escena: raiz con lienzo FIJO 640x480 (independiente del tamano del render) ----
        UI* u = new UI(NULL, Vector3(0, 0, 0));
        u->sameAsRender = false; u->width = 640.0f; u->height = 480.0f;
        // contenedor FLEX en filas, centrado a la derecha: sus hijos van por celda (pos ignorada)
        Container2D* cont = new Container2D(u, Vector3(0.25f, 0.0f, 0.0f));
        cont->width = 200.0f; cont->height = 300.0f;   // px (sizeMode default TAM2D_PX)
        cont->layoutChildren = 1;                      // FILAS, ajuste estirar (default)
        Rect2D* h1 = new Rect2D(cont);                 // celda de arriba
        Rect2D* h2 = new Rect2D(cont);                 // celda de abajo: centro lienzo (160, 75), 200x150
        // objetos de GAMEPLAY: hijos directos de la raiz, ancla centro, layout libre (pos CRUDA autoritativa)
        Rect2D* probe  = new Rect2D(u, Vector3(240.0f/640.0f, 75.0f/480.0f, 0.0f));
        probe->width = 200.0f; probe->height = 150.0f;      // solapa el rect DIBUJADO de h2, no el crudo
        Rect2D* ball = new Rect2D(u, Vector3(0, 0, 0));
        ball->width = 40.0f; ball->height = 40.0f;
        Rect2D* wall  = new Rect2D(u, Vector3(240.0f/640.0f, 0.0f, 0.0f));
        wall->width = 40.0f; wall->height = 300.0f;
        Rect2D* mark  = new Rect2D(u, Vector3(0, 0, 0));  // queda donde ARRANCA la pelota
        mark->width = 40.0f; mark->height = 40.0f;
        Rect2D* paddle   = new Rect2D(u, Vector3(200.0f/640.0f, 0.0f, 0.0f));
        paddle->width = 20.0f; paddle->height = 100.0f;
        Rect2D* anc    = new Rect2D(u, Vector3(0, 0, 0));  // ANCLADO al borde de arriba (no autoritativo)
        anc->anchor = 3; anc->width = 40.0f; anc->height = 40.0f;
        // ---- los binds reales sobre un lua_State propio ----
        lua_State* L = luaL_newstate();
        luaL_openlibs(L);
        BindsGameRegister(L);
        W3dPhysicsRegisterBinds(L);

        // Tocar la segunda fila antes del primer dibujo y despues de mover el padre:
        // el rect crudo y el del cuadro anterior quedan fuera del punto nuevo.
        BindsGameResetPointers();
        BindsGamePoint(1, 160.0f, 75.0f, true);
        bool firstTap = TstBoolBind(L, "pressed", h2, NULL) && !TstBoolBind(L, "pressed", h1, NULL);
        // ---- resolver el layout con el dibujador REAL y alimentar BindsJuego (un frame) ----
        std::vector<UI2DPos> posres;
        UI2D_BaseClip(0, 0, 640, 480);
        UI2D_DrawOverlay(0.0f, 0.0f, 640.0f, 480.0f, 1.0f, &posres);
        BindsGameRender(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 640.0f, 480.0f, &posres);
        cont->pos.x = -0.25f;
        BindsGamePoint(1, -160.0f, 75.0f, true);
        bool movedTap = TstBoolBind(L, "pressed", h2, NULL);
        BindsGamePoint(1, 160.0f, 75.0f, true);
        bool staleTap = TstBoolBind(L, "pressed", h2, NULL);
        BindsGameSnapshotPointers();
        BindsGamePoint(1, -160.0f, 75.0f, true);
        bool heldTap = TstBoolBind(L, "pressed", h2, NULL);
        if (!firstTap || !movedTap || staleTap || heldTap) {
            printf("      [collidetest] pressed before draw=%d moved=%d old=%d held=%d\n",
                   firstTap, movedTap, staleTap, heldTap);
            ok = false;
        }
        cont->pos.x = 0.25f;
        BindsGameResetPointers();

        // 1) FLEX: h2 se dibuja en (160, 75) 200x150 (la celda de abajo del contenedor)
        float cs[4], ch[4];
        TstBoxUI(L, probe, cs);
        TstBoxUI(L, h2, ch);
        bool boxOk = fabsf(ch[0] - 160.0f) < 0.5f && fabsf(ch[1] - 75.0f) < 0.5f &&
                      fabsf(ch[2] - 200.0f) < 0.5f && fabsf(ch[3] - 150.0f) < 0.5f;
        printf("      [chocantest] cajaUI(h2 en flex) = (%.1f, %.1f, %.1f x %.1f) esperado (160, 75, 200 x 150) %s\n",
               ch[0], ch[1], ch[2], ch[3], boxOk ? "OK" : "MAL");
        if (!boxOk) ok = false;
        bool c1 = TstBoolBind(L, "collide", probe, h2);   // solapa lo DIBUJADO -> true (antes: false)
        bool expected = fabsf(cs[0] - ch[0]) <= (cs[2] + ch[2]) * 0.5f &&
                        fabsf(cs[1] - ch[1]) <= (cs[3] + ch[3]) * 0.5f;
        bool c2 = TstBoolBind(L, "collide", mark, h2);   // solapa solo el rect CRUDO -> false (antes: true)
        printf("      [chocantest] flex: chocan(sonda,h2)=%d (esperado 1, cajaUI dice %d) | chocan(marca,h2)=%d (esperado 0)\n",
               c1 ? 1 : 0, expected ? 1 : 0, c2 ? 1 : 0);
        if (!c1 || !expected || c2) ok = false;

        // 2) MOVIL sin lag: setPosPx en el MISMO frame (sin re-render) ya cuenta para chocan
        TstXYBind(L, "setPosPx", ball, 240.0f, 0.0f);
        bool c3 = TstBoolBind(L, "collide", ball, wall);   // en la pos NUEVA -> true
        bool c4 = TstBoolBind(L, "collide", ball, mark);   // ya NO esta en la vieja -> false
        printf("      [chocantest] movil: tras setPosPx(pelota,240,0) chocan(pelota,pared)=%d (esperado 1) | chocan(pelota,marca)=%d (esperado 0: sin lag)\n",
               c3 ? 1 : 0, c4 ? 1 : 0);
        if (!c3 || c4) ok = false;

        // 3) FISICA: obstaculo del layout -> caja resuelta; pala movida este frame -> caja cruda
        TstXYBind(L, "setPosPx", ball, 240.0f, 75.0f);     // sobre el rect DIBUJADO de h2
        TstXYBind(L, "getVelocity", ball, -60.0f, 0.0f);
        bool r1 = TstBoolBind(L, "bounce", ball, h2);     // antes: false (usaba el crudo de h2)
        TstXYBind(L, "setPosPx", ball, -100.0f, 0.0f);
        TstXYBind(L, "getVelocity", ball, 60.0f, 0.0f);
        TstXYBind(L, "setPosPx", paddle, -95.0f, 0.0f);      // la pala se movio ESTE frame (pong)
        bool r2 = TstBoolBind(L, "bounce", ball, paddle);   // pega en la pos NUEVA (sin lag)
        printf("      [chocantest] fisica: rebotar(pelota, h2 en flex)=%d (esperado 1) | rebotar(pelota, pala movida)=%d (esperado 1)\n",
               r1 ? 1 : 0, r2 ? 1 : 0);
        if (!r1 || !r2) ok = false;

        // 4) LIMITAR: el anclado al borde clampea por su caja RESUELTA (dibujada en (0,-240),
        //    medio afuera del borde -240) -> baja 20px = pos.y += 20/480. El movil autoritativo
        //    clampea por su caja CRUDA, como siempre.
        TstXYBind(L, "limit", anc, -240.0f, 240.0f);
        float espAnc = 20.0f / 480.0f;
        bool l1 = fabsf(anc->pos.y - espAnc) < 1e-4f;
        TstXYBind(L, "setPosPx", ball, 0.0f, 1000.0f);
        TstXYBind(L, "limit", ball, -240.0f, 240.0f);
        float espPel = 220.0f / 480.0f;
        bool l2 = fabsf(ball->pos.y - espPel) < 1e-4f;
        printf("      [chocantest] limitar: anclado pos.y=%.5f (esperado %.5f) %s | movil pos.y=%.5f (esperado %.5f) %s\n",
               anc->pos.y, espAnc, l1 ? "OK" : "MAL", ball->pos.y, espPel, l2 ? "OK" : "MAL");
        if (!l1 || !l2) ok = false;

        // 4b) LIMITAR EN X. limit() recortaba SOLO en Y (era el clamp vertical de la
        //     pala de un pong con nombre generico). Con el eje explicito, un objeto que
        //     se sale por un COSTADO tambien se puede acotar. El lienzo es 640x480, asi
        //     que el borde derecho a mitad de camino es 320 - hw.
        TstXYBind(L, "setPosPx", ball, 1000.0f, 0.0f);
        TstXYAxisBind(L, "limit", ball, -300.0f, 300.0f, "x");
        float espX = (300.0f - 20.0f) / 640.0f;   // la pelota mide 40 px -> hw = 20
        bool l3 = fabsf(ball->pos.x - espX) < 1e-4f;
        // y con "y" el eje X no se toca: el clamp es del eje pedido y de ninguno mas
        float prevX = ball->pos.x;
        TstXYAxisBind(L, "limit", ball, -240.0f, 240.0f, "y");
        bool l4 = fabsf(ball->pos.x - prevX) < 1e-6f;
        printf("      [chocantest] limitar eje: en \"x\" pos.x=%.5f (esperado %.5f) %s | con \"y\" el eje X no se movio %s\n",
               ball->pos.x, espX, l3 ? "OK" : "MAL", l4 ? "OK" : "MAL");
        if (!l3 || !l4) ok = false;

        // 5) SIN EL RECT DEL ULTIMO RENDER (el HUD dibujado sobre el 3D del juego no lo pasa): un boton anclado a la
        //    esquina de abajo a la derecha, corrido (-91, -92) px y de 100 x 100, esta en el lienzo en (320-91, 240-92).
        //    Antes uiBox y dentro devolvian su pos cruda (-91, -92) y el toque no le pegaba (los botones del HUD de la
        //    demo de Mobile Legends)
        BindsGameRender(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, NULL);
        Rect2D* button = new Rect2D(u, Vector3(-91.0f / 640.0f, -92.0f / 480.0f, 0.0f));
        button->anchor = 8; button->width = 100.0f; button->height = 100.0f;
        float cb[4];
        TstBoxUI(L, button, cb);
        bool b1 = fabsf(cb[0] - 229.0f) < 0.5f && fabsf(cb[1] - 148.0f) < 0.5f;
        bool b2 = TstInsideBind(L, button, 229.0f, 148.0f) && !TstInsideBind(L, button, -91.0f, -92.0f);
        printf("      [chocantest] anclado sin render: cajaUI = (%.1f, %.1f) esperado (229, 148) %s | dentro %s\n",
               cb[0], cb[1], b1 ? "OK" : "MAL", b2 ? "OK" : "MAL");
        if (!b1 || !b2) ok = false;

        // ---- limpieza (como paltest: hijos primero, y BindsJuego sin punteros muertos) ----
        lua_close(L);
        W3dPhysicsClear();
        BindsGameRender(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, NULL);
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        cont->Childrens.clear(); delete h1; delete h2;
        u->Childrens.clear();
        delete cont; delete probe; delete ball; delete wall;
        delete mark; delete paddle; delete anc; delete button;
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
            if (SceneCollection->Childrens[i] == (Object*)u) { SceneCollection->Childrens.erase(SceneCollection->Childrens.begin() + i); break; }
        delete u;
        if (!ok) { err = "collidetest: la regla crudo-vs-resuelto no se porta como se espera"; return false; }
        printf("      [chocantest] OK (flex choca donde se dibuja, movil sin lag, fisica y limitar coherentes)\n");
        return true;
    }

    // ---- game on|off : entra/sale del MODO JUEGO de verdad (el selector del
    //      timeline en "Juego" + Play), que es lo que hace el boton Play del editor
    //      y lo que --juego hace al arrancar. `simplay` solo TICKEA la simulacion:
    //      no prende AnimIsGame, asi que con simplay solo el motor no sabe que se
    //      esta jugando. Hace falta para probar todo lo que depende de "estamos
    //      jugando", empezando por el LOD (que jugando mide desde la camara del
    //      juego y no desde la orbita del editor). 'on' pasa por la MISMA puerta
    //      que el boton Play, o sea que tambien espera las texturas pendientes. ----
    if (cmd == "game") {
        std::string sub; ss >> sub;
        extern int ActiveAnimKind; extern bool AnimIsGame; extern bool PlayAnimation;
        extern bool GameWaitTextures();
        extern void SimStop(); extern bool SimActive(); extern bool W3dGameRunning();
        if (sub == "on") {
            if (!GameWaitTextures()) { err = "game on: quedaron texturas sin cargar"; return false; }
            // LA MISMA PUERTA que el boton Play (LayoutInput / Timeline::TogglePlay):
            // sin esto la prueba no cubria GamePrepareViewports, que era justo donde
            // vivia la regresion del paneo/zoom del viewport.
            extern void GamePrepareViewports(bool);
            ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1;
            GamePrepareViewports(!SimActive());
            PlayAnimation = true;
        } else if (sub == "off") {
            PlayAnimation = false; AnimIsGame = false;
            if (SimActive()) SimStop();
        } else { err = "game: uso: game on|off"; return false; }
        printf("      [juego] AnimEsJuego=%s play=%s sim=%s -> jugando=%s\n",
               AnimIsGame ? "si" : "no", PlayAnimation ? "si" : "no",
               SimActive() ? "active" : "no", W3dGameRunning() ? "SI" : "no");
        return true;
    }

    // ========================================================================
    //  EL JUEGO 3D COMPILADO SE VE. Dos comandos que, juntos con 'compilegame',
    //  cierran el unico agujero que quedaba: hasta ahora nada verificaba que el
    //  BINARIO del juego dibujara la escena. Se compilaba, se instalaba, y recien
    //  ahi se descubria que abria en negro (solo el HUD 2D).
    //
    //    juego3dmin <carpeta>   arma en memoria el juego 3D MINIMO: un cubo, una
    //                           camara que lo mira DECLARANDO su aspecto (para que
    //                           haya letterbox de verdad) y un HUD de una franja
    //                           de color con un script colgado (Compilar juego
    //                           exige que el proyecto tenga scripts). Escribe el
    //                           .lua al lado. Despues se guarda/abre/compila con
    //                           los comandos de siempre.
    //    juego3dpx <carpeta> <nombre>   CORRE el binario compilado pidiendole una
    //                           captura (W3D_CAPTURA) y verifica POR PIXELES:
    //                           el cubo en el centro, las barras del encuadre en
    //                           negro OPACO y el HUD encima del 3D.
    // ========================================================================
    // game3dmin <carpeta> [light] [free]: 'light' cuelga una linterna de la camara (para las pruebas que comparan los
    // PIXELES del juego compilado; las demas miran la forma exacta de la escena: indices, hijos, lo que genera un prefab).
    // 'free': la camara NO declara aspecto (manda el de la ventana), el juego abre en VENTANA (600x600, no 4:3) y el
    // script, en vez de los binds, verifica que screenPoint proyecte con el aspecto de la imagen dibujada (prende la
    // franja solo si da bien). Ver prueba_juego3d_aspecto.w3s
    if (cmd == "game3dmin") {
        std::string dir, tok; ss >> dir;
        bool light = false, freeAspect = false;
        while (ss >> tok) { if (tok == "light") light = true; else if (tok == "free") freeAspect = true; }
        if (dir.empty()) { err = "game3dmin: uso: game3dmin <carpeta> [light] [free]"; return false; }
        std::error_code ec; std::filesystem::create_directories(dir, ec);
        // el script del HUD: minimo pero REAL (Compilar juego rechaza un proyecto sin scripts)
        if (freeAspect) {
          FILE* f = fopen((dir + "/juego3dmin.lua").c_str(), "w");
          if (!f) { err = "game3dmin: no pude escribir el .lua"; return false; }
          // EL ASPECTO DEL JUEGO COMPILADO. screenPoint/screenOf/screenRay (MatrixScreen) proyectan con g_renderAspect,
          // que en el editor lo fija el panel del render y en el juego compilado se quedaba en el 4:3 por defecto: con
          // una ventana de otro aspecto el rayo no pasaba por donde se tocaba. Con pixeles cuadrados, 1 m a la derecha
          // y 1 m arriba del cubo (a la misma distancia de la camara) tienen que dar los MISMOS pixeles. Se mira en el
          // start() (antes del primer cuadro dibujado) y en el cuadro 10; con el bug, en la ventana 1:1 daba 0.75.
          fputs("-- juego 3D minimo: el aspecto de screenPoint en el juego compilado\n"
                "local n, alInicio = 0, 0\n"
                "local function relacion()\n"
                "  local x1 = screenPoint(1, 0, 0)      -- 1 m a la derecha (Lua: Z arriba)\n"
                "  local _, y2 = screenPoint(0, 0, 1)   -- 1 m arriba\n"
                "  if math.abs(y2) < 1 then return 0 end\n"
                "  return math.abs(x1) / math.abs(y2)\n"
                "end\n"
                "function start() alInicio = relacion() end\n"
                "function update(dt)\n"
                "  n = n + 1\n"
                "  if n == 10 then\n"
                "    local r = relacion()\n"
                "    print(string.format('[aspecto] al inicio %.4f, en el cuadro 10 %.4f (tiene que dar 1)', alInicio, r))\n"
                "    show(object(\"franja\"), math.abs(r - 1) < 0.01 and math.abs(alInicio - 1) < 0.01)\n"
                "  end\n"
                "end\n", f);
          fclose(f);
        } else
        { FILE* f = fopen((dir + "/juego3dmin.lua").c_str(), "w");
          if (!f) { err = "game3dmin: no pude escribir el .lua"; return false; }
          // El script NO es decorativo: es el que PRENDE la franja del HUD, y para
          // llegar a prenderla tiene que pasar por los binds COMPARTIDOS que un juego
          // 3D compilado tiene que tener. Si le falta uno, lua corta la ejecucion de
          // update() ahi mismo ("attempt to call a nil value"), la franja no se
          // muestra nunca y juego3dpx falla por pixeles.
          // POR QUE: el runtime registraba BindsGameRegister solo en los caminos 2D
          // (W3dGameLoadUI / W3dGameLoadScene). Un juego 3D carga su escena por
          // otra puerta y arrancaba SIN screen/getPosPx/pressed/sound/setRail/
          // cameraXZ/...: el .lua del juego se caia en la primera llamada, todos los
          // frames, y el juego compilado no se parecia en nada al Play.
          fputs("-- juego 3D minimo (prueba del runtime compilado)\n"
                "-- ojo: los binds que se llaman aca tienen que existir IGUAL en el\n"
                "-- Play del editor y en el binario (ver BindsGame.h).\n"
                "function start() end\n"
                "function update(dt)\n"
                "  local fx, fz, rx, rz = cameraXZ()     -- vivia solo en el editor\n"
                "  local w, h = screen()                 -- set 2D compartido\n"
                "  local v = param(\"loquesea\", 7)        -- idem (alias de propiedad)\n"
                "  local t = target()                    -- nil es respuesta valida\n"
                "  local s = sound(\"no-existe.wav\")      -- nil: no hay wav, pero existe\n"
                "  if fx and w and v == 7 then show(object(\"franja\"), true) end\n"
                "end\n", f);
          fclose(f); }
        extern void RestartScene();
        RestartScene();
        // --- el CUBO: lo unico 3D que tiene que aparecer en la captura ---
        Mesh* cube = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!cube) { err = "game3dmin: NewMesh fallo"; return false; }
        cube->name = "Cubo";
        cube->pos = Vector3(0, 0, 0);
        cube->scale = Vector3(2.0f, 2.0f, 2.0f);
        // --- un SEGUNDO cubo al costado, AFUERA del encuadre 1:1 pero ADENTRO de lo
        //     que se veria con el aspecto de una ventana apaisada. Es el testigo del
        //     letterbox: si el juego respeta el encuadre declarado, este no se ve.
        Mesh* outside = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!outside) { err = "game3dmin: NewMesh (testigo) fallo"; return false; }
        outside->name = "CuboAfuera";
        outside->pos = Vector3(4.5f, 0, 0);
        // --- la CAMARA: mira al cubo y DECLARA su aspecto (1:1) -> con una ventana
        //     apaisada el juego tiene que dibujar barras negras a los costados ---
        Camera* cam = new Camera(NULL, Vector3(0, 0, 8), Vector3(0, 0, 0));
        cam->name = "Camara";
        cam->aspect = freeAspect ? 0.0f : 1.0f;   // 'free': no declara (0) -> manda el aspecto de la ventana
        cam->fov = 45.0f; cam->nearClip = 0.1f; cam->farClip = 100.0f;
        // 'free': el juego abre en VENTANA (600x600: 1:1, distinto del 4:3 por defecto), no en pantalla completa
        if (freeAspect) g_projCompile.windowMode = 0;
        extern Camera* CameraActive; CameraActive = cam;
        // --- el HUD: una franja de color arriba, con el script colgado ---
        UI* ui = new UI(NULL, Vector3(0, 0, 0));
        ui->name = "HUD";
        ui->sameAsRender = true;
        if (!ui->scriptData) ui->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = "juego3dmin.lua";
          // una REFERENCIA por nombre (el `ref_` del editor): asi el script llega a
          // la franja con object("franja") -- que resuelve por REFS, no por nombre
          // de escena -- y de paso queda probado que el runtime compilado tambien
          // resuelve las refs de los scripts.
          e.refs.push_back(std::make_pair(std::string("franja"), std::string("Franja")));
          ui->scriptData->scripts.push_back(e); }
        // la franja va JUSTO EN EL CENTRO, encima del cubo: asi el pixel del medio
        // prueba que el HUD queda por ARRIBA del 3D (y no tapado por el).
        Rect2D* stripe = new Rect2D(ui, Vector3(0.0f, 0.0f, 0.0f));
        stripe->name = "Franja";
        stripe->width = 200.0f; stripe->height = 60.0f;
        stripe->color[0] = 0.0f; stripe->color[1] = 1.0f; stripe->color[2] = 0.0f; stripe->color[3] = 1.0f;
        // ARRANCA OCULTA a proposito: la prende el .lua de arriba, y solo si los binds
        // compartidos existen de verdad en el binario. Asi el pixel verde del HUD deja
        // de probar solo "el 2D va encima del 3D" y prueba ademas "los scripts del
        // juego compilado corren con la MISMA API que en el Play".
        stripe->visible = false;
        // --- con 'light', una LINTERNA colgada de la camara. El juego compilado dibuja SIEMPRE en modo Render
        //     (w3drun.cpp), y ahi una escena sin luces solo tiene el ambiente del fondo -casi negro-: el Play del editor
        //     la veia con la luz de su vista previa y la comparacion de pixeles fallaba por la escena, no por el runtime ---
        if (light) { Light* lamp = Light::Create(cam, 0.0f, 0.0f, 0.0f); if (lamp) lamp->name = "Linterna"; }
        DeselectAll(); ActiveObj = NULL;
        printf("      [juego3dmin] cubo + camara%s (%s) + HUD con script en '%s'\n", light ? " con linterna" : "",
               freeAspect ? "sin aspecto declarado, en ventana" : "aspecto 1:1", dir.c_str());
        return true;
    }

    // ---- examplecube <carpeta> : el EJEMPLO del cubo (Whisk3D-Examples/w3d_format/cubo): un cubo que gira con su
    //      script (rotate.lua, colgado del cubo: self() es el cubo), la camara y una luz (sin UI: no le hace falta). Despues
    //      "guardarw3d <carpeta>/cubo.w3d" lo deja en un solo archivo (el .lua va adentro) ----
    if (cmd == "examplecube") {
        std::string dir; ss >> dir;
        if (dir.empty()) { err = "examplecube: uso: examplecube <carpeta> [r g b]"; return false; }
        float lightRGB[3] = { -1.0f, -1.0f, -1.0f };   // (opcional: el color de la luz, 0..1)
        ss >> lightRGB[0] >> lightRGB[1] >> lightRGB[2];
        std::error_code ec; std::filesystem::create_directories(dir, ec);
        const std::string lua = dir + "/rotate.lua";
        { FILE* f = fopen(lua.c_str(), "w");
          if (!f) { err = "examplecube: no pude escribir el .lua"; return false; }
          fputs("-- gira el cubo: este script esta colgado del cubo, asi que yo() es el cubo.\n"
                "-- actualizar(dt) corre una vez por cuadro; dt son los segundos desde el anterior,\n"
                "-- asi gira igual de rapido a 60 cuadros por segundo que a 20.\n"
                "local VEL_X = 25   -- grados por segundo, sobre el eje X\n"
                "local VEL_Z = 45   -- y sobre el Z (el de arriba)\n"
                "\n"
                "function update(dt)\n"
                "  rotate(self(), VEL_X * dt, 0, VEL_Z * dt)\n"
                "end\n", f);
          fclose(f); }
        extern void RestartScene();
        RestartScene();
        Mesh* cube = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!cube) { err = "examplecube: NewMesh fallo"; return false; }
        cube->SetNameObj("Cubo");
        if (!cube->scriptData) cube->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = lua; cube->scriptData->scripts.push_back(e); }
        Light* light = Light::Create(NULL, 3.0f, 4.0f, 5.0f);
        light->SetNameObj("Luz");
        if (lightRGB[2] >= 0.0f) { light->diffuse[0] = lightRGB[0]; light->diffuse[1] = lightRGB[1]; light->diffuse[2] = lightRGB[2]; }
        // (el tercer parametro es la rotacion en grados: inclinada hacia abajo para mirar al cubo, atan(1.5/6) = 14)
        Camera* cam = new Camera(NULL, Vector3(0, 1.5f, 6), Vector3(-14.0f, 0, 0));
        cam->SetNameObj("Camara");
        cam->fov = 50.0f; cam->nearClip = 0.1f; cam->farClip = 100.0f;
        extern Camera* CameraActive; CameraActive = cam;
        DeselectAll(); ActiveObj = NULL;
        printf("      [ejemplocubo] cubo (con girar.lua) + luz + camara en '%s'\n", dir.c_str());
        return true;
    }

    // ---- exampleclock <carpeta> : el EJEMPLO del reloj (Whisk3D-Examples/w3d_format/reloj): una esfera con las 12 marcas
    //      y una AGUJA que da una vuelta por minuto, con la HORA DEL SISTEMA (unixTime/date de lua). El script (reloj.lua,
    //      colgado de la aguja) guarda la hora de arranque en start() y en cada cuadro calcula cuanto paso: gira la aguja
    //      (60 segundos = 360 grados, y vuelve a cero) y escribe abajo las horas, minutos y segundos que lleva corriendo,
    //      con la hora de ahora. Despues "savew3d <carpeta>/reloj.w3d" lo deja en un solo archivo (el .lua va adentro) ----
    if (cmd == "exampleclock") {
        std::string dir; ss >> dir;
        if (dir.empty()) { err = "exampleclock: uso: exampleclock <carpeta>"; return false; }
        std::error_code ec; std::filesystem::create_directories(dir, ec);
        const std::string lua = dir + "/reloj.lua";
        { FILE* f = fopen(lua.c_str(), "w");
          if (!f) { err = "exampleclock: no pude escribir el .lua"; return false; }
          fputs("-- UN RELOJ que mide cuanto tiempo lleva corriendo el juego (o el Play del editor).\n"
                "-- Este script esta colgado de la AGUJA: un objeto vacio en el centro de la esfera, con la varilla de hija.\n"
                "-- self() es la aguja, asi que girarla gira la varilla alrededor del centro.\n"
                "--\n"
                "-- unixTimeSec() da la hora del sistema como tiempo UNIX: los segundos desde el 1/1/1970 en UTC, con decimales.\n"
                "-- start() guarda la hora de arranque; en cada cuadro, lo que paso es la de ahora menos esa.\n"
                "-- Es la hora de PARED: mide el tiempo real aunque el juego vaya lento o se trabe un cuadro.\n"
                "\n"
                "local inicio      -- la hora de arranque\n"
                "local mensaje     -- el texto de abajo\n"
                "\n"
                "function start()\n"
                "  inicio = unixTimeSec()\n"
                "  mensaje = find(\"Mensaje\")\n"
                "end\n"
                "\n"
                "function update(dt)\n"
                "  local t = unixTimeSec() - inicio    -- los segundos que pasaron, con decimales\n"
                "  -- LA AGUJA: 60 segundos = una vuelta (360 grados), 6 grados por segundo. El resto (%) la vuelve a cero\n"
                "  -- cada minuto. Gira sobre el eje que apunta a la camara; el signo la hace ir como las agujas del reloj.\n"
                "  setRotation(self(), 0, -(t % 60) * 6, 0)\n"
                "  -- EL MENSAJE: las horas, minutos y segundos que pasaron, y la hora de ahora (local y en UTC)\n"
                "  local h = math.floor(t / 3600)\n"
                "  local m = math.floor(t / 60) % 60\n"
                "  local s = math.floor(t) % 60\n"
                "  local ahora = date()            -- la hora local de la maquina\n"
                "  local utc = date(nil, true)     -- la misma, en UTC\n"
                "  setText(mensaje, string.format(\"Corriendo hace %d h %02d min %02d s     Son las %02d:%02d:%02d (UTC %02d:%02d)\",\n"
                "                                 h, m, s, ahora.hour, ahora.min, ahora.sec, utc.hour, utc.min))\n"
                "end\n", f);
          fclose(f); }
        extern void RestartScene();
        RestartScene();
        // los MATERIALES (uno por color, compartidos) y como se le pone uno a la malla (su primera parte)
        struct Paint {
            static Material* New(const char* nom, float r, float g, float b) {
                Material* mt = FactoryMaterial(new Material(nom));
                mt->diffuse[0] = r; mt->diffuse[1] = g; mt->diffuse[2] = b; mt->diffuse[3] = 1.0f;
                return mt;
            }
            static void On(Mesh* m, Material* mt) {
                if (!m->materialsGroup.empty()) { m->materialsGroup[0].material = mt; m->materialsGroup[0].name = mt->name; }
            }
        };
        Material* matFace = Paint::New("Esfera", 0.92f, 0.90f, 0.84f);
        Material* matMark = Paint::New("Marca", 0.15f, 0.15f, 0.18f);
        Material* matHand = Paint::New("Aguja", 0.85f, 0.12f, 0.10f);
        // LA ESFERA: un cilindro chato que mira a la camara (su eje, el Y, se acuesta sobre el Z)
        Mesh* face = (Mesh*)NewMesh(MeshType(MeshType::cylinder), NULL, false);
        if (!face) { err = "exampleclock: NewMesh (esfera) fallo"; return false; }
        face->SetNameObj("Esfera");
        face->meshVerts = 48; face->Regenerate();   // redonda (el cilindro de fabrica tiene 8 lados)
        face->SetRotEuler(Vector3(90.0f, 0.0f, 0.0f));
        face->scale = Vector3(1.2f, 0.04f, 1.2f);
        Paint::On(face, matFace);
        // las 12 MARCAS de las horas (las de 12, 3, 6 y 9, mas grandes)
        for (int i = 0; i < 12; i++) {
            Mesh* mk = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            if (!mk) { err = "exampleclock: NewMesh (marca) fallo"; return false; }
            char nom[16]; snprintf(nom, sizeof(nom), "Marca%d", i == 0 ? 12 : i);
            mk->SetNameObj(nom);
            const float a = (float)i * 30.0f * 3.14159265f / 180.0f;
            mk->pos = Vector3(sinf(a) * 1.02f, cosf(a) * 1.02f, 0.06f);
            const float s = (i % 3 == 0) ? 0.06f : 0.035f;
            mk->scale = Vector3(s, s, 0.02f);
            Paint::On(mk, matMark);
        }
        // LA AGUJA: un vacio en el centro (el pivote: girarlo gira la varilla alrededor del centro), con la varilla de hija
        Empty* hand = new Empty(NULL, Vector3(0.0f, 0.0f, 0.09f));
        hand->SetNameObj("Aguja");
        Mesh* rod = (Mesh*)NewMesh(MeshType(MeshType::cube), hand, false);
        if (!rod) { err = "exampleclock: NewMesh (varilla) fallo"; return false; }
        rod->SetNameObj("Varilla");
        rod->pos = Vector3(0.0f, 0.45f, 0.0f);
        rod->scale = Vector3(0.025f, 0.45f, 0.02f);
        Paint::On(rod, matHand);
        if (!hand->scriptData) hand->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = lua; hand->scriptData->scripts.push_back(e); }
        // el BOTON del centro (tapa el pivote)
        Mesh* hub = (Mesh*)NewMesh(MeshType(MeshType::cylinder), NULL, false);
        if (!hub) { err = "exampleclock: NewMesh (centro) fallo"; return false; }
        hub->SetNameObj("Centro");
        hub->meshVerts = 24; hub->Regenerate();
        hub->SetRotEuler(Vector3(90.0f, 0.0f, 0.0f));
        hub->pos = Vector3(0.0f, 0.0f, 0.12f);
        hub->scale = Vector3(0.06f, 0.03f, 0.06f);
        Paint::On(hub, matMark);
        Light* light = Light::Create(NULL, 1.5f, 2.0f, 4.0f);
        light->SetNameObj("Luz");
        // la CAMARA, de frente a la esfera
        Camera* cam = new Camera(NULL, Vector3(0.0f, 0.0f, 4.3f), Vector3(0.0f, 0.0f, 0.0f));
        cam->SetNameObj("Camara");
        cam->fov = 45.0f; cam->nearClip = 0.1f; cam->farClip = 100.0f;
        extern Camera* CameraActive; CameraActive = cam;
        // el HUD: el MENSAJE abajo (pos en fraccion de la pantalla, centro = 0,0 e y para abajo)
        UI* ui = new UI(NULL, Vector3(0, 0, 0));
        ui->SetNameObj("HUD");
        ui->sameAsRender = true;
        Text2D* msg = new Text2D(ui, Vector3(0.0f, 0.43f, 0.0f));
        msg->SetNameObj("Mensaje");
        msg->text = "";
        msg->size = 20.0f;
        msg->color[0] = 1.0f; msg->color[1] = 1.0f; msg->color[2] = 1.0f; msg->color[3] = 1.0f;
        DeselectAll(); ActiveObj = NULL;
        printf("      [ejemploreloj] esfera + 12 marcas + aguja (con reloj.lua) + luz + camara + mensaje en '%s'\n", dir.c_str());
        return true;
    }

    // game3dpx <carpeta> <nombre> [hud]: 'hud' (para un juego de "game3dmin ... free", sin aspecto declarado) no mira la
    // banda del encuadre -no hay letterbox-: solo que el 3D se dibuje y que el script haya prendido la franja
    if (cmd == "game3dpx") {
        std::string dir, name, mode; ss >> dir >> name >> mode;
        const bool onlyHud = (mode == "hud");
        if (dir.empty() || name.empty()) { err = "game3dpx: uso: game3dpx <carpeta> <nombre> [hud]"; return false; }
        const std::string bin = dir + "/build/linux/" + name;
        if (!w3dFileSystem::FileExists(bin)) {
            err = "game3dpx: no existe el binario compilado '" + bin + "'"; return false;
        }
        const std::string png = dir + "/captura.png";
        std::filesystem::remove(png);
        // la ventana del juego: APAISADA a proposito (640x480 con aspecto declarado 1:1
        // da pillarbox), sin bordes y con la captura pedida por variables de entorno.
        char cmdRun[2200];
        snprintf(cmdRun, sizeof(cmdRun),
                 "cd \"%s/build/linux\" && W3D_CAPTURE=\"%s\" W3D_CAPTURE_FRAME=20 "
                 "timeout 120 ./%s > /dev/null 2>&1",
                 dir.c_str(), png.c_str(), name.c_str());
        if (system(cmdRun) != 0) { err = "game3dpx: el juego no corrio (ver la salida)"; return false; }
        unsigned char* px = 0; int iw = 0, ih = 0;
        if (!w3dEngine::DecodeImage(png.c_str(), &px, &iw, &ih) || !px || iw < 8 || ih < 8) {
            err = "game3dpx: el juego no dejo la captura (no dibujo ningun frame)"; return false;
        }
        // la captura viene top-left (SavePNG ya hizo el flip)
        struct LP {
            static void Get(const unsigned char* p, int w, int h, float fx, float fy, unsigned char* out) {
                int x = (int)(fx * (float)w); if (x < 0) x = 0; if (x >= w) x = w - 1;
                int y = (int)(fy * (float)h); if (y < 0) y = 0; if (y >= h) y = h - 1;
                const unsigned char* q = p + ((size_t)y * w + x) * 4;
                out[0] = q[0]; out[1] = q[1]; out[2] = q[2]; out[3] = q[3];
            }
            static int Sum(const unsigned char* c) { return (int)c[0] + c[1] + c[2]; }
        };
        unsigned char center[4], band[4], hud[4];
        LP::Get(px, iw, ih, 0.50f, 0.30f, center);   // el cubo (arriba de la franja del HUD)
        LP::Get(px, iw, ih, 0.88f, 0.50f, band);     // ahi cae el cubo TESTIGO, fuera del encuadre
        LP::Get(px, iw, ih, 0.50f, 0.50f, hud);      // la franja verde del HUD, sobre el cubo
        bool okCube = LP::Sum(center) > 30;                    // hay geometria dibujada
        bool okBand = onlyHud || LP::Sum(band) == 0;           // negro OPACO: el testigo NO se ve
        bool okHud  = (hud[1] > 150 && hud[0] < 120 && hud[2] < 120);  // verde del HUD
        printf("      [juego3dpx] %dx%d | cubo rgb=%d,%d,%d %s | banda rgb=%d,%d,%d %s | "
               "hud rgb=%d,%d,%d %s\n", iw, ih,
               center[0], center[1], center[2], okCube  ? "OK" : "<-- MAL (escena 3D EN NEGRO)",
               band[0],  band[1],  band[2],  onlyHud ? "(no se mira)" : okBand ? "OK" : "<-- MAL (se ve fuera del encuadre)",
               hud[0],    hud[1],    hud[2],    okHud   ? "OK" : onlyHud ? "<-- MAL (el script no prendio la franja: "
                                                                 "ver [aspecto] en el whisk3d.log del juego)"
                                                               : "<-- MAL (HUD no esta encima)");
        w3dEngine::FreeImage(px);
        if (!okCube || !okBand || !okHud) {
            err = "game3dpx: el juego compilado NO dibuja lo que dibuja el Play "
                  "(ver la captura en " + png + ")";
            return false;
        }
        printf("      [juego3dpx] OK (el binario dibuja la escena 3D, el encuadre y el HUD)\n");
        return true;
    }

    handled = false;
    return false;
}
