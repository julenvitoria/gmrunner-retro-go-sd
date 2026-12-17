# Qué hace la conversión, explicado fácil (con *Maldita Castilla*)

*[Read in English](converting.md) · [Volver al README](../README.es.md)*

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
