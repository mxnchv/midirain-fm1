/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* midirain host adapter: the FM1 plays the part of the DAW for midirain-core.
 * It gives the core time, tempo, transport and recording state, plays its
 * notes on the rain Track exactly like panel keys (same input channel, so
 * Local Off, KEY OUT and live recording apply). Everything runs on the
 * control task. midirain-core is built without Held mode (MR_NO_HELD): the
 * Flash has no room for it, so no MIDI input is taken from the Tracks.
 * With the rain off nothing is sent, so the firmware behaves as before. */
#include "instrument.h"
#include "midirain.h"
#include <string.h>
static struct mr_instance rain;
static unsigned ready;
/* State blob of a fresh instance: default parameters, rain off. */
static uint8_t default_state[MR_STATE_BYTES];

/* State blob when the project was last saved or loaded (for the "*"). */
static uint8_t clean_state[MR_STATE_BYTES];

static unsigned rain_track(void)
{
    struct mr_params p;
    mr_get_params(&rain, &p);
    return p.track < GROOVE_TRACKS ? p.track : 0;
}

static int send(void *ctx, uint8_t status, uint8_t note, uint8_t velocity)
{
    (void)ctx;
    uint8_t m[3] = {(uint8_t)((status & 0xf0U) | (groove_midi_input_channel(rain_track()) & 15U)), note, velocity};
    return groove_midi_local(m, sizeof m) ? -1 : 0;
}

static void track_name(void *ctx, unsigned track, char out[16])
{
    (void)ctx;
    static const char *const names[GROOVE_SOURCES] = {"DX7", "303", "808", "PSG", "Pluck", "Sampler"};
    unsigned type = groove_source_type(track);
    const char *name = type < GROOVE_SOURCES ? names[type] : "";
    unsigned n = 0;
    out[n++] = 'T';
    out[n++] = (char)('1' + (track % 10U));
    memcpy(out + n, " \xc2\xb7 ", 4); n += 4; /* " · " */
    while (*name && n < 15) out[n++] = *name++;
    out[n] = 0;
}

static unsigned track_count(void *ctx) { (void)ctx; return GROOVE_TRACKS; }

void groove_midirain_init(void)
{
    static const struct mr_host host = {NULL, send, track_name, track_count};
    ready = 0;
    mr_init(&rain, &host, fm1_millis() ^ 0x6d72U);
    if (mr_state_save(&rain, default_state, sizeof default_state) != MR_STATE_BYTES)
        memset(default_state, 0, sizeof default_state);
    memcpy(clean_state, default_state, sizeof clean_state);
    ready = 1;
}

void groove_midirain_poll(uint32_t now)
{
    if (!ready) return;
    struct mr_host_time t;
    memset(&t, 0, sizeof t);
    if (mr_raining(&rain)) {
        struct groove_view view;
        memset(&view, 0, sizeof view);
        groove_get_view(rain_track(), 0, &view);
        /* Integer BPM; zero while MIDI clock is not locked. */
        unsigned bpm = view.tempo ? view.tempo : groove_tempo_saved();
        t.bpm = (uint16_t)(bpm ? bpm : 120U);
        t.playing = view.playing ? 1 : 0;
        t.play_step = view.play_step; /* one step is one sixteenth note */
        t.has_step = 1;
        t.mute_new_notes = groove_edit_recording() && !view.playing;
    }
    mr_process(&rain, now, &t);
}

/* The firmware dropped its notes without note-offs (panic): forget ours too. */
void groove_midirain_forget(void)
{
    if (ready) mr_forget(&rain);
}

unsigned groove_midirain_channel(void)
{
    return ready ? groove_midi_input_channel(rain_track()) & 15U : 16U;
}

/* Project load resets only Normal tracks; Play tracks keep sounding. Our
 * notes go to every track on the rain channel, so keep the voice table (and
 * its scheduled note-offs) when a Play track listens on the channel used
 * before the load or on the current one. */
void groove_midirain_project_applied(unsigned before)
{
    if (!ready) return;
    unsigned now = groove_midirain_channel();
    for (unsigned t = 0; t < GROOVE_TRACKS; ++t) {
        unsigned ch = groove_midi_input_channel(t);
        if (groove_track_role(t) == GROOVE_TRACK_PLAY && (ch == before || ch == now)) return;
    }
    mr_forget(&rain);
}

struct mr_instance *groove_midirain(void) { return &rain; }

_Static_assert(GROOVE_MIDIRAIN_STATE_BYTES == MR_STATE_BYTES, "midirain state blob size");
int groove_midirain_state_save(uint8_t out[GROOVE_MIDIRAIN_STATE_BYTES])
{
    return ready ? mr_state_save(&rain, out, GROOVE_MIDIRAIN_STATE_BYTES) : -1;
}

/* A loaded project brings its rain settings; anything else means defaults,
 * rain off. Changing Track releases our notes on the old channel. */
void groove_midirain_state_load(const uint8_t *in, unsigned n)
{
    if (ready) (void)mr_state_load(&rain, in, n);
}

void groove_midirain_mark_clean(void)
{
    if (ready && mr_state_save(&rain, clean_state, sizeof clean_state) != MR_STATE_BYTES)
        memset(clean_state, 0, sizeof clean_state);
}

/* 1 when the current state saves to exactly `ref`; 0 if it differs or cannot be saved. */
static unsigned state_is(const uint8_t ref[MR_STATE_BYTES])
{
    uint8_t now[MR_STATE_BYTES];
    return mr_state_save(&rain, now, sizeof now) == MR_STATE_BYTES && !memcmp(now, ref, sizeof now);
}

unsigned groove_midirain_dirty(void) { return ready && !state_is(clean_state); }

unsigned groove_midirain_state_default(void) { return !ready || state_is(default_state); }
