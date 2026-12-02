# Modos de pintura

> [!NOTE]
> Los tres modos de pintura son **solo para mallas 3D**: no aparecen con cámaras, luces, esqueletos, curvas ni elementos 2D. Mientras se pinta, el click no cambia la selección; para pintar otro objeto se lo elige en el Outliner.

## Lo común a los tres

| Función | Descripción | Cómo se usa |
|---|---|---|
| Pintar | Pinta solo las caras de frente que se ven (con Rayos X, también las de atrás). Cada trazo es un paso de deshacer. | Click y arrastrar |
| Radio | El tamaño del pincel en píxeles. Al cambiarlo aparece un círculo en el centro de la vista con el tamaño real. | Barra arrastrable sobre la barra de herramientas, o **Shift + arrastrar** de costado sobre la vista (el círculo queda donde se apretó) |
| Valor | La intensidad del pincel. | Barra arrastrable |
| Caída | Cómo se suaviza el borde del pincel; se puede dibujar una curva propia. | Botón de caída |
| Vista (táctil) | Prendido: el dedo navega. Apagado: el dedo pinta. | Botón con forma de monitor |

## Lo oculto en Modo Edición

Lo que se ocultó en Modo Edición (<kbd>H</kbd>) sigue oculto al pintar: no se ve ni se pinta, así se trabaja cómodo sobre lo demás. El **ojo** de la barra de abajo (cerrado, de fábrica) lo muestra: abierto, lo oculto se ve y se puede pintar.

## Pintura de pesos

Pinta cuánto influye un hueso en cada vértice (azul = nada, rojo = todo). Es lo que hace que la malla se deforme bien con el esqueleto.

| Función | Descripción |
|---|---|
| Modo del pincel | Sumar (+), Restar (−) o Igualar (=, pone el valor exacto). |
| Grupo de vértices | Qué grupo (hueso) se pinta; se pueden agregar grupos. Si no hay ninguno, el primer trazo crea uno. |
| Marcas | Muestra un cuadradito por vértice; el pincel actúa solo sobre ellos. |
| Solo lo seleccionado | Protege lo no seleccionado (se ve oscurecido). |

## Pintura de vértices

Pinta colores sobre los vértices de una **malla 3D** (no sirve para imágenes ni elementos 2D: para eso está la pintura de textura). Es muy liviana y es la forma recomendada de dar color en el N95.

| Función | Descripción |
|---|---|
| Color | Abre el selector de color (RGB, HSV, hexadecimal o un índice de la paleta). |
| Por vértice / por esquina | Por vértice, el color se comparte entre las caras; por esquina, cada cara puede tener el suyo (bordes duros). |
| Capa de color | Elegir o crear capas de color. |
| Marcas / Solo lo seleccionado | Igual que en pintura de pesos. |

## Pintura de textura

Pinta directamente sobre el objeto 3D y el trazo va a parar a su textura. En este modo la malla se ve **con su textura** aunque la vista esté en Sólido o en Alambre (así se ve lo que se pinta). Con modificadores se pinta lo que se ve: del lado del **espejo** también (las caras reflejadas comparten la textura, así que se pinta en los dos lados a la vez).

| Función | Descripción |
|---|---|
| Textura automática | Si la malla no tiene textura, al primer trazo se crea sola: un material propio, UV automáticas y una imagen de 1024×1024 (256×256 en el N95) del color del material. |
| Color, caída, radio, valor | Como en los otros modos. |
| Pincel | El menú (en la barra de abajo, o el **click derecho** sobre la vista) es una cuadrícula con la vista previa de cada pincel: **Básico**, **Pixel Art** (pinta texels enteros; su tamaño va en la fila del radio), **Clonar** y los grupos de pinceles de MyPaint (lápices, carbonillas, acuarelas…; el lápiz usa la presión y la inclinación). Las vistas previas ocupan memoria solo mientras se pinta. |
| Texel | Muestra el cuadrado exacto (el texel, con perspectiva) que se va a pintar antes de apretar: ideal para pixel art. |
| Clonar | Copia la textura desde otro lugar de ella misma. **Ctrl + click** elige de dónde se copia (en el editor UV, o sobre la malla); el primer trazo fija la distancia y los siguientes la mantienen. En el editor UV se ven dos círculos: el del origen lleva una cruz. Se clona siempre en la imagen, aunque se pinte en el 3D. |
| Stencil | Una imagen encima de la vista, semitransparente, que el pincel pinta **a través**: el color sale de la imagen, no del pincel, y su transparencia recorta. Se elige en la barra de abajo (**Sin stencil** / una cuadrícula con las texturas del proyecto / Cargar imagen…). Queda fija en la pantalla aunque se orbite; mirando **desde la cámara** va pegada a su marco (el zoom y el paneo de la cámara la llevan). Con el tilde de **mover** (la cruz) se mueve, gira y escala: el gizmo o el dedo arrastrándolo (táctil), **G / R / S** en la PC o **1 / 2 / 3** en el N95; sin el tilde queda fija y se pinta. La **mezcla** dice cómo entra su color: Normal, Multiplicar, Oscurecer, Aclarar, Trama, Sumar, Restar o Superponer. Anda en la vista 3D y en el editor UV. |
| Colores | La barra de abajo: el **historial** (los colores usados) o una **paleta** del proyecto. Un click elige; el **click derecho** (o el dedo apretado) abre copiar, pegar, duplicar, **editar** (el selector de color) y borrar. |
| Cuentagotas | Con **Ctrl** apretado, el click toma el color (en cualquier vista). Sobre lo que se pinta (la malla, la imagen del editor UV) toma el color **real de la textura**, sin la luz ni lo que se dibuje encima; en el resto, el de la pantalla. Mientras está armado no se ven el círculo del pincel, el texel ni el velo. Un click simple toma un punto; **apretando y arrastrando** se agranda un círculo (con centro donde se apretó) y se toma el **promedio** de lo que queda adentro, que se va viendo al lado del cursor; al soltar se confirma. El color tomado queda primero en el historial. También está en el selector de color (el botón debajo de la vista previa). Con el pincel Clonar, Ctrl + click es el origen. |
| Selector de color | El **click derecho** sobre el color **actual** (la mitad de abajo de la vista previa) da **Copiar** y **Pegar**; sobre el original, solo Copiar. Usa el mismo portapapeles que los colores de la barra (y el `#RRGGBB` del sistema). |
| Solo lo seleccionado | El botón del rectángulo punteado: el pincel pinta **solo las caras seleccionadas** en Modo Edición; el resto se ve oscurecido (solo donde se ve: lo que tapa otra cara u otro objeto no se oscurece). El espejo sigue a su cara. Anda en la vista 3D y en el editor UV. |
| Pestaña Stencil | En Propiedades, mientras se pinta la textura, aparece la pestaña **Stencil** (icono de textura): la imagen, la mezcla, **Mover** (el gizmo), la posición, el giro en grados, el tamaño, la opacidad con que se ve y **Restablecer**. Sigue al stencil aunque se lo mueva con el gizmo o el teclado. |
| Guardar textura | La pintura vive en memoria hasta que se guarda. El diskette se pone verde si hay cambios sin guardar. Opciones: Guardar, Guardar como…, Guardar en el w3d y Guardar fuera del w3d… |
