/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* midirain host adapter: the FM1 plays the part of the DAW for midirain-core.
 * It gives the core time, tempo, transport and recording state, plays its
 * notes on the rain Track exactly like panel keys (same input channel, so
 * Local Off, KEY OUT and live recording apply), and routes Held input.
 * Everything runs on the control task except groove_midirain_intercept,
 * which runs on the MIDI routing task and only touches the routing-side
 * state below plus a single-producer queue drained by the control task.
 * With the rain off nothing is sent, so the firmware behaves as before. */
#include "instrument.h"
#include "midirain.h"
#include <string.h>
#ifdef FM1_HOST_TEST
#include <stdatomic.h>
#define WORD _Atomic(unsigned)
#else
#define WORD volatile unsigned
#endif

static struct mr_instance rain;
static unsigned ready;
/* State blob of a fresh instance: default parameters, rain off. */
static uint8_t default_state[MR_STATE_BYTES];

/* Routing task -> control task: Held notes (note | velocity << 7). */
enum { HELD_QUEUE = 64, HELD_OFF = 0xffU };
static WORD held_read, held_write;
static uint16_t held_data[HELD_QUEUE];
/* Input channel swallowed for Held, or HELD_OFF. Written by the control task. */
static WORD held_channel = HELD_OFF;
/* Routing task only: channel + 1 of each note-on that was swallowed, so its
 * note-off is swallowed too (and a note-off whose note-on reached the Track
 * is never taken from it). */
static uint8_t swallowed[128];
/* Swallowed note-offs that did not fit in the queue are never lost: bit n is
 * pending while off_request and off_done differ. The routing task only writes
 * off_request, the control task only writes off_done. */
static WORD off_request[4], off_done[4];
/* All Notes Off / All Sound Off on the rain Track's channel: Held input is
 * forgotten on the control task while clear_request and clear_done differ.
 * rain_channel is that channel (written by the control task, 16 = none). */
static WORD clear_request, clear_done, rain_channel = 16U;
/* State blob when the project was last saved or loaded (for the "*"). */
static uint8_t clean_state[MR_STATE_BYTES];

static void barrier(void)
{
#ifndef FM1_HOST_TEST
    __asm__ volatile("csync" ::: "memory");
#endif
}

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
    held_channel = HELD_OFF;
    ready = 0;
    barrier();
    held_read = held_write;
    mr_init(&rain, &host, fm1_millis() ^ 0x6d72U);
    if (mr_state_save(&rain, default_state, sizeof default_state) != MR_STATE_BYTES)
        memset(default_state, 0, sizeof default_state);
    memcpy(clean_state, default_state, sizeof clean_state);
    clear_done = clear_request;
    ready = 1;
}

/* Control task: the Held gate follows the rain and its Mode and Track. */
static void held_refresh(void)
{
    struct mr_params p;
    mr_get_params(&rain, &p);
    unsigned track_channel = groove_midi_input_channel(rain_track()) & 15U;
    unsigned channel = mr_raining(&rain) && p.mode == 1 ? track_channel : HELD_OFF;
    if (held_channel != channel) held_channel = channel;
    if (rain_channel != track_channel) rain_channel = track_channel;
}

void groove_midirain_poll(uint32_t now)
{
    if (!ready) return;
    /* Pending offs first, then the write index: every off in this snapshot
     * was requested after its note-on was queued, so that note-on is inside
     * [r, w) and plays before the off below. Read the other way round, an off
     * could pass a note-on queued between the two reads and leave a Held pitch
     * stuck; this order can only release one early. */
    uint32_t offs[4];
    unsigned clear = clear_request;
    for (unsigned i = 0; i < 4; ++i) {
        offs[i] = off_request[i] ^ off_done[i];
        off_done[i] ^= offs[i];
    }
    barrier();
    unsigned r = held_read, w = held_write;
    barrier();
    while (r != w) {
        unsigned v = held_data[r & (HELD_QUEUE - 1U)];
        mr_note_in(&rain, v & 127U, v >> 7);
        ++r;
    }
    barrier();
    held_read = r;
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned b = 0; offs[i]; ++b, offs[i] >>= 1)
            if (offs[i] & 1U) mr_note_in(&rain, i * 32U + b, 0);
    /* After the notes queued before it; a key pressed right after the
     * All Notes Off, in the same poll, is forgotten too (press it again). */
    if (clear != clear_done) {
        clear_done = clear;
        mr_held_clear(&rain);
    }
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
    held_refresh();
}

/* MIDI routing task. Swallows note on/off on the rain Track's input channel
 * only while it rains in Held mode (and the note-offs of notes it took). */
int groove_midirain_intercept(const uint8_t *m, size_t n)
{
    if (!m || n != 3 || m[1] > 127U) return 0;
    unsigned kind = m[0] & 0xf0U, channel = m[0] & 15U, note = m[1], velocity = m[2] & 127U;
    if (kind == 0xb0U && (note == 123U || note == 120U)) {
        /* All Notes Off / All Sound Off: the controller let go of every key.
         * Forget Held input on the control task; the message still reaches
         * the Track. Swallowed notes on this channel will get no note-off. */
        if (channel == rain_channel) {
            for (unsigned i = 0; i < 128; ++i)
                if (swallowed[i] == channel + 1U) swallowed[i] = 0;
            clear_request = clear_request + 1U;
            barrier();
        }
        return 0;
    }
    if (kind != 0x80U && kind != 0x90U) return 0;
    if (kind == 0x80U) velocity = 0;
    if (velocity) {
        if (held_channel != channel) return 0;
        swallowed[note] = (uint8_t)(channel + 1U);
    } else {
        if (swallowed[note] != channel + 1U) return 0;
        swallowed[note] = 0;
    }
    unsigned w = held_write;
    if (w - held_read < HELD_QUEUE) {
        held_data[w & (HELD_QUEUE - 1U)] = (uint16_t)(note | velocity << 7);
        barrier();
        held_write = w + 1U;
    } else if (!velocity) {
        /* Full: a note-off must still reach the core (note-ons may drop). */
        unsigned i = note >> 5, bit = 1U << (note & 31U);
        if (!((off_request[i] ^ off_done[i]) & bit)) {
            off_request[i] ^= bit;
            barrier();
        }
    }
    return 1;
}

void groove_midirain_key(unsigned note, unsigned velocity)
{
    if (ready) mr_note_in(&rain, note, velocity);
}

/* The firmware dropped its notes without note-offs (panic): forget ours too,
 * and the Held input, whose note-offs may never come. */
void groove_midirain_forget(void)
{
    if (!ready) return;
    mr_forget(&rain);
    mr_held_clear(&rain);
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
 * rain off. Changing Track or Mode releases our notes on the old channel. */
void groove_midirain_state_load(const uint8_t *in, unsigned n)
{
    if (!ready) return;
    (void)mr_state_load(&rain, in, n);
    held_refresh();
}

void groove_midirain_mark_clean(void)
{
    if (ready && mr_state_save(&rain, clean_state, sizeof clean_state) != MR_STATE_BYTES)
        memset(clean_state, 0, sizeof clean_state);
}

unsigned groove_midirain_dirty(void)
{
    uint8_t now[MR_STATE_BYTES];
    return ready && mr_state_save(&rain, now, sizeof now) == MR_STATE_BYTES &&
           memcmp(now, clean_state, sizeof now) != 0;
}

unsigned groove_midirain_state_default(void)
{
    uint8_t now[MR_STATE_BYTES];
    return !ready || (mr_state_save(&rain, now, sizeof now) == MR_STATE_BYTES &&
                      !memcmp(now, default_state, sizeof now));
}
