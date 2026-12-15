# La interfaz

> [!NOTE]
> ![Nokia](../tutoriales/img/icono-nokia.svg) El Nokia N95 soporta mouse y teclado (por Bluetooth). Las partes de esta página sobre el Nokia explican cómo se usa sin mouse ni teclado, solo con las teclas del teléfono.

La ventana de Whisk3D se divide en **viewports**: paneles, cada uno con su editor (la Vista 3D, el Outliner, Propiedades...). Los podés dividir, cambiarles el tamaño y elegir qué muestra cada uno. Funciona igual con mouse, con el dedo en una pantalla táctil y con el teclado de un Nokia.

Esto es lo que se ve cuando inicia el programa por primera vez:

![Whisk3D recién abierto: la Vista 3D con un cubo, una cámara y una luz; a la derecha el Outliner y Propiedades; abajo la Línea de tiempo](../tutoriales/img/inicio.webp)

## El viewport activo

El viewport que está debajo del mouse es el **viewport activo**, y se marca con un borde verde. Es el que recibe los comandos del teclado, los controles y cualquier otro periférico. Al pasar el mouse de un viewport a otro, el borde verde lo sigue:

![El puntero del mouse pasa por la Vista 3D, el Outliner, Propiedades y la Línea de tiempo, y el borde verde marca cada vez el viewport que está debajo](../tutoriales/img/viewports-activo.webp)

![Nokia](../tutoriales/img/icono-nokia.svg) **En el Nokia N95:** cada toque de la **tecla verde** de llamada ![](../tutoriales/img/tecla-verde.svg) pasa al viewport siguiente. En la pantalla del N95 entran dos: la Vista 3D a la izquierda y Propiedades a la derecha.

![Un Nokia N95 con la Vista 3D a la izquierda y Propiedades a la derecha: cada vez que se aprieta la tecla verde, el borde verde pasa al otro viewport](../tutoriales/img/viewports-activo-nokia.webp)

## La barra de menús y el botón de la esquina

Todos los viewports tienen arriba una **barra de menús** (en verde en la imagen) con los menús y botones de ese editor. Arriba a la izquierda está siempre el **botón de la esquina** (en naranja): es el que cambia o modifica el viewport.

![El botón de la esquina, ampliado: la flechita hacia abajo, arriba a la izquierda de la barra de menús de la Vista 3D](../tutoriales/img/viewports-esquina.webp)

Es igual en todos los viewports, y es el único botón que tienen todos.

![Los cuatro viewports de Whisk3D, con la barra de menús de cada uno resaltada en verde y el botón de la esquina en naranja](../tutoriales/img/viewports-barras.webp)

## Cambiar el tamaño

![PC](../tutoriales/img/icono-pc.svg) ![Android](../tutoriales/img/icono-android.svg) **Mantené presionado** el botón de la esquina (con el dedo o con el mouse) y arrastralo para cambiar el tamaño: eso mueve el borde izquierdo y el de arriba de ese viewport, y los de al lado se acomodan. Un **toque simple**, sin arrastrar, abre el menú desplegable con las opciones del viewport. Acá, el de abajo a la derecha se arrastra en círculos y los tres cambian de tamaño:

![Un dedo arrastra en círculos el botón de la esquina del viewport de abajo a la derecha, y los tres viewports cambian de tamaño](../tutoriales/img/viewports-arrastrar.webp)

![Nokia](../tutoriales/img/icono-nokia.svg) **En el Nokia:** mantené apretada la **tecla verde** de llamada ![](../tutoriales/img/tecla-verde.svg) y apretá una flecha: el borde del viewport activo (el que tiene el marco verde) se corre para ese lado, y así lo agrandás o lo achicás. La tecla verde sola, sin flechas, pasa al viewport siguiente.

![Un Nokia N95 con la tecla verde apretada: con la flecha derecha la Vista 3D se agranda, con la izquierda se achica, y vuelve a como estaba](../tutoriales/img/viewports-tamano-nokia.webp)

## Las opciones del viewport

Un toque en el botón de la esquina despliega este menú:

![Un dedo va hasta el botón de la esquina de la Vista 3D, lo toca y se despliega el menú: los tipos de viewport arriba y, debajo de la línea, Expandir, Dividir en columnas, Dividir en filas y Maximizar](../tutoriales/img/viewports-menu.webp)

Arriba están los **tipos de viewport**: elegir uno convierte el viewport en ese editor. Debajo de la línea está lo que se le puede hacer:

| Opción | Qué hace |
|---|---|
| Expandir | El viewport se queda con el lugar del de al lado, que se cierra (si el de al lado está dividido, se cierra todo ese grupo). |
| Dividir en columnas | Lo parte en dos, uno al lado del otro. |
| Dividir en filas | Lo parte en dos, uno arriba del otro. |
| Maximizar | Lo agranda a toda la ventana. Mientras está maximizado, el menú tiene solo **Minimizar**, que lo devuelve a su lugar. |
| Rotar | Si está en una fila con otro viewport (uno al lado del otro), la fila pasa a ser una columna (uno arriba del otro), y al revés. Los dos viewports y su tamaño quedan. |
| Layout | Los repartos de viewports guardados: ver [Layouts](#layouts). |
| Modo pestañas | Le pone **pestañas** arriba al viewport: ver [Pestañas](#pestanas). |

### Pestañas

Con **Modo pestañas** tildado, el lugar del viewport tiene pestañas arriba (del color de la barra, pegadas al contenido como las de Propiedades): cada una con el icono de su tipo y su nombre si entra. Para cerrar la pestaña activa, elegí **Cerrar viewport** en el menú de la esquina. El **+** abre otra pestaña: se elige el tipo de viewport. Arrastrar una pestaña la cambia de lugar. La pestaña de la vista tiene el borde del contenido (verde si es el viewport activo) y queda pegada a él, como una carpeta. Cambiar de pestaña no pierde nada: cada una queda **como estaba** (su vista, lo que se estaba haciendo), así se pasa rápido de Propiedades al Editor UV o a la Línea de tiempo sin reconfigurar todo. Una pestaña puede tener adentro un reparto entero (dividirla en filas o columnas) y un viewport de ese reparto, sus propias pestañas. Destildar el modo deja la pestaña de ahora; si había otras, pregunta antes de cerrarlas. En el teléfono, la zona de abajo arranca con Línea de tiempo, Propiedades y Outliner, con Propiedades a la vista.

### Cambiar el tipo

La Vista 3D convertida en Editor UV:

![Se toca el botón de la esquina de la Vista 3D, se elige Editor UV y el viewport pasa a ser un Editor UV](../tutoriales/img/viewports-cambiar-tipo.webp)

### Dividir en columnas y en filas

![Dividir en columnas: la Vista 3D queda partida en dos vistas, una al lado de la otra](../tutoriales/img/viewports-dividir-columnas.webp)

![Dividir en filas: la Vista 3D queda partida en dos vistas, una arriba de la otra](../tutoriales/img/viewports-dividir-filas.webp)

### Expandir

El Outliner se queda con el lugar de Propiedades:

![Se elige Expandir en el Outliner y ocupa también el lugar de Propiedades](../tutoriales/img/viewports-expandir.webp)

### Maximizar y minimizar

![La Vista 3D se maximiza a toda la ventana y después, con Minimizar, vuelve a su lugar](../tutoriales/img/viewports-maximizar.webp)

### Layouts

Un **layout** es cómo están repartidos los viewports. En **Layout** (el menú de la esquina de cualquier viewport):

| Opción | Qué hace |
|---|---|
| Por defecto | Saca el reparto de ahora y pone el de cuando se abre el programa. |
| Animación y los guardados | Pone ese reparto. **Animación** (la Vista 3D arriba y la Línea de tiempo abajo) viene con el programa, pero se puede borrar. |
| Guardar layout... | Pide un nombre y guarda el reparto de ahora con ese nombre (con un nombre que ya existe, lo reemplaza). |
| Borrar layout... | Muestra los guardados para elegir cuál borrar. **Por defecto** no se borra. Si no hay ninguno guardado, lo avisa. |

Los layouts son del programa, no del proyecto: están en cualquier proyecto que abras.

![Android](../tutoriales/img/icono-android.svg) En el teléfono, la pantalla parada y la acostada tienen cada una su reparto: si lo cambiás con el teléfono parado y lo girás, vuelve el que tenías acostado, y al pararlo de nuevo, el tuyo.

## Cuando no se ven todas las opciones de la barra de menús

Si el viewport es angosto, su barra de menús no entra entera. Lo mismo pasa con la barra de herramientas de abajo de la Vista 3D. Para ver el resto:

- ![Android](../tutoriales/img/icono-android.svg) **Con el dedo:** arrastrala de costado. Si la soltás con envión, sigue deslizando sola y frena de a poco, igual que el contenido de los paneles; un toque la para. En Propiedades, si las pestañas entran todas, deslizar el dedo por encima las va mostrando y la que queda al soltar es la elegida.
- ![PC](../tutoriales/img/icono-pc.svg) **Con el mouse:** mantené apretado el click sobre la barra y arrastrá, o girá la **rueda** encima.
- ![PC](../tutoriales/img/icono-pc.svg) ![Nokia](../tutoriales/img/icono-nokia.svg) **Con el teclado:** <kbd>M</kbd> en la PC, o la **soft izquierda** en el Nokia, entra a la barra del viewport activo. Con las flechas izquierda y derecha la recorrés, y cada menú se abre al llegar. Con arriba y abajo te movés por el menú, y con OK (<kbd>Enter</kbd> en la PC) elegís. La barra se desplaza sola para mostrar dónde estás.

![Un dedo arrastra de costado la barra del Outliner y aparecen los botones que no entraban](../tutoriales/img/viewports-barra-dedo.webp)

![El puntero del mouse sobre la barra del Outliner: con la rueda, la barra se desplaza](../tutoriales/img/viewports-barra-rueda.webp)

![Nokia](../tutoriales/img/icono-nokia.svg) En un Nokia N95: la soft izquierda entra a la barra y las flechas la recorren.

![La interfaz del Nokia N95: la soft izquierda abre el menú Modo y la flecha derecha va pasando por los menús de la barra, que se desplaza sola](../tutoriales/img/viewports-barra-nokia.webp)

## Los menús desplegables con el dedo

![Android](../tutoriales/img/icono-android.svg) Apoyar el dedo sobre una opción no la elige: se resalta la que está abajo del dedo, y al **soltar** se elige esa. Así se puede deslizar hasta la opción que se quiere antes de levantar el dedo. Si el dedo sale del menú y se suelta afuera, el menú se cierra sin elegir nada. En un menú largo, llevar el dedo al borde de arriba o de abajo lo va desplazando solo. En la Vista 3D, la pulsación larga abre el menú contextual y el mismo dedo puede deslizar hasta la opción.

## El menú contextual

Sobre una propiedad, un objeto de la Vista 3D, una fila del Outliner o de la Biblioteca, o los keyframes del Timeline hay un **menú contextual** con lo que se puede hacer con eso.

![PC](../tutoriales/img/icono-pc.svg) Click derecho.

![Android](../tutoriales/img/icono-android.svg) Mantené el dedo quieto medio segundo, hasta que el teléfono vibre.

![Nokia](../tutoriales/img/icono-nokia.svg) Mantené apretado <kbd>OK</kbd> sobre lo que tiene el foco (la fila elegida con las flechas, el objeto activo en la Vista 3D): el teléfono vibra y, cuando termina de vibrar, sale el menú. Un <kbd>OK</kbd> corto hace lo de siempre. Con el mouse virtual, mantené <kbd>OK</kbd> sin mover el cursor: el menú sale ahí, como el click derecho.

## Los tipos de viewport

| Viewport | Para qué sirve |
|---|---|
| [Vista 3D](vista-3d.md) | Donde se ve y se edita la escena: modelar, mover objetos, pintar, posar y animar. |
| [Outliner](outliner.md) | La lista de todo lo que hay en la escena. |
| [Biblioteca](outliner.md#vista-biblioteca) | Los recursos del proyecto: mallas, materiales, texturas, animaciones, sonidos, scripts y más. |
| [Propiedades](propiedades.md) | Los datos del objeto activo, en pestañas. |
| [Editor UV](editor-uv.md) | Cómo se apoya la textura sobre la malla. |
| [Línea de tiempo](linea-de-tiempo.md) | La animación: los keyframes y las curvas. |
| [Editor 2D](editor-2d.md) | Interfaces de juego, HUD y juegos 2D. |
| [Consola](consola.md) | El registro del motor: errores, avisos e información. |
| [IDE](editor-de-scripts.md) | El editor de scripts Lua y de shaders. |


Whisk3D sigue creciendo: con el tiempo se van a sumar viewports nuevos y los de ahora pueden cambiar. Todos van a funcionar igual, con la barra de menús arriba y el botón en la esquina.

## Más de la interfaz

| Función | Descripción | Cómo se usa |
|---|---|---|
| Barra de menús por teclado | Abre la barra de menús del viewport activo para recorrerla con las flechas. | <kbd>M</kbd> (en Modo Edición, <kbd>M</kbd> es Fusionar). |
| Deshacer / Rehacer | Vuelve atrás o adelante la última acción. | <kbd>Ctrl+Z</kbd> / <kbd>Ctrl+Y</kbd> o <kbd>Ctrl+Shift+Z</kbd>; flechas de la barra de herramientas. |
| Guardar proyecto | Guarda el .w3d abierto (si es nuevo, pide nombre). | <kbd>Ctrl+S</kbd>, o Propiedades → pestaña Archivo/Render → tarjeta Archivo (ver [El proyecto](proyecto.md)). |
| Pantalla completa | Entra y sale de pantalla completa. | <kbd>F11</kbd>. En Android es automática si el teléfono no tiene notch. |
| Reproducir / Pausa | Reproduce la animación (o el juego) desde cualquier panel. | <kbd>Espacio</kbd> o el botón Play de la línea de tiempo. |

![Android](../tutoriales/img/icono-android.svg) **En Android**: en vertical el layout es Vista 3D arriba y Propiedades abajo; en horizontal se suma la línea de tiempo. El teclado en pantalla es el de Whisk3D en todos lados (el de letras para texto, el numérico para números); con **Usar teclado del sistema** tildado en Ajustes es el del teléfono, y cuando se abre, el viewport activo se maximiza en la parte que el teclado no tapa y vuelve a su lugar al cerrarlo. Lo que estás escribiendo se ve en una franja justo arriba del teclado, aunque el campo haya quedado tapado. En el [editor de scripts](editor-de-scripts.md) pasa lo mismo con los dos teclados. El teclado de Whisk3D se cierra con la **cruz roja** de arriba a la derecha (o con Atrás). En el editor web desde un teléfono o una tablet, **Usar teclado del sistema** abre el teclado del navegador; en el iPhone y el iPad, si no sale al primer toque, tocá el campo otra vez.

### Escribir en una caja de texto

Las cajas de texto (un nombre, un número que se tipea, el nombre de un archivo, los datos de un recurso) se editan como en cualquier programa:

| Qué | Cómo |
|---|---|
| Poner el cursor | Un click (o un toque) en el texto. |
| Seleccionar | Arrastrar sobre el texto; <kbd>Shift</kbd> + flechas; <kbd>Shift</kbd> + click; doble click selecciona todo. |
| Moverse | Flechas; <kbd>Ctrl</kbd> + flechas de a palabras; <kbd>Inicio</kbd> / <kbd>Fin</kbd> (con <kbd>Shift</kbd>, seleccionando). |
| Todo / copiar / cortar / pegar | <kbd>Ctrl+A</kbd> / <kbd>Ctrl+C</kbd> / <kbd>Ctrl+X</kbd> / <kbd>Ctrl+V</kbd>, con el portapapeles del sistema. |
| El menú del texto | ![PC](../tutoriales/img/icono-pc.svg) Click derecho sobre la caja. ![Android](../tutoriales/img/icono-android.svg) Mantené el dedo sobre la caja. Tiene Cortar, Copiar, Pegar y Seleccionar todo. |

Una caja que muestra un dato (los datos de un recurso en la Biblioteca) no se puede cambiar, pero sí seleccionar y copiar.
