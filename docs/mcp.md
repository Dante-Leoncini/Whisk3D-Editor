# Usar Whisk3D desde un asistente

El cliente MCP inicia `whisk3d --mcp` y se comunica por la entrada y la salida estándar de ese proceso. Las herramientas actúan en la ventana que inició el cliente. Para trabajar sobre un archivo existente, abrilo en esa ventana con `abrir_proyecto`. En GNU/Linux se puede ejecutar fuera de pantalla con `SDL_VIDEODRIVER=offscreen`.

## Consultas de texto

| Herramienta | Cuándo usarla |
|---|---|
| `estado` | Consultar el proyecto, cambios pendientes, modo, selección, hueso activo, fotograma, reproducción y menú o diálogo abierto. |
| `escena` | Buscar objetos por nombre, recorrer la jerarquía o leer las transformaciones de un objeto. |
| `huesos` | Inspeccionar el rig activo o indicar otro por nombre con `armadura`. El detalle muestra cabeza y punta en el mundo, forma personalizada y restricciones, incluidos el objetivo y el polo de un IK. |
| `captura` | Comprobar el aspecto de la geometría, la iluminación o la interfaz. Devuelve un PNG solo al pedirlo. |

En `escena` y `huesos`, `buscar` filtra por parte del nombre y distingue mayúsculas. Por defecto se devuelven hasta 24 coincidencias. Para continuar, pasá el valor de `siguiente` como `desde`, conservando el filtro. Podés ajustar `limite` entre 1 y 100 y pedir `detalle` en la misma llamada. Las coordenadas usan Z hacia arriba, como el panel Propiedades.

Por ejemplo, para saber qué controla el codo izquierdo del robot, llamá a `huesos` con estos argumentos.

```json
{"armadura":"Rig","buscar":"leftLowerArm","detalle":true}
```

Para revisar la posición del menú y sus filas, `comando` con `{"comandos":"capinfo"}` devuelve las coordenadas en texto. Cuando necesites ver el resultado, `captura` admite `{"zona":"ventana","ancho_max":240}`. Para revisar solo el desplegable o el diálogo abierto, usá la zona `menu` o `dialogo`. Por defecto captura la vista 3D con un ancho máximo de 480 píxeles.

## Acciones

| Herramienta | Qué hace |
|---|---|
| `agregar_objeto` | Crea una primitiva, un empty, una cámara o una luz en el cursor 3D. |
| `seleccionar`, `transformar`, `borrar_seleccion` | Selecciona por nombre, modifica la transformación o borra los objetos seleccionados. |
| `deshacer` | Deshace la última acción o la rehace con `rehacer`. |
| `abrir_proyecto`, `guardar_proyecto`, `importar_modelo` | Trabaja con proyectos y modelos. Las tres reciben `ruta`. |
| `comando` | Ejecuta comandos del editor en orden, uno por línea. |

Para ejecutar varias acciones y comprobar el resultado con una sola respuesta, usá `salida` igual a `resumen`.

```json
{"comandos":"frame 12\nmodemenu pose","salida":"resumen"}
```

El resultado indica cuántos comandos se ejecutaron. Si uno falla, devuelve su número y el motivo. Los anteriores ya se ejecutaron. El modo predeterminado, `resultado`, conserva hasta 4 KiB de la salida de diagnóstico y avisa si la recortó. `completa` devuelve la traza entera. Hay ejemplos de modelado, materiales, animación y manejo de la interfaz en los archivos `.w3s` de [tools/pruebas](../tools/pruebas).

## Configuración

En el cliente que uses, reemplazá la ruta por la del ejecutable de escritorio.

```bash
codex mcp add whisk3d -- /ruta/a/whisk3d --mcp
```

```bash
claude mcp add whisk3d -- /ruta/a/whisk3d --mcp
```

Para clientes que usan `mcpServers` en JSON, la configuración equivalente es la siguiente.

```json
{"mcpServers":{"whisk3d":{"command":"/ruta/a/whisk3d","args":["--mcp"]}}}
```
