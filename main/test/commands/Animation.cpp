#include "Helpers.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/MeshEdit.h"
#include "edit/BoneEdit.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "io/W3dZip.h"
#include <algorithm>
#include "objects/Camera.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "animation/Armature2DAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptAnimationCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- animobjdel [prefijo] : UN OBJETO ANIMADO QUE SE BORRA O SE RENOMBRA entre
    //      guardar y abrir. Tres fases:
    //        A) renombrar el objeto y re-guardar: la curva SIGUE al objeto (se guarda con
    //           el nombre nuevo) porque la referencia se escribe al guardar, no al animar.
    //        B) borrar el objeto y re-guardar: no queda curva colgada ni se cuelga nada.
    //        C) el caso feo: un .w3d cuyo bloque "animaciones" nombra un objeto que NO
    //           esta (editado a mano, o borrado por otra rama). Se fabrica parcheando el
    //           project.json adentro del zip. Tiene que ABRIR, avisar y NO colgar la
    //           curva de cualquier homonimo.
    if (cmd == "animobjdel") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animobjdel");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d", f3 = pref + "3.w3d", f4 = pref + "4.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        Mesh* mv = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mv->name = "Vive";  mv->GenerateRender();
        Mesh* mm = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mm->name = "Muere"; mm->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        { AnimationObject a; a.obj = (Object*)mv; a.FirstKeyFrame = 0; a.LastKeyFrame = 0;
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 1, 4.5f);
          a.UpdateFirstLastFrame(); AnimationObjects.push_back(a); }
        { AnimationObject a; a.obj = (Object*)mm; a.FirstKeyFrame = 0; a.LastKeyFrame = 0;
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimY), 1, -8.25f);
          a.UpdateFirstLastFrame(); AnimationObjects.push_back(a); }
        if (!SaveW3D(f1)) { err = "animobjdel: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);
        bool ok = true;
        struct B { static Object* Obj(const char* n) {
            std::vector<Object*> all; if (SceneCollection) W3dAllObjects(SceneCollection, all);
            for (size_t i = 0; i < all.size(); i++) if (all[i]->name == n) return all[i];
            return NULL; } };
        struct C { static int Curves(const char* n) {
            int c = 0;
            for (size_t i = 0; i < AnimationObjects.size(); i++)
                if (AnimationObjects[i].obj && AnimationObjects[i].obj->name == n) c += (int)AnimationObjects[i].Properties.size();
            return c; } };
        printf("      [animobjdel] base: Vive=%d curva(s) Muere=%d curva(s) (esperado 1 y 1)\n", C::Curves("Vive"), C::Curves("Muere"));
        if (C::Curves("Vive") != 1 || C::Curves("Muere") != 1) ok = false;

        // --- A) RENOMBRAR ---
        Object* ov = B::Obj("Vive");
        if (!ov) { err = "animobjdel: no volvio el objeto 'Vive'"; return false; }
        ov->name = "Renombrado";
        if (!SaveW3D(f2)) { err = "animobjdel: fallo el guardado 2"; return false; }
        OpenProjectNow(f2);
        printf("      [animobjdel] renombrado: Renombrado=%d (esperado 1) Vive=%d (esperado 0)\n",
               C::Curves("Renombrado"), C::Curves("Vive"));
        if (C::Curves("Renombrado") != 1 || C::Curves("Vive") != 0) ok = false;

        // --- B) BORRAR ---
        Object* om = B::Obj("Muere");
        if (!om) { err = "animobjdel: no volvio el objeto 'Muere'"; return false; }
        DeselectAll(); om->select = true; ActiveObj = om;
        Remove(false);
        if (!SaveW3D(f3)) { err = "animobjdel: fallo el guardado 3"; return false; }
        OpenProjectNow(f3);
        printf("      [animobjdel] borrado: Muere=%d curva(s) (esperado 0) Renombrado=%d (esperado 1) objeto Muere=%s\n",
               C::Curves("Muere"), C::Curves("Renombrado"), B::Obj("Muere") ? "TODAVIA ESTA" : "no esta");
        if (C::Curves("Muere") != 0 || C::Curves("Renombrado") != 1 || B::Obj("Muere")) ok = false;

        // --- C) EL ARCHIVO NOMBRA UN OBJETO QUE NO EXISTE ---
        //  Se parchea el project.json de f3 renombrando SOLO la referencia del bloque
        //  "animaciones" (el objeto sigue llamandose "Renombrado" en la escena).
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(f3, &ents)) { err = "animobjdel: no pude leer el .w3d como zip"; return false; }
            W3dZipWriter w; bool patched = false;
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "project.json") {
                    std::string txt((const char*)(ents[i].data.empty() ? (const unsigned char*)"" : &ents[i].data[0]), ents[i].data.size());
                    const std::string finds = "\"object\": \"Renombrado\"";
                    size_t p = txt.find(finds);
                    if (p != std::string::npos) {
                        txt.replace(p, finds.size(), "\"object\": \"NoExiste\"");
                        patched = true;
                    }
                    w.AddText(ents[i].name, txt);
                } else w.Add(ents[i].name, ents[i].data);
            }
            printf("      [animobjdel] parche del project.json (referencia a un objeto inexistente): %s\n",
                   patched ? "OK" : "NO ENCONTRE LA REFERENCIA");
            if (!patched) ok = false;
            if (!w.Save(f4)) { err = "animobjdel: no pude escribir el .w3d parcheado"; return false; }
        }
        OpenProjectNow(f4);
        int live = 0;
        for (size_t i = 0; i < AnimationObjects.size(); i++) live += (int)AnimationObjects[i].Properties.size();
        printf("      [animobjdel] archivo con objeto inexistente: abrio, objetos en escena=%s, curvas colgadas=%d (esperado 0)\n",
               B::Obj("Renombrado") ? "OK" : "MAL", live);
        if (!B::Obj("Renombrado") || live != 0) ok = false;
        if (!ok) { err = "animobjdel: el borrado/renombrado de un objeto animado no se maneja bien"; return false; }
        printf("      [animobjdel] OK (renombrar sigue al objeto, borrar no deja curvas, y una referencia rota avisa sin colgar nada)\n");
        return true;
    }

    // ---- animrest [prefijo]: EL OBJETO SE GUARDA EN REPOSO, NO EN LA POSE DEL PLAYHEAD.
    //      Segunda mitad del: ademas de perder las curvas, el .w3d
    //      guardaba {"pos": [...]} con la posicion en la que lo habia dejado el scrub. El
    //      playhead es estado de la SESION: guardar en el frame 50 tiene que dar el MISMO
    //      archivo que guardar sin haber movido el cursor (es lo mismo que ya hacia
    //      W3dRestVertexAnim con la geometria de una malla).
    if (cmd == "animrest") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animrest");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Movil"; m->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        SceneAnimations[0]->startFrame = 1; SceneAnimations[0]->endFrame = 100; SceneAnimations[0]->fps = 30;
        AnimLoadActiveRange();
        { AnimationObject a; a.obj = (Object*)m; a.FirstKeyFrame = 0; a.LastKeyFrame = 0;
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 1, 0.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 100, 40.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimScale, AnimY), 1, 1.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimScale, AnimY), 100, 5.0f);
          a.UpdateFirstLastFrame(); AnimationObjects.push_back(a); }
        // 1) guardado SIN tocar el playhead (cursor en el frame de inicio)
        CurrentFrame = 1;
        ApplyAnimationObjects();
        if (!SaveW3D(f1)) { err = "animrest: fallo el guardado 1"; return false; }
        // 2) el usuario scrubea al frame 50: el objeto se POSA (x ~ 19.8, escalaY ~ 2.98)
        CurrentFrame = 50;
        ApplyAnimationObjects();
        float posedX = m->pos.x, posedSY = m->scale.y;
        bool posed = posedX > 15.0f && posedSY > 2.0f;
        printf("      [animreposo] el scrub al frame 50 posa el objeto: pos.x=%.4f escala.y=%.4f -> %s\n",
               posedX, posedSY, posed ? "OK" : "MAL (el test no estaria probando nada)");
        bool ok = posed;
        if (!SaveW3D(f2)) { err = "animrest: fallo el guardado 2"; return false; }
        // 3) el archivo tiene que ser EL MISMO
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "animrest: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);
          // se compara el CONTENIDO (entradas del zip, con la sesion afuera): el frame actual
          // se guarda A PROPOSITO y cambia el largo del json -> y con el, el CRC y los tamanos
          // de las cabeceras del zip. Comparar el archivo crudo daria distinto sin que el
          // proyecto haya cambiado en nada.
          std::string s1, s2;
          if (!W3dSignatureContent(f1, s1) || !W3dSignatureContent(f2, s2)) { err = "animrest: no pude leer el contenido"; return false; }
          d1.assign(s1.begin(), s1.end()); d2.assign(s2.begin(), s2.end());
          bool equal = (d1.size() == d2.size()); size_t dif = 0;
          if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; dif = i; break; }
          printf("      [animreposo] guardar en el frame 1 y en el frame 50 dan el mismo proyecto: %s (%d vs %d bytes)\n",
                 equal?"OK":"MAL", (int)d1.size(), (int)d2.size());
          if (!equal && d1.size() == d2.size()) {
              size_t from = (dif > 50) ? dif - 50 : 0;
              std::string c1((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)100));
              std::string c2((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)100));
              printf("      [animreposo] frame1 : ...%s...\n      [animreposo] frame50: ...%s...\n", c1.c_str(), c2.c_str());
          }
          if (!equal) ok = false; }
        // 4) GUARDAR NO PUEDE MOVER NADA: el objeto sigue POSADO en la pantalla
        bool intact = (m->pos.x == posedX && m->scale.y == posedSY);
        printf("      [animreposo] el guardado no toco la pose en pantalla: pos.x=%.4f escala.y=%.4f -> %s\n",
               m->pos.x, m->scale.y, intact?"OK":"MAL");
        if (!intact) ok = false;
        // 5) y lo que quedo en el archivo es el CUADRO BASE, no la pose
        OpenProjectNow(f2);
        Object* r = NULL;
        { std::vector<Object*> all; if (SceneCollection) W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size(); i++) if (all[i]->name == "Movil") r = all[i]; }
        if (!r) { err = "animrest: no volvio el objeto"; return false; }
        // al reabrir, el proyecto arranca en su frame de inicio: el objeto esta en el cuadro base
        printf("      [animreposo] reabierto en el cuadro base: pos.x=%.4f (esperado 0) escala.y=%.4f (esperado 1)\n",
               r->pos.x, r->scale.y);
        if (fabsf(r->pos.x) > 1e-4f || fabsf(r->scale.y - 1.0f) > 1e-4f) ok = false;
        if (!ok) { err = "animrest: el .w3d hornea la pose del playhead"; return false; }
        printf("      [animreposo] OK (el playhead no se hornea: mismo archivo desde cualquier frame, y la pose en pantalla no se toca)\n");
        return true;
    }

    // ---- animkind [prefijo]: EL PLAYHEAD NO SE HORNEA, ESTE DONDE ESTE EL TIMELINE.
    //      El guard del guardado (RestAnimObjects) cubria SOLO el kind 0 (animacion de
    //      escena) y el 3 (anim propia de la malla activa): con el timeline parado en un
    //      CLIP DE ARMATURE (kind 1), en "Es un juego" (kind 2), en un CLIP DE ARMATURE 2D
    //      (kind 4) o en la anim propia de OTRA malla (kind 3), se iba con un return y la
    //      pose del scrub se escribia al archivo. En silencio. El caso de regresion era
    //      "objkeyroty 90 / timeline goto 20 / objanimnew / guardarw3d" -> "rot": [0, 89.98, 0].
    //      La pose NO se borra al cambiar de kind (nadie la deshace), asi que el archivo
    //      tiene que salir igual guarde con el timeline donde guarde.
    // ---- sceneactive <nombre>: deja ACTIVA esa animacion de escena en el timeline (kind 0), como elegirla en
    //      el dropdown de la tarjeta Animation. ----
    if (cmd == "sceneactive") {
        std::string n; ss >> n;
        extern int ActiveAnimKind;
        const int idx = W3dAnimSceneIdx(n.c_str());
        if (idx < 0) { err = "sceneactive: no hay una animacion de escena '" + n + "'"; return false; }
        ActiveAnimKind = 0; SetActiveScene(idx); AnimLoadActiveRange();
        printf("      [escenaactiva] '%s' (%d) rango %d..%d\n", n.c_str(), idx, StartFrame, EndFrame);
        return true;
    }
    // ---- camactive [esperada] : la camara ACTIVA y la que dice la pista "Camara activa" en el frame actual ----
    if (cmd == "camactive") {
        std::string expected; ss >> expected;
        // camactiva set <camara> : la elige como activa (como el selector de la tarjeta)
        if (expected == "set") { std::string n; ss >> n; if (g_activeCameraHook) g_activeCameraHook(n.c_str());
            printf("      [camactiva] activa -> '%s'\n", CameraActive ? CameraActive->name.c_str() : "(ninguna)"); return true; }
        // camactiva rombo [click] : estado del rombo de la tarjeta (0 gris,1 tenue,2 key,3 verde) y opcional click
        if (expected == "diamond") { std::string c; ss >> c;
            int e0 = W3dKeyframeState ? W3dKeyframeState(AnimCamActive, 0) : -1;
            if (c == "click" && W3dKeyframeToggle) W3dKeyframeToggle(AnimCamActive, 0);
            int e1 = W3dKeyframeState ? W3dKeyframeState(AnimCamActive, 0) : -1;
            printf("      [camactiva] rombo frame %d: estado %d%s -> %d\n", CurrentFrame, e0, c == "click" ? " (click)" : "", e1);
            return true; }
        extern void ApplyAnimationObjects();
        ApplyAnimationObjects();
        const char* track = W3dCamInFrame(ActiveSceneAnim, CurrentFrame);
        printf("      [camactiva] frame %d: activa '%s' | pista '%s'\n", CurrentFrame,
               CameraActive ? CameraActive->name.c_str() : "(ninguna)", track ? track : "(sin pista)");
        if (!expected.empty() && (!CameraActive || CameraActive->name != expected)) {
            err = "camactive: la activa no es '" + expected + "'"; return false;
        }
        return true;
    }
    if (cmd == "animkind") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animkind");
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm; extern Mesh* ActiveAnimMesh;
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Movil"; m->GenerateRender();
        Mesh* other = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        other->name = "Otra"; other->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        SceneAnimations[0]->startFrame = 1; SceneAnimations[0]->endFrame = 100; SceneAnimations[0]->fps = 30;
        AnimLoadActiveRange();
        { AnimationObject a; a.obj = (Object*)m; a.FirstKeyFrame = 0; a.LastKeyFrame = 0;
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 1, 0.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 100, 40.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimRotation, AnimY), 1, 0.0f);
          SetKeyCurve(ListProperty(a.Properties, AnimRotation, AnimY), 100, 90.0f);
          a.UpdateFirstLastFrame(); AnimationObjects.push_back(a); }
        ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
        CurrentFrame = 1;
        ApplyAnimationObjects();
        std::string f0 = pref + "0.w3d";
        if (!SaveW3D(f0)) { err = "animkind: fallo el guardado del cuadro base"; return false; }
        // el scrub posa el objeto... y la pose sobrevive al cambio de animacion activa
        CurrentFrame = 50;
        ApplyAnimationObjects();
        const float posedX = m->pos.x, posedRY = m->rotEuler.y;
        bool posed = (posedX > 15.0f);
        printf("      [animkind] el scrub al frame 50 posa el objeto: pos.x=%.4f rotY=%.4f -> %s\n",
               posedX, posedRY, posed ? "OK" : "MAL (el test no estaria probando nada)");
        bool ok = posed;
        std::vector<unsigned char> d0;
        if (!w3dFileSystem::ReadFileBytes(f0, d0)) { err = "animkind: no pude releer el .w3d base"; return false; }
        struct K { int kind; const char* that; bool withMesh; };
        static const K cases[] = {
            { 1, "clip de armature",          false },
            { 2, "Es un juego",               false },
            { 3, "anim propia de OTRA malla", true  },
            { 4, "clip de armature 2D",       true  },
        };
        for (int c = 0; c < 4; c++) {
            ActiveAnimKind = cases[c].kind;
            ActiveAnimArm  = NULL;
            ActiveAnimMesh = cases[c].withMesh ? other : NULL;
            char nb[32]; snprintf(nb, sizeof(nb), "k%d.w3d", cases[c].kind);
            std::string fk = pref + nb;
            if (!SaveW3D(fk)) { err = "animkind: fallo un guardado"; return false; }
            std::vector<unsigned char> dk;
            if (!w3dFileSystem::ReadFileBytes(fk, dk)) { err = "animkind: no pude releer un .w3d"; return false; }
            W3dNormalizeProj(dk, f0, fk);
            std::string sk, s0;   // contenido, no bytes del zip (ver W3dSignatureContent)
            if (!W3dSignatureContent(f0, s0) || !W3dSignatureContent(fk, sk)) { err = "animkind: no pude leer el contenido"; return false; }
            bool equal = (s0 == sk);
            printf("      [animkind] timeline en kind %d (%s): mismo archivo que el cuadro base -> %s\n",
                   cases[c].kind, cases[c].that, equal ? "OK" : "MAL (horneo la pose del playhead)");
            if (!equal) ok = false;
        }
        ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
        // y guardar no movio la pose de la pantalla, en ningun kind
        bool intact = (m->pos.x == posedX && m->rotEuler.y == posedRY);
        printf("      [animkind] el guardado no toco la pose en pantalla: pos.x=%.4f rotY=%.4f -> %s\n",
               m->pos.x, m->rotEuler.y, intact ? "OK" : "MAL");
        if (!intact) ok = false;
        if (!ok) { err = "animkind: el .w3d hornea la pose del playhead segun donde este parado el timeline"; return false; }
        printf("      [animkind] OK (el guard del guardado ya no depende del ActiveAnimKind)\n");
        return true;
    }

    // ---- animscenenoact [prefijo] : LA ANIMACION DE ESCENA QUE YA NO ES LA ACTIVA.
    //      Hermano del animkind por el otro lado: el guard recorria SOLO AnimationObjects,
    //      o sea las curvas de la escena ACTIVA. Si el usuario scrubea en "Scene", cambia la
    //      animacion activa a otra (SetActiveScene hace swap de curvas, y los objetos
    //      quedan POSADOS donde los dejo el playhead) y guarda, los objetos que anima la
    //      escena vieja se horneaban igual. Ahora se cubren TODAS las animaciones de escena,
    //      cada una con SU cuadro de inicio.
    if (cmd == "animscenenoact") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animscenenoact");
        std::string f1 = pref + "1.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm; extern Mesh* ActiveAnimMesh;
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Movil"; m->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        // la escena "Scene" arranca en el cuadro 10 (asi el cuadro base NO es el 1: se ve
        // que el reposo sale del startFrame DE ESA escena y no de un default)
        SceneAnimations[0]->startFrame = 10; SceneAnimations[0]->endFrame = 100; SceneAnimations[0]->fps = 30;
        AnimLoadActiveRange();
        { AnimationObject a; a.obj = (Object*)m; a.FirstKeyFrame = 0; a.LastKeyFrame = 0;
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 10, 2.5f);
          SetKeyCurve(ListProperty(a.Properties, AnimPosition, AnimX), 100, 40.0f);
          a.UpdateFirstLastFrame(); AnimationObjects.push_back(a); }
        ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
        CurrentFrame = 60;
        ApplyAnimationObjects();
        const float posedX = m->pos.x;
        bool posed = (posedX > 15.0f);
        printf("      [animescnoact] el scrub al frame 60 posa el objeto: pos.x=%.4f -> %s\n",
               posedX, posed ? "OK" : "MAL (el test no estaria probando nada)");
        bool ok = posed;
        // el usuario cambia de animacion de escena: las curvas se van al SceneAnimation
        // (swap) pero el objeto se queda POSADO en la pantalla
        int e1 = NewScene();
        RenameActiveScene("Otra");
        AnimLoadActiveRange();
        ApplyAnimationObjects();
        bool stillP = (m->pos.x == posedX) && (ActiveSceneAnim == e1) && AnimationObjects.empty();
        printf("      [animescnoact] con la escena '%s' activa el objeto SIGUE posado: pos.x=%.4f curvas vivas=%d -> %s\n",
               ActiveSceneName(), m->pos.x, (int)AnimationObjects.size(), stillP ? "OK" : "MAL");
        if (!stillP) ok = false;
        if (!SaveW3D(f1)) { err = "animscenenoact: fallo el guardado"; return false; }
        bool intact = (m->pos.x == posedX);
        printf("      [animescnoact] el guardado no toco la pose en pantalla: pos.x=%.4f -> %s\n",
               m->pos.x, intact ? "OK" : "MAL");
        if (!intact) ok = false;
        // lo que quedo EN EL ARCHIVO tiene que ser el cuadro base de la escena "Scene" (2.5)
        OpenProjectNow(f1);
        Object* r = NULL;
        { std::vector<Object*> all; if (SceneCollection) W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size(); i++) if (all[i]->name == "Movil") r = all[i]; }
        if (!r) { err = "animscenenoact: no volvio el objeto"; return false; }
        printf("      [animescnoact] en el archivo quedo pos.x=%.4f (esperado 2.5, el cuadro 10 de 'Scene')\n", r->pos.x);
        if (fabsf(r->pos.x - 2.5f) > 1e-4f) ok = false;
        if (!ok) { err = "animscenenoact: la animacion de escena NO activa hornea la pose del playhead"; return false; }
        printf("      [animescnoact] OK (el reposo cubre todas las animaciones de escena, cada una con su cuadro de inicio)\n");
        return true;
    }

    // ============================================================================
    //  LOS COMANDOS PREEXISTENTES TAMBIEN GUARDAN POSICIONES. 'layerorder'/'layerindices'/
    //  'cliporder' cubren los pasos de RENAME y de REORDENAR, pero nadie habia auditado los
    //  comandos VIEJOS: cuatro de ellos se quedaban con un INDICE (o con un vector PARALELO
    //  POSICIONAL) a una lista de familia (2) -esas cuyo "-" no empuja ningun paso de undo- y
    //  el Ctrl+Z aplicaba al elemento equivocado. Silencioso, sin crash. Un test por caso:
    //    kfvaidx     -> KeyframesUndo::vfIdx      (indice en Mesh::animations)
    //    geovaidx    -> MeshGeoUndo::vanims       (paralelo a Mesh::animations)
    //    armtracks   -> BonesUndo::tracks         (paralelo a Armature::animations)
    //    arm2dtracks -> Bones2DUndo::tracks2d     (paralelo a Armature2D::anims)
    //  Ver la TABLA de clasificacion de miembros en Undo.h.
    // ============================================================================

    // ---- helpers compartidos por los cuatro (C++03: struct con estaticos) ----------------
    if (cmd == "kfvaidx" || cmd == "geovaidx") {
        bool ok = true;
        extern void RestartScene();
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern int  VertexAnimSetKey(VertexAnimation&, int, const GLfloat*, const GLbyte*, const GLfloat*, int);
        extern void _DeleteVertexFwdAnim(Mesh*);   // el boton "-" REAL de la vertex anim (Properties.cpp)
        struct Loc {
            // "'V0'[f1:x10] 'V1'[f1:x20, f5:x99]" : nombre + (cuadro, x del vert 0) de cada keyframe
            static std::string Dump(Mesh* m) {
                std::string s;
                for (size_t i = 0; i < m->animations.size(); i++) {
                    VertexAnimation* an = m->animations[i]; if (!an) continue;
                    if (i) s += " ";
                    s += "'" + an->name + "'[";
                    for (size_t k = 0; k < an->frames.size(); k++) {
                        char b[64];
                        sprintf(b, "%sf%d:x%.0f", k ? ", " : "", an->frames[k]->frame,
                                an->frames[k]->positions ? (double)an->frames[k]->positions[0] : -1.0);
                        s += b;
                    }
                    s += "]";
                }
                return s;
            }
            // una vertex anim con UN keyframe en 'frame' cuyos vertices valen todos 'x'
            static VertexAnimation* New(Mesh* m, const char* n, int frame, float x) {
                VertexAnimation* an = new VertexAnimation(m, n); an->target = m;
                NewActiveVertexAnimation(m, an);   // la agrega a m->animations + registra el controlador
                std::vector<GLfloat> buf((size_t)m->vertexSize * 3, x);
                VertexAnimSetKey(*an, frame, &buf[0], NULL, NULL, KfLinear);
                return an;
            }
            // el x del vert 0 en el keyframe k de la anim i (-1 si no existe)
            static float X(Mesh* m, int i, int k) {
                if (i < 0 || i >= (int)m->animations.size() || !m->animations[i]) return -1.0f;
                VertexAnimation* an = m->animations[i];
                if (k < 0 || k >= (int)an->frames.size() || !an->frames[k]->positions) return -1.0f;
                return an->frames[k]->positions[0];
            }
            static int NKeys(Mesh* m, int i) {
                if (i < 0 || i >= (int)m->animations.size() || !m->animations[i]) return -1;
                return (int)m->animations[i]->frames.size();
            }
            static Mesh* CubeWithAnims(float x0, float x1, float x2) {
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation;
                Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                DeselectAll(); m->Select(); ActiveObj = m;
                New(m, "V0", 1, x0); New(m, "V1", 1, x1); New(m, "V2", 1, x2);
                return m;
            }
        };

        // ====================================================================
        //  kfvaidx : KeyframesUndo guarda 'vfMesh + vfIdx' = el INDICE de la vertex anim
        //  activa en Mesh::animations (el blob de sus frames se re-resuelve por ese indice
        //  al deshacer). Esa lista es familia (2): el "-" de la tarjeta borra una anim SIN
        //  empujar ningun paso de undo. Borrar una anim de ABAJO corria el indice y el
        //  Ctrl+Z del "insert keyframe" escribia el blob viejo ENCIMA de la anim de al lado
        //  Y ADEMAS no deshacia el insert. Ahora KeyframesUndo implementa RemapList.
        // ====================================================================
        if (cmd == "kfvaidx") {
            Mesh* m = Loc::CubeWithAnims(10.0f, 20.0f, 30.0f);
            AnimSelVertex(m, 1);                       // V1 ACTIVA en el timeline (kind 3)
            UndoClear();
            UndoKeyframesStart();                    // el "insert keyframe" de la tarjeta
            {
                std::vector<GLfloat> buf((size_t)m->vertexSize * 3, 99.0f);
                VertexAnimSetKey(*m->animations[1], 5, &buf[0], NULL, NULL, KfLinear);
            }
            UndoKeyframesConfirm();                  // paso de undo con vfIdx = 1
            bool inserted = (Loc::NKeys(m, 1) == 2 && Loc::X(m, 1, 1) == 99.0f);
            if (!inserted) { err = "kfvaidx: no pude insertar el keyframe"; return false; }

            AnimSelVertex(m, 0);                     // el usuario elige V0...
            _DeleteVertexFwdAnim(m);                 // ...y aprieta "-": ['V1','V2']
            bool deleted = (m->animations.size() == 2 && m->animations[0]->name == "V1");
            if (!deleted) { err = "kfvaidx: el boton '-' no borro V0"; return false; }

            UndoUndo();                            // deshace el INSERT, ya corrido el indice
            bool rep = (Loc::NKeys(m, 0) == 1 && Loc::X(m, 0, 0) == 20.0f &&   // V1 vuelve a 1 key
                        Loc::NKeys(m, 1) == 1 && Loc::X(m, 1, 0) == 30.0f);    // V2 INTACTA
            printf("      [kfvaidx] insert key + borrar la anim de abajo + undo: %s "
                   "(esperado 'V1'[f1:x20] 'V2'[f1:x30]) %s\n", Loc::Dump(m).c_str(),
                   rep ? "OK" : "<-- MAL (el undo no deshizo el insert Y le pego el blob a la anim de al lado)");
            if (!rep) ok = false;

            if (!ok) { err = "kfvaidx: el indice de la vertex anim del KeyframesUndo queda stale"; return false; }
            return true;
        }

        // ====================================================================
        //  geovaidx : MeshGeoUndo guarda los frames de TODAS las vertex anims en un
        //  VtxAnimSnap, que es un vector PARALELO POSICIONAL a Mesh::animations y que el
        //  Core restaura POR POSICION (VertexAnimRestoreSnap). Mismo problema: borrar una
        //  anim de ABAJO despues de una op de geometria hacia que el Ctrl+Z le metiera a
        //  cada anim los frames de la de abajo. El unico guard (misma cantidad de keyframes)
        //  no salva nada cuando todas tienen la misma cantidad. Ahora cada slot del snapshot
        //  lleva SU indice vivo y se remapea.
        //  NO se arregla snapshoteando la LISTA entera (opcion (i)): eso resucitaria la anim
        //  borrada, y el "-" de las vertex anims NO es deshacible.
        // ====================================================================
        if (cmd == "geovaidx") {
            Mesh* m = Loc::CubeWithAnims(11.0f, 22.0f, 33.0f);
            UndoClear();
            UndoCaptureMeshGeo(m);                   // el snapshot que empuja CUALQUIER op de geometria
            // la op de topologia reescribe los frames al layout nuevo (RemapVertexAnims): se
            // simula pisandolos, asi el test comprueba que el undo devuelve LOS DE CADA UNA.
            for (size_t i = 0; i < m->animations.size(); i++) {
                VertexAnimation* an = m->animations[i];
                for (size_t k = 0; k < an->frames.size(); k++)
                    if (an->frames[k]->positions)
                        for (int q = 0; q < an->vcount * 3; q++) ((GLfloat*)an->frames[k]->positions)[q] = 77.0f;
            }
            AnimSelVertex(m, 0);
            _DeleteVertexFwdAnim(m);                 // el "-" borra G0: ['V1','V2']
            if (m->animations.size() != 2) { err = "geovaidx: el boton '-' no borro la anim 0"; return false; }

            UndoUndo();                            // deshace la op de geometria
            bool rep = (Loc::X(m, 0, 0) == 22.0f && Loc::X(m, 1, 0) == 33.0f);
            printf("      [geovaidx] op de geo + borrar la anim de abajo + undo: %s "
                   "(esperado 'V1'[f1:x22] 'V2'[f1:x33]) %s\n", Loc::Dump(m).c_str(),
                   rep ? "OK" : "<-- MAL (cada anim se comio los frames de la de abajo)");
            if (!rep) ok = false;

            if (!ok) { err = "geovaidx: el snapshot de vertex anims del MeshGeoUndo se restaura corrido"; return false; }
            return true;
        }
    }

    // ============================================================================
    //  armtracks : BonesUndo guarda los TRACKS (curvas por hueso) de cada clip 3D en un
    //  vector PARALELO POSICIONAL a Armature::animations, con un unico guard de conteo.
    //  Los clips 3D son familia (2) (el "-" de la tarjeta Animation no empuja nada), asi que
    //  borrar uno rompe de DOS maneras, las dos mudas:
    //    A) borrar + crear otro (el conteo vuelve a coincidir): el Ctrl+Z le mete a cada clip
    //       las curvas del de al lado, y las del clip borrado al clip NUEVO;
    //    B) borrar sin crear (el conteo NO coincide): el swap se saltea ENTERO y el Ctrl+Z no
    //       devuelve NINGUNA curva.
    //  Ahora cada entrada lleva SU indice y se remapea (BonesUndo::RemapList).
    // ============================================================================
    if (cmd == "armtracks") {
        bool ok = true;
        extern void RestartScene();
        struct Loc {
            static std::string Dump(Armature* a) {
                std::string s;
                for (size_t i = 0; i < a->animations.size(); i++) {
                    char b[96];
                    sprintf(b, "%s'%s'=%d", i ? " " : "", a->animations[i]->name.c_str(),
                            a->animations[i]->tracks.empty() ? -1 : a->animations[i]->tracks[0].bone);
                    s += b;
                }
                return s;
            }
            static int Bone(Armature* a, int i) {
                if (i < 0 || i >= (int)a->animations.size()) return -2;
                return a->animations[i]->tracks.empty() ? -1 : a->animations[i]->tracks[0].bone;
            }
            // rig con 3 clips C0/C1/C2, cada uno con UN track (bone = 10/11/12)
            static Armature* Rig(const char* name) {
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation;
                Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj(name);
                CreateAnimation(a); CreateAnimation(a); CreateAnimation(a);
                for (int i = 0; i < 3; i++) {
                    char n[8]; sprintf(n, "C%d", i); a->animations[i]->name = n;
                    BoneTrack t; t.bone = 10 + i; a->animations[i]->tracks.push_back(t);
                }
                return a;
            }
            // la op de huesos se lleva las curvas (borrar un hueso remapea/borra tracks)
            static void OpOfBones(Armature* a) {
                for (size_t i = 0; i < a->animations.size(); i++) a->animations[i]->tracks.clear();
            }
        };

        // --- A: borrar el clip de ABAJO y crear otro (el conteo vuelve a 3) ---
        {
            Armature* a = Loc::Rig("RigTracks");
            if (a->animations.size() != 3) { err = "armtracks: no pude armar los 3 clips"; return false; }
            UndoClear();
            UndoBonesCapture(a);              // cualquier op del Edit Mode de huesos
            Loc::OpOfBones(a);
            a->activeAnim = 0;
            UndoDeleteClipArm(a);              // el "-" borra C0: ['C1','C2']
            CreateAnimation(a);                // el "New": vuelven a ser 3
            if (a->animations.size() != 3) { err = "armtracks: el New no creo el clip"; return false; }
            UndoUndo();
            bool rep = (Loc::Bone(a, 0) == 11 && Loc::Bone(a, 1) == 12 && Loc::Bone(a, 2) == -1);
            printf("      [armtracks] A borrar C0 + New + undo: %s "
                   "(esperado 'C1'=11 'C2'=12 y el clip nuevo SIN curvas) %s\n",
                   Loc::Dump(a).c_str(),
                   rep ? "OK" : "<-- MAL (el undo devolvio las curvas corridas un clip)");
            if (!rep) ok = false;
        }

        // --- B: la VARIANTE sin "New": los tamanios no coinciden y el swap entero se
        //     salteaba -> el Ctrl+Z no devolvia NINGUNA curva, tambien en silencio ---
        {
            Armature* a = Loc::Rig("RigTracks2");
            UndoClear();
            UndoBonesCapture(a);
            Loc::OpOfBones(a);
            a->activeAnim = 0;
            UndoDeleteClipArm(a);              // ['C1','C2'] y NADIE crea otro
            UndoUndo();
            bool rep = (a->animations.size() == 2 && Loc::Bone(a, 0) == 11 && Loc::Bone(a, 1) == 12);
            printf("      [armtracks] B borrar C0 sin New + undo: %s (esperado 'C1'=11 'C2'=12) %s\n",
                   Loc::Dump(a).c_str(),
                   rep ? "OK" : "<-- MAL (el guard de conteo saltea el swap: no vuelve NINGUNA curva)");
            if (!rep) ok = false;
        }

        if (!ok) { err = "armtracks: los tracks del BonesUndo son un vector paralelo posicional stale"; return false; }
        return true;
    }

    // ============================================================================
    //  arm2dtracks : GEMELO 2D del anterior. Bones2DUndo::tracks2d es el vector paralelo
    //  posicional a Armature2D::anims (clips 2D, tambien familia (2)). Mismo repro, mismos
    //  dos modos de romper. Ahora cada entrada lleva SU indice.
    // ============================================================================
    if (cmd == "arm2dtracks") {
        bool ok = true;
        extern void RestartScene();
        struct Loc {
            static std::string Dump(Mesh* m) {
                std::string s;
                for (size_t i = 0; i < m->Arm2DAnims().size(); i++) {
                    char b[96];
                    sprintf(b, "%s'%s'=%d", i ? " " : "", m->Arm2DAnims()[i]->name.c_str(),
                            m->Arm2DAnims()[i]->tracks.empty() ? -1 : m->Arm2DAnims()[i]->tracks[0].bone);
                    s += b;
                }
                return s;
            }
            static int Bone(Mesh* m, int i) {
                if (i < 0 || i >= (int)m->Arm2DAnims().size()) return -2;
                return m->Arm2DAnims()[i]->tracks.empty() ? -1 : m->Arm2DAnims()[i]->tracks[0].bone;
            }
            static Mesh* Rig2D() {
                RestartScene();
                InteractionMode = ObjectMode; state = editNavigation;
                Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                DeselectAll(); m->Select(); ActiveObj = m;
                m->Arm2DAdd("Rig2D");
                Arm2DCreateAnimation(m); Arm2DCreateAnimation(m); Arm2DCreateAnimation(m);
                for (int i = 0; i < 3 && i < (int)m->Arm2DAnims().size(); i++) {
                    char n[8]; sprintf(n, "D%d", i); m->Arm2DAnims()[i]->name = n;
                    Bone2DTrack t; t.bone = 20 + i; m->Arm2DAnims()[i]->tracks.push_back(t);
                }
                return m;
            }
            static void OpOfBones2D(Mesh* m) {
                for (size_t i = 0; i < m->Arm2DAnims().size(); i++) m->Arm2DAnims()[i]->tracks.clear();
            }
        };

        // --- A: borrar el clip 2D de ABAJO y crear otro (el conteo vuelve a 3) ---
        {
            Mesh* m = Loc::Rig2D();
            if (m->Arm2DAnims().size() != 3) { err = "arm2dtracks: no pude armar los 3 clips 2D"; return false; }
            UndoClear();
            UndoBones2DCapture(m);            // cualquier op de huesos del editor UV
            Loc::OpOfBones2D(m);
            m->Arm2DActiveAnim() = 0;
            UndoDeleteClip2D(m);                // el "-" borra D0: ['D1','D2']
            Arm2DCreateAnimation(m);            // el "New": vuelven a ser 3
            if (m->Arm2DAnims().size() != 3) { err = "arm2dtracks: el New no creo el clip 2D"; return false; }
            UndoUndo();
            bool rep = (Loc::Bone(m, 0) == 21 && Loc::Bone(m, 1) == 22 && Loc::Bone(m, 2) == -1);
            printf("      [arm2dtracks] A borrar D0 + New + undo: %s "
                   "(esperado 'D1'=21 'D2'=22 y el clip nuevo SIN curvas) %s\n",
                   Loc::Dump(m).c_str(),
                   rep ? "OK" : "<-- MAL (el undo devolvio las curvas corridas un clip)");
            if (!rep) ok = false;
        }

        // --- B: la misma variante sin "New" (el guard de conteo saltea todo) ---
        {
            Mesh* m = Loc::Rig2D();
            UndoClear();
            UndoBones2DCapture(m);
            Loc::OpOfBones2D(m);
            m->Arm2DActiveAnim() = 0;
            UndoDeleteClip2D(m);               // ['D1','D2'] y NADIE crea otro
            UndoUndo();
            bool rep = (m->Arm2DAnims().size() == 2 && Loc::Bone(m, 0) == 21 && Loc::Bone(m, 1) == 22);
            printf("      [arm2dtracks] B borrar D0 sin New + undo: %s (esperado 'D1'=21 'D2'=22) %s\n",
                   Loc::Dump(m).c_str(),
                   rep ? "OK" : "<-- MAL (el guard de conteo saltea el swap: no vuelve NINGUNA curva)");
            if (!rep) ok = false;
        }

        if (!ok) { err = "arm2dtracks: los tracks del Bones2DUndo son un vector paralelo posicional stale"; return false; }
        return true;
    }

    // ============================================================================
    //  kfsnapid : el snapshot de curvas de KeyframesUndo tiene que volver A LA LISTA DE LA QUE
    //  SALIO, no "a la que este activa al deshacer".
    //
    //  Antes 'snap' era un vector PARALELO POSICIONAL y la lista se RE-RESOLVIA AL APLICAR desde
    //  los globales (ActiveAnimKind / activeAnim / currentAnim / AnimationObjects), con el unico
    //  guard "c.size() == snap.size()" -que dos listas de la misma forma pasan siempre-. Tres
    //  caminos de UI de lo mas normales lo rompian, los tres MUDOS (ni crash ni aviso):
    //    H1: editar un keyframe del clip K0 y despues elegir K1 en la tarjeta Animation;
    //    H2: editar el key de un objeto, BORRARLO y deshacer el borrado (AnimationObjects volvia
    //        en otro orden: las curvas quedaban CRUZADAS entre objetos);
    //    H3: editar en una escena y elegir OTRA (SetActiveScene hace swap de TODA la lista):
    //        el Ctrl+Z escribia las curvas de una escena ENCIMA de las de la otra.
    //  Ahora el paso guarda la identidad de LA LISTA (kind + dueno + cual clip/anim/escena) y la
    //  de CADA CURVA (objeto o hueso + property/componente): sin conteos y sin "el activo".
    // ============================================================================
    if (cmd == "kfsnapid") {
        bool ok = true;
        extern void RestartScene();
        struct Loc {
            // la curva (AnimPosition, AnimX) del hueso 0 del clip 'c' de 'a'
            static float ValClip(Armature* a, int c){
                if (!a || c < 0 || c >= (int)a->animations.size()) return -1.0f;
                SkeletalAnimation* an = a->animations[c];
                for (size_t t = 0; t < an->tracks.size(); t++)
                    for (size_t p = 0; p < an->tracks[t].Properties.size(); p++)
                        if (an->tracks[t].Properties[p].Property == AnimPosition &&
                            an->tracks[t].Properties[p].component == AnimX &&
                            !an->tracks[t].Properties[p].keyframes.empty())
                            return an->tracks[t].Properties[p].keyframes[0].value;
                return -1.0f;
            }
            static void SetValClip(Armature* a, int c, float v){
                SkeletalAnimation* an = a->animations[c];
                AnimProperty& ap = an->TrackOf(0).PropertyOf(AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
            }
            // la curva (AnimPosition, AnimX) del objeto 'o' en la lista de curvas de escena 'lst'
            static AnimProperty* PropOf(std::vector<AnimationObject>& lst, Object* o){
                for (size_t i = 0; i < lst.size(); i++){
                    if (lst[i].obj != o) continue;
                    for (size_t p = 0; p < lst[i].Properties.size(); p++)
                        if (lst[i].Properties[p].Property == AnimPosition && lst[i].Properties[p].component == AnimX)
                            return &lst[i].Properties[p];
                }
                return NULL;
            }
            static float ValObj(std::vector<AnimationObject>& lst, Object* o){
                AnimProperty* ap = PropOf(lst, o);
                return (ap && !ap->keyframes.empty()) ? ap->keyframes[0].value : -1.0f;
            }
            // agrega a la lista de curvas de escena una curva X Location de 'o' con un key en f=1
            static void NewCurveObj(std::vector<AnimationObject>& lst, Object* o, float v){
                AnimationObject ao; ao.obj = o;
                AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
                lst.push_back(ao);
            }
            // las curvas de la escena idx (la ACTIVA las tiene en el global AnimationObjects)
            static std::vector<AnimationObject>& CurvesScene(int idx){
                return (idx == ActiveSceneAnim) ? AnimationObjects : SceneAnimations[idx]->objects;
            }
        };

        // ---- H1: dos clips de IGUAL estructura; se edita K0 y el usuario elige K1 ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigKF");
            W3dBone b; b.name = "Hueso"; a->bones.push_back(b);
            CreateAnimation(a); CreateAnimation(a);
            a->animations[0]->name = "K0"; a->animations[1]->name = "K1";
            Loc::SetValClip(a, 0, 1.0f);
            Loc::SetValClip(a, 1, 2.0f);
            ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 0;
            UndoClear();

            UndoKeyframesStart();                   // la tarjeta Keyframe / el dope agarran la curva
            Loc::SetValClip(a, 0, 9.0f);            // el usuario cambia el valor
            UndoKeyframesConfirm();

            // el usuario elige K1 en la lista de animaciones (el hook REAL de la tarjeta Animation)
            if (OnSelectAnimClip) OnSelectAnimClip(a, 1);
            else { ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 1; }
            if (a->activeAnim != 1){ err = "kfsnapid: no pude elegir el clip K1"; return false; }

            UndoUndo();
            bool rep = (Loc::ValClip(a,0) == 1.0f && Loc::ValClip(a,1) == 2.0f);
            printf("      [kfsnapid] H1 editar K0 + elegir K1 + undo: K0=%.1f K1=%.1f (esperado 1.0 / 2.0) %s\n",
                   Loc::ValClip(a,0), Loc::ValClip(a,1),
                   rep ? "OK" : "<-- MAL (el undo escribio las curvas de K0 ENCIMA de K1)");
            if (!rep) ok = false;
        }

        // ---- H2: dos objetos animados; se edita ObjA, se BORRA y se deshace el borrado -------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Object* oa = NewMesh(MeshType(MeshType::cube), NULL, false); oa->SetNameObj("ObjA");
            Object* ob = NewMesh(MeshType(MeshType::cube), NULL, false); ob->SetNameObj("ObjB");
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            InitSceneAnimations();
            AnimationObjects.clear();
            Loc::NewCurveObj(AnimationObjects, oa, 1.0f);
            Loc::NewCurveObj(AnimationObjects, ob, 2.0f);
            UndoClear();

            UndoKeyframesStart();
            { AnimProperty* ap = Loc::PropOf(AnimationObjects, oa); ap->keyframes[0].value = 9.0f; }
            UndoKeyframesConfirm();

            DeselectAll(); oa->Select(); ActiveObj = oa;
            ObjSelects.clear(); ObjSelects.push_back(oa);
            Remove(false);                        // borrado REAL (DeleteUndo se lleva su animacion)
            UndoUndo();                           // deshace el BORRADO: el objeto y su curva vuelven

            // (F2) la curva tiene que volver A SU POSICION: devolverla con push_back REORDENA
            // AnimationObjects, que es la lista que recorren el snapshot de curvas y el dope.
            bool order = (AnimationObjects.size() == 2 && AnimationObjects[0].obj == oa &&
                          AnimationObjects[1].obj == ob);
            printf("      [kfsnapid] H2 borrar ObjA + undo: AnimationObjects = %s,%s (esperado ObjA,ObjB) %s\n",
                   AnimationObjects.size() > 0 && AnimationObjects[0].obj ? AnimationObjects[0].obj->name.c_str() : "-",
                   AnimationObjects.size() > 1 && AnimationObjects[1].obj ? AnimationObjects[1].obj->name.c_str() : "-",
                   order ? "OK" : "<-- MAL (volvio AL FINAL: la lista quedo reordenada)");
            if (!order) ok = false;

            UndoUndo();                         // deshace la EDICION del keyframe
            bool rep = (Loc::ValObj(AnimationObjects, oa) == 1.0f &&
                        Loc::ValObj(AnimationObjects, ob) == 2.0f);
            printf("      [kfsnapid] H2 undo de la edicion: ObjA=%.1f ObjB=%.1f (esperado 1.0 / 2.0) %s\n",
                   Loc::ValObj(AnimationObjects, oa), Loc::ValObj(AnimationObjects, ob),
                   rep ? "OK" : "<-- MAL (las curvas volvieron CRUZADAS entre objetos)");
            if (!rep) ok = false;
        }

        // ---- H3: dos animaciones de ESCENA; se edita la 1 y el usuario elige la 0 -----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjEsc");
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            InitSceneAnimations();
            AnimationObjects.clear();
            Loc::NewCurveObj(AnimationObjects, o, 1.0f);   // curvas de la escena 0
            const int esc1 = NewScene();                   // guarda las de la 0 y deja activa la nueva
            Loc::NewCurveObj(AnimationObjects, o, 5.0f);   // curvas de la escena 1
            if (esc1 != 1 || SceneAnimations.size() != 2){ err = "kfsnapid: no pude armar las dos escenas"; return false; }
            UndoClear();

            UndoKeyframesStart();
            { AnimProperty* ap = Loc::PropOf(AnimationObjects, o); ap->keyframes[0].value = 9.0f; }
            UndoKeyframesConfirm();

            SetActiveScene(0);                     // el usuario elige la otra escena (swap de TODA la lista)
            if (ActiveSceneAnim != 0){ err = "kfsnapid: no pude activar la escena 0"; return false; }

            UndoUndo();
            const float v0 = Loc::ValObj(Loc::CurvesScene(0), o);
            const float v1 = Loc::ValObj(Loc::CurvesScene(1), o);
            bool rep = (v0 == 1.0f && v1 == 5.0f);
            printf("      [kfsnapid] H3 editar la escena 1 + elegir la 0 + undo: esc0=%.1f esc1=%.1f "
                   "(esperado 1.0 / 5.0) %s\n", v0, v1,
                   rep ? "OK" : "<-- MAL (el undo escribio las curvas de una escena ENCIMA de la otra)");
            if (!rep) ok = false;
        }

        if (!ok) { err = "kfsnapid: el snapshot de keyframes se aplica a la lista de curvas equivocada"; return false; }
        return true;
    }

    // ============================================================================
    //  animescena : las CURVAS DE OBJETO viven POR ESCENA, no en "la lista que este activa".
    //
    //  Las curvas de la escena ACTIVA estan en el global AnimationObjects y las de las demas,
    //  guardadas en su SceneAnimation (SetActiveScene / NewScene / DeleteActiveScene swapean
    //  la lista ENTERA, Animation.cpp). DeleteUndo se lleva la animacion de los objetos que borra
    //  -tiene que hacerlo: la entrada referencia al objeto POR PUNTERO y el comando lo libera al
    //  caerse del stack- pero miraba SOLO el global, o sea la escena activa EN ESE MOMENTO:
    //   [C] al DEVOLVERLAS escribia en el global RE-RESUELTO AL APLICAR -> deshacer despues de
    //       cambiar de escena metia la curva en la escena EQUIVOCADA (la de origen la perdia).
    //   [D] al LLEVARSELAS recorria solo el global -> borrar un objeto animado con OTRA escena
    //       activa dejaba su AnimationObject en la escena vieja con un puntero al objeto que ese
    //       mismo comando libera, y el proximo objeto que cayera en esa direccion nacia animado
    //       (justo el bug que este diseno existe para evitar, tapado solo para la escena activa).
    // ============================================================================
    if (cmd == "animscene") {
        bool ok = true;
        extern void RestartScene();
        struct Esc {
            // deja DOS escenas, la 0 activa y TODAS las listas de curvas vacias
            static void TwoCleanScenes(){
                InitSceneAnimations();
                while (SceneAnimations.size() < 2) NewScene();
                SetActiveScene(0);
                AnimationObjects.clear();
                for (size_t i = 0; i < SceneAnimations.size(); i++)
                    if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();
            }
            static std::vector<AnimationObject>& Curves(int idx){
                return (idx == ActiveSceneAnim) ? AnimationObjects : SceneAnimations[idx]->objects;
            }
            static void NewCurve(std::vector<AnimationObject>& lst, Object* o, float v){
                AnimationObject ao; ao.obj = o;
                AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
                lst.push_back(ao);
            }
            static int Count(std::vector<AnimationObject>& lst, Object* o){   // NO desreferencia: compara punteros
                int n = 0; for (size_t i = 0; i < lst.size(); i++) if (lst[i].obj == o) n++; return n;
            }
            static int CountAll(Object* o){
                int n = 0;
                for (size_t s = 0; s < SceneAnimations.size(); s++) n += Count(Curves((int)s), o);
                return n;
            }
        };

        // ---- [C] animar en la escena 0, borrar, elegir la escena 1 y DESHACER ---------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            Esc::TwoCleanScenes();
            Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjC");
            Esc::NewCurve(AnimationObjects, o, 1.0f);          // curva en la escena 0 (la activa)
            UndoClear();

            DeselectAll(); o->Select(); ActiveObj = o;
            ObjSelects.clear(); ObjSelects.push_back(o);
            Remove(false);                                     // borrado REAL (DeleteUndo)

            SetActiveScene(1);                                  // el usuario elige OTRA escena en la tarjeta Animation
            UndoUndo();                                         // Ctrl+Z del borrado

            const int c0 = Esc::Count(Esc::Curves(0), o), c1 = Esc::Count(Esc::Curves(1), o);
            const bool good = (c0 == 1 && c1 == 0);
            printf("      [animescena] [C] borrar en esc0 + elegir esc1 + undo: curvas en esc0=%d esc1=%d "
                   "(esperado 1 / 0) %s\n", c0, c1,
                   good ? "OK" : "<-- MAL (la escena 0 PERDIO su animacion y la 1 se quedo con una que nunca tuvo)");
            if (!good) ok = false;
            UndoClear();
        }

        // ---- [D] borrar un objeto animado MIENTRAS otra escena esta activa ------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            Esc::TwoCleanScenes();
            Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjD");
            SetActiveScene(1);
            Esc::NewCurve(AnimationObjects, o, 7.0f);          // su curva vive en la escena 1
            SetActiveScene(0);                                 // ...pero la ACTIVA es la 0
            UndoClear();

            DeselectAll(); o->Select(); ActiveObj = o;
            ObjSelects.clear(); ObjSelects.push_back(o);
            Remove(false);

            const int remain = Esc::CountAll(o);
            printf("      [animescena] [D] borrar con otra escena activa: curvas suyas que quedan=%d "
                   "(esperado 0) %s\n", remain,
                   (remain == 0) ? "OK" : "<-- MAL (queda apuntando al objeto que el undo va a liberar)");
            if (remain != 0) ok = false;

            UndoClear();                                   // el DeleteUndo muere -> delete del objeto
            const int dead = Esc::CountAll(o);             // (comparacion de punteros, no se desreferencia)
            printf("      [animescena] [D] tras liberar el objeto: curvas apuntando a el=%d (esperado 0) %s\n",
                   dead, (dead == 0) ? "OK" : "<-- MAL (PUNTERO MUERTO en la lista de curvas)");
            if (dead != 0) ok = false;

            Object* n = NewMesh(MeshType(MeshType::cube), NULL, false); n->SetNameObj("ObjD2");
            const int inherits = Esc::CountAll(n);
            printf("      [animescena] [D] el objeto NUEVO (dir %s) hereda=%d (esperado 0) %s\n",
                   (n == o) ? "REUSADA, el caso jodido" : "distinct", inherits,
                   (inherits == 0) ? "OK" : "<-- MAL (nace ya animado)");
            if (inherits != 0) ok = false;
            UndoClear();
        }

        if (!ok) { err = "animscene: las curvas de objeto no se identifican por escena"; return false; }
        return true;
    }

    // ============================================================================
    //  animreset : ABRIR OTRO PROYECTO (RestartScene) tiene que limpiar las curvas de objeto
    //  de TODAS las escenas. Borraba el arbol entero y no tocaba ni AnimationObjects ni los
    //  SceneAnimations[*]->objects -> quedaban AnimationObject con punteros a objetos LIBERADOS y
    //  el primer cambio de frame los desreferenciaba en ApplyAnimationObjects (ObjectMode.cpp):
    //  use-after-free. Ademas el primer objeto nuevo que cayera en una direccion reciclada nacia
    //  ya animado.
    // ============================================================================
    if (cmd == "animreset") {
        bool ok = true;
        extern void RestartScene();
        struct R {
            static std::vector<AnimationObject>& Curves(int idx){
                return (idx == ActiveSceneAnim) ? AnimationObjects : SceneAnimations[idx]->objects;
            }
            static void NewCurve(std::vector<AnimationObject>& lst, Object* o, float v){
                AnimationObject ao; ao.obj = o;
                AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
                lst.push_back(ao);
            }
            static int Total(){
                int n = 0;
                InitSceneAnimations();
                for (size_t s = 0; s < SceneAnimations.size(); s++) n += (int)Curves((int)s).size();
                return n;
            }
            static int Count(Object* o){
                int n = 0;
                InitSceneAnimations();
                for (size_t s = 0; s < SceneAnimations.size(); s++){
                    std::vector<AnimationObject>& l = Curves((int)s);
                    for (size_t i = 0; i < l.size(); i++) if (l[i].obj == o) n++;
                }
                return n;
            }
        };
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
        InitSceneAnimations();
        while (SceneAnimations.size() < 2) NewScene();
        SetActiveScene(0);
        AnimationObjects.clear();
        for (size_t i = 0; i < SceneAnimations.size(); i++)
            if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();

        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjR");
        R::NewCurve(AnimationObjects, o, 1.0f);      // escena 0 (activa)
        SetActiveScene(1);
        R::NewCurve(AnimationObjects, o, 2.0f);      // escena 1
        SetActiveScene(0);
        UndoClear();

        RestartScene();                             // = cerrar el proyecto para abrir otro
        const int survive = R::Total();
        printf("      [animreset] curvas que sobreviven al reset global=%d (esperado 0) %s\n",
               survive, (survive == 0) ? "OK" : "<-- MAL (punteros a objetos LIBERADOS)");
        if (survive != 0) ok = false;

        Object* n = NewMesh(MeshType(MeshType::cube), NULL, false); n->SetNameObj("ObjR2");
        const int inherits = R::Count(n);
        printf("      [animreset] el objeto nuevo (dir %s) hereda=%d (esperado 0) %s\n",
               (n == o) ? "REUSADA, el caso jodido" : "distinct", inherits,
               (inherits == 0) ? "OK" : "<-- MAL (nace ya animado)");
        if (inherits != 0) ok = false;

        // y el camino que crasheaba: evaluar las animaciones tras el reset
        CurrentFrame = 5; ApplyAnimationObjects(); CurrentFrame = 1;
        printf("      [animreset] AplicarAnimacionObjetos tras el reset: no toco memoria liberada OK\n");

        UndoClear();
        if (!ok) { err = "animreset: abrir otro proyecto deja curvas apuntando a objetos liberados"; return false; }
        return true;
    }

    // ============================================================================
    //  dopelista : el ownerKey del dope tiene que decir DE QUE LISTA es la curva.
    //
    //  La seleccion del dope son strings en un set y sobrevive a todo, pero la clave decia solo
    //  QUE curva ("arm:<rig>/b<n>", "obj:<nombre>"): DE QUE clip / de que escena se resolvia AL
    //  USARLA, por lo que estuviera ACTIVO (ActiveClip / AnimationObjects / Clip2DActive). Es la
    //  regla R1 de Undo.h fuera del undo:
    //   [A] elegir un keyframe en el clip K0 y pasar a K1 -> la tarjeta "Keyframe" editaba
    //       (valor/frame/interpolacion/handles) y la 'X' borraba keyframes de K1, y encima se
    //       veian como seleccionados;
    //   [B] lo mismo cambiando de ESCENA ("obj:<nombre>" contra el global AnimationObjects).
    //  Ahora la identidad de la lista va DENTRO de la clave ("arm:<rig>/k<CLIP>/b<n>",
    //  "obj:e<ESCENA>/<objeto>"): una clave de otra lista NO resuelve y NO matchea ninguna fila.
    // ============================================================================
    if (cmd == "dopelist") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        struct D {
            // el ownerKey de la fila del canal X Location, tal cual lo usaria un click real
            static std::string ChannelX(Timeline* tl){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX)
                        return tl->dopeRows[i].ownerKey;
                return std::string();
            }
            static bool HasRowWith(Timeline* tl, const std::string& owner){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].ownerKey == owner) return true;
                return false;
            }
            static void NewCurve(std::vector<AnimationObject>& lst, Object* o, float v){
                AnimationObject ao; ao.obj = o;
                AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
                lst.push_back(ao);
            }
        };

        // ---- [A] dos CLIPS del mismo rig: elegir en K0 y pasar a K1 -------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigA");
            W3dBone b; b.name = "H0"; b.select = true; a->bones.push_back(b);
            CreateAnimation(a); CreateAnimation(a);
            a->animations[0]->name = "K0"; a->animations[1]->name = "K1";
            { AnimProperty& ap = a->animations[0]->TrackOf(0).PropertyOf(AnimPosition, AnimX); SetKeyCurve(ap, 1, 10.0f); }
            { AnimProperty& ap = a->animations[1]->TrackOf(0).PropertyOf(AnimPosition, AnimX); SetKeyCurve(ap, 1, 99.0f); }
            ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 0;
            InteractionMode = PoseMode;                      // el dope solo lista huesos posando
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = D::ChannelX(tl);
            if (ow.empty()){ delete tl; err = "dopelist: el dope no armo la fila del canal en K0"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);   // el usuario clickea el keyframe de K0
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            const bool startup = (ap0 && k0 >= 0 && ap0->keyframes[k0].value == 10.0f);
            if (!startup){ delete tl; err = "dopelist: el keyframe activo no arranco en K0"; return false; }

            if (OnSelectAnimClip) OnSelectAnimClip(a, 1);   // el usuario elige K1
            else { ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 1; }
            if (a->activeAnim != 1){ delete tl; err = "dopelist: no pude elegir el clip K1"; return false; }

            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            printf("      [dopelista] [A] elegido en K0=10.0 -> tras elegir K1 la tarjeta Keyframe edita "
                   "valor=%.1f owner='%s' (esperado: NO edita nada) %s\n", val, _DopeActiveOwnerFwd().c_str(),
                   (ap1 == NULL) ? "OK" : "<-- MAL (edita la curva de un clip que el usuario nunca eligio)");
            if (ap1 != NULL) ok = false;

            tl->BuildDopeRows();                          // ...y tampoco se dibuja como elegida
            const bool matches = D::HasRowWith(tl, ow);
            printf("      [dopelista] [A] la clave de K0 matchea alguna fila de K1=%d (esperado 0) %s\n",
                   matches ? 1 : 0, matches ? "<-- MAL" : "OK");
            if (matches) ok = false;
            delete tl;
        }

        // ---- [B] dos ESCENAS con el mismo objeto animado ------------------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
            InitSceneAnimations();
            while (SceneAnimations.size() < 2) NewScene();
            SetActiveScene(0);
            AnimationObjects.clear();
            for (size_t i = 0; i < SceneAnimations.size(); i++)
                if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();
            Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjE");
            DeselectAll(); o->Select(); ActiveObj = o;
            ObjSelects.clear(); ObjSelects.push_back(o);
            D::NewCurve(AnimationObjects, o, 10.0f);        // escena 0
            SetActiveScene(1);
            D::NewCurve(AnimationObjects, o, 99.0f);        // escena 1
            SetActiveScene(0);

            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = D::ChannelX(tl);
            if (ow.empty()){ delete tl; err = "dopelist: el dope no armo la fila del canal en la escena 0"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            const bool startup = (ap0 && k0 >= 0 && ap0->keyframes[k0].value == 10.0f);
            if (!startup){ delete tl; err = "dopelist: el keyframe activo no arranco en la escena 0"; return false; }

            SetActiveScene(1);                               // el usuario elige la otra escena
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            printf("      [dopelista] [B] elegido en esc0=10.0 -> tras elegir esc1 la tarjeta edita valor=%.1f "
                   "owner='%s' (esperado: NO edita nada) %s\n", val, _DopeActiveOwnerFwd().c_str(),
                   (ap1 == NULL) ? "OK" : "<-- MAL (edita la curva de una escena que el usuario nunca eligio)");
            if (ap1 != NULL) ok = false;

            tl->BuildDopeRows();
            const bool matches = D::HasRowWith(tl, ow);
            printf("      [dopelista] [B] la clave de esc0 matchea alguna fila de esc1=%d (esperado 0) %s\n",
                   matches ? 1 : 0, matches ? "<-- MAL" : "OK");
            if (matches) ok = false;
            delete tl;
        }

        // ---- [C] RENOMBRAR EL RIG NO PUEDE ROMPER EL REMAPEO. Los avisos de remapeo se armaban
        //      con el NOMBRE VIVO ("arm:" + a->name + "/k<c>/b", BoneEdit.cpp): si el rig se
        //      RENOMBRABA despues de elegir la clave, el aviso ya no la matcheaba y el indice de
        //      hueso quedaba STALE -> se editaba la curva de OTRO hueso. La ronda 8 lo tapo
        //      haciendo que el resolver chequeara el NOMBRE (la clave quedaba INERTE), pero eso
        //      solo cambiaba un bug por una perdida de seleccion... y ademas el nombre se RECICLA
        //      (ver el test 'dopeserial'). Desde la ronda 9 el dueno va por SERIAL: el rename no
        //      lo toca, el aviso SI matchea y el indice se corre bien. Lo que se fija aca es que
        //      tras renombrar + borrar el hueso 0 la tarjeta siga editando la curva de H1 (11.0)
        //      y NUNCA la del vecino (12.0).
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigRen");
            for (int i = 0; i < 3; i++){
                W3dBone b; char n[16]; sprintf(n, "H%d", i); b.name = n; b.select = true;
                a->bones.push_back(b);
            }
            CreateAnimation(a);
            for (int i = 0; i < 3; i++){
                AnimProperty& ap = a->animations[0]->TrackOf(i).PropertyOf(AnimPosition, AnimX);
                SetKeyCurve(ap, 1, 10.0f + (float)i);
            }
            ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 0;
            InteractionMode = PoseMode;
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            // la clave lleva al dueno POR SERIAL (DopeIdOwner), no por nombre: el nombre se recicla
            const std::string kRow = "arm:" + DopeIdOwner(a) + "/k0/b1";
            _DopePickKeyFwd(kRow, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            const bool startup = (ap0 && k0 >= 0 && ap0->keyframes[k0].value == 11.0f);
            if (!startup){ delete tl; err = "dopelist: el keyframe activo no arranco en el hueso 1"; return false; }

            a->SetNameObj("RigOtro");                       // el usuario renombra el rig
            for (size_t i = 0; i < a->bones.size(); i++) a->bones[i].select = (i == 0);
            a->activeBone = -1;
            if (!BoneEditDelete(a)){ delete tl; err = "dopelist: no pude borrar el hueso 0"; return false; }

            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            const std::string kEsp = "arm:" + DopeIdOwner(a) + "/k0/b0";   // H1 bajo al indice 0
            const bool still = (val == 11.0f) && (_DopeActiveOwnerFwd() == kEsp);
            printf("      [dopelista] [C] rig RENOMBRADO + borrar el hueso de abajo: la tarjeta edita "
                   "valor=%.1f owner='%s' (esperado 11.0 en '%s', NUNCA 12.0 del vecino) %s\n", val,
                   _DopeActiveOwnerFwd().c_str(), kEsp.c_str(),
                   still ? "OK" : "<-- MAL (el rename rompio el remapeo: indice stale = curva equivocada)");
            if (!still) ok = false;
            delete tl;
        }

        if (!ok) { err = "dopelist: el ownerKey del dope no identifica la lista de curvas"; return false; }
        return true;
    }

    // ============================================================================
    //  dopehueso : la SELECCION DEL DOPE SHEET guarda INDICES DE HUESO adentro de su clave
    //  ("arm:<rig>/b<IDX>") y sobrevive al borrado. Es la misma clase de bug que el undo pero
    //  fuera de Undo.cpp: BoneEditDelete remapeaba bones[].parent, activeBone y los tracks de
    //  los clips... y nadie tocaba g_dopeKeySel / g_dopeAct*. Tras borrar un hueso de ABAJO la
    //  clave vieja "b<n>" matchea la fila NUEVA de OTRO hueso -> la tarjeta "Keyframe" edita
    //  (frame/valor/interpolacion/handles) la curva del hueso EQUIVOCADO y la 'X' del dope borra
    //  keyframes del hueso equivocado. Se remapea con la MISMA convencion del undo.
    //  Y la VARIANTE HERMANA: las filas "objvtx:/objuv:/objnrm:<malla>" NO dicen de QUE vertex
    //  anim son (se resuelven por la ACTIVA) -> cambiar de vertex anim con keys elegidos aplicaba
    //  la seleccion a la otra anim. Esas se SUELTAN.
    // ============================================================================
    if (cmd == "dopebone") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        extern bool _DopeKeySelHasFwd(const std::string&, int, int, int);
        extern void AnimSelVertex(Mesh*, int);
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);

        // ---- 3D: rig de 3 huesos, un track por hueso con SU valor -------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigDope");
            for (int i = 0; i < 3; i++){
                W3dBone b; char n[16]; sprintf(n, "H%d", i); b.name = n; b.select = true;
                a->bones.push_back(b);
            }
            CreateAnimation(a);
            for (int i = 0; i < 3; i++){
                AnimProperty& ap = a->animations[0]->TrackOf(i).PropertyOf(AnimPosition, AnimX);
                SetKeyCurve(ap, 1, 10.0f + (float)i);          // hueso i -> valor 10+i
            }
            a->animations[0]->endFrame = 60;
            InitSceneAnimations();
            SceneAnimation::SkeletonTrack strip;
            strip.armature = a->name;
            strip.clip = a->animations[0]->name;
            strip.frame = 10;
            strip.scale = 2.0f;
            SceneAnimations[ActiveSceneAnim]->skeletons.push_back(strip);
            CurrentFrame = 12;
            DeselectAll(); a->Select(); ActiveObj = a;
            a->bones[2].select = false;
            LayoutModePick(PoseMode);
            if (ActiveAnimKind != 1 || ActiveAnimArm != a || CurrentFrame != 2){
                err = "dopebone: Modo Pose no abrio el clip de la tira en su cuadro local"; return false;
            }
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            int channels = 0;
            for (size_t i = 0; i < tl->dopeRows.size(); ++i)
                if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) ++channels;
            if (channels != 2){ delete tl; err = "dopebone: no aparecen los canales de los dos huesos seleccionados"; return false; }

            // el usuario clickea el keyframe del hueso 1 (la tarjeta Keyframe queda apuntando ahi)
            // la clave lleva el CLIP adentro desde la ronda 7 ("arm:<rig>/k<CLIP>/b<IDX>")
            const std::string kArm = "arm:" + DopeIdOwner(a) + "/k0/b";  // dueno POR SERIAL
            _DopePickKeyFwd(kArm + "1", AnimPosition, AnimX, 1);
            int kidx = -1; AnimProperty* ap0 = DopeActiveKeyframe(&kidx);
            bool startup = (ap0 && kidx >= 0 && ap0->keyframes[kidx].value == 11.0f);
            if (!startup){ delete tl; err = "dopebone: el keyframe activo no arranco en el hueso 1"; return false; }

            // borrar el hueso 0 (el de ABAJO): H1 pasa a ser el 0 y H2 el 1
            for (size_t i = 0; i < a->bones.size(); i++) a->bones[i].select = (i == 0);
            a->activeBone = -1;
            if (!BoneEditDelete(a)){ delete tl; err = "dopebone: no pude borrar el hueso 0"; return false; }
            if (a->bones.size() != 2){ delete tl; err = "dopebone: el borrado no dejo 2 huesos"; return false; }

            int kidx2 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&kidx2);
            const float val = (ap1 && kidx2 >= 0) ? ap1->keyframes[kidx2].value : -1.0f;
            bool still = (val == 11.0f) && (_DopeActiveOwnerFwd() == kArm + "0");
            printf("      [dopehueso] 3D borrar el hueso de ABAJO: la tarjeta Keyframe edita valor=%.1f "
                   "owner='%s' (esperado 11.0 en '%s0') %s\n",
                   val, _DopeActiveOwnerFwd().c_str(), kArm.c_str(),
                   still ? "OK" : "<-- MAL (la clave vieja matchea la fila de OTRO hueso)");
            if (!still) ok = false;

            // la clave del hueso BORRADO se va de la seleccion (no puede quedar apuntando al vecino)
            bool outside = !_DopeKeySelHasFwd(kArm + "0", AnimPosition, AnimX, 1) ||
                          _DopeActiveOwnerFwd() == kArm + "0";  // la unica b0 viva es la remapeada
            bool orphan = _DopeKeySelHasFwd(kArm + "2", AnimPosition, AnimX, 1);
            printf("      [dopehueso] 3D claves tras el borrado: la del hueso borrado no quedo suelta=%d "
                   "sobra un 'b2' fantasma=%d %s\n", outside?1:0, orphan?1:0,
                   (outside && !orphan) ? "OK" : "<-- MAL");
            if (!outside || orphan) ok = false;
            delete tl;
        }

        // ---- la VARIANTE HERMANA: cambiar de vertex anim suelta las filas de vertices -------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->SetNameObj("MallaVA");
            DeselectAll(); m->Select(); ActiveObj = m;
            std::vector<GLfloat> buf((size_t)m->vertexSize * 3, 1.0f);
            for (int k = 0; k < 2; k++){
                char n[16]; sprintf(n, "VA%d", k);
                VertexAnimation* an = new VertexAnimation(m, n); an->target = m;
                NewActiveVertexAnimation(m, an);
                VertexAnimSetKey(*an, 1, &buf[0], NULL, NULL, KfLinear);
            }
            AnimSelVertex(m, 0);
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            const std::string kVtx = "objvtx:" + DopeIdOwner(m);   // dueno POR SERIAL
            _DopePickKeyFwd(kVtx, AnimVertex, 0, 1);
            bool before = _DopeKeySelHasFwd(kVtx, AnimVertex, 0, 1);
            AnimSelVertex(m, 1);                       // el usuario elige la OTRA vertex anim
            bool after = _DopeKeySelHasFwd(kVtx, AnimVertex, 0, 1);
            printf("      [dopehueso] vertex anims: key elegido antes=%d, tras cambiar de anim=%d "
                   "(esperado 1 -> 0) %s\n", before?1:0, after?1:0,
                   (before && !after) ? "OK" : "<-- MAL (la seleccion se aplica a la OTRA anim)");
            if (!before || after) ok = false;
            delete tl;
        }

        if (!ok) { err = "dopebone: la seleccion del dope sheet queda apuntando al hueso/anim equivocado"; return false; }
        return true;
    }

    // ============================================================================
    //  dopeclip3d : el aviso de remapeo de CLIPS 3D tiene que estar ACOTADO AL RIG.
    //
    //  La ronda 7 metio el indice del clip adentro de la clave del dope, pero con el numero
    //  ANTES del dueno ("arm:k<CLIP>/<rig>/b<n>"). Los avisos de remapeo cortan la clave JUSTO
    //  ANTES del numero (DopeKeySplit exige el digito pegado al prefijo), asi que el prefijo
    //  tenia que ser "arm:k" PELADO: borrar o reordenar un clip de UN armature corria los indices
    //  de clip de las claves de TODOS los armatures.
    //  El comentario del arreglo lo declaraba inofensivo ("el resolver chequea ademas el nombre
    //  del rig -> una clave ajena no resuelve ni antes ni despues"). Es FALSO: no resuelve
    //  MIENTRAS el rig activo sea otro, pero el usuario VUELVE A SU RIG y ahi la clave ya corrida
    //  resuelve al CLIP EQUIVOCADO de su propio rig (y se dibuja elegida). Este test es ese repro,
    //  con DOS rigs y por los dos caminos que corren la lista: el "-" y los botones subir/bajar.
    //  Arreglo: la clave pasa a "arm:<rig>/k<CLIP>/b<HUESO>" (dueno primero, como el 2D) y el
    //  aviso va con "arm:" + a->name + "/k".
    // ============================================================================
    if (cmd == "dopeclip3d") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        extern bool _DopeKeySelHasFwd(const std::string&, int, int, int);
        extern void _AnimOfCardFwd();     // el "-" REAL de la tarjeta Animation (Properties.cpp)
        struct C3 {
            // arma un rig con 'nclips' clips y el hueso 0 keyframeado en cada uno (valor 100*(k+1))
            static Armature* Rig(const char* name, int nclips){
                Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj(name);
                W3dBone b; b.name = "H0"; b.select = true; a->bones.push_back(b);
                for (int k = 0; k < nclips; k++){
                    CreateAnimation(a);
                    char n[16]; sprintf(n, "K%d", k); a->animations[k]->name = n;
                    AnimProperty& ap = a->animations[k]->TrackOf(0).PropertyOf(AnimPosition, AnimX);
                    SetKeyCurve(ap, 1, 100.0f * (float)(k + 1));
                }
                return a;
            }
            static void Pick(Armature* a, int clip){       // el usuario elige ese clip en la tarjeta
                if (OnSelectAnimClip) OnSelectAnimClip(a, clip);
                else { ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = clip; }
                ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = clip;
            }
            // el ownerKey de la fila del canal X Location, tal cual lo usaria un click real
            static std::string ChannelX(Timeline* tl){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX)
                        return tl->dopeRows[i].ownerKey;
                return std::string();
            }
        };

        // ---- [A] el "-": RigA borra un clip SUYO y no puede tocar las claves de RigB ----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* A = C3::Rig("RigA", 2);
            Armature* B = C3::Rig("RigB", 3);
            InteractionMode = PoseMode;                        // el dope solo lista huesos posando

            C3::Pick(B, 2);                                  // el usuario trabaja en RigB, clip 2
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string owB2 = C3::ChannelX(tl);
            if (owB2.empty()){ delete tl; err = "dopeclip3d: el dope no armo la fila del canal en RigB/K2"; return false; }
            _DopePickKeyFwd(owB2, AnimPosition, AnimX, 1);   // clickea el keyframe (valor 300)
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 300.0f)){
                delete tl; err = "dopeclip3d: el keyframe activo no arranco en RigB/K2"; return false; }

            C3::Pick(A, 0);                                   // se va a RigA...
            _AnimOfCardFwd();                                 // ...y aprieta el "-" (borra el clip 0 de RigA)
            if (A->animations.size() != 1){ delete tl; err = "dopeclip3d: el '-' no borro el clip de RigA"; return false; }

            C3::Pick(B, 1);                                  // vuelve a RigB y abre el clip 1
            tl->BuildDopeRows();
            const std::string owB1 = C3::ChannelX(tl);
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            printf("      [dopeclip3d] [A] '-' en RigA: en RigB/K1 la tarjeta Keyframe edita valor=%.1f "
                   "owner='%s' (esperado: NO edita nada) %s\n", val, _DopeActiveOwnerFwd().c_str(),
                   (ap1 == NULL) ? "OK" : "<-- MAL (la clave de RigB se corrio y cayo en OTRO clip de RigB)");
            if (ap1 != NULL) ok = false;

            const bool inSel = !owB1.empty() && _DopeKeySelHasFwd(owB1, AnimPosition, AnimX, 1);
            printf("      [dopeclip3d] [A] la clave corrida matchea la fila de RigB/K1 (se dibuja elegida)=%d "
                   "(esperado 0) %s\n", inSel ? 1 : 0, inSel ? "<-- MAL" : "OK");
            if (inSel) ok = false;
            delete tl;
        }

        // ---- [B] los botones subir/bajar: el mismo corrimiento, por el otro camino ------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* A = C3::Rig("RigA", 2);
            Armature* B = C3::Rig("RigB", 3);
            InteractionMode = PoseMode;

            C3::Pick(B, 0);                                  // el usuario elige el clip 0 de RigB (valor 100)
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string owB0 = C3::ChannelX(tl);
            if (owB0.empty()){ delete tl; err = "dopeclip3d: el dope no armo la fila del canal en RigB/K0"; return false; }
            _DopePickKeyFwd(owB0, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 100.0f)){
                delete tl; err = "dopeclip3d: el keyframe activo no arranco en RigB/K0"; return false; }

            C3::Pick(A, 0);
            if (!UndoMoveClipArm(A, 0, 1)){ delete tl; err = "dopeclip3d: no pude mover el clip de RigA"; return false; }

            C3::Pick(B, 1);                                  // vuelve a RigB, clip 1 (valor 200)
            tl->BuildDopeRows();
            const std::string owB1 = C3::ChannelX(tl);
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            const bool inSel = !owB1.empty() && _DopeKeySelHasFwd(owB1, AnimPosition, AnimX, 1);
            printf("      [dopeclip3d] [B] subir/bajar en RigA: en RigB/K1 la tarjeta edita valor=%.1f, "
                   "la clave matchea esa fila=%d (esperado: nada / 0) %s\n", val, inSel ? 1 : 0,
                   (ap1 == NULL && !inSel) ? "OK" : "<-- MAL (reordenar los clips de un rig corrio los del otro)");
            if (ap1 != NULL || inSel) ok = false;
            delete tl;
            UndoClear();
        }

        if (!ok) { err = "dopeclip3d: el remapeo de clips 3D del dope no esta acotado al rig"; return false; }
        return true;
    }

    // ============================================================================
    //  delescena : DeleteUndo guardaba la escena de cada curva como SceneAnimation* CRUDO.
    //
    //  La tabla de Undo.h lo declaraba "(a) puntero revalidado contra SceneAnimations", pero esa
    //  es JUSTO la validacion que Undo.h declara insuficiente para un elemento de lista: borrar
    //  la escena hace delete (DeleteActiveScene) y crear otra hace new (NewScene) -> el
    //  allocator RECICLA el bloque y el puntero muerto "revalida" contra una escena NUEVA que
    //  nunca tuvo esa curva. Es el mismo problema que KeyframesUndo ya resolvia bien, por INDICE
    //  remapeado (KFList::idx), con el notificador que UndoDeleteActiveScene ya emitia.
    //  El repro es el de la UI: borrar el objeto animado, borrar SU escena, crear otra y Ctrl+Z.
    //  Ademas fija el CRITERIO de la curva huerfana: no se pierde en silencio (eso era perdida de
    //  datos en un Ctrl+Z) y tampoco cae en una escena viva ajena: vuelve en una escena RECREADA.
    // ============================================================================
    if (cmd == "delscene") {
        bool ok = true;
        extern void RestartScene();
        extern void _AnimOfCardFwd();     // el "-" REAL de la tarjeta Animation (Properties.cpp)
        struct DE {
            static std::vector<AnimationObject>& Curves(int idx){
                return (idx == ActiveSceneAnim) ? AnimationObjects : SceneAnimations[idx]->objects;
            }
            static int Count(int idx, Object* o){             // NO desreferencia: compara punteros
                std::vector<AnimationObject>& lst = Curves(idx);
                int n = 0; for (size_t i = 0; i < lst.size(); i++) if (lst[i].obj == o) n++; return n;
            }
            static int CountAll(Object* o){
                int n = 0; for (size_t s = 0; s < SceneAnimations.size(); s++) n += Count((int)s, o); return n;
            }
        };

        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
        InitSceneAnimations();
        while (SceneAnimations.size() < 2) NewScene();       // [S0, S1]
        while (SceneAnimations.size() > 2){ SetActiveScene((int)SceneAnimations.size()-1); DeleteActiveScene(); }
        SetActiveScene(1);                                     // la activa es S1
        AnimationObjects.clear();
        for (size_t i = 0; i < SceneAnimations.size(); i++)
            if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();

        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); o->SetNameObj("ObjEsc");
        { AnimationObject ao; ao.obj = o;
          AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
          SetKeyCurve(ap, 1, 42.0f); AnimationObjects.push_back(ao); }   // su curva vive en S1
        const std::string nameS1 = SceneAnimations[1]->name;
        UndoClear();

        DeselectAll(); o->Select(); ActiveObj = o;
        ObjSelects.clear(); ObjSelects.push_back(o);
        Remove(false);                                        // borrado REAL (DeleteUndo se lleva la curva)

        const void* deletedDir = (const void*)SceneAnimations[1];
        _AnimOfCardFwd();                                      // el "-" sobre la escena S1 (deshacible desde la fase 6)
        if (SceneAnimations.size() != 1){ err = "delscene: el '-' no borro la escena"; return false; }
        const int iNew = NewScene();                       // el "+" : el paso de undo se QUEDO con S1 (no se
        const void* newDir = (const void*)SceneAnimations[iNew];   // libera), asi que su direccion no se recicla
        printf("      [delescena] escena borrada=%p escena nueva=%p %s\n", deletedDir, newDir,
               (deletedDir == newDir) ? "DIRECCION REUSADA (no deberia: S1 vive en el undo)"
                                        : "(direccion distinta: S1 vive en el paso de undo)");
        if (deletedDir == newDir) ok = false;

        UndoUndo();                                         // Ctrl+Z del BORRADO DE LA ESCENA: S1 vuelve
        UndoUndo();                                         // Ctrl+Z del BORRADO DEL OBJETO

        int iS1 = -1, iN = -1;
        for (size_t i = 0; i < SceneAnimations.size(); i++) {
            if ((const void*)SceneAnimations[i] == deletedDir) iS1 = (int)i;
            if ((const void*)SceneAnimations[i] == newDir) iN = (int)i;
        }
        const int inNew = iN >= 0 ? DE::Count(iN, o) : -1, inZero = DE::Count(0, o), inS1 = iS1 >= 0 ? DE::Count(iS1, o) : -1;
        const bool clean = (inNew == 0 && inZero == 0);
        printf("      [delescena] curvas en la escena NUEVA=%d, en la escena 0=%d (esperado 0 / 0) %s\n",
               inNew, inZero,
               clean ? "OK" : "<-- MAL (la curva cayo en una escena que nunca la tuvo)");
        if (!clean) ok = false;

        const int total = DE::CountAll(o);
        const bool recovered = (total == 1 && inS1 == 1 && iS1 == 1 && (int)SceneAnimations.size() == 3);
        printf("      [delescena] la curva volvio (escenas=%d, curvas suyas=%d, en '%s'=%d): esperado 3 escenas -la de "
               "origen devuelta a su lugar por el undo- y 1 curva en ella %s\n", (int)SceneAnimations.size(), total,
               nameS1.c_str(), inS1, recovered ? "OK" : "<-- MAL (Ctrl+Z que PIERDE la animacion en silencio)");
        if (!recovered) ok = false;

        UndoClear();
        if (!ok) { err = "delscene: DeleteUndo devuelve las curvas a la escena equivocada (o las pierde)"; return false; }
        return true;
    }

    // ============================================================================
    //  dopeobjanim : las filas "objanim:" (las curvas de TRANSFORM propias de una vertex anim)
    //  tienen el MISMO problema que ya se cerro para "objvtx:/objuv:/objnrm:": la clave dice QUE
    //  objeto pero NO de QUE vertex anim, y el resolver la ata a la ACTIVA al usarla
    //  (AnimActiveObject). DopeReleaseVertexAnim soltaba las otras TRES y a esta -que es ademas la
    //  fila PADRE- la dejaba: tras cambiar de anim, la tarjeta "Keyframe" editaba (y la 'X'
    //  borraba) la curva homonima de una anim que el usuario nunca eligio. Se cierra con el mismo
    //  criterio: se suelta, en TODOS los caminos que cambian la anim activa (elegir otra y borrar
    //  la actual).
    // ============================================================================
    if (cmd == "dopeobjanim") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        extern bool _DopeKeySelHasFwd(const std::string&, int, int, int);
        extern void AnimSelVertex(Mesh*, int);
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void _DeleteVertexFwdAnim(Mesh*);
        struct OA {
            // malla con DOS vertex anims; cada una con UNA curva propia de transform (valor 10 / 99)
            static Mesh* MakeMesh(){
                Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->SetNameObj("MallaOA");
                DeselectAll(); m->Select(); ActiveObj = m;
                ObjSelects.clear(); ObjSelects.push_back(m);
                std::vector<GLfloat> buf((size_t)m->vertexSize * 3, 1.0f);
                for (int k = 0; k < 2; k++){
                    char n[16]; sprintf(n, "VA%d", k);
                    VertexAnimation* an = new VertexAnimation(m, n); an->target = m;
                    NewActiveVertexAnimation(m, an);
                    VertexAnimSetKey(*an, 1, &buf[0], NULL, NULL, KfLinear);
                    AnimProperty& ap = ListProperty(an->curves, AnimPosition, AnimX);
                    SetKeyCurve(ap, 1, (k == 0) ? 10.0f : 99.0f);
                }
                return m;
            }
            static std::string ChannelX(Timeline* tl){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX)
                        return tl->dopeRows[i].ownerKey;
                return std::string();
            }
        };

        // ---- [A] ELEGIR otra vertex anim ----------------------------------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = OA::MakeMesh();
            AnimSelVertex(m, 0);
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = OA::ChannelX(tl);
            if (ow.empty() || ow.compare(0, 8, "objanim:") != 0){
                delete tl; err = "dopeobjanim: el dope no armo la fila 'objanim:' de la anim 0"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 10.0f)){
                delete tl; err = "dopeobjanim: el keyframe activo no arranco en la anim 0"; return false; }

            AnimSelVertex(m, 1);                              // el usuario elige la OTRA vertex anim
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            const bool still = _DopeKeySelHasFwd(ow, AnimPosition, AnimX, 1);
            printf("      [dopeobjanim] [A] elegido en VA0=10.0 -> tras elegir VA1 la tarjeta edita valor=%.1f "
                   "owner='%s', la clave sigue elegida=%d (esperado: nada / 0) %s\n", val,
                   _DopeActiveOwnerFwd().c_str(), still ? 1 : 0,
                   (ap1 == NULL && !still) ? "OK" : "<-- MAL (edita la curva de una anim que el usuario nunca eligio)");
            if (ap1 != NULL || still) ok = false;
            delete tl;
        }

        // ---- [B] BORRAR la vertex anim activa (el otro camino que cambia de lista) -----------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = OA::MakeMesh();
            AnimSelVertex(m, 1);
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = OA::ChannelX(tl);
            if (ow.empty()){ delete tl; err = "dopeobjanim: el dope no armo la fila de la anim 1"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
            _DeleteVertexFwdAnim(m);                        // el "-" borra la anim 1 -> queda la 0
            const bool still = _DopeKeySelHasFwd(ow, AnimPosition, AnimX, 1);
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            printf("      [dopeobjanim] [B] '-' de la vertex anim: la tarjeta edita valor=%.1f, la clave sigue "
                   "elegida=%d (esperado: nada / 0) %s\n", val, still ? 1 : 0,
                   (ap1 == NULL && !still) ? "OK" : "<-- MAL (la seleccion cayo sobre la anim que quedo)");
            if (ap1 != NULL || still) ok = false;
            delete tl;
        }

        if (!ok) { err = "dopeobjanim: las filas 'objanim:' no se sueltan al cambiar de vertex anim"; return false; }
        return true;
    }

    // ============================================================================
    //  dopeserial : EL NOMBRE SE RECICLA. La clave del dope tiene que llevar al dueno por
    //  SERIAL (identidad estable), no por nombre.
    //
    //  Hasta la ronda 8 el dueno iba adentro de la clave POR NOMBRE ("arm:RigA/k0/b0") y el
    //  comentario que lo justificaba decia que un rename posterior "degrada a perder la
    //  seleccion". Es FALSO: el nombre es unico EN UN MOMENTO DADO pero se LIBERA al
    //  renombrar (y al borrar), y el sistema de nombres unicos se lo da al siguiente que lo
    //  pida. Un NOMBRE RECICLADO es el equivalente exacto del PUNTERO RECICLADO que la ronda
    //  8 arreglo en DeleteUndo: delete + new = misma direccion; rename + rename = mismo
    //  nombre. Con DOS duenos DEL MISMO TIPO la clave vieja cae sobre el ajeno, en silencio.
    //  El test 'dopelist' [C] no lo agarraba porque tenia UN SOLO rig: sin un segundo dueno
    //  que tome el nombre libre, el rename efectivamente "solo" perdia la seleccion.
    //  Los tres repros:
    //   [A] dos RIGS: elegir el keyframe de RigA, renombrar RigA -> "RigViejo" y RigB ->
    //       "RigA", abrir RigB. Por nombre: la tarjeta editaba la curva de RigB.
    //   [B] dos OBJETOS de escena ("obj:e<N>/<objeto>"): mismo mecanismo.
    //   [C] BORRAR y RECREAR: animar un cubo, borrarlo, crear otro que TOMA el nombre
    //       liberado. Por nombre: la clave vieja matchea al cubo NUEVO apenas se le pone un
    //       keyframe (es el mismo escenario que cita el comentario de DeleteUndo).
    //  Ahora el dueno va por Object::serial (Core): monotono, asignado al nacer, sin reuso.
    // ============================================================================
    if (cmd == "dopeserial") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        extern void Remove(bool);
        struct S {
            // la clave es "<lista>:...#<serial>..." -> el id tiene que aparecer como un SEGMENTO
            // entero (entre ':' o '/' y '/' o el final). Sin esto "#7" matchearia "#71".
            static bool OwnerKey(const std::string& k, const std::string& id){
                if (id.empty()) return false;
                size_t p = k.find(id);
                while (p != std::string::npos){
                    const bool left  = (p > 0) && (k[p-1] == ':' || k[p-1] == '/');
                    const size_t e   = p + id.size();
                    const bool right = (e == k.size()) || k[e] == '/';
                    if (left && right) return true;
                    p = k.find(id, p + 1);
                }
                return false;
            }
            // el ownerKey de la fila del canal X Location DE ESE DUENO, tal cual lo dejaria un click
            static std::string ChannelX(Timeline* tl, const Object* o){
                const std::string id = DopeIdOwner(o);
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX &&
                        OwnerKey(tl->dopeRows[i].ownerKey, id))
                        return tl->dopeRows[i].ownerKey;
                return std::string();
            }
            static bool HasRowWith(Timeline* tl, const std::string& owner){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].ownerKey == owner) return true;
                return false;
            }
            // rig con UN hueso, UN clip ("K0") y UN keyframe de X Location en el frame 1
            static Armature* Rig(const char* name, float value){
                Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj(name);
                W3dBone b; b.name = "hueso0"; b.select = true; a->bones.push_back(b);
                CreateAnimation(a); a->animations[0]->name = "K0";
                AnimProperty& ap = a->animations[0]->TrackOf(0).PropertyOf(AnimPosition, AnimX);
                SetKeyCurve(ap, 1, value);
                return a;
            }
            static void NewCurve(std::vector<AnimationObject>& lst, Object* o, float v){
                AnimationObject ao; ao.obj = o;
                AnimProperty& ap = ListProperty(ao.Properties, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, v);
                lst.push_back(ao);
            }
            // escena limpia con UNA sola animacion de escena y sin curvas
            static void OnlyScene(){
                ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
                InitSceneAnimations();
                SetActiveScene(0);
                AnimationObjects.clear();
                for (size_t i = 0; i < SceneAnimations.size(); i++)
                    if (SceneAnimations[i]) SceneAnimations[i]->objects.clear();
            }
        };

        // ---- [A] DOS RIGS y el nombre que cambia de dueno -----------------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* rA = S::Rig("RigA", 100.0f);
            Armature* rB = S::Rig("RigB", 900.0f);
            ActiveAnimKind = 1; ActiveAnimArm = rA; rA->activeAnim = 0;
            InteractionMode = PoseMode;                       // el dope solo lista huesos posando
            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = S::ChannelX(tl, rA);
            if (ow.empty()){ delete tl; err = "dopeserial: el dope no armo la fila del canal de RigA"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);    // el usuario clickea el keyframe de RigA
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 100.0f)){
                delete tl; err = "dopeserial: el keyframe activo no arranco en RigA"; return false; }

            rA->SetNameObj("RigViejo");                       // el nombre "RigA" queda LIBRE...
            rB->SetNameObj("RigA");                           // ...y se lo lleva el otro rig
            if (rB->name != "RigA"){ delete tl; err = "dopeserial: RigB no pudo tomar el nombre liberado"; return false; }

            ActiveAnimArm = rB; rB->activeAnim = 0;           // el usuario abre el rig AJENO
            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            tl->BuildDopeRows();
            const bool matches = S::HasRowWith(tl, ow);
            printf("      [dopeserial] [A] dos rigs + rename cruzado: en el rig AJENO la tarjeta Keyframe edita "
                   "valor=%.1f owner='%s', la clave matchea esa fila=%d (esperado: nada / 0) %s\n",
                   val, _DopeActiveOwnerFwd().c_str(), matches ? 1 : 0,
                   (ap1 == NULL && !matches) ? "OK" : "<-- MAL (el nombre reciclado ata la clave al rig equivocado)");
            if (ap1 != NULL || matches) ok = false;
            delete tl;
        }

        // ---- [B] DOS OBJETOS de escena y el mismo cruce de nombres --------------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            S::OnlyScene();
            Object* oA = NewMesh(MeshType(MeshType::cube), NULL, false); oA->SetNameObj("ObjA");
            Object* oB = NewMesh(MeshType(MeshType::cube), NULL, false); oB->SetNameObj("ObjB");
            DeselectAll(); oA->Select(); oB->Select(); ActiveObj = oA;
            ObjSelects.clear(); ObjSelects.push_back(oA); ObjSelects.push_back(oB);
            S::NewCurve(AnimationObjects, oA, 77.0f);
            S::NewCurve(AnimationObjects, oB, 500.0f);

            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = S::ChannelX(tl, oA);
            if (ow.empty()){ delete tl; err = "dopeserial: el dope no armo la fila del canal de ObjA"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 77.0f)){
                delete tl; err = "dopeserial: el keyframe activo no arranco en ObjA"; return false; }

            // ObjA se va de la escena (deja de estar animado/seleccionado) y ObjB toma su nombre
            oA->SetNameObj("ObjViejo");
            oB->SetNameObj("ObjA");
            if (oB->name != "ObjA"){ delete tl; err = "dopeserial: ObjB no pudo tomar el nombre liberado"; return false; }
            // la curva de ObjA se va (el usuario la borro): la unica fila viva es la de ObjB
            AnimationObjects.erase(AnimationObjects.begin());

            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            tl->BuildDopeRows();
            const bool matches = S::HasRowWith(tl, ow);
            printf("      [dopeserial] [B] dos objetos + rename cruzado: la tarjeta edita valor=%.1f owner='%s', "
                   "matchea=%d (esperado: nada / 0) %s\n", val, _DopeActiveOwnerFwd().c_str(), matches ? 1 : 0,
                   (ap1 == NULL && !matches) ? "OK" : "<-- MAL (la clave cayo sobre el objeto que tomo el nombre)");
            if (ap1 != NULL || matches) ok = false;
            delete tl;
        }

        // ---- [C] BORRAR y RECREAR: el objeto nuevo toma el nombre liberado ------------------
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            S::OnlyScene();
            UndoClear();
            Object* o1 = NewMesh(MeshType(MeshType::cube), NULL, false); o1->SetNameObj("CuboAnim");
            DeselectAll(); o1->Select(); ActiveObj = o1;
            ObjSelects.clear(); ObjSelects.push_back(o1);
            S::NewCurve(AnimationObjects, o1, 100.0f);

            Timeline* tl = new Timeline(); tl->Resize(900, 300);
            tl->BuildDopeRows();
            const std::string ow = S::ChannelX(tl, o1);
            if (ow.empty()){ delete tl; err = "dopeserial: el dope no armo la fila del cubo animado"; return false; }
            _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
            int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
            if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 100.0f)){
                delete tl; err = "dopeserial: el keyframe activo no arranco en el cubo animado"; return false; }

            Remove(false);                                  // el usuario borra el cubo (con su undo)
            Object* o2 = NewMesh(MeshType(MeshType::cube), NULL, false); o2->SetNameObj("CuboAnim");
            if (o2->name != "CuboAnim"){ delete tl; err = "dopeserial: el cubo nuevo no tomo el nombre liberado"; return false; }
            DeselectAll(); o2->Select(); ActiveObj = o2;
            ObjSelects.clear(); ObjSelects.push_back(o2);
            S::NewCurve(AnimationObjects, o2, 900.0f);      // y le ponen un keyframe

            int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
            const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
            tl->BuildDopeRows();
            const bool matches = S::HasRowWith(tl, ow);
            printf("      [dopeserial] [C] borrar y recrear con el nombre libre: la tarjeta edita valor=%.1f "
                   "owner='%s', matchea=%d (esperado: nada / 0) %s\n", val, _DopeActiveOwnerFwd().c_str(),
                   matches ? 1 : 0,
                   (ap1 == NULL && !matches) ? "OK" : "<-- MAL (el cubo NUEVO heredo la seleccion del muerto)");
            if (ap1 != NULL || matches) ok = false;
            delete tl;
        }

        if (!ok) { err = "dopeserial: la clave del dope identifica al dueno por un nombre que se recicla"; return false; }
        return true;
    }

    // ============================================================================
    //  dopevtxundo : el CUARTO camino que cambia la vertex anim activa (DeleteUndo) y la
    //  rama "objanim:" que no validaba al dueno.
    //
    //  La anim activa NO es un solo global: es el PAR (ActiveAnimKind, ActiveAnimMesh) mas el
    //  currentAnim de esa malla. DopeReleaseVertexAnim se llamaba desde los dos caminos que
    //  cambian la anim DENTRO de la malla (AnimSelVertex y DeleteVertexAnimOf), pero la mitad
    //  de la MALLA se escapo: DeleteUndo la toca por los dos lados (Detach() la pone en NULL
    //  al borrar lo que la contiene, Apply() la RESTAURA al deshacer) y no soltaba nada.
    //  Ademas la rama "objanim:" de DopeResolveProp era la UNICA que ni miraba al dueno:
    //  resolvia derecho por AnimActiveObject(ActiveAnimMesh).
    //  REPRO: MallaZA con vertex anim (curva X=10) y MallaZB con vertex anim (curva X=77).
    //  Elegir la anim de A, borrar A, elegir la anim de B, clickear su keyframe (edita 77, OK),
    //  Ctrl+Z del borrado -> ActiveAnimMesh vuelve a MallaZA con la clave de MallaZB puesta y
    //  la tarjeta editaba 10.0, la curva de OTRA malla.
    //  Se arreglan LAS DOS MITADES y el test las cubre por separado:
    //   (1) tras el Ctrl+Z la seleccion del dope quedo SUELTA (DeleteUndo avisa), y
    //   (2) aunque se vuelva a poner la clave ajena a mano, el resolver la rechaza.
    // ============================================================================
    if (cmd == "dopevtxundo") {
        bool ok = true;
        extern void RestartScene();
        extern void _DopePickKeyFwd(const std::string&, int, int, int);
        extern std::string _DopeActiveOwnerFwd();
        extern void AnimSelVertex(Mesh*, int);
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void Remove(bool);
        struct VU {
            // malla con UNA vertex anim que trae UN keyframe de vertices y UNA curva propia de
            // transform (X Location) con el valor pedido
            static Mesh* MakeMesh(const char* name, float value){
                Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->SetNameObj(name);
                DeselectAll(); m->Select(); ActiveObj = m;
                ObjSelects.clear(); ObjSelects.push_back(m);
                std::vector<GLfloat> buf((size_t)m->vertexSize * 3, 1.0f);
                VertexAnimation* an = new VertexAnimation(m, "VA0"); an->target = m;
                NewActiveVertexAnimation(m, an);
                VertexAnimSetKey(*an, 1, &buf[0], NULL, NULL, KfLinear);
                AnimProperty& ap = ListProperty(an->curves, AnimPosition, AnimX);
                SetKeyCurve(ap, 1, value);
                return m;
            }
            static std::string ChannelX(Timeline* tl){
                for (size_t i = 0; i < tl->dopeRows.size(); i++)
                    if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX)
                        return tl->dopeRows[i].ownerKey;
                return std::string();
            }
        };

        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        Mesh* mA = VU::MakeMesh("MallaZA", 10.0f);
        Mesh* mB = VU::MakeMesh("MallaZB", 77.0f);

        AnimSelVertex(mA, 0);                                 // la anim activa es la de MallaZA
        DeselectAll(); mA->Select(); ActiveObj = mA;
        ObjSelects.clear(); ObjSelects.push_back(mA);
        Remove(false);                                      // borrar MallaZA (DeleteUndo guarda kind=3 + mesh=A)

        AnimSelVertex(mB, 0);                                 // el usuario pasa a la anim de MallaZB
        DeselectAll(); mB->Select(); ActiveObj = mB;
        ObjSelects.clear(); ObjSelects.push_back(mB);
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        const std::string ow = VU::ChannelX(tl);
        if (ow.empty() || ow.compare(0, 8, "objanim:") != 0){
            delete tl; err = "dopevtxundo: el dope no armo la fila 'objanim:' de MallaZB"; return false; }
        _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
        int k0 = -1; AnimProperty* ap0 = DopeActiveKeyframe(&k0);
        if (!(ap0 && k0 >= 0 && ap0->keyframes[k0].value == 77.0f)){
            delete tl; err = "dopevtxundo: el keyframe activo no arranco en MallaZB"; return false; }

        UndoUndo();                                       // Ctrl+Z del borrado: vuelve MallaZA
        const bool returned = (ActiveAnimKind == 3 && ActiveAnimMesh == mA);
        printf("      [dopevtxundo] tras Ctrl+Z ActiveAnimKind=%d ActiveAnimMesh=%s (esperado 3 / MallaZA)\n",
               ActiveAnimKind, ActiveAnimMesh ? ActiveAnimMesh->name.c_str() : "NULL");
        if (!returned){ delete tl; err = "dopevtxundo: el undo no restauro la vertex anim de MallaZA"; return false; }

        // (1) DeleteUndo::Aplicar cambio la malla activa -> tiene que haber SOLTADO la seleccion
        const bool released = (_DopeActiveOwnerFwd() == "(ninguno)");
        printf("      [dopevtxundo] (1) tras el Ctrl+Z el keyframe activo quedo suelto=%d owner='%s' "
               "(esperado 1 / '(ninguno)') %s\n", released ? 1 : 0, _DopeActiveOwnerFwd().c_str(),
               released ? "OK" : "<-- MAL (DeleteUndo::Aplicar cambia la anim activa y no suelta el dope)");
        if (!released) ok = false;

        // (2) y aunque la clave ajena se vuelva a poner a mano, el resolver la rechaza
        _DopePickKeyFwd(ow, AnimPosition, AnimX, 1);
        int k1 = -1; AnimProperty* ap1 = DopeActiveKeyframe(&k1);
        const float val = (ap1 && k1 >= 0) ? ap1->keyframes[k1].value : -1.0f;
        printf("      [dopevtxundo] (2) con la clave de MallaZB y MallaZA activa la tarjeta edita valor=%.1f "
               "owner='%s' (esperado: nada, no 10.0 de MallaZA) %s\n", val, _DopeActiveOwnerFwd().c_str(),
               (ap1 == NULL) ? "OK" : "<-- MAL (la rama 'objanim:' no valida al dueno)");
        if (ap1 != NULL) ok = false;
        delete tl;

        if (!ok) { err = "dopevtxundo: cambiar la vertex anim activa desde el undo deja la seleccion del dope apuntando a otra malla"; return false; }
        return true;
    }

    // ============================================================================
    //  poseborra : borrar el clip activo tiene que INVALIDAR el cache de pose.
    //  EvaluatePoseSkeleton se saltea el trabajo comparando (frame, INDICE del clip)
    //  -lastPoseFrame / lastPoseAnim-, y DeleteActiveAnimation dejaba activeAnim con el MISMO
    //  numero (que ya apunta a OTRO clip) sin tocar el cache: el viewport seguia mostrando la
    //  pose del clip BORRADO hasta que cambiara el frame. Reordenar SI lo invalidaba a proposito
    //  (ClipSwapInArm) y el 2D tambien (Arm2DDeleteActiveAnimation): al borrado 3D se le olvido.
    // ============================================================================
    if (cmd == "posedelete") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigPose");
        W3dBone b; b.name = "Hueso"; a->bones.push_back(b);
        CreateAnimation(a); CreateAnimation(a);
        a->animations[0]->name = "C0"; a->animations[1]->name = "C1";
        ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = 0;
        UndoClear();

        EvaluatePoseSkeleton(a, CurrentFrame);            // deja el cache en (frame, clip 0)
        const unsigned series0 = a->poseSerial;
        EvaluatePoseSkeleton(a, CurrentFrame);            // control: el cache SI evita el recalculo
        const bool cached = (a->poseSerial == series0);

        UndoDeleteClipArm(a);                             // el "-" borra C0: activeAnim sigue en 0, que ahora es C1
        if (a->animations.size() != 1 || a->activeAnim != 0){ err = "posedelete: el '-' no dejo un solo clip activo"; return false; }

        EvaluatePoseSkeleton(a, CurrentFrame);            // MISMO frame, MISMO numero de clip: otro clip
        const bool recalculated = (a->poseSerial != series0);
        printf("      [poseborra] cache activo=%d | tras borrar el clip activo re-evalua la pose=%d "
               "(esperado 1 / 1) %s\n", cached?1:0, recalculated?1:0,
               (cached && recalculated) ? "OK" : "<-- MAL (el viewport se queda con la pose del clip BORRADO)");
        if (!cached || !recalculated) ok = false;

        if (!ok) { err = "posedelete: borrar el clip activo no invalida el cache de pose"; return false; }
        return true;
    }

    // ---- vgmove / uvgmover <dir> : botones upload(-1)/bajar(+1) de las tarjetas ----
    if (cmd == "vgmove" || cmd == "uvgmove") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = cmd + ": no hay malla activa"; return false; }
        int dir = 0; ss >> dir;
        if (dir != -1 && dir != 1) { err = cmd + ": dir tiene que ser -1 o 1"; return false; }
        if (cmd == "vgmove") MoveActiveVertexGroup(m, dir);
        else                  MoveActiveUVGroup(m, dir);
        std::string s;
        if (cmd == "vgmove") { for (size_t i=0;i<m->vertexGroups.size();i++){ s += " '"; s += m->vertexGroups[i]->name; s += "'"; }
                                printf("      [vgmover] %d ->%s (activo=%d)\n", dir, s.c_str(), m->activeGroup); }
        else                  { for (size_t i=0;i<m->uvGroups.size();i++){ s += " '"; s += m->uvGroups[i]->name; s += "'"; }
                                printf("      [uvgmover] %d ->%s (activo=%d)\n", dir, s.c_str(), m->uvActiveGroup); }
        return true;
    }

    handled = false;
    return false;
}
