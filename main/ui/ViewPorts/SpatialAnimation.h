#ifndef W3D_SPATIAL_ANIMATION_H
#define W3D_SPATIAL_ANIMATION_H
#include <string>
#include <vector>
#include "math/Vector3.h"
class Object;
class AnimProperty;
class ViewportBase;
class Viewport3D;
class Timeline;
class PopupMenu;

// Identidad de un canal existente, compartida con el timeline y sus propiedades.
struct SpatialCurveRef {
    std::string owner, name;
    int property, component;
    int group, axis;
    SpatialCurveRef() : property(0), component(0), group(0), axis(0) {}
};
struct SpatialKeyRef {
    SpatialCurveRef curve;
    int frame;
};
void SpatialObjectCurves(Object *object, std::vector<SpatialCurveRef> &out);
AnimProperty *SpatialResolveCurve(const SpatialCurveRef &ref, bool edit = false);
bool SpatialKeySelected(const SpatialCurveRef &ref, int frame);
void SpatialSelectKeys(const std::vector<SpatialKeyRef> &keys, bool extend, bool toggle, bool updateActive = true);
bool SpatialActiveFrame(const SpatialCurveRef& ref, int& frame);
void SpatialClearSelection();
void SpatialEndSelection();
void SpatialUseSelection();
void SpatialStepKeyframe(int groups, int direction);
bool AnimationCurveInsert(AnimProperty &curve, int frame);
bool AnimationCurveDoubleClick(Timeline *timeline, int mx, int my);
void AnimationCurveCut(Timeline *timeline);

enum { SpatialAnimationModeItem = 980 };
bool AnimationHasTangent(const AnimProperty& curve, int left);
float AnimationTangentSpeed(const AnimProperty& curve, int left, int side);
bool AnimationSetTangentSpeed(AnimProperty& curve, int left, int side, float speed);
bool SpatialAnimationCanEdit(const ViewportBase *view);
bool SpatialAnimationMode(const ViewportBase *view);
void SpatialAnimationSetMode(ViewportBase *view, bool on);
bool SpatialAnimationKeepLayout();
bool SpatialAnimationMoving(const ViewportBase *view);
void SpatialAnimationRender(ViewportBase *view);
bool SpatialAnimationFocus(ViewportBase *view);
int SpatialAnimationTimingMask(const ViewportBase *view);
bool SpatialAnimationTimingKeyMode(const ViewportBase *view);
const char *SpatialAnimationTimingLabel(const ViewportBase *view, int side);
int SpatialAnimationTimingSideAt(const ViewportBase* view, int mx);
bool SpatialAnimationTimingContext(ViewportBase* view, int mx, int my);
bool SpatialAnimationTimingVisible(const ViewportBase *view);
float SpatialAnimationTimingValue(const ViewportBase *view, int side, bool* modified = NULL);
bool SpatialAnimationTimingBegin(ViewportBase *view);
void SpatialAnimationTimingSet(ViewportBase *view, int side, float value);
void SpatialAnimationTimingEnd(ViewportBase *view, bool cancel = false);
void SpatialAnimationCreateBar(ViewportBase *view);
void SpatialAnimationBarSync(ViewportBase *view, bool show = true);
bool SpatialAnimationBarClick(ViewportBase *view, int mx, int my);
void SpatialAnimationCreateToolbar(ViewportBase *view);
bool SpatialAnimationToolbarSync(ViewportBase *view);
bool SpatialAnimationToolbarAction(ViewportBase *view, int role);
bool SpatialAnimationTap(ViewportBase *view, int mx, int my);
bool SpatialAnimationObjectDrag(ViewportBase* view, int mx, int my);
bool SpatialAnimationObjectTarget(const ViewportBase* view);
bool SpatialAnimationDrag(ViewportBase *view, int mx, int my, bool begin);
bool SpatialAnimationMouseHandleMotion(ViewportBase *view, int mx, int my);
bool SpatialAnimationMotion(ViewportBase *view, int mx, int my);
void SpatialAnimationTouchAnchor(ViewportBase *view, int mx, int my);
bool SpatialAnimationTouchMotion(ViewportBase *view, int mx, int my, bool pressed);
void SpatialAnimationTouchEnd(ViewportBase *view);
bool SpatialAnimationRelease(ViewportBase *view, bool cancel);
bool SpatialAnimationReleaseDrag(ViewportBase *view, bool cancel);
bool SpatialAnimationReapply(ViewportBase *view);
void SpatialAnimationNumeric(ViewportBase *view, float value);
void SpatialAnimationAxis(ViewportBase *view, int axis);
bool SpatialAnimationAxisGuide(ViewportBase *view, Vector3 &center, Vector3 &direction, int &axis);
std::string SpatialAnimationText(ViewportBase *view);
PopupMenu* SpatialAnimationSelectMenu(ViewportBase* view);
void SpatialAnimationContextMenu(ViewportBase *view, int mx, int my);
void SpatialAnimationSnapMenu(ViewportBase *view, int mx, int my, bool above = false);
bool SpatialSnapTarget(Viewport3D *view, int mx, int my, bool keyframes, Vector3 &target, float &sx, float &sy);
bool SpatialAnimationKey(ViewportBase *view, int key, bool repeat);
bool SpatialAnimationWheel(ViewportBase *view, float dy);
bool SpatialAnimationHideGizmo(const ViewportBase *view);
bool SpatialAnimationPivot(ViewportBase *view, Vector3 &point);
void SpatialAnimationStart(ViewportBase *view, int mode, int mx, int my, int axis = -1);
void SpatialAnimationApply(ViewportBase *view, const Vector3 &delta, const Vector3 &axis, float angle, float scale);
#endif
