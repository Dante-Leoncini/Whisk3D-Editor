# Objeto Texto

En la Vista 3D, elegí **Añadir → Texto**. Lo reconocés por el ícono de la letra **a**. Con el objeto seleccionado, apretá **Tab** o elegí **Modo edición**. El cursor aparece entre las letras, en la misma vista. En el Editor 2D funciona igual con el texto del lienzo. Hacé clic para colocar el cursor, arrastrá para seleccionar y usá las flechas con Mayús para extender la selección. Podés copiar, cortar y pegar entre líneas. En el teléfono, tocá el texto para mostrar el teclado. **Tab** o **Esc** termina la edición.

## Sprite o sólido

- **Texto sólido** genera caras y paredes a partir del contorno de la fuente. **Profundidad** controla el grosor. Podés elegir un material del proyecto o crear uno.
- Al desactivar **Texto sólido**, cada glifo se dibuja con el atlas de la fuente. Podés mover, girar y escalar el objeto en el mundo.
- Si el texto cuelga de una **UI**, se dibuja en el lienzo con el sistema de coordenadas del Editor 2D. Los textos de interfaces existentes se abren como antes.

**Fuente** permite cargar una tipografía TTF u OTF. **Negrita** y **Cursiva** cambian su aspecto. Usá la alineación horizontal o vertical para elegir el anclaje. **Espaciado entre caracteres** e **Interlineado** son multiplicadores. El valor 1 conserva las métricas de la fuente.

La resolución indica cuántos tramos aproximan cada segmento curvo de un glifo sólido. El valor inicial es **3 para la vista y 8 para el render**. Por ejemplo, la diferencia se ve enseguida en una «S». En **Objeto → Convertir en malla** obtenés la geometría de la vista previa. A partir de ahí podés editar sus vértices. Para seguir editando el texto original, duplicá el objeto antes de convertirlo.

## Animar lo que dice

Escribí el contenido que querés mostrar y poné una clave en el rombo de la propiedad **Texto**. Andá a otro fotograma, cambiá el contenido e insertá otra clave. En la hoja de tiempos aparece el canal **Texto**. Por ejemplo, con «Preparados» en el fotograma 1 y «¡Ya!» en el 24, el cambio ocurre exactamente en el 24. Las claves de texto siempre usan interpolación constante y mantienen la frase hasta la clave siguiente.

## Cambiar el texto desde Lua

Este ejemplo usa un script asignado al propio texto.

```lua
function start()
    local cartel = self()
    setText(cartel, "Vuelta 1\nde 3")
    setTextStyle(cartel, {
        solid = true, depth = 0.08, size = 1.2,
        bold = true, italic = false, alignX = 1,
        spacing = 1.05, lineSpacing = 1.15
    })
end
```

**getText(objeto)** devuelve el contenido actual. **setTextStyle(objeto, tabla)** cambia únicamente las propiedades que incluyas en la tabla.

| Propiedad | Valores |
| --- | --- |
| `solid`, `bold`, `italic` | Booleanos |
| `size`, `depth` | Tamaño y profundidad |
| `resolution`, `renderResolution` | De 1 a 32 tramos por segmento curvo |
| `alignX` | 0 izquierda, 1 centro, 2 derecha |
| `alignY` | 0 arriba, 1 centro, 2 abajo |
| `spacing`, `lineSpacing` | Espaciado de letras y líneas |
| `font`, `bitmapFont` | Ruta a la tipografía o al atlas bitmap del proyecto |
| `material` | Nombre de un material del proyecto para el texto sólido |

El sprite usa los glifos presentes en su atlas. Para el texto sólido, elegí una fuente que incluya los caracteres que necesitás.
