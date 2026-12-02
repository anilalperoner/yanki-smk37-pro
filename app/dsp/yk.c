/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's sound engine (yk.h). One voice, float, at 44.1 kHz:
 *   oscillators  saw and square with polyBLEP edges; a second one detuned above the first (off at the detune's bottom)
 *   filter       a Sallen-Key 2-pole low-pass as in the MS-20 (the Korg35 topology, zero-delay feedback after
 *                V. Zavalishin, "The Art of VA Filter Design"), tanh in the loop: peak near the top rings, at the top
 *                it oscillates by itself and the saturation holds its level
 *   LFO          triangle or square, to pitch (up to +-12 semitones) or to the filter (up to +-4 octaves)
 *   envelopes    the amp a gate (3 ms in, 60 ms out); the filter an attack-decay that the ENV fader opens and lengthens
 *   delay        a 16-bit line read where the delay time says, the time gliding there (a turn is heard as a pitch
 *                bend), a little wow; in the loop a tone that darkens as the time grows (as a bucket brigade's clock
 *                slows), a DC cut, tanh: feedback near 1 runs on, at the top a breath of noise keeps it singing
 *                with no note played */
#include "yk.h"
#include "fastmath.h"

#define DT (1.0f / YK_FS)

static struct {
    /* the voice */
    float note_tgt, pitch;               /* semitones (MIDI), the glided pitch */
    float vel, gate, amp;
    int held;
    float p1, p2;                        /* oscillator phases 0..1 */
    float fenv;                          /* filter envelope 0..1 */
    uint8_t fenv_up;                     /* attack phase */
    float lfo_ph, lfo_v, lfo_sq;         /* LFO phase, value, the square smoothed */
    /* the filter: three one-pole states */
    float z_lp1, z_lp2, z_hp;
    /* smoothed controls */
    float s_cut, s_peak, s_lvl, s_dry, s_detl;
    /* the delay */
    int16_t *buf;
    uint32_t w;
    float d_cur;                         /* the read distance in samples, gliding */
    float lp, hp_x, hp_y;                /* the loop's tone and DC cut */
    float wow;
    uint32_t seed;
    float meter;
    yk_params_t p;
} v;

void yk_init(int16_t *dly_buf)
{
    uint32_t i;
    v.buf = dly_buf;
    for (i = 0; i < YK_DLY_LEN; i++)
        v.buf[i] = 0;
    v.w = 0u;
    v.d_cur = 0.3f * YK_FS;
    v.pitch = v.note_tgt = 48.0f;
    v.seed = 0x1234567u;
    v.s_cut = 0.6f;
    v.p.time_mul = 1.0f;
    v.held = 0;
}

void yk_note_on(int note, int vel)
{
    v.note_tgt = (float)note;
    v.vel = (float)vel * (1.0f / 127.0f);
    if (!v.held || v.gate < 0.5f) {      /* a fresh note (not legato): the filter envelope starts again */
        v.fenv_up = 1u;
        if (v.p.lfo_sync)
            v.lfo_ph = 0.0f;
        if (v.amp < 0.001f && v.p.glide < 0.02f)
            v.pitch = v.note_tgt;        /* from silence with no glide: no slide in */
    }
    v.held = 1;
    v.gate = 1.0f;
}

void yk_note_off(void)
{
    v.held = 0;
    v.gate = 0.0f;
}

void yk_set(const yk_params_t *p) { v.p = *p; }

void yk_panic(void)
{
    uint32_t i;
    v.held = 0;
    v.gate = v.amp = v.fenv = 0.0f;
    v.z_lp1 = v.z_lp2 = v.z_hp = 0.0f;
    v.lp = v.hp_x = v.hp_y = 0.0f;
    if (v.buf)
        for (i = 0; i < YK_DLY_LEN; i++)
            v.buf[i] = 0;
}

float yk_lfo_now(void) { return v.lfo_v; }
float yk_dly_now(void) { return v.meter; }

static inline float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static inline float osc(float ph, float dt, uint32_t wave)
{
    float s = 0.0f, q;
    if (wave != YK_WAVE_SQR)
        s = 2.0f * ph - 1.0f - blep(ph, dt);
    if (wave != YK_WAVE_SAW) {
        float p2 = ph + 0.5f;
        if (p2 >= 1.0f)
            p2 -= 1.0f;
        q = (ph < 0.5f ? 1.0f : -1.0f) + blep(ph, dt) - blep(p2, dt);
        s = wave == YK_WAVE_BOTH ? 0.6f * (s + q) : q;
    }
    return s;
}

static inline float noise(void)
{
    v.seed = v.seed * 1664525u + 1013904223u;
    return (float)(int32_t)v.seed * (1.0f / 2147483648.0f);
}

void yk_render(float *out, uint32_t n)
{
    const yk_params_t *P = &v.p;
    uint32_t i;
    /* once a block: what the controls ask, in the engine's terms */
    float glide_k = P->glide < 0.01f ? 1.0f : 1.0f - fm_expf(-DT / (P->glide * P->glide * 1.5f + 0.001f));
    float lfo_hz = P->lfo_hz > 0.0f ? P->lfo_hz : 0.05f * fm_exp2f(P->lfo_rate * 9.64f);
    float lfo_a = P->lfo_amt * P->lfo_amt;
    float lfo_pitch = P->lfo_to == YK_TO_PITCH ? lfo_a * 12.0f : 0.0f;
    float lfo_flt = P->lfo_to == YK_TO_FILTER ? lfo_a * 4.0f : 0.0f;
    float env_oct = P->env * 6.0f * (0.4f + 0.6f * v.vel);
    float env_dec = 1.0f - fm_expf(-DT / (0.04f + P->env * P->env * 1.2f));
    float det = P->detune < 0.03f ? 0.0f : (P->detune - 0.03f) * (1.0f / 0.97f);
    float det_semi = 12.0f * det * det * det + 0.03f * det;   /* a slow beat first, at the top an octave */
    float det_lvl = P->detune < 0.03f ? 0.0f : 1.0f;
    float cut_tgt = P->cutoff * 9.8f + P->flt_throw;          /* octaves above 20 Hz */
    float pk = P->peak + P->peak_add;
    float K_tgt = 0.02f + fm_clampf(pk, 0.0f, 1.0f) * 2.23f;  /* past 2.0 (peak ~0.9) it oscillates */
    float d_tgt = (P->dly_samples > 0.0f ? P->dly_samples : (0.02f + P->dly_time * P->dly_time * 1.30f) * YK_FS) *
                  P->time_mul;
    float tone = 1.0f - fm_expf(-FM_TWO_PI * (6500.0f - 4200.0f * P->dly_time) * DT);
    /* the feedback as the little analog delays have it: long tails from the middle, near endless at three quarters,
       over the edge (the loop's tanh holds it) in the last part; FB MAX further still */
    float fbg = P->freeze ? 1.0f : P->fb_max ? 1.30f : 1.12f * (1.0f - fm_powf(1.0f - fm_clampf(P->dly_fb, 0.0f, 1.0f), 2.2f));
    float lvl_tgt = P->throw_on ? fm_maxf(P->dly_level, 0.9f) : P->dly_level;
    float send = P->throw_on ? 1.5f : 1.0f;
    float dry_tgt = P->dry_kill ? 0.0f : 1.0f;
    float hiss = (P->fb_max || P->dly_fb > 0.85f) && !P->freeze ? 0.0006f : 0.0f;
    float meter = 0.0f;
    if (d_tgt > (float)(YK_DLY_LEN - 4u))
        d_tgt = (float)(YK_DLY_LEN - 4u);
    for (i = 0; i < n; i++) {
        float pitch, f1, dt1, dt2, s, cut, fc, g, G, K, a0, y1, s35, u, y, x, r, rd, wv;
        uint32_t ri;
        /* LFO */
        v.lfo_ph += lfo_hz * DT;
        if (v.lfo_ph >= 1.0f)
            v.lfo_ph -= 1.0f;
        if (P->lfo_wave == YK_LFO_TRI) {
            v.lfo_v = 4.0f * fm_fabsf(v.lfo_ph - 0.5f) - 1.0f;
        } else {
            v.lfo_sq += ((v.lfo_ph < 0.5f ? 1.0f : -1.0f) - v.lfo_sq) * 0.03f;   /* (no click on its edge) */
            v.lfo_v = v.lfo_sq;
        }
        /* pitch */
        v.pitch += (v.note_tgt - v.pitch) * glide_k;
        pitch = v.pitch + P->tune + P->oct * 12.0f + P->bend + v.lfo_v * lfo_pitch;
        f1 = 440.0f * fm_exp2f((pitch - 69.0f) * (1.0f / 12.0f));
        dt1 = fm_minf(f1 * DT, 0.45f);
        dt2 = fm_minf(dt1 * fm_exp2f(det_semi * (1.0f / 12.0f)), 0.45f);
        v.p1 += dt1;
        if (v.p1 >= 1.0f)
            v.p1 -= 1.0f;
        v.p2 += dt2;
        if (v.p2 >= 1.0f)
            v.p2 -= 1.0f;
        v.s_detl += (det_lvl - v.s_detl) * 0.002f;
        s = osc(v.p1, dt1, P->wave) + v.s_detl * osc(v.p2, dt2, P->wave);
        s *= 0.55f;
        /* envelopes */
        v.amp += (v.gate * (0.35f + 0.65f * v.vel) - v.amp) * (v.gate > 0.5f ? 0.0075f : 0.00038f);
        if (v.fenv_up) {
            v.fenv += 0.0076f;           /* 3 ms */
            if (v.fenv >= 1.0f) {
                v.fenv = 1.0f;
                v.fenv_up = 0u;
            }
        } else {
            v.fenv -= v.fenv * env_dec;
        }
        /* the filter */
        v.s_cut += (cut_tgt - v.s_cut) * 0.0025f;
        v.s_peak += (K_tgt - v.s_peak) * 0.0025f;
        cut = v.s_cut + v.fenv * env_oct + v.lfo_v * lfo_flt;
        fc = fm_minf(20.0f * fm_exp2f(fm_clampf(cut, 0.0f, 10.2f)), 0.42f * YK_FS);
        g = fm_tanf(FM_PI * fc * DT);
        G = g / (1.0f + g);
        K = v.s_peak;
        a0 = 1.0f / (1.0f - K * G + K * G * G);
        x = s * 0.8f;
        {   /* the first low-pass */
            float vn = (x - v.z_lp1) * G;
            y1 = vn + v.z_lp1;
            v.z_lp1 = y1 + vn;
        }
        s35 = v.z_hp * (-1.0f / (1.0f + g)) + v.z_lp2 * ((K - K * G) / (1.0f + g));
        u = fm_tanhf(a0 * (y1 + s35));
        {   /* the second low-pass */
            float vn = (u - v.z_lp2) * G;
            y = vn + v.z_lp2;
            v.z_lp2 = y + vn;
        }
        {   /* the high-pass in the feedback path */
            float yk = K * y, vn = (yk - v.z_hp) * G, lp = vn + v.z_hp;
            v.z_hp = lp + vn;
        }
        y = fm_flush(y);
        v.z_lp1 = fm_flush(v.z_lp1);
        v.z_lp2 = fm_flush(v.z_lp2);
        v.z_hp = fm_flush(v.z_hp);
        y *= v.amp;
        /* the delay */
        if (!P->freeze)
            v.d_cur += fm_clampf((d_tgt - v.d_cur) * 0.00012f, -0.9f, 0.9f);   /* the glide: the pitch bends */
        v.wow += 0.55f * DT;
        if (v.wow >= 1.0f)
            v.wow -= 1.0f;
        rd = v.d_cur * (1.0f + 0.0022f * fm_sin_turns(v.wow)) + 1.0f;
        r = (float)v.w - rd;
        if (r < 0.0f)
            r += (float)YK_DLY_LEN;
        ri = (uint32_t)r;
        {
            float fr = r - (float)ri, a = v.buf[ri & (YK_DLY_LEN - 1u)], b = v.buf[(ri + 1u) & (YK_DLY_LEN - 1u)];
            r = (a + (b - a) * fr) * (1.0f / 16384.0f);
        }
        if (P->freeze) {
            wv = r;
        } else {
            v.lp += (r - v.lp) * tone;
            v.hp_y = 0.9929f * (v.hp_y + v.lp - v.hp_x);   /* ~50 Hz */
            v.hp_x = v.lp;
            wv = fm_tanhf(y * send + fbg * v.hp_y + hiss * noise());
        }
        v.buf[v.w] = (int16_t)(fm_clampf(wv, -1.99f, 1.99f) * 16384.0f);
        v.w = (v.w + 1u) & (YK_DLY_LEN - 1u);
        v.s_lvl += (lvl_tgt - v.s_lvl) * 0.002f;
        v.s_dry += (dry_tgt - v.s_dry) * 0.002f;
        meter = fm_maxf(meter, fm_fabsf(r));
        out[i] = fm_flush(fm_tanhf((y * v.s_dry + r * v.s_lvl) * 1.3f));
    }
    v.meter = meter;
}
