# Comandos de prueba del editor

`main/test/W3dScript.cpp` lee los archivos `.w3s` y distribuye las líneas entre los módulos. El intérprete Lua de los proyectos está en `libs/Whisk3DCore/script/`.

## Agregar un comando

1. Buscá el nombre en todo `main/test/` para evitar colisiones. El primer módulo que reconoce el comando decide el resultado.
2. Agregá la rama al módulo correspondiente. Por ejemplo, en `TextEditor.cpp` para el IDE o en `Timeline.cpp` para la línea de tiempo. Leé los argumentos de `ss` solo después de reconocer el nombre.
3. Dejá `handled` en `true` al ejecutar el comando. Si falla, completá `err` y devolvé `false`. La salida al final del módulo pone `handled` en `false` para que el siguiente módulo pueda probar con los mismos argumentos.
4. Agregá una prueba en `tools/pruebas/` y ejecutala con `whisk3d --script ruta/al/archivo.w3s`.

Si hace falta otro módulo, creá un `.cpp` y registrá su función en la declaración de `ScriptHandler` y en la lista `handlers` de `W3dScript.cpp`. Conservá los auxiliares locales en el mismo archivo. Un cambio en `Helpers.h` obliga a recompilar todos los módulos que lo incluyen.
