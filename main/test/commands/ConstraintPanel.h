#pragma once

#include "ViewPorts/Properties.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"

// ============================================================================
//  HERRAMIENTAS COMPARTIDAS de los tests de LA PESTANIA (constab / constipos /
//  conslistanomesh). Los tres necesitan lo mismo: un panel de propiedades que sea el
//  ACTIVO (las acciones de los botones operan sobre PropsActive) y pararlo en una
//  pestania con un objeto elegido.
// ============================================================================
struct W3dConstraintPanel {
    static Properties* Open() {
        Properties* pr = new Properties();
        PropsActive = pr;          // las acciones de los botones operan sobre el panel ACTIVO
        pr->Resize(300, 700);      // Resize llama a UpdateTabs (y mide TODOS los grupos)
        return pr;
    }
    static void Close(Properties* pr) { delete pr; } // el dtor limpia PropsActive si era este
    // deja 'o' como objeto activo y el panel parado en la pestania 'tab'
    static void Stop(Properties* pr, Object* o, int tab) {
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        if (o) { o->Select(); ObjSelects.push_back(o); ActiveObj = o; }
        pr->UpdateTabs(); // al seleccionar otro objeto se restaura primero su pestaña recordada
        pr->activeTab = tab;
        pr->UpdateTabs();
    }
    // el constraint que la 2da tarjeta tiene bindeado en un PropBool (NULL = ninguno)
    static bool BoundA(PropBool* p, const bool* field) { return p && p->value == field; }
    static int ListTop(Properties* pr) {
        pr->propConstraints->open = true;
        pr->Resize(pr->width, pr->height);
        for (int y = pr->y + pr->BarTopOffset(); y < pr->y + pr->height; ++y) {
            int top = 0, h = 0; GroupPropertie* group = NULL;
            if (pr->ListIn(y, &top, &h, &group) == pr->propListConstraints) return top;
        }
        return -1;
    }
    static bool PickFromMenu(const char* label) {
        extern PopupMenu* OpenMenu;
        PopupMenu* menu = OpenMenu;
        if (!menu) return false;
        for (size_t i = 0; i < menu->items.size(); ++i) {
            MenuItem* item = menu->items[i];
            if (item->text != T(label) || (item->gray && !*item->gray)) continue;
            const int id = item->id;
            menu->Close();
            menu->action(id);
            return true;
        }
        menu->Close();
        return false;
    }
    static bool DeleteFromMenu() { return PickFromMenu("Delete"); }
};
