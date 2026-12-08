#ifndef W3D_UV_TEXTURE_KEYPAD_H
#define W3D_UV_TEXTURE_KEYPAD_H

bool UVObjectKeypadRotate(int dir);
bool UVTextureKeypadActive();
void UVTextureKeypadMove(int dx, int dy, bool zoom, bool pan, bool resize, int speed);
bool UVTextureKeypadPress(int key);
void UVTextureKeypadRelease();
bool UVTextureKeypadDismissControls(bool accept);

#endif
