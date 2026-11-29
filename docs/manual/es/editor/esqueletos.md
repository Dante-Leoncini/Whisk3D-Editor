# Esqueletos

## Modo Edición de esqueleto

| Función | Descripción | Atajo |
|---|---|---|
| Seleccionar | Elige una punta del hueso o el hueso entero; arrastrar lo mueve al toque. | Click; <kbd>Shift</kbd> suma |
| Todo / Ninguno | Selecciona o deselecciona todos los huesos. | <kbd>A</kbd> / <kbd>Alt+A</kbd> |
| Extruir hueso | Crea un hueso nuevo desde cada punta seleccionada. | <kbd>E</kbd> |
| Mover / Rotar / Escalar | Con ejes y planos como siempre. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Duplicar | Copia los huesos y los deja agarrados. | <kbd>Shift+D</kbd> |
| Borrar | Borra los huesos (sus hijos pasan al abuelo). | <kbd>X</kbd> o <kbd>Supr</kbd> |
| Emparentar | Mantener offset o conectado. | <kbd>Ctrl+P</kbd> |
| Desconectar / Desemparentar | Suelta el hueso de su padre. | <kbd>Alt+P</kbd> |

## Modo Pose

Solo para esqueletos. Sirve para posar y animar.

| Función | Descripción | Atajo |
|---|---|---|
| Seleccionar hueso | Elige un hueso. | Click; <kbd>Shift</kbd> suma |
| Mover / Rotar / Escalar | Posa los huesos seleccionados. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Limpiar posición / rotación / escala | Devuelve el hueso a su pose de reposo en ese canal. | <kbd>Alt+G</kbd> / <kbd>Alt+R</kbd> / <kbd>Alt+S</kbd> |
| Insertar keyframe | Guarda la pose en el frame actual. | <kbd>I</kbd> / <kbd>Shift+I</kbd> |

## Tiras de esqueleto en una escena

En una animación de **escena** (una cinemática o una película, no un juego), cada esqueleto puede tocar un clip suyo
en una **tira**: desde qué cuadro de la escena arranca y cómo lo toca. Así el timeline de la escena mueve a todos los
personajes juntos. Si el esqueleto viene de un **proxy** (o de una instancia de prefab), la tira lo nombra
`<proxy>/<esqueleto>`: tres proxies del mismo marciano tienen tres "Marciano", y cada uno baila su clip.

Como las tiras NLA de Blender:

| Valor | Qué hace |
|---|---|
| Cuadro | El cuadro de la escena donde empieza la tira. Antes queda en la primera pose del clip. |
| Escala | Cuántos cuadros de la escena dura cada cuadro del clip: 2 lo toca a media velocidad y 0.5 al doble. Con escala, la pose se interpola entre dos cuadros del clip. |
| Repeticiones | Cuántas veces se toca seguido (2.5 = dos veces y media). Cada repetición vuelve al principio; después de la última queda en la pose donde terminó. |
| Pedazo del clip | Desde y hasta qué cuadro del clip se toca (el "Action Clip" de Blender). Sin indicarlo, el clip entero. |

En el `.w3d` van en `animations.scenes[].armatures`:
`{"armature": "Alien_2/Marciano", "clip": "Alien_2", "frame": 1, "scale": 0.77, "repeat": 5, "clipStart": 2, "clipEnd": 55}`
(los que valen lo de siempre no se escriben).
