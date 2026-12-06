// ============================================================================
//  ScriptUI — el punto de registro de los binds lua del Play. TODOS los binds de
//  JUEGO son COMPARTIDOS con el runtime compilado: viven en BindsGame.{h,cpp} y
//  se registran igual en los dos lados, para que un juego corra identico en Play
//  y compilado. Aca queda el enganche (W3dScriptSetBindExtra) y el hook de
//  redibujo, que si es del editor.
// ============================================================================
#include "script/W3dScript.h"
#include "script/BindsGame.h"        // BindsGameRegister: TODO el set de binds de juego
#include "ar/W3dArView.h"
#include "objects/CameraBase.h"
#include "objects/Objects.h"
#include "render/RenderOptions.h"   // g_redraw / g_objectsMoved (hook de redibujo de los binds del Core)
#include "ui/ViewPorts/ViewPort3D.h"

extern "C" {
#include "lua.h"
}

// nil = visor apagado; false = el visor espera el marcador.
static int ArCameraPosition(lua_State* lua) {
    const CameraBase* pose = NULL;
    if (!W3dArPlayerCamera(pose)) {
        lua_pushnil(lua);
        return 1;
    }
    if (!pose) {
        lua_pushboolean(lua, 0);
        return 1;
    }
    // Los scripts usan Z arriba, como el resto de los binds de transformacion.
    lua_pushnumber(lua, pose->pos.x);
    lua_pushnumber(lua, pose->pos.z);
    lua_pushnumber(lua, pose->pos.y);
    return 3;
}

// Posicion relativa al centro del visor RA, en fracciones de su ancho y alto.
static int ArScreenPoint(lua_State* lua) {
    extern Viewport3D* Viewport3DActive;
    Viewport3D* view = Viewport3DActive;
    if (!view || !W3dArCamera(view) || view->width <= 0 || view->height <= 0) {
        lua_pushnil(lua);
        return 1;
    }
    const Vector3 world((float)lua_tonumber(lua, 1), (float)lua_tonumber(lua, 3),
                        (float)lua_tonumber(lua, 2));
    float x, y;
    if (!view->ProjectPoint(world, x, y)) {
        lua_pushnil(lua);
        return 1;
    }
    lua_pushnumber(lua, x / view->width - 0.5f);
    lua_pushnumber(lua, y / view->height - 0.5f);
    return 2;
}

static void RegisterBindUI(void* Lv) {
    // TODO el set de binds de juego es COMPARTIDO con el runtime compilado y vive
    // en BindsGame.cpp. cameraXZ/target/param se registraban ACA, o sea SOLO
    // en el Play: el mismo .lua tenia tres funciones menos adentro del .deb y el
    // juego compilado reventaba al llamarlas ("attempt to call a nil value"). Se
    // mudaron al set compartido (los dos que tocan objetos, por hook).
    BindsGameRegister(Lv);
    lua_State* lua = static_cast<lua_State*>(Lv);
    lua_pushcfunction(lua, ArCameraPosition);
    lua_setglobal(lua, "arCameraPosition");
    lua_pushcfunction(lua, ArScreenPoint);
    lua_setglobal(lua, "arScreenPoint");
}

// HOOK de redibujo para los binds de OBJETO del Core (setPosition/move/rotate/setScale/...): el
// Core no ve estas variables (son de main/), asi que le pasamos una funcion que las prende. Sin esto
// un cambio hecho desde lua no repinta (el editor es event-driven) y el modificador Espejo con
// target no se regenera.
static void RedrawByScript() {
    g_redraw = true;
    g_objectsMoved = true;
}

// registrar al arrancar (constructor estatico simple: corre antes de main)
namespace { struct RegistryBind { RegistryBind() {
    W3dScriptSetBindExtra(RegisterBindUI);
    W3dScriptSetRedraw(RedrawByScript);
} }; }
static RegistryBind gRegistryBind;
