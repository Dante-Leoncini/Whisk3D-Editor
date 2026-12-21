#include "ViewPorts/StripEditor.h"
#include "ViewPorts/NumInput.h"
#include "ViewPorts/TransformUI.h"
#include "W3dColors.h"
#include "ViewPorts/VideoPicker.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "WhiskUI/Propieties/PropFloat.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/Notifications.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropBool.h"
#include "WhiskUI/Propieties/PropButton.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/objects/Video2D.h"
#include "WhiskUI/objects/Image2D.h"
#include "WhiskUI/io/Texture2D.h"
#include "WhiskUI/core/UI.h"
#include "WhiskUI/text/bitmapText.h"
#include "objects/Sound.h"
#include "objects/Textures.h"
#include "objects/ObjectMode.h"
#include "objects/W3dStrip.h"
#include "animation/Animation.h"
#include "app/W3dShortcuts.h"
#include "audio/W3dAudio.h"
#include "config/W3dLang.h"
#include "io/ProjectResources.h"
#include "io/StripMedia.h"
#include "io/W3dContainer.h"
#include "io/Prefabs.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "Undo.h"
#include "w3dFilesystem.h"
#include "w3dGraphics.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

Object* W3dDuplicateStripTree(Object* source);
extern bool LCtrlPressed, LShiftPressed, LAltPressed;
extern bool g_lastDownTouch, g_cursorIsFinger, leftMouseDown;
extern int lastMouseX, lastMouseY;
bool PropsNumberGestureActive(const PropertieBase* row);
bool W3dSetEditorAudioAsync(bool enable);
bool W3dEditorAudioAsync();

namespace {

namespace gfx = w3dEngine;

const int kMaxStripFrame = 10000000;
const int kMaxStripChannel = 128;
const int kNoSnapGuide = INT_MAX;

struct StripChange {
    Object* object;
    W3dStrip other;
    bool had;
};

void RedrawStrip() {
    W3dAnimCurvesInvalidate();
    RTInvalidate();
    g_redraw = true;
}

void SwapStrip(void* data) {
    StripChange& undo = *static_cast<StripChange*>(data);
    if (!undo.object) return;
    const W3dStrip* strip = W3dStripOf(undo.object);
    const bool has = strip != NULL;
    const W3dStrip now = strip ? *strip : W3dStrip();
    W3dSetStrip(undo.object, undo.had ? &undo.other : NULL);
    undo.other = now;
    undo.had = has;
    RedrawStrip();
}

void UnlinkStrip(void* data, Object* deleted) {
    StripChange& undo = *static_cast<StripChange*>(data);
    if (undo.object == deleted) undo.object = NULL;
}

void FreeStrip(void* data) { delete static_cast<StripChange*>(data); }

void RecordStrip(Object* object, const W3dStrip* previous) {
    StripChange* undo = new StripChange();
    undo->object = object;
    undo->had = previous != NULL;
    if (previous) undo->other = *previous;
    UndoExternal handlers;
    handlers.apply = SwapStrip;
    handlers.unlink = UnlinkStrip;
    handlers.free = FreeStrip;
    UndoPushExternal(handlers, undo);
}

bool SameStrip(const W3dStrip& a, const W3dStrip& b) {
    return a.start == b.start && a.end == b.end && a.source == b.source && a.channel == b.channel &&
           a.animationOffset == b.animationOffset && a.fade == b.fade && a.fadeIn == b.fadeIn &&
           a.outlinerOrder == b.outlinerOrder && a.detachedAudio == b.detachedAudio && a.movieAudio == b.movieAudio &&
           a.muted == b.muted && a.hidden == b.hidden && a.adjustment == b.adjustment;
}

void EditStrip(Object* object, const W3dStrip* settings) {
    const W3dStrip* previous = W3dStripOf(object);
    if ((!previous && !settings) || (previous && settings && SameStrip(*settings, *previous))) return;
    RecordStrip(object, previous);
    W3dSetStrip(object, settings);
    RedrawStrip();
}

int TimelineFPS() { return AnimFPS > 0 ? AnimFPS : 24; }
int ToFrames(double seconds) { return (int)floor(seconds * TimelineFPS() + 0.5); }

W3dStrip DefaultStrip(Object* object) {
    W3dStrip strip;
    strip.start = CurrentFrame;
    strip.end = (std::max)(CurrentFrame + 1, EndFrame + 1);
    strip.outlinerOrder = !W3dStripIsImagePlane(object);
    if (object->getType() == ObjectType::video2d) {
        const W3dStripMediaInfo& video = W3dStripMediaProbe(static_cast<Video2D*>(object)->video);
        if (video.duration > 0) strip.end = strip.start + (std::max)(1, ToFrames(video.duration));
    } else if (object->getType() == ObjectType::sound) {
        Sound* sound = static_cast<Sound*>(object);
        strip.start = 1 + ToFrames(sound->start);
        strip.end = strip.start + (std::max)(1, ToFrames(sound->DurationInScene()));
        strip.source = ToFrames(sound->clipStart);
    }
    return strip;
}

void CollectRows(Object* root, std::vector<W3dStripRow>& rows) {
    if (!root) return;
    const W3dStrip* strip = W3dStripOf(root);
    if (strip && !W3dStripIsAttachedAudio(root))
        rows.push_back(W3dStripRow(root, *strip));
    else if (!strip && root->getType() == ObjectType::sound && !static_cast<Sound*>(root)->file.empty())
        rows.push_back(W3dStripRow(root, DefaultStrip(root)));
    for (size_t i = 0; i < root->Childrens.size(); ++i) CollectRows(root->Childrens[i], rows);
}

bool Fits(ObjectType type, const W3dStrip& strip, const std::vector<W3dStripRow>& rows, Object* ignore = NULL) {
    const W3dStrip* left = NULL;
    const W3dStrip* right = NULL;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].object == ignore || rows[i].strip.channel != strip.channel) continue;
        if (rows[i].strip.end <= strip.start || rows[i].strip.start >= strip.end) continue;
        if ((type != ObjectType::video2d && type != ObjectType::sound) || rows[i].object->getType() != type) return false;
        const W3dStrip& other = rows[i].strip;
        if (W3dStripCrossfade(other, strip) && !left) left = &other;
        else if (W3dStripCrossfade(strip, other) && !right) right = &other;
        else return false;
    }
    return !left || !right || left->end <= right->start;
}

bool Fits(Object* object, const W3dStrip& strip, const std::vector<W3dStripRow>& rows) {
    return Fits(object->getType(), strip, rows, object);
}

void AvailableChannel(Object* object, W3dStrip& strip) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    for (; strip.channel < kMaxStripChannel && !Fits(object, strip, rows); ++strip.channel) {}
}

Sound* MovieSound(Object* movie) {
    if (!movie || movie->getType() != ObjectType::video2d) return NULL;
    for (size_t i = 0; i < movie->Childrens.size(); ++i) {
        Object* child = movie->Childrens[i];
        const W3dStrip* strip = W3dStripOf(child);
        if (child->getType() == ObjectType::sound && strip && strip->movieAudio) return static_cast<Sound*>(child);
    }
    return NULL;
}

Sound* EnsureMovieSound(Video2D* movie, const W3dStrip& strip, const W3dStripMediaInfo* known = NULL) {
    Sound* sound = MovieSound(movie);
    if (strip.detachedAudio || (sound && W3dStripOf(sound)->detachedAudio)) return sound;
    const bool hasAudio = known ? known->audio : W3dStripMediaProbe(movie->video).audio;
    if (sound && !hasAudio) { sound->active = false; sound->Silence(); return NULL; }
    if (!hasAudio) return NULL;
    if (!sound) {
        sound = new Sound(movie);
        sound->name = sound->SetName(movie->name + " (" + T("Sound") + ")");
        sound->positional = false;
    }
    if (sound->file != movie->video) sound->Silence();
    sound->file = movie->video;
    sound->active = true;
    W3dStrip audio = strip;
    audio.movieAudio = true;
    audio.muted = false;
    audio.outlinerOrder = true;
    W3dSetStrip(sound, &audio);
    return sound;
}

Sound* MatchingSound(Object* movie, const W3dStrip& strip, const std::vector<W3dStripRow>& rows) {
    const std::string& source = static_cast<Video2D*>(movie)->video;
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        if (row.object->getType() != ObjectType::sound || row.strip.movieAudio ||
            row.strip.start != strip.start || row.strip.source != strip.source) continue;
        Sound* sound = static_cast<Sound*>(row.object);
        if (sound->file == source) return sound;
    }
    return NULL;
}

void PrepareMovieSounds() {
    static unsigned knownRoot = 0, knownObjects = 0;
    if (!SceneCollection || !W3dStripAny()) return;
    if (knownRoot == SceneCollection->serial && knownObjects == W3dLiveChanges()) return;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    Object* selection = ActiveObj;
    const std::vector<Object*> selected = ObjSelects;
    bool created = false, pending = false;
    for (size_t i = 0; i < rows.size(); ++i) {
        Object* object = rows[i].object;
        if (object->getType() != ObjectType::video2d || rows[i].strip.detachedAudio || MovieSound(object)) continue;
        const W3dStrip* strip = W3dStripOf(object);
        if (!strip) continue;
        if (MatchingSound(object, *strip, rows)) {
            // Older projects may already contain the split audio as an independent strip.
            W3dStrip associated = *strip;
            associated.detachedAudio = true;
            W3dSetStrip(object, &associated);
        } else {
            Video2D* movie = static_cast<Video2D*>(object);
            const bool async = W3dEditorAudioAsync();
            const W3dStripMediaInfo* known = async ? W3dStripTryMediaProbe(movie->video) : NULL;
            if (async && !known) pending = true;
            else if (EnsureMovieSound(movie, *strip, known)) created = true;
        }
    }
    if (created) {
        // Object construction changes selection. Playback must keep the editor's selection intact.
        DeselectAll();
        for (size_t i = 0; i < selected.size(); ++i) selected[i]->Select();
        ActiveObj = selection;
        g_redraw = true;
    }
    if (!pending) {
        knownRoot = SceneCollection->serial;
        knownObjects = W3dLiveChanges();
    }
}

struct MovieSoundHook {
    MovieSoundHook() { W3dStripPrepareAudio = PrepareMovieSounds; }
} movieSoundHook;

bool CanSeparate(Object* movie) {
    if (!movie || movie->getType() != ObjectType::video2d) return false;
    const W3dStrip* strip = W3dStripOf(movie);
    return strip && !strip->detachedAudio && W3dStripMediaProbe(static_cast<Video2D*>(movie)->video).audio;
}

void Separate(Object* movie) {
    if (!CanSeparate(movie)) return;
    W3dStrip clip = *W3dStripOf(movie);
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    if (!MovieSound(movie) && MatchingSound(movie, clip, rows)) {
        clip.detachedAudio = true;
        EditStrip(movie, &clip);
        return;
    }
    Sound* sound = EnsureMovieSound(static_cast<Video2D*>(movie), clip);
    if (!sound) return;
    W3dStrip audio = *W3dStripOf(sound);
    audio.channel = (std::max)(1, clip.channel - 1);
    audio.detachedAudio = true;
    audio.muted = clip.muted;
    AvailableChannel(sound, audio);
    clip.detachedAudio = true;
    UndoGroupStart();
    EditStrip(sound, &audio);
    EditStrip(movie, &clip);
    UndoGroupEnd();
}

bool Eligible(Object* object) {
    return object && object != SceneCollection && object->getType() != ObjectType::scene && !AnimIsGame;
}

void ToggleStrip() {
    Object* object = ActiveObj;
    if (!Eligible(object)) return;
    if (W3dStripOf(object)) { EditStrip(object, NULL); return; }
    W3dStrip strip = DefaultStrip(object);
    AvailableChannel(object, strip);
    if (object->getType() == ObjectType::video2d) {
        Sound* sound = EnsureMovieSound(static_cast<Video2D*>(object), strip);
        if (sound && W3dStripOf(sound)->detachedAudio) strip.detachedAudio = true;
    }
    EditStrip(object, &strip);
}

void ToggleDrawOrder() {
    const W3dStrip* strip = W3dStripOf(ActiveObj);
    if (!strip) return;
    W3dStrip after = *strip;
    after.outlinerOrder = !after.outlinerOrder;
    EditStrip(ActiveObj, &after);
}

class StripProperty : public PropBool {
    bool state;
    bool order;
public:
    StripProperty(const char* label, bool isOrder) : PropBool(T(label)), state(false), order(isOrder) {
        onChange = order ? ToggleDrawOrder : ToggleStrip;
        labelLeft = true;
    }
    int Resize(int w) {
        const W3dStrip* strip = W3dStripOf(ActiveObj);
        state = order ? strip && strip->outlinerOrder : strip != NULL;
        value = Eligible(ActiveObj) && !(strip && strip->adjustment) && (!order || strip) ? &state : NULL;
        return PropBool::Resize(w);
    }
};

bool HasClipAudio(Object* object) {
    return object && (object->getType() == ObjectType::video2d || object->getType() == ObjectType::sound);
}

void SetMuted(Object* object, bool muted) {
    const W3dStrip* previous = W3dStripOf(object);
    W3dStrip settings = previous ? *previous : DefaultStrip(object);
    settings.muted = muted;
    EditStrip(object, &settings);
}

class MuteProperty : public PropBool {
    bool state;
    static void Toggle() {
        if (!HasClipAudio(ActiveObj)) return;
        const W3dStrip* strip = W3dStripOf(ActiveObj);
        SetMuted(ActiveObj, !strip || !strip->muted);
    }
public:
    MuteProperty() : PropBool(T("Mute audio")), state(false) {
        onChange = Toggle;
        labelLeft = true;
    }
    int Resize(int w) {
        const W3dStrip* strip = W3dStripOf(ActiveObj);
        state = strip && strip->muted;
        value = strip && HasClipAudio(ActiveObj) ? &state : NULL;
        return PropBool::Resize(w);
    }
};

class SeparateButton : public PropButton {
    static void SeparateActive() { Separate(ActiveObj); }
public:
    SeparateButton() : PropButton(T("Separate audio"), IconType::sound) { action = SeparateActive; }
    int Resize(int w) {
        hidden = !CanSeparate(ActiveObj);
        return PropButton::Resize(w);
    }
};

struct StripSnapshot {
    Object* object;
    unsigned serial;
    W3dStrip before;
    bool had;
    explicit StripSnapshot(const W3dStripRow& row)
        : object(row.object), serial(row.object->serial), before(row.strip), had(W3dStripOf(row.object) != NULL) {}
};

struct StripMouseEdit {
    Timeline* timeline;
    std::vector<StripSnapshot> strips, originals;
    W3dStrip fadeOther;
    int part, x0, y0, mouseX, mouseY, startChannel;
    double rawFrames, baseFrames;
    int frames, channels, baseChannels, snapGuide;
    W3dStripAxis axis;
    bool modal, touchDrag;
    StripMouseEdit() : timeline(NULL), part(0), x0(0), y0(0), mouseX(0), mouseY(0),
                       startChannel(1), rawFrames(0), baseFrames(0), frames(0), channels(0), baseChannels(0),
                       snapGuide(kNoSnapGuide), axis(StripFreeAxis), modal(false), touchDrag(false) {}

    // Al retomar con otro dedo o cambiar de eje, contar desde la posicion actual.
    void Anchor(int x, int y) {
        x0 = mouseX = x;
        y0 = mouseY = y;
        baseFrames = rawFrames;
        baseChannels = channels;
    }
};
StripMouseEdit drag;

void SetSnapGuide(int frame) {
    if (drag.snapGuide == frame) return;
    drag.snapGuide = frame;
    g_redraw = true;
}
Object* picked = NULL;
unsigned pickedSerial = 0;
struct StripViewSettings {
    float rowHeight, panelWidth;
    unsigned hoverStrip;
    int hoverSide, originChannel;
    bool snap, pan, channels, wave, thumbnails, hideNames;
    StripViewSettings() : rowHeight(32.0f), panelWidth(96.0f), hoverStrip(0), hoverSide(0), originChannel(0),
                          snap(false), pan(false), channels(true), wave(true), thumbnails(true), hideNames(true) {}
};
std::map<const Timeline*, StripViewSettings> stripViews;

enum { MoveStrip = 1, TrimIn, TrimOut, Fade };
enum { AddMovie = 1, AddImage, AddSound, AddAdjustment, RemoveStrip, DetachAudio, MuteAudio, UnmuteAudio,
       DuplicateStrip, GrabStrip, CutStrip, HideStrip, ShowStrip, ShowAllStrips };
PopupMenu *stripMenu = NULL, *stripAddMenu = NULL;
Timeline* menuTimeline = NULL;


bool Live(Object* object, unsigned serial) {
    if (!W3dObjectLive(object) || object->serial != serial) return false;
    for (const Object* o = object; o; o = o->Parent) if (o == SceneCollection) return true;
    return false;
}

void SetPickedStrip(Object* object) {
    picked = object;
    pickedSerial = object ? object->serial : 0;
    if (object) object->Select();
}

void Pick(Object* object, bool extend = false) {
    if (!extend && (!object || !object->select)) DeselectAll();
    if (object && extend && object->select) {
        object->Deselect();
        object = ObjSelects.empty() ? NULL : ObjSelects.back();
        ActiveObj = object;
    }
    SetPickedStrip(object);
}

std::vector<StripSnapshot> Selected(const std::vector<W3dStripRow>& rows) {
    std::vector<StripSnapshot> selected;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].object->select) selected.push_back(StripSnapshot(rows[i]));
    return selected;
}

bool InEdit(const Object* object, const std::vector<StripSnapshot>& strips) {
    for (size_t i = 0; i < strips.size(); ++i)
        if (strips[i].object == object && object->serial == strips[i].serial) return true;
    return false;
}

void SelectSnapshots(const std::vector<StripSnapshot>& strips) {
    DeselectAll();
    Pick(NULL);
    for (size_t i = 0; i < strips.size(); ++i)
        if (Live(strips[i].object, strips[i].serial)) {
            strips[i].object->Select();
            Pick(strips[i].object);
        }
}

void ForgetStripCopyTracks(Object* object) {
    RemoveAnimations(*object);
    for (size_t i = 0; i < object->Childrens.size(); ++i) ForgetStripCopyTracks(object->Childrens[i]);
}

void DiscardStripCopy(Object* object) {
    DeselectAll();
    ForgetStripCopyTracks(object);
    if (object->Parent) {
        std::vector<Object*>& siblings = object->Parent->Childrens;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), object), siblings.end());
    }
    W3dFreeSubtree(object);
}

void SelectStripCopyTree(Object* object) {
    object->Select();
    if (W3dIsInstanceType(object->getType())) return;
    for (size_t i = 0; i < object->Childrens.size(); ++i) SelectStripCopyTree(object->Childrens[i]);
}

// La grilla conserva su origen aunque el ultimo clip cambie de canal.
int OriginChannel(const Timeline* t) {
    int& origin = stripViews[t].originChannel;
    if (origin) return origin;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    int top = 1;
    for (size_t i = 0; i < rows.size(); ++i) top = (std::max)(top, rows[i].strip.channel);
    origin = (std::min)(kMaxStripChannel, (std::max)(4, top + 1));
    return origin;
}

int RowY(const Timeline* t, int channel, int top) { return t->stripY + t->PosY + (top - channel) * t->rowH; }

int StripBodyBottom(const Timeline* t) { return t->height - TimelineToolbarHeight(t) - 3 * GlobalScale; }

int ChannelAt(const Timeline* t, int y, int top) {
    return top - (int)floor((y - t->y - t->stripY - t->PosY) / (float)t->rowH);
}

void RevealChannel(Timeline* t, int channel) {
    const int y = RowY(t, channel, OriginChannel(t)), bottom = StripBodyBottom(t);
    if (y < t->stripY) W3dStripEditorScroll(t, t->stripY - y);
    else if (y + t->rowH > bottom && bottom > t->stripY)
        W3dStripEditorScroll(t, (std::max)(bottom - y - t->rowH, t->stripY - y));
}

void Box(int x0, int y0, int x1, int y1) {
    const float verts[] = { (float)x0,(float)y0, (float)x1,(float)y0, (float)x1,(float)y1,
                            (float)x0,(float)y0, (float)x1,(float)y1, (float)x0,(float)y1 };
    gfx::VertexPointer2f(0, verts); gfx::DrawTrianglesArray(6);
}

void Line(float ax, float ay, float bx, float by) {
    const float points[] = { ax,ay,bx,by };
    gfx::VertexPointer2f(0, points); gfx::DrawLines(2);
}

const int TrimHandleWidth = 8;

struct StripBounds {
    int start, end, left, right, rowY, top, bottom;
    int leftGrip, rightGrip;
};

StripBounds Bounds(const Timeline* t, const W3dStripRow& row, int topChannel, bool clipY = true) {
    const W3dStrip& strip = row.strip;
    StripBounds b;
    b.start = (int)t->FrameToX((float)strip.start);
    b.end = (int)t->FrameToX((float)strip.end);
    b.left = (std::max)(b.start, t->panelW);
    b.right = (std::min)(b.end, t->width);
    b.rowY = RowY(t, strip.channel, topChannel);
    b.top = b.rowY + 2;
    b.bottom = b.rowY + t->rowH - 2;
    if (clipY) {
        b.top = (std::max)(t->stripY, b.top);
        b.bottom = (std::min)(StripBodyBottom(t), b.bottom);
    }
    const int grip = TrimHandleWidth * GlobalScale;
    // Dejar dos anchos de tirador libres en el centro para agarrar todo el strip.
    const bool hasRoom = row.object->select && b.end - b.start >= 4 * grip &&
                         b.right - b.left >= grip && b.bottom > b.top;
    b.leftGrip = hasRoom && b.left == b.start ? grip : 0;
    b.rightGrip = hasRoom && b.right == b.end ? grip : 0;
    return b;
}

enum TrimHandleState { TrimIdle, TrimHover, TrimDragging };

void StripTrimHandle(int x, int y0, int y1, bool left, TrimHandleState state, float opacity) {
    const int width = TrimHandleWidth * GlobalScale;
    const float middle = (y0 + y1) * 0.5f;
    const int x0 = left ? x : x - width, x1 = x0 + width;
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    if (state == TrimDragging) gfx::Color4f(0.34f, 0.9f, 0.40f, 0.5f);
    else if (state == TrimHover) gfx::Color4f(1, 1, 1, 0.5f);
    else gfx::Color4f(0.13f, 0.16f, 0.19f, 0.5f * opacity);
    Box(x0, y0, x1, y1);
    if (state == TrimIdle) gfx::Color4f(0.83f, 0.86f, 0.9f, opacity);
    else gfx::Color4f(0.13f, 0.16f, 0.19f, 1);
    const float center = (x0 + x1) * 0.5f, half = 1.5f * GlobalScale;
    const float halfHeight = (std::min)(half, (y1 - y0 - 1) * 0.5f);
    const float point = center + (left ? -half : half);
    const float tail = center + (left ? half : -half);
    Line(tail, middle - halfHeight, point, middle);
    Line(point, middle, tail, middle + halfHeight);
    gfx::Disable(gfx::Blend);
}

void Thumbnail(unsigned tex, int x0, int y0, int x1, int y1,
               float u0, float u1, float opacity, float v0 = 0.0f, float v1 = 1.0f) {
    if (!tex || x1 <= x0 || y1 <= y0) return;
    const float uv[] = { u0,v0, u1,v0, u1,v1, u0,v0, u1,v1, u0,v1 };
    gfx::Enable(gfx::Texture2D); gfx::EnableArray(gfx::TexCoordArray);
    gfx::Enable(gfx::Blend); gfx::BlendAlpha(); gfx::Color4f(1,1,1,0.82f * opacity);
    gfx::BindTexture(tex); gfx::TexCoordPointer2f(0, uv);
    Box(x0,y0,x1,y1);
    gfx::DisableArray(gfx::TexCoordArray); gfx::Disable(gfx::Texture2D); gfx::Disable(gfx::Blend);
}

void StripVisualPreview(const Timeline* timeline, const W3dStripRow& row, const StripBounds& bounds,
                        int top, int bottom, float opacity) {
    const Video2D* video = row.object->getType() == ObjectType::video2d
                         ? static_cast<const Video2D*>(row.object) : NULL;
    const W3dStripThumbnails* thumbnails = NULL;
    const Image2D* image = NULL;
    unsigned texture = 0;
    double aspect = 0.0;
    if (video) {
        thumbnails = &W3dStripMediaThumbs(video->video);
        aspect = thumbnails->aspect;
    } else {
        image = static_cast<const Image2D*>(row.object);
        if (image->texture.empty() || row.strip.adjustment) return;
        int width = 0, height = 0;
        texture = Texture2DGet(image->texture, &width, &height);
        const double cropHeight = height * fabs(image->uvRect[3] - image->uvRect[1]);
        if (!texture || cropHeight <= 0.0) return;
        aspect = width * fabs(image->uvRect[2] - image->uvRect[0]) / cropHeight;
    }
    if (aspect <= 0.0) return;
    const int left = bounds.left + 1, right = bounds.right - 1;
#ifdef W3D_SYMBIAN
    // A very short row otherwise draws one quad per pixel of its strip.
    const int minTile = 8 * GlobalScale;
#else
    const int minTile = 1;
#endif
    const int tileWidth = (std::max)(minTile, (int)floor((bottom - top) * aspect + 0.5));
    const int first = bounds.start + ((left - bounds.start) / tileWidth) * tileWidth;
    const double pixelsPerFrame = (std::max)(0.01f, timeline->pxPerFrame);
    const int fps = TimelineFPS();
    for (int x = first; x < right; x += tileWidth) {
        const int begin = (std::max)(left, x), end = (std::min)(right, x + tileWidth);
        const float u0 = (begin - x) / (float)tileWidth, u1 = (end - x) / (float)tileWidth;
        if (video) {
            double seconds = (((begin + end) * 0.5 - bounds.start) / pixelsPerFrame + row.strip.source) / fps;
            if (video->loop && thumbnails->duration > 0)
                seconds = fmod(seconds, thumbnails->duration);
            Thumbnail(thumbnails->At(seconds), begin, top, end, bottom, u0, u1, opacity);
        } else {
            const float span = image->uvRect[2] - image->uvRect[0];
            Thumbnail(texture, begin, top, end, bottom, image->uvRect[0] + u0 * span, image->uvRect[0] + u1 * span,
                      opacity, image->uvRect[1], image->uvRect[3]);
        }
    }
}

void Label(const std::string& text, int x, int y, int width, const float* ink = NULL) {
    if (width < CharacterWidthGS) return;
    if (Textures.empty() || !Textures[0]) return;
    gfx::Enable(gfx::Texture2D); gfx::EnableArray(gfx::TexCoordArray);
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    if (ink) gfx::Color4fv(ink);
    else SetColorID(ColorID::white);
    gfx::BindTexture(Textures[0]->iID);
    gfx::PushMatrix(); gfx::Translatef((float)x,(float)y,0);
    RenderBitmapText(text, textAlign::left, width);
    gfx::PopMatrix();
    gfx::DisableArray(gfx::TexCoordArray); gfx::Disable(gfx::Texture2D); gfx::Disable(gfx::Blend);
}

struct StripOutline {
    int left, top, right, bottom;
    bool leftEdge, rightEdge;
    void Draw(int thickness, const float* color) const {
        gfx::Enable(gfx::Blend); gfx::BlendAlpha();
        gfx::Color4fv(color);
        const int edge = (std::min)(thickness, (std::max)(1, (bottom - top) / 2));
        Box(left, top, right, top + edge);
        Box(left, bottom - edge, right, bottom);
        const int side = (std::min)(thickness, (std::max)(1, (right - left) / 2));
        if (leftEdge) Box(left, top + edge, left + side, bottom - edge);
        if (rightEdge) Box(right - side, top + edge, right, bottom - edge);
        gfx::Disable(gfx::Blend);
    }
};

const W3dStripRow* FindFade(const std::vector<W3dStripRow>& rows, const W3dStripRow& incoming) {
    const W3dStripRow* best = NULL;
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& a = rows[i];
        if (!W3dStripCrossfade(a.strip, incoming.strip) ||
            !W3dStripCanOverlap(a.object, incoming.object)) continue;
        if (!best || a.strip.end > best->strip.end) best = &a;
    }
    return best;
}

UI* MontageUI() {
    for (size_t i = 0; i < SceneCollection->Childrens.size(); ++i) {
        Object* o = SceneCollection->Childrens[i];
        if (o->getType() == ObjectType::ui) return static_cast<UI*>(o);
    }
    return NULL;
}

void StartMedia(Timeline* timeline, Object* object, const std::string& path, const W3dStrip& strip, UI* newRoot) {
    const size_t slash = path.find_last_of("/\\");
    object->name = object->SetName(slash == std::string::npos ? path : path.substr(slash + 1));
    W3dSetStrip(object, &strip);
    if (object->getType() == ObjectType::video2d)
        EnsureMovieSound(static_cast<Video2D*>(object), strip);
    Pick(object);
    if (timeline && timeline->mode == W3D_TIMELINE_VIDEO) RevealChannel(timeline, strip.channel);
    if (newRoot) newRoot->Select();
    UndoCaptureCreation(true);
    if (newRoot) { newRoot->Deselect(); object->Select(); }
    W3dResourcesViewInvalidate();
    RedrawStrip();
}

const char* AddMedia(Timeline* timeline, ObjectType type, const std::string& path, int frame, int channel,
                     const std::vector<W3dStripRow>& rows) {
    if (!SceneCollection || path.empty()) return T("Could not import");
    double duration = 0.0;
    if (type == ObjectType::video2d) {
        const W3dStripMediaInfo& info = W3dStripMediaProbe(path);
        if (info.width <= 0 || info.duration <= 0.0) return T("Cannot decode video strip");
        duration = info.duration;
    } else if (type == ObjectType::sound) {
        const bool wasAsync = W3dSetEditorAudioAsync(false);
        duration = w3dEngine::W3dSoundDuration(W3dSoundLoad(path));
        W3dSetEditorAudioAsync(wasAsync);
        if (duration <= 0.0) return T("Cannot decode audio strip");
    } else {
        Texture* texture = TextureTake(path);
        if (!texture) return T("The texture couldn't be loaded");
        TextureRelease(texture);
    }

    W3dStrip strip;
    strip.start = frame;
    strip.end = duration > 0.0 ? frame + (std::max)(1, ToFrames(duration)) : (std::max)(frame + 1, EndFrame + 1);
    strip.channel = channel;
    strip.outlinerOrder = type == ObjectType::sound;
    for (; strip.channel <= kMaxStripChannel && !Fits(type, strip, rows); ++strip.channel) {}
    if (strip.channel > kMaxStripChannel) return T("No available channel");

    std::string source = path;
    if (w3dFileSystem::IsAbsolutePath(path)) {
        const char* category = type == ObjectType::video2d ? "videos" : type == ObjectType::sound ? "sounds" : "textures";
        source = W3dLoadExternal(path, category);
        if (source.empty()) return T("Could not import");
        if (source == path) W3dExternalRefMark(source);
    }
    if (type == ObjectType::sound) {
        Sound* sound = new Sound(SceneCollection);
        sound->file = source;
        sound->start = W3dSoundSecFromFrame((float)frame);
        StartMedia(timeline, sound, path, strip, NULL);
        return NULL;
    }

    UI* root = MontageUI();
    UI* newRoot = NULL;
    if (!root) root = newRoot = new UI(SceneCollection);
    Element2D* element;
    if (type == ObjectType::video2d) {
        Video2D* video = new Video2D(root);
        video->video = source;
        video->mode = 1;
        video->loop = false;
        element = video;
    } else {
        Image2D* image = new Image2D(root);
        image->texture = source;
        image->mode = 1;
        element = image;
    }
    element->sizeMode = TAM2D_FRACTION;
    element->width = element->height = 1;
    StartMedia(timeline, element, path, strip, newRoot);
    return NULL;
}

void OpenMedia(ObjectType type, const std::string& path) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    if (const char* error = AddMedia(menuTimeline, type, path, CurrentFrame, 1, rows)) Notify(error, true);
}

void AddAdjustmentLayer() {
    if (!SceneCollection) return;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    W3dStrip strip;
    strip.adjustment = true;
    strip.outlinerOrder = false;
    strip.start = CurrentFrame;
    strip.end = (std::max)(CurrentFrame + 1, EndFrame + 1);
    for (size_t i = 0; i < rows.size(); ++i)
        if (W3dStripIsImagePlane(rows[i].object) && rows[i].strip.end > CurrentFrame)
            strip.channel = (std::max)(strip.channel, rows[i].strip.channel + 1);
    if (strip.channel > kMaxStripChannel) { Notify(T("No available channel"), true); return; }
    UI* root = MontageUI();
    const bool created = !root;
    if (created) root = new UI(SceneCollection);
    Image2D* adjustment = new Image2D(root);
    adjustment->sizeMode = TAM2D_FRACTION;
    adjustment->width = adjustment->height = 1;
    StartMedia(menuTimeline, adjustment, T("Adjustment Layer"), strip, created ? root : NULL);
}

void OpenMovie(const std::string& path) { OpenMedia(ObjectType::video2d, path); }
void OpenImage(const std::string& path) { OpenMedia(ObjectType::image2d, path); }
void OpenSound(const std::string& path) { OpenMedia(ObjectType::sound, path); }

void DeleteSelectedStrip() {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    const std::vector<StripSnapshot> selected = Selected(rows);
    if (selected.empty()) return;
    UndoGroupStart();
    DeselectAll();
    for (size_t i = 0; i < selected.size(); ++i) {
        Object* object = selected[i].object;
        if (W3dStripIsImagePlane(object) || object->getType() == ObjectType::sound) {
            if (Sound* audio = MovieSound(object)) {
                if (W3dStripIsAttachedAudio(audio)) audio->Select();
            }
            object->Select();
        } else EditStrip(object, NULL);
    }
    if (!ObjSelects.empty()) Remove(true);
    UndoGroupEnd();
    Pick(NULL);
    RedrawStrip();
}

void MuteSelection(bool muted) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    UndoGroupStart();
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].object->select && HasClipAudio(rows[i].object)) SetMuted(rows[i].object, muted);
    UndoGroupEnd();
}

void SetStripHidden(const W3dStripRow& row, bool hidden) {
    if (row.strip.hidden == hidden) return;
    W3dStrip strip = row.strip;
    strip.hidden = hidden;
    EditStrip(row.object, &strip);
}

void SetStripsHidden(bool hidden, bool all, const Object* target = NULL) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    UndoGroupStart();
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        if (all || (target ? row.object == target : row.object->select))
            SetStripHidden(row, hidden);
    }
    UndoGroupEnd();
}

bool BeginStripMove(Timeline* t, bool duplicate, int x, int y);
bool BeginStripTrim(Timeline* t, int part);

void MenuAction(int id) {
    if (OpenMenu == stripMenu) { stripMenu->Close(); OpenMenu = NULL; }
    const int x = lastMouseX, y = lastMouseY;
    switch (id) {
        case AddAdjustment: AddAdjustmentLayer(); break;
        case AddMovie: OpenVideoPicker(x, y, std::string(), OpenMovie); break;
        case DuplicateStrip: if (menuTimeline) BeginStripMove(menuTimeline, true, x, y); break;
        case GrabStrip: if (menuTimeline) BeginStripMove(menuTimeline, false, x, y); break;
        case CutStrip: if (menuTimeline) W3dStripEditorCut(menuTimeline); break;
        case AddImage: OpenFileBrowser(T("Load image"), T("Open"), ".png .jpg .jpeg .webp .tga .bmp", OpenImage); break;
        case AddSound: OpenFileBrowser(T("Load sound"), T("Open"), ".wav .mp3 .ogg .opus .flac .m4a .mp4 .mov .webm", OpenSound); break;
        case MuteAudio: MuteSelection(true); break;
        case UnmuteAudio: MuteSelection(false); break;
        case HideStrip:
        case ShowStrip:
            if (Live(picked, pickedSerial)) SetStripsHidden(id == HideStrip, false, picked);
            break;
        case ShowAllStrips: SetStripsHidden(false, true); break;
        case RemoveStrip: DeleteSelectedStrip(); break;
        case DetachAudio: if (Live(picked, pickedSerial)) Separate(picked); break;
    }
}

bool Hit(const Timeline* t, int x, int y, std::vector<W3dStripRow>& rows, size_t& hit, int* handle = NULL) {
    if (x < t->x + t->panelW || x >= t->x + t->width || y < t->y + t->stripY || y >= t->y + StripBodyBottom(t)) return false;
    CollectRows(SceneCollection, rows);
    const int top = OriginChannel(t);
    const int channel = ChannelAt(t, y, top);
    const int lx = x - t->x, ly = y - t->y;
    const int rowOffset = ly - RowY(t, channel, top);
    if (rowOffset < 2 || rowOffset >= t->rowH - 2) return false;
    if (handle) {
        *handle = 0;
        int nearest = TrimHandleWidth * GlobalScale + 1;
        int latest = -2147483647;
        for (size_t i = 0; i < rows.size(); ++i) {
            const W3dStrip& strip = rows[i].strip;
            if (!rows[i].object->select || strip.channel != channel) continue;
            const StripBounds b = Bounds(t, rows[i], top);
            if (lx < b.left || lx >= b.right || ly < b.top || ly >= b.bottom) continue;
            const int side = lx < b.left + b.leftGrip ? TrimIn : lx >= b.right - b.rightGrip ? TrimOut : 0;
            if (!side) continue;
            const int distance = side == TrimIn ? lx - b.left : b.right - 1 - lx;
            if (distance > nearest || (distance == nearest && strip.start < latest)) continue;
            *handle = side;
            nearest = distance;
            latest = strip.start;
            hit = i;
        }
        if (*handle) return true;
        if (t->rowH >= LetterHeightGS + 14 * GlobalScale) {
            float closest = 7.0f * GlobalScale;
            for (size_t i = 0; i < rows.size(); ++i) {
                const W3dStripRow& row = rows[i];
                if (!row.object->select || row.strip.channel != channel) continue;
                const StripBounds b = Bounds(t, row, top);
                if (lx < b.left || lx >= b.right || ly < b.top || ly >= b.bottom) continue;
                const W3dStripRow* outgoing = FindFade(rows, row);
                if (!outgoing || lx >= t->FrameToX((float)outgoing->strip.end)) continue;
                const float pivot = t->FrameToX(row.strip.start + (outgoing->strip.end - row.strip.start) * row.strip.fade);
                const float distance = fabsf(lx - pivot);
                if (distance > closest) continue;
                *handle = Fade;
                closest = distance;
                hit = i;
            }
            if (*handle) return true;
        }
    }
    int bestStart = -2147483647;
    bool found = false;
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStrip& s = rows[i].strip;
        if (s.channel != channel || s.start < bestStart || x < t->x + t->FrameToX((float)s.start) ||
            x >= t->x + t->FrameToX((float)s.end)) continue;
        bestStart = s.start;
        hit = i; found = true;
    }
    return found;
}

} // namespace

bool W3dStripEditorDropTarget(ViewportBase* viewport, int x, int y) {
    if (!viewport || !viewport->isLeaf() || viewport->ViewportKind() != 5) return false;
    const Timeline* t = static_cast<const Timeline*>(viewport);
    return t->mode == W3D_TIMELINE_VIDEO && !AnimIsGame && t->rowH > 0 &&
           x >= t->x + t->panelW && x < t->x + t->width &&
           y >= t->y + t->stripY && y < t->y + StripBodyBottom(t);
}

bool W3dStripEditorDrop(ViewportBase* viewport, int x, int y, int type, const std::string& path,
                        bool preview, std::string* message) {
    if (!W3dStripEditorDropTarget(viewport, x, y) || !SceneCollection) return false;
    ObjectType::Enum media;
    switch (type) {
        case W3D_VIEW_VIDEOS:   media = ObjectType::video2d; break;
        case W3D_VIEW_TEXTURES: media = ObjectType::image2d; break;
        case W3D_VIEW_SOUNDS:   media = ObjectType::sound; break;
        default:
            if (message) *message = T("This file type can't be added");
            return false;
    }
    if (!preview) {
        Timeline* t = static_cast<Timeline*>(viewport);
        std::vector<W3dStripRow> rows;
        CollectRows(SceneCollection, rows);
        const int frame = (int)(std::max)(-10000000.0f, (std::min)(10000000.0f, floorf(t->XToFrame((float)(x - t->x)) + 0.5f)));
        const int channel = (std::max)(1, (std::min)(kMaxStripChannel, ChannelAt(t, y, OriginChannel(t))));
        if (const char* error = AddMedia(t, media, path, frame, channel, rows)) {
            if (message) *message = error;
            return false;
        }
    }
    if (message) *message = T("Add to timeline");
    return true;
}

bool W3dStripIsAttachedAudio(const Object* object) {
    if (!object || const_cast<Object*>(object)->getType() != ObjectType::sound ||
        !object->Parent || object->Parent->getType() != ObjectType::video2d) return false;
    const W3dStrip* strip = W3dStripOf(object);
    if (!strip || !strip->movieAudio || strip->detachedAudio) return false;
    const W3dStrip* movie = W3dStripOf(object->Parent);
    return !movie || !movie->detachedAudio;
}

namespace {
enum StripField { StripStart, StripEnd, StripSource, StripChannel, StripFadeIn, StripCrossfade, StripFields };
struct StripPanel {
    GroupPropertie* card;
    PropFloat* rows[StripFields];
    float value[StripFields];
    Object* owner;
    unsigned serial;
    W3dStrip before;
    bool editing;
    StripPanel() : card(NULL), owner(NULL), serial(0), editing(false) {}

    void Read(const W3dStrip& strip) {
        value[StripStart] = (float)strip.start;
        value[StripEnd] = (float)strip.end;
        value[StripSource] = (float)strip.source;
        value[StripChannel] = (float)strip.channel;
        value[StripFadeIn] = (float)strip.fadeIn;
        value[StripCrossfade] = strip.fade;
    }
};
std::map<Properties*, StripPanel> stripPanels;

void FinishStripFields(StripPanel& panel) {
    if (panel.editing && Live(panel.owner, panel.serial)) {
        const W3dStrip* now = W3dStripOf(panel.owner);
        if (now && !SameStrip(*now, panel.before)) RecordStrip(panel.owner, &panel.before);
    }
    panel.editing = false;
}

// Preserve the ordering of BOTH edges even when a fast drag skips the entire neighbour.
static int LimitTrim(Object* object, const W3dStrip& before, bool left, int edge,
                     const std::vector<W3dStripRow>& rows) {
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        const W3dStrip& other = row.strip;
        if (row.object == object || other.channel != before.channel) continue;
        const bool fade = W3dStripCanOverlap(object, row.object);
        if (W3dStripPrecedes(other, before)) {
            if (left) {
                int limit = fade ? other.start + (other.end == before.end) : other.end;
                edge = (std::max)(edge, limit);
            } else if (fade) edge = (std::max)(edge, other.end + (other.start == before.start));
        } else {
            if (!left) {
                int limit = fade ? other.end - (other.start == before.start) : other.start;
                edge = (std::min)(edge, limit);
            } else if (fade) edge = (std::min)(edge, other.start - (other.end == before.end));
        }
    }
    return edge;
}

void SetStripFields() {
    std::map<Properties*, StripPanel>::iterator found = stripPanels.find(PropsActive);
    if (found == stripPanels.end()) return;
    StripPanel& panel = found->second;
    if (ActiveObj != panel.owner || !Live(panel.owner, panel.serial)) return;
    const W3dStrip* old = W3dStripOf(panel.owner);
    if (!old) return;
    W3dStrip next = *old;
    next.start = (int)floorf(panel.value[StripStart] + 0.5f);
    const int move = next.start - old->start;
    next.end = (int)floorf(panel.value[StripEnd] + 0.5f);
    if (next.end == old->end) next.end += move;
    next.end = (std::max)(next.start + 1, next.end);
    next.animationOffset += move;
    next.source = (std::max)(0, (int)panel.value[StripSource]);
    next.channel = (std::max)(1, (std::min)(kMaxStripChannel, (int)panel.value[StripChannel]));
    next.fadeIn = (std::max)(0, (int)panel.value[StripFadeIn]);
    next.fade = (std::max)(0.05f, (std::min)(0.95f, panel.value[StripCrossfade]));
    if (SameStrip(*old, next)) { panel.Read(*old); return; }
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    if (!move && next.channel == old->channel && next.end != old->end)
        next.end = LimitTrim(panel.owner, *old, false, next.end, rows);
    if (!Fits(panel.owner, next, rows)) { panel.Read(*old); return; }
    bool dragging = false;
    for (int n = 0; n < StripFields; ++n)
        dragging = dragging || PropsNumberGestureActive(panel.rows[n]) || g_propFloatEditing == panel.rows[n];
    if (dragging) {
        if (!panel.editing) { panel.before = *old; panel.editing = true; }
        W3dSetStrip(panel.owner, &next);
        RedrawStrip();
    } else {
        FinishStripFields(panel);
        EditStrip(panel.owner, &next);
    }
    panel.Read(next);
}
}

void W3dBuildStripProperties(Properties& props) {
    StripPanel& panel = stripPanels[&props];
    panel.card = new GroupPropertie(T("Strip"));
    panel.card->visible = false;
    panel.card->open = true;
    panel.card->properties.push_back(new StripProperty("Use as strip", false));
    const char* const labels[] = {"Start frame", "End frame", "Source frame", "Channel", "Fade-in frames", "Crossfade"};
    const float lower[] = {-kMaxStripFrame, -kMaxStripFrame, 0, 1, 0, 0.05f};
    const float upper[] = {kMaxStripFrame, kMaxStripFrame + 1, kMaxStripFrame, kMaxStripChannel, kMaxStripFrame, 0.95f};
    for (int i = 0; i < StripFields; ++i) {
        PropFloat* field = new PropFloat(T(labels[i]));
        const bool whole = i != StripCrossfade;
        field->integer = whole;
        field->SetRange(lower[i], upper[i]);
        field->fineStep = field->dragStep = whole ? 1.0f : 0.01f;
        field->thickStep = whole ? 10.0f : 0.1f;
        field->onChange = SetStripFields;
        panel.rows[i] = field;
        panel.card->properties.push_back(field);
    }
    panel.card->properties.push_back(new StripProperty("Outliner order", true));
    panel.card->properties.push_back(new MuteProperty());
    panel.card->properties.push_back(new SeparateButton());
    props.GroupProperties.push_back(panel.card);
}

void W3dUpdateStripProperties(Properties& props, bool visible) {
    std::map<Properties*, StripPanel>::iterator found = stripPanels.find(&props);
    if (found == stripPanels.end()) return;
    StripPanel& panel = found->second;
    visible = visible && Eligible(ActiveObj);
    const W3dStrip* strip = visible ? W3dStripOf(ActiveObj) : NULL;
    bool dragging = false;
    for (int i = 0; i < StripFields; ++i)
        dragging = dragging || PropsNumberGestureActive(panel.rows[i]) || g_propFloatEditing == panel.rows[i];
    if (!visible || panel.owner != ActiveObj || !Live(panel.owner, panel.serial) || !dragging) FinishStripFields(panel);
    if (panel.card->visible != visible || (panel.rows[StripStart]->value != NULL) != !!strip)
        PropsLayoutDirty();
    panel.card->visible = visible;
    panel.owner = visible ? ActiveObj : NULL;
    panel.serial = panel.owner ? panel.owner->serial : 0;
    if (strip && !panel.editing) panel.Read(*strip);
    const bool visualMedia = strip && W3dStripIsImagePlane(panel.owner);
    const bool audioMedia = strip && HasClipAudio(panel.owner);
    for (int i = 0; i < StripFields; ++i) {
        const bool applies = i == StripSource || i == StripCrossfade ? audioMedia :
                             i == StripFadeIn ? visualMedia : !!strip;
        if ((panel.rows[i]->value != NULL) != applies) PropsLayoutDirty();
        panel.rows[i]->value = applies ? &panel.value[i] : NULL;
    }
}

void W3dForgetStripProperties(Properties& props) { stripPanels.erase(&props); }

void W3dStripFileChanged(Object* object) {
    const W3dStrip* strip = W3dStripOf(object);
    if (strip && object->getType() == ObjectType::video2d) {
        Object* active = ActiveObj;
        const std::vector<Object*> selected = ObjSelects;
        EnsureMovieSound(static_cast<Video2D*>(object), *strip);
        if (ActiveObj != active) {
            DeselectAll();
            for (size_t i = 0; i < selected.size(); ++i) selected[i]->Select();
            ActiveObj = active;
        }
    }
}

void W3dStripEditorLayout(Timeline* t) {
    const StripViewSettings& settings = stripViews[t];
    const int maxPanel = t->width / (settings.panelWidth == 96.0f ? 3 : 2);
    const int panel = (int)(settings.panelWidth * GlobalScale + 0.5f);
    t->panelW = settings.channels ? (std::min)(maxPanel, panel) : 0;
    t->rowH = (std::max)(LetterHeightGS + 4, (int)(W3dStripEditorHeight(t) * GlobalScale + 0.5f));
    W3dStripEditorScroll(t, 0);
}

bool W3dStripEditorChannels(const Timeline* t) { return stripViews[t].channels; }
void W3dStripEditorSetChannels(Timeline* t, bool show) { stripViews[t].channels = show; }
bool& W3dStripEditorChannelOption(const Timeline* t) { return stripViews[t].channels; }
bool& W3dStripEditorWaveOption(const Timeline* t) { return stripViews[t].wave; }
bool& W3dStripEditorThumbnailOption(const Timeline* t) { return stripViews[t].thumbnails; }
bool& W3dStripEditorHideNamesOption(const Timeline* t) { return stripViews[t].hideNames; }
float W3dStripEditorPanelWidth(const Timeline* t) { return stripViews[t].panelWidth; }
void W3dStripEditorSetPanelWidth(Timeline* t, float width) {
    stripViews[t].panelWidth = (std::max)(28.0f, (std::min)(4096.0f, width));
}

Timeline* W3dStripMovingTimeline() { return drag.part == MoveStrip ? drag.timeline : NULL; }
bool W3dStripEditorMoving(const Timeline* t) { return t && W3dStripMovingTimeline() == t; }
Timeline* W3dStripEditingTimeline() {
    return drag.part == MoveStrip || (drag.modal && (drag.part == TrimIn || drag.part == TrimOut))
           ? drag.timeline : NULL;
}
bool W3dStripEditorEditing(const Timeline* t) { return t && W3dStripEditingTimeline() == t; }

W3dStripAxis W3dStripEditorAxis(const Timeline* t) { return W3dStripEditorMoving(t) ? drag.axis : StripFreeAxis; }

static bool MoveStripBy(Timeline* t, int frames, int channels);

void W3dStripEditorToggleAxis(Timeline* t, W3dStripAxis axis) {
    if (!W3dStripEditorMoving(t)) return;
    const W3dStripAxis previous = drag.axis;
    drag.axis = previous == axis ? StripFreeAxis : axis;
    if (!MoveStripBy(t, drag.frames, drag.channels) && drag.timeline == t) drag.axis = previous;
    g_redraw = true;
}

float W3dStripEditorHeight(const Timeline* t) {
    return stripViews[t].rowHeight;
}

void W3dStripEditorSetHeight(Timeline* t, float height) {
    if (height > 0.0f) stripViews[t].rowHeight = (std::max)(12.0f, (std::min)(112.0f, height));
}

bool W3dStripEditorSnap(const Timeline* t) { return stripViews[t].snap; }
bool W3dStripEditorPan(const Timeline* t) { return stripViews[t].pan; }
void W3dStripEditorSetPan(Timeline* t, bool pan) { stripViews[t].pan = pan; }

bool W3dStripEditorPanAt(const Timeline* t, int x, int y) {
    if (W3dStripEditorPan(t)) return true;
    std::vector<W3dStripRow> rows;
    size_t hit = 0;
    int side = 0;
    if (!Hit(t, x, y, rows, hit, &side)) return !t->PlayheadIn(x, y);
    return !rows[hit].object->select;
}

void W3dStripEditorZoom(Timeline* t, float factor, float localY) {
    if (t->rowH < 1 || !(factor > 0.0f)) return;
    const float anchor = (std::max)(0.0f, localY - t->stripY);
    const float row = (anchor - t->PosY) / t->rowH;
    W3dStripEditorSetHeight(t, W3dStripEditorHeight(t) * factor);
    W3dStripEditorLayout(t);
    t->PosY = (int)floorf(anchor - row * t->rowH + 0.5f);
    W3dStripEditorScroll(t, 0);
    g_redraw = true;
}

bool W3dStripEditorScroll(Timeline* t, int delta) {
    const int origin = OriginChannel(t);
    const int bottom = (std::min)(0, StripBodyBottom(t) - t->stripY - origin * t->rowH);
    const int top = (kMaxStripChannel - origin) * t->rowH;
    t->PosY = (std::min)(top, (std::max)(bottom, t->PosY + delta));
    return true;
}

bool W3dStripEditorShowsSnapGuide(const Timeline* t, int frame) {
    return drag.timeline == t && drag.snapGuide != kNoSnapGuide && drag.snapGuide == frame && !NumInputActive();
}

static bool StripStartLess(const W3dStripRow& a, const W3dStripRow& b) {
    return W3dStripPrecedes(a.strip, b.strip);
}

void W3dStripEditorDraw(Timeline* t) {
    const bool previousAudioMode = W3dSetEditorAudioAsync(true);
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    // Paint the later strip over the early strip so the overlap can be edited.
    std::stable_sort(rows.begin(), rows.end(), StripStartLess);
    const int top = OriginChannel(t);
    const int bottom = StripBodyBottom(t);
    const bool compact = t->rowH < LetterHeightGS + 14 * GlobalScale;
    const StripViewSettings& view = stripViews[t];
    const int textPad = 4 * GlobalScale;
#ifdef W3D_SYMBIAN
    extern GLshort mouseX, mouseY;
    const int mx = mouseX, my = mouseY;
#elif SDL_MAJOR_VERSION == 3
    float mx, my;
    SDL_GetMouseState(&mx, &my);
#else
    int mx, my;
    SDL_GetMouseState(&mx, &my);
#endif
    const int pointerX = (int)mx - t->x, pointerY = (int)my - t->y;
    float activeOpacity = 1.0f;
    StripOutline activeOutline;
    const float* activeTint = NULL;
    const int first = (std::max)(1, ChannelAt(t, t->y + bottom - 1, top));
    const int last = (std::min)(kMaxStripChannel, ChannelAt(t, t->y + t->stripY, top));
    for (int channel = first; channel <= last; ++channel) {
        const int y = RowY(t, channel, top);
        if (y + t->rowH <= t->stripY || y >= bottom) continue;
        const int a = (std::max)(y, t->stripY), b = (std::min)(y+t->rowH,bottom);
        if (t->panelW > 0) {
            SetColorID(ColorID::headerColor);
            Box(0,a,t->panelW,b - (y + t->rowH <= bottom ? 1 : 0));
            char name[48];
            snprintf(name,sizeof name,"%s %d", T("Channel"), channel);
            const int labelY = y + (t->rowH - LetterHeightGS) / 2;
            if (labelY >= t->stripY && labelY + LetterHeightGS <= b)
                Label(name, 5 * GlobalScale, labelY, t->panelW - 8 * GlobalScale);
        }
        if (y + t->rowH <= bottom) {
            SetColorID(ColorID::grayLine);
            Box(t->panelW,b-1,t->width,b);
        }
    }
    if (W3dStripEditorShowsSnapGuide(t, drag.snapGuide)) {
        const int x = (int)t->FrameToX((float)drag.snapGuide);
        if (x >= t->panelW && x < t->width && bottom > t->stripY) {
            gfx::Color4f(1.0f, 0.88f, 0.18f, 1.0f);
            Box(x, t->stripY, (std::min)(x + GlobalScale, t->width), bottom);
        }
    }

    int oldClip[4], vp[4];
    gfx::GetScissor(oldClip); gfx::GetViewport(vp);
    const int clipBottom = (std::max)(oldClip[1], vp[1] + vp[3] - bottom);
    const int clipTop = (std::min)(oldClip[1] + oldClip[3], vp[1] + vp[3] - t->stripY);
    gfx::Scissor(oldClip[0], clipBottom, oldClip[2], (std::max)(0, clipTop - clipBottom));
    std::set<std::pair<int, int> > starts;
    for (size_t i = 0; i < rows.size(); ++i)
        starts.insert(std::make_pair(rows[i].strip.channel, rows[i].strip.start));
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        const W3dStrip& s = row.strip;
        const StripBounds bounds = Bounds(t, row, top, false);
        const int a = bounds.start, b = bounds.end;
        const int xl = bounds.left, xr = bounds.right, y = bounds.rowY, ya = bounds.top, yb = bounds.bottom;
        if (xr <= xl || yb <= t->stripY || ya >= bottom) continue;
        const ObjectType type = row.object->getType();
        const W3dVideoColor role = type == ObjectType::video2d ? VideoColorClip :
                                  type == ObjectType::sound ? VideoColorAudio :
                                  type == ObjectType::image2d ? VideoColorImage : VideoColorObject;
        const float* tint = W3dThemeVideoColor(role);
        const float* base = ColorList[ColorID::gray];
        const bool selected = row.object->select;
        const bool active = selected && row.object == ActiveObj;
        const float opacity = s.hidden ? 0.42f : 1.0f;
        const float weight = (active ? 0.86f : selected ? 0.69f : 0.44f) * tint[3];
        const float fill[] = {base[0] + (tint[0]-base[0])*weight, base[1] + (tint[1]-base[1])*weight,
                              base[2] + (tint[2]-base[2])*weight, opacity};
        if (s.hidden) { gfx::Enable(gfx::Blend); gfx::BlendAlpha(); }
        gfx::Color4fv(fill);
        Box(xl,ya,xr,yb);
        if (s.hidden) gfx::Disable(gfx::Blend);
        const int mediaLeft = xl + 1, mediaRight = xr - 1;
#ifdef W3D_SYMBIAN
        const int imageY = (view.hideNames || compact) ? ya + 1 : (std::max)(ya, y + LetterHeightGS + 6 * GlobalScale);
#else
        const int imageY = view.hideNames ? ya + 1 : (std::max)(ya, y + LetterHeightGS + 6 * GlobalScale);
#endif
        const int imageBottom = yb - 1;
        if (imageBottom > imageY && mediaRight > mediaLeft && view.thumbnails &&
            (type == ObjectType::video2d || type == ObjectType::image2d)) {
            StripVisualPreview(t, row, bounds, imageY, imageBottom,
#ifdef W3D_SYMBIAN
                               compact && !view.hideNames ? opacity * 0.65f : opacity
#else
                               opacity
#endif
                               );
        } else if (type == ObjectType::sound && view.wave && imageBottom > imageY && mediaRight > mediaLeft) {
            Sound* sound = static_cast<Sound*>(row.object);
            const float duration = sound->DurationFile();
            if (duration > 0.0f) {
                const float u0 = ((mediaLeft-a) / (std::max)(0.01f,t->pxPerFrame) + s.source) / (duration * TimelineFPS());
                const float u1 = ((mediaRight-a) / (std::max)(0.01f,t->pxPerFrame) + s.source) / (duration * TimelineFPS());
                Thumbnail(W3dSoundWave(sound->file),mediaLeft,imageY,mediaRight,imageBottom,(std::min)(1.0f,u0),(std::min)(1.0f,u1),opacity);
            }
        }
        const int textLeft = xl + textPad + bounds.leftGrip;
        const int textRight = xr - textPad - bounds.rightGrip;
        const int textY = y + (compact ? (t->rowH - LetterHeightGS) / 2 : (active ? 3 : 2) * GlobalScale);
        if (!view.hideNames && textY >= ya && textY + LetterHeightGS <= yb) {
            const float luminance = fill[0] * 0.2126f + fill[1] * 0.7152f + fill[2] * 0.0722f;
            const float contrast = luminance >= 0.46f ? 0.04f : 0.97f;
            const float ink[] = {contrast, contrast, contrast, s.hidden ? 0.68f : 1.0f};
            Label(row.object->name, textLeft, textY, textRight - textLeft, ink);
        }
        const StripOutline outline = {xl, ya, xr, yb, a == xl, b == xr && !starts.count(std::make_pair(s.channel, s.end))};
        if (active) { activeOutline = outline; activeTint = tint; activeOpacity = opacity; }
        else {
            const float border[] = {tint[0], tint[1], tint[2], tint[3] * opacity};
            outline.Draw(selected ? GlobalScale : 1, border);
        }
    }
    if (activeTint) {
        const float bright[] = {0.22f + activeTint[0] * 0.78f, 0.22f + activeTint[1] * 0.78f,
                                0.22f + activeTint[2] * 0.78f, activeTint[3] * (0.33f + 0.67f * activeOpacity)};
        activeOutline.Draw(2 * GlobalScale, bright);
    }
    // The strip painted on top must leave the crossfade controls and both trims available.
    if (!compact) for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStrip& s = rows[i].strip;
        const StripBounds b = Bounds(t, rows[i], top, false);
        if (b.right <= b.left || b.bottom <= t->stripY || b.top >= bottom) continue;
        const W3dStripRow* other = FindFade(rows, rows[i]);
        if (!other) continue;
        const int end = (std::min)(b.right, (int)t->FrameToX((float)other->strip.end));
        if (end <= b.left) continue;
        const float mid = (b.top + b.bottom) * 0.5f;
        const float xf = t->FrameToX(s.start + (other->strip.end - s.start) * s.fade);
        const float pivot = (std::max)((float)b.left, (std::min)((float)end, xf));
        gfx::Enable(gfx::Blend); gfx::BlendAlpha();
        gfx::Color4f(1, 0.94f, 0.75f, (s.hidden || other->strip.hidden) ? 0.42f : 1.0f);
        Line((float)b.left, (float)b.top, pivot, mid); Line(pivot, mid, (float)end, (float)b.bottom);
        Line((float)b.left, (float)b.bottom, pivot, mid); Line(pivot, mid, (float)end, (float)b.top);
        gfx::Disable(gfx::Blend);
    }
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        const StripBounds b = Bounds(t, row, top, false);
        if ((!b.leftGrip && !b.rightGrip) || b.bottom <= t->stripY || b.top >= bottom) continue;
        const bool editing = drag.timeline == t;
        const bool grabbed = editing && !drag.strips.empty() && drag.strips.front().object == row.object;
        const bool hovered = !editing && pointerX >= b.left && pointerX < b.right &&
                             pointerY >= b.top && pointerY < b.bottom && view.hoverStrip == row.object->serial;
        const int side = grabbed ? drag.part : hovered ? view.hoverSide : 0;
        const TrimHandleState state = grabbed ? TrimDragging : TrimHover;
        const float opacity = row.strip.hidden ? 0.42f : 1.0f;
        if (b.leftGrip) StripTrimHandle(b.left, b.top, b.bottom, true, side == TrimIn ? state : TrimIdle, opacity);
        if (b.rightGrip) StripTrimHandle(b.right, b.top, b.bottom, false, side == TrimOut ? state : TrimIdle, opacity);
    }
    if (W3dStripEditorMoving(t) && bottom > t->stripY && t->width > t->panelW) {
        const int thickness = (std::max)(1, GlobalScale);
        if (drag.axis == StripAxisX) {
            const int center = RowY(t, drag.startChannel, top) + t->rowH / 2;
            const int guideY = (std::max)(t->stripY, (std::min)(bottom - thickness, center));
            gfx::Color4fv(W3dColors[W3dColor_ColorTransformX]);
            Box(t->panelW, guideY, t->width, (std::min)(bottom, guideY + thickness));
        } else if (drag.axis == StripAxisY) {
            int guideX = drag.x0 - t->x;
            if (guideX < t->panelW || guideX >= t->width)
                guideX = (int)t->FrameToX((float)drag.strips.back().before.start);
            guideX = (std::max)(t->panelW, (std::min)(t->width - thickness, guideX));
            gfx::Color4fv(W3dColors[W3dColor_ColorTransformY]);
            Box(guideX, t->stripY, (std::min)(t->width, guideX + thickness), bottom);
        }
    }
    if (t->panelW > 0 && bottom > t->stripY) {
        if (t->panelResize) gfx::Color4f(0.45f, 0.80f, 0.45f, 1);
        else if (t->panelBorderHover) gfx::Color4f(0.90f, 0.90f, 0.90f, 1);
        else gfx::Color4f(0.38f, 0.39f, 0.42f, 1);
        Box(t->panelW - (t->panelBorderHover || t->panelResize ? 2 * GlobalScale : 1), t->stripY,
            t->panelW, bottom);
    }
    gfx::Scissor(oldClip[0], oldClip[1], oldClip[2], oldClip[3]);
    const int laneEnd = t->height - TimelineToolbarHeight(t);
    if (bottom >= t->stripY && t->width > t->panelW) {
        SetColorID(ColorID::gray);
        Box(t->panelW, bottom, t->width, laneEnd);
        std::vector<int> cached;
        W3dStripPreviewCachedFrames(cached);
        const float* color = W3dThemeVideoColor(VideoColorCache);
        gfx::Enable(gfx::Blend); gfx::BlendAlpha();
        gfx::Color4f(color[0], color[1], color[2], color[3]);
        for (size_t i = 0; i < cached.size();) {
            const int start = cached[i++];
            int end = start + 1;
            while (i < cached.size() && cached[i] == end) { ++i; ++end; }
            const float left = t->FrameToX((float)start), right = t->FrameToX((float)end);
            if (right <= t->panelW || left >= t->width) continue;
            const int x0 = (std::max)(t->panelW, (int)left);
            const int x1 = (std::min)(t->width, (std::max)(x0 + 1, (int)right));
            Box(x0, bottom + GlobalScale, x1, laneEnd);
        }
        gfx::Disable(gfx::Blend);
    }
    W3dSetEditorAudioAsync(previousAudioMode);
}

void W3dStripEditorDeselect() { Pick(NULL); }

void W3dStripEditorBox(Timeline* t, int x0, int y0, int x1, int y1, bool touch, bool add) {
    if (!add) Pick(NULL);
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    const int top = OriginChannel(t);
    const int bottom = StripBodyBottom(t);
    x0 = (std::max)(t->panelW, x0 - t->x);
    x1 = (std::min)(t->width, x1 - t->x);
    y0 = (std::max)(t->stripY, y0 - t->y);
    y1 = (std::min)(bottom, y1 - t->y);
    if (x0 > x1 || y0 > y1) return;
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        const int a = (int)t->FrameToX((float)row.strip.start);
        const int b = (int)t->FrameToX((float)row.strip.end);
        const int y = RowY(t, row.strip.channel, top) + 2;
        const int endY = y + t->rowH - 4;
        const bool hit = touch ? a <= x1 && b >= x0 && y <= y1 && endY >= y0
                               : a >= x0 && b <= x1 && y >= y0 && endY <= y1;
        if (hit) {
            row.object->Select();
            Pick(row.object);
        }
    }
}

bool W3dStripEditorPress(Timeline* t, int x, int y) {
    if (drag.timeline == t && drag.modal) return W3dStripEditorRelease(t, false);
    if (t->PanelInBorder(x - t->x, y - t->y)) return false;
    if (y < t->y + t->stripY || y >= t->y + StripBodyBottom(t)) return false;
    std::vector<W3dStripRow> rows;
    size_t hit = 0;
    int side = 0;
    if (!Hit(t, x, y, rows, hit, &side)) return x < t->x + t->panelW;
    const W3dStripRow& row = rows[hit];
    const bool wasSelected = row.object->select;
    Pick(row.object, LShiftPressed);
    if (!wasSelected || !row.object->select) {
        g_redraw = true;
        return true;
    }
    drag.timeline = t;
    drag.startChannel = row.strip.channel;
    drag.part = side ? side : MoveStrip;
    drag.Anchor(x, y);
    drag.modal = false;
    if (side == Fade) drag.fadeOther = FindFade(rows, row)->strip;
    if (drag.part == MoveStrip) drag.strips = Selected(rows);
    else drag.strips.push_back(StripSnapshot(row));
    g_redraw = true;
    return true;
}

static bool ApplyStripMove(const std::vector<W3dStripRow>& obstacles, int frames, int channels) {
    if (frames == drag.frames && channels == drag.channels) return true;
    std::vector<W3dStrip> moved;
    for (size_t i = 0; i < drag.strips.size(); ++i) {
        const StripSnapshot& entry = drag.strips[i];
        W3dStrip next = entry.before;
        const long long start = (long long)next.start + frames;
        const long long end = (long long)next.end + frames;
        const long long animationOffset = (long long)next.animationOffset + frames;
        if (start < -kMaxStripFrame || end > kMaxStripFrame + 1 ||
            animationOffset < -kMaxStripFrame || animationOffset > kMaxStripFrame) return false;
        next.start = (int)start;
        next.end = (int)end;
        next.animationOffset = (int)animationOffset;
        next.channel += channels;
        if (next.channel < 1 || next.channel > kMaxStripChannel || !Fits(entry.object, next, obstacles)) return false;
        moved.push_back(next);
    }
    for (size_t i = 0; i < moved.size(); ++i)
        if (drag.strips[i].had || frames || channels || W3dStripOf(drag.strips[i].object))
            W3dSetStrip(drag.strips[i].object, &moved[i]);
    if (channels != drag.channels) RevealChannel(drag.timeline, drag.startChannel + channels);
    drag.frames = frames;
    drag.channels = channels;
    RedrawStrip();
    return true;
}

static void StripMoveObstacles(std::vector<W3dStripRow>& rows) {
    CollectRows(SceneCollection, rows);
    for (size_t i = rows.size(); i-- > 0;)
        if (InEdit(rows[i].object, drag.strips)) rows.erase(rows.begin() + i);
}

static bool StripSelectionLive(Timeline* t) {
    for (size_t i = 0; i < drag.strips.size(); ++i) {
        const StripSnapshot& entry = drag.strips[i];
        if (!Live(entry.object, entry.serial)) {
            W3dStripEditorRelease(t, true);
            return false;
        }
    }
    return true;
}

static bool MoveStripBy(Timeline* t, int frames, int channels) {
    if (!StripSelectionLive(t)) return false;
    if (drag.axis == StripAxisX) channels = 0;
    if (drag.axis == StripAxisY) frames = 0;
    std::vector<W3dStripRow> rows;
    StripMoveObstacles(rows);
    if (!ApplyStripMove(rows, frames, channels)) return false;
    SetSnapGuide(kNoSnapGuide);
    drag.rawFrames = frames;
    drag.Anchor(drag.mouseX, drag.mouseY);
    return true;
}

static bool ValidStripOffset(float frames) {
    return frames >= -2 * kMaxStripFrame && frames <= 2 * kMaxStripFrame &&
           frames == floorf(frames) && (drag.axis != StripAxisY || frames == 0);
}

static bool TrimStripBy(Timeline* t, int frames, bool exact);

bool W3dStripEditorApplyOffset(Timeline* t, float frames) {
    if (!W3dStripEditorEditing(t) || !ValidStripOffset(frames)) return false;
    return drag.part == MoveStrip ? MoveStripBy(t, (int)frames, drag.channels)
                                 : TrimStripBy(t, (int)frames, true);
}

std::string W3dStripEditorTextBar() {
    const std::string axis = drag.axis == StripAxisX ? "  X" : drag.axis == StripAxisY ? "  Y" : "";
    const std::string unit = std::string(" ") + T("frames");
    std::string value;
    if (NumInputActive()) value = TransformUITextNum(unit.c_str());
    else {
        char offset[24];
        snprintf(offset, sizeof offset, "%+d", drag.frames);
        value = offset + unit;
    }
    const char* name = drag.part == TrimIn ? "Trim start" : drag.part == TrimOut ? "Trim end" : "Move";
    return std::string(T(name)) + ": " + value + axis;
}

static void StripSnapGuides(const std::vector<W3dStripRow>& rows, const Object* ignore, std::vector<int>& guides) {
    guides.push_back(CurrentFrame);
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].object == ignore) continue;
        guides.push_back(rows[i].strip.start);
        guides.push_back(rows[i].strip.end);
    }
}

static W3dStrip TrimmedStrip(const StripSnapshot& entry, int part, int delta,
                            const std::vector<W3dStripRow>& rows) {
    W3dStrip next = entry.before;
    const bool left = part == TrimIn;
    const int edge = left ? next.start : next.end;
    const int requested = (int)(std::max)((long long)-kMaxStripFrame,
        (std::min)((long long)kMaxStripFrame + 1, (long long)edge + delta));
    delta = LimitTrim(entry.object, next, left, requested, rows) - edge;
    if (part == TrimIn) {
        int change = (std::min)(delta, next.end - next.start - 1);
        if (W3dStripIsImagePlane(entry.object) || entry.object->getType() == ObjectType::sound)
            change = (std::max)(-next.source, change);
        next.start += change;
        next.source = (std::max)(0, next.source + change);
    } else {
        next.end = (std::max)(next.start + 1, next.end + delta);
    }
    return next;
}

static bool ApplyStripTrim(Timeline* t, const std::vector<W3dStripRow>& rows, int delta, bool exact, int guide) {
    const StripSnapshot& entry = drag.strips.front();
    const W3dStrip next = TrimmedStrip(entry, drag.part, delta, rows);
    const bool left = drag.part == TrimIn;
    const int edge = left ? next.start : next.end;
    const int applied = edge - (left ? entry.before.start : entry.before.end);
    if ((exact && applied != delta) || !Fits(entry.object, next, rows)) return false;
    W3dSetStrip(entry.object, &next);
    drag.frames = applied;
    drag.rawFrames = applied;
    SetSnapGuide(guide);
    const float x = t->FrameToX((float)edge);
    if (x < t->panelW || x >= t->width)
        t->PanFrames(edge - t->XToFrame((float)t->CenterTimeline()));
    drag.Anchor(drag.mouseX, drag.mouseY);
    RedrawStrip();
    return true;
}

static bool TrimStripBy(Timeline* t, int frames, bool exact) {
    if (!StripSelectionLive(t)) return false;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    return ApplyStripTrim(t, rows, frames, exact, kNoSnapGuide);
}

static bool MoveWithSnap(Timeline* t, const std::vector<W3dStripRow>& rows, double floatDelta, int channels) {
    const int delta = (int)floor(floatDelta + 0.5);
    const float px = (std::max)(0.01f, t->pxPerFrame);
    if (drag.axis != StripAxisY && (LCtrlPressed || W3dStripEditorSnap(t)) && floatDelta != 0.0) {
        std::vector<int> guides;
        StripSnapGuides(rows, NULL, guides);
        int snappedOffset = delta;
        int targetFrame = kNoSnapGuide;
        float closest = 8.0f * GlobalScale + 0.001f;
        for (size_t i = 0; i < drag.strips.size(); ++i) {
            const W3dStrip& strip = drag.strips[i].before;
            const int edges[] = {strip.start, strip.end};
            for (int e = 0; e < 2; ++e) for (size_t g = 0; g < guides.size(); ++g) {
                const int offset = guides[g] - edges[e];
                const float distance = (float)fabs((offset - floatDelta) * px);
                if (distance < closest) {
                    closest = distance;
                    snappedOffset = offset;
                    targetFrame = guides[g];
                }
            }
        }
        if (targetFrame != kNoSnapGuide && ApplyStripMove(rows, snappedOffset, channels)) {
            SetSnapGuide(targetFrame);
            drag.rawFrames = floatDelta;
            return true;
        }
    }
    SetSnapGuide(kNoSnapGuide);
    if (!ApplyStripMove(rows, delta, channels)) return false;
    drag.rawFrames = floatDelta;
    return true;
}

void W3dStripEditorRefreshSnap() {
    Timeline* t = drag.timeline;
    if (!t || NumInputActive()) return;
    if (drag.part == TrimIn || drag.part == TrimOut) {
        W3dStripEditorMotion(t, drag.mouseX, drag.mouseY);
    } else if (drag.part == MoveStrip && StripSelectionLive(t)) {
        std::vector<W3dStripRow> rows;
        StripMoveObstacles(rows);
        MoveWithSnap(t, rows, drag.rawFrames, drag.channels);
    }
}

void W3dStripEditorSetSnap(Timeline* t, bool snap) {
    if (stripViews[t].snap == snap) return;
    stripViews[t].snap = snap;
    g_redraw = true;
    if (drag.timeline == t) W3dStripEditorRefreshSnap();
}

void W3dStripEditorTouchAnchor(Timeline* t, int x, int y) {
    if (!W3dStripEditorMoving(t) || !drag.modal) return;
    drag.Anchor(x, y);
    drag.touchDrag = true;
}

bool W3dStripEditorMotion(Timeline* t, int x, int y) {
    if (drag.timeline != t) {
        StripViewSettings& view = stripViews[t];
        std::vector<W3dStripRow> rows;
        size_t hit = 0;
        unsigned serial = 0;
        int side = 0;
        if (Hit(t, x, y, rows, hit, &side)) serial = rows[hit].object->serial;
        if (view.hoverSide != side || view.hoverStrip != serial) {
            view.hoverSide = side;
            view.hoverStrip = serial;
            g_redraw = true;
        }
        return false;
    }
    if (drag.modal && (g_cursorIsFinger ? !drag.touchDrag || !leftMouseDown : t->OnBar(x, y) || t->OnToolbar(x, y)))
        return true;
    if (W3dStripEditorEditing(t) && NumInputActive()) return true;
    drag.mouseX = x; drag.mouseY = y;
    if (!StripSelectionLive(t)) return false;
    const StripSnapshot& entry = drag.strips.front();
    const bool verticalOnly = drag.part == MoveStrip && drag.axis == StripAxisY;
    const float px = (std::max)(0.01f, t->pxPerFrame);
    const double floatDelta = drag.baseFrames + (x - drag.x0) / (double)px;
    std::vector<W3dStripRow> rows;
    if (drag.part == MoveStrip) {
        StripMoveObstacles(rows);
        int low = drag.startChannel, high = drag.startChannel;
        for (size_t i = 0; i < drag.strips.size(); ++i) {
            low = (std::min)(low, drag.strips[i].before.channel);
            high = (std::max)(high, drag.strips[i].before.channel);
        }
        const int offset = drag.baseChannels + (int)floorf((drag.y0 - y) / (float)t->rowH + 0.5f);
        const int channels = drag.axis == StripAxisX ? 0 :
            (std::max)(1 - low, (std::min)(kMaxStripChannel - high, offset));
        MoveWithSnap(t, rows, verticalOnly ? 0.0 : floatDelta, channels);
        return true;
    }
    CollectRows(SceneCollection, rows);
    const int delta = (int)floor(floatDelta + 0.5);
    if (!entry.had && !delta) return true;
    W3dStrip next = entry.before;
    int guide = kNoSnapGuide;
    if (drag.part == TrimIn || drag.part == TrimOut) {
        next = TrimmedStrip(entry, drag.part, delta, rows);
        if ((LCtrlPressed || W3dStripEditorSnap(t)) && floatDelta != 0.0) {
            const bool trimIn = drag.part == TrimIn;
            const int edge = trimIn ? entry.before.start : entry.before.end;
            std::vector<int> guides;
            StripSnapGuides(rows, entry.object, guides);
            float closest = 8.0f * GlobalScale + 0.001f;
            for (size_t i = 0; i < guides.size(); ++i) {
                const int offset = guides[i] - edge;
                const float distance = (float)fabs((offset - floatDelta) * t->pxPerFrame);
                if (distance >= closest) continue;
                const W3dStrip candidate = TrimmedStrip(entry, drag.part, offset, rows);
                if ((trimIn ? candidate.start : candidate.end) != guides[i] || !Fits(entry.object, candidate, rows)) continue;
                next = candidate;
                closest = distance;
                guide = guides[i];
            }
        }
    } else {
        const float start = t->FrameToX((float)next.start);
        const float span = (drag.fadeOther.end - next.start) * t->pxPerFrame;
        next.fade = (std::max)(0.05f, (std::min)(0.95f, (x - t->x - start) / span));
    }
    SetSnapGuide(guide);
    if (Fits(entry.object, next, rows)) {
        W3dSetStrip(entry.object, &next);
        if (drag.part == TrimIn || drag.part == TrimOut) {
            drag.frames = drag.part == TrimIn ? next.start - entry.before.start : next.end - entry.before.end;
            drag.rawFrames = drag.frames;
        }
        RedrawStrip();
    }
    return true;
}

bool W3dStripEditorRelease(Timeline* t, bool cancel) {
    if (drag.timeline != t) return false;
    if (W3dStripEditorEditing(t)) {
        if (!cancel && (!NumInputBuffer().empty() || NumInputNegated())) {
            float frames;
            if (!NumInputValue(frames)) return true;
            if (!ValidStripOffset(frames)) {
                Notify(T(drag.axis == StripAxisY ? "Unlock X to enter a frame offset" : "Enter a whole number of frames"), true);
                return true;
            }
            if (!W3dStripEditorApplyOffset(t, frames)) {
                if (W3dStripEditorEditing(t)) Notify(T("Cannot move clips to this position"), true);
                return true;
            }
        }
        NumInputReset();
    }
    if (!drag.originals.empty()) {
        if (!cancel) DeselectAll();
        for (size_t i = 0; i < drag.strips.size(); ++i) {
            const StripSnapshot& entry = drag.strips[i];
            if (!Live(entry.object, entry.serial)) continue;
            if (cancel) DiscardStripCopy(entry.object);
            else SelectStripCopyTree(entry.object);
        }
        if (!cancel) UndoCaptureCreation(true);
        SelectSnapshots(cancel ? drag.originals : drag.strips);
    } else {
        if (!cancel) UndoGroupStart();
        for (size_t i = 0; i < drag.strips.size(); ++i) {
            const StripSnapshot& entry = drag.strips[i];
            if (!Live(entry.object, entry.serial)) continue;
            const W3dStrip* now = W3dStripOf(entry.object);
            const bool same = now && SameStrip(*now, entry.before);
            if (cancel || (same && !entry.had)) W3dSetStrip(entry.object, entry.had ? &entry.before : NULL);
            else if (now && !same) RecordStrip(entry.object, entry.had ? &entry.before : NULL);
        }
        if (!cancel) UndoGroupEnd();
    }
    if (cancel && drag.part == MoveStrip) RevealChannel(t, drag.startChannel);
    drag = StripMouseEdit();
    W3dStripEditorMotion(t, lastMouseX, lastMouseY);
    RedrawStrip();
    return true;
}

bool W3dStripEditorMouseUp(Timeline* t) {
    if (drag.timeline != t) return false;
    drag.touchDrag = false;
    if (drag.modal) return false;
    if (W3dStripEditorMoving(t) && (NumInputActive() || (g_lastDownTouch && (drag.frames || drag.channels)))) {
        drag.modal = true;
        drag.Anchor(drag.mouseX, drag.mouseY);
        return true;
    }
    return W3dStripEditorRelease(t, false);
}

static bool EarlierStrip(const W3dStripRow& a, const W3dStripRow& b) {
    if (a.strip.start != b.strip.start) return W3dStripPrecedes(a.strip, b.strip);
    if (a.strip.end != b.strip.end) return a.strip.end < b.strip.end;
    return a.object->serial < b.object->serial;
}

static double StripDistance(const W3dStripRow& row, double frame) {
    return (std::max)(0.0, (std::max)(row.strip.start - frame, frame - row.strip.end));
}

static void RevealStrip(Timeline* t, const W3dStripRow& row) {
    const float left = t->FrameToX((float)row.strip.start);
    const float right = t->FrameToX((float)row.strip.end);
    const int pad = 6 * GlobalScale;
    if (right <= t->panelW + pad || left >= t->width - pad)
        t->PanFrames(row.strip.start - t->XToFrame((float)(t->panelW + pad)));
    RevealChannel(t, row.strip.channel);
}

static void NavigateStrips(Timeline* t, int dx, int dy, bool extend) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    const W3dStripRow* active = NULL;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].object == ActiveObj && ActiveObj->select) { active = &rows[i]; break; }
    const double frame = active ? (active->strip.start + (double)active->strip.end) * 0.5 : CurrentFrame;
    int bestChannel = INT_MAX;
    double bestDistance = 0.0, bestCenter = 0.0;
    const W3dStripRow* best = NULL;
    for (size_t i = 0; i < rows.size(); ++i) {
        const W3dStripRow& row = rows[i];
        if (active && dx) {
            if (row.strip.channel != active->strip.channel ||
                !(dx > 0 ? EarlierStrip(*active, row) : EarlierStrip(row, *active))) continue;
            if (!best || (dx > 0 ? EarlierStrip(row, *best) : EarlierStrip(*best, row))) best = &row;
            continue;
        }
        const int channel = active ? (active->strip.channel - row.strip.channel) * dy : 0;
        if ((active && channel <= 0) || channel > bestChannel) continue;
        const double distance = StripDistance(row, frame);
        const double center = fabs((row.strip.start + (double)row.strip.end) * 0.5 - frame);
        if (!best || channel < bestChannel || distance < bestDistance ||
            (distance == bestDistance && (center < bestCenter ||
             (center == bestCenter && EarlierStrip(row, *best))))) {
            best = &row;
            bestChannel = channel;
            bestDistance = distance;
            bestCenter = center;
        }
    }
    if (!best) return;
    if (!extend) DeselectAll();
    SetPickedStrip(best->object);
    RevealStrip(t, *best);
    g_redraw = true;
}

static void DirectionalSnapCandidates(const std::vector<int>& guides, int edge, int direction,
                                      std::vector<std::pair<int, int> >& candidates) {
    for (size_t i = 0; i < guides.size(); ++i) {
        const int distance = (guides[i] - edge) * direction;
        if (distance > 0) candidates.push_back(std::make_pair(distance, guides[i]));
    }
}

static void MoveStripWithArrows(Timeline* t, int dx, int dy, bool jumpToSnap) {
    if (drag.axis == StripAxisX) dy = 0;
    if (drag.axis == StripAxisY) dx = 0;
    if ((!dx && !dy) || !StripSelectionLive(t)) return;
    std::vector<W3dStripRow> rows;
    StripMoveObstacles(rows);
    if (dy) {
        // Saltar canales ocupados sin superponer clips incompatibles.
        const int direction = dy > 0 ? -1 : 1;
        int remaining = abs(dy);
        for (int channel = drag.startChannel + drag.channels + direction;
             channel >= 1 && channel <= kMaxStripChannel; channel += direction) {
            if (ApplyStripMove(rows, drag.frames, channel - drag.startChannel) && --remaining == 0) break;
        }
    }
    if (dx && jumpToSnap) {
        // Pencil/Shift jumps directly to the closest valid alignment of any
        // selected edge in the requested direction, independent of zoom.
        const int direction = dx > 0 ? 1 : -1;
        std::vector<int> guides;
        StripSnapGuides(rows, NULL, guides);
        std::vector<std::pair<int, int> > candidates;
        for (size_t i = 0; i < drag.strips.size(); ++i) {
            const W3dStrip& before = drag.strips[i].before;
            DirectionalSnapCandidates(guides, before.start + drag.frames, direction, candidates);
            DirectionalSnapCandidates(guides, before.end + drag.frames, direction, candidates);
        }
        std::sort(candidates.begin(), candidates.end());
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (ApplyStripMove(rows, drag.frames + direction * candidates[i].first, drag.channels)) {
                drag.rawFrames = drag.frames;
                SetSnapGuide(candidates[i].second);
                break;
            }
        }
    } else if (dx) {
        const int direction = dx > 0 ? 1 : -1;
        // When a large repeated step hits an obstacle, keep the valid
        // remainder of the step available instead of stopping short.
        for (int step = dx; step; step -= direction) {
            if (MoveWithSnap(t, rows, drag.rawFrames + step, drag.channels)) break;
        }
    }
    if (dx) {
        const StripSnapshot* reference = &drag.strips.front();
        for (size_t i = 0; i < drag.strips.size(); ++i)
            if (drag.strips[i].object == ActiveObj) { reference = &drag.strips[i]; break; }
        const W3dStrip* current = W3dStripOf(reference->object);
        if (current) RevealStrip(t, W3dStripRow(reference->object, *current));
    }
    drag.Anchor(drag.mouseX, drag.mouseY);
}

static void TrimStripWithArrows(Timeline* t, int dx, bool jumpToSnap) {
    if (!dx || !StripSelectionLive(t)) return;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    if (!jumpToSnap) {
        ApplyStripTrim(t, rows, drag.frames + dx, false, kNoSnapGuide);
        return;
    }
    const StripSnapshot& entry = drag.strips.front();
    const int direction = dx > 0 ? 1 : -1;
    const int before = drag.part == TrimIn ? entry.before.start : entry.before.end;
    std::vector<int> guides;
    StripSnapGuides(rows, entry.object, guides);
    std::vector<std::pair<int, int> > candidates;
    DirectionalSnapCandidates(guides, before + drag.frames, direction, candidates);
    std::sort(candidates.begin(), candidates.end());
    for (size_t i = 0; i < candidates.size(); ++i) {
        if (ApplyStripTrim(t, rows, candidates[i].second - before, true, candidates[i].second))
            break;
    }
}

bool W3dStripEditorArrow(Timeline* t, int dx, int dy, W3dStripArrowMode mode, bool extend) {
    if (!t || t->mode != W3D_TIMELINE_VIDEO) return false;
    switch (mode) {
        case StripArrowPan:
            if (dx) t->PanFrames(dx * 16.0f * GlobalScale / (std::max)(0.01f, t->pxPerFrame));
            if (dy) W3dStripEditorScroll(t, -dy * (std::max)(1, t->rowH / 3));
            break;
        case StripArrowZoom:
            if (dx) t->ZoomBy(dx > 0 ? 1.10f : 1.0f / 1.10f, t->CenterTimeline());
            if (dy) W3dStripEditorZoom(t, dy < 0 ? 1.10f : 1.0f / 1.10f,
                                     (t->stripY + StripBodyBottom(t)) * 0.5f);
            break;
        case StripArrowFrames:
            if (dx || dy) t->StepFrame(dx ? dx : -dy);
            break;
        case StripArrowSelect:
            if (W3dStripEditorMoving(t)) MoveStripWithArrows(t, dx, dy, extend);
            else if (W3dStripEditorEditing(t)) TrimStripWithArrows(t, dx, extend);
            else if (drag.timeline != t) NavigateStrips(t, dx, dy, extend);
            break;
    }
    g_redraw = true;
    return true;
}

namespace {
template<class Visitor>
void VisitStripKeys(const std::vector<W3dStripRow>& rows, Visitor& visit) {
    std::map<const Object*, const W3dStrip*> strips;
    for (size_t i = 0; i < rows.size(); ++i) strips[rows[i].object] = &rows[i].strip;

    for (size_t i = 0; i < AnimationObjects.size(); ++i) {
        const AnimationObject& animation = AnimationObjects[i];
        int start = INT_MIN, end = INT_MAX;
        bool inStrip = false;
        for (const Object* owner = animation.obj; owner; owner = owner->Parent) {
            std::map<const Object*, const W3dStrip*>::const_iterator clip = strips.find(owner);
            if (clip == strips.end()) continue;
            inStrip = true;
            start = (std::max)(start, clip->second->start);
            end = (std::min)(end, clip->second->end);
        }
        if (!inStrip || start >= end) continue;

        // Invertir el desplazamiento que usa la reproducción para evaluar las curvas del strip.
        const long long offset = -(long long)W3dStripAnimationFrame(animation.obj, 0);
        for (size_t property = 0; property < animation.Properties.size(); ++property) {
            const W3dKeys& keys = animation.Properties[property].keyframes;
            for (size_t k = 0; k < keys.size(); ++k) {
                const long long key = keys.Frame(k) + offset;
                if (key >= start && key < end) visit((int)key);
            }
        }
    }
}

struct AdjacentStripKey {
    int frame, direction, best;
    AdjacentStripKey(int origin, int step) : frame(origin), direction(step), best(origin) {}
    void operator()(int key) {
        if (direction > 0 ? key > frame && (best == frame || key < best)
                          : key < frame && (best == frame || key > best))
            best = key;
    }
};

struct AppendStripKey {
    std::vector<int>& frames;
    explicit AppendStripKey(std::vector<int>& out) : frames(out) {}
    void operator()(int frame) { frames.push_back(frame); }
};
} // namespace

int W3dStripEditorAdjacentKeyframe(int frame, int direction) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    AdjacentStripKey visit(frame, direction);
    VisitStripKeys(rows, visit);
    return visit.best;
}

void W3dStripEditorCollectSnapFrames(std::vector<int>& frames) {
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    for (size_t i = 0; i < rows.size(); ++i) {
        frames.push_back(rows[i].strip.start);
        frames.push_back(rows[i].strip.end);
    }
    AppendStripKey visit(frames);
    VisitStripKeys(rows, visit);
}

bool W3dStripEditorKey(Timeline* t, int key, bool ctrl, bool repeat) {
    // Fuera de una edición, el timeline recibe las flechas del teclado de PC y Bluetooth.
    // El keypad integrado de Symbian usa W3dStripEditorArrow directamente.
    if (drag.timeline == t && (key == W3dK_LEFT || key == W3dK_RIGHT || key == W3dK_UP || key == W3dK_DOWN)) {
        const int dx = (key == W3dK_RIGHT) - (key == W3dK_LEFT);
        const int dy = (key == W3dK_DOWN) - (key == W3dK_UP);
        if (W3dStripEditorEditing(t) && NumInputActive()) {
            if (dx < 0) NumInputLeft();
            if (dx > 0) NumInputRight();
            return true;
        }
        return W3dStripEditorArrow(t, dx, dy, LAltPressed ? StripArrowFrames : StripArrowSelect, LShiftPressed);
    }
    if (drag.timeline == t) {
        if (key == W3dK_BACKSPACE && W3dStripEditorEditing(t) && NumInputActive()) return NumInputChar(8);
        if (key == W3dK_ESCAPE || key == W3dK_BACKSPACE) return W3dStripEditorRelease(t, true);
        if (key == W3dK_RETURN || key == W3dK_KP_ENTER) return W3dStripEditorRelease(t, false);
        if (key == W3dK_TAB && !repeat && W3dStripEditorEditing(t)) NumInputBegin();
        if (!ctrl && !repeat && drag.part == MoveStrip && (key == W3dK_X || key == W3dK_Y))
            W3dStripEditorToggleAxis(t, key == W3dK_X ? StripAxisX : StripAxisY);
        return true;
    }
    if (!ctrl && key == W3dK_H) {
        if (!repeat) SetStripsHidden(!LAltPressed, LAltPressed);
        return true;
    }
    if ((!ctrl && key == W3dK_X) || key == W3dK_DELETE || key == W3dK_BACKSPACE) {
        if (!repeat) DeleteSelectedStrip();
        return true;
    }
    if (!ctrl && key == W3dK_3) {
        if (!repeat) W3dStripEditorCut(t);
        return true;
    }
    if (!ctrl && (key == W3dK_4 || key == W3dK_6)) {
        if (!repeat) BeginStripTrim(t, key == W3dK_4 ? TrimIn : TrimOut);
        return true;
    }
    const bool duplicate = key == W3dK_D && ctrl;
    if (!duplicate && key != W3dK_G && key != W3dK_1) return false;
    if (!repeat) BeginStripMove(t, duplicate, t->lastMx, t->lastMy);
    return true;
}

namespace {
bool BeginStripTrim(Timeline* t, int part) {
    if (drag.timeline || TimelineTransformViewport()) return false;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    const W3dStripRow* selected = NULL;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!rows[i].object->select) continue;
        selected = &rows[i];
        if (rows[i].object == ActiveObj) break;
    }
    if (!selected) return false;
    drag.timeline = t;
    drag.part = part;
    drag.strips.push_back(StripSnapshot(*selected));
    drag.startChannel = selected->strip.channel;
    drag.modal = true;
    drag.axis = StripAxisX;
    drag.Anchor(t->lastMx, t->lastMy);
    RevealStrip(t, *selected);
    g_redraw = true;
    return true;
}

bool BeginStripMove(Timeline* t, bool duplicate, int x, int y) {
    if (drag.timeline || TimelineTransformViewport()) return false;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    drag.strips = Selected(rows);
    if (drag.strips.empty()) return false;
    if (duplicate) {
        drag.originals.swap(drag.strips);
        int offset = 0;
        for (;; ++offset) {
            bool fits = true;
            for (size_t i = 0; i < drag.originals.size(); ++i) {
                const StripSnapshot& entry = drag.originals[i];
                W3dStrip next = entry.before;
                next.channel += offset;
                if (next.channel > kMaxStripChannel) { drag = StripMouseEdit(); return true; }
                // A copy is distinct from its own source even while they share the same start.
                if ((!offset && !W3dStripCanOverlap(entry.object, entry.object)) || !Fits(entry.object, next, rows))
                    fits = false;
            }
            if (fits) break;
        }
        for (size_t i = 0; i < drag.originals.size(); ++i) {
            const StripSnapshot& entry = drag.originals[i];
            // A selected parent already duplicates its subtree. Detached movie audio is independent.
            bool insideCopy = false;
            if (!entry.before.detachedAudio || !entry.before.movieAudio)
                for (const Object* parent = entry.object->Parent; parent; parent = parent->Parent)
                    if (InEdit(parent, drag.originals)) { insideCopy = true; break; }
            if (insideCopy) continue;
            Object* copy = W3dDuplicateStripTree(entry.object);
            if (!copy) {
                drag.timeline = t;
                W3dStripEditorRelease(t, true);
                return true;
            }
            W3dStrip settings = entry.before;
            settings.channel += offset;
            W3dSetStrip(copy, &settings);
            rows.push_back(W3dStripRow(copy, settings));
            drag.strips.push_back(StripSnapshot(rows.back()));
        }
        SelectSnapshots(drag.strips);
    }
    drag.timeline = t;
    drag.part = MoveStrip;
    drag.Anchor(x, y);
    drag.startChannel = drag.strips.back().before.channel;
    for (size_t i = 0; i < drag.strips.size(); ++i)
        if (drag.strips[i].object == ActiveObj) { drag.startChannel = drag.strips[i].before.channel; break; }
    RevealChannel(t, drag.startChannel);
    drag.modal = true;
    g_redraw = true;
    return true;
}

} // namespace

bool W3dStripEditorCut(Timeline* t) {
    if (drag.timeline == t) return false;
    std::vector<W3dStripRow> rows;
    CollectRows(SceneCollection, rows);
    const std::vector<StripSnapshot> selected = Selected(rows);
    std::vector<StripSnapshot> right;
    UndoGroupStart();
    for (size_t i = 0; i < selected.size(); ++i) {
        const StripSnapshot& entry = selected[i];
        if (CurrentFrame <= entry.before.start || CurrentFrame >= entry.before.end) continue;
        Object* copy = W3dDuplicateStripTree(entry.object);
        if (!copy) continue;
        W3dStrip first = entry.before, second = entry.before;
        first.end = CurrentFrame;
        second.start = CurrentFrame;
        second.source += CurrentFrame - entry.before.start;
        second.fadeIn = 0;
        W3dSetStrip(copy, &second);
        EditStrip(entry.object, &first);
        right.push_back(StripSnapshot(W3dStripRow(copy, second)));
    }
    if (!right.empty()) {
        DeselectAll();
        for (size_t i = 0; i < right.size(); ++i) SelectStripCopyTree(right[i].object);
        UndoCaptureCreation(true);
        SelectSnapshots(right);
    }
    UndoGroupSequentialEnd();
    return !right.empty();
}

bool W3dStripEditorMenu(Timeline* t, int x, int y, int menuX, int menuY, bool addOnly, bool keyboard) {
    if (!addOnly && !keyboard && (y < t->y + t->stripY || y >= t->y + StripBodyBottom(t))) return false;
    std::vector<W3dStripRow> rows;
    size_t hit = 0;
    bool onClip = !addOnly && !keyboard && Hit(t, x, y, rows, hit);
    if (!addOnly && rows.empty()) CollectRows(SceneCollection, rows);
    if (keyboard && ActiveObj && ActiveObj->select) {
        for (hit = 0; hit < rows.size() && rows[hit].object != ActiveObj; ++hit) {}
        onClip = hit < rows.size();
    }
    if (onClip) Pick(rows[hit].object);
    if (!stripMenu) { stripMenu = new PopupMenu(); stripMenu->action = MenuAction; }
    if (!stripAddMenu) { stripAddMenu = new PopupMenu(); stripAddMenu->action = MenuAction; }
    if (OpenMenu) OpenMenu->Close();
    stripMenu->Clear();
    stripMenu->title = T(addOnly ? "Add media" : "Video Editing");
    PopupMenu* add = addOnly ? stripMenu : stripAddMenu;
    if (!addOnly) {
        add->Clear();
        stripMenu->Add(T("Add to timeline"), 0, IconType::plus, add);
    }
    add->Add(T("Add video"), AddMovie, IconType::video);
    add->Add(T("Add image"), AddImage, IconType::texture);
    add->Add(T("Adjustment Layer"), AddAdjustment, IconType::modifier);
    add->Add(T("Add audio"), AddSound, IconType::sound);
    if (onClip) {
        stripMenu->Add(T("Move"), GrabStrip, IconType::move)->lineUp = true;
        stripMenu->items.back()->shortcut = "G";
        stripMenu->Add(T("Duplicate"), DuplicateStrip, IconType::copy)->shortcut = "Ctrl+D";
        stripMenu->Add(T("Cut strips at the playhead"), CutStrip, IconType::scissors);
        bool muted = false, audible = false;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (!rows[i].object->select || !HasClipAudio(rows[i].object)) continue;
            if (rows[i].strip.muted) muted = true;
            else audible = true;
        }
        if (audible) stripMenu->Add(T("Mute audio"), MuteAudio, IconType::sound)->lineUp = true;
        if (muted) stripMenu->Add(T("Unmute audio"), UnmuteAudio, IconType::sound)->lineUp = !audible;
        if (CanSeparate(picked)) stripMenu->Add(T("Separate audio"), DetachAudio, IconType::sound);
        const bool hidden = rows[hit].strip.hidden;
        stripMenu->Add(T(hidden ? "Show strip" : "Hide strip"), hidden ? ShowStrip : HideStrip, hidden ? IconType::visible : IconType::hidden)->lineUp = true;
        stripMenu->Add(T("Delete"), RemoveStrip, IconType::trash)->shortcut = "X";
    }
    if (!addOnly) {
        for (size_t i = 0; i < rows.size(); ++i) {
            if (!rows[i].strip.hidden) continue;
            stripMenu->Add(T("Show all strips"), ShowAllStrips, IconType::visible)->shortcut = "Alt+H";
            break;
        }
    }
    menuTimeline = t;
    extern int MenuScreenW, MenuScreenH;
    stripMenu->Open(menuX>=0 ? menuX : x,menuY>=0 ? menuY : y,MenuScreenW,MenuScreenH);
    OpenMenu = stripMenu;
    g_redraw = true;
    return true;
}

void W3dStripEditorForget(Timeline* t) {
    W3dStripEditorRelease(t, true);
    if (menuTimeline == t) menuTimeline = NULL;
    stripViews.erase(t);
}

bool W3dStripCancelPendingEdit() {
    return drag.timeline && W3dStripEditorRelease(drag.timeline, true);
}
