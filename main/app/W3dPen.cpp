// ============================================================================
//  W3dPen.cpp - el lapiz de la tableta (ver W3dPen.h)
// ============================================================================
#include "app/W3dPen.h"
#include "edit/BrushEngine.h"

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(W3D_SYMBIAN) && !defined(W3D_NO_XINPUT2)
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <string.h>
#include <ctype.h>
#include <vector>
#include <string>
#include "w3dlog.h"

namespace {
struct PenDev {
    int id;
    int vp, vtx, vty;                // que valuador es la presion / la inclinacion x / y (-1 = no tiene)
    double pmin, pmax, txmin, txmax, tymin, tymax;
    double p, tx, ty;                // los ultimos valores (un evento trae solo los que cambiaron)
    bool eraser;
};
Display* gDpy = NULL;
int gXiOpcode = 0;
std::vector<PenDev> gDevs;
std::vector<int> gNotPen;   // los que no son lapiz (el mouse, el touchpad): cuando se mueven, se fue el lapiz

void Scan() {
    gDevs.clear(); gNotPen.clear();
    int n = 0;
    XIDeviceInfo* info = XIQueryDevice(gDpy, XIAllDevices, &n);
    if (!info) return;
    const Atom aP = XInternAtom(gDpy, "Abs Pressure", True);
    const Atom aTX = XInternAtom(gDpy, "Abs Tilt X", True);
    const Atom aTY = XInternAtom(gDpy, "Abs Tilt Y", True);
    for (int i = 0; i < n; i++) {
        const XIDeviceInfo& d = info[i];
        if (d.use != XISlavePointer && d.use != XIFloatingSlave) continue;
        PenDev pd; pd.id = d.deviceid; pd.vp = pd.vtx = pd.vty = -1;
        pd.pmin = 0; pd.pmax = 1; pd.txmin = -64; pd.txmax = 63; pd.tymin = -64; pd.tymax = 63; pd.p = 0; pd.tx = 0; pd.ty = 0;
        for (int c = 0; c < d.num_classes; c++) {
            if (d.classes[c]->type != XIValuatorClass) continue;
            const XIValuatorClassInfo* v = (const XIValuatorClassInfo*)d.classes[c];
            if (aP != None && v->label == aP) { pd.vp = v->number; pd.pmin = v->min; pd.pmax = v->max; }
            else if (aTX != None && v->label == aTX) { pd.vtx = v->number; pd.txmin = v->min; pd.txmax = v->max; }
            else if (aTY != None && v->label == aTY) { pd.vty = v->number; pd.tymin = v->min; pd.tymax = v->max; }
        }
        std::string name = d.name ? d.name : "";
        for (size_t k = 0; k < name.size(); k++) name[k] = (char)tolower((unsigned char)name[k]);
        pd.eraser = name.find("eraser") != std::string::npos;
        if (pd.vp >= 0 && pd.pmax > pd.pmin) gDevs.push_back(pd); else gNotPen.push_back(d.deviceid);
    }
    XIFreeDeviceInfo(info);
    w3dLogf("[lapiz] XInput2: %d dispositivo(s) con presion", (int)gDevs.size());
}
PenDev* Find(int id) {
    for (size_t i = 0; i < gDevs.size(); i++) if (gDevs[i].id == id) return &gDevs[i];
    return NULL;
}
bool Known(int id) {
    if (Find(id)) return true;
    for (size_t i = 0; i < gNotPen.size(); i++) if (gNotPen[i] == id) return true;
    return false;
}
// -1..1 con 1 = 60 grados (como MyPaint) desde los grados del servidor
float Tilt(double v, double mn, double mx) {
    if (mx - mn > 2.0 && mn < 0) { float t = (float)(v / 60.0); return t < -1 ? -1 : (t > 1 ? 1 : t); }   // ya en grados
    if (mx > mn) { float t = (float)((v - mn) / (mx - mn) * 2.0 - 1.0); return t < -1 ? -1 : (t > 1 ? 1 : t); }
    return 0.0f;
}
}

bool W3dPenInit(SDL_Window* window) {
    if (gDpy || !window) return gDpy != NULL;
    SDL_SysWMinfo wm; SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(window, &wm) || wm.subsystem != SDL_SYSWM_X11) return false;   // (Wayland nativo: todavia no)
    gDpy = XOpenDisplay(DisplayString(wm.info.x11.display));
    if (!gDpy) return false;
    int ev = 0, er = 0;
    int major = 2, minor = 2;
    if (!XQueryExtension(gDpy, "XInputExtension", &gXiOpcode, &ev, &er) || XIQueryVersion(gDpy, &major, &minor) != Success) {
        XCloseDisplay(gDpy); gDpy = NULL; return false;
    }
    unsigned char m[XIMaskLen(XI_LASTEVENT)];
    memset(m, 0, sizeof(m));
    XISetMask(m, XI_Motion);
    XIEventMask mask; mask.deviceid = XIAllDevices; mask.mask_len = sizeof(m); mask.mask = m;
    XISelectEvents(gDpy, wm.info.x11.window, &mask, 1);
    XFlush(gDpy);
    Scan();
    return true;
}

void W3dPenPoll() {
    if (!gDpy) return;
    while (XPending(gDpy)) {
        XEvent ev; XNextEvent(gDpy, &ev);
        XGenericEventCookie* c = &ev.xcookie;
        if (c->type != GenericEvent || c->extension != gXiOpcode || !XGetEventData(gDpy, c)) continue;
        if (c->evtype == XI_Motion) {
            const XIDeviceEvent* de = (const XIDeviceEvent*)c->data;
            if (!Known(de->sourceid)) Scan();   // (se enchufo algo)
            PenDev* d = Find(de->sourceid);
            PenState& p = BrushPen();
            if (d) {
                const double* vals = de->valuators.values;
                int k = 0;
                for (int i = 0; i < de->valuators.mask_len * 8; i++) {
                    if (!XIMaskIsSet(de->valuators.mask, i)) continue;
                    const double v = vals[k++];
                    if (i == d->vp) d->p = v; else if (i == d->vtx) d->tx = v; else if (i == d->vty) d->ty = v;
                }
                double pr = (d->p - d->pmin) / (d->pmax - d->pmin);
                p.active = true;
                p.pressure = (float)(pr < 0 ? 0 : (pr > 1 ? 1 : pr));
                p.tiltX = d->vtx >= 0 ? Tilt(d->tx, d->txmin, d->txmax) : 0.0f;
                p.tiltY = d->vty >= 0 ? Tilt(d->ty, d->tymin, d->tymax) : 0.0f;
                p.eraser = d->eraser;
            } else if (p.active) {
                p = PenState();   // se movio el mouse: el lapiz ya no esta
            }
        }
        XFreeEventData(gDpy, c);
    }
}

void W3dPenShutdown() {
    if (gDpy) { XCloseDisplay(gDpy); gDpy = NULL; }
    gDevs.clear(); gNotPen.clear();
}

#else   // las otras plataformas: sin lapiz (por ahora)
bool W3dPenInit(SDL_Window*) { return false; }
void W3dPenPoll() {}
void W3dPenShutdown() {}
#endif
