#ifndef W3D_VIDEO_MODIFIERS_PANEL_H
#define W3D_VIDEO_MODIFIERS_PANEL_H

class Properties;
class GroupPropertie;
class Object;
struct PropsTexModRows;
struct W3dColorMapping;
PropsTexModRows* MediaColorRows(const Properties& panel);
PropsTexModRows* BuildMediaColorPanel(GroupPropertie& card);
void UpdateMediaColorPanel(PropsTexModRows* rows, Object* object, int index);
bool SaveMediaMapping(Object* object, int index, const W3dColorMapping& mapping, bool preview);
void FinishMediaMapping(Object* object, int index, const W3dColorMapping& before, bool cancel);

void BuildVideoModifiersPanel(Properties& panel);
void UpdateVideoModifiersPanel(Properties& panel, bool visible);
void ForgetVideoModifiersPanel(Properties& panel);

#endif
