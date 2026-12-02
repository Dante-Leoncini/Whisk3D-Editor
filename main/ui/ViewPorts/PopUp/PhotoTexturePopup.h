#ifndef W3D_PHOTO_TEXTURE_POPUP_H
#define W3D_PHOTO_TEXTURE_POPUP_H

#include <string>
class PopUpBase;

void OpenPhotoTexturePopup(const std::string& name, PopUpBase* previous, void (*created)(const std::string&));
void W3dPhotoTextureTick();
void W3dPhotoTextureCancel();
bool W3dPhotoTextureActive();

#endif
