# Editor 2D

Para armar interfaces de juego, HUD y juegos 2D: textos, imágenes, rectángulos, contenedores, slice 9, botones y videos.

| Función | Descripción | Atajo |
|---|---|---|
| Añadir | Texto, imagen, rectángulo, contenedor, slice 9, botón, expandir, video; Importar w3dui. | Menú Añadir |
| Seleccionar | Click elige (arrastrar mueve); <kbd>Shift</kbd>+click suma; click en el vacío deselecciona. | Click; <kbd>A</kbd> / <kbd>Alt+A</kbd> / <kbd>Ctrl+I</kbd> |
| Mover / Rotar / Escalar | <kbd>X</kbd> / <kbd>Y</kbd> bloquean el eje; se puede tipear el valor. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Gizmo | Aparece sobre el pivote de lo elegido (punto medio, elemento activo o cursor 2D, en el botón de pivote). Mover: flecha roja = X, verde = Y, círculo del centro = libre. Rotar: el anillo azul. Escalar: puntas cuadradas por eje, el círculo del centro escala parejo. Un toque sin arrastrar pasa al modo siguiente; soltar confirma. | Arrastrar el gizmo |
| Redimensionar | Los puntos de agarre del elemento activo. | Arrastrar |
| Duplicar / Borrar | Copia desplazada y agarrada / borra con confirmación. | <kbd>Shift+D</kbd> / <kbd>X</kbd> |
| Emparentar / Desemparentar | La selección pasa a ser hija del activo, o vuelve a colgar del UI. | Menú Objeto |
| Cursor 2D | Se coloca con <kbd>Shift</kbd>+click en el vacío. | <kbd>Shift</kbd>+click |
| Vista de juego | El lienzo se ve exactamente como en el dispositivo, sin guías. | <kbd>Num0</kbd> (<kbd>Esc</kbd> sale) |
| Encuadrar / Zoom 1:1…4:1 | Encuadra la selección; zoom exacto píxel a píxel. | <kbd>Num.</kbd> / menú Vista |

## Botones táctiles con pixel art

En la tarjeta **Botón**, cargá el dibujo en **Ícono** y dejá **Filtrado** desactivado para usar Nearest. Si usás un atlas, los campos **U0, V0, U1, V1** eligen las dos esquinas del ícono en coordenadas de 0 a 1, con el origen arriba a la izquierda. Por ejemplo, para el primero de dos dibujos contiguos del mismo ancho, usá `0, 0, 0.5, 1`. Desde Lua podés elegir la misma región con `setUVRect(boton, 0, 0, 0.5, 1)`.

Para que un ícono de 32 × 16 ocupe 32 × 16 píxeles del lienzo, dejá vacío **Texto**, elegí **Unidad → Píxeles** y poné **Padding** en cero. En la fila o columna del contenedor elegí **Ajuste → Mínimo** y dejá **Expandir** desactivado en el botón. Si la celda es más chica, el ícono se reduce manteniendo su proporción. **Escalado** adapta su tamaño al lado menor del lienzo. En ambos modos el editor calcula la escala, sin llamar a `getScale()` desde Lua.

**Textura** es el fondo de nueve partes. Si el botón lleva solo un fondo, podés elegir su **Ancho** y **Alto** en la misma tarjeta. Para un d-pad o un dibujo con transparencia que deba conservar sus píxeles interiores, usá **Ícono**.
