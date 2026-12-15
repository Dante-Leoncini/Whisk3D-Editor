#ifndef W3D_VIDEO_PROXY_H
#define W3D_VIDEO_PROXY_H

class W3dContainerWriter;

// 0 selects automatically, -1 uses the original, positive values force a short side.
extern int g_w3dProxyQuality;
static const int W3dProxySizes[] = {1080, 720, 480, 240, 144};
enum { W3dProxySizeCount = sizeof(W3dProxySizes) / sizeof(int) };
bool W3dCanGenerateVideoProxies();
bool W3dVideoProxiesBusy();
void W3dGenerateVideoProxies(int shortSide); // 0 regenerates at the previous resolution
void W3dCancelVideoProxies();
void W3dVideoProxyTick();
void W3dResetVideoPreview();
bool W3dSaveVideoProxies(W3dContainerWriter& writer);
void W3dVideoProxiesSaved();

#endif
