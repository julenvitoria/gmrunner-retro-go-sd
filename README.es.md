# gmrunner: juegos de GameMaker para la Game & Watch (retro-go SD)

*[Read in English](README.md)*

Un intérprete de juegos de **GameMaker Studio 1.x** como núcleo externo del
firmware **retro-go SD**. Juega cada juego a partir de su propio `data.win`
(bytecode 14 a 16; el `game.droid` de una APK de Android es lo mismo).

- **No trae ningún juego.** Cada uno se hace el pack (`.gmr`) con su propia
  copia del juego; en este repositorio no hay datos de ningún juego.
- **No hacen falta las fuentes ni el proyecto del juego.** Basta con el juego
  compilado, tal como se descarga o se compra (lo que acepta `gmr_prep.py`
  está más abajo); si un juego no es de GameMaker Studio 1.x, lo dice.
- Gráficos con transparencias, rotación y superficies; música Ogg Vorbis y
  efectos; partidas del propio juego y guardados de retro-go.
- En el menú de retro-go aparece como la pestaña **GameMaker**.

## En la tarjeta SD

Hace falta el firmware retro-go SD v2.0.0-rc1 o posterior.

```
/cores/gmr.bin                     <- el núcleo
/roms/gmr/maldita-castilla.gmr     <- cada juego, como pack .gmr
/roms/gmr/maldita-castilla.keys    <- sus botones (opcional), con el mismo nombre
```

La primera vez que se abre un juego, retro-go copia el pack a la memoria
flash de la consola (unos segundos, más cuanto más grande); las siguientes
arranca directamente. Esa memoria la comparten todos los juegos: unos 50 MB
en una consola de 64 MB con el firmware original. Por eso un pack se queda
en 36 MB como mucho.

## Crear el `.gmr` de un juego

Con [`gmr_prep.py`](tools/gmr_prep.py) (también en el
`gmrunner-tools-*.zip` de cada
[release](https://github.com/julenvitoria/gmrunner-retro-go-sd/releases)),
Python 3 y sus dependencias:

```
pip install -r tools/requirements.txt
python3 tools/gmr_prep.py maldita_castilla.zip --out-dir sd/roms/gmr
```

(`maldita_castilla.zip` es el juego tal como se descarga de
[la página de Locomalito](https://locomalito.com/games/maldita-castilla). Cada
juego se descarga de su autor; aquí no se comparte ningún pack.)

- Vale el juego tal como se descarga: `.zip`, `.apk`, `.7z`, un `.exe`
  autoextraíble, una carpeta o el `data.win` suelto. No ejecuta nada de él.
- Convierte gráficos y sonido al formato de la consola y, si la música no
  cabe, la vuelve a comprimir (mono, 22 kHz) para que el pack no pase de
  36 MB.
- La música que viene en archivos aparte (`.ogg` junto al `data.win`, en otra
  carpeta de la descarga o en el `.apk` que la acompaña) también entra: hay
  que darle el juego entero. Si falta alguno, dice cuál.
- Escribe también el `.keys` con los botones que propone a partir de las
  teclas que lee el juego (el disparo o ataque, siempre en B). Si ya hay uno
  no lo toca (puede ser el tuyo), salvo con `--replace-keys`.
- **No valen:** juegos de GameMaker 8 o anteriores, ni de GameMaker Studio 2.
- Un juego con la pantalla mayor de 320×240 se ve reducido para que quepa
  (640×480 a la mitad, 960×540 a un tercio): se juega, pero los textos
  pequeños pueden costar de leer.
- Qué hace por dentro, explicado fácil: [docs/conversion.md](docs/conversion.md).

## Configurar los botones (`.keys`)

Un archivo de texto al lado del pack, con el mismo nombre, que dice qué
tecla del juego da cada botón (`A = Z`, `SELECT+A = A`...). `gmr_prep.py` lo
propone él solo; el formato y cómo cambiarlo, en
[docs/botones.md](docs/botones.md). Sin `.keys`: cruceta = flechas, A = Z,
B = X, GAME = Intro, TIME = Esc.

## Controles

| Botón | Qué hace |
|---|---|
| Los del `.keys` | Las teclas del juego |
| **PAUSE/SET** | Menú de retro-go: guardar y cargar, salir, e **Info** con la versión del núcleo |
| **PAUSE/SET + cruceta** | Volumen (izquierda/derecha) y brillo (arriba/abajo) |

## Partidas guardadas

- **Las del propio juego** (récords, partidas, opciones) van a
  `/data/gmr/<nombre del pack>/`.
- **Las de retro-go:** desde el menú (**PAUSE/SET**) se guarda en cualquiera
  de sus huecos y se vuelve a ellos cuando se quiera; al apagar, la consola
  sigue al encenderla donde lo dejaste.
- **Solo valen con el mismo `gmr.bin`.** Si actualizas el núcleo, los
  guardados de antes se rechazan: no se carga nada y el juego sigue como
  estaba.
- Si entretanto has abierto otros juegos y el pack ha tenido que volver a
  copiarse a la flash, el guardado sigue valiendo.

## Juegos probados

26 juegos probados en la consola: 18 van bien a su velocidad (entre ellos
*Maldita Castilla*, *Spelunky* y *Super Crate Box*), 6 se juegan pero no van
del todo bien y 2 no se pueden jugar porque son 3D. La lista, con la
velocidad de cada uno y qué les pasa, en [docs/juegos.md](docs/juegos.md).

## Más

- [docs/juegos.md](docs/juegos.md): los juegos probados, uno a uno.
- [docs/botones.md](docs/botones.md): el formato de los `.keys`.
- [docs/conversion.md](docs/conversion.md): qué hace la conversión,
  explicado fácil.
- [docs/desarrollo.md](docs/desarrollo.md): compilar el núcleo, CI y
  releases, y la documentación técnica.

## Licencia

Copyright (C) 2026 julenvitoria. GPL v2, como retro-go
([COPYING](COPYING)). Los juegos son de sus autores y esta licencia no los
cubre. Las partes que vienen de otros conservan su propia licencia; sus
avisos están juntos en [LICENSES.txt](LICENSES.txt) (en inglés), que también
va con cada versión:

| Parte | Licencia |
|---|---|
| El runner, el port a la consola y `tools/` | GPL v2 |
| `port/sdk`: el SDK de núcleos del firmware Retro-Go SD de sylverb | GPL v2 ([detalle](port/sdk/LICENSES.md)) |
| Su HAL de STM32H7 (STMicroelectronics) | BSD-3-Clause |
| Su CMSIS (Arm, y los archivos del chip de STMicroelectronics) | Apache-2.0 |
| Sus cabeceras de FatFs (ChaN) | Licencia de FatFs (de tipo BSD, en las cabeceras) |
| Su `bilinear.h` (OpenMV) | MIT (en el archivo) |
| `third_party/tlsf`: el gestor de memoria TLSF (Matt Conte) | BSD-3-Clause ([LICENSE](third_party/tlsf/LICENSE)) |
| `third_party/stb_*`: stb_vorbis, stb_image, stb_image_write | MIT o dominio público (en cada archivo) |
| La fuente por defecto (`src/deffont.h`), de DejaVu Sans | Licencia Bitstream Vera (en el archivo) |
| En `gmr.bin`, del GCC de Arm: la librería matemática de newlib | Varias, de tipo BSD (en [LICENSES.txt](LICENSES.txt)) |
| En `gmr.bin`, del GCC de Arm: libgcc | GPL v3 con la excepción de la librería de GCC |

Este proyecto no tiene relación con los dueños de GameMaker ni su aval;
«GameMaker» es una marca suya.
