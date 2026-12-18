# Whisk3D para iPhone e iPad

El editor usa SDL2 y el backend nativo OpenGL ES 2.0 ya utilizado en Android y la web. El proyecto requiere macOS con Xcode 26 o posterior para generar una app que cumpla los requisitos de SDK de App Store Connect en diciembre de 2026. El destino inicial es iOS 13 o posterior, ARM64.

## Compilación de prueba

En una Mac con Xcode y CMake:

```bash
git submodule update --init --recursive
bash platform/ios/build_ios.sh
```

La salida es `Whisk3D.app` en `platform/ios/build`. El script genera un proyecto Xcode y compila sin firma por defecto. El workflow `.github/workflows/ios-build.yml` usa una Mac de GitHub Actions para hacer la misma compilación y descargar el bundle sin firmar.

## Distribución

Registrar la app en App Store Connect con el identificador `org.whisk3d.editor` (configurable), una membresía de Apple Developer vigente y un perfil de distribución. Abrir el proyecto Xcode generado con la cuenta del equipo, habilitar la firma (`-DW3D_IOS_UNSIGNED=OFF` al generar) y crear el archivo de distribución para TestFlight/App Store. Cada envío necesita un número de build nuevo (`W3D_IOS_BUILD_NUMBER`).

En esta primera adaptación, el explorador trabaja con los documentos locales de la app, compartidos mediante Archivos. La compilación de juegos mediante herramientas externas, el video mediante FFmpeg de escritorio y la conversión de WebP a PNG mediante FFmpeg están deshabilitados en iOS. Hace falta comprobar el funcionamiento en iPhone/iPad, la integración de archivos, el ciclo de suspensión/reanudación y los requisitos de privacidad y firma antes de publicar.
