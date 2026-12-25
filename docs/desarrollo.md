# Desarrollo

*[Read in English](development.md) · Vuelve al [README](../README.es.md)*

## Compilar

```
make -C port          # el núcleo: port/gmr.bin, que en la tarjeta va en /cores/
make && make test     # el intérprete para PC, sin pantalla, y sus pruebas
```

El núcleo necesita el GCC de Arm (`arm-none-eabi-gcc`); el SDK de los
núcleos externos de retro-go va incluido en `port/sdk`. El del PC, solo `gcc`
y `make`. Cómo se usa el de PC para probar un juego (fotogramas a PNG,
teclas a guion, sonido a WAV): [engine.md](engine.md#build-and-run).

## CI y releases

Cada push compila y prueba el intérprete de PC y compila el núcleo; deja como
artefactos `gmr.bin`, su ELF y su mapa, y `gmrunner-tools-<ref>.zip`
(`gmr_prep.py` y lo que necesita). Una etiqueta `vX.Y.Z` crea además una
release con `gmr.bin`, ese zip y las licencias (`LICENSES.txt` y `COPYING`,
también dentro del zip), **como borrador**: nadie la ve hasta que se
publica a mano. El núcleo muestra la versión de la etiqueta en **Info** del
menú (si no, la de `port/VERSION`). En ninguno de los dos va nada de ningún
juego.

## Documentación técnica (en inglés)

- [engine.md](engine.md): cómo se lee y se juega un `data.win`, lo medido en
  el PC, el formato del pack y las herramientas de `tools/`.
- [port/README.md](../port/README.md): el núcleo de la consola: memoria,
  pantalla, sonido, botones, guardados, pruebas con gwemu y velocidad.
