/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI's machine effects (fx.h). Each effect is a small machine fault, made from nothing but arithmetic:
 *   GROUND HUM     50 Hz mains and its harmonics ripple the signal and buzz under it (louder as it plays)
 *   COIL WHINE     a thin high tone that climbs with the load (the signal's level), as a GPU's coils sing
 *   BROWNOUT       the voltage sags now and then: the level, the brightness and the speed (pitch) drop, recover
 *   FAN SHEAR      the sound chopped by fan blades; the fan spins up and down slowly, at the edge to a buzz
 *   EMI BLEED      a phone's GSM bursts ("dit-didit") wake with a note and sometimes by themselves
 *   CLOCK DRIFT    the sample clock wanders: a slow random walk of the speed, sometimes a jump
 *   PACKET LOSS    the sound cut into 10-40 ms packets, some dropped, some sent twice
 *   BUFFER UNDERRUN  now and then the last moment repeats, shorter each time, until it buzzes */
#include "fx.h"
#include "yk.h"
#include "fastmath.h"

#define DT (1.0f / YK_FS)

const char *const FX_NAME[FX_N] = {"GROUND HUM", "COIL WHINE", "BROWNOUT", "FAN SHEAR", "EMI BLEED", "CLOCK DRIFT",
                                   "PACKET LOSS", "BUF UNDERRUN", "VOCODER GHOST", "GLITCH SCHED", "RESONATOR",
                                   "DOPPLER PASS", "BIT ROT", "MARKOV ECHO", "MIMIC", "SHEPARD"};
const char *const FX_SHORT[FX_N] = {"HUM", "WHINE", "BROWN", "FAN", "EMI", "DRIFT", "PACKET", "UNDERRUN", "GHOST",
                                    "GLITCH", "RESON", "DOPPLER", "BITROT", "MARKOV", "MIMIC", "SHEPARD"};
const char *const FX_KNOB[FX_N] = {"LEVEL", "LOAD", "SAGS", "RPM", "BURSTS", "WANDER", "LOSS", "HICCUPS", "-", "-",
                                   "-", "-", "-", "-", "-", "-"};
const uint32_t FX_RGB[FX_N] = {0xFF7000u, 0xFFFFFFu, 0xC01000u, 0x60D0FFu, 0xFFE000u, 0x00FF90u, 0xFF00A0u,
                               0xFF2020u, 0x8060FFu, 0xFF60FFu, 0xC0A040u, 0x00A0FFu, 0x80FF00u, 0x40FFFFu,
                               0xFFA0A0u, 0xA0A0FFu};
int fx_ready(int fx) { return fx >= 0 && fx <= FX_UNDERRUN; }   /* (FX B: the next version) */

/* buffers in the pool */
#define BROWN_LEN 2048u
#define DRIFT_LEN 4096u
#define PKT_LEN 8192u
#define UND_LEN 16384u

static struct {
    uint8_t fx;                          /* the effect held */
    uint8_t on;
    float amt, ext;                      /* the targets */
    float s_amt, s_ext, mix;             /* smoothed */
    float act;
} sl[FX_SLOTS];

static uint32_t seed = 0x9E3779B9u, events;
static float env;                        /* the chain's input level, followed */

static inline float rnd(void)            /* -1..1 */
{
    seed = seed * 1664525u + 1013904223u;
    return (float)(int32_t)seed * (1.0f / 2147483648.0f);
}
static inline float rnd01(void) { return 0.5f + 0.5f * rnd(); }
static inline float sinT(float t) { return fm_sin_turns(t); }
static inline float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }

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
    float p = hum_ph = wrap(hum_ph + 50.0f * DT), buzz, lvl;
    buzz = sinT(p) + 0.5f * sinT(2.0f * p) + 0.33f * sinT(3.0f * p) + 0.25f * sinT(4.0f * p) + 0.2f * sinT(5.0f * p);
    lvl = (0.03f + 0.12f * a + 0.3f * e) * (0.3f + 0.7f * fm_minf(env * 3.0f, 1.0f));
    x *= 1.0f - 0.55f * a * (0.5f + 0.5f * sinT(p));
    x += lvl * 0.35f * buzz;
    return e > 0.0f ? fm_tanhf(x * (1.0f + 3.0f * e)) : x;
}

/* ---------------------------------------------------------------- COIL WHINE */
static float wh_ph, wh_f = 6000.0f, wh_j;
static float whine(float x, float a, float e)
{
    float tgt = 4500.0f + 7000.0f * fm_minf(env * 2.5f, 1.0f) * (0.3f + 0.7f * a) + 4000.0f * e, s, amp;
    wh_f += (tgt - wh_f) * 0.0004f;                 /* (it glides: coils sing slowly) */
    wh_j += (rnd() - wh_j) * 0.002f;
    wh_ph = wrap(wh_ph + wh_f * (1.0f + 0.012f * wh_j) * DT);
    s = sinT(wh_ph) + 0.25f * sinT(3.0f * wh_ph);
    amp = (0.03f + 0.1f * a) * fm_minf(env * 4.0f, 1.0f) + 0.15f * e;
    return x + amp * 0.5f * s;
}

/* ---------------------------------------------------------------- BROWNOUT */
static int16_t *bo_buf;
static uint32_t bo_w;
static float bo_sag, bo_tgt, bo_lp, bo_d = 40.0f;
static uint32_t bo_hold;
static float brownout(float x, float a, float e)
{
    float s, cut, k, y, dtg;
    if (bo_hold)
        bo_hold--;
    else if (bo_tgt > 0.0f)
        bo_tgt = 0.0f;                               /* the sag over: recover */
    if (!bo_hold && rnd01() < (0.15f + 1.6f * a) * DT) {   /* a sag, now and then */
        bo_tgt = 0.35f + 0.65f * rnd01() * (0.4f + 0.6f * a);
        bo_hold = (uint32_t)((0.12f + 0.5f * rnd01()) * YK_FS);
        events |= FXE_SAG;
    }
    s = fm_maxf(bo_tgt, e);
    bo_sag += (s - bo_sag) * (s > bo_sag ? 0.00012f : 0.00005f);   /* down in ~200 ms, up in ~450 */
    s = bo_sag;
    /* the speed: the read distance grows while it sags (slower: lower), shrinks back as it recovers */
    dtg = 40.0f + s * 1500.0f;
    bo_d += fm_clampf(dtg - bo_d, -0.35f, 0.35f);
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

/* ---------------------------------------------------------------- FAN SHEAR */
static float fan_ph, fan_rot = 0.5f, fan_lp;
static float fan(float x, float a, float e)
{
    float tgt = 0.3f + a * a * 24.0f + e * 160.0f, w, sh, depth, n;
    fan_rot += (tgt - fan_rot) * (tgt > fan_rot ? 0.000015f : 0.00001f);   /* spins up and down over seconds */
    fan_ph = wrap(fan_ph + 5.0f * fan_rot * DT);     /* five blades */
    w = 0.5f + 0.5f * sinT(fan_ph);
    sh = w * w;
    sh *= sh;                                        /* (a blade passing: short) */
    depth = fm_minf(0.45f + 0.45f * a + 0.5f * e, 0.97f);
    n = rnd();
    fan_lp += (n - fan_lp) * 0.08f;
    return x * (1.0f - depth * sh) + fan_lp * sh * (0.02f + 0.06f * a);
}

/* ---------------------------------------------------------------- EMI BLEED */
static float emi_ph, emi_g, emi_hp_x, emi_hp_y;
static uint32_t emi_left, emi_seg;
static uint8_t emi_gate;
static void emi_burst(float seconds)
{
    emi_left = (uint32_t)(seconds * YK_FS);
    emi_seg = 0u;
    events |= FXE_EMI;
}
static float emi(float x, float a, float e)
{
    float sq, b;
    if (!emi_left && rnd01() < (0.02f + 0.35f * a) * DT)
        emi_burst(0.4f + 0.8f * rnd01());
    if (e > 0.0f && !emi_left)
        emi_burst(0.5f);
    if (emi_left) {
        emi_left--;
        if (!emi_seg) {                              /* dit, didit: on and off in uneven steps */
            emi_gate ^= 1u;
            emi_seg = (uint32_t)((emi_gate ? 0.015f + 0.08f * rnd01() : 0.01f + 0.06f * rnd01()) * YK_FS);
        }
        emi_seg--;
    } else {
        emi_gate = 0u;
    }
    emi_g = fm_flush(emi_g + ((float)emi_gate - emi_g) * 0.05f);
    emi_ph = wrap(emi_ph + 217.0f * DT);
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
static float drift(float x, float a, float e)
{
    float tgt;
    dr_walk = fm_clampf(dr_walk + rnd() * 0.004f, -1.0f, 1.0f);
    if (rnd01() < 0.6f * a * DT)
        dr_walk = rnd();                             /* a jump */
    dr_lp += (dr_walk - dr_lp) * 0.0003f;
    dr_ph = wrap(dr_ph + 7.0f * DT);
    dr_sq += ((dr_ph < 0.5f ? 1.0f : -1.0f) - dr_sq) * 0.01f;   /* two clocks fight */
    tgt = 900.0f + dr_lp * 750.0f * a + dr_sq * 500.0f * e;
    dr_d += fm_clampf(tgt - dr_d, -0.25f, 0.25f);
    dr_buf[dr_w] = cell(x);
    x = ring_read(dr_buf, DRIFT_LEN - 1u, dr_w, dr_d);
    dr_w = (dr_w + 1u) & (DRIFT_LEN - 1u);
    return x;
}

/* ---------------------------------------------------------------- PACKET LOSS */
static int16_t *pk_buf;
static uint32_t pk_w, pk_pos, pk_len = 882u;
static uint8_t pk_act;                               /* 0 play, 1 drop, 2 send again */
#define PK_LAT 1800.0f
static float packet(float x, float a, float e)
{
    float y, g;
    uint32_t fade;
    if (++pk_pos >= pk_len) {                        /* a new packet: what becomes of it */
        float r = rnd01(), pd = 0.45f * a + 0.45f * e, pr = 0.2f * a + 0.3f * e;
        pk_pos = 0u;
        pk_len = 441u + (uint32_t)(rnd01() * 1323.0f);
        pk_act = r < pd ? 1u : r < pd + pr ? 2u : 0u;
        if (pk_act == 1u)
            events |= FXE_PACKET;
    }
    pk_buf[pk_w] = cell(x);
    y = pk_act == 1u ? 0.0f : ring_read(pk_buf, PKT_LEN - 1u, pk_w, PK_LAT + (pk_act == 2u ? (float)pk_len : 0.0f));
    pk_w = (pk_w + 1u) & (PKT_LEN - 1u);
    fade = pk_pos < pk_len - pk_pos ? pk_pos : pk_len - pk_pos;   /* 1.5 ms in and out: clicks, not cracks */
    g = fade < 64u ? (float)fade * (1.0f / 64.0f) : 1.0f;
    return pk_act ? y * g : y;
}

/* ---------------------------------------------------------------- BUFFER UNDERRUN */
static int16_t *un_buf;
static uint32_t un_w, un_start, un_len, un_pos, un_left;
static uint8_t un_stuck;
static float underrun(float x, float a, float e)
{
    float y;
    un_buf[un_w] = cell(x);
    if (!un_stuck && (rnd01() < (0.05f + 1.2f * a) * DT || e > 0.05f)) {
        un_stuck = 1u;
        un_len = 2500u + (uint32_t)(rnd01() * 9000.0f);
        un_start = (un_w - un_len) & (UND_LEN - 1u);
        un_pos = 0u;
        un_left = (uint32_t)((0.25f + 0.6f * rnd01()) * YK_FS);
        events |= FXE_UNDERRUN;
    }
    if (un_stuck) {
        y = (float)un_buf[(un_start + un_pos) & (UND_LEN - 1u)] * (1.0f / 16384.0f);
        if (un_pos < 16u)
            y *= (float)un_pos * (1.0f / 16.0f);
        if (++un_pos >= un_len) {                    /* again, shorter: towards a buzz */
            un_pos = 0u;
            un_len = un_len * 3u / 4u;
            if (un_len < 40u)
                un_len = 40u;
            un_start = (un_start + (un_len >> 3)) & (UND_LEN - 1u);
        }
        if (un_left)
            un_left--;
        if (!un_left && e < 0.05f)
            un_stuck = 0u;
    } else {
        y = x;
    }
    un_w = (un_w + 1u) & (UND_LEN - 1u);
    return y;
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

void fx_note(int note, int vel)
{
    (void)note;
    if (vel > 0 && rnd01() < 0.7f)
        emi_burst(0.25f + 0.5f * rnd01());           /* (a phone near a cable: a note wakes it) */
}

void fx_panic(void)
{
    un_stuck = 0u;
    emi_left = 0u;
    bo_tgt = bo_sag = 0.0f;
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
    default: return x;
    }
}

void fx_render(float *buf, uint32_t n)
{
    uint32_t i;
    int s;
    for (i = 0; i < n; i++) {
        float x = fm_flush(buf[i]);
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
            y = run(sl[s].fx, x, sl[s].s_amt, sl[s].s_ext);
            y = fm_flush(x + sl[s].mix * (y - x));
            sl[s].act = fm_flush(sl[s].act + (fm_minf(fm_fabsf(y - x) * 6.0f, 1.0f) - sl[s].act) * 0.001f);
            x = y;
        }
        buf[i] = fm_flush(x);
    }
}
