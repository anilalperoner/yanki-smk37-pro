/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's machine effects (fx.h). Each effect is a small machine fault, made from nothing but arithmetic. Two kinds:
 * free ones run in their own time, and what happens to them suddenly waits for the grid's next step (fx_tempo: when
 * there is a grid); tempo ones are locked to the BPM, their steps the grid's (or 1/16 without one).
 * Free:
 *   GROUND HUM     the mains (on the key's root, 39..78 Hz) and its harmonics ripple the signal and buzz under it
 *   COIL WHINE     a thin high tone that climbs with the load (the signal's level), as a GPU's coils sing
 *   BROWNOUT       the voltage sags now and then: the level, the brightness and the speed (pitch) drop, recover
 *   CLOCK DRIFT    the sample clock wanders: a slow random walk of the speed, sometimes a jump
 *   VOCODER GHOST  the sound through three vowel formants that wander: a machine trying to speak
 *   RESONATOR      the rack's metal cabinet rings with what plays (three combs); the edge knocks on it
 *   BIT ROT        bits of the delay's memory flip at random: the echoes decay into digital dust
 *   MIMIC          after a pause the machine plays your last phrase back once, a little wrong
 * Tempo:
 *   GLITCH SCHED   slices of the last step repeated, reversed, sped up or cut, a slice a step
 *   BUF UNDERRUN   on a step it sticks: the last step repeats, half as long each time (a roll), to a buzz
 *   FAN SHEAR      the sound chopped by fan blades turning with the beat (1/2 .. 12 a beat)
 *   PACKET LOSS    packets of a step (or half): some dropped, some sent twice
 *   DOPPLER PASS   the sound passes by every 4, 2, 1 or 1/2 bars: closer louder and brighter (the edge: its pitch bends)
 *   MARKOV ECHO    a second voice answers each note, on the steps, with what came after it in your playing
 *   EMI BLEED      a phone's GSM bursts ("dit-didit") on the steps; a note wakes them
 *   SHEPARD        echoes an eighth apart, each a fourth, fifth or octave higher (lower left of the knob's middle)
 * The pitched ones keep to the key (fx_key): the hum, the whine, the buzzes, the cabinet, the answers. */
#include "fx.h"
#include "yk.h"
#include "fastmath.h"

#define DT (1.0f / YK_FS)

const char *const FX_NAME[FX_N] = {"GROUND HUM", "COIL WHINE", "BROWNOUT", "FAN SHEAR", "EMI BLEED", "CLOCK DRIFT",
                                   "PACKET LOSS", "BUF UNDERRUN", "VOCODER GHOST", "GLITCH SCHED", "RESONATOR",
                                   "DOPPLER PASS", "BIT ROT", "MARKOV ECHO", "MIMIC", "SHEPARD"};
const char *const FX_SHORT[FX_N] = {"HUM", "WHINE", "BROWN", "FAN", "EMI", "DRIFT", "PACKET", "UNDERRUN", "GHOST",
                                    "GLITCH", "RESON", "DOPPLER", "BITROT", "MARKOV", "MIMIC", "SHEPARD"};
const char *const FX_KNOB[FX_N] = {"LEVEL", "LOAD", "SAGS", "RPM", "BURSTS", "WANDER", "LOSS", "HICCUPS", "BABBLE",
                                   "CHAOS", "CABINET", "PASSES", "ROT", "ECHOES", "MUTATION", "CLIMB"};
const uint32_t FX_RGB[FX_N] = {0xFF7000u, 0xFFFFFFu, 0xC01000u, 0x60D0FFu, 0xFFE000u, 0x00FF90u, 0xFF00A0u,
                               0xFF2020u, 0x8060FFu, 0xFF60FFu, 0xC0A040u, 0x00A0FFu, 0x80FF00u, 0x40FFFFu,
                               0xFFA0A0u, 0xA0A0FFu};
int fx_ready(int fx) { return fx >= 0 && fx < FX_N; }

/* buffers in the pool */
#define BROWN_LEN 2048u
#define DRIFT_LEN 4096u
#define PKT_LEN 4096u
#define UND_LEN 8192u
#define GL_LEN 8192u
#define DOP_LEN 4096u
#define SH_LEN 8192u
#define RES_LEN 1024u                            /* each of the three combs */

static struct {
    uint8_t fx;                          /* the effect held */
    uint8_t on;
    float amt, ext;                      /* the targets */
    float s_amt, s_ext, mix;             /* smoothed */
    float act;
} sl[FX_SLOTS];

static uint32_t seed = 0x9E3779B9u, events;
static float env;                        /* the chain's input level, followed */

/* the tempo: bank B's effects run on it; bank A's sudden things wait for the grid's next step (when there is one) */
static float bpm = 120.0f, spb = YK_FS * 0.5f;   /* samples a beat */
static float grid_beats;                 /* the grid's step in beats, 0: off */
static float beat_pos;                   /* beats, 0 .. 64 */
static uint32_t grid_idx, base_idx;
static uint8_t tick, tickb;              /* this sample: a grid step / a tempo step (the grid's, or 1/16 without) */
static inline float bstep_beats(void) { return grid_beats > 0.0f ? grid_beats : 0.25f; }
static inline uint32_t fit(float samples, uint32_t max)   /* a tempo length halved until it fits a buffer */
{
    while (samples > (float)max)
        samples *= 0.5f;
    return samples < 32.0f ? 32u : (uint32_t)samples;
}
static inline int on_grid(uint8_t *pend, int fire)   /* bank A: a sudden thing, at the grid's next step */
{
    if (fire)
        *pend = 1u;
    if (*pend && (grid_beats <= 0.0f || tick)) {
        *pend = 0u;
        return 1;
    }
    return 0;
}

static inline float rnd(void)            /* -1..1 */
{
    seed = seed * 1664525u + 1013904223u;
    return (float)(int32_t)seed * (1.0f / 2147483648.0f);
}
static inline float rnd01(void) { return 0.5f + 0.5f * rnd(); }
static inline uint32_t lrand_fx(uint32_t n)   /* 0 .. n-1 */
{
    seed = seed * 1664525u + 1013904223u;
    return n ? (seed >> 8) % n : 0u;
}
static inline float sinT(float t) { return fm_sin_turns(t); }
static inline float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }

/* the key: what the pitched effects keep to */
static int key_root;
static uint16_t key_mask = 0xFFFu;
static float key_hz = 261.63f;                       /* the root, in the octave above middle C */
void fx_key(int root, uint16_t mask)
{
    key_root = ((root % 12) + 12) % 12;
    key_mask = (uint16_t)(mask & 0xFFFu ? mask & 0xFFFu : 0xFFFu);
    key_hz = 261.63f * fm_exp2f((float)key_root * (1.0f / 12.0f));
}
int fx_snap(int note)
{
    static const int8_t TRY[12] = {0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6};
    int k;
    for (k = 0; k < 12; k++) {
        int n = note + TRY[k], pc = ((n - key_root) % 12 + 12) % 12;
        if (key_mask >> pc & 1u)
            return n < 0 ? n + 12 : n > 127 ? n - 12 : n;
    }
    return note;
}
static float root_near(float hz)                     /* the root in the octave nearest hz */
{
    return key_hz * fm_exp2f(fm_floorf(fm_log2f(hz / key_hz) + 0.5f));
}
static float hum_f = 65.4f, emi_f = 261.6f, res_f = 130.8f;   /* (once a block: the key's notes they ring on) */
static float hz_snap(float hz)                       /* a frequency to the scale's nearest note */
{
    float n = 69.0f + 12.0f * fm_log2f(hz * (1.0f / 440.0f));
    return 440.0f * fm_exp2f(((float)fx_snap((int)fm_floorf(n + 0.5f)) - 69.0f) * (1.0f / 12.0f));
}

static inline float ring_read(const int16_t *b, uint32_t mask, uint32_t w, float d)   /* d samples back */
{
    float r = (float)w - d;
    uint32_t i;
    float f;
    while (r < 0.0f)
        r += (float)(mask + 1u);
    i = (uint32_t)r;
    f = r - (float)i;
    return ((float)b[i & mask] + ((float)b[(i + 1u) & mask] - (float)b[i & mask]) * f) * (1.0f / 16384.0f);
}
static inline int16_t cell(float x) { return (int16_t)(fm_clampf(x, -1.99f, 1.99f) * 16384.0f); }

/* ---------------------------------------------------------------- GROUND HUM */
static float hum_ph;
static float hum(float x, float a, float e)
{
    float p = hum_ph = wrap(hum_ph + hum_f * DT), buzz, lvl;   /* (the mains, tuned to the key's root) */
    buzz = sinT(p) + 0.5f * sinT(2.0f * p) + 0.33f * sinT(3.0f * p) + 0.25f * sinT(4.0f * p) + 0.2f * sinT(5.0f * p);
    lvl = (0.03f + 0.12f * a + 0.3f * e) * (0.3f + 0.7f * fm_minf(env * 3.0f, 1.0f));
    x *= 1.0f - 0.55f * a * (0.5f + 0.5f * sinT(p));
    x += lvl * 0.35f * buzz;
    return e > 0.0f ? fm_tanhf(x * (1.0f + 3.0f * e)) : x;
}

/* ---------------------------------------------------------------- COIL WHINE */
static float wh_ph, wh_f = 6000.0f, wh_j, wh_note = 6000.0f;
static uint32_t wh_n;
static float whine(float x, float a, float e)
{
    float s, amp;
    if (!(wh_n++ & 63u)) {                           /* the tone it climbs to: a note of the key */
        float tgt = 2200.0f + 3500.0f * fm_minf(env * 2.5f, 1.0f) * (0.3f + 0.7f * a) + 2000.0f * e;
        wh_note = hz_snap(tgt);
    }
    wh_f += (wh_note - wh_f) * 0.0015f;             /* (it slides from note to note) */
    wh_j += (rnd() - wh_j) * 0.002f;
    wh_ph = wrap(wh_ph + wh_f * (1.0f + 0.002f * wh_j) * DT);
    s = sinT(wh_ph) + 0.25f * sinT(3.0f * wh_ph);
    amp = (0.03f + 0.1f * a) * fm_minf(env * 4.0f, 1.0f) + 0.15f * e;
    return x + amp * 0.5f * s;
}

/* ---------------------------------------------------------------- BROWNOUT */
static int16_t *bo_buf;
static uint32_t bo_w;
static float bo_sag, bo_tgt, bo_lp, bo_d = 40.0f;
static uint32_t bo_hold;
static uint8_t bo_pend;
static float brownout(float x, float a, float e)
{
    float s, cut, k, y, dtg;
    if (bo_hold)
        bo_hold--;
    else if (bo_tgt > 0.0f)
        bo_tgt = 0.0f;                               /* the sag over: recover */
    if (on_grid(&bo_pend, !bo_hold && !bo_pend && rnd01() < (0.15f + 1.6f * a) * DT)) {   /* a sag, now and then */
        bo_tgt = 0.35f + 0.65f * rnd01() * (0.4f + 0.6f * a);
        bo_hold = (uint32_t)((0.12f + 0.5f * rnd01()) * YK_FS);
        events |= FXE_SAG;
    }
    s = fm_maxf(bo_tgt, e);
    bo_sag += (s - bo_sag) * (s > bo_sag ? 0.00012f : 0.00005f);   /* down in ~200 ms, up in ~450 */
    s = bo_sag;
    /* the speed: the read distance grows while it sags (slower: lower), shrinks back as it recovers */
    dtg = 40.0f + s * 1500.0f;
    bo_d += fm_clampf(dtg - bo_d, -0.5f, 0.3333f);  /* (sagging a fifth below, recovering a fifth above: in key) */
    bo_buf[bo_w] = cell(x);
    y = ring_read(bo_buf, BROWN_LEN - 1u, bo_w, bo_d);
    bo_w = (bo_w + 1u) & (BROWN_LEN - 1u);
    cut = 14000.0f * fm_exp2f(-6.5f * s);
    k = 1.0f - fm_expf(-FM_TWO_PI * cut * DT);
    bo_lp = fm_flush(bo_lp + (y - bo_lp) * k);
    y = bo_lp * (1.0f - 0.85f * s);
    if (s > 0.55f) {                                 /* deep: the converter starves too */
        float q = 4.0f + 60.0f * (1.0f - s);
        y = fm_floorf(y * q + 0.5f) / q;
    }
    return y;
}

/* ---------------------------------------------------------------- FAN SHEAR (tempo) */
static float fan_mult = 4.0f, fan_lp;
static float fan(float x, float a, float e)
{
    static const float MULT[8] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f};   /* blades a beat */
    float tgt = MULT[(int)(a * 7.99f)] * (1.0f + 15.0f * e), w, sh, depth, n, ph;
    fan_mult += (tgt - fan_mult) * 0.0002f;          /* (it spins up and down to the new speed) */
    ph = beat_pos * fan_mult;
    ph -= fm_floorf(ph);                             /* locked to the beat */
    w = 0.5f + 0.5f * sinT(ph);
    sh = w * w;
    sh *= sh;                                        /* (a blade passing: short) */
    depth = fm_minf(0.55f + 0.35f * a + 0.5f * e, 0.97f);
    n = rnd();
    fan_lp += (n - fan_lp) * 0.08f;
    return x * (1.0f - depth * sh) + fan_lp * sh * (0.02f + 0.06f * a);
}

/* ---------------------------------------------------------------- EMI BLEED (tempo) */
static float emi_ph, emi_g, emi_hp_x, emi_hp_y;
static uint32_t emi_left, emi_seg;
static uint8_t emi_gate, emi_want;
static void emi_burst(float seconds)
{
    emi_left = (uint32_t)(seconds * YK_FS);
    emi_seg = 0u;
    events |= FXE_EMI;
}
static float emi(float x, float a, float e)
{
    float sq, b, sub = bstep_beats() * spb * 0.25f;   /* its dits: quarters of the tempo's step */
    if (tickb && !emi_left && (emi_want || e > 0.0f || rnd01() < 0.05f + 0.3f * a)) {
        emi_want = 0u;
        emi_burst((e > 0.0f ? 2.0f : 1.0f + (float)lrand_fx(3u)) * bstep_beats() * spb * (1.0f / YK_FS));
    }
    if (emi_left) {
        emi_left--;
        if (!emi_seg) {                              /* dit, didit: on and off in steps of the tempo */
            emi_gate ^= 1u;
            emi_seg = (uint32_t)(sub * (float)(1u + lrand_fx(emi_gate ? 2u : 3u)));
        }
        emi_seg--;
    } else {
        emi_gate = 0u;
    }
    emi_g = fm_flush(emi_g + ((float)emi_gate - emi_g) * 0.05f);
    emi_ph = wrap(emi_ph + emi_f * DT);   /* (GSM's 217 Hz, moved to the key's root) */
    sq = emi_ph < 0.125f ? 1.0f : -0.14f;            /* (TDMA: one slot in eight) */
    emi_hp_y = fm_flush(0.96f * (emi_hp_y + sq - emi_hp_x));
    emi_hp_x = sq;
    b = emi_hp_y * emi_g * (0.06f + 0.3f * a + 0.25f * e);
    return x * (1.0f - 0.35f * emi_g) + b;
}

/* ---------------------------------------------------------------- CLOCK DRIFT */
static int16_t *dr_buf;
static uint32_t dr_w;
static float dr_walk, dr_lp, dr_d = 900.0f, dr_sq, dr_ph;
static uint8_t dr_pend;
static float drift(float x, float a, float e)
{
    float tgt;
    dr_walk = fm_clampf(dr_walk + rnd() * 0.004f, -1.0f, 1.0f);
    if (on_grid(&dr_pend, !dr_pend && rnd01() < 0.6f * a * DT))
        dr_walk = rnd();                             /* a jump (at the grid's step) */
    dr_lp += (dr_walk - dr_lp) * 0.0003f;
    dr_ph = wrap(dr_ph + 7.0f * DT);
    dr_sq += ((dr_ph < 0.5f ? 1.0f : -1.0f) - dr_sq) * 0.01f;   /* two clocks fight */
    tgt = 900.0f + dr_lp * 750.0f * a + dr_sq * 500.0f * e;
    {   /* how fast the clock may move = how far the pitch bends: a few cents in the knob's lower half */
        float h = a > 0.5f ? a - 0.5f : 0.0f, lim = 0.003f + 0.6f * h * h + 0.25f * e;
        dr_d += fm_clampf(tgt - dr_d, -lim, lim);
    }
    dr_buf[dr_w] = cell(x);
    x = ring_read(dr_buf, DRIFT_LEN - 1u, dr_w, dr_d);
    dr_w = (dr_w + 1u) & (DRIFT_LEN - 1u);
    return x;
}

/* ---------------------------------------------------------------- PACKET LOSS (tempo) */
static int16_t *pk_buf;
static uint32_t pk_w, pk_pos, pk_len = 1024u, pk_cap;
static uint8_t pk_act;                               /* 0 sent, 1 dropped, 2 the last one sent again */
static float packet(float x, float a, float e)
{
    float y, g;
    uint32_t fade;
    if (tickb || ++pk_pos >= pk_len) {               /* a new packet, on the tempo: what becomes of it */
        float r = rnd01(), pd = 0.4f * a + 0.45f * e, pr = 0.2f * a + 0.3f * e;
        uint32_t step = fit(bstep_beats() * spb, PKT_LEN / 2u);
        pk_len = step >> lrand_fx(2u);               /* the step or half of it */
        pk_pos = 0u;
        pk_cap = (pk_w - pk_len) & (PKT_LEN - 1u);
        pk_act = r < pd ? 1u : r < pd + pr ? 2u : 0u;
        if (pk_act == 1u)
            events |= FXE_PACKET;
    }
    pk_buf[pk_w] = cell(x);
    pk_w = (pk_w + 1u) & (PKT_LEN - 1u);
    if (!pk_act)
        return x;
    y = pk_act == 1u ? 0.0f : (float)pk_buf[(pk_cap + pk_pos) & (PKT_LEN - 1u)] * (1.0f / 16384.0f);
    fade = pk_pos < pk_len - pk_pos ? pk_pos : pk_len - pk_pos;   /* 1.5 ms in and out: clicks, not cracks */
    g = fade < 64u ? (float)fade * (1.0f / 64.0f) : 1.0f;
    return x + (y - x) * g;
}

/* ---------------------------------------------------------------- BUFFER UNDERRUN (tempo) */
static int16_t *un_buf;
static uint32_t un_w, un_start, un_len, un_pos, un_left;
static uint8_t un_stuck;
static float underrun(float x, float a, float e)
{
    float y;
    if (!un_stuck && tickb && (rnd01() < 0.06f + 0.5f * a || e > 0.05f)) {
        un_stuck = 1u;                               /* stuck on the tempo's step: the last step, then halves */
        un_len = fit(bstep_beats() * spb, UND_LEN);
        un_start = (un_w - un_len) & (UND_LEN - 1u);
        un_pos = 0u;
        un_left = (uint32_t)((float)(1u + lrand_fx(2u)) * spb);
        events |= FXE_UNDERRUN;
    }
    if (!un_stuck) {
        un_buf[un_w] = cell(x);
        un_w = (un_w + 1u) & (UND_LEN - 1u);
        return x;
    }
    y = (float)un_buf[(un_start + un_pos) & (UND_LEN - 1u)] * (1.0f / 16384.0f);
    if (un_pos < 16u)
        y *= (float)un_pos * (1.0f / 16.0f);
    if (++un_pos >= un_len) {                        /* again, half as long: the roll, towards a buzz */
        un_pos = 0u;
        if (un_len > 64u) {
            un_len >>= 1;
            if (un_len < 1400u) {                    /* a buzz now: on the key's root */
                float f = root_near(YK_FS / (float)un_len);
                un_len = (uint32_t)(YK_FS / f + 0.5f);
                if (un_len < 64u)
                    un_len = (uint32_t)(YK_FS / (f * 0.5f) + 0.5f);
            }
        }
    }
    if (un_left)
        un_left--;
    if (!un_left && e < 0.05f && tickb)              /* (it lets go on the tempo too) */
        un_stuck = 0u;
    return y;
}

/* ---------------------------------------------------------------- VOCODER GHOST */
static const float VOWEL[5][3] = {{800.0f, 1150.0f, 2900.0f}, {400.0f, 1600.0f, 2700.0f}, {350.0f, 2300.0f, 3000.0f},
                                  {450.0f, 800.0f, 2830.0f}, {325.0f, 700.0f, 2530.0f}};
static float gh_lo[3], gh_bp[3], gh_pos, gh_tgt, gh_f[3] = {800.0f, 1150.0f, 2900.0f};
static uint32_t gh_hold;
static uint8_t gh_pend;
static float ghost(float x, float a, float e)
{
    float out = 0.0f, q = 0.12f - 0.08f * e;
    int k, v0, v1;
    if (gh_hold)
        gh_hold--;
    if (on_grid(&gh_pend, !gh_hold && !gh_pend)) {  /* the next vowel, sooner the higher the knob */
        gh_tgt = 4.0f * rnd01();
        gh_hold = (uint32_t)((0.5f - 0.42f * a - 0.06f * e) * (0.4f + rnd01()) * YK_FS);
    }
    gh_pos += (gh_tgt - gh_pos) * (0.0004f + 0.003f * a + 0.004f * e);
    v0 = (int)gh_pos;
    v1 = v0 < 4 ? v0 + 1 : 4;
    for (k = 0; k < 3; k++) {                        /* a Chamberlin state-variable band-pass each */
        float fq = VOWEL[v0][k] + (VOWEL[v1][k] - VOWEL[v0][k]) * (gh_pos - (float)v0), f, hp;
        gh_f[k] += (fq - gh_f[k]) * 0.01f;
        f = 2.0f * fm_sin_turns(gh_f[k] * (0.5f * DT));
        gh_lo[k] = fm_flush(gh_lo[k] + f * gh_bp[k]);
        hp = x - gh_lo[k] - q * gh_bp[k];
        gh_bp[k] = fm_flush(fm_clampf(gh_bp[k] + f * hp, -4.0f, 4.0f));
        out += gh_bp[k] * (k == 0 ? 1.0f : k == 1 ? 0.7f : 0.4f);
    }
    out *= 0.3f;
    return x * (0.5f - 0.4f * a - 0.1f * e) + out * (0.8f + 0.5f * a);
}

/* ---------------------------------------------------------------- GLITCH SCHEDULER (tempo) */
static int16_t *gl_buf;
static uint32_t gl_w, gl_cap, gl_pos, gl_len = 4096u;
static uint8_t gl_mode;                              /* 0 pass, 1 repeat, 2 reverse, 3 double speed, 4 cut */
static float glitch(float x, float a, float e)
{
    float y;
    uint32_t edge;
    if (tickb || ++gl_pos >= gl_len) {               /* a slice begins, on the tempo: what it does */
        float p = 0.15f + 0.7f * a + e;
        gl_pos = 0u;
        gl_len = fit(bstep_beats() * spb * (e > 0.0f ? 0.5f : 1.0f), GL_LEN / 2u);
        gl_cap = (gl_w - gl_len) & (GL_LEN - 1u);
        gl_mode = rnd01() < p ? (uint8_t)(1u + lrand_fx(4u)) : 0u;
    }
    gl_buf[gl_w] = cell(x);
    gl_w = (gl_w + 1u) & (GL_LEN - 1u);
    switch (gl_mode) {
    case 1: y = (float)gl_buf[(gl_cap + gl_pos) & (GL_LEN - 1u)]; break;
    case 2: y = (float)gl_buf[(gl_cap + gl_len - 1u - gl_pos) & (GL_LEN - 1u)]; break;
    case 3: y = (float)gl_buf[(gl_cap + (2u * gl_pos) % gl_len) & (GL_LEN - 1u)]; break;
    case 4: y = 0.0f; break;
    default: return x;
    }
    y *= 1.0f / 16384.0f;
    edge = gl_pos < gl_len - gl_pos ? gl_pos : gl_len - gl_pos;
    return edge < 48u ? x + (y - x) * (float)edge * (1.0f / 48.0f) : y;
}

/* ---------------------------------------------------------------- RESONATOR ROOM */
static int16_t *rs_buf[3];
static uint32_t rs_w;
static float rs_d[3] = {400.0f, 280.0f, 230.0f}, rs_lp[3], rs_knock;
static uint8_t rs_pend;
static float reson(float x, float a, float e)
{
    static const float RATIO[3] = {1.0f, 1.5f, 2.0f};   /* root, fifth, octave: the cabinet rings in key */
    float out = 0.0f, in;
    int k;
    if (on_grid(&rs_pend, e > 0.0f && !rs_pend && rs_knock < 0.001f && rnd01() < 6.0f * DT))
        rs_knock = 0.8f * fm_maxf(e, 0.3f);          /* a knock on the cabinet */
    in = x * 0.25f + rs_knock * rnd();
    rs_knock *= 0.995f;
    rs_knock = fm_flush(rs_knock);
    for (k = 0; k < 3; k++) {
        float tgt = YK_FS / (res_f * RATIO[k]), y;
        rs_d[k] += (tgt - rs_d[k]) * 0.0005f;
        y = ring_read(rs_buf[k], RES_LEN - 1u, rs_w, rs_d[k]);
        rs_lp[k] = fm_flush(rs_lp[k] + (y - rs_lp[k]) * 0.5f);
        rs_buf[k][rs_w] = cell(fm_tanhf(in + rs_lp[k] * (0.86f + 0.1f * e)));
        out += y;
    }
    rs_w = (rs_w + 1u) & (RES_LEN - 1u);
    return x * 0.6f + out * (0.4f + 0.3f * a);
}

/* ---------------------------------------------------------------- DOPPLER PASS (tempo) */
static int16_t *dp_buf;
static uint32_t dp_w;
static float dp_d = 64.0f, dp_lp;
static float doppler(float x, float a, float e)
{
    static const float BEATS[4] = {16.0f, 8.0f, 4.0f, 2.0f};   /* a pass every 4, 2, 1, 1/2 bars */
    float period = e > 0.0f ? 0.5f : BEATS[(int)(a * 3.99f)], ph, xpos, dist, tgt, y, g;
    ph = beat_pos / period;
    ph -= fm_floorf(ph);
    xpos = (ph - 0.5f) * 40.0f;                      /* metres along its way, closest at the middle */
    dist = fm_sqrtf(4.0f + xpos * xpos);
    /* the knob: it passes as loudness and brightness, in tune; the edge: the pitch bends with the speed too */
    tgt = 64.0f + (dist - 2.0f) * (YK_FS / 343.0f) * e;
    if (tgt > (float)(DOP_LEN - 8u))
        tgt = (float)(DOP_LEN - 8u);
    dp_d += fm_clampf(tgt - dp_d, -0.4f, 0.4f);
    dp_buf[dp_w] = cell(x);
    y = ring_read(dp_buf, DOP_LEN - 1u, dp_w, dp_d);
    dp_w = (dp_w + 1u) & (DOP_LEN - 1u);
    dp_lp = fm_flush(dp_lp + (y - dp_lp) * (0.04f + 0.96f / (1.0f + dist * 0.4f)));   /* far: darker */
    g = 7.0f / (1.0f + dist);
    return dp_lp * fm_minf(g, 1.3f);
}

/* ---------------------------------------------------------------- BIT ROT (in the delay's memory) */
static int16_t *rot_buf;
static uint32_t rot_len;
static float rot_acc;
static float bitrot(float x, float a, float e)
{
    rot_acc += a * a * a * 0.6f + e * 3.0f;          /* flips a sample (the knob's lower half: rarely, low bits) */
    while (rot_acc >= 1.0f && rot_buf) {
        uint32_t i = lrand_fx(rot_len), b = e > 0.5f ? 8u + lrand_fx(7u) : lrand_fx(3u + (uint32_t)(8.0f * a));
        rot_buf[i] = (int16_t)(rot_buf[i] ^ (int16_t)(1u << b));
        rot_acc -= 1.0f;
    }
    return x;                                        /* (heard in the echoes, not here) */
}

/* ---------------------------------------------------------------- the second voice (MARKOV ECHO, MIMIC) */
typedef struct {
    float ph, f, ftgt, env, lp;
    uint8_t crush;
} gv_t;
static float gv_run(gv_t *v)
{
    float s;
    if (v->env < 0.0005f)
        return 0.0f;
    v->f += (v->ftgt - v->f) * 0.01f;
    v->ph = wrap(v->ph + v->f * DT);
    s = 4.0f * fm_fabsf(v->ph - 0.5f) - 1.0f;        /* triangle */
    s += 0.3f * (v->ph < 0.5f ? 1.0f : -1.0f);
    if (v->crush)
        s = fm_floorf(s * 3.0f + 0.5f) * (1.0f / 3.0f);
    v->lp = fm_flush(v->lp + (s - v->lp) * 0.2f);
    v->env = fm_flush(v->env * 0.99985f);
    return v->lp * v->env;
}
static void gv_play(gv_t *v, int note, float level)
{
    v->ftgt = 440.0f * fm_exp2f(((float)note - 69.0f) * (1.0f / 12.0f));
    if (v->env < 0.01f)
        v->f = v->ftgt;
    v->env = level;
}

/* the notes played: what came after what */
#define HIST 32u
static uint8_t hist[HIST];
static uint32_t hist_n;
static int markov_next(int note)
{
    uint32_t i, n = hist_n < HIST ? hist_n : HIST, c = 0;
    uint8_t cand[HIST];
    for (i = 0; i + 1u < n; i++) {
        uint32_t a = (hist_n - n + i) % HIST, b = (a + 1u) % HIST;
        if (hist[a] == note)
            cand[c++] = hist[b];
    }
    if (!c)
        return note + (int)lrand_fx(2u) * 12 - 12 * (lrand_fx(3u) == 0u);   /* never heard: an octave */
    return cand[lrand_fx(c)];
}

/* ---------------------------------------------------------------- MARKOV ECHO (tempo) */
static gv_t mk_v;
static int mk_note = -1;
static uint32_t mk_left, mk_ticks;
static float markov(float x, float a, float e)
{
    if (tickb && mk_note >= 0 && (mk_left || e > 0.0f)) {
        uint32_t every = e > 0.0f ? 1u : a < 0.5f ? 2u : 1u;   /* an answer every step or every other */
        if (++mk_ticks >= every) {
            mk_ticks = 0u;
            mk_note = fx_snap(markov_next(mk_note));
            gv_play(&mk_v, mk_note, 0.25f + 0.15f * a);
            if (mk_left)
                mk_left--;
        }
    }
    return x + gv_run(&mk_v);
}

/* ---------------------------------------------------------------- MIMIC */
#define MM_N 24u
static uint8_t mm_note[MM_N];
static uint32_t mm_t[MM_N], mm_n, mm_clock, mm_last, mm_i, mm_next;
static uint8_t mm_playing, mm_pend;
static gv_t mm_v;
static float mm_amt;
static float mimic(float x, float a, float e)
{
    mm_amt = a;
    mm_clock++;
    if (on_grid(&mm_pend, !mm_playing && !mm_pend && mm_n >= 3u &&
                          (mm_clock - mm_last > (uint32_t)(1.6f * YK_FS) || e > 0.0f))) {
        mm_playing = 1u;                             /* the pause: it answers */
        mm_i = 0u;
        mm_next = mm_clock + (uint32_t)(0.15f * YK_FS);
    }
    if (mm_playing && mm_clock >= mm_next) {
        uint32_t n = mm_n < MM_N ? mm_n : MM_N, k = (mm_n - n + mm_i) % MM_N, gap;
        int note = mm_note[k];
        if (rnd01() < 0.6f * a)                      /* a little wrong */
            note = fx_snap(note + (int)lrand_fx(5u) - 2 + (rnd01() < 0.2f ? 12 : 0));   /* (wrong, in key) */
        mm_v.crush = 1u;
        gv_play(&mm_v, note, 0.35f);
        if (mm_i + 1u < n) {                         /* the next one after the gap it had (give or take) */
            gap = mm_t[(k + 1u) % MM_N] - mm_t[k];
            mm_i++;
        } else {                                     /* the end: again at the edge, else it waits */
            gap = (uint32_t)(0.6f * YK_FS);
            mm_i = 0u;
            mm_playing = e > 0.0f;
            if (!mm_playing) {               /* answered once: it waits for a new phrase */
                mm_last = mm_clock;
                mm_n = 0u;
            }
        }
        gap = (uint32_t)((float)gap * (0.85f + 0.3f * rnd01()));
        mm_next = mm_clock + (gap < 2000u ? 2000u : gap > 88200u ? 88200u : gap);
    }
    return x + gv_run(&mm_v);
}

/* ---------------------------------------------------------------- SHEPARD (tempo) */
static int16_t *sh_buf;
static uint32_t sh_w;
static float sh_p, sh_lp, sh_hpx, sh_hpy, sh_d = 4800.0f;
#define SH_W 2048.0f
static float shepard(float x, float a, float e)
{
    /* each echo a fourth, a fifth or an octave away (left of the middle: down): what stays in key */
    static const float STEP[6] = {-12.0f, -7.0f, -5.0f, 5.0f, 7.0f, 12.0f};
    int si = (int)(a * 5.99f);
    float semis, ratio, pa, pb, ya, yb, y, ga, gb, w;
    if (e > 0.3f)
        si = si < 3 ? 0 : 5;                         /* (the edge: octaves) */
    semis = STEP[si];
    ratio = fm_exp2f(semis * (1.0f / 12.0f));
    sh_d += ((float)fit(0.5f * spb, (uint32_t)(SH_LEN - SH_W - 8.0f)) - sh_d) * 0.0005f;   /* the echo: 1/8 */
    sh_p += ratio - 1.0f;                            /* two read taps slide: the pitch moves by ratio */
    if (sh_p >= SH_W)
        sh_p -= SH_W;
    if (sh_p < 0.0f)
        sh_p += SH_W;
    pa = sh_p;
    pb = sh_p + SH_W * 0.5f;
    if (pb >= SH_W)
        pb -= SH_W;
    ya = ring_read(sh_buf, SH_LEN - 1u, sh_w, sh_d + SH_W - pa);
    yb = ring_read(sh_buf, SH_LEN - 1u, sh_w, sh_d + SH_W - pb);
    ga = fm_sin_turns(pa * (0.5f / SH_W));
    gb = fm_sin_turns(pb * (0.5f / SH_W));
    y = ya * ga + yb * gb;
    /* the loop: band-limited, so the climb fades at both ends and seems endless */
    sh_lp = fm_flush(sh_lp + (y - sh_lp) * 0.35f);
    sh_hpy = fm_flush(0.985f * (sh_hpy + sh_lp - sh_hpx));
    sh_hpx = sh_lp;
    w = fm_tanhf(x + sh_hpy * (0.72f + 0.2f * e));
    sh_buf[sh_w] = cell(w);
    sh_w = (sh_w + 1u) & (SH_LEN - 1u);
    return x + 0.8f * y;
}

/* ---------------------------------------------------------------- the chain */
void fx_init(int16_t *pool)
{
    uint32_t i;
    for (i = 0; i < FX_POOL_CELLS; i++)
        pool[i] = 0;
    bo_buf = pool;
    dr_buf = bo_buf + BROWN_LEN;
    pk_buf = dr_buf + DRIFT_LEN;
    un_buf = pk_buf + PKT_LEN;
    gl_buf = un_buf + UND_LEN;
    dp_buf = gl_buf + GL_LEN;
    sh_buf = dp_buf + DOP_LEN;
    rs_buf[0] = sh_buf + SH_LEN;
    rs_buf[1] = rs_buf[0] + RES_LEN;
    rs_buf[2] = rs_buf[1] + RES_LEN;
    for (i = 0; i < FX_SLOTS; i++)
        sl[i].fx = FX_NONE;
}

void fx_slot(int slot, int f)
{
    if (slot >= 0 && slot < FX_SLOTS)
        sl[slot].fx = (uint8_t)(f >= 0 && f < FX_N ? f : FX_NONE);
}

void fx_set(int slot, int on, float amount, float extreme)
{
    if (slot < 0 || slot >= FX_SLOTS)
        return;
    sl[slot].on = (uint8_t)(on != 0);
    sl[slot].amt = fm_clampf(amount, 0.0f, 1.0f);
    sl[slot].ext = fm_clampf(extreme, 0.0f, 1.0f);
}

static float sl_amt_of(int f)                   /* the amount of the slot that holds an effect */
{
    int s;
    for (s = 0; s < FX_SLOTS; s++)
        if (sl[s].fx == f)
            return sl[s].amt;
    return 0.5f;
}

void fx_tempo(float b, float grid)
{
    bpm = fm_clampf(b, 20.0f, 300.0f);
    spb = YK_FS * 60.0f / bpm;
    if (grid != grid_beats) {
        grid_beats = grid;
        grid_idx = grid > 0.0f ? (uint32_t)(beat_pos / grid) : 0u;
    }
}

float fx_beat(void) { return beat_pos; }

static void steps_now(void)                          /* the step counters where the beat is (no tick from a move) */
{
    grid_idx = grid_beats > 0.0f ? (uint32_t)(beat_pos / grid_beats) : 0u;
    base_idx = (uint32_t)(beat_pos * 4.0f);
}
void fx_beat_sync(int start)
{
    if (start) {
        beat_pos = 0.0f;
    } else {                                         /* towards the nearest whole beat: a quarter of the way */
        float err = fm_floorf(beat_pos + 0.5f) - beat_pos;
        beat_pos += err * 0.25f;
        if (beat_pos < 0.0f)
            beat_pos += 64.0f;
        if (beat_pos >= 64.0f)
            beat_pos -= 64.0f;
    }
    steps_now();
}

void fx_attach_delay(int16_t *cells, uint32_t n)
{
    rot_buf = cells;
    rot_len = n;
}

void fx_note(int note, int vel)
{
    if (vel <= 0)
        return;
    if (rnd01() < 0.7f)
        emi_want = 1u;                               /* (a phone near a cable: a note wakes it, on the next step) */
    hist[hist_n % HIST] = (uint8_t)note;             /* the history, for MARKOV ECHO */
    hist_n++;
    mk_note = note;                                  /* MARKOV ECHO answers this one */
    mk_left = 2u + (uint32_t)(sl_amt_of(FX_MARKOV) * 6.0f);
    mk_ticks = 0u;
    mm_note[mm_n % MM_N] = (uint8_t)note;            /* MIMIC remembers the phrase */
    mm_t[mm_n % MM_N] = mm_clock;
    mm_n++;
    mm_last = mm_clock;
    if (mm_playing) {                                /* (playing again stops its answer) */
        mm_playing = 0u;
        mm_n = 1u;
        mm_note[0] = (uint8_t)note;
        mm_t[0] = mm_clock;
    }
}

void fx_panic(void)
{
    uint32_t i;
    un_stuck = 0u;
    emi_left = 0u;
    bo_tgt = bo_sag = 0.0f;
    gl_mode = 0u;
    mk_left = 0u;
    mk_v.env = mm_v.env = 0.0f;
    mm_playing = 0u;
    mm_n = 0u;
    rs_knock = 0.0f;
    for (i = 0; i < SH_LEN; i++)
        sh_buf[i] = 0;
    for (i = 0; i < RES_LEN; i++)
        rs_buf[0][i] = rs_buf[1][i] = rs_buf[2][i] = 0;
}

float fx_activity(int slot) { return slot >= 0 && slot < FX_SLOTS ? sl[slot].act : 0.0f; }

uint32_t fx_events(void)
{
    uint32_t e = events;
    events = 0u;
    return e;
}

static float run(int f, float x, float a, float e)
{
    switch (f) {
    case FX_HUM: return hum(x, a, e);
    case FX_WHINE: return whine(x, a, e);
    case FX_BROWNOUT: return brownout(x, a, e);
    case FX_FAN: return fan(x, a, e);
    case FX_EMI: return emi(x, a, e);
    case FX_DRIFT: return drift(x, a, e);
    case FX_PACKET: return packet(x, a, e);
    case FX_UNDERRUN: return underrun(x, a, e);
    case FX_GHOST: return ghost(x, a, e);
    case FX_GLITCH: return glitch(x, a, e);
    case FX_RESON: return reson(x, a, e);
    case FX_DOPPLER: return doppler(x, a, e);
    case FX_BITROT: return bitrot(x, a, e);
    case FX_MARKOV: return markov(x, a, e);
    case FX_MIMIC: return mimic(x, a, e);
    case FX_SHEPARD: return shepard(x, a, e);
    default: return x;
    }
}

void fx_render(float *buf, uint32_t n)
{
    uint32_t i;
    int s;
    hum_f = root_near(55.0f);
    emi_f = root_near(217.0f);
    res_f = root_near(60.0f + 200.0f * (1.0f - sl_amt_of(FX_RESON)));
    for (i = 0; i < n; i++) {
        float x = fm_flush(buf[i]), bps = bpm * (1.0f / 60.0f) * DT;   /* beats a sample */
        int any = 0;
        beat_pos += bps;
        if (beat_pos >= 64.0f)
            beat_pos -= 64.0f;
        {   /* the steps from the beat itself, so they stay on the beat whatever changes */
            uint32_t gi = grid_beats > 0.0f ? (uint32_t)(beat_pos / grid_beats) : 0u, bi = (uint32_t)(beat_pos * 4.0f);
            tick = (uint8_t)(grid_beats > 0.0f && gi != grid_idx);
            tickb = grid_beats > 0.0f ? tick : (uint8_t)(bi != base_idx);
            grid_idx = gi;
            base_idx = bi;
        }
        env = fm_flush(env + (fm_fabsf(x) - env) * (fm_fabsf(x) > env ? 0.01f : 0.0003f));
        for (s = 0; s < FX_SLOTS; s++) {
            float y, tm;
            if (sl[s].fx == FX_NONE || !fx_ready(sl[s].fx))
                continue;
            tm = sl[s].on || sl[s].ext > 0.0f ? 1.0f : 0.0f;   /* (the lower pad works with the slot off too) */
            sl[s].mix += (tm - sl[s].mix) * 0.003f;
            if (sl[s].mix < 0.0005f && tm == 0.0f) {
                sl[s].mix = 0.0f;
                continue;
            }
            sl[s].s_amt += (sl[s].amt - sl[s].s_amt) * 0.003f;
            sl[s].s_ext += (sl[s].ext - sl[s].s_ext) * 0.01f;
            if (sl[s].ext == 0.0f && sl[s].s_ext < 0.002f)
                sl[s].s_ext = 0.0f;                  /* (let go: the edge ends, not almost) */
            any = 1;
            y = run(sl[s].fx, x, sl[s].s_amt, sl[s].s_ext);
            y = fm_flush(x + sl[s].mix * (y - x));
            sl[s].act = fm_flush(sl[s].act + (fm_minf(fm_fabsf(y - x) * 6.0f, 1.0f) - sl[s].act) * 0.001f);
            x = y;
        }
        buf[i] = any ? fm_flush(fm_tanhf(x)) : x;   /* (a soft limit with effects on; none on: the voice as it is) */
    }
}
