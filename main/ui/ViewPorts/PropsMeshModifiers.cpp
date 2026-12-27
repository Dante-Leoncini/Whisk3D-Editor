#include "WhiskUI/draw/MeshModifierIcon.h"
#include "ViewPorts/TextureSourceMenu.h"
#include "Properties.h"
#include "PropertiesInternal.h"

#include "animation/SkeletalAnimation.h"
#include "edit/MeshEdit.h"
#include "edit/Modifier.h"
#include "edit/ScatterMod.h"
#include "io/ExternalLibrary.h"
#include "io/Libraries.h"
#include "io/PrefabsEditor.h"
#include "io/ProjectChanges.h"
#include "io/ProjectMeshes.h"
#include "io/ProjectResources.h"
#include "io/Thumbnails.h"
#include "io/W3dContainer.h"
#include "io/W3dNodes.h"
#include "objects/Armature.h"
#include "objects/Curve.h"
#include "objects/ReflectionProbe.h"
#include "PopUp/ConfirmPopup.h"
#include "PopUp/FileBrowser.h"
#include "render/RayTracer.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/TransformUI.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "variables.h"
#include "W3dLang.h"
#include "W3dRoots.h"
#include "w3dFilesystem.h"
#include "Undo.h"

#include "io/W3dMeshBin.h"
#include "objects/MeshResource.h"
#include <set>
#include <cstdio>

// el selector del stack de modificadores SIGUE al modificador activo (tras add/remove/move -> no se pierde la
// seleccion visual: el modificador movido queda resaltado).
static void SelInModifierList(){
    if (!PropsActive || !PropsActive->propListModifiers) return;
    Mesh* m = MaterialMesh(); if (!m) return;
    PropsActive->propListModifiers->selectIndex = m->activeModifier;
    PropsActive->propListModifiers->FitWindow();
    m->GenerateMeshModified(); // el stack cambio (add/remove/move) -> regenerar la malla generada
    g_redraw = true;
}

// ====================================================================
// STACK de MODIFICADORES: selector, menu Añadir y acciones de edición del stack.
// ====================================================================
static PopupMenu* MenuAddModifier = NULL;

static void AddModifierChoice(const char* label, int type) {
    MenuAddModifier->Add(label, type, MeshModifierIcon(type));
}

static bool ModifierStackReadOnly() {
    Mesh* mesh = MaterialMesh();
    return mesh && W3dMeshReadOnly(mesh, false);
}

static void ActionAddPickedModifier(int id){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, false)) return;   // (los modificadores de lo que genera un proxy son de la libreria)
    UndoModAdd((Mesh*)ActiveObj, id); // id = ModifierType (Screw/Mirror/Array/SubSurf/Boolean). Ctrl+Z: puerta unica (Undo.h)
    SelInModifierList();                         // el nuevo queda seleccionado en el selector
    PropsLayoutDirty();
}
static void ActionMenuAddModifier(){
    if (!PropsActive || !ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, false)) return;
    if (!MenuAddModifier){
        MenuAddModifier = new PopupMenu();
        MenuAddModifier->action = ActionAddPickedModifier;
        AddModifierChoice(T("Screw"), ModifierType::Screw);
        AddModifierChoice(T("Mirror"), ModifierType::Mirror);
        AddModifierChoice(T("Array"), ModifierType::Array);
        AddModifierChoice(T("Curve"), ModifierType::Curve);
        AddModifierChoice(T("Subdivision Surface"), ModifierType::SubdivisionSurface);
        AddModifierChoice(T("Decimate"), ModifierType::Decimate);
        AddModifierChoice(T("Wireframe"), ModifierType::Wireframe);
        AddModifierChoice(T("Displace"), ModifierType::Displace);
        AddModifierChoice(T("Boolean"), ModifierType::Boolean);
        AddModifierChoice(T("Culling"), ModifierType::CullingTri); // PVS por triangulo (estilo PS1)
        AddModifierChoice(T("Scatter"), ModifierType::Scatter);    // copias de otros objetos sobre la malla
        AddModifierChoice(T("Armature"), ModifierType::Armature);
    }
    if (PropsActive->propListModifiers)
        PropsOpenMenuUnderButton(MenuAddModifier, PropsActive->propListModifiers->sideBtn[3]);
}
static void ActionRemoveModifier(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, false)) return;
    UndoModRemove((Mesh*)ActiveObj); // Ctrl+Z: el modificador NO se libera, lo adopta el paso de undo (Undo.h)
    SelInModifierList();
    PropsLayoutDirty();
}
static void ActionModifierUp(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, false)) return;
    UndoModMove((Mesh*)ActiveObj, -1); // sube en el stack (el orden importa)
    SelInModifierList();                  // mantiene seleccionado el modificador MOVIDO
    PropsLayoutDirty();
}
static void ActionModifierDown(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, false)) return;
    UndoModMove((Mesh*)ActiveObj, +1); // baja en el stack
    SelInModifierList();
    PropsLayoutDirty();
}

void W3dUndoModAppend(Mesh* mesh, std::vector<Modifier*>& incoming);

namespace {
struct CopiedMeshModifier {
    Modifier modifier;
    unsigned targetSerial;
    explicit CopiedMeshModifier(const Modifier& source)
        : modifier(source), targetSerial(W3dObjectLive(source.target) ? source.target->serial : 0) {
        const std::string imagePath = modifier.displaceImage.path;
        modifier.displaceImage = DisplaceImage();
        modifier.displaceImage.path = imagePath;
        modifier.pvsSectors.clear();
        modifier.visSet = VisSet();
        modifier.visList.clear();
        modifier.pvsLoaded = false;
        modifier.appliedPvs = -1;
        modifier.pvsFacesBase = -1;
        modifier.boolTargetGeoVer = 0;
    }

    Modifier* Instantiate(Mesh* owner) const {
        Modifier* copy = new Modifier(modifier);
        if (!targetSerial || !W3dObjectLive(copy->target) || copy->target->serial != targetSerial ||
            copy->target == owner) copy->target = NULL;
        if (!copy->displaceImage.path.empty()) {
            const std::string path = copy->displaceImage.path;
            W3dDisplaceSetTexture(*copy, path);
        }
        return copy;
    }
};
std::vector<CopiedMeshModifier> meshClipboard;

void CaptureMeshModifiers(bool all) {
    Mesh* mesh = MaterialMesh();
    if (!mesh || mesh->modifiers.empty()) return;
    if (!all && (mesh->activeModifier < 0 || mesh->activeModifier >= (int)mesh->modifiers.size())) return;
    meshClipboard.clear();
    if (all) {
        for (size_t i = 0; i < mesh->modifiers.size(); ++i)
            if (mesh->modifiers[i]) meshClipboard.push_back(CopiedMeshModifier(*mesh->modifiers[i]));
    } else if (mesh->modifiers[mesh->activeModifier]) {
        meshClipboard.push_back(CopiedMeshModifier(*mesh->modifiers[mesh->activeModifier]));
    }
    g_redraw = true;
}

void CopyMeshModifier() { CaptureMeshModifiers(false); }
void CopyAllMeshModifiers() { CaptureMeshModifiers(true); }

void AppendMeshModifiers(Mesh* mesh, const std::vector<CopiedMeshModifier>& copied) {
    if (!mesh || copied.empty() || W3dReadOnlyMeshNotice(mesh, false)) return;
    std::vector<Modifier*> incoming;
    for (size_t i = 0; i < copied.size(); ++i) incoming.push_back(copied[i].Instantiate(mesh));
    W3dUndoModAppend(mesh, incoming);
    SelInModifierList();
    PropsLayoutDirty();
}

bool CanPasteMeshModifiers() { return !meshClipboard.empty(); }

void PasteMeshModifiers() { AppendMeshModifiers(MaterialMesh(), meshClipboard); }

void DuplicateMeshModifier() {
    Mesh* mesh = MaterialMesh();
    if (!mesh || mesh->activeModifier < 0 || mesh->activeModifier >= (int)mesh->modifiers.size()) return;
    const Modifier* mod = mesh->modifiers[mesh->activeModifier];
    if (mod) AppendMeshModifiers(mesh, std::vector<CopiedMeshModifier>(1, CopiedMeshModifier(*mod)));
}
}

// ===== props del modificador MIRROR (tarjeta de abajo): helper + acciones (param change / target / apply) =====
static Modifier* ActiveModUI(){
    if (!ActiveObj || ActiveObj->getType()!=ObjectType::mesh) return NULL;
    Mesh* m=(Mesh*)ActiveObj;
    if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()) return NULL;
    return m->modifiers[m->activeModifier];
}
// un param del modificador cambio (checkbox/float/target) -> REGENERAR la malla generada + redibujar
static void ActionModParamChanged(){
    if (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ((Mesh*)ActiveObj)->GenerateMeshModified();
    g_redraw = true;
}

static void ActionWireframeChanged() {
    ActionModParamChanged();
    W3dTouchedChanges();
    RTInvalidate();
}

static Modifier* ActiveDisplace() {
    Modifier* mod = ActiveModUI();
    return mod && mod->type == ModifierType::Displace ? mod : NULL;
}

static void ActionDisplaceChanged() {
    ActionModParamChanged();
    PropsLayoutDirty();
    W3dTouchedChanges();
    RTInvalidate();
}

static void SetDisplaceTexture(Modifier& mod, const std::string& path) {
    if (W3dDisplaceSetTexture(mod, path)) {
        W3dResourcesViewInvalidate();
        ActionDisplaceChanged();
    }
    else Notify(T("Could not read displacement texture"), true);
}

static unsigned g_displacePickerSerial = 0;
static PopupMenu* MenuDisplaceTextures = NULL;
static std::vector<std::string> g_displaceTextureKeys;
static void DisplaceTextureFilePicked(const std::string& path) {
    Modifier* mod = ActiveDisplace();
    if (!path.empty() && mod && mod->serial.v == g_displacePickerSerial) SetDisplaceTexture(*mod, path);
}

static void PickDisplaceTexture(int id) {
    if (OpenTextureSource(id, DisplaceTextureFilePicked)) return;
    Modifier* mod = ActiveDisplace();
    if (!mod) return;
    if (id == 1) {
        g_displacePickerSerial = mod->serial.v;
        OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .gif .w3dt", DisplaceTextureFilePicked);
    } else if (id == 0) SetDisplaceTexture(*mod, std::string());
    else if (id >= 2 && id - 2 < (int)g_displaceTextureKeys.size()) {
        const std::string& key = g_displaceTextureKeys[id - 2];
        Texture* tex = W3dLoadedTextureOf(key);
        SetDisplaceTexture(*mod, tex ? tex->path : key);
    }
}

static void OpenDisplaceTexture() {
    Modifier* mod = ActiveDisplace();
    if (!PropsActive || !mod) return;
    if (!MenuDisplaceTextures) {
        MenuDisplaceTextures = new PopupMenu();
        MenuDisplaceTextures->action = PickDisplaceTexture;
    }
    PopupMenu* menu = MenuDisplaceTextures;
    menu->Clear();
    PickerGrid(menu);
    const std::string current = W3dTextureKey(W3dDisplaceTexturePath(*mod));
    menu->Add(T("None"), 0, IconType::close)->green = current.empty();
    g_displacePickerSerial = mod->serial.v;
    AddTextureSources(menu, 1);
    std::vector<W3dResourceItem> textures;
    W3dViewRecList(W3D_VIEW_TEXTURES, textures);
    g_displaceTextureKeys.clear();
    for (size_t i = 0; i < textures.size(); ++i) {
        const W3dResourceItem& texture = textures[i];
        if (ReflectionProbeIsOwn(W3dLoadedTextureOf(texture.id))) continue;
        const int id = (int)g_displaceTextureKeys.size() + 2;
        g_displaceTextureKeys.push_back(texture.id);
        menu->Add(texture.name, id, IconType::texture)->green = texture.id == current;
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDisplaceTexture->button);
}

static const char* DisplaceDirectionName(int direction) {
    const char* axes[] = {T("Normal"), "X", "Y", "Z"};
    return axes[direction];
}

static void PickDisplaceCoords(int id) {
    Modifier* mod = ActiveDisplace();
    if (!mod) return;
    mod->displace.coordinates = id;
    ActionDisplaceChanged();
}

static void PickDisplaceDirection(int id) {
    Modifier* mod = ActiveDisplace();
    if (!mod) return;
    mod->displace.direction = id;
    ActionDisplaceChanged();
}

static void PickDisplaceGroup(int id) {
    Modifier* mod = ActiveDisplace();
    if (!mod) return;
    const Mesh* mesh = static_cast<Mesh*>(ActiveObj);
    if (id < 0 || id > (int)mesh->vertexGroups.size()) return;
    mod->displace.group = id ? mesh->vertexGroups[id - 1]->name : std::string();
    ActionDisplaceChanged();
}

static void OpenDisplaceCoords() {
    Modifier* mod = ActiveDisplace();
    if (!PropsActive || !mod) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = PickDisplaceCoords; }
    menu->Clear();
    menu->Add(T("Local"), DisplaceOptions::Local)->green = mod->displace.coordinates == DisplaceOptions::Local;
    menu->Add("UV", DisplaceOptions::UV)->green = mod->displace.coordinates == DisplaceOptions::UV;
    PropsOpenMenuUnderButton(menu, PropsActive->propDisplaceCoords->button);
}

static void OpenDisplaceDirection() {
    Modifier* mod = ActiveDisplace();
    if (!PropsActive || !mod) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = PickDisplaceDirection; }
    menu->Clear();
    for (int i = DisplaceOptions::Normal; i <= DisplaceOptions::Z; ++i)
        menu->Add(DisplaceDirectionName(i), i)->green = i == mod->displace.direction;
    PropsOpenMenuUnderButton(menu, PropsActive->propDisplaceDirection->button);
}

static void OpenDisplaceGroup() {
    Modifier* mod = ActiveDisplace();
    if (!PropsActive || !mod) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = PickDisplaceGroup; }
    menu->Clear();
    menu->Add(T("None"), 0)->green = mod->displace.group.empty();
    const Mesh* mesh = static_cast<Mesh*>(ActiveObj);
    for (size_t i = 0; i < mesh->vertexGroups.size(); ++i) {
        const std::string& name = mesh->vertexGroups[i]->name;
        menu->Add(name, (int)i+1)->green = name == mod->displace.group;
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDisplaceGroup->button);
}

static const char* DecimateModeName(int mode) {
    if (mode == DecimateOptions::Unsubdivide) return T("Un-Subdivide");
    if (mode == DecimateOptions::Planar) return T("Planar");
    return T("Collapse");
}

static DecimateOptions* ActiveDecimate() {
    Modifier* mod = ActiveModUI();
    return mod && mod->type == ModifierType::Decimate ? &mod->decimate : NULL;
}

static void ActionDecimateChanged() {
    ActionModParamChanged();
    PropsLayoutDirty();
    W3dTouchedChanges();
    RTInvalidate();
}

static void PickDecimateMode(int id) {
    DecimateOptions* options = ActiveDecimate();
    if (!options || id < 0 || id > DecimateOptions::Planar) return;
    options->mode = id;
    ActionDecimateChanged();
}

static void PickDecimateAxis(int id) {
    DecimateOptions* options = ActiveDecimate();
    if (!options || id < 0 || id > 2) return;
    options->axis = id;
    ActionDecimateChanged();
}

static void PickDecimateGroup(int id) {
    DecimateOptions* options = ActiveDecimate();
    if (!options) return;
    Mesh* mesh = (Mesh*)ActiveObj;
    if (id < 0 || id > (int)mesh->vertexGroups.size()) return;
    options->group = id ? mesh->vertexGroups[id-1]->name : std::string();
    ActionDecimateChanged();
}

static void OpenDecimateMode() {
    if (!PropsActive || !ActiveDecimate()) return;
    static PopupMenu* menu = NULL;
    if (!menu) {
        menu = new PopupMenu();
        menu->action = PickDecimateMode;
        for (int i = 0; i <= DecimateOptions::Planar; i++) menu->Add(DecimateModeName(i), i);
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDecMode->button);
}

static void OpenDecimateAxis() {
    if (!PropsActive || !ActiveDecimate()) return;
    static PopupMenu* menu = NULL;
    if (!menu) {
        menu = new PopupMenu();
        menu->action = PickDecimateAxis;
        menu->Add("X", 0); menu->Add("Y", 2); menu->Add("Z", 1);
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDecAxis->button);
}

static void OpenDecimateGroup() {
    DecimateOptions* options = ActiveDecimate();
    if (!PropsActive || !options) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = PickDecimateGroup; }
    menu->Clear();
    menu->Add(T("None"), 0)->green = options->group.empty();
    const Mesh* mesh = (Mesh*)ActiveObj;
    for (size_t i = 0; i < mesh->vertexGroups.size(); i++) {
        const std::string& group = mesh->vertexGroups[i]->name;
        menu->Add(group, (int)i+1)->green = options->group == group;
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDecGroup->button);
}
// menu "Mirror Object": elegir CUALQUIER objeto de la escena como target del mirror
static PopupMenu* MenuModTarget = NULL;
static std::vector<Object*> gModTargetCandidates;
static void ActionPickedModTarget(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    int idx = id - 1; // 0 = None
    mod->target = (idx>=0 && idx<(int)gModTargetCandidates.size()) ? gModTargetCandidates[idx] : NULL;
    ActionModParamChanged();
}
static void ActionMenuModTarget(){
    if (!PropsActive) return;
    // el MISMO menu para el target del Mirror y el objeto del Boolean: se ancla al boton del
    // modificador que esta activo (los dos escriben mod->target)
    Modifier* modA = ActiveModUI();
    const bool isCurve = modA && modA->type == ModifierType::Curve;
    PropButton* anchor = isCurve ? PropsActive->propDeformCurveTarget
                      : (modA && modA->type == ModifierType::Boolean) ? PropsActive->propBoolTarget
                      : (modA && modA->type == ModifierType::Array)   ? PropsActive->propArrTarget
                                                                       : PropsActive->propMirTarget;
    if (!anchor) return;
    if (!MenuModTarget){ MenuModTarget=new PopupMenu(); MenuModTarget->action=ActionPickedModTarget; }
    MenuModTarget->Clear();
    MenuModTarget->Add(T("None"), 0);
    gModTargetCandidates.clear(); PropsCollectObjectTargets(SceneCollection, gModTargetCandidates);
    if (isCurve) {
        std::vector<Object*> curves;
        for (size_t i = 0; i < gModTargetCandidates.size(); ++i)
            if (gModTargetCandidates[i]->getType() == ObjectType::curve) curves.push_back(gModTargetCandidates[i]);
        gModTargetCandidates.swap(curves);
    }
    for (size_t i=0;i<gModTargetCandidates.size();i++)
        MenuModTarget->Add(gModTargetCandidates[i]->name, 1+(int)i, (int)ObjectIcon(gModTargetCandidates[i]));
    PropsOpenMenuUnderButton(MenuModTarget, anchor->button);
}
static const char* const kDeformCurveAxes[] = { "+X", "+Z", "+Y", "-X", "-Z", "-Y" };

static void ActionSetDeformCurveAxis(int axis) {
    Modifier* modifier = ActiveModUI();
    if (!modifier || modifier->type != ModifierType::Curve) return;
    modifier->curve.axis = axis;
    ActionModParamChanged();
}

static void ActionMenuDeformCurveAxis() {
    if (!PropsActive || !PropsActive->propDeformCurveAxis) return;
    static PopupMenu* menu = NULL;
    if (!menu) {
        menu = new PopupMenu();
        menu->action = ActionSetDeformCurveAxis;
        const int order[] = { 0, 2, 1, 3, 5, 4 };
        for (int i = 0; i < 6; ++i) menu->Add(kDeformCurveAxes[order[i]], order[i]);
    }
    PropsOpenMenuUnderButton(menu, PropsActive->propDeformCurveAxis->button);
}

// Boolean: elegir la operacion (fila de 3 botones). Cambiarla regenera.
static void ActionBoolOp(int op){ Modifier* mod = ActiveModUI(); if (!mod) return; mod->boolOp = op; ActionModParamChanged(); }
static void ActionBoolIntersect(){ ActionBoolOp(0); }
static void ActionBoolUnion(){ ActionBoolOp(1); }
static void ActionBoolDifference(){ ActionBoolOp(2); }
// ===== target del modificador ARMATURE: SOLO esqueletos. Al elegirlo, la malla se skinnea a ese rig =====
static std::vector<Object*> gArmTargets;
static void CollectArmaturesMenu(Object* node){
    if (!node) return;
    for (size_t i = 0; i < node->Childrens.size(); i++){ Object* c = node->Childrens[i];
        if (c->getType() == ObjectType::armature) gArmTargets.push_back(c);
        CollectArmaturesMenu(c); }
}
static void CreateGroupsFromRig(Mesh* mesh, Object* target) {
    if (!mesh || W3dReadOnlyMeshNotice(mesh, true)) return;
    if (!target || target->getType() != ObjectType::armature) {
        Notify(T("There is no armature"), true);
        return;
    }
    if (!mesh->pendingEdit.empty() && !W3dMeshBinMaterializeEdit(mesh)) return;
    const Armature* rig = static_cast<Armature*>(target);
    std::set<std::string> names;
    for (size_t i = 0; i < mesh->vertexGroups.size(); ++i)
        if (mesh->vertexGroups[i]) names.insert(mesh->vertexGroups[i]->name);
    int added = 0;
    for (size_t b = 0; b < rig->bones.size(); ++b) {
        if (!names.insert(rig->bones[b].name).second) continue;
        if (added == 0) UndoCaptureMeshGeo(mesh);
        mesh->vertexGroups.push_back(new VertexGroup(rig->bones[b].name));
        ++added;
    }
    if (added) {
        mesh->skinIncOk = false;
        W3dMeshMarkEdited(mesh);
        PropsLayoutDirty();
        g_redraw = true;
    }
    char count[24];
    snprintf(count, sizeof count, "%d ", added);
    Notify(std::string(count) + T("vertex groups created"), false);
}

static void GroupsFromActiveArmatureModifier() {
    Modifier* mod = ActiveModUI();
    if (mod && mod->type == ModifierType::Armature)
        CreateGroupsFromRig(static_cast<Mesh*>(ActiveObj), mod->target);
}

void PropsGroupsFromBones() {
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh* mesh = static_cast<Mesh*>(ActiveObj);
    Modifier* mod = ActiveModUI();
    if (mod && mod->type == ModifierType::Armature) {
        GroupsFromActiveArmatureModifier();
        return;
    }
    for (size_t i = 0; i < mesh->modifiers.size(); ++i) {
        mod = mesh->modifiers[i];
        if (mod && mod->type == ModifierType::Armature && mod->target) {
            CreateGroupsFromRig(mesh, mod->target);
            return;
        }
    }
    Object* rig = mesh->skinArmature;
    if (!rig) {
        gArmTargets.clear();
        CollectArmaturesMenu(SceneCollection);
        if (!gArmTargets.empty()) rig = gArmTargets.front();
    }
    CreateGroupsFromRig(mesh, rig);
}
// sincroniza mesh->skinArmature con el target del modificador Armature del stack (o NULL si no hay)
static void UpdateSkinArmature(Mesh* m){
    if (!m) return;
    Object* arm = NULL;
    bool inEdit = ((Object*)m == g_editMesh); // en Edit Mode se respeta "Display in Edit Mode"
    for (size_t i = 0; i < m->modifiers.size(); i++){
        Modifier* md = m->modifiers[i];
        if (md->type != ModifierType::Armature) continue;
        // el modificador MANDA sobre el skinning: target=none, "Display in viewport" OFF, o (en Edit) "Display in
        // Edit Mode" OFF -> NO se deforma (la malla se ve en bind, igual que con target=none).
        if (!md->target || !md->showViewport || (inEdit && !md->showEdit)) arm = NULL;
        else arm = md->target;
        break;
    }
    if ((Object*)m->skinArmature != arm){
        m->skinArmature = (Armature*)arm; m->lastSkinFrame = -999999; g_redraw = true;
        // RIG AUTORADO (Fase 3): al ligar la malla a un armature creado en el editor, preparar el skin
        // (rest + matrices desde head/tail). Sin esto SkinMesh descartaba los huesos (hasSkin=false)
        // y un rig autorado no deformaba. En rigs importados es no-op.
        if (arm) PrepareAuthoredSkin((Armature*)arm);
    }
}
// wrapper publico: lo llama el update por-frame (UpdateActiveEditMesh) para que "Display in viewport/Edit"
// y el cambio de modo (entrar/salir de Edit) actualicen el skinning aunque el panel de Propiedades no este abierto.
void SyncSkinWithModifier(Mesh* m){ UpdateSkinArmature(m); }
static PopupMenu* MenuArmTarget = NULL;
static void ActionPickedArmTarget(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    int idx = id - 1;
    mod->target = (idx >= 0 && idx < (int)gArmTargets.size()) ? gArmTargets[idx] : NULL;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh) UpdateSkinArmature((Mesh*)ActiveObj);
    g_redraw = true;
}
static void ActionMenuArmTarget(){
    if (!PropsActive || !PropsActive->propArmTarget) return;
    if (!MenuArmTarget){ MenuArmTarget = new PopupMenu(); MenuArmTarget->action = ActionPickedArmTarget; }
    MenuArmTarget->Clear();
    MenuArmTarget->Add(T("None"), 0);
    gArmTargets.clear(); CollectArmaturesMenu(SceneCollection);
    for (size_t i = 0; i < gArmTargets.size(); i++)
        MenuArmTarget->Add(gArmTargets[i]->name, 1 + (int)i, (int)IconType::armature);
    PropsOpenMenuUnderButton(MenuArmTarget, PropsActive->propArmTarget->button);
}
// menu "Axis" del Screw: dropdown X/Y/Z (como el modo de rotacion; nada de pestaña rara)
static PopupMenu* MenuScrewAxis = NULL;
static void ActionPickedScrewAxis(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    mod->screwAxis = id; // INTERNO: 0=X, 1=Y interna (la vertical), 2=Z interna
    ActionModParamChanged();
}
static void ActionMenuScrewAxis(){
    if (!PropsActive || !PropsActive->propScrewAxis) return;
    if (!MenuScrewAxis){ MenuScrewAxis = new PopupMenu(); MenuScrewAxis->action = ActionPickedScrewAxis; }
    MenuScrewAxis->Clear();
    // como los ve la persona (Z arriba): la "Y" de la pantalla es la Z interna y la "Z" (la vertical) es la Y interna
    MenuScrewAxis->Add("X", 0); MenuScrewAxis->Add("Y", 2); MenuScrewAxis->Add("Z", 1);
    PropsOpenMenuUnderButton(MenuScrewAxis, PropsActive->propScrewAxis->button);
}
// --- modificador CULLING (PVS por triangulo): metodo (desplegable) + boton Recalcular ---
// "Triangulos (PVS)" es el implementado; "BSP" se LISTA pero deshabilitado (gris) hasta
// que exista. Recalcular re-lee el sidecar <modelo>.pvs.json del .obj de origen.
static PopupMenu* MenuPvsMethod = NULL;
static void ActionPvsPickedMethod(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    if (id == 1) return;              // BSP: pendiente (el item esta gris; esto es el cinturon)
    mod->methodPVS = id;
    ActionModParamChanged();          // re-sincroniza el override (GenerateMeshModified -> W3dPVSSync)
}
static void ActionMenuPvsMethod(){
    if (!PropsActive || !PropsActive->propPvsMethod) return;
    if (!MenuPvsMethod){ MenuPvsMethod = new PopupMenu(); MenuPvsMethod->action = ActionPvsPickedMethod; }
    MenuPvsMethod->Clear();
    MenuPvsMethod->Add(T("Triangles (PVS)"), 0);
    { static bool gBspOff = false;    // *gris == false -> item DESHABILITADO (gris, no clickeable)
      MenuItem* it = MenuPvsMethod->Add(T("BSP (pending)"), 1);
      if (it) it->gray = &gBspOff; }
    PropsOpenMenuUnderButton(MenuPvsMethod, PropsActive->propPvsMethod->button);
}
// --- modificador SCATTER (edit/ScatterMod.h): de donde salen las copias y desde donde de la malla ---
static PopupMenu* MenuScatSource = NULL;
static void ActionPickedScatSource(int id){
    Modifier* mod = ActiveModUI(); if (!mod || id < 0 || id > 3) return;
    if (mod->scatSource != id) {
        mod->scatSource = id;
        mod->target = NULL;        // (un objeto no sirve de coleccion ni al reves)
        mod->scatScene.clear();
    }
    PropsLayoutDirty();
    ActionModParamChanged();
}
static void ActionMenuScatSource(){
    if (!PropsActive || !PropsActive->propScatSource) return;
    if (!MenuScatSource){ MenuScatSource = new PopupMenu(); MenuScatSource->action = ActionPickedScatSource; }
    MenuScatSource->Clear();
    MenuScatSource->Add(T("Object"), ScatterSource::Obj, (int)IconType::object);
    MenuScatSource->Add(T("Collection"), ScatterSource::Coll);
    MenuScatSource->Add(T("Scene"), ScatterSource::Scene);
    MenuScatSource->Add(T("External .w3d"), ScatterSource::Lib, (int)IconType::lib);
    PropsOpenMenuUnderButton(MenuScatSource, PropsActive->propScatSource->button);
}
static const char* ScatSourceName(int s){
    return s == ScatterSource::Coll ? T("Collection") : s == ScatterSource::Scene ? T("Scene")
         : s == ScatterSource::Lib ? T("External .w3d") : T("Object");
}
// el OBJETO (lo que tenga alguna malla) o la COLECCION fuente
static std::vector<Object*> gScatTargets;
static bool ScatHasMesh(Object* o){
    if (!o) return false;
    if (o->getType() == ObjectType::mesh) return true;
    for (size_t i = 0; i < o->Childrens.size(); i++) if (ScatHasMesh(o->Childrens[i])) return true;
    return false;
}
static void CollectScatTargets(Object* node, bool colls, Object* skip){
    if (!node) return;
    for (size_t i = 0; i < node->Childrens.size(); i++){ Object* c = node->Childrens[i];
        if (!c || c == skip) continue;
        const bool isCol = c->getType() == ObjectType::collection;
        if (colls ? isCol : (!isCol && ScatHasMesh(c))) gScatTargets.push_back(c);
        CollectScatTargets(c, colls, skip); }
}
static PopupMenu* MenuScatTarget = NULL;
static const char* ScatCircularCollectionError() {
    return T("The source collection contains the emitter");
}
static void ActionPickedScatTarget(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    const int idx = id - 1;
    Object* target = (idx >= 0 && idx < (int)gScatTargets.size()) ? gScatTargets[(size_t)idx] : NULL;
    if (W3dScatterCircularCollection(mod->scatSource, target, ActiveObj)) {
        Notify(ScatCircularCollectionError(), true);
        return;
    }
    mod->target = target;
    ActionModParamChanged();
}
static void ActionMenuScatTarget(){
    Modifier* mod = ActiveModUI();
    if (!mod || !PropsActive || !PropsActive->propScatTarget) return;
    if (!MenuScatTarget){ MenuScatTarget = new PopupMenu(); MenuScatTarget->action = ActionPickedScatTarget; }
    MenuScatTarget->Clear();
    MenuScatTarget->Add(T("None"), 0);
    gScatTargets.clear();
    CollectScatTargets(SceneCollection, mod->scatSource == ScatterSource::Coll, ActiveObj);
    for (size_t i = 0; i < gScatTargets.size(); i++) {
        Object* target = gScatTargets[i];
        const int icon = W3dScatterCircularCollection(mod->scatSource, target, ActiveObj)
                       ? (int)IconType::notifError : (int)ObjectIcon(target);
        MenuScatTarget->Add(target->name, 1 + (int)i, icon);
    }
    PropsOpenMenuUnderButton(MenuScatTarget, PropsActive->propScatTarget->button);
}
// la ESCENA: del proyecto (fuente Escena) o de la libreria (fuente .w3d externo)
static std::vector<std::string> gScatScenes;
static PopupMenu* MenuScatScene = NULL;
static void ActionPickedScatScene(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    const int idx = id - 1;
    if (idx < 0 || idx >= (int)gScatScenes.size()) return;
    mod->scatScene = gScatScenes[(size_t)idx];
    ActionModParamChanged();
}
static void ActionMenuScatScene(){
    Modifier* mod = ActiveModUI();
    if (!mod || !PropsActive || !PropsActive->propScatScene) return;
    if (!MenuScatScene){ MenuScatScene = new PopupMenu(); MenuScatScene->action = ActionPickedScatScene; }
    MenuScatScene->Clear();
    gScatScenes.clear();
    if (mod->scatSource == ScatterSource::Lib) W3dLibsElements(mod->scatLib, W3D_LIB_SCENE, gScatScenes);
    else {
        const std::vector<W3dRootRow>& rows = W3dRoots();
        for (size_t i = 0; i < rows.size(); i++) if (W3dRootClass(rows[i].type) == W3D_ROOT_SCENE) gScatScenes.push_back(rows[i].name);
    }
    for (size_t i = 0; i < gScatScenes.size(); i++) {
        MenuItem* it = MenuScatScene->Add(gScatScenes[i], 1 + (int)i);
        if (it) it->green = (gScatScenes[i] == mod->scatScene);
    }
    PropsOpenMenuUnderButton(MenuScatScene, PropsActive->propScatScene->button);
}
// la LIBRERIA: las vinculadas + "Link .w3d..." (la vincula con undo, como el proxy)
static PopupMenu* MenuScatLib = NULL;
static void ScatUseLib(const std::string& lib){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    mod->scatLib = lib;
    mod->scatScene.clear();   // (la primera escena de la libreria)
    PropsLayoutDirty();
    ActionModParamChanged();
}
static void ScatPickedLibFile(const std::string& path){
    std::string reason;
    if (W3dExtLibLink(path, &reason)) { if (W3dLibsCount() > 0) ScatUseLib(W3dLibsRow(W3dLibsCount() - 1).name); return; }
    for (int i = 0; i < W3dLibsCount(); i++)   // (ya vinculada: se usa esa)
        if (W3dLibsDiskPath(i) == path) { ScatUseLib(W3dLibsRow(i).name); return; }
    Notify(std::string(T("Not linked")) + ": " + T(reason.c_str()), true);
}
static void ActionPickedScatLib(int id){
    if (id == 1000) { OpenFileBrowser(T("Link .w3d..."), T("Link"), ".w3d", ScatPickedLibFile, false); return; }
    if (id < 1 || id > W3dLibsCount()) return;
    ScatUseLib(W3dLibsRow(id - 1).name);
}
static void ActionMenuScatLib(){
    Modifier* mod = ActiveModUI();
    if (!mod || !PropsActive || !PropsActive->propScatLib) return;
    if (!MenuScatLib){ MenuScatLib = new PopupMenu(); MenuScatLib->action = ActionPickedScatLib; }
    MenuScatLib->Clear();
    for (int i = 0; i < W3dLibsCount(); i++) {
        if (W3dLibsRow(i).directory) continue; // raw folders have no prefabs
        const bool current = (W3dLibsRow(i).name == mod->scatLib);
        MenuItem* it = MenuScatLib->Add(W3dLibsRow(i).name, i + 1, current ? (int)IconType::notifOk : (int)IconType::lib);
        if (it) it->green = current;
    }
    MenuScatLib->Add(T("Link .w3d..."), 1000, (int)IconType::lib);
    PropsOpenMenuUnderButton(MenuScatLib, PropsActive->propScatLib->button);
}
// DESDE DONDE de la malla
static PopupMenu* MenuScatEmit = NULL;
static void ActionPickedScatEmit(int id){ Modifier* mod = ActiveModUI(); if (!mod || id < 0 || id > 3) return; mod->scatEmit = id; ActionModParamChanged(); }
static const char* ScatEmitName(int e){
    return e == ScatterEmit::Verts ? T("Vertices") : e == ScatterEmit::Edges ? T("Edges")
         : e == ScatterEmit::FaceCenters ? T("Face Centers") : T("Faces (anywhere)");
}
static void ActionMenuScatEmit(){
    if (!PropsActive || !PropsActive->propScatEmit) return;
    if (!MenuScatEmit){ MenuScatEmit = new PopupMenu(); MenuScatEmit->action = ActionPickedScatEmit; }
    MenuScatEmit->Clear();
    for (int e = 0; e < 4; e++) MenuScatEmit->Add(ScatEmitName(e), e);
    PropsOpenMenuUnderButton(MenuScatEmit, PropsActive->propScatEmit->button);
}
// el MODO: Unida (una malla) | Instancias (un dibujo por copia, sin memoria por copia)
static void ActionScatMode(int mode){ Modifier* mod = ActiveModUI(); if (!mod) return; mod->scatMode = mode; ActionModParamChanged(); }
static void ActionScatMerged(){ ActionScatMode(0); }
static void ActionScatInstances(){ ActionScatMode(1); }
static void ActionPvsRecalculate(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    extern int W3dPVSRecalculate(Mesh*);   // libs/Whisk3DCore/edit/MeshEdit.cpp
    int n = W3dPVSRecalculate((Mesh*)ActiveObj);
    g_redraw = true;
    if (n > 0) Notify(T("PVS recalculated"), false);
    else       Notify(T("PVS: <model>.pvs.json is missing next to the source .obj"), true);
}
// --- PATH del modificador Oclusion: dropdown con las Curve de la escena (el riel) y las
// mallas de SOLO ARISTAS (Add > Path). El nodo activo lo elige el motor siguiendo el path. ---
static PopupMenu* MenuPvsPath = NULL;
static std::vector<std::string> g_pvsPathNames;   // id-2 -> nombre (0=None, 1..: candidatos)
static void PvsPathCandidates(Object* o){
    if (!o) return;
    // El selector de rieles solo lista curvas, el tipo que crea Add > Path.
    if (o->getType() == ObjectType::curve) g_pvsPathNames.push_back(o->name);
    for (size_t i = 0; i < o->Childrens.size(); i++) PvsPathCandidates(o->Childrens[i]);
}
static void ActionPickedPvsPath(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    if (id == 0) mod->pathName.clear();
    else if (id - 1 < (int)g_pvsPathNames.size()) mod->pathName = g_pvsPathNames[id - 1];
    if (PropsActive && PropsActive->propPvsPath)
        PropsActive->propPvsPath->button->text = mod->pathName.empty() ? std::string(T("None")) : mod->pathName;
    g_redraw = true;
}
static void ActionMenuPvsPath(){
    if (!PropsActive || !PropsActive->propPvsPath) return;
    if (!MenuPvsPath){ MenuPvsPath = new PopupMenu(); MenuPvsPath->action = ActionPickedPvsPath; }
    MenuPvsPath->Clear();
    MenuPvsPath->Add(T("None"), 0, IconType::notifError);
    g_pvsPathNames.clear();
    PvsPathCandidates(SceneCollection);
    for (size_t i = 0; i < g_pvsPathNames.size(); i++)
        MenuPvsPath->Add(g_pvsPathNames[i], 1 + (int)i, IconType::curve);
    PropsOpenMenuUnderButton(MenuPvsPath, PropsActive->propPvsPath->button);
}
// --- RAMAS del path (dropdown con toggles): que componentes del path participan del
// nodo-mas-cercano (la rama del bonus no sirve al nivel principal y viceversa). ---
static PopupMenu* MenuPvsBranches = NULL;
static Curve* PvsModCurve(Modifier* mod){
    if (!mod || mod->pathName.empty()) return NULL;
    Object* o = FindObjectByName(SceneCollection, mod->pathName);
    return (o && o->getType() == ObjectType::curve) ? (Curve*)o : NULL;
}
static void ActionPvsBranchToggle(int id){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    Curve* cv = PvsModCurve(mod); if (!cv) return;
    if ((int)mod->branchesOn.size() < cv->nBranches) mod->branchesOn.resize(cv->nBranches, 1);  // default: todas ON
    if (id >= 0 && id < (int)mod->branchesOn.size()) mod->branchesOn[id] = !mod->branchesOn[id];
    g_redraw = true;
}
static void ActionMenuPvsBranches(){
    Modifier* mod = ActiveModUI(); if (!mod || !PropsActive || !PropsActive->propPvsBranches) return;
    Curve* cv = PvsModCurve(mod); if (!cv) return;
    if ((int)mod->branchesOn.size() < cv->nBranches) mod->branchesOn.resize(cv->nBranches, 1);
    if (!MenuPvsBranches){ MenuPvsBranches = new PopupMenu(); MenuPvsBranches->action = ActionPvsBranchToggle; }
    MenuPvsBranches->Clear();
    char lbl[64];
    for (int r = 0; r < cv->nBranches; r++) {
        snprintf(lbl, sizeof(lbl), T("Branch %d"), r + 1);
        MenuPvsBranches->Add(lbl, r, IconType::curve)->green = (mod->branchesOn[r] != 0);
    }
    PropsOpenMenuUnderButton(MenuPvsBranches, PropsActive->propPvsBranches->button);
}

// "Nodo actual" del modificador Oclusion (0 = malla completa). En PLAY (o volando con
// "solo camara activa" apagado) lo pisa el motor; editarlo a mano sirve en pausa.
static float g_pvsNodeF = 0.0f;
static void ActionPvsNodeChanged(){
    Modifier* mod = ActiveModUI(); if (!mod) return;
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    mod->sectorPVS = (int)(g_pvsNodeF + 0.5f);
    extern void W3dPVSSync(Mesh*);
    W3dPVSSync((Mesh*)ActiveObj);
    g_redraw = true;
}

// "Apply Modifier": hornea la malla generada en la editable + saca el modificador del stack
void PropsApplyMeshModifier(){
    if (!ActiveObj || ActiveObj->getType()!=ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, true)) return;   // (hornear toca la geometria: la del recurso)
    // un SCATTER en modo instancias: cada copia pasa a ser un objeto (la malla no cambia)
    { Mesh* mm = (Mesh*)ActiveObj;
      Modifier* am = (mm->activeModifier >= 0 && mm->activeModifier < (int)mm->modifiers.size()) ? mm->modifiers[(size_t)mm->activeModifier] : NULL;
      if (am && am->type == ModifierType::Scatter && W3dScatterCircularCollection(am->scatSource, am->target, mm)) {
          Notify(ScatCircularCollectionError(), true);
          return;
      }
      if (am && am->type == ModifierType::Scatter && am->scatMode == 1) {
          const int n = W3dScatterApplyAsObjects(mm);
          if (n >= 0) {
              PropsLayoutDirty(); g_redraw = true;
              char b[160]; snprintf(b, sizeof b, T("Scatter: %d copies are now objects"), n);
              Notify(b, false);
          }
          return;
      } }
    Mesh* mesh = (Mesh*)ActiveObj;
    const size_t before = mesh->modifiers.size();
    mesh->ApplyActiveModifier();
    SelInModifierList();
    PropsLayoutDirty(); g_redraw = true;
    if (mesh->modifiers.size() < before) Notify(T("Modifier applied"), false);
    else Notify(T("Could not apply modifier"), true);
}

// "Optimize Vertex Groups" (1 hueso por vertice): DESTRUCTIVO -> confirmar antes. ConfirmPopup::onYes no lleva
// argumentos -> se guarda la malla objetivo en un estatico (mismo patron que el export).
static Mesh* g_pendingOptVGMesh = NULL;
static void DoOptimizeVG(){
    if (!g_pendingOptVGMesh) return;
    extern void OptimizeVertexGroups1Bone(Mesh*); // libs/Whisk3DCore/edit/MeshEdit.cpp
    OptimizeVertexGroups1Bone(g_pendingOptVGMesh);
    g_pendingOptVGMesh = NULL;
    g_redraw = true;
    Notify(T("Vertex groups optimized (1 bone/vertex)"), false);
}
static void ActionOptimizeVertexGroups(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, true)) return;
    g_pendingOptVGMesh = (Mesh*)ActiveObj;
    if (!confirmPopup) confirmPopup = new ConfirmPopup();
    confirmPopup->Open(T("This will modify the vertex groups and simplify them to 1 bone per vertex (faster skinning). Some data may be lost."), DoOptimizeVG);
}

bool PropsIsDisplacementTextureMenu(const PopupMenu* menu) {
    return menu && menu == MenuDisplaceTextures;
}

std::string PropsDisplacementTextureKey(size_t index) {
    return index < g_displaceTextureKeys.size() ? g_displaceTextureKeys[index] : std::string();
}

void Properties::BuildMeshModifierGroups() {
    // ===== pestania "Modifiers" (mesh): la lista de materiales con sus controles laterales =====
    propModifiers = new GroupPropertie(T("Modifiers"));
    propModifiers->valueWidth = 0.30f;
    propListModifiers = new PropListMeshParts(T("Modifiers"));
    propListModifiers->mode = 3;                              // 3 = stack de modificadores (mesh->modifiers)
    propListModifiers->SetCollectionActions(ActionModifierUp, ActionModifierDown, ActionRemoveModifier, ActionMenuAddModifier);
    propListModifiers->sideBtn[3]->help = "Add";
    propListModifiers->opReadOnly = ModifierStackReadOnly;
    propListModifiers->AddExtra("Duplicate Modifier", DuplicateMeshModifier, IconType::copy, false);
    propListModifiers->SetModifierClipboard(CopyMeshModifier, CopyAllMeshModifiers, PasteMeshModifiers, CanPasteMeshModifiers);
    propModifiers->properties.push_back(propListModifiers);
    propRowMod = new PropButtonRow();
    Button* bAddMod = propRowMod->Add(T("Add"), ActionMenuAddModifier, (int)IconType::plus);
    bAddMod->dropdown = true; bAddMod->visible = false;
    propModifiers->properties.push_back(propRowMod);

    // (lo que genera un PROXY: sus modificadores son de la libreria; se ve solo entonces)
    propLblModsLib = new PropLabel(T("It belongs to a library (read-only): open the library to edit it"), true /*wrap*/);
    propLblModsLib->hidden = true;
    propModifiers->properties.push_back(propLblModsLib);
    GroupProperties.push_back(propModifiers);

    // ===== 2da tarjeta: props del modificador SELECCIONADO. Por ahora las del MIRROR (bindeadas al modificador
    // activo en UpdateTabs); otros tipos muestran "(no properties yet)". Solo visible con un modificador. =====
    propModifierProps = new GroupPropertie(T("Modifier"));
    propModifierProps->valueWidth = 0.55f;
    // Visibilidad (TODOS los modificadores): en el viewport (OFF = nunca se calcula) y en Edit Mode (OFF = edicion
    // rapida en N95, se recalcula al salir). onChange regenera la malla.
    propModShowViewport = new PropBool(T("Display in Viewport")); propModShowViewport->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propModShowViewport);
    propModShowEdit = new PropBool(T("Display in Edit Mode")); propModShowEdit->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propModShowEdit);
    propModEmpty = new PropLabel(T("(no properties yet)"));
    propModifierProps->properties.push_back(propModEmpty);
    // Mirror: ejes X/Y/Z
    propMirX = new PropBool(T("Mirror X")); propMirX->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propMirX);
    propMirY = new PropBool(T("Mirror Y")); propMirY->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propMirY);
    propMirZ = new PropBool(T("Mirror Z")); propMirZ->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propMirZ);
    // Mirror Object (target: cualquier objeto; su posicion+rotacion define el plano)
    propMirTarget = new PropButton(T("Mirror Object"), IconType::object);
    propMirTarget->button->dropdown = true; propMirTarget->action = ActionMenuModTarget;
    propModifierProps->properties.push_back(propMirTarget);
    // ARRAY: copias + desplazamiento relativo (factor del tamano) / constante (metros) + objeto de desplazamiento + soldar
    propArrCount = new PropFloat(T("Count")); propArrCount->SetRange(1.0f, 10000.0f); propArrCount->integer = true;
    propArrCount->fineStep = 1.0f; propArrCount->thickStep = 5.0f; propArrCount->dragStep = 0.2f; propArrCount->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propArrCount);
    propArrRelOn = new PropBool(T("Relative Offset")); propArrRelOn->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propArrRelOn);
    { PropFloat** rel[3] = { &propArrRelX, &propArrRelY, &propArrRelZ }; const char* et[3] = { "Factor X", "Y", "Z" };
      for (int k = 0; k < 3; k++) { PropFloat* f = new PropFloat(k == 0 ? T(et[k]) : et[k]); f->SetRange(-1000.0f, 1000.0f);
          f->fineStep = 0.1f; f->thickStep = 1.0f; f->dragStep = 0.01f; f->onChange = ActionModParamChanged;
          propModifierProps->properties.push_back(f); *rel[k] = f; } }
    propArrConstOn = new PropBool(T("Constant Offset")); propArrConstOn->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propArrConstOn);
    { PropFloat** cst[3] = { &propArrConstX, &propArrConstY, &propArrConstZ }; const char* et[3] = { "Distance X", "Y", "Z" };
      for (int k = 0; k < 3; k++) { PropFloat* f = new PropFloat(k == 0 ? T(et[k]) : et[k], "m"); f->SetRange(-100000.0f, 100000.0f);
          f->fineStep = 0.1f; f->thickStep = 1.0f; f->dragStep = 0.01f; f->onChange = ActionModParamChanged;
          propModifierProps->properties.push_back(f); *cst[k] = f; } }
    propArrTarget = new PropButton(T("Object Offset"), IconType::object);
    propArrTarget->button->dropdown = true; propArrTarget->action = ActionMenuModTarget;
    propModifierProps->properties.push_back(propArrTarget);
    propArrMerge = new PropBool(T("Merge")); propArrMerge->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propArrMerge);
    propArrMergeDist = new PropFloat(T("Merge Distance"), "m"); propArrMergeDist->SetRange(0.0f, 100.0f);
    propArrMergeDist->fineStep = 0.001f; propArrMergeDist->thickStep = 0.01f; propArrMergeDist->dragStep = 0.0005f; propArrMergeDist->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propArrMergeDist);

    propDeformCurveTarget = new PropButton(T("Curve"), IconType::curve);
    propDeformCurveAxis = new PropButton(T("Deform Axis"));
    propDeformCurveTarget->withLabel = propDeformCurveAxis->withLabel = true;
    propDeformCurveTarget->button->dropdown = propDeformCurveAxis->button->dropdown = true;
    propDeformCurveTarget->action = ActionMenuModTarget;
    propDeformCurveAxis->action = ActionMenuDeformCurveAxis;
    propModifierProps->properties.push_back(propDeformCurveTarget);
    propModifierProps->properties.push_back(propDeformCurveAxis);
    propDeformCurveBounds = new PropBool(T("Use Mesh Bounds"));
    propDeformCurveStretch = new PropBool(T("Stretch to Curve"));
    propDeformCurveRadius = new PropBool(T("Use Curve Radius"));
    PropBool* curveOptions[] = { propDeformCurveBounds, propDeformCurveStretch, propDeformCurveRadius };
    for (size_t i = 0; i < sizeof(curveOptions)/sizeof(curveOptions[0]); ++i) {
        curveOptions[i]->onChange = ActionModParamChanged;
        propModifierProps->properties.push_back(curveOptions[i]);
    }
    // Boolean: la operacion como fila de 3 (la activa se pinta en verde, como un toggle) + el objeto
    propBoolOp = new PropButtonRow();
    propBoolOp->Add(T("Intersect"),  ActionBoolIntersect);
    propBoolOp->Add(T("Union"),      ActionBoolUnion);
    propBoolOp->Add(T("Difference"), ActionBoolDifference);
    propModifierProps->properties.push_back(propBoolOp);
    propBoolTarget = new PropButton(T("Object"), IconType::object);
    propBoolTarget->button->dropdown = true; propBoolTarget->action = ActionMenuModTarget;
    propModifierProps->properties.push_back(propBoolTarget);
    // Armature: target (dropdown solo esqueletos). La malla se deforma (skinning) al rig elegido.
    propArmTarget = new PropButton(T("Target"), IconType::armature);
    propArmTarget->button->dropdown = true; propArmTarget->action = ActionMenuArmTarget;
    propModifierProps->properties.push_back(propArmTarget);
    propGroupsFromBones = new PropButton(T("Groups from bones"), IconType::armature);
    propGroupsFromBones->action = GroupsFromActiveArmatureModifier;
    propModifierProps->properties.push_back(propGroupsFromBones);
    // Merge (soldar los verts del plano) + distancia
    propMirMerge = new PropBool(T("Merge")); propMirMerge->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propMirMerge);
    propMirDist = new PropFloat(T("Merge Distance"), "m"); propMirDist->onChange = ActionModParamChanged;
    propMirDist->SetRange(0.0f, 1.0f); propMirDist->fineStep = 0.0001f; propMirDist->dragStep = 0.0005f;
    propModifierProps->properties.push_back(propMirDist);
    // Clipping (edit-time): clampea los verts al plano al moverlos y, una vez pegados, los deja pegados (arranca ON)
    propMirClip = new PropBool(T("Clipping")); propMirClip->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propMirClip);
    // Subdivision Surface: modo Simple (OFF = Catmull-Clark, suaviza) + niveles viewport/render (enteros 0..6)
    propSubSimple = new PropBool(T("Simple")); propSubSimple->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propSubSimple);
    propSubLevel = new PropFloat(T("Levels Viewport")); propSubLevel->onChange = ActionModParamChanged;
    propSubLevel->SetRange(0.0f, 6.0f); propSubLevel->integer = true; propModifierProps->properties.push_back(propSubLevel);
    propSubRender = new PropFloat(T("Render")); propSubRender->onChange = ActionModParamChanged;
    propSubRender->SetRange(0.0f, 6.0f); propSubRender->integer = true; propModifierProps->properties.push_back(propSubRender);
    propWireThickness = new PropFloat(T("Thickness"));
    propWireThickness->SetRange(0.0f, 1000.0f);
    propWireThickness->fineStep = 0.001f; propWireThickness->dragStep = 0.005f;
    propWireOffset = new PropFloat(T("Offset"));
    propWireOffset->SetRange(-1.0f, 1.0f);
    propWireBoundary = new PropBool(T("Boundary"));
    propWireReplace = new PropBool(T("Replace Original"));
    propWireEven = new PropBool(T("Even Thickness"));
    propWireRelative = new PropBool(T("Relative Thickness"));
    propWireThickness->onChange = propWireOffset->onChange = ActionWireframeChanged;
    propWireBoundary->onChange = propWireReplace->onChange = propWireEven->onChange =
        propWireRelative->onChange = ActionWireframeChanged;
    PropertieBase* wireFields[] = { propWireThickness, propWireOffset, propWireBoundary,
        propWireReplace, propWireEven, propWireRelative };
    for (size_t i = 0; i < sizeof(wireFields)/sizeof(wireFields[0]); ++i)
        propModifierProps->properties.push_back(wireFields[i]);
    propDisplaceTexture = new PropButton(T("Texture"));
    propDisplaceCoords = new PropButton(T("Coordinates"));
    propDisplaceDirection = new PropButton(T("Direction"));
    propDisplaceGroup = new PropButton(T("Vertex Group"));
    propDisplaceTexture->button->icon = IconType::texture;
    propDisplaceTexture->action = OpenDisplaceTexture;
    propDisplaceCoords->action = OpenDisplaceCoords;
    propDisplaceDirection->action = OpenDisplaceDirection;
    propDisplaceGroup->action = OpenDisplaceGroup;
    PropButton* displacementSelectors[] = { propDisplaceTexture, propDisplaceCoords, propDisplaceDirection, propDisplaceGroup };
    for (size_t i = 0; i < sizeof(displacementSelectors)/sizeof(displacementSelectors[0]); ++i) {
        displacementSelectors[i]->withLabel = true;
        displacementSelectors[i]->button->dropdown = true;
        displacementSelectors[i]->hidden = true;
    }
    propDisplaceStrength = new PropFloat(T("Strength"));
    propDisplaceStrength->SetRange(-1000.0f, 1000.0f);
    propDisplaceStrength->fineStep = 0.001f; propDisplaceStrength->dragStep = 0.005f;
    propDisplaceMidlevel = new PropFloat(T("Midlevel"));
    propDisplaceMidlevel->SetRange(0.0f, 1.0f);
    propDisplaceMidlevel->fineStep = 0.001f; propDisplaceMidlevel->dragStep = 0.005f;
    propDisplaceInvert = new PropBool(T("Invert Vertex Group"));
    propDisplaceStrength->onChange = propDisplaceMidlevel->onChange = propDisplaceInvert->onChange = ActionDisplaceChanged;
    PropertieBase* displacementFields[] = { propDisplaceTexture, propDisplaceCoords, propDisplaceDirection,
        propDisplaceStrength, propDisplaceMidlevel, propDisplaceGroup, propDisplaceInvert };
    for (size_t i = 0; i < sizeof(displacementFields)/sizeof(displacementFields[0]); ++i)
        propModifierProps->properties.push_back(displacementFields[i]);
    propDecMode = new PropButton(T("Mode"));
    propDecAxis = new PropButton(T("Axis"));
    propDecGroup = new PropButton(T("Vertex Group"));
    propDecMode->action = OpenDecimateMode;
    propDecAxis->action = OpenDecimateAxis;
    propDecGroup->action = OpenDecimateGroup;
    propDecMode->withLabel = propDecAxis->withLabel = propDecGroup->withLabel = true;
    propDecMode->button->dropdown = propDecAxis->button->dropdown = propDecGroup->button->dropdown = true;
    propDecRatio = new PropFloat(T("Ratio"));
    propDecIterations = new PropFloat(T("Iterations"));
    propDecAngle = new PropFloat(T("Angle Limit"), "\xc2\xb0");
    propDecFactor = new PropFloat(T("Factor"));
    propDecRatio->SetRange(0.0f, 1.0f);
    propDecRatio->fineStep = 0.01f;
    propDecRatio->dragStep = 0.005f;
    propDecIterations->SetRange(0.0f, 100.0f);
    propDecIterations->integer = true;
    propDecIterations->fineStep = 1.0f;
    propDecIterations->thickStep = 2.0f;
    propDecAngle->SetRange(0.0f, 180.0f);
    propDecFactor->SetRange(0.0f, 1000.0f);
    propDecRatio->onChange = propDecIterations->onChange = propDecAngle->onChange =
        propDecFactor->onChange = ActionDecimateChanged;
    propDecSymmetry = new PropBool(T("Symmetry"));
    propDecTriangulate = new PropBool(T("Triangulate"));
    propDecInvert = new PropBool(T("Invert Vertex Group"));
    propDecSymmetry->onChange = propDecTriangulate->onChange = propDecInvert->onChange = ActionDecimateChanged;
    PropertieBase* decimateFields[] = { propDecMode, propDecRatio, propDecSymmetry, propDecAxis,
        propDecTriangulate, propDecGroup, propDecInvert, propDecFactor, propDecIterations, propDecAngle };
    for (size_t i = 0; i < sizeof(decimateFields)/sizeof(decimateFields[0]); i++)
        propModifierProps->properties.push_back(decimateFields[i]);
    const char* planarLabels[] = { "Delimit Normals", "Compare Materials", "Compare Seam",
        "Compare Sharp", "Compare UVs", "All Boundaries" };
    for (int i = 0; i < 6; i++) {
        propDecPlanar[i] = new PropBool(T(planarLabels[i]));
        propDecPlanar[i]->onChange = ActionDecimateChanged;
        propModifierProps->properties.push_back(propDecPlanar[i]);
    }
    propDecFaces = new PropLabel("");
    propModifierProps->properties.push_back(propDecFaces);
    // Screw: angle (grados), screw (subida por el eje), steps viewport/render, eje (dropdown), stretch U/V (UV)
    propScrewAngle = new PropFloat(T("Angle"), "\xc2\xb0"); propScrewAngle->onChange = ActionModParamChanged;
    propScrewAngle->SetRange(-3600.0f, 3600.0f); propModifierProps->properties.push_back(propScrewAngle);
    propScrewHeight = new PropFloat(T("Screw"), "m"); propScrewHeight->onChange = ActionModParamChanged;
    propScrewHeight->SetRange(-1000.0f, 1000.0f); propModifierProps->properties.push_back(propScrewHeight);
    propScrewAxis = new PropButton(T("Axis")); propScrewAxis->button->dropdown = true; propScrewAxis->action = ActionMenuScrewAxis;
    propModifierProps->properties.push_back(propScrewAxis);
    propScrewSteps = new PropFloat(T("Steps Viewport")); propScrewSteps->onChange = ActionModParamChanged;
    propScrewSteps->SetRange(2.0f, 512.0f); propScrewSteps->integer = true; propModifierProps->properties.push_back(propScrewSteps);
    propScrewRender = new PropFloat(T("Render")); propScrewRender->onChange = ActionModParamChanged;
    propScrewRender->SetRange(2.0f, 512.0f); propScrewRender->integer = true; propModifierProps->properties.push_back(propScrewRender);
    propScrewStretchU = new PropBool(T("Stretch U")); propScrewStretchU->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScrewStretchU);
    propScrewStretchV = new PropBool(T("Stretch V")); propScrewStretchV->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScrewStretchV);
    propScrewSmooth = new PropBool(T("Smooth")); propScrewSmooth->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScrewSmooth);
    propScrewMerge = new PropBool(T("Merge")); propScrewMerge->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScrewMerge);
    propScrewFlip = new PropBool(T("Flip Normals")); propScrewFlip->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScrewFlip);
    // "Optimize Vertex Groups" (SOLO modificador Armature): colapsa a 1 hueso por vertice -> skinning mucho mas
    // rapido en el N95 (destructivo -> pide confirmacion). Se oculta salvo en el Armature (ActualizarPropiedades).
    propBtnOptVG = new PropButton(T("Optimize Vertex Groups"));
    propBtnOptVG->action = ActionOptimizeVertexGroups;
    propModifierProps->properties.push_back(propBtnOptVG);
    // Culling (PVS por triangulo): metodo (desplegable) + Recalcular + info del sidecar
    propPvsMethod = new PropButton(T("Method")); propPvsMethod->button->dropdown = true;
    propPvsMethod->action = ActionMenuPvsMethod;
    propModifierProps->properties.push_back(propPvsMethod);
    propPvsRecalc = new PropButton(T("Recalculate"));
    propPvsRecalc->action = ActionPvsRecalculate;
    propModifierProps->properties.push_back(propPvsRecalc);
    propPvsInfo = new PropLabel("");   // "N sectores, sector activo S" / "sin .pvs.json"
    propModifierProps->properties.push_back(propPvsInfo);
    // SCATTER: de donde (objeto/coleccion/escena/.w3d) + cual, desde donde de la malla, cuantas, semilla, escala / giro /
    // inclinacion al azar, alinear a la normal, corrimiento, el modo (Unida | Instancias) y si el emisor se ve
    propScatSource = new PropButton(T("Source")); propScatSource->button->dropdown = true; propScatSource->action = ActionMenuScatSource;
    propModifierProps->properties.push_back(propScatSource);
    propScatTarget = new PropButton(T("Object"), IconType::object); propScatTarget->button->dropdown = true;
    propScatTarget->action = ActionMenuScatTarget; propModifierProps->properties.push_back(propScatTarget);
    propScatLib = new PropButton(T("Library"), IconType::lib); propScatLib->button->dropdown = true;
    propScatLib->action = ActionMenuScatLib; propModifierProps->properties.push_back(propScatLib);
    propScatScene = new PropButton(T("Scene")); propScatScene->button->dropdown = true;
    propScatScene->action = ActionMenuScatScene; propModifierProps->properties.push_back(propScatScene);
    propScatEmit = new PropButton(T("Emit From")); propScatEmit->button->dropdown = true;
    propScatEmit->action = ActionMenuScatEmit; propModifierProps->properties.push_back(propScatEmit);
    propScatCount = new PropFloat(T("Count")); propScatCount->SetRange(0.0f, 1000000.0f); propScatCount->integer = true;
    propScatCount->fineStep = 1.0f; propScatCount->thickStep = 10.0f; propScatCount->dragStep = 1.0f; propScatCount->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatCount);
    propScatSeed = new PropFloat(T("Seed")); propScatSeed->SetRange(0.0f, 1000000.0f); propScatSeed->integer = true;
    propScatSeed->fineStep = 1.0f; propScatSeed->thickStep = 10.0f; propScatSeed->dragStep = 0.2f; propScatSeed->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatSeed);
    propScatScale = new PropFloat(T("Scale")); propScatScale->SetRange(0.0f, 1000.0f);
    propScatScale->fineStep = 0.01f; propScatScale->thickStep = 0.1f; propScatScale->dragStep = 0.005f; propScatScale->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatScale);
    propScatScaleRand = new PropFloat(T("Random Scale")); propScatScaleRand->SetRange(0.0f, 1.0f);
    propScatScaleRand->fineStep = 0.01f; propScatScaleRand->thickStep = 0.1f; propScatScaleRand->dragStep = 0.005f; propScatScaleRand->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatScaleRand);
    propScatAlign = new PropBool(T("Align to Normal")); propScatAlign->onChange = ActionModParamChanged; propModifierProps->properties.push_back(propScatAlign);
    propScatRotRand = new PropFloat(T("Random Rotation")); propScatRotRand->SetRange(0.0f, 1.0f);
    propScatRotRand->fineStep = 0.01f; propScatRotRand->thickStep = 0.1f; propScatRotRand->dragStep = 0.005f; propScatRotRand->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatRotRand);
    propScatTilt = new PropFloat(T("Random Tilt"), "\xc2\xb0"); propScatTilt->SetRange(0.0f, 180.0f);
    propScatTilt->fineStep = 1.0f; propScatTilt->thickStep = 10.0f; propScatTilt->dragStep = 0.5f; propScatTilt->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatTilt);
    propScatOffset = new PropFloat(T("Offset"), "m"); propScatOffset->SetRange(-1000.0f, 1000.0f);
    propScatOffset->fineStep = 0.01f; propScatOffset->thickStep = 0.1f; propScatOffset->dragStep = 0.005f; propScatOffset->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatOffset);
    propScatMode = new PropButtonRow();
    propScatMode->Add(T("Merged"), ActionScatMerged);
    propScatMode->Add(T("Instances"), ActionScatInstances);
    propModifierProps->properties.push_back(propScatMode);
    propScatShowEmitter = new PropBool(T("Show Emitter")); propScatShowEmitter->onChange = ActionModParamChanged;
    propModifierProps->properties.push_back(propScatShowEmitter);
    propScatInfo = new PropLabel("");   // "N copias de M fuentes"
    propModifierProps->properties.push_back(propScatInfo);
    // PATH del recorrido (el motor elige el nodo solo) + desde que ojo + nodo actual
    propPvsPath = new PropButton(T("Path"), IconType::curve);
    propPvsPath->button->dropdown = true;
    propPvsPath->action = ActionMenuPvsPath;
    propModifierProps->properties.push_back(propPvsPath);
    propPvsOnlyCam = new PropBool(T("Only active camera"));   // OFF = la vista libre manda (demo A/B volando)
    propModifierProps->properties.push_back(propPvsOnlyCam);
    propPvsBranches = new PropButton(T("Branches"), IconType::curve);   // toggles: que ramas del path participan
    propPvsBranches->button->dropdown = true;
    propPvsBranches->action = ActionMenuPvsBranches;
    propModifierProps->properties.push_back(propPvsBranches);
    propPvsNode = new PropFloat(T("Current node"));
    propPvsNode->integer = true; propPvsNode->fineStep = 1.0f; propPvsNode->dragStep = 1.0f;
    propPvsNode->onChange = ActionPvsNodeChanged;
    propPvsNode->value = NULL;   // se bindea con un Oclusion seleccionado
    propModifierProps->properties.push_back(propPvsNode);
    // Apply Modifier (cualquier modificador): hornea la malla generada en la editable
    propBtnApplyMod = new PropButton(T("Apply Modifier"));
    propBtnApplyMod->action = PropsApplyMeshModifier;
    propModifierProps->properties.push_back(propBtnApplyMod);
    GroupProperties.push_back(propModifierProps);
}

void Properties::UpdateMeshModifierGroups(bool modsTab) {
    // La selección pertenece a la malla, también al cambiar de objeto o restaurar el stack.
    if (propModifiers) propModifiers->visible = modsTab;
    Mesh* mm = modsTab ? (Mesh*)ActiveObj : NULL;
    const int nm = mm ? (int)mm->modifiers.size() : 0;
    const int activeMod = nm ? (std::max)(0, (std::min)(mm->activeModifier, nm - 1)) : -1;
    if (mm) mm->activeModifier = activeMod;
    if (propListModifiers && (propListModifiers->mesh != mm || propListModifiers->selectIndex != activeMod)) {
        propListModifiers->mesh = mm;
        propListModifiers->selectIndex = activeMod;
        propListModifiers->FitWindow();
        PropsLayoutDirty();
    }
    if (modsTab) {
        const bool hasSel = activeMod >= 0;
        Modifier* mod = hasSel ? mm->modifiers[activeMod] : NULL;
        bool isMirror = (mod && mod->type == ModifierType::Mirror);
        bool isSub    = (mod && mod->type == ModifierType::SubdivisionSurface);
        bool isScrew  = (mod && mod->type == ModifierType::Screw);
        bool isPvs    = (mod && mod->type == ModifierType::CullingTri);
        if (propModifierProps) {
            propModifierProps->visible = hasSel;             // 2da tarjeta: solo con un modificador seleccionado
            if (mod) propModifierProps->name = mod->name;    // titulo = su nombre
        }
        // props del MIRROR: bindeadas al modificador activo (value=NULL las OCULTA -> solo se ven en un Mirror).
        // display toggles: para CUALQUIER modificador seleccionado (no solo Mirror)
        if (propModShowViewport) propModShowViewport->value = hasSel ? &mod->showViewport : NULL;
        if (propModShowEdit)     propModShowEdit->value     = hasSel ? &mod->showEdit : NULL;
        bool isBool   = (mod && mod->type == ModifierType::Boolean);
        bool isArray  = (mod && mod->type == ModifierType::Array);
        const bool isCurve = mod && mod->type == ModifierType::Curve;
        const bool isScat = (mod && mod->type == ModifierType::Scatter);
        const bool isDecimate = mod && mod->type == ModifierType::Decimate;
        WireframeOptions* wire = mod && mod->type == ModifierType::Wireframe ? &mod->wireframe : NULL;
        DisplaceOptions* displacement = mod && mod->type == ModifierType::Displace ? &mod->displace : NULL;
        if (propModEmpty) propModEmpty->hidden = (isMirror || isSub || isScrew || isPvs || isBool || isArray || isScat || isDecimate || wire || displacement || (mod && mod->type==ModifierType::Armature));
        propDisplaceTexture->hidden = propDisplaceCoords->hidden = propDisplaceDirection->hidden =
            propDisplaceGroup->hidden = !displacement;
        propDisplaceStrength->value = displacement ? &displacement->strength : NULL;
        propDisplaceMidlevel->value = displacement ? &displacement->midlevel : NULL;
        propDisplaceInvert->value = displacement && !displacement->group.empty() ? &displacement->invertGroup : NULL;
        if (displacement) {
            const std::string& path = W3dDisplaceTexturePath(*mod);
            propDisplaceTexture->button->text = path.empty() ? std::string(T("None")) : path.substr(path.find_last_of("/\\") + 1);
            propDisplaceCoords->button->text = displacement->coordinates == DisplaceOptions::UV ? "UV" : T("Local");
            propDisplaceDirection->button->text = DisplaceDirectionName(displacement->direction);
            propDisplaceGroup->button->text = displacement->group.empty() ? std::string(T("None")) : displacement->group;
        }
        propWireThickness->value = wire ? &wire->thickness : NULL;
        propWireOffset->value = wire ? &wire->offset : NULL;
        propWireBoundary->value = wire ? &wire->boundary : NULL;
        propWireReplace->value = wire ? &wire->replace : NULL;
        propWireEven->value = wire ? &wire->even : NULL;
        propWireRelative->value = wire ? &wire->relative : NULL;
        DecimateOptions* dec = isDecimate ? &mod->decimate : NULL;
        const bool collapse = dec && dec->mode == DecimateOptions::Collapse;
        const bool planar = dec && dec->mode == DecimateOptions::Planar;
        const bool useGroup = collapse && !dec->group.empty();
        propDecMode->hidden = !dec;
        propDecGroup->hidden = !collapse;
        propDecAxis->hidden = !(collapse && dec->symmetry);
        propDecRatio->value = collapse ? &dec->ratio : NULL;
        propDecSymmetry->value = collapse ? &dec->symmetry : NULL;
        propDecTriangulate->value = collapse ? &dec->triangulate : NULL;
        propDecFactor->value = useGroup ? &dec->factor : NULL;
        propDecInvert->value = useGroup ? &dec->invertGroup : NULL;
        propDecIterations->value = (dec && dec->mode == DecimateOptions::Unsubdivide) ? &dec->iterations : NULL;
        propDecAngle->value = planar ? &dec->angleLimit : NULL;
        for (int i = 0; i < 6; i++) propDecPlanar[i]->value = NULL;
        if (planar) {
            bool* flags[] = { &dec->delimitNormal, &dec->delimitMaterial, &dec->delimitSeam,
                &dec->delimitSharp, &dec->delimitUV, &dec->boundaries };
            for (int i = 0; i < 6; i++) propDecPlanar[i]->value = flags[i];
        }
        propDecFaces->hidden = !dec;
        if (dec) {
            propDecMode->button->text = DecimateModeName(dec->mode);
            propDecGroup->button->text = dec->group.empty() ? std::string(T("None")) : dec->group;
            propDecAxis->button->text = dec->axis == 0 ? "X" : dec->axis == 1 ? "Z" : "Y";
            char count[64];
            snprintf(count, sizeof(count), T("Face Count: %d"),
                mod->decimateFaces >= 0 ? mod->decimateFaces : (int)mm->faces3d.size());
            propDecFaces->name = count;
        }
        // SCATTER: lo de la fuente segun su tipo (objeto/coleccion: cual; escena: cual; .w3d: libreria + escena)
        { const int src = isScat ? mod->scatSource : -1;
          if (propScatSource) { propScatSource->hidden = !isScat; if (isScat) propScatSource->button->text = ScatSourceName(src); }
          if (propScatTarget) { propScatTarget->hidden = !(src == ScatterSource::Obj || src == ScatterSource::Coll);
              if (!propScatTarget->hidden) {
                  propScatTarget->name = (src == ScatterSource::Coll) ? T("Collection") : T("Object");
                  propScatTarget->button->text = mod->target ? mod->target->name : std::string(T("None")); } }
          if (propScatLib) { propScatLib->hidden = (src != ScatterSource::Lib);
              if (!propScatLib->hidden) propScatLib->button->text = mod->scatLib.empty() ? std::string(T("None")) : mod->scatLib; }
          if (propScatScene) { propScatScene->hidden = !(src == ScatterSource::Scene || src == ScatterSource::Lib);
              if (!propScatScene->hidden) propScatScene->button->text = !mod->scatScene.empty() ? mod->scatScene
                  : std::string(src == ScatterSource::Lib ? T("(the first one)") : T("None")); }
          if (propScatEmit) { propScatEmit->hidden = !isScat; if (isScat) propScatEmit->button->text = ScatEmitName(mod->scatEmit); }
          if (propScatCount)     propScatCount->value     = isScat ? &mod->scatCount : NULL;
          if (propScatSeed)      propScatSeed->value      = isScat ? &mod->scatSeed : NULL;
          if (propScatScale)     propScatScale->value     = isScat ? &mod->scatScale : NULL;
          if (propScatScaleRand) propScatScaleRand->value = isScat ? &mod->scatScaleRand : NULL;
          if (propScatAlign)     propScatAlign->value     = isScat ? &mod->scatAlign : NULL;
          if (propScatRotRand)   propScatRotRand->value   = isScat ? &mod->scatRotRand : NULL;
          if (propScatTilt)      propScatTilt->value      = isScat ? &mod->scatTiltRand : NULL;
          if (propScatOffset)    propScatOffset->value    = isScat ? &mod->scatOffset : NULL;
          if (propScatShowEmitter) propScatShowEmitter->value = isScat ? &mod->scatShowEmitter : NULL;
          if (propScatMode) {
              for (size_t k = 0; k < propScatMode->buttons.size(); k++) {
                  propScatMode->buttons[k]->visible = isScat;
                  const bool on = isScat && ((int)k == mod->scatMode);
                  propScatMode->buttons[k]->tint = on ? TbGreenBg() : NULL;
                  propScatMode->buttons[k]->textColor = on ? ColorList[static_cast<int>(ColorID::accent)] : NULL;
              } }
          if (propScatInfo) { propScatInfo->hidden = !isScat;
              const bool circular = isScat && W3dScatterCircularCollection(src, mod->target, mm);
              if (propScatInfo->red != circular) {
                  propScatInfo->red = circular;
                  propScatInfo->wrap = circular;
                  PropsLayoutDirty();
              }
              if (circular) {
                  propScatInfo->name = ScatCircularCollectionError();
              } else if (isScat) {
                  std::vector<Object*> pool; W3dScatterPool(mod, mm, pool);
                  char inf[160];
                  snprintf(inf, sizeof inf, T("%d copies of %d source(s)"), (int)mod->scatRt.pick.size(), (int)pool.size());
                  propScatInfo->name = inf;
              } } }
        // ARRAY (value = NULL oculta la fila: solo se ven en un Array; las X/Y/Z solo con su desplazamiento prendido)
        if (propArrCount)   propArrCount->value   = isArray ? &mod->arrCount : NULL;
        if (propArrRelOn)   propArrRelOn->value   = isArray ? &mod->arrRelOn : NULL;
        if (propArrRelX)    propArrRelX->value    = (isArray && mod->arrRelOn) ? &mod->arrRelX : NULL;
        if (propArrRelY)    propArrRelY->value    = (isArray && mod->arrRelOn) ? &mod->arrRelY : NULL;
        if (propArrRelZ)    propArrRelZ->value    = (isArray && mod->arrRelOn) ? &mod->arrRelZ : NULL;
        if (propArrConstOn) propArrConstOn->value = isArray ? &mod->arrConstOn : NULL;
        if (propArrConstX)  propArrConstX->value  = (isArray && mod->arrConstOn) ? &mod->arrConstX : NULL;
        if (propArrConstY)  propArrConstY->value  = (isArray && mod->arrConstOn) ? &mod->arrConstY : NULL;
        if (propArrConstZ)  propArrConstZ->value  = (isArray && mod->arrConstOn) ? &mod->arrConstZ : NULL;
        if (propArrTarget) { propArrTarget->hidden = !isArray;
            if (isArray) propArrTarget->button->text = mod->target ? mod->target->name : std::string(T("None")); }
        if (propArrMerge)     propArrMerge->value     = isArray ? &mod->arrMerge : NULL;
        if (propArrMergeDist) propArrMergeDist->value = (isArray && mod->arrMerge) ? &mod->arrMergeDist : NULL;
        propDeformCurveTarget->hidden = propDeformCurveAxis->hidden = !isCurve;
        if (isCurve) {
            propDeformCurveTarget->button->text = mod->target ? mod->target->name : std::string(T("None"));
            propDeformCurveAxis->button->text = kDeformCurveAxes[mod->curve.axis];
        }
        propDeformCurveBounds->value = isCurve ? &mod->curve.bounds : NULL;
        propDeformCurveStretch->value = isCurve ? &mod->curve.stretch : NULL;
        propDeformCurveRadius->value = isCurve ? &mod->curve.radius : NULL;
        // Boolean: la fila de operacion (visible solo aca; la activa con tinte verde) + el objeto
        if (propBoolOp) {   // una fila de botones se oculta ocultando sus botones
            for (size_t k = 0; k < propBoolOp->buttons.size(); k++) {
                propBoolOp->buttons[k]->visible = isBool;
                const bool on = isBool && ((int)k == mod->boolOp);
                propBoolOp->buttons[k]->tint = on ? TbGreenBg() : NULL;
                propBoolOp->buttons[k]->textColor = on ? ColorList[static_cast<int>(ColorID::accent)] : NULL;
            } }
        if (propBoolTarget) { propBoolTarget->hidden = !isBool;
            if (isBool) propBoolTarget->button->text = mod->target ? mod->target->name : std::string(T("None")); }
        if (propSubSimple) propSubSimple->value = isSub ? &mod->subSimple    : NULL;
        if (propSubLevel)  propSubLevel->value  = isSub ? &mod->subLevel      : NULL;
        if (propSubRender) propSubRender->value = isSub ? &mod->subRenderLevel: NULL;
        // Screw
        if (propScrewAngle)   propScrewAngle->value   = isScrew ? &mod->screwAngle       : NULL;
        if (propScrewHeight)  propScrewHeight->value  = isScrew ? &mod->screwHeight       : NULL;
        if (propScrewSteps)   propScrewSteps->value   = isScrew ? &mod->screwSteps        : NULL;
        if (propScrewRender)  propScrewRender->value  = isScrew ? &mod->screwRenderSteps  : NULL;
        if (propScrewStretchU)propScrewStretchU->value= isScrew ? &mod->screwStretchU     : NULL;
        if (propScrewStretchV)propScrewStretchV->value= isScrew ? &mod->screwStretchV     : NULL;
        if (propScrewSmooth)  propScrewSmooth->value  = isScrew ? &mod->screwSmooth        : NULL;
        if (propScrewMerge)   propScrewMerge->value   = isScrew ? &mod->screwMerge         : NULL;
        if (propScrewFlip)    propScrewFlip->value    = isScrew ? &mod->screwFlip          : NULL;
        if (propScrewAxis){ propScrewAxis->hidden = !isScrew;
            // screwAxis es INTERNO (1 = Y interna = la vertical): en pantalla la vertical es la Z (ver ActionMenuScrewAxis)
            if (isScrew) propScrewAxis->button->text = (mod->screwAxis==0)?"X":(mod->screwAxis==1)?"Z":"Y"; }
        // los ejes del Mirror son INTERNOS (axisY = la vertical, MirrorPoly con axY(0,1,0)): las casillas van como las ve la
        // persona, Z arriba. "Espejo Y" = axisZ y "Espejo Z" = axisY, igual que el objeto espejo (RefreshPropMirror). Antes iban
        // derecho y para espejar a lo ancho de una puerta (la Y de la pantalla) habia que prender la Z
        if (propMirX) propMirX->value = isMirror ? &mod->axisX : NULL;
        if (propMirY) propMirY->value = isMirror ? &mod->axisZ : NULL;
        if (propMirZ) propMirZ->value = isMirror ? &mod->axisY : NULL;
        if (propMirMerge) propMirMerge->value = isMirror ? &mod->merge : NULL;
        if (propMirDist)  propMirDist->value  = isMirror ? &mod->mergeDist : NULL;
        if (propMirClip)  propMirClip->value  = isMirror ? &mod->clipping : NULL;
        if (propMirTarget) { propMirTarget->hidden = !isMirror;
            if (isMirror) propMirTarget->button->text = mod->target ? mod->target->name : std::string(T("None")); }
        bool isArmMod = (mod && mod->type == ModifierType::Armature);
        if (propArmTarget) { propArmTarget->hidden = !isArmMod;
            if (isArmMod) propArmTarget->button->text = mod->target ? mod->target->name : std::string(T("None")); }
        propGroupsFromBones->hidden = !isArmMod;
        if (propBtnOptVG) propBtnOptVG->hidden = !isArmMod; // "Optimize Vertex Groups": solo en el modificador Armature
        if (isArmMod) UpdateSkinArmature(mm); // mantener skinArmature en sync con el modificador
        // Culling (PVS por triangulo): metodo + Recalcular + la info del sidecar cargado
        if (propPvsMethod) { propPvsMethod->hidden = !isPvs;
            if (isPvs) propPvsMethod->button->text = (mod->methodPVS == 1) ? T("BSP (pending)") : T("Triangles (PVS)"); }
        if (propPvsRecalc) propPvsRecalc->hidden = !isPvs;
        if (propPvsInfo) { propPvsInfo->hidden = !isPvs;
            if (isPvs) {
                char inf[192];
                int nCel = !mod->pvsSectors.empty() ? (int)mod->pvsSectors.size()
                         : (mod->visSet.Valid() ? (int)mod->visSet.nCells : 0);
                if (nCel > 0)
                    snprintf(inf, sizeof(inf), T("%d nodes | active node: %d"), nCel, mod->sectorPVS);
                else
                    snprintf(inf, sizeof(inf), "%s", T(mod->pvsLoaded ? "no data (whole mesh)" : "sidecar not loaded (Recalculate)"));
                propPvsInfo->name = inf;
            } }
        // Oclusion: path (el motor elige el nodo) + ojo de medida + nodo actual editable
        if (propPvsPath) { propPvsPath->hidden = !isPvs;
            if (isPvs) propPvsPath->button->text = mod->pathName.empty() ? std::string(T("None")) : mod->pathName; }
        if (propPvsOnlyCam) propPvsOnlyCam->value = isPvs ? &mod->onlyCameraActive : NULL;
        if (propPvsBranches) {   // solo con path resuelto y MAS de una rama
            Curve* cvR = isPvs ? PvsModCurve(mod) : NULL;
            propPvsBranches->hidden = !(cvR && cvR->nBranches > 1);
            if (cvR && cvR->nBranches > 1) {
                int off = 0;
                for (size_t r = 0; r < mod->branchesOn.size(); r++) if (!mod->branchesOn[r]) off++;
                char t[96];
                if (off) snprintf(t, sizeof(t), T("Branches: %d/%d"), cvR->nBranches - off, cvR->nBranches);
                else     snprintf(t, sizeof(t), T("Branches: %d (all)"), cvR->nBranches);
                propPvsBranches->button->text = t;
            }
        }
        if (propPvsNode) {
            if (isPvs) {
                int nCel = !mod->pvsSectors.empty() ? (int)mod->pvsSectors.size()
                         : (mod->visSet.Valid() ? (int)mod->visSet.nCells : 0);
                g_pvsNodeF = (float)mod->sectorPVS;
                propPvsNode->SetRange(0.0f, nCel > 0 ? (float)nCel : 100000.0f);
                propPvsNode->value = &g_pvsNodeF;
            } else propPvsNode->value = NULL;
        }
        // Apply: con cualquier modificador seleccionado, SALVO el Culling (no hornea nada: la malla ya esta intacta)
        if (propBtnApplyMod) propBtnApplyMod->hidden = !hasSel || isPvs;
        // lo que genera un PROXY: sus modificadores son de la libreria (la lista se ve; ni Add, ni Remove, ni Move,
        // ni sus propiedades). Hornear uno (Apply) toca la geometria: tampoco con una malla de una libreria
        const bool roMods = W3dMeshReadOnly(mm, false);
        HiddenIfChanges(propLblModsLib, !roMods);
        if (propRowMod && !propRowMod->buttons.empty()) {
            VisibleIfChanges(propRowMod->buttons[0], false);
        }
        if (roMods) {
            if (propModifierProps) propModifierProps->visible = false;
        }
        if (propBtnApplyMod && W3dMeshReadOnly(mm, true)) propBtnApplyMod->hidden = true;
    } else if (propModifierProps) propModifierProps->visible = false;
}
