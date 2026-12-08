#ifndef W3D_SCULPT_H
#define W3D_SCULPT_H

class Mesh;
class Viewport3D;

enum SculptBrush {
    SculptDraw, SculptSmooth, SculptInflate, SculptFlatten, SculptFill, SculptGrab,
    SculptClay, SculptDrawSharp, SculptBrushCount
};
enum SculptRefine { SculptSplit, SculptCollapse, SculptSplitCollapse, SculptRefineCount };

SculptBrush SculptCurrentBrush();
const char* SculptBrushName(SculptBrush brush);
void SculptSelectBrush(SculptBrush brush);
SculptRefine& SculptRefinement();
bool& SculptDyntopo();
float& SculptDetailPixels();
bool& SculptSubtract();

bool SculptStrokeStart(Mesh* mesh);
void SculptStrokeMove(Viewport3D* view, int x, int y);
void SculptStrokeEnd();
void SculptToolbarMenu(Viewport3D* view, int role, int x, int y);

// Viewport-local projected points for the tangent-plane circle and Grab marker.
enum { SculptCursorSegments = 48 };
struct SculptCursor {
    float circle[SculptCursorSegments * 2];
    float markerX, markerY;
    bool hasCircle, hasMarker;
    SculptCursor() : markerX(0), markerY(0), hasCircle(false), hasMarker(false) {}
};
void SculptCursorProject(Viewport3D& view, int x, int y, SculptCursor& cursor);

#endif
