#ifndef W3D_TEXTURE_SOURCE_MENU_H
#define W3D_TEXTURE_SOURCE_MENU_H

#include <string>
class PopupMenu;
typedef void (*TexturePickedPath)(const std::string&);

// Outside the range used by the list of project textures.
enum { SourceNew = 1000000000, SourceCamera, SourceValue };

void AddTextureSources(PopupMenu* menu, int loadId, const char* loadLabel = "Load Texture");
bool OpenTextureSource(int id, TexturePickedPath picked);
bool OpenIndexedTextureSource(int id, void (*select)(int));

#endif
