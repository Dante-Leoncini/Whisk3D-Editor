#ifndef W3D_VIEWPORT_DRAWING_H
#define W3D_VIEWPORT_DRAWING_H

class ViewportBase;

// Limpia el panel, activa su recorte y prepara coordenadas 2D en píxeles.
// Devuelve el borde inferior en coordenadas gráficas para recortes adicionales.
int BeginViewport2D(const ViewportBase& viewport);

#endif
