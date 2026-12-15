#ifndef W3D_TEXTURE_MODIFIERS_PANEL_H
#define W3D_TEXTURE_MODIFIERS_PANEL_H
#include <string>

class Properties;
class PropertieBase;
class GroupPropertie;
struct PropsTexModRows;
void BuildTextureModifierPanel(Properties& panel);
void UpdateTextureModifierPanel(Properties& panel, bool visible, const std::string& id);
void BuildPostColorPanel(Properties& panel, GroupPropertie& card);
void UpdatePostColorPanel(Properties& panel);
void FreeTextureModifierPanel(PropsTexModRows* rows);
void UpdateTextureMixPickerThumbnails();
bool TextureCurveRow(const Properties& panel, const PropertieBase* row);
bool TextureCurveHandleAt(Properties& panel, int x, int y);
bool TextureCurveStart(Properties& panel, int x, int y, bool tap);
bool TextureCurveMove(Properties& panel, int x, int y, bool relative = false);
bool TextureCurveRelease(Properties& panel);
bool TextureCurveInsert(Properties& panel, int x, int y);
void TextureParameterRelease(Properties& panel, const PropertieBase* row);
bool TextureRampRow(const Properties& panel, const PropertieBase* row);
bool TextureRampStart(Properties& panel, int x, bool tap);
bool TextureRampTouchHandle(const Properties& panel, int x);
bool TextureRampMove(Properties& panel, int x, bool relative = false);
bool TextureRampRelease(Properties& panel);
bool TextureRampInsert(Properties& panel, int x);

#endif
