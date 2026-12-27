# Cómo se hace un perfil de consola en este firmware

Manual de trabajo. Si eres una IA que entra a este proyecto, lee esto entero antes de tocar nada. Si eres Alexei,
esto es lo que me has visto hacer, escrito para que no dependa de mí.

Todo lo que sigue va de **modos de píxel cuadrado**: colocar la imagen de una consola en la salida de modo que cada
píxel de consola ocupe un número exacto de píxeles de pantalla. No va de presets ni de sincronía.

---

## 1. Dónde está todo

- `src/video/ModeTable.h` — la estructura de una fila y las reglas, en comentarios. **Léela entera.**
- `src/video/ModeTable.cpp` — las filas de cada consola y el código que las aplica.
- `CLAUDE.md` — el diario del proyecto: lo medido, lo probado y descartado, y por qué.

Una consola migrada a la plantilla son **filas de datos y una línea en el resolvedor de botones**. Nada más. Si te ves
añadiendo condiciones sueltas por el código, párate: eso es lo que estamos desterrando.

---

## 2. La regla de fondo

**Cada fila se basta sola.** Una fila tiene todos los valores de su modo y no lee nada de otro modo, otro ancho, otro
perfil ni del preset. Si un modo necesita un valor, ese valor va en su fila aunque se repita veinte veces en la tabla.

Repetir datos es barato. Ir a buscarlos a otro sitio es lo que ha dado todos los disgustos de este proyecto.

Corolarios:
- **La memoria (reloj y fase de la RAM) es de cada modo.** Nunca se comparte, nunca se deja al preset.
- **Lo que se aprende va a la plantilla, no al perfil.** Si corriges un fallo del chip en una consola, aplícalo en
  `modeTableApply` para todas. Ejemplo real: la regla de paridad de la escala vivía en el Saturn y seis modos de la
  PC-Engine la necesitaban sin saberlo.
- **El reloj se escribe primero y una sola vez.** Si se escribe después de colocar la imagen, el PLL se reengancha y
  lo colocado deja de valer. Esto hizo que varios modos cargaran basura.

---

## 3. Los campos de una fila

Identidad (con qué se busca la fila):

| Campo | Qué es |
|---|---|
| `profile` | La consola, de `settingsProfile()` |
| `output` | 720 o 1080 |
| `norm` | La norma: `NORM_PAL50` (PAL a 50 Hz), `NORM_PAL60` (consola PAL a 60 Hz) o `NORM_NTSC` (NTSC, siempre 60 Hz). Cada una es una máquina con filas propias y no comparte nada con las otras. Qué norma hay conectada lo decide `modeTableNorm()`: preset PAL = PAL 50; a 60 Hz, hoy, la norma en que se midió esa consola (Saturn = PAL 60, las demás = NTSC). Pendiente: detección automática y elección a mano |
| `scaling` | El modo: 720p 1 = x3 4:3, 4 = x3 16:9, 3 = x4, 2 = x5. 1080p 3 = x4 16:9, 7 = x4 4:3, 4 = x5 16:9, 8 = x5 4:3 |
| `button` | El botón, con los códigos del firmware: 1 = 320 px, 2 = 256 px, 3 = 320 px entero, 4 = 352 px entero, 5 = CRT, 6 = CRT 352 |

Valores (lo que se escribe en el chip):

| Campo | Qué es |
|---|---|
| `adc` | Reloj del ADC (PLLAD_MD) |
| `ifHrst`, `ifHbSt2`, `ifHbSp2` | Los valores de línea del IF que van con ese reloj |
| `hscale` | Escala horizontal. **Es un divisor**: bajarlo ensancha. Tope 1023, y es del chip |
| `vscale` | Escala vertical. 2048 ÷ multiplicador: x3 = 683, x4 = 512, x5 = 410 |
| `hbSt`, `hbSp` | Blanking de memoria |
| `dHbSt`, `dHbSp` | Ventana de pantalla, el borde horizontal |
| `dVbSt`, `dVbSp` | Borde vertical |
| `ifVbSt`, `ifVbSp` | Recorte vertical del IF |
| `hbinSp` | Desplazamiento horizontal del IF |
| `memClock`, `memPhase` | La RAM de ESTE modo. Códigos: 2 = realimentado, 3 = 162 MHz, 4 = 144, 5 = 185, 7 = 129, 8 = 108. **El 0 no es 108 MHz: significa «no escribir»** y deja la fila sin memoria propia. Si el volcado dice `PLL_MS 0` (108 MHz), en la fila va un 8. Una fase 0 tampoco se escribe |
| `hsSt`, `hsSp`, `vbSt`, `vbSp` | Sincronismo y blanking de la salida. 720p: 16 / 144 y 14 / 16. 1080p: 20 / 72 y 94 / 96 |
| `hscaleByps` | Bypass de la escala horizontal (`VDS_HSCALE_BYPS`). 0 en todas salvo las filas que lo pidan (las de la PC-Engine a HScale 1023 llevan 1, como su código viejo). No se deduce del valor: el Saturn va a 1023 medido con el bypass apagado. Una fila que no lo escribe vale 0 |
| `lines` | Estado de «Líneas» de la fila: 0 = modo normal, 2 = DOLOR (cuadro PAL de 288 líneas aplastado en vertical). Forma parte de la clave de búsqueda (`modeTableFind` lo lee de `linesDolorActive()`), así que un DOLOR es una fila propia y completa (reloj, IF, ventana, memoria): no toma nada de la fila normal. Regla de la plantilla: una fila con `lines = 2` apaga las scanlines. Se omite = 0. El DOLOR del Saturn son 4 filas (720p x3 4:3 y 16:9, 1080p x4 16:9 y 4:3, solo 320 px y solo PAL). Mega Drive y SNES aún tienen el suyo en `applyLinesOverride`. |
| `wholeMultiple`, `errorPerMille` | Solo apuntes: si el reloj es múltiplo exacto y el error de forma en milésimas de por ciento |

Todos salen tal cual del volcado del firmware. No hay que calcular ninguno salvo la escala.

---

## 4. Cómo se mide un modo

### 4.1 Antes de calcular nada

1. **Cuenta las columnas de la captura.** La rejilla de 256 da unas 15 o 16 celdas; las de 455 líneas (320 y 352)
   dan 19 o más. Si no sabes qué rejilla es, no des ningún número: pregunta.
2. **Mira el lienzo de la captura.** 720p en 16:9: 2560 x 1440. 720p en 4:3: 1920 x 1440. 1080p en 16:9: 1920 x 1080.
   1080p en 4:3: 1440 x 1080. Un modo de 16:9 capturado en un lienzo de 4:3 sale aplastado un 25 % y te hará calcular
   disparates.
3. **Comprueba que la rejilla corresponde al botón.** Los botones del reloj de 7,16 MHz (320/352 y CRT 352) se miden
   y se bordean con la de 352, nunca con la de 320: la de 320 enseña menos pantalla y el borde acabaría tapando algo
   que un juego de 352 sí usa. El botón estrecho va con la de 256.

### 4.2 Botones de píxel cuadrado

El criterio es **celda cuadrada**, y se mide en los dos sentidos. Medir solo el ancho contra un objetivo teórico es la
fuente de la mitad de los errores.

```
se comparan el ancho y el alto de la celda EN LA MISMA CAPTURA, sin convertir nada
alto esperado en la captura: 720p x3 = 96, x4 = 128, x5 = 160; 1080p x4 = 64, x5 = 80
HScale nuevo    = HScale actual × (celda de ancho ÷ celda de alto)
```

Un paso de HScale vale `1 ÷ HScale` en tanto por uno: con 600, un paso es 0,17 %. Si la diferencia que persigues es
menor que un paso, ya no hay nada que ganar.

### 4.3 Botones CRT

El CRT **no busca píxel cuadrado**, busca el ancho que daba una tele de la época. Y si la consola tiene dos relojes de
punto, su botón CRT cicla entre dos paradas: una para los juegos de cada reloj.

La regla de medir es esta y ninguna otra:

> cada parada, enseñando SU tipo de juego, tiene que ocupar el mismo ancho de pantalla que la otra.

Es decir que **no se ven iguales con el mismo patrón delante**, y eso es correcto, no un fallo. Un juego ancho en la
parada estrecha se sale por los lados: para eso existe la otra parada.

```
ancho de referencia = px por píxel de la parada 1 × columnas de su juego
HScale de la parada 2 = HScale actual × (ancho actual de la parada 2 ÷ ancho de referencia)
```

---

## 5. El reloj del ADC

El reloj dice cuántas muestras se toman por línea de consola. Lo bueno es que sea un **múltiplo exacto** de las
muestras que tiene la línea de esa consola, porque así cada píxel recibe el mismo número de muestras.

- PC-Engine: 341,33 muestras por línea a 5,37 MHz → múltiplos 1024, 2048, 3072. A 7,16 MHz son 455 → 2275, 2730.
- Saturn y GameCube: 427 por línea → 2135, 2562. Y 455 para sus modos de 352.

Límites medidos en la placa, no teóricos:

- **Techo 2562.** A 2730 el registro se queda en 2721 y las columnas salen desiguales.
- **Suelo 1750.** Por debajo la imagen no es usable. A 1024 sale rota del todo.
- **HScale tope 1023**, que es del chip: `VDS_HSCALE` es un campo de 10 bits. Un modo pegado al tope no puede
  ensanchar más, y la única salida es bajar el reloj, porque la escala sube con él.

Y una cosa aprendida a base de probar: en el 1080p de la PC-Engine, bajar al múltiplo de 5,37 MHz rompe la imagen en
cuanto se mete el borde. Los dos botones del punto de 7,16 MHz sí lo aceptaron. Antes de insistir con un reloj, mira
en `CLAUDE.md` si ya está probado y descartado.

---

## 6. Añadir una consola nueva

1. **Una línea en `modeTableButton()`**, diciendo qué significa el paso del ciclo de tamaño en esa consola. No es
   igual en todas: en la PC-Engine y la SNES el paso 1 es el CRT, en la Mega Drive es su botón de 320.
2. **Una fila por cada estado**, con todos sus campos.
3. Nada más. La búsqueda, la aplicación, el orden del reloj y la regla de paridad ya están hechos.

Mientras una consola no tenga filas, sigue con el código viejo y no se entera de nada. Se puede migrar modo a modo.

### 6.1 Qué botones ofrece la web: lo decide la tabla (desde v155j)

El firmware dice a la web qué botones tienen fila y la web **oculta el que no la tiene** (un botón sin fila no colocaría nada, y
quien no ve el log no sabe por qué no hace nada). Funciona así:

- `modeTableRowsReport()` (ModeTable.cpp) recorre las filas de la consola en uso y de la norma conectada y escribe al final de la
  línea de datos ` rw=` + 16 dígitos hex: un byte por modo, en este orden: 720p x3 4:3, 720p x5, 720p x4, 720p x3 16:9, 1080p x4 16:9,
  1080p x5 16:9, 1080p x4 4:3, 1080p x5 4:3. En cada byte, el bit 0 es el botón 1 (320 px), bit 1 = 256 px, bit 2 = 320 / 352 px,
  bit 3 = 352 px, bit 4 = CRT, bit 5 = CRT 352 (los códigos de botón de las filas). No cuenta el fallback de la Saturn ni las filas DOLOR.
- Una consola sin ninguna fila en la tabla no manda el campo y la web sigue con sus reglas de siempre para ella.
- En la web (`webui/src/index.ts`, `updateWorkScreen`): `parseRowsMask`, `rowSlot`, `ROW_SLOTS_OF_MODE`. Con el campo presente se
  oculta: el botón de un modo sin ninguna fila (salvo que sea el activo), la forma 4:3 / 16:9 sin fila (salvo la activa), los
  botones 256 px y CRT sin fila, y los botones de ancho 320 / 352 px sin fila (`tableNo320`, `tableNo352`).
- La línea de datos tiene un límite de 1280 bytes (`sendStatusBar`, Si5351Manager.cpp). Quien añada un campo recuenta el peor caso:
  lo que no cabe se corta sin avisar.

**Al trasladar una consola al sistema de perfiles (tabla):**
1. En el firmware no hay que hacer nada: en cuanto tenga filas, manda `rw=` por sí sola.
2. En la web, si sus botones de ancho no son los de la PC-Engine (bit 2, 320 / 352 px) ni los de la Saturn (bits 0 y 3), añadir su bit
   en `tableNo320` / `tableNo352`. Si usa los mismos que alguna de las dos, tampoco hay que tocar nada.
3. Comprobar con el volcado que el byte de cada modo es el esperado (la comprobación fuera de placa que se hizo: compilar la función
   real contra la tabla real y listar el campo por consola y norma).
4. Las reglas antiguas de la web (listas de modos ocultos a mano, p. ej. `pceX5Hidden`, `sat60x5`, `wbt`) **NO se quitan hasta que
   TODAS las consolas estén trasladadas** (decisión de Alexei, 23-12). Conviven con `rw=`. Cuando llegue ese momento, quitarlas una a
   una, comprobando que cada botón sigue saliendo y desapareciendo bien.

### Orden de trabajo recomendado

Un modo cada vez, y cada uno cerrado antes de pasar al siguiente:

1. Poner el modo y el botón.
2. Capturar con la rejilla que toca y el lienzo que toca.
3. Volcar.
4. Medir, dar el HScale, probarlo, comparar.
5. **Escribir la fila con los valores del volcado bueno.**
6. Siguiente.

El paso 5 no se salta nunca. Un número que solo está en la conversación es un número perdido.

---

## 7. Errores en los que ya he caído

Están aquí para que no se repitan:

- Dar un HScale sin saber qué rejilla llevaba la captura. Lleva a números disparatados y a perder una tarde.
- Medir solo el ancho de la celda. La vertical no miente y es la que dice si está cuadrada.
- Comparar las dos paradas del CRT con el mismo patrón delante. No se comparan así.
- Calcular la ventana de un modo nuevo por proporción desde otro modo. La escala sí sale por proporción; la ventana
  no, hay que colocarla a mano.
- Perseguir un paso de escala cuando la referencia contra la que comparas tiene más incertidumbre que ese paso.
- Escribir en el código un valor que no es igual en todos los modos. Si cambia de un modo a otro, es un campo de la
  fila, no una constante.

---

## 8. Lo que no se toca

- El OLED, en nada.
- La actualización por web.
- El README.md del repositorio de GitHub.
- Los valores que vienen de un volcado medido en la placa: esos no se marcan nunca como «sin probar».
- Fiarse de la fórmula proporcional al cambiar el reloj ADC. Con el reloj cambiado, HScale NO sigue al reloj: el ancho va con
  1 / HScale y la fórmula falló un 3 % (fila 65: 724 daba 4,713; la buena fue 703). Medir siempre en la rejilla.
- Medir un modo solo con una rejilla fija. Una imagen fija se ve igual congelada que en directo: comprobar siempre que el
  modo se mueve (el 1080p x5 16:9 de 320 / 352 px estaba congelado con IF HRST 1241; sus hermanas del mismo reloj llevan 1251).
- Creer que una línea corrupta al cambiar de modo es de la RAM o del FTL sin comparar volcados. Comparar el volcado con la
  línea y el limpio, registro a registro: así salió que el chip mueve el coast de la sync (SP_H_CST_SP, 5_4F / 5_50) al
  cambiar de reloj ADC (1655 en lugar de 256 de la receta del ODV).

---

## 8. Reglas de la secuencia de carga, para cualquier perfil

Lo aprendido con la PC-Engine, aplicado ya a la plantilla (ModeTable.cpp / Integer1080.cpp) para que cualquier perfil nuevo
lo lleve de serie:

1. **Reloj ADC primero** (`modeTableClock`), luego la memoria con su reset y la colocación al final.
2. **Memoria y reset en un solo sitio** (`memApplyAndReset`): si el reloj o la fase de la memoria cambian, se espera 20 ms antes
   del reset de la SDRAM (la PLL de la memoria tarda un instante). Sin cambio, no se espera.
3. **El coast de la sync se devuelve tras la colocación** (`syncCoastHold`): al cambiar el reloj ADC el chip recalcula el coast
   y, con un ODV, entran los pulsos falsos. Solo escribe los cuatro registros del coast del estado en vigor (guardado o receta).
4. **Nada de cambiar a mano lo que la receta del ODV escribe** sin pasar por esa función.
5. El FTL (frame time lock) vuelve a medir tras cada cambio de modo y durante unos segundos la imagen puede verse rota sin que
   ningún registro lo explique: comparar los volcados antes de tocar nada.

## 9. La versión del firmware en el volcado (desde v155j)

El volcado de la web se encabeza «(web UI X | firmware Y)». X es la etiqueta de la página (puede ser una copia vieja en la caché del
navegador) e Y la manda el propio firmware en la línea «mem» de la barra de estado (` fw <versión>`), tomada de `X3X4X_VERSION` en
`src/core/Version.h`. Si no coinciden, la web que se está viendo no es la del firmware. Para sacar una versión nueva el relabel (sed de
la etiqueta anterior sobre `src` y `webui/src`) ya cambia `Version.h`; no hay que tocarlo a mano.

## 10. The table is in flash (PROGMEM): do not undo it
`kRows[]` in `src/video/ModeTable.cpp` is `PROGMEM` and is read with `rowAt()` (`memcpy_P`). A const array without PROGMEM takes RAM on the ESP8266, and the free memory at rest is only ~13 KB with the log, bar and web steps aside under 11 / 10.5 / 10 KB. New rows are written as always (inside the braces of `kRows`). New const tables of any kind: PROGMEM and read with `memcpy_P`.

## 11. What the CRT button is for (read before measuring any CRT row) - REVISED 25-12, back to the suite criterion
The reference for the CRT button is Artemio's 240p Test Suite: its Grid screen is built to FILL THE 4:3 AREA at each horizontal resolution (256, 320, 352, 512), and it says that consumer TVs lose the edge (red squares) to overscan and that the grids are not perfectly centred inside the NTSC signal (that is how Hudson/NEC used each width). So a CRT row is calibrated with the grid of the width of that button reaching the visible limits of the 4:3 canvas, not with a ruler on a TV.
1. Put the console on the width the button is for (PC Engine: CRT 1 = 256 grid, CRT 2 = 352 grid, because in time a 352 picture is about 3 % wider than a 256 one).
2. Press CRT and change HScale (a larger HScale gives a narrower picture) until the grid reaches the limits of the 4:3 canvas. Centre it by hand (the suite does not centre the grids, do not centre by the suite).
3. Take the dump and the grid capture; the row is written from them. If a finer HScale step improves the shape, tell Alexei.
Values of the PC Engine 720p x3 (4:3 and 16:9) and x4: CRT 1 at ADC 2048 (x4: 2345), CRT 2 at ADC 2275; see the rows of ModeTable.cpp.
Why this and not a ruler on a TV (tried 25-12, v156/v156b, discarded): the measurement came from one HD TV. The TV zooms each input differently (overscan), the ruler matched the absolute width, and the aspect came out wrong (Monoscope circle 0.873 in the capture against 0.908 on that TV with the console straight on composite at 11.35 x 12.5 cm; the suite criterion gives a nearly round circle, 1.039). Every TV of the time had its own adjustments, so a TV is not a geometric reference. The discarded rows (89.6 % and 92.3 % of the 4:3 width) are kept as text in CLAUDE.md (entry «VUELTA AL CRITERIO DE LA SUITE») and in /tmp/ModeTable.crt-89pct-v156b.cpp while the session lasts.
Every console is its own world: check the CRT of each one with its own grids and its own widths (the 7.16 MHz rule of the PC Engine is not for other consoles). The 1080p CRT rows of the PC Engine already follow this criterion (whole width).
Open question: the Monoscope captures cannot be compared with each other without knowing which suite resolution (256, 320 or 352) was on screen.
Why this criterion (Alexei's reasoning, noted at his request): Artemio built the suite to calibrate tube TVs, and on a tube calibrated with it the grid reaches the limits; with the grid full the circle is 0.974 (2.6 % from round, inside a tube's margin); the 8:7 and 6:7 pixel aspect ratios are a digital sampling calculation used by scalers and guides, not the result of calibrating any tube; and the ruler measurement (89.6 %) was his own, taken on an HD TV that is not calibrated with the suite. This does not prove the criterion right: it is the path taken because, at that point, he did not know which one to choose. It can be reopened if evidence against it appears. The alternative values (pixel-clock PAR: 91.4 % and 94.3 %) are in CLAUDE.md.
