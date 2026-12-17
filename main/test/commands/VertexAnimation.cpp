#include "Helpers.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

static int g_vtopoOldVc = 0;   // vtxtopostart/check: conteo de verts antes de editar la topologia

bool ScriptVertexAnimationCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "meshkeylayers") {
        int frame; std::string expected;
        if (!(ss >> frame >> expected)) { err = "meshkeylayers <frame> <PNU|->"; return false; }
        Mesh* m = ScriptActiveMesh();
        VertexAnimationActive* va = FindTargetAnim(m);
        if (!m || !va || va->currentAnim < 0 || va->currentAnim >= (int)m->animations.size()) {
            err = "meshkeylayers: sin animación activa"; return false;
        }
        VertexAnimation* anim = m->animations[va->currentAnim];
        std::string layers;
        for (size_t i = 0; i < anim->frames.size(); ++i) {
            VertexFrame* key = anim->frames[i];
            if (key->frame != frame) continue;
            if (key->positions) layers += "P";
            if (key->normals) layers += "N";
            if (key->uvs) layers += "U";
        }
        if (layers.empty()) layers = "-";
        if (layers != expected) { err = "meshkeylayers: " + layers + " (esperado " + expected + ")"; return false; }
        return true;
    }
    // ---- objanimnew : crea una vertex/object animation nueva en la malla activa y la activa (kind 3) ----
    if (cmd == "objanimnew") {
        Mesh* m = ScriptActiveMesh(); if(!m){ err="sin malla"; return false; }
        extern void AnimSelVertex(Mesh*, int);
        // crear una anim vacia con 1 frame (la malla como esta) via el mismo path del editor no exportado; aca simple:
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        VertexAnimation* an = new VertexAnimation(m, "TestObjAnim");
        NewActiveVertexAnimation(m, an);
        AnimSelVertex(m, (int)m->animations.size()-1);
        printf("      [objanimnew] anims=%d kind=%d\n", (int)m->animations.size(), ActiveAnimKind);
        return true;
    }
    // ---- vtxtest : valida el modelo NUEVO de vertex animation (keyframes en cuadros
    //      arbitrarios, orden automatico, interpolacion lineal entre medio) ----
    if (cmd == "vtxtest") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        VertexAnimation* an = new VertexAnimation(m, "VtxTest");
        an->target = m;
        NewActiveVertexAnimation(m, an);
        AnimSelVertex(m, (int)m->animations.size()-1);
        // keyframes DESORDENADOS: 3 (x=0), 10 (x=100), 5 (x=50)
        int fr[3]  = {3,10,5};
        float xs[3]= {0.0f,100.0f,50.0f};
        for (int i=0;i<3;i++){ CurrentFrame=fr[i]; m->vertex[0]=xs[i]; VertexAnimInsertKeyframe(); }
        printf("      [vtxtest] frames (deben quedar 3,5,10):");
        for (size_t k=0;k<an->frames.size();k++) printf(" %d", an->frames[k]->frame);
        printf("  interp0=%d\n", an->frames.empty()?-1:an->frames[0]->interp);
        // evaluar en 7 (entre 5=x50 y 10=x100, lineal): t=(7-5)/(10-5)=0.4 -> 50+0.4*50 = 70
        EvalVertexAnim(*an, m, 7.0f);
        printf("      [vtxtest] eval frame7 x0=%.1f (esperado 70.0)\n", m->vertex[0]);
        // evaluar en 3 (primer keyframe) -> x0 = 0 ; en 10 -> 100 ; en 5 -> 50
        EvalVertexAnim(*an,m,3.0f);  float a=m->vertex[0];
        EvalVertexAnim(*an,m,5.0f);  float b=m->vertex[0];
        EvalVertexAnim(*an,m,10.0f); float c=m->vertex[0];
        printf("      [vtxtest] f3=%.1f f5=%.1f f10=%.1f (esperado 0/50/100)\n", a,b,c);
        return true;
    }
    // ---- vtxeditsync : el overlay de Edit Mode debe SEGUIR la vertex anim del frame ----
    if (cmd == "vtxeditsync") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern bool LayoutToggleEditMode();
        // anim con 2 keyframes: frame1 (x0 original) y frame10 (x0=+5)
        VertexAnimation* an = new VertexAnimation(m, "EditSync"); an->target = m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        float x0orig = m->vertex[0];
        CurrentFrame=1;  VertexAnimInsertKeyframe();
        CurrentFrame=10; m->vertex[0]=x0orig+5.0f; VertexAnimInsertKeyframe();
        // entrar a Edit Mode (construye el EditMesh en la pose actual = frame10)
        CurrentFrame=1; EvalVertexAnim(*an,m,1.0f);  // volver a reposo antes de editar
        if (InteractionMode!=EditMode) LayoutToggleEditMode();
        m->EnsureEdit(); // el render loop lo construye al dibujar; aca a mano (headless)
        if (InteractionMode!=EditMode || !m->edit){ err="no entro a edit"; return false; }
        // buscar el editVert que mapea al render-vertice 0
        int k0=-1; for (size_t k=0;k<m->edit->editVerts.size();k++) if (m->edit->editVerts[k]==0){ k0=(int)k; break; }
        if (k0<0){ err="no encontro editVert del vert 0"; return false; }
        // scrubbear a frame10: EvalVertexAnim deforma vertex[] y bumpea skinGeomVersion.
        // El overlay (pos[]) queda VIEJO hasta que RenderEditOverlay lo re-sincronice.
        CurrentFrame=10; EvalVertexAnim(*an,m,10.0f);
        float renderX = m->vertex[0];
        float oldOverlay = m->edit->pos[k0*3];
        // el auto-sync DEBE detectar el cambio de version (esto es lo que gatilla el fix)
        bool versionChange = (m->edit->syncedGeomVersion != (unsigned)m->skinGeomVersion);
        // simular lo que hace Mesh::RenderEditOverlay: si difiere la version -> SyncPos
        if (m->edit->syncedGeomVersion != (unsigned)m->skinGeomVersion) m->edit->SyncPos();
        float newOverlay = m->edit->pos[k0*3];
        printf("      [vtxeditsync] render f10 x0=%.2f | overlay viejo=%.2f | tras auto-sync=%.2f | versionCambio=%d\n",
               renderX, oldOverlay, newOverlay, versionChange?1:0);
        bool ok = versionChange &&
                  (newOverlay > renderX-0.01f && newOverlay < renderX+0.01f) &&
                  (oldOverlay < renderX-0.01f); // el viejo NO coincidia, el nuevo SI
        printf("      [vtxeditsync] %s (overlay se auto-sincroniza con el render)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxdope : move/borrar/interpolar keyframes de vertices (los helpers del dope) ----
    if (cmd == "vtxdope") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern bool VertexAnimDeleteFrame(VertexAnimation&, int);
        extern void VertexAnimSetInterp(VertexAnimation&, int, int);
        extern void VertexAnimSort(VertexAnimation&);
        VertexAnimation* an = new VertexAnimation(m, "DopeTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // 3 keyframes: 1(x0), 5(x50), 10(x100)
        int fr[3]={1,5,10}; float xs[3]={0,50,100};
        for (int i=0;i<3;i++){ CurrentFrame=fr[i]; m->vertex[0]=xs[i]; VertexAnimInsertKeyframe(); }
        printf("      [vtxdope] inicial:"); for(size_t k=0;k<an->frames.size();k++) printf(" %d",an->frames[k]->frame); printf("\n");
        // INTERPOLACION: frame 5 -> constante
        VertexAnimSetInterp(*an, 5, KfConstant);
        int i5=-1; for(size_t k=0;k<an->frames.size();k++) if(an->frames[k]->frame==5) i5=(int)k;
        bool okI = (i5>=0 && an->frames[i5]->interp==KfConstant);
        // con frame5=constante, eval en 7 (entre 5 y 10) debe dar x=50 (escalon, no interpola)
        EvalVertexAnim(*an,m,7.0f); bool okC = (m->vertex[0]>49.9f && m->vertex[0]<50.1f);
        printf("      [vtxdope] interp5=constante -> eval f7 x0=%.1f (esperado 50=escalon) %s\n", m->vertex[0], (okI&&okC)?"OK":"FALLO");
        // MOVER: simular lo que hace el confirm del dope: frame 10 -> 15, reordenar
        for(size_t k=0;k<an->frames.size();k++) if(an->frames[k]->frame==10) an->frames[k]->frame=15;
        VertexAnimSort(*an);
        printf("      [vtxdope] tras mover 10->15:"); for(size_t k=0;k<an->frames.size();k++) printf(" %d",an->frames[k]->frame);
        EvalVertexAnim(*an,m,15.0f); printf("  | eval f15 x0=%.1f (esperado 100)\n", m->vertex[0]);
        bool okM = (m->vertex[0]>99.9f && m->vertex[0]<100.1f);
        // BORRAR: sacar frame 5 -> quedan 1,15
        VertexAnimDeleteFrame(*an, 5);
        printf("      [vtxdope] tras borrar 5:"); for(size_t k=0;k<an->frames.size();k++) printf(" %d",an->frames[k]->frame); printf("\n");
        bool okB = (an->frames.size()==2 && an->frames[0]->frame==1 && an->frames[1]->frame==15);
        bool ok = okI && okC && okM && okB;
        printf("      [vtxdope] %s (interp=%d mover=%d borrar=%d)\n", ok?"OK":"FALLO", (okI&&okC)?1:0, okM?1:0, okB?1:0);
        return ok;
    }
    // ---- vtxserial : round-trip de la serializacion binaria de frames de vertices ----
    if (cmd == "vtxserial") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void VertexAnimSetInterp(VertexAnimation&, int, int);
        extern void VertexAnimSerialize(const VertexAnimation&, std::vector<unsigned char>&);
        extern bool VertexAnimDeserialize(VertexAnimation&, const unsigned char*, size_t);
        VertexAnimation* an = new VertexAnimation(m, "SerialTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        int fr[3]={2,7,20}; float xs[3]={1.5f,9.0f,-3.0f};
        for (int i=0;i<3;i++){ CurrentFrame=fr[i]; m->vertex[0]=xs[i]; VertexAnimInsertKeyframe(); }
        VertexAnimSetInterp(*an, 7, KfConstant);
        std::vector<unsigned char> blob; VertexAnimSerialize(*an, blob);
        printf("      [vtxserial] blob=%d bytes, frames=%d\n", (int)blob.size(), (int)an->frames.size());
        // deserializar en una anim NUEVA (target = misma malla para vc)
        VertexAnimation* an2 = new VertexAnimation(m, "SerialTest2"); an2->target=m;
        bool ok = VertexAnimDeserialize(*an2, blob.empty()?0:&blob[0], blob.size());
        bool match = ok && an2->frames.size()==an->frames.size();
        for (size_t k=0; match && k<an2->frames.size(); k++){
            if (an2->frames[k]->frame != an->frames[k]->frame) match=false;
            if (an2->frames[k]->interp != an->frames[k]->interp) match=false;
            if (an2->frames[k]->positions[0] != an->frames[k]->positions[0]) match=false;
        }
        printf("      [vtxserial] deser=%d frames2:", ok?1:0);
        if (ok) for (size_t k=0;k<an2->frames.size();k++) printf(" %d(i%d,x%.1f)", an2->frames[k]->frame, an2->frames[k]->interp, an2->frames[k]->positions[0]);
        printf("\n      [vtxserial] %s (round-trip preserva frame/interp/pos)\n", match?"OK":"FALLO");
        delete an2; // an sigue en m->animations
        return match;
    }
    // ---- vtxuv : UV animados por keyframe (morph de UV, IGUAL que las posiciones) ----
    //      prueba: interpolacion en el medio + serializacion round-trip + remap por loop cut.
    //      Las UV se capturan por SU camino (VertexAnimInsertKeyframeUV, curva UV
    //      separada); aca ademas se keyframean las posiciones en los mismos cuadros
    //      (frames con AMBAS capas: tambien tiene que remapear/serializar bien).
    if (cmd == "vtxuv") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void VertexAnimInsertKeyframeUV();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern void VertexAnimSerialize(const VertexAnimation&, std::vector<unsigned char>&);
        extern bool VertexAnimDeserialize(VertexAnimation&, const unsigned char*, size_t);
        const int V = m->vertexSize;
        // asegurar UV en la malla (si el primitivo no trae capa, creo una sintetica para el test)
        if (!m->uv){ m->uv = new GLfloat[V*2]; for(int i=0;i<V*2;i++) m->uv[i]=0.0f; }
        VertexAnimation* an = new VertexAnimation(m, "UVTest"); an->target=m;
        an->UseUV = true;   // como hace NewVertexAnimation cuando la malla tiene UV
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // frame 1: mapeo A ; frame 20: mapeo B (= A + 0.5). Posiciones + UV en cada cuadro.
        CurrentFrame=1;  for(int i=0;i<V*2;i++) m->uv[i]=0.1f*(float)(i%10);
        VertexAnimInsertKeyframe(); VertexAnimInsertKeyframeUV();
        CurrentFrame=20; for(int i=0;i<V*2;i++) m->uv[i]+=0.5f;
        VertexAnimInsertKeyframe(); VertexAnimInsertKeyframeUV();
        // eval en el MEDIO (frame 10): m->uv debe ser el lerp exacto de A y B. Ensucio antes.
        for(int i=0;i<V*2;i++) m->uv[i]=-999.0f;
        const float fr=10.0f; EvalVertexAnim(*an, m, fr);
        const float t=(fr-1.0f)/(20.0f-1.0f);
        int bad=0; float maxerr=0;
        for(int i=0;i<V*2;i++){ float A=0.1f*(float)(i%10), B=A+0.5f, exp=A*(1-t)+B*t;
            float e=fabsf(m->uv[i]-exp); if(e>maxerr)maxerr=e; if(e>1e-4f)bad++; }
        printf("      [vtxuv] eval medio t=%.2f: maxerr=%.6f bad=%d/%d\n", t, maxerr, bad, V*2);
        // serializacion round-trip: la UV sobrevive?
        std::vector<unsigned char> blob; VertexAnimSerialize(*an, blob);
        VertexAnimation* an2 = new VertexAnimation(m,"UVTest2"); an2->target=m;
        bool des = VertexAnimDeserialize(*an2, blob.empty()?0:&blob[0], blob.size());
        int uvdiff=0;
        if(des && an2->UseUV && an2->frames.size()==an->frames.size()){
            for(size_t k=0;k<an2->frames.size();k++){ const GLfloat* a=an->frames[k]->uvs, *b=an2->frames[k]->uvs;
                if(!a||!b){ uvdiff=-1; break; } for(int i=0;i<V*2;i++) if(fabsf(a[i]-b[i])>1e-5f) uvdiff++; }
        } else uvdiff=-2;
        printf("      [vtxuv] serial: blob=%d des=%d UseUV2=%d uvdiff=%d\n", (int)blob.size(), des?1:0, an2->UseUV?1:0, uvdiff);
        delete an2;
        // loop cut: los verts del corte deben quedar con UV INTERPOLADA en cada keyframe (no basura).
        const int vcpre=m->vertexSize;
        m->LoopCutEdit(0,1,0);
        const int vcpost=m->vertexSize;
        // chequear los KEYFRAMES directamente (robusto ante el re-derivado de capas de GenerateRender):
        // ningun uv NaN/absurdo y el conteo remapeado correcto.
        int kfNaN=0; float kfMax=0; bool uvsLive=true;
        for(size_t k=0;k<an->frames.size();k++){ const GLfloat* u=an->frames[k]->uvs;
            if(!u){ uvsLive=false; continue; }
            for(int i=0;i<vcpost*2;i++){ if(u[i]!=u[i])kfNaN++; if(fabsf(u[i])>kfMax)kfMax=fabsf(u[i]); } }
        printf("      [vtxuv] loop cut vc=%d->%d anim.vcount=%d kfUvsVivas=%d kfNaN=%d kfMax=%.2f\n",
               vcpre, vcpost, an->vcount, uvsLive?1:0, kfNaN, kfMax);
        bool ok = (bad==0) && des && (uvdiff==0) && (an->vcount==vcpost) && uvsLive && (kfNaN==0) && (kfMax<10.0f);
        printf("      [vtxuv] %s (UV morph + serial + loop cut remap)\n", ok?"OK":"FALLO");
        return ok;
    }

    // ---- vtxsetup : crea una vertex anim con keyframes (para probar el guardado) ----
    if (cmd == "vtxsetup") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void VertexAnimSetInterp(VertexAnimation&, int, int);
        VertexAnimation* an = new VertexAnimation(m, "MiAnim"); an->target=m;
        an->startFrame=1; an->endFrame=40; an->fps=24;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        int fr[3]={3,8,15}; float xs[3]={1.0f,2.0f,3.0f};
        for (int i=0;i<3;i++){ CurrentFrame=fr[i]; m->vertex[0]=xs[i]; VertexAnimInsertKeyframe(); }
        VertexAnimSetInterp(*an, 8, KfConstant);
        // ademas un keyframe de TRANSFORM (curva) para probar que las curvas tambien se guardan
        ActiveObj = m; CurrentFrame=5; m->pos.x = 2.0f; InsertKeyframeObject(); // (ObjectMode.h ya la declara)
        printf("      [vtxsetup] anim '%s' frames:", an->name.c_str());
        for(size_t k=0;k<an->frames.size();k++) printf(" %d(i%d,x%.1f)", an->frames[k]->frame, an->frames[k]->interp, an->frames[k]->positions[0]);
        printf(" | rango %d-%d @%d\n", an->startFrame, an->endFrame, an->fps);
        return true;
    }
    // ---- vtxcheck : inspecciona la vertex anim de la primera malla de la escena (tras abrir) ----
    if (cmd == "vtxcheck") {
        Mesh* m = NULL;
        if (SceneCollection) for (size_t i=0;i<SceneCollection->Childrens.size() && !m;i++)
            if (SceneCollection->Childrens[i]->getType()==ObjectType::mesh && !((Mesh*)SceneCollection->Childrens[i])->animations.empty())
                m = (Mesh*)SceneCollection->Childrens[i];
        if (!m){ printf("      [vtxcheck] sin malla con anims\n"); return false; }
        VertexAnimation* an = m->animations[0];
        printf("      [vtxcheck] anim '%s' frames:", an->name.c_str());
        for(size_t k=0;k<an->frames.size();k++) printf(" %d(i%d,x%.1f)", an->frames[k]->frame, an->frames[k]->interp, an->frames[k]->positions?an->frames[k]->positions[0]:-999);
        printf(" | rango %d-%d @%d | curvas=%d\n", an->startFrame, an->endFrame, an->fps, (int)an->curves.size());
        bool ok = (an->frames.size()==3 && an->frames[0]->frame==3 && an->frames[1]->frame==8 &&
                   an->frames[1]->interp==KfConstant && an->frames[2]->frame==15 &&
                   an->startFrame==1 && an->endFrame==40 && an->fps==24 &&
                   an->curves.size()>=1);   // la curva de transform tambien tiene que sobrevivir
        printf("      [vtxcheck] %s\n", ok?"OK (frames + curvas sobrevivieron al guardar/abrir)":"FALLO");
        return ok;
    }
    // ---- vtxundo : insertar keyframe de vertices -> Ctrl+Z lo deshace -> redo lo rehace ----
    if (cmd == "vtxundo") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        VertexAnimation* an = new VertexAnimation(m, "UndoTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        CurrentFrame=1;  m->vertex[0]=0.0f; VertexAnimInsertKeyframe();  // frame 1
        int n1 = (int)an->frames.size();
        CurrentFrame=10; m->vertex[0]=7.0f; VertexAnimInsertKeyframe();  // frame 10 (insert)
        int n2 = (int)an->frames.size();
        UndoUndo();  int nU = (int)an->frames.size();    // deberia volver a 1 frame
        UndoRedo();   int nR = (int)an->frames.size();   // deberia volver a 2 frames
        printf("      [vtxundo] tras 1er key=%d, tras insertar=%d, tras undo=%d, tras redo=%d\n", n1, n2, nU, nR);
        bool ok = (n1==1 && n2==2 && nU==1 && nR==2);
        printf("      [vtxundo] %s (Ctrl+Z deshace el keyframe de vertices)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxhandle : bezier editable (handles) + eval clampeado + serializacion v2 ----
    if (cmd == "vtxhandle") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern void VertexAnimSerialize(const VertexAnimation&, std::vector<unsigned char>&);
        extern bool VertexAnimDeserialize(VertexAnimation&, const unsigned char*, size_t);
        VertexAnimation* an = new VertexAnimation(m, "HandleTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // 2 poses: frame 0 (x0=0) y frame 10 (x0=100)
        CurrentFrame=0;  m->vertex[0]=0.0f;   VertexAnimInsertKeyframe();
        CurrentFrame=10; m->vertex[0]=100.0f; VertexAnimInsertKeyframe();
        // keyframe 0 a bezier con un ease fuerte (handle de salida casi horizontal = arranca lento)
        an->frames[0]->interp = KfBezier; an->frames[0]->handleType = HAligned;
        an->frames[0]->outDF = 4.0f; an->frames[0]->outDV = 0.0f;   // handle plano -> ease-in
        an->frames[1]->inDF = -4.0f; an->frames[1]->inDV = 0.0f;
        EvalVertexAnim(*an, m, 5.0f); float xBez = m->vertex[0]; // en el medio, con ease deberia ser != 50
        // comparar con lineal
        an->frames[0]->interp = KfLinear;
        EvalVertexAnim(*an, m, 5.0f); float xLin = m->vertex[0];
        an->frames[0]->interp = KfBezier;
        // clamp: eval fuera de rango no se pasa (frame 0 -> x=0, frame 10 -> x=100)
        EvalVertexAnim(*an,m,0.0f);  float xA=m->vertex[0];
        EvalVertexAnim(*an,m,10.0f); float xB=m->vertex[0];
        printf("      [vtxhandle] f5 bezier=%.1f vs lineal=%.1f (bezier != lineal por el ease) | extremos=%.0f/%.0f\n", xBez, xLin, xA, xB);
        // serializar v2 y verificar que los handles sobreviven
        std::vector<unsigned char> blob; VertexAnimSerialize(*an, blob);
        VertexAnimation an2(m, "H2"); an2.target=m;
        bool ok = VertexAnimDeserialize(an2, blob.empty()?0:&blob[0], blob.size());
        bool hOk = ok && an2.frames.size()==2 &&
                   an2.frames[0]->interp==KfBezier && an2.frames[0]->handleType==HAligned &&
                   an2.frames[0]->outDF==4.0f;
        bool clamp = (xA>-0.1f && xA<0.1f && xB>99.9f && xB<100.1f);
        bool ease = (xBez < xLin-1.0f || xBez > xLin+1.0f);  // el ease cambio el valor medio
        bool all = hOk && clamp && ease;
        printf("      [vtxhandle] handles serializados=%d clamp=%d ease=%d -> %s\n", hOk?1:0, clamp?1:0, ease?1:0, all?"OK":"FALLO");
        return all;
    }
    // ---- vtxborders : el contorno (bordersBuf) sigue la vertex anim en Modo Objeto ----
    if (cmd == "vtxborders") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        VertexAnimation* an = new VertexAnimation(m, "BordesTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        CurrentFrame=1;  VertexAnimInsertKeyframe();                 // pose reposo
        CurrentFrame=10; m->vertex[0]=100.0f; VertexAnimInsertKeyframe(); // pose con x0=100
        // volver a reposo y refrescar el contorno -> maxX del bordersBuf = reposo (~1 para el cubo)
        EvalVertexAnim(*an,m,1.0f); m->RefreshBordersFromVertex();
        float maxRest=-1e9f; for(size_t i=0;i<m->bordersBuf.size();i+=3) if(m->bordersBuf[i]>maxRest) maxRest=m->bordersBuf[i];
        // ir al frame deformado: EvalVertexAnim bumpea skinGeomVersion -> bordersBuf queda VIEJO
        EvalVertexAnim(*an,m,10.0f);
        bool stale = (m->bordersGeomVersion != (unsigned)m->skinGeomVersion);
        // simular lo que hace RenderBorders: si difiere la version, re-armar
        if (m->bordersGeomVersion != (unsigned)m->skinGeomVersion) m->RefreshBordersFromVertex();
        float maxDef=-1e9f; for(size_t i=0;i<m->bordersBuf.size();i+=3) if(m->bordersBuf[i]>maxDef) maxDef=m->bordersBuf[i];
        printf("      [vtxbordes] maxX contorno reposo=%.1f deformado=%.1f (esperado ~1 y ~100) versionVieja=%d\n", maxRest, maxDef, stale?1:0);
        bool ok = stale && maxDef > 50.0f && maxRest < 50.0f;
        printf("      [vtxbordes] %s (el contorno sigue la vertex anim en Modo Objeto)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxdelbug : borrar la malla con vertex anim activa NO debe dejar la anim colgando ----
    if (cmd == "vtxdelbug") {
        Mesh* m = ScriptActiveMesh(); if(!m){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void Remove(bool);
        extern Mesh* ActiveAnimMesh;
        VertexAnimation* an = new VertexAnimation(m, "DelBug"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        bool before = (ActiveAnimKind==3 && ActiveAnimMesh==m);
        // asegurar que el cubo este seleccionado para que Eliminar lo agarre
        DeselectAll(); m->Select();
        Remove(false);   // borra el objeto activo (con su undo)
        bool clean = (ActiveAnimMesh==NULL && ActiveAnimKind==0);
        UndoUndo();    // deshacer: la malla vuelve -> su vertex anim tambien
        bool restored = (ActiveAnimKind==3 && ActiveAnimMesh==m);
        printf("      [vtxdelbug] antes=%d | tras borrar: mesh=%s kind=%d | tras undo: kind=%d\n",
               before?1:0, ActiveAnimMesh?"?":"NULL", clean?0:ActiveAnimKind, ActiveAnimKind);
        bool ok = before && clean && restored;
        printf("      [vtxdelbug] %s (borrar suelta la vertex anim, undo la restaura)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxnormal : la vertex anim captura/interpola/serializa las NORMALES ----
    if (cmd == "vtxnormal") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        if (!m->normals){ printf("      [vtxnormal] la malla no tiene normales (skip)\n"); return true; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern void VertexAnimSerialize(const VertexAnimation&, std::vector<unsigned char>&);
        extern bool VertexAnimDeserialize(VertexAnimation&, const unsigned char*, size_t);
        VertexAnimation* an = new VertexAnimation(m, "NrmTest"); an->target=m;
        an->UseNormals = true;   // como hace NewVertexAnimation cuando la malla tiene normales
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // frame 1: normal[0] = 100 ; frame 10: normal[0] = -100
        CurrentFrame=1;  m->normals[0]=100;  VertexAnimInsertKeyframe();
        CurrentFrame=10; m->normals[0]=-100; VertexAnimInsertKeyframe();
        bool cap = (an->frames.size()==2 && an->frames[0]->normals && an->frames[1]->normals &&
                    an->frames[0]->normals[0]==100 && an->frames[1]->normals[0]==-100);
        // eval en el medio (frame 5.5): la normal debe interpolar (~0 entre 100 y -100)
        EvalVertexAnim(*an, m, 5.5f); int nMid = (int)m->normals[0];
        // serializar (v2) y verificar que las normales sobreviven
        std::vector<unsigned char> blob; VertexAnimSerialize(*an, blob);
        VertexAnimation an2(m,"N2"); an2.target=m;
        bool ok = VertexAnimDeserialize(an2, blob.empty()?0:&blob[0], blob.size());
        bool beOk = ok && an2.UseNormals && an2.frames.size()==2 && an2.frames[0]->normals &&
                     an2.frames[0]->normals[0]==100 && an2.frames[1]->normals[0]==-100;
        printf("      [vtxnormal] captura=%d interpMedio=%d (esperado ~0) serializa=%d\n", cap?1:0, nMid, beOk?1:0);
        bool all = cap && (nMid>-30 && nMid<30) && beOk;
        printf("      [vtxnormal] %s (las normales van en la vertex anim)\n", all?"OK":"FALLO");
        return all;
    }
    // ---- vtxtopostart/vtxtopocheck : editar la TOPOLOGIA no debe romper la vertex anim ----
    if (cmd == "vtxtopostart") {
        Mesh* m = ScriptActiveMesh(); if(!m){ err="sin malla"; return false; }
        DeselectAll(); m->Select();
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        VertexAnimation* an = new VertexAnimation(m, "TopoTest"); an->target=m; an->UseNormals=(m->normals!=NULL);
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        CurrentFrame=1;  VertexAnimInsertKeyframe();                 // reposo
        // frame 10: TODO x2 (el cubo se agranda al doble). Si el corte INTERPOLA, sus verts
        // tambien escalan x2; si quedan estaticos, no -> se nota en la suma de posiciones.
        CurrentFrame=10;
        for (int i=0;i<m->vertexSize*3;i++) m->vertex[i] *= 2.0f;
        VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        CurrentFrame=5; EvalVertexAnim(*an, m, 5.0f);   // cortar en una pose DEFORMADA (1.5x, entre keyframes)
        g_vtopoOldVc = m->vertexSize;
        printf("      [vtxtopostart] anim vcount=%d (oldVc=%d)\n", an->vcount, g_vtopoOldVc);
        return true;
    }
    if (cmd == "vtxtopocheck") {
        Mesh* m=NULL; if(SceneCollection) for(size_t i=0;i<SceneCollection->Childrens.size()&&!m;i++)
            if(SceneCollection->Childrens[i]->getType()==ObjectType::mesh && !((Mesh*)SceneCollection->Childrens[i])->animations.empty())
                m=(Mesh*)SceneCollection->Childrens[i];
        if(!m){ err="sin malla con anims"; return false; }
        VertexAnimation* an = m->animations[0];
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        int newVc = m->vertexSize;
        bool sync = (an->vcount == newVc);            // los frames se remapearon al conteo nuevo
        bool changed = (newVc != g_vtopoOldVc);        // el corte cambio el conteo de verts
        // suma de |posiciones| en reposo (f1) y al doble (f10). Si TODOS los verts (incluidos
        // los del corte) escalan x2, la razon = 2.0; si los del corte quedan estaticos, < 2.0.
        EvalVertexAnim(*an, m, 1.0f);  float s1=0;  for(int i=0;i<m->vertexSize*3;i++) s1+=fabsf(m->vertex[i]);
        EvalVertexAnim(*an, m, 10.0f); float s10=0; for(int i=0;i<m->vertexSize*3;i++) s10+=fabsf(m->vertex[i]);
        float ratio = (s1>0.01f) ? s10/s1 : 0.0f;
        bool interpolates = (ratio > 1.95f);              // ~2.0 = el corte SIGUE la animacion
        printf("      [vtxtopocheck] oldVc=%d newVc=%d sync=%d changed=%d ratio_f10/f1=%.3f (esperado ~2.0)\n",
               g_vtopoOldVc, newVc, sync?1:0, changed?1:0, ratio);
        bool ok = sync && changed && interpolates;
        printf("      [vtxtopocheck] %s (el corte INTERPOLA y sigue la animacion)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxtear : reproduce el DESGARRO (loop cut en pose deformada). Setup + check ----
    if (cmd == "vtxtearstart") {
        Mesh* m = ScriptActiveMesh(); if(!m){ err="sin malla"; return false; }
        DeselectAll(); m->Select();
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        VertexAnimation* an = new VertexAnimation(m, "TearTest"); an->target=m; an->UseNormals=(m->normals!=NULL);
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        CurrentFrame=1;  VertexAnimInsertKeyframe();   // reposo (cubo compacto, |coord|<=1)
        // frame 22: ESTRELLA NO UNIFORME (cada vert escalado distinto) -> como deforma el usuario
        CurrentFrame=22;
        for (int v=0;v<m->vertexSize;v++){ float sc=2.0f+(float)(v%5)*2.0f; for(int q=0;q<3;q++) m->vertex[v*3+q]*=sc; }
        VertexAnimInsertKeyframe();
        // dejar la malla en la pose DEFORMADA (frame 22) para cortar ahi (como el usuario)
        EvalVertexAnim(*an, m, 22.0f);
        g_vtopoOldVc = m->vertexSize;
        printf("      [vtxtearstart] anim vcount=%d, cortando en pose deformada (x5)\n", an->vcount);
        return true;
    }
    if (cmd == "vtxtearcheck") {
        Mesh* m=NULL; if(SceneCollection) for(size_t i=0;i<SceneCollection->Childrens.size()&&!m;i++)
            if(SceneCollection->Childrens[i]->getType()==ObjectType::mesh && !((Mesh*)SceneCollection->Childrens[i])->animations.empty())
                m=(Mesh*)SceneCollection->Childrens[i];
        if(!m){ err="sin malla con anims"; return false; }
        VertexAnimation* an = m->animations[0];
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        // en REPOSO (frame 1) TODOS los verts -incluidos los del corte- deben estar dentro del
        // cubo (|coord|<=~1). Si un vert de corte quedo ESTATICO en la pose deformada (x5), su
        // |coord| sera ~5 en reposo = SPIKE = desgarro.
        EvalVertexAnim(*an, m, 1.0f);
        float maxAbs=0; int nSpikes=0;
        for(int i=0;i<m->vertexSize*3;i++){ float a=fabsf(m->vertex[i]); if(a>maxAbs)maxAbs=a; if(a>2.0f)nSpikes++; }
        printf("      [vtxtearcheck] en reposo(f1): maxAbs=%.2f spikes(>2)=%d de %d verts (esperado maxAbs~1, 0 spikes)\n",
               maxAbs, nSpikes, m->vertexSize);
        bool ok = (maxAbs < 1.5f && nSpikes == 0);
        printf("      [vtxtearcheck] %s (sin desgarro: los cortes vuelven a reposo)\n", ok?"OK":"FALLO/DESGARRO");
        return ok;
    }
    // ---- vtxeditmatch : tras el corte, el EditMesh (overlay verde) debe coincidir con mesh->vertex ----
    if (cmd == "vtxeditmatch") {
        Mesh* m = ScriptActiveMesh(); if(!m || !m->edit){ err="sin edit mesh"; return false; }
        // simular el render loop: kind-3 re-evalua la anim al frame actual, DESPUES el overlay
        // se auto-sincroniza. (reproduce lo que hace la GUI tras el corte)
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        VertexAnimation* an = m->animations.empty()?0:m->animations[0];
        if (an) EvalVertexAnim(*an, m, (float)CurrentFrame);
        if (m->edit->syncedGeomVersion != (unsigned)m->skinGeomVersion) m->edit->SyncPos();
        EditMesh* e = m->edit;
        int mismatch=0; float maxDiff=0;
        for (size_t k=0;k<e->editVerts.size();k++){
            int gi=e->editVerts[k]; if (gi<0 || gi>=m->vertexSize){ mismatch++; continue; }
            for (int q=0;q<3;q++){ float d=fabsf(e->pos[k*3+q]-m->vertex[gi*3+q]); if(d>maxDiff)maxDiff=d; if(d>0.01f) { mismatch++; break; } }
        }
        printf("      [vtxeditmatch] editVerts=%d vertexSize=%d mismatches=%d maxDiff=%.3f\n",
               (int)e->editVerts.size(), m->vertexSize, mismatch, maxDiff);
        bool ok = (mismatch==0);
        printf("      [vtxeditmatch] %s (overlay coincide con el render)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- vtxcount : imprime vertexSize + anim.vcount de la primera malla con anims ----
    if (cmd == "vtxcount") {
        Mesh* m=NULL; if(SceneCollection) for(size_t i=0;i<SceneCollection->Childrens.size()&&!m;i++)
            if(SceneCollection->Childrens[i]->getType()==ObjectType::mesh && !((Mesh*)SceneCollection->Childrens[i])->animations.empty())
                m=(Mesh*)SceneCollection->Childrens[i];
        if(!m){ printf("      [vtxcount] sin malla con anims\n"); return true; }
        printf("      [vtxcount] vertexSize=%d anim.vcount=%d frames=%d\n",
               m->vertexSize, m->animations[0]->vcount, (int)m->animations[0]->frames.size());
        return true;
    }
    // ---- vtxrepro [angulo] : los pasos EXACTOS del reporte (rotar en edit con auto key + loop cut + play) ----
    if (cmd == "vtxrepro") {
        float ang=30; ss>>ang;
        Mesh* m = ScriptActiveMesh(); if(!m){ err="sin malla"; return false; }
        DeselectAll(); m->Select();
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern bool AutoKeyOn;
        extern bool LayoutToggleEditMode();
        extern bool EditXformStart(int, int);
        extern void EditXformNumValue(float);
        extern void EditXformConfirm();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern void VertexAnimInsertKeyframe();
        VertexAnimation* an = new VertexAnimation(m, "Anim.001"); an->target=m; an->UseNormals=(m->normals!=NULL);
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        AutoKeyOn = true;                                   // Auto Key ON
        if (InteractionMode != EditMode) LayoutToggleEditMode();  // modo edicion
        m->EnsureEdit(); if(!m->edit){ err="sin edit"; return false; }
        m->edit->SelectAll(true);                    // seleccionar todo
        (void)EditXformStart;(void)EditXformNumValue;(void)EditXformConfirm;
        float a=ang*3.14159265f/180.0f, ca=cosf(a), sa=sinf(a);
        // frame 1: rotar sobre X -> keyframe 1 rotado (como el usuario). OJO: NO RefreshRender
        // (empujaria pos[] del edit -sin rotar- de vuelta a vertex, deshaciendo la rotacion).
        CurrentFrame=1;
        for (int v=0;v<m->vertexSize;v++){ float y=m->vertex[v*3+1], z=m->vertex[v*3+2];
            m->vertex[v*3+1]=y*ca-z*sa; m->vertex[v*3+2]=y*sa+z*ca; }
        m->skinGeomVersion++; if(m->edit)m->edit->SyncPos(); VertexAnimInsertKeyframe();
        int n1=(int)an->frames.size();
        // frame 20: rotar MAS sobre X (desde la pose del frame 1) -> keyframe 20 rotado 2x
        CurrentFrame=20;
        for (int v=0;v<m->vertexSize;v++){ float y=m->vertex[v*3+1], z=m->vertex[v*3+2];
            m->vertex[v*3+1]=y*ca-z*sa; m->vertex[v*3+2]=y*sa+z*ca; }
        m->skinGeomVersion++; if(m->edit)m->edit->SyncPos(); VertexAnimInsertKeyframe();
        int n2=(int)an->frames.size();
        // MEDIR el colapso ANTES del corte (para comparar): "diagonal" del cubo en un keyframe
        // (frame 20) vs en el medio (frame 10). Si el medio es MUCHO mas chico -> morph colapsa.
        struct L { static float diag(Mesh* mm){ float mn[3]={1e9f,1e9f,1e9f},mx[3]={-1e9f,-1e9f,-1e9f};
            for(int v=0;v<mm->vertexSize;v++)for(int q=0;q<3;q++){ float a=mm->vertex[v*3+q]; if(a<mn[q])mn[q]=a; if(a>mx[q])mx[q]=a; }
            float d=0; for(int q=0;q<3;q++) d+=(mx[q]-mn[q])*(mx[q]-mn[q]); return sqrtf(d); } };
        EvalVertexAnim(*an,m,20.0f); float diagKf=L::diag(m);
        EvalVertexAnim(*an,m,10.0f); float diagMidPre=L::diag(m);
        int vcPre=m->vertexSize;
        // loop cut
        m->LoopCutEdit(0, 1, 0);
        int vc=m->vertexSize;
        EvalVertexAnim(*an,m,10.0f); float diagMidPost=L::diag(m);
        printf("      [vtxrepro ang=%.0f] kf=%d/%d vc=%d->%d | diagonal: keyframe=%.2f medioSINcorte=%.2f medioCONcorte=%.2f\n",
               ang, n1, n2, vcPre, vc, diagKf, diagMidPre, diagMidPost);
        printf("      [vtxrepro] colapso en el medio: %.0f%% del tamano del keyframe (el corte NO cambia el colapso: %.2f vs %.2f)\n",
               100.0f*diagMidPost/(diagKf>0.01f?diagKf:1), diagMidPre, diagMidPost);
        return true;
    }
    // ---- vatest: COHERENCIA vertex anim vs EDICION DE TOPOLOGIA (bug "el cubo se rompe").
    //      Anim sintetica de 2 keyframes: f1 = pose base del cubo, f10 = TODO x2. Invariante:
    //      tras CUALQUIER cambio de topologia, cada vert de los frames cumple f10 == 2*f1
    //      (siguio la anim: los verts de un corte son lerp(A,B,t) con el MISMO t en ambos
    //      keyframes) o f10 == f1 (vert nuevo ESTATICO: extrude/duplicar).
    //      Y anim.vcount == vertexSize SIEMPRE (frames paralelos a la malla, jamas colgados).
    //      OJO: la regla "estatico" es de las POSICIONES; el canal UV del duplicado/extruido
    //      SI copia el de su vert de origen en todos los frames (receta onlyUV, paso 7).
    //      Cubre: loop cut directo (LoopCutEdit), la herramienta MODAL real (click + slide +
    //      panel redo, que restauran-y-reaplican desde snapshot), borrar vertices, extrude,
    //      duplicar, el undo/redo de topologia, duplicar con anim UV, y la tecla I del UV.
    if (cmd == "vatest") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla (add cube + mode edit antes)"; return false; }
        if (InteractionMode != EditMode) { err="vatest necesita Edit Mode"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern int  VertexAnimSetKey(VertexAnimation&, int, const GLfloat*, const GLbyte*, const GLfloat*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern void LayoutLoopCutFromActive();
        extern void LoopCutClickLeft(int,int);
        extern void LoopCutKey(int);
        extern void LoopCutRedoApply(int,float);
        extern bool LoopCutActive();

        // helpers locales (C++03: struct con estaticos, sin lambdas)
        struct VA {
            // todos los frames de todas las anims: vcount en sync + cada vert ANIMADO (f10=2*f1)
            // o ESTATICO (f10=f1). Cualquier otra cosa = frame desalineado -> malla rota.
            static bool Coherent(Mesh* mm, const char* phase, int* outStatic){
                if (outStatic) *outStatic = 0;
                for (size_t a=0; a<mm->animations.size(); ++a){
                    VertexAnimation* an = mm->animations[a]; if (!an) continue;
                    if (an->vcount != mm->vertexSize){
                        printf("      [vatest] %s: DESYNC anim.vcount=%d vs vertexSize=%d\n", phase, an->vcount, mm->vertexSize);
                        return false;
                    }
                    if (an->frames.size() < 2) continue;
                    const GLfloat* f1 = an->frames[0]->positions;
                    const GLfloat* f2 = an->frames[1]->positions;
                    if (!f1 || !f2){ printf("      [vatest] %s: keyframe sin posiciones\n", phase); return false; }
                    for (int v=0; v<mm->vertexSize; ++v){
                        bool anim2x = true, stats = true;
                        for (int q=0;q<3;q++){
                            float p1=f1[v*3+q], p2=f2[v*3+q];
                            if (fabsf(p2 - 2.0f*p1) > 2e-4f) anim2x = false;
                            if (fabsf(p2 - p1)      > 2e-4f) stats  = false;
                        }
                        if (!anim2x && !stats){
                            printf("      [vatest] %s: vert %d ROTO f1=(%.3f %.3f %.3f) f10=(%.3f %.3f %.3f)\n",
                                   phase, v, f1[v*3],f1[v*3+1],f1[v*3+2], f2[v*3],f2[v*3+1],f2[v*3+2]);
                            return false;
                        }
                        if (outStatic && stats && !anim2x) (*outStatic)++;
                    }
                }
                return true;
            }
            // evaluar un frame INTERMEDIO (5.5 = mitad exacta de 1..10, lineal) no debe romper:
            // cada vert animado queda en 1.5x su pose base; los estaticos en su pose.
            static bool EvalMiddle(Mesh* mm, const char* phase){
                if (mm->animations.empty()) return true;
                VertexAnimation* an = mm->animations[mm->animations.size()-1];
                if (!an || an->frames.size()<2) return true;
                const GLfloat* f1 = an->frames[0]->positions; if (!f1) return false;
                EvalVertexAnim(*an, mm, 5.5f);
                for (int v=0; v<mm->vertexSize; ++v){
                    for (int q=0;q<3;q++){
                        float base = f1[v*3+q], got = mm->vertex[v*3+q];
                        if (fabsf(got - 1.5f*base) > 2e-4f && fabsf(got - base) > 2e-4f){
                            printf("      [vatest] %s: eval f5.5 vert %d fuera de la recta (%.4f, esperado %.4f o %.4f)\n",
                                   phase, v, got, 1.5f*base, base);
                            return false;
                        }
                    }
                }
                return true;
            }
            // el keyframe BASE (f1) debe ser EXACTAMENTE la geometria recien reconstruida:
            // si la op corrio en la pose base, frames[0] tiene que coincidir vert a vert con
            // mesh->vertex. Esto caza PERMUTACIONES/desalineados que el chequeo x2 no ve
            // (un frame mezclado sigue cumpliendo f10=2*f1 entrada por entrada, pero la
            // malla se ve ROTA porque cada cara lee la posicion animada de OTRO vert).
            static bool PoseBaseOk(Mesh* mm, const char* phase){
                if (mm->animations.empty()) return true;
                VertexAnimation* an = mm->animations[mm->animations.size()-1];
                if (!an || an->frames.empty() || !an->frames[0]->positions) return true;
                if (an->vcount != mm->vertexSize) return false;
                const GLfloat* f1 = an->frames[0]->positions;
                for (int v=0; v<mm->vertexSize; ++v){
                    float d = fabsf(f1[v*3]-mm->vertex[v*3]) + fabsf(f1[v*3+1]-mm->vertex[v*3+1]) + fabsf(f1[v*3+2]-mm->vertex[v*3+2]);
                    if (d > 3e-4f){
                        printf("      [vatest] %s: keyframe base DESALINEADO en vert %d: f1=(%.3f %.3f %.3f) malla=(%.3f %.3f %.3f)\n",
                               phase, v, f1[v*3],f1[v*3+1],f1[v*3+2], mm->vertex[v*3],mm->vertex[v*3+1],mm->vertex[v*3+2]);
                        return false;
                    }
                }
                return true;
            }
        };

        // ---- setup: anim sintetica (keyframe 1 = pose base, keyframe 10 = todo x2) ----
        DeselectAll(); m->Select();
        VertexAnimation* an = new VertexAnimation(m, "VATest"); an->target=m; an->UseNormals=(m->normals!=NULL);
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
        {
            std::vector<GLfloat> dob(m->vertex, m->vertex + m->vertexSize*3);
            for (size_t i=0;i<dob.size();++i) dob[i] *= 2.0f;
            VertexAnimSetKey(*an, 10, &dob[0], m->normals, NULL, KfLinear);
        }
        int vc0 = m->vertexSize;
        std::vector<GLfloat> basePos(m->vertex, m->vertex + m->vertexSize*3); // pose base pre-corte

        // ---- 1) LOOP CUT directo (la misma funcion de la herramienta), factor deslizado ----
        EvalVertexAnim(*an, m, 1.0f);                       // cortar en la pose BASE
        if (!m->LoopCutEdit(0, 1, 0.3f)) { err="loop cut directo fallo"; return false; }
        int vc1 = m->vertexSize;
        if (vc1 <= vc0) { err="el loop cut no agrego verts"; return false; }
        if (!VA::Coherent(m,"loopcut",NULL)) { err="frames rotos tras loop cut"; return false; }
        if (!VA::PoseBaseOk(m,"loopcut")) { err="keyframe base desalineado tras loop cut"; return false; }
        // lerp EXACTO: cada vert NUEVO del keyframe base esta a s=(1+0.3)/2=0.65 de una arista
        // (A,B) del cubo original (misma receta (A,B,t) que uso el corte, aplicada en f1)
        {
            const GLfloat* f1 = an->frames[0]->positions;
            int nNew=0, nNoPair=0;
            for (int v=0; v<vc1; ++v){
                bool old=false;
                for (int o=0;o<vc0 && !old;o++)
                    old = (fabsf(f1[v*3]-basePos[o*3])<1e-5f && fabsf(f1[v*3+1]-basePos[o*3+1])<1e-5f && fabsf(f1[v*3+2]-basePos[o*3+2])<1e-5f);
                if (old) continue;
                nNew++;
                bool hasPair=false; const float s=0.65f;
                for (int A=0;A<vc0 && !hasPair;A++) for (int B=0;B<vc0 && !hasPair;B++){
                    if (A==B) continue;
                    float lx=basePos[A*3]*(1-s)+basePos[B*3]*s, ly=basePos[A*3+1]*(1-s)+basePos[B*3+1]*s, lz=basePos[A*3+2]*(1-s)+basePos[B*3+2]*s;
                    hasPair = (fabsf(lx-f1[v*3])<1e-4f && fabsf(ly-f1[v*3+1])<1e-4f && fabsf(lz-f1[v*3+2])<1e-4f);
                }
                if (!hasPair) nNoPair++;
            }
            printf("      [vatest] loop cut directo: %d -> %d verts; %d nuevos, todos lerp(A,B,0.65) en f1 (%d sin par)\n",
                   vc0, vc1, nNew, nNoPair);
            if (nNew<=0 || nNoPair>0) { err="verts del corte fuera del lerp exacto"; return false; }
        }
        if (!VA::EvalMiddle(m,"loopcut")) { err="eval intermedio roto tras loop cut"; return false; }

        // ---- 2) el REPRO REAL del bug: la herramienta MODAL (click aplica + SLIDE re-corta
        //         desde snapshot + panel redo re-corta). Aca era donde el cubo se rompia:
        //         el snapshot restauraba la geometria PRE-corte pero NO los frames (ya
        //         remapeados al conteo nuevo) -> el proximo remap los leia desalineados. ----
        EvalVertexAnim(*an, m, 1.0f);                      // el modal arranca en pose BASE
        EditSelectMode = SelEdge;
        m->EnsureEdit(); if(!m->edit || m->edit->NumEdges()<1){ err="sin edit mesh"; return false; }
        m->edit->activeIdx = 0;
        LayoutLoopCutFromActive();                        // arma el modal sobre el borde activo
        if (!LoopCutActive()){ err="el modal de loop cut no arranco"; return false; }
        LoopCutClickLeft(400,300);                   // aplica el corte + entra al SLIDE
        LoopCutKey(1); LoopCutKey(1); LoopCutKey(0); // slide: LCRestore + re-corte (x3)
        LoopCutRedoApply(2, -0.4f);                  // panel redo: re-corta con 2 cortes
        int vc2 = m->vertexSize;
        if (!VA::Coherent(m,"slide",NULL)) { err="frames ROTOS tras slide/redo (el bug del cubo)"; return false; }
        if (!VA::PoseBaseOk(m,"slide")) { err="keyframe base DESALINEADO tras slide/redo (el bug del cubo)"; return false; }
        if (!VA::EvalMiddle(m,"slide")) { err="eval intermedio roto tras slide"; return false; }
        LoopCutClickLeft(400,300);                          // confirma (cierra modal + abre panel redo)
        printf("      [vatest] loop cut modal (click + slide x3 + redo 2 cortes + confirmar): %d verts, frames OK\n", vc2);

        // ---- 3) BORRAR un vertice: se elimina de TODOS los frames (remapeo de indices) ----
        EvalVertexAnim(*an, m, 1.0f);   // borrar en pose base
        EditSelectMode = SelVertex;
        m->EnsureEdit(); if(!m->edit){ err="sin edit"; return false; }
        m->edit->SelectAll(false);
        if (m->edit->vertSel.empty() || m->edit->editVerts.empty()){ err="sin verts para borrar"; return false; }
        m->edit->vertSel[0] = 1;
        int gDel = m->edit->editVerts[0];
        float ofPos[3] = { m->vertex[gDel*3], m->vertex[gDel*3+1], m->vertex[gDel*3+2] }; // posicion (pose base) del vert a borrar
        m->DeleteSelectionEdit(SelVertex);
        int vc3 = m->vertexSize;
        if (!VA::Coherent(m,"delete",NULL)) { err="frames rotos tras borrar"; return false; }
        if (!VA::PoseBaseOk(m,"delete")) { err="keyframe base desalineado tras borrar"; return false; }
        // el vert borrado no debe seguir en NINGUN frame: su posicion base no aparece en f1
        // (y su posicion x2 no aparece en f10)
        {
            const GLfloat* f1 = an->frames[0]->positions;
            const GLfloat* f2 = an->frames[1]->positions;
            int found1=0, found2=0;
            for (int v=0; v<m->vertexSize; ++v){
                if (fabsf(f1[v*3]-ofPos[0])<1e-5f && fabsf(f1[v*3+1]-ofPos[1])<1e-5f && fabsf(f1[v*3+2]-ofPos[2])<1e-5f) found1++;
                if (fabsf(f2[v*3]-2*ofPos[0])<1e-5f && fabsf(f2[v*3+1]-2*ofPos[1])<1e-5f && fabsf(f2[v*3+2]-2*ofPos[2])<1e-5f) found2++;
            }
            if (found1 || found2) { err="el vert borrado sigue apareciendo en los frames"; return false; }
        }
        if (!VA::EvalMiddle(m,"delete")) { err="eval intermedio roto tras borrar"; return false; }
        printf("      [vatest] borrar vertice: %d -> %d verts, eliminado de todos los frames OK\n", vc2, vc3);

        // ---- 4) EXTRUDE una cara: los verts nuevos quedan ESTATICOS ----
        EvalVertexAnim(*an, m, 1.0f);   // extruir en pose base: los estaticos capturan ESTA pose
        EditSelectMode = SelFace;
        m->EnsureEdit(); if(!m->edit || m->edit->faceSel.empty()){ err="sin caras para extruir"; return false; }
        m->edit->SelectAll(false);
        m->edit->faceSel[0] = 1;
        Vector3 dirCap; bool constrainCap=false;
        if (!m->ExtrudeEdit(dirCap, constrainCap)) { err="extrude fallo"; return false; }
        int vc4 = m->vertexSize, nEst4 = 0;
        if (vc4 <= vc3) { err="extrude no agrego verts"; return false; }
        if (!VA::Coherent(m,"extrude",&nEst4)) { err="frames rotos tras extrude"; return false; }
        if (!VA::PoseBaseOk(m,"extrude")) { err="keyframe base desalineado tras extrude"; return false; }
        if (!VA::EvalMiddle(m,"extrude")) { err="eval intermedio roto tras extrude"; return false; }
        if (nEst4 < 1) { err="extrude: se esperaban verts nuevos ESTATICOS en los frames"; return false; }
        printf("      [vatest] extrude cara: %d -> %d verts (%d estaticos, el resto sigue la anim) OK\n", vc3, vc4, nEst4);

        // ---- 5) DUPLICAR una cara: idem extrude (los duplicados quedan estaticos) ----
        EvalVertexAnim(*an, m, 1.0f);
        m->EnsureEdit(); if(!m->edit || m->edit->faceSel.empty()){ err="sin caras para duplicar"; return false; }
        m->edit->SelectAll(false);
        m->edit->faceSel[0] = 1;
        if (!m->DuplicateSelectionEdit()) { err="duplicar fallo"; return false; }
        int vc5 = m->vertexSize, nEst5 = 0;
        if (vc5 <= vc4) { err="duplicar no agrego verts"; return false; }
        if (!VA::Coherent(m,"duplicate",&nEst5)) { err="frames rotos tras duplicar"; return false; }
        if (!VA::PoseBaseOk(m,"duplicate")) { err="keyframe base desalineado tras duplicar"; return false; }
        if (!VA::EvalMiddle(m,"duplicate")) { err="eval intermedio roto tras duplicar"; return false; }
        if (nEst5 <= nEst4) { err="duplicar: se esperaban MAS estaticos que tras extrude"; return false; }
        printf("      [vatest] duplicar cara: %d -> %d verts (%d estaticos) OK\n", vc4, vc5, nEst5);

        // ---- 6) UNDO/REDO de topologia: los frames viajan CON la geometria ----
        // stack (limit->background): pre-duplicar(vc4) / pre-extrude(vc3) / pre-deleteValue(vc2) /
        // pre-modal(vc1). Deshacer 4 veces recorre vc4,vc3,vc2,vc1; rehacer 4 vuelve a
        // vc2,vc3,vc4,vc5. En CADA paso los frames deben quedar coherentes y alineados.
        EvalVertexAnim(*an, m, 1.0f);   // dejar lo VIVO en pose base (el 1er undo lo captura para el redo final)
        {
            int espUndo[4] = { vc4, vc3, vc2, vc1 };
            for (int u=0; u<4; ++u){
                UndoUndo();
                char phase[24]; sprintf(phase, "undo%d", u+1);
                if (m->vertexSize != espUndo[u]){
                    printf("      [vatest] %s: vc=%d esperado %d\n", phase, m->vertexSize, espUndo[u]);
                    err="undo no volvio al conteo esperado"; return false;
                }
                if (!VA::Coherent(m,phase,NULL) || !VA::PoseBaseOk(m,phase)) { err="frames rotos tras undo de topologia"; return false; }
            }
            int espRedo[4] = { vc2, vc3, vc4, vc5 };
            for (int u=0; u<4; ++u){
                UndoRedo();
                char phase[24]; sprintf(phase, "redo%d", u+1);
                if (m->vertexSize != espRedo[u]){
                    printf("      [vatest] %s: vc=%d esperado %d\n", phase, m->vertexSize, espRedo[u]);
                    err="redo no volvio al conteo esperado"; return false;
                }
                if (!VA::Coherent(m,phase,NULL) || !VA::PoseBaseOk(m,phase)) { err="frames rotos tras redo de topologia"; return false; }
            }
            printf("      [vatest] undo x4 (%d,%d,%d,%d) + redo x4 (%d,%d,%d,%d): frames coherentes en cada paso\n",
                   vc4,vc3,vc2,vc1, vc2,vc3,vc4,vc5);
        }

        // ---- 7) DUPLICAR conserva la ANIMACION UV: el vert duplicado
        //         copia el canal uv de su vert de ORIGEN (mismo split de costura) en TODOS
        //         los frames (receta onlyUV, ver DuplicateSelectionEdit + RemapVertexAnims);
        //         sus POSICIONES siguen ESTATICAS (regla previa intacta). ----
        EvalVertexAnim(*an, m, 1.0f);                              // duplicar en la pose base
        if (!m->uv) { err="dup-uv: la malla no tiene uv"; return false; }
        VertexAnimSetKey(*an, 1, NULL, NULL, m->uv, KfLinear);     // f1: el mapeo VIVO (conserva la capa posiciones)
        {
            std::vector<GLfloat> uv10(m->uv, m->uv + m->vertexSize*2);
            for (size_t i=0;i<uv10.size();++i) uv10[i] += 0.25f;   // f10: todo corrido +0.25
            VertexAnimSetKey(*an, 10, NULL, NULL, &uv10[0], KfLinear);
        }
        int vc6 = m->vertexSize;
        m->EnsureEdit(); if(!m->edit || m->edit->faceSel.empty()){ err="dup-uv: sin caras para duplicar"; return false; }
        m->edit->SelectAll(false);
        // OJO: no re-duplicar la cara 0: su copia del paso 5 quedo a +eps y los verts de una
        // segunda copia caerian BYTE-IGUALES -> el re-merge los fusiona y no crece nada.
        // Se duplica la ULTIMA cara (la copia del paso 5): su copia cae a +2*eps, distinta.
        m->edit->faceSel[m->edit->faceSel.size()-1] = 1;
        if (!m->DuplicateSelectionEdit()) { err="dup-uv: duplicar fallo"; return false; }
        int vc7 = m->vertexSize;
        if (vc7 <= vc6) { err="dup-uv: duplicar no agrego verts"; return false; }
        if (!VA::Coherent(m,"dup-uv",NULL)) { err="dup-uv: frames de posiciones rotos"; return false; }
        if (!VA::PoseBaseOk(m,"dup-uv")) { err="dup-uv: keyframe base desalineado (posiciones no estaticas?)"; return false; }
        {
            const GLfloat* u1 = an->frames[0]->uvs;
            const GLfloat* u2 = an->frames[1]->uvs;
            if (!u1 || !u2) { err="dup-uv: la capa uv se perdio en el remapeo"; return false; }
            // ASSERT POR VALOR para TODOS los verts (viejos y duplicados): f1 se capturo del
            // mapeo vivo y el duplicado COPIA el canal uv de su origen -> en f1 cada vert vale
            // su uv VIVO actual, y en f10 eso mismo +0.25. Con la regla vieja (duplicado
            // estatico tambien en uv) el +0.25 falla en los verts nuevos.
            int badF1=0, badF10=0;
            for (int v=0; v<vc7; ++v){
                if (fabsf(u1[v*2]-m->uv[v*2])>1e-6f || fabsf(u1[v*2+1]-m->uv[v*2+1])>1e-6f) badF1++;
                if (fabsf(u2[v*2]-(u1[v*2]+0.25f))>1e-6f || fabsf(u2[v*2+1]-(u1[v*2+1]+0.25f))>1e-6f) badF10++;
            }
            printf("      [vatest] duplicar con anim UV: %d -> %d verts; f1==uv vivo (%d mal), f10==f1+0.25 (%d mal)\n",
                   vc6, vc7, badF1, badF10);
            if (badF1 || badF10) { err="dup-uv: el canal uv del duplicado no copio el del origen"; return false; }
        }

        // ---- 8) TECLA I en el UV editor (el camino real del teclado por hover): con la
        //         vertex anim activa, la I al viewport activo (= el hover de controls.cpp)
        //         inserta el keyframe de la capa UV en CurrentFrame (event_key_down ->
        //         VertexAnimInsertKeyframeUV, el mismo del menu Animation de la barra). ----
        {
            // el panel REDO del loop cut (paso 2) puede seguir abierto: un popup modal tiene
            // prioridad sobre el teclado del viewport (event_key_down retorna) -> cerrarlo.
            if (PopUpActive) PopUpActive->Close();
            UVEditor* uve = new UVEditor();
            uve->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
            uve->x = 0; uve->y = 0; uve->Resize(900, 600);
            ViewportBase* vpPrev = viewPortActive;
            viewPortActive = uve;                    // = el mouse hovereando el UV editor
            int framePrev  = CurrentFrame;
            CurrentFrame = 5;
            size_t nKeysPrev = an->frames.size();
            for (int i = 0; i < m->vertexSize*2; ++i) m->uv[i] += 0.125f; // mapeo distinto al de f1/f10
            bool took = LayoutKeyViewport(W3dK_I, false);
            VertexFrame* kf5 = NULL;
            for (size_t k = 0; k < an->frames.size(); ++k)
                if (an->frames[k]->frame == 5) kf5 = an->frames[k];
            bool inserted = (kf5 != NULL) && (an->frames.size() == nKeysPrev + 1);
            bool onlyUVKey = inserted && kf5->uvs != NULL && kf5->positions == NULL; // keyframe SOLO de la capa uv
            bool values = onlyUVKey;
            if (values) for (int i = 0; i < m->vertexSize*2 && values; ++i)
                if (kf5->uvs[i] != m->uv[i]) values = false;
            printf("      [vatest] tecla I (UV editor por hover): despachada=%s keyframe f5=%s solo-uv=%s valores exactos=%s\n",
                   took?"OK":"MAL", inserted?"OK":"MAL", onlyUVKey?"OK":"MAL", values?"OK":"MAL");
            CurrentFrame = framePrev;
            viewPortActive = vpPrev;
            delete uve;
            if (!took || !inserted || !onlyUVKey || !values) { err="key I no inserto el keyframe UV"; return false; }
        }

        printf("      [vatest] OK (loop cut directo+modal, borrar, extrude, duplicar, undo/redo, dup conserva anim UV, tecla I)\n");
        return true;
    }
    if (cmd == "keychan") {
        int prop=0, comp=0; ss >> prop >> comp;
        Object* o = ActiveObj ? ActiveObj : (SceneCollection && !SceneCollection->Childrens.empty() ? SceneCollection->Childrens[0] : NULL);
        if (!o) { err="sin objeto"; return false; }
        extern void AnimChannelToggle(Object*, int, int, int);
        extern int  AnimChannelState(Object*, int, int, int);
        AnimChannelToggle(o, prop, comp, CurrentFrame);
        printf("      [keychan] prop=%d comp=%d frame=%d -> estado=%d\n", prop, comp, CurrentFrame, AnimChannelState(o,prop,comp,CurrentFrame));
        return true;
    }

    handled = false;
    return false;
}
