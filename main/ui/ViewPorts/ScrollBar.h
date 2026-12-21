#ifndef SCROLLBAR_H
#define SCROLLBAR_H

#ifdef _WIN32
#ifndef W3D_SYMBIAN
    #include <windows.h>
#endif
#endif

#ifdef W3D_SYMBIAN
    #include <GLES/gl.h>
    extern bool middleMouseDown; // shims de variables.h (glesdraw.cpp)
    extern bool MouseWheel;
#else
    #include <GL/gl.h>
    #include <SDL2/SDL.h>
#endif

#include "ViewPorts.h"

// -----------------------------
// Scrollable
// -----------------------------
class Scrollable {
    public:
        int PosX, PosY;          // (inicializados en el ctor: C++03)
        int MaxPosX, MaxPosY;
        bool scrollX, scrollY;
        bool mouseOverScrollY, mouseOverScrollX;
        bool mouseOverScrollYpress, mouseOverScrollXpress;

        int scrollBottomOffset; // espacio fijo debajo del área desplazable
        int scrollTopOffset; // alto reservado arriba (barra de botones)
        float scrollPosFactor, scrollDragFactor;
        float scrollPosFactorX, scrollDragFactorX;

        ViewportBase* viewPortActive;

        int scrollRight, scrollBottom;
        int scrollThumbHeight, scrollThumbWidth;
        bool touchElastic;
        float touchPosX, touchPosY;

        // ------------------ Constructor ------------------
        Scrollable();

        // ------------------ Funciones ------------------
        void ScrollY(int dy);
        void ScrollX(int dx);
        void ScrollByTouch(int dx, int dy, bool elastic = false);
        bool TouchOverscrolled() const;
        void SnapTouchScroll();
        bool TickTouchBounce(float elapsedMs);
        // un click en el RIEL (fuera del agarre): el agarre salta ahi (su centro bajo el puntero). myLocal: la y del
        // click adentro del viewport; alto: el alto del viewport. Despues se sigue arrastrando como siempre
        void TeleportY(int myLocal, int height);
        void ScrollMouseOver(ViewportBase* current, int mx, int my);
        void ResizeScrollbar(int width, int height, int MaxX, int MaxY,
                             int topOffset = 0);
        void DrawScrollbar(ViewportBase* current);
};

#endif