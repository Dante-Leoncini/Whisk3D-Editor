#ifndef W3D_PEN_H
#define W3D_PEN_H
// ============================================================================
//  W3dPen.h - EL LAPIZ DE LA TABLETA (Wacom y compania): presion, inclinacion y la goma, para el motor de pinceles
//  (edit/BrushEngine.h: BrushPen). SDL2 los trae como un mouse comun, sin presion.
//   - Linux (X11 y XWayland): XInput2, por una conexion propia al servidor X (no toca la de SDL). El lapiz es el
//     dispositivo que tiene el eje "Abs Pressure"; la goma, el que dice "eraser" en el nombre. Se mueve el mouse
//     de verdad -> deja de estar el lapiz.
//   - Las otras plataformas: por ahora nada (el pincel usa la presion de un mouse).
// ============================================================================
struct SDL_Window;
bool W3dPenInit(SDL_Window* window);   // false = no hay como leer un lapiz aca (el editor sigue igual)
void W3dPenPoll();                     // lee lo que llego del lapiz (antes de cada evento del mouse)
void W3dPenShutdown();
#endif
