# Flatpak de Whisk3D

El identificador `ar.com.whisk3d.Whisk3D` corresponde a whisk3d.com.ar. El manifiesto descarga el código de la versión 26.12.08 y Mesa GLU con sus sumas SHA-256. El código incluye las revisiones de Core, WhiskUI y SDL2 que se usaron para esa versión.

```sh
flatpak install --user flathub org.freedesktop.Platform//25.08 org.freedesktop.Sdk//25.08
flatpak-builder --user --force-clean --default-branch=stable --repo=repo build ar.com.whisk3d.Whisk3D.yml
flatpak build-bundle --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo \
    repo Whisk3D-26.12.08-x86_64.flatpak ar.com.whisk3d.Whisk3D stable
```

El selector de archivos de Whisk3D usa las carpetas de documentos, descargas, imágenes, música y vídeos del usuario. El motor requiere acceso a la GPU y al audio. Los juegos y las simulaciones Lua usan la red para conexiones multijugador.

Para la primera revisión de Flathub, el manifiesto va en la raíz de la propuesta. Los metadatos AppStream y el archivo de escritorio ya viajan en el código fuente. Flathub exige que la primera versión sea estable y el proyecto todavía publica sus versiones como pre-alpha. [Requisitos de Flathub](https://docs.flathub.org/docs/for-app-authors/requirements/)

Para probar localmente la validación del repositorio de Flathub, agregá `--compose-url-policy=full --mirror-screenshots-url=https://dl.flathub.org/media` a la compilación con Flatpak Builder 1.4.5 o posterior. Esas opciones preparan la copia de las capturas que usa el verificador. [Verificador de Flathub](https://docs.flathub.org/linter/)
