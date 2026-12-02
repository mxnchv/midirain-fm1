# midirain-core y midirain-fm1: diseño

Fecha: 2 de diciembre de 2026. Estado: revisado tras decidir que midirain sea un «plugin» portable (núcleo + adaptador); pendiente de aprobación.

## Qué es y por qué

midirain es un generador de notas de mxnchv: cae lluvia sobre un suelo dividido en columnas invisibles, cada columna es una nota, y cada gota que toca el suelo dispara la nota de su columna. Hoy existe como dispositivo de Max for Live (`mxnchv/midirain`) y como plugin (`mxnchv/midirain-plugin`, con el motor ya pasado a C++).

**midirain-fm1** lleva midirain dentro del sintetizador M-VAVE FM1, como una función más de su firmware abierto (`m-vave/fm1_open` V14). La idea es que dispare notas como siempre, pero **sonando con los sonidos del propio FM1**, sin ordenador, y que la lluvia se vea en la pantalla del aparato.

**Para qué de verdad:** tener un sonido con el que jugar (los del FM1, o los de cualquier otro firmware que se instale) y meterle midirain para jugar con las notas, controlándolo con los knobs. Por eso midirain no puede quedar atado a un firmware concreto: tiene que **sentirse como un plugin de efecto MIDI** que se mete en el firmware que toque, igual que un plugin se carga en cualquier DAW.

De ahí salen dos piezas:

- **`midirain-core`**: repositorio propio con midirain como «plugin»: motor, Sync, voces, sus tres páginas y su pantalla. C puro, sin saber nada de ningún firmware. Licencia **MIT** (decisión mía, a falta de que diga otra cosa), para poder entrar en firmwares GPL (oficial, Felucca), MPL (AMB-1) o MIT (A22).
- **`midirain-fm1`**: fork de `fm1_open`, público y bajo GPLv3 como exige el firmware abierto. Es el **primer adaptador**: el «DAW» que carga midirain-core. Sirve también de ejemplo para escribir el siguiente.

## Objetivos

- Que midirain se comporte como el plugin: los once controles (Density, Fall, Wind, Distance, Root, Scale, Low, High, Mode, Length, Sync), con los mismos rangos y valores por defecto.
- Que las gotas toquen una pista elegida del FM1, con su sonido (DX7, 303, 808, PSG, Pluck o sampler).
- Que la lluvia se vea en la pantalla de 240 × 240 y se maneje con los cuatro knobs.
- Que **siga lloviendo al salir de la página**, mientras se usa el resto del FM1 (secuenciador, otras pistas, edición de sonido).
- Que todo lo que ya hace el FM1 siga funcionando igual.
- **Que meter midirain en otro firmware del FM1 sea escribir solo un adaptador** (unos cientos de líneas), sin tocar midirain-core, y que la página se vea y se toque igual en todos.

## Fuera de alcance

- Varias lluvias a la vez, una por pista. Se descartó para esta versión, pero el motor debe poder tener más de una instancia para no cerrar esa puerta.
- Que cada nota coincida exactamente con el plugin. Pasar el motor a enteros cambia redondeos; basta con que se comporte igual a oído y a la vista.
- Cambiar el resto de pantallas del FM1 a Jost o a monocromo. Solo la página de midirain sigue el sistema de diseño de mxnchv.
- Un editor web para midirain-fm1.
- Escribir adaptadores para Felucca, fm1-base u otros firmwares: esta versión solo hace el de `fm1_open`, pero la frontera debe permitirlos (ver «Arquitectura»).
- Usar midirain-core en el plugin de escritorio. Queda posible, no se hace ahora.

## Lo que lo haría un fracaso aunque funcione

- Que la lluvia en segundo plano cause cortes de audio, notas colgadas o avisos de «AUDIO OVERLOAD» o «MIDI FULL» con ajustes normales.
- Que las notas de la lluvia se retrasen o se agrupen porque la pantalla tarda en dibujarse. Las notas nunca dependen del repintado (como en el dispositivo de Max).
- Que se pierdan proyectos guardados con el firmware oficial V14, o que se rompa la vuelta al firmware oficial.

## Restricciones

- **Lenguaje y CPU**: el código del FM1 (`app/`) es C11 y no usa coma flotante en ningún sitio. El motor se pasa a C con aritmética entera o de punto fijo.
- **Hilos**: la lluvia, la pantalla y el envío de notas van en la tarea de control (`groove_screen_control`, que se llama continuamente y repinta cada 33 ms). Nada en el audio ni en interrupciones.
- **Pantalla**: 240 × 240 en RGB565. Se pinta por bandas de 16 filas (`paint_fill`, `paint_mark`), y hoy solo sabe escribir con una letra de píxeles 5×7 en mayúsculas.
- **Guardado**: el registro de proyecto ocupa un sector de 4096 bytes y ya está lleno (`struct groove_project` = 4064 bytes, con `_Static_assert`). Los ajustes de midirain no caben ahí.
- **Compilación**: la vista previa web se compila en Mac con WASI SDK 27 (`../tools/build_web_mac.py`). El firmware real (`.fwsc`) necesita Windows y el compilador de JieLi 2.5.3.
- **Sistema de diseño de mxnchv** para la página: fondo negro, tinta blanca con jerarquía por opacidad (1, .55, .28, .18), líneas de 1 px al 12 %, solo Jost en 300, 400 y 500, etiquetas en inglés de una o dos palabras y wordmark `midirain` en minúsculas y espaciado.

## Enfoques considerados

1. **Una página propia que toca una pista (elegido).** La página midirain muestra la lluvia; los knobs la ajustan; las gotas tocan la pista elegida. Es lo más directo, lo más parecido al plugin y lo más fácil de llevar al aparato.
2. **Una lluvia por pista, al estilo del arpegiador.** Da más juego, pero dobla la interfaz, sube la carga de la CPU y retrasa ver algo sonando. Queda para más adelante; el motor se escribe de forma que lo permita.
3. **Un firmware que sea solo midirain.** Descartado: se perdería el secuenciador y todo lo demás del FM1 sin ganar nada.

## Arquitectura: midirain como plugin, el firmware como DAW

Hay al menos tres familias de firmware para el FM1, sin base común: el oficial de M-VAVE (`fm1_open`), la familia Felucca (Felucca, SLOOP, Dinghy, Araminta, con su propia capa `hal/`) y la familia fm1-base (AMB-1, A22, sobre el SDK AC79 del fabricante del chip). Todas corren en el mismo aparato (pantalla de 240 × 240 en RGB565, cuatro knobs, los mismos botones), pero cada una dibuja, lee botones, toca notas y guarda datos a su manera. Algunas van muy justas: A22 usa unos 466 de 475 KB de RAM, y Dinghy rechaza al compilar divisiones de 64 bits y llamadas a la ROM del chip.

```
   firmware (el «DAW», adaptador)           midirain-core (el «plugin»)
   tiempo, tempo, play/stop, REC   ──▶
   notas que entran (Held)         ──▶     motor, Sync, voces
   K1–K4, SEL, PLAY                ──▶     sus tres páginas
   «dibuja estas filas»            ──▶     su pantalla con Jost
                                   ◀──     notas que salen (on/off)
   guardar / cargar con el proyecto ◀─▶    sus ajustes como bloque de bytes
```

### Reglas del núcleo (midirain-core)

- C11 puro. Solo `<stdint.h>`, `<stddef.h>` y `<string.h>`. Sin coma flotante, sin divisiones ni multiplicaciones de 64 bits que necesiten funciones de biblioteca, sin `malloc`, sin variables globales: todo vive en una estructura `mr_instance` que pone el firmware (y así cabe más de una).
- Memoria: la instancia ≤ 6 KiB de RAM (comprobado con `_Static_assert`). Flash: código + fuente Jost ≤ 48 KiB.
- Nunca toca hardware ni llama al firmware por su cuenta: todo lo que necesita lo recibe en las llamadas o lo pide por las funciones del adaptador.
- Se prueba entero en un ordenador (pruebas en C nativo) y se puede ver en un simulador propio en el navegador, sin ningún firmware.

### La frontera (API del plugin)

El firmware → midirain (llamadas del adaptador):

- `mr_init(inst, seed)`, y `mr_state_load(inst, bytes, n)` / `mr_state_save(inst, bytes, cap)`: un bloque de bytes versionado y con CRC; el firmware lo guarda con el proyecto sin saber qué lleva. Un bloque inválido o ausente da los valores por defecto con la lluvia apagada.
- `mr_process(inst, now_ms, const struct mr_host_time *)`: el «bloque de proceso». El firmware lo llama desde su bucle principal (no desde el audio), cuantas más veces mejor y como mínimo cada 10 ms. `mr_host_time` lleva tempo en BPM (0 si no se sabe), si el transporte va, el paso actual del secuenciador y si hay grabación en directo o por pasos.
- `mr_note_in(inst, note, velocity)`: notas que el firmware considera entrada de midirain (Held).
- Controles: `mr_knob(inst, k /*0..3*/, delta)`, `mr_next_page(inst)`, `mr_toggle(inst)`.
- Pantalla: `mr_draw_rows(inst, y0, rows, uint16_t *rgb565, stride, now_ms)` pinta las filas pedidas de su pantalla de 240 × 240 en un búfer del firmware; `mr_dirty(inst, &y0, &y1)` dice qué filas han cambiado. Así sirve tanto para firmwares que pintan por bandas (como el oficial) como para los que tienen la pantalla entera en memoria.

midirain → el firmware (funciones que el adaptador da al iniciar, como punteros en `struct mr_host`):

- `send(ctx, status, note, velocity)`: cada nota que sale, ya con su note-off a su hora y el tope de voces aplicado. El adaptador decide adónde va (una pista, el MIDI de salida o ambos) y en qué canal.
- `track_name(ctx, buf)` (opcional): el texto de la derecha de la cabecera, por ejemplo «T1 · DX7». Si el firmware no tiene pistas, puede dar su propio texto o nada.
- `track_count(ctx)` (opcional): cuántas opciones tiene el control Track. Si es 0, Track no aparece y su hueco queda vacío.

Lo que siempre es del adaptador, nunca de midirain: con qué botones se abre y se cierra la página, qué hace PLAY fuera de ella, si se tragan las teclas en modo Held, si la grabación graba la lluvia, y dónde guarda el bloque.

### Repositorios

- `midirain-core` (MIT): `include/midirain.h` (la API de arriba), `src/`, la fuente Jost generada y su licencia SIL OFL, `tests/`, `sim/` (simulador web propio, compilado con WASI SDK, para ver la página sin firmware), `tools/` (generador de la fuente) y `PORTING.md`: guía en español para escribir un adaptador, con el de `fm1_open` como ejemplo.
- `midirain-fm1` (GPLv3): fork de `fm1_open` que incluye `midirain-core` como submódulo de git en `third_party/midirain-core` (como hacen Felucca o AMB-1 con sus dependencias) más el adaptador en `app/midirain_adapter.c`.

## Diseño

Lo que sigue describe cómo se comporta midirain y, cuando habla de botones, pistas, guardado o grabación, cómo lo resuelve el **adaptador de `fm1_open`**. Las rutas `app/midirain/…` de las secciones siguientes pasan a ser `src/…` de midirain-core; lo que toca a `app/screen.c`, `app/midi_router.c` y `app/project.c` es el adaptador.

### Motor (en midirain-core)

- Paso a C de `midirain-plugin/src/engine/Engine.{h,cpp}` y `GridClock.h`, con la misma física y el mismo orden de sorteos aleatorios, y el mismo LCG (`state * 1664525 + 1013904223`).
- Toda la aritmética en punto fijo (por ejemplo, Q16 para posiciones y velocidades). Las potencias (`pow` en el tamaño de gota y en la curva de Distance) van con tablas precalculadas.
- Memoria fija, sin reservas dinámicas: hasta 400 gotas, 160 salpicaduras y 128 columnas, como en el plugin. El estado va en una estructura, para poder tener varias instancias más adelante.
- Escalas, rangos y valores por defecto, iguales que en el plugin: Density 30 %, Fall 40 %, Wind 10, Distance 50 %, Length 150 ms, Mode Scale, Root C, Scale Minor, Low C2 (48), High C4 (72), Sync Free. Notación de notas de Live: C3 = 60.

### Notas

- Cada impacto envía una nota a la pista elegida (Track) como si fuera una tecla: un mensaje de nota por el canal de entrada de esa pista, por la misma vía que usa el teclado del panel (`groove_midi_local`, que respeta Local Off y la salida MIDI de las teclas).
- Length: cada nota lleva su note-off programado. Hay una cola de note-offs que la tarea de control vacía al llegar su hora. Al apagar la lluvia o cambiar de pista se apagan todas las notas pendientes.
- Sync: con un valor distinto de Free, los impactos se acumulan (una nota por altura, la de más velocity) y suenan en la siguiente línea de la rejilla. *(Decisión mía.)* La rejilla va en tiempos rectos al tempo actual del FM1 (`groove_tempo_current`, que ya refleja el reloj MIDI externo si se sigue a uno) y no sigue el swing. Con el transporte en marcha se pone en fase en cada cambio de `play_step`; las divisiones más finas que un paso y los tresillos se interpolan entre cambios con `fm1_millis()`. Parada, la rejilla corre libre al tempo actual.
- Held: las columnas son las notas que llegan al canal de entrada de la pista elegida (Track), de grave a agudo: del teclado del panel cuando estás en la página midirain (las teclas tocan la pista de la lluvia, sea cual sea la pista seleccionada) y de MIDI externo (DIN, USB o BLE) siempre, también fuera de la página, como la entrada del plugin. Sin notas pulsadas llueve en silencio. *(Decisión mía.)* Fuera de la página, el teclado del panel toca la pista seleccionada como siempre y no cambia las columnas.
- **Las notas que eligen columnas no suenan**, como en el plugin, donde la entrada no pasa a la salida. En modo Held, mientras llueve, esas notas se interceptan antes de llegar a la pista: las teclas del panel en la página y, para el MIDI externo, en `fm1_app_midi_received` (`app/midi_router.c`), que es código de la app. Así una nota de la lluvia nunca corta una tecla que tienes pulsada.
- *(Decisión mía.)* Si el secuenciador o tus teclas tocan la misma pista y la misma nota que la lluvia, los note-off pueden cortarse entre sí. Se acepta; la página recomienda una pista libre, pero no lo impide.
- **Límite de polifonía** *(decisión mía)*: la lluvia nunca tiene más notas sonando a la vez que voces tiene la pista (8, `GROOVE_VOICES`). Si llega una más, se adelanta el note-off de la más antigua. Con Density alta y Length larga suena algo distinto que el plugin, pero no satura ni llena la cola MIDI. El requisito de no cortar el audio se cumple con cualquier ajuste.
- **Grabación** (decidido): el grabador está en la biblioteca cerrada del SDK y graba todo lo que entra por la vía de las teclas en pistas NORMAL. Por eso:
  - **Grabación en directo** (REC con el secuenciador en marcha): la lluvia **se graba**. Es una forma de capturarla en un patrón.
  - **Grabación por pasos** (REC con el secuenciador parado): la lluvia **se calla** mientras dure, porque soltar todas las notas avanza un paso y la lluvia avanzaría los pasos sola. Los note-off pendientes se envían igualmente. Se detecta con `groove_edit_recording()` y el estado del transporte (`groove_get_view`).
  - Las pistas en modo PLAY nunca graban, como siempre.

### Lluvia en segundo plano

- La lluvia avanza en cada pasada de la tarea de control, esté o no la página a la vista, usando `fm1_millis()` para el tiempo transcurrido (con el mismo tope de paso, 0,1 s).
- **PLAY**, dentro de la página midirain, la enciende y la apaga. Fuera de la página, PLAY sigue siendo el transporte del secuenciador.
- Mientras llueve fuera de la página, la cabecera de las demás páginas lleva una marca discreta de que está lloviendo (a decidir por quien lo construya, sin colores).

### Página midirain

- **Entrar**: mantener HOME y pulsar ARP. **Salir**: HOME.
- **Disposición** (opción A del boceto aprobado):
  - Cabecera (0–25 px): wordmark `midirain` en Jost 300, espaciado; tres puntos que indican la página; a la derecha, la pista que suena («T1 · DX7») en tinta al 55 %. Línea de 1 px debajo.
  - Lluvia (26–192 px): gotas como trazos finos cuya opacidad y grosor dependen del tamaño, salpicaduras como arcos que se desvanecen en 450 ms, y suelo como una línea al 12 % con un destello por columna que dura 400 ms.
  - Línea de estado (≈ 210 px): por ejemplo «C minor · 1/16», en tinta al 28 %.
  - Pie (214–240 px): cuatro valores alineados con K1–K4. Nombre en Jost 9 px al 55 % y valor en 10,5 px en tinta, con cifras tabulares.
- **Tres páginas en el pie**; **SEL** pasa de una a otra (1 → 2 → 3 → 1):

  | Página | K1 | K2 | K3 | K4 |
  |---|---|---|---|---|
  | 1 · Rain | Density | Fall | Wind | Distance |
  | 2 · Notes | Root | Scale | Low | High |
  | 3 · Play | Mode | Length | Sync | Track |

- En la página Notes, cada columna lleva su nota escrita bajo el suelo, con el tono raíz en tinta y el resto al 55 %. En modo Held, los cuatro valores de esa página se atenúan.
- Se entra siempre en la página 1.
- **Jost en el firmware**: las letras se dibujan desde mapas de bits de Jost generados de antemano, con suavizado en niveles de gris, solo con los caracteres ASCII imprimibles y solo en los tamaños de la página (aprox. 7,5, 9, 10,5 y 11 px, en los pesos usados). Se generan con un script desde los `.ttf` del sistema de diseño (licencia SIL OFL, que se incluye) y se compilan como tablas constantes.
- **Rendimiento**: solo se repintan las bandas que cambian. Si una lluvia densa no llega a 30 fps en el aparato, se baja la frecuencia de la animación, nunca la de las notas.

### Guardado

- Los ajustes de midirain (once controles, Track y si llueve o no) se guardan con cada proyecto en un bloque propio fuera del registro de proyecto, siguiendo el ejemplo de cómo `project.c` guarda la afinación por ranura (`tuning_sector`, con su propio diario).
- Un proyecto sin bloque de midirain arranca con los valores por defecto y la lluvia apagada.
- *(Decisión mía.)* La exportación e importación de proyectos por el Workbench **no cambian** en esta versión: siguen con el formato de V14 (el protocolo de `app/transfer.c` acepta tamaños fijos, y cambiarlo rompería la compatibilidad con el Workbench oficial). Por tanto, los ajustes de midirain solo se guardan en el propio aparato y no viajan en las copias de seguridad. Llevarlos en la exportación queda para una versión posterior.

### Simulador web y pruebas

- El simulador web (`web/engine/`, `sdk/Simulator.js`) muestra la página midirain como el aparato, para iterar en Mac sin flashear.
- Pruebas del motor en el ordenador (C nativo): columnas por escala y rango, Held, ventana de velocity, cola de Sync, rejilla y comparación aproximada con `tests/parity.txt` del plugin (las mismas notas, con margen de tiempo por el redondeo).

### Versión e instalación

- El firmware se identifica como «midirain-fm1» con su propia numeración (0.1, 0.2…), sin tocar la cadena de versión de M-VAVE más que lo que haga falta.
- Se instala con el FM1 Workbench como cualquier `.fwsc`, y debe poder volverse al firmware oficial V14 y al de fábrica V15.

## Lo que queda a quien lo construya

- El formato exacto del punto fijo y de las tablas de potencias.
- Dónde exactamente guardar el bloque de midirain en la flash (sector propio o junto al de afinación, si cabe).
- La marca de «llueve» en las demás páginas.
- El script que convierte Jost a mapas de bits y los tamaños exactos.
- Cómo encajar la página nueva en la máquina de estados de `app/screen.c` (enum de páginas, `apply_controls`, `draw`).
