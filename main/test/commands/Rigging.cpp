#include "animation/W3dSpring.h"
#include "Helpers.h"
#include "config/W3dLang.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/WeightPaint.h"
#include "edit/BoneEdit.h"
#include "edit/BoneDisplay.h"
#include "edit/BoneShapeGeometry.h"
#include "ViewPorts/Properties.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "ViewPorts/Gizmo.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Parent.h"
#include "objects/Particles.h"
#include "objects/Camera.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool UpdateFlipbooks(float dtSeg);

// distancia punto-segmento (metrica del skincheck: vertices vs hueso)
static float ScriptDistSeg(const Vector3& p, const Vector3& A, const Vector3& B){
    Vector3 d = B - A; float L2 = d.LengthSq();
    float t = (L2 > 1e-9f) ? (p - A).Dot(d) / L2 : 0.0f;
    if (t < 0) t = 0; if (t > 1) t = 1;
    return (p - (A + d * t)).Length();
}

bool ScriptRiggingCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- addarmature : crea un Armature (2 huesos en cadena) y lo deja activo ----
    if (cmd == "addarmature") {
        Armature* a = new Armature(NULL, Vector3(0,0,0));
        W3dBone r; r.name="root";  r.parent=-1; r.head=Vector3(0,0,0); r.tail=Vector3(0,1,0);
        W3dBone c; c.name="child"; c.parent=0;  c.head=Vector3(0,1,0); c.tail=Vector3(0,2,0);
        a->bones.push_back(r); a->bones.push_back(c);
        DeselectAll();
        a->Select();
        return true;
    }
    // Exercise the same list, property rows and menus used by mouse and touch.
    if (cmd=="shapeproperty") {
        Properties* panel=ScriptProps(); Mesh* mesh=ScriptActiveMesh();
        if (!panel || !mesh) { err="se necesita una malla y un panel"; return false; }
        PropsActive=panel; panel->activeTab=3; panel->UpdateTabs();
        GroupPropertie* card=NULL;
        for (size_t i=0;i<panel->GroupProperties.size();++i)
            if (panel->GroupProperties[i]->name==T("Shape Keys") && panel->GroupProperties[i]->visible) card=panel->GroupProperties[i];
        if (!card) { err="faltan las formas en Malla";return false; }
        PropListMeshParts* list=static_cast<PropListMeshParts*>(card->properties[0]);
        std::string action; ss>>action;
        if (action=="add") list->opAdd();
        else if (action=="remove") list->opDelete();
        else if (action=="duplicate") list->opDuplicate();
        else if (action=="up") list->opUpload();
        else if (action=="down") list->opLower();
        else if (action=="copy") list->extras[0].action();
        else if (action=="mix") list->extras[1].action();
        else if (action=="paste") {
            if (!list->opCanPaste()) { err="forma incompatible";return false; }
            list->opPaste();
        } else if (action=="select") {
            int row=-1;ss>>row;if (row<0 || row>=list->ListCount()) return false;list->ListSelect(row);
        } else if (action=="weight" || action=="min" || action=="max") {
            float value;if (!(ss>>value) || mesh->activeShape<0) return false;
            static_cast<PropFloat*>(card->properties[action=="weight"?1:action=="min"?2:3])->Set(value);
        } else if (action=="relative") {
            int row;if (!(ss>>row) || mesh->activeShape<0) return false;
            static_cast<PropButton*>(card->properties[4])->action();
            extern PopupMenu* OpenMenu;
            if (!OpenMenu || !OpenMenu->action) return false;
            PopupMenu* menu=OpenMenu; menu->Close(); menu->Run(row);
        } else if (action=="visible") {
            int on;if (!(ss>>on) || mesh->activeShape<0) return false;
            static_cast<PropBool*>(card->properties[6])->Set(on!=0);
        } else if (action=="delta") {
            float x,y,z;if (!(ss>>x>>y>>z) || mesh->vertCtrlPoint.empty()) return false;
            int n=*std::max_element(mesh->vertCtrlPoint.begin(),mesh->vertCtrlPoint.end())+1;
            std::vector<float> delta; mesh->MixShapes(delta,n);
            int cp=mesh->vertCtrlPoint[0]; float wanted[]={x,y,z};
            for (int axis=0;axis<3;++axis) if (fabsf(delta[3*cp+axis]-wanted[axis])>0.0001f) {
                std::ostringstream msg; msg<<"delta del primer punto "<<delta[3*cp]<<","<<delta[3*cp+1]<<","<<delta[3*cp+2];err=msg.str();return false;
            }
        } else if (action=="limits") {
            float lo,hi; if (!(ss>>lo>>hi) || mesh->activeShape<0) return false;
            const W3dShapeKey& s=mesh->shapeKeys[mesh->activeShape];
            if (s.minimum!=lo || s.maximum!=hi) { err="rango inesperado"; return false; }
        } else if (action=="channel") {
            std::string name; int channel,frame; float expected;
            if (!(ss>>channel>>name>>frame>>expected) || channel<0 || channel>=(int)mesh->shapeKeys.size()) return false;
            if (mesh->shapeKeys[channel].name!=name) {err="la curva cambió de forma"; return false;}
            for (size_t i=0;i<AnimationObjects.size();++i) if (AnimationObjects[i].obj==mesh)
                for (size_t j=0;j<AnimationObjects[i].Properties.size();++j) {
                    const AnimProperty& p=AnimationObjects[i].Properties[j];
                    if (p.Property==AnimShape && p.component==channel) {
                        float actual=p.Eval(frame,0);
                        if (fabsf(actual-expected)>.0001f) {
                            std::ostringstream msg; msg<<name<<" en "<<frame<<": "<<actual<<" en vez de "<<expected;
                            err=msg.str();return false;
                        }
                        return true;
                    }
                }
            err="falta la curva de la forma";return false;
        } else if (action=="base") {
            static std::vector<float> base;
            if (base.empty()) base.assign(mesh->vertex,mesh->vertex+mesh->vertexSize*3);
            else if (base.size()!=(size_t)mesh->vertexSize*3 || !std::equal(base.begin(),base.end(),mesh->vertex)) {err="se modificó la forma original";return false;}
        } else return false;
        return true;
    }
    if (cmd == "weightgrouppick") {
        std::string name; ss >> name;
        Mesh* mesh = ScriptActiveMesh();
        Properties* panel = ScriptProps();
        Viewport3D* view = Viewport3DActive;
        if (!mesh || !panel || !view || !mesh->skinArmature || InteractionMode != WeightPaint) return false;
        Armature* rig = mesh->skinArmature;
        int bone = -1;
        for (size_t i = 0; i < rig->bones.size(); ++i)
            if (rig->bones[i].name == name) bone = (int)i;
        if (bone < 0) return false;
        panel->Resize(panel->width,panel->height);
        view->BindView();
        EvaluatePoseSkeleton(rig,CurrentFrame);
        Matrix4 world; rig->GetWorldMatrix(world);
        float x,y;
        if (!view->ProjectPoint(world*((rig->bones[bone].poseHead+rig->bones[bone].poseTail)*0.5f),x,y)) return false;
        extern void WP3DPickBoneAt(Viewport3D*,int,int);
        WP3DPickBoneAt(view,view->x+(int)(x+.5f),view->y+(int)(y+.5f));
        PropListMeshParts* list = panel->propListVertGroups;
        if (mesh->activeGroup < 0 || mesh->vertexGroups[mesh->activeGroup]->name != name ||
            list->selectIndex != mesh->activeGroup || list->selectIndex < list->scrollRow ||
            list->selectIndex >= list->scrollRow + list->RowsHeight()) {
            std::ostringstream detail;
            detail << "grupo esperado " << name << ", índice " << mesh->activeGroup;
            if (mesh->activeGroup>=0) detail << " (" << mesh->vertexGroups[mesh->activeGroup]->name << ")";
            detail << ", fila " << list->selectIndex << ", primera " << list->scrollRow << ", filas " << list->RowsHeight()
                   << ", pestaña " << panel->activeTab << ", malla enlazada " << (list->mesh==mesh);
            err=detail.str(); return false;
        }
        return true;
    }
    if (cmd == "rigproperty") {
        Properties* panel=ScriptProps();
        Armature* a=ActiveObj && ActiveObj->getType()==ObjectType::armature ? static_cast<Armature*>(ActiveObj) : NULL;
        if (!panel || !a) { err="rigproperty: falta el panel o el esqueleto activo"; return false; }
        panel->UpdateTabs();
        std::string op; ss>>op;
        if (op=="select") {
            int i; std::string mode;
            if (!(ss>>i>>mode) || i<0 || i>=(int)a->bones.size()) return false;
            panel->propListBones->SelectBoneRows(i,mode=="toggle",mode=="range");
        } else if (op=="selection") {
            std::string mode, flags;
            int active;
            if (!(ss>>mode>>active>>flags) || flags.size()!=a->bones.size()) {
                err="selection: se espera un estado por hueso"; return false;
            }
            std::string actual;
            for (size_t i=0;i<a->bones.size();++i) {
                const W3dBone& b=a->bones[i];
                actual += b.select ? 'B' : b.selHead && b.selTail ? '2' : b.selHead ? 'H' : b.selTail ? 'T' : '-';
            }
            if (InteractionMode!=(mode=="pose" ? PoseMode : EditMode) || !a->select ||
                ObjSelects.size()!=1 || a->activeBone!=active || flags!=actual) {
                std::ostringstream msg;
                msg<<"selección del rig: modo="<<InteractionMode<<" activo="<<a->activeBone<<" huesos="<<actual;
                err=msg.str(); return false;
            }
        } else if (op=="springview") {
            int bone, ticks, expectPreview;
            float lo, hi;
            if (!(ss>>bone>>ticks>>expectPreview>>lo>>hi) || bone<0 || bone>=(int)a->bones.size() || ticks<0) return false;
            const W3dSpringParams* spring=W3dSpringFind(a,a->bones[bone].name);
            if (!spring || spring->preview!=(expectPreview!=0) || !Viewport3DActive) {
                err="falta el resorte, la vista, o cambió la casilla Vista previa"; return false;
            }
            for (int i=0;i<=ticks;++i) {
                if (i && PlayAnimation) W3dSpringsAdvance(1.f/60);
                if (i && !PlayAnimation) W3dSpringPreviewTick(1.f/60);
                Viewport3DActive->Render();
            }
            const W3dBone& b=a->bones[bone];
            const Vector3 direction=(b.poseTail-b.poseHead).Normalized();
            printf("      [springview] %s: dirección X = %.5f\n",b.name.c_str(),direction.x);
            if (!(direction.x>=lo && direction.x<=hi)) {
                std::ostringstream msg; msg<<"inclinación de "<<b.name<<": "<<direction.x<<" fuera de ["<<lo<<", "<<hi<<"]";
                err=msg.str(); return false;
            }
        } else if (op=="springframes") {
            std::string action,kind; int take,bone; ss>>action>>kind>>take>>bone;
            if (bone<0 || bone>=(int)a->bones.size()) return false;
            const bool scene=kind=="scene";
            ActiveAnimKind=scene ? 0 : 1; ActiveAnimArm=a;
            if (scene) { if (take<0 || take>=(int)SceneAnimations.size()) return false; SetActiveScene(take); }
            else { if (take<0 || take>=(int)a->animations.size()) return false; a->activeAnim=take; }
            AnimLoadActiveRange(); a->lastPoseFrame=-999999; W3dSpringReset(a);
            static std::map<std::string,std::vector<Matrix4> > saved;
            std::ostringstream id; id<<kind<<take<<":"<<bone;
            std::vector<Matrix4>& reference=saved[id.str()];
            if (action=="save") reference.clear();
            const int first=scene ? SceneAnimations[take]->startFrame : a->animations[take]->startFrame;
            const int last=scene ? SceneAnimations[take]->endFrame : a->animations[take]->endFrame;
            for (int frame=first;frame<=last;++frame) {
                CurrentFrame=frame;
                if (scene) ApplyObjectAnimationPose();
                EvaluatePoseSkeleton(a,frame);
                const Matrix4& got=a->bones[bone].poseWorld;
                if (action=="save") reference.push_back(got);
                else {
                    if ((size_t)(frame-first)>=reference.size()) return false;
                    for (int j=0;j<16;++j) if (fabsf(got.m[j]-reference[frame-first].m[j])>.001f) {
                        std::ostringstream msg; msg<<"cambió la pose en "<<id.str()<<", fotograma "<<frame;
                        err=msg.str(); return false;
                    }
                }
            }
        } else if (op=="hasspring") {
            int bone,wanted; ss>>bone>>wanted;
            if (bone<0 || bone>=(int)a->bones.size()) return false;
            if ((W3dBoneSpring(a,a->bones[bone].name)!=NULL)!=(wanted!=0)) {
                err="estado inesperado del resorte"; return false;
            }
        } else if (op=="constraintrow") {
            int row;ss>>row;
            if (a->activeBone<0 || a->activeBone>=(int)a->bones.size() || row<0 ||
                row>=a->bones[a->activeBone].constraints.size()) return false;
            a->bones[a->activeBone].constraints.active=row; panel->UpdateTabs();
        } else if (op=="visible") {
            std::string name; ss >> name;
            panel->Resize(panel->width, panel->height);
            PropListMeshParts* list = panel->propListBones;
            if (a->activeBone < 0 || a->activeBone >= (int)a->bones.size() ||
                a->bones[a->activeBone].name != name || list->selectIndex != a->activeBone ||
                list->selectIndex < list->scrollRow || list->selectIndex >= list->scrollRow + list->RowsHeight()) {
                std::ostringstream detail;
                detail << "hueso esperado " << name << ", activo " << a->activeBone;
                if (a->activeBone >= 0 && a->activeBone < (int)a->bones.size()) detail << " (" << a->bones[a->activeBone].name << ")";
                detail << ", fila " << list->selectIndex << ", primera " << list->scrollRow << ", filas " << list->RowsHeight();
                err=detail.str(); return false;
            }
        } else if (op=="display") panel->propDisplayAs->action();
        else if (op=="shape") panel->propBoneShape->action();
        else if (op=="channel") {
            int field; float value;
            if (!(ss>>field>>value) || field<0 || field>=9) return false;
            PropFloat* row=panel->propBoneTransform[field];
            if (!row || !row->value) return false;
            if (row->onBeforeChange) row->onBeforeChange(row);
            *row->value=value; row->onChange();
        } else if (op=="rememberSkin" || op=="compareSkin") {
            static std::vector<Matrix4> saved;
            EvaluatePoseSkeleton(a,CurrentFrame);
            if (op=="rememberSkin") {
                saved.clear();
                for (size_t i=0;i<a->bones.size();++i) saved.push_back(a->bones[i].skinMatrix);
            } else {
                if (saved.size()!=a->bones.size()) return false;
                for (size_t i=0;i<saved.size();++i) if (a->bones[i].hasSkin)
                    for (int k=0;k<16;++k) if (fabsf(saved[i].m[k]-a->bones[i].skinMatrix.m[k])>.0001f) {
                        err="cambió la deformación en reposo de "+a->bones[i].name; return false;
                    }
            }
        } else if (op=="wireedges") {
            int index, expected;
            if (!(ss>>index>>expected) || index<0 || index>=(int)a->bones.size()) return false;
            Object* shape=a->bones[index].displayShape;
            if (!shape) {err="falta la forma";return false;}
            Matrix4 identity; identity.Identity();
            std::vector<Vector3> lines; BoneShapeLines(shape,identity,1.f,lines);
            if ((int)lines.size()!=2*expected) {
                std::ostringstream reason; reason<<shape->name<<" tiene "<<lines.size()/2<<" aristas, se esperaban "<<expected;
                if (shape->getType()==ObjectType::mesh) {
                    Mesh* m=static_cast<Mesh*>(shape);
                    reason<<" (v="<<m->vertexSize<<", local="<<m->edges.size()<<", loose="<<m->looseEdges.size()
                          <<", pendiente="<<m->pendingEdit<<", editable="<<!m->noEditable<<")";
                }
                err=reason.str(); return false;
            }
        } else if (op=="shown") {
            int bone,visible;
            if (!(ss>>bone>>visible) || bone<0 || bone>=(int)a->bones.size()) return false;
            BoneDisplayGeometry geom; BoneBuildDisplay(a,bone,InteractionMode==PoseMode,geom);
            if (a->bones[bone].visible!=(visible!=0) || (geom.lines.empty() && geom.triangles.empty())==(visible!=0)) {
                err="visibilidad y geometría del hueso incorrectas"; return false;
            }
        }
        else if (op=="scale") {
            float scale; if (!(ss>>scale) || !panel->propBoneShapeScale->value) return false;
            panel->propBoneShapeScale->Set(scale);
        } else if (op=="mixed") {
            int mixedShape,mixedScale;
            if (!(ss>>mixedShape>>mixedScale) || (panel->propBoneShape->button->text=="-")!=(mixedShape!=0)
                 || panel->propBoneShapeScale->mixed!=(mixedScale!=0)) {err="selección mixta incorrecta";return false;}
        } else if (op=="check") {
            int i,style; float scale; std::string shape;
            if (!(ss>>i>>style>>scale>>shape) || i<0 || i>=(int)a->bones.size()) return false;
            const W3dBone& b=a->bones[i];
            if (a->display!=style || fabsf(b.displayScale-scale)>.001f ||
                (b.displayShape ? b.displayShape->name!=shape && b.displayShape->name!=T(shape.c_str()) : shape!="-")) { err="representación del hueso incorrecta";return false; }
            BoneDisplayGeometry geometry; BoneBuildDisplay(a,i,false,geometry);
            if ((!b.displayShape && style && geometry.triangles.empty()) ||
                ((b.displayShape || !style) && geometry.lines.empty())) {err="falta la geometría del hueso";return false;}
        } else if (op=="addconstraint") {
            if (panel->propListConstraints->opAdd) panel->propListConstraints->opAdd();
            else panel->propRowConstraint->actions[0]();
        } else if (op=="influence") {
            float amount; if (!(ss>>amount) || !panel->propConstraintInfluence->value) return false;
            panel->propConstraintInfluence->Set(amount);
        } else if (op=="iktarget") {
            int index; std::string target;
            if (!(ss >> index >> target) || index < 0 || index >= (int)a->bones.size()) return false;
            const W3dBoneConstraints& stack = a->bones[index].constraints;
            int matches = 0;
            for (size_t i = 0; i < stack.list.size(); ++i) {
                const W3dConstraint* c = stack.list[i];
                if (c->type != W3dConstraintType::IK) continue;
                if (c->sourceObj != a || c->bone != target) { err="objetivo IK incorrecto"; return false; }
                ++matches;
            }
            if (matches != (target == "-" ? 0 : 1)) { err="cantidad de restricciones IK incorrecta"; return false; }
        } else if (op=="checkconstraint") {
            int i; float amount;
            if (!(ss>>i>>amount) || i<0 || i>=(int)a->bones.size()) return false;
            const W3dBoneConstraints& s=a->bones[i].constraints;
            if (s.list.empty() || fabsf(s.list.back()->influence-amount)>.001f) {err="influencia incorrecta";return false;}
        } else {err="rigproperty: operación desconocida";return false;}
        return true;
    }
    if (cmd == "bonepivot") {
        Vector3 expected;
        Viewport3D* vp = Viewport3DActive;
        if (!vp || !(ss >> expected.x >> expected.y >> expected.z)) {
            err = "bonepivot: falta vista 3D o posición esperada";
            return false;
        }
        vp->BindView();
        if (state != editNavigation) {
            printf("      [bonepivot] transform (%g, %g, %g)\n", TransformPivotPoint.x, TransformPivotPoint.y, TransformPivotPoint.z);
            if ((TransformPivotPoint - expected).LengthSq() < 1e-6f) return true;
        } else {
            float x, y, gx, gy;
            if (GizmoHandleInScreen(vp, GizmoCenter, gx, gy) && vp->ProjectPoint(expected, x, y)) {
                printf("      [bonepivot] gizmo (%g, %g), esperado (%g, %g)\n", gx, gy, x, y);
                if (fabsf(x - gx) < 0.1f && fabsf(y - gy) < 0.1f) return true;
            }
        }
        err = "el pivote del hueso no coincide con el punto esperado";
        return false;
    }
    if (cmd == "boneworld") {
        Armature* arm = ActiveObj && ActiveObj->getType() == ObjectType::armature ? static_cast<Armature*>(ActiveObj) : NULL;
        int index;
        std::string end;
        Vector3 expected;
        if (!(ss >> index >> end >> expected.x >> expected.y >> expected.z) || !arm ||
            index < 0 || index >= (int)arm->bones.size() || (end != "head" && end != "tail")) {
            err = "boneworld: uso con armature activo: indice head|tail x y z";
            return false;
        }
        if (Viewport3DActive) Viewport3DActive->BindView();
        Matrix4 world;
        arm->GetWorldMatrix(world);
        const bool pose = InteractionMode == PoseMode;
        if (pose) EvaluatePoseSkeleton(arm, CurrentFrame);
        const W3dBone& b = arm->bones[index];
        Vector3 point = world * (end == "head" ? (pose ? b.poseHead : b.head) : (pose ? b.poseTail : b.tail));
        printf("      [boneworld] %s %s (%g, %g, %g)\n", b.name.c_str(), end.c_str(), point.x, point.y, point.z);
        if ((point - expected).LengthSq() < 1e-6f) return true;
        err = "la punta no coincide con la posicion mundial esperada";
        return false;
    }
    // ---- animkey <bone> <pos|rot|scale> <frame> <x> <y> <z> : setea un keyframe en el clip activo ----
    if (cmd == "animkey") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a || a->activeAnim<0 || a->activeAnim>=(int)a->animations.size()) { err="animkey: sin clip activo"; return false; }
        int bone=0, frame=0; std::string prop; float vx=0,vy=0,vz=0; ss>>bone>>prop>>frame>>vx>>vy>>vz;
        int pr = (prop=="pos")?AnimPosition : (prop=="rot")?AnimRotation : (prop=="scale")?AnimScale : -1;
        if (pr<0) { err="animkey: prop debe ser pos|rot|scale"; return false; }
        BoneTrack& tr = a->animations[a->activeAnim]->TrackOf(bone);
        // cada componente es una CURVA propia -> se setea en las 3 (una por bloque: PropertyOf puede reallocar)
        { AnimProperty& ap = tr.PropertyOf(pr, AnimX); SetKeyCurve(ap, frame, vx); }
        { AnimProperty& ap = tr.PropertyOf(pr, AnimY); SetKeyCurve(ap, frame, vy); }
        { AnimProperty& ap = tr.PropertyOf(pr, AnimZ); SetKeyCurve(ap, frame, vz); }
        return true;
    }
    // ---- animkeys <bone> <pos|rot|scale> <from> <to> : vuelca los keyframes de esa propiedad, POR COMPONENTE ----
    if (cmd == "animkeys") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a || a->activeAnim<0) { err="animkeys: sin clip"; return false; }
        int bone=0, from=0, to=999999; std::string prop; ss>>bone>>prop>>from>>to;
        int pr = (prop=="pos")?AnimPosition : (prop=="rot")?AnimRotation : AnimScale;
        SkeletalAnimation* an = a->animations[a->activeAnim];
        const char* cn[3] = {"X","Y","Z"};
        for (size_t t=0;t<an->tracks.size();t++) if (an->tracks[t].bone==bone)
            for (size_t p=0;p<an->tracks[t].Properties.size();p++) if (an->tracks[t].Properties[p].Property==pr){
                AnimProperty& ap=an->tracks[t].Properties[p];
                int c = ap.component; if (c<0||c>2) c=0;
                for (size_t k=0;k<ap.keyframes.size();k++){ int f=ap.keyframes[k].frame; if(f<from||f>to) continue;
                    printf("      [key] bone=%d %s.%s f=%d = %.2f\n", bone, prop.c_str(), cn[c], f, ap.keyframes[k].value); }
            }
        return true;
    }
    // ---- skindump <frame> : skinnea el mesh activo y vuelca el desplazamiento (verifica que no explote) ----
    if (cmd == "skindump") {
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->skinArmature) { err="skindump: mesh sin skinArmature"; return false; }
        int f=1; ss>>f; CurrentFrame=f; m->lastSkinFrame=-999999;
        SkinMesh(m);
        if (!m->skinVertex) { err="skindump: sin skinVertex"; return false; }
        int nv=m->vertexSize; double maxd=0, sum=0;
        for (int i=0;i<nv;i++){ double dx=m->skinVertex[i*3]-m->vertex[i*3], dy=m->skinVertex[i*3+1]-m->vertex[i*3+1], dz=m->skinVertex[i*3+2]-m->vertex[i*3+2];
            double d=dx*dx+dy*dy+dz*dz; if(d>maxd)maxd=d; sum+=d; }
        printf("      [skin] f=%d nv=%d maxDelta=%.2f avgDelta=%.2f v0=(%.1f,%.1f,%.1f)->(%.1f,%.1f,%.1f)\n",
               f, nv, (float)(maxd>0?sqrt(maxd):0), (float)(nv?sqrt(sum/nv):0), // sqrt: __builtin_sqrt no existe en MSVC
               m->vertex[0],m->vertex[1],m->vertex[2], m->skinVertex[0],m->skinVertex[1],m->skinVertex[2]);
        return true;
    }
    // ---- xforms : world matrix de la malla activa y de su esqueleto (para cazar el OFFSET malla<->armature) ----
    if (cmd == "xforms") {
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->skinArmature) { err="xforms: mesh sin skinArmature"; return false; }
        Matrix4 MW, AW; m->GetWorldMatrix(MW); m->skinArmature->GetWorldMatrix(AW);
        printf("      [xf] mesh world T=(%.3f,%.3f,%.3f) diag=(%.3f,%.3f,%.3f)\n", MW.m[12],MW.m[13],MW.m[14], MW.m[0],MW.m[5],MW.m[10]);
        printf("      [xf] arm  world T=(%.3f,%.3f,%.3f) diag=(%.3f,%.3f,%.3f)\n", AW.m[12],AW.m[13],AW.m[14], AW.m[0],AW.m[5],AW.m[10]);
        printf("      [xf] mesh pos=(%.3f,%.3f,%.3f) scale=(%.3f,%.3f,%.3f)\n", m->pos.x,m->pos.y,m->pos.z, m->scale.x,m->scale.y,m->scale.z);
        printf("      [xf] arm  pos=(%.3f,%.3f,%.3f) scale=(%.3f,%.3f,%.3f)\n", m->skinArmature->pos.x,m->skinArmature->pos.y,m->skinArmature->pos.z, m->skinArmature->scale.x,m->skinArmature->scale.y,m->skinArmature->scale.z);
        return true;
    }
    // ---- bindcheck : compara el bind del FK-rest (NodeToYup del FK con Lcl de rest) contra el TransformLink real
    //      del FBX (b.head/b.bind). Si difieren, la malla (skinneada al TransformLink) queda OFFSET de los huesos FK. ----
    if (cmd == "bindcheck") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a) { err="bindcheck: sin armature activo"; return false; }
        int save=a->activeAnim; a->activeAnim=-1; a->lastPoseFrame=-999999;
        EvaluatePoseSkeleton(a, 1); // rest FK -> poseHead = NodeToYup(FK-rest.origin)
        a->activeAnim=save; a->lastPoseFrame=-999999;
        double sum=0; float worst=0; int worstB=-1, n=0;
        for (size_t i=0;i<a->bones.size();i++){
            if (!a->bones[i].hasSkin) continue;
            Vector3 tl(a->bones[i].bind.m[12], a->bones[i].bind.m[13], a->bones[i].bind.m[14]); // TransformLink origin
            float d=(a->bones[i].poseHead - tl).Length(); sum+=d; n++;
            if (d>worst){ worst=d; worstB=(int)i; }
        }
        printf("      [bind] bones=%d  |FK-rest - TransformLink| avg=%.3f worst=%.3f (%s)\n",
               n, n?sum/n:0.0, worst, worstB>=0?a->bones[worstB].name.c_str():"-");
        // pivots/offsets FBX: si son != 0, el FK debe aplicarlos (sino no coincide con el TransformLink)
        { int nPiv=0; for (size_t i=0;i<a->bones.size();i++){ W3dBone& b=a->bones[i];
            if (b.rotPivot.Length()>0.01f||b.rotOffset.Length()>0.01f||b.sclPivot.Length()>0.01f||b.postRot.Length()>0.01f) nPiv++; }
          printf("      [bind] huesos con pivot/offset/postRot != 0: %d de %d\n", nPiv, (int)a->bones.size());
          if (worstB>=0){ W3dBone& b=a->bones[worstB];
            printf("      [bind]   %s rotPivot=(%.2f,%.2f,%.2f) rotOffset=(%.2f,%.2f,%.2f) postRot=(%.2f,%.2f,%.2f) preRot=(%.2f,%.2f,%.2f)\n",
                b.name.c_str(), b.rotPivot.x,b.rotPivot.y,b.rotPivot.z, b.rotOffset.x,b.rotOffset.y,b.rotOffset.z,
                b.postRot.x,b.postRot.y,b.postRot.z, b.preRot.x,b.preRot.y,b.preRot.z); } }
        if (worstB>=0){ Vector3 tl(a->bones[worstB].bind.m[12],a->bones[worstB].bind.m[13],a->bones[worstB].bind.m[14]);
            printf("      [bind]   %s FK-rest=(%.2f,%.2f,%.2f) TransformLink=(%.2f,%.2f,%.2f)\n", a->bones[worstB].name.c_str(),
                   a->bones[worstB].poseHead.x,a->bones[worstB].poseHead.y,a->bones[worstB].poseHead.z, tl.x,tl.y,tl.z); }
        return true;
    }
    // ---- armdump : auto-encuentra el armature, evalua la pose REST y dumpea por hueso: parent, restR, origen del
    //      FK-rest (poseHead, espacio nodo) y origen del TransformLink (bind real). Ver si el FK-rest esta DISPARADO. ----
    if (cmd == "armdump") {
        Armature* a=NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::armature && !a) a=(Armature*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!a) { err="armdump: sin armature"; return false; }
        int save=a->activeAnim; a->activeAnim=-1; a->lastPoseFrame=-999999;
        EvaluatePoseSkeleton(a, 1); // rest FK -> poseHead = origen del FK-rest (espacio nodo)
        a->activeAnim=save; a->lastPoseFrame=-999999;
        int N=(int)a->bones.size();
        // bounding de los origenes FK-rest y de los TransformLink (para ver dispersion = "disparo")
        Vector3 fmn(1e9f,1e9f,1e9f), fmx(-1e9f,-1e9f,-1e9f), tmn(1e9f,1e9f,1e9f), tmx(-1e9f,-1e9f,-1e9f);
        for (int i=0;i<N;i++){ W3dBone& b=a->bones[i]; if(!b.hasSkin) continue;
            Vector3 fk=b.poseHead, tl(b.bind.m[12],b.bind.m[13],b.bind.m[14]);
            if(fk.x<fmn.x)fmn.x=fk.x; if(fk.y<fmn.y)fmn.y=fk.y; if(fk.z<fmn.z)fmn.z=fk.z;
            if(fk.x>fmx.x)fmx.x=fk.x; if(fk.y>fmx.y)fmx.y=fk.y; if(fk.z>fmx.z)fmx.z=fk.z;
            if(tl.x<tmn.x)tmn.x=tl.x; if(tl.y<tmn.y)tmn.y=tl.y; if(tl.z<tmn.z)tmn.z=tl.z;
            if(tl.x>tmx.x)tmx.x=tl.x; if(tl.y>tmx.y)tmx.y=tl.y; if(tl.z>tmx.z)tmx.z=tl.z; }
        printf("      [armdump] %d huesos. armPos=(%.2f,%.2f,%.2f) armScale=%.4f skinUsaBind=%d\n",
               N, a->pos.x,a->pos.y,a->pos.z, a->scale.x, a->skinUsesBind?1:0);
        printf("      [armdump] FK-rest bbox=(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)  TL bbox=(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)\n",
               fmn.x,fmn.y,fmn.z,fmx.x,fmx.y,fmx.z, tmn.x,tmn.y,tmn.z,tmx.x,tmx.y,tmx.z);
        int lim = N<12?N:12;
        for (int i=0;i<lim;i++){ W3dBone& b=a->bones[i];
            Vector3 tl(b.bind.m[12],b.bind.m[13],b.bind.m[14]);
            printf("      [armdump] %2d p=%2d restR=(%.0f,%.0f,%.0f) restT=(%.1f,%.1f,%.1f) FK=(%.1f,%.1f,%.1f) TL=(%.1f,%.1f,%.1f) '%s'\n",
                i, b.parent, b.restR.x,b.restR.y,b.restR.z, b.restT.x,b.restT.y,b.restT.z,
                b.poseHead.x,b.poseHead.y,b.poseHead.z, tl.x,tl.y,tl.z, b.name.c_str()); }
        // escala de las columnas de tlNode / restLcl de un hueso medio -> ver escala bakeada (rompe el delta)
        if (N > 3){ W3dBone& b=a->bones[3];
            float ts0=Vector3(b.tlNode.m[0],b.tlNode.m[1],b.tlNode.m[2]).Length(), ts1=Vector3(b.tlNode.m[4],b.tlNode.m[5],b.tlNode.m[6]).Length(), ts2=Vector3(b.tlNode.m[8],b.tlNode.m[9],b.tlNode.m[10]).Length();
            printf("      [armdump] reconstruirFK=%d  tlNode[3] escCols=(%.3f,%.3f,%.3f)  restS[3]=(%.3f,%.3f,%.3f)\n",
                a->skinRebuildFK?1:0, ts0,ts1,ts2, b.restS.x,b.restS.y,b.restS.z);
        }
        // FRAME ANIMADO: evaluar con el clip a un frame medio -> ver si el FK se DISPARA al animar (bbox gigante)
        if (save >= 0){
            a->lastPoseFrame=-999999; EvaluatePoseSkeleton(a, 8);
            Vector3 amn(1e9f,1e9f,1e9f), amx(-1e9f,-1e9f,-1e9f); float worst=0; int worstB=-1;
            for (int i=0;i<N;i++){ W3dBone& b=a->bones[i]; if(!b.hasSkin) continue; Vector3 fk=b.poseHead;
                if(fk.x<amn.x)amn.x=fk.x; if(fk.y<amn.y)amn.y=fk.y; if(fk.z<amn.z)amn.z=fk.z;
                if(fk.x>amx.x)amx.x=fk.x; if(fk.y>amx.y)amx.y=fk.y; if(fk.z>amx.z)amx.z=fk.z;
                if(fk.Length()>worst){worst=fk.Length();worstB=i;} }
            printf("      [armdump] FRAME 8 (animado) FK bbox=(%.0f,%.0f,%.0f)..(%.0f,%.0f,%.0f)  peor=%.0f (%s)\n",
                   amn.x,amn.y,amn.z,amx.x,amx.y,amx.z, worst, (worstB>=0)?a->bones[worstB].name.c_str():"-");
            a->lastPoseFrame=-999999;
        }
        // DIAG: bbox de la malla skinneada (local) + clusterTransform de un hueso -> ver el mismatch malla<->bind
        { Mesh* m=NULL; std::vector<Object*> st2; if(SceneCollection) st2.push_back(SceneCollection);
          while(!st2.empty()){ Object* o=st2.back(); st2.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m) m=(Mesh*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st2.push_back(o->Childrens[i]); }
          if (m && m->vertex){ Vector3 vmn(1e9f,1e9f,1e9f), vmx(-1e9f,-1e9f,-1e9f);
            for (int i=0;i<m->vertexSize;i++){ float x=m->vertex[i*3],y=m->vertex[i*3+1],z=m->vertex[i*3+2];
              if(x<vmn.x)vmn.x=x;if(y<vmn.y)vmn.y=y;if(z<vmn.z)vmn.z=z; if(x>vmx.x)vmx.x=x;if(y>vmx.y)vmx.y=y;if(z>vmx.z)vmx.z=z; }
            printf("      [armdump] MESH '%s' vertBbox=(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f) diag=%.1f\n",
              m->name.c_str(), vmn.x,vmn.y,vmn.z,vmx.x,vmx.y,vmx.z, (vmx-vmn).Length()); }
          if (N>3){ W3dBone& b=a->bones[3]; Matrix4& ct=b.clusterTransform;
            float cs0=Vector3(ct.m[0],ct.m[1],ct.m[2]).Length(), cs1=Vector3(ct.m[4],ct.m[5],ct.m[6]).Length(), cs2=Vector3(ct.m[8],ct.m[9],ct.m[10]).Length();
            printf("      [armdump] clusterTransform[3] t=(%.1f,%.1f,%.1f) escCols=(%.3f,%.3f,%.3f)\n", ct.m[12],ct.m[13],ct.m[14], cs0,cs1,cs2); }
        }
        return true;
    }
    // ---- skelexport <substr> <frame> <file> : activa el clip, evalua el frame y vuelca por hueso: idx parent
    //      headX headY headZ tailX tailY tailZ |poseT-restT|. Para dibujar el ESQUELETO (stick figure) y ver si la
    //      pose es coherente (persona) o basura, y cuantos huesos TRASLADAN (Tdelta del root motion). ----
    if (cmd == "skelexport") {
        std::string sub, path; int frame=1; ss>>sub>>frame>>path;
        if (path.empty()){ err="skelexport: uso: skelexport <substr> <frame> <file>"; return false; }
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        Armature* a=NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::armature && !a) a=(Armature*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!a){ err="skelexport: sin armature"; return false; }
        int clip=-1; for (size_t i=0;i<a->animations.size();i++) if (sub.empty()||a->animations[i]->name.find(sub)!=std::string::npos){ clip=(int)i; break; }
        if (clip<0){ err="skelexport: clip no encontrado"; return false; }
        ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=clip;
        CurrentFrame=frame; a->lastPoseFrame=-999999; EvaluatePoseSkeleton(a, frame);
        std::string dbg=W3dDebugFile(path); FILE* fp=fopen(dbg.c_str(),"w"); if(!fp){ err="skelexport: no pude abrir "+dbg; return false; }
        int nT=0;
        for (size_t i=0;i<a->bones.size();i++){ W3dBone& b=a->bones[i];
            float dt=(b.poseT-b.restT).Length(); if (dt>0.5f) nT++;
            fprintf(fp,"%d %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", (int)i, b.parent,
                b.poseHead.x,b.poseHead.y,b.poseHead.z, b.poseTail.x,b.poseTail.y,b.poseTail.z, dt); }
        fclose(fp);
        printf("      [skelexport] clip='%s' f=%d bones=%d huesosQueTrasladan(dt>0.5)=%d -> %s\n",
               a->animations[clip]->name.c_str(), frame, (int)a->bones.size(), nT, path.c_str());
        return true;
    }
    // ---- animtrace <substr> : reproduce el clip SECUENCIALMENTE (2 vueltas, como el play) y por frame vuelca el bbox
    //      del esqueleto + la deformacion max de la malla. Detecta: (a) acumulacion (vuelta2 != vuelta1), (b) explosion
    //      de la deformacion (maxDelta gigante = "super deforme"), (c) sin root motion (bbox centro fijo). ----
    if (cmd == "animtrace") {
        std::string sub; std::getline(ss, sub);
        { size_t p=sub.find_first_not_of(" \t"); sub = (p==std::string::npos)?"":sub.substr(p); }
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        Mesh* m=NULL; Armature* a=NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m){ m=(Mesh*)o; a=m->skinArmature; }
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!m || !a) { err="animtrace: sin malla skinneada"; return false; }
        int clip=-1; for (size_t i=0;i<a->animations.size();i++) if (sub.empty()||a->animations[i]->name.find(sub)!=std::string::npos){ clip=(int)i; break; }
        if (clip<0){ err="animtrace: clip no encontrado"; return false; }
        ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=clip;
        SkeletalAnimation* an=a->animations[clip];
        int f0=an->startFrame, f1=an->endFrame; if (f1<=f0) f1=f0+12;
        printf("      [animtrace] clip[%d]='%s' start=%d end=%d fps=%d\n", clip, an->name.c_str(), f0, f1, an->FrameRate);
        for (int turn=0; turn<2; turn++){
            for (int f=f0; f<=f1; f++){
                CurrentFrame=f; a->lastPoseFrame=-999999; m->lastSkinFrame=-999999; m->skinPoseSerial=0; a->poseSerial++;
                SkinMesh(m);
                // bbox del esqueleto (poseHead) + peor largo
                Vector3 mn(1e9f,1e9f,1e9f), mx(-1e9f,-1e9f,-1e9f); float worst=0; int wb=-1;
                for (size_t i=0;i<a->bones.size();i++){ if(!a->bones[i].hasSkin) continue; Vector3 h=a->bones[i].poseHead;
                    if(h.x<mn.x)mn.x=h.x;if(h.y<mn.y)mn.y=h.y;if(h.z<mn.z)mn.z=h.z; if(h.x>mx.x)mx.x=h.x;if(h.y>mx.y)mx.y=h.y;if(h.z>mx.z)mx.z=h.z;
                    if(h.Length()>worst){worst=h.Length();wb=(int)i;} }
                // deformacion de la malla: max|skinVertex - vertex|
                double maxd=0; if (m->skinVertex) for (int i=0;i<m->vertexSize;i++){
                    double dx=m->skinVertex[i*3]-m->vertex[i*3],dy=m->skinVertex[i*3+1]-m->vertex[i*3+1],dz=m->skinVertex[i*3+2]-m->vertex[i*3+2];
                    double d=dx*dx+dy*dy+dz*dz; if(d>maxd)maxd=d; }
                if (f==f0 || f==(f0+f1)/2 || f==f1)
                    printf("      [animtrace] v%d f=%d skelBbox=(%.0f,%.0f,%.0f)..(%.0f,%.0f,%.0f) peorHueso=%.0f(%s) maxDeform=%.1f\n",
                        turn, f, mn.x,mn.y,mn.z,mx.x,mx.y,mx.z, worst, wb>=0?a->bones[wb].name.c_str():"-", (float)sqrt(maxd));
            }
        }
        return true;
    }
    // ---- rootmotion <substr> : busca el clip cuyo nombre contiene <substr>, lo activa (gating) y por varios frames
    //      vuelca los 3 huesos con mayor |poseT-restT| (= donde vive el ROOT MOTION del Lcl Translation) + su poseHead.
    //      Sirve para ver si la traslacion animada existe en el Lcl y a que ESCALA (para el Tdelta del biped). ----
    if (cmd == "rootmotion") {
        std::string sub; std::getline(ss, sub);
        { size_t p=sub.find_first_not_of(" \t"); sub = (p==std::string::npos)?"":sub.substr(p); }
        Armature* a=NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::armature && !a) a=(Armature*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!a) { err="rootmotion: sin armature"; return false; }
        int clipIdx=-1;
        for (size_t i=0;i<a->animations.size();i++){ if (sub.empty() || a->animations[i]->name.find(sub)!=std::string::npos){ clipIdx=(int)i; break; } }
        if (clipIdx<0) { err="rootmotion: clip no encontrado ('"+sub+"')"; return false; }
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=clipIdx;
        SkeletalAnimation* an=a->animations[clipIdx];
        printf("      [rootm] clip[%d]='%s' start=%d end=%d fps=%d figureScale=%.3f\n",
               clipIdx, an->name.c_str(), an->startFrame, an->endFrame, an->FrameRate, a->figureScale);
        int f0 = an->startFrame, f1 = an->endFrame; if (f1<=f0) f1=f0+12;
        int frames[5]; for (int k=0;k<5;k++) frames[k]=f0 + (f1-f0)*k/4;
        for (int k=0;k<5;k++){ int f=frames[k]; a->lastPoseFrame=-999999; EvaluatePoseSkeleton(a, f);
            // top-3 huesos por |poseT-restT|
            int b0=-1,b1=-1,b2=-1; float d0=-1,d1=-1,d2=-1;
            for (size_t i=0;i<a->bones.size();i++){ float d=(a->bones[i].poseT - a->bones[i].restT).Length();
                if (d>d0){ d2=d1;b2=b1; d1=d0;b1=b0; d0=d;b0=(int)i; }
                else if (d>d1){ d2=d1;b2=b1; d1=d;b1=(int)i; }
                else if (d>d2){ d2=d;b2=(int)i; } }
            printf("      [rootm] f=%d:\n", f);
            int bs[3]={b0,b1,b2};
            for (int j=0;j<3;j++){ int i=bs[j]; if(i<0) continue; W3dBone& b=a->bones[i];
                printf("      [rootm]   #%d '%s' |dT|=%.2f restT=(%.2f,%.2f,%.2f) poseT=(%.2f,%.2f,%.2f) poseHead=(%.1f,%.1f,%.1f)\n",
                    i, b.name.c_str(), (b.poseT-b.restT).Length(), b.restT.x,b.restT.y,b.restT.z,
                    b.poseT.x,b.poseT.y,b.poseT.z, b.poseHead.x,b.poseHead.y,b.poseHead.z); }
        }
        return true;
    }
    // ---- posekey : posa el hueso 5 (poseR=Y45), inserta keyframe en frame 10, re-evalua y verifica el roundtrip ----
    if (cmd == "posekey") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a || a->bones.size() < 6) { err="posekey: sin armature (o <6 huesos)"; return false; }
        a->activeBone = 5; a->bones[5].select = true;
        CurrentFrame = 10; a->lastPoseFrame = -999999; EvaluatePoseSkeleton(a, 10); // pose base del frame
        a->bones[5].poseR = a->bones[5].poseR + Vector3(0, 45, 0); // posar: +45 en Y
        a->poseDirty = true;
        InsertKeyframeSkeleton(a); // guarda la pose en la curva
        // re-evaluar DESDE la curva en frame 10 -> debe reproducir el poseR guardado
        a->lastPoseFrame = -999999; a->poseDirty = false;
        Vector3 before = a->bones[5].poseR;
        EvaluatePoseSkeleton(a, 10);
        printf("      [posekey] bone5 poseR guardado=(%.1f,%.1f,%.1f) reevaluado=(%.1f,%.1f,%.1f) clips=%d\n",
               before.x,before.y,before.z, a->bones[5].poseR.x,a->bones[5].poseR.y,a->bones[5].poseR.z, (int)a->animations.size());
        return true;
    }
    // ---- rigidcheck <frame> : mide si cada PIEZA (vertex group) se deforma RIGIDA (preserva forma). Un skinA con
    //      getScale/shear mal distorsiona la pieza aunque su CENTRO quede en el hueso (el drama de LISA). ratio~1 = rigido. ----
    if (cmd == "rigidcheck") {
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->skinArmature) { err="rigidcheck: mesh sin skinArmature"; return false; }
        int f=20; ss>>f; CurrentFrame=f; m->lastSkinFrame=-999999; SkinMesh(m);
        if (!m->skinVertex) { err="rigidcheck: sin skinVertex"; return false; }
        int nv=m->vertexSize;
        std::map<int,int> rep; for (int ri=0; ri<nv; ri++) if (!rep.count(m->vertCtrlPoint[ri])) rep[m->vertCtrlPoint[ri]]=ri;
        double sumR=0; int nPairs=0; double worst=0; int worstG=-1;
        for (size_t g=0; g<m->vertexGroups.size(); g++){ VertexGroup* vg=m->vertexGroups[g];
            // pares de verts DENTRO de la pieza: dist skinneada / dist bind (deberia ser ~1 si es rigido)
            std::vector<int> ris; for (size_t j=0;j<vg->verts.size();j++){ std::map<int,int>::iterator it=rep.find(vg->verts[j]); if (it!=rep.end()) ris.push_back(it->second); }
            double gR=0; int gN=0;
            for (size_t a=0;a<ris.size() && a<40;a++) for (size_t b=a+1;b<ris.size() && b<40;b++){
                int ra=ris[a], rb=ris[b];
                double bx=m->vertex[ra*3]-m->vertex[rb*3], by=m->vertex[ra*3+1]-m->vertex[rb*3+1], bz=m->vertex[ra*3+2]-m->vertex[rb*3+2];
                double sx=m->skinVertex[ra*3]-m->skinVertex[rb*3], sy=m->skinVertex[ra*3+1]-m->skinVertex[rb*3+1], sz=m->skinVertex[ra*3+2]-m->skinVertex[rb*3+2];
                double db=sqrt(bx*bx+by*by+bz*bz), ds=sqrt(sx*sx+sy*sy+sz*sz);
                if (db>1e-3){ double r=ds/db; sumR+=r; nPairs++; gR+=r; gN++; } }
            if (gN>0){ double avg=gR/gN; double dev=avg>1?avg-1:1-avg; if (dev>worst){ worst=dev; worstG=(int)g; } }
        }
        printf("      [rigid] f=%d pares=%d ratioAvg=%.3f (1.0=rigido perfecto) peorGrupo='%s' devRatio=%.3f\n",
               f, nPairs, nPairs?sumR/nPairs:0.0, worstG>=0?m->vertexGroups[worstG]->name.c_str():"-", worst);
        return true;
    }
    // ---- matdump : escala de skinA / skinMatrix / bind / clusterTransform para ubicar la escala 0.01 de LISA ----
    if (cmd == "matdump") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a || a->bones.size()<6) { err="matdump: sin armature"; return false; }
        a->lastPoseFrame=-999999; EvaluatePoseSkeleton(a, 20);
        for (int bi=3; bi<6 && bi<(int)a->bones.size(); bi++){ W3dBone& b=a->bones[bi];
            // escala aproximada = largo de la columna X (col-major m[0..2])
            #define COLLEN(M,c) sqrt((double)M.m[(c)*4]*M.m[(c)*4]+(double)M.m[(c)*4+1]*M.m[(c)*4+1]+(double)M.m[(c)*4+2]*M.m[(c)*4+2])
            printf("      [mat] %s bind|X|=%.3f cluster|X|=%.3f skinA|X|=%.3f skinMatrix|X|=%.3f\n",
                   b.name.c_str(), COLLEN(b.bind,0), COLLEN(b.clusterTransform,0), COLLEN(b.skinA,0), COLLEN(b.skinMatrix,0));
            // worldFK = skinMatrix * inv(skinA)
            Matrix4 wf = b.skinMatrix * b.skinA.Inverse();
            printf("      [mat]   worldFK|X|=%.3f restS=(%.2f,%.2f,%.2f) poseS=(%.2f,%.2f,%.2f) restT=(%.0f,%.0f,%.0f)\n",
                   COLLEN(wf,0), b.restS.x,b.restS.y,b.restS.z, b.poseS.x,b.poseS.y,b.poseS.z, b.restT.x,b.restT.y,b.restT.z);
        }
        return true;
    }
    // ---- eulertest : roundtrip euler->matriz->euler (verifica SkelMatRotEuler / SkelMatrixToEulerFBX del transform de pose) ----
    if (cmd == "eulertest") {
        Vector3 cases[4] = { Vector3(30,-45,60), Vector3(10,20,30), Vector3(-80,15,-25), Vector3(0,89,0) };
        for (int i=0;i<4;i++){ Vector3 e=cases[i]; Matrix4 M=SkelMatRotEuler(e,0); Vector3 o=SkelMatrixToEulerFBX(M,0);
            // re-armar desde la salida y comparar las MATRICES (el euler puede diferir por equivalencia +-360/gimbal)
            Matrix4 M2=SkelMatRotEuler(o,0); float d=0; for(int k=0;k<16;k++){ float df=M.m[k]-M2.m[k]; d+=df*df; }
            printf("      [euler] in=(%.1f,%.1f,%.1f) out=(%.1f,%.1f,%.1f) matDiff=%.4f\n", e.x,e.y,e.z, o.x,o.y,o.z, d); }
        return true;
    }
    // ---- skinformula <0|1> : elige la formula de skinning (A/B testing headless) ----
    if (cmd == "skinformula") { int n=1; ss>>n; g_skinFormula = n; return true; }
    // ---- skincheck <frame> : POR HUESO, distancia del centroide (ponderado) de sus vertices skinneados al
    //      segmento del hueso animado. Si el skinning es correcto, cada grupo queda PEGADO a su hueso.
    //      'rest' = misma medida en bind (verts originales vs hueso en FK-rest): baseline del archivo. ----
    if (cmd == "skincheck") {
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (!m || !m->skinArmature) { err="skincheck: mesh sin skinArmature"; return false; }
        Armature* a = m->skinArmature;
        int f=1; ss>>f;
        int nv = m->vertexSize;
        if ((int)m->vertCtrlPoint.size() < nv) { err="skincheck: sin vertCtrlPoint"; return false; }
        // representante render-vert de cada control-point (posiciones duplicadas por corner son identicas)
        std::map<int,int> rep;
        for (int ri=0; ri<nv; ri++) if (!rep.count(m->vertCtrlPoint[ri])) rep[m->vertCtrlPoint[ri]] = ri;
        // pose BIND -> baseline. Si el skinning usa el TransformLink real (banana), el bind es b.head/b.tail
        // (donde fue skinneada la malla), NO la Lcl-rest del FK. Sino (LISA) el baseline es el FK-rest.
        int animSave = a->activeAnim; a->activeAnim = -1; a->lastPoseFrame = -999999;
        EvaluatePoseSkeleton(a, f);
        std::vector<Vector3> rH(a->bones.size()), rT(a->bones.size());
        for (size_t b=0;b<a->bones.size();b++){
            if (a->skinUsesBind){ rH[b]=a->bones[b].head; rT[b]=a->bones[b].tail; }   // bind real (TransformLink)
            else               { rH[b]=a->bones[b].poseHead; rT[b]=a->bones[b].poseTail; } // FK-rest (LISA)
        }
        // pose ANIMADA + skin
        a->activeAnim = animSave; a->lastPoseFrame = -999999; m->lastSkinFrame = -999999;
        CurrentFrame = f;
        SkinMesh(m);
        if (!m->skinVertex) { err="skincheck: sin skinVertex"; return false; }
        // por vertex group (= hueso): centroides ponderados, raw y skinneado (NodeToYup = (x,z,-y) como el display)
        double sumErr=0, sumRest=0; int nb=0; float worstE=-1; std::string worstN;
        for (size_t g=0; g<m->vertexGroups.size(); g++){
            VertexGroup* vg = m->vertexGroups[g];
            int bi=-1; for (size_t b=0;b<a->bones.size();b++) if (a->bones[b].name==vg->name){ bi=(int)b; break; }
            if (bi<0) continue;
            Vector3 accS(0,0,0), accR(0,0,0); float wsum=0;
            for (size_t j=0;j<vg->verts.size() && j<vg->weights.size();j++){
                std::map<int,int>::iterator it = rep.find(vg->verts[j]); if (it==rep.end()) continue;
                int ri = it->second; float w = vg->weights[j];
                accS += Vector3(m->skinVertex[ri*3],m->skinVertex[ri*3+1],m->skinVertex[ri*3+2])*w;
                accR += Vector3(m->vertex[ri*3],   m->vertex[ri*3+1],   m->vertex[ri*3+2])*w;
                wsum += w;
            }
            if (wsum < 0.01f) continue;
            accS = accS*(1.0f/wsum); accR = accR*(1.0f/wsum);
            Vector3 pS(accS.x, accS.z, -accS.y), pR(accR.x, accR.z, -accR.y); // NodeToYup
            float eA = ScriptDistSeg(pS, a->bones[bi].poseHead, a->bones[bi].poseTail);
            float eR = ScriptDistSeg(pR, rH[bi], rT[bi]);
            sumErr+=eA; sumRest+=eR; nb++;
            if (eA > worstE){ worstE = eA; worstN = vg->name; }
            if (eA > 15.0f) printf("      [skchk] %-16s w=%.0f rest=%.1f anim=%.1f\n", vg->name.c_str(), wsum, eR, eA);
        }
        printf("      [skchk] f=%d formula=%d bones=%d restAvg=%.2f animAvg=%.2f worst=%.1f (%s)\n",
               f, g_skinFormula, nb, nb?sumRest/nb:0.0, nb?sumErr/nb:0.0, worstE, worstN.c_str());
        // ---- caza de VERTICES SUELTOS: sin peso (quedan en bind -> spikes) o lejos de TODO hueso ----
        { std::vector<float> wTot(nv, 0.0f); int cpMax=-1, gvMax=-1;
          for (int ri=0; ri<nv; ri++) if (m->vertCtrlPoint[ri] > cpMax) cpMax = m->vertCtrlPoint[ri];
          std::map<int,float> cpWt;
          for (size_t g=0; g<m->vertexGroups.size(); g++){ VertexGroup* vg=m->vertexGroups[g];
              for (size_t j=0;j<vg->verts.size() && j<vg->weights.size();j++){
                  if (vg->verts[j] > gvMax) gvMax = vg->verts[j];
                  cpWt[vg->verts[j]] += vg->weights[j]; } }
          int noWeight=0; for (int ri=0; ri<nv; ri++){ std::map<int,float>::iterator it=cpWt.find(m->vertCtrlPoint[ri]);
              wTot[ri] = (it!=cpWt.end())?it->second:0.0f; if (wTot[ri] < 0.01f) noWeight++; }
          int flying=0; float worstPer=0; int worstRi=-1;
          for (int ri=0; ri<nv; ri++){
              Vector3 p(m->skinVertex[ri*3], m->skinVertex[ri*3+2], -m->skinVertex[ri*3+1]); // NodeToYup
              float mind=1e9f;
              for (size_t b=0;b<a->bones.size();b++){ float d=ScriptDistSeg(p, a->bones[b].poseHead, a->bones[b].poseTail); if (d<mind) mind=d; }
              if (mind > 40.0f){ flying++; if (mind>worstPer){ worstPer=mind; worstRi=ri; } }
          }
          printf("      [skchk] nv=%d sinPeso=%d voladores(>40)=%d peor=%.1f cpMax=%d grpVertMax=%d\n",
                 nv, noWeight, flying, worstPer, cpMax, gvMax);
          // ---- MULTI-HUESO: cp -> lista de (hueso,peso). Aisla los verts influidos por >=2 huesos y mide
          //      su distancia a SUS PROPIOS huesos (no al mas cercano). Es lo que se ve romperse (rodillas/codos). ----
          { std::map<int, std::vector<std::pair<int,float> > > cpB;
            for (size_t g=0; g<m->vertexGroups.size(); g++){ VertexGroup* vg=m->vertexGroups[g];
                int bi=-1; for (size_t b=0;b<a->bones.size();b++) if (a->bones[b].name==vg->name){ bi=(int)b; break; }
                if (bi<0) continue;
                for (size_t j=0;j<vg->verts.size() && j<vg->weights.size();j++)
                    if (vg->weights[j] > 0.001f) cpB[vg->verts[j]].push_back(std::make_pair(bi, vg->weights[j])); }
            int nMulti=0, nBadMulti=0; float worstM=0; int worstMri=-1; double sumDevM=0;
            for (int ri=0; ri<nv; ri++){
                std::map<int, std::vector<std::pair<int,float> > >::iterator it=cpB.find(m->vertCtrlPoint[ri]);
                if (it==cpB.end() || it->second.size() < 2) continue; // solo multi-hueso
                nMulti++;
                // hueso PRIMARIO (mayor peso) del vert
                int bi=it->second[0].first; float wmax=it->second[0].second;
                for (size_t k=1;k<it->second.size();k++) if (it->second[k].second>wmax){ wmax=it->second[k].second; bi=it->second[k].first; }
                Vector3 pS(m->skinVertex[ri*3], m->skinVertex[ri*3+2], -m->skinVertex[ri*3+1]); // NodeToYup skin
                Vector3 pR(m->vertex[ri*3],    m->vertex[ri*3+2],    -m->vertex[ri*3+1]);        // NodeToYup bind
                // DEV = cuanto cambia su distancia al hueso primario (rest vs anim). Un vert bien skinneado la conserva.
                float dev = ScriptDistSeg(pS, a->bones[bi].poseHead, a->bones[bi].poseTail)
                          - ScriptDistSeg(pR, rH[bi], rT[bi]);
                if (dev<0) dev=-dev; sumDevM += dev;
                if (dev > 10.0f){ nBadMulti++; if (dev>worstM){ worstM=dev; worstMri=ri; } }
            }
            printf("      [skchk] MULTI-hueso=%d devAvg=%.2f rotos(dev>10)=%d peor=%.1f\n",
                   nMulti, nMulti?sumDevM/nMulti:0.0, nBadMulti, worstM);
            if (worstMri>=0){ int cp=m->vertCtrlPoint[worstMri];
                printf("      [skchk]   peorMulti ri=%d cp=%d skin=(%.1f,%.1f,%.1f)\n", worstMri, cp,
                       m->skinVertex[worstMri*3],m->skinVertex[worstMri*3+1],m->skinVertex[worstMri*3+2]);
                std::map<int, std::vector<std::pair<int,float> > >::iterator it=cpB.find(cp);
                if (it!=cpB.end()) for (size_t k=0;k<it->second.size();k++)
                    printf("      [skchk]     hueso '%s' w=%.3f\n", a->bones[it->second[k].first].name.c_str(), it->second[k].second); }
          }
          // DISPERSION RIGIDA: un vert dominado (>90%) por UN hueso conserva su distancia al hueso al animar
          // (la rotacion preserva distancias). dev = |dist(skin, huesoAnim) - dist(raw, huesoRest)|. Si es alta,
          // ese vert recibe la matriz EQUIVOCADA (mapeo de pesos roto) aunque el centroide del grupo este bien.
          { std::map<int, std::pair<int,float> > cpBest; // cp -> (huesoDominante, wMax)
            for (size_t g=0; g<m->vertexGroups.size(); g++){ VertexGroup* vg=m->vertexGroups[g];
                int bi=-1; for (size_t b=0;b<a->bones.size();b++) if (a->bones[b].name==vg->name){ bi=(int)b; break; }
                if (bi<0) continue;
                for (size_t j=0;j<vg->verts.size() && j<vg->weights.size();j++){
                    std::map<int,std::pair<int,float> >::iterator it=cpBest.find(vg->verts[j]);
                    if (it==cpBest.end() || vg->weights[j] > it->second.second) cpBest[vg->verts[j]] = std::make_pair(bi, vg->weights[j]); } }
            int nDom=0, nBad=0; double sumDev=0; float worstDev=0; int worstB=-1;
            for (int ri=0; ri<nv; ri++){
                std::map<int,std::pair<int,float> >::iterator it=cpBest.find(m->vertCtrlPoint[ri]);
                if (it==cpBest.end() || wTot[ri]<0.01f || it->second.second/wTot[ri] < 0.9f) continue;
                int bi = it->second.first; nDom++;
                Vector3 pS(m->skinVertex[ri*3], m->skinVertex[ri*3+2], -m->skinVertex[ri*3+1]);
                Vector3 pR(m->vertex[ri*3],    m->vertex[ri*3+2],    -m->vertex[ri*3+1]);
                float dev = ScriptDistSeg(pS, a->bones[bi].poseHead, a->bones[bi].poseTail)
                          - ScriptDistSeg(pR, rH[bi], rT[bi]);
                if (dev < 0) dev = -dev;
                sumDev += dev; if (dev > 10.0f) nBad++;
                if (dev > worstDev){ worstDev = dev; worstB = bi; }
            }
            printf("      [skchk] dominados=%d devAvg=%.2f devMal(>10)=%d worstDev=%.1f (%s)\n",
                   nDom, nDom?sumDev/nDom:0.0, nBad, worstDev, worstB>=0?a->bones[worstB].name.c_str():"-");
          }
          if (worstRi>=0){ int cp=m->vertCtrlPoint[worstRi];
              printf("      [skchk] peorVert ri=%d cp=%d wTot=%.2f raw=(%.1f,%.1f,%.1f) skin=(%.1f,%.1f,%.1f)\n",
                     worstRi, cp, wTot[worstRi], m->vertex[worstRi*3],m->vertex[worstRi*3+1],m->vertex[worstRi*3+2],
                     m->skinVertex[worstRi*3],m->skinVertex[worstRi*3+1],m->skinVertex[worstRi*3+2]);
              // que grupos pesan ese cp
              for (size_t g=0; g<m->vertexGroups.size(); g++){ VertexGroup* vg=m->vertexGroups[g];
                  for (size_t j=0;j<vg->verts.size() && j<vg->weights.size();j++)
                      if (vg->verts[j]==cp) printf("      [skchk]   grupo '%s' w=%.3f\n", vg->name.c_str(), vg->weights[j]); }
          }
        }
        return true;
    }
    // ---- animpose <frame> : evalua la pose por FK y vuelca poseHead/poseTail de cada hueso ----
    // ---- posedump <armature> <clip> <f0> <f1> : cabeza (espacio del armature) de cada hueso en cada frame del clip,
    //      para comparar la reproduccion de Whisk3D contra la pose de la fuente (glTF) numero a numero ----
    // ---- shapeinfo <malla> : sus shape keys + cuanto se mueve el skin con los pesos de AHORA (max, mm) ----
    // ---- shapeset <malla> <k> <peso> : pone el peso de la forma k ----
    if (cmd == "shapeinfo" || cmd == "shapeset") {
        std::string name; ss >> name;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = cmd + ": no hay una malla '" + name + "'"; return false; }
        Mesh* m = (Mesh*)o;
        if (cmd == "shapeset") { int k = 0; float w = 0; ss >> k >> w; m->SetShapeWeight(k, w);
            printf("      [shapeset] '%s' forma %d = %g\n", name.c_str(), k, w); return true; }
        extern void SkinMesh(Mesh*);
        std::vector<float> before;
        { std::vector<float> guard = m->shapeWeights; m->shapeWeights.assign(m->shapeKeys.size(), 0.0f); m->shapeSerial++;
          SkinMesh(m); if (m->skinVertex) before.assign(m->skinVertex, m->skinVertex + m->vertexSize * 3);
          m->shapeWeights = guard; m->shapeSerial++; }
        SkinMesh(m);
        float mx = 0; int moved = 0;
        if (m->skinVertex && (int)before.size() == m->vertexSize * 3)
            for (int i = 0; i < m->vertexSize; i++) {
                float dx = m->skinVertex[i*3]-before[i*3], dy = m->skinVertex[i*3+1]-before[i*3+1], dz = m->skinVertex[i*3+2]-before[i*3+2];
                float d = sqrtf(dx*dx+dy*dy+dz*dz); if (d > 1e-6f) moved++; if (d > mx) mx = d; }
        printf("      [shapeinfo] '%s' %d formas, skin %s | con los pesos de ahora se mueven %d verts, max %.2f mm\n",
               name.c_str(), (int)m->shapeKeys.size(), m->skinArmature ? "si" : "no", moved, mx * 1000.0f);
        for (size_t k = 0; k < m->shapeKeys.size() && k < 4; k++)
            printf("      [shapeinfo]   %s: %d puntos\n", m->shapeKeys[k].name.c_str(), (int)m->shapeKeys[k].idx.size());
        return true;
    }
    if (cmd == "posedump") {
        std::string arm, clip; int f0 = 0, f1 = 0; ss >> arm >> clip >> f0 >> f1;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, arm) : NULL;
        if (!o || o->getType() != ObjectType::armature) { err = "posedump: no hay armature '" + arm + "'"; return false; }
        Armature* a = (Armature*)o;
        int ci = -1; for (size_t i = 0; i < a->animations.size(); i++) if (a->animations[i]->name == clip) ci = (int)i;
        if (ci < 0) { err = "posedump: el armature no tiene el clip '" + clip + "'"; return false; }
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = ci; a->layers.clear();
        for (int f = f0; f <= f1; f++) {
            a->poseDirty = true; a->lastPoseFrame = -999999; CurrentFrame = f; EvaluatePoseSkeleton(a, f);
            for (size_t b = 0; b < a->bones.size(); b++)
                printf("POSE %d %d %.5f %.5f %.5f\n", f, (int)b, a->bones[b].poseHead.x, a->bones[b].poseHead.y, a->bones[b].poseHead.z);
        }
        return true;
    }
    if (cmd == "animpose") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a) { err="animpose: sin armature activo"; return false; }
        int frame=1; ss>>frame;
        EvaluatePoseSkeleton(a, frame);
        for (size_t i=0;i<a->bones.size();i++)
            printf("      [pose] %s f=%d head=(%.2f,%.2f,%.2f) tail=(%.2f,%.2f,%.2f)\n",
                   a->bones[i].name.c_str(), frame,
                   a->bones[i].poseHead.x,a->bones[i].poseHead.y,a->bones[i].poseHead.z,
                   a->bones[i].poseTail.x,a->bones[i].poseTail.y,a->bones[i].poseTail.z);
        return true;
    }
    // ---- anim <add|del|up|down|count|list|rename <txt>> : gestion de clips del armature activo ----
    if (cmd == "anim") {
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : NULL;
        if (!a) { err = "no hay armature activo"; return false; }
        std::string sub; ss >> sub;
        if (sub == "add")       CreateAnimation(a);
        else if (sub == "dup")  DuplicateActiveAnimation(a);
        // del/up/down van por el UNDO (los botones de la tarjeta Animation hacen lo mismo):
        // corren los indices de animations[] y hay que remapear los destinos de rename. Ver Undo.h
        else if (sub == "of")  UndoDeleteClipArm(a);
        else if (sub == "up")   UndoMoveClipArm(a, a->activeAnim, a->activeAnim - 1);
        else if (sub == "down") UndoMoveClipArm(a, a->activeAnim, a->activeAnim + 1);
        else if (sub == "count") printf("      [anim] count=%d active=%d\n", (int)a->animations.size(), a->activeAnim);
        else if (sub == "list") { for (size_t i=0;i<a->animations.size();i++){ SkeletalAnimation* an=a->animations[i];
                                      int nkf=0; for(size_t t=0;t<an->tracks.size();t++) for(size_t p=0;p<an->tracks[t].Properties.size();p++) nkf+=(int)an->tracks[t].Properties[p].keyframes.size();
                                      printf("      [anim] %d: '%s' fps=%d start=%d end=%d tracks=%d keys=%d\n",
                                             (int)i, an->name.c_str(), an->FrameRate, an->startFrame, an->endFrame, (int)an->tracks.size(), nkf); } }
        else if (sub == "rename") { std::string nm; std::getline(ss, nm);
                                    size_t p=nm.find_first_not_of(" \t"); if(p!=std::string::npos) nm=nm.substr(p);
                                    if (a->activeAnim>=0 && a->activeAnim<(int)a->animations.size()) a->animations[a->activeAnim]->name = nm; }
        else { err = "subcomando anim desconocido: '"+sub+"'"; return false; }
        return true;
    }

    if (cmd == "skinbench") {
        int nf=200; ss>>nf; if(nf<1)nf=1;
        Mesh* found=NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty() && !found){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature) found=(Mesh*)o;
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        if (!found) { err="skinbench: no hay malla con skinArmature"; return false; }
        Armature* a=found->skinArmature;
        // DIAGNOSTICO de dedup: skinnea 1 vez (arma el CSR) y reporta render-verts vs control-points UNICOS + influencias.
        // El ratio render/ctrl mide cuanto se ahorraria skinneando por control-point (verts que comparten CP = mismo bind).
        { CurrentFrame=1; a->lastPoseFrame=-999999; found->lastSkinFrame=-999999; SkinMesh(found);
          int nvd=found->vertexSize, nCtrl=0;
          for (int i=0;i<nvd && i<(int)found->vertCtrlPoint.size(); i++) if (found->vertCtrlPoint[i]+1>nCtrl) nCtrl=found->vertCtrlPoint[i]+1;
          std::vector<char> seen(nCtrl>0?nCtrl:1,0); int cpUsed=0;
          for (int i=0;i<nvd && i<(int)found->vertCtrlPoint.size(); i++){ int c=found->vertCtrlPoint[i]; if(c>=0&&c<nCtrl&&!seen[c]){seen[c]=1;cpUsed++;} }
          int totInf=(int)found->skinCpBone.size(), cpsWeight=0;
          for (int c=0;c+1<(int)found->skinCpOff.size(); c++) if (found->skinCpOff[c+1]>found->skinCpOff[c]) cpsWeight++;
          printf("      [skinbench-diag] nv(render)=%d  ctrlPoints(unicos)=%d  ratio=%.2fx  influencias(por-CP)=%d (avg %.2f/CP)  cpsConPeso=%d\n",
                 nvd, cpUsed, cpUsed>0?(float)nvd/(float)cpUsed:0.0f, totInf, cpsWeight>0?(float)totInf/cpsWeight:0.0f, cpsWeight); }
        clock_t t0=clock();
        for (int f=0; f<nf; f++){
            CurrentFrame = 1 + (f % 30);            // varia el frame -> fuerza re-FK + re-skin
            a->lastPoseFrame=-999999; found->lastSkinFrame=-999999;
            SkinMesh(found);
        }
        clock_t t1=clock();
        double ms = 1000.0*(double)(t1-t0)/CLOCKS_PER_SEC;
        printf("      [skinbench] malla='%s' nv=%d bones=%d frames=%d -> %.2f ms total, %.3f ms/frame\n",
               found->name.c_str(), found->vertexSize, (int)a->bones.size(), nf, ms, ms/nf);
        return true;
    }
    // ---- autocull <0|1> : interruptor A/B del autocull por frustum de las mallas (Mesh::RenderObject). ----
    if (cmd == "autocull") {
        int on = 1; ss >> on;
        extern bool g_meshAutocull;
        g_meshAutocull = (on != 0);
        printf("      [autocull] %s\n", g_meshAutocull ? "ON" : "OFF");
        return true;
    }
    // ---- cullprobe : renderiza una vez y vuelca la vista bindeada + el test del hook con un AABB
    //      unitario en el origen (debug del autocull: con que frustum esta decidiendo). ----
    if (cmd == "cullprobe") {
        if (rootViewport) rootViewport->Render();
        extern bool g_viewBound, g_renderCamOrtho;
        extern Vector3 g_renderCamPos;
        extern float g_renderCamFov, g_renderCamNear, g_renderCamFar, g_renderCamAspect;
        extern bool (*g_meshVisibleHook)(const Vector3&, const Vector3&);
        bool vis = g_meshVisibleHook ? g_meshVisibleHook(Vector3(-1,-1,-1), Vector3(1,1,1)) : true;
        printf("      [cullprobe] bindeada=%d orto=%d pos=(%.2f,%.2f,%.2f) fov=%.1f near=%.3f far=%.1f aspect=%.3f | AABB(-1..1) visible=%d\n",
               g_viewBound ? 1 : 0, g_renderCamOrtho ? 1 : 0,
               g_renderCamPos.x, g_renderCamPos.y, g_renderCamPos.z,
               g_renderCamFov, g_renderCamNear, g_renderCamFar, g_renderCamAspect,
               vis ? 1 : 0);
        { int listings = 0; std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty() && listings < 8) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh) { Mesh* M = (Mesh*)o; listings++;
                  printf("      [cullprobe]   '%s' aabbOk=%d aabb=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) skinAabbOk=%d\n",
                         M->name.c_str(), M->aabbOk ? 1 : 0,
                         M->aabbMin.x, M->aabbMin.y, M->aabbMin.z, M->aabbMax.x, M->aabbMax.y, M->aabbMax.z,
                         M->skinAabbOk ? 1 : 0); }
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        return true;
    }
    // ---- skininc <0|1> : interruptor A/B del skinning incremental (SkeletalAnimation). ----
    if (cmd == "skininc") {
        int on = 1; ss >> on;
        extern bool g_skinIncremental;
        g_skinIncremental = (on != 0);
        printf("      [skininc] %s\n", g_skinIncremental ? "ON" : "OFF");
        return true;
    }
    // ---- skinverify <frames> [tolMult] : JUGANDO, cada frame skinnea con el camino INCREMENTAL y
    //      despues re-skinnea COMPLETO, y compara vertex a vertex. El maximo desvio tiene que quedar
    //      dentro del presupuesto del umbral (skinEpsPos * palanca); si lo pasa, FALLA. Ademas imprime
    //      el desvio maximo observado por malla (la prueba de "no se mueve nada visible de mas"). ----
    if (cmd == "skinverify") {
        int n = 240; ss >> n; if (n < 1) n = 1;
        float tolMult = 40.0f; ss >> tolMult;   // palanca generosa: eps es por COMPONENTE de matriz
        int eachK = 30; ss >> eachK; if (eachK < 1) eachK = 1;   // cada cuantos frames verificar (1 = todos)
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "skinverify: no hay layout"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "skinverify: no hay viewport 3D"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true;
        ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1; PlayAnimation = true;
        extern void SimTickPlay(float); extern void SimStop(); extern void ApplyAnimationObjects();
        extern void SkinMesh(Mesh*);
        extern bool g_skinIncremental;
        // el AUTOCULL saltea el skinning de mallas fuera de camara (correcto en el juego): aca se apaga
        // para que TODAS skinneen cada frame y el verificador compare incremental vs completo de verdad
        // (sino una malla culleada aparece "desviada" solo por tener la pose vieja... invisible).
        extern bool g_meshAutocull;
        const bool cullPrev = g_meshAutocull; g_meshAutocull = false;
        const float dt = 1.0f / 60.0f;
        std::vector<Mesh*> ms; { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
            while (!st.empty()){ Object* o = st.back(); st.pop_back();
                if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature) ms.push_back((Mesh*)o);
                for (size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        std::vector<float> worstPer(ms.size(), 0.0f);
        std::vector<float> inc;   // copia del resultado incremental
        bool ok = true;
        for (int f = 0; f < n && ok; f++) {
            SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
            W3dParticlesTick(dt); { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            ApplyAnimationObjects(); vp->Render();   // el render skinnea con el camino que este activo (incremental)
            // verificar cada K frames: entre chequeos el incremental ACUMULA sus parches (si corrigieramos
            // cada frame, la deriva acumulada no se probaria nunca)
            if (f < 3 || (f % eachK) != 0) continue;
            for (size_t m = 0; m < ms.size(); m++) {
                Mesh* M = ms[m];
                if (!M->skinVertex || M->vertexSize <= 0) continue;
                // una malla OCULTA (por setVisible del script en ella O en un ANCESTRO: un prop como Evento_palo
                // oculta el objeto padre, no la malla hija) no se re-skinnea en el render -> su skinVertex queda en
                // la pose vieja, y el pase completo forzado la veria como "desviada": falso positivo (mismo caso que
                // el autocull). Se saltea mirando la visibilidad EFECTIVA (subiendo por los padres).
                { bool hidden = false; for (Object* a2 = M; a2; a2 = a2->Parent) if (!a2->visible) { hidden = true; break; }
                  if (hidden) continue; }
                const int fc = M->vertexSize * 3;
                inc.assign(M->skinVertex, M->skinVertex + fc);
                // foto del estado del INCREMENTAL antes de pisarlo con el pase completo (debug)
                std::vector<float> snapshotDelta(M->shapeCpDelta);
                std::vector<float> snapshotPrevW(M->skinPrevWeights);
                std::vector<float> snapshotW(M->shapeWeights);
                // re-correr el INCREMENTAL con los mismos insumos: que camino toma y si repite el resultado
                extern int g_skinLastPath;
                const unsigned snapshotShapeSerial = M->shapeSerial, snapshotSkinShapeSerial = M->skinShapeSerial;
                M->lastSkinFrame = -999999;
                SkinMesh(M);
                const int pathInc = g_skinLastPath;
                float dRe = 0.0f; for (int i = 0; i < fc; i++) { float d = inc[(size_t)i] - M->skinVertex[i]; if (d < 0) d = -d; if (d > dRe) dRe = d; }
                // re-skinnear COMPLETO el MISMO frame (la referencia exacta)
                g_skinIncremental = false;
                M->lastSkinFrame = -999999; M->skinIncOk = false;
                SkinMesh(M);
                g_skinIncremental = true;
                float worst = 0.0f; int worstI = -1;
                for (int i = 0; i < fc; i++) { float d = inc[(size_t)i] - M->skinVertex[i]; if (d < 0) d = -d; if (d > worst) { worst = d; worstI = i; } }
                if (worst > worstPer[m]) worstPer[m] = worst;
                if (worstI >= 0 && worst > (M->skinEpsPos > 0.0f ? M->skinEpsPos : 1e-4f) * tolMult) {
                    const int ri = worstI / 3;
                    const int c = (ri < (int)M->vertCtrlPoint.size()) ? M->vertCtrlPoint[ri] : -1;
                    const bool withWeight = (c >= 0 && c + 1 < (int)M->skinCpOff.size() && M->skinCpOff[c] < M->skinCpOff[c+1]);
                    float dflexI[3] = { 0, 0, 0 }, dflexF[3] = { 0, 0, 0 };
                    if (c >= 0 && (size_t)c*3+2 < snapshotDelta.size()) { dflexI[0]=snapshotDelta[(size_t)c*3]; dflexI[1]=snapshotDelta[(size_t)c*3+1]; dflexI[2]=snapshotDelta[(size_t)c*3+2]; }
                    if (c >= 0 && (size_t)c*3+2 < M->shapeCpDelta.size()) { dflexF[0]=M->shapeCpDelta[(size_t)c*3]; dflexF[1]=M->shapeCpDelta[(size_t)c*3+1]; dflexF[2]=M->shapeCpDelta[(size_t)c*3+2]; }
                    printf("      [skinverify-dbg] '%s' f=%d vert=%d cp=%d conPeso=%d | inc=(%.5f,%.5f,%.5f) full=(%.5f,%.5f,%.5f)\n",
                           M->name.c_str(), f, ri, c, withWeight ? 1 : 0,
                           inc[(size_t)ri*3], inc[(size_t)ri*3+1], inc[(size_t)ri*3+2],
                           M->skinVertex[ri*3], M->skinVertex[ri*3+1], M->skinVertex[ri*3+2]);
                    printf("      [skinverify-dbg]   deltaCP inc=(%.5f,%.5f,%.5f) exacto=(%.5f,%.5f,%.5f) | tamDelta inc=%d exacto=%d | re-camino=%d re-dif=%.6f\n",
                           dflexI[0], dflexI[1], dflexI[2], dflexF[0], dflexF[1], dflexF[2],
                           (int)snapshotDelta.size()/3, (int)M->shapeCpDelta.size()/3, pathInc, dRe);
                    printf("      [skinverify-dbg]   shapeSerial=%u skinShapeSerial(aplicado)=%u -> %s\n",
                           snapshotShapeSerial, snapshotSkinShapeSerial,
                           snapshotShapeSerial == snapshotSkinShapeSerial ? "IGUALES (el skin del render creyo estar al dia)" : "distinct");
                    for (size_t k = 0; k < snapshotW.size(); k++) {
                        float wPrev = (k < snapshotPrevW.size()) ? snapshotPrevW[k] : -99.0f;
                        if (snapshotW[k] != 0.0f || wPrev != 0.0f)
                            printf("      [skinverify-dbg]   shape[%d]: w=%.4f prevAplicado=%.4f\n", (int)k, snapshotW[k], wPrev);
                    }
                }
                const float tol = (M->skinEpsPos > 0.0f ? M->skinEpsPos : 1e-4f) * tolMult;
                if (worst > tol) {
                    char b[200]; snprintf(b, sizeof(b), "skinverify: '%s' frame %d desvio %.6f > tolerancia %.6f", M->name.c_str(), f, worst, tol);
                    err = b; ok = false; break;
                }
            }
        }
        PlayAnimation = false; SimStop(); vp->ViewFromCameraActive = camPrev;
        g_meshAutocull = cullPrev;
        for (size_t m = 0; m < ms.size(); m++)
            printf("      [skinverify] '%s': desvio maximo incremental vs completo = %.6f (eps=%.6f)\n",
                   ms[m]->name.c_str(), worstPer[m], ms[m]->skinEpsPos);
        return ok;
    }
    // ---- skindirty <frames> : JUGANDO (como benchjuego), mide cuanto CAMBIA por frame lo que alimenta el
    //      skinning: huesos con skinMatrix distinta al frame anterior (comparacion EXACTA, bit a bit), pesos
    //      de shape keys que cambiaron, y cuantos control-points / render-verts quedarian SUCIOS con un
    //      skinning incremental (= el trabajo minimo real). Es la medicion previa a implementarlo. ----
    if (cmd == "skindirty") {
        int n = 120; ss >> n; if (n < 1) n = 1;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "skindirty: no hay layout"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "skindirty: no hay viewport 3D"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true;
        ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1; PlayAnimation = true;
        extern void SimTickPlay(float); extern void SimStop(); extern void ApplyAnimationObjects();
        const float dt = 1.0f / 60.0f;
        std::vector<Mesh*> ms; { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
            while (!st.empty()){ Object* o = st.back(); st.pop_back();
                if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature) ms.push_back((Mesh*)o);
                for (size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        std::vector< std::vector<float> > prevM(ms.size());   // por malla: skinMatrix previa de cada hueso del rig
        std::vector< std::vector<float> > prevW(ms.size());   // por malla: pesos previos de los shape keys
        std::vector<long> accB(ms.size(),0), accK(ms.size(),0), accCp(ms.size(),0), accRv(ms.size(),0);
        long frames = 0;
        long sdH[5] = {0,0,0,0,0};   // histograma de |delta| de matriz por hueso/frame: 0, <1e-5, <1e-4, <1e-3, >=1e-3
        for (int f = 0; f < n; f++) {
            SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
            W3dParticlesTick(dt); { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            ApplyAnimationObjects(); vp->Render();
            bool measure = (f > 0);   // el primer frame es "todo cambio" (no hay previo): no cuenta
            for (size_t m = 0; m < ms.size(); m++) {
                Mesh* M = ms[m]; Armature* a = M->skinArmature;
                const size_t nb = a->bones.size();
                std::vector<float>& pm = prevM[m];
                std::vector<char> boneCh(nb, 1);              // sin previo = todos cambiados
                if (pm.size() == nb*16) {
                    for (size_t b = 0; b < nb; b++) { boneCh[b] = 0; float dmax = 0.0f;
                        for (int k = 0; k < 16; k++) { float d = a->bones[b].skinMatrix.m[k] - pm[b*16+k];
                            if (d < 0) d = -d; if (d > dmax) dmax = d; }
                        if (dmax > 0.0f) boneCh[b] = 1;
                        // histograma de MAGNITUD del delta (solo la primera malla, el rig es el mismo):
                        // responde si el "todos los huesos cambian" es ruido microscopico o movimiento real
                        if (m == 0 && measure)
                            sdH[dmax <= 0.0f ? 0 : dmax < 1e-5f ? 1 : dmax < 1e-4f ? 2 : dmax < 1e-3f ? 3 : 4]++;
                    }
                } else pm.assign(nb*16, 0.0f);
                for (size_t b = 0; b < nb; b++) for (int k = 0; k < 16; k++) pm[b*16+k] = a->bones[b].skinMatrix.m[k];
                std::vector<float>& pw = prevW[m];
                const size_t nk = M->shapeWeights.size();
                std::vector<char> keyCh(nk ? nk : 1, 1);
                if (pw.size() == nk) { for (size_t k2 = 0; k2 < nk; k2++) keyCh[k2] = (M->shapeWeights[k2] != pw[k2]) ? 1 : 0; }
                pw.assign(M->shapeWeights.begin(), M->shapeWeights.end());
                if (!measure) continue;
                int nbCh = 0; for (size_t b = 0; b < nb; b++) if (boneCh[b]) nbCh++;
                int nkCh = 0; for (size_t k2 = 0; k2 < nk; k2++) if (keyCh[k2]) nkCh++;
                // CPs sucios = CPs con algun hueso cambiado (CSR del skinning) + CPs de shape keys cambiadas
                long cpDirty = 0, rvDirty = 0;
                const int nCtrl = M->skinNCtrl;
                if (!M->skinCpOff.empty() && nCtrl > 0) {
                    std::vector<char> dirty((size_t)nCtrl, 0);
                    for (int c = 0; c < nCtrl; c++)
                        for (int k = M->skinCpOff[c]; k < M->skinCpOff[c+1]; k++) {
                            int bi = M->skinCpBone[k];
                            if (bi >= 0 && bi < (int)nb && boneCh[bi]) { dirty[c] = 1; break; } }
                    for (size_t k2 = 0; k2 < nk && k2 < M->shapeKeys.size(); k2++) if (keyCh[k2])
                        for (size_t j = 0; j < M->shapeKeys[k2].idx.size(); j++) {
                            int c = M->shapeKeys[k2].idx[j]; if (c >= 0 && c < nCtrl) dirty[c] = 1; }
                    for (int c = 0; c < nCtrl; c++) if (dirty[c]) cpDirty++;
                    for (int ri = 0; ri < M->vertexSize && ri < (int)M->vertCtrlPoint.size(); ri++) {
                        int c = M->vertCtrlPoint[ri]; if (c >= 0 && c < nCtrl && dirty[c]) rvDirty++; }
                }
                accB[m] += nbCh; accK[m] += nkCh; accCp[m] += cpDirty; accRv[m] += rvDirty;
            }
            if (f > 0) frames++;
        }
        PlayAnimation = false; SimStop(); vp->ViewFromCameraActive = camPrev;
        for (size_t m = 0; m < ms.size(); m++) {
            Mesh* M = ms[m];
            printf("      [skindirty] '%s': nv=%d nCtrl=%d shapes=%d | por frame: huesos cambiados=%.1f/%d  shapes cambiadas=%.1f  CPs sucios=%.0f/%d (%.0f%%)  verts sucios=%.0f/%d (%.0f%%)\n",
                   M->name.c_str(), M->vertexSize, M->skinNCtrl, (int)M->shapeWeights.size(),
                   frames ? (double)accB[m]/frames : 0.0, (int)M->skinArmature->bones.size(),
                   frames ? (double)accK[m]/frames : 0.0,
                   frames ? (double)accCp[m]/frames : 0.0, M->skinNCtrl,
                   (frames && M->skinNCtrl) ? 100.0*accCp[m]/frames/M->skinNCtrl : 0.0,
                   frames ? (double)accRv[m]/frames : 0.0, M->vertexSize,
                   (frames && M->vertexSize) ? 100.0*accRv[m]/frames/M->vertexSize : 0.0);
        }
        { long tot = sdH[0]+sdH[1]+sdH[2]+sdH[3]+sdH[4];
          if (tot > 0) printf("      [skindirty] |delta| de matriz por hueso/frame: =0: %ld (%.0f%%)  <1e-5: %ld (%.0f%%)  <1e-4: %ld (%.0f%%)  <1e-3: %ld (%.0f%%)  >=1e-3: %ld (%.0f%%)\n",
                   sdH[0], 100.0*sdH[0]/tot, sdH[1], 100.0*sdH[1]/tot, sdH[2], 100.0*sdH[2]/tot,
                   sdH[3], 100.0*sdH[3]/tot, sdH[4], 100.0*sdH[4]/tot); }
        return true;
    }
    // ---- vgsimplify : "1 hueso por vertice" sobre la 1er malla con vertex groups (destructivo; para medir el skin). ----
    if (cmd == "vgsimplify") {
        Mesh* found=NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty() && !found){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::mesh && !((Mesh*)o)->vertexGroups.empty()) found=(Mesh*)o;
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        if (!found) { err="vgsimplify: no hay malla con vertex groups"; return false; }
        extern void OptimizeVertexGroups1Bone(Mesh*);
        OptimizeVertexGroups1Bone(found);
        printf("      [vgsimplify] malla='%s' -> 1 hueso/vertice\n", found->name.c_str());
        return true;
    }
    // ---- skindata <archivo> : vuelca en binario lo que lee el skinning de CADA malla con esqueleto, en la pose de
    //      ahora: los vertices y las normales de bind, el CSR de pesos por punto, los render-verts de cada punto y las
    //      matrices de los huesos. Para medir el bucle del skinning afuera del motor (un banco en el telefono) con los
    //      datos de verdad. "W3SK", la cantidad de mallas y por malla nv, nCtrl, huesos, influencias y los arreglos ----
    if (cmd == "skindata") {
        std::string path; ss>>path;
        if (path.empty()) { err="skindata: falta el archivo"; return false; }
        std::vector<Mesh*> meshes;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty()){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && ((Mesh*)o)->vertex) meshes.push_back((Mesh*)o);
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        FILE* fp=fopen(path.c_str(),"wb"); if(!fp){ err="skindata: no pude abrir "+path; return false; }
        fwrite("W3SK",1,4,fp); int n=(int)meshes.size(); fwrite(&n,4,1,fp);
        for (size_t k=0;k<meshes.size();k++){ Mesh* m=meshes[k]; Armature* a=m->skinArmature;
            m->lastSkinFrame=-999999; SkinMesh(m);   // (arma el CSR)
            const int nv=m->vertexSize, nCtrl=m->skinNCtrl, nb=(int)a->bones.size(), nInf=(int)m->skinCpBone.size();
            const int nRv=m->skinCpRvOff.empty() ? 0 : m->skinCpRvOff[(size_t)nCtrl];
            int cab[5]={nv,nCtrl,nb,nInf,nRv}; fwrite(cab,4,5,fp);
            fwrite(m->vertex,4,(size_t)nv*3,fp);
            std::vector<signed char> nor((size_t)nv*3,0); if (m->normals) memcpy(&nor[0],m->normals,nor.size()); fwrite(&nor[0],1,nor.size(),fp);
            fwrite(&m->skinCpOff[0],4,(size_t)nCtrl+1,fp);
            if (nInf){ fwrite(&m->skinCpBone[0],4,(size_t)nInf,fp); fwrite(&m->skinCpW[0],4,(size_t)nInf,fp); }
            fwrite(&m->skinCpRvOff[0],4,(size_t)nCtrl+1,fp);
            if (nRv) fwrite(&m->skinCpRv[0],4,(size_t)nRv,fp);
            for (int b=0;b<nb;b++) fwrite(a->bones[(size_t)b].skinMatrix.m,4,16,fp);
            printf("      [skindatos] '%s': nv=%d puntos=%d huesos=%d influencias=%d (%.2f por punto) render-verts=%d luz=%d\n",
                   m->name.c_str(), nv, nCtrl, nb, nInf, nCtrl ? (float)nInf/nCtrl : 0.0f, nRv, m->skinWithLight ? 1 : 0);
        }
        fclose(fp);
        printf("      [skindatos] %d mallas -> %s\n", n, path.c_str());
        return true;
    }
    // ---- skinexport <frame> <archivo>: busca la 1er malla con skinArmature, la skinnea en <frame> y vuelca
    //      TODOS los vertices skinneados (x y z por linea) a <archivo>. Para Procrustes vs Blender (ground truth). ----
    if (cmd == "skinexport") {
        int f=1; std::string path; ss>>f>>path;
        if (path.empty()) { err="skinexport: falta el archivo"; return false; }
        // walk de la escena buscando la malla con skinArmature
        Mesh* found=NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty() && !found){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature) found=(Mesh*)o;
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        if (!found) { err="skinexport: no hay malla con skinArmature"; return false; }
        ActiveObj = found; // dejar activa para comandos siguientes (rigidcheck, skincheck)
        CurrentFrame=f; found->lastSkinFrame=-999999; SkinMesh(found);
        if (!found->skinVertex) { err="skinexport: sin skinVertex"; return false; }
        int nv=found->vertexSize;
        // exportar POR CONTROL-POINT (orden FBX 0..nCtrl-1) = mismo orden que Blender.data.vertices -> correspondencia directa.
        int nCtrl=0; for (int i=0;i<nv && i<(int)found->vertCtrlPoint.size(); i++) if (found->vertCtrlPoint[i]+1>nCtrl) nCtrl=found->vertCtrlPoint[i]+1;
        std::vector<int> rep(nCtrl,-1);
        for (int i=0;i<nv && i<(int)found->vertCtrlPoint.size(); i++){ int c=found->vertCtrlPoint[i]; if (c>=0 && c<nCtrl && rep[c]<0) rep[c]=i; }
        std::string dbg=W3dDebugFile(path); FILE* fp=fopen(dbg.c_str(),"w"); if(!fp){ err="skinexport: no pude abrir "+dbg; return false; }
        bool bind = (f==-999); // frame sentinela -999 = exportar el BIND (m->vertex) en vez del skinneado
        for (int c=0;c<nCtrl;c++){ int i=rep[c]; if (i<0){ fprintf(fp,"nan nan nan\n"); continue; }
            const float* src = bind ? found->vertex : found->skinVertex;
            fprintf(fp,"%.5f %.5f %.5f\n", src[i*3], src[i*3+1], src[i*3+2]); }
        fclose(fp);
        printf("      [skinexport] f=%d nCtrl=%d (nv=%d) -> %s (malla '%s')\n", f, nCtrl, nv, path.c_str(), found->name.c_str());
        return true;
    }
    // ---- matexport <frame> <archivo> : vuelca por hueso skinMatrix/skinA/worldFK (row-major, 16 floats) al frame. ----
    if (cmd == "matexport") {
        int f=1; std::string path; ss>>f>>path;
        if (path.empty()) { err="matexport: falta el archivo"; return false; }
        Armature* a=NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty() && !a){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::armature) a=(Armature*)o;
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        if (!a) { err="matexport: no hay armature"; return false; }
        CurrentFrame=f; a->lastPoseFrame=-999999; EvaluatePoseSkeleton(a, f);
        std::string dbg=W3dDebugFile(path); FILE* fp=fopen(dbg.c_str(),"w"); if(!fp){ err="matexport: no pude abrir "+dbg; return false; }
        for (size_t i=0;i<a->bones.size();i++){ W3dBone& b=a->bones[i];
            fprintf(fp,"BONE %s\n", b.name.c_str());
            #define ROWMAJ(M) do{ for(int r=0;r<4;r++)for(int c=0;c<4;c++) fprintf(fp,"%.6f ", (M).m[c*4+r]); fprintf(fp,"\n"); }while(0)
            fprintf(fp,"skinMatrix "); ROWMAJ(b.skinMatrix);
            fprintf(fp,"skinA "); ROWMAJ(b.skinA);
            fprintf(fp,"skinInvBind "); ROWMAJ(b.skinInvBind);
            fprintf(fp,"clusterTransform "); ROWMAJ(b.clusterTransform);
            fprintf(fp,"bind "); ROWMAJ(b.bind);
        }
        fclose(fp);
        printf("      [matexport] f=%d bones=%d -> %s\n", f, (int)a->bones.size(), path.c_str());
        return true;
    }
    // ---- timeline <play|pause|rev|start|end|goto <n>|range <s> <e>|tick|state> : motor de playback global ----
    if (cmd == "timeline") {
        std::string sub; ss >> sub;
        if (sub == "play")       { PlayAnimation = true; AnimPlayDir = 1; }
        else if (sub == "rev")   { PlayAnimation = true; AnimPlayDir = -1; }
        else if (sub == "pause") { PlayAnimation = false; }
        else if (sub == "start") { CurrentFrame = StartFrame; }
        else if (sub == "end")   { CurrentFrame = EndFrame; }
        else if (sub == "goto")  { int n=0; ss>>n; CurrentFrame = n; }
        else if (sub == "range") { int s=0,e=0; ss>>s>>e; StartFrame=s; EndFrame=e; }
        else if (sub == "tick")  { int n=1; ss>>n; if(n<1)n=1; for(int i=0;i<n;i++) AnimTick(); }
        else if (sub == "state") { printf("      [timeline] cur=%d start=%d end=%d play=%d dir=%d\n",
                                          CurrentFrame, StartFrame, EndFrame, PlayAnimation?1:0, AnimPlayDir); }
        else { err = "subcomando timeline desconocido: '"+sub+"'"; return false; }
        return true;
    }

    // ---- animlistsel <idx> : simula el click en la LISTA de animaciones (tab Armature) via el hook OnSelectAnimClip
    //      y verifica que sincroniza la seleccion app-wide (ActiveAnimKind/ActiveAnimArm) que lee el timeline. ----
    if (cmd == "animlistsel") {
        int idx=1; ss>>idx;
        Armature* a=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !a){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) a=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!a){err="animlistsel: sin armature";return false;}
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        ActiveAnimKind=0; ActiveAnimArm=NULL; // estado inicial: escena activa (como si no estuviera seleccionado el clip)
        printf("      [animlistsel] hook=%s\n", OnSelectAnimClip?"SET":"NULL");
        if (OnSelectAnimClip) OnSelectAnimClip(a, idx); // == click en la lista (PropList modo 5)
        printf("      [animlistsel] clip %d -> ActiveAnimKind=%d ActiveAnimArm==arm=%d animActiva=%d\n",
            idx, ActiveAnimKind, (ActiveAnimArm==a)?1:0, a->activeAnim);
        return true;
    }
    // ---- posetest <1=grab|2=rotate|3=scale> <valor> : maneja el transform de POSE via valor numerico exacto sobre 2
    //      huesos y verifica que se transforman alrededor del PIVOTE compartido (median): rotate/scale preservan/escalan
    //      la distancia al pivote y los huesos SE MUEVEN; translate los desplaza igual. Verifica la matematica del overhaul. ----
    if (cmd == "posetest") {
        int mode=2; float val=45; ss>>mode>>val;
        Armature* a=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !a){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) a=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!a || a->bones.size()<3){err="posetest: sin armature o <3 huesos";return false;}
        for(size_t i=0;i<a->bones.size();i++){ a->bones[i].poseT=a->bones[i].restT; a->bones[i].poseR=a->bones[i].restR; a->bones[i].poseS=a->bones[i].restS; } // pose = rest (headless no evalua FK)
        state = editNavigation; InteractionMode = PoseMode; ActiveObj=(Object*)a;
        // elegir 2 huesos con cabezas separadas del baricentro (evitar la raiz en el origen)
        int b0=1, b1=(int)a->bones.size()-1;
        for(size_t i=0;i<a->bones.size();i++) a->bones[i].select=false;
        a->bones[b0].select=true; a->bones[b1].select=true; a->activeBone=b0;
        Vector3 h0a=SkelBoneWorldNode(a,b0)*Vector3(0,0,0), h0b=SkelBoneWorldNode(a,b1)*Vector3(0,0,0);
        Vector3 piv=(h0a+h0b)*0.5f;
        float d0a=(h0a-piv).Length(), d0b=(h0b-piv).Length();
        extern void PoseXformStart(int); extern void PoseXformNumValue(float); extern void PoseXformConfirm();
        extern int axisSelect; extern int transformOrientation;
        PoseXformStart(mode);
        if(mode!=3){ axisSelect=(mode==2)?Z:X; transformOrientation=GlobalOrient; } // eje global determinista para el test
        PoseXformNumValue(val);
        PoseXformConfirm();
        Vector3 h1a=SkelBoneWorldNode(a,b0)*Vector3(0,0,0), h1b=SkelBoneWorldNode(a,b1)*Vector3(0,0,0);
        float d1a=(h1a-piv).Length(), d1b=(h1b-piv).Length();
        float mova=(h1a-h0a).Length(), movb=(h1b-h0b).Length();
        const char* mn=(mode==1)?"GRAB":(mode==2)?"ROTATE":"SCALE";
        printf("      [posetest] %s val=%.2f huesos b%d,b%d pivote=(%.2f,%.2f,%.2f)\n", mn, val, b0, b1, piv.x,piv.y,piv.z);
        printf("         b%d: dist_pivote %.3f->%.3f  movio=%.3f\n", b0, d0a, d1a, mova);
        printf("         b%d: dist_pivote %.3f->%.3f  movio=%.3f\n", b1, d0b, d1b, movb);
        bool ok=false;
        if(mode==2) ok = (fabsf(d1a-d0a)<0.01f*(d0a+1) && fabsf(d1b-d0b)<0.01f*(d0b+1) && mova>0.001f && movb>0.001f); // rotate: distancia preservada + se movio
        else if(mode==3) ok = (fabsf(d1a-val*d0a)<0.02f*(d0a+1) && fabsf(d1b-val*d0b)<0.02f*(d0b+1)); // scale: distancia * factor
        else ok = (mova>0.001f && movb>0.001f && fabsf(mova-movb)<0.01f*(mova+1)); // grab: los 2 se mueven IGUAL
        printf("         -> %s\n", ok?"OK (transform alrededor del pivote correcto)":"FALLO");
        return true;
    }
    // ---- bonetest : EDIT MODE de HUESOS (Fase 3). Crea un armature de 1 hueso, extruye 2 (hijos
    //      conectados), mueve un head (drag con undo), duplica (sin conectar), borra el del medio
    //      (los hijos re-parentan al abuelo), renombra con vertex group asociado, y verifica el
    //      UNDO POR OPERACION (un Ctrl+Z por paso). Todo headless via BoneEdit.cpp. ----
    if (cmd == "bonetest") {
        bool ok = true;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->name = "RigTest";
        { W3dBone b; b.name = "Bone"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,0.5f,0); a->bones.push_back(b); }
        DeselectAll(); a->Select(); ActiveObj = (Object*)a;
        state = editNavigation; InteractionMode = EditMode;
        a->activeBone = 0; a->bones[0].select = true;
        UndoClear();
        if (!BoneEditActive() || BoneEditArm() != a) { err = "bonetest: BoneEditActivo no detecta el modo"; return false; }
        // 1) EXTRUIR 2 huesos (E, E): hijos CONECTADOS en cadena, nombres unicos, activo = el nuevo
        int b1 = BoneEditExtrude(a);
        int b2 = BoneEditExtrude(a);
        bool extOk = (b1 == 1 && b2 == 2 && (int)a->bones.size() == 3 &&
                      a->bones[1].parent == 0 && a->bones[2].parent == 1 &&
                      a->bones[1].head.x == a->bones[0].tail.x && a->bones[1].head.y == a->bones[0].tail.y &&
                      a->bones[2].head.y == a->bones[1].tail.y &&
                      a->bones[1].name != a->bones[0].name && a->bones[2].name != a->bones[1].name &&
                      a->activeBone == 2);
        printf("      [bonetest] extruir x2: huesos=%d parents=(%d,%d,%d) conectados=%s nombres='%s','%s','%s'\n",
               (int)a->bones.size(), a->bones[0].parent, a->bones[1].parent, a->bones[2].parent,
               extOk?"OK":"MAL", a->bones[0].name.c_str(), a->bones[1].name.c_str(), a->bones[2].name.c_str());
        if (!extOk) ok = false;
        // el rig quedo AUTORADO y con skin listo (PrepareAuthoredSkin corre en cada edicion)
        bool prepOk = a->skinAuthored && a->bones[2].hasSkin && a->bones[2].hasRest &&
                      fabsf(a->bones[2].restT.y - (a->bones[2].head.y - a->bones[1].head.y)) < 1e-5f;
        printf("      [bonetest] skin autorado tras editar: autorado=%d hasSkin=%d restT.y OK=%d\n",
               a->skinAuthored?1:0, a->bones[2].hasSkin?1:0, prepOk?1:0);
        if (!prepOk) ok = false;
        // 2) MOVER el head del hueso 2 (drag = Iniciar/Mover/Confirmar -> UN paso de undo)
        Vector3 headPrev = a->bones[2].head;
        UndoBonesStart(a);
        BoneEditMoveEnd(a, 2, 1 /*head*/, Vector3(0.25f, 0, 0));
        UndoBonesConfirm();
        bool movOk = fabsf(a->bones[2].head.x - (headPrev.x + 0.25f)) < 1e-6f &&
                     fabsf(a->bones[2].tail.x - headPrev.x) < 1e-6f; // el tail NO se movio
        printf("      [bonetest] mover head: (%.2f,%.2f) tail=(%.2f,%.2f) %s\n",
               a->bones[2].head.x, a->bones[2].head.y, a->bones[2].tail.x, a->bones[2].tail.y, movOk?"OK":"MAL");
        if (!movOk) ok = false;
        // 3) DUPLICAR el activo (2): copia SIN conectar (el padre no se duplico -> raiz), seleccionada y activa
        int d = BoneEditDuplicate(a);
        bool dupOk = (d == 3 && (int)a->bones.size() == 4 && a->bones[3].parent == -1 &&
                      a->bones[3].select && !a->bones[2].select && a->activeBone == 3 &&
                      a->bones[3].name != a->bones[2].name &&
                      a->bones[3].head.x == a->bones[2].head.x);
        printf("      [bonetest] duplicar: huesos=%d dup.parent=%d (esperado -1) name='%s' %s\n",
               (int)a->bones.size(), a->bones[3].parent, a->bones[3].name.c_str(), dupOk?"OK":"MAL");
        if (!dupOk) ok = false;
        // 4) BORRAR el hueso 1 (el del medio): su hijo (2) re-parenta al ABUELO (0); los indices se compactan
        for (size_t i = 0; i < a->bones.size(); i++) a->bones[i].select = false;
        a->bones[1].select = true; a->activeBone = 1;
        std::string childName = a->bones[2].name;
        bool bor = BoneEditDelete(a);
        int idxChild = -1;
        for (size_t i = 0; i < a->bones.size(); i++) if (a->bones[i].name == childName) idxChild = (int)i;
        bool borOk = bor && (int)a->bones.size() == 3 && idxChild >= 0 && a->bones[idxChild].parent == 0;
        printf("      [bonetest] borrar el del medio: huesos=%d hijo '%s' re-parenta a %d (esperado 0) %s\n",
               (int)a->bones.size(), childName.c_str(), idxChild >= 0 ? a->bones[idxChild].parent : -99, borOk?"OK":"MAL");
        if (!borOk) ok = false;
        // 5) DESCONECTAR (Alt+P): el hijo queda raiz
        for (size_t i = 0; i < a->bones.size(); i++) a->bones[i].select = false;
        a->bones[idxChild].select = true; a->activeBone = idxChild;
        BoneEditDisconnect(a);
        bool descOk = (a->bones[idxChild].parent == -1);
        printf("      [bonetest] desconectar: parent=%d (esperado -1) %s\n", a->bones[idxChild].parent, descOk?"OK":"MAL");
        if (!descOk) ok = false;
        // 6) RENAME + vertex group JUNTOS: una malla ligada al rig con un grupo llamado como el hueso 0
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->skinArmature = a;
        m->vertexGroups.push_back(new VertexGroup(a->bones[0].name));
        bool row = BoneRename(a, 0, "Raiz");
        bool rowOk = row && a->bones[0].name == "Raiz" && m->vertexGroups[0]->name == "Raiz";
        printf("      [bonetest] rename: hueso='%s' vgroup='%s' %s\n",
               a->bones[0].name.c_str(), m->vertexGroups[0]->name.c_str(), rowOk?"OK":"MAL");
        if (!rowOk) ok = false;
        // 7) UNDO POR OPERACION: rename(1 SOLO paso: hueso+vgroup juntos) / desconectar / borrar /
        //    duplicar / mover / extruir x2. El rename paso a ser ATOMICO (antes eran 2 pasos y el
        //    Ctrl+Z intermedio dejaba el binding hueso<->vertex group ROTO).
        UndoUndo();                       // rename: hueso Y vertex group vuelven JUNTOS
        bool u0 = (a->bones[0].name == "Bone" && m->vertexGroups[0]->name == "Bone");
        UndoUndo();                       // desconectar
        bool u1 = (a->bones[idxChild].parent == 0);
        UndoUndo();                       // borrar -> vuelven los 4
        bool u2 = ((int)a->bones.size() == 4);
        UndoUndo();                       // duplicar -> 3
        bool u3 = ((int)a->bones.size() == 3);
        UndoUndo();                       // mover head -> vuelve
        bool u4 = (fabsf(a->bones[2].head.x - headPrev.x) < 1e-6f);
        UndoUndo();                       // extruir 2 -> 2 huesos
        bool u5 = ((int)a->bones.size() == 2);
        UndoUndo();                       // extruir 1 -> 1 hueso
        bool u6 = ((int)a->bones.size() == 1);
        UndoRedo(); UndoRedo();         // redo x2 -> 3 huesos de nuevo
        bool r0 = ((int)a->bones.size() == 3);
        printf("      [bonetest] undo por operacion: rename=%d desc=%d borrar=%d dup=%d mover=%d ext2=%d ext1=%d | redo x2=%d\n",
               u0?1:0, u1?1:0, u2?1:0, u3?1:0, u4?1:0, u5?1:0, u6?1:0, r0?1:0);
        if (!(u0 && u1 && u2 && u3 && u4 && u5 && u6 && r0)) ok = false;
        // 8) PUNTA COMPARTIDA (seleccion por puntas): tras el redo el rig es la cadena 0-1-2 conectada.
        //    Seleccionar el HEAD del hueso 2 tambien prende el TAIL del 1 (es la misma punta) y moverla
        //    mueve LAS DOS (siguen soldadas); los otros extremos no se tocan. Undo = un paso.
        BoneSelClear(a);
        BoneSelTip(a, 2, 1 /*head*/, true);
        bool selOk = a->bones[2].selHead && a->bones[1].selTail && !a->bones[1].selHead && !a->bones[2].selTail;
        Vector3 h1a = a->bones[1].head, t1a = a->bones[1].tail, h2a = a->bones[2].head, t2a = a->bones[2].tail;
        BoneGrabStartSelection(a, false);
        BoneGrabMotionUV(0.3f, 0.0f);   // delta absoluto en el plano local (headless)
        BoneGrabConfirm();
        bool sunOk = fabsf(a->bones[1].tail.x - (t1a.x + 0.3f)) < 1e-5f &&
                     fabsf(a->bones[2].head.x - (h2a.x + 0.3f)) < 1e-5f &&
                     fabsf(a->bones[1].head.x - h1a.x) < 1e-6f &&
                     fabsf(a->bones[2].tail.x - t2a.x) < 1e-6f;
        UndoUndo();
        bool sunUndo = fabsf(a->bones[1].tail.x - t1a.x) < 1e-6f && fabsf(a->bones[2].head.x - h2a.x) < 1e-6f;
        printf("      [bonetest] punta compartida: sel(head2+tail1)=%s mover-junta=%s undo=%s\n",
               selOk?"OK":"MAL", sunOk?"OK":"MAL", sunUndo?"OK":"MAL");
        if (!(selOk && sunOk && sunUndo)) ok = false;
        // 9) EXTRUIR DESDE PUNTAS: un hueso nuevo por CADA punta seleccionada (tail libre + head raiz),
        //    y la punta COMPARTIDA extruye UNO solo (desde el tail del padre, conectado).
        BoneSelClear(a);
        BoneSelTip(a, 2, 2, true);    // tail libre del tip
        BoneSelTip(a, 0, 1, true);    // head raiz (punta propia, sin conectar)
        Vector3 tip2 = a->bones[2].tail, root0 = a->bones[0].head;
        int actE = BoneEditExtrude(a);
        bool ext2Ok = ((int)a->bones.size() == 5 && actE == 4 &&
                       a->bones[3].parent == 2 && (a->bones[3].head - tip2).LengthSq() < 1e-10f &&
                       a->bones[4].parent == 0 && (a->bones[4].head - root0).LengthSq() < 1e-10f &&
                       a->bones[3].selTail && a->bones[4].selTail && !a->bones[3].select);
        printf("      [bonetest] extruir desde 2 puntas: huesos=%d parents=(%d,%d) tails sel=%d,%d %s\n",
               (int)a->bones.size(), a->bones[3].parent, a->bones[4].parent,
               a->bones[3].selTail?1:0, a->bones[4].selTail?1:0, ext2Ok?"OK":"MAL");
        if (!ext2Ok) ok = false;
        BoneSelClear(a);
        BoneSelTip(a, 1, 1, true);    // head del 1 == tail del 0: punta compartida -> UNA extrusion
        int prevC = (int)a->bones.size();
        BoneEditExtrude(a);
        bool dedupOk = ((int)a->bones.size() == prevC + 1 &&
                        a->bones[prevC].parent == 0 &&
                        (a->bones[prevC].head - a->bones[0].tail).LengthSq() < 1e-10f);
        printf("      [bonetest] extruir punta compartida: %d->%d huesos (1 solo, conectado al padre) %s\n",
               prevC, (int)a->bones.size(), dedupOk?"OK":"MAL");
        if (!dedupOk) ok = false;
        UndoUndo(); UndoUndo(); // deshace las dos extrusiones (queda la cadena 0-1-2)
        // 10) ROTAR y ESCALAR con pivote MEDIANO: rig en V (root + 2 ramas conectadas a su tail).
        //     S numerico x2 desde la mediana (0,1,0): los tails se alejan al doble; los heads (en el
        //     pivote) no se mueven. R 90 sobre el eje Y global (engine Z): conserva las distancias.
        Armature* aV = new Armature(NULL, Vector3(0,0,0)); aV->name = "RigV";
        { W3dBone b; b.name="root"; b.parent=-1; b.head=Vector3(0,0,0);  b.tail=Vector3(0,1,0);  aV->bones.push_back(b); }
        { W3dBone b; b.name="izq";  b.parent=0;  b.head=Vector3(0,1,0);  b.tail=Vector3(-1,1,0); aV->bones.push_back(b); }
        { W3dBone b; b.name="der";  b.parent=0;  b.head=Vector3(0,1,0);  b.tail=Vector3(1,1,0);  aV->bones.push_back(b); }
        DeselectAll(); aV->Select(); ActiveObj = (Object*)aV;
        state = editNavigation; InteractionMode = EditMode;
        int pivotPrev = g_transformPivot;
        g_transformPivot = PivotMedian;
        BoneSelClear(aV); BoneSelBone(aV, 1, true); BoneSelBone(aV, 2, true); aV->activeBone = 1;
        BoneXformStart(aV, 3);          // SCALE modal (usa estado/ejes compartidos)
        bool modeS = (BoneXformMode() == 3 && state == EditScale);
        BoneXformNumValue(2.0f);
        BoneGrabConfirm();
        bool sclOk = modeS &&
                     fabsf(aV->bones[1].tail.x + 2.0f) < 1e-4f && fabsf(aV->bones[2].tail.x - 2.0f) < 1e-4f &&
                     (aV->bones[1].head - Vector3(0,1,0)).LengthSq() < 1e-8f &&
                     (aV->bones[2].head - Vector3(0,1,0)).LengthSq() < 1e-8f &&
                     state == editNavigation; // el confirmar devuelve el estado
        printf("      [bonetest] scale x2 (pivote mediano): tails x=(%.2f,%.2f) heads quietos=%s %s\n",
               aV->bones[1].tail.x, aV->bones[2].tail.x,
               ((aV->bones[1].head - Vector3(0,1,0)).LengthSq() < 1e-8f)?"si":"no", sclOk?"OK":"MAL");
        if (!sclOk) ok = false;
        BoneXformStart(aV, 2);          // ROTATE modal
        axisSelect = Y; transformOrientation = GlobalOrient; // eje user Y = engine (0,0,1): determinista
        BoneXformNumValue(90.0f);
        BoneGrabConfirm();
        Vector3 piv(0,1,0);
        float d1 = (aV->bones[1].tail - piv).Length(), d2 = (aV->bones[2].tail - piv).Length();
        bool rotOk = fabsf(d1 - 2.0f) < 1e-3f && fabsf(d2 - 2.0f) < 1e-3f &&
                     fabsf(aV->bones[1].tail.x) < 1e-3f && fabsf(aV->bones[2].tail.x) < 1e-3f;
        printf("      [bonetest] rotate 90 (eje Y global, pivote mediano): dist=(%.3f,%.3f) tails x~0=%s %s\n",
               d1, d2, (fabsf(aV->bones[1].tail.x) < 1e-3f)?"si":"no", rotOk?"OK":"MAL");
        if (!rotOk) ok = false;
        UndoUndo(); UndoUndo(); // rotate + scale
        bool rsUndo = fabsf(aV->bones[1].tail.x + 1.0f) < 1e-5f && fabsf(aV->bones[2].tail.x - 1.0f) < 1e-5f;
        printf("      [bonetest] undo de R/S: tails x=(%.2f,%.2f) %s\n",
               aV->bones[1].tail.x, aV->bones[2].tail.x, rsUndo?"OK":"MAL");
        if (!rsUndo) ok = false;
        // 11) RE-PARENT (el desplegable "Parent" de la tarjeta Bones llama a BoneReparent):
        //     2 pasa de hijo del root a hijo de 1; el ciclo (root -> su descendiente) se rechaza; undo vuelve.
        bool repOk   = BoneReparent(aV, 2, 1) && aV->bones[2].parent == 1;
        bool cycleOk = !BoneReparent(aV, 0, 1); // 1 desciende de 0: seria un ciclo
        UndoUndo();
        bool repUndo = (aV->bones[2].parent == 0);
        printf("      [bonetest] re-parent: 2->hijo de 1=%s ciclo rechazado=%s undo=%s\n",
               repOk?"OK":"MAL", cycleOk?"OK":"MAL", repUndo?"OK":"MAL");
        if (!(repOk && cycleOk && repUndo)) ok = false;
        // 11b) CTRL+P: los huesos SELECCIONADOS se emparentan al ACTIVO. Ahora abre un MENU de 2
        //      opciones (mismo patron que el Alt+P): "Keep Offset" (el hueso no se mueve, sin
        //      soldar) y "Connected" (se MUEVE para pegar su head al tail del padre + soldado).
        //      El ciclo se rechaza. En edicion de huesos el atajo NUNCA abre el popup de OBJETOS.
        {
            extern PopupMenu* OpenMenu;
            BoneSelClear(aV);
            BoneSelBone(aV, 2, true); aV->activeBone = 1;   // der seleccionado, izq activo
            bool cpOk = BoneParentSelectionToActive(aV) &&
                        aV->bones[2].parent == 1 && !aV->bones[2].connected;
            BoneSelClear(aV);
            BoneSelBone(aV, 0, true); aV->activeBone = 1;   // root -> hijo de izq: ciclo
            bool cpCycle = !BoneParentSelectionToActive(aV) && aV->bones[0].parent == -1;
            UndoUndo();
            bool cpUndo = (aV->bones[2].parent == 0 && aV->bones[2].connected);
            // el atajo en contexto de huesos se CONSUME y abre EL MENU DE HUESOS (nada de objetos)
            BoneSelClear(aV); BoneSelBone(aV, 2, true); aV->activeBone = 2;
            bool path = LayoutParentBones(false, 0, 0);
            bool menuCtrlP = (OpenMenu == LayoutSubmenuBoneCtrlP() && OpenMenu->items.size() == 2);
            if (OpenMenu) OpenMenu->Close();
            printf("      [bonetest] Ctrl+P: sel->activo (keep offset)=%s ciclo=%s undo=%s atajo abre el menu de HUESOS (2 items)=%s\n",
                   cpOk?"OK":"MAL", cpCycle?"OK":"MAL", cpUndo?"OK":"MAL", (path && menuCtrlP)?"OK":"MAL");
            if (!cpOk || !cpCycle || !cpUndo || !path || !menuCtrlP) ok = false;
            // --- Ctrl+P > Keep Offset vs Connected: el hueso 2 (der) se emparenta al 1 (izq).
            //     Keep Offset deja la POSICION INTACTA; Connected MUEVE el hueso entero para que
            //     su head caiga EXACTO en el tail del padre (conectado=true).
            {
                Vector3 h0 = aV->bones[2].head, t0 = aV->bones[2].tail;
                BoneSelClear(aV); BoneSelBone(aV, 2, true); aV->activeBone = 1;
                BoneAltPContext3D();
                LayoutSubmenuBoneCtrlP()->Run(0);   // Keep Offset
                bool keep = (aV->bones[2].parent == 1 && !aV->bones[2].connected &&
                             (aV->bones[2].head - h0).LengthSq() < 1e-10f &&
                             (aV->bones[2].tail - t0).LengthSq() < 1e-10f);
                Vector3 length0 = aV->bones[2].tail - aV->bones[2].head;
                BoneSelClear(aV); BoneSelBone(aV, 2, true); aV->activeBone = 1;
                LayoutSubmenuBoneCtrlP()->Run(1);   // Connected
                bool conn = (aV->bones[2].parent == 1 && aV->bones[2].connected &&
                             BoneIsConnected(aV, 2) &&
                             (aV->bones[2].head - aV->bones[1].tail).LengthSq() < 1e-10f &&
                             ((aV->bones[2].tail - aV->bones[2].head) - length0).LengthSq() < 1e-10f);
                UndoUndo(); UndoUndo();          // deshace Connected y Keep Offset
                bool cpU2 = (aV->bones[2].parent == 0 && (aV->bones[2].head - h0).LengthSq() < 1e-10f);
                printf("      [bonetest] Ctrl+P menu: Keep Offset (posicion intacta)=%s | Connected (head==tail del padre, largo igual)=%s | undo x2=%s\n",
                       keep?"OK":"MAL", conn?"OK":"MAL", cpU2?"OK":"MAL");
                if (!keep || !conn || !cpU2) ok = false;
            }
            // --- A / Alt+A en Edit de armature: seleccionar todos los huesos / ninguno
            {
                BoneSelClear(aV);
                BoneEditSelectAll(aV, true);
                int nSel = 0, nTips = 0;
                for (size_t i = 0; i < aV->bones.size(); i++){
                    if (aV->bones[i].select) nSel++;
                    if (aV->bones[i].selHead && aV->bones[i].selTail) nTips++;
                }
                bool all = (nSel == (int)aV->bones.size() && nTips == (int)aV->bones.size() &&
                              aV->activeBone >= 0);
                BoneEditSelectAll(aV, false);
                int nSel2 = 0;
                for (size_t i = 0; i < aV->bones.size(); i++)
                    if (aV->bones[i].select || aV->bones[i].selHead || aV->bones[i].selTail) nSel2++;
                bool none = (nSel2 == 0 && aV->activeBone == -1);
                printf("      [bonetest] A / Alt+A: seleccionados=%d de %d %s | Alt+A deja %d (esperado 0) %s\n",
                       nSel, (int)aV->bones.size(), all?"OK":"MAL", nSel2, none?"OK":"MAL");
                if (!all || !none) ok = false;
            }
            // --- checkbox "Connected" de la tarjeta Bones: MISMO flag/camino (BoneSetConnected).
            //     Tildar pega el head al tail del padre y activa la SOLDADURA al mover; destildar
            //     la apaga (mover el hueso ya no arrastra la punta del padre).
            {
                BoneSelClear(aV);
                bool off = BoneSetConnected(aV, 1, false) && !BoneIsConnected(aV, 1);
                // desconectado: seleccionar el head del hijo NO prende el tail del padre
                BoneSelClear(aV); BoneSelTip(aV, 1, 1, true);
                bool noWeld = (aV->bones[1].selHead && !aV->bones[0].selTail);
                // separarlo y volver a tildar: el head se pega al tail del padre
                UndoBonesCapture(aV);
                aV->bones[1].head = aV->bones[1].head + Vector3(0.5f, 0.25f, 0.0f);
                bool on = BoneSetConnected(aV, 1, true) &&
                          (aV->bones[1].head - aV->bones[0].tail).LengthSq() < 1e-10f &&
                          BoneIsConnected(aV, 1);
                BoneSelClear(aV); BoneSelTip(aV, 1, 1, true);
                bool withWeld = (aV->bones[1].selHead && aV->bones[0].selTail);
                UndoUndo(); UndoUndo(); UndoUndo(); // tildar, mover a mano, destildar
                bool chkUndo = BoneIsConnected(aV, 1);
                printf("      [bonetest] checkbox Connected: destildar corta la soldadura=%s | tildar pega head al tail del padre=%s | soldadura de vuelta=%s | undo=%s\n",
                       (off && noWeld)?"OK":"MAL", on?"OK":"MAL", withWeld?"OK":"MAL", chkUndo?"OK":"MAL");
                if (!off || !noWeld || !on || !withWeld || !chkUndo) ok = false;
                BoneSelClear(aV);
            }
            // 11c) ALT+P = menu de 2 opciones (Disconnect Bone / Clear Parent), como el UV editor
            BoneSelClear(aV); BoneSelBone(aV, 1, true); aV->activeBone = 1; // izq (conectado al root)
            bool prevWith = BoneIsConnected(aV, 1);
            bool opens = LayoutParentBones(true, 50, 50);
            bool menu2 = (OpenMenu == LayoutSubmenuBoneAltP() && OpenMenu->items.size() == 2);
            LayoutSubmenuBoneAltP()->Run(0);  // Disconnect Bone: sigue emparentado, sin soldar
            bool disc = (aV->bones[1].parent == 0 && !aV->bones[1].connected && !BoneIsConnected(aV, 1));
            BoneSelClear(aV);
            BoneSelTip(aV, 1, 1, true);          // sin soldadura: el head del izq va SOLO
            bool noSold = aV->bones[1].selHead && !aV->bones[0].selTail;
            BoneSelClear(aV); BoneSelBone(aV, 1, true); aV->activeBone = 1;
            LayoutSubmenuBoneAltP()->Run(1);  // Clear Parent: hueso libre
            bool free = (aV->bones[1].parent == -1);
            UndoUndo(); UndoUndo();
            bool auOk = (aV->bones[1].parent == 0 && aV->bones[1].connected && BoneIsConnected(aV, 1) == prevWith);
            if (OpenMenu) OpenMenu->Close();
            printf("      [bonetest] Alt+P: abre menu 2 items=%s disconnect(padre queda)=%s soldadura off=%s clear(-1)=%s undo x2=%s\n",
                   (opens && menu2)?"OK":"MAL", disc?"OK":"MAL", noSold?"OK":"MAL", free?"OK":"MAL", auOk?"OK":"MAL");
            if (!opens || !menu2 || !disc || !noSold || !free || !auOk) ok = false;
            BoneSelClear(aV);
        }
        // 11d) BORRAR EL DEL MEDIO Y EL FLAG 'conectado' (el invariante: conectado==true SOLO si el head
        //      del hijo cae en el tail de su padre). Cadena A->B->C toda soldada: al borrar B, C sube al
        //      ABUELO (A) SIN moverse, asi que su head (que era el tail de B) ya NO coincide con el tail
        //      de A -> el flag tiene que quedar en FALSE. Antes quedaba en true: decia "soldado" con las
        //      puntas separadas. Y el otro lado: si las puntas SI coinciden, el flag se conserva.
        {
            Armature* aC = new Armature(NULL, Vector3(0,0,0)); aC->name = "RigCadena";
            { W3dBone b; b.name="A"; b.parent=-1; b.head=Vector3(0,0,0); b.tail=Vector3(0,1,0); b.connected=false; aC->bones.push_back(b); }
            { W3dBone b; b.name="B"; b.parent=0;  b.head=Vector3(0,1,0); b.tail=Vector3(0,2,0); b.connected=true;  aC->bones.push_back(b); }
            { W3dBone b; b.name="C"; b.parent=1;  b.head=Vector3(0,2,0); b.tail=Vector3(0,3,0); b.connected=true;  aC->bones.push_back(b); }
            DeselectAll(); aC->Select(); ActiveObj = (Object*)aC;
            BoneSelClear(aC); BoneSelBone(aC, 1, true); aC->activeBone = 1;   // B, el del medio
            const Vector3 hC = aC->bones[2].head, tC = aC->bones[2].tail;
            bool deleted = BoneEditDelete(aC);
            int iC = -1;
            for (size_t i = 0; i < aC->bones.size(); i++) if (aC->bones[i].name == "C") iC = (int)i;
            bool still = iC >= 0 && (aC->bones[iC].head - hC).LengthSq() < 1e-10f &&
                                      (aC->bones[iC].tail - tC).LengthSq() < 1e-10f;
            bool sepOk = deleted && (int)aC->bones.size() == 2 && iC >= 0 &&
                         aC->bones[iC].parent == 0 &&        // hijo del ABUELO
                         !aC->bones[iC].connected &&         // el FLAG CRUDO, no solo el efectivo
                         !BoneIsConnected(aC, iC) && still;
            printf("      [bonetest] borrar el del medio (A-B-C soldados): C.parent=%d (esperado 0) conectado=%d (esperado 0) posiciones intactas=%s %s\n",
                   iC >= 0 ? aC->bones[iC].parent : -99, (iC >= 0 && aC->bones[iC].connected) ? 1 : 0,
                   still ? "si" : "no", sepOk ? "OK" : "MAL");
            if (!sepOk) ok = false;

            // mismo borrado pero con B DEGENERADO (head == tail): el head de C SI cae en el tail de A
            // tras subir al abuelo -> sigue soldado de verdad y el flag QUEDA en true.
            Armature* aD = new Armature(NULL, Vector3(0,0,0)); aD->name = "RigCadenaCero";
            { W3dBone b; b.name="A"; b.parent=-1; b.head=Vector3(0,0,0); b.tail=Vector3(0,1,0); b.connected=false; aD->bones.push_back(b); }
            { W3dBone b; b.name="B"; b.parent=0;  b.head=Vector3(0,1,0); b.tail=Vector3(0,1,0); b.connected=true;  aD->bones.push_back(b); }
            { W3dBone b; b.name="C"; b.parent=1;  b.head=Vector3(0,1,0); b.tail=Vector3(0,2,0); b.connected=true;  aD->bones.push_back(b); }
            DeselectAll(); aD->Select(); ActiveObj = (Object*)aD;
            BoneSelClear(aD); BoneSelBone(aD, 1, true); aD->activeBone = 1;
            BoneEditDelete(aD);
            int iD = -1;
            for (size_t i = 0; i < aD->bones.size(); i++) if (aD->bones[i].name == "C") iD = (int)i;
            bool pegOk = (iD >= 0 && aD->bones[iD].parent == 0 && aD->bones[iD].connected && BoneIsConnected(aD, iD));
            printf("      [bonetest] ... con las puntas COINCIDIENDO el flag se conserva: conectado=%d (esperado 1) %s\n",
                   (iD >= 0 && aD->bones[iD].connected) ? 1 : 0, pegOk ? "OK" : "MAL");
            if (!pegOk) ok = false;

            // el saneador tambien es idempotente y no toca lo que ya esta bien
            bool idem = !BoneEditSanitizeConnected(aC) && !BoneEditSanitizeConnected(aD) &&
                        aD->bones[iD].connected;
            printf("      [bonetest] sanear conectado idempotente (no rompe lo que ya cumple el invariante): %s\n",
                   idem ? "OK" : "MAL");
            if (!idem) ok = false;

            DeselectAll(); aV->Select(); ActiveObj = (Object*)aV; // el paso 12 mira ESTE armature
        }
        // 12) BARRA del 3D en Edit de armature: el boton que abre el menu "Armature" (rol de contexto)
        //     muestra el ICONO de armature (no el cubo de objeto), como Pose Mode.
        { Viewport3D* v3i = new Viewport3D(); v3i->Resize(600, 400);
          v3i->SyncButtonContext(); // ActiveObj = armature + EditMode (el estado de los pasos previos)
          Button* ba = NULL;
          for (size_t i = 0; i < v3i->BarButtons.size(); i++)
              if (v3i->BarButtons[i]->icon == (int)IconType::armature && v3i->BarButtons[i]->text.empty())
                  ba = v3i->BarButtons[i];
          printf("      [bonetest] boton de contexto en Edit de armature: %s\n",
                 ba ? "icono armature, sin texto OK" : "MAL (sigue el cubo de objeto)");
          if (!ba) ok = false;
          delete v3i; }
        g_transformPivot = pivotPrev;
        InteractionMode = ObjectMode;
        if (!ok) { err = "bonetest: alguna operacion de edicion de huesos fallo"; return false; }
        printf("      [bonetest] OK (extruir, mover, duplicar, borrar+reparent, desconectar, rename+vgroup, undo/redo,\n"
               "                 puntas: compartida+extruir, R/S con pivote mediano, re-parent por dropdown)\n");
        return true;
    }
    // ---- rigtest : RIG AUTORADO DEFORMA (Fase 3). Armature de 2 huesos creado a mano + cubo con
    //      vertex groups POR NOMBRE + PrepareAuthoredSkin -> SkinMesh acepta los huesos (antes
    //      hasSkin=false los descartaba). Asserts numericos: en rest NO deforma; con el hueso child
    //      rotado 90 en Z los verts con peso giran EXACTO alrededor de su head; los del root quedan. ----
    if (cmd == "rigtest") {
        bool ok = true;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->name = "RigAutorado";
        { W3dBone r; r.name = "root";  r.parent = -1; r.head = Vector3(0,0,0); r.tail = Vector3(0,1,0); a->bones.push_back(r); }
        { W3dBone c; c.name = "child"; c.parent = 0;  c.head = Vector3(0,1,0); c.tail = Vector3(0,2,0); a->bones.push_back(c); }
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->GenerateRender();
        WeightPaintEnsureMap(m); // garantiza vertCtrlPoint (render-vert -> control-point)
        if ((int)m->vertCtrlPoint.size() < m->vertexSize) { err = "rigtest: sin vertCtrlPoint"; return false; }
        // grupos POR NOMBRE de hueso (el binding de SkinMesh): y>0 -> child, y<0 -> root (peso 1)
        VertexGroup* vgr = new VertexGroup("root");
        VertexGroup* vgc = new VertexGroup("child");
        { std::vector<char> done(m->vertexSize, 0);
          for (int i = 0; i < m->vertexSize; i++) {
              int cp = m->vertCtrlPoint[i];
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1;
              if (m->vertex[i*3+1] > 0.0f) { vgc->verts.push_back(cp); vgc->weights.push_back(1.0f); }
              else                          { vgr->verts.push_back(cp); vgr->weights.push_back(1.0f); }
          } }
        m->vertexGroups.push_back(vgr); m->vertexGroups.push_back(vgc);
        m->skinArmature = a;
        // ANTES de preparar: los huesos manuales no tienen skin -> SkinMesh los descartaria
        bool noSkinPrev = !a->bones[0].hasSkin && !a->bones[1].hasSkin;
        PrepareAuthoredSkin(a);
        bool prep = a->skinAuthored && a->skinGltf && a->bones[0].hasSkin && a->bones[1].hasSkin &&
                    fabsf(a->bones[1].restT.y - 1.0f) < 1e-6f; // restT child = head - head(root) = (0,1,0)
        printf("      [rigtest] PrepararSkinAutorado: sinSkinAntes=%d autorado=%d hasSkin=%d/%d restT.child.y=%.3f %s\n",
               noSkinPrev?1:0, a->skinAuthored?1:0, a->bones[0].hasSkin?1:0, a->bones[1].hasSkin?1:0,
               a->bones[1].restT.y, prep?"OK":"MAL");
        if (!prep) ok = false;
        // 1) REST: skinnear no deforma (skinMatrix identidad)
        CurrentFrame = 1; m->lastSkinFrame = -999999; a->lastPoseFrame = -999999;
        SkinMesh(m);
        if (!m->skinVertex) { err = "rigtest: SkinearMesh no genero skinVertex"; return false; }
        float maxRest = 0;
        for (int i = 0; i < m->vertexSize*3; i++) { float d = fabsf(m->skinVertex[i] - m->vertex[i]); if (d > maxRest) maxRest = d; }
        printf("      [rigtest] rest: maxDelta=%.6f (esperado ~0)\n", maxRest);
        if (maxRest > 1e-4f) ok = false;
        // 2) POSE: child rotado 90 en Z -> los verts del child giran alrededor de su head (0,1,0)
        EvaluatePoseSkeleton(a, CurrentFrame);              // fija la pose del frame (lastPoseFrame)
        a->bones[1].poseR = Vector3(0, 0, 90);              // posar a mano (como el editor)
        a->poseDirty = true;
        m->lastSkinFrame = -999999;
        SkinMesh(m);
        int tested = 0; float worstPer = 0;
        for (int i = 0; i < m->vertexSize; i++) {
            float x = m->vertex[i*3], y = m->vertex[i*3+1], z = m->vertex[i*3+2];
            float sx2 = m->skinVertex[i*3], sy2 = m->skinVertex[i*3+1], sz2 = m->skinVertex[i*3+2];
            float ex, ey, ez;
            if (y > 0.0f) { // child: rota 90 en Z alrededor de (0,1,0): (x,y-1) -> (-(y-1), x)
                ex = -(y - 1.0f); ey = 1.0f + x; ez = z;
            } else {        // root: en rest -> queda igual
                ex = x; ey = y; ez = z;
            }
            float d = fabsf(sx2-ex) + fabsf(sy2-ey) + fabsf(sz2-ez);
            if (d > worstPer) worstPer = d;
            tested++;
        }
        printf("      [rigtest] pose child Rz90: %d verts, peor error=%.5f (esperado < 0.001)\n", tested, worstPer);
        if (worstPer > 1e-3f) ok = false;
        // 3) el TAIL autorado sigue al hueso (EvaluatePoseSkeleton ya no lo deriva del primer hijo)
        EvaluatePoseSkeleton(a, CurrentFrame);
        Vector3 pt = a->bones[1].poseTail; // child tail (0,2,0): girado 90 alrededor de (0,1,0) -> (-1,1,0)
        bool tailOk = fabsf(pt.x + 1.0f) < 1e-3f && fabsf(pt.y - 1.0f) < 1e-3f && fabsf(pt.z) < 1e-3f;
        printf("      [rigtest] poseTail child=(%.3f,%.3f,%.3f) esperado (-1,1,0) %s\n", pt.x, pt.y, pt.z, tailOk?"OK":"MAL");
        if (!tailOk) ok = false;
        if (!ok) { err = "rigtest: el rig autorado no deforma como se espera"; return false; }
        printf("      [rigtest] OK (rig autorado deforma: rest limpio + rotacion exacta alrededor del head)\n");
        return true;
    }
    // ---- pose2dtest : POSE 2D del UV editor (Fase 3). Armature AUTORADO con Z=0 (huesos en el
    //      espacio UV); Pose2DStart/Delta/Confirm trasladan en X-Y, rotan alrededor de Z y escalan
    //      X-Y con el pivote en el hueso activo. Asserts numericos + Z SIEMPRE en 0. ----
    if (cmd == "pose2dtest") {
        bool ok = true;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->name = "Rig2D";
        { W3dBone r; r.name = "root";  r.parent = -1; r.head = Vector3(0.5f,0.5f,0); r.tail = Vector3(0.5f,0.7f,0); a->bones.push_back(r); }
        { W3dBone c; c.name = "child"; c.parent = 0;  c.head = Vector3(0.5f,0.7f,0); c.tail = Vector3(0.5f,0.9f,0); a->bones.push_back(c); }
        PrepareAuthoredSkin(a);
        DeselectAll(); a->Select(); ActiveObj = (Object*)a;
        state = editNavigation; InteractionMode = PoseMode;
        for (size_t i = 0; i < a->bones.size(); i++) a->bones[i].select = false;
        a->bones[1].select = true; a->activeBone = 1;
        CurrentFrame = 1; a->lastPoseFrame = -999999;
        EvaluatePoseSkeleton(a, CurrentFrame);
        extern void Pose2DStart(int); extern void Pose2DDelta(float,float,float,float);
        extern void Pose2DConfirm(); extern bool Pose2DActive();
        // 1) GRAB (du,dv): el head del child se traslada en X-Y (Z fijo)
        Pose2DStart(1);
        if (!Pose2DActive()) { err = "pose2dtest: Pose2DStart no arranco"; return false; }
        Pose2DDelta(0.1f, 0.05f, 0, 1);
        Pose2DConfirm();
        EvaluatePoseSkeleton(a, CurrentFrame);
        Vector3 h = a->bones[1].poseHead;
        bool grabOk = fabsf(h.x-0.6f)<1e-4f && fabsf(h.y-0.75f)<1e-4f && fabsf(h.z)<1e-5f;
        printf("      [pose2dtest] grab (0.1,0.05): head child=(%.3f,%.3f,%.4f) esperado (0.6,0.75,0) %s\n",
               h.x, h.y, h.z, grabOk?"OK":"MAL");
        if (!grabOk) ok = false;
        // 2) ROTATE 90 alrededor de Z (pivote = head del activo): el tail gira, el head queda
        Pose2DStart(2);
        Pose2DDelta(0, 0, 90.0f, 1);
        Pose2DConfirm();
        EvaluatePoseSkeleton(a, CurrentFrame);
        Vector3 t = a->bones[1].poseTail; h = a->bones[1].poseHead;
        // tail estaba en (0.6,0.95): (0,0.2) del pivote -> Rz90 -> (-0.2,0) -> (0.4,0.75)
        bool rotOk = fabsf(h.x-0.6f)<1e-4f && fabsf(h.y-0.75f)<1e-4f &&
                     fabsf(t.x-0.4f)<1e-3f && fabsf(t.y-0.75f)<1e-3f && fabsf(t.z)<1e-4f;
        printf("      [pose2dtest] rotate 90: head=(%.3f,%.3f) tail=(%.3f,%.3f,%.4f) esperado tail (0.4,0.75,0) %s\n",
               h.x, h.y, t.x, t.y, t.z, rotOk?"OK":"MAL");
        if (!rotOk) ok = false;
        // 3) SCALE x2 (X-Y, Z queda): el tail se aleja el doble del pivote
        Pose2DStart(3);
        Pose2DDelta(0, 0, 0, 2.0f);
        Pose2DConfirm();
        EvaluatePoseSkeleton(a, CurrentFrame);
        t = a->bones[1].poseTail;
        bool sclOk = fabsf(t.x-0.2f)<1e-3f && fabsf(t.y-0.75f)<1e-3f && fabsf(t.z)<1e-4f;
        printf("      [pose2dtest] scale x2: tail=(%.3f,%.3f,%.4f) esperado (0.2,0.75,0) %s\n", t.x, t.y, t.z, sclOk?"OK":"MAL");
        if (!sclOk) ok = false;
        InteractionMode = ObjectMode;
        if (!ok) { err = "pose2dtest: la pose 2D no transforma como se espera"; return false; }
        printf("      [pose2dtest] OK (grab/rotate/scale 2D en el plano UV, Z fijo)\n");
        return true;
    }

    // ---- bonepose <substr> <frame> : activa el clip 0 y dumpea la pose ANIMADA (euler + world head/tail) del 1er hueso
    //      cuyo nombre contiene <substr>. Para comparar la rotacion de un hueso (ej brazo) baseline vs reimportado. ----
    if (cmd == "bonepose") {
        std::string sub; int frame=15; ss >> sub >> frame;
        // "<armature>:<hueso>" elige el armature (con varios -un glTF con dos personajes-); sin ':' el primero
        std::string armN; { size_t dp = sub.find(':'); if (dp != std::string::npos) { armN = sub.substr(0, dp); sub = sub.substr(dp + 1); } }
        Armature* a=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !a){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature && (armN.empty() || o->name == armN)) a=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!a){err="bonepose: sin armature" + (armN.empty() ? std::string() : " '" + armN + "'");return false;}
        int bi=-1; for(size_t b=0;b<a->bones.size();b++) if(a->bones[b].name.find(sub)!=std::string::npos){ bi=(int)b; break; }
        if(bi<0){err="bonepose: hueso '"+sub+"' no encontrado";return false;}
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        if(!a->animations.empty()){ ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=0; }
        a->poseDirty=false; a->lastPoseFrame=-999999; CurrentFrame=frame; EvaluatePoseSkeleton(a, frame);
        W3dBone& b=a->bones[bi];
        printf("      [bonepose] '%s' p=%d restT=(%.2f,%.2f,%.2f) restR=(%.1f,%.1f,%.1f) restS=(%.3f,%.3f,%.3f) poseT=(%.2f,%.2f,%.2f) poseR=(%.1f,%.1f,%.1f) head=(%.2f,%.2f,%.2f)\n",
            b.name.c_str(), b.parent, b.restT.x,b.restT.y,b.restT.z, b.restR.x,b.restR.y,b.restR.z, b.restS.x,b.restS.y,b.restS.z,
            b.poseT.x,b.poseT.y,b.poseT.z, b.poseR.x,b.poseR.y,b.poseR.z, b.poseHead.x,b.poseHead.y,b.poseHead.z);
        // bonepose <hueso> <frame> x y z : ademas ASSERTA donde queda la cabeza del hueso (a 1 cm)
        float ex, ey, ez;
        if (ss >> ex >> ey >> ez) {
            float d = sqrtf((b.poseHead.x-ex)*(b.poseHead.x-ex) + (b.poseHead.y-ey)*(b.poseHead.y-ey) + (b.poseHead.z-ez)*(b.poseHead.z-ez));
            if (d > 0.01f) { char m[200]; snprintf(m, sizeof m, "bonepose: '%s' en (%.3f,%.3f,%.3f), se esperaba (%.3f,%.3f,%.3f)",
                                                    b.name.c_str(), b.poseHead.x, b.poseHead.y, b.poseHead.z, ex, ey, ez);
                             err = m; return false; }
            // bonepose <hueso> <frame> x y z tx ty tz : y la PUNTA (lo que se dibuja y de donde sale el marco de sus
            // constraints), tambien a 1 cm
            float tx, ty, tz;
            if (ss >> tx >> ty >> tz) {
                printf("      [bonepose] '%s' punta=(%.3f,%.3f,%.3f)\n", b.name.c_str(), b.poseTail.x, b.poseTail.y, b.poseTail.z);
                d = sqrtf((b.poseTail.x-tx)*(b.poseTail.x-tx) + (b.poseTail.y-ty)*(b.poseTail.y-ty) + (b.poseTail.z-tz)*(b.poseTail.z-tz));
                if (d > 0.01f) { char m[200]; snprintf(m, sizeof m, "bonepose: la punta de '%s' en (%.3f,%.3f,%.3f), se esperaba (%.3f,%.3f,%.3f)",
                                                        b.name.c_str(), b.poseTail.x, b.poseTail.y, b.poseTail.z, tx, ty, tz);
                                 err = m; return false; }
            }
        }
        return true;
    }
    // ---- meshskin : lista cada malla de la escena con su nombre, verts, si tiene skinArmature y cuantos vertex groups. ----
    // ---- meshpiel <malla> <armature> : la malla va pegada a ESE armature (su piel: modificador Armature + skinArmature).
    //      Un glTF con varios personajes arma un armature por piel y cada malla con el suyo ----
    if (cmd == "meshpiel") {
        std::string mn, an; ss >> mn >> an;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, mn) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "meshpiel: no hay malla '" + mn + "'"; return false; }
        Mesh* m = (Mesh*)o;
        const std::string tiene = m->skinArmature ? m->skinArmature->name : std::string("(ninguno)");
        printf("      [meshpiel] '%s' -> armature '%s' (grupos=%d)\n", mn.c_str(), tiene.c_str(), (int)m->vertexGroups.size());
        if (tiene != an) { err = "meshpiel: '" + mn + "' va con '" + tiene + "', se esperaba '" + an + "'"; return false; }
        return true;
    }
    // ---- armclips <armature> <n> : el armature existe y tiene n clips ----
    if (cmd == "armclips") {
        std::string an; int n = -1; ss >> an >> n;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, an) : NULL;
        if (!o || o->getType() != ObjectType::armature) { err = "armclips: no hay armature '" + an + "'"; return false; }
        Armature* a = (Armature*)o;
        printf("      [armclips] '%s': %d hueso(s), %d clip(s):", an.c_str(), (int)a->bones.size(), (int)a->animations.size());
        for (size_t i = 0; i < a->animations.size(); i++) printf(" '%s'", a->animations[i] ? a->animations[i]->name.c_str() : "?");
        printf("\n");
        if (n >= 0 && (int)a->animations.size() != n) { char m[160]; snprintf(m, sizeof m, "armclips: '%s' tiene %d clips, se esperaban %d", an.c_str(), (int)a->animations.size(), n); err = m; return false; }
        return true;
    }
    if (cmd == "meshskin") {
        int n = 0; std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
        while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o;
                printf("      [meshskin] '%s' verts=%d skin=%s grupos=%d mats=%d\n", m->name.c_str(), m->vertexSize,
                    m->skinArmature?"SI":"NO", (int)m->vertexGroups.size(), (int)m->materialsGroup.size()); n++; }
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); }
        printf("      [meshskin] total mallas=%d\n", n);
        return true;
    }

    // ---- skinbbox [frame] : activa el clip 0 en 'frame' y dumpea el bbox de la malla DEFORMADA (skinVertex). Sirve
    //      para comparar la animacion baseline vs re-importada (el export hornea la pose por-frame). ----
    if (cmd == "skinbbox") {
        int frame=20; ss>>frame;
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh && ((Mesh*)ActiveObj)->skinArmature) ? (Mesh*)ActiveObj : NULL; // preferir el activo
        if(!m){ std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m) m=(Mesh*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!m){err="skinbbox: no hay malla skinneada";return false;}
        Armature* a=m->skinArmature;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        if(!a->animations.empty()){ActiveAnimKind=1;ActiveAnimArm=a;a->activeAnim=0;}
        CurrentFrame=frame; m->lastSkinFrame=-999999; SkinMesh(m);
        if(!m->skinVertex){err="skinbbox: sin skinVertex";return false;}
        float mn[3]={1e30f,1e30f,1e30f},mx[3]={-1e30f,-1e30f,-1e30f};
        for(int i=0;i<m->vertexSize;i++) for(int c=0;c<3;c++){ float v=m->skinVertex[i*3+c]; if(v<mn[c])mn[c]=v; if(v>mx[c])mx[c]=v; }
        SkeletalAnimation* clip = (!a->animations.empty()) ? a->animations[0] : NULL;
        printf("      [skinbbox] f=%d mesh='%s' deformed=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  clip[0] start=%d end=%d fps=%d\n",
            frame, m->name.c_str(), mn[0],mn[1],mn[2],mx[0],mx[1],mx[2],
            clip?clip->startFrame:-1, clip?clip->endFrame:-1, clip?clip->FrameRate:-1);
        return true;
    }
    // ---- applyarmtest <what> <frame> : pone un transform NO trivial (pos+rot+scale) en el armature y hace Apply
    //      (what: 0=location 1=rotation 2=scale 3=all) via Ctrl+A. Mide el bbox MUNDIAL (GetWorldMatrix*skinVertex) de
    //      la malla deformada ANTES, DESPUES del apply (no-op visual -> identico) y tras UNDO (restaura -> identico). ----
    if (cmd == "applyarmtest") {
        int what=2, frame=15; ss>>what>>frame;
        Mesh* m=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m) m=(Mesh*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!m){err="applyarmtest: no hay malla skinneada";return false;}
        Armature* a=m->skinArmature;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        if(!a->animations.empty()){ActiveAnimKind=1;ActiveAnimArm=a;a->activeAnim=0;}
        // transform NO trivial (simula el rig movido/rotado/achicado por el usuario)
        a->pos=Vector3(1.2f,0.5f,-0.8f); a->SetRotEuler(Vector3(20,35,-15));
        a->scale=Vector3(0.37f,0.37f,0.37f); a->lastPoseFrame=-999999; a->poseSerial++; m->lastSkinFrame=-999999;
        CurrentFrame=frame; SkinMesh(m); if(!m->skinVertex){err="applyarmtest: sin skinVertex";return false;}
        struct BB { static void measure(Mesh* mm, float* b){ Matrix4 W; mm->GetWorldMatrix(W);
            for(int k=0;k<3;k++){b[k]=1e30f;b[k+3]=-1e30f;}
            for(int i=0;i<mm->vertexSize;i++){ Vector3 p=W*Vector3(mm->skinVertex[i*3],mm->skinVertex[i*3+1],mm->skinVertex[i*3+2]);
                float pv[3]={p.x,p.y,p.z}; for(int c=0;c<3;c++){ if(pv[c]<b[c])b[c]=pv[c]; if(pv[c]>b[c+3])b[c+3]=pv[c]; } } } };
        float b0[6]; BB::measure(m,b0);
        const char* wn=(what==0)?"Location":(what==1)?"Rotation":(what==2)?"Scale":"All";
        printf("      [applyarmtest] Apply %s | armT(%.2f,%.2f,%.2f) armR(%.0f,%.0f,%.0f) armS(%.3f,%.3f,%.3f)\n",
            wn, a->pos.x,a->pos.y,a->pos.z, a->rotEuler.x,a->rotEuler.y,a->rotEuler.z, a->scale.x,a->scale.y,a->scale.z);
        state=editNavigation; InteractionMode=ObjectMode;
        DeselectAll(); ObjSelects.clear(); a->Select(); ObjSelects.push_back((Object*)a); ActiveObj=(Object*)a;
        ApplyTransform(what);
        m->lastSkinFrame=-999999; SkinMesh(m);
        float b1[6]; BB::measure(m,b1);
        float d1=0; for(int k=0;k<6;k++){ float d=fabsf(b1[k]-b0[k]); if(d>d1)d1=d; }
        UndoUndo();
        a->lastPoseFrame=-999999; m->lastSkinFrame=-999999; SkinMesh(m);
        float b2[6]; BB::measure(m,b2);
        float d2=0; for(int k=0;k<6;k++){ float d=fabsf(b2[k]-b0[k]); if(d>d2)d2=d; }
        printf("      [applyarmtest] tras apply armT(%.2f,%.2f,%.2f) armR(%.0f,%.0f,%.0f) armS(%.3f,%.3f,%.3f)\n         world ANTES =(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)\n         world APPLY =(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  maxdiff=%.5f %s\n         world UNDO  =(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  maxdiff=%.5f %s\n",
            a->pos.x,a->pos.y,a->pos.z, a->rotEuler.x,a->rotEuler.y,a->rotEuler.z, a->scale.x,a->scale.y,a->scale.z,
            b0[0],b0[1],b0[2],b0[3],b0[4],b0[5], b1[0],b1[1],b1[2],b1[3],b1[4],b1[5], d1, d1<0.05f?"OK":"DIFF!",
            b2[0],b2[1],b2[2],b2[3],b2[4],b2[5], d2, d2<0.05f?"OK":"DIFF!");
        return true;
    }
    // ---- applyarm [frame] : Apply del modificador Armature -> hornea la pose deformada del frame en la malla editable.
    //      Verifica que skinArmature queda NULL, el modificador se saca, y el bbox de vertex[] paso a la pose deformada. ----
    if (cmd == "applyarm") {
        int frame = 20; ss >> frame;
        Mesh* m = NULL; // primera malla skinneada de la escena
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature && !m) m=(Mesh*)o;
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if (!m) { err="applyarm: no hay malla skinneada"; return false; }
        Armature* a = m->skinArmature;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        if (!a->animations.empty()) { ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=0; } // activar el clip 0 para posar
        CurrentFrame = frame;
        int armMod=-1; for(size_t i=0;i<m->modifiers.size();i++) if(m->modifiers[i]->type==ModifierType::Armature) armMod=(int)i;
        if (armMod<0){ err="applyarm: la malla no tiene modificador Armature"; return false; }
        m->activeModifier = armMod;
        float b0[6]={1e30f,1e30f,1e30f,-1e30f,-1e30f,-1e30f};
        for(int i=0;i<m->vertexSize;i++) for(int c=0;c<3;c++){ float v=m->vertex[i*3+c]; if(v<b0[c])b0[c]=v; if(v>b0[c+3])b0[c+3]=v; }
        int nPrev=(int)m->modifiers.size();
        m->ApplyActiveModifier();
        float b1[6]={1e30f,1e30f,1e30f,-1e30f,-1e30f,-1e30f};
        for(int i=0;i<m->vertexSize;i++) for(int c=0;c<3;c++){ float v=m->vertex[i*3+c]; if(v<b1[c])b1[c]=v; if(v>b1[c+3])b1[c+3]=v; }
        printf("      [applyarm] f=%d skinArmature=%p (0=OK) mods=%d->%d\n         bind   bbox=(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)\n         horneado bbox=(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)\n",
            frame, (void*)m->skinArmature, nPrev, (int)m->modifiers.size(),
            b0[0],b0[1],b0[2],b0[3],b0[4],b0[5], b1[0],b1[1],b1[2],b1[3],b1[4],b1[5]);
        return true;
    }

    handled = false;
    return false;
}
