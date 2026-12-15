#ifndef W3D_VIDEO_PICKER_H
#define W3D_VIDEO_PICKER_H

#include <string>

void OpenVideoPicker(int x, int y, const std::string& current,
                     void (*pick)(const std::string&));
void UpdateVideoPickerThumbnails();

#endif
