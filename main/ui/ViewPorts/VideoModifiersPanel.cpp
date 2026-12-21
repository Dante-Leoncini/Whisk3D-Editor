#include "ViewPorts/VideoModifiersPanel.h"
#include "ViewPorts/TextureModifiersPanel.h"
#include "animation/Animation.h"
#include "w3dFilesystem.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "io/W3dContainer.h"
#include "objects/W3dStrip.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "WhiskUI/Propieties/PropList.h"
#include "ViewPorts/Notifications.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "objects/Objects.h"
#include "objects/W3dVideoModifiers.h"
#include "render/RenderOptions.h"
#include "Undo.h"
#include "W3dLang.h"
#include "W3dRoots.h"

#include <algorithm>
#include <map>

bool PropsNumberGestureActive(const PropertieBase* row);

namespace {

enum { NumberCount = 6 + 8, ColorCount = 1 + 8 };

int NextID(Object* object, const W3dVideoModifierStack& stack) {
    int id = 1;
    for (size_t i = 0; i < stack.size(); ++i) id = (std::max)(id, stack[i].id + 1);
    // A removed modifier may still have curves (and be restored via undo).
    for (size_t i = 0; i < AnimationObjects.size(); ++i) if (AnimationObjects[i].obj == object) {
        const std::vector<AnimProperty>& curves = AnimationObjects[i].Properties;
        for (size_t j = 0; j < curves.size(); ++j)
            if (curves[j].Property == AnimElement2D) id = (std::max)(id, curves[j].component / MediaStride + 1);
    }
    return id;
}

class VideoStackList;
struct Rows {
    GroupPropertie* card;
    PropButton *add, *maskImage;
    PropBool *enabled, *canvasMask, *option;
    PropButton* shader;
    PropColor* colors[ColorCount];
    PropsTexModRows* mapping;
    PropFloat* numbers[NumberCount];
    VideoStackList* list;
    Object* video;
    unsigned serial;
    int index;
    std::map<unsigned, int> selectedModifier;
    W3dVideoModifier draft;
    W3dVideoModifierStack previousValue;

    Rows() : card(NULL), add(NULL), maskImage(NULL), enabled(NULL), canvasMask(NULL),
             list(NULL), video(NULL), serial(0), index(0) {
        for (int i = 0; i < NumberCount; ++i) numbers[i] = NULL;
    }
};

struct UndoVideoStack {
    Object* video;
    W3dVideoModifierStack other;
};

std::map<Properties*, Rows> panels;
PopupMenu* addMenu = NULL;
W3dVideoModifierStack clipboard;

bool Live(const Rows& rows) {
    return W3dObjectLive(rows.video) && rows.video->serial == rows.serial;
}

Rows* Current() {
    std::map<Properties*, Rows>::iterator i = panels.find(PropsActive);
    if (i == panels.end() || !i->second.card->visible ||
        !Live(i->second) || i->second.video != ActiveObj) return NULL;
    return &i->second;
}

void ApplyUndo(void* data) {
    UndoVideoStack& undo = *static_cast<UndoVideoStack*>(data);
    if (!undo.video) return;
    W3dVideoModifierStack now = W3dVideoModifiers(undo.video);
    W3dSetVideoModifiers(undo.video, undo.other);
    undo.other.swap(now);
    PropsLayoutDirty();
    g_redraw = true;
}

void UnlinkUndo(void* data, Object* deleted) {
    UndoVideoStack& undo = *static_cast<UndoVideoStack*>(data);
    if (undo.video == deleted) undo.video = NULL;
}

void FreeUndo(void* data) { delete static_cast<UndoVideoStack*>(data); }

void Record(Object* video, const W3dVideoModifierStack& before) {
    if (before == W3dVideoModifiers(video)) return;
    UndoVideoStack* state = new UndoVideoStack();
    state->video = video;
    state->other = before;
    UndoExternal undo;
    undo.apply = ApplyUndo; undo.unlink = UnlinkUndo; undo.free = FreeUndo;
    UndoPushExternal(undo, state);
}

void FinishNumbers(Rows& rows) {
    if (rows.previousValue.empty()) return;
    if (Live(rows)) Record(rows.video, rows.previousValue);
    rows.previousValue.clear();
}

void Commit(Rows& rows, const W3dVideoModifierStack& next) {
    FinishNumbers(rows);
    const W3dVideoModifierStack before = W3dVideoModifiers(rows.video);
    if (before == next) return;
    W3dSetVideoModifiers(rows.video, next);
    Record(rows.video, before);
    PropsLayoutDirty();
    g_redraw = true;
}

class VideoStackList : public PropListMeshParts {
    Rows& rows;
public:
    explicit VideoStackList(Rows& owner) : PropListMeshParts(T("Clip modifiers")), rows(owner) {}
    int ListCount() const W3D_OVERRIDE {
        return Live(rows) ? (int)W3dVideoModifiers(rows.video).size() : 0;
    }
    std::string ListName(int i) const W3D_OVERRIDE {
        return i >= 0 && i < ListCount() ? T(W3dVideoEffectName(W3dVideoModifiers(rows.video)[i].type)) : "";
    }
    void ListSelect(int i) W3D_OVERRIDE {
        if (i < 0 || i >= ListCount()) return;
        FinishNumbers(rows);
        rows.index = selectIndex = i;
        PropsLayoutDirty();
        g_redraw = true;
    }
    const char* DeleteLabel() const W3D_OVERRIDE { return "Remove Modifier"; }
    bool WithTrash() const W3D_OVERRIDE { return false; }
};

void AddEffect(int type) {
    Rows* rows = Current();
    if (!rows || type < 0 || type >= VideoEffectCount) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (stack.size() >= 32) return;
    W3dVideoModifier effect(type);
    effect.id = NextID(rows->video, stack);
    stack.push_back(effect);
    rows->index = (int)stack.size() - 1;
    Commit(*rows, stack);
}

void OpenAddMenu() {
    Rows* rows = Current();
    if (!rows) return;
    if (!addMenu) { addMenu = new PopupMenu(); addMenu->action = AddEffect; }
    addMenu->Clear();
    addMenu->title = T("Add Modifier");
    for (int i = 0; i < VideoEffectCount; ++i) addMenu->Add(T(W3dVideoEffectName(i)), i);
    PropsOpenMenuUnderButton(addMenu, rows->list->sideBtn[3]);
}

void ToggleEffect() {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    stack[rows->index].enabled = rows->draft.enabled;
    Commit(*rows, stack);
}

Object* fileTarget = NULL;
unsigned fileSerial = 0;
int fileIndex = -1;
W3dVideoModifierStack fileStack;

void LoadMask(const std::string& path) {
    if (!W3dObjectLive(fileTarget) || fileTarget->serial != fileSerial ||
        W3dVideoModifiers(fileTarget) != fileStack) return;
    const W3dVideoModifierStack before = fileStack;
    fileStack[fileIndex].maskPath = W3dLoadExternal(path, "textures");
    W3dSetVideoModifiers(fileTarget, fileStack);
    Record(fileTarget, before);
    PropsLayoutDirty();
    g_redraw = true;
}

void ChooseMask() {
    Rows* rows = Current();
    if (!rows) return;
    fileStack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)fileStack.size() || fileStack[rows->index].type != VideoMask) return;
    fileTarget = rows->video;
    fileSerial = rows->serial;
    fileIndex = rows->index;
    OpenFileBrowser(T("Mask image"), T("Open"), ".png .jpg .jpeg .tga .bmp", LoadMask);
}

void ToggleCanvasMask() {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)stack.size() || stack[rows->index].type != VideoMask) return;
    stack[rows->index].maskCanvas = rows->draft.maskCanvas;
    Commit(*rows, stack);
}

void SaveNumbers() {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    const W3dVideoModifierStack before = stack;
    W3dVideoModifier& target = stack[rows->index];
    if (target.id != rows->draft.id) return;
    for (int i = 0; i < NumberCount; ++i) {
        PropFloat* row = rows->numbers[i];
        if (row->value) target.Set(row->animComp % MediaStride, *row->value);
    }
    for (int i = 0; i < ColorCount; ++i) {
        PropColor* row = rows->colors[i];
        if (row->value) for (int c = 0; c < 4; ++c) target.Set(row->animComp % MediaStride + c, row->value[c]);
    }
    target.option = rows->draft.option;
    if (before == stack) return;
    if (rows->previousValue.empty()) rows->previousValue = before;
    W3dSetVideoModifiers(rows->video, stack);
    g_redraw = true;
}
void SaveColor(bool finished) {
    SaveNumbers();
    Rows* rows = Current();
    if (finished && rows) FinishNumbers(*rows);
}
void ToggleOption() { SaveColor(true); }

void SetClipShader(const std::string& source, const std::string& name) {
    if (!W3dObjectLive(fileTarget) || fileTarget->serial != fileSerial ||
        W3dVideoModifiers(fileTarget) != fileStack || fileIndex < 0 || fileIndex >= (int)fileStack.size()) return;
    W3dVideoModifierStack stack = fileStack;
    W3dVideoModifier& m = stack[fileIndex];
    if (m.type != VideoShader) return;
    std::string error;
    if (!m.SetShader(source, error)) { Notify(error, true); return; }
    m.shaderName = name;
    // Recompiling an edited shader keeps the controls and curves when its
    // interface is unchanged. A new interface gets its own curve addresses.
    const W3dVideoModifier& old = fileStack[fileIndex];
    bool compatible = m.inputs.size() == old.inputs.size();
    for (size_t i = 0; compatible && i < m.inputs.size(); ++i)
        compatible = m.inputs[i].name == old.inputs[i].name && m.inputs[i].type == old.inputs[i].type;
    if (compatible) m.values = old.values;
    else m.id = NextID(fileTarget, stack);
    if (stack == fileStack) return;
    W3dSetVideoModifiers(fileTarget, stack);
    Record(fileTarget, fileStack);
    PropsLayoutDirty();
    g_redraw = true;
}
void LoadShader(const std::string& path) {
    bool ok = false;
    const std::string source = w3dFileSystem::ReadTextFile(path, &ok);
    if (!ok || source.empty()) { Notify(T("Could not import"), true); return; }
    SetClipShader(source, W3dShaderName(path));
}

struct ClipShaderChoice {
    std::string name, path, source;
    ClipShaderChoice(const std::string& name, const std::string& path, const std::string& source)
        : name(name), path(path), source(source) {}
};

enum { ShaderNone, ShaderGlitch, ShaderLoad, ShaderFirstProject };
PopupMenu* shaderMenu = NULL;
std::vector<ClipShaderChoice> shaderChoices;

void CollectClipShaders(Object* object) {
    if (!object) return;
    const W3dVideoModifierStack& stack = W3dVideoModifiers(object);
    for (size_t i = 0; i < stack.size(); ++i) {
        const W3dVideoModifier& effect = stack[i];
        if (effect.type != VideoShader || effect.shader.empty() || effect.shader == W3dGlitchSource()) continue;
        const std::string name = effect.shaderName.empty() ? T("Embedded shader") : effect.shaderName;
        bool listed = false;
        for (size_t j = 0; j < shaderChoices.size() && !listed; ++j) {
            const ClipShaderChoice& choice = shaderChoices[j];
            listed = choice.source == effect.shader || (!choice.path.empty() && choice.name == name);
        }
        if (!listed) shaderChoices.push_back(ClipShaderChoice(name, "", effect.shader));
    }
    for (size_t i = 0; i < object->Childrens.size(); ++i) CollectClipShaders(object->Childrens[i]);
}

void PickShader(int id) {
    if (id == ShaderNone) SetClipShader("", "");
    else if (id == ShaderGlitch) SetClipShader(W3dGlitchSource(), "");
    else if (id == ShaderLoad) OpenFileBrowser(T("Load shader"), T("Open"), ".glsl", LoadShader);
    else if (id >= ShaderFirstProject && (size_t)(id - ShaderFirstProject) < shaderChoices.size()) {
        const ClipShaderChoice& choice = shaderChoices[id - ShaderFirstProject];
        if (choice.path.empty()) SetClipShader(choice.source, choice.name);
        else LoadShader(choice.path);
    }
}

void ChooseShader() {
    Rows* rows = Current();
    if (!rows) return;
    FinishNumbers(*rows);
    fileTarget = rows->video;
    fileSerial = rows->serial;
    fileIndex = rows->index;
    fileStack = W3dVideoModifiers(fileTarget);
    if (fileIndex < 0 || fileIndex >= (int)fileStack.size() || fileStack[fileIndex].type != VideoShader) return;

    const W3dVideoModifier& current = fileStack[fileIndex];
    if (!shaderMenu) { shaderMenu = new PopupMenu(); shaderMenu->action = PickShader; }
    shaderMenu->Clear();
    shaderMenu->title = T("Shader");
    shaderMenu->Add(T("None"), ShaderNone)->green = current.shader.empty();
    shaderMenu->Add("Glitch", ShaderGlitch, IconType::script)->green = current.shader == W3dGlitchSource();
    shaderMenu->Add(T("Load shader"), ShaderLoad, IconType::folder);

    shaderChoices.clear();
    std::vector<std::string> paths;
    PropsProjectShaderPaths(paths);
    for (size_t i = 0; i < paths.size(); ++i)
        shaderChoices.push_back(ClipShaderChoice(W3dShaderName(paths[i]), paths[i], ""));
    std::vector<Object*> roots;
    W3dRootsInOrder(roots);
    for (size_t i = 0; i < roots.size(); ++i) CollectClipShaders(roots[i]);
    for (size_t i = 0; i < shaderChoices.size(); ++i) {
        const ClipShaderChoice& choice = shaderChoices[i];
        shaderMenu->Add(choice.name, ShaderFirstProject + (int)i, IconType::script)->green =
            !current.shader.empty() && (choice.source == current.shader ||
                                        (!choice.path.empty() && choice.name == current.shaderName));
    }
    PropsOpenMenuUnderButton(shaderMenu, rows->shader->button);
}

void CopyEffects(bool all) {
    Rows* rows = Current();
    if (!rows) return;
    const W3dVideoModifierStack& stack = W3dVideoModifiers(rows->video);
    if (stack.empty()) return;
    if (all) clipboard = stack;
    else if (rows->index >= 0 && rows->index < (int)stack.size()) clipboard.assign(1, stack[rows->index]);
    PropsLayoutDirty();
    g_redraw = true;
}

void CopyEffect() { CopyEffects(false); }
void CopyAllEffects() { CopyEffects(true); }

bool CanPasteVideoModifiers() { return !clipboard.empty(); }

void PasteEffects() {
    Rows* rows = Current();
    if (!rows || clipboard.empty()) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (stack.size() + clipboard.size() > 32) { Notify(T("Too many video modifiers"), true); return; }
    rows->index = (int)stack.size();
    int id = NextID(rows->video, stack);
    stack.insert(stack.end(), clipboard.begin(), clipboard.end());
    for (size_t i = rows->index; i < stack.size(); ++i) stack[i].id = id++;
    Commit(*rows, stack);
}

void DuplicateEffect() {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    if (stack.size() >= 32) { Notify(T("Too many video modifiers"), true); return; }
    W3dVideoModifier copy = stack[rows->index];
    copy.id = NextID(rows->video, stack);
    ++rows->index;
    stack.insert(stack.begin() + rows->index, copy);
    Commit(*rows, stack);
}

void RemoveEffect() {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    stack.erase(stack.begin() + rows->index);
    Commit(*rows, stack);
}

void MoveEffect(int offset) {
    Rows* rows = Current();
    if (!rows) return;
    W3dVideoModifierStack stack = W3dVideoModifiers(rows->video);
    const int next = rows->index + offset;
    if (rows->index < 0 || rows->index >= (int)stack.size() || next < 0 || next >= (int)stack.size()) return;
    std::swap(stack[rows->index], stack[next]);
    rows->index = next;
    Commit(*rows, stack);
}

void MoveUp() { MoveEffect(-1); }
void MoveDown() { MoveEffect(1); }

} // namespace

PropsTexModRows* MediaColorRows(const Properties& panel) {
    std::map<Properties*, Rows>::iterator it = panels.find(const_cast<Properties*>(&panel));
    return it == panels.end() ? NULL : it->second.mapping;
}

bool SaveMediaMapping(Object* object, int index, const W3dColorMapping& mapping, bool preview) {
    W3dVideoModifierStack stack = W3dVideoModifiers(object);
    if (index < 0 || index >= (int)stack.size()) return false;
    const W3dVideoModifierStack before = stack;
    stack[index].mapping = mapping;
    W3dSetVideoModifiers(object, stack);
    if (!preview) Record(object, before);
    g_redraw = true;
    return true;
}
void FinishMediaMapping(Object* object, int index, const W3dColorMapping& mapping, bool cancel) {
    W3dVideoModifierStack before = W3dVideoModifiers(object);
    if (index < 0 || index >= (int)before.size()) return;
    before[index].mapping = mapping;
    if (cancel) W3dSetVideoModifiers(object, before);
    else Record(object, before);
}

void BuildVideoModifiersPanel(Properties& panel) {
    Rows& r = panels[&panel];
    r.card = new GroupPropertie(T("Clip modifiers"));
    r.card->visible = false;
    r.card->open = true;
    r.card->reserveKeyBtn = true;
    r.list = new VideoStackList(r);
    r.list->SetCollectionActions(MoveUp, MoveDown, RemoveEffect, OpenAddMenu);
    r.list->sideBtn[3]->help = "Add Modifier";
    r.list->AddExtra("Duplicate Modifier", DuplicateEffect, IconType::copy, false);
    r.list->SetModifierClipboard(CopyEffect, CopyAllEffects, PasteEffects, CanPasteVideoModifiers);
    r.card->properties.push_back(r.list);
    r.add = new PropButton(T("Add Modifier"), IconType::plus);
    r.add->action = OpenAddMenu;
    r.add->hidden = true;
    r.card->properties.push_back(r.add);
    r.enabled = new PropBool(T("Enabled"));
    r.enabled->onChange = ToggleEffect;
    r.card->properties.push_back(r.enabled);
    r.maskImage = new PropButton(T("Mask image"), IconType::texture);
    r.maskImage->withLabel = true;
    r.maskImage->action = ChooseMask;
    r.card->properties.push_back(r.maskImage);
    r.canvasMask = new PropBool(T("Lock mask to canvas"));
    r.canvasMask->onChange = ToggleCanvasMask;
    r.card->properties.push_back(r.canvasMask);
    r.shader = new PropButton(T("Shader"), IconType::script);
    r.shader->withLabel = true;
    r.shader->button->dropdown = true;
    r.shader->action = ChooseShader;
    r.card->properties.push_back(r.shader);
    for (int i = 0; i < ColorCount; ++i) {
        PropColor* row = new PropColor(T("Color"));
        row->onLiveColor = SaveColor;
        r.colors[i] = row;
        r.card->properties.push_back(row);
    }
    for (int i = 0; i < NumberCount; ++i) {
        PropFloat* row = new PropFloat(T("Amount"));
        row->onChange = SaveNumbers;
        r.numbers[i] = row;
        r.card->properties.push_back(row);
    }
    r.option = new PropBool(T("Color"));
    r.option->onChange = ToggleOption;
    r.card->properties.push_back(r.option);
    r.mapping = BuildMediaColorPanel(*r.card);
    panel.GroupProperties.push_back(r.card);
}

void UpdateVideoModifiersPanel(Properties& panel, bool visible) {
    std::map<Properties*, Rows>::iterator i = panels.find(&panel);
    if (i == panels.end()) return;
    Rows& r = i->second;
    if (r.card->visible != visible) { r.card->visible = visible; PropsLayoutDirty(); }
    bool editing = false;
    for (int n = 0; n < NumberCount; ++n)
        editing = editing || PropsNumberGestureActive(r.numbers[n]) || g_propFloatEditing == r.numbers[n];
    for (int n = 0; n < ColorCount; ++n) editing = editing || r.colors[n]->editing;
    if (!visible || r.video != ActiveObj || !Live(r) || !editing) FinishNumbers(r);
    if (!visible) {
        if (r.video) UpdateMediaColorPanel(r.mapping, NULL, -1);
        return;
    }
    const bool changedObject = r.video != ActiveObj || !Live(r);
    if (changedObject) {
        if (Live(r)) {
            const W3dVideoModifierStack& previous = W3dVideoModifiers(r.video);
            if (r.index >= 0 && r.index < (int)previous.size()) r.selectedModifier[r.serial] = previous[r.index].id;
        }
        r.video = ActiveObj;
        r.serial = ActiveObj->serial;
        r.index = 0;
        editing = false;
    }
    const W3dVideoModifierStack& stack = W3dVideoModifiers(r.video);
    if (changedObject) {
        const std::map<unsigned, int>::const_iterator saved = r.selectedModifier.find(r.serial);
        if (saved != r.selectedModifier.end()) {
            for (size_t n = 0; n < stack.size(); ++n) {
                if (stack[n].id == saved->second) { r.index = (int)n; break; }
            }
        }
    }
    r.index = (std::max)(0, (std::min)(r.index, (int)stack.size() - 1));
    const W3dVideoModifier* mod = stack.empty() ? NULL : &stack[r.index];
    if (mod && (!editing || r.draft.id != mod->id)) {
        if (r.draft.id != mod->id || r.draft.type != mod->type) PropsLayoutDirty();
        r.draft = *mod;
    }
    UpdateMediaColorPanel(r.mapping, r.video, r.index);
    const int selected = mod ? r.index : -1;
    if (changedObject || r.list->selectIndex != selected) { r.list->selectIndex = selected; r.list->FitWindow(); }
    const bool shader = mod && mod->type == VideoShader;
    const bool hasAmount = mod && mod->type != VideoFlipX && mod->type != VideoFlipY && (!shader || !mod->shader.empty());
    const bool mask = mod && mod->type == VideoMask;
    const bool canvas = mask && W3dStripOf(r.video);
    if (r.maskImage->hidden == mask || (r.canvasMask->value != NULL) != canvas ||
        (r.enabled->value != NULL) != (mod != NULL) ||
        (r.numbers[0]->value != NULL) != hasAmount) PropsLayoutDirty();
    r.maskImage->hidden = !mask;
    r.canvasMask->value = canvas ? &r.draft.maskCanvas : NULL;
    r.enabled->value = mod ? &r.draft.enabled : NULL;
    if (mask) {
        r.maskImage->button->text = mod->maskPath.empty() ? T("None") :
            mod->maskPath.substr(mod->maskPath.find_last_of("/\\") + 1);
    }
    if (r.shader->hidden == shader) PropsLayoutDirty();
    r.shader->hidden = !shader;
    if (shader) {
        if (mod->shader.empty()) r.shader->button->text = T("Choose a shader");
        else if (mod->shader == W3dGlitchSource()) r.shader->button->text = "Glitch";
        else r.shader->button->text = mod->shaderName.empty() ? T("Embedded shader") : mod->shaderName;
    }
    r.enabled->animProp = r.canvasMask->animProp = r.option->animProp = AnimElement2D;
    r.enabled->animComp = r.draft.Channel(MediaEnabled);
    r.canvasMask->animComp = r.draft.Channel(MediaCanvas);
    r.option->animComp = r.draft.Channel(MediaOption);
    r.option->name = T(r.draft.Label(MediaOption));
    r.option->value = mod && (mod->type == VideoBloom || mod->type == VideoGrain) ? &r.draft.option : NULL;
    for (int n = 0; n < ColorCount; ++n) {
        PropColor* row = r.colors[n];
        const int field = n ? MediaInput + (n - 1) * 4 : MediaColor;
        const bool show = n ? shader && r.draft.NumberColor(field) :
            mod && (mod->type == VideoChroma || mod->type == VideoWhiteBalance || mod->type == VideoBloom);
        if ((row->value != NULL) != show) PropsLayoutDirty();
        row->value = show ? r.draft.Number(field) : NULL;
        if (!show) continue;
        row->name = T(r.draft.Label(field));
        row->animProp = AnimElement2D;
        row->animComp = r.draft.Channel(field);
    }
    for (int n = 0; n < NumberCount; ++n) {
        PropFloat* row = r.numbers[n];
        const int field = n < 6 ? n : MediaInput + (n - 6) * 4;
        const bool show = n == 0 ? hasAmount : n < 6 ? mod && *mod->Label(n) :
            shader && n - 6 < (int)mod->inputs.size() && !mod->NumberColor(field);
        if ((row->value != NULL) != show) PropsLayoutDirty();
        row->value = show ? r.draft.Number(field) : NULL;
        if (!show) continue;
        row->name = T(mod->Label(field));
        row->animProp = AnimElement2D;
        row->animComp = mod->Channel(field);
        float lo, hi;
        mod->Limits(field, lo, hi);
        row->SetRange(lo, hi);
        row->dragStep = row->fineStep = mask && n == 3 ? 0.5f : hi == 100 || hi == 120 ? 0.25f : 0.01f;
        row->thickStep = row->fineStep * 10;
    }
}

void ForgetVideoModifiersPanel(Properties& panel) {
    std::map<Properties*, Rows>::iterator i = panels.find(&panel);
    if (i == panels.end()) return;
    FinishNumbers(i->second);
    FreeTextureModifierPanel(i->second.mapping);
    panels.erase(i);
}
