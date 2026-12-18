// ===================================================================================================
//  NOTIFICACIONES (toasts). Extraido de LayoutInput.cpp (Fase 2 del reorg). Ver Notifications.h.
//  Es una HOJA: todo el editor llama Notify(), pero esto no llama nada del resto de LayoutInput.
// ===================================================================================================
#include "WhiskUI/text/font.h"   // UTF8_Largo
#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "W3dLang.h"   // T(): los textos salen en el idioma del sistema
#include "Undo.h" // Ctrl+Z: capturar modo / seleccion
#include "ViewPorts/PopUp/ConfirmPopup.h" // OpenConfirmDelete (popup de confirmar borrado)
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/PoseTransform.h" // Pose Mode transform (extraido a su propio archivo)
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Outliner.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Timeline.h"
#include "WhiskUI/draw/glesdraw.h"
#include "WhiskUI/draw/rectangle.h" // el velo del modo foco
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Materials.h" // Material (mat->texture) para el dropdown "Texture" del UV editor
#include "objects/Textures.h"  // Texture (path) para las etiquetas del dropdown
#include "objects/EditMesh.h"
#include "objects/Light.h"
#include "objects/Camera.h"
#include "objects/Empty.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h" // InsertKeyframeSkeleton (Pose Mode: Insert Keyframe)
#include "objects/Instance.h"
#include "objects/Collection.h"
#include "objects/ObjectMode.h"
#include "edit/Modifier.h" // ModifierType::Mirror + target (regen de mirrors al mover objetos)
#include "objects/Primitives.h"
#include "variables.h"
#include "render/RenderOptions.h" // g_currentFps
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/PopUp/RedoMeshPanel.h"
#include "WhiskUI/widgets/card.h"        // tarjeta de las notificaciones
#include "WhiskUI/text/bitmapText.h"  // texto de las notificaciones
#include "WhiskUI/draw/icons.h"       // iconos notifOk / notifError
#include "WhiskUI/theme/colors.h"     // ColorID
#include "w3dlog.h"         // las notificaciones tambien van al log
#include "ViewPorts/Notifications.h"
#include <algorithm>

// ====================================================================
//  NOTIFICACIONES (toasts) — alineadas con el log. Tarjetas abajo a la izquierda
//  encima de la barra de herramientas. Las operaciones en curso se mantienen hasta que terminan.
// ====================================================================
struct Notif {
    std::string msg;
    bool error;
    bool hint;            // cartel-tutorial (azul, persistente)
    float ttl;            // segundos restantes; <= 0 = persistente
    int rx, ry, rw, rh;   // rect calculado al render
    int xx, xy, xw, xh;   // rect de la 'x' (cerrar)
};
static std::vector<Notif> gNotifs;
static Notif progress;
void NotifyProgress(const std::string& msg) {
    if (progress.msg == msg) return;
    progress.msg = msg;
    progress.hint = true;
    g_redraw = true;
}
bool NotificationsVisible() { return !progress.msg.empty() || !gNotifs.empty(); }
static Card* gNotifCard = NULL;
static int  gNotifMx = -1, gNotifMy = -1; // mouse (para el hover de la 'x')
static bool gNotifOverX = false;          // estaba sobre alguna 'x' el frame previo

void Notify(const std::string& msg, bool error) {
    // tambien al log de diagnostico (y a la Consola: los errores en rojo, para leerlos si el cartel ya se fue)
    if (error) w3dLogE(msg.c_str()); else w3dLog(msg.c_str());
    Notif n; n.msg = msg; n.error = error; n.hint = false;
    // TODAS las plataformas: se auto-cierran con un timer (como Symbian). El error dura mas para alcanzar
    // a leerlo. Ademas se pueden cerrar tocando el mensaje (NotificationsClick). (exito 6s, error 10s).
    n.ttl = error ? 10.0f : 6.0f;
    n.rx=n.ry=n.rw=n.rh=n.xx=n.xy=n.xw=n.xh=0;
    gNotifs.insert(gNotifs.begin(), n); // el NUEVO arriba de todo
    if (gNotifs.size() > 8) gNotifs.pop_back();
    g_redraw = true;
}

// cartel-tutorial (azul, persistente): reemplaza el hint anterior. Lo usa el modo guiado de
// "Pick Shortest Path" para ir pidiendo "click the first..." / "...the second...".
void NotifyHint(const std::string& msg) {
    for (size_t i=0;i<gNotifs.size();) { if (gNotifs[i].hint) gNotifs.erase(gNotifs.begin()+i); else i++; }
    Notif n; n.msg = msg; n.error = false; n.hint = true; n.ttl = 0.0f;
    n.rx=n.ry=n.rw=n.rh=n.xx=n.xy=n.xw=n.xh=0;
    gNotifs.insert(gNotifs.begin(), n);
    g_redraw = true;
}
void NotifyHintClear() {
    bool had = false;
    for (size_t i=0;i<gNotifs.size();) { if (gNotifs[i].hint) { gNotifs.erase(gNotifs.begin()+i); had=true; } else i++; }
    if (had) g_redraw = true;
}

bool NotificationVisible(const std::string& text) {
    if (!progress.msg.empty() && progress.msg.find(text) != std::string::npos) return true;
    for (size_t i = 0; i < gNotifs.size(); i++)
        if (!gNotifs[i].hint && gNotifs[i].msg.find(text) != std::string::npos) return true;
    return false;
}
void NotificationsClear() {
    if (!gNotifs.empty()) g_redraw = true;
    gNotifs.clear();
}

void NotificationsTick(float dt) {
    // (un cuadro BLOQUEADO -un render, una carga: mas de un segundo- no se come el cartel de golpe: alcanza a leerse
    // despues. Un cuadro lento normal -el N95 con una escena pesada- cuenta entero: si no, los carteles duraban
    // muchisimo y mientras hay uno el editor se redibuja sin parar)
    if (dt > 1.0f) dt = 0.0f;
    bool hasTimer = false;
    for (size_t i = 0; i < gNotifs.size(); ) {
        // Los avisos normales expiran. Los hints quedan visibles hasta cerrarlos.
        if (!gNotifs[i].hint && gNotifs[i].ttl > 0.0f) {
            gNotifs[i].ttl -= dt;
            if (gNotifs[i].ttl <= 0.0f) { gNotifs.erase(gNotifs.begin()+i); g_redraw = true; continue; }
            hasTimer = true;
        }
        i++;
    }
    if (hasTimer) g_redraw = true; // seguir renderizando para que corra el timer
}

static bool NotifCloseHit(const Notif& n, int mx, int my) {
    return mx >= n.xx && mx < n.xx + n.xw && my >= n.xy && my < n.xy + n.xh;
}

// El cuerpo de un hint deja pasar el toque para que el usuario pueda seguir usando la herramienta.
bool NotificationsClick(int mx, int my) {
    for (size_t i = 0; i < gNotifs.size(); i++) {
        Notif& n = gNotifs[i];
        const bool body = !n.hint && mx >= n.rx && mx < n.rx + n.rw &&
                          my >= n.ry && my < n.ry + n.rh;
        if (body || NotifCloseHit(n, mx, my)) {
            gNotifs.erase(gNotifs.begin()+i); g_redraw = true; return true;
        }
    }
    return false;
}

// mouse sobre las notifs: guarda la pos para el hover de la 'x' (gray->blanca).
// Solo re-renderiza al entrar/salir de una 'x' (no en cada pixel de movimiento).
void NotificationsMotion(int mx, int my) {
    gNotifMx = mx; gNotifMy = my;
    bool over = false;
    for (size_t i = 0; i < gNotifs.size(); i++) {
        Notif& n = gNotifs[i];
        if (NotifCloseHit(n, mx, my)) { over = true; break; }
    }
    if (over != gNotifOverX) { gNotifOverX = over; g_redraw = true; }
}

// envuelve un texto a <= maxLin lineas de a lo sumo 'cpl' caracteres (fuente monoespaciada). Corta por
// palabras; una palabra mas larga que la linea se parte. Si no entra todo, la ultima linea termina en "..."
static std::vector<std::string> NotifWrap(const std::string& s, int cpl, int maxLin){
    std::vector<std::string> out;
    if (cpl < 1) cpl = 1;
    if (maxLin < 1) maxLin = 1;
    std::vector<std::string> words; std::string w;
    for (size_t i = 0; i < s.size(); i++){
        char c = s[i];
        if (c == ' ' || c == '\n' || c == '\t'){ if (!w.empty()){ words.push_back(w); w.clear(); } }
        else w += c;
    }
    if (!w.empty()) words.push_back(w);
    std::string cur; bool cut = false;
    for (size_t wi = 0; wi < words.size() && !cut; wi++){
        std::string word = words[wi];
        while ((int)word.size() > cpl){                 // palabra mas larga que la linea: partirla
            if (!cur.empty()){ out.push_back(cur); cur.clear(); }
            if ((int)out.size() >= maxLin){ cut = true; break; }
            out.push_back(word.substr(0, cpl));
            word = word.substr(cpl);
        }
        if (cut) break;
        if (cur.empty()) cur = word;
        else if ((int)(cur.size() + 1 + word.size()) <= cpl) cur += " " + word;
        else {
            out.push_back(cur); cur.clear();
            if ((int)out.size() >= maxLin){ cut = true; break; }
            cur = word;
        }
    }
    if (!cut && !cur.empty() && (int)out.size() < maxLin) out.push_back(cur);
    else if (!cur.empty()) cut = true; // quedo texto sin colocar -> se trunco
    if (cut && !out.empty()){          // marcar el recorte con "..."
        std::string& last = out.back();
        int room = cpl - 3; if (room < 0) room = 0;
        if ((int)last.size() > room) last = last.substr(0, room);
        last += "...";
    }
    if (out.empty()) out.push_back("");
    return out;
}

// Si el aviso cruza una toolbar visible, devuelve el borde superior de esa barra.
static int NotifToolbarTop(const ViewportBase* vp, int left, int right, int top, int bottom) {
    if (!vp || right <= vp->x || left >= vp->x + vp->width ||
        bottom <= vp->y || top >= vp->y + vp->height) return bottom;
    if (vp->ContainerKind() == 1) {
        const ViewportRow* row = static_cast<const ViewportRow*>(vp);
        return (std::min)(NotifToolbarTop(row->childA, left, right, top, bottom),
                        NotifToolbarTop(row->childB, left, right, top, bottom));
    }
    if (vp->ContainerKind() == 2) {
        const ViewportColumn* col = static_cast<const ViewportColumn*>(vp);
        return (std::min)(NotifToolbarTop(col->childA, left, right, top, bottom),
                        NotifToolbarTop(col->childB, left, right, top, bottom));
    }
    if (vp->ToolbarVisible() && !vp->ToolButtons.empty()) {
        const int toolbarTop = vp->y + vp->height - vp->ToolbarHeight();
        return (std::min)(toolbarTop, bottom);
    }
    return bottom;
}

void NotificationsRender(int screenW, int screenH) {
    { extern void W3dHelpRender(int, int); W3dHelpRender(screenW, screenH); }   // (el cartelito de los iconos: encima de todo)
    if (!NotificationsVisible()) return;
    if (!gNotifCard) gNotifCard = new Card(NULL, 10, 10);

    w3dEngine::Viewport(0, 0, screenW, screenH);
    w3dEngine::Disable(w3dEngine::ScissorTest);
    w3dEngine::MatrixMode(w3dEngine::Projection); w3dEngine::LoadIdentity();
    w3dEngine::Ortho(0, screenW, screenH, 0, -1, 1);
    w3dEngine::MatrixMode(w3dEngine::ModelView); w3dEngine::LoadIdentity();
    w3dEngine::Disable(w3dEngine::DepthTest); w3dEngine::Disable(w3dEngine::Lighting); w3dEngine::Disable(w3dEngine::Fog);
    w3dEngine::Enable(w3dEngine::Blend); w3dEngine::BlendAlpha();
    w3dEngine::EnableArray(w3dEngine::VertexArray); w3dEngine::EnableArray(w3dEngine::TexCoordArray);
    w3dEngine::DisableArray(w3dEngine::NormalArray);
    if (!Textures.empty()) w3dEngine::BindTexture(Textures[0]->iID);

    const float* gray   = ColorList[static_cast<int>(ColorID::gray)];
    const float* accent = ColorList[static_cast<int>(ColorID::accent)];
    const float* white  = ColorList[static_cast<int>(ColorID::white)];
    const float red[3]  = { 0.92f, 0.28f, 0.24f };
    const float blue[3] = { 0.30f, 0.60f, 0.95f }; // hint (tutorial)

    const int margin = gapGS * 2;
    const int pad    = gapGS;
    const int lineH  = RowHeightGS;   // alto de cada linea de texto
    int yBottom = screenH - margin;

    const int count = (int)gNotifs.size();
    for (int i = count - (progress.msg.empty() ? 1 : 0); i >= 0; --i) {
        const bool pinned = i == count;
        const int xBtnW = pinned ? 0 : RowHeightGS;
        Notif& n = pinned ? progress : gNotifs[i];
        const float* col = n.error ? red : (n.hint ? blue : accent);
        int textW  = UTF8_Length(n.msg) * CharacterWidthGS;
        int maxCardW = screenW - margin*2;
        int cardW  = pad + IconSizeGS + gapGS + textW + pad + xBtnW;
        bool wrap = false;
        if (cardW > maxCardW){ cardW = maxCardW; wrap = true; } // no cabe en 1 linea -> envolver
#ifdef W3D_SYMBIAN
        cardW = maxCardW; wrap = true;                          // N95: ancho COMPLETO (poca resolucion)
#endif
        int txtMax = cardW - pad - IconSizeGS - gapGS - pad - xBtnW;
        // hasta 3 lineas: un mensaje largo NUNCA se recorta a media palabra sin avisar
        std::vector<std::string> lines;
        if (wrap && CharacterWidthGS > 0) lines = NotifWrap(n.msg, txtMax / CharacterWidthGS, 3);
        else lines.push_back(n.msg);
        int nlin  = (int)lines.size(); if (nlin < 1) nlin = 1;
        int cardH = lineH * nlin + pad * 2;

        const int x = margin;
        for (;;) {
            const int toolbarTop = NotifToolbarTop(rootViewport, x, x + cardW, yBottom - cardH, yBottom);
            if (toolbarTop == yBottom) break;
            yBottom = toolbarTop - gapGS;
        }
        const int y = yBottom - cardH;
        n.rx=x; n.ry=y; n.rw=cardW; n.rh=cardH;

        // fondo + borde de color
        w3dEngine::Enable(w3dEngine::Texture2D);
        w3dEngine::PushMatrix(); w3dEngine::Translatef((GLfloat)x, (GLfloat)y, 0);
        gNotifCard->Resize(cardW, cardH);
        w3dEngine::Color4f(gray[0], gray[1], gray[2], 0.96f);  gNotifCard->RenderObject(false);
        w3dEngine::Color4f(col[0], col[1], col[2], 1.0f);      gNotifCard->RenderBorder(false);
        w3dEngine::PopMatrix();

        // icono (tinte rojo/verde) a la izquierda, alineado con la PRIMERA linea
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(x + pad), (GLfloat)(y + pad + (lineH - IconSizeGS)/2), 0);
        w3dEngine::Color4f(col[0], col[1], col[2], 1.0f);
        int icon = pinned ? (int)IconType::clock : n.error ? (int)IconType::notifError : (int)IconType::notifOk;
        W3dDrawStrip4(IconMesh, IconsUV[icon]->uvs);
        w3dEngine::PopMatrix();

        // texto (1 a 3 lineas)
        w3dEngine::Color4f(white[0], white[1], white[2], 1.0f);
        for (int L = 0; L < nlin; L++){
            w3dEngine::PushMatrix();
            w3dEngine::Translatef((GLfloat)(x + pad + IconSizeGS + gapGS), (GLfloat)(y + pad + L*lineH), 0);
            RenderBitmapText(lines[L], textAlign::left, txtMax);
            w3dEngine::PopMatrix();
        }

        yBottom = y - gapGS;
        if (pinned) continue;
        n.xx = x + cardW - pad - xBtnW;
        n.xy = y;
        n.xw = xBtnW + pad;
        n.xh = lineH + pad;
        const float* closeColor = NotifCloseHit(n, gNotifMx, gNotifMy) ? accent : white;
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)(n.xx + (xBtnW - IconSizeGS) / 2),
                              (GLfloat)(y + pad + (lineH - IconSizeGS) / 2), 0);
        w3dEngine::Color4f(closeColor[0], closeColor[1], closeColor[2], 1.0f);
        W3dDrawStrip4(IconMesh, IconsUV[(int)IconType::close]->uvs);
        w3dEngine::PopMatrix();
    }
}
