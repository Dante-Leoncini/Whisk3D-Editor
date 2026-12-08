# Whisk3D en Windows

El editor se compila con **CMake + Visual Studio (MSVC)**. Para preparar FFmpeg al empaquetar el instalador se usa **MSYS2**.

## Requisitos

- **Git** — https://git-scm.com/download/win
- **CMake** — https://cmake.org/download/ (tildá "Add CMake to the PATH").
- **Visual Studio** con el workload **"Desarrollo para el escritorio con C++"** (trae el compilador MSVC y el Windows SDK). Las *Build Tools for Visual Studio* solas también sirven.

> Sirve cualquier Visual Studio moderno — CMake detecta solo el que tengas instalado (acá se usa VS 2026, pero anda igual con 2019/2022).

## Compilar (lo más fácil)

Doble click en `platform\windows\build_windows.bat`, o desde una consola:

```bat
platform\windows\build_windows.bat
```

Baja los submódulos, configura y compila en **Release**. El ejecutable queda en `platform\windows\build\Release\whisk3d.exe` (con la carpeta `res\` al lado). Para Debug: `build_windows.bat Debug`.

## A mano (es lo que hace el script)

Desde la **raíz del repo**:

```bat
git submodule update --init --recursive
cmake -S . -B platform\windows\build
cmake --build platform\windows\build --config Release
```

CMake usa el Visual Studio que tengas y compila **x64** por defecto. Para forzar arquitectura, agregá al *configure* `-A x64` o `-A Win32` (Windows 32 bits).

## Instalador (.exe)

Con [NSIS](https://nsis.sourceforge.io/Download) instalado, desde `platform\windows\build`:

```bat
cpack -G NSIS
```

Genera `Whisk3D-<fecha>-win64.exe` (accesos directos + asociación de `.w3d`). Sin NSIS, `cpack -G ZIP` hace un `.zip` portable.

El instalador incluye FFmpeg para exportar MP4 y MKV. `build_windows.bat` prepara el paquete de FFmpeg con MSYS2 si falta. En MSYS2 se necesitan `mingw-w64-x86_64-gcc`, `make`, `curl` y `xz`. Si MSYS2 está en otra carpeta, definí `MSYS2_ROOT`. Para empaquetar a mano, corré primero `bash platform/windows/build_ffmpeg.sh x64` desde la terminal MINGW64.

FFmpeg se instala en la subcarpeta `ffmpeg`, junto con su código fuente, licencia LGPL y el script de compilación. La copia incluida exporta video MPEG-4 y audio AAC.

### Firma Authenticode

Para publicar un instalador firmado, configurá el certificado de firma de código y su token
o proveedor en Windows. El certificado debe estar disponible en el almacén Personal del
usuario que ejecuta CPack. En `platform\windows\build`, con `signtool.exe` del SDK de Windows en el PATH:

```bat
cpack -G NSIS -C Release -B firmado -D W3D_SIGN_CERT_THUMBPRINT=HUELLA_DEL_CERTIFICADO
```

La huella tiene 40 dígitos hexadecimales. Si el certificado está en el almacén Personal del
equipo, agregá `-D W3D_SIGN_MACHINE_STORE=ON`. También podés indicar la ruta de SignTool con
`-D "W3D_SIGNTOOL=C:/ruta/signtool.exe"` o el servidor de sellado RFC 3161 del proveedor con
`-D W3D_SIGN_TIMESTAMP_URL=https://servidor-del-proveedor`.

CPack firma y verifica Whisk3D y el FFmpeg compilado para la distribución antes de empaquetarlos.
Después firma y verifica el instalador. Una falla de firma, sellado o verificación interrumpe la publicación.

### Microsoft Store (MSIX para Windows 10 x64)

Compilá en Release y prepará el FFmpeg x64 incluido en la distribución. Usá el nombre y el
editor de identidad públicos de Partner Center, el nombre visible del editor y una versión
superior a la publicada. La versión tiene cuatro componentes y termina en `.0`.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File platform/windows/build_store_msix.ps1 `
  -IdentityName 'Editor.Whisk3D' -Publisher 'CN=ID_PUBLICO' -PublisherDisplayName 'EDITOR' `
  -Version 26.12.6.0 -OutputDirectory '../Whisk3D-publicacion'
```

El script usa MakeAppx del SDK de Windows y deja el paquete para validación y entrega a Microsoft Store.
La Store firma el MSIX al publicarlo. La distribución de un instalador EXE/MSI en la Store usa el
flujo de firma Authenticode y requiere un certificado de confianza.

### Windows 7 de 32 bits

Instalá el toolset MSVC v142 y prepará FFmpeg con `build_ffmpeg.sh x86` desde MINGW32. Usá
un directorio de compilación independiente para conservar el destino Win32.

```bat
cmake -S . -B platform/windows/build_win32 -A Win32 -T v142 -DW3D_VULKAN=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP=TRUE
cmake --build platform/windows/build_win32 --config Release
cpack --config platform/windows/build_win32/CPackConfig.cmake -C Release -G NSIS -B ../Whisk3D-publicacion
```

### Windows XP SP3 de 32 bits

Desde una consola MINGW32 con GCC, Git, CMake, Ninja y NSIS, usá un directorio de compilación separado:

```sh
bash platform/windows/build_ffmpeg.sh x86-xp
cmake -S . -B platform/windows/build_xp -G Ninja -DCMAKE_BUILD_TYPE=Release -DW3D_WINDOWS_XP=ON -DW3D_VULKAN=OFF
cmake --build platform/windows/build_xp
cpack --config platform/windows/build_xp/CPackConfig.cmake -G NSIS -C Release -B ../Whisk3D-publicacion-xp
```

## Correr

```bat
platform\windows\build\Release\whisk3d.exe
```

Busca `res\` **al lado del .exe** (el build ya la copia ahí).

## Juegos para Windows (desde Linux)

"Compilar juego" con la plataforma **Windows .exe** compila el juego desde Linux, sin Windows. Usa llvm-mingw y SDL2 para mingw, que deja en `~/windows` el script:

```sh
bash platform/windows/preparar_mingw.sh
```

El resultado es `build/windows/<juego>/<juego>.exe`, con los assets al lado si van sueltos, y el mismo contenido en un `.zip`. SDL2 va adentro del `.exe`, así que no hace falta ninguna DLL al lado. Corre en Windows 10 y 11; en Windows 7 y 8.1 necesita la actualización del runtime de C universal (KB2999226).
