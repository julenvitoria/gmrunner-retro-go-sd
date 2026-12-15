# gmrunner: juegos de GameMaker para la Game & Watch (retro-go SD)

*[Read in English](README.en.md)*

Un intérprete de juegos de **GameMaker Studio 1.x** como núcleo externo del
firmware **retro-go SD**. Juega cada juego a partir de su propio `data.win`
(bytecode 14 a 16; el `game.droid` de una APK de Android es lo mismo).

- **No trae ningún juego.** Cada uno se hace el pack (`.gmr`) con su propia
  copia del juego; en este repositorio no hay datos de ningún juego.
- Gráficos con transparencias, rotación y superficies; música Ogg Vorbis y
  efectos; partidas del propio juego y guardados de retro-go.
- En el menú de retro-go aparece como la pestaña **GameMaker**.

## En la tarjeta SD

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

- Vale el juego tal como se descarga: `.zip`, `.apk`, `.7z`, un `.exe`
  autoextraíble, una carpeta o el `data.win` suelto. No ejecuta nada de él.
- Convierte gráficos y sonido al formato de la consola y, si la música no
  cabe, la vuelve a comprimir (mono, 22 kHz) para que el pack no pase de
  36 MB.
- Escribe también el `.keys` con los botones que propone a partir de las
  teclas que lee el juego (el disparo o ataque, siempre en B). Si ya hay uno
  no lo toca (puede ser el tuyo), salvo con `--replace-keys`.
- **No valen:** juegos de GameMaker 8 o anteriores, ni de GameMaker Studio 2.
- Un juego con la pantalla mayor de 320×240 se ve reducido para que quepa
  (640×480 a la mitad, 960×540 a un tercio): se juega, pero los textos
  pequeños pueden costar de leer.

### Qué hace la conversión, explicado fácil (con *Maldita Castilla*)

El juego viene en un `.zip`, y dentro hay un archivo, `data.win`, que es como
una **caja con todo el juego**: los dibujos, los sonidos, la música y las
instrucciones que dicen qué hace cada cosa. La de *Maldita Castilla* pesa
49 MB, y la consola es mucho más pequeña que un PC, así que `gmr_prep.py`
la ordena y la hace caber:

1. **Saca la caja del `.zip`.** Solo mira; no ejecuta nada del juego.
2. **Los dibujos (1.580).** En el PC cada puntito de color se apunta con
   4 números. Pero casi todos los dibujos usan pocos colores, así que a cada
   uno se le da su **caja de 256 lápices numerados** y cada puntito se apunta
   solo con el número de su lápiz: 4 veces menos. Además, los trozos
   transparentes no se apuntan. Quedan en 2,6 MB y se ven igual.
3. **Los efectos de sonido (62).** La consola toca el sonido a 22.050
   «fotos de sonido» por segundo, y los efectos tenían el doble: se quitan
   la mitad, con cuidado de quitar antes los pitidos más agudos, que la
   consola no podría tocar y sonarían a ruido. Luego, en vez de apuntar
   cada foto entera, se apunta **solo cuánto cambia** desde la anterior
   (ADPCM). De 6,2 MB a 1,6.
4. **La música (67 minutos, 39 MB).** Es lo que más ocupa. Todos los juegos
   comparten unos 50 MB en la consola, y la música entera no deja sitio para
   más. Se vuelve a grabar **en mono y a 22.050 por segundo**, igual que los
   efectos, con el mismo filtro antes. Suena igual en el altavoz de la
   consola y ocupa bastante menos.
5. **Las instrucciones del juego** se copian tal cual, con un índice para
   que la consola encuentre las cosas sin buscar.
6. **Los botones.** Mira qué teclas usa el juego y escribe el `.keys`:
   saltar en A, disparar en B.

Resultado: `maldita-castilla.gmr`, **34,2 MB** en vez de 49, y el juego se
juega exactamente igual (comprobado fotograma a fotograma en el PC).

## Configurar los botones (`.keys`)

Un archivo de texto al lado del pack, con el mismo nombre. Un ejemplo:

```ini
# /roms/gmr/spelunky.keys
A          = Z               # saltar
B          = X               # látigo
START      = ENTER
SELECT     = ESCAPE
SELECT+A   = A               # combinación: SELECT pulsado y luego A -> bomba
SELECT+B   = S               # cuerda
START+LEFT = SHIFT, LEFT     # hasta 3 teclas a la vez: correr
```

- **Botones:** `UP DOWN LEFT RIGHT A B GAME TIME`, y `START SELECT` en la
  consola de Zelda.
- **Teclas:** una letra o un número, `ENTER ESCAPE SPACE SHIFT CONTROL ALT TAB
  BACKSPACE UP DOWN LEFT RIGHT HOME END PAGEUP PAGEDOWN INSERT DELETE
  F1`…`F12`, o el código de tecla de GameMaker.
- En una combinación, los primeros botones se mantienen y el último la
  dispara. Un botón que se usa en combinaciones solo da su propia tecla al
  soltarlo sin haber hecho ninguna.
- Sin `.keys`: cruceta = flechas, A = Z, B = X, GAME = Intro, TIME = Esc (en
  la de Zelda, además START = Espacio y SELECT = Mayúsculas).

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

| Juego | En la consola |
|---|---|
| *Maldita Castilla* (Locomalito) | Bien hasta donde se ha jugado (2.º nivel), a 60 fps |
| *Spelunky Classic HD* (versión Android de la comunidad) | Bien, a 30 fps |
| *Super Crate Box* (Vlambeer) | Bien, a 50 fps; la intro del logo va a unos 30 |

Probados solo en el PC, pendientes de la consola: *Gaurodan* (Locomalito),
*Hyper Princess Pitch*, *Smoothie Galaxy*, *Tempus Locus*, *Jimmy's Lost
Fruits Journey*, *Biomass: Growth*, *Jester's Helper*, *Plague*, *Squeek the
Meek*, *Not Very Pro Wrestling* y *Reverse Bros*. Todos llegan a jugarse.

## Más

- [docs/desarrollo.md](docs/desarrollo.md): compilar el núcleo, CI y
  releases, y la documentación técnica.
- Licencia GPL v2, como retro-go ([COPYING](COPYING)). Los juegos son de sus
  autores y esta licencia no los cubre. La fuente por defecto sale de DejaVu
  Sans (licencia Bitstream Vera, aviso en `src/deffont.h`).
