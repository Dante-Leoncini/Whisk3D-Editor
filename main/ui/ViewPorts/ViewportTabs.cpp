// ============================================================================
//  ViewportTabs.cpp - el modo pestanias de un viewport (ver ViewportTabs.h)
// ============================================================================
#include "ViewPorts/ViewportTabs.h"
#include "ViewPorts/LayoutTree.h"        // ViewportDeleteTree
#include "w3dGraphics.h"
#include "W3dLang.h"                     // T()
#include "WhiskUI/draw/glesdraw.h"       // W3dScreenHeight
#include "WhiskUI/theme/colors.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/text/font.h"         // UTF8_Length: el nombre que no entra se corta
#include "WhiskUI/core/UI.h"
#include "WhiskUI/widgets/Tab.h"
#include "WhiskUI/widgets/Button.h"
#include "WhiskUI/draw/icons.h"
#include "objects/Textures.h"            // Textures[0]: el atlas de la UI
#include "render/RenderOptions.h"        // g_redraw
#include "app/variables.h"               // leftMouseDown / ViewPortClickDown (arrastrar una pestania)

namespace gfx = w3dEngine;

// ---------------------------------------------------------------------------------------------- las etiquetas ----
static ViewportBase* FirstLeaf(ViewportBase* v) {
    while (v && !v->isLeaf()) {
        ViewportBase* a = (v->ContainerKind() == 1) ? ((ViewportRow*)v)->childA : ((ViewportColumn*)v)->childA;
        // (un contenedor de pestanias: su primera hoja es la tira; la que se ve es la del contenido)
        if (v->ContainerKind() == 2 && ((ViewportColumn*)v)->IsTabs()) a = ((ViewportColumn*)v)->childB;
        v = a;
    }
    return v;
}
std::string ViewportTabLabel(ViewportBase* content) {
    ViewportBase* l = FirstLeaf(content);
    switch (l ? l->ViewportKind() : 0) {
        case 1: return T("3D Viewport");
        case 2: return T("Outliner");
        case 3: return T("Properties");
        case 4: return T("UV Editor");
        case 5: return T("Timeline");
        case 6: return T("2D Editor");
        case 7: return T("Console");
        case 8: return "IDE";
        case 9: return T("Library");
    }
    return std::string();
}
int ViewportTabIcon(ViewportBase* content) {
    extern int W3dViewportIcon(int kind);
    ViewportBase* l = FirstLeaf(content);
    return W3dViewportIcon(l ? l->ViewportKind() : 0);
}

// -------------------------------------------------------------------------------------------------- la tira ----
ViewportTabStrip::ViewportTabStrip(ViewportTabs* o) : owner(o), plus(NULL), hoverClose(-1), dragIndex(-1), dragStartX(0), dragging(false) {
    plus = new Button("", (int)IconType::plus);
    plus->centered = true; plus->square = true; plus->help = "New tab";
}
ViewportTabStrip::~ViewportTabStrip() {
    for (size_t i = 0; i < tabs.size(); i++) delete tabs[i];
    delete plus;
}
int ViewportTabStrip::CloseSize() const { return IconSizeGS; }

// el reparto: el "+" a la derecha; el resto se lo dividen las pestanias (cada una lo que necesita, hasta su parte). Sin
// lugar para el nombre queda el icono (y la cruz)
void ViewportTabStrip::Layout() {
    const int n = owner ? owner->Count() : 0;
    while ((int)tabs.size() < n) tabs.push_back(new Tab(""));
    while ((int)tabs.size() > n) { delete tabs.back(); tabs.pop_back(); }
    plus->Resize(RowHeightGS * 2);
    const int plusW = plus->width > 0 ? plus->width : RowHeightGS;
    const int x0 = x + gapGS;
    const int avail = width - gapGS * 3 - plusW;
    const bool withClose = n > 1;
    const int closeW = withClose ? CloseSize() + gapGS : 0;
    const int each = (n > 0) ? avail / n - gapGS : 0;
    int cx = x0;
    for (int i = 0; i < n; i++) {
        Tab* t = tabs[(size_t)i];
        ViewportBase* c = owner->Content(i);
        t->icon = ViewportTabIcon(c);
        t->text = ViewportTabLabel(c);
        t->active = (i == owner->active);
        // sin lugar para el nombre (el icono, 3 letras y la cruz): solo el icono
        const int minText = IconSizeGS + gapGS * 3 + CharacterWidthGS * 3 + closeW;
        if (each < minText) t->text.clear();
        const int contentW = each - closeW > RowHeightGS ? each - closeW : RowHeightGS;
        // el NOMBRE que no entra se corta con ".." (sino seguia por debajo de la cruz)
        if (!t->text.empty()) {
            const int maxChars = (contentW - gapGS * 2 - (t->icon >= 0 ? IconSizeGS + gapGS : 0)) / (CharacterWidthGS > 0 ? CharacterWidthGS : 1);
            if (UTF8_Length(t->text) > maxChars) {
                std::string cut; int n = 0;
                for (size_t q = 0; q < t->text.size(); q++) {
                    const unsigned char ch = (unsigned char)t->text[q];
                    if ((ch & 0xC0) != 0x80) { if (n >= maxChars - 2) break; n++; }
                    cut += t->text[q];
                }
                t->text = (maxChars >= 3) ? cut + ".." : std::string();
            }
        }
        t->Resize(contentW);
        t->width += closeW;
        t->sx = cx; t->sy = y + (height - t->height);
        cx += t->width + gapGS;
    }
    plus->sx = cx; plus->sy = y + (height - plus->height) / 2;
}
int ViewportTabStrip::TabAt(int mx, int my, bool* onClose) const {
    if (onClose) *onClose = false;
    for (size_t i = 0; i < tabs.size(); i++) {
        const Tab* t = tabs[i];
        if (mx >= t->sx && mx < t->sx + t->width && my >= y && my < y + height) {
            if (onClose && owner && owner->Count() > 1) {
                const int cs = CloseSize();
                const int cx0 = t->sx + t->width - gapGS - cs;
                if (mx >= cx0 - gapGS) *onClose = true;   // (la cruz, con un poco de margen para el dedo)
            }
            return (int)i;
        }
    }
    return -1;
}
bool ViewportTabStrip::OnPlus(int mx, int my) const {
    return plus && mx >= plus->sx && mx < plus->sx + plus->width && my >= y && my < y + height;
}
// ARRASTRAR: se agarra al apretar (LayoutTabsClick) y la tira se queda con el mouse hasta soltar
void ViewportTabStrip::DragStart(int i, int mx) {
    dragIndex = i; dragStartX = mx; dragging = false;
    barFocusIndex = i;
    viewPortActive = this; ViewPortClickDown = true;   // (los movimientos y el soltar vienen a la tira)
}
void ViewportTabStrip::mouse_button_up(int button) {
    (void)button;
    const bool was = (dragIndex >= 0);
    dragIndex = -1; dragging = false;
    if (!was) return;
    ViewPortClickDown = false;
    if (owner) barFocusIndex = owner->active;
    g_redraw = true;
}
void ViewportTabStrip::event_mouse_motion(int mx, int my) {
    Layout();
    if (dragIndex >= 0 && owner) {
        if (!leftMouseDown) { mouse_button_up(1); return; }   // (se solto afuera y el soltar no llego)
        if (!dragging && (mx - dragStartX > 6 * GlobalScale || dragStartX - mx > 6 * GlobalScale)) dragging = true;
        if (dragging) {
            // cruzo el CENTRO de la vecina: cambian de lugar (la que se arrastra sigue al mouse de pestania en pestania)
            if (dragIndex + 1 < (int)tabs.size() && mx > tabs[(size_t)dragIndex + 1]->sx + tabs[(size_t)dragIndex + 1]->width / 2) {
                owner->Move(dragIndex, dragIndex + 1); dragIndex++; barFocusIndex = dragIndex; Layout();
            } else if (dragIndex > 0 && mx < tabs[(size_t)dragIndex - 1]->sx + tabs[(size_t)dragIndex - 1]->width / 2) {
                owner->Move(dragIndex, dragIndex - 1); dragIndex--; barFocusIndex = dragIndex; Layout();
            }
            g_redraw = true;
        }
        return;
    }
    bool onClose = false;
    const int i = TabAt(mx, my, &onClose);
    const int hc = onClose ? i : -1;
    bool changed = (hc != hoverClose);
    hoverClose = hc;
    for (size_t k = 0; k < tabs.size(); k++) { const bool h = ((int)k == i); if (tabs[k]->hover != h) { tabs[k]->hover = h; changed = true; } }
    const bool hp = OnPlus(mx, my);
    if (plus->hover != hp) { plus->hover = hp; changed = true; }
    if (changed) g_redraw = true;
}
void ViewportTabStrip::Render() {
    if (width <= 0 || height <= 0) return;
    Layout();
    const int glY = W3dScreenHeight - y - height;
    gfx::Enable(gfx::ScissorTest);
    gfx::Scissor(x, glY, width, height);
    gfx::Viewport(x, glY, width, height);
    gfx::MatrixMode(gfx::Projection); gfx::LoadIdentity();
    gfx::Ortho(0, width, height, 0, -1, 1);
    gfx::MatrixMode(gfx::ModelView); gfx::LoadIdentity();
    gfx::Disable(gfx::DepthTest); gfx::Disable(gfx::Lighting); gfx::Disable(gfx::Fog); gfx::Disable(gfx::CullFace);
    gfx::DisableArray(gfx::NormalArray); gfx::DisableArray(gfx::ColorArray);
    gfx::EnableArray(gfx::VertexArray); gfx::EnableArray(gfx::TexCoordArray);
    gfx::Enable(gfx::Texture2D); gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    if (!Textures.empty() && Textures[0]) gfx::BindTexture(Textures[0]->iID);
    // el FONDO: el color de la barra de menu de los viewports (las pestanias se funden con la de abajo)
    const float* bg = ColorList[static_cast<int>(ColorID::background)];
    gfx::ClearColor(bg[0], bg[1], bg[2], 1.0f);
    gfx::Clear(gfx::ColorBuffer);
    {
        Card fondo(NULL, width, height);
        SetColorID(ColorID::gray);
        fondo.RenderObject(false);
    }
    // (sin linea oscura abajo ni entre las pestanias -pedido del duenio, 2026-11-29-: lo que separa la tira del contenido
    //  es el borde del propio contenido, y la pestania activa lo corta: queda pegada, como una carpeta)
    const float* white = ColorList[static_cast<int>(ColorID::white)];
    const float* grayUI = ColorList[static_cast<int>(ColorID::grayUI)];
    const float* gray = ColorList[static_cast<int>(ColorID::gray)];
    const float* back = ColorList[static_cast<int>(ColorID::background)];
    const float* accent = ColorList[static_cast<int>(ColorID::accent)];
    const float* black = ColorList[static_cast<int>(ColorID::black)];
    const bool focused = owner && owner->ContentFocused();
    const int keyboardFocus = viewPortActive == this ? barFocusIndex : -1;
    for (size_t i = 0; i < tabs.size(); i++) {
        Tab* t = tabs[i];
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)(t->sx - x), (GLfloat)(t->sy - y), 0);
        {   // el CUERPO: la activa, el gris de la barra (el mismo del contenido); las otras, mas oscuras (el mouse las aclara)
            float r, g, b;
            if (t->active) { r = gray[0]; g = gray[1]; b = gray[2]; }
            else {
                r = (gray[0] + back[0]) * 0.5f; g = (gray[1] + back[1]) * 0.5f; b = (gray[2] + back[2]) * 0.5f;
                if (t->hover || (int)i == dragIndex) { r += (gray[0] - r) * 0.5f; g += (gray[1] - g) * 0.5f; b += (gray[2] - b) * 0.5f; }
            }
            const int h = t->active ? t->height : t->height - GlobalScale;
            gfx::PushMatrix();
            if (!t->active) gfx::Translatef(0, (GLfloat)GlobalScale, 0);
            t->card->Resize(t->width, h);
            gfx::Color4f(r, g, b, 1.0f);
            t->card->RenderObjectTab();
            // el CONTORNO solo en la activa: el color del borde del contenido (VERDE si es el viewport activo), asi sus
            // lados siguen en el borde de abajo
            if (t->active || (int)i == keyboardFocus) {
                const float* c = focused || (int)i == keyboardFocus ? accent : black;
                gfx::Color4f(c[0], c[1], c[2], 1.0f);
                t->card->RenderBorderTab();
            }
            gfx::PopMatrix();
        }
        {   // el icono y el nombre
            gfx::PushMatrix();
            gfx::Translatef((GLfloat)gapGS, 0, 0);
            const float* c = (t->active || t->hover) ? white : grayUI;
            gfx::Color4f(c[0], c[1], c[2], 1.0f);
            if (t->icon >= 0) {
                gfx::PushMatrix();
                gfx::Translatef(0, (GLfloat)((t->height - IconSizeGS) / 2), 0);
                W3dDrawStrip4(IconMesh, IconsUV[(size_t)t->icon]->uvs);
                gfx::PopMatrix();
                gfx::Translatef((GLfloat)(IconSizeGS + gapGS), 0, 0);
            }
            if (!t->text.empty()) {
                gfx::Translatef(0, (GLfloat)((t->height - LetterHeightGS) / 2), 0);
                RenderBitmapText(t->text, textAlign::left, t->width - gapGS * 2);
            }
            gfx::PopMatrix();
        }
        // la CRUZ (cerrar), a la derecha adentro de la pestania (no con una sola: siempre queda una)
        if (owner && owner->Count() > 1) {
            const int cs = CloseSize();
            gfx::Translatef((GLfloat)(t->width - gapGS - cs), (GLfloat)((t->height - cs) / 2), 0);
            const float* c = ((int)i == hoverClose) ? white : grayUI;
            gfx::Color4f(c[0], c[1], c[2], 1.0f);
            W3dDrawStrip4(IconMesh, IconsUV[static_cast<size_t>(IconType::close)]->uvs);
        }
        gfx::PopMatrix();
    }
    // el "+": otra pestania
    gfx::PushMatrix();
    gfx::Translatef((GLfloat)(plus->sx - x), (GLfloat)(plus->sy - y), 0);
    const float* savedBorder = plus->borderColor;
    if (keyboardFocus == (int)tabs.size()) plus->borderColor = accent;
    plus->Render();
    plus->borderColor = savedBorder;
    gfx::PopMatrix();
    gfx::Disable(gfx::ScissorTest);
}

// ------------------------------------------------------------------------------------------- el contenedor ----
ViewportTabs::ViewportTabs(ViewportBase* first) : ViewportColumn(NULL, NULL, 0.0f), active(0) {
    childA = new ViewportTabStrip(this);
    childB = first;
    contents.push_back(NULL);
}
ViewportTabs::ViewportTabs(const std::vector<ViewportBase*>& list, int act) : ViewportColumn(NULL, NULL, 0.0f), active(0) {
    childA = new ViewportTabStrip(this);
    contents = list;
    if (contents.empty()) contents.push_back(NULL);
    if (act < 0 || act >= (int)contents.size()) act = 0;
    active = act;
    childB = contents[(size_t)active];
    contents[(size_t)active] = NULL;
}
ViewportTabs::~ViewportTabs() {
    for (size_t i = 0; i < contents.size(); i++) if (contents[i]) ViewportDeleteTree(contents[i]);
    contents.clear();
}
ViewportBase* ViewportTabs::Content(int i) const {
    if (i < 0 || i >= (int)contents.size()) return NULL;
    return (i == active) ? childB : contents[(size_t)i];
}
int ViewportTabs::StripHeight() const { return UIButtonHeight() + UIBarPadding() * 2 + GlobalScale * 2; }
void ViewportTabs::Resize(int newW, int newH) {
    width = newW; height = newH;
    int sh = StripHeight();
    if (sh > newH) sh = newH;
    if (childA) { childA->x = x; childA->y = y; childA->width = newW; childA->height = sh; childA->Resize(newW, sh); }
    if (childB) { childB->x = x; childB->y = y + sh; childB->width = newW; childB->height = newH - sh; childB->Resize(newW, newH - sh); }
}
static bool TreeHas(ViewportBase* n, ViewportBase* v) {
    if (!n || !v) return false;
    if (n == v) return true;
    if (n->isLeaf()) return false;
    ViewportBase* a = (n->ContainerKind() == 1) ? ((ViewportRow*)n)->childA : ((ViewportColumn*)n)->childA;
    ViewportBase* b = (n->ContainerKind() == 1) ? ((ViewportRow*)n)->childB : ((ViewportColumn*)n)->childB;
    return TreeHas(a, v) || TreeHas(b, v);
}
bool ViewportTabs::ContentFocused() const { return TreeHas(childB, viewPortActive); }
void ViewportTabs::Render() {
    ViewportColumn::Render();   // la tira y el contenido de la pestania activa
    RenderJoin();
}
// LA PESTANIA ACTIVA PEGADA AL CONTENIDO (pedido del duenio, 2026-11-29): debajo de ella, la linea de arriba del borde del
// contenido se tapa con el gris de la barra; los lados de la pestania siguen en ese borde y parecen uno solo. (Tambien
// despues del redibujo de solo las vistas 3D al navegar, W3dViewCacheRender3D: la vista 3D vuelve a dibujar su borde)
void ViewportTabs::RenderJoin() {
    ViewportTabStrip* s = Strip();
    if (!s || !childB || active < 0 || active >= (int)s->tabs.size()) return;
    const Tab* t = s->tabs[(size_t)active];
    const int lw = GlobalScale * LineScaleUI();
    const int x0 = t->sx + lw, w = t->width - lw * 2;
    if (w <= 0) return;
    const int glY = W3dScreenHeight - y - height;
    gfx::Disable(gfx::ScissorTest);
    gfx::Viewport(x, glY, width, height);
    gfx::MatrixMode(gfx::Projection); gfx::LoadIdentity();
    gfx::Ortho(0, width, height, 0, -1, 1);
    gfx::MatrixMode(gfx::ModelView); gfx::LoadIdentity();
    gfx::Disable(gfx::Texture2D); gfx::Disable(gfx::Blend); gfx::Disable(gfx::DepthTest);
    gfx::DisableArray(gfx::TexCoordArray); gfx::DisableArray(gfx::ColorArray); gfx::EnableArray(gfx::VertexArray);
    SetColorID(ColorID::gray);
    Rec2D gap;
    gap.SetSize((GLshort)(x0 - x), (GLshort)(childB->y - y - lw), (GLshort)w, (GLshort)(lw * 2));
    gap.RenderObject(false);
    gfx::Enable(gfx::Texture2D); gfx::EnableArray(gfx::TexCoordArray);
    gfx::Invalidate();
}
void ViewportTabs::Move(int from, int to) {
    const int n = (int)contents.size();
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
    ViewportBase* c = contents[(size_t)from];
    contents.erase(contents.begin() + from);
    contents.insert(contents.begin() + to, c);
    if (active == from) active = to;   // (la de la vista se movio: sigue siendo la misma)
    else if (from < active && to >= active) active--;
    else if (from > active && to <= active) active++;
    g_redraw = true;
}
void ViewportTabs::Activate(int i) {
    if (i < 0 || i >= (int)contents.size() || i == active) return;
    contents[(size_t)active] = childB;
    childB = contents[(size_t)i];
    contents[(size_t)i] = NULL;
    active = i;
    Resize(width, height);
    g_redraw = true;
}
void ViewportTabs::Add(ViewportBase* content) {
    if (!content) return;
    contents.push_back(content);
    Activate((int)contents.size() - 1);
}
bool ViewportTabs::Close(int i) {
    if (i < 0 || i >= (int)contents.size() || contents.size() <= 1) return false;
    if (i == active) Activate(i + 1 < (int)contents.size() ? i + 1 : i - 1);   // (primero se ve otra)
    ViewportBase* gone = contents[(size_t)i];
    contents.erase(contents.begin() + i);
    if (active > i) active--;
    if (gone) ViewportDeleteTree(gone);
    g_redraw = true;
    return true;
}
ViewportBase* ViewportTabs::TakeActive() {
    ViewportBase* c = childB;
    childB = NULL;
    return c;
}
