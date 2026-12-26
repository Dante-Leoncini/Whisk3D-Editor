#include "Helpers.h"
#include "ViewPorts/NumInput.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "objects/WrittenShader.h"
#include "objects/ReflectionProbe.h"
#include "io/EditedTexture.h"
#include "render/RenderOptions.h"
#include "render/RealTimeShadows.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropList.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "objects/LightProbe.h"
#include "importers/import_obj.h"
#include "w3dTexture.h"
#include "base/W3dConfig.h"
#include "io/W3dContainer.h"
#include <set>
#include "objects/Camera.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "base/W3dNoNearFar.h"

bool ScriptMaterialsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- camfov : anima el FOV de la camara (canal AnimFov) e interpola entre keyframes ----
    if (cmd == "camfov") {
        extern Camera* CameraActive;
        if (!CameraActive) { err="sin camara activa en la escena"; return false; }
        extern void AnimChannelToggle(Object*, int, int, int);
        extern void ApplyAnimationObjects();
        Camera* c = CameraActive; ActiveObj = c;   // el rombo/keys operan sobre ActiveObj
        CurrentFrame=1;  c->fov=30.0f; AnimChannelToggle(c, AnimFov, AnimX, 1);
        CurrentFrame=20; c->fov=60.0f; AnimChannelToggle(c, AnimFov, AnimX, 20);
        c->fov=-1.0f;                                        // ensuciar
        CurrentFrame=10; ApplyAnimationObjects(); float f10=c->fov;
        CurrentFrame=1;  ApplyAnimationObjects(); float f1=c->fov;
        CurrentFrame=20; ApplyAnimationObjects(); float f20=c->fov;
        printf("      [camfov] fov f1=%.1f f10=%.1f f20=%.1f\n", f1, f10, f20);
        bool okFov = (fabsf(f1-30.0f)<0.5f) && (fabsf(f20-60.0f)<0.5f) && (f10>30.5f && f10<59.5f);
        // near/far (canal AnimClip): near 0.1->0.5, far 100->500
        CurrentFrame=1;  c->nearClip=0.1f; c->farClip=100.0f; AnimChannelToggle(c,AnimClip,AnimX,1); AnimChannelToggle(c,AnimClip,AnimY,1);
        CurrentFrame=20; c->nearClip=0.5f; c->farClip=500.0f; AnimChannelToggle(c,AnimClip,AnimX,20); AnimChannelToggle(c,AnimClip,AnimY,20);
        c->nearClip=c->farClip=-9;
        CurrentFrame=10; ApplyAnimationObjects(); float n10=c->nearClip, fr10=c->farClip;
        printf("      [camfov] near/far medio: near=%.3f far=%.1f\n", n10, fr10);
        bool okClip = (n10>0.1f&&n10<0.5f) && (fr10>100.0f&&fr10<500.0f);
        bool ok = okFov && okClip;
        printf("      [camfov] %s (FOV + near/far animados)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- lightcol : anima el COLOR (diffuse RGB) de una luz (canal AnimColor) ----
    if (cmd == "lightcol") {
        Light* l = NULL;
        if (SceneCollection){ std::vector<Object*> st; st.push_back(SceneCollection);
            while(!st.empty() && !l){ Object* o=st.back(); st.pop_back();
                if(o->getType()==ObjectType::light){ l=(Light*)o; break; }
                for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!l) { err="sin luz en la escena"; return false; }
        extern void AnimChannelToggle(Object*, int, int, int);
        extern void ApplyAnimationObjects();
        ActiveObj = l;
        // frame 1: ROJO (1,0,0) ; frame 20: AZUL (0,0,1)
        CurrentFrame=1;  l->diffuse[0]=1; l->diffuse[1]=0; l->diffuse[2]=0; AnimChannelToggle(l, AnimColor, AnimX, 1);
        CurrentFrame=20; l->diffuse[0]=0; l->diffuse[1]=0; l->diffuse[2]=1; AnimChannelToggle(l, AnimColor, AnimX, 20);
        l->diffuse[0]=l->diffuse[1]=l->diffuse[2]=-1;   // ensuciar
        CurrentFrame=10; ApplyAnimationObjects(); float r10=l->diffuse[0], b10=l->diffuse[2];
        CurrentFrame=1;  ApplyAnimationObjects(); float r1=l->diffuse[0], b1=l->diffuse[2];
        CurrentFrame=20; ApplyAnimationObjects(); float r20=l->diffuse[0], b20=l->diffuse[2];
        printf("      [lightcol] f1(r,b)=(%.2f,%.2f) f10=(%.2f,%.2f) f20=(%.2f,%.2f)\n", r1,b1,r10,b10,r20,b20);
        bool okDiff = (r1>0.9f&&b1<0.1f) && (r20<0.1f&&b20>0.9f) && (r10>0.05f&&r10<0.95f&&b10>0.05f&&b10<0.95f);
        // ambient (AnimAmbient): G 1->0 ; atenuacion constante (AnimAtten/X): 1->3 ; direccional (AnimLightMisc/Y): false->true (escalon)
        CurrentFrame=1;  l->ambient[1]=1; AnimChannelToggle(l,AnimAmbient,AnimX,1);  l->attConstant=1; AnimChannelToggle(l,AnimAtten,AnimX,1);  l->directional=false; AnimChannelToggle(l,AnimLightMisc,AnimY,1);
        CurrentFrame=20; l->ambient[1]=0; AnimChannelToggle(l,AnimAmbient,AnimX,20); l->attConstant=3; AnimChannelToggle(l,AnimAtten,AnimX,20); l->directional=true;  AnimChannelToggle(l,AnimLightMisc,AnimY,20);
        l->ambient[1]=-9; l->attConstant=-9; l->directional=false;
        CurrentFrame=10; ApplyAnimationObjects(); float g10=l->ambient[1], att10=l->attConstant; bool dir10=l->directional;
        printf("      [lightcol] medio: ambientG=%.2f attC=%.2f dir=%d\n", g10, att10, dir10?1:0);
        bool okMore = (g10>0.05f&&g10<0.95f) && (att10>1.05f&&att10<2.95f);   // dir es escalon (0 hasta el frame 20)
        bool ok = okDiff && okMore;
        printf("      [lightcol] %s (diffuse/ambient/atenuacion/direccional animados)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ======================================================================================================
    //  MATERIALES ANIMADOS ("se tendria que poder animar los materiales"): las pistas de material de la animacion de
    //  escena activa (animation/Animation.h: AnimationMaterial, canales AnimMat*) y la fuerza de la emision
    //  (objects/Materials.h). Los canales van por nombre: color alpha emission strength specular roughness metallic
    //  transmission layer ior alphatest linewidth flag; la componente es 0/1/2 = R/G/B, en 'layer' el indice de la capa de
    //  textura y en 'flag' el tilde (AnimMatFlag*). Todo sobre el material ACTIVO (el que muestra la tarjeta Material).
    // ======================================================================================================
    struct MatAnimH {
        static int Chan(const std::string& n) {
            // (flag: la componente es el tilde, AnimMatFlag*: 0 luz, 1 indirecta, 2 color de vertice, 3 filtrado, 4 repetir,
            //  5 reflejo, 6 lineas, 7 culling, 8 reflejos en pantalla)
            static const char* const kNames[13] = { "color", "alpha", "emission", "strength", "specular", "roughness",
                                                    "metallic", "transmission", "layer", "ior", "alphatest", "linewidth", "flag" };
            static const int kChan[13] = { AnimMatColor, AnimMatAlpha, AnimMatEmission, AnimMatEmitStrength, AnimMatSpecular,
                                           AnimMatRoughness, AnimMatMetallic, AnimMatTransmission, AnimMatLayerForce,
                                           AnimMatIOR, AnimMatAlphaTest, AnimMatLineWidth, AnimMatFlag };
            for (int i = 0; i < 13; i++) if (n == kNames[i]) return kChan[i];
            return -1;
        }
        static int Interp(const std::string& n) {
            return n == "constant" ? KfConstant : n == "linear" ? KfLinear : n == "bezier" ? KfBezier : -1;
        }
        // la curva (canal, componente) del material en la animacion de escena activa (NULL = no tiene)
        static AnimProperty* Curve(Material* m, int p, int c) {
            AnimationMaterial* t = W3dMatTrack(ActiveSceneAnim, m, false);
            if (!t) return NULL;
            for (size_t k = 0; k < t->Properties.size(); k++)
                if (t->Properties[k].Property == p && t->Properties[k].component == c) return &t->Properties[k];
            return NULL;
        }
        // un dope sheet nuevo con las filas de hoy (los materiales de las mallas SELECCIONADAS)
        static Timeline* Dope() { Timeline* tl = new Timeline(); tl->Resize(900, 300); tl->BuildDopeRows(); return tl; }
        static bool RowMat(const Timeline::DopeRow& d) { return d.ownerKey.find("/mat#") != std::string::npos; }
        // elige los keyframes de los MATERIALES en el frame f (solo esos: un objeto animado no entra)
        static int PickFrame(Timeline* tl, int f) {
            extern void _DopePickKeyFwd(const std::string&, int, int, int);
            tl->DopeSelectNone();
            int n = 0;
            for (size_t i = 0; i < tl->dopeRows.size(); i++) {
                const Timeline::DopeRow& d = tl->dopeRows[i];
                if (!RowMat(d) || d.propId < 0) continue;
                for (size_t k = 0; k < d.keys.size(); k++) if (d.keys[k] == f) { _DopePickKeyFwd(d.ownerKey, d.propId, d.compId, f); n++; }
            }
            return n;
        }
    };
    // ---- matkey <canal> <comp> <frame> <valor> [constant|linear|bezier] : el valor en el material activo y un keyframe
    //      en ese frame, como el "Insert Keyframe" del menu de la fila (un paso de Ctrl+Z). Un color se keyea entero ----
    if (cmd == "matkey") {
        std::string cn, in; int comp = 0, f = 1; float v = 0.0f; ss >> cn >> comp >> f >> v >> in;
        Material* m = ScriptActiveMaterial();
        const int p = MatAnimH::Chan(cn);
        if (!m || p < 0) { err = "matkey: sin material activo o canal desconocido"; return false; }
        extern bool AnimMatChannelInsertKey(Material*, int, int, int);
        CurrentFrame = f;
        W3dMatChannelSet(m, p, comp, v);
        UndoKeyframesStart();
        const bool ok = AnimMatChannelInsertKey(m, p, comp, f);
        const int ip = MatAnimH::Interp(in);
        AnimProperty* ap = ok ? MatAnimH::Curve(m, p, comp) : NULL;
        if (ap && ip >= 0)
            for (size_t k = 0; k < ap->keyframes.size(); k++) if (ap->keyframes[k].frame == f) ap->keyframes[k].Interpolation = ip;
        UndoKeyframesConfirm();
        if (!ok) { err = "matkey: no se pudo insertar el keyframe"; return false; }
        printf("      [matkey] '%s' %s.%d @%d = %.3f%s%s\n", m->name.c_str(), cn.c_str(), comp, f, v, in.empty() ? "" : " ", in.c_str());
        return true;
    }
    // ---- matset <canal> <comp> <valor> : cambia el valor SIN keyframe (como tocar el numero en el panel) ----
    if (cmd == "matset") {
        std::string cn; int comp = 0; float v = 0.0f; ss >> cn >> comp >> v;
        Material* m = ScriptActiveMaterial();
        const int p = MatAnimH::Chan(cn);
        if (!m || p < 0) { err = "matset: sin material activo o canal desconocido"; return false; }
        W3dMatChannelSet(m, p, comp, v);
        RTInvalidate(); g_redraw = true;
        return true;
    }
    // ---- matchan <canal> <comp> <esperado> [tol] : ASSERT del valor del canal en el material activo ----
    if (cmd == "matchan") {
        std::string cn; int comp = 0; float e = 0.0f, tol = 0.001f; ss >> cn >> comp >> e; if (!(ss >> tol)) tol = 0.001f;
        Material* m = ScriptActiveMaterial();
        const int p = MatAnimH::Chan(cn);
        if (!m || p < 0) { err = "matchan: sin material activo o canal desconocido"; return false; }
        const float got = W3dMatChannelGet(m, p, comp);
        char b[200]; snprintf(b, sizeof b, "matchan '%s' %s.%d @%d = %.4f (esperado %.4f)", m->name.c_str(), cn.c_str(), comp, CurrentFrame, got, e);
        printf("      [%s]\n", b);
        if (fabsf(got - e) > tol) { err = b; return false; }
        return true;
    }
    // ---- matkeys <canal> <comp> <n> : ASSERT de cuantos keyframes tiene esa curva del material activo ----
    if (cmd == "matkeys") {
        std::string cn; int comp = 0, n = 0; ss >> cn >> comp >> n;
        Material* m = ScriptActiveMaterial();
        const int p = MatAnimH::Chan(cn);
        if (!m || p < 0) { err = "matkeys: sin material activo o canal desconocido"; return false; }
        AnimProperty* ap = MatAnimH::Curve(m, p, comp);
        const int has = ap ? (int)ap->keyframes.size() : 0;
        printf("      [matkeys] '%s' %s.%d: %d keyframe(s):", m->name.c_str(), cn.c_str(), comp, has);
        for (int k = 0; k < has; k++) printf(" %d=%.3f/i%d", ap->keyframes.Frame(k), ap->keyframes.Value(k), ap->keyframes.Interp(k));
        printf("\n");
        if (has != n) { char b[96]; snprintf(b, sizeof b, "matkeys: %d keyframes, se esperaban %d", has, n); err = b; return false; }
        return true;
    }
    // ---- matkeystate <canal> <comp> <0|1|2> : el ROMBO de la fila (el gancho del panel: sin animar / animado / key aca) ----
    // ---- matkeytoggle <canal> <comp> : el CLICK en el rombo (pone o saca el keyframe en el frame actual, con Ctrl+Z) ----
    if (cmd == "matkeystate" || cmd == "matkeytoggle") {
        std::string cn; int comp = 0, e = -1; ss >> cn >> comp >> e;
        const int p = MatAnimH::Chan(cn);
        if (!ScriptProps() || p < 0 || !W3dKeyframeState || !W3dKeyframeToggle) { err = cmd + ": sin panel o canal desconocido"; return false; }
        if (cmd == "matkeytoggle") { W3dKeyframeToggle(p, comp); return true; }
        const int has = W3dKeyframeState(p, comp);
        printf("      [matkeystate] %s.%d @%d: %d (esperado %d)\n", cn.c_str(), comp, CurrentFrame, has, e);
        if (has != e) { err = "matkeystate: el rombo no esta como se esperaba"; return false; }
        return true;
    }
    // ---- matgame <frame> : el REPRODUCTOR DEL JUEGO (animScene de lua) toca la animacion de escena activa en ese
    //      frame (manual, como animSceneFrame) y la apaga: lo que deja en el material es lo del juego, no lo del editor ----
    if (cmd == "matgame") {
        float f = 1.0f; ss >> f;
        InitSceneAnimations();
        if (!W3dAnimScenePlay(ActiveSceneAnim, false)) { err = "matgame: no se pudo reproducir la animacion activa"; return false; }
        W3dAnimSceneSet(f);
        W3dAnimSceneTick(0.0f);
        W3dAnimSceneReset();
        return true;
    }
    // ---- matdope <n> : el DOPE SHEET lista n canales de material (los de las mallas seleccionadas) ----
    if (cmd == "matdope") {
        int n = 0; ss >> n;
        Timeline* tl = MatAnimH::Dope();
        int has = 0;
        for (size_t i = 0; i < tl->dopeRows.size(); i++) {
            const Timeline::DopeRow& d = tl->dopeRows[i];
            if (!MatAnimH::RowMat(d)) continue;
            printf("      [matdope] %s '%s' keys:", d.propId < 0 ? "material" : "  canal ", d.name.c_str());
            for (size_t k = 0; k < d.keys.size(); k++) printf(" %d", d.keys[k]);
            printf("\n");
            if (d.propId >= 0) has++;
        }
        delete tl;
        if (has != n) { char b[96]; snprintf(b, sizeof b, "matdope: %d canales de material, se esperaban %d", has, n); err = b; return false; }
        return true;
    }
    // ---- matdopemove <frame> <frame nuevo> : en el dope sheet, elige los keyframes de los materiales en ese frame y los
    //      MUEVE con 'g' + el numero tipeado (el camino de siempre: undo incluido) ----
    // ---- matdopeinterp <frame> <constant|linear|bezier> : la interpolacion de esos keyframes (menu Interpolation) ----
    // ---- matdopedelete <frame> : los borra ('x') ----
    if (cmd == "matdopemove" || cmd == "matdopeinterp" || cmd == "matdopedelete") {
        int f = 0; std::string q; ss >> f >> q;
        Timeline* tl = MatAnimH::Dope();
        const int n = MatAnimH::PickFrame(tl, f);
        if (!n) { delete tl; err = cmd + ": no hay keyframes de material en ese frame"; return false; }
        if (cmd == "matdopemove") {
            char b[24]; snprintf(b, sizeof b, "%d", atoi(q.c_str()) - f);
            tl->DopeMoveStart(Timeline::DOPE_MOV);
            for (const char* c = b; *c; c++) NumInputChar((unsigned char)*c);
            tl->DopeMoveConfirm();
        } else if (cmd == "matdopeinterp") {
            const int ip = MatAnimH::Interp(q);
            if (ip < 0) { delete tl; err = "matdopeinterp: constant|linear|bezier"; return false; }
            tl->SetInterpolationSel(ip);
        } else tl->DopeDeleteSelection();
        printf("      [%s] %d keyframe(s) de material en el frame %d\n", cmd.c_str(), n, f);
        tl->DopeSelectNone();
        delete tl;
        { extern void ApplyAnimationObjects(); ApplyAnimationObjects(); }   // (el material sigue a la curva editada)
        return true;
    }

    // ---- matflags <material> [decal|aditivo|normal] : dump (y assert) de los campos de
    //      material que decidieron el DECAL y la MEZCLA. Sirve para probar el round-trip:
    //      lo que dice el .mtl -> lo que queda en memoria -> lo que se guarda en el .w3d v4. ----
    // ---- matlayer <mat> [add <ruta> | <n> tex <ruta> | <n> uv <k> | <n> mezcla <m> | <n> on|off | <n> del |
    //      capas <N> | <n> es uv <k> mezcla <m>] : las CAPAS DE TEXTURA del material (TexLayer: textura + capa UV
    //      + mezcla), lo mismo que edita la tarjeta Material. Sin argumentos las lista; 'capas N' y 'es' son asserts.
    // ---- matalphacut <mat> [ref | es <ref>] : el recorte por alfa del material (Material::alphaTest, 0 = apagado).
    //      Sin argumento lo imprime; con <ref> lo setea; `es <ref>` ASSERTEA (glTF MASK / alfaCorte del .w3d). ----
    if (cmd == "matalphacut") {
        std::string name, sub; ss >> name >> sub;
        Material* mt = FindMaterialByName(name);
        if (!mt) { err = "matalphacut: no existe el material '" + name + "'"; return false; }
        if (sub == "es") {
            float esp = 0; ss >> esp;
            if (fabsf(mt->alphaTest - esp) > 1e-4f) {
                char b[160]; snprintf(b, sizeof(b), "matalphacut: '%s' tiene alfaCorte %g y se esperaba %g", name.c_str(), mt->alphaTest, esp);
                err = b; return false;
            }
        } else if (!sub.empty()) { mt->alphaTest = (float)atof(sub.c_str()); g_redraw = true; }
        printf("      [matalfa] '%s' alfaCorte=%g transparente=%s\n", name.c_str(), mt->alphaTest, mt->transparent ? "si" : "no");
        return true;
    }
    // ---- matmix <mat> [k | es <k> | textura <ruta> | sintextura] : la MEZCLA DE TEXTURAS del material
    //      (Material::textureB / mixB: una pasada por multitextura, gfx::MixTextures). Sin argumento la imprime;
    //      <k> la setea; `es <k>` ASSERTEA; `textura <ruta>` pone la textura B (la carga si hace falta); `sintextura`
    //      la saca. ----
    if (cmd == "matmix") {
        std::string name, sub; ss >> name >> sub;
        Material* mt = FindMaterialByName(name);
        if (!mt) { err = "matmix: no existe el material '" + name + "'"; return false; }
        if (sub == "es") {
            float esp = 0; ss >> esp;
            if (fabsf(mt->mixB - esp) > 1e-4f) {
                char b[160]; snprintf(b, sizeof(b), "matmix: '%s' tiene mezclaB %g y se esperaba %g", name.c_str(), mt->mixB, esp);
                err = b; return false;
            }
        } else if (sub == "texture") {
            std::string path; ss >> path;
            Texture* t = TextureFind(path);
            const bool taken = (t == NULL);
            if (!t) t = TextureTake(path);
            if (!t) { err = "matmix: no pude cargar la textura '" + path + "'"; return false; }
            TextureSetIn(mt->textureB, t);
            if (taken) TextureRelease(t);   // (la ranura ya tiene la suya)
            g_redraw = true;
        } else if (sub == "notexture") { TextureSetIn(mt->textureB, NULL); g_redraw = true; }
        else if (!sub.empty()) { mt->mixB = (float)atof(sub.c_str()); g_redraw = true; }
        printf("      [matmezcla] '%s' texturaB=%s mezclaB=%g multitextura=%s\n", name.c_str(),
               mt->textureB ? mt->textureB->path.c_str() : "(ninguna)", mt->mixB, w3dEngine::MixTexturesSupported() ? "si" : "no");
        return true;
    }
    // ---- probe add | sonda tam X Y Z | sonda puntos X Y Z | sonda rayos N | sonda hornear : la SONDA DE LUZ activa
    //      (objects/LightProbe.h). 'add' la crea en el cursor 3D (como Add > Light Probe); los tamanos van en ejes INTERNOS ----
    if (cmd == "probe") {
        std::string q; ss >> q;
        if (q == "add") { extern void AddLightProbe(); AddLightProbe(); return true; }
        LightProbe* sl = (ActiveObj && ActiveObj->getType() == ObjectType::lightProbe) ? (LightProbe*)ActiveObj : NULL;
        if (!sl) { err = "probe: el objeto activo no es una sonda de luz"; return false; }
        if (q == "size") { ss >> sl->size[0] >> sl->size[1] >> sl->size[2]; sl->sh.clear(); }
        else if (q == "points") { ss >> sl->points[0] >> sl->points[1] >> sl->points[2]; sl->sh.clear(); }
        else if (q == "rays") { ss >> sl->rays; }
        else if (q == "show") {   // la luz interpolada en un punto del mundo (x y z internos): arriba, abajo y promedio
            float p[3] = { 0, 0, 0 }; ss >> p[0] >> p[1] >> p[2];
            float sh[27];
            if (!LightProbeIn(p, sh)) { printf("      [sonda] (%g %g %g): ninguna sonda lo alcanza\n", p[0], p[1], p[2]); return true; }
            // la luz que llega a una normal hacia ARRIBA (+y) y hacia ABAJO (-y)
            float arr[3], bottom[3];
            for (int k = 0; k < 3; k++) {
                const float c0 = sh[k] * 0.282095f, c1 = sh[3 + k] * 0.488603f, c6 = sh[18 + k] * 0.315392f;
                arr[k] = c0 + c1 - c6; bottom[k] = c0 - c1 - c6;
            }
            printf("      [sonda] (%g %g %g): promedio %.3f %.3f %.3f  arriba %.3f %.3f %.3f  abajo %.3f %.3f %.3f\n", p[0], p[1], p[2],
                   sh[0] * 0.282095f, sh[1] * 0.282095f, sh[2] * 0.282095f, arr[0], arr[1], arr[2], bottom[0], bottom[1], bottom[2]);
            return true;
        }
        else if (q == "bake") {
            std::string reason;
            if (!LightProbeBake(sl, &reason)) { err = "probe: no se horneo: " + reason; return false; }
            int best = 0; float mx = -1.0f;
            for (int i = 0; i < sl->Count(); i++) { const float g = sl->sh[(size_t)i * 27 + 1]; if (g > mx) { mx = g; best = i; } }
            printf("      [sonda] horneada: %d puntos; el mas iluminado (%d) promedio %.3f %.3f %.3f\n", sl->Count(), best,
                   sl->sh[(size_t)best * 27] * 0.282095f, sl->sh[(size_t)best * 27 + 1] * 0.282095f, sl->sh[(size_t)best * 27 + 2] * 0.282095f);
        }
        else { err = "probe: subcomando desconocido '" + q + "'"; return false; }
        g_redraw = true;
        return true;
    }
    // ---- shadows on|off | renderonly <0|1> | dist <m> | cascadas <n> | cortes <a> <b> <c> | borde <m> | desenf <0..1> | res <n> |
    //      suaves 0|1 | int <0..1> | sesgo <x> | estado : LAS SOMBRAS EN TIEMPO REAL (la tarjeta de la pestania Render) ----
    if (cmd == "shadows") {
        std::string q; ss >> q;
        if (q == "on" || q == "off") g_shadows.on = (q == "on");
        else if (q == "renderonly") {
            int v; if (!(ss >> v) || (v != 0 && v != 1)) { err = "shadows renderonly: se espera 0 o 1"; return false; }
            g_shadows.renderOnly = v != 0;
        }
        else if (q == "expect") {
            int v; if (!(ss >> v) || W3dShadowsState() != v) {
                err = "shadows expect: estado del último pase = " + std::to_string(W3dShadowsState()); return false;
            }
        }
        else if (q == "dist") ss >> g_shadows.distance;
        else if (q == "cascades") { ss >> g_shadows.cascades; if (g_shadows.cascades < 1) g_shadows.cascades = 1; if (g_shadows.cascades > 4) g_shadows.cascades = 4; }
        else if (q == "cuts") ss >> g_shadows.cuts[0] >> g_shadows.cuts[1] >> g_shadows.cuts[2];
        else if (q == "border") ss >> g_shadows.border;
        else if (q == "blur") ss >> g_shadows.blur;
        else if (q == "res") ss >> g_shadows.resolution;
        else if (q == "smooth") { int v = 1; ss >> v; g_shadows.smooth = v != 0; }
        else if (q == "int") ss >> g_shadows.intensity;
        else if (q == "color") ss >> g_shadows.color[0] >> g_shadows.color[1] >> g_shadows.color[2];   // (el color de la sombra)
        else if (q == "bias") ss >> g_shadows.bias;
        else if (q == "state") printf("      [sombras] %s, estado %d, %s\n", g_shadows.on ? "on" : "off", W3dShadowsState(),
                                       W3dShadowsWithShaders() ? "cascadas (GPU)" : "proyectada (CPU)");
        else { err = "shadows: subcomando desconocido '" + q + "'"; return false; }
        g_redraw = true;
        return true;
    }
    // ---- objshadow proyecta|recibe|rebota|captador|sondas 0|1 : las banderas de las sombras (y de la luz precalculada) del
    //      objeto activo ----
    // ---- objflags [estatico 0|1] : las banderas del objeto activo (estatico, proyecta, recibe, rebota, captador); con
    //      "estatico v" ASSERTEA esa ----
    if (cmd == "objflags") {
        std::string q; int v = -1; ss >> q >> v;
        if (!ActiveObj) { err = "objflags: no hay objeto activo"; return false; }
        Object* o = ActiveObj;
        printf("      [objflags] '%s' estatico=%d proyecta=%d recibe=%d rebota=%d captador=%d sondas=%d\n", o->name.c_str(),
               (int)o->isStatic, (int)o->projectsShadow, (int)o->receivesShadow, (int)o->bouncesLight, (int)o->catchesShadows,
               (int)o->inProbes);
        if (q == "static" && v >= 0 && (int)o->isStatic != (v != 0)) { err = "objflags: estatico no es el esperado"; return false; }
        return true;
    }
    // ---- objshow 0|1 : PONE la visibilidad del objeto activo (el ojo del outliner) ----
    if (cmd == "objshow") {
        int v = 1; ss >> v;
        if (!ActiveObj) { err = "objshow: no hay objeto activo"; return false; }
        ActiveObj->visible = (v != 0);
        g_redraw = true;
        return true;
    }
    if (cmd == "objshadow") {
        std::string q; int v = 1; ss >> q >> v;
        if (!ActiveObj) { err = "objshadow: no hay objeto activo"; return false; }
        if (q == "projects") ActiveObj->projectsShadow = v != 0;
        else if (q == "receives") ActiveObj->receivesShadow = v != 0;
        else if (q == "bounces") ActiveObj->bouncesLight = v != 0;
        else if (q == "picker") ActiveObj->catchesShadows = v != 0;
        else if (q == "probes") ActiveObj->inProbes = v != 0;
        else { err = "objshadow: proyecta|recibe|rebota|captador|sondas"; return false; }
        g_redraw = true;
        return true;
    }
    // ---- matlightind 0|1 : la LUZ INDIRECTA POR VERTICE del material activo (Material::lightIndirect) ----
    if (cmd == "matlightind") {
        int v = 1; ss >> v;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matlightind: no hay material activo"; return false; }
        mat->lightIndirect = (v != 0);
        g_redraw = true;
        return true;
    }
    // ---- bakelight <ancho> <alto> [muestras] : PRECALCULAR LA ILUMINACION de la malla activa en una textura NUEVA de ese
    //      tamano (la tarjeta "Bake Lighting", de una vez): la luz de lo estatico en su capa UV activa ----
    //      (con [archivo.png] al final, la textura horneada queda escrita ahi para mirarla)
    if (cmd == "bakelight") {
        int w = 256, h = 256, mu = 32; ss >> w >> h >> mu;
        std::string output; ss >> output;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bakelight: no hay malla activa"; return false; }
        extern std::string W3dCreateTextureProject(const std::string&, int, int, int, const float*, bool, std::string&);
        static const float white[4] = { 1, 1, 1, 1 };
        std::string msg;
        const std::string path = W3dCreateTextureProject("Iluminacion", 0, w, h, white, false, msg);
        Texture* t = path.empty() ? NULL : TextureFind(path);
        if (!t) { err = "bakelight: no pude crear la textura: " + msg; return false; }
        extern bool PropsBakeNow(Mesh*, Texture*, int, int, std::string*);
        extern unsigned int w3dGetTicks();
        const unsigned int t0 = w3dGetTicks();
        std::string reason;
        if (!PropsBakeNow(m, t, -1, mu, &reason)) { err = "hornearluz: " + reason; return false; }
        printf("      [hornearluz] '%s' en %dx%d con %d muestras: %u ms\n", m->name.c_str(), w, h, mu, w3dGetTicks() - t0);
        if (!output.empty()) {
            std::vector<unsigned char> png;
            if (!TexEditPNGCurrent(t, png)) { err = "bakelight: no pude codificar la textura"; return false; }
            FILE* f = fopen(output.c_str(), "wb");
            if (!f) { err = "bakelight: no pude escribir " + output; return false; }
            fwrite(&png[0], 1, png.size(), f); fclose(f);
        }
        return true;
    }
    // ---- bakeinto <archivo de la textura> [muestras] [archivo.png] : PRECALCULAR LA ILUMINACION de la malla activa en una
    //      textura que YA EXISTE (la que se elige en la tarjeta: por su nombre de archivo, "textura2.png"). Con archivo.png,
    //      la textura horneada queda escrita ahi ----
    if (cmd == "bakeinto") {
        std::string name, output; int mu = 16; ss >> name >> mu >> output;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bakeinto: no hay malla activa"; return false; }
        Texture* t = NULL;
        for (size_t i = 0; i < Textures.size() && !t; i++) {
            if (!Textures[i]) continue;
            const std::string& pth = Textures[i]->path;
            const size_t b = pth.find_last_of("/\\");
            if ((b == std::string::npos ? pth : pth.substr(b + 1)) == name) t = Textures[i];
        }
        if (!t) { err = "bakeinto: no hay una textura '" + name + "'"; return false; }
        extern bool PropsBakeNow(Mesh*, Texture*, int, int, std::string*);
        std::string reason;
        if (!PropsBakeNow(m, t, -1, mu, &reason)) { err = "hornearen: " + reason; return false; }
        printf("      [hornearen] '%s' en '%s' (%s)\n", m->name.c_str(), name.c_str(), t->path.c_str());
        if (!output.empty()) {
            std::vector<unsigned char> png;
            if (TexEditPNGCurrent(t, png)) { FILE* f = fopen(output.c_str(), "wb"); if (f) { fwrite(&png[0], 1, png.size(), f); fclose(f); } }
        }
        return true;
    }

    if (cmd == "reflectionprobe") {
        float x = 0, y = 0, z = 0; int res = 256; std::string output; ss >> x >> y >> z >> res >> output;
        ReflectionProbe* sr = new ReflectionProbe(NULL, Vector3(x, z, y));
        sr->resolution = res;
        extern unsigned int w3dGetTicks();
        const unsigned t0 = w3dGetTicks();
        std::string reason;
        if (!ReflectionProbeBake(sr, &reason)) { err = "reflectionprobe: " + reason; return false; }
        printf("      [sondareflejo] '%s' horneada en %u ms -> %s\n", sr->name.c_str(), w3dGetTicks() - t0, sr->texture.c_str());
        if (!output.empty()) {
            std::vector<unsigned char> png;
            if (sr->Image() && TexEditPNGCurrent(sr->Image(), png)) { FILE* f = fopen(output.c_str(), "wb"); if (f) { fwrite(&png[0], 1, png.size(), f); fclose(f); } }
        }
        return true;
    }
    // ---- srtype horneada|personalizada|tiempoReal [cerca] [eachSeg] : el TIPO de la sonda de reflejo activa (y lo que la
    //      tapa de cerca, cada cuanto se redibuja la de tiempo real) ----
    if (cmd == "srtype") {
        std::string t; float near = -1.0f, each = -1.0f; ss >> t >> near >> each;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::reflectionProbe) { err = "srtype: el activo no es una sonda de reflejo"; return false; }
        ReflectionProbe* sr = (ReflectionProbe*)ActiveObj;
        sr->type = t == "realTime" ? W3D_REFLECTION_TIME_REAL : t == "custom" ? W3D_REFLECTION_CUSTOMIZED : W3D_REFLECTION_BAKED;
        if (near >= 0.0f) sr->near = near;
        if (each >= 0.0f) sr->eachSeg = each;
        sr->lastMs = 0;
        printf("      [srtipo] '%s' tipo %d cerca %.3f cadaSeg %.3f\n", sr->name.c_str(), sr->type, sr->near, sr->eachSeg);
        g_redraw = true;
        return true;
    }
    // ---- srbake [full] : hornea la sonda de reflejo ACTIVA (la imagen 360 queda en una textura del proyecto, en memoria).
    //      Sin 'full', a 64 px como mucho (las pruebas son del guardado y de la logica, no de la imagen); con 'full', con
    //      SU resolucion (lo que hace el boton Hornear: el convertidor de escenas la usa asi) ----
    if (cmd == "srbake") {
        if (!ActiveObj || ActiveObj->getType() != ObjectType::reflectionProbe) { err = "srbake: el activo no es una sonda de reflejo"; return false; }
        ReflectionProbe* sr = (ReflectionProbe*)ActiveObj;
        std::string q; ss >> q;
        extern unsigned int w3dGetTicks();
        const unsigned t0 = w3dGetTicks();
        if (q != "full" && sr->resolution > 64) sr->resolution = 64;   // (chica: la prueba es del guardado, no de la imagen)
        std::string reason;
        if (!ReflectionProbeBake(sr, &reason)) { err = "srhornear: " + reason; return false; }
        printf("      [srhornear] '%s' %dx%d, %d rayos por pixel, %u ms -> %s\n", sr->name.c_str(), sr->resolution,
               sr->resolution / 2, sr->samples, w3dGetTicks() - t0, sr->texture.c_str());
        return true;
    }
    // ---- srcount <n> : ASERTA cuantas sondas de reflejo hay EN LA ESCENA (una borrada la guarda el Ctrl+Z fuera del
    //      arbol: no cuenta) y que sin ninguna, ningun punto tiene sonda (no refleja ni captura una borrada) ----
    if (cmd == "srcount") {
        int n = -1; ss >> n;
        std::vector<ReflectionProbe*> v; ReflectionProbeList(v);
        const float origin[3] = { 0.0f, 0.0f, 0.0f };
        ReflectionProbe* atOrigin = ReflectionProbeFor(origin, false);
        printf("      [srcount] %d en la escena (esperaba %d); la del origen: %s\n", (int)v.size(), n, atOrigin ? atOrigin->name.c_str() : "none");
        if ((int)v.size() != n) { err = "srcount: no son las esperadas"; return false; }
        if (n == 0 && atOrigin) { err = "srcount: una sonda que no esta en la escena sigue reflejando"; return false; }
        return true;
    }
    // ---- srdump <archivo.png> : la IMAGEN 360 que dibujo la GPU (la sonda de tiempo real activa) a un png ----
    if (cmd == "srdump") {
        std::string output; ss >> output;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::reflectionProbe) { err = "srdump: el activo no es una sonda de reflejo"; return false; }
        ReflectionProbe* sr = (ReflectionProbe*)ActiveObj;
        if (sr->livePx.empty() || !sr->live.iID) { err = "srdump: la GPU todavia no la dibujo"; return false; }
        printf("      [srvolcar] '%s' %dx%d (version %u)\n", sr->name.c_str(), sr->live.width, sr->live.height, sr->version);
        if (!w3dEngine::SavePNG(output.c_str(), &sr->livePx[0], sr->live.width, sr->live.height, false)) { err = "srdump: no pude escribir"; return false; }
        return true;
    }
    // ---- matprobe <material> : el reflejo del material es el de LA SONDA DE REFLEJO MAS CERCANA ----
    if (cmd == "matprobe") {
        std::string n; ss >> n;
        Material* m = NULL;
        for (size_t i = 0; i < Materials.size() && !m; i++) if (Materials[i] && Materials[i]->name == n) m = Materials[i];
        if (!m) { err = "matprobe: no hay un material '" + n + "'"; return false; }
        std::vector<ReflectionProbe*> v; ReflectionProbeList(v);
        Texture* t = v.empty() ? NULL : v[0]->Image();
        if (!t) { err = "matprobe: no hay una sonda horneada"; return false; }
        TextureSetIn(m->texture, t); m->textureOn = true; m->chrome = true; m->reflectMode = 2; m->reflectionProbe = true;
        g_redraw = true;
        return true;
    }
    // ---- matlayersshow : cada material con su textura, sus CAPAS (textura, mezcla, capa UV, prendida, horneada) y las mallas
    //      que lo usan ----
    if (cmd == "matlayersshow") {
        for (size_t i = 0; i < Materials.size(); i++) {
            Material* mm = Materials[i]; if (!mm) continue;
            std::string us;
            struct R { static void Find(Object* o, Material* mm, std::string& us) {
                if (!o) return;
                if (o->getType() == ObjectType::mesh) { Mesh* me = (Mesh*)o;
                    for (size_t g = 0; g < me->materialsGroup.size(); g++) if (me->materialsGroup[g].material == mm) { us += " " + o->name; break; } }
                for (size_t k = 0; k < o->Childrens.size(); k++) Find(o->Childrens[k], mm, us); } };
            R::Find(SceneCollection, mm, us);
            printf("      [matcapasver] '%s'%s tex=%s usuarios:%s\n", mm->name.c_str(), mm == MaterialDefault ? " (DEFECTO)" : "",
                   mm->texture ? mm->texture->path.c_str() : "-", us.c_str());
            for (size_t k = 0; k < mm->layers.size(); k++)
                printf("      [matcapasver]    capa %d: %s mezcla %d uv %d %s%s\n", (int)k, mm->layers[k].tex ? mm->layers[k].tex->path.c_str() : "-",
                       mm->layers[k].blend, mm->layers[k].uvMap, mm->layers[k].on ? "on" : "off", mm->layers[k].baked ? (mm->layers[k].shadowmask ? " horneada shadowmask" : (mm->layers[k].maskSun ? " horneada mascaraSol" : " horneada")) : "");
        }
        return true;
    }
    // ---- texdump <archivo de la textura> <archivo.png> : los pixeles de esa textura (los que tiene en memoria) a un png ----
    if (cmd == "texdump") {
        std::string name, output; ss >> name >> output;
        Texture* t = NULL;
        for (size_t i = 0; i < Textures.size() && !t; i++) {
            if (!Textures[i]) continue;
            const std::string& pth = Textures[i]->path;
            const size_t b = pth.find_last_of("/\\");
            if ((b == std::string::npos ? pth : pth.substr(b + 1)) == name) t = Textures[i];
        }
        if (!t) { err = "texdump: no hay una textura '" + name + "'"; return false; }
        TextureEditable* te = TexEditGet(t);
        std::vector<unsigned char> png;
        if (!te || !TexEditPNGCurrent(t, png)) { err = "texdump: no pude leerla"; return false; }
        FILE* f = fopen(output.c_str(), "wb"); if (f) { fwrite(&png[0], 1, png.size(), f); fclose(f); }
        printf("      [texvolcar] '%s' (%s, iID %u) -> %s\n", name.c_str(), t->path.c_str(), (unsigned)t->iID, output.c_str());
        return true;
    }
    // ---- meshrep : el agrupamiento de la malla activa (posRep) contra sus posiciones distintas (cuantizadas a 1e-4) ----
    if (cmd == "meshrep") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "meshrep: no hay malla activa"; return false; }
        const int nV = m->vertexSize;
        std::set<int> reps; std::set<std::string> pos;
        for (int i = 0; i < nV; i++) {
            if ((int)m->posRep.size() == nV) reps.insert(m->posRep[(size_t)i]);
            int q[3]; for (int k = 0; k < 3; k++) q[k] = (int)floorf(m->vertex[i * 3 + k] * 10000.0f + 0.5f);
            pos.insert(std::string((const char*)q, 12));
        }
        printf("      [mallarep] '%s' %d render-verts, posRep %d (%d grupos), %d posiciones distintas, %d caras, gen %s\n",
               m->name.c_str(), nV, (int)m->posRep.size(), (int)reps.size(), (int)pos.size(), (int)m->faces3d.size(),
               m->genValid ? "si" : "no");
        for (size_t u = 0; u < m->uvMaps.size(); u++)
            printf("      [mallarep]   capa UV %d '%s'%s (render: %s)\n", (int)u, m->uvMaps[u] ? m->uvMaps[u]->name.c_str() : "?",
                   (int)u == m->uvActiveMap ? " (activa)" : "", m->UVOfLayer((int)u) ? "si" : "no");
        for (size_t g = 0; g < m->materialsGroup.size(); g++)
            printf("      [mallarep]   parte %d material '%s'\n", (int)g, m->materialsGroup[g].material ? m->materialsGroup[g].material->name.c_str() : "-");
        return true;
    }
    if (cmd == "matlayer") {
        std::string name, sub;
        ss >> std::ws;
        if (ss.peek() == '"') { ss.get(); std::getline(ss, name, '"'); }
        else ss >> name;
        ss >> sub;
        Material* mt = FindMaterialByName(name);
        if (sub == "baked") {
            mt = mt && mt->bakedConfigured ? mt->baked.data : NULL;
            ss >> sub;
        }
        if (!mt) { err = "matlayer: no existe el material '" + name + "'"; return false; }
        if (sub == "add") {
            std::string path; ss >> path;
            Texture* t = TextureTake(path);
            if (!t) { err = "matlayer: no pude cargar '" + path + "'"; return false; }
            TexLayer tl; tl.tex = t; mt->layers.push_back(tl);
        } else if (sub == "layers") {
            int n = -1; ss >> n;
            if (n >= 0 && (int)mt->layers.size() != n) {
                char b[160]; snprintf(b, sizeof b, "matlayer: '%s' tiene %d capa(s) y se esperaban %d", mt->name.c_str(), (int)mt->layers.size(), n);
                err = b; return false;
            }
        } else if (!sub.empty()) {
            const int n = atoi(sub.c_str());
            if (n < 0 || n >= (int)mt->layers.size()) { err = "matlayer: capa fuera de rango"; return false; }
            TexLayer& cap = mt->layers[(size_t)n];
            std::string op; ss >> op;
            if (op == "tex") { std::string path; ss >> path; Texture* t = TextureTake(path);
                if (!t) { err = "matlayer: no pude cargar '" + path + "'"; return false; } cap.tex = t; }
            else if (op == "uv")     { int k = 0; ss >> k; cap.uvMap = k < 0 ? 0 : k; }
            else if (op == "force") { float f = 1.0f; ss >> f; cap.force = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f); }
            else if (op == "mix") { int m2 = 0; ss >> m2; if (m2 < 0 || m2 >= W3D_LAYER_MIXES) { err = "matlayer: mezcla invalida"; return false; } cap.blend = m2; }
            else if (op == "on")     cap.on = true;
            else if (op == "off")    cap.on = false;
            else if (op == "of")    mt->layers.erase(mt->layers.begin() + n);
            else if (op == "delundo") {   // (como el boton de la tarjeta: con su paso de deshacer)
                UndoMaterialModStart(mt);
                Texture* t = cap.tex; mt->layers.erase(mt->layers.begin() + n); if (t) TextureRelease(t);
                UndoMaterialModCommit();
            }
            else if (op == "es") {
                std::string q; int expected;
                while (ss >> q >> expected) {
                    int real = (q == "uv") ? cap.uvMap : (q == "mix") ? cap.blend : (q == "on") ? (cap.on ? 1 : 0) :
                               (q == "force100") ? (int)(cap.force * 100.0f + 0.5f) : -999;
                    if (real != expected) {
                        char b[160]; snprintf(b, sizeof b, "matlayer: capa %d %s=%d y se esperaba %d", n, q.c_str(), real, expected);
                        err = b; return false;
                    }
                }
            } else { err = "matlayer: operacion desconocida '" + op + "'"; return false; }
        }
        printf("      [matcapa] '%s' %d capa(s)\n", mt->name.c_str(), (int)mt->layers.size());
        for (size_t c = 0; c < mt->layers.size(); c++) {
            const TexLayer& cap = mt->layers[c];
            printf("         [%d] tex='%s' uv=%d mezcla=%d (%s) %s\n", (int)c, (cap.tex ? cap.tex->path.c_str() : "(ninguna)"),
                   cap.uvMap, cap.blend, W3dLayerMixName(cap.blend), cap.on ? "on" : "off");
        }
        g_redraw = true;
        return true;
    }
    if (cmd == "matflags") {
        std::string name, expected; ss >> name >> expected;
        Material* mt = FindMaterialByName(name);
        if (!mt) { err = "matflags: no existe el material '" + name + "'"; return false; }
        printf("      [matflags] '%s' transparente=%s escribeZ=%s sesgo=%.2f ordenPasada=%d mezcla=%d luz=%s"
               " lineas=%s grosorLinea=%.1f\n",
               mt->name.c_str(), mt->transparent ? "si" : "no", mt->depth_write ? "si" : "no",
               mt->depth_bias, mt->order_pass, mt->mix, mt->lighting ? "si" : "no",
               mt->lines ? "si" : "no", mt->thicknessLine);
        // SETTERS: la MISMA logica que el panel de materiales del editor (Properties.cpp),
        // para poder probar desde un .w3s lo que el panel hace con el mouse.
        //   matflags <mat> set decal|nodecal            la receta de calcomania (Materials.cpp)
        //   matflags <mat> set mezcla <n>               modo de mezcla (gfx::Mezcla; 2 = ADITIVO)
        //   matflags <mat> set transparente <0|1>       el tilde Transparent (el desplegable de
        //                                               mezcla solo se ve con el prendido)
        //   matflags <mat> set profundidad <test> <wr>  el desplegable de test/escritura de z
        //   matflags <mat> set sesgo <v> | pasada <n>   sesgoProfundidad / ordenPasada
        if (expected == "set") {
            std::string that2; ss >> that2;
            if (that2 == "decal" || that2 == "nodecal") W3dMaterialApplyDecal(mt, that2 == "decal");
            else if (that2 == "mix") { int v = 0; ss >> v;
                if (v < 0 || v >= (int)w3dEngine::MixCount_) { err = "matflags set mezcla: fuera de rango"; return false; }
                mt->mix = v; }
            else if (that2 == "depth") { int t = 1, w = 1; ss >> t >> w;
                mt->depth_test = (t != 0); mt->depth_write = (w != 0); }
            else if (that2 == "transparent") { int v = 1; ss >> v; mt->transparent = (v != 0); }
            else if (that2 == "bias")  { float v = 0; ss >> v; mt->depth_bias = v; }
            else if (that2 == "pass") { int v = 0; ss >> v;
                if (v < 0 || v > 2) { err = "matflags set pasada: 0..2"; return false; }
                mt->order_pass = v; }
            // lineas <grosor> prende las aristas con ese grosor; nolineas las apaga
            // (la misma logica que el checkbox Lines + Line Width del panel)
            else if (that2 == "lines")   { float v = 0; ss >> v; mt->lines = true;
                if (v >= 1.0f) mt->thicknessLine = v; }
            else if (that2 == "nolines") { mt->lines = false; }
            // pixel / vertice: el sombreado (el desplegable "Sombreado" del panel; solo cambia algo con shaders)
            else if (that2 == "pixel")   { mt->fastShader=false; mt->perPixel=true; }
            else if (that2 == "vertex")  { mt->fastShader=false; mt->perPixel=false; }
            else { err = "matflags set: decal|nodecal|mezcla|profundidad|transparente|sesgo|pasada|lineas|nolineas|pixel|vertice"; return false; }
            printf("      [matflags] set %s aplicado a '%s'\n", that2.c_str(), mt->name.c_str());
            return true;
        }
        if (expected.empty()) return true;
        bool ok = true; const char* that = "";
        if (expected == "decal") {
            that = "decal (transparente, sin escritura de z, sesgo<0, ordenPasada 1)";
            ok = W3dMaterialIsDecal(mt);   // LA receta, compartida con el .mtl y el panel
        } else if (expected == "additive") {
            that = "aditivo (transparente, mezcla = MezclaAdd)";
            ok = mt->transparent && mt->mix == (int)w3dEngine::MixAdd;
        } else if (expected == "normal") {
            that = "normal (escribe z, sin sesgo, ordenPasada 0, mezcla 0)";
            ok = mt->depth_write && mt->depth_bias == 0.0f && mt->order_pass == 0 && mt->mix == 0;
        } else { err = "matflags: esperado desconocido '" + expected + "' (decal/aditivo/normal)"; return false; }
        if (!ok) { err = "matflags: '" + name + "' NO es " + that; return false; }
        printf("      [matflags] assert OK: es %s\n", that);
        return true;
    }
    // ---- mattex <material> [ruta|NADA] : LA RUTA DE TEXTURA de un material, tal como esta
    //      EN MEMORIA (que es lo que se escribe en el .w3d). Contempla la carga DIFERIDA:
    //      recien importado mat->texture sigue NULL y la ruta solo esta en la cola.
    //      Con el segundo argumento es un ASSERT (por SUFIJO, asi el .w3s no depende de la
    //      carpeta desde donde se corre); "NADA" exige que el material no nombre ninguna.
    //      Existe por LA REGRESION DEL CONTENEDOR: un .mtl con dos materiales y el MISMO
    //      map_Kd mandaba la misma cadena dos veces al escritor v4 y del segundo en
    //      adelante la textura terminaba anotada como externa que FALTA. ----
    if (cmd == "mattex") {
        std::string name, expected; ss >> name >> expected;
        Material* mt = FindMaterialByName(name);
        if (!mt) { err = "mattex: no existe el material '" + name + "'"; return false; }
        std::string path = (mt->texture && !mt->texture->path.empty()) ? mt->texture->path
                                                                      : PendingTextureOf(mt);
        printf("      [mattex] '%s' textura='%s' cargada=%s\n", mt->name.c_str(),
               path.c_str(), (mt->textureOn && mt->texture) ? "si" : "no");
        if (expected.empty()) return true;
        if (expected == "NADA") {
            if (!path.empty()) { err = "mattex: '" + name + "' SI nombra una textura: " + path; return false; }
            printf("      [mattex] assert OK: sin textura (a proposito)\n");
            return true;
        }
        // el sufijo tiene que empezar en un LIMITE DE CARPETA, sino "ext:textures/x.png"
        // (una referencia externa que FALTA: justo el bug) pasaria por "textures/x.png".
        size_t cut = (path.size() >= expected.size()) ? path.size() - expected.size() : std::string::npos;
        if (cut == std::string::npos ||
            path.compare(cut, expected.size(), expected) != 0 ||
            (cut > 0 && path[cut - 1] != '/')) {
            err = "mattex: '" + name + "' tiene '" + path + "', se esperaba que terminara en '" + expected + "'";
            return false;
        }
        printf("      [mattex] assert OK: termina en '%s'\n", expected.c_str());
        return true;
    }

    // ---- listdoubleclick : doble click del MOUSE (eventos SDL de verdad) en la primera fila de partes de malla: ERROR si
    //      no quedo renombrando ----
    if (cmd == "listdoubleclick") {
        if (!ScriptProps() || !PropsActive->propMeshParts) { err = "listdoubleclick: sin panel"; return false; }
        Properties* P = PropsActive;
        PropListMeshParts* lp = (PropListMeshParts*)P->propMeshParts->properties[0];
        int yTop = -1;
        for (int yy = P->y; yy < P->y + P->height && yTop < 0; yy++) { int t = 0, h = 0; GroupPropertie* g = NULL;
            if (P->ListIn(yy, &t, &h, &g) == lp) yTop = t; }
        if (yTop < 0) { err = "listdoubleclick: no encuentro la lista"; return false; }
        const int x = P->x + P->PosX + borderGS * 2 + 30, y = yTop + borderGS + (RowHeightGS + gapGS) / 2;
        extern void InputUserSDL3(SDL_Event&); extern bool RenameActive();
        for (int c = 1; c <= 2; c++) {
            SDL_Event ev; memset(&ev, 0, sizeof(ev));
            ev.type = SDL_MOUSEMOTION; ev.motion.x = x; ev.motion.y = y; InputUserSDL3(ev);
            memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEBUTTONDOWN; ev.button.button = SDL_BUTTON_LEFT; ev.button.x = x; ev.button.y = y;
            ev.button.clicks = (Uint8)c; ev.button.state = SDL_PRESSED; InputUserSDL3(ev);
            printf("      [listadobleclick] click %d (down): renombrando=%s\n", c, RenameActive() ? "si" : "no");
            ev.type = SDL_MOUSEBUTTONUP; ev.button.state = SDL_RELEASED; InputUserSDL3(ev);
            { extern TextField* g_activeTextField;
              printf("      [listadobleclick] click %d (up):   renombrando=%s, teclado en el campo=%s\n", c, RenameActive() ? "si" : "no",
                     g_activeTextField ? "si" : "no"); }
            if (rootViewport) rootViewport->Render();
        }
        if (!RenameActive()) { err = "listdoubleclick: con 2 clicks no quedo renombrando"; return false; }
        return true;
    }
    // ---- partslistheight px : la lista de partes de malla con ese alto (como arrastrar su linea de abajo) ----
    if (cmd == "partslistheight") {
        int px = 0; ss >> px;
        if (!ScriptProps() || !PropsActive->propMeshParts || PropsActive->propMeshParts->properties.empty()) { err = "partslistheight: sin la lista"; return false; }
        PropListMeshParts* l = (PropListMeshParts*)PropsActive->propMeshParts->properties[0];
        l->heightPx = px; l->heightFixed = true; l->rowsMax = l->RowsHeight(); l->FitWindow();
        { extern void PropsLayoutDirty(); PropsLayoutDirty(); }
        return true;
    }
    // ---- propstab n : pestania del panel de propiedades (0 = Render/Archivo, 1 = Objeto, 2 = contextual) ----
    if (cmd == "propstab") {
        int n = 0; ss >> n;
        if (!ScriptProps()) { err = "propstab: sin panel de propiedades"; return false; }
        PropsActive->activeTab = n; PropsActive->UpdateTabs();
        return true;
    }
    // ---- propcard archivo|render 0|1 : pliega/despliega una tarjeta del panel (para ver las de abajo en un uishot) ----
    if (cmd == "propcard") {
        std::string which; int open = 1; ss >> which >> open;
        Properties* P = ScriptProps();
        if (!P) { err = "propcard: sin panel de propiedades"; return false; }
        GroupPropertie* g = (which == "file") ? P->propFile : (which == "render") ? P->propRender
                          : (which == "shadows") ? P->propShadows : (which == "material") ? P->propMaterial
                          : (which == "baked") ? P->propBakedCard : (which == "parts") ? P->propMeshParts : (which == "bake") ? P->propBake : NULL;
        if (!g) { err = "propcard: tarjeta desconocida (archivo|render|sombras)"; return false; }
        g->open = (open != 0);
        extern void PropsLayoutDirty(); PropsLayoutDirty();
        return true;
    }
    // ---- matnew : material NUEVO (propio) para la parte 0 de la malla activa (como el boton New del panel) ----
    if (cmd == "matnew") {
        Mesh* m = ScriptActiveMesh(); if (!m || m->materialsGroup.empty()) { err = "matnew: no hay malla activa"; return false; }
        extern Material* NewMaterialInMeshPart(Mesh*, int);
        if (!NewMaterialInMeshPart(m, 0)) { err = "matnew: no se pudo crear"; return false; }
        RTInvalidate();
        return true;
    }
    // ---- matrt rugosidad metalico : los campos del trazado de rayos del material activo ----
    // ---- matshow rugosidad|metalico|alfa <v> | matver emision|base <r> <g> <b> : ASSERTEA el valor del material activo ----
    if (cmd == "matshow") {
        std::string q; ss >> q;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matshow: no hay material activo"; return false; }
        float e[3] = { 0, 0, 0 }; ss >> e[0] >> e[1] >> e[2];
        const float* v = (q == "roughness") ? &mat->rtRoughness : (q == "metallic") ? &mat->rtMetallic :
                         (q == "alpha") ? &mat->diffuse[3] : (q == "emission") ? mat->emission : (q == "base") ? mat->diffuse : NULL;
        if (!v) { err = "matshow rugosidad|metalico|alfa|emision|base"; return false; }
        const int n = (q == "emission" || q == "base") ? 3 : 1;
        printf("      [matver] %s = %g %g %g\n", q.c_str(), v[0], n > 1 ? v[1] : 0.0f, n > 1 ? v[2] : 0.0f);
        for (int i = 0; i < n; i++) if (fabsf(v[i] - e[i]) > 1e-3f) { err = "matver: " + q + " no es el esperado"; return false; }
        return true;
    }
    if (cmd == "matrt") {
        float rug = 0.5f, met = 0.0f; ss >> rug >> met;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matrt: no hay material activo"; return false; }
        mat->rtRoughness = rug; mat->rtMetallic = met;
        RTInvalidate();
        return true;
    }
    // ---- matssr 0|1 : los REFLEJOS EN PANTALLA del material activo ----
    if (cmd == "matssr") {
        int v = 0; ss >> v;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matssr: no hay material activo"; return false; }
        mat->ssr = (v != 0);
        return true;
    }
    // ---- mattrans t : la TRANSMISION del material activo (trazado de rayos: lo que es vidrio, 0..1) ----
    if (cmd == "mattrans") {
        float t = 0.0f; ss >> t;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "mattrans: no hay material activo"; return false; }
        mat->transmission = t;
        RTInvalidate();
        return true;
    }
    // ---- matshader : el SHADER ESCRITO del material activo (objects/WrittenShader.h)
    //        matshader <archivo>            el archivo del disco (y compila)
    //        matshader importar <archivo>   lo copia adentro del proyecto (shaders/) y lo usa
    //        matshader nuevo                uno nuevo adentro del proyecto, con la plantilla
    //        matshader off | on             el tilde
    //        matshader compilar             "Compile" del panel
    //        matshader compila si|no [texto] el resultado (no: el error tiene que decir 'text', ej. el renglon)
    if (cmd == "matshader") {
        std::string a; ss >> a;
        // matshader soporte hay|nohay : si el backend no es asi, lo que sigue de la prueba no aplica (termina bien)
        if (a == "support") {
            std::string q; ss >> q;
            const bool has = w3dEngine::ShadersWritten();
            printf("      [matshader] este backend %s shaders escritos\n", has ? "TIENE" : "no tiene");
            if ((q == "has") != has) gScriptFinishOk = true;
            return true;
        }
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matshader: no hay material activo"; return false; }
        if (a == "off" || a == "on") { mat->shaderOn = (a == "on"); return true; }
        if (a == "check") {   // selector del modelo y creación de un shader desde el panel
            if (!ScriptProps() || !PropsActive->propBtnShaderModel || PropsActive->propBtnShaderModel->hidden) {
                err = "matshader: falta el selector en el panel"; return false;
            }
            extern bool W3dNewShaderForMaterial(Material*);
            if (!W3dNewShaderForMaterial(mat)) { err = "matshader: no se pudo crear el shader"; return false; }
            if (rootViewport) rootViewport->Render();
            return true;
        }
        if (a == "edit") {   // el lapiz del panel: el archivo al primer IDE del layout
            extern bool IDEOpenScript(const std::string& path);
            if (!IDEOpenScript(mat->shaderFile)) { err = "matshader editar: no hay IDE en el layout"; return false; }
            return true;
        }
        if (a == "compile") { W3dShaderMaterialCompile(mat); }
        else if (a == "new") {
            extern bool W3dNewShaderForMaterial(Material*);
            if (!W3dNewShaderForMaterial(mat)) { err = "matshader nuevo: no se pudo (hay proyecto?)"; return false; }
        } else if (a == "compiles") {
            std::string otherwise, text; ss >> otherwise; std::getline(ss, text);
            { size_t p = text.find_first_not_of(" \t"); text = (p == std::string::npos) ? std::string() : text.substr(p); }
            // (con shaders: el programa de la GPU; sin shaders: el @vertex en la CPU, y "compilo" es que no dio error)
            int sh = W3dShaderMaterial(mat);
            if (!w3dEngine::ShadersWritten()) { W3dShaderVertexCPU(mat); sh = (mat->shaderState == 1) ? 1 : 0; }
            printf("      [matshader] %s: estado %d id %d cpu %s %s\n", mat->shaderFile.c_str(), mat->shaderState, sh,
                   mat->shaderCPU ? "si" : "no", mat->shaderError.c_str());
            if (otherwise == "si" && sh <= 0) { err = "matshader: no compilo: " + mat->shaderError; return false; }
            if (otherwise == "no" && sh > 0) { err = "matshader: compilo y se esperaba un error"; return false; }
            if (otherwise == "no" && !text.empty() && mat->shaderError.find(text) == std::string::npos) { err = "matshader: el error no dice '" + text + "'"; return false; }
            return true;
        } else {
            std::string path = a, rest;   // (la ruta hasta el final del renglon: puede tener espacios)
            std::getline(ss, rest);
            if (a == "import") { size_t p = rest.find_first_not_of(" \t"); path = (p == std::string::npos) ? std::string() : rest.substr(p); }
            else path += rest;
            {   // (una ruta RELATIVA del disco, desde la carpeta de la prueba: "shaders/x.glsl" sola seria una entrada del proyecto)
#ifdef _WIN32
                char abs[1024];
                if (_fullpath(abs, path.c_str(), sizeof(abs))) path = abs;
#else
                // (NULL: realpath reserva el lugar; con un arreglo propio, el NDK pide que tenga PATH_MAX)
                if (char* abs = realpath(path.c_str(), NULL)) { path = abs; free(abs); }
#endif
            }
            if (a == "import") path = W3dImportAsset(path, "shaders");
            if (path.empty()) { err = "matshader: falta el archivo"; return false; }
            mat->shaderFile = path; mat->shaderOn = true;
            W3dShaderMaterialCompile(mat);
        }
        printf("      [matshader] %s %s %s\n", mat->shaderFile.c_str(), mat->shaderState == 1 ? "compiled" : "NO compila", mat->shaderError.c_str());
        { extern void RebindMaterialMeshPart(); RebindMaterialMeshPart(); }   // (la tarjeta, como desde el panel)
        g_redraw = true;
        return true;
    }
    // ---- matalpha a [transparente 0|1] : alpha del color difuso del material activo (+ el tilde Transparent) ----
    if (cmd == "matalpha") {
        float a = 1.0f; int tr = -1; ss >> a >> tr;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matalpha: no hay material activo"; return false; }
        mat->diffuse[3] = a; if (tr >= 0) mat->transparent = (tr != 0);
        RTInvalidate();
        return true;
    }
    // ---- texalpha u0 v0 u1 v1 a : alpha (0..1) de un rectangulo de la textura mostrada (recorte para probar sombras) ----
    if (cmd == "texalpha") {
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1, a = 0; ss >> u0 >> v0 >> u1 >> v1 >> a;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texalpha: no hay textura mostrada/editable"; return false; }
        const unsigned char av = (unsigned char)(a * 255.0f + 0.5f);
        int x0 = (int)(u0 * te->w), y0 = (int)(v0 * te->h), x1 = (int)(u1 * te->w), y1 = (int)(v1 * te->h);
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > te->w) x1 = te->w; if (y1 > te->h) y1 = te->h;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) te->rgba[((size_t)y * te->w + x) * 4 + 3] = av;
        te->alpha = true; te->modified = true;
        TexEditUpload(te, x0, y0, x1, y1);
        RTInvalidate();
        return true;
    }
    // ---- propscroll n : rueda del mouse sobre el panel de propiedades n veces (n<0 = hacia arriba) ----
    if (cmd == "propscroll") {
        int n = 1; ss >> n;
        Properties* P = ScriptProps();
        if (!P) { err = "propscroll: sin panel de propiedades"; return false; }
        if (rootViewport) rootViewport->Render();   // el alto del contenido (tope del scroll) se mide al dibujar
        const int mx = P->x + P->width / 2, my = P->y + P->height / 2;
        for (int i = 0; i < (n < 0 ? -n : n); i++) P->event_mouse_wheel(n < 0 ? 1.0f : -1.0f, mx, my);
        return true;
    }
    // ---- matnormal 0|1 : la textura mostrada en el UV editor pasa a ser el NORMAL MAP del material activo (1) o se apaga (0) ----
    if (cmd == "matnormal") {
        int on = 1; ss >> on;
        Material* mat = ScriptActiveMaterial();
        if (!mat) { err = "matnormal: no hay material activo"; return false; }
        if (on) {
            Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
            if (!t) { err = "matnormal: el UV editor no muestra ninguna textura"; return false; }
            mat->normalTexture = t; mat->normalMap = true;
        } else mat->normalMap = false;
        RTInvalidate();
        return true;
    }

    handled = false;
    return false;
}
