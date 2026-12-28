# Juegos probados

*[Read in English](games.md) · [Volver al README](../README.es.md)*

Medidos en la consola (Game & Watch de Zelda, por ST-Link) con el núcleo
0.4.20 a 0.4.37; las versiones posteriores solo los han acelerado. La
velocidad son los pasos por segundo del juego frente a los que pide. Los 26
arrancan y responden a los botones.

Aquí no se incluye ni se comparte ningún juego ni ningún pack: cada uno
descarga el juego de la página de su autor y hace el pack con esa copia
(donde hay enlace, es la descarga oficial).

**Van bien, a su velocidad:**

| Juego | En la consola | Notas |
|---|---|---|
| [*Maldita Castilla*](https://locomalito.com/games/maldita-castilla) (Locomalito) | 60/60 | También con el filtro del juego; jugado hasta el 2.º nivel |
| *Chip 'n Dale* | 60/60 | |
| *Biomass: Growth* | 60/60 | Una superficie de 3 MB no cabe; no se nota |
| [*Gaurodan*](https://locomalito.com/games/gaurodan) (Locomalito) | 60/60 | El disparo en B |
| *Reverse Bros* | 60/60 | |
| *Pull Chain* | 60/60 | |
| *Jester's Helper* | 60/60 | |
| *Sokobrawn* | 60/60 | |
| *Not Very Pro Wrestling* | 60/60 | Se empieza con A (izquierda y derecha a la vez) |
| *Squeek the Meek* | 59/59 | |
| *Plague* | 59/59 | |
| *Kikai* | 57-59/60 | |
| *Pentasma* | 58-60/60 | Con la 0.4.42; 53 con muchos enemigos; se dibuja un fotograma de cada 3 o 4 |
| *Livid Meadow* | 58/60 | Las ayudas del juego dicen B para saltar; aquí es A |
| *Super Crate Box* (Vlambeer) | 50/50 | La intro del logo va a unos 33 |
| *Hyper Princess Pitch* | 40/40 | |
| *Smoothie Galaxy* | 30/30 | TIME es la pausa (P) |
| *Spelunky Classic HD* | 30/30 | Una pausa de 0,7 s al crear cada nivel |
| *Jimmy's Lost Fruits Journey* | 30/30 | |

**Van, pero no del todo:**

| Juego | En la consola | Qué le pasa |
|---|---|---|
| *Pac-Man ROM* | 26/30 en el laberinto | Una pausa de 4 s al entrar (el propio juego genera ruido en un bucle) |
| *Tempus Locus* | 21-30/30 | La primera sala va a 21; la segunda, a su velocidad |
| *Frantic Dimension* | 48-60/60 | Unos 15 s lentos al crear la fase |
| *Rolling Bird* | 47/60 | La lógica del juego ya no cabe en un fotograma |
| *Neo-Gensokyo* | 32-49/60 | 32 con muchas balas en pantalla; los diálogos, 47-49 |

**La música que faltaba.** Hasta las herramientas de la 0.4.42, a los packs
de diez de estos juegos les faltaban los sonidos que el juego guarda fuera de
su archivo de datos (música en `.ogg` sueltos, grupos de audio): *Biomass:
Growth*, *Hyper Princess Pitch*, *Jester's Helper*, *Jimmy's Lost Fruits
Journey* (casi todos sus sonidos), *Kikai*, *Neo-Gensokyo*, *Not Very Pro
Wrestling*, *Plague*, *Reverse Bros* y *Tempus Locus*. Hay que volver a hacer
esos packs con las herramientas de la 0.4.43, a partir del juego entero tal
como se descarga, y usar el núcleo 0.4.43.

**No se pueden jugar:**

| Juego | Por qué |
|---|---|
| *Choky Suppression* | El mundo es 3D y no se dibuja; menús y marcador, sí |
| *Dark Spasm* | El mundo es 3D y no se dibuja; los menús, sí |

**Cuánto más rápido** (de la primera medida, con la 0.4.20, a la 0.4.37):

| Juego | 0.4.20 | 0.4.37 |
|---|---|---|
| *Chip 'n Dale* | 45/60 | 60/60 |
| *Biomass: Growth* | 45/60 | 60/60 |
| *Tempus Locus* | 9-10/30 | 21-30/30 |
| *Pac-Man ROM* | 15,6/30 | 26/30 |
| *Frantic Dimension* (textos) | 16-36/60 | 54-60/60 |
| *Neo-Gensokyo* | 19-27/60 | 32-49/60 |
| *Rolling Bird* | 33/60 | 47/60 |
| *Pentasma* | 16-19/60 | 36/60 (0.4.42: 58-60/60) |

Las optimizaciones dan exactamente los mismos fotogramas en los 26 juegos:
hacen lo mismo con menos trabajo.

Lo que falta en los de la segunda tabla tiene arreglo, pero cada uno pide
su propio trabajo (el intérprete de GML, el 3D...): se hará si alguien lo
pide. Detalles de lo medido y de lo optimizado, en los mensajes de los
commits de la 0.4.20 a la 0.4.35.
