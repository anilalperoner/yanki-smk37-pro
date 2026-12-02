/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's engine on the computer: a few played demos written as WAV files, to hear it before the keyboard does.
 *   cc -O2 -I app/dsp -I <fm1-base>/include tests/render.c app/dsp/yk.c -o build/render -lm && build/render OUTDIR */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "yk.h"

static int16_t dly[YK_DLY_LEN];
static FILE *wav;
static uint32_t frames;
static float peak_abs;

static void wav_open(const char *dir, const char *name)
{
    char path[512];
    static const uint8_t hdr[44] = {0};
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    wav = fopen(path, "wb");
    fwrite(hdr, 1, 44, wav);
    frames = 0;
    peak_abs = 0;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static void wav_close(void)
{
    uint8_t h[44];
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x44\xAC\0\0\x88\x58\x01\0\x02\0\x10\0data", 40);
    put32(h + 4, 36 + frames * 2);
    put32(h + 40, frames * 2);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
    fclose(wav);
}

static yk_params_t P;
static double cpu_s;
static uint64_t cpu_n;

static void run(float seconds)           /* render with P as it is now */
{
    uint32_t n = (uint32_t)(seconds * YK_FS), i;
    float b[256];
    int16_t o[256];
    while (n) {
        uint32_t m = n > 256 ? 256 : n;
        clock_t t0 = clock();
        yk_set(&P);
        yk_render(b, m);
        cpu_s += (double)(clock() - t0) / CLOCKS_PER_SEC;
        cpu_n += m;
        for (i = 0; i < m; i++) {
            float s = b[i];
            if (!isfinite(s)) {
                fprintf(stderr, "render: not a number\n");
                exit(1);
            }
            if (fabsf(s) > peak_abs)
                peak_abs = fabsf(s);
            o[i] = (int16_t)lrintf(s * 30000.0f);
        }
        fwrite(o, 2, m, wav);
        frames += m;
        n -= m;
    }
}

static void ramp(float *x, float to, float seconds, int steps)   /* a knob turned over the time */
{
    float from = *x;
    int k;
    for (k = 1; k <= steps; k++) {
        *x = from + (to - from) * k / steps;
        run(seconds / steps);
    }
}

static void defaults(void)
{
    memset(&P, 0, sizeof P);
    P.lfo_rate = 0.45f;
    P.cutoff = 0.55f;
    P.peak = 0.35f;
    P.dly_time = 0.45f;
    P.dly_fb = 0.45f;
    P.dly_level = 0.4f;
    P.env = 0.45f;
    P.time_mul = 1.0f;
    yk_init(dly);
}

static void play(int note, int vel, float len, float gap)
{
    yk_note_on(note, vel);
    run(len);
    yk_note_off();
    run(gap);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    static const int line[] = {36, 36, 48, 36, 39, 36, 43, 41};
    int k;

    /* 1. a bass line: saw, glide, the filter envelope */
    defaults();
    wav_open(dir, "01-bas-glide");
    P.glide = 0.25f;
    P.env = 0.6f;
    P.peak = 0.55f;
    P.cutoff = 0.35f;
    for (k = 0; k < 16; k++)
        play(line[k & 7], 70 + 50 * (k % 3 == 0), 0.16f, 0.06f);
    run(1.5f);
    wav_close();
    printf("01 peak %.2f\n", peak_abs);

    /* 2. the filter: cutoff swept with the peak going up to where it screams on its own */
    defaults();
    wav_open(dir, "02-filtre-ciglik");
    P.dly_level = 0.0f;
    P.env = 0.0f;
    P.cutoff = 0.2f;
    yk_note_on(36, 100);
    ramp(&P.cutoff, 0.85f, 2.0f, 200);
    ramp(&P.peak, 1.0f, 1.5f, 150);
    ramp(&P.cutoff, 0.3f, 3.0f, 300);
    ramp(&P.cutoff, 0.7f, 2.0f, 200);
    yk_note_off();
    run(1.0f);
    wav_close();
    printf("02 peak %.2f\n", peak_abs);

    /* 3. the delay: echoes, the time turned while they play (the pitch bends), then feedback to the top: it sings on */
    defaults();
    wav_open(dir, "03-delay-uzay");
    P.dly_level = 0.7f;
    P.dly_fb = 0.6f;
    P.dly_time = 0.5f;
    P.wave = YK_WAVE_SQR;
    P.cutoff = 0.6f;
    for (k = 0; k < 4; k++)
        play(60 + 3 * k, 110, 0.12f, 0.35f);
    ramp(&P.dly_time, 0.2f, 1.2f, 120);
    ramp(&P.dly_time, 0.7f, 1.5f, 150);
    play(67, 120, 0.1f, 0.2f);
    ramp(&P.dly_fb, 1.0f, 1.0f, 100);
    run(3.0f);
    ramp(&P.dly_time, 0.3f, 2.0f, 200);
    run(1.0f);
    ramp(&P.dly_fb, 0.3f, 0.5f, 50);
    run(2.5f);
    wav_close();
    printf("03 peak %.2f\n", peak_abs);

    /* 4. the LFO: a triangle to the pitch (siren), then a square to the filter */
    defaults();
    wav_open(dir, "04-lfo");
    P.lfo_to = YK_TO_PITCH;
    P.lfo_amt = 0.5f;
    P.lfo_rate = 0.3f;
    yk_note_on(57, 100);
    run(2.0f);
    ramp(&P.lfo_rate, 0.65f, 1.5f, 100);
    P.lfo_to = YK_TO_FILTER;
    P.lfo_wave = YK_LFO_SQR;
    P.lfo_amt = 0.7f;
    P.lfo_rate = 0.5f;
    P.peak = 0.7f;
    P.cutoff = 0.45f;
    run(2.5f);
    yk_note_off();
    run(1.5f);
    wav_close();
    printf("04 peak %.2f\n", peak_abs);

    /* 5. both waves and the second oscillator: detune from a slow beat to an octave */
    defaults();
    wav_open(dir, "05-detune");
    P.wave = YK_WAVE_BOTH;
    P.dly_level = 0.25f;
    yk_note_on(45, 100);
    P.detune = 0.1f;
    run(1.5f);
    ramp(&P.detune, 1.0f, 3.0f, 300);
    yk_note_off();
    run(1.0f);
    wav_close();
    printf("05 peak %.2f\n", peak_abs);

    /* 6. the pads: a delay throw, freeze, a filter throw down and up, an octave up */
    defaults();
    wav_open(dir, "06-padler");
    P.dly_level = 0.3f;
    for (k = 0; k < 4; k++)
        play(52 + 5 * (k & 1), 100, 0.15f, 0.1f);
    P.throw_on = 1;
    play(64, 120, 0.15f, 0.1f);
    P.throw_on = 0;
    run(0.4f);
    P.freeze = 1;
    run(2.0f);
    P.freeze = 0;
    P.flt_throw = -3.0f;
    for (k = 0; k < 4; k++)
        play(48 + 7 * (k & 1), 100, 0.15f, 0.1f);
    P.flt_throw = 2.5f;
    P.oct = 1.0f;
    for (k = 0; k < 4; k++)
        play(48 + 7 * (k & 1), 100, 0.15f, 0.1f);
    P.flt_throw = 0;
    P.oct = 0;
    run(1.5f);
    wav_close();
    printf("06 peak %.2f\n", peak_abs);

    printf("host: %.1f ns a sample (%.2f %% of real time on this computer)\n", cpu_s / cpu_n * 1e9,
           cpu_s / (cpu_n / YK_FS) * 100.0);
    return 0;
}
