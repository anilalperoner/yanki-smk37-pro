/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's machine effects on the computer: for each effect a phrase played dry, then with the effect at its knob
 * low then high, then its lower pad held (the extreme). Then all eight at once (tests/cpu_fx.c: the CPU).
 *   cc -O2 -I app/dsp -I <fm1-base>/include tests/render_fx.c app/dsp/yk.c app/dsp/fx.c -o build/render_fx -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "yk.h"
#include "fx.h"

static int16_t dly[YK_DLY_LEN], pool[FX_POOL_CELLS];
static FILE *wav;
static uint32_t frames;
static yk_params_t P;
static uint64_t cpu_n;
static int cur = -1;
static float amt, ext;
static uint32_t ev_count;

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void wav_open(const char *dir, const char *name)
{
    char path[512];
    static const uint8_t hdr[44] = {0};
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    wav = fopen(path, "wb");
    fwrite(hdr, 1, 44, wav);
    frames = 0;
}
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
static void run(float seconds)
{
    uint32_t n = (uint32_t)(seconds * YK_FS), i;
    float b[128];
    int16_t o[128];
    while (n) {
        uint32_t m = n > 128 ? 128 : n;
        int s;
        for (s = 0; s < FX_SLOTS; s++)
            fx_set(s, cur < 0 ? 0 : (cur == 99 || s == cur), amt, (cur == 99 || s == cur) ? ext : 0.0f);
        yk_set(&P);
        yk_render(b, m);
        fx_render(b, m);
        cpu_n += m;
        if (fx_events())
            ev_count++;
        for (i = 0; i < m; i++) {
            if (!isfinite(b[i])) {
                fprintf(stderr, "render_fx: not a number\n");
                exit(1);
            }
            o[i] = (int16_t)lrintf(fmaxf(-1.0f, fminf(1.0f, b[i])) * 30000.0f);
        }
        fwrite(o, 2, m, wav);
        frames += m;
        n -= m;
    }
}
static void phrase(void)                     /* eighths at 120 BPM: 2 s */
{
    static const int line[] = {45, 48, 52, 57, 55, 52, 50, 48};
    int k;
    for (k = 0; k < 8; k++) {
        yk_note_on(line[k], 90 + 30 * (k % 4 == 0));
        fx_note(line[k], 100);
        run(0.18f);
        yk_note_off();
        run(0.07f);
    }
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    int f;
    char name[64];
    /* in the banks' order: A FREE 1-8, B TEMPO 1-8 (as the keyboard starts) */
    static const int ORDER[FX_N] = {FX_HUM, FX_WHINE, FX_BROWNOUT, FX_DRIFT, FX_GHOST, FX_RESON, FX_BITROT, FX_MIMIC,
                                    FX_GLITCH, FX_UNDERRUN, FX_FAN, FX_PACKET, FX_DOPPLER, FX_MARKOV, FX_EMI, FX_SHEPARD};
    for (int o = 0; o < FX_N; o++) {
        f = ORDER[o];
        memset(&P, 0, sizeof P);
        P.lfo_rate = 0.4f; P.cutoff = 0.6f; P.peak = 0.4f; P.dly_time = 0.4f; P.dly_fb = 0.35f;
        P.dly_level = 0.25f; P.env = 0.4f; P.time_mul = 1.0f; P.detune = 0.08f;
        yk_init(dly);
        fx_init(pool);
        fx_attach_delay(dly, YK_DLY_LEN);
        fx_tempo(120.0f, 0.25f);                   /* 120 BPM, a 1/16 grid */
        fx_key(9, 0x5ADu);                         /* A minor: the phrase's key */
        for (int s = 0; s < FX_SLOTS; s++)
            fx_slot(s, s);
        snprintf(name, sizeof name, "fx%c%d-%s", o < 8 ? 'a' : 'b', o % 8 + 1, FX_SHORT[f]);
        for (char *c = name; *c; c++) *c = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
        wav_open(dir, name);
        cur = -1; amt = 0; ext = 0;
        phrase();                                  /* dry */
        cur = f; amt = 0.25f;
        phrase();                                  /* low */
        if (f == FX_MIMIC)
            run(2.6f);                             /* (it answers after a pause) */
        amt = 0.8f;
        phrase();                                  /* high */
        if (f == FX_MIMIC)
            run(2.6f);
        ext = 0.9f;                                /* the lower pad held */
        phrase();
        ext = 0.0f;
        run(3.0f);                                 /* (MIMIC answers after a pause) */
        wav_close();
    }
    /* all eight on: the CPU */
    wav_open(dir, "fx-hepsi");               /* all sixteen at once */
    cur = 99; amt = 0.6f; ext = 0;
    phrase(); phrase();
    wav_close();
    printf("events seen in %u blocks\n", ev_count);
    return 0;
}
