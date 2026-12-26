#include "ViewPorts/TextureSourceMenu.h"
#include "ViewPorts/TextureModifiersPanel.h"
#include "ViewPorts/VideoModifiersPanel.h"
#include "objects/W3dVideoModifiers.h"
#include "animation/Animation.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PopUp/FalloffEditor.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "io/W3dContainer.h"
#include "ViewPorts/LayoutInput.h"
#include "io/ProjectResources.h"
#include "io/TextureModifiers.h"
#include "WhiskUI/objects/Image2D.h"
#include "io/Thumbnails.h"
#include "variables.h"
#include "objects/Textures.h"
#include "objects/PostProcessObj.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropBool.h"
#include "WhiskUI/Propieties/PropButton.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "WhiskUI/Propieties/PropColor.h"
#include "WhiskUI/Propieties/PropFloat.h"
#include "WhiskUI/Propieties/PropLabel.h"
#include "WhiskUI/Propieties/PropList.h"
#include "WhiskUI/draw/rectangle.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include "W3dNotice.h"
#include "w3dGraphics.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>

void PropsOpenMenuUnderButton(PopupMenu* menu, Button* button);
void PropsLayoutDirty();
bool PropsNumberGestureActive(const PropertieBase* row);
extern bool (*g_propFloatLiveText)(PropFloat*);
extern void (*g_propFloatTextFinished)(PropFloat*, bool);

namespace {
enum Parameter { Factor, Brightness, Contrast, Hue, Saturation, Value, Strength, RadiusX, RadiusY,
                 BlurX, BlurY, BlockSize, Position, MixX, MixY, MixScaleX, MixScaleY, MixRotation, CurveX, CurveY, ParameterCount };
const char* const methods[] = {"Sobel", "Prewitt", "Simple"};
const char* const interpolations[] = {"Linear", "Constant", "Ease", "Cardinal", "B-Spline"};
const char* const channels[] = {"Combined", "Red", "Green", "Blue"};
const char* const fits[] = {"Stretch", "Contain", "Cover", "Original Size", "Scale Down"};
PopupMenu* mixTextures = NULL;
std::vector<std::string> mixKeys;
std::string mixLoadOwner;
int mixLoadIndex = -1;
class RampStrip;
class InlineTextureCurve;
class TextureStackList;
}

struct PropsTexModRows {
    GroupPropertie* card;
    const Object* postOwner;
    bool post, media;
    TextureStackList* list;
    PropButton *add, *points, *addPoint, *method, *interpolation, *channel, *mixSource, *blend, *fit;
    PropButtonRow *segmentButtons, *handleButtons;
    PropFloat* params[ParameterCount];
    PropBool *enabled, *axes[3], *blurRepeat, *mixRepeat;
    PropColor* color;
    RampStrip* ramp;
    InlineTextureCurve* graph;
    std::string path;
    Texture* imageTexture;
    int index, point, curveChannel;
    float blockSize;
    TextureModifier draft;
    TextureControlPoint pointDraft;
    W3dFalloff curve;
    TextureModifierStack editBefore;
    bool editLive, editChanged;
    int editPoint;
    int graphIndex;

    explicit PropsTexModRows(bool postColor = false) : postOwner(NULL), post(postColor), media(false), imageTexture(NULL), index(0), point(0), curveChannel(0), blockSize(8),
        editLive(false), editChanged(false), editPoint(0), graphIndex(-1) {
        for (int i = 0; i < ParameterCount; ++i) params[i] = NULL;
    }
    const std::vector<TextureControlPoint>& Stops() const { return draft.points[0]; }
};

namespace {
PropsTexModRows* ActiveRows() { return PropsActive ? PropsActive->texModRows : NULL; }
PropsTexModRows* ColorRows(const Properties& panel) {
    if (panel.activeTab == 4) {
        PropsTexModRows* media = MediaColorRows(panel);
        if (media && media->postOwner) return media;
    }
    return panel.activeTab == 2 ? panel.postColorRows : panel.activeTab == 4 ? panel.texModRows : NULL;
}
PropsTexModRows* ActiveColorRows() { return PropsActive ? ColorRows(*PropsActive) : NULL; }
W3dPostEffect* PostTarget(const PropsTexModRows& rows) {
    if (!rows.postOwner || rows.postOwner != ActiveObj || ActiveObj->getType() != ObjectType::postProcess) return NULL;
    W3dPostOptions& opts = static_cast<PostProcess*>(ActiveObj)->opt;
    if (!opts.on || rows.index != opts.active || rows.index < 0 || rows.index >= (int)opts.effects.size()) return NULL;
    W3dPostEffect& effect = opts.effects[rows.index];
    const int type = rows.draft.type == TextureRGBCurve ? W3dPostColorCurve : W3dPostColorRamp;
    return effect.type == type ? &effect : NULL;
}
Texture* CurrentTexture(PropsTexModRows* rows) {
    if (!rows) return NULL;
    Texture* texture = W3dActiveResourceTexture();
    if (texture && W3dTextureKey(texture) == rows->path) return texture;
    if (!ActiveObj || ActiveObj->getType() != ObjectType::image2d) return NULL;
    const Image2D* image = static_cast<Image2D*>(ActiveObj);
    if (W3dTextureKey(image->texture) != rows->path) return NULL;
    if (rows->imageTexture != W3dLoadedTextureOf(rows->path)) rows->imageTexture = NULL;
    if (!rows->imageTexture) rows->imageTexture = TextureTake(image->texture);
    return rows->imageTexture;
}
const W3dVideoModifier* MediaTarget(const PropsTexModRows& rows) {
    if (!rows.media || !ActiveObj || rows.postOwner != ActiveObj) return NULL;
    const W3dVideoModifierStack& stack = W3dVideoModifiers(ActiveObj);
    if (rows.index < 0 || rows.index >= (int)stack.size()) return NULL;
    return stack[rows.index].type == (rows.draft.type == TextureRGBCurve ? VideoCurve : VideoRamp)
        ? &stack[rows.index] : NULL;
}
bool CanEditColor(PropsTexModRows* rows) {
    if (rows && rows->media) return MediaTarget(*rows) != NULL;
    return rows && (rows->post ? PostTarget(*rows) != NULL : CurrentTexture(rows) != NULL);
}
int SnapshotIndex(const PropsTexModRows& rows) { return rows.post || rows.media ? 0 : rows.index; }
void ReleaseImageTexture(PropsTexModRows& rows) {
    if (rows.imageTexture && rows.imageTexture == W3dLoadedTextureOf(rows.path))
        TextureRelease(rows.imageTexture);
    rows.imageTexture = NULL;
}
bool Commit(PropsTexModRows* rows, const TextureModifierStack& stack, bool undo = true) {
    Texture* texture = CurrentTexture(rows);
    if (!texture) return false;
    if (TexModsSet(texture, stack, undo)) return true;
    Notify(T("Could not update texture"), true);
    return false;
}
void RedrawRows() {
    PropsLayoutDirty();
    if (PropsActive) PropsActive->UpdateTabs();
    g_redraw = true;
}
void BeginPreview(PropsTexModRows& rows) {
    if (!rows.editBefore.empty()) return;
    if (rows.media) {
        const W3dVideoModifier* m = MediaTarget(rows);
        if (!m) return;
        rows.editBefore.push_back(rows.draft);
        static_cast<W3dColorMapping&>(rows.editBefore[0]) = m->mapping;
    } else if (rows.post) {
        W3dPostEffect* effect = PostTarget(rows);
        if (!effect) return;
        rows.editBefore.push_back(rows.draft);
        static_cast<W3dColorMapping&>(rows.editBefore[0]) = effect->mapping;
    } else rows.editBefore = TexModsGet(rows.path);
    rows.editLive = rows.media || rows.post || cfg.liveTextureModifiers;
    rows.editPoint = rows.point;
}
bool SaveDraft(PropsTexModRows& rows, bool preview = false) {
    if (rows.media) {
        if (!MediaTarget(rows)) return false;
        if (preview) { BeginPreview(rows); rows.editChanged = true; }
        return SaveMediaMapping(ActiveObj, rows.index, rows.draft, preview);
    }
    if (rows.post) {
        W3dPostEffect* effect = PostTarget(rows);
        if (!effect) return false;
        if (preview) { BeginPreview(rows); rows.editChanged = true; }
        effect->mapping = rows.draft;
        g_redraw = true;
        return true;
    }
    const TextureModifierStack& current = TexModsGet(rows.path);
    if (rows.index < 0 || rows.index >= (int)current.size()) return false;
    if (preview) {
        BeginPreview(rows);
        if (!rows.editLive) {
            rows.editChanged = true;
            g_redraw = true;
            return true;
        }
    }
    TextureModifierStack stack = current;
    stack[rows.index] = rows.draft;
    if (!Commit(&rows, stack, !preview)) return false;
    if (preview) rows.editChanged = true;
    return true;
}
void FinishPreview(PropsTexModRows& rows, bool cancel = false) {
    if (rows.editBefore.empty()) return;
    if (rows.media) {
        if (MediaTarget(rows)) FinishMediaMapping(ActiveObj, rows.index, rows.editBefore[0], cancel);
    } else if (rows.post) {
        W3dPostEffect* effect = PostTarget(rows);
        if (effect && cancel) effect->mapping = rows.editBefore[0];
    } else if (rows.editChanged) {
        if (rows.editLive) {
            if (cancel) Commit(&rows, rows.editBefore, false);
            else TexModsRecordUndo(rows.path, rows.editBefore);
        } else if (!cancel) {
            cancel = !SaveDraft(rows);
        }
    }
    const int index = SnapshotIndex(rows);
    if (cancel && index >= 0 && index < (int)rows.editBefore.size()) {
        rows.draft = rows.editBefore[index];
        rows.point = rows.editPoint;
    }
    rows.editBefore.clear();
    rows.editChanged = false;
    g_redraw = true;
}
bool TextureValuePreviewActive(const PropFloat* row) {
    return PropsNumberGestureActive(row) || row == g_propFloatEditing;
}
PropsTexModRows* NumberRows(const PropertieBase* row) {
    if (!row) return NULL;
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows)) return NULL;
    for (int i = 0; i < ParameterCount; ++i)
        if (rows->params[i] == row) return rows;
    return NULL;
}
bool IsTextureNumber(PropFloat* row) { return NumberRows(row) != NULL; }
void FinishTextureNumber(PropFloat* row, bool cancel) {
    PropsTexModRows* rows = NumberRows(row);
    if (rows) FinishPreview(*rows, cancel);
}
struct RegisterTextureNumbers {
    RegisterTextureNumbers() {
        g_propFloatLiveText = IsTextureNumber;
        g_propFloatTextFinished = FinishTextureNumber;
    }
} registerTextureNumbers;
void SaveParameter() {
    PropsTexModRows* rows = ActiveRows();
    if (!rows) return;
    if (rows->draft.type == TexturePixelate) rows->draft.blockSize = (int)rows->blockSize;
    bool dragging = false;
    for (int i = 0; i < ParameterCount; ++i)
        if (rows->params[i] && TextureValuePreviewActive(rows->params[i])) { dragging = true; break; }
    SaveDraft(*rows, dragging);
}

float Clamp(float value, float low, float high) { return (std::max)(low, (std::min)(high, value)); }
int AddStop(PropsTexModRows& rows, float x) {
    std::vector<TextureControlPoint>& stops = rows.draft.points[0];
    if (stops.size() >= 128) return -1;
    TextureControlPoint stop(x);
    TexModSamplePoints(rows.draft, 0, x, stop.rgba);
    size_t index = 0;
    while (index < stops.size() && stops[index].x <= x) ++index;
    stops.insert(stops.begin() + index, stop);
    rows.point = (int)index;
    SaveDraft(rows);
    RedrawRows();
    return rows.point;
}
void MoveStop(PropsTexModRows& rows, float x) {
    std::vector<TextureControlPoint>& stops = rows.draft.points[0];
    const int i = rows.point;
    if (i < 0 || i >= (int)stops.size()) return;
    stops[i].x = Clamp(x, 0, 1);
    int next = i;
    while (next > 0 && stops[next].x < stops[next - 1].x) {
        std::swap(stops[next], stops[next - 1]); --next;
    }
    while (next + 1 < (int)stops.size() && stops[next].x > stops[next + 1].x) {
        std::swap(stops[next], stops[next + 1]); ++next;
    }
    rows.point = next;
    rows.pointDraft = stops[next];
}
void UpdatePosition() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows)) return;
    if (rows->point < 0 || rows->point >= (int)rows->Stops().size() ||
        rows->Stops()[rows->point].x == rows->pointDraft.x) return;
    MoveStop(*rows, rows->pointDraft.x);
    SaveDraft(*rows, TextureValuePreviewActive(rows->params[Position]));
}
void UpdateColor(bool finished) {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows) || rows->point < 0 || rows->point >= (int)rows->Stops().size()) return;
    float* color = rows->draft.points[0][rows->point].rgba;
    const float* value = rows->pointDraft.rgba;
    if (!std::equal(value, value + 4, color)) {
        std::copy(value, value + 4, color);
        SaveDraft(*rows, true);
    }
    if (finished && !rows->editBefore.empty()) {
        const float* old = rows->editBefore[SnapshotIndex(*rows)].points[0][rows->point].rgba;
        FinishPreview(*rows, std::equal(value, value + 4, old));
    }
}

class RampStrip : public PropLabel {
public:
    PropsTexModRows& rows;
    bool dragging;
    int dragX, left, span;
    float grabOffset;
    explicit RampStrip(PropsTexModRows& panel)
        : PropLabel(""), rows(panel), dragging(false), dragX(0), left(0), span(1), grabOffset(0) {}
    int Height() const { return 21 * GlobalScale; }
    bool Selectable() W3D_OVERRIDE { return !hidden && !rows.Stops().empty(); }
    int Resize(int w) W3D_OVERRIDE { width = w; return hidden ? 0 : Height() + gapGS; }
    bool EditPropertie() W3D_OVERRIDE {
        editing = !editing;
        if (editing) BeginPreview(rows); else FinishPreview(rows);
        g_redraw = true;
        return editing;
    }
    bool Cancel() W3D_OVERRIDE { editing = false; FinishPreview(rows, true); return false; }
    void button_left() W3D_OVERRIDE { Step(-1); }
    void button_right() W3D_OVERRIDE { Step(1); }
    void Step(int direction) {
        const int n = (int)rows.Stops().size();
        if (!n) return;
        if (!editing) rows.point = (rows.point + direction + n) % n;
        else if (CanEditColor(&rows)) {
            const float old = rows.Stops()[rows.point].x;
            MoveStop(rows, old + direction * 0.01f);
            if (rows.pointDraft.x != old) SaveDraft(rows, true);
        }
        g_redraw = true;
    }
    int Span() const { return (std::max)(1, width - gapGS * 4 - 8 * GlobalScale); }
    int Origin(const Properties& panel) const { return panel.x + panel.PosX + 2 * borderGS + gapGS * 2 + 4 * GlobalScale; }
    int Hit(const Properties& panel, int mx) const {
        const int origin = Origin(panel), w = Span();
        const std::vector<TextureControlPoint>& stops = rows.Stops();
        int best = -1, distance = 9 * GlobalScale;
        for (size_t i = 0; i < stops.size(); ++i) {
            const int d = std::abs(mx - origin - (int)(stops[i].x * w));
            if (d < distance || (d == distance && (int)i == rows.point)) { distance = d; best = (int)i; }
        }
        return best;
    }
    bool Start(Properties& panel, int mx, bool tap) {
        const int selected = Hit(panel, mx);
        if (selected < 0 || !CanEditColor(&rows)) return false;
        rows.point = selected;
        dragX = mx;
        left = Origin(panel);
        span = Span();
        grabOffset = rows.Stops()[rows.point].x - (float)(mx - left) / span;
        dragging = !tap;
        if (dragging) BeginPreview(rows);
        g_redraw = true;
        return true;
    }
    void Drag(int mx) {
        const float old = rows.Stops()[rows.point].x;
        MoveStop(rows, (float)(mx - left) / span + grabOffset);
        if (rows.pointDraft.x != old) SaveDraft(rows, true);
        g_redraw = true;
    }
    void Release() {
        if (!dragging) return;
        dragging = false;
        FinishPreview(rows);
        g_redraw = true;
    }
    void RenderPropertiBox(Card*) W3D_OVERRIDE { if (!hidden) Advance(); }
    void RenderPropertiValue(Card*) W3D_OVERRIDE { if (!hidden) Advance(); }
    void RenderPropertiLabel(Card*) W3D_OVERRIDE {
        if (hidden) return;
        const int h = Height(), strip = 13 * GlobalScale, w = Span();
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((float)(-PropColLabel + gapGS * 2 + 4 * GlobalScale), 0, 0);
        w3dEngine::Disable(w3dEngine::Texture2D);
        Rec2D rect;
        for (int i = 0; i < 96; ++i) {
            const int x = i * w / 96, right = (i + 1) * w / 96;
            if (right == x) continue;
            float rgba[4];
            TexModSamplePoints(rows.draft, 0, (i + 0.5f) / 96, rgba);
            const float checker = (i / 6) % 2 ? 0.35f : 0.62f;
            w3dEngine::Color4f(rgba[0] * rgba[3] + checker * (1 - rgba[3]),
                              rgba[1] * rgba[3] + checker * (1 - rgba[3]),
                              rgba[2] * rgba[3] + checker * (1 - rgba[3]), 1);
            rect.SetSize(x, 0, right - x, strip);
            rect.RenderObject(false);
        }
        for (size_t i = 0; i < rows.Stops().size(); ++i) {
            const bool selected = (int)i == rows.point;
            const int x = (int)(rows.Stops()[i].x * w), side = 4 * GlobalScale;
            const GLfloat triangle[] = {(GLfloat)x, (GLfloat)(strip - GlobalScale),
                (GLfloat)(x - side), (GLfloat)(h - GlobalScale), (GLfloat)(x + side), (GLfloat)(h - GlobalScale)};
            w3dEngine::Color4f(selected ? 0.55f : 0.8f, 1, selected ? 0.2f : 0.8f, 1);
            w3dEngine::VertexPointer2f(0, triangle);
            w3dEngine::DrawTrianglesArray(3);
        }
        w3dEngine::Enable(w3dEngine::Texture2D);
        w3dEngine::PopMatrix();
        Advance();
    }
private:
    void Advance() { w3dEngine::Translatef(0, (float)(Height() + gapGS), 0); }
};

class TextureStackList : public PropListMeshParts {
public:
    PropsTexModRows& rows;
    explicit TextureStackList(PropsTexModRows& owner) : PropListMeshParts(T("Texture Modifiers")), rows(owner) {}
    int ListCount() const W3D_OVERRIDE { return (int)TexModsGet(rows.path).size(); }
    std::string ListName(int i) const W3D_OVERRIDE {
        const TextureModifierStack& stack = TexModsGet(rows.path);
        return i >= 0 && i < (int)stack.size() ? T(TexModName(stack[i].type)) : "";
    }
    void ListSelect(int i) W3D_OVERRIDE {
        if (i < 0 || i >= ListCount()) return;
        if (rows.index != i) {
            FinishPreview(rows);
            rows.index = i;
            rows.point = 0;
            rows.ramp->editing = false;
            PropsLayoutDirty();
        }
        selectIndex = i;
    }
    const char* DeleteLabel() const W3D_OVERRIDE { return "Remove Modifier"; }
    bool WithTrash() const W3D_OVERRIDE { return false; }
};

void AddModifier(int type) {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows) || type < 0 || type >= TextureModifierCount) return;
    TextureModifierStack stack = TexModsGet(rows->path);
    stack.push_back(TextureModifier((TextureModifierType)type));
    if (Commit(rows, stack)) rows->list->ListSelect((int)stack.size() - 1);
    RedrawRows();
}
void MoveModifier(int direction) {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    TextureModifierStack stack = TexModsGet(rows->path);
    const int next = rows->index + direction;
    if (next < 0 || next >= (int)stack.size() || rows->index < 0 || rows->index >= (int)stack.size()) return;
    std::swap(stack[rows->index], stack[next]);
    if (Commit(rows, stack)) rows->list->ListSelect(next);
    RedrawRows();
}
void MoveUp() { MoveModifier(-1); }
void MoveDown() { MoveModifier(1); }
void RemoveModifier() {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    TextureModifierStack stack = TexModsGet(rows->path);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    stack.erase(stack.begin() + rows->index);
    Commit(rows, stack);
    RedrawRows();
}
TextureModifierStack textureClipboard;
void CopyTextureModifiers(bool all) {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    const TextureModifierStack& stack = TexModsGet(rows->path);
    if (stack.empty()) return;
    if (all) textureClipboard = stack;
    else if (rows->index >= 0 && rows->index < (int)stack.size())
        textureClipboard.assign(1, stack[rows->index]);
    g_redraw = true;
}
void CopyTextureModifier() { CopyTextureModifiers(false); }
void CopyAllTextureModifiers() { CopyTextureModifiers(true); }
bool CanPasteTextureModifiers() { return !textureClipboard.empty(); }
void PasteTextureModifiers() {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows) || textureClipboard.empty()) return;
    TextureModifierStack stack = TexModsGet(rows->path);
    const int first = (int)stack.size();
    stack.insert(stack.end(), textureClipboard.begin(), textureClipboard.end());
    if (Commit(rows, stack)) rows->list->ListSelect(first);
    RedrawRows();
}

void DuplicateModifier() {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    TextureModifierStack stack = TexModsGet(rows->path);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    const TextureModifier copy = stack[rows->index];
    stack.insert(stack.begin() + rows->index + 1, copy);
    if (Commit(rows, stack)) rows->list->ListSelect(rows->index + 1);
    RedrawRows();
}
void BakeModifiers(bool all) {
    PropsTexModRows* rows = ActiveRows();
    Texture* texture = CurrentTexture(rows);
    if (texture && !TexModsBake(texture, all ? -1 : rows->index))
        Notify(T("Could not update texture"), true);
    RedrawRows();
}
void BakeSelected() { BakeModifiers(false); }
void BakeAll() { BakeModifiers(true); }

void OpenAdd() {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    static PopupMenu* menu = new PopupMenu();
    menu->Clear();
    menu->title = T("Add Modifier");
    menu->action = AddModifier;
    for (int i = 0; i < TextureModifierCount; ++i) {
        if (i == TextureInvertColors) continue;
        menu->Add(T(TexModName((TextureModifierType)i)), i);
        if (i == TextureGrayscale) menu->Add(T(TexModName(TextureInvertColors)), TextureInvertColors);
    }
    PropsOpenMenuUnderButton(menu, rows->list->sideBtn[3]);
}
void OpenChoices(PropButton* row, const char* const* names, int count, int current, void (*pick)(int)) {
    static PopupMenu* menu = new PopupMenu();
    menu->Clear();
    menu->title = row->name;
    menu->action = pick;
    for (int i = 0; i < count; ++i) menu->Add(T(names[i]), i)->green = (i == current);
    PropsOpenMenuUnderButton(menu, row->button);
}
void SetMethod(int index) {
    if (!ActiveRows()) return;
    ActiveRows()->draft.method = index;
    SaveParameter();
}
void OpenMethod() {
    PropsTexModRows* rows = ActiveRows();
    if (rows) OpenChoices(rows->method, methods, 3, rows->draft.method, SetMethod);
}
void AssignMixSource(PropsTexModRows* rows, const std::string& path) {
    if (!CurrentTexture(rows) || !TexModUsesSource(rows->draft.type)) return;
    if (!TexModsCanMix(rows->path, path)) {
        Notify(T("This texture would create a mix cycle"), true);
        return;
    }
    rows->draft.mixSource = path;
    SaveDraft(*rows);
    RedrawRows();
}
void MixProjectTexturePicked(const std::string& path) {
    PropsTexModRows* rows = ActiveRows();
    if (rows && rows->path == mixLoadOwner && rows->index == mixLoadIndex)
        AssignMixSource(rows, W3dTextureKey(path));
}
void MixFilePicked(const std::string& file) {
    PropsTexModRows* rows = ActiveRows();
    if (!rows || rows->path != mixLoadOwner || rows->index != mixLoadIndex || file.empty()) return;
    const std::string path = W3dLoadExternal(file, "textures");
    Texture* texture = TextureTake(path);
    if (!texture) { Notify(T("The texture couldn't be loaded"), true); return; }
    AssignMixSource(rows, W3dTextureKey(texture));
    TextureRelease(texture);
    W3dResourcesViewInvalidate();
}

void SetMixSource(int index) {
    if (OpenTextureSource(index, MixProjectTexturePicked)) return;
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows) || !TexModUsesSource(rows->draft.type) || index < 0) return;
    if (index == 1) {
        mixLoadOwner = rows->path;
        mixLoadIndex = rows->index;
        OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .gif .webp .w3dt", MixFilePicked);
    } else if (index == 0) AssignMixSource(rows, std::string());
    else if ((size_t)(index - 2) < mixKeys.size()) AssignMixSource(rows, mixKeys[index - 2]);
}

void OpenMixSource() {
    PropsTexModRows* rows = ActiveRows();
    if (!CurrentTexture(rows)) return;
    if (!mixTextures) mixTextures = new PopupMenu();
    mixTextures->Clear();
    mixTextures->title = T("Texture");
    mixTextures->action = SetMixSource;
    mixTextures->gridCols = 4;
    mixTextures->gridCell = 40 * GlobalScale;
    mixTextures->Add(T("None"), 0, IconType::close)->green = rows->draft.mixSource.empty();
    mixLoadOwner = rows->path;
    mixLoadIndex = rows->index;
    AddTextureSources(mixTextures, 1);
    std::vector<W3dResourceItem> textures;
    W3dViewRecList(W3D_VIEW_TEXTURES, textures);
    mixKeys.clear();
    static bool cycle = true;
    for (size_t i = 0; i < textures.size(); ++i) {
        const W3dResourceItem& item = textures[i];
        mixKeys.push_back(item.id);
        MenuItem* choice = mixTextures->Add(item.name, (int)mixKeys.size() + 1, IconType::texture);
        choice->green = W3dTextureKey(rows->draft.mixSource) == item.id;
        if (!TexModsCanMix(rows->path, item.id)) choice->gray = &cycle;
    }
    PropsOpenMenuUnderButton(mixTextures, rows->mixSource->button);
}
void SetBlend(int index) {
    PropsTexModRows* rows = ActiveRows();
    if (!rows || rows->draft.type != TextureMix || index < 0 || index >= TexModBlendCount()) return;
    rows->draft.blend = index;
    SaveDraft(*rows);
}
void OpenBlend() {
    PropsTexModRows* rows = ActiveRows();
    if (!rows) return;
    static PopupMenu* menu = new PopupMenu();
    menu->Clear();
    menu->title = rows->blend->name;
    menu->action = SetBlend;
    for (int i = 0; i < TexModBlendCount(); ++i)
        menu->Add(T(TexModBlendName(i)), i)->green = (i == rows->draft.blend);
    PropsOpenMenuUnderButton(menu, rows->blend->button);
}
void SetFit(int index) {
    PropsTexModRows* rows = ActiveRows();
    if (!rows || !TexModUsesSource(rows->draft.type) || index < 0 || index >= TextureFitCount) return;
    rows->draft.mixFit = index;
    SaveDraft(*rows);
}
void OpenFit() {
    PropsTexModRows* rows = ActiveRows();
    if (rows) OpenChoices(rows->fit, fits, TextureFitCount, rows->draft.mixFit, SetFit);
}
void SetInterpolation(int index) {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows)) return;
    rows->draft.interpolation = index;
    SaveDraft(*rows);
    RedrawRows();
}
void OpenInterpolation() {
    PropsTexModRows* rows = ActiveColorRows();
    if (rows) OpenChoices(rows->interpolation, interpolations, TextureInterpolationCount,
                          rows->draft.interpolation, SetInterpolation);
}
void SetChannel(int channel) {
    if (!ActiveColorRows()) return;
    ActiveColorRows()->curveChannel = channel;
    ActiveColorRows()->graphIndex = -1;
    RedrawRows();
}
void OpenChannel() {
    PropsTexModRows* rows = ActiveColorRows();
    if (rows) OpenChoices(rows->channel, channels, 4, rows->curveChannel, SetChannel);
}
void SetPoint(int index) {
    if (!ActiveColorRows()) return;
    ActiveColorRows()->point = index;
    RedrawRows();
}
void OpenPoints() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows)) return;
    static PopupMenu* menu = new PopupMenu();
    menu->Clear();
    menu->title = rows->points->name;
    menu->action = SetPoint;
    for (size_t i = 0; i < rows->Stops().size(); ++i) {
        char name[24]; snprintf(name, sizeof name, "%u", (unsigned)i + 1);
        menu->Add(name, (int)i)->green = (int)i == rows->point;
    }
    PropsOpenMenuUnderButton(menu, rows->points->button);
}
void AddRampPoint() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows) || rows->Stops().size() < 2) return;
    const int right = (std::min)(rows->point + 1, (int)rows->Stops().size() - 1);
    AddStop(*rows, (rows->Stops()[right].x + rows->Stops()[right - 1].x) * 0.5f);
}
void DeleteRampPoint() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!CanEditColor(rows) || rows->Stops().size() <= 2) return;
    rows->draft.points[0].erase(rows->draft.points[0].begin() + rows->point);
    SaveDraft(*rows);
    RedrawRows();
}

void StoreCurve(PropsTexModRows& rows, bool preview = false) {
    std::vector<TextureControlPoint>& points = rows.draft.points[rows.curveChannel];
    points.clear();
    for (size_t i = 0; i < rows.curve.points.size(); ++i) {
        const W3dFalloffPoint& src = rows.curve.points[i];
        TextureControlPoint dst(src.x, src.y);
        dst.segment = src.segment;
        dst.handleMode = src.handleMode;
        dst.handles[0] = src.handles[0];
        dst.handles[1] = src.handles[1];
        points.push_back(dst);
    }
    SaveDraft(rows, preview);
}

class InlineTextureCurve : public PropLabel {
public:
    PropsTexModRows& rows;
    int point, segment, handle, dragX, dragY;
    bool dragging;
    CurveGraph dragBox;
    Rec2D rect;
    explicit InlineTextureCurve(PropsTexModRows& owner)
        : PropLabel(""), rows(owner), point(-1), segment(-1), handle(-1), dragX(0), dragY(0),
          dragging(false), dragBox(0, 0, 1, 1) {}
    int Pad() const { return 7 * GlobalScale; }
    int Span() const { return (std::max)(1, width - bordersGS - 2 * Pad()); }
    int Height() const { return (std::max)(76 * GlobalScale, (std::min)(128 * GlobalScale, Span())); }
    bool Selectable() W3D_OVERRIDE { return !hidden; }
    int Resize(int w) W3D_OVERRIDE { width = w; return hidden ? 0 : Height() + 2 * Pad() + gapGS; }
    CurveGraph Box(const Properties& panel, int rowY) const {
        return CurveGraph(panel.x + panel.PosX + 2 * borderGS + Pad(), rowY + Pad(), Span(), Height());
    }
    bool EditPropertie() W3D_OVERRIDE {
        editing = !editing;
        if (editing) {
            BeginPreview(rows);
            if (point < 0 && segment < 0) point = 0;
        } else FinishPreview(rows);
        RedrawRows();
        return editing;
    }
    bool Cancel() W3D_OVERRIDE {
        editing = false; FinishPreview(rows, true); return false;
    }
    void button_left() W3D_OVERRIDE { Step(-1, 0); }
    void button_right() W3D_OVERRIDE { Step(1, 0); }
    void button_up() W3D_OVERRIDE { Step(0, 1); }
    void button_down() W3D_OVERRIDE { Step(0, -1); }
    void Step(int dx, int dy) {
        if (rows.curve.points.empty()) return;
        if (editing && point >= 0) {
            const W3dFalloffPoint p = rows.curve.points[point];
            rows.curve.CurveMove(point, p.x + dx * 0.01f, p.y + dy * 0.01f);
            StoreCurve(rows, true);
        } else if (dx) {
            point = (std::max)(0, (std::min)((int)rows.curve.points.size() - 1, point + dx));
            segment = -1;
            RedrawRows();
        }
    }
    void Reset() { point = segment = handle = -1; dragging = editing = false; }
    int FindSegment(float x) const {
        for (size_t i = 1; i < rows.curve.points.size(); ++i)
            if (x >= rows.curve.points[i - 1].x && x <= rows.curve.points[i].x) return (int)i - 1;
        return -1;
    }
    bool Start(Properties& panel, int x, int y, int rowY, bool tap) {
        if (!CanEditColor(&rows)) return false;
        const CurveGraph box = Box(panel, rowY);
        const int candidate = box.NearPoint(rows.curve, x, y);
        handle = candidate < 0 ? box.NearHandle(rows.curve, point, x, y) : -1;
        if (handle < 0) {
            point = candidate;
            segment = -1;
            if (point < 0) {
                float u, v; box.FromScreen(x, y, u, v);
                int px, py; box.ToScreen(u, rows.curve.Eval(u), px, py);
                const int hit = FindSegment(u);
                if (std::abs(y - py) <= 10 * GlobalScale) segment = hit;
                else if (hit >= 0 && rows.curve.SegmentMode(hit) == CurveSegmentConstant) {
                    const W3dFalloffPoint& a = rows.curve.points[hit];
                    const W3dFalloffPoint& b = rows.curve.points[hit + 1];
                    box.ToScreen(b.x, a.y, px, py);
                    const int low = py;
                    int high; box.ToScreen(b.x, b.y, px, high);
                    if (std::abs(x - px) <= 8 * GlobalScale &&
                        y >= (std::min)(low, high) && y <= (std::max)(low, high)) segment = hit;
                }
            }
        }
        dragging = point >= 0 && !tap;
        if (dragging) {
            BeginPreview(rows);
            dragBox = box;
            int sx, sy;
            float u = rows.curve.points[point].x, v = rows.curve.points[point].y;
            if (handle >= 0) rows.curve.HandlePosition(point, handle, u, v);
            box.ToScreen(u, v, sx, sy);
            offsetX = sx - x; offsetY = sy - y;
            dragX = x; dragY = y;
        }
        RedrawRows();
        return true;
    }
    bool Insert(const CurveGraph& box, int x, int y) {
        if (!CanEditColor(&rows) || box.NearPoint(rows.curve, x, y) >= 0 || rows.curve.points.size() >= 128) return false;
        float u, v; box.FromScreen(x, y, u, v);
        if (u <= 0.001f || u >= 0.999f) return false;
        point = rows.curve.CurveAdd(u, v);
        segment = -1;
        StoreCurve(rows);
        RedrawRows();
        return true;
    }
    void Drag(int x, int y) {
        if (x == dragX && y == dragY) return;
        dragX = x; dragY = y;
        float u, v; dragBox.FromScreen(x + offsetX, y + offsetY, u, v);
        if (handle >= 0) rows.curve.MoveHandle(point, handle, u, v);
        else rows.curve.CurveMove(point, u, v);
        StoreCurve(rows, true);
    }
    void Release() { dragging = false; FinishPreview(rows); g_redraw = true; }
    void RenderPropertiBox(Card*) W3D_OVERRIDE { Advance(); }
    void RenderPropertiValue(Card*) W3D_OVERRIDE { Advance(); }
    void RenderPropertiLabel(Card*) W3D_OVERRIDE {
        if (hidden) return;
        CurveGraph(-PropColLabel + Pad(), Pad(), Span(), Height()).Draw(rows.curve, rect, point, segment, editing);
        Advance();
    }

private:
    int offsetX, offsetY;
    void Advance() { if (!hidden) w3dEngine::Translatef(0, (float)(Height() + 2 * Pad() + gapGS), 0); }
};

template<int Mode> void SetCurveSegment() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!rows || rows->graph->segment < 0) return;
    rows->curve.points[rows->graph->segment].segment = Mode;
    StoreCurve(*rows);
    RedrawRows();
}

template<int Mode> void SetCurveHandle() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!rows || rows->graph->point < 0) return;
    rows->curve.SetHandleMode(rows->graph->point, Mode);
    StoreCurve(*rows);
    RedrawRows();
}

void DeleteCurvePoint() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!rows || rows->graph->point <= 0 || rows->graph->point + 1 >= (int)rows->curve.points.size()) return;
    rows->curve.CurveDelete(rows->graph->point);
    rows->graph->point = -1;
    StoreCurve(*rows);
    RedrawRows();
}

PropButton* ButtonRow(PropsTexModRows& rows, const char* label, void (*action)(), bool dropdown, int icon = -1) {
    PropButton* row = new PropButton(T(label), icon);
    row->action = action;
    row->button->dropdown = dropdown;
    row->button->caretMenu = dropdown;
    rows.card->properties.push_back(row);
    return row;
}
PropButton* Selector(PropsTexModRows& rows, const char* label, void (*action)()) {
    PropButton* row = ButtonRow(rows, label, action, true);
    row->withLabel = row->inColumn = true;
    return row;
}
void Number(PropsTexModRows& rows, Parameter index, const char* label, float lo, float hi,
            bool integer = false, void (*changed)() = SaveParameter) {
    PropFloat* row = new PropFloat(T(label));
    row->onChange = changed;
    row->SetRange(lo, hi);
    row->fineStep = row->dragStep = integer ? 1.0f : 0.01f;
    row->thickStep = integer ? 1.0f : 0.1f;
    row->integer = integer;
    rows.params[index] = row;
    rows.card->properties.push_back(row);
}
PropBool* Toggle(PropsTexModRows& rows, const char* label) {
    PropBool* row = new PropBool(T(label));
    row->onChange = SaveParameter;
    rows.card->properties.push_back(row);
    return row;
}

void UpdateCurveCoordinates() {
    PropsTexModRows* rows = ActiveColorRows();
    if (!rows || !MediaTarget(*rows)) return;
    const int i = rows->graph->point;
    if (i < 0 || i >= (int)rows->curve.points.size()) return;
    rows->curve.CurveMove(i, rows->pointDraft.x, rows->pointDraft.rgba[0]);
    StoreCurve(*rows, TextureValuePreviewActive(rows->params[CurveX]) || TextureValuePreviewActive(rows->params[CurveY]));
}

void BuildColorRows(PropsTexModRows* rows) {
    rows->ramp = new RampStrip(*rows);
    rows->graph = new InlineTextureCurve(*rows);
    rows->interpolation = Selector(*rows, "Interpolation", OpenInterpolation);
    rows->addPoint = ButtonRow(*rows, "Add Point", AddRampPoint, false, IconType::plus);
    rows->card->properties.push_back(rows->ramp);
    rows->points = Selector(*rows, "Control Point", OpenPoints);
    rows->points->AddExtra(IconType::trash, DeleteRampPoint, "Delete Point");
    Number(*rows, Position, "Position", 0, 1, false, UpdatePosition);
    rows->color = new PropColor(T("Color"));
    rows->color->onLiveColor = UpdateColor;
    rows->card->properties.push_back(rows->color);
    rows->channel = Selector(*rows, "Channel", OpenChannel);
    rows->card->properties.push_back(rows->graph);
    if (rows->media) {
        Number(*rows, CurveX, "Position", 0, 1, false, UpdateCurveCoordinates);
        Number(*rows, CurveY, "Value", 0, 1, false, UpdateCurveCoordinates);
    }
    rows->segmentButtons = new PropButtonRow();
    rows->segmentButtons->Add(T("Linear"), SetCurveSegment<CurveSegmentLinear>, IconType::interp_linear);
    rows->segmentButtons->Add(T("Bezier"), SetCurveSegment<CurveSegmentBezier>, IconType::interp_bezier);
    rows->segmentButtons->Add(T("Constant"), SetCurveSegment<CurveSegmentConstant>, IconType::interp_constant);
    rows->card->properties.push_back(rows->segmentButtons);
    rows->handleButtons = new PropButtonRow();
    rows->handleButtons->Add("", SetCurveHandle<CurveHandleAuto>, IconType::handle_auto)->help = "Automatic";
    rows->handleButtons->Add("", SetCurveHandle<CurveHandleFree>, IconType::handle_free)->help = "Free";
    rows->handleButtons->Add("", SetCurveHandle<CurveHandleAligned>, IconType::handle_aligned)->help = "Aligned";
    rows->handleButtons->Add("", SetCurveHandle<CurveHandleVector>, IconType::handle_vector)->help = "Vector";
    rows->handleButtons->Add("", DeleteCurvePoint, IconType::trash)->help = "Delete Point";
    rows->card->properties.push_back(rows->handleButtons);
}

void UpdateColorRows(PropsTexModRows* rows, bool ramp, bool curve) {
    if (rows->ramp->hidden == ramp) PropsLayoutDirty();
    rows->interpolation->hidden = rows->ramp->hidden = rows->points->hidden = !ramp;
    rows->interpolation->button->text = T(interpolations[rows->draft.interpolation]);
    rows->addPoint->hidden = !ramp;
    rows->addPoint->gray = !ramp || rows->Stops().size() >= 128;
    if (rows->graph->hidden == curve) PropsLayoutDirty();
    rows->channel->hidden = rows->graph->hidden = !curve;
    if (!curve || rows->graphIndex != rows->index) {
        rows->graph->Reset();
        rows->graphIndex = curve ? rows->index : -1;
    }
    if (curve && !rows->graph->dragging && !rows->graph->editing)
        rows->curve = TexModCurve(rows->draft, rows->curveChannel);
    const int segment = rows->graph->segment, point = rows->graph->point;
    if (point >= (int)rows->curve.points.size() || segment + 1 >= (int)rows->curve.points.size())
        rows->graph->Reset();
    const bool selectedSegment = curve && rows->graph->segment >= 0;
    const bool selectedPoint = curve && rows->graph->point >= 0;
    const bool handles = selectedPoint && (rows->curve.HasHandle(point, 0) || rows->curve.HasHandle(point, 1));
    const bool canDelete = selectedPoint && point > 0 && point + 1 < (int)rows->curve.points.size();
    for (size_t i = 0; i < rows->segmentButtons->buttons.size(); ++i) {
        Button* b = rows->segmentButtons->buttons[i];
        if (b->visible != selectedSegment) PropsLayoutDirty();
        b->visible = selectedSegment;
        const int modes[] = {CurveSegmentLinear, CurveSegmentBezier, CurveSegmentConstant};
        b->textColor = selectedSegment && rows->curve.SegmentMode(segment) == modes[i]
            ? ColorList[static_cast<int>(ColorID::accent)] : NULL;
    }
    for (size_t i = 0; i < rows->handleButtons->buttons.size(); ++i) {
        Button* b = rows->handleButtons->buttons[i];
        const bool show = i < 4 ? handles : canDelete;
        if (b->visible != show) PropsLayoutDirty();
        b->visible = show;
        b->textColor = handles && i < 4 && rows->curve.points[point].handleMode == (int)i
            ? ColorList[static_cast<int>(ColorID::accent)] : NULL;
    }
    rows->channel->button->text = T(channels[rows->curveChannel]);
    if (ramp && !rows->Stops().empty()) {
        rows->point = (std::max)(0, (std::min)(rows->point, (int)rows->Stops().size() - 1));
        if (!rows->color->editing) rows->pointDraft = rows->Stops()[rows->point];
        char name[24]; snprintf(name, sizeof name, "%d", rows->point + 1);
        rows->points->button->text = name;
        rows->points->extras[0]->visible = rows->Stops().size() > 2;
    }
    if (rows->media) {
        const W3dVideoModifier* m = MediaTarget(*rows);
        const bool selected = m && curve && selectedPoint && point >= 0 && point < (int)rows->curve.points.size();
        if (selected != (rows->params[CurveY]->value != NULL)) PropsLayoutDirty();
        if (selected) {
            rows->pointDraft.x = rows->curve.points[point].x;
            rows->pointDraft.rgba[0] = rows->curve.points[point].y;
        }
        rows->params[CurveX]->value = selected && point > 0 && point + 1 < (int)rows->curve.points.size() ? &rows->pointDraft.x : NULL;
        rows->params[CurveY]->value = selected ? rows->pointDraft.rgba : NULL;
        if (m && (ramp || selected)) {
            const int base = m->Channel(MediaPointField(ramp ? 0 : rows->curveChannel, ramp ? rows->point : point));
            rows->params[Position]->animProp = rows->color->animProp = AnimElement2D;
            rows->params[CurveX]->animProp = rows->params[CurveY]->animProp = AnimElement2D;
            rows->params[Position]->animComp = rows->params[CurveX]->animComp = base;
            rows->params[CurveY]->animComp = base + 1;
            rows->color->animComp = base + 4;
        }
    }
    rows->color->value = ramp ? rows->pointDraft.rgba : NULL;
    rows->params[Position]->value = ramp ? &rows->pointDraft.x : NULL;
}

}

void BuildTextureModifierPanel(Properties& panel) {
    PropsTexModRows* rows = new PropsTexModRows();
    panel.texModRows = rows;
    rows->card = new GroupPropertie(T("Texture Modifiers"));
    rows->card->icon = IconType::texture;
    rows->card->valueWidth = 0.54f;
    rows->list = new TextureStackList(*rows);
    rows->list->SetCollectionActions(MoveUp, MoveDown, RemoveModifier, OpenAdd);
    rows->list->sideBtn[3]->help = "Add Modifier";
    rows->list->AddExtra("Duplicate Modifier", DuplicateModifier, IconType::copy, false);
    rows->list->AddExtra("Apply Modifier", BakeSelected, IconType::texture, false);
    rows->list->AddExtra("Apply All Modifiers", BakeAll, IconType::texture, false);
    rows->list->SetModifierClipboard(CopyTextureModifier, CopyAllTextureModifiers, PasteTextureModifiers, CanPasteTextureModifiers);
    rows->card->properties.push_back(rows->list);
    rows->add = ButtonRow(*rows, "Add Modifier", OpenAdd, true, IconType::plus);
    rows->add->hidden = true;
    rows->enabled = Toggle(*rows, "Enabled");
    Number(*rows, Factor, "Factor", 0, 1);
    Number(*rows, Brightness, "Brightness", -1, 1);
    Number(*rows, Contrast, "Contrast", -1, 1);
    Number(*rows, Hue, "Hue", 0, 1);
    Number(*rows, Saturation, "Saturation", 0, 2);
    Number(*rows, Value, "Value", 0, 2);
    rows->method = Selector(*rows, "Method", OpenMethod);
    Number(*rows, Strength, "Strength", 0, 32);
    Number(*rows, RadiusX, "Horizontal Radius", 1, 32, true);
    Number(*rows, RadiusY, "Vertical Radius", 1, 32, true);
    Number(*rows, BlurX, "Horizontal Radius", 0, 64, true);
    Number(*rows, BlurY, "Vertical Radius", 0, 64, true);
    Number(*rows, BlockSize, "Block Size", 1, 256, true);
    rows->mixSource = Selector(*rows, "Texture", OpenMixSource);
    rows->blend = Selector(*rows, "Blend Mode", OpenBlend);
    rows->fit = Selector(*rows, "Image Fit", OpenFit);
    Number(*rows, MixX, "Position X", -10, 10);
    Number(*rows, MixY, "Position Y", -10, 10);
    Number(*rows, MixScaleX, "Scale X", 0.01f, 20);
    Number(*rows, MixScaleY, "Scale Y", 0.01f, 20);
    Number(*rows, MixRotation, "Rotation", -360, 360);
    rows->params[MixRotation]->dragStep = 0.5f;
    rows->params[MixRotation]->fineStep = 1;
    rows->params[MixRotation]->thickStep = 15;
    rows->mixRepeat = Toggle(*rows, "Repeat Texture");
    rows->blurRepeat = Toggle(*rows, "Wrap Texture Edges");
    rows->axes[0] = Toggle(*rows, "Invert X");
    rows->axes[1] = Toggle(*rows, "Invert Y");
    rows->axes[2] = Toggle(*rows, "Invert Z");
    BuildColorRows(rows);
    panel.GroupProperties.push_back(rows->card);
}

void UpdateTextureModifierPanel(Properties& panel, bool visible, const std::string& id) {
    PropsTexModRows* rows = panel.texModRows;
    if (!rows) return;
    // The shared curve and ramp gestures have one target at a time.
    PropsTexModRows* media = MediaColorRows(panel);
    if (media && media->postOwner) visible = false;
    if (rows->card->visible != visible) PropsLayoutDirty();
    rows->card->visible = visible;
    if (!visible) {
        rows->ramp->dragging = rows->ramp->editing = false;
        rows->graph->Reset();
        rows->graphIndex = -1;
        FinishPreview(*rows);
        ReleaseImageTexture(*rows);
        return;
    }
    if (rows->path != id) {
        FinishPreview(*rows);
        ReleaseImageTexture(*rows);
        rows->path = id;
        rows->list->scrollRow = 0; rows->list->scrollOffset = 0.0f;
        rows->graphIndex = -1;
        rows->ramp->dragging = rows->ramp->editing = false;
        rows->index = rows->point = rows->curveChannel = 0;
    }
    const TextureModifierStack& stack = TexModsGet(id);
    const bool has = !stack.empty();
    rows->add->gray = !CurrentTexture(rows);
    rows->index = has ? (std::max)(0, (std::min)(rows->index, (int)stack.size() - 1)) : 0;
    const int selected = has ? rows->index : -1;
    if (rows->list->selectIndex != selected) { rows->list->selectIndex = selected; rows->list->FitWindow(); }
    if (has && rows->editBefore.empty()) rows->draft = stack[rows->index];
    rows->enabled->value = has ? &rows->draft.enabled : NULL;
    const bool ramp = has && rows->draft.type == TextureColorRamp;
    const bool curve = has && rows->draft.type == TextureRGBCurve;
    const bool bc = has && rows->draft.type == TextureBrightnessContrast;
    const bool hsv = has && rows->draft.type == TextureHueSaturationValue;
    const bool normal = has && rows->draft.type == TextureHeightToNormal;
    const bool blur = has && (rows->draft.type == TextureBlur || rows->draft.type == TextureGaussianBlur);
    const bool sharpen = has && rows->draft.type == TextureSharpen;
    const bool pixelate = has && rows->draft.type == TexturePixelate;
    const bool mix = has && TexModUsesSource(rows->draft.type);
    const bool blend = mix && rows->draft.type == TextureMix;
    if (rows->mixSource->hidden == mix || rows->blend->hidden == blend) PropsLayoutDirty();
    rows->mixSource->hidden = rows->fit->hidden = !mix;
    rows->blend->hidden = !blend;
    rows->mixRepeat->value = mix ? &rows->draft.mixRepeat : NULL;
    rows->blurRepeat->value = blur ? &rows->draft.blurRepeat : NULL;
    if (mix) {
        const std::string& source = rows->draft.mixSource;
        rows->mixSource->button->text = source.empty() ? std::string(T("None")) : source.substr(source.find_last_of("/\\") + 1);
        rows->blend->button->text = T(TexModBlendName(rows->draft.blend));
        rows->fit->button->text = T(fits[rows->draft.mixFit]);
    }
    rows->blockSize = (float)rows->draft.blockSize;
    rows->method->hidden = !normal;
    rows->method->button->text = T(methods[rows->draft.method]);
    UpdateColorRows(rows, ramp, curve);
    float* values[] = {has && !normal && !blur && !sharpen && !pixelate ? &rows->draft.factor : NULL,
        bc ? &rows->draft.brightness : NULL, bc ? &rows->draft.contrast : NULL,
        hsv ? &rows->draft.hue : NULL, hsv ? &rows->draft.saturation : NULL, hsv ? &rows->draft.value : NULL,
        normal || sharpen ? &rows->draft.strength : NULL, normal ? &rows->draft.radiusX : NULL,
        normal ? &rows->draft.radiusY : NULL, blur ? &rows->draft.radiusX : NULL,
        blur ? &rows->draft.radiusY : NULL, pixelate ? &rows->blockSize : NULL,
        ramp ? &rows->pointDraft.x : NULL, mix ? &rows->draft.mixX : NULL, mix ? &rows->draft.mixY : NULL,
        mix ? &rows->draft.mixScaleX : NULL, mix ? &rows->draft.mixScaleY : NULL, mix ? &rows->draft.mixRotation : NULL};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if ((rows->params[i]->value != NULL) != (values[i] != NULL)) PropsLayoutDirty();
        rows->params[i]->value = values[i];
    }
    rows->axes[0]->value = normal ? &rows->draft.invertX : NULL;
    rows->axes[1]->value = normal ? &rows->draft.invertY : NULL;
    rows->axes[2]->value = normal ? &rows->draft.invertZ : NULL;
}

void BuildPostColorPanel(Properties& panel, GroupPropertie& card) {
    panel.postColorRows = new PropsTexModRows(true);
    panel.postColorRows->card = &card;
    BuildColorRows(panel.postColorRows);
    UpdateColorRows(panel.postColorRows, false, false);
}

PropsTexModRows* BuildMediaColorPanel(GroupPropertie& card) {
    PropsTexModRows* rows = new PropsTexModRows();
    rows->media = true;
    rows->card = &card;
    BuildColorRows(rows);
    UpdateColorRows(rows, false, false);
    return rows;
}

static void BindMapping(PropsTexModRows* rows, const Object* owner, int index, bool curve, bool ramp,
                        const W3dColorMapping* mapping);

void UpdateMediaColorPanel(PropsTexModRows* rows, Object* object, int index) {
    const W3dVideoModifierStack& stack = W3dVideoModifiers(object);
    const W3dVideoModifier* m = index >= 0 && index < (int)stack.size() ? &stack[index] : NULL;
    const bool curve = m && m->type == VideoCurve, ramp = m && m->type == VideoRamp;
    BindMapping(rows, curve || ramp ? object : NULL, index, curve, ramp, m ? &m->mapping : NULL);
}

void UpdatePostColorPanel(Properties& panel) {
    PropsTexModRows* rows = panel.postColorRows;
    const W3dPostEffect* effect = NULL;
    int index = -1;
    if (panel.activeTab == 2 && ActiveObj && ActiveObj->getType() == ObjectType::postProcess) {
        const W3dPostOptions& options = static_cast<PostProcess*>(ActiveObj)->opt;
        if (options.on && options.active >= 0 && options.active < (int)options.effects.size()) {
            index = options.active;
            effect = &options.effects[index];
        }
    }
    const bool curve = effect && effect->type == W3dPostColorCurve;
    const bool ramp = effect && effect->type == W3dPostColorRamp;
    BindMapping(rows, curve || ramp ? ActiveObj : NULL, index, curve, ramp, effect ? &effect->mapping : NULL);
}

static void BindMapping(PropsTexModRows* rows, const Object* owner, int index, bool curve, bool ramp,
                        const W3dColorMapping* mapping) {
    const TextureModifierType kind = curve ? TextureRGBCurve : TextureColorRamp;
    if (rows->postOwner != owner || rows->index != index || ((curve || ramp) && rows->draft.type != kind)) {
        FinishPreview(*rows);
        rows->graph->Reset();
        rows->ramp->dragging = rows->ramp->editing = false;
        rows->graphIndex = -1;
        rows->postOwner = owner;
        rows->index = index;
        rows->point = rows->curveChannel = 0;
        if (owner) rows->draft = TextureModifier(kind);
    }
    if (owner && mapping && rows->editBefore.empty())
        static_cast<W3dColorMapping&>(rows->draft) = *mapping;
    UpdateColorRows(rows, ramp, curve);
}

bool TextureRampRow(const Properties& panel, const PropertieBase* row) {
    PropsTexModRows* rows = ColorRows(panel);
    return rows && row == rows->ramp && !rows->ramp->hidden;
}
bool TextureRampStart(Properties& panel, int x, bool tap) {
    return ColorRows(panel) && ColorRows(panel)->ramp->Start(panel, x, tap);
}
bool TextureRampTouchHandle(const Properties& panel, int x) {
    return ColorRows(panel) && ColorRows(panel)->ramp->Hit(panel, x) >= 0;
}
bool TextureRampMove(Properties& panel, int x, bool relative) {
    RampStrip* ramp = ColorRows(panel) ? ColorRows(panel)->ramp : NULL;
    if (!ramp || !ramp->dragging) return false;
    ramp->dragX = relative ? ramp->dragX + x : x;
    ramp->Drag(ramp->dragX);
    return true;
}
bool TextureRampRelease(Properties& panel) {
    RampStrip* ramp = ColorRows(panel) ? ColorRows(panel)->ramp : NULL;
    if (!ramp || !ramp->dragging) return false;
    ramp->Release();
    return true;
}
bool TextureRampInsert(Properties& panel, int x) {
    PropsTexModRows* rows = ColorRows(panel);
    if (!rows || !CanEditColor(rows)) return false;
    RampStrip& ramp = *rows->ramp;
    const int left = ramp.Origin(panel);
    const int w = ramp.Span();
    if (x < left || x > left + w || ramp.Hit(panel, x) >= 0) return false;
    return AddStop(*rows, (float)(x - left) / w) >= 0;
}

bool TextureCurveRow(const Properties& panel, const PropertieBase* row) {
    PropsTexModRows* rows = ColorRows(panel);
    return rows && row == rows->graph && !rows->graph->hidden;
}

static int TextureCurveRowY(Properties& panel) {
    int y = panel.y + panel.BarTopOffset() + panel.PosY + borderGS + RowHeightGS + gapGS;
    for (size_t k = 0; k < panel.GroupProperties.size(); ++k) {
        GroupPropertie* card = panel.GroupProperties[k];
        if (!card->visible) continue;
        if (card == ColorRows(panel)->card && card->open) {
            y += borderGS + RowHeightGS + gapGS;
            for (size_t i = 0; i < card->properties.size(); ++i) {
                if (TextureCurveRow(panel, card->properties[i])) return y;
                y += card->properties[i]->Resize(card->width);
            }
        }
        y += card->height + borderGS + (card->open ? GlobalScale : 0);
    }
    return panel.y;
}

bool TextureCurveHandleAt(Properties& panel, int x, int y) {
    if (!TextureCurveRow(panel, panel.PropInPoint(x, y))) return false;
    InlineTextureCurve& graph = *ColorRows(panel)->graph;
    const CurveGraph box = graph.Box(panel, TextureCurveRowY(panel));
    return box.NearPoint(graph.rows.curve, x, y) >= 0 || box.NearHandle(graph.rows.curve, graph.point, x, y) >= 0;
}

bool TextureCurveStart(Properties& panel, int x, int y, bool tap) {
    InlineTextureCurve* graph = ColorRows(panel) ? ColorRows(panel)->graph : NULL;
    return graph && graph->Start(panel, x, y, TextureCurveRowY(panel), tap) && graph->dragging;
}

bool TextureCurveMove(Properties& panel, int x, int y, bool relative) {
    InlineTextureCurve* graph = ColorRows(panel) ? ColorRows(panel)->graph : NULL;
    if (!graph || !graph->dragging) return false;
    graph->Drag(relative ? graph->dragX + x : x, relative ? graph->dragY + y : y);
    return true;
}

bool TextureCurveRelease(Properties& panel) {
    InlineTextureCurve* graph = ColorRows(panel) ? ColorRows(panel)->graph : NULL;
    if (!graph || !graph->dragging) return false;
    graph->Release();
    return true;
}

bool TextureCurveInsert(Properties& panel, int x, int y) {
    InlineTextureCurve& graph = *ColorRows(panel)->graph;
    return graph.Insert(graph.Box(panel, TextureCurveRowY(panel)), x, y);
}

void TextureParameterRelease(Properties& panel, const PropertieBase* row) {
    PropsTexModRows* rows = ColorRows(panel);
    if (!row || !rows) return;
    for (int i = 0; i < ParameterCount; ++i)
        if (rows->params[i] == row) { FinishPreview(*rows); return; }
}

void FreeTextureModifierPanel(PropsTexModRows* rows) {
    if (rows) { FinishPreview(*rows); ReleaseImageTexture(*rows); }
    delete rows;
}

void UpdateTextureMixPickerThumbnails() {
    if (!mixTextures || OpenMenu != mixTextures || !mixTextures->open) return;
    W3dThumbnailsFrame();
    for (size_t i = 0; i < mixTextures->items.size(); ++i) {
        MenuItem* item = mixTextures->items[i];
        if (item->id < 2 || (size_t)(item->id - 2) >= mixKeys.size()) continue;
        item->thumb = W3dThumbnail(W3D_VIEW_TEXTURES, mixKeys[(size_t)item->id - 2], &item->thumbW, &item->thumbH);
    }
}
