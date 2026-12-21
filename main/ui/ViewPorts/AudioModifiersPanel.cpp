#include "ViewPorts/AudioModifiersPanel.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/Notifications.h"
#include "ViewPorts/PopUp/FalloffEditor.h"
#include "WhiskUI/Propieties/PropLabel.h"
#include "WhiskUI/Propieties/PropList.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "ViewPorts/PropImage.h"
#include "io/AudioModifiers.h"
#include "io/ProjectChanges.h"
#include "io/ProjectResources.h"
#include "objects/Sound.h"
#include "Undo.h"
#include "W3dLang.h"
#include <algorithm>
#include <map>

bool PropsNumberGestureActive(const PropertieBase* row);

namespace {

class EffectGraph : public PropLabel {
public:
    explicit EffectGraph(const AudioModifier& modifier) : PropLabel(""), effect(modifier) {}
    int Resize(int w) W3D_OVERRIDE { width = w; return hidden ? 0 : Height(); }
    void RenderPropertiBox(Card*) W3D_OVERRIDE { Advance(); }
    void RenderPropertiValue(Card*) W3D_OVERRIDE { Advance(); }
    void RenderPropertiLabel(Card*) W3D_OVERRIDE {
        if (hidden) return;
        const int left = 6 * CharacterWidthGS;
        const CurveGraph graph(left - PropColLabel, gapGS + LetterHeightGS / 2,
                               (std::max)(1, width - bordersGS - left - gapGS), 70 * GlobalScale);
        if (effect.type == AudioCompressor) {
            W3dFalloff response;
            response.type = FoCustom;
            response.bezier = true;
            response.defaultSegment = CurveSegmentLinear;
            const float knee = (std::max)(effect.threshold, effect.noiseFloor);
            const float samples[] = {-60, knee, 0};
            response.points.clear();
            for (int i = 0; i < 3; ++i) {
                if (i == 1 && (knee == -60 || knee == 0)) continue;
                response.points.push_back(W3dFalloffPoint(1.0f + samples[i] / 60.0f,
                                         1.0f + AudioCompressorOutputDb(effect, samples[i]) / 60.0f));
            }
            graph.Draw(response, rect, -1, -1, false, false, 3, 3);
            const char* const x[] = {"-60", "-40", "-20", "0 dB"};
            const char* const y[] = {"0 dB", "-20", "-40", "-60"};
            graph.DrawLabels(x, 4, y, 4);
        } else {
            graph.Draw(effect.equalizer, rect, -1, -1, false, false, 3);
            const char* const x[] = {"20 Hz", "200", "2k", "20k"};
            const char* const y[] = {"+30 dB", "+15", "0", "-15", "-30"};
            graph.DrawLabels(x, 4, y, 5);
        }
        Advance();
    }
private:
    const AudioModifier& effect;
    Rec2D rect;
    int Height() const { return 70 * GlobalScale + 2 * LetterHeightGS + 3 * gapGS; }
    void Advance() { if (!hidden) w3dEngine::Translatef(0, (float)Height(), 0); }
};

struct Rows {
    AudioModifier effect;
    GroupPropertie* card;
    PropListMeshParts* list;
    PropButton *add, *presets, *reset, *curve, *apply;
    EffectGraph* graph;
    PropImage* wave;
    int index;
    AudioModifierStack beforeDrag;
    PropFloat* parameters[5];
    PropBool *enabled, *makeup, *peak;
    Button* preview;
    Sound* target;
    unsigned serial, revision;
    std::string source;
    Rows() : card(NULL), index(-1), target(NULL), serial(0), revision(0) {}
};

std::map<Properties*, Rows> panels;
PopupMenu* effectsMenu = NULL;
PopupMenu* presetsMenu = NULL;
Rows* Current() {
    std::map<Properties*, Rows>::iterator it = panels.find(PropsActive);
    if (it == panels.end()) return NULL;
    Rows& rows = it->second;
    if (!rows.card->visible || rows.source.empty()) return NULL;
    if (rows.target) {
        if (!W3dObjectLive(rows.target) || rows.target != ActiveObj ||
            rows.target->serial != rows.serial || rows.target->file != rows.source) return NULL;
    } else {
        int view;
        std::string id;
        if (!W3dResourceActive(&view, &id) || view != W3D_VIEW_SOUNDS || id != rows.source) return NULL;
    }
    return &rows;
}

void UpdateControls(Rows& rows) {
    rows.revision = AudioModifiersRevision();
    const AudioModifierStack& stack = AudioModifiersFor(rows.source);
    const bool has = !stack.empty();
    rows.index = has ? (std::max)(0, (std::min)(rows.index, (int)stack.size() - 1)) : -1;
    rows.list->selectIndex = rows.index;
    const bool compressor = has && stack[rows.index].type == AudioCompressor;
    const bool eq = has && !compressor;
    if (rows.graph->hidden == has || rows.reset->hidden == compressor) PropsLayoutDirty();
    if (has && !FalloffEditorActive(&rows.effect.equalizer)) rows.effect = stack[rows.index];
    rows.graph->hidden = rows.apply->hidden = !has;
    rows.presets->hidden = rows.curve->hidden = !eq;
    rows.reset->hidden = !compressor;
    float* values[] = {&rows.effect.threshold, &rows.effect.noiseFloor, &rows.effect.ratio,
                       &rows.effect.attack, &rows.effect.release};
    for (int i = 0; i < 5; ++i) rows.parameters[i]->value = compressor ? values[i] : NULL;
    rows.enabled->value = has ? &rows.effect.enabled : NULL;
    rows.makeup->value = compressor ? &rows.effect.makeup : NULL;
    rows.peak->value = compressor ? &rows.effect.peak : NULL;
}

struct UndoAudioStack {
    AudioSourceReference source;
    AudioModifierStack other;
};

void SwapStack(void* data) {
    UndoAudioStack& undo = *static_cast<UndoAudioStack*>(data);
    AudioModifierStack current = AudioModifiersFor(undo.source.path);
    AudioSetModifiers(undo.source.path, undo.other);
    undo.other.swap(current);
    PropsLayoutDirty();
    W3dTouchedChanges();
    g_redraw = true;
}

void FreeStack(void* data) { delete static_cast<UndoAudioStack*>(data); }

void RecordStack(const std::string& source, const AudioModifierStack& before) {
    UndoAudioStack* state = new UndoAudioStack;
    state->source.path = source;
    state->other = before;
    UndoExternal undo;
    undo.apply = SwapStack;
    undo.free = FreeStack;
    UndoPushExternal(undo, state);
}

void FinishDrag(Rows& rows) {
    if (!rows.beforeDrag.empty()) {
        // Update the playback cache once per gesture, after the final slider value.
        AudioRefreshSound(rows.source);
        if (rows.beforeDrag != AudioModifiersFor(rows.source)) RecordStack(rows.source, rows.beforeDrag);
        rows.beforeDrag.clear();
    }
}

void Commit(Rows& rows, const AudioModifierStack& stack, bool dragging = false) {
    const AudioModifierStack& old = AudioModifiersFor(rows.source);
    if (stack == old) {
        UpdateControls(rows);
        rows.list->FitWindow();
        g_redraw = true;
        return;
    }
    if (dragging) {
        if (rows.beforeDrag.empty()) rows.beforeDrag = old;
    } else {
        FinishDrag(rows);
        RecordStack(rows.source, old);
    }
    AudioSetModifiers(rows.source, stack, !dragging);
    UpdateControls(rows);
    rows.list->FitWindow();
    PropsLayoutDirty();
    W3dTouchedChanges();
    g_redraw = true;
}

bool DraggingNumber(const Rows& rows) {
    for (int i = 0; i < 5; ++i)
        if (PropsNumberGestureActive(rows.parameters[i])) return true;
    return false;
}

void SaveParameters() {
    Rows* rows = Current();
    if (!rows) return;
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    stack[rows->index] = rows->effect;
    Commit(*rows, stack, DraggingNumber(*rows));
}

class AudioStackList : public PropListMeshParts {
    Rows& rows;
public:
    explicit AudioStackList(Rows& owner) : PropListMeshParts(T("Audio Modifiers")), rows(owner) {}
    int ListCount() const W3D_OVERRIDE { return (int)AudioModifiersFor(rows.source).size(); }
    std::string ListName(int i) const W3D_OVERRIDE {
        return i >= 0 && i < ListCount() ? T(AudioModifierName(AudioModifiersFor(rows.source)[i].type)) : "";
    }
    void ListSelect(int i) W3D_OVERRIDE {
        if (i < 0 || i >= ListCount()) return;
        FinishDrag(rows);
        rows.index = i;
        UpdateControls(rows);
        PropsLayoutDirty();
        g_redraw = true;
    }
    const char* DeleteLabel() const W3D_OVERRIDE { return "Remove Modifier"; }
    bool WithTrash() const W3D_OVERRIDE { return false; }
};

void ChooseEffect(int type) {
    Rows* rows = Current();
    if (!rows || (type != AudioCompressor && type != AudioFilterCurve)) return;
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    AudioModifier effect;
    effect.type = (AudioModifierType)type;
    rows->index = (int)stack.size();
    stack.push_back(effect);
    Commit(*rows, stack);
}

void Move(int direction) {
    Rows* rows = Current();
    if (!rows) return;
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    const int next = rows->index + direction;
    if (rows->index < 0 || next < 0 || next >= (int)stack.size()) return;
    std::swap(stack[rows->index], stack[next]);
    rows->index = next;
    Commit(*rows, stack);
}
void MoveUp() { Move(-1); }
void MoveDown() { Move(1); }

void Remove() {
    Rows* rows = Current();
    if (!rows || rows->index < 0) return;
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    stack.erase(stack.begin() + rows->index);
    Commit(*rows, stack);
}

AudioModifierStack clipboard;
void CopyOne() {
    Rows* rows = Current();
    if (rows && rows->index >= 0) clipboard.assign(1, AudioModifiersFor(rows->source)[rows->index]);
}
void CopyAll() {
    Rows* rows = Current();
    if (rows) clipboard = AudioModifiersFor(rows->source);
}
bool CanPaste() { return !clipboard.empty(); }

void Insert(const AudioModifierStack& extra) {
    Rows* rows = Current();
    if (!rows || extra.empty()) return;
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    ++rows->index;
    stack.insert(stack.begin() + rows->index, extra.begin(), extra.end());
    Commit(*rows, stack);
}
void Paste() { Insert(clipboard); }
void Duplicate() {
    Rows* rows = Current();
    if (rows && rows->index >= 0) Insert(AudioModifierStack(1, AudioModifiersFor(rows->source)[rows->index]));
}

void OpenEffects() {
    Rows* rows = Current();
    if (!rows) return;
    if (!effectsMenu) { effectsMenu = new PopupMenu(); effectsMenu->action = ChooseEffect; }
    effectsMenu->Clear();
    effectsMenu->title = T("Add Modifier");
    for (int i = AudioCompressor; i <= AudioFilterCurve; ++i) {
        effectsMenu->Add(T(AudioModifierName((AudioModifierType)i)), i);
    }
    PropsOpenMenuUnderButton(effectsMenu, rows->list->sideBtn[3]);
}

void ChoosePreset(int preset) {
    Rows* rows = Current();
    if (!rows || preset < 0 || preset >= AudioEqPresetCount) return;
    AudioSetEqPreset(rows->effect.equalizer, preset);
    SaveParameters();
}

void OpenPresets() {
    Rows* rows = Current();
    if (!rows) return;
    if (!presetsMenu) { presetsMenu = new PopupMenu(); presetsMenu->action = ChoosePreset; }
    presetsMenu->Clear();
    presetsMenu->title = T("Presets");
    for (int i = 0; i < AudioEqPresetCount; ++i) presetsMenu->Add(T(AudioEqPresetName(i)), i);
    PropsOpenMenuUnderButton(presetsMenu, rows->presets->button);
}

void CurveClosed(void* owner) {
    Rows* rows = Current();
    if (rows != owner || !rows || rows->index < 0) return;
    SaveParameters();
}

void EditCurve() {
    Rows* rows = Current();
    if (!rows) return;
    FalloffEditorOpenFrequency(&rows->effect.equalizer, rows->curve->button->sx, rows->curve->button->sy);
    falloffEditor->curveOwner = rows;
    falloffEditor->curveClosed = CurveClosed;
}

void ResetCompressor() {
    Rows* rows = Current();
    if (!rows) return;
    const bool enabled = rows->effect.enabled;
    rows->effect = AudioModifier();
    rows->effect.enabled = enabled;
    SaveParameters();
}

void Preview() {
    Rows* rows = Current();
    if (!rows) return;
    if (AudioPreviewPlaying(rows->source)) AudioPreviewStop();
    else if (!AudioPreviewPlay(rows->source, rows->target ? rows->target->clipStart : 0,
                               6, rows->target ? rows->target->clipEnd : 0))
        Notify(T("Could not play audio preview"), true);
    rows->preview->text = AudioPreviewPlaying(rows->source) ? T("Stop") : T("Preview");
    g_redraw = true;
}

struct UndoSoundSource {
    Sound* target;
    AudioSourceReference previous;
};

void SoundSourceChanged() {
    W3dResourcesViewInvalidate();
    W3dTouchedChanges();
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    PropsLayoutDirty();
    g_redraw = true;
}

void SwapSource(void* data) {
    UndoSoundSource& undo = *static_cast<UndoSoundSource*>(data);
    if (!undo.target) return;
    undo.target->Silence();
    undo.target->file.swap(undo.previous.path);
    SoundSourceChanged();
}

void UnlinkSource(void* data, Object* deleted) {
    UndoSoundSource& undo = *static_cast<UndoSoundSource*>(data);
    if (undo.target == deleted) undo.target = NULL;
}

void FreeSource(void* data) { delete static_cast<UndoSoundSource*>(data); }

void Bake(bool all) {
    Rows* rows = Current();
    if (!rows) return;
    AudioPreviewStop();
    const char* error = NULL;
    FinishDrag(*rows);
    AudioModifierStack stack = AudioModifiersFor(rows->source);
    if (rows->index < 0 || rows->index >= (int)stack.size()) return;
    const AudioModifierStack selected = all ? stack : AudioModifierStack(1, stack[rows->index]);
    const std::string entry = AudioModifierApply(rows->source, selected, error);
    if (entry.empty()) {
        Notify(T(error), true);
        return;
    }
    if (all) stack.clear();
    else stack.erase(stack.begin() + rows->index);
    AudioSetModifiers(entry, stack);
    if (rows->target) {
        UndoSoundSource* undo = new UndoSoundSource;
        undo->target = rows->target;
        undo->previous.path = entry;
        SwapSource(undo);
        UndoExternal action;
        action.apply = SwapSource;
        action.unlink = UnlinkSource;
        action.free = FreeSource;
        UndoPushExternal(action, undo);
    } else {
        SoundSourceChanged();
        W3dResourceActivate(W3D_VIEW_SOUNDS, entry);
    }
    Notify(T("New sound created"), false);
}

void Apply() { Bake(false); }
void ApplyAll() { Bake(true); }

void EditSelected() {
    Rows* rows = Current();
    if (!rows || rows->index < 0) return;
    if (rows->effect.type == AudioFilterCurve) { EditCurve(); return; }
    Properties& panel = *PropsActive;
    panel.focusInTabs = false;
    panel.selectIndex = (int)(std::find(panel.GroupProperties.begin(), panel.GroupProperties.end(), rows->card) - panel.GroupProperties.begin());
    rows->card->selectIndex = (int)(std::find(rows->card->properties.begin(), rows->card->properties.end(), rows->parameters[0]) - rows->card->properties.begin());
    panel.CenterSelection();
    panel.EnterPropertieSelect();
}

PropButton* AddButton(GroupPropertie& card, const char* label, IconType icon, void (*action)()) {
    PropButton* button = new PropButton(T(label), icon);
    button->action = action;
    card.properties.push_back(button);
    return button;
}

} // namespace

void BuildAudioModifiersPanel(Properties& panel) {
    Rows& rows = panels[&panel];
    rows.card = new GroupPropertie(T("Audio Modifiers"));
    rows.card->icon = (int)IconType::sound;
    rows.card->visible = false;
    rows.card->open = true;
    rows.list = new AudioStackList(rows);
    rows.list->SetCollectionActions(MoveUp, MoveDown, Remove, OpenEffects);
    rows.list->sideBtn[3]->help = "Add Modifier";
    rows.list->AddExtra("Edit", EditSelected, IconType::modifier, false);
    rows.list->AddExtra("Apply Modifier", Apply, IconType::sound, false);
    rows.list->AddExtra("Duplicate Modifier", Duplicate, IconType::copy, false);
    rows.list->SetModifierClipboard(CopyOne, CopyAll, Paste, CanPaste);
    rows.card->properties.push_back(rows.list);
    rows.add = AddButton(*rows.card, "Add Modifier", IconType::plus, OpenEffects);
    rows.add->button->dropdown = rows.add->button->caretMenu = true;
    rows.add->hidden = true;
    rows.enabled = new PropBool(T("Enabled"));
    rows.enabled->onChange = SaveParameters;
    rows.card->properties.push_back(rows.enabled);
    rows.presets = AddButton(*rows.card, "Presets", IconType::list, OpenPresets);
    rows.presets->button->dropdown = true;
    rows.presets->button->caretMenu = true;
    rows.graph = new EffectGraph(rows.effect);
    rows.card->properties.push_back(rows.graph);
    rows.curve = AddButton(*rows.card, "Edit Curve", IconType::curve, EditCurve);
    const char* const names[] = {"Threshold", "Noise Floor", "Ratio", "Attack Time", "Release Time"};
    const char* const units[] = {"dB", "dB", ":1", "s", "s"};
    const float low[] = {-60, -90, 1, 0.001f, 0.01f}, high[] = {0, -6, 20, 1, 5};
    for (int i = 0; i < 5; ++i) {
        PropFloat* row = rows.parameters[i] = new PropFloat(T(names[i]), units[i]);
        row->onChange = SaveParameters;
        row->SetRange(low[i], high[i]);
        row->fineStep = row->dragStep = i < 2 ? 0.5f : i == 2 ? 0.1f : 0.01f;
        row->thickStep = row->fineStep * 10;
        rows.card->properties.push_back(row);
    }
    rows.makeup = new PropBool(T("Automatic Makeup Gain"));
    rows.peak = new PropBool(T("Peak Detection"));
    rows.makeup->onChange = rows.peak->onChange = SaveParameters;
    rows.card->properties.push_back(rows.makeup);
    rows.card->properties.push_back(rows.peak);
    rows.reset = AddButton(*rows.card, "Reset", IconType::reload, ResetCompressor);
    rows.preview = AddButton(*rows.card, "Preview", IconType::sound, Preview)->button;
    rows.apply = AddButton(*rows.card, "Apply as New Sound", IconType::sound, ApplyAll);
    rows.wave = new PropImage(T("Waveform"));
    rows.card->properties.push_back(rows.wave);
    panel.GroupProperties.push_back(rows.card);
    UpdateControls(rows);
}

void UpdateAudioModifiersPanel(Properties& panel, Sound* sound, const std::string& resource) {
    Rows& rows = panels.find(&panel)->second;
    const std::string& source = sound ? sound->file : resource;
    if (rows.source != source || rows.target != sound || rows.serial != (sound ? sound->serial : 0)) {
        if (FalloffEditorActive(&rows.effect.equalizer)) falloffEditor->ForgetOwner();
        FinishDrag(rows);
        rows.index = 0;
        rows.list->scrollRow = 0; rows.list->scrollOffset = 0.0f;
        rows.revision = 0;
        rows.target = sound;
        rows.serial = sound ? sound->serial : 0;
        rows.source = source;
    }
    rows.wave->sound = source;
    rows.preview->text = AudioPreviewPlaying(source) ? T("Stop") : T("Preview");
    rows.card->visible = !source.empty();
    if (rows.card->visible) {
        if (!rows.beforeDrag.empty() && !DraggingNumber(rows)) FinishDrag(rows);
        if (rows.revision != AudioModifiersRevision()) UpdateControls(rows);
    }
}

void ForgetAudioModifiersPanel(Properties& panel) {
    std::map<Properties*, Rows>::iterator it = panels.find(&panel);
    if (it == panels.end()) return;
    if (FalloffEditorActive(&it->second.effect.equalizer)) falloffEditor->ForgetOwner();
    FinishDrag(it->second);
    panels.erase(it);
}
