#ifndef W3D_STRIP_EDITOR_H
#define W3D_STRIP_EDITOR_H

#include <string>
#include <vector>

class GroupPropertie;
class Object;
class Timeline;
class Properties;
class ViewportBase;

enum { W3D_TIMELINE_VIDEO = 2 };
enum W3dStripAxis { StripFreeAxis, StripAxisX, StripAxisY };
enum W3dStripArrowMode { StripArrowSelect, StripArrowPan, StripArrowZoom, StripArrowFrames };

void W3dBuildStripProperties(Properties& props);
void W3dUpdateStripProperties(Properties& props, bool visible);
void W3dForgetStripProperties(Properties& props);
void W3dStripFileChanged(Object* object);
void W3dStripEditorLayout(Timeline* timeline);
void W3dStripEditorDraw(Timeline* timeline);
Timeline* W3dStripMovingTimeline();
Timeline* W3dStripEditingTimeline();
bool W3dStripEditorEditing(const Timeline* timeline);
bool W3dStripEditorApplyOffset(Timeline* timeline, float frames);
std::string W3dStripEditorTextBar();
bool W3dStripEditorArrow(Timeline* timeline, int dx, int dy, W3dStripArrowMode mode, bool extend);
int W3dStripEditorAdjacentKeyframe(int frame, int direction);
void W3dStripEditorCollectSnapFrames(std::vector<int>& frames);
void W3dStripEditorBox(Timeline* timeline, int x0, int y0, int x1, int y1, bool touch, bool add);
void W3dStripEditorDeselect();
bool W3dStripEditorChannels(const Timeline* timeline);
void W3dStripEditorSetChannels(Timeline* timeline, bool show);
bool& W3dStripEditorChannelOption(const Timeline* timeline);
bool& W3dStripEditorWaveOption(const Timeline* timeline);
bool& W3dStripEditorThumbnailOption(const Timeline* timeline);
bool& W3dStripEditorHideNamesOption(const Timeline* timeline);
float W3dStripEditorPanelWidth(const Timeline* timeline);
void W3dStripEditorSetPanelWidth(Timeline* timeline, float width);
W3dStripAxis W3dStripEditorAxis(const Timeline* timeline);
bool W3dStripEditorMoving(const Timeline* timeline);
void W3dStripEditorToggleAxis(Timeline* timeline, W3dStripAxis axis);
bool W3dStripIsAttachedAudio(const Object* object);
bool W3dStripEditorPress(Timeline* timeline, int x, int y);
bool W3dStripEditorMotion(Timeline* timeline, int x, int y);
bool W3dStripEditorRelease(Timeline* timeline, bool cancel);
bool W3dStripEditorKey(Timeline* timeline, int key, bool ctrl, bool repeat);
bool W3dStripEditorMouseUp(Timeline* timeline);
float W3dStripEditorHeight(const Timeline* timeline);
void W3dStripEditorSetHeight(Timeline* timeline, float height);
void W3dStripEditorZoom(Timeline* timeline, float factor, float localY);
bool W3dStripEditorMenu(Timeline* timeline, int x, int y, int menuX, int menuY, bool addOnly = false, bool keyboard = false);
bool W3dStripEditorDropTarget(ViewportBase* viewport, int x, int y);
bool W3dStripEditorDrop(ViewportBase* viewport, int x, int y, int type, const std::string& path,
                        bool preview, std::string* message);
bool W3dStripEditorCut(Timeline* timeline);
bool W3dStripEditorSnap(const Timeline* timeline);
void W3dStripEditorSetSnap(Timeline* timeline, bool snap);
void W3dStripEditorRefreshSnap();
bool W3dStripEditorShowsSnapGuide(const Timeline* timeline, int frame);
bool W3dStripEditorPan(const Timeline* timeline);
bool W3dStripEditorPanAt(const Timeline* timeline, int x, int y);
void W3dStripEditorTouchAnchor(Timeline* timeline, int x, int y);
void W3dStripEditorSetPan(Timeline* timeline, bool pan);
bool W3dStripEditorScroll(Timeline* timeline, int delta);
void W3dStripEditorForget(Timeline* timeline);
bool W3dStripCancelPendingEdit();

#endif
