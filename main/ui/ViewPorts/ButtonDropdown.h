#ifndef W3D_BUTTON_DROPDOWN_H
#define W3D_BUTTON_DROPDOWN_H

class Button;
class PopupMenu;

// Las propiedades invocan acciones sin argumentos tanto con el puntero como con Enter.
// La posición del clic solo es válida durante el despacho de ese evento.
class ButtonDropdownClick {
public:
    explicit ButtonDropdownClick(int screenX);
    ~ButtonDropdownClick();
private:
    int previousX;
    ButtonDropdownClick(const ButtonDropdownClick&);
    ButtonDropdownClick& operator=(const ButtonDropdownClick&);
};

void OpenButtonDropdown(PopupMenu& menu, const Button& button);

#endif
