#ifndef CIRCLESELECT_H
#define CIRCLESELECT_H
// ============================================================================
//  CircleSelect.h - EL PINCEL DE SELECCION (tecla C, como el Circle Select de Blender). Pedido del duenio
//  (2026-11-28): "apretar C y que salga un pincel de seleccion de bordes, caras, vertices y que con la rueda lo puedas
//  agrandar o achicar. mantenes haciendo click y seleccionando y con enter paras".
//
//    C              prende el modo: un CIRCULO sigue al cursor en la vista 3D
//    click y arrastrar  selecciona lo que el circulo toca a su paso (Modo Edicion: vertices, aristas o caras segun el
//                   modo de seleccion; Modo Objeto: los objetos). Shift + click: DESELECCIONA a su paso
//    rueda / + -    agranda o achica el circulo (el tamanio se recuerda para la proxima vez)
//    Enter / Esc / click derecho   termina
//  Suma a lo que ya estaba elegido (nunca deselecciona nada solo). Cada trazo es un paso de Ctrl+Z (Modo Edicion).
//  Usa las MISMAS reglas que la caja de la B (edit/BoxSelect.h, Pick3D.cpp): sin Rayos X solo agarra lo que se ve.
//  C++03 (compila en Symbian). Comentarios sin acentos.
// ============================================================================

bool CircleSelectActive();                      // el modo esta prendido (el circulo sigue al cursor)
bool CircleSelectPainting();                    // con el boton apretado: seleccionando
void CircleSelectStart(int mx, int my);         // la C (coords de PANTALLA)
void CircleSelectEnd();                         // Enter / Esc / click derecho
void CircleSelectWheel(float steps);            // la rueda: + agranda, - achica
void CircleSelectMove(int mx, int my);          // el cursor; apretado, selecciona por donde pasa
void CircleSelectDown(int mx, int my, bool deselect);
void CircleSelectUp();
int  CircleSelectRadius();                      // en pixeles de pantalla
void CircleSelectDraw(int vpX, int vpY);        // el circulo (2D local del viewport; lo llama la vista 3D activa)

// (Pick3D.cpp) aplica UN toque del pincel en (x, y) de pantalla con radio r: suma (o saca, deselect) lo que el circulo
// toca. 'stroke' = es el primero del trazo (toma la foto del Ctrl+Z)
void CircleSelectApply3D(int x, int y, int r, bool deselect, bool stroke);
#endif // CIRCLESELECT_H
