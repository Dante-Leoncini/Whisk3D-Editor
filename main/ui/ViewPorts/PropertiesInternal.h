#ifndef W3D_PROPERTIES_INTERNAL_H
#define W3D_PROPERTIES_INTERNAL_H

#include <cstddef>
#include <string>
#include <vector>

class Button;
class Mesh;
class Object;
class PopupMenu;
class PropLabel;
class Properties;
class Texture;
struct TextField;

void PropsLayoutDirty();
void PropsGroupsFromBones();
std::string W3dShaderName(const std::string& path);
void PropsProjectShaderPaths(std::vector<std::string>& paths);
void PropsOpenMenuUnderButton(PopupMenu* menu, Button* button);
void PickerGrid(PopupMenu* menu);
void OpenBakeTexturePicker(Button* button, void (*pick)(int), const char* emptyLabel);
std::string TextureName(Texture* texture);
void VisibleIfChanges(Button* button, bool visible);
void HiddenIfChanges(PropLabel* label, bool hidden);
void PropsCollectObjectTargets(Object* node, std::vector<Object*>& candidates);

Mesh* MaterialMesh();
void RebindMaterialMeshPart();
void PropsApplyMeshModifier();
bool PropsIsDisplacementTextureMenu(const PopupMenu* menu);
std::string PropsDisplacementTextureKey(std::size_t index);

void ActionRTValues();
void PostRowsPanel(Properties* panel);
void SyncFieldsRender(Properties* panel);
void PropsSetRenderOutputText(bool folder, const std::string& value);
bool PropsCommitDestinationText(TextField* field, const std::string& before);
void TextFieldCommitDestination();    // confirma el texto antes de usar el historial o guardar
void SyncRenderGame(Properties* panel);
void SyncBackground(Properties* panel);
bool RenderIsGame();
bool PropsIsBackgroundTextureMenu(const PopupMenu* menu);

#endif
