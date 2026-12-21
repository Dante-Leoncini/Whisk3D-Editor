#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "ViewPorts/ScrollBar.h"
#include "WhiskUI/draw/glesdraw.h"
#include <algorithm>
#include <cmath>

// ------------------ Constructor ------------------
Scrollable::Scrollable()
    : PosX(0), PosY(0), MaxPosX(100), MaxPosY(0),
      scrollX(false), scrollY(false),
      mouseOverScrollY(false), mouseOverScrollX(false),
      mouseOverScrollYpress(false), mouseOverScrollXpress(false),
      scrollPosFactor(0.0f), scrollDragFactor(0.0f),
      scrollPosFactorX(0.0f), scrollDragFactorX(0.0f),
      viewPortActive(NULL)
{
    scrollTopOffset = scrollBottomOffset = 0;
    scrollRight = scrollBottom = scrollThumbHeight = scrollThumbWidth = 0;
    touchElastic = false; touchPosX = touchPosY = 0.0f;
}

// ------------------ Scroll Y ------------------
void Scrollable::ScrollY(int dy){
    if (touchElastic) SnapTouchScroll();
    // mouseOverScrollYpress: el drag AGARRADO sigue valiendo aunque el cursor se
    // salga unos pixeles de la barra (7px de ancho) mientras el boton siga apretado
    if (leftMouseDown && (mouseOverScrollY || mouseOverScrollYpress)) {
        PosY -= dy * scrollDragFactor;
        if (PosY > 0){PosY = 0;}
        if (MaxPosY > PosY){PosY = MaxPosY;}
    }
    else if (middleMouseDown || MouseWheel) {
        PosY += dy;
        if (PosY > 0){PosY = 0;}
        if (MaxPosY > PosY){PosY = MaxPosY;}
    }
    //std::cout << "ScrollY: " << dy << std::endl;
    //std::cout << "ahora PosX: " << PosX << " PosY: " << PosY << std::endl;
}

// ------------------ Scroll X ------------------
void Scrollable::ScrollX(int dx){
    if (touchElastic) SnapTouchScroll();
    if (leftMouseDown && mouseOverScrollX) {
        PosX += dx * scrollDragFactorX;
        if (PosX > 0) PosX = 0;
        if (MaxPosX > PosX) PosX = MaxPosX;
    }
    else if (middleMouseDown) {
        PosX += dx;
        if (PosX > 0) PosX = 0;
        if (MaxPosX > PosX) PosX = MaxPosX;
    }
}

// ------------------ Scroll por TOUCH (arrastrar el contenido con el dedo, 1:1) ------------------
static int ScrollPixel(float pos) { return (int)floorf(pos + 0.5f); }
static float ScrollBound(float pos, int minimum) { return (std::max)((float)minimum, (std::min)(0.0f, pos)); }
static float ScrollOvershoot() { return (RowHeightGS + gapGS) * 0.65f; }
void Scrollable::ScrollByTouch(int dx, int dy, bool elastic){
    if (!elastic) {
        SnapTouchScroll();
        PosY = (int)ScrollBound((float)PosY + dy, MaxPosY);
        PosX = (int)ScrollBound((float)PosX + dx, MaxPosX);
        return;
    }
    if (!touchElastic || ScrollPixel(touchPosX) != PosX || ScrollPixel(touchPosY) != PosY) {
        touchPosX = (float)PosX; touchPosY = (float)PosY;
    }
    touchElastic = true;
    touchPosY = scrollY ? W3dElasticScrollBy(touchPosY, (float)dy, (float)MaxPosY, 0.0f, ScrollOvershoot()) : 0.0f;
    touchPosX = scrollX ? W3dElasticScrollBy(touchPosX, (float)dx, (float)MaxPosX, 0.0f, ScrollOvershoot()) : 0.0f;
    PosY = ScrollPixel(touchPosY); PosX = ScrollPixel(touchPosX);
}
bool Scrollable::TouchOverscrolled() const {
    return touchElastic && (touchPosY != ScrollBound(touchPosY, MaxPosY) || touchPosX != ScrollBound(touchPosX, MaxPosX));
}
void Scrollable::SnapTouchScroll() {
    PosY = (int)ScrollBound((float)PosY, MaxPosY);
    PosX = (int)ScrollBound((float)PosX, MaxPosX);
    touchElastic = false;
}
bool Scrollable::TickTouchBounce(float elapsedMs) {
    if (!touchElastic) return false;
    if (ScrollPixel(touchPosX) != PosX || ScrollPixel(touchPosY) != PosY) {
        // Un cambio de foco/seleccion pudo mover el panel durante el retorno.
        SnapTouchScroll(); return false;
    }
    const float targetY = ScrollBound(touchPosY, MaxPosY), targetX = ScrollBound(touchPosX, MaxPosX);
    touchPosY = W3dElasticScrollReturn(touchPosY, targetY, elapsedMs);
    touchPosX = W3dElasticScrollReturn(touchPosX, targetX, elapsedMs);
    PosY = ScrollPixel(touchPosY); PosX = ScrollPixel(touchPosX);
    if (touchPosY == targetY && touchPosX == targetX) { SnapTouchScroll(); return false; }
    return true;
}

void Scrollable::TeleportY(int myLocal, int heightVp){
    if (touchElastic) SnapTouchScroll();
    if (!scrollY || MaxPosY >= 0 || scrollDragFactor <= 0.0f) return;
    const float height = (float)(heightVp - scrollTopOffset - scrollBottomOffset);
    const float range  = (float)(-MaxPosY) / scrollDragFactor;   // lo que recorre el agarre
    const float length = height - range;                     // el largo del agarre
    const float up = (float)(-PosY) * scrollPosFactor;       // donde esta ahora
    const float y = (float)(myLocal - scrollTopOffset);
    if (y >= up && y <= up + length) return;              // (sobre el agarre: se arrastra desde donde esta)
    float newValue = y - length * 0.5f;
    if (newValue < 0.0f) newValue = 0.0f;
    if (newValue > range) newValue = range;
    PosY = -(int)(newValue * scrollDragFactor);
    if (PosY > 0) PosY = 0;
    if (MaxPosY > PosY) PosY = MaxPosY;
}

// ------------------ Mouse Over ------------------
void Scrollable::ScrollMouseOver(ViewportBase* current, int mx, int my){
    // (mx, my vienen LOCALES al viewport)
    int barXStart = scrollRight - W3dScrollbarWidth(true);
    int barXEnd   = scrollRight;
    int barYStart = borderGS + GlobalScale + scrollTopOffset;
    int barYEnd   = current->height - scrollBottomOffset - borderGS - GlobalScale;

    mouseOverScrollY = scrollY &&
        (mx >= barXStart && mx <= barXEnd) &&
        (my >= barYStart && my <= barYEnd);

    // la barra HORIZONTAL (abajo): mismo hover-agrandar que la vertical
    int hYStart = scrollBottom - W3dScrollbarWidth(true);
    int hYEnd   = scrollBottom;
    mouseOverScrollX = scrollX && !mouseOverScrollY &&
        (my >= hYStart && my <= hYEnd) &&
        (mx >= borderGS && mx < barXStart);
}

// ------------------ Resize Scrollbar ------------------
void Scrollable::ResizeScrollbar(int width, int height, int MaxX, int MaxY,
                                 int topOffset){
    // la barra de botones de arriba achica el area visible y corre el
    // tope superior de la barra de scroll
    scrollTopOffset = topOffset;
    height = height > scrollBottomOffset ? height - scrollBottomOffset : 0;
    int barHeight = height > topOffset ? height - topOffset : 0;
    MaxPosX = -MaxX + width - borderGS*2;
    MaxPosY = MaxY + barHeight - borderGS*2;

    if (MaxPosY > 0) MaxPosY = 0;
    if (MaxPosX > 0) MaxPosX = 0;
    scrollY = (MaxPosY < 0);
    scrollX = (MaxPosX < 0);
    if (touchElastic && (ScrollPixel(touchPosX) != PosX || ScrollPixel(touchPosY) != PosY)) SnapTouchScroll();
    if (touchElastic) {
        // Un relayout no corta el rebote; si el contenido se achica, acotar el exceso al nuevo limite.
        touchPosY = scrollY ? W3dElasticScrollBy(touchPosY, 0.0f, (float)MaxPosY, 0.0f, ScrollOvershoot()) : 0.0f;
        touchPosX = scrollX ? W3dElasticScrollBy(touchPosX, 0.0f, (float)MaxPosX, 0.0f, ScrollOvershoot()) : 0.0f;
        PosY = ScrollPixel(touchPosY); PosX = ScrollPixel(touchPosX);
    } else SnapTouchScroll();

    int limit = borderGS + GlobalScale*5 + borderGS;

    // la VERTICAL llega siempre hasta el borde inferior; la HORIZONTAL
    // es la que cede la esquina (no llega al borde derecho si hay
    // barra vertical, para no pisarla)
    int areaScroll = borderGS + W3dScrollbarWidth(true) + 2 * GlobalScale;
    int widthH = (std::max)(0, width - (scrollY ? areaScroll : 0)); // recorrido horizontal

    // --- Scroll vertical ---
    float scrollHeight = 0.0f;
    if (scrollY) {
        float totalHeight = (float)(barHeight - MaxPosY);
        scrollHeight = barHeight * ((float)barHeight / totalHeight);
        if (scrollHeight < limit) scrollHeight = limit;
        if (scrollHeight > barHeight) scrollHeight = (float)barHeight;

        float rangeContent = -MaxPosY;
        float rangeScroll = barHeight - scrollHeight;
        scrollPosFactor = rangeScroll / rangeContent;
        scrollDragFactor = rangeScroll > 0 ? rangeContent / rangeScroll : 0;
    } else {
        scrollHeight = (float)barHeight;
        scrollPosFactor = 0;
        scrollDragFactor = 1;
    }

    // --- Scroll horizontal ---
    float scrollWidthGlobal = 0.0f;
    if (scrollX) {
        float totalWidth = (float)(width - MaxPosX);
        float scrollWidth = widthH * ((float)width / totalWidth);
        if (scrollWidth < limit) scrollWidth = (float)limit;
        if (scrollWidth > widthH) scrollWidth = (float)widthH;

        float rangeContentX = -MaxPosX;
        float rangeScrollX = widthH - scrollWidth;
        scrollPosFactorX = rangeScrollX / rangeContentX;
        scrollDragFactorX = rangeScrollX > 0.0f ? rangeContentX / rangeScrollX : 0.0f;

        scrollWidthGlobal = scrollWidth;
    } else {
        scrollWidthGlobal = (float)widthH;
        scrollPosFactorX = 0.0f;
        scrollDragFactorX = 1.0f;
    }

    // El ancho se dibuja desde este mismo borde en ambos estados.
    scrollRight = width - GlobalScale - borderGS;
    scrollBottom = height - GlobalScale - borderGS;
    scrollThumbHeight = (int)scrollHeight - 2 * (borderGS + GlobalScale);
    scrollThumbWidth = (int)scrollWidthGlobal - 2 * (borderGS + GlobalScale);
}

// ------------------ Dibujar Scrollbar ------------------
void Scrollable::DrawScrollbar(ViewportBase* current){
    if (scrollY) {
        const int pos = PosY > 0 ? 0 : PosY < MaxPosY ? MaxPosY : PosY;
        const int top = scrollTopOffset + borderGS + GlobalScale + (int)(-pos * scrollPosFactor);
        W3dDrawScrollbarThumb(scrollRight, top, scrollThumbHeight, false, mouseOverScrollY, mouseOverScrollYpress);
    }
    if (scrollX) {
        const int pos = PosX > 0 ? 0 : PosX < MaxPosX ? MaxPosX : PosX;
        const int left = borderGS + GlobalScale + (int)(-pos * scrollPosFactorX);
        W3dDrawScrollbarThumb(scrollBottom, left, scrollThumbWidth, true, mouseOverScrollX, mouseOverScrollXpress);
    }
}
