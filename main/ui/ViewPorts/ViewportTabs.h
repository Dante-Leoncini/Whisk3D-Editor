#ifndef W3D_VIEWPORT_TABS_H
#define W3D_VIEWPORT_TABS_H
// ============================================================================
//  ViewportTabs.h - EL MODO PESTANIAS de un viewport (pedido del duenio, 2026-11-29).
//
//  Un lugar del layout con VARIAS pestanias: arriba la tira (el color de la barra de menu, las pestanias pegadas al
//  contenido como las de Propiedades: el icono del tipo de viewport, su nombre si entra y la cruz para cerrarla, y un
//  "+" para abrir otra eligiendo el tipo) y abajo el contenido de la pestania ACTIVA. Las otras quedan VIVAS en
//  memoria, tal cual estaban (su vista, su scroll, lo que se estaba haciendo): pasar de Propiedades al editor UV o al
//  timeline no obliga a reconfigurar nada. En el telefono la zona de abajo arranca con Timeline / Propiedades /
//  Outliner (activa Propiedades).
//
//  El contenido de una pestania puede ser un viewport o una division (fila / columna) entera, y un viewport de esa
//  division puede tener SUS propias pestanias.
//
//  POR QUE ES UNA COLUMNA: todo el editor recorre el arbol del layout como filas y columnas (childA / childB; mas de
//  cien recorridos). El contenedor de pestanias ES una ViewportColumn: childA = la tira (una hoja de tipo 10) y
//  childB = el contenido de la pestania activa. Asi cada recorrido (dibujar, encontrar el viewport bajo el mouse, el
//  primer 3D, guardar el texto del layout...) lo entiende sin cambios, y solo ve lo que esta a la vista. Las pestanias
//  minimizadas viven aparte ('contents'), fuera del arbol.
//
//  C++03 (compila en Symbian). Comentarios sin acentos.
// ============================================================================
#include "ViewPorts/ViewPorts.h"
#include <vector>
#include <string>

class Tab;
class Button;
class ViewportTabs;

// LA TIRA de las pestanias: la hoja de arriba del contenedor. Las dibuja y es la que recibe sus clicks
class ViewportTabStrip : public ViewportBase {
    public:
        ViewportTabs* owner;
        std::vector<Tab*> tabs;   // un widget por pestania (se rearman en cada Layout)
        Button* plus;             // abrir otra pestania (el menu de los tipos)
        int hoverClose;           // la cruz bajo el mouse (-1 = ninguna)
        // ARRASTRAR una pestania la cambia de lugar (en vivo, cruzando el centro de la de al lado)
        int  dragIndex;           // la que se agarro (-1 = ninguna)
        int  dragStartX;
        bool dragging;            // ya se movio lo suficiente (no fue un click)
        void DragStart(int i, int mx);
        explicit ViewportTabStrip(ViewportTabs* o);
        ~ViewportTabStrip();
        int ViewportKind() const W3D_OVERRIDE { return 10; }
        void Render() W3D_OVERRIDE;
        void event_mouse_motion(int mx, int my) W3D_OVERRIDE;
        void mouse_button_up(int button) W3D_OVERRIDE;
        // el lugar de cada pestania (en pantalla) y de su cruz; el del "+"
        void Layout();
        int  TabAt(int mx, int my, bool* onClose) const;   // -1 = ninguna
        bool OnPlus(int mx, int my) const;
        int  CloseSize() const;   // el lado de la cruz
};

class ViewportTabs : public ViewportColumn {
    public:
        std::vector<ViewportBase*> contents;   // una por pestania; la ACTIVA esta en childB (su lugar aca queda en NULL)
        int active;
        explicit ViewportTabs(ViewportBase* first);
        ViewportTabs(const std::vector<ViewportBase*>& list, int act);
        ~ViewportTabs();   // libera las pestanias minimizadas (la tira y la activa las libera ViewportDeleteTree)
        bool IsTabs() const W3D_OVERRIDE { return true; }
        void Resize(int newW, int newH) W3D_OVERRIDE;
        void Render() W3D_OVERRIDE;   // la tira, el contenido, y la pestania activa PEGADA al contenido (encima de su borde)
        bool ContentFocused() const;  // el viewport activo esta en la pestania de la vista (su borde, verde)
        void RenderJoin();            // tapa el borde de arriba del contenido debajo de la pestania activa (ver Render)
        int  Count() const { return (int)contents.size(); }
        ViewportBase* Content(int i) const;      // el contenido de la pestania i (la activa: childB)
        ViewportTabStrip* Strip() const { return (ViewportTabStrip*)childA; }
        int  StripHeight() const;
        // las operaciones CRUDAS (sin re-escanear el layout: eso lo hace LayoutInput, ver LayoutTabs*)
        void Activate(int i);                    // la pestania i pasa a ser la de abajo
        void Add(ViewportBase* content);         // una pestania nueva al final, ya activa
        bool Close(int i);                       // la libera (no la ultima); false = no se pudo
        void Move(int from, int to);             // la cambia de lugar (arrastrarla); la activa sigue siendo la misma
        ViewportBase* TakeActive();              // suelta el contenido activo (para quitar el modo pestanias)
};

// el nombre y el icono de una pestania (el del viewport, o el del primero de una division)
std::string ViewportTabLabel(ViewportBase* content);
int ViewportTabIcon(ViewportBase* content);

// ---- las acciones (LayoutInput.cpp): re-escanean el layout, dejan activo el viewport que corresponde ----
void LayoutTabsActivate(ViewportTabs* t, int i);
void LayoutTabsClose(ViewportTabs* t, int i);
void LayoutTabsOpenAddMenu(ViewportTabs* t, int x, int y);   // el "+": el menu de los tipos de viewport
bool LayoutTabsClick(ViewportBase* strip, int mx, int my);    // un click/toque sobre la tira
ViewportTabs* LayoutTabsOf(ViewportBase* v);                  // el contenedor del que v es el contenido directo, o NULL
void LayoutTabsToggle(ViewportBase* v);                       // el tilde "Modo pestanias" del menu de la esquina

#endif // W3D_VIEWPORT_TABS_H
