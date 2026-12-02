#include "PhotoTexturePopup.h"
#include "PopUpBase.h"
#include "W3dLang.h"
#include "W3dNotice.h"
#include "app/W3dPhotoCamera.h"
#include "ar/W3dArView.h"
#include "io/GeneratedTexture.h"
#include "io/PhotoTexture.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/draw/glesdraw.h"
#include "WhiskUI/widgets/Button.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "w3dGraphics.h"
#include "w3dTexture.h"
#include <algorithm>
#include <stdio.h>

extern bool g_redraw;

namespace {
namespace gfx = w3dEngine;
enum Control { Cancel, Capture, CameraSize, Aspect, Anchor, OutputSize, Save, SwitchCamera, ControlCount };
const struct AspectRatio { const char* label; int w, h; } ratios[] = {
    {"Original aspect",0,0}, {"1:1",1,1}, {"4:3",4,3}, {"3:4",3,4},
    {"3:2",3,2}, {"2:3",2,3}, {"16:9",16,9}, {"9:16",9,16}
};
const char* const anchors[] = {
    "Top left", "Top", "Top right", "Left", "Center", "Right", "Bottom left", "Bottom", "Bottom right"
};
const int outputEdges[] = {4096, 2048, 1024, 512, 256, 128, 64};

std::string Dimensions(int w, int h) {
    char label[36];
    snprintf(label, sizeof(label), "%d x %d", w, h);
    return label;
}

class PhotoTexturePopup : public PopUpBase {
public:
    PhotoTexturePopup(const std::string& name, PopUpBase* previous, void (*done)(const std::string&));
    ~PhotoTexturePopup();
    void Render() W3D_OVERRIDE;
    bool Click(int mx, int my) W3D_OVERRIDE;
    bool Motion(int mx, int my) W3D_OVERRIDE;
    bool Key(int key) W3D_OVERRIDE;
    void Wheel(int delta) W3D_OVERRIDE;
    void Release() W3D_OVERRIDE;
    void Close() W3D_OVERRIDE;
    void Tick();

private:
    bool Crop(W3dPhotoCrop& crop, int edge) const;
    void Arrange();
    void DrawPreview(int top, int bottom);
    void OpenMenuFor(Control control);
    void Choose(int id);
    void Activate(Control control);
    void MoveFocus(int key);
    void UploadPreview();
    void Stop();
    int session, cameraW, cameraH;
    unsigned int texture;
    int textureW, textureH;
    int previewW, previewH;
    std::vector<unsigned char> previewPixels;
#ifdef W3D_SYMBIAN
    std::vector<unsigned char> previewPOT;
#endif
    int aspect, anchor, edge, selected;
    Control menuControl;
    bool live, taking;
    PopUpBase* previous;
    void (*created)(const std::string&);
    std::string textureName;
    W3dPhotoImage photo;
    Button* buttons[ControlCount];
    PopupMenu menu;
    std::vector<W3dCameraSize> sizes;
};

PhotoTexturePopup* active = NULL;
}

PhotoTexturePopup::PhotoTexturePopup(const std::string& name, PopUpBase* parent, void (*done)(const std::string&))
    : PopUpBase(T("Take photo")), session(0), cameraW(0), cameraH(0), texture(0), textureW(0), textureH(0),
      previewW(0), previewH(0),
      aspect(0), anchor(4), edge(0), selected(Capture), menuControl(Cancel),
      live(W3dCameraLiveInEditor()), taking(false), previous(parent), created(done), textureName(name) {
    x = y = 0;
    menu.closeFar = false;
    for (int i = 0; i < ControlCount; ++i) {
        const int icon = i == Capture ? (int)IconType::camera : i == SwitchCamera ? (int)IconType::reload : -1;
        buttons[i] = new Button(i == Cancel ? T("Cancel") : i == Save ? T("Create") : "", icon, false);
        buttons[i]->centered = true;
        if (i >= CameraSize && i <= OutputSize) buttons[i]->dropdown = buttons[i]->caretMenu = true;
    }
    buttons[Capture]->help = "Take photo";
    buttons[SwitchCamera]->help = "Switch camera";
    session = W3dCameraOpen();
}
PhotoTexturePopup::~PhotoTexturePopup() {
    Stop();
    for (int i = 0; i < ControlCount; ++i) delete buttons[i];
}

void PhotoTexturePopup::Stop() {
    W3dCameraClose(session);
    session = 0;
    if (texture) gfx::DeleteTexture(texture);
    texture = 0;
    textureW = textureH = 0;
    std::vector<unsigned char>().swap(previewPixels);
#ifdef W3D_SYMBIAN
    std::vector<unsigned char>().swap(previewPOT);
#endif
    photo.Clear();
}
void PhotoTexturePopup::Close() {
    menu.Close();
    Stop();
    if (PopUpActive == this) PopUpActive = previous;
    g_redraw = true;
}
bool PhotoTexturePopup::Crop(W3dPhotoCrop& c, int maxEdge) const {
    return W3dPhotoMakeCrop(photo.Width(), photo.Height(), ratios[aspect].w, ratios[aspect].h, anchor, maxEdge, c);
}
void PhotoTexturePopup::UploadPreview() {
    int w = previewW, h = previewH;
    if (previewPixels.empty() || w < 1 || h < 1 || previewPixels.size() != (size_t)w * h * 4) return;
    const unsigned char* pixels = &previewPixels[0];
#ifdef W3D_SYMBIAN
    // ES 1.1 may require power-of-two textures. Resample while keeping the image's display aspect.
    w = h = 1;
    while (w < previewW) w *= 2;
    while (h < previewH) h *= 2;
    if (w != previewW || h != previewH) {
        previewPOT.resize((size_t)w * h * 4);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const size_t from = ((size_t)(y * previewH / h) * previewW + x * previewW / w) * 4;
            const size_t to = ((size_t)y * w + x) * 4;
            std::copy(pixels + from, pixels + from + 4, &previewPOT[to]);
        }
        pixels = &previewPOT[0];
    }
#endif
    if (texture && w == textureW && h == textureH) {
        gfx::UpdateRGBA(texture, 0, 0, w, h, pixels, false);
    } else {
        const unsigned int id = gfx::UploadRGBA(pixels, w, h, true, false, false, false);
        if (!id) return;
        if (texture) gfx::DeleteTexture(texture);
        texture = id;
        textureW = w;
        textureH = h;
    }
    previewPixels.clear();
}
void PhotoTexturePopup::Tick() {
    W3dCameraEvent event;
    if (!session || !W3dCameraPoll(session, event)) return;
    g_redraw = true;
    if (event.status == W3dCameraPreview) {
        cameraW = event.cameraWidth;
        cameraH = event.cameraHeight;
        previewW = event.width;
        previewH = event.height;
        previewPixels.swap(event.bytes);
        return;
    }
    if (event.status == W3dCameraSwitchFailed) {
        Notify(T("Could not switch camera"), true);
        return;
    }
    W3dCameraClose(session);
    session = 0;
    menu.Close();
    taking = false;
    if (event.status == W3dCameraPicture && photo.Load(event.bytes, event.width, event.height, event.rotation)) {
        W3dPhotoCrop thumb;
        if (Crop(thumb, 512)) {
            previewW = thumb.outWidth;
            previewH = thumb.outHeight;
            photo.Pixels(thumb, previewPixels);
        }
        selected = OutputSize;
        return;
    }
    if (event.status != W3dCameraCanceled) {
        Notify(T(event.status == W3dCameraDenied ? "Camera permission was denied" : "Could not capture photo"), true);
    }
    Close();
}

void PhotoTexturePopup::Arrange() {
    const int w = MenuScreenW, h = MenuScreenH, gap = gapGS;
    popUpWindow->Resize(w, h);
    const bool finished = photo.Width() > 0;
    buttons[Capture]->visible = !finished && live;
    buttons[CameraSize]->visible = !finished && live && cameraW > 0 && !taking;
    buttons[SwitchCamera]->visible = !finished && live && cameraW > 0 && !taking && W3dCameraCanSwitch(session);
    buttons[Aspect]->visible = buttons[OutputSize]->visible = buttons[Save]->visible = finished;
    buttons[Anchor]->visible = finished && aspect != 0;
    if (!buttons[selected]->visible) selected = finished ? OutputSize : live ? Capture : Cancel;
    buttons[CameraSize]->text = Dimensions(cameraW, cameraH);
    if (finished) {
        W3dPhotoCrop c;
        Crop(c, edge);
        buttons[Aspect]->text = ratios[aspect].w ? ratios[aspect].label : T(ratios[aspect].label);
        buttons[Anchor]->text = T(anchors[anchor]);
        buttons[OutputSize]->text = Dimensions(c.outWidth, c.outHeight);
    }
    for (int i = 0; i < ControlCount; ++i) {
        Button& b = *buttons[i];
        const int maxW = i == CameraSize ? std::min(w - 2 * gap, 128 * GlobalScale) :
            i == Capture || i == SwitchCamera ? std::min(UIButtonHeight() * 2, (w - 4 * gap) / 3) :
            i == Aspect || i == Anchor || i == OutputSize ? (w - 4 * gap) / 3 :
            std::min((w - 4 * gap) / 3, 120 * GlobalScale);
        b.Resize(maxW);
        b.sx = i == Cancel || i == Aspect ? gap :
               i == Save || i == Anchor || i == SwitchCamera ? w - b.width - gap :
               (w - b.width) / 2;
        b.sy = i == CameraSize ? gap : h - b.height - gap;
        if (i == Aspect || i == Anchor || i == OutputSize) b.sy -= b.height + gap;
        b.focusMenu = selected == i;
    }
}
void PhotoTexturePopup::DrawPreview(int top, int bottom) {
    if (!texture || bottom <= top || (photo.Width() == 0 && cameraW == 0)) return;
    W3dPhotoCrop crop = {0, 0, previewW, previewH, previewW, previewH};
    const bool finished = photo.Width() > 0;
    if (finished && !Crop(crop, edge)) return;
    const float sw = (float)(finished ? photo.Width() : previewW);
    const float sh = (float)(finished ? photo.Height() : previewH);
    const float scale = std::min((float)MenuScreenW / crop.width, (float)(bottom - top) / crop.height);
    const float w = crop.width * scale, h = crop.height * scale;
    const float x0 = (MenuScreenW - w) * 0.5f, y0 = top + ((bottom - top) - h) * 0.5f;
    const float x1 = x0 + w, y1 = y0 + h;
    const float u0 = crop.x / sw, v0 = crop.y / sh;
    const float u1 = (crop.x + crop.width) / sw, v1 = (crop.y + crop.height) / sh;
    const GLshort pos[] = {(GLshort)x0,(GLshort)y0, (GLshort)x1,(GLshort)y0,
                           (GLshort)x0,(GLshort)y1, (GLshort)x1,(GLshort)y1};
    const GLfloat uv[] = {u0,v0,u1,v0,u0,v1,u1,v1};
    gfx::Color4f(1, 1, 1, 1);
    gfx::BindTexture(texture);
    gfx::TexWrap(false);
    W3dDrawStrip4(pos, uv);
}
void PhotoTexturePopup::Render() {
    Tick();
    if (PopUpActive != this) return;
    Arrange();
    initView();
    gfx::ClearColor(0, 0, 0, 1);
    gfx::Clear(gfx::ColorBuffer);
    gfx::DisableArray(gfx::ColorArray);
    gfx::MixTexturesOff();
    gfx::TexEnvReplace(false);
    UploadPreview();
    const bool finished = photo.Width() > 0;
    DrawPreview(buttons[CameraSize]->visible ? buttons[CameraSize]->sy + buttons[CameraSize]->height + gapGS : 0,
                (finished ? buttons[Aspect]->sy : buttons[Cancel]->sy) - gapGS);
    if (!texture || taking || (!finished && cameraW == 0)) {
        gfx::PushMatrix();
        gfx::Translatef(0, MenuScreenH / 2, 0);
        SetColorID(ColorID::white, 1.0f);
        RenderBitmapText(T(taking ? "Capturing photo" : "Opening camera"), textAlign::center, MenuScreenW);
        gfx::PopMatrix();
    }
    for (int i = 0; i < ControlCount; ++i) {
        Button& b = *buttons[i];
        if (!b.visible) continue;
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)b.sx, (GLfloat)b.sy, 0);
        b.Render();
        gfx::PopMatrix();
    }
    if (menu.open) menu.Render();
    endView();
}

void PhotoTexturePopup::OpenMenuFor(Control control) {
    menu.Clear();
    menuControl = control;
    if (control == CameraSize) {
        menu.title = T("Camera resolution");
        W3dCameraSizes(cameraW, cameraH, sizes);
        for (size_t i = 0; i < sizes.size(); ++i)
            menu.Add(Dimensions(sizes[i].width, sizes[i].height), (int)i)->green =
                sizes[i].width == cameraW && sizes[i].height == cameraH;
    } else if (control == Aspect) {
        menu.title = T("Aspect ratio");
        for (unsigned i = 0; i < sizeof(ratios) / sizeof(ratios[0]); ++i) {
            W3dPhotoCrop c;
            if (W3dPhotoMakeCrop(photo.Width(), photo.Height(), ratios[i].w, ratios[i].h, anchor, 0, c))
                menu.Add(ratios[i].w ? ratios[i].label : T(ratios[i].label), (int)i)->green = aspect == (int)i;
        }
    } else if (control == Anchor) {
        menu.title = T("Crop position");
        for (int i = 0; i < 9; ++i) menu.Add(T(anchors[i]), i)->green = anchor == i;
    } else {
        menu.title = T("Texture resolution");
        W3dPhotoCrop original;
        if (!Crop(original, 0)) return;
        menu.Add(std::string(T("Original size")) + "  " + Dimensions(original.width, original.height), 0)->green = edge == 0;
        for (unsigned i = 0; i < sizeof(outputEdges) / sizeof(outputEdges[0]); ++i) {
            W3dPhotoCrop c;
            if (outputEdges[i] < std::max(original.width, original.height) && Crop(c, outputEdges[i]))
                menu.Add(Dimensions(c.outWidth, c.outHeight), outputEdges[i])->green = edge == outputEdges[i];
        }
    }
    if (menu.items.empty()) return;
    const Button& button = *buttons[control];
    menu.Open(button.sx, button.sy + button.height, MenuScreenW, MenuScreenH);
    if (menu.y < button.sy) menu.y = std::max(0, button.sy - menu.height);
    menu.selectIndex = 0;
    for (size_t i = 0; i < menu.items.size(); ++i)
        if (menu.items[i]->green) { menu.selectIndex = (int)i; break; }
    menu.EnsureVisible();
}
void PhotoTexturePopup::Choose(int id) {
    if (id < 0) return;
    switch (menuControl) {
        case CameraSize:
            if (id < (int)sizes.size()) W3dCameraSetSize(session, sizes[id].width, sizes[id].height);
            break;
        case Aspect: aspect = id; break;
        case Anchor: anchor = id; break;
        case OutputSize: edge = id; break;
        default: break;
    }
}
void PhotoTexturePopup::Activate(Control control) {
    if (control == Cancel) Close();
    else if (control == Capture) {
        if (session && cameraW > 0 && texture && !taking) { taking = true; W3dCameraCapture(session); }
    } else if (control == SwitchCamera) {
        if (W3dCameraSwitch(session)) {
            cameraW = cameraH = 0;
            previewPixels.clear();
            selected = Capture;
        }
    } else if (control == Save) {
        W3dPhotoCrop c;
        if (!Crop(c, edge)) return;
        std::vector<unsigned char> pixels;
        photo.Pixels(c, pixels);
        std::string msg;
        const std::string path = W3dCreateTextureProjectFromPixels(textureName, pixels, c.outWidth, c.outHeight, false, msg);
        if (path.empty()) { Notify(T(msg.c_str()), true); return; }
        PopUpBase::Close();
        Stop();
        if (created) created(path);
    } else if (buttons[control]->visible) OpenMenuFor(control);
    g_redraw = true;
}
bool PhotoTexturePopup::Click(int mx, int my) {
    if (menu.open) Choose(menu.Click(mx, my));
    else {
        for (int i = 0; i < ControlCount; ++i) {
            if (buttons[i]->visible && buttons[i]->Contains(mx, my)) {
                selected = i;
                Activate((Control)i);
                break;
            }
        }
    }
    g_redraw = true;
    return true;
}
bool PhotoTexturePopup::Motion(int mx, int my) {
    if (menu.open) {
        if (MenuScrollDragActive()) MenuScrollDragMove(my);
        else menu.MouseMove(mx, my);
    } else {
        for (int i = 0; i < ControlCount; ++i) buttons[i]->hover = buttons[i]->visible && buttons[i]->Contains(mx, my);
    }
    g_redraw = true;
    return true;
}
void PhotoTexturePopup::Wheel(int delta) { if (menu.open) { menu.Wheel(delta); g_redraw = true; } }
void PhotoTexturePopup::Release() { if (MenuScrollDragActive()) MenuScrollDragRelease(); }
void PhotoTexturePopup::MoveFocus(int key) {
    const bool horizontal = key == LayoutKey::Left || key == LayoutKey::Right;
    const int sign = key == LayoutKey::Left || key == LayoutKey::Up ? -1 : 1;
    const Button& current = *buttons[selected];
    int nearest = selected, distance = MenuScreenW + MenuScreenH;
    for (int i = 0; i < ControlCount; ++i) {
        const Button& b = *buttons[i];
        if (!b.visible) continue;
        const int dx = b.sx + b.width / 2 - current.sx - current.width / 2;
        const int dy = b.sy - current.sy;
        if (horizontal ? dy != 0 || sign * dx <= 0 : sign * dy <= 0) continue;
        // In the other row, stay as close as possible to the current column.
        const int d = dx < 0 ? -dx : dx;
        if (d < distance || (d == distance && i == Save)) { nearest = i; distance = d; }
    }
    selected = nearest;
}
bool PhotoTexturePopup::Key(int key) {
    const bool confirm = key == LayoutKey::Enter || key == LayoutKey::Accept;
    if (menu.open) {
        if (key == LayoutKey::Up) menu.button_up();
        else if (key == LayoutKey::Down) menu.button_down();
        else if (confirm) Choose(menu.Enter());
        else if (key == LayoutKey::Cancel) menu.Close();
    } else {
        Arrange();
        if (key == LayoutKey::Cancel) Close();
        else if (confirm && buttons[selected]->visible) Activate((Control)selected);
        else if (key == LayoutKey::Left || key == LayoutKey::Right || key == LayoutKey::Up || key == LayoutKey::Down) {
            MoveFocus(key);
        }
    }
    g_redraw = true;
    return true;
}

void OpenPhotoTexturePopup(const std::string& name, PopUpBase* previous, void (*created)(const std::string&)) {
    W3dArStop();
    if (active) { active->Close(); delete active; }
    active = new PhotoTexturePopup(name, previous, created);
    PopUpActive = active;
    g_redraw = true;
}
void W3dPhotoTextureTick() {
    if (!active) return;
    if (PopUpActive != active) { active->Close(); delete active; active = NULL; }
    else active->Tick();
}
void W3dPhotoTextureCancel() { if (active) active->Close(); }
bool W3dPhotoTextureActive() { return active && PopUpActive == active; }
