# Editor UV

Muestra cómo se apoya la textura sobre la malla. Para editar, la malla tiene que estar en **Modo Edición en la Vista 3D**; si no, el editor solo muestra la textura. El modo del Editor UV es propio: no cambia el modo de la Vista 3D. Las herramientas para desplegar y proyectar UVs están en la Vista 3D (Modo Edición, tecla <kbd>U</kbd>).

## Navegación y barra superior

| Función | Descripción | Cómo se usa |
|---|---|---|
| Zoom / Desplazar | Acerca hacia el puntero / mueve la vista. Con dos dedos, el zoom es alrededor de los dedos. | Rueda / botón del medio o flechas; táctil: 1 dedo desplaza, 2 dedos zoom |
| Modo | Modo Objeto, Modo Edición, Pintura de pesos, Editar huesos y Modo Pose (estos dos si la malla tiene esqueleto 2D). Está siempre que haya una malla elegida: el **Modo Objeto** del UV anda con la malla elegida en el Modo Objeto de la Vista 3D; elegir Modo Edición, Pintura de pesos, Editar huesos o Modo Pose pone la malla en Modo Edición. Ninguno la saca. | Botón de modo, <kbd>Tab</kbd> |
| Vértice / Arista / Cara | Qué se selecciona en Modo Edición: tres botones de un click, como en la Vista 3D (el elegido, en verde). | Botones |
| Pivote | Cursor, orígenes individuales o punto medio. | Botón |
| UV | Mover, Rotar, Escalar, Deslizar vértices e Imán. | Menú |
| Vista | Sincronizar selección (la selección UV es la misma que la de la malla), Repetir textura (mosaico), Mostrar chrome UV; qué se ve: la **malla (UV)**, los **esqueletos 2D**, el **cursor 2D** y el **gizmo**; el **Mipmap** (un nivel en particular, para revisarlo); Encuadrar selección, Encuadrar todo. Lo que se ve queda guardado en el proyecto. | Menú; <kbd>Num.</kbd> |
| Textura | Qué textura se muestra: Nueva textura…, Auto (la de la parte activa), o cualquiera del proyecto. | Menú |
| Nueva textura | Crea una imagen lisa, una grilla o una textura a partir de una foto. La imagen queda disponible en el proyecto. | Textura → Nueva textura… |
| Mapa UV | Qué mapa UV se ve, se edita y se pinta (o uno nuevo). Está en la barra de **abajo** (icono de malla), siempre que haya una malla elegida. | Botón de abajo |
| Gizmo | Sobre lo elegido, para mover, rotar o escalar con el dedo. Un toque sin arrastrar cambia entre mover, rotar y escalar. Se oculta desde Vista. | Arrastrar sus manijas |
| Edición de textura | Un modo del selector (icono de textura): pintar sobre la imagen. Se sale eligiendo otro modo. | Botón de modo |
| Guardar (diskette, siempre visible) | Guardar, Guardar como…, Guardar fuera del w3d…, Guardar en el w3d, Exportar mapa UV… | Menú |
| Exportar mapa UV | Guarda un PNG con fondo transparente: caras semitransparentes (más opacas donde se superponen) y líneas opacas. Se elige nombre, carpeta y resolución (de fábrica 512, 256 en el N95, o el tamaño de la textura mostrada). | Guardar → Exportar mapa UV… |
| Animación | Insertar, borrar o limpiar keyframes de la capa UV, o de la pose 2D. | Menú |

## Crear una textura con la cámara

En Android, Symbian y la versión web, abrí **Textura → Nueva textura…**, escribí el nombre y pulsá **Sacar foto**. En el visor a pantalla completa, elegí la definición de captura entre las que ofrece la cámara y tocá el icono de cámara de abajo. **Cancelar** vuelve al formulario.

Cuando hay dos cámaras disponibles, el botón con la flecha circular a la derecha del disparador permite cambiar entre la trasera y la delantera. En Symbian podés hacer todo con el teclado. Usá las flechas para enfocar cada control y **OK** para activarlo. Al abrir el visor, el foco arranca en el disparador. Después de la foto, elegí los ajustes y bajá a **Crear** para confirmar con **OK**.

Después de disparar, podés conservar el aspecto de la foto o elegir otro, como cuadrado, vertical o panorámico. Si cambiás el aspecto, usá **Posición del recorte** para centrarlo, desplazarlo hacia un lado o llevarlo a una esquina. **Definición de la textura** muestra el tamaño original del recorte y las opciones más chicas. Pulsá **Crear** para agregar la imagen al proyecto. La foto se incluye en el `.w3d` al guardar.

En Android, concedé el permiso de cámara cuando se pida. En Safari y otros navegadores, abrí Whisk3D por HTTPS para habilitar el visor en vivo. Si el navegador ofrece su propio selector de cámara, elegí **Sacar foto** ahí y ajustá la imagen al volver al editor.

## Modo Objeto (UV)

Anda con la malla elegida, aunque la Vista 3D esté en Modo Objeto: se ven la malla UV y los esqueletos 2D. Click elige qué se edita: un esqueleto 2D (si se toca un hueso) o la geometría. <kbd>Tab</kbd> entra a editar lo elegido (pone la malla en Modo Edición). El **+** de la barra (o el click derecho) crea un esqueleto 2D, o un hueso.

## Modo Edición (UV)

| Función | Descripción | Atajo |
|---|---|---|
| Seleccionar | Vértices, aristas o caras UV. Al cambiar la selección en la Vista 3D, arranca seleccionado lo elegido ahí. | Click; <kbd>Shift</kbd>+click |
| Solo lo seleccionado (cuadrado punteado, abajo) | Apagado (de fábrica) se ve **todo** el mapa; prendido, solo las caras seleccionadas en la Vista 3D. Queda guardado en el proyecto. | Botón de abajo |
| Lo oculto (el ojo, abajo) | Abierto (de fábrica) se ve también lo oculto con <kbd>H</kbd> en Modo Edición; cerrado, no se ve ni se toca. Con la selección sincronizada lo oculto no se ve nunca (y el ojo no está). Queda guardado en el proyecto. | Botón de abajo |
| Todo / Ninguno / Invertir | Sobre lo visible. | <kbd>A</kbd> / <kbd>Alt+A</kbd> / <kbd>Ctrl+I</kbd> |
| Seleccionar vinculado | La isla UV bajo el puntero (<kbd>Shift</kbd> suma). | <kbd>L</kbd> |
| Selección por caja | Rectángulo; <kbd>Shift</kbd> suma. | <kbd>B</kbd> |
| Mover / Rotar / Escalar | Transforma los UV. <kbd>X</kbd> / <kbd>Y</kbd> bloquean un eje; se puede tipear el valor (1.0 = una baldosa). | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Deslizar vértices | Mueve los vértices UV de las aristas o caras seleccionadas a lo largo de las aristas que llegan a cada vértice. Mové el puntero para elegir la dirección y la distancia. El clic izquierdo confirma y el derecho cancela. | <kbd>G</kbd> dos veces, menú **UV** o clic derecho |
| Gizmo | Aparece sobre el pivote de los UV elegidos (punto medio, o el cursor 2D). Mover: flecha roja = U, verde = V, círculo del centro = libre. Rotar: el anillo azul. Escalar: puntas cuadradas por eje, el círculo del centro escala parejo. Un toque sin arrastrar pasa al modo siguiente; soltar confirma. | Arrastrar el gizmo |
| Menú de lo que se puede hacer | Mover, Rotar, Escalar, Deslizar vértices, Imán, Seleccionar y Animación (en Editar huesos, el menú Armature). | Click derecho |
| Ubicar el cursor 2D | Pone el cursor donde se clickea. | <kbd>Shift</kbd> + click derecho |
| Insertar keyframe | Guarda la capa UV en la animación de vértices activa. | <kbd>I</kbd> |

## Pintura de pesos (UV)

Pinta los pesos de los huesos 2D sobre el mapa UV, con los mismos controles que en la Vista 3D (modo +/−/=, grupo, marcas, caída, solo lo seleccionado). En la barra de abajo están el **mapa UV** sobre el que se pinta (icono de malla) y el **grupo** (icono de esqueleto), con la opción de crear uno. <kbd>Ctrl</kbd>+click sobre un hueso lo elige para pintar.

## Editar huesos y Modo Pose (esqueleto 2D)

| Función | Descripción | Atajo |
|---|---|---|
| Añadir esqueleto 2D / hueso | Crea el esqueleto 2D de la malla (con su grupo UV) o agrega un hueso. | Menú Añadir |
| Seleccionar | Una punta o el hueso entero; arrastrar lo mueve. | Click; <kbd>A</kbd> / <kbd>Alt+A</kbd> / <kbd>Ctrl+I</kbd> / <kbd>L</kbd> / <kbd>B</kbd> |
| Mover / Rotar / Escalar | En Editar huesos cambia la posición de reposo; en Pose, posa (los UV pesados siguen al hueso). | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Extruir / Duplicar / Borrar | Solo en Editar huesos. | <kbd>E</kbd> / <kbd>Shift+D</kbd> / <kbd>X</kbd> |
| Emparentar / Desemparentar | Mantener offset o conectado / desconectar. | <kbd>Ctrl+P</kbd> / <kbd>Alt+P</kbd> |
| Insertar keyframe | En Pose: menú de canales, o todo con <kbd>Shift+I</kbd>. | <kbd>I</kbd> |

## Pintura de textura (UV)

Con el modo **Edición de textura** (en el selector de modo) se pinta directamente sobre la imagen, con color, caída, radio y fuerza. Se guarda desde el diskette.
