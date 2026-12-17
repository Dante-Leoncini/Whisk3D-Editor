# Whisk3D en la web (WebGL / Emscripten)

Compila el editor a WebGL con Emscripten. El backend de gráficos es `graphics/gles2/w3dGraphicsGLES2.cpp` (ES2/WebGL), no el de escritorio.

## Requisitos

GNU Make y **Emscripten (emsdk)** activado, con `emcc` en el PATH:

```bash
git clone https://github.com/emscripten-core/emsdk.git
cd emsdk && ./emsdk install latest && ./emsdk activate latest
source ./emsdk_env.sh
```

## Compilar

Desde cualquier lado (el script se ubica solo en la raíz del repo):

```bash
platform/web/build_web.sh
```

Genera `platform/web/build/whisk3d.html` + `.js` + `.wasm` + `.data` (con `res/` empaquetado adentro).

El script prepara los parámetros de Emscripten y llama a GNU Make. Conservá `platform/web/build/obj` para reutilizar las compilaciones anteriores. Los cambios en cabeceras recompilan solo los archivos que las incluyen. Los cambios en recursos o en `shell.html` solo requieren volver a enlazar.

Para recompilar desde cero usá `platform/web/build_web.sh --rebuild`. Podés elegir el número de trabajos con `W3D_JOBS=4`. Los comandos de pruebas del editor se incluyen solo si indicás `W3D_BUILD_TESTS=1`. Lua está disponible en ambos modos.

## Probar

El `.wasm` no carga por `file://`, hay que servirlo por HTTP. Usá el server sin cache (así cada recarga trae el build fresco):

```bash
python platform/web/serve_nocache.py
```

Y abrí **http://localhost:8000/whisk3d.html**. El server escucha en `0.0.0.0`, así que también podés probar desde el celu con `http://IP-DE-TU-PC:8000/whisk3d.html` (misma red).

Alternativa: `emrun platform/web/build/whisk3d.html`.
