#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "PopUpBase.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropFloat.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "ViewPorts/LayoutInput.h"          // LayoutKey
#include "ViewPorts/TransformUI.h"          // ToolbarUsesTouch
#include "NumPad.h"
#include "WhiskUI/widgets/PopupMenu.h"

PopUpBase* PopUpActive = NULL;

PopUpBase::PopUpBase(const std::string& Name) {
    // (eran inicializadores de clase: C++03)
    name = Name;
    x = 30;
    y = 30;
    popUpWindow = new Card(NULL, 300, 300);
}

PopUpBase::~PopUpBase() {
    delete popUpWindow;
}

bool PopUpBase::Contains(int mx, int my) const {
    return mx >= x && mx < x + popUpWindow->width &&
           my >= y && my < y + popUpWindow->height;
}

void PopUpBase::initView() {
    w3dEngine::MatrixMode(w3dEngine::Projection);
    w3dEngine::LoadIdentity();

    w3dEngine::MatrixMode(w3dEngine::ModelView);
    w3dEngine::LoadIdentity();

    // arbol arriba-izquierda -> GL abajo-izquierda (4 OS)
    const int glY = W3dScreenHeight - y - popUpWindow->height;
    w3dEngine::Enable(w3dEngine::ScissorTest);
    w3dEngine::Scissor(x, glY, popUpWindow->width, popUpWindow->height);
    w3dEngine::Viewport(x, glY, popUpWindow->width, popUpWindow->height);
    w3dEngine::Ortho(0, popUpWindow->width, popUpWindow->height, 0, -1, 1);

    w3dEngine::Disable(w3dEngine::Fog);
    w3dEngine::Disable(w3dEngine::DepthTest);
    w3dEngine::Disable(w3dEngine::CullFace);
    w3dEngine::Disable(w3dEngine::Lighting);
    w3dEngine::Enable(w3dEngine::Texture2D);
    w3dEngine::Enable(w3dEngine::Blend);
    w3dEngine::BlendAlpha();
    w3dEngine::Enable(w3dEngine::ColorMaterial);

    w3dEngine::EnableArray(w3dEngine::VertexArray);
    w3dEngine::EnableArray(w3dEngine::TexCoordArray);
    w3dEngine::DisableArray(w3dEngine::NormalArray);

    w3dEngine::PushMatrix();
}

void PopUpBase::endView() {
    w3dEngine::PopMatrix();
    w3dEngine::Disable(w3dEngine::ScissorTest);
}

void PopUpBase::Render() {}

bool PopUpBase::Click(int mx, int my) {
    return Contains(mx, my);
}

bool PopUpBase::Motion(int mx, int my) {
    return true;
}

bool PopUpBase::Key(int key) {
    return true;
}

void PopUpBase::Release() {}

bool PopUpBase::Dragging() {
    return false;
}

void PopUpBase::Close() {
    if (PopUpActive == this) PopUpActive = NULL;
}

void PopUpBase::CenterForm(int formHeight, bool upperThird, const PopUpBase* ignoredOverlay) {
    x = (MenuScreenW - popUpWindow->width) / 2;
    y = (MenuScreenH - formHeight) / (upperThird ? 3 : 2);
    if (PopUpActive && PopUpActive != this && PopUpActive != ignoredOverlay &&
        PopUpActive->y < y + formHeight + gapGS * 2) {
        y = PopUpActive->y - formHeight - gapGS * 2;
    }
    if (x < gapGS) x = gapGS;
    if (y < gapGS) y = gapGS;
}

void PopUpBase::DrawFormCard(GroupPropertie& form) {
    w3dEngine::PushMatrix();
    form.Render();
    w3dEngine::PopMatrix();
    SetColorID(ColorID::accent, 1.0f);
    form.card->RenderBorder(false);
}

extern bool g_redraw;

NumberFieldDrag::NumberFieldDrag() : field(NULL), moved(false), lastX(0) {}

void NumberFieldDrag::Begin(PropFloat* property, int mx) {
    field = property;
    moved = false;
    lastX = mx;
}

void NumberFieldDrag::Cancel() {
    field = NULL;
    moved = false;
}

bool NumberFieldDrag::HasValue() const {
    return field && field->value;
}

void NumberFieldDrag::StartMovingAt(int mx) {
    moved = true;
    lastX = mx;
}

void NumberFieldDrag::Apply(int mx, float change) {
    StartMovingAt(mx);
    field->Set(*field->value + change);
    g_redraw = true;
}

void NumberFieldDrag::Move(int mx) {
    if (HasValue() && mx != lastX) Apply(mx, (mx - lastX) * field->dragStep);
}

void NumberFieldDrag::MoveWholeSteps(int mx) {
    if (!HasValue()) return;
    const float step = field->dragStep > 0.0f ? field->dragStep : 0.25f;
    const int steps = static_cast<int>((mx - lastX) * step);
    // El desplazamiento se acumula hasta completar un paso entero.
    if (steps != 0) Apply(mx, static_cast<float>(steps));
}

bool NumberFieldDrag::Release() {
    if (!Active()) return false;
    PropFloat* edit = (!moved && HasValue()) ? field : NULL;
    Cancel();
    if (edit) {
        edit->StartEditText();
        if (ToolbarUsesTouch()) KeyboardNumberOpen();
    }
    return true;
}

// ---- CardPanel (ver el .h) ----
CardPanel::CardPanel() : PopUpBase(""), group(NULL) {}
bool CardPanel::Collapsed() { return group && !group->open; }
void CardPanel::Expand(bool open) { if (group) group->open = open; }
void CardPanel::ClickRow(int mx, int my, bool onlyBuild) {
    const int myL = my - y + dz.scroll, lx = mx - x;
    const int index = group->SelectableRowAt(myL);
    if (index < 0) return;
    PropertieBase* p = group->properties[index];
    const PropertyType::Enum type = p->GetType();
    if (type == PropertyType::Float) {
        group->selectIndex = index;
        g_activeTextField = NULL;
        PropFloat* value = static_cast<PropFloat*>(p);
        if (value->arrows) {
            const int left = group->colLabel + 2 * borderGS;
            const int right = left + group->propertiBox->width - bordersGS;
            if (lx >= left && lx < left + RowHeightGS) { if (!onlyBuild) value->button_left(); return; }
            if (lx >= right - RowHeightGS && lx < right) { if (!onlyBuild) value->button_right(); return; }
        }
        numberDrag.Begin(value, mx);
        g_redraw = true;
        return;
    }
    if (onlyBuild) return;
    group->selectIndex = index;
    g_activeTextField = NULL;
    if (type == PropertyType::Bool || type == PropertyType::Button) {
        p->EditPropertie();
    } else if (type == PropertyType::ButtonRow) {
        PropButtonRow* row = static_cast<PropButtonRow*>(p);
        row->Fire(row->CellAtX(lx - 2 * borderGS, group->width));
        return;
    }
    g_redraw = true;
    return;
}
bool CardPanel::Motion(int mx, int my) {
    if (!numberDrag.MovingField() && dz.Move(mx, my)) {
        numberDrag.Cancel();
        g_redraw = true;
        return true;
    }
    if (dz.scrolling || !numberDrag.HasValue()) return true;
    // Esperar un gesto claramente horizontal si el panel también se puede desplazar.
    if (dz.Scrollable() && !numberDrag.MovingField()) {
        const int threshold = 6 * (GlobalScale > 0 ? GlobalScale : 1);
        if (mx - dz.pressX < threshold && dz.pressX - mx < threshold) return true;
        numberDrag.StartMovingAt(mx);
        return true;
    }
    numberDrag.Move(mx);
    return true;
}
void CardPanel::Release() {
    const bool touch = dz.Up();
    if (numberDrag.Release()) return;
    if (touch && dz.Scrollable()) ClickRow(dz.pressX, dz.pressY, false);   // fue un toque: el click de verdad
}
void CardPanel::Wheel(int delta) { dz.Wheel(delta); g_redraw = true; }
bool CardPanel::Dragging() { return numberDrag.Active() || dz.pressed; }
bool CardPanel::KeyRows(int key) {
    const int n = (int)group->properties.size();
    PropertieBase* sel = (group->selectIndex >= 0 && group->selectIndex < n) ? group->properties[group->selectIndex] : NULL;
    switch (key) {
        case LayoutKey::Up:
        case LayoutKey::Down: {
            const int dir = (key == LayoutKey::Down) ? +1 : -1;
            int s = group->selectIndex; if (s < 0) s = (dir > 0) ? -1 : 0;
            for (int k = 0; k < n; k++) { s += dir; if (s < 0) s = n - 1; if (s >= n) s = 0; if (group->properties[s]->Selectable()) break; }
            group->selectIndex = s;
            dz.ToView(group->RowTop(s), group->properties[(size_t)s]->Resize(group->width));   // la fila elegida, a la vista
            break;
        }
        case LayoutKey::Left:
        case LayoutKey::Right:
            if (!sel) break;
            if (sel->GetType() == PropertyType::Float) { PropFloat* pf = static_cast<PropFloat*>(sel); pf->Set(*pf->value + (key == LayoutKey::Right ? pf->fineStep : -pf->fineStep)); }
            else if (sel->GetType() == PropertyType::ButtonRow) { PropButtonRow* row = static_cast<PropButtonRow*>(sel); row->active += (key == LayoutKey::Right) ? 1 : -1; row->ActiveClamp(); }
            else if (sel->GetType() == PropertyType::Bool) sel->EditPropertie();
            break;
        case LayoutKey::Enter:
            if (sel && sel->GetType() == PropertyType::ButtonRow) {
                PropButtonRow* row = static_cast<PropButtonRow*>(sel); row->ActiveClamp();
                if (row->active >= 0 && row->active < (int)row->actions.size() && row->actions[row->active]) row->actions[row->active]();
                return true;
            }
            if (sel && sel->GetType() == PropertyType::Float) static_cast<PropFloat*>(sel)->StartEditText();
            else if (sel) sel->EditPropertie();
            break;
        default: return false;
    }
    g_redraw = true;
    return true;
}
