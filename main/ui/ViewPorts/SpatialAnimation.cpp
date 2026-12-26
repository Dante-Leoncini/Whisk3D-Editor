#include "ViewPorts/SpatialAnimation.h"
#include "ViewPorts/PopUp/TransformRedoPanel.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Editor2D.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/TransformUI.h"
#include "ViewPorts/W3dInput.h"
#include "ViewPorts/NumInput.h"
#include "ViewPorts/Notifications.h"
#include "ViewPorts/LayoutTree.h"
#include "ViewPorts/Gizmo.h"
#include "ViewPorts/Pick3D.h"
#include "animation/Animation.h"
#include "objects/ObjectMode.h"
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "WhiskUI/render/UIOverlay.h"
#include "WhiskUI/core/UI.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "WhiskUI/theme/colors.h"
#include "edit/Proportional.h"
#include "app/variables.h"
#include "Undo.h"
#include "W3dLang.h"
#include "W3dProfile.h"
#include "w3dGraphics.h"
#include <algorithm>
#include <map>
#include <set>
#include <cmath>

namespace gfx = w3dEngine;
extern std::vector<AnimProperty>& ActiveCurves(Object*);
extern VertexAnimation* AnimActiveObject(Object*);
extern bool g_animMix;
extern void W3dStepFrame(int direction);
extern Matrix4 WorldInFrame(Object *, float);
extern void RebindMaterialMeshPart();
namespace {
const int ToolBase = 800;
enum {
    Move = ToolBase,
    Rotate,
    Scale,
    SelectKey,
    SelectCurve,
    ToolView,
    Shift,
    Snap,
    Proportional,
    Cut,
    Undo,
    Redo,
    DeleteKey,
    SelectionToCursor,
    CursorToSelection,
    SnapEnable,
    AllKeys,
    NoKeys,
    IntermediateKeys,
    Property = 820,
    AxisLocks = 824,
    Interp = 830,
    Handle = 850,
    Ease = 860
};
struct Path {
    Object *object;
    int prop;
    std::vector<SpatialCurveRef> channels;
    std::vector<const AnimProperty *> curves;
    std::vector<int> frames;
    Vector3 fallback, origin;
    Vector3 scale;
    bool twoD;
};
struct SpatialPoint {
    size_t path;
    int frame, side; // 0=keyframe, -1/1=entrada/salida
    Vector3 world;
    bool selected;
};
struct Sample {
    Vector3 world;
    float frame;
};
struct Segment {
    size_t path;
    Sample a, b;
    size_t keyInterval;
    bool bright, selected;
};
struct Geometry {
    std::vector<Path> paths;
    std::vector<SpatialPoint> points;
    std::vector<Segment> segments;
};
struct HandleRef {
    SpatialCurveRef ref;
    int frame, side;
};
struct EditKey {
    SpatialCurveRef ref;
    int frame, side;
    keyFrame original, effective;
    Vector3 world;
    Matrix4 basis;
    float distance;
    bool selected;
};
struct SparsePositionAxis {
    int axis;
    bool existed, changed;
    float initial;
    W3dKeys keys;
};
struct TimingTarget {
    SpatialCurveRef ref;
    int start, end, sides;
    bool hadModifier;
    float original[2];
};
struct State {
    bool curveMode, navigate, moving, direct, touchAnchored, touchRelative;
    int touchX, touchY;
    Vector3 touchDelta;
    float touchAngle, touchFactor;
    Object* object;
    bool objectTarget;
    int objectFrame;
    Vector3 initialValue;
    Quaternion initialRotation;
    struct Channel {
        bool existed, hadKeys, hadFrame, edited;
        float value;
    } channels[3];
    unsigned int objectSerial;
    int groups, operation, axis, mx, my, lastX, lastY;
    int wrapOffsetX = 0, wrapOffsetY = 0;
    double tapTime;
    int tapX, tapY, tapProperty, tapStartFrame, tapEndFrame;
    Vector3 pivot, delta, rotateAxis;
    float angle, factor;
    std::vector<HandleRef> handles;
    std::vector<EditKey> edits;
    std::vector<SparsePositionAxis> sparseAxes;
    std::vector<TimingTarget> timingTargets;
    State()
        : curveMode(false), navigate(false), moving(false), direct(false), touchAnchored(false), touchRelative(false), touchX(0), touchY(0), touchAngle(0), touchFactor(1), object(NULL), objectTarget(false), objectFrame(0), channels(), objectSerial(0), groups(1), operation(0), axis(-1), mx(0),
          my(0), lastX(0), lastY(0), tapTime(-1000), tapX(0), tapY(0), tapProperty(-1), tapStartFrame(0), tapEndFrame(0), angle(0), factor(1) {}
};
std::map<const ViewportBase *, State> &States() {
    static std::map<const ViewportBase *, State> states;
    return states;
}
State *Find(const ViewportBase *view) {
    std::map<const ViewportBase *, State>::iterator it = States().find(view);
    return it == States().end() ? NULL : &it->second;
}
ViewportBase *selectionView = NULL;
bool Same(const SpatialCurveRef &a, const SpatialCurveRef &b) {
    return a.owner == b.owner && a.property == b.property && a.component == b.component;
}
void TimingTargets(const ViewportBase *view, const State &st, std::vector<TimingTarget> &out) {
    if (!SpatialAnimationCanEdit(view) || ActiveObj->serial != st.objectSerial) return;
    std::vector<SpatialCurveRef> refs;
    SpatialObjectCurves(ActiveObj, refs);
    // A spatial node is the union of the keys on its axes. The interval must
    // be identical even for an axis that has no key at either boundary.
    for (int group = AnimPosition; group <= AnimScale; ++group) {
        if (!(st.groups & (1 << (group - AnimPosition)))) continue;
        std::map<int, bool> selected;
        for (size_t c = 0; c < refs.size(); ++c) {
            if (refs[c].group != group) continue;
            const AnimProperty* ap = SpatialResolveCurve(refs[c]);
            if (!ap) continue;
            for (size_t k = 0; k < ap->keyframes.size(); ++k) {
                int f = ap->keyframes.Frame(k);
                bool& isSelected = selected[f];
                isSelected = isSelected || SpatialKeySelected(refs[c], f);
            }
        }
        if (selected.empty()) continue;
        std::map<int,bool>::const_iterator left = selected.begin(), right = left;
        for (++right; right != selected.end(); ++left, ++right) {
            int sides = (left->second ? 1 : 0) | (right->second ? 2 : 0);
            if (!sides || (st.curveMode && sides != 3)) continue;
            for (size_t c = 0; c < refs.size(); ++c) {
                if (refs[c].group != group) continue;
                TimingTarget target = {refs[c], left->first, right->first, sides, false, {1,1}};
                out.push_back(target);
            }
        }
    }
}
int TimingModifier(const AnimProperty& ap, const TimingTarget& target) {
    for (size_t i = 0; i < ap.mods.size(); ++i) {
        const KfModifier& m = ap.mods[i];
        if (m.type == KfModPathSpeed && m.start == target.start && m.end == target.end) return (int)i;
    }
    return -1;
}
bool PathKeySelected(const Path &path, int frame) {
    for (size_t c = 0; c < path.channels.size(); ++c)
        if (SpatialKeySelected(path.channels[c], frame)) return true;
    return false;
}
int KeyIndex(const AnimProperty &ap, int frame) {
    size_t first = 0, end = ap.keyframes.size();
    while (first < end) {
        const size_t mid = first+(end-first)/2;
        if (ap.keyframes.Frame(mid) < frame) first = mid+1;
        else end = mid;
    }
    return first < ap.keyframes.size() && ap.keyframes.Frame(first) == frame ? (int)first : -1;
}
int Component(const Path &, const SpatialCurveRef &ref) { return ref.axis; }
bool HasHandle(const AnimProperty &ap, int i, int side) {
    return side < 0 ? i > 0 && ap.keyframes.Key(i - 1).Interpolation == KfBezier
                    : i + 1 < (int)ap.keyframes.size() && ap.keyframes.Key(i).Interpolation == KfBezier;
}
bool HandleSelected(const State &st, const Path &p, int frame, int side) {
    for (size_t h = 0; h < st.handles.size(); ++h)
        for (size_t c = 0; c < p.channels.size(); ++c)
            if (st.handles[h].frame == frame && st.handles[h].side == side && Same(st.handles[h].ref, p.channels[c]))
                return true;
    return false;
}
Matrix4 Space(const Path &p, float frame) {
    Matrix4 m;
    m.Identity();
    if (!p.twoD && p.prop == AnimPosition)
        return WorldInFrame(p.object->Parent, frame);
    m.m[0] = p.scale.x;
    m.m[5] = p.scale.y;
    m.m[10] = p.scale.z;
    m.m[12] = p.origin.x;
    m.m[13] = p.origin.y;
    m.m[14] = p.origin.z;
    return m;
}
Vector3 Value(const Path &p, float frame) {
    Vector3 v = p.fallback;
    for (size_t c = 0; c < p.channels.size(); ++c) {
        const AnimProperty *ap = p.curves[c];
        if (ap) {
            const int axis = Component(p,p.channels[c]);
            v[axis] = ap->EvalF(frame,v[axis]);
        }
    }
    return v;
}
Vector3 World(const Path &p, float frame) { return Space(p, frame) * Value(p, frame); }
Vector3 HandleWorld(const Path &p, int frame, int side, bool &exists) {
    Vector3 v = Value(p, (float)frame);
    exists = false;
    for (size_t c = 0; c < p.channels.size(); ++c) {
        const AnimProperty *ap = p.curves[c];
        if (!ap)
            continue;
        const int i = KeyIndex(*ap, frame);
        if (i < 0 || !HasHandle(*ap, i, side))
            continue;
        float df, dv;
        ap->EffectiveHandle(i, side > 0, df, dv);
        v[Component(p, p.channels[c])] = ap->keyframes.Value(i) + dv;
        exists = true;
    }
    return Space(p, (float)frame) * v;
}
bool Project(ViewportBase *view, const Vector3 &world, float &x, float &y) {
    if (view->ViewportKind() == 1)
        return ((Viewport3D *)view)->ProjectPoint(world, x, y);
    Editor2D *ed = (Editor2D *)view;
    x = world.x * ed->lastEsc + ed->lastFx;
    y = world.y * ed->lastEsc + ed->lastFy;
    return true;
}
// Inverse of the monotone speed map. Keep the original geometry samples in
// the polyline even if several of them pass between two display frames.
float GeometrySampleFrame(const KfModifier& m, int sample, int steps) {
    if (sample == steps) return m.end;
    const double odds = double(sample) / (steps - sample);
    const double d = m.startSpeed - m.endSpeed*odds;
    const double root = sqrt(d*d + 4.0*odds);
    const double z = d > 0 ? 2.0*odds/(root+d) : (root-d)*0.5;
    return (float)(m.start + (m.end-m.start)*(z/(1.0+z)));
}
void Build(ViewportBase *view, const State &st, Geometry &geo, bool sample = true) {
    const bool twoD = view->ViewportKind() == 6;
    Object *obj = ActiveObj;
    if (!SpatialAnimationCanEdit(view) || obj->serial != st.objectSerial) return;
    {
        std::vector<SpatialCurveRef> refs;
        SpatialObjectCurves(obj, refs);
        if (refs.empty())
            return;
        Vector3 origin = obj->GetGlobalPosition(), reference(1, 1, 1);
        if (twoD) {
            Editor2D *ed = (Editor2D *)view;
            bool visible = false;
            for (size_t i = 0; i < ed->positions.size(); ++i)
                if (ed->positions[i].obj == obj && ed->lastEsc > 0) {
                    origin = Vector3((ed->positions[i].sx - ed->lastFx) / ed->lastEsc,
                                     (ed->positions[i].sy - ed->lastFy) / ed->lastEsc, 0);
                    reference = Vector3(ed->positions[i].refW / ed->lastEsc, ed->positions[i].refH / ed->lastEsc, 1);
                    if (reference.x <= 0)
                        reference.x = 1;
                    if (reference.y <= 0)
                        reference.y = 1;
                    visible = true;
                    break;
                }
            if (!visible)
                return;
        }
        obj->UpdateDisplayRot();
        for (int g = 0; g < 3; ++g) {
            if (!(st.groups & (1 << g)))
                continue;
            Path p;
            p.object = obj;
            p.prop = AnimPosition + g;
            p.twoD = twoD;
            p.scale = Vector3(1, 1, 1);
            p.origin = origin;
            p.fallback = g == 0 ? obj->pos : g == 1 ? obj->rotEuler : obj->scale;
            if (g == 0) {
                p.origin = twoD ? origin - Vector3(obj->pos.x * reference.x, obj->pos.y * reference.y, 0) : Vector3();
                if (twoD)
                    p.scale = reference;
            } else if (g == 1) {
                p.scale = twoD ? Vector3(1, 1, 1) : Vector3(1, 1, 1) * (1.0f / 90.0f);
                if (twoD && UI2D_Rot2dOf(obj))
                    p.fallback = Vector3(*UI2D_Rot2dOf(obj), 0, 0);
            } else if (twoD)
                p.scale = Vector3(50, 50, 50);
            std::set<int> frames;
            for (size_t c = 0; c < refs.size(); ++c) {
                if (refs[c].group != p.prop)
                    continue;
                const AnimProperty *ap = SpatialResolveCurve(refs[c]);
                if (!ap)
                    continue;
                p.channels.push_back(refs[c]);
                p.curves.push_back(ap);
                for (size_t k = 0; k < ap->keyframes.size(); ++k)
                    frames.insert(ap->keyframes.Frame(k));
            }
            if (frames.empty())
                continue;
            p.frames.assign(frames.begin(), frames.end());
            const size_t index = geo.paths.size();
            geo.paths.push_back(p);
            bool bright = true;
            for (size_t k = 0; k < p.frames.size(); ++k) {
                const int f = p.frames[k];
                SpatialPoint pt;
                pt.path = index;
                pt.frame = f;
                pt.side = 0;
                pt.world = World(p, (float)f);
                pt.selected = PathKeySelected(p, f);
                geo.points.push_back(pt);
                if (pt.selected && !st.curveMode) {
                    for (int side = -1; side <= 1; side += 2) {
                        bool exists = false;
                        SpatialPoint h = pt;
                        h.side = side;
                        h.world = HandleWorld(p, f, side, exists);
                        h.selected = HandleSelected(st, p, f, side);
                        if (exists)
                            geo.points.push_back(h);
                    }
                }
                if (sample && k + 1 < p.frames.size()) {
                    float start = (float)f, end = (float)p.frames[k + 1];
                    // Como el rastro de movimiento: un tramo claro u oscuro por frame.
                    // Los intervalos extraordinariamente largos se muestrean para mantener fluida la vista.
                    const int steps = (int)(std::min)(4096.0f, (std::max)(1.0f, end - start));
                    const bool selected = pt.selected && PathKeySelected(p, p.frames[k + 1]);
                    Sample prev;
                    prev.frame = start;
                    prev.world = World(p,start);
                    const KfModifier* speed = NULL;
                    for (size_t i = 0; i < p.curves[0]->mods.size(); ++i) {
                        const KfModifier& m = p.curves[0]->mods[i];
                        if (m.type == KfModPathSpeed && m.active && m.start == start && m.end == end &&
                            (m.startSpeed != 1.0f || m.endSpeed != 1.0f)) { speed = &m; break; }
                    }
                    int geometrySample = 1;
                    float geometryFrame = speed ? GeometrySampleFrame(*speed,1,steps) : end;
                    for (int j = 1; j <= steps;) {
                        Sample next;
                        const float tick = (float)(start + (double(end) - start) * j / steps);
                        next.frame = (std::min)(tick, geometryFrame);
                        if (speed && next.frame == geometryFrame && geometrySample < steps)
                            geometryFrame = GeometrySampleFrame(*speed,++geometrySample,steps);
                        const bool tickEnd = next.frame == tick;
                        if (tickEnd) ++j;
                        if (next.frame <= prev.frame) continue;
                        next.world = World(p, next.frame);
                        Segment seg;
                        seg.path = index;
                        seg.a = prev;
                        seg.b = next;
                        seg.keyInterval = k;
                        seg.bright = bright;
                        seg.selected = selected;
                        if (tickEnd) bright = !bright;
                        geo.segments.push_back(seg);
                        prev = next;
                    }
                }
            }
        }
    }
}
float HitRadius() { return (ToolbarUsesTouch() ? 20.0f : 8.0f) * GlobalScale; }
void SeparateShortHandle(float kx, float ky, int side, float &x, float &y) {
    const float dx = x - kx, dy = y - ky;
    const float length = sqrtf(dx * dx + dy * dy);
    const float minLength = (ToolbarUsesTouch() ? 48.0f : 32.0f) * GlobalScale;
    // Un handle plano tiene desplazamiento en tiempo, pero puede coincidir con la clave en 3D.
    // Separar su control visual del centro del gizmo permite agarrarlo sin modificar la curva.
    if (length < 4.0f * GlobalScale) {
        x = kx + (float)side * minLength * 0.8f;
        y = ky - minLength * 0.6f;
    } else if (length < minLength) {
        x = kx + dx * minLength / length;
        y = ky + dy * minLength / length;
    }
}
bool ProjectControl(ViewportBase *view, const Geometry &geo, const SpatialPoint &p, float &x, float &y) {
    if (!p.side) return Project(view, p.world, x, y);
    const Path &path = geo.paths[p.path];
    float kx, ky;
    if (!Project(view, World(path, (float)p.frame), kx, ky)) return false;
    if (!Project(view, p.world, x, y)) { x = kx; y = ky; }
    SeparateShortHandle(kx, ky, p.side, x, y);

    // En perspectiva los dos handles tambien pueden quedar uno encima del otro.
    bool exists;
    const Vector3 other = HandleWorld(path, p.frame, -p.side, exists);
    if (!exists) return true;
    float ox, oy;
    if (!Project(view, other, ox, oy)) { ox = kx; oy = ky; }
    SeparateShortHandle(kx, ky, -p.side, ox, oy);
    float dx = x - ox, dy = y - oy;
    const float distance = sqrtf(dx * dx + dy * dy);
    const float gap = (ToolbarUsesTouch() ? 24.0f : 16.0f) * GlobalScale;
    if (distance < gap) {
        if (distance < 0.01f) {
            dx = -(y - ky) * p.side;
            dy = (x - kx) * p.side;
        }
        const float length = sqrtf(dx * dx + dy * dy);
        const float offset = (gap - distance) / (2.0f * length);
        x += dx * offset;
        y += dy * offset;
    }
    return true;
}
int PickPoint(ViewportBase *view, const State &st, const Geometry &geo, int mx, int my, bool keysOnly = false) {
    const float x = mx - view->x, y = my - view->y;
    float best = HitRadius() * HitRadius();
    int picked = -1;
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (keysOnly && p.side) continue;
        float px, py;
        if (!ProjectControl(view, geo, p, px, py))
            continue;
        float d = (px - x) * (px - x) + (py - y) * (py - y);
        // Si dos claves se dibujan en el mismo píxel, se puede elegir cada una con el cabezal.
        if (picked >= 0 && !p.side && !geo.points[picked].side &&
            p.frame != geo.points[picked].frame && (p.frame == CurrentFrame || geo.points[picked].frame == CurrentFrame)) {
            float prevX, prevY;
            if (ProjectControl(view, geo, geo.points[picked], prevX, prevY) &&
                (int)floorf(px + 0.5f) == (int)floorf(prevX + 0.5f) &&
                (int)floorf(py + 0.5f) == (int)floorf(prevY + 0.5f)) {
                if (p.frame == CurrentFrame) { best = d; picked = (int)i; }
                continue;
            }
        }
        if (d < best || (picked >= 0 && d == best && p.side && !geo.points[picked].side)) {
            best = d;
            picked = (int)i;
        }
    }
    return picked;
}
int PickSegment(ViewportBase *view, const Geometry &geo, int mx, int my, float &frame) {
    float best = HitRadius() * HitRadius();
    int hit = -1;
    const float x = mx - view->x, y = my - view->y;
    for (size_t i = 0; i < geo.segments.size(); ++i) {
        const Segment &s = geo.segments[i];
        float ax, ay, bx, by;
        if (!Project(view, s.a.world, ax, ay) || !Project(view, s.b.world, bx, by))
            continue;
        float dx = bx - ax, dy = by - ay, n = dx * dx + dy * dy;
        float t = n < 1e-8f ? 0.0f : (std::max)(0.0f, (std::min)(1.0f, ((x - ax) * dx + (y - ay) * dy) / n));
        float ex = ax + t * dx - x, ey = ay + t * dy - y;
        float d = ex * ex + ey * ey;
        if (d < best) {
            best = d;
            hit = (int)i;
            frame = s.a.frame + t * (s.b.frame - s.a.frame);
        }
    }
    return hit;
}
void AppendKeys(const Path &path, int frame, std::vector<SpatialKeyRef> &keys) {
    for (size_t c = 0; c < path.channels.size(); ++c) {
        const AnimProperty *ap = SpatialResolveCurve(path.channels[c]);
        if (!ap || KeyIndex(*ap, frame) < 0)
            continue;
        SpatialKeyRef k;
        k.curve = path.channels[c];
        k.frame = frame;
        keys.push_back(k);
    }
}
// A path node can be keyed on only one axis. Use the union of the channel frames.
void AppendIntermediateKeys(const Path& path, int a, int b, std::vector<SpatialKeyRef>& keys) {
    if (a > b) std::swap(a,b);
    for (size_t i = 0; i < path.frames.size(); ++i) {
        const int f = path.frames[i];
        if (a < f && f < b) AppendKeys(path,f,keys);
    }
}
void SelectPointRange(State& st, const Path& path, int frame) {
    std::vector<SpatialKeyRef> keys;
    for (size_t c = 0; c < path.channels.size(); ++c) {
        int anchor;
        if (!SpatialActiveFrame(path.channels[c],anchor)) continue;
        AppendIntermediateKeys(path,anchor,frame,keys);
        break;
    }
    AppendKeys(path,frame,keys); // The clicked node remains the active end in both directions.
    st.objectTarget = st.curveMode = false;
    st.handles.clear();
    SpatialSelectKeys(keys,true,false);
}
void SelectIntermediateKeys(ViewportBase* view, State& st) {
    Geometry geo;
    Build(view,st,geo,false);
    std::vector<SpatialKeyRef> keys;
    for (size_t p = 0; p < geo.paths.size(); ++p) {
        const Path& path = geo.paths[p];
        size_t first = path.frames.size(), last = 0;
        for (size_t i = 0; i < path.frames.size(); ++i) {
            if (!PathKeySelected(path,path.frames[i])) continue;
            if (first == path.frames.size()) first = i;
            last = i;
        }
        if (first < last) AppendIntermediateKeys(path,path.frames[first],path.frames[last],keys);
    }
    if (keys.empty()) return;
    st.handles.clear();
    st.objectTarget = st.curveMode = false;
    SpatialSelectKeys(keys,true,false,false);
}
void SelectPoint(State &st, const Path &path, const SpatialPoint &point, bool extend, bool toggle) {
    SpatialUseSelection();
    st.objectTarget = false;
    if (point.side == 0) {
        st.curveMode = false;
        if (!extend)
            st.handles.clear();
        std::vector<SpatialKeyRef> keys;
        AppendKeys(path, point.frame, keys);
        SpatialSelectKeys(keys, extend, toggle);
        for (size_t h = st.handles.size(); h-- > 0;)
            if (!SpatialKeySelected(st.handles[h].ref, st.handles[h].frame))
                st.handles.erase(st.handles.begin() + h);
        return;
    }
    if (!extend)
        st.handles.clear();
    for (size_t c = 0; c < path.channels.size(); ++c) {
        const AnimProperty *ap = SpatialResolveCurve(path.channels[c]);
        if (!ap)
            continue;
        int i = KeyIndex(*ap, point.frame);
        if (i < 0 || !HasHandle(*ap, i, point.side))
            continue;
        HandleRef h;
        h.ref = path.channels[c];
        h.frame = point.frame;
        h.side = point.side;
        bool found = false;
        for (size_t j = 0; j < st.handles.size(); ++j)
            if (st.handles[j].frame == h.frame && st.handles[j].side == h.side && Same(st.handles[j].ref, h.ref)) {
                found = true;
                if (toggle)
                    st.handles.erase(st.handles.begin() + j);
                break;
            }
        if (!found)
            st.handles.push_back(h);
    }
    g_redraw = true;
}
void Insert(const Path &p, int frame, std::vector<SpatialKeyRef> &inserted) {
    for (size_t c = 0; c < p.channels.size(); ++c) {
        AnimProperty *ap = SpatialResolveCurve(p.channels[c], true);
        if (ap && AnimationCurveInsert(*ap, frame)) {
            SpatialKeyRef k;
            k.curve = p.channels[c];
            k.frame = frame;
            inserted.push_back(k);
        }
    }
}
void Changed() {
    InvalidateAnimAndRedraw();
}
bool CanSubdivide(ViewportBase *view, const State &st) {
    if (!SpatialAnimationCanEdit(view)) return false;
    std::vector<SpatialCurveRef> refs;
    SpatialObjectCurves(ActiveObj,refs);
    for (size_t c=0;c<refs.size();++c) {
        if (!(st.groups & (1 << (refs[c].group-AnimPosition)))) continue;
        const AnimProperty *ap=SpatialResolveCurve(refs[c]);
        if (!ap) continue;
        for (size_t k=1;k<ap->keyframes.size();++k) {
            int a=ap->keyframes.Frame(k-1), b=ap->keyframes.Frame(k);
            if (b-a>=2 && SpatialKeySelected(refs[c],a) && SpatialKeySelected(refs[c],b)) return true;
        }
    }
    return false;
}
void CutPaths(ViewportBase *view, State &st) {
    Geometry geo;
    Build(view, st, geo, false);
    std::vector<SpatialKeyRef> inserted;
    UndoKeyframesStart();
    for (size_t p = 0; p < geo.paths.size(); ++p) {
        const Path &path = geo.paths[p];
        for (size_t c = 0; c < path.channels.size(); ++c) {
            AnimProperty *ap = SpatialResolveCurve(path.channels[c], true);
            if (!ap)
                continue;
            for (size_t i = ap->keyframes.size(); i-- > 1;) {
                int a = ap->keyframes.Frame(i - 1), b = ap->keyframes.Frame(i);
                if (b - a < 2 || !SpatialKeySelected(path.channels[c], a) || !SpatialKeySelected(path.channels[c], b))
                    continue;
                int f = a + (b - a) / 2;
                if (AnimationCurveInsert(*ap, f)) {
                    SpatialKeyRef k;
                    k.curve = path.channels[c];
                    k.frame = f;
                    inserted.push_back(k);
                }
            }
        }
    }
    UndoKeyframesConfirm();
    if (!inserted.empty()) {
        st.handles.clear();
        SpatialSelectKeys(inserted, false, false);
        Changed();
    }
}
void DeleteKeys(ViewportBase *view, State &st) {
    Geometry geo;
    Build(view, st, geo, false);
    UndoKeyframesStart();
    for (size_t p = 0; p < geo.paths.size(); ++p)
        for (size_t c = 0; c < geo.paths[p].channels.size(); ++c) {
            const SpatialCurveRef &ref = geo.paths[p].channels[c];
            AnimProperty *ap = SpatialResolveCurve(ref, true);
            if (!ap)
                continue;
            for (size_t i = ap->keyframes.size(); i-- > 0;)
                if (SpatialKeySelected(ref, ap->keyframes.Frame(i)))
                    DeleteKeyframeKeepingShape(*ap, ap->keyframes.Frame(i));
        }
    UndoKeyframesConfirm();
    st.handles.clear();
    SpatialClearSelection();
    Changed();
}
void KeyDiamond(float x, float y, float r) {
    const float vertices[] = {x-r, y, x, y-r, x+r, y, x-r, y, x+r, y, x, y+r};
    gfx::VertexPointer2f(0, vertices);
    gfx::DrawTrianglesArray(6);
}
void CursorSquare(float x, float y, float r) {
    const float vertices[] = {x-r, y-r, x+r, y-r, x+r, y+r, x-r, y+r, x-r, y-r};
    gfx::VertexPointer2f(0, vertices);
    gfx::DrawLineStrip(5);
}
bool LineQuad(float x, float y, float xx, float yy, float width, float *vertices) {
    const float dx = xx - x, dy = yy - y;
    const float length = sqrtf(dx * dx + dy * dy);
    if (length < 1e-5f) return false;
    const float nx = -dy * width / (2 * length), ny = dx * width / (2 * length);
    float a[] = {x + nx, y + ny, xx + nx, yy + ny, xx - nx, yy - ny,
                 x + nx, y + ny, xx - nx, yy - ny, x - nx, y - ny};
    std::copy(a, a + 12, vertices);
    return true;
}
void HandleLine(float x, float y, float xx, float yy, float width) {
    float a[12];
    if (!LineQuad(x, y, xx, yy, width, a)) return;
    gfx::VertexPointer2f(0, a);
    gfx::DrawTrianglesArray(6);
}
void HandleDot(float x, float y, float r) {
    float a[] = {x-r, y-r, x+r, y-r, x+r, y+r, x-r, y-r, x+r, y+r, x-r, y+r};
    gfx::VertexPointer2f(0, a);
    gfx::DrawTrianglesArray(6);
}
void SelectAll(ViewportBase *view, State &st) {
    st.objectTarget = false;
    Geometry geo;
    Build(view, st, geo, false);
    std::vector<SpatialKeyRef> keys;
    for (size_t i = 0; i < geo.paths.size(); ++i)
        for (size_t k = 0; k < geo.paths[i].frames.size(); ++k)
            AppendKeys(geo.paths[i], geo.paths[i].frames[k], keys);
    st.handles.clear();
    SpatialSelectKeys(keys, false, false);
}
void Forget(ViewportBase *view) {
    SpatialAnimationTimingEnd(view, true);
    if (Find(view))
        SpatialAnimationRelease(view, true);
    States().erase(view);
    if (selectionView == view) {
        selectionView = NULL;
        SpatialEndSelection();
    }
}
} // namespace

bool SpatialAnimationCanEdit(const ViewportBase *view) {
    return view && (view->ViewportKind() == 1 || view->ViewportKind() == 6) &&
           W3dObjectLive(ActiveObj) && ActiveObj->select && !ActiveObj->noTransform &&
           (UI2D_IsElement2D(ActiveObj) == (view->ViewportKind() == 6));
}
bool SpatialAnimationMode(const ViewportBase *view) {
    State *st = Find(view);
    if (!st) return false;
    if (SpatialAnimationCanEdit(view) && st->objectSerial == ActiveObj->serial) return true;
    Forget(const_cast<ViewportBase *>(view));
    return false;
}
void SpatialAnimationSetMode(ViewportBase *view, bool on) {
    if (!view || (view->ViewportKind() != 1 && view->ViewportKind() != 6))
        return;
    static const bool registered = ViewportForgetRegister(Forget);
    (void)registered;
    if (on) {
        if (!SpatialAnimationCanEdit(view)) return;
        if (!SpatialAnimationMode(view)) {
            States()[view] = State();
            States()[view].object = ActiveObj;
            States()[view].objectSerial = ActiveObj->serial;
            SpatialClearSelection();
            selectionView = view;
            W3dAnimCurvesInvalidate();
            ApplyObjectAnimationPose();
        }
    } else {
        if (TransformRedoOpen(view)) TransformRedoClose();
        Forget(view);
    }
    SpatialAnimationBarSync(view);
    g_redraw = true;
}
bool SpatialAnimationKeepLayout() {
    bool keep = false;
    for (std::map<const ViewportBase*,State>::iterator it = States().begin(); it != States().end(); ++it) {
        if (!SpatialAnimationCanEdit(it->first) || it->second.objectSerial != ActiveObj->serial) continue;
        State &st = it->second;
        st.touchAnchored = false;
        if (st.moving) {
            st.direct = false;
            GizmoSuspendSpatialDrag(const_cast<ViewportBase*>(it->first));
        }
        keep = true;
    }
    return keep;
}
bool SpatialAnimationMoving(const ViewportBase *view) {
    State *s = Find(view);
    return s && s->moving;
}
int SpatialAnimationTimingMask(const ViewportBase *view) {
    const State *st = Find(view);
    if (!st || st->moving) return 0;
    std::vector<TimingTarget> targets;
    TimingTargets(view, *st, targets);
    int mask = 0;
    for (size_t i = 0; i < targets.size(); ++i) mask |= targets[i].sides;
    return mask;
}
bool SpatialAnimationTimingVisible(const ViewportBase *view) {
    return SpatialAnimationTimingMask(view) != 0;
}
bool SpatialAnimationTimingKeyMode(const ViewportBase *view) {
    const State *st = Find(view);
    return st && !st->curveMode;
}
const char *SpatialAnimationTimingLabel(const ViewportBase *view, int side) {
    return SpatialAnimationTimingKeyMode(view)
        ? (side == 0 ? "Outgoing Speed" : "Incoming Speed")
        : (side == 0 ? "Start Speed" : "End Speed");
}
float SpatialAnimationTimingValue(const ViewportBase *view, int side, bool* modified) {
    if (modified) *modified = false;
    const State *st = Find(view);
    if (!st || side < 0 || side > 1) return 0.0f;
    std::vector<TimingTarget> targets;
    TimingTargets(view, *st, targets);
    float sum = 0;
    int count = 0;
    for (size_t i = 0; i < targets.size(); ++i) {
        if (!(targets[i].sides & (1 << side))) continue;
        const AnimProperty* ap = SpatialResolveCurve(targets[i].ref);
        if (!ap) continue;
        const int m = TimingModifier(*ap, targets[i]);
        if (modified && m >= 0) *modified = true;
        sum += m < 0 ? 1.0f : (side ? ap->mods[m].endSpeed : ap->mods[m].startSpeed);
        ++count;
    }
    return count ? sum / count : 0.0f;
}
bool SpatialAnimationTimingBegin(ViewportBase *view) {
    State *st = Find(view);
    if (!st || st->moving) return false;
    if (!st->timingTargets.empty()) return true;
    TimingTargets(view, *st, st->timingTargets);
    if (st->timingTargets.empty()) return false;
    for (size_t i = 0; i < st->timingTargets.size(); ++i) {
        TimingTarget& target = st->timingTargets[i];
        const AnimProperty* ap = SpatialResolveCurve(target.ref);
        const int m = ap ? TimingModifier(*ap, target) : -1;
        target.hadModifier = m >= 0;
        if (m >= 0) {
            target.original[0] = ap->mods[m].startSpeed;
            target.original[1] = ap->mods[m].endSpeed;
        }
    }
    UndoKeyframesStart();
    return true;
}
void SpatialAnimationTimingSet(ViewportBase *view, int side, float value) {
    State *st = Find(view);
    if (!st || side < 0 || side > 1 || !std::isfinite(value)) return;
    const bool single = st->timingTargets.empty();
    if (single && !SpatialAnimationTimingBegin(view)) return;
    value = (std::max)(0.0f, value);
    bool changed = false, added = false;
    for (size_t i = 0; i < st->timingTargets.size(); ++i) {
        const TimingTarget& target = st->timingTargets[i];
        if (!(target.sides & (1 << side))) continue;
        AnimProperty* ap = SpatialResolveCurve(target.ref,true);
        if (!ap) continue;
        int index = TimingModifier(*ap, target);
        if (index < 0) {
            if (value == 1.0f) continue;
            KfModifier m(KfModPathSpeed);
            m.start = target.start;
            m.end = target.end;
            index = (int)ap->mods.size();
            ap->mods.push_back(m);
            added = true;
        }
        float& speed = side ? ap->mods[index].endSpeed : ap->mods[index].startSpeed;
        if (speed != value) { speed = value; changed = true; }
    }
    if (added) Notify(T("Path speed modifier added"), false);
    if (changed) Changed();
    if (single) SpatialAnimationTimingEnd(view);
}
void SpatialAnimationTimingEnd(ViewportBase *view, bool cancel) {
    State *st = Find(view);
    if (!st || st->timingTargets.empty()) return;
    if (cancel)
        for (size_t i = 0; i < st->timingTargets.size(); ++i) {
            const TimingTarget& target = st->timingTargets[i];
            AnimProperty* ap = SpatialResolveCurve(target.ref,true);
            const int m = ap ? TimingModifier(*ap, target) : -1;
            if (m < 0) continue;
            if (!target.hadModifier) ap->mods.erase(ap->mods.begin()+m);
            else {
                ap->mods[m].startSpeed = target.original[0];
                ap->mods[m].endSpeed = target.original[1];
            }
        }
    st->timingTargets.clear();
    UndoKeyframesConfirm();
    Changed();
}
static void RemoveTimingModifier(int side) {
    ViewportBase* view = viewPortActive;
    if (!SpatialAnimationTimingBegin(view)) return;
    const std::vector<TimingTarget>& targets = Find(view)->timingTargets;
    for (size_t i = 0; i < targets.size(); ++i) {
        if (!(targets[i].sides & (1 << side))) continue;
        AnimProperty* ap = SpatialResolveCurve(targets[i].ref, true);
        const int m = ap ? TimingModifier(*ap, targets[i]) : -1;
        if (m >= 0) ap->mods.erase(ap->mods.begin()+m);
    }
    SpatialAnimationTimingEnd(view);
}
bool SpatialAnimationTimingContext(ViewportBase* view, int mx, int my) {
    if (!view || !SpatialAnimationMode(view) || !view->OnBrushBar(mx,my)) return false;
    int side = SpatialAnimationTimingSideAt(view,mx);
    bool modified = false;
    SpatialAnimationTimingValue(view, side, &modified);
    if (!modified) return false;
    static PopupMenu menu;
    if (OpenMenu) OpenMenu->Close();
    menu.Clear();
    menu.title = T("Path Speed");
    menu.action = RemoveTimingModifier;
    menu.Add(T("Delete Modifier"),side,IconType::trash);
    viewPortActive = view;
    menu.Open(mx,my,MenuScreenW,MenuScreenH);
    OpenMenu = &menu;
    return true;
}
bool SpatialAnimationFocus(ViewportBase *view) {
    State *st = Find(view);
    if (!st) return false;
    if (st->moving) return true;
    if (st->objectTarget) return false;
    Geometry geo;
    Build(view, *st, geo);
    if (geo.points.empty()) return false;

    bool hasKeys = false, hasHandles = false;
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (p.selected && p.side) hasHandles = true;
        if (p.selected && !p.side) hasKeys = true;
    }
    const bool all = !hasKeys && !hasHandles;
    std::vector<Vector3> points;
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (all || (hasHandles ? p.side && p.selected : p.selected || p.side)) {
            points.push_back(p.world);
            if (hasHandles && p.side)
                points.push_back(World(geo.paths[p.path], (float)p.frame));
        }
    }
    // Incluir toda la forma visible de los tramos elegidos, incluyendo los extremos entre las claves.
    for (size_t i = 0; i < geo.segments.size(); ++i) {
        const Segment &seg = geo.segments[i];
        if (all || (st->curveMode && seg.selected)) {
            points.push_back(seg.a.world);
            points.push_back(seg.b.world);
        }
    }
    if (points.empty()) return false;
    Vector3 lo = points[0], hi = points[0];
    for (size_t i = 1; i < points.size(); ++i)
        for (int c = 0; c < 3; ++c) {
            lo[c] = (std::min)(lo[c], points[i][c]);
            hi[c] = (std::max)(hi[c], points[i][c]);
        }
    if (view->ViewportKind() == 1) {
        const Vector3 center = (lo + hi) * 0.5f;
        static_cast<Viewport3D *>(view)->FrameRadius(center, (hi - center).Length());
    } else {
        Editor2DFrameBounds(static_cast<Editor2D *>(view), lo.x, lo.y, hi.x, hi.y);
    }
    g_redraw = true;
    return true;
}
void SpatialAnimationRender(ViewportBase *view) {
    State *st = Find(view);
    if (!st)
        return;
    Geometry geo;
    Build(view, *st, geo);
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    gfx::EnableArray(gfx::VertexArray);
    gfx::DisableArray(gfx::ColorArray);
    const float colors[3][3] = {{.95f, .95f, 1}, {.7f, .45f, 1}, {.25f, .8f, .95f}};
    gfx::LineWidth((float)(2 * GlobalScale));
    static std::vector<float> trails[3][2][2];
    for (int g = 0; g < 3; ++g)
        for (int s = 0; s < 2; ++s)
            for (int b = 0; b < 2; ++b) trails[g][s][b].clear();
    if (view->ViewportKind() == 6 && st->moving && st->axis >= 0) {
        float x, y;
        if (Project(view, st->pivot, x, y)) {
            const float *c = TbAxisColor(st->axis);
            gfx::Color4f(c[0], c[1], c[2], 1);
            if (st->axis == 0) HandleLine(0, y, (float)view->width, y, 2.0f * GlobalScale);
            else HandleLine(x, 0, x, (float)view->height, 2.0f * GlobalScale);
        }
    }
    for (size_t i = 0; i < geo.segments.size(); ++i) {
        const Segment &seg = geo.segments[i];
        float ax, ay, bx, by;
        if (!Project(view, seg.a.world, ax, ay) || !Project(view, seg.b.world, bx, by))
            continue;
        const Path &path = geo.paths[seg.path];
        const bool selected = st->curveMode && seg.selected;
        std::vector<float> &line = trails[path.prop - AnimPosition][selected ? 1 : 0][seg.bright ? 1 : 0];
        float vertices[12];
        if (LineQuad(ax, ay, bx, by, 2.0f * GlobalScale, vertices))
            line.insert(line.end(), vertices, vertices + 12);
    }
    for (int g = 0; g < 3; ++g)
        for (int selected = 0; selected < 2; ++selected)
            for (int bright = 0; bright < 2; ++bright) {
                const std::vector<float> &line = trails[g][selected][bright];
                if (line.empty()) continue;
                const float *c = selected ? ColorList[(int)ColorID::accent] : colors[g];
                const float shade = bright ? 1.0f : 0.32f;
                gfx::Color4f(c[0]*shade, c[1]*shade, c[2]*shade, 1);
                gfx::VertexPointer2f(0, &line[0]);
                gfx::DrawTrianglesArray((int)(line.size() / 2));
            }
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (!p.side) continue;
        float x, y, kx, ky;
        if (!ProjectControl(view, geo, p, x, y) ||
            !Project(view, World(geo.paths[p.path], (float)p.frame), kx, ky)) continue;
        const float r = (ToolbarUsesTouch() ? 7.0f : 5.0f) * GlobalScale;
        // GL_LINES tiene ancho de un pixel en muchos drivers de GLES.
        gfx::Color4f(.05f, .05f, .05f, 1);
        HandleLine(kx, ky, x, y, 4.0f * GlobalScale);
        HandleDot(x, y, r + 2.0f * GlobalScale);
        if (p.selected)
            gfx::Color4f(.3f, 1, .35f, 1);
        else
            gfx::Color4f(1, .88f, .55f, 1);
        HandleLine(kx, ky, x, y, 2.0f * GlobalScale);
        HandleDot(x, y, r);
    }
    // La curva ya muestra el resultado posible con los canales del timeline.
    // Al soltar desaparece la marca del puntero y queda la manija efectiva.
    if (st->direct && !st->handles.empty()) {
        const float px = (float)(st->lastX-view->x), py = (float)(st->lastY-view->y);
        float nearest = 1e30f, hx = px, hy = py;
        for (size_t i = 0; i < geo.points.size(); ++i) {
            const SpatialPoint& point = geo.points[i];
            float sx, sy;
            if (!point.side || !point.selected || !ProjectControl(view,geo,point,sx,sy)) continue;
            const float distance = (sx-px)*(sx-px) + (sy-py)*(sy-py);
            if (distance < nearest) { nearest = distance; hx = sx; hy = sy; }
        }
        if (nearest < 1e30f && nearest > 9.0f*GlobalScale*GlobalScale) {
            gfx::Color4f(1,.88f,.55f,1);
            HandleLine(hx,hy,px,py,(float)GlobalScale);
            CursorSquare(px, py, 3.0f * GlobalScale);
        }
    }
    // Las claves cubren incluso las manijas de otras curvas y la guía de arrastre.
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (p.side) continue;
        float x, y;
        if (!ProjectControl(view, geo, p, x, y))
            continue;
        gfx::Color4f(.05f, .05f, .05f, 1);
        KeyDiamond(x, y, 6.0f * GlobalScale);
        if (p.selected)
            gfx::Color4f(.3f, 1, .35f, 1);
        else
            gfx::Color4f(.95f, .95f, .95f, 1);
        KeyDiamond(x, y, 5.0f * GlobalScale);
    }
    gfx::LineWidth(1);
    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
}

static bool SpatialSelectionCenter(ViewportBase *view, State &st, Vector3 &point, bool handlePivot) {
    Geometry geo;
    Build(view, st, geo, false);
    bool hasSelectedHandle = false;
    for (size_t i = 0; i < geo.points.size(); ++i)
        if (geo.points[i].side && geo.points[i].selected) hasSelectedHandle = true;
    if (!hasSelectedHandle) st.handles.clear();
    point = Vector3();
    int n = 0;
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (p.selected && (hasSelectedHandle ? p.side != 0 : p.side == 0)) {
            // R/S de una manija pivota en su clave; el cursor usa su posicion real.
            point += handlePivot && p.side ? World(geo.paths[p.path], (float)p.frame) : p.world;
            ++n;
        }
    }
    if (!n) return false;
    point = point * (1.0f / n);
    return true;
}
bool SpatialAnimationPivot(ViewportBase *view, Vector3 &point) {
    State *st = Find(view);
    if (!st || st->navigate)
        return false;
    if (st->moving) {
        point = st->pivot + st->delta;
        return true;
    }
    if (st->objectTarget) { point = st->object->GetGlobalPosition(); return true; }
    return SpatialSelectionCenter(view,*st,point,true);
}
// Una clave espacial representa XYZ aun cuando cada componente tenga claves en otros cuadros.
// Completamos los ejes dispersos durante el gesto. Al soltar solo persisten los que se movieron.
static void PreparePositionAxes(const Path& path, State& st) {
    std::vector<AnimProperty>& curves = ActiveCurves(path.object);
    for (int axis = 0; axis < 3; ++axis) {
        AnimProperty* ap = NULL;
        for (size_t i = 0; i < curves.size(); ++i)
            if (curves[i].Property == AnimPosition && curves[i].component == axis) { ap = &curves[i]; break; }
        if (ap && ap->keyframes.size() == path.frames.size()) continue;
        SparsePositionAxis backup;
        backup.axis = axis;
        backup.initial = path.fallback[axis];
        backup.existed = ap != NULL;
        backup.changed = false;
        if (ap) backup.keys = ap->keyframes;
        else ap = &ListProperty(curves,AnimPosition,axis);
        st.sparseAxes.push_back(backup);
        if (ap->keyframes.empty()) {
            keyFrame key;
            key.value = backup.initial;
            key.Interpolation = KfBezier;
            key.handleType = HPlane;
            for (size_t i = 0; i < path.frames.size(); ++i) {
                key.frame = path.frames[i];
                ap->keyframes.push_back(key);
            }
            continue;
        }
        for (size_t i = 0; i < path.frames.size(); ++i) {
            const int frame = path.frames[i];
            if (KeyIndex(*ap,frame) >= 0) continue;
            if (!AnimationCurveInsert(*ap,frame))
                SetKeyCurve(*ap,frame,ap->EvalRange((float)frame,backup.initial),HPlane);
        }
    }
}

static void CollectKeyEdits(ViewportBase* view, State* st, int mode) {
    Geometry geo;
    Build(view, *st, geo, false);
    const bool handles = !st->handles.empty();
    SpatialUseSelection();
    bool position = false;
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint& point = geo.points[i];
        if (point.selected && !point.side && geo.paths[point.path].prop == AnimPosition) position = true;
    }
    if (!handles && position && view->ViewportKind() == 1) {
        for (size_t p = 0; p < geo.paths.size(); ++p)
            if (geo.paths[p].prop == AnimPosition) PreparePositionAxes(geo.paths[p],*st);
    }
    if (!st->sparseAxes.empty()) {
        geo = Geometry();
        Build(view,*st,geo,false);
    }
    for (size_t p = 0; p < geo.paths.size(); ++p) {
        const Path &path = geo.paths[p];
        std::vector<Vector3> selected;
        for (size_t k = 0; k < geo.points.size(); ++k) {
            const SpatialPoint &pt = geo.points[k];
            if (pt.path == p && pt.selected && (handles ? pt.side != 0 : pt.side == 0))
                selected.push_back(pt.world);
        }
        if (selected.empty())
            continue;
        for (size_t c = 0; c < path.channels.size(); ++c) {
            const SpatialCurveRef &ref = path.channels[c];
            const AnimProperty *ap = SpatialResolveCurve(ref);
            if (!ap)
                continue;
            for (size_t k = 0; k < ap->keyframes.size(); ++k) {
                const int frame = ap->keyframes.Frame(k);
                int sides[3] = {0,-1,1};
                const int first = handles ? 1 : 0;
                const int count = handles || mode != 1 ? 3 : 1;
                for (int si=first;si<count;++si) {
                    const int side = sides[si];
                    bool chosen = !handles && (path.prop == AnimPosition && !path.twoD
                        ? PathKeySelected(path,frame) : SpatialKeySelected(ref,frame));
                    if (handles) {
                        for (size_t h = 0; h < st->handles.size(); ++h)
                            if (st->handles[h].frame == frame && st->handles[h].side == side &&
                                Same(st->handles[h].ref, ref)) {
                                chosen = true;
                                break;
                            }
                    }
                    if (!chosen && handles)
                        continue;
                    if (side && (!HasHandle(*ap, (int)k, side) || (!handles && !chosen && !g_prop.on)))
                        continue;
                    EditKey e;
                    e.ref = ref;
                    e.frame = frame;
                    e.side = side;
                    e.original = ap->keyframes.Key(k);
                    e.effective = e.original;
                    e.basis = Space(path, (float)frame);
                    bool exists = false;
                    e.world = side ? HandleWorld(path, frame, side, exists) : World(path, (float)frame);
                    if (side) {
                        ap->EffectiveHandle(k, false, e.effective.inDF, e.effective.inDV);
                        ap->EffectiveHandle(k, true, e.effective.outDF, e.effective.outDV);
                    }
                    e.distance = 0;
                    e.selected = chosen;
                    if (!chosen) {
                        e.distance = 1e30f;
                        for (size_t j = 0; j < selected.size(); ++j)
                            e.distance = (std::min)(e.distance, (selected[j] -
                                (handles ? e.world : World(path,(float)frame))).Length());
                    }
                    st->edits.push_back(e);
                }
            }
        }
    }
}

static int TransformProperty(int mode) {
    return mode == 1 ? AnimPosition : mode == 2 ? AnimRotation : AnimScale;
}

static size_t FindChannel(const std::vector<AnimProperty>& curves, int property, int axis) {
    for (size_t i = 0; i < curves.size(); ++i)
        if (curves[i].Property == property && curves[i].component == axis) return i;
    return curves.size();
}

static void BeginObjectChannels(State& st, int mode) {
    PlayAnimation = false;
    st.objectFrame = CurrentFrame;
    Object& obj = *st.object;
    st.initialRotation = obj.Rot();
    st.initialValue = mode == 1 ? obj.pos : mode == 2 ? obj.rotEuler : obj.scale;
    const std::vector<AnimProperty>& curves = ActiveCurves(&obj);
    for (int axis = 0; axis < 3; ++axis) {
        State::Channel& before = st.channels[axis];
        const size_t c = FindChannel(curves, TransformProperty(mode), axis);
        before.existed = c < curves.size();
        before.hadKeys = before.existed && !curves[c].keyframes.empty();
        const int k = before.hadKeys ? KeyIndex(curves[c], st.objectFrame) : -1;
        before.hadFrame = k >= 0;
        before.value = before.hadFrame ? curves[c].keyframes.Key(k).value : st.initialValue[axis];
        before.edited = false;
    }
}

void SpatialAnimationStart(ViewportBase *view, int mode, int mx, int my, int axis) {
    State *st = Find(view);
    if (!st || st->moving || (mode != 2 && axis >= 0 && axis < 3 && view->animationAxisLocked[axis]))
        return;
    st->tapTime = -1000;
    if (mode == 2 && axis < 0 && view->ViewportKind() == 1) {
        int normal = -1, count = 0;
        for (int i=0;i<3;++i) if (view->animationAxisLocked[i]) { normal=i; ++count; }
        if (count == 1) axis=normal; // rotar dentro del plano cuyos puntos conservan la coordenada bloqueada
    }
    if (st->objectTarget) ApplyObjectAnimationPose();
    Vector3 pivot;
    if (!SpatialAnimationPivot(view, pivot))
        return;
    if (TransformRedoOpen(view) && !TransformRedoReapplying()) TransformRedoClose();
    st->edits.clear();
    UndoKeyframesStart();
    if (st->objectTarget) {
        BeginObjectChannels(*st, mode);
    } else {
        CollectKeyEdits(view, st, mode);
        if (st->edits.empty()) { UndoKeyframesConfirm(); return; }
    }
    st->moving = true;
    st->direct = false;
    st->touchAnchored = st->touchRelative = false;
    st->operation = mode;
    st->axis = axis;
    st->wrapOffsetX = st->wrapOffsetY = 0;
    st->mx = st->lastX = mx;
    st->my = st->lastY = my;
    st->pivot = pivot;
    st->delta = Vector3();
    st->angle = 0;
    st->factor = 1;
    st->rotateAxis = view->ViewportKind() == 1 ? ((Viewport3D *)view)->RotView() * Vector3(0, 0, -1) : Vector3(0, 0, 1);
    view->toolScroll = 0;
    view->toolFocus = -1;
    NumInputReset();
    selectionView = view;
    viewPortActive = view;
    ViewPortClickDown = true;
    g_redraw = true;
}
static Vector3 AxisWorld(ViewportBase *view, int axis) {
    if (view->ViewportKind() == 6)
        return axis == 0 ? Vector3(1, 0, 0) : axis == 1 ? Vector3(0, 1, 0) : Vector3(0, 0, 1);
    return axis == 0 ? Vector3(1, 0, 0) : axis == 1 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
}
static Vector3 UnlockedDelta(ViewportBase *view, Vector3 delta) {
    for (int axis=0;axis<3;++axis) if(view->animationAxisLocked[axis]) {
        const Vector3 direction=AxisWorld(view,axis);
        delta-=direction*delta.Dot(direction);
    }
    return delta;
}
bool SpatialAnimationAxisGuide(ViewportBase *view, Vector3 &center, Vector3 &direction, int &axis) {
    const State *st = Find(view);
    if (!st || !st->moving || st->axis < 0) return false;
    center = st->pivot;
    axis = st->axis;
    direction = AxisWorld(view, axis);
    return true;
}
// El blanco del gesto es la pose del cabezal. Cada canal conserva su clave y sus manijas.
static void PreviewObject(State& st, Vector3 value) {
    Object& obj = *st.object;
    const int property = TransformProperty(st.operation);
    std::vector<AnimProperty>& curves = ActiveCurves(&obj);
    for (int axis = 0; axis < 3; ++axis) {
        State::Channel& before = st.channels[axis];
        const bool changed = fabsf(value[axis] - st.initialValue[axis]) > 1e-6f;
        if (changed) {
            SetKeyCurve(ListProperty(curves, property, axis), st.objectFrame, value[axis], HPlane);
        } else if (before.edited) {
            const size_t c = FindChannel(curves, property, axis);
            if (c < curves.size()) {
                if (before.hadFrame) SetKeyCurve(curves[c], st.objectFrame, before.value);
                else {
                    const int k = KeyIndex(curves[c], st.objectFrame);
                    if (k >= 0) curves[c].keyframes.erase(curves[c].keyframes.begin() + k);
                    if (!before.existed && curves[c].keyframes.empty()) curves.erase(curves.begin() + c);
                }
            }
        }
        before.edited = changed;
        if (!changed) value[axis] = st.initialValue[axis];
    }
    if (property == AnimPosition) obj.pos = value;
    else if (property == AnimRotation) obj.SetRotEuler(value);
    else obj.scale = value;
}

void SpatialAnimationApply(ViewportBase *view, const Vector3 &delta, const Vector3 &axis, float angle, float scale) {
    State *st = Find(view);
    if (!st || !st->moving)
        return;
    st->delta = UnlockedDelta(view,delta);
    st->rotateAxis = axis;
    st->angle = angle;
    st->factor = scale;
    if (st->objectTarget) {
        Vector3 value = st->initialValue;
        if (st->operation == 1) {
            if (st->object->Parent) {
                const Matrix4 inverse = WorldInFrame(st->object->Parent, (float)st->objectFrame).Inverse();
                value += inverse * (st->pivot + st->delta) - inverse * st->pivot;
            } else value += st->delta;
        } else if (st->operation == 2 && angle != 0) {
            Object& obj = *st->object;
            const Quaternion rotated = W3dRotateWorldOver(obj, Quaternion::FromAxisAngle(axis, angle), st->initialRotation);
            value = W3dNearEuler(rotated.ToEulerXYZ(), obj.rotEuler);
            if (st->axis >= 0) {
                const Vector3 reference = st->initialValue + axis * angle;
                value = W3dNearEuler(rotated.ToEulerXYZ(), reference);
            }
        } else if (st->operation == 3) {
            for (int a = 0; a < 3; ++a)
                if ((st->axis < 0 || st->axis == a) && !view->animationAxisLocked[a])
                    value[a == 1 ? 2 : a == 2 ? 1 : 0] *= scale;
        }
        PreviewObject(*st, value);
        Changed();
        return;
    }
    for (size_t i = 0; i < st->sparseAxes.size(); ++i) st->sparseAxes[i].changed = false;
    // restaurar la foto antes de aplicar la nueva transformacion; permite cancelar
    // y seleccionar los dos handles de la misma clave sin pisarlos entre si.
    for (size_t i = 0; i < st->edits.size(); ++i) {
        const EditKey &e = st->edits[i];
        AnimProperty *ap = SpatialResolveCurve(e.ref, true);
        if (!ap)
            continue;
        int k = KeyIndex(*ap, e.frame);
        if (k >= 0)
            ap->keyframes[k] = e.original;
    }
    for (size_t i = 0; i < st->edits.size(); ++i) {
        const EditKey &e = st->edits[i];
        AnimProperty *ap = SpatialResolveCurve(e.ref, true);
        if (!ap)
            continue;
        int k = KeyIndex(*ap, e.frame);
        if (k < 0)
            continue;
        const float w = e.selected ? 1 : ProportionalWeight(e.distance, (int)i);
        if (w <= 0)
            continue;
        Vector3 dst = e.world;
        Vector3 rel = e.world - st->pivot;
        if (st->operation == 1)
            dst += delta * w;
        else if (st->operation == 2)
            dst = st->pivot + Quaternion::FromAxisAngle(axis, angle * w) * rel;
        else if (st->axis < 0)
            dst = st->pivot + rel * (1 + (scale - 1) * w);
        else {
            Vector3 a = AxisWorld(view, st->axis);
            dst += a * (rel.Dot(a) * (scale - 1) * w);
        }
        dst=e.world+UnlockedDelta(view,dst-e.world);
        const Matrix4 inv = e.basis.Inverse();
        const float change = (inv * dst - inv * e.world)[e.ref.axis];
        if (e.ref.property == AnimPosition && change != 0)
            for (size_t j = 0; j < st->sparseAxes.size(); ++j)
                if (st->sparseAxes[j].axis == e.ref.axis) st->sparseAxes[j].changed = true;
        keyFrame &key = ap->keyframes[k];
        if (!e.side) {
            key.value = e.original.value + change;
            continue;
        }
        if (key.handleType != HFree && key.handleType != HAligned) {
            key.inDF = e.effective.inDF; key.inDV = e.effective.inDV;
            key.outDF = e.effective.outDF; key.outDV = e.effective.outDV;
            key.handleType = HFree;
        }
        const float offsetChange = change - (key.value - e.original.value);
        if (e.side > 0)
            key.outDV = e.effective.outDV + offsetChange;
        else
            key.inDV = e.effective.inDV + offsetChange;
        // Una manija suelta conserva la alineacion; si se transforman las dos
        // con la clave, cada una recibe su propia transformacion.
        if (key.handleType == HAligned && !st->handles.empty()) {
            float mf = e.side > 0 ? key.outDF : key.inDF, mv = e.side > 0 ? key.outDV : key.inDV;
            float of = e.side > 0 ? key.inDF : key.outDF, ov = e.side > 0 ? key.inDV : key.outDV;
            const float length = sqrtf(mf * mf + mv * mv);
            float other = sqrtf(of * of + ov * ov);
            if (length > 1e-6f) {
                if (other < 1e-6f)
                    other = length;
                of = -mf * other / length;
                ov = -mv * other / length;
                if (e.side > 0) {
                    key.inDF = of;
                    key.inDV = ov;
                } else {
                    key.outDF = of;
                    key.outDV = ov;
                }
            }
        }
    }
    Changed();
}
static void NearTarget(ViewportBase *view, const Vector3 &p, float x, float y, float &best, Vector3 &target) {
    float a, b;
    if (!Project(view, p, a, b))
        return;
    float d = (a - x) * (a - x) + (b - y) * (b - y);
    if (d < best) {
        best = d;
        target = p;
    }
}
static void ObjectTargets(ViewportBase *view, Object *obj, float x, float y, float &best, Vector3 &target) {
    if (!obj || !obj->visible)
        return;
    if (!obj->noTransform)
        NearTarget(view, obj->GetGlobalPosition(), x, y, best, target);
    for (size_t i = 0; i < obj->Childrens.size(); ++i)
        ObjectTargets(view, obj->Childrens[i], x, y, best, target);
}
static Vector3 SnapDelta(ViewportBase *view, State &st, Vector3 delta, int mx, int my) {
    if (!g_snap.afMove || !(g_snap.enabled != LCtrlPressed))
        return delta;
    const float x = (float)(mx - view->x), y = (float)(my - view->y), rad = HitRadius();
    float best = rad * rad;
    Vector3 target = st.pivot + delta;
    Geometry geo;
    if (!st.objectTarget) Build(view, st, geo, false);
    for (size_t i = 0; i < geo.points.size(); ++i) {
        const SpatialPoint &p = geo.points[i];
        if (p.side || p.selected)
            continue;
        NearTarget(view, p.world, x, y, best, target);
    }
    if (view->ViewportKind() == 1) {
        if (!st.objectTarget) ObjectTargets(view, SceneCollection, x, y, best, target);
        Vector3 world;
        float sx, sy;
        if (SnapFindTarget(mx, my, (Viewport3D *)view, world, sx, sy))
            NearTarget(view, world, x, y, best, target);
    } else {
        Editor2D *ed = (Editor2D *)view;
        if (ed->lastEsc > 0)
            for (size_t i = 0; i < ed->positions.size(); ++i) {
                const UI2DPos &p = ed->positions[i];
                NearTarget(view, Vector3((p.sx - ed->lastFx) / ed->lastEsc, (p.sy - ed->lastFy) / ed->lastEsc, 0), x, y,
                           best, target);
            }
    }
    if (best >= rad * rad)
        return delta;
    delta = target - st.pivot;
    if (st.axis >= 0) {
        Vector3 a = AxisWorld(view, st.axis);
        delta = a * delta.Dot(a);
    }
    return delta;
}
static bool PointerMotion(ViewportBase *view, int mx, int my, bool relative) {
    State *st = Find(view);
    if (!st || !st->moving || st->navigate)
        return false;
    if (NumInputActive())
        return true;
    st->lastX = mx;
    st->lastY = my;
    float cx, cy;
    if (!Project(view, st->pivot, cx, cy))
        return true;
    cx += view->x;
    cy += view->y;
    Vector3 right(1, 0, 0), up(0, 1, 0), axis = Vector3(0, 0, 1);
    float units = 1;
    if (view->ViewportKind() == 1) {
        Viewport3D *vp = (Viewport3D *)view;
        Quaternion q = vp->RotView();
        right = q * Vector3(1, 0, 0);
        up = q * Vector3(0, -1, 0);
        axis = q * Vector3(0, 0, -1);
        float x, y;
        if (Project(view, st->pivot + right, x, y)) {
            const float l = fabsf(x + view->x - cx);
            if (l > 1e-5f)
                units = 1 / l;
        }
    } else {
        Editor2D *ed = (Editor2D *)view;
        if (ed->lastEsc > 0)
            units = 1 / ed->lastEsc;
    }
    const int originX = relative ? st->touchX : st->mx;
    const int originY = relative ? st->touchY : st->my;
    Vector3 delta = (right * (float)(mx - originX) + up * (float)(my - originY)) * units;
    const float dx = (float)originX - cx, dy = (float)originY - cy, ex = (float)mx - cx, ey = (float)my - cy;
    float angle = (atan2f(ey, ex) - atan2f(dy, dx)) * 57.2957795f;
    float base = sqrtf(dx * dx + dy * dy);
    float factor = base > 5 ? sqrtf(ex * ex + ey * ey) / base : 1.0f + (mx - originX) * 0.01f;
    if (st->axis >= 0) {
        axis = AxisWorld(view, st->axis);
        float ax, ay;
        if (Project(view, st->pivot + axis, ax, ay)) {
            ax += view->x - cx;
            ay += view->y - cy;
            float n = ax * ax + ay * ay;
            if (n > 1e-6f)
                delta = axis * ((ax * (mx - originX) + ay * (my - originY)) / n);
        }
    }
    if (st->operation == 1 && view->ViewportKind() == 1) {
        const Vector3 anchor = relative ? st->pivot+st->touchDelta : st->pivot;
        GizmoSpatialTranslation((Viewport3D*)view,st->axis,anchor,originX,originY,mx,my,delta);
    }
    if (relative) {
        delta += st->touchDelta;
        angle += st->touchAngle;
        factor *= st->touchFactor;
    }
    if (st->operation == 1)
        delta = SnapDelta(view, *st, delta, mx, my);
    SpatialAnimationApply(view, delta, axis, angle, factor);
    return true;
}
bool SpatialAnimationMotion(ViewportBase *view, int mx, int my) {
    return PointerMotion(view,mx,my,false);
}
bool SpatialAnimationMouseHandleMotion(ViewportBase *view, int mx, int my) {
    State *st = Find(view);
    if (!st || view->ViewportKind() != 1 || !st->direct || st->handles.empty())
        return false;
    // Keep the projected drag in continuous screen coordinates across cursor warps.
    PointerMotion(view, mx + st->wrapOffsetX, my + st->wrapOffsetY, false);
    CheckWarpMouseInViewport(mx, my, view);
    st->wrapOffsetX += mx - lastMouseX;
    st->wrapOffsetY += my - lastMouseY;
    return true;
}
void SpatialAnimationTouchAnchor(ViewportBase *view, int mx, int my) {
    State *st = Find(view);
    if (!st || !st->moving || st->direct) return;
    // Cada apoyo parte del valor aplicado hasta ahora, incluso si cambio la
    // proyeccion al girar el telefono o ajustar la vista.
    st->touchX = mx; st->touchY = my;
    st->touchDelta = st->delta;
    st->touchAngle = st->angle;
    st->touchFactor = st->factor;
    st->touchAnchored = st->touchRelative = true;
}
bool SpatialAnimationTouchMotion(ViewportBase *view, int mx, int my, bool pressed) {
    State *st = Find(view);
    if (!st || !st->moving || st->direct || st->navigate) return false;
    if (pressed && st->touchAnchored && (mx != st->touchX || my != st->touchY ||
        (st->delta-st->touchDelta).LengthSq()>1e-12f || st->angle != st->touchAngle || st->factor != st->touchFactor))
        PointerMotion(view,mx,my,true);
    return true;
}
void SpatialAnimationTouchEnd(ViewportBase *view) {
    State *st = Find(view);
    if (st) st->touchAnchored = false;
}
bool SpatialAnimationReleaseDrag(ViewportBase *view, bool cancel) {
    State *s = Find(view);
    return s && s->direct && SpatialAnimationRelease(view, cancel);
}
bool SpatialAnimationReapply(ViewportBase *view) {
    State *s = Find(view);
    if (!s || !s->moving)
        return false;
    SpatialAnimationApply(view, s->delta, s->rotateAxis, s->angle, s->factor);
    return true;
}
bool SpatialAnimationRelease(ViewportBase *view, bool cancel) {
    State *st = Find(view);
    if (!st || !st->moving)
        return false;
    if (st->objectTarget && W3dObjectLive(st->object) && st->object->serial == st->objectSerial) {
        if (cancel) PreviewObject(*st, st->initialValue);
        else for (int a = 0; a < 3; ++a)
            if (st->channels[a].edited && !st->channels[a].hadKeys)
                UndoKeyframesTransformFallback(st->object, TransformProperty(st->operation), a, st->initialValue[a]);
    }
    if (cancel)
        for (size_t i = 0; i < st->edits.size(); ++i) {
            const EditKey &e = st->edits[i];
            AnimProperty *ap = SpatialResolveCurve(e.ref, true);
            if (ap) {
                int k = KeyIndex(*ap, e.frame);
                if (k >= 0)
                    ap->keyframes[k] = e.original;
            }
        }
    std::vector<SpatialKeyRef> addedSelection;
    if (!st->sparseAxes.empty() && W3dObjectLive(st->object) && st->object->serial == st->objectSerial) {
        std::vector<AnimProperty>& curves = ActiveCurves(st->object);
        for (size_t j = 0; j < st->sparseAxes.size(); ++j) {
            const SparsePositionAxis& backup = st->sparseAxes[j];
            if (!cancel && backup.changed) {
                for (size_t i = 0; i < st->edits.size(); ++i) {
                    const EditKey& e = st->edits[i];
                    if (e.selected && !e.side && e.ref.property == AnimPosition && e.ref.axis == backup.axis) {
                        SpatialKeyRef key; key.curve = e.ref; key.frame = e.frame;
                        addedSelection.push_back(key);
                    }
                }
                if (backup.keys.empty()) UndoKeyframesTransformFallback(st->object,AnimPosition,backup.axis,backup.initial);
                continue;
            }
            for (size_t c = 0; c < curves.size(); ++c) {
                if (curves[c].Property != AnimPosition || curves[c].component != backup.axis) continue;
                if (backup.keys.empty()) st->object->pos[backup.axis] = backup.initial;
                if (backup.existed) curves[c].keyframes = backup.keys;
                else curves.erase(curves.begin()+c);
                break;
            }
        }
    }
    st->sparseAxes.clear();
    if (!addedSelection.empty()) SpatialSelectKeys(addedSelection,true,false);
    if (!cancel && !TransformRedoReapplying())
        TransformRedoCaptureSpatial(view,st->operation,st->axis,st->delta,st->rotateAxis,st->angle,st->factor);
    st->moving = st->direct = st->touchAnchored = false;
    st->edits.clear();
    NumInputReset();
    UndoKeyframesConfirm();
    ViewPortClickDown = false;
    Changed();
    if (!cancel && !TransformRedoReapplying()) TransformRedoAfterConfirm();
    return true;
}
bool SpatialAnimationHideGizmo(const ViewportBase *view) {
    const State *st = Find(view);
    return st && st->moving && st->direct && !st->handles.empty();
}
static bool TapSpatialGizmo(ViewportBase *view,int mx,int my) {
    if (LShiftPressed || LCtrlPressed || LAltPressed) return false;
    if (view->ViewportKind()==1) return GizmoTouch(view,mx,my);
    if (Gizmo2DDown(view,mx,my)) { Gizmo2DRelease(view); return true; }
    return false;
}
static bool SelectObjectUnderPointer(ViewportBase* view, State& st, int mx, int my) {
    if (view->ViewportKind() != 1 || g_animMix || !W3dAnimObjectAllowed(st.object) ||
        (ActiveAnimKind != 0 && !(ActiveAnimKind == 3 && AnimActiveObject(st.object))) ||
        !PickActiveObject3D(static_cast<Viewport3D*>(view), mx, my)) return false;
    SpatialClearSelection();
    st.handles.clear();
    st.objectTarget = true;
    st.curveMode = false;
    st.tapTime = -1000;
    selectionView = view;
    return true;
}

bool SpatialAnimationObjectDrag(ViewportBase* view, int mx, int my) {
    State* st = Find(view);
    if (!st || st->navigate || !SelectObjectUnderPointer(view, *st, mx, my)) return false;
    SpatialAnimationStart(view, 1, mx, my);
    st->direct = st->moving;
    return st->moving;
}

bool SpatialAnimationObjectTarget(const ViewportBase* view) {
    const State* st = Find(view);
    return st && st->objectTarget;
}

bool SpatialAnimationTap(ViewportBase *view, int mx, int my) {
    State *st = Find(view);
    if (!st)
        return false;
    if (st->moving) {
        if (st->navigate)
            return true;
        return SpatialAnimationRelease(view, false);
    }
    Geometry geo;
    Build(view, *st, geo);
    selectionView = view;
    const double now = (double)w3dGetTicks();
    const bool plainTap = !LShiftPressed && !LCtrlPressed && !LAltPressed;
    const bool repeat = plainTap && st->curveMode && st->tapTime >= 0 &&
        now >= st->tapTime && now - st->tapTime < 400 &&
        abs(st->tapX - mx) + abs(st->tapY - my) < HitRadius() * 2;
    st->tapTime = -1000;
    float frame = 0;
    int seg = -1;
    if (repeat) {
        // Al seleccionar un tramo aparece el gizmo en su centro, debajo del segundo toque.
        seg = PickSegment(view, geo, mx, my, frame);
        if (seg >= 0) {
            const Segment &segment = geo.segments[seg];
            const Path &path = geo.paths[segment.path];
            const int f = (int)floorf(frame + 0.5f);
            if (segment.selected && path.prop == st->tapProperty &&
                path.frames[segment.keyInterval] == st->tapStartFrame &&
                path.frames[segment.keyInterval + 1] == st->tapEndFrame &&
                st->tapStartFrame < f && f < st->tapEndFrame) {
                std::vector<SpatialKeyRef> keys;
                UndoKeyframesStart();
                Insert(path, f, keys);
                UndoKeyframesConfirm();
                if (!keys.empty()) {
                    st->handles.clear();
                    st->curveMode = false;
                    SpatialSelectKeys(keys, false, false);
                    Changed();
                    return true;
                }
            }
        }
    }
    if (LCtrlPressed) {
        const int key = PickPoint(view,*st,geo,mx,my,true);
        if (key >= 0) {
            const SpatialPoint& point = geo.points[key];
            SelectPointRange(*st,geo.paths[point.path],point.frame);
            return true;
        }
    }
    if (st->objectTarget && TapSpatialGizmo(view,mx,my)) return true;
    const int k = PickPoint(view, *st, geo, mx, my);
    if (k >= 0) {
        const SpatialPoint &p = geo.points[k];
        if (!p.side && p.selected && !st->curveMode && st->handles.empty() &&
            TapSpatialGizmo(view,mx,my)) return true;
        SelectPoint(*st, geo.paths[p.path], p, LShiftPressed, LShiftPressed);
        return true;
    }
    if (TapSpatialGizmo(view,mx,my)) return true;
    if (SelectObjectUnderPointer(view, *st, mx, my)) return true;
    if (!LShiftPressed) st->objectTarget = false;
    if (!repeat) seg = PickSegment(view, geo, mx, my, frame);
    if (seg >= 0) {
        const Segment &segment = geo.segments[seg];
        const Path &path = geo.paths[segment.path];
        std::vector<SpatialKeyRef> keys;
        AppendKeys(path, path.frames[segment.keyInterval], keys);
        AppendKeys(path, path.frames[segment.keyInterval + 1], keys);
        st->handles.clear();
        st->objectTarget = false;
        st->curveMode = true;
        if (plainTap) {
            st->tapTime = now;
            st->tapX = mx;
            st->tapY = my;
            st->tapProperty = path.prop;
            st->tapStartFrame = path.frames[segment.keyInterval];
            st->tapEndFrame = path.frames[segment.keyInterval + 1];
        }
        SpatialSelectKeys(keys, LShiftPressed, LShiftPressed && segment.selected);
        return true;
    }
    return false;
}
bool SpatialAnimationDrag(ViewportBase *view, int mx, int my, bool begin) {
    if (!view || view->OnToolbar(mx,my) || view->OnBrushBar(mx,my)) return false;
    State *st = Find(view);
    if (!st || st->navigate)
        return false;
    // La clave que se crea debajo del gizmo no debe robarle el próximo arrastre al objeto.
    if (st->objectTarget && GizmoOver(view, mx, my)) return false;
    Geometry geo;
    Build(view, *st, geo, false);
    int k = PickPoint(view, *st, geo, mx, my);
    if (k < 0)
        return false;
    if (!begin)
        return true;
    const SpatialPoint &pt = geo.points[k];
    if (!pt.side && pt.selected && !st->curveMode && st->handles.empty() &&
        (view->ViewportKind()==1 ? GizmoMode() : Gizmo2DMode()) != GizmoModeMove) {
        // El arrastre del centro del gizmo en rotacion/escala usa ese modo.
        if (view->ViewportKind()==1 ? g_gizmoOn : Gizmo2DOver(view,mx,my)) return false;
    }
    if (!pt.selected || (st->curveMode && !pt.side))
        SelectPoint(*st, geo.paths[pt.path], pt, LShiftPressed, false);
    else if (pt.side == 0)
        st->handles.clear();
    SpatialAnimationStart(view, 1, mx, my);
    st->direct = st->moving;
    return st->moving;
}
bool SpatialAnimationWheel(ViewportBase *view, float dy) {
    State *st = Find(view);
    if (!st || !st->moving || !g_prop.on)
        return false;
    ProportionalRadiusScale(dy > 0 ? 1.1f : 1.0f / 1.1f);
    SpatialAnimationApply(view, st->delta, st->rotateAxis, st->angle, st->factor);
    return true;
}
bool SpatialAnimationKey(ViewportBase *view, int key, bool repeat) {
    State *st = Find(view);
    if (!st)
        return false;
    if (st->moving) {
        if (key == W3dK_ESCAPE || key == W3dK_BACKSPACE)
            return SpatialAnimationRelease(view, true);
        if (key == W3dK_RETURN || key == W3dK_KP_ENTER) {
            float v;
            if (NumInputActive() && !NumInputValue(v))
                return true;
            return SpatialAnimationRelease(view, false);
        }
        if (key == W3dK_X || key == W3dK_Y || key == W3dK_Z) {
            SpatialAnimationAxis(view, key == W3dK_X ? 0 : key == W3dK_Y ? 1 : 2);
            return true;
        }
        if (key == W3dK_LEFT || key == W3dK_RIGHT || key == W3dK_UP || key == W3dK_DOWN) {
            SpatialAnimationMotion(view,
                                   st->lastX + (key == W3dK_RIGHT  ? 4
                                                : key == W3dK_LEFT ? -4
                                                                   : 0),
                                   st->lastY + (key == W3dK_DOWN ? 4
                                                : key == W3dK_UP ? -4
                                                                 : 0));
            return true;
        }
        return true;
    }
    if (!LCtrlPressed && !LShiftPressed && !LAltPressed) {
        if (key == W3dK_LEFT || key == W3dK_RIGHT) {
            W3dStepFrame(key == W3dK_RIGHT ? 1 : -1);
            ApplyObjectAnimationPose();
            return true;
        }
        if (key == W3dK_UP || key == W3dK_DOWN) {
            if (!repeat && SpatialAnimationMode(view)) {
                SpatialStepKeyframe(st->groups,key == W3dK_UP ? 1 : -1);
                ApplyObjectAnimationPose();
            }
            return true;
        }
    }
    if (!repeat && !LCtrlPressed && !LAltPressed && !LShiftPressed) {
        int mode = key == W3dK_G || key == W3dK_1   ? 1
                   : key == W3dK_R || key == W3dK_2 ? 2
                   : key == W3dK_S || key == W3dK_3 ? 3
                                                    : 0;
        if (mode) {
            SpatialAnimationStart(view, mode, lastMouseX, lastMouseY);
            return true;
        }
        if (key == W3dK_A) {
            SelectAll(view, *st);
            return true;
        }
        if (key == W3dK_O) {
            g_prop.on = !g_prop.on;
            g_redraw = true;
            return true;
        }
        if (key == W3dK_X || key == W3dK_DELETE) {
            DeleteKeys(view, *st);
            return true;
        }
    }
    if (key == W3dK_A) {
        if (LAltPressed) {
            st->objectTarget = false;
            st->handles.clear();
            SpatialClearSelection();
        }
        return true;
    }
    // Evitar las operaciones sobre objetos desde los atajos de edicion. Las teclas de vista y tiempo siguen
    // disponibles.
    if (key == W3dK_TAB || key == W3dK_I || key == W3dK_E || key == W3dK_D || key == W3dK_B || key == W3dK_C ||
        key == W3dK_H || key == W3dK_P || key == W3dK_J || key == W3dK_M)
        return true;
    return false;
}
void SpatialAnimationCreateBar(ViewportBase *view) {
    const int icons[] = {IconType::move, IconType::rotate, IconType::scale};
    const char *names[] = {"Location", "Rotation", "Scale"};
    for (int i = 0; i < 3; ++i) {
        Button *b = new Button("", icons[i]);
        b->role = Property + i;
        b->help = names[i];
        b->square = true;
        b->joinNext = i < 2;
        b->visible = false;
        view->BarButtons.push_back(b);
    }
    Button *locks=new Button("",IconType::lockOpen);
    locks->role=AxisLocks;locks->help="Lock axes";locks->dropdown=true;locks->visible=false;
    view->BarButtons.push_back(locks);
}

void SpatialAnimationBarSync(ViewportBase *view, bool show) {
    const State *st = SpatialAnimationMode(view) ? Find(view) : NULL;
    for (size_t i = 0; i < view->BarButtons.size(); ++i) {
        Button *b = view->BarButtons[i];
        if (b->role == AxisLocks) {
            b->visible=show&&st!=NULL;
            const bool locked=view->animationAxisLocked[0]||view->animationAxisLocked[1]||view->animationAxisLocked[2];
            b->icon=locked?IconType::lock:IconType::lockOpen;
            b->tint=locked?TbGreenBg():NULL;
            b->textColor=locked?ColorList[(int)ColorID::accent]:NULL;
            continue;
        }
        if (b->role < Property || b->role >= Property + 3)
            continue;
        b->visible = show && st != NULL;
        const bool on = b->visible && (st->groups & (1 << (b->role - Property))) != 0;
        b->tint = on ? TbGreenBg() : NULL;
        b->textColor = on ? ColorList[(int)ColorID::accent] : NULL;
    }
}
bool SpatialAnimationBarClick(ViewportBase *view, int mx, int my) {
    State *st = Find(view);
    if (!st || st->moving)
        return false;
    for (size_t i = 0; i < view->BarButtons.size(); ++i) {
        Button *b = view->BarButtons[i];
        if (b->role == AxisLocks && b->visible && b->Contains(mx,my)) {
            static PopupMenu menu;menu.Clear();menu.action=NULL;
            menu.AddCheck("X",0,&view->animationAxisLocked[0]);
            menu.AddCheck("Y",1,&view->animationAxisLocked[1]);
            if(view->ViewportKind()==1)menu.AddCheck("Z",2,&view->animationAxisLocked[2]);
            viewPortActive=view;
            if(OpenMenu&&OpenMenu!=&menu)OpenMenu->Close();
            menu.Open(b->sx,b->sy+b->height-GlobalScale,MenuScreenW,MenuScreenH);OpenMenu=&menu;
            return true;
        }
        if (b->role < Property || b->role >= Property + 3 || !b->visible || !b->Contains(mx, my))
            continue;
        if (OpenMenu) OpenMenu->Close();
        const int group = 1 << (b->role - Property);
        if (LShiftPressed) {
            st->groups ^= group;
            if (!st->groups) st->groups = group;
        } else {
            st->groups = group;
        }
        selectionView = view;
        viewPortActive = view;
        SpatialClearSelection();
        st->handles.clear();
        SpatialAnimationBarSync(view);
        g_redraw = true;
        return true;
    }
    return false;
}

void SpatialAnimationCreateToolbar(ViewportBase *view) {
    const int roles[] = {Undo, Redo, Shift, ToolView, SelectCurve, SelectKey, Move, Rotate, Scale, Cut,
                         DeleteKey, Snap, Proportional};
    const int icons[] = {IconType::undo,
                         IconType::redo,
                         -1,
                         IconType::monitor,
                         IconType::curve,
                         IconType::keyframe,
                         IconType::move,
                         IconType::rotate,
                         IconType::scale,
                         IconType::scissors,
                         IconType::trash,
                         IconType::snap,
                         IconType::curve};
    const char *names[] = {"Undo",      "Redo",
                           "Shift",     "Move the view",
                           "Curve",
                           "Keyframe",  "Move",
                           "Rotate",    "Scale",
                           "Subdivide", "Delete Keyframe",
                           "Snap",      "Proportional Editing"};
    for (size_t i = 0; i < sizeof roles / sizeof roles[0]; ++i) {
        Button *b =
            new Button(roles[i] == Shift ? names[i] : "", icons[i]);
        b->role = roles[i];
        b->help = names[i];
        b->square = roles[i] != Shift;
        b->centered = true;
        b->visible = false;
        b->separator = roles[i] == Move || roles[i] == DeleteKey || roles[i] == Snap;
        view->ToolButtons.push_back(b);
    }
    const int interpIcons[] = {IconType::interp_constant, IconType::interp_linear, IconType::interp_bezier,
                               IconType::interp_sine,     IconType::interp_quad,   IconType::interp_cubic,
                               IconType::interp_quart,    IconType::interp_quint,  IconType::interp_expo,
                               IconType::interp_circ,     IconType::interp_back,   IconType::interp_bounce,
                               IconType::interp_elastic};
    const int handleIcons[] = {IconType::handle_free, IconType::handle_aligned,     IconType::handle_vector,
                               IconType::handle_auto, IconType::handle_autoclamped, IconType::handle_flat};
    const char *handleNames[] = {"Free", "Aligned", "Vector", "Automatic", "Auto Clamped", "Flat"};
    const int easeIcons[] = {IconType::ease_auto, IconType::ease_in, IconType::ease_out, IconType::ease_inout};
    for (int i = 0; i < KfInterpN; ++i) {
        Button *b = new Button("", interpIcons[i]);
        b->role = Interp + i;
        b->help = W3dInterpolationName(i);
        b->square = b->centered = true;
        b->visible = false;
        b->separator = i == 0;
        view->ToolButtons.push_back(b);
    }
    for (int i = 0; i < 6; ++i) {
        Button *b = new Button("", handleIcons[i]);
        b->role = Handle + i;
        b->help = handleNames[i];
        b->square = b->centered = true;
        b->visible = false;
        b->separator = i == 0;
        view->ToolButtons.push_back(b);
    }
    for (int i = 0; i < 4; ++i) {
        Button *b = new Button("", easeIcons[i]);
        b->role = Ease + i;
        b->help = W3dNameEasing(i);
        b->square = b->centered = true;
        b->visible = false;
        b->separator = i == 0;
        view->ToolButtons.push_back(b);
    }
}
bool SpatialAnimationToolbarSync(ViewportBase *view) {
    State *st = SpatialAnimationMode(view) ? Find(view) : NULL;
    if (!st) {
        for (size_t i = 0; i < view->ToolButtons.size(); ++i)
            if (view->ToolButtons[i]->role >= ToolBase)
                view->ToolButtons[i]->visible = false;
        return false;
    }
    Vector3 pivot;
    const bool selected = SpatialAnimationPivot(view, pivot);
    const bool redo = ViewportOperationPanel::Current(view);
    const float *green = ColorList[(int)ColorID::accent];
    const float *white = ColorList[(int)ColorID::white];
    for (size_t i = 0; i < view->ToolButtons.size(); ++i) {
        Button *b = view->ToolButtons[i];
        const int r = b->role;
        if (r == TBR_Accept || r == TBR_Cancel) {
            b->visible = st->moving || redo;
            b->tint = r == TBR_Accept ? TbGreenBg() : TbRedBg();
            b->textColor = r == TBR_Accept ? green : TbRed();
            continue;
        }
        if (r >= TBR_AxisX && r <= TBR_AxisZ) {
            const int axis = r - TBR_AxisX;
            b->visible = st->moving && (view->ViewportKind() == 1 || axis != 2);
            b->tint = st->axis == axis ? TbAxisBg(axis) : NULL;
            b->textColor = (st->operation != 2 && view->animationAxisLocked[axis]) ? ColorList[(int)ColorID::grayUI] : st->axis == axis ? white : TbAxisColor(axis);
            continue;
        }
        bool on = false;
        b->visible = r >= ToolBase;
        if (!b->visible)
            continue;
        if (st->moving)
            b->visible = r == ToolView || r == Snap || r == Proportional;
        else if (r == Shift)
            b->visible = ToolbarUsesTouch();
        else if (r == Cut)
            b->visible = CanSubdivide(view,*st);
        else if (r == DeleteKey)
            b->visible = selected && !st->curveMode && !st->objectTarget;
        else if (r >= Interp)
            b->visible = selected && !st->objectTarget;
        else if (r == Move || r == Rotate || r == Scale)
            b->visible = selected;
        if (redo && (r == Undo || r == Redo)) b->visible = false;
        if (r == SelectCurve)
            on = st->curveMode;
        else if (r == SelectKey)
            on = !st->curveMode;
        else if (r == ToolView)
            on = st->navigate;
        else if (r == Shift)
            on = LShiftPressed;
        else if (r == Snap) {
            b->dropdown = !st->moving;
            on = g_snap.enabled;
        }
        else if (r == Proportional) {
            on = g_prop.on;
            b->icon = ProportionalIconType(g_prop.type);
        }
        b->tint = on ? TbGreenBg() : NULL;
        b->textColor = on ? green : NULL;
    }
    return true;
}
static void SpatialCursorSnap(ViewportBase *view, State &st, bool cursorToSelection) {
    if (st.moving) return;
    Vector3 center;
    if (!SpatialSelectionCenter(view,st,center,false)) return;
    Editor2D *ed = view->ViewportKind() == 6 ? static_cast<Editor2D*>(view) : NULL;
    if (cursorToSelection) {
        if (ed) {
            ed->cursor2DX = center.x;
            ed->cursor2DY = center.y;
            ed->cursorPlaced = true;
        } else cursor3D.pos = center;
        g_redraw = true;
        return;
    }
    const Vector3 cursor = ed ? Vector3(ed->cursor2DX,ed->cursor2DY,0) : cursor3D.pos;
    const Vector3 delta = cursor - center;
    const bool proportional = g_prop.on, navigate = st.navigate;
    // Como en edicion de malla, se traslada el grupo seleccionado rigidamente.
    // No se alteran los keyframes vecinos ni se crean canales inexistentes.
    g_prop.on = false;
    st.navigate = false;
    SpatialAnimationStart(view,1,lastMouseX,lastMouseY);
    if (st.moving) {
        SpatialAnimationApply(view,delta,st.rotateAxis,0,1);
        SpatialAnimationRelease(view,false);
    }
    st.navigate = navigate;
    g_prop.on = proportional;
}
static void SpatialContextAction(int role) { SpatialAnimationToolbarAction(viewPortActive, role); }
PopupMenu* SpatialAnimationSelectMenu(ViewportBase* view) {
    static PopupMenu menu;
    viewPortActive = view;
    menu.Clear();
    menu.title = T("Select");
    menu.action = SpatialContextAction;
    menu.Add(T("All"),AllKeys);
    menu.Add(T("None"),NoKeys);
    menu.Add(T("Select Intermediate Keyframes"),IntermediateKeys)->shortcut = "Ctrl Click";
    return &menu;
}
static PopupMenu *SpatialSnapSubmenu(ViewportBase *view) {
    static PopupMenu menu;
    static bool selectionAvailable;
    State *st = Find(view);
    Vector3 center;
    selectionAvailable = st && !st->moving && SpatialSelectionCenter(view,*st,center,false);
    menu.Clear();
    menu.title = T("Snap");
    menu.action = SpatialContextAction;
    menu.Add(T("Selection to Cursor"),SelectionToCursor,IconType::selection)->gray = &selectionAvailable;
    menu.Add(T("Cursor to Selection"),CursorToSelection,IconType::pivotCursor)->gray = &selectionAvailable;
    menu.AddCheck(T("Enable"),SnapEnable,&g_snap.enabled,IconType::snap)->lineUp = true;
    return &menu;
}
void SpatialAnimationSnapMenu(ViewportBase *view, int mx, int my, bool above) {
    if (!SpatialAnimationMode(view)) return;
    if (OpenMenu) OpenMenu->Close();
    PopupMenu *menu = SpatialSnapSubmenu(view);
    viewPortActive = view;
    menu->Resize();
    menu->Open(mx,above ? my-menu->height : my,MenuScreenW,MenuScreenH);
    OpenMenu = menu;
    g_redraw = true;
}
bool SpatialAnimationToolbarAction(ViewportBase *view, int role) {
    State *st = SpatialAnimationMode(view) ? Find(view) : NULL;
    if (!st)
        return false;
    if (ViewportOperationPanel::ToolbarAction(view, role)) return true;
    if (role == TBR_Accept) { view->XformConfirm(); return true; }
    if (role == TBR_Cancel) { view->XformCancel(); return true; }
    if (role >= TBR_AxisX && role <= TBR_AxisZ) {
        view->XformToggleAxis(role - TBR_AxisX + 1); return true;
    }
    if (role < ToolBase)
        return true;
    selectionView = view;
    SpatialUseSelection();
    if (role == IntermediateKeys) {
        SelectIntermediateKeys(view,*st);
    } else if (role == AllKeys) {
        SelectAll(view,*st);
    } else if (role == NoKeys) {
        st->objectTarget = false;
        st->handles.clear();
        SpatialClearSelection();
    } else if (role == Undo || role == Redo) {
        if (role == Undo)
            UndoUndo();
        else
            UndoRedo();
        RebindMaterialMeshPart();
        st->handles.clear();
    } else if (role == Shift)
        LShiftPressed = !LShiftPressed;
    else if (role == ToolView)
        st->navigate = !st->navigate;
    else if (role == Snap) {
        if (st->moving) g_snap.enabled = !g_snap.enabled;
        else {
            view->ToolbarUpdate();
            Button *b = BarRoleBtn(view->ToolButtons,Snap);
            SpatialAnimationSnapMenu(view,b ? b->sx : lastMouseX,
                                     view->y+view->height-view->ToolbarHeight(),true);
        }
    } else if (role == SelectionToCursor || role == CursorToSelection)
        SpatialCursorSnap(view,*st,role == CursorToSelection);
    else if (role == Proportional) {
        g_prop.on = !g_prop.on;
        SpatialAnimationReapply(view);
    } else if (role == SelectKey || role == SelectCurve) {
        st->objectTarget = false;
        st->curveMode = role == SelectCurve;
        st->handles.clear();
    } else if (role == Move || role == Rotate || role == Scale)
        SpatialAnimationStart(view, role - Move + 1, lastMouseX, lastMouseY);
    else if (role == Cut)
        CutPaths(view, *st);
    else if (role == DeleteKey)
        DeleteKeys(view,*st);
    else if (role >= Ease)
        DopeKeysSetInterp(100 + role - Ease);
    else if (role >= Handle)
        DopeKeysSetHandleType(role - Handle);
    else if (role >= Interp)
        DopeKeysSetInterp(role - Interp);
    g_redraw = true;
    return true;
}

static void SnapAnimatedObject(Viewport3D *view, Object *obj, bool keys, float x, float y, float &best,
                               Vector3 &target) {
    if (!obj || !obj->visible)
        return;
    if (!obj->noTransform && !UI2D_IsElement2D(obj)) {
        if (!keys) {
            if (!obj->select || (SpatialAnimationMoving(view) && (!SpatialAnimationObjectTarget(view) || obj != ActiveObj)))
                NearTarget(view, obj->GetGlobalPosition(), x, y, best, target);
        } else {
            std::vector<SpatialCurveRef> refs;
            SpatialObjectCurves(obj, refs);
            std::set<int> times;
            Path path;
            path.object = obj;
            path.prop = AnimPosition;
            path.twoD = false;
            path.fallback = obj->pos;
            path.scale = Vector3(1, 1, 1);
            for (size_t i = 0; i < refs.size(); ++i)
                if (refs[i].group == AnimPosition) {
                    const AnimProperty *ap = SpatialResolveCurve(refs[i]);
                    if (!ap)
                        continue;
                    path.channels.push_back(refs[i]);
                    path.curves.push_back(ap);
                    for (size_t k = 0; k < ap->keyframes.size(); ++k)
                        times.insert(ap->keyframes.Frame(k));
                }
            for (std::set<int>::const_iterator it = times.begin(); it != times.end(); ++it) {
                const State* st = Find(view);
                if (st && st->moving && st->objectTarget && st->object == obj && st->objectFrame == *it) continue;
                bool selected = false;
                if (SpatialAnimationMoving(view))
                    for (size_t c = 0; c < path.channels.size(); ++c)
                        if (SpatialKeySelected(path.channels[c], *it)) {
                            selected = true;
                            break;
                        }
                if (!selected)
                    NearTarget(view, World(path, (float)*it), x, y, best, target);
            }
        }
    }
    for (size_t i = 0; i < obj->Childrens.size(); ++i)
        SnapAnimatedObject(view, obj->Childrens[i], keys, x, y, best, target);
}
bool SpatialSnapTarget(Viewport3D *view, int mx, int my, bool keyframes, Vector3 &target, float &sx, float &sy) {
    if (!view)
        return false;
    const float r = HitRadius();
    float best = r * r;
    SnapAnimatedObject(view, SceneCollection, keyframes, (float)(mx - view->x), (float)(my - view->y), best, target);
    return best < r * r && view->ProjectPoint(target, sx, sy);
}
void SpatialAnimationContextMenu(ViewportBase *view, int mx, int my) {
    if (SpatialAnimationTimingContext(view,mx,my)) return;
    if (!SpatialAnimationMode(view))
        return;
    static PopupMenu menu;
    if (OpenMenu) OpenMenu->Close();
    menu.Clear();
    menu.title = T("Animation");
    menu.action = SpatialContextAction;
    menu.Add(T("Undo"), Undo, IconType::undo);
    menu.Add(T("Redo"), Redo, IconType::redo);
    menu.Add(T("Curve"), SelectCurve, IconType::curve)->lineUp = true;
    menu.Add(T("Keyframe"), SelectKey, IconType::keyframe);
    menu.Add(T("Select"),0,IconType::selection,SpatialAnimationSelectMenu(view));
    menu.Add(T("Move"), Move, IconType::move)->lineUp = true;
    menu.Add(T("Rotate"), Rotate, IconType::rotate);
    menu.Add(T("Scale"), Scale, IconType::scale);
    State *st=Find(view);
    if (st && CanSubdivide(view,*st))
        menu.Add(T("Subdivide"), Cut, IconType::scissors);
    Vector3 pivot;
    if (st && !st->curveMode && !st->objectTarget && SpatialAnimationPivot(view,pivot))
        menu.Add(T("Delete Keyframe"),DeleteKey,IconType::trash)->lineUp=true;
    menu.Add(T("Snap"), Snap, IconType::snap, SpatialSnapSubmenu(view))->lineUp=true;
    menu.Add(T("Proportional Editing"), Proportional, IconType::curve);
    viewPortActive = view;
    if (OpenMenu && OpenMenu != &menu)
        OpenMenu->Close();
    menu.Open(mx, my, MenuScreenW, MenuScreenH);
    OpenMenu = &menu;
}

void SpatialAnimationNumeric(ViewportBase *view, float v) {
    State *st = Find(view);
    if (!st || !st->moving)
        return;
    Vector3 axis = st->axis >= 0 ? AxisWorld(view, st->axis) : st->rotateAxis;
    if (st->operation == 1) {
        Vector3 d = st->axis >= 0 ? axis : st->delta.Normalized();
        if (d.LengthSq() < 1e-8f)
            d = AxisWorld(view, 0);
        SpatialAnimationApply(view, d * v, axis, 0, 1);
    } else if (st->operation == 2)
        SpatialAnimationApply(view, Vector3(), axis, v, 1);
    else
        SpatialAnimationApply(view, Vector3(), axis, 0, v);
}
void SpatialAnimationAxis(ViewportBase *view, int axis) {
    State *st = Find(view);
    if (!st || !st->moving)
        return;
    if (st->operation != 2 && axis>=0 && axis<3 && view->animationAxisLocked[axis]) return;
    st->axis = st->axis == axis ? -1 : axis;
    float v;
    if (NumInputActive() && NumInputValue(v))
        SpatialAnimationNumeric(view, v);
    else if (st->touchRelative) {
        Vector3 direction = st->axis >= 0 ? AxisWorld(view,st->axis) :
            (view->ViewportKind() == 1 ? static_cast<Viewport3D*>(view)->RotView()*Vector3(0,0,-1) : Vector3(0,0,1));
        Vector3 delta = st->delta;
        if (st->operation == 1 && st->axis >= 0) delta = direction * delta.Dot(direction);
        SpatialAnimationApply(view,delta,direction,st->angle,st->factor);
    } else
        SpatialAnimationMotion(view, st->lastX, st->lastY);
}
std::string SpatialAnimationText(ViewportBase *view) {
    State *st = Find(view);
    if (!st || !st->moving)
        return "";
    const char *label = T(st->operation == 1 ? "Move" : st->operation == 2 ? "Rotate" : "Scale");
    char value[64];
    snprintf(value, sizeof value, "%.3f",
             st->operation == 1   ? st->delta.Length()
             : st->operation == 2 ? st->angle
                                  : st->factor);
    std::string text = std::string(label) + "  " + (NumInputActive() ? NumInputBuffer() : std::string(value));
    if (st->axis >= 0) {
        text += "  ";
        text += (char)('X' + st->axis);
    }
    return text;
}
