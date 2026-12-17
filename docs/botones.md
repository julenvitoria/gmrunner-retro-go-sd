# Configurar los botones (`.keys`)

*[Read in English](buttons.md) · [Volver al README](../README.es.md)*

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

## Cómo se proponen

`gmr_prep.py` escribe el `.keys` con [`tools/gmkeys.py`](../tools/gmkeys.py),
que lee las teclas que consulta el juego y por el nombre de sus variables
deduce para qué sirve cada una: el disparo o ataque siempre en B, Intro en
GAME, Esc en TIME, el resto en combinaciones. Deja sin botón las teclas que
cierran o reinician el juego, las de depuración y las de un chat, y repite
las líneas de GAME y TIME en START y SELECT para la consola de Zelda. Las
que no reparte las anota como comentario al final del archivo. Cuando el
juego no dice para qué es una tecla, es una suposición: edita el archivo a
tu gusto.

Algunas reglas para juegos concretos:

- **«Botón 1» y «botón 2»:** si el juego llama así a sus teclas y no tiene
  ninguna de ataque, el botón 1 es el disparo y va en B (los de Locomalito,
  *Maldita Castilla* y *Gaurodan*: el disparo en `key_button1`, el salto en
  `key_button2`).
- **Esc que también cierra el juego:** si Esc lo cierra en algún momento
  (un segundo Esc con el juego en pausa) y el juego tiene pausa en P, TIME
  da P, para que pulsar TIME dos veces no lo cierre (*Smoothie Galaxy*).
- **W/A/S/D:** la cruceta da W/A/S/D en vez de las flechas cuando el juego
  se mueve con ellas (consulta menos de tres flechas, o sus nombres dicen
  que W/A/S/D son las del jugador 1: *Chip 'n Dale*).
- **Izquierda y derecha a la vez:** dos movimientos opuestos que el juego
  consulta pulsados a la vez, y que la cruceta no puede dar, reciben un
  botón que da los dos (*Not Very Pro Wrestling* empieza así).
