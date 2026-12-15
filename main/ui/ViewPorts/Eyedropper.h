#ifndef W3D_EYEDROPPER_H
#define W3D_EYEDROPPER_H
// ============================================================================
//  Eyedropper.h - EL CUENTAGOTAS: toma el color de lo que se ve en Whisk3D (cualquier viewport, la UI, todo)
//
//  - En los modos de PINTURA (Texture Paint y Vertex Paint del 3D, la pintura de textura del editor UV): manteniendo
//    CTRL el mouse se vuelve el cuentagotas. Con Ctrl apretado se puede ir a CUALQUIER viewport: el click no hace
//    nada hasta SOLTARLO, y ahi el color de abajo pasa a ser el del pincel. Mientras se arrastra, al lado del cursor
//    se ve el color que va a tomar.
//  - El boton del cuentagotas del selector arma la muestra. El mouse toma el color al soltar.
//    El dedo y el teclado del telefono fijan un punto, ajustan el radio y confirman aparte.
//  Sobre lo que se PINTA (la malla de la Pintura de Textura, la imagen del editor UV) toma el TEXEL de la textura, tal cual
//  (sin la luz, el filtrado ni las ayudas del cursor); sobre cualquier otra cosa, el pixel del cuadro ya dibujado, justo
//  antes de mostrarlo (EyedropAfterRender). Con el cuentagotas armado no se dibujan el circulo del pincel, el texel ni el
//  velo. Un click toma un punto; apretar y ARRASTRAR agranda un circulo y toma el promedio de adentro.
// ============================================================================
union SDL_Event;
bool EyedropEvent(SDL_Event& event);
bool EyedropFinger(const SDL_Event& event, int x, int y, bool firstFinger);
bool EyedropKey(int key);
bool EyedropHidesPicker();
void EyedropAfterRender(int screenW, int screenH);   // cada cuadro, antes de mostrarlo: lee el pixel y dibuja la muestra
// el boton del selector de color: el proximo click toma el color para 'target' (rgb; el alfa queda) y llama 'done'
void EyedropArmPicker(float* target, void (*done)());
bool EyedropActive();                      // armado (el cursor es el cuentagotas)
bool EyedropPickerArmed();                 // armado por el boton del selector (para pintarlo en verde)
void EyedropCancel();
// (pruebas) el color de la pantalla en (mx, my), ya dibujado
bool EyedropSampleNow(int mx, int my, int screenH, float rgba[4]);
// (pruebas) el ultimo color salio de la TEXTURA (el texel debajo, en la pintura) y no de la pantalla
bool EyedropLastWasTexel();
#endif // W3D_EYEDROPPER_H
