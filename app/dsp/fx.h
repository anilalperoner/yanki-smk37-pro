/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's machine effects: 16 slots (two banks of 8: A the free ones, B the tempo ones, by default) after the voice
 * and its delay, in slot order. Each slot holds
 * one effect (each effect in one slot at most), is on or off, has an amount (its knob, 0..1) and an extreme (its
 * lower pad held: the effect at its edge, the pad's velocity how far). Plain C, no platform, mono at YK_FS. */
#pragma once
#include <stdint.h>

enum {
    /* FX A: the machine's insides */
    FX_HUM, FX_WHINE, FX_BROWNOUT, FX_FAN, FX_EMI, FX_DRIFT, FX_PACKET, FX_UNDERRUN,
    /* FX B: the room and the mind */
    FX_GHOST, FX_GLITCH, FX_RESON, FX_DOPPLER, FX_BITROT, FX_MARKOV, FX_MIMIC, FX_SHEPARD,
    FX_N
};
#define FX_SLOTS 16
#define FX_NONE 0xFF

extern const char *const FX_NAME[FX_N];      /* "GROUND HUM" .. */
extern const char *const FX_SHORT[FX_N];     /* 8 characters at most: "HUM" .. */
extern const char *const FX_KNOB[FX_N];      /* what its knob is: "LEVEL", "RPM" .. */
extern const uint32_t FX_RGB[FX_N];          /* its pad colour */
int fx_ready(int fx);                        /* made (all of them, since 0.3) */

#define FX_POOL_CELLS 41984u                 /* the effects' buffers: 16-bit cells (82 KB, in the pool) */
void fx_init(int16_t *pool);
void fx_attach_delay(int16_t *cells, uint32_t n);   /* the voice's delay line, for BIT ROT */
void fx_slot(int slot, int fx);              /* which effect a slot holds (FX_NONE: empty) */
void fx_set(int slot, int on, float amount, float extreme);   /* extreme 0..1 (0: the pad up) */
void fx_tempo(float bpm, float grid_beats);  /* the tempo, and the grid's step in beats (0: no grid) */
float fx_beat(void);                         /* where the beat is: 0 .. 64 beats (the screen, the lights) */
void fx_key(int root, uint16_t mask);       /* the song's key: root 0..11 (C..B), mask bit i = i semitones above it
                                             * in the scale (0xFFF: all). The pitched effects keep to it */
int fx_snap(int note);                       /* the nearest note of the scale (down when two are as near) */
void fx_beat_sync(int start);                /* an outside clock's beat came (start: its first, from 0) */
void fx_note(int note, int vel);             /* a note began (EMI wakes up, the log hears it) */
void fx_render(float *buf, uint32_t n);      /* in place */
void fx_panic(void);
float fx_activity(int slot);                 /* 0..1: how hard the slot works now (the screen) */
uint32_t fx_events(void);                    /* bits of things that happened since the last call (FXE_*) */
enum { FXE_UNDERRUN = 1u, FXE_PACKET = 2u, FXE_SAG = 4u, FXE_EMI = 8u };
