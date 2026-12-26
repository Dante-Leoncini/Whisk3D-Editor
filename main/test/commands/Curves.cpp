#include "Helpers.h"
#include "ViewPorts/NumInput.h"
#include "ViewPorts/PopUp/ShortcutsPopup.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "app/W3dShortcuts.h"
#include "test/W3dScript.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "ViewPorts/PopUp/TimelineRedoPanel.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "edit/BoxSelect.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/PopUp/TimePopup.h"
#include "ViewPorts/TransformUI.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/Gizmo.h"
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "base/W3dNoNearFar.h"

bool ScriptCurvesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // Delete the middle of an existing morph through the timeline. Compare every
    // surviving marker in screen coordinates and sample playback across the gap.
    if (cmd == "morphdeletecheck") {
        int clip, left, right;
        float tolerance;
        Mesh* mesh = ScriptActiveMesh();
        if (!(ss >> clip >> left >> right >> tolerance) || !mesh || clip<0 ||
            clip>=(int)mesh->animations.size() || right<=left) {
            err="morphdeletecheck: expected clip, left frame, right frame and tolerance"; return false;
        }
        extern void AnimSelVertex(Mesh*,int);
        extern void _DopePickKeyFwd(const std::string&,int,int,int);
        AnimSelVertex(mesh,clip);
        VertexAnimation* anim=mesh->animations[clip];
        Timeline tl;
        tl.Resize(900,300);
        tl.mode=Timeline::TL_MODE_CURVES;
        tl.BuildDopeRows();
        tl.DopeSelectNone();
        const Timeline::DopeRow* row=NULL;
        for (size_t i=0;i<tl.dopeRows.size();++i)
            if (tl.dopeRows[i].propId>=0 && tl.dopeRows[i].ownerKey.compare(0,7,"objvtx:")==0)
                row=&tl.dopeRows[i];
        if (!row) { err="missing position track"; return false; }
        std::vector<VertexFrame*> keys;
        std::map<int,float> x,y;
        const VertexFrame *a=NULL,*b=NULL;
        for (size_t i=0;i<anim->frames.size();++i)
            if (anim->frames[i]->positions) keys.push_back(anim->frames[i]);
        std::vector<float> heights;
        VertexAnimGraphValues(keys,0,heights);
        for (size_t i=0;i<keys.size();++i) {
            const int frame=keys[i]->frame;
            if (frame==left) a=keys[i];
            if (frame==right) b=keys[i];
            if (frame>left && frame<right) _DopePickKeyFwd(row->ownerKey,row->propId,row->compId,frame);
            else { x[frame]=tl.FrameToX(frame); y[frame]=tl.ValueToY(heights[i]); }
        }
        if (!a || !b || x.size()==keys.size()) { err="missing endpoints or interior keys"; return false; }
        std::vector<unsigned char> before, after, restored;
        VertexAnimSerialize(*anim,before);
        const int components=mesh->vertexSize*3;
        float amplitude=0;
        for (int j=0;j<components;++j) amplitude=(std::max)(amplitude,fabsf(a->positions[j]-b->positions[j]));
        std::vector<float> poses;
        for (int i=0;i<=96;++i) {
            EvalVertexAnim(*anim,mesh,left+(right-left)*(i/96.0f));
            poses.insert(poses.end(),mesh->vertex,mesh->vertex+components);
        }
        tl.DopeDeleteSelection();
        keys.clear();
        for (size_t i=0;i<anim->frames.size();++i)
            if (anim->frames[i]->positions) keys.push_back(anim->frames[i]);
        VertexAnimGraphValues(keys,0,heights);
        if (keys.size()!=x.size()) { err="unexpected remaining key count"; return false; }
        for (size_t i=0;i<keys.size();++i) {
            const int f=keys[i]->frame;
            if (!x.count(f) || tl.FrameToX(f)!=x[f] || tl.ValueToY(heights[i])!=y[f]) {
                err="surviving marker moved"; return false;
            }
        }
        float maxError=0;
        for (int i=0;i<=96;++i) {
            EvalVertexAnim(*anim,mesh,left+(right-left)*(i/96.0f));
            for (int j=0;j<components;++j)
                maxError=(std::max)(maxError,fabsf(poses[(size_t)i*components+j]-mesh->vertex[j]));
        }
        VertexAnimSerialize(*anim,after);
        UndoUndo(); VertexAnimSerialize(*anim,restored);
        if (restored!=before) { err="undo did not restore morph"; return false; }
        UndoRedo(); VertexAnimSerialize(*anim,restored);
        if (restored!=after) { err="redo did not restore fitted morph"; return false; }
        printf("      [morphdeletecheck] %zu surviving markers unchanged; max pose error %.5f%% of maximum component travel; undo/redo OK\n",
               keys.size(),amplitude ? 100.0f*maxError/amplitude : 0);
        if (maxError>amplitude*tolerance) { err="morph approximation exceeded tolerance"; return false; }
        EvalVertexAnim(*anim,mesh,(float)CurrentFrame);
        return true;
    }
    // ---- curvtest : CURVAS SEPARADAS de la vertex anim (Vertices vs UV) + ease SIN
    //      overshoot con evaluador COMPARTIDO reproduccion/dibujo. Verifica:
    //      (i)   un frame solo-UV y otro solo-posiciones viven cada uno en SU curva
    //            (el modelo distingue capas) y la distincion sobrevive al round-trip
    //            del blob (.w3d v4);
    //      (ii)  la eval de vertex anim entre dos keys con handles EXTREMOS jamas sale
    //            del rango [key_a, key_b] ni retrocede (monotonia);
    //      (iii) el DIBUJO usa el mismo evaluador: la curva que arma el editor (handles
    //            de VertexAnimHandlesSegment en una AnimProperty HFree, como hace
    //            VertexChannelTemp) da EXACTAMENTE lo mismo que EvalCurveVertexAnim;
    //      (iv)  una curva de OBJETO (AnimProperty comun) con overshoot SIGUE
    //            sobrepasando: la restriccion es exclusiva de vertex/UV anim.
    if (cmd == "curvtest") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void VertexAnimInsertKeyframe();
        extern void VertexAnimInsertKeyframeUV();
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        const int V = m->vertexSize;
        if (!m->uv){ m->uv = new GLfloat[V*2]; for(int i=0;i<V*2;i++) m->uv[i]=0.0f; }
        VertexAnimation* an = new VertexAnimation(m, "CurvTest"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // (i) capas separadas: POSICIONES en 1 y 10 (x0: 0 -> 100), UV en 5 y 20 (0 -> 1)
        CurrentFrame=1;  m->vertex[0]=0.0f;   VertexAnimInsertKeyframe();
        CurrentFrame=10; m->vertex[0]=100.0f; VertexAnimInsertKeyframe();
        CurrentFrame=5;  for(int i=0;i<V*2;i++) m->uv[i]=0.0f; VertexAnimInsertKeyframeUV();
        CurrentFrame=20; for(int i=0;i<V*2;i++) m->uv[i]=1.0f; VertexAnimInsertKeyframeUV();
        // frames esperados: 1(pos) 5(uv) 10(pos) 20(uv) — cada uno SOLO con su capa
        struct CT { static VertexFrame* F(VertexAnimation* a, int fr){
            for (size_t k=0;k<a->frames.size();k++) if (a->frames[k]->frame==fr) return a->frames[k];
            return NULL; } };
        VertexFrame *f1=CT::F(an,1), *f5=CT::F(an,5), *f10=CT::F(an,10), *f20=CT::F(an,20);
        bool layers = an->frames.size()==4 &&
                     f1 && f1->positions && !f1->uvs  &&  f5 && !f5->positions && f5->uvs &&
                     f10 && f10->positions && !f10->uvs && f20 && !f20->positions && f20->uvs;
        printf("      [curvtest] capas: frames=%d f1(pos=%d,uv=%d) f5(pos=%d,uv=%d) f10(pos=%d,uv=%d) f20(pos=%d,uv=%d) %s\n",
               (int)an->frames.size(),
               f1&&f1->positions?1:0, f1&&f1->uvs?1:0, f5&&f5->positions?1:0, f5&&f5->uvs?1:0,
               f10&&f10->positions?1:0, f10&&f10->uvs?1:0, f20&&f20->positions?1:0, f20&&f20->uvs?1:0,
               layers?"OK":"FALLO");
        if (!layers){ err="las capas no quedaron separadas"; return false; }
        // eval en 7: la capa POS interpola entre SUS keys (1..10, el 5 solo-UV NO corta el
        // tramo) y la UV entre los suyos (5..20)
        EvalVertexAnim(*an, m, 7.0f);
        float ePos = 100.0f*(7.0f-1.0f)/(10.0f-1.0f), eUV = (7.0f-5.0f)/(20.0f-5.0f);
        bool evalOk = fabsf(m->vertex[0]-ePos)<1e-3f && fabsf(m->uv[0]-eUV)<1e-4f;
        printf("      [curvtest] eval f7: x0=%.3f (esp %.3f) uv0=%.4f (esp %.4f) %s\n",
               m->vertex[0], ePos, m->uv[0], eUV, evalOk?"OK":"FALLO");
        // round-trip del blob (v4): la distincion por-frame sobrevive
        std::vector<unsigned char> blob; VertexAnimSerialize(*an, blob);
        VertexAnimation an2(m, "CT2"); an2.target=m;
        bool des = VertexAnimDeserialize(an2, blob.empty()?0:&blob[0], blob.size());
        VertexFrame *g1=des?CT::F(&an2,1):NULL, *g5=des?CT::F(&an2,5):NULL,
                    *g10=des?CT::F(&an2,10):NULL, *g20=des?CT::F(&an2,20):NULL;
        bool rt = des && an2.frames.size()==4 &&
                  g1 && g1->positions && !g1->uvs  && g5 && !g5->positions && g5->uvs &&
                  g10 && g10->positions && !g10->uvs && g20 && !g20->positions && g20->uvs &&
                  fabsf(g10->positions[0]-100.0f)<1e-5f && fabsf(g20->uvs[0]-1.0f)<1e-6f;
        printf("      [curvtest] round-trip v4: blob=%d des=%d capas-preservadas=%d %s\n",
               (int)blob.size(), des?1:0, rt?1:0, rt?"OK":"FALLO");
        if (!rt){ err="el blob v4 no preservo las capas"; return false; }
        // (ii) SIN OVERSHOOT: bezier con handles EXTREMOS (bien fuera de rango a proposito)
        f1->interp = KfBezier; f1->handleType = HFree;  f1->outDF = 100.0f; f1->outDV = 50.0f;
        f10->handleType = HFree; f10->inDF = -100.0f; f10->inDV = 44.0f;
        int outside=0, retro=0; float prev=-1e9f, eps=1e-3f;
        for (float fr=1.0f; fr<=10.0f+1e-4f; fr+=0.05f){
            EvalVertexAnim(*an, m, fr);
            float x = m->vertex[0];
            if (x < 0.0f-eps || x > 100.0f+eps) outside++;   // jamas fuera de [key_a, key_b]
            if (x < prev-eps) retro++;                      // jamas retrocede (monotonia)
            prev = x;
        }
        printf("      [curvtest] no-overshoot: muestras fuera=%d retrocesos=%d %s\n",
               outside, retro, (outside==0&&retro==0)?"OK":"FALLO");
        if (outside || retro){ err="la vertex anim se paso de los keyframes o retrocedio"; return false; }
        // (iii) EVALUADOR COMPARTIDO: la curva del editor (VertexChannelTemp arma una
        // AnimProperty HFree con los handles de VertexAnimHandlesSegment) == reproduccion
        float oDF,oDV,iDF,iDV; VertexAnimHandlesSegment(*f1, *f10, oDF,oDV,iDF,iDV);
        AnimProperty segEd;
        { keyFrame ka; ka.frame=1;  ka.value=0.0f; ka.Interpolation=KfBezier; ka.handleType=HFree;
          ka.outDF=oDF; ka.outDV=oDV; ka.inDF=0; ka.inDV=0;
          keyFrame kb; kb.frame=10; kb.value=1.0f; kb.Interpolation=f10->interp; kb.handleType=HFree;
          kb.inDF=iDF; kb.inDV=iDV; kb.outDF=0; kb.outDV=0;
          segEd.keyframes.push_back(ka); segEd.keyframes.push_back(kb); }
        float maxDif=0.0f;
        for (float fr=1.0f; fr<=10.0f+1e-4f; fr+=0.05f){
            float a = segEd.EvalF(fr, 0.0f);            // lo que DIBUJA el editor
            float b = EvalCurveVertexAnim(*f1, *f10, fr); // lo que REPRODUCE la anim
            float d = fabsf(a-b); if (d>maxDif) maxDif=d;
        }
        printf("      [curvtest] dibujo==reproduccion: maxdif=%.6f (handles clampeados: out=(%.2f,%.2f) in=(%.2f,%.2f)) %s\n",
               maxDif, oDF, oDV, iDF, iDV, (maxDif<1e-4f)?"OK":"FALLO");
        if (maxDif>=1e-4f){ err="el dibujo y la reproduccion divergen"; return false; }
        // ...y el clamp de verdad clampeo (los handles pedidos estaban MUY fuera del tramo)
        bool clamped = (oDF<=9.0f+1e-4f && oDV<=1.0f+1e-6f && iDF>=-9.0f-1e-4f && iDV<=0.0f+1e-6f);
        if (!clamped){ err="los handles extremos no se clampearon"; return false; }
        // (iv) una curva de OBJETO conserva el overshoot (la restriccion NO es global)
        AnimProperty ap; ap.Property=AnimPosition; ap.component=AnimX;
        { keyFrame ka; ka.frame=1;  ka.value=0.0f;   ka.Interpolation=KfBezier; ka.handleType=HFree;
          ka.outDF=3.0f; ka.outDV=300.0f; ka.inDF=0; ka.inDV=0;
          keyFrame kb; kb.frame=10; kb.value=100.0f; kb.Interpolation=KfBezier; kb.handleType=HFree;
          kb.inDF=-3.0f; kb.inDV=200.0f; kb.outDF=0; kb.outDV=0;
          ap.keyframes.push_back(ka); ap.keyframes.push_back(kb); }
        float mx2=-1e9f;
        for (float fr=1.0f; fr<=10.0f+1e-4f; fr+=0.05f){ float v=ap.EvalF(fr,0.0f); if (v>mx2) mx2=v; }
        bool overObj = (mx2 > 105.0f);   // se PASA de los keyframes: el overshoot sigue vivo
        printf("      [curvtest] curva de objeto: max=%.1f (>105 = overshoot conservado) %s\n",
               mx2, overObj?"OK":"FALLO");
        if (!overObj){ err="la curva de objeto perdio el overshoot"; return false; }

        // ===== (v) CAPA DE NORMALES INDEPENDIENTE (3ra capa, borrable) =====
        // anim aparte: POSICIONES en 1 y 10, y NORMALES SOLAS en 5 y 15 (frames que no traen
        // ninguna otra capa). Cada capa se evalua con SUS frames: el frame solo-normales no
        // corta el tramo de posiciones y al reves.
        VertexAnimation* nrm = new VertexAnimation(m, "CurvNrm"); nrm->target=m;
        NewActiveVertexAnimation(m, nrm); AnimSelVertex(m,(int)m->animations.size()-1);
        { std::vector<GLfloat> p((size_t)V*3, 0.0f); std::vector<GLbyte> n((size_t)V*3, 0);
          for (int v=0;v<V;v++) p[v*3] = 0.0f;    VertexAnimSetKey(*nrm, 1,  &p[0], NULL, NULL, KfLinear);
          for (int v=0;v<V;v++) p[v*3] = 90.0f;   VertexAnimSetKey(*nrm, 10, &p[0], NULL, NULL, KfLinear);
          for (int v=0;v<V;v++) n[v*3] = 0;       VertexAnimSetKey(*nrm, 5,  NULL, &n[0], NULL, KfLinear);
          for (int v=0;v<V;v++) n[v*3] = 100;     VertexAnimSetKey(*nrm, 15, NULL, &n[0], NULL, KfLinear); }
        struct NT { static VertexFrame* F(VertexAnimation* a, int fr){
            for (size_t k=0;k<a->frames.size();k++) if (a->frames[k]->frame==fr) return a->frames[k];
            return NULL; } };
        VertexFrame *n1=NT::F(nrm,1), *n5=NT::F(nrm,5), *n10=NT::F(nrm,10), *n15=NT::F(nrm,15);
        bool layer3 = nrm->frames.size()==4 && nrm->UseNormals &&
                     n1 && n1->positions && !n1->normals && !n1->uvs &&
                     n5 && !n5->positions && n5->normals && !n5->uvs &&      // SOLO normales
                     n10 && n10->positions && !n10->normals &&
                     n15 && !n15->positions && n15->normals;
        printf("      [curvtest] capa NORMALES propia: frames=%d f1(pos=%d,nrm=%d) f5(pos=%d,nrm=%d) f10(pos=%d,nrm=%d) f15(pos=%d,nrm=%d) UseNormals=%d %s\n",
               (int)nrm->frames.size(),
               n1&&n1->positions?1:0, n1&&n1->normals?1:0, n5&&n5->positions?1:0, n5&&n5->normals?1:0,
               n10&&n10->positions?1:0, n10&&n10->normals?1:0, n15&&n15->positions?1:0, n15&&n15->normals?1:0,
               nrm->UseNormals?1:0, layer3?"OK":"FALLO");
        if (!layer3){ err="la capa de normales no quedo independiente"; return false; }
        // eval en 10: las posiciones estan en su ultimo key (90) y las normales A MITAD de camino
        // entre el 5 (0) y el 15 (100) -> ~50. Cada capa con SUS frames.
        if (m->normals){
            EvalVertexAnim(*nrm, m, 10.0f);
            float ePosN = 90.0f; int eNrm = 50;
            bool evOk = fabsf(m->vertex[0]-ePosN)<1e-3f && abs((int)m->normals[0]-eNrm) <= 2;
            printf("      [curvtest] eval f10 con capas cruzadas: x0=%.2f (esp %.2f) nrm0=%d (esp ~%d) %s\n",
                   m->vertex[0], ePosN, (int)m->normals[0], eNrm, evOk?"OK":"FALLO");
            if (!evOk){ err="las normales no se interpolan con SUS propios frames"; return false; }
        }
        // round-trip v5: el blob dice version 5 y la distincion de las TRES capas sobrevive
        std::vector<unsigned char> b5; VertexAnimSerialize(*nrm, b5);
        unsigned show5 = (b5.size()>=8) ? (unsigned)(b5[4] | (b5[5]<<8) | (b5[6]<<16) | (b5[7]<<24)) : 0u;
        VertexAnimation an5(m, "RT5"); an5.target=m;
        bool des5 = VertexAnimDeserialize(an5, b5.empty()?0:&b5[0], b5.size());
        VertexFrame *q5=des5?NT::F(&an5,5):NULL, *q1=des5?NT::F(&an5,1):NULL;
        bool rt5 = des5 && show5==5 && an5.frames.size()==4 && an5.UseNormals &&
                   q5 && !q5->positions && q5->normals && !q5->uvs && q5->normals[0]==0 &&
                   q1 && q1->positions && !q1->normals;
        printf("      [curvtest] round-trip v5: version=%u blob=%d frames=%d capas-preservadas=%d %s\n",
               show5, (int)b5.size(), (int)an5.frames.size(), rt5?1:0, rt5?"OK":"FALLO");
        if (!rt5){ err="el blob v5 no preservo la capa de normales"; return false; }
        // RETROCOMPAT: un blob v4 A MANO (normales PEGADAS a las posiciones, sin bit propio) se
        // lee como un frame con las DOS capas -> las anims viejas no pierden sus normales.
        {
            std::vector<unsigned char> v4;
            struct W { static void U32(std::vector<unsigned char>& o, unsigned x){
                           o.push_back((unsigned char)(x&0xFF)); o.push_back((unsigned char)((x>>8)&0xFF));
                           o.push_back((unsigned char)((x>>16)&0xFF)); o.push_back((unsigned char)((x>>24)&0xFF)); }
                       static void F32(std::vector<unsigned char>& o, float f){ unsigned u; memcpy(&u,&f,4); U32(o,u); } };
            v4.push_back('W'); v4.push_back('3'); v4.push_back('D'); v4.push_back('V');
            W::U32(v4, 4);                 // version 4
            W::U32(v4, (unsigned)V);       // vertexCount
            W::U32(v4, 1);                 // useNormals: en v4 las normales van CON las posiciones
            W::U32(v4, 0);                 // useUV
            W::U32(v4, 1);                 // 1 frame
            W::U32(v4, 7);                 // frame = 7
            W::U32(v4, (unsigned)KfLinear);
            W::U32(v4, (unsigned)HAuto);
            W::F32(v4, 0); W::F32(v4, 0); W::F32(v4, 0); W::F32(v4, 0);   // handles
            W::U32(v4, 1);                 // mascara de capas v4: bit0 = posiciones (+normales)
            for (int i=0;i<V*3;i++) W::F32(v4, 7.5f);
            for (int i=0;i<V*3;i++) v4.push_back((unsigned char)33);
            VertexAnimation old(m, "V4"); old.target=m;
            bool des4 = VertexAnimDeserialize(old, &v4[0], v4.size());
            VertexFrame* f7 = des4 ? NT::F(&old,7) : NULL;
            bool ok4 = des4 && old.frames.size()==1 && f7 && f7->positions && f7->normals && !f7->uvs &&
                       fabsf(f7->positions[0]-7.5f)<1e-5f && (int)f7->normals[0]==33;
            printf("      [curvtest] retrocompat blob v4 (normales pegadas a las posiciones): des=%d pos=%.2f nrm=%d %s\n",
                   des4?1:0, f7&&f7->positions?f7->positions[0]:-1.0f, f7&&f7->normals?(int)f7->normals[0]:-1, ok4?"OK":"FALLO");
            if (!ok4){ err="no se lee un blob v4 viejo"; return false; }
        }
        // BORRAR LA CAPA de normales: se van los frames solo-normales, los de posiciones quedan,
        // UseNormals se apaga y EvalVertexAnim NI TOCA mesh->normals (el render usa las estaticas).
        {
            GLbyte sentinel = 0;
            if (m->normals){ for (int i=0;i<V*3;i++) m->normals[i] = (GLbyte)(7 + (i%5)); sentinel = m->normals[0]; }
            bool deleted = VertexAnimDeleteLayerNormals(*nrm);
            bool remainsN = false;
            for (size_t k=0;k<nrm->frames.size();k++) if (nrm->frames[k]->normals) remainsN = true;
            EvalVertexAnim(*nrm, m, 10.0f);           // no debe crashear ni pisar las normales
            bool intact = true;
            if (m->normals) for (int i=0;i<V*3;i++) if (m->normals[i] != (GLbyte)(7 + (i%5))) intact = false;
            bool okDel = deleted && !remainsN && !nrm->UseNormals && nrm->frames.size()==2 && intact &&
                         NT::F(nrm,1) && NT::F(nrm,10) && !NT::F(nrm,5) && !NT::F(nrm,15) &&
                         fabsf(m->vertex[0]-90.0f)<1e-3f;   // las POSICIONES siguen animando igual
            printf("      [curvtest] borrar capa de normales: borro=%d quedan-normales=%d frames=%d (1 y 10) normales estaticas intactas=%d (sentinela=%d) %s\n",
                   deleted?1:0, remainsN?1:0, (int)nrm->frames.size(), intact?1:0, (int)sentinel, okDel?"OK":"FALLO");
            if (!okDel){ err="borrar la capa de normales no dejo la anim como corresponde"; return false; }
        }
        printf("      [curvtest] OK (capas separadas + round-trip v4/v5 + capa de normales propia y borrable + sin overshoot + evaluador compartido + objeto libre)\n");
        return true;
    }
    // ---- curvcheck : tras guardarw3d + abrirw3d de la escena que dejo curvtest, la
    //      DISTINCION DE CAPAS tiene que sobrevivir al .w3d: frames 1(pos) 5(uv) 10(pos)
    //      20(uv), cada uno SOLO con su capa. Uso: add cube / mode edit / curvtest /
    //      guardarw3d f / abrirw3d f / curvcheck ----
    if (cmd == "curvcheck") {
        Mesh* m = NULL;
        if (SceneCollection) for (size_t i=0;i<SceneCollection->Childrens.size() && !m;i++)
            if (SceneCollection->Childrens[i]->getType()==ObjectType::mesh && !((Mesh*)SceneCollection->Childrens[i])->animations.empty())
                m = (Mesh*)SceneCollection->Childrens[i];
        if (!m){ err="curvcheck: sin malla con anims"; return false; }
        VertexAnimation* an = m->animations[0];
        printf("      [curvcheck] anim '%s' frames:", an->name.c_str());
        for (size_t k=0;k<an->frames.size();k++)
            printf(" %d(pos=%d,uv=%d)", an->frames[k]->frame,
                   an->frames[k]->positions?1:0, an->frames[k]->uvs?1:0);
        printf("\n");
        struct CC { static VertexFrame* F(VertexAnimation* a, int fr){
            for (size_t k=0;k<a->frames.size();k++) if (a->frames[k]->frame==fr) return a->frames[k];
            return NULL; } };
        VertexFrame *f1=CC::F(an,1), *f5=CC::F(an,5), *f10=CC::F(an,10), *f20=CC::F(an,20);
        bool ok = an->frames.size()==4 &&
                  f1 && f1->positions && !f1->uvs  &&  f5 && !f5->positions && f5->uvs &&
                  f10 && f10->positions && !f10->uvs && f20 && !f20->positions && f20->uvs &&
                  fabsf(f10->positions[0]-100.0f)<1e-4f && fabsf(f20->uvs[0]-1.0f)<1e-5f;
        printf("      [curvcheck] %s (la distincion Vertices/UV sobrevivio al guardar/abrir)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- curvfit : el ENCUADRE del editor de curvas (auto-encuadre y numpad "."). El rango se mide
    //      con Timeline::CurveViewRange (la parte testeable sin ventana) y el encuadre se comprueba
    //      en PIXELES con FrameToX/ValueToY. Cubre lo que estaba roto y los casos borde:
    //      (i)   las filas de VERTEX ANIM entran al encuadre (antes DopeResolveProp devolvia NULL
    //            para "objvtx:" y el encuadre se iba sin hacer nada -> el bug);
    //      (ii)  SIN seleccion se encuadra todo lo visible (antes no pasaba nada);
    //      (iii) una curva de vertex anim (valores 0..2, indice de pose) NO se contamina con una de
    //            objeto de valores grandes (0..1000) cuando la seleccion es la del vertex anim;
    //      (iv)  un solo key: al medio, sin tocar el zoom horizontal, con un margen vertical MINIMO
    //            (rango Y degenerado) en vez de un zoom infinito.
    if (cmd == "curvfit") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla (add cube antes)"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        // vertex anim: 3 keyframes (1/10/20) -> la curva temporal vale 0,1,2 (indice de pose)
        VertexAnimation* an = new VertexAnimation(m, "CurvFit"); an->target=m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        { std::vector<GLfloat> p((size_t)m->vertexSize*3, 0.0f);
          const int fr[3] = {1,10,20};
          for (int k=0;k<3;k++){ for (int v=0;v<m->vertexSize;v++) p[v*3] = (float)(v + k);
                                 VertexAnimSetKey(*an, fr[k], &p[0], NULL, NULL, KfLinear); } }
        // curvas de OBJETO de la misma animacion, en cuadros que NO se pisan con los del vertex anim
        // (asi la seleccion por cuadro elige una curva u otra sin ambiguedad)
        { AnimProperty ap; ap.Property=AnimPosition; ap.component=AnimX;
          SetKeyCurve(ap, 60, 0.0f); SetKeyCurve(ap, 80, 1000.0f);       // valores GRANDES
          for (size_t k=0;k<ap.keyframes.size();k++) ap.keyframes[k].Interpolation = KfLinear;
          an->curves.push_back(ap); }
        { AnimProperty ap; ap.Property=AnimScale; ap.component=AnimX;
          SetKeyCurve(ap, 100, 500.0f);                                   // UN SOLO key
          an->curves.push_back(ap); }

        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        const float margin = (float)GlobalScale * 12.0f;
        const float left = (float)tl->panelW, right = (float)tl->width;
        const float arr  = (float)tl->stripY; float bottom = (float)tl->height;
        // con keyframes elegidos aparece la barra de herramientas de abajo y TAPA el fondo del strip: el
        // encuadre tiene que quedar arriba de ella (aba = el borde de abajo VISIBLE)
        #define CURVFIT_BOTTOM() (bottom = (float)(tl->height - ((!tl->ToolButtons.empty() && tl->ToolbarVisible()) ? tl->ToolbarHeight() : 0)))
        bool ok = true;
        float f0,f1,v0,v1;
        // (ii) SIN seleccion: no hay rango de seleccion, pero SI de todo lo visible
        tl->DopeSelectNone();
        bool hasSel = tl->CurveViewRange(true, f0,f1,v0,v1);
        bool hasAll = tl->CurveViewRange(false, f0,f1,v0,v1);
        printf("      [curvfit] sin seleccion: rango-de-seleccion=%d (esperado 0) | rango-de-todo=%d f=[%.0f..%.0f] v=[%.1f..%.1f] %s\n",
               hasSel?1:0, hasAll?1:0, f0,f1,v0,v1,
               (!hasSel && hasAll && f0==1.0f && f1==100.0f && v0<=0.01f && v1>=999.0f)?"OK":"FALLO");
        if (hasSel || !hasAll || f0!=1.0f || f1!=100.0f || v0>0.01f || v1<999.0f){ err="curvfit: el rango sin seleccion esta mal"; delete tl; return false; }
        // (i)+(iii) seleccion = los keys de la fila VERTICES (cuadros 1/10/20): rango propio, 0..2
        tl->DopeSelFrame(1,true); tl->DopeSelFrame(10,true); tl->DopeSelFrame(20,true);
        bool rv = tl->CurveViewRange(true, f0,f1,v0,v1);
        bool rvOk = rv && f0==1.0f && f1==20.0f && fabsf(v0)<1e-3f && fabsf(v1-2.0f)<1e-3f;
        printf("      [curvfit] curva de VERTEX ANIM seleccionada: f=[%.0f..%.0f] v=[%.3f..%.3f] (esperado 1..20 / 0..2, sin contagio de la de 1000) %s\n",
               f0,f1,v0,v1, rvOk?"OK":"FALLO");
        if (!rvOk){ err="curvfit: la curva de vertex anim no entra en el encuadre"; delete tl; return false; }
        tl->CurveFrameSelected(); CURVFIT_BOTTOM();
        printf("      [curvfit] con seleccion la barra de abajo esta (alto %.0f) %s\n", (float)tl->height - bottom, (bottom < (float)tl->height)?"OK":"FALLO");
        if (bottom >= (float)tl->height){ err="curvfit: con seleccion no aparece la barra de herramientas"; delete tl; return false; }
        { float xa=tl->FrameToX(1.0f), xb=tl->FrameToX(20.0f);
          float already=tl->ValueToY(2.0f), yb=tl->ValueToY(0.0f);       // el valor MAYOR va ARRIBA
          bool enc = fabsf(xa-(left+margin))<1.5f && fabsf(xb-(right-margin))<1.5f &&
                     fabsf(already-(arr+margin))<1.5f && fabsf(yb-(bottom-margin))<1.5f;
          printf("      [curvfit] encuadre: x(1)=%.1f x(20)=%.1f (strip %.0f..%.0f) | y(2)=%.1f y(0)=%.1f (strip %.0f..%.0f) margen=%.0f %s\n",
                 xa,xb,left,right, already,yb,arr,bottom, margin, enc?"OK":"FALLO");
          if (!enc){ ok = false; err="curvfit: la curva no quedo encuadrada en el strip"; } }
        if (!ok){ delete tl; return false; }
        // curva de OBJETO con valores GRANDES (0..1000): el mismo encuadre, otra escala
        tl->DopeSelectNone(); tl->DopeSelFrame(60,true); tl->DopeSelFrame(80,true);
        bool ro = tl->CurveViewRange(true, f0,f1,v0,v1);
        tl->CurveFrameSelected(); CURVFIT_BOTTOM();
        { float already=tl->ValueToY(1000.0f), yb=tl->ValueToY(0.0f);
          bool enc = ro && f0==60.0f && f1==80.0f && v0<=0.01f && v1>=999.0f &&
                     fabsf(already-(arr+margin))<1.5f && fabsf(yb-(bottom-margin))<1.5f;
          printf("      [curvfit] curva de OBJETO (0..1000): f=[%.0f..%.0f] v=[%.1f..%.1f] | y(1000)=%.1f y(0)=%.1f %s\n",
                 f0,f1,v0,v1, already,yb, enc?"OK":"FALLO");
          if (!enc){ err="curvfit: la curva de objeto con valores grandes no encuadra"; delete tl; return false; } }
        // (iv) UN SOLO key (cuadro 100, valor 500): al medio, zoom horizontal INTACTO y margen vertical minimo
        tl->DopeSelectNone(); tl->DopeSelFrame(100,true);
        bool r1 = tl->CurveViewRange(true, f0,f1,v0,v1);
        float zoomH0 = tl->pxPerFrame;
        tl->CurveFrameSelected(); CURVFIT_BOTTOM();
        { float xa = tl->FrameToX(100.0f), middle = (left+right)*0.5f;
          float already = tl->ValueToY(500.0f), centerY = (arr+bottom)*0.5f;
          float spanV = tl->YToValue(arr) - tl->YToValue(bottom);   // cuantas unidades de valor se ven
          bool enc = r1 && f0==100.0f && f1==100.0f && fabsf(v0-500.0f)<1e-3f && fabsf(v1-500.0f)<1e-3f &&
                     fabsf(xa-middle)<1.5f && tl->pxPerFrame==zoomH0 &&
                     fabsf(already-centerY)<1.5f && spanV > 0.9f && spanV < 2.5f;
          printf("      [curvfit] un solo key: f=[%.0f..%.0f] v=[%.1f..%.1f] | x=%.1f (medio %.1f) zoomH %s | y=%.1f (centro %.1f) span vertical=%.3f unidades %s\n",
                 f0,f1,v0,v1, xa,middle, (tl->pxPerFrame==zoomH0)?"INTACTO":"CAMBIO", already,centerY, spanV, enc?"OK":"FALLO");
          if (!enc){ err="curvfit: el encuadre de un solo key esta mal"; delete tl; return false; } }
        #undef CURVFIT_BOTTOM
        printf("      [curvfit] OK (vertex anim + objeto + sin seleccion + un solo key)\n");
        delete tl; return true;
    }
    // ---- curvhand: EL ENCUADRE DE CURVAS TIENE QUE INCLUIR LOS HANDLES.
    //      El rango salia de los KEYFRAMES, asi que
    //      la curva entraba pero sus manijas -lo unico que el usuario va a agarrar- se cortaban.
    //      El encuadre mide ahora los handles EFECTIVOS (AnimProperty::EffectiveHandle, el mismo del
    //      core que usan la evaluacion y el dibujo) y solo los que SE DIBUJAN: keyframe seleccionado
    //      y tramo bezier de ese lado. Casos:
    //       (a) handle bien afuera del rango de los keyframes -> despues de encuadrar cae ADENTRO
    //           del strip, medido con Timeline::HandlePos (la posicion que se dibuja);
    //       (b) handle DESCOMUNAL (2000 frames de brazo) -> se topea: la curva NO se aplasta a una
    //           linea, le queda su pedazo de la vista;
    //       (c) curva LINEAL con offsets de handle guardados: NO se dibujan handles (una recta no
    //           tiene nada que ajustar) -> no pueden mover el encuadre;
    //       (d) UN solo keyframe (sin vecinos no hay handle) y una curva VACIA: ni cuelgan ni
    //           ensucian el rango.
    if (cmd == "curvhand") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="curvhand: sin malla (add cube antes)"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        VertexAnimation* an = new VertexAnimation(m, "CurvHand"); an->target = m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m,(int)m->animations.size()-1);
        // (a) BEZIER con las manijas tiradas MUY arriba y MUY abajo. Los dos keyframes valen 0: el
        //     rango de los keyframes es un punto y el de la curva, el sobrepico; los handles (+-20)
        //     se pasan de los dos.
        { AnimProperty ap; ap.Property=AnimPosition; ap.component=AnimX;
          SetKeyCurve(ap, 10, 0.0f); SetKeyCurve(ap, 20, 0.0f);
          ap.keyframes[0].Interpolation = KfBezier; ap.keyframes[1].Interpolation = KfBezier;
          ap.keyframes[0].handleType = HFree; ap.keyframes[0].outDF =  3.0f; ap.keyframes[0].outDV =  20.0f;
          ap.keyframes[1].handleType = HFree; ap.keyframes[1].inDF  = -3.0f; ap.keyframes[1].inDV  = -20.0f;
          an->curves.push_back(ap); }
        // (b) handle DESCOMUNAL en el eje del TIEMPO (brazo de 2000 frames sobre un tramo de 10)
        { AnimProperty ap; ap.Property=AnimPosition; ap.component=AnimY;
          SetKeyCurve(ap, 110, 0.0f); SetKeyCurve(ap, 120, 0.0f);
          ap.keyframes[0].Interpolation = KfBezier; ap.keyframes[1].Interpolation = KfBezier;
          ap.keyframes[0].handleType = HFree; ap.keyframes[0].outDF = 2000.0f; ap.keyframes[0].outDV = 0.0f;
          ap.keyframes[1].handleType = HFree; ap.keyframes[1].inDF  =   -3.0f; ap.keyframes[1].inDV  = 0.0f;
          an->curves.push_back(ap); }
        // (c) LINEAL con basura guardada en los handles: no se dibujan, no encuadran
        { AnimProperty ap; ap.Property=AnimPosition; ap.component=AnimZ;
          SetKeyCurve(ap, 210, 0.0f); SetKeyCurve(ap, 220, 1.0f);
          ap.keyframes[0].Interpolation = KfLinear; ap.keyframes[1].Interpolation = KfLinear;
          ap.keyframes[0].handleType = HFree; ap.keyframes[0].outDF = 5.0f; ap.keyframes[0].outDV = 999.0f;
          ap.keyframes[1].handleType = HFree; ap.keyframes[1].inDF = -5.0f; ap.keyframes[1].inDV = -999.0f;
          an->curves.push_back(ap); }
        // (d) UN solo keyframe (con handles guardados: sin vecino no hay nada que dibujar) + curva VACIA
        { AnimProperty ap; ap.Property=AnimScale; ap.component=AnimX;
          SetKeyCurve(ap, 300, 7.0f);
          ap.keyframes[0].Interpolation = KfBezier; ap.keyframes[0].handleType = HFree;
          ap.keyframes[0].outDF = 4.0f; ap.keyframes[0].outDV = 50.0f;
          an->curves.push_back(ap); }
        { AnimProperty ap; ap.Property=AnimScale; ap.component=AnimY; an->curves.push_back(ap); }

        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        const float left = (float)tl->panelW, right = (float)tl->width;
        const float arr  = (float)tl->stripY, bottom = (float)tl->height;
        float f0,f1,v0,v1;
        // ---- (a) el bug: el handle tiene que entrar en el rango Y en la pantalla ----
        tl->DopeSelectNone(); tl->DopeSelFrame(10,true); tl->DopeSelFrame(20,true);
        if (!tl->CurveViewRange(true, f0,f1,v0,v1)){ err="curvhand: la curva bezier no dio rango"; delete tl; return false; }
        bool rangeOk = (v0 <= -20.0f && v1 >= 20.0f);
        printf("      [curvhand] (a) handle afuera: rango v=[%.2f..%.2f] (tiene que cubrir -20..20) %s\n",
               v0, v1, rangeOk?"OK":"FALLO");
        if (!rangeOk){ err="curvhand: el rango no incluye los handles"; delete tl; return false; }
        tl->CurveFrameSelected();
        {   // la posicion DIBUJADA de cada handle (HandlePos), que es la que el usuario ve y agarra
            const AnimProperty* ap = NULL;
            for (size_t r=0;r<tl->dopeRows.size() && !ap;r++)
                if (tl->dopeRows[r].propId==AnimPosition && tl->dopeRows[r].compId==AnimX)
                    ap = tl->RowCurve(tl->dopeRows[r]);
            if (!ap){ err="curvhand: no encontre la fila de la curva bezier"; delete tl; return false; }
            float hx0,hy0,hx1,hy1;
            tl->HandlePos(ap, 0, true,  hx0, hy0);    // salida del primero (arriba)
            tl->HandlePos(ap, 1, false, hx1, hy1);    // entrada del segundo (abajo)
            bool inside = hx0>=left && hx0<=right && hy0>=arr && hy0<=bottom &&
                          hx1>=left && hx1<=right && hy1>=arr && hy1<=bottom;
            printf("      [curvhand] (a) handles dibujados: (%.1f,%.1f) y (%.1f,%.1f) | strip x[%.0f..%.0f] y[%.0f..%.0f] %s\n",
                   hx0,hy0,hx1,hy1, left,right,arr,bottom, inside?"OK":"FALLO");
            if (!inside){ err="curvhand: los handles quedan fuera del strip despues de encuadrar"; delete tl; return false; }
        }
        // ---- (b) handle descomunal: se topea y la curva no se aplasta ----
        tl->DopeSelectNone(); tl->DopeSelFrame(110,true); tl->DopeSelFrame(120,true);
        if (!tl->CurveViewRange(true, f0,f1,v0,v1)){ err="curvhand: la curva del handle descomunal no dio rango"; delete tl; return false; }
        tl->CurveFrameSelected();
        {   float width = tl->FrameToX(120.0f) - tl->FrameToX(110.0f);   // lo que ocupa la curva en pantalla
            float util   = right - left;
            bool limitOk = f0==110.0f && f1 <= 141.0f && f1 >= 120.0f && width >= util*0.15f;
            printf("      [curvhand] (b) handle de 2000 frames: rango f=[%.1f..%.1f] (tope 140, sin tope 2010) | la curva ocupa %.0f de %.0f px %s\n",
                   f0,f1, width, util, limitOk?"OK":"FALLO");
            if (!limitOk){ err="curvhand: el handle descomunal aplasta la curva"; delete tl; return false; }
        }
        // ---- (c) curva LINEAL: los offsets guardados no se dibujan y no encuadran ----
        tl->DopeSelectNone(); tl->DopeSelFrame(210,true); tl->DopeSelFrame(220,true);
        if (!tl->CurveViewRange(true, f0,f1,v0,v1)){ err="curvhand: la curva lineal no dio rango"; delete tl; return false; }
        {   bool linOk = f0==210.0f && f1==220.0f && v0>=-0.001f && v1<=1.001f;
            printf("      [curvhand] (c) lineal con handles guardados: f=[%.1f..%.1f] v=[%.3f..%.3f] (esperado 210..220 / 0..1) %s\n",
                   f0,f1,v0,v1, linOk?"OK":"FALLO");
            if (!linOk){ err="curvhand: los handles de un tramo lineal entraron al encuadre"; delete tl; return false; }
        }
        // ---- (d) un solo keyframe (sin vecinos no hay handle) y curva vacia: nada raro ----
        tl->DopeSelectNone(); tl->DopeSelFrame(300,true);
        float zoomH0 = tl->pxPerFrame;
        if (!tl->CurveViewRange(true, f0,f1,v0,v1)){ err="curvhand: el keyframe solo no dio rango"; delete tl; return false; }
        tl->CurveFrameSelected();
        {   float xa = tl->FrameToX(300.0f), middle = (left+right)*0.5f;
            bool oneOk = f0==300.0f && f1==300.0f && fabsf(v0-7.0f)<1e-3f && fabsf(v1-7.0f)<1e-3f &&
                         tl->pxPerFrame==zoomH0 && fabsf(xa-middle)<1.5f;
            printf("      [curvhand] (d) un solo key (+ una curva vacia): f=[%.1f..%.1f] v=[%.2f..%.2f] x=%.1f (medio %.1f) zoomH %s %s\n",
                   f0,f1,v0,v1, xa,middle, (tl->pxPerFrame==zoomH0)?"INTACTO":"CAMBIO", oneOk?"OK":"FALLO");
            if (!oneOk){ err="curvhand: el keyframe suelto o la curva vacia rompen el encuadre"; delete tl; return false; }
        }
        printf("      [curvhand] OK (los handles dibujados entran en el encuadre; los enormes se topean; los que no se dibujan no cuentan)\n");
        delete tl; return true;
    }
    // ---- dopesel : MOVE SELECTIVO por mascara de vertices (toggle "Solo vertices seleccionados"
    //      del dope sheet / editor de curvas). Anim sintetica: el vert v vale x = v + off en cada
    //      keyframe (off = 0 / 100 / 200 en los cuadros 1 / 10 / 20), normales en paralelo.
    //      Mascara = los vertices PARES. Verifica POR VALOR:
    //      (a) soltar el key 10 ENCIMA del 20 -> merge selectivo (en el 20 solo los pares se
    //          pisan; los impares quedan intactos) y en el ORIGEN los pares dejan de estar
    //          keyframeados (pasan a la interpolacion de los vecinos) mientras los impares
    //          conservan SU keyframe -> asi se DES-anima un subconjunto. La capa de NORMALES
    //          va por el mismo camino.
    //      (b) soltar en un cuadro VACIO -> keyframe COMPLETO: los pares con el valor movido y
    //          los impares con su valor EVALUADO ahi (la interpolacion vigente).
    //      (c) INVARIANTE del toggle: la animacion de los vertices NO seleccionados no cambia ni
    //          un pelo (se compara la evaluacion cuadro a cuadro antes/despues).
    //      (d) mascara COMPLETA -> el move selectivo degenera en el move de siempre (el frame
    //          origen se borra entero).
    if (cmd == "dopesel") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla (add cube antes)"; return false; }
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        const int V = m->vertexSize;
        if (V < 4){ err="dopesel: la malla es muy chica"; return false; }
        struct DS {
            static void Pose(std::vector<GLfloat>& p, int V, float off){
                p.assign((size_t)V*3, 0.0f);
                for (int v=0;v<V;v++) p[v*3] = (float)v + off;          // x = v + off, y=z=0
            }
            static void Nrm(std::vector<GLbyte>& n, int V, int off){
                n.assign((size_t)V*3, 0);
                for (int v=0;v<V;v++) n[v*3] = (GLbyte)(v + off);       // nx = v + off (entra en un byte)
            }
            static VertexFrame* F(VertexAnimation* a, int fr){
                for (size_t k=0;k<a->frames.size();k++) if (a->frames[k]->frame==fr) return a->frames[k];
                return NULL; }
            static float X(VertexAnimation* a, int fr, int v){
                VertexFrame* f=F(a,fr); return (f&&f->positions)? f->positions[v*3] : -1e9f; }
            static int N(VertexAnimation* a, int fr, int v){
                VertexFrame* f=F(a,fr); return (f&&f->normals)? (int)f->normals[v*3] : -999; }
            // arma una anim de 3 keyframes (1/10/20) con posiciones + normales
            static VertexAnimation* Weapon(Mesh* mm, const char* name){
                extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
                extern void AnimSelVertex(Mesh*, int);
                VertexAnimation* a = new VertexAnimation(mm, name); a->target=mm;
                NewActiveVertexAnimation(mm, a); AnimSelVertex(mm,(int)mm->animations.size()-1);
                std::vector<GLfloat> p; std::vector<GLbyte> n;
                const int off[3] = {0,100,200}, fr[3] = {1,10,20};
                for (int k=0;k<3;k++){
                    Pose(p, mm->vertexSize, (float)off[k]); Nrm(n, mm->vertexSize, off[k]/10);
                    VertexAnimSetKey(*a, fr[k], &p[0], &n[0], NULL, KfLinear);
                }
                return a;
            }
            // evaluacion de la anim cuadro a cuadro (0.5 en 0.5) para los verts que NO estan en la mascara
            static void Sample(VertexAnimation* a, Mesh* mm, const std::vector<unsigned char>& mask,
                                  std::vector<float>& out){
                extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
                out.clear();
                for (float f=0.0f; f<=25.0f; f+=0.5f){
                    EvalVertexAnim(*a, mm, f);
                    for (int v=0; v<mm->vertexSize; v++) if (!mask[v]) out.push_back(mm->vertex[v*3]);
                }
            }
        };
        std::vector<unsigned char> mask((size_t)V, 0), maskInv((size_t)V, 0), maskAll((size_t)V, 1);
        for (int v=0;v<V;v++){ if ((v%2)==0) mask[v]=1; else maskInv[v]=1; }

        // ---------- (a) MERGE selectivo: 10 -> 20 (destino OCUPADO) ----------
        VertexAnimation* a1 = DS::Weapon(m, "DopeSelA");
        std::vector<float> before; DS::Sample(a1, m, mask, before);   // la curva de los NO seleccionados
        if (!VertexAnimMoveKeySelective(*a1, 10, 20, &mask[0])){ err="dopesel: el move selectivo no hizo nada"; return false; }
        // destino: pares pisados con los del movido (v+100), impares intactos (v+200)
        int badDst=0;
        for (int v=0;v<V;v++){
            float esp = mask[v] ? ((float)v+100.0f) : ((float)v+200.0f);
            if (fabsf(DS::X(a1,20,v) - esp) > 1e-3f) badDst++;
            int espN = mask[v] ? (v+10) : (v+20);
            if (DS::N(a1,20,v) != espN) badDst++;
        }
        // origen: los pares pasan a la interpolacion SIN ese key y CON el destino ya escrito (lerp entre el f1
        // (v) y el f20 recien pisado (v+100) en el cuadro 10 = v + 100*9/19); los impares conservan su keyframe
        // (v+100) -> el cuadro sobrevive para ELLOS. Que los pares caigan JUSTO sobre la interpolacion es lo que
        // hace que el cuadro deje de animarlos (y desaparezca de la fila filtrada por el toggle).
        const float lerp10 = 100.0f * (10.0f-1.0f) / (20.0f-1.0f);
        int badOrg=0;
        for (int v=0;v<V;v++){
            float esp = mask[v] ? ((float)v + lerp10) : ((float)v + 100.0f);
            if (fabsf(DS::X(a1,10,v) - esp) > 1e-2f) badOrg++;
        }
        bool stillF10 = (DS::F(a1,10) != NULL);
        // ...y el cuadro 10 ya no ANIMA a los seleccionados, pero si a los otros (regla del filtro de vista)
        bool notAnimatesSel = !VertexAnimKeyContributesSel(*a1, 0, 10, &mask[0]);
        bool ifAnimatesRest = VertexAnimKeyContributesSel(*a1, 0, 10, &maskInv[0]);
        printf("      [dopesel] (a) merge 10->20: destino mal=%d | origen mal=%d (sobrevive=%d) | des-anima solo a los elegidos: sel=%d resto=%d %s\n",
               badDst, badOrg, stillF10?1:0, notAnimatesSel?1:0, ifAnimatesRest?1:0,
               (!badDst && !badOrg && stillF10 && notAnimatesSel && ifAnimatesRest)?"OK":"FALLO");
        if (badDst || badOrg || !stillF10 || !notAnimatesSel || !ifAnimatesRest){ err="dopesel: el merge selectivo no piso lo que debia"; return false; }
        // (c) los NO seleccionados no se enteraron: misma animacion cuadro a cuadro
        std::vector<float> after; DS::Sample(a1, m, mask, after);
        float worstPer=0.0f; size_t nm = before.size()<after.size()?before.size():after.size();
        for (size_t i=0;i<nm;i++){ float d=fabsf(before[i]-after[i]); if (d>worstPer) worstPer=d; }
        printf("      [dopesel] (c) los NO seleccionados: %u muestras, peor diferencia=%.6f %s\n",
               (unsigned)nm, worstPer, (before.size()==after.size() && worstPer<1e-3f)?"OK":"FALLO");
        if (before.size()!=after.size() || worstPer>=1e-3f){ err="dopesel: se movio la animacion de los vertices NO seleccionados"; return false; }

        // ---------- (b) destino VACIO: 10 -> 15 ----------
        VertexAnimation* a2 = DS::Weapon(m, "DopeSelB");
        std::vector<float> prev2; DS::Sample(a2, m, mask, prev2);
        VertexAnimMoveKeySelective(*a2, 10, 15, &mask[0]);
        int badNew=0;
        for (int v=0;v<V;v++){
            // pares: el valor MOVIDO (v+100). impares: lo EVALUADO en 15 antes de mover
            // (entre el 10 (v+100) y el 20 (v+200), t=0.5 -> v+150)
            float esp = mask[v] ? ((float)v+100.0f) : ((float)v+150.0f);
            if (fabsf(DS::X(a2,15,v) - esp) > 1e-3f) badNew++;
        }
        std::vector<float> after2; DS::Sample(a2, m, mask, after2);
        float worst2=0.0f; size_t nm2 = prev2.size()<after2.size()?prev2.size():after2.size();
        for (size_t i=0;i<nm2;i++){ float d=fabsf(prev2[i]-after2[i]); if (d>worst2) worst2=d; }
        printf("      [dopesel] (b) 10->15 (cuadro vacio): keyframe COMPLETO mal=%d | los no elegidos no saltan (peor=%.6f) %s\n",
               badNew, worst2, (!badNew && worst2<1e-3f)?"OK":"FALLO");
        if (badNew || worst2>=1e-3f){ err="dopesel: el keyframe nuevo no quedo completo"; return false; }

        // ---------- (d) mascara COMPLETA = el move de siempre ----------
        VertexAnimation* a3 = DS::Weapon(m, "DopeSelC");
        VertexAnimMoveKeySelective(*a3, 10, 15, &maskAll[0]);
        bool originDeleted = (DS::F(a3,10) == NULL);
        int badAll=0;
        for (int v=0;v<V;v++) if (fabsf(DS::X(a3,15,v) - ((float)v+100.0f)) > 1e-3f) badAll++;
        printf("      [dopesel] (d) mascara completa: origen borrado=%d, destino intacto mal=%d, frames=%d %s\n",
               originDeleted?1:0, badAll, (int)a3->frames.size(),
               (originDeleted && !badAll && a3->frames.size()==3)?"OK":"FALLO");
        if (!originDeleted || badAll || a3->frames.size()!=3){ err="dopesel: con la mascara completa no quedo un move normal"; return false; }
        printf("      [dopesel] OK (merge selectivo + keyframe completo + los no elegidos intactos + degrada al move normal)\n");
        return true;
    }

    // ---- dopedump : arma las filas del DOPE SHEET con la seleccion/animacion actual y las dumpea (verifica el
    //      filtrado por seleccion, el summary = union, y que el armature solo salga en Pose Mode con huesos elegidos). ----
    if (cmd == "dopedump") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        printf("      [dopedump] panelW=%d filas=%d (0 filas = panel vacio -> timeline clasico)\n", tl->panelW, (int)tl->dopeRows.size());
        for (size_t i=0;i<tl->dopeRows.size();i++){
            Timeline::DopeRow& d = tl->dopeRows[i];
            const char* t = (d.type==0)?"SUMMARY":(d.type==1)?"object":(d.type==2)?"group":"channel";
            std::string ind(d.level*3, ' ');
            printf("         %s%-7s '%s' keys=%d @", ind.c_str(), t, d.name.c_str(), (int)d.keys.size());
            for (size_t k=0;k<d.keys.size() && k<10;k++) printf(" %d", d.keys[k]);
            printf("%s\n", d.keys.size()>10?" ...":"");
        }
        delete tl; return true;
    }
    // ---- tlpanel : el PANEL izquierdo del timeline y el borrado. Con el panel angosto: el texto se recorta antes
    //      de los ojos, hay barra horizontal, el boton del medio sobre el panel lo scrollea (y NO panea los frames),
    //      el borde se pinta con el hover y se arrastra; Backspace (la C del N95) borra la CURVA elegida y despues
    //      los keyframes elegidos, y el area para agarrar un keyframe es generosa ----
    // ---- tlclip : cortar / copiar / pegar / duplicar keyframes (Ctrl+X/C/V/D y el click derecho) y los NOMBRES de
    //      los ejes de la posicion (Z-arriba como Properties: la fila "Z Location" es pos.y) ----
    // ---- shrinkcube <d> : INFLAR (Shrink/Fatten, Alt+S) el cubo activo entero 'd' por la normal tiene que dar un cubo
    //      ESCALADO: cada esquina se aleja del centro sobre su diagonal y las copias de un vertice (una por cara, el cubo
    //      tiene bordes duros) quedan JUNTAS. Antes cada copia salia por la normal de SU cara y se abrian las esquinas ----
    if (cmd == "shrinkcube") {
        float d = 0.3f; ss >> d;
        Mesh* m = ScriptActiveMesh(); if (!m || m->vertexSize <= 0){ err = "shrinkcube: sin malla"; return false; }
        extern bool LayoutToggleEditMode(); extern void EditXformConfirm();
        extern void LayoutShrinkFatten();
        if (InteractionMode != EditMode) LayoutToggleEditMode();
        m->EnsureEdit(); if (!m->edit){ err = "shrinkcube: sin edit"; return false; }
        m->edit->SelectAll(true);
        const std::vector<GLfloat> before = m->edit->pos;
        LayoutShrinkFatten(); EditXformNumValue(d); EditXformConfirm();
        const std::vector<GLfloat>& p = m->edit->pos;
        float cx = 0, cy = 0, cz = 0; const size_t n = p.size() / 3;
        for (size_t k = 0; k < n; k++){ cx += p[k*3]; cy += p[k*3+1]; cz += p[k*3+2]; } cx /= n; cy /= n; cz /= n;
        // escala esperada: la esquina se corre d sobre la diagonal (1,1,1)/sqrt(3) -> cada coordenada d/sqrt(3)
        float maxErr = 0.0f, a0 = 0.0f;
        for (size_t k = 0; k < n; k++){ const float h = fabsf(before[k*3] - cx); if (h > a0) a0 = h; }
        const float expected = a0 + d / sqrtf(3.0f);
        for (size_t k = 0; k < n; k++) for (int c = 0; c < 3; c++){
            const float cc = (c == 0) ? cx : (c == 1) ? cy : cz;
            const float e = fabsf(fabsf(p[k*3+c] - cc) - expected); if (e > maxErr) maxErr = e; }
        printf("      [shrinkcubo] %d vertices editables | medio lado %.4f -> %.4f (esperado %.4f) | error max %.5f\n",
               (int)n, a0, a0 + d / sqrtf(3.0f), expected, maxErr);
        if (InteractionMode == EditMode) LayoutToggleEditMode();
        if (maxErr > 1e-3f){ err = "shrinkcube: inflar el cubo no dio un cubo escalado (se abren las esquinas)"; return false; }
        return true;
    }
    // ---- tlease : las curvas de EASING (E / Ctrl+E y su evaluacion), la CAJA de seleccion (verde / azul), el click en
    //      el TRAMO de una curva, el frame que solo cambia en la banda de numeros o en la linea, el modo en el menu
    //      View, el reloj (Inicio / Fin / FPS) y Ctrl arrastrando un handle (sigue la curva que venia).
    //      Espera la posX del objeto activo con claves en 1 (0), 10 (10) y 20 (0) ----
    if (cmd == "tlease") {
        extern bool LCtrlPressed, leftMouseDown; extern int dx, dy; extern PopupMenu* OpenMenu;
        extern int TimelineSelectionCount(); extern void TimelineBoxRelease(bool, int, int, int, int, bool, bool);
        bool ok = true;
        #define TLE_SHOW(cond, that) do { const bool _c = (cond); printf("      [tlease] %-62s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        // 1) la matematica
        TLE_SHOW(fabsf(KfEasing(KfInterpWith(KfQuad, KfEaseIn), 0.5f) - 0.25f) < 1e-4f, "Quadratic Ease In: 0.25 a mitad de tramo");
        TLE_SHOW(fabsf(KfEasing(KfInterpWith(KfQuad, KfEaseOut), 0.5f) - 0.75f) < 1e-4f, "Quadratic Ease Out: 0.75");
        TLE_SHOW(fabsf(KfEasing(KfInterpWith(KfCubic, KfEaseInOut), 0.5f) - 0.5f) < 1e-4f, "Cubic In-Out: 0.5 en el medio");
        TLE_SHOW(KfEasing(KfInterpWith(KfBack, KfEaseIn), 0.2f) < 0.0f, "Back In: se va para atras al arrancar");
        TLE_SHOW(fabsf(KfEasing(KfBounce, 0.999f) - 1.0f) < 0.01f && KfEasing(KfBounce, 0.001f) < 0.05f, "Bounce (automatico = out): llega a 1");
        { bool over = false; for (int i = 1; i < 100; i++) if (KfEasing(KfElastic, i / 100.0f) > 1.0f) over = true;
          TLE_SHOW(over, "Elastic (automatico = out): oscila pasandose del final"); }
        TLE_SHOW(KfEasing(KfLinear, 0.3f) == 0.3f, "Linear sigue siendo una recta");
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 400);
        tl->Render();   // (las bandas -numeros, cuerpo- se calculan al dibujar)
        tl->BuildDopeRows(); tl->ChangeMode(true); tl->BuildDopeRows();
        int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
        if (rx < 0){ delete tl; err = "tlease: sin la curva posX"; return false; }
        AnimProperty* ap = tl->RowCurve(tl->dopeRows[(size_t)rx]);
        if (!ap || ap->keyframes.size() != 3){ delete tl; err = "tlease: la curva no tiene 3 claves"; return false; }
        // 2) E: el menu de interpolaciones, en tres grupos; Ctrl+E: el easing
        tl->event_key_down(W3dK_E, false);
        TLE_SHOW(OpenMenu && OpenMenu->items.size() == (size_t)KfInterpN && OpenMenu->items[KfSine]->lineUp
                && OpenMenu->items[KfBack]->lineUp, "E: Set Keyframe Interpolation (13, en 3 grupos)");
        if (OpenMenu){ OpenMenu->Close(); OpenMenu = NULL; }
        LCtrlPressed = true; tl->event_key_down(W3dK_E, false); LCtrlPressed = false;
        TLE_SHOW(OpenMenu && OpenMenu->items.size() == 4, "Ctrl+E: Set Keyframe Easing Type (4)");
        if (OpenMenu){ OpenMenu->Close(); OpenMenu = NULL; }
        // la primera clave: Quadratic, y Ctrl+E Ease In -> a mitad del tramo 1..10 vale 10 * 0.25
        tl->DopeSelectNone(); tl->BoxApply(tl->x + (int)tl->FrameToX(1.0f) - 4, tl->y + (int)tl->ValueToY(0.0f) - 4,
                                              tl->x + (int)tl->FrameToX(1.0f) + 4, tl->y + (int)tl->ValueToY(0.0f) + 4, false, false);
        TLE_SHOW(TimelineSelectionCount() == 1, "caja VERDE alrededor de una clave: solo esa");
        tl->SetInterpolationSel(KfQuad); tl->SetEasingSel(KfEaseIn);
        TLE_SHOW(fabsf(ap->EvalF(5.5f, 0.0f) - 2.5f) < 0.01f, "la curva Quadratic Ease In corre (frame 5.5 = 2.5)");
        tl->SetEasingSel(KfEaseOut);
        TLE_SHOW(fabsf(ap->EvalF(5.5f, 0.0f) - 7.5f) < 0.01f, "Ctrl+E Ease Out la da vuelta (7.5)");
        tl->SetInterpolationSel(KfCubic);
        TLE_SHOW(KfInterpBase(ap->keyframes[0].Interpolation) == KfCubic && KfInterpEase(ap->keyframes[0].Interpolation) == KfEaseOut,
                "cambiar de curva conserva el easing");
        tl->SetInterpolationSel(KfLinear);
        // 3) la caja AZUL roza el tramo 1..10 (sin claves adentro) -> el tramo entero (2 claves)
        { const int px = tl->x + (int)tl->FrameToX(5.5f), py = tl->y + (int)tl->ValueToY(ap->EvalF(5.5f, 0.0f));
          tl->BoxApply(px - 3, py - 3, px + 3, py + 3, true, false);
          TLE_SHOW(TimelineSelectionCount() == 2, "caja AZUL que roza la linea: el tramo A-B");
          tl->BoxApply(px - 3, py - 3, px + 3, py + 3, false, false);
          TLE_SHOW(TimelineSelectionCount() == 0, "...la VERDE ahi no elige nada (no hay claves adentro)");
          // 4) click sobre la linea: el tramo
          TLE_SHOW(tl->CurveSegmentIn(px, py + 2, false) && TimelineSelectionCount() == 2, "click en la linea: el tramo A-B");
          // 5) un click en el cuerpo NO mueve el frame (arma la caja; soltar sin arrastrar deselecciona)
          CurrentFrame = 1; tl->lastMx = tl->x + (int)tl->FrameToX(15.0f); tl->lastMy = tl->y + tl->height - 4;
          tl->button_left(); TimelineBoxRelease(false, 0, 0, 0, 0, false, false); BoxSelectCancel();
          TLE_SHOW(CurrentFrame == 1, "click en el cuerpo: el frame NO cambia");
          TLE_SHOW(TimelineSelectionCount() == 0, "...y deselecciona");
          // en la banda de numeros si
          tl->lastMy = tl->y + tl->numY + 2; tl->button_left(); tl->mouse_button_up(1);
          TLE_SHOW(CurrentFrame == 15, "click en los numeros: va a ese frame");
          TLE_SHOW(tl->PlayheadIn(tl->x + (int)tl->FrameToX(15.0f) + 2, tl->y + tl->stripY + 20), "la linea del frame se agarra");
          CurrentFrame = 1; }
        // 6) CTRL arrastrando el handle de SALIDA de la clave 10: sigue la direccion con la que LLEGA la recta 1 -> 10
        { tl->DopeSelectAll();
          ap->keyframes[1].Interpolation = KfBezier; ap->keyframes[1].handleType = HAuto;
          float hx, hy; tl->HandlePos(ap, 1, true, hx, hy);
          tl->lastMx = tl->x + (int)hx; tl->lastMy = tl->y + (int)hy;
          tl->button_left();
          TLE_SHOW(tl->HandleDragging(), "se agarro el handle de salida");
          LCtrlPressed = true; leftMouseDown = true;
          dx = 0; dy = 0; tl->event_mouse_motion(tl->lastMx, tl->lastMy);           // (el primero no cuenta)
          dx = 40; dy = 25; tl->event_mouse_motion(tl->lastMx + 40, tl->lastMy + 25);
          LCtrlPressed = false; leftMouseDown = false; tl->mouse_button_up(1); dx = dy = 0;
          const keyFrame& k = ap->keyframes[1];
          const float pend = k.outDF > 1e-5f ? k.outDV / k.outDF : 0.0f;
          printf("      [tlease] handle: dF=%.3f dV=%.3f pendiente=%.3f (la recta que llega: %.3f)\n", k.outDF, k.outDV, pend, 10.0f / 9.0f);
          TLE_SHOW(fabsf(pend - 10.0f / 9.0f) < 0.02f, "Ctrl: el handle sigue la recta que llegaba"); }
        // 7) el modo en el menu View; el reloj
        tl->ChangeMode(false); TLE_SHOW(tl->mode == Timeline::TL_MODE_DOPE, "menu View: Dope Sheet");
        #undef TLE_SHOW
        delete tl;
        if (!ok) { err = "tlease: el timeline no se comporta como se pidio"; return false; }
        return true;
    }
    // tleasebez: las claves que inserta el USUARIO salen bezier con handles PLANOS (ease in/out); Ease In / Out /
    // In and Out tambien en una bezier comun (con los handles del tramo); y el 3D se re-aplica al editar la curva en
    // el MISMO frame. Escena: posX 0 / 10 / 0 en los frames 1 / 10 / 20 (keychan)
    if (cmd == "tleasebez") {
        extern void ApplyAnimationObjects();
        bool ok = true;
        #define TLB_SHOW(cond, that) do { const bool _c = (cond); printf("      [tleasebez] %-58s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Object* o = ActiveObj; if (!o) { err = "tleasebez: sin objeto activo"; return false; }
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 400);
        tl->Render(); tl->ChangeMode(true); tl->BuildDopeRows();
        int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
        AnimProperty* ap = rx >= 0 ? tl->RowCurve(tl->dopeRows[(size_t)rx]) : NULL;
        if (!ap || ap->keyframes.size() != 3){ delete tl; err = "tleasebez: la curva posX no tiene 3 claves"; return false; }
        float dF, dV;
        TLB_SHOW(ap->keyframes[0].Interpolation == KfBezier && ap->keyframes[1].handleType == HPlane, "clave nueva: bezier con handles planos");
        ap->EffectiveHandle(0, true, dF, dV);
        TLB_SHOW(fabsf(dF - 3.0f) < 1e-4f && dV == 0.0f, "handle plano: horizontal, un tercio del tramo");
        TLB_SHOW(fabsf(ap->EvalF(5.5f, 0.0f) - 5.0f) < 0.01f, "ease in/out: la mitad en el medio del tramo");
        TLB_SHOW(ap->EvalF(2.0f, 0.0f) < 10.0f / 9.0f * 0.5f, "...y arranca despacio (menos que la recta)");
        // Ease In en la primera: sale plano, llega derecho
        tl->DopeSelectNone(); tl->BoxApply(tl->x + (int)tl->FrameToX(1.0f) - 4, tl->y + (int)tl->ValueToY(0.0f) - 4,
                                              tl->x + (int)tl->FrameToX(1.0f) + 4, tl->y + (int)tl->ValueToY(0.0f) + 4, false, false);
        CurrentFrame = 5; ApplyAnimationObjects();
        const float before = o->pos.x;
        tl->SetEasingSel(KfEaseIn);
        const keyFrame& a = ap->keyframes[0]; const keyFrame& b = ap->keyframes[1];
        TLB_SHOW(a.outDV == 0.0f && fabsf(b.inDV + 10.0f / 3.0f) < 1e-3f, "Ease In: sale plano y llega apuntando a la anterior");
        ap->EffectiveHandle(1, true, dF, dV);
        TLB_SHOW(fabsf(dF - 10.0f / 3.0f) < 1e-3f && dV == 0.0f, "...el otro lado de la clave 10 no cambio");
        ApplyAnimationObjects();
        printf("      [tleasebez] frame 5: antes %.4f despues %.4f (curva %.4f)\n", before, o->pos.x, ap->EvalF(5.0f, 0.0f));
        TLB_SHOW(fabsf(o->pos.x - before) > 0.01f && fabsf(o->pos.x - ap->EvalF(5.0f, 0.0f)) < 1e-3f, "el 3D se actualiza en el MISMO frame");
        tl->SetEasingSel(KfEaseOut);
        TLB_SHOW(fabsf(ap->keyframes[0].outDV - 10.0f / 3.0f) < 1e-3f && ap->keyframes[1].inDV == 0.0f, "Ease Out: sale derecho y llega plano");
        tl->SetEasingSel(KfEaseInOut);
        TLB_SHOW(ap->keyframes[0].outDV == 0.0f && ap->keyframes[1].inDV == 0.0f, "Ease In and Out: los dos planos");
        CurrentFrame = 1;
        #undef TLB_SHOW
        delete tl;
        if (!ok) { err = "tleasebez: el ease de las bezier no se comporta como se pidio"; return false; }
        return true;
    }
    // tleaseforma: de una curva de easing (Sine...Circ, Back; In / Out / In and Out) a BEZIER comun la forma se
    // CONSERVA (los handles quedan en la bezier que mas se le parece); Bounce y Elastic no entran en una bezier y
    // quedan con handles automaticos. El tramo de al lado no cambia. Escena: la de tleasebez (0 / 10 / 0)
    if (cmd == "tleaseshape") {
        bool ok = true;
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 400);
        tl->Render(); tl->ChangeMode(true); tl->BuildDopeRows();
        int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
        AnimProperty* ap = rx >= 0 ? tl->RowCurve(tl->dopeRows[(size_t)rx]) : NULL;
        if (!ap || ap->keyframes.size() != 3){ delete tl; err = "tleaseshape: la curva posX no tiene 3 claves"; return false; }
        // (antes) ENFOCAR con keyframes elegidos: aparece la barra de herramientas de abajo y la curva tiene que
        // quedar ARRIBA de ella (el encuadre no la tenia en cuenta: el fondo de la curva quedaba tapado)
        { tl->DopeSelectAll(); tl->CurveFrameSelected();
          const int tbH = (!tl->ToolButtons.empty() && tl->ToolbarVisible()) ? tl->ToolbarHeight() : 0;
          const float yArr = tl->ValueToY(10.0f), yBottom = tl->ValueToY(0.0f), floor = (float)(tl->height - tbH);
          const float margin = (float)GlobalScale * 12.0f;
          const bool good = tbH > 0 && fabsf(yArr - ((float)tl->stripY + margin)) < 1.5f && fabsf(yBottom - (floor - margin)) < 1.5f;
          printf("      [tleaseforma] enfocar con la barra de abajo (alto %d): y(10)=%.1f y(0)=%.1f, visible %d..%.0f %s\n",
                 tbH, yArr, yBottom, tl->stripY, floor, good ? "OK" : "MAL");
          if (!good) ok = false; }
        tl->DopeSelectNone(); tl->BoxApply(tl->x + (int)tl->FrameToX(1.0f) - 4, tl->y + (int)tl->ValueToY(0.0f) - 4,
                                              tl->x + (int)tl->FrameToX(1.0f) + 4, tl->y + (int)tl->ValueToY(0.0f) + 4, false, false);
        static const char* name[] = { "Sine", "Quad", "Cubic", "Quart", "Quint", "Expo", "Circ", "Back", "Bounce", "Elastic" };
        static const char* nameE[] = { "In", "Out", "In-Out" };
        // con TODO elegido (lo normal: Ctrl+A y elegir la curva) los DOS tramos de easing conservan su forma; la
        // ultima clave (sin tramo propio) no pisa la entrada del tramo anterior
        for (int base = KfSine; base <= KfBack; base++){
            for (int j = 0; j < 3; j++){ ap->keyframes[j].handleType = HPlane; ap->keyframes[j].Interpolation = KfInterpWith(base, KfEaseAuto); }
            float orig[77];
            for (int s = 0; s <= 76; s++) orig[s] = ap->EvalF(1.0f + 0.25f * s, 0.0f);
            tl->DopeSelectAll(); tl->SetInterpolationSel(KfBezier);
            float maxErr = 0.0f;
            for (int s = 0; s <= 76; s++){ const float d = fabsf(ap->EvalF(1.0f + 0.25f * s, 0.0f) - orig[s]); if (d > maxErr) maxErr = d; }
            const bool good = maxErr < 0.25f && KfInterpBase(ap->keyframes[1].Interpolation) == KfBezier;
            printf("      [tleaseforma] TODO elegido, %-7s -> bezier: error max %.3f en los dos tramos %s\n", name[base - KfSine], maxErr, good ? "OK" : "MAL");
            if (!good) ok = false;
        }
        tl->DopeSelectNone(); tl->BoxApply(tl->x + (int)tl->FrameToX(1.0f) - 4, tl->y + (int)tl->ValueToY(0.0f) - 4,
                                              tl->x + (int)tl->FrameToX(1.0f) + 4, tl->y + (int)tl->ValueToY(0.0f) + 4, false, false);
        for (int base = KfSine; base < KfInterpN; base++){
            for (int e = KfEaseIn; e <= KfEaseInOut; e++){
                for (int j = 0; j < 3; j++){ ap->keyframes[j].handleType = HPlane; ap->keyframes[j].Interpolation = KfBezier; }
                ap->keyframes[0].Interpolation = KfInterpWith(base, e);
                float orig[37], neighbor[11];
                for (int s = 0; s <= 36; s++) orig[s] = ap->EvalF(1.0f + 0.25f * s, 0.0f);
                for (int s = 0; s <= 10; s++) neighbor[s] = ap->EvalF(10.0f + s, 0.0f);
                tl->SetInterpolationSel(KfBezier);
                float maxErr = 0.0f, maxVec = 0.0f;
                for (int s = 0; s <= 36; s++){ const float d = fabsf(ap->EvalF(1.0f + 0.25f * s, 0.0f) - orig[s]); if (d > maxErr) maxErr = d; }
                for (int s = 0; s <= 10; s++){ const float d = fabsf(ap->EvalF(10.0f + s, 0.0f) - neighbor[s]); if (d > maxVec) maxVec = d; }
                const bool isBez = KfInterpBase(ap->keyframes[0].Interpolation) == KfBezier;
                bool good;
                if (base == KfBounce || base == KfElastic)
                    good = isBez && ap->keyframes[0].handleType == HAuto;          // no entran: automaticos
                else
                    good = isBez && ap->keyframes[0].handleType == HFree && maxErr < 0.25f && maxVec < 1e-3f;   // < 2.5% del tramo (10)
                printf("      [tleaseforma] %-7s %-6s -> bezier: error max %.3f (de 10) | tramo vecino %.4f %s\n",
                       name[base - KfSine], nameE[e - 1], maxErr, maxVec, good ? "OK" : "MAL");
                if (!good) ok = false;
            }
        }
        delete tl;
        if (!ok) { err = "tleaseshape: pasar a bezier no conserva la forma de la curva"; return false; }
        return true;
    }
    // tlarrastre: agarrar un keyframe y arrastrarlo (click + mover + soltar) TRES veces seguidas, en CURVAS y en el
    // DOPE SHEET: cada vez se tiene que mover (reporte: "el primer click no arrastra, el segundo si, el tercero no").
    // Escena: posX con claves en los frames 1 / 10 / 20 (keychan)
    if (cmd == "tldrag") {
        extern bool leftMouseDown; extern int dx, dy;
        bool ok = true;
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 400);
        tl->Render();
        for (int curves = 1; curves >= 0; curves--){
            tl->ChangeMode(curves != 0); tl->BuildDopeRows(); tl->Render(); tl->DopeSelectNone();
            int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
            AnimProperty* ap = rx >= 0 ? tl->RowCurve(tl->dopeRows[(size_t)rx]) : NULL;
            if (!ap || ap->keyframes.size() != 3){ delete tl; err = "tldrag: la curva posX no tiene 3 claves"; return false; }
            for (int time = 1; time <= 3; time++){
                tl->BuildDopeRows(); tl->Render();
                const int f0 = ap->keyframes[1].frame;
                int px = tl->x + (int)tl->FrameToX((float)f0);
                int py = curves ? tl->y + (int)tl->ValueToY(ap->keyframes[1].value)
                                : tl->y + tl->stripY + rx * tl->rowH + tl->PosY + tl->rowH / 2;
                tl->event_mouse_motion(px, py); tl->lastMx = px; tl->lastMy = py;
                leftMouseDown = true; tl->button_left();
                const int step = (curves ? 1 : -1) * (int)(tl->pxPerFrame * 3.0f + 0.5f);   // 3 frames: curvas a la derecha, dope a la izquierda
                for (int k = 1; k <= 4; k++){ dx = step / 4; dy = 0; tl->event_mouse_motion(px + step * k / 4, py); }
                leftMouseDown = false; dx = dy = 0; tl->mouse_button_up(1);
                if (BoxSelectActive()){ extern void TimelineBoxRelease(bool, int, int, int, int, bool, bool); TimelineBoxRelease(false, 0, 0, 0, 0, false, false); BoxSelectCancel(); }
                const int f1 = ap->keyframes[1].frame;
                const bool didMove = f1 == f0 + (curves ? 3 : -3);   // EXACTO: el keyframe sigue al mouse
                printf("      [tlarrastre] %s vez %d: frame %d -> %d %s\n", curves ? "curves" : "dope  ", time, f0, f1, didMove ? "OK" : "MAL (no arrastro)");
                if (!didMove) ok = false;
            }
        }
        delete tl;
        if (!ok){ err = "tldrag: agarrar y arrastrar un keyframe no anda siempre"; return false; }
        return true;
    }
    // tltoolbar: la TOOLBAR de abajo del timeline (interpolacion | handles | ease, estilo Inkscape) y el reloj con
    // el frame actual. Escena: posX con claves en 1 / 10 / 20 (keychan: bezier con handles planos)
    if (cmd == "tltoolbar") {
        extern PopupMenu* OpenMenu; extern bool TimePopupOpen();
        bool ok = true;
        #define TLT_SHOW(cond, that) do { const bool _c = (cond); printf("      [tltoolbar] %-58s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(2400, 400);   // (ancha: que entren los 23 iconos sin scrollear)
        tl->ChangeMode(true); tl->BuildDopeRows(); tl->Render();
        int rx = -1; for (size_t i = 0; i < tl->dopeRows.size(); i++) if (tl->dopeRows[i].propId == AnimPosition && tl->dopeRows[i].compId == AnimX) rx = (int)i;
        AnimProperty* ap = rx >= 0 ? tl->RowCurve(tl->dopeRows[(size_t)rx]) : NULL;
        if (!ap || ap->keyframes.size() != 3){ delete tl; err = "tltoolbar: la curva posX no tiene 3 claves"; return false; }
        struct B { static Button* Role(Timeline* t, int role){ for (size_t i = 0; i < t->ToolButtons.size(); i++) if (t->ToolButtons[i]->role == role) return t->ToolButtons[i]; return NULL; }
                   static int Visible(Timeline* t){ int n = 0; for (size_t i = 0; i < t->ToolButtons.size(); i++) if (t->ToolButtons[i]->visible) n++; return n; }
                   static int Groups(Timeline* t){ int n = 0; for (size_t i = 0; i < t->ToolButtons.size(); i++) if (t->ToolButtons[i]->visible && t->ToolButtons[i]->separator) n++; return n; } };
        tl->DopeSelectNone();
        TLT_SHOW(!tl->ToolbarVisible(), "sin keyframes elegidos (con el mouse): no hay toolbar");
        // UNA clave: interpolacion + handles (sin tramo no hay ease)
        { const int ky = tl->y + (int)tl->ValueToY(ap->EvalF(10.0f, 0.0f));
          tl->BoxApply(tl->x + (int)tl->FrameToX(10.0f) - 4, ky - 4, tl->x + (int)tl->FrameToX(10.0f) + 4, ky + 4, false, false); }
        tl->ToolbarSync();
        TLT_SHOW(tl->ToolbarVisible() && B::Visible(tl) == 21 && B::Groups(tl) == 4, "una clave: deshacer/rehacer + curvas (3|7|3) | handles (21 iconos, 4 grupos)");
        TLT_SHOW(B::Role(tl, 400 + KfBezier)->tint && B::Role(tl, 420 + HPlane)->tint && !B::Role(tl, 420 + HAuto)->tint
                && !B::Role(tl, 400 + KfBounce)->tint,
                "lo que tiene la clave queda en verde (Bezier, Flat)");
        bool helps = true; for (size_t i = 0; i < tl->ToolButtons.size(); i++) if (tl->ToolButtons[i]->help.empty()) helps = false;
        { tl->ToolbarUpdate(); Button* bh = B::Role(tl, 420 + HAuto);
          tl->BarHover(bh->sx + 2, bh->sy + 2); const bool h1 = bh->hover;
          tl->ToolbarUpdate(); const bool h2 = bh->hover;   // (el layout de la toolbar no se lo borra)
          tl->BarHover(-500, -500);
          TLT_SHOW(h1 && h2 && !bh->hover, "pasar el mouse por un icono lo ilumina (y el cartelito lo ve)"); }
        TLT_SHOW(helps, "todos los iconos tienen su cartelito");
        bool icons = true; for (size_t i = 0; i < tl->ToolButtons.size(); i++){ const int ic = tl->ToolButtons[i]->icon;
            if (!tl->ToolButtons[i]->text.empty()) continue;   // (el Shift es un texto, como el del 3D)
            if (ic < 0 || ic >= (int)IconsUV.size() || !IconsUV[(size_t)ic]) icons = false; }
        TLT_SHOW(icons, "los iconos (los 6 de handles nuevos) estan en el atlas");
        // un click en el boton (el camino real: ToolbarClick por su rect)
        tl->ToolbarUpdate();
        { Button* bf = B::Role(tl, 420 + HFree); tl->ToolbarClick(bf->sx + bf->width / 2, bf->sy + bf->height / 2); }
        TLT_SHOW(ap->keyframes[1].handleType == HFree, "click en Free: la clave pasa a handles libres");
        { Button* bl = B::Role(tl, 400 + KfLinear); tl->ToolbarClick(bl->sx + bl->width / 2, bl->sy + bl->height / 2); }
        TLT_SHOW(KfInterpBase(ap->keyframes[1].Interpolation) == KfLinear, "click en Linear: el tramo que sale es recto");
        { Button* bb = B::Role(tl, 400 + KfBounce); tl->ToolbarClick(bb->sx + bb->width / 2, bb->sy + bb->height / 2); }
        TLT_SHOW(KfInterpBase(ap->keyframes[1].Interpolation) == KfBounce, "click en Bounce: el tramo rebota");
        tl->ToolbarSync();
        TLT_SHOW(B::Role(tl, 400 + KfBounce)->tint == TbGreenBg() && B::Role(tl, 400 + KfBounce)->textColor && !B::Role(tl, 400 + KfLinear)->tint,
                "el activo: fondo verde oscuro + icono verde (como el proportional)");
        // un TRAMO (sus dos puntas): aparece el grupo del ease
        tl->SetInterpolationSel(KfBezier);
        tl->DopeSelectAll(); tl->ToolbarSync();
        TLT_SHOW(B::Visible(tl) == 25 && B::Groups(tl) == 5, "un tramo elegido: + ease (25 iconos, 5 grupos)");
        { tl->ToolbarUpdate(); Button* be = B::Role(tl, 440 + KfEaseIn); tl->ToolbarClick(be->sx + be->width / 2, be->sy + be->height / 2); }
        TLT_SHOW(ap->keyframes[0].outDV == 0.0f && ap->keyframes[1].inDV != 0.0f, "click en Ease In: sale plano del primero");
        // el RELOJ: el frame actual arriba de todo
        CurrentFrame = 7; tl->btnTime->visible = true; tl->btnTime->sx = 5000; tl->btnTime->sy = 5000; tl->btnTime->width = 20; tl->btnTime->height = 20;
        tl->ClickBarButton(5010, 5010);   // (lejos de los botones que ya ubico el Render)
        TLT_SHOW(TimePopupOpen() && PopUpActive && ((TimePopup*)PopUpActive)->group->properties.size() == 4
                && *((PropFloat*)((TimePopup*)PopUpActive)->group->properties[0])->value == 7.0f, "el reloj: Current Frame (7) / Start / End / FPS");
        if (PopUpActive){ PopUpActive->Close(); PopUpActive = NULL; }
        CurrentFrame = 1;
        #undef TLT_SHOW
        delete tl;
        if (!ok){ err = "tltoolbar: la toolbar del timeline no se comporta como se pidio"; return false; }
        return true;
    }
    // curvasedicion <fase>: lo que se pidio para editar curvas (2026-11-14). fase "armar" (curva posX con 3 claves en
    // los frames 1, 10 y 20):
    //   - los MODIFICADORES DE CURVA (Cycles / Noise / Stepped / Smooth, influencia y rango): la matematica, Ctrl+Z, y
    //     deja uno puesto para la fase "leida" (despues de guardar y reabrir, sigue)
    //   - los HANDLES: Vista > Mostrar handles, le ganan al gizmo, el dedo los edita en vez de mover la vista, y
    //     escalar en Y los aplasta (uno y varios keyframes)
    //   - la tarjeta "ajustar la ultima operacion" del timeline: re-hacer con otro valor y cancelar
    //   - la SELECCION MULTIPLE: el valor tipeado va a todos; las tarjetas Curva / Keyframes dicen cuantos
    if (cmd == "curvesedit") {
        extern bool leftMouseDown; extern int CurrentFrame; extern bool g_tlShowHandles; extern bool g_transformRedoAuto;
        extern void UndoUndo(); extern void UndoRedo();
        std::string phase; ss >> phase;
        bool ok = true;
        #define CE_SHOW(cond, that) do { const bool _c = (cond); printf("      [curvasedicion] %-66s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Object* o = ActiveObj;
        if (phase == "read" || !o)
            for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj){ o = AnimationObjects[i].obj; break; }
        if (!o){ err = "curvesedit: sin objeto animado"; return false; }
        AnimProperty* pa = NULL;
        for (size_t i = 0; i < AnimationObjects.size(); i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q = 0; q < AnimationObjects[i].Properties.size(); q++){ AnimProperty& p = AnimationObjects[i].Properties[q];
                if (p.Property == AnimPosition && p.component == AnimX) pa = &p; } }
        if (!pa || pa->keyframes.size() != 3){ err = "curvesedit: la curva posX no tiene 3 claves"; return false; }
        if (phase == "read"){
            CE_SHOW(pa->mods.size() == 2 && pa->mods[0].type == KfModStep && pa->mods[1].type == KfModNoise,
                   "guardar y reabrir: siguen los dos modificadores (Stepped y Noise)");
            CE_SHOW(pa->mods.size() == 2 && fabsf(pa->mods[0].step - 4.0f) < 1e-5f && !pa->mods[1].active && fabsf(pa->mods[1].force - 2.5f) < 1e-5f,
                   "...con sus valores (paso 4; ruido apagado, fuerza 2.5)");
            CE_SHOW(fabsf(pa->EvalF(7.0f, 0.0f) - pa->EvalNoMods(4.0f, 0.0f)) < 1e-4f, "...y la curva escalonada de a 4 (el 7 vale lo del 4)");
            if (!ok){ err = "curvesedit: los modificadores no sobreviven al guardado"; return false; }
            return true;
        }
        // ===== 1) MODIFICADORES: la matematica, sobre una curva aparte (0,0) -> (10,10) lineal =====
        { AnimProperty c; c.Property = AnimPosition; c.component = AnimX;
          SetKeyCurve(c, 0, 0.0f); SetKeyCurve(c, 10, 10.0f);
          for (size_t i = 0; i < c.keyframes.size(); i++) c.keyframes[i].Interpolation = KfLinear;
          KfModifier m(KfModStep); m.step = 5.0f; c.mods.push_back(m);
          CE_SHOW(fabsf(c.EvalF(7.0f, 0.0f) - 5.0f) < 1e-4f && fabsf(c.EvalF(4.0f, 0.0f) - 0.0f) < 1e-4f, "Stepped de a 5: el 7 vale 5, el 4 vale 0");
          c.mods[0].useInfluence = true; c.mods[0].influence = 0.5f;
          CE_SHOW(fabsf(c.EvalF(7.0f, 0.0f) - 6.0f) < 1e-4f, "...con influencia 0.5: a mitad de camino (6)");
          c.mods[0].useInfluence = false; c.mods[0].useRange = true; c.mods[0].startRange = 0.0f; c.mods[0].endRange = 6.0f;
          CE_SHOW(fabsf(c.EvalF(7.0f, 0.0f) - 7.0f) < 1e-4f && fabsf(c.EvalF(4.0f, 0.0f)) < 1e-4f, "...con el rango 0-6: afuera del rango no actua");
          c.mods[0] = KfModifier(KfModCycles);   // Repeat Motion antes y despues
          CE_SHOW(fabsf(c.EvalF(12.0f, 0.0f) - 2.0f) < 1e-4f && fabsf(c.EvalF(-3.0f, 0.0f) - 7.0f) < 1e-4f, "Cycles Repeat Motion: 12 = 2, -3 = 7");
          c.mods[0].afterMode = KfCyclesOffset;
          CE_SHOW(fabsf(c.EvalF(12.0f, 0.0f) - 12.0f) < 1e-4f, "Cycles Repeat with Offset: 12 = 12");
          c.mods[0].afterMode = KfCyclesMirror;
          CE_SHOW(fabsf(c.EvalF(12.0f, 0.0f) - 8.0f) < 1e-4f, "Cycles Repeat Mirrored: la vuelta va al reves (12 = 8)");
          c.mods[0].afterMode = KfCyclesRepeats; c.mods[0].afterCount = 1.0f;
          CE_SHOW(fabsf(c.EvalF(12.0f, 0.0f) - 2.0f) < 1e-4f && fabsf(c.EvalF(25.0f, 0.0f) - 10.0f) < 1e-4f, "Cycles Count 1: una vuelta y se queda (25 = 10)");
          c.mods[0] = KfModifier(KfModNoise); c.mods[0].force = 2.0f;
          const float r1 = c.EvalF(3.3f, 0.0f), r2 = c.EvalF(3.3f, 0.0f);
          bool varies = false; for (int f = 0; f < 10; f++) if (fabsf(c.EvalF((float)f + 0.37f, 0.0f) - ((float)f + 0.37f)) > 1e-3f) varies = true;
          CE_SHOW(r1 == r2 && varies, "Noise: mueve la curva y es siempre el mismo (determinista)");
          c.mods[0].force = 0.0f;
          CE_SHOW(fabsf(c.EvalF(3.3f, 0.0f) - 3.3f) < 1e-4f, "Noise con fuerza 0: la curva tal cual");
          c.mods[0].active = false; c.mods[0].force = 5.0f;
          CE_SHOW(fabsf(c.EvalF(3.3f, 0.0f) - 3.3f) < 1e-4f, "un modificador APAGADO no hace nada");
          c.mods[0] = KfModifier(KfModSmooth);
          for (size_t i = 0; i < c.keyframes.size(); i++) c.keyframes[i].Interpolation = KfConstant;   // un escalon en el 10
          const float sv = c.EvalF(10.0f, 0.0f);
          CE_SHOW(sv > 0.5f && sv < 9.5f, "Smooth: el escalon queda suavizado (el 10 entre 0 y 10)");
          // el formato: ida y vuelta por la lista de numeros
          KfModifier a(KfModNoise); a.force = 3.5f; a.depth = 2.0f; a.useRange = true; a.mixOut = 4.0f;
          float f[KfModifier::NFloats]; a.AFloats(f); KfModifier b; b.FromFloats(f, KfModifier::NFloats);
          CE_SHOW(a == b, "el formato de numeros va y vuelve igual"); }
        // ...en la curva de la escena: un paso de Ctrl+Z para agregar (como lo hace la tarjeta)
        { UndoKeyframesStart(); KfModifier m(KfModStep); m.step = 4.0f; pa->mods.push_back(m); UndoKeyframesConfirm();
          UndoUndo();
          CE_SHOW(pa->mods.empty(), "Ctrl+Z saca el modificador agregado");
          UndoRedo();
          CE_SHOW(pa->mods.size() == 1 && fabsf(pa->mods[0].step - 4.0f) < 1e-5f, "Ctrl+Y lo devuelve"); }
        // ===== 2) HANDLES =====
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(1200, 500);
        tl->ChangeMode(true); tl->BuildDopeRows(); tl->Render();
        tl->ViewApply(40.0f, -2.0f, 20.0f, 5.0f);
        const bool modsSaved = true; (void)modsSaved;
        std::vector<KfModifier> separateMods; separateMods.swap(pa->mods);   // (que la curva dibujada sea la de las claves)
        for (size_t i = 0; i < pa->keyframes.size(); i++){ pa->keyframes[i].Interpolation = KfBezier; pa->keyframes[i].handleType = HFree;
            pa->keyframes[i].inDF = -2.0f; pa->keyframes[i].inDV = -1.0f; pa->keyframes[i].outDF = 2.0f; pa->keyframes[i].outDV = 1.0f; }
        // elegir SOLO la del medio (frame 10)
        tl->DopeSelectNone();
        { const float kx = tl->FrameToX(10.0f), ky = tl->ValueToY(pa->keyframes[1].value);
          tl->event_mouse_motion(tl->x + (int)kx, tl->y + (int)ky); leftMouseDown = true; tl->button_left(); leftMouseDown = false; tl->mouse_button_up(1); }
        tl->Render();
        float hx = 0, hy = 0; tl->HandlePos(pa, 1, true, hx, hy);
        g_tlShowHandles = true;
        CE_SHOW(tl->HandleUnder(tl->x + (int)hx, tl->y + (int)hy, false), "el handle de la clave elegida esta a la vista");
        CE_SHOW(!tl->DragMovesView(tl->x + (int)hx, tl->y + (int)hy), "con el dedo sobre un handle, arrastrar lo edita (no mueve la vista)");
        g_tlShowHandles = false;
        CE_SHOW(!tl->HandleUnder(tl->x + (int)hx, tl->y + (int)hy, false), "Vista > Mostrar handles apagado: no se ven ni se agarran");
        // el BORDE del panel izquierdo con el dedo: lo agarra (ni scrollea el panel ni mueve la vista)
        if (tl->panelW > 0){
            const int bx = tl->x + tl->panelW, by = tl->y + tl->height / 2;
            CE_SHOW(!tl->PanelIn(bx - 1, by) && !tl->DragMovesView(bx + 1, by), "el borde del panel: el dedo lo agarra (no scrollea ni mueve la vista)");
        }
        g_tlShowHandles = true;
        // el handle encima de la flecha X del gizmo: gana el handle
        { const bool gizPrev = g_gizmoOn; g_gizmoOn = true; Gizmo2DSetMode(0); tl->Render();
          float gx = 0, gy = 0;
          if (Gizmo2DHandleInScreen(tl, Gizmo2DAxisX, gx, gy)){
              const float kx = tl->FrameToX(10.0f), ky = tl->ValueToY(pa->keyframes[1].value);
              pa->keyframes[1].outDF = (gx - kx) / tl->pxPerFrame; pa->keyframes[1].outDV = -(gy - ky) / tl->pxPerUnit;
              tl->Render();
              tl->event_mouse_motion(tl->x + (int)gx, tl->y + (int)gy); leftMouseDown = true; tl->button_left();
              const bool handle = tl->HandleDragging() && !Gizmo2DDragging();
              tl->event_mouse_motion(tl->x + (int)gx + 30, tl->y + (int)gy - 20);
              leftMouseDown = false; tl->mouse_button_up(1);
              CE_SHOW(handle, "un handle debajo de la flecha del gizmo: lo agarra el handle");
          } else CE_SHOW(false, "el gizmo esta a la vista");
          g_gizmoOn = gizPrev; }
        // ESCALAR en Y a cero UNA clave: sus dos handles se aplastan (no cambia el tiempo)
        { keyFrame& k = pa->keyframes[1]; k.handleType = HFree; k.inDF = -2.0f; k.inDV = -1.5f; k.outDF = 2.0f; k.outDV = 1.5f;
          tl->DopeMoveStart(Timeline::DOPE_ESC); tl->DopeCycleAxis(Timeline::DOPE_AXIS_Y); NumInputChar('0'); tl->DopeMoveConfirm();
          const keyFrame& r = pa->keyframes[1];
          CE_SHOW(fabsf(r.inDV) < 1e-4f && fabsf(r.outDV) < 1e-4f && fabsf(r.outDF - 2.0f) < 1e-3f && fabsf(r.inDF + 2.0f) < 1e-3f,
                 "escalar en Y a 0 una clave: los handles quedan planos (el tiempo igual)"); }
        // ...y VARIAS: las claves van al valor del pivote y todos los handles planos
        { for (size_t i = 0; i < pa->keyframes.size(); i++){ pa->keyframes[i].handleType = HFree; pa->keyframes[i].inDV = -1.0f; pa->keyframes[i].outDV = 1.0f; }
          tl->DopeSelectAll(); tl->DopeSetPivot(0);
          tl->DopeMoveStart(Timeline::DOPE_ESC); tl->DopeCycleAxis(Timeline::DOPE_AXIS_Y); NumInputChar('0'); tl->DopeMoveConfirm();
          bool planes = true; const float v0 = pa->keyframes[0].value;
          for (size_t i = 0; i < pa->keyframes.size(); i++){ const keyFrame& r = pa->keyframes[i];
              if (fabsf(r.inDV) > 1e-4f || fabsf(r.outDV) > 1e-4f || fabsf(r.value - v0) > 1e-4f) planes = false; }
          CE_SHOW(planes, "escalar en Y a 0 varias: la curva queda chata, handles incluidos");
          UndoUndo(); UndoUndo(); tl->DopeSelectAll(); }
        // ===== 3) LA TARJETA DE AJUSTAR (timeline) =====
        { const bool autoPrev = g_transformRedoAuto; g_transformRedoAuto = true;
          int f0[3]; for (int i = 0; i < 3; i++) f0[i] = pa->keyframes[(size_t)i].frame;
          tl->DopeSelectAll();
          tl->DopeMoveStart(Timeline::DOPE_MOV); tl->DopeCycleAxis(Timeline::DOPE_AXIS_X); NumInputChar('3'); tl->DopeMoveConfirm();
          CE_SHOW(TimelineRedoPanelOpen() && pa->keyframes[0].frame == f0[0] + 3, "mover 3 frames: aparece la tarjeta para ajustarlo");
          TimelineRedoSet(0, 5.0f);
          CE_SHOW(pa->keyframes[0].frame == f0[0] + 5 && pa->keyframes[2].frame == f0[2] + 5, "tarjeta: Frames = 5 -> las claves quedan corridas 5 (no 3+5)");
          TimelineRedoButton(false);
          CE_SHOW(!TimelineRedoPanelOpen() && pa->keyframes[0].frame == f0[0] && pa->keyframes[2].frame == f0[2], "Cancelar: vuelve todo como estaba");
          tl->DopeSelectAll();
          tl->DopeMoveStart(Timeline::DOPE_ESC); tl->DopeCycleAxis(Timeline::DOPE_AXIS_Y); NumInputChar('0'); tl->DopeMoveConfirm();
          TimelineRedoOp op; const bool has = TimelineRedoRead(op);
          CE_SHOW(has && op.mode == 2 && fabsf(op.escX - 1.0f) < 1e-5f && fabsf(op.escY) < 1e-5f, "escalar Y a 0: la tarjeta dice X 1 / Y 0");
          TimelineRedoSet(1, 1.0f);
          CE_SHOW(fabsf(pa->keyframes[1].value - 10.0f) < 1e-3f, "tarjeta: Y = 1 -> la curva vuelve a su altura");
          TimelineRedoButton(true);
          CE_SHOW(!TimelineRedoPanelOpen(), "Aceptar la cierra");
          UndoUndo();
          CE_SHOW(fabsf(pa->keyframes[1].value - 10.0f) < 1e-3f && pa->keyframes[0].frame == f0[0], "...y queda UN paso de deshacer");
          g_transformRedoAuto = autoPrev; }
        // ===== 4) SELECCION MULTIPLE =====
        { AnimProperty* py = NULL;
          for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj == o){
              AnimProperty& c = ListProperty(AnimationObjects[i].Properties, AnimPosition, AnimY);
              SetKeyCurve(c, 1, 3.0f); SetKeyCurve(c, 15, 4.0f); py = &c; }
          tl->BuildDopeRows(); tl->Render(); tl->DopeSelectAll();
          // (la curva X se re-busca: agregar la Y pudo mover el vector)
          for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj == o)
              for (size_t q = 0; q < AnimationObjects[i].Properties.size(); q++){ AnimProperty& p = AnimationObjects[i].Properties[q];
                  if (p.Property == AnimPosition && p.component == AnimX) pa = &p; if (p.Property == AnimPosition && p.component == AnimY) py = &p; }
          std::vector<AnimProperty*> cs; std::vector<std::string> ns; std::vector<int> ix;
          CE_SHOW(DopeCurvesPicked(cs, &ns, false) == 2 && DopeKeysPicked(cs, ix, false) == 5, "todo elegido: 2 curvas, 5 claves");
          DopeKeysSetValue(7.0f);
          bool seven = true; for (size_t i = 0; i < pa->keyframes.size(); i++) if (pa->keyframes[i].value != 7.0f) seven = false;
          for (size_t i = 0; i < py->keyframes.size(); i++) if (py->keyframes[i].value != 7.0f) seven = false;
          CE_SHOW(seven, "el valor tipeado va a TODAS las claves elegidas");
          UndoUndo();
          CE_SHOW(fabsf(pa->keyframes[1].value - 10.0f) < 1e-3f && fabsf(py->keyframes[0].value - 3.0f) < 1e-3f, "...en un solo paso de deshacer");
          DopeCurvesSetInterp(KfLinear);
          bool lin = true; for (size_t i = 0; i < py->keyframes.size(); i++) if (KfInterpBase(py->keyframes[i].Interpolation) != KfLinear) lin = false;
          CE_SHOW(lin, "la tarjeta Curva: la interpolacion va a todas las claves de las curvas");
          UndoUndo();
          ScriptProps();   // (el panel del layout: PropsActive se arma al interactuar)
          CE_SHOW(PropsActive != NULL, "hay un panel de propiedades");
          if (PropsActive){
              const int pPrev = PropsActive->activeTab;
              PropsActive->activeTab = 9; PropsActive->UpdateTabs();
              CE_SHOW(PropsActive->propCurve && PropsActive->propCurve->visible && PropsActive->propCurve->name.find('2') != std::string::npos,
                     "tarjeta Curva: dice que hay 2 curvas elegidas");
              CE_SHOW(PropsActive->propKeyframe && PropsActive->propKeyframe->visible && PropsActive->propKeyframe->name.find('5') != std::string::npos,
                     "tarjeta Keyframes: dice que hay 5 claves elegidas");
              // una sola curva elegida: la pestania de modificadores muestra SU pila
              tl->DopeSelectNone();
              { const float kx = tl->FrameToX(10.0f), ky = tl->ValueToY(pa->keyframes[1].value);
                tl->event_mouse_motion(tl->x + (int)kx, tl->y + (int)ky); leftMouseDown = true; tl->button_left(); leftMouseDown = false; tl->mouse_button_up(1); }
              PropsActive->activeTab = 4; PropsActive->UpdateTabs();
              CE_SHOW(PropsActive->activeTab == 4 && PropsActive->propCurveMods && PropsActive->propCurveMods->visible &&
                     PropsActive->propCurveMods->name.find("X") != std::string::npos, "pestania Modifiers: la tarjeta de la curva activa, con su nombre");
              PropsActive->activeTab = pPrev; PropsActive->UpdateTabs();
          }
          // sacar la Y (para que el guardado sea el de siempre)
          for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj == o)
              for (size_t q = AnimationObjects[i].Properties.size(); q-- > 0; )
                  if (AnimationObjects[i].Properties[q].Property == AnimPosition && AnimationObjects[i].Properties[q].component == AnimY)
                      AnimationObjects[i].Properties.erase(AnimationObjects[i].Properties.begin() + (long)q);
          for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj == o)
              for (size_t q = 0; q < AnimationObjects[i].Properties.size(); q++){ AnimProperty& p = AnimationObjects[i].Properties[q];
                  if (p.Property == AnimPosition && p.component == AnimX) pa = &p; } }
        // el TIMELINE dibuja la curva modificada (no los tramos entre claves)
        { tl->Render(); pa->mods.clear(); const int sin = tl->CurveStroke(pa, 1.0f);
          KfModifier m(KfModNoise); m.force = 3.0f; pa->mods.push_back(m);
          const int with = tl->CurveStroke(pa, 1.0f); pa->mods.clear();
          CE_SHOW(with > 0 && with != sin, "el timeline dibuja la curva con sus modificadores"); }
        { const bool autoPrev = g_transformRedoAuto;
          g_transformRedoAuto = true;
          tl->DopeSelectAll();
          tl->DopeMoveStart(Timeline::DOPE_MOV);
          tl->DopeCycleAxis(Timeline::DOPE_AXIS_X);
          NumInputChar('3');
          tl->DopeMoveConfirm();
          CE_SHOW(TimelineRedoPanelOpen() && TimelineRedoView() == tl, "la tarjeta queda abierta antes de cerrar su timeline");
          delete tl;
          CE_SHOW(!TimelineRedoPanelOpen() && !TimelineRedoView(), "cerrar el timeline descarta la tarjeta de ajuste");
          UndoUndo();
          g_transformRedoAuto = autoPrev; }
        // para la fase "leida": Stepped de a 4 + un Noise apagado con fuerza 2.5
        pa->mods.clear(); { KfModifier m(KfModStep); m.step = 4.0f; pa->mods.push_back(m); }
        { KfModifier m(KfModNoise); m.active = false; m.force = 2.5f; pa->mods.push_back(m); }
        (void)separateMods;
        #undef CE_SHOW
        if (!ok){ err = "curvesedit: la edicion de curvas no se comporta como se pidio"; return false; }
        return true;
    }
    // atajosacciones: las operaciones SIN tecla de fabrica (las de los menus) se pueden asignar y corren su accion; los
    // modos de la vista 3D son contextos aparte; la ventana separa viewport y contexto
    if (cmd == "shortcutsactions") {
        bool ok = true; std::string e2;
        #define AA_SHOW(cond, that) do { const bool _c = (cond); printf("      [atajosacciones] %-62s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        const int iw = W3dShortcutFind("3d.showWire");
        AA_SHOW(iw >= 0 && W3dShortcutCombos(iw).empty(), "Wireframe Preview esta en la lista, sin tecla de fabrica");
        W3dShortcutsSet(iw, "Ctrl+Shift+W");
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        Viewport3D* v3 = (Viewport3D*)VK::Find(rootViewport, 1);
        if (v3) v3->view = RenderType::Solid;
        W3dRunCommand("keyreal 3d Ctrl+Shift+W", e2);
        AA_SHOW(v3 && v3->view == RenderType::Wireframe, "Ctrl+Shift+W asignado: la vista 3D pasa a alambre");
        W3dShortcutsSet(iw, "");
        if (v3) v3->view = RenderType::Solid;
        { int c[6]; ViewportBase* before = viewPortActive; if (Viewport3DActive) viewPortActive = Viewport3DActive;
          const int n = W3dShortcutContexts(c);
          AA_SHOW(n >= 3 && c[0] == W3dATC_3D_OBJ && c[1] == W3dATC_3D && c[n - 1] == W3dATC_GLOBAL, "Modo Objeto: primero lo del modo, despues lo comun, al final lo global");
          viewPortActive = before; }
        AA_SHOW(W3dShortcutInfo(W3dShortcutFind("3d.extrude")).ctx == W3dATC_3D_EDIT && W3dShortcutInfo(W3dShortcutFind("3d.join")).ctx == W3dATC_3D_OBJ,
               "Extrude es de Modo Edicion y Join de Modo Objeto");
        extern void OpenShortcutsPopup(); OpenShortcutsPopup();
        ShortcutsPopup* ap = ShortcutsCurrentPopup();
        if (ap){
            ap->PickView(3);
            bool hasHandles = false; for (size_t k = 0; k < ap->rows.size(); k++) if (!strcmp(W3dShortcutInfo(ap->rows[k]).id, "tl.showHandles")) hasHandles = true;
            AA_SHOW(ap->ctx == W3dATC_TIMELINE && hasHandles, "window: Viewport = Timeline lista sus operaciones (Mostrar handles)");
            ap->PickContext(1);
            AA_SHOW(ap->ctx == W3dATC_XFORM, "...y el Contexto 'durante un transform' es otro desplegable");
            ap->OpenDropdown(0);
            AA_SHOW(ap->offset && ap->offset->open && ap->offset->items.size() == 8, "el desplegable de viewports tiene los 8");
            // ...y sale PEGADO a su boton (no en la esquina de la pantalla): justo abajo, adentro de la ventana
            if (ap->offset && ap->pView){ Button* b = ap->pView->button;
                AA_SHOW(b->sx >= ap->x && b->sy > ap->y && ap->offset->y >= b->sy + b->height - 2 * GlobalScale &&
                       ap->offset->y <= b->sy + b->height + 2 * GlobalScale && ap->offset->x + ap->offset->width >= b->sx + b->width - 2 * GlobalScale,
                       "el desplegable sale justo abajo de su boton"); }
            ap->offset->Close(); ap->OpenDropdown(1);
            if (ap->offset && ap->pContext){ Button* b = ap->pContext->button;
                AA_SHOW(ap->offset->open && b->sy > ap->pView->button->sy && ap->offset->y >= b->sy + b->height - 2 * GlobalScale &&
                       ap->offset->y <= b->sy + b->height + 2 * GlobalScale, "el de Contexto sale abajo de SU boton (el de abajo)"); }
            ap->Close(); PopUpActive = NULL;
        } else AA_SHOW(false, "la ventana abre");
        #undef AA_SHOW
        if (!ok){ err = "shortcutsactions: las operaciones sin tecla no se comportan como se pidio"; return false; }
        return true;
    }
    // tlciclos <fase>: REPETIR la curva antes del 1er keyframe / despues del ultimo = el modificador CICLOS. fase "armar":
    // la matematica, el Repetir VIEJO (el de los archivos de antes) pasa a Ciclos, el 3D; deja la curva posX con el
    // Repetir viejo (con offset despues) para guardarla como un archivo de antes. fase "leida": al reabrir es un Ciclos.
    if (cmd == "tlcycles") {
        extern void ApplyAnimationObjects();
        std::string phase; ss >> phase;
        bool ok = true;
        #define TLY_SHOW(cond, that) do { const bool _c = (cond); printf("      [tlciclos] %-60s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Object* o = ActiveObj;
        if (phase == "read" || !o)   // (reabierto: el objeto animado, sea cual sea su nombre en este idioma)
            for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj){ o = AnimationObjects[i].obj; break; }
        if (!o){ err = "tlcycles: sin objeto activo"; return false; }
        AnimProperty* pa = NULL;
        for (size_t i = 0; i < AnimationObjects.size(); i++){ if (AnimationObjects[i].obj != o) continue;
            for (size_t q = 0; q < AnimationObjects[i].Properties.size(); q++){ AnimProperty& p = AnimationObjects[i].Properties[q];
                if (p.Property == AnimPosition && p.component == AnimX) pa = &p; } }
        if (!pa || pa->keyframes.size() != 2){ err = "tlcycles: la curva posX no tiene 2 claves"; return false; }
        if (phase == "read"){
            // el archivo trae el Repetir VIEJO ("cd": con offset despues): al abrir queda como modificador Ciclos
            TLY_SHOW(pa->cyclePrev == KfCycleNo && pa->cycleAfter == KfCycleNo && pa->mods.size() == 1 && pa->mods[0].type == KfModCycles &&
                    pa->mods[0].prevMode == KfCyclesNo && pa->mods[0].afterMode == KfCyclesOffset,
                    "un archivo con el Repetir viejo abre con un modificador Ciclos (con offset despues)");
            TLY_SHOW(fabsf(pa->EvalF(30.0f, 0.0f) - 29.0f) < 1e-3f, "...y la curva sigue avanzando (frame 30 = 29)");
            if (!ok){ err = "tlcycles: el Repetir viejo no pasa a Ciclos al abrir"; return false; }
            return true;
        }
        // 1) la MATEMATICA del modificador Ciclos: claves (1, 0) y (11, 10), lineales: una vuelta = 10 frames, avanza 10
        for (size_t i = 0; i < pa->keyframes.size(); i++) pa->keyframes[i].Interpolation = KfLinear;
        pa->mods.clear();
        TLY_SHOW(fabsf(pa->EvalF(16.0f, 0.0f) - 10.0f) < 1e-4f, "sin modificador: despues del ultimo se queda (10)");
        KfModifier c(KfModCycles); c.prevMode = KfCyclesNo; c.afterMode = KfCyclesRepeats; pa->mods.push_back(c);
        TLY_SHOW(fabsf(pa->EvalF(16.0f, 0.0f) - 5.0f) < 1e-4f && fabsf(pa->EvalF(36.0f, 0.0f) - 5.0f) < 1e-4f, "Ciclos Repeat: la vuelta se repite igual (16 y 36 = 5)");
        pa->mods[0].afterMode = KfCyclesOffset;
        TLY_SHOW(fabsf(pa->EvalF(16.0f, 0.0f) - 15.0f) < 1e-4f && fabsf(pa->EvalF(36.0f, 0.0f) - 35.0f) < 1e-4f, "Ciclos with Offset: cada vuelta sigue donde termino (15, 35)");
        TLY_SHOW(fabsf(pa->EvalF(-4.0f, 0.0f) - 0.0f) < 1e-4f, "...antes del primero no se toco: se queda (0)");
        pa->mods[0].prevMode = KfCyclesOffset;
        TLY_SHOW(fabsf(pa->EvalF(-4.0f, 0.0f) + 5.0f) < 1e-4f, "with Offset ANTES: para atras baja (-4 = -5)");
        pa->mods[0].prevMode = KfCyclesRepeats;
        TLY_SHOW(fabsf(pa->EvalF(-4.0f, 0.0f) - 5.0f) < 1e-4f, "Repeat ANTES (-4 = 5)");
        TLY_SHOW(fabsf(pa->EvalF(6.0f, 0.0f) - 5.0f) < 1e-4f, "adentro del rango nada cambia (6 = 5)");
        // 2) el REPETIR VIEJO (lo que traen los archivos de antes) pasa a ser ese mismo modificador
        pa->mods.clear(); pa->cyclePrev = KfCycleRepeats; pa->cycleAfter = KfCycleOffset;
        const float v16 = pa->EvalF(16.0f, 0.0f), vm4 = pa->EvalF(-4.0f, 0.0f);
        pa->RepeatToModifier();
        TLY_SHOW(pa->cyclePrev == KfCycleNo && pa->cycleAfter == KfCycleNo && pa->mods.size() == 1 && pa->mods[0].type == KfModCycles,
                "el Repetir viejo queda como modificador Ciclos");
        TLY_SHOW(fabsf(pa->EvalF(16.0f, 0.0f) - v16) < 1e-4f && fabsf(pa->EvalF(-4.0f, 0.0f) - vm4) < 1e-4f, "...y la curva da lo mismo que antes");
        // 3) el 3D: en el frame 36 el objeto esta donde dice la curva repetida
        CurrentFrame = 36; ApplyAnimationObjects();
        TLY_SHOW(fabsf(o->pos.x - 35.0f) < 1e-3f, "el objeto sigue la repeticion en el 3D (frame 36: x = 35)");
        CurrentFrame = 1; ApplyAnimationObjects();
        // 4) para la fase "leida": un archivo como los de ANTES (el Repetir viejo: solo con offset despues)
        pa->mods.clear(); pa->cyclePrev = KfCycleNo; pa->cycleAfter = KfCycleOffset;
        #undef TLY_SHOW
        if (!ok){ err = "tlcycles: el modificador Repetir no se comporta como se pidio"; return false; }
        return true;
    }
    if (cmd == "tlclip") {
        extern bool LCtrlPressed; extern PopupMenu* OpenMenu;
        bool ok = true;
        #define TLC_SHOW(cond, that) do { const bool _c = (cond); printf("      [tlclip] %-60s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 300);
        tl->BuildDopeRows();
        struct C { static int Keys(Timeline* t){ t->BuildDopeRows(); int n = 0;
            for (size_t i = 0; i < t->dopeRows.size(); i++) if (t->dopeRows[i].propId >= 0) n += (int)t->dopeRows[i].keys.size(); return n; }
            static bool KeyIn(Timeline* t, int f){ for (size_t i = 0; i < t->dopeRows.size(); i++){ const Timeline::DopeRow& d = t->dopeRows[i];
                if (d.propId < 0) continue; for (size_t k = 0; k < d.keys.size(); k++) if (d.keys[k] == f) return true; } return false; } };
        { bool zIsY = false, yIsZ = false;
          for (size_t i = 0; i < tl->dopeRows.size(); i++){ const Timeline::DopeRow& d = tl->dopeRows[i];
            if (d.propId == AnimPosition && d.compId == AnimY && d.name == T("Z Location")) zIsY = true;   // (traducido)
            if (d.propId == AnimPosition && d.compId == AnimZ && d.name == T("Y Location")) yIsZ = true; }
          TLC_SHOW(zIsY, "la fila Z Location es pos.y (arriba, como Properties)");
          TLC_SHOW(yIsZ, "la fila Y Location es pos.z"); }
        const int n0 = C::Keys(tl);
        TLC_SHOW(n0 > 0, "hay keyframes");
        tl->DopeSelectAll();
        LCtrlPressed = true; tl->event_key_down(W3dK_C, false); LCtrlPressed = false;
        const int framePrev = CurrentFrame; CurrentFrame = 30;
        LCtrlPressed = true; tl->event_key_down(W3dK_V, false); LCtrlPressed = false;
        TLC_SHOW(C::Keys(tl) == n0 * 2, "Ctrl+C y Ctrl+V en el frame 30: los keyframes se duplican");
        TLC_SHOW(C::KeyIn(tl, 30), "...y lo pegado arranca en el frame actual");
        // pegar deja lo pegado AGARRADO (como el Duplicar): el mouse lo corre; Enter lo suelta ahi
        { extern bool DopeXformActive(); TLC_SHOW(DopeXformActive(), "Ctrl+V: lo pegado queda agarrado para moverlo");
          tl->DopeMoveConfirm(); }
        // Ctrl+X: lo pegado (queda elegido) se va
        LCtrlPressed = true; tl->event_key_down(W3dK_X, false); LCtrlPressed = false;
        TLC_SHOW(C::Keys(tl) == n0 && !C::KeyIn(tl, 30), "Ctrl+X corta lo elegido (lo recien pegado)");
        // el click derecho en el strip abre el menu; en el panel no
        TLC_SHOW(!tl->MenuContext(tl->x + 2, tl->y + tl->stripY + tl->rowH), "click derecho en el panel: sin menu");
        TLC_SHOW(tl->MenuContext(tl->x + tl->panelW + 40, tl->y + tl->stripY + tl->rowH) && OpenMenu, "click derecho en el strip: abre el menu");
        if (OpenMenu){ OpenMenu->Close(); OpenMenu = NULL; }
        // Ctrl+D: duplica y agarra (Esc lo deshace)
        tl->DopeSelectAll();
        LCtrlPressed = true; tl->event_key_down(W3dK_D, false); LCtrlPressed = false;
        TLC_SHOW(tl->DopeMoving(), "Ctrl+D duplica y agarra las copias");
        tl->DopeMoveConfirm();
        TLC_SHOW(C::Keys(tl) == n0 * 2, "...y quedan las copias");
        CurrentFrame = framePrev;
        #undef TLC_SHOW
        delete tl;
        if (!ok) { err = "tlclip: el portapapeles de keyframes no se comporta como se pidio"; return false; }
        return true;
    }
    if (cmd == "tlpanel") {
        extern bool leftMouseDown, middleMouseDown; extern int dx, dy;
        extern bool TimelineHasSelection();
        bool ok = true;
        #define TLP_SHOW(cond, that) do { const bool _c = (cond); printf("      [tlpanel] %-60s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        Timeline* tl = new Timeline(); tl->x = 0; tl->y = 0; tl->Resize(900, 300);
        tl->BuildDopeRows();
        if (tl->dopeRows.size() < 3){ printf("      [tlpanel] sin filas (keychan antes)\n"); delete tl; err = "tlpanel: sin filas"; return false; }
        // Ocultar desde Vista debe quitar tambien el resumen flotante, sin cambiar el plegado manual.
        for (int mode = Timeline::TL_MODE_DOPE; mode <= Timeline::TL_MODE_CURVES; ++mode) {
            tl->mode = mode;
            tl->BuildDopeRows();
            tl->DopeClickPanel(tl->x + marginGS + IconSizeGS / 2, tl->y + tl->stripY + tl->rowH / 2);
            tl->BuildDopeRows();
            int rx = 0, ry = 0, rw = 0, rh = 0;
            TLP_SHOW(tl->DopeRectFloating(rx, ry, rw, rh), "plegar Resumen a mano deja su boton flotante");
            const int mx = tl->x + rx + rw / 2, my = tl->y + ry + rh / 2;
            tl->OpenMenuView(100, 100);
            PopupMenu* menu = OpenMenu;
            int row = -1;
            if (menu) for (size_t i = 0; i < menu->items.size(); ++i)
                if (menu->items[i]->text == T("Show Panel")) { row = (int)i; break; }
            if (row < 0) { err = "tlpanel: falta Mostrar panel"; delete tl; return false; }
            menu->selectIndex = row;
            menu->Run(menu->Enter());
            tl->BuildDopeRows();
            TLP_SHOW(tl->panelW == 0 && !tl->DopeRectFloating(rx, ry, rw, rh) && !tl->DopeClickPanel(mx, my),
                     "ocultar panel desde Vista quita el resumen y su area de click");
            menu->selectIndex = row;
            menu->Run(menu->Enter());
            menu->Close();
            tl->BuildDopeRows();
            TLP_SHOW(tl->DopeRectFloating(rx, ry, rw, rh) && tl->DopeClickPanel(mx, my),
                     "volver a mostrar respeta el resumen plegado y permite desplegarlo");
            tl->BuildDopeRows();
            TLP_SHOW(tl->panelW > 0, "el resumen desplegado recupera el panel");
        }
        tl->mode = Timeline::TL_MODE_DOPE;
        tl->BuildDopeRows();
        const int rows0 = (int)tl->dopeRows.size();
        tl->panelWUser = 50 * GlobalScale; tl->BuildDopeRows();
        TLP_SHOW(tl->PanelMaxX() < 0, "panel angosto: el texto no entra -> scroll horizontal");
        { int bx, by, bw, bh, tx, tw; TLP_SHOW(tl->PanelBarH(bx, by, bw, bh, tx, tw), "hay barra horizontal");
          TLP_SHOW(bw <= tl->DopeEyeX(), "el texto (y la barra) terminan antes de los ojos"); }
        // boton del medio sobre el panel: scrollea el panel y NO los frames
        const float vc0 = tl->viewStartF;
        const int py = tl->stripY + tl->rowH;
        tl->lastMx = 10 * GlobalScale; tl->lastMy = py;
        middleMouseDown = true; dx = -20 * GlobalScale; dy = 0;
        tl->event_mouse_motion(tl->lastMx + dx, py);
        middleMouseDown = false; dx = dy = 0; tl->event_mouse_motion(tl->lastMx, py);
        TLP_SHOW(tl->panelPosX < 0, "medio sobre el panel: corre el texto");
        TLP_SHOW(tl->viewStartF == vc0, "...y no panea los frames");
        // el borde: hover blanco, click lo agarra (verde) y arrastrar cambia el ancho
        tl->event_mouse_motion(tl->panelW, py);
        TLP_SHOW(tl->panelBorderHover, "mouse sobre el borde: se marca");
        tl->lastMx = tl->panelW; tl->lastMy = py; tl->button_left();
        TLP_SHOW(tl->panelResize, "click en el borde: lo agarra");
        leftMouseDown = true; tl->event_mouse_motion(80 * GlobalScale, py); leftMouseDown = false;
        TLP_SHOW(tl->panelWUser == 80 * GlobalScale, "arrastrar el borde cambia el ancho");
        tl->mouse_button_up(1);
        // borrar: click en una fila de CANAL (una curva) + Backspace = esa curva se va
        tl->panelWUser = 0; tl->BuildDopeRows();
        int rc = -1; for (int r = 0; r < (int)tl->dopeRows.size(); r++) if (tl->dopeRows[r].propId >= 0){ rc = r; break; }
        TLP_SHOW(rc >= 0, "hay una fila de canal");
        if (rc >= 0){
            tl->lastMx = tl->x + 4 * GlobalScale; tl->lastMy = tl->y + tl->stripY + rc * tl->rowH + tl->PosY + tl->rowH / 2;
            tl->button_left(); tl->mouse_button_up(1);
            TLP_SHOW(TimelineHasSelection(), "click en la fila: la curva queda elegida");
            tl->event_key_down(W3dK_BACKSPACE, false);
            tl->BuildDopeRows();
            TLP_SHOW((int)tl->dopeRows.size() < rows0, "Backspace borra la curva elegida");
        }
        // keyframe: un click a 6 px del rombo lo agarra (antes tenia que caer a 5 px exactos)
        { int r = -1; for (int i = 0; i < (int)tl->dopeRows.size(); i++) if (!tl->dopeRows[i].keys.empty()){ r = i; break; }
          if (r >= 0){
            const int kx = (int)tl->FrameToX((float)tl->dopeRows[r].keys[0]);
            tl->lastMx = tl->x + kx + 6 * GlobalScale; tl->lastMy = tl->y + tl->stripY + r * tl->rowH + tl->PosY + tl->rowH / 2;
            tl->DopeSelectNone(); tl->button_left(); tl->mouse_button_up(1);
            TLP_SHOW(TimelineHasSelection(), "click cerca del rombo: el keyframe queda elegido");
            tl->DopeSelectAll(); tl->event_key_down(W3dK_BACKSPACE, false);
            tl->BuildDopeRows();
            int remain = 0; for (size_t i = 0; i < tl->dopeRows.size(); i++) remain += (int)tl->dopeRows[i].keys.size();
            TLP_SHOW(remain == 0, "Backspace borra los keyframes elegidos");
          } else TLP_SHOW(false, "queda una fila con keyframes"); }
        #undef TLP_SHOW
        delete tl;
        if (!ok) { err = "tlpanel: el panel / el borrado no se comportan como se pidio"; return false; }
        return true;
    }
    // ---- dopexform <g|s> <expr> [center|cur] : selecciona TODOS los keyframes del dope sheet y les aplica el
    //      transform tipeando el valor tal cual lo haria el usuario ('g' 2 = mover 2 frames; 's' 2 = lo que
    //      duraba 2 frames pasa a durar 4). Verifica el redondeo a entero, el pivote y que NO se clampee. ----
    if (cmd == "dopexform") {
        std::string modeS, expr, pivS; ss>>modeS>>expr>>pivS;
        int mode = (modeS=="s"||modeS=="scale") ? Timeline::DOPE_ESC : Timeline::DOPE_MOV;
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        tl->DopeSetPivot((pivS=="cur"||pivS=="curframe") ? 1 : 0);
        tl->DopeSelectAll();
        tl->DopeMoveStart(mode);
        if (!tl->DopeMoving()){ printf("      [dopexform] no arranco (no hay keyframes seleccionados)\n"); delete tl; return true; }
        for (size_t i=0;i<expr.size();i++) NumInputChar((int)(unsigned char)expr[i]);
        printf("      [dopexform] %s  (frame actual=%d)\n", tl->DopeTextTransform().c_str(), CurrentFrame);
        tl->DopeMoveConfirm();
        tl->BuildDopeRows();
        for (size_t i=0;i<tl->dopeRows.size();i++){
            Timeline::DopeRow& d = tl->dopeRows[i];
            if (d.type!=0 && d.type!=3) continue;               // solo Summary y canales
            const char* t = (d.type==0)?"SUMMARY":"channel";
            printf("         %-7s '%s' keys=%d @", t, d.name.c_str(), (int)d.keys.size());
            for (size_t k=0;k<d.keys.size() && k<12;k++) printf(" %d", d.keys[k]);
            printf("%s\n", d.keys.size()>12?" ...":"");
        }
        delete tl; return true;
    }
    // ---- dopeframesel : View > Frame Selected sobre TODOS los keyframes. Reporta donde cae cada extremo en
    //      pixeles (el 1ro debe quedar contra el borde IZQUIERDO y el ultimo contra el DERECHO; si todos cayeron
    //      en un mismo frame, al MEDIO y sin tocar el zoom). ----
    if (cmd == "dopeframesel") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ printf("      [dopeframesel] sin filas\n"); delete tl; return true; }
        tl->DopeSelectAll();
        float zoom0 = tl->pxPerFrame;
        tl->DopeFrameSelected();
        int mn, mx; if (!tl->DopeSelectionRange(mn, mx)){ printf("      [dopeframesel] sin seleccion\n"); delete tl; return true; }
        float xa = tl->FrameToX((float)mn), xb = tl->FrameToX((float)mx);
        int left = tl->panelW, right = tl->width, middle = (left + right)/2;
        printf("      [dopeframesel] keys sel=[%d..%d]  strip=[%d..%d] (medio=%d)  zoom %.2f -> %.2f\n",
               mn, mx, left, right, middle, zoom0, tl->pxPerFrame);
        if (mn == mx)
            printf("         1 solo keyframe: x=%.1f (medio=%d, error=%.1fpx) zoom %s\n",
                   xa, middle, xa-(float)middle, (tl->pxPerFrame==zoom0)?"INTACTO OK":"CAMBIO!");
        else
            printf("         primero x=%.1f (borde izq=%d, margen=%.1fpx) | ultimo x=%.1f (borde der=%d, margen=%.1fpx)\n",
                   xa, left, xa-(float)left, xb, right, (float)right-xb);
        delete tl; return true;
    }
    // ---- curvetest : el evaluador de curvas. Arma una curva a mano y verifica los 3 modos de interpolacion
    //      (Constant/Linear/Bezier), que bezier PASE por los keyframes, que sea SUAVE (sin quiebre en el keyframe
    //      del medio, que es lo que lineal NO tiene) y que Eval(int) == EvalF(int). ----
    if (cmd == "curvetest") {
        AnimProperty ap; ap.Property = AnimPosition; ap.component = AnimX;
        SetKeyCurve(ap, 0, 0.0f); SetKeyCurve(ap, 10, 10.0f); SetKeyCurve(ap, 20, 0.0f);
        struct S {
            static void mode(AnimProperty& ap, int interp, const char* name){
                for (size_t i=0;i<ap.keyframes.size();i++){ ap.keyframes[i].Interpolation = interp;
                    ap.keyframes[i].handleType = HAuto; }
                printf("      [curvatest] %-8s f=0,5,10,15,20 -> %.3f %.3f %.3f %.3f %.3f\n", name,
                    ap.EvalF(0,0), ap.EvalF(5,0), ap.EvalF(10,0), ap.EvalF(15,0), ap.EvalF(20,0));
            }
        };
        S::mode(ap, KfConstant, "Constant"); S::mode(ap, KfLinear, "Linear"); S::mode(ap, KfBezier, "Bezier");
        // TODOS los modos tienen que dar el valor del keyframe EN el frame del keyframe. El escalon es el que se
        // puede escapar: retenia a.value tambien en el frame de b (llegaba un frame tarde) y el editor lo dibujaba
        // en b -> lo que veias no era lo que corria.
        for (int interp=0; interp<=2; interp++){
            for (size_t i=0;i<ap.keyframes.size();i++) ap.keyframes[i].Interpolation = interp;
            const char* nm = (interp==KfConstant)?"Constant":(interp==KfLinear)?"Linear":"Bezier";
            bool ok = true; float worstPer = 0.0f;
            for (size_t i=0;i<ap.keyframes.size();i++){
                float d = fabsf(ap.EvalF((float)ap.keyframes[i].frame, 0.0f) - ap.keyframes[i].value);
                if (d > worstPer) worstPer = d;
                if (d > 1e-4f) ok = false;
            }
            printf("         %-8s vale lo del keyframe EN cada keyframe: %s (peor=%.5f)\n", nm, ok?"OK":"NO!", worstPer);
        }
        // SUAVE en el keyframe del medio: la pendiente de antes y la de despues tienen que coincidir.
        // (con lineal ahi hay un pico: +1 y luego -1 -> quiebre de 2.0)
        float h = 0.01f;
        float dPrev  = (ap.EvalF(10,0) - ap.EvalF(10-h,0)) / h;
        float dAfter= (ap.EvalF(10+h,0) - ap.EvalF(10,0)) / h;
        printf("         bezier pendiente antes=%.3f despues=%.3f quiebre=%.4f -> %s\n",
               dPrev, dAfter, fabsf(dPrev-dAfter), (fabsf(dPrev-dAfter)<0.05f)?"SUAVE OK":"QUIEBRE!");
        for (size_t i=0;i<ap.keyframes.size();i++) ap.keyframes[i].Interpolation = KfLinear;
        float lPrev = (ap.EvalF(10,0)-ap.EvalF(10-h,0))/h, lAfter = (ap.EvalF(10+h,0)-ap.EvalF(10,0))/h;
        printf("         lineal pendiente antes=%.3f despues=%.3f quiebre=%.4f (tiene que QUEBRAR: es una recta)\n",
               lPrev, lAfter, fabsf(lPrev-lAfter));
        // Eval(int) tiene que ser identico a EvalF(int): la animacion no cambia por agregar el evaluador continuo
        float maxd = 0.0f;
        for (int interp=0; interp<=2; interp++){
            for (size_t i=0;i<ap.keyframes.size();i++) ap.keyframes[i].Interpolation = interp;
            for (int f=-2; f<=22; f++){ float d = fabsf(ap.Eval(f,0.0f) - ap.EvalF((float)f,0.0f)); if (d>maxd) maxd=d; }
        }
        printf("         Eval(int) vs EvalF(float) maxdiff=%.7f -> %s\n", maxd, (maxd<1e-6f)?"OK":"DIFIEREN!");
        // handles PLANOS explicitos (Free, dV=0 a los dos lados) = ease: arranca y llega frenado
        for (size_t i=0;i<ap.keyframes.size();i++){ keyFrame& k = ap.keyframes[i];
            k.Interpolation = KfBezier; k.handleType = HFree;
            k.inDF = -3.0f; k.inDV = 0.0f; k.outDF = 3.0f; k.outDV = 0.0f; }
        printf("         bezier handles PLANOS f=2,5,8 -> %.3f %.3f %.3f (ease: arranca y llega frenado)\n",
               ap.EvalF(2,0), ap.EvalF(5,0), ap.EvalF(8,0));
        return true;
    }
    // ---- curveedit : el EDITOR de curvas. Verifica el switch de modo, que en curvas NO haya scrollbar, el mapeo
    //      valor<->Y (centro = cero) con zoom de 2 ejes independientes, el arrastre de un HANDLE (que curva el
    //      tramo) y el ROTAR de keyframes (que en dope sheet no existe y en curvas si). ----
    if (cmd == "curveedit") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ err="curveedit: sin filas (importa algo animado y selecciona)"; delete tl; return false; }
        printf("      [curvaedit] modo=%s scrollbar=%s\n", tl->mode?"CURVAS":"DOPE", tl->scrollY?"si":"no");
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        printf("      [curvaedit] modo=%s scrollbar=%s (en curvas NO tiene que haber scrollbar)\n",
               tl->mode?"CURVAS":"DOPE", tl->scrollY?"si":"no");
        // eje vertical: el CENTRO es el CERO
        float yZero = tl->ValueToY(0.0f);
        printf("         valor 0 -> y=%.1f (centro del strip=%d) | ida y vuelta v=3.5 -> y=%.1f -> v=%.4f\n",
               yZero, tl->CenterVertical(), tl->ValueToY(3.5f), tl->YToValue(tl->ValueToY(3.5f)));
        // ZOOM DE 2 EJES: estirar el vertical NO toca el horizontal
        float px0 = tl->pxPerFrame, pu0 = tl->pxPerUnit;
        tl->ZoomVBy(2.0f);
        printf("         ZoomV x2: pxPerFrame %.2f -> %.2f (%s) | pxPerUnit %.2f -> %.2f\n",
               px0, tl->pxPerFrame, (tl->pxPerFrame==px0)?"INTACTO OK":"SE MOVIO!", pu0, tl->pxPerUnit);
        // ---- HANDLE: agarrar el de SALIDA de un keyframe y arrastrarlo -> el tramo pasa a BEZIER ----
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        if (channel){
            AnimProperty* ap = tl->RowCurve(*channel);
            if (ap && ap->keyframes.size()>=3){
                const int idx = 1;                       // un keyframe del medio (tiene vecinos de los dos lados)
                int f0 = ap->keyframes[idx].frame;
                float val0 = ap->keyframes[idx].value;
                tl->DopeSelectNone();
                printf("         canal '%s' (eje %s) keyframe f=%d interp ANTES=%d\n", channel->name.c_str(),
                       (channel->compId==AnimX)?"X rojo":(channel->compId==AnimY)?"Y verde":"Z azul", f0, ap->keyframes[idx].Interpolation);
                // 1) CLICK sobre el keyframe -> lo selecciona (hit-test 2D real). Recien ahi aparecen los handles.
                int kx = (int)(tl->x + tl->FrameToX((float)f0)), ky = (int)(tl->y + tl->ValueToY(val0));
                bool took = tl->CurveClickStrip(kx, ky);
                printf("         click en el keyframe (%d,%d) -> seleccionado: %s\n", kx, ky, took?"SI":"NO");
                // el handle SOLO existe si el tramo es BEZIER (una recta no tiene nada que ajustar)
                tl->SetInterpolationSel(KfBezier);
                float v1 = ap->EvalF((float)f0 + 0.5f, 0.0f);   // valor a mitad de tramo ANTES de tocar el handle
                // 2) CLICK sobre el HANDLE de salida, en la MISMA posicion que usan el dibujo y el hit-test
                float phx, phy; tl->HandlePos(ap, (size_t)idx, true, phx, phy);
                int hx = (int)(tl->x + phx), hy = (int)(tl->y + phy);
                bool grabbed = tl->CurveClickStrip(hx, hy) && tl->HandleDragging();
                printf("         click en el handle de SALIDA (%d,%d) -> agarrado: %s, lado=%s\n", hx, hy,
                       grabbed?"SI":"NO", tl->HandleIsOutput()?"SALIDA OK":"ENTRADA (agarro el equivocado!)");
                if (grabbed){
                    int mx = (int)(tl->x + phx);
                    int my = (int)(tl->y + tl->ValueToY(val0 + 8.0f));      // tirar el handle hacia ARRIBA
                    tl->HandleApply(mx, my);
                    tl->HandleRelease();
                    float v2 = ap->EvalF((float)f0 + 0.5f, 0.0f);
                    printf("         valor a mitad de tramo %.4f -> %.4f -> %s\n", v1, v2,
                           (fabsf(v2-v1)>1e-4f)?"LA CURVA CAMBIO OK":"no cambio!");
                    printf("         handle de salida = PUNTO (dF=%.3f, dV=%.3f) tipo=%d | el keyframe NO se movio: f=%d val=%.4f -> %s\n",
                           ap->keyframes[idx].outDF, ap->keyframes[idx].outDV, ap->keyframes[idx].handleType,
                           ap->keyframes[idx].frame, ap->keyframes[idx].value,
                           (ap->keyframes[idx].frame==f0 && ap->keyframes[idx].value==val0)?"OK":"SE MOVIO!");
                }
            }
        }
        // ---- ROTAR: solo en curvas. 180 grados alrededor del pivote ESPEJA en los dos ejes (tiempo y valor).
        //      El RANGO de frames no sirve para verificarlo (es simetrico: espejarlo da lo mismo) -> se miran
        //      keyframes CONCRETOS: cada uno tiene que terminar en 2*pivote - original. ----
        if (channel){
            AnimProperty* ap = tl->RowCurve(*channel);
            if (ap && ap->keyframes.size()>=3){
                tl->DopeSelectAll();
                std::vector<keyFrame> before = ap->keyframes;
                // Rotar 180 EFECTIVAMENTE mueve las curvas...
                tl->DopeMoveStart(Timeline::DOPE_ROT);
                if (!tl->DopeMoving()){ printf("         ROTAR no arranco\n"); delete tl; return true; }
                for (const char* p="180"; *p; ++p) NumInputChar(*p);
                printf("         %s\n", tl->DopeTextTransform().c_str());
                tl->DopeMoveConfirm();
                float dmaxV = 0.0f; int moved = 0;
                for (size_t i=0;i<before.size() && i<ap->keyframes.size();i++){
                    float dv = fabsf(ap->keyframes[i].value - before[i].value); if (dv>dmaxV) dmaxV=dv;
                    if (dv > 1e-5f) moved++; }
                printf("         ROTAR 180 sobre '%s' (%d keyframes): cambiaron %d valores, maxdiff=%.4f -> %s\n",
                       channel->name.c_str(), (int)before.size(), moved, dmaxV,
                       (moved>0)?"la rotacion TOCA el eje del valor OK":"NO se movio nada!");
                // ...y rotar 180 OTRA VEZ tiene que volver EXACTO al original. Es la verificacion buena: no depende
                // de saber donde cayo el pivote (que se calcula sobre TODA la seleccion, no sobre esta curva sola).
                tl->DopeSelectAll();
                tl->DopeMoveStart(Timeline::DOPE_ROT);
                for (const char* p="180"; *p; ++p) NumInputChar(*p);
                tl->DopeMoveConfirm();
                int fdif = 0; float vdif = 0.0f;
                for (size_t i=0;i<before.size() && i<ap->keyframes.size();i++){
                    if (ap->keyframes[i].frame != before[i].frame) fdif++;
                    float dv = fabsf(ap->keyframes[i].value - before[i].value); if (dv>vdif) vdif=dv; }
                printf("         ROTAR 180 dos veces = identidad: frames distintos=%d valor maxdiff=%.6f -> %s\n",
                       fdif, vdif, (fdif==0 && vdif<1e-4f)?"VUELVE EXACTO OK":"NO VOLVIO!");
            }
        }
        delete tl; return true;
    }
    // ---- curveperf [reps] : costo de ARMAR el trazo de las curvas (lo que se hacia pixel por pixel). Cuenta los
    //      vertices generados y los tramos que el culling descarta. No mide GL: mide el trabajo por frame, que es
    //      donde estaba el problema (un draw call y un escaneo de keyframes por CADA pixel de CADA curva). ----
    if (cmd == "curveperf") {
        int reps = 60; ss >> reps; if (reps < 1) reps = 1;
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        if (tl->dopeRows.empty()){ err="curveperf: sin filas"; delete tl; return false; }
        int channels = 0; for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0) channels++;
        unsigned int t0 = w3dGetTicks();
        long long verts = 0;
        for (int i=0;i<reps;i++) verts = tl->CurveStrokeCost();
        unsigned int t1 = w3dGetTicks();
        printf("      [curvaperf] %d canales, %d frames simulados en %ums (%.3f ms/frame)\n",
               channels, reps, t1-t0, (float)(t1-t0)/(float)reps);
        // BuildDopeRows se rearma en CADA Render: cuanto cuesta al lado del trazo?
        unsigned int t2 = w3dGetTicks();
        for (int i=0;i<reps;i++) tl->BuildDopeRows();
        unsigned int t3 = w3dGetTicks();
        printf("         ConstruirDopeRows (se rearma en cada redibujo): %ums / %d = %.3f ms/frame\n",
               t3-t2, reps, (float)(t3-t2)/(float)reps);
        printf("         vertices del trazo por frame = %lld  (antes: 1 draw call + 1 EvalF por PIXEL de cada curva)\n", verts);
        // ahora TODO fuera de la vista: el culling tiene que tirar casi todo
        tl->viewCenterV = 1.0e6f;    // la vista se va lejisimos de las curvas
        long long vOutside = tl->CurveStrokeCost();
        printf("         con la vista LEJOS de las curvas: vertices = %lld -> %s\n", vOutside,
               (vOutside < verts/10)?"el culling descarta lo que no se ve OK":"NO esta culleando!");

        // ---- lo IMPORTANTE del culling: una curva SI se puede llegar a ver aunque NINGUN keyframe se vea ----
        tl->viewCenterV = 0.0f; tl->pxPerUnit = 1.0f;   // se ven ~150 unidades para arriba y para abajo
        tl->viewStartF = -2.0f;
        { // A) los dos keyframes MUY fuera (uno arriba, otro abajo): la recta CRUZA la vista -> HAY que dibujarla
          AnimProperty crosses; crosses.Property=AnimPosition; crosses.component=AnimX;
          SetKeyCurve(crosses, 0, 1000.0f); SetKeyCurve(crosses, 10, -1000.0f);
          int v = tl->CurveStroke(&crosses, 1.0f);
          printf("         keyframes en +1000 y -1000 (los DOS fuera de pantalla, la recta cruza): vertices=%d -> %s\n",
                 v, (v>0)?"SE DIBUJA OK":"SE PERDIO! (culling de mas)");
          // B) los dos keyframes arriba y la recta tambien: no se ve nada -> NO se dibuja
          AnimProperty far; far.Property=AnimPosition; far.component=AnimX;
          SetKeyCurve(far, 0, 1000.0f); SetKeyCurve(far, 10, 1200.0f);
          int v2 = tl->CurveStroke(&far, 1.0f);
          printf("         keyframes en +1000 y +1200 (todo el tramo arriba de la vista): vertices=%d -> %s\n",
                 v2, (v2==0)?"culleada OK":"se dibuja al pedo!");
          // C) BEZIER con sobrepico: los keyframes se ven pero la curva se va MUY arriba -> el hull lo tiene que notar
          AnimProperty bez; bez.Property=AnimPosition; bez.component=AnimX;
          SetKeyCurve(bez, 0, 0.0f); SetKeyCurve(bez, 10, 0.0f);
          bez.keyframes[0].Interpolation = KfBezier; bez.keyframes[0].handleType = HFree;
          bez.keyframes[0].outDF = 3.0f; bez.keyframes[0].outDV = 1500.0f;   // handle enorme hacia arriba
          bez.keyframes[1].Interpolation = KfBezier; bez.keyframes[1].handleType = HFree;
          bez.keyframes[1].inDF = -3.0f; bez.keyframes[1].inDV = 1500.0f;
          int v3 = tl->CurveStroke(&bez, 1.0f);
          printf("         bezier con handles enormes (keyframes en 0 pero la curva se dispara): vertices=%d\n", v3);
        }
        delete tl; return true;
    }
    // ---- curvekey : menu Key. Duplicar (Shift+D: copia + agarra, y Esc tiene que BORRAR las copias) y los ejes
    //      X/Y durante el move de curvas (X = solo tiempo, Y = solo valor). ----
    if (cmd == "curvekey") {
        Timeline* tl = new Timeline(); tl->Resize(900, 300);
        tl->mode = Timeline::TL_MODE_CURVES;
        tl->BuildDopeRows();
        Timeline::DopeRow* channel = NULL;
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].propId>=0 && tl->dopeRows[i].keys.size()>=3){ channel=&tl->dopeRows[i]; break; }
        if (!channel){ err="curvekey: sin canal con keyframes"; delete tl; return false; }
        AnimProperty* ap = tl->RowCurve(*channel);
        std::string ck = channel->keyRow;
        int n0 = (int)ap->keyframes.size();

        // ---- DUPLICAR + CANCELAR: tiene que quedar TODO como estaba (las copias se borran) ----
        tl->DopeSelectAll();
        tl->DopeDuplicateSelection();
        int nDup = (int)ap->keyframes.size();
        printf("      [curvakey] Shift+D: %d keyframes -> %d (duplico) | move activo=%s\n", n0, nDup, tl->DopeMoving()?"SI":"NO");
        tl->DopeMoveCancel();
        int nCancel = (int)ap->keyframes.size();
        printf("         Esc despues de duplicar: %d keyframes -> %s (las copias NO pueden quedar tiradas)\n",
               nCancel, (nCancel==n0)?"volvio al original OK":"QUEDARON COPIAS!");

        // ---- DUPLICAR + CONFIRMAR + mover con valor exacto ----
        tl->BuildDopeRows(); tl->DopeSelectAll();
        tl->DopeDuplicateSelection();
        if (tl->DopeMoving()){
            for (const char* p="10"; *p; ++p) NumInputChar(*p);   // correr las copias 10 frames
            printf("         %s\n", tl->DopeTextTransform().c_str());
            tl->DopeMoveConfirm();
        }
        printf("         Shift+D + mover 10 + confirmar: %d keyframes (mas que %d = las copias quedaron)\n",
               (int)ap->keyframes.size(), n0);

        // ---- EJES X / Y durante el MOVE (curvas) ----
        tl->BuildDopeRows();
        for (size_t i=0;i<tl->dopeRows.size();i++) if (tl->dopeRows[i].keyRow==ck){ channel=&tl->dopeRows[i]; break; }
        ap = tl->RowCurve(*channel);
        struct S { static void test(Timeline* tl, AnimProperty* ap, int axis, const char* name){
            std::vector<keyFrame> prev = ap->keyframes;
            tl->DopeSelectAll();
            tl->DopeMoveStart(Timeline::DOPE_MOV);
            if (!tl->DopeMoving()){ printf("         %s: no arranco\n", name); return; }
            tl->DopeCycleAxis(axis);
            for (const char* p="5"; *p; ++p) NumInputChar(*p);
            tl->DopeMoveConfirm();
            int fChange=0; float vMax=0.0f;
            for (size_t i=0;i<prev.size() && i<ap->keyframes.size();i++){
                if (ap->keyframes[i].frame != prev[i].frame) fChange++;
                float dv = fabsf(ap->keyframes[i].value - prev[i].value); if (dv>vMax) vMax=dv; }
            printf("         mover 5 con eje %s -> frames que cambiaron=%d, valor maxdiff=%.5f\n", name, fChange, vMax);
        } };
        // eje X (1) = solo TIEMPO: los frames se corren y el valor NO se toca
        S::test(tl, ap, Timeline::DOPE_AXIS_X, "X (solo tiempo)");
        // eje Y (2) = solo VALOR: el valor cambia y los frames NO
        S::test(tl, ap, Timeline::DOPE_AXIS_Y, "Y (solo valor)");
        delete tl; return true;
    }

    handled = false;
    return false;
}
