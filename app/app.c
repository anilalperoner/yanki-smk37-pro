/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI on the M-VAVE SMK-37 Pro: the controls, the screen and the lights around the engine (dsp/yk.c).
 *   keys        mono, the last one pressed plays (let go: back to the one still held), velocity to level and envelope
 *   K1..K8      PITCH, LFO RATE, LFO AMOUNT, CUTOFF, PEAK, DELAY TIME, FEEDBACK, GLIDE (SCALE held: fine steps)
 *   faders      DELAY LEVEL, ENVELOPE, DETUNE, MASTER (dB: bottom silent, then -60 .. 0)
 *   wheels      PITCH bends +-2 semitones; MOD adds to the LFO amount
 *   buttons     OCTAVE- / +, PATCH the wave (SAW, SQUARE, BOTH), CHORD the LFO's shape (TRI / SQUARE), NOTE REPEAT its
 *               target (PITCH / FILTER), SEQ PLAY clears the delay, SCALE fine steps and latches pads, KNOB BANK
 *               teaches the pitch wheel (three presses: at rest, full down, full up; saved)
 *   pads        live effects while held (velocity sets how much), SCALE + pad latches one
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c is in scope. */
#include "fastmath.h"
#include "dsp/yk.h"

#define SET_MAGIC 0x594B4931u            /* "YKI1": the settings record */
typedef struct {
    uint32_t magic;
    int16_t pw_lo, pw_c, pw_hi;          /* the pitch wheel as taught (KNOB BANK x3); 0: not taught */
    int16_t rsv;
} settings_t;
static settings_t set;

/* ------------------------------------------------------------------ the knobs' values --- */
enum { KN_PITCH, KN_LRATE, KN_LAMT, KN_CUT, KN_PEAK, KN_DTIME, KN_FB, KN_GLIDE, NKNOB };
static const char *const KNOB_NAME[NKNOB] = {"PITCH", "LFO RATE", "LFO AMT", "CUTOFF", "PEAK", "D.TIME", "FEEDBK",
                                             "GLIDE"};
static float knob[NKNOB] = {0.0f, 0.45f, 0.0f, 0.62f, 0.35f, 0.45f, 0.40f, 0.0f};   /* PITCH in semitones */
enum { FD_DLVL, FD_ENV, FD_DET, FD_MASTER, NFAD };
static const char *const FAD_NAME[NFAD] = {"D.LEVEL", "ENV", "DETUNE", "MASTER"};
static float fad[NFAD] = {0.35f, 0.35f, 0.0f, 0.0f};
static int16_t master_x10 = -120;        /* MASTER in tenths of a dB, MASTER_OFF silent; until fader 4 is read */
#define MASTER_OFF (-999)

static const char *const WAVE_NAME[YK_NWAVES] = {"SAW", "SQUARE", "SAW+SQR"};

static struct {
    int8_t oct;                          /* -3 .. +3 */
    uint8_t wave, lfo_wave, lfo_to, lfo_sync;
    float bend, mod;
} st = {0, YK_WAVE_SAW, YK_LFO_TRI, YK_TO_PITCH, 0, 0.0f, 0.0f};

/* ------------------------------------------------------------------ the pads --- */
enum { PD_THROW, PD_FREEZE, PD_FBMAX, PD_HALF, PD_DOUBLE, PD_DRYKILL, PD_LFOMAX, PD_CLEAR,
       PD_FDOWN, PD_FUP, PD_PEAKMAX, PD_OCTDN, PD_OCTUP, PD_OCT2, PD_SYNC, PD_GLIDEMAX };
static const char *const PAD_NAME[16] = {"THROW", "FREEZE", "FB MAX", "TIME 1/2", "TIME X2", "DRY KILL", "LFO MAX",
                                         "CLEAR", "FILT DOWN", "FILT UP", "PEAK MAX", "OCT -1", "OCT +1", "OCT +2",
                                         "LFO SYNC", "GLIDE MAX"};
static const uint32_t PAD_RGB[16] = {0x00A0FFu, 0x40E0FFu, 0x2040FFu, 0x00FFC0u, 0x0080A0u, 0x8040FFu, 0xC000FFu,
                                     0xFFFFFFu, 0xFF4000u, 0xFFB000u, 0xFF0030u, 0xFFE000u, 0xFFE000u, 0xFF9000u,
                                     0xC000FFu, 0x40FF40u};
static uint32_t pads_on;                 /* held or latched (the effect is on) */
static uint16_t pads_latched;
static uint8_t pad_vel[16];

/* ------------------------------------------------------------------ the voice --- */
/* the keys and MIDI in push note events; the audio interrupt takes them (the engine is touched there only) */
#define EVQ 32u
static volatile uint32_t evq[EVQ];       /* note | vel << 8 | on << 16 */
static volatile uint32_t ev_w, ev_r;
static volatile uint8_t want_clear, want_panic;
static void ev_push(int note, int vel, int on)
{
    uint32_t w = ev_w;
    if (w - ev_r >= EVQ)
        return;
    evq[w & (EVQ - 1u)] = (uint32_t)(note & 0x7F) | (uint32_t)(vel & 0x7F) << 8 | (uint32_t)(on != 0) << 16;
    ev_w = w + 1u;
}

/* mono, the last pressed wins: the notes held in the order they came (keys and MIDI alike) */
static uint8_t held[16];
static uint32_t nheld;
static volatile int32_t note_now = -1;   /* the note playing (the screen), -1 none */
static void mono_on(int note, int vel)
{
    uint32_t i, j;
    for (i = j = 0; i < nheld; i++)      /* (again: to the top) */
        if (held[i] != note)
            held[j++] = held[i];
    nheld = j;
    if (nheld == sizeof held) {          /* full: the oldest goes */
        for (i = 1; i < nheld; i++)
            held[i - 1u] = held[i];
        nheld--;
    }
    held[nheld++] = (uint8_t)note;
    note_now = note;
    ev_push(note, vel, 1);
}
static void mono_off(int note)
{
    uint32_t i, j;
    int top = nheld ? held[nheld - 1u] : -1;
    for (i = j = 0; i < nheld; i++)
        if (held[i] != note)
            held[j++] = held[i];
    nheld = j;
    if (note != top)
        return;                          /* not the one playing */
    if (nheld) {                         /* back to the one held before: legato, no new envelope */
        note_now = held[nheld - 1u];
        ev_push(held[nheld - 1u], 100, 1);
    } else {
        note_now = -1;
        ev_push(note, 0, 0);
    }
}

static int16_t dly_buf[YK_DLY_LEN] PLAT_POOL;
static float rbuf[APP_BLOCK];
static volatile yk_params_t prm;         /* the UI's, read once a block */
static float gain_now;

static void midi_in(void)                /* audio interrupt: notes from USB play the voice too */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t s = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if ((s & 0xF0u) == 0x90u && d2)
            ev_push((int)d1, (int)d2, 1);
        else if ((s & 0xF0u) == 0x80u || (s & 0xF0u) == 0x90u)
            ev_push((int)d1, 0, 0);
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, done = 0;
    yk_params_t p;
    float g = (float)master_q12 * (8300000.0f / 4096.0f);
    midi_in();
    if (want_panic) {
        want_panic = 0;
        yk_panic();
    }
    if (want_clear) {
        want_clear = 0;
        yk_panic();
    }
    while (ev_r != ev_w) {
        uint32_t e = evq[ev_r & (EVQ - 1u)];
        ev_r++;
        if (e >> 16 & 1u)
            yk_note_on((int)(e & 0x7Fu), (int)(e >> 8 & 0x7Fu));
        else
            yk_note_off();
    }
    memcpy(&p, (const void *)&prm, sizeof p);
    yk_set(&p);
    while (done < n) {
        uint32_t m = n - done > APP_BLOCK ? APP_BLOCK : n - done;
        yk_render(rbuf, m);
        for (i = 0; i < m; i++) {
            int32_t s;
            gain_now += (g - gain_now) * 0.004f;   /* MASTER glides: no click */
            s = (int32_t)(rbuf[i] * gain_now);
            lr[2u * (done + i)] = s;
            lr[2u * (done + i) + 1u] = s;
        }
        done += m;
    }
}

void app_panic(void)
{
    nheld = 0;
    note_now = -1;
    want_panic = 1;
}

/* the UI's values into the engine's parameters (the main loop; the render copies them once a block) */
static void params_apply(void)
{
    yk_params_t p;
    uint32_t on = pads_on;
    memset(&p, 0, sizeof p);
    p.tune = knob[KN_PITCH];
    p.lfo_rate = knob[KN_LRATE];
    p.lfo_amt = fm_minf(knob[KN_LAMT] + st.mod, 1.0f);
    p.cutoff = knob[KN_CUT];
    p.peak = knob[KN_PEAK];
    p.dly_time = knob[KN_DTIME];
    p.dly_fb = knob[KN_FB];
    p.glide = knob[KN_GLIDE];
    p.dly_level = fad[FD_DLVL];
    p.env = fad[FD_ENV];
    p.detune = fad[FD_DET];
    p.bend = st.bend;
    p.wave = st.wave;
    p.lfo_wave = st.lfo_wave;
    p.lfo_to = st.lfo_to;
    p.lfo_sync = (uint8_t)(st.lfo_sync ^ (on >> PD_SYNC & 1u));
    p.throw_on = (uint8_t)(on >> PD_THROW & 1u);
    p.freeze = (uint8_t)(on >> PD_FREEZE & 1u);
    p.fb_max = (uint8_t)(on >> PD_FBMAX & 1u);
    p.dry_kill = (uint8_t)(on >> PD_DRYKILL & 1u);
    p.time_mul = (on >> PD_HALF & 1u) ? 0.5f : (on >> PD_DOUBLE & 1u) ? 2.0f : 1.0f;
    if (on >> PD_LFOMAX & 1u)
        p.lfo_amt = fm_maxf(p.lfo_amt, (float)pad_vel[PD_LFOMAX] * (1.0f / 127.0f));
    if (on >> PD_FDOWN & 1u)
        p.flt_throw -= 4.0f * (float)pad_vel[PD_FDOWN] * (1.0f / 127.0f);
    if (on >> PD_FUP & 1u)
        p.flt_throw += 4.0f * (float)pad_vel[PD_FUP] * (1.0f / 127.0f);
    if (on >> PD_PEAKMAX & 1u)
        p.peak_add = (float)pad_vel[PD_PEAKMAX] * (1.0f / 127.0f);
    p.oct = (float)st.oct;
    if (on >> PD_OCTDN & 1u)
        p.oct -= 1.0f;
    if (on >> PD_OCTUP & 1u)
        p.oct += 1.0f;
    if (on >> PD_OCT2 & 1u)
        p.oct += 2.0f;
    if (on >> PD_GLIDEMAX & 1u)
        p.glide = fm_maxf(p.glide, 0.6f);
    memcpy((void *)&prm, &p, sizeof p);
}

/* ------------------------------------------------------------------ settings --- */
void app_init(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC) {
        memset(&set, 0, sizeof set);
        set.magic = SET_MAGIC;
    }
    plat_smk_wheel_cal(set.pw_lo, set.pw_c, set.pw_hi);   /* (0: not taught, the wheel calibrates itself) */
    yk_init(dly_buf);
    params_apply();
    plat_master_set(0u);                 /* (MASTER comes up with fader 4) */
}

/* ------------------------------------------------------------------ text --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint8_t redraw;
    int8_t last_knob;                    /* lit on the screen a moment after a turn */
    uint32_t knob_t[NKNOB];
    uint32_t keys_lo, keys_hi;
    uint8_t shift;                       /* SCALE held */
    uint8_t cal;                         /* teaching the pitch wheel: its step 1..3, 0 not */
    int16_t cal_c, cal_lo;
} ui = {{{0}}, 0u, 1u, -1, {0}, 0u, 0u, 0u, 0u, 0, 0};

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void tenths_text(int32_t x, char *b)      /* -12.5, 3.0 */
{
    char t[12];
    if (x < 0) {
        *b++ = '-';
        x = -x;
    }
    int_text(x / 10, b);
    t[0] = '.';
    t[1] = (char)('0' + x % 10);
    t[2] = 0;
    text_cat(b, t);
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1200u;
    ui.redraw = 1;
}

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

static void knob_text(int k, char *t)    /* the value as the screen shows it */
{
    if (k == KN_PITCH) {
        int32_t c = (int32_t)(knob[k] * 10.0f + (knob[k] < 0.0f ? -0.5f : 0.5f));
        t[0] = 0;
        if (c > 0)
            text_cat(t, "+");
        tenths_text(c, t + (c > 0));
        return;
    }
    int_text((int32_t)(knob[k] * 100.0f + 0.5f), t);
}

static void master_text(char *t)
{
    t[0] = 0;
    if (master_x10 <= MASTER_OFF) {
        text_cat(t, "-INF");
        return;
    }
    tenths_text(master_x10, t);
}

/* ------------------------------------------------------------------ input --- */
static uint32_t knob_t_last[NKNOB];
static void knobs(uint32_t now)
{
    int k;
    for (k = 0; k < NKNOB; k++) {
        int32_t d = plat_smk_enc(k);
        char t[16];
        if (!d)
            continue;
        if (k == KN_PITCH) {             /* semitones; SCALE held: cents (0.1 semitone) */
            float step = ui.shift ? 0.1f : 1.0f;
            knob[k] = fm_clampf(knob[k] + (float)d * step, -24.0f, 24.0f);
            if (!ui.shift)               /* (whole semitones when turned plainly) */
                knob[k] = fm_floorf(knob[k] + 0.5f);
        } else {                         /* 1 % a detent, 4 % turned quickly, 0.2 % with SCALE */
            float step = ui.shift ? 0.002f : now - knob_t_last[k] < 40u ? 0.04f : 0.01f;
            knob[k] = fm_clampf(knob[k] + (float)d * step, 0.0f, 1.0f);
        }
        knob_t_last[k] = now;
        ui.knob_t[k] = now;
        ui.last_knob = (int8_t)k;
        knob_text(k, t);
        app_say(KNOB_NAME[k], t);
    }
}

static int16_t fad_raw[NFAD] = {-2, -2, -2, -2};   /* the last reading acted on (-2: none yet) */
static void faders(void)
{
    int f;
    for (f = 0; f < NFAD; f++) {
        int v = plat_smk_fader(f);
        if (v < 0 || v == fad_raw[f])
            continue;
        fad_raw[f] = (int16_t)v;
        fad[f] = (float)v * (1.0f / 127.0f);
        if (f == FD_MASTER) {            /* the bottom: silent; then -60 .. 0 dB */
            uint32_t q;
            char t[16];
            master_x10 = v == 0 ? (int16_t)MASTER_OFF : (int16_t)(-600 + (v - 1) * 600 / 126);
            q = master_x10 <= MASTER_OFF ? 0u : (uint32_t)(fm_db2lin((float)master_x10 * 0.1f) * 4096.0f + 0.5f);
            plat_master_set(q > 4096u ? 4096u : q);
            master_text(t);
            text_cat(t, " dB");
            app_say("MASTER", t);
        }
        ui.redraw = 1;
    }
}

static void wheels(void)
{
    float b = (float)plat_smk_bend() * (2.0f / 8192.0f), m = (float)plat_smk_mod() * (1.0f / 127.0f);
    if (b != st.bend || m != st.mod) {
        st.bend = b;
        st.mod = m;
        ui.redraw = 1;
    }
}

static void keys(void)
{
    uint32_t lo, hi, elo, ehi, k;
    plat_smk_key_edges(&elo, &ehi);
    plat_smk_keys(&lo, &hi);
    for (k = 0; k < PLAT_SMK_NKEYS; k++) {
        uint32_t now_held = k < 32u ? lo >> k & 1u : hi >> (k - 32u) & 1u;
        uint32_t was = k < 32u ? ui.keys_lo >> k & 1u : ui.keys_hi >> (k - 32u) & 1u;
        uint32_t hit = k < 32u ? elo >> k & 1u : ehi >> (k - 32u) & 1u;
        int note = 48 + (int)k + 12 * st.oct;
        if (note < 0 || note > 127)
            continue;
        if (hit || (now_held && !was)) {
            int vel = plat_key_vel((int)k);
            mono_on(note, vel);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | (uint32_t)vel << 24, TO_USB);
            ui.redraw = 1;
        }
        if (!now_held && (was || hit)) {
            mono_off(note);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
            ui.redraw = 1;
        }
    }
    ui.keys_lo = lo;
    ui.keys_hi = hi;
}

static void all_notes_off(void)          /* (an octave change: a key held would not find its note) */
{
    uint32_t i;
    for (i = 0; i < nheld; i++)
        plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)held[i] << 16, TO_USB);
    nheld = 0;
    note_now = -1;
    ev_push(0, 0, 0);
    ui.keys_lo = ui.keys_hi = 0u;        /* (keys still held play again in the new octave) */
}

static void buttons(void)
{
    uint32_t rel, e = plat_smk_button_edges(&rel), b = plat_smk_buttons();
    char t[8];
    ui.shift = (uint8_t)(b >> PLAT_SMK_SCALE & 1u);
    if (e >> PLAT_SMK_OCT_DOWN & 1u || e >> PLAT_SMK_OCT_UP & 1u) {
        int o = clamp(st.oct + ((e >> PLAT_SMK_OCT_UP & 1u) ? 1 : -1), -3, 3);
        if (o != st.oct) {
            st.oct = (int8_t)o;
            all_notes_off();
        }
        t[0] = o < 0 ? '-' : '+';
        t[1] = (char)('0' + (o < 0 ? -o : o));
        t[2] = 0;
        app_say("OCTAVE", t);
    }
    if (e >> PLAT_SMK_PATCH & 1u) {
        st.wave = (uint8_t)((st.wave + 1u) % YK_NWAVES);
        app_say("WAVE", WAVE_NAME[st.wave]);
    }
    if (e >> PLAT_SMK_CHORD & 1u) {
        st.lfo_wave ^= 1u;
        app_say("LFO", st.lfo_wave ? "SQUARE" : "TRIANGLE");
    }
    if (e >> PLAT_SMK_NOTE_REPEAT & 1u) {
        st.lfo_to ^= 1u;
        app_say("LFO TO", st.lfo_to ? "FILTER" : "PITCH");
    }
    if (e >> PLAT_SMK_PLAY & 1u) {
        want_clear = 1;
        app_say("DELAY", "CLEARED");
    }
    /* KNOB BANK: the pitch wheel taught, three presses (at rest, all the way down, all the way up), then saved */
    if (e >> PLAT_SMK_KNOB_BANK & 1u) {
        int32_t r = plat_smk_wheel_raw();
        if (!ui.cal) {
            ui.cal = 1u;
        } else if (ui.cal == 1u) {
            ui.cal_c = (int16_t)r;
            ui.cal = 2u;
        } else if (ui.cal == 2u) {
            ui.cal_lo = (int16_t)r;
            ui.cal = 3u;
        } else {
            int32_t lo = ui.cal_lo < r ? ui.cal_lo : r, hi = ui.cal_lo < r ? r : ui.cal_lo;
            ui.cal = 0u;
            if (ui.cal_c > lo + 20 && ui.cal_c < hi - 20) {
                set.pw_lo = (int16_t)lo;
                set.pw_c = ui.cal_c;
                set.pw_hi = (int16_t)hi;
                plat_smk_wheel_cal(lo, ui.cal_c, hi);
                app_say("PITCH WHEEL", plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0 ? "TAUGHT, SAVED" :
                                                                                          "SAVE FAILED");
            } else {
                app_say("PITCH WHEEL", "NOT TAUGHT, AGAIN");
            }
        }
    }
    if (ui.cal) {                        /* (the step said every frame) */
        static const char *const STEP[3] = {"LET GO + KNOB BANK", "FULL DOWN + KNOB BANK", "FULL UP + KNOB BANK"};
        app_say("PITCH WHEEL", STEP[ui.cal - 1u]);
    }
    if (e || rel)
        ui.redraw = 1;
}

static void pads(void)
{
    uint32_t e = plat_smk_pad_edges(), h = plat_smk_pads(), p, on;
    for (p = 0; p < 16u; p++) {
        uint32_t bit = 1u << p;
        if (!(e & bit))
            continue;
        pad_vel[p] = (uint8_t)plat_smk_pad_vel((int)p);
        if (p == PD_CLEAR) {
            want_clear = 1;
            app_say("DELAY", "CLEARED");
            continue;
        }
        if (pads_latched & bit) {        /* a latched pad pressed again: let go */
            pads_latched &= (uint16_t)~bit;
            app_say(PAD_NAME[p], "OFF");
        } else if (ui.shift) {
            pads_latched |= (uint16_t)bit;
            app_say(PAD_NAME[p], "LATCHED");
        } else {
            app_say(PAD_NAME[p], "");
        }
    }
    on = (h | e | pads_latched) & ~(1u << PD_CLEAR);   /* held, latched, or tapped within this pass */
    if (on != pads_on) {
        pads_on = on;
        ui.redraw = 1;
    }
}

static void lights(void)
{
    uint32_t lit = 0u, p;
    if (st.oct < 0)
        lit |= 1u << PLAT_SMK_OCT_DOWN;
    if (st.oct > 0)
        lit |= 1u << PLAT_SMK_OCT_UP;
    if (st.wave != YK_WAVE_SAW)
        lit |= 1u << PLAT_SMK_PATCH;
    if (st.lfo_wave)
        lit |= 1u << PLAT_SMK_CHORD;
    if (st.lfo_to)
        lit |= 1u << PLAT_SMK_NOTE_REPEAT;
    if (ui.shift)
        lit |= 1u << PLAT_SMK_SCALE;
    if (note_now >= 0)
        lit |= 1u << PLAT_SMK_PLAY;
    plat_smk_leds(lit);
    for (p = 0; p < 16u; p++) {          /* each pad its colour: dim at rest, full while on */
        uint32_t c = PAD_RGB[p], on = pads_on >> p & 1u;
        if (p == PD_SYNC && st.lfo_sync)
            on = 1u;
        if (!on)
            c = (c >> 3 & 0x1F1F1Fu);
        plat_smk_pad_rgb((int)p, c);
    }
}

static void input(void)
{
    uint32_t now = plat_ms();
    buttons();
    keys();
    knobs(now);
    faders();
    wheels();
    pads();
    params_apply();
    lights();
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ the screen --- */
#define C_ORANGE RGB(255, 110, 40)
#define C_BLUE RGB(70, 170, 255)
#define C_VIOLET RGB(190, 90, 255)

static void bar(int32_t x, int32_t y, int32_t w, int32_t h, float v, uint16_t c)
{
    int32_t f = (int32_t)(fm_clampf(v, 0.0f, 1.0f) * (float)w + 0.5f);
    cv_rect(x, y, w, h, C_LINE);
    if (f)
        cv_rect(x, y, f, h, c);
}

static void draw(void)
{
    char t[24];
    uint32_t i, now = plat_ms();
    int32_t note = note_now;
    /* the header: the name, the wave and octave, the note; or a message for a moment */
    cv_begin(240, 40, C_BLACK);
    if (now < ui.msg_until) {
        cv_text(8, 2, &FONT_S, ui.msg[0], C_GRAY);
        cv_text(8, 18, &FONT_B, ui.msg[1][0] ? ui.msg[1] : " ", C_WHITE);
    } else {
        int32_t x = cv_text(8, 8, &FONT_M, APP_NAME, C_ORANGE);
        cv_text(x + 10, 6, &FONT_XS, WAVE_NAME[st.wave], C_HI);
        t[0] = 'O';
        t[1] = 'C';
        t[2] = 'T';
        t[3] = ' ';
        t[4] = st.oct < 0 ? '-' : '+';
        t[5] = (char)('0' + (st.oct < 0 ? -st.oct : st.oct));
        t[6] = 0;
        cv_text(x + 10, 20, &FONT_XS, t, C_GRAY);
        if (note >= 0) {
            note_name(note, t);
            cv_text(232 - text_w(&FONT_M, t), 8, &FONT_M, t, C_WHITE);
        }
    }
    cv_rect(0, 38, 240, 1, C_LINE);
    cv_blit(0, 0);
    /* the eight knobs, two rows of four: name, value, a bar; the one turned last lit */
    cv_begin(240, 96, C_BLACK);
    for (i = 0; i < NKNOB; i++) {
        int32_t x = 4 + (int32_t)(i % 4u) * 59, y = (int32_t)(i / 4u) * 46 + 4;
        int lit = ui.knob_t[i] && now - ui.knob_t[i] < 600u;
        uint16_t c = i >= KN_DTIME ? (i == KN_GLIDE ? C_HI : C_BLUE) : i >= KN_CUT ? C_ORANGE :
                     i == KN_PITCH ? C_HI : C_VIOLET;
        cv_text(x, y, &FONT_XS, KNOB_NAME[i], lit ? C_WHITE : C_GRAY);
        knob_text((int)i, t);
        cv_text(x, y + 14, &FONT_S, t, lit ? C_WHITE : c);
        bar(x, y + 34, 54, 4, i == KN_PITCH ? (knob[i] + 24.0f) / 48.0f : knob[i], c);
    }
    cv_blit(0, 40);
    /* the faders, the LFO, the delay, the pads */
    cv_begin(240, 104, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    for (i = 0; i < NFAD; i++) {
        int32_t x = 4 + (int32_t)i * 59;
        cv_text(x, 4, &FONT_XS, FAD_NAME[i], C_GRAY);
        if (i == FD_MASTER) {
            master_text(t);
            cv_text(x, 17, &FONT_XS, t, C_HI);
        } else {
            int_text((int32_t)(fad[i] * 100.0f + 0.5f), t);
            cv_text(x, 17, &FONT_XS, t, i == FD_DLVL ? C_BLUE : C_HI);
        }
        bar(x, 32, 54, 3, fad[i], i == FD_DLVL ? C_BLUE : C_HI);
    }
    /* the LFO: shape, target, sync; its value as a dot moving */
    {
        float lv = yk_lfo_now();
        cv_text(4, 42, &FONT_XS, "LFO", C_GRAY);
        cv_text(30, 42, &FONT_XS, st.lfo_wave ? "SQR" : "TRI", C_VIOLET);
        cv_text(58, 42, &FONT_XS, st.lfo_to ? "> FILTER" : "> PITCH", C_VIOLET);
        if (st.lfo_sync)
            cv_text(118, 42, &FONT_XS, "SYNC", C_WHITE);
        cv_rect(150, 48, 86, 1, C_LINE);
        cv_rect(150 + (int32_t)((lv + 1.0f) * 41.0f), 45, 4, 7, C_VIOLET);
    }
    /* the delay: its output, and the states the pads give it */
    {
        float m = yk_dly_now();
        cv_text(4, 58, &FONT_XS, "DELAY", C_GRAY);
        bar(44, 62, 106, 4, m, C_BLUE);
        if (pads_on >> PD_FREEZE & 1u)
            cv_text(156, 58, &FONT_XS, "FREEZE", C_WHITE);
        else if (pads_on >> PD_FBMAX & 1u)
            cv_text(156, 58, &FONT_XS, "FB MAX", C_WHITE);
        else if (pads_on >> PD_THROW & 1u)
            cv_text(156, 58, &FONT_XS, "THROW", C_WHITE);
    }
    /* the pads: 2 x 8, their colours, on or not */
    for (i = 0; i < 16u; i++) {
        int32_t x = 4 + (int32_t)(i % 8u) * 29, y = 76 + (int32_t)(i / 8u) * 13;
        uint32_t c = PAD_RGB[i], on = pads_on >> i & 1u || (i == PD_SYNC && st.lfo_sync);
        uint16_t c16 = RGB(c >> 16 & 0xFFu, c >> 8 & 0xFFu, c & 0xFFu);
        if (on)
            cv_rect(x, y, 26, 10, c16);
        else
            cv_rect(x, y, 26, 10, C_LINE);
        if (pads_latched >> i & 1u)
            cv_rect(x + 10, y + 3, 6, 4, C_BLACK);
    }
    cv_blit(0, 136);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_draw;
    uint32_t now = plat_ms();
    input();
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw || now - last_draw >= 50u) {   /* (the LFO and the delay's meter move by themselves: 20 a second) */
        ui.redraw = 0;
        last_draw = now;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "note"))
        *got = note_now;
    else if (!strcmp(what, "oct"))
        *got = st.oct;
    else if (!strcmp(what, "wave"))
        *got = st.wave;
    else if (!strcmp(what, "lfo_wave"))
        *got = st.lfo_wave;
    else if (!strcmp(what, "lfo_to"))
        *got = st.lfo_to;
    else if (!strcmp(what, "pads"))
        *got = (int)pads_on;
    else if (!strcmp(what, "latched"))
        *got = pads_latched;
    else if (!strcmp(what, "master"))
        *got = master_x10;
    else if (!strncmp(what, "knob", 4))  /* knobN (1..8): the value x100 (PITCH: tenths of a semitone x10) */
        *got = (int)(knob[(atoi(what + 4) + 7) % 8] * 100.0f + (knob[(atoi(what + 4) + 7) % 8] < 0 ? -0.5f : 0.5f));
    else if (!strncmp(what, "fader", 5))
        *got = (int)(fad[(atoi(what + 5) + 3) % 4] * 127.0f + 0.5f);
    else if (!strcmp(what, "cal"))
        *got = ui.cal;
    else if (!strcmp(what, "pw_c"))
        *got = set.pw_c;
    else if (!strcmp(what, "held"))
        *got = (int)nheld;
    else
        return 0;
    return 1;
}
#endif
