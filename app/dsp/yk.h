/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's sound engine: one voice (saw / square and a detuned second oscillator), a screaming 2-pole low-pass in the
 * manner of the MS-20 (cutoff, peak, self-oscillating), an LFO (triangle / square, to pitch or to the filter), glide,
 * a filter envelope, and a dirty space delay (the time glides, so a turn bends the echoes' pitch; full feedback sings
 * on its own). Plain C, no platform: the device renders it in app_render, the host renders it into WAV files.
 * All rates assume YK_FS. */
#pragma once
#include <stdint.h>

#define YK_FS 44100.0f
#define YK_DLY_LEN 65536u               /* the delay line: 16-bit cells, 1.49 s at 44.1 kHz (128 KB, in the pool) */

enum { YK_WAVE_SAW, YK_WAVE_SQR, YK_WAVE_BOTH, YK_NWAVES };
enum { YK_LFO_TRI, YK_LFO_SQR };
enum { YK_TO_PITCH, YK_TO_FILTER };

/* what the controls set: each 0..1 unless said (the engine smooths them, so a jump does not click) */
typedef struct {
    float tune;                          /* semitones, + octave and K1 */
    float lfo_rate, lfo_amt;             /* rate 0..1 (0.05 .. 40 Hz), amount 0..1 */
    float cutoff, peak;
    float dly_time, dly_fb, dly_level;   /* feedback 0..1 (1 = sings on its own) */
    float glide, env, detune;
    float bend;                          /* semitones */
    uint8_t wave, lfo_wave, lfo_to;
    /* the pads (live effects) */
    uint8_t throw_on;                    /* everything into the delay at full */
    uint8_t freeze;                      /* the delay loops what it holds, nothing new comes in */
    uint8_t fb_max;                      /* the delay's feedback past the edge */
    float time_mul;                      /* 0.5 / 1 / 2: the delay time halved or doubled (it glides there) */
    float flt_throw;                     /* octaves added to the cutoff (- down, + up) */
    float peak_add;                      /* added to peak */
    float oct;                           /* octaves added to the pitch */
    uint8_t lfo_sync;                    /* a new note restarts the LFO */
    uint8_t dry_kill;                    /* the dry voice muted: only the delay */
    /* the tempo (a grid on): the delay time and the LFO's rate from it instead of their knobs; 0: free */
    float dly_samples, lfo_hz;
} yk_params_t;

void yk_init(int16_t *dly_buf);          /* the delay line, YK_DLY_LEN cells (zeroed here) */
void yk_note_on(int note, int vel);      /* MIDI note and velocity 1..127; legato when a note is still held */
void yk_note_off(void);                  /* the gate closes (the last key let go) */
void yk_set(const yk_params_t *p);       /* once a block, before yk_render */
void yk_render(float *out, uint32_t n);  /* n mono samples, about -1..1 */
void yk_panic(void);
float yk_lfo_now(void);                  /* the LFO's value -1..1 (the screen) */
float yk_dly_now(void);                  /* the delay's output level 0..1 (the screen) */
