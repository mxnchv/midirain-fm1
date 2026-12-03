/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "fm_patch.h"

/* midirain-fm1: the built-in copy of the 128 factory DX7 voices (fm_factory.inc, about
 * 10.5 KB of Flash plus 16 KB of SRAM) is left out so midirain fits: the official firmware
 * leaves 345 bytes free. The factory voices live in the independent voice library instead:
 * write groups A-D with the workbench (from official Open V14) before installing this
 * firmware. A group that was never written plays the standard DX7 INIT VOICE. */
static const uint8_t init_voice[128] = {
    /* operators 6..1: rates, levels, break point, depths, curves, RS|DET, AMS|KVS,
     * output level (op 1 only), mode|coarse 1, fine */
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 0,  2, 0,
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 0,  2, 0,
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 0,  2, 0,
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 0,  2, 0,
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 0,  2, 0,
    99,99,99,99, 99,99,99,0, 39,0,0, 0, 56, 0, 99, 2, 0,
    /* pitch EG rates and levels, algorithm 1, feedback 0 | key sync, LFO speed, delay,
     * PMD, AMD, sync | triangle | PMS 3, transpose C3, name */
    99,99,99,99, 50,50,50,50, 0, 8, 35,0,0,0, 49, 24,
    'I','N','I','T',' ','V','O','I','C','E'
};
FM1_DSP_CODE const uint8_t *groove_fm_factory_raw(unsigned program)
{
    (void)program;
    return init_voice;
}
FM1_DSP_CODE void groove_fm_factory(uint8_t p[156], unsigned program)
{
    groove_fm_unpack(p,groove_fm_factory_raw(program));
}
