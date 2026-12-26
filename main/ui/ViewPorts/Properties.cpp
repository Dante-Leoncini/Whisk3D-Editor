#include "ViewPorts/TextureSourceMenu.h"
#include "animation/W3dSpring.h"
#include "Outliner.h"
#include "edit/MeshKeyframes.h"
#include "edit/NormalEdit.h"
#include "ViewPorts/VideoPicker.h"
#include "io/StripMedia.h"
#include "objects/W3dStrip.h"
#include "objects/W3dVideoModifiers.h"
#include "ViewPorts/StripEditor.h"
#include "ViewPorts/MenuText.h"   // el menu del texto sobre la caja que se esta tipeando
#include "objects/Empty.h"   // el dibujo del Vacio (su tarjeta)
#include "io/W3dWeb.h"   // navegador: guardar = descargar
#include "app/W3dTouchEditor.h"   // W3D_ONLY_BY_CONTROLS (Symbian: el soltar de PC solo con el dedo o el mouse)
#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "app/W3dKeyboard.h"   // W3dKeyboardOpen: el teclado del celular (y el layout que se adapta)
#include "graphics/w3dTexture.h"   // Textures16Always (tarjeta Render)
#include "W3dNames.h"   // LA regla de nombres unicos (compartida por todo el editor)
#include "variables.h"
#include "ui/W3dColors.h"
#include "io/SaveW3D.h"
#include "io/CompileGame.h"   // tarjeta Juego: hay un juego que compilar, es 3D
#include "W3dScene.h"         // tarjeta Juego: la escena 2D con que arranca   // tarjeta Archivo: guardar el proyecto (.w3d v3: JSON plano + archivos externos)
#include "io/SaveVersion.h"   // tarjeta Archivo: "Guardar version vN" (guardado por versiones)
#include "W3dRoots.h"         // renombrar un material/malla carga antes las escenas sin abrir; el tipo de la raiz
#include "io/EditorRoots.h"   // el estado BASE de un juego (volver a "Juego" desde uno de sus clips)
#include "io/PrefabsEditor.h" // soltar un prefab sobre el selector de una instancia; overrides de lo generado
#include "objects/InstancePrefab.h"
#include "objects/ReflectionProbe.h"   // el submenu de las sondas de reflejo (el reflejo del material)
#include "io/Prefabs.h"   // W3dPrefabFieldAltered: lo alterado de un objeto generado (en amarillo)
#include "objects/ProxyW3d.h"      // PROXY W3D: su tarjeta (PropsPrefab.cpp) y soltarle un elemento de una libreria
#include "io/Libraries.h"
#include "script/SimGame.h"   // el CACHE de la simulacion: lo que se renderiza de un juego
#include "w3dlog.h"
#include "W3dLang.h"
#include "ui/panels/Panels.h"   // las tarjetas declaradas (la Niebla, ...)
#include "WhiskUI/objects/Text2D.h"   // panel del elemento de texto del Editor 2D
#include "WhiskUI/objects/Image2D.h"  // panel del elemento de imagen
#include "WhiskUI/objects/Rect2D.h"   // panel del elemento rectangulo
#include "WhiskUI/objects/Container2D.h" // panel del contenedor (rect invisible)
#include "WhiskUI/objects/Slice9.h"      // panel del slice 9 (imagen con bordes fijos)
#include "WhiskUI/objects/Button2D.h"    // panel del boton
#include "WhiskUI/objects/Expand2D.h"    // panel del expandir (resorte de layout)
#include "WhiskUI/objects/Video2D.h"     // panel del video
#include "io/Video2DCache.h"     // tamano real del video al elegirlo
#include "WhiskUI/io/Font2D.h"
#include "WhiskUI/io/Texture2D.h"     // tamano natural del archivo al elegir la textura
#include "io/W3dNodes.h"      // modificador Oclusion: sincronizar el nodo elegido
#include "objects/Curve.h"    // ramas del path (dropdown Ramas del modificador Oclusion)
#include "WhiskUI/io/UI2DFormat.h"    // guardar/cargar interfaces (.w3dui)
#include "io/W3dContainer.h"  // importar un asset = COPIARLO adentro del .w3d (ver el header)
#include "io/ProjectMeshes.h" // tarjeta "3D Mesh": la malla como recurso (hacer unica, elegir, copiar)
#include "config/W3dRecent.h" // los archivos recientes (pantalla de inicio): se anotan al abrir / guardar
#include "PopUp/UVMapPopup.h" // la capa UV de un mapa del material (el boton de la malla)
#include "io/ExternalLibrary.h"   // la tarjeta de un recurso de una libreria vinculada
#include "io/EditedTexture.h"   // Guardar / Guardar como de una textura pintada (la tarjeta Recurso)
#include "io/ProjectChanges.h"  // el '*' de lo no guardado (el selector de malla, el recurso, el proyecto)
#include "io/EditorRoots.h"     // "Open" de una escena / un prefab de la biblioteca
#include "objects/MeshResource.h"
#include "WhiskUI/objects/UI.h"
#include "W3dPalettes.h"   // paletas a nivel PROYECTO (gestion + resolucion efectiva)
#include "WhiskUI/render/UIOverlay.h"   // UI2D_PointAnchor (rebase del ancla)   // T(): los textos salen en el idioma del sistema
#include "ViewPorts/SpatialAnimation.h"
#include "ViewPorts/Timeline.h"   // keyframe ACTIVO + InvalidateAnimAndRedraw (tarjeta "Keyframe")
#include "Properties.h"
#include "PropertiesInternal.h"
#include "Undo.h" // Ctrl+Z: capturar rename
#include "W3dNotice.h" // avisos de rename SIN desbordar (los nombres los tipea el usuario, sin cota)
#include "edit/MeshEdit.h" // Nuevo/Borrar/MoveMeshPart (funciones libres del editor)
#include "edit/MeshParts.h"
#include "objects/EditMesh.h" // SelectionCenter (campos X/Y/Z de posicion en Edit Mode)
#include "objects/ObjectMode.h" // MoveSelectionEditLocal (aplicar los campos X/Y/Z a la seleccion)
#include "WhiskUI/draw/glesdraw.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "input/W3dClipboard.h"   // el menu contextual de una propiedad: copiar / pegar un numero con otras apps
#include "PopUp/ColorPicker.h"
#include "PopUp/FileBrowser.h" // explorador para elegir la carpeta de export
#include "PopUp/ConfirmPopup.h" // confirmacion de sobrescritura (render / export)
#include "config/W3dNetPermissions.h" // la casilla de la red (tarjeta Juego) y el nombre del dispositivo (Ajustes)
#include "ViewPorts/TransformUI.h"    // TbGreenBg: la operacion activa del Boolean se pinta como toggle
#include "w3dFilesystem.h" // FileExists / GetDefaultOutputDir / JoinPath (rutas de salida)
#include "PopUp/ProgressPopup.h" // barra "Rendering..." durante el render (clave en N95)
#include "config/W3dLayouts.h"
#include "ViewPorts/LayoutInput.h" // Notificar (toasts de exito/error)
#include "ViewPorts/TextureModifiersPanel.h"
#include "ViewPorts/VideoModifiersPanel.h"
#include "ViewPorts/AudioModifiersPanel.h"
#include "io/AudioModifiers.h"
#include "objects/Camera.h"   // selector de target de la camara
#include "objects/WrittenShader.h" // el shader escrito de un material (tarjeta Material: "Custom shader")
#include "ViewportTabs.h"
#include "app/W3dWindowsTitleBar.h"
#include "io/W3dFfmpegWindows.h"
#ifdef W3D_SYMBIAN
#include "app/W3dSdlMin.h"
#endif
#ifdef _WIN32
    #include <direct.h>   // _mkdir: la carpeta de trabajo de los shaders sin proyecto
#else
    #include <sys/stat.h>
#endif
#include "render/RayTracer.h"
#include "render/MotionVectors.h"
#include "render/PostProcess.h"   // la tarjeta "Post Processing"
#include "objects/PostProcessObj.h"   // ...que es la del objeto Postproceso   // el pase de vectores y el desenfoque de movimiento del render a PNG
#ifdef W3D_MULTIBACKEND
#include "w3dBackend.h"   // Ajustes > Graphics: el backend se elige al arrancar
#endif
#include "render/RTGpu.h"      // trazar en la GPU (si hay)
#include "render/Denoiser.h"   // el desplegable del denoiser (los que hay en esta maquina)  // g_rt: "Ray Tracing" de la tarjeta Render + render a PNG por trazado
// el ANGULO del sol que se ve en la tarjeta (el doble de su rtRadius) y su escritura
static float g_sunAngleUI = 0.0f;
#include "objects/Mirror.h"     // pestania del Mirror (target + ejes + rect)
#include "objects/Instance.h"   // selector de target de instance/array/mirror
#include "objects/LOD.h"        // tarjeta del objeto LOD (umbrales de distancia)
#include "objects/Culling.h"    // tarjeta del objeto Culling (onlyCameraActive)
#include "objects/Fog.h"        // tarjeta del objeto Niebla
#include "objects/Sound.h"      // tarjeta del objeto Sonido
#include "objects/ClipRegion.h" // tarjetas ClearZ / Recorte
#include "objects/Collection.h" // tarjeta de la Collection (sortByCamera/sortOnce)
#include "objects/Particles.h"  // tarjeta del objeto Particulas (emisor: textura + cono)
#include "physics/W3dRigid.h"   // tarjeta Fisica (cuerpo rigido): W3dRigidDef + Olvidar
#include "edit/Modifier.h"    // ModifierType (ids del menu Add del stack de modificadores)
#include "edit/ScatterMod.h"  // el modificador Scatter: sus fuentes (W3dScatterPool) para el panel
#include "objects/Armature.h" // pestania Animation: clips del esqueleto
#include "animation/SkeletalAnimation.h" // CreateAnimation/DeleteActiveAnimation/MoveActiveAnimation
#include "animation/W3dAnimSet.h"        // clips COMPARTIDOS: el rename copia antes de tomar el puntero al nombre
#include "io/W3dResources.h"             // las bibliotecas de clips de jerarquia cargadas (el desplegable "Clips")
#include "animation/Armature2DAnimation.h" // clips del ARMATURE 2D (selector del timeline + tarjeta Animacion)
#include "edit/BoneEdit.h"               // RenamedBoneFromUI (rename de hueso + vertex group juntos)
#include "ViewPorts/UVEditor.h"          // tarjeta "Armature 2D": UVEditorInBoneMode + Bone2D* (huesos 2D del mesh)
#include "edit/Stencil.h"                // la pestania Stencil (pintura de textura)
#include "ViewPorts/PaintBar.h"          // sus menus: la imagen (cuadricula) y la mezcla
#include "edit/WeightPaint.h"          // Assign/Remove/Select/Deselect de Vertex Groups y UV Groups
#include "importers/import_obj.h" // ExportOBJ (boton Wavefront.obj de la tarjeta Export)
#include "importers/import_w3d.h" // g_w3dFormatMeshesProject (tilde "Meshes as text")
#include "importers/export_gltf.h" // ExportGLTF (glTF/GLB: rig + animaciones, sin hornear el skinning)
#include "importers/stl.h"         // ExportSTL (solo triangulos: impresion 3D / CAD)
#include "render/RenderOptions.h"  // g_redraw (scroll de la lista con la rueda)
#include "ViewPorts/ViewPort3D.h"  // Viewport3D::RenderAPNG + Viewport3DActive (render a PNG)
#include "ViewPorts/PropImage.h"   // pestania RECURSO: la vista previa de una textura
#include "ViewPorts/LayoutTree.h"  // LayoutAnchorActive: PropsGoToResource sin panel activo todavia
#include "io/ProjectResources.h"   // pestania RECURSO: el recurso activo del outliner por recursos
#include "io/Thumbnails.h"
#include <cstdio>
#include <cstdlib> // atof: el valor configurado (string) -> buffer del PropFloat (tarjetas de script)
#include <ctime>   // time(): semilla del UID random del juego
#include <string.h> // memcpy
#include <string>
#include <set> // centro UV de la seleccion (posiciones UV unicas, tarjeta "Transform UV")
#include <map> // los videos del render (un ffmpeg por pase)
#ifdef W3D_SYMBIAN
extern int W3dScreenHeight; // flip de Y (glesdraw.cpp)
#endif

Properties* PropsActive = NULL;
static std::vector<Properties*> gMeshPartPanels;
static unsigned gPickedMeshSerial = 0;
static int gPickedMeshPart = -1;

// SALIR de la edicion del panel activo tras confirmar/cancelar la edicion numerica por texto: limpia 'editando' para
// que la navegacion (button_up/down) vuelva a moverse por las propiedades en vez de ajustar el valor (bug del "clavado").
void NumEditExitFromPanel(){
    if (!PropsActive) return;
    PropsActive->editing = false;
    const int group = PropsActive->selectIndex;
    if (group >= 0 && group < (int)PropsActive->GroupProperties.size())
        PropsActive->GroupProperties[group]->editing = false;
}

void DrawTitle(Object* obj, int maxPixels){
    SetColorID(ColorID::white);

    //icono de la coleccion
    W3dDrawStrip4(IconMesh, IconsUV[ObjectIcon(obj)]->uvs);

    //texto render
    w3dEngine::PushMatrix();
    w3dEngine::Translatef(IconSizeGS + gapGS, 0, 0);
    RenderBitmapText(obj->name, textAlign::left, maxPixels);
    w3dEngine::PopMatrix();
    w3dEngine::Translatef(0, RowHeightGS + gapGS, 0);
}

void RebindMaterialMeshPart(); // (definida mas abajo)
static void ActionRecSelectUsers(); // la tarjeta del RECURSO de la biblioteca (definidas junto a Rebind)
static void ActionRecDelete();
static void ActionMenuRecLocation();
static void ActionRecMeshText();
static void ActionRecSave();
static bool g_recMeshText = false;   // espejo del tilde "Mesh as text" de la malla elegida (UpdateCardResource)
static void ActionRecActionType();
static void ActionRecStop();

// nombre clasico del programa: Material, Material.001, Material.002...
// Delega en LA regla comun (el ctor de Material ya uniquifica igual; esto solo
// evita pedirle un nombre tomado). El bucle viejo tenia tope 999 y al llegar
// devolvia "Material.999" DUPLICADO.
static std::string FreeMaterialName(){
    return MaterialFreeName("Material", NULL);
}

// el desplegable del selector de materiales (se reconstruye al abrir)
static PopupMenu* MenuMaterials = NULL;

// Crea un material nuevo (nombre clasico: Material, Material.001, ...) y lo pone en el mesh part 'idx'. Vive aca
// porque aca vive FreeMaterialName; lo usa el Add > Reference, que necesita el material hecho para poder abrirle
// el selector de textura de una.
Material* NewMaterialInMeshPart(Mesh* mesh, int idx){
    if (!mesh || idx < 0 || idx >= (int)mesh->materialsGroup.size()) return NULL;
    Material* mat = FactoryMaterial(new Material(FreeMaterialName()));
    mesh->materialsGroup[idx].material = mat;
    return mat;
}

// LA CAPA DE MATERIAL elegida en la lista de la tarjeta Material (0 = la capa 1: MaterialGroup::material; k = layersMat[k-1])
static int gLayerMatSel = 0;
static int LayerMatCount(Mesh* m, int idx) {
    if (!m || idx < 0 || idx >= (int)m->materialsGroup.size()) return 0;
    return 1 + (int)m->materialsGroup[(size_t)idx].layersMat.size();
}
static int LayerPickedMat(Mesh* m, int idx) {
    const int n = LayerMatCount(m, idx);
    // Las listas sin malla tambien se consultan al refrescar el panel (por ejemplo durante Undo).
    // Solo un cambio a una parte valida debe restablecer la capa elegida.
    if (!n) return -1;
    static unsigned lastSerial = 0; static int lastI = -1;
    if (m->serial != lastSerial || idx != lastI) { lastSerial = m->serial; lastI = idx; gLayerMatSel = 0; }
    if (gLayerMatSel >= n) gLayerMatSel = n - 1;
    if (gLayerMatSel < 0) gLayerMatSel = 0;
    return gLayerMatSel;
}
// el lugar del material de la capa k de la parte idx (NULL = no existe)
static Material** LayerMatPlace(Mesh* m, int idx, int k) {
    if (!m || idx < 0 || idx >= (int)m->materialsGroup.size() || k < 0) return NULL;
    MaterialGroup& g = m->materialsGroup[(size_t)idx];
    if (k == 0) return &g.material;
    return (k - 1 < (int)g.layersMat.size()) ? &g.layersMat[(size_t)(k - 1)] : NULL;
}
enum MaterialMenuItem { MatMenuNew, MatMenuDefault, MatMenuDuplicate, MatMenuAddLayer, MatMenuExisting };
static void ActionLayerNewMat();

static void ActionPickedMaterial(int id){
    if (!PropsActive) return;
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh* mesh = static_cast<Mesh*>(ActiveObj);
    if (mesh->materialsGroup.empty() || W3dReadOnlyMeshNotice(mesh, true)) return;
    if (id == MatMenuAddLayer) { ActionLayerNewMat(); return; }
    PropListMeshParts* list =
        static_cast<PropListMeshParts*>(PropsActive->propMeshParts->properties[0]);
    int idx = list->selectIndex;
    if (idx < 0 || idx >= (int)mesh->materialsGroup.size()) idx = 0;

    // (el material va en la CAPA elegida de la lista de la tarjeta: la 1 es la de siempre; las de encima, layersMat)
    const int layer = LayerPickedMat(mesh, idx);
    Material** place = LayerMatPlace(mesh, idx, layer);
    if (!place) return;
    Material* replacement = NULL;
    const bool created = id == MatMenuNew || id == MatMenuDuplicate;
    if (created) {
        // Crear un recurso local y asignarlo a la capa elegida en un solo paso de undo.
        const Material* source = id == MatMenuDuplicate ? (*place ? *place : MaterialDefault) : NULL;
        UndoGroupStart();
        replacement = W3dMaterialCopyWithUndo(source, source ? source->name : "Material");
        replacement->lib.clear();
    } else if (id == MatMenuDefault) {
        if (!MaterialDefault) MaterialDefault = FactoryMaterial(new Material("Default Material", true));
        replacement = MaterialDefault;
    } else if (id >= MatMenuExisting && id - MatMenuExisting < (int)Materials.size()) {
        replacement = Materials[id - MatMenuExisting];
    } else return;
    UndoCaptureMaterial(mesh, idx);
    *place = replacement;
    if (created) {
        UndoGroupSequentialEnd();
        W3dResourcesViewInvalidate();
    }
    RebindMaterialMeshPart();
}

// ===== Mesh Parts: New / Assign / Select / Deselect / Delete (botones de la tarjeta) =====
extern bool LayoutToggleEditMode(); // LayoutInput.cpp

// el contenido cambio (material/modo/rename distinto): recalcular la tarjeta y el scroll el proximo frame
static bool PropertiesLayoutDirty = false;
#ifdef W3D_SYMBIAN
static const bool kCollectionButtonRows = true;
#else
static const bool kCollectionButtonRows = false;
#endif
// (lo mismo desde las tarjetas que viven en su propio archivo: PropsPrefab.cpp)
void PropsLayoutDirty() { PropertiesLayoutDirty = true; }

// EL MATERIAL DEL RECURSO ACTIVO: con un material elegido en el OUTLINER POR RECURSOS (pestania
// 10 del panel), la tarjeta Material edita ESE material y no el del mesh part del objeto activo.
static Material* ResourceMaterialUI(){
    if (!PropsActive || PropsActive->activeTab != 3) return NULL;
    return W3dActiveResourceMaterial();
}
Mesh* MaterialMesh(){
    if (ResourceMaterialUI()) return NULL;   // editando un material SUELTO (sin mesh part que capturar)
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? static_cast<Mesh*>(ActiveObj) : NULL;
}
static int ActiveMeshPartIdx(Mesh* m, Properties* panel = PropsActive){
    if (!panel || !panel->propMeshParts || !m || m->materialsGroup.empty()) return -1;
    PropListMeshParts* list = static_cast<PropListMeshParts*>(panel->propMeshParts->properties[0]);
    int idx = list->selectIndex;
    if (idx < 0 || idx >= (int)m->materialsGroup.size()) idx = 0;
    return idx;
}
static Material* PanelPartMaterial(Properties* panel, Mesh* mesh) {
    const int part = ActiveMeshPartIdx(mesh, panel);
    if (part < 0) return NULL;
    Material** layer = LayerMatPlace(mesh, part, LayerPickedMat(mesh, part));
    return layer ? *layer : mesh->materialsGroup[part].material;
}
// material que muestra el panel (el del mesh part activo) -> para el Ctrl+Z de modificacion de material
static Material* AssignedMaterialUI(){
    Material* rec = ResourceMaterialUI();
    if (rec) return rec;
    if (ActiveObj && ActiveObj->getType() == ObjectType::curve) return static_cast<Curve*>(ActiveObj)->material;
    return PanelPartMaterial(PropsActive, MaterialMesh());
}
static Material* ActiveMaterialUI() { return AssignedMaterialUI(); }
static void ToggleBakedMaterial() {
    Material* displayed = Material::Display(AssignedMaterialUI());
    if (displayed && TexturesWake(displayed)) LoadAllPendingTextures();
    RTInvalidate();
    RebindMaterialMeshPart();
    g_redraw = true;
}
// (el harness lee y escribe el MISMO material que edita la tarjeta)
Material* PropsEditedMaterial() { return ActiveMaterialUI(); }
static void SelInListMeshPart(int idx){
    if (!PropsActive) return;
    PropListMeshParts* list = static_cast<PropListMeshParts*>(PropsActive->propMeshParts->properties[0]);
    list->selectIndex = idx; list->FitWindow();
}
static void ActionNewMeshPart(){
    Mesh* m = MaterialMesh(); if (!m) return;
    if (W3dReadOnlyMeshNotice(m, true)) return;   // (las partes de una malla de una libreria son de ella)
    UndoCaptureMeshGeo(m); // Ctrl+Z: snapshot pre-nuevo-mesh-part (materialsGroup)
    SelInListMeshPart(NewMeshPart(m)); // crea vacio + lo deja activo
    RebindMaterialMeshPart(); g_redraw = true;
}
static void ActionDeleteMeshPart(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx < 0) return;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMeshGeo(m); // Ctrl+Z: snapshot pre-borrar-mesh-part (faces3d.mat + materialsGroup)
    DeleteMeshPart(m, idx); // huerfanas -> anterior; siempre queda >=1
    int n = (int)m->materialsGroup.size();
    SelInListMeshPart(idx >= n ? n - 1 : idx);
    RebindMaterialMeshPart(); g_redraw = true;
}
static void ActionAssignMeshPart(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx < 0) return;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    m->AssignFacesToMeshPart(idx); // las caras seleccionadas (edit) pasan a este mesh part
    g_redraw = true;
}
static void ActionCompactMeshParts(bool merge){
    Mesh* m = MaterialMesh();
    int idx = ActiveMeshPartIdx(m);
    if (idx < 0 || W3dReadOnlyMeshNotice(m, true)) return;
    const int removed = merge ? W3dMergeMatchingMeshParts(m, idx) : W3dPurgeEmptyMeshParts(m, idx);
    if (removed) {
        SelInListMeshPart(idx);
        RebindMaterialMeshPart();
        Notify(T(merge ? "Matching mesh parts merged" : "Empty mesh parts purged"), false);
        g_redraw = true;
    } else Notify(T(merge ? "No mesh parts share the same material and layers" : "No empty mesh parts to purge"), false);
}
static void ActionPurgeMeshParts(){ ActionCompactMeshParts(false); }
static void ActionMergeMeshParts(){ ActionCompactMeshParts(true); }
static void ActionSelectMeshPart(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx < 0) return;
    if (InteractionMode != EditMode) LayoutToggleEditMode(); // entrar a Edit para VER la seleccion
    UndoCaptureSelectionEdit(m); // Ctrl+Z: seleccionar las caras del mesh part cambia la seleccion edit
    m->SelectMeshPart(idx, true);
    g_redraw = true;
}
static void ActionDeselectMeshPart(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx < 0) return;
    UndoCaptureSelectionEdit(m); // Ctrl+Z: deseleccionar las caras del mesh part cambia la seleccion edit
    m->SelectMeshPart(idx, false);
    g_redraw = true;
}
// reordenar el mesh part activo (el ORDEN = orden de dibujado: solidos primero, transparentes al final).
static void ActionMeshPartUp(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx <= 0) return; // el primero no sube
    if (W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMeshGeo(m); // Ctrl+Z: reordenar toca faces3d.mat + materialsGroup
    MoveMeshPart(m, idx, -1);
    SelInListMeshPart(idx - 1); // el mesh part MOVIDO queda seleccionado
    RebindMaterialMeshPart(); g_redraw = true;
}
static void ActionMeshPartDown(){
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m);
    if (idx < 0 || idx >= (int)m->materialsGroup.size() - 1) return; // el ultimo no baja
    if (W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMeshGeo(m);
    MoveMeshPart(m, idx, +1);
    SelInListMeshPart(idx + 1);
    RebindMaterialMeshPart(); g_redraw = true;
}

// ===== nombres UNICOS (no se pueden duplicar): devuelve 'n', o n.001/.002... evitando 'excl' (el propio
// nombre, para que renombrar al mismo valor no choque). Cada scope junta los punteros a sus nombres.
// TODOS delegan en LA regla comun (base/W3dNames.h): la version vieja de aca NO pelaba el ".NNN"
// previo y producia "Cubo.001.001", mientras Object::SetName y BoneUniqueName si lo pelaban. =====
static std::string UniqMaterial(const std::string& n, std::string* excl){
    std::vector<std::string*> v; for (size_t i = 0; i < Materials.size(); i++) v.push_back(&Materials[i]->name);
    return W3dUniqueNameInList(n, "Material", v, excl);
}
// las PARTES de la malla TAMBIEN entran a la regla ("nada con el mismo nombre"):
// antes el rename decia explicitamente "si pueden repetir nombre".
static std::string UniqMeshPart(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->materialsGroup.size(); i++) v.push_back(&m->materialsGroup[i].name); }
    return W3dUniqueNameInList(n, "Mesh", v, excl);
}
static std::string UniqUVMap(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->uvMaps.size(); i++) v.push_back(&m->uvMaps[i]->name); }
    return W3dUniqueNameInList(n, "UVMap", v, excl);
}
static std::string UniqColor(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->colorLayers.size(); i++) v.push_back(&m->colorLayers[i]->name); }
    return W3dUniqueNameInList(n, "Col", v, excl);
}
// OJO: mira LAS DOS PUNTAS del binding. Si el commit va a ARRASTRAR huesos homonimos (los renombra
// RenameAfterVGroup), el nombre tambien tiene que quedar libre entre los HUESOS del rig ligado:
// uniquificando solo en la malla, tipear el nombre de otro hueso dejaba DOS huesos iguales. Sin
// arrastre no se miran los huesos: ponerle a un grupo el nombre de un hueso es como se lo liga.
static std::string UniqVGroup(const std::string& n, std::string* excl){
    std::vector<std::string> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->vertexGroups.size(); i++)
            if (m->vertexGroups[i] && &m->vertexGroups[i]->name != excl) v.push_back(m->vertexGroups[i]->name);
        Armature* rig = m->skinArmature;
        if (!rig)
            for (size_t i = 0; i < m->modifiers.size() && !rig; i++)
                if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::Armature)
                    rig = (Armature*)m->modifiers[i]->target;
        if (rig && excl){
            bool drags = false;
            for (size_t b = 0; b < rig->bones.size() && !drags; b++) if (rig->bones[b].name == *excl) drags = true;
            if (drags)
                for (size_t b = 0; b < rig->bones.size(); b++)
                    if (rig->bones[b].name != *excl) v.push_back(rig->bones[b].name);
        }
    }
    return W3dUniqueNameInValues(n, "Group", v, -1);
}
// los UV groups tienen su PROPIO espacio de nombres (son otra entidad): un UV group puede
// llamarse igual que un vertex group sin chocar (de hecho es lo normal si el rig 2D y el 3D
// comparten nombres de hueso).
// (y con la MISMA regla de las dos puntas que UniqVGroup, pero contra los huesos 2D del mesh)
static std::string UniqUVGroup(const std::string& n, std::string* excl){
    std::vector<std::string> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->uvGroups.size(); i++)
            if (m->uvGroups[i] && &m->uvGroups[i]->name != excl) v.push_back(m->uvGroups[i]->name);
        if (excl){
            bool drags = false;
            for (size_t a = 0; a < m->armatures2d.size() && !drags; a++){
                Armature2D* arm = m->armatures2d[a]; if (!arm) continue;
                for (size_t i = 0; i < arm->bones.size() && !drags; i++)
                    if (arm->bones[i].name == *excl) drags = true;
            }
            if (drags)
                for (size_t a = 0; a < m->armatures2d.size(); a++){
                    Armature2D* arm = m->armatures2d[a]; if (!arm) continue;
                    for (size_t i = 0; i < arm->bones.size(); i++)
                        if (arm->bones[i].name != *excl) v.push_back(arm->bones[i].name);
                }
        }
    }
    return W3dUniqueNameInValues(n, "UV Group", v, -1);
}
// armature activo (o NULL): fuente de la pestania Animation
static Armature* ActiveArm(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::armature) ? (Armature*)ActiveObj : NULL;
}
static std::string UniqAnim(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (Armature* a = ActiveArm())
        for (size_t i = 0; i < a->animations.size(); i++) v.push_back(&a->animations[i]->name);
    return W3dUniqueNameInList(n, "Animation", v, excl);
}
// CLIP del armature 2D activo de la malla animada (antes el rename pasaba SIN uniquificador)
static std::string UniqAnim2D(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveAnimMesh)
        for (size_t i = 0; i < ActiveAnimMesh->Arm2DAnims().size(); i++)
            if (ActiveAnimMesh->Arm2DAnims()[i]) v.push_back(&ActiveAnimMesh->Arm2DAnims()[i]->name);
    return W3dUniqueNameInList(n, "Anim2D", v, excl);
}
// VERTEX ANIMATION de la malla (antes el rename pasaba SIN uniquificador)
static std::string UniqVertexAnim(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveAnimMesh)
        for (size_t i = 0; i < ActiveAnimMesh->animations.size(); i++)
            if (ActiveAnimMesh->animations[i]) v.push_back(&ActiveAnimMesh->animations[i]->name);
    return W3dUniqueNameInList(n, "Anim", v, excl);
}
// ANIMACION DE ESCENA (global de proyecto; antes el rename pasaba SIN uniquificador)
static std::string UniqSceneAnim(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    InitSceneAnimations();
    for (size_t i = 0; i < SceneAnimations.size(); i++)
        if (SceneAnimations[i]) v.push_back(&SceneAnimations[i]->name);
    return W3dUniqueNameInList(n, "Scene", v, excl);
}
// ARMATURE 2D de la malla (antes el rename pasaba NULL: se podian repetir a mano)
static std::string UniqArm2D(const std::string& n, std::string* excl){
    std::vector<std::string*> v;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){ Mesh* m = (Mesh*)ActiveObj;
        for (size_t i = 0; i < m->armatures2d.size(); i++)
            if (m->armatures2d[i]) v.push_back(&m->armatures2d[i]->name); }
    return W3dUniqueNameInList(n, "Armature 2D", v, excl);
}
// OBJETOS: el scope NO es global sino POR ESCENA (la raiz UI de la que cuelga el objeto),
// que es el MISMO scope con el que se resuelven las refs de los scripts (SimGame.cpp).
// Con el scope global, abrir whiskpaddle -14 widgets homonimos entre sus 3 escenas-
// renombraria medio proyecto y los object("op1") de lua devolverian nil. Lo resuelve
// Object::FreeName (libs/Whisk3DCore/objects/Objects.cpp), la puerta comun.

// ===== Rename: el BOTON se vuelve un INPUT in-place (no un campo abajo). Al ACEPTAR escribe el nombre
// (uniquificado segun el scope); cancelar lo descarta. El input lo rutea controls.cpp a g_activeTextField. =====
static std::string* g_renameTarget = NULL; // NULL = no hay rename en curso
static TextField    g_renameField;         // el texto que se edita (se dibuja DENTRO del boton)
static Button*      g_renameButton = NULL; // el boton que se volvio input
static std::string (*g_renameUniq)(const std::string&, std::string*) = NULL; // uniquificador del scope (o NULL)
static void (*g_renameAfter)() = NULL;   // hook POST-commit (ej: hueso -> renombrar su vertex group junto)
// el destino NO es un nombre unico sino una RUTA (la carpeta de una malla): acepta quedar VACIO
// ("" = sin carpeta) y lo que cambie su normalizacion no es un "ya existe". Un NOMBRE nunca: el
// vacio cae al default ("Objeto"). Lo prende el que inicia el rename, despues de RenameStart.
static bool g_emptyRenameOk = false;
// IDENTIDAD del destino PARA EL UNDO (ver W3dRenameDest en Undo.h): casi todos los renames
// de esta tarjeta escriben en un dueno del heap (Object/Material/UVMap*/grupo*), pero el de
// MESH PART apunta DENTRO de Mesh::materialsGroup, que es un vector POR VALOR: guardar ahi un
// std::string* dejaba el paso de undo colgando en cuanto se agregaba/borraba una parte.
// OJO: "del heap" NO quiere decir eterno. Las capas de la malla (grupos/UV maps/colores) las
// destruye y recrea Mesh::FreeLayers (cualquier op de geometria, via MeshGeoUndo), y el
// boton "-" de estas mismas tarjetas las borra. Por eso el Directo tambien se revalida al
// aplicar (W3dPointerNameLive): si el dueno murio, el paso es un no-op.
static W3dRenameDest g_renameDest;

bool RenameActive(){ return g_renameTarget != NULL; }

static void RenameClear(){
    if (g_renameButton) g_renameButton->editField = NULL; // el boton vuelve a ser boton
    g_renameTarget = NULL;
    g_renameDest = W3dRenameDest();
    g_renameButton = NULL;
    g_renameUniq = NULL;
    g_renameAfter   = NULL;
    g_emptyRenameOk = false;
    g_activeTextField = NULL;
}
// el nombre que TENIA el destino antes del commit (lo leen los hooks post-commit que
// tienen que arrastrar la contraparte por nombre: vertex group -> hueso, etc.)
static std::string g_oldRename;
void RenameCommit(){ // ACEPTAR: escribe el texto (uniquificado) en el nombre destino
    void (*after)() = NULL;
    if (g_renameTarget) {
        // el nombre de un recurso del PROYECTO (material, malla 3D): las escenas y prefabs sin abrir se
        // cargan antes, asi no quedan nombrando el viejo (ver W3dRoots.h)
        if (g_renameDest.type == W3dRenameDest::Global &&
            (g_renameDest.which == W3dRenameDest::MaterialG || g_renameDest.which == W3dRenameDest::MeshG))
            W3dRootsLoadAll();
        g_oldRename = *g_renameTarget;
        UndoCaptureRename(g_renameDest);   // Ctrl+Z: guarda el nombre PREVIO antes de escribir
        // el uniquificador YA normaliza (trim + fallback): un campo vacio o con solo
        // espacios no puede quedar como nombre (dos vacios chocarian igual que dos "Cubo").
        bool onlySpaces = true;   // (lo que la normalizacion cambiaria por el default)
        for (size_t k = 0; k < g_renameField.text.size() && onlySpaces; k++) {
            const char c = g_renameField.text[k];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') onlySpaces = false;
        }
        const std::string request = (g_emptyRenameOk && onlySpaces) ? std::string()
                                                                     : W3dNameNormalize(g_renameField.text, "Object");
        *g_renameTarget = g_renameUniq ? g_renameUniq(request, g_renameTarget) : request;
        if (*g_renameTarget != request && !g_emptyRenameOk)   // (una carpeta solo se normaliza: no "ya existe")
            W3dNoticeAlreadyExists(request, *g_renameTarget); // no es un error: es informativo
        // el nombre de una capa / grupo / mesh part es dato de la MALLA: si es de un RECURSO
        // compartido, lo ven todos sus objetos (el tick del editor lo publica)
        if (g_renameDest.type==W3dRenameDest::LayerMesh && g_renameDest.which==W3dRenameDest::ColorLayer) {
            extern void RenameObjectBakedColors(Mesh*,const std::string&,const std::string&);
            RenameObjectBakedColors(static_cast<Mesh*>(g_renameDest.owner),g_oldRename,*g_renameTarget);
        }
        if (g_renameDest.type == W3dRenameDest::LayerMesh || g_renameDest.type == W3dRenameDest::MeshPart)
            W3dMeshMarkEdited((Mesh*)g_renameDest.owner);
        after = g_renameAfter;         // el hook corre DESPUES de limpiar (puede abrir notificaciones)
    }
    RenameClear();
    if (after) after();
    RebindMaterialMeshPart(); // refresca el texto mostrado (boton de material / lista de parts)
    g_redraw = true;
}
void RenameCancel(){ RenameClear(); g_redraw = true; } // CANCELAR: no escribe nada

// 'boton' se vuelve input (con TODO seleccionado). 'uniq' = uniquificador del scope (NULL = sin chequeo).
// 'uniq' es OBLIGATORIO (antes tenia default NULL y 5 de los 9 callers no lo pasaban): asi el
// compilador rompe en cada rename que no declare su espacio de nombres y no se puede agregar
// una tarjeta nueva "olvidandose". 'despues' = hook post-commit (arrastrar la contraparte).
// 'dest' = la identidad ESTABLE del mismo nombre para el paso de undo. Es OBLIGATORIO (antes
// tenia default NULL y caia en W3dDestName(destino), o sea un 'Directo' con el puntero pelado:
// para un elemento de lista -grupo, capa, clip- eso da un paso de undo MUDO, que no restaura nada
// y no avisa. Con el parametro sin default, una tarjeta nueva no puede "olvidarse" de declararlo.
// RENOMBRAR EN LA FILA de una lista (doble click / el menu de la fila): el que lo pide deja aca el campo de la lista y
// el "Rename" de esa tarjeta lo usa en vez de su boton (que ya no esta en la tarjeta, salvo con teclado: Symbian)
static Button* g_rowListButton = NULL;
static void RenameStart(Button* button, std::string* destination, std::string (*uniq)(const std::string&, std::string*),
                          void (*after)(), const W3dRenameDest* dest){
    if (g_rowListButton) { button = g_rowListButton; g_rowListButton = NULL; }
    if (!button || !destination || !dest) return;
    g_renameTarget = destination;
    g_renameDest = *dest;
    g_renameButton = button;
    g_renameUniq = uniq;
    g_renameAfter   = after; // hook post-commit (rename de vertex group / UV group: la otra punta)
    g_emptyRenameOk = false; // (un nombre: la carpeta lo prende despues)
    g_renameField.SetText(*destination);
    g_renameField.SelectAll();   // TODO seleccionado: la 1ra tecla reemplaza
    button->editField = &g_renameField; // el boton se dibuja como input
    g_activeTextField = &g_renameField;
    // TACTIL (Android/Symbian): abrir el teclado QWERTY, igual que al tocar un campo de texto (antes el rename
    // enfocaba el campo pero no salia teclado -> inconsistente con render/export). En PC/web sigue el camino normal.
    { extern bool g_uiTapInProgress; void KeyboardTextOpen(); extern bool ToolbarUsesTouch(); if (g_uiTapInProgress || ToolbarUsesTouch()) KeyboardTextOpen(); }
}
static void ActionRenameMeshPart(){ // las PARTES tambien son unicas dentro de la malla
    Mesh* m = MaterialMesh(); int idx = ActiveMeshPartIdx(m); if (idx < 0 || !PropsActive) return;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (!PropsActive->propRowDelRow || PropsActive->propRowDelRow->buttons.size() < 2) return;
    const W3dRenameDest dest = W3dDestMeshPart(m, idx);  // el nombre vive DENTRO del vector de partes
    RenameStart(PropsActive->propRowDelRow->buttons[1], &m->materialsGroup[idx].name, UniqMeshPart,
                  NULL, &dest); // [1] = Rename
}
static void ActionRenameMaterial(){
    if (!PropsActive) return;
    Material* mat = ActiveMaterialUI();   // el del mesh part, o el material elegido en el outliner
    if (!mat || mat == MaterialDefault) return; // el material POR DEFECTO no se renombra (es global)
    if (!PropsActive->propBtnRenameMat) return;
    // el destino va por INDICE en Materials (lista global de punteros): un material borrado
    // deja el Material* colgando y el proximo new puede caer en la misma direccion (Undo.h)
    int im = -1;
    for (size_t k = 0; k < Materials.size(); k++) if (Materials[k] == mat) { im = (int)k; break; }
    if (im < 0) return;
    const W3dRenameDest dest = W3dDestGlobal(W3dRenameDest::MaterialG, im);
    RenameStart(PropsActive->propBtnRenameMat->button, &mat->name, UniqMaterial, NULL, &dest); // GLOBAL unico
}
static void ActionRenameUVMap(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh || !PropsActive || !PropsActive->propBtnRenameUV) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (m->uvActiveMap < 0 || m->uvActiveMap >= (int)m->uvMaps.size()) return;
    // (malla, lista, indice): el UVMap* se libera y se recrea (FreeLayers / boton "-"), ver Undo.h
    const W3dRenameDest dest = W3dDestLayerMesh(m, W3dRenameDest::UVMap, m->uvActiveMap);
    RenameStart(PropsActive->propBtnRenameUV->button, &m->uvMaps[m->uvActiveMap]->name, UniqUVMap,
                  NULL, &dest);
}
static void ActionRenameColor(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh || !PropsActive || !PropsActive->propBtnRenameColor) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (m->activeColor < 0 || m->activeColor >= (int)m->colorLayers.size()) return;
    const W3dRenameDest dest = W3dDestLayerMesh(m, W3dRenameDest::ColorLayer, m->activeColor);
    RenameStart(PropsActive->propBtnRenameColor->button, &m->colorLayers[m->activeColor]->name, UniqColor,
                  NULL, &dest);
}
// POST-COMMIT del vertex group: arrastra el HUESO 3D homonimo del rig ligado (binding POR
// NOMBRE, SkinMesh). Antes NO existia: renombrar el grupo rompia el rig en silencio (y con
// la regla nueva, tipear un nombre ya usado te daba un .001 que no matchea ningun hueso).
// Se funde con el paso de undo del propio rename -> UN SOLO Ctrl+Z.
static void RenameAfterVGroup(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (m->activeGroup < 0 || m->activeGroup >= (int)m->vertexGroups.size()) return;
    const std::string newValue = m->vertexGroups[m->activeGroup]->name;
    if (newValue == g_oldRename) return;
    Armature* rig = m->skinArmature;
    if (!rig)
        for (size_t i = 0; i < m->modifiers.size() && !rig; i++)
            if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::Armature)
                rig = (Armature*)m->modifiers[i]->target;
    if (!rig) return;
    // (armature, indice): los huesos viven POR VALOR en rig->bones y un alta/baja posterior
    // realoca el vector -> un std::string* guardado en el undo quedaba colgando (ver Undo.h)
    std::vector<W3dRenameDest> v;
    for (size_t b = 0; b < rig->bones.size(); b++)
        if (rig->bones[b].name == g_oldRename) v.push_back(W3dDestBone3D(rig, (int)b));
    if (v.empty()) return;
    UndoCaptureRenames(v);
    UndoMergeLast(2);                 // grupo + huesos = UN paso
    for (size_t k = 0; k < v.size(); k++)
        if (std::string* p = W3dDestResolve(v[k])) *p = newValue;
    m->lastSkinFrame = -999999;           // el CSR de skinning hashea los nombres
    W3dNoticeDrag((int)v.size(), T("bone(s)"), g_oldRename, newValue);
}
static void ActionRenameGroup(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh || !PropsActive || !PropsActive->propBtnRenameGroup) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (m->activeGroup < 0 || m->activeGroup >= (int)m->vertexGroups.size()) return;
    const W3dRenameDest dest = W3dDestLayerMesh(m, W3dRenameDest::VGroup, m->activeGroup);
    RenameStart(PropsActive->propBtnRenameGroup->button, &m->vertexGroups[m->activeGroup]->name,
                  UniqVGroup, RenameAfterVGroup, &dest);
}
// POST-COMMIT del UV group: arrastra el HUESO 2D homonimo (binding por nombre del rig 2D)
static void RenameAfterUVGroup(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (m->uvActiveGroup < 0 || m->uvActiveGroup >= (int)m->uvGroups.size()) return;
    const std::string newValue = m->uvGroups[m->uvActiveGroup]->name;
    if (newValue == g_oldRename) return;
    std::vector<W3dRenameDest> v;         // (malla, armature, indice): idem los huesos 2D
    for (size_t a = 0; a < m->armatures2d.size(); a++){
        Armature2D* arm = m->armatures2d[a];
        if (!arm) continue;
        for (size_t i = 0; i < arm->bones.size(); i++)
            if (arm->bones[i].name == g_oldRename) v.push_back(W3dDestBone2D(m, arm, (int)i));
    }
    if (v.empty()) return;
    UndoCaptureRenames(v);
    UndoMergeLast(2);                 // grupo + huesos 2D = UN paso
    for (size_t k = 0; k < v.size(); k++)
        if (std::string* p = W3dDestResolve(v[k])) *p = newValue;
    m->pose2dDirty = true;
    W3dNoticeDrag((int)v.size(), T("2D bone(s)"), g_oldRename, newValue);
}
static void ActionRenameUVGroup(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh || !PropsActive || !PropsActive->propBtnRenameUVGroup) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (m->uvActiveGroup < 0 || m->uvActiveGroup >= (int)m->uvGroups.size()) return;
    const W3dRenameDest dest = W3dDestLayerMesh(m, W3dRenameDest::UVGroup, m->uvActiveGroup);
    RenameStart(PropsActive->propBtnRenameUVGroup->button, &m->uvGroups[m->uvActiveGroup]->name,
                  UniqUVGroup, RenameAfterUVGroup, &dest);
}
static void ActionRenameAnim(){
    Armature* a = ActiveArm();
    if (!a || !PropsActive || !PropsActive->propBtnRenameAnim) return;
    if (a->activeAnim < 0 || a->activeAnim >= (int)a->animations.size()) return;
    // el rename guarda un PUNTERO al nombre del clip: si el clip es de un animset compartido, el
    // armature pasa ANTES a clips propios (sino renombraba el clip de todos los que lo usan)
    W3dOwnArmatureAnims(a);
    const W3dRenameDest dest = W3dDestClipArm(a, a->activeAnim);   // el clip se borra con el "-"
    RenameStart(PropsActive->propBtnRenameAnim->button, &a->animations[a->activeAnim]->name, UniqAnim,
                  NULL, &dest);
}
// NOMBRE del objeto: el campo propNameObj muestra ActiveObj->name (cuando NO se edita) y, al perder el foco,
// escribe lo tipeado (uniquificado) en ActiveObj->name. Se llama por frame desde RefreshTargetProperties.
static std::string* g_nameEditTarget = NULL; // != NULL mientras se edita el nombre (captura el destino al enfocar)
static Object*      g_nameEditObj    = NULL; // el OBJETO que se esta renombrando (si el activo cambia mientras
                                             // se tipea, el commit va igual al que se estaba editando)
static PropText*    g_nameEditField  = NULL; // CUAL campo Name esta editando (hay uno por tarjeta contextual)
// sincroniza UN campo Name contra ActiveObj->name: muestra el nombre (cuando no se edita) y al
// perder el foco commitea lo tipeado (uniquificado). Corre ANTES de dibujar los campos
// (RefreshTargetProperties al inicio de Render) -> el nombre ya se ve en el primer frame.
static void SyncFieldName(PropText* pt){
    if (!pt) return;
    bool focus = (g_activeTextField == &pt->field);
    if (focus && !g_nameEditTarget && ActiveObj){ g_nameEditTarget = &ActiveObj->name; g_nameEditObj = ActiveObj; g_nameEditField = pt; }
    if (!focus && g_nameEditTarget && g_nameEditField == pt){   // termino -> commit uniquificado
        // W3dRenameObject: uniquifica en el scope de la ESCENA y arrastra los vinculos
        // por nombre (refs de scripts lua, targetName, RailName, escenaInicial) en UN SOLO
        // paso de undo. Antes escribia el nombre a pelo y las refs quedaban rotas EN SILENCIO.
        if (g_nameEditObj && g_nameEditTarget == &g_nameEditObj->name)
            W3dRenameObject(g_nameEditObj, pt->field.text, true);
        g_nameEditTarget = NULL; g_nameEditObj = NULL; g_nameEditField = NULL;
    }
    // sync display cuando NO se edita. Solo si CAMBIO (sino redibuja infinito) + pide un redraw.
    if (!focus && ActiveObj && pt->field.text != ActiveObj->name){ pt->field.SetText(ActiveObj->name); g_redraw = true; }
}
static std::string* g_btnEditTarget = NULL;
static void SyncTextButton(Properties* p){
    if (!p || !p->propBtnText) return;
    Button2D* b = (ActiveObj && ActiveObj->getType() == ObjectType::button2d) ? (Button2D*)ActiveObj : NULL;
    PropText* pt = p->propBtnText;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc re-escribe el texto de antes)
    if (focus && !g_btnEditTarget && b) g_btnEditTarget = &b->text;
    if (focus && g_btnEditTarget && *g_btnEditTarget != pt->field.text){
        if (g_btnEditTarget->empty() != pt->field.text.empty()) p->target = NULL;
        *g_btnEditTarget = pt->field.text;   // vista previa EN VIVO
        g_redraw = true;
    }
    if (!focus && g_btnEditTarget) g_btnEditTarget = NULL;
    if (!focus && b && pt->field.text != b->text){ pt->field.SetText(b->text); g_redraw = true; }
}

static void SyncObjectName(Properties* p){
    if (!p) return;
    SyncFieldName(p->propNameObj);
    SyncFieldName(p->rowsT2d.name);   // los elementos 2D no muestran el tab Objeto:
    SyncFieldName(p->rowsImg.name);   // su Name vive arriba de su tarjeta contextual
    SyncFieldName(p->rowsRect.name);
    SyncFieldName(p->rowsCont.name);
    SyncFieldName(p->rowsS9.name);
    SyncFieldName(p->rowsBtn.name);
    SyncFieldName(p->propExpName);
    SyncFieldName(p->rowsVid.name);
    SyncFieldName(p->propUIName);
    // (la tarjeta Control ya no tiene campo Name: el nombre se edita en el outliner
    //  y en la pestania Objeto, que es donde vive para TODOS los demas tipos)
}

// TEXTO del elemento 2D: el campo propT2dText muestra t->text y, al perder el foco, escribe lo
// tipeado. Mismo patron que SyncObjectName (commit al desenfocar + sync de display).
static std::string* g_t2dEditTarget = NULL;
static void SyncText2D(Properties* p){
    if (!p || !p->propT2dText) return;
    Text2D* t = (ActiveObj && ActiveObj->getType() == ObjectType::text2d) ? (Text2D*)ActiveObj : NULL;
    PropText* pt = p->propT2dText;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc re-escribe el texto de antes)
    if (focus && !g_t2dEditTarget && t) g_t2dEditTarget = &t->text;
    if (focus && g_t2dEditTarget && *g_t2dEditTarget != pt->field.text){
        *g_t2dEditTarget = pt->field.text;   // VISTA PREVIA EN VIVO: cada tecla se ve en el lienzo
        g_redraw = true;
    }
    if (!focus && g_t2dEditTarget){
        g_t2dEditTarget = NULL;
    }
    if (!focus && t && pt->field.text != t->text){ pt->field.SetText(t->text); g_redraw = true; }
}

// DISTANCIAS del LOD: el campo muestra "20, 45, 90" y lo tipeado se aplica EN VIVO
// (el parseo de SetDistancesText es tolerante: numeros a medio tipear no rompen).
// Mismo patron que SyncText2D: sync de display al no tener foco.
static std::string g_lastLodDist; // ultimo texto APLICADO (no re-parsear el mismo por frame)
static void SyncLodDist(Properties* p){
    if (!p || !p->propLodDist) return;
    LOD* l = (ActiveObj && ActiveObj->getType() == ObjectType::lod) ? (LOD*)ActiveObj : NULL;
    PropText* pt = p->propLodDist;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc re-aplica las distancias de antes)
    if (focus && l && pt->field.text != g_lastLodDist){
        l->SetDistancesText(pt->field.text);   // vista previa EN VIVO en el viewport
        g_lastLodDist = pt->field.text;
        g_redraw = true;
    }
    if (!focus){
        g_lastLodDist.clear();
        if (l && pt->field.text != l->DistancesText()){
            pt->field.SetText(l->DistancesText()); // display fresco (cambio de objeto / undo)
            g_redraw = true;
        }
    }
}

// COPIAS de un Array: Instance::count es un entero sin signo y el campo edita un float. Se copian en cada cuadro: lo que
// cambia el campo va al Array; lo que cambia afuera (el undo, un script, otro Array elegido) vuelve al campo. Una
// instancia en modo espejo (de un archivo viejo) no tiene copias: el campo queda sin editar
static float g_instCopies = 1.0f, g_instLastCopies = 1.0f;
static Instance* g_instCopiesOf = NULL;
static void SyncInstCopies(Properties* p){
    if (!p || !p->propInstCopies) return;
    Instance* in = (ActiveObj && ActiveObj->getType() == ObjectType::instance) ? (Instance*)ActiveObj : NULL;
    if (in && in->mirror) in = NULL;
    p->propInstCopies->value = in ? &g_instCopies : NULL;
    if (in != g_instCopiesOf) {
        g_instCopiesOf = in;
        if (in) g_instCopies = g_instLastCopies = (float)in->count;
        return;
    }
    if (!in) return;
    if (g_instCopies != g_instLastCopies) {
        int n = (int)(g_instCopies + 0.5f);
        if (n < 1) n = 1;
        in->count = (size_t)n;
        g_instCopies = g_instLastCopies = (float)n;
        g_redraw = true;
    } else if ((float)in->count != g_instLastCopies) {
        g_instCopies = g_instLastCopies = (float)in->count;
        g_redraw = true;
    }
}

// TARGET del Mirror: el campo muestra el NOMBRE del objeto espejado y lo tipeado
// se aplica EN VIVO (se resuelve por nombre contra la escena; un nombre a medio
// tipear deja el target en NULL y el espejo simplemente no dibuja hasta acertar).
// Mismo patron que SyncLodDist.
static std::string g_lastMirrorTgt;
static void SyncMirrorTarget(Properties* p){
    if (!p || !p->propMirrorTarget) return;
    Mirror* m = (ActiveObj && ActiveObj->getType() == ObjectType::mirror) ? (Mirror*)ActiveObj : NULL;
    PropText* pt = p->propMirrorTarget;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc vuelve al target de antes)
    if (focus && m && pt->field.text != g_lastMirrorTgt){
        std::string* name = m->RefOwnName(0);
        if (name) *name = pt->field.text;
        m->SetOwnRef(0, SceneCollection ? FindObjectByName(SceneCollection, pt->field.text) : NULL);
        g_lastMirrorTgt = pt->field.text;
        g_redraw = true;
    }
    if (!focus){
        g_lastMirrorTgt.clear();
        if (m){
            std::string* name = m->RefOwnName(0);
            Object* tg = m->OwnRef(0);
            std::string show = tg ? tg->name : (name ? *name : std::string());
            if (pt->field.text != show){ pt->field.SetText(show); g_redraw = true; }
        }
    }
}

// ---- tarjeta FISICA (cuerpo rigido): acciones de sus botones ---------------
// el boton de tipo CICLA (Dynamic -> Static -> Character -> Mesh): en el telefono
// un dropdown de 4 opciones es mas lento que cuatro taps
static void ActionPhysTypeCycle(){
    if (!ActiveObj || !ActiveObj->physics) return;
    ActiveObj->physics->type = (ActiveObj->physics->type + 1) % 4;
    g_redraw = true;
}
static void ActionPhysRemove(){
    if (!ActiveObj || !ActiveObj->physics) return;
    W3dRigidForget(ActiveObj);
    delete ActiveObj->physics;
    ActiveObj->physics = NULL;
    g_redraw = true;
}

// (definidas mas abajo en este archivo; el selector de particula las usa antes)
std::string TextureName(Texture* t);
static std::string FileName(const std::string& path);
static void OpenMenuUnderButton(PopupMenu* menu, Button* button);
// ============================================================================
//  la tarjeta "Curve" (pestania 2 de una Curve): la FORMA -resolucion de las Bezier, el tubo (bevel), la
//  cinta (extrude), las tapas-, su MATERIAL y "Convert to Mesh". En Edit Mode sobre una curva de splines,
//  ademas el RADIO y el GIRO (tilt) de los puntos elegidos. Vive aca (y no como tarjeta declarada) por el
//  desplegable del material, el boton y los enteros (lados del tubo, resolucion).
// ============================================================================
bool LayoutCurveBezSync();            // (LayoutInput.cpp: el proxy de edicion -> las splines)
Curve* LayoutCurveInEdit();
// las filas son de CADA panel (puede haber varios Properties abiertos y cada uno libera sus tarjetas al cerrarse):
// guardarlas en estaticos compartidos dejaba punteros a filas ya liberadas del panel anterior
struct PropsCurveRows {
    GroupPropertie* card;
    PropFloat *res, *renderRes, *bevel, *bevelRes, *extrude, *radius, *tilt;
    PropBool *caps, *customRenderRes;
    PropButton *mat, *convert;
};
static std::map<Properties*, PropsCurveRows> gCvRows;
// las copias de lo que el panel muestra distinto de como se guarda (los puntos elegidos; el giro en grados)
static float gCvRadiusVal = 1.0f, gCvTiltDeg = 0.0f;
static Curve* PropsCurveActive() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::curve) ? (Curve*)ActiveObj : NULL;
}
static PropFloat* gFloatDrag = NULL;
static PropFloat* gTouchSlide = NULL;
static struct PropertyNumberKeys {
    Properties* panel;
    PropFloat* row;
    float* value;
    int dir;
    unsigned int started, stepped;
    bool material;
} gNumberKeys;

bool PropsNumberGestureActive(const PropertieBase* row) {
    return row && (row == gFloatDrag || row == gTouchSlide || row == gNumberKeys.row);
}

struct RotationPropertyEdit {
    PropertieBase* row;
    Object* object;
    Quaternion quaternion;
    Vector3 euler;
    float component;
};
static RotationPropertyEdit gRotationProperty;

static void FinishRotationProperty(const PropertieBase* row) {
    if (!row || gRotationProperty.row != row) return;
    gRotationProperty.row = NULL;
    gRotationProperty.object = NULL;
    UndoTransformConfirm();
}

static void BeforeRotationProperty(PropertieBase* row) {
    if (!ActiveObj || gRotationProperty.row == row) return;
    FinishRotationProperty(gRotationProperty.row);
    UndoTransformStartObj(ActiveObj);
    gRotationProperty.row = row;
    gRotationProperty.object = ActiveObj;
    gRotationProperty.quaternion = ActiveObj->Rot();
    gRotationProperty.euler = ActiveObj->rotEuler;
    gRotationProperty.component = *static_cast<PropFloat*>(row)->value;
}

static void RotationPropertyChanged() {
    PropertieBase* row = gRotationProperty.row;
    if (!row || gRotationProperty.object != ActiveObj) return;
    SyncActiveRotation();
    extern bool g_objectsMoved;
    g_objectsMoved = true;
    g_redraw = true;
    if (!PropsNumberGestureActive(row)) FinishRotationProperty(row);
}

static void DragPropertyNumber(PropFloat* row, float dx) {
    if (!dx) return;
    if (row->onBeforeChange == BeforeRotationProperty && ActiveObj && ActiveObj->rotMode == RotQuaternion) {
        Quaternion& display = ActiveObj->rotQuat;
        float Quaternion::* member = row->value == &display.w ? &Quaternion::w
                                    : row->value == &display.x ? &Quaternion::x
                                    : row->value == &display.y ? &Quaternion::y : &Quaternion::z;
        BeforeRotationProperty(row);
        if (gRotationProperty.object != ActiveObj) return;
        float& component = gRotationProperty.component;
        component = (std::max)(row->minVal, (std::min)(row->maxVal, component + dx * row->dragStep));
        // Derive each preview from the starting quaternion. Normalization changes
        // all four displayed values, so they cannot serve as the drag accumulator.
        Quaternion q = gRotationProperty.quaternion;
        if (component == q.*member) {
            ActiveObj->SetRotSnapshot(q, gRotationProperty.euler);
            extern bool g_objectsMoved;
            g_objectsMoved = true;
            g_redraw = true;
        } else {
            q.*member = component;
            display = q;
            RotationPropertyChanged();
        }
    } else {
        { // deslizador: el valor acompania al mouse (rango / ancho de la caja por pixel). Shift = fino (x0.1) en todo numero
          float stepPx = row->dragStep;
          if (row->slider && row->hasRange && row->sliderPx > 8.0f)
              stepPx = (row->maxVal - row->minVal) / row->sliderPx;
          if (LShiftPressed) stepPx *= 0.1f;
          row->Set(*row->value + dx * stepPx); }
    }
}

static void ActionEditPos();
static PropertieBase* gSpeedGesture = NULL;
static void FinishSpeedGesture(PropertieBase* row) {
    if (row && row == gSpeedGesture) {
        UndoKeyframesConfirm();
        gSpeedGesture = NULL;
    }
}
static void FinishLightNumber(const PropertieBase* row);
static void ReleasePropertyNumber(Properties& panel, PropFloat* row) {
    if (row && row->onChange == ActionEditPos) NormalEditReleaseAngles();
    FinishSpeedGesture(row);
    FinishRotationProperty(row);
    FinishLightNumber(row);
    TextureParameterRelease(panel, row);
}

void LayoutPropertyArrowRelease(int dir) {
    if (!gNumberKeys.panel || (dir && dir != gNumberKeys.dir)) return;
    Properties* panel = gNumberKeys.panel;
    PropFloat* row = gNumberKeys.row;
    const bool material = gNumberKeys.material;
    gNumberKeys.panel = NULL;
    gNumberKeys.row = NULL;
    gNumberKeys.material = false;
    ReleasePropertyNumber(*panel, row);
    if (material) UndoMaterialModCommit();
}
static bool gCurveDragUndo = false;

static bool PropsCurveCaptureChange(PropertieBase* row) {
    if (!PropsNumberGestureActive(row)) return true;
    if (gCurveDragUndo) return false;
    gCurveDragUndo = true;
    return true;
}

static void PropsCurveBeforeShapeEdit(PropertieBase* row) {
    if (PropsCurveCaptureChange(row)) UndoCaptureCurveSettings(PropsCurveActive());
}

static void PropsCurveBeforeResolutionEdit(PropertieBase* row) {
    PropsCurveBeforeShapeEdit(row);
    if (Curve* cv = PropsCurveActive()) cv->overrideSplineResolution = true;
}

static void PropsCurveBeforePointEdit(PropertieBase* row) {
    if (PropsCurveCaptureChange(row)) LayoutCurveCapturePointEdit(PropsCurveActive());
}

// la forma cambio: la geometria se rehace sola (Curve::UpdateGeometry compara); la RESOLUCION es de la
// teselacion, asi que esa si hay que rehacerla
static void PropsCurveShape() { W3dTouchedChanges(); RTInvalidate(); g_redraw = true; }
static void PropsCurveRes() {
    Curve* cv = PropsCurveActive();
    if (cv && cv->HasSplines()) { if (LayoutCurveInEdit() == cv) LayoutCurveBezSync(); cv->Tessellate(true); }
    PropsCurveShape();
}
// radio / giro: a TODOS los puntos elegidos (el valor que se ve es el del primero)
static void PropsCurvePointsApply(bool radius) {
    Curve* cv = PropsCurveActive();
    if (!cv || LayoutCurveInEdit() != cv || !cv->HasSplines()) return;
    LayoutCurveBezSync();
    for (size_t s = 0; s < cv->splines.size(); s++)
        for (size_t i = 0; i < cv->splines[s].points.size(); i++) {
            CurvePoint& q = cv->splines[s].points[i];
            if (!(q.sel & W3dCurveSelP)) continue;
            if (radius) q.radius = gCvRadiusVal < 0.0f ? 0.0f : gCvRadiusVal;
            else q.tilt = gCvTiltDeg * 3.14159265f / 180.0f;
        }
    cv->Tessellate(true);
    PropsCurveShape();
}
static void PropsCurveRadius() { PropsCurvePointsApply(true); }
static void PropsCurveTilt()   { PropsCurvePointsApply(false); }
// el MATERIAL: ninguno (el por defecto), uno del proyecto o uno nuevo
static PopupMenu* gCvMatMenu = NULL;
static std::vector<Material*> gCvMatList;
static void PropsCurveMatPicked(int id) {
    Curve* cv = PropsCurveActive();
    if (!cv) return;
    Material* material = NULL;
    if (id == 1) material = FactoryMaterial(new Material(FreeMaterialName()));
    else if (id >= 2 && id - 2 < (int)gCvMatList.size()) material = gCvMatList[(size_t)(id - 2)];
    else if (id != 0) return;
    if (cv->material == material) return;
    UndoCaptureCurveSettings(cv);
    cv->material = material;
    RebindMaterialMeshPart();
    PropsCurveShape();
}
static void PropsCurveMatMenu() {
    PropButton* b = PropButton::running;   // (la fila de ESTE panel que se toco)
    if (!b) return;
    Curve* cv = PropsCurveActive();
    if (!gCvMatMenu) { gCvMatMenu = new PopupMenu(); gCvMatMenu->action = PropsCurveMatPicked; }
    gCvMatMenu->Clear();
    gCvMatMenu->title = T("Material");
    gCvMatMenu->Add(T("Default"), 0)->green = (cv && !cv->material);
    gCvMatMenu->Add(T("New Material"), 1, IconType::material);
    gCvMatList.clear();
    for (size_t i = (size_t)MaterialsBase(); i < Materials.size(); i++) {
        Material* mt = Materials[i];
        if (!mt || mt == MaterialDefault) continue;
        gCvMatList.push_back(mt);
        gCvMatMenu->Add(mt->name, (int)gCvMatList.size() + 1)->green = (cv && cv->material == mt);
    }
    OpenMenuUnderButton(gCvMatMenu, b->button);
}
static void PropsCurveConvert() { LayoutConvertCurveToMesh(); }
static PropFloat* PropsCurveFloat(GroupPropertie* card, const char* name, const char* unit, float mn, float mx, float fine,
                                  float thick, float drag, bool integer, void (*change)()) {
    PropFloat* f = new PropFloat(T(name), unit);
    f->SetRange(mn, mx);
    f->fineStep = fine; f->thickStep = thick; f->dragStep = drag;
    f->integer = integer;
    f->onBeforeChange = PropsCurveBeforeShapeEdit;
    f->onChange = change;
    card->properties.push_back(f);
    return f;
}
static void PropsCurveBuild(Properties* p) {
    PropsCurveRows r;
    r.card = new GroupPropertie(T("Curve"));
    r.res      = PropsCurveFloat(r.card, "Viewport Resolution", "", 0.0f, 256.0f, 1.0f, 4.0f, 0.1f, true, PropsCurveRes);
    r.res->onBeforeChange = PropsCurveBeforeResolutionEdit;
    r.bevel    = PropsCurveFloat(r.card, "Bevel Depth", "m", 0.0f, 100000.0f, 0.01f, 0.1f, 0.002f, false, PropsCurveShape);
    r.bevelRes = PropsCurveFloat(r.card, "Bevel Resolution", "", 0.0f, 31.0f, 1.0f, 4.0f, 0.1f, true, PropsCurveShape);
    r.extrude  = PropsCurveFloat(r.card, "Extrude", "m", 0.0f, 100000.0f, 0.01f, 0.1f, 0.002f, false, PropsCurveShape);
    r.caps = new PropBool(T("Fill Caps"));
    r.caps->onBeforeChange = PropsCurveBeforeShapeEdit;
    r.caps->onChange = PropsCurveShape;
    r.card->properties.push_back(r.caps);
    r.customRenderRes = new PropBool(T("Custom Render Resolution"));
    r.customRenderRes->onBeforeChange = PropsCurveBeforeShapeEdit;
    r.customRenderRes->onChange = PropsCurveShape;
    r.card->properties.push_back(r.customRenderRes);
    r.renderRes = PropsCurveFloat(r.card, "Render Curve Resolution", "", 0.0f, 256.0f,
                                1.0f, 4.0f, 0.1f, true, PropsCurveShape);
    r.mat = new PropButton(T("Material"));
    r.mat->withLabel = true; r.mat->inColumn = true;
    r.mat->button->dropdown = true;
    r.mat->action = PropsCurveMatMenu;
    p->propMaterial->properties.insert(p->propMaterial->properties.begin(), r.mat);
    r.mat->hidden = true;
    r.radius = PropsCurveFloat(r.card, "Point Radius", "", 0.0f, 1000.0f, 0.1f, 1.0f, 0.01f, false, PropsCurveRadius);
    r.tilt   = PropsCurveFloat(r.card, "Point Tilt", "\xc2\xb0", -36000.0f, 36000.0f, 5.0f, 45.0f, 0.5f, false, PropsCurveTilt);
    r.radius->onBeforeChange = r.tilt->onBeforeChange = PropsCurveBeforePointEdit;
    r.convert = new PropButton(T("Convert to Mesh"), IconType::mesh);
    r.convert->action = PropsCurveConvert;
    r.card->properties.push_back(r.convert);
    p->GroupProperties.push_back(r.card);
    gCvRows[p] = r;   // (un panel nuevo en la direccion de uno cerrado pisa la entrada vieja: se arma antes de usarse)
}
static void PropsCurveBindF(PropFloat* f, float* v) { if (f && f->value != v) { f->value = v; PropsLayoutDirty(); } }
static void PropsCurveBindB(PropBool* row, bool* value) {
    if (row->value == value) return;
    row->value = value;
    PropsLayoutDirty();
}
static void PropsCurveUpdate(Properties* p, bool visible) {
    std::map<Properties*, PropsCurveRows>::iterator it = gCvRows.find(p);
    if (it == gCvRows.end()) return;
    PropsCurveRows& r = it->second;
    Curve* cv = visible ? PropsCurveActive() : NULL;
    if (r.card->visible != (cv != NULL)) { r.card->visible = (cv != NULL); PropsLayoutDirty(); }
    const bool hasSplines = cv && cv->HasSplines();
    const bool hasSplineSurface = hasSplines && (cv->bevelDepth > 0.0f || cv->extrude > 0.0f);
    PropsCurveBindF(r.res, hasSplines ? &cv->resolution : NULL);
    PropsCurveBindB(r.customRenderRes, hasSplineSurface ? &cv->useRenderResolution : NULL);
    PropsCurveBindF(r.renderRes, (hasSplineSurface && cv->useRenderResolution) ? &cv->renderResolution : NULL);
    PropsCurveBindF(r.bevel, cv ? &cv->bevelDepth : NULL);
    PropsCurveBindF(r.bevelRes, (cv && cv->bevelDepth > 0.0f) ? &cv->bevelResolution : NULL);
    PropsCurveBindF(r.extrude, cv ? &cv->extrude : NULL);
    PropsCurveBindB(r.caps, (cv && cv->bevelDepth > 0.0f) ? &cv->fillCaps : NULL);
    // los puntos elegidos (solo editando las splines de ESTA curva)
    CurvePoint* first = NULL;
    if (cv && LayoutCurveInEdit() == cv && cv->HasSplines())
        for (size_t s = 0; s < cv->splines.size() && !first; s++)
            for (size_t i = 0; i < cv->splines[s].points.size(); i++)
                if (cv->splines[s].points[i].sel & W3dCurveSelP) { first = &cv->splines[s].points[i]; break; }
    if (first) {
        if (g_propFloatEditing != r.radius) gCvRadiusVal = first->radius;
        if (g_propFloatEditing != r.tilt) gCvTiltDeg = first->tilt * 180.0f / 3.14159265f;
    }
    PropsCurveBindF(r.radius, first ? &gCvRadiusVal : NULL);
    PropsCurveBindF(r.tilt, first ? &gCvTiltDeg : NULL);
    { const bool hide = !cv || InteractionMode == EditMode; if (r.convert->hidden != hide) { r.convert->hidden = hide; PropsLayoutDirty(); } }
}

// tarjeta HITBOX (ViewPorts/PropsHitbox.cpp)
void PropsHitboxBuild(Properties* p);
void PropsHitboxUpdate(Properties* p, bool visible);
void PropsVrmBuild(Properties* p);
void PropsShapeKeysBuild(Properties* p);
void PropsShapeKeysUpdate(Properties* p, bool visible);
void PropsVrmUpdate(Properties* p, bool visible);
void PropsLightProbeBuild(Properties* p);
void PropsLightProbeUpdate(Properties* p, bool visible);
void PropsReflectionProbeBuild(Properties* p);
void PropsReflectionProbeUpdate(Properties* p, bool visible);
void PropsBakeBuild(Properties* p);
void PropsShadowsBuild(Properties* p);
static void ActionRecSaveAs();   // (la Biblioteca: Guardar como..., mas abajo)
void PropsShadowsUpdate(Properties* p, bool visible);
void PropsBakeUpdate(Properties* p, bool visible);
void PropsRoutineBuild(Properties* p);
void PropsRoutineUpdate(Properties* p, bool visible);
// la LISTA DE PASOS de la rutina: el checkbox de la derecha, arrastrar para mover, las teclas (X/Supr, G)
bool PropsRoutineClickValue(int row);
void PropsRoutineMoveStep(int from, int until);
bool PropsRoutineKey(int key);
bool PropsRoutineGrabbing();
void PropsRoutineGrabMouse(int dy);
void PropsRoutineGrabEnd(bool confirm);
// tarjeta INSTANCIA DE PREFAB (ViewPorts/PropsPrefab.cpp)
void PropsPrefabBuild(Properties* p);
void PropsPrefabUpdate(Properties* p, int tab);
static const char* MixName(int m);   // nombre del modo de mezcla (reusa el del material, definido mas abajo)

// TEXTURA del objeto Particulas: dropdown de texturas ya cargadas + "Load Texture" (file browser), IGUAL que
// el material/Image2D. La particula guarda su textura como std::string (ruta) y la resuelve en render con
// Texture2DGet, asi que -como Image2D- el dropdown escribe la RUTA (no un Texture*): save/load/render/lua
// no se tocan. Patron: menu lazy con action registrado una vez; Clear()+repoblar Textures[5..] al abrir.
static PopupMenu* MenuPartTexture = NULL;
static Particles* ActivePart(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::particles) ? (Particles*)ActiveObj : NULL;
}
static void ParticleKey(PropertieBase* row, int channel) {
    row->animProp = AnimParticle;
    row->animComp = channel;
}

// callback del file browser: importa (copia al .w3d) y aplica la ruta a la particula
static void PartPickedTexture(const std::string& pickedPath){
    Particles* pt = ActivePart(); if (!pt) return;
    const std::string path = W3dLoadExternal(pickedPath);   // (queda afuera: referencia externa)
    pt->texture = path;
    TextureTake(path);   // la registra en Textures[] para que aparezca en el dropdown la proxima vez
    if (PropsActive && PropsActive->propPartTexture)
        PropsActive->propPartTexture->button->text = FileName(path);
    g_redraw = true;
}
// 0 = No Texture; 1 = Load Texture (browser); 2+ = Textures[5 + id - 2] (las 5 primeras son de la UI)
static void ActionPartPickedTexture(int id){
    if (OpenIndexedTextureSource(id, ActionPartPickedTexture)) return;
    Particles* pt = ActivePart(); if (!pt) return;
    if (id == 0) { pt->texture = ""; }
    else if (id == 1) {
        OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .gif", PartPickedTexture);
        return;
    } else if (5 + id - 2 < (int)Textures.size()) {
        pt->texture = Textures[5 + id - 2]->path;   // guarda la RUTA (no el Texture*)
    }
    if (PropsActive && PropsActive->propPartTexture)
        PropsActive->propPartTexture->button->text = FileName(pt->texture);
    g_redraw = true;
}
static void ActionMenuPartTexture(){
    if (!PropsActive || !ActivePart()) return;
    if (!MenuPartTexture) { MenuPartTexture = new PopupMenu(); MenuPartTexture->action = ActionPartPickedTexture; }
    MenuPartTexture->Clear();
    MenuPartTexture->Add(T("No Texture"), 0, IconType::notifError);
    AddTextureSources(MenuPartTexture, 1);
    for (size_t i = 5; i < Textures.size(); i++)
        MenuPartTexture->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    OpenMenuUnderButton(MenuPartTexture, PropsActive->propPartTexture->button);
}

// MEZCLA del objeto Particulas: dropdown con TODOS los modos del motor (w3dEngine::Mezcla), mismo patron que
// el "Blend Mode" del material. Reemplaza a los dos checkbox aditivo/sustractivo.
static PopupMenu* MenuPartMix = NULL;
static void ActionPartPickedMix(int id){
    Particles* pt = ActivePart(); if (!pt) return;
    if (id < 0 || id >= (int)w3dEngine::MixCount_) return;
    pt->mix = id;
    if (PropsActive && PropsActive->propPartMix)
        PropsActive->propPartMix->button->text = MixName(id);
    g_redraw = true;
}
static void ActionMenuPartMix(){
    if (!PropsActive || !ActivePart()) return;
    if (!MenuPartMix){ MenuPartMix = new PopupMenu(); MenuPartMix->action = ActionPartPickedMix; }
    MenuPartMix->Clear();
    for (int i = 0; i < (int)w3dEngine::MixCount_; i++)
        MenuPartMix->Add(MixName(i), i, IconType::material);
    OpenMenuUnderButton(MenuPartMix, PropsActive->propPartMix->button);
}

// MEZCLA de una IMAGEN 2D (mismo menu que las particulas): Alpha normal, Aditiva para brillos de HUD, etc.
static Image2D* Img2dActive();      // (definido mas abajo)
static PopupMenu* MenuImgMix = NULL;
static void ActionImgPickedMix(int id){
    if (!ActiveObj || (ActiveObj->getType() != ObjectType::image2d && ActiveObj->getType() != ObjectType::video2d)) return;
    if (id < 0 || id >= (int)w3dEngine::MixCount_) return;
    static_cast<Element2D*>(ActiveObj)->mix = id;
    g_redraw = true;
}
static void ActionMenuImgMix(){
    if (!PropsActive || !ActiveObj) return;
    PropButton* blend = ActiveObj->getType() == ObjectType::video2d ? PropsActive->rowsVid.mix :
                        ActiveObj->getType() == ObjectType::image2d ? PropsActive->propImgMix : NULL;
    if (!blend) return;
    if (!MenuImgMix){ MenuImgMix = new PopupMenu(); MenuImgMix->action = ActionImgPickedMix; }
    MenuImgMix->Clear();
    for (int i = 0; i < (int)w3dEngine::MixCount_; i++)
        MenuImgMix->Add(MixName(i), i, IconType::material);
    OpenMenuUnderButton(MenuImgMix, blend->button);
}

// ---- PARTICULAS AVANZADAS: la FORMA (dropdown) y los int espejados en float ----
static const char* ShapeNamePart(int f){
    return f == w3dEngine::ShapeStretched ? T("Stretched") : f == w3dEngine::ShapeLine ? T("Line (trail)") : T("Billboard");
}
static PopupMenu* MenuPartShape = NULL;
static void ActionPartPickedShape(int id){
    Particles* pt = ActivePart(); if (!pt) return;
    if (id < 0 || id > 2) return;
    pt->shape = id;
    if (PropsActive && PropsActive->propPartShape) PropsActive->propPartShape->button->text = ShapeNamePart(id);
    g_redraw = true;
}
static void ActionMenuPartShape(){
    if (!PropsActive || !ActivePart()) return;
    if (!MenuPartShape){ MenuPartShape = new PopupMenu(); MenuPartShape->action = ActionPartPickedShape; }
    MenuPartShape->Clear();
    MenuPartShape->title = T("Shape");
    for (int i = 0; i < 3; i++) MenuPartShape->Add(ShapeNamePart(i), i, IconType::circle);
    OpenMenuUnderButton(MenuPartShape, PropsActive->propPartShape->button);
}
static int RoundedPos(float v, int lo, int hi){ int n = (int)(v + 0.5f); if (n < lo) n = lo; if (n > hi) n = hi; return n; }
static void ActionPartIntsChange(){
    Particles* pt = ActivePart(); if (!pt || !PropsActive) return;
    pt->flipFrames  = RoundedPos(PropsActive->partFlipC, 0, 256);
    pt->flipCols    = RoundedPos(PropsActive->partFlipCols, 1, 64);
    pt->flipRows    = RoundedPos(PropsActive->partFlipRows, 1, 64);
    pt->trailPoints = RoundedPos(PropsActive->partTrailPts, 2, w3dEngine::ParticleMaxTrail);
    g_redraw = true;
}

// (el COLOR del objeto Particulas ya no es campo de texto: es un PropColor -> ColorPicker de Whisk3D, bindeado
//  directo a Particles::color[4] como el material. Ver el bind en el bloque PARTICULAS de Rebind.)

// nombre corto de una textura (el archivo, sin la ruta)
std::string TextureName(Texture* t){
    if (!t) return std::string(T("No Texture"));
    std::string n = t->path;
    size_t pos = n.find_last_of("/\\");
    if (pos != std::string::npos) n = n.substr(pos + 1);
    return n.empty() ? std::string(T("Texture")) : n;
}

// el desplegable del selector de texturas del mesh part
static PopupMenu* MenuTextures = NULL;
void PickerGrid(PopupMenu* menu) {
    menu->gridCols = 4;
    menu->gridCell = 40 * GlobalScale;
}
static PopupMenu* MenuTexturesNormal = NULL; // selector de la textura de NORMAL MAP (mat->normalTexture)
static PopupMenu* MenuTexturesB = NULL;      // selector de la TEXTURA B (mat->textureB: mezcla de texturas en una pasada)

// "Load Texture": cada plataforma lo cablea (PC: abre el browser compartido en
// main.cpp). Carga la imagen y la asigna a 'mat' (async).
void (*DialogLoadTexture)(Material* mat) = NULL;
// "Load Texture" del normal map: usa el MISMO DialogLoadTexture (browser COMPARTIDO, anda en los 4 OS) pero
// con este flag prendido -> el callback de carga de cada plataforma asigna a mat->normalTexture en vez de
// mat->texture. (Antes habia un DialogoCargarNormalMap aparte SOLO cableado en PC -> en Symbian no abria nada.)
bool gLoadTextureAsNormal = false;
bool gLoadTextureAsB = false;   // idem para la TEXTURA B (mezcla de texturas): main.cpp / w3dlayout.cpp la dejan en mat->textureB

// 0 = No Texture; 1 = Load Texture (dialogo); 2+ = Textures[5 + id - 2]
// (las primeras 5 son de la UI: font/origen/cursor/linea/lampara)
static void ActionPickedTexture(int id){
    if (OpenIndexedTextureSource(id, ActionPickedTexture)) return;
    if (!PropsActive) return;
    Material* mat = ActiveMaterialUI();   // el del mesh part activo, o el elegido en el outliner
    if (!mat) return;

    // (la RANURA del material retiene su textura y suelta la anterior: Textures.h, TextureSetIn)
    if (id == 0) {
        TextureSetIn(mat->texture, NULL); // No Texture
    } else if (id == 1) {
        // Load Texture: el browser COMPARTIDO carga la imagen y la asigna a
        // 'mat' (async: el rebind lo hace el callback al elegir el archivo)
        if (DialogLoadTexture) { gLoadTextureAsNormal = false; DialogLoadTexture(mat); return; }
    } else if (5 + id - 2 < (int)Textures.size()) {
        TextureSetIn(mat->texture, Textures[5 + id - 2]);
        mat->textureOn = true;
        mat->reflectionProbe = false;   // (una textura elegida a mano: ya no es "la sonda mas cercana")
    }
    RebindMaterialMeshPart();
}
// LAS SONDAS DE REFLEJO (el submenu del selector de la textura): la imagen 360 de una sonda como REFLEJO del material
// (prende el reflejo en "Equirectangular 360"), o "La sonda mas cercana": cada malla usa la de su lugar
static PopupMenu* MenuTexProbes = NULL;
static std::vector<ReflectionProbe*> gMenuProbes;
static void ActionTexPickedProbe(int id) {
    Material* mat = ActiveMaterialUI();
    if (!mat) return;
    ReflectionProbe* s = NULL;
    if (id == 0) {   // la mas cercana: la textura queda la de la sonda de la malla activa (o la primera), por si no hay gancho
        float p[3] = { 0, 0, 0 };
        if (ActiveObj) { Matrix4 W; ActiveObj->GetWorldMatrix(W); p[0] = W.m[12]; p[1] = W.m[13]; p[2] = W.m[14]; }
        // (con las sondas apagadas en el menu Overlays de la vista igual se elige: eso es solo para mirar)
        extern bool g_w3dReflectionProbesOn;
        const bool before = g_w3dReflectionProbesOn; g_w3dReflectionProbesOn = true;
        s = ReflectionProbeFor(p);
        g_w3dReflectionProbesOn = before;
    } else if (id - 1 < (int)gMenuProbes.size()) s = gMenuProbes[(size_t)(id - 1)];
    Texture* t = s ? s->Image() : NULL;
    if (!t) { Notify(T("Bake the reflection probe first"), true); return; }
    UndoMaterialModStart(mat);
    TextureSetIn(mat->texture, t);
    mat->textureOn = true;
    mat->chrome = true;
    mat->reflectMode = 2;   // (la imagen de la sonda es un 360)
    mat->reflectionProbe = (id == 0);
    UndoMaterialModCommit();
    PropertiesLayoutDirty = true;
    RebindMaterialMeshPart();
}

// ESTANDAR de los desplegables de Properties: abre 'menu' JUSTO debajo de 'boton', tocando su borde inferior
// (sin gap; el borde superior del menu se funde con el del boton, como los menus de la barra). Un solo lugar ->
// todos los dropdowns quedan iguales y bien pegados (antes cada accion lo calculaba a mano con un gap de mas).
static void OpenMenuUnderButton(PopupMenu* menu, Button* button);
// (la misma puerta para las tarjetas que viven en su propio archivo: PropsRutina)
void PropsOpenMenuUnderButton(PopupMenu* menu, Button* button) { OpenMenuUnderButton(menu, button); }
static void OpenMenuUnderButton(PopupMenu* menu, Button* button){
    if (!menu || !button) return;
    // el menu se engancha al borde DERECHO del boton (nunca al izquierdo): los items quedan
    // alineados con la columna de valores, que es donde esta el desplegable.
    menu->Resize();   // para conocer su ancho antes de posicionarlo
    menu->Open(button->sx + button->width - menu->width,
                button->sy + button->height - GlobalScale, MenuScreenW, MenuScreenH);
    OpenMenu = menu;
}

// (el mismo, para las tarjetas declaradas: ui/panels/Panels.cpp)
void PropsOpenMenuUnder(PopupMenu* menu, Button* button) { OpenMenuUnderButton(menu, button); }

// ============================================================================
//  TARJETA "3D Mesh": LA MALLA COMO RECURSO (objects/MeshResource.h, io/ProjectMeshes.h).
//  Que malla del proyecto usa el objeto (desplegable con todas + "New Copy"), su NOMBRE
//  (renombra el recurso: lo ven todos los objetos que la usan), su CARPETA (cosmetica: ordena
//  la vista de mallas), cuantos objetos de la escena la usan y "Make Single User" (el objeto
//  pasa a una copia propia). Todo con Ctrl+Z.
// ============================================================================
static PopupMenu* MenuMeshes3D = NULL;
// id del menu - 1 -> SERIAL del recurso (se rearma en cada apertura). El serial y no el puntero:
// el registro se purga (W3dMeshesPurgeUnused) y un menu abierto no puede quedar colgando
static std::vector<int> gMeshesMenu;
static Mesh* ActiveMeshProps() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
}
static void ActionMesh3DPicked(int id) {
    Mesh* m = ActiveMeshProps();
    if (!m) return;
    if (W3dReadOnlyMeshNotice(m, false)) return;   // (lo que genera un proxy usa la malla que dice su libreria)
    if (id == 0) W3dMeshNewCopy(m);
    else if (id - 1 < (int)gMeshesMenu.size()) {
        MeshResource* r = W3dMeshResourceBySerial(gMeshesMenu[(size_t)(id - 1)]);
        if (r) W3dMeshAssign(m, r);
    }
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
static void ActionMenuMeshes3D() {
    if (!PropsActive || !PropsActive->propBtnMeshSel) return;
    Mesh* m = ActiveMeshProps();
    if (!m) return;
    if (W3dReadOnlyMeshNotice(m, false)) return;
    if (!MenuMeshes3D) { MenuMeshes3D = new PopupMenu(); MenuMeshes3D->action = ActionMesh3DPicked; }
    MenuMeshes3D->Clear();
    MenuMeshes3D->Add(T("New Copy"), 0, IconType::plus);
    gMeshesMenu.clear();
    const std::vector<MeshResource*>& reg = W3dMeshesRegistry();
    for (size_t i = 0; i < reg.size(); i++) {
        gMeshesMenu.push_back(reg[i]->serial);
        if (reg[i]->deleted) continue;   // (el usuario lo borro de la biblioteca: vive solo para el undo)
        const bool current = (reg[i] == m->mesh);
        MenuItem* it = MenuMeshes3D->Add(reg[i]->name, (int)i + 1, current ? IconType::notifOk : IconType::mesh);
        if (it) it->green = current;
    }
    OpenMenuUnderButton(MenuMeshes3D, PropsActive->propBtnMeshSel->button);
}
static void ActionMeshMakeUnique() {
    Mesh* m = ActiveMeshProps();
    if (!m || !W3dMeshShared(m)) return;
    if (W3dReadOnlyMeshNotice(m, false)) return;
    if (W3dMeshMakeUnique(m)) Notify(T("Mesh made single user"), false);
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
// LO DE UNA LIBRERIA NO SE EDITA (W3dMeshReadOnly): las filas que editan se ocultan por frame. Compara antes
// de asignar (sin redibujado infinito); un cambio de alto re-layoutea
void VisibleIfChanges(Button* b, bool v) {
    if (b && b->visible != v) { b->visible = v; PropertiesLayoutDirty = true; g_redraw = true; }
}
static void HiddenIfChanges(PropButton* p, bool o) {
    if (p && p->hidden != o) { p->hidden = o; PropertiesLayoutDirty = true; g_redraw = true; }
}
void HiddenIfChanges(PropLabel* p, bool o) {
    if (p && p->hidden != o) { p->hidden = o; PropertiesLayoutDirty = true; g_redraw = true; }
}
static void ReadOnlyRow(PropButtonRow* f) {   // (solo oculta: la regla de cada fila la repone despues)
    if (f) for (size_t b = 0; b < f->buttons.size(); b++) VisibleIfChanges(f->buttons[b], false);
}

// lo que la tarjeta muestra, por frame (compara antes de asignar: sin redibujado infinito). TODA malla es un
// recurso (la biblioteca): el selector dice su nombre, con un '*' si no esta guardado
static void SyncMesh3D(Properties* p, Mesh* m) {
    if (!p || !m || !p->propBtnMeshSel || !p->propLblMeshUses || !p->propBtnMeshUnique) return;
    if (!m->mesh) W3dMeshesEnsureResources();   // la que nacio en este cuadro
    std::string sel = m->mesh ? m->mesh->name : m->name;
    if (m->mesh && W3dChangesResourceDirty(W3D_VIEW_MESHES, m->mesh->name)) sel += "*";
    if (p->propBtnMeshSel->button->text != sel) { p->propBtnMeshSel->button->text = sel; g_redraw = true; }
    const int us = m->mesh ? W3dMeshResourceUsersInScene(m->mesh) : 1;
    char b[96]; snprintf(b, sizeof(b), "%s: %d", T("Users"), us);
    if (p->propLblMeshUses->name != b) { p->propLblMeshUses->name = b; g_redraw = true; }
    // (lo que genera un PROXY usa la malla que dice su libreria: no se separa)
    const bool hide = !(m->mesh && us > 1) || W3dMeshReadOnly(m, false);
    if (p->propBtnMeshUnique->hidden != hide) { p->propBtnMeshUnique->hidden = hide; PropertiesLayoutDirty = true; }
    // el aviso de SOLO LECTURA: su recurso es de una libreria (o la genero un proxy)
    HiddenIfChanges(p->propLblMeshLib, !W3dMeshReadOnly(m, true));
}

static void ActionMenuTextures(){
    if (!PropsActive) return;
    if (!ActiveMaterialUI()) return;   // un mesh part con material, o el material elegido en el outliner
    if (!MenuTextures) {
        MenuTextures = new PopupMenu();
        MenuTextures->action = ActionPickedTexture;
    }
    MenuTextures->Clear(); // las texturas cargadas van cambiando
    PickerGrid(MenuTextures);
    MenuTextures->Add(T("None"), 0, IconType::close);
    AddTextureSources(MenuTextures, 1);
    // (las imagenes de las sondas de reflejo van aparte, en su submenu: no se mezclan con las texturas)
    for (size_t i = 5; i < Textures.size(); i++) {
        if (ReflectionProbeIsOwn(Textures[i])) continue;
        MenuTextures->Add(TextureName(Textures[i]),
                              2 + (int)(i - 5), IconType::texture);
    }
    ReflectionProbeList(gMenuProbes);
    if (!gMenuProbes.empty()) {
        if (!MenuTexProbes) { MenuTexProbes = new PopupMenu(); MenuTexProbes->action = ActionTexPickedProbe; }
        MenuTexProbes->Clear();
        MenuTexProbes->title = T("Reflection Probes");
        Material* mat = ActiveMaterialUI();
        MenuItem* it = MenuTexProbes->Add(T("Nearest probe (automatic)"), 0, IconType::photo);
        if (it && mat) it->green = mat->chrome && mat->reflectionProbe;
        for (size_t k = 0; k < gMenuProbes.size(); k++) {
            it = MenuTexProbes->Add(gMenuProbes[k]->name, 1 + (int)k, IconType::photo);
            if (it && mat) it->green = mat->chrome && !mat->reflectionProbe && mat->texture && !gMenuProbes[k]->texture.empty() &&
                                       mat->texture->path == gMenuProbes[k]->texture;
        }
        MenuItem* sm = MenuTextures->Add(T("Reflection Probes"), 999999, IconType::photo, MenuTexProbes);   // (id que no elige nada)
        if (sm) sm->lineUp = true;
    }
    OpenMenuUnderButton(MenuTextures, PropsActive->propBtnTexture->button);
}

// === NORMAL MAP: selector de textura (mirror del de la textura base, pero -> mat->normalTexture) ===
static void ActionPickedNormalTex(int id){
    if (OpenIndexedTextureSource(id, ActionPickedNormalTex)) return;
    if (!PropsActive) return;
    Material* mat = ActiveMaterialUI();
    if (!mat) return;
    // (UNA fila: tener una textura de normal map ES tener normal map; "None" lo apaga)
    if (id == 0) { TextureSetIn(mat->normalTexture, NULL); mat->normalMap = false; }   // sin normal map (la ranura suelta la suya)
    else if (id == 1) { if (DialogLoadTexture) { gLoadTextureAsNormal = true; DialogLoadTexture(mat); return; } } // cargar archivo (MISMO browser que la textura base, flag -> normalTexture)
    else if (5 + id - 2 < (int)Textures.size()) { TextureSetIn(mat->normalTexture, Textures[5 + id - 2]); mat->normalMap = true; } // una ya cargada
    PropertiesLayoutDirty = true;   // (Reflection se oculta/aparece con el normal map)
    RebindMaterialMeshPart();
}

static void ActionMenuTexturesNormal(){
    if (!PropsActive) return;
    if (!ActiveMaterialUI()) return;
    if (!MenuTexturesNormal) {
        MenuTexturesNormal = new PopupMenu();
        MenuTexturesNormal->action = ActionPickedNormalTex;
    }
    MenuTexturesNormal->Clear();
    PickerGrid(MenuTexturesNormal);
    MenuTexturesNormal->Add(T("None"), 0, IconType::close);
    AddTextureSources(MenuTexturesNormal, 1);
    for (size_t i = 5; i < Textures.size(); i++) {
        MenuTexturesNormal->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    }
    OpenMenuUnderButton(MenuTexturesNormal, PropsActive->propBtnNormalTex->button);
}

// === LOS MAPAS DEL MATERIAL (W3dMatMap): el color base, el normal map y los del trazado de rayos (emision,
//     rugosidad, metalico, alfa). Cada fila: [nombre] [numero / textura] [la capa UV] [la textura, o el numero para
//     toda la superficie]. La base y el normal map son siempre textura (su selector de siempre) ===
int gLoadTextureMap = -1;   // >= 0: el "Load Texture" de ESE mapa (lo atiende el browser, main.cpp / w3dlayout.cpp)
static int gMapMenu = -1;   // el mapa del menu abierto
static Mesh* ActiveMeshUI();
static PopupMenu* MenuTexturesMap = NULL;
static PopupMenu* MenuUVMap = NULL;
static PropButton* MapButton(Properties* p, int k) {
    if (!p || k < 0 || k >= W3D_MAPS) return NULL;
    if (k == W3D_MAP_BASE) return p->propBtnTexture;
    if (k == W3D_MAP_NORMAL) return p->propBtnNormalTex;
    return p->propMap[k];
}
static bool MaterialEditableUI(Material* m) { return m && m != MaterialDefault && m->lib.empty(); }
// LA FUERZA DE LA EMISION del material (formato/material-animado.md): fila de la tarjeta Material enlazada DIRECTO a su
// campo (como Transmission), animable (su rombo: AnimMatEmitStrength)
static PropFloat* gPropMatEmitK = NULL;
// los canales de un MATERIAL en la animacion de escena activa (objects/ObjectMode.cpp)
extern int  AnimMatChannelState(Material* m, int prop, int comp, int frame);
extern void AnimMatChannelToggle(Material* m, int prop, int comp, int frame);
extern bool AnimMatChannelInsertKey(Material* m, int prop, int comp, int frame);
extern bool AnimMatChannelDeleteAll(Material* m, int prop, int comp);
extern bool AnimMatChannelCopyKey(Material* m, int prop, int comp, int frame, std::vector<keyFrame>& out);
extern bool AnimMatChannelPasteKey(Material* m, int prop, int comp, int frame, const std::vector<keyFrame>& in);
// el NUMERO de un mapa de valor (la rugosidad, el metalico, el alfa, la transmision, el IOR; la emision es un color)
static float* MapValue(Material* m, int k) {
    if (!m) return NULL;
    if (k == W3D_MAP_ROUGHNESS) return &m->rtRoughness;
    if (k == W3D_MAP_METALLIC) return &m->rtMetallic;
    if (k == W3D_MAP_ALPHA) return &m->diffuse[3];
    if (k == W3D_MAP_TRANSMISSION) return &m->transmission;
    if (k == W3D_MAP_IOR) return &m->ior;
    return NULL;
}
// el RANGO de ese numero (el de la barra, el arrastre y lo que se tipea): 0..1, el IOR 1..3 (1 = sin refraccion)
static void MapRange(int k, float& lo, float& hi) {
    if (k == W3D_MAP_IOR) { lo = 1.0f; hi = 3.0f; } else { lo = 0.0f; hi = 1.0f; }
}
// cuanto de la barra se llena (0..1)
static float MapBar(int k, float v) {
    float lo, hi; MapRange(k, lo, hi);
    const float f = (v - lo) / (hi - lo);
    return f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
}
// la TRANSMISION que deja de ser 0 con el IOR todavia en 1 (el de fabrica: sin refraccion, el de lo transparente por alfa)
// pasa el IOR a 1.5 (vidrio): con IOR 1 el vidrio no dobla nada y parecia que la transmision no hacia nada
static void TransmissionGlass(Material* m) {
    if (m && (m->transmission > 0.0f || m->mapWithTexture[W3D_MAP_TRANSMISSION]) && m->ior == 1.0f) m->ior = 1.5f;
}
// la fila del IOR: con transmision (la parte de vidrio, su numero o su textura) o con lo transparente por alfa
static bool IORVisible(const Material* m) {
    return m && (m->transmission > 0.0f || m->mapWithTexture[W3D_MAP_TRANSMISSION] || m->transparent);
}
// "0.50" sin printf de punto flotante (no anda en estlib, Symbian)
static std::string NumMapText(float v) {
    if (v < 0.0f) v = 0.0f;
    const int c = (int)(v * 100.0f + 0.5f);
    char b[24]; sprintf(b, "%d.%02d", c / 100, c % 100);
    return b;
}
static bool NumMapRead(const std::string& t, float& out) {
    double ent = 0.0, frac = 0.0, div = 1.0; bool point = false, any = false;
    for (size_t i = 0; i < t.size(); i++) {
        const char ch = t[i];
        if (ch >= '0' && ch <= '9') { any = true; if (point) { div *= 10.0; frac = frac * 10.0 + (ch - '0'); } else ent = ent * 10.0 + (ch - '0'); }
        else if ((ch == '.' || ch == ',') && !point) point = true;
        else if (ch == ' ') continue;
        else return false;
    }
    if (!any) return false;
    out = (float)(ent + frac / div);
    return true;
}
// ---- el NUMERO en el lugar: el boton se vuelve un campo; al soltar el foco (Enter, click afuera) se aplica, con undo
static TextField g_mapNum;
static Button* g_mapNumButton = NULL;
static int g_mapNumK = -1;
static Material* g_mapNumMat = NULL;
static void TransparentFromAlpha(Material* m);
static void MapNumEdit(int k) {
    Material* mat = ActiveMaterialUI();
    float* v = MapValue(mat, k);
    PropButton* b = MapButton(PropsActive, k);
    if (!v || !b || !MaterialEditableUI(mat)) return;
    g_mapNumButton = b->button; g_mapNumK = k; g_mapNumMat = mat;
    g_mapNum.SetText(NumMapText(*v));
    g_mapNum.numeric = true;                 // (solo numeros y la matematica: el keypad escribe digitos)
    g_mapNum.SelectAll();                    // (la 1ra tecla reemplaza)
    b->button->editField = &g_mapNum;
    TextFieldFocus(&g_mapNum);
    // (es un NUMERO: el teclado numerico, no el de texto)
    { extern bool g_uiTapInProgress; void KeyboardNumberFieldOpen(const std::string&); if (g_uiTapInProgress) KeyboardNumberFieldOpen(b->name); }
    g_redraw = true;
}
// (cada cuadro, Properties::Render) el campo del numero perdio el foco: se aplica lo tipeado (Esc ya lo restauro)
static void MapNumContinue() {
    if (!g_mapNumButton || g_activeTextField == &g_mapNum) return;
    g_mapNumButton->editField = NULL;
    g_mapNumButton = NULL;
    Material* mat = g_mapNumMat; g_mapNumMat = NULL;
    bool live = false;
    for (size_t i = 0; i < Materials.size() && !live; i++) live = (Materials[i] == mat);
    float* v = live ? MapValue(mat, g_mapNumK) : NULL;
    float n = 0.0f;
    if (v && (NumMapRead(g_mapNum.text, n) || W3dEvalExpr(g_mapNum.text, n))) {   // (un numero, o una cuenta: "1/3")
        float lo, hi; MapRange(g_mapNumK, lo, hi);
        if (n < lo) n = lo;
        if (n > hi) n = hi;
        if (n != *v) {
            UndoMaterialModStart(mat); *v = n;
            if (g_mapNumK == W3D_MAP_ALPHA) TransparentFromAlpha(mat);
            if (g_mapNumK == W3D_MAP_TRANSMISSION) TransmissionGlass(mat);
            UndoMaterialModCommit(); RTInvalidate();
        }
    }
    RebindMaterialMeshPart();
    g_redraw = true;
}
static void ActionMapMode(int k);
static void ActionTexturePickedMap(int id) {
    if (OpenIndexedTextureSource(id, ActionTexturePickedMap)) return;
    Material* mat = ActiveMaterialUI();
    const int k = gMapMenu;
    if (!PropsActive || !MaterialEditableUI(mat) || k < W3D_MAP_EMISSION || k >= W3D_MAPS) return;
    if (id == SourceValue) { ActionMapMode(k); return; }
    if (id == 0) {   // "None": suelta la textura y el mapa vuelve al NUMERO
        UndoMaterialModStart(mat);
        TextureSetIn(mat->mapTex[k], NULL);
        mat->mapWithTexture[k] = false;
        UndoMaterialModCommit();
    } else if (id == 1) {
        if (DialogLoadTexture) { gLoadTextureAsNormal = false; gLoadTextureMap = k; DialogLoadTexture(mat); return; }
    } else if (5 + id - 2 < (int)Textures.size()) {
        extern void W3dMaterialSetMap(Material* mat, Texture* tex, int map);   // (DropResource.cpp: con undo)
        W3dMaterialSetMap(mat, Textures[5 + id - 2], k);
    }
    RTInvalidate();
    RebindMaterialMeshPart();
}
static void OpenMenuTextureMap(int k) {
    PropButton* b = MapButton(PropsActive, k);
    if (!b) return;
    gMapMenu = k;
    if (!MenuTexturesMap) { MenuTexturesMap = new PopupMenu(); MenuTexturesMap->action = ActionTexturePickedMap; }
    MenuTexturesMap->Clear();
    PickerGrid(MenuTexturesMap);
    MenuTexturesMap->Add(T(k == W3D_MAP_EMISSION ? "Color" : "Number"), SourceValue, IconType::number);
    MenuTexturesMap->Add(T("None"), 0, IconType::close);
    AddTextureSources(MenuTexturesMap, 1);
    for (size_t i = 5; i < Textures.size(); i++) MenuTexturesMap->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    OpenMenuUnderButton(MenuTexturesMap, b->button);
}
// el material es TRANSPARENTE si su Alfa lo pide: un numero menor que 1, o una textura de alfa (el tilde se fue)
static void TransparentFromAlpha(Material* m) {
    if (!m) return;
    const bool t = m->diffuse[3] < 0.999f || m->mapWithTexture[W3D_MAP_ALPHA];
    if (m->transparent != t) { m->transparent = t; PropertiesLayoutDirty = true; }
}
// el CUADRADITO del color base (al lado de la textura): su selector de color
static void ActionColorBase() {
    Material* mat = ActiveMaterialUI();
    PropButton* b = PropsActive ? PropsActive->propBtnTexture : NULL;
    if (!MaterialEditableUI(mat) || !b || b->nExtras < 1) return;
    if (!colorPicker) colorPicker = new ColorPicker();
    colorPicker->Open(mat->diffuse, b->extras[0]->sx, b->extras[0]->sy + b->extras[0]->height);
}
// ARRASTRAR el numero de un mapa (rugosidad, metalico, alfa): de izquierda a derecha va de 0 a 1; soltar sin moverlo
// lo deja escribir con el teclado
static int gMapDragK = -1;
// arrastrando la barra de un mapa (rugosidad, metalico...): el cursor NO se envuelve en el borde del viewport. La barra
// sigue la X del mouse: pasado el borde queda en el tope (antes el cursor saltaba al otro lado y el 100% volvia a 0)
bool Properties::NoWrapCursor() const { return gMapDragK >= 0; }
static int gMapDragX0 = 0, gMapDragW = 1, gMapDragMx = 0;
static bool gMapDragMoved = false;
static Material* gMapDragMat = NULL;
static void MapNumEdit(int k);
static void MapDragMove(int mx) {
    if (gMapDragK < 0) return;
    Material* mat = gMapDragMat;
    float* v = MapValue(mat, gMapDragK);
    if (!v) { gMapDragK = -1; return; }
    if (!gMapDragMoved) {
        if (mx - gMapDragMx < 3 && gMapDragMx - mx < 3) return;   // (zona muerta: un click no lo mueve)
        gMapDragMoved = true;
        UndoMaterialModStart(mat);
    }
    float n = (float)(mx - gMapDragX0) / (float)(gMapDragW > 0 ? gMapDragW : 1);
    if (n < 0.0f) n = 0.0f; if (n > 1.0f) n = 1.0f;
    float lo, hi; MapRange(gMapDragK, lo, hi);   // (la barra entera es el rango: el IOR va de 1 a 3)
    n = lo + n * (hi - lo);
    n = (float)((int)(n * 100.0f + 0.5f)) / 100.0f;   // (de a centesimos)
    if (n != *v) {
        *v = n;
        if (gMapDragK == W3D_MAP_ALPHA) TransparentFromAlpha(mat);
        if (gMapDragK == W3D_MAP_TRANSMISSION) TransmissionGlass(mat);
        RTInvalidate(); RebindMaterialMeshPart(); g_redraw = true;
    }
}
static void MapDragRelease() {
    if (gMapDragK < 0) return;
    const int k = gMapDragK; const bool moved = gMapDragMoved;
    gMapDragK = -1; gMapDragMoved = false;
    if (moved) UndoMaterialModCommit();
    else MapNumEdit(k);   // un click: escribirlo
}
// el BOTON GRANDE de un mapa: la textura (su desplegable) o el numero (la emision: el color; el resto: tipearlo)
static void ActionMainMap(int k) {
    Material* mat = ActiveMaterialUI();
    PropButton* b = MapButton(PropsActive, k);
    if (!b || !MaterialEditableUI(mat)) return;
    if (mat->mapWithTexture[k]) { OpenMenuTextureMap(k); return; }
    if (k == W3D_MAP_EMISSION) {
        if (!colorPicker) colorPicker = new ColorPicker();
        colorPicker->Open(mat->emission, b->button->sx, b->button->sy + b->button->height);
        return;
    }
    MapNumEdit(k);
}
// NUMERO <-> TEXTURA (el primer boton chico)
static void ActionMapMode(int k) {
    Material* mat = ActiveMaterialUI();
    if (!MaterialEditableUI(mat) || k < W3D_MAP_EMISSION) return;
    UndoMaterialModStart(mat);
    mat->mapWithTexture[k] = !mat->mapWithTexture[k];
    if (k == W3D_MAP_ALPHA) TransparentFromAlpha(mat);
    if (k == W3D_MAP_TRANSMISSION) TransmissionGlass(mat);
    UndoMaterialModCommit();
    RTInvalidate();
    RebindMaterialMeshPart();
}
// EL UV PERSONALIZADO de un objeto (Mesh::uvPersonal), con undo: ida y vuelta entre el de antes y el de ahora
struct UndoUVPersonal { Mesh* m; std::string mat; int map; std::string other; };
static void UndoUVPersonalApply(void* d) {
    UndoUVPersonal* u = (UndoUVPersonal*)d;
    if (!u->m) return;
    Material* mt = FindMaterialByName(u->mat);
    Material tmp(u->mat, true);   // (por si el material ya no esta: la clave es su nombre)
    const Material* key = mt ? mt : &tmp;
    const std::string now = u->m->UVCustomized(key, u->map);
    u->m->SetUVCustomized(key, u->map, u->other);
    u->other = now;
    RebindMaterialMeshPart();
    g_redraw = true;
}
static void UndoUVPersonalUnlink(void* d, Object* deleted) { UndoUVPersonal* u = (UndoUVPersonal*)d; if ((Object*)u->m == deleted) u->m = NULL; }
static void UndoUVPersonalFree(void* d) { delete (UndoUVPersonal*)d; }
void SetUVPersonalWithUndo(Mesh* m, Material* mat, int k, const std::string& uvName) {
    if (!m || !mat) return;
    const std::string prev = m->UVCustomized(mat, k);
    if (prev == uvName) return;
    UndoUVPersonal* u = new UndoUVPersonal();
    u->m = m; u->mat = mat->name; u->map = k; u->other = prev;
    m->SetUVCustomized(mat, k, uvName);
    UndoExternal f; f.apply = UndoUVPersonalApply; f.unlink = UndoUVPersonalUnlink; f.free = UndoUVPersonalFree;
    UndoPushExternal(f, u);
    W3dTouchedChanges();
}
static std::string LayerNameUV(int k);
static Mesh* ActiveMeshUI();
// el boton de la malla de un mapa: el POPUP de la capa UV (el indice del material, y si ESTE objeto usa lo suyo: su
// indice o una capa UV por nombre). Puede haber cientos de capas: un menu no alcanza (PopUp/UVMapPopup)
static void ActionMapUV(int k) {
    Material* mat = ActiveMaterialUI();
    if (!MaterialEditableUI(mat) || k < 0 || k >= W3D_MAPS) return;
    static const char* const kName[W3D_MAPS] = { "Base Color", "Normal Map", "Emission Map", "Roughness Map", "Metallic Map", "Alpha",
                                                 "Transmission Map", "IOR Map" };
    OpenUVMapPopup(mat, ActiveMeshUI(), k, std::string(T("UV Map")) + ": " + T(kName[k]));
}
#define W3D_MAP_ACTIONS(k) \
    static void ActionMainMap##k() { ActionMainMap(k); } \
    static void ActionMapMode##k() { ActionMapMode(k); } \
    static void ActionMapUV##k() { ActionMapUV(k); }
W3D_MAP_ACTIONS(0) W3D_MAP_ACTIONS(1) W3D_MAP_ACTIONS(2) W3D_MAP_ACTIONS(3) W3D_MAP_ACTIONS(4) W3D_MAP_ACTIONS(5)
W3D_MAP_ACTIONS(6) W3D_MAP_ACTIONS(7)
#undef W3D_MAP_ACTIONS

// === TEXTURA B (mezcla de texturas en una pasada, Material::textureB): mirror del selector del normal map ===
static void ActionTexBPicked(int id){
    if (OpenIndexedTextureSource(id, ActionTexBPicked)) return;
    if (!PropsActive) return;
    Material* mat = ActiveMaterialUI();
    if (!mat) return;
    if (id == 0) { TextureSetIn(mat->textureB, NULL); }                   // sin textura B (la ranura suelta la suya)
    else if (id == 1) { if (DialogLoadTexture) { gLoadTextureAsB = true; DialogLoadTexture(mat); return; } } // cargar archivo (MISMO browser, flag -> textureB)
    else if (5 + id - 2 < (int)Textures.size()) { TextureSetIn(mat->textureB, Textures[5 + id - 2]); } // una ya cargada
    RebindMaterialMeshPart();
}

static void ActionMenuTexturesB(){
    if (!PropsActive) return;
    if (!ActiveMaterialUI()) return;
    if (!MenuTexturesB) {
        MenuTexturesB = new PopupMenu();
        MenuTexturesB->action = ActionTexBPicked;
    }
    MenuTexturesB->Clear();
    PickerGrid(MenuTexturesB);
    MenuTexturesB->Add(T("No Toon Ramp"), 0, IconType::notifError);
    AddTextureSources(MenuTexturesB, 1);
    for (size_t i = 5; i < Textures.size(); i++) {
        MenuTexturesB->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    }
    OpenMenuUnderButton(MenuTexturesB, PropsActive->propBtnTexB->button);
}

// ===========================================================================
//  CAPAS DE TEXTURA (TexLayer, objects/Materials.h): hasta 4, en una LISTA como la de las partes de malla (el tacho
//  de cada fila la borra, se arrastran para reordenar, click derecho = menu). Abajo, lo de la capa ELEGIDA: su
//  textura, la capa UV de la malla con la que se dibuja, la mezcla y si esta prendida. El + del costado abre el
//  selector que crea la capa. Los desplegables comparten menu; gLayerMenu dice sobre que capa se abrio.
// ===========================================================================
static const int kLayersUI = 4;
static PopupMenu* MenuLayerTex = NULL;
static PopupMenu* MenuLayerUV = NULL;
static PopupMenu* MenuLayerMix = NULL;
static int gLayerMenu = 0;
static int gLayerSel = 0;     // la capa elegida en la lista (la que muestran los campos de abajo)
int gLoadTextureLayer = -1;   // "Load Texture" de una capa: main.cpp deja la imagen en esa capa (-1 = base/normal)
// la malla del mesh part que edita la tarjeta (para nombrar sus capas UV); NULL con el material de un recurso
static Mesh* ActiveMeshUI() {
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return NULL;
    return (Mesh*)ActiveObj;
}
static std::string LayerNameUV(int k) {
    Mesh* m = ActiveMeshUI();
    if (m && k >= 0 && k < (int)m->uvMaps.size()) return m->uvMaps[(size_t)k]->name;
    char b[24]; snprintf(b, sizeof b, "UV %d", k + 1);
    return b;
}
static void ActionLayerPickedTex(int id) {
    if (OpenIndexedTextureSource(id, ActionLayerPickedTex)) return;
    Material* mat = ActiveMaterialUI();
    if (!PropsActive || !mat) return;
    const int n = gLayerMenu;
    if (id == 0) {                                     // "No Texture": la capa se va (y suelta su textura)
        if (n < (int)mat->layers.size()) {
            UndoMaterialModStart(mat);
            Texture* t = mat->layers[(size_t)n].tex;
            mat->layers.erase(mat->layers.begin() + n);
            TextureRelease(t);
            UndoMaterialModCommit();
        }
    } else if (id == 1) {                              // cargar archivo: el MISMO browser, con la capa como destino
        if (DialogLoadTexture) { gLoadTextureAsNormal = false; gLoadTextureLayer = n; DialogLoadTexture(mat); return; }
    } else if (5 + id - 2 < (int)Textures.size()) {    // una ya cargada (la ranura de la capa la retiene)
        UndoMaterialModStart(mat);
        if (n >= (int)mat->layers.size()) mat->layers.resize((size_t)n + 1);
        TextureSetIn(mat->layers[(size_t)n].tex, Textures[5 + id - 2]);
        UndoMaterialModCommit();
        gLayerSel = n;                                  // (la nueva queda elegida)
    }
    RebindMaterialMeshPart();
}
// la lista: cuantas hay, el nombre de cada una (su textura), elegir y cual esta elegida
static int LayerTexCount() { Material* mat = ActiveMaterialUI(); return (mat && mat != MaterialDefault) ? (int)mat->layers.size() : 0; }
static int LayerPickedTex() { const int n = LayerTexCount(); if (gLayerSel >= n) gLayerSel = n - 1; if (gLayerSel < 0) gLayerSel = 0; return n ? gLayerSel : -1; }
// EL FACTOR de la capa elegida, en % para la fila (la capa lo guarda de 0 a 1). El deshacer lo toma la edicion de la fila
// (como toda la tarjeta Material)
static float gLayerForcePct = 100.0f;
static void OnLayerForce() {
    Material* mat = ActiveMaterialUI(); const int n = LayerPickedTex();
    if (!mat || n < 0 || n >= (int)mat->layers.size()) return;
    float f = gLayerForcePct * 0.01f; if (f < 0.0f) f = 0.0f; if (f > 1.0f) f = 1.0f;
    mat->layers[(size_t)n].force = f;
    RTInvalidate();
    g_redraw = true;
}
static std::string LayerTexName(int i) {
    Material* mat = ActiveMaterialUI();
    if (!mat || i < 0 || i >= (int)mat->layers.size()) return std::string();
    return TextureName(mat->layers[(size_t)i].tex);
}
static void LayerTexPick(int i) { gLayerSel = i; RebindMaterialMeshPart(); }
static void ActionLayerDelete() {
    Material* mat = ActiveMaterialUI(); const int n = LayerPickedTex();
    if (!mat || n < 0) return;
    UndoMaterialModStart(mat);   // (Ctrl+Z la devuelve: el paso guarda la lista de capas)
    Texture* t = mat->layers[(size_t)n].tex;
    mat->layers.erase(mat->layers.begin() + n);
    TextureRelease(t);
    UndoMaterialModCommit();
    RebindMaterialMeshPart(); g_redraw = true;
}
static void LayerMove(int d) {
    Material* mat = ActiveMaterialUI(); const int n = LayerPickedTex();
    if (!mat || n < 0 || n + d < 0 || n + d >= (int)mat->layers.size()) return;
    UndoMaterialModStart(mat);
    std::swap(mat->layers[(size_t)n], mat->layers[(size_t)(n + d)]);   // (el orden es el de dibujado: la de abajo, encima)
    UndoMaterialModCommit();
    gLayerSel = n + d;
    RebindMaterialMeshPart(); g_redraw = true;
}
static void ActionLayerUpload() { LayerMove(-1); }
static void ActionLayerLower() { LayerMove(1); }
static struct LayerTexHooks { LayerTexHooks() { LayerTexRowsCount = LayerTexCount; LayerTexRowText = LayerTexName;
    LayerTexRowSelect = LayerTexPick; LayerTexActiveRow = LayerPickedTex; } } gLayerTexHooks;
static void ActionMenuLayerTex(int n) {
    if (!PropsActive || !ActiveMaterialUI()) return;
    // (los campos de abajo de la lista -la fila 0- son los de la capa ELEGIDA; n = -1: "Add Layer", una capa nueva)
    Button* button = PropsActive->propLayerTex[0]->button;
    if (n < 0) {
        if (!PropsActive->propListLayers || !PropsActive->propListLayers->SideEnabled(3)) return;
        n = LayerTexCount();
        button = PropsActive->propListLayers->sideBtn[3];
    }
    else n = LayerPickedTex();
    if (n < 0 || n >= kLayersUI) return;
    gLayerMenu = n;
    if (!MenuLayerTex) { MenuLayerTex = new PopupMenu(); MenuLayerTex->action = ActionLayerPickedTex; }
    MenuLayerTex->Clear();
    MenuLayerTex->Add(T("No Texture"), 0, IconType::notifError);
    AddTextureSources(MenuLayerTex, 1);
    for (size_t i = 5; i < Textures.size(); i++) MenuLayerTex->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    OpenMenuUnderButton(MenuLayerTex, button);
}
static void ActionLayerPickedUV(int id) {
    Material* mat = ActiveMaterialUI();
    if (!mat || gLayerMenu >= (int)mat->layers.size() || id < 0) return;
    UndoMaterialModStart(mat);
    mat->layers[(size_t)gLayerMenu].uvMap = id;
    UndoMaterialModCommit();
    RebindMaterialMeshPart();
}
static void ActionMenuLayerUV(int n) {
    if (!PropsActive || !ActiveMaterialUI()) return;
    n = LayerPickedTex(); if (n < 0) return;
    gLayerMenu = n;
    if (!MenuLayerUV) { MenuLayerUV = new PopupMenu(); MenuLayerUV->action = ActionLayerPickedUV; }
    MenuLayerUV->Clear();
    Mesh* m = ActiveMeshUI();
    int count = m ? (int)m->uvMaps.size() : 0;
    if (m && (int)m->uvExtra.size() > count) count = (int)m->uvExtra.size();   // importadas sin capa del editor
    if (count < 2) count = 2;
    for (int k = 0; k < count && k < 8; k++) MenuLayerUV->Add(LayerNameUV(k), k, IconType::material);
    OpenMenuUnderButton(MenuLayerUV, PropsActive->propLayerUV[0]->button);
}
static void ActionLayerPickedMix(int id) {
    Material* mat = ActiveMaterialUI();
    if (!mat || gLayerMenu >= (int)mat->layers.size() || id < 0 || id >= W3D_LAYER_MIXES) return;
    UndoMaterialModStart(mat);
    mat->layers[(size_t)gLayerMenu].blend = id;
    UndoMaterialModCommit();
    RebindMaterialMeshPart();
}
static void ActionMenuLayerMix(int n) {
    if (!PropsActive || !ActiveMaterialUI()) return;
    n = LayerPickedTex(); if (n < 0) return;
    gLayerMenu = n;
    if (!MenuLayerMix) { MenuLayerMix = new PopupMenu(); MenuLayerMix->action = ActionLayerPickedMix; }
    MenuLayerMix->Clear();
    for (int k = 0; k < W3D_LAYER_MIXES; k++) MenuLayerMix->Add(T(W3dLayerMixName(k)), k, IconType::material);
    OpenMenuUnderButton(MenuLayerMix, PropsActive->propLayerMix[0]->button);
}
// los botones no reciben argumentos: una accion por fila
static void ActionLayerTex0() { ActionMenuLayerTex(0); }  static void ActionLayerTex1() { ActionMenuLayerTex(1); }
static void ActionLayerTex2() { ActionMenuLayerTex(2); }  static void ActionLayerTex3() { ActionMenuLayerTex(3); }
static void ActionLayerUV0()  { ActionMenuLayerUV(0); }   static void ActionLayerUV1()  { ActionMenuLayerUV(1); }
static void ActionLayerUV2()  { ActionMenuLayerUV(2); }   static void ActionLayerUV3()  { ActionMenuLayerUV(3); }
static void ActionLayerMz0()  { ActionMenuLayerMix(0); } static void ActionLayerMz1() { ActionMenuLayerMix(1); }
static void ActionLayerMz2()  { ActionMenuLayerMix(2); } static void ActionLayerMz3() { ActionMenuLayerMix(3); }
static void ActionLayerAdd() { ActionMenuLayerTex(-1); }
static void (*const kActionLayerTex[4])() = { ActionLayerTex0, ActionLayerTex1, ActionLayerTex2, ActionLayerTex3 };
static void (*const kActionLayerUV[4])()  = { ActionLayerUV0,  ActionLayerUV1,  ActionLayerUV2,  ActionLayerUV3 };
static void (*const kActionLayerMz[4])()  = { ActionLayerMz0,  ActionLayerMz1,  ActionLayerMz2,  ActionLayerMz3 };

// === REFLECTION: el MODO del reflejo (Matcap HW / Sphere Map / Equirect) en un desplegable (reemplaza el viejo
// checkbox "Chrome 360"). Los tags (hardware)/(software) son para el N95 (donde importa el perf): el Matcap es por
// matriz de textura = HW en los 4 OS; el Sphere Map exacto es HW en PC (texgen) pero SW en el N95; el Equirect es SW.
static PopupMenu* MenuShading = NULL;
enum MaterialLightingMode { LightingOff, LightingVertex, LightingPixel };
static int ShadingMode(const Material& m) {
    if (m.shaderOn) return m.CustomLightingMode();
    return !m.lighting ? LightingOff : m.perPixel ? LightingPixel : LightingVertex;
}
static const char* ShadingName(int mode) {
    return T(mode == LightingOff ? "Unlit" : mode == LightingPixel ? "Per pixel" : "Per vertex");
}
static void ActionPickedShading(int id) {
    Material* mat = ActiveMaterialUI();
    if (!MaterialEditableUI(mat) || id < LightingOff || id > LightingPixel || id == ShadingMode(*mat)) return;
    UndoMaterialModStart(mat);
    if (mat->shaderOn) mat->shaderSceneLighting = id != LightingOff;
    mat->lighting = id != LightingOff;
    if (mat->lighting) mat->perPixel = id == LightingPixel;
    UndoMaterialModCommit();
    W3dTouchedChanges();
    RTInvalidate();
    RebindMaterialMeshPart();
    g_redraw = true;
}
static void ActionMenuShading() {
    Material* mat = ActiveMaterialUI();
    if (!PropsActive || !MaterialEditableUI(mat)) return;
    if (!MenuShading) { MenuShading = new PopupMenu(); MenuShading->action = ActionPickedShading; }
    MenuShading->Clear();
    MenuShading->title = T("Lighting");
    for (int id = LightingOff; id <= LightingPixel; ++id) {
        MenuItem* item = MenuShading->Add(ShadingName(id), id, IconType::material);
        if (item) item->green = id == ShadingMode(*mat);
    }
    OpenMenuUnderButton(MenuShading, PropsActive->propBtnShading->button);
}
// ===========================================================================
//  SHADER ESCRITO (objects/WrittenShader.h): el tilde "Custom shader", el archivo (los .glsl de shaders/ adentro del
//  proyecto, uno nuevo o uno del disco), "Compile" (con el lapiz que lo abre en el IDE) y el resultado de compilar
// ===========================================================================
static PopupMenu* MenuShader = NULL;
static PopupMenu* MenuShaderModel = NULL;
static PopupMenu* MenuShaderInputTexture = NULL;
static std::vector<std::string> gShaderPaths;   // las entradas del menu (por id)
static const int kNewShader = 100000, kShaderDisk = 100001;
enum ShaderModelItem { ShaderFast, ShaderQuality, ShaderPSX, ShaderCustom };
static const char* ShaderModelName(int model) {
    if (model == ShaderPSX) return "PSX";
    return T(model==ShaderFast ? "Fast" : model==ShaderQuality ? "Special (PBR)" : "Custom shader");
}
static int ShaderModelOf(const Material& mat) {
    return mat.shaderOn ? ShaderCustom : mat.UsesPSX() ? ShaderPSX : mat.fastShader ? ShaderFast : ShaderQuality;
}
extern void CaptureBakeSlot(Material*);
// A lightmap has its own blend and encoding in TexLayer, outside the ordinary map slots.
static const int kShadowMap = W3D_MAPS;
static TexLayer* BakedLightLayer(Material* shader) {
    for (size_t i=0; i<shader->layers.size(); ++i)
        if (shader->layers[i].baked) return &shader->layers[i];
    return NULL;
}
static Material* BakedForEdit() {
    Material* m = AssignedMaterialUI();
    return MaterialEditableUI(m) && m->bakedConfigured ? m->baked.data : NULL;
}
static void PickBakedColor() {
    Material* m = BakedForEdit();
    if (!m || !PropsActive) return;
    Button* button = PropsActive->propBakedMaps[0]->extras[0];
    if (!colorPicker) colorPicker = new ColorPicker();
    colorPicker->Open(m->diffuse, button->sx, button->sy + button->height);
}
static void PickBakedModel(int id) {
    Material* owner = AssignedMaterialUI();
    if (!MaterialEditableUI(owner)) return;
    if (id == (owner->bakedConfigured ? ShaderModelOf(*owner->baked.data) + 1 : 0)) return;
    CaptureBakeSlot(owner);
    if (!id) owner->bakedConfigured = false;
    else {
        Material* shader = owner->EnsureBaked();
        shader->fastShader = id == ShaderFast + 1;
        shader->psxShader = id == ShaderPSX + 1;
    }
    ToggleBakedMaterial();
}
static void MenuBakedModel() {
    if (!PropsActive || !MaterialEditableUI(AssignedMaterialUI())) return;
    static PopupMenu menu;
    menu.Clear(); menu.action=PickBakedModel;
    const int current = BakedForEdit() ? ShaderModelOf(*BakedForEdit()) + 1 : 0;
    for (int i=0; i<=ShaderPSX+1; ++i) {
        MenuItem* item=menu.Add(i ? ShaderModelName(i-1) : T("None"), i, IconType::material);
        if (item) item->green = current==i;
    }
    OpenMenuUnderButton(&menu,PropsActive->propBakedShader->button);
}
static unsigned bakedPickerOwner;
static int bakedPickerMap;
static void SetBakedMap(Texture* texture) {
    Material* owner = AssignedMaterialUI();
    Material* shader = BakedForEdit();
    if (!shader || owner->serial != bakedPickerOwner) return;
    const int k = bakedPickerMap;
    CaptureBakeSlot(owner);
    if (k == kShadowMap) {
        TexLayer* layer = BakedLightLayer(shader);
        if (!texture && layer) {
            TextureSetIn(layer->tex, NULL);
            shader->layers.erase(shader->layers.begin() + (layer - &shader->layers[0]));
        } else if (texture) {
            if (!layer) {
                shader->layers.push_back(TexLayer());
                layer = &shader->layers.back();
                layer->baked = true;
                layer->blend = W3D_LAYER_MULTIPLY2X;
            }
            TextureSetIn(layer->tex, texture);
        }
        ToggleBakedMaterial();
        return;
    }
    TextureSetIn(*shader->MapSlot(k), texture);
    if (k == W3D_MAP_BASE) shader->textureOn = texture != NULL;
    else if (k == W3D_MAP_NORMAL) shader->normalMap = texture != NULL;
    else shader->mapWithTexture[k] = texture != NULL;
    ToggleBakedMaterial();
}
static void SetBakedMapPath(const std::string& path) { SetBakedMap(TextureFind(path)); }
static void LoadBakedMap(const std::string& path) {
    if (path.empty()) return;
    Texture* texture = TextureTake(W3dLoadExternal(path,"textures"));
    if (texture) { SetBakedMap(texture); TextureRelease(texture); }
}
static void PickBakedMap(int id) {
    if (OpenTextureSource(id,SetBakedMapPath)) return;
    if (id==1) { OpenFileBrowser(T("Load Texture"),T("Open"),".png .jpg .jpeg .bmp .tga .webp .w3dt",LoadBakedMap); return; }
    if (id==0 || (id>=2 && (size_t)(id+3)<Textures.size())) SetBakedMap(id ? Textures[id+3] : NULL);
}
extern void OpenColorLayerList(Mesh*,Button*,const std::string&,void (*)(int),bool);
extern void SelectObjectBakedColor(Mesh*,ColorLayer*);
static unsigned bakedColorMesh;
static void PickObjectBakedColor(int id) {
    Mesh* mesh=MaterialMesh();
    if (!mesh || mesh->serial!=bakedColorMesh || !BakedForEdit() || AssignedMaterialUI()->serial!=bakedPickerOwner) return;
    if (id<0 || (size_t)id>mesh->colorLayers.size()) return;
    SelectObjectBakedColor(mesh,id ? mesh->colorLayers[id-1] : NULL);
    ToggleBakedMaterial();
}
static void ToggleBakedColorSource() {
    Material* shader=BakedForEdit();
    if (!shader || !MaterialMesh()) return;
    CaptureBakeSlot(AssignedMaterialUI());
    shader->namedVertexColor=!shader->namedVertexColor;
    shader->vertexColor=shader->namedVertexColor;
    shader->textureOn=!shader->namedVertexColor && shader->texture;
    ToggleBakedMaterial();
}
static PopupMenu* bakeTexturePicker = NULL;
void OpenBakeTexturePicker(Button* button, void (*pick)(int), const char* emptyLabel) {
    if (!bakeTexturePicker) bakeTexturePicker = new PopupMenu();
    bakeTexturePicker->Clear();
    bakeTexturePicker->action = pick;
    PickerGrid(bakeTexturePicker);
    bakeTexturePicker->Add(emptyLabel, 0, IconType::close);
    AddTextureSources(bakeTexturePicker, 1);
    for (size_t i=5; i<Textures.size(); ++i) if (Textures[i])
        bakeTexturePicker->Add(TextureName(Textures[i]), (int)i-3, IconType::texture);
    OpenMenuUnderButton(bakeTexturePicker, button);
}
template<int I> static void MenuBakedMap() {
    if (!PropsActive || !BakedForEdit()) return;
    bakedPickerOwner=AssignedMaterialUI()->serial; bakedPickerMap=I;
    if (I==W3D_MAP_BASE && BakedForEdit()->namedVertexColor) {
        Mesh* mesh=MaterialMesh(); if (!mesh) return;
        bakedColorMesh=mesh->serial;
        OpenColorLayerList(mesh,PropsActive->propBakedMaps[I]->button,mesh->bakedColorLayer,PickObjectBakedColor,false);
        return;
    }
    OpenBakeTexturePicker(PropsActive->propBakedMaps[I]->button,PickBakedMap,T("None"));
}
static void PickBakedUV(int uv) {
    Material* shader = BakedForEdit();
    if (!shader || AssignedMaterialUI()->serial != bakedPickerOwner) return;
    UndoGroupStart();
    CaptureBakeSlot(AssignedMaterialUI());
    if (bakedPickerMap == kShadowMap) {
        TexLayer* layer = BakedLightLayer(shader);
        if (layer) layer->uvMap = uv;
    } else {
        Mesh* mesh = MaterialMesh();
        shader->uvMap[bakedPickerMap]=uv;
        if (mesh && uv>=0 && (size_t)uv<mesh->uvMaps.size() && mesh->uvMaps[uv])
            SetUVPersonalWithUndo(mesh,shader,bakedPickerMap, !uv && mesh->uvActiveMap>0 ? mesh->uvMaps[uv]->name : "");
    }
    UndoGroupSequentialEnd();
    ToggleBakedMaterial();
}
template<int I> static void MenuBakedUV() {
    Mesh* mesh=MaterialMesh();
    if (!PropsActive || !BakedForEdit() || !mesh) return;
    bakedPickerOwner=AssignedMaterialUI()->serial; bakedPickerMap=I;
    static PopupMenu menu;
    menu.Clear(); menu.action=PickBakedUV;
    Material* shader = BakedForEdit();
    TexLayer* layer = BakedLightLayer(shader);
    const int current = I==kShadowMap ? (layer ? layer->uvMap : -1) : shader->uvMap[I];
    mesh->PopulateLayers();
    for (size_t i=0;i<mesh->uvMaps.size();++i) if (mesh->uvMaps[i]) {
        MenuItem* item=menu.Add(mesh->uvMaps[i]->name,(int)i,IconType::mesh);
        if (item) item->green = current==(int)i;
    }
    OpenMenuUnderButton(&menu,PropsActive->propBakedMaps[I]->extras[I ? 0 : 2]);
}
static void ActionPickShaderModel(int id) {
    Material* mat=ActiveMaterialUI();
    if (!MaterialEditableUI(mat) || id==ShaderModelOf(*mat)) return;
    UndoMaterialModStart(mat);
    mat->shaderOn = id==ShaderCustom;
    if (id!=ShaderCustom) {
        mat->fastShader=id==ShaderFast;
        mat->psxShader=id==ShaderPSX;
    }
    UndoMaterialModCommit();
    W3dTouchedChanges(); RTInvalidate();
    RebindMaterialMeshPart();
    g_redraw=true;
}
static void ActionMenuShaderModel() {
    Material* mat=ActiveMaterialUI();
    if (!PropsActive || !MaterialEditableUI(mat)) return;
    if (!MenuShaderModel) { MenuShaderModel=new PopupMenu(); MenuShaderModel->action=ActionPickShaderModel; }
    MenuShaderModel->Clear();
    MenuShaderModel->title=T("Shader");
    for(int id=ShaderFast;id<=ShaderCustom;id++) {
        MenuItem* item=MenuShaderModel->Add(ShaderModelName(id),id,IconType::material);
        if(item) item->green=id==ShaderModelOf(*mat);
    }
    OpenMenuUnderButton(MenuShaderModel,PropsActive->propBtnShaderModel->button);
}
std::string W3dShaderName(const std::string& path) {   // "shaders/vidrio.glsl" -> "vidrio.glsl"
    const size_t b = path.find_last_of("/\\");
    return b == std::string::npos ? path : path.substr(b + 1);
}
// el material pasa a usar el archivo 'ruta' y se compila (el resultado lo muestra la tarjeta)
static void ShaderAssign(Material* mat, const std::string& path) {
    if (!MaterialEditableUI(mat) || path.empty()) return;
    UndoMaterialModStart(mat);
    mat->shaderFile = path;
    mat->shaderOn = true;
    W3dShaderMaterialCompile(mat);
    UndoMaterialModCommit();
    W3dTouchedChanges();
    RebindMaterialMeshPart();
    g_redraw = true;
}
static bool ShaderOpenIDE(const std::string& path) {
    extern bool IDEOpenScript(const std::string&);
    if(IDEOpenScript(path)) return true;
    if(!PropsActive) return false;
    ViewportTabs* tabs=LayoutTabsOf(PropsActive);
    if(!tabs){
        LayoutTabsToggle(PropsActive);
        tabs=LayoutTabsOf(PropsActive);
    }
    if(!tabs) return false;
    for(int i=0;i<tabs->Count();i++){
        ViewportBase* tab=tabs->Content(i);
        if(tab && tab->ViewportKind()==8){
            LayoutTabsActivate(tabs,i);
            return IDEOpenScript(path);
        }
    }
    extern bool LayoutTabsAddKind(ViewportTabs*,int);
    return LayoutTabsAddKind(tabs,7) && IDEOpenScript(path);
}
// Sin proyecto guardado (no hay .w3d montado) el shader se escribe en una carpeta de TRABAJO del editor y se usa en el
// acto; al guardar el proyecto entra adentro del .w3d (SaveW3D: Asset) y el material pasa a usar esa entrada.
static std::string FolderShadersJob() {
    std::string d = w3dFileSystem::GetUserDataDir();   // (la del usuario: config.start, atajos)
    if (d.empty()) d = w3dFileSystem::GetHomeDir();
    d = w3dFileSystem::JoinPath(d, "shaders_no_project");
#ifdef _WIN32
    _mkdir(d.c_str());
#else
    mkdir(d.c_str(), 0755);
#endif
    return d;
}
// un shader NUEVO (shader.glsl, shader1.glsl...) con la plantilla: adentro del proyecto o en la carpeta de trabajo; y al IDE
bool W3dNewShaderForMaterial(Material* mat) {
    if (!mat) return false;
    const bool inside = W3dContainerHasMounted();
    const std::string dir = inside ? std::string() : FolderShadersJob();
    std::string path;
    for (int i = 0; i < 1000; i++) {
        char n[64]; if (i == 0) snprintf(n, sizeof(n), "shader.glsl"); else snprintf(n, sizeof(n), "shader%d.glsl", i);
        const std::string r = inside ? std::string("shaders/") + n : w3dFileSystem::JoinPath(dir, n);
        if (inside ? !W3dContainerExists(r) : !w3dFileSystem::FileExists(r)) { path = r; break; }
    }
    const char* t = W3dShaderTemplate();
    bool ok = !path.empty();
    if (ok && inside) ok = W3dContainerWriteEntry(path, t, strlen(t));
    else if (ok) { FILE* f = fopen(path.c_str(), "wb"); ok = f && fwrite(t, 1, strlen(t), f) == strlen(t); if (f) fclose(f); }
    if (!ok) { Notify(T("Could not write the file"), true); return false; }
    ShaderAssign(mat, path);
    ShaderOpenIDE(path);
    return true;
}
static void ActionShaderPickedDisk(const std::string& path) {
    Material* mat = ActiveMaterialUI();
    if (!mat || path.empty()) return;
    // (como los scripts: lo elegido del disco se copia adentro del proyecto; sin proyecto queda la ruta del disco)
    ShaderAssign(mat, W3dLoadExternal(path, "shaders"));
}
static void ActionPickedShader(int id) {
    Material* mat = ActiveMaterialUI();
    if (!mat) return;
    if (id == kNewShader) { W3dNewShaderForMaterial(mat); return; }
    if (id == kShaderDisk) { OpenFileBrowser(T("Load shader"), T("Open"), ".glsl", ActionShaderPickedDisk); return; }
    if (id >= 0 && id < (int)gShaderPaths.size()) ShaderAssign(mat, gShaderPaths[(size_t)id]);
}
void PropsProjectShaderPaths(std::vector<std::string>& paths) {
    W3dContainerListFolder("shaders/", paths);
    for (size_t i = 0; i < Materials.size(); ++i) {
        Material* material = Materials[i];
        if (material && !material->shaderFile.empty() && !W3dIsEntryName(material->shaderFile) &&
            std::find(paths.begin(), paths.end(), material->shaderFile) == paths.end())
            paths.push_back(material->shaderFile);
    }
    for (size_t i = paths.size(); i > 0; --i) {
        const std::string& path = paths[i - 1];
        if (path.size() < 5 || path.compare(path.size() - 5, 5, ".glsl") != 0)
            paths.erase(paths.begin() + i - 1);
    }
}

static void ActionMenuShader() {
    if (!PropsActive) return;
    if (!MenuShader) { MenuShader = new PopupMenu(); MenuShader->action = ActionPickedShader; }
    Material* mat = ActiveMaterialUI();
    MenuShader->Clear();
    MenuShader->title = T("Shader");
    gShaderPaths.clear();
    PropsProjectShaderPaths(gShaderPaths);
    for (size_t i = 0; i < gShaderPaths.size(); ++i) {
        const std::string& path = gShaderPaths[i];
        MenuItem* item = MenuShader->Add(W3dShaderName(path), (int)i, IconType::script);
        if (item && mat) item->green = mat->shaderFile == path;
    }
    MenuShader->Add(T("New shader"), kNewShader, IconType::plus);
    MenuShader->Add(T("Load from disk..."), kShaderDisk, IconType::folder);
    OpenMenuUnderButton(MenuShader, PropsActive->propBtnShader->button);
}

static void ActionShaderCompile() {
    Material* mat = ActiveMaterialUI();
    if (!mat || mat->shaderFile.empty()) return;
    // (lo que tiene el IDE sin guardar no lo ve el compilador: el archivo es la verdad. Se avisa)
    if (W3dShaderMaterialCompile(mat)) Notify(W3dShaderName(mat->shaderFile) + " " + T("compiled"), false);
    else Notify(std::string(T("The shader does not compile")) + ": " + W3dShaderName(mat->shaderFile), true);
    RebindMaterialMeshPart();
    g_redraw = true;
}
static void ActionShaderEdit() {
    Material* mat = ActiveMaterialUI();
    if (!mat || mat->shaderFile.empty()) return;
    if (!ShaderOpenIDE(mat->shaderFile)) Notify(T("There is no script editor (IDE) in the layout"), true);
}
static const W3dShaderInput* ShaderInputAt(const Material* mat,int slot,bool texture) {
    if (!mat || !mat->shaderOn || mat->shaderState!=1) return NULL;
    for(size_t i=0;i<mat->shaderInputs.size();i++){
        const W3dShaderInput& in=mat->shaderInputs[i];
        if(in.slot==slot && (in.type==W3dShaderTexture)==texture) return &in;
    }
    return NULL;
}
static W3dShaderValue& ShaderInputValue(Material& mat,const W3dShaderInput& in) {
    W3dShaderValues::iterator it=mat.shaderValues.find(in.name);
    if(it!=mat.shaderValues.end() && it->second.type==in.type) return it->second;
    W3dShaderValue& v=mat.shaderValues[in.name];
    v=W3dShaderValue();
    v.type=in.type; v.explicitValue=false;
    memcpy(v.value,in.defaults,sizeof(v.value));
    return v;
}
template<int Slot> static void ShaderNumberChanged() {
    Material* mat=ActiveMaterialUI();
    const W3dShaderInput* in=ShaderInputAt(mat,Slot,false);
    if(!in || !MaterialEditableUI(mat)) return;
    ShaderInputValue(*mat,*in).explicitValue=true;
    W3dTouchedChanges(); RTInvalidate(); g_redraw=true;
}
static unsigned gShaderTextureMaterial=0;
static std::string gShaderTextureName;
static void AssignShaderTexture(Texture* tex) {
    Material* mat=ActiveMaterialUI();
    if(!MaterialEditableUI(mat) || mat->serial!=gShaderTextureMaterial || !mat->shaderOn) return;
    W3dShaderValues::iterator it=mat->shaderValues.find(gShaderTextureName);
    if(it==mat->shaderValues.end() || it->second.type!=W3dShaderTexture) return;
    UndoMaterialModStart(mat);
    TextureSetIn(it->second.texture,tex);
    it->second.path=tex ? tex->path : std::string();
    it->second.explicitValue=tex!=NULL;
    UndoMaterialModCommit();
    W3dTouchedChanges(); RTInvalidate(); RebindMaterialMeshPart(); g_redraw=true;
}
static void PickShaderTextureDisk(const std::string& path) {
    if(path.empty()) return;
    Texture* tex=TextureTake(W3dLoadExternal(path,"textures"));
    if(!tex) { Notify(T("Could not load texture"),true); return; }
    AssignShaderTexture(tex);
    TextureRelease(tex);
}
static void PickShaderTexture(int id) {
    if (OpenIndexedTextureSource(id, PickShaderTexture)) return;
    if(id==1){ OpenFileBrowser(T("Load Texture"),T("Open"),".png .jpg .jpeg .bmp .tga .webp",PickShaderTextureDisk); return; }
    if(id==0) AssignShaderTexture(NULL);
    else if((size_t)(id+3)<Textures.size()) AssignShaderTexture(Textures[(size_t)id+3]);
}
template<int Slot> static void OpenShaderTextureMenu() {
    Material* mat=ActiveMaterialUI();
    const W3dShaderInput* in=ShaderInputAt(mat,Slot,true);
    if(!PropsActive || !in || !MaterialEditableUI(mat)) return;
    gShaderTextureMaterial=mat->serial; gShaderTextureName=in->name;
    if(!MenuShaderInputTexture){ MenuShaderInputTexture=new PopupMenu(); MenuShaderInputTexture->action=PickShaderTexture; }
    MenuShaderInputTexture->Clear();
    MenuShaderInputTexture->title=in->name;
    PickerGrid(MenuShaderInputTexture);
    MenuShaderInputTexture->Add(T("None"),0,IconType::close);
    AddTextureSources(MenuShaderInputTexture, 1);
    const std::string current=ShaderInputValue(*mat,*in).TexturePath();
    for(size_t i=5;i<Textures.size();i++){
        if(ReflectionProbeIsOwn(Textures[i])) continue;
        MenuItem* item=MenuShaderInputTexture->Add(TextureName(Textures[i]),(int)i-3,IconType::texture);
        if(item) item->green=Textures[i]->path==current;
    }
    OpenMenuUnderButton(MenuShaderInputTexture,PropsActive->propShaderTexture[Slot]->button);
}

static PopupMenu* MenuReflectMode = NULL;
static const char* ReflectNameMode(int m){
    return (m == 1) ? T("Sphere Map (software)")
         : (m == 2) ? T("Equirectangular (software)")
         :            T("Matcap (hardware)");
}
static void ActionPickedReflectMode(int id){
    if (!PropsActive) return;
    Material* mat = ActiveMaterialUI();
    if (!MaterialEditableUI(mat) || id < 0 || id > 2) return;
    UndoMaterialModStart(mat);
    mat->reflectMode = id;
    UndoMaterialModCommit();
    W3dTouchedChanges();
    RTInvalidate();
    g_redraw = true;
    RebindMaterialMeshPart();
}
static void ActionMenuReflectMode(){
    if (!PropsActive) return;
    if (!MenuReflectMode) { MenuReflectMode = new PopupMenu(); MenuReflectMode->action = ActionPickedReflectMode; }
    MenuReflectMode->Clear();
    Material* mat = ActiveMaterialUI();
    if (!MaterialEditableUI(mat)) return;
    const bool projected = mat->UsesPSX();
    for (int id = projected ? 1 : 0; id <= 2; ++id) {
        const char* name = projected ? T(id == 2 ? "Equirectangular" : "Spherical") : ReflectNameMode(id);
        MenuItem* item = MenuReflectMode->Add(name, id, IconType::material);
        if (item) item->green = id == (projected && !mat->reflectMode ? 1 : mat->reflectMode);
    }
    OpenMenuUnderButton(MenuReflectMode, PropsActive->propBtnReflectMode->button);
}

// ===========================================================================
//  CALCOMANIAS, MEZCLA Y PROFUNDIDAD EN EL PANEL
//
//
//
//  Eran cuatro campos que solo existian en el .mtl / .w3d (`decal`, `ADITIVO`,
//  `sesgoProfundidad`, `ordenPasada`): para probar una sombra pegada al piso habia
//  que editar un archivo de texto y reabrir el proyecto.
//
//  (Habia un tilde "Decal" que aplicaba la receta entera -la de la palabra `decal` del .mtl:
//  transparente + NO escribe z + sesgo hacia el ojo + orden de pasada 1-. Se saco: era un atajo
//  a esos mismos campos, que estan abajo, y confundia. El .mtl la sigue entendiendo.)
// ===========================================================================
// espejos de UI (los Prop* editan un bool/float suelto y el onChange lo baja al material)
static float g_matBias = 0.0f;
static float g_matBiasM = 0.0f;

static void OnMatBiasChange() {
    Material* mat = ActiveMaterialUI();
    if (!mat || mat == MaterialDefault) return;
    mat->depth_bias = g_matBias;
    g_redraw = true;
}
static void OnMatBiasMChange() {
    Material* mat = ActiveMaterialUI();
    if (!mat || mat == MaterialDefault) return;
    mat->bias_meters = g_matBiasM;
    g_redraw = true;
}
// EL PASE del material (Material::order_pass): la escena se dibuja en tres pases, cada uno recorriendo el arbol en
// orden (el del outliner y el de las partes de malla): primero lo OPACO, despues las CALCOMANIAS y al final lo
// TRANSPARENTE (ver g_w3dPassDrawing en Mesh.cpp)
static const char* const kPassNames[3] = { "Opaque pass", "Decal pass", "Transparent pass" };
static PopupMenu* MenuPass = NULL;
static void ActionPickedPass(int id) {
    Mesh* me = MaterialMesh();
    Material* mat = ActiveMaterialUI();
    if (!mat || mat == MaterialDefault || id < 0 || id > 2) return;
    UndoCaptureMaterial(me, ActiveMeshPartIdx(me));
    mat->order_pass = id;
    RebindMaterialMeshPart();
}
static void ActionMenuPass() {
    if (!PropsActive || !PropsActive->propMatOrder) return;
    if (!MenuPass) { MenuPass = new PopupMenu(); MenuPass->action = ActionPickedPass; }
    MenuPass->Clear();
    Material* mat = ActiveMaterialUI();
    for (int i = 0; i < 3; i++) {
        MenuItem* it = MenuPass->Add(T(kPassNames[i]), i, IconType::material);
        if (it && mat && mat->order_pass == i) it->green = true;
    }
    OpenMenuUnderButton(MenuPass, PropsActive->propMatOrder->button);
}

// --- LINEAS: dibujar las aristas de la malla con el material (checkbox) + el grosor en px de glLineWidth (visible solo con
// el tilde puesto). Las dos filas apuntan DIRECTO al material (se animan: AnimMatFlag Lines y AnimMatLineWidth); el Ctrl+Z
// lo da MaterialModUndo (el click en la fila toma la foto, como cualquier tilde de la tarjeta)
static void OnMatLinesChange() {
    RebindMaterialMeshPart();   // aparece/desaparece el campo del grosor
}
static void OnMatThicknessLineChange() {
    Material* mat = ActiveMaterialUI();
    if (mat && mat->thicknessLine < 1.0f) mat->thicknessLine = 1.0f;
    g_redraw = true;
}

// --- ALPHA TEST (Material::alphaTest, la clave "alfaCorte" del .w3d): recorte por alfa, 0 = apagado; con > 0 se
// descartan los texels de alfa menor, sin blend y escribiendo z (rejas, hojas, pasto). La fila apunta DIRECTO al
// campo del material (como Shininess): tras un Ctrl+Z muestra el valor restaurado sin re-armar la tarjeta. El
// Ctrl+Z lo da MaterialModUndo: el click en la fila toma la foto y el panel la commitea al soltar (arrastre) o al
// terminar la edicion por texto (click sin arrastrar / OK del teclado + Enter). El rango lo clampea la fila.
static void OnMatAlphaChange() {
    g_redraw = true;
}

// --- MEZCLA: los modos de gfx::Mezcla, con el nombre del .mtl entre parentesis
static PopupMenu* MenuMix = NULL;
static const char* MixName(int m) {
    switch (m) {
        case w3dEngine::MixOff:      return T("Opaque (ONE, ZERO)");
        case w3dEngine::MixAdd:      return T("Additive (ADITIVO)");
        case w3dEngine::MixAddAlpha: return T("Additive by alpha");
        case w3dEngine::MixMultiply: return T("Multiply (darkens)");
        case w3dEngine::MixScreen:   return T("Screen (lightens)");
        case w3dEngine::MixPremult:  return T("Premultiplied alpha");
        case w3dEngine::MixSubtract: return T("Subtract (darkens)");
        default:                        return T("Alpha (normal)");
    }
}
static void ActionPickedMix(int id) {
    Mesh* me = MaterialMesh();
    Material* mat = ActiveMaterialUI();
    if (!mat || mat == MaterialDefault) return;
    if (id < 0 || id >= (int)w3dEngine::MixCount_) return;
    UndoCaptureMaterial(me, ActiveMeshPartIdx(me));
    mat->mix = id;
    RebindMaterialMeshPart();
}
static void ActionMenuMix() {
    if (!PropsActive || !PropsActive->propBtnMix) return;
    if (!MenuMix) { MenuMix = new PopupMenu(); MenuMix->action = ActionPickedMix; }
    MenuMix->Clear();
    for (int i = 0; i < (int)w3dEngine::MixCount_; i++)
        MenuMix->Add(MixName(i), i, IconType::material);
    OpenMenuUnderButton(MenuMix, PropsActive->propBtnMix->button);
}

// --- TEST DE PROFUNDIDAD: las 4 combinaciones de (test, escritura) en UN desplegable.
// Por separado son dos bools con nombres poco felices; juntos describen lo que se ve:
//   0 test+escribe = opaco normal | 1 test sin escribir = transparentes y calcomanias
//   2 sin test escribiendo = tapa lo de atras | 3 nada = HUD / overlays
static PopupMenu* MenuDepth = NULL;
static const char* DepthName(bool test, bool write) {
    if (test  &&  write) return T("Test + Write (opaque)");
    if (test  && !write) return T("Test, no Write (decal)");
    if (!test &&  write) return T("No Test, Write");
    return T("Off (no test, no write)");
}
static void ActionPickedDepth(int id) {
    Mesh* me = MaterialMesh();
    Material* mat = ActiveMaterialUI();
    if (!mat || mat == MaterialDefault) return;
    UndoCaptureMaterial(me, ActiveMeshPartIdx(me));
    mat->depth_test  = (id == 0 || id == 1);
    mat->depth_write = (id == 0 || id == 2);
    RebindMaterialMeshPart();
}
static void ActionMenuDepth() {
    if (!PropsActive || !PropsActive->propBtnDepth) return;
    if (!MenuDepth) { MenuDepth = new PopupMenu(); MenuDepth->action = ActionPickedDepth; }
    MenuDepth->Clear();
    MenuDepth->Add(DepthName(true,  true),  0, IconType::material);
    MenuDepth->Add(DepthName(true,  false), 1, IconType::material);
    MenuDepth->Add(DepthName(false, true),  2, IconType::material);
    MenuDepth->Add(DepthName(false, false), 3, IconType::material);
    OpenMenuUnderButton(MenuDepth, PropsActive->propBtnDepth->button);
}

// GL Light de la luz activa: el PropFloat edita un espejo float y al cambiar reasigna el LightID (0..7).
static float g_lightGLIdx = 0.0f;
static Light* ActiveLight() {
    return ActiveObj && ActiveObj->getType() == ObjectType::light ? static_cast<Light*>(ActiveObj) : NULL;
}

static void RefreshLightProperties(Light* light) {
    for (size_t i = 0; i < gMeshPartPanels.size(); ++i) {
        if (gMeshPartPanels[i]->target == light) gMeshPartPanels[i]->target = NULL;
    }
    PropsLayoutDirty();
    RTInvalidate();
    g_redraw = true;
}

// Only restore the edited field. Other lamp settings may be animated independently.
template<class T> struct LightFieldUndo {
    Light* light;
    unsigned serial;
    T* field;
    T previous;
    static void Apply(void* data) {
        LightFieldUndo* edit = static_cast<LightFieldUndo*>(data);
        if (!W3dLiveObjectSerial(edit->light, edit->serial)) return;
        std::swap(*edit->field, edit->previous);
        RefreshLightProperties(edit->light);
    }
    static void Free(void* data) { delete static_cast<LightFieldUndo*>(data); }
};
template<class T> static void PushLightField(Light* light, T& field, T previous) {
    LightFieldUndo<T>* edit = new LightFieldUndo<T>();
    edit->light = light;
    edit->serial = light->serial;
    edit->field = &field;
    edit->previous = previous;
    UndoExternal undo;
    undo.apply = LightFieldUndo<T>::Apply;
    undo.free = LightFieldUndo<T>::Free;
    UndoPushExternal(undo, edit);
}
template<class T> static void RecordLightField(Light* light, T& field, T previous) {
    if (field != previous) PushLightField(light, field, previous);
}

static struct LightNumberEdit {
    PropFloat* row;
    Light* light;
    unsigned serial;
    float* field;
    float previous;
    GLenum previousSlot;
} gLightNumber;

static void FinishLightNumber(const PropertieBase* row) {
    if (!row || gLightNumber.row != row) return;
    Light* light = gLightNumber.light;
    gLightNumber.row = NULL;
    if (!W3dLiveObjectSerial(light, gLightNumber.serial)) return;
    if (gLightNumber.field) RecordLightField(light, *gLightNumber.field, gLightNumber.previous);
    else RecordLightField(light, light->LightID, gLightNumber.previousSlot);
}

static void BeforeLightNumber(PropertieBase* row) {
    Light* light = ActiveLight();
    if (gLightNumber.row == row && gLightNumber.light == light) return;
    FinishLightNumber(gLightNumber.row);
    if (!light) return;
    PropFloat* number = static_cast<PropFloat*>(row);
    gLightNumber.row = number;
    gLightNumber.light = light;
    gLightNumber.serial = light->serial;
    gLightNumber.field = number->value == &g_sunAngleUI ? &light->rtRadius : number->value;
    if (number->value == &g_lightGLIdx) {
        gLightNumber.field = NULL;
        gLightNumber.previousSlot = light->LightID;
    } else gLightNumber.previous = *gLightNumber.field;
}

static void LightNumberChanged() {
    Light* light = ActiveLight();
    PropFloat* row = gLightNumber.row;
    if (!light || !row || light != gLightNumber.light) return;
    if (row->value == &g_lightGLIdx) light->SetLightID(GL_LIGHT0 + (GLenum)(g_lightGLIdx + 0.5f));
    if (row->value == &g_sunAngleUI) light->rtRadius = g_sunAngleUI * 0.5f;
    if (!PropsNumberGestureActive(row)) FinishLightNumber(row);
    RTInvalidate();
    g_redraw = true;
}

static void BeforeLightOrder(PropertieBase*) {
    Light* light = ActiveLight();
    if (light) PushLightField(light, light->ignoreOrder, light->ignoreOrder);
}

// click en el selector: abre el desplegable (new / default / existentes)
// ====================================================================
//  TARJETA "AJUSTES" (pestania Render, abajo de todo): lo que vive en el config.start, editable desde adentro.
//  Antes habia que salir del programa y abrir el .ini con un editor de texto.
//  El contexto GL y los recursos del skin se cargan al arrancar. La paleta se aplica en vivo.
// ====================================================================
extern bool W3dConfigSave();
#include "ViewPorts/PopUp/ShortcutsPopup.h"   // la ventana de atajos (tarjeta Ajustes)
static PopupMenu* MenuLanguage = NULL;

static void ActionPickedLanguage(int id){
    W3dLanguageSet((W3dLanguage)id);
    extern bool g_languageForced;
    g_languageForced = true;   // lo eligio el usuario: el idioma del SO ya no manda
    // SE GUARDA YA (como la escala y el backend): el aviso dice "reinicia" y antes, si no se apretaba "Guardar
    // cambios", al reiniciar volvia el del sistema (el config seguia en "auto")
    if (!W3dConfigSave()) { Notify(T("Could not write config.ini"), true); g_redraw = true; return; }
    Notify(T("Restart Whisk3D for this change to take effect"), false);
    g_redraw = true;
}
static void ActionMenuLanguage(){
    if (!PropsActive || !PropsActive->propSettingsLanguage) return;
    if (!MenuLanguage){ MenuLanguage = new PopupMenu(); MenuLanguage->action = ActionPickedLanguage; }
    MenuLanguage->Clear();
    // los idiomas se listan en SU PROPIO nombre y no traducidos: el que abre esto capaz no entiende el idioma actual
    // (las letras que font.png no tiene -la c cedilla, el cirilico- salen del atlas extendido de la fuente)
    for (int i = 0; i < (int)W3dLangCount; i++) MenuLanguage->Add(W3dLanguageName((W3dLanguage)i), i);
    OpenMenuUnderButton(MenuLanguage, PropsActive->propSettingsLanguage->button);
}

static PopupMenu* MenuBackend = NULL;
// EL BACKEND GRAFICO (Ajustes > Graphics): con varios en el ejecutable (la PC, graphics/w3dBackend.h) se elige al ARRANCAR;
// el boton dice el elegido y, si todavia corre otro (falta reiniciar, o el elegido no anda aca), cual esta corriendo
static std::string TextBackend(){
#if defined(__EMSCRIPTEN__)
    return "WebGL";   // en el navegador hay UNO solo (graphics/gles2 sobre WebGL): no hay nada que elegir
#elif defined(W3D_MULTIBACKEND)
    const int request = w3dEngine::BackendFromName(cfg.graphicsAPI.c_str());
    const int active  = w3dEngine::ActiveBackend();
    std::string t = w3dEngine::BackendName(request >= 0 ? request : active);
    if (request >= 0 && request != active) t += std::string(" (") + T("running") + ": " + w3dEngine::BackendName(active) + ")";
    return t;
#elif defined(__ANDROID__)
    return "OpenGL ES 2.0";   // el APK trae uno solo (graphics/gles2: Android.mk). Antes decia "opengl"/"opengles"
#else
    return cfg.graphicsAPI;
#endif
}
static void ActionPickedBackend(int id){
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    (void)id;   // WebGL / OpenGL ES 2.0 es el unico
#elif defined(W3D_MULTIBACKEND)
    if (!w3dEngine::BackendAvailable(id)) return;
    cfg.graphicsAPI = w3dEngine::BackendName(id);
    W3dConfigSave();
    if (id != w3dEngine::ActiveBackend()) Notify(T("Restart Whisk3D for this change to take effect"), false);
#else
    cfg.graphicsAPI = (id == 1) ? "opengles" : "opengl";
    Notify(T("Restart Whisk3D for this change to take effect"), false);
#endif
    if (PropsActive && PropsActive->propSettingsBackend) PropsActive->propSettingsBackend->button->text = TextBackend();
    g_redraw = true;
}
static void ActionMenuBackend(){
    if (!PropsActive || !PropsActive->propSettingsBackend) return;
    if (!MenuBackend){ MenuBackend = new PopupMenu(); MenuBackend->action = ActionPickedBackend; }
    MenuBackend->Clear();
#if defined(__EMSCRIPTEN__)
    { MenuItem* it = MenuBackend->Add("WebGL", 0); if (it) it->green = true; }
#elif defined(__ANDROID__)
    // (el APK trae uno solo: ES 2.0. Antes ofrecia "OpenGL" y "OpenGL ES", y elegir no cambiaba nada)
    { MenuItem* it = MenuBackend->Add("OpenGL ES 2.0", 0); if (it) it->green = true; }
#elif defined(W3D_MULTIBACKEND)
    const int request = w3dEngine::BackendFromName(cfg.graphicsAPI.c_str());
    for (int b = 0; b < w3dEngine::Backends_; b++) {
        if (!w3dEngine::BackendAvailable(b)) continue;
        MenuItem* it = MenuBackend->Add(w3dEngine::BackendName(b), b);
        if (it) it->green = (b == (request >= 0 ? request : w3dEngine::ActiveBackend()));
    }
#else
    MenuBackend->Add("OpenGL", 0);
    MenuBackend->Add("OpenGL ES", 1);
#endif
    OpenMenuUnderButton(MenuBackend, PropsActive->propSettingsBackend->button);
}

// Los skins que hay: carpetas dentro de res/Skins. Vive ACA y no en w3dFileSystem porque eso es del Core, y el
// Core no tiene por que saber que existe el concepto "skin del editor". Si no se puede listar (o no hay nada),
// queda al menos el que esta puesto: el dropdown nunca sale vacio.
static void W3dListSkins(std::vector<std::string>& out){
    out.clear();
    std::vector<w3dFileSystem::DirEntry> dir;
    if (w3dFileSystem::ListDir(w3dFileSystem::GetResDir() + "/Skins", dir))
        for (size_t i = 0; i < dir.size(); i++) if (dir[i].isDir) out.push_back(dir[i].name);
    if (out.empty()) out.push_back(cfg.SkinName);
}

// LOGS del editor: el nivel en vivo (w3dlog.h). Apagados no cuestan ni el formateo de la linea.
static const char* LogsLabel(int n) {
    switch (n) { case 0: return "Off"; case 1: return "Errors only"; case 2: return "Warnings and errors"; default: return T("All"); }
}
static PopupMenu* MenuLogs = NULL;
static void ActionPickedLogs(int id){
    if (id < 0 || id > 3) return;
    cfg.logs = id; g_w3dLogLevel = id;
    if (PropsActive && PropsActive->propSettingsLogs) PropsActive->propSettingsLogs->button->text = T(LogsLabel(id));
    g_redraw = true;
}
static void ActionMenuLogs(){
    if (!PropsActive || !PropsActive->propSettingsLogs) return;
    if (!MenuLogs){ MenuLogs = new PopupMenu(); MenuLogs->action = ActionPickedLogs; }
    MenuLogs->Clear();
    for (int n = 3; n >= 0; n--) MenuLogs->Add(T(LogsLabel(n)), n);
    OpenMenuUnderButton(MenuLogs, PropsActive->propSettingsLogs->button);
}
static PopupMenu* MenuSkin = NULL;
static void ActionPickedSkin(int id){
    std::vector<std::string> skins; W3dListSkins(skins);
    if (id >= 0 && id < (int)skins.size()) cfg.SkinName = skins[id];
    Notify(T("Restart Whisk3D for this change to take effect"), false);
    g_redraw = true;
}
static void ActionMenuSkin(){
    if (!PropsActive || !PropsActive->propSettingsSkin) return;
    if (!MenuSkin){ MenuSkin = new PopupMenu(); MenuSkin->action = ActionPickedSkin; }
    MenuSkin->Clear();
    std::vector<std::string> skins; W3dListSkins(skins);
    for (size_t i = 0; i < skins.size(); i++) MenuSkin->Add(skins[i], (int)i);
    if (skins.empty()) MenuSkin->Add(cfg.SkinName, 0);
    OpenMenuUnderButton(MenuSkin, PropsActive->propSettingsSkin->button);
}

static std::string SettingsThemeText() {
    const int theme = W3dThemeActive();
    std::string text = T(W3dThemeLabel(theme));
    if (cfg.themeKey != W3dThemeKey(theme)) text += " *";
    return text;
}

static void ActionPickedTheme(int id) {
    W3dThemeApply(id);
    PropsLayoutDirty();
    g_redraw = true;
}

static void ActionThemeVideoColor(int id) {
    if (id < 0 || id >= VideoColorCount) return;
    if (!colorPicker) colorPicker = new ColorPicker();
    colorPicker->Open(W3dThemeVideoColor(static_cast<W3dVideoColor>(id)), lastMouseX, lastMouseY);
}

static void ActionMenuTheme() {
    if (!PropsActive || !PropsActive->propSettingsTheme) return;
    static PopupMenu* menu = NULL;
    static PopupMenu* colors = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = ActionPickedTheme; }
    if (!colors) {
        colors = new PopupMenu();
        colors->action = ActionThemeVideoColor;
    }
    menu->Clear();
    colors->Clear();
    colors->title = T("Timeline colors");
    colors->Add(T("Video strip color"), VideoColorClip, IconType::camera);
    colors->Add(T("Image strip color"), VideoColorImage, IconType::texture);
    colors->Add(T("Audio strip color"), VideoColorAudio, IconType::sound);
    colors->Add(T("Object strip color"), VideoColorObject, IconType::object);
    colors->Add(T("Cached frames color"), VideoColorCache);
    for (int i = 0; i < W3dThemeCount(); i++) {
        MenuItem* item = menu->Add(T(W3dThemeLabel(i)), i);
        item->green = (i == W3dThemeActive());
    }
    menu->Add(colors->title, -1, -1, colors)->lineUp = true;
    OpenMenuUnderButton(menu, PropsActive->propSettingsTheme->button);
}

#ifdef _WIN32
static const char* TitleBarThemeLabel(W3dTitleBarTheme theme) {
    switch (theme) {
        case W3dTitleBarDark: return T("Dark title bar");
        case W3dTitleBarLight: return T("Light title bar");
        default: return T("Use system theme");
    }
}

static void ActionPickedTitleBar(int id) {
    if (id < 0 || id >= W3dTitleBarThemeCount) return;
    g_windowsTitleBarTheme = static_cast<W3dTitleBarTheme>(id);
    W3dWindowsTitleBarApply();
    g_redraw = true;
}

static void ActionMenuTitleBar() {
    if (!PropsActive || !PropsActive->propSettingsTitleBar) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = ActionPickedTitleBar; }
    menu->Clear();
    for (int i = 0; i < W3dTitleBarThemeCount; ++i) {
        const W3dTitleBarTheme theme = static_cast<W3dTitleBarTheme>(i);
        menu->Add(TitleBarThemeLabel(theme), i)->green = (theme == g_windowsTitleBarTheme);
    }
    OpenMenuUnderButton(menu, PropsActive->propSettingsTitleBar->button);
}
#endif

static const char* ViewportAALabel(int mode) {
    switch (mode) {
        case W3dViewportMSAA: return "MSAA";
        case W3dRenderOpt::FXAAFast: return T("FXAA Fast");
        case W3dRenderOpt::FXAAQuality: return T("FXAA Quality");
        case W3dRenderOpt::TemporalAA: return T("Temporal (TAA)");
        default: return T("Off");
    }
}

static void ActionPickedViewportAA(int mode) {
    const int backend = W3dViewportAABackend();
    const int previous = cfg.ViewportAA(backend);
    cfg.viewportAntialias[backend] = mode;
    if (!W3dConfigSave()) Notify(T("Could not write config.ini"), true);
    else if ((previous == W3dViewportMSAA) != (mode == W3dViewportMSAA))
        Notify(T("Restart Whisk3D for this change to take effect"), false);
    if (PropsActive && PropsActive->propSettingsAntialias)
        PropsActive->propSettingsAntialias->button->text = ViewportAALabel(mode);
    g_redraw = true;
}

static void ActionMenuViewportAA() {
    if (!PropsActive || !PropsActive->propSettingsAntialias) return;
    static PopupMenu* menu = NULL;
    if (!menu) { menu = new PopupMenu(); menu->action = ActionPickedViewportAA; }
    menu->Clear();
    const int backend = W3dViewportAABackend();
    const int current = cfg.ViewportAA(backend);
    menu->Add(ViewportAALabel(W3dViewportAAOff), W3dViewportAAOff)->green = current == W3dViewportAAOff;
    if (W3dViewportMSAAAvailable(backend))
        menu->Add(ViewportAALabel(W3dViewportMSAA), W3dViewportMSAA)->green = current == W3dViewportMSAA;
    if (w3dEngine::PassesWithShader()) {
        for (int mode = W3dRenderOpt::FXAAFast; mode <= W3dRenderOpt::TemporalAA; ++mode)
            menu->Add(ViewportAALabel(mode), mode)->green = mode == current;
    }
    OpenMenuUnderButton(menu, PropsActive->propSettingsAntialias->button);
}

// Ajustes > "Use system keyboard" (cfg.keyboardSystem): el teclado en pantalla de TODOS los campos (NumPad.h,
// KeyboardTextOpen). Se guarda al tocarlo (como el Auto Key): es una costumbre, no algo que se prueba y se descarta
static void ActionKeyboardSystem() {
    W3dConfigSave();
}

// MIPMAPPING global del editor (Ajustes; cfg.mipmaps ya lo escribio el PropBool). Se
// aplica a las CARGAS nuevas; las texturas ya subidas con piramide dejan de usarla al
// instante (TexFilter consulta MipmapsGlobal), pero prenderlo recien genera piramides
// al recargar el proyecto.
static void ActionMipmapsEditor(){
    w3dEngine::SetMipmapsGlobal(cfg.mipmaps);
    if (cfg.mipmaps)
        Notify(T("Reload the project to generate mipmaps"), false);
    g_redraw = true;
}
static void ActionLiveTextureModifiers() {
    if (!W3dConfigSave()) Notify(T("Could not write config.ini"), true);
    g_redraw = true;
}


// ESCALA GLOBAL del editor (cfg.scale), cambiada EN VIVO desde Ajustes: re-deriva todas
// las metricas *GS y re-lay-outea el arbol de viewports. x1 = como se ve en el N95.
static float g_settingsScale = 3.0f;
static void ActionScaleEditor(){
    int v = (int)(g_settingsScale + 0.5f);
    if (v < 1) v = 1;
    if (v > 6) v = 6;
    g_settingsScale = (float)v;
    cfg.scale = v;
    SetGlobalScale(v);
    if (rootViewport) rootViewport->Resize(winW, winH);
    g_redraw = true;
}

static void ActionSaveConfig(){
    const std::string previousTheme = cfg.themeKey;
    cfg.themeKey = W3dThemeKey(W3dThemeActive());
    if (W3dConfigSave()) {
        Notify(T("Settings saved"), false);
    } else {
        cfg.themeKey = previousTheme;
        Notify(T("Could not write config.ini"), true);
    }
}

// Campo "Repo" de Ajustes <-> cfg.repoPath. Commit EN VIVO mientras se tipea (para que "Save Changes"
// escriba lo que hay en el campo) y sync del display desde cfg cuando no tiene el foco. Mismo patron
// que el campo Name. La ruta se valida recien al Compilar (RepoRoot chequea que exista Objects.cpp).
static void SyncRepoField(PropText* pt){
    if (!pt) return;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc vuelve a la ruta de antes)
    if (focus){
        if (cfg.repoPath != pt->field.text){ cfg.repoPath = pt->field.text; g_redraw = true; }
    } else if (pt->field.text != cfg.repoPath){
        pt->field.SetText(cfg.repoPath); g_redraw = true;
    }
}

static void BuildMenuMaterials();
static void ActionChangeMaterialLayer(){
    if (!PropsActive || !PropsActive->propListLayersMat || !ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, true)) return;
    BuildMenuMaterials();
    OpenMenuUnderButton(MenuMaterials, PropsActive->propListLayersMat->sideBtn[3]);
}
static void ActionButtonChangeMaterial(){
    if (!PropsActive || !PropsActive->propLayerMatChange || !ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    if (W3dReadOnlyMeshNotice((Mesh*)ActiveObj, true)) return;
    BuildMenuMaterials();
    OpenMenuUnderButton(MenuMaterials, PropsActive->propLayerMatChange->button);
}
static void BuildMenuMaterials(){
    if (!MenuMaterials) {
        MenuMaterials = new PopupMenu();
        MenuMaterials->action = ActionPickedMaterial;
    }
    MenuMaterials->Clear(); // la lista de materiales va cambiando
    PickerGrid(MenuMaterials);
    MenuMaterials->gridCell = 64 * GlobalScale;
    Material* current = ActiveMaterialUI();
    MenuMaterials->Add(T("New Material"), MatMenuNew, IconType::plus);
    MenuMaterials->Add(T("Add Layer"), MatMenuAddLayer, IconType::plus);
    MenuMaterials->Add(T("Duplicate Material"), MatMenuDuplicate, IconType::copy);
    MenuMaterials->Add(T("Default Material"), MatMenuDefault, IconType::material)->green = current && current == MaterialDefault;
    for (size_t i = 0; i < Materials.size(); i++) {
        MenuMaterials->Add(Materials[i]->name, MatMenuExisting + (int)i, IconType::material)->green = Materials[i] == current;
    }
}
// ---- LAS CAPAS DE MATERIAL (la lista de arriba de la tarjeta Material) ----
static int LayerMatRows() { Mesh* m = MaterialMesh(); return LayerMatCount(m, ActiveMeshPartIdx(m)); }
static std::string LayerMatText(int k) {
    Mesh* m = MaterialMesh(); const int part = ActiveMeshPartIdx(m);
    Material** l = LayerMatPlace(m, part, LayerMatCount(m, part) - 1 - k);
    if (!l) return std::string();
    return (*l && *l != MaterialDefault) ? (*l)->name : std::string(T("Default Material"));
}
static void LayerMatPick(int row) {
    Mesh* m = MaterialMesh(); const int part = ActiveMeshPartIdx(m);
    const int count = LayerMatCount(m, part);
    if (row < 0 || row >= count) return;
    LayerPickedMat(m, part); // sincroniza la parte antes de cambiar la capa activa
    gLayerMatSel = count - 1 - row;
    RebindMaterialMeshPart();
}
static int LayerActiveMat() {
    Mesh* m = MaterialMesh(); const int part = ActiveMeshPartIdx(m);
    const int layer = LayerPickedMat(m, part);
    return layer >= 0 ? LayerMatCount(m, part) - 1 - layer : -1;
}
static struct LayerMatHooks { LayerMatHooks() { LayerMatRowsCount = LayerMatRows; LayerMatRowText = LayerMatText;
    LayerMatRowSelect = LayerMatPick; LayerMatActiveRow = LayerActiveMat; } } gLayerMatHooks;
static void RefreshMaterialLayers() {
    RebindMaterialMeshPart();
    if (PropsActive && PropsActive->propListLayersMat) {
        PropListMeshParts* list = PropsActive->propListLayersMat;
        list->selectIndex = LayerActiveMat();
        list->FitWindow();
    }
    PropertiesLayoutDirty = true; g_redraw = true;
}
// Add Layer: agrega un material encima de todas las capas y lo selecciona.
static void ActionLayerNewMat() {
    Mesh* m = MaterialMesh(); const int idx = ActiveMeshPartIdx(m);
    if (!m || idx < 0 || W3dReadOnlyMeshNotice(m, true)) return;
    UndoGroupStart();
    Material* material = W3dMaterialCopyWithUndo(NULL, "Material");
    UndoCaptureMaterial(m, idx);
    m->materialsGroup[(size_t)idx].layersMat.push_back(material);
    gLayerMatSel = (int)m->materialsGroup[(size_t)idx].layersMat.size();
    UndoGroupSequentialEnd();
    W3dResourcesViewInvalidate();
    RefreshMaterialLayers();
}
// Duplicar la capa elegida como un material nuevo encima de las demas.
static void ActionLayerMatDuplicate() {
    Mesh* m = MaterialMesh(); const int idx = ActiveMeshPartIdx(m);
    Material** source = LayerMatPlace(m, idx, LayerPickedMat(m, idx));
    if (!source || W3dReadOnlyMeshNotice(m, true)) return;
    Material* original = *source ? *source : MaterialDefault;
    UndoGroupStart();
    Material* copy = W3dMaterialCopyWithUndo(original, original ? original->name : "Material");
    copy->lib.clear();
    UndoCaptureMaterial(m, idx);
    m->materialsGroup[(size_t)idx].layersMat.push_back(copy);
    gLayerMatSel = (int)m->materialsGroup[(size_t)idx].layersMat.size();
    UndoGroupSequentialEnd();
    W3dResourcesViewInvalidate();
    RefreshMaterialLayers();
}
static void ActionLayerMatDelete() {
    Mesh* m = MaterialMesh(); const int idx = ActiveMeshPartIdx(m);
    const int k = LayerPickedMat(m, idx);
    if (!m || k < 0 || LayerMatCount(m, idx) <= 1 || W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMaterial(m, idx);
    MaterialGroup& g = m->materialsGroup[(size_t)idx];
    if (k == 0) { g.material = g.layersMat[0]; g.layersMat.erase(g.layersMat.begin()); }
    else g.layersMat.erase(g.layersMat.begin() + (k - 1));
    if (gLayerMatSel > 0 && gLayerMatSel >= LayerMatCount(m, idx)) gLayerMatSel = LayerMatCount(m, idx) - 1;
    RefreshMaterialLayers();
}
static void LayerMatMove(int d) {
    Mesh* m = MaterialMesh(); const int idx = ActiveMeshPartIdx(m);
    const int k = LayerPickedMat(m, idx);
    Material** a = LayerMatPlace(m, idx, k); Material** b = LayerMatPlace(m, idx, k + d);
    if (!a || !b || W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMaterial(m, idx);
    Material* t  = *a; *a = *b; *b = t;
    gLayerMatSel = k + d;
    RefreshMaterialLayers();
}
static void ActionLayerMatUpload() { LayerMatMove(1); }
static void ActionLayerMatLower() { LayerMatMove(-1); }


// ====================================================================
// STACK de CONSTRAINTS (pestania 7): menu "Add" (los 3 tipos) + Add/Remove/Move. Calcado del de
// modificadores de arriba, con UNA diferencia de fondo: el stack NO es de la malla. Lo tiene
// CUALQUIER objeto (Objects.h), asi que en vez de castear ActiveObj a Mesh* se trabaja con el
// Object* pelado -- castear una luz o una camara a Mesh* seria leer basura.
// ====================================================================
// los tipos que NO viven en el espacio 3D: los elementos 2D (los acomoda el layout de la interfaz)
// y el objeto Script. Es la MISMA lista con la que UpdateTabs arma 'es2D || isScript', y
// esta aparte para que la pestania y sus acciones no puedan discrepar: si discreparan, el boton
// seguiria funcionando sobre un objeto cuya tarjeta ya no se ve.
static bool TypeNoTransform3D(int type){
    return type == (int)ObjectType::text2d || type == (int)ObjectType::image2d ||
           type == (int)ObjectType::rect2d  || type == (int)ObjectType::cont2d   ||
           type == (int)ObjectType::slice9  || type == (int)ObjectType::button2d  ||
           type == (int)ObjectType::expand2d || type == (int)ObjectType::video2d ||
           type == (int)ObjectType::ui      || type == (int)ObjectType::script ||
           type == (int)ObjectType::routine;   // la Rutina: una lista de pasos, sin posicion/rotacion/escala
}
// el objeto cuyo stack muestra la pestania, o NULL. El 'ActiveObj != NULL' NO es opcional: sin
// seleccion no hay ninguna pestania de objeto (ver el fallback a la 0 en UpdateTabs).
static Object* ObjConstraintsUI(){
    if (!ActiveObj) return NULL;
    return TypeNoTransform3D((int)ActiveObj->getType()) ? NULL : ActiveObj;
}
// MODO HUESO: con un armature en POSE MODE y un hueso activo, la pestania muestra el stack de ESE hueso
// con las MISMAS dos tarjetas. NULL = el stack del objeto, como siempre.
static std::vector<int> PropertyBones(Armature* a) {
    std::vector<int> ids;
    if (a && a->activeBone >= 0 && a->activeBone < (int)a->bones.size())
        for (size_t i=0; i<a->bones.size(); ++i)
            if (a->bones[i].select || (int)i == a->activeBone) ids.push_back((int)i);
    return ids;
}

static Armature* BoneConsArmUI(){
    Object* o = ObjConstraintsUI();
    if (!o || o->getType() != ObjectType::armature || InteractionMode != PoseMode) return NULL;
    Armature* a = (Armature*)o;
    return (a->activeBone >= 0 && a->activeBone < (int)a->bones.size()) ? a : NULL;
}
static W3dConstraint* batchConstraint=NULL;
static W3dConstraint* ConstraintActiveUI(){
    if (batchConstraint) return batchConstraint;
    if (Armature* a = BoneConsArmUI()) {
        W3dBoneConstraints& bc = a->bones[a->activeBone].constraints;
        return (bc.active >= 0 && bc.active < (int)bc.list.size()) ? bc.list[bc.active] : NULL;
    }
    Object* o = ObjConstraintsUI(); if (!o) return NULL;
    if (o->activeConstraint < 0 || o->activeConstraint >= (int)o->constraints.size()) return NULL;
    return o->constraints[o->activeConstraint];
}
// Match the same occurrence of a constraint type even when the bones order their stacks differently.
static int ConstraintOccurrence(Armature* a,W3dConstraint* src) {
    int occurrence=0;
    const W3dBoneConstraints& stack=a->bones[a->activeBone].constraints;
    for (size_t k=0;k<stack.list.size() && stack.list[k]!=src;++k)
        if (stack.list[k]->type==src->type) ++occurrence;
    return occurrence;
}
static W3dConstraint* MatchingConstraint(Armature* a,int bone,int type,int occurrence,bool create) {
    W3dBoneConstraints& stack=a->bones[bone].constraints;
    for (size_t k=0;k<stack.list.size();++k)
        if (stack.list[k]->type==type && occurrence--==0) return stack.list[k];
    if (!create) return NULL;
    while (occurrence-->=0) UndoBoneConstraintAdd(a,bone,type);
    return stack.list[stack.active];
}

static bool ForSelectedConstraints(void (*apply)(int),int value) {
    Armature* a=BoneConsArmUI(); W3dConstraint* src=ConstraintActiveUI();
    if (batchConstraint || !a || !src) return false;
    const std::vector<int> ids=PropertyBones(a);
    if (ids.size()<2) return false;
    const int occurrence=ConstraintOccurrence(a,src);
    UndoGroupStart(); UndoBoneConstraintsCapture(a);
    for (size_t k=0;k<ids.size();++k) {
        batchConstraint=MatchingConstraint(a,ids[k],src->type,occurrence,true);
        apply(value);
    }
    batchConstraint=NULL; UndoGroupSequentialEnd();
    return true;
}
// el selector del stack SIGUE al constraint activo tras add/remove/move (el movido queda
// resaltado, igual que en modificadores). No regenera nada: el stack se evalua al dibujar.
static void SelInListConstraint(){
    if (!PropsActive || !PropsActive->propListConstraints) return;
    Object* o = ObjConstraintsUI(); if (!o) return;
    Armature* ba = BoneConsArmUI();
    PropsActive->propListConstraints->selectIndex = ba ? ba->ActiveBoneConstraint() : o->activeConstraint;
    PropsActive->propListConstraints->FitWindow();
    g_redraw = true;
}
static PopupMenu* MenuAddConstraint = NULL;
static void ActionAddPickedConstraint(int id){
    Object* o = ObjConstraintsUI(); if (!o) return;
    if (Armature* ba = BoneConsArmUI()) {
        const std::vector<int> ids=PropertyBones(ba); UndoGroupStart();
        for (size_t k=0;k<ids.size();++k) UndoBoneConstraintAdd(ba,ids[k],id);
        UndoGroupSequentialEnd();
    }   // el stack del HUESO
    else UndoConstraintAdd(o, id); // id = W3dConstraintType. Ctrl+Z: puerta unica (Undo.h)
    SelInListConstraint();
    PropertiesLayoutDirty = true;
}
static void ActionMenuAddConstraint(){
    if (!PropsActive || !ObjConstraintsUI()) return;
    if (!MenuAddConstraint){
        MenuAddConstraint = new PopupMenu();
        MenuAddConstraint->action = ActionAddPickedConstraint;
    }
    // se rearma CADA vez: lo que se puede agregar depende del DUENO (un hueso no tiene Billboard -su pose
    // no depende de la vista- y el IK es solo de huesos). Los nombres de los tipos NO se traducen: son los
    // MISMOS que van al .w3d y a la lista (W3dConstraintTypeName, Core).
    MenuAddConstraint->Clear();
    {
        const bool bone = (BoneConsArmUI() != NULL);
        // el menu agrupa Motion Tracking, Transform, Tracking y Relationship, con los
        // tipos de la fase 1 primero para mantener el orden de las operaciones mas comunes
        static const int order[] = {
            W3dConstraintType::IK, W3dConstraintType::CopyLocation, W3dConstraintType::CopyRotation,
            W3dConstraintType::CopyScale, W3dConstraintType::CopyTransforms, W3dConstraintType::Billboard,
            W3dConstraintType::ChildOf, W3dConstraintType::TrackTo, W3dConstraintType::DampedTrack,
            W3dConstraintType::LockedTrack, W3dConstraintType::StretchTo, W3dConstraintType::LimitLocation,
            W3dConstraintType::LimitRotation, W3dConstraintType::LimitScale, W3dConstraintType::LimitDistance,
            W3dConstraintType::MaintainVolume, W3dConstraintType::Transformation, W3dConstraintType::Floor,
            W3dConstraintType::Pivot, W3dConstraintType::FollowPath, W3dConstraintType::ClampTo };
        for (size_t k = 0; k < sizeof(order) / sizeof(order[0]); k++) {
            const int t = order[k];
            if (bone ? !W3dConstraintTypeForBone(t) : !W3dConstraintTypeForObject(t)) continue;
            MenuAddConstraint->Add(W3dConstraintTypeName(t), t, (int)IconType::constraint);
        }
    }
    if (PropsActive->propRowConstraint && !PropsActive->propRowConstraint->buttons.empty())
        OpenMenuUnderButton(MenuAddConstraint, PropsActive->propRowConstraint->buttons[0]); // el boton "Add"
}
static void EditSelectedConstraintStacks(Armature* a,int direction) {
    W3dConstraint* src=ConstraintActiveUI(); if (!src) return;
    const int type=src->type, occurrence=ConstraintOccurrence(a,src);
    const std::vector<int> ids=PropertyBones(a);
    UndoGroupStart();
    for (size_t k=0;k<ids.size();++k) {
        W3dConstraint* match=MatchingConstraint(a,ids[k],type,occurrence,false);
        if (!match) continue;
        W3dBoneConstraints& stack=a->bones[ids[k]].constraints;
        stack.active=(int)(std::find(stack.list.begin(),stack.list.end(),match)-stack.list.begin());
        if (direction) UndoBoneConstraintMove(a,ids[k],direction);
        else UndoBoneConstraintRemove(a,ids[k]);
    }
    UndoGroupSequentialEnd();
}
static void ActionRemoveConstraint(){
    Object* o = ObjConstraintsUI(); if (!o) return;
    if (Armature* ba = BoneConsArmUI()) EditSelectedConstraintStacks(ba,0);
    else UndoConstraintRemove(o); // Ctrl+Z: el constraint NO se libera, lo adopta el paso de undo (Undo.h)
    SelInListConstraint();
    PropertiesLayoutDirty = true;
}
static void ActionConstraintUp(){
    Object* o = ObjConstraintsUI(); if (!o) return;
    if (Armature* ba = BoneConsArmUI()) EditSelectedConstraintStacks(ba,-1);
    else UndoConstraintMove(o, -1); // sube en el stack (el orden importa: el de abajo pisa al de arriba)
    SelInListConstraint();
    PropertiesLayoutDirty = true;
}
static void ActionConstraintDown(){
    Object* o = ObjConstraintsUI(); if (!o) return;
    if (Armature* ba = BoneConsArmUI()) EditSelectedConstraintStacks(ba,1);
    else UndoConstraintMove(o, +1);
    SelInListConstraint();
    PropertiesLayoutDirty = true;
}
template<class T> static T* ConstraintField(W3dConstraint* src,T* field,W3dConstraint* dest);
template<> float* ConstraintField(W3dConstraint* src,float* field,W3dConstraint* dest) {
    float W3dConstraint::*const fields[]={&W3dConstraint::influence,&W3dConstraint::headTail,&W3dConstraint::power,&W3dConstraint::restLength,&W3dConstraint::bulge,&W3dConstraint::distance,&W3dConstraint::volume,&W3dConstraint::floorOffset,&W3dConstraint::offsetFactor,&W3dConstraint::pathOffset,&W3dConstraint::pathDuration,&W3dConstraint::poleAngle};
    for (size_t k=0;k<sizeof(fields)/sizeof(*fields);++k) if (&(src->*fields[k])==field) return &(dest->*fields[k]);
    for (int k=0;k<3;++k) {
        if (&src->vmin[k]==field) return &dest->vmin[k];
        if (&src->vmax[k]==field) return &dest->vmax[k];
        if (&src->fromMin[k]==field) return &dest->fromMin[k];
        if (&src->fromMax[k]==field) return &dest->fromMax[k];
        if (&src->toMin[k]==field) return &dest->toMin[k];
        if (&src->toMax[k]==field) return &dest->toMax[k];
        if (&src->pivotOffset[k]==field) return &dest->pivotOffset[k];
    }
    return NULL;
}
template<> bool* ConstraintField(W3dConstraint* src,bool* field,W3dConstraint* dest) {
    bool W3dConstraint::*const fields[]={&W3dConstraint::active,&W3dConstraint::showEdit,&W3dConstraint::axisX,&W3dConstraint::axisY,&W3dConstraint::axisZ,&W3dConstraint::coLoc,&W3dConstraint::coRot,&W3dConstraint::coEsc,&W3dConstraint::invX,&W3dConstraint::invY,&W3dConstraint::invZ,&W3dConstraint::useOffset,&W3dConstraint::scaleAdd,&W3dConstraint::targetUp,&W3dConstraint::useRotation,&W3dConstraint::extrapolate,&W3dConstraint::pivotAbs,&W3dConstraint::fixedPosition,&W3dConstraint::followCurve,&W3dConstraint::cyclic,&W3dConstraint::useTail,&W3dConstraint::useStretch};
    for (size_t k=0;k<sizeof(fields)/sizeof(*fields);++k) if (&(src->*fields[k])==field) return &(dest->*fields[k]);
    for (int k=0;k<3;++k) {
        if (&src->useMin[k]==field) return &dest->useMin[k];
        if (&src->useMax[k]==field) return &dest->useMax[k];
    }
    return NULL;
}
static PropertieBase* editedConstraintField=NULL;
static void BeforeConstraintField(PropertieBase* row) {
    if (Armature* a=BoneConsArmUI()) {
        UndoGroupStart(); UndoBoneConstraintsCapture(a);
        editedConstraintField=row;
    }
}
template<class T> static void CopyConstraintScalar(W3dConstraint* src,T* field,W3dConstraint* dest) {
    T* other=ConstraintField(src,field,dest);
    if (other) *other=*field;
}
static void PropagateConstraintField();
// un parametro del constraint cambio (checkbox / influencia): NO hay nada que regenerar -- se
// evalua al dibujar, POR VISTA. Solo hay que redibujar.
// Los de HUESO si cachean: la pose se recalcula por frame, asi que hay que avisarle al armature.
static void ActionConstraintParamChanged(){
    if (editedConstraintField) { PropagateConstraintField(); UndoGroupSequentialEnd(); }
    if (Armature* ba = BoneConsArmUI()) ba->poseDirty = true;
    g_redraw = true;
}

// ---- "Source": los objetos de la escena + la opcion "la vista" (la camara que esta dibujando).
// EXCLUYE al propio objeto y a TODOS sus descendientes: es la 1ra barrera contra ciclos (la
// segunda, la de verdad, es la guardia de reentrada del evaluador). Saltear el subarbol entero
// es lo que saca a los descendientes: al no bajar por el objeto excluido, sus hijos no entran. ----
static std::vector<Object*> gConstraintSourceCand;   // id - 2 -> objeto (0 = None, 1 = la vista)
// 'onlyCurves': Follow Path / Clamp To solo tienen sentido con una Curve de fuente.
// Un constraint de HUESO no excluye a nadie (exclude = NULL): su fuente MAS comun es el propio armature
// (un hueso controlador), y los ciclos los corta la guardia de reentrada de EvaluatePoseSkeleton.
static void CollectSourcesWith(Object* node, Object* exclude, bool onlyCurves = false){
    if (!node) return;
    for (size_t i = 0; i < node->Childrens.size(); i++){
        Object* c = node->Childrens[i];
        if (c == exclude) continue;   // el propio objeto Y su subarbol (no se recursa adentro)
        if (c->getType() != ObjectType::collection && (!onlyCurves || c->getType() == ObjectType::curve))
            gConstraintSourceCand.push_back(c);
        CollectSourcesWith(c, exclude, onlyCurves);
    }
}
// gConstraintSourceCand sobrevive ENTRE FRAMES (se llena al abrir el menu y se lee al elegir una
// fila), asi que sus punteros son la unica cosa de la feature que no pasa por la puerta de
// refs de Object: si entre las dos cosas alguien borrara un objeto, elegirlo leeria memoria
// liberada. No hay camino conocido para llegar ahi (el menu es modal), pero el candidato se
// VALIDA igual contra la escena antes de tocarlo -- mismo criterio que ObjectInScene en
// Undo.cpp: un objeto borrado esta DETACHADO del arbol, o sea que no aparece en este barrido.
// Se compara por PUNTERO y no por nombre a proposito: dos escenas pueden tener un objeto con
// el mismo nombre (el scope de nombres unicos es POR ESCENA) y el menu lista las dos.
static bool ConstraintLiveCandidate(const Object* o){
    if (!o) return false;
    std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
    while (!stack.empty()){
        Object* n = stack.back(); stack.pop_back();
        if (n == o) return true;
        for (size_t i = 0; i < n->Childrens.size(); i++) stack.push_back(n->Childrens[i]);
    }
    return false;
}
static PopupMenu* MenuConstraintSource = NULL;
static void ActionConstraintPickedSource(int id){
    if (ForSelectedConstraints(ActionConstraintPickedSource,id)) return;
    W3dConstraint* c = ConstraintActiveUI(); if (!c) return;
    if (id == 0){ // None: sigue siendo fuente de tipo OBJETO, sin objeto -> el constraint no hace nada
        c->sourceType = W3dConstraintSource::Object; c->sourceObj = NULL; c->sourceName.clear();
    } else if (id == 1){ // "la vista": tipo EXPLICITO, sin puntero ni nombre (ver W3dConstraint.h)
        c->sourceType = W3dConstraintSource::View; c->sourceObj = NULL; c->sourceName.clear();
    } else {
        int idx = id - 2;
        if (idx < 0 || idx >= (int)gConstraintSourceCand.size()) return;
        Object* o = gConstraintSourceCand[idx];
        if (!ConstraintLiveCandidate(o)) return;   // ya no esta en la escena: no se toca el constraint
        c->sourceType = W3dConstraintSource::Object;
        c->sourceObj = o;
        c->sourceName = o->name;   // el vinculo POR NOMBRE: esto es lo que se guarda
    }
    // la fuente CAMBIO -> el aviso de ciclo vuelve a estar disponible. El flag es "ya lo dije
    // para ESTA fuente", no "ya lo dije una vez en la vida del proceso": sin este reset, sacar
    // la fuente y volver a ponerla rearma el ciclo y el evaluador (Objects.cpp, W3dEvalCons)
    // no vuelve a avisar NUNCA MAS. Va aca, en el UNICO lugar donde el usuario elige la fuente.
    c->noticeCycle = false;
    ActionConstraintParamChanged();
}
static void ActionMenuConstraintSource(){
    Object* o = ObjConstraintsUI();
    if (!PropsActive || !PropsActive->propConstraintSource || !o || !ConstraintActiveUI()) return;
    if (!MenuConstraintSource){ MenuConstraintSource = new PopupMenu(); MenuConstraintSource->action = ActionConstraintPickedSource; }
    MenuConstraintSource->Clear();
    MenuConstraintSource->title = T("Source");
    MenuConstraintSource->Add(T("None"), 0);
    const int ty = ConstraintActiveUI()->type;
    const bool bone = (BoneConsArmUI() != NULL);
    // la vista: solo Copy Location / Rotation de un OBJETO (un Child Of no tiene un padre "vista", y la pose
    // de un hueso no depende de la vista)
    if (!bone && (ty == W3dConstraintType::CopyLocation || ty == W3dConstraintType::CopyRotation))
        MenuConstraintSource->Add(T("View"), 1, (int)IconType::camera); // la camara que esta dibujando
    gConstraintSourceCand.clear();
    CollectSourcesWith(SceneCollection, bone ? NULL : o,
                       ty == W3dConstraintType::FollowPath || ty == W3dConstraintType::ClampTo);
    for (size_t i = 0; i < gConstraintSourceCand.size(); i++)
        MenuConstraintSource->Add(gConstraintSourceCand[i]->name, 2 + (int)i, (int)ObjectIcon(gConstraintSourceCand[i]));
    OpenMenuUnderButton(MenuConstraintSource, PropsActive->propConstraintSource->button);
}
// ---- "Mode" del billboard. Las DOS opciones representables desde la UI (W3dConstraint.h):
// tipo arbol = solo yaw; mira a la camara = yaw + pitch. Las dos prenden bbYaw, asi que elegir
// cualquiera normaliza de paso el (!bbYaw && bbPitch) que un archivo hecho a mano podria traer. ----
static const char* ConstraintBBModeName(const W3dConstraint* c){
    return (c && c->bbPitch) ? T("Face the camera") : T("Upright (does not tilt)");
}
static PopupMenu* MenuConstraintBBMode = NULL;
static void ActionConstraintBBPickedMode(int id){
    W3dConstraint* c = ConstraintActiveUI(); if (!c) return;
    c->bbYaw = true; c->bbPitch = (id == 1);
    ActionConstraintParamChanged();
}
static void ActionMenuConstraintBBMode(){
    if (!PropsActive || !PropsActive->propConstraintBBMode || !ConstraintActiveUI()) return;
    if (!MenuConstraintBBMode){ MenuConstraintBBMode = new PopupMenu(); MenuConstraintBBMode->action = ActionConstraintBBPickedMode; }
    MenuConstraintBBMode->Clear();
    MenuConstraintBBMode->title = T("Mode");
    MenuConstraintBBMode->Add(T("Upright (does not tilt)"), 0);
    MenuConstraintBBMode->Add(T("Face the camera"), 1);
    OpenMenuUnderButton(MenuConstraintBBMode, PropsActive->propConstraintBBMode->button);
}
// ---- CHILD OF: "Bone" (los huesos del armature fuente; "None" = el objeto entero) y la inversa ----
static Armature* ConstraintArmSource(const W3dConstraint* c){
    return (c && c->sourceObj && c->sourceObj->getType() == ObjectType::armature) ? (Armature*)c->sourceObj : NULL;
}
static PopupMenu* MenuConstraintBone = NULL;
static void ActionConstraintPickedBone(int id){
    if (ForSelectedConstraints(ActionConstraintPickedBone,id)) return;
    W3dConstraint* c = ConstraintActiveUI(); Armature* a = ConstraintArmSource(c); if (!c) return;
    if (id <= 0 || !a) c->bone.clear();
    else if (id - 1 < (int)a->bones.size()) c->bone = a->bones[id - 1].name;
    c->boneCache = -1;
    ActionConstraintParamChanged();
}
static void ActionMenuConstraintBone(){
    if (!PropsActive || !PropsActive->propConstraintBone) return;
    W3dConstraint* c = ConstraintActiveUI(); Armature* a = ConstraintArmSource(c); if (!a) return;
    if (!MenuConstraintBone){ MenuConstraintBone = new PopupMenu(); MenuConstraintBone->action = ActionConstraintPickedBone; }
    MenuConstraintBone->Clear();
    MenuConstraintBone->title = T("Bone");
    MenuConstraintBone->Add(T("None"), 0);
    for (size_t i = 0; i < a->bones.size(); i++) MenuConstraintBone->Add(a->bones[i].name, 1 + (int)i);
    OpenMenuUnderButton(MenuConstraintBone, PropsActive->propConstraintBone->button);
}
static void ActionConstraintSetInverseForBone(int unused){
    if (ForSelectedConstraints(ActionConstraintSetInverseForBone,0)) return;
    W3dConstraint* c = ConstraintActiveUI(); Object* o = ObjConstraintsUI();
    if (Armature* ba = BoneConsArmUI()) {
        // HUESO: mundo' = target * inversa * pose -> la inversa del target (con lo NO heredado sacado), asi el
        // hueso queda donde esta en el momento de fijarla
        Matrix4 T, iT;
        if (c && W3dBoneConstraintTarget(ba, c, T)) {
            W3dChildOfMaskMatrix(c, T);
            if (Matrix4::InvertAffine(T, iT)) { c->inverse = iT; ActionConstraintParamChanged(); }
        }
        return;
    }
    if (c && o && W3dChildOfSetInverse(o, c)) ActionConstraintParamChanged();
}
static void ActionConstraintClearInverseForBone(int unused){
    if (ForSelectedConstraints(ActionConstraintClearInverseForBone,0)) return;
    W3dConstraint* c = ConstraintActiveUI(); if (!c) return;
    c->inverse.Identity();
    ActionConstraintParamChanged();
}
// ============================================================================
static void ActionConstraintSetInverse(){ ActionConstraintSetInverseForBone(0); }
static void ActionConstraintClearInverse(){ ActionConstraintClearInverseForBone(0); }
//  LAS FILAS DE LOS TIPOS DE LA FASE 2 (Copy Scale .. IK) + EL BAKE DE LOS HUESOS
//
//  Viven en un struct propio de cada panel (Properties::consUI) y no como miembros sueltos: son ~90
//  filas y agregarlas a Properties.h recompilaria medio editor por cada una. Mismo idioma que el resto
//  de la tarjeta: se crean UNA vez en BuildGroups y cada frame se BINDEAN al constraint elegido; ocultar
//  es value = NULL (PropFloat/PropBool) u hidden = true (PropButton).
//  Los ENUMS (espacios, ejes, modos) son desplegables con UNA accion compartida (ActionConsEnumMenu, que
//  sabe que fila la llamo por PropButton::running) y una tabla de opciones por campo.
//  LOS EJES: un OBJETO se muestra en Z-arriba como el resto del panel (la "Y" es el eje z interno, ver
//  propConstraintAxisX); un HUESO no: sus ejes son los de su MARCO (+Y a lo largo del hueso).
// ============================================================================
enum { CE_OwnerSpace, CE_TargetSpace, CE_Mix, CE_Track, CE_Up, CE_Lock, CE_VolumeMode, CE_Keep, CE_DistMode,
       CE_FreeAxis, CE_VolMode, CE_MapFrom, CE_MapTo, CE_MapX, CE_MapY, CE_MapZ, CE_PivotAxis, CE_ClampAxis,
       CE_COUNT };
struct W3dConsUI {
    PropButton* en[CE_COUNT];
    PropFloat *headTail, *power, *restLength, *bulge, *distance, *volume, *floorOffset;
    PropFloat *offsetFactor, *pathOffset, *pathDuration, *poleAngle, *chainLength, *iterations;
    float chainF, iterF;   // los int del constraint, vistos como float por PropFloat (sync por frame)
    PropBool  *inv[3], *offset, *scaleAdd, *targetUp, *useRotation, *extrapolate, *pivotAbs;
    PropBool  *fixedPosition, *followCurve, *cyclic, *useTail, *stretch;
    PropBool  *useMin[3], *useMax[3];
    PropFloat *vmin[3], *vmax[3], *fromMin[3], *fromMax[3], *toMin[3], *toMax[3], *pivot[3];
    PropButton *pole, *poleBone;
    GroupPropertie* keyframes;
};
// el nombre de un eje: internos (hueso) o en Z-arriba (objeto: el panel cruza Y<->Z)
static const char* ConsAxisLabel(int axis6, bool bone){
    static const char* const raw[6]  = { "X", "Y", "Z", "-X", "-Y", "-Z" };
    static const char* const zup[6]  = { "X", "Z", "Y", "-X", "-Z", "-Y" };
    return (axis6 >= 0 && axis6 < 6) ? (bone ? raw[axis6] : zup[axis6]) : "?";
}
static void PropagateConstraintField() {
    Armature* a=BoneConsArmUI(); W3dConstraint* src=ConstraintActiveUI();
    PropertieBase* row=editedConstraintField; editedConstraintField=NULL;
    if (!a || !src || !PropsActive) return;
    const std::vector<int> ids=PropertyBones(a); const int occ=ConstraintOccurrence(a,src);
    for (size_t k=0;k<ids.size();++k) if (ids[k]!=a->activeBone) {
        W3dConstraint* dest=MatchingConstraint(a,ids[k],src->type,occ,true);
        if (row==PropsActive->consUI->chainLength) dest->chainLength=src->chainLength;
        else if (row==PropsActive->consUI->iterations) dest->iterations=src->iterations;
        else if (row->GetType()==PropertyType::Float) CopyConstraintScalar(src,static_cast<PropFloat*>(row)->value,dest);
        else if (row->GetType()==PropertyType::Bool) CopyConstraintScalar(src,static_cast<PropBool*>(row)->value,dest);
    }
}
// las opciones de un campo enum: (texto, valor). Devuelve cuantas.
static int ConsEnumOptions(int f, bool bone, const char** txt, int* val){
    int n = 0;
    #define OPT(t, v) { txt[n] = (t); val[n] = (v); n++; }
    switch (f) {
        case CE_OwnerSpace: case CE_TargetSpace:
            // (cortos a proposito: el panel es angosto y en el N95 mas)
            OPT(T("World"), W3dConstraintSpace::World); OPT(T("Local"), W3dConstraintSpace::Local);
            if (bone) OPT(T("Pose"), W3dConstraintSpace::Pose);
            break;
        case CE_Mix:
            OPT(T("Replace"), 0); OPT(T("Add"), 1); OPT(T("Before Original"), 2); OPT(T("After Original"), 3); break;
        case CE_Track: for (int k = 0; k < 6; k++) OPT(ConsAxisLabel(k, bone), k); break;
        case CE_Up: case CE_Lock: case CE_FreeAxis: case CE_MapX: case CE_MapY: case CE_MapZ:
            for (int k = 0; k < 3; k++) OPT(ConsAxisLabel(k, bone), k);
            break;
        case CE_VolumeMode: OPT("XZ", 0); OPT("X", 1); OPT("Z", 2); OPT(T("None"), 3); break;
        case CE_Keep: OPT(T("Plane X"), 0); OPT(T("Plane Z"), 1); OPT(T("Swing"), 2); break;
        case CE_DistMode: OPT(T("Inside"), 0); OPT(T("Outside"), 1); OPT(T("On Surface"), 2); break;
        case CE_VolMode: OPT(T("Strict"), 0); OPT(T("Uniform"), 1); OPT(T("Single Axis"), 2); break;
        case CE_MapFrom: case CE_MapTo: OPT(T("Location"), 0); OPT(T("Rotation"), 1); OPT(T("Scale"), 2); break;
        case CE_PivotAxis:
            OPT(T("Always"), -1);
            for (int k = 0; k < 6; k++) OPT(ConsAxisLabel(k < 3 ? k + 3 : k - 3, bone), k);   // 0-2 = "-X".., 3-5 = "X"..
            break;
        case CE_ClampAxis: OPT(T("Auto"), 0); for (int k = 0; k < 3; k++) OPT(ConsAxisLabel(k, bone), k + 1); break;
    }
    #undef OPT
    return n;
}
// el int del constraint detras de cada campo (MapX/Y/Z: el eje del target que maneja ese eje del dueno,
// con el cruce Z-arriba de un objeto)
static int* ConsEnumPtr(W3dConstraint* c, int f, bool bone){
    switch (f) {
        case CE_OwnerSpace: return &c->ownerSpace;   case CE_TargetSpace: return &c->targetSpace;
        case CE_Mix: return &c->mixMode;             case CE_Track: return &c->trackAxis;
        case CE_Up: return &c->upAxis;               case CE_Lock: return &c->lockAxis;
        case CE_VolumeMode: return &c->volumeMode;   case CE_Keep: return &c->keepAxis;
        case CE_DistMode: return &c->distMode;       case CE_FreeAxis: return &c->freeAxis;
        case CE_VolMode: return &c->volMode;         case CE_MapFrom: return &c->mapFrom;
        case CE_MapTo: return &c->mapTo;             case CE_PivotAxis: return &c->pivotRotAxis;
        case CE_ClampAxis: return &c->clampAxis;
        case CE_MapX: return &c->mapAxis[0];
        case CE_MapY: return &c->mapAxis[bone ? 1 : 2];
        case CE_MapZ: return &c->mapAxis[bone ? 2 : 1];
    }
    return NULL;
}
static int gConsEnumField = -1;
static PopupMenu* MenuConsEnum = NULL;
static void ActionConsEnumPicked(int id){
    if (ForSelectedConstraints(ActionConsEnumPicked,id)) return;
    W3dConstraint* c = ConstraintActiveUI(); if (!c || gConsEnumField < 0) return;
    int* v = ConsEnumPtr(c, gConsEnumField, BoneConsArmUI() != NULL);
    if (v) *v = id;
    ActionConstraintParamChanged();
}
static void ActionConsEnumMenu(){
    if (!PropsActive || !PropsActive->consUI || !PropButton::running) return;
    W3dConstraint* c = ConstraintActiveUI(); if (!c) return;
    int f = -1;
    for (int k = 0; k < CE_COUNT; k++) if (PropsActive->consUI->en[k] == PropButton::running) f = k;
    if (f < 0) return;
    gConsEnumField = f;
    if (!MenuConsEnum){ MenuConsEnum = new PopupMenu(); MenuConsEnum->action = ActionConsEnumPicked; }
    MenuConsEnum->Clear();
    MenuConsEnum->title = PropButton::running->name;
    const char* txt[8]; int val[8];
    const int n = ConsEnumOptions(f, BoneConsArmUI() != NULL, txt, val);
    for (int k = 0; k < n; k++) MenuConsEnum->Add(txt[k], val[k]);
    OpenMenuUnderButton(MenuConsEnum, PropButton::running->button);
}
// ---- el POLE TARGET del IK (mismo patron que Source) y su hueso ----
static PopupMenu* MenuConsPole = NULL;
static void ActionConsPolePicked(int id){
    if (ForSelectedConstraints(ActionConsPolePicked,id)) return;
    W3dConstraint* c = ConstraintActiveUI(); if (!c) return;
    if (id <= 0) { c->poleObj = NULL; c->poleName.clear(); c->poleBone.clear(); }
    else {
        const int idx = id - 1;
        if (idx < 0 || idx >= (int)gConstraintSourceCand.size()) return;
        Object* o = gConstraintSourceCand[idx];
        if (!ConstraintLiveCandidate(o)) return;
        c->poleObj = o; c->poleName = o->name;
        if (o->getType() != ObjectType::armature) c->poleBone.clear();
    }
    c->poleBoneCache = -1;
    ActionConstraintParamChanged();
}
static void ActionConsPoleMenu(){
    if (!PropsActive || !PropsActive->consUI || !ConstraintActiveUI()) return;
    if (!MenuConsPole){ MenuConsPole = new PopupMenu(); MenuConsPole->action = ActionConsPolePicked; }
    MenuConsPole->Clear();
    MenuConsPole->title = T("Pole Target");
    MenuConsPole->Add(T("None"), 0);
    gConstraintSourceCand.clear(); CollectSourcesWith(SceneCollection, NULL);
    for (size_t i = 0; i < gConstraintSourceCand.size(); i++)
        MenuConsPole->Add(gConstraintSourceCand[i]->name, 1 + (int)i, (int)ObjectIcon(gConstraintSourceCand[i]));
    OpenMenuUnderButton(MenuConsPole, PropsActive->consUI->pole->button);
}
static PopupMenu* MenuConsPoleBone = NULL;
static void ActionConsPoleBonePicked(int id){
    if (ForSelectedConstraints(ActionConsPoleBonePicked,id)) return;
    W3dConstraint* c = ConstraintActiveUI();
    if (!c || !c->poleObj || c->poleObj->getType() != ObjectType::armature) return;
    Armature* a = (Armature*)c->poleObj;
    if (id <= 0) c->poleBone.clear();
    else if (id - 1 < (int)a->bones.size()) c->poleBone = a->bones[id - 1].name;
    c->poleBoneCache = -1;
    ActionConstraintParamChanged();
}
static void ActionConsPoleBoneMenu(){
    W3dConstraint* c = ConstraintActiveUI();
    if (!PropsActive || !PropsActive->consUI || !c || !c->poleObj || c->poleObj->getType() != ObjectType::armature) return;
    Armature* a = (Armature*)c->poleObj;
    if (!MenuConsPoleBone){ MenuConsPoleBone = new PopupMenu(); MenuConsPoleBone->action = ActionConsPoleBonePicked; }
    MenuConsPoleBone->Clear();
    MenuConsPoleBone->title = T("Pole Bone");
    MenuConsPoleBone->Add(T("None"), 0);
    for (size_t i = 0; i < a->bones.size(); i++) MenuConsPoleBone->Add(a->bones[i].name, 1 + (int)i);
    OpenMenuUnderButton(MenuConsPoleBone, PropsActive->consUI->poleBone->button);
}
// los int (chain length, iterations) se editan por un float del panel: al cambiar, se bajan al constraint
static void ActionConsIntChanged(){
    W3dConstraint* c = ConstraintActiveUI();
    if (!c || !PropsActive || !PropsActive->consUI) return;
    W3dConsUI* u = PropsActive->consUI;
    c->chainLength = (int)(u->chainF + 0.5f); if (c->chainLength < 0) c->chainLength = 0;
    c->iterations  = (int)(u->iterF + 0.5f);  if (c->iterations < 1) c->iterations = 1;
    ActionConstraintParamChanged();
}
static void ActionConsBake(){
    Armature* a = BoneConsArmUI();
    if (!a || a->ActiveBoneConstraint() < 0) return;
    if (a->activeAnim < 0 || a->activeAnim >= (int)a->animations.size() || !a->animations[a->activeAnim]) {
        Notify(T("Bake needs an active animation clip"), true); return; }
    UndoBonesStart(a);
    const int n = W3dBakeBoneConstraint(a, a->activeBone, a->ActiveBoneConstraint());
    if (n > 0) {
        UndoBonesConfirm(true);
        if (ActiveAnimKind == 1 && ActiveAnimArm == a) AnimLoadActiveRange();
        SelInListConstraint();
        char b[160]; snprintf(b, sizeof b, T("Baked %d bone(s) into the clip"), n); Notify(b, false);
    } else {
        UndoBonesCancel();
        if (n == -2) Notify(T("The remaining constraints or curves prevent baking this pose"), true);
        else if (n == -1) Notify(T("This rig does not support baking to keys"), true);
        else Notify(T("The selected bone constraint has no effect to bake"), false);
    }
    PropertiesLayoutDirty = true;
    g_redraw = true;
}

static PropFloat* ConsUIFloat(GroupPropertie* g, const char* name, const char* unit, float lo, float hi, bool integer = false){
    PropFloat* p = new PropFloat(T(name), unit);
    if (lo < hi) p->SetRange(lo, hi);
    p->integer = integer;
    p->onChange = integer ? ActionConsIntChanged : ActionConstraintParamChanged;
    p->value = NULL;
    g->properties.push_back(p);
    return p;
}
static PropBool* ConsUIBool(GroupPropertie* g, const char* name){
    PropBool* p = new PropBool(T(name)); p->onChange = ActionConstraintParamChanged; p->value = NULL;
    g->properties.push_back(p);
    return p;
}
static PropButton* ConsUIDrop(GroupPropertie* g, const char* name, void (*action)()){
    PropButton* p = new PropButton(T(name));
    // con su NOMBRE a la izquierda: varias de estas filas son ejes ("Y", "Z") y sin el rotulo no se sabe cual es cual
    p->withLabel = true;
    p->button->dropdown = true; p->action = action; p->hidden = true;
    g->properties.push_back(p);
    return p;
}
// arma las filas (UNA vez, en BuildGroups). Los nombres de las filas estan en ingles (la clave de T()).
static W3dConsUI* ConsUIBuild(GroupPropertie* g){
    W3dConsUI* u = new W3dConsUI();
    // IK primero: es lo que se abre en un rig (target ya esta arriba, en Source + Bone)
    u->pole     = ConsUIDrop(g, "Pole Target", ActionConsPoleMenu);
    u->poleBone = ConsUIDrop(g, "Pole Bone", ActionConsPoleBoneMenu);
    u->poleAngle = ConsUIFloat(g, "Pole Angle", "\xC2\xB0", -180.0f, 180.0f);
    u->chainLength = ConsUIFloat(g, "Chain Length", "", 0.0f, 255.0f, true);
    u->iterations  = ConsUIFloat(g, "Iterations", "", 1.0f, 1000.0f, true);
    u->useTail = ConsUIBool(g, "Use Tail");
    u->stretch = ConsUIBool(g, "Stretch");
    u->headTail = ConsUIFloat(g, "Head/Tail", "", 0.0f, 1.0f);
    u->en[CE_OwnerSpace]  = ConsUIDrop(g, "Owner Space", ActionConsEnumMenu);
    u->en[CE_TargetSpace] = ConsUIDrop(g, "Target Space", ActionConsEnumMenu);
    u->inv[0] = ConsUIBool(g, "Invert X"); u->inv[1] = ConsUIBool(g, "Invert Y"); u->inv[2] = ConsUIBool(g, "Invert Z");
    u->offset = ConsUIBool(g, "Offset");
    u->en[CE_Mix] = ConsUIDrop(g, "Mix", ActionConsEnumMenu);
    u->power = ConsUIFloat(g, "Power", "", -100.0f, 100.0f);
    u->scaleAdd = ConsUIBool(g, "Additive");
    u->en[CE_Track] = ConsUIDrop(g, "Track Axis", ActionConsEnumMenu);
    u->en[CE_Up]    = ConsUIDrop(g, "Up Axis", ActionConsEnumMenu);
    u->en[CE_Lock]  = ConsUIDrop(g, "Lock Axis", ActionConsEnumMenu);
    u->targetUp = ConsUIBool(g, "Target Up");
    u->restLength = ConsUIFloat(g, "Rest Length", "", 0.0f, 100000.0f);
    u->bulge = ConsUIFloat(g, "Volume Variation", "", 0.0f, 100.0f);
    u->en[CE_VolumeMode] = ConsUIDrop(g, "Maintain Volume", ActionConsEnumMenu);
    u->en[CE_Keep] = ConsUIDrop(g, "Keep Axis", ActionConsEnumMenu);
    u->useMin[0] = ConsUIBool(g, "Minimum X"); u->vmin[0] = ConsUIFloat(g, "Min X", "", 0, 0);
    u->useMin[1] = ConsUIBool(g, "Minimum Y"); u->vmin[1] = ConsUIFloat(g, "Min Y", "", 0, 0);
    u->useMin[2] = ConsUIBool(g, "Minimum Z"); u->vmin[2] = ConsUIFloat(g, "Min Z", "", 0, 0);
    u->useMax[0] = ConsUIBool(g, "Maximum X"); u->vmax[0] = ConsUIFloat(g, "Max X", "", 0, 0);
    u->useMax[1] = ConsUIBool(g, "Maximum Y"); u->vmax[1] = ConsUIFloat(g, "Max Y", "", 0, 0);
    u->useMax[2] = ConsUIBool(g, "Maximum Z"); u->vmax[2] = ConsUIFloat(g, "Max Z", "", 0, 0);
    u->distance = ConsUIFloat(g, "Distance", "", 0.0f, 100000.0f);
    u->en[CE_DistMode] = ConsUIDrop(g, "Clamp Region", ActionConsEnumMenu);
    u->volume = ConsUIFloat(g, "Volume", "", 0.001f, 100000.0f);
    u->en[CE_FreeAxis] = ConsUIDrop(g, "Free Axis", ActionConsEnumMenu);
    u->en[CE_VolMode]  = ConsUIDrop(g, "Mode", ActionConsEnumMenu);
    u->floorOffset = ConsUIFloat(g, "Offset", "", 0, 0);
    u->useRotation = ConsUIBool(g, "Use Rotation");
    u->en[CE_MapFrom] = ConsUIDrop(g, "Map From", ActionConsEnumMenu);
    u->fromMin[0] = ConsUIFloat(g, "From Min X", "", 0, 0); u->fromMax[0] = ConsUIFloat(g, "From Max X", "", 0, 0);
    u->fromMin[1] = ConsUIFloat(g, "From Min Y", "", 0, 0); u->fromMax[1] = ConsUIFloat(g, "From Max Y", "", 0, 0);
    u->fromMin[2] = ConsUIFloat(g, "From Min Z", "", 0, 0); u->fromMax[2] = ConsUIFloat(g, "From Max Z", "", 0, 0);
    u->en[CE_MapTo] = ConsUIDrop(g, "Map To", ActionConsEnumMenu);
    u->en[CE_MapX] = ConsUIDrop(g, "X From", ActionConsEnumMenu);
    u->en[CE_MapY] = ConsUIDrop(g, "Y From", ActionConsEnumMenu);
    u->en[CE_MapZ] = ConsUIDrop(g, "Z From", ActionConsEnumMenu);
    u->toMin[0] = ConsUIFloat(g, "To Min X", "", 0, 0); u->toMax[0] = ConsUIFloat(g, "To Max X", "", 0, 0);
    u->toMin[1] = ConsUIFloat(g, "To Min Y", "", 0, 0); u->toMax[1] = ConsUIFloat(g, "To Max Y", "", 0, 0);
    u->toMin[2] = ConsUIFloat(g, "To Min Z", "", 0, 0); u->toMax[2] = ConsUIFloat(g, "To Max Z", "", 0, 0);
    u->extrapolate = ConsUIBool(g, "Extrapolate");
    u->pivot[0] = ConsUIFloat(g, "Pivot X", "", 0, 0);
    u->pivot[1] = ConsUIFloat(g, "Pivot Y", "", 0, 0);
    u->pivot[2] = ConsUIFloat(g, "Pivot Z", "", 0, 0);
    u->pivotAbs = ConsUIBool(g, "Absolute Pivot");
    u->en[CE_PivotAxis] = ConsUIDrop(g, "Pivot When", ActionConsEnumMenu);
    u->fixedPosition = ConsUIBool(g, "Fixed Position");
    u->offsetFactor = ConsUIFloat(g, "Offset Factor", "", 0.0f, 1.0f);
    u->pathOffset = ConsUIFloat(g, "Offset", "", 0, 0);
    u->pathDuration = ConsUIFloat(g, "Frames", "", 1.0f, 1000000.0f);
    u->followCurve = ConsUIBool(g, "Follow Curve");
    u->en[CE_ClampAxis] = ConsUIDrop(g, "Main Axis", ActionConsEnumMenu);
    u->cyclic = ConsUIBool(g, "Cyclic");
    u->chainF = 0.0f; u->iterF = 20.0f;
    u->keyframes = new GroupPropertie(T("Keyframes"));
    u->keyframes->icon = (int)IconType::keyframe;
    u->keyframes->visible = false;
    PropButton* bake = new PropButton(T("Bake to Keyframes"), IconType::keyframe);
    bake->action = ActionConsBake;
    u->keyframes->properties.push_back(bake);
    return u;
}
// bindeo por frame (UpdateTabs). c = NULL: todo oculto. 'arm' = el armature del modo hueso (o NULL).
static void ConsUIBind(W3dConsUI* u, W3dConstraint* c, bool bone){
    if (!u) return;
    const int t = c ? c->type : -1;
    #define TY(x) (t == W3dConstraintType::x)
    const bool copyLR   = TY(CopyLocation) || TY(CopyRotation);
    const bool spacesO  = copyLR || TY(CopyScale) || TY(CopyTransforms) || TY(LimitLocation) || TY(LimitRotation) ||
                          TY(LimitScale) || TY(Transformation) || TY(MaintainVolume);
    const bool spacesT  = copyLR || TY(CopyScale) || TY(CopyTransforms) || TY(Transformation);
    const bool limits   = TY(LimitLocation) || TY(LimitRotation) || TY(LimitScale);
    const bool isIK = TY(IK), isPath = TY(FollowPath), isTrans = TY(Transformation), isPivot = TY(Pivot);
    // el cruce Z-arriba de un objeto (ver arriba): la fila "Y" es el eje z interno
    const int ax1 = bone ? 1 : 2, ax2 = bone ? 2 : 1;
    const int dax[3] = { 0, ax1, ax2 };
    // ---- enums: visibles + el texto de la opcion actual ----
    bool show[CE_COUNT];
    for (int k = 0; k < CE_COUNT; k++) show[k] = false;
    show[CE_OwnerSpace] = spacesO; show[CE_TargetSpace] = spacesT;
    show[CE_Mix] = TY(CopyRotation) || TY(CopyTransforms) || isTrans;
    show[CE_Track] = TY(TrackTo) || TY(DampedTrack) || TY(LockedTrack) || TY(Floor) || (isPath && c && c->followCurve);
    show[CE_Up] = TY(TrackTo) || (isPath && c && c->followCurve);
    show[CE_Lock] = TY(LockedTrack);
    show[CE_VolumeMode] = show[CE_Keep] = TY(StretchTo);
    show[CE_DistMode] = TY(LimitDistance);
    show[CE_FreeAxis] = show[CE_VolMode] = TY(MaintainVolume);
    show[CE_MapFrom] = show[CE_MapTo] = show[CE_MapX] = show[CE_MapY] = show[CE_MapZ] = isTrans;
    show[CE_PivotAxis] = isPivot;
    show[CE_ClampAxis] = TY(ClampTo);
    for (int k = 0; k < CE_COUNT; k++) {
        PropButton* b = u->en[k]; if (!b) continue;
        b->hidden = !show[k];
        if (!show[k]) continue;
        int* v = ConsEnumPtr(c, k, bone);
        const char* txt[8]; int val[8];
        const int n = ConsEnumOptions(k, bone, txt, val);
        std::string cur = "?";
        for (int q = 0; q < n; q++) if (v && val[q] == *v) cur = txt[q];
        if (b->button->text != cur) { b->button->text = cur; g_redraw = true; }
    }
    // el nombre de la fila del eje cambia con el tipo (Floor: el piso; Follow Path: hacia donde avanza)
    if (u->en[CE_Track]) u->en[CE_Track]->name = TY(Floor) ? T("Floor Axis") : isPath ? T("Forward Axis") : T("Track Axis");
    if (u->en[CE_Mix] && c && TY(CopyTransforms) && c->mixMode == 1) c->mixMode = 0;   // (Add no existe ahi)
    // ---- floats / bools ----
    #define BF(p, cond, ptr) do { if (p) (p)->value = (c && (cond)) ? (ptr) : NULL; } while (0)
    #define BB(p, cond, ptr) do { if (p) (p)->value = (c && (cond)) ? (ptr) : NULL; } while (0)
    const bool usesPos = TY(CopyLocation) || TY(CopyTransforms) || TY(TrackTo) || TY(DampedTrack) || TY(LockedTrack) ||
                         TY(StretchTo) || TY(LimitDistance) || isIK || isPivot || TY(Floor);
    const bool tgtArm = c && c->sourceObj && c->sourceObj->getType() == ObjectType::armature && !c->bone.empty();
    BF(u->headTail, usesPos && tgtArm, &c->headTail);
    BB(u->inv[0], copyLR, &c->invX);
    BB(u->inv[1], copyLR, ax1 == 1 ? &c->invY : &c->invZ);
    BB(u->inv[2], copyLR, ax2 == 1 ? &c->invY : &c->invZ);
    BB(u->offset, TY(CopyLocation) || TY(CopyScale), &c->useOffset);
    BF(u->power, TY(CopyScale), &c->power);
    BB(u->scaleAdd, TY(CopyScale) && c->useOffset, &c->scaleAdd);
    BB(u->targetUp, TY(TrackTo), &c->targetUp);
    BF(u->restLength, TY(StretchTo), &c->restLength);
    BF(u->bulge, TY(StretchTo), &c->bulge);
    for (int k = 0; k < 3; k++) {
        BB(u->useMin[k], limits, &c->useMin[dax[k]]);
        BF(u->vmin[k], limits && c->useMin[dax[k]], &c->vmin[dax[k]]);
        BB(u->useMax[k], limits, &c->useMax[dax[k]]);
        BF(u->vmax[k], limits && c->useMax[dax[k]], &c->vmax[dax[k]]);
        BF(u->fromMin[k], isTrans, &c->fromMin[dax[k]]); BF(u->fromMax[k], isTrans, &c->fromMax[dax[k]]);
        BF(u->toMin[k], isTrans, &c->toMin[dax[k]]);     BF(u->toMax[k], isTrans, &c->toMax[dax[k]]);
        BF(u->pivot[k], isPivot, &c->pivotOffset[dax[k]]);
    }
    for (int k = 0; k < 3; k++) if (u->vmin[k]) u->vmin[k]->unit = TY(LimitRotation) ? "\xC2\xB0" : "";
    for (int k = 0; k < 3; k++) if (u->vmax[k]) u->vmax[k]->unit = TY(LimitRotation) ? "\xC2\xB0" : "";
    BF(u->distance, TY(LimitDistance), &c->distance);
    BF(u->volume, TY(MaintainVolume), &c->volume);
    BF(u->floorOffset, TY(Floor), &c->floorOffset);
    BB(u->useRotation, TY(Floor), &c->useRotation);
    BB(u->extrapolate, isTrans, &c->extrapolate);
    BB(u->pivotAbs, isPivot && !c->sourceObj, &c->pivotAbs);
    BB(u->fixedPosition, isPath, &c->fixedPosition);
    BF(u->offsetFactor, isPath && c->fixedPosition, &c->offsetFactor);
    BF(u->pathOffset, isPath && !c->fixedPosition, &c->pathOffset);
    BF(u->pathDuration, isPath && !c->fixedPosition, &c->pathDuration);
    BB(u->followCurve, isPath, &c->followCurve);
    BB(u->cyclic, TY(ClampTo), &c->cyclic);
    // ---- IK ----
    BB(u->useTail, isIK, &c->useTail);
    BB(u->stretch, isIK, &c->useStretch);
    BF(u->poleAngle, isIK && c->poleObj, &c->poleAngle);
    if (isIK) {
        // los int se ven por un float: se sincroniza salvo que el usuario lo este editando
        if (g_propFloatEditing != u->chainLength) u->chainF = (float)c->chainLength;
        if (g_propFloatEditing != u->iterations)  u->iterF  = (float)c->iterations;
    }
    BF(u->chainLength, isIK, &u->chainF);
    BF(u->iterations, isIK, &u->iterF);
    if (u->pole) {
        u->pole->hidden = !isIK;
        if (isIK) { const std::string txt = c->poleObj ? c->poleObj->name : std::string(T("None"));
                    if (u->pole->button->text != txt) { u->pole->button->text = txt; g_redraw = true; } }
    }
    if (u->poleBone) {
        const bool pb = isIK && c->poleObj && c->poleObj->getType() == ObjectType::armature;
        u->poleBone->hidden = !pb;
        if (pb) { const std::string txt = c->poleBone.empty() ? std::string(T("None")) : c->poleBone;
                  if (u->poleBone->button->text != txt) { u->poleBone->button->text = txt; g_redraw = true; } }
    }
    u->keyframes->visible = bone && c;
    #undef BF
    #undef BB
    #undef TY
}


static void BindConstraintSelection(Properties* panel,Armature* arm,W3dConstraint* src) {
    const std::vector<int> bones=PropertyBones(arm);
    W3dConsUI* ui=panel->consUI;
    std::vector<W3dConstraint*> others;
    if (src && bones.size()>1) {
        const int occ=ConstraintOccurrence(arm,src);
        for (size_t k=0;k<bones.size();++k) if (bones[k]!=arm->activeBone)
            others.push_back(MatchingConstraint(arm,bones[k],src->type,occ,false));
    }
    const std::vector<PropertieBase*>& rows=panel->propConstraintProps->properties;
    for (size_t i=0;i<rows.size();++i) {
        PropertieBase* row=rows[i];
        if (row->GetType()!=PropertyType::Float && row->GetType()!=PropertyType::Bool) continue;
        row->onBeforeChange=arm ? BeforeConstraintField : NULL;
        bool mixed=false;
        for (size_t k=0;k<others.size() && !mixed;++k) {
            W3dConstraint* other=others[k];
            if (!other) mixed=true;
            else if (row==ui->chainLength) mixed=other->chainLength!=src->chainLength;
            else if (row==ui->iterations) mixed=other->iterations!=src->iterations;
            else if (row->GetType()==PropertyType::Float) {
                float* v=static_cast<PropFloat*>(row)->value;
                float* o=ConstraintField(src,v,other); mixed=o && *v!=*o;
            } else {
                bool* v=static_cast<PropBool*>(row)->value;
                bool* o=ConstraintField(src,v,other); mixed=o && *v!=*o;
            }
        }
        if (row->GetType()==PropertyType::Float) static_cast<PropFloat*>(row)->mixed=mixed;
        else static_cast<PropBool*>(row)->mixed=mixed;
    }
    for (size_t k=0;k<others.size();++k) {
        W3dConstraint* o=others[k];
        for (int f=0;f<CE_COUNT;++f) if (!ui->en[f]->hidden &&
                (!o || *ConsEnumPtr(src,f,true)!=*ConsEnumPtr(o,f,true))) ui->en[f]->button->text="-";
        if (!o || src->sourceObj!=o->sourceObj) panel->propConstraintSource->button->text="-";
        if (!o || src->bone!=o->bone) panel->propConstraintBone->button->text="-";
        if (!o || src->poleObj!=o->poleObj) ui->pole->button->text="-";
        if (!o || src->poleBone!=o->poleBone) ui->poleBone->button->text="-";
    }
}
// ====================================================================
// selector de MODO de rotacion (XYZ Euler / Quaternion / Axis Angle)
// ==================== TEXTO 2D (Editor 2D) ====================
static Text2D* T2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::text2d) ? (Text2D*)ActiveObj : NULL;
}
static const char* T2dAlignName(int v, bool horizontal){
    if (horizontal) return v==0 ? T("Left") : (v==1 ? T("Center") : T("Right"));
    return v==0 ? T("Top") : (v==1 ? T("Center") : T("Bottom"));
}
static PopupMenu* MenuT2dAlignH = NULL;
static PopupMenu* MenuT2dAlignV = NULL;
static PopupMenu* MenuT2dFont   = NULL;

static const char* T2dAnchorName(int v){
    switch (v){
        case 1: return T("Left");        case 2: return T("Right");
        case 3: return T("Top");           case 4: return T("Bottom");
        case 5: return T("Top-Left");      case 6: return T("Top-Right");
        case 7: return T("Bottom-Left");   case 8: return T("Bottom-Right");
        default: return T("Center");
    }
}
// EL ANCLA de cualquier elemento 2D (texto, imagen, rectangulo, contenedor, boton, video, 9-slice): cambia SOLO el
// punto de referencia; X, Y y Z quedan como estan (el elemento salta al nuevo punto, sin tocarle los valores)
static PopupMenu* MenuAnchor2D = NULL;
static PropButton* gAnchor2DButton = NULL;   // la fila que abrio el menu (su texto dice el ancla)
static Element2D* ActiveElem2D() { return (ActiveObj && UI2D_IsElement2D(ActiveObj)) ? (Element2D*)ActiveObj : NULL; }
static void ActionPickedAnchor2D(int id){
    Element2D* e = ActiveElem2D(); if (!e) return;
    e->anchor = id;
    if (gAnchor2DButton) gAnchor2DButton->button->text = T2dAnchorName(id);
    g_redraw = true;
}
static void ActionMenuAnchor2D(){
    if (!PropsActive || !ActiveElem2D() || !PropButton::running) return;
    gAnchor2DButton = PropButton::running;
    if (!MenuAnchor2D){ MenuAnchor2D = new PopupMenu(); MenuAnchor2D->action = ActionPickedAnchor2D; }
    MenuAnchor2D->Clear();
    MenuAnchor2D->title = T("Anchor");
    for (int i = 0; i <= 8; i++) MenuAnchor2D->Add(T2dAnchorName(i), i);
    OpenMenuUnderButton(MenuAnchor2D, gAnchor2DButton->button);
}

static void ActionT2dAlignHPicked(int id){
    Text2D* t = T2dActive(); if (!t) return;
    t->alignH = id;
    if (PropsActive && PropsActive->propT2dAlignH) PropsActive->propT2dAlignH->button->text = T2dAlignName(id, true);
    g_redraw = true;
}
static void ActionT2dAlignVPicked(int id){
    Text2D* t = T2dActive(); if (!t) return;
    t->alignV = id;
    if (PropsActive && PropsActive->propT2dAlignV) PropsActive->propT2dAlignV->button->text = T2dAlignName(id, false);
    g_redraw = true;
}
static void ActionMenuT2dAlignH(){
    if (!PropsActive || !T2dActive()) return;
    if (!MenuT2dAlignH){ MenuT2dAlignH = new PopupMenu(); MenuT2dAlignH->action = ActionT2dAlignHPicked; }
    MenuT2dAlignH->Clear();
    MenuT2dAlignH->Add(T("Left"), 0); MenuT2dAlignH->Add(T("Center"), 1); MenuT2dAlignH->Add(T("Right"), 2);
    OpenMenuUnderButton(MenuT2dAlignH, PropsActive->propT2dAlignH->button);
}
static void ActionMenuT2dAlignV(){
    if (!PropsActive || !T2dActive()) return;
    if (!MenuT2dAlignV){ MenuT2dAlignV = new PopupMenu(); MenuT2dAlignV->action = ActionT2dAlignVPicked; }
    MenuT2dAlignV->Clear();
    MenuT2dAlignV->Add(T("Top"), 0); MenuT2dAlignV->Add(T("Center"), 1); MenuT2dAlignV->Add(T("Bottom"), 2);
    OpenMenuUnderButton(MenuT2dAlignV, PropsActive->propT2dAlignV->button);
}
// FUENTE: la de Whisk3D o un .ttf elegido con el file browser (se hornea al vuelo, ver Fuente2D)
static void T2dFontPicked(const std::string& pickedPath){
    Text2D* t = T2dActive(); if (!t) return;
    // CARGAR = QUEDA AFUERA (igual en todos los selectores de archivo 2D): el archivo que el usuario acaba de elegir de su
    // disco se referencia como EXTERNO (W3dLoadExternal); a meterlo adentro del .w3d se lo pasa desde la Biblioteca
    // ("textures/piso.png"). Sin contenedor montado (proyecto v3) no cambia nada.
    const std::string path = W3dLoadExternal(pickedPath);
    t->source = path;
    if (PropsActive && PropsActive->propT2dFont) PropsActive->propT2dFont->button->text = Font2DName(path);
    g_redraw = true;
}
static void ActionT2dFontPicked(int id){
    Text2D* t = T2dActive(); if (!t) return;
    if (id == 0) { T2dFontPicked(""); }                                    // la fuente de Whisk3D
    else OpenFileBrowser(T("Load font"), T("Open"), ".ttf .otf", T2dFontPicked);
}
static void ActionMenuT2dFont(){
    if (!PropsActive || !T2dActive()) return;
    if (!MenuT2dFont){ MenuT2dFont = new PopupMenu(); MenuT2dFont->action = ActionT2dFontPicked; }
    MenuT2dFont->Clear();
    MenuT2dFont->Add("Whisk3D", 0);
    MenuT2dFont->Add(T("Load font") + std::string("..."), 1);
    OpenMenuUnderButton(MenuT2dFont, PropsActive->propT2dFont->button);
}

// ============================ IMAGEN 2D ============================
static Image2D* Img2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::image2d) ? (Image2D*)ActiveObj : NULL;
}
static const char* ImgModeName(int m){
    return m == 1 ? T("Contain") : (m == 2 ? T("Cover") : T("Stretch"));
}
// nombre de archivo pelado (para el boton de la textura)
static std::string FileName(const std::string& path){
    size_t b = path.find_last_of("/\\");
    return (b == std::string::npos) ? path : path.substr(b + 1);
}
static PopupMenu* MenuImgMode = NULL;
static void ActionImgPickedMode(int id){
    Image2D* im = Img2dActive(); if (!im) return;
    im->mode = id;
    if (PropsActive && PropsActive->propImgMode) PropsActive->propImgMode->button->text = ImgModeName(id);
    g_redraw = true;
}
static void ActionMenuImgMode(){
    if (!PropsActive || !Img2dActive()) return;
    if (!MenuImgMode){ MenuImgMode = new PopupMenu(); MenuImgMode->action = ActionImgPickedMode; }
    MenuImgMode->Clear();
    MenuImgMode->title = T("Mode");
    MenuImgMode->Add(T("Stretch"), 0);   // deforma para llenar el rect
    MenuImgMode->Add(T("Contain"), 1);   // entera, con bandas
    MenuImgMode->Add(T("Cover"), 2);     // llena recortando
    OpenMenuUnderButton(MenuImgMode, PropsActive->propImgMode->button);
}
static TexturePickedPath imagePropertyPicked = NULL;
static void ImagePropertyFile(int id) {
    if (!imagePropertyPicked || OpenTextureSource(id, imagePropertyPicked)) return;
    if (id == 1) OpenFileBrowser(T("Load image"), T("Open"), ".png .jpg .jpeg .bmp .tga .gif", imagePropertyPicked);
    else if (id >= 2 && (size_t)(id + 3) < Textures.size()) imagePropertyPicked(Textures[(size_t)id + 3]->path);
}

static void OpenImagePropertyMenu(PropButton* row, TexturePickedPath picked) {
    imagePropertyPicked = picked;
    static PopupMenu menu;
    menu.Clear();
    menu.action = ImagePropertyFile;
    PickerGrid(&menu);
    AddTextureSources(&menu, 1);
    for (size_t i = 5; i < Textures.size(); ++i) {
        Texture* tex = Textures[i];
        if (!tex || ReflectionProbeIsOwn(tex)) continue;
        MenuItem* item = menu.Add(TextureName(tex), (int)i - 3, IconType::texture);
        item->thumb = tex->iID;
        item->thumbW = tex->width;
        item->thumbH = tex->height;
    }
    OpenMenuUnderButton(&menu, row->button);
}
// TEXTURA: elegir el archivo con el file browser; una imagen recien creada toma su tamano natural
static void ImgPickedTexture(const std::string& pickedPath){
    Image2D* im = Img2dActive(); if (!im) return;
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    im->texture = path;
    int w = 0, h = 0;
    if (Texture2DGet(path, &w, &h) && w > 0 && h > 0) { im->width = (float)w; im->height = (float)h; }
    if (PropsActive && PropsActive->propImgTexture)
        PropsActive->propImgTexture->button->text = FileName(path);
    g_redraw = true;
}
static void ActionImgTexture(){
    if (!Img2dActive()) return;
    if (PropsActive) OpenImagePropertyMenu(PropsActive->propImgTexture, ImgPickedTexture);
}

// ============================ UI RESPONSIVE ============================
static UI* UIActiveProps(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::ui) ? (UI*)ActiveObj : NULL;
}
static const char* UIResName(int p){
    return p == 2160 ? "4k" : p == 1080 ? "1080p" : p == 720 ? "720p" : p == 480 ? "480p" : "240p";
}
static const char* UIAspectName(int a){
    return a == 0 ? "16:9" : (a == 1 ? "4:3" : "1:1");
}
static void ActionUIenTree() { extern void W3dTouchedChanges(); W3dTouchedChanges(); g_redraw = true; }
static void ActionUIEqualRender(){   // onChange del checkbox "como el render"
    UI* u = UIActiveProps(); if (!u) return;
    // recien pasado a RESPONSIVE: arranca del tamano actual del render (continuidad visual)
    if (!u->sameAsRender) UI2D_WindowSize(&u->width, &u->height);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: muestra/oculta las filas responsive
    g_redraw = true;
}
static void ActionUIEqualScale(){   // onChange del checkbox "Escala igual que el editor"
    // tildado = la escala la da el GlobalScale del editor (por plataforma); se oculta el valor manual (el re-bind
    // lo aplica). Destildado = escala manual, como antes.
    if (PropsActive) PropsActive->target = NULL;   // re-bind: muestra/oculta la fila del valor manual
    g_redraw = true;
}
static PopupMenu* MenuUIres = NULL;
static void ActionPickedUIres(int id){
    UI* u = UIActiveProps(); if (!u) return;
    u->resPreset = id;
    u->ApplyPreset();
    if (PropsActive && PropsActive->propUIres) PropsActive->propUIres->button->text = UIResName(id);
    g_redraw = true;
}
static void ActionMenuUIres(){
    if (!PropsActive || !UIActiveProps()) return;
    if (!MenuUIres){ MenuUIres = new PopupMenu(); MenuUIres->action = ActionPickedUIres; }
    MenuUIres->Clear();
    MenuUIres->title = T("Resolution");
    MenuUIres->Add("4k", 2160);
    MenuUIres->Add("1080p", 1080);
    MenuUIres->Add("720p", 720);
    MenuUIres->Add("480p", 480);
    MenuUIres->Add("240p", 240);    // para simular el Nokia (con 4:3 y Rotar: 240x320)
    OpenMenuUnderButton(MenuUIres, PropsActive->propUIres->button);
}
static PopupMenu* MenuUIAspect = NULL;
static void ActionUIPickedAspect(int id){
    UI* u = UIActiveProps(); if (!u) return;
    u->aspectPreset = id;
    u->ApplyPreset();
    if (PropsActive && PropsActive->propUIAspect) PropsActive->propUIAspect->button->text = UIAspectName(id);
    g_redraw = true;
}
static void ActionMenuUIAspect(){
    if (!PropsActive || !UIActiveProps()) return;
    if (!MenuUIAspect){ MenuUIAspect = new PopupMenu(); MenuUIAspect->action = ActionUIPickedAspect; }
    MenuUIAspect->Clear();
    MenuUIAspect->title = T("Aspect");
    MenuUIAspect->Add("16:9", 0);
    MenuUIAspect->Add("4:3", 1);
    MenuUIAspect->Add("1:1", 2);
    OpenMenuUnderButton(MenuUIAspect, PropsActive->propUIAspect->button);
}
// EXPORTAR el UI activo como .w3dui: elegis la carpeta y se escribe <nombre>.w3dui
static void UIExportPickedFolder(const std::string& folder){
    UI* u = UIActiveProps(); if (!u) return;
    // "Usar carpeta actual" devuelve la CARPETA -> carpeta + nombre de la UI + ".w3dui".
    // (antes se concatenaba con "/" a mano: en la raiz salia "//menu.w3dui")
    std::string path = W3dOutputPath(folder, u->name, ".w3dui");
    if (UI2DSave(u, path)) { Notify(std::string(T("Saved: ")) + path, false); W3dDownloadIfWeb(path); }
    else                      Notify(T("Could not write the file"), true);
}
// Volumen del gameplay (0..100): escribe g_projCompile.volume (viaja en el .w3d) y aplica YA la ganancia al
// mixer del Core (0..100 -> 0..1), asi baja/sube en vivo mientras jugas. Ver W3dAudioGameVolume.
namespace w3dEngine { void W3dAudioGameVolume(float v); }
static float g_gameVolF = 100.0f;
static void ActionGameVolume(){
    int v = (int)(g_gameVolF + 0.5f);
    if (v < 0) v = 0; else if (v > 100) v = 100;
    g_projCompile.volume = v;
    w3dEngine::W3dAudioGameVolume(v / 100.0f);
}
// RESOLUCION del juego compilado (25..100 % de la pantalla; hoy la usa Android 2.3: dibuja a menos pixeles y el
// sistema la estira, el driver de esos telefonos cuesta por pixel). Viaja en el .w3d
static float g_gameResF = 100.0f;
static void ActionGameResolution(){
    int v = (int)(g_gameResF + 0.5f);
    if (v < 25) v = 25; else if (v > 100) v = 100;
    g_projCompile.resolution = v;
}
// refresca los numeros mostrados desde g_projCompile (lo llama import_w3d al abrir un .w3d con el bloque guardado)
void W3dGameVolRefUI(){ g_gameVolF = (float)g_projCompile.volume; g_gameResF = (float)g_projCompile.resolution; }
// En los editores web y móviles no está disponible la compilación de juegos.
static bool GameNoCompiler() {
#if defined(__EMSCRIPTEN__) || defined(W3D_SYMBIAN) || defined(__ANDROID__)
    return true;
#else
    return false;
#endif
}
// Compilar juego: exporta + genera + compila EN SEGUNDO PLANO (worker): el editor no
// se congela; el progreso (etapa + %) lo muestra la barra overlay de abajo y el
// resultado llega por notificacion. Si ya hay un build corriendo, CompileGame avisa
// y no dispara otro. Usa el UI activo o el primero de la escena (boton tarjeta Juego).
// La CONFIG entera de la tarjeta (plataforma, modo ventana, orientacion, assets,
// fisica/sonido/debug) vive en g_projCompile (SaveW3D.h): viaja con el
// PROYECTO en el bloque raiz "compilar" del .w3d, se carga al abrir (import_w3d)
// y se escribe al guardar con los valores vigentes. Antes eran statics de aca y
// se reseteaban en cada arranque (el modo ventana elegido se perdia).
// nombres VISIBLES de cada valor (los del JSON son otros: ver W3dCompilar*Str)
static const char* PlatName(int p){ return (p==10)?"Dreamcast":(p==9)?"Nintendo 3DS":(p==8)?"PS Vita":(p==7)?"PSP":
    (p==6)?"Android 2.3":(p==5)?"Symbian .sisx":(p==4)?"Windows .exe":(p==3)?"Android":(p==2)?"WebGL":(p==1)?"Linux AppImage":"Linux .deb"; }
// el backend grafico que se usa con la plataforma elegida (SaveW3D: los que tiene cada una)
static const char* BackendNameGame(){
    return W3dCompileBackendName(g_projCompile.platform, W3dCompileBackendOf(g_projCompile.platform));
}
static const char* VentModeName(int m){ return (m==2)?T("Borderless"):(m==0)?T("Window"):T("Fullscreen"); }
// la ORIENTACION solo afecta a Android (manifest + hint SDL); en desktop/web no aplica.
static const char* OrientationName(int o){ return (o==2)?T("Landscape only"):(o==1)?T("Portrait only"):T("Any orientation"); }
// ASSETS: Sueltos = archivos visibles y editables al lado del binario (modding
// facil). Empaquetados = protegidos, DENTRO del binario, ofuscados (pak.cpp).
static const char* AssetNameMode(int m){ return (m==1)?T("Packed (protected)"):T("Loose (editable)"); }
// UID3 de Symbian del juego: 0 = sin asignar (el boton lo genera). Se muestra en hex.
static const char* UIDName(){
    static char buf[16];
    if (g_projCompile.uid == 0) return T("Generate");
    snprintf(buf, sizeof(buf), "0x%08X", g_projCompile.uid);
    return buf;
}
static UI* UIToCompile(){
    UI* u = (ActiveObj && ActiveObj->getType() == ObjectType::ui) ? (UI*)ActiveObj : NULL;
    if (!u && SceneCollection)
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
            if (SceneCollection->Childrens[i]->getType() == ObjectType::ui)
                { u = (UI*)SceneCollection->Childrens[i]; break; }
    return u;
}
static void ActionCompileGame(){
    extern bool CompileGame(UI*, int, int, int, bool, bool, bool, bool);
    // (un juego 3D no necesita UI: CompileGame decide si hay un juego que compilar)
    CompileGame(UIToCompile(), g_projCompile.platform, g_projCompile.windowMode,
                  g_projCompile.orientation, g_projCompile.usePhysics,
                  g_projCompile.useSound, g_projCompile.debugMode,
                  g_projCompile.assetsMode == 1);
}
// "EMPIEZA CON": la escena o el juego con que arranca el juego compilado. En un juego 3D, una raiz 3D del proyecto
// (escena3dInicial: W3dRootSetInitial); en uno solo 2D, una de sus escenas UI (escenaInicial). Queda en el .w3d
static std::string StartNameGame(){
    if (CompileGameEs3D()) {
        const std::vector<W3dRootRow>& fs = W3dRoots();
        const int i = W3dInitialRootIdx();
        if (i >= 0 && i < (int)fs.size()) return fs[(size_t)i].name;
        return SceneCollection ? SceneCollection->name : std::string();
    }
    if (!W3dInitialScene().empty()) return W3dInitialScene();
    UI* u = UIToCompile();
    return u ? u->name : std::string("-");
}
static PopupMenu* MenuStartGame = NULL;
static std::vector<std::string> gStartNames;   // los del menu abierto (id = indice; 3D o 2D segun el proyecto)
static void ActionPickedStart(int id){
    if (id < 0 || id >= (int)gStartNames.size()) return;
    if (CompileGameEs3D()) W3dRootSetInitial(gStartNames[(size_t)id]);
    else                     W3dSceneSetInitial(gStartNames[(size_t)id]);
    if (PropsActive && PropsActive->propGameStart) PropsActive->propGameStart->button->text = StartNameGame();
    g_redraw = true;
}
static void ActionMenuStart(){
    if (!PropsActive || !PropsActive->propGameStart) return;
    if (!MenuStartGame){ MenuStartGame = new PopupMenu(); MenuStartGame->action = ActionPickedStart; }
    MenuStartGame->Clear();
    MenuStartGame->title = T("Starts with");
    gStartNames.clear();
    if (CompileGameEs3D()) {
        const std::vector<W3dRootRow>& fs = W3dRoots();
        for (size_t i = 0; i < fs.size(); i++) if (W3dRootEs3D(fs[i].type)) gStartNames.push_back(fs[i].name);
        if (gStartNames.empty() && SceneCollection) gStartNames.push_back(SceneCollection->name);
    } else if (SceneCollection) {
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
            if (SceneCollection->Childrens[i]->getType() == ObjectType::ui) gStartNames.push_back(SceneCollection->Childrens[i]->name);
    }
    for (size_t i = 0; i < gStartNames.size(); i++) MenuStartGame->Add(gStartNames[i], (int)i);
    OpenMenuUnderButton(MenuStartGame, PropsActive->propGameStart->button);
}
static PopupMenu* MenuPlat = NULL;
static void ActionPickedPlat(int id){
    g_projCompile.platform = id;   // queda en el .w3d al guardar el proyecto
    if (PropsActive && PropsActive->propGamePlat) PropsActive->propGamePlat->button->text = PlatName(id);
    if (PropsActive && PropsActive->propGameUID) PropsActive->propGameUID->hidden = (id != 5) || GameNoCompiler(); // UID: solo con Symbian
    if (PropsActive && PropsActive->propGameBackend) PropsActive->propGameBackend->button->text = BackendNameGame();
    g_redraw = true;
}
// ---- la pestania STENCIL (edit/Stencil.h): sus desplegables usan los menus de la barra de pintura ----
static void ActionStencilImage() { if (PropsActive && PropsActive->propStencilImg) PaintBarStencilMenuAt(PropsActive->propStencilImg->button); }
static void ActionStencilMix()   { if (PropsActive && PropsActive->propStencilMix) PaintBarMixMenuAt(PropsActive->propStencilMix->button); }
static void ActionStencilReset() { StencilResetTransform(); if (PropsActive) { PropsActive->stencilRotDeg = 0.0f; PropsActive->stencilRotLast = 0.0f; } }
static void ActionStencilRot() {   // los grados de la fila -> el giro (radianes)
    if (!PropsActive) return;
    StencilTransform().rot = PropsActive->stencilRotDeg * (3.14159265f / 180.0f);
    PropsActive->stencilRotLast = StencilTransform().rot;
    g_redraw = true;
}
static void ActionStencilRedraw() { g_redraw = true; }

static void ActionMenuPlat(){
    if (!PropsActive || !PropsActive->propGamePlat) return;
    if (!MenuPlat){ MenuPlat = new PopupMenu(); MenuPlat->action = ActionPickedPlat; }
    MenuPlat->Clear();
    MenuPlat->title = T("Platform");
    MenuPlat->Add("Windows .exe", 4);
    MenuPlat->Add("Symbian .sisx", 5);
    MenuPlat->Add("Linux .deb", 0);
    MenuPlat->Add("Linux AppImage", 1);
    MenuPlat->Add("WebGL", 2);
    MenuPlat->Add("Android", 3);
    MenuPlat->Add("Android 2.3", 6);   // (los telefonos viejos: ARMv6, API 10; ver platform/android-viejo)
    // las consolas, con el kit libre de cada una (platform/<consola>/preparar_<consola>.sh lo deja en ~/<consola>)
    MenuPlat->Add("PSP", 7);
    MenuPlat->Add("PS Vita", 8);
    MenuPlat->Add("Nintendo 3DS", 9);
    MenuPlat->Add("Dreamcast", 10);
    OpenMenuUnderButton(MenuPlat, PropsActive->propGamePlat->button);
}
// desplegable "Backend grafico": los que tiene la plataforma elegida (la PC y Symbian: el fijo o el de shaders; las
// demas, el suyo). Queda en el .w3d al guardar
static PopupMenu* MenuBackendGame = NULL;
static void ActionBackendPickedGame(int id){
    if (W3dCompileBackends(g_projCompile.platform) > 1) g_projCompile.backend = id;
    if (PropsActive && PropsActive->propGameBackend) PropsActive->propGameBackend->button->text = BackendNameGame();
    g_redraw = true;
}
static void ActionMenuBackendGame(){
    if (!PropsActive || !PropsActive->propGameBackend) return;
    if (!MenuBackendGame){ MenuBackendGame = new PopupMenu(); MenuBackendGame->action = ActionBackendPickedGame; }
    MenuBackendGame->Clear();
    MenuBackendGame->title = T("Graphics backend");
    const int p = g_projCompile.platform;
    for (int b = 0; b < W3dCompileBackends(p); b++) MenuBackendGame->Add(W3dCompileBackendName(p, b), b);
    OpenMenuUnderButton(MenuBackendGame, PropsActive->propGameBackend->button);
}
// GENERAR un UID3 random para el JUEGO (app propia de Symbian: no pisa el editor). Rango
// self-signed 0xE0000000-0xEFFFFFFF. Queda en el .w3d (bloque "compilar") al guardar.
static void ActionGenerateUID(){
    static bool seeded = false;
    if (!seeded){ srand((unsigned)time(NULL)); seeded = true; }
    unsigned r = ((unsigned)rand() << 17) ^ ((unsigned)rand() << 6) ^ (unsigned)rand();
    g_projCompile.uid = 0xE0000000u | (r & 0x0FFFFFFFu);
    if (PropsActive && PropsActive->propGameUID) PropsActive->propGameUID->button->text = UIDName();
    Notify(T("Game UID generated (saved with the project)"), false);
    g_redraw = true;
}
// desplegable "Modo ventana": como arranca la ventana del juego COMPILADO
static PopupMenu* MenuVentMode = NULL;
static void ActionPickedVentMode(int id){
    g_projCompile.windowMode = id;   // queda en el .w3d al guardar el proyecto
    if (PropsActive && PropsActive->propGameVentMode) PropsActive->propGameVentMode->button->text = VentModeName(id);
    g_redraw = true;
}
static void ActionMenuVentMode(){
    if (!PropsActive || !PropsActive->propGameVentMode) return;
    if (!MenuVentMode){ MenuVentMode = new PopupMenu(); MenuVentMode->action = ActionPickedVentMode; }
    MenuVentMode->Clear();
    MenuVentMode->title = T("Window mode");
    MenuVentMode->Add(T("Window"), 0);
    MenuVentMode->Add(T("Fullscreen"), 1);
    MenuVentMode->Add(T("Borderless"), 2);
    OpenMenuUnderButton(MenuVentMode, PropsActive->propGameVentMode->button);
}
// desplegable "Orientacion": a que orientacion queda clavado el juego COMPILADO.
// En Android va al manifest (screenOrientation) + hint SDL; desktop/web no aplica.
// (MenuOrientGame: "MenuOrient" a secas ya existe, es el Orient del transform 3D)
static PopupMenu* MenuOrientGame = NULL;
static void ActionPickedOrient(int id){
    g_projCompile.orientation = id;   // queda en el .w3d al guardar el proyecto
    if (PropsActive && PropsActive->propGameOrient) PropsActive->propGameOrient->button->text = OrientationName(id);
    g_redraw = true;
}
static void ActionMenuOrient(){
    if (!PropsActive || !PropsActive->propGameOrient) return;
    if (!MenuOrientGame){ MenuOrientGame = new PopupMenu(); MenuOrientGame->action = ActionPickedOrient; }
    MenuOrientGame->Clear();
    MenuOrientGame->title = T("Orientation");
    MenuOrientGame->Add(T("Any orientation"), 0);
    MenuOrientGame->Add(T("Portrait only"), 1);
    MenuOrientGame->Add(T("Landscape only"), 2);
    OpenMenuUnderButton(MenuOrientGame, PropsActive->propGameOrient->button);
}
// desplegable "Assets": como viajan los archivos del juego COMPILADO (sueltos y
// editables como siempre, o empaquetados/ofuscados dentro del binario)
static PopupMenu* MenuAssetsGame = NULL;
static void ActionPickedAssets(int id){
    g_projCompile.assetsMode = id;   // queda en el .w3d al guardar el proyecto
    if (PropsActive && PropsActive->propGameAssets) PropsActive->propGameAssets->button->text = AssetNameMode(id);
    g_redraw = true;
}
static void ActionMenuAssets(){
    if (!PropsActive || !PropsActive->propGameAssets) return;
    if (!MenuAssetsGame){ MenuAssetsGame = new PopupMenu(); MenuAssetsGame->action = ActionPickedAssets; }
    MenuAssetsGame->Clear();
    MenuAssetsGame->title = T("Assets");
    MenuAssetsGame->Add(T("Loose (editable)"), 0);
    MenuAssetsGame->Add(T("Packed (protected)"), 1);
    OpenMenuUnderButton(MenuAssetsGame, PropsActive->propGameAssets->button);
}
// ICONO del juego: un PNG con alpha en su MAXIMA definicion; Compilar juego genera
// de ahi los tamanos chicos (hicolor del .deb, mipmaps del APK, icono de ventana).
// Se persiste en el .w3d como ruta EXTERNA relativa (g_projIcon, ver SaveW3D.h).
static std::string IconNameGame(){
    if (g_projIcon.empty()) return T("(none)");
    size_t s = g_projIcon.find_last_of("/\\");
    return (s == std::string::npos) ? g_projIcon : g_projIcon.substr(s + 1);
}
static void ActionPickedIcon(const std::string& pickedPath){
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    std::string r = path;
    // relativa al .w3d si el archivo cae bajo su carpeta (asi el proyecto viaja entero)
    if (!w3dPath.empty()){
        size_t s = w3dPath.find_last_of("/\\");
        std::string dir = (s == std::string::npos) ? std::string() : w3dPath.substr(0, s + 1);
        if (!dir.empty() && r.size() > dir.size() && r.compare(0, dir.size(), dir) == 0)
            r = r.substr(dir.size());
    }
    g_projIcon = r;
    if (PropsActive && PropsActive->propGameIcon)
        PropsActive->propGameIcon->button->text = IconNameGame();
    g_redraw = true;
}
static void ActionMenuIcon(){
    OpenFileBrowser(T("Game icon"), T("Open"), ".png", ActionPickedIcon);
}
static void ActionUIExport(){
    if (!UIActiveProps()) return;
    OpenFileBrowser(T("Export UI to..."), T("Use this file"), ".w3dui", UIExportPickedFolder, true);
}

static void ActionUIRotate(){   // el ancho se vuelve el alto y viceversa
    UI* u = UIActiveProps(); if (!u) return;
    u->Rotate();
    g_redraw = true;
}

// ============================ POSICION RELATIVA / ABSOLUTA ============================
// por defecto la posicion X/Y se muestra RELATIVA al tamano de la UI (1.0 = todo el ancho,
// 0.5 = la mitad); el checkbox "Pixels" la pasa a pixeles absolutos. Los campos editan un
// PROXY que se sincroniza por frame y el onChange escribe de vuelta en pos.
static bool  g_pos2dAbs = false;
static float g_pos2dX = 0.0f, g_pos2dY = 0.0f;
static void ActionPos2DEdited(){
    Object* o = ActiveElem2D(); if (!o) return;
    // la posicion GUARDADA es RELATIVA (el numero que no se toca); el modo px es la
    // vista "final": lo tipeado en px se convierte de vuelta a relativo
    float vw, vh; UI2D_CanvasSize(&vw, &vh);
    o->pos.x = g_pos2dAbs ? (vw > 0.0f ? g_pos2dX / vw : 0.0f) : g_pos2dX;
    o->pos.y = g_pos2dAbs ? (vh > 0.0f ? g_pos2dY / vh : 0.0f) : g_pos2dY;
    g_redraw = true;
}
static void ActionPos2DAbsToggle(){ g_redraw = true; }   // el sync por frame rehace el proxy

// ============================ TIPO DEL TEXTO ============================
static const char* T2dTypeName(int t){
    return t == 1 ? T("Number") : (t == 2 ? T("Float") : T("String"));
}
static PopupMenu* MenuT2dType = NULL;
static void ActionT2dPickedType(int id){
    Text2D* t = T2dActive(); if (!t) return;
    t->type = id;
    if (PropsActive && PropsActive->propT2dType) PropsActive->propT2dType->button->text = T2dTypeName(id);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: Decimales aparece solo en float
    g_redraw = true;
}
static void ActionMenuT2dType(){
    if (!PropsActive || !T2dActive()) return;
    if (!MenuT2dType){ MenuT2dType = new PopupMenu(); MenuT2dType->action = ActionT2dPickedType; }
    MenuT2dType->Clear();
    MenuT2dType->title = T("Type");
    MenuT2dType->Add(T("String"), 0);   // tal cual se escribe
    MenuT2dType->Add(T("Number"), 1);   // entero
    MenuT2dType->Add(T("Float"), 2);    // con decimales configurables
    OpenMenuUnderButton(MenuT2dType, PropsActive->propT2dType->button);
}

// ============================ LINEAS DEL TEXTO ============================
static const char* T2dLineName(int l){
    return l == 1 ? T("By words") : (l == 2 ? T("Anywhere") : T("Single line"));
}
static PopupMenu* MenuT2dLines = NULL;
static void ActionT2dPickedLines(int id){
    Text2D* t = T2dActive(); if (!t) return;
    t->lines = id;
    if (PropsActive && PropsActive->propT2dLines) PropsActive->propT2dLines->button->text = T2dLineName(id);
    g_redraw = true;
}
static void ActionMenuT2dLines(){
    if (!PropsActive || !T2dActive()) return;
    if (!MenuT2dLines){ MenuT2dLines = new PopupMenu(); MenuT2dLines->action = ActionT2dPickedLines; }
    MenuT2dLines->Clear();
    MenuT2dLines->title = T("Lines");
    MenuT2dLines->Add(T("Single line"), 0);            // todo junto, sin saltos
    MenuT2dLines->Add(T("By words"), 1);         // salta en los espacios (como css)
    MenuT2dLines->Add(T("Anywhere"), 2);   // salta donde haga falta
    OpenMenuUnderButton(MenuT2dLines, PropsActive->propT2dLines->button);
}

// ============================ RECTANGULO 2D ============================
static Rect2D* Rect2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::rect2d) ? (Rect2D*)ActiveObj : NULL;
}
// ============================ LAYOUT DE LOS HIJOS ============================
static const char* ChildrenNameLayout(int l){
    return l == 1 ? T("Rows") : (l == 2 ? T("Columns") : T("Freely"));
}
static int* ChildrenLayoutOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->layoutChildren;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->layoutChildren;
    return NULL;
}
static float* ChildrenGapOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->gap;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->gap;
    return NULL;
}
static bool* ChildrenClipXOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->cropsX;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->cropsX;
    return NULL;
}
static bool* ChildrenClipYOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->cropsY;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->cropsY;
    return NULL;
}
static bool* ChildrenScrollOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->withScroll;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->withScroll;
    return NULL;
}
static float* ChildrenScrollXOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->scrollX;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->scrollX;
    return NULL;
}
static float* ChildrenScrollYOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->scrollY;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->scrollY;
    return NULL;
}
static bool* ChildrenPadGapPxOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->padGapPx;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->padGapPx;
    return NULL;
}
static void ActionChildrenRefresh(){
    if (PropsActive) PropsActive->target = NULL;   // re-bind: filas visibles cambian
    g_redraw = true;
}
// ============ UNIDAD del tamano (sizeMode): fraccion / pixeles / escalado ============
static const char* ModeNameSize(int m){
    return m == TAM2D_FRACTION ? T("Fraction")
         : (m == TAM2D_SCALED ? T("Scaled") : T("Pixels"));
}
// el desplegable de Unidad de la tarjeta del tipo ACTIVO (imagen/rect/cont/slice9/video)
static PropButton* PropActiveUnit(){
    if (!PropsActive || !ActiveObj) return NULL;
    ObjectType t = ActiveObj->getType();
    if (t == ObjectType::button2d) return PropsActive->rowsBtn.unit;
    if (t == ObjectType::image2d) return PropsActive->rowsImg.unit;
    if (t == ObjectType::rect2d)   return PropsActive->rowsRect.unit;
    if (t == ObjectType::cont2d)   return PropsActive->rowsCont.unit;
    if (t == ObjectType::slice9)   return PropsActive->rowsS9.unit;
    if (t == ObjectType::video2d)  return PropsActive->rowsVid.unit;
    return NULL;
}
static PopupMenu* MenuSizeMode = NULL;
static void ActionPickedModeSize(int id){
    if (!ActiveObj || !UI2D_IsElement2D(ActiveObj)) return;
    ((Element2D*)ActiveObj)->sizeMode = id;
    if (PropsActive) PropsActive->target = NULL;   // re-bind: unidades y rangos cambian
    g_redraw = true;
}
static void ActionMenuSizeMode(){
    PropButton* pb = PropActiveUnit();
    if (!pb || !UI2D_IsElement2D(ActiveObj)) return;
    if (!MenuSizeMode){ MenuSizeMode = new PopupMenu(); MenuSizeMode->action = ActionPickedModeSize; }
    MenuSizeMode->Clear();
    MenuSizeMode->title = T("Unit");
    MenuSizeMode->Add(T("Fraction"), TAM2D_FRACTION);   // fraccion del rect del padre
    MenuSizeMode->Add(T("Pixels"), TAM2D_PX);          // px del lienzo, tal cual
    MenuSizeMode->Add(T("Scaled"), TAM2D_SCALED);   // px x escala de pantalla (tipo dpi)
    OpenMenuUnderButton(MenuSizeMode, pb->button);
}
// ajusta unidad/rango/pasos de una fila Width/Height segun la unidad (sizeMode)
static void FitRowSize(PropFloat* f, int mode){
    if (!f) return;
    bool px = (mode != TAM2D_FRACTION);   // pixeles y escalado editan en px
    f->unit = (mode == TAM2D_PX) ? "px" : (mode == TAM2D_SCALED ? "esc" : "");
    f->SetRange(px ? 1.0f : 0.005f, px ? 8192.0f : 8.0f);
    f->fineStep  = px ? 1.0f  : 0.005f;
    f->thickStep = px ? 10.0f : 0.05f;
    f->dragStep  = px ? 1.0f  : 0.002f;
}
static void ActionChildrenPxToggle(){
    if (PropsActive) PropsActive->target = NULL;   // re-bind: unidades y rangos cambian
    g_redraw = true;
}
static const char* ChildrenFitName(int a){ return a == 1 ? T("Minimum") : T("Stretch"); }
static const char* ChildrenAlignName(int a){
    return a == 1 ? T("Center") : (a == 2 ? T("End") : T("Start"));
}
static int* ChildrenFitOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->layoutFit;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->layoutFit;
    return NULL;
}
static int* ChildrenAlignOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->layoutAlign;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->layoutAlign;
    return NULL;
}
static PopupMenu* MenuChildrenFit = NULL;
static void ActionChildrenPickedFit(int id){
    int* a = ChildrenFitOf(ActiveObj); if (!a) return;
    *a = id;
    if (PropsActive && PropsActive->propChildrenFit)
        PropsActive->propChildrenFit->button->text = ChildrenFitName(id);
    if (PropsActive) PropsActive->target = NULL;
    g_redraw = true;
}
static void ActionMenuChildrenFit(){
    if (!PropsActive || !ChildrenFitOf(ActiveObj)) return;
    if (!MenuChildrenFit){ MenuChildrenFit = new PopupMenu(); MenuChildrenFit->action = ActionChildrenPickedFit; }
    MenuChildrenFit->Clear();
    MenuChildrenFit->title = T("Fit");
    MenuChildrenFit->Add(T("Stretch"), 0);   // se reparten el 100% por peso
    MenuChildrenFit->Add(T("Minimum"), 1);    // cada uno su tamano; Expandir absorbe el resto
    OpenMenuUnderButton(MenuChildrenFit, PropsActive->propChildrenFit->button);
}
static PopupMenu* MenuChildrenAlign = NULL;
static void ActionChildrenPickedAlign(int id){
    int* a = ChildrenAlignOf(ActiveObj); if (!a) return;
    *a = id;
    if (PropsActive && PropsActive->propChildrenAlign)
        PropsActive->propChildrenAlign->button->text = ChildrenAlignName(id);
    g_redraw = true;
}
static void ActionMenuChildrenAlign(){
    if (!PropsActive || !ChildrenAlignOf(ActiveObj)) return;
    if (!MenuChildrenAlign){ MenuChildrenAlign = new PopupMenu(); MenuChildrenAlign->action = ActionChildrenPickedAlign; }
    MenuChildrenAlign->Clear();
    MenuChildrenAlign->title = T("Align");
    MenuChildrenAlign->Add(T("Start"), 0);
    MenuChildrenAlign->Add(T("Center"), 1);
    MenuChildrenAlign->Add(T("End"), 2);
    OpenMenuUnderButton(MenuChildrenAlign, PropsActive->propChildrenAlign->button);
}
// DISTRIBUCION del eje principal (estilo css). Solo aplica con ajuste MINIMO: con
// ESTIRAR los hijos ocupan el 100% y no hay sobrante que repartir (el desplegable
// ni se muestra). Con un modo distinto de Gap el align y los Expandir no aplican.
static const char* ChildrenDistribName(int d){
    return d == 1 ? "Space-between" : (d == 2 ? "Space-around"
         : (d == 3 ? "Space-evenly" : T("Gap")));
}
static int* ChildrenDistribOf(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::ui) return &((UI*)o)->distribution;
    if (UI2D_IsElement2D(o))           return &((Element2D*)o)->distribution;
    return NULL;
}
static PopupMenu* MenuChildrenDistrib = NULL;
static void ActionChildrenPickedDistrib(int id){
    int* d = ChildrenDistribOf(ActiveObj); if (!d) return;
    *d = id;
    if (PropsActive && PropsActive->propChildrenDistrib)
        PropsActive->propChildrenDistrib->button->text = ChildrenDistribName(id);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: el align aparece/desaparece
    g_redraw = true;
}
static void ActionMenuChildrenDistrib(){
    if (!PropsActive || !ChildrenDistribOf(ActiveObj)) return;
    if (!MenuChildrenDistrib){ MenuChildrenDistrib = new PopupMenu(); MenuChildrenDistrib->action = ActionChildrenPickedDistrib; }
    MenuChildrenDistrib->Clear();
    MenuChildrenDistrib->title = T("Distribution");
    MenuChildrenDistrib->Add(T("Gap"), 0);             // clasico: gap fijo + align
    MenuChildrenDistrib->Add("Space-between", 1);   // extremos pegados
    MenuChildrenDistrib->Add("Space-around", 2);    // media unidad en los extremos
    MenuChildrenDistrib->Add("Space-evenly", 3);    // unidades iguales
    OpenMenuUnderButton(MenuChildrenDistrib, PropsActive->propChildrenDistrib->button);
}

// fila COMPACTA de la paleta: NOMBRE EDITABLE a la izquierda (se clickea y se tipea,
// como el campo Name), el swatch de color, y un BOTON cuadrado con la X para borrar
// pegado al borde DERECHO. Las zonas las resuelve el click handler de Color.
class PropColorPal : public PropColor {
public:
    int idx;
    TextField field;        // el nombre se edita inline (g_activeTextField al clickear)
    std::string* palName;   // apunta al nombre en la paleta (estable: colores con reserve)
    PropColorPal(const std::string& nameStart, int i) : PropColor(nameStart), idx(i) {
        palName = NULL; field.SetText(nameStart);
    }
    int PaletteIdx() const W3D_OVERRIDE { return idx; }
    void RenderPropertiBox(Card* box) W3D_OVERRIDE {
        if (!value) return;
        int cb = box->width;
        float dxS = (float)(width - PropColLabel - cb * 2 - gapGS - bordersGS);
        float dxX = (float)(width - PropColLabel - cb - bordersGS);
        w3dEngine::Translatef(dxS, 0, 0);
        box->Render(false);                 // el swatch (el group ya seteo su color)
        w3dEngine::Translatef(dxX - dxS, 0, 0);
        SetColorID(ColorID::gray);          // el boton X: card gris como los botones...
        box->Render(false);
        SetColorID(ColorID::grayLine);     // ...con borde propio SIEMPRE visible
        box->RenderBorder(false);
        w3dEngine::Translatef(-dxX, RowHeightGS + gapGS, 0);
    }
    void RenderPropertiBoxBorder(Card* box) W3D_OVERRIDE {
        if (!value) return;
        int cb = box->width;
        float dxS = (float)(width - PropColLabel - cb * 2 - gapGS - bordersGS);
        float dxX = (float)(width - PropColLabel - cb - bordersGS);
        w3dEngine::Translatef(dxS, -RowHeightGS - gapGS, 0);
        box->RenderBorder(false);
        w3dEngine::Translatef(dxX - dxS, 0, 0);
        box->RenderBorder(false);
        w3dEngine::Translatef(-dxX, RowHeightGS + gapGS, 0);
    }
    void RenderPropertiValue(Card* propertiBox) W3D_OVERRIDE {
        if (!value) return;
        int cb = RowHeightGS + GlobalScale * 2;
        bool focus = TextFieldLive(&field);   // (un Esc re-escribe el nombre de antes)
        if (focus && palName) *palName = field.text;   // lo tipeado pisa el nombre EN VIVO
        // el nombre arranca en el borde IZQUIERDO de la fila (no en la col de valores)
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((float)(bordersGS - PropColLabel), 0, 0);
        int wName = width - cb * 2 - gapGS * 2 - bordersGS * 2;
        if (focus) RenderTextField(field, g_activeTextField == &field, textAlign::left, wName);
        else RenderBitmapText(palName ? *palName : field.text, textAlign::left, wName);
        w3dEngine::PopMatrix();
        // la X centrada sobre su boton
        float dxX = (float)(width - PropColLabel - cb - bordersGS);
        w3dEngine::PushMatrix();
        w3dEngine::Translatef(dxX, 0, 0);
        RenderBitmapText("x", textAlign::center, cb);
        w3dEngine::PopMatrix();
        w3dEngine::Translatef(0, RowHeightGS + gapGS, 0);
    }
    void RenderPropertiLabel(Card* propertiBox) W3D_OVERRIDE {
        if (value) w3dEngine::Translatef(0, RowHeightGS + gapGS, 0);
    }
};

// ============================ VIDEO 2D ============================
static Video2D* Vid2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::video2d) ? (Video2D*)ActiveObj : NULL;
}
static PopupMenu* MenuVidMode = NULL;
static void ActionVidPickedMode(int id){
    Video2D* v = Vid2dActive(); if (!v) return;
    v->mode = id;
    if (PropsActive && PropsActive->propVidMode) PropsActive->propVidMode->button->text = ImgModeName(id);
    g_redraw = true;
}
static void ActionMenuVidMode(){
    if (!PropsActive || !Vid2dActive()) return;
    if (!MenuVidMode){ MenuVidMode = new PopupMenu(); MenuVidMode->action = ActionVidPickedMode; }
    MenuVidMode->Clear();
    MenuVidMode->title = T("Mode");
    MenuVidMode->Add(T("Stretch"), 0);
    MenuVidMode->Add(T("Contain"), 1);
    MenuVidMode->Add(T("Cover"), 2);
    OpenMenuUnderButton(MenuVidMode, PropsActive->propVidMode->button);
}
static Video2D* videoPickerTarget = NULL;
static unsigned videoPickerSerial = 0;

struct VideoSourceChange {
    Video2D* video;
    std::string path;
    float width, height;
};
static void SwapVideoSource(void* data) {
    VideoSourceChange& change = *static_cast<VideoSourceChange*>(data);
    if (!change.video) return;
    change.video->video.swap(change.path);
    std::swap(change.video->width, change.width);
    std::swap(change.video->height, change.height);
    W3dStripFileChanged(change.video);
    PropsLayoutDirty();
    g_redraw = true;
}
static void UnlinkVideoSource(void* data, Object* object) {
    VideoSourceChange& change = *static_cast<VideoSourceChange*>(data);
    if (change.video == object) change.video = NULL;
}
static void FreeVideoSource(void* data) { delete static_cast<VideoSourceChange*>(data); }

static void VidPickedFile(const std::string& path){
    if (!W3dObjectLive(videoPickerTarget) || videoPickerTarget->serial != videoPickerSerial) return;
    Video2D* video = videoPickerTarget;
    if (path == video->video) return;
    const W3dStripMediaInfo& info = W3dStripMediaProbe(path);
    if (info.width <= 0 || info.height <= 0) { Notify(T("Cannot decode video strip"), true); return; }
    VideoSourceChange* undo = new VideoSourceChange();
    undo->video = video; undo->path = path; undo->width = video->width; undo->height = video->height;
    if (!W3dStripOf(video) && video->sizeMode != TAM2D_FRACTION) {
        undo->width = (float)info.width;
        undo->height = (float)info.height;
    }
    SwapVideoSource(undo);
    UndoExternal callbacks;
    callbacks.apply = SwapVideoSource; callbacks.unlink = UnlinkVideoSource; callbacks.free = FreeVideoSource;
    UndoPushExternal(callbacks, undo);
}
static void ActionVidFile(){
    videoPickerTarget = Vid2dActive();
    if (!PropsActive || !videoPickerTarget) return;
    videoPickerSerial = videoPickerTarget->serial;
    const Button* button = PropsActive->propVidFile->button;
    OpenVideoPicker(button->sx, button->sy + button->height, videoPickerTarget->video, VidPickedFile);
}

// ============================ SCRIPT ============================
#include "script/W3dScript.h"
#include "script/W3dEditorScript.h"
#include "ViewPorts/Notifications.h"   // el progreso de Compilar juego
// las propiedades expuestas por CADA script del objeto activo (una tarjeta por script)
typedef std::vector<std::vector<W3dScriptProp> > ScriptSchema;
static std::map<Properties*, ScriptSchema> gScriptSchemas;
static int g_scriptCardSel = -1;    // la tarjeta cuyo menu esta abierto
static int g_scriptPropSel = -1;    // la propiedad elegida en esa tarjeta
static int g_scriptChangeIdx = -1;  // el file browser cambia ESTE script (-1 = agrega)
static std::vector<std::string> gScriptObjNames;
static PopupMenu* MenuScriptRef = NULL;

static void ScriptRefresh(){
    if (PropsActive) { PropsActive->target = NULL; PropsActive->scriptSignature = -1; }
    g_redraw = true;
}
void PropsScriptsRefresh(){ ScriptRefresh(); }   // (SimStop: los scripts vuelven a como estaban antes del Play)
// el file browser eligio un .lua: agregarlo o cambiar el del script elegido
static void PickedScript(const std::string& pickedPath) {
    if (!ActiveObj) return;
    // lo GENERADO por una instancia de prefab: sus scripts son los del prefab (uno agregado o cambiado no se
    // guarda y corria los valores de los demas al guardar sus overrides). Se edita el prefab
    if (W3dPrefabIsGeneratedNotice(ActiveObj, true)) { g_scriptChangeIdx = -1; return; }
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    if (!ActiveObj->scriptData) ActiveObj->scriptData = new W3dScriptData();
    W3dScriptIdentifySlots(ActiveObj);
    W3dScriptData& data = *ActiveObj->scriptData;
    int slot = g_scriptChangeIdx;
    if (slot < 0 || slot >= (int)data.scripts.size()) {
        slot = (int)data.scripts.size();
        data.scripts.push_back(W3dScriptEntry());
    }
    W3dScriptEntry& entry = data.scripts[slot];
    if (entry.path != path) {
        int next = 0;
        for (size_t i = 0; i < data.scripts.size(); ++i)
            if (data.scripts[i].path == path) next = (std::max)(next, data.scripts[i].attachment + 1);
        for (size_t i = 0; i < data.channels.size(); ++i)
            if (data.channels[i].file == path && !data.channels[i].inherited)
                next = (std::max)(next, data.channels[i].attachment + 1);
        entry.path = path;
        entry.attachment = next;
    }
    g_scriptChangeIdx = -1;
    { extern void SimScriptsChanged(Object*); SimScriptsChanged(ActiveObj); }
    ScriptRefresh();
}
// ANIADIR un script: un MENU bajo el boton con los scripts del PROYECTO (los de adentro del .w3d y los que ya usa la
// escena: IDECollectScripts, la misma lista que el selector del IDE, solo los .lua) y al final "Cargar .lua...": el
// explorador del disco, para un script de AFUERA (escrito en otro IDE o guardado fuera del .w3d). Antes Aniadir abria
// directo el explorador, y un script guardado ADENTRO del .w3d no se le podia poner a ningun objeto (2026-11-11).
static PopupMenu* MenuScriptAdd = NULL;
static std::vector<std::string> gScriptAddPaths;
static const int kScriptLoadLua = 100000;
static void ActionScriptAddPicked(int id) {
    if (!ActiveObj) return;
    g_scriptChangeIdx = -1;
    if (id == kScriptLoadLua) { OpenFileBrowser(T("Load script"), T("Open"), ".lua .luac", PickedScript); return; }
    if (id < 0 || id >= (int)gScriptAddPaths.size()) return;
    PickedScript(gScriptAddPaths[(size_t)id]);   // (una entrada de adentro queda tal cual: W3dImportAsset)
}
static void ActionScriptAdd() {
    if (!ActiveObj) return;
    if (W3dPrefabIsGeneratedNotice(ActiveObj, true)) return;
    if (!PropsActive || !PropsActive->propRowScript || PropsActive->propRowScript->buttons.empty()) return;
    if (!MenuScriptAdd) { MenuScriptAdd = new PopupMenu(); MenuScriptAdd->action = ActionScriptAddPicked; }
    MenuScriptAdd->Clear();
    MenuScriptAdd->title = T("Add");
    extern void IDECollectScripts(std::vector<std::string>* paths); extern std::string IDEScriptName(const std::string& path);
    std::vector<std::string> all;
    IDECollectScripts(&all);
    gScriptAddPaths.clear();
    for (size_t i = 0; i < all.size(); i++) {
        const std::string& r = all[i];
        if (r.size() >= 4 && r.compare(r.size() - 4, 4, ".lua") == 0) gScriptAddPaths.push_back(r);
    }
    if (gScriptAddPaths.empty()) MenuScriptAdd->Add(T("(no .lua scripts)"), -1);
    for (size_t i = 0; i < gScriptAddPaths.size(); i++)
        MenuScriptAdd->Add(IDEScriptName(gScriptAddPaths[i]), (int)i, (int)IconType::archive);
    MenuScriptAdd->Add(T("Load .lua..."), kScriptLoadLua, (int)IconType::folder);
    OpenMenuUnderButton(MenuScriptAdd, PropsActive->propRowScript->buttons[0]);
}
void _ScriptAddFwd(){ ActionScriptAdd(); }   // (el harness: el mismo boton)
// el script SELECCIONADO en la lista de la tarjeta Control (-1 = ninguno)
static int ActiveScriptIdx() {
    if (!ActiveObj || !ActiveObj->scriptData) return -1;
    int n = (int)ActiveObj->scriptData->scripts.size();
    if (n == 0) return -1;
    int a = ActiveObj->scriptData->active;
    if (a < 0) a = 0; if (a >= n) a = n - 1;
    ActiveObj->scriptData->active = a;
    return a;
}
// guarda el valor elegido para una propiedad de UN script
static void ScriptAssign(int slot, const W3dScriptProp& p, const std::string& value) {
    Object* host = W3dScriptPanelHost(ActiveObj);
    if (!host || !host->scriptData || slot < 0 || slot >= (int)host->scriptData->scripts.size()) return;
    const int type = p.type == 0 ? ScriptObject : p.type == 1 ? ScriptOption : p.subtype;
    const int id = W3dScriptBindChannel(ActiveObj, host, slot, p);
    if (id < 0) return;
    W3dScriptChannel& channel = ActiveObj->scriptData->channels[id];
    if (!SimActive() && channel.keyed && W3dKeyframeState && W3dKeyframeState(AnimScript, id)) {
        channel.preview = value;
        channel.previewing = true;
        W3dEditorScriptsTick(SceneCollection,CurrentFrame,g_animCurvesGen);
        return;
    }
    W3dScriptEntry& e = host->scriptData->scripts[slot];
    size_t i = 0;
    while (i < e.refs.size() && e.refs[i].first != p.name) ++i;
    if (i == e.refs.size()) e.refs.push_back(std::make_pair(p.name, value));
    else e.refs[i].second = value;
    channel.previewing = false;
    W3dScriptEditValue(host, slot, p.name, type, value);
    if (!SimActive()) W3dEditorScriptsTick(SceneCollection,CurrentFrame,g_animCurvesGen);
}
static std::string ScriptDisplayValue(Object* host, int slot, const W3dScriptProp& p) {
    std::string live;
    if (SimActive() && W3dScriptLiveValue(host, slot, p.name, live)) return live;
    const W3dScriptEntry& e = host->scriptData->scripts[slot];
    if (ActiveObj && ActiveObj->scriptData) {
        const std::vector<W3dScriptChannel>& channels = ActiveObj->scriptData->channels;
        for (size_t i = 0; i < channels.size(); ++i)
            if (channels[i].previewing && channels[i].file == e.path && channels[i].attachment == e.attachment && channels[i].name == p.name
                && channels[i].inherited == (ActiveObj != host)) return channels[i].preview;
    }
    for (size_t i = 0; i < e.refs.size(); ++i)
        if (e.refs[i].first == p.name) return e.refs[i].second;
    return p.type == 1 && !p.options.empty() ? p.options[0] : p.defaultValue;
}
// ---- propiedades de VALOR (tipo 2: numero / bool / texto) -------------------
// Cada fila tiene su editor nativo (PropFloat/PropBool/PropText) apuntando a un
// buffer PROPIO de esta lista; el commit escribe el string por instancia en
// W3dScriptEntry.refs (el MISMO canal donde viajan las refs) via ScriptAssign.
// Las filas viven exactamente lo que las tarjetas: se reconstruyen juntas.
struct ScriptValRow {
    int index;
    PropButton* button;
    int card;           // que tarjeta de script (indice en scriptData->scripts)
    PropFloat* pf;      // subtipo 0 (numero); NULL si no
    PropBool*  pb;      // subtipo 1 (bool)
    PropText*  pt;      // subtipo 2 (texto)
    float f; bool b;    // los buffers estables que edita el widget
    std::string last;   // lo ULTIMO escrito/leido (si el widget difiere, hay que guardar)
    ScriptValRow() : index(0), button(NULL), card(-1), pf(NULL), pb(NULL), pt(NULL), f(0.0f), b(false) {}
};
static std::map<Properties*, std::vector<ScriptValRow*> > gScriptRows;
static std::string ScriptValFmtFloat(float v) {
    char buf[48]; snprintf(buf, sizeof buf, "%.9g", (double)v); return buf;
}
static void ScriptSyncRows(Properties* panel, int card) {
    if (!panel || !ActiveObj || panel->target != ActiveObj) return;
    Object* host = W3dScriptPanelHost(ActiveObj);
    if (!host || !host->scriptData) return;
    ScriptSchema& schemas = gScriptSchemas[panel];
    std::vector<ScriptValRow*>& rows = gScriptRows[panel];
    for (size_t i = 0; i < rows.size(); ++i) {
        ScriptValRow* r = rows[i];
        if (r->card != card || card >= (int)schemas.size() || card >= (int)host->scriptData->scripts.size()) continue;
        const W3dScriptProp& p = schemas[card][r->index];
        if (r->button) {
            const std::string v = ScriptDisplayValue(host, card, p);
            r->button->button->text = v.empty() ? "-" : v;
            continue;
        }
        std::string edited = r->pf ? ScriptValFmtFloat(r->f) : r->pb ? (r->b ? "true" : "false") : r->pt->field.text;
        if (edited != r->last) {
            ScriptAssign(card, p, edited);
            r->last = edited;
            g_redraw = true;
            continue;
        }
        if ((r->pt && g_activeTextField == &r->pt->field) || (r->pf && g_propFloatEditing == r->pf)) continue;
        const std::string v = ScriptDisplayValue(host, card, p);
        if (r->pf) { r->f = (float)atof(v.c_str()); r->last = ScriptValFmtFloat(r->f); }
        else if (r->pb) { r->b = v == "true" || v == "1"; r->last = r->b ? "true" : "false"; }
        else if (v != r->last) { r->pt->field.SetText(v); r->last = v; }
    }
}
static void ScriptValsSync() {
    Object* host = W3dScriptPanelHost(ActiveObj);
    if (host && host->scriptData) ScriptSyncRows(PropsActive, host->scriptData->active);
}
static void ScriptValsClear(Properties* panel) {
    std::vector<ScriptValRow*>& rows = gScriptRows[panel];
    for (size_t i = 0; i < rows.size(); ++i) delete rows[i];
    gScriptRows.erase(panel);
    gScriptSchemas.erase(panel);
}
static void CollectNames(Object* o, std::vector<std::string>* v) {
    if (!o) return;
    if (o != SceneCollection) v->push_back(o->name);
    for (size_t i = 0; i < o->Childrens.size(); i++) CollectNames(o->Childrens[i], v);
}
static void ActionPickedScriptRef(int id) {
    ScriptSchema& gScriptPropsMulti = gScriptSchemas[PropsActive];
    if (g_scriptCardSel < 0 || g_scriptCardSel >= (int)gScriptPropsMulti.size()) return;
    std::vector<W3dScriptProp>& props = gScriptPropsMulti[g_scriptCardSel];
    if (g_scriptPropSel < 0 || g_scriptPropSel >= (int)props.size()) return;
    W3dScriptProp& p = props[g_scriptPropSel];
    std::string value;
    if (p.type == 1) { if (id >= 0 && id < (int)p.options.size()) value = p.options[id]; }
    else             { if (id >= 0 && id < (int)gScriptObjNames.size()) value = gScriptObjNames[id]; }
    if (!value.empty()) ScriptAssign(g_scriptCardSel, p, value);
    ScriptRefresh();
}
// QUITAR un script de un objeto (la ultima fila de su tarjeta). Sale de la UI para que el
// aviso al undo y el erase queden en UN solo lugar (mismo criterio que UndoDeleteClipArm).
//
// QUITARLO CORRE LOS INDICES de la lista de scripts, y los destinos de rename de las refs de
// lua van por (objeto, INDICE de script, indice de ref): sin el aviso, el Ctrl+Z de un rename
// anterior no deshacia la ref Y ADEMAS escribia el nombre viejo encima de la ref de OTRO
// script (vinculo roto en silencio, ni crash ni aviso). Quitar un script todavia no es
// deshacible -> es la familia (2) de Undo.h: hay que avisar. El .i del destino ES el indice de
// script, que es justo el que corre; el .j (la ref) no se toca, las refs solo crecen.
static void RemoveObjectScript(Object* o, int card) {
    if (!o || !o->scriptData) return;
    if (card < 0 || card >= (int)o->scriptData->scripts.size()) return;
    if (W3dPrefabIsGeneratedNotice(o, true)) return;   // (los scripts de lo generado son los del prefab)
    W3dScriptIdentifySlots(o);
    UndoDeletedList(W3dDestRefLua(o, card, 0));
    o->scriptData->scripts.erase(o->scriptData->scripts.begin() + card);
    { extern void SimScriptsChanged(Object*); SimScriptsChanged(o); }
}
// el harness de tests aprieta el MISMO boton (mismo idiom que _DeleteVertexFwdAnim)
void _RemoveObjectFwdScript(Object* o, int card){ RemoveObjectScript(o, card); }

// ---- botones de la tarjeta "Control" (la lista de scripts, estilo modificadores) ----
// QUITAR el script seleccionado.
static void ActionScriptRemove() {
    int a = ActiveScriptIdx();
    if (a < 0) return;
    RemoveObjectScript(ActiveObj, a);
    // la seleccion se queda en el lugar que ocupaba el borrado (o en el ultimo)
    int n = (int)ActiveObj->scriptData->scripts.size();
    ActiveObj->scriptData->active = (a >= n) ? n - 1 : a;
    ScriptRefresh();
}
// REORDENAR: el orden de la lista ES el orden de ejecucion, asi que mover uno cambia el
// comportamiento del juego. Mover CORRE LOS INDICES y los destinos de rename de las refs
// de lua van por (objeto, indice de script, indice de ref) -> hay que avisarle al undo
// (UndoMovedList), que es lo que exige el criterio general de Undo.h. Mover scripts no
// es deshacible todavia, igual que quitarlos.
static void MoveScriptOf(Object* o, int i, int j) {
    if (!o || !o->scriptData) return;
    std::vector<W3dScriptEntry>& v = o->scriptData->scripts;
    if (i < 0 || j < 0 || i >= (int)v.size() || j >= (int)v.size() || i == j) return;
    if (W3dPrefabIsGeneratedNotice(o, true)) return;   // (los scripts de lo generado son los del prefab)
    W3dScriptIdentifySlots(o);
    W3dScriptEntry t = v[i]; v[i] = v[j]; v[j] = t;
    o->scriptData->active = j;                    // el activo VIAJA con el script que se movio
    UndoMovedList(W3dDestRefLua(o, -1, 0), i, j);
    { extern void SimScriptsChanged(Object*); SimScriptsChanged(o); }
    ScriptRefresh();
}
// el harness de tests aprieta los MISMOS botones (mismo idiom que _RemoveObjectFwdScript)
void _MoveObjectFwdScript(Object* o, int i, int j){ MoveScriptOf(o, i, j); }
// el OJO de la lista de scripts (tarjeta Control): prende o apaga el script i del objeto activo SIN quitarlo y sin
// ocultar el objeto. Apagado, el motor no llama a ninguna de sus funciones (W3dScriptEntry::apagado, se guarda en el
// .w3d); con el juego andando cambia en ese momento (W3dScriptSetOff: prenderlo corre su start() si no corrio).
static bool ScriptToggleEye(int i) {
    if (!ActiveObj || !ActiveObj->scriptData) return false;
    std::vector<W3dScriptEntry>& v = ActiveObj->scriptData->scripts;
    if (i < 0 || i >= (int)v.size()) return false;
    if (W3dPrefabIsGeneratedNotice(ActiveObj, true)) return true;   // (los scripts de lo generado son los del prefab)
    v[i].off = !v[i].off;
    W3dScriptSetOff(ActiveObj, i, v[i].off);
    g_redraw = true;
    return true;
}
static void MoveScript(int i, int j) { MoveScriptOf(ActiveObj, i, j); }
static void ActionScriptUp()   { int a = ActiveScriptIdx(); if (a > 0) MoveScript(a, a - 1); }
static void ActionScriptDown() {
    int a = ActiveScriptIdx();
    if (a >= 0 && ActiveObj && ActiveObj->scriptData &&
        a + 1 < (int)ActiveObj->scriptData->scripts.size()) MoveScript(a, a + 1);
}
// el click en cualquier fila de una tarjeta de script: se localiza QUE tarjeta fue
// (el handler del panel deja su selectIndex >= 0) y que fila
static void ActionScriptCardRow() {
    if (!PropsActive) return;
    int card = -1, row = -1;
    for (int i = 0; i < Properties::kMaxScriptCards; i++) {
        GroupPropertie* g = PropsActive->propScriptCards[i];
        if (g && g->visible && g->selectIndex >= 0) { card = i; row = g->selectIndex; break; }
    }
    Object* host = W3dScriptPanelHost(ActiveObj);
    if (card < 0 || !host || !host->scriptData || card >= (int)host->scriptData->scripts.size()) return;
    ScriptSchema& gScriptPropsMulti = gScriptSchemas[PropsActive];
    GroupPropertie* g = PropsActive->propScriptCards[card];
    if (row == 0) {                 // [0] el archivo: elegir otro .lua
        if (W3dPrefabIsGeneratedNotice(host, true)) return;
        g_scriptChangeIdx = card;
        OpenFileBrowser(T("Load script"), T("Open"), ".lua .luac", PickedScript);
        return;
    }
    // las demas filas: una PROPIEDAD expuesta (desplegable de objetos u opciones). (Antes la ultima era "Quitar
    // script"; ya no esta: se quita con Quitar en la tarjeta Control.)
    int pi = row - 1;
    g_scriptCardSel = card; g_scriptPropSel = pi;
    if (card >= (int)gScriptPropsMulti.size() || pi < 0 || pi >= (int)gScriptPropsMulti[card].size()) return;
    W3dScriptProp& p = gScriptPropsMulti[card][pi];
    if (p.type == 3) {   // un BOTON: llama a su funcion (con el juego andando, en vivo; sin el, como un complemento)
        // con el juego PARADO lo que haga es un cambio del usuario: va al historial (Ctrl+Z lo deshace entero). Jugando
        // no (SimUndoScriptStart no hace nada): al Parar se repone todo igual
        SimUndoScriptStart();
        const bool ok = W3dScriptCallButton(host, card, p.name);
        SimUndoScriptConfirm();    // (aunque haya fallado a la mitad: lo que alcanzo a hacer tambien se deshace)
        if (!ok) {
            Notify(std::string(T("The button's function failed")) + ": " + W3dScriptLastError(), true);
        }
        ScriptRefresh();
        return;
    }
    if (!MenuScriptRef) { MenuScriptRef = new PopupMenu(); MenuScriptRef->action = ActionPickedScriptRef; }
    MenuScriptRef->Clear();
    MenuScriptRef->title = p.name;
    if (p.type == 1) {
        for (size_t i = 0; i < p.options.size(); i++)
            MenuScriptRef->Add(p.options[i], (int)i);
    } else {
        gScriptObjNames.clear();
        CollectNames(SceneCollection, &gScriptObjNames);
        for (size_t i = 0; i < gScriptObjNames.size(); i++)
            MenuScriptRef->Add(gScriptObjNames[i], (int)i);
    }
    PropButton* pb = (PropButton*)g->properties[row];
    OpenMenuUnderButton(MenuScriptRef, pb->button);
}

// ============================ PALETA DE COLORES ============================
// Las paletas viven a NIVEL PROYECTO (W3dPalettes.h): cualquier objeto (3D o
// 2D) elige una POR NOMBRE con herencia (tarjeta "Paleta" del objeto; "" =
// igual que el padre). La GESTION completa (crear/renombrar/borrar paletas y
// colores, con los invariantes de mismo-largo y correccion de referencias)
// vive en la tarjeta "Paletas" de la pestania 0 (la del proyecto).
static Image2D* Img2dActive();      // (definidos mas abajo; las acciones de paleta los usan)
static Rect2D* Rect2dActive();
static Slice9* S9Active();
static Button2D* Btn2dActive();
static UI* UIActiveProps();
// nombre a mostrar para un indice pal* del objeto (contra su paleta EFECTIVA)
static const char* PalName(Object* o, int idx){
    if (!o || idx < 0) return T("Own");
    std::vector<PaletteColor>* cs = W3dEffectiveColors(o);
    if (!cs || idx >= (int)cs->size()) return T("Own");
    return (*cs)[idx].name.c_str();
}
// que indice esta editando el menu de paleta abierto (apunta al campo int del elemento)
static int* g_palTarget = NULL;
static PropButton* g_palButton = NULL;
static PopupMenu* MenuPal = NULL;
static void ActionPalPicked(int id){
    if (!g_palTarget) return;
    *g_palTarget = id;   // -1 = color propio
    if (g_palButton) g_palButton->button->text = PalName(ActiveObj, id);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: el swatch aparece/desaparece
    g_redraw = true;
}
static void OpenMenuPal(int* target, PropButton* button){
    if (!button) return;
    std::vector<PaletteColor>* cs = W3dEffectiveColors(ActiveObj);
    g_palTarget = target; g_palButton = button;
    if (!MenuPal){ MenuPal = new PopupMenu(); MenuPal->action = ActionPalPicked; }
    MenuPal->Clear();
    MenuPal->title = T("Palette");
    MenuPal->Add(T("Own"), -1);
    if (cs)
        for (size_t i = 0; i < cs->size(); i++)
            MenuPal->Add((*cs)[i].name, (int)i);
    OpenMenuUnderButton(MenuPal, button->button);
}
static void ActionPalT2d(){  Text2D* t = T2dActive();   if (t && PropsActive) OpenMenuPal(&t->palColor, PropsActive->propT2dPal); }
static void ActionPalImg(){  Image2D* i = Img2dActive();if (i && PropsActive) OpenMenuPal(&i->palTint, PropsActive->propImgPal); }
static void ActionPalRect(){ Rect2D* r = Rect2dActive(); if (r && PropsActive) OpenMenuPal(&r->palColor, PropsActive->propRectPal); }
static void ActionPalS9(){   Slice9* s = S9Active();     if (s && PropsActive) OpenMenuPal(&s->palTint, PropsActive->propS9Pal); }
static void ActionPalBtnBackground(){ Button2D* b = Btn2dActive(); if (b && PropsActive) OpenMenuPal(&b->palBackground, PropsActive->propBtnPalBackground); }
static void ActionPalBtnText(){ Button2D* b = Btn2dActive(); if (b && PropsActive) OpenMenuPal(&b->palText, PropsActive->propBtnPalText); }
static void ActionPalBtnBorder(){ Button2D* b = Btn2dActive(); if (b && PropsActive) OpenMenuPal(&b->palBorder, PropsActive->propBtnPalBorder); }
static void ActionPalBtnHover(){ Button2D* b = Btn2dActive(); if (b && PropsActive) OpenMenuPal(&b->palHover, PropsActive->propBtnPalHover); }
// cual paleta del proyecto muestra/edita la tarjeta "Paletas" (pestania 0)
static int gPalEdit = 0;
// agregar un color: INVARIANTE 1 (va a TODAS las paletas, mismo nombre/valor)
static void ActionPaletteAdd(){
    if (W3dPalettes().empty()) return;   // primero crear una paleta (desplegable)
    // el nombre unico lo pone W3dPaletteAddColor (antes "Color N" con cantidad+1 y SIN
    // chequear: borrar uno del medio y agregar otro repetia el nombre)
    float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    W3dPaletteAddColor("Color", white);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: la tarjeta se reconstruye
    g_redraw = true;
}
// los nombres de los colores se editan EN VIVO (las filas PropColorPal de la
// tarjeta); el de la PALETA en edicion, en su PropText (SyncPaletteName)
// desplegable de PALETAS de la tarjeta del proyecto: elegir cual se EDITA,
// crear una nueva (copia de la editada) o borrar la editada
static PopupMenu* MenuPalettes = NULL;
static PopupMenu* MenuDeletePalette = NULL;   // submenu "Borrar paleta > <cual>"
static void ActionPickedPalettes(int id){
    // FUSIONADA: el dropdown elige la paleta DEL OBJETO (o hereda), y ademas gestiona.
    // gPalEdit sigue a ActiveObj->palette (se recalcula en el rebind), no se fija aca.
    std::vector<Palette>& ps = W3dPalettes();
    int n = (int)ps.size();
    if (id == -1) {                      // "Igual que el padre": el objeto hereda
        if (ActiveObj) ActiveObj->palette.clear();
    } else if (id == n) {                // "Nueva paleta": una nueva por defecto, asignada al objeto
        int idx = W3dNewPalette("Palette", -1);
        if (idx >= 0 && ActiveObj) ActiveObj->palette = W3dPalettes()[idx].name;
    } else if (id == n + 2) {            // "Duplicar": copia de la actual, asignada al objeto
        int idx = W3dNewPalette("Palette", gPalEdit);
        if (idx >= 0 && ActiveObj) ActiveObj->palette = W3dPalettes()[idx].name;
    } else if (id >= 2000) {             // "Borrar paleta > <cual>": del SUBMENU, cualquiera del proyecto
        // Se puede borrar CUALQUIER paleta, no solo la asignada a este objeto: antes el item
        // aparecia unicamente con una paleta propia asignada, asi que heredando (que es el
        // default) no habia forma de borrar ninguna.
        const int victim = id - 2000;
        if (victim >= 0 && victim < n) {
            const std::string name = ps[victim].name;
            W3dPaletteDeletePalette(victim);
            // el objeto solo pierde su seleccion si borro JUSTO la que tenia elegida
            if (ActiveObj && ActiveObj->palette == name) ActiveObj->palette.clear();
        }
    } else {                             // elegir una paleta existente -> asignar al objeto
        if (ActiveObj && id >= 0 && id < n) ActiveObj->palette = W3dPalettes()[id].name;
    }
    if (PropsActive) PropsActive->target = NULL;
    g_redraw = true;
}
static void ActionMenuPalettes(){
    if (!PropsActive || !PropsActive->propPaletteSel) return;
    if (!MenuPalettes){ MenuPalettes = new PopupMenu(); MenuPalettes->action = ActionPickedPalettes; }
    MenuPalettes->Clear();
    MenuPalettes->title = T("Palette");
    std::vector<Palette>& ps = W3dPalettes();
    int n = (int)ps.size();
    MenuPalettes->Add(T("Same as parent"), -1);       // heredar del padre (default)
    for (int i = 0; i < n; i++)
        MenuPalettes->Add(ps[i].name, i);
    MenuPalettes->Add(T("New Palette"), n);             // nueva por defecto, asignada al objeto
    if (gPalEdit >= 0 && gPalEdit < n)
        MenuPalettes->Add(T("Duplicate"), n + 2, IconType::copy);      // copia de la actual (necesita una asignada)
    if (n > 0) {
        // BORRAR: submenu con TODAS las paletas del proyecto. Antes borraba "la actual" y solo
        // aparecia con una asignada al objeto -> heredando no se podia borrar ninguna, que es
        // el caso normal. Ademas asi se ve CUAL se esta por borrar.
        if (!MenuDeletePalette) MenuDeletePalette = new PopupMenu();
        MenuDeletePalette->Clear();
        MenuDeletePalette->title  = T("Delete Palette");
        MenuDeletePalette->action = ActionPickedPalettes;   // los ids 2000+i los maneja la misma accion
        for (int i = 0; i < n; i++) MenuDeletePalette->Add(ps[i].name, 2000 + i);
        MenuPalettes->Add(T("Delete Palette"), -2, -1, MenuDeletePalette);
    }
    OpenMenuUnderButton(MenuPalettes, PropsActive->propPaletteSel->button);
}
// el desplegable "Paleta" del OBJETO: "Igual que el padre" (default, hereda)
// o una paleta del proyecto. Cambiarla re-pinta al objeto Y sus herederos
// (palette swap en vivo).
static PopupMenu* MenuPaletteObj = NULL;
static void ActionPalettePickedObj(int id){
    if (!ActiveObj) return;
    std::vector<Palette>& ps = W3dPalettes();
    if (id < 0 || id >= (int)ps.size()) ActiveObj->palette.clear();
    else ActiveObj->palette = ps[id].name;
    if (PropsActive) PropsActive->target = NULL;
    g_redraw = true;
}
static void ActionMenuPaletteObj(){
    if (!PropsActive || !PropsActive->propPaletteObjSel || !ActiveObj) return;
    if (!MenuPaletteObj){ MenuPaletteObj = new PopupMenu(); MenuPaletteObj->action = ActionPalettePickedObj; }
    MenuPaletteObj->Clear();
    MenuPaletteObj->title = T("Palette");
    MenuPaletteObj->Add(T("Same as parent"), -1);
    std::vector<Palette>& ps = W3dPalettes();
    for (size_t i = 0; i < ps.size(); i++)
        MenuPaletteObj->Add(ps[i].name, (int)i);
    OpenMenuUnderButton(MenuPaletteObj, PropsActive->propPaletteObjSel->button);
}
// aviso del ColorPicker (pestania Pal): cambio una referencia/seleccion de
// paleta -> re-bind del panel (swatches) + redibujar el lienzo
static void ActionPickerPalChange(){
    if (PropsActive) PropsActive->target = NULL;
    g_redraw = true;
}
// el NOMBRE de la paleta en edicion (PropText de la tarjeta del proyecto): se
// renombra EN VIVO propagando a las selecciones por nombre de todo el
// proyecto (W3dPaletteRename). Un nombre ya tomado no pisa (se aplica
// cuando el tipeo lo vuelve unico); al desenfocar se muestra el real.
static void SyncPaletteName(Properties* p){
    if (!p || !p->propPaletteName) return;
    std::vector<Palette>& ps = W3dPalettes();
    if (gPalEdit < 0 || gPalEdit >= (int)ps.size()) return;
    PropText* pt = p->propPaletteName;
    bool focus = TextFieldLive(&pt->field);   // (en vivo: un Esc vuelve al nombre de antes)
    if (focus && !pt->field.text.empty() && pt->field.text != ps[gPalEdit].name){
        W3dPaletteRename(gPalEdit, pt->field.text);
        if (p->propPaletteSel) p->propPaletteSel->button->text = ps[gPalEdit].name;
        g_redraw = true;
    }
    if (!focus && pt->field.text != ps[gPalEdit].name){
        pt->field.SetText(ps[gPalEdit].name);
        g_redraw = true;
    }
}

// ============================ BOTON 2D ============================
static Button2D* Btn2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::button2d) ? (Button2D*)ActiveObj : NULL;
}
static void PickedBtnTex(const std::string& pickedPath){
    Button2D* b = Btn2dActive(); if (!b) return;
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    b->textureBackground = path;
    if (PropsActive && PropsActive->propBtnTex)
        PropsActive->propBtnTex->button->text = path.empty() ? std::string(T("Choose..."))
                                                             : FileName(path);
    if (PropsActive) PropsActive->target = NULL;
    g_redraw = true;
}
static void ActionBtnTex(){
    if (!Btn2dActive()) return;
    if (PropsActive) OpenImagePropertyMenu(PropsActive->propBtnTex, PickedBtnTex);
}
static void BtnPickedIcon(const std::string& pickedPath){
    Button2D* b = Btn2dActive(); if (!b) return;
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    b->icon = path;
    if (PropsActive) PropsActive->target = NULL;
    if (PropsActive && PropsActive->propBtnIcon)
        PropsActive->propBtnIcon->button->text = path.empty() ? std::string(T("Choose..."))
                                                               : FileName(path);
    g_redraw = true;
}
static void ActionBtnIcon(){
    if (!Btn2dActive()) return;
    if (PropsActive) OpenImagePropertyMenu(PropsActive->propBtnIcon, BtnPickedIcon);
}

static PopupMenu* MenuChildrenLayout = NULL;
static void ActionChildrenLayoutPicked(int id){
    int* l = ChildrenLayoutOf(ActiveObj); if (!l) return;
    *l = id;
    if (PropsActive && PropsActive->propChildrenLayout)
        PropsActive->propChildrenLayout->button->text = ChildrenNameLayout(id);
    if (PropsActive) PropsActive->target = NULL;   // re-bind: Gap aparece/desaparece
    g_redraw = true;
}
static void ActionMenuChildrenLayout(){
    if (!PropsActive || !ChildrenLayoutOf(ActiveObj)) return;
    if (!MenuChildrenLayout){ MenuChildrenLayout = new PopupMenu(); MenuChildrenLayout->action = ActionChildrenLayoutPicked; }
    MenuChildrenLayout->Clear();
    MenuChildrenLayout->title = T("Layout");
    MenuChildrenLayout->Add(T("Freely"), 0);   // cada hijo con su ancla y su posicion
    MenuChildrenLayout->Add(T("Rows"), 1);        // se reparten el alto (100% del area)
    MenuChildrenLayout->Add(T("Columns"), 2);     // se reparten el ancho
    OpenMenuUnderButton(MenuChildrenLayout, PropsActive->propChildrenLayout->button);
}

static Container2D* Cont2dActive(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::cont2d) ? (Container2D*)ActiveObj : NULL;
}

// ============================ SLICE 9 ============================
static Slice9* S9Active(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::slice9) ? (Slice9*)ActiveObj : NULL;
}
static void S9PickedTexture(const std::string& pickedPath){
    Slice9* s9 = S9Active(); if (!s9) return;
    // (queda afuera: ver T2dFontPicked)
    const std::string path = W3dLoadExternal(pickedPath);
    s9->texture = path;
    int w = 0, h = 0;
    if (Texture2DGet(path, &w, &h) && w > 0 && h > 0 && s9->sizeMode != TAM2D_FRACTION) {
        s9->width = (float)w; s9->height = (float)h;
    }
    if (PropsActive && PropsActive->propS9Texture)
        PropsActive->propS9Texture->button->text = FileName(path);
    g_redraw = true;
}
static void ActionS9Texture(){
    if (!S9Active()) return;
    if (PropsActive) OpenImagePropertyMenu(PropsActive->propS9Texture, S9PickedTexture);
}


// ====================================================================
static PopupMenu* MenuRotMode = NULL;

void PropsRotationModeChanged() {
    for (size_t i = 0; i < gMeshPartPanels.size(); i++) gMeshPartPanels[i]->target = NULL;
    PropertiesLayoutDirty = true;
    g_redraw = true;
}

static void ActionPickedRotMode(int id){
    if (!ActiveObj || ActiveObj->rotMode == id) return;
    FinishRotationProperty(gRotationProperty.row);
    UndoTransformStartObj(ActiveObj);
    ActiveObj->rotMode = id;
    UndoTransformConfirm();
    PropsRotationModeChanged();
}

// click en el selector: abre el desplegable con los 3 modos
static void ActionMenuRotMode(){
    if (!PropsActive || !ActiveObj) return;
    if (!MenuRotMode){
        MenuRotMode = new PopupMenu();
        MenuRotMode->action = ActionPickedRotMode;
    }
    MenuRotMode->Clear();
    MenuRotMode->Add(T("XYZ Euler"), RotEulerXYZ);
    MenuRotMode->Add(T("Quaternion (WXYZ)"), RotQuaternion);
    MenuRotMode->Add(T("Axis Angle"), RotAxisAngle);
    OpenMenuUnderButton(MenuRotMode, PropsActive->propRotMode->button);
}

// ====================================================================
// selector de TARGET (objeto linkeado) para camara e instance/array/mirror
// (ambos tipos heredan de Target). Un desplegable con los objetos de la escena.
// ====================================================================
static PopupMenu* MenuTarget = NULL;
static std::vector<Object*> gTargetCandidates; // id - 1 -> objeto

// devuelve la parte Target* de ActiveObj si es camara o instance (sino NULL)
static Target* ObjAsTarget(Object* o){
    if (!o) return NULL;
    if (o->getType() == ObjectType::camera)   return static_cast<Camera*>(o);
    if (o->getType() == ObjectType::instance) return static_cast<Instance*>(o);
    return NULL;
}

// junta los objetos de la escena que pueden ser target (no el activo, no las
// colecciones, no a si mismo para evitar recursion)
void PropsCollectObjectTargets(Object* node, std::vector<Object*>& candidates){
    if (!node) return;
    for (size_t i = 0; i < node->Childrens.size(); i++){
        Object* c = node->Childrens[i];
        if (c != ActiveObj && c->getType() != ObjectType::collection)
            candidates.push_back(c);
        PropsCollectObjectTargets(c, candidates);
    }
}

static void ActionPickedTarget(int id){
    Target* tgt = ObjAsTarget(ActiveObj);
    if (!tgt) return;
    if (id == 0){ tgt->target = NULL; tgt->targetName = ""; return; } // None
    int idx = id - 1;
    if (idx >= 0 && idx < (int)gTargetCandidates.size()){
        Object* o = gTargetCandidates[idx];
        tgt->target = o;
        tgt->targetName = o->name;
    }
}

static void ActionMenuTarget(){
    if (!PropsActive) return;
    if (!ObjAsTarget(ActiveObj)) return;
    if (!MenuTarget){ MenuTarget = new PopupMenu(); MenuTarget->action = ActionPickedTarget; }
    MenuTarget->Clear();
    MenuTarget->Add(T("None"), 0);
    gTargetCandidates.clear();
    PropsCollectObjectTargets(SceneCollection, gTargetCandidates);
    for (size_t i = 0; i < gTargetCandidates.size(); i++)
        MenuTarget->Add(gTargetCandidates[i]->name, 1 + (int)i,
                            (int)ObjectIcon(gTargetCandidates[i]));
    bool isCam = ActiveObj->getType() == ObjectType::camera;
    Button* b = (isCam ? PropsActive->propBtnCamTarget
                       : PropsActive->propBtnInstTarget)->button;
    MenuTarget->Open(b->sx, b->sy + b->height - GlobalScale,
                      MenuScreenW, MenuScreenH);
    OpenMenu = MenuTarget;
}

// ===== la PROFUNDIDAD DE CAMPO de la camara: el objeto al que sigue el foco (por NOMBRE: Camera::focusObject) =====
static PopupMenu* MenuFocusObj = NULL;
static void ActionFocusPickedObj(int id){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::camera) return;
    Camera* c = static_cast<Camera*>(ActiveObj);
    if (id == 0) c->focusObject.clear();   // None: la distancia a mano
    else if (id - 1 >= 0 && id - 1 < (int)gTargetCandidates.size()) c->focusObject = gTargetCandidates[id - 1]->name;
    PropertiesLayoutDirty = true; RTInvalidate(); g_redraw = true;
}
static void ActionMenuFocusObj(){
    if (!PropsActive || !PropsActive->propBtnCamFocusObj || !ActiveObj || ActiveObj->getType() != ObjectType::camera) return;
    if (!MenuFocusObj){ MenuFocusObj = new PopupMenu(); MenuFocusObj->action = ActionFocusPickedObj; }
    MenuFocusObj->Clear();
    MenuFocusObj->title = T("Focus object");
    MenuFocusObj->Add(T("None"), 0);
    gTargetCandidates.clear();
    PropsCollectObjectTargets(SceneCollection, gTargetCandidates);
    for (size_t i = 0; i < gTargetCandidates.size(); i++)
        MenuFocusObj->Add(gTargetCandidates[i]->name, 1 + (int)i, (int)ObjectIcon(gTargetCandidates[i]));
    OpenMenuUnderButton(MenuFocusObj, PropsActive->propBtnCamFocusObj->button);
}
static void ActionCamDof(){ PropertiesLayoutDirty = true; RTInvalidate(); g_redraw = true; }
// la casilla "CAMARA ACTIVA" de la tarjeta Camara: tildada = esta camara es la activa (la de "Ver por la camara", la del
// render, la del juego). Es LO MISMO que la tarjeta "Camara activa" de la animacion: su rombo keya el corte de la pista
// con ESTA camara en el frame actual (ver CamCheckState / CamCheckToggle). Destildarla deja la escena sin camara activa
static bool g_camIsActive = false;   // el espejo: lo pone SyncActiveCamChk en cada cuadro
static void ActionActiveCamChk(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::camera) return;
    if (g_camIsActive) CameraActive = static_cast<Camera*>(ActiveObj);
    else if (CameraActive == static_cast<Camera*>(ActiveObj)) CameraActive = NULL;
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void SyncActiveCamChk(){
    g_camIsActive = ActiveObj && ActiveObj->getType() == ObjectType::camera && CameraActive == static_cast<Camera*>(ActiveObj);
}
static void ActionCamDofOn(){
    // (tildar "Depth of field": la apertura, el foco y el objeto aparecen YA; el bind corre solo al cambiar de objeto)
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    PropertiesLayoutDirty = true; RTInvalidate(); g_redraw = true;
}

// EDIT MODE: al editar un campo X/Y/Z del panel de Vertices, traslada RIGIDO la seleccion para que su centro caiga
// en el valor tipeado. Convencion Z-up del panel: campo X->local x, campo Y->local z, campo Z->local y (igual que
// el transform de objeto). Permite dejar un vert EXACTO (ej. X e Y en 0 -> sobre el eje del Screw).
static void ActionEditPos(){
    if (InteractionMode != EditMode || !g_editMesh || !PropsActive) return;
    if (NormalEditActive()) {
        bool gesture = false;
        for (int i = 0; i < 3; ++i)
            if (PropsNumberGestureActive(PropsActive->propEditItem->properties[i])) gesture = true;
        NormalEditSetAngles(Vector3(PropsActive->editPosX, PropsActive->editPosY, PropsActive->editPosZ), gesture);
        return;
    }
    Mesh* m = (Mesh*)g_editMesh; m->EnsureEdit();
    if (!m->edit) return;
    float cx, cy, cz; if (!m->edit->SelectionCenter(cx, cy, cz)) return; // centro LOCAL actual
    Vector3 delta(PropsActive->editPosX - cx, PropsActive->editPosZ - cy, PropsActive->editPosY - cz);
    MoveSelectionEditLocal(m, delta); // no-op si delta=0
    g_redraw = true;
}
// centro UV de la SELECCION EFECTIVA (tarjeta "Transform UV" de la pestania Transformar):
// promedio de las posiciones UV UNICAS de los verts seleccionados (misma regla que el pivote
// mediana del editor UV: los splits en el mismo lugar cuentan 1 sola vez). El conjunto sale de
// UVVertsSelEffective (UVEditor.cpp): si hay un editor UV con seleccion PROPIA (sync OFF) manda
// esa -- lo que se ve marcado en el UV es lo que la tarjeta muestra y mueve; si no, la del 3D.
// false si la malla no tiene uv o no hay nada seleccionado.
bool UVVertsSelEffective(Mesh* m, std::vector<char>& sv); // (decl. en UVEditor.h)
static bool CenterUVSelectionEdit(Mesh* m, float& cu, float& cv){
    if (!m || !m->uv || m->vertexSize <= 0) return false;
    std::vector<char> sv;
    if (!UVVertsSelEffective(m, sv)) return false;
    std::set< std::pair<float,float> > unique;
    double su = 0, svv = 0;
    for (int i = 0; i < m->vertexSize; i++) if (sv[i]) {
        std::pair<float,float> p(m->uv[i*2], m->uv[i*2+1]);
        if (unique.insert(p).second) { su += p.first; svv += p.second; }
    }
    if (unique.empty()) return false;
    cu = (float)(su / (double)unique.size());
    cv = (float)(svv / (double)unique.size());
    return true;
}
// pestania TRANSFORMAR: al editar X/Y de la tarjeta "Transform UV", traslada RIGIDO los UVs de la
// seleccion de edit mode para que su centro caiga en el valor tipeado. Reusa el NUCLEO compartido
// UVMoveSelectionEdit (UVEditor.cpp): mismo tratamiento que el G de UVs, con su undo LIVIANO
// (UndoUV*, un paso por edicion de campo -> Ctrl+Z lo deshace).
bool UVMoveSelectionEdit(Mesh* m, float dU, float dV); // nucleo compartido (decl. en UVEditor.h)
static void ActionEditUV(){
    if (InteractionMode != EditMode || !g_editMesh || !PropsActive) return;
    Mesh* m = (Mesh*)g_editMesh;
    float cu, cv; if (!CenterUVSelectionEdit(m, cu, cv)) return;
    UVMoveSelectionEdit(m, PropsActive->uvPosU - cu, PropsActive->uvPosV - cv); // no-op si delta=0
    g_redraw = true;
}

// interruptor de EDICION de la malla (card "Edicion", pestania Mesh). Borrar = libera el
// cage + posRep/edges/bordersBuf (queda solo el AABB: mismo estado que un import noEditable);
// Convertir = recalcula los bordes y reabre el Tab. Ahorra memoria en mallas de escenario.
static void ActionMeshEditableToggle(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh* m = (Mesh*)ActiveObj;
    if (W3dReadOnlyMeshNotice(m, true)) return;   // (los datos de edicion de una malla de una libreria son de ella)
    if (m->noEditable) {
        m->noEditable = false;
        m->ComputeBorders();                       // reconstruye posRep/edges/bordersBuf
        Notify(T("Mesh editable again"), false);
    } else {
        if (g_editMesh == (Object*)m) { extern bool LayoutToggleEditMode(); LayoutToggleEditMode(); } // salir de Edit primero
        m->InvalidateEdit();                      // borra el cage
        m->ComputeAABBOnly();                     // limpia edges/bordes/posRep, deja AABB+radio
        m->noEditable = true;
        Notify(T("Editing data deleted (mesh not editable)"), false);
    }
    g_redraw = true;
}


extern bool g_uiTapInProgress; // (controls.cpp; en Symbian lo define variables.cpp) tap tactil diferido en curso
// teclado tactil de Whisk3D (NumPad numerico + QWERTY). TAMBIEN en Symbian: NumPad.cpp esta en el .mmp y la
// edicion por tap abre QwertyOpen() (ver rama Text de ClickIn). Antes iba guardado -> QwertyOpen sin declarar.
#include "ViewPorts/PopUp/NumPad.h"

// EL TIPO DE LUZ: 0 Punto, 1 Sol (direccional), 2 Foco (cono: spotCutoff < 180), 3 Area (una superficie: Light::area)
static const char* kLightTypes[4] = { "Point", "Sun", "Spot", "Area" };
static int LightType(const Light* l) { return l->directional ? 1 : (l->area ? 3 : (l->spotCutoff < 179.5f ? 2 : 0)); }
static PopupMenu* MenuLightType = NULL;
static void ActionLightPickedType(int id) {
    Light* l = ActiveLight();
    if (!l || id < 0 || id > 3) return;
    const bool directional = l->directional, area = l->area;
    const float cutoff = l->spotCutoff, exponent = l->spotExponent;
    W3dLightSetType(l, id);
    UndoGroupStart();
    RecordLightField(l, l->directional, directional);
    RecordLightField(l, l->area, area);
    RecordLightField(l, l->spotCutoff, cutoff);
    RecordLightField(l, l->spotExponent, exponent);
    UndoGroupEnd();
    // la tarjeta se vuelve a enlazar: el texto del boton y las filas que dependen del tipo (el cono, la atenuacion).
    // Solo marcar el layout no alcanzaba: el boton seguia diciendo "Puntual" aunque la luz ya habia cambiado
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuLightType() {
    if (!PropsActive || !PropsActive->propLightType) return;
    Light* l = ActiveLight();
    if (!l) return;
    if (!MenuLightType) { MenuLightType = new PopupMenu(); MenuLightType->action = ActionLightPickedType; }
    MenuLightType->Clear();
    MenuLightType->title = T("Type");
    for (int i = 0; i < 4; i++) { MenuItem* it = MenuLightType->Add(T(kLightTypes[i]), i, IconType::light); if (it) it->green = (LightType(l) == i); }
    OpenMenuUnderButton(MenuLightType, PropsActive->propLightType->button);
}
// LA FORMA de la luz de area (Light::areaShape):  El cuadrado y el disco tienen un solo tamanio
static const char* kLightAreaShapes[4] = { "Square", "Rectangle", "Disk", "Ellipse" };
static PopupMenu* MenuLightAreaShape = NULL;
static void ActionLightPickedAreaShape(int id) {
    Light* l = ActiveLight();
    if (!l || id < 0 || id > 3) return;
    const int previous = l->areaShape;
    l->areaShape = id;
    RecordLightField(l, l->areaShape, previous);
    // (las filas del tamanio cambian: "Size" o "Size X" + "Size Y")
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    RTInvalidate();
    g_redraw = true;
}
static void ActionMenuLightAreaShape() {
    if (!PropsActive || !PropsActive->propLightAreaShape) return;
    Light* l = ActiveLight();
    if (!l) return;
    if (!MenuLightAreaShape) { MenuLightAreaShape = new PopupMenu(); MenuLightAreaShape->action = ActionLightPickedAreaShape; }
    MenuLightAreaShape->Clear();
    MenuLightAreaShape->title = T("Shape");
    for (int i = 0; i < 4; i++) { MenuItem* it = MenuLightAreaShape->Add(T(kLightAreaShapes[i]), i, IconType::light); if (it) it->green = (l->areaShape == i); }
    OpenMenuUnderButton(MenuLightAreaShape, PropsActive->propLightAreaShape->button);
}
// Start / End / FPS de la animacion (tarjeta Animation): espejos float de los int globales StartFrame/EndFrame/AnimFPS
static float g_animFpsF = 30.0f, g_animStartF = 1.0f, g_animEndF = 250.0f;
static PropFloat* gPropAnimFps = NULL;   // campo "FPS"
static PropFloat* gPropAnimStart = NULL; // campo "Start"
static PropFloat* gPropAnimEnd = NULL;   // campo "End"
static void ActionAnimFps(){ int f = (int)(g_animFpsF + 0.5f); if (f < 1) f = 1; if (f > 120) f = 120; AnimSetFps(f); g_animFpsF = (float)f; }
// "Velocidad" de la VERTEX ANIM activa (kind 3): cada anim tiene la suya (no
// todos los clips van a la misma; el juego la usa para el blend de frames)
static float g_vertVelF = 1.0f;
static PropFloat* gPropVertVel = NULL;
static VertexAnimation* ActiveVertexAnimSel(){
    if (ActiveAnimKind != 3 || !ActiveAnimMesh) return NULL;
    VertexAnimationActive* va = FindTargetAnim(ActiveAnimMesh);
    int i = va ? va->currentAnim : -1;
    return (i >= 0 && i < (int)ActiveAnimMesh->animations.size()) ? ActiveAnimMesh->animations[i] : NULL;
}
static void ActionVertVel(){
    VertexAnimation* an = ActiveVertexAnimSel();
    if (an) { if (g_vertVelF < 0.01f) g_vertVelF = 0.01f; an->speed = g_vertVelF; }
}
static void ActionAnimStart(){ int v = (int)(g_animStartF + 0.5f); if (v < 0) v = 0; AnimSetStart(v); }
static void ActionAnimEnd(){ int v = (int)(g_animEndF + 0.5f); if (v < 1) v = 1; AnimSetEnd(v); }
// los campos SIEMPRE reflejan los globales reales (que el import / el timeline cambian). Sin esto el display
// mostraba 30 pero se reproducia a 24. Lo llama RefreshTargetProperties cada frame (salvo el campo en edicion).
void SyncAnimFps(){
    // los campos Inicio/Fin/FPS de la tarjeta Animacion del OBJETO reflejan la
    // animacion propia activa (kind 3): sus valores viven en StartFrame/EndFrame/AnimFPS
    extern PropFloat *gPropObjAnimStart, *gPropObjAnimEnd, *gPropObjAnimFps;
    extern float g_objAnimStartF, g_objAnimEndF, g_objAnimFpsF;
    if (gPropObjAnimStart && g_propFloatEditing != gPropObjAnimStart) g_objAnimStartF = (float)StartFrame;
    if (gPropObjAnimEnd   && g_propFloatEditing != gPropObjAnimEnd)   g_objAnimEndF   = (float)EndFrame;
    if (gPropObjAnimFps   && g_propFloatEditing != gPropObjAnimFps)   g_objAnimFpsF   = (float)AnimFPS;
    if (gPropAnimFps   && g_propFloatEditing != gPropAnimFps)   g_animFpsF   = (float)AnimFPS;
    if (gPropAnimStart && g_propFloatEditing != gPropAnimStart) g_animStartF = (float)StartFrame;
    if (gPropAnimEnd   && g_propFloatEditing != gPropAnimEnd)   g_animEndF   = (float)EndFrame;
    if (gPropVertVel && g_propFloatEditing != gPropVertVel) {
        VertexAnimation* an = ActiveVertexAnimSel();
        gPropVertVel->value = an ? &g_vertVelF : NULL;   // sin vertex anim activa la fila no ocupa lugar
        if (an) g_vertVelF = an->speed;
    }
}

// === pestaña VERTICES: helpers + acciones (UV Maps + capas de color) ===
static Mesh* VerticesMesh() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
}
// (la SELECCION de la capa activa la hace la lista PropListMeshParts; aca solo Add + el toggle)
// PropertiesLayoutDirty = recalcula alturas + la SCROLLBAR (sino no se podia scrollear al item nuevo)
static bool MeshCollectionReadOnly() { Mesh* m = VerticesMesh(); return !m || W3dMeshReadOnly(m, true); }
static void ActionVertAddUVMap() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    m->PopulateLayers();
    UndoCaptureMeshGeo(m);
    UVMap* map = new UVMap(m->FreeNameUVMap("UVMap", -1));
    if (m->uvActiveMap >= 0 && m->uvActiveMap < (int)m->uvMaps.size())
        map->uv = m->uvMaps[m->uvActiveMap]->uv;
    else map->uv.assign((size_t)m->CountCorners() * 2, 0.0f);
    m->uvMaps.push_back(map);
    m->uvActiveMap = (int)m->uvMaps.size() - 1;
    W3dMeshMarkEdited(m);
    m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionVertDuplicateUVMap() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMeshGeo(m);
    DuplicateActiveUVMap(m);
    m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionVertAddColor() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    m->PopulateLayers();
    UndoCaptureMeshGeo(m);
    ColorLayer* color = new ColorLayer(m->FreeNameColor("Col", -1));
    color->color.assign((size_t)m->CountCorners() * 4, 255);
    m->colorLayers.push_back(color);
    m->activeColor = (int)m->colorLayers.size() - 1;
    W3dMeshMarkEdited(m);
    m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionVertDuplicateColor() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    UndoCaptureMeshGeo(m);
    DuplicateActiveColorLayer(m);
    m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionVertDuplicateGroup() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    const int i = m->activeGroup;
    if (i < 0 || i >= (int)m->vertexGroups.size() || !m->vertexGroups[i]) return;
    UndoCaptureMeshGeo(m);
    VertexGroup* group = new VertexGroup(*m->vertexGroups[i]);
    group->name = m->FreeNameVGroup(group->name, -1);
    m->vertexGroups.push_back(group);
    m->activeGroup = (int)m->vertexGroups.size() - 1;
    W3dMeshMarkEdited(m);
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionUVGroupDuplicate() {
    Mesh* m = VerticesMesh(); if (!m || W3dReadOnlyMeshNotice(m, true)) return;
    const int i = m->uvActiveGroup;
    if (i < 0 || i >= (int)m->uvGroups.size() || !m->uvGroups[i]) return;
    UndoCaptureMeshGeo(m);
    UVGroup* group = new UVGroup(*m->uvGroups[i]);
    group->name = m->FreeNameUVGroup(group->name, -1);
    m->uvGroups.push_back(group);
    m->uvActiveGroup = (int)m->uvGroups.size() - 1;
    W3dMeshMarkEdited(m);
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionUVMapVert()  { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { DeleteActiveUVMap(m);   m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertUVMapUp()   { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveUVMap(m,-1);  m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertUVMapDown() { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveUVMap(m,+1);  m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionColorVert()  { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { DeleteActiveColorLayer(m);  m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertColorUp()   { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveColorLayer(m,-1); m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertColorDown() { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveColorLayer(m,+1); m->ApplyLayersToRender(); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertAddGroup()  { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { UndoCaptureMeshGeo(m); CreateVertexGroup(m);         PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionGroupVert()  { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { DeleteActiveVertexGroup(m);  PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertGroupUp()   { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveVertexGroup(m,-1); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionVertGroupDown() { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveVertexGroup(m,+1); PropertiesLayoutDirty = true; g_redraw = true; } }
// ===== ASSIGN / REMOVE / SELECT / DESELECT de los DOS grupos de pesos =====
// Es el MISMO patron (y los mismos labels) que la fila de Mesh Parts, aplicado a las dos
// entidades de pesos. Antes, la unica forma de meter algo en un grupo era PINTARLO con el
// pincel: no habia camino "seleccionar y asignar", que es como se arma un rig a mano.
//
// PESO ASIGNADO = 1.0 (a proposito, por ahora): es el peso util el 99% de las veces y evita
// meter un slider "Weight" mas en la tarjeta. Remove BORRA la entrada sparse (WeightAssign con 0),
// no la deja en cero. Los dos van en UN paso de undo (UndoWeightsStart/Confirmar guarda las dos
// listas de grupos, ver Undo.h).
//
// LA DIFERENCIA ENTRE LAS DOS ENTIDADES (ver el bloque VertexGroup/UVGroup en Mesh.h) se respeta:
//   Vertex Groups -> CONTROL-POINTS, operan la seleccion de EDIT MODE del 3D.
//   UV Groups     -> RENDER-VERTS (corners), operan la seleccion EFECTIVA del UV
//                    (UVVertsSelEffective: la propia del editor UV si la hay, si no la del 3D).
// Nada se bakea de una a la otra.
static void ActionVertGroupAssign()   { Mesh* m = VerticesMesh(); if (!W3dReadOnlyMeshNotice(m, true)) VertexGroupAssignSel(m, true); }
static void ActionVertGroupRemove()   { Mesh* m = VerticesMesh(); if (!W3dReadOnlyMeshNotice(m, true)) VertexGroupAssignSel(m, false); }
static void ActionVertGroupSelect()   { Mesh* m = VerticesMesh(); VertexGroupSelect(m, true); }
static void ActionVertGroupDeselect() { Mesh* m = VerticesMesh(); VertexGroupSelect(m, false); }
static void ActionUVGroupAssign()     { Mesh* m = VerticesMesh(); if (!W3dReadOnlyMeshNotice(m, true)) UVGroupAssignSel(m, true); }
static void ActionUVGroupRemove()     { Mesh* m = VerticesMesh(); if (!W3dReadOnlyMeshNotice(m, true)) UVGroupAssignSel(m, false); }
static void ActionUVGroupSelect()     { Mesh* m = VerticesMesh(); UVGroupSelect(m, true); }
static void ActionUVGroupDeselect()   { Mesh* m = VerticesMesh(); UVGroupSelect(m, false); }
// UV GROUPS (pesos por corner: editor UV + armature 2D). Mismas 4 acciones, otra entidad.
static void ActionUVAddGroup()    { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { UndoCaptureMeshGeo(m); CreateUVGroup(m, "UV Group"); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionGroupUV()    { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { DeleteActiveUVGroup(m);   PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionUVGroupUp()     { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveUVGroup(m,-1); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionUVGroupDown()   { Mesh* m = VerticesMesh(); if (m && !W3dReadOnlyMeshNotice(m, true)) { MoveActiveUVGroup(m,+1); PropertiesLayoutDirty = true; g_redraw = true; } }
// ARMATURE: crear / borrar / mover el clip de animacion activo (mismo patron que los vertex groups)
static void InvalidateSkinScene(); // def mas abajo (re-deforma las mallas skinneadas a la pose actual)
static void ActionAnimAdd()  { Armature* a = ActiveArm(); if (a) { CreateAnimation(a); InvalidateSkinScene(); PropertiesLayoutDirty = true; g_redraw = true; } } // New Animation: clip vacio en pose reset
static void ActionAnimDup()  { Armature* a = ActiveArm(); if (a && a->activeAnim >= 0) { DuplicateActiveAnimation(a); PropertiesLayoutDirty = true; g_redraw = true; } } // Duplicate: copia el clip activo
// borrar/mover NO llaman a DeleteActiveAnimation/MoveActiveAnimation del Core: los destinos de
// rename ya capturados van por (armature, INDICE) y las dos operaciones corren esos indices ->
// van por el undo, que remapea (y el mover ademas deja el Ctrl+Z). Ver Undo.h.
static void ActionAnimDel()  { Armature* a = ActiveArm(); if (a) { UndoDeleteClipArm(a);       PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionAnimUp()   { Armature* a = ActiveArm(); if (a) { UndoMoveClipArm(a, a->activeAnim, a->activeAnim-1); PropertiesLayoutDirty = true; g_redraw = true; } }
static void ActionAnimDown() { Armature* a = ActiveArm(); if (a) { UndoMoveClipArm(a, a->activeAnim, a->activeAnim+1); PropertiesLayoutDirty = true; g_redraw = true; } }

// ===== tarjeta ANIMATION: selector de la animacion ACTIVA (Scene(s) / clips del armature seleccionado) + New/Delete
// + Rename + Render Animation. La seleccion es APP-WIDE (ActiveAnimKind/ActiveAnimArm/ActiveSceneAnim en el core): la
// comparten esta card y el Timeline, y NO depende del objeto seleccionado (clickear un armature no la cambia). =====
// El menu del selector es JERARQUICO (sino un esqueleto con 200 clips seria inmanejable): un submenu "Scenes" con
// todas las animaciones de escena, y un submenu por ARMADURA (con el nombre del esqueleto) con SUS clips. Asi las
// animaciones de todas las armaduras estan disponibles sin tener que seleccionar el objeto.
// ids: [0..) = escena; [BASE + armIdx*STRIDE + clipIdx] = clip. armIdx indexa g_animMenuArms (llenado al construir).
// (STRIDE 1000 se pisaba: el clip 1000 de un armature salia como el clip 0 del siguiente, y del armature 100 en
//  adelante se metia en las vertex anims. Ahora: 100000 clips por armature y 1000 armatures/mallas por base)
static const int ANIM_CLIP_BASE = 100000000;
static const int ANIM_CLIP_STRIDE = 100000; // hasta 100000 clips por armadura
static const int ANIM_VERT_BASE = 200000000;   // vertex anims: [BASE + meshIdx*STRIDE + animIdx]
static const int ANIM_ARM2D_BASE = 300000000;  // clips del ARMATURE 2D: [BASE + meshIdx*STRIDE + clipIdx]
static std::vector<Mesh*> g_animMenuMeshes; // mallas (con vertex anims) en el orden del menu
static std::vector<Mesh*> g_animMenu2D;     // mallas (con clips de armature 2D) en el orden del menu
static std::vector<int>   g_animMenu2DArm;  // paralelo: QUE armature 2D de esa malla es cada entrada
static std::vector<PopupMenu*> g_animSubmenus; // pool reutilizable (0 = Scenes, 1.. = por armadura); persiste entre aperturas
static std::vector<Armature*>  g_animMenuArms; // armaduras (con clips) en el orden del menu, para decodificar el id
Flipbook* g_flipActive = NULL;   // flipbook activo del editor (cuando ActiveAnimKind == 5)
// --- CONFIG del flipbook activo: mirrors float + handlers de la card Animation (kind 5) ---
static float g_flipFramesF = 1.0f, g_flipColsF = 1.0f, g_flipRowsF = 1.0f, g_flipFpsF = 30.0f;
static void ActionFlipConfig(){   // onChange de Frames/Columns/Rows/Speed: re-arma el flipbook
    if (!g_flipActive) return;
    int cuad = (int)(g_flipFramesF + 0.5f), cols = (int)(g_flipColsF + 0.5f), rows = (int)(g_flipRowsF + 0.5f);
    if (cuad < 1) cuad = 1; if (cols < 1) cols = 1; if (rows < 1) rows = 1;
    float fps = g_flipFpsF < 0.0f ? 0.0f : g_flipFpsF;
    g_flipActive->ConfigureStrip(g_flipActive->atlas, cols, rows, cuad, fps);   // grilla + regenera curvas
    g_redraw = true;
}
static PopupMenu* MenuFlipAtlas = NULL;
static void FlipPickedAtlas(const std::string& path);   // fwd (callback del file browser)
static void ActionFlipPickedAtlas(int id){
    if (OpenIndexedTextureSource(id, ActionFlipPickedAtlas)) return;
    if (!g_flipActive) return;
    if (id == 0) g_flipActive->atlas = "";
    else if (id == 1){ OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .gif", FlipPickedAtlas); return; }
    else if (5 + id - 2 < (int)Textures.size()) g_flipActive->atlas = Textures[5 + id - 2]->path;
    g_flipActive->ConfigureStrip(g_flipActive->atlas, g_flipActive->cols, g_flipActive->rows, g_flipActive->frames, g_flipActive->fps);
    if (PropsActive && PropsActive->propFlipAtlas) PropsActive->propFlipAtlas->button->text = FileName(g_flipActive->atlas);
    g_redraw = true;
}
static void FlipPickedAtlas(const std::string& path){
    if (!g_flipActive || path.empty()) return;
    g_flipActive->atlas = path;
    g_flipActive->ConfigureStrip(path, g_flipActive->cols, g_flipActive->rows, g_flipActive->frames, g_flipActive->fps);
    if (PropsActive && PropsActive->propFlipAtlas) PropsActive->propFlipAtlas->button->text = FileName(path);
    g_redraw = true;
}
static void ActionMenuFlipAtlas(){
    if (!g_flipActive || !PropsActive || !PropsActive->propFlipAtlas) return;
    if (!MenuFlipAtlas){ MenuFlipAtlas = new PopupMenu(); MenuFlipAtlas->action = ActionFlipPickedAtlas; }
    MenuFlipAtlas->Clear();
    MenuFlipAtlas->Add(T("No Texture"), 0, IconType::notifError);
    AddTextureSources(MenuFlipAtlas, 1);
    for (size_t i = 5; i < Textures.size(); i++) MenuFlipAtlas->Add(TextureName(Textures[i]), 2 + (int)(i - 5), IconType::texture);
    OpenMenuUnderButton(MenuFlipAtlas, PropsActive->propFlipAtlas->button);
}
static std::string ActiveAnimName(){
    if (g_animMix) return T("Mix");
    if (ActiveAnimKind == 2) return T("Game");
    if (ActiveAnimKind == 5) return g_flipActive ? g_flipActive->name : std::string("Flipbook");
    if (ActiveAnimKind == 4 && ActiveAnimMesh) {   // clip del ARMATURE 2D de la malla
        Armature2DAnimation* c2 = Arm2DActiveClip(ActiveAnimMesh);
        return c2 ? c2->name : ActiveAnimMesh->name;
    }
    if (ActiveAnimKind == 3 && ActiveAnimMesh) {
        VertexAnimationActive* va = FindTargetAnim(ActiveAnimMesh);
        int i = va ? va->currentAnim : -1;
        if (i >= 0 && i < (int)ActiveAnimMesh->animations.size() && ActiveAnimMesh->animations[i])
            return ActiveAnimMesh->animations[i]->name;
        return ActiveAnimMesh->name;
    }
    if (ActiveAnimKind == 1 && ActiveAnimArm &&
        ActiveAnimArm->activeAnim >= 0 && ActiveAnimArm->activeAnim < (int)ActiveAnimArm->animations.size() &&
        ActiveAnimArm->animations[ActiveAnimArm->activeAnim])
        return ActiveAnimArm->animations[ActiveAnimArm->activeAnim]->name;
    InitSceneAnimations();
    return W3dAnimSceneLabel(ActiveSceneAnim);   // (un clip de objeto dice de quien es: "Puerta: abrir")
}
static void CollectMeshesAnim(Object* node, std::vector<Mesh*>& out){
    if (!node) return;
    for (size_t i=0;i<node->Childrens.size();i++){ Object* o=node->Childrens[i]; if(!o) continue;
        if (o->getType()==ObjectType::mesh && !((Mesh*)o)->animations.empty()) out.push_back((Mesh*)o);
        CollectMeshesAnim(o, out); }
}
// ARMATURES 2D con CLIPS (kind 4): cada (malla, armature) es un submenu propio del selector. Se
// listan TODOS los armatures de la malla, no solo el activo: elegir un clip de otro rig 2D tambien
// lo deja ACTIVO (AnimSelArm2DIn), que es lo que hace que el dope muestre SUS curvas.
static void CollectMeshes2D(Object* node, std::vector<Mesh*>& out, std::vector<int>& outArm){
    if (!node) return;
    for (size_t i=0;i<node->Childrens.size();i++){ Object* o=node->Childrens[i]; if(!o) continue;
        if (o->getType()==ObjectType::mesh){
            Mesh* mm = (Mesh*)o;
            for (size_t a=0;a<mm->armatures2d.size();a++)
                if (mm->armatures2d[a] && !mm->armatures2d[a]->anims.empty()){ out.push_back(mm); outArm.push_back((int)a); }
        }
        CollectMeshes2D(o, out, outArm); }
}
static void CollectArmatures(Object* node, std::vector<Armature*>& out){
    if (!node) return;
    for (size_t i=0;i<node->Childrens.size();i++){ Object* o=node->Childrens[i]; if(!o) continue;
        if (o->getType()==ObjectType::armature) out.push_back((Armature*)o);
        CollectArmatures(o, out); }
}
static PopupMenu* AnimSubmenuPool(size_t i){ while (g_animSubmenus.size() <= i) g_animSubmenus.push_back(new PopupMenu()); return g_animSubmenus[i]; }
// construye el menu jerarquico en 'menu' (lo comparten la tarjeta y el timeline). El id de los items bubbles hasta
// menu->action (ver PopupMenu::Click), asi que los submenus heredan la misma action.
// id reservado del selector: la "animacion" JUEGO (tiempo infinito, corre los
// scripts). POSITIVO y debajo de ANIM_CLIP_BASE: el dispatch del menu ignora los
// ids negativos (por eso el "Juego" original no entraba) y este valor no puede
// colisionar con una escena real (se chequea PRIMERO en AnimSelById).
#define ANIM_ID_GAME 99999
#define ANIM_ID_MIX   99989   // el modo MIX (capas; ver g_animMix)
// ids del submenu "Nueva animacion" (positivos y por DEBAJO de ANIM_ID_GAME -> se chequean primero
// en AnimSelById, antes de que 99990.. se confunda con el indice de una escena).
#define ANIM_ID_NEW_SCENE 99990
#define ANIM_ID_NEW_OBJECT 99991
#define ANIM_ID_NEW_ARM    99992
#define ANIM_ID_NEW_ARM2D  99993
#define ANIM_ID_NEW_FLIP   99994
#define ANIM_ID_NEW_CLIPOBJ 99995   // un CLIP DE JERARQUIA nuevo del objeto activo (animation/W3dAnimSet.h)
static const int ANIM_FLIP_BASE = 400000000;  // seleccionar un FLIPBOOK con nombre: [BASE + idx en SceneFlipbooks]
static const int ANIM_HIER_BASE = 500000000;  // un CLIP DE JERARQUIA de una raiz: [BASE + idx en g_animMenuHier]
// los clips de jerarquia que ofrece el selector: (raiz, clip, serie). Se rearma con el menu.
struct AnimMenuHier { Object* root; W3dClipHier* clip; unsigned series; };
static std::vector<AnimMenuHier> g_animMenuHier;
// las RAICES cuyos clips de jerarquia se ofrecen: el objeto activo y sus ancestros con biblioteca (se puede
// estar mirando la puerta de un auto y querer editar el clip del auto) y las raices de las vistas vivas (lo
// que ya se estuvo editando). Cada clip: "Raiz: clip".
static void CollectClipsHier(){
    g_animMenuHier.clear();
    std::vector<Object*> roots;
    for (Object* o = ActiveObj; o && o != SceneCollection; o = o->Parent)
        if (W3dHierAnimSet(o)) roots.push_back(o);
    for (size_t i = 0; i < SceneAnimations.size(); i++)
        if (W3dClipViewLive((int)i)) roots.push_back(SceneAnimations[i]->owner);
    std::vector<Object*> seen;
    for (size_t r = 0; r < roots.size(); r++){
        bool already = false;
        for (size_t v = 0; v < seen.size(); v++) if (seen[v] == roots[r]) already = true;
        if (already) continue;
        seen.push_back(roots[r]);
        const W3dAnimSet* set = W3dHierAnimSet(roots[r]);
        if (!set) continue;
        for (size_t c = 0; c < set->data.hierarchies.size(); c++){
            if (!set->data.hierarchies[c]) continue;
            AnimMenuHier m; m.root = roots[r]; m.clip = set->data.hierarchies[c]; m.series = m.clip->series;
            g_animMenuHier.push_back(m);
        }
    }
}
// elige el clip de jerarquia k del selector: su vista (la que habia o una nueva, atada a su raiz) pasa a ser
// la animacion que se edita
static void AnimSelClipHier(int k){
    if (k < 0 || k >= (int)g_animMenuHier.size()) return;
    const AnimMenuHier& m = g_animMenuHier[(size_t)k];
    if (!W3dHierClipLive(W3dHierResource(m.root), m.clip, m.series)) return;
    const int idx = W3dClipView(m.root, m.clip);
    if (idx < 0) return;
    ActiveAnimKind = 0; ActiveAnimMesh = NULL; ActiveAnimArm = NULL;
    SetActiveScene(idx);
}

static int CurrentAnimSelId();   // (mas abajo)
// LA ANIMACION ACTIVA en VERDE (y la entrada de su submenu): con cientos de clips, el submenu abre scrolleado a ella
// (PopupMenu::Abrir) en vez de arrancar siempre desde arriba
static void AnimMenuMarkActive(PopupMenu* menu){
    const int act = CurrentAnimSelId();
    if (act < 0) return;
    for (size_t i=0;i<menu->items.size();i++){
        MenuItem* it = menu->items[i];
        if (!it) continue;
        if (!it->submenu){ if (it->id == act) it->green = true; continue; }
        for (size_t k=0;k<it->submenu->items.size();k++){
            MenuItem* s = it->submenu->items[k];
            if (s && !s->submenu && s->id == act){ s->green = true; it->green = true; }
        }
    }
}
void BuildMenuAnim(PopupMenu* menu){
    menu->Clear();
    InitSceneAnimations();
    // "Juego" (el estado base + la simulacion) solo existe en una raiz de tipo JUEGO: una ESCENA no
    // simula, se anima (ver W3dRoots.h). En un juego, las animaciones de escena de abajo son sus CLIPS.
    if (W3dActiveRootIsGame() || ActiveAnimKind == 2) menu->Add(T("Game"), ANIM_ID_GAME, IconType::gamepad);
    menu->Add(T("Mix"), ANIM_ID_MIX, IconType::equal);   // capas mezcladas (pestania Animacion)
    PopupMenu* subEsc = AnimSubmenuPool(0); subEsc->Clear(); subEsc->action = menu->action; // submenu "Scenes"
    for (size_t i=0;i<SceneAnimations.size();i++){
        if (SceneAnimations[i]->isClip) continue;   // (las vistas de los clips de jerarquia van abajo)
        subEsc->Add(SceneAnimations[i]->name, (int)i, IconType::camera);
    }
    menu->Add(T("Scenes"), 0, IconType::camera, subEsc);
    // los CLIPS DE JERARQUIA ("Puerta: abrir"): los de la biblioteca de la raiz elegida (y de lo que ya se
    // estuvo editando). Se editan igual que una animacion de escena, sobre esa raiz; el juego los reproduce
    // con animObjeto(raiz, clip), cada raiz con su cabezal (varios a la vez). Son COMPARTIDOS: editarlo
    // desde una raiz lo cambia para todas las que usan esa biblioteca.
    CollectClipsHier();
    if (!g_animMenuHier.empty()){
        static PopupMenu* subC = NULL;   // (propio: los indices del pool dependen de cuantos armatures/mallas hay)
        if (!subC) subC = new PopupMenu();
        subC->Clear(); subC->action = menu->action;
        for (size_t k=0;k<g_animMenuHier.size();k++)
            subC->Add(g_animMenuHier[k].root->name + ": " + g_animMenuHier[k].clip->name, ANIM_HIER_BASE + (int)k, IconType::object);
        menu->Add(T("Hierarchy Clips"), 0, IconType::object, subC);
    }
    g_animMenuArms.clear();                                                   // un submenu por armadura CON clips
    std::vector<Armature*> all; CollectArmatures(SceneCollection, all);
    for (size_t t=0;t<all.size();t++){
        Armature* arm = all[t]; if (arm->animations.empty()) continue;      // sin clips no aporta al selector
        int a = (int)g_animMenuArms.size(); g_animMenuArms.push_back(arm);
        PopupMenu* sub = AnimSubmenuPool(a+1); sub->Clear(); sub->action = menu->action;
        for (size_t c=0;c<arm->animations.size();c++)
            sub->Add(arm->animations[c] ? arm->animations[c]->name : std::string(T("Animation")),
                         ANIM_CLIP_BASE + a*ANIM_CLIP_STRIDE + (int)c, IconType::armature);
        menu->Add(arm->name, 0, IconType::armature, sub);
    }
    // un submenu por MALLA con vertex animations (idle/correr/caer de un personaje...):
    // elegir una la pone en el timeline (kind 3, el playhead aplica sus frames)
    g_animMenuMeshes.clear();
    std::vector<Mesh*> meshes; CollectMeshesAnim(SceneCollection, meshes);
    for (size_t t=0;t<meshes.size();t++){
        Mesh* mm = meshes[t];
        int a = (int)g_animMenuMeshes.size(); g_animMenuMeshes.push_back(mm);
        PopupMenu* sub = AnimSubmenuPool(1 + g_animMenuArms.size() + a);
        sub->Clear(); sub->action = menu->action;
        for (size_t c=0;c<mm->animations.size();c++)
            sub->Add(mm->animations[c] ? mm->animations[c]->name : std::string("Anim"),
                         ANIM_VERT_BASE + a*ANIM_CLIP_STRIDE + (int)c, IconType::mesh);
        menu->Add(mm->name, 0, IconType::mesh, sub);
    }
    // un submenu por MALLA con CLIPS DEL ARMATURE 2D (kind 4): las curvas por hueso del rig 2D.
    // Es una lista APARTE de la de vertex anims: una misma malla puede tener las dos cosas (UV morph
    // horneado + rig 2D con curvas) y son animaciones distintas.
    g_animMenu2D.clear(); g_animMenu2DArm.clear();
    std::vector<Mesh*> m2d; std::vector<int> m2dArm; CollectMeshes2D(SceneCollection, m2d, m2dArm);
    for (size_t t=0;t<m2d.size();t++){
        Mesh* mm = m2d[t];
        const Armature2D* arm = mm->armatures2d[m2dArm[t]];
        int a = (int)g_animMenu2D.size(); g_animMenu2D.push_back(mm); g_animMenu2DArm.push_back(m2dArm[t]);
        PopupMenu* sub = AnimSubmenuPool(1 + g_animMenuArms.size() + g_animMenuMeshes.size() + a);
        sub->Clear(); sub->action = menu->action;
        for (size_t c=0;c<arm->anims.size();c++)
            sub->Add(arm->anims[c] ? arm->anims[c]->name : std::string("Anim2D"),
                         ANIM_ARM2D_BASE + a*ANIM_CLIP_STRIDE + (int)c, IconType::armature);
        // el nombre dice la malla Y el rig 2D: una malla puede tener varios (curvas independientes)
        menu->Add(mm->name + " (" + arm->name + ")", 0, IconType::armature, sub);
    }
    // categoria FLIPBOOKS: los assets de flipbook CON NOMBRE de la escena (compartidos: varios
    // objetos usan el mismo). Elegir uno lo pone activo (kind 5) para editarlo; hay "New Flipbook" abajo.
    if (!SceneFlipbooks.empty()) {
        PopupMenu* subF = AnimSubmenuPool(1 + g_animMenuArms.size() + g_animMenuMeshes.size() + g_animMenu2D.size() + 1);
        subF->Clear(); subF->action = menu->action;
        for (size_t i = 0; i < SceneFlipbooks.size(); i++)
            subF->Add(SceneFlipbooks[i] ? SceneFlipbooks[i]->name : std::string("Flipbook"),
                          ANIM_FLIP_BASE + (int)i, IconType::texture);
        menu->Add(T("Flipbooks"), 0, IconType::texture, subF);
    }
    // ---- "Nueva animacion": CREAR desde el selector (antes solo se podia desde el panel, y una
    // malla sin animaciones ni siquiera aparecia aca -> no habia camino desde el timeline).
    // Cada item es EXPLICITO (no adivina por contexto como hacia el boton New de la tarjeta).
    {
        // (3 +: el 2 + es el de Flipbooks, que se armo arriba con el mismo pool)
        PopupMenu* subN = AnimSubmenuPool(3 + g_animMenuArms.size() + g_animMenuMeshes.size() + g_animMenu2D.size());
        subN->Clear(); subN->action = menu->action;
        subN->Add(T("Scene Animation"), ANIM_ID_NEW_SCENE, IconType::camera);
        // (cualquier objeto: una camara, una luz, un vacio con hijos, la raiz de un prefab...)
        if (ActiveObj && ActiveObj != SceneCollection) subN->Add(T("Hierarchy Clip"), ANIM_ID_NEW_CLIPOBJ, IconType::object);
        subN->Add(T("New Flipbook"), ANIM_ID_NEW_FLIP, IconType::texture);
        Mesh* mAct = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (mAct) subN->Add(T("Object Animation"), ANIM_ID_NEW_OBJECT, IconType::mesh);
        if (ActiveObj && ActiveObj->getType()==ObjectType::armature)
            subN->Add(T("Armature Animation"), ANIM_ID_NEW_ARM, IconType::armature);
        else if (ActiveAnimKind == 1 && ActiveAnimArm)
            subN->Add(T("Armature Animation"), ANIM_ID_NEW_ARM, IconType::armature);
        if (mAct && !mAct->Arm2DBones().empty())
            subN->Add(T("2D Armature Animation"), ANIM_ID_NEW_ARM2D, IconType::armature);
        menu->Add(T("New Animation"), 0, IconType::plus, subN);
    }
    AnimMenuMarkActive(menu);
}

// selecciona una VERTEX ANIM en el timeline (kind 3): el rango del timeline pasa a
// ser sus frames y el playhead manda sobre la malla (UpdateAnimations la saltea)
void AnimSelVertex(Mesh* m, int idx){
    if (!m || idx < 0 || idx >= (int)m->animations.size() || !m->animations[idx]) return;
    // Las filas de VERTICES/UV/NORMALES del dope se llaman "objvtx:<malla>" y NO dicen de que
    // vertex anim son (se resuelven por la ACTIVA al usarlas): pasar a OTRA anim con keyframes
    // elegidos aplicaria esa seleccion -mover / borrar / interpolar, y la tarjeta Keyframe- a
    // las poses de la otra. Se sueltan (ver DopeReleaseVertexAnim en Timeline.h).
    {
        VertexAnimationActive* vaAnt = FindTargetAnim(m);
        const bool same = (ActiveAnimKind == 3 && ActiveAnimMesh == m && vaAnt && vaAnt->currentAnim == idx);
        if (!same) DopeReleaseVertexAnim();
    }
    m->animations[idx]->target = m;   // las anims del .w3d traen target NULL (ApplyVertexFrame lo exige)
    ActiveAnimKind = 3; ActiveAnimMesh = m;
    AnimIsGame = false;
    VertexAnimationActive* va = FindTargetAnim(m);
    if (!va) { va = new VertexAnimationActive(m); VertexAnimationActives.push_back(va); }
    if (va) { va->currentAnim = va->nextAnim = idx; va->currentFrame = va->nextFrame = 0; va->blendStep = 0.0f; va->playFrame = (float)m->animations[idx]->startFrame; }
    // cargar el rango/fps PROPIOS de esta animacion (cada una los suyos)
    VertexAnimation* an = m->animations[idx];
    StartFrame = an->startFrame; EndFrame = an->endFrame; AnimFPS = an->fps;
    if (EndFrame < StartFrame) EndFrame = StartFrame;
    if (CurrentFrame < StartFrame || CurrentFrame > EndFrame) CurrentFrame = StartFrame;
    g_redraw = true;
}
// selecciona un CLIP DEL ARMATURE 2D en el timeline (kind 4): el rango del timeline pasa a ser el
// del clip y el playhead evalua las curvas por hueso (Armature2DEvaluate) -> el UV se deforma por
// SKINNING, no por la capa uv horneada. OJO: kind 4 NO congela UpdateAnimations de la escena (eso
// lo hace el kind 3 a proposito); un rig 2D animado convive con el resto del mundo.
// version que ademas ELIGE el armature 2D (arm) de la malla: el timeline muestra UN clip por vez,
// asi que seleccionar el clip de otro rig lo hace ACTIVO. AnimSelArm2D(m,idx) = el activo de ahora.
void AnimSelArm2D(Mesh* m, int idx);   // (definida justo abajo)
void AnimSelArm2DIn(Mesh* m, int arm, int idx){
    if (!m || arm < 0 || arm >= (int)m->armatures2d.size()) return;
    // aca el indice se escribe DIRECTO (y no por Arm2DSetActive) porque el AnimSelArm2D de abajo
    // carga el rango del clip 'idx' que se acaba de elegir, que es mas especifico: recargar antes
    // seria cargar el rango del clip que ESTABA activo en ese rig y pisarlo un renglon despues.
    // Todo OTRO camino que cambia el rig activo tiene que ir por Arm2DSetActive.
    m->armature2dActive = arm;
    AnimSelArm2D(m, idx);
}
void AnimSelArm2D(Mesh* m, int idx){
    if (!m || idx < 0 || idx >= (int)m->Arm2DAnims().size() || !m->Arm2DAnims()[idx]) return;
    ActiveAnimKind = 4; ActiveAnimMesh = m; m->Arm2DActiveAnim() = idx;
    AnimIsGame = false;
    Armature2DAnimation* c = m->Arm2DAnims()[idx];
    StartFrame = c->startFrame; EndFrame = c->endFrame; if (c->fps > 0) AnimFPS = c->fps;
    if (EndFrame < StartFrame) EndFrame = StartFrame;
    if (CurrentFrame < StartFrame || CurrentFrame > EndFrame) CurrentFrame = StartFrame;
    m->last2dFrame = -999999; m->last2dAnim = -999;   // forzar re-evaluacion del clip nuevo
    g_redraw = true;
}
// aplica la seleccion segun el id del menu (escena o clip de una armadura). La comparten la card y el timeline.
// al cambiar de animacion activa: invalidar pose+skin de TODA la escena para que la malla se deforme YA a la pose del
// frame actual (sin esperar al play). Cada armature re-evalua su pose; cada malla skinneada re-skinnea en el proximo render.
static void InvalidateSkinScene(){
    extern Object* SceneCollection;
    struct L { static void rec(Object* o){ if (!o) return;
        if (o->getType()==ObjectType::armature) ((Armature*)o)->lastPoseFrame = -999999;
        else if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o; if (m->skinArmature) m->lastSkinFrame = -999999; }
        for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i]); } };
    L::rec(SceneCollection);
    g_redraw = true;
}
void MixEnter();   // mas abajo (el modo Mix)
void AnimSelById(int id);
// el "Juego" del selector por su nombre (quien no conoce los ids del menu: el harness, las raices)
void AnimSelGame(){ AnimSelById(ANIM_ID_GAME); }
// en un JUEGO, el usuario ELIGIO una animacion de escena (uno de sus clips) en el selector: la sesion del .w3d la nombra
// para volver a ella al abrir. Una animacion de escena que quedo de fabrica en un juego (nunca se eligio) no cuenta: el
// juego abre en "Juego", como siempre (y su Play corre la simulacion, no el clip)
bool g_animPickedSceneInGame = false;
void AnimSelById(int id){
    if (id == ANIM_ID_GAME || id == ANIM_ID_MIX) g_animPickedSceneInGame = false;
    else if (id < ANIM_ID_MIX || id == ANIM_ID_NEW_SCENE || id == ANIM_ID_NEW_CLIPOBJ || id >= ANIM_HIER_BASE)
        g_animPickedSceneInGame = W3dActiveRootIsGame();
    // "Juego" en una ESCENA: no hay simulacion que mostrar (se convierte desde el selector de raiz)
    if (id == ANIM_ID_GAME && !W3dActiveRootIsGame() && ActiveAnimKind != 2){
        Notify(T("This is a scene: convert it to a game to simulate it"), true);
        return;
    }
    // elegir OTRA cosa que el Juego (Mix, una escena, un clip...) con la partida corriendo = STOP: el juego termina
    // (los objetos vuelven a como estaban) antes de pasar a editar esa animacion. Es lo mismo que el boton Stop.
    if (id != ANIM_ID_GAME){
        extern bool SimActive(); extern void SimStop();
        if (SimActive()) { SimStop(); PlayAnimation = false; }
        // un JUEGO que deja "Juego" para editar uno de sus CLIPS: la foto de su estado base (su frame 1),
        // para devolverselo al volver (el scrub del clip posa a los objetos)
        if (ActiveAnimKind == 2 && W3dActiveRootIsGame() && !W3dGameBaseHas()) W3dGameBaseSave();
    }
    if (id == ANIM_ID_MIX){ MixEnter(); return; }
    // elegir cualquier otra cosa SALE del Mix: las escenas mezcladas vuelven a su base
    if (g_animMix){ extern void W3dMixScenesRelease(); g_animMix = false; W3dMixScenesRelease(); }
    if (id == ANIM_ID_GAME){
        // el JUEGO: tiempo INFINITO (sin Fin, sin loop, sin keyframes); el PLAY corre la simulacion
        // de scripts y el cache rojo del viaje en el tiempo vive aca. Sus clips (animaciones de
        // escena, de armature...) se editan eligiendolos; volver aca devuelve su ESTADO BASE (frame 1).
        W3dGameBaseRestore();
        PlayAnimation = false;
        ActiveAnimKind = 2; AnimIsGame = true;
        StartFrame = 1;
        if (CurrentFrame < StartFrame) CurrentFrame = StartFrame;
        InvalidateSkinScene();
        return;
    }
    // ---- "Nueva animacion": CREAR (los ids van ANTES de las bases; ver ANIM_ID_NEW_*) ----
    if (id == ANIM_ID_NEW_SCENE){ AnimIsGame = false; UndoNewScene(); ActiveAnimKind = 0; ActiveAnimMesh = NULL;
                                   AnimLoadActiveRange(); InvalidateSkinScene(); return; }
    // un CLIP DE JERARQUIA nuevo del activo (en su biblioteca; si no tiene, una nueva con su nombre): vacio, y
    // queda ELEGIDO (los keyframes que se inserten, en el activo o en sus hijos, son suyos)
    if (id == ANIM_ID_NEW_CLIPOBJ){ AnimIsGame = false;
        if (!ActiveObj || ActiveObj == SceneCollection){ Notify(T("Select an object first"), true); return; }
        // Ctrl+Z en UN paso: el clip sale de la biblioteca y, si se le creo una, el objeto vuelve a no tener
        UndoGroupStart();
        if (!W3dHierAnimSet(ActiveObj)) UndoCaptureHierLibrary(ActiveObj);
        W3dClipHier* c = W3dHierNewClip(ActiveObj, "Clip");
        if (c) UndoClipAddedHier(W3dHierResource(ActiveObj), c, ActiveObj);
        UndoGroupEnd();
        const int idx = c ? W3dClipView(ActiveObj, c) : -1;
        if (idx >= 0){ ActiveAnimKind = 0; ActiveAnimMesh = NULL; ActiveAnimArm = NULL; SetActiveScene(idx);
                       AnimLoadActiveRange(); InvalidateSkinScene(); W3dResourcesViewInvalidate(); }
        return; }
    if (id == ANIM_ID_NEW_OBJECT){ AnimIsGame = false;
        extern void _NewVertexAnimationFwd(Mesh*);   // definida mas abajo (orden de declaracion)
        if (ActiveObj && ActiveObj->getType()==ObjectType::mesh) _NewVertexAnimationFwd((Mesh*)ActiveObj);
        else Notify(T("Object animation: meshes only for now"), true);
        return; }
    if (id == ANIM_ID_NEW_ARM){ AnimIsGame = false;
        Armature* a = (ActiveObj && ActiveObj->getType()==ObjectType::armature) ? (Armature*)ActiveObj : ActiveAnimArm;
        if (a){ CreateAnimation(a); ActiveAnimKind = 1; ActiveAnimArm = a; AnimLoadActiveRange(); InvalidateSkinScene(); }
        return; }
    if (id == ANIM_ID_NEW_ARM2D){ AnimIsGame = false;
        Mesh* m = (ActiveObj && ActiveObj->getType()==ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        if (m && !m->Arm2DBones().empty()){ Arm2DCreateAnimation(m); AnimSelArm2D(m, m->Arm2DActiveAnim()); }
        else Notify(T("2D armature animation: the mesh has no 2D armature"), true);
        return; }
    if (id == ANIM_ID_NEW_FLIP){ AnimIsGame = false;   // CREAR un flipbook con nombre y ponerlo activo
        g_flipActive = NewFlipbook("Flipbook"); ActiveAnimKind = 5; return; }
    AnimIsGame = false;
    if (id >= ANIM_HIER_BASE){    // un clip de jerarquia (la base mas alta de todas)
        AnimSelClipHier(id - ANIM_HIER_BASE);
        AnimLoadActiveRange();
        InvalidateSkinScene();
        return;
    }
    if (id >= ANIM_FLIP_BASE){   // seleccionar un flipbook (base MAS ALTA: va ANTES que las otras)
        int idx = id - ANIM_FLIP_BASE;
        if (idx >= 0 && idx < (int)SceneFlipbooks.size()){ ActiveAnimKind = 5; g_flipActive = SceneFlipbooks[idx]; }
        return;
    }
    if (id >= ANIM_ARM2D_BASE){
        int k = id - ANIM_ARM2D_BASE, mIdx = k / ANIM_CLIP_STRIDE, aIdx = k % ANIM_CLIP_STRIDE;
        if (mIdx >= 0 && mIdx < (int)g_animMenu2D.size()) AnimSelArm2DIn(g_animMenu2D[mIdx], g_animMenu2DArm[mIdx], aIdx);
        return;
    }
    if (id >= ANIM_VERT_BASE){
        int k = id - ANIM_VERT_BASE, mIdx = k / ANIM_CLIP_STRIDE, aIdx = k % ANIM_CLIP_STRIDE;
        if (mIdx >= 0 && mIdx < (int)g_animMenuMeshes.size())
            AnimSelVertex(g_animMenuMeshes[mIdx], aIdx);
        return;
    }
    if (id >= ANIM_CLIP_BASE){
        int k = id - ANIM_CLIP_BASE, armIdx = k / ANIM_CLIP_STRIDE, clipIdx = k % ANIM_CLIP_STRIDE;
        if (armIdx >= 0 && armIdx < (int)g_animMenuArms.size()){
            Armature* a = g_animMenuArms[armIdx];
            if (a && clipIdx >= 0 && clipIdx < (int)a->animations.size()){ ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = clipIdx; }
        }
    } else { ActiveAnimKind = 0; SetActiveScene(id); }
    AnimLoadActiveRange(); // Start/End/FPS propios de la animacion elegida
    InvalidateSkinScene(); // deformar la malla YA a la pose del frame actual (sin esperar al play)
}
// ----------------------------------------------------------------------------------
//  CICLO RAPIDO DEL SELECTOR (arriba/abajo con el foco sobre el boton de animacion del
//  timeline; pedido para el N95: cambiar de animacion SIN abrir el menu, para irlas
//  viendo una atras de otra -- abrir el menu, entrar a Escenas y buscar la siguiente
//  por CADA una era un dolor de cabeza).
//  La lista PLANA de ids reproduce el ORDEN del menu (escenas -> clips por armadura ->
//  anims de objeto por malla -> clips 2D -> flipbooks) y refresca los MISMOS registros
//  g_animMenu* que AnimSelById usa para resolver los ids (sin eso, ciclar sin haber
//  abierto nunca el menu dereferenciaria registros viejos o vacios).
//  "Juego" y "New Animation" quedan AFUERA a proposito: ciclar es para VER
//  animaciones, no para cambiar de modo ni crear cosas sin querer.
// ----------------------------------------------------------------------------------
static void AnimSelIdsPlanes(std::vector<int>& out){
    out.clear();
    InitSceneAnimations();
    // (las animaciones de escena y las vistas VIVAS de los clips de jerarquia; una huerfana no se ve)
    for (size_t i=0;i<SceneAnimations.size();i++)
        if (!SceneAnimations[i]->isClip || W3dClipViewLive((int)i)) out.push_back((int)i);
    g_animMenuArms.clear();
    std::vector<Armature*> all; CollectArmatures(SceneCollection, all);
    for (size_t t=0;t<all.size();t++){
        Armature* arm = all[t]; if (arm->animations.empty()) continue;
        int a = (int)g_animMenuArms.size(); g_animMenuArms.push_back(arm);
        for (size_t c=0;c<arm->animations.size();c++)
            out.push_back(ANIM_CLIP_BASE + a*ANIM_CLIP_STRIDE + (int)c);
    }
    g_animMenuMeshes.clear();
    std::vector<Mesh*> meshes; CollectMeshesAnim(SceneCollection, meshes);
    for (size_t t=0;t<meshes.size();t++){
        Mesh* mm = meshes[t];
        int a = (int)g_animMenuMeshes.size(); g_animMenuMeshes.push_back(mm);
        for (size_t c=0;c<mm->animations.size();c++)
            out.push_back(ANIM_VERT_BASE + a*ANIM_CLIP_STRIDE + (int)c);
    }
    g_animMenu2D.clear(); g_animMenu2DArm.clear();
    std::vector<Mesh*> m2d; std::vector<int> m2dArm; CollectMeshes2D(SceneCollection, m2d, m2dArm);
    for (size_t t=0;t<m2d.size();t++){
        Mesh* mm = m2d[t];
        const Armature2D* arm = mm->armatures2d[m2dArm[t]];
        int a = (int)g_animMenu2D.size(); g_animMenu2D.push_back(mm); g_animMenu2DArm.push_back(m2dArm[t]);
        for (size_t c=0;c<arm->anims.size();c++)
            out.push_back(ANIM_ARM2D_BASE + a*ANIM_CLIP_STRIDE + (int)c);
    }
    for (size_t i=0;i<SceneFlipbooks.size();i++) out.push_back(ANIM_FLIP_BASE + (int)i);
}

// el id del selector que corresponde a la seleccion ACTIVA (-1 = Juego / nada
// reconocible). Llamar DESPUES de AnimSelIdsPlanes: lee los registros recien
// refrescados (los punteros de la seleccion se buscan ahi por identidad).
static int CurrentAnimSelId(){
    if (g_animMix) return ANIM_ID_MIX;
    if (ActiveAnimKind == 1 && ActiveAnimArm){
        for (size_t a=0;a<g_animMenuArms.size();a++)
            if (g_animMenuArms[a] == ActiveAnimArm)
                return ANIM_CLIP_BASE + (int)a*ANIM_CLIP_STRIDE + ActiveAnimArm->activeAnim;
        return -1;
    }
    if (ActiveAnimKind == 3 && ActiveAnimMesh){
        VertexAnimationActive* va = FindTargetAnim(ActiveAnimMesh);
        if (!va || va->currentAnim < 0) return -1;
        for (size_t a=0;a<g_animMenuMeshes.size();a++)
            if (g_animMenuMeshes[a] == ActiveAnimMesh)
                return ANIM_VERT_BASE + (int)a*ANIM_CLIP_STRIDE + va->currentAnim;
        return -1;
    }
    if (ActiveAnimKind == 4 && ActiveAnimMesh){
        for (size_t a=0;a<g_animMenu2D.size();a++)
            if (g_animMenu2D[a] == ActiveAnimMesh &&
                g_animMenu2DArm[a] == ActiveAnimMesh->armature2dActive)
                return ANIM_ARM2D_BASE + (int)a*ANIM_CLIP_STRIDE + ActiveAnimMesh->Arm2DActiveAnim();
        return -1;
    }
    if (ActiveAnimKind == 5){
        for (size_t i=0;i<SceneFlipbooks.size();i++)
            if (SceneFlipbooks[i] == g_flipActive) return ANIM_FLIP_BASE + (int)i;
        return -1;
    }
    if (ActiveAnimKind == 0) return ActiveSceneAnim;
    return -1;
}

static bool SelectArmatureTimelineClip(Armature* arm, int clip) {
    if (clip < 0 || clip >= (int)arm->animations.size() || !arm->animations[clip]) return false;
    for (size_t i = 0; i < g_animMenuArms.size(); ++i) {
        if (g_animMenuArms[i] != arm) continue;
        AnimSelById(ANIM_CLIP_BASE + (int)i * ANIM_CLIP_STRIDE + clip);
        return true;
    }
    return false;
}

// Al posar desde una escena, abrir el clip que estaba reproduciéndose en la tira.
void AnimSelPoseClip(Armature* arm, bool fromScene) {
    if (!arm || arm->animations.empty() || (ActiveAnimKind == 1 && ActiveAnimArm == arm)) return;
    int clip = arm->activeAnim;
    int frame = CurrentFrame;
    if (fromScene && ActiveAnimKind == 0 && !g_animMix && ActiveSceneAnim >= 0 &&
        ActiveSceneAnim < (int)SceneAnimations.size()) {
        const SceneAnimation* scene = SceneAnimations[ActiveSceneAnim];
        if (scene && !scene->isClip) {
            for (size_t i = 0; i < scene->skeletons.size(); ++i) {
                const SceneAnimation::SkeletonTrack& track = scene->skeletons[i];
                if (!W3dSkeletonTrackIs(track.armature, arm)) continue;
                const int index = W3dArmatureClipByName(arm, track.clip);
                if (index < 0) break;
                const SkeletalAnimation* anim = arm->animations[index];
                const bool segment = track.clipStart <= track.clipEnd;
                frame = (int)floorf(W3dSkeletonTrackClipFrame(track.frame, track.scale, track.repeat,
                    segment ? track.clipStart : anim->startFrame,
                    segment ? track.clipEnd : anim->endFrame, (float)frame) + 0.5f);
                clip = index;
                break;
            }
        }
    }
    if (clip < 0 || clip >= (int)arm->animations.size()) clip = 0;
    std::vector<int> ids;
    AnimSelIdsPlanes(ids);
    if (SelectArmatureTimelineClip(arm, clip)) {
        CurrentFrame = (std::max)(StartFrame, frame);
        if (EndFrame >= StartFrame) CurrentFrame = (std::min)(EndFrame, CurrentFrame);
        PropertiesLayoutDirty = true;
    }
}

// LA SESION GUARDADA (import_w3d.cpp, al abrir): vuelve a poner en la linea de tiempo lo que se estaba editando, por
// el MISMO camino que elegirlo en el selector (rango, pose, salir del Mix...). tipo: 1 = el clip ACTIVO de un armature
// (su activeAnim ya vino en el archivo), 3 = la animacion 'clip' de una malla, 4 = el clip activo del armature 2D
// activo de una malla, 5 = el flipbook 'nombre'. false = ya no esta (queda la animacion de escena)
bool AnimSelRestore(int type, Object* o, const std::string& name, int clip){
    std::vector<int> ids; AnimSelIdsPlanes(ids);   // (refresca los registros g_animMenu* con los que se arma el id)
    if (type == 1 && o && o->getType() == ObjectType::armature){
        Armature* a = (Armature*)o;
        return SelectArmatureTimelineClip(a, a->activeAnim);
    }
    if (type == 3 && o && o->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)o;
        if (clip < 0 || clip >= (int)m->animations.size()) return false;
        for (size_t k=0;k<g_animMenuMeshes.size();k++)
            if (g_animMenuMeshes[k] == m){ AnimSelById(ANIM_VERT_BASE + (int)k*ANIM_CLIP_STRIDE + clip); return true; }
        return false;
    }
    if (type == 4 && o && o->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)o;
        for (size_t k=0;k<g_animMenu2D.size();k++)
            if (g_animMenu2D[k] == m && g_animMenu2DArm[k] == m->armature2dActive && m->Arm2DActiveAnim() >= 0){
                AnimSelById(ANIM_ARM2D_BASE + (int)k*ANIM_CLIP_STRIDE + m->Arm2DActiveAnim()); return true; }
        return false;
    }
    if (type == 5){
        for (size_t i=0;i<SceneFlipbooks.size();i++)
            if (SceneFlipbooks[i] && SceneFlipbooks[i]->name == name){ AnimSelById(ANIM_FLIP_BASE + (int)i); return true; }
        return false;
    }
    if (type == 10){   // la animacion de ESCENA activa de un juego (su indice ya lo repuso "animaciones"."activa")
        if (ActiveAnimKind == 0) return true;
        if (ActiveSceneAnim < 0 || ActiveSceneAnim >= (int)SceneAnimations.size()) return false;
        AnimSelById(ActiveSceneAnim);
        return ActiveAnimKind == 0;
    }
    return false;
}

// salta a la animacion siguiente (dir>0) o anterior (dir<0) del selector, con wrap.
// Va por AnimSelById: exactamente lo mismo que elegirla en el menu (rango, playhead,
// invalidacion de skin). Desde "Juego" (sin id) arranca por la primera/ultima.
void AnimSelCycle(int dir){
    std::vector<int> ids; AnimSelIdsPlanes(ids);
    if (ids.empty()) return;
    const int n = (int)ids.size();
    int idx = -1;
    { const int cur = CurrentAnimSelId();
      if (cur >= 0) for (int i=0;i<n;i++) if (ids[i] == cur){ idx = i; break; } }
    idx = (idx < 0) ? (dir >= 0 ? 0 : n-1) : (idx + (dir >= 0 ? 1 : -1) + n) % n;
    AnimSelById(ids[idx]);
    PropertiesLayoutDirty = true;
    g_redraw = true;
}

static void ActionPickedAnimSel(int id){ AnimSelById(id); PropertiesLayoutDirty = true; g_redraw = true; }
// hook de la LISTA de animaciones (PropList modo 5, tab Armature): al elegir un clip ahi, sincroniza la seleccion
// APP-WIDE (igual que el selector del timeline) + carga Start/End/FPS. Antes la lista solo cambiaba activeAnim y el
// timeline no se enteraba (bug: "el selector de animation no cambia la animacion del timeline").
static void SyncAnimClipFromList(Armature* a, int clipIdx){
    if (!a || clipIdx < 0 || clipIdx >= (int)a->animations.size()) return;
    ActiveAnimKind = 1; ActiveAnimArm = a; a->activeAnim = clipIdx;
    AnimLoadActiveRange(); InvalidateSkinScene();
    PropertiesLayoutDirty = true; g_redraw = true;
}
// ============================================================================
//  EL MIX DE ANIMACIONES (pestania Animacion). Modelo en el Core: Armature::capas (clips) y g_mixScenes
//  (animaciones de escena), g_animMix = el modo. La capa ELEGIDA es la que el timeline / dope sheet
//  muestran y editan: elegirla deja su clip (o su escena) como la animacion activa de siempre.
// ============================================================================
// 0 armature, 1 capa de armature, 2 "Escenas", 3 capa de escena, 4 raiz de CLIPS DE JERARQUIA, 5 capa de jerarquia
// (W3dHierRoot::capas, animation/W3dAnimSet.h: los clips que una raiz mezcla sobre si misma y sus hijos)
struct MixRow { int type; Armature* arm; int layer; Object* obj; MixRow() : type(0), arm(NULL), layer(-1), obj(NULL) {} };
static std::vector<MixRow> gMixRows;
static std::vector<Object*> gCollapsedMix;   // objetos plegados en el arbol
static bool gMixScenesCollapsed = false;
// la RAIZ cuya capa de jerarquia esta elegida (su W3dHierRoot::activeLayer); NULL = ninguna. Se valida contra el
// arbol (MixHierRootLive): nunca se desreferencia sin estar en la escena activa.
static Object* g_mixHierRoot = NULL;
static bool MixCollapsed(Object* o){ for (size_t i=0;i<gCollapsedMix.size();i++) if (gCollapsedMix[i]==o) return true; return false; }
static void CollectArmatures(Object* node, std::vector<Armature*>& out); // definida abajo
// las raices de la escena activa con CAPAS de clips de jerarquia (en el orden del arbol)
static void CollectRootsLayers(Object* node, std::vector<Object*>& out){
    if (!node) return;
    if (node != SceneCollection && node->clipsHier && !node->clipsHier->layers.empty()) out.push_back(node);
    for (size_t i = 0; i < node->Childrens.size(); i++) CollectRootsLayers(node->Childrens[i], out);
}
// idem con BIBLIOTECA (las que pueden sumar una capa: el menu Agregar)
static void CollectRootsHier(Object* node, std::vector<Object*>& out){
    if (!node) return;
    if (node != SceneCollection && W3dHierAnimSet(node) && !W3dHierAnimSet(node)->data.hierarchies.empty()) out.push_back(node);
    for (size_t i = 0; i < node->Childrens.size(); i++) CollectRootsHier(node->Childrens[i], out);
}
static bool MixHierRootLive(){
    if (!g_mixHierRoot) return false;
    std::vector<Object*> rs; CollectRootsLayers(SceneCollection, rs);
    for (size_t i = 0; i < rs.size(); i++) if (rs[i] == g_mixHierRoot) return true;
    g_mixHierRoot = NULL;
    return false;
}
// la capa de jerarquia elegida (NULL = ninguna); 'raiz' = su raiz
static W3dLayerAnim* MixLayerPickedHier(Object** root){
    if (root) *root = NULL;
    // (elegirla deja el timeline en su vista, kind 0: si despues se eligio un clip de armature, manda ese)
    if (g_mixActiveScene >= 0 || ActiveAnimKind != 0 || !MixHierRootLive()) return NULL;
    W3dHierRoot* j = g_mixHierRoot->clipsHier;
    if (j->activeLayer < 0 || j->activeLayer >= (int)j->layers.size()) return NULL;
    if (root) *root = g_mixHierRoot;
    return &j->layers[(size_t)j->activeLayer];
}
// la capa de jerarquia elegida pasa a editarse en el timeline: la VISTA de su clip (si es de la biblioteca de la raiz)
static void MixHierEdit(Object* root, const W3dLayerAnim& c){
    W3dClipHier* clip = root ? W3dHierClip(root, c.anim) : NULL;
    const int idx = clip ? W3dClipView(root, clip) : -1;
    if (idx >= 0) SetActiveScene(idx);
    ActiveAnimKind = 0; ActiveAnimArm = NULL; ActiveAnimMesh = NULL;
}
static void MixBuildRows(){
    gMixRows.clear();
    std::vector<Armature*> all; CollectArmatures(SceneCollection, all);
    for (size_t t=0;t<all.size();t++){
        Armature* a = all[t]; if (a->layers.empty()) continue;
        MixRow f; f.type = 0; f.arm = a; f.layer = -1; gMixRows.push_back(f);
        if (MixCollapsed(a)) continue;
        for (size_t k=0;k<a->layers.size();k++){ MixRow c; c.type = 1; c.arm = a; c.layer = (int)k; gMixRows.push_back(c); }
    }
    // las raices con CAPAS de clips de jerarquia, como los armatures (la raiz y debajo sus capas)
    std::vector<Object*> roots; CollectRootsLayers(SceneCollection, roots);
    for (size_t r=0;r<roots.size();r++){
        MixRow f; f.type = 4; f.obj = roots[r]; gMixRows.push_back(f);
        if (MixCollapsed(roots[r])) continue;
        for (size_t k=0;k<roots[r]->clipsHier->layers.size();k++){ MixRow c; c.type = 5; c.obj = roots[r]; c.layer = (int)k; gMixRows.push_back(c); }
    }
    if (!g_mixScenes.empty()){
        MixRow f; f.type = 2; f.arm = NULL; f.layer = -1; gMixRows.push_back(f);
        if (!gMixScenesCollapsed)
            for (size_t k=0;k<g_mixScenes.size();k++){ MixRow c; c.type = 3; c.arm = NULL; c.layer = (int)k; gMixRows.push_back(c); }
    }
}
// la capa de una fila (1, 3 o 5)
static W3dLayerAnim& MixRowLayer(const MixRow& f){
    if (f.type == 1) return f.arm->layers[f.layer];
    if (f.type == 5) return f.obj->clipsHier->layers[f.layer];
    return g_mixScenes[f.layer];
}
// la capa elegida (NULL = ninguna); 'arm' = su armature (NULL si es de escena o de jerarquia: MixLayerPickedHier)
static W3dLayerAnim* MixPickedLayer(Armature** arm){
    if (arm) *arm = NULL;
    if (g_mixActiveScene >= 0 && g_mixActiveScene < (int)g_mixScenes.size()) return &g_mixScenes[g_mixActiveScene];
    W3dLayerAnim* cj = MixLayerPickedHier(NULL);
    if (cj) return cj;
    Armature* a = (ActiveAnimKind == 1) ? ActiveAnimArm : NULL;
    if (a && a->activeLayer >= 0 && a->activeLayer < (int)a->layers.size()){ if (arm) *arm = a; return &a->layers[a->activeLayer]; }
    return NULL;
}
static int MixIconMode(int m){ return m == 1 ? (int)IconType::plus : m == 2 ? (int)IconType::minus : (int)IconType::equal; }
static std::string MixTextMode(int m){ return m == 1 ? T("Add") : m == 2 ? T("Subtract") : T("Mix"); }
static int  HookMixCount(){ MixBuildRows(); return (int)gMixRows.size(); }
static std::string HookMixText(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return std::string();
    const MixRow& f = gMixRows[i];
    if (f.type == 0) return f.arm->name;
    if (f.type == 4) return f.obj->name;
    if (f.type == 2) return T("Scenes");
    const W3dLayerAnim& c = MixRowLayer(f);
    char b[32]; snprintf(b, sizeof b, "  %d%%", (int)(c.influence + 0.5f));
    std::string t = c.anim + b;
    if (!c.bone.empty()) t += " [" + c.bone + "]";
    return t;
}
static int  CollapsedHookMix(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return -1;
    const MixRow& f = gMixRows[i];
    if (f.type == 0) return MixCollapsed(f.arm) ? 1 : 0;
    if (f.type == 4) return MixCollapsed(f.obj) ? 1 : 0;
    if (f.type == 2) return gMixScenesCollapsed ? 1 : 0;
    return -1;
}
static int  HookMixIcon(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return (int)IconType::armature;
    const MixRow& f = gMixRows[i];
    if (f.type == 0) return (int)IconType::armature;
    if (f.type == 4) return (int)IconType::object;
    if (f.type == 2) return (int)IconType::camera;
    // una capa: el icono de SU MODO (= mezclar, + sumar, - restar): se lee como se combina sin abrirla
    return MixIconMode(MixRowLayer(f).mode);
}
static int  HookMixLevel(int i){ return (i >= 0 && i < (int)gMixRows.size() && (gMixRows[i].type == 1 || gMixRows[i].type == 3 || gMixRows[i].type == 5)) ? 1 : 0; }
static int  HookMixEye(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return -1;
    const MixRow& f = gMixRows[i];
    if (f.type == 1 || f.type == 3 || f.type == 5) return MixRowLayer(f).visible ? 1 : 0;
    return -1;
}
static void MixApplyRange(){
    StartFrame = (int)g_mixStart; EndFrame = (int)g_mixEnd;
    if (CurrentFrame < StartFrame || CurrentFrame > EndFrame) CurrentFrame = StartFrame;
}
static void HookMixSelect(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return;
    const MixRow& f = gMixRows[i];
    if (f.type == 0){ // plegar / desplegar el objeto
        for (size_t k=0;k<gCollapsedMix.size();k++) if (gCollapsedMix[k]==f.arm){ gCollapsedMix.erase(gCollapsedMix.begin()+k); PropertiesLayoutDirty = true; g_redraw = true; return; }
        gCollapsedMix.push_back(f.arm); PropertiesLayoutDirty = true; g_redraw = true; return;
    }
    if (f.type == 4){ // plegar / desplegar la raiz
        for (size_t k=0;k<gCollapsedMix.size();k++) if (gCollapsedMix[k]==f.obj){ gCollapsedMix.erase(gCollapsedMix.begin()+k); PropertiesLayoutDirty = true; g_redraw = true; return; }
        gCollapsedMix.push_back(f.obj); PropertiesLayoutDirty = true; g_redraw = true; return;
    }
    if (f.type == 2){ gMixScenesCollapsed = !gMixScenesCollapsed; PropertiesLayoutDirty = true; g_redraw = true; return; }
    if (f.type == 1){
        // la capa elegida es la animacion ACTIVA del timeline: sus keyframes se ven y se editan
        Armature* a = f.arm; W3dLayerAnim& c = a->layers[f.layer];
        a->activeLayer = f.layer; g_mixActiveScene = -1; g_mixHierRoot = NULL;
        int ci = W3dLayerClip(a, c);
        ActiveAnimKind = 1; ActiveAnimArm = a; if (ci >= 0) a->activeAnim = ci;
    } else if (f.type == 5){
        // una capa de CLIP DE JERARQUIA: su clip se edita en su vista (sobre la raiz de la capa)
        f.obj->clipsHier->activeLayer = f.layer; g_mixActiveScene = -1; g_mixHierRoot = f.obj;
        MixHierEdit(f.obj, f.obj->clipsHier->layers[f.layer]);
    } else {
        g_mixHierRoot = NULL;
        g_mixActiveScene = f.layer;
        int idx = W3dAnimSceneIdx(g_mixScenes[f.layer].anim.c_str());
        if (idx >= 0) SetActiveScene(idx);
        ActiveAnimKind = 0;
    }
    MixApplyRange(); InvalidateSkinScene();
    PropertiesLayoutDirty = true; g_redraw = true;
}
static int  ActiveHookMix(){
    MixBuildRows();
    for (size_t i=0;i<gMixRows.size();i++){ const MixRow& f = gMixRows[i];
        if (f.type == 3 && f.layer == g_mixActiveScene) return (int)i;
        if (f.type == 5 && g_mixActiveScene < 0 && f.obj == g_mixHierRoot && f.layer == f.obj->clipsHier->activeLayer) return (int)i;
        if (f.type == 1 && g_mixActiveScene < 0 && !g_mixHierRoot && ActiveAnimKind == 1 && f.arm == ActiveAnimArm && f.layer == f.arm->activeLayer) return (int)i; }
    return -1;
}
// el OJO: click en la columna del icono de una fila de capa
static bool MixToggleEye(int i){
    if (i < 0 || i >= (int)gMixRows.size()) return false;
    const MixRow& f = gMixRows[i];
    if (f.type == 1 || f.type == 3 || f.type == 5){ W3dLayerAnim& c = MixRowLayer(f); c.visible = !c.visible; }
    else return false;
    InvalidateSkinScene(); g_redraw = true; return true;
}
struct MixHooksReg { MixHooksReg(){ MixRowsCount = HookMixCount; MixRowText = HookMixText; MixRowLevel = HookMixLevel;
                                   MixRowEye = HookMixEye; MixRowSelect = HookMixSelect; MixActiveRow = ActiveHookMix;
                                   MixCollapsedRow = CollapsedHookMix; MixRowIcon = HookMixIcon; } };
static MixHooksReg gMixHooksReg;

// entrar al modo Mix (el selector de animacion / la pestania)
void MixEnter(){
    g_animMix = true; AnimIsGame = false;
    if (ActiveAnimKind == 2 || ActiveAnimKind > 2) ActiveAnimKind = 0;
    MixApplyRange(); InvalidateSkinScene();
    PropertiesLayoutDirty = true; g_redraw = true;
}
// ---- Agregar: menu con los clips de cada armature y las animaciones de escena ----
static std::vector<Armature*> gMixAddArms;
static std::vector<Object*> gMixAddHier;      // las raices con biblioteca de clips de jerarquia (ids 700000 + r*1000 + k)
static std::vector<PopupMenu*> gMixAddSubs;
static PopupMenu* MenuMixAdd = NULL;
// suma una capa con el clip 'nombre' a la raiz y la deja ELEGIDA (sin undo: como las demas capas del Mix)
static void MixAddLayerHier(Object* root, const std::string& name){
    if (!root) return;
    if (!root->clipsHier) root->clipsHier = new W3dHierRoot();
    W3dLayerAnim c; c.anim = name; root->clipsHier->layers.push_back(c);
    root->clipsHier->activeLayer = (int)root->clipsHier->layers.size() - 1;
    W3dHierLayersChanged(root);
    g_mixActiveScene = -1; g_mixHierRoot = root;
    MixHierEdit(root, root->clipsHier->layers.back());
}
// el "Agregar" del Mix con un clip de jerarquia de esa raiz (el harness: sin abrir el menu)
static void ActionMixAddPicked(int id){
    if (id >= 700000){ // un clip de jerarquia de una raiz
        const int r = (id - 700000) / 1000, k = (id - 700000) % 1000;
        if (r < 0 || r >= (int)gMixAddHier.size()) return;
        const W3dAnimSet* set = W3dHierAnimSet(gMixAddHier[r]);
        if (!set || k < 0 || k >= (int)set->data.hierarchies.size()) return;
        MixAddLayerHier(gMixAddHier[r], set->data.hierarchies[k]->name);
    } else if (id >= 500000){ // escena
        int e = id - 500000; if (e < 0 || e >= (int)SceneAnimations.size()) return;
        W3dLayerAnim c; c.anim = SceneAnimations[e]->name; g_mixScenes.push_back(c);
        g_mixActiveScene = (int)g_mixScenes.size() - 1; g_mixHierRoot = NULL;
    } else {
        int a = id / 1000, k = id % 1000;
        if (a < 0 || a >= (int)gMixAddArms.size()) return;
        Armature* arm = gMixAddArms[a]; if (k < 0 || k >= (int)arm->animations.size()) return;
        W3dLayerAnim c; c.anim = arm->animations[k]->name; arm->layers.push_back(c);
        arm->activeLayer = (int)arm->layers.size() - 1; g_mixActiveScene = -1; g_mixHierRoot = NULL;
        ActiveAnimKind = 1; ActiveAnimArm = arm; arm->activeAnim = k;
    }
    if (!g_animMix) MixEnter();
    InvalidateSkinScene(); PropertiesLayoutDirty = true; g_redraw = true;
}
// arma el menu "Agregar" del Mix (lo abre ActionMixAdd; el harness lo recorre sin abrirlo)
static void BuildMenuMixAdd(){
    if (!MenuMixAdd){ MenuMixAdd = new PopupMenu(); MenuMixAdd->action = ActionMixAddPicked; }
    MenuMixAdd->Clear();
    MenuMixAdd->title = T("Add");
    gMixAddArms.clear(); CollectArmatures(SceneCollection, gMixAddArms);
    size_t n = 0;
    for (size_t a=0;a<gMixAddArms.size();a++){
        Armature* arm = gMixAddArms[a]; if (arm->animations.empty()) continue;
        if (gMixAddSubs.size() <= n) gMixAddSubs.push_back(new PopupMenu());
        PopupMenu* sub = gMixAddSubs[n++]; sub->Clear(); sub->action = ActionMixAddPicked;
        for (size_t k=0;k<arm->animations.size();k++) sub->Add(arm->animations[k]->name, (int)(a*1000 + k), IconType::armature);
        MenuMixAdd->Add(arm->name, 0, IconType::armature, sub);
    }
    // los CLIPS DE JERARQUIA de cada raiz con biblioteca (una capa que se mezcla sobre ella y sus hijos)
    gMixAddHier.clear(); CollectRootsHier(SceneCollection, gMixAddHier);
    for (size_t r=0;r<gMixAddHier.size() && r < 100;r++){
        const W3dAnimSet* set = W3dHierAnimSet(gMixAddHier[r]);
        if (gMixAddSubs.size() <= n) gMixAddSubs.push_back(new PopupMenu());
        PopupMenu* sub = gMixAddSubs[n++]; sub->Clear(); sub->action = ActionMixAddPicked;
        for (size_t k=0;k<set->data.hierarchies.size() && k < 1000;k++) sub->Add(set->data.hierarchies[k]->name, 700000 + (int)(r*1000 + k), IconType::object);
        MenuMixAdd->Add(gMixAddHier[r]->name, 0, IconType::object, sub);
    }
    InitSceneAnimations();
    if (gMixAddSubs.size() <= n) gMixAddSubs.push_back(new PopupMenu());
    PopupMenu* subE = gMixAddSubs[n++]; subE->Clear(); subE->action = ActionMixAddPicked;
    for (size_t e=0;e<SceneAnimations.size();e++){
        if (SceneAnimations[e]->isClip) continue;   // (las vistas de los clips de jerarquia van con su raiz, arriba)
        subE->Add(SceneAnimations[e]->name, 500000 + (int)e, IconType::camera);
    }
    MenuMixAdd->Add(T("Scenes"), 0, IconType::camera, subE);
}
static void ActionMixAdd(){
    if (!PropsActive || !PropsActive->propRowMix) return;
    BuildMenuMixAdd();
    OpenMenuUnderButton(MenuMixAdd, PropsActive->propRowMix->buttons[0]);
}
// el "Agregar" del Mix desde afuera (el harness): el submenu 'sub' (un armature, una raiz, "Scenes") y su item
bool PropsMixAddMenu(const std::string& sub, const std::string& item){
    BuildMenuMixAdd();
    for (size_t i = 0; i < MenuMixAdd->items.size(); i++){
        MenuItem* it = MenuMixAdd->items[i];
        if (!it || !it->submenu || (it->text != sub && it->text != T(sub.c_str()))) continue;
        for (size_t k = 0; k < it->submenu->items.size(); k++)
            if (it->submenu->items[k] && it->submenu->items[k]->text == item){ ActionMixAddPicked(it->submenu->items[k]->id); return true; }
    }
    return false;
}
static void ActionMixRemove(){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c) return;
    Object* rj = NULL;
    if (MixLayerPickedHier(&rj) == c && rj){
        W3dHierRoot* j = rj->clipsHier;
        j->layers.erase(j->layers.begin() + j->activeLayer);
        if (j->activeLayer >= (int)j->layers.size()) j->activeLayer = (int)j->layers.size() - 1;
        W3dHierLayersChanged(rj);
        W3dMixScenesRelease();   // (los nodos vuelven a su base: la mezcla se rearma sin esa capa)
        if (j->layers.empty()) g_mixHierRoot = NULL;
    } else if (a){ a->layers.erase(a->layers.begin() + a->activeLayer); if (a->activeLayer >= (int)a->layers.size()) a->activeLayer = (int)a->layers.size() - 1; }
    else { g_mixScenes.erase(g_mixScenes.begin() + g_mixActiveScene);
           extern void W3dMixScenesRelease(); W3dMixScenesRelease();
           if (g_mixActiveScene >= (int)g_mixScenes.size()) g_mixActiveScene = (int)g_mixScenes.size() - 1; }
    InvalidateSkinScene(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void MixMove(int d){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c) return;
    Object* rj = NULL;
    const bool hier = (MixLayerPickedHier(&rj) == c && rj);
    std::vector<W3dLayerAnim>& v = hier ? rj->clipsHier->layers : (a ? a->layers : g_mixScenes);
    int& i = hier ? rj->clipsHier->activeLayer : (a ? a->activeLayer : g_mixActiveScene);
    int j = i + d; if (j < 0 || j >= (int)v.size()) return;
    W3dLayerAnim t = v[i]; v[i] = v[j]; v[j] = t; i = j;
    InvalidateSkinScene(); PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionMixUpload(){ MixMove(-1); }
static void ActionMixLower(){ MixMove(+1); }
static void ActionLayerChange(){ InvalidateSkinScene(); g_redraw = true; }
// ---- la tarjeta Capa: animacion / modo / hueso (dropdowns) ----
static PopupMenu* MenuLayerAnim = NULL;
static void ActionLayerPickedAnim(int id){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c) return;
    Object* rj = NULL;
    if (MixLayerPickedHier(&rj) == c && rj){
        const W3dAnimSet* set = W3dHierAnimSet(rj);
        if (!set || id < 0 || id >= (int)set->data.hierarchies.size()) return;
        c->anim = set->data.hierarchies[id]->name; c->retClip = 0;
        W3dMixScenesRelease();
        MixHierEdit(rj, *c);
    } else if (a){ if (id < 0 || id >= (int)a->animations.size()) return; c->anim = a->animations[id]->name; c->clipCache = -1; a->activeAnim = id; }
    else { if (id < 0 || id >= (int)SceneAnimations.size()) return; c->anim = SceneAnimations[id]->name;
           extern void W3dMixScenesRelease(); W3dMixScenesRelease(); SetActiveScene(id); }
    ActionLayerChange(); PropertiesLayoutDirty = true;
}
static void ActionMenuLayerAnim(){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c || !PropsActive) return;
    if (!MenuLayerAnim){ MenuLayerAnim = new PopupMenu(); MenuLayerAnim->action = ActionLayerPickedAnim; }
    MenuLayerAnim->Clear();
    Object* rj = NULL;
    if (MixLayerPickedHier(&rj) == c && rj){
        const W3dAnimSet* set = W3dHierAnimSet(rj);
        for (size_t k=0; set && k<set->data.hierarchies.size(); k++) MenuLayerAnim->Add(set->data.hierarchies[k]->name, (int)k, IconType::object);
    }
    else if (a) for (size_t k=0;k<a->animations.size();k++) MenuLayerAnim->Add(a->animations[k]->name, (int)k, IconType::armature);
    else for (size_t e=0;e<SceneAnimations.size();e++) MenuLayerAnim->Add(SceneAnimations[e]->name, (int)e, IconType::camera);
    OpenMenuUnderButton(MenuLayerAnim, PropsActive->propLayerAnim->button);
}
static PopupMenu* MenuLayerMode = NULL;
static void ActionLayerPickedMode(int id){ W3dLayerAnim* c = MixPickedLayer(NULL); if (c && id >= 0 && id <= 2){ c->mode = id; ActionLayerChange(); } }
static void ActionMenuLayerMode(){
    if (!PropsActive || !MixPickedLayer(NULL)) return;
    if (!MenuLayerMode){ MenuLayerMode = new PopupMenu(); MenuLayerMode->action = ActionLayerPickedMode; }
    MenuLayerMode->Clear();
    for (int m = 0; m < 3; m++) MenuLayerMode->Add(MixTextMode(m), m, MixIconMode(m));
    OpenMenuUnderButton(MenuLayerMode, PropsActive->propLayerMode->button);
}
static PopupMenu* MenuLayerBone = NULL;
static void ActionLayerPickedBone(int id){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c || !a) return;
    c->bone = (id <= 0 || id - 1 >= (int)a->bones.size()) ? std::string() : a->bones[id - 1].name;
    ActionLayerChange();
}
static void ActionMenuLayerBone(){
    Armature* a = NULL; W3dLayerAnim* c = MixPickedLayer(&a); if (!c || !a || !PropsActive) return;
    if (!MenuLayerBone){ MenuLayerBone = new PopupMenu(); MenuLayerBone->action = ActionLayerPickedBone; }
    MenuLayerBone->Clear();
    MenuLayerBone->title = T("Bone");
    MenuLayerBone->Add(T("All"), 0, IconType::armature);
    for (size_t b=0;b<a->bones.size();b++) MenuLayerBone->Add(a->bones[b].name, 1 + (int)b);
    OpenMenuUnderButton(MenuLayerBone, PropsActive->propLayerBone->button);
}

static PopupMenu* MenuAnimSel = NULL;
static void ActionMenuAnimSel(){
    if (!PropsActive || !PropsActive->propBtnAnimSel) return;
    if (!MenuAnimSel){ MenuAnimSel = new PopupMenu(); MenuAnimSel->action = ActionPickedAnimSel; }
    BuildMenuAnim(MenuAnimSel);
    OpenMenuUnderButton(MenuAnimSel, PropsActive->propBtnAnimSel->button);
}
// crea una VERTEX ANIMATION nueva en la malla: su frame 1 es la malla COMO ESTA
// (despues se agregan frames con Insertar keyframe / Auto Key en Edit Mode)
static void NewVertexAnimation(Mesh* m);
void _NewVertexAnimationFwd(Mesh* m){ NewVertexAnimation(m); }
static void NewVertexAnimation(Mesh* m){
    if (!m || !m->vertex || m->vertexSize <= 0) return;
    // nombre UNICO (antes "Anim.%03d" con size()+1 SIN chequear: borrar una del medio repetia)
    const std::string name = m->FreeNameVertexAnim("Anim", -1);
    // La animacion nace VACIA: es un CONTENEDOR (puede tener frames de vertices Y/O curvas
    // de transform). NO se crea un frame de vertices automatico -desperdicia memoria (una
    // copia entera de la malla) si el usuario nunca hace vertex anim-. Los frames se agregan
    // recien al hacer "i"/Auto Key; si la anim nunca los tuvo, no los tiene y listo (no se
    // guardan). Igual con las curvas: aparecen al keyframear un transform.
    VertexAnimation* anim = new VertexAnimation(m, name);
    // capturar tambien las NORMALES en cada keyframe (si la malla las tiene): sin esto la
    // iluminacion de la pose deformada quedaba con las normales de reposo (se veia mal).
    anim->UseNormals = (m->normals != NULL);
    // UV: si la malla tiene coordenadas de textura, la anim PUEDE animarlas (UV morph),
    // pero en una curva SEPARADA de la de vertices: los keyframes de UV se insertan desde
    // el UV editor (VertexAnimInsertKeyframeUV) y solo esos frames traen la capa uv.
    anim->UseUV = (m->uv != NULL);
    NewActiveVertexAnimation(m, anim);   // agrega a m->animations + controlador
    AnimSelVertex(m, (int)m->animations.size() - 1);
    Notify(std::string(T("New Animation")) + ": " + name, false);
}
// La ANIMACION DEL OBJETO activa (kind 3), CREANDOLA si no hay ninguna: mismo patron que
// InsertKeyframeSkeleton (que crea el clip si el armature no tiene). Insertar un keyframe
// no puede ser un ERROR por "no elegiste nada": si el objeto activo es una malla valida se le
// crea la animacion y se sigue. Solo se avisa cuando NO hay objeto o no es una malla.
// Devuelve la malla lista para keyframear, o NULL (ya notifico).
static Mesh* AnimActiveObjectOrCreate(const char* thatFault){
    if (ActiveAnimKind == 3 && ActiveAnimMesh) return ActiveAnimMesh;
    // sin animacion del objeto elegida: crearla sobre la malla activa (o sobre la que se edita)
    Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
    if (!m && g_editMesh && g_editMesh->getType() == ObjectType::mesh) m = (Mesh*)g_editMesh;
    if (!m || !m->vertex || m->vertexSize <= 0){
        Notify(std::string(thatFault) + ": " + T("select a mesh object first"), true);
        return NULL;
    }
    NewVertexAnimation(m);                       // nace vacia + queda ACTIVA en el timeline
    return (ActiveAnimKind == 3 && ActiveAnimMesh) ? ActiveAnimMesh : NULL;
}
static void StoreMeshKeyframe(Mesh* m, VertexAnimation& anim, MeshKeyLayer layer, bool includeNormals, int frame, bool captureUndo = true) {
    if (layer == MeshKeyUV && !m->uv) { Notify(T("Insert UV keyframe: the mesh has no UV"), true); return; }
    if (layer == MeshKeyNormals && !m->normals) { Notify(T("Insert Keyframe: the mesh has no normals"), true); return; }
    const bool all = layer == MeshKeyAll;
    int interp = KfBezier;
    for (size_t i = 0; i < anim.frames.size(); ++i) {
        if (anim.frames[i]->frame == frame) { interp = anim.frames[i]->interp; break; }
    }
    anim.target = m;
    if (captureUndo) UndoKeyframesStart();
    VertexAnimSetKey(anim, frame,
        (all || layer == MeshKeyPositions) ? m->vertex : NULL,
        (all || layer == MeshKeyNormals || includeNormals) ? m->normals : NULL,
        (all || layer == MeshKeyUV) ? m->uv : NULL, interp);
    if (frame > EndFrame) { EndFrame = frame; anim.endFrame = EndFrame; }
    if (captureUndo) UndoKeyframesConfirm();
    ++m->skinGeomVersion;
    g_redraw = true;
}

static void VertexAnimInsertKeyframeLayer(MeshKeyLayer layer) {
    Mesh* m = AnimActiveObjectOrCreate(T("Insert Keyframe"));
    if (!m || !m->vertex || m->vertexSize <= 0) return;
    VertexAnimationActive* va = FindTargetAnim(m);
    if (!va || va->currentAnim < 0 || va->currentAnim >= (int)m->animations.size()) return;
    VertexAnimation* anim = m->animations[va->currentAnim];
    if (anim) StoreMeshKeyframe(m, *anim, layer, layer == MeshKeyPositions && anim->UseNormals, CurrentFrame);
}

void VertexAnimInsertKeyframe(){ VertexAnimInsertKeyframeLayer(MeshKeyPositions); }
void VertexAnimRepeatPositionKey(Mesh* m, VertexAnimation* anim, int frame) {
    if (std::find(m->animations.begin(), m->animations.end(), anim) != m->animations.end())
        StoreMeshKeyframe(m, *anim, MeshKeyPositions, anim->UseNormals, frame, false);
}
void VertexAnimInsertKeyframeUV(){ VertexAnimInsertKeyframeLayer(MeshKeyUV); }
void VertexAnimInsertKeyframeNormals(){ VertexAnimInsertKeyframeLayer(MeshKeyNormals); }

void EditMeshKeyframes(MeshKeyOperation op, MeshKeyLayer layer) {
    if (InteractionMode != EditMode || !g_editMesh || g_editMesh->getType() != ObjectType::mesh) return;
    Mesh* m = (Mesh*)g_editMesh;
    if (!m->vertex || m->vertexSize <= 0) return;
    const int frame = CurrentFrame;
    if (m->animations.empty()) {
        if (op != MeshKeyInsert) return;
        NewVertexAnimation(m);
    }
    VertexAnimationActive* va = FindTargetAnim(m);
    const int index = va && va->currentAnim >= 0 && va->currentAnim < (int)m->animations.size()
        ? va->currentAnim : 0;
    VertexAnimation* anim = m->animations[index];
    if (!anim) return;
    if (ActiveAnimKind != 3 || ActiveAnimMesh != m || !va || va->currentAnim != index) AnimSelVertex(m, index);
    CurrentFrame = frame; // Seleccionar otro clip puede llevar el cabezal al comienzo.
    anim->target = m;
    if (op == MeshKeyInsert) {
        StoreMeshKeyframe(m, *anim, layer, false, CurrentFrame);
        return;
    }
    UndoKeyframesStart();
    if (layer == MeshKeyAll && op == MeshKeyClear) {
        anim->FreeFrames();
        anim->frameCount = 0;
        anim->UseNormals = anim->UseUV = false;
    } else if (layer == MeshKeyAll) {
        if (VertexAnimDeleteFrame(*anim, frame)) {
            anim->UseNormals = anim->UseUV = false;
            for (size_t i = 0; i < anim->frames.size(); ++i) {
                if (anim->frames[i]->normals) anim->UseNormals = true;
                if (anim->frames[i]->uvs) anim->UseUV = true;
            }
        }
    } else if (op == MeshKeyDelete) {
        VertexAnimDeleteLayer(*anim, frame, layer);
    } else if (layer == MeshKeyNormals) {
        VertexAnimDeleteLayerNormals(*anim);
    } else {
        for (size_t i = anim->frames.size(); i-- > 0; )
            VertexAnimDeleteLayer(*anim, anim->frames[i]->frame, layer);
    }
    UndoKeyframesConfirm();
    ++m->skinGeomVersion;
    g_redraw = true;
}
// ---- BORRAR LA CAPA DE NORMALES de la vertex anim activa (menu Animation) ----
// Un modelo SIN ILUMINACION (estilo plataformas de PS1) no necesita normales animadas: son 3 bytes por vertice por
// keyframe de memoria y una interpolacion entera por cuadro reproducido. Al borrarlas, EvalVertexAnim ya no
// encuentra ningun frame con capa de normales y se saltea esa pasada por completo.
// FALLBACK del render: la malla se queda con SU array de normales (el estatico de siempre, mesh->normals). Como
// lo ultimo que quedo escrito ahi es la interpolacion del cuadro en el que estabas, se RECALCULAN desde la
// geometria actual para que sean coherentes y no una pose congelada a medias.
// OJO (asimetria a proposito): insertar keyframes de vertices captura normales solo si an->UseNormals, que esto
// apaga -> despues de borrar la capa, los keyframes nuevos ya no la vuelven a crear (que es justamente lo que se
// pidio: ahorrar procesamiento). Para volver atras, Ctrl+Z.
// ---- BORRAR UNA CAPA de la animacion de la malla activa (menu Animation > Delete Mesh Layer) ----
// capa: 0 vertices, 1 UV, 2 normales (las mismas de VertexAnimDeleteLayer). La capa sale de TODOS los frames; un frame
// que se queda sin capas se va, pero la animacion conserva siempre al menos uno (igual que borrar la fila en la
// linea de tiempo). Las normales tienen su borrado propio (VertexAnimDeleteLayerNormals).
void VertexAnimDeleteActiveLayer(int layer){
    // aca NO se auto-crea nada: borrar una capa de una animacion que no existe no tiene sentido.
    if (ActiveAnimKind != 3 || !ActiveAnimMesh){ Notify(T("Delete mesh layer: select an object animation in the timeline"), true); return; }
    Mesh* m = ActiveAnimMesh;
    VertexAnimationActive* va = FindTargetAnim(m);
    int ai = va ? va->currentAnim : -1;
    if (ai < 0 || ai >= (int)m->animations.size() || !m->animations[ai]) return;
    VertexAnimation* an = m->animations[ai];
    extern void UndoKeyframesStart(); extern void UndoKeyframesConfirm();
    UndoKeyframesStart();                       // Ctrl+Z: un paso de undo por operacion
    bool something = false;
    if (layer == 2) something = VertexAnimDeleteLayerNormals(*an);
    else for (size_t k = an->frames.size(); k-- > 0; ){
        VertexFrame* f = an->frames[k];
        if (!f || (layer == 0 ? !f->positions : !f->uvs)) continue;
        const int layers = (f->positions ? 1 : 0) + (f->uvs ? 1 : 0) + (f->normals ? 1 : 0);
        if (layers <= 1 && an->frames.size() <= 1) continue;   // dejar siempre un frame
        if (VertexAnimDeleteLayer(*an, f->frame, layer)) something = true;
    }
    UndoKeyframesConfirm();
    if (!something){ Notify(T("This animation has no keyframes in that layer"), true); return; }
    if (layer == 2 && m->normals) m->RecalculateNormals();  // normales ESTATICAS coherentes con la pose actual
    m->skinGeomVersion++;                         // re-subir el VBO
    Notify(T("Mesh layer deleted"), false);
    g_redraw = true;
}
void VertexAnimDeleteLayerActiveNormals(){ VertexAnimDeleteActiveLayer(2); }
// ---- tarjeta "Animacion" del OBJETO (pestania Objeto): las animaciones DEL objeto.
// Una animacion de objeto es un CONTENEDOR: hoy envuelve una vertex animation
// (mallas); a futuro suma canales de transform (mover/rotar/escalar), visible
// (curva 0/1) y mas parametros. Los clips de ARMATURE no van aca (son del hueso).
static void SyncAnimVertexFromList(Mesh* m, int idx){
    AnimSelVertex(m, idx);
    PropertiesLayoutDirty = true; g_redraw = true;
}
static int ActiveAnimMeshVertex(Mesh* m){
    if (ActiveAnimKind != 3 || ActiveAnimMesh != m) return -1;
    VertexAnimationActive* va = FindTargetAnim(m);
    return va ? va->currentAnim : -1;
}
static void ActionObjAnimNew(){
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh){
        extern void _NewVertexAnimationFwd(Mesh*);   // definida abajo (orden de declaracion)
        _NewVertexAnimationFwd((Mesh*)ActiveObj);
        PropertiesLayoutDirty = true; g_redraw = true;
        return;
    }
    // (el "(transform/visible: proximamente)" era mentira: las curvas de transform PROPIAS del
    // objeto ya existen -VertexAnimation::curvas, las usa ActiveCurves- desde hace rato)
    Notify(T("Object animation: meshes only for now"), true);
}
// borra la vertex anim ACTIVA de 'm' (la usan el boton de la tarjeta del objeto
// y el Delete de la tarjeta Animation cuando lo activo es una vertex anim)
static void DeleteVertexAnimOf(Mesh* m);
// el harness de tests aprieta el MISMO boton (mismo idiom que _NewVertexAnimationFwd)
void _DeleteVertexFwdAnim(Mesh* m){ DeleteVertexAnimOf(m); }
static void DeleteVertexAnimOf(Mesh* m){
    if (!m) return;
    VertexAnimationActive* va = FindTargetAnim(m);
    int i = va ? va->currentAnim : (m->animations.empty() ? -1 : 0);
    if (i < 0 || i >= (int)m->animations.size()) return;
    std::string name = m->animations[i] ? m->animations[i]->name : "anim";
    // ANTES de borrar: si la malla esta POSADA por la anim, vertex[] tiene la POSE y el reposo
    // vive en el keyframe base. Al borrar la anim se va la definicion de reposo, asi que esa pose
    // pasaria a ser LA GEOMETRIA del modelo (irreversible: el "-" no empuja paso de undo) y las
    // claves por posicion de sharp/seam quedarian huerfanas -> la primera edicion las poda todas
    // en silencio, y guardar antes de eso escribe la malla deformada y sin marcas.
    // Devolver el reposo ANTES del erase deja la malla como el usuario la modelo. Ver el bloque
    // de PruneMarksNoEdge en Mesh.h (invariante de POSE).
    if (m->PosedByVertexAnim()) {
        const GLfloat* rep = m->RestPositions();
        if (rep && rep != m->vertex && m->vertex && m->vertexSize > 0) {
            memcpy(m->vertex, rep, (size_t)m->vertexSize * 3 * sizeof(GLfloat));
            m->posedByAnim = false;
            m->skinGeomVersion++;
        }
    }
    // borrar CORRE los indices de la lista y el "-" de las vertex anims no empuja ningun paso
    // de undo: sin este aviso, el Ctrl+Z de un rename anterior escribia el nombre viejo encima
    // de la anim de al lado (los destinos van por (malla, lista, INDICE)). Ver Undo.h.
    UndoDeletedList(W3dDestLayerMesh(m, W3dRenameDest::VertAnim, i));
    delete m->animations[i];                       // libera los frames
    m->animations.erase(m->animations.begin() + i);
    // ...y las referencias INTERNAS de la lista a si misma: 'nextAnimation' es un INDICE a
    // Mesh::animations (la cadena "cuando termino esta, segui con aquella"), se GUARDA en el
    // .w3d ("proxima") y lo usa el runtime (VertexAnimation.cpp). Este erase CORRE los indices:
    // sin remapear, toda cadena que apuntaba mas arriba que 'i' pasaba a encadenar con la
    // animacion DE AL LADO, en silencio, y eso se guardaba. Es el mismo aviso que ya se le da al
    // undo y al dope, pero hacia adentro de la propia lista. El que apuntaba a la BORRADA queda
    // en -1 ("sin proxima"), el no-op seguro de siempre: inventarle otro destino seria encadenar
    // con una animacion que el usuario nunca eligio.
    for (size_t k = 0; k < m->animations.size(); k++) {
        VertexAnimation* a = m->animations[k]; if (!a) continue;
        if (a->nextAnimation == i)     a->nextAnimation = -1;
        else if (a->nextAnimation > i) a->nextAnimation--;
    }
    if (va){ if (va->currentAnim >= (int)m->animations.size()) va->currentAnim = (int)m->animations.size() - 1;
             va->nextAnim = va->currentAnim; va->currentFrame = va->nextFrame = 0; va->blendStep = 0; va->playFrame = 0.0f; }
    if (ActiveAnimKind == 3 && ActiveAnimMesh == m && m->animations.empty()){
        ActiveAnimKind = 0; ActiveAnimMesh = NULL;   // sin anims: volver a la escena
    }
    // la ACTIVA pasa a ser otra (o ninguna) y las claves del dope "objvtx:/objuv:/objnrm:" no
    // dicen de cual son -> se sueltan, o la 'X' del dope borraria poses de la anim de al lado
    DopeReleaseVertexAnim();
    Notify(T("Animation deleted: ") + name, false);
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionObjAnimDel(){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    DeleteVertexAnimOf((Mesh*)ActiveObj);
}
static void ActionAnimNewCard(){
    if (ActiveAnimKind == 5){   // FLIPBOOK activo: New crea OTRO flipbook con nombre
        g_flipActive = NewFlipbook("Flipbook");
        PropertiesLayoutDirty = true; g_redraw = true; return;
    }
    // clip del ARMATURE 2D activo: New crea OTRO clip del mismo rig 2D (no una vertex anim)
    if (ActiveAnimKind == 4 && ActiveAnimMesh && !ActiveAnimMesh->Arm2DBones().empty()){
        Mesh* m = ActiveAnimMesh;
        Arm2DCreateAnimation(m); AnimSelArm2D(m, m->Arm2DActiveAnim());
        PropertiesLayoutDirty = true; g_redraw = true;
        return;
    }
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh && ActiveAnimKind != 1){
        // con una MALLA seleccionada: New crea una VERTEX animation de esa malla
        NewVertexAnimation((Mesh*)ActiveObj);
        PropertiesLayoutDirty = true; g_redraw = true;
        return;
    }
    if (ActiveAnimKind == 1 && ActiveAnimArm){ CreateAnimation(ActiveAnimArm); InvalidateSkinScene(); } // nuevo clip (arranca en pose reset)
    else { UndoNewScene(); ActiveAnimKind = 0; }                         // nueva animacion de ESCENA (con undo)
    AnimLoadActiveRange(); // la animacion nueva arranca con su rango/fps por defecto
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionAnimDupCard(){ // Duplicate: copia el clip activo del armature (solo si hay clip)
    if (ActiveAnimKind == 4 && ActiveAnimMesh && ActiveAnimMesh->Arm2DActiveAnim() >= 0){
        Mesh* m = ActiveAnimMesh;
        Arm2DDuplicateActiveAnimation(m); AnimSelArm2D(m, m->Arm2DActiveAnim());
        PropertiesLayoutDirty = true; g_redraw = true;
        return;
    }
    if (ActiveAnimKind == 1 && ActiveAnimArm && ActiveAnimArm->activeAnim >= 0){
        DuplicateActiveAnimation(ActiveAnimArm); AnimLoadActiveRange();
    }
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionCardAnim(){
    if (ActiveAnimKind == 5){   // FLIPBOOK activo: Delete lo borra de la escena
        if (g_flipActive){ FlipbookDelete(g_flipActive);
            g_flipActive = SceneFlipbooks.empty() ? NULL : SceneFlipbooks[0];
            if (!g_flipActive) ActiveAnimKind = 0; }   // sin flipbooks -> volver a escena
        PropertiesLayoutDirty = true; g_redraw = true; return;
    }
    // vertex anim activa (kind 3): Delete borra ESA anim, como ya hacen New y
    // Rename con su rama kind 3. Antes caia a DeleteActiveScene y volaba una
    // animacion de ESCENA que no tenia nada que ver.
    if (ActiveAnimKind == 4 && ActiveAnimMesh){
        // clip del armature 2D: borra ESE clip (sin esto caia a DeleteActiveScene, como pasaba
        // antes con las vertex anims: volaba una animacion de escena que no tenia nada que ver)
        Mesh* m = ActiveAnimMesh;
        UndoDeleteClip2D(m);   // = Arm2DDeleteActiveAnimation + el remapeo de los indices (Undo.h)
        if (m->Arm2DAnims().empty()){ ActiveAnimKind = 0; ActiveAnimMesh = NULL; }
    }
    else if (ActiveAnimKind == 3 && ActiveAnimMesh){
        DeleteVertexAnimOf(ActiveAnimMesh);
    }
    else if (ActiveAnimKind == 1 && ActiveAnimArm){
        UndoDeleteClipArm(ActiveAnimArm);   // = DeleteActiveAnimation + el remapeo de los indices (Undo.h)
        if (ActiveAnimArm->animations.empty()){ ActiveAnimKind = 0; ActiveAnimArm = NULL; } // sin clips -> volver a escena
    } else UndoDeleteActiveScene();   // = DeleteActiveScene + el remapeo de los indices (Undo.h)
    AnimLoadActiveRange(); // cargar el rango/fps de la animacion que quedo activa
    PropertiesLayoutDirty = true; g_redraw = true;
}
// el harness de tests aprieta el MISMO boton "-" (mismo idiom que _DeleteVertexFwdAnim)
void _AnimOfCardFwd(){ ActionCardAnim(); }
static void ActionAnimRenameCard(){                                          // renombra la animacion activa in-place
    if (!PropsActive || !PropsActive->propBtnAnimRename) return;
    if (ActiveAnimKind == 5 && g_flipActive){   // FLIPBOOK activo: renombrar el asset in-place
        RenameStart(PropsActive->propBtnAnimRename->button, &g_flipActive->name, NULL, NULL, NULL); return;
    }
    // TODOS los clips viven en un vector<T*> y se BORRAN con el "-" de esta misma tarjeta
    // (ActionCardAnim, aca arriba): el destino del undo va por (dueno, indice), nunca por
    // puntero, o el Ctrl+Z siguiente escribia en el clip liberado. Ver W3dRenameDest en Undo.h.
    if (ActiveAnimKind == 4 && ActiveAnimMesh){
        Armature2D* arm = ActiveAnimMesh->Arm2DActiveP();
        Armature2DAnimation* c2 = Arm2DActiveClip(ActiveAnimMesh);
        if (c2 && arm){
            const W3dRenameDest dest = W3dDestClip2D(ActiveAnimMesh, arm, arm->activeAnim);
            RenameStart(PropsActive->propBtnAnimRename->button, &c2->name, UniqAnim2D, NULL, &dest); return;
        }
    }
    if (ActiveAnimKind == 3 && ActiveAnimMesh) {
        VertexAnimationActive* va = FindTargetAnim(ActiveAnimMesh);
        int i = va ? va->currentAnim : -1;
        if (i >= 0 && i < (int)ActiveAnimMesh->animations.size() && ActiveAnimMesh->animations[i]) {
            const W3dRenameDest dest = W3dDestLayerMesh(ActiveAnimMesh, W3dRenameDest::VertAnim, i);
            RenameStart(PropsActive->propBtnAnimRename->button, &ActiveAnimMesh->animations[i]->name,
                          UniqVertexAnim, NULL, &dest);
            return;
        }
    }
    if (ActiveAnimKind == 1 && ActiveAnimArm &&
        ActiveAnimArm->activeAnim >= 0 && ActiveAnimArm->activeAnim < (int)ActiveAnimArm->animations.size()) {
        W3dOwnArmatureAnims(ActiveAnimArm);   // idem el rename de la tarjeta del armature: el puntero, de un clip PROPIO
        const W3dRenameDest dest = W3dDestClipArm(ActiveAnimArm, ActiveAnimArm->activeAnim);
        RenameStart(PropsActive->propBtnAnimRename->button, &ActiveAnimArm->animations[ActiveAnimArm->activeAnim]->name,
                      UniqAnim, NULL, &dest);
    }
    else { InitSceneAnimations();
           const W3dRenameDest dest = W3dDestGlobal(W3dRenameDest::SceneAnimG, ActiveSceneAnim);
           RenameStart(PropsActive->propBtnAnimRename->button, &SceneAnimations[ActiveSceneAnim]->name,
                         UniqSceneAnim, NULL, &dest); }
}
// ARMATURE / Pose Mode: transform del HUESO activo. Los campos PropFloat escriben en estos mirrors; el callback los
// vuelca a restT/restR/restS del hueso (la pose de rest, que es la que se ve cuando el clip activo no anima ese hueso).
static float g_bonePosX=0, g_bonePosY=0, g_bonePosZ=0;
static float g_boneRotX=0, g_boneRotY=0, g_boneRotZ=0;
static float g_boneSclX=1, g_boneSclY=1, g_boneSclZ=1;
static W3dBone* ActiveBoneUI(){
    Armature* a = ActiveArm();
    if (!a || a->activeBone < 0 || a->activeBone >= (int)a->bones.size()) return NULL;
    return &a->bones[a->activeBone];
}
// ===== NOMBRE del hueso activo (tarjeta Bones): fila "Name" con el cuadro editable a la derecha
// (mismo patron inline que el Name del objeto). Al PERDER el foco commitea: BoneRename uniquifica,
// renombra el VERTEX GROUP asociado en las mallas del rig (binding POR NOMBRE) y empuja su undo. =====
static bool g_boneMulti = false;
static float g_shapeScale = 1.f;
static const char* const boneDisplays[] = {"Wire", "Octahedral", "B-Bone"};
static PopupMenu *boneDisplayMenu=NULL, *boneShapeMenu=NULL;
static std::vector<Object*> boneShapeOptions;

static void SetArmDisplay(int id) {
    Armature* a=ActiveArm();
    if (!a || id<0 || id>2 || a->display==id) return;
    UndoBoneDisplayCapture(a); a->display=(Armature::Display)id; g_redraw=true;
}
static void MenuArmDisplay() {
    if (!boneDisplayMenu) {boneDisplayMenu=new PopupMenu(); boneDisplayMenu->action=SetArmDisplay;}
    boneDisplayMenu->Clear(); boneDisplayMenu->title=T("Display As");
    for (int i=0;i<3;++i) boneDisplayMenu->Add(T(boneDisplays[i]),i);
    OpenMenuUnderButton(boneDisplayMenu,PropsActive->propDisplayAs->button);
}
static void SetBoneShape(int id) {
    Armature* a=ActiveArm(); const std::vector<int> ids=PropertyBones(a);
    if (ids.empty() || id<0 || id>(int)boneShapeOptions.size()) return;
    Object* o=id ? boneShapeOptions[id-1] : NULL;
    if (o && !ConstraintLiveCandidate(o)) return;
    UndoBoneDisplayCapture(a);
    for (size_t i=0;i<ids.size();++i) {
        W3dBone& b=a->bones[ids[i]];
        b.displayShape=o; b.displayShapeName=o ? o->name : "";
    }
    g_redraw=true;
}
static void CollectBoneShapes(Object* o) {
    if (!o) return;
    if (o->getType()==ObjectType::empty || o->getType()==ObjectType::mesh) {
        boneShapeOptions.push_back(o);
        boneShapeMenu->Add(o->name,(int)boneShapeOptions.size());
    }
    for (size_t i=0;i<o->Childrens.size();++i) CollectBoneShapes(o->Childrens[i]);
}
static void MenuBoneShape() {
    if (!boneShapeMenu) {boneShapeMenu=new PopupMenu(); boneShapeMenu->action=SetBoneShape;}
    boneShapeMenu->Clear(); boneShapeMenu->title=T("Custom Shape");
    boneShapeMenu->Add(T("None"),0); boneShapeOptions.clear(); CollectBoneShapes(SceneCollection);
    OpenMenuUnderButton(boneShapeMenu,PropsActive->propBoneShape->button);
}
static void SetBoneScale() {
    Armature* a=ActiveArm(); const std::vector<int> ids=PropertyBones(a);
    for (size_t i=0;i<ids.size();++i) a->bones[ids[i]].displayScale=g_shapeScale;
    g_redraw=true;
}
static void BeforeShapeScale(PropertieBase*) { if (Armature* a=ActiveArm()) UndoBoneDisplayCapture(a); }
static void BeforeBonePose(PropertieBase*) { if (Armature* a=ActiveArm()) UndoPoseStart(a); }

static Armature* g_boneArmName = NULL;   // capturados al ENFOCAR (si el hueso activo cambia mientras
static std::vector<int> boneNameSelection;
static int       g_boneNameIdx = -1;     // se tipea, el commit va al hueso que se estaba editando)
static void SyncBoneName(Properties* p){
    if (!p || !p->propBoneName) return;
    Armature* a = ActiveArm();
    W3dBone* b = ActiveBoneUI();
    PropText* pt = p->propBoneName;
    bool focus = (g_activeTextField == &pt->field);
    if (focus && g_boneNameIdx < 0 && a && b){ g_boneArmName = a; g_boneNameIdx = a->activeBone; boneNameSelection=PropertyBones(a); }
    if (!focus && g_boneNameIdx >= 0){        // termino de editar -> commit (hueso + vertex group)
        Armature* ea = g_boneArmName; int ei = g_boneNameIdx;
        g_boneArmName = NULL; g_boneNameIdx = -1;
        if (ea && ei >= 0 && ei < (int)ea->bones.size() && !pt->field.text.empty())
        {
            if (pt->field.text != "-") {
                UndoGroupStart();
                for (size_t i=0;i<boneNameSelection.size();++i)
                    BoneRename(ea,boneNameSelection[i],pt->field.text);
                UndoGroupSequentialEnd();
            }
        }   // uniquifica + vgroups + undo + notificacion
    }
    // sync display cuando NO se edita (solo si cambio, para no redibujar infinito)
    const std::string show = PropertyBones(a).size()>1 ? "-" : b ? b->name : std::string("");
    if (!focus && pt->field.text != show){ pt->field.SetText(show); g_redraw = true; }
    pt->hidden = (b == NULL);
}
// ===== PADRE del hueso activo (tarjeta Bones): desplegable "None" + los demas huesos del armature,
// excluyendo al propio y a sus DESCENDIENTES (no se pueden armar ciclos). Elegir re-parenta con undo. =====
static PopupMenu* MenuBoneParent = NULL;
static void ActionPickedBoneParent(int id){
    Armature* a = ActiveArm();
    if (!a || a->activeBone < 0 || a->activeBone >= (int)a->bones.size()) return;
    const std::vector<int> ids=PropertyBones(a);
    for (size_t k=0;k<ids.size();++k) if (id && BoneIsDescendant(a,ids[k],id-1)) return;
    UndoGroupStart();
    for (size_t k=0;k<ids.size();++k) BoneReparent(a,ids[k],id-1);
    UndoGroupSequentialEnd(); // id 0 = None (-1); 1+i = hueso i. Valida ciclos adentro.
}
static void ActionMenuBoneParent(){
    Armature* a = ActiveArm();
    W3dBone* b = ActiveBoneUI();
    if (!a || !b || !PropsActive || !PropsActive->propBoneParent) return;
    if (!MenuBoneParent){ MenuBoneParent = new PopupMenu(); MenuBoneParent->action = ActionPickedBoneParent; }
    MenuBoneParent->Clear();
    MenuBoneParent->title = T("Parent");
    MenuBoneParent->Add(T("None"), 0);
    const std::vector<int> ids=PropertyBones(a);
    for (size_t i = 0; i < a->bones.size(); i++){
        bool cycle=false;
        for (size_t k=0;k<ids.size();++k) if (BoneIsDescendant(a,ids[k],(int)i)) cycle=true;
        if (cycle) continue; // el propio hueso y sus descendientes
        MenuBoneParent->Add(a->bones[i].name, (int)i + 1);
    }
    OpenMenuUnderButton(MenuBoneParent, PropsActive->propBoneParent->button);
}
// ===== checkbox "Connected" del hueso activo (tarjeta Bones): es el MISMO flag 'conectado' que
// operan el Ctrl+P > Connected y el Alt+P > Disconnect Bone -> un solo camino (BoneSetConnected,
// con undo). TILDADO = head soldado al tail del padre (mover uno mueve al otro); tildarlo estando
// separado MUEVE el hueso para pegarlo. DESTILDADO = emparentado pero suelto (linea punteada).
// El mirror lo refresca UpdateTabs por frame; sin padre la fila se oculta. =====
static bool g_boneConnected = false;
static void ActionBoneConnected(){
    Armature* a = ActiveArm();
    if (!a || a->activeBone < 0 || a->activeBone >= (int)a->bones.size()) return;
    const std::vector<int> ids=PropertyBones(a);
    UndoGroupStart();
    for (size_t k=0;k<ids.size();++k) BoneSetConnected(a,ids[k],g_boneConnected);
    UndoGroupSequentialEnd(); // no se pudo (sin padre): revertir el tilde
}
// marca la pose como editada (para re-FK sin refrescar desde la curva) e invalida el skin de las mallas que usan
// este armature (sino, al posar en el MISMO frame, SkinMesh cortaria por lastSkinFrame y no se veria el cambio).
static void InvalidatePoseYSkin(Armature* a){
    if (!a) return;
    a->poseDirty = true;
    extern Object* SceneCollection; // ojo: es global del core
    struct L { static void rec(Object* o, Armature* arm){ if (!o) return;
        if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o; if (m->skinArmature==arm) m->lastSkinFrame=-999999; }
        for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], arm); } };
    L::rec(SceneCollection, a);
}
static float* const bonePoseValues[]={&g_bonePosX,&g_bonePosY,&g_bonePosZ,&g_boneRotX,&g_boneRotY,&g_boneRotZ,&g_boneSclX,&g_boneSclY,&g_boneSclZ};
static float& BonePoseValue(W3dBone& b, int field) {
    return (field<3 ? b.poseT : field<6 ? b.poseR : b.poseS)[field%3];
}
template<int field> static void SetBonePoseValue() {
    Armature* a=ActiveArm(); const std::vector<int> ids=PropertyBones(a);
    for (size_t k=0;k<ids.size();++k) BonePoseValue(a->bones[ids[k]],field)=*bonePoseValues[field];
    InvalidatePoseYSkin(a); UndoPoseConfirm(); g_redraw=true;
}
// ===== SHAPE KEYS (expresiones): un deslizador 0..1 por forma de la malla activa (Mesh::shapeKeys) =====
static const int SHAPE_ROWS = 64;
static float g_shapeVal[SHAPE_ROWS];
static PropFloat* g_pShape[SHAPE_ROWS];
static PropButton* g_pShapeReset = NULL;
static GroupPropertie* g_propShapes = NULL;
static Mesh* g_shapeMesh = NULL;
static Mesh* ShapeMesh(){
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? static_cast<Mesh*>(ActiveObj) : NULL;
}
static void ActionShapeWeights(){
    Mesh* m = ShapeMesh(); if (!m || m != g_shapeMesh) return;
    for (int k = 0; k < (int)m->shapeKeys.size() && k < SHAPE_ROWS; k++) m->SetShapeWeight(k, g_shapeVal[k]);
    g_redraw = true;
}
static void ActionShapeReset(){
    Mesh* m = ShapeMesh(); if (!m) return;
    for (int k = 0; k < (int)m->shapeKeys.size(); k++) m->SetShapeWeight(k, 0.0f);
    for (int k = 0; k < SHAPE_ROWS; k++) g_shapeVal[k] = 0.0f;
    g_redraw = true;
}
static void SyncShapePanel(bool show){
    if (!g_propShapes) return;
    Mesh* m = show ? ShapeMesh() : NULL;
    const bool vis = m && !m->shapeKeys.empty();
    g_propShapes->visible = vis;
    if (!vis) { g_shapeMesh = NULL; return; }
    const int n = (int)m->shapeKeys.size();
    for (int k = 0; k < SHAPE_ROWS; k++) {
        g_pShape[k]->value = (k < n) ? &g_shapeVal[k] : NULL;
        if (k >= n) continue;
        const std::string& full = m->shapeKeys[k].name;   // "blendShape1.blink" -> "blink"
        const size_t dot = full.rfind('.');
        const std::string label = (dot != std::string::npos && dot + 1 < full.size()) ? full.substr(dot + 1) : full;
        if (g_pShape[k]->name != label) { g_pShape[k]->name = label; PropertiesLayoutDirty = true; }
        const float w = (k < (int)m->shapeWeights.size()) ? m->shapeWeights[k] : 0.0f;
        if (m != g_shapeMesh || g_shapeVal[k] != w) g_shapeVal[k] = w;
    }
    if (m != g_shapeMesh) { g_shapeMesh = m; PropertiesLayoutDirty = true; }
}

// ===== SPRING BONES (pelo/ropa): los datos viven en animation/W3dSpring.h (tabla por nombre de hueso). Solo rigs
// glTF/autorados (skinGltf). Los campos son los de VRM. Filas 0-3 = resorte, 4-5 = collider propio, 6-8 = direccion de la gravedad. =====
static bool  g_spOn = false;
static float g_spStiff = 1.0f, g_spDrag = 0.4f, g_spGrav = 0.0f, g_spHit = 0.02f, g_spColR = 0.0f, g_spColAt = 0.0f;
static float g_spGX = 0.0f, g_spGY = -1.0f, g_spGZ = 0.0f;
static PropBool*  g_pSpOn = NULL;
static PropFloat*  g_pSpF[9];
static PropButton* g_pSpReset = NULL;           // (value=NULL oculta una fila PropFloat; hidden, un boton)
static PropButton* g_pSpChildren = NULL;
static float* const g_spVal[9] = { &g_spStiff, &g_spDrag, &g_spGrav, &g_spHit, &g_spColR, &g_spColAt, &g_spGX, &g_spGY, &g_spGZ };
// DESHACER: los deslizadores disparan onChange sin parar; un paso por gesto (el estado de ANTES, tomado si pasaron >700 ms
// desde la ultima edicion de este armature). Los springs viajan con el snapshot de huesos (BonesUndo).
static void SpringUndoStep(Armature* a){
    static Armature* lastA = NULL; static Uint32 lastT = 0;
    const Uint32 now = SDL_GetTicks();
    if (lastA != a || now - lastT > 700) UndoBonesCapture(a);
    lastA = a; lastT = now;
}
static float& SpringField(W3dSpringParams& p,int index) {
    switch (index) {
        case 0:return p.stiffness; case 1:return p.drag; case 2:return p.gravityPower;
        case 3:return p.hitRadius; case 4:return p.colRadius; case 5:return p.colAt;
        default:return p.gravityDir[index-6];
    }
}
template<int field> static void SetSpringField(){
    Armature* a=ActiveArm(); const std::vector<int> ids=PropertyBones(a);
    if (ids.empty()) return;
    SpringUndoStep(a);
    for (size_t i=0;i<ids.size();++i) {
        const std::string& name=a->bones[ids[i]].name;
        W3dSpringParams* p=W3dSpringGet(a,name,true);
        if (field<0) p->enabled=g_spOn;
        else SpringField(*p,field)=*g_spVal[field];
        if (!p->enabled && p->colRadius<=0) W3dSpringRemove(a,name);
    }
    W3dSpringWake(a); a->poseDirty=true; g_redraw=true;
}
static void ActionSpringReset(){
    Armature* a = ActiveArm(); if (!a) return;
    W3dSpringReset(a); a->poseDirty = true; g_redraw = true;
}
// copia los parametros del hueso activo a TODOS sus descendientes (armar un mechon o una falda de una vez)
static void ActionSpringChildren(){
    Armature* a = ActiveArm();
    if (!a || a->activeBone < 0 || a->activeBone >= (int)a->bones.size() || !W3dSpringFind(a, a->bones[a->activeBone].name)) return;
    UndoBonesCapture(a);
    const int n = W3dSpringApplyToChildren(a, a->activeBone);
    a->poseDirty = true; g_redraw = true;
    char b[96]; snprintf(b, sizeof b, T("Spring settings copied to %d bone(s)"), n); Notify(b, false);
}
static void SyncFieldsSpring(){
    Armature* a = ActiveArm();
    const W3dSpringParams* p = (a && a->activeBone >= 0 && a->activeBone < (int)a->bones.size())
                             ? W3dSpringFind(a, a->bones[a->activeBone].name) : NULL;
    W3dSpringParams d; if (!p) p = &d;
    g_spOn = p->enabled; g_spStiff = p->stiffness; g_spDrag = p->drag; g_spGrav = p->gravityPower;
    g_spHit = p->hitRadius; g_spColR = p->colRadius; g_spColAt = p->colAt;
    g_spGX = p->gravityDir.x; g_spGY = p->gravityDir.y; g_spGZ = p->gravityDir.z;
}
// mirrors <- hueso activo (Rebind / cambio de seleccion): los campos muestran la POSE actual del hueso elegido.
static void SyncFieldsBone(){
    SyncFieldsSpring();
    W3dBone* b = ActiveBoneUI();
    if (!b) { g_bonePosX=g_bonePosY=g_bonePosZ=0; g_boneRotX=g_boneRotY=g_boneRotZ=0; g_boneSclX=g_boneSclY=g_boneSclZ=1; return; }
    g_bonePosX=b->poseT.x; g_bonePosY=b->poseT.y; g_bonePosZ=b->poseT.z;
    g_boneRotX=b->poseR.x; g_boneRotY=b->poseR.y; g_boneRotZ=b->poseR.z;
    g_boneSclX=b->poseS.x; g_boneSclY=b->poseS.y; g_boneSclZ=b->poseS.z;
}
// ============================================================================
//  Tarjeta "ARMATURE 2D" (rigs 2D del MESH, Mesh::armatures2d). Visible mientras algun editor UV
//  esta en Edit Bones / Pose / MODO OBJETO (UVEditorWithRig2D) con la malla activa en Edit Mode.
//  Las filas de HUESO (lista de huesos, Name, Parent, Connected, Pos/Rot/Scale) SOLO aparecen en
//  Edit Bones/Pose (Bones2DMeshUI); en modo objeto queda la lista de ARMATURES con Add/Rename/
//  Delete, que es lo que ese modo necesita (elegir/administrar rigs).
//  - Lista de huesos (PropListMeshParts modo 8) con el activo.
//  - Name inline: renombra el hueso Y su vertex group homonimo (Bone2DRename, como el 3D).
//  - Parent desplegable (None + huesos sin ciclos) -> Bone2DReparent (keep offset).
//  - Pos X/Y de LO SELECCIONADO del hueso activo: hueso entero = su CENTRO (editar traslada
//    head+tail rigido, como la tarjeta Transform Mesh); solo head o solo tail = esa punta (la
//    punta NO tiene rotacion). En POSE: Pos = traslacion 2D + Rotation/Scale X/Y de la pose.
// ============================================================================
static float g_b2dPosX = 0, g_b2dPosY = 0, g_b2dRot = 0, g_b2dSclX = 1, g_b2dSclY = 1;
static bool  g_b2dConnected = false;   // mirror del checkbox "Connected" del hueso 2D activo
// Las FILAS Pos/Rotation/Scale son miembros de cada panel (propBone2DPosX..propBone2DSclY), no
// punteros estaticos: un estatico apuntaba a las del ULTIMO panel construido y quedaba colgando
// cuando ese panel se liberaba. Los VALORES (g_b2d*) si son compartidos: todos los paneles
// muestran el mismo hueso activo.
// el valor 'v' se esta tipeando en una fila de CUALQUIER panel: el refresco por frame no lo pisa
static bool B2dEditing(const float* v) { return g_propFloatEditing && g_propFloatEditing->value == v; }
// el mesh cuya tarjeta Armature 2D esta activa (NULL = la tarjeta no aplica)
static Mesh* Bones2DMeshUI() {
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return NULL;
    Mesh* m = (Mesh*)ActiveObj;
    // basta con que la malla TENGA algun armature 2D: uno recien creado (o vaciado) sigue
    // mereciendo la tarjeta, que es donde se lo renombra/borra y se agregan otros.
    if ((Object*)m != g_editMesh || !m->HasArm2D()) return NULL;
    return UVEditorInBoneMode() ? m : NULL;
}
static W3dBone2D* Bone2DActiveUI(Mesh* m) {
    if (!m || m->Arm2DActiveBone() < 0 || m->Arm2DActiveBone() >= (int)m->Arm2DBones().size()) return NULL;
    return &m->Arm2DBones()[m->Arm2DActiveBone()];
}
// el editor UV en modo huesos esta POSANDO? (decide que muestran los campos de la tarjeta)
static bool Bones2DInPoseUI() {
    UVEditor* uv = UVEditorInBoneMode();
    return uv && uv->uvMode == UVModePose;
}
// punto que MUESTRA la fila Pos en modo huesos (rest): entero -> centro; solo head/tail -> esa punta
static void Bone2DPointUI(const W3dBone2D* b, float& u, float& v) {
    if (b->selHead && !b->selTail)      { u = b->headU; v = b->headV; }
    else if (b->selTail && !b->selHead) { u = b->tailU; v = b->tailV; }
    else { u = (b->headU + b->tailU) * 0.5f; v = (b->headV + b->tailV) * 0.5f; }
}
static void ActionBone2DPos() { // campo Pos X/Y editado
    Mesh* m = Bones2DMeshUI(); if (!m) return;
    W3dBone2D* b = Bone2DActiveUI(m); if (!b) return;
    if (Bones2DInPoseUI()) {
        // POSE: los campos SON la traslacion 2D del hueso activo
        if (b->poseTU == g_b2dPosX && b->poseTV == g_b2dPosY) return;
        UndoBones2DCapture(m);
        b->poseTU = g_b2dPosX; b->poseTV = g_b2dPosY;
        m->Armature2DRestCapture(); m->Armature2DApply(); // los UV pesados siguen al hueso
        m->skinGeomVersion++;
        g_redraw = true;
        return;
    }
    // HUESOS (rest): delta contra el punto mostrado, aplicado a la SELECCION (con soldadura)
    float cu, cv; Bone2DPointUI(b, cu, cv);
    Bone2DMoveSelection(m, g_b2dPosX - cu, g_b2dPosY - cv); // undo adentro (no-op si delta 0)
}
static void ActionBone2DPose() { // Rotation / Scale X/Y (solo en POSE, hueso entero)
    Mesh* m = Bones2DMeshUI(); if (!m || !Bones2DInPoseUI()) return;
    W3dBone2D* b = Bone2DActiveUI(m); if (!b) return;
    if (b->poseRot == g_b2dRot && b->poseSX == g_b2dSclX && b->poseSY == g_b2dSclY) return;
    UndoBones2DCapture(m);
    b->poseRot = g_b2dRot; b->poseSX = g_b2dSclX; b->poseSY = g_b2dSclY;
    m->Armature2DRestCapture(); m->Armature2DApply();
    m->skinGeomVersion++;
    g_redraw = true;
}
// Name inline del hueso 2D activo: MISMO patron que SyncBoneName (captura al enfocar,
// commit al perder el foco -> Bone2DRename uniquifica + renombra el vertex group + undo).
static Mesh* g_b2dMeshName = NULL;
static int   g_b2dNameIdx  = -1;
static void SyncBoneName2D(Properties* p) {
    if (!p || !p->propBone2DName) return;
    Mesh* m = Bones2DMeshUI();
    W3dBone2D* b = Bone2DActiveUI(m);
    PropText* pt = p->propBone2DName;
    bool focus = (g_activeTextField == &pt->field);
    if (focus && g_b2dNameIdx < 0 && m && b) { g_b2dMeshName = m; g_b2dNameIdx = m->Arm2DActiveBone(); }
    if (!focus && g_b2dNameIdx >= 0) {        // termino de editar -> commit (hueso + vertex group)
        Mesh* em = g_b2dMeshName; int ei = g_b2dNameIdx;
        g_b2dMeshName = NULL; g_b2dNameIdx = -1;
        if (em && ei >= 0 && ei < (int)em->Arm2DBones().size() && !pt->field.text.empty())
            Bone2DRename(em, ei, pt->field.text);
    }
    const std::string show = b ? b->name : std::string("");
    if (!focus && pt->field.text != show) { pt->field.SetText(show); g_redraw = true; }
    pt->hidden = (b == NULL);
}
// desplegable "Parent" del hueso 2D activo: None + los demas huesos (sin el propio ni sus
// descendientes -> sin ciclos). Elegir re-parenta con undo (keep offset).
static PopupMenu* MenuBone2DParent = NULL;
static void ActionBone2DPickedParent(int id) {
    Mesh* m = Bones2DMeshUI(); if (!m) return;
    if (m->Arm2DActiveBone() < 0 || m->Arm2DActiveBone() >= (int)m->Arm2DBones().size()) return;
    Bone2DReparent(m, m->Arm2DActiveBone(), id - 1); // id 0 = None (-1); 1+i = hueso i
}
static void ActionMenuBone2DParent() {
    Mesh* m = Bones2DMeshUI();
    W3dBone2D* b = Bone2DActiveUI(m);
    if (!m || !b || !PropsActive || !PropsActive->propBone2DParent) return;
    if (!MenuBone2DParent) { MenuBone2DParent = new PopupMenu(); MenuBone2DParent->action = ActionBone2DPickedParent; }
    MenuBone2DParent->Clear();
    MenuBone2DParent->title = T("Parent");
    MenuBone2DParent->Add(T("None"), 0);
    for (size_t i = 0; i < m->Arm2DBones().size(); i++) {
        if (Bone2DIsDescendant(m, m->Arm2DActiveBone(), (int)i)) continue; // el propio y sus descendientes
        MenuBone2DParent->Add(m->Arm2DBones()[i].name, (int)i + 1);
    }
    OpenMenuUnderButton(MenuBone2DParent, PropsActive->propBone2DParent->button);
}
// checkbox "Connected" del hueso 2D activo: MISMO flag y MISMO camino que el Ctrl+P > Connected
// y el Alt+P > Disconnect Bone (Bone2DSetConnected, con undo). Tildarlo con el head separado
// MUEVE el hueso para pegarlo al tail del padre (y activa la soldadura al mover); destildarlo la
// apaga sin mover nada.
static void ActionBone2DConnected() {
    Mesh* m = Bones2DMeshUI(); if (!m) return;
    if (m->Arm2DActiveBone() < 0 || m->Arm2DActiveBone() >= (int)m->Arm2DBones().size()) return;
    if (!Bone2DSetConnected(m, m->Arm2DActiveBone(), g_b2dConnected))
        g_b2dConnected = Bone2DIsConnected(m, m->Arm2DActiveBone()); // no aplico (sin padre): revertir
}

// ---- lista de ARMATURES 2D de la malla (Add / Rename / Delete). Opera Mesh::armatures2d: cada
// armature es un rig 2D independiente (sus huesos, sus clips, su hueso/clip activo). ----
// OJO: aca NO se usa Bones2DMeshUI (pide hueso activo); alcanza con la malla en Edit Mode y un
// editor UV en modo huesos, que es cuando la tarjeta se ve.
static Mesh* Arm2DListMeshUI() {
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return NULL;
    Mesh* m = (Mesh*)ActiveObj;
    if ((Object*)m != g_editMesh) return NULL;
    return UVEditorWithRig2D() ? m : NULL;   // Edit Bones, Pose Y MODO OBJETO (el default)
}
// mesh de la TARJETA entera (pestania 6): la lista de rigs + (solo en huesos/pose) las filas de hueso
static Mesh* Arm2DCardMeshUI() {
    Mesh* m = Arm2DListMeshUI();
    return (m && m->HasArm2D()) ? m : NULL; // sin ningun rig 2D no hay tarjeta (se crea con Add > Armature 2D)
}
static void ActionArm2DAdd() {
    Mesh* m = Arm2DListMeshUI(); if (!m) return;
    UVEditor* uv = UVEditorWithRig2D();
    if (uv) uv->Armature2DNew(m);          // armature nuevo con 1 hueso, activo y en Edit Bones
    else    m->Arm2DAdd("Armature 2D");
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionArm2DDel() {
    Mesh* m = Arm2DListMeshUI(); if (!m) return;
    if (m->armature2dActive < 0) return;
    // UndoArm2DDelete hace el borrado Y el paso de undo (se queda con el Armature2D vivo, asi
    // Ctrl+Z devuelve el MISMO puntero y los Bones2DUndo previos de ese rig siguen sirviendo);
    // ademas re-aplica el skinning. Ver Undo.h.
    UndoArm2DDelete(m, m->armature2dActive);
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActionRenameArm2D() {
    Mesh* m = Arm2DListMeshUI();
    if (!m || !PropsActive || !PropsActive->propBtnRenameArm2D) return;
    if (m->armature2dActive < 0 || m->armature2dActive >= (int)m->armatures2d.size()) return;
    const W3dRenameDest dest = W3dDestLayerMesh(m, W3dRenameDest::Arm2D, m->armature2dActive);
    RenameStart(PropsActive->propBtnRenameArm2D->button,
                  &m->armatures2d[m->armature2dActive]->name, UniqArm2D, NULL, &dest);
}

// el toggle en si (lo llama el boton, o el "Si" del popup de confirmacion)
static Mesh* gVertColorModeMesh = NULL;
static void VertColorModeApply() {
    Mesh* m = gVertColorModeMesh; gVertColorModeMesh = NULL;
    if (!m) return;
    if (m->activeColor >= 0 && m->activeColor < (int)m->colorLayers.size()) {
        ColorLayer* cl = m->colorLayers[m->activeColor];
        const bool aPerVertex = !cl->perVertex;
        UndoCaptureMeshGeo(m);
        cl->perVertex = aPerVertex;
        if (aPerVertex) {
            // FUSIONA de verdad: los 3, 4 o los que sean corners de cada vertice quedan con el
            // PROMEDIO de sus colores. Antes el flag solo cambiaba el horneado (se mostraba el
            // color del primer corner y los demas quedaban guardados intactos), asi que volver
            // atras devolvia todo: no perdia nada, pero tampoco mezclaba nada. Va con su paso de
            // undo porque ahora SI se pierden los colores originales de los otros corners.
            VertexColorMergePerVertex(m, m->activeColor);
        }
        W3dMeshMarkEdited(m);
        m->ApplyLayersToRender(); g_redraw = true;
    }
}
static void ActionVertColorMode() {   // toggle Per-Vertex / Per-Corner de la capa de color activa
    Mesh* m = VerticesMesh(); if (!m) return;
    if (W3dReadOnlyMeshNotice(m, true)) return;
    if (m->activeColor < 0 || m->activeColor >= (int)m->colorLayers.size()) return;
    gVertColorModeMesh = m;
    // PASAR A PER-VERTEX ACHICA LA INFORMACION: un vertice puede tener varios face corner con
    // colores distintos (una arista dura pintada de dos colores), y en Per-Vertex todos esos
    // corners pasan a mostrar UNO SOLO -- y en cuanto se pinta encima, los otros se pierden de
    // verdad. Por eso se pregunta al ENTRAR y no al volver (volver a Per-Corner no pierde nada:
    // la capa siempre guarda por corner).
    if (!m->colorLayers[m->activeColor]->perVertex) {
        if (!confirmPopup) confirmPopup = new ConfirmPopup();
        confirmPopup->Open(T("Per-Vertex uses one color per vertex: the colors of the other "
                                "face corners are lost when painting. Continue?"),
                              VertColorModeApply);
        return;
    }
    VertColorModeApply();   // volver a Per-Corner: sin perdida, sin preguntar
}

static void ActionVertColorCorner() {
    Mesh* m = VerticesMesh();
    if (m && m->activeColor >= 0 && m->activeColor < (int)m->colorLayers.size() && m->colorLayers[m->activeColor]->perVertex)
        ActionVertColorMode();
}
static void ActionVertColorVertex() {
    Mesh* m = VerticesMesh();
    if (m && m->activeColor >= 0 && m->activeColor < (int)m->colorLayers.size() && !m->colorLayers[m->activeColor]->perVertex)
        ActionVertColorMode();
}


// ============================================================================
//  Tarjeta "Keyframe": edita con EXACTITUD el keyframe elegido en el editor de curvas (el ultimo clickeado).
//  Los campos son espejos float; cada onChange escribe en la curva VIVA y re-evalua la animacion.
//  Se resuelve el keyframe en cada acceso (DopeActiveKeyframe): el vector se reordena al moverlo.
// ============================================================================
static float g_kfFrame = 0.0f, g_kfValue = 0.0f;
static float g_kfInDF = 0.0f, g_kfInDV = 0.0f, g_kfOutDF = 0.0f, g_kfOutDV = 0.0f;
static PropFloat *gKfFrame=NULL, *gKfValue=NULL, *gKfInDF=NULL, *gKfInDV=NULL, *gKfOutDF=NULL, *gKfOutDV=NULL;
static PropFloat* gKfSpeed[2] = {NULL,NULL};
static float g_kfSpeed[2] = {1,1};
static PropButton *gKfInterp=NULL, *gKfHandle=NULL;
static void KfApplied();   // (abajo)
static void CfOfActive();  // (abajo: enlaza las filas del panel en uso)
static PopupMenu* g_menuKfInterp = NULL;
static PopupMenu* g_menuKfHandle = NULL;

static const char* KfInterpName(int i){ return W3dInterpolationName(i); }
static const char* KfHandleName(int h){
    switch (h){ case HFree: return "Free"; case HAligned: return "Aligned"; case HVector: return "Vector";
                case HAuto: return "Automatic"; case HPlane: return "Flat"; default: return "Auto Clamped"; }
}
static void KfApplied(){ InvalidateAnimAndRedraw(); }

// VARIOS keyframes elegidos: lo que se tipea va a todos (Timeline.cpp, DopeKeysFijar*)
static int KfCountPicked(){ std::vector<AnimProperty*> c; std::vector<int> i; return DopeKeysPicked(c, i, false); }
// Los controles de velocidad editan el mismo tramo que la herramienta espacial.
static void KfUpdateSpeed(int side, const std::vector<AnimProperty*>& curves,
                          const std::vector<int>& keys, bool edit) {
    bool found = false, mixed = false;
    float first = 1.0f;
    for (size_t i = 0; i < keys.size(); ++i) {
        AnimProperty& curve = *curves[i];
        const int left = keys[i] - side;
        if (!AnimationHasTangent(curve,left)) continue;
        if (edit) AnimationSetTangentSpeed(curve, left, side, g_kfSpeed[side]);
        else {
            const float speed = AnimationTangentSpeed(curve, left, side);
            if (!found) first = speed;
            else if (first != speed) mixed = true;
        }
        found = true;
    }
    if (!edit && gKfSpeed[side]) {
        gKfSpeed[side]->value = found ? &g_kfSpeed[side] : NULL;
        gKfSpeed[side]->mixed = mixed;
        if (g_propFloatEditing != gKfSpeed[side]) g_kfSpeed[side] = first;
    }
}
static void KfSetSpeed(int side) {
    std::vector<AnimProperty*> curves;
    std::vector<int> keys;
    if (!DopeKeysPicked(curves, keys, true)) return;
    PropFloat* row = gKfSpeed[side];
    const bool dragging = PropsNumberGestureActive(row);
    if (!dragging || gSpeedGesture != row) UndoKeyframesStart();
    if (dragging) gSpeedGesture = row;
    KfUpdateSpeed(side, curves, keys, true);
    if (!dragging) UndoKeyframesConfirm();
    KfApplied();
}
static void ActionKfSpeedIn(){ KfSetSpeed(1); }
static void ActionKfSpeedOut(){ KfSetSpeed(0); }
static void ActionKfFrame(){
    if (KfCountPicked() > 0){ DopeKeysSetFrame((int)floorf(g_kfFrame + 0.5f)); KfApplied(); return; }
    int i; AnimProperty* ap = DopeActiveKeyframe(&i); if (!ap) return;
    int nf = (int)floorf(g_kfFrame + 0.5f);
    if (nf == ap->keyframes[i].frame) return;
    UndoKeyframesStart();
    // el frame de destino puede estar ocupado: gana el que se mueve (misma regla que arrastrarlo en el timeline)
    for (size_t k=ap->keyframes.size(); k-- > 0; )
        if ((int)k != i && ap->keyframes[k].frame == nf) ap->keyframes.erase(ap->keyframes.begin()+k);
    int j; ap = DopeActiveKeyframe(&j); if (!ap) return;   // el erase pudo correr el indice
    ap->keyframes[j].frame = nf;
    ap->SortKeyFrames();
    DopeActiveKeyframeReFrame(nf);
    UndoKeyframesConfirm(); KfApplied();
}
static void ActionKfValue(){
    if (KfCountPicked() > 1){ DopeKeysSetValue(g_kfValue); KfApplied(); return; }
    int i; AnimProperty* ap = DopeActiveKeyframe(&i); if (!ap) return;
    if (ap->keyframes[i].value == g_kfValue) return;
    UndoKeyframesStart(); ap->keyframes[i].value = g_kfValue; UndoKeyframesConfirm(); KfApplied();
}
static void ActionKfHandles(){
    int i; AnimProperty* ap = DopeActiveKeyframe(&i); if (!ap) return;
    keyFrame& k = ap->keyframes[i];
    // tocar un handle a mano solo tiene sentido si el tipo es de los que se guardan
    if (k.handleType != HFree && k.handleType != HAligned) return;
    UndoKeyframesStart();
    k.inDF = g_kfInDF; k.inDV = g_kfInDV; k.outDF = g_kfOutDF; k.outDV = g_kfOutDV;
    UndoKeyframesConfirm(); KfApplied();
}
// cada campo de handle por separado: con varios elegidos solo cambia ESE campo en todos
static void ActionKfHandleField(int side, int axis, float v){
    if (KfCountPicked() > 1){ DopeKeysSetHandle(side, axis, v); KfApplied(); return; }
    ActionKfHandles();
}
static void ActionKfInDF(){ ActionKfHandleField(0, 0, g_kfInDF); }
static void ActionKfInDV(){ ActionKfHandleField(0, 1, g_kfInDV); }
static void ActionKfOutDF(){ ActionKfHandleField(1, 0, g_kfOutDF); }
static void ActionKfOutDV(){ ActionKfHandleField(1, 1, g_kfOutDV); }
static void ActionMenuKfInterp(int id){
    if (id >= 0 && KfCountPicked() > 1){ DopeKeysSetInterp(id); KfApplied(); id = -1; }
    if (id >= 0){ int i; AnimProperty* ap = DopeActiveKeyframe(&i);
        if (ap){ UndoKeyframesStart();
                 int& in = ap->keyframes[i].Interpolation;
                 // 100+ = el EASING (las filas del final); si no, la curva (conserva el easing que tenia)
                 if (id >= 100) { if (KfIsEasing(in)) in = KfInterpWith(KfInterpBase(in), id - 100);
                                  else KfEaseBezier(*ap, (size_t)i, id - 100); }   // bezier comun: con los handles
                 else { const int old = in; in = KfInterpWith(id, KfInterpEase(old));
                        // de una curva de easing a bezier: con los handles que conservan su forma (ver Timeline)
                        if (id == KfBezier) KfBezierFromEasing(*ap, (size_t)i, old); }
                 if (id == KfBezier && ap->keyframes[i].handleType != HFree && ap->keyframes[i].handleType != HAligned)
                     ap->keyframes[i].handleType = HAuto;
                 UndoKeyframesConfirm(); KfApplied(); } }
    if (g_menuKfInterp && OpenMenu == g_menuKfInterp) g_menuKfInterp->Close();
}
static void ActionMenuKfHandle(int id){
    if (id >= 0 && KfCountPicked() > 1){ DopeKeysSetHandleType(id); KfApplied(); id = -1; }
    if (id >= 0){ int i; AnimProperty* ap = DopeActiveKeyframe(&i);
        if (ap){ UndoKeyframesStart();
                 keyFrame& k = ap->keyframes[i];
                 if (id == HFree || id == HAligned){   // congelar lo que se veia (los calculados no guardan nada)
                     float aDF,aDV,bDF,bDV;
                     ap->EffectiveHandle((size_t)i, false, aDF, aDV);
                     ap->EffectiveHandle((size_t)i, true,  bDF, bDV);
                     k.inDF=aDF; k.inDV=aDV; k.outDF=bDF; k.outDV=bDV;
                 }
                 k.handleType = id;
                 UndoKeyframesConfirm(); KfApplied(); } }
    if (g_menuKfHandle && OpenMenu == g_menuKfHandle) g_menuKfHandle->Close();
}
static void ActionKfBtnInterp(){
    CfOfActive();
    if (!gKfInterp) return;
    if (!g_menuKfInterp){ g_menuKfInterp = new PopupMenu(); g_menuKfInterp->action = ActionMenuKfInterp;
                          g_menuKfInterp->title = T("Interpolation"); }
    { int i; AnimProperty* ap = DopeActiveKeyframe(&i, false);
      const int act = ap ? ap->keyframes[i].Interpolation : -1;
      W3dMenuInterpolations(g_menuKfInterp, 0, act);
      // y el EASING de las curvas de easing (ids 100+), separado con una linea
      if (act >= 0 && (KfIsEasing(act) || act == KfBezier)){   // (la bezier comun lo hace con sus handles)
          static PopupMenu sEase; W3dMenuEasings(&sEase, 100, KfIsEasing(act) ? KfInterpEase(act) : -1);
          for (size_t e = 0; e < sEase.items.size(); e++){
              MenuItem* it = g_menuKfInterp->Add(sEase.items[e]->text, 100 + (int)e, sEase.items[e]->icon);
              it->green = sEase.items[e]->green; if (e == 0) it->lineUp = true; }
      } }
    if (OpenMenu && OpenMenu != g_menuKfInterp) OpenMenu->Close();
    g_menuKfInterp->Open(gKfInterp->button->sx, gKfInterp->button->sy + gKfInterp->button->height,
                          MenuScreenW, MenuScreenH);
    OpenMenu = g_menuKfInterp;
}
static void ActionKfBtnHandle(){
    CfOfActive();
    if (!gKfHandle) return;
    if (!g_menuKfHandle){ g_menuKfHandle = new PopupMenu(); g_menuKfHandle->action = ActionMenuKfHandle;
                          g_menuKfHandle->title = T("Handle Type"); }
    g_menuKfHandle->Clear();
    g_menuKfHandle->Add(T("Free"), HFree, IconType::handle_free);
    g_menuKfHandle->Add(T("Aligned"), HAligned, IconType::handle_aligned);
    g_menuKfHandle->Add(T("Vector"), HVector, IconType::handle_vector);
    g_menuKfHandle->Add(T("Automatic"), HAuto, IconType::handle_auto);
    g_menuKfHandle->Add(T("Auto Clamped"), HAutoClamped, IconType::handle_autoclamped);
    g_menuKfHandle->Add(T("Flat"), HPlane, IconType::handle_flat);
    if (OpenMenu && OpenMenu != g_menuKfHandle) OpenMenu->Close();
    g_menuKfHandle->Open(gKfHandle->button->sx, gKfHandle->button->sy + gKfHandle->button->height,
                          MenuScreenW, MenuScreenH);
    OpenMenu = g_menuKfHandle;
}

// ============================================================================
//  Tarjeta "Curva" (pestania Animacion): las CURVAS elegidas en el timeline (las que tienen keyframes elegidos).
//  Interpolacion y tipo de handle de TODOS sus keyframes + el Repetir (antes y despues). Con varias curvas lo que no
//  coincide se ve "-", y lo que se elige va a todas.
// ============================================================================
static PropButton *gCuInterp = NULL, *gCuHandle = NULL;
static PopupMenu* g_menuCu = NULL; static int g_menuCuThat = 0;   // 0 = interpolacion, 1 = tipo de handle
static void ActionMenuCu(int id){
    if (id >= 0){ if (g_menuCuThat == 0) DopeCurvesSetInterp(id); else DopeCurvesSetHandleType(id); KfApplied(); }
    if (g_menuCu && OpenMenu == g_menuCu) g_menuCu->Close();
}
// lo que tienen TODAS las curvas elegidas (sin contar la ultima clave de cada una: su tramo no existe); -1 = distintos
static int CuCommon(int that){
    std::vector<AnimProperty*> cs; DopeCurvesPicked(cs, NULL, false);
    int r = -2;
    for (size_t c = 0; c < cs.size(); c++){
        const size_t n = cs[c]->keyframes.size();
        for (size_t i = 0; i < n; i++){
            if (n > 1 && i + 1 == n && that == 0) continue;
            const keyFrame k = cs[c]->keyframes.Key(i);
            const int v = (that == 0) ? k.Interpolation : k.handleType;
            if (r == -2) r = v; else if (r != v) return -1;
        }
    }
    return r < 0 ? -1 : r;
}
static void OpenMenuCu(int that){
    PropButton* pb = (that == 0) ? gCuInterp : gCuHandle; if (!pb) return;
    g_menuCuThat = that;
    if (!g_menuCu){ g_menuCu = new PopupMenu(); g_menuCu->action = ActionMenuCu; }
    const int act = CuCommon(that);
    g_menuCu->Clear();
    if (that == 0){ g_menuCu->title = T("Interpolation"); W3dMenuInterpolations(g_menuCu, 0, act); }
    else {
        g_menuCu->title  = T("Handle Type");
        const int ids[6] = { HFree, HAligned, HVector, HAuto, HAutoClamped, HPlane };
        const int ics[6] = { (int)IconType::handle_free, (int)IconType::handle_aligned, (int)IconType::handle_vector,
                             (int)IconType::handle_auto, (int)IconType::handle_autoclamped, (int)IconType::handle_flat };
        for (int k = 0; k < 6; k++) g_menuCu->Add(T(KfHandleName(ids[k])), ids[k], ics[k])->green = (ids[k] == act);
    }
    if (OpenMenu && OpenMenu != g_menuCu) OpenMenu->Close();
    OpenMenuUnderButton(g_menuCu, pb->button);
}
static void ActionCuBtnInterp(){ CfOfActive(); OpenMenuCu(0); }
static void ActionCuBtnHandle(){ CfOfActive(); OpenMenuCu(1); }

// ============================================================================
//  MODIFICADORES DE CURVA (pestania Modifiers): la pila de la curva ACTIVA del timeline (la del keyframe activo, o
//  la unica elegida). Como los del objeto: la lista + Add / Remove / Move, y abajo el elegido con sus valores. Los
//  campos apuntan a una COPIA (g_cm): cada cambio la escribe en la curva viva con su paso de undo (la curva se puede
//  reemplazar entera por un Ctrl+Z, apuntarle directo dejaria campos colgando).
// ============================================================================
static int g_cmActive = 0;
static KfModifier g_cm;
static PropBool *gCmOn = NULL, *gOldCm = NULL, *gCmUseStart = NULL, *gCmUseEnd = NULL, *gCmUseInf = NULL, *gCmUseRange = NULL;
static PropButton *gCmPrevMode = NULL, *gCmOffsetMode = NULL, *gCmMix = NULL;
static PropFloat *gCmPrevCount = NULL, *gCmOffsetCount = NULL;
static PropFloat *gCmScale = NULL, *gCmForce = NULL, *gCmOffset = NULL, *gCmPhase = NULL, *gCmProf = NULL, *gCmLac = NULL, *gCmRug = NULL;
static PropFloat *gCmStep = NULL, *gCmStepOfs = NULL, *gCmStart = NULL, *gCmEnd = NULL;
static PropFloat *gCmSigma = NULL, *gCmWidth = NULL;
static PropFloat *gCmInf = NULL, *gCmRStart = NULL, *gCmREnd = NULL, *gCmMIn = NULL, *gCmMOut = NULL;
static PropButtonRow* gCmRowAdd = NULL;
// LAS FILAS SON DE CADA PANEL (ver prueba_propsarm2d.w3s): los punteros de arriba (y los gKf* de la tarjeta Keyframe)
// se enlazan al panel que se refresca o que se esta usando. Uno que se libera los suelta si eran los suyos.
struct CurveRowsUI {
    PropFloat *kfSpeedIn, *kfSpeedOut, *kfFrame, *kfValue, *kfInDF, *kfInDV, *kfOutDF, *kfOutDV;
    PropButton *kfInterp, *kfHandle, *cuInterp, *cuHandle;
    PropBool *cmOn, *cmOld, *cmUseStart, *cmUseEnd, *cmUseInf, *cmUseRange;
    PropButton *cmPrevMode, *cmOffsetMode, *cmMix;
    PropFloat *cmPrevCount, *cmOffsetCount, *cmScale, *cmForce, *cmOffset, *cmPhase, *cmProf, *cmLac, *cmRug;
    PropFloat *cmStep, *cmStepOfs, *cmStart, *cmEnd, *cmSigma, *cmWidth, *cmInf, *cmRStart, *cmREnd, *cmMIn, *cmMOut;
    PropButtonRow *cmRowAdd, *cmRowMove;
};
static CurveRowsUI* g_cfLinked = NULL;
// (gKf* estan declarados mas arriba, con la tarjeta Keyframe)
#define CF_FIELDS(X) \
    X(kfSpeedIn, gKfSpeed[1]) X(kfSpeedOut, gKfSpeed[0]) X(kfFrame, gKfFrame) X(kfValue, gKfValue) X(kfInDF, gKfInDF) X(kfInDV, gKfInDV) X(kfOutDF, gKfOutDF) X(kfOutDV, gKfOutDV) \
    X(kfInterp, gKfInterp) X(kfHandle, gKfHandle) X(cuInterp, gCuInterp) X(cuHandle, gCuHandle) \
    X(cmOn, gCmOn) X(cmOld, gOldCm) X(cmUseStart, gCmUseStart) X(cmUseEnd, gCmUseEnd) X(cmUseInf, gCmUseInf) X(cmUseRange, gCmUseRange) \
    X(cmPrevMode, gCmPrevMode) X(cmOffsetMode, gCmOffsetMode) X(cmMix, gCmMix) \
    X(cmPrevCount, gCmPrevCount) X(cmOffsetCount, gCmOffsetCount) X(cmScale, gCmScale) X(cmForce, gCmForce) X(cmOffset, gCmOffset) \
    X(cmPhase, gCmPhase) X(cmProf, gCmProf) X(cmLac, gCmLac) X(cmRug, gCmRug) X(cmStep, gCmStep) X(cmStepOfs, gCmStepOfs) \
    X(cmStart, gCmStart) X(cmEnd, gCmEnd) X(cmSigma, gCmSigma) X(cmWidth, gCmWidth) X(cmInf, gCmInf) X(cmRStart, gCmRStart) \
    X(cmREnd, gCmREnd) X(cmMIn, gCmMIn) X(cmMOut, gCmMOut) X(cmRowAdd, gCmRowAdd)
static CurveRowsUI* CfCapture() {   // las recien construidas (las de este panel) -> su struct
    CurveRowsUI* f = new CurveRowsUI();
    #define CF_CAP(field, glob) f->field = glob;
    CF_FIELDS(CF_CAP)
    #undef CF_CAP
    g_cfLinked = f;
    return f;
}
static void CfLink(CurveRowsUI* f) {   // NULL = ninguno (el panel enlazado se libero)
    #define CF_IN(field, glob) glob = f ? f->field : NULL;
    CF_FIELDS(CF_IN)
    #undef CF_IN
    g_cfLinked = f;
}
static void CfOfActive() { if (PropsActive && PropsActive->curveRows) CfLink(PropsActive->curveRows); }
static AnimProperty* CmCurve(bool edit){ return DopeActiveCurve(NULL, edit); }
static const char* CmCycleName(int m){
    switch (m){ case KfCyclesRepeats: return "Repeat Motion"; case KfCyclesOffset: return "Repeat with Offset";
                case KfCyclesMirror: return "Repeat Mirrored"; default: return "No Cycles"; }
}
static const char* CmMixName(int m){
    switch (m){ case KfNoiseSum: return "Add"; case KfNoiseSubtract: return "Subtract"; case KfNoiseMultiplies: return "Multiply"; default: return "Replace"; }
}
static void CmApplied(){ KfApplied(); PropertiesLayoutDirty = true; g_redraw = true; }
// la copia -> la curva viva (un paso de undo)
static void ActionCmChange(){
    AnimProperty* ap = CmCurve(true);
    if (!ap || g_cmActive < 0 || g_cmActive >= (int)ap->mods.size()) return;
    if (ap->mods[(size_t)g_cmActive] == g_cm) return;
    UndoKeyframesStart();
    ap->mods[(size_t)g_cmActive] = g_cm;
    UndoKeyframesConfirm();
    CmApplied();
}
static PopupMenu* g_menuCmAdd = NULL;
static void ActionCmAddPicked(int type){
    AnimProperty* ap = CmCurve(true);
    if (ap && type >= 0 && type < KfModTypes){
        UndoKeyframesStart();
        ap->mods.push_back(KfModifier(type));
        UndoKeyframesConfirm();
        g_cmActive = (int)ap->mods.size() - 1;
        CmApplied();
    }
    if (g_menuCmAdd && OpenMenu == g_menuCmAdd) g_menuCmAdd->Close();
}
static void ActionCmAdd(){
    CfOfActive();
    if (!g_menuCmAdd){ g_menuCmAdd = new PopupMenu(); g_menuCmAdd->action = ActionCmAddPicked; }
    g_menuCmAdd->Clear();
    g_menuCmAdd->title = T("Add Modifier");
    for (int t = 0; t <= KfModSmooth; t++) g_menuCmAdd->Add(T(KfModName(t)), t);
    if (OpenMenu && OpenMenu != g_menuCmAdd) OpenMenu->Close();
    if (PropsActive && PropsActive->propListCurveMods) OpenMenuUnderButton(g_menuCmAdd, PropsActive->propListCurveMods->sideBtn[3]);
}
static void ActionCmRemove(){
    AnimProperty* ap = CmCurve(true);
    if (!ap || g_cmActive < 0 || g_cmActive >= (int)ap->mods.size()) return;
    UndoKeyframesStart();
    ap->mods.erase(ap->mods.begin() + g_cmActive);
    UndoKeyframesConfirm();
    if (g_cmActive >= (int)ap->mods.size()) g_cmActive = (int)ap->mods.size() - 1;
    CmApplied();
}
static void CmMove(int dir){
    AnimProperty* ap = CmCurve(true);
    if (!ap) return;
    const int j = g_cmActive + dir;
    if (g_cmActive < 0 || j < 0 || j >= (int)ap->mods.size()) return;
    UndoKeyframesStart();
    std::swap(ap->mods[(size_t)g_cmActive], ap->mods[(size_t)j]);
    UndoKeyframesConfirm();
    g_cmActive = j;
    CmApplied();
}
static void ActionCmUpload(){ CmMove(-1); }
static void ActionCmLower(){ CmMove(+1); }
// los desplegables de modo (antes / despues de los ciclos, la mezcla del ruido)
static PopupMenu* g_menuCmMode = NULL; static int g_cmModeThat = 0;   // 0 antes, 1 despues, 2 mezcla
static void ActionCmPickedMode(int id){
    if (id >= 0){
        if (g_cmModeThat == 0) g_cm.prevMode = id; else if (g_cmModeThat == 1) g_cm.afterMode = id; else g_cm.mix = id;
        ActionCmChange();
    }
    if (g_menuCmMode && OpenMenu == g_menuCmMode) g_menuCmMode->Close();
}
static void OpenMenuCmMode(int that){
    PropButton* pb = (that == 0) ? gCmPrevMode : (that == 1) ? gCmOffsetMode : gCmMix; if (!pb) return;
    g_cmModeThat = that;
    if (!g_menuCmMode){ g_menuCmMode = new PopupMenu(); g_menuCmMode->action = ActionCmPickedMode; }
    g_menuCmMode->Clear();
    g_menuCmMode->title = "";
    if (that < 2){
        const int act = (that == 0) ? g_cm.prevMode : g_cm.afterMode;
        for (int m = KfCyclesNo; m <= KfCyclesMirror; m++) g_menuCmMode->Add(T(CmCycleName(m)), m)->green = (m == act);
    } else {
        for (int m = KfNoiseReplaces; m <= KfNoiseMultiplies; m++) g_menuCmMode->Add(T(CmMixName(m)), m)->green = (m == g_cm.mix);
    }
    if (OpenMenu && OpenMenu != g_menuCmMode) OpenMenu->Close();
    OpenMenuUnderButton(g_menuCmMode, pb->button);
}
static void ActionCmPrevMode(){ CfOfActive(); OpenMenuCmMode(0); }
static void ActionCmOffsetMode(){ CfOfActive(); OpenMenuCmMode(1); }
static void ActionCmMix(){ CfOfActive(); OpenMenuCmMode(2); }
// la lista (PropListMeshParts modo 16)
static int CmCount(){ AnimProperty* ap = CmCurve(false); return ap ? (int)ap->mods.size() : 0; }
static std::string CmText(int i){
    AnimProperty* ap = CmCurve(false);
    if (!ap || i < 0 || i >= (int)ap->mods.size()) return std::string();
    const KfModifier& m = ap->mods[(size_t)i];
    return std::string(T(KfModName(m.type))) + (m.active ? "" : std::string(" (") + T("off") + ")");
}
static void CmPick(int i){ g_cmActive = i; PropertiesLayoutDirty = true; g_redraw = true; }
struct RegisterCurveModsList { RegisterCurveModsList(){ CurveModRowsCount = CmCount; CurveModRowText = CmText; CurveModRowSelect = CmPick; } };
static RegisterCurveModsList gRegisterCurveModsList;
// un PropFloat de la tarjeta del modificador (mismo formato en todas las filas)
static PropFloat* CmFloat(GroupPropertie* g, const char* name, float mn, float mx, float fine, float thick, float drag, bool integer = false){
    PropFloat* f = new PropFloat(T(name));
    if (mn < mx) f->SetRange(mn, mx);
    f->fineStep = fine; f->thickStep = thick; f->dragStep = drag; f->integer = integer;
    f->onChange = ActionCmChange;
    g->properties.push_back(f);
    return f;
}
static PropBool* CmBool(GroupPropertie* g, const char* name){
    PropBool* b = new PropBool(T(name)); b->onChange = ActionCmChange; g->properties.push_back(b); return b;
}
static PropButton* CmButton(GroupPropertie* g, const char* name, void (*action)()){
    PropButton* b = new PropButton(T(name));
    b->withLabel = true; b->button->dropdown = true; b->action = action;
    g->properties.push_back(b);
    return b;
}
// las filas del modificador ELEGIDO: solo las de su tipo (value = NULL / oculto esconde las otras)
static void CmRows(Properties* P, AnimProperty* ap){
    const bool has = ap && g_cmActive >= 0 && g_cmActive < (int)ap->mods.size();
    const int t = has ? g_cm.type : -1;
    const bool cic = (t == KfModCycles), rui = (t == KfModNoise), esc = (t == KfModStep), sua = (t == KfModSmooth);
    if (gCmOn) gCmOn->value = has ? &g_cm.active : NULL;
    if (gCmPrevMode){ gCmPrevMode->hidden = !cic; if (cic) gCmPrevMode->button->text = T(CmCycleName(g_cm.prevMode)); }
    if (gCmPrevCount) gCmPrevCount->value = cic ? &g_cm.prevCount : NULL;
    if (gCmOffsetMode){ gCmOffsetMode->hidden = !cic; if (cic) gCmOffsetMode->button->text = T(CmCycleName(g_cm.afterMode)); }
    if (gCmOffsetCount) gCmOffsetCount->value = cic ? &g_cm.afterCount : NULL;
    if (gCmMix){ gCmMix->hidden = !rui; if (rui) gCmMix->button->text = T(CmMixName(g_cm.mix)); }
    if (gCmScale) gCmScale->value = rui ? &g_cm.scale : NULL;
    if (gCmForce) gCmForce->value = rui ? &g_cm.force : NULL;
    if (gCmOffset) gCmOffset->value = rui ? &g_cm.offset : NULL;
    if (gCmPhase)   gCmPhase->value   = rui ? &g_cm.phase : NULL;
    if (gCmProf)   gCmProf->value   = rui ? &g_cm.depth : NULL;
    if (gOldCm)  gOldCm->value  = rui ? &g_cm.noiseOld : NULL;
    if (gCmLac)    gCmLac->value    = (rui && !g_cm.noiseOld) ? &g_cm.lacunaridad : NULL;
    if (gCmRug)    gCmRug->value    = (rui && !g_cm.noiseOld) ? &g_cm.roughness : NULL;
    if (gCmStep)    gCmStep->value    = esc ? &g_cm.step : NULL;
    if (gCmStepOfs) gCmStepOfs->value = esc ? &g_cm.stepOffset : NULL;
    if (gCmUseStart) gCmUseStart->value = esc ? &g_cm.useStart : NULL;
    if (gCmStart)     gCmStart->value     = (esc && g_cm.useStart) ? &g_cm.start : NULL;
    if (gCmUseEnd) gCmUseEnd->value = esc ? &g_cm.useEnd : NULL;
    if (gCmEnd)     gCmEnd->value     = (esc && g_cm.useEnd) ? &g_cm.end : NULL;
    if (gCmSigma) gCmSigma->value = sua ? &g_cm.sigma : NULL;
    if (gCmWidth) gCmWidth->value = sua ? &g_cm.width : NULL;
    if (gCmUseInf)   gCmUseInf->value   = (has && t != KfModPathSpeed) ? &g_cm.useInfluence : NULL;
    if (gCmInf)       gCmInf->value       = (has && g_cm.useInfluence) ? &g_cm.influence : NULL;
    if (gCmUseRange) gCmUseRange->value = (has && t != KfModPathSpeed) ? &g_cm.useRange : NULL;
    if (gCmRStart) gCmRStart->value = (has && g_cm.useRange) ? &g_cm.startRange : NULL;
    if (gCmREnd) gCmREnd->value = (has && g_cm.useRange) ? &g_cm.endRange : NULL;
    if (gCmMIn)  gCmMIn->value  = (has && g_cm.useRange) ? &g_cm.mixIn : NULL;
    if (gCmMOut) gCmMOut->value = (has && g_cm.useRange) ? &g_cm.mixOut : NULL;
    if (P && P->propListCurveMods && P->propListCurveMods->selectIndex != g_cmActive) { P->propListCurveMods->selectIndex = g_cmActive; P->propListCurveMods->FitWindow(); }
}

// ===== tarjeta ARCHIVO: abrir/guardar el proyecto .w3d (v3: JSON plano + archivos externos) =====
static std::string ProjCompletePath() {
    if (!PropsActive) return "";
    std::string c = PropsActive->propProjFolder ? PropsActive->propProjFolder->field.text : "";
    std::string n = PropsActive->propProjName ? PropsActive->propProjName->field.text : "";
    // sin NOMBRE no hay archivo que guardar: el caller cae en "Guardar como"
    // (antes salia "/carpeta/.w3d", un archivo oculto sin nombre)
    if (n.find_first_not_of(" \t") == std::string::npos) return "";
    return W3dPathInFolder(c, n, ".w3d"); // carpeta + nombre + ext, sin barras duplicadas
}

// nombre tipeado en la tarjeta Archivo ("Nombre"). Lo usa SaveW3D cuando el
// explorador devuelve una CARPETA: la ruta final es carpeta + ESTE nombre + ".w3d".
// "" si el panel todavia no existe (arranque sin pestania Render abierta).
std::string ProjectFieldName() {
    if (!PropsActive || !PropsActive->propProjName) return std::string();
    return PropsActive->propProjName->field.text;
}

struct ProjectDestinationUndo {
    std::string beforeFolder, beforeName, folder, name;
    bool applied;
};

static void UpdateProjectDestination(const std::string* folder, const std::string* name) {
    for (size_t i = 0; i < gMeshPartPanels.size(); ++i) {
        Properties* panel = gMeshPartPanels[i];
        if (folder && panel->propProjFolder) panel->propProjFolder->field.SetText(*folder);
        if (name && panel->propProjName) {
            panel->propProjName->field.SetText(*name);
            panel->propProjName->error = false;
        }
    }
    g_redraw = true;
}

static void SwapProjectDestination(void* data) {
    ProjectDestinationUndo& saved = *static_cast<ProjectDestinationUndo*>(data);
    saved.applied = !saved.applied;
    const std::string& folder = saved.applied ? saved.folder : saved.beforeFolder;
    const std::string& name = saved.applied ? saved.name : saved.beforeName;
    UpdateProjectDestination(saved.beforeFolder != saved.folder ? &folder : NULL,
                             saved.beforeName != saved.name ? &name : NULL);
}

static void FreeProjectDestination(void* data) { delete static_cast<ProjectDestinationUndo*>(data); }

static void SetProjectDestination(const ProjectDestinationUndo& change) {
    if (change.beforeFolder == change.folder && change.beforeName == change.name) return;
    ProjectDestinationUndo* saved = new ProjectDestinationUndo(change);
    SwapProjectDestination(saved);
    UndoExternal command;
    command.apply = SwapProjectDestination;
    command.free = FreeProjectDestination;
    UndoPushExternal(command, saved);
}

bool PropsCommitDestinationText(TextField* field, const std::string& before) {
    for (size_t i = 0; i < gMeshPartPanels.size(); ++i) {
        Properties* panel = gMeshPartPanels[i];
        const bool renderFolder = panel->propRenderPath && field == &panel->propRenderPath->field;
        if (renderFolder || (panel->propRenderOutput && field == &panel->propRenderOutput->field)) {
            if (field->text != before) PropsSetRenderOutputText(renderFolder, field->text);
            return true;
        }
        if (panel->propProjName && field == &panel->propProjName->field) {
            const ProjectDestinationUndo change = { "", before, "", field->text, false };
            SetProjectDestination(change);
            return true;
        }
    }
    return false;
}

// Si se elige un archivo, el nombre y la carpeta forman un solo paso del historial.
static void ProjPickedFolder(const std::string& picked) {
    if (!PropsActive || !PropsActive->propProjFolder || !PropsActive->propProjName) return;
    const bool isFile = !picked.empty() && !w3dFileSystem::IsDir(picked);
    const std::string name = PropsActive->propProjName->field.text;
    const size_t slash = picked.find_last_of("/\\");
    const std::string pickedName = slash == std::string::npos ? picked : picked.substr(slash + 1);
    const ProjectDestinationUndo change = { PropsActive->propProjFolder->field.text, name,
        isFile ? w3dFileSystem::ParentPath(picked) : picked, isFile ? pickedName : name, false };
    SetProjectDestination(change);
}
// el campo "Carpeta" ES el boton de examinar: abre el explorador en modo carpeta
static void ActionBrowseProjFolder() {
    OpenFileBrowser(T("Project folder"), T("Use this file"), ".w3d", ProjPickedFolder, true);
}

// "Network access": el permiso de ESTE archivo para jugar en red. Lo pregunta el editor al abrir un proyecto que
// usa la red; aca se cambia despues. No viaja con el proyecto (un archivo no se da permiso a si mismo): queda en el
// editor (network.txt de la carpeta del usuario). Ver config/W3dNetPermissions.h
static bool g_projNet = false;
static void NetRefresh() { g_projNet = NetPermissionProject(); }
static void ActionProjNet() { NetSetPermissionProject(g_projNet); }

// Campo "Device name" de Ajustes <-> el nombre de este dispositivo en la red. Mismo patron que el campo Repo: en vivo
// mientras se tipea; sin el foco muestra el guardado (o el del equipo, si nunca se puso uno)
static void SyncDeviceField(PropText* pt) {
    if (!pt) return;
    if (TextFieldLive(&pt->field)) {
        if (NetDevice() != pt->field.text) { NetSetDevice(pt->field.text); g_redraw = true; }
    } else if (pt->field.text != NetDevice()) {
        pt->field.SetText(NetDevice());
        g_redraw = true;
    }
}

// llena los campos de la tarjeta desde w3dPath (al abrir/guardar/cambiar)
void ProjectSyncFields() {
    NetRefresh();           // el permiso de la red es de este archivo
    // los ARCHIVOS RECIENTES de la pantalla de inicio: el editor quedo con este archivo (se abrio o se guardo)
    if (!w3dPath.empty()) W3dRecentAdd(w3dPath);
    if (!PropsActive) return;
    std::string dir, name;
    if (!w3dPath.empty()) {
        size_t s = w3dPath.find_last_of("/\\");
        dir  = (s == std::string::npos) ? "" : w3dPath.substr(0, s);
        name = (s == std::string::npos) ? w3dPath : w3dPath.substr(s + 1);
    }
    UpdateProjectDestination(&dir, &name);
    // "Guardar version vN": el N real segun los <proyecto>_vNN.w3d que hay al lado
    // (se recalcula al abrir un proyecto y tras cada guardado de version)
    if (PropsActive->propProjVersion) PropsActive->propProjVersion->button->text = SaveVersionLabel();
    // el icono del juego viaja con el proyecto: refrescar el boton de la tarjeta Juego
    if (PropsActive->propGameIcon)  PropsActive->propGameIcon->button->text = IconNameGame();
    // la CONFIG de "Compilar juego" tambien viaja con el proyecto (bloque
    // "compilar" del .w3d, cargado en g_projCompile al abrir): refrescar los
    // desplegables de la tarjeta Juego. Los checkboxes (fisica/sonido/debug)
    // apuntan directo a g_projCompile y se refrescan solos.
    if (PropsActive->propGamePlat)     PropsActive->propGamePlat->button->text     = PlatName(g_projCompile.platform);
    if (PropsActive->propGameBackend)  PropsActive->propGameBackend->button->text  = BackendNameGame();
    if (PropsActive->propGameVentMode) PropsActive->propGameVentMode->button->text = VentModeName(g_projCompile.windowMode);
    if (PropsActive->propGameOrient)   PropsActive->propGameOrient->button->text   = OrientationName(g_projCompile.orientation);
    if (PropsActive->propGameAssets)   PropsActive->propGameAssets->button->text   = AssetNameMode(g_projCompile.assetsMode);
    if (PropsActive->propGameUID)    { PropsActive->propGameUID->button->text      = UIDName();
                                        PropsActive->propGameUID->hidden = (g_projCompile.platform != 5) || GameNoCompiler(); }
    g_redraw = true;
}

static void ActionProjOpenPicked(const std::string& path) {
    extern void OpenProjectFrom(const std::string&);
    OpenProjectFrom(path);
}
static void ActionProjOpen() {
    OpenFileBrowser(T("Open project"), T("Open"), ".w3d", ActionProjOpenPicked);
}
// el mismo explorador de "Abrir proyecto", para la pantalla de inicio ("Abrir...")
void ProjectOpenDialog() { ActionProjOpen(); }
// Proyecto nuevo: las plantillas de fábrica y los layouts guardados del usuario.
static PopupMenu* gMenuNewProj = NULL;
static std::vector<std::string> gProjNewLayouts;   // los layouts guardados empiezan en el id 2
static void ActionMenuNewProj(int id) {
    if (id == 1) { NewVideoEditingProject(); return; }
    std::string name;
    if (id >= 2 && id < 2 + (int)gProjNewLayouts.size()) name = gProjNewLayouts[(size_t)(id - 2)];
    else if (id != 0) return;
    NewProjectWithLayout(name);
}
static void ActionNewProj() {
    gProjNewLayouts = W3dLayoutsNames();
    PropButton* b = PropsActive ? PropsActive->propNewProj : NULL;
    if (!b) return;
    if (!gMenuNewProj) { gMenuNewProj = new PopupMenu(); gMenuNewProj->action = ActionMenuNewProj; }
    gMenuNewProj->Clear();
    gMenuNewProj->title = T("New project");
    gMenuNewProj->Add(T("Default"), 0, IconType::object);
    gMenuNewProj->Add(T("Video Editing"), 1, IconType::camera);
    for (size_t i = 0; i < gProjNewLayouts.size(); i++)
        gMenuNewProj->Add(gProjNewLayouts[i], 2 + (int)i, W3dSavedLayoutIcon(gProjNewLayouts[i]));
    if (OpenMenu && OpenMenu != gMenuNewProj) OpenMenu->Close();
    gMenuNewProj->Open(b->button->sx, b->button->sy + b->button->height, MenuScreenW, MenuScreenH);
    OpenMenu = gMenuNewProj;
    g_redraw = true;
}
// valida que el proyecto tenga NOMBRE antes de guardar. Si falta, marca el campo en rojo
// (PropText::error) + avisa por toast, y devuelve false: el caller NO guarda (antes, sin
// nombre, caia silenciosamente en el explorador de "Guardar como" -> parecia que no pasaba nada).
static bool ProjValidateName() {
    if (!PropsActive || !PropsActive->propProjName) return false;
    bool missing = PropsActive->propProjName->field.text.find_first_not_of(" \t") == std::string::npos;
    PropsActive->propProjName->error = missing;
    if (missing) {
        extern void Notify(const std::string&, bool);
        Notify(T("Give the project a name to save it"), true);
        g_redraw = true;
    }
    return !missing;
}
static void ActionProjSave() {
    if (!ProjValidateName()) return;
    std::string r = ProjCompletePath();
    if (SaveW3D(r)) { w3dPath = r; ProjectSyncFields(); }
}
static void ActionProjAs() {
    SaveProjectAs();
}
// "Guardar version vN": guardar normal + UNA COPIA del .w3d recien guardado, al
// lado, como <proyecto>_vNN.w3d (ver SaveVersion.h): el .w3d es un contenedor,
// asi que copiarlo es copiar la version entera. Despues se refresca el label.
static void ActionProjVersion() {
    if (!ProjValidateName()) return;
    SaveVersionRun();
    ProjectSyncFields();   // el boton pasa a "Guardar version v(N+1)"
}



// ROMBO de keyframe del panel: opera sobre el OBJETO ACTIVO en el FRAME ACTUAL.
// rombo de la CAMARA ACTIVA: 3 (verde) = la camara elegida NO es la que dice la pista en este frame (cambio sin
// guardar); 2 = hay un corte en este frame y coincide; 1 = la pista existe y coincide; 0 = no hay pista
static int ActiveCamState(){
    AnimProperty* ap = W3dCamTrack(ActiveSceneAnim, false);
    const char* track = W3dCamInFrame(ActiveSceneAnim, CurrentFrame);
    // SIN PISTA (lo de siempre al arrancar: ninguna camara activa esta animada) no hay nada que marcar. Antes salia en
    // verde "cambio sin guardar" como si hubiera un keyframe; la camara activa se cambia cuando se quiera
    if (!ap || ap->keyframes.empty() || !track) return 0;
    if (!CameraActive || CameraActive->name != track) return 3;
    for (size_t i = 0; i < ap->keyframes.size(); i++) if (ap->keyframes[i].frame == CurrentFrame) return 2;
    return 1;
}
// el rombo de la casilla "Camara activa" de UNA camara (la tarjeta Camara): 0 = la pista no la nombra nunca; 1 = tiene
// algun corte (verde oscuro); 2 = hay un corte con ella en este frame (verde); 3 = la casilla no dice lo que dice la
// pista en este frame (cambio sin guardar: un click lo keya)
static int CamCheckState(Object* o){
    AnimProperty* ap = W3dCamTrack(ActiveSceneAnim, false);
    if (!o || o->getType() != ObjectType::camera || !ap || ap->keyframes.empty()) return 0;
    const char* track = W3dCamInFrame(ActiveSceneAnim, CurrentFrame);
    const bool isActive = CameraActive == static_cast<Camera*>(o);
    const bool trackDiceIs = track && o->name == track;
    for (size_t i = 0; i < ap->keyframes.size(); i++)
        if (ap->keyframes[i].frame == CurrentFrame && trackDiceIs) return isActive ? 2 : 3;
    if (isActive != trackDiceIs) return 3;
    for (size_t i = 0; i < ap->keyframes.size(); i++) {
        const char* n = W3dCamInFrame(ActiveSceneAnim, ap->keyframes[i].frame);
        if (n && o->name == n) return 1;
    }
    return 0;
}
// su rombo: con un corte de ESTA camara en este frame, lo saca; si no, la hace la activa y pone el corte aca
static void CamCheckToggle(Object* o){
    if (!o || o->getType() != ObjectType::camera) return;
    if (ActiveAnimKind == 2) { Notify(T("A game has no keyframes: choose one of its clips in the timeline to animate"), true); return; }
    UndoKeyframesStart();
    AnimProperty* ap = W3dCamTrack(ActiveSceneAnim, false);
    bool removed = false;
    if (ap) for (size_t i = 0; i < ap->keyframes.size(); i++) {
        if (ap->keyframes[i].frame != CurrentFrame) continue;
        const char* n = W3dCamInFrame(ActiveSceneAnim, CurrentFrame);
        if (n && o->name == n) { ap->keyframes.erase(ap->keyframes.begin() + i); removed = true; }
        break;
    }
    if (removed) W3dActiveCamApply(ActiveSceneAnim, CurrentFrame);   // la pista vuelve a mandar
    else { CameraActive = static_cast<Camera*>(o); W3dCamKey(ActiveSceneAnim, CurrentFrame, o->name); }
    UndoKeyframesConfirm();
    PropertiesLayoutDirty = true; g_redraw = true;
}
static void ActiveCamToggle(){
    // "Juego" no tiene keyframes (ver KeysInGame en ObjectMode.cpp): el corte iba a parar al ultimo clip elegido
    if (ActiveAnimKind == 2) { Notify(T("A game has no keyframes: choose one of its clips in the timeline to animate"), true); return; }
    if (!CameraActive) { Notify(T("There is no active camera"), false); return; }
    UndoKeyframesStart();
    const int est = ActiveCamState();
    AnimProperty* ap = W3dCamTrack(ActiveSceneAnim, false);
    if (est == 2 && ap) {                                     // corte aca y coincide: el click lo SACA (como los demas rombos)
        for (size_t i = 0; i < ap->keyframes.size(); i++)
            if (ap->keyframes[i].frame == CurrentFrame) { ap->keyframes.erase(ap->keyframes.begin() + i); break; }
        W3dActiveCamApply(ActiveSceneAnim, CurrentFrame);   // la pista vuelve a mandar
    } else {
        W3dCamKey(ActiveSceneAnim, CurrentFrame, CameraActive->name);   // guarda el CORTE en el frame actual
    }
    UndoKeyframesConfirm();
    PropertiesLayoutDirty = true; g_redraw = true;
}
static int PropertyFrame() {
    return ActiveObj && UI2D_IsElement2D(ActiveObj) ? W3dStripAnimationFrame(ActiveObj, CurrentFrame) : CurrentFrame;
}
static int PropKeyStateHook(int prop, int comp){
    if (ActiveAnimKind == 2) return 0;   // "Juego": los rombos no muestran keyframes (no tiene)
    // un canal de MATERIAL (la tarjeta Material): el material que muestra la tarjeta, en la animacion de escena activa
    if (W3dIsMatChannel(prop)) return AnimMatChannelState(ActiveMaterialUI(), prop, comp, CurrentFrame);
    if (prop == AnimCamActive) return comp == AnimY ? CamCheckState(ActiveObj) : ActiveCamState();
    extern int AnimChannelState(Object*, int, int, int);
    // el FONDO (tarjeta Render): sus curvas son de la COLECCION de la escena, no del objeto elegido
    if (prop == AnimBackground || prop == AnimBackgroundRot || prop == AnimBackgroundTex)
        return SceneCollection ? AnimChannelState(SceneCollection, prop, prop == AnimBackground ? AnimX : comp, CurrentFrame) : 0;
    return ActiveObj ? AnimChannelState(ActiveObj, prop, comp, PropertyFrame()) : 0;
}
static void PropKeyToggleHook(int prop, int comp){
    if (prop == AnimCamActive) { if (comp == AnimY) CamCheckToggle(ActiveObj); else ActiveCamToggle(); return; }
    if (W3dIsMatChannel(prop)) {   // un canal de MATERIAL: pone / saca su keyframe en el frame actual (con Ctrl+Z)
        UndoKeyframesStart();
        AnimMatChannelToggle(ActiveMaterialUI(), prop, comp, CurrentFrame);
        UndoKeyframesConfirm();
        PropertiesLayoutDirty = true; g_redraw = true; RTInvalidate();
        return;
    }
    extern void AnimChannelToggle(Object*, int, int, int);
    if (prop == AnimBackground || prop == AnimBackgroundRot || prop == AnimBackgroundTex) {   // el FONDO: en la coleccion de la escena
        if (SceneCollection) { AnimChannelToggle(SceneCollection, prop, comp, CurrentFrame); PropertiesLayoutDirty = true; g_redraw = true; RTInvalidate(); }
        return;
    }
    if (ActiveObj) {
        const bool element = UI2D_IsElement2D(ActiveObj) || prop == AnimScript;
        if (element) UndoKeyframesStart();
        AnimChannelToggle(ActiveObj, prop, comp, PropertyFrame());
        if (element) UndoKeyframesConfirm();
        PropertiesLayoutDirty = true;
        g_redraw = true;
    }
}

// Start/End/FPS de la animacion del objeto seleccionada (espejos float; AnimSet*
// rutean a la animacion PROPIA cuando kind 3)
float g_objAnimStartF=1, g_objAnimEndF=250, g_objAnimFpsF=30;
PropFloat *gPropObjAnimStart=0, *gPropObjAnimEnd=0, *gPropObjAnimFps=0;
static void ActionObjAnimStart(){ int v=(int)(g_objAnimStartF+0.5f); if(v<0)v=0; AnimSetStart(v); if(CurrentFrame<StartFrame)CurrentFrame=StartFrame; g_redraw=true; }
static void ActionObjAnimEnd(){ int v=(int)(g_objAnimEndF+0.5f); if(v<1)v=1; AnimSetEnd(v); if(CurrentFrame>EndFrame)CurrentFrame=EndFrame; g_redraw=true; }
static void ActionObjAnimFps(){ int v=(int)(g_objAnimFpsF+0.5f); if(v<1)v=1; if(v>120)v=120; AnimSetFps(v); g_objAnimFpsF=(float)v; g_redraw=true; }

// BOTON "Recalcular" del Culling: rearma el reparto de hijos en celdas (metodo Grid; RebuildGrid via MarkDirty).
// Se toca despues de mover/agregar hijos ESTATICOS; en runtime el grid se arma solo al primer frame y se cachea.
static void ActionCullRecalculate(){
    if (ActiveObj && ActiveObj->getType() == ObjectType::culling)
        static_cast<Culling*>(ActiveObj)->MarkDirty();
    g_redraw = true;
}

// DROPDOWN del METODO de culling (Frustum / Grid / Triangulo / BSP): patron de propPvsMethod/propBtnMix.
static PopupMenu* MenuCullMethod = NULL;
static void ActionCullPickedMethod(int id){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::culling) return;
    Culling* cu = static_cast<Culling*>(ActiveObj);
    cu->method = id;
    cu->MarkDirty();                 // al cambiar de metodo, rearma la grilla si aplica
    if (id == Culling::Bsp && cu->bspFile.empty()) Notify(T("BSP: the .w3dbsp file is missing (Culling.bsp)"), false);
    g_redraw = true;
}
static void ActionMenuCullMethod(){
    if (!PropsActive || !PropsActive->propCullMethod) return;
    if (!MenuCullMethod){ MenuCullMethod = new PopupMenu(); MenuCullMethod->action = ActionCullPickedMethod; }
    MenuCullMethod->Clear();
    MenuCullMethod->Add(T("Frustum (AABB)"),  Culling::Frustum,  IconType::visible);
    MenuCullMethod->Add(T("Grid (cells)"),    Culling::Grid,     IconType::grid);
    MenuCullMethod->Add(T("Rail (nodes)"),    Culling::Rail,     IconType::curve); // hijos por nodo, estilo NSD
    MenuCullMethod->Add("BSP (PVS)",          Culling::Bsp,      IconType::empty); // arbol + PVS por cluster (.w3dbsp)
    OpenMenuUnderButton(MenuCullMethod, PropsActive->propCullMethod->button);
}
// ---- tarjeta "Camara activa": las camaras de la escena (recorrido del arbol) ----
static void SceneCameras(Object* o, std::vector<Object*>& out){
    if (!o) return;
    if (o->getType() == ObjectType::camera) out.push_back(o);
    for (size_t i = 0; i < o->Childrens.size(); i++) SceneCameras(o->Childrens[i], out);
}
static std::vector<Object*> gCamMenu;
static PopupMenu* ActiveMenuCam = NULL;
// inserta el CORTE en el frame actual con la camara activa (1 paso de undo, como cualquier keyframe)
static void ActionActiveCamKey(){
    if (!CameraActive) { Notify(T("There is no active camera"), false); return; }
    UndoKeyframesStart();
    W3dCamKey(ActiveSceneAnim, CurrentFrame, CameraActive->name);
    UndoKeyframesConfirm();
    g_redraw = true;
}
static void ActionActivePickedCam(int id){
    if (id < 0 || id >= (int)gCamMenu.size()) return;
    CameraActive = (Camera*)gCamMenu[id];
    extern int ActiveAnimKind;
    if (AutoKeyOn && ActiveAnimKind == 0) ActionActiveCamKey();   // Auto Key prendido: elegir la camara ya deja el corte
    g_redraw = true;
}
static void ActionActiveMenuCam(){
    if (!PropsActive || !PropsActive->propActiveCamSel) return;
    if (!ActiveMenuCam){ ActiveMenuCam = new PopupMenu(); ActiveMenuCam->action = ActionActivePickedCam; }
    gCamMenu.clear(); SceneCameras(SceneCollection, gCamMenu);
    ActiveMenuCam->Clear();
    for (size_t i = 0; i < gCamMenu.size(); i++) ActiveMenuCam->Add(gCamMenu[i]->name, (int)i, IconType::camera);
    OpenMenuUnderButton(ActiveMenuCam, PropsActive->propActiveCamSel->button);
}

// DROPDOWN de la CAMARA de un Recorte: "(ninguna)" = solo recorta; una camara = los hijos se ven desde ella
static PopupMenu* MenuRcCamera = NULL;
// ---- la BIBLIOTECA DE CLIPS DE JERARQUIA del objeto activo (tarjeta Animacion, pestania Objeto). Todos los
//      objetos que la eligen comparten sus clips (una copia en memoria): cualquier jerarquia con los mismos
//      nombres los reproduce con animObjeto(). ----
static PopupMenu* MenuHierLib = NULL;
static std::vector<std::string> gHierLibMenu;   // id-2 -> nombre de la biblioteca
static void ActionHierPickedLib(int id){
    if (!ActiveObj || ActiveObj == SceneCollection) return;
    const std::string prev = (ActiveObj->clipsHier) ? ActiveObj->clipsHier->animset : std::string();
    if (id == 0 && prev.empty()) return;   // (ya no tenia: nada que deshacer)
    if (id >= 2 && id - 2 < (int)gHierLibMenu.size() && gHierLibMenu[(size_t)(id - 2)] == prev && W3dHierResource(ActiveObj)) return;
    if (id >= 2 && id - 2 >= (int)gHierLibMenu.size()) return;
    // la biblioteca elegida se LEE antes de tocar nada: si su entrada no se puede leer, el objeto sigue con la que
    // tenia (sin paso de undo). Asignarla igual lo dejaba sin biblioteca y con el guardado de TODO el proyecto
    // frenado ("no se pudieron leer al abrir", que ademas no era lo que paso) hasta un Ctrl+Z.
    W3dResource* picked = NULL;
    if (id >= 2) {
        std::string reason;
        picked = W3dHierLibraryTake(gHierLibMenu[(size_t)(id - 2)], ActiveObj->name.c_str(), &reason);
        if (!picked) {
            w3dLogfE("[W3D] clips de '%s': la biblioteca '%s' no se pudo leer: %s", ActiveObj->name.c_str(),
                     gHierLibMenu[(size_t)(id - 2)].c_str(), reason.c_str());
            Notify(std::string(T("The clip library could not be read")) + ": \"" + gHierLibMenu[(size_t)(id - 2)] + "\"", true);
            return;
        }
    }
    // Ctrl+Z: la biblioteca que tenia (el paso la retiene: una nueva que quedo sin usuarios sigue viva)
    W3dClipsViewsSync();
    UndoCaptureHierLibrary(ActiveObj);
    if (id == 0) W3dHierRelease(ActiveObj);
    else if (id == 1) W3dHierNewLibrary(ActiveObj, ActiveObj->name);
    else {
        std::string reason;   // (ya esta en memoria: la toma de ahi)
        if (!W3dHierAssign(ActiveObj, gHierLibMenu[(size_t)(id - 2)], &reason))
            Notify(std::string(T("The clip library could not be read")) + ": \"" + gHierLibMenu[(size_t)(id - 2)] + "\"", true);
    }
    if (picked) W3dResourceRelease(picked, W3DREC_PERMANENT);   // (la referencia de la prueba: ya la tiene el objeto)
    W3dClipsActiveViewCheck();   // (la vista de un clip de la biblioteca que se fue ya no se edita)
    W3dResourcesViewInvalidate();
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
// el desplegable desde afuera (el harness: elige por texto como el click en el menu)
bool PropsHierLibPick(const std::string& text){
    if (!ActiveObj || ActiveObj == SceneCollection) return false;
    if (text == "(none)" || text == T("(none)")) { ActionHierPickedLib(0); return true; }
    if (text == "New Library" || text == T("New Library")) { ActionHierPickedLib(1); return true; }
    gHierLibMenu.clear();
    const std::vector<W3dAnimSetRow>& reg = W3dAnimSetsRegistry();
    for (size_t i = 0; i < reg.size(); i++) gHierLibMenu.push_back(reg[i].name);
    std::vector<W3dResource*> all;
    W3dResourcesList(W3DREC_ANIMSET, all);
    for (size_t i = 0; i < all.size(); i++) {
        if (!all[i] || all[i]->state != W3DREC_READY || !all[i]->data) continue;
        const std::string& n = ((const W3dAnimSet*)all[i]->data)->name;
        if (n.empty() || std::find(gHierLibMenu.begin(), gHierLibMenu.end(), n) != gHierLibMenu.end()) continue;
        gHierLibMenu.push_back(n);
    }
    for (size_t i = 0; i < gHierLibMenu.size(); i++) if (gHierLibMenu[i] == text) { ActionHierPickedLib((int)i + 2); return true; }
    return false;
}

// ---- el RETARGET PROPIO del objeto activo (tarjeta Animacion, pestania Objeto) ----
static PopupMenu* MenuObjRetarget = NULL;
static int OwnRetarget(Object* o){
    if (!o) return -1;
    if (o->getType() == ObjectType::armature) return ((Armature*)o)->retarget;
    return o->clipsHier ? o->clipsHier->retarget : -1;
}
static void ActionPickedObjRetarget(int id){
    Object* o = ActiveObj;
    if (!o || o == SceneCollection) return;
    const bool arm = (o->getType() == ObjectType::armature);
    // ids: 0 = el de cada clip (solo raices de jerarquia), 1 = completo, 2 = rotaciones
    const int mode = (id == 2) ? W3D_RETARGET_ROTATIONS : (id == 1 || arm) ? W3D_RETARGET_COMPLETE : -1;
    if (mode == OwnRetarget(o)) return;
    UndoCaptureRetarget(o);
    if (arm) { W3dArmatureRetarget((Armature*)o, mode); InvalidateSkinScene(); }
    else W3dAnimObjectRetarget(o, mode);
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
static void ActionMenuObjRetarget(){
    if (!PropsActive || !PropsActive->propObjRetarget || !ActiveObj || ActiveObj == SceneCollection) return;
    if (!MenuObjRetarget){ MenuObjRetarget = new PopupMenu(); MenuObjRetarget->action = ActionPickedObjRetarget; }
    MenuObjRetarget->Clear();
    if (ActiveObj->getType() != ObjectType::armature) MenuObjRetarget->Add(T("Clip default"), 0, -1);
    MenuObjRetarget->Add(T("Complete"), 1, -1);
    MenuObjRetarget->Add(T("Rotations only"), 2, -1);
    OpenMenuUnderButton(MenuObjRetarget, PropsActive->propObjRetarget->button);
}
// idem desde afuera (el harness): "Clip default" / "Complete" / "Rotations only"
bool PropsObjRetargetPick(const std::string& text){
    if (text == "Clip default" || text == T("Clip default")) { ActionPickedObjRetarget(0); return true; }
    if (text == "Complete" || text == T("Complete")) { ActionPickedObjRetarget(1); return true; }
    if (text == "Rotations only" || text == T("Rotations only")) { ActionPickedObjRetarget(2); return true; }
    return false;
}
static void ActionMenuHierLib(){
    if (!PropsActive || !PropsActive->propHierLib || !ActiveObj || ActiveObj == SceneCollection) return;
    if (!MenuHierLib){ MenuHierLib = new PopupMenu(); MenuHierLib->action = ActionHierPickedLib; }
    // las del registro del proyecto y las que viven en memoria (todavia sin guardar), sin repetir
    gHierLibMenu.clear();
    const std::vector<W3dAnimSetRow>& reg = W3dAnimSetsRegistry();
    for (size_t i = 0; i < reg.size(); i++) gHierLibMenu.push_back(reg[i].name);
    std::vector<W3dResource*> all;
    W3dResourcesList(W3DREC_ANIMSET, all);
    for (size_t i = 0; i < all.size(); i++) {
        if (!all[i] || all[i]->state != W3DREC_READY || !all[i]->data) continue;
        const std::string& n = ((const W3dAnimSet*)all[i]->data)->name;
        if (n.empty() || std::find(gHierLibMenu.begin(), gHierLibMenu.end(), n) != gHierLibMenu.end()) continue;
        gHierLibMenu.push_back(n);
    }
    MenuHierLib->Clear();
    MenuHierLib->Add(T("(none)"), 0, IconType::empty);
    MenuHierLib->Add(T("New Library"), 1, IconType::plus);
    for (size_t i = 0; i < gHierLibMenu.size(); i++) MenuHierLib->Add(gHierLibMenu[i], (int)i + 2, IconType::animation);
    OpenMenuUnderButton(MenuHierLib, PropsActive->propHierLib->button);
}

// ---- el RETARGET por defecto del clip de jerarquia elegido (tarjeta Animacion) ----
static PopupMenu* MenuClipRetarget = NULL;
static void ActionPickedClipRetarget(int id){
    if (!W3dClipViewLive(ActiveSceneAnim)) return;
    SceneAnimation* v = SceneAnimations[(size_t)ActiveSceneAnim];
    W3dClipHier* c = v->clipHier;
    const int mode = (id == 1) ? W3D_RETARGET_ROTATIONS : W3D_RETARGET_COMPLETE;
    if (c->retarget != mode) {
        W3dClipsViewsSync();
        UndoCaptureClipHier(W3dHierResource(v->owner), c);   // Ctrl+Z: el modo que tenia
        c->retarget = mode; c->version++; v->versionView = c->version;
    }
    g_redraw = true;
}
// idem desde afuera (el harness): "Complete" / "Rotations only"
bool PropsClipRetargetPick(const std::string& text){
    if (text == "Complete" || text == T("Complete")) { ActionPickedClipRetarget(0); return true; }
    if (text == "Rotations only" || text == T("Rotations only")) { ActionPickedClipRetarget(1); return true; }
    return false;
}
static void ActionMenuClipRetarget(){
    if (!PropsActive || !PropsActive->propClipRetarget || !W3dClipViewLive(ActiveSceneAnim)) return;
    if (!MenuClipRetarget){ MenuClipRetarget = new PopupMenu(); MenuClipRetarget->action = ActionPickedClipRetarget; }
    MenuClipRetarget->Clear();
    MenuClipRetarget->Add(T("Complete"), 0, -1);
    MenuClipRetarget->Add(T("Rotations only"), 1, -1);
    OpenMenuUnderButton(MenuClipRetarget, PropsActive->propClipRetarget->button);
}

static void ActionRcPickedCamera(int id){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::clip) return;
    ClipRegion* rc = (ClipRegion*)ActiveObj;
    if (id <= 0) rc->camera.clear();
    else if (id - 1 < (int)gCamMenu.size()) rc->camera = gCamMenu[id - 1]->name;
    if (PropsActive && PropsActive->propRcCamera) PropsActive->propRcCamera->button->text = rc->camera.empty() ? T("(none)") : rc->camera;
    g_redraw = true;
}
static void ActionMenuRcCamera(){
    if (!PropsActive || !PropsActive->propRcCamera) return;
    if (!MenuRcCamera){ MenuRcCamera = new PopupMenu(); MenuRcCamera->action = ActionRcPickedCamera; }
    gCamMenu.clear(); SceneCameras(SceneCollection, gCamMenu);
    MenuRcCamera->Clear();
    MenuRcCamera->Add(T("(none)"), 0, IconType::empty);
    for (size_t i = 0; i < gCamMenu.size(); i++) MenuRcCamera->Add(gCamMenu[i]->name, (int)i + 1, IconType::camera);
    OpenMenuUnderButton(MenuRcCamera, PropsActive->propRcCamera->button);
}

// EL ARCHIVO del Sonido: los sonidos del proyecto (soltar un .wav en la biblioteca o en la vista 3D los agrega)
static PopupMenu* MenuSoundFile = NULL;
static std::vector<std::string> gSoundFiles;
// el .wav elegido en el explorador: queda afuera (referencia externa, como una textura) y es el del Sonido activo
// la tarjeta Sonido se arma cuando CAMBIA el objeto activo: elegir otro archivo no la rearmaba y seguia diciendo
// "Ninguno". Se la olvida para que se rearme ya (como al tildar Posicional)
static void SoundRefreshCard(){
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    PropertiesLayoutDirty = true;
}
static void BrowserSoundFile(const std::string& pickedPath){
    if (!ActiveObj || ActiveObj->getType() != ObjectType::sound) return;
    Sound* s = static_cast<Sound*>(ActiveObj);
    s->file = W3dLoadExternal(pickedPath);
    W3dResourcesViewInvalidate();
    extern void W3dTouchedChanges(); W3dTouchedChanges();
    SoundRefreshCard();
    g_redraw = true;
}
static const int kSoundLoadId = 1000000;   // (lejos de los sonidos: 1..N)
static void ActionSoundPickedFile(int id){
    // (el "Cargar..." va con un id POSITIVO: los menus no ejecutan los negativos -con -2 no abria el explorador-)
    if (id == kSoundLoadId) { OpenFileBrowser(T("Load sound"), T("Open"), ".wav .mp3", BrowserSoundFile); return; }
    if (id < 0 || !ActiveObj || ActiveObj->getType() != ObjectType::sound) return;
    Sound* s = static_cast<Sound*>(ActiveObj);
    s->file = (id >= 1 && id <= (int)gSoundFiles.size()) ? gSoundFiles[(size_t)id - 1] : std::string();
    W3dResourcesViewInvalidate();
    SoundRefreshCard();
    g_redraw = true;
}
static void ActionMenuSoundFile(){
    if (!PropsActive || !PropsActive->propSoundFile) return;
    if (!ActiveObj || ActiveObj->getType() != ObjectType::sound) return;
    if (!MenuSoundFile){ MenuSoundFile = new PopupMenu(); MenuSoundFile->action = ActionSoundPickedFile; }
    MenuSoundFile->Clear();
    MenuSoundFile->title = T("Sound");
    std::vector<W3dResourceItem> it; W3dViewRecList(W3D_VIEW_SOUNDS, it);
    gSoundFiles.clear();
    const std::string& current = static_cast<Sound*>(ActiveObj)->file;
    MenuItem* n = MenuSoundFile->Add(T("None"), 0, IconType::empty); if (n) n->green = current.empty();
    for (size_t i = 0; i < it.size(); i++) {
        gSoundFiles.push_back(it[i].id);
        MenuItem* m = MenuSoundFile->Add(it[i].name, (int)i + 1, IconType::sound);
        if (m) m->green = (it[i].id == current);
    }
    // (separado con una linea) CARGAR uno del disco con el explorador: entra al proyecto como cualquier asset
    MenuItem* load = MenuSoundFile->Add(T("Load sound from the file browser..."), kSoundLoadId, IconType::folder);
    if (load) load->lineUp = true;
    OpenMenuUnderButton(MenuSoundFile, PropsActive->propSoundFile->button);
}

// tildar / destildar "Posicional (3D)": las filas que dependen de eso (paneo / radio, alcance, ver alcance) se
// rearman YA (antes recien al elegir otro objeto)
static void ActionPositionalSound(){
    // (el bind de la tarjeta corre solo cuando CAMBIA el objeto activo -target-: se lo olvida para que corra ya)
    if (PropsActive) { PropsActive->target = NULL; PropsActive->RefreshTargetProperties(); }
    PropertiesLayoutDirty = true;
    g_redraw = true;
}

// nombre visible del metodo para el texto del boton
static const char* CullMethodLabel(int m){
    switch (m) {
        case Culling::Grid:      return T("Grid (cells)");
        case Culling::Rail:      return T("Rail (nodes)");
        case Culling::Bsp:       return "BSP (PVS)";
        default:                 return T("Frustum (AABB)");
    }
}

// LAS FILAS COMUNES de las tarjetas de los elementos 2D (Rows2D en Properties.h), en el orden en que van en cada tarjeta
static void AddOpac2D(GroupPropertie* g, Rows2D& r);
static void AddHead2D(GroupPropertie* g, Rows2D& r, bool video = false) {
    g->reserveKeyBtn = true;
    r.name = new PropText(T("Name"), "");
    g->properties.push_back(r.name);
    if (video) {
        AddOpac2D(g, r);
        r.mix = new PropButton(T("Blend"), IconType::material);
        r.mix->withLabel = true;
        r.mix->button->dropdown = true;
        r.mix->action = ActionMenuImgMix;
        r.mix->animProp = AnimElement2D; r.mix->animComp = ElementBlend;
        g->properties.push_back(r.mix);
    }
    r.posAbs = new PropBool(T("Pixels"));
    r.posAbs->onChange = ActionPos2DAbsToggle;
    g->properties.push_back(r.posAbs);
    r.posX = new PropFloat(T("Location X"));
    r.posX->animProp = AnimPosition; r.posX->animComp = AnimX;
    g->properties.push_back(r.posX);
    r.posY = new PropFloat("Y");
    r.posY->animProp = AnimPosition; r.posY->animComp = AnimY;
    g->properties.push_back(r.posY);
    r.posZ = new PropFloat("Z");
    r.posZ->animProp = AnimPosition; r.posZ->animComp = AnimZ;
    g->properties.push_back(r.posZ);
    r.rot = new PropFloat(T("Rotation"), "°");
    r.rot->animProp = AnimElement2D; r.rot->animComp = ElementRotation;
    g->properties.push_back(r.rot);
    r.scaleX = new PropFloat(T("Scale X"));
    r.scaleX->animProp = AnimScale; r.scaleX->animComp = AnimX;
    g->properties.push_back(r.scaleX);
    r.scaleY = new PropFloat("Y");
    r.scaleY->animProp = AnimScale; r.scaleY->animComp = AnimY;
    g->properties.push_back(r.scaleY);
    r.weight = new PropFloat(T("Weight"));
    r.weight->SetRange(0.01f, 100.0f);
    g->properties.push_back(r.weight);
}
static void AddSize2D(GroupPropertie* g, Rows2D& r){   // ancho, alto y su unidad (fraccion / px / escalado)
    r.width = new PropFloat(T("Width"), "px");     g->properties.push_back(r.width);  r.width->SetRange(1.0f, 8192.0f);
    r.height = new PropFloat(T("Height"), "px");   g->properties.push_back(r.height); r.height->SetRange(1.0f, 8192.0f);
    r.width->animProp = AnimElement2D; r.width->animComp = ElementWidth;
    r.height->animProp = AnimElement2D; r.height->animComp = ElementHeight;
    r.unit = new PropButton(T("Unit"));            g->properties.push_back(r.unit);
    r.unit->withLabel = true; r.unit->button->dropdown = true; r.unit->action = ActionMenuSizeMode;
}
static void AddAnchor2D(GroupPropertie* g, Rows2D& r){
    r.anchor = new PropButton(T("Anchor"));        g->properties.push_back(r.anchor);
    r.anchor->withLabel = true; r.anchor->button->dropdown = true; r.anchor->action = ActionMenuAnchor2D;
}
static void AddOpac2D(GroupPropertie* g, Rows2D& r){
    r.opac = new PropFloat(T("Opacity"));          g->properties.push_back(r.opac);
    r.opac->animProp = AnimElement2D; r.opac->animComp = ElementOpacity;
    r.opac->SetRange(0.0f, 1.0f); r.opac->fineStep = 0.01f; r.opac->thickStep = 0.1f; r.opac->dragStep = 0.005f;
}

// enlaza las filas COMUNES de un tipo 2D (Rows2D) a su elemento; NULL = el activo no es de ese tipo (las filas se van)
static void Bind2D(Rows2D& r, Element2D* e){
    if (r.posX){ r.posX->value = e ? &g_pos2dX : NULL; r.posX->onChange = ActionPos2DEdited; }
    if (r.posY){ r.posY->value = e ? &g_pos2dY : NULL; r.posY->onChange = ActionPos2DEdited; }
    if (r.posZ) r.posZ->value = e ? &e->pos.z : NULL;
    if (r.posAbs) r.posAbs->value = e ? &g_pos2dAbs : NULL;
    if (r.rot) r.rot->value = e ? &e->rot2d : NULL;
    if (r.scaleX) r.scaleX->value = e ? &e->scale.x : NULL;
    if (r.scaleY) r.scaleY->value = e ? &e->scale.y : NULL;
    if (r.mix && e) r.mix->button->text = MixName(e->mix);
    if (r.opac) r.opac->value = e ? &e->opacity : NULL;
    if (r.width){   // (el texto y el boton no tienen tamano: se miden por su contenido)
        r.width->value = e ? &e->width : NULL;
        r.height->value = e ? &e->height : NULL;
        if (e) r.unit->button->text = ModeNameSize(e->sizeMode);
        FitRowSize(r.width, e ? e->sizeMode : TAM2D_PX);
        FitRowSize(r.height, e ? e->sizeMode : TAM2D_PX);
    }
    if (e && r.anchor) r.anchor->button->text = T2dAnchorName(e->anchor);
}
#if defined(W3D_SYMBIAN) && defined(__CC_ARM)
// RVCT 2.2 tarda varios minutos en optimizar esta construccion de tarjetas.
#pragma push
#pragma O1
#endif

void Properties::BuildGroups(){
    W3dBuildStripProperties(*this);
    propTransform = new GroupPropertie(T("Transform"));
    propTransform->reserveKeyBtn = true;   // columna del boton de keyframe a la derecha

    propTransform->properties.push_back(new PropFloat(T("Location X")));
    propTransform->properties.push_back(new PropFloat("Y"));
    propTransform->properties.push_back(new PropFloat("Z"));

    propTransform->properties.push_back(new PropGap(""));

    // selector de modo de rotacion (dropdown) + campos W/X/Y/Z. Que campos se
    // muestran (W solo en Quaternion/Axis) y a que apuntan lo hace RefreshTarget.
    propRotMode = new PropButton(T("Mode"));                            // [4]
    propRotMode->withLabel = true;   // label a la izquierda, el desplegable a la derecha
    propRotMode->button->dropdown = true;
    propRotMode->action = ActionMenuRotMode;
    propTransform->properties.push_back(propRotMode);
    propTransform->properties.push_back(new PropFloat(T("Rotation W"))); // [5] (condicional)
    propTransform->properties.push_back(new PropFloat(T("Rotation X"))); // [6]
    propTransform->properties.push_back(new PropFloat("Y"));          // [7]
    propTransform->properties.push_back(new PropFloat("Z"));          // [8]
    for (int r = 5; r <= 8; r++) {
        PropFloat* row = static_cast<PropFloat*>(propTransform->properties[r]);
        row->onBeforeChange = BeforeRotationProperty;
        row->onChange = RotationPropertyChanged;
    }

    propTransform->properties.push_back(new PropGap(""));

    propTransform->properties.push_back(new PropFloat(T("Scale X")));
    propTransform->properties.push_back(new PropFloat("Y"));
    propTransform->properties.push_back(new PropFloat("Z"));

    // NOMBRE del objeto (campo de texto tipo render, NO un boton): se ve el nombre y al clickear se edita (teclado en
    // tactil). El commit -> ActiveObj->name (uniquificado) lo hace SyncObjectName por frame. Antes era un boton
    // "Rename" que se volvia input pero no sacaba teclado en Android (inconsistente). El nombre del objeto no se ve en
    // otro lado, asi que aca SI conviene el campo (en material/uv/color el nombre ya se ve -> se dejaron como boton).
    propNameObj = new PropText(T("Name"), "");
    propTransform->properties.push_back(propNameObj);

    // canal de animacion (rombo de keyframe a la izquierda) en pos/rot/escala.
    // Se ubican por INDICE del push de arriba: LocX[0] Y[1] Z[2], RotX[6] Y[7] Z[8], SclX[10] Y[11] Z[12]
    { PropFloat* pf;
      pf=(PropFloat*)propTransform->properties[0]; pf->animProp=AnimPosition; pf->animComp=AnimX;
      pf=(PropFloat*)propTransform->properties[1]; pf->animProp=AnimPosition; pf->animComp=AnimZ; // el campo "Y" es pos.z (display Z-up)
      pf=(PropFloat*)propTransform->properties[2]; pf->animProp=AnimPosition; pf->animComp=AnimY; // el campo "Z" es pos.y
      pf=(PropFloat*)propTransform->properties[6]; pf->animProp=AnimRotation; pf->animComp=AnimX;
      // la rotacion y la escala tambien Z-ARRIBA (desde el 2026-11-11, como la posicion y como Lua): su "Y" es la z
      // interna y su "Z" la y (la vertical)
      pf=(PropFloat*)propTransform->properties[7]; pf->animProp=AnimRotation; pf->animComp=AnimZ;
      pf=(PropFloat*)propTransform->properties[8]; pf->animProp=AnimRotation; pf->animComp=AnimY;
      pf=(PropFloat*)propTransform->properties[10]; pf->animProp=AnimScale; pf->animComp=AnimX;
      pf=(PropFloat*)propTransform->properties[11]; pf->animProp=AnimScale; pf->animComp=AnimZ;
      pf=(PropFloat*)propTransform->properties[12]; pf->animProp=AnimScale; pf->animComp=AnimY; }
    // checkboxes VISIBLE + RENDERIZAR (propiedades del objeto que nunca se mostraban;
    // animables: la curva 0/1 dice si en ese frame se ve / se renderiza)
    propObjVisible = new PropBool(T("Visible"));
    propObjVisible->animProp = AnimVisible; propObjVisible->animComp = AnimX;
    propTransform->properties.push_back(propObjVisible);
    propObjRender = new PropBool(T("Renderable"));
    propObjRender->animProp = AnimRender; propObjRender->animComp = AnimX;
    propTransform->properties.push_back(propObjRender);
    // LINEAS PARENTALES por objeto. El flag existia desde siempre (Objects.h) y lo leia
    // el render, pero NUNCA se expuso: no habia forma de apagarlas salvo el toggle global
    // del menu Overlays. Va en propTransform, que es la tarjeta GENERICA bindeada a
    // ActiveObj sin mirar getType(), asi que queda universal para TODOS los tipos: es lo
    // que permite apagarle las lineas al EscenarioCulling (52 hijos = 52 lineas que
    // molestan a la vista y se calculan por frame) sin perder las de los demas.
    propObjRelLines = new PropBool(T("Relationship Lines"));
    propTransform->properties.push_back(propObjRelLines);
    // ESTATICO vs DINAMICO: flag universal del objeto que usa el Culling metodo=Grid (estatico=cacheado en su
    // celda, dinamico=re-medido por frame). Va en la tarjeta generica (bindea a ActiveObj sin mirar getType);
    // el gate de propTransform (activeTab==1 && !es2D) la deja 3D-only. Solo importa dentro de un Culling.
    propObjStatic = new PropBool(T("Static"));
    propTransform->properties.push_back(propObjStatic);
    // LAS SOMBRAS EN TIEMPO REAL (la tarjeta de la pestania Render): si la malla tapa la luz y si se oscurece. Solo las
    // mallas (en el resto la fila no tiene valor y no ocupa lugar)
    propObjProjShadow = new PropBool(T("Cast shadows"));
    propTransform->properties.push_back(propObjProjShadow);
    propObjRecShadow = new PropBool(T("Receive shadows"));
    propTransform->properties.push_back(propObjRecShadow);
    // LA LUZ PRECALCULADA: si la luz le rebota (la indirecta) y si es un captador de sombras (solo las recibe)
    propObjBounces = new PropBool(T("Light bounce"));
    propTransform->properties.push_back(propObjBounces);
    propObjPicker = new PropBool(T("Shadow catcher"));
    propTransform->properties.push_back(propObjPicker);
    // LAS SONDAS: si lo ven (apagado: la sonda de un auto, que va adentro, no ve la carroceria)
    propObjInProbes = new PropBool(T("Visible in probes"));
    propTransform->properties.push_back(propObjInProbes);
    GroupProperties.push_back(propTransform);

    // ===== pestania OBJETO: tarjeta "Animacion" — las animaciones DEL objeto
    // (contenedores; hoy: vertex anims de la malla). Lista + New + Delete. =====
    propObjAnim = new GroupPropertie(T("Animation"));
    propListObjAnims = new PropListMeshParts(T("Animation"));
    propListObjAnims->mode = 7;
    propObjAnim->properties.push_back(propListObjAnims);
    // rango + fps de la animacion seleccionada
    { PropFloat* pS = new PropFloat(T("Start")); pS->integer=true; pS->fineStep=1; pS->thickStep=10; pS->dragStep=1;
      pS->value=&g_objAnimStartF; pS->onChange=ActionObjAnimStart; gPropObjAnimStart=pS;
      propObjAnim->properties.push_back(pS); }
    { PropFloat* pE = new PropFloat(T("End")); pE->integer=true; pE->fineStep=1; pE->thickStep=10; pE->dragStep=1;
      pE->value=&g_objAnimEndF; pE->onChange=ActionObjAnimEnd; gPropObjAnimEnd=pE;
      propObjAnim->properties.push_back(pE); }
    { PropFloat* pF = new PropFloat(T("FPS")); pF->integer=true; pF->SetRange(1,120); pF->fineStep=1; pF->thickStep=5; pF->dragStep=1;
      pF->value=&g_objAnimFpsF; pF->onChange=ActionObjAnimFps; gPropObjAnimFps=pF;
      propObjAnim->properties.push_back(pF); }
    { PropButton* pb = new PropButton(T("New Animation"), IconType::keyframe);
      pb->action = ActionObjAnimNew;
      propObjAnim->properties.push_back(pb); }
    { PropButton* pb = new PropButton(T("Delete"), -1);
      pb->action = ActionObjAnimDel;
      propObjAnim->properties.push_back(pb); }
    // su BIBLIOTECA de clips de jerarquia (los que anima a si mismo y a sus hijos: animObjeto de lua)
    propHierLib = new PropButton(T("Clips"), IconType::animation);   // (label "Clips"; el boton, la biblioteca)
    propHierLib->button->dropdown = true;
    propHierLib->withLabel = true;
    propHierLib->action = ActionMenuHierLib;
    propObjAnim->properties.push_back(propHierLib);
    // su RETARGET propio (animRetarget de lua): con que proporciones reproduce clips grabados en otro tamano
    propObjRetarget = new PropButton(T("Retarget"), -1);
    propObjRetarget->button->dropdown = true;
    propObjRetarget->withLabel = true;
    propObjRetarget->action = ActionMenuObjRetarget;
    propObjAnim->properties.push_back(propObjRetarget);
    GroupProperties.push_back(propObjAnim);

    // ===== Tarjeta "Texto" (elemento Text2D del Editor 2D) =====
    // ARRIBA de todo: Nombre y Posicion (los elementos 2D no muestran el tab Objeto; esto
    // era lo unico que se usaba de ahi)
    propText2D = new GroupPropertie(T("Text"));
    propText2D->icon = (int)IconType::list;
    AddHead2D(propText2D, rowsT2d);
    propT2dText = new PropText(T("Text"), "");
    propText2D->properties.push_back(propT2dText);
    // TIPO del contenido (string / number / float) + decimales del float
    propT2dType = new PropButton(T("Type"));
    propT2dType->withLabel = true;
    propT2dType->button->dropdown = true;
    propT2dType->action = ActionMenuT2dType;
    propText2D->properties.push_back(propT2dType);
    propT2dDec = new PropFloat(T("Decimals"));
    propT2dDec->SetRange(0.0f, 8.0f); propT2dDec->integer = true;
    propText2D->properties.push_back(propT2dDec);
    propT2dSize = new PropFloat(T("Size"), "px");
    propT2dSize->SetRange(1.0f, 2000.0f);
    propText2D->properties.push_back(propT2dSize);
    // desplegables: label a la IZQUIERDA, el boton del menu a la DERECHA (withLabel)
    // la FUENTE va entre Rotacion y Align X (molestaba entre ancla y alineacion)
    propT2dFont = new PropButton(T("Font"));
    propT2dFont->withLabel = true;
    propT2dFont->button->dropdown = true;
    propT2dFont->action = ActionMenuT2dFont;
    propText2D->properties.push_back(propT2dFont);
    // LINEAS (una / por palabras / donde sea) + ajustar el tamano al area disponible
    propT2dLines = new PropButton(T("Lines"));
    propT2dLines->withLabel = true;
    propT2dLines->button->dropdown = true;
    propT2dLines->action = ActionMenuT2dLines;
    propText2D->properties.push_back(propT2dLines);
    propT2dAutoSize = new PropBool(T("Auto Fit"));
    propText2D->properties.push_back(propT2dAutoSize);
    propT2dAlignH = new PropButton(T("Align X"));
    propT2dAlignH->withLabel = true;
    propT2dAlignH->button->dropdown = true;
    propT2dAlignH->action = ActionMenuT2dAlignH;
    propText2D->properties.push_back(propT2dAlignH);
    propT2dAlignV = new PropButton(T("Align Y"));
    propT2dAlignV->withLabel = true;
    propT2dAlignV->button->dropdown = true;
    propT2dAlignV->action = ActionMenuT2dAlignV;
    propText2D->properties.push_back(propT2dAlignV);
    // ANCLA: desde donde se mide la posicion (el centro del padre por defecto, o bordes/esquinas).
    // Es lo que hace que la interfaz se ADAPTE al tamano de la ventana.
    AddAnchor2D(propText2D, rowsT2d); AddOpac2D(propText2D, rowsT2d);
    propT2dPal = new PropButton(T("Palette"));   // color de la paleta del UI (o propio)
    propT2dPal->withLabel = true;
    propT2dPal->button->dropdown = true;
    propT2dPal->action = ActionPalT2d;
    propText2D->properties.push_back(propT2dPal);
    propT2dColor = new PropColor(T("Color"));   // el color al FINAL de la lista
    propText2D->properties.push_back(propT2dColor);
    GroupProperties.push_back(propText2D);

    // ===== Tarjeta "Imagen" (elemento Image2D del Editor 2D) =====
    propImage2D = new GroupPropertie(T("Image"));
    propImage2D->icon = (int)IconType::photo;
    AddHead2D(propImage2D, rowsImg);
    propImgTexture = new PropButton(T("Texture"));   // abre el file browser (con vista previa)
    propImgTexture->withLabel = true;
    propImgTexture->action = ActionImgTexture;
    propImgTexture->button->dropdown = true;
    propImage2D->properties.push_back(propImgTexture);
    AddSize2D(propImage2D, rowsImg);
    // como se acomoda la textura en el rect: estirar / ajustar (bandas) / cover (recorta)
    propImgMode = new PropButton(T("Mode"));
    propImgMode->withLabel = true;
    propImgMode->button->dropdown = true;
    propImgMode->action = ActionMenuImgMode;
    propImage2D->properties.push_back(propImgMode);
    AddAnchor2D(propImage2D, rowsImg); AddOpac2D(propImage2D, rowsImg);
    propImgAlpha = new PropBool(T("Alpha"));   // usar el canal alpha de la textura
    propImage2D->properties.push_back(propImgAlpha);
    propImgMix = new PropButton(T("Blend"), IconType::material);
    propImgMix->button->dropdown = true;
    propImgMix->action = ActionMenuImgMix;
    propImgMix->animProp = AnimElement2D; propImgMix->animComp = ElementBlend;
    propImage2D->properties.push_back(propImgMix);
    propImgFilter = new PropBool(T("Filtering"));   // off = NEAREST (pixel-perfect)
    propImage2D->properties.push_back(propImgFilter);
    propImgPal = new PropButton(T("Palette"));
    propImgPal->withLabel = true;
    propImgPal->button->dropdown = true;
    propImgPal->action = ActionPalImg;
    propImage2D->properties.push_back(propImgPal);
    propImgColor = new PropColor(T("Color"));   // tinte (blanco = tal cual)
    propImage2D->properties.push_back(propImgColor);
    GroupProperties.push_back(propImage2D);

    // ===== Tarjeta "Rectangulo" (color solido o transparente: acomoda hijos) =====
    propRect2D = new GroupPropertie(T("Rectangle"));
    propRect2D->icon = (int)IconType::plane;
    AddHead2D(propRect2D, rowsRect); AddSize2D(propRect2D, rowsRect); AddAnchor2D(propRect2D, rowsRect); AddOpac2D(propRect2D, rowsRect);
    propRectPal = new PropButton(T("Palette"));
    propRectPal->withLabel = true;
    propRectPal->button->dropdown = true;
    propRectPal->action = ActionPalRect;
    propRect2D->properties.push_back(propRectPal);
    propRectColor = new PropColor(T("Color"));   // alpha 0 = 100% transparente (solo acomoda)
    propRect2D->properties.push_back(propRectColor);
    GroupProperties.push_back(propRect2D);

    // ===== Tarjeta "Contenedor" (rectangulo invisible: solo ordena a sus hijos) =====
    propCont2D = new GroupPropertie(T("Container"));
    propCont2D->icon = (int)IconType::folder;
    AddHead2D(propCont2D, rowsCont); AddSize2D(propCont2D, rowsCont); AddAnchor2D(propCont2D, rowsCont); AddOpac2D(propCont2D, rowsCont);
    GroupProperties.push_back(propCont2D);

    // ===== Tarjeta "Slice 9" (imagen con bordes fijos) =====
    propS9card = new GroupPropertie("Slice 9");
    propS9card->icon = (int)IconType::grid;
    AddHead2D(propS9card, rowsS9);
    propS9Texture = new PropButton(T("Texture"));
    propS9Texture->withLabel = true;
    propS9Texture->action = ActionS9Texture;
    propS9Texture->button->dropdown = true;
    propS9card->properties.push_back(propS9Texture);
    AddSize2D(propS9card, rowsS9);
    // el borde: cuanto mide en el ARCHIVO (por eje: esquinas rectangulares si difieren;
    // minimo 1, maximo la mitad de la imagen menos 1) y a que escala se dibuja
    propS9BorderX = new PropFloat(T("Border X"), "px");
    propS9BorderX->SetRange(1.0f, 512.0f); propS9BorderX->integer = true;
    propS9card->properties.push_back(propS9BorderX);
    propS9BorderY = new PropFloat(T("Border Y"), "px");
    propS9BorderY->SetRange(1.0f, 512.0f); propS9BorderY->integer = true;
    propS9card->properties.push_back(propS9BorderY);
    propS9EscBorder = new PropFloat(T("Border Scale"));
    propS9EscBorder->SetRange(0.05f, 16.0f);
    propS9EscBorder->fineStep = 0.05f; propS9EscBorder->thickStep = 0.5f; propS9EscBorder->dragStep = 0.01f;
    propS9card->properties.push_back(propS9EscBorder);
    AddAnchor2D(propS9card, rowsS9); AddOpac2D(propS9card, rowsS9);
    propS9Filter = new PropBool(T("Filtering"));
    propS9card->properties.push_back(propS9Filter);
    propS9Pal = new PropButton(T("Palette"));
    propS9Pal->withLabel = true;
    propS9Pal->button->dropdown = true;
    propS9Pal->action = ActionPalS9;
    propS9card->properties.push_back(propS9Pal);
    propS9Color = new PropColor(T("Color"));   // tinte (el arte del editor es blanco)
    propS9card->properties.push_back(propS9Color);
    GroupProperties.push_back(propS9card);

    // ===== Tarjeta "Boton" (card con texto y/o icono, estilo Whisk3D) =====
    propBtn2D = new GroupPropertie(T("Button"));
    propBtn2D->icon = (int)IconType::object;
    AddHead2D(propBtn2D, rowsBtn);
    propBtnText = new PropText(T("Text"), "");
    propBtn2D->properties.push_back(propBtnText);
    propBtnIcon = new PropButton(T("Icon"));   // un png (10x10 estilo Whisk3D, o el que sea)
    propBtnIcon->withLabel = true;
    propBtnIcon->action = ActionBtnIcon;
    propBtnIcon->button->dropdown = true;
    propBtn2D->properties.push_back(propBtnIcon);
    const char* iconCorners[] = {"U0", "V0", "U1", "V1"};
    for (int i = 0; i < 4; ++i) {
        PropFloat* corner = new PropFloat(iconCorners[i]);
        corner->SetRange(0.0f, 1.0f);
        corner->fineStep = 0.001f;
        corner->thickStep = 0.1f;
        corner->dragStep = 0.001f;
        propBtnIconUV[i] = corner;
        propBtn2D->properties.push_back(corner);
    }
    propBtnFilter = new PropBool(T("Filtering"));
    propBtn2D->properties.push_back(propBtnFilter);
    propBtnSize = new PropFloat(T("Size"), "px");
    propBtnSize->SetRange(1.0f, 512.0f);
    propBtn2D->properties.push_back(propBtnSize);
    propBtnPad = new PropFloat(T("Padding"), "px");
    propBtnPad->SetRange(0.0f, 256.0f);
    propBtn2D->properties.push_back(propBtnPad);
    AddSize2D(propBtn2D, rowsBtn);
    AddAnchor2D(propBtn2D, rowsBtn); AddOpac2D(propBtn2D, rowsBtn);
    // cada color puede ser PROPIO o apuntar a la PALETA del UI (un puntero, no una copia).
    // El swatch de abajo lleva el MISMO label que su desplegable (sin nombre no se sabia
    // cual era cual).
    propBtnPalBackground = new PropButton(T("Background"));
    propBtnPalBackground->withLabel = true;
    propBtnPalBackground->button->dropdown = true;
    propBtnPalBackground->action = ActionPalBtnBackground;
    propBtn2D->properties.push_back(propBtnPalBackground);
    propBtnColBackground = new PropColor(T("Background"));
    propBtn2D->properties.push_back(propBtnColBackground);
    propBtnPalText = new PropButton(T("Text Color"));
    propBtnPalText->withLabel = true;
    propBtnPalText->button->dropdown = true;
    propBtnPalText->action = ActionPalBtnText;
    propBtn2D->properties.push_back(propBtnPalText);
    propBtnColText = new PropColor(T("Text Color"));
    propBtn2D->properties.push_back(propBtnColText);
    propBtnPalBorder = new PropButton(T("Border Color"));
    propBtnPalBorder->withLabel = true;
    propBtnPalBorder->button->dropdown = true;
    propBtnPalBorder->action = ActionPalBtnBorder;
    propBtn2D->properties.push_back(propBtnPalBorder);
    propBtnColBorder = new PropColor(T("Border Color"));
    propBtn2D->properties.push_back(propBtnColBorder);
    // el borde de HOVER (mouse-over): tambien propio o de la paleta
    propBtnPalHover = new PropButton(T("Hover"));
    propBtnPalHover->withLabel = true;
    propBtnPalHover->button->dropdown = true;
    propBtnPalHover->action = ActionPalBtnHover;
    propBtn2D->properties.push_back(propBtnPalHover);
    propBtnColHover = new PropColor(T("Hover"));
    propBtn2D->properties.push_back(propBtnColHover);
    // FONDO con textura (9 pedazos, como el slice9): opcional
    propBtnTex = new PropButton(T("Texture"));
    propBtnTex->withLabel = true;
    propBtnTex->action = ActionBtnTex;
    propBtnTex->button->dropdown = true;
    propBtn2D->properties.push_back(propBtnTex);
    propBtnTexBX = new PropFloat(T("Border X"), "px");
    propBtnTexBX->SetRange(1.0f, 512.0f); propBtnTexBX->integer = true;
    propBtn2D->properties.push_back(propBtnTexBX);
    propBtnTexBY = new PropFloat(T("Border Y"), "px");
    propBtnTexBY->SetRange(1.0f, 512.0f); propBtnTexBY->integer = true;
    propBtn2D->properties.push_back(propBtnTexBY);
    propBtnTexEsc = new PropFloat(T("Border Scale"));
    propBtnTexEsc->SetRange(0.05f, 16.0f);
    propBtnTexEsc->fineStep = 0.05f; propBtnTexEsc->thickStep = 0.5f; propBtnTexEsc->dragStep = 0.01f;
    propBtn2D->properties.push_back(propBtnTexEsc);
    GroupProperties.push_back(propBtn2D);

    // ===== Tarjeta "Video" (fondos animados y festejos; sin sonido) =====
    propVid2D = new GroupPropertie(T("Video"));
    propVid2D->icon = (int)IconType::camera;
    AddHead2D(propVid2D, rowsVid, true);
    propVidFile = new PropButton(T("Video"));
    propVidFile->withLabel = true;
    propVidFile->button->dropdown = true;
    propVidFile->action = ActionVidFile;
    propVid2D->properties.push_back(propVidFile);
    AddSize2D(propVid2D, rowsVid);
    propVidMode = new PropButton(T("Mode"));
    propVidMode->withLabel = true;
    propVidMode->button->dropdown = true;
    propVidMode->action = ActionMenuVidMode;
    propVid2D->properties.push_back(propVidMode);
    propVidLoop = new PropBool(T("Loop"));
    propVid2D->properties.push_back(propVidLoop);
    propVidAlpha = new PropBool(T("Alpha"));        // usar la transparencia del video
    propVid2D->properties.push_back(propVidAlpha);
    propVidPlay = new PropBool(T("Preview animation")); // reproducir la preview en el editor
    propVid2D->properties.push_back(propVidPlay);
    propVidFilter = new PropBool(T("Filtering"));
    propVid2D->properties.push_back(propVidFilter);
    AddAnchor2D(propVid2D, rowsVid);
    GroupProperties.push_back(propVid2D);

    // ===== Tarjeta "Expandir" (resorte de layout: absorbe el espacio libre) =====
    propExp2D = new GroupPropertie(T("Expand"));
    propExp2D->icon = (int)IconType::arrowRight;
    propExpName = new PropText(T("Name"), "");
    propExp2D->properties.push_back(propExpName);
    propExpWeight = new PropFloat(T("Weight"));   // reparte el espacio libre entre expandirs
    propExpWeight->SetRange(0.01f, 100.0f);
    propExp2D->properties.push_back(propExpWeight);
    GroupProperties.push_back(propExp2D);

    // ===== Tarjeta "UI" (la raiz de la interfaz) =====
    propUIcard = new GroupPropertie(T("UI"));
    propUIcard->icon = (int)IconType::texture;
    propUIName = new PropText(T("Name"), "");
    propUIcard->properties.push_back(propUIName);
    propUIShow3D = new PropBool(T("View in 3D"));
    propUIcard->properties.push_back(propUIShow3D);
    // la ESCALA GLOBAL del contenido: x1 = N95, x2/x3/x4 = pantallas mas grandes. El checkbox "igual que el editor"
    // la ata al GlobalScale por plataforma (y oculta el valor manual); destildado = manual, como antes.
    propUIScaleEqual = new PropBool(T("Same scale as the editor"));
    propUIScaleEqual->onChange = ActionUIEqualScale;
    propUIcard->properties.push_back(propUIScaleEqual);
    propUIScale = new PropFloat(T("Scale"), "x");
    propUIScale->SetRange(1.0f, 8.0f); propUIScale->integer = true;
    propUIcard->properties.push_back(propUIScale);
    // el lienzo: "como el render" (default, en vivo) o RESPONSIVE con tamano propio
    // el ORDEN: en su lugar del outliner (lo que este despues se dibuja encima) o al final, encima de todo
    propUIInTree = new PropBool(T("Draw in outliner order")); propUIInTree->onChange = ActionUIenTree;
    propUIcard->properties.push_back(propUIInTree);
    propUIEqualRender = new PropBool(T("Match render"));
    propUIEqualRender->onChange = ActionUIEqualRender;
    propUIcard->properties.push_back(propUIEqualRender);
    propUIWidth = new PropFloat(T("Width"), "px");    // solo en responsive (value NULL los oculta)
    propUIWidth->SetRange(16.0f, 8192.0f); propUIWidth->integer = true;
    propUIcard->properties.push_back(propUIWidth);
    propUIHeight = new PropFloat(T("Height"), "px");
    propUIHeight->SetRange(16.0f, 8192.0f); propUIHeight->integer = true;
    propUIcard->properties.push_back(propUIHeight);
    propUIres = new PropButton(T("Resolution"));      // presets 4k .. 240p (el Nokia)
    propUIres->withLabel = true;
    propUIres->button->dropdown = true;
    propUIres->action = ActionMenuUIres;
    propUIcard->properties.push_back(propUIres);
    propUIAspect = new PropButton(T("Aspect"));      // 16:9 / 4:3 / 1:1
    propUIAspect->withLabel = true;
    propUIAspect->button->dropdown = true;
    propUIAspect->action = ActionMenuUIAspect;
    propUIcard->properties.push_back(propUIAspect);
    propUIRotate = new PropButton(T("Rotate"));        // horizontal <-> vertical
    propUIRotate->action = ActionUIRotate;
    propUIcard->properties.push_back(propUIRotate);
    // (tamano fijo) en el juego compilado el lienzo crece hasta llenar la pantalla en vez de ir con bandas
    propUIFill = new PropBool(T("Fill the screen in the game")); propUIFill->onChange = ActionUIenTree;
    propUIcard->properties.push_back(propUIFill);
    propUIopac = new PropFloat(T("Opacity"));         // atenua la interfaz entera
    propUIopac->SetRange(0.0f, 1.0f);
    propUIopac->fineStep = 0.01f; propUIopac->thickStep = 0.1f; propUIopac->dragStep = 0.005f;
    propUIcard->properties.push_back(propUIopac);
    propUIcolor = new PropColor(T("Color"));          // fondo (transparente por defecto)
    propUIcard->properties.push_back(propUIcolor);
    // GUARDAR la interfaz: un .w3dui (JSON) que despues carga el editor o compila el juego
    propUIexport = new PropButton(T("Export UI"), IconType::archive);
    propUIexport->action = ActionUIExport;
    propUIcard->properties.push_back(propUIexport);
    GroupProperties.push_back(propUIcard);

    // ===== La tarjeta "Control": la LISTA DE SCRIPTS del objeto, con el MISMO patron
    // que el stack de modificadores (lista + Add/Remove + Move Up/Move Down) y, abajo,
    // la tarjeta del script SELECCIONADO. El orden de la lista ES el de ejecucion.
    // Antes esta tarjeta era "nombre + visible + agregar" y mostraba las 8 tarjetas de
    // script a la vez: el nombre ya lo edita el outliner (y la pestania Objeto) y el
    // checkbox Visible era el del objeto -- los dos quedaron viejos y confundian.
    propControl = new GroupPropertie(T("Control"));
    propControl->valueWidth = 0.30f;                        // igual que la tarjeta Modifiers
    propListScripts = new PropListMeshParts(T("Scripts"));
    propListScripts->mode = 12;                               // 12 = scripts lua del objeto
    propControl->properties.push_back(propListScripts);       // [0] la lista (mismo componente)
    // fila: Add (abre el file browser) | Remove (oculta si no hay scripts)
    propRowScript = new PropButtonRow();
    { Button* ba = propRowScript->Add(T("Add"), ActionScriptAdd, (int)IconType::archive);
      if (ba) ba->dropdown = true; }   // (abre un menu: los scripts del proyecto y "Cargar .lua...")
    propRowScript->Add(T("Remove"), ActionScriptRemove);
    propControl->properties.push_back(propRowScript);
    // fila: Move Up | Move Down (oculta entera con < 2 scripts: el orden solo importa con 2+)
    propRowScriptMove = new PropButtonRow();
    propRowScriptMove->Add(T("Move Up"),   ActionScriptUp);
    propRowScriptMove->Add(T("Move Down"), ActionScriptDown);
    propControl->properties.push_back(propRowScriptMove);
    for (int i = 0; i < kMaxScriptCards; i++) {
        propScriptCards[i] = new GroupPropertie(T("Script"));
        propScriptCards[i]->reserveKeyBtn = true;
    }

    // ===== Tarjeta "Paletas" (del PROYECTO, pestania 0): la gestion completa
    // de las paletas (elegir cual editar / crear / borrar / renombrar) y sus
    // colores con NOMBRE (los elementos los referencian por indice contra su
    // paleta efectiva). Las filas se reconstruyen en el rebind al cambiar la
    // cantidad o la paleta en edicion (firma).
    propPalette = new GroupPropertie(T("Palette"));

    // ===== Tarjeta "Paleta" del OBJETO (cualquier objeto, 3D o 2D): la
    // seleccion HEREDABLE. "Igual que el padre" (default) o una paleta del
    // proyecto; cambiarla re-pinta al objeto y a todos sus herederos.
    propPaletteObj = new GroupPropertie(T("Palette"));
    propPaletteObjSel = new PropButton(T("Palette"));
    propPaletteObjSel->withLabel = true;
    propPaletteObjSel->button->dropdown = true;
    propPaletteObjSel->action = ActionMenuPaletteObj;
    propPaletteObj->properties.push_back(propPaletteObjSel);

    // ===== Tarjeta "Children": afecta a los HIJOS del seleccionado. El padding encoge el
    // area donde se enganchan las anclas de bordes/esquinas (la linea transparente se ve en
    // el Editor 2D cuando el UI esta seleccionado). =====
    propChildren = new GroupPropertie(T("Children"));
    // el padding se maneja con UN valor (uniforme, default) o POR LADO (checkbox)
    propChildrenPadUni = new PropBool(T("Uniform"));
    propChildrenPadUni->onChange = ActionChildrenRefresh;
    propChildren->properties.push_back(propChildrenPadUni);
    propChildrenPadAll = new PropFloat(T("Padding"), "px");
    propChildrenPadAll->SetRange(0.0f, 2048.0f);
    propChildren->properties.push_back(propChildrenPadAll);
    propChildrenPadLeft = new PropFloat(T("Pad left"), "px");
    propChildrenPadLeft->SetRange(0.0f, 2048.0f);
    propChildren->properties.push_back(propChildrenPadLeft);
    propChildrenPadRight = new PropFloat(T("Pad right"), "px");
    propChildrenPadRight->SetRange(0.0f, 2048.0f);
    propChildren->properties.push_back(propChildrenPadRight);
    propChildrenPadTop = new PropFloat(T("Pad top"), "px");
    propChildrenPadTop->SetRange(0.0f, 2048.0f);
    propChildren->properties.push_back(propChildrenPadTop);
    propChildrenPadBottom = new PropFloat(T("Pad bottom"), "px");
    propChildrenPadBottom->SetRange(0.0f, 2048.0f);
    propChildren->properties.push_back(propChildrenPadBottom);
    // como se ACOMODAN los hijos: libremente (default) o en filas/columnas (se reparten
    // el 100% del area interior y su posicion deja de editarse)
    propChildrenLayout = new PropButton(T("Layout"));
    propChildrenLayout->withLabel = true;
    propChildrenLayout->button->dropdown = true;
    propChildrenLayout->action = ActionMenuChildrenLayout;
    propChildren->properties.push_back(propChildrenLayout);
    // como se REPARTEN: estirar (100% por peso) o minimo (tamano natural + Expandir)
    propChildrenFit = new PropButton(T("Fit"));
    propChildrenFit->withLabel = true;
    propChildrenFit->button->dropdown = true;
    propChildrenFit->action = ActionMenuChildrenFit;
    propChildren->properties.push_back(propChildrenFit);
    propChildrenAlign = new PropButton(T("Align"));
    propChildrenAlign->withLabel = true;
    propChildrenAlign->button->dropdown = true;
    propChildrenAlign->action = ActionMenuChildrenAlign;
    propChildren->properties.push_back(propChildrenAlign);
    propChildrenDistrib = new PropButton(T("Distribution"));
    propChildrenDistrib->withLabel = true;
    propChildrenDistrib->button->dropdown = true;
    propChildrenDistrib->action = ActionMenuChildrenDistrib;
    propChildren->properties.push_back(propChildrenDistrib);
    propChildrenGap = new PropFloat(T("Gap"), "px");
    propChildrenGap->SetRange(0.0f, 1024.0f);
    propChildren->properties.push_back(propChildrenGap);
    // unidad del padding y el gap: pixeles (default) o proporcional al lado menor
    propChildrenPx = new PropBool(T("Pixels"));
    propChildrenPx->onChange = ActionChildrenPxToggle;
    propChildren->properties.push_back(propChildrenPx);
    // OVERFLOW (como css): recortar lo que se sale del area, por eje; y scroll opcional
    propChildrenClipX = new PropBool(T("Overflow X"));
    propChildrenClipX->onChange = ActionChildrenRefresh;
    propChildren->properties.push_back(propChildrenClipX);
    propChildrenClipY = new PropBool(T("Overflow Y"));
    propChildrenClipY->onChange = ActionChildrenRefresh;
    propChildren->properties.push_back(propChildrenClipY);
    propChildrenScroll = new PropBool(T("Scroll"));
    propChildrenScroll->onChange = ActionChildrenRefresh;
    propChildren->properties.push_back(propChildrenScroll);
    propChildrenScrollX = new PropFloat(T("Scroll X"), "px");
    propChildren->properties.push_back(propChildrenScrollX);
    propChildrenScrollY = new PropFloat(T("Scroll Y"), "px");
    propChildren->properties.push_back(propChildrenScrollY);
    // ===== Tarjeta "Margen" (del elemento 2D): su aire ALREDEDOR cuando esta en una
    // fila/columna del padre, y el checkbox "Expandir" (absorbe el espacio sobrante,
    // como el elemento Expandir: aprovecha el hueco muerto). Uniforme = un solo valor.
    propMargin = new GroupPropertie(T("Margin"));
    propMarginExp = new PropBool(T("Expand"));
    propMargin->properties.push_back(propMarginExp);
    propMarginUni = new PropBool(T("Uniform"));
    propMarginUni->onChange = ActionChildrenRefresh;
    propMargin->properties.push_back(propMarginUni);
    propMarginAll = new PropFloat(T("Margin"), "px");
    propMarginAll->SetRange(0.0f, 2048.0f);
    propMargin->properties.push_back(propMarginAll);
    propMarginLeft = new PropFloat(T("Margin left"), "px");
    propMarginLeft->SetRange(0.0f, 2048.0f);
    propMargin->properties.push_back(propMarginLeft);
    propMarginRight = new PropFloat(T("Margin right"), "px");
    propMarginRight->SetRange(0.0f, 2048.0f);
    propMargin->properties.push_back(propMarginRight);
    propMarginTop = new PropFloat(T("Margin top"), "px");
    propMarginTop->SetRange(0.0f, 2048.0f);
    propMargin->properties.push_back(propMarginTop);
    propMarginBottom = new PropFloat(T("Margin bottom"), "px");
    propMarginBottom->SetRange(0.0f, 2048.0f);
    propMargin->properties.push_back(propMarginBottom);

    GroupProperties.push_back(propMargin);   // Margen arriba de Hijos (es del elemento)
    GroupProperties.push_back(propChildren);
    GroupProperties.push_back(propPaletteObj); // la seleccion de paleta del objeto
    GroupProperties.push_back(propPalette);  // la gestion de paletas del proyecto (pestania 0)
    GroupProperties.push_back(propControl);  // el Control y sus scripts, al final
    for (int i = 0; i < kMaxScriptCards; i++)
        GroupProperties.push_back(propScriptCards[i]);

    // ===== card "Edicion" (ARRIBA de Mesh Parts): el interruptor de
    // EDICION de la malla. Una malla "no editable" (escenario) no tiene posRep/edges/
    // bordersBuf ni entra a Edit Mode -> ahorra memoria y carga. El boton alterna:
    // borra los datos de edicion o los recalcula (ComputeBorders).
    // ===== Tarjeta "3D Mesh" (la PRIMERA de la pestania "Malla 3D"): que malla 3D -un RECURSO de la
    // biblioteca- usa el objeto. SOLO se elige (selector + usuarios + Make Single User): el nombre y la
    // carpeta del recurso se editan en la biblioteca del outliner =====
    propMesh3D = new GroupPropertie(T("3D Mesh"));
    propMesh3D->valueWidth = 0.30f;
    propMesh3D->icon = (int)IconType::mesh;
    propBtnMeshSel = new PropButton("", IconType::mesh);
    propBtnMeshSel->button->dropdown = true;
    propBtnMeshSel->action = ActionMenuMeshes3D;
    propMesh3D->properties.push_back(propBtnMeshSel);
    propLblMeshUses = new PropLabel(std::string(T("Users")) + ": 1");
    propMesh3D->properties.push_back(propLblMeshUses);
    propBtnMeshUnique = new PropButton(T("Make Single User"), IconType::mesh);
    propBtnMeshUnique->action = ActionMeshMakeUnique;
    propMesh3D->properties.push_back(propBtnMeshUnique);
    // (una malla de una LIBRERIA externa, o lo que genera un proxy: de solo lectura; se ve solo entonces)
    propLblMeshLib = new PropLabel(T("It belongs to a library (read-only): open the library to edit it"), true /*wrap*/);
    propLblMeshLib->hidden = true;
    propMesh3D->properties.push_back(propLblMeshLib);
    GroupProperties.push_back(propMesh3D);

    propMeshEdit = new GroupPropertie(T("Editing"));
    propBtnMeshEditable = new PropButton(T("Delete editing data"), IconType::trash);
    propBtnMeshEditable->action = ActionMeshEditableToggle;
    propMeshEdit->properties.push_back(propBtnMeshEditable);
    GroupProperties.push_back(propMeshEdit);

    // ===== Tarjeta "Mesh Parts": selector (lista) + gestion de la PARTE (sin material) =====
    propMeshParts = new GroupPropertie(T("Mesh Parts"));
    propMeshParts->valueWidth = 0.30f;
    { PropListMeshParts* lp = new PropListMeshParts(T("Mesh Parts"));
      // (la fila: el tacho -con mas de una parte-, doble click = renombrar, arrastrar = reordenar, click derecho = menu;
      //  asignar / seleccionar / deseleccionar, solo en Edicion)
      lp->opDelete = ActionDeleteMeshPart; lp->opRename = ActionRenameMeshPart;
      lp->SetCollectionActions(ActionMeshPartUp, ActionMeshPartDown, ActionDeleteMeshPart, ActionNewMeshPart);
      lp->sideBtn[3]->help = "New Mesh Part";
      lp->minItems = 1; lp->opReadOnly = MeshCollectionReadOnly;
      lp->AddExtra("Assign", ActionAssignMeshPart, (int)IconType::mesh, true);
      lp->AddExtra("Select", ActionSelectMeshPart, (int)IconType::selection, true);
      lp->AddExtra("Deselect", ActionDeselectMeshPart, (int)IconType::selection, true);
      lp->AddExtra("Purge Empty Mesh Parts", ActionPurgeMeshParts, (int)IconType::trash, false);
      lp->AddExtra("Merge Mesh Parts", ActionMergeMeshParts, (int)IconType::mesh, false);
      propMeshParts->properties.push_back(lp); } // [0] selector (lo lee Rebind)
    propMeshParts->icon = (int)IconType::mesh;
    PropButton* pbNewPart = new PropButton(T("New Mesh Part"), IconType::plus);
    pbNewPart->action = ActionNewMeshPart; pbNewPart->hidden = !kCollectionButtonRows;      propMeshParts->properties.push_back(pbNewPart);
    propBtnNewPart = pbNewPart;   // (se oculta con una malla de una libreria)
    // fila: Assign | Select | Deselect (sin icono, 33% c/u, auto-ancho con gap)
    propRowPartOps = new PropButtonRow();
    propRowPartOps->Add(T("Assign"),   ActionAssignMeshPart);
    propRowPartOps->Add(T("Select"),   ActionSelectMeshPart);
    propRowPartOps->Add(T("Deselect"), ActionDeselectMeshPart);
    propMeshParts->properties.push_back(propRowPartOps);
    // fila: Delete | Rename (sin icono, 50% c/u). Delete se oculta si hay 1 sola parte (no borrable).
    propRowDelRow = new PropButtonRow();
    propRowDelRow->Add(T("Delete"), ActionDeleteMeshPart);
    propRowDelRow->Add(T("Rename"), ActionRenameMeshPart); // el boton Rename se vuelve input al apretarlo
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propMeshParts->properties.push_back(propRowDelRow);
#endif

    // fila: Move Up | Move Down (oculta si hay 1 sola parte). El ORDEN del mesh part = ORDEN DE DIBUJADO
    // (dibujar los solidos primero y los transparentes al final).
    propRowPartMove = new PropButtonRow();
    propRowPartMove->Add(T("Move Up"),   ActionMeshPartUp);
    propRowPartMove->Add(T("Move Down"), ActionMeshPartDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propMeshParts->properties.push_back(propRowPartMove);
#endif

    GroupProperties.push_back(propMeshParts);

    { g_propShapes = new GroupPropertie(T("Shape Keys"));
      g_propShapes->icon = (int)IconType::mesh;
      g_propShapes->visible = false;
      for (int k = 0; k < SHAPE_ROWS; k++) {
          PropFloat* f = new PropFloat("Shape"); f->value = NULL; f->onChange = ActionShapeWeights;
          f->hasRange = true; f->minVal = 0.0f; f->maxVal = 1.0f; f->dragStep = 0.01f;
          f->slider = true; f->fineStep = 0.02f; f->thickStep = 0.1f; f->defaultValue = 0.0f;   // deslizador: rueda / flecha mantenida / Backspace = 0
          g_propShapes->properties.push_back(f); g_pShape[k] = f;
      }
      g_pShapeReset = new PropButton(T("Reset Shape Keys"), -1); g_pShapeReset->action = ActionShapeReset;
      g_propShapes->properties.push_back(g_pShapeReset);
      GroupProperties.push_back(g_propShapes);
    }

    // ===== Tarjeta APARTE "Material". Orden: New Material + Rename Material (las opciones
    // del material), LINEA separadora, y abajo la textura + sus opciones. Los props se guardan en arrays
    // (propMatChk) -> Rebind los setea por nombre, NO por indice (reordenar = libre).
    // ===== Tarjeta "Resource" (pestania "Malla 3D", la 3): el recurso elegido en la BIBLIOTECA del outliner.
    // Va ANTES de la tarjeta Material: con un material elegido, la de abajo es su tarjeta Material.
    propResource = new GroupPropertie(T("Resource"));
    propResource->valueWidth = 0.56f;   // (los datos van en cajas: la columna del valor ancha; las etiquetas -Triangulos- enteras)
    propResource->icon = (int)IconType::folder;
    // LA VISTA PREVIA arriba de todo (una textura), debajo del titulo
    propRecPreview = new PropImage(T("Preview"));
    propResource->properties.push_back(propRecPreview);
    propRecName = new PropText(T("Name"));
    propResource->properties.push_back(propRecName);
    propRecFolder = new PropText(T("Folder"));
    propResource->properties.push_back(propRecFolder);
    // USUARIOS (0 en rojo: nadie lo usa), TIPO y GUARDADO: cajas de solo lectura como las de un valor
    propRecUsers = new PropText(T("Users"));
    propRecUsers->field.readOnly = true;
    propResource->properties.push_back(propRecUsers);
    propRecBoxType = new PropText(T("Type"));
    propRecBoxType->field.readOnly = true;
    propResource->properties.push_back(propRecBoxType);
    propRecSaved = new PropText(T("Saved"));
    propRecSaved->field.readOnly = true;
    propResource->properties.push_back(propRecSaved);
    // (con cambios sin guardar: en el lugar de la caja, el boton Guardar)
    propRecSave = new PropButton(T("Saved"), IconType::save);
    propRecSave->withLabel = true;
    propRecSave->inColumn = true;
    propRecSave->button->text = T("Save");
    propRecSave->action = ActionRecSave;
    propRecSave->hidden = true;
    propResource->properties.push_back(propRecSave);
    // DONDE VIVE (solo los que tienen archivo propio: texturas, sonidos, scripts...): un desplegable con donde esta y lo
    // que se puede hacer: "Extraer..." (de adentro del .w3d a un archivo de afuera) o "Importar..." (al reves)
    propRecLocation = new PropButton(T("Storage"), IconType::archive);
    propRecLocation->withLabel = true;
    propRecLocation->inColumn = true;
    propRecLocation->button->text = T("Inside the .w3d");
    propRecLocation->button->dropdown = true;
    propRecLocation->action = ActionMenuRecLocation;
    propRecLocation->hidden = true;
    propResource->properties.push_back(propRecLocation);
    // LA ENTRADA y LOS DATOS POR TIPO: cada uno una caja como las de un valor (de solo lectura: se puede seleccionar y
    // copiar). Una fila cada uno; las que sobran se ocultan
    propRecEntry = new PropText(T("Entry"));
    propRecEntry->field.readOnly = true;
    propRecEntry->hidden = true;
    propResource->properties.push_back(propRecEntry);
    for (int k = 0; k < 14; k++) {
        PropText* l = new PropText("");
        l->field.readOnly = true;
        l->hidden = true;
        propRecData.push_back(l);
        propResource->properties.push_back(l);
    }
    // (MALLA 3D) en que formato se guarda: tildado = texto (.w3dm, legible: diffs), destildado = binario (.w3db, el
    // default: abrir es leer y copiar). Antes era una opcion de todo el proyecto en la tarjeta Archivo
    propRecMeshText = new PropBool(T("Mesh as text"));
    propRecMeshText->value = NULL;   // (un PropBool sin valor no ocupa fila: se le da al elegir una malla)
    propRecMeshText->onChange = ActionRecMeshText;
    propResource->properties.push_back(propRecMeshText);
    // GUARDAR COMO: una COPIA de su archivo afuera, eligiendo carpeta y nombre. El recurso sigue donde estaba
    propRecSaveAs = new PropButton(T("Save As..."), IconType::save);
    propRecSaveAs->action = ActionRecSaveAs;
    propRecSaveAs->hidden = true;
    propResource->properties.push_back(propRecSaveAs);
    // lo del tipo: escuchar/parar un sonido, abrir una escena/prefab, abrir un script en el IDE
    propRecActions2 = new PropButtonRow();
    propRecActions2->Add(T("Play"), ActionRecActionType);
    propRecActions2->Add(T("Stop"), ActionRecStop);
    propResource->properties.push_back(propRecActions2);
    // abajo de todo: SELECCIONAR USUARIOS (el icono de los usuarios) y BORRAR (el tacho), una fila cada uno
    propRecSelUsers = new PropButton(T("Select Users"), IconType::users);
    propRecSelUsers->action = ActionRecSelectUsers;
    propResource->properties.push_back(propRecSelUsers);
    propRecDelete = new PropButton(T("Delete"), IconType::trash);
    propRecDelete->action = ActionRecDelete;
    propResource->properties.push_back(propRecDelete);
    propResource->visible = false;
    GroupProperties.push_back(propResource);

    propBakedCard = new GroupPropertie(T("Baked material"));
    propBakedCard->visible=false;
    propBakedCard->labelsLeft=true;
    propBakedCard->icon=(int)IconType::material;
    propBakedMaterial=new PropBool(T("Use baked material"));
    propBakedMaterial->onChange=ToggleBakedMaterial;
    propBakedCard->properties.push_back(propBakedMaterial);
    propBakedShader=new PropButton(T("Shader"),IconType::material);
    propBakedShader->withLabel=true; propBakedShader->button->dropdown=true;
    propBakedShader->hidden=true; propBakedShader->action=MenuBakedModel;
    propBakedCard->properties.push_back(propBakedShader);
    struct BakedRow { int map; const char* label; void (*pick)(); void (*uv)(); };
#define BAKED_ROW(map, label) { map, label, MenuBakedMap<map>, MenuBakedUV<map> }
    const BakedRow bakedRows[] = {
        BAKED_ROW(W3D_MAP_BASE,"Color"), BAKED_ROW(kShadowMap,"Shadows"), BAKED_ROW(W3D_MAP_NORMAL,"Normal"),
        BAKED_ROW(W3D_MAP_ROUGHNESS,"Roughness Map"), BAKED_ROW(W3D_MAP_METALLIC,"Metallic Map"),
        BAKED_ROW(W3D_MAP_EMISSION,"Emission"), BAKED_ROW(W3D_MAP_ALPHA,"Alpha"),
        BAKED_ROW(W3D_MAP_TRANSMISSION,"Transmission Map"), BAKED_ROW(W3D_MAP_IOR,"IOR Map")
    };
#undef BAKED_ROW
    propBakedMaps.resize(W3D_MAPS+1);
    for (const BakedRow& spec : bakedRows) {
        const int i=spec.map;
        PropButton* row=propBakedMaps[i]=new PropButton(T(spec.label));
        row->withLabel=true; row->button->dropdown=true; row->action=spec.pick;
        if (!i) {
            row->AddExtra(-1,PickBakedColor,"Base Color");
            row->AddExtra(IconType::selVertex,ToggleBakedColorSource,"Vertex Color");
        }
        row->AddExtra(IconType::mesh,spec.uv,"UV Map");
        propBakedCard->properties.push_back(row);
    }
    propBakedRoughness=new PropFloat(T("Roughness")); propBakedRoughness->SetRange(0,1);
    propBakedMetallic=new PropFloat(T("Metallic")); propBakedMetallic->SetRange(0,1);
    propBakedFilter=new PropBool(T("Filtering")); propBakedLight=new PropBool(T("Lighting"));
    propBakedCard->properties.push_back(propBakedRoughness);
    propBakedCard->properties.push_back(propBakedMetallic);
    propBakedCard->properties.push_back(propBakedFilter);
    propBakedCard->properties.push_back(propBakedLight);
    GroupProperties.push_back(propBakedCard);
    propMaterial = new GroupPropertie(T("Material"));
    propMaterial->icon = (int)IconType::material;   // (el icono a la izquierda del titulo)
    propMaterial->reserveKeyBtn = true;   // columna del rombo: los canales animables del material (formato/material-animado.md)
    // los NOMBRES A LA IZQUIERDA, como los de las filas de los mapas: los numeros (fuerza de emision, recorte alfa, sesgo...)
    // se estiran hasta el borde y los tildes llevan la casilla a la derecha; sin rombo, sin el hueco de su columna
    propMaterial->labelsLeft = true;
    propMaterial->valueWidth = 0.30f;
    // Capas del mesh part: la de arriba se dibuja sobre las de abajo. El control principal cambia el material.
    propListLayersMat = new PropListMeshParts(T("Material")); propListLayersMat->mode = 18;
    propListLayersMat->SetCollectionActions(ActionLayerMatUpload, ActionLayerMatLower, ActionLayerMatDelete, ActionLayerNewMat, ActionLayerMatDuplicate);
    propListLayersMat->sideBtn[3]->icon = IconType::swap;
    propListLayersMat->sideBtn[3]->help = "Change Material";
    propListLayersMat->opReadOnly = MeshCollectionReadOnly;
    propListLayersMat->minItems = 1;
    propListLayersMat->opRename = ActionRenameMaterial;
    propListLayersMat->opChange = ActionChangeMaterialLayer;
    propMaterial->properties.push_back(propListLayersMat);
    propLayerMatAdd = new PropButton(T("Add Layer"), IconType::plus);
    propLayerMatAdd->action = ActionLayerNewMat; propLayerMatAdd->hidden = !kCollectionButtonRows;
    propMaterial->properties.push_back(propLayerMatAdd);
    propLayerMatChange = new PropButton(T("Change Material"), IconType::swap);   // (el de la capa elegida)
    propLayerMatChange->button->dropdown = true;
    propLayerMatChange->hidden = !kCollectionButtonRows;
    propLayerMatChange->action = ActionButtonChangeMaterial;
    propMaterial->properties.push_back(propLayerMatChange);
    propBtnShaderModel=new PropButton(T("Shader"),IconType::material);
    propBtnShaderModel->withLabel=true; propBtnShaderModel->button->dropdown=true;
    propBtnShaderModel->action=ActionMenuShaderModel;
    propMaterial->properties.push_back(propBtnShaderModel);
    propPSXSpecular = new PropColor(T("Specular"));
    propMaterial->properties.push_back(propPSXSpecular);
    propBtnShader=new PropButton(T("Shader file"),IconType::script);
    propBtnShader->withLabel=true; propBtnShader->button->dropdown=true;
    propBtnShader->action=ActionMenuShader;
    propBtnShader->AddExtra(IconType::script,ActionShaderEdit,"Edit in the IDE");
    propMaterial->properties.push_back(propBtnShader);
    propBtnShaderComp=new PropButton(T("Compile"),IconType::notifOk);
    propBtnShaderComp->action=ActionShaderCompile;
    propMaterial->properties.push_back(propBtnShaderComp);
    propMatShaderMsg=new PropLabel("",true);
    propMaterial->properties.push_back(propMatShaderMsg);
    void (*numberChanged[w3dEngine::ShaderNumberInputs])()={
        ShaderNumberChanged<0>,ShaderNumberChanged<1>,ShaderNumberChanged<2>,ShaderNumberChanged<3>,
        ShaderNumberChanged<4>,ShaderNumberChanged<5>,ShaderNumberChanged<6>,ShaderNumberChanged<7>
    };
    for(int i=0;i<w3dEngine::ShaderNumberInputs;i++){
        propShaderNumber[i]=new PropFloat("");
        propShaderNumber[i]->onChange=numberChanged[i];
        propMaterial->properties.push_back(propShaderNumber[i]);
        propShaderColor[i]=new PropColor("");
        propMaterial->properties.push_back(propShaderColor[i]);
    }
    void (*textureMenu[w3dEngine::ShaderTextureInputs])()={
        OpenShaderTextureMenu<0>,OpenShaderTextureMenu<1>,OpenShaderTextureMenu<2>,OpenShaderTextureMenu<3>
    };
    for(int i=0;i<w3dEngine::ShaderTextureInputs;i++){
        propShaderTexture[i]=new PropButton("",IconType::texture);
        propShaderTexture[i]->withLabel=true; propShaderTexture[i]->button->dropdown=true;
        propShaderTexture[i]->action=textureMenu[i]; propShaderTexture[i]->hidden=true;
        propMaterial->properties.push_back(propShaderTexture[i]);
    }
    propBtnRenameMat = new PropButton(T("Rename Material"), -1); // ANTES de la textura, SIN icono
    propBtnRenameMat->action = ActionRenameMaterial; // se vuelve input al apretarlo; oculto si es el default
#ifdef W3D_SYMBIAN
    // (el selector viejo ya NO va: mostraba "Material por defecto" y hacia lo mismo que "Cambiar material", que con
    // el teclado tambien se abre con OK. Queda solo para refrescar su texto)
    propMaterial->properties.push_back(propBtnRenameMat);
#endif
    // aviso cuando el mesh part usa el material POR DEFECTO (oculto si tiene uno propio). 1 label WRAP: se
    // adapta al ancho (salto de linea en los espacios) -> se lee entero aunque se achique el panel.
    propMsgDefault = new PropLabel(T("The default material can not be edited. Create a new material."), true /*wrap*/);
    propMaterial->properties.push_back(propMsgDefault);
    // LINEA: separa las opciones del material (arriba) de la textura + sus opciones (abajo). Se OCULTA con el
    // material por defecto (sino queda una linea huerfana molesta debajo del aviso).
    propSepMat = new PropSeparator();
    propMaterial->properties.push_back(propSepMat);
    // LOS MAPAS DEL MATERIAL, uno por fila: [nombre corto] [el valor: la textura, el color o el numero] [numero /
    // textura] [la capa UV]. Los botones chicos van a la DERECHA y la UV en el mismo lugar en todas (alineadas). Orden:
    // Color, Metalico, Rugosidad, Emision, Normal, Alfa (+ su recorte) e IOR. De estos valores el motor arma lo que
    // cada backend puede dibujar (el brillo de GL sale de la rugosidad y el metalico; ver Mesh::ApplyMaterial)
    propBtnTexture = new PropButton(T("Color"));
    propBtnTexture->withLabel = true;
    propBtnTexture->button->dropdown = true;
    // el COLOR base va en el lugar de la derecha que en las otras filas es el de numero / textura (la textura usa todo
    // el ancho que queda)
    propBtnTexture->AddExtra(-1, ActionColorBase, "Base Color");
    propBtnTexture->AddExtra(IconType::mesh, ActionMapUV0, "UV Map");
    propBtnTexture->action = ActionMenuTextures;
    propBtnNormalTex = new PropButton(T("Normal"));
    propBtnNormalTex->withLabel = true;
    propBtnNormalTex->button->dropdown = true;
    propBtnNormalTex->AddExtra(IconType::mesh, ActionMapUV1, "UV Map");
    propBtnNormalTex->action = ActionMenuTexturesNormal;
    {
        // (TRANSMISION: cuanto de la superficie es vidrio, la luz pasa doblada por el IOR; los dos tambien con una textura)
        static const char* const kName[W3D_MAPS] = { "", "", "Emission", "Roughness", "Metallic", "Alpha", "Transmission", "IOR" };
        void (*kPri[W3D_MAPS])() = { 0, 0, ActionMainMap2, ActionMainMap3, ActionMainMap4, ActionMainMap5, ActionMainMap6, ActionMainMap7 };
        void (*kMod[W3D_MAPS])() = { 0, 0, ActionMapMode2, ActionMapMode3, ActionMapMode4, ActionMapMode5, ActionMapMode6, ActionMapMode7 };
        void (*kUV[W3D_MAPS])() = { 0, 0, ActionMapUV2, ActionMapUV3, ActionMapUV4, ActionMapUV5, ActionMapUV6, ActionMapUV7 };
        propMap[0] = propMap[1] = NULL;
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) {
            PropButton* b = new PropButton(T(kName[k]));
            b->withLabel = true;
            b->button->dropdown = true;
            b->AddExtra(IconType::number, kMod[k], "Number / Texture");
            b->AddExtra(IconType::mesh, kUV[k], "UV Map");
            b->action = kPri[k];
            b->hidden = true;
            propMap[k] = b;
        }
        for (int k = W3D_MAPS; k < 8; k++) propMap[k] = NULL;
        // la columna del NOMBRE igual en todas (las filas quedan alineadas)
        PropButton* rows[8] = { propBtnTexture, propMap[W3D_MAP_METALLIC], propMap[W3D_MAP_ROUGHNESS],
                                propMap[W3D_MAP_EMISSION], propBtnNormalTex, propMap[W3D_MAP_ALPHA],
                                propMap[W3D_MAP_TRANSMISSION], propMap[W3D_MAP_IOR] };
        int length = 0;
        for (int f = 0; f < 8; f++) {
            int c = 0; const std::string& n = rows[f]->name;
            for (size_t q = 0; q < n.size(); q++) if (((unsigned char)n[q] & 0xC0) != 0x80) c++;
            if (c > length) length = c;
        }
        for (int f = 0; f < 8; f++) { rows[f]->labelChars = length; rows[f]->reserveKeyColumn = true; propMaterial->properties.push_back(rows[f]); }
        // REFLEJOS EN PANTALLA: lo dibujado se refleja (segun la rugosidad, el metalico y el angulo). Con shaders
        propMatSSR = new PropBool(T("Screen Space Reflections"));
        propMatSSR->onChange = ActionRTValues;
        propMaterial->properties.push_back(propMatSSR);
        // LA FUERZA DE LA EMISION (la emision es color x fuerza): debajo de la fila Emision.
        // Animable (una luz que parpadea: 0 <-> 1 en escalon)
        // (el nombre CORTO, "Fuerza",  debajo de Emission: "Fuerza de emision" ensanchaba la
        // columna de los nombres de toda la tarjeta)
        gPropMatEmitK = new PropFloat(T("Strength")); gPropMatEmitK->SetRange(0.0f, 10000.0f);
        gPropMatEmitK->fineStep = 0.1f; gPropMatEmitK->thickStep = 1.0f; gPropMatEmitK->dragStep = 0.01f;
        gPropMatEmitK->onChange = ActionRTValues;
        gPropMatEmitK->animProp = AnimMatEmitStrength; gPropMatEmitK->animComp = AnimX;
        { std::vector<PropertieBase*>& v = propMaterial->properties;
          for (size_t q = 0; q < v.size(); q++) if (v[q] == propMap[W3D_MAP_EMISSION]) { v.insert(v.begin() + (long)q + 1, gPropMatEmitK); break; } }
    }
    // Se CONSTRUYE todo primero (el bind es por member, no importa el orden de construccion); el PUSH define el
    // orden VISUAL, que se reorganizo: Lighting arriba de todo, Vertex Color sobre Base Color, y los
    // "pro" (Culling / Depth Test) abajo de todo.
    // [8]="Reflection"; [9] SIN uso (lo reemplaza el dropdown de modo -> oculto en Rebind); [10]="Normal Mapping".
    const char* namesChk[11] = { "Filtering","Transparent","Vertex Color","Lighting","Repeat","Culling","Depth Test","Smooth Shading","Reflection","(reflect mode)","Normal Mapping" };
    for (int i = 0; i < 11; i++) {
        propMatChk[i] = new PropBool(T(namesChk[i]));
        // onChange = re-Rebind: togglear CUALQUIER checkbox re-arma la tarjeta -> aparecen/desaparecen al instante los
        // que dependen de otro (Base Color si Vertex Color; Shininess/Emission/Specular si Lighting; etc).
        propMatChk[i]->onChange = RebindMaterialMeshPart;
    }
    propBtnShading = new PropButton(T("Lighting"));
    propBtnShading->withLabel = true;
    propBtnShading->button->dropdown = true;
    propBtnShading->action = ActionMenuShading;
    propBtnReflectMode = new PropButton(T("Matcap (hardware)"), IconType::material);
    propBtnReflectMode->button->dropdown = true;
    propBtnReflectMode->action = ActionMenuReflectMode;
    // --- calcomanias / mezcla / profundidad (ver el bloque de arriba) ---
    propBtnMix = new PropButton(T("Alpha (normal)"), IconType::material);
    propBtnMix->button->dropdown = true;
    propBtnMix->action = ActionMenuMix;
    propBtnDepth = new PropButton(T("Test"));   // [Test] [Test + escritura (opaco) / ... / Apagado]
    propBtnDepth->withLabel = true;
    propBtnDepth->button->dropdown = true;
    propBtnDepth->action = ActionMenuDepth;
    propMatBias = new PropFloat(T("Depth Bias"));
    propMatBias->SetRange(-64.0f, 64.0f);
    propMatBias->fineStep = 1.0f; propMatBias->thickStep = 4.0f; propMatBias->dragStep = 0.5f;
    propMatBias->onChange = OnMatBiasChange;
    // el sesgo de profundidad en METROS (pesa lo mismo cerca y lejos): + aleja la malla para el z-buffer, - la acerca
    propMatBiasM = new PropFloat(T("Depth Bias (m)"));
    propMatBiasM->SetRange(-2.0f, 2.0f);
    propMatBiasM->fineStep = 0.01f; propMatBiasM->thickStep = 0.05f; propMatBiasM->dragStep = 0.005f;
    propMatBiasM->onChange = OnMatBiasMChange;
    propMatOrder = new PropButton(T("Pass"));   // (desplegable: pase de opacos / calcomanias / transparentes)
    propMatOrder->withLabel = true;
    propMatOrder->button->dropdown = true;
    propMatOrder->action = ActionMenuPass;
    // --- LINEAS: aristas de la malla con este material + grosor en px ---
    propMatLines = new PropBool(T("Lines"));
    propMatLines->onChange = OnMatLinesChange;
    propMatThicknessLine = new PropFloat(T("Line Width"));
    propMatThicknessLine->SetRange(1.0f, 64.0f);
    propMatThicknessLine->fineStep = 1.0f; propMatThicknessLine->thickStep = 2.0f; propMatThicknessLine->dragStep = 0.5f;
    propMatThicknessLine->onChange = OnMatThicknessLineChange;
    // --- ALPHA TEST: recorte por alfa 0..1 (0 = apagado), ver OnMatAlphaChange ---
    propMatAlpha = new PropFloat(T("Alpha Test"));
    propMatAlpha->SetRange(0.0f, 1.0f);
    propMatAlpha->fineStep = 0.05f; propMatAlpha->thickStep = 0.1f; propMatAlpha->dragStep = 0.005f;
    propMatAlpha->onChange = OnMatAlphaChange;
    { std::vector<PropertieBase*>& v = propMaterial->properties;   // (debajo de la fila Alfa)
      for (size_t q = 0; q < v.size(); q++) if (v[q] == propMap[W3D_MAP_ALPHA]) { v.insert(v.begin() + (long)q + 1, propMatAlpha); break; } }
    // --- MEZCLA DE TEXTURAS (una pasada, multitextura): la textura B y cuanto de ella (0 = solo la base), ver
    //     Material::textureB / mixB. La fila del numero apunta DIRECTO al campo, como Alpha Test (mismo undo) ---
    propBtnTexB = new PropButton(T("No Texture B"), IconType::texture);
    propBtnTexB->button->dropdown = true;
    propBtnTexB->action = ActionMenuTexturesB;
    propMatMixB = new PropFloat(T("Texture mix"));
    propMatMixB->SetRange(0.0f, 1.0f);
    propMatMixB->fineStep = 0.05f; propMatMixB->thickStep = 0.1f; propMatMixB->dragStep = 0.005f;
    propMatMixB->onChange = OnMatAlphaChange;   // (redibujar: el valor ya esta en el material)
    // --- ORDEN VISUAL ---
    propMaterial->properties.push_back(propBtnShading);
    // LUZ INDIRECTA POR VERTICE (Material::lightIndirect): con una sonda de luz, en el pipeline fijo (el N95) la CPU calcula
    // la luz de cada vertice. Con la luz por pixel no hace falta (la sonda ya entra)
    propMatLightInd = new PropBool(T("Indirect light"));
    propMatLightInd->onChange = RebindMaterialMeshPart;
    propMaterial->properties.push_back(propMatLightInd);
    propMaterial->properties.push_back(propMatChk[2]);  // Vertex Color (sobre Base Color)
    propMaterial->properties.push_back(propMatChk[0]);  // Filtering
    propMaterial->properties.push_back(propMatChk[4]);  // Repeat
    // (el NORMAL MAP va debajo del color base: ver arriba)
    propMaterial->properties.push_back(propMatChk[8]);  // Reflection
    propMaterial->properties.push_back(propMatChk[9]);  // (oculto: reemplazado por el dropdown)
    propMaterial->properties.push_back(propBtnReflectMode);
    propMaterial->properties.push_back(propBtnMix);  // modo de mezcla (visible si Transparent ON)
    propMaterial->properties.push_back(propBtnTexB); // Texture B (mezcla de texturas en una pasada)
    propMaterial->properties.push_back(propMatMixB); // Texture mix (cuanto de B; visible con una textura B)
    // (LINEAS, CULLING y lo de la PROFUNDIDAD -test, los dos sesgos, el orden de pase- arriba de las capas de textura)
    propMaterial->properties.push_back(propMatLines);         // Lines (aristas por material)
    propMaterial->properties.push_back(propMatThicknessLine); // Line Width (visible con Lines ON)
    propMaterial->properties.push_back(propMatChk[5]);  // Culling
    propMaterial->properties.push_back(propBtnDepth); // Depth Test/Write (desplegable)
    propMaterial->properties.push_back(propMatBias);  // Depth Bias
    propMaterial->properties.push_back(propMatBiasM); // Depth Bias (m) (se armaba y se enlazaba, pero nunca entro a la tarjeta)
    // (el sesgo EN METROS ya no esta en la tarjeta: un solo sesgo, el del z-buffer. Un proyecto que lo traia lo sigue
    //  aplicando: Material::bias_meters se lee y se guarda igual)
    propMaterial->properties.push_back(propMatOrder);       // el pase (opacos / calcomanias / transparentes)
    // --- CAPAS DE TEXTURA: titulo + hasta 4 filas [textura | UV | mezcla | on] (ver el bloque de arriba) ---
    propLayersTitle = new PropLabel(T("Texture Layers"));
    propMaterial->properties.push_back(propLayersTitle);
    // La lista usa los mismos controles laterales que las otras colecciones.
    propListLayers = new PropListMeshParts(T("Texture Layers")); propListLayers->mode = 17;
    propListLayers->SetCollectionActions(ActionLayerUpload, ActionLayerLower, ActionLayerDelete, ActionLayerAdd);
    propListLayers->maxItems = kLayersUI;
    propListLayers->sideBtn[3]->help = "Add Layer";
    propMaterial->properties.push_back(propListLayers);
    for (int i = 0; i < kLayersUI; i++) {
        propLayerTex[i] = new PropButton(T("Texture"), IconType::texture);
        propLayerTex[i]->withLabel = true;
        propLayerTex[i]->button->dropdown = true;
        propLayerTex[i]->action = kActionLayerTex[i];
        propLayerUV[i] = new PropButton("UV 1", IconType::material);
        propLayerUV[i]->withLabel = true;
        propLayerUV[i]->button->dropdown = true;
        propLayerUV[i]->action = kActionLayerUV[i];
        propLayerMix[i] = new PropButton(T("Mix"), IconType::material);
        propLayerMix[i]->withLabel = true;
        propLayerMix[i]->button->dropdown = true;
        propLayerMix[i]->action = kActionLayerMz[i];
        propLayerForce[i] = new PropFloat(T("Factor"), "%");   // (el % de la capa: TexLayer::fuerza va de 0 a 1)
        propLayerForce[i]->SetRange(0.0f, 100.0f);
        propLayerForce[i]->integer = true;   // ("50%", no "50.0000%")
        propLayerForce[i]->fineStep = 1.0f; propLayerForce[i]->thickStep = 10.0f; propLayerForce[i]->dragStep = 0.5f;
        propLayerForce[i]->onChange = OnLayerForce;
        propLayerOn[i] = new PropBool(T("Layer On"));
        propLayerOn[i]->onChange = RebindMaterialMeshPart;
        propMaterial->properties.push_back(propLayerTex[i]);
        propMaterial->properties.push_back(propLayerUV[i]);
        propMaterial->properties.push_back(propLayerMix[i]);
        propMaterial->properties.push_back(propLayerForce[i]);
        propMaterial->properties.push_back(propLayerOn[i]);
    }
    // (Lineas, Culling, la profundidad, los sesgos y el orden de pase van arriba de las capas de textura: ver mas arriba)
    // el viejo checkbox "Depth Test" queda OCULTO: lo reemplaza el desplegable de arriba,
    // que ademas expone la escritura de z (la mitad que faltaba).
    propMaterial->properties.push_back(propMatChk[6]);
    GroupProperties.push_back(propMaterial);
    PropsBakeBuild(this);   // PRECALCULAR LA ILUMINACION, debajo de la tarjeta Material (PropsBake.cpp)

    // pestania de LUZ: TODAS las propiedades editables de la luz de OpenGL. Se ve solo si el
    // objeto activo es una luz. OpenGL = UN tipo de luz configurable: Direccional / Puntual / Spot (ver Light.h).
    propLight = new GroupPropertie(T("Light"));
    propLight->reserveKeyBtn = true;   // columna del rombo (el color diffuse es animable)
    // "Ignorar orden" (del arbol): prendido (default) la luz alumbra TODO; apagado solo lo que sigue en el arbol
    propLightIgnOrder = new PropBool(T("Ignore order"));
    propLight->properties.push_back(propLightIgnOrder);
    // EL TIPO: Punto (alumbra para todos lados), Sol (direccional: rayos paralelos) o Foco (un cono)
    propLightType = new PropButton(T("Type"));
    propLightType->withLabel = true;
    propLightType->button->dropdown = true;
    propLightType->action = ActionMenuLightType;
    // animable (escalon): el rombo guarda si es un Sol (direccional) o no
    propLightType->animProp = AnimLightMisc; propLightType->animComp = AnimY;
    propLight->properties.push_back(propLightType);
    propLightGL = new PropFloat(T("GL Light"));                    // numero de GL light (0..7), entero editable
    propLightGL->SetRange(0.0f, 7.0f); propLightGL->integer = true;
    propLightGL->fineStep = 1.0f; propLightGL->thickStep = 1.0f; propLightGL->dragStep = 1.0f;
    propLightGL->animProp = AnimLightMisc; propLightGL->animComp = AnimX;     // animable (escalon)
    propLight->properties.push_back(propLightGL);
    propLightDiffuse = new PropColor(T("Diffuse"));  propLight->properties.push_back(propLightDiffuse);
    // la INTENSIDAD (el color queda en 0..1; esto la hace mas fuerte). Animable
    propLightIntens = new PropFloat(T("Intensity")); propLightIntens->SetRange(0.0f, 1000.0f);
    propLightIntens->fineStep = 0.1f; propLightIntens->thickStep = 1.0f; propLightIntens->dragStep = 0.02f;
    propLightIntens->animProp = AnimLightIntens; propLightIntens->animComp = AnimX;
    propLight->properties.push_back(propLightIntens);
    propLightDiffuse->animProp = AnimColor; propLightDiffuse->animComp = AnimX; // rombo -> anima el color (RGB)
    propLightAmbient = new PropColor(T("Ambient"));  propLight->properties.push_back(propLightAmbient);
    propLightAmbient->animProp = AnimAmbient; propLightAmbient->animComp = AnimX;
    propLightSpecular = new PropColor(T("Specular")); propLight->properties.push_back(propLightSpecular);
    propLightSpecular->animProp = AnimSpecular; propLightSpecular->animComp = AnimX;
    // atenuacion 1/(C + L*d + Q*d^2) (afecta a la puntual/spot)
    propLightAttC = new PropFloat(T("Att Constant")); propLightAttC->SetRange(0.0f, 5.0f);
    propLightAttC->fineStep = 0.02f; propLightAttC->thickStep = 0.1f; propLightAttC->dragStep = 0.01f;
    propLightAttC->animProp = AnimAtten; propLightAttC->animComp = AnimX;
    propLight->properties.push_back(propLightAttC);
    propLightAttL = new PropFloat(T("Att Linear")); propLightAttL->SetRange(0.0f, 2.0f);
    propLightAttL->fineStep = 0.01f; propLightAttL->thickStep = 0.05f; propLightAttL->dragStep = 0.005f;
    propLightAttL->animProp = AnimAtten; propLightAttL->animComp = AnimY;
    propLight->properties.push_back(propLightAttL);
    propLightAttQ = new PropFloat(T("Att Quadratic")); propLightAttQ->SetRange(0.0f, 1.0f);
    propLightAttQ->fineStep = 0.005f; propLightAttQ->thickStep = 0.02f; propLightAttQ->dragStep = 0.002f;
    propLightAttQ->animProp = AnimAtten; propLightAttQ->animComp = AnimZ;
    propLight->properties.push_back(propLightAttQ);
    // spotlight: cono (grados) + concentracion del haz
    propLightSpotCut = new PropFloat(T("Spot Cutoff")); propLightSpotCut->SetRange(1.0f, 180.0f); propLightSpotCut->integer = true;
    propLightSpotCut->fineStep = 1.0f; propLightSpotCut->thickStep = 5.0f; propLightSpotCut->dragStep = 1.0f;
    propLightSpotCut->animProp = AnimSpot; propLightSpotCut->animComp = AnimX;
    propLight->properties.push_back(propLightSpotCut);
    propLightSpotExp = new PropFloat(T("Spot Exponent")); propLightSpotExp->SetRange(0.0f, 128.0f); propLightSpotExp->integer = true;
    propLightSpotExp->fineStep = 1.0f; propLightSpotExp->thickStep = 8.0f; propLightSpotExp->dragStep = 1.0f;
    propLightSpotExp->animProp = AnimSpot; propLightSpotExp->animComp = AnimY;
    propLight->properties.push_back(propLightSpotExp);
    // LA DE AREA: la forma y el tamanio en metros (con la escala del objeto). Solo en una de Area
    propLightAreaShape = new PropButton(T("Shape"));
    propLightAreaShape->withLabel = true;
    propLightAreaShape->button->dropdown = true;
    propLightAreaShape->action = ActionMenuLightAreaShape;
    propLight->properties.push_back(propLightAreaShape);
    propLightAreaX = new PropFloat(T("Size X"), "m"); propLightAreaX->SetRange(0.001f, 1000.0f);
    propLightAreaX->fineStep = 0.05f; propLightAreaX->thickStep = 0.5f; propLightAreaX->dragStep = 0.01f;
    propLight->properties.push_back(propLightAreaX);
    propLightAreaY = new PropFloat(T("Size Y"), "m"); propLightAreaY->SetRange(0.001f, 1000.0f);
    propLightAreaY->fineStep = 0.05f; propLightAreaY->thickStep = 0.5f; propLightAreaY->dragStep = 0.01f;
    propLight->properties.push_back(propLightAreaY);
    // DISTANCIA (m): hasta donde alumbra la puntual/foco = el largo del cono. 0 = sin limite
    propLightDist = new PropFloat(T("Distance"), "m"); propLightDist->SetRange(0.0f, 1000.0f);
    propLightDist->fineStep = 0.1f; propLightDist->thickStep = 1.0f; propLightDist->dragStep = 0.05f;
    propLight->properties.push_back(propLightDist);
    // TRAZADO DE RAYOS: tamano de la lampara (0 = puntual -> sombra dura; mas = penumbra) y rayos de sombra (0 = global)
    propLightRTRadius = new PropFloat(T("Radius")); propLightRTRadius->SetRange(0.0f, 100.0f);
    propLightRTRadius->fineStep = 0.05f; propLightRTRadius->thickStep = 0.5f; propLightRTRadius->dragStep = 0.02f;
    propLight->properties.push_back(propLightRTRadius);
    propLightShadowStrength = new PropFloat(T("Shadow opacity")); propLightShadowStrength->SetRange(0.f,1.f);
    propLightShadowStrength->fineStep=0.01f; propLightShadowStrength->thickStep=0.1f; propLightShadowStrength->dragStep=0.01f;
    propLight->properties.push_back(propLightShadowStrength);
    // EL SOL: su ANGULO, el diametro aparente de 0 a 180 grados. Por dentro es el radio del trazado
    // (rtRadius = la mitad: el medio angulo del cono), y en la luz por pixel abre el brillo en lo pulido
    propLightSunAngle = new PropFloat(T("Angle"), "\xc2\xb0"); propLightSunAngle->SetRange(0.0f, 180.0f);
    propLightSunAngle->fineStep = 0.1f; propLightSunAngle->thickStep = 1.0f; propLightSunAngle->dragStep = 0.1f;
    propLight->properties.push_back(propLightSunAngle);
    propLightRTRays = new PropFloat(T("Rays")); propLightRTRays->SetRange(0.0f, 256.0f); propLightRTRays->integer = true;
    propLightRTRays->fineStep = 1.0f; propLightRTRays->thickStep = 4.0f; propLightRTRays->dragStep = 1.0f;
    propLight->properties.push_back(propLightRTRays);
    for (size_t i = 0; i < propLight->properties.size(); ++i) {
        PropertieBase* row = propLight->properties[i];
        if (row->GetType() == PropertyType::Float) {
            row->onBeforeChange = BeforeLightNumber;
            static_cast<PropFloat*>(row)->onChange = LightNumberChanged;
        }
    }
    propLightIgnOrder->onBeforeChange = BeforeLightOrder;
    propLightIgnOrder->onChange = RTInvalidate;
    GroupProperties.push_back(propLight);

    // pestania de CAMARA: lente (ortografica/perspectiva + fov) + target (look-at)
    propCamera = new GroupPropertie(T("Camera"));
    propCamera->reserveKeyBtn = true;   // columna del rombo de keyframe (el fov es animable)
    // CAMARA ACTIVA (animable: el rombo keya el corte de la pista "Camara activa" con ESTA camara; animComp = AnimY dice
    // "esta camara", la tarjeta de la animacion usa AnimX = "la activa")
    propActiveCamChk = new PropBool(T("Active camera"));
    propActiveCamChk->value = &g_camIsActive;
    propActiveCamChk->onChange = ActionActiveCamChk;
    propActiveCamChk->animProp = AnimCamActive; propActiveCamChk->animComp = AnimY;
    propCamera->properties.push_back(propActiveCamChk);
    propCamOrtho = new PropBool(T("Orthographic"));
    propCamera->properties.push_back(propCamOrtho);
    propCamFov = new PropFloat(T("FOV"));
    propCamFov->SetRange(1.0f, 179.0f); propCamFov->integer = false;
    propCamFov->fineStep = 0.5f; propCamFov->thickStep = 5.0f; propCamFov->dragStep = 0.5f;
    propCamFov->animProp = AnimFov; propCamFov->animComp = AnimX;   // rombo de keyframe -> anima el FOV
    propCamera->properties.push_back(propCamFov);
    // distancia MINIMA / MAXIMA de dibujado (near/far), animables (canal AnimClip)
    propCamNear = new PropFloat(T("Near"));
    propCamNear->SetRange(0.001f, 100.0f); propCamNear->fineStep = 0.01f; propCamNear->thickStep = 0.1f; propCamNear->dragStep = 0.005f;
    propCamNear->animProp = AnimClip; propCamNear->animComp = AnimX;
    propCamera->properties.push_back(propCamNear);
    propCamFar = new PropFloat(T("Far"));
    propCamFar->SetRange(1.0f, 100000.0f); propCamFar->fineStep = 5.0f; propCamFar->thickStep = 50.0f; propCamFar->dragStep = 2.0f;
    propCamFar->animProp = AnimClip; propCamFar->animComp = AnimY;
    propCamera->properties.push_back(propCamFar);
    // PROFUNDIDAD DE CAMPO: la hace el trazado de rayos (desde la lente); el desenfoque de campo del postprocesado
    // puede usar el mismo foco. La linea y la cruz del gizmo marcan donde esta enfocado
    propCamDof = new PropBool(T("Depth of field")); propCamDof->onChange = ActionCamDofOn;
    propCamera->properties.push_back(propCamDof);
    propCamFStop = new PropFloat(T("F-stop")); propCamFStop->SetRange(0.1f, 64.0f);   // (como el .w3d: hasta f/0.1)
    propCamFStop->fineStep = 0.1f; propCamFStop->thickStep = 1.0f; propCamFStop->dragStep = 0.05f; propCamFStop->onChange = ActionCamDof;
    propCamera->properties.push_back(propCamFStop);
    propCamFocus = new PropFloat(T("Focus distance"), "m"); propCamFocus->SetRange(0.01f, 10000.0f);
    propCamFocus->fineStep = 0.1f; propCamFocus->thickStep = 1.0f; propCamFocus->dragStep = 0.05f; propCamFocus->onChange = ActionCamDof;
    propCamFocus->animProp = AnimCamFocus; propCamFocus->animComp = AnimX;   // rombo de keyframe -> anima el foco
    propCamera->properties.push_back(propCamFocus);
    propBtnCamFocusObj = new PropButton(T("Focus object"), IconType::object);
    propBtnCamFocusObj->withLabel = true;
    propBtnCamFocusObj->button->dropdown = true;
    propBtnCamFocusObj->action = ActionMenuFocusObj;
    propCamera->properties.push_back(propBtnCamFocusObj);
    propBtnCamTarget = new PropButton(T("Target"), IconType::object);
    propBtnCamTarget->button->dropdown = true;
    propBtnCamTarget->action = ActionMenuTarget;
    propCamera->properties.push_back(propBtnCamTarget);
    GroupProperties.push_back(propCamera);

    propComposition = new GroupPropertie(T("Composition Guides"));
    propComposition->open = false;
    propComposition->labelsLeft = true;
    const char* guideNames[] = {
        "Thirds", "Center", "Center Diagonals", "Golden Ratio",
        "Golden Triangle A", "Golden Triangle B", "Harmony Triangle A", "Harmony Triangle B"
    };
    for (int i = 0; i < CameraComposition::Count; ++i) {
        PropBool* guide = new PropBool(T(guideNames[i]));
        propCompositionGuide[i] = guide;
        propComposition->properties.push_back(guide);
    }
    propCompositionColor = new PropColor(T("Guide Color"));
    propComposition->properties.push_back(propCompositionColor);
    GroupProperties.push_back(propComposition);

    // pestania de los objetos especiales (Duplicate Linked / Array / Mirror):
    // el objeto al que apuntan (target)
    propInstance = new GroupPropertie(T("Linked"));
    propBtnInstTarget = new PropButton(T("Target"), IconType::object);
    propBtnInstTarget->button->dropdown = true;
    propBtnInstTarget->action = ActionMenuTarget;
    propInstance->properties.push_back(propBtnInstTarget);
    // las COPIAS de un Array (una instancia comun es un Array de 1). Se sincroniza por frame: SyncInstCopies
    propInstCopies = new PropFloat(T("Count"));
    propInstCopies->SetRange(1.0f, 1000.0f); propInstCopies->integer = true;
    propInstance->properties.push_back(propInstCopies);
    GroupProperties.push_back(propInstance);

    // pestania del objeto LOD: los umbrales de distancia, como texto "20, 45, 90"
    // (umbral i = hasta donde llega el hijo i; mas alla del ultimo, el ultimo hijo).
    // El commit lo hace SyncLodDist por frame (patron del texto 2D).
    propLOD = new GroupPropertie(T("LOD"));
    propLOD->valueWidth = 0.62f;   // columna de valor ancha (la lista de numeros)
    propLodDist = new PropText(T("Distances"), "");
    propLOD->properties.push_back(propLodDist);
    // MISMO flag que el Culling: sin el, LOD y Culling previsualizan con camaras
    // distintas (el LOD leia la vista del ultimo viewport dibujado).
    propLodOnlyCam = new PropBool(T("Only active camera"));
    propLOD->properties.push_back(propLodOnlyCam);
    // el render final con el primer hijo (el detallado) y el viewport con el liviano: ver LOD::renderFirst
    propLodRender = new PropBool(T("Render with the first"));
    propLOD->properties.push_back(propLodRender);
    GroupProperties.push_back(propLOD);

    // pestania del objeto Culling UNIFICADO: un solo objeto con SELECTOR de metodo (Frustum/Grid/Triangulo/BSP)
    // + boton "Recalcular". Los campos de grilla (Cell size / 3D grid) solo aparecen con metodo=Grid.
    propCulling = new GroupPropertie(T("Culling"));
    // SELECTOR de metodo (dropdown), primero de la lista.
    propCullMethod = new PropButton(T("Frustum (AABB)"), IconType::visible);
    propCullMethod->button->dropdown = true;
    propCullMethod->action = ActionMenuCullMethod;
    propCulling->properties.push_back(propCullMethod);
    // INTERRUPTOR del recorte (demo A/B: apagar y ver TODO el escenario, prender y ver desaparecer lo de afuera).
    propCullActive = new PropBool(T("Active"));
    propCulling->properties.push_back(propCullActive);
    // "solo camara activa": calcula UNA vez desde la camara del juego (para TODAS las vistas); OFF = cada
    // vista/camara recalcula por su cuenta.
    propCullOnlyCam = new PropBool(T("Only active camera"));
    propCulling->properties.push_back(propCullOnlyCam);
    // culling por DISTANCIA (0 = sin limite): el corte que el frustum no hace en un nivel "pasillo".
    propCullDistMax = new PropFloat(T("Max distance"), "m");
    propCullDistMax->SetRange(0.0f, 100000.0f);
    propCulling->properties.push_back(propCullDistMax);
    // translucido: ordena back->forward (alpha) en vez de por material.
    propCullOrderAlpha = new PropBool(T("Alpha order"));
    propCulling->properties.push_back(propCullOrderAlpha);
    // opaco: forward->back puro (el mas cercano primero), sin agrupar por material
    propCullOrderNear = new PropBool(T("Front to back"));
    propCulling->properties.push_back(propCullOrderNear);
    // --- campos del metodo Grid (se ocultan con value=NULL cuando el metodo no es Grid) ---
    propCullCellSize = new PropFloat(T("Cell size"), "m");
    propCullCellSize->SetRange(0.5f, 100000.0f);
    propCullCellSize->onChange = ActionCullRecalculate;   // cambiar la celda rearma el reparto
    propCulling->properties.push_back(propCullCellSize);
    propCullMode3D = new PropBool(T("3D grid"));
    propCullMode3D->onChange = ActionCullRecalculate;     // 2D<->3D cambia la particion -> rearmar
    propCulling->properties.push_back(propCullMode3D);
    propCullRecalc = new PropButton(T("Recalculate"), IconType::grid);
    propCullRecalc->action = ActionCullRecalculate;
    propCulling->properties.push_back(propCullRecalc);
    GroupProperties.push_back(propCulling);

    // pestania del objeto NIEBLA: la llamada glFog puesta en el arbol (de ahi en adelante, solo en Render)
    // SONIDO: el parlante de la escena
    propSound = new GroupPropertie(T("Sound"));
    propSound->reserveKeyBtn = true;   // columna del rombo (volumen / tono / reverb se animan)
    propSoundFile = new PropButton(T("Sound"), IconType::sound);
    propSoundFile->withLabel = true;
    propSoundFile->button->dropdown = true;
    propSoundFile->action = ActionMenuSoundFile;
    propSound->properties.push_back(propSoundFile);
    propSoundActive = new PropBool(T("Active"));                 propSound->properties.push_back(propSoundActive);
    propSoundVol = new PropFloat(T("Volume")); propSoundVol->SetRange(0.0f, 2.0f);
    propSoundVol->fineStep = 0.05f; propSoundVol->thickStep = 0.1f; propSoundVol->dragStep = 0.01f;
    propSoundVol->animProp = AnimSound; propSoundVol->animComp = AnimX;
    propSound->properties.push_back(propSoundVol);
    propSoundTone = new PropFloat(T("Pitch")); propSoundTone->SetRange(0.25f, 4.0f);
    propSoundTone->fineStep = 0.01f; propSoundTone->thickStep = 0.1f; propSoundTone->dragStep = 0.005f;
    propSoundTone->animProp = AnimSound; propSoundTone->animComp = AnimY;
    propSound->properties.push_back(propSoundTone);
    propSoundReverb = new PropFloat(T("Reverb")); propSoundReverb->SetRange(0.0f, 1.0f);
    propSoundReverb->fineStep = 0.05f; propSoundReverb->thickStep = 0.1f; propSoundReverb->dragStep = 0.01f;
    propSoundReverb->animProp = AnimSound; propSoundReverb->animComp = AnimZ;
    propSound->properties.push_back(propSoundReverb);
    propSoundPan = new PropFloat(T("Pan")); propSoundPan->SetRange(-1.0f, 1.0f);
    propSoundPan->fineStep = 0.05f; propSoundPan->thickStep = 0.25f; propSoundPan->dragStep = 0.01f;
    propSound->properties.push_back(propSoundPan);
    // los TIEMPOS van en SEGUNDOS (no en frames): cambiar los fps de la escena no corre ningun audio
    propSoundStart = new PropFloat(T("Start time"), "s"); propSoundStart->SetRange(-100000.0f, 100000.0f);
    propSoundStart->fineStep = 0.01f; propSoundStart->thickStep = 1.0f; propSoundStart->dragStep = 0.01f;
    propSound->properties.push_back(propSoundStart);
    propSoundRecStart = new PropFloat(T("Trim start"), "s"); propSoundRecStart->SetRange(0.0f, 100000.0f);
    propSoundRecStart->fineStep = 0.01f; propSoundRecStart->thickStep = 0.5f; propSoundRecStart->dragStep = 0.01f;
    propSound->properties.push_back(propSoundRecStart);
    propSoundRecEnd = new PropFloat(T("Trim end"), "s"); propSoundRecEnd->SetRange(0.0f, 100000.0f);
    propSoundRecEnd->fineStep = 0.01f; propSoundRecEnd->thickStep = 0.5f; propSoundRecEnd->dragStep = 0.01f;
    propSound->properties.push_back(propSoundRecEnd);
    propSoundLoop = new PropBool(T("Loop forever"));            propSound->properties.push_back(propSoundLoop);
    propSoundPos = new PropBool(T("Positional (3D)"));           propSound->properties.push_back(propSoundPos);
    propSoundPos->onChange = ActionPositionalSound;   // (las filas del 3D aparecen / se van al tildarlo)
    propSoundRadius = new PropFloat(T("Full volume radius"), "m"); propSoundRadius->SetRange(0.0f, 100000.0f);
    propSoundRadius->fineStep = 0.1f; propSoundRadius->thickStep = 1.0f; propSoundRadius->dragStep = 0.05f;
    propSound->properties.push_back(propSoundRadius);
    propSoundRange = new PropFloat(T("Audible range"), "m"); propSoundRange->SetRange(0.0f, 100000.0f);
    propSoundRange->fineStep = 0.5f; propSoundRange->thickStep = 5.0f; propSoundRange->dragStep = 0.1f;
    propSound->properties.push_back(propSoundRange);
    GroupProperties.push_back(propSound);

    // VACIO: como se dibuja. Es solo la vista: no cambia el objeto, ni su transformacion, ni a sus hijos


    // LIMPIAR Z y RECORTE: composicion de la pantalla puesta en el arbol
    propClip = new GroupPropertie(T("Screen Rect"));
    propRcActive = new PropBool(T("Active"));
    propClip->properties.push_back(propRcActive);
    propRcX = new PropFloat("X"); propRcX->SetRange(-1.0f, 1.0f); propRcX->fineStep = 0.01f; propRcX->dragStep = 0.002f;
    propClip->properties.push_back(propRcX);
    propRcY = new PropFloat("Y"); propRcY->SetRange(-1.0f, 1.0f); propRcY->fineStep = 0.01f; propRcY->dragStep = 0.002f;
    propClip->properties.push_back(propRcY);
    propRcWidth = new PropFloat(T("Width")); propRcWidth->SetRange(0.0f, 1.0f); propRcWidth->fineStep = 0.01f; propRcWidth->dragStep = 0.002f;
    propClip->properties.push_back(propRcWidth);
    propRcHeight = new PropFloat(T("Height")); propRcHeight->SetRange(0.0f, 1.0f); propRcHeight->fineStep = 0.01f; propRcHeight->dragStep = 0.002f;
    propClip->properties.push_back(propRcHeight);
    propRcCamera = new PropButton(T("(none)"), IconType::camera);
    propRcCamera->button->dropdown = true;
    propRcCamera->action = ActionMenuRcCamera;
    propClip->properties.push_back(propRcCamera);
    propRcClearZ = new PropBool(T("Clear depth"));
    propClip->properties.push_back(propRcClearZ);
    propRcBackground = new PropBool(T("Fill"));
    propClip->properties.push_back(propRcBackground);
    propRcColor = new PropColor(T("Color"));
    propClip->properties.push_back(propRcColor);
    GroupProperties.push_back(propClip);
    // HITBOX: caja de deteccion (la tarjeta entera vive en PropsHitbox.cpp)
    PropsHitboxBuild(this);
    PropsVrmBuild(this);
    PropsShapeKeysBuild(this);
    PropsCurveBuild(this);        // la CURVA: su forma (tubo / cinta), su material, Convert to Mesh
    PropsLightProbeBuild(this);   // LA SONDA DE LUZ (PropsLightProbe.cpp)
    PropsReflectionProbeBuild(this);   // LA SONDA DE REFLEJO (PropsReflectionProbe.cpp)
    PropsRoutineBuild(this);
    PropsPrefabBuild(this);   // la tarjeta de una instancia de prefab (y de lo que genera)

    // pestania del objeto MIRROR:
    // a quien espeja (por nombre, commit en vivo) + en que ejes + el rectangulo del
    // plano (los limites que ademas usa el autocull del espejo).
    propMirror = new GroupPropertie(T("Mirror"));
    propMirrorTarget = new PropText(T("Target"), "");
    propMirror->properties.push_back(propMirrorTarget);
    propMirrorX = new PropBool(T("Mirror X"));
    propMirror->properties.push_back(propMirrorX);
    propMirrorY = new PropBool(T("Mirror Y"));
    propMirror->properties.push_back(propMirrorY);
    propMirrorZ = new PropBool(T("Mirror Z"));
    propMirror->properties.push_back(propMirrorZ);
    propMirrorChildren = new PropBool(T("Reflect children"));
    propMirror->properties.push_back(propMirrorChildren);
    propMirrorLimits = new PropBool(T("Clip to rect"));
    propMirror->properties.push_back(propMirrorLimits);
    propMirrorU0 = new PropFloat(T("Left"));   propMirrorU0->SetRange(-100000.0f, 100000.0f);
    propMirror->properties.push_back(propMirrorU0);
    propMirrorU1 = new PropFloat(T("Right"));  propMirrorU1->SetRange(-100000.0f, 100000.0f);
    propMirror->properties.push_back(propMirrorU1);
    propMirrorV0 = new PropFloat(T("Back"));   propMirrorV0->SetRange(-100000.0f, 100000.0f);
    propMirror->properties.push_back(propMirrorV0);
    propMirrorV1 = new PropFloat(T("Front"));  propMirrorV1->SetRange(-100000.0f, 100000.0f);
    propMirror->properties.push_back(propMirrorV1);
    GroupProperties.push_back(propMirror);

    // tarjeta FISICA (cuerpo rigido): para cualquier objeto con definicion
    // (Add > Physics). Los PropFloat se re-apuntan por frame a la definicion
    // del activo (o NULL, que oculta la fila) en el bloque de visibilidad.
    propPhysics = new GroupPropertie(T("Physics"));
    propPhysType = new PropButton(T("Dynamic"), IconType::object);
    propPhysType->action = ActionPhysTypeCycle;
    propPhysics->properties.push_back(propPhysType);
    propPhysMass = new PropFloat(T("Mass"), "kg");
    propPhysMass->SetRange(0.001f, 1000000.0f);
    propPhysMass->fineStep = 1.0f; propPhysMass->thickStep = 50.0f;
    propPhysics->properties.push_back(propPhysMass);
    propPhysBoxX    = new PropFloat(T("Box X"), "m");
    propPhysBoxY    = new PropFloat(T("Box Y"), "m");
    propPhysBoxZ    = new PropFloat(T("Box Z"), "m");
    propPhysCenterX = new PropFloat(T("Center X"), "m");
    propPhysCenterY = new PropFloat(T("Center Y"), "m");
    propPhysCenterZ = new PropFloat(T("Center Z"), "m");
    {
        PropFloat* fs[6] = { propPhysBoxX, propPhysBoxY, propPhysBoxZ,
                             propPhysCenterX, propPhysCenterY, propPhysCenterZ };
        for (int i = 0; i < 6; i++) {
            if (i < 3) fs[i]->SetRange(0.01f, 100000.0f);
            else       fs[i]->SetRange(-100000.0f, 100000.0f);
            fs[i]->fineStep = 0.05f; fs[i]->thickStep = 0.5f;
            propPhysics->properties.push_back(fs[i]);
        }
    }
    propPhysFriction = new PropFloat(T("Friction"));
    propPhysFriction->SetRange(0.0f, 1.0f); propPhysFriction->fineStep = 0.05f;
    propPhysics->properties.push_back(propPhysFriction);
    propPhysBounce = new PropFloat(T("Bounce"));
    propPhysBounce->SetRange(0.0f, 1.0f); propPhysBounce->fineStep = 0.05f;
    propPhysics->properties.push_back(propPhysBounce);
    propPhysRemove = new PropButton(T("Remove physics"), IconType::trash);
    propPhysRemove->action = ActionPhysRemove;
    propPhysics->properties.push_back(propPhysRemove);
    GroupProperties.push_back(propPhysics);

    // pestania del objeto Particulas: la config del emisor. Los numeros/checks
    // bindean directo a los campos del activo; textura y color son de TEXTO
    // (commit en vivo, ver SincronizarPartTextura/SincronizarPartColor)
    propParticles = new GroupPropertie(T("Particles"));
    // TEXTURA: dropdown de texturas cargadas + "Load Texture" (file browser), IGUAL que el material (ya no es
    // un campo de texto donde tipear el path).
    propPartTexture = new PropButton(T("Texture"), IconType::texture);
    propPartTexture->button->dropdown = true;
    propPartTexture->action = ActionMenuPartTexture;
    propPartTexture->withLabel = true;
    propParticles->properties.push_back(propPartTexture);
    // FILTRADO de la textura: suave (LINEAR) o pixelada (NEAREST). Junto a la textura, que es lo que afecta.
    propPartFiltering = new PropBool(T("Smooth texture"));
    ParticleKey(propPartFiltering, PartFiltering);
    propParticles->properties.push_back(propPartFiltering);
    propPartCount = new PropFloat(T("Rate"), "p/s");     // 0 = solo rafagas emitir()
    propPartCount->SetRange(0.0f, 4096.0f);
    ParticleKey(propPartCount, PartCount);
    propParticles->properties.push_back(propPartCount);
    propPartLife = new PropFloat(T("Lifetime"), "s");
    propPartLife->SetRange(0.01f, 600.0f);
    ParticleKey(propPartLife, PartLife);
    propParticles->properties.push_back(propPartLife);
    propPartActive = new PropBool(T("Active"));
    ParticleKey(propPartActive, PartActive);
    propParticles->properties.push_back(propPartActive);
    propPartStart = new PropFloat(T("Emission start"), "s");
    propPartStart->SetRange(-60.0f, 3600.0f);
    propParticles->properties.push_back(propPartStart);
    propPartSeed = new PropFloat(T("Seed"), "");
    propPartSeed->integer = true;
    propPartSeed->SetRange(0.0f, 1000000.0f);
    ParticleKey(propPartSeed, PartSeed);
    propParticles->properties.push_back(propPartSeed);
    GroupProperties.push_back(propParticles);

    // ---- COLOR Y ALFA ----
    propPartColCard = new GroupPropertie(T("Particle Color"));
    propPartColCard->valueWidth = 0.40f;   // etiquetas largas (ejes y unidades): mas lugar a la izquierda
    propPartColor = new PropColor(T("Color"));              // swatch -> ColorPicker (bindea a pt->color[4])
    ParticleKey(propPartColor, PartColorR);
    propPartColCard->properties.push_back(propPartColor);
    // MODO DE MEZCLA: dropdown (Normal/Aditiva/Substractiva/Multiply/Screen/... segun el motor), en vez de dos
    // checkbox que no podian estar los dos a la vez. Mismo patron que el "Blend Mode" del material.
    propPartMix = new PropButton(T("Blend"), IconType::material);
    propPartMix->button->dropdown = true;
    propPartMix->action = ActionMenuPartMix;
    propPartColCard->properties.push_back(propPartMix);
    propPartFade = new PropBool(T("Fade out"));
    ParticleKey(propPartFade, PartFade);
    propPartColCard->properties.push_back(propPartFade);
    propPartAlphaDecays = new PropFloat(T("Alpha kept per second"), "");
    propPartAlphaDecays->SetRange(0.0f, 1.0f);
    ParticleKey(propPartAlphaDecays, PartAlphaDecay);
    propPartColCard->properties.push_back(propPartAlphaDecays);
    propPartAlphaDeath = new PropFloat(T("Dies below alpha"), "");
    propPartAlphaDeath->SetRange(0.0f, 1.0f);
    ParticleKey(propPartAlphaDeath, PartAlphaDeath);
    propPartColCard->properties.push_back(propPartAlphaDeath);
    propPartAppear = new PropFloat(T("Fade in"), "s");
    propPartAppear->SetRange(0.0f, 60.0f);
    ParticleKey(propPartAppear, PartAppear);
    propPartColCard->properties.push_back(propPartAppear);
    {
        const char* nc[2] = { "Near fade from", "Near fade to" };
        const char* nl[2] = { "Far fade from", "Far fade to" };
        for (int k = 0; k < 2; k++) {
            propPartFadeNear[k] = new PropFloat(T(nc[k]), "m");
            propPartFadeNear[k]->SetRange(0.0f, 10000.0f);
            ParticleKey(propPartFadeNear[k], PartNearFrom + k);
            propPartColCard->properties.push_back(propPartFadeNear[k]);
        }
        for (int k = 0; k < 2; k++) {
            propPartFadeFar[k] = new PropFloat(T(nl[k]), "m");
            propPartFadeFar[k]->SetRange(0.0f, 10000.0f);
            ParticleKey(propPartFadeFar[k], PartFarFrom + k);
            propPartColCard->properties.push_back(propPartFadeFar[k]);
        }
    }
    propPartUseColEnd = new PropBool(T("End color"));
    ParticleKey(propPartUseColEnd, PartUseEndColor);
    propPartColCard->properties.push_back(propPartUseColEnd);
    propPartEndColor = new PropColor(T("Color at death"));
    ParticleKey(propPartEndColor, PartEndColorR);
    propPartColCard->properties.push_back(propPartEndColor);
    GroupProperties.push_back(propPartColCard);

    // ---- ROTACION ----

    // ---- FORMA Y FLIPBOOK ----
    propPartShapeCard = new GroupPropertie(T("Particle Shape"));
    propPartShapeCard->valueWidth = 0.40f;   // etiquetas largas (ejes y unidades): mas lugar a la izquierda
    propPartShape = new PropButton(T("Shape"), IconType::circle);
    propPartShape->button->dropdown = true;
    propPartShape->action = ActionMenuPartShape;
    propPartShapeCard->properties.push_back(propPartShape);
    propPartStretch = new PropFloat(T("Stretch (seconds of velocity)"), "s");
    propPartStretch->SetRange(0.0f, 10.0f);
    ParticleKey(propPartStretch, PartStretch);
    propPartShapeCard->properties.push_back(propPartStretch);
    propPartTrailPts = new PropFloat(T("Trail points"), "");
    propPartTrailPts->SetRange(2.0f, (float)w3dEngine::ParticleMaxTrail);
    propPartTrailPts->onChange = ActionPartIntsChange;
    ParticleKey(propPartTrailPts, PartTrailPoints);
    propPartShapeCard->properties.push_back(propPartTrailPts);
    propPartTrailStep = new PropFloat(T("Trail step"), "s");
    propPartTrailStep->SetRange(0.001f, 10.0f);
    ParticleKey(propPartTrailStep, PartTrailStep);
    propPartShapeCard->properties.push_back(propPartTrailStep);
    propPartThickness = new PropFloat(T("Line width"), "px");
    propPartThickness->SetRange(1.0f, 32.0f);
    ParticleKey(propPartThickness, PartThickness);
    propPartShapeCard->properties.push_back(propPartThickness);
    propPartFlipC = new PropFloat(T("Flipbook frames"), "");
    propPartFlipC->SetRange(0.0f, 256.0f);
    propPartFlipC->onChange = ActionPartIntsChange;
    ParticleKey(propPartFlipC, PartFlipFrames);
    propPartShapeCard->properties.push_back(propPartFlipC);
    propPartFlipCols = new PropFloat(T("Columns"), "");
    propPartFlipCols->SetRange(1.0f, 64.0f);
    propPartFlipCols->onChange = ActionPartIntsChange;
    ParticleKey(propPartFlipCols, PartFlipCols);
    propPartShapeCard->properties.push_back(propPartFlipCols);
    propPartFlipRows = new PropFloat(T("Rows"), "");
    propPartFlipRows->SetRange(1.0f, 64.0f);
    propPartFlipRows->onChange = ActionPartIntsChange;
    ParticleKey(propPartFlipRows, PartFlipRows);
    propPartShapeCard->properties.push_back(propPartFlipRows);
    propPartFlipFps = new PropFloat(T("Frame rate (0 = whole life)"), "fps");
    propPartFlipFps->SetRange(0.0f, 240.0f);
    ParticleKey(propPartFlipFps, PartFlipFps);
    propPartShapeCard->properties.push_back(propPartFlipFps);
    propPartFlipOne = new PropBool(T("Play once (dies at the end)"));
    ParticleKey(propPartFlipOne, PartFlipOnce);
    propPartShapeCard->properties.push_back(propPartFlipOne);
    GroupProperties.push_back(propPartShapeCard);

    // pestania de la Collection: orden de dibujo de los hijos para TRANSPARENTES
    // (lejos -> cerca respecto de la camara; ver Collection.h)

    // ===== pestania RENDER: tarjeta "Render" (arriba) + tarjeta "Export" (abajo) =====
    // ===== tarjeta ARCHIVO (pestania Render, PRIMERA): el proyecto .w3d =====
    propFile = new GroupPropertie(T("File"));
    propFile->valueWidth = 0.62f;   // columna ancha (paths)
    // NUEVO PROYECTO: la escena con la que arranca el editor, sin archivo (con algo sin guardar pregunta primero)
    propNewProj = new PropButton(T("New project"), IconType::plus);
    propNewProj->action = ActionNewProj;
    propFile->properties.push_back(propNewProj);
    propProjOpen = new PropButton(T("Open project"), IconType::folder);
    propProjOpen->action = ActionProjOpen;
    propFile->properties.push_back(propProjOpen);
    { std::string dir, name;   // al abrir por doble click w3dPath ya esta seteado
      size_t sb = w3dPath.find_last_of("/\\");
      if (sb != std::string::npos) { dir = w3dPath.substr(0, sb); name = w3dPath.substr(sb + 1); }
      else name = w3dPath;
      propProjFolder = new PropText(T("Folder"), dir);
      propProjFolder->onClick = ActionBrowseProjFolder; // el campo Carpeta ES el "Browse folder"
      propFile->properties.push_back(propProjFolder);
      propProjName = new PropText(T("Name"), name); }
    propFile->properties.push_back(propProjName);
    // (el checkbox "Empaquetar assets" viejo se elimino: los assets del PROYECTO
    // son siempre archivos externos; empaquetar es del juego COMPILADO, tarjeta Juego)
    propProjSave = new PropButton(T("Save"), IconType::save);
    propProjSave->action = ActionProjSave;
    propFile->properties.push_back(propProjSave);
    // GUARDADO POR VERSIONES: guarda normal + deja <proyecto>_vNN.w3d al lado
    // (el label muestra el N real; se refresca en ProjectSyncFields)
    propProjVersion = new PropButton(SaveVersionLabel(), IconType::save);
    propProjVersion->action = ActionProjVersion;
    propFile->properties.push_back(propProjVersion);
    propProjAs = new PropButton(T("Save As"), IconType::save);
    propProjAs->action = ActionProjAs;
    propFile->properties.push_back(propProjAs);
    // (EXTRAER los assets y MALLAS EN TEXTO se fueron de aca: son de cada recurso, en su tarjeta Recurso. El permiso
    // de la RED se fue a la tarjeta Juego.)
    GroupProperties.push_back(propFile);


    BuildRenderGroups();

    // tarjeta "Animation" (pestania Render): selector de la animacion ACTIVA (Scene(s) / clips del armature) + Start/End/
    // FPS + New|Delete + Rename + Render Animation (rendea la SECUENCIA StartFrame..EndFrame). Delete se oculta sin nada
    // que borrar y Render se grisa sin animaciones.
    propAnimation = new GroupPropertie(T("Animation"));
    // CONFIG del flipbook activo (kind 5): estos props se agregan a la card Animation y se OCULTAN
    // salvo cuando hay un flipbook activo (ver el bloque de sync). Atlas + grilla + velocidad.
    {
        propFlipAtlas = new PropButton(T("Atlas"), IconType::texture);
        propFlipAtlas->button->dropdown = true;
        propFlipAtlas->action = ActionMenuFlipAtlas;
        propFlipAtlas->withLabel = true;
        propFlipAtlas->hidden = true;
        propAnimation->properties.push_back(propFlipAtlas);
        // los PropFloat se OCULTAN con value=NULL (no tienen 'oculto'); el sync los bindea con flipbook activo
        propFlipFrames = new PropFloat(T("Frames"));
        propFlipFrames->SetRange(1.0f, 4096.0f); propFlipFrames->integer = true;
        propFlipFrames->fineStep = 1.0f; propFlipFrames->dragStep = 1.0f;
        propFlipFrames->value = NULL; propFlipFrames->onChange = ActionFlipConfig;
        propAnimation->properties.push_back(propFlipFrames);
        propFlipCols = new PropFloat(T("Columns"));
        propFlipCols->SetRange(1.0f, 256.0f); propFlipCols->integer = true;
        propFlipCols->fineStep = 1.0f; propFlipCols->dragStep = 1.0f;
        propFlipCols->value = NULL; propFlipCols->onChange = ActionFlipConfig;
        propAnimation->properties.push_back(propFlipCols);
        propFlipRows = new PropFloat(T("Rows"));
        propFlipRows->SetRange(1.0f, 256.0f); propFlipRows->integer = true;
        propFlipRows->fineStep = 1.0f; propFlipRows->dragStep = 1.0f;
        propFlipRows->value = NULL; propFlipRows->onChange = ActionFlipConfig;
        propAnimation->properties.push_back(propFlipRows);
        propFlipFps = new PropFloat(T("Speed"), "fps");
        propFlipFps->SetRange(0.0f, 120.0f);
        propFlipFps->value = NULL; propFlipFps->onChange = ActionFlipConfig;
        propAnimation->properties.push_back(propFlipFps);
    }
    propAnimation->valueWidth = 0.55f; // Start/End/FPS son campos numericos: mas lugar al valor
    propBtnAnimSel = new PropButton(T("Scene"), IconType::camera); // dropdown: animacion activa (Scene por defecto)
    propBtnAnimSel->button->dropdown = true;
    propBtnAnimSel->button->caretMenu = true; // aca SI conviene la flechita (no es obvio que es un selector)
    propBtnAnimSel->action = ActionMenuAnimSel;
    propAnimation->properties.push_back(propBtnAnimSel);
    // Start / End / FPS de la animacion (espejos float de los int StartFrame/EndFrame/AnimFPS)
    { PropFloat* pS = new PropFloat(T("Start"));
      pS->SetRange(0.0f, 100000.0f); pS->integer = true; pS->fineStep = 1.0f; pS->thickStep = 10.0f; pS->dragStep = 1.0f;
      g_animStartF = (float)StartFrame; pS->value = &g_animStartF; pS->onChange = ActionAnimStart; gPropAnimStart = pS;
      propAnimation->properties.push_back(pS); }
    { PropFloat* pE = new PropFloat(T("End"));
      pE->SetRange(1.0f, 100000.0f); pE->integer = true; pE->fineStep = 1.0f; pE->thickStep = 10.0f; pE->dragStep = 1.0f;
      g_animEndF = (float)EndFrame; pE->value = &g_animEndF; pE->onChange = ActionAnimEnd; gPropAnimEnd = pE;
      propAnimation->properties.push_back(pE); }

    { PropFloat* pF = new PropFloat(T("FPS"));
      pF->SetRange(1.0f, 120.0f); pF->integer = true; pF->fineStep = 1.0f; pF->thickStep = 5.0f; pF->dragStep = 1.0f;
      g_animFpsF = (float)AnimFPS; pF->value = &g_animFpsF; pF->onChange = ActionAnimFps; gPropAnimFps = pF;
      propAnimation->properties.push_back(pF); }
    { PropFloat* pV = new PropFloat(T("Speed"));
      pV->SetRange(0.01f, 20.0f); pV->fineStep = 0.05f; pV->thickStep = 0.25f; pV->dragStep = 0.05f;
      pV->value = NULL;   // solo visible con una VERTEX ANIM activa (kind 3); lo maneja SyncAnimFps
      pV->onChange = ActionVertVel; gPropVertVel = pV;
      propAnimation->properties.push_back(pV); }
    // New | Delete en UNA fila
    propRowAnimNewDel = new PropButtonRow();
    propRowAnimNewDel->Add(T("New"), ActionAnimNewCard, IconType::armature);
    propRowAnimNewDel->Add(T("Duplicate"), ActionAnimDupCard, IconType::copy); // duplica el clip activo (se oculta sin clips)
    propRowAnimNewDel->Add(T("Delete"), ActionCardAnim, IconType::trash);
    propAnimation->properties.push_back(propRowAnimNewDel);
    // Rename de la animacion activa (escena o clip): el boton se vuelve input in-place
    propBtnAnimRename = new PropButton(T("Rename"), -1);
    propBtnAnimRename->action = ActionAnimRenameCard;
    propAnimation->properties.push_back(propBtnAnimRename);
    // el RETARGET por defecto de un clip de jerarquia (solo con la vista de uno elegida): "Complete" = el clip
    // tal cual; "Rotations only" = las raices de otro tamano lo reproducen con sus proporciones (animRetarget
    // de lua lo cambia por instancia)
    propClipRetarget = new PropButton(T("Retarget"), -1);
    propClipRetarget->button->dropdown = true;
    propClipRetarget->withLabel = true;
    propClipRetarget->action = ActionMenuClipRetarget;
    propClipRetarget->hidden = true;
    propAnimation->properties.push_back(propClipRetarget);
    GroupProperties.push_back(propAnimation);

    // ===== MIX (pestania Animacion): el arbol de capas + la capa elegida =====
    propMix = new GroupPropertie(T("Mix"));
    propMix->valueWidth = 0.55f;
    // (el RANGO del mix va arriba, en la tarjeta Animacion: Start/End son los del mix en este modo)
    propListMix = new PropListMeshParts(T("Mix"));
    propListMix->mode = 13;       // el arbol (ganchos Mix*)
    propListMix->rowsMax = 8;
    propMix->properties.push_back(propListMix);
    propRowMix = new PropButtonRow();
    propRowMix->Add(T("Add"), ActionMixAdd, IconType::plus);
    propRowMix->Add(T("Remove"), ActionMixRemove, IconType::minus);
    propMix->properties.push_back(propRowMix);
    propRowMixMove = new PropButtonRow();
    propRowMixMove->Add(T("Move Up"), ActionMixUpload);
    propRowMixMove->Add(T("Move Down"), ActionMixLower);
    propMix->properties.push_back(propRowMixMove);
    GroupProperties.push_back(propMix);

    propLayer = new GroupPropertie(T("Layer"));
    propLayer->valueWidth = 0.55f;
    propLayerAnim = new PropButton(T("Animation"), IconType::armature);
    propLayerAnim->button->dropdown = true; propLayerAnim->action = ActionMenuLayerAnim;
    propLayer->properties.push_back(propLayerAnim);
    propLayerVisible = new PropBool(T("Visible")); propLayerVisible->onChange = ActionLayerChange;
    propLayer->properties.push_back(propLayerVisible);
    propLayerInfl = new PropFloat(T("Influence"), "%"); propLayerInfl->SetRange(0.0f, 200.0f); propLayerInfl->onChange = ActionLayerChange;
    propLayer->properties.push_back(propLayerInfl);
    propLayerMode = new PropButton(T("Blend"), IconType::equal);
    propLayerMode->button->dropdown = true; propLayerMode->action = ActionMenuLayerMode;
    propLayer->properties.push_back(propLayerMode);
    propLayerBone = new PropButton(T("Bone"), IconType::armature);
    propLayerBone->button->dropdown = true; propLayerBone->action = ActionMenuLayerBone;
    propLayer->properties.push_back(propLayerBone);
    propLayerFrom = new PropFloat(T("Starts at frame")); propLayerFrom->SetRange(-100000.0f, 100000.0f); propLayerFrom->onChange = ActionLayerChange;
    propLayer->properties.push_back(propLayerFrom);
    propLayerVel = new PropFloat(T("Speed")); propLayerVel->SetRange(0.0f, 20.0f); propLayerVel->onChange = ActionLayerChange;
    propLayer->properties.push_back(propLayerVel);
    propLayerLoop = new PropBool(T("Loop")); propLayerLoop->onChange = ActionLayerChange;
    propLayer->properties.push_back(propLayerLoop);
    GroupProperties.push_back(propLayer);

    // ===== Tarjeta "Juego" (debajo de Animacion): compilar + el cache del viaje en
    // el tiempo. El juego NO se mezcla con la UI ni con las animaciones normales.
    propGame = new GroupPropertie(T("Game"));
    propGameStart = new PropButton(T("Starts with"));
    propGameStart->withLabel = true;
    propGameStart->button->dropdown = true;
    propGameStart->button->text = StartNameGame();
    propGameStart->action = ActionMenuStart;
    propGame->properties.push_back(propGameStart);
    propGamePlat = new PropButton(T("Platform"));
    propGamePlat->withLabel = true;
    propGamePlat->button->dropdown = true;
    propGamePlat->button->text = PlatName(g_projCompile.platform);
    propGamePlat->action = ActionMenuPlat;
    propGame->properties.push_back(propGamePlat);
    propGameBackend = new PropButton(T("Graphics backend"));
    propGameBackend->withLabel = true;
    propGameBackend->button->dropdown = true;
    propGameBackend->button->text = BackendNameGame();
    propGameBackend->action = ActionMenuBackendGame;
    propGame->properties.push_back(propGameBackend);
    propGameVentMode = new PropButton(T("Window mode"));
    propGameVentMode->withLabel = true;
    propGameVentMode->button->dropdown = true;
    propGameVentMode->button->text = VentModeName(g_projCompile.windowMode);
    propGameVentMode->action = ActionMenuVentMode;
    propGame->properties.push_back(propGameVentMode);
    propGameOrient = new PropButton(T("Orientation"));
    propGameOrient->withLabel = true;
    propGameOrient->button->dropdown = true;
    propGameOrient->button->text = OrientationName(g_projCompile.orientation);
    propGameOrient->action = ActionMenuOrient;
    propGame->properties.push_back(propGameOrient);
    // icono del juego: elegir un PNG (con alpha, maxima definicion); las versiones
    // chicas las genera Compilar juego. Se guarda en el .w3d como ruta externa.
    propGameIcon = new PropButton(T("Icon"));
    propGameIcon->withLabel = true;
    propGameIcon->button->dropdown = true;   // (abre un menu: lleva la flechita)
    propGameIcon->button->text = IconNameGame();
    propGameIcon->action = ActionMenuIcon;
    propGame->properties.push_back(propGameIcon);
    // assets del juego compilado: sueltos (editables, como siempre) o empaquetados
    // (protegidos: dentro del binario, ofuscados, sin archivos que copiar/instalar)
    propGameAssets = new PropButton(T("Assets"));
    propGameAssets->withLabel = true;
    propGameAssets->button->dropdown = true;
    propGameAssets->button->text = AssetNameMode(g_projCompile.assetsMode);
    propGameAssets->action = ActionMenuAssets;
    propGame->properties.push_back(propGameAssets);
    // UID de Symbian del juego: cada juego es su PROPIA app (no pisa el editor). El boton
    // GENERA un UID random (rango self-signed) que se guarda en el .w3d. Solo lo usa el target Symbian.
    propGameUID = new PropButton("UID Symbian");
    propGameUID->withLabel = true;
    propGameUID->button->text = UIDName();
    propGameUID->action = ActionGenerateUID;
    propGameUID->hidden = (g_projCompile.platform != 5);  // visible solo con Symbian
    propGame->properties.push_back(propGameUID);
    // subsistemas opcionales: destildado = el juego compilado sale SIN ese modulo
    propGamePhysics = new PropBool(T("Use physics engine"));
    propGamePhysics->value = &g_projCompile.usePhysics;
    propGame->properties.push_back(propGamePhysics);
    propGameSound = new PropBool(T("Use sound"));
    propGameSound->value = &g_projCompile.useSound;
    propGame->properties.push_back(propGameSound);
    // Esc (y el boton "atras" de Android): tildado cierra el juego, como siempre; destildado le llega al juego como
    // las teclas "escape" y "back" (para volver de un menu o pausar)
    propGameEsc = new PropBool(T("Esc closes the game"));
    propGameEsc->value = &g_projCompile.escapeQuits;
    propGame->properties.push_back(propGameEsc);
    // el permiso de la RED de este archivo para jugar en red (lo pregunta el editor al abrirlo; aca se cambia despues).
    // Antes estaba en la tarjeta Archivo
    propProjNet = new PropBool(T("Network access"));
    NetRefresh();
    propProjNet->value = &g_projNet;
    propProjNet->onChange = ActionProjNet;
    propGame->properties.push_back(propProjNet);
    // volumen del gameplay 0..100 (audio del juego): baja/sube en vivo (onChange aplica la ganancia al mixer).
    { PropFloat* pV = new PropFloat(T("Volume"), "%");
      pV->SetRange(0.0f, 100.0f); pV->integer = true;
      pV->fineStep = 1.0f; pV->thickStep = 10.0f; pV->dragStep = 1.0f;
      g_gameVolF = (float)g_projCompile.volume; pV->value = &g_gameVolF; pV->onChange = ActionGameVolume;
      propGame->properties.push_back(pV); }
    // resolucion del juego compilado (% de la pantalla: Android 2.3)
    { PropFloat* pR = new PropFloat(T("Resolution"), "%");
      pR->SetRange(25.0f, 100.0f); pR->integer = true;
      pR->fineStep = 5.0f; pR->thickStep = 25.0f; pR->dragStep = 1.0f;
      g_gameResF = (float)g_projCompile.resolution; pR->value = &g_gameResF; pR->onChange = ActionGameResolution;
      if (GameNoCompiler()) pR->value = NULL;   // (una fila de numero sin valor no ocupa lugar)
      propGame->properties.push_back(pR); }
    // modo debug: tildado = W3D_DEV_LOG=1 (log + ring + depurar()); destildado
    // (default) = produccion, W3D_DEV_LOG=0 (sin mensajes de debug ni ring)
    propGameDebug = new PropBool(T("Debug mode"));
    propGameDebug->value = &g_projCompile.debugMode;
    propGame->properties.push_back(propGameDebug);
    propGameCompile = new PropButton(T("Build game"), IconType::gamepad);
    propGameCompile->action = ActionCompileGame;
    propGame->properties.push_back(propGameCompile);
    // EDITOR WEB: compilar un juego necesita cmake / emcc / gradle EN LA MAQUINA, y el navegador no los tiene ni puede
    // correr programas: el boton fallaba siempre. Quedan las dos filas que tambien valen jugando adentro del editor
    // (con que escena arranca y el volumen); la configuracion de compilar viaja igual con el proyecto
    if (GameNoCompiler()) {
        PropButton* onlyCompile[] = { propGamePlat, propGameBackend, propGameVentMode, propGameOrient, propGameIcon,
                                       propGameAssets, propGameUID, propGameCompile };
        for (size_t k = 0; k < sizeof(onlyCompile) / sizeof(onlyCompile[0]); k++) onlyCompile[k]->hidden = true;
        // (las casillas sin valor no ocupan fila)
        propGamePhysics->value = NULL; propGameSound->value = NULL; propGameDebug->value = NULL;
    }
    GroupProperties.push_back(propGame);

    // ===== Tarjeta "Curva": las curvas elegidas en el timeline (pestania Animacion, entre Animacion y Keyframe) =====
    propCurve = new GroupPropertie(T("Curve"));
    propCurve->icon = (int)IconType::interp_bezier;
    propCurve->valueWidth = 0.55f;
    gCuInterp = new PropButton(T("Interpolation"));
    gCuInterp->button->dropdown = true; gCuInterp->button->caretMenu = true;
    gCuInterp->action = ActionCuBtnInterp;
    propCurve->properties.push_back(gCuInterp);
    gCuHandle = new PropButton(T("Handle Type"));
    gCuHandle->button->dropdown = true; gCuHandle->button->caretMenu = true;
    gCuHandle->action = ActionCuBtnHandle;
    propCurve->properties.push_back(gCuHandle);
    // (el Repetir antes / despues NO va aca: es un MODIFICADOR -Ciclos-, en la pestania Modificadores)
    GroupProperties.push_back(propCurve);

    // ===== Tarjeta "Keyframe": el keyframe elegido en el editor de curvas, con numeros exactos =====
    // Aparece SOLO cuando hay uno elegido. X = frame (entero), Y = valor. Los handles son puntos (offset desde el
    // keyframe) y solo se pueden tipear si el tipo los guarda (Free/Aligned); con los calculados quedan grises.
    // Con VARIOS elegidos: "N keyframes seleccionados", lo que no coincide se ve "-" y lo que se tipea va a todos.
    propKeyframe = new GroupPropertie(T("Keyframe"));
    propKeyframe->icon = (int)IconType::keyframe;   // el rombo, igual que el del timeline
    propKeyframe->valueWidth = 0.55f;
    { PropFloat* p1 = new PropFloat(T("Frame X"));
      p1->integer = true; p1->fineStep = 1.0f; p1->thickStep = 10.0f; p1->dragStep = 1.0f;
      p1->value = &g_kfFrame; p1->onChange = ActionKfFrame; gKfFrame = p1;
      propKeyframe->properties.push_back(p1); }
    { PropFloat* p1 = new PropFloat(T("Value Y"));
      p1->value = &g_kfValue; p1->onChange = ActionKfValue; gKfValue = p1;
      propKeyframe->properties.push_back(p1); }
    propKeyframe->properties.push_back(new PropGap(""));
    gKfInterp = new PropButton(T("Interpolation"));
    gKfInterp->button->dropdown = true; gKfInterp->button->caretMenu = true;
    gKfInterp->action = ActionKfBtnInterp;
    propKeyframe->properties.push_back(gKfInterp);
    gKfHandle = new PropButton(T("Handle Type"));
    gKfHandle->button->dropdown = true; gKfHandle->button->caretMenu = true;
    gKfHandle->action = ActionKfBtnHandle;
    propKeyframe->properties.push_back(gKfHandle);
    propKeyframe->properties.push_back(new PropGap(""));
    { PropFloat* p1 = new PropFloat(T("Left Handle X"));
      p1->value = &g_kfInDF; p1->onChange = ActionKfInDF; gKfInDF = p1;
      propKeyframe->properties.push_back(p1); }
    { PropFloat* p1 = new PropFloat("Y");
      p1->value = &g_kfInDV; p1->onChange = ActionKfInDV; gKfInDV = p1;
      propKeyframe->properties.push_back(p1); }
    { PropFloat* p1 = new PropFloat(T("Right Handle X"));
      p1->value = &g_kfOutDF; p1->onChange = ActionKfOutDF; gKfOutDF = p1;
      propKeyframe->properties.push_back(p1); }
    { PropFloat* p1 = new PropFloat("Y");
      p1->value = &g_kfOutDV; p1->onChange = ActionKfOutDV; gKfOutDV = p1;
      propKeyframe->properties.push_back(p1); }
    for (int side = 1; side >= 0; --side) {
        PropFloat* speed = new PropFloat(T(side ? "Incoming Speed" : "Outgoing Speed"));
        speed->onChange = side ? ActionKfSpeedIn : ActionKfSpeedOut;
        speed->dragStep = 0.01f;
        gKfSpeed[side] = speed;
        propKeyframe->properties.push_back(speed);
    }
    GroupProperties.push_back(propKeyframe);

    // tarjeta "Camara activa" (pestania Animacion): cual camara manda y los CORTES de la cinematica
    // [selector de camara] [rombo]: el rombo se pone VERDE al elegir otra camara (cambio sin guardar); un click
    // guarda el CORTE en el frame actual (mismo rombo y mismo idioma que las demas propiedades animables)
    propCamActive = new GroupPropertie(T("Active camera"));
    propCamActive->reserveKeyBtn = true;
    propActiveCamSel = new PropButton("", IconType::camera);
    propActiveCamSel->button->dropdown = true;
    propActiveCamSel->action = ActionActiveMenuCam;
    propActiveCamSel->animProp = AnimCamActive; propActiveCamSel->animComp = AnimX;
    propCamActive->properties.push_back(propActiveCamSel);
    propActiveCamKey = NULL;
    GroupProperties.push_back(propCamActive);

    // ---- STENCIL (pestania 10): lo mismo que la barra de pintura y mas (la posicion, el giro y el tamanio exactos) ----
    propStencil = new GroupPropertie(T("Stencil"));
    propStencil->labelsLeft = true;
    propStencilImg = new PropButton(T("Image"), IconType::texture);
    propStencilImg->withLabel = true; propStencilImg->button->dropdown = true; propStencilImg->action = ActionStencilImage;
    propStencilMix = new PropButton(T("Blend"));
    propStencilMix->withLabel = true; propStencilMix->button->dropdown = true; propStencilMix->action = ActionStencilMix;
    propStencilMove = new PropBool(T("Move"));
    propStencilMove->value = &StencilEditing(); propStencilMove->onChange = ActionStencilRedraw;
    propStencilX = new PropFloat(T("Position X"));
    propStencilX->value = &StencilTransform().cx; propStencilX->onChange = ActionStencilRedraw;
    propStencilX->fineStep = 0.01f; propStencilX->thickStep = 0.1f; propStencilX->dragStep = 0.002f;
    propStencilY = new PropFloat(T("Position Y"));
    propStencilY->value = &StencilTransform().cy; propStencilY->onChange = ActionStencilRedraw;
    propStencilY->fineStep = 0.01f; propStencilY->thickStep = 0.1f; propStencilY->dragStep = 0.002f;
    stencilRotDeg = 0.0f; stencilRotLast = 0.0f;
    propStencilRot = new PropFloat(T("Rotation"), "°");
    propStencilRot->value = &stencilRotDeg; propStencilRot->onChange = ActionStencilRot;
    propStencilRot->fineStep = 1.0f; propStencilRot->thickStep = 15.0f; propStencilRot->dragStep = 0.5f;
    propStencilSize = new PropFloat(T("Size"));
    propStencilSize->value = &StencilTransform().height; propStencilSize->onChange = ActionStencilRedraw;
    propStencilSize->SetRange(0.01f, 50.0f);
    propStencilSize->fineStep = 0.01f; propStencilSize->thickStep = 0.1f; propStencilSize->dragStep = 0.005f;
    propStencilOpacity = new PropFloat(T("Opacity"));
    propStencilOpacity->value = &StencilOpacity(); propStencilOpacity->onChange = ActionStencilRedraw;
    propStencilOpacity->SetRange(0.0f, 1.0f);
    propStencilOpacity->fineStep = 0.05f; propStencilOpacity->thickStep = 0.1f; propStencilOpacity->dragStep = 0.005f;
    propStencilReset = new PropButton(T("Reset"));
    propStencilReset->action = ActionStencilReset;
    stencilRowsFull = false;
    propStencil->properties.push_back(propStencilImg);   // (las demas, con un stencil puesto: UpdateTabs)
    GroupProperties.push_back(propStencil);

    BuildExportGroup();

    // ===== tarjeta "Ajustes" (ABAJO DE TODO en la pestania Render): el config.start editable desde adentro =====
    propSettings = new GroupPropertie(T("Settings"));
    propSettings->valueWidth = 0.62f;
    // la VERSION (fecha + hora de compilacion): asi se sabe que build se esta usando (en la web, si el navegador
    // ya cargo la nueva)
    { extern const char* W3dVersionBuild();
      propSettings->properties.push_back(new PropLabel(std::string(T("Version")) + " " + W3dVersionBuild())); }

    propSettingsLanguage = new PropButton(T("Language"));   // label a la izquierda, el valor a la derecha
    propSettingsLanguage->withLabel = true;
    propSettingsLanguage->button->text = W3dLanguageName(g_language);
    propSettingsLanguage->button->dropdown = true;
    propSettingsLanguage->action = ActionMenuLanguage;
    propSettings->properties.push_back(propSettingsLanguage);

    propSettingsTheme = new PropButton(T("Theme"));
    propSettingsTheme->withLabel = true;
    propSettingsTheme->button->text = SettingsThemeText();
    propSettingsTheme->button->dropdown = true;
    propSettingsTheme->action = ActionMenuTheme;
    propSettings->properties.push_back(propSettingsTheme);
#ifdef _WIN32
    propSettingsTitleBar = new PropButton(T("Title bar"));
    propSettingsTitleBar->withLabel = true;
    propSettingsTitleBar->button->dropdown = true;
    propSettingsTitleBar->button->text = TitleBarThemeLabel(g_windowsTitleBarTheme);
    propSettingsTitleBar->action = ActionMenuTitleBar;
    propSettings->properties.push_back(propSettingsTitleBar);
#endif

    { PropBool* pm = new PropBool(T("Mipmaps"));   // global del EDITOR (el proyecto puede pisarlo)
      pm->value = &cfg.mipmaps;
      pm->onChange = ActionMipmapsEditor;
      propSettings->properties.push_back(pm); }

    { PropBool* live = new PropBool(T("Live texture modifiers"));
      live->value = &cfg.liveTextureModifiers;
      live->onChange = ActionLiveTextureModifiers;
      propSettings->properties.push_back(live); }

    propSettingsBackend = new PropButton(T("Graphics"));
    propSettingsBackend->withLabel = true;
    propSettingsBackend->button->text = TextBackend();
    propSettingsBackend->button->dropdown = true;
    propSettingsBackend->action = ActionMenuBackend;
    propSettings->properties.push_back(propSettingsBackend);

    propSettingsAntialias = new PropButton(T("Viewport antialiasing"));
    propSettingsAntialias->withLabel = true;
    propSettingsAntialias->button->dropdown = true;
    propSettingsAntialias->action = ActionMenuViewportAA;
    propSettings->properties.push_back(propSettingsAntialias);

    propSettingsSkin = new PropButton(T("Skin resources"));
    propSettingsSkin->withLabel = true;
    propSettingsSkin->button->text = cfg.SkinName;
    propSettingsSkin->button->dropdown = true;
    propSettingsSkin->action = ActionMenuSkin;
    { std::vector<std::string> skins; W3dListSkins(skins); propSettingsSkin->hidden = skins.size() < 2; }
    propSettings->properties.push_back(propSettingsSkin);

    propSettingsLogs = new PropButton(T("Logs"));
    propSettingsLogs->withLabel = true;
    propSettingsLogs->button->text = T(LogsLabel(cfg.logs));
    propSettingsLogs->button->dropdown = true;
    propSettingsLogs->action = ActionMenuLogs;
    propSettings->properties.push_back(propSettingsLogs);

    // EL TECLADO EN PANTALLA: destildado = los de Whisk3D en todos lados (texto y numeros); tildado = el del sistema
    { PropBool* pk = new PropBool(T("Use system keyboard"));
      pk->value = &cfg.keyboardSystem;
      pk->onChange = ActionKeyboardSystem;
#ifdef W3D_SYMBIAN
      delete pk;   // (el N95 no tiene teclado del sistema en pantalla: la fila no va; PropBool no tiene 'oculto')
#else
      propSettings->properties.push_back(pk);
#endif
    }

    // RAIZ DEL REPO para Compilar: solo hace falta cuando el editor corre INSTALADO (sin el repo al lado).
    // El que compila juegos pega aca la ruta a la carpeta del repo (la que tiene libs/Whisk3DCore) y con
    // "Save Changes" queda guardada en el config. Vacio = el editor la busca sola subiendo de carpetas.
    propSettingsRepo = new PropText(T("Repo"), cfg.repoPath.c_str());
    propSettingsRepo->hidden = GameNoCompiler();
    propSettings->properties.push_back(propSettingsRepo);

    // el NOMBRE de este dispositivo en la red: el que ven los demas al buscar partidas (por defecto, el del equipo).
    // Se guarda al tipearlo (network.txt, junto a los permisos de la red)
    propSettingsDevice = new PropText(T("Device name"), NetDevice().c_str());
#ifdef __EMSCRIPTEN__
    propSettingsDevice->hidden = true;   // el navegador no juega en red (W3dRed sin red): el nombre no lo ve nadie
#endif
    propSettings->properties.push_back(propSettingsDevice);

    // la ESCALA del editor, en vivo (x1 = N95, x3 = default PC)
    { PropFloat* pe = new PropFloat(T("Scale"), "x");
      g_settingsScale = (float)(cfg.scale > 0 ? cfg.scale : 3);
      pe->SetRange(1.0f, 6.0f); pe->integer = true;
      pe->value = &g_settingsScale;
      pe->onChange = ActionScaleEditor;
      propSettings->properties.push_back(pe); }

    // ATAJOS DE TECLADO: la ventana para reasignarlos (se guardan solos en shortcuts.start, no hace falta "Save Changes")
    { PropButton* pbAt = new PropButton(T("Keyboard Shortcuts..."));
      pbAt->action = OpenShortcutsPopup;
      propSettings->properties.push_back(pbAt); }

    { PropButton* pbSave = new PropButton(T("Save Changes"), IconType::save);
      pbSave->action = ActionSaveConfig;
      propSettings->properties.push_back(pbSave); }

    GroupProperties.push_back(propSettings);   // ULTIMA -> queda abajo de todo

    // pestana TRANSFORMAR (icono del modo de seleccion, tab 5): tarjeta "Transform Mesh" (posicion
    // X/Y/Z del centro de la seleccion, editable -> traslada rigido; antes vivia en la pestania
    // Vertices) + tarjeta "Transform UV" (centro X/Y de los UVs de ESA MISMA seleccion; editar
    // los campos mueve los UVs con el undo liviano de UV). Solo en Edit Mode con algo seleccionado.
    propEditItem = new GroupPropertie(T("Transform Mesh"));
    { PropFloat* px = new PropFloat("X"); px->value = &editPosX; px->onChange = ActionEditPos; propEditItem->properties.push_back(px);
      PropFloat* py = new PropFloat("Y"); py->value = &editPosY; py->onChange = ActionEditPos; propEditItem->properties.push_back(py);
      PropFloat* pz = new PropFloat("Z"); pz->value = &editPosZ; pz->onChange = ActionEditPos; propEditItem->properties.push_back(pz); }
    propEditItem->properties.push_back(new PropLabel(T("No average direction"), true));
    GroupProperties.push_back(propEditItem);
    propUVTransform = new GroupPropertie(T("Transform UV"));
    { PropFloat* pu = new PropFloat("X"); pu->value = &uvPosU; pu->onChange = ActionEditUV; propUVTransform->properties.push_back(pu);
      PropFloat* pv = new PropFloat("Y"); pv->value = &uvPosV; pv->onChange = ActionEditUV; propUVTransform->properties.push_back(pv); }
    GroupProperties.push_back(propUVTransform);

    // pestaña VERTICES (icono mesh): TARJETAS. Las listas REUSAN PropListMeshParts (con scroll, resize, etc., el
    // MISMO componente que el selector de mesh part) en modo 4 (vertex groups) / 1 (uvmaps) / 2 (colors).
    // "Vertex Groups" va PRIMERA: es la mas importante (huesos del rig, pesos para deformar la malla).
    propVertexGroups = new GroupPropertie(T("Vertex Groups"));
    propListVertGroups = new PropListMeshParts(T("Vertex Groups")); propListVertGroups->mode = 4;
    propListVertGroups->opDelete = ActionGroupVert; propListVertGroups->opRename = ActionRenameGroup;
    propListVertGroups->SetCollectionActions(ActionVertGroupUp, ActionVertGroupDown, ActionGroupVert, ActionVertAddGroup, ActionVertDuplicateGroup);
    propListVertGroups->sideBtn[3]->help = "Add Vertex Group";
    propListVertGroups->opReadOnly = MeshCollectionReadOnly;
    propListVertGroups->AddExtra("Assign", ActionVertGroupAssign, (int)IconType::mesh, true);
    propListVertGroups->AddExtra("Remove", ActionVertGroupRemove, (int)IconType::mesh, true);
    propListVertGroups->AddExtra("Select", ActionVertGroupSelect, (int)IconType::selection, true);
    propListVertGroups->AddExtra("Deselect", ActionVertGroupDeselect, (int)IconType::selection, true);
    propVertexGroups->properties.push_back(propListVertGroups);
    PropButton* pbAddGrp = new PropButton(T("Add Vertex Group"), IconType::mesh);
    pbAddGrp->action = ActionVertAddGroup; pbAddGrp->hidden = !kCollectionButtonRows;
    propVertexGroups->properties.push_back(pbAddGrp);
    propBtnAddVG = pbAddGrp;
    propBtnRenameGroup = new PropButton(T("Rename"), -1); // renombra el grupo activo (nombre unico por malla)
    propBtnRenameGroup->action = ActionRenameGroup;
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propVertexGroups->properties.push_back(propBtnRenameGroup);
#endif

    // fila Delete | Move Up | Move Down (Delete si hay >=1; Move si hay >=2)
    // fila Assign | Remove: los VERTICES seleccionados en Edit Mode entran (peso 1) o salen del
    // grupo activo. Es LA operacion que faltaba para armar un vertex group sin pincel.
    propRowGroupAssign = new PropButtonRow();
    propRowGroupAssign->Add(T("Assign"), ActionVertGroupAssign);
    propRowGroupAssign->Add(T("Remove"), ActionVertGroupRemove);
    propVertexGroups->properties.push_back(propRowGroupAssign);
    // fila Select | Deselect: el camino inverso (ver que agarra el grupo)
    propRowGroupSel = new PropButtonRow();
    propRowGroupSel->Add(T("Select"),   ActionVertGroupSelect);
    propRowGroupSel->Add(T("Deselect"), ActionVertGroupDeselect);
    propVertexGroups->properties.push_back(propRowGroupSel);
    propRowGroupOps = new PropButtonRow();
    propRowGroupOps->Add(T("Delete"),    ActionGroupVert);
    propRowGroupOps->Add(T("Move Up"),   ActionVertGroupUp);
    propRowGroupOps->Add(T("Move Down"), ActionVertGroupDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propVertexGroups->properties.push_back(propRowGroupOps);
#endif

    GroupProperties.push_back(propVertexGroups);

    // "UV Groups": la OTRA entidad de pesos (por CORNER; la pinta el editor UV y la bindea por
    // nombre el armature 2D). Va en la MISMA pestania Vertices, JUSTO DEBAJO de Vertex Groups:
    // es donde el usuario ya viene a administrar los datos de la malla (UV maps / color / grupos),
    // esta siempre disponible (la pestania del armature 2D solo existe editando huesos) y tenerlas
    // pegadas hace obvio que son dos cosas distintas. Mismo patron de tarjeta que Vertex Groups.
    propUVGroups = new GroupPropertie(T("UV Groups"));
    propListUVGroups = new PropListMeshParts(T("UV Groups")); propListUVGroups->mode = 9;
    propListUVGroups->opDelete = ActionGroupUV; propListUVGroups->opRename = ActionRenameUVGroup;
    propListUVGroups->SetCollectionActions(ActionUVGroupUp, ActionUVGroupDown, ActionGroupUV, ActionUVAddGroup, ActionUVGroupDuplicate);
    propListUVGroups->sideBtn[3]->help = "Add UV Group";
    propListUVGroups->opReadOnly = MeshCollectionReadOnly;
    propUVGroups->properties.push_back(propListUVGroups);
    PropButton* pbAddUVGrp = new PropButton(T("Add UV Group"), IconType::mesh);
    pbAddUVGrp->action = ActionUVAddGroup; pbAddUVGrp->hidden = !kCollectionButtonRows;
    propUVGroups->properties.push_back(pbAddUVGrp);
    propBtnAddUVG = pbAddUVGrp;
    propBtnRenameUVGroup = new PropButton(T("Rename"), -1);
    propBtnRenameUVGroup->action = ActionRenameUVGroup;
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propUVGroups->properties.push_back(propBtnRenameUVGroup);
#endif

    // MISMAS dos filas que Vertex Groups (mismo orden y mismos labels), pero POR CORNER y sobre
    // la seleccion del editor UV: se aprende una vez y sirve para las dos tarjetas.
    propRowUVGroupAssign = new PropButtonRow();
    propRowUVGroupAssign->Add(T("Assign"), ActionUVGroupAssign);
    propRowUVGroupAssign->Add(T("Remove"), ActionUVGroupRemove);
    propUVGroups->properties.push_back(propRowUVGroupAssign);
    propRowUVGroupSel = new PropButtonRow();
    propRowUVGroupSel->Add(T("Select"),   ActionUVGroupSelect);
    propRowUVGroupSel->Add(T("Deselect"), ActionUVGroupDeselect);
    propUVGroups->properties.push_back(propRowUVGroupSel);
    propRowUVGroupOps = new PropButtonRow();
    propRowUVGroupOps->Add(T("Delete"),    ActionGroupUV);
    propRowUVGroupOps->Add(T("Move Up"),   ActionUVGroupUp);
    propRowUVGroupOps->Add(T("Move Down"), ActionUVGroupDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propUVGroups->properties.push_back(propRowUVGroupOps);
#endif

    GroupProperties.push_back(propUVGroups);

    // ===== pestania ARMATURE: tarjeta "Animation" (lista de clips del esqueleto + Add / Rename / Delete / Move) =====
    // MISMO componente que la lista de vertex groups (PropListMeshParts), pero en modo 5 (lee arm->animations).
    propArmAnim = new GroupPropertie(T("Animation"));
    propListAnims = new PropListMeshParts(T("Animation")); propListAnims->mode = 5;
    propListAnims->opDelete = ActionAnimDel; propListAnims->opRename = ActionRenameAnim;
    propListAnims->opUpload = ActionAnimUp; propListAnims->opLower = ActionAnimDown;
    propListAnims->AddExtra("Duplicate", ActionAnimDup, (int)IconType::copy, false);
    propArmAnim->properties.push_back(propListAnims);
    PropButton* pbAddAnim = new PropButton(T("New Animation"), IconType::armature); // crea un clip vacio en pose reset
    pbAddAnim->action = ActionAnimAdd;
    propArmAnim->properties.push_back(pbAddAnim);
    propBtnDupAnim = new PropButton(T("Duplicate"), IconType::copy); // duplica el clip activo (se oculta sin clips)
    propBtnDupAnim->action = ActionAnimDup;
    propArmAnim->properties.push_back(propBtnDupAnim);
    propBtnRenameAnim = new PropButton(T("Rename"), -1); // renombra el clip activo (nombre unico por armature)
    propBtnRenameAnim->action = ActionRenameAnim;
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propArmAnim->properties.push_back(propBtnRenameAnim);
#endif

    // fila Delete | Move Up | Move Down (Delete si hay >=1; Move si hay >=2)
    propRowAnimOps = new PropButtonRow();
    propRowAnimOps->Add(T("Delete"),    ActionAnimDel);
    propRowAnimOps->Add(T("Move Up"),   ActionAnimUp);
    propRowAnimOps->Add(T("Move Down"), ActionAnimDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propArmAnim->properties.push_back(propRowAnimOps);
#endif

    propArmDisplay=new GroupPropertie(T("Armature"));
    propDisplayAs=new PropButton(T("Display As"));
    propDisplayAs->withLabel=true; propDisplayAs->button->dropdown=true; propDisplayAs->action=MenuArmDisplay;
    propArmDisplay->properties.push_back(propDisplayAs);
    GroupProperties.push_back(propArmDisplay);

    // ===== pestania ARMATURE: tarjeta "Bones": lista de huesos + Name editable + Parent desplegable
    // + pos/rot/scale (pose) del hueso activo =====
    propArmBones = new GroupPropertie(T("Bones"));
    propListBones = new PropListMeshParts(T("Bones")); propListBones->mode = 6; // lee arm->bones (mismo componente de lista)
    propArmBones->properties.push_back(propListBones);
    PropBool* multi=new PropBool(T("Multiple Selection")); multi->value=&g_boneMulti;
    propArmBones->properties.push_back(multi);
    propBoneShape=new PropButton(T("Custom Shape")); propBoneShape->withLabel=true;
    propBoneShape->button->dropdown=true; propBoneShape->action=MenuBoneShape;
    propArmBones->properties.push_back(propBoneShape);
    propBoneShapeScale=new PropFloat(T("Shape Scale")); propBoneShapeScale->value=&g_shapeScale;
    propBoneShapeScale->SetRange(.001f,1000000.f); propBoneShapeScale->onBeforeChange=BeforeShapeScale;
    propBoneShapeScale->onChange=SetBoneScale; propArmBones->properties.push_back(propBoneShapeScale);
    // fila "Name": cuadro editable inline (patron del Name del objeto). Al confirmar renombra el hueso
    // Y su vertex group asociado (SyncBoneName -> BoneRename; binding por nombre).
    propBoneName = new PropText(T("Name"), "");
    propArmBones->properties.push_back(propBoneName);
    // fila "Parent": desplegable con "None" + los huesos validos (sin el propio ni sus descendientes)
    propBoneParent = new PropButton(T("Parent"));
    propBoneParent->withLabel = true;
    propBoneParent->button->dropdown = true;
    propBoneParent->action = ActionMenuBoneParent;
    propArmBones->properties.push_back(propBoneParent);
    // fila "Connected": soldadura head-del-hijo <-> tail-del-padre. Nace TILDADA para los huesos
    // creados por extrude (el flag arranca en true). Se oculta si el hueso no tiene padre.
    propBoneConnected = new PropBool(T("Connected"));
    propBoneConnected->value = &g_boneConnected;
    propBoneConnected->onChange = ActionBoneConnected;
    propArmBones->properties.push_back(propBoneConnected);
    const char* const poseNames[]={"Pos X","Pos Y","Pos Z","Rot X","Rot Y","Rot Z","Scale X","Scale Y","Scale Z"};
    void (*const poseActions[])()={SetBonePoseValue<0>,SetBonePoseValue<1>,SetBonePoseValue<2>,SetBonePoseValue<3>,SetBonePoseValue<4>,SetBonePoseValue<5>,SetBonePoseValue<6>,SetBonePoseValue<7>,SetBonePoseValue<8>};
    for (int i=0;i<9;++i) {
        PropFloat* row=propBoneTransform[i]=new PropFloat(T(poseNames[i]));
        row->onChange=poseActions[i]; row->onBeforeChange=BeforeBonePose;
        propArmBones->properties.push_back(row);
    }
    { // SPRING BONE: casilla + parametros (VRM). Cada fila se oculta (value=NULL) si no hay hueso activo o el rig no es glTF.
      g_pSpOn = new PropBool(T("Spring Bone")); g_pSpOn->value = &g_spOn; g_pSpOn->onChange = SetSpringField<-1>;
      propArmBones->properties.push_back(g_pSpOn);
      struct R { const char* n; float* v; float lo, hi, step; };
      R rr[] = { {"Stiffness", &g_spStiff, 0.0f, 4.0f, 0.01f}, {"Drag", &g_spDrag, 0.0f, 1.0f, 0.005f},
                 {"Gravity", &g_spGrav, 0.0f, 2.0f, 0.005f}, {"Hit Radius", &g_spHit, 0.0f, 0.5f, 0.001f},
                 {"Collider Radius", &g_spColR, 0.0f, 1.0f, 0.001f}, {"Collider At", &g_spColAt, 0.0f, 1.0f, 0.01f},
                 {"Gravity Dir X", &g_spGX, -1.0f, 1.0f, 0.01f}, {"Gravity Dir Y", &g_spGY, -1.0f, 1.0f, 0.01f},
                 {"Gravity Dir Z", &g_spGZ, -1.0f, 1.0f, 0.01f} };
      for (size_t q = 0; q < sizeof(rr) / sizeof(rr[0]); q++) {
          PropFloat* f = new PropFloat(T(rr[q].n)); f->value = rr[q].v; void (*const actions[])()={SetSpringField<0>,SetSpringField<1>,SetSpringField<2>,SetSpringField<3>,SetSpringField<4>,SetSpringField<5>,SetSpringField<6>,SetSpringField<7>,SetSpringField<8>};
          f->onChange=actions[q];
          f->hasRange = true; f->minVal = rr[q].lo; f->maxVal = rr[q].hi; f->dragStep = rr[q].step;
          f->slider = true; f->fineStep = rr[q].step * 2.0f; f->defaultValue = (q == 1) ? 0.4f : (q == 0 ? 1.0f : (q == 3 ? 0.02f : (q == 7 ? -1.0f : 0.0f)));
          propArmBones->properties.push_back(f); g_pSpF[q] = f;
      }
      PropButton* cb = new PropButton(T("Spring: Apply to Children"), -1); cb->action = ActionSpringChildren;
      propArmBones->properties.push_back(cb); g_pSpChildren = cb;
      PropButton* rb = new PropButton(T("Reset Springs"), -1); rb->action = ActionSpringReset;
      propArmBones->properties.push_back(rb); g_pSpReset = rb;
    }
    GroupProperties.push_back(propArmBones);

    // ===== tarjeta "ARMATURE 2D" (huesos 2D del mesh): lista + Name inline + Parent desplegable +
    // Pos de lo seleccionado (y Rotation/Scale de la POSE 2D). Solo visible mientras un editor UV
    // esta en Edit Bones/Pose (ver Bones2DMeshUI / UpdateTabs). =====
    propBones2D = new GroupPropertie(T("Armature") + std::string(" 2D"));
    // lista de ARMATURES 2D (arriba de todo: dice CUAL se esta editando) + Add / Rename / Delete
    propListArm2Ds = new PropListMeshParts(T("Armature") + std::string(" 2D")); propListArm2Ds->mode = 10;
    propBones2D->properties.push_back(propListArm2Ds);
    { PropButtonRow* row = new PropButtonRow();
      row->Add(T("Add"),    ActionArm2DAdd);
      row->Add(T("Delete"), ActionArm2DDel);
      propBones2D->properties.push_back(row); }
    propBtnRenameArm2D = new PropButton(T("Rename"), -1);
    propBtnRenameArm2D->action = ActionRenameArm2D;
    propBones2D->properties.push_back(propBtnRenameArm2D);
    propListBones2D = new PropListMeshParts(T("Bones")); propListBones2D->mode = 8; // huesos del armature ACTIVO
    propBones2D->properties.push_back(propListBones2D);
    // fila "Name": renombra el hueso Y su vertex group homonimo (SyncBoneName2D)
    propBone2DName = new PropText(T("Name"), "");
    propBones2D->properties.push_back(propBone2DName);
    // fila "Parent": desplegable None + huesos validos (sin ciclos)
    propBone2DParent = new PropButton(T("Parent"));
    propBone2DParent->withLabel = true;
    propBone2DParent->button->dropdown = true;
    propBone2DParent->action = ActionMenuBone2DParent;
    propBones2D->properties.push_back(propBone2DParent);
    // fila "Connected" (mismo flag y semantica que la tarjeta Bones del 3D): tildada por defecto
    // en los huesos nacidos por extrude; oculta si el hueso no tiene padre.
    propBone2DConnected = new PropBool(T("Connected"));
    propBone2DConnected->value = &g_b2dConnected;
    propBone2DConnected->onChange = ActionBone2DConnected;
    propBones2D->properties.push_back(propBone2DConnected);
    // filas DE ESTE PANEL (miembros): UpdateTabs refresca las suyas, no las de otro panel
    propBone2DPosX = new PropFloat(T("Pos X")); propBone2DPosX->value = &g_b2dPosX; propBone2DPosX->onChange = ActionBone2DPos;
    propBones2D->properties.push_back(propBone2DPosX);
    propBone2DPosY = new PropFloat(T("Pos Y")); propBone2DPosY->value = &g_b2dPosY; propBone2DPosY->onChange = ActionBone2DPos;
    propBones2D->properties.push_back(propBone2DPosY);
    propBone2DRot  = new PropFloat(T("Rotation")); propBone2DRot->value = NULL; propBone2DRot->onChange = ActionBone2DPose;
    propBones2D->properties.push_back(propBone2DRot);
    propBone2DSclX = new PropFloat(T("Scale X")); propBone2DSclX->value = NULL; propBone2DSclX->onChange = ActionBone2DPose;
    propBones2D->properties.push_back(propBone2DSclX);
    propBone2DSclY = new PropFloat(T("Scale Y")); propBone2DSclY->value = NULL; propBone2DSclY->onChange = ActionBone2DPose;
    propBones2D->properties.push_back(propBone2DSclY);
    GroupProperties.push_back(propBones2D);

    propUVMaps = new GroupPropertie(T("UV Maps"));
    propListUV = new PropListMeshParts(T("UV Maps")); propListUV->mode = 1;
    propListUV->opDelete = ActionUVMapVert; propListUV->opRename = ActionRenameUVMap;
    propListUV->SetCollectionActions(ActionVertUVMapUp, ActionVertUVMapDown, ActionUVMapVert, ActionVertAddUVMap, ActionVertDuplicateUVMap);
    propListUV->sideBtn[3]->help = "Add UV Map";
    propListUV->opReadOnly = MeshCollectionReadOnly; propListUV->minItems = 1;
    propUVMaps->properties.push_back(propListUV);
    PropButton* pbAddUV = new PropButton(T("Add UV Map"), IconType::mesh);
    pbAddUV->action = ActionVertAddUVMap; pbAddUV->hidden = !kCollectionButtonRows;
    propUVMaps->properties.push_back(pbAddUV);
    propBtnAddUV = pbAddUV;
    propBtnRenameUV = new PropButton(T("Rename"), -1); // renombra la UV map activa (nombre unico por malla)
    propBtnRenameUV->action = ActionRenameUVMap;
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propUVMaps->properties.push_back(propBtnRenameUV);
#endif

    // fila Delete | Move Up | Move Down (toda la fila oculta con 1 sola UV map)
    propRowUVOps = new PropButtonRow();
    propRowUVOps->Add(T("Delete"),    ActionUVMapVert);
    propRowUVOps->Add(T("Move Up"),   ActionVertUVMapUp);
    propRowUVOps->Add(T("Move Down"), ActionVertUVMapDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propUVMaps->properties.push_back(propRowUVOps);
#endif

    GroupProperties.push_back(propUVMaps);

    propColorLayers = new GroupPropertie(T("Color"));
    propListColor = new PropListMeshParts(T("Color")); propListColor->mode = 2;
    propListColor->opDelete = ActionColorVert; propListColor->opRename = ActionRenameColor;
    propListColor->SetCollectionActions(ActionVertColorUp, ActionVertColorDown, ActionColorVert, ActionVertAddColor, ActionVertDuplicateColor);
    propListColor->sideBtn[3]->help = "Add Color Layer";
    propListColor->opReadOnly = MeshCollectionReadOnly; propListColor->minItems = 1;
    propColorLayers->properties.push_back(propListColor);
    PropButton* pbAddCol = new PropButton(T("Add Color Layer"), IconType::mesh);
    pbAddCol->action = ActionVertAddColor; pbAddCol->hidden = !kCollectionButtonRows;
    propColorLayers->properties.push_back(pbAddCol);
    propBtnAddCol = pbAddCol;
    propBtnColorMode = new PropButton(T("Color Mode"), IconType::mesh);
    propBtnColorMode->action = ActionVertColorMode; propBtnColorMode->hidden = !kCollectionButtonRows;
    propColorLayers->properties.push_back(propBtnColorMode);
    propBtnRenameColor = new PropButton(T("Rename"), -1); // renombra la capa de color activa (nombre unico)
    propBtnRenameColor->action = ActionRenameColor;
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propColorLayers->properties.push_back(propBtnRenameColor);
#endif

    // fila Delete | Move Up | Move Down (toda la fila oculta con 1 sola capa de color)
    propRowColorOps = new PropButtonRow();
    propRowColorOps->Add(T("Delete"),    ActionColorVert);
    propRowColorOps->Add(T("Move Up"),   ActionVertColorUp);
    propRowColorOps->Add(T("Move Down"), ActionVertColorDown);
#ifdef W3D_SYMBIAN   // (con teclado y sin mouse: los botones de siempre; en el resto, el tacho, el menu y el arrastre de la lista)
    propColorLayers->properties.push_back(propRowColorOps);
#endif

    GroupProperties.push_back(propColorLayers);

    // (la vieja tarjeta "Vertex Animation (coming soon)" se fue: las animaciones
    // del objeto -incluida la vertex anim- viven en la tarjeta "Animacion" de la
    // pestania Objeto, que es lo que corresponde)

    BuildMeshModifierGroups();
    BuildVideoModifiersPanel(*this);
    BuildAudioModifiersPanel(*this);
    BuildTextureModifierPanel(*this);

    // ===== MODIFICADORES DE CURVA (pestania Modifiers): la pila de la curva activa del timeline + el elegido =====
    propCurveMods = new GroupPropertie(T("Curve Modifiers"));
    propCurveMods->icon = (int)IconType::interp_bezier;
    propCurveMods->valueWidth = 0.30f;
    propListCurveMods = new PropListMeshParts(T("Modifiers"));
    propListCurveMods->mode = 16;
    propListCurveMods->SetCollectionActions(ActionCmUpload, ActionCmLower, ActionCmRemove, ActionCmAdd);
    propCurveMods->properties.push_back(propListCurveMods);
    gCmRowAdd = new PropButtonRow();
    { Button* b = gCmRowAdd->Add(T("Add"), ActionCmAdd, (int)IconType::plus); if (b) { b->dropdown = true; b->visible = false; } }
    propCurveMods->properties.push_back(gCmRowAdd);
    GroupProperties.push_back(propCurveMods);
    propCurveModProps = new GroupPropertie(T("Modifier"));
    propCurveModProps->valueWidth = 0.55f;
    gCmOn = CmBool(propCurveModProps, "Enabled");
    // Cycles
    gCmPrevMode    = CmButton(propCurveModProps, "Before Mode", ActionCmPrevMode);
    gCmPrevCount   = CmFloat(propCurveModProps, "Repeats", 0.0f, 100000.0f, 1.0f, 10.0f, 0.2f, true);
    gCmOffsetMode  = CmButton(propCurveModProps, "After Mode", ActionCmOffsetMode);
    gCmOffsetCount = CmFloat(propCurveModProps, "Repeats", 0.0f, 100000.0f, 1.0f, 10.0f, 0.2f, true);
    // Noise
    gCmMix    = CmButton(propCurveModProps, "Blend Type", ActionCmMix);
    gCmScale  = CmFloat(propCurveModProps, "Scale", -100000.0f, 100000.0f, 0.1f, 1.0f, 0.01f);
    gCmForce  = CmFloat(propCurveModProps, "Strength", -100000.0f, 100000.0f, 0.1f, 1.0f, 0.01f);
    gCmOffset = CmFloat(propCurveModProps, "Offset", -100000.0f, 100000.0f, 1.0f, 10.0f, 0.1f);
    gCmPhase  = CmFloat(propCurveModProps, "Phase", -100000.0f, 100000.0f, 0.1f, 1.0f, 0.01f);
    gCmProf   = CmFloat(propCurveModProps, "Depth", 0.0f, 16.0f, 1.0f, 1.0f, 0.1f, true);
    gOldCm    = CmBool(propCurveModProps, "Legacy Noise");
    gCmLac    = CmFloat(propCurveModProps, "Lacunarity", 0.0f, 100.0f, 0.1f, 1.0f, 0.01f);
    gCmRug    = CmFloat(propCurveModProps, "Roughness", 0.0f, 100.0f, 0.05f, 0.5f, 0.005f);
    // Stepped
    gCmStep     = CmFloat(propCurveModProps, "Step Size", -100000.0f, 100000.0f, 1.0f, 5.0f, 0.1f);
    gCmStepOfs  = CmFloat(propCurveModProps, "Offset", -100000.0f, 100000.0f, 1.0f, 10.0f, 0.1f);
    gCmUseStart = CmBool(propCurveModProps, "Use Start Frame");
    gCmStart    = CmFloat(propCurveModProps, "Start Frame", -1000000.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    gCmUseEnd   = CmBool(propCurveModProps, "Use End Frame");
    gCmEnd      = CmFloat(propCurveModProps, "End Frame", -1000000.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    // Smooth
    gCmSigma = CmFloat(propCurveModProps, "Sigma", 0.01f, 10.0f, 0.01f, 0.1f, 0.005f);
    gCmWidth = CmFloat(propCurveModProps, "Filter Width", 1.0f, 64.0f, 1.0f, 2.0f, 0.2f, true);
    // de todos: influencia y rango de frames
    propCurveModProps->properties.push_back(new PropGap(""));
    gCmUseInf   = CmBool(propCurveModProps, "Use Influence");
    gCmInf      = CmFloat(propCurveModProps, "Influence", 0.0f, 1.0f, 0.05f, 0.25f, 0.005f);
    gCmUseRange = CmBool(propCurveModProps, "Restrict Frame Range");
    gCmRStart = CmFloat(propCurveModProps, "Start", -1000000.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    gCmREnd   = CmFloat(propCurveModProps, "End", -1000000.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    gCmMIn    = CmFloat(propCurveModProps, "Blend In", 0.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    gCmMOut   = CmFloat(propCurveModProps, "Blend Out", 0.0f, 1000000.0f, 1.0f, 10.0f, 0.2f);
    GroupProperties.push_back(propCurveModProps);
    curveRows = CfCapture();   // las filas de Keyframe / Curva / Modificadores de curva de ESTE panel

    // Restricciones de objeto y hueso usan los controles de lista de los modificadores.
    propConstraints = new GroupPropertie(T("Constraints"));
    propConstraints->valueWidth = 0.30f;
    propListConstraints = new PropListMeshParts(T("Constraints"));
    propListConstraints->mode = 11;                            // 11 = stack de constraints (Object::constraints)
    propListConstraints->SetStackActions(ActionConstraintUp, ActionConstraintDown, ActionRemoveConstraint, true);
    propConstraints->properties.push_back(propListConstraints); // [0] selector
    propRowConstraint = new PropButtonRow();
    Button* bAddConstraint = propRowConstraint->Add(T("Add"), ActionMenuAddConstraint, (int)IconType::plus);
    bAddConstraint->dropdown = true;
    propConstraints->properties.push_back(propRowConstraint);
    // (aca vivia un parrafo que explicaba que la pestania Objeto muestra la transform BASE. LO
    //  SACO EL DUENO: "quita todo el texto de la pestania de objeto muestra bla bla bla. ocupa
    //  espacio valiosisimo". Es cierto: era un parrafo de 2 renglones SIEMPRE visible, en un panel
    //  angosto que ademas tiene que entrar en un N95. Lo que explicaba sigue documentado donde
    //  importa -en W3dConstraint.h y en la regla EFECTIVA/BASE de Objects.h-, y ahora ademas se
    //  puede APAGAR el constraint en Edit Mode -ver "Show in Edit Mode"-, que era el momento en el
    //  que la diferencia molestaba de verdad.)
    GroupProperties.push_back(propConstraints);

    // ===== 2da tarjeta: props del constraint SELECCIONADO. Que fila se ve depende del TIPO, y
    // OCULTAR ES value = NULL (PropBool/PropFloat) u oculto = true (PropButton/PropLabel): es lo
    // unico que mantiene coherentes el dibujo, el hit-test del mouse y la nav por teclado. =====
    propConstraintProps = new GroupPropertie(T("Constraint"));
    propConstraintProps->valueWidth = 0.55f;
    // Enabled: el "ojito" de la entrada (los 3 tipos)
    propConstraintActive = new PropBool(T("Enabled")); propConstraintActive->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintActive);
    // Show in Edit Mode: apagado (el default), mientras se editan los vertices de ESTE objeto el
    // constraint no se aplica y la malla se edita en su transform real. porque
    // editar un arbol que persigue a la camara "se hace muy dificil". Va en los 3 tipos.
    propConstraintShowEdit = new PropBool(T("Show in Edit Mode")); propConstraintShowEdit->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintShowEdit);
    // Source: desplegable de objetos + "la vista" (Copy Location / Copy Rotation)
    propConstraintSource = new PropButton(T("Source"), IconType::object);
    propConstraintSource->button->dropdown = true; propConstraintSource->action = ActionMenuConstraintSource;
    propConstraintProps->properties.push_back(propConstraintSource);
    // AVISO 2: sin fuente el constraint existe pero no hace NADA. Se ve justo debajo del boton
    // que quedo en "None", que es el caso al que llega solo cuando borran el objeto fuente.
    propConstraintNoticeSource = new PropLabel(T("No source: this constraint does nothing."), true /*wrap*/);
    propConstraintProps->properties.push_back(propConstraintNoticeSource);
    // Influence: 0..100 CON el "%" (se guarda asi, no en 0..1: ver W3dConstraint.h)
    propConstraintInfluence = new PropFloat(T("Influence"), "%"); propConstraintInfluence->onChange = ActionConstraintParamChanged;
    propConstraintInfluence->SetRange(0.0f, 100.0f);
    propConstraintProps->properties.push_back(propConstraintInfluence);
    // ================================================================================
    //  LOS EJES QUE SE COPIAN (Copy Location / Copy Rotation)
    //
    //  OJO CON EL NOMBRE DE LOS EJES: el panel muestra TODO en Z-ARRIBA (el campo "Y" de
    //  la tarjeta Transform apunta a la z interna y el "Z" a la y; esta escrito en
    //  BuildGroups, en el bloque de los canales de animacion). Desde el 2026-11-11 la
    //  ROTACION y la ESCALA tambien (antes iban directas y aca se cruzaba solo la posicion).
    //  O sea: "Copy Y" enmascara axisZ y "Copy Z" axisY, para que diga lo mismo que el campo
    //  que el usuario esta mirando arriba, sea de posicion o de rotacion.
    //  El dato GUARDADO (W3dConstraint::axisX/Y/Z) es siempre el eje INTERNO del motor,
    //  igual que pos: el .w3d nunca ve el espacio de display. El cruce vive SOLO aca,
    //  en el bindeo (ver UpdateTabs).
    //
    // ================================================================================
    propConstraintAxisX = new PropBool(T("Copy X")); propConstraintAxisX->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintAxisX);
    propConstraintAxisY = new PropBool(T("Copy Y")); propConstraintAxisY->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintAxisY);
    propConstraintAxisZ = new PropBool(T("Copy Z")); propConstraintAxisZ->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintAxisZ);
    // AVISO 3: destildar los tres ejes APAGA el constraint (W3dConstraintEffective, Objects.cpp: "sin ejes
    // no copia nada"). Sin esta linea el constraint sigue en la lista, con su ojito prendido y su
    // influencia al 100, y no hace absolutamente nada -- sin decir por que. Va JUSTO DEBAJO de los
    // tres checkboxes, que es donde se mira cuando se los destilda.
    propConstraintNoticeAxes = new PropLabel(T("No axes: this constraint does nothing."), true /*wrap*/);
    propConstraintProps->properties.push_back(propConstraintNoticeAxes);
    // Mode del billboard (2 opciones)
    propConstraintBBMode = new PropButton(T("Mode"));
    propConstraintBBMode->button->dropdown = true; propConstraintBBMode->action = ActionMenuConstraintBBMode;
    propConstraintProps->properties.push_back(propConstraintBBMode);
    // AVISO 4: el giro de 180 del billboard con influencia intermedia. Es conducta CONOCIDA y
    // aceptada (mezclar contra una orientacion absoluta que gira), no un bug -- suavizarlo pediria
    // acumular vueltas, o sea estado POR VISTA, que es justo lo que este diseno elimina.
    propConstraintNoticeBB = new PropLabel(T("With influence between 0 and 100 the billboard can flip 180 degrees "
                                     "when it crosses the camera. Use 100% to avoid it."), true /*wrap*/);
    propConstraintProps->properties.push_back(propConstraintNoticeBB);
    // CHILD OF: el hueso de la fuente (solo si es un armature), que se hereda y la inversa
    propConstraintBone = new PropButton(T("Bone"), IconType::armature);
    propConstraintBone->button->dropdown = true; propConstraintBone->action = ActionMenuConstraintBone;
    propConstraintProps->properties.push_back(propConstraintBone);
    propConstraintCoLoc = new PropBool(T("Location")); propConstraintCoLoc->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintCoLoc);
    propConstraintCoRot = new PropBool(T("Rotation")); propConstraintCoRot->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintCoRot);
    propConstraintCoEsc = new PropBool(T("Scale")); propConstraintCoEsc->onChange = ActionConstraintParamChanged;
    propConstraintProps->properties.push_back(propConstraintCoEsc);
    propRowConstraintInverse = new PropButtonRow();
    propRowConstraintInverse->Add(T("Set Inverse"),   ActionConstraintSetInverse);
    propRowConstraintInverse->Add(T("Clear Inverse"), ActionConstraintClearInverse);
    propConstraintProps->properties.push_back(propRowConstraintInverse);
    // las filas de los tipos de la fase 2 (Copy Scale .. IK) y el Bake de los huesos (ver W3dConsUI)
    consUI = ConsUIBuild(propConstraintProps);
    GroupProperties.push_back(propConstraintProps);
    GroupProperties.push_back(consUI->keyframes);
    // LAS TARJETAS DECLARADAS (ui/panels/PanelsText.cpp): la Niebla, ...
    panels = W3dPanelsBuild(GroupProperties);
    GroupProperties.push_back(propArmAnim);
}
#if defined(W3D_SYMBIAN) && defined(__CC_ARM)
#pragma pop
#endif


// rebindea las propiedades del material al MESH PART seleccionado en la
// lista (antes siempre era el [0], y "Texture" apuntaba a transparent)

// arrastre del borde inferior de la lista de mesh parts (cambia rowsMax)
static bool gListResize = false;
static int gListResizeY0 = 0;
static int gRowList0 = 3;
// DRAG-SCROLL tactil de un mini-listado (UV/color/grupos/modificadores/parts): al arrastrar el dedo sobre la lista
// se scrollea ELLA (scrollRow), no el panel entero. Antes solo se podia con la rueda -> inusable en tactil.
static PropListMeshParts* gListScrollList = NULL;
// ARRASTRAR UN PASO de la lista de una rutina: de que fila salio, donde empezo y el tope de la lista en pantalla
static PropListMeshParts* gStepDrag = NULL;
static int gStepFrom = -1, gStepY0 = 0, gStepLimit = 0;
static bool gStepMoved = false;
static int gListScrollY0 = 0;   // my del press
static int gListScroll0 = 0;    // scrollRow al empezar el arrastre
// ARRASTRAR UNA FILA de cualquier lista con operaciones (PropListMeshParts::Reordenable): la fila sigue al mouse (o al
// dedo, despues de mantenerlo apretado) y una linea marca donde cae. En los bordes de arriba y de abajo la lista
// scrollea sola. Soltar la mueve con el Subir / Bajar de su tarjeta (los mismos de siempre: con su Ctrl+Z)
static void ListRename(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g);
static int RowListIn(Properties* p, int mx, int my, PropListMeshParts** list, int* yTop, GroupPropertie** group);
// LA BARRITA DE SCROLL de una lista bajo el puntero (NULL = ninguna); deja la y de arriba de su riel en pantalla
static PropListMeshParts* gListSbDrag = NULL;
static PropListMeshParts* gListSbHover = NULL;
static Properties* gListSbHoverPanel = NULL;
static Button* gHighlightedSide = NULL;   // (el boton del costado resaltado: se suelta al levantar el dedo)
static int gListSbTop = 0;
static PropListMeshParts* ListSbIn(Properties* p, int mx, int my, int* top) {
    int yTop = 0, hF = 0; GroupPropertie* g = NULL;
    PropListMeshParts* l = p->ListIn(my, &yTop, &hF, &g);
    int track = 0, th = 0;
    if (!l || !g || !l->ScrollGeo(&track, &th, NULL)) return NULL;
    const int cx = p->x + p->PosX + borderGS * 2 + gapGS + l->RowsXOffset();
    const int x1 = cx + l->ScrollRight(), x0 = x1 - W3dScrollbarWidth(true);
    const int y0 = yTop + borderGS;
    if (mx < x0 || mx > x1 + GlobalScale * 2 || my < y0 || my > y0 + track) return NULL;
    if (top) *top = y0;
    return l;
}
static void ListRowMenu(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g, int menuX, int menuY);
static PropListMeshParts* gRowDrag = NULL;
static int gRowFrom = -1, gRowY0 = 0, gRowLimit = 0, gLastRowY = 0;
static bool gRowMoved = false, gRowFinger = false;
static unsigned gRowScrollMs = 0;
static PropListMeshParts* gListResizeList = NULL;   // la lista cuyo borde de abajo se arrastra
static bool gTouchResize = false; static float gTouchResizeAcc = 0.0f;
static void RowDragDestination(int my) {
    if (!gRowDrag) return;
    const int rowH = RowHeightGS + gapGS;
    const int n = gRowDrag->ListCount();
    int d = gRowDrag->scrollRow + (my - gRowLimit + rowH / 2) / rowH;
    if (d < 0) d = 0;
    if (d > n) d = n;
    if (d != gRowDrag->rowDestination) { gRowDrag->rowDestination = d; g_redraw = true; }
}
// cada cuadro mientras se arrastra: con el puntero pegado al borde de arriba o de abajo de la lista, scrollea una fila
// cada tanto (y sigue redibujando para que siga)
static void RowDragTick() {
    if (!gRowDrag || !gRowMoved) return;
    PropListMeshParts* l = gRowDrag;
    const int rowH = RowHeightGS + gapGS;
    const int n = l->ListCount(), vis = n < l->rowsMax ? n : l->rowsMax;
    if (n <= vis) return;
    const int down = gRowLimit + vis * rowH;
    int step = 0;
    if (gLastRowY < gRowLimit + rowH / 2 && l->scrollRow > 0) step = -1;
    else if (gLastRowY > down - rowH / 2 && l->scrollRow < n - vis) step = 1;
    if (!step) return;
    extern double W3dNowMs();
    const unsigned now = (unsigned)W3dNowMs();
    if (now - gRowScrollMs >= 140u) { gRowScrollMs = now; l->scrollRow += step; RowDragDestination(gLastRowY); }
    g_redraw = true;
}
// soltar: la fila 'desde' cae ARRIBA de la fila 'hasta' (hasta = n: al final)
static void RowDragRelease() {
    PropListMeshParts* l = gRowDrag;
    gRowDrag = NULL;
    if (!l) return;
    const int until = l->rowDestination;
    l->rowDestination = -1;
    g_redraw = true;
    if (!gRowMoved || until < 0 || !l->Reordenable()) return;
    const int n = l->ListCount();
    if (gRowFrom < 0 || gRowFrom >= n) return;
    int steps = (until > gRowFrom) ? until - gRowFrom - 1 : until - gRowFrom;   // (+ baja, - sube)
    if (!steps) return;
    l->ListSelect(gRowFrom);
    for (; steps > 0; steps--) l->opLower();
    for (; steps < 0; steps++) l->opUpload();
    l->FitWindow();
    PropertiesLayoutDirty = true;
}

// arrastre de un PropFloat con el mouse: click + mover horizontal acumula el
// delta 'dx' en el valor. NULL = no se esta arrastrando.
static bool  gFloatDragMoved = false; // se paso el umbral de arrastre? (si NO al soltar -> fue un click -> editar texto)
static int gFloatDragClickX = 0;
static bool gFloatDragFirstMotion = false;
static float gFloatDragAccum = 0.0f;  // delta acumulado desde el mouse-down (zona muerta antes de arrastrar)

// Un cambio externo a Properties (por ejemplo un drop) puede ocurrir sin
// PropsActive. Todas las tarjetas existentes deben refrescar sus bindings.
void PropsRebindMaterialPanels(){
    for (size_t i = 0; i < gMeshPartPanels.size(); ++i) gMeshPartPanels[i]->Rebind();
    g_redraw = true;
}

// el rebind global actualiza el material del recurso y las tarjetas
void RebindMaterialMeshPart(){
    // EL MATERIAL ES DATO DE LA MALLA: si la malla del objeto activo es un RECURSO compartido,
    // el material que se le acaba de poner a una parte lo ven TODOS sus objetos
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh) {
        Mesh* m = (Mesh*)ActiveObj;
        if (m->mesh && m->materialsGroup.size() == m->mesh->parts.size())
            for (size_t k = 0; k < m->materialsGroup.size(); k++)
                if (k >= m->mesh->materials.size() || m->mesh->materials[k] != m->materialsGroup[k].material)
                    W3dMeshResourceChangeMaterial(m->mesh, (int)k, m->materialsGroup[k].material);
    }
    PropsRebindMaterialPanels();
}

void PropsSelectPickedMeshPart(Mesh* mesh, int part) {
    if (!mesh || mesh != ActiveObj || part < 0 || part >= (int)mesh->materialsGroup.size()) return;
    gPickedMeshSerial = mesh->serial;
    gPickedMeshPart = part;
    for (size_t i = 0; i < gMeshPartPanels.size(); ++i) {
        Properties* panel = gMeshPartPanels[i];
        if (!panel->propMeshParts) continue;
        PropListMeshParts* list = static_cast<PropListMeshParts*>(panel->propMeshParts->properties[0]);
        if (list->mesh != mesh) continue;
        const bool changed = list->selectIndex != part;
        list->selectIndex = part;
        list->FitWindow();
        if (changed) panel->Rebind();
    }
    g_redraw = true;
}

// ============================================================================
//  EL RECURSO ACTIVO de la BIBLIOTECA (el outliner), en la pestania "Malla 3D" (la 3)
// ============================================================================
// Name / Folder del recurso: muestran lo vigente mientras no se editan y, al perder el foco,
// renombran / mueven con su paso de undo (W3dViewRecRename / W3dViewRecMove). Mismo patron
// que el Name del objeto: el destino se captura al ENFOCAR (si el activo cambia mientras se tipea,
// el commit va al que se estaba editando).
struct RecFieldEdit {
    bool editing;
    int view;
    std::string id, initialFolder;
    LibraryMoveSelection selection;
    RecFieldEdit() : editing(false), view(-1) {}
};
static RecFieldEdit gRecNameEd, gRecFolderEd;
static void SyncFieldResource(PropText* pt, bool folder, RecFieldEdit& ed) {
    if (!pt) return;
    const bool focus = (g_activeTextField == &pt->field);
    int v = -1; std::string id;
    const bool has = W3dResourceActive(&v, &id);
    if (focus && !ed.editing && has) {
        ed.editing = true; ed.view = v; ed.id = id;
        if (folder) {
            W3dResourceItem item;
            W3dViewRecInfo(v, id, &item);
            ed.initialFolder = item.folder;
            ed.selection.CaptureForResource(v, id);
        }
    }
    if (!focus && ed.editing) {
        ed.editing = false;
        if (folder) {
            if (W3dFolderNormalize(pt->field.text) != ed.initialFolder)
                ed.selection.MoveTo(pt->field.text);
            ed.selection.resources.clear(); ed.selection.folders.clear();
        } else W3dViewRecRename(ed.view, ed.id, pt->field.text, NULL);
        PropertiesLayoutDirty = true;
        g_redraw = true;
    }
    if (!focus && has) {
        W3dResourceItem it;
        if (W3dViewRecInfo(v, id, &it)) {
            const std::string& val = folder ? it.folder : it.name;
            if (pt->field.text != val) { pt->field.SetText(val); g_redraw = true; }
        }
    }
}
static void SyncResource(Properties* p) {
    if (!p) return;
    SyncFieldResource(p->propRecName, false, gRecNameEd);
    SyncFieldResource(p->propRecFolder, true, gRecFolderEd);
}
// "Select Users": LA MISMA accion que el menu del outliner (OutlinerResources.cpp): selecciona los
// objetos que lo usan y el outliner que miraba la biblioteca vuelve a la escena, centrado en ellos
extern int OutlinerSelectUsers(const std::vector<std::string>& keys);
static void ActionRecSelectUsers() {
    int v = -1; std::string id;
    // (uno de una libreria: sus usuarios en este proyecto, por su id global)
    { int lib = -1; W3dResourceItem it; std::string g;
      if (W3dResourceExtActive(&lib, &it, &g)) { OutlinerSelectUsers(std::vector<std::string>(1, W3dBibKey(it.type, g))); g_redraw = true; return; } }
    if (!W3dResourceActive(&v, &id)) return;
    OutlinerSelectUsers(std::vector<std::string>(1, W3dBibKey(v, id)));
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
static int gRecDeleteView = -1;
static std::string gRecDeleteId;
static bool gRecDeleteForced = false;
static void RecDeleteConfirmed() {
    std::string reason;
    const bool ok = gRecDeleteForced ? W3dViewRecDeleteForced(gRecDeleteView, gRecDeleteId, &reason)
                                      : W3dViewRecDelete(gRecDeleteView, gRecDeleteId, &reason);
    if (ok) Notify(std::string(T("Deleted")) + ": " + gRecDeleteId, false);
    else Notify(std::string(T("Not deleted")) + ": " + T(reason.c_str()), true);
    gRecDeleteId.clear();
    gRecDeleteForced = false;
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
// "Delete": un huerfano se confirma; uno EN USO avisa CUANTOS lo usan y ofrece borrarlo igual (sus usuarios
// quedan sin el, con Ctrl+Z) o cancelar
// MALLA EN TEXTO (tarjeta del recurso): el formato con que se guarda ESA malla. Queda pendiente hasta guardar
// (el '*' del titulo lo marca: io/ProjectChanges.cpp, SignatureMesh)
static void ActionRecMeshText() {
    int v = -1; std::string id;
    if (!W3dResourceActive(&v, &id) || v != W3D_VIEW_MESHES) return;
    W3dMeshResourceSetText(W3dMeshResourceByName(id), g_recMeshText);
    g_redraw = true;
}
// ===== EXTRAER (tarjeta del recurso): sacar su archivo de adentro del .w3d a una carpeta del disco
//  para editarlo con otro programa.
//
//  Es la contraparte de "importar": importar mete lo de afuera adentro; extraer
//  saca una copia hacia afuera. NO cambia nada del proyecto (el .w3d queda igual
//  y las referencias siguen siendo internas): lo que sale es una COPIA, y para
//  que un cambio vuelva hay que volver a importarlo. Se dice asi en el toast,
//  porque lo contrario ("edito el png extraido y el juego cambia solo") seria la
//  expectativa razonable y es justo lo que NO pasa.
//
//  Si lo que queres es que un archivo viva AFUERA de forma permanente (una
//  textura que editas todo el tiempo con otro programa), eso es otra cosa: se
//  referencia como externa y el .w3d guarda la ruta (ver W3dExternalRefMark en
//  io/W3dContainer.h). Ahi si, editar el archivo cambia el proyecto.
//  (Antes era "Extract assets" de la tarjeta Archivo y sacaba TODO; ahora es de cada recurso.)
// saca la entrada 'entrada' del .w3d montado a la carpeta de 'elegido' (una carpeta, o un archivo de esa carpeta) con
// su mismo nombre. Devuelve la ruta escrita ("" = no se pudo). Tambien la usa el harness (recextraer)
std::string ResourceExtractEntry(const std::string& entry, const std::string& picked) {
    if (picked.empty() || entry.empty()) return std::string();
    const std::string dir = w3dFileSystem::IsDir(picked) ? picked : w3dFileSystem::ParentPath(picked);
    if (dir.empty()) return std::string();
    const size_t b = entry.find_last_of('/');
    const std::string destination = dir + "/" + (b == std::string::npos ? entry : entry.substr(b + 1));
    if (!W3dContainerExtract(entry, destination)) {
        Notify(std::string(T("Could not extract")) + ": " + entry, true);
        return std::string();
    }
    W3dDownloadIfWeb(destination);
    Notify(std::string(T("Extracted")) + ": " + destination + ". " +
              T("It is a COPY: for a change to go back into the project you have to import it again"), false);
    return destination;
}
static void ActionRecDelete() {
    int v = -1; std::string id;
    if (!W3dResourceActive(&v, &id)) return;
    W3dResourceItem it;
    if (!W3dViewRecInfo(v, id, &it)) return;
    gRecDeleteView = v; gRecDeleteId = id; gRecDeleteForced = false;
    // una PARTE de un recurso (un clip de jerarquia de su biblioteca) se borra con su paso de undo: sin preguntar
    if (!it.parent.empty()) { RecDeleteConfirmed(); return; }
    if (!confirmPopup) confirmPopup = new ConfirmPopup();
    char b[640];
    if (it.users > 0) {
        { std::string mi; if (W3dViewRecUntouchable(v, id, &mi)) { Notify(mi, true); return; } }   // (la usa una sonda)
        if (!W3dViewRecKnowsDeleteInUse(v)) { Notify(std::string(T("Not deleted")) + ": " + T("It is in use"), true); return; }
        gRecDeleteForced = true;
        // (los usuarios de una MALLA 3D son objetos que no pueden quedar sin su malla: se BORRAN, con Ctrl+Z)
        if (v == W3D_VIEW_MESHES) {
            snprintf(b, sizeof(b), T("\"%s\" is used by %d object(s). Delete it anyway?"), it.name.c_str(), it.users);
            snprintf(b + strlen(b), sizeof(b) - strlen(b), " %s", T("Its objects will be deleted too (Undo brings them back)."));
        } else
            snprintf(b, sizeof(b), T("\"%s\" is in use by %d user(s). Delete it anyway? Its users will be left without it."),
                     it.name.c_str(), it.users);
        confirmPopup->Open(b, RecDeleteConfirmed);
        return;
    }
    confirmPopup->Open(std::string(T("Delete the orphan resource")) + " \"" + it.name + "\"?", RecDeleteConfirmed);
}
// ===== DONDE VIVE EL RECURSO: el desplegable "Ubicacion" dice donde esta y ofrece pasarlo al otro lado
//   - adentro del .w3d -> "Extraer...": el EXPLORADOR DEL DISCO con la barra del nombre; queda en ese archivo (externo)
//   - externo          -> "Importar...": el explorador del PROYECTO POR DENTRO (las carpetas de la biblioteca) con la
//                         barra del nombre; queda adentro del .w3d, en esa carpeta y con ese nombre
//  En los dos se elige el nombre y el lugar. Un Ctrl+Z deshace todo el paso.
static PopupMenu* MenuRecLocation = NULL;
// el recurso que se esta llevando: el que estaba activo al abrir el explorador (mientras esta abierto se puede elegir
// otra cosa en la biblioteca)
static int gRecExtView = -1;
static std::string gRecExtId;
void PropsExternalPickedRec(const std::string& picked) {
    const int v = gRecExtView;
    const std::string rid = gRecExtId;
    gRecExtView = -1; gRecExtId.clear();
    if (v < 0 || rid.empty() || !W3dViewRecInfo(v, rid, NULL)) return;
    // el archivo se llama como su entrada ("textures/piso.png" -> <carpeta elegida>/piso.png)
    std::string base = rid;
    const size_t b = base.find_last_of("/\\");
    if (b != std::string::npos) base = base.substr(b + 1);
    std::string ext;
    const size_t p = base.rfind('.');
    if (p != std::string::npos && p > 0) { ext = base.substr(p); base = base.substr(0, p); }
    const std::string path = W3dOutputPath(picked, base, ext);
    std::string newValue, reason;
    if (!W3dViewRecSetLocation(v, rid, 1, path, &newValue, &reason)) {
        Notify(std::string(T("Not moved")) + ": " + T(reason.c_str()), true);
        return;
    }
    Notify(std::string(T("Now external")) + ": " + newValue, false);
    W3dDownloadIfWeb(newValue);   // navegador: el recurso que paso a ser externo baja a la PC
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
// el recurso ACTIVO es el que se va a llevar (el harness elige el destino con PropsExternalPickedRec)
void PropsExternalRecPrepare() {
    int v = -1; std::string rid;
    if (!W3dResourceActive(&v, &rid)) { gRecExtView = -1; gRecExtId.clear(); return; }
    gRecExtView = v; gRecExtId = rid;
}
// el nombre de archivo de un recurso, partido en base y extension ("textures/piso.png" -> "piso", ".png")
static void RecBaseExt(const std::string& rid, std::string& base, std::string& ext) {
    base = rid; ext.clear();
    { const size_t b = base.find_last_of("/\\"); if (b != std::string::npos) base = base.substr(b + 1); }
    { const size_t p = base.rfind('.'); if (p != std::string::npos && p > 0) { ext = base.substr(p); base = base.substr(0, p); } }
}
// EXTRAER: el explorador del disco con el nombre (arranca con el de su entrada, en la carpeta del proyecto). Si ese
// archivo ya existia, el explorador pregunto "Sobrescribir archivo?" antes
extern bool g_w3dLocationOverwrite;   // (io/ProjectResources.cpp)
static void PropsRecExtractPicked(const std::string& path) {
    g_w3dLocationOverwrite = w3dFileSystem::FileExists(path);
    PropsExternalPickedRec(path);
    g_w3dLocationOverwrite = false;
}
static void ActionRecExtractTo() {
    int v = -1; std::string rid;
    if (!W3dResourceActive(&v, &rid)) return;
    PropsExternalRecPrepare();
    std::string base, ext; RecBaseExt(rid, base, ext);
    OpenFileBrowserSaveAs(T("Extract"), T("Extract"), ext, base, g_w3dDirProject, PropsRecExtractPicked);
}
// IMPORTAR: el explorador del PROYECTO por dentro. 'ruta' = "carpeta/de/la/biblioteca/nombre" (sin carpeta: la raiz)
void PropsRecImportPicked(const std::string& path) {
    const int v = gRecExtView;
    const std::string rid = gRecExtId;
    gRecExtView = -1; gRecExtId.clear();
    if (v < 0 || rid.empty() || !W3dViewRecInfo(v, rid, NULL)) return;
    const std::string folder = W3dFolderParent(path), name = W3dFolderLeaf(path);
    UndoGroupStart();   // (adentro + nombre + carpeta: un solo Ctrl+Z)
    std::string newValue, reason;
    const bool ok = W3dViewRecSetLocation(v, rid, 0, std::string(), &newValue, &reason);
    if (ok) {
        W3dResourceItem it;
        std::string end;
        if (!name.empty() && W3dViewRecInfo(v, newValue, &it) && it.name != name && W3dViewRecRename(v, newValue, name, &end))
            newValue = end;
        if (W3dViewRecInfo(v, newValue, &it) && it.folder != folder) W3dViewRecMove(v, newValue, folder);
    }
    UndoGroupEnd();
    if (!ok) { Notify(std::string(T("Not moved")) + ": " + T(reason.c_str()), true); return; }
    Notify(std::string(T("Now inside the .w3d")) + ": " + newValue, false);
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
static void ActionRecImport() {
    int v = -1; std::string rid;
    if (!W3dResourceActive(&v, &rid)) return;
    W3dResourceItem it;
    if (!W3dViewRecInfo(v, rid, &it)) return;
    if (!W3dContainerHasMounted()) { Notify(std::string(T("Not moved")) + ": " + T("Save the project first"), true); return; }
    PropsExternalRecPrepare();
    std::string base, ext; RecBaseExt(it.name.empty() ? rid : it.name, base, ext);
    OpenFileBrowserProject(T("Import"), T("Import"), v, ext, base, it.folder, PropsRecImportPicked);
}
static void ActionRecPickedLocation(int id) {
    if (id == 2) ActionRecExtractTo();
    else if (id == 3) ActionRecImport();
}
static void ActionMenuRecLocation() {
    if (!PropsActive || !PropsActive->propRecLocation) return;
    int v = -1; std::string id;
    if (!W3dResourceActive(&v, &id)) return;
    const int u = W3dViewRecLocation(v, id);
    if (!MenuRecLocation) { MenuRecLocation = new PopupMenu(); MenuRecLocation->action = ActionRecPickedLocation; }
    MenuRecLocation->Clear();
    MenuRecLocation->title = T("Storage");
    // (donde esta, en verde; y lo que lo lleva al otro lado)
    MenuItem* a = MenuRecLocation->Add(u == 1 ? T("External") : T("Inside the .w3d"), 0, u == 1 ? IconType::shortcut : IconType::archive);
    if (a) a->green = true;
    if (u == 1) MenuRecLocation->Add(T("Import..."), 3, IconType::archive);
    else        MenuRecLocation->Add(T("Extract..."), 2, IconType::shortcut);
    OpenMenuUnderButton(MenuRecLocation, PropsActive->propRecLocation->button);
}
// ===== GUARDAR COMO: una COPIA de su archivo afuera (el recurso no cambia: sigue donde estaba). Una textura pintada se
// copia como se ve (con lo que no se guardo)
static int gRecCopyView = -1;
static std::string gRecCopyId;
// escribe la copia del recurso 'id' en 'ruta'. Tambien la usa el harness (recguardarcomo)
bool ResourceSaveCopy(int v, const std::string& id, const std::string& path, std::string* reason) {
    std::vector<unsigned char> data;
    Texture* t = (v == W3D_VIEW_TEXTURES) ? W3dLoadedTextureOf(id) : NULL;
    if (!(t && TexEditPNGCurrent(t, data)) && (!w3dFileSystem::ReadFileBytes(id, data) || data.empty())) {
        if (reason) *reason = "Its file couldn't be read";
        return false;
    }
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { if (reason) *reason = "The file couldn't be written"; return false; }
    const size_t w = fwrite(&data[0], 1, data.size(), f);
    fclose(f);
    if (w != data.size()) { if (reason) *reason = "The file couldn't be written"; return false; }
    return true;
}
static void PropsRecPickedCopy(const std::string& path) {
    const int v = gRecCopyView;
    const std::string id = gRecCopyId;
    gRecCopyView = -1; gRecCopyId.clear();
    if (v < 0 || id.empty()) return;
    std::string reason;
    if (!ResourceSaveCopy(v, id, path, &reason)) { Notify(std::string(T("Not saved")) + ": " + T(reason.c_str()), true); return; }
    W3dDownloadIfWeb(path);
    Notify(std::string(T("Saved")) + ": " + path, false);
}
static void ActionRecSaveAs() {
    int v = -1; std::string rid;
    if (!W3dResourceActive(&v, &rid)) return;
    gRecCopyView = v; gRecCopyId = rid;
    std::string base, ext; RecBaseExt(rid, base, ext);
    const std::string folder = (W3dViewRecLocation(v, rid) == 1) ? w3dFileSystem::ParentPath(rid) : g_w3dDirProject;
    OpenFileBrowserSaveAs(T("Save As..."), T("Save"), ext, base, folder, PropsRecPickedCopy);
}
// ===== GUARDAR (con cambios sin guardar): lo propio del recurso se escribe en su lugar -una textura pintada en su entrada
// o en su PNG de afuera, un script abierto en el IDE en su archivo-; si sigue sin guardar (vive en el .w3d, o el proyecto
// todavia no lo nombra) se guarda el PROYECTO
static void ActionRecSave() {
    int v = -1; std::string id;
    if (!W3dResourceActive(&v, &id)) return;
    if (v == W3D_VIEW_TEXTURES) {
        Texture* t = W3dLoadedTextureOf(id);
        TextureEditable* te = t ? TexEditFind(t) : NULL;
        std::string msg;
        if (te && TexEditUnsaved(t) && !TexEditSave(te, msg)) { Notify(T(msg.c_str()), true); return; }
    }
    if (v == W3D_VIEW_SCRIPTS || v == W3D_VIEW_SHADERS) { extern bool IDESaveScript(const std::string&); IDESaveScript(id); }
    if (W3dChangesResourceDirty(v, id) && W3dChangesSaveHook) W3dChangesSaveHook();
    PropertiesLayoutDirty = true;
    g_redraw = true;
}
static void ActionRecStop() {
    AudioPreviewStop();
    g_redraw = true;
}
static void ActionRecActionType() {
    int v = -1; std::string id;
    if (!W3dResourceActive(&v, &id)) return;
    if (v == W3D_VIEW_SOUNDS) {
        if (!AudioPreviewPlay(id)) Notify(T("Could not play audio preview"), true);
        return;
    }
    if (v == W3D_VIEW_SCENES || v == W3D_VIEW_PREFABS) {
        const int i = W3dRootFind(v == W3D_VIEW_PREFABS ? W3D_ROOT_PREFAB : W3D_ROOT_SCENE, id);
        std::string reason;
        if (i < 0 || !W3dActivateRoot(i, &reason)) Notify(std::string(T("Not opened")) + ": " + T(reason.c_str()), true);
        return;
    }
    if (v == W3D_VIEW_SCRIPTS || v == W3D_VIEW_SHADERS) {
        extern bool IDEOpenScript(const std::string& path);
        if (!IDEOpenScript(id)) Notify(T("There is no script editor (IDE) in the layout"), true);
        return;
    }
}
// una CAJA de solo lectura (etiqueta | valor): NULL = oculta. Mientras se esta seleccionando el texto no se toca
static void RecBox(PropText* c, const char* label, const std::string& value) {
    if (!c) return;
    const bool hide = (label == NULL);
    if (c->hidden != hide) { c->hidden = hide; PropertiesLayoutDirty = true; g_redraw = true; }
    if (hide) { if (g_activeTextField == &c->field) g_activeTextField = NULL; return; }
    if (c->name != label) { c->name = label; g_redraw = true; }
    if (c->field.text != value && g_activeTextField != &c->field) { c->field.SetText(value); g_redraw = true; }
}
static void RecButton(Button* b, bool show, const char* text) {
    if (!b) return;
    const std::string t = text ? T(text) : std::string();
    if (b->visible != show || (text && b->text != t)) { b->visible = show; if (text) b->text = t; PropertiesLayoutDirty = true; g_redraw = true; }
}
// bindeo POR CUADRO de la tarjeta del recurso (lo llama UpdateTabs al final)
static void UpdateCardResource(Properties* p, bool inRec, int view, const std::string& id) {
    if (!p || !p->propResource) return;
    if (p->propResource->visible != inRec) { p->propResource->visible = inRec; PropertiesLayoutDirty = true; }
    if (!inRec) {
        if (p->propRecPreview) p->propRecPreview->tex = NULL;
        // salio de la tarjeta con la tarjeta Material bindeada a un material SUELTO: vuelve al mesh part
        if (p->recVersionBind != 0) {
            p->recVersionBind = 0;
            if (ActiveObj && (ActiveObj->getType() == ObjectType::mesh || PropsCurveActive())) p->Rebind();
        }
        return;
    }
    W3dResourceItem it;
    if (!W3dViewRecInfo(view, id, &it)) return;
    p->propResource->icon = W3dIconView(view);
    if (p->propRecName) p->propRecName->field.readOnly = false;   // (el de una libreria no se edita)
    // USUARIOS: cuantos lo usan (0 = en ROJO, nadie). Una escena no se "usa" (se abre): sin la fila
    {
        const bool noRow = (view == W3D_VIEW_SCENES);
        char b[32]; sprintf(b, "%d", it.users);
        RecBox(p->propRecUsers, noRow ? NULL : T("Users"), b);
        const bool red = !noRow && it.users == 0;
        if (p->propRecUsers && p->propRecUsers->red != red) { p->propRecUsers->red = red; g_redraw = true; }
    }
    // TIPO (y si es de solo lectura: lo de una libreria vinculada)
    {
        std::string type = T(W3dViewSingular(view));
        if (it.readOnly) type += std::string(" (") + T("read-only") + ")";
        RecBox(p->propRecBoxType, T("Type"), type);
    }
    // GUARDADO: "Si", o el boton Guardar si tiene cambios sin guardar (lo de solo lectura no se guarda: sin la fila)
    {
        const bool dirty = !it.readOnly && W3dChangesResourceDirty(view, id);
        RecBox(p->propRecSaved, (dirty || it.readOnly) ? NULL : T("Saved"), T("Yes"));
        if (p->propRecSave && p->propRecSave->hidden != !dirty) { p->propRecSave->hidden = !dirty; PropertiesLayoutDirty = true; g_redraw = true; }
    }
    // la ENTRADA del contenedor (los materiales no tienen: viajan adentro de project.json)
    if (view == W3D_VIEW_MATERIALS) RecBox(p->propRecEntry, NULL, std::string());
    else RecBox(p->propRecEntry, T("Entry"), it.entry.empty() ? std::string(T("Not saved in the project yet")) : it.entry);
    // los DATOS DEL TIPO (en el idioma de la UI): una caja cada uno (Resolucion | 256 x 256)
    std::vector<W3dResourceData> data;
    W3dViewRecData(view, id, data);
    // (los Usuarios ya estan arriba, en su caja)
    for (size_t k = 0; k < data.size(); k++) if (data[k].label == T("Users")) { data.erase(data.begin() + k); k--; }
    for (size_t k = 0; k < p->propRecData.size(); k++)
        RecBox(p->propRecData[k], k < data.size() ? data[k].label.c_str() : NULL, k < data.size() ? data[k].value : std::string());
    if (p->propRecName) {
        const bool o = !it.renamable || it.readOnly;
        if (p->propRecName->hidden != o) { p->propRecName->hidden = o; PropertiesLayoutDirty = true; }
    }
    // la CARPETA no se muestra (en las propiedades de un recurso); su carpeta se
    // cambia en el outliner, arrastrandolo o con Move to Folder (o al importarlo: el explorador del proyecto)
    const bool noFolder = true;
    if (p->propRecFolder && p->propRecFolder->hidden != noFolder) {
        p->propRecFolder->hidden = noFolder; PropertiesLayoutDirty = true;
    }
    // UBICACION y GUARDAR COMO: solo los que tienen archivo propio
    {
        const int u = W3dViewRecLocation(view, id);
        const bool o = (u < 0) || it.readOnly;
        if (p->propRecLocation) {
            if (p->propRecLocation->hidden != o) { p->propRecLocation->hidden = o; PropertiesLayoutDirty = true; }
            const std::string t = u == 1 ? T("External") : T("Inside the .w3d");
            const int ic = u == 1 ? (int)IconType::shortcut : (int)IconType::archive;
            if (p->propRecLocation->button->text != t || p->propRecLocation->button->icon != ic) {
                p->propRecLocation->button->text = t; p->propRecLocation->button->icon = ic; g_redraw = true;
            }
        }
        if (p->propRecSaveAs && p->propRecSaveAs->hidden != o) { p->propRecSaveAs->hidden = o; PropertiesLayoutDirty = true; }
    }
    // MALLA EN TEXTO: solo las mallas 3D del proyecto (una de libreria no la escribe este proyecto)
    if (p->propRecMeshText) {
        MeshResource* mr = (view == W3D_VIEW_MESHES) ? W3dMeshResourceByName(id) : NULL;
        const bool o = !mr || it.readOnly || !mr->lib.empty();
        bool* v = o ? NULL : &g_recMeshText;   // (sin valor = oculto: no ocupa fila)
        if (p->propRecMeshText->value != v) { p->propRecMeshText->value = v; PropertiesLayoutDirty = true; }
        if (mr) { const bool t = W3dMeshResourceInText(mr); if (g_recMeshText != t) { g_recMeshText = t; g_redraw = true; } }
    }
    if (p->propRecPreview) {
        Texture* t = (view == W3D_VIEW_TEXTURES) ? W3dActiveResourceTexture() : NULL;
        const std::string sound = view == W3D_VIEW_SOUNDS ? id : std::string();
        if (p->propRecPreview->tex != t || p->propRecPreview->sound != sound) {
            p->propRecPreview->tex = t;
            p->propRecPreview->sound = sound;
            PropertiesLayoutDirty = true;
        }
    }
    // lo propio del tipo
    if (p->propRecActions2 && p->propRecActions2->buttons.size() >= 2) {
        const bool sound  = (view == W3D_VIEW_SOUNDS), root = (view == W3D_VIEW_SCENES || view == W3D_VIEW_PREFABS),
                   script = (view == W3D_VIEW_SCRIPTS || view == W3D_VIEW_SHADERS);
        RecButton(p->propRecActions2->buttons[0], sound || root || script,
                 sound ? "Play" : root ? "Open" : script ? "Open in IDE" : NULL);
        RecButton(p->propRecActions2->buttons[1], sound, NULL);
    }
    // "Select Users" solo si alguno de sus usuarios es un OBJETO (una malla huerfana, un script o un flipbook cuentan,
    // pero no hay nada que seleccionar); "Delete" si se puede borrar
    {
        const bool users = it.users > 0 && W3dViewRecObjectsUsers(view, std::vector<std::string>(1, id)) > 0;
        const bool deleteValue = !it.readOnly && (it.users == 0 || !it.parent.empty() || W3dViewRecKnowsDeleteInUse(view));
        if (p->propRecSelUsers && p->propRecSelUsers->hidden != !users) { p->propRecSelUsers->hidden = !users; PropertiesLayoutDirty = true; }
        if (p->propRecDelete && p->propRecDelete->hidden != !deleteValue) { p->propRecDelete->hidden = !deleteValue; PropertiesLayoutDirty = true; }
    }
    // un MATERIAL: su tarjeta Material de siempre, bindeada a el (re-bind al cambiar de recurso)
    const bool isMat = (view == W3D_VIEW_MATERIALS);   // (su visibilidad la decide UpdateTabs)
    const unsigned show = W3dActiveResourceVersion() + 1u;   // +1: 0 queda para "sin bindear"
    if (isMat && p->recVersionBind != show) { p->recVersionBind = show; p->Rebind(); }
    if (!isMat && p->recVersionBind != 0) p->recVersionBind = 0;
}

// LA TARJETA DE UN RECURSO DE UNA LIBRERIA VINCULADA (de solo lectura): lo que es, de que libreria, y lo que ESTE proyecto
// sabe de el por su id global (si lo usa, si esta cargado, sus datos si esta registrado)
static void UpdateCardResourceExt(Properties* p, bool show, int lib, const W3dResourceItem& it, const std::string& idGlobal) {
    if (!p || !p->propResource) return;
    if (p->propResource->visible != show) { p->propResource->visible = show; PropertiesLayoutDirty = true; }
    p->recVersionBind = 0;
    if (!show) return;
    const int view = it.type;
    p->propResource->icon = it.icon >= 0 ? it.icon : W3dIconView(view);
    W3dResourceItem g;
    const bool known = !idGlobal.empty() && W3dViewRecInfo(view, idGlobal, &g);
    if (p->propRecPreview) {
        Texture* t = (view == W3D_VIEW_TEXTURES && known) ? W3dLoadedTextureOf(idGlobal) : NULL;
        if (p->propRecPreview->tex != t || !p->propRecPreview->sound.empty()) {
            p->propRecPreview->sound.clear();
            p->propRecPreview->tex = t;
            PropertiesLayoutDirty = true;
        }
    }
    if (p->propRecName) {
        p->propRecName->field.readOnly = true;
        if (p->propRecName->hidden) { p->propRecName->hidden = false; PropertiesLayoutDirty = true; }
        if (p->propRecName->field.text != it.name && g_activeTextField != &p->propRecName->field) { p->propRecName->field.SetText(it.name); g_redraw = true; }
    }
    if (p->propRecFolder && !p->propRecFolder->hidden) { p->propRecFolder->hidden = true; PropertiesLayoutDirty = true; }
    {
        const int us = known ? g.users : 0;
        char b[32]; sprintf(b, "%d", us);
        RecBox(p->propRecUsers, view == W3D_VIEW_SCENES ? NULL : T("Users"), b);
        const bool red = view != W3D_VIEW_SCENES && us == 0;
        if (p->propRecUsers && p->propRecUsers->red != red) { p->propRecUsers->red = red; g_redraw = true; }
    }
    RecBox(p->propRecBoxType, T("Type"), std::string(T(W3dViewSingular(view))) + " (" + T("read-only") + ")");
    RecBox(p->propRecSaved, NULL, std::string());
    if (p->propRecSave && !p->propRecSave->hidden) { p->propRecSave->hidden = true; PropertiesLayoutDirty = true; }
    if (p->propRecLocation && !p->propRecLocation->hidden) { p->propRecLocation->hidden = true; PropertiesLayoutDirty = true; }
    if (p->propRecSaveAs && !p->propRecSaveAs->hidden) { p->propRecSaveAs->hidden = true; PropertiesLayoutDirty = true; }
    RecBox(p->propRecEntry, it.entry.empty() ? NULL : T("Entry"), it.entry);
    // los datos: de que libreria, si esta cargado y (si este proyecto ya lo registro) los de su tipo
    std::vector<W3dResourceData> data;
    data.push_back(W3dResourceData(T("Linked library"), W3dLibsRow(lib).name));
    data.push_back(W3dResourceData(T("Loaded"), T(known && g.loaded ? "Yes" : "No")));
    if (known) {
        std::vector<W3dResourceData> d2;
        W3dViewRecData(view, idGlobal, d2);
        for (size_t k = 0; k < d2.size(); k++) if (d2[k].label != T("Users")) data.push_back(d2[k]);
    }
    for (size_t k = 0; k < p->propRecData.size(); k++)
        RecBox(p->propRecData[k], k < data.size() ? data[k].label.c_str() : NULL, k < data.size() ? data[k].value : std::string());
    if (p->propRecMeshText && p->propRecMeshText->value) { p->propRecMeshText->value = NULL; PropertiesLayoutDirty = true; }
    if (p->propRecActions2) for (size_t k = 0; k < p->propRecActions2->buttons.size(); k++) RecButton(p->propRecActions2->buttons[k], false, NULL);
    {
        const bool users = known && g.users > 0 && W3dViewRecObjectsUsers(view, std::vector<std::string>(1, idGlobal)) > 0;
        if (p->propRecSelUsers && p->propRecSelUsers->hidden != !users) { p->propRecSelUsers->hidden = !users; PropertiesLayoutDirty = true; }
        if (p->propRecDelete && !p->propRecDelete->hidden) { p->propRecDelete->hidden = true; PropertiesLayoutDirty = true; }
    }
}

// ============================================================================
//  SOLTAR UN RECURSO DE LA BIBLIOTECA SOBRE UN DESPLEGABLE (el arrastre del outliner): una malla 3D sobre
//  el selector de malla del objeto (cambia el cubo por el cilindro), un material sobre el selector de
//  material de la parte, una textura sobre el de la textura. Con Ctrl+Z (los pasos de siempre).
// ============================================================================
// el desplegable de Properties que acepta ese tipo de recurso (NULL = ninguno a la vista)
static PropButton* TypeDestination(Properties* p, int type);
// TODOS los desplegables que aceptan ese tipo (una textura: el "Base Color" y el "Normal Map" del material)
static void TypeDestinations(Properties* p, int type, std::vector<PropButton*>& out) {
    out.clear();
    if (!p) return;
    if (type == W3D_VIEW_TEXTURES) {
        // la fila IMAGEN de una REFERENCIA (el Vacio con imagen: tarjeta declarada, ui/panels/Panels.h)
        if (ActiveObj && ActiveObj->getType() == ObjectType::empty) { PropButton* ib = W3dPanelsImageButton(); if (ib) out.push_back(ib); }
        const bool mat = p->propMaterial && p->propMaterial->visible;
        if (mat && p->propBtnTexture && !p->propBtnTexture->hidden) out.push_back(p->propBtnTexture);
        if (mat && p->propBtnNormalTex && !p->propBtnNormalTex->hidden) out.push_back(p->propBtnNormalTex);
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++)
            if (mat && p->propMap[k] && !p->propMap[k]->hidden) out.push_back(p->propMap[k]);
        return;
    }
    PropButton* b = TypeDestination(p, type);
    if (b) out.push_back(b);
}
static PropButton* TypeDestination(Properties* p, int type) {
    if (!p) return NULL;
    Mesh* m = ActiveMeshProps();
    switch (type) {
        case W3D_VIEW_MESHES:
            return (m && p->propMesh3D && p->propMesh3D->visible) ? p->propBtnMeshSel : NULL;
        case W3D_VIEW_MATERIALS:
            return NULL; // el selector de material es ahora un boton lateral de la lista
        case W3D_VIEW_TEXTURES:
            return (p->propMaterial && p->propMaterial->visible && p->propBtnTexture && !p->propBtnTexture->hidden)
                   ? p->propBtnTexture : NULL;
        case W3D_VIEW_PREFABS:   // el selector de prefab de una INSTANCIA (PropsPrefab.cpp), o el elemento de un PROXY
        case W3D_VIEW_SCENES:    // (una escena: solo el de un proxy)
            if (type == W3D_VIEW_SCENES && !(ActiveObj && ActiveObj->getType() == ObjectType::proxy)) return NULL;
            return (ActiveObj && W3dIsInstanceType(ActiveObj->getType()) && p->propPrefab && p->propPrefab->visible &&
                    p->propPfSel && !p->propPfSel->hidden) ? p->propPfSel : NULL;
    }
    return NULL;
}
// el rectangulo EN PANTALLA de un boton de una tarjeta (el mismo recorrido que SetRectRowSelected / ClickIn:
// titulo, tarjetas visibles de arriba, la cabecera de la suya y las filas de antes). Lo deja en button->sx/sy.
// false = su tarjeta no se ve o esta plegada
static bool LocateCardRow(Properties* p, PropertieBase* row, int& top, int& groupWidth) {
    if (!p || !row) return false;
    int yRow = borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < p->GroupProperties.size(); i++) {
        GroupPropertie* g = p->GroupProperties[i];
        if (!g->visible) continue;
        std::vector<PropertieBase*>::iterator it = std::find(g->properties.begin(), g->properties.end(), row);
        if (it == g->properties.end()) { yRow += g->height + borderGS + (g->open ? GlobalScale : 0); continue; }
        if (!g->open) return false;
        yRow += borderGS + RowHeightGS + gapGS;
        for (std::vector<PropertieBase*>::iterator k = g->properties.begin(); k != it; ++k) yRow += g->ResizeRow((*k));
        top = p->y + p->BarTopOffset() + p->PosY + yRow;
        groupWidth = g->width;
        return row->Resize(groupWidth) > 0;
    }
    return false;
}
static bool LocateCardButton(Properties* p, PropButton* pb) {
    if (!p || !pb || !pb->button || pb->hidden) return false;
    int top = 0, groupWidth = 0;
    if (!LocateCardRow(p, pb, top, groupWidth)) return false;
    pb->button->sx = p->x + p->PosX + borderGS * 2 + pb->ColButton();
    pb->button->sy = top;
    return true;
}
static Button* LocateMaterialChangeButton(Properties* p) {
    Mesh* m = ActiveMeshProps();
    if (!p || !m || p->activeTab != 2 || W3dMeshReadOnly(m, true) || m->materialsGroup.empty()) return NULL;
    PropListMeshParts* list = p->propListLayersMat;
    int top = 0, groupWidth = 0;
    if (!list || !LocateCardRow(p, list, top, groupWidth)) return NULL;
    Button* b = list->sideBtn[3];
    if (!b) return NULL;
    b->sx = p->x + p->PosX + borderGS * 2 + list->SideButtonX(b->width);
    b->sy = top - GlobalScale + 3 * (list->sideBtn[0]->height + gapGS);
    return b;
}
void PropsDestinationsResource(Properties* p, int type, std::vector<int>& rects) {
    rects.clear();
    if (type == W3D_VIEW_MATERIALS) {
        Button* b = LocateMaterialChangeButton(p);
        if (b && b->sx + b->width >= p->x && b->sx <= p->x + p->width &&
            b->sy + b->height >= p->y && b->sy <= p->y + p->height) {
            rects.push_back(b->sx); rects.push_back(b->sy); rects.push_back(b->width); rects.push_back(b->height);
        }
        return;
    }
    std::vector<PropButton*> bs; TypeDestinations(p, type, bs);
    for (size_t i = 0; i < bs.size(); i++) {
        PropButton* b = bs[i];
        if (!b || !b->button || b->button->width <= 0) continue;
        if (!LocateCardButton(p, b)) continue;
        // (el boton sabe su rectangulo del ultimo dibujo; fuera del panel no se resalta)
        const int bx = b->button->sx, by = b->button->sy;
        if (bx + b->button->width < p->x || bx > p->x + p->width || by + b->button->height < p->y || by > p->y + p->height) continue;
        rects.push_back(bx); rects.push_back(by); rects.push_back(b->button->width); rects.push_back(b->button->height);
    }
}
// el CARTELITO DE AYUDA de los botones chicos de los mapas del material (numero / textura, la capa UV): el que queda
// bajo el puntero (con su rectangulo de pantalla en sx / sy), o NULL. Lo pregunta W3dHelpRender (LayoutInput.cpp)
// el OJO de la lista de scripts bajo (mx, my): la fila, y su rectangulo de pantalla en x/y/w/h; -1 si no hay. El mismo
// recorrido que ClickIn y ListUnderY, y la misma columna que el click (la del ojo, a la derecha de la tarjeta)
static int ScriptEyeIn(Properties* p, int mx, int my, int* ox, int* oy, int* ow, int* oh) {
    if (!p || !p->propListScripts || !ActiveObj || !ActiveObj->scriptData) return -1;
    int yCursor = p->y + p->BarTopOffset() + p->PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < p->GroupProperties.size(); i++) {
        GroupPropertie* g = p->GroupProperties[i];
        if (!g->visible) continue;
        const int hHeader = borderGS + RowHeightGS + gapGS;
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                const int hRow = g->ResizeRow(prop);
                if (prop == p->propListScripts) {
                    PropListMeshParts* l = p->propListScripts;
                    const int rowH = RowHeightGS + gapGS;
                    if (my < yRow + borderGS || my >= yRow + hRow - gapGS - borderGS || rowH <= 0) return -1;
                    const int k = (my - yRow - borderGS) / rowH;
                    const int item = l->scrollRow + k;
                    if (item < 0 || item >= l->ListCount()) return -1;
                    const int x0 = p->x + p->PosX + g->width - (int)IconSizeGS - gapGS * 6;
                    if (mx < x0 || mx >= p->x + p->PosX + g->width + borderGS * 2) return -1;
                    *ox = x0; *oy = yRow + borderGS + k * rowH; *ow = (int)IconSizeGS + gapGS * 6; *oh = RowHeightGS;
                    return item;
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return -1;
}
// el CENTRO del ojo de la fila 'fila' de la lista de scripts (si se ve): para el harness (ojoscript, capinfo) y las
// capturas. Cae adentro de la columna que mira el click (ClickIn) y el cartelito (ScriptEyeIn)
bool PropsEyeScriptCenter(Properties* p, int row, int* cx, int* cy) {
    if (!p || !p->propListScripts || !ActiveObj || !ActiveObj->scriptData) return false;
    PropListMeshParts* l = p->propListScripts;
    const int k = row - l->scrollRow;
    if (row < 0 || row >= l->ListCount() || k < 0 || k >= l->rowsMax) return false;
    int yCursor = p->y + p->BarTopOffset() + p->PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < p->GroupProperties.size(); i++) {
        GroupPropertie* g = p->GroupProperties[i];
        if (!g->visible) continue;
        if (g->open) {
            int yRow = yCursor + borderGS + RowHeightGS + gapGS;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                const int hRow = g->ResizeRow(prop);
                if (prop == l) {
                    *cx = p->x + p->PosX + g->width - (int)IconSizeGS / 2 - gapGS * 4;
                    *cy = yRow + borderGS + k * (RowHeightGS + gapGS) + RowHeightGS / 2;
                    return true;
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return false;
}
// EL BOTON DEL COSTADO de una lista (subir / bajar / opciones) bajo el puntero: su numero (0..2, -1 = ninguno), la lista
// y donde quedo en pantalla (deja sx/sy del boton al dia). El MISMO lugar donde lo dibuja PropListMeshParts
static int ButtonListSideIn(Properties* p, int mx, int my, PropListMeshParts** lo) {
    if (lo) *lo = NULL;
    if (!p || !p->Contains(mx, my)) return -1;
    int yTop = 0, hF = 0; GroupPropertie* g = NULL;
    PropListMeshParts* l = p->ListIn(my, &yTop, &hF, &g);
    if (!l || !g || !l->buttonsSide) return -1;
    const int bh = l->sideBtn[0]->height > 0 ? l->sideBtn[0]->height : RowHeightGS;
    for (int k = 0; k < l->SideCount(); k++) {
        Button* b = l->sideBtn[k];
        const int bw = b->width > 0 ? b->width : RowHeightGS;
        const int bx = p->x + p->PosX + borderGS * 2 + l->SideButtonX(bw);
        const int by = yTop - GlobalScale + k * (bh + gapGS);
        b->sx = bx; b->sy = by;
        if (mx >= bx && mx < bx + bw && my >= by && my < by + bh) { if (lo) *lo = l; return k; }
    }
    return -1;
}
Button* PropsHelpIn(Properties* p, int mx, int my) {
    if (!p || !p->Contains(mx, my)) return NULL;
    {   // los botones del costado de una lista: "Subir", "Bajar", "Opciones"
        PropListMeshParts* l = NULL;
        const int k = ButtonListSideIn(p, mx, my, &l);
        if (k >= 0 && l) return l->sideBtn[k];
    }
    {   // el OJO de la lista de scripts: "Prender o apagar el script" (un boton que no se dibuja: solo lleva el
        // texto y el lugar, como los de la barra que muestra W3dHelpRender)
        int ox, oy, ow, oh;
        if (ScriptEyeIn(p, mx, my, &ox, &oy, &ow, &oh) >= 0) {
            static Button* eye = NULL;
            if (!eye) { eye = new Button(""); eye->help = "Turn the script on or off"; }
            eye->sx = ox; eye->sy = oy; eye->width = ow; eye->height = oh; eye->visible = true;
            return eye;
        }
    }
    for (int k = 0; k < W3D_MAPS; k++) {
        PropButton* b = MapButton(p, k);
        if (!b || b->hidden || b->nExtras <= 0 || !LocateCardButton(p, b)) continue;
        const int x0 = b->button->sx - b->ColButton();   // (el borde izquierdo del renglon)
        const int ey = b->button->sy;
        for (int i = 0; i < b->nExtras; i++) {
            Button* e = b->extras[i];
            if (!e || !e->visible) continue;
            const int ex = x0 + b->ExtraX(i);
            if (mx >= ex && mx < ex + e->width && my >= ey && my < ey + e->height) { e->sx = ex; e->sy = ey; return e; }
        }
        if (b->prefix && b->prefix->visible) {
            const int px = x0 + b->colPrefix;
            if (mx >= px && mx < px + b->prefix->width && my >= ey && my < ey + b->prefix->height) { b->prefix->sx = px; b->prefix->sy = ey; return b->prefix; }
        }
    }
    return NULL;
}
bool PropsReleaseResource(Properties* p, int mx, int my, int type, const std::string& id, bool onlyTest, std::string* that) {
    if (that) that->clear();
    // el desplegable compatible que queda BAJO el puntero (una textura: Base Color o Normal Map)
    PropButton* b = NULL;
    {
        std::vector<PropButton*> bs; TypeDestinations(p, type, bs);
        for (size_t i = 0; i < bs.size() && !b; i++) {
            PropButton* c = bs[i];
            if (!c || !c->button || !LocateCardButton(p, c)) continue;
            if (mx >= c->button->sx && mx < c->button->sx + c->button->width &&
                my >= c->button->sy && my < c->button->sy + c->button->height) b = c;
        }
    }
    Button* materialButton = type == W3D_VIEW_MATERIALS ? LocateMaterialChangeButton(p) : NULL;
    const bool over = b != NULL || (materialButton && materialButton->Contains(mx, my));
    if (!over) {
        if (that) *that = T("Drop it on a compatible selector");
        return false;
    }
    PropsActive = p;
    // lo de una LIBRERIA (lo genera un proxy, o su malla es de una libreria) no recibe nada: es de solo lectura
    if (type == W3D_VIEW_MESHES || type == W3D_VIEW_MATERIALS) {
        Mesh* m = ActiveMeshProps();
        bool fromLib = m && m->mesh && !m->mesh->lib.empty() && type == W3D_VIEW_MATERIALS;
        for (Object* q = m ? W3dInstanceOf(m) : NULL; q && !fromLib; q = W3dInstanceOf(q)) fromLib = (q->getType() == ObjectType::proxy);
        if (fromLib) { if (that) *that = T("read-only library"); return false; }
    }
    switch (type) {
        case W3D_VIEW_MESHES: {
            Mesh* m = ActiveMeshProps();
            MeshResource* r = W3dMeshResourceByName(id);
            if (!m || !r) return false;
            if (that) *that = std::string(T("3D Mesh of")) + " " + m->name;
            if (onlyTest) return true;
            const bool ok = W3dMeshAssign(m, r);
            PropertiesLayoutDirty = true;
            g_redraw = true;
            return ok;
        }
        case W3D_VIEW_MATERIALS: {
            Mesh* m = ActiveMeshProps();
            Material* mat = W3dMaterialById(id);
            if (!m || !mat || m->materialsGroup.empty()) return false;
            if (that) *that = std::string(T("Material of")) + " " + m->name;
            if (onlyTest) return true;
            PropListMeshParts* list = static_cast<PropListMeshParts*>(p->propMeshParts->properties[0]);
            int idx = list->selectIndex;
            if (idx < 0 || idx >= (int)m->materialsGroup.size()) idx = 0;
            const int layer = LayerPickedMat(m, idx);
            Material** place = LayerMatPlace(m, idx, layer);
            if (!place) return false;
            UndoCaptureMaterial(m, idx);
            *place = mat;
            RebindMaterialMeshPart();
            return true;
        }
        case W3D_VIEW_TEXTURES: {
            // sobre la fila IMAGEN de una REFERENCIA (un Vacio con imagen): la imagen pasa a ser esta (con Ctrl+Z)
            if (ActiveObj && ActiveObj->getType() == ObjectType::empty && b && b == W3dPanelsImageButton()) {
                if (that) *that = std::string(T("Image of")) + " " + ActiveObj->name;
                if (onlyTest) return true;
                Texture* t = W3dLoadedTextureOf(id);
                const bool taken = (t == NULL);
                if (!t) t = TextureTake(id);
                if (!t) { if (that) *that = T("The texture couldn't be loaded"); return false; }
                extern void W3dEmptySetImage(Empty* e, Texture* tex, int w, int h);   // (DropResource.cpp: con undo)
                W3dEmptySetImage((Empty*)ActiveObj, t, 0, 0);
                if (taken) TextureRelease(t);
                PropertiesLayoutDirty = true; g_redraw = true;
                return true;
            }
            Material* mat = ActiveMaterialUI();
            if (!mat || mat == MaterialDefault) { if (that) *that = T("The default material can't be edited"); return false; }
            if (!mat->lib.empty()) { if (that) *that = T("read-only library"); return false; }
            const bool aNormal = (b == p->propBtnNormalTex);
            int aMap = -1;   // (un mapa del trazado de rayos: la textura queda en su ranura y el mapa pasa a usarla)
            for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) if (b == p->propMap[k]) aMap = k;
            if (that) *that = std::string(T(aNormal ? "Normal Map of" : "Texture of")) + " " + mat->name;
            if (onlyTest) return true;
            Texture* t = W3dLoadedTextureOf(id);
            const bool taken = (t == NULL);   // (la cargo este gesto: su referencia es temporal)
            if (!t) t = TextureTake(id);
            if (!t) return false;
            extern void W3dMaterialSetTexture(Material* mat, Texture* tex);   // (DropResource.cpp: con undo)
            extern void W3dMaterialSetNormal(Material* mat, Texture* tex);
            extern void W3dMaterialSetMap(Material* mat, Texture* tex, int map);
            if (aMap >= 0) W3dMaterialSetMap(mat, t, aMap);
            else if (aNormal) W3dMaterialSetNormal(mat, t); else W3dMaterialSetTexture(mat, t);   // (la ranura toma la suya)
            RTInvalidate();
            PropertiesLayoutDirty = true;
            if (taken) TextureRelease(t);
            RebindMaterialMeshPart();
            return true;
        }
        case W3D_VIEW_SCENES:
        case W3D_VIEW_PREFABS: {
            // un prefab o una escena de una LIBRERIA sobre el selector de un PROXY: pasa a generar ese (con Ctrl+Z)
            if (ActiveObj && ActiveObj->getType() == ObjectType::proxy) {
                std::string lib, elem; int typeEl = W3D_LIB_PREFAB;
                if (!W3dLibsByKey(id, &lib, &typeEl, &elem)) { if (that) *that = T("Drop an element of a library"); return false; }
                if (that) *that = std::string(T("Element of")) + " " + ActiveObj->name;
                if (onlyTest) return true;
                std::string reason;
                const bool ok = W3dProxyChange((ProxyW3d*)ActiveObj, lib, typeEl, elem, &reason);
                if (!ok && that) *that = T(reason.c_str());
                PropertiesLayoutDirty = true;
                g_redraw = true;
                return ok;
            }
            if (type == W3D_VIEW_SCENES) return false;
            // un prefab sobre el selector de una INSTANCIA: pasa a generar ese (con Ctrl+Z)
            if (!ActiveObj || ActiveObj->getType() != ObjectType::prefab) return false;
            if (that) *that = std::string(T("Prefab of")) + " " + ActiveObj->name;
            if (onlyTest) return true;
            std::string reason;
            const bool ok = W3dPrefabChange((InstancePrefab*)ActiveObj, id, &reason);
            if (!ok && that) *that = T(reason.c_str());
            PropertiesLayoutDirty = true;
            g_redraw = true;
            return ok;
        }
    }
    return false;
}

// (declarada en Properties.h) RestartScene: los objetos se liberaron. Sin esto el panel seguia con
// 'target' y la lista de partes apuntando a la malla LIBERADA: un Resize antes del primer cuadro (elegir
// un recurso en el outliner: PropsGoToResource) la leia, y un objeto nuevo nacido en la MISMA direccion
// no se re-bindeaba nunca (RefreshTargetProperties lo tomaba por el mismo).
static void ForgetSceneIn(ViewportBase* n) {
    if (!n) return;
    if (n->isLeaf()) {
        if (n->ViewportKind() != 3) return;
        Properties* p = (Properties*)n;
        p->target = NULL;
        if (p->propMeshParts && !p->propMeshParts->properties.empty())
            static_cast<PropListMeshParts*>(p->propMeshParts->properties[0])->mesh = NULL;
        // TODAS las listas que miran un objeto (grupos de vertices, UV groups, clips, huesos, scripts...): una
        // tarjeta visible se re-mide ANTES de re-bindearse (la pestania de Vertices con un recurso de la biblioteca)
        // (toda propiedad de tipo lista ES un PropListMeshParts: PropList no se instancia sola)
        for (size_t g = 0; g < p->GroupProperties.size(); g++) {
            GroupPropertie* gp = p->GroupProperties[g];
            if (!gp) continue;
            for (size_t k = 0; k < gp->properties.size(); k++) {
                if (!gp->properties[k] || gp->properties[k]->GetType() != PropertyType::List) continue;
                PropListMeshParts* l = static_cast<PropListMeshParts*>(gp->properties[k]);
                l->mesh = NULL; l->arm = NULL; l->obj = NULL;
            }
        }
        return;
    }
    if (n->ContainerKind() == 1) { ForgetSceneIn(((ViewportRow*)n)->childA); ForgetSceneIn(((ViewportRow*)n)->childB); }
    else { ForgetSceneIn(((ViewportColumn*)n)->childA); ForgetSceneIn(((ViewportColumn*)n)->childB); }
}
void PropsForgetScene() {
    LayoutPropertyArrowRelease();
    ForgetSceneIn(LayoutCompleteRoot());
}

// (declarada en Properties.h) el outliner por recursos la llama al ELEGIR un recurso
void PropsGoToResource(){
    if (!PropsActive) LayoutAnchorActive();
    Properties* p = PropsActive;
    if (!p || p->BarTabs.size() < 4) return;
    if (!W3dResourceActive(NULL, NULL) && !W3dResourceExtActive(NULL, NULL, NULL)) return;
    if (g_activeTextField == &p->propRecName->field || g_activeTextField == &p->propRecFolder->field)
        g_activeTextField = NULL;   // cambiar de recurso termina la edicion de su nombre/carpeta
    p->UpdateTabs();                // registra la seleccion antes de elegir su pestana
    p->activeTab = 3;               // la pestania "Malla 3D" muestra el recurso (no hay una aparte)
    p->focusInTabs = false;
    p->ClearSelectionGroups();
    p->recVersionBind = 0;          // forzar el re-bind de la tarjeta Material
    p->UpdateTabs();
    p->Resize(p->width, p->height);
    g_redraw = true;
}

void Properties::Rebind(){
    if (!propMeshParts || !propMaterial) return;
    // PESTANIA RECURSO: la tarjeta Material edita el material elegido en el outliner por recursos
    // (sin mesh part: el selector de material de la parte no aplica y se oculta)
    Material* material = NULL;
    Mesh* mesh = NULL;
    Material* recMat = (activeTab == 3) ? W3dActiveResourceMaterial() : NULL;
    if (recMat) {
        material = recMat;
    } else if (PropsCurveActive()) {
        material = PropsCurveActive()->material;
    } else {
        if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
        PropListMeshParts* list = static_cast<PropListMeshParts*>(propMeshParts->properties[0]);
        mesh = list->mesh;
        if (mesh != ActiveObj || !mesh || mesh->materialsGroup.empty()) return;
        material = PanelPartMaterial(this, mesh);
    }
    const bool curveSlot = !recMat && PropsCurveActive();
    PropButton* curvePicker = gCvRows[this].mat;
    curvePicker->hidden = !curveSlot;
    if (curveSlot) curvePicker->button->text = material ? material->name : T("Default");
    propListLayersMat->hidden = curveSlot;
    if (propListLayersMat) propListLayersMat->showEmpty = (recMat == NULL);
    if (propLayerMatAdd) propLayerMatAdd->hidden = (curveSlot || recMat != NULL || !kCollectionButtonRows);
    if (propLayerMatChange) propLayerMatChange->hidden = (curveSlot || recMat != NULL || !kCollectionButtonRows);

    // Tarjeta "Material" (propMaterial): el bind es POR MEMBER (propMatChk/...),
    // reordenar la tarjeta no rompe nada. El material POR DEFECTO no se edita: se ocultan
    // sus filas (value=NULL) y se muestra el aviso.
    // un material HUERFANO recien abierto tiene sus texturas DORMIDAS (import_obj.h): la tarjeta lo
    // va a mostrar y editar (su textura, su normal map, sus capas), asi que se cargan ya
    Material* assigned = material;
    if (material) TexturesWake(material);
    // UN MATERIAL DE UNA LIBRERIA externa (o la parte de una malla que genera un proxy o que es de una libreria):
    // de SOLO LECTURA, como el por defecto (se edita abriendo su libreria)
    bool fromLib = assigned && !assigned->lib.empty();
    if (mesh && mesh->mesh && !mesh->mesh->lib.empty()) fromLib = true;
    for (Object* q = mesh ? W3dInstanceOf(mesh) : NULL; q && !fromLib; q = W3dInstanceOf(q)) fromLib = (q->getType() == ObjectType::proxy);
    const bool editable = MaterialEditableUI(assigned) && !fromLib;
    Material* baked = editable && assigned->bakedConfigured ? assigned->baked.data : NULL;
    if (baked) TexturesWake(baked);
    propBakedMaterial->value = baked ? &assigned->bakedEnabled : NULL;
    propBakedShader->hidden = !editable;
    propBakedShader->button->text = baked ? ShaderModelName(ShaderModelOf(*baked)) : T("None");
    propBakedFilter->value = baked ? &baked->filtered : NULL;
    propBakedLight->value = baked ? &baked->lighting : NULL;
    const bool pbr = baked && ShaderModelOf(*baked)==ShaderQuality;
    propBakedRoughness->value = pbr ? &baked->rtRoughness : NULL;
    propBakedMetallic->value = pbr ? &baked->rtMetallic : NULL;
    for (size_t i=0;i<propBakedMaps.size();++i) {
        PropButton* row=propBakedMaps[i]; row->hidden=!baked;
        if (!row->hidden) {
            TexLayer* layer = i==kShadowMap ? BakedLightLayer(baked) : NULL;
            Texture* t = i==kShadowMap ? (layer ? layer->tex : NULL) : baked->MapTexture((int)i);
            row->button->text=t ? TextureName(t) : T("None");
            if (!i) {
                row->extras[0]->fill=baked->diffuse;
                row->extras[1]->visible=mesh!=NULL;
                row->extras[1]->focusMenu=baked->namedVertexColor;
                if (baked->namedVertexColor) row->button->text=mesh && !mesh->bakedColorLayer.empty() ? mesh->bakedColorLayer : T("None");
            }
            row->extras[i ? 0 : 2]->visible=mesh && (i!=kShadowMap || layer) && (i || !baked->namedVertexColor);
        }
    }
    if (material && !material->lib.empty()) fromLib = true;
    if (fromLib && propLayerMatAdd) propLayerMatAdd->hidden = true;
    if (fromLib && propLayerMatChange) propLayerMatChange->hidden = true;
    bool isDefault = (!material || material == MaterialDefault || fromLib);
    if (propMsgDefault) {
        propMsgDefault->hidden = !isDefault; // aviso: con el material por defecto o uno de una libreria
        const char* notice = T(fromLib ? "It belongs to a library (read-only): open the library to edit it"
                                         : "The default material can not be edited. Create a new material.");
        if (propMsgDefault->name != notice) { propMsgDefault->name = notice; PropertiesLayoutDirty = true; }
    }
    if (propSepMat)     propSepMat->hidden     = true;   // (sin la linea entre "Cambiar material" y "Color")
    if (propBtnRenameMat) propBtnRenameMat->hidden = isDefault; // el material por defecto NO se renombra
    if (propBtnTexture) {
        propBtnTexture->hidden = isDefault;
        propBtnTexture->button->text = (material && material->texture)
            ? TextureName(material->texture) : std::string(T("None"));
    }
    // "Delete" (botones[0] de la fila Delete|Rename) solo si hay >1 parte. Aca (Rebind se llama tras
    // Add/Delete via RebindMaterialMeshPart) se actualiza apenas cambia la cantidad de partes.
    if (mesh && propRowDelRow && !propRowDelRow->buttons.empty())
        propRowDelRow->buttons[0]->visible = (mesh->materialsGroup.size() > 1);
    // "Move Up/Down": toda la fila solo si hay >1 parte (reordenar = orden de dibujado)
    if (mesh && propRowPartMove && propRowPartMove->buttons.size() >= 2) {
        bool m2 = (mesh->materialsGroup.size() > 1);
        propRowPartMove->buttons[0]->visible = m2;
        propRowPartMove->buttons[1]->visible = m2;
    }
    // props del material por MEMBER (index-independiente: reordenar la tarjeta no rompe nada)
    // FILTRADO: vale para TODAS las texturas del material (la base, las capas, los mapas): se ve siempre, aunque todavia no
    // tenga la base (antes solo con ella, y con solo capas o mapas no habia como pixelarlas)
    propMatChk[0]->value = isDefault ? NULL : &material->filtered; // Filtering
    propMatChk[1]->value = isDefault ? NULL : &material->transparent;
    propMatChk[2]->value = isDefault ? NULL : &material->vertexColor;
    propMatChk[3]->value = NULL;
    propMatChk[4]->value = isDefault ? NULL : &material->repeat;
    propMatChk[5]->value = isDefault ? NULL : &material->culling;
    propMatChk[6]->value = NULL; // viejo "Depth Test": lo reemplaza el desplegable propBtnDepth
    propMatChk[7]->value = NULL; // Smooth Shading se quito del material (el shading lo dan las normales de la malla)
    // "Reflection" (chrome) se OCULTA cuando hay Normal Mapping (excluyentes: mismo combiner).
    propMatChk[8]->value = (isDefault || material->normalMap) ? NULL : &material->chrome; // Reflection on/off
    propMatChk[9]->value = NULL; // viejo "Chrome 360": SIEMPRE oculto -> lo reemplaza el dropdown propBtnReflectMode
    propMatChk[10]->value = isDefault ? NULL : &material->normalMap; // NORMAL MAPPING (DOT3)
    HiddenIfChanges(propBtnShading, isDefault);
    if (!isDefault) propBtnShading->button->text = ShadingName(ShadingMode(*material));
    propBtnShading->animProp = isDefault ? -1 : AnimMatFlag;
    propBtnShading->animComp = AnimMatFlagLighting;
    if (propMatLightInd) propMatLightInd->value = (isDefault || !material->lighting) ? NULL : &material->lightIndirect;
    const bool withShader = !isDefault && material->shaderOn;
    if (propBtnShaderModel) {
        HiddenIfChanges(propBtnShaderModel,isDefault);
        if(!isDefault) propBtnShaderModel->button->text=ShaderModelName(ShaderModelOf(*material));
        const bool with=withShader;
        HiddenIfChanges(propBtnShader, !with);
        HiddenIfChanges(propBtnShaderComp, !with || material->shaderFile.empty());
        std::string msg; bool red = false;
        if (with) {
            extern std::string W3dShaderName(const std::string& path);
            const std::string t = material->shaderFile.empty() ? std::string(T("Choose a shader")) : W3dShaderName(material->shaderFile);
            if (propBtnShader->button->text != t) { propBtnShader->button->text = t; g_redraw = true; }
            if (!material->shaderFile.empty() && material->shaderState == 0) W3dShaderMaterialCompile(material);
            if (material->shaderState == -1) { msg = material->shaderError; red = true; }
            else if (!w3dEngine::ShadersWritten())
                msg = material->shaderCPU ? T("This graphics backend has no shaders: the @vertex section runs on the CPU and the rest of the material is drawn as usual")
                                          : T("This graphics backend has no shaders: the material is drawn as usual (GLES 2.0 and Vulkan have them)");
            else if (material->shaderState == 1) msg = T("Compiled");
        }
        HiddenIfChanges(propMatShaderMsg, msg.empty());
        if (propMatShaderMsg->name != msg || propMatShaderMsg->red != red) {
            propMatShaderMsg->name = msg; propMatShaderMsg->red = red; PropertiesLayoutDirty = true; g_redraw = true;
        }
    }
    // dropdown del MODO de Reflection: visible SOLO si Reflection esta tildado (y sin normal map); muestra el modo.
    if (propBtnReflectMode) {
        propBtnReflectMode->hidden = (isDefault || material->normalMap || !material->chrome);
        propBtnReflectMode->button->text = material ? ReflectNameMode(material->reflectMode)
                                                    : std::string(T("Matcap (hardware)"));
    }
    // --- calcomania / mezcla / profundidad ---
    if (propMatBias) {
        g_matBias = isDefault ? 0.0f : material->depth_bias;
        propMatBias->value = (isDefault || !material || !material->depth_test) ? NULL : &g_matBias;   // (sin test no hace nada)
    }
    if (propMatBiasM) {
        g_matBiasM = isDefault ? 0.0f : material->bias_meters;
        propMatBiasM->value = (isDefault || !material || !material->depth_test) ? NULL : &g_matBiasM;
    }
    if (propMatOrder) {
        propMatOrder->hidden = isDefault || !material;
        if (material) { int k = material->order_pass; if (k < 0) k = 0; if (k > 2) k = 2; propMatOrder->button->text = T(kPassNames[k]); }
    }
    // --- LINEAS: el tilde + su grosor (el grosor solo se ve con el tilde puesto) ---
    // (directo a los campos del material, como Alpha Test: los dos se animan y el cabezal los cambia sin pasar por aca)
    if (propMatLines) propMatLines->value = isDefault ? NULL : &material->lines;
    if (propMatThicknessLine) {
        propMatThicknessLine->value = (isDefault || !material->lines) ? NULL : &material->thicknessLine;
        propMatThicknessLine->animProp = isDefault ? -1 : AnimMatLineWidth; propMatThicknessLine->animComp = AnimX;
    }
    // --- ALPHA TEST: directo al campo del material (el material por defecto no se edita) ---
    if (propMatAlpha) {
        propMatAlpha->value = isDefault ? NULL : &material->alphaTest;
        propMatAlpha->animProp = isDefault ? -1 : AnimMatAlphaTest; propMatAlpha->animComp = AnimX;
    }
    // LOS TILDES ANIMABLES (AnimMatFlag: el componente dice cual) y que Lua cambia con setMaterial: su rombo a la derecha
    {
        struct { PropBool* b; int flag; } kFlags[] = {
            { propMatChk[3], AnimMatFlagLighting }, { propMatLightInd, AnimMatFlagLightIndirect },
            { propMatChk[2], AnimMatFlagVertexColor }, { propMatChk[0], AnimMatFlagFiltered },
            { propMatChk[4], AnimMatFlagRepeat }, { propMatChk[8], AnimMatFlagReflection },
            { propMatLines, AnimMatFlagLines }, { propMatChk[5], AnimMatFlagCulling }, { propMatSSR, AnimMatFlagSSR } };
        for (size_t q = 0; q < sizeof(kFlags) / sizeof(kFlags[0]); q++)
            if (kFlags[q].b) { kFlags[q].b->animProp = isDefault ? -1 : AnimMatFlag; kFlags[q].b->animComp = kFlags[q].flag; }
    }
    // --- LA RAMPA DEL TOON (Material::textureB): solo con el sombreado toon. La mezcla de texturas de antes ahora es una
    //     CAPA DE TEXTURA Mix con su factor (al abrir un proyecto viejo se convierte sola) ---
    if (propBtnTexB) {
        propBtnTexB->hidden = isDefault || !material || material->toon == 0;
        propBtnTexB->button->text = (material && material->textureB) ? TextureName(material->textureB) : std::string(T("No Toon Ramp"));
    }
    if (propMatMixB) propMatMixB->value = NULL;   // (el toon no usa la mezcla; la de las capas es su Factor)
    // el desplegable de MEZCLA solo tiene sentido con Transparent ON (sin blend, el modo no
    // se aplica); el de PROFUNDIDAD siempre, que es la mitad que el checkbox no mostraba.
    if (propBtnMix) {
        propBtnMix->hidden = (isDefault || !material->transparent);
        propBtnMix->button->text = material ? MixName(material->mix)
                                               : std::string(T("Alpha (normal)"));
    }
    if (propBtnDepth) {
        propBtnDepth->hidden = isDefault;
        propBtnDepth->button->text = material
            ? DepthName(material->depth_test, material->depth_write)
            : std::string(T("Test + Write (opaque)"));
    }
    // selector de la textura del normal map: visible SOLO si Normal Mapping esta tildado; muestra su nombre
    if (propBtnNormalTex) {
        propBtnNormalTex->hidden = isDefault;
        // GUARD material!=NULL (CRASH N95): el cubo de escena fresca (W3dNewSceneInit) tiene material==NULL
        // -> isDefault, pero ESTA linea derefenciaba material-> sin chequear (todo el resto del rebind SI guardea
        //    material NULL, ej. linea de propBtnTexture). En PC no se veia porque autocargaba una escena con material real.
        propBtnNormalTex->button->text = (material && material->normalMap && material->normalTexture)
            ? TextureName(material->normalTexture) : std::string(T("None"));
    }
    // LOS MAPAS del trazado de rayos: solo con "Ray Tracing" prendido (sin el, lo que se ve es lo que GL ES 1.1 puede
    // dibujar). El icono del primer boton chico dice que usa (numero o textura); el boton grande, la textura o el numero
    {
        // (la TRANSMISION y su IOR ya no son solo del trazado de rayos: la luz PBR de los shaders -GLES2, WebGL, Vulkan- los
        //  usa, y el pipeline fijo baja la opacidad con la transmision. Se ven siempre)
        const bool rt = !isDefault && material;
        const bool hasMat = !isDefault && material;
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) {
            PropButton* b = propMap[k];
            if (!b) continue;
            HiddenIfChanges(b, !hasMat || (k == W3D_MAP_IOR && !IORVisible(material)));
            if (!hasMat) continue;
            const bool withTex = material->mapWithTexture[k];
            VisibleIfChanges(b->extras[0], !withTex);
            b->button->dropdown = withTex;
            b->button->caretMenu = withTex;
            std::string t;
            b->button->fill = NULL;
            b->button->bar = -1.0f;
            if (withTex) t = material->mapTex[k] ? TextureName(material->mapTex[k]) : std::string(T("None"));
            else if (k == W3D_MAP_EMISSION) b->button->fill = material->emission;   // (el COLOR: su selector)
            else { float* v = MapValue(material, k); t = v ? NumMapText(*v) : std::string(); if (v) b->button->bar = MapBar(k, *v); }
            if (b->button->editField == NULL && b->button->text != t) { b->button->text = t; g_redraw = true; }
        }
        // el cuadradito del COLOR base (con Vertex Color no hay color base: se oculta)
        if (propBtnTexture && propBtnTexture->nExtras > 1) {
            Button* c = propBtnTexture->extras[0];
            c->fill = hasMat ? material->diffuse : NULL;
            const bool show = hasMat && !material->vertexColor;
            if (c->visible != show) { c->visible = show; PropertiesLayoutDirty = true; }
        }
        // la capa UV de cada mapa: AMARILLO si este objeto usa una PERSONALIZADA (se ve de un vistazo que es distinta a la
        // del indice del material); el cartelito dice "UV Map"
        static const float kYellow[4] = { 1.0f, 0.85f, 0.2f, 1.0f };
        Mesh* mAct = ActiveMeshUI();
        for (int k = 0; k < W3D_MAPS; k++) {
            PropButton* b = MapButton(this, k);
            if (!b || b->nExtras < 1 || !material) continue;
            Button* ub = b->extras[b->nExtras - 1];
            ub->help = "UV Map";
            const bool personal = mAct && mAct->UVIsPersonal(material, k);
            const float* c = personal ? kYellow : NULL;
            if (ub->textColor != c || ub->borderColor != c) { ub->textColor = c; ub->borderColor = c; g_redraw = true; }
        }
        if (propMatSSR) propMatSSR->value = (rt && w3dEngine::ShadingPerPixelSupported()) ? &material->ssr : NULL;
        // LOS CANALES ANIMABLES (el rombo de cada fila, formato/material-animado.md): el color base siempre; la emision,
        // la rugosidad, el metalico y el alfa en modo NUMERO (con su textura el numero no se usa). El material por
        // defecto y el de una libreria no se animan: sin rombos
        static const int kAnimMap[W3D_MAPS] = { -1, -1, AnimMatEmission, AnimMatRoughness, AnimMatMetallic, AnimMatAlpha,
                                                AnimMatTransmission, AnimMatIOR };
        if (propBtnTexture) { propBtnTexture->animProp = hasMat ? AnimMatColor : -1; propBtnTexture->animComp = AnimX; }
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++)
            if (propMap[k]) { propMap[k]->animProp = (hasMat && !material->mapWithTexture[k]) ? kAnimMap[k] : -1; propMap[k]->animComp = AnimX; }
        if (gPropMatEmitK) gPropMatEmitK->value = hasMat ? &material->emissionStrength : NULL;
    }
    const bool psx = !isDefault && material->UsesPSX();
    // CAPAS DE TEXTURA: debajo de la lista solo se muestran los campos de la capa elegida.
    if (propLayersTitle) {
        const int nLayers = isDefault ? 0 : (int)material->layers.size();
        propLayersTitle->hidden = isDefault;
        if (propListLayers) propListLayers->hidden = isDefault;   // (el material por defecto no se edita: sin la lista)
        const int sel = LayerPickedTex();   // (los campos son los de la capa elegida en la lista: la fila 0)
        for (int i = 0; i < kLayersUI; i++) {
            const bool has = !isDefault && i == 0 && sel >= 0 && sel < nLayers;
            propLayerTex[i]->hidden = !has;
            propLayerUV[i]->hidden = !has;
            propLayerMix[i]->hidden = !has;
            propLayerForce[i]->value = has ? &gLayerForcePct : NULL;
            propLayerForce[i]->animProp = has ? AnimMatLayerForce : -1;   // (animable: el factor de ESA capa)
            propLayerForce[i]->animComp = has ? sel : 0;
            if (has && !(g_propFloatEditing == propLayerForce[i])) gLayerForcePct = material->layers[(size_t)sel].force * 100.0f;
            propLayerOn[i]->value = has ? &material->layers[(size_t)sel].on : NULL;
            if (has) {
                const TexLayer& cap = material->layers[(size_t)sel];
                propLayerTex[i]->button->text = TextureName(cap.tex);
                propLayerUV[i]->button->text = LayerNameUV(cap.uvMap);
                propLayerMix[i]->button->text = T(W3dLayerMixName(cap.blend));
            }
        }
    }

    propMatChk[8]->name = T(psx ? "Project color" : "Reflection");
    propBtnReflectMode->name = T(psx ? "Projection" : "Matcap (hardware)");
    propBtnReflectMode->withLabel = psx;
    propPSXSpecular->value = psx && material->lighting ? material->specular : NULL;
    if (psx) {
        propMatChk[0]->value = NULL;
        HiddenIfChanges(propMap[W3D_MAP_EMISSION], true);
        if (gPropMatEmitK) gPropMatEmitK->value = NULL;
        HiddenIfChanges(propBtnTexB, true);
        propMatMixB->value = NULL;
        propMatLines->value = NULL;
        propMatThicknessLine->value = NULL;
    }
    if (!isDefault && (material->UsesFastShader() || psx)) {
        HiddenIfChanges(propBtnNormalTex,psx);
        HiddenIfChanges(propBtnReflectMode, !psx || !material->chrome);
        if (psx) propBtnReflectMode->button->text = T(material->reflectMode == 2 ? "Equirectangular" : "Spherical");
        propMatChk[8]->value=psx ? &material->chrome : NULL; propMatChk[10]->value=NULL;
        propMatSSR->value=NULL; propMatLightInd->value=NULL;
        HiddenIfChanges(propMap[W3D_MAP_METALLIC],true); HiddenIfChanges(propMap[W3D_MAP_ROUGHNESS],true);
        HiddenIfChanges(propMap[W3D_MAP_IOR],true); HiddenIfChanges(propMap[W3D_MAP_TRANSMISSION],true);
    }
    if (propMaterial && withShader) {
        std::vector<PropertieBase*>& v = propMaterial->properties;
        for (std::vector<PropertieBase*>::iterator row=std::find(v.begin(),v.end(),propMsgDefault);row!=v.end();++row) {
            PropertieBase* p=*row;
            if (p == propBtnShading || p == propBtnRenameMat || p == propListLayersMat || p == propLayerMatAdd || p == propLayerMatChange) continue;
            switch (p->GetType()) {
                case PropertyType::Bool:   ((PropBool*)p)->value = NULL; break;
                case PropertyType::Float:  ((PropFloat*)p)->value = NULL; break;
                case PropertyType::Color:  ((PropColor*)p)->value = NULL; break;
                case PropertyType::Button: ((PropButton*)p)->hidden = true; break;
                default:
                    if (p == propSepMat) propSepMat->hidden = true;
                    else if (p == propMsgDefault || p == propLayersTitle) ((PropLabel*)p)->hidden = true;
                    else if (p == propListLayers) propListLayers->hidden = true;   // (con el shader: sin las capas de textura)
                    break;
            }
        }
    }
    for(int i=0;i<w3dEngine::ShaderNumberInputs;i++){
        const W3dShaderInput* in=withShader ? ShaderInputAt(material,i,false) : NULL;
        float* value=in ? ShaderInputValue(*material,*in).value : NULL;
        PropFloat* number=propShaderNumber[i];
        PropColor* color=propShaderColor[i];
        float* numVal=in && in->type==W3dShaderFloat ? value : NULL;
        float* colorVal=in && in->type==W3dShaderColor ? value : NULL;
        if(number->value!=numVal || color->value!=colorVal || (in && number->name!=in->name)) {
            number->value=numVal; color->value=colorVal;
            if(in) { number->name=in->name; color->name=in->name; }
            PropertiesLayoutDirty=true;
        }
    }
    for(int i=0;i<w3dEngine::ShaderTextureInputs;i++){
        const W3dShaderInput* in=withShader ? ShaderInputAt(material,i,true) : NULL;
        PropButton* row=propShaderTexture[i];
        HiddenIfChanges(row,!in);
        if(in){
            const std::string& tex=ShaderInputValue(*material,*in).TexturePath();
            row->button->text=tex.empty() ? std::string(T("None")) : W3dShaderName(tex);
            if(row->name!=in->name){ row->name=in->name; PropertiesLayoutDirty=true; }
        }
    }

    PropertiesLayoutDirty = true; // el alto de la tarjeta pudo cambiar
}

void Properties::RefreshPropMeshParts(){
    if (ActiveObj->getType() != ObjectType::mesh){
        propMeshParts->visible = false;
        if (propMaterial) propMaterial->visible = PropsCurveActive() != NULL;
        if (PropsCurveActive()) Rebind();
        static_cast<PropListMeshParts*>(propMeshParts->properties[0])->mesh = NULL;
        return;
    }

    propMeshParts->visible = true;
    if (propMaterial) propMaterial->visible = true;
    Mesh* mesh = static_cast<Mesh*>(ActiveObj);
    PropListMeshParts* list = static_cast<PropListMeshParts*>(propMeshParts->properties[0]);
    list->mesh = mesh;
    list->selectIndex = (mesh->serial == gPickedMeshSerial && gPickedMeshPart >= 0 &&
                         gPickedMeshPart < (int)mesh->materialsGroup.size()) ? gPickedMeshPart : 0;
    list->FitWindow();

    if (mesh->materialsGroup.empty()) return;

    // "Delete" (botones[0] de la fila Delete|Rename) solo si hay MAS de 1 parte (no se borra la unica)
    if (propRowDelRow && !propRowDelRow->buttons.empty())
        propRowDelRow->buttons[0]->visible = (mesh->materialsGroup.size() > 1);
    // "Move Up/Down": la fila entera solo si hay >1 parte (el orden = orden de dibujado)
    if (propRowPartMove && propRowPartMove->buttons.size() >= 2) {
        bool m2 = (mesh->materialsGroup.size() > 1);
        propRowPartMove->buttons[0]->visible = m2;
        propRowPartMove->buttons[1]->visible = m2;
    }

    Rebind();
}

// el PropColor que tiene el picker abierto (borde verde en su fila)
static PropColor* gOpenColor = NULL;
// posicion en pantalla de la fila seleccionada por TECLADO (para abrir el ColorPicker con OK/Enter)
static int gColorSelSx = 0, gColorSelSy = 0;


void Properties::RefreshTargetProperties(){
    TextFieldContinueFocus();
    if (gRotationProperty.object && gRotationProperty.object != ActiveObj)
        FinishRotationProperty(gRotationProperty.row);
    if (gLightNumber.row && gLightNumber.light != ActiveObj) FinishLightNumber(gLightNumber.row);
    SyncAnimFps(); // el campo "FPS" refleja el AnimFPS real (el import lo pone al fps del archivo)
    SyncFieldsRender(this);   // Ruta y Nombre del render <-> g_render
    SyncRenderGame(this);   // un juego no tiene animacion: sin rango y Render Animation en gris
    SyncActiveCamChk();     // la casilla "Camara activa" de la tarjeta Camara (la pista la puede cambiar)
    // al cerrarse el picker, la fila del color pierde el borde verde
    if (gOpenColor && !PopUpActive) {
        gOpenColor->editing = false;
        gOpenColor = NULL;
        // FIX: el picker se cerro -> DESBLOQUEAR la nav de propiedades. EnterPropertieSelect dejaba
        // editando=true + ViewPortClickDown=true (el picker es modal) y nadie los reseteaba al cerrar ->
        // las propiedades quedaban "trabadas" (el color seguia activo).
        if (PropsActive) PropsActive->editing = false;
        ViewPortClickDown = false;
    }
    // (El band-aid per-frame de "Chrome 360" se SACO: ahora cada checkbox de material lleva onChange=RebindMaterial
    //  -> togglear Chrome/Normal Mapping re-arma la tarjeta al instante por CUALQUIER camino (click PC o teclado
    //  Symbian). Ver BuildGroups. Las visibilidades dependientes ya no necesitan un parche por-frame por-prop.)
    if (PropertiesLayoutDirty) {
        PropertiesLayoutDirty = false;
        Resize(width, height); // tambien recalcula la scrollbar
    }
    SyncObjectName(this); // el campo "Name": muestra el nombre del objeto y commitea lo editado al perder foco
    SyncResource(this);   // idem Name / Folder del RECURSO activo (su tarjeta, en la pestania 3)
    // proxy de POSICION 2D: muestra pos.x/y relativa al tamano de la UI (o en px con el checkbox)
    {
        Object* e2d = (ActiveObj && UI2D_IsElement2D(ActiveObj)) ? ActiveObj : NULL;
        if (e2d){
            float vw, vh; UI2D_CanvasSize(&vw, &vh);
            g_pos2dX = g_pos2dAbs ? e2d->pos.x * vw : e2d->pos.x;
            g_pos2dY = g_pos2dAbs ? e2d->pos.y * vh : e2d->pos.y;
            PropFloat* xs[6] = { rowsT2d.posX, rowsT2d.posY, rowsImg.posX, rowsImg.posY,
                                 rowsRect.posX, rowsRect.posY };
            for (int i = 0; i < 6; i++) if (xs[i]){
                xs[i]->unit = g_pos2dAbs ? "px" : "";
                xs[i]->fineStep  = g_pos2dAbs ? 1.0f  : 0.01f;
                xs[i]->thickStep = g_pos2dAbs ? 10.0f : 0.1f;
                xs[i]->dragStep  = g_pos2dAbs ? 1.0f  : 0.002f;
            }
        }
    }
    SyncText2D(this);       // idem para el campo "Text" del elemento de texto 2D
    SyncLodDist(this);      // y el campo "Distances" del objeto LOD
    SyncMirrorTarget(this); // y el campo "Target" del objeto Mirror
    SyncInstCopies(this);   // y las copias de un Array
    // (color y textura de particula ya no son campos de texto: color = PropColor/picker, textura = dropdown)
    SyncTextButton(this); // y el del boton 2D
    SyncBoneName(this);   // fila "Name" de la tarjeta Bones: renombra hueso + vertex group al commitear
    SyncBoneName2D(this); // idem para la tarjeta Armature 2D (huesos 2D del mesh)
    // UNIFORME de padding/margen: mientras el checkbox esta prendido los 4 lados siguen
    // al primero (el valor unico del panel bindea a Izq y aca se replica en vivo)
    if (ActiveObj){
        if (UI2D_IsElement2D(ActiveObj)){
            Element2D* eU = (Element2D*)ActiveObj;
            if (eU->padUni)  { eU->padRight = eU->padArr = eU->padBottom = eU->padLeft; }
            if (eU->marginUni) { eU->marginRight = eU->marginTop = eU->marginBottom = eU->marginLeft; }
        } else if (ActiveObj->getType() == ObjectType::ui){
            UI* uU = (UI*)ActiveObj;
            if (uU->padUni) { uU->padRight = uU->padArr = uU->padBottom = uU->padLeft; }
        }
    }
    if (!ActiveObj) {
        if (target) {
            target = NULL;
            // soltar el mesh de la lista de partes: quedaba un puntero
            // al mesh BORRADO y el proximo click/resize crasheaba
            if (propMeshParts && !propMeshParts->properties.empty()) {
                static_cast<PropListMeshParts*>(
                    propMeshParts->properties[0])->mesh = NULL;
                propMeshParts->visible = false;
            }
            Resize(width, height);
        }
        return;
    }
    // LO ESCRITO EN UN SCRIPT DEL OBJETO (un IDE, Guardar, Refresh): sus tarjetas se rearman con las propiedades nuevas.
    // Todo lo de abajo corre solo al cambiar de objeto, asi que una propiedad agregada al script despues de ponerlo en
    // el objeto no aparecia (ni cambiando de pestania, ni con Refresh) hasta sacarlo y volver a ponerlo. Solo si sus
    // scripts corren sin error: a medio escribir (un renglon todavia invalido) quedan las filas que habia
    { extern unsigned g_ideScriptVersion;
      if (scriptTextSeen != g_ideScriptVersion) {
          scriptTextSeen = g_ideScriptVersion;
          W3dScriptData* d = ActiveObj->scriptData;
          bool run = d && !d->scripts.empty();
          for (size_t i = 0; run && i < d->scripts.size(); i++) {
              std::vector<W3dScriptProp> tmp;
              run = W3dScriptReadProperties(d->scripts[i].path, &tmp);
          }
          if (run) { target = NULL; scriptSignature = -1; }
      } }
    Object* scriptHost = W3dScriptPanelHost(ActiveObj);
    const unsigned hostSerial = scriptHost ? scriptHost->serial : 0;
    if (ActiveObj == target && scriptHostSerial == hostSerial) return;
    scriptHostSerial = hostSerial;
    scriptSignature = -1;
    target = ActiveObj;

    //posicion
    static_cast<PropFloat*>(propTransform->properties[0])->value = &ActiveObj->pos.x;
    static_cast<PropFloat*>(propTransform->properties[1])->value = &ActiveObj->pos.z;
    static_cast<PropFloat*>(propTransform->properties[2])->value = &ActiveObj->pos.y;

    //rotacion: el MODO decide que campos se muestran y a que apuntan
    ActiveObj->UpdateDisplayRot(); // display fresco desde el quaternion
    int rm = ActiveObj->rotMode;
    propRotMode->button->text = T((rm == RotQuaternion) ? "Quaternion (WXYZ)"
                                : (rm == RotAxisAngle)  ? "Axis Angle" : "XYZ Euler");
    PropFloat* pw = static_cast<PropFloat*>(propTransform->properties[5]); // W
    PropFloat* px = static_cast<PropFloat*>(propTransform->properties[6]); // X
    PropFloat* py = static_cast<PropFloat*>(propTransform->properties[7]); // Y
    PropFloat* pz = static_cast<PropFloat*>(propTransform->properties[8]); // Z
    PropFloat* rows[] = { pw, px, py, pz };
    for (int i = 0; i < 4; i++) {
        PropFloat* row = rows[i];
        row->hasRange = rm == RotQuaternion;
        if (row->hasRange) row->SetRange(-1.0f, 1.0f);
        row->dragStep = rm == RotQuaternion ? 0.005f : 0.1f;
        row->thickStep = rm == RotQuaternion ? 0.05f : 0.1f;
    }
    if (rm == RotQuaternion){
        // el panel edita la COPIA de display (rotQuat); SyncActiveRotation la baja al quaternion real
        pw->name = T("Rotation W"); pw->value = &ActiveObj->rotQuat.w; pw->unit = "";
        px->name = "X"; px->value = &ActiveObj->rotQuat.x; px->unit = "";
        py->value = &ActiveObj->rotQuat.z; py->unit = "";   // (Z-arriba: la "Y" es la z interna)
        pz->value = &ActiveObj->rotQuat.y; pz->unit = "";
    } else if (rm == RotAxisAngle){
        pw->name = T("Rotation W"); pw->value = &ActiveObj->rotAngle; pw->unit = "°";
        px->name = "X"; px->value = &ActiveObj->rotAxis.x; px->unit = "";
        py->value = &ActiveObj->rotAxis.z; py->unit = "";   // (Z-arriba)
        pz->value = &ActiveObj->rotAxis.y; pz->unit = "";
    } else { // XYZ Euler
        pw->value = NULL; // oculto (Resize devuelve 0; el teclado lo saltea)
        px->name = T("Rotation X"); px->value = &ActiveObj->rotEuler.x; px->unit = "°";
        py->value = &ActiveObj->rotEuler.z; py->unit = "°";   // (Z-arriba: la "Z" es el giro sobre la vertical)
        pz->value = &ActiveObj->rotEuler.y; pz->unit = "°";
    }

    //escala (indices corridos +2 por el Mode y el W)
    static_cast<PropFloat*>(propTransform->properties[10])->value = &ActiveObj->scale.x;
    static_cast<PropFloat*>(propTransform->properties[11])->value = &ActiveObj->scale.z;   // (Z-arriba: la "Z" es la altura)
    static_cast<PropFloat*>(propTransform->properties[12])->value = &ActiveObj->scale.y;
    if (propObjVisible) propObjVisible->value = &ActiveObj->visible;       // checkboxes visible/render
    if (propObjRender)  propObjRender->value  = &ActiveObj->renderable;
    if (propObjRelLines) propObjRelLines->value = &ActiveObj->showRelationshipsLines;
    if (propObjStatic) propObjStatic->value = &ActiveObj->isStatic;
    { const bool mesh = ActiveObj->getType() == ObjectType::mesh;
      if (propObjProjShadow) propObjProjShadow->value = mesh ? &ActiveObj->projectsShadow : NULL;
      if (propObjRecShadow)  propObjRecShadow->value  = mesh ? &ActiveObj->receivesShadow : NULL;
      if (propObjBounces)     propObjBounces->value     = mesh ? &ActiveObj->bouncesLight : NULL;
      if (propObjPicker)   propObjPicker->value   = mesh ? &ActiveObj->catchesShadows : NULL;
      if (propObjInProbes)   propObjInProbes->value   = mesh ? &ActiveObj->inProbes : NULL; }

    //Mesh Parts
    RefreshPropMeshParts();

    // TEXTO 2D: bindea la tarjeta (NULL/labels segun el activo sea o no un Text2D)
    if (propText2D && propT2dSize){
        Text2D* t = (ActiveObj && ActiveObj->getType() == ObjectType::text2d) ? (Text2D*)ActiveObj : NULL;
        propT2dSize->value  = t ? &t->size   : NULL;
        propT2dColor->value = (t && t->palColor < 0) ? t->color : NULL;
        propT2dColor->palRef = t ? &t->palColor : NULL; propT2dColor->palObj = t;
        if (propT2dPal && t) propT2dPal->button->text = PalName(t, t->palColor);
        Bind2D(rowsT2d, t);
        if (propT2dDec)  propT2dDec->value  = (t && t->type == 2) ? &t->decimals : NULL;
        if (propT2dAutoSize) propT2dAutoSize->value = t ? &t->autoSize : NULL;
        if (propT2dLines && t) propT2dLines->button->text = T2dLineName(t->lines);
        if (t){
            propT2dText->field.SetText(t->text);
            propT2dAlignH->button->text = T2dAlignName(t->alignH, true);
            propT2dAlignV->button->text = T2dAlignName(t->alignV, false);
            propT2dFont->button->text   = Font2DName(t->source);
            if (propT2dType) propT2dType->button->text = T2dTypeName(t->type);
        }
    }
    // IMAGEN 2D: bindea la tarjeta (NULL/labels segun el activo sea o no una Image2D)
    if (propImage2D && rowsImg.width){
        Image2D* im = (ActiveObj && ActiveObj->getType() == ObjectType::image2d) ? (Image2D*)ActiveObj : NULL;
        const W3dStrip* strip = im ? W3dStripOf(im) : NULL;
        const bool adjustment = strip && strip->adjustment;
        propImage2D->name = T(adjustment ? "Adjustment Layer" : "Image");
        propImgTexture->hidden = propImgMode->hidden = propImgMix->hidden = propImgPal->hidden = adjustment;
        rowsImg.anchor->hidden = rowsImg.unit->hidden = adjustment;
        Image2D* owner = im;
        if (adjustment) im = NULL;
        Bind2D(rowsImg, im);
        if (adjustment) rowsImg.opac->value = &owner->opacity;
        if (propImgColor){ propImgColor->value = (im && im->palTint < 0) ? im->color : NULL;
                           propImgColor->palRef = im ? &im->palTint : NULL; propImgColor->palObj = im; }
        if (propImgPal && im) propImgPal->button->text = PalName(im, im->palTint);
        if (propImgAlpha) propImgAlpha->value = im ? &im->useAlpha : NULL;
        if (propImgMix) propImgMix->button->text = im ? MixName(im->mix) : std::string(T("Blend"));
        if (propImgFilter) propImgFilter->value = im ? &im->filtered : NULL;
        if (im){
            propImgTexture->button->text = im->texture.empty() ? std::string(T("Choose..."))
                                                               : FileName(im->texture);
            propImgMode->button->text   = ImgModeName(im->mode);
        }
    }
    // RECTANGULO 2D
    if (propRect2D && rowsRect.width){
        Rect2D* r = (ActiveObj && ActiveObj->getType() == ObjectType::rect2d) ? (Rect2D*)ActiveObj : NULL;
        Bind2D(rowsRect, r);
        if (propRectColor){ propRectColor->value = (r && r->palColor < 0) ? r->color : NULL;
                            propRectColor->palRef = r ? &r->palColor : NULL; propRectColor->palObj = r; }
        if (propRectPal && r) propRectPal->button->text = PalName(r, r->palColor);
    }
    // CONTENEDOR 2D
    if (propCont2D && rowsCont.width){
        Container2D* c = (ActiveObj && ActiveObj->getType() == ObjectType::cont2d) ? (Container2D*)ActiveObj : NULL;
        Bind2D(rowsCont, c);
    }
    // SLICE 9
    if (propS9card && rowsS9.width){
        Slice9* s9 = (ActiveObj && ActiveObj->getType() == ObjectType::slice9) ? (Slice9*)ActiveObj : NULL;
        Bind2D(rowsS9, s9);
        if (propS9BorderX) propS9BorderX->value = s9 ? &s9->borderX : NULL;
        if (propS9BorderY) propS9BorderY->value = s9 ? &s9->borderY : NULL;
        if (propS9EscBorder) propS9EscBorder->value = s9 ? &s9->borderScale : NULL;
        if (propS9Color){ propS9Color->value = (s9 && s9->palTint < 0) ? s9->color : NULL;
                          propS9Color->palRef = s9 ? &s9->palTint : NULL; propS9Color->palObj = s9; }
        if (propS9Pal && s9) propS9Pal->button->text = PalName(s9, s9->palTint);
        if (propS9Filter) propS9Filter->value = s9 ? &s9->filtered : NULL;
        if (s9){
            propS9Texture->button->text = s9->texture.empty() ? std::string(T("Choose..."))
                                                              : FileName(s9->texture);
        }
    }
    // BOTON 2D
    if (propBtn2D && propBtnSize){
        Button2D* b = (ActiveObj && ActiveObj->getType() == ObjectType::button2d) ? (Button2D*)ActiveObj : NULL;
        propBtnSize->value = b ? &b->size : NULL;
        if (propBtnPad)  propBtnPad->value  = b ? &b->pad : NULL;
        Bind2D(rowsBtn, b);
        const bool artOnly = b && b->UsesBackgroundSize();
        rowsBtn.width->value = artOnly ? &b->width : NULL;
        rowsBtn.height->value = artOnly ? &b->height : NULL;
        propBtnFilter->value = b ? &b->filtered : NULL;
        for (int i = 0; i < 4; ++i) {
            propBtnIconUV[i]->value = b && !b->icon.empty() ? &b->iconUV[i] : NULL;
        }
        if (propBtnColBackground){ propBtnColBackground->value = (b && b->palBackground < 0) ? b->backgroundColor : NULL;
                              propBtnColBackground->palRef = b ? &b->palBackground : NULL; propBtnColBackground->palObj = b; }
        if (propBtnColText){ propBtnColText->value = (b && b->palText < 0) ? b->textColor : NULL;
                              propBtnColText->palRef = b ? &b->palText : NULL; propBtnColText->palObj = b; }
        if (propBtnColBorder){ propBtnColBorder->value = (b && b->palBorder < 0) ? b->borderColor : NULL;
                              propBtnColBorder->palRef = b ? &b->palBorder : NULL; propBtnColBorder->palObj = b; }
        if (propBtnColHover){ propBtnColHover->value = (b && b->palHover < 0) ? b->colorHover : NULL;
                              propBtnColHover->palRef = b ? &b->palHover : NULL; propBtnColHover->palObj = b; }
        if (b){
            if (propBtnPalBackground) propBtnPalBackground->button->text = PalName(b, b->palBackground);
            if (propBtnPalText) propBtnPalText->button->text = PalName(b, b->palText);
            if (propBtnPalBorder) propBtnPalBorder->button->text = PalName(b, b->palBorder);
            if (propBtnPalHover) propBtnPalHover->button->text = PalName(b, b->palHover);
        }
        if (propBtnTexBX) propBtnTexBX->value = (b && !b->textureBackground.empty()) ? &b->borderTexX : NULL;
        if (propBtnTexBY) propBtnTexBY->value = (b && !b->textureBackground.empty()) ? &b->borderTexY : NULL;
        if (propBtnTexEsc) propBtnTexEsc->value = (b && !b->textureBackground.empty()) ? &b->borderScaleTex : NULL;
        if (b){
            if (propBtnIcon) propBtnIcon->button->text = b->icon.empty() ? std::string(T("Choose..."))
                                                                            : FileName(b->icon);
            if (propBtnTex) propBtnTex->button->text = b->textureBackground.empty() ? std::string(T("Choose..."))
                                                                               : FileName(b->textureBackground);
        }
    }
    // VIDEO 2D
    if (propVid2D && rowsVid.width){
        Video2D* v = (ActiveObj && ActiveObj->getType() == ObjectType::video2d) ? (Video2D*)ActiveObj : NULL;
        Bind2D(rowsVid, v);
        if (propVidLoop) propVidLoop->value = v ? &v->loop : NULL;
        if (propVidAlpha) propVidAlpha->value = v ? &v->useAlpha : NULL;
        if (propVidPlay) propVidPlay->value = v ? &v->play : NULL;
        if (propVidFilter) propVidFilter->value = v ? &v->filtered : NULL;
        if (v){
            if (propVidFile) propVidFile->button->text = v->video.empty() ? std::string(T("Choose..."))
                                                                                : FileName(v->video);
            if (propVidMode) propVidMode->button->text = ImgModeName(v->mode);
        }
    }
    // EXPANDIR
    if (propExp2D && propExpWeight){
        Expand2D* ex = (ActiveObj && ActiveObj->getType() == ObjectType::expand2d) ? (Expand2D*)ActiveObj : NULL;
        propExpWeight->value = ex ? &ex->weight : NULL;
    }
    // SCRIPT: reconstruir LAS TARJETAS (una por script) si cambio algo
    if (propControl){
        Object* host = W3dScriptPanelHost(ActiveObj);
        W3dScriptData* d = host ? host->scriptData : NULL;
        int signature = (int)(((size_t)ActiveObj) & 0xffff) * 31;
        if (d) for (size_t i = 0; i < d->scripts.size(); i++)
            signature += (int)d->scripts[i].path.size() + (int)d->scripts[i].refs.size() * 1000 + (int)i * 7;
        if (signature != scriptSignature){
            ScriptValsClear(this);
            ScriptSchema& gScriptPropsMulti = gScriptSchemas[this];   // las filas de valor viven lo que las tarjetas
            for (int c = 0; c < kMaxScriptCards; c++){
                GroupPropertie* g = propScriptCards[c];
                for (size_t i = 0; i < g->properties.size(); i++){
                    // el foco de texto/numpad puede estar en una fila de VALOR que se
                    // destruye: soltarlo (mismo criterio que la tarjeta Paletas)
                    PropertieBase* pr = g->properties[i];
                    if (pr->GetType() == PropertyType::Float){
                        PropFloat* pf = (PropFloat*)pr;
                        if (g_activeTextField == &pf->field) g_activeTextField = NULL;
                        if (g_propFloatEditing == pf) g_propFloatEditing = NULL;
                    }
                    if (pr->GetType() == PropertyType::Text &&
                        g_activeTextField == &((PropText*)pr)->field)
                        g_activeTextField = NULL;
                    delete pr;
                }
                g->properties.clear();
                if (!ActiveObj || !d || c >= (int)d->scripts.size()) continue;
                // [0] el ARCHIVO del script (click: elegir otro)
                g->name = FileName(d->scripts[c].path);
                PropButton* pa = new PropButton(T("File"));
                pa->withLabel = true;
                pa->button->text = FileName(d->scripts[c].path);
                pa->action = ActionScriptCardRow;
                g->properties.push_back(pa);
                // [1..n] sus propiedades expuestas
                std::vector<W3dScriptProp> props;
                W3dScriptReadProperties(d->scripts[c].path, &props);
                gScriptPropsMulti.push_back(props);
                for (size_t pi = 0; pi < props.size(); pi++){
                    if (props[pi].type == 2){
                        // propiedad de VALOR: editor nativo segun el subtipo. El valor
                        // mostrado es el configurado de ESTA instancia (o el default del
                        // .lua); editar lo escribe como string en refs (ScriptValSave).
                        std::string val = ScriptDisplayValue(host, c, props[pi]);
                        ScriptValRow* r = new ScriptValRow();
                        r->card = c; r->index = (int)pi; r->last = val;
                        if (props[pi].subtype == 0){
                            PropFloat* pf = new PropFloat(props[pi].name);
                            r->f = (float)atof(val.c_str());
                            r->last = ScriptValFmtFloat(r->f);
                            pf->value = &r->f;
                            // default declarado SIN punto -> se edita como entero (id, frame)
                            pf->integer = (props[pi].defaultValue.find('.') == std::string::npos &&
                                          props[pi].defaultValue.find('e') == std::string::npos &&
                                          props[pi].defaultValue.find('E') == std::string::npos);
                            pf->onChange = ScriptValsSync;
                            r->pf = pf;
                            g->properties.push_back(pf);
                        } else if (props[pi].subtype == 1){
                            PropBool* pb = new PropBool(props[pi].name);
                            r->b = (val == "true" || val == "1");
                            pb->value = &r->b;
                            pb->onChange = ScriptValsSync;
                            r->pb = pb;
                            g->properties.push_back(pb);
                        } else {
                            PropText* pt = new PropText(props[pi].name, val);
                            r->pt = pt;
                            g->properties.push_back(pt);
                        }
                        gScriptRows[this].push_back(r);
                        g->properties.back()->animProp = AnimScript;
                        g->properties.back()->animComp = W3dScriptBindChannel(ActiveObj, host, c, props[pi]);
                        continue;
                    }
                    if (props[pi].type == 3) {
                        // un BOTON (una funcion del script): lo que dice, y al tocarlo la llama (ActionScriptCardRow)
                        PropButton* pbt = new PropButton(props[pi].label.empty() ? props[pi].name : props[pi].label, -1);
                        pbt->action = ActionScriptCardRow;
                        g->properties.push_back(pbt);
                        continue;
                    }
                    PropButton* pb = new PropButton(props[pi].name);
                    pb->withLabel = true;
                    pb->button->dropdown = true;
                    ScriptValRow* r = new ScriptValRow();
                    r->card = c; r->index = (int)pi; r->button = pb;
                    gScriptRows[this].push_back(r);
                    pb->animProp = AnimScript;
                    pb->animComp = W3dScriptBindChannel(ActiveObj, host, c, props[pi]);
                    pb->button->text = ScriptDisplayValue(host, c, props[pi]);
                    pb->action = ActionScriptCardRow;
                    g->properties.push_back(pb);
                }
                // (sin fila "Quitar script": quitarlo es el boton Quitar de la tarjeta Control, con el script elegido en
                //  la lista; tenerlo en las dos tarjetas era repetir lo mismo)
            }
            scriptSignature = signature;
            PropertiesLayoutDirty = true;   // cambio la cantidad de tarjetas visibles
        }
        // commit de las filas de VALOR editadas (texto tipeado, checkbox, arrastre):
        // corre por frame, ademas del onChange, para no perder el tipeo del PropText
        // la tarjeta Control ya no bindea nombre ni visibilidad: es la LISTA de scripts
        // (ver UpdateTabs, que la sigue al objeto activo)
    }
    // PALETAS del PROYECTO: reconstruir las filas si cambio la cantidad de
    // colores/paletas o la paleta en edicion (gPalEdit). La tarjeta vive en
    // la pestania 0 (proyecto): no depende del objeto activo.
    if (propPalette){
        std::vector<Palette>& ps = W3dPalettes();
        // gPalEdit = la paleta ASIGNADA al objeto activo (-1 = "Igual que el padre", hereda).
        // La tarjeta FUSIONA la seleccion del objeto con la gestion: se edita la paleta que usa
        // el objeto. Sin objeto o heredando (gPalEdit<0) solo se muestra el desplegable.
        gPalEdit = -1;
        if (ActiveObj && !ActiveObj->palette.empty())
            for (size_t i = 0; i < ps.size(); i++)
                if (ps[i].name == ActiveObj->palette) { gPalEdit = (int)i; break; }
        int n = (gPalEdit >= 0 && gPalEdit < (int)ps.size()) ? (int)ps[gPalEdit].colors.size() : 0;
        int signature = 1 + n + (gPalEdit + 2) * 1000 + (int)ps.size() * 100000;
        if (signature != paletteRows){
            for (size_t i = 0; i < propPalette->properties.size(); i++){
                PropertieBase* p = propPalette->properties[i];
                // si el foco de texto estaba en el nombre de una fila que se destruye,
                // soltarlo (si no, g_activeTextField queda apuntando a memoria borrada)
                if (p->GetType() == PropertyType::Color){
                    PropColorPal* pp = (PropColorPal*)p;
                    if (pp->PaletteIdx() >= 0 && g_activeTextField == &pp->field)
                        g_activeTextField = NULL;
                }
                if (p->GetType() == PropertyType::Text &&
                    g_activeTextField == &((PropText*)p)->field)
                    g_activeTextField = NULL;
                delete p;
            }
            propPalette->properties.clear();
            propPaletteSel = NULL;
            propPaletteName = NULL;
            // [0] el desplegable: cual paleta EDITA la tarjeta / nueva / borrar
            propPaletteSel = new PropButton(T("Palette"));
            propPaletteSel->withLabel = true;
            propPaletteSel->button->dropdown = true;
            propPaletteSel->button->text = (gPalEdit >= 0 && gPalEdit < (int)ps.size())
                                              ? ps[gPalEdit].name : std::string(T("Same as parent"));
            propPaletteSel->action = ActionMenuPalettes;
            propPalette->properties.push_back(propPaletteSel);
            if (gPalEdit >= 0 && gPalEdit < (int)ps.size()){
                // [1] el NOMBRE de la paleta en edicion (renombra en vivo,
                // propagando a las selecciones: SyncPaletteName)
                propPaletteName = new PropText(T("Name"), ps[gPalEdit].name);
                propPalette->properties.push_back(propPaletteName);
                // una fila COMPACTA por color: nombre editable + swatch + boton X.
                // OJO invariantes: el nombre y la X actuan sobre TODAS las paletas
                // (via W3dPaletteDeleteColor); el swatch edita SOLO la editada.
                std::vector<PaletteColor>& cs = ps[gPalEdit].colors;
                for (int i = 0; i < n; i++){
                    PropColorPal* col = new PropColorPal(cs[i].name, i);
                    col->value = cs[i].rgba;    // punteros ESTABLES (colores con reserve)
                    col->palName = &cs[i].name;
                    propPalette->properties.push_back(col);
                }
                PropButton* more = new PropButton(T("Add Color"), IconType::material);
                more->action = ActionPaletteAdd;
                propPalette->properties.push_back(more);
            }
            paletteRows = signature;
            PropertiesLayoutDirty = true;   // cambio la altura de la tarjeta
        }
        // el nombre editable de la paleta (commit en vivo + display al desenfocar)
        SyncPaletteName(this);
        // INVARIANTE: los NOMBRES de los colores van por INDICE y son los
        // mismos en TODAS las paletas (renombrar uno en la tarjeta lo
        // renombra en todas; la fuente es la paleta en edicion)
        // ...y ademas son UNICOS entre si (el rename in-place de la fila PropColorPal no
        // chequeaba nada: dos colores homonimos eran triviales)
        if (gPalEdit >= 0 && gPalEdit < (int)ps.size())
            for (size_t i = 0; i < ps[gPalEdit].colors.size(); i++){
                const std::string free = W3dPaletteFreeNameColor(ps[gPalEdit].colors[i].name, (int)i);
                if (free != ps[gPalEdit].colors[i].name) ps[gPalEdit].colors[i].name = free;
                const std::string& src = ps[gPalEdit].colors[i].name;
                for (size_t j = 0; j < ps.size(); j++)
                    if ((int)j != gPalEdit && i < ps[j].colors.size() &&
                        ps[j].colors[i].name != src)
                        ps[j].colors[i].name = src;
            }
    }
    // la SELECCION de paleta del objeto activo ("Igual que el padre" o una del proyecto)
    if (propPaletteObjSel)
        propPaletteObjSel->button->text = (ActiveObj && !ActiveObj->palette.empty())
                                             ? ActiveObj->palette
                                             : std::string(T("Same as parent"));
    // UI: la tarjeta de la raiz de la interfaz. Las filas responsive solo aparecen con
    // "como el render" apagado (value NULL / oculto: no ocupan fila).
    if (propUIShow3D){
        UI* u = (ActiveObj && ActiveObj->getType() == ObjectType::ui) ? (UI*)ActiveObj : NULL;
        propUIShow3D->value = u ? &u->showIn3D : NULL;
        bool resp = (u && !u->sameAsRender);
        if (propUIEqualRender) propUIEqualRender->value = u ? &u->sameAsRender : NULL;
        if (propUIInTree) propUIInTree->value = u ? &u->inTree : NULL;
        if (propUIWidth) propUIWidth->value = resp ? &u->width : NULL;
        if (propUIHeight)  propUIHeight->value  = resp ? &u->height  : NULL;
        if (propUIres){     propUIres->hidden = !resp;
                            if (u) propUIres->button->text = UIResName(u->resPreset); }
        if (propUIAspect){ propUIAspect->hidden = !resp;
                            if (u) propUIAspect->button->text = UIAspectName(u->aspectPreset); }
        if (propUIRotate)    propUIRotate->hidden = !resp;
        if (propUIFill)      propUIFill->value = resp ? &u->fillScreen : NULL;
        if (propUIopac)     propUIopac->value = u ? &u->opacity : NULL;
        if (propUIcolor)    propUIcolor->value = u ? u->color : NULL;
        if (propUIScaleEqual) propUIScaleEqual->value = u ? &u->equalScaleEditor : NULL;
        // tildado "igual que el editor": ocultar el valor manual (PropFloat con value NULL no se muestra, igual que
        // ancho/alto en no-responsive); destildado: editable como antes.
        if (propUIScale)   propUIScale->value = (u && !u->equalScaleEditor) ? &u->scaleGlobal : NULL;
    }
    // Children (padding por lado + layout + gap): del elemento 2D o UI activo
    if (propChildrenPadLeft){
        float *pi = NULL, *pd = NULL, *pa = NULL, *pb = NULL;
        if (ActiveObj){
            if (ActiveObj->getType() == ObjectType::ui){
                UI* u2 = (UI*)ActiveObj;
                pi = &u2->padLeft; pd = &u2->padRight; pa = &u2->padArr; pb = &u2->padBottom;
            } else if (UI2D_IsElement2D(ActiveObj)){
                Element2D* e2 = (Element2D*)ActiveObj;
                pi = &e2->padLeft; pd = &e2->padRight; pa = &e2->padArr; pb = &e2->padBottom;
            }
        }
        // el padding puede editarse con UN solo valor (uniforme; el valor unico ES padLeft
        // y el sincronizador per-frame replica a los otros 3) o POR LADO
        bool* pu = NULL;
        if (ActiveObj){
            if (ActiveObj->getType() == ObjectType::ui) pu = &((UI*)ActiveObj)->padUni;
            else if (UI2D_IsElement2D(ActiveObj)) pu = &((Element2D*)ActiveObj)->padUni;
        }
        bool uni = (pu && *pu);
        if (propChildrenPadUni)   propChildrenPadUni->value   = pu;
        if (propChildrenPadAll) propChildrenPadAll->value = (pi && uni) ? pi : NULL;
        propChildrenPadLeft->value   = uni ? NULL : pi;
        propChildrenPadRight->value  = uni ? NULL : pd;
        propChildrenPadTop->value    = uni ? NULL : pa;
        propChildrenPadBottom->value = uni ? NULL : pb;
        int* lay = ChildrenLayoutOf(ActiveObj);
        if (propChildrenGap) propChildrenGap->value = (lay && *lay != 0) ? ChildrenGapOf(ActiveObj) : NULL;
        if (propChildrenLayout && lay) propChildrenLayout->button->text = ChildrenNameLayout(*lay);
        // Fit y Align: solo con layout activo (Align ademas solo con ajuste MINIMO).
        // Distribucion: solo con ajuste MINIMO (con estirar no hay sobrante que
        // repartir); con una distribucion activa el Align no aplica y se oculta.
        int* settings = ChildrenFitOf(ActiveObj);
        int* to       = ChildrenAlignOf(ActiveObj);
        int* di       = ChildrenDistribOf(ActiveObj);
        if (propChildrenFit){
            propChildrenFit->hidden = !(lay && *lay != 0);
            if (settings) propChildrenFit->button->text = ChildrenFitName(*settings);
        }
        if (propChildrenDistrib){
            propChildrenDistrib->hidden = !(lay && *lay != 0 && settings && *settings == 1);
            if (di) propChildrenDistrib->button->text = ChildrenDistribName(*di);
        }
        if (propChildrenAlign){
            propChildrenAlign->hidden = !(lay && *lay != 0 && settings && *settings == 1 &&
                                       (!di || *di == 0));
            if (to) propChildrenAlign->button->text = ChildrenAlignName(*to);
        }
        bool* pgpx = ChildrenPadGapPxOf(ActiveObj);
        if (propChildrenPx) propChildrenPx->value = pgpx;
        // overflow + scroll (los Scroll X/Y solo aparecen con el scroll permitido)
        if (propChildrenClipX)  propChildrenClipX->value  = ChildrenClipXOf(ActiveObj);
        if (propChildrenClipY)  propChildrenClipY->value  = ChildrenClipYOf(ActiveObj);
        if (propChildrenScroll) propChildrenScroll->value = ChildrenScrollOf(ActiveObj);
        bool* scr = ChildrenScrollOf(ActiveObj);
        if (propChildrenScrollX) propChildrenScrollX->value = (scr && *scr) ? ChildrenScrollXOf(ActiveObj) : NULL;
        if (propChildrenScrollY) propChildrenScrollY->value = (scr && *scr) ? ChildrenScrollYOf(ActiveObj) : NULL;
        // unidades y rangos segun el modo (px o proporcion)
        bool inPx = !pgpx || *pgpx;
        PropFloat* pads[5] = { propChildrenPadLeft, propChildrenPadRight, propChildrenPadTop, propChildrenPadBottom,
                               propChildrenPadAll };
        for (int k = 0; k < 5; k++) if (pads[k]){
            pads[k]->unit = inPx ? "px" : "";
            pads[k]->SetRange(0.0f, inPx ? 2048.0f : 0.49f);
            pads[k]->fineStep = inPx ? 1.0f : 0.005f;
            pads[k]->thickStep = inPx ? 10.0f : 0.05f;
            pads[k]->dragStep = inPx ? 1.0f : 0.002f;
        }
        if (propChildrenGap){
            propChildrenGap->unit = inPx ? "px" : "";
            propChildrenGap->SetRange(0.0f, inPx ? 1024.0f : 1.0f);
            propChildrenGap->fineStep = inPx ? 1.0f : 0.005f;
            propChildrenGap->thickStep = inPx ? 10.0f : 0.05f;
            propChildrenGap->dragStep = inPx ? 1.0f : 0.002f;
        }
    }
    // MARGEN + EXPANDIR del elemento activo (solo aplican con el padre en filas/columnas;
    // la visibilidad de la tarjeta se decide aparte). Uniforme: mismo criterio que padding.
    if (propMarginExp){
        Element2D* em = NULL;
        if (ActiveObj && UI2D_IsElement2D(ActiveObj) &&
            ActiveObj->getType() != ObjectType::expand2d){
            int* layP = ChildrenLayoutOf(ActiveObj->Parent);
            if (layP && *layP != 0) em = (Element2D*)ActiveObj;
        }
        bool mu = (em && em->marginUni);
        propMarginExp->value = em ? &em->expand : NULL;
        if (propMarginUni)   propMarginUni->value   = em ? &em->marginUni : NULL;
        if (propMarginAll) propMarginAll->value = (em && mu)  ? &em->marginLeft : NULL;
        if (propMarginLeft)   propMarginLeft->value   = (em && !mu) ? &em->marginLeft : NULL;
        if (propMarginRight)   propMarginRight->value   = (em && !mu) ? &em->marginRight : NULL;
        if (propMarginTop)   propMarginTop->value   = (em && !mu) ? &em->marginTop : NULL;
        if (propMarginBottom)   propMarginBottom->value   = (em && !mu) ? &em->marginBottom : NULL;
        // la unidad del margen la decide el PADRE (px o proporcional, como su gap)
        bool* pgP = em ? ChildrenPadGapPxOf(ActiveObj->Parent) : NULL;
        bool mPx = !pgP || *pgP;
        PropFloat* ms[5] = { propMarginAll, propMarginLeft, propMarginRight, propMarginTop, propMarginBottom };
        for (int k = 0; k < 5; k++) if (ms[k]){
            ms[k]->unit = mPx ? "px" : "";
            ms[k]->SetRange(0.0f, mPx ? 2048.0f : 0.49f);
            ms[k]->fineStep = mPx ? 1.0f : 0.005f;
            ms[k]->thickStep = mPx ? 10.0f : 0.05f;
            ms[k]->dragStep = mPx ? 1.0f : 0.002f;
        }
    }
    // si el PADRE esta en filas/columnas, la posicion del hijo no se edita (se acomoda sola)
    {
        Object* e2d = (ActiveObj && UI2D_IsElement2D(ActiveObj)) ? ActiveObj : NULL;
        int* layParent = e2d ? ChildrenLayoutOf(e2d->Parent) : NULL;
        bool inLayout  = (layParent && *layParent != 0);
        // el PESO solo cuenta (y se muestra) cuando el padre esta en filas/columnas; ahi la posicion no se edita (antes
        // el Video quedaba afuera de esa regla)
        float* weight = (e2d && inLayout) ? &((Element2D*)e2d)->weight : NULL;
        Rows2D* rows[7] = { &rowsT2d, &rowsImg, &rowsRect, &rowsCont, &rowsS9, &rowsVid, &rowsBtn };
        const int types[7] = { ObjectType::text2d, ObjectType::image2d, ObjectType::rect2d, ObjectType::cont2d,
                               ObjectType::slice9, ObjectType::video2d, ObjectType::button2d };
        for (int k = 0; k < 7; k++) {
            if (rows[k]->weight) rows[k]->weight->value = (e2d && (int)e2d->getType() == types[k]) ? weight : NULL;
            if (inLayout && rows[k]->posX) { rows[k]->posX->value = NULL; rows[k]->posY->value = NULL; rows[k]->posAbs->value = NULL; }
        }
    }

    // LUZ: bindea TODAS las propiedades por member (NULL si el activo no es luz -> no editable). Guard contra
    // punteros sin construir (propLightType == el primero de los nuevos) -> nunca deref de basura.
    if (propLight && propLightType){
        bool isLight = ActiveObj->getType() == ObjectType::light;
        Light* l = isLight ? static_cast<Light*>(ActiveObj) : NULL;
        // (las filas del cono solo en un Foco, la atenuacion no en un Sol ni en una de Area -la de area cae sola, como una
        //  superficie-, la forma y el tamanio solo en una de Area)
        const int type = l ? LightType(l) : 0;
        const bool hide = (l == NULL);
        if (propLightType->hidden != hide) { propLightType->hidden = hide; PropertiesLayoutDirty = true; }
        propLightType->button->text = T(kLightTypes[type]);
        static int typePrev = -1;
        if (type != typePrev) { typePrev = type; PropertiesLayoutDirty = true; }
        if (propLightIgnOrder) propLightIgnOrder->value = l ? &l->ignoreOrder : NULL;
        if (l) g_lightGLIdx = (float)(l->LightID - GL_LIGHT0);
        propLightGL->value       = l ? &g_lightGLIdx     : NULL;
        propLightDiffuse->value  = l ? l->diffuse        : NULL;
        if (propLightIntens) propLightIntens->value = l ? &l->intensity : NULL;
        propLightAmbient->value  = l ? l->ambient        : NULL;
        propLightSpecular->value = l ? l->specular       : NULL;
        propLightAttC->value     = (l && type != 1 && type != 3) ? &l->attConstant   : NULL;
        propLightAttL->value     = (l && type != 1 && type != 3) ? &l->attLinear     : NULL;
        propLightAttQ->value     = (l && type != 1 && type != 3) ? &l->attQuadratic  : NULL;
        propLightSpotCut->value  = (l && type == 2) ? &l->spotCutoff    : NULL;
        propLightSpotExp->value  = (l && type == 2) ? &l->spotExponent  : NULL;
        if (propLightAreaShape) {
            const bool hideShape = (type != 3);
            if (propLightAreaShape->hidden != hideShape) { propLightAreaShape->hidden = hideShape; PropertiesLayoutDirty = true; }
            const int f = (l && l->areaShape >= 0 && l->areaShape < 4) ? l->areaShape : 0;
            propLightAreaShape->button->text = T(kLightAreaShapes[f]);
            // (el cuadrado y el disco: un solo tamanio, "Size"; el rectangulo y la elipse: "Size X" y "Size Y")
            const bool two = (f == 1 || f == 3);
            propLightAreaX->name = two ? T("Size X") : T("Size");
            propLightAreaX->value = (l && type == 3) ? &l->areaSizeX : NULL;
            propLightAreaY->value = (l && type == 3 && two) ? &l->areaSizeY : NULL;
        }
        if (propLightDist) propLightDist->value = (l && type != 1) ? &l->distance : NULL;
        // (el RADIO del trazado de rayos no va en la de area: el tamanio de la lampara ya es el de su superficie)
        if (propLightShadowStrength) propLightShadowStrength->value=(l && type!=1) ? &l->shadowStrength : NULL;
        if (propLightRTRadius) propLightRTRadius->value = (l && type != 3 && type != 1) ? &l->rtRadius : NULL;   // (el sol: su Angulo)
        if (propLightSunAngle) {
            if (l && type == 1 && g_propFloatEditing != propLightSunAngle) g_sunAngleUI = l->rtRadius * 2.0f;
            propLightSunAngle->value = (l && type == 1) ? &g_sunAngleUI : NULL;
        }
        if (propLightRTRays) propLightRTRays->value = l ? &l->rtRays : NULL;
    }

    // CAMARA: bindear el lente (fov + ortografica) a los campos del panel
    if (propCamera && propCamFov){
        Camera* c = (ActiveObj->getType() == ObjectType::camera) ? static_cast<Camera*>(ActiveObj) : NULL;
        for (int i = 0; i < CameraComposition::Count; ++i)
            propCompositionGuide[i]->value = c ? &c->composition.enabled[i] : NULL;
        propCompositionColor->value = c ? c->composition.color : NULL;
        propCamFov->value   = c ? &c->fov          : NULL;
        propCamOrtho->value = c ? &c->orthographic : NULL;
        propCamNear->value  = c ? &c->nearClip     : NULL;
        propCamFar->value   = c ? &c->farClip      : NULL;
        if (propCamDof) {
            const bool dof = c && c->dof;
            propCamDof->value   = c ? &c->dof : NULL;
            propCamFStop->value = dof ? &c->fStop : NULL;
            propCamFocus->value = (dof && c->focusObject.empty()) ? &c->focusDist : NULL;   // (con objeto, lo sigue solo)
            if (propBtnCamFocusObj->hidden != !dof) { propBtnCamFocusObj->hidden = !dof; PropertiesLayoutDirty = true; }
            if (dof) propBtnCamFocusObj->button->text = c->focusObject.empty() ? std::string(T("None")) : c->focusObject;
        }
    }

    // LOD: el checkbox bindea directo al campo del objeto activo (NULL = no editable)
    if (propLodOnlyCam){
        LOD* lo = (ActiveObj->getType() == ObjectType::lod) ? static_cast<LOD*>(ActiveObj) : NULL;
        propLodOnlyCam->value = lo ? &lo->onlyCameraActive : NULL;
        if (propLodRender) propLodRender->value = lo ? &lo->renderFirst : NULL;
    }

    // MIRROR: checkboxes y limites bindean directo (NULL = no editable); el target
    // por nombre va con SyncMirrorTarget (patron LOD, sync por frame)
    if (propMirror && propMirrorX){
        Mirror* mi = (ActiveObj->getType() == ObjectType::mirror) ? static_cast<Mirror*>(ActiveObj) : NULL;
        // los ejes con la convencion Z-arriba del panel (la de Transform): la casilla "Y" es el eje z del motor (la
        // profundidad) y la "Z" es el y (lo vertical: el espejo de agua, el piso)
        propMirrorX->value        = mi ? &mi->mirrorX         : NULL;
        propMirrorY->value        = mi ? &mi->mirrorZ         : NULL;
        propMirrorZ->value        = mi ? &mi->mirrorY         : NULL;
        propMirrorChildren->value = mi ? &mi->RenderChildrens : NULL;
        propMirrorLimits->value   = mi ? &mi->usesLimits      : NULL;
        propMirrorU0->value       = (mi && mi->usesLimits) ? &mi->limU0 : NULL;
        propMirrorU1->value       = (mi && mi->usesLimits) ? &mi->limU1 : NULL;
        propMirrorV0->value       = (mi && mi->usesLimits) ? &mi->limV0 : NULL;
        propMirrorV1->value       = (mi && mi->usesLimits) ? &mi->limV1 : NULL;
    }

    // CULLING UNIFICADO: bind directo a los campos del activo (NULL = no editable/oculto). Los campos de grilla
    // (cellSize/mode3D) solo se bindean con metodo=Grid; el texto del boton de metodo se refresca aca.
    if (propCullOnlyCam){
        Culling* cu = (ActiveObj->getType() == ObjectType::culling) ? static_cast<Culling*>(ActiveObj) : NULL;
        bool grid = cu && cu->method == Culling::Grid;
        if (propCullActive)     propCullActive->value     = cu ? &cu->active : NULL;
        propCullOnlyCam->value  = cu ? &cu->onlyCameraActive : NULL;
        if (propCullDistMax)    propCullDistMax->value    = cu ? &cu->distanceMax : NULL;
        if (propCullOrderAlpha) propCullOrderAlpha->value = cu ? &cu->orderAlpha : NULL;
        if (propCullOrderNear) propCullOrderNear->value = cu ? &cu->orderProximity : NULL;
        if (propCullCellSize)   propCullCellSize->value   = grid ? &cu->cellSize : NULL;
        if (propCullMode3D)     propCullMode3D->value      = grid ? &cu->mode3D : NULL;
        if (propCullMethod){
            propCullMethod->button->text = cu ? CullMethodLabel(cu->method) : "";
            propCullMethod->hidden       = !cu;
        }
        if (propCullRecalc) propCullRecalc->hidden = !grid; // Recalcular solo tiene sentido con grilla
    }


    // VACIO: bind directo a su dibujo (NULL = oculto)

    // SONIDO: bind directo; el paneo solo sin 3D, radio / alcance / esferas solo con 3D (NULL = oculto)
    if (propSoundActive){
        Sound* so = (ActiveObj->getType() == ObjectType::sound) ? static_cast<Sound*>(ActiveObj) : NULL;
        if (propSoundFile->hidden != !so) { propSoundFile->hidden = !so; PropertiesLayoutDirty = true; }
        if (so) {
            std::string t = so->file.empty() ? std::string(T("None")) : so->file.substr(so->file.find_last_of("/\\") + 1);   // (el telefono: '\')
            const float d = so->DurationFile();
            if (d > 0.0f) { char b[32]; snprintf(b, sizeof b, " (%.2f s)", d); t += b; }
            propSoundFile->button->text = t;
        }
        propSoundActive->value   = so ? &so->active : NULL;
        propSoundVol->value      = so ? &so->volume : NULL;
        propSoundTone->value     = so ? &so->tone : NULL;
        propSoundReverb->value   = so ? &so->reverb : NULL;
        propSoundPan->value      = (so && !so->positional) ? &so->pan : NULL;
        propSoundStart->value    = so ? &so->start : NULL;
        propSoundRecStart->value = so ? &so->clipStart : NULL;
        propSoundRecEnd->value   = so ? &so->clipEnd : NULL;
        propSoundLoop->value     = so ? &so->loop : NULL;
        propSoundPos->value      = so ? &so->positional : NULL;
        propSoundRadius->value   = (so && so->positional) ? &so->radius : NULL;
        propSoundRange->value    = (so && so->positional) ? &so->range : NULL;
        static bool posPrev = false;
        if (so && so->positional != posPrev) { posPrev = so->positional; PropertiesLayoutDirty = true; }
    }

    // LAS TARJETAS DECLARADAS (ui/panels/PanelsText.cpp): cada fila a su campo del objeto activo
    W3dPanelsBind(panels, ActiveObj);

    // POSTPROCESO: su tarjeta (la pila del objeto: PostRowsPanel la vuelve a enlazar)
    PostRowsPanel(this);
    // LIMPIAR Z / RECORTE: bind directo
    if (propRcActive){
        ClipRegion* rc = (ActiveObj->getType() == ObjectType::clip) ? static_cast<ClipRegion*>(ActiveObj) : NULL;
        propRcActive->value = rc ? &rc->active : NULL;
        propRcX->value = rc ? &rc->x : NULL;         propRcY->value = rc ? &rc->y : NULL;
        propRcWidth->value = rc ? &rc->width : NULL; propRcHeight->value = rc ? &rc->height : NULL;
        propRcClearZ->value = rc ? &rc->clearZ : NULL;
        propRcBackground->value = rc ? &rc->background : NULL;
        propRcColor->value      = rc ? rc->color : NULL;
        propRcCamera->button->text = (rc && !rc->camera.empty()) ? rc->camera : std::string(T("(none)"));
        propRcCamera->hidden = !rc;
    }

    // PARTICULAS: numeros y checks directo a los campos del activo (el color va por Sincronizar*, es de texto;
    // la textura es un dropdown -> solo se refresca el texto del boton).
    if (propPartCount){
        Particles* pt = (ActiveObj->getType() == ObjectType::particles)
                       ? static_cast<Particles*>(ActiveObj) : NULL;
        if (propPartTexture)
            propPartTexture->button->text = (pt && !pt->texture.empty())
                                          ? FileName(pt->texture) : std::string(T("No Texture"));
        propPartCount->value      = pt ? &pt->count   : NULL;
        propPartLife->value       = pt ? &pt->life       : NULL;
        propPartStart->value      = pt ? &pt->startTime : NULL;
        propPartSeed->value       = pt ? &pt->seed : NULL;
        if (propPartColor)    propPartColor->value    = pt ? pt->color        : NULL; // float[4] -> ColorPicker
        if (propPartMix)   propPartMix->button->text = pt ? MixName(pt->mix) : std::string(T("Blend"));
        propPartFade->value   = pt ? &pt->fade : NULL;
        propPartActive->value = pt ? &pt->active     : NULL;
        if (propPartFiltering) propPartFiltering->value = pt ? &pt->filtered : NULL;
        // ---- lo avanzado ----
        if (propPartAlphaDecays)  propPartAlphaDecays->value  = pt ? &pt->alphaDecays       : NULL;
        if (propPartAlphaDeath) propPartAlphaDeath->value = pt ? &pt->alphaDeath      : NULL;
        if (propPartAppear)    propPartAppear->value    = pt ? &pt->appear         : NULL;
        for (int k = 0; k < 2; k++) {
            if (propPartFadeNear[k]) propPartFadeNear[k]->value = pt ? &pt->fadeNear[k] : NULL;
            if (propPartFadeFar[k]) propPartFadeFar[k]->value = pt ? &pt->fadeFar[k] : NULL;
        }
        if (propPartUseColEnd)  propPartUseColEnd->value  = pt ? &pt->useColorFinal   : NULL;
        if (propPartEndColor)    propPartEndColor->value    = (pt && pt->useColorFinal) ? pt->colorFinal : NULL;
        // FORMA: cada fila solo con la forma que la usa
        const int shape = pt ? pt->shape : 0;
        if (propPartShape) {
            propPartShape->hidden = !pt;
            if (pt) { const std::string txt = ShapeNamePart(shape);
                      if (propPartShape->button->text != txt) { propPartShape->button->text = txt; g_redraw = true; } }
        }
        if (propPartStretch)      propPartStretch->value      = (pt && shape == w3dEngine::ShapeStretched) ? &pt->stretch : NULL;
        if (pt) { partTrailPts = (float)pt->trailPoints; partFlipC = (float)pt->flipFrames;
                  partFlipCols = (float)pt->flipCols; partFlipRows = (float)pt->flipRows; }
        const bool isLine = pt && shape == w3dEngine::ShapeLine;
        if (propPartTrailPts)  propPartTrailPts->value  = isLine ? &partTrailPts : NULL;
        if (propPartTrailStep) propPartTrailStep->value = isLine ? &pt->trailStep : NULL;
        if (propPartThickness)     propPartThickness->value     = isLine ? &pt->thicknessLine : NULL;
        // FLIPBOOK (no aplica a las lineas, que no llevan textura): grilla y fps solo con cuadros > 0
        const bool withTex = pt && !isLine;
        const bool hasFlip = withTex && pt->flipFrames > 0;
        if (propPartFlipC)     propPartFlipC->value     = withTex ? &partFlipC : NULL;
        if (propPartFlipCols)  propPartFlipCols->value  = hasFlip ? &partFlipCols : NULL;
        if (propPartFlipRows) propPartFlipRows->value = hasFlip ? &partFlipRows : NULL;
        if (propPartFlipFps)   propPartFlipFps->value   = hasFlip ? &pt->flipFps : NULL;
        if (propPartFlipOne)   propPartFlipOne->value   = (hasFlip && pt->flipFps > 0.0f) ? &pt->flipOnce : NULL;
    }


    Resize(width, height);
}

// Constructor
Properties::Properties() : ViewportBase(), displayedObject(0), displayedTab(-1),
                           restoredScroll(0), restoringScroll(false) {
    gMeshPartPanels.push_back(this);
    memset(static_cast<PropertiesRows*>(this), 0, sizeof(PropertiesRows));   // (todas las filas en NULL: Properties.h)
    // (eran inicializadores de clase: C++03)
    target = NULL;
    maxPixelsTitle = 1920;
    selectIndex = 0;
    editing = false;
    paletteRows = -1;
    scriptHostSerial = 0;
    scriptSignature = -1;
    scriptTextSeen = 0;
    partFlipCols = 1; partFlipRows = 1; partTrailPts = 4;
    rtRays = (float)g_rt.rays; rtSamples = (float)g_rt.samples; rtPasses = (float)g_rt.passes; rtLayers = (float)g_rt.layers;
    rtBounces = (float)g_rt.bounces;
    activeTab = 1;   // arranca en "Objeto" (transforms); 0 = Render
    exportFormat = 2;   // por defecto glTF (el formato con rig + animaciones)
    exportSelectedOnly = true;   // por defecto ON: exporta solo lo seleccionado
    OnSelectAnimClip = SyncAnimClipFromList;   // la lista de anims (tab Armature) sincroniza el timeline
    OnSelectAnimVertex = SyncAnimVertexFromList;   // lista de anims del OBJETO -> timeline (kind 3)
    W3dKeyframeState  = PropKeyStateHook;   // el rombo de keyframe del panel
    W3dKeyframeToggle = PropKeyToggleHook;
    ActiveAnimVertexOf = ActiveAnimMeshVertex;   // la lista marca la activa
    exportApplyModifiers = true;   // por defecto ON
    exportApplyTransforms = true;   // por defecto ON
    focusInTabs = false;
    BuildGroups(); // grupos PROPIOS: panel independiente
    BarCreate();
    // pestania 0: "Render" (icono MONITOR: la salida); 1: "Objeto" (transforms);
    // 2: contextual (Mesh/Light/Camera/Instance, solo segun el objeto activo)
    // El monitor y no una camara: la pestania 2 YA es una camara cuando el objeto activo es una Camera, y dos
    // camaras juntas en la misma barra no se entienden.
    Tab* tRender = new Tab("", IconType::save);   // la pestania es, al final, para GUARDAR (archivo/render)
    BarTabs.push_back(tRender);
    Tab* tObj = new Tab("", IconType::object);
    tObj->active = true;
    BarTabs.push_back(tObj);
    Tab* tMesh = new Tab("", IconType::material);
    BarTabs.push_back(tMesh);
    // pestania 3: "Vertices" (icono mesh): UV Maps + capas de color (SOLO meshes)
    Tab* tVerts = new Tab("", IconType::mesh);
    BarTabs.push_back(tVerts);
    // pestania 4: "Modifiers" (icono llave 95,1): tarjeta Modifiers (SOLO meshes)
    Tab* tMods = new Tab("", IconType::modifier);
    BarTabs.push_back(tMods);
    // pestania 5: "Transformar" (el MISMO icono del modo de seleccion de Edit Mode): tarjetas
    // "Transform Mesh" + "Transform UV". SOLO en Edit Mode con malla activa.
    Tab* tTrans = new Tab("", IconType::selVertex);
    BarTabs.push_back(tTrans);
    // pestania 6: "ARMATURE 2D" (icono esqueleto, = el de la pestania del armature 3D): la tarjeta
    // "Armature 2D" con la lista de huesos + Name/Parent/Connected/Pos y, posando, Rotation/Scale.
    // SOLO mientras un editor UV esta en Edit Bones/Pose sobre la malla activa (ver Bones2DMeshUI).
    Tab* tArm2D = new Tab("", IconType::armature);
    BarTabs.push_back(tArm2D);
    // pestania 7: "Constraints" (icono constraint, el que ya existia del objeto Constraint viejo):
    // las tarjetas "Constraints" (el stack) y "Constraint" (el elegido). Cualquier objeto 3D.
    // VA AL FINAL, y una pestania nueva tambien: 'activeTab' son numeros literales por todo
    // el archivo (y en los tests) -- intercalar una corre TODOS.
    Tab* tCons = new Tab("", IconType::constraint);
    BarTabs.push_back(tCons);
    // pestania 8: "Scripts" (icono gamepad, el mismo del objeto Script): la tarjeta Control
    // ("Agregar script") + una tarjeta por script, para CUALQUIER objeto seleccionado (estilo
    // cada objeto tiene su .lua). El objeto Script NO la usa: sus scripts ya
    // viven en su pestania contextual (2). AL FINAL, como manda el comentario de arriba.
    Tab* tScripts = new Tab("", IconType::gamepad);
    BarTabs.push_back(tScripts);
    // pestania 9: "ANIMACION" (icono de la curva de la edicion proporcional): la tarjeta Animacion (el selector,
    // antes en Render) + el MIX de capas. Siempre visible, como Render. AL FINAL (ver el comentario de arriba).
    Tab* tAnim = new Tab("", IconType::falloff_smoother);
    BarTabs.push_back(tAnim);
    // pestania 10: "STENCIL" (icono de textura, el de su selector en la barra de pintura): la imagen que el pincel pinta a
    // traves. SOLO pintando la textura (el 3D en Pintura de Textura, o un editor UV pintando). AL FINAL (ver arriba)
    Tab* tStencil = new Tab("", IconType::texture);
    tStencil->visible = false;
    BarTabs.push_back(tStencil);
    // pestania 11: "VRM" (solo armatures), tarjetas en PropsVrm.cpp. AL FINAL (ver arriba)
    Tab* tVrm = new Tab("", IconType::list);
    tVrm->visible = false;
    BarTabs.push_back(tVrm);
    // (NO hay pestania "Recurso" aparte: el recurso elegido en la BIBLIOTECA del outliner se
    // ve en la pestania 3, "Malla 3D", en lugar de las tarjetas de la malla del objeto)
}

void Properties::UpdateViewedProperties(unsigned objectSerial) {
    if (displayedObject == objectSerial && displayedTab == activeTab) return;
    if (displayedTab >= 0) {
        viewedProperties[displayedObject].tab = displayedTab;
        const unsigned scrollOwner = displayedTab == 0 || displayedTab == 9 ? 0 : displayedObject;
        viewedProperties[scrollOwner].scrollByTab[displayedTab] = restoringScroll ? restoredScroll : PosY;
    }
    if (displayedObject != objectSerial) ClearSelectionGroups();
    displayedObject = objectSerial;
    displayedTab = activeTab;

    const unsigned scrollOwner = activeTab == 0 || activeTab == 9 ? 0 : objectSerial;
    const std::map<int, int>& scroll = viewedProperties[scrollOwner].scrollByTab;
    const std::map<int, int>::const_iterator saved = scroll.find(activeTab);
    restoredScroll = saved == scroll.end() ? 0 : saved->second;
    restoringScroll = true;
}

// segun el objeto activo y la pestania elegida: que tab se ve, cual esta
// activa, y que grupo de propiedades se muestra
void Properties::UpdateTabs(){
    const unsigned objectSerial = ActiveObj ? ActiveObj->serial : 0;
    if (displayedObject != objectSerial && activeTab == displayedTab) {
        const std::map<unsigned, ViewedProperties>::const_iterator saved = viewedProperties.find(objectSerial);
        if (saved != viewedProperties.end()) activeTab = saved->second.tab;
    }
    if (curveRows) CfLink(curveRows);   // las filas de las tarjetas de curvas: las de ESTE panel
    SyncRenderOptions();
    // idem el tilde del formato de las mallas (tarjeta Archivo): lo fija el proyecto abierto
    NetRefresh();   // (y el de la red: lo cambia la pregunta al abrir)
    // la 1ra pestania ("Objeto") siempre esta (transforms). La 2da depende del
    // tipo del objeto activo: Mesh -> mesh parts (icono material); Light ->
    // color (icono luz). (Camara / objetos especiales: a futuro.)
    // pestanias: 0 = Render (export), 1 = Objeto (transforms), 2 = contextual
    int type = ActiveObj ? (int)ActiveObj->getType() : -1;
    bool isMesh  = (type == (int)ObjectType::mesh);
    bool isLight = (type == (int)ObjectType::light);
    bool isCam   = (type == (int)ObjectType::camera);
    bool isInst  = (type == (int)ObjectType::instance);
    bool isArm   = (type == (int)ObjectType::armature);
    bool isT2d   = (type == (int)ObjectType::text2d);
    bool isImg   = (type == (int)ObjectType::image2d);
    bool isRect  = (type == (int)ObjectType::rect2d);
    bool isCont  = (type == (int)ObjectType::cont2d);
    bool isS9    = (type == (int)ObjectType::slice9);
    bool isBtn   = (type == (int)ObjectType::button2d);
    bool isExp   = (type == (int)ObjectType::expand2d);
    bool isVid   = (type == (int)ObjectType::video2d);
    bool isUI    = (type == (int)ObjectType::ui);
    // el objeto SCRIPT (gamepad) NO vive en el espacio 3D: sin transformacion; solo
    // su nombre y sus scripts (el lugar en el outliner es el orden de ejecucion)
    bool isScript = (type == (int)ObjectType::script);
    bool isLOD  = (type == (int)ObjectType::lod);
    bool isCull = (type == (int)ObjectType::culling);
    bool isFog   = (type == (int)ObjectType::fog);
    bool isSound = (type == (int)ObjectType::sound);
    bool isEmpty = (type == (int)ObjectType::empty);   // su dibujo (forma, tamanio, giro)
    bool isLz = (type == (int)ObjectType::clearz);
    bool isPost = (type == (int)ObjectType::postProcess);
    bool isRc = (type == (int)ObjectType::clip);
    bool isHb = (type == (int)ObjectType::hitbox);
    bool isSl = (type == (int)ObjectType::lightProbe);   // la sonda de luz (PropsLightProbe.cpp)
    bool isSr = (type == (int)ObjectType::reflectionProbe);   // la sonda de reflejo (PropsReflectionProbe.cpp)
    bool isRu = (type == (int)ObjectType::routine);
    bool isPf = (type == (int)ObjectType::prefab);   // instancia de prefab (su tarjeta: PropsPrefab.cpp)
    bool isPx = (type == (int)ObjectType::proxy);    // proxy W3D (la misma tarjeta, con su libreria y su elemento)
    bool isPart = (type == (int)ObjectType::particles);
    bool isMirror = (type == (int)ObjectType::mirror);
    bool isCurve = (type == (int)ObjectType::curve);   // (la tarjeta Curve: la forma y el material)
    // Collection REAL (no la raiz Scene, que comparte el tipo pero no tiene Parent)
    bool isColl = (type == (int)ObjectType::collection && ActiveObj && ActiveObj->Parent);
    bool hasTab3 = isMesh || isLight || isCam || isInst || isArm || isT2d || isImg || isRect || isCont || isS9 || isBtn || isExp || isVid || isUI || isScript || isLOD || isCull || isColl || isPart || isMirror || isFog || isSound || isEmpty || isLz || isRc || isHb || isSl || isPf || isPx || isRu || isPost || isSr || isCurve ||
                   W3dPanelsHasCard(panels, 2, ActiveObj);

    if (BarTabs.size() >= 3){
        BarTabs[2]->visible = hasTab3;
        int icon = (int)IconType::material;          // mesh
        if (isLight)       icon = (int)IconType::light;
        else if (isCam)  icon = (int)IconType::camera;
        else if (isArm)  icon = (int)IconType::armature;      // esqueleto: pestania Animation
        else if (isInst) icon = (int)ObjectIcon(ActiveObj); // instance/array/mirror
        else if (isT2d)  icon = (int)IconType::list;            // elemento de texto 2D
        else if (isImg)  icon = (int)IconType::photo;           // elemento de imagen 2D
        else if (isRect) icon = (int)IconType::plane;           // elemento rectangulo 2D
        else if (isCont) icon = (int)IconType::folder;          // contenedor 2D
        else if (isS9)   icon = (int)IconType::grid;            // slice 9
        else if (isBtn)  icon = (int)IconType::object;          // boton
        else if (isExp)  icon = (int)IconType::arrowRight;      // expandir
        else if (isVid)  icon = (int)IconType::camera;          // video
        else if (isUI)   icon = (int)IconType::texture;         // la raiz de la interfaz
        else if (isScript) icon = (int)IconType::gamepad;       // el objeto Script
        else if (isLOD)  icon = (int)IconType::array;           // objeto LOD (niveles)
        else if (isCull) icon = (int)IconType::visible;         // objeto Culling (que se ve)
        else if (isColl) icon = (int)IconType::archive;         // Collection (orden transparentes)
        else if (isPart) icon = (int)IconType::particles;
        else if (isMirror) icon = (int)IconType::mirror;        // objeto Mirror (target + ejes)
        else if (isFog) icon = (int)IconType::fog;              // objeto Niebla (glFog en el arbol)
        else if (isSound)    icon = (int)IconType::sound;       // objeto Sonido (el parlante)
        else if (isEmpty)  icon = (int)IconType::cross;         // objeto Vacio (la cruz de tres ejes)
        else if (isLz) icon = (int)IconType::clearz;
        else if (isPost) icon = (int)IconType::monitor;
        else if (isRc) icon = (int)IconType::clip;
        else if (isHb) icon = (int)IconType::hitbox;
        else if (isSl) icon = (int)IconType::sphere;
        else if (isSr) icon = (int)IconType::photo;
        else if (isRu) icon = (int)IconType::list;
        else if (isPf) icon = (int)IconType::prefab;
        else if (isPx) icon = (int)IconType::lib;
        else if (isCurve) icon = (int)IconType::material;
        BarTabs[2]->icon = icon;
    }
    // los objetos 2D no muestran el tab Objeto (su Nombre y Posicion viven arriba de su
    // tarjeta contextual, que era lo unico que se usaba de ahi). Sin objeto activo
    // TAMPOCO hay tab Objeto: estaria vacio (todas sus tarjetas piden seleccion).
    bool es2D = isT2d || isImg || isRect || isCont || isS9 || isBtn || isExp || isVid || isUI;
    // la RUTINA tampoco: no tiene posicion, rotacion ni escala (sus pasos mueven lo que dibuja)
    if (BarTabs.size() >= 2) BarTabs[1]->visible = ActiveObj != NULL && !es2D && !isScript && !isRu;
    if (activeTab == 1 && (es2D || isScript || isRu)) activeTab = 2;
    // pestania 3 "MALLA 3D": la malla del objeto (sus tarjetas: la malla 3D que usa, edicion, UV, capas,
    // grupos) o el RECURSO elegido en la biblioteca del outliner (con su icono)
    int recView = -1; std::string recId;
    const bool hasRecProj = W3dResourceActive(&recView, &recId);
    // (o uno de una LIBRERIA vinculada: se muestra de solo lectura)
    int extLib = -1; W3dResourceItem extIt; std::string extGlobal;
    const bool hasExt = !hasRecProj && W3dResourceExtActive(&extLib, &extIt, &extGlobal);
    if (hasExt) recView = extIt.type;
    const bool hasRec = hasRecProj || hasExt;
    if (BarTabs.size() >= 4) {
        BarTabs[3]->visible = isMesh || isCurve || hasRec;
        BarTabs[3]->icon = hasRec ? W3dIconView(recView) : (int)(isCurve ? IconType::curve : IconType::mesh);
    }
    // pestaña Modifiers: los de la MALLA activa y/o los de la CURVA activa del timeline (los modificadores de curva)
    const bool hasCurveMods = (DopeActiveCurve(NULL, false) != NULL);
    const bool hasImageMods = !hasRec && isImg && !static_cast<Image2D*>(ActiveObj)->texture.empty();
    const bool hasTextureMods = (hasRecProj && recView == W3D_VIEW_TEXTURES) || hasImageMods;
    const bool soundResource = hasRecProj && recView == W3D_VIEW_SOUNDS;
    Sound* sound = isSound && !hasRec ? static_cast<Sound*>(ActiveObj) : NULL;
    const bool hasAudioMods = soundResource || (sound && !sound->file.empty());
    const bool hasModifiers = isMesh || isVid || isImg || hasCurveMods || hasTextureMods || hasAudioMods;
    if (BarTabs.size() >= 5) BarTabs[4]->visible = hasModifiers;
    // pestana 5 "Transformar": SOLO en Edit Mode con malla activa (la seleccion a transformar
    // vive en la edit mesh). Su icono es el del modo de seleccion (selVertex/selEdge/selFace).
    bool transTabOk = isMesh && InteractionMode == EditMode && g_editMesh == (Object*)ActiveObj;
    if (BarTabs.size() >= 6){
        BarTabs[5]->visible = transTabOk;
        BarTabs[5]->icon = (EditSelectMode == SelEdge) ? (int)IconType::selEdge :
                           (EditSelectMode == SelFace) ? (int)IconType::selFace : (int)IconType::selVertex;
    }
    // pestana 6 "Armature 2D": mientras un editor UV esta en Edit Bones / Pose / MODO OBJETO sobre
    // la malla activa en Edit Mode y esa malla tiene algun rig 2D (Arm2DCardMeshUI, el MISMO
    // gate de la tarjeta). En modo objeto se ve solo la LISTA de rigs (Add/Rename/Delete).
    Mesh* arm2dMesh = Arm2DCardMeshUI();
    if (BarTabs.size() >= 7) BarTabs[6]->visible = (arm2dMesh != NULL);
    // pestana 7 "Constraints": cualquier objeto 3D -> la MISMA condicion que la pestania "Objeto"
    // (los constraints modifican la transform, y los 2D/Script no tienen una que modificar). El
    // 'ActiveObj != NULL' esta adentro de ObjConstraintsUI y no es opcional: sin seleccion el
    // panel no muestra NINGUNA pestania de objeto.
    Object* consObj = ObjConstraintsUI();
    if (BarTabs.size() >= 8) BarTabs[7]->visible = (consObj != NULL);
    // pestana 8 "Scripts": CUALQUIER objeto seleccionado (cajas/frutas/enemigos
    // con su .lua). El objeto Script NO la necesita: sus scripts ya viven en su contextual (2).
    // (la RUTINA tambien: su script le cambia los pasos jugando -setPaso- y sus pasos se animan)
    bool scriptsTabOk = (ActiveObj != NULL) && !isScript;
    if (BarTabs.size() >= 9) BarTabs[8]->visible = scriptsTabOk;
    if (BarTabs.size() >= 10) BarTabs[9]->visible = true;   // Animacion: siempre (como Render)
    // pestania 10 "Stencil": pintando la textura (el 3D en Pintura de Textura o un editor UV pintando)
    extern bool UVEditorPaintingTexture();
    const bool stencilTabOk = (InteractionMode == TexturePaint) || UVEditorPaintingTexture();
    if (BarTabs.size() >= 11) BarTabs[10]->visible = stencilTabOk;
    if (activeTab == 10 && !stencilTabOk) activeTab = ActiveObj ? 1 : 0;
    const bool vrmTabOk = ActiveObj && ActiveObj->getType() == ObjectType::armature;
    if (BarTabs.size() >= 12) BarTabs[11]->visible = vrmTabOk;
    if (activeTab == 11 && !vrmTabOk) activeTab = ActiveObj ? 1 : 0;
    if (activeTab == 2 && !hasTab3) activeTab = 1;
    if (activeTab == 3 && !isMesh && !isCurve && !hasRec) activeTab = 1;
    if (activeTab == 4 && !hasModifiers) activeTab = es2D ? 2 : 1;
    if (activeTab == 5 && !transTabOk) activeTab = 1; // salir de Edit Mode cae a Objeto
    // salir de la edicion de huesos 2D (o del Edit Mode) parado en la 6 cae a Objeto, como la 5
    if (activeTab == 6 && !arm2dMesh) activeTab = 1;
    // pasar a un elemento 2D / al Script parado en Constraints cae a su tarjeta contextual (2), y
    // desde cualquier objeto 3D a Objeto (1). El "1 -> 2 si es 2D/Script" de mas arriba ya corrio
    // cuando llegamos aca, asi que mandar todo a la 1 dejaria al panel parado en una pestania
    // OCULTA (la que no existe para los 2D): es el mismo caso de la pestania fantasma de palcard.
    // Sin objeto la 1 esta bien: la agarra el fallback a la 0 de abajo.
    if (activeTab == 7 && !consObj) activeTab = (es2D || isScript || isRu) ? 2 : 1;
    // pasar al objeto Script parado en la 8 cae a su contextual (ahi estan sus scripts);
    // sin objeto el fallback general de abajo la manda a la 0.
    if (activeTab == 8 && !scriptsTabOk) activeTab = isScript ? 2 : 1;
    // sin NADA seleccionado no existe ninguna pestania de objeto: caer SIEMPRE a la 0
    // (Archivo/Render/proyecto: el panel siempre muestra algo). OJO al ORDEN: va
    // DESPUES de los fallbacks de arriba, porque 2/3/4 caen primero a la 1 -- cuando
    // esto corria antes (y solo cubria la 1), deseleccionar parado en Material/
    // Vertices/Modifiers dejaba activa la pestania Objeto sin objeto: la pestania
    // fantasma con el panel entero VACIO que se reporto.
    // (con un RECURSO de la biblioteca elegido -y la escena suelta- la pestania 3 lo muestra aunque no haya objeto)
    if (!ActiveObj && !TabGlobal() && !(hasRec && activeTab == 3)) activeTab = 0;
    UpdateViewedProperties(objectSerial);
    for (size_t i = 0; i < BarTabs.size(); i++){
        BarTabs[i]->active = ((int)i == activeTab);
        BarTabs[i]->focus  = (focusInTabs && (int)i == activeTab);
    }

    SyncExportSelection();

    // mostrar SOLO los grupos de la pestania activa. Render (0) es GLOBAL (ajustes de salida/pases): siempre
    // visible con la pestania activa, con o sin seleccion. El export OBJ SI depende de la seleccion (sin objeto
    // no hay nada que exportar).
    if (propFile) propFile->visible = (activeTab == 0);
    if (propRender)    propRender->visible    = (activeTab == 0);
    propPSX->visible = (activeTab == 0);
    bool* correction = g_render.psxAffineTextures ? &g_render.psxTextureCorrection : NULL;
    if (propPSXCorrection->value != correction) {
        propPSXCorrection->value = correction;
        PropsLayoutDirty();
    }
    PropsShadowsUpdate(this, activeTab == 0);   // (la tarjeta de las sombras en tiempo real, debajo)
    // Post Processing: la tarjeta del OBJETO Postproceso (pestania del objeto)
    if (propPost)      propPost->visible      = (activeTab == 2 && ActiveObj && ActiveObj->getType() == ObjectType::postProcess);
    UpdatePostColorPanel(*this);
    if (propAnimation) propAnimation->visible = (activeTab == 9); // tarjeta Animation: su propia pestania
    // la tarjeta STENCIL: sus filas siguen al stencil (lo mueven el gizmo, el teclado y la barra de pintura)
    if (propStencil) {
        propStencil->visible = (activeTab == 10);
        if (propStencil->visible) {
            Texture* st = StencilTexture();
            const bool full = (st != NULL);
            if (full != stencilRowsFull) {   // sin stencil, solo la fila de la imagen
                std::vector<PropertieBase*>& v = propStencil->properties;
                v.clear(); v.push_back(propStencilImg);
                if (full) {
                    v.push_back(propStencilMix); v.push_back(propStencilMove);
                    v.push_back(propStencilX); v.push_back(propStencilY); v.push_back(propStencilRot); v.push_back(propStencilSize);
                    v.push_back(propStencilOpacity); v.push_back(propStencilReset);
                }
                stencilRowsFull = full;
                PropertiesLayoutDirty = true;
            }
            std::string nm = T("No stencil");
            if (st) { nm = st->path; const size_t sl = nm.find_last_of("/\\"); if (sl != std::string::npos) nm = nm.substr(sl + 1); }
            propStencilImg->button->text = nm;
            propStencilMix->button->text = T(StencilMixName(StencilMixMode()));
            // el giro lo cambia el gizmo / la R: la fila en grados lo sigue (salvo que se este editando ahi)
            if (StencilTransform().rot != stencilRotLast && !propStencilRot->editing) {
                stencilRotLast = StencilTransform().rot;
                stencilRotDeg = stencilRotLast * (180.0f / 3.14159265f);
            }
        }
    }
    if (propMix)       propMix->visible  = (activeTab == 9 && g_animMix);
    if (propLayer)      propLayer->visible = (activeTab == 9 && g_animMix && MixPickedLayer(NULL) != NULL);
    if (propGame) {
#if defined(W3D_SYMBIAN) || defined(__ANDROID__)
        propGame->visible = false;
#else
        propGame->visible = (activeTab == 0);
#endif
    }
    // tarjeta Keyframe: SOLO si hay un keyframe elegido en el editor de curvas. Los campos se refrescan desde la
    // curva viva (que la puede haber movido el propio timeline), salvo el que se este editando a mano.
    if (propCamActive){
        extern int ActiveAnimKind;
        // SIEMPRE en la pestania Animacion (elegir la camara activa sirve en cualquier modo); el ROMBO (los cortes)
        // solo con una animacion de ESCENA en el timeline: la pista es de la escena
        propCamActive->visible = (activeTab == 9);
        const int ap = (ActiveAnimKind == 0 && !g_animMix) ? AnimCamActive : -1;
        if (ap != propActiveCamSel->animProp) { propActiveCamSel->animProp = ap; PropertiesLayoutDirty = true; }
        if (propCamActive->visible)
            propActiveCamSel->button->text = CameraActive ? CameraActive->name : std::string(T("(none)"));
        // la casilla "Camara activa" de la tarjeta Camara: el mismo rombo, en los mismos casos
        if (propActiveCamChk && propActiveCamChk->animProp != ap) { propActiveCamChk->animProp = ap; PropertiesLayoutDirty = true; }
    }
    // tarjeta CURVA: las curvas con keyframes elegidos (con varias, "-" donde no coinciden)
    if (propCurve){
        std::vector<AnimProperty*> cs; std::vector<std::string> ns;
        const int nc = (activeTab == 9) ? DopeCurvesPicked(cs, &ns, false) : 0;
        propCurve->visible = (nc > 0);
        if (nc > 0){
            if (nc == 1) propCurve->name = std::string(T("Curve")) + (ns[0].empty() ? std::string() : std::string(" - ") + ns[0]);
            else { char b[96]; snprintf(b, sizeof b, T("%d curves selected"), nc); propCurve->name = b; }
            const int in = CuCommon(0), ht = CuCommon(1);
            if (gCuInterp) gCuInterp->button->text = (in < 0) ? std::string("-") : std::string(KfInterpName(in));
            if (gCuHandle) gCuHandle->button->text = (ht < 0) ? std::string("-") : std::string(T(KfHandleName(ht)));
        }
    }
    // MODIFICADORES DE CURVA (pestania Modifiers): la pila de la curva activa y el modificador elegido
    if (propCurveMods){
        std::string channel;
        AnimProperty* cap = (activeTab == 4) ? DopeActiveCurve(&channel, false) : NULL;
        propCurveMods->visible = (cap != NULL);
        const bool hasMod = cap && !cap->mods.empty();
        if (cap){
            propCurveMods->name = std::string(T("Curve Modifiers")) + (channel.empty() ? std::string() : std::string(" - ") + channel);
            if (g_cmActive >= (int)cap->mods.size()) g_cmActive = (int)cap->mods.size() - 1;
            if (g_cmActive < 0 && !cap->mods.empty()) g_cmActive = 0;
            if (hasMod) g_cm = cap->mods[(size_t)g_cmActive];   // la copia que editan los campos
        }
        if (propCurveModProps){
            propCurveModProps->visible = hasMod;
            if (hasMod) propCurveModProps->name = std::string(T(KfModName(g_cm.type))) + (channel.empty() ? std::string() : std::string(" - ") + channel);
        }
        CmRows(this, cap);
    }
    if (propKeyframe){
        // los ELEGIDOS en el timeline: uno muestra el suyo; varios, el activo (o el primero) con "-" donde difieren
        std::vector<AnimProperty*> kc; std::vector<int> kix;
        const int nk = (activeTab == 9) ? DopeKeysPicked(kc, kix, false) : 0;
        int ki; AnimProperty* kap = DopeActiveKeyframe(&ki, false);   // solo MUESTRA: un clip compartido no se copia
        if (!kap && nk > 0){ kap = kc[0]; ki = kix[0]; }
        propKeyframe->visible = (activeTab == 9) && kap != NULL;   // keyframe elegido: pestania Animacion
        if (propKeyframe->visible){
            KfUpdateSpeed(0,kc,kix,false);
            KfUpdateSpeed(1,kc,kix,false);
            const keyFrame& k   = kap->keyframes[ki];
            std::string channel = DopeActiveKeyframeChannel();
            if (nk > 1){ char b[96]; snprintf(b, sizeof b, T("%d keyframes selected"), nk); propKeyframe->name = b; }
            else propKeyframe->name = channel.empty() ? std::string(T("Keyframe")) : (std::string(T("Keyframe")) + " - " + channel);
            if (g_propFloatEditing != gKfFrame) g_kfFrame = (float)k.frame;
            if (g_propFloatEditing != gKfValue) g_kfValue = k.value;
            if (g_propFloatEditing != gKfInDF)  g_kfInDF  = k.inDF;
            if (g_propFloatEditing != gKfInDV)  g_kfInDV  = k.inDV;
            if (g_propFloatEditing != gKfOutDF) g_kfOutDF = k.outDF;
            if (g_propFloatEditing != gKfOutDV) g_kfOutDV = k.outDV;
            // que coincide entre TODOS los elegidos (lo que no, se ve "-")
            bool mFr = false, mVa = false, mIn = false, mHt = false, mH[4] = { false, false, false, false };
            bool bezAll = true, bezAny = false, editAll = true;
            for (size_t q = 0; q < kix.size(); q++){
                const keyFrame o = kc[q]->keyframes.Key((size_t)kix[q]);
                if (o.frame != k.frame) mFr = true;
                if (o.value != k.value) mVa = true;
                if (o.Interpolation != k.Interpolation) mIn = true;
                if (o.handleType != k.handleType) mHt = true;
                if (o.inDF != k.inDF) mH[0] = true; if (o.inDV != k.inDV) mH[1] = true;
                if (o.outDF != k.outDF) mH[2] = true; if (o.outDV != k.outDV) mH[3] = true;
                const bool b = (o.Interpolation == KfBezier) || (kix[q] > 0 && kc[q]->keyframes.Key((size_t)kix[q] - 1).Interpolation == KfBezier);
                if (b) bezAny = true; else bezAll = false;
                if (!(b && (o.handleType == HFree || o.handleType == HAligned))) editAll = false;
            }
            if (gKfFrame) gKfFrame->mixed = mFr;
            if (gKfValue) gKfValue->mixed = mVa;
            if (gKfInDF)  gKfInDF->mixed  = mH[0];
            if (gKfInDV)  gKfInDV->mixed  = mH[1];
            if (gKfOutDF) gKfOutDF->mixed = mH[2];
            if (gKfOutDV) gKfOutDV->mixed = mH[3];
            if (gKfInterp) gKfInterp->button->text = mIn ? std::string("-") : std::string(KfInterpName(k.Interpolation));
            if (gKfHandle) gKfHandle->button->text = mHt ? std::string("-") : std::string(T(KfHandleName(k.handleType)));
            // los handles SOLO existen si el tramo es bezier, y solo se pueden tipear si el TIPO los guarda
            // (con Vector/Automatic/Auto Clamped los calcula la curva sola: mostrarlos editables seria mentir).
            // value = NULL OCULTA la fila: es el idioma del panel (Resize la mide en 0 y el teclado la saltea).
            bool bez = (k.Interpolation == KfBezier) || (ki > 0 && kap->keyframes[ki-1].Interpolation == KfBezier);
            bool editable = bez && (k.handleType == HFree || k.handleType == HAligned);
            if (nk > 1){ bez = bezAny; editable = bezAll && editAll; }
            if (gKfInDF)  gKfInDF->value  = editable ? &g_kfInDF  : NULL;
            if (gKfInDV)  gKfInDV->value  = editable ? &g_kfInDV  : NULL;
            if (gKfOutDF) gKfOutDF->value = editable ? &g_kfOutDF : NULL;
            if (gKfOutDV) gKfOutDV->value = editable ? &g_kfOutDV : NULL;
            if (gKfHandle) gKfHandle->button->visible = bez;
        }
    }
    if (propExport)    propExport->visible    = (activeTab == 0 && ActiveObj != NULL);
    // Ajustes: pestania Render, SIN depender de que haya un objeto (es config del programa, no de la escena)
    if (propSettings)   propSettings->visible   = (activeTab == 0);
    // los selectores muestran lo que hay puesto AHORA (el idioma se puede cambiar desde aca mismo)
    if (propSettingsLanguage)  propSettingsLanguage->button->text  = W3dLanguageName(g_language);
    if (propSettingsBackend) propSettingsBackend->button->text = TextBackend();
    if (propSettingsAntialias) {
        const int backend = W3dViewportAABackend();
        propSettingsAntialias->hidden = !W3dViewportMSAAAvailable(backend) && !w3dEngine::PassesWithShader();
        propSettingsAntialias->button->text = ViewportAALabel(cfg.ViewportAA(backend));
    }
    if (propSettingsSkin)    propSettingsSkin->button->text    = cfg.SkinName;
    if (propSettingsTheme)   propSettingsTheme->button->text   = SettingsThemeText();
#ifdef _WIN32
    if (propSettingsTitleBar) propSettingsTitleBar->button->text = TitleBarThemeLabel(g_windowsTitleBarTheme);
#endif
    if (!GameNoCompiler() && propSettingsRepo) SyncRepoField(propSettingsRepo);
    if (propSettingsDevice) SyncDeviceField(propSettingsDevice);
    // tarjeta Animation: el dropdown muestra la animacion activa (icono camara=escena / esqueleto=clip); Delete se
    // OCULTA cuando no hay nada que borrar; Render se GRISA sin animaciones. New y Rename siempre visibles.
    // tarjeta CAPA (Mix): bindea a la capa elegida
    if (propLayer && activeTab == 9){
        Armature* ca = NULL; W3dLayerAnim* c = MixPickedLayer(&ca);
        if (propLayerInfl)    propLayerInfl->value    = c ? &c->influence : NULL;
        if (propLayerFrom)   propLayerFrom->value   = c ? &c->from : NULL;
        if (propLayerVel)     propLayerVel->value     = c ? &c->vel : NULL;
        if (propLayerLoop)    propLayerLoop->value    = c ? &c->loop : NULL;
        if (propLayerVisible) propLayerVisible->value = c ? &c->visible : NULL;
        if (propLayerAnim && c){ if (propLayerAnim->button->text != c->anim){ propLayerAnim->button->text = c->anim; g_redraw = true; }
                                propLayerAnim->button->icon = ca ? (int)IconType::armature
                                                           : (MixLayerPickedHier(NULL) == c ? (int)IconType::object : (int)IconType::camera); }
        if (propLayerMode && c){ std::string t = MixTextMode(c->mode); if (propLayerMode->button->text != t){ propLayerMode->button->text = t; g_redraw = true; }
                                propLayerMode->button->icon = MixIconMode(c->mode); }
        if (propLayerBone){ propLayerBone->hidden = !(c && ca);
            if (c && ca){ std::string t = c->bone.empty() ? std::string(T("All")) : c->bone;
                          if (propLayerBone->button->text != t){ propLayerBone->button->text = t; g_redraw = true; } } }
        // en el Mix, Start/End de la tarjeta Animacion son los del MIX (ya estan en la tarjeta Mix)
        if (propRowMix && propRowMix->buttons.size() >= 2) propRowMix->buttons[1]->visible = (c != NULL);
        if (propRowMixMove && propRowMixMove->buttons.size() >= 2){ propRowMixMove->buttons[0]->visible = (c != NULL); propRowMixMove->buttons[1]->visible = (c != NULL); }
    }
    if (propAnimation && activeTab == 9){
        InitSceneAnimations();
        Armature* aSel = ActiveArm();
        int nClips = aSel ? (int)aSel->animations.size() : 0;
        bool clipActive = (ActiveAnimKind == 1 && ActiveAnimArm);
        if (propBtnAnimSel && propBtnAnimSel->button){
            propBtnAnimSel->button->text = ActiveAnimName();
            propBtnAnimSel->button->icon = g_animMix ? (int)IconType::equal
                                          : (ActiveAnimKind == 2) ? (int)IconType::gamepad
                                          : clipActive ? (int)IconType::armature : (int)IconType::camera;
        }
        // CONFIG del flipbook: visible SOLO con un flipbook activo (kind 5); carga sus valores en los mirrors
        { bool flip = (ActiveAnimKind == 5 && g_flipActive != NULL);
          if (propFlipAtlas)   { propFlipAtlas->hidden = !flip;   // PropButton: oculto
              if (flip) propFlipAtlas->button->text = FileName(g_flipActive->atlas); }
          // PropFloat: se ocultan con value=NULL; con flipbook activo cargan su valor y se bindean
          if (propFlipFrames) { if (flip) g_flipFramesF = (float)g_flipActive->frames; propFlipFrames->value = flip ? &g_flipFramesF : NULL; }
          if (propFlipCols)    { if (flip) g_flipColsF = (float)g_flipActive->cols;    propFlipCols->value = flip ? &g_flipColsF : NULL; }
          if (propFlipRows)   { if (flip) g_flipRowsF = (float)g_flipActive->rows;  propFlipRows->value = flip ? &g_flipRowsF : NULL; }
          if (propFlipFps)     { if (flip) g_flipFpsF = g_flipActive->fps;             propFlipFps->value = flip ? &g_flipFpsF : NULL; } }
        SyncExportFormat();
        // fila New(0) | Duplicate(1) | Delete(2): Duplicate solo con un clip activo; Delete si hay algo que borrar.
        if (propRowAnimNewDel && propRowAnimNewDel->buttons.size() >= 3){
            propRowAnimNewDel->buttons[1]->visible = clipActive; // Duplicate: solo si hay un clip de armature activo
            propRowAnimNewDel->buttons[2]->visible = clipActive || SceneAnimations.size() > 1 || !AnimationObjects.empty();
        }
        // Render Animation: se grisa solo si hay CERO animaciones. Siempre existe la escena "Scene" (rendea su rango
        // aunque no tenga keyframes: secuencia estatica) -> nunca se desactiva.
        if (propBtnAnimRender && !RenderIsGame()) propBtnAnimRender->gray = (SceneAnimations.empty() && nClips == 0);
        // COMPILAR JUEGO: gris si el proyecto no tiene un juego (una raiz de tipo Juego, o una UI con scripts); el
        // "Empieza con" al dia (se renombran o se agregan escenas)
        if (!GameNoCompiler() && propGameCompile) propGameCompile->gray = !CompileGameHasGame();
        if (propGameStart) propGameStart->button->text = StartNameGame();
        // MODO JUEGO: el Fin desaparece (la animacion es infinita)
        if (g_animMix && AnimIsGame) AnimIsGame = false;   // Mix y Juego son excluyentes (un .w3d viejo pudo traer los dos)
        if (gPropAnimEnd) gPropAnimEnd->value = AnimIsGame ? NULL : &g_animEndF;
        // MIX: Start/End de esta tarjeta SON el rango del mix (AnimSetStart/End los desvian a g_mixStart/Fin)
        if (g_animMix){ StartFrame = (int)g_mixStart; EndFrame = (int)g_mixEnd; }
        // JUEGO y MIX no son una animacion: no se crean ni se renombran desde aca
        if (propRowAnimNewDel && (AnimIsGame || g_animMix))   // la fila entera se oculta (todos sus botones)
            for (size_t k = 0; k < propRowAnimNewDel->buttons.size(); k++) propRowAnimNewDel->buttons[k]->visible = false;
        else if (propRowAnimNewDel && !propRowAnimNewDel->buttons.empty()) propRowAnimNewDel->buttons[0]->visible = true;
        if (propBtnAnimRename) propBtnAnimRename->hidden = (AnimIsGame || g_animMix);
        // el retarget del CLIP DE JERARQUIA elegido (su vista): el modo por defecto con que lo reproducen sus raices
        if (propClipRetarget) {
            const bool view = (ActiveAnimKind == 0 && !g_animMix && W3dClipViewLive(ActiveSceneAnim));
            if (propClipRetarget->hidden == view) { propClipRetarget->hidden = !view; PropertiesLayoutDirty = true; g_redraw = true; }
            if (view) {
                const std::string t = T(SceneAnimations[(size_t)ActiveSceneAnim]->clipHier->retarget == W3D_RETARGET_ROTATIONS
                                        ? "Rotations only" : "Complete");
                if (propClipRetarget->button->text != t) { propClipRetarget->button->text = t; g_redraw = true; }
            }
        }
    }
    // el objeto UI NO tiene transformacion: es el ORDEN DE DIBUJO (la interfaz se dibuja al
    // final, sobre la escena). No se mueve, ni rota, ni escala: su tarjeta no aplica.
    if (propTransform) propTransform->visible = (activeTab == 1 && !es2D);
    if (propObjAnim) {
        propObjAnim->visible = (activeTab == 1 && !es2D && ActiveObj != NULL);
        if (propListObjAnims)
            propListObjAnims->mesh = (ActiveObj && ActiveObj->getType() == ObjectType::mesh)
                                     ? (Mesh*)ActiveObj : NULL;
        // Inicio/Fin/FPS SOLO cuando hay una animacion PROPIA activa (kind 3) para
        // ESTE objeto: sin animacion elegida no tienen sentido (se ocultan).
        bool hasAnimActive = (ActiveAnimKind == 3 && ActiveAnimMesh == ActiveObj);
        if (gPropObjAnimStart) gPropObjAnimStart->value = hasAnimActive ? &g_objAnimStartF : NULL;
        if (gPropObjAnimEnd)   gPropObjAnimEnd->value   = hasAnimActive ? &g_objAnimEndF   : NULL;
        if (gPropObjAnimFps)   gPropObjAnimFps->value   = hasAnimActive ? &g_objAnimFpsF   : NULL;
        // el desplegable de su biblioteca de clips de jerarquia (el texto se compara antes de asignar: sin
        // eso cada cuadro pediria redibujar)
        if (propHierLib && ActiveObj) {
            const std::string t = (ActiveObj->clipsHier && !ActiveObj->clipsHier->animset.empty())
                                  ? ActiveObj->clipsHier->animset : std::string(T("(none)"));
            if (propHierLib->button->text != t) { propHierLib->button->text = t; g_redraw = true; }
        }
        if (propObjRetarget && ActiveObj) {
            const int m = OwnRetarget(ActiveObj);
            const std::string t = T(m == W3D_RETARGET_ROTATIONS ? "Rotations only" : m == W3D_RETARGET_COMPLETE ? "Complete" : "Clip default");
            if (propObjRetarget->button->text != t) { propObjRetarget->button->text = t; g_redraw = true; }
        }
    }
    if (propText2D)   propText2D->visible   = (activeTab == 2 && isT2d);
    if (propImage2D)  propImage2D->visible  = (activeTab == 2 && isImg);
    if (propRect2D)    propRect2D->visible    = (activeTab == 2 && isRect);
    if (propCont2D)    propCont2D->visible    = (activeTab == 2 && isCont);
    if (propS9card)    propS9card->visible    = (activeTab == 2 && isS9);
    if (propBtn2D)     propBtn2D->visible     = (activeTab == 2 && isBtn);
    if (propExp2D)     propExp2D->visible     = (activeTab == 2 && isExp);
    if (propVid2D)     propVid2D->visible     = (activeTab == 2 && isVid);
    if (propUIcard)    propUIcard->visible    = (activeTab == 2 && isUI);
    // la GESTION de paletas es del PROYECTO: vive en la pestania 0 (junto a
    // Render/Juego), con o sin seleccion. La tarjeta "Paleta" DEL OBJETO va en la
    // pestania DEL OBJETO: la 1 para los 3D; para 2D/Script (que no tienen tab 1,
    // su nombre/posicion viven en la contextual) esa pestania es la 2. NUNCA en la
    // 0 ni en la de data de un mesh, y SOLO con un objeto activo: sin seleccion
    // la tarjeta por-objeto no se muestra (la del proyecto si, que es global).
    // la Paleta (seleccion del objeto + gestion + colores, FUSIONADAS en propPalette) vive en la
    // pestania del OBJETO (Objeto para 3D, contextual para 2D/script), no en Render.
    if (propPalette)    propPalette->visible    = ActiveObj != NULL &&
        ((activeTab == 1 && !es2D) || (activeTab == 2 && (es2D || isScript)));
    if (propPaletteObj) propPaletteObj->visible = false;   // su dropdown se fusiono en propPalette
    // la tarjeta Control (nombre + visible + "Agregar script") y las tarjetas de scripts:
    // en la contextual (2) para el objeto Script, y en la pestania Scripts (8) para
    // CUALQUIER otro objeto (si no tiene scripts, la 8 ofrece "Agregar script" igual).
    {
        bool showScripts = (activeTab == 2 && isScript) ||
                          (activeTab == 8 && ActiveObj != NULL && !isScript);
        if (propControl) propControl->visible = showScripts;
        Object* host = W3dScriptPanelHost(ActiveObj);
        W3dScriptData* scripts = host ? host->scriptData : NULL;
        int nScripts = scripts ? (int)scripts->scripts.size() : 0;
        int act = nScripts ? (std::min)((std::max)(0, scripts->active), nScripts - 1) : -1;
        if (nScripts) scripts->active = act;
        if (propListScripts) propListScripts->obj = host;
        if (showScripts && act >= 0) ScriptSyncRows(this, act);
        if (propListScripts && act >= 0 && propListScripts->selectIndex != act) {
            propListScripts->selectIndex = act; propListScripts->FitWindow();
        }
        // Remove solo con algo que quitar; la fila de Move entera solo con 2 o mas
        if (propRowScript && propRowScript->buttons.size() >= 2)
            propRowScript->buttons[1]->visible = (host == ActiveObj && nScripts > 0);
        if (propRowScriptMove && propRowScriptMove->buttons.size() >= 2) {
            const bool has2 = (host == ActiveObj && nScripts >= 2);   // el orden solo importa con 2 o mas
            propRowScriptMove->buttons[0]->visible = has2;
            propRowScriptMove->buttons[1]->visible = has2;
        }
        // ABAJO se ve la tarjeta del script SELECCIONADO y nada mas (antes salian las 8
        // apiladas y el panel era una tira infinita)
        for (int i = 0; i < kMaxScriptCards; i++)
            if (propScriptCards[i])
                propScriptCards[i]->visible = showScripts && i == act;
    }
    if (propChildren)     propChildren->visible     = (activeTab == 2 && es2D);
    // la tarjeta Margen solo aplica a un ELEMENTO cuyo padre lo acomoda en filas/columnas
    if (propMargin){
        bool inRow = false;
        if (activeTab == 2 && ActiveObj && UI2D_IsElement2D(ActiveObj) &&
            ActiveObj->getType() != ObjectType::expand2d){
            int* layP = ChildrenLayoutOf(ActiveObj->Parent);
            inRow = (layP && *layP != 0);
        }
        propMargin->visible = inRow;
    }
    if (propMeshParts) propMeshParts->visible = (activeTab == 2 && isMesh);
    SyncShapePanel(activeTab == 2 && isMesh);
    PropsShapeKeysUpdate(this, activeTab == 2 && isMesh);
    // MESH PARTS de una malla de una LIBRERIA (o de lo que genera un proxy): la lista se ve (elige de que parte se
    // muestra el material), las filas que la editan no. Fuera de eso, las reglas de siempre (Delete y Move con >1)
    if (propMeshParts && propMeshParts->visible && ActiveObj->getType() == ObjectType::mesh) {
        Mesh* mp = (Mesh*)ActiveObj;
        const bool ro = W3dMeshReadOnly(mp, true);
        const bool more = mp->materialsGroup.size() > 1;
        HiddenIfChanges(propBtnNewPart, ro || !kCollectionButtonRows);
        // (asignar / seleccionar / deseleccionar caras: solo tienen sentido en Edicion)
        if (propRowPartOps) for (size_t b = 0; b < propRowPartOps->buttons.size(); b++) VisibleIfChanges(propRowPartOps->buttons[b], !ro && InteractionMode == EditMode);
        if (propRowDelRow && propRowDelRow->buttons.size() >= 2) {
            VisibleIfChanges(propRowDelRow->buttons[0], !ro && more);
            VisibleIfChanges(propRowDelRow->buttons[1], !ro);
        }
        if (propRowPartMove) for (size_t b = 0; b < propRowPartMove->buttons.size(); b++) VisibleIfChanges(propRowPartMove->buttons[b], !ro && more);
    }
    // la pestania 3 muestra la MALLA del objeto... salvo con un recurso de la biblioteca elegido (lo muestra a el)
    const bool tabMesh = (activeTab == 3 && isMesh && !hasRec);
    if (propMesh3D) {   // card "3D Mesh": que malla 3D (recurso) usa el objeto, sus usuarios, Make Single User
        propMesh3D->visible = tabMesh;
        if (propMesh3D->visible && ActiveObj->getType() == ObjectType::mesh) SyncMesh3D(this, (Mesh*)ActiveObj);
    }
    // card "Edicion" (pestania MESH = 3, la de UV Maps/Vertex Groups; la 2 es Materiales):
    // el boton alterna el texto segun el estado
    if (propMeshEdit) {
        // (los datos de edicion de una malla de una LIBRERIA son de ella: sin la tarjeta)
        propMeshEdit->visible = tabMesh && !(ActiveObj->getType() == ObjectType::mesh && W3dMeshReadOnly((Mesh*)ActiveObj, true));
        if (isMesh && propBtnMeshEditable && ActiveObj->getType() == ObjectType::mesh) {
            bool noEd = ((Mesh*)ActiveObj)->noEditable;
            propBtnMeshEditable->button->text = noEd ? T("Convert to editable mesh") : T("Delete editing data");
            propBtnMeshEditable->button->icon = (int)(noEd ? IconType::mesh : IconType::trash); // mesh al convertir, tacho al borrar
        }
    }
    // (con un material elegido en la biblioteca, la tarjeta Material de la pestania 3 edita ESE material)
    if (propMaterial)  propMaterial->visible  = (activeTab == 2 && (isMesh || isCurve)) ||
                                                (activeTab == 3 && hasRec && W3dActiveResourceMaterial() != NULL);
    propBakedCard->visible = propMaterial->visible && !propBakedShader->hidden;
    if (propLight)     propLight->visible     = (activeTab == 2 && isLight);
    if (propCamera)    propCamera->visible    = (activeTab == 2 && isCam);
    if (propComposition) propComposition->visible = (activeTab == 2 && isCam);
    if (propInstance)  propInstance->visible  = (activeTab == 2 && isInst);
    if (propLOD)       propLOD->visible       = (activeTab == 2 && isLOD);
    if (propCulling)   propCulling->visible   = (activeTab == 2 && isCull);
    W3dPanelsShow(panels, activeTab, ActiveObj);   // (las tarjetas declaradas: ui/panels/PanelsText.cpp)
    if (propSound)    propSound->visible    = (activeTab == 2 && isSound);
    W3dUpdateStripProperties(*this, (activeTab == 2 && (es2D || isSound)) ||
                                    (activeTab == 1 && !es2D && !isSound));
    if (propClip)   propClip->visible   = (activeTab == 2 && isRc);
    PropsHitboxUpdate(this, activeTab == 2 && isHb);   // visibilidad + bindeo + textos
    PropsVrmUpdate(this, activeTab == 11);
    PropsCurveUpdate(this, activeTab == 3 && isCurve && !hasRec);
    PropsLightProbeUpdate(this, activeTab == 2 && isSl);
    PropsReflectionProbeUpdate(this, activeTab == 2 && isSr);
    Material* bakeMaterial = activeTab == 2 && isMesh ? PanelPartMaterial(this, static_cast<Mesh*>(ActiveObj)) : NULL;
    PropsBakeUpdate(this, bakeMaterial && bakeMaterial != MaterialDefault);
    PropsRoutineUpdate(this, activeTab == 2 && isRu);   // los pasos de la rutina
    PropsPrefabUpdate(this, activeTab);                 // (instancia: pestania 2; lo generado: la 1)
    if (propParticles) propParticles->visible = (activeTab == 2 && isPart);
    if (propPartColCard)   propPartColCard->visible   = (activeTab == 2 && isPart);
    if (propPartShapeCard) propPartShapeCard->visible = (activeTab == 2 && isPart);
    if (propMirror)     propMirror->visible     = (activeTab == 2 && isMirror);
    // tarjeta FISICA: para CUALQUIER objeto que tenga definicion (Add > Physics).
    // Los PropFloat se re-apuntan al activo (value=NULL oculta la fila).
    if (propPhysics) {
        W3dRigidDef* fd = (activeTab == 2 && ActiveObj) ? ActiveObj->physics : NULL;
        propPhysics->visible = (fd != NULL);
        if (propPhysType && fd) {
            const char* tn = (fd->type == 0) ? "Static"
                           : (fd->type == 2) ? "Character" : (fd->type == 3) ? "Mesh" : "Dynamic";
            if (propPhysType->button->text != T(tn)) { propPhysType->button->text = T(tn); g_redraw = true; }
        }
        if (propPhysMass)     propPhysMass->value     = fd ? &fd->mass : NULL;
        if (propPhysBoxX)    propPhysBoxX->value    = fd ? &fd->box[0] : NULL;
        if (propPhysBoxY)    propPhysBoxY->value    = fd ? &fd->box[1] : NULL;
        if (propPhysBoxZ)    propPhysBoxZ->value    = fd ? &fd->box[2] : NULL;
        if (propPhysCenterX)     propPhysCenterX->value     = fd ? &fd->center[0] : NULL;
        if (propPhysCenterY)     propPhysCenterY->value     = fd ? &fd->center[1] : NULL;
        if (propPhysCenterZ)     propPhysCenterZ->value     = fd ? &fd->center[2] : NULL;
        if (propPhysFriction) propPhysFriction->value = fd ? &fd->friction : NULL;
        if (propPhysBounce)   propPhysBounce->value   = fd ? &fd->bounce : NULL;
    }
    // pestania ARMATURE: tarjeta "Animation" (clips del esqueleto). Bindeo + visibilidad de Delete/Move mas abajo.
    bool armTab = (activeTab == 2 && isArm);
    propArmDisplay->visible=armTab;
    if (armTab) propDisplayAs->button->text=T(boneDisplays[((Armature*)ActiveObj)->display]);
    if (propArmAnim) propArmAnim->visible = armTab;
    if (armTab) {
        Armature* a = (Armature*)ActiveObj;
        if (propListAnims) propListAnims->arm = a;             // la lista sigue al armature activo (modo 5)
        if (propBtnDupAnim) propBtnDupAnim->hidden = !(a && !a->animations.empty()); // Duplicate: solo con clips (oculto = no ocupa fila)
        int na = (int)a->animations.size();
        if (propRowAnimOps && propRowAnimOps->buttons.size() >= 3) {
            propRowAnimOps->buttons[0]->visible = (na >= 1);   // Delete: con >=1 clip
            bool has2 = (na >= 2);                             // Move Up/Down: con >=2 clips (reordenar tiene sentido)
            propRowAnimOps->buttons[1]->visible = has2;
            propRowAnimOps->buttons[2]->visible = has2;
        }
        if (propBtnRenameAnim) propBtnRenameAnim->hidden = (na < 1); // Rename: solo si hay un clip activo
    }
    // tarjeta "Bones": lista de huesos + Name editable + Parent desplegable + transform del hueso activo
    if (propArmBones) propArmBones->visible = armTab;
    if (armTab) {
        Armature* a = (Armature*)ActiveObj;
        if (propListBones) propListBones->arm = a;
        W3dBone* b = ActiveBoneUI();
        const std::vector<int> ids=PropertyBones(a);
        propBoneShape->hidden=!b; propBoneShapeScale->value=b ? &g_shapeScale : NULL;
        if (b) {
            g_shapeScale=b->displayScale; propBoneShapeScale->mixed=false;
            std::string shape=b->displayShape ? b->displayShape->name : std::string(T("None"));
            for (size_t k=0;k<ids.size();++k) {
                const W3dBone& other=a->bones[ids[k]];
                if (other.displayShape!=b->displayShape) shape="-";
                if (other.displayScale!=b->displayScale) propBoneShapeScale->mixed=true;
            }
            propBoneShape->button->text=shape;
        }
        for (int f=0;f<9;++f) {
            PropFloat* row=propBoneTransform[f]; row->value=b ? bonePoseValues[f] : NULL; row->mixed=false;
            if (!b) continue;
            *row->value=BonePoseValue(*b,f);
            for (size_t k=0;k<ids.size();++k) if (BonePoseValue(a->bones[ids[k]],f)!=*row->value) row->mixed=true;
        }
        // Name/Parent: solo con un hueso ACTIVO (ocultos = no ocupan fila). El texto del campo Name lo
        // maneja SyncBoneName (corre por frame; respeta lo que se este tipeando).
        if (propBoneName) propBoneName->hidden = (b == NULL);
        if (propBoneParent) {
            propBoneParent->hidden = (b == NULL);
            std::string pn = (b && b->parent >= 0 && b->parent < (int)a->bones.size())
                           ? a->bones[b->parent].name : std::string(T("None"));
            for (size_t k=0;b && k<ids.size();++k) if (a->bones[ids[k]].parent!=b->parent) pn="-";
            if (propBoneParent->button->text != pn){ propBoneParent->button->text = pn; g_redraw = true; }
        }
        // "Connected": solo con padre (sin padre la soldadura no tiene sentido -> value=NULL
        // oculta la fila). El mirror sigue el estado EFECTIVO del hueso (flag + puntas pegadas).
        if (propBoneConnected){
            bool withParent = (b && b->parent >= 0 && b->parent < (int)a->bones.size());
            propBoneConnected->mixed=false;
            for (size_t k=0;b && k<ids.size();++k) {
                if (a->bones[ids[k]].parent<0) withParent=false;
                if (BoneIsConnected(a,ids[k])!=BoneIsConnected(a,a->activeBone)) propBoneConnected->mixed=true;
            }
            propBoneConnected->value = withParent ? &g_boneConnected : NULL;
            if (withParent) g_boneConnected = BoneIsConnected(a, a->activeBone);
        }
        // SPRING BONE: solo con hueso activo en un rig glTF/autorado (el FK que soporta el solver). Los parametros del
        // resorte aparecen con la casilla prendida; el collider (esfera para que el pelo/ropa no atraviese el cuerpo) siempre.
        { const bool ok = (b != NULL) && a->skinGltf;
          if (g_pSpOn) g_pSpOn->value = ok ? &g_spOn : NULL;
          for (int q = 0; q < 9; q++) if (g_pSpF[q]) g_pSpF[q]->value = (ok && ((q == 4 || q == 5) || g_spOn)) ? g_spVal[q] : NULL;   // el collider propio siempre
          if (g_pSpChildren) g_pSpChildren->hidden = !(ok && g_spOn);
          if (g_pSpReset) g_pSpReset->hidden = !ok; }
        SyncFieldsBone();
        if (b) {
            g_pSpOn->mixed=false;
            for (int f=0;f<9;++f) g_pSpF[f]->mixed=false;
            for (size_t k=0;k<ids.size();++k) {
                const W3dSpringParams* ref=W3dSpringFind(a,a->bones[ids[k]].name);
                W3dSpringParams params=ref ? *ref : W3dSpringParams();
                if (params.enabled!=g_spOn) g_pSpOn->mixed=true;
                for (int f=0;f<9;++f) if (SpringField(params,f)!=*g_spVal[f]) g_pSpF[f]->mixed=true;
            }
        }
    }
    // tarjeta "ARMATURE 2D" (rigs 2D del mesh): vive en su PROPIA pestania (6), que existe mientras
    // un editor UV esta en Edit Bones / Pose / MODO OBJETO sobre la malla activa en Edit Mode
    // (Arm2DCardMeshUI). PropsGoToArmature2D activa esta pestania al entrar en la edicion de huesos.
    // En MODO OBJETO se ve solo la LISTA de armatures (Add/Rename/Delete): las filas de HUESO usan
    // Bones2DMeshUI (Edit Bones/Pose) y con NULL se ocultan solas (lista vacia / value = NULL).
    {
        Mesh* m2d = (activeTab == 6) ? arm2dMesh : NULL;
        if (propBones2D) propBones2D->visible = (m2d != NULL);
        if (m2d) {
            Mesh* mBones = Bones2DMeshUI();                    // NULL en modo objeto
            if (propListBones2D) propListBones2D->mesh = mBones; // sin mesh la lista no ocupa fila
            if (propListArm2Ds)  propListArm2Ds->mesh  = m2d;   // lista de armatures 2D (cual esta activo)
            W3dBone2D* b2 = Bone2DActiveUI(mBones);
            const bool pose2d = Bones2DInPoseUI();
            if (propBone2DParent) {
                propBone2DParent->hidden = (b2 == NULL);
                std::string pn = (b2 && b2->parent >= 0 && b2->parent < (int)m2d->Arm2DBones().size())
                               ? m2d->Arm2DBones()[b2->parent].name : std::string(T("None"));
                if (propBone2DParent->button->text != pn) { propBone2DParent->button->text = pn; g_redraw = true; }
            }
            // "Connected": solo con padre (value=NULL oculta la fila). Refleja el estado EFECTIVO.
            if (propBone2DConnected) {
                bool withParent = (b2 && b2->parent >= 0 && b2->parent < (int)m2d->Arm2DBones().size());
                propBone2DConnected->value = withParent ? &g_b2dConnected : NULL;
                if (withParent) g_b2dConnected = Bone2DIsConnected(m2d, m2d->Arm2DActiveBone());
            }
            // Pos siempre (rest o traslacion de pose); Rotation/Scale SOLO posando el hueso
            // entero (la punta no tiene rotacion). value = NULL oculta la fila (idioma del panel).
            if (propBone2DPosX) propBone2DPosX->value = b2 ? &g_b2dPosX : NULL;
            if (propBone2DPosY) propBone2DPosY->value = b2 ? &g_b2dPosY : NULL;
            if (propBone2DRot)  propBone2DRot->value  = (b2 && pose2d) ? &g_b2dRot  : NULL;
            if (propBone2DSclX) propBone2DSclX->value = (b2 && pose2d) ? &g_b2dSclX : NULL;
            if (propBone2DSclY) propBone2DSclY->value = (b2 && pose2d) ? &g_b2dSclY : NULL;
            // refresco por frame (los huesos se mueven en el viewport), SIN pisar el valor que
            // se este tipeando (mismo guard g_propFloatEditing que la tarjeta Keyframe). Se mira
            // el VALOR y no la fila: el valor es compartido y puede tipearse en otro panel.
            if (b2) {
                if (pose2d) {
                    if (!B2dEditing(&g_b2dPosX)) g_b2dPosX = b2->poseTU;
                    if (!B2dEditing(&g_b2dPosY)) g_b2dPosY = b2->poseTV;
                    if (!B2dEditing(&g_b2dRot))  g_b2dRot  = b2->poseRot;
                    if (!B2dEditing(&g_b2dSclX)) g_b2dSclX = b2->poseSX;
                    if (!B2dEditing(&g_b2dSclY)) g_b2dSclY = b2->poseSY;
                } else {
                    float pu, pv; Bone2DPointUI(b2, pu, pv);
                    if (!B2dEditing(&g_b2dPosX)) g_b2dPosX = pu;
                    if (!B2dEditing(&g_b2dPosY)) g_b2dPosY = pv;
                }
            }
        } else {
            if (propBone2DParent) propBone2DParent->hidden = true;
            if (propBone2DConnected) propBone2DConnected->value = NULL;
        }
    }
    bool vertTab = (activeTab == 3 && isMesh && !hasRec);
    // pestana TRANSFORMAR (5, solo Edit Mode con malla activa): card "Transform Mesh" (X/Y/Z de la
    // seleccion; antes vivia en la pestania Vertices) + card "Transform UV" (centro X/Y de los UVs
    // de la MISMA seleccion). Recalculan el centro cada frame; el mesh mapea con la convencion
    // Z-up del panel (campo Y = local z, campo Z = local y).
    bool transTab = (activeTab == 5 && transTabOk);
    const bool normalTab = transTabOk && NormalEditActive();
    if (propEditItem) {
        const bool showNormals = normalTab && (transTab || activeTab == 1);
        bool hasSel = false, cancelled = false;
        Vector3 values;
        if (showNormals) {
            hasSel = NormalEditAngles(values, &cancelled);
        } else if (transTab) {
            Mesh* em = (Mesh*)g_editMesh; em->EnsureEdit();
            if (em->edit) hasSel = em->edit->SelectionCenter(values.x, values.z, values.y);
        }
        propEditItem->visible = hasSel || cancelled;
        if (propEditItem->visible) {
            ((PropLabel*)propEditItem->properties[3])->hidden = !cancelled;
            float* fields[] = { &editPosX, &editPosY, &editPosZ };
            propEditItem->name = T(showNormals ? "Normal Rotation" : "Transform Mesh");
            for (int i = 0; i < 3; ++i) {
                PropFloat* row = (PropFloat*)propEditItem->properties[i];
                row->value = cancelled ? NULL : fields[i];
                row->unit = showNormals ? "\xC2\xB0" : "";
                row->dragStep = showNormals ? 0.5f : 0.1f;
            }
            if (hasSel) { editPosX = values.x; editPosY = values.y; editPosZ = values.z; }
        }
    }
    if (propUVTransform) {
        bool hasUV = false; float cu=0, cv=0;
        if (transTab && !normalTab)
            hasUV = CenterUVSelectionEdit((Mesh*)g_editMesh, cu, cv);
        propUVTransform->visible = hasUV;
        if (hasUV) { uvPosU = cu; uvPosV = cv; }
    }
    if (propUVMaps)      propUVMaps->visible      = vertTab;
    if (propColorLayers) propColorLayers->visible = vertTab;
    if (propVertexGroups) propVertexGroups->visible = vertTab;
    if (propUVGroups)     propUVGroups->visible     = vertTab;
    UpdateMeshModifierGroups(activeTab == 4 && isMesh);
    UpdateVideoModifiersPanel(*this, activeTab == 4 && !hasRec && (isVid || isImg));
    UpdateTextureModifierPanel(*this, activeTab == 4 && hasTextureMods,
                               hasImageMods ? W3dTextureKey(static_cast<Image2D*>(ActiveObj)->texture) : recId);


    // ===== pestania CONSTRAINTS (7): tarjeta del stack + tarjeta del constraint elegido =====
    // El BINDEO va aca y NO en RefreshTargetProperties: esa tiene un early-out por objeto y el
    // stack cambia SIN cambiar de objeto (Add/Remove/Move, y el Ctrl+Z de cualquiera de los tres).
    // La lista se bindea SIEMPRE (con NULL fuera de la pestania): Properties::Resize mide TODOS
    // los grupos, visibles o no, asi que dejarle el Object* del objeto anterior seria leer un
    // puntero que ya puede estar liberado.
    {
        const bool consTab = (activeTab == 7 && consObj != NULL);
        // MODO HUESO: armature en Pose Mode con un hueso activo -> las MISMAS tarjetas muestran el stack del
        // hueso (la lista va por 'arm', modo 19)
        Armature* boneArm = consTab ? BoneConsArmUI() : NULL;
        if (propListConstraints) {
            propListConstraints->mode = boneArm ? 19 : 11;
            propListConstraints->obj  = (consTab && !boneArm) ? consObj : NULL;
            propListConstraints->arm  = boneArm;
            const int count = propListConstraints->ListCount();
            const int old = boneArm ? boneArm->ActiveBoneConstraint() : consTab ? consObj->activeConstraint : -1;
            const int selected = count ? (std::max)(0, (std::min)(old, count - 1)) : -1;
            if (old != selected) propListConstraints->ListSelect(selected);
            else propListConstraints->selectIndex = selected;
        }
        if (propConstraints) {
            propConstraints->visible = consTab;
            const std::string title = boneArm ? std::string(T("Bone Constraints")) : std::string(T("Constraints"));
            if (propConstraints->name != title) { propConstraints->name = title; g_redraw = true; }
        }
        W3dConstraint* c = consTab ? ConstraintActiveUI() : NULL;
        const bool hasSel = (c != NULL);
        if (propConstraintProps){
            propConstraintProps->visible = hasSel;   // 2da tarjeta: solo con un constraint elegido
            if (c) propConstraintProps->name = c->name;   // titulo = su nombre
        }
        // QUE SE VE POR TIPO (la tabla): Enabled e Influence en los 3; Source y Copy X/Y/Z en
        // Copy Location y Copy Rotation; Mode solo en el Billboard.
        const bool isCopy = (c && (c->type == W3dConstraintType::CopyLocation ||
                                    c->type == W3dConstraintType::CopyRotation ||
                                    c->type == W3dConstraintType::CopyScale));
        const bool isBB    = (c && c->type == W3dConstraintType::Billboard);
        const bool isCO    = (c && c->type == W3dConstraintType::ChildOf);
        // Source: todo tipo que lee un target (los Copy*, Child Of, Track To, IK, ...). El Pivot tambien (opcional).
        const bool withSource = c && !isBB && (W3dConsNeedsTarget(c->type) || c->type == W3dConstraintType::Pivot);
        if (propConstraintActive)     propConstraintActive->value     = c ? &c->active      : NULL;
        // "Show in Edit Mode" es del Edit Mode de un OBJETO: un hueso no tiene (su stack se ve en Pose Mode)
        if (propConstraintShowEdit)    propConstraintShowEdit->value    = (c && !boneArm) ? &c->showEdit : NULL;
        if (propConstraintInfluence) propConstraintInfluence->value = c ? &c->influence : NULL;
        // EL CRUCE Y<->Z: el panel muestra todo en Z-arriba (posicion, rotacion y escala), asi que "Copy Y" es el
        // eje Z interno y "Copy Z" el Y (el por que completo esta en BuildGroups, arriba de propConstraintAxisX).
        // Un HUESO no cruza: sus ejes son los de su marco (+Y a lo largo del hueso).
        if (propConstraintAxisX) propConstraintAxisX->value = isCopy ? &c->axisX : NULL;
        if (propConstraintAxisY) propConstraintAxisY->value = isCopy ? (boneArm ? &c->axisY : &c->axisZ) : NULL;
        if (propConstraintAxisZ) propConstraintAxisZ->value = isCopy ? (boneArm ? &c->axisZ : &c->axisY) : NULL;
        if (propConstraintSource){
            propConstraintSource->hidden = !withSource;
            // (en un HUESO se llama "Target": es lo que el rigger busca en un IK o un Copy Transforms)
            { const std::string nm = boneArm ? std::string(T("Target")) : std::string(T("Source"));
              if (propConstraintSource->name != nm) { propConstraintSource->name = nm; PropertiesLayoutDirty = true; } }
            // EL TEXTO SE REFRESCA POR FRAME, y ese es el punto: cuando borran el objeto fuente,
            // la puerta de refs (Object::SetRefObject) deja sourceObj en NULL y el boton pasa a
            // decir "None" solo. Es donde se ve, sin abrir nada, que el vinculo se corto.
            if (withSource){
                const std::string txt = (c->sourceType == W3dConstraintSource::View)
                                        ? std::string(T("View"))
                                        : (c->sourceObj ? c->sourceObj->name : std::string(T("None")));
                if (propConstraintSource->button->text != txt){ propConstraintSource->button->text = txt; g_redraw = true; }
            }
        }
        if (propConstraintBBMode){
            propConstraintBBMode->hidden = !isBB;
            if (isBB){
                const std::string txt = ConstraintBBModeName(c);
                if (propConstraintBBMode->button->text != txt){ propConstraintBBMode->button->text = txt; g_redraw = true; }
            }
        }
        // los avisos 2, 3 y 4 son CONDICIONALES: el de la fuente solo aparece con la fuente
        // cortada (o todavia sin elegir), el de los ejes solo con los TRES destildados, y el
        // del billboard solo a influencia intermedia. Los dos primeros son los dos motivos por
        // los que W3dConstraintEffective (Objects.cpp) deja un Copy* sin efecto, uno por motivo.
        if (propConstraintNoticeSource)
            propConstraintNoticeSource->hidden = !(withSource && c->sourceType == W3dConstraintSource::Object && !c->sourceObj);
        // CHILD OF: Bone solo con fuente armature; Location/Rotation/Scale e inversa siempre
        if (propConstraintBone){
            // el HUESO de la fuente, para cualquier tipo con fuente armature
            const bool isArm = withSource && ConstraintArmSource(c);
            propConstraintBone->hidden = !isArm;
            if (isArm){
                const std::string txt = c->bone.empty() ? std::string(T("None")) : c->bone;
                if (propConstraintBone->button->text != txt){ propConstraintBone->button->text = txt; g_redraw = true; }
            }
        }
        if (propConstraintCoLoc) propConstraintCoLoc->value = isCO ? &c->coLoc : NULL;
        if (propConstraintCoRot) propConstraintCoRot->value = isCO ? &c->coRot : NULL;
        if (propConstraintCoEsc) propConstraintCoEsc->value = isCO ? &c->coEsc : NULL;
        if (propRowConstraintInverse)
            for (size_t k = 0; k < propRowConstraintInverse->buttons.size(); k++) propRowConstraintInverse->buttons[k]->visible = isCO;
        if (propConstraintNoticeAxes)
            propConstraintNoticeAxes->hidden = !(isCopy && !c->axisX && !c->axisY && !c->axisZ);
        if (propConstraintNoticeBB)
            propConstraintNoticeBB->hidden = !(isBB && c->influence > 0.0f && c->influence < 100.0f);
        // las filas de la fase 2 y el Bake (ver W3dConsUI)
        ConsUIBind(consUI, c, boneArm != NULL);
        BindConstraintSelection(this,boneArm,c);
    }

    // pestaña Vertices activa: las listas siguen a la malla activa (modo 1=uvmaps, 2=colors) + el toggle
    if (vertTab) {
        Mesh* mv = (Mesh*)ActiveObj;
        if (mv->uvMaps.empty() || mv->colorLayers.empty()) mv->PopulateLayers(); // crea la 1ra si falta
        if (propListUV)    propListUV->mesh    = mv;
        if (propListColor) propListColor->mesh = mv;
        if (propListVertGroups) propListVertGroups->mesh = mv; // grupos de vertices (huesos del rig 3D)
        if (propListUVGroups)   propListUVGroups->mesh   = mv; // UV groups (pesos por corner del rig 2D)
        if (propBtnColorMode && mv->activeColor >= 0 && mv->activeColor < (int)mv->colorLayers.size()) {
            const bool perVertex = mv->colorLayers[mv->activeColor]->perVertex;
            propBtnColorMode->button->text = T(perVertex ? "Convert to Corners" : "Convert to Vertices");
            propBtnColorMode->button->icon = perVertex ? IconType::selFace : IconType::selVertex;
        }
        // Delete | Move Up | Move Down: toda la fila solo si hay >1 elemento (borrar/reordenar necesita >=2)
        if (propRowUVOps && propRowUVOps->buttons.size() >= 3){
            bool more = (mv->uvMaps.size() > 1);
            for (int b = 0; b < 3; b++) propRowUVOps->buttons[b]->visible = more;
        }
        if (propRowColorOps && propRowColorOps->buttons.size() >= 3){
            bool more = (mv->colorLayers.size() > 1);
            for (int b = 0; b < 3; b++) propRowColorOps->buttons[b]->visible = more;
        }
        // Vertex Groups: pueden ser 0. Rename + Delete se ven con >=1; Move Up/Down con >=2.
        bool hasGrp = !mv->vertexGroups.empty();
        if (propBtnRenameGroup) propBtnRenameGroup->hidden = !hasGrp;
        if (propRowGroupOps && propRowGroupOps->buttons.size() >= 3){
            propRowGroupOps->buttons[0]->visible = hasGrp;                      // Delete
            propRowGroupOps->buttons[1]->visible = (mv->vertexGroups.size() > 1); // Move Up
            propRowGroupOps->buttons[2]->visible = (mv->vertexGroups.size() > 1); // Move Down
        }
        // Assign/Remove y Select/Deselect: solo con un grupo activo (sin grupo no hay a que asignar)
        if (propRowGroupAssign && propRowGroupAssign->buttons.size() >= 2)
            for (int b = 0; b < 2; b++) propRowGroupAssign->buttons[b]->visible = hasGrp && InteractionMode == EditMode;
        if (propRowGroupSel && propRowGroupSel->buttons.size() >= 2)
            for (int b = 0; b < 2; b++) propRowGroupSel->buttons[b]->visible = hasGrp && InteractionMode == EditMode;
        // UV Groups: MISMA regla que Vertex Groups (pueden ser 0)
        bool hasUVG = !mv->uvGroups.empty();
        if (propBtnRenameUVGroup) propBtnRenameUVGroup->hidden = !hasUVG;
        if (propRowUVGroupOps && propRowUVGroupOps->buttons.size() >= 3){
            propRowUVGroupOps->buttons[0]->visible = hasUVG;                   // Delete
            propRowUVGroupOps->buttons[1]->visible = (mv->uvGroups.size() > 1); // Move Up
            propRowUVGroupOps->buttons[2]->visible = (mv->uvGroups.size() > 1); // Move Down
        }
        // una malla de una LIBRERIA (o de lo que genera un proxy) es de SOLO LECTURA: las listas se ven, lo que las
        // edita no (el aviso esta en la tarjeta 3D Mesh; las acciones avisan igual: W3dReadOnlyMeshNotice)
        const bool ro = W3dMeshReadOnly(mv, true);
        const bool uvGroupEdit = hasUVG && InteractionMode == EditMode && !ro;
        if (propRowUVGroupAssign && propRowUVGroupAssign->buttons.size() >= 2)
            for (int b = 0; b < 2; b++) VisibleIfChanges(propRowUVGroupAssign->buttons[b], uvGroupEdit);
        if (propRowUVGroupSel && propRowUVGroupSel->buttons.size() >= 2)
            for (int b = 0; b < 2; b++) VisibleIfChanges(propRowUVGroupSel->buttons[b], uvGroupEdit);
        HiddenIfChanges(propBtnAddUV, ro || !kCollectionButtonRows);
        HiddenIfChanges(propBtnAddCol, ro || !kCollectionButtonRows);
        HiddenIfChanges(propBtnAddVG, ro || !kCollectionButtonRows);
        HiddenIfChanges(propBtnAddUVG, ro || !kCollectionButtonRows);
        HiddenIfChanges(propBtnColorMode, ro || !kCollectionButtonRows);
        HiddenIfChanges(propBtnRenameUV, ro);
        HiddenIfChanges(propBtnRenameColor, ro);
        if (ro) {
            HiddenIfChanges(propBtnRenameGroup, true);
            HiddenIfChanges(propBtnRenameUVGroup, true);
            ReadOnlyRow(propRowUVOps); ReadOnlyRow(propRowColorOps);
            ReadOnlyRow(propRowGroupOps); ReadOnlyRow(propRowGroupAssign); ReadOnlyRow(propRowGroupSel);
            ReadOnlyRow(propRowUVGroupOps); ReadOnlyRow(propRowUVGroupAssign); ReadOnlyRow(propRowUVGroupSel);
        }
    }

    // el boton de target muestra el objeto apuntado (se actualiza cada frame
    // para reflejar el cambio al elegirlo del desplegable)
    if (isCam || isInst){
        Target* tgt = ObjAsTarget(ActiveObj);
        PropButton* btn = isCam ? propBtnCamTarget : propBtnInstTarget;
        if (tgt && btn)
            btn->button->text = tgt->target ? tgt->target->name : std::string(T("None"));
    }

    if (hasExt) UpdateCardResourceExt(this, activeTab == 3, extLib, extIt, extGlobal);
    else UpdateCardResource(this, hasRec && activeTab == 3, recView, recId);
    UpdateAudioModifiersPanel(*this, activeTab == 4 ? sound : NULL,
                              activeTab == 4 && soundResource ? recId : std::string());
    // LO ALTERADO EN ESTE PROYECTO (un objeto que genera un proxy o una instancia, con un valor cambiado: un override):
    // sus numeros y sus casillas en amarillo
    {
        Object* o = (ActiveObj && W3dInstanceOf(ActiveObj)) ? ActiveObj : NULL;
        for (size_t g = 0; g < GroupProperties.size(); g++) {
            GroupPropertie* gp = GroupProperties[g];
            if (!gp || !gp->visible) continue;
            for (size_t k = 0; k < gp->properties.size(); k++) {
                PropertieBase* pb = gp->properties[k];
                if (!pb) continue;
                const void* ptr = NULL;
                if (pb->GetType() == PropertyType::Float) ptr = ((PropFloat*)pb)->value;
                else if (pb->GetType() == PropertyType::Bool) ptr = ((PropBool*)pb)->value;
                bool alt = false;
                if (o && ptr) { const int c = W3dFieldInstByPtr(o, ptr); alt = c >= 0 && W3dPrefabFieldAltered(o, c); }
                if (pb->altered != alt) { pb->altered = alt; g_redraw = true; }
            }
        }
    }
}

// (declarada en Properties.h) el editor UV la llama al ENTRAR a la edicion de huesos 2D (Tab, menu
// Add > Armature 2D, selector de Modo): el panel ACTIVO se para SOLO en la pestania "Armature 2D",
// que es la respuesta al "no veo en propiedades las opciones para editar el armature del uv" (antes
// la tarjeta estaba escondida al final de la pestania de datos del mesh). Si la pestania no
// corresponde, el fallback de UpdateTabs la corrige sola (no deja el panel en el vacio).
void PropsGoToArmature2D(){
    Properties* p = PropsActive;
    if (!p || p->BarTabs.size() < 7) return;
    g_activeTextField = NULL;   // cambiar de pestania des-enfoca el texto (igual que ClickTab)
    p->UpdateTabs();
    p->activeTab      = 6;
    p->focusInTabs = false;
    p->ClearSelectionGroups();
    p->UpdateTabs();
    p->Resize(p->width, p->height); // re-layout (scroll del grupo nuevo)
}

void Properties::ClickTab(int mx, int my){
    for (size_t i = 0; i < BarTabs.size(); i++){
        if (BarTabs[i]->visible && BarTabs[i]->Contains(mx, my)){
            g_activeTextField = NULL; // cambiar de pestania des-enfoca el texto
            activeTab = (int)i;
            focusInTabs = false; // con mouse la activa va blanca (no verde)
            UpdateTabs();
            Resize(width, height); // re-layout (scroll del nuevo grupo)
            return;
        }
    }
}

// las pestanias que tienen contenido SIN objeto activo (se miden, se dibujan y reciben el mouse): la 0 y la 9, y
// la 3 mientras hay un RECURSO de la biblioteca elegido (antes era la 10, la pestania "Recurso" que ya no existe;
// sin esto la tarjeta del recurso quedaba vacia, porque elegirlo suelta la escena)
bool Properties::TabGlobal() const {
    if (activeTab == 0 || activeTab == 9) return true;
    if (activeTab == 4) {
        int view = -1;
        return DopeActiveCurve(NULL, false) ||
               (W3dResourceActive(&view, NULL) && (view == W3D_VIEW_TEXTURES || view == W3D_VIEW_SOUNDS));
    }
    return activeTab == 3 && (W3dResourceActive(NULL, NULL) || W3dResourceExtActive(NULL, NULL, NULL));   // (uno de una libreria: tambien)
}

static int PropertiesCardWidth(int width, bool scrolling) {
    return width - bordersGS - gapGS - (scrolling ? 2 * GlobalScale : 0);
}

void Properties::Resize(int newW, int newH){
    ViewportBase::Resize(newW, newH);
    ResizeBorder(newW, newH);
    UpdateTabs(); // visibilidad de grupos antes de medir el contenido

    if (!ActiveObj && !TabGlobal()) {
        // sin objeto Y fuera de la pestania Render (global): sin contenido ni scrollbar (antes quedaba la
        // barra con el tamano viejo). En la pestania Render se mide su contenido global aunque no haya seleccion.
        PosY = 0;
        ResizeScrollbar(newW, newH, 0, 0, BarTopOffset());
        return;
    }

    int WidthCard = PropertiesCardWidth(width, scrollY);
    int heightCard = borderGS + borderGS + borderGS + (RowHeightGS + gapGS)*10;
    maxPixelsTitle = WidthCard - IconSizeGS - gapGS;

    for (size_t i=0; i < GroupProperties.size(); i++){
        GroupProperties[i]->Resize(WidthCard, heightCard);
    }

    // alto REAL del contenido (antes era -2000 hardcodeado: el scroll
    // vertical se calculaba mal, tambien en PC)
    int contentH = borderGS + RowHeightGS + gapGS; // titulo
    for (size_t i=0; i < GroupProperties.size(); i++){
        if (GroupProperties[i]->visible){
            // mismo paso que el render (y que ClickIn/CenterSelection)
            contentH += GroupProperties[i]->height + borderGS
                          + (GroupProperties[i]->open ? GlobalScale : 0);
        }
    }
    contentH += marginGS; // respiro abajo (la barra va por topOffset)
    if (restoringScroll) {
        PosY = restoredScroll;
        // Resize can run on tab activation before the selected object has rebound its rows.
        if (target == ActiveObj) restoringScroll = false;
    }
    ResizeScrollbar(newW, newH, 0, -contentH, BarTopOffset());
    scrollRight += 2 * GlobalScale;
}

void PropsUpdatePickerThumbnails() {
    UpdateTextureMixPickerThumbnails();
    PopupMenu* menu = OpenMenu;
    const bool materials = menu == MenuMaterials;
    const bool displacement = PropsIsDisplacementTextureMenu(menu);
    if (!menu || (!materials && menu != MenuTextures && menu != MenuTexturesNormal &&
                  menu != MenuTexturesMap && menu != MenuTexturesB && menu != bakeTexturePicker && !PropsIsBackgroundTextureMenu(menu) && !displacement)) return;
    W3dThumbnailsFrame();
    const int cols = menu->GridColumns();
    const int first = menu->scroll * cols;
    const int end = (std::min)((int)menu->items.size(), first + menu->VisibleRows() * cols);
    for (int i = first; i < end; ++i) {
        MenuItem* item = menu->items[(size_t)i];
        if (materials) {
            if (item->id == MatMenuDefault) {
                item->thumb = W3dThumbnail(W3D_VIEW_MATERIALS, "", &item->thumbW, &item->thumbH);
            } else if (item->id >= MatMenuExisting) {
                item->thumb = W3dThumbnail(W3D_VIEW_MATERIALS, item->text, &item->thumbW, &item->thumbH);
            }
        } else if (item->id >= 2 && !item->submenu) {
            std::string key;
            if (displacement) {
                const size_t index = (size_t)item->id - 2;
                key = PropsDisplacementTextureKey(index);
            } else {
                const size_t index = (size_t)item->id + 3;   // 2 corresponde a Textures[5]
                if (index < Textures.size() && Textures[index]) key = W3dTextureKey(Textures[index]);
            }
            if (!key.empty()) item->thumb = W3dThumbnail(W3D_VIEW_TEXTURES, key, &item->thumbW, &item->thumbH);
        }
    }
}
// EL IOR se ve con transmision (la parte de vidrio, un numero o su textura) o con lo transparente por alfa. Se mira CADA
// CUADRO: subir la Transmision de 0 a 1 lo tiene que mostrar en el momento (Rebind lo decidia solo al cambiar de objeto o
// de material: el IOR recien aparecia al elegir otra cosa y volver). Tambien sigue a un Ctrl+Z o a una Transmision animada
static void SyncIOR(Properties* p){
    if (!p || !p->propMap[W3D_MAP_IOR] || !p->propMap[W3D_MAP_TRANSMISSION]) return;
    Material* m = ActiveMaterialUI();
    if (!m || p->propMap[W3D_MAP_TRANSMISSION]->hidden) return;   // (sin material editable Rebind ya oculto las dos)
    const bool hide = !IORVisible(m);
    if (p->propMap[W3D_MAP_IOR]->hidden != hide) { p->propMap[W3D_MAP_IOR]->hidden = hide; PropertiesLayoutDirty = true; g_redraw = true; }
}

// LOS NUMEROS DE LA TARJETA MATERIAL siguen al material ANIMADO: el cabezal le cambia los valores y Rebind solo los
// escribia al elegir otro material. Los mapas en modo numero (su texto y su barra) y el factor de la capa elegida (que
// se muestra en %); los demas campos apuntan directo al material
static void SyncMatAnim(Properties* p){
    if (!p || !p->propMaterial || !p->propMaterial->visible) return;
    Material* m = ActiveMaterialUI();
    if (!m) return;
    for (int k = W3D_MAP_ROUGHNESS; k < W3D_MAPS; k++) {
        PropButton* b = p->propMap[k];
        if (!b || b->hidden || m->mapWithTexture[k] || b->button->editField) continue;
        float* v = MapValue(m, k);
        if (!v) continue;
        const std::string t = NumMapText(*v);
        if (b->button->text != t) { b->button->text = t; b->button->bar = MapBar(k, *v); g_redraw = true; }
    }
    const int sel = LayerPickedTex();
    PropFloat* f = p->propLayerForce[0];
    if (f && f->value == &gLayerForcePct && g_propFloatEditing != f && sel >= 0 && sel < (int)m->layers.size()) {
        const float pct = m->layers[(size_t)sel].force * 100.0f;
        if (gLayerForcePct != pct) { gLayerForcePct = pct; g_redraw = true; }
        f->animComp = sel;
    }
}

void Properties::Render(){
    // (sin puntero -se levanto el dedo, el mouse salio de la ventana-: nada queda resaltado)
    { extern int g_mouseHoverX;
      if (g_mouseHoverX < -9000) {
          if (gHighlightedSide) { gHighlightedSide->hover = false; gHighlightedSide = NULL; g_redraw = true; }
          if (gListSbHover && gListSbHover->sbState == 1) { gListSbHover->sbState = 0; gListSbHover = NULL; gListSbHoverPanel = NULL; g_redraw = true; }
      } }
    RowDragTick();   // (arrastrando una fila contra el borde de su lista: scrollea)
    MapNumContinue();
    SyncIOR(this);
    SyncMatAnim(this);   // (los numeros de un material animado)
    SyncBackground(this);
    // Ctrl+Z: al soltar el mouse, pushea el cambio de material (si difiere). Con un numero EDITANDOSE POR TEXTO
    // (click sin arrastrar o OK del teclado sobre Shininess / Alpha Test / ...) espera a que termine (Enter, Esc o
    // un click afuera): antes la foto del click se commiteaba vacia al soltar y lo tipeado quedaba sin Ctrl+Z.
    if (!leftMouseDown && !NumEditActive() && !gNumberKeys.material) UndoMaterialModCommit();
    RefreshTargetProperties();
    // (las tarjetas declaradas, en cada cuadro: tildar algo cambia sus 'when' ya, no al elegir otro objeto)
    if (W3dPanelsBind(panels, ActiveObj)) PropertiesLayoutDirty = true;
    UpdateTabs(); // que grupo mostrar segun la pestania (Objeto/Mesh)
    if (restoringScroll && target == ActiveObj) Resize(width, height);
    // el '*' del nombre del proyecto en la tarjeta Archivo: hay cambios sin guardar (io/ProjectChanges.h)
    if (propProjName && propFile && propFile->visible) {
        // (el MISMO label "Name" con que se construye la fila, traducido; el '*' al final lo mira el harness)
        const std::string want = std::string(T("Name")) + (W3dChangesHasCache() ? " *" : "");
        if (propProjName->name != want) propProjName->name = want;
    }

    w3dEngine::MatrixMode(w3dEngine::Projection);
    w3dEngine::LoadIdentity();

    w3dEngine::MatrixMode(w3dEngine::ModelView);
    w3dEngine::LoadIdentity();

    // Limpiar pantalla
    w3dEngine::Enable(w3dEngine::ScissorTest);
    const int glY = W3dScreenHeight - y - height; // arbol arriba-izq -> GL
    w3dEngine::Scissor(x, glY, width, height); // igual a tu viewport
    w3dEngine::ClearColor(
        ColorList[static_cast<int>(ColorID::background)][0],
        ColorList[static_cast<int>(ColorID::background)][1],
        ColorList[static_cast<int>(ColorID::background)][2],
        ColorList[static_cast<int>(ColorID::background)][3]
    );

    w3dEngine::Clear(w3dEngine::ColorBuffer | w3dEngine::DepthBuffer);

    w3dEngine::Viewport(x, glY, width, height); // x, y, ancho, alto
    w3dEngine::Ortho(0, width, height, 0, -1, 1);

    w3dEngine::Disable(w3dEngine::Fog);
    w3dEngine::Disable(w3dEngine::DepthTest);
    w3dEngine::Disable(w3dEngine::CullFace);
    w3dEngine::Disable(w3dEngine::Lighting);
    w3dEngine::Enable(w3dEngine::ColorMaterial);

    w3dEngine::BindTexture(Textures[0]->iID);

    w3dEngine::EnableArray(w3dEngine::VertexArray);
    w3dEngine::DisableArray(w3dEngine::NormalArray);
    w3dEngine::EnableArray(w3dEngine::TexCoordArray);
    w3dEngine::Enable(w3dEngine::Texture2D);
    w3dEngine::Enable(w3dEngine::Blend);
    w3dEngine::BlendAlpha();
#ifndef W3D_SYMBIAN
    w3dEngine::TexFilter(false);
#endif

    // la pestania Render (0) tiene ajustes GLOBALES (salida/pases): se dibuja SIEMPRE, con o sin seleccion.
    // Las demas pestanias son del objeto activo -> sin seleccion no hay contenido.
    if (ActiveObj || TabGlobal()){
        // los GRUPOS son globales y otro panel de propiedades pudo haberlos acomodado con OTRO ancho: relayout con el
        // propio antes de dibujar (mitigacion hasta hacerlos por-instancia). Solo los que se ven: eran las ~70 tarjetas
        // en cada cuadro, con todas sus filas (las de las otras pestanias y las de otros tipos de objeto); la que se
        // vuelve visible se mide aca mismo, en el cuadro en que aparece (UpdateTabs ya corrio)
        {
            int WidthCard = PropertiesCardWidth(width, scrollY);
            int heightCard = borderGS * 3 + (RowHeightGS + gapGS) * 10;
            for (size_t i = 0; i < GroupProperties.size(); i++){
                if (GroupProperties[i]->visible) GroupProperties[i]->Resize(WidthCard, heightCard);
            }
        }
        w3dEngine::PushMatrix();
        w3dEngine::Translatef(PosX + borderGS, PosY + borderGS + BarTopOffset(), 0);

        // el renglon del titulo (el objeto seleccionado) SIEMPRE ocupa su fila: sin
        // seleccion se deja el hueco, porque el hit-test del click y el culling ya
        // la cuentan (sin esto todo se dibujaba una fila mas arriba y el mouse "le
        // pegaba" a la opcion de arriba, bug al abrir sin seleccion)
        int recV = -1; std::string recId; W3dResourceItem recIt;
        if ((activeTab == 3 || (activeTab == 4 && !ActiveObj)) &&
            W3dResourceActive(&recV, &recId) &&
            (activeTab == 3 || recV == W3D_VIEW_TEXTURES) &&
            W3dViewRecInfo(recV, recId, &recIt)) {
            // PESTANIA RECURSO: el titulo es el RECURSO elegido en el outliner (icono del tipo + nombre)
            SetColorID(ColorID::white);
            if (recIt.icon >= 0 && recIt.icon < (int)IconsUV.size()) W3dDrawStrip4(IconMesh, IconsUV[(size_t)recIt.icon]->uvs);
            w3dEngine::PushMatrix();
            w3dEngine::Translatef((GLfloat)(IconSizeGS + gapGS), 0, 0);
            RenderBitmapText(recIt.name, textAlign::left, maxPixelsTitle);
            w3dEngine::PopMatrix();
            w3dEngine::Translatef(0, (GLfloat)(RowHeightGS + gapGS), 0);
        }
        else if (ActiveObj) DrawTitle(ActiveObj, maxPixelsTitle);
        else w3dEngine::Translatef(0, RowHeightGS + gapGS, 0);

        //render de los grupos de propiedades, con CULLING: el grupo que
        //queda completo fuera del viewport no se dibuja (solo se avanza
        //el cursor lo mismo que avanzaria su Render)
        int yLocal = PosY + borderGS + BarTopOffset() + RowHeightGS + gapGS;
        for (size_t i=0; i < GroupProperties.size(); i++){
            GroupPropertie* g = GroupProperties[i];
            if (!g->visible) continue;
            int step = g->height + borderGS + (g->open ? GlobalScale : 0);
            if (yLocal + step < 0 || yLocal > height) {
                w3dEngine::Translatef(0, (GLfloat)step, 0); // fuera: solo avanzar
            } else {
                // ...y de la que entra a medias, solo las filas a la vista (en Y local a la tarjeta)
                g_propClipTop = -yLocal; g_propClipBottom = height - yLocal;
                g->Render();
            }
            yLocal += step;
        }
        g_propClipTop = -1000000000; g_propClipBottom = 1000000000;


        w3dEngine::PopMatrix();
    }

    //w3dEngine::Disable(w3dEngine::ScissorTest);
    RenderBar();
    DrawBorders(this);
    DrawScrollbar(this);
    w3dEngine::Disable(w3dEngine::ScissorTest);
}

void Properties::ChangeTab(int dir){
    // DINAMICO: avanza al SIGUIENTE tab VISIBLE en la direccion 'dir', saltando los ocultos y envolviendo.
    // (Antes usaba n=hasTab3?3:2 -> nunca llegaba a Vertices/Modifiers por teclado: solo con el mouse.)
    int n = (int)BarTabs.size();
    if (n <= 0) return;
    for (int k = 0; k < n; k++){
        activeTab = (activeTab + dir + n) % n;
        if (BarTabs[activeTab]->visible) break; // primer tab visible en esa direccion
    }
    ClearSelectionGroups();   // la pestaña nueva entra sin nada resaltado
    UpdateTabs();             // visibilidad de los grupos de la nueva pestaña
    Resize(width, height);    // RECALCULA el scroll (MaxPosY) del nuevo contenido
}

// pone el foco en el primer grupo VISIBLE de la pestaña actual (al bajar de las
// pestañas a las propiedades). Sin esto el foco quedaba en un grupo invisible
// (ej: transforms cuando estas en Materiales) y la navegacion se rompia.
void Properties::EnterFirstGroupVisible(){
    focusInTabs = false;   // entrar a las filas: dejamos las pestanias
    for (size_t i = 0; i < GroupProperties.size(); i++){
        if (GroupProperties[i]->visible){
            selectIndex = (int)i;
            GroupProperties[i]->selectIndex = -1; // cabecera del grupo
            CenterSelection();
            return;
        }
    }
}

// Volver con la tecla verde recupera el foco sin desplazar el contenido.
void Properties::ResumeSelection(){
    RefreshTargetProperties();
    if (!focusInTabs) {
        if (selectIndex >= 0 && selectIndex < (int)GroupProperties.size() && GroupProperties[selectIndex]->visible) {
            GroupPropertie* g = GroupProperties[selectIndex];
            if (g->selectIndex >= (int)g->properties.size() || (g->selectIndex >= 0 && !g->open)) g->selectIndex = -1;
        } else {
            const int scroll = PosY;
            EnterFirstGroupVisible();
            PosY = scroll;
        }
    }
    g_redraw = true;
}

// arriba estando en las pestañas: wrap a la ULTIMA propiedad del ULTIMO grupo visible (simetrico a bajar
// desde la ultima opcion -> pestanias).
void Properties::EnterLastGroupVisible(){
    for (int i = (int)GroupProperties.size() - 1; i >= 0; i--){
        if (GroupProperties[i]->visible){
            selectIndex = i;
            GroupProperties[i]->selectLastIndexProperty(); // ultima propiedad seleccionable del grupo
            CenterSelection();
            return;
        }
    }
}

// nada resaltado en las propiedades (mientras el foco esta en las pestañas)
void Properties::ClearSelectionGroups(){
    for (size_t i = 0; i < GroupProperties.size(); i++)
        GroupProperties[i]->selectIndex = -2;
}

// la propiedad seleccionada por teclado (NULL si es una cabecera o nada)
static PropertieBase* PropRowSelected(std::vector<GroupPropertie*>& gps, int selectIndex){
    if (selectIndex < 0 || selectIndex >= (int)gps.size()) return NULL;
    GroupPropertie* g = gps[selectIndex];
    if (g->selectIndex < 0 || g->selectIndex >= (int)g->properties.size()) return NULL;
    return g->properties[g->selectIndex];
}

static GroupPropertie* KeyboardGroup(const Properties& panel) {
    const int i = panel.selectIndex;
    if (panel.focusInTabs || i < 0 || i >= (int)panel.GroupProperties.size()) return NULL;
    GroupPropertie* group = panel.GroupProperties[i];
    return group->visible ? group : NULL;
}

bool Properties::FocusNumberKeyframe() {
    GroupPropertie* group = KeyboardGroup(*this);
    if (!group || !group->open || editing) return false;
    PropertieBase* row = PropRowSelected(GroupProperties, selectIndex);
    if (!row || row->GetType() != PropertyType::Float || row->AnimProp() < 0 || !row->Selectable()) return false;
    LayoutPropertyArrowRelease();
    PropsActive = this;
    g_kfFocusProp = row;
    g_redraw = true;
    return true;
}

static void StepPropertyNumber(PropFloat* row, int dir, unsigned int scale) {
    if (row->onBeforeChange == BeforeRotationProperty && ActiveObj && ActiveObj->rotMode == RotQuaternion) {
        DragPropertyNumber(row, dir * row->fineStep * scale / row->dragStep);
        return;
    }
    const bool choices = row->options && row->nOptions > 0;
    const float current = *row->value;
    float base = current;
    float step = row->fineStep;
    if (row->integer || choices) {
        base = floorf(base + 0.5f);
        step = (std::max)(1.0f, floorf(step + 0.5f));
    }
    float next = choices ? base + dir : base + dir * step * scale;
    if (choices) next = (std::max)(0.0f, (std::min)((float)(row->nOptions - 1), next));
    if (row->hasRange) next = (std::max)(row->minVal, (std::min)(row->maxVal, next));
    if (next != current || row->mixed) {
        row->Set(next);
        g_redraw = true;
    }
}

static unsigned int PropertyKeyTimeMs() {
#ifdef W3D_SYMBIAN
    return SDL_GetTicks();
#else
    return w3dGetTicks();
#endif
}

bool Properties::NumberArrowHeld() const {
    return gNumberKeys.panel == this;
}

bool Properties::KeyHorizontal(int dir, bool repeat) {
    if (!repeat) LayoutPropertyArrowRelease();
    GroupPropertie* group = KeyboardGroup(*this);
    PropertieBase* row = group && group->open ? PropRowSelected(GroupProperties, selectIndex) : NULL;
    if (row && !row->Selectable()) row = NULL;
    PropFloat* number = row && row->GetType() == PropertyType::Float ? (PropFloat*)row : NULL;
    if (repeat && (number || gNumberKeys.panel)) {
        if (!number || editing || gNumberKeys.panel != this || gNumberKeys.row != number ||
            gNumberKeys.value != number->value || gNumberKeys.dir != dir) {
            LayoutPropertyArrowRelease(dir);
            return false;
        }
        const unsigned int now = PropertyKeyTimeMs();
        const unsigned int held = now - gNumberKeys.started;
        const bool sl = number->slider;   // un deslizador (0..1) se recorre entero en ~1 s manteniendo la flecha
        if (held >= (sl ? 200u : 300u) && now - gNumberKeys.stepped >= (sl ? 35u : 65u)) {
            const unsigned int speed = sl ? (held < 400 ? 1 : held < 650 ? 2 : held < 950 ? 4 : 8)
                                          : (held < 600 ? 1 : held < 950 ? 2 : held < 1400 ? 4 : 8);
            gNumberKeys.stepped = now;
            PropsActive = this;
            StepPropertyNumber(number, dir, speed);
        }
        return true;
    }

    PropsActive = this;
    if (focusInTabs) { ChangeTab(dir); return true; }
    if (!group) return false;
    if (row && TextureRampRow(*this, row)) {
        if (dir < 0) row->button_left(); else row->button_right();
        return true;
    }
    if (dir > 0 && ListMenuKeyboard()) return true;
    if (editing) {
        if (dir < 0) group->button_left(); else group->button_right();
        return true;
    }
    if (row && g_kfFocusProp == row) {
        if (dir < 0) { g_kfFocusProp = 0; g_redraw = true; }
        return true;
    }
    if (number) {
        if (dir > 0 && LShiftPressed && FocusNumberKeyframe()) return true;
        if (group == propMaterial || group == propBakedCard) UndoMaterialModStart(group == propBakedCard ? BakedForEdit() : ActiveMaterialUI());
        gNumberKeys.panel = this;
        gNumberKeys.row = number;
        gNumberKeys.value = number->value;
        gNumberKeys.dir = dir;
        gNumberKeys.started = gNumberKeys.stepped = PropertyKeyTimeMs();
        gNumberKeys.material = group == propMaterial || group == propBakedCard;
        gCurveDragUndo = false;
        StepPropertyNumber(number, dir, 1);
        return true;
    }
    if (row && row->GetType() == PropertyType::Button && ((PropButton*)row)->KbMove(dir)) {
        g_redraw = true;
        return true;
    }
    if (row && row->GetType() == PropertyType::ButtonRow) {
        if (dir < 0) row->button_left(); else row->button_right();
        g_redraw = true;
        return true;
    }
    if (row && dir > 0 && row->AnimProp() >= 0) {
        g_kfFocusProp = row;
        g_redraw = true;
        return true;
    }
    if (group->selectIndex == -1 && group->open != (dir > 0)) {
        SetOpenGroup(dir > 0);
        g_redraw = true;
    }
    return true;
}

void Properties::button_left() { KeyHorizontal(-1, false); }
void Properties::button_right() { KeyHorizontal(+1, false); }

void Properties::mouse_button_up(int button){
    W3D_ONLY_BY_CONTROLS();   // (Symbian: el OK del cursor virtual sigue como estaba)
    if (button == W3dMB_IZQ && (TextureRampRelease(*this) || TextureCurveRelease(*this))) { ViewPortClickDown = false; return; }
    if (gMapDragK >= 0 && button == W3dMB_IZQ) { MapDragRelease(); return; }
    // si se apreto sobre un PropFloat y NO se arrastro (click puro) -> abrir la edicion por TEXTO (todo seleccionado,
    // tipear reemplaza + enter). Si se arrastro, el valor ya cambio y no se edita.
    if (gFloatDrag && !gFloatDragMoved && button == W3dMB_IZQ) {
        PropsActive = this;
        gFloatDrag->StartEditText(); // editor INLINE de Whisk3D (el texto entra por SDL_TEXTINPUT como siempre)
    }
    ReleasePropertyNumber(*this, gFloatDrag);
    gFloatDrag = NULL; gFloatDragMoved = false; gFloatDragAccum = 0.0f;
    gListScrollList = NULL; // fin del drag-scroll de la lista
    if (gListResizeList) gListResizeList->handleState = 0;
    gListResize = false; gListResizeList = NULL;
    if (gListSbDrag) {
        extern int g_mouseHoverX, g_mouseHoverY;
        PropListMeshParts* hover = ToolbarUsesTouch() ? NULL : ListSbIn(this, g_mouseHoverX, g_mouseHoverY, NULL);
        gListSbDrag->sbState = 0;
        if (hover) hover->sbState = 1;
        gListSbHover = hover;
        gListSbHoverPanel = hover ? this : NULL;
        gListSbDrag = NULL;
        g_redraw = true;
    }
    if (gRowDrag && !gRowFinger) RowDragRelease();   // (la fila arrastrada con el mouse cae donde marca la linea)
    // fin del arrastre de un paso de rutina: cae ARRIBA de la fila marcada
    if (gStepDrag && gStepMoved && g_routineRowDestination >= 0) PropsRoutineMoveStep(gStepFrom, g_routineRowDestination);
    gStepDrag = NULL; g_routineRowDestination = -1;
    if (!editing) ViewPortClickDown = false;
}

// RUEDA sobre un numero (estandar de la industria): sobre la CAJA de un deslizador la rueda cambia el valor (Shift = fino);
// sobre cualquier otro numero, Ctrl+rueda. Afuera de la caja (la etiqueta) la rueda sigue scrolleando el panel. La rueda
// HORIZONTAL (touchpad / rueda inclinable) cambia siempre el numero bajo el cursor.
static bool gWheelHoriz = false, gWheelConsumed = false;
static bool PropsWheelNumber(float notches, int mx, int valueLeftX, bool editingNow){
    if (notches == 0.0f || !PropHoverGroup || PropHoverRow < 0 || PropHoverRow >= (int)PropHoverGroup->properties.size()) return false;
    PropertieBase* prop = PropHoverGroup->properties[PropHoverRow];
    if (prop->GetType() != PropertyType::Float) return false;
    PropFloat* pf = (PropFloat*)prop;
    if (!pf->value || pf->mixed || editingNow || g_propFloatEditing) return false;
    const bool overBox = mx >= valueLeftX;
    if (!gWheelHoriz && !LCtrlPressed && !(pf->slider && overBox)) return false;
    float step = pf->fineStep;
    if (pf->slider && pf->hasRange && pf->maxVal > pf->minVal) step = (pf->maxVal - pf->minVal) / 20.0f;   // 20 pasos de punta a punta
    if (pf->integer) step = (std::max)(1.0f, floorf(step + 0.5f));
    if (LShiftPressed && !pf->integer) step *= 0.1f;
    pf->Set(pf->baseStep() + notches * step);
    g_redraw = true;
    return true;
}
// (desde controls.cpp: la rueda horizontal solo la quiere Properties) devuelve true si cambio un numero
bool PropsWheelHorizontal(ViewportBase* vp, float dx, int mx, int my){
    Properties* p = dynamic_cast<Properties*>(vp);
    if (!p) return false;
    gWheelHoriz = true; gWheelConsumed = false;
    p->event_mouse_wheel(dx, mx, my);
    gWheelHoriz = false;
    return gWheelConsumed;
}

void Properties::event_mouse_wheel(float dy, int mx, int my){
    if (editing) return;
    dy *= 1.5f;
    // rueda sobre las PESTAÑAS (barra superior) = scroll horizontal (para llegar a Modifiers cuando el
    // panel es angosto). Mismo comportamiento que la barra del viewport 3D. Fuera de la barra -> vertical.
    {
      if (BarScrollHorizontal(mx, my, (int)(dy * 40))) return; }
    // si el mouse esta sobre una LISTA (mesh parts / selector), la rueda la scrollea A
    // ELLA (antes solo scrolleaba el panel entero -> el componente "obligaba" al estilo
    // Symbian de Enter+flechas). Reusa el hover ya trackeado (PropHoverGroup/Fila).
    static PropListMeshParts* wheelList = NULL;
    static float wheelRemainder = 0.0f;
    if (PropsWheelNumber(dy / 1.5f, mx, x + PosX + borderGS * 2 + (PropHoverGroup ? PropHoverGroup->colLabel : 0), editing)) { gWheelConsumed = true; return; }
    if (gWheelHoriz) return;   // (la rueda horizontal que no cae sobre un numero no scrollea nada)
    if (PropListMeshParts* lst = ListIn(my, NULL, NULL, NULL)) {
        {
            int n = lst->ListCount();
            int vis = (std::min)(n, lst->RowsHeight());
            if (n > vis) {
                if (wheelList != lst) wheelRemainder = 0.0f;
                wheelList = lst;
                wheelRemainder += dy;
                const int rows = (int)wheelRemainder;
                wheelRemainder -= rows;
                lst->SnapScroll();
                lst->scrollRow -= rows;
                if (lst->scrollRow > n - vis) lst->scrollRow = n - vis;
                if (lst->scrollRow < 0) lst->scrollRow = 0;
                g_redraw = true;
                return; // consumido por la lista: NO scrollea el panel
            }
        }
    }
    wheelList = NULL;
    wheelRemainder = 0.0f;
    MouseWheel = true;
    ScrollY((int)(dy * 2 * RowHeightGS));
    MouseWheel = false;
}

// apaga el hover de TODOS los botones de fila (no solo los conocidos: si no, el
// hover de los nuevos -Render/Export- quedaba pegado al salir el mouse)
void Properties::ResetButtonHovers(){
    for (size_t i = 0; i < GroupProperties.size(); i++)
        for (size_t j = 0; j < GroupProperties[i]->properties.size(); j++)
            if (GroupProperties[i]->properties[j]->GetType() == PropertyType::Button)
                ((PropButton*)GroupProperties[i]->properties[j])->button->hover = false;
}

void Properties::ClearHover(){
    if (gListSbHoverPanel == this) {
        if (gListSbHover && gListSbHover->sbState == 1) { gListSbHover->sbState = 0; g_redraw = true; }
        gListSbHover = NULL; gListSbHoverPanel = NULL;
    }
    ResetButtonHovers();
    PropHoverGroup = NULL;
    PropHoverRow = -1;
}

void Properties::FindMouseOver(int mx, int my){
    PropsActive = this; // este panel pasa a ser el activo
    // hover de FILAS (texto blanco / borde del checkbox) y de los
    // botones de fila; mismo recorrido que ClickIn
    ResetButtonHovers(); // apaga TODOS los botones (luego se prende el de la fila)
    PropHoverGroup = NULL;
    PropHoverRow = -1;
    if (mouseOverScrollY) return; // el "scrollbar area" esta reservada
    if ((!ActiveObj && !TabGlobal()) || !Contains(mx, my)) return; // pestania Render (global): hover sin seleccion
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        int hHeader = borderGS + RowHeightGS + gapGS;
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                int hRow = g->ResizeRow(prop);
                if (hRow > 0 && prop->GetType() != PropertyType::Gap &&
                    prop->Selectable() &&
                    my >= yRow && my < yRow + hRow) {
                    PropHoverGroup = g;
                    PropHoverRow = (int)j;
                    if (prop->GetType() == PropertyType::Button) {
                        int left = x + PosX + borderGS + borderGS;
                        Button* b2 = ((PropButton*)prop)->button;
                        b2->hover = (mx >= left && mx < left + b2->width);
                    }
                    return;
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
}

// TOUCH: arrastrar 1 dedo sobre el CONTENIDO = scroll vertical. (La barra de pestañas la maneja el gesto
// lockeado en controls.cpp con BarScrollBy; aca solo el contenido.)
// TACTIL: latch del mini-listado que se esta scrolleando con el dedo (se decide en el 1er evento del gesto, cuando el
// dedo esta ~sobre el punto del down, y se mantiene hasta soltar aunque el dedo se salga del box). Separado del latch
// de mouse (gListScrollList) para que no se pisen. Lo limpia PropertiesTouchScrollEnd() en el up.
static PropListMeshParts* gTouchScrollList = NULL;
static bool  gTouchScrollDecided = false;
static float gTouchScrollAccum = 0.0f;
static PropListMeshParts* gListSettling = NULL;
static float gListSettleTarget = 0.0f;
static unsigned gListSettleLast = 0;
static bool SmoothListTouch() {
#ifdef __ANDROID__
    return true;
#elif !defined(W3D_NO_TESTS) && !defined(W3D_SYMBIAN)
    extern bool g_w3dTestScene;
    return g_w3dTestScene;
#else
    return false;
#endif
}
bool PropertiesTouchListScrolling() { return gTouchScrollList && SmoothListTouch(); }
bool PropertiesTouchListOverscrolled() { return PropertiesTouchListScrolling() && gTouchScrollList->Overscrolled(); }
bool PropertiesListScrollSettling() { return gListSettling != NULL; }
void PropertiesListScrollStop() {
    if (gListSettling) { gListSettling->SnapScroll(); gListSettling = NULL; g_redraw = true; }
}
void PropertiesListScrollTick(unsigned now) {
    if (!gListSettling) return;
    const float dt = (float)(std::min)(50u, now - gListSettleLast);
    gListSettleLast = now;
    const float pos = gListSettling->ScrollPosition();
    const float target = (std::min)(gListSettleTarget, gListSettling->ScrollLimit());
    const float next = W3dElasticScrollReturn(pos, target, dt);
    if (next == target) {
        gListSettling->SetScrollPosition(target);
        gListSettling->SnapScroll();
        gListSettling = NULL;
    } else gListSettling->SetScrollPosition(next);
    g_redraw = true;
}

void PropertiesTouchScrollEnd(){ // llamada desde controls.cpp al soltar (fin del gesto tactil)
    if (PropertiesTouchListScrolling() && gTouchScrollList->scrollOffset != 0.0f) {
        const int rowH = (std::max)(1, RowHeightGS + gapGS);
        gListSettling = gTouchScrollList;
        gListSettleTarget = (std::max)(0.0f, (std::min)(gListSettling->ScrollLimit(), floorf(gListSettling->ScrollPosition() / rowH + 0.5f) * rowH));
        gListSettleLast = PropertyKeyTimeMs();
        g_redraw = true;
    }
    gTouchScrollList = NULL; gTouchScrollDecided = false; gTouchScrollAccum = 0.0f;
    gListScrollList  = NULL; // por las dudas, tambien el latch de mouse
    if (gTouchResize) { gTouchResize = false; if (gListResizeList) gListResizeList->handleState = 0; gListResizeList = NULL; }
}

bool Properties::event_finger_scroll(int px, int py, int dx, int dy){
    // 1er evento del gesto: decidir si el dedo empezo sobre un mini-listado con contenido scrolleable
    if (!gTouchScrollDecided) {
        gTouchScrollDecided = true;
        gTouchScrollAccum = 0.0f;
        // el dedo empezo en la FRANJA DE ABAJO de una lista (su linea): la agranda / la achica
        gTouchResize = false; gTouchResizeAcc = 0.0f;
        { int yTop = 0, hF = 0; GroupPropertie* gg = NULL;
          PropListMeshParts* la = ListIn(py, &yTop, &hF, &gg);
          const int left = la ? x + PosX + borderGS * 2 + la->RowsXOffset() : 0;
          if (la && px >= left && px < left + la->width && py >= yTop + hF - gapGS - borderGS - PropListMeshParts::Handle() - GlobalScale * 3) {
              gTouchResize = true; gListResizeList = la; } }
        int listTop = 0, listHeight = 0; GroupPropertie* listGroup = NULL;
        PropListMeshParts* l = ListIn(py, &listTop, &listHeight, &listGroup);
        const int rowX = l ? x + PosX + borderGS * 2 + l->RowsXOffset() : 0;
        gTouchScrollList = l && px >= rowX && px < rowX + l->width && l->ListCount() > l->RowsHeight() ? l : NULL;
    }
    if (gTouchResize && gListResizeList) {
        PropListMeshParts* la = gListResizeList;
        const int rowH = RowHeightGS + gapGS;
        int px = la->RowHeightPx() + dy;
        const int mn = (la->minRows > 0 ? la->minRows : 1) * rowH - gapGS;
        if (px < mn) px = mn;
        if (px > 24 * rowH) px = 24 * rowH;
        la->heightPx = px; la->heightFixed = true; la->rowsMax = la->RowsHeight(); la->handleState = 2;
        la->FitWindow();
        PropertiesLayoutDirty = true;
        Resize(width, height);
        g_redraw = true;
        return true;
    }
    if (gTouchScrollList) {
        int n = gTouchScrollList->ListCount();
        int vis = (std::min)(n, gTouchScrollList->RowsHeight());
        if (n > vis) {
            if (SmoothListTouch()) {
                gTouchScrollList->DragScroll(-(float)dy);
                g_redraw = true;
                return true;
            }
            int rowH = RowHeightGS + gapGS; if (rowH < 1) rowH = 1;
            gTouchScrollAccum += (float)dy;               // dedo hacia abajo (dy>0) = ver items de arriba
            int steps = (int)(gTouchScrollAccum / rowH);
            if (steps != 0) {
                gTouchScrollAccum -= (float)(steps * rowH);
                int newValue = gTouchScrollList->scrollRow - steps;
                if (newValue > n - vis) newValue = n - vis;
                if (newValue < 0) newValue = 0;
                if (newValue != gTouchScrollList->scrollRow) { gTouchScrollList->scrollRow = newValue; g_redraw = true; }
            }
            return true; // consumido por la lista: el panel NO scrollea
        }
    }
    ScrollByTouch(0, dy, true);
    return true;
}

void Properties::event_mouse_motion(int mx, int my) {
    if (TextureRampMove(*this, mx) || TextureCurveMove(*this, mx, my)) return;
    // (el numero de un mapa del material: la barra sigue al mouse en ABSOLUTO; el viewport queda activo aunque el mouse
    //  salga, y el cursor NO se envuelve: NoWrapCursor)
    if (gMapDragK >= 0) { if (leftMouseDown) { ViewPortClickDown = true; MapDragMove(mx); } return; }
    // arrastre de un PropFloat (posicion/rotacion/escala/shininess): mover el
    // mouse en horizontal cambia el valor. Va ANTES del check de 'editando'.
    if (gFloatDrag) {
        if (!leftMouseDown) { ReleasePropertyNumber(*this, gFloatDrag); gFloatDrag = NULL; return; }
        // un Rebind entre el down y este motion puede haber ocultado la fila
        // (value = NULL): cortar el drag (el gemelo tactil gTouchSlide ya chequea)
        if (!gFloatDrag->value) { ReleasePropertyNumber(*this, gFloatDrag); gFloatDrag = NULL; return; }
        // ZONA MUERTA: hasta que el mouse no se movio unos pixeles NO cambia el valor -> un click puro (sin mover)
        // deja el valor intacto y al soltar abre la edicion por TEXTO. Pasado el umbral, arrastra como siempre.
        const bool rotationField = gFloatDrag->onBeforeChange == BeforeRotationProperty;
        // CheckWarpMouseInViewport updates lastMouseX after dispatch and keeps
        // it in sync when the pointer wraps. The global dx is one event behind.
        float step = rotationField ? mx - (gFloatDragFirstMotion ? gFloatDragClickX : lastMouseX) : dx;
        gFloatDragFirstMotion = false;
        gFloatDragAccum += step;
        if (!gFloatDragMoved) {
            if (fabsf(gFloatDragAccum) < 4.0f * GlobalScale) return; // sigue siendo un click potencial
            gFloatDragMoved = true;
            if (rotationField) step = gFloatDragAccum;
        }
        ViewPortClickDown = true; // mantiene el viewport activo durante el arrastre
        DragPropertyNumber(gFloatDrag, step);
        return;
    }

    if (editing) return;

    if (gListResize) {
        if (!leftMouseDown || !gListResizeList) {
            if (gListResizeList) gListResizeList->handleState = 0;
            gListResize = false; gListResizeList = NULL;
        } else {
            // arrastrar la linea de abajo: el alto sigue al mouse DE A PIXEL (no de a renglon); puede sobrar lugar
            PropListMeshParts* list = gListResizeList;
            const int rowH = RowHeightGS + gapGS;
            int px = gRowList0 + (my - gListResizeY0);
            const int mn = (list->minRows > 0 ? list->minRows : 1) * rowH - gapGS;
            if (px < mn) px = mn;
            if (px > 24 * rowH) px = 24 * rowH;
            if (px != list->heightPx || !list->heightFixed) {
                list->heightPx = px; list->heightFixed = true;
                list->rowsMax = list->RowsHeight();
                list->FitWindow();
                PropertiesLayoutDirty = true;   // (las tarjetas de abajo se reacomodan)
                Resize(width, height);
                g_redraw = true;
            }
            ViewPortClickDown = true;
        }
        return;
    }
    // el puntero sobre un BOTON DEL COSTADO de una lista: se resalta (apagado, no)
    {
        Button*& highlighted = gHighlightedSide;
        Button* now = NULL;
        if (!leftMouseDown && !middleMouseDown) {
            PropListMeshParts* lb = NULL;
            const int k = ButtonListSideIn(this, mx, my, &lb);
            if (k >= 0 && lb && lb->SideEnabled(k)) now = lb->sideBtn[k];
        }
        if (now != highlighted) {
            if (highlighted) highlighted->hover = false;
            if (now) now->hover = true;
            highlighted = now; g_redraw = true;
        }
    }
    // el puntero sobre la LINEA de abajo de una lista: se pone blanca (ahi se agarra para agrandarla / achicarla)
    {
        static PropListMeshParts* over = NULL;
        PropListMeshParts* now = NULL;
        if (!leftMouseDown && !middleMouseDown) {
            int yTop = 0, hF = 0; GroupPropertie* gg = NULL;
            PropListMeshParts* la = ListIn(my, &yTop, &hF, &gg);
            if (la && gg && mx >= x + PosX && mx <= x + PosX + gg->width + borderGS * 2 &&
                my >= yTop + hF - gapGS - borderGS - PropListMeshParts::Handle()) now = la;
        }
        if (now != over) {
            if (over && over->handleState == 1) over->handleState = 0;
            if (now) now->handleState = 1;
            over = now; g_redraw = true;
        }
    }

    // LA BARRITA DE SCROLL de una lista, agarrada: sigue al puntero
    if (gListSbDrag) {
        if (leftMouseDown) { gListSbDrag->ScrollFromY(my - gListSbTop); ViewPortClickDown = true; g_redraw = true; return; }
        gListSbDrag->sbState = 0; gListSbDrag = NULL; g_redraw = true;
    }
    // LA FILA de una lista con el puntero encima: su texto en blanco
    {
        static PropListMeshParts* overL = NULL;
        PropListMeshParts* l = NULL; int row = -1;
        if (!leftMouseDown && !middleMouseDown) row = RowListIn(this, mx, my, &l, NULL, NULL);
        if (row < 0) l = NULL;
        if (overL && (overL != l)) { if (overL->hoverRow >= 0) { overL->hoverRow = -1; g_redraw = true; } }
        if (l && l->hoverRow != row) { l->hoverRow = row; g_redraw = true; }
        overL = l;
    }
    // ...y con el puntero encima, mas ancha y blanca
    {
        PropListMeshParts* now = (!leftMouseDown && !middleMouseDown) ? ListSbIn(this, mx, my, NULL) : NULL;
        if (now != gListSbHover || (now && now->sbState == 0)) {
            if (gListSbHover && gListSbHover->sbState == 1) gListSbHover->sbState = 0;
            if (now) now->sbState = 1;
            gListSbHover = now; gListSbHoverPanel = now ? this : NULL; g_redraw = true;
        }
    }
    // UNA FILA arrastrada (cualquier lista): mas de media fila de movimiento = arrastre; la linea marca donde cae
    if (gRowDrag) {
        if (!leftMouseDown && !gRowFinger) { gRowDrag->rowDestination = -1; gRowDrag = NULL; g_redraw = true; }
        else {
            const int rowH = RowHeightGS + gapGS;
            gLastRowY = my;
            if (gRowMoved || abs(my - gRowY0) >= rowH / 2) { gRowMoved = true; RowDragDestination(my); }
            ViewPortClickDown = true;
            return;
        }
    }

    // un PASO DE RUTINA arrastrado: la linea marca la fila donde cae (mas de media fila de movimiento = arrastre)
    if (gStepDrag) {
        if (!leftMouseDown) { gStepDrag = NULL; g_routineRowDestination = -1; g_redraw = true; }
        else {
            const int rowH = RowHeightGS + gapGS;
            if (gStepMoved || abs(my - gStepY0) >= rowH / 2) {
                gStepMoved = true;
                const int n = gStepDrag->ListCount();
                int d = gStepDrag->scrollRow + (my - gStepLimit + rowH / 2) / rowH;
                if (d < 0) d = 0;
                if (d > n) d = n;
                if (d != g_routineRowDestination) { g_routineRowDestination = d; g_redraw = true; }
            }
            ViewPortClickDown = true;
            return;
        }
    }
    // un paso AGARRADO con G: lo mueve el mouse (una fila por alto de renglon)
    if (PropsRoutineGrabbing()) { PropsRoutineGrabMouse(dy); g_redraw = true; return; }

    // DRAG-SCROLL de un mini-listado: si el press empezo sobre una lista, arrastrar vertical scrollea ESA lista
    // (scrollRow sigue al dedo) en vez del panel entero. Se suelta al levantar el dedo.
    if (gListScrollList) {
        if (!leftMouseDown) { gListScrollList = NULL; }
        else {
            int n = gListScrollList->ListCount();
            int vis = n < gListScrollList->rowsMax ? n : gListScrollList->rowsMax;
            if (n > vis) {
                int rowH = RowHeightGS + gapGS; if (rowH < 1) rowH = 1;
                int newValue = gListScroll0 - (my - gListScrollY0) / rowH; // dedo hacia abajo = ver items de arriba
                if (newValue > n - vis) newValue = n - vis;
                if (newValue < 0) newValue = 0;
                if (newValue != gListScrollList->scrollRow) { gListScrollList->scrollRow = newValue; g_redraw = true; }
            }
            ViewPortClickDown = true;
            return; // consumido por la lista: el panel NO scrollea
        }
    }

    if (middleMouseDown || leftMouseDown) {
        ViewPortClickDown = true;

        ScrollX(dx);
        ScrollY(dy);
        return;
    }
    //si no se esta haciendo click. entonces miras si el mouse esta encima de algo
    else {
        FindMouseOver(mx, my);
    }
}

void Properties::event_key_down(int keyCode, bool repeat){
    const int key = keyCode;
    // la lista de pasos de una rutina: X / Supr borra el paso, G lo agarra (y agarrado, las flechas lo mueven)
    if (!editing && PropsRoutineKey(key)) { g_redraw = true; return; }
    if (key == W3dK_LEFT || key == W3dK_RIGHT) {
        KeyHorizontal(key == W3dK_LEFT ? -1 : +1, repeat);
        return;
    }
    // la 'I' con el mouse ENCIMA de una fila animable (la que tiene rombo): pone / saca su keyframe en el frame actual,
    // como el click en el rombo (objetos, luces, camaras, el fondo, los canales de un material)
    if (!editing && repeat == 0 && key == W3dK_I && PropHoverGroup && PropHoverGroup->reserveKeyBtn &&
        PropHoverRow >= 0 && PropHoverRow < (int)PropHoverGroup->properties.size() && W3dKeyframeToggle) {
        PropertieBase* hp = PropHoverGroup->properties[(size_t)PropHoverRow];
        if (hp && hp->AnimProp() >= 0) { W3dKeyframeToggle(hp->AnimProp(), hp->AnimComp()); g_redraw = true; return; }
    }
    // BACKSPACE / SUPR sobre un deslizador (el cursor encima, sin editar): vuelve a su valor por defecto (0 en las expresiones)
    if (!editing && repeat == 0 && (key == SDLK_BACKSPACE || key == SDLK_DELETE) && PropHoverGroup && PropHoverRow >= 0 &&
        PropHoverRow < (int)PropHoverGroup->properties.size()) {
        PropertieBase* hp = PropHoverGroup->properties[(size_t)PropHoverRow];
        if (hp && hp->GetType() == PropertyType::Float && ((PropFloat*)hp)->slider && ((PropFloat*)hp)->value && !g_propFloatEditing) {
            PropFloat* pf = (PropFloat*)hp; pf->Set(pf->defaultValue); g_redraw = true; return;
        }
    }
    if (repeat == 0) {
        switch (key) {
            case W3dK_UP:
                button_up();
                break;
            case W3dK_DOWN:
                button_down();
                break;
            case W3dK_RETURN:
                EnterPropertieSelect();
                break;
            case W3dK_ESCAPE:
                Cancel();
                break;
        };
    }
    else {
        // Evento repetido por mantener apretada
        switch (key) {
            case W3dK_UP:
                button_up();
                break;
            case W3dK_DOWN:
                button_down();
                break;
        }
    }
}

// rect en pantalla del boton de la fila seleccionada (para abrir su desplegable
// alineado por teclado). Igual recorrido que CenterSelection + igual cuenta de
// sx que ClickIn (x + PosX + 2*borderGS) y sy = y + BarTop + PosY + offset.
static void ListRename(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g);
PropListMeshParts* Properties::ListKeyboard(int* yTopOut, GroupPropertie** group) {
    if (focusInTabs || selectIndex < 0 || selectIndex >= (int)GroupProperties.size()) return NULL;
    GroupPropertie* gsel = GroupProperties[selectIndex];
    if (!gsel->visible || !gsel->open || gsel->selectIndex < 0 || gsel->selectIndex >= (int)gsel->properties.size()) return NULL;
    PropertieBase* prop = gsel->properties[gsel->selectIndex];
    if (prop->GetType() != PropertyType::List) return NULL;
    PropListMeshParts* l = (PropListMeshParts*)prop;
    if (l->hidden || (l->ListCount() <= 0 && !(l->showEmpty && l->opAdd))) return NULL;
    // (la misma cuenta que ListIn: donde empieza la lista en pantalla)
    int yRow = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (int i = 0; i < (int)GroupProperties.size() && i <= selectIndex; i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        if (i == selectIndex) {
            yRow += borderGS + RowHeightGS + gapGS;
            for (int j = 0; j < gsel->selectIndex; j++) yRow += g->ResizeRow(g->properties[j]);
            break;
        }
        yRow += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    if (yTopOut) *yTopOut = yRow;
    if (group) *group = gsel;
    return l;
}
bool Properties::ListMenuKeyboard() {
    int yTop = 0; GroupPropertie* g = NULL;
    PropListMeshParts* l = ListKeyboard(&yTop, &g);
    if (!l || !(l->opDelete || l->opRename || l->opUpload || l->nExtras || l->opPaste || l->opAdd)) return false;
    int row = l->selectIndex;
    if (row < 0 || row >= l->ListCount()) row = 0;
    l->FitWindow();
    // el menu sale a la derecha de la fila elegida
    const int my = yTop + borderGS + (row - l->scrollRow) * (RowHeightGS + gapGS) + RowHeightGS / 2;
    const int mx = x + PosX + borderGS * 2 + l->RowsXOffset() + l->width;
    ListRowMenu(this, l, row, yTop, g, mx, my);
    return OpenMenu != NULL;
}
bool Properties::ListRenameKeyboard() {
    int yTop = 0; GroupPropertie* g = NULL;
    PropListMeshParts* l = ListKeyboard(&yTop, &g);
    if (!l || !l->opRename || l->ListCount() <= 0) return false;
    int row = l->selectIndex;
    if (row < 0 || row >= l->ListCount()) return false;
    editing = false; g->editing = false;   // (sale de la lista: el teclado va al nombre)
    l->editing = false;
    ListRename(this, l, row, yTop, g);
    return true;
}

bool Properties::MenuContextKeyboard(){
    if (focusInTabs || selectIndex < 0 || selectIndex >= (int)GroupProperties.size()) return false;
    if (ListMenuKeyboard()) return true;   // (una lista: el menu de la fila ELEGIDA, no el de la del medio de la caja)
    GroupPropertie* gsel = GroupProperties[selectIndex];
    if (!gsel->visible || !gsel->open || gsel->selectIndex < 0 || gsel->selectIndex >= (int)gsel->properties.size()) return false;
    // (la misma cuenta que SetRectRowSelected y PropInPoint)
    int yRow = borderGS + RowHeightGS + gapGS;
    for (int i = 0; i < (int)GroupProperties.size() && i <= selectIndex; i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        if (i == selectIndex) {
            yRow += borderGS + RowHeightGS + gapGS;
            for (int j = 0; j < gsel->selectIndex; j++) yRow += g->ResizeRow(g->properties[j]);
            break;
        }
        yRow += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    const int h = gsel->properties[gsel->selectIndex]->Resize(gsel->width);
    const int my = y + BarTopOffset() + PosY + yRow + (h > 0 ? h / 2 : 0);
    const int mx = x + width - width / 4;   // (la columna de los valores)
    return MenuContext(mx, my, mx, my);
}

void Properties::SetRectRowSelected(){
    if (selectIndex < 0 || selectIndex >= (int)GroupProperties.size()) return;
    GroupPropertie* gsel = GroupProperties[selectIndex];
    if (!gsel->open || gsel->selectIndex < 0 ||
        gsel->selectIndex >= (int)gsel->properties.size()) return;
    PropertieBase* prop = gsel->properties[gsel->selectIndex];
    // Button (desplegable alineado), ButtonRow (el "Add" de una fila abre su desplegable debajo) y Color (abrir el
    // picker con teclado) necesitan la posicion
    if (prop->GetType() != PropertyType::Button && prop->GetType() != PropertyType::Color &&
        prop->GetType() != PropertyType::ButtonRow) return;
    int yRow = borderGS + RowHeightGS + gapGS; // titulo
    for (int i = 0; i < (int)GroupProperties.size() && i <= selectIndex; i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        if (i == selectIndex) {
            yRow += borderGS + RowHeightGS + gapGS; // cabecera del grupo
            for (int j = 0; j < gsel->selectIndex; j++)
                yRow += g->ResizeRow(g->properties[j]);
            break;
        }
        yRow += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    int sxRow = x + PosX + borderGS + borderGS;
    int syRow = y + BarTopOffset() + PosY + yRow;
    if (prop->GetType() == PropertyType::Button) {
        PropButton* pb = (PropButton*)prop;
        pb->button->sx = sxRow + pb->ColButton();
        pb->button->sy = syRow;
    } else if (prop->GetType() == PropertyType::ButtonRow) {
        // las celdas como en el click (ClickIn): partes iguales del ancho, en orden, solo las visibles
        PropButtonRow* row = (PropButtonRow*)prop;
        const int cw = row->CellWidth(gsel->width);
        int cx = sxRow;
        for (size_t b = 0; b < row->buttons.size(); b++) {
            if (!row->buttons[b]->visible) continue;
            row->buttons[b]->sx = cx; row->buttons[b]->sy = syRow;
            cx += cw + gapGS;
        }
    } else { // Color: guardo la posicion para abrir el ColorPicker desde EnterPropertieSelect
        gColorSelSx = sxRow; gColorSelSy = syRow;
    }
}

void Properties::EnterPropertieSelect(){
    LayoutPropertyArrowRelease();
    PropsActive = this; // este panel pasa a ser el activo
    // DOS OK SEGUIDOS sobre una lista (como el doble click): renombrar la fila elegida. El primero entra / sale de la
    // lista como siempre; el segundo, si llega enseguida, renombra
    {
        static unsigned int sLastMs = 0;
        static PropListMeshParts* sLastList = NULL;
        extern unsigned int w3dGetTicks();
        PropListMeshParts* l = ListKeyboard(NULL, NULL);
        const unsigned int now = w3dGetTicks();
        if (l && l == sLastList && now - sLastMs < 450 && l->opRename) {
            sLastList = NULL;
            if (ListRenameKeyboard()) return;
        }
        sLastList = l; sLastMs = now;
    }
    // keyframe enfocado por teclado: OK/Enter pone/saca el keyframe (no edita el valor)
    { PropertieBase* p = PropRowSelected(GroupProperties, selectIndex);
      if (p && p->AnimProp() >= 0 && g_kfFocusProp == (void*)p && W3dKeyframeToggle){
          W3dKeyframeToggle(p->AnimProp(), p->AnimComp());
          return;
      }
      // un boton CHICO de la fila con el foco (flechas): su accion, con el desplegable debajo de EL
      if (p && p->GetType() == PropertyType::Button && ((PropButton*)p)->focusKb != -1) {
          PropButton* pb = (PropButton*)p;
          SetRectRowSelected();
          const int x0 = pb->button->sx - pb->ColButton();   // el borde izquierdo del renglon
          if (pb->focusKb >= 0 && pb->focusKb < pb->nExtras && pb->extras[pb->focusKb]) {
              pb->extras[pb->focusKb]->sx = x0 + pb->ExtraX(pb->focusKb);
              pb->extras[pb->focusKb]->sy = pb->button->sy;
              pb->FireExtra(pb->focusKb);
          } else if (pb->focusKb == -2 && pb->prefix) {
              pb->prefix->sx = x0 + pb->colPrefix; pb->prefix->sy = pb->button->sy;
              if (pb->actionPrefix) pb->actionPrefix();
          }
          g_redraw = true;
          return;
      } }
    SetRectRowSelected(); // desplegable alineado al botón / pos de la fila (nav por teclado)
    editing = GroupProperties[selectIndex]->EnterPropertieSelect();
    ViewPortClickDown = editing;
    // OK/Enter sobre un COLOR: abrir el ColorPicker (igual que el click del mouse) -> sin esto el
    // selector de color SOLO se podia abrir con el mouse. El picker es modal: se lleva el teclado.
    GroupPropertie* g = GroupProperties[selectIndex];
    if (g->selectIndex >= 0 && g->selectIndex < (int)g->properties.size() &&
        g->properties[g->selectIndex]->GetType() == PropertyType::Color) {
        PropColor* pc = (PropColor*)g->properties[g->selectIndex];
        if (pc->value) {
            for (int q = 0; q < 4; q++) pc->originalValue[q] = pc->value[q]; // para Cancel
            pc->editing = true;
            if (!colorPicker) colorPicker = new ColorPicker();
            colorPicker->Open(pc->value, gColorSelSx, gColorSelSy);
            colorPicker->onCommit = pc->onCommit;
            colorPicker->onLiveColor = pc->onLiveColor;
            // pestania "Pal" del picker: solo con contexto (los campos pal* del
            // elemento; los colores de material no la tienen)
            if (pc->palRef && pc->palObj)
                colorPicker->SetPalette(pc->palRef, pc->palObj, ActionPickerPalChange);
            gOpenColor = pc;
            editing = true; ViewPortClickDown = true;
        }
    }
    // OK/Enter sobre un FLOAT: abrir la edicion por TEXTO (tipear el numero exacto + Enter). En el Nokia las teclas
    // 0-9 escriben y '*' es el punto. Mas rapido y preciso que ajustar con flechas. (El input llega por g_activeTextField.)
    if (g->selectIndex >= 0 && g->selectIndex < (int)g->properties.size() &&
        g->properties[g->selectIndex]->GetType() == PropertyType::Float) {
        PropFloat* pf = (PropFloat*)g->properties[g->selectIndex];
        // la foto del Ctrl+Z de material, como el click (el panel la commitea al terminar la edicion por texto)
        if (pf->value && (g == propMaterial || g == propBakedCard)) UndoMaterialModStart(g == propBakedCard ? BakedForEdit() : ActiveMaterialUI());
        if (pf->value) { pf->StartEditText(); editing = true; ViewPortClickDown = true; }
    }
}

void Properties::Cancel(){
    LayoutPropertyArrowRelease();
    PropsActive = this; // este panel pasa a ser el activo
    editing = GroupProperties[selectIndex]->Cancel();
    ViewPortClickDown = editing;
};

void Properties::SetOpenGroup(bool open){
    GroupProperties[selectIndex]->open = open;
    if (!open){
        GroupProperties[selectIndex]->selectIndex = -1;
    }
    Resize(width, height);
}

// centra la opcion seleccionada en el viewport (con topes arriba/abajo)
void Properties::CenterSelection(){
    // y de la fila seleccionada (sin PosY): mismo recorrido que ClickIn,
    // con las alturas reales de cada fila (Resize)
    int yRow = borderGS + RowHeightGS + gapGS; // titulo
    for (int i = 0; i < (int)GroupProperties.size() && i <= selectIndex; i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        if (i == selectIndex) {
            if (g->open && g->selectIndex >= 0) {
                yRow += borderGS + RowHeightGS + gapGS; // cabecera
                for (int j = 0; j < (int)g->properties.size() && j < g->selectIndex; j++) {
                    yRow += g->ResizeRow(g->properties[j]);
                }
            }
            break;
        }
        yRow += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    // centrado en el area VISIBLE (la de abajo de la barra de botones);
    // los topes hacen que en los extremos quede pegado arriba/abajo
    PosY = -(yRow - (height - BarTopOffset()) / 2);
    if (PosY > 0) PosY = 0;
    if (PosY < MaxPosY) PosY = MaxPosY;
}

bool NumEditTabInPanel(bool backwards) {
    Properties* panel = PropsActive;
    PropFloat* current = g_propFloatEditing;
    if (!panel || !current || g_activeTextField != &current->field ||
        PropRowSelected(panel->GroupProperties, panel->selectIndex) != current) return false;

    std::vector<GroupPropertie*>& groups = panel->GroupProperties;
    GroupPropertie* origin = groups[panel->selectIndex];
    const int oldRow = origin->selectIndex;
    const bool material = origin == panel->propMaterial || origin == panel->propBakedCard;
    origin->editing = panel->editing = false;
    NumEditCommit();
    if (material) UndoMaterialModCommit();
    ViewPortClickDown = false;
    if (PropsActive != panel) return true;

    panel->Resize(panel->width, panel->height);
    const std::vector<GroupPropertie*>::iterator owner = std::find(groups.begin(), groups.end(), origin);
    if (owner == groups.end()) return true;
    const int step = backwards ? -1 : 1;
    for (int gi = (int)(owner - groups.begin()); gi >= 0 && gi < (int)groups.size(); gi += step) {
        GroupPropertie* group = groups[gi];
        if (!group->visible || !group->open) continue;
        const int count = (int)group->properties.size();
        int ri = backwards ? count - 1 : 0;
        if (group == origin) {
            const std::vector<PropertieBase*>::iterator row =
                std::find(group->properties.begin(), group->properties.end(), current);
            ri = row == group->properties.end() ? oldRow - (backwards ? 1 : 0)
                                                : (int)(row - group->properties.begin()) + step;
            if (backwards && ri >= count) ri = count - 1;
        }
        for (; ri >= 0 && ri < count; ri += step) {
            PropertieBase* row = group->properties[ri];
            if (row->GetType() != PropertyType::Float || !row->Selectable()) continue;
            panel->ClearSelectionGroups();
            panel->focusInTabs = false;
            panel->selectIndex = gi;
            group->selectIndex = ri;
            g_kfFocusProp = 0;
            panel->CenterSelection();
            if (group == panel->propMaterial || group == panel->propBakedCard) UndoMaterialModStart(group == panel->propBakedCard ? BakedForEdit() : ActiveMaterialUI());
            static_cast<PropFloat*>(row)->StartEditText();
            group->editing = panel->editing = true;
            return true;
        }
    }
    return true;
}

// al cambiar de fila con el teclado, el foco de la que se deja vuelve a su boton grande
static void KbReleaseFocusRowOf(std::vector<GroupPropertie*>& groups, int sel) {
    PropertieBase* p = PropRowSelected(groups, sel);
    if (p && p->GetType() == PropertyType::Button) ((PropButton*)p)->focusKb = -1;
}

void Properties::button_up(){
    LayoutPropertyArrowRelease();
    PropsActive = this; // este panel pasa a ser el activo
    if (focusInTabs){ // en las pestañas: ARRIBA hace wrap a la ultima propiedad (simetrico a bajar desde la ultima)
        focusInTabs = false;
        EnterLastGroupVisible();
        return;
    }
    if (!editing){
        g_kfFocusProp = 0;                   // al moverse de fila, el foco del keyframe se suelta
        KbReleaseFocusRowOf(GroupProperties, selectIndex);
        PrevSelect();                       // en el tope setea focusInTabs
        if (!focusInTabs) CenterSelection();
    }
    else {
        GroupProperties[selectIndex]->button_up();
    }
}

void Properties::button_down(){
    LayoutPropertyArrowRelease();
    PropsActive = this; // este panel pasa a ser el activo
    if (focusInTabs){ // bajar = entrar a las propiedades de la pestaña
        focusInTabs = false;
        EnterFirstGroupVisible(); // al 1er grupo VISIBLE (no a uno oculto)
        return;
    }
    if (!editing){
        g_kfFocusProp = 0;                   // al moverse de fila, el foco del keyframe se suelta
        KbReleaseFocusRowOf(GroupProperties, selectIndex);
        NextSelect();
        CenterSelection();
    }
    else {
        GroupProperties[selectIndex]->button_down();
    }
}

void Properties::NextSelect(){
    if (GroupProperties[selectIndex]->NextSelect()){
        // saltar grupos INVISIBLES (una camara no tiene mesh parts:
        // se "navegaban" opciones que no existian)
        for (size_t v = 0; v < GroupProperties.size(); v++){
            selectIndex++;
            if (selectIndex >= static_cast<int>(GroupProperties.size())){
                selectIndex = 0;
            }
            if (GroupProperties[selectIndex]->visible) break;
        }
        GroupProperties[selectIndex]->selectIndex = -1;
    }
}

void Properties::PrevSelect(){
    if (GroupProperties[selectIndex]->PrevSelect()){
        // TOPE: si es el primer grupo VISIBLE de la pestaña (no necesariamente
        // el indice 0: en Materiales el visible es otro), salir a las PESTAÑAS.
        bool hasVisiblePrev = false;
        for (int i = 0; i < selectIndex; i++)
            if (GroupProperties[i]->visible){ hasVisiblePrev = true; break; }
        if (!hasVisiblePrev){ ClearSelectionGroups(); focusInTabs = true; return; }
        // saltar grupos INVISIBLES (idem NextSelect)
        for (size_t v = 0; v < GroupProperties.size(); v++){
            selectIndex--;
            if (selectIndex < 0){
                selectIndex = static_cast<int>(GroupProperties.size()) - 1;
            }
            if (GroupProperties[selectIndex]->visible) break;
        }

        if (GroupProperties[selectIndex]->open){
            GroupProperties[selectIndex]->selectLastIndexProperty();
        }
        else {
            GroupProperties[selectIndex]->selectIndex = -1;
        }
    }
}

void Properties::event_key_up(int key){
    if (key == W3dK_LEFT || key == W3dK_RIGHT) LayoutPropertyArrowRelease(key == W3dK_LEFT ? -1 : +1);
}

// devuelve el mini-listado (PropListMeshParts) cuyo BOX cae bajo la coordenada 'py' (o NULL). Mismo recorrido de
// filas que ClickIn/PropFloatInValueBox. Lo usa el scroll TACTIL para saber si el dedo empezo sobre una lista.
PropListMeshParts* Properties::ListUnderY(int py) {
    if (!ActiveObj && !TabGlobal()) return NULL;
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        int hHeader = borderGS + RowHeightGS + gapGS;
        if (py >= yCursor && py < yCursor + hHeader) return NULL; // cabecera del grupo
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                int hRow = g->ResizeRow(prop);
                if (hRow > 0 && prop->GetType() == PropertyType::List &&
                    py >= yRow && py < yRow + hRow)
                    return (PropListMeshParts*)prop;
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return NULL;
}

void Properties::ClickIn(int mx, int my) {
    LayoutPropertyArrowRelease();
    PropsActive = this; // este panel pasa a ser el activo
    if (PropsRoutineGrabbing()) { PropsRoutineGrabEnd(true); g_redraw = true; return; }   // (un paso agarrado: queda ahi)
    g_activeTextField = NULL; // cualquier click des-enfoca; abajo se re-enfoca si es texto
    (void)mx; // el arrastre usa el delta global 'dx', no la X del click
    if (editing) {
        // un click mientras se edita ACEPTA el cambio
        EnterPropertieSelect();
        return;
    }
    if (!ActiveObj && !TabGlobal()) return; // sin objeto no hay filas (salvo pestania Render, global)
    // mismo recorrido que el render: el titulo avanza RowHeightGS+gapGS
    // (no marginGS) y cada fila mide lo que devuelve su Resize (PropGap es
    // gapGS, checkbox sin valor es 0): antes el mapeo quedaba corrido y el
    // click en "Vertex Color" tocaba "Transparent"
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        int hHeader = borderGS + RowHeightGS + gapGS;
        if (my >= yCursor && my < yCursor + hHeader) {
            // -1 = "cabecera ACTIVA" (se pinta accent): los otros grupos
            // van a -2 o quedaban todos verdes al plegar/desplegar
            for (size_t k = 0; k < GroupProperties.size(); k++)
                GroupProperties[k]->selectIndex = -2;
            selectIndex = (int)i;
            g->selectIndex = -1; // el cursor queda en esta cabecera
            g->open = !g->open; // plegar/desplegar el grupo
            Resize(width, height);
            return;
        }
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                int hRow = g->ResizeRow(prop); // = alto del render
                if (hRow > 0 && prop->GetType() != PropertyType::Gap &&
                    prop->Selectable() &&
                    my >= yRow && my < yRow + hRow) {
                    for (size_t k = 0; k < GroupProperties.size(); k++)
                        GroupProperties[k]->selectIndex = -2; // -1 = cabecera
                    selectIndex = (int)i;
                    g->selectIndex = (int)j;
                    if (TextureCurveRow(*this, prop)) {
                        if (TextureCurveStart(*this, mx, my, g_uiTapInProgress)) ViewPortClickDown = true;
                        return;
                    }
                    if (TextureRampRow(*this, prop)) {
                        if (TextureRampStart(*this, mx, g_uiTapInProgress) && !g_uiTapInProgress)
                            ViewPortClickDown = true;
                        return;
                    }
                    // Ctrl+Z de MODIFICACION de material: si se toca un checkbox o el shininess de la tarjeta
                    // Material, snapshotear el material ANTES (se commitea al soltar el mouse, en Render).
                    if (g == propBakedCard && BakedForEdit() && (prop->GetType()==PropertyType::Bool || prop->GetType()==PropertyType::Float))
                        UndoMaterialModStart(prop==propBakedMaterial ? AssignedMaterialUI() : BakedForEdit());
                    if (g == propMaterial && (prop->GetType() == PropertyType::Bool || prop->GetType() == PropertyType::Float))
                        UndoMaterialModStart(ActiveMaterialUI());
                    if (prop->GetType() == PropertyType::Bool) {
                        // BOTON de keyframe a la DERECHA de todo (antes que el toggle del
                        // checkbox, sino tocar el keyframe togglaba la casilla): ultima columna
                        PropBool* pb = (PropBool*)prop;
                        if (pb->animProp >= 0 && W3dKeyframeToggle && g->keyBtnCol > 0) {
                            int xRight = x + PosX + borderGS * 2 + g->width - bordersGS;
                            if (mx >= xRight - g->keyBtnCol && mx < xRight) {
                                W3dKeyframeToggle(pb->animProp, pb->animComp);
                                return;
                            }
                        }
                        prop->EditPropertie(); // checkbox: toggle directo (+ su onChange: los de material re-Rebindean)
                    }
                    else if (prop->GetType() == PropertyType::Color) {
                        PropColor* pc = (PropColor*)prop;
                        // BOTON de keyframe a la DERECHA de todo (como el checkbox): antes que el selector de color
                        if (pc->animProp >= 0 && W3dKeyframeToggle && g->keyBtnCol > 0) {
                            int xRight = x + PosX + borderGS * 2 + g->width - bordersGS;
                            if (mx >= xRight - g->keyBtnCol && mx < xRight) {
                                W3dKeyframeToggle(pc->animProp, pc->animComp);
                                return;
                            }
                        }
                        // fila de PALETA: [nombre editable][swatch][boton X], cada zona lo suyo
                        int pidx = pc->PaletteIdx();
                        if (pidx >= 0) {
                            int cw = RowHeightGS + GlobalScale * 2;
                            int xBtn = x + PosX + borderGS * 2 + g->width - bordersGS - cw;
                            int xSw  = xBtn - cw - gapGS;
                            if (mx >= xBtn) {           // el boton X: borra el color
                                // INVARIANTE 2: se borra el MISMO indice en
                                // TODAS las paletas del proyecto y se corrigen
                                // TODAS las referencias (W3dPaletteDeleteColor)
                                W3dPaletteDeleteColor(pidx);
                                target = NULL;   // re-bind: la tarjeta se reconstruye
                                g_redraw = true;
                                return;
                            }
                            if (mx < xSw) {             // el nombre: se edita inline (como Name)
                                PropColorPal* pp = (PropColorPal*)pc;
                                if (pp->palName) pp->field.SetText(*pp->palName);
                                TextFieldFocus(&pp->field);   // (Esc vuelve al nombre de antes)
                                if (g_uiTapInProgress) KeyboardTextOpen();
                                g_redraw = true;
                                return;
                            }
                        }
                        if (pc->value) {
                            // selector de color (popup); la fila queda
                            // con BORDE VERDE mientras se edita
                            if (!colorPicker) colorPicker = new ColorPicker();
                            // abrir CERCA del click (con el cursor DENTRO del popup, arriba-izq): antes se abria pegado
                            // al borde IZQUIERDO del panel, lejos del mouse -> al acercarse "salia del area" y se cerraba.
                            colorPicker->Open(pc->value, mx - GlobalScale * 10, my - GlobalScale * 6);
                            colorPicker->onCommit = pc->onCommit;
                            colorPicker->onLiveColor = pc->onLiveColor;
                            // pestania "Pal": solo campos con contexto de paleta
                            if (pc->palRef && pc->palObj)
                                colorPicker->SetPalette(pc->palRef, pc->palObj, ActionPickerPalChange);
                            pc->editing = true;
                            gOpenColor = pc;
                        }
                    }
                    else if (prop->GetType() == PropertyType::Button) {
                        // rect absoluto (los desplegables abren debajo). Con label el boton
                        // vive en la COLUMNA DE VALORES: sin el corrimiento el menu abria
                        // enganchado al borde izquierdo de la fila, no al del boton.
                        PropButton* pb = (PropButton*)prop;
                        // ROMBO de keyframe a la derecha (boton animable, ej: la camara activa): antes que la accion
                        if (pb->AnimProp() >= 0 && W3dKeyframeToggle && g->keyBtnCol > 0) {
                            int xRight = x + PosX + borderGS * 2 + g->width - bordersGS;
                            if (mx >= xRight - g->keyBtnCol && mx < xRight) {
                                W3dKeyframeToggle(pb->AnimProp(), pb->AnimComp());
                                return;
                            }
                        }
                        pb->button->sx = x + PosX + borderGS + borderGS + pb->ColButton();
                        pb->button->sy = yRow;
                        // los botones CHICOS (los de un mapa del material): entre el nombre y el boton grande
                        if (pb->withLabel && (pb->nExtras > 0 || pb->prefix)) {
                            const int lx = mx - (x + PosX + borderGS + borderGS);
                            const int e = pb->ExtraInX(lx);
                            if (e >= 0) {
                                pb->extras[e]->sx = x + PosX + borderGS + borderGS + pb->ExtraX(e);
                                pb->extras[e]->sy = yRow;
                                pb->FireExtra(e);
                                return;
                            }
                            if (pb->prefix && pb->prefix->visible && lx >= pb->colPrefix && lx < pb->colPrefix + pb->prefix->width) {
                                pb->prefix->sx = x + PosX + borderGS + borderGS + pb->colPrefix;
                                pb->prefix->sy = yRow;
                                if (pb->actionPrefix) pb->actionPrefix();
                                return;
                            }
                            if (lx < pb->colPrefix || lx >= pb->colExtras) return;   // (el nombre y el hueco no hacen nada)
                            // el NUMERO de un mapa (rugosidad, metalico, alfa): se arrastra (o un click lo deja escribir)
                            Material* mm = ActiveMaterialUI();
                            for (int k = W3D_MAP_ROUGHNESS; k < W3D_MAPS && mm; k++) {
                                if (pb != propMap[k] || mm->mapWithTexture[k] || !MaterialEditableUI(mm)) continue;
                                PropsActive = this;
                                // el DEDO: el toque se ejecuta al soltar, asi que no hay arrastre que armar (el arrastre del
                                // dedo es el deslizador tactil, TouchSliderBuild): un toque es escribirlo con el teclado
                                { extern bool g_uiTapInProgress; if (g_uiTapInProgress) { MapNumEdit(k); return; } }
                                gMapDragK = k; gMapDragMat = mm; gMapDragMoved = false; gMapDragMx = mx;
                                gMapDragX0 = pb->button->sx; gMapDragW = pb->button->width;
                                return;
                            }
                        }
                        prop->EditPropertie(); // accion del boton
                    }
                    else if (prop->GetType() == PropertyType::ButtonRow) {
                        PropButtonRow* row = static_cast<PropButtonRow*>(prop);
                        const int left = x + PosX + 2 * borderGS;
                        int cellStart;
                        const int cell = row->CellAtX(mx - left, g->width, &cellStart);
                        if (cell >= 0) {
                            // Los desplegables se anclan al botón que los abre.
                            row->buttons[cell]->sx = left + cellStart;
                            row->buttons[cell]->sy = yRow;
                            row->Fire(cell);
                        }
                    }
                    else if (prop->GetType() == PropertyType::List) {
                        PropListMeshParts* list = (PropListMeshParts*)prop;
                        const int rowX = x + PosX + borderGS * 2 + list->RowsXOffset();
                        if (list->buttonsSide && (list->sideButtonsLeft ? mx < rowX : mx >= rowX + list->width)) {
                            PropListMeshParts* lb = NULL;
                            const int k = ButtonListSideIn(this, mx, my, &lb);
                            const int sel = list->selectIndex;
                            if (k >= 0 && lb == list && list->SideEnabled(k)) {
                                if (k == 0 && list->opUpload) list->opUpload();
                                else if (k == 1 && list->opLower) list->opLower();
                                else if (k == 2) ListRowMenu(this, list, sel, yRow, g, mx, my);
                                else if (k == 3 && list->opChange) list->opChange();
                                else if (k == 3 && list->opAdd) list->opAdd();
                                else if (k == 4 && list->opDelete) list->opDelete();
                                g->ResizeRow(list);
                                list->FitWindow();
                                PropertiesLayoutDirty = true; g_redraw = true;
                            }
                            return;
                        }
                        if (my >= yRow + hRow - gapGS - borderGS - PropListMeshParts::Handle()) {
                            // agarre del BORDE INFERIOR: arrastrar cambia
                            // el alto de la lista (1..10 filas)
                            gListResize = true;
                            gListResizeList = list;
                            gListResizeY0 = my;
                            gRowList0 = list->RowHeightPx();   // (desde el alto que se ve, en pixeles)
                            list->handleState = 2;
                            return;
                        }
                        // LA BARRITA DE SCROLL de la lista: el agarre salta a donde se apreto y queda agarrado
                        { int top = 0; PropListMeshParts* ls = ListSbIn(this, mx, my, &top);
                          if (ls == list) {
                              int grab = 0, pos = 0;
                              list->ScrollGeo(NULL, &grab, &pos);
                              gListSbDrag = list; gListSbTop = top; list->sbState = 2;
                              if (my >= top + pos && my < top + pos + grab)
                                  gListSbTop += my - (top + pos + grab / 2);
                              else list->ScrollFromY(my - top);
                              // El tap tactil se ejecuta al soltar: no queda un scrollbar agarrado sin dedo.
                              if (g_uiTapInProgress) { list->sbState = 0; gListSbDrag = NULL; }
                              ViewPortClickDown = !g_uiTapInProgress; g_redraw = true; return;
                          } }
                        // item clickeado (la ventana arranca en scrollRow)
                        int item = list->scrollRow +
                                   (my - yRow - borderGS) / (RowHeightGS + gapGS);
                        int n = list->ListCount(); // parts / uv maps / colors segun el modo
                        if (item >= n || item >= list->scrollRow + list->RowsHeight()) item = -1;   // (un renglon en blanco: nada)
                        // los PASOS de una rutina: el checkbox de la derecha prende/apaga el paso sin elegirlo; en el
                        // resto de la fila se elige y, arrastrando, se mueve (en vez del drag-scroll de la lista)
                        if (list->mode == 14 && item >= 0 && item < n) {
                            if (mx >= x + PosX + g->width - CheckboxSide() - gapGS * 6 && PropsRoutineClickValue(item)) return;
                            list->ListSelect(item);
                            list->FitWindow();
                            gStepDrag = list; gStepFrom = item; gStepY0 = my;
                            gStepLimit = yRow + borderGS; gStepMoved = false;
                            return;
                        }
                        // SCRIPTS: el click en el OJO (a la derecha) prende/apaga el script sin elegirlo
                        if (list->mode == 12 && item >= 0 && item < n &&
                            mx >= x + PosX + g->width - (int)IconSizeGS - gapGS * 6 && ScriptToggleEye(item)) {
                            return;
                        }
                        // MIX: el click en la columna del OJO (a la derecha) oculta/muestra la capa sin elegirla
                        if (list->mode == 13 && item >= 0 && item < n &&
                            mx >= x + PosX + g->width - (int)IconSizeGS - gapGS * 6 && MixToggleEye(item)) {
                            return;
                        }
                        if (item >= 0 && n > 0) {
                            if (list->mode == 6) list->SelectBoneRows(item, g_boneMulti || LCtrlPressed, LShiftPressed);
                            else list->ListSelect(item); // setea el activo + re-bind/re-bake
                            list->FitWindow();
                        }
                        // DOBLE CLICK en la fila (dos clicks seguidos ahi, aunque el primero haya sido el que la eligio):
                        // renombrarla. Va aca y no por el doble click de la ventana: ese pedia un click de mas
                        if (item >= 0 && item < n && list->opRename && !g_uiTapInProgress) {
                            extern double W3dNowMs();
                            static PropListMeshParts* lastL = NULL; static int lastF = -1; static double lastMs = 0;
                            const double now = W3dNowMs();
                            const bool isDouble = (lastL == list && lastF == item && now - lastMs < 550.0);
                            lastL = list; lastF = item; lastMs = isDouble ? 0 : now;
                            if (isDouble) { ListRename(this, list, item, yRow, g); return; }
                        }
                        // con el MOUSE, arrastrar una fila la reordena (el dedo: mantener apretado, ListGrab)
                        if (item >= 0 && item < n && list->Reordenable() && !g_uiTapInProgress) {
                            gRowDrag = list; gRowFrom = item; gRowY0 = my; gLastRowY = my;
                            gRowLimit = yRow + borderGS; gRowMoved = false; gRowFinger = false;
                            return;
                        }
                        // armar el drag-scroll tactil de ESTA lista (si se arrastra vertical, scrollea la lista)
                        gListScrollList = list;
                        gListScrollY0 = my;
                        gListScroll0 = list->scrollRow;
                    }
                    else if (prop->GetType() == PropertyType::Float) {
                        // arma el POSIBLE arrastre del valor: si el mouse se mueve arrastra; si no, al soltar abre
                        // la edicion por texto (mouse_button_up). Las flechas del teclado siguen andando igual.
                        PropFloat* pf = (PropFloat*)prop;
                        // BOTON de keyframe: ultima columna a la DERECHA (g->keyBtnCol de ancho)
                        if (pf->animProp >= 0 && W3dKeyframeToggle && g->keyBtnCol > 0) {
                            int xRight = x + PosX + borderGS * 2 + g->width - bordersGS;
                            if (mx >= xRight - g->keyBtnCol && mx < xRight) {
                                W3dKeyframeToggle(pf->animProp, pf->animComp);
                                return;
                            }
                        }
#ifndef W3D_SYMBIAN
                        // TAP TACTIL (el arrastre ya lo maneja el slider aparte): edicion inline + el TECLADO
                        // NUMERICO de Whisk3D (popup abajo). Con mouse (PC) y en Symbian sigue el camino clasico.
                        if (pf->value && g_uiTapInProgress) {
                            pf->StartEditText(); editing = true; ViewPortClickDown = true;
                            KeyboardNumberOpen();
                            return;
                        }
#endif
                        if (pf->value) {
                            gFloatDrag = pf; gFloatDragMoved = false; gFloatDragAccum = 0.0f;
                            gFloatDragFirstMotion = true; gFloatDragClickX = mx;
                            gCurveDragUndo = false;
                        }
                    }
                    else if (prop->GetType() == PropertyType::Text) {
                        PropText* pt = static_cast<PropText*>(prop);
                        const int right = x + PosX + borderGS * 2 + g->width - bordersGS;
                        if (pt->AnimProp() >= 0 && W3dKeyframeToggle && mx >= right - g->keyBtnCol && mx < right) {
                            W3dKeyframeToggle(pt->AnimProp(), pt->AnimComp()); return;
                        }
                        if (pt->onClick) { pt->onClick(); return; } // campo "Path": al clickear abre el explorador (no se edita)
                        // el campo "Name" se sincroniza con ActiveObj->name solo cuando NO esta enfocado (ver
                        // SyncObjectName). Si se clickea el mismo frame en que se reconstruyo el panel, el
                        // campo todavia esta vacio -> lo poblamos ACA (al empezar a editar) con el nombre actual.
                        if (pt == propNameObj && ActiveObj) pt->field.SetText(ActiveObj->name);
                        prop->EditPropertie(); // ENFOCA la caja: el texto entra por SDL_TEXTINPUT
                        if (g_uiTapInProgress) KeyboardTextOpen(); // TAP TACTIL: el teclado en pantalla (Ajustes elige cual)
                    }
                    return;
                }
                yRow += hRow;
            }
        }
        // paso al proximo grupo: igual que el net-translate del render
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
}

// campo numerico EN ARRASTRE TACTIL (slider), independiente del gFloatDrag del mouse. Asi el gesto tactil no
// se pisa con el flujo de mouse (era la causa de que el scroll se rompiera al quedar gFloatDrag colgado).

// PropFloat cuyo VALUE BOX (columna de valores) esta bajo (mx,my), o NULL. Mismo recorrido de filas que ClickIn.
PropFloat* Properties::PropFloatInValueBox(int mx, int my){
    if ((!ActiveObj && !TabGlobal()) || !Contains(mx, my)) return NULL;
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        int hHeader = borderGS + RowHeightGS + gapGS;
        if (my >= yCursor && my < yCursor + hHeader) return NULL;  // cabecera del grupo
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                int hRow = g->ResizeRow(prop);
                if (hRow > 0 && prop->GetType() != PropertyType::Gap &&
                    prop->Selectable() && my >= yRow && my < yRow + hRow) {
                    if (prop->GetType() != PropertyType::Float) return NULL;
                    // borde izq de la columna de valores DE ESTE grupo (el global PropColLabel queda con
                    // el valor del ultimo grupo renderizado -> el hit-test salia corrido en los demas)
                    // (con el nombre a la izquierda -la tarjeta Material- la caja del numero arranca en su leftCol)
                    int colValue = x + PosX + borderGS + borderGS + ((PropFloat*)prop)->ValueCol(g->colLabel);
                    return (mx >= colValue) ? (PropFloat*)prop : NULL; // en el label -> no es el campo
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return NULL;
}

bool Properties::PointInFieldNumeric(int mx, int my){
    return PropFloatInValueBox(mx, my) != NULL || MapNumberIn(mx, my) >= 0 ||
           (TextureRampRow(*this, PropInPoint(mx, my)) && TextureRampTouchHandle(*this, mx));
}
// el NUMERO de un mapa del material (rugosidad, metalico, alfa: sin textura) bajo (mx,my): su k, o -1. Lo mismo que
// mira ClickIn (la zona del boton grande, entre el nombre y los botones chicos)
int Properties::MapNumberIn(int mx, int my){
    PropertieBase* p = PropInPoint(mx, my);
    Material* mm = ActiveMaterialUI();
    if (!p || !mm || !MaterialEditableUI(mm) || p->GetType() != PropertyType::Button) return -1;
    PropButton* pb = (PropButton*)p;
    for (int k = W3D_MAP_ROUGHNESS; k < W3D_MAPS; k++) {
        if (pb != propMap[k] || mm->mapWithTexture[k]) continue;
        const int lx = mx - (x + PosX + borderGS + borderGS);
        return (lx >= pb->colPrefix && lx < pb->colExtras) ? k : -1;
    }
    return -1;
}

// la fila (de cualquier tipo) bajo (mx,my), o NULL (una cabecera, un hueco, afuera). Mismo recorrido de filas que ClickIn
PropertieBase* Properties::PropInPoint(int mx, int my, GroupPropertie** group){
    if ((!ActiveObj && !TabGlobal()) || !Contains(mx, my) || OnBar(mx, my)) return NULL;
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        int hHeader = borderGS + RowHeightGS + gapGS;
        if (my >= yCursor && my < yCursor + hHeader) return NULL;
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                int hRow = g->ResizeRow(prop);
                if (hRow > 0 && prop->GetType() != PropertyType::Gap && prop->Selectable() &&
                    my >= yRow && my < yRow + hRow) {
                    if (group) *group = g;
                    return prop;
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return NULL;
}

bool Properties::ScrollTextAt(int mx, int my, int dx) {
    GroupPropertie* group = NULL;
    PropertieBase* prop = PropInPoint(mx, my, &group);
    if (!prop || prop->GetType() != PropertyType::Text) return false;
    const int left = x + PosX + 2 * borderGS + group->colLabel;
    const int width = group->width - group->colLabel - group->keyBtnCol - 2 * bordersGS;
    if (mx < left || mx >= left + width) return false;
    return ScrollTextField(static_cast<PropText*>(prop)->field, -dx, width);
}

// ============================================================================
//  EL MENU CONTEXTUAL DE UNA PROPIEDAD: mantener apretado (tactil, controls.cpp) o click derecho (mouse) sobre una
//  fila de VALOR (numero, casilla o color):
//      Restablecer (el valor de fabrica, si se sabe) / Copiar / Pegar
//      ---- (si es animable: tiene el rombo de keyframe)
//      Insertar keyframe / Borrar todos los keyframes / Copiar keyframe / Pegar keyframe
//  Los keyframes son los del OBJETO ACTIVO en el FRAME ACTUAL (como el rombo); un color son sus 3 curvas juntas.
// ============================================================================
enum { PCTX_RESET = 1, PCTX_COPY, PCTX_PASTE, PCTX_KEY_INSERT, PCTX_KEY_DELETE, PCTX_KEY_COPY, PCTX_KEY_PASTE,
       PCTX_UPDATE_TEX, PCTX_A_SELECTION };
static PropertieBase* gCtxProp = NULL;   // la fila del menu abierto
static Texture* gCtxTex = NULL;          // la TEXTURA de la fila (base, mapa, normal map, capa): "Reload Texture"
// la fila de un MAPA del material: el numero (rugosidad, metalico, alfa) o el color (emision; el color base, en la fila
// de la textura). -1 = una fila comun
static int gCtxMap = -1;
static Material* gCtxMat = NULL;
static float* CtxMapValue(){
    if (gCtxMap < 0 || !gCtxMat) return NULL;
    if (gCtxMap == W3D_MAP_BASE) return gCtxMat->diffuse;
    if (gCtxMap == W3D_MAP_EMISSION) return gCtxMat->emission;
    return MapValue(gCtxMat, gCtxMap);
}
static bool CtxMapIsColor(){ return gCtxMap == W3D_MAP_BASE || gCtxMap == W3D_MAP_EMISSION; }
// el de fabrica de un mapa (los del constructor de Material)
static bool CtxMapDefault(float* v){
    switch (gCtxMap) {
        case W3D_MAP_BASE:      v[0]  = v[1] = v[2] = 1.0f; return true;
        case W3D_MAP_EMISSION:   v[0] = v[1] = v[2] = 0.0f; return true;
        case W3D_MAP_ROUGHNESS: v[0]  = 0.5f; return true;
        case W3D_MAP_METALLIC:  v[0]  = 0.0f; return true;
        case W3D_MAP_ALPHA:      v[0] = 1.0f; return true;
        case W3D_MAP_TRANSMISSION: v[0] = 0.0f; return true;
        case W3D_MAP_IOR:        v[0] = 1.0f; return true;
    }
    return false;
}
// pone el numero / el color (solo RGB: el alfa del color base es la fila Alfa) en el mapa, con Ctrl+Z
static void CtxMapAssign(const float* v){
    float* d = CtxMapValue();
    if (!d) return;
    UndoMaterialModStart(gCtxMat);
    if (CtxMapIsColor()) { d[0] = v[0]; d[1] = v[1]; d[2] = v[2]; }
    else { float lo, hi; MapRange(gCtxMap, lo, hi); float n = v[0]; if (n < lo) n = lo; if (n > hi) n = hi; *d = n; }
    if (gCtxMap == W3D_MAP_ALPHA) TransparentFromAlpha(gCtxMat);
    if (gCtxMap == W3D_MAP_TRANSMISSION) TransmissionGlass(gCtxMat);
    UndoMaterialModCommit();
    RTInvalidate();
    RebindMaterialMeshPart();
    PropertiesLayoutDirty = true; g_redraw = true;
}
static PopupMenu* gMenuPropCtx = NULL;
// el PORTAPAPELES de valores: el tipo de la fila (Float / Bool / Color) y hasta 4 numeros. Un numero va ademas como
// texto al portapapeles del sistema: se puede pegar en otra app, o pegar aca uno copiado de otra app
static int gCarrierType = -1;
static float gCarrierVal[4];
// el de KEYFRAMES: las claves del canal en el frame (1, o 3 en un color)
static std::vector<keyFrame> gCarrierKeys;

// el valor de FABRICA, si se sabe: el transform (0 / 0 / 1) y visible / renderizable (si). El resto no lo guarda nadie
static bool PropDefault(PropertieBase* p, float& v){
    const int ap = p->AnimProp();
    if (ActiveObj && p->onBeforeChange == BeforeRotationProperty &&
        static_cast<PropFloat*>(p)->value == &ActiveObj->rotQuat.w) { v = 1.0f; return true; }
    if (ap == AnimPosition || ap == AnimRotation) { v = 0.0f; return true; }
    if (ap == AnimScale) { v = 1.0f; return true; }
    if (ap == AnimVisible || ap == AnimRender) { v = 1.0f; return true; }
    return false;
}
static bool PropIsTransform(PropertieBase* p){
    const int ap = p->AnimProp();
    return ap == AnimPosition || ap == AnimRotation || ap == AnimScale;
}
// un numero del portapapeles del SISTEMA (copiado de otra app): "1,5" tambien vale
static bool SystemNumber(float& v){
    std::string t = w3dEngine::W3dClipboardGet();
    size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) return false;
    t = t.substr(a, b - a + 1);
    for (size_t i = 0; i < t.size(); i++) if (t[i] == ',') t[i] = '.';
    char* end = NULL;
    const double d = strtod(t.c_str(), &end);
    if (!end || *end != '\0' || end == t.c_str()) return false;
    v = (float)d;
    return true;
}
// pone 'v' en la fila como si se la editara (con su rango y su onChange), con Ctrl+Z si es del transform
static void PropAssign(PropertieBase* p, const float* v){
    const bool ownRotationUndo = p->onBeforeChange == BeforeRotationProperty;
    const bool tr = PropIsTransform(p) && !ownRotationUndo;
    if (tr) UndoTransformStart();
    if (p->GetType() == PropertyType::Float) {
        PropFloat* pf = (PropFloat*)p;
        if (pf->value) pf->Set(v[0]);
    } else if (p->GetType() == PropertyType::Bool) {
        PropBool* pb = (PropBool*)p;
        pb->Set(v[0] != 0.0f);
    } else if (p->GetType() == PropertyType::Color) {
        PropColor* pc = (PropColor*)p;
        if (pc->value) {
            float previous[4];
            memcpy(previous, pc->value, sizeof(previous));
            for (int i = 0; i < 4; i++) pc->value[i] = v[i];
            Light* light = ActiveLight();
            if (light && (pc->value == light->diffuse || pc->value == light->ambient || pc->value == light->specular))
                UndoCaptureColor(pc->value, previous);
            if (pc->onLiveColor) pc->onLiveColor(true);
        }
    }
    if (tr) UndoTransformConfirm();
    PropertiesLayoutDirty = true; g_redraw = true;
}
// ============================================================================
//  COPIAR A LOS SELECCIONADOS (el menu de una fila): el valor de la fila pasa a los OTROS objetos seleccionados, el mismo
//  campo en cada uno (tildar "Estatico" en veinte objetos de una vez, la misma escala, la misma posicion en Z). El valor
//  tiene que vivir ADENTRO del objeto activo (su posicion, su rotacion, su escala, las casillas de la pestania Objeto, lo
//  de su luz o su camara): lo de un material, de la escena o lo que el panel muestra de otro lado no se ofrece. Lo de la
//  clase de un tipo (una luz) solo va a los del MISMO tipo. Un Ctrl+Z para todos.
// ============================================================================
static size_t ObjectSize(Object* o) {
    switch (o->getType().v) {
        case ObjectType::mesh:     return sizeof(Mesh);
        case ObjectType::light:    return sizeof(Light);
        case ObjectType::camera:   return sizeof(Camera);
        case ObjectType::empty:    return sizeof(Empty);
        case ObjectType::armature: return sizeof(Armature);
        default: break;
    }
    return sizeof(Object);
}
// el campo de la fila: donde esta adentro del objeto activo y cuanto mide (false = no vive en el objeto)
static bool RowField(PropertieBase* p, size_t& off, size_t& size) {
    if (!p || !ActiveObj) return false;
    const char* ptr = NULL;
    if (p->GetType() == PropertyType::Float) { ptr = (const char*)((PropFloat*)p)->value; size = sizeof(float); }
    else if (p->GetType() == PropertyType::Bool) { ptr = (const char*)((PropBool*)p)->value; size = sizeof(bool); }
    else if (p->GetType() == PropertyType::Color) { ptr = (const char*)((PropColor*)p)->value; size = 4 * sizeof(float); }
    const char* base = (const char*)ActiveObj;
    if (!ptr || ptr < base) return false;
    off = (size_t)(ptr - base);
    return off + size <= ObjectSize(ActiveObj);
}
// los otros seleccionados que tienen ese campo
static void CopyDestinations(size_t off, size_t size, std::vector<Object*>& out) {
    out.clear();
    for (size_t i = 0; i < ObjSelects.size(); i++) {
        Object* o = ObjSelects[i];
        if (!o || o == ActiveObj) continue;
        if (off + size <= sizeof(Object) || o->getType() == ActiveObj->getType()) out.push_back(o);
    }
}
// la ROTACION se edita en sus displays (euler, quaternion, eje y angulo): despues de copiar, la puerta que corresponde
static void SyncRotOf(Object* o, size_t off) {
    const char* b = (const char*)o;
    const size_t e = (size_t)((const char*)&o->rotEuler - b), q = (size_t)((const char*)&o->rotQuat - b);
    const size_t ax = (size_t)((const char*)&o->rotAxis - b), an = (size_t)((const char*)&o->rotAngle - b);
    if (off >= e && off < e + sizeof(Vector3)) o->SetRotEuler(o->rotEuler);
    else if (off >= q && off < q + sizeof(Quaternion)) o->SetRot(o->rotQuat);
    else if ((off >= ax && off < ax + sizeof(Vector3)) || off == an) o->SetRotAxisAngle(o->rotAxis, o->rotAngle);
}
namespace {
struct UndoCopySel {
    std::vector<Object*> o; std::vector<unsigned> serial;
    size_t off, size;
    std::vector<unsigned char> other;   // lo que hay que poner al aplicar (antes / despues, se alternan)
};
}
static void UndoCopySelApply(void* d) {
    UndoCopySel* u = (UndoCopySel*)d;
    std::vector<unsigned char> now(u->other.size());
    for (size_t i = 0; i < u->o.size(); i++) {
        if (!W3dLiveObjectSerial(u->o[i], u->serial[i])) continue;
        char* dst = (char*)u->o[i] + u->off;
        memcpy(&now[i * u->size], dst, u->size);
        memcpy(dst, &u->other[i * u->size], u->size);
        SyncRotOf(u->o[i], u->off);
    }
    u->other.swap(now);
    g_redraw = true;
}
static void UndoCopySelFree(void* d) { delete (UndoCopySel*)d; }
static void CopyToSelection(PropertieBase* p) {
    size_t off = 0, size = 0;
    if (!RowField(p, off, size)) return;
    std::vector<Object*> ds;
    CopyDestinations(off, size, ds);
    if (ds.empty()) return;
    UndoCopySel* u = new UndoCopySel();
    u->off = off; u->size = size;
    u->other.resize(ds.size() * size);
    const char* src = (const char*)ActiveObj + off;
    for (size_t i = 0; i < ds.size(); i++) {
        char* dst = (char*)ds[i] + off;
        memcpy(&u->other[i * size], dst, size);   // (lo de antes: lo que vuelve con Ctrl+Z)
        memcpy(dst, src, size);
        SyncRotOf(ds[i], off);
        u->o.push_back(ds[i]); u->serial.push_back(ds[i]->serial);
    }
    UndoExternal f; f.apply = UndoCopySelApply; f.free = UndoCopySelFree;
    UndoPushExternal(f, u);
    char b[96]; snprintf(b, sizeof(b), T("Copied to %d selected object(s)"), (int)ds.size());
    Notify(b, false);
    RTInvalidate();
    g_redraw = true;
}

static void ActionPropCtx(int id){
    PropertieBase* p = gCtxProp;
    // los KEYFRAMES de un canal de MATERIAL (su fila puede ser un mapa: va antes que el numero / color del mapa)
    if (p && W3dIsMatChannel(p->AnimProp()) &&
        (id == PCTX_KEY_INSERT || id == PCTX_KEY_DELETE || id == PCTX_KEY_COPY || id == PCTX_KEY_PASTE)) {
        Material* mm = ActiveMaterialUI();
        const int ap = p->AnimProp(), ac = p->AnimComp();
        switch (id) {
            case PCTX_KEY_INSERT: UndoKeyframesStart(); AnimMatChannelInsertKey(mm, ap, ac, CurrentFrame); UndoKeyframesConfirm(); break;
            case PCTX_KEY_DELETE: UndoKeyframesStart(); AnimMatChannelDeleteAll(mm, ap, ac); UndoKeyframesConfirm(); break;
            case PCTX_KEY_COPY:   if (AnimMatChannelCopyKey(mm, ap, ac, CurrentFrame, gCarrierKeys)) Notify(T("Copied"), false); break;
            case PCTX_KEY_PASTE:  UndoKeyframesStart(); AnimMatChannelPasteKey(mm, ap, ac, CurrentFrame, gCarrierKeys); UndoKeyframesConfirm(); break;
        }
        PropertiesLayoutDirty = true; g_redraw = true; RTInvalidate();
        return;
    }
    if (id == PCTX_A_SELECTION) { CopyToSelection(p); PropertiesLayoutDirty = true; return; }
    if (id == PCTX_UPDATE_TEX) {   // (se edito afuera: se vuelve a leer de su archivo)
        const std::string c = W3dTextureKey(gCtxTex);
        if (!c.empty()) { std::vector<std::string> v(1, c); W3dTexturesUpdateNotifying(v); }
        RebindMaterialMeshPart();
        PropertiesLayoutDirty = true; g_redraw = true;
        return;
    }
    // la fila de un MAPA del material: su numero o su color
    if (gCtxMap >= 0) {
        float* d = CtxMapValue();
        if (!d) return;
        const int type = CtxMapIsColor() ? (int)PropertyType::Color : (int)PropertyType::Float;
        if (id == PCTX_RESET) { float v[4]; if (CtxMapDefault(v)) CtxMapAssign(v); }
        else if (id == PCTX_COPY) {
            gCarrierType = type;
            for (int i = 0; i < 4; i++) gCarrierVal[i] = (type == PropertyType::Color || i == 0) ? d[i] : 0.0f;
            if (type == PropertyType::Float) { char b[48]; snprintf(b, sizeof(b), "%g", d[0]); w3dEngine::W3dClipboardSet(b); }
            Notify(T("Copied"), false);
        } else if (id == PCTX_PASTE) {
            float v[4] = { gCarrierVal[0], gCarrierVal[1], gCarrierVal[2], gCarrierVal[3] };
            if (type == PropertyType::Float && SystemNumber(v[0])) CtxMapAssign(v);
            else if (gCarrierType == type) CtxMapAssign(v);
        }
        return;
    }
    if (!p || !p->Selectable()) return;
    const int type = (int)p->GetType();
    const int ap = p->AnimProp(), ac = p->AnimComp();
    switch (id) {
        case PCTX_RESET: { float v[4] = { 0, 0, 0, 0 }; if (PropDefault(p, v[0])) PropAssign(p, v); break; }
        case PCTX_COPY: {
            gCarrierType = type;
            if (type == PropertyType::Float) {
                gCarrierVal[0] = *((PropFloat*)p)->value;
                char b[48]; snprintf(b, sizeof(b), "%g", gCarrierVal[0]);
                w3dEngine::W3dClipboardSet(b);   // (tambien para otra app)
            } else if (type == PropertyType::Bool) gCarrierVal[0] = *((PropBool*)p)->value ? 1.0f : 0.0f;
            else for (int i = 0; i < 4; i++) gCarrierVal[i] = ((PropColor*)p)->value[i];
            Notify(T("Copied"), false);
            break;
        }
        case PCTX_PASTE: {
            float v[4] = { gCarrierVal[0], gCarrierVal[1], gCarrierVal[2], gCarrierVal[3] };
            if (type == PropertyType::Float && SystemNumber(v[0])) { PropAssign(p, v); break; }   // (el texto manda: puede venir de otra app)
            if (gCarrierType == type) PropAssign(p, v);
            break;
        }
        case PCTX_KEY_INSERT:
            UndoKeyframesStart(); AnimChannelInsertKey(ActiveObj, ap, ac, PropertyFrame()); UndoKeyframesConfirm(); break;
        case PCTX_KEY_DELETE:
            UndoKeyframesStart(); AnimChannelDeleteAll(ActiveObj, ap, ac); UndoKeyframesConfirm(); break;
        case PCTX_KEY_COPY:
            if (AnimChannelCopyKey(ActiveObj, ap, ac, PropertyFrame(), gCarrierKeys)) Notify(T("Copied"), false);
            break;
        case PCTX_KEY_PASTE:
            UndoKeyframesStart(); AnimChannelPasteKey(ActiveObj, ap, ac, PropertyFrame(), gCarrierKeys); UndoKeyframesConfirm(); break;
    }
    PropertiesLayoutDirty = true; g_redraw = true;
}
// cuantas curvas tiene el canal de un rombo (un color: 3) -> el keyframe copiado se puede pegar ahi?
static size_t ChannelCurves(int ap, int ac){
    if (ap == AnimElement2D && MediaColorChannel(ac)) {
        const W3dVideoModifier* m = W3dVideoChannel(ActiveObj, ac);
        if (m && m->NumberColor(ac % MediaStride)) return 4;
    }
    if (ap == AnimParticle && (ac == PartColorR || ac == PartEndColorR)) return 4;
    return (ap == AnimColor || ap == AnimAmbient || ap == AnimSpecular) ? 3 : 1;
}

// la lista bajo 'py', con donde empieza su fila en pantalla, su alto y su tarjeta (el mismo recorrido que ClickIn)
PropListMeshParts* Properties::ListIn(int py, int* yTop, int* hRowOut, GroupPropertie** group) {
    if (!ActiveObj && !TabGlobal()) return NULL;
    int yCursor = y + BarTopOffset() + PosY + borderGS + RowHeightGS + gapGS;
    for (size_t i = 0; i < GroupProperties.size(); i++) {
        GroupPropertie* g = GroupProperties[i];
        if (!g->visible) continue;
        const int hHeader = borderGS + RowHeightGS + gapGS;
        if (g->open) {
            int yRow = yCursor + hHeader;
            for (size_t j = 0; j < g->properties.size(); j++) {
                PropertieBase* prop = g->properties[j];
                const int hRow = g->ResizeRow(prop);
                if (hRow > 0 && prop->GetType() == PropertyType::List && py >= yRow && py < yRow + hRow) {
                    if (yTop) *yTop = yRow; if (hRowOut) *hRowOut = hRow; if (group) *group = g;
                    return (PropListMeshParts*)prop;
                }
                yRow += hRow;
            }
        }
        yCursor += g->height + borderGS + (g->open ? GlobalScale : 0);
    }
    return NULL;
}
// la FILA de una lista bajo el punto (-1 = ninguna: el borde, la franja de abajo); deja la lista y donde esta
static int RowListIn(Properties* p, int mx, int my, PropListMeshParts** list, int* yTop, GroupPropertie** group) {
    int yF = 0, hF = 0; GroupPropertie* g = NULL;
    PropListMeshParts* l = p->ListIn(my, &yF, &hF, &g);
    if (list) *list = l;
    if (!l || !g) return -1;
    if (mx < p->x + p->PosX || mx > p->x + p->PosX + g->width + borderGS * 2) {
        if (list) *list = NULL;
        return -1;
    }
    if (yTop) *yTop = yF;
    if (group) *group = g;
    const int rowX = p->x + p->PosX + borderGS * 2 + l->RowsXOffset();
    if (mx < rowX || mx >= rowX + l->width) return -1;
    if (my < yF + borderGS || my >= yF + hF - gapGS - borderGS - PropListMeshParts::Handle()) return -1;
    const int row = l->scrollRow + (my - yF - borderGS) / (RowHeightGS + gapGS);
    if (row < 0 || row >= l->ListCount() || row >= l->scrollRow + l->RowsHeight()) return -1;
    return row;
}
// RENOMBRAR la fila en su lugar: el campo de la lista toma el lugar del texto (y el "Rename" de la tarjeta lo usa)
static void ListRenameRow(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g) {
    if (!l || !l->opRename || row < 0 || (l->opReadOnly && l->opReadOnly())) return;
    PropsActive = p;
    l->ListSelect(row);
    l->FitWindow();
    l->rowRow = row;
    Button* b = l->rowButton;
    b->sx = p->x + p->PosX + borderGS * 2 + l->RowsXOffset();
    b->sy = yTop + borderGS + (row - l->scrollRow) * (RowHeightGS + gapGS) - GlobalScale;
    b->rowHeight = true;
    b->Resize(l->width - bordersGS - gapGS * 3);
    g_rowListButton = b;
    l->opRename();
    g_rowListButton = NULL;   // (si el "Rename" no llego a usarlo)
    g_redraw = true;
}
// EL MENU DE UNA FILA (click derecho; con el dedo, mantener y soltar): renombrar, subir, bajar, borrar y lo propio de la
// lista (asignar / seleccionar: solo en Edicion)
static PopupMenu* gMenuRow = NULL;
static PropListMeshParts* gMenuRowList = NULL;
static Properties* gMenuRowPanel = NULL;
static int gMenuRowRow = -1, gMenuRowY = 0;
static GroupPropertie* gMenuRowGroup = NULL;
enum { ROW_RENAME = 1, ROW_UPLOAD, ROW_LOWER, ROW_DELETE, ROW_CHANGE, ROW_APPLY_MODIFIER, ROW_PASTE, ROW_ADD, ROW_DUPLICATE, ROW_EXTRA0 = 10, ROW_COLOR_CORNER = 30, ROW_COLOR_VERTEX };
static void ActionMenuRow(int id) {
    PropListMeshParts* l = gMenuRowList;
    if (!l || !gMenuRowPanel) return;
    PropsActive = gMenuRowPanel;
    if (gMenuRowRow >= 0 && gMenuRowRow < l->ListCount()) l->ListSelect(gMenuRowRow);
    if (id == ROW_RENAME) { ListRenameRow(gMenuRowPanel, l, gMenuRowRow, gMenuRowY, gMenuRowGroup); return; }
    if (l->opReadOnly && l->opReadOnly()) return;
    if (id == ROW_ADD && l->opAdd && l->SideEnabled(3)) l->opAdd();
    else if (id == ROW_DUPLICATE && l->opDuplicate) l->opDuplicate();
    else if (id == ROW_COLOR_CORNER) ActionVertColorCorner();
    else if (id == ROW_COLOR_VERTEX) ActionVertColorVertex();
    else if (id == ROW_UPLOAD && l->opUpload) l->opUpload();
    else if (id == ROW_LOWER && l->opLower) l->opLower();
    else if (id == ROW_DELETE && l->opDelete) l->opDelete();
    else if (id == ROW_CHANGE && l->opChange) { l->opChange(); return; }
    else if (id == ROW_APPLY_MODIFIER && l->mode == 3 && l->mesh == ActiveObj) PropsApplyMeshModifier();
    else if (id == ROW_PASTE && l->opPaste && (!l->opReadOnly || !l->opReadOnly()) &&
             (!l->opCanPaste || l->opCanPaste())) l->opPaste();
    else if (id >= ROW_EXTRA0 && id < ROW_EXTRA0 + l->nExtras && l->extras[id - ROW_EXTRA0].action) l->extras[id - ROW_EXTRA0].action();
    if (gMenuRowGroup) l->Resize(gMenuRowGroup->width);
    l->FitWindow();
    PropertiesLayoutDirty = true; g_redraw = true;
}
static bool OpenMenuRow(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g, int mx, int my, int menuX, int menuY);
static bool ListMenuRow(Properties* p, int mx, int my, int menuX, int menuY) {
    PropListMeshParts* l = NULL; int yTop = 0; GroupPropertie* g = NULL;
    const int row = RowListIn(p, mx, my, &l, &yTop, &g);
    if (!l || (row < 0 && !l->opPaste)) return false;
    return OpenMenuRow(p, l, row, yTop, g, mx, my, menuX, menuY);
}
static void ListRowMenu(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g, int menuX, int menuY) {
    OpenMenuRow(p, l, row, yTop, g, menuX, menuY, menuX, menuY);
}
static void ListRename(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g) {
    if (gRowDrag) { gRowDrag->rowDestination = -1; gRowDrag = NULL; }
    if (!RenameActive()) ListRenameRow(p, l, row, yTop, g);
}
static bool OpenMenuRow(Properties* p, PropListMeshParts* l, int row, int yTop, GroupPropertie* g, int mx, int my, int menuX, int menuY) {
    const bool hasRow = row >= 0 && row < l->ListCount();
    if (!l->opPaste && !l->opAdd && (!hasRow || (!l->opDelete && !l->opRename && !l->opUpload && !l->nExtras))) return false;
    PropsActive = p;
    if (hasRow) l->ListSelect(row);
    l->FitWindow();
    if (l->opAdd) {
        Button* add = l->sideBtn[3];
        add->sx = p->x + p->PosX + borderGS * 2 + l->SideButtonX(add->width);
        add->sy = yTop - GlobalScale + 3 * (l->sideBtn[0]->height + gapGS);
    }
    const bool ro = l->opReadOnly && l->opReadOnly();
    const int n = l->ListCount();
    if (!gMenuRow) { gMenuRow = new PopupMenu(); gMenuRow->action = ActionMenuRow; }
    gMenuRow->Clear();
    gMenuRow->title = hasRow ? l->ListName(row) : l->opAdd ? l->name : T("Modifiers");
    static bool sYes = true, sRow = true, sUploads = true, sLow = true, sDeletes = true, sPaste = false, sAdd = false;
    sRow = !ro; sUploads = !ro && row > 0; sLow = !ro && row < n - 1; sDeletes = !ro && n > l->minItems;
    MenuItem* it;
    if (l->opAdd) { sAdd = l->SideEnabled(3); it = gMenuRow->Add(T(l->opChange ? "Add Layer" : l->sideBtn[3]->help.c_str()), ROW_ADD, (int)IconType::plus); it->gray = &sAdd; }
    if (hasRow && l->opDuplicate) { it = gMenuRow->Add(T("Duplicate"), ROW_DUPLICATE, (int)IconType::copy); it->gray = &sRow; }
    if (hasRow && l->mode == 2 && l->mesh && row < (int)l->mesh->colorLayers.size()) {
        const bool perVertex = l->mesh->colorLayers[row]->perVertex;
        it = gMenuRow->Add(T(perVertex ? "Convert to Corners" : "Convert to Vertices"),
                           perVertex ? ROW_COLOR_CORNER : ROW_COLOR_VERTEX,
                           perVertex ? IconType::selFace : IconType::selVertex);
        it->gray = &sRow;
    }
    if (hasRow && l->opChange) { it = gMenuRow->Add(T("Change Material"), ROW_CHANGE, (int)IconType::swap); it->gray = &sRow; }
    if (hasRow && l->opRename) { it = gMenuRow->Add(T("Rename"), ROW_RENAME, (int)IconType::script); it->gray = &sRow; }
    if (hasRow && l->opUpload) { it = gMenuRow->Add(T("Move Up"), ROW_UPLOAD, (int)IconType::arrow); it->gray = &sUploads; }
    if (hasRow && l->opLower) { it = gMenuRow->Add(T("Move Down"), ROW_LOWER, (int)IconType::arrow); it->gray = &sLow; }
    if (l->mode == 3 && l->mesh && row >= 0 && row < (int)l->mesh->modifiers.size() &&
        l->mesh->modifiers[row]->type != ModifierType::CullingTri && !W3dMeshReadOnly(l->mesh, true)) {
        it = gMenuRow->Add(T("Apply Modifier"), ROW_APPLY_MODIFIER);
    }
    if (hasRow && l->opDelete) { it = gMenuRow->Add(T(l->DeleteLabel()), ROW_DELETE, (int)IconType::trash); it->gray = &sDeletes; }
    bool first = true;
    for (int k = 0; hasRow && k < l->nExtras; k++) {
        if (l->extras[k].onlyEdit && InteractionMode != EditMode) continue;   // (asignar / seleccionar: solo en Edicion)
        it = gMenuRow->Add(T(l->extras[k].text), ROW_EXTRA0 + k, l->extras[k].icon); it->gray = &sYes;
        if (first) { it->lineUp = true; first = false; }
    }
    if (l->opPaste) {
        sPaste = !ro && (!l->opCanPaste || l->opCanPaste());
        it = gMenuRow->Add(T("Paste Modifiers"), ROW_PASTE, IconType::paste);
        it->gray = &sPaste;
    }
    gMenuRowList = l; gMenuRowPanel = p; gMenuRowRow = row; gMenuRowY = yTop; gMenuRowGroup = g;
    if (OpenMenu && OpenMenu != gMenuRow) OpenMenu->Close();
    gMenuRow->Open(menuX >= 0 ? menuX : mx, menuY >= 0 ? menuY : my, MenuScreenW, MenuScreenH);
    OpenMenu = gMenuRow;
    g_redraw = true;
    return true;
}
// DOBLE CLICK / doble toque sobre una fila: renombrarla ahi mismo
bool Properties::DoubleClick(int mx, int my) {
    PropertieBase* property = PropInPoint(mx, my);
    if (TextureCurveRow(*this, property)) return TextureCurveInsert(*this, mx, my);
    if (TextureRampRow(*this, property)) return TextureRampInsert(*this, mx);
    PropListMeshParts* l = NULL; int yTop = 0; GroupPropertie* g = NULL;
    const int row = RowListIn(this, mx, my, &l, &yTop, &g);
    if (row < 0 || !l || !l->opRename) return false;
    ListRename(this, l, row, yTop, g);
    return true;
}
// TACTIL: el dedo quieto medio segundo sobre una fila la AGARRA (controls.cpp vibra): arrastrar la reordena y soltar
// sin haberla movido abre su menu. false = ahi no hay una fila con operaciones
bool Properties::ListHasRow(int mx, int my) {
    PropListMeshParts* l = NULL;
    const int row = RowListIn(this, mx, my, &l, NULL, NULL);
    return row >= 0 && l && (l->opDelete || l->opRename || l->opUpload || l->nExtras);
}
bool Properties::ListGrab(int mx, int my) {
    PropListMeshParts* l = NULL; int yTop = 0; GroupPropertie* g = NULL;
    const int row = RowListIn(this, mx, my, &l, &yTop, &g);
    if (row < 0 || !l || !(l->opDelete || l->opRename || l->opUpload || l->nExtras)) return false;
    PropsActive = this;
    l->ListSelect(row);
    l->FitWindow();
    gRowDrag = l; gRowFrom = row; gRowY0 = my; gLastRowY = my;
    gRowLimit = yTop + borderGS; gRowMoved = false; gRowFinger = true;
    g_redraw = true;
    return true;
}
void Properties::ListGrabRelease(int mx, int my, int menuX, int menuY) {
    if (!gRowDrag) return;
    const bool moved = gRowMoved;
    const int x0 = mx; (void)x0;
    if (moved) { gRowFinger = false; RowDragRelease(); return; }
    gRowDrag->rowDestination = -1; gRowDrag = NULL; gRowFinger = false;
    ListMenuRow(this, mx, gRowY0, menuX, menuY);   // (sin moverla: sus opciones)
}

bool Properties::MenuContext(int mx, int my, int menuX, int menuY){
    if (MenuTextInField(mx, my, menuX, menuY)) return true;   // (sobre el numero o el texto que se esta tipeando: su menu)
    if (ListMenuRow(this, mx, my, menuX, menuY)) return true;   // (una fila de una lista: su menu)
    PropertieBase* p = PropInPoint(mx, my);
    if (!p) return false;
    int type = (int)p->GetType();
    // la fila de un MAPA del material (un boton con su numero o su color): sin textura y en un material editable
    gCtxMap = -1; gCtxMat = NULL; gCtxTex = NULL;
    if (type == PropertyType::Button) {
        Material* mm = ActiveMaterialUI();
        if (mm && MaterialEditableUI(mm)) {
            if (p == propBtnTexture) gCtxMap = W3D_MAP_BASE;
            for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) if (p == propMap[k] && !mm->mapWithTexture[k]) gCtxMap = k;
            // LA TEXTURA que muestra la fila (Reload Texture: se edito afuera)
            if (p == propBtnTexture && mm->textureOn) gCtxTex = mm->texture;
            for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) if (p == propMap[k] && mm->mapWithTexture[k]) gCtxTex = mm->mapTex[k];
            if (p == propBtnNormalTex && mm->normalMap) gCtxTex = mm->normalTexture;
            if (p == propBtnTexB) gCtxTex = mm->textureB;
            if (p == propLayerTex[0]) { const int sel = LayerPickedTex();
                                       if (sel >= 0 && sel < (int)mm->layers.size()) gCtxTex = mm->layers[(size_t)sel].tex; }
            if (gCtxTex && W3dTextureKey(gCtxTex).empty()) gCtxTex = NULL;
        }
        if (gCtxMap < 0 && !gCtxTex) return false;
        gCtxMat = mm;
        if (gCtxMap < 0) {   // (una fila que es SOLO una textura: su menu es actualizarla)
            PropsActive = this;
            gCtxProp = p;
            if (!gMenuPropCtx) { gMenuPropCtx = new PopupMenu(); gMenuPropCtx->action = ActionPropCtx; }
            gMenuPropCtx->Clear();
            gMenuPropCtx->title = TextureName(gCtxTex);
            gMenuPropCtx->Add(T("Reload Texture"), PCTX_UPDATE_TEX, (int)IconType::reload);
            if (OpenMenu && OpenMenu != gMenuPropCtx) OpenMenu->Close();
            gMenuPropCtx->Open(menuX >= 0 ? menuX : mx, menuY >= 0 ? menuY : my, MenuScreenW, MenuScreenH);
            OpenMenu = gMenuPropCtx;
            g_redraw = true;
            return true;
        }
        type = CtxMapIsColor() ? (int)PropertyType::Color : (int)PropertyType::Float;
    }
    if (type != PropertyType::Float && type != PropertyType::Bool && type != PropertyType::Color) return false;
    PropsActive = this;
    gCtxProp = p;
    if (!gMenuPropCtx) { gMenuPropCtx = new PopupMenu(); gMenuPropCtx->action = ActionPropCtx; }
    gMenuPropCtx->Clear();
    gMenuPropCtx->title = (gCtxMap == W3D_MAP_BASE) ? std::string(T("Base Color")) : p->name;
    // (los items en gris: 'gris' apunta a "se puede")
    static bool sReset, sPaste, sKeyDelete, sKeyCopy, sKeyPaste, sYes = true;
    float d = 0;
    { float dm[4]; sReset = (gCtxMap >= 0) ? CtxMapDefault(dm) : PropDefault(p, d); }
    float n = 0;
    sPaste = (gCarrierType == type) || (type == PropertyType::Float && SystemNumber(n));
    MenuItem* it;
    it = gMenuPropCtx->Add(T("Reset"), PCTX_RESET, (int)IconType::undo); it->gray = &sReset;
    it = gMenuPropCtx->Add(T("Copy"), PCTX_COPY, (int)IconType::copy);  it->gray = &sYes;
    it = gMenuPropCtx->Add(T("Paste"), PCTX_PASTE, (int)IconType::paste);   it->gray = &sPaste;
    if (NormalEditActive() && type == PropertyType::Float && static_cast<PropFloat*>(p)->onChange == ActionEditPos)
        LayoutAddNormalClipboard(gMenuPropCtx);
    // COPIAR A LOS SELECCIONADOS: solo si el valor es del objeto y hay otros seleccionados que lo tienen
    if (gCtxMap < 0) {
        size_t off = 0, size = 0;
        std::vector<Object*> ds;
        if (RowField(p, off, size)) CopyDestinations(off, size, ds);
        static bool sSel; sSel = !ds.empty();
        if (RowField(p, off, size) && ObjSelects.size() > 1) {
            it = gMenuPropCtx->Add(T("Copy to Selected"), PCTX_A_SELECTION, (int)IconType::selection); it->gray = &sSel;
        }
    }
    if (gCtxTex) {   // (la fila del color base con su textura: tambien actualizarla)
        it = gMenuPropCtx->Add(T("Reload Texture"), PCTX_UPDATE_TEX, (int)IconType::reload);
        it->lineUp = true;
    }
    // ANIMACION: solo si la fila es un canal (tiene rombo) y hay un objeto activo (la camara activa es otra cosa)
    const int ap = p->AnimProp(), ac = p->AnimComp();
    const bool matCh = W3dIsMatChannel(ap);   // (un canal de MATERIAL: tambien en la fila de un mapa)
    if (ap >= 0 && ap != AnimCamActive && (matCh || (gCtxMap < 0 && ActiveObj))) {
        int cs[3];
        const int est = matCh ? AnimMatChannelState(ActiveMaterialUI(), ap, ac, CurrentFrame) : AnimChannelState(ActiveObj, ap, ac, PropertyFrame());
        sKeyDelete = est != 0;
        sKeyCopy   = est == 2;
        sKeyPaste = !gCarrierKeys.empty() && gCarrierKeys.size() == (matCh ? (size_t)W3dMatChannelComps(ap, ac, cs) : ChannelCurves(ap, ac));
        it = gMenuPropCtx->Add(T("Insert Keyframe"), PCTX_KEY_INSERT, (int)IconType::keyframe); it->gray = &sYes;
        it->lineUp = true;
        it = gMenuPropCtx->Add(T("Delete All Keyframes"), PCTX_KEY_DELETE, (int)IconType::trash); it->gray = &sKeyDelete;
        it = gMenuPropCtx->Add(T("Copy Keyframe"), PCTX_KEY_COPY, (int)IconType::copy); it->gray = &sKeyCopy;
        it = gMenuPropCtx->Add(T("Paste Keyframe"), PCTX_KEY_PASTE, (int)IconType::paste); it->gray = &sKeyPaste;
    }
    if (OpenMenu && OpenMenu != gMenuPropCtx) OpenMenu->Close();
    gMenuPropCtx->Open(menuX >= 0 ? menuX : mx, menuY >= 0 ? menuY : my, MenuScreenW, MenuScreenH);
    OpenMenu = gMenuPropCtx;
    g_redraw = true;
    return true;
}

// (el deslizador tactil sobre el NUMERO de un mapa: el dedo es la posicion en la barra, como con el mouse)
static bool gTouchMap = false;
static int gTouchMapX = 0;
bool Properties::TouchSliderBuild(int mx, int my){
    PropertieBase* row = PropInPoint(mx, my);
    if (TextureCurveRow(*this, row)) {
        PropsActive = this;
        return TextureCurveStart(*this, mx, my, false);
    }
    if (TextureRampRow(*this, row)) {
        PropsActive = this;
        return TextureRampStart(*this, mx, false);
    }
    PropFloat* pf = PropFloatInValueBox(mx, my);
    gTouchSlide = (pf && pf->value) ? pf : NULL;
    if (gTouchSlide) PropsActive = this;
    gCurveDragUndo = false;
    gTouchMap = false;
    if (!gTouchSlide) {
        const int k = MapNumberIn(mx, my);
        PropButton* pb = (k >= 0) ? propMap[k] : NULL;
        if (pb) {
            PropsActive = this;
            gMapDragK = k; gMapDragMat = ActiveMaterialUI(); gMapDragMoved = false; gMapDragMx = mx;
            gMapDragX0 = pb->button->sx; gMapDragW = pb->button->width;
            gTouchMap = true; gTouchMapX = mx;
        }
    }
    return gTouchSlide != NULL || gTouchMap;
}
void Properties::TouchSliderMove(int dx, int dy){
    if (TextureRampMove(*this, dx, true) || TextureCurveMove(*this, dx, dy, true)) return;
    if (gTouchMap) { gTouchMapX += dx; MapDragMove(gTouchMapX); return; }
    if (gTouchSlide && gTouchSlide->value) DragPropertyNumber(gTouchSlide, dx);
}
void Properties::TouchSliderRelease(){
    if (TextureRampRelease(*this) || TextureCurveRelease(*this)) return;
    ReleasePropertyNumber(*this, gTouchSlide);
    gTouchSlide = NULL;
    if (gTouchMap) {   // (soltar el deslizador no lo deja escribir: eso es un toque)
        gTouchMap = false;
        if (gMapDragK >= 0 && gMapDragMoved) UndoMaterialModCommit();
        gMapDragK = -1; gMapDragMoved = false;
    }
}

void Properties::key_down_return(){
    PropsActive = this; // este panel pasa a ser el activo
    // entra/acepta la edicion de la propiedad seleccionada (estaba vacio,
    // tambien en PC)
    EnterPropertieSelect();
}

// una FILA de este panel se destruye: ningun puntero global puede quedar apuntandola. Son
// los mismos que sueltan las filas dinamicas (tarjetas de scripts, paleta) al reconstruirse,
// mas los campos que BuildGroups publica para refrescarlos desde afuera (FPS, keyframe,
// animacion del objeto...: apuntan al ULTIMO panel construido, asi que en general no son de
// este) y los gestos en curso (arrastre de un valor, scroll de una lista, color abierto).
static void PropsForgetRow(PropertieBase* p) {
    FinishRotationProperty(p);
    FinishLightNumber(p);
    if (!p) return;
    if (p == gNumberKeys.row) LayoutPropertyArrowRelease();
    if (p->GetType() == PropertyType::Float) {
        PropFloat* pf = (PropFloat*)p;
        if (g_activeTextField == &pf->field) g_activeTextField = NULL;
        if (g_propFloatEditing == pf) g_propFloatEditing = NULL;
    }
    if (p->GetType() == PropertyType::Text && g_activeTextField == &((PropText*)p)->field)
        g_activeTextField = NULL;
    if (p->GetType() == PropertyType::Color) {
        PropColor* pc = (PropColor*)p;
        if (pc->PaletteIdx() >= 0 && g_activeTextField == &((PropColorPal*)pc)->field)
            g_activeTextField = NULL;
    }
    FinishSpeedGesture(p);
    if (g_kfFocusProp == (void*)p) g_kfFocusProp = 0;
    // un rename EN CURSO sobre un boton de esta fila (el boton se volvio input): se cancela
    // antes de que el boton muera (RenameClear le escribe editField)
    if (g_renameButton) {
        bool own = (p->GetType() == PropertyType::Button && ((PropButton*)p)->button == g_renameButton) ||
                   (p->GetType() == PropertyType::List && ((PropList*)p)->RenameField() == g_renameButton);
        if (p->GetType() == PropertyType::ButtonRow) {
            PropButtonRow* r = (PropButtonRow*)p;
            for (size_t i = 0; i < r->buttons.size(); i++) if (r->buttons[i] == g_renameButton) own = true;
        }
        if (own) RenameCancel();
    }
    // un rename a medio tipear en ESTE campo Name: se pierde (el campo ya no existe)
    if ((PropertieBase*)g_nameEditField == p) { g_nameEditField = NULL; g_nameEditTarget = NULL; g_nameEditObj = NULL; }
    if ((PropertieBase*)g_palButton == p) { g_palButton = NULL; g_palTarget = NULL; }
    PropFloat** pfs[] = { &gPropAnimFps, &gPropAnimStart, &gPropAnimEnd, &gPropVertVel,
                          &gKfSpeed[0], &gKfSpeed[1], &gKfFrame, &gKfValue, &gKfInDF, &gKfInDV, &gKfOutDF, &gKfOutDV,
                          &gPropObjAnimStart, &gPropObjAnimEnd, &gPropObjAnimFps,
                          &gFloatDrag, &gTouchSlide };
    for (size_t i = 0; i < sizeof(pfs) / sizeof(pfs[0]); i++)
        if ((PropertieBase*)*pfs[i] == p) *pfs[i] = NULL;
    if ((PropertieBase*)gKfInterp == p) gKfInterp = NULL;
    if ((PropertieBase*)gKfHandle == p) gKfHandle = NULL;
    if ((PropertieBase*)gListScrollList == p) gListScrollList = NULL;
    if ((PropertieBase*)gListSbHover == p) { gListSbHover = NULL; gListSbHoverPanel = NULL; }
    if ((PropertieBase*)gListSbDrag == p) gListSbDrag = NULL;
    if ((PropertieBase*)gTouchScrollList == p) gTouchScrollList = NULL;
    if ((PropertieBase*)gListSettling == p) gListSettling = NULL;
    if ((PropertieBase*)gOpenColor == p) gOpenColor = NULL;
}

Properties::~Properties() {
    ScriptValsClear(this);
    W3dForgetStripProperties(*this);
    ForgetVideoModifiersPanel(*this);
    ForgetAudioModifiersPanel(*this);
    if (gNumberKeys.panel == this) LayoutPropertyArrowRelease();
    gMeshPartPanels.erase(std::remove(gMeshPartPanels.begin(), gMeshPartPanels.end(), this), gMeshPartPanels.end());
    // si este panel era el ACTIVO, limpiar el puntero global: sino queda colgando
    // (dangling) y cualquier lectura de PropsActive crashea (ej. al reemplazar este
    // panel por un UV Editor, que lee la parte activa via PropsActive).
    if (PropsActive == this) PropsActive = NULL;
    W3dPanelsFree(panels); panels = NULL;   // (las tarjetas declaradas: sus tarjetas se liberan abajo, con las demas)
    // las filas de las tarjetas de curvas: si los punteros eran de este panel, se sueltan (ver CurveRowsUI)
    if (curveRows) { if (g_cfLinked == curveRows) CfLink(NULL); delete curveRows; curveRows = NULL; }
    // LAS TARJETAS SON DEL PANEL. BuildGroups las arma en el ctor (una por grupo, cada una
    // duena de sus filas: ~GroupPropertie las libera) y nadie las soltaba: mientras el layout
    // vivia para siempre daba igual, pero abrir un proyecto ahora libera el layout anterior y
    // este panel era casi todo lo que quedaba vivo de el (~170 KB por apertura).
    std::set<PropertieBase*> inCards;
    for (size_t g = 0; g < GroupProperties.size(); g++) {
        GroupPropertie* gp = GroupProperties[g];
        if (!gp) continue;
        if (PropHoverGroup == gp) PropHoverGroup = NULL;
        for (size_t i = 0; i < gp->properties.size(); i++) {
            PropsForgetRow(gp->properties[i]);
            inCards.insert(gp->properties[i]);
        }
        delete gp;
    }
    GroupProperties.clear();
    FreeTextureModifierPanel(texModRows);
    FreeTextureModifierPanel(postColorRows);
    // filas que BuildGroups arma pero no mete en ninguna tarjeta (hoy: el tilde "Smooth
    // Shading" de los propMatChk del material): son del panel igual
    for (int i = 0; i < 11; i++)
        if (propMatChk[i] && !inCards.count(propMatChk[i])) { PropsForgetRow(propMatChk[i]); delete propMatChk[i]; }
    for (int i = 0; i < 11; i++) propMatChk[i] = NULL;
    // (los botones "Rename" van en sus tarjetas solo en Symbian; en el resto sostienen la accion de renombrar -el doble
    //  click en la fila de la lista, el harness- sin tarjeta: se perdian con cada panel, o sea con cada proyecto abierto)
    PropButton** renames[] = { &propBtnRenameMat, &propBtnRenameUV, &propBtnRenameColor, &propBtnRenameUVGroup,
                               &propBtnRenameAnim, &propBtnRenameGroup };
    for (size_t i = 0; i < sizeof(renames) / sizeof(renames[0]); i++) {
        PropButton*& b = *renames[i];
        if (b && !inCards.count(b)) { PropsForgetRow(b); delete b; }
        b = NULL;
    }
    // lo mismo con las filas de botones Borrar / Subir / Bajar de las listas: en tarjeta solo en Symbian (en el resto
    // estan el tacho, el menu y el arrastre de la lista), pero se arman igual
    PropButtonRow** rows[] = { &propRowDelRow, &propRowPartMove, &propRowGroupOps, &propRowUVGroupOps,
                               &propRowAnimOps, &propRowUVOps, &propRowColorOps };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        PropButtonRow*& r = *rows[i];
        if (r && !inCards.count(r)) { PropsForgetRow(r); delete r; }
        r = NULL;
    }
}
