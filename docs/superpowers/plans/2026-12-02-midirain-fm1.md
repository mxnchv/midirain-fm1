# midirain-core + midirain-fm1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build midirain as a portable "MIDI-effect plugin" in C (`midirain-core`, MIT) and load it into the official FM1 Open V14 firmware through a first adapter (`midirain-fm1`, GPLv3), so the rain plays an FM1 track, keeps raining in the background, and owns a full-screen page driven by the four knobs.

**Architecture:** `midirain-core` holds everything that is midirain: engine, Sync grid, voices, the three-page UI model, and a renderer that paints 240-pixel RGB565 rows into a buffer the host lends. It never touches hardware; the host calls it (`mr_process`, `mr_knob`, `mr_draw_rows`, …) and receives notes through a `send` callback. `midirain-fm1` is a fork of `fm1_open` that includes the core as a git submodule and adds one adapter file plus small hooks in `screen.c`, `midi_router.c` and `project.c`.

**Tech Stack:** C11; host `cc` for unit tests; WASI SDK 27 for browser simulators (core's own and the FM1 one); Python 3 + Pillow for the font generator; JieLi toolchain 2.5.3 on Windows for the real `.fwsc`.

**Spec:** `docs/superpowers/specs/2026-12-02-midirain-fm1-design.md` (Spanish; title «midirain-core y midirain-fm1»). Read it first, especially «Arquitectura».

**Paths:** Workspace root `W` = the folder holding `fm1_open/`, `ref-midirain-plugin/`, `ref-midirain/`, `tools/`. Part A works in `W/midirain-core/` (new, `git init`). Part B works in `W/fm1_open/` (becomes `midirain-fm1`). Reference engine: `W/ref-midirain-plugin/src/engine/`, parity data `W/ref-midirain-plugin/tests/parity.txt`. FM1 simulator build on Mac: from `W/fm1_open`, `python3 -I ../tools/build_web_mac.py . ../tools/wasi-sdk-27.0-arm64-macos` → `build/preview/index.html`.

## Global Constraints

- **Core rules:** C11; includes only `<stdint.h>`, `<stddef.h>`, `<string.h>`; no floating point; no 64-bit multiply/divide that needs a libgcc/compiler-rt helper (use 32-bit maths, Q16 fixed point, tables); no `malloc`; no mutable globals (all state in `struct mr_instance`; `const` tables are fine); never call host code except through `struct mr_host` callbacks.
- **Budgets:** `sizeof(struct mr_instance) <= 6144` (`_Static_assert`); code + font in flash ≤ 48 KiB (measured in Task 8 with `size` on a `-Os` build).
- **Notes never wait for drawing:** `mr_process` does all timing and sending; `mr_draw_rows` only reads state.
- **Parameters, ranges, defaults** (exactly the plugin's): Density 0–100 % (30), Fall 0–100 % (40), Wind −100–100 (10), Distance 0–100 % (50), Length 10–2000 ms exponential (150), Mode Scale/Held (Scale), Root 0–11 (C), Scale 11 entries as the plugin (Minor), Low 0–127 (48 = C2), High 0–127 (72 = C4), Sync Free, 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2 (Free). Note names Live-style, C3 = 60. Velocity window 88: distance 0 → 39–127, 50 → 20–108, 100 → 1–89.
- **Voices:** ≤ 8 rain notes sounding at once; the 9th steals the oldest (early note-off).
- **Look** (mxnchv design system): black, white ink at alpha 255/140/71/46, 1 px lines at alpha 31, only Jost 300/400/500, English UI labels of one or two words, wordmark `midirain` lowercase and widely tracked, tabular digits, units after a space (`150 ms`, `30 %`). Docs (README, PORTING.md) in Spanish.
- **Licences:** midirain-core MIT, with Jost under SIL OFL in `licenses/`. midirain-fm1 stays GPLv3.
- **FM1 adapter behaviour:** HOME + ARP opens, HOME leaves, SEL cycles the footer pages, PLAY toggles rain on the page only, K1–K4 edit; live recording records rain, step recording mutes new rain notes; in Held mode column notes are swallowed (panel keys on the page, external MIDI on the Track channel); Workbench export/import format unchanged (V14).
- Do not commit, push or create GitHub repositories without the user's approval for this execution; every "Commit" step assumes it.

## Review Focus

1. **`now_ms` wraps after ~49.7 days.** All time maths uses unsigned subtraction; tests cross `0xFFFFFF00 → 0x100` in engine, grid and voices. (Tasks 2, 3, 4)
2. **Host calls `mr_process` irregularly** (e.g. a 300 ms gap during a flash write). The step is capped at 100 ms per call but due note-offs and grid lines still fire on the next call; no burst of hundreds of notes. (Task 5)
3. **Settings change while notes sound** (Track/Mode/Scale, rain off, `mr_forget` on panic or project load). No hanging notes and no stray note-off after `mr_forget`. (Tasks 4, 5)
4. **Empty column sets** (Low = High outside the scale, Held with nothing held, Low > High). Silent rain, no crash, no division by zero; Notes page still draws. (Tasks 1, 2, 7)
5. **State blob from another version or corrupted.** `mr_state_load` returns an error and leaves defaults with rain off; never reads beyond `n`. (Task 5)

---

## Part A — midirain-core

### Task 1: Repository, public API, tables and test harness

**Files:**
- Create: `W/midirain-core/{LICENSE (MIT), README.md (Spanish, short), .gitignore}`, `include/midirain.h`, `src/mr_internal.h`, `src/mr_tables.c`, `tests/{Makefile, check.h, test_main.c, test_tables.c}`

**Interfaces:**
- Produces `include/midirain.h` — the whole public API (later tasks implement it; names must not change):
  ```c
  #define MR_SCREEN_W 240
  #define MR_SCREEN_H 240
  struct mr_params { uint8_t density, fall; int8_t wind; uint8_t distance; uint16_t length_ms;
                     uint8_t mode, tonic, scale, low, high, sync, track; };     /* mode 0 Scale, 1 Held */
  struct mr_host_time { uint16_t bpm; uint8_t playing, mute_new_notes; uint16_t play_step; uint8_t has_step; };
  struct mr_host {
      void *ctx;
      int  (*send)(void *ctx, uint8_t status, uint8_t note, uint8_t velocity); /* status 0x90/0x80, channel bits 0; 0 = ok */
      void (*track_name)(void *ctx, unsigned track, char out[16]);            /* optional, e.g. "T1 · DX7" */
      unsigned (*track_count)(void *ctx);                                     /* optional; 0 hides Track */
  };
  struct mr_instance;                                   /* defined in midirain.h so hosts can allocate it statically */
  void mr_init(struct mr_instance *m, const struct mr_host *host, uint32_t seed);
  void mr_process(struct mr_instance *m, uint32_t now_ms, const struct mr_host_time *t);
  void mr_note_in(struct mr_instance *m, unsigned note, unsigned velocity);   /* Held input */
  void mr_knob(struct mr_instance *m, unsigned k, int delta);                 /* k 0..3, current page */
  void mr_next_page(struct mr_instance *m);
  void mr_toggle(struct mr_instance *m);                                      /* rain on/off; off → all notes off */
  int  mr_raining(const struct mr_instance *m);
  void mr_forget(struct mr_instance *m);                                      /* drop voice table without sending */
  void mr_get_params(const struct mr_instance *m, struct mr_params *p);
  void mr_set_params(struct mr_instance *m, const struct mr_params *p);       /* clamps; track change → all off first */
  enum { MR_STATE_BYTES = 32 };
  int  mr_state_save(const struct mr_instance *m, uint8_t *out, size_t cap);  /* returns bytes or -1 */
  int  mr_state_load(struct mr_instance *m, const uint8_t *in, size_t n);     /* 0 ok, -1 → defaults, rain off */
  int  mr_dirty(struct mr_instance *m, unsigned *y0, unsigned *y1, uint32_t now_ms); /* 1 if rows need painting */
  void mr_draw_rows(const struct mr_instance *m, unsigned y0, unsigned rows,
                    uint16_t *rgb565, unsigned stride_px, uint32_t now_ms);   /* paints rows y0..y0+rows-1, all 240 columns */
  ```
- Produces (internal, `src/mr_internal.h`): `MR_NUM_SCALES 11`, `MR_NUM_SYNCS 9`, `MR_MAX_COLS 128`, `mr_params_default`, `mr_params_clamp` (swaps low/high), `mr_scale_columns`, `mr_scale_name`, `mr_sync_label`, `mr_sync_beats_q16`, `mr_note_name`, `mr_length_step`.

- [ ] **Step 1:** `git init` `W/midirain-core`, add LICENSE (MIT, holder "mxnchv"), README (Spanish, 10 lines: what it is, link to PORTING.md).
- [ ] **Step 2: Write the failing tests** `test_tables.c`: defaults (30, 40, 10, 50, 150, Minor, 48, 72, Free, track 0); C minor 48–72 → 15 columns `c[0]=48, c[2]=51, c[14]=72`; swapped range → 15; Low = High = 61 in Major pentatonic → 0; chromatic 24–108 → 85; `mr_note_name(60)="C3"`, `(61)="C#3"`, `(0)="C-2"`; `mr_scale_name(1)="Minor"`, `mr_sync_label(2)="1/16T"`, `mr_sync_beats_q16(3)==16384`; clamp 200→100, wind −120→−100, length 5→10; `mr_length_step` saturates at 10 and 2000 and increases from 150.
- [ ] **Step 3:** `make -C tests` → FAIL. The Makefile compiles `src/*.c tests/*.c` with `cc -std=c11 -O1 -Wall -Wextra -Werror -Wconversion -Iinclude -Isrc` and runs the binary; a second target `make -C tests strict` compiles `src/*.c` with `-ffreestanding -fno-builtin -nostdlib -c` and checks with `nm` that no undefined symbol other than `memset`/`memcpy` appears (enforces the core rules).
- [ ] **Step 4: Implement** `mr_tables.c` from `Engine.cpp` (`kScales`, names, sync tables, `noteName`, `scaleColumns`).
- [ ] **Step 5:** `make -C tests && make -C tests strict` → pass.
- [ ] **Step 6: Commit** `feat: public API, tables and test harness`.

### Task 2: Engine

The fixed-point port of the plugin engine, in `src/mr_engine.c` + `tests/test_engine.c`, `tests/test_parity.c`, `tests/parity.txt`. Internal interface (`src/mr_internal.h`):
```c
struct mr_note { uint8_t pitch, velocity; uint32_t t; };
void mr_engine_init(struct mr_engine *e, uint32_t seed);
void mr_engine_set(struct mr_engine *e, const struct mr_params *p);
void mr_engine_note_input(struct mr_engine *e, unsigned pitch, unsigned velocity);
unsigned mr_engine_step(struct mr_engine *e, uint32_t dt_ms, uint32_t t_ms, struct mr_note *out, unsigned cap);
unsigned mr_engine_flush(struct mr_engine *e, uint32_t t_ms, struct mr_note *out, unsigned cap);
unsigned mr_engine_queued(const struct mr_engine *e);
unsigned mr_velocity_for(const struct mr_engine *e, unsigned r255);
```
- [ ] **Step 1: Failing tests:** velocity window (distance 0 → 39/127, 50 → 20/108, 100 → 1/89); density 100 spawns 570–630 drops in 10 s, density 0 none; Held columns `{60,64}` then `{60}`, nothing held → 0 notes in 5 s; Free notes in the column set with velocities in the window; Sync queues and `flush` returns no duplicate pitch; one 5000 ms step moves drops like one 100 ms step; ≤ 400 drops at density 100 / fall 0 over 30 s; wrap from `0xFFFFF000`; empty column set → 0 notes, no crash.
- [ ] **Step 2:** run → FAIL.
- [ ] **Step 3: Implement** as a port of `Engine::step/impact/spawnDrop/velocityFor/flush/rebuildColumns`, same LCG (`state*1664525u + 1013904223u`) and draw order; `pow` and the size exponent `1.7·4^((d−50)/50)` from a table generated by `tools/gen_pow.py` into `src/mr_pow.inc` (committed).
- [ ] **Step 4: Parity test:** scenarios `default`, `storm`, `drizzle`, `d-major` from `parity.txt` (Free mode), 10 ms steps: first 20 notes same pitch and time ±20 ms; whole run note count ±5 % and same pitch set. If it diverges later, report where instead of loosening.
- [ ] **Step 5:** `make -C tests && make -C tests strict` → pass.
- [ ] **Step 6: Commit** `feat: fixed-point rain engine with plugin parity`.

### Task 3: Sync grid

`src/mr_grid.c`, `tests/test_grid.c`. Internal interface:
```c
struct mr_grid { uint32_t last_line, last_step_ms; uint16_t last_step; uint8_t have_step; };
void mr_grid_reset(struct mr_grid *g, uint32_t now);
int  mr_grid_poll(struct mr_grid *g, unsigned sync, const struct mr_host_time *t, uint32_t now, unsigned queued);
```
- [ ] **Step 1: Failing tests:** stopped 120 BPM 1/16 → 16 lines in 2 s, spaced 125 ms ±1; 1/8T → 166–167 ms; playing with `has_step` → one line per `play_step` change at 1/16, 1/32 adds one half-way; `bpm 0` with queued notes → fires after 400 ms; `sync 0` never fires; wrap.
- [ ] **Step 2:** run → FAIL.
- [ ] **Step 3: Implement:** straight beats, no swing; playing + `has_step` → re-phase on each step change (step = sixteenth note; the FM1 adapter verifies this in Task 9) and interpolate finer/triplet lines; otherwise free-running from `bpm`; safety flush after `max(400, 1.5 × interval)` ms with notes queued.
- [ ] **Step 4:** run → pass (both targets).
- [ ] **Step 5: Commit** `feat: Sync grid`.

### Task 4: Voices

`src/mr_voices.c`, `tests/test_voices.c`. Internal interface:
```c
enum { MR_VOICES = 8 };
struct mr_voices { struct { uint8_t note, used; uint32_t off_at; } v[MR_VOICES]; };
void mr_voices_reset(struct mr_voices *v);
void mr_voices_play(struct mr_voices *v, const struct mr_host *h, uint8_t note, uint8_t vel, uint32_t now, uint32_t len_ms);
void mr_voices_poll(struct mr_voices *v, const struct mr_host *h, uint32_t now);
void mr_voices_all_off(struct mr_voices *v, const struct mr_host *h);
```
- [ ] **Step 1: Failing tests** (recording `send`): on now, off at +length; same pitch twice → off then on; 9th note steals the oldest, never > 8 open; `all_off` closes all; wrap at `0xFFFFFFF0` + 100 → off at `0x54`; `reset` sends nothing.
- [ ] **Step 2:** FAIL. **Step 3:** implement. **Step 4:** pass (both targets).
- [ ] **Step 5: Commit** `feat: voices with length and voice cap`.

### Task 5: Instance, process loop and state

`src/mr_instance.c` (defines `struct mr_instance` layout in `midirain.h`: host copy, params, engine, grid, voices, raining flag, page, last_ms, dirty info), `tests/test_instance.c`.
- [ ] **Step 1: Failing tests:** `mr_init` → defaults, rain off, page 0; raining Free → `send` gets `0x90` notes; rain off → nothing; `mute_new_notes` → no new note-ons but due offs still sent; `mr_set_params` changing `track` or `mode` → all offs before; `mr_toggle` off → all offs; `mr_forget` then process → no stray offs (Review Focus 3); a 300 ms gap between calls → no more than one capped step of impacts, due offs still sent (Review Focus 2); `mr_note_in` builds Held columns; `mr_state_save` → `MR_STATE_BYTES`, round-trips through `mr_state_load`; a blob with wrong version byte, bad CRC or `n < MR_STATE_BYTES` → `-1`, defaults, rain off (Review Focus 5); `sizeof(struct mr_instance) <= 6144`.
- [ ] **Step 2:** FAIL.
- [ ] **Step 3: Implement.** `mr_process` order: voices poll → engine step (dt = now − last, cap 100 ms) → grid poll + flush → for each note: `mute_new_notes` ? drop : `mr_voices_play`. Blob layout: magic `'M','R'`, version 1, params, raining, CRC-16 over the rest.
- [ ] **Step 4:** pass (both targets).
- [ ] **Step 5: Commit** `feat: instance, process loop and state blob`.

### Task 6: UI model (pages, knobs, labels)

`src/mr_ui.c`, `tests/test_ui.c`. Internal interface:
```c
struct mr_field { const char *label; char value[12]; uint8_t dim; };
void mr_ui_fields(const struct mr_instance *m, unsigned page, struct mr_field out[4]);
void mr_ui_status(const struct mr_instance *m, char out[32]);   /* "C minor · 1/16", prefix "OFF · " when not raining */
```
- [ ] **Step 1: Failing tests:** `mr_next_page` cycles 0→1→2→0; page 0 knobs edit Density/Fall/Wind/Distance by ±1; page 1 Root (wraps 11→0)/Scale/Low/High; page 2 Mode/Length (`mr_length_step`)/Sync/Track (1..`track_count`, hidden when 0 → empty field); value formats `30 %`, `10`, `-35`, `150 ms`, `C`, `Minor`, `C2`, `Scale`/`Held`, `1/16`, `Free`, `T1`; Notes fields `dim=1` in Held; status `C minor · 1/16`.
- [ ] **Step 2–4:** FAIL → implement → pass (both targets).
- [ ] **Step 5: Commit** `feat: three-page UI model`.

### Task 7: Jost font and renderer

`tools/jost_font.py`, `tools/fonts/Jost-{300,400,500}.ttf`, `licenses/Jost-OFL.txt`, `src/mr_font.inc` (generated, committed), `src/mr_draw.c`, `tests/test_draw.c`.
- [ ] **Step 1:** Copy the three Jost `.ttf` and the OFL licence from the mxnchv design-system artifact (`project/fonts/`, `project/licenses/`).
- [ ] **Step 2:** Write `tools/jost_font.py` (Pillow in a venv at `W/tools/venv`): faces 300@11, 400@7.5, 400@9, 400@10.5, 500@11 px; ASCII 32–126 plus `·` (U+00B7); 4-bit alpha; tabular digits; output metrics + packed bitmaps; prints total bytes (must be ≤ 24 KiB).
- [ ] **Step 3: Failing tests** in `test_draw.c` (render the whole 240 × 240 into a host buffer in bands of 16 rows): background pixels `0x0000`; the wordmark band (rows 0–25) contains non-black pixels only within x 10–100; footer rows 214–240 contain 4 text clusters centred near x 30/90/150/210; page dots: pixel at (138+7·page, 13) is brighter than the other two; drawing in bands of 16, 7 or 240 rows gives identical images; `mr_dirty` after a `mr_knob` reports rows covering 214–239; with rain on and time advancing it reports rows 26–200; empty column set still draws header and footer (Review Focus 4).
- [ ] **Step 4: Implement** `mr_draw_rows` with the layout of the approved mockup (spec «Página midirain»): header (wordmark Jost 300 11 px tracking 4.5 at x 10 baseline 17; dots at x 138/145/152 y 13 r ≈ 2; right-aligned `track_name` 10.5 px alpha 140 at x 230; line y 25 alpha 31); rain 26–192 (floor 186 on page 1 = Notes, with note letters 7.5 px under each column, root 255, others 140); drops alpha `64 + 153·s`, length `5 + 11·s` px; splash arcs over 450 ms; per-column flash 2 px over 400 ms; status baseline 210 9 px alpha 71; line y 214; footer label 9 px alpha 140 baseline 226, value 10.5 px alpha 255 baseline 237 (dim fields at 71). `mr_dirty` tracks header/footer changes and reports the rain rows every 33 ms while raining or while splashes/flashes are alive.
- [ ] **Step 5:** pass (both targets); `size` of a `-Os` build of `src/` ≤ 48 KiB.
- [ ] **Step 6: Commit** `feat: Jost renderer and midirain page`.

### Task 8: Core simulator and porting guide

`sim/{sim.c, index.html, build.sh}`, `PORTING.md` (Spanish).
- [ ] **Step 1:** `sim/sim.c` exports `init/process/knob/next_page/toggle/note_in/draw` for WebAssembly; `send` logs notes to JS. `index.html` shows the 240 × 240 canvas at 2×, four drag knobs, SEL and PLAY buttons, a small sine synth for the notes (WebAudio) and a note log. `build.sh` uses `$WASI_SDK` (default `W/tools/wasi-sdk-27.0-arm64-macos`).
- [ ] **Step 2: Verify** in the browser: page looks like the approved mockup, knobs change values, SEL cycles, PLAY starts/stops, notes are heard and logged.
- [ ] **Step 3:** `PORTING.md`: what the host must provide (`mr_host` callbacks, calling `mr_process` ≥ every 10 ms from the main loop, never from audio/ISR), how to map buttons, how to blit `mr_draw_rows` bands, how to store the 32-byte blob, what is always the adapter's decision (entry buttons, PLAY outside the page, Held swallowing, recording), checklist, and a pointer to the `fm1_open` adapter as the worked example.
- [ ] **Step 4: Commit** `feat: browser simulator and porting guide`.

## Part B — midirain-fm1 (adapter for fm1_open V14)

### Task 9: Submodule and build integration

**Files:** Modify `sdk/Build.ps1` (add `third_party/midirain-core/include` and `src` to includes; append `third_party/midirain-core/src/*.c` to `$sources`), `tools/Build-Web.ps1` (same, for the web simulator), move `W/tools/build_web_mac.py` into `tools/build_web_mac.py` and add the same paths; `.gitmodules`.
- [ ] **Step 1:** `git switch -c midirain-fm1`; `git submodule add <midirain-core path or URL> third_party/midirain-core`.
- [ ] **Step 2:** Edit the three build scripts; `python3 -I tools/build_web_mac.py . ../tools/wasi-sdk-27.0-arm64-macos` compiles with `-Werror`.
- [ ] **Step 3:** Verify FM1 sequencer steps are sixteenth notes (read `web/engine/sequencer.c` timing for `play_step`); if not, note the ratio for Task 10.
- [ ] **Step 4: Commit** `build: include midirain-core`.

### Task 10: Adapter (notes, time, Held, recording, panic)

**Files:** Create `app/midirain_adapter.c`; modify `app/instrument.h`, `app/screen.c` (call `groove_midirain_poll(now)` near the top of `groove_screen_control`), `app/midi_router.c` (`fm1_app_midi_received`: `if (groove_midirain_intercept(m, n)) return;` before `fm1_midi_post`; `groove_midi_panic` → `groove_midirain_forget()`), `app/project.c` (project apply → `groove_midirain_forget()`).

**Interfaces (in `instrument.h`):**
```c
void groove_midirain_init(void);
void groove_midirain_poll(uint32_t now);
int  groove_midirain_intercept(const uint8_t *m, size_t n);   /* 1 = swallowed */
void groove_midirain_key(unsigned note, unsigned velocity);   /* panel keys on the page, Held */
void groove_midirain_forget(void);
struct mr_instance *groove_midirain(void);
```
- [ ] **Step 1: Implement:** one static `struct mr_instance`; `send` → `groove_midi_local` with channel `groove_midi_input_channel(track)`; `track_name` → `"T%u · %s"` with source names DX7, 303, 808, PSG, Pluck, Sampler from `groove_source_type`; `track_count` → `GROOVE_TRACKS`; `mr_host_time` from `groove_get_view` (`tempo`, `playing`, `play_step`, `has_step = 1`) and `mute_new_notes = groove_edit_recording() && !playing`; `intercept` swallows note on/off on the Track's input channel only when raining and Mode is Held, forwarding them to `mr_note_in`.
- [ ] **Step 2: Verify in the FM1 simulator:** temporarily start the rain in `groove_midirain_init` under `#ifdef FM1_OPEN_WEB`, confirm notes on T1 and that REC while stopped silences new notes; then remove the temporary line.
- [ ] **Step 3: Commit** `feat(fm1): midirain adapter`.

### Task 11: Saving with each project

**Files:** Modify `app/project.c`, `app/instrument.h`.
- [ ] **Step 1:** Append to `struct tuning_sector`, after `struct session_settings`, an optional tail `struct midirain_tail { uint32_t magic; struct { uint32_t key; uint8_t blob[MR_STATE_BYTES]; uint32_t crc; } entry[GROOVE_PROJECT_SLOTS]; };` keyed like `tuning_entry.key`; keep the existing `_Static_assert` that journal + sector fit one 4 KiB sector (≈ 850 bytes free; the tail is 644).
- [ ] **Step 2:** Write on project save and read on project load, in the same places as tuning, using `mr_state_save` / `mr_state_load`; no tail or bad CRC → defaults, rain off.
- [ ] **Step 3: Verify in the simulator:** Density 80 % + Root D, save slot 3, load another slot (defaults, rain off), reload slot 3 → 80 %, D; an old V14 project loads with defaults.
- [ ] **Step 4: Commit** `feat(fm1): store midirain per project`.

### Task 12: The page on the FM1

**Files:** Modify `app/screen.c`.
- [ ] **Step 1: Entry/buttons:** HOME + ARP → page `MIDIRAIN` (checked before the ARP handler near `screen.c:1860`, swallowing the press). On `MIDIRAIN`: HOME → `OVERVIEW`; SEL → `mr_next_page`; PLAY → `mr_toggle` (not the transport); K1–K4 deltas → `mr_knob`; panel keys → `groove_midirain_key` in Held, otherwise played on the rain's Track.
- [ ] **Step 2: Draw:** when `page == MIDIRAIN`, skip the normal page drawing and, for each 16-row band reported by `mr_dirty`, call `mr_draw_rows` into `paint_pixels` and submit it through the existing band flush (`paint_mark` + `paint_flush`).
- [ ] **Step 3: Raining mark:** when raining and `page != MIDIRAIN`, draw a 1 px × 5 px vertical mark in white at the right end of the existing header.
- [ ] **Step 4: Verify in the FM1 simulator:** HOME + ARP opens; SEL cycles; knobs; PLAY; notes on the chosen track; HOME leaves and the rain keeps sounding with the mark; back again; screenshot matches the core simulator and the approved mockup.
- [ ] **Step 5: Commit** `feat(fm1): midirain page`.

### Task 13: Name, docs and real firmware

**Files:** `app/version.h` (keep the `FM-1_8xxxxxx` product string `sdk/Build.ps1` requires; add `MIDIRAIN_FM1_VERSION "0.1"`, shown at boot and in the Workbench notice), `README.md` (a Spanish «midirain-fm1» section: what it is, controls, Held/recording, backups don't carry midirain settings, Mac simulator build, GPLv3 + midirain-core MIT + Jost OFL credits).
- [ ] **Step 1:** Edit; host tests in the submodule and the FM1 simulator build pass.
- [ ] **Step 2: Real firmware (Windows, manual, after a full Workbench backup):** `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'` → `.fwsc`; install; repeat Task 12 Step 4 on the device; 10 minutes at Density 100 % / Length 2000 ms with the sequencer on other tracks → no AUDIO OVERLOAD / MIDI FULL / CPU GUARD; measure page frame rate (if < 30 fps, lower the drawing rate, never the note timing); restore official V14 and confirm projects survive.
- [ ] **Step 3: Commit** `chore(fm1): name, version and docs`.
