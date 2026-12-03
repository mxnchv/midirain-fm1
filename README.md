# midirain-fm1

Versión 0.1. Fork del firmware FM1 Open V14 de M-VAVE que incluye
[midirain-core](third_party/midirain-core): un efecto MIDI en el que la lluvia
cae sobre columnas de notas y cada gota que toca el suelo dispara una nota en
una pista del FM1. El FM1 sigue funcionando como siempre; la lluvia vive en su
propia página.

El README oficial de FM1 Open V14 sigue más abajo, sin cambios.

## Controles

- **HOME+ARP** abre la página de midirain. **HOME** sale.
- **SEL** cambia de página: Rain, Notes, Play.
- **PLAY** enciende o apaga la lluvia en la página. No toca el transporte del FM1.
- **K1-K4** editan los cuatro valores de la página que se ve.
- **HOME+PLAY** lo para todo, incluida la lluvia.
- El resto de botones y los encoders SELECT, ALGO y PRESETS no hacen nada en la página.

| Página | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| Rain | Density | Fall | Wind | Distance |
| Notes | Root | Scale | Low | High |
| Play | — | Length | Sync | Track |

La lluvia sigue sonando al salir de la página. Las teclas del FM1 en la página tocan
la pista de la lluvia.

### Lo que cambia respecto a midirain

La flash del FM1 está casi llena (el V14 oficial deja 345 bytes libres), así que
esta versión ahorra sitio:

- **Sin modo Held:** la lluvia toca siempre la escala de la página Notes (K1 de la
  página Play no hace nada). midirain-core se compila con `MR_NO_HELD`.
- **Letras del FM1** en vez de Jost (`MR_HOST_FONT`).
- **Gotas simples:** trazos rectos de 1 px, salpicaduras de cuatro puntos, puntos
  de página cuadrados y sin el destello del suelo bajo la columna que suena
  (`MR_NO_GLOW`).
- **Sin la copia de fábrica de los 128 sonidos DX7** dentro del firmware (10,5 KB).
  Los sonidos de fábrica tienen que estar guardados como grupos A–D de la librería
  de voces antes de instalar midirain-fm1; un grupo sin guardar suena como
  INIT VOICE. Ver «Instalar» más abajo.

## Grabación

- En directo (REC con el transporte en marcha) se graba la lluvia.
- Por pasos (REC con el transporte parado) la lluvia se calla.
- Las teclas en la página tocan la pista de la lluvia y se graban si esa pista se
  está grabando.

## Guardado

- Los ajustes de midirain se guardan con cada proyecto. Cambiarlos, o encender y
  apagar la lluvia, marca el proyecto como modificado (el `*` de la cabecera).
- Un proyecto guardado con la lluvia encendida vuelve a llover al cargarlo y al
  encender el aparato.
- Los demos y los proyectos importados arrancan con la lluvia apagada.
- Las copias del Workbench no llevan los ajustes de midirain.
- Con un banco de samples antiguo sobredimensionado, guardar con midirain cambiado
  da error.

## Qué se ve y qué no

- La marca de lluvia (una raya blanca a la derecha de la cabecera) solo aparece en
  las páginas con la cabecera del FM1.
- En la página de midirain no se ven los avisos del FM1 (MASTER, AUDIO OVERLOAD...).
  Un aviso que salta mientras estás en ella dura 2,5 s: solo lo ves si sales antes.
- En cada instante suenan como mucho 8 notas nuevas de la lluvia: si caen más a la
  vez (una línea de Sync con mucha lluvia), suenan las 8 más fuertes.

## Compilar el simulador en Mac

Hace falta el WASI SDK 27.

```
git submodule update --init
python3 -I tools/build_web_mac.py . <WASI SDK 27>
```

Abre `build/preview/index.html` con un servidor local (el navegador no carga
`.wasm` desde `file://`), por ejemplo `cd build/preview && python3 -m http.server 8000`.
Las pruebas del núcleo: `make -C third_party/midirain-core/tests`.

## Submódulo

`third_party/midirain-core` es un submódulo de git. Si clonas el repositorio,
ejecuta `git submodule update --init`. Viene de
[mxnchv/midirain-core](https://github.com/mxnchv/midirain-core).

## Instalar

Hace falta Chrome (o Edge) de escritorio, un cable USB de datos y permitir MIDI con
SysEx cuando lo pida. No desconectes el FM1 mientras escribe.

1. **Pasa al firmware Open V14 oficial**, que aún lleva dentro los 128 sonidos de
   fábrica: en el [Workbench oficial](https://open.m-vave.com/fm1-workbench),
   *Device update*. Desde el firmware original V15 hay que usar *Enable force flash
   and reconnect*; los proyectos y samples del V15 no pasan al Open.
2. **Guarda los sonidos de fábrica en la librería de voces**: en *Projects & sounds*,
   para cada grupo A, B, C y D, *Export this group* y después
   *Replace these 32 voices from file* con ese mismo archivo. Así quedan escritos
   en el FM1 (midirain-fm1 no lleva la copia de fábrica: un grupo sin guardar
   suena como INIT VOICE). Los cuatro archivos son, además, tu copia de seguridad.
3. **Instala midirain-fm1**: abre `FM1-Official-Open-Source.html` (está en los
   *Artifacts* de cada ejecución de *Actions*, junto al `.fwsc`), *Device update*,
   *Start update*. Es la misma página del Workbench con este firmware dentro.
4. Comprueba que el arranque muestra `midirain-fm1 0.1` y que HOME+ARP abre la
   página.

Para volver atrás: el Workbench oficial instala el Open V14 oficial (*Switch to
Official Open firmware*) o el original V15 (*Restore original V15*, que restaura
también los 128 sonidos de fábrica).

## Compilar el firmware real

**En GitHub, sin Windows propio:** cada push a esta rama compila el firmware en un
ordenador Windows de GitHub Actions (`.github/workflows/firmware.yml`). El `.fwsc`
y la página Workbench que lo instala se descargan desde la pestaña Actions, en el
apartado Artifacts de cada ejecución. Ocupa 453.512 de los 453.921 bytes que caben.

**En tu propio Windows:**

1. Haz antes una copia completa con el Workbench (proyectos, voces y samples).
2. Compila: `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`. Genera
   `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc`.
3. Instálalo con el Workbench.

## Probar en el aparato

**Todavía no está hecho.**

- [ ] Repetir en el aparato la prueba de la página (abrir con HOME+ARP, las tres páginas, PLAY, HOME+PLAY).
- [ ] 10 minutos con Density al 100 % y Length en 2000 ms, con el secuenciador en otras pistas: sin AUDIO OVERLOAD, MIDI FULL ni CPU GUARD. Hacerlo dos veces: una en OVERVIEW y otra en la página de midirain; en la segunda, al salir con HOME no debe aparecer ningún aviso guardado.
- [ ] Lo mismo con Sync en 1/2, Scale Chromatic, Low 0 y High 127 (la línea de Sync suelta muchas notas a la vez).
- [ ] Medir la tasa de imagen de la página. Si baja de 30 fps, bajar el ritmo de dibujo, nunca el de las notas.
- [ ] Volver al V14 oficial y comprobar que los proyectos siguen ahí.

## Licencias

- Este firmware: GPLv3 (con la excepción de enlazado del SDK de FM1; ver `LICENSE.md`).
- midirain-core: MIT. La página usa las letras del propio FM1: la flash no tiene sitio para
  Jost (se compila con `MR_HOST_FONT`).

Más detalles en `THIRD_PARTY.md`.

---

# FM1 Open V14

English · [简体中文](README.zh-CN.md)

8 tracks, 8 sample slots, 16 FX demos; binary SDK included.

[Workbench and development kit](https://open.m-vave.com/fm1-workbench) · [Official forum](https://forum.m-vave.com)

Use the workbench to update firmware, preview the instrument and manage projects, samples and DX7 voices. Select "Source + SDK" to download the development kit matching the online release. Back up projects, voices and samples before updating, and keep the device powered during writes.

## V14 features

- **DX7 library:** 128 voices in four groups of 32, with the M-VAVE FM1 original V15 factory voices and order. Saved user banks take priority. DX7 single-voice and 32-voice bank SysEx import/export is supported; extension parameters are not handled. Changing the library does not change patches already saved in projects.
- **Track roles:** on SEQ **8/8 TRACK ROLE**, K1 selects NORMAL, PLAY or OFF; K2 selects input MIDI channel 1–16. PLAY retains the track's timbre and held notes across project changes. MUTE/SOLO use the existing controls, with independent NORMAL and PLAY solo groups. PLAY timbre edits are not saved with projects: export a timbre file, or save DX7 voices to the independent library.
- **Step recording:** with the track set to NORMAL, press REC while stopped and play notes. Releasing all played keys advances to the next step, including DRUM 808 and SAMPLER. Overlapping notes share a step; during playback, REC records in time. PLAY tracks are for live performance and do not record notes.
- **Tempo and delay:** internal tempo is 30–300 BPM. Tap Tempo is available on the workbench, with SEQ on the FX DELAY page, or with HOME held while tapping SEQ elsewhere. Delay supports tempo synchronization and fixed times of about 30–2040 ms.

## MIDI

FM1 accepts DIN, USB and BLE MIDI input, with USB/BLE output. Default input channels 1–7 address tracks 1–7; channel 10 addresses track 8. Change each input channel on TRACK ROLE.

- **5/8 SYNC / LOOP:** select internal or external clock, tempo, loop length and clock input.
- **6/8 MIDI TRACK:** select SEQ/ARP LOCAL, BOTH or MIDI output, output channel, output ports and physical KEY OUT.
- **7/8 MIDI ROUTING:** configure LOCAL, CLK OUT and MIDI Thru. For DAW monitoring with Local Off, enable KEY OUT and select the output ports.

MIDI preferences are saved independently of projects. The browser simulator previews these settings without sending performance MIDI to external ports; configure the instrument on its panel. MIDI Clock, Start, Continue, Stop and Song Position Pointer input are supported. Clock loss stops synchronized playback.

## Updates and compatibility

V13 can update to V14. The workbench supports returning to original V15 and migrating from compatible third-party firmware. The standard FM1 update protocol remains available. Compatibility has been checked with selected firmware versions; it is not a guarantee for every third-party release.

Firmware switching does not make project and sample formats interchangeable. Keep exported backups for rollback. Older firmware may not support V14 track preferences, the independent voice library or synchronized/extended delay settings.

To back up the independent voice library, read and export groups A–D separately. Project files do not contain sample audio. Restore custom samples from their sample bank backup; writing the built-in sample bank replaces the current samples.

The eight sample slots share about 19.55 seconds of new sample storage. Existing larger banks remain readable; they may need to be backed up and reduced before writing the independent DX7 library.

## Build

Requires Windows x64, PowerShell, `curl.exe` and `tar.exe`. Firmware builds require **JieLi Windows toolchain 2.5.3**, which includes PI32v2 clang 4.0.1. [Download the 2.5.3 installer from JieLi](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe) and follow the [installation guide](https://doc.zh-jieli.com/Tools/zh-cn/dev_tools/dev_env/jl_toolchain.html). Set `FM1_PI32_TOOLCHAIN` to its `pi32` folder containing `bin/clang.exe` (normally `C:\JL\pi32`). FM1 continues to use the `r3` CPU target.

The build checks all 22 toolchain files against `sdk/manifest.json`. Older V14 kits were pinned to 2.5.2 and reject 2.5.3; update the complete source + SDK kit together, keeping the manifest checks enabled. For this revision, the expected SHA-256 of `pi32/bin/clang.exe` is `d4bc97cf421c1ccc373dd8924ce88720ff7457b3f1478d15df4aeda6ae923bce`.

For a local web preview:

~~~powershell
.\tools\Build-Web.ps1 -LocalPreview
~~~

For distribution builds, first set `FM1_SOURCE_URL` to the HTTPS URL of the matching source archive, including your changes, licenses and build/install scripts. Then run:

~~~powershell
.\build.bat --web
$env:FM1_PI32_TOOLCHAIN = 'C:\JL\pi32'
.\build.bat --package
~~~

For a local firmware build without a distribution source URL, run `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`. A moving GitHub `tree/main` page is not a matching source archive for distribution.

The web version builds from the included C sources. Its first build downloads WASI SDK 27; set `FM1_WASI_SDK` to reuse an installation. Outputs are `build/preview/index.html`, `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc` and `build/official-web/FM1-Official-Open-Source.html`.

The [per-track tuning API](app/instrument.h) supports custom tuning; a dedicated tuning editor is not included.

## License

APP: [GPLv3 with the FM1 SDK linking exception](LICENSE.md). The device engine is supplied as a binary SDK with separate terms. Retain the applicable [SDK terms, third-party licenses and contributor notices](THIRD_PARTY.md) when distributing builds.
