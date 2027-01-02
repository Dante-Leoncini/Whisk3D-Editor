#pragma once
class IDE;
class Text2D;
class ViewportBase;
void TextEditBegin(ViewportBase* view, Text2D* object);
void TextEditEnd();
bool TextEditOwnsBuffer(IDE* buffer);
void TextEditChanging(IDE* buffer);
IDE* TextEditBuffer(ViewportBase* view);
void TextEditViewDestroyed(ViewportBase* view);
void TextEditDraw(ViewportBase* view);
bool TextEditPress(ViewportBase* view, int x, int y, bool extend, bool touch);
bool TextEditMotion(int x, int y);
bool TextEditRelease(bool touch);
