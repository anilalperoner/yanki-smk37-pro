/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI on the M-VAVE SMK-37 Pro: the controls, the screen and the lights around the voice (dsp/yk.c) and the
 * machine effects (dsp/fx.c). YANKI.md has the whole map; in short:
 *   keys          mono, the last pressed plays, velocity to level and envelope
 *   KNOB BANK     the knobs' bank: A (machine effects), B (room and mind effects), C (the synth; at power-on);
 *                 held while a knob turns: that knob is the synth's, for a moment
 *                 SCALE + KNOB BANK teaches the pitch wheel (three presses: at rest, full down, full up)
 *   bank C        K1..K8 PITCH, LFO RATE, LFO AMOUNT, CUTOFF, PEAK, DELAY TIME, FEEDBACK, GLIDE; the 16 pads live
 *   banks A, B    a column each: the knob the slot's amount, the top pad on / off (held while the knob turns: which
 *                 effect the slot holds), the lower pad the effect at its edge while held (velocity: how far)
 *   faders        FADER BANK A: D.LEVEL, CUTOFF, PAN, MASTER; B: ENV, DETUNE, FX MIX, MASTER; C: LFO RATE,
 *                 LFO INT, CUTOFF, FEEDBACK (after a change a fader takes over when it passes its value)
 *   buttons       OCTAVE -/+, PATCH the wave, CHORD the LFO's shape, NOTE REPEAT its target, SEQ PLAY clears the
 *                 delay, SCALE fine steps / latches a pad
 * The screen: a Nokia LCD in a server rack. The output's scope behind everything, the bank in front, a log of what
 * the machine does at the bottom (it takes the screen when nothing is touched), a boot at power-on.
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c is in scope. */
#include "fastmath.h"
#include "dsp/yk.h"
#include "dsp/fx.h"

#define SET_MAGIC 0x594B4933u            /* "YKI3": the settings record (0.4: the slots ordered anew; 0.6: the tempo and
                                          * the key after them, an older record still read) */
typedef struct {
    uint32_t magic;
    int16_t pw_lo, pw_c, pw_hi;          /* the pitch wheel as taught (SCALE + KNOB BANK x3); 0: not taught */
    int16_t rsv;
    uint8_t slot_fx[FX_SLOTS];           /* which effect each slot holds */
    /* 0.6 */
    uint16_t bpm10;                      /* the BPM x 10 */
    uint8_t grid, key, scale, lock;      /* the grid, the key's root (0 = C), its scale, the keys locked to it */
    uint8_t rsv2[2];
} settings_t;
#define SET_SIZE_04 28u                  /* (0.4's record: up to slot_fx) */
static settings_t set;

/* ------------------------------------------------------------------ the values --- */
enum { KN_PITCH, KN_LRATE, KN_LAMT, KN_CUT, KN_PEAK, KN_DTIME, KN_FB, KN_GLIDE, NKNOB };
static const char *const KNOB_NAME[NKNOB] = {"PITCH", "LFO RATE", "LFO AMT", "CUTOFF", "PEAK", "D.TIME", "FEEDBK",
                                             "GLIDE"};
static float knob[NKNOB] = {0.0f, 0.45f, 0.0f, 0.62f, 0.35f, 0.45f, 0.40f, 0.0f};   /* PITCH in semitones */

/* the knob banks: A the free effects, B the tempo ones, C the synth (0.1's voice); C at power-on. The sound goes
 * C -> A -> B: the voice, then the machine wears it, then the tempo cuts it all */
enum { BANK_FXA, BANK_FXB, BANK_SYNTH, NBANK };
static const char *const BANK_NAME[NBANK] = {"A FREE", "B TEMPO", "C SYNTH"};
static const uint8_t SLOT_DEFAULT[FX_SLOTS] = {FX_HUM, FX_WHINE, FX_BROWNOUT, FX_DRIFT, FX_GHOST, FX_RESON, FX_BITROT,
                                               FX_MIMIC, FX_GLITCH, FX_UNDERRUN, FX_FAN, FX_PACKET, FX_DOPPLER,
                                               FX_MARKOV, FX_EMI, FX_SHEPARD};

/* the tempo: ARP held, K8 the BPM, K7 the grid (K6 K5 K4: the key, below); ARP tapped, tap tempo. With a grid the delay time and the LFO's rate
 * go in divisions of the beat, bank A's sudden things wait for its steps; bank B is on the BPM always */
enum { GRID_OFF, NGRID = 7 };
static const char *const GRID_NAME[NGRID] = {"OFF", "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T"};
static const float GRID_BEATS[NGRID] = {0.0f, 1.0f, 0.5f, 0.25f, 0.125f, 1.0f / 3.0f, 1.0f / 6.0f};
static float bpm = 120.0f;
static uint8_t grid = 3;                 /* (1/16 at the start) */
#define NDLY 12
static const char *const DLY_NAME[NDLY] = {"1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4",
                                           "1/2T", "1/4.", "1/2"};
static const float DLY_BEATS[NDLY] = {0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 2.0f / 3.0f, 0.75f, 1.0f,
                                      4.0f / 3.0f, 1.5f, 2.0f};
#define NLFO 8
static const char *const LFO_NAME[NLFO] = {"4BAR", "2BAR", "1BAR", "1/2", "1/4", "1/8", "1/16", "1/32"};
static const float LFO_BEATS[NLFO] = {16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f};

/* the key: ARP held, K6 its root, K5 its scale, K4 the keys locked to it. The pitched effects keep to it always */
#define NSCALE 9
static const char *const SCALE_NAME[NSCALE] = {"MINOR", "MAJOR", "DORIAN", "PHRYGIAN", "HARM MINOR", "PENTA MINOR",
                                               "PENTA MAJOR", "BLUES", "CHROMATIC"};
static const char *const SCALE_SHORT[NSCALE] = {"MIN", "MAJ", "DOR", "PHR", "HMI", "PMI", "PMA", "BLU", "CHR"};
static const uint8_t SCALE_STEPS[NSCALE][8] = {   /* semitones above the root; 12 ends */
    {0, 2, 3, 5, 7, 8, 10, 12}, {0, 2, 4, 5, 7, 9, 11, 12}, {0, 2, 3, 5, 7, 9, 10, 12}, {0, 1, 3, 5, 7, 8, 10, 12},
    {0, 2, 3, 5, 7, 8, 11, 12}, {0, 3, 5, 7, 10, 12, 12, 12}, {0, 2, 4, 7, 9, 12, 12, 12}, {0, 3, 5, 6, 7, 10, 12, 12},
    {0, 12, 12, 12, 12, 12, 12, 12}};
static const char *const KEY_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static uint8_t key_root, scale_i, key_lock;
static uint16_t scale_mask(int sc)
{
    uint16_t m = 0;
    int i;
    if (sc == NSCALE - 1)
        return 4095u;                    /* (chromatic: all twelve) */
    for (i = 0; i < 8 && SCALE_STEPS[sc][i] < 12u; i++)
        m = (uint16_t)(m | 1u << SCALE_STEPS[sc][i]);
    return m;
}

/* an outside clock (USB MIDI, the TRS jack): its BPM while it runs ("EXT"), YANKI's own when it stops */
static volatile uint8_t clk_ext;
static volatile float clk_bpm = 120.0f;
static float tempo_now(void) { return clk_ext ? clk_bpm : bpm; }
static uint32_t save_due;                /* (the tempo and the key: saved a while after the last change) */

static uint8_t bank = BANK_SYNTH;

/* the effects' slots: 0..7 FX A's columns, 8..15 FX B's */
static float slot_amt[FX_SLOTS] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                                   0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
static uint16_t slot_on;
static float slot_ext[FX_SLOTS];
static float fx_mix = 1.0f;              /* the effects' wet (fader bank 2, fader 3) */

/* the faders: three banks (FADER BANK). A: D.LEVEL, ENV, DETUNE, MASTER (0.1's); B: CUTOFF, PAN, FX MIX, MASTER;
 * C: LFO RATE, LFO INT, CUTOFF, FEEDBACK (the synth's own: a fader and its knob are one value, the last moved wins) */
enum { FV_DLVL, FV_CUT, FV_PAN, FV_ENV, FV_DET, FV_FXMIX, FV_LRATE, FV_LINT, FV_FB, FV_MASTER, NFV };
static const char *const FV_NAME[NFV] = {"D.LEVEL", "CUTOFF", "PAN", "ENV", "DETUNE", "FX MIX", "LFO RATE", "LFO INT",
                                         "FEEDBACK", "MASTER"};
static const uint8_t FADER_OF[3][4] = {{FV_DLVL, FV_ENV, FV_DET, FV_MASTER}, {FV_CUT, FV_PAN, FV_FXMIX, FV_MASTER},
                                       {FV_LRATE, FV_LINT, FV_CUT, FV_FB}};
static const char *const FBANK_NAME[3] = {"DLEVEL ENV DETUNE VOL", "CUT PAN FXMIX VOL", "RATE INT CUT FB"};
static float fv[NFV] = {0.35f, 0.62f, 0.5f, 0.35f, 0.0f, 1.0f, 0.45f, 0.0f, 0.4f, 0.0f};
static uint8_t fbank;
static uint8_t f_armed[4] = {1, 1, 1, 1};   /* the fader moves its value (0: waits to pass it, after FADER BANK) */
static int16_t master_x10 = -120;        /* MASTER in tenths of a dB, MASTER_OFF silent; until fader 4 is read */
#define MASTER_OFF (-999)

static const char *const WAVE_NAME[YK_NWAVES] = {"SAW", "SQUARE", "SAW+SQR"};

static struct {
    int8_t oct;                          /* -3 .. +3 */
    uint8_t wave, lfo_wave, lfo_to, lfo_sync;
    float bend, mod;
} st = {0, YK_WAVE_SAW, YK_LFO_TRI, YK_TO_PITCH, 0, 0.0f, 0.0f};

/* ------------------------------------------------------------------ the SYNTH bank's pads --- */
enum { PD_THROW, PD_FREEZE, PD_FBMAX, PD_HALF, PD_DOUBLE, PD_DRYKILL, PD_LFOMAX, PD_CLEAR,
       PD_FDOWN, PD_FUP, PD_PEAKMAX, PD_OCTDN, PD_OCTUP, PD_OCT2, PD_SYNC, PD_GLIDEMAX };
static const char *const PAD_NAME[16] = {"THROW", "FREEZE", "FB MAX", "TIME 1/2", "TIME X2", "DRY KILL", "LFO MAX",
                                         "CLEAR", "FILT DOWN", "FILT UP", "PEAK MAX", "OCT -1", "OCT +1", "OCT +2",
                                         "LFO SYNC", "GLIDE MAX"};
static const uint32_t PAD_RGB[16] = {0x00A0FFu, 0x40E0FFu, 0x2040FFu, 0x00FFC0u, 0x0080A0u, 0x8040FFu, 0xC000FFu,
                                     0xFFFFFFu, 0xFF4000u, 0xFFB000u, 0xFF0030u, 0xFFE000u, 0xFFE000u, 0xFF9000u,
                                     0xC000FFu, 0x40FF40u};
static uint32_t pads_on;                 /* the SYNTH bank's: held or latched */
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

static uint8_t held[16];
static uint32_t nheld;
static volatile int32_t note_now = -1;   /* the note playing (the screen), -1 none */
static uint8_t vel_now;
static void log_note(int note, int vel);
static void mono_on(int note, int vel)
{
    uint32_t i, j;
    for (i = j = 0; i < nheld; i++)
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
    vel_now = (uint8_t)vel;
    ev_push(note, vel, 1);
    log_note(note, vel);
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
        return;
    if (nheld) {                         /* back to the one held before: legato */
        note_now = held[nheld - 1u];
        ev_push(held[nheld - 1u], 100, 1);
    } else {
        note_now = -1;
        ev_push(note, 0, 0);
    }
}

static int16_t dly_buf[YK_DLY_LEN] PLAT_POOL;
static int16_t fx_pool[FX_POOL_CELLS] PLAT_POOL;
static float rbuf[APP_BLOCK], dbuf[APP_BLOCK];
static volatile yk_params_t prm;         /* the UI's, read once a block */
static volatile float fxp_amt[FX_SLOTS], fxp_ext[FX_SLOTS], fxp_mix = 1.0f, pan_l = 1.0f, pan_r = 1.0f;
static volatile uint16_t fxp_on;
static volatile float fxp_bpm = 120.0f, fxp_grid;
static volatile uint8_t fxp_slot[FX_SLOTS], fxp_dirty = 1, fxp_key, fxp_lock;
static volatile uint16_t fxp_mask = 4095u;
static float gain_now;

/* the scope: the output, every 2nd sample, for the screen */
#define SCOPE_N 1024u
static int8_t scope[SCOPE_N];
static volatile uint32_t scope_w;
static volatile float out_peak;

/* the clock: 24 a beat; its BPM from the time between them (their landing stamps), smoothed, and the effects' beat
 * kept on its beat (from 0 at a Start). Half a second without one: YANKI's own tempo again */
static uint32_t clk_t, clk_n, clk_beats;
static float clk_us;
static volatile int played = -1;        /* the last note the voice was given (the keys locked: the scale's) */
#ifdef PLAT_HOST
static uint64_t host_samples;            /* (the simulator runs faster than the clock on the wall: its own time) */
static uint32_t clk_now(void) { return (uint32_t)(host_samples * 24000000ull / 44100ull); }
static uint32_t clk_stamp(void) { return clk_now(); }
#else
static uint32_t clk_now(void) { return plat_ticks24(); }
static uint32_t clk_stamp(void) { return plat_midi_in_t24(); }
#endif
static void clock_in(uint32_t s)
{
    uint32_t t = clk_stamp();
    if (s == 0xFAu) {                    /* Start: the first beat is now */
        clk_n = 0u;
        fx_beat_sync(1);
        return;
    }
    if (s != 0xF8u)
        return;
    if (clk_beats && t - clk_t < 500000u * PLAT_TICKS_PER_US) {
        float us = (float)(t - clk_t) * (1.0f / (float)PLAT_TICKS_PER_US);
        clk_us = clk_us > 0.0f ? clk_us + (us - clk_us) * 0.04f : us;
        if (clk_beats > 24u) {           /* (a beat's worth first, then it leads) */
            float b = 60000000.0f / (24.0f * clk_us);
            if (fm_fabsf(b - clk_bpm) > 0.15f || !clk_ext)   /* (a little jitter does not move the delay) */
                clk_bpm = fm_clampf(fm_floorf(b * 10.0f + 0.5f) * 0.1f, 20.0f, 300.0f);
            clk_ext = 1u;
        }
    } else {
        clk_us = 0.0f;
    }
    clk_t = t;
    clk_beats++;
    if (++clk_n >= 24u) {
        clk_n = 0u;
        if (clk_ext)
            fx_beat_sync(0);
    }
}

static void midi_in(void)                /* audio interrupt: notes from USB play the voice too; a clock leads */
{
    uint32_t pkt;
    int port;
    if (clk_beats && clk_now() - clk_t > 500000u * PLAT_TICKS_PER_US) {
        clk_ext = 0u;                    /* the clock stopped */
        clk_beats = 0u;
    }
    while (plat_midi_in(&pkt, &port)) {
        uint32_t s = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (s >= 0xF8u)
            clock_in(s);
        else if ((s & 0xF0u) == 0x90u && d2)
            ev_push((int)d1, (int)d2, 1);
        else if ((s & 0xF0u) == 0x80u || (s & 0xF0u) == 0x90u)
            ev_push((int)d1, 0, 0);
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, done = 0, sw = scope_w;
    int s;
    yk_params_t p;
    float g = (float)master_q12 * (8300000.0f / 4096.0f), pk = out_peak * 0.9f, wet = fxp_mix, pl = pan_l,
          pr = pan_r;
    midi_in();
    if (want_panic || want_clear) {
        want_panic = want_clear = 0;
        yk_panic();
        fx_panic();
    }
    fx_key(fxp_key, fxp_mask);
    while (ev_r != ev_w) {
        uint32_t e = evq[ev_r & (EVQ - 1u)];
        ev_r++;
        if (e >> 16 & 1u) {
            int nt = fxp_lock ? fx_snap((int)(e & 0x7Fu)) : (int)(e & 0x7Fu);   /* (the keys locked: the scale's) */
            yk_note_on(nt, (int)(e >> 8 & 0x7Fu));
            played = nt;
            fx_note(nt, (int)(e >> 8 & 0x7Fu));
        } else {
            yk_note_off();
        }
    }
    memcpy(&p, (const void *)&prm, sizeof p);
    yk_set(&p);
    if (fxp_dirty) {
        fxp_dirty = 0;
        for (s = 0; s < FX_SLOTS; s++)
            fx_slot(s, fxp_slot[s]);
    }
    for (s = 0; s < FX_SLOTS; s++)
        fx_set(s, fxp_on >> s & 1u, fxp_amt[s], fxp_ext[s]);
    fx_tempo(fxp_bpm, fxp_grid);
#ifdef PLAT_HOST
    host_samples += n;
#endif
    while (done < n) {
        uint32_t m = n - done > APP_BLOCK ? APP_BLOCK : n - done;
        yk_render(rbuf, m);
        memcpy(dbuf, rbuf, m * sizeof(float));
        fx_render(rbuf, m);
        for (i = 0; i < m; i++) {
            float y = dbuf[i] + wet * (rbuf[i] - dbuf[i]);
            gain_now += (g - gain_now) * 0.004f;   /* MASTER glides: no click */
            pk = fm_maxf(pk, fm_fabsf(y));
            if (!((done + i) & 1u)) {
                scope[sw & (SCOPE_N - 1u)] = (int8_t)(fm_clampf(y, -1.0f, 1.0f) * 120.0f);
                sw++;
            }
            y *= gain_now;
            lr[2u * (done + i)] = (int32_t)(y * pl);
            lr[2u * (done + i) + 1u] = (int32_t)(y * pr);
        }
        done += m;
    }
    scope_w = sw;
    out_peak = pk;
}

void app_panic(void)
{
    nheld = 0;
    note_now = -1;
    want_panic = 1;
}

static float fader_val(int v) { return fv[v]; }

static int knob_of_fv(int w)            /* -1: not a knob's; else the synth knob the fader value is */
{
    return w == FV_CUT ? KN_CUT : w == FV_LRATE ? KN_LRATE : w == FV_LINT ? KN_LAMT : w == FV_FB ? KN_FB : -1;
}

static float fv_now(int w)               /* a fader value as it stands (a knob may have moved it) */
{
    int k = knob_of_fv(w);
    return k >= 0 ? knob[k] : fv[w];
}

static int dly_div(void) { return (int)(knob[KN_DTIME] * ((float)NDLY - 0.01f)); }
static int lfo_div(void) { return (int)(knob[KN_LRATE] * ((float)NLFO - 0.01f)); }

/* the UI's values into the engine's (the main loop; the render takes them once a block) */
static void params_apply(void)
{
    yk_params_t p;
    uint32_t on = pads_on;
    int s;
    float pan;
    memset(&p, 0, sizeof p);
    p.tune = knob[KN_PITCH];
    p.lfo_rate = knob[KN_LRATE];
    p.lfo_amt = fm_minf(knob[KN_LAMT] + st.mod, 1.0f);
    p.cutoff = knob[KN_CUT];
    p.peak = knob[KN_PEAK];
    p.dly_time = knob[KN_DTIME];
    p.dly_fb = knob[KN_FB];
    p.glide = knob[KN_GLIDE];
    p.dly_level = fader_val(FV_DLVL);
    p.env = fader_val(FV_ENV);
    p.detune = fader_val(FV_DET);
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
    if (grid != GRID_OFF) {             /* the tempo: the delay and the LFO in divisions of the beat */
        float spb = 44100.0f * 60.0f / tempo_now();
        p.dly_samples = fm_minf(DLY_BEATS[dly_div()] * spb, 60000.0f);
        p.lfo_hz = tempo_now() * (1.0f / 60.0f) / LFO_BEATS[lfo_div()];
    }
    memcpy((void *)&prm, &p, sizeof p);
    fxp_bpm = tempo_now();
    fxp_key = key_root;
    fxp_mask = scale_mask(scale_i);
    fxp_lock = key_lock;
    fxp_grid = GRID_BEATS[grid];
    for (s = 0; s < FX_SLOTS; s++) {
        fxp_amt[s] = slot_amt[s];
        fxp_ext[s] = slot_ext[s];
    }
    fxp_on = slot_on;
    fxp_mix = fx_mix;
    pan = fv[FV_PAN];                    /* the middle: both sides whole (0.1's level); aside, the other one fades */
    pan_l = fm_minf(2.0f * (1.0f - pan), 1.0f);
    pan_r = fm_minf(2.0f * pan, 1.0f);
}

static void slots_to_engine(void)
{
    int s;
    for (s = 0; s < FX_SLOTS; s++)
        fxp_slot[s] = set.slot_fx[s];
    fxp_dirty = 1;
}

/* ------------------------------------------------------------------ settings --- */
void app_init(void)
{
    int s;
    int got = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (set.magic != SET_MAGIC || (got != (int)sizeof set && got != (int)SET_SIZE_04)) {
        memset(&set, 0, sizeof set);
        set.magic = SET_MAGIC;
        for (s = 0; s < FX_SLOTS; s++)
            set.slot_fx[s] = SLOT_DEFAULT[s];
        got = (int)SET_SIZE_04;
    }
    if (got == (int)SET_SIZE_04) {       /* (0.4's or 0.5's record, or none: the tempo and the key as at the start) */
        set.bpm10 = 1200u;
        set.grid = 3u;
        set.key = set.scale = set.lock = 0u;
    }
    bpm = fm_clampf((float)set.bpm10 * 0.1f, 40.0f, 240.0f);
    grid = (uint8_t)(set.grid < NGRID ? set.grid : 3u);
    key_root = (uint8_t)(set.key % 12u);
    scale_i = (uint8_t)(set.scale < NSCALE ? set.scale : 0u);
    key_lock = (uint8_t)(set.lock != 0u);
    plat_smk_wheel_cal(set.pw_lo, set.pw_c, set.pw_hi);   /* (0: not taught, the wheel calibrates itself) */
    yk_init(dly_buf);
    fx_init(fx_pool);
    fx_attach_delay(dly_buf, YK_DLY_LEN);
    slots_to_engine();
    params_apply();
    plat_master_set(0u);                 /* (MASTER comes up with fader 4) */
}

static void settings_save(void) { plat_store_save(OBJ_SETTINGS, &set, sizeof set); }

/* ------------------------------------------------------------------ text --- */
static uint32_t text_len(const char *s)   /* (no string library on the device) */
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

static char *text_chr(char *s, char c)
{
    for (; *s; s++)
        if (*s == c)
            return s;
    return 0;
}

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
    char t[4];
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

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

static void knob_text(int k, char *t)
{
    if (grid != GRID_OFF && (k == KN_DTIME || k == KN_LRATE)) {   /* on the tempo: its division */
        const char *d = k == KN_DTIME ? DLY_NAME[dly_div()] : LFO_NAME[lfo_div()];
        t[0] = 0;
        text_cat(t, d);
        return;
    }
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

/* ------------------------------------------------------------------ the log --- */
/* the machine's log: what happens (notes, effects, faults) in a rack's words; now and then a line that should not
 * be there. The newest line at the bottom */
#define LOG_N 12u
#define LOG_W 30u
static char log_ln[LOG_N][LOG_W + 1u];
static uint32_t log_count, log_last_ms;
static uint32_t lseed = 0x2545F491u;
static uint32_t lrand(uint32_t n)
{
    lseed ^= lseed << 13;
    lseed ^= lseed >> 17;
    lseed ^= lseed << 5;
    return n ? lseed % n : 0u;
}
static void log_put(const char *a, const char *b, const char *c)
{
    char *d = log_ln[log_count % LOG_N];
    uint32_t i = 0;
    const char *p[3] = {a, b, c};
    int k;
    for (k = 0; k < 3; k++)
        for (const char *s = p[k]; s && *s && i < LOG_W; s++)
            d[i++] = *s;
    d[i] = 0;
    log_count++;
    log_last_ms = plat_ms();
}
static void log_num(const char *a, int32_t v, const char *c)
{
    char t[12];
    int_text(v, t);
    log_put(a, t, c);
}
static void log_note(int note, int vel)
{
    char t[24], v[8];
    if (lrand(3))                        /* (not every note: the log would only be notes) */
        return;
    t[0] = 0;
    text_cat(t, "note ");
    note_name(note, v);
    text_cat(t, v);
    text_cat(t, " vel ");
    int_text(vel, v);
    log_put(t, v, "");
}
static const char *const LOG_IDLE[] = {"rack37 fan2 ", "psu1 rail 11.", "temp inlet ", "ecc corrected 0x", "sync drift ",
                                       "buf free ", "link eth0 up ", "heartbeat ok ", "fan3 ", "smart pass sda"};
static const char *const LOG_ODD[] = {"echo 7 did not return", "someone is listening", "do not open aisle 4",
                                      "rack 37 is warm tonight", "who is playing", "signal kept after power off",
                                      "it answered back", "the fans learned a song"};
static void log_idle(void)               /* the machine talks to itself */
{
    uint32_t k = lrand(100u);
    if (k < 4u) {
        log_put(LOG_ODD[lrand(sizeof LOG_ODD / sizeof LOG_ODD[0])], "", "");
        return;
    }
    k = lrand(sizeof LOG_IDLE / sizeof LOG_IDLE[0]);
    switch (k) {
    case 0: log_num(LOG_IDLE[0], 1800 + (int32_t)lrand(900u), "rpm"); break;
    case 1: log_num(LOG_IDLE[1], 90 + (int32_t)lrand(9u), "v"); break;
    case 2: log_num(LOG_IDLE[2], 36 + (int32_t)lrand(9u), "c"); break;
    case 3: log_num(LOG_IDLE[3], 16 + (int32_t)lrand(200u), ""); break;
    case 4: log_num(LOG_IDLE[4], (int32_t)lrand(40u), "us"); break;
    case 5: log_num(LOG_IDLE[5], 1000 + (int32_t)lrand(30000u), ""); break;
    case 8: log_num(LOG_IDLE[8], 2000 + (int32_t)lrand(900u), "rpm"); break;
    default: log_put(LOG_IDLE[k], "", ""); break;
    }
}

/* ------------------------------------------------------------------ the UI's state --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint8_t redraw;
    int8_t big;                          /* the control shown big for a moment: 0..7 a knob of the bank, -1 none */
    uint8_t big_bank;
    uint32_t big_until;
    uint32_t keys_lo, keys_hi;
    uint8_t shift;
    uint8_t cal;
    int16_t cal_c, cal_lo;
    uint8_t kb_held, kb_used;            /* KNOB BANK held; a knob turned while it was */
    uint16_t top_held_turned;            /* FX: a top pad held and its knob turned (no toggle on release) */
    uint32_t last_touch;
    uint32_t boot_ms;
    uint8_t booted;
    uint8_t runaway;
    uint8_t arp_held, arp_used;          /* ARP held (the tempo's knobs); a knob turned while it was */
    uint8_t ntap;
    uint32_t tap[4];
} ui;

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

static void touched(void) { ui.last_touch = plat_ms(); }

/* ------------------------------------------------------------------ input --- */
static uint32_t knob_t_last[NKNOB];
static float step_for(int k, uint32_t now)       /* 1 % a detent, 4 % quickly, 0.2 % with SCALE */
{
    return ui.shift ? 0.002f : now - knob_t_last[k] < 40u ? 0.04f : 0.01f;
}

static void slot_choose(int slot, int dir)       /* the effect a slot holds, one step on (swapped with its slot) */
{
    int cur = set.slot_fx[slot], nx = cur, s;
    nx = (nx + dir + FX_N) % FX_N;
    for (s = 0; s < FX_SLOTS; s++)
        if (s != slot && set.slot_fx[s] == nx)
            set.slot_fx[s] = (uint8_t)cur;
    set.slot_fx[slot] = (uint8_t)nx;
    slots_to_engine();
    settings_save();
    app_say(fx_ready(nx) ? "SLOT HOLDS" : "SLOT HOLDS (NEXT VERSION)", FX_NAME[nx]);
    log_put("slot ", "", "");
    {
        char t[8];
        int_text(slot % 8 + 1, t);
        log_put("fx", t, fx_ready(nx) ? " loaded" : " empty: not built yet");
    }
}

static void knobs(uint32_t now)
{
    int k;
    for (k = 0; k < NKNOB; k++) {
        int32_t d = plat_smk_enc(k);
        int as_synth;
        if (!d)
            continue;
        touched();
        if (ui.arp_held && k >= 3) {     /* ARP held: K8 the BPM, K7 the grid, K6 the key, K5 its scale, K4 the lock */
            char t[16];
            ui.arp_used = 1u;
            if (k == 7) {
                float st = ui.shift ? 0.1f : now - knob_t_last[k] < 40u ? 5.0f : 1.0f;
                bpm = fm_clampf(bpm + (float)d * st, 40.0f, 240.0f);
                if (!ui.shift)
                    bpm = fm_floorf(bpm + 0.5f);
                tenths_text((int32_t)(bpm * 10.0f + 0.5f), t);
                app_say("BPM", t);
            } else if (k == 6) {
                grid = (uint8_t)clamp((int)grid + (d > 0 ? 1 : -1), 0, NGRID - 1);
                app_say("GRID", GRID_NAME[grid]);
                log_put("grid ", GRID_NAME[grid], grid ? " locked" : " released");
            } else if (k == 5) {
                key_root = (uint8_t)((key_root + (d > 0 ? 1 : 11)) % 12u);
                app_say("KEY", KEY_NAME[key_root]);
                log_put("key ", KEY_NAME[key_root], "");
            } else if (k == 4) {
                scale_i = (uint8_t)clamp((int)scale_i + (d > 0 ? 1 : -1), 0, NSCALE - 1);
                app_say("SCALE", SCALE_NAME[scale_i]);
                log_put("scale ", SCALE_NAME[scale_i], "");
            } else {
                key_lock = (uint8_t)(d > 0);
                app_say("KEYS", key_lock ? "LOCKED TO THE SCALE" : "FREE");
                log_put("keys ", key_lock ? "locked" : "free", "");
            }
            save_due = now + 2500u;
            knob_t_last[k] = now;
            ui.redraw = 1;
            continue;
        }
        as_synth = bank == BANK_SYNTH || ui.kb_held;
        if (ui.kb_held)
            ui.kb_used = 1u;
        if (as_synth) {
            if (k == KN_PITCH) {
                knob[k] = fm_clampf(knob[k] + (float)d * (ui.shift ? 0.1f : 1.0f), -24.0f, 24.0f);
                if (!ui.shift)
                    knob[k] = fm_floorf(knob[k] + 0.5f);
            } else {
                knob[k] = fm_clampf(knob[k] + (float)d * step_for(k, now), 0.0f, 1.0f);
            }
            ui.big_bank = BANK_SYNTH;
            if (k == KN_FB && knob[k] > 0.85f && d > 0)
                log_put("fb > 1.0 runaway", "", "");
        } else {
            int slot = (bank - BANK_FXA) * 8 + k;
            uint32_t top = plat_smk_pads() >> k & 1u;
            if (top) {                   /* its top pad held: which effect */
                slot_choose(slot, d > 0 ? 1 : -1);
                ui.top_held_turned |= (uint16_t)(1u << k);
                knob_t_last[k] = now;
                continue;
            }
            slot_amt[slot] = fm_clampf(slot_amt[slot] + (float)d * step_for(k, now), 0.0f, 1.0f);
            ui.big_bank = bank;
        }
        knob_t_last[k] = now;
        ui.big = (int8_t)k;
        ui.big_until = now + 900u;
        ui.redraw = 1;
    }
}

static void master_from(int v)           /* fader position 0..127: the bottom silent; then -60 .. 0 dB */
{
    uint32_t q;
    master_x10 = v == 0 ? (int16_t)MASTER_OFF : (int16_t)(-600 + (v - 1) * 600 / 126);
    q = master_x10 <= MASTER_OFF ? 0u : (uint32_t)(fm_db2lin((float)master_x10 * 0.1f) * 4096.0f + 0.5f);
    plat_master_set(q > 4096u ? 4096u : q);
}

static void faders(void)
{
    static int16_t raw[4] = {-2, -2, -2, -2};
    int f;
    for (f = 0; f < 4; f++) {
        int v = plat_smk_fader(f), w = FADER_OF[fbank][f], k;
        float x;
        char t[16];
        if (v < 0 || v == raw[f])
            continue;
        if (raw[f] != -2)
            touched();
        x = (float)v * (1.0f / 127.0f);
        if (!f_armed[f]) {               /* after FADER BANK: it takes over when it passes its value (or is at it) */
            float px = raw[f] < 0 ? x : (float)raw[f] * (1.0f / 127.0f), val = fv_now(w);
            raw[f] = (int16_t)v;
            if (fm_fabsf(x - val) > 0.04f && (px - val) * (x - val) > 0.0f) {
                app_say(FV_NAME[w], "MOVE TO PICK UP");
                continue;
            }
            f_armed[f] = 1u;
        }
        raw[f] = (int16_t)v;
        fv[w] = x;
        k = knob_of_fv(w);
        if (k >= 0)
            knob[k] = x;
        if (w == FV_FXMIX)
            fx_mix = x;
        if (w == FV_MASTER) {
            master_from(v);
            master_text(t);
            text_cat(t, " dB");
        } else if (w == FV_PAN) {
            int32_t p = (int32_t)(x * 200.0f + 0.5f) - 100;
            t[0] = 0;
            if (p < -2) {
                text_cat(t, "L");
                int_text(-p, t + 1);
            } else if (p > 2) {
                text_cat(t, "R");
                int_text(p, t + 1);
            } else {
                text_cat(t, "C");
            }
        } else {
            int_text((int32_t)(x * 100.0f + 0.5f), t);
        }
        app_say(FV_NAME[w], t);
        if (w == FV_FB && x > 0.85f)
            log_put("fb > 1.0 runaway", "", "");
        ui.redraw = 1;
    }
}

static void wheels(void)
{
    float b = (float)plat_smk_bend() * (2.0f / 8192.0f), m = (float)plat_smk_mod() * (1.0f / 127.0f);
    if (b != st.bend || m != st.mod) {
        st.bend = b;
        st.mod = m;
        touched();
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
            touched();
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

static void all_notes_off(void)
{
    uint32_t i;
    for (i = 0; i < nheld; i++)
        plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)held[i] << 16, TO_USB);
    nheld = 0;
    note_now = -1;
    ev_push(0, 0, 0);
    ui.keys_lo = ui.keys_hi = 0u;
}

static void wheel_teach(void)            /* SCALE + KNOB BANK: three presses, at rest, full down, full up */
{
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
            log_put("wheel calibrated", "", "");
        } else {
            app_say("PITCH WHEEL", "NOT TAUGHT, AGAIN");
        }
    }
}

static void buttons(void)
{
    uint32_t rel, e = plat_smk_button_edges(&rel), b = plat_smk_buttons();
    char t[8];
    if (e || rel)
        touched();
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
        log_put("buffers flushed", "", "");
    }
    /* ARP: held, the tempo's knobs (K8 BPM, K7 GRID); tapped, tap tempo (the time between taps) */
    if (e >> PLAT_SMK_ARP & 1u) {
        ui.arp_held = 1u;
        ui.arp_used = 0u;
    }
    if (rel >> PLAT_SMK_ARP & 1u && ui.arp_held) {
        uint32_t now = plat_ms();
        ui.arp_held = 0u;
        if (!ui.arp_used) {
            if (ui.ntap && now - ui.tap[(ui.ntap - 1u) & 3u] > 2000u)
                ui.ntap = 0u;            /* (a long pause: a new count) */
            ui.tap[ui.ntap & 3u] = now;
            ui.ntap++;
            if (ui.ntap >= 2u) {
                uint32_t n = ui.ntap < 4u ? ui.ntap : 4u, span = ui.tap[(ui.ntap - 1u) & 3u] - ui.tap[(ui.ntap - n) & 3u];
                char tb[16];
                bpm = fm_clampf(60000.0f * (float)(n - 1u) / (float)span, 40.0f, 240.0f);
                bpm = fm_floorf(bpm * 10.0f + 0.5f) * 0.1f;
                tenths_text((int32_t)(bpm * 10.0f + 0.5f), tb);
                app_say("TAP BPM", tb);
                save_due = now + 2500u;
            } else {
                app_say("TAP", "AGAIN");
            }
        }
    }
    if (e >> PLAT_SMK_FADER_BANK & 1u) {
        fbank = (uint8_t)((fbank + 1u) % 3u);
        f_armed[0] = f_armed[1] = f_armed[2] = f_armed[3] = 0u;
        t[0] = (char)('A' + fbank);
        t[1] = 0;
        app_say("FADERS", FBANK_NAME[fbank]);
        log_put("fader bank ", t, "");
    }
    /* KNOB BANK: pressed and let go, the next bank; held while a knob turns, that knob is SYNTH's for a moment.
     * SCALE with it: the pitch wheel taught */
    if (e >> PLAT_SMK_KNOB_BANK & 1u) {
        if (ui.shift || ui.cal) {
            wheel_teach();
        } else {
            ui.kb_held = 1u;
            ui.kb_used = 0u;
        }
    }
    if (rel >> PLAT_SMK_KNOB_BANK & 1u && ui.kb_held) {
        ui.kb_held = 0u;
        if (!ui.kb_used) {
            bank = (uint8_t)((bank + 1u) % NBANK);
            app_say("BANK", BANK_NAME[bank]);
            log_put("bank ", BANK_NAME[bank], " mounted");
        }
    }
    if (ui.cal) {
        static const char *const STEP[3] = {"LET GO + KNOB BANK", "FULL DOWN + KNOB BANK", "FULL UP + KNOB BANK"};
        app_say("PITCH WHEEL", STEP[ui.cal - 1u]);
    }
    if (e || rel)
        ui.redraw = 1;
}

static void pads_synth(uint32_t e, uint32_t h)
{
    uint32_t p, on;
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
        if (pads_latched & bit) {
            pads_latched &= (uint16_t)~bit;
            app_say(PAD_NAME[p], "OFF");
        } else if (ui.shift) {
            pads_latched |= (uint16_t)bit;
            app_say(PAD_NAME[p], "LATCHED");
        } else {
            app_say(PAD_NAME[p], "");
        }
        if (p == PD_FBMAX || p == PD_FREEZE)
            log_put(p == PD_FBMAX ? "fb > 1.0 runaway" : "buffer frozen", "", "");
    }
    on = (h | e | pads_latched) & ~(1u << PD_CLEAR);
    if (on != pads_on) {
        pads_on = on;
        ui.redraw = 1;
    }
}

static uint8_t pads_fx_prev_top;
static uint16_t ext_latched;
static void pads_fx(uint32_t e, uint32_t h)
{
    int c, base = (bank - BANK_FXA) * 8;
    uint32_t rel_top = pads_fx_prev_top & ~h & 0xFFu;
    char t[8];
    for (c = 0; c < 8; c++) {
        int slot = base + c, f = set.slot_fx[slot];
        uint32_t top = 1u << c, low = 1u << (c + 8);
        if (e & top)
            ui.top_held_turned &= (uint16_t)~(1u << c);
        if (rel_top & top) {             /* the top pad let go: on / off (unless its knob chose an effect) */
            if (!(ui.top_held_turned >> c & 1u)) {
                slot_on ^= (uint16_t)(1u << slot);
                app_say(FX_NAME[f], slot_on >> slot & 1u ? "ON" : "OFF");
                int_text(slot % 8 + 1, t);
                log_put(bank == BANK_FXA ? "fxa" : "fxb", t, slot_on >> slot & 1u ? " engaged" : " released");
            }
            ui.top_held_turned &= (uint16_t)~(1u << c);
        }
        if (e & low) {
            if (ext_latched >> slot & 1u) {
                ext_latched &= (uint16_t)~(1u << slot);
            } else if (ui.shift) {
                ext_latched |= (uint16_t)(1u << slot);
                app_say(FX_NAME[f], "EDGE LATCHED");
            }
            if (!(ext_latched >> slot & 1u))
                pad_vel[c + 8] = (uint8_t)plat_smk_pad_vel(c + 8);
            log_put(FX_SHORT[f], " ", "edge");
        }
        slot_ext[slot] = (h & low) || (ext_latched >> slot & 1u) ?
                         0.35f + 0.65f * (float)(pad_vel[c + 8] ? pad_vel[c + 8] : 100) * (1.0f / 127.0f) : 0.0f;
    }
    pads_fx_prev_top = (uint8_t)(h & 0xFFu);
}

static void pads(void)
{
    uint32_t e = plat_smk_pad_edges(), h = plat_smk_pads();
    static uint8_t last_bank;
    if (e)
        touched();
    if (bank != last_bank) {             /* (a bank change: the pads held belong to the old bank) */
        pads_fx_prev_top = (uint8_t)(h & 0xFFu);
        last_bank = bank;
    }
    if (bank == BANK_SYNTH) {
        pads_synth(e, h);
    } else {
        int s;
        for (s = 0; s < FX_SLOTS; s++)   /* (the extremes of the bank not shown let go, latched ones stay) */
            if ((s >> 3) != bank - BANK_FXA && !(ext_latched >> s & 1u))
                slot_ext[s] = 0.0f;
        pads_fx(e, h);
        pads_on &= pads_latched;         /* (the SYNTH pads latched stay on) */
    }
    if (e)
        ui.redraw = 1;
}

/* ------------------------------------------------------------------ lights --- */
static uint32_t dim(uint32_t c, uint32_t sh)    /* each channel shifted down */
{
    return ((c >> 16 & 0xFFu) >> sh) << 16 | ((c >> 8 & 0xFFu) >> sh) << 8 | (c & 0xFFu) >> sh;
}

static void lights(uint32_t now)
{
    uint32_t lit = 0u, p;
    int run = (pads_on >> PD_FBMAX & 1u) || knob[KN_FB] > 0.85f;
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
    if (bank != BANK_SYNTH || ((now >> 9) & 1u))   /* KNOB BANK: lit on the FX banks, a slow blink on SYNTH */
        lit |= 1u << PLAT_SMK_KNOB_BANK;
    {   /* ARP: a light on each beat (held: lit) */
        float b = fx_beat();
        if (ui.arp_held || b - fm_floorf(b) < 0.12f)
            lit |= 1u << PLAT_SMK_ARP;
    }
    if (fbank == 1u || (fbank == 2u && ((now >> 9) & 1u)))   /* FADER BANK: off A, lit B, blinking C */
        lit |= 1u << PLAT_SMK_FADER_BANK;
    plat_smk_leds(lit);
    ui.runaway = (uint8_t)run;
    for (p = 0; p < 16u; p++) {
        uint32_t c;
        if (run) {                       /* the feedback runs away: every pad a red warning light */
            c = ((now / 180u + (p & 1u)) & 1u) ? 0xFF0000u : 0x200000u;
        } else if (bank == BANK_SYNTH) {
            uint32_t on = pads_on >> p & 1u || (p == PD_SYNC && st.lfo_sync);
            c = on ? PAD_RGB[p] : dim(PAD_RGB[p], 3);
        } else {
            int slot = (bank - BANK_FXA) * 8 + (int)(p & 7u), f = set.slot_fx[slot];
            if (!fx_ready(f)) {
                c = 0x000000u;
            } else if (p < 8u) {         /* top: on bright, off dim */
                c = slot_on >> slot & 1u ? FX_RGB[f] : dim(FX_RGB[f], 4);
            } else {                     /* lower: the edge, brightest while held */
                c = slot_ext[slot] > 0.0f ? FX_RGB[f] : dim(FX_RGB[f], 5);
            }
        }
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
    lights(now);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ the screen --- */
/* a Nokia's LCD: green-grey glass, dark green-black ink; a mid tone for the scope behind */
#define C_GLASS RGB(171, 192, 136)
#define C_INK RGB(30, 42, 24)
#define C_TRACE RGB(140, 162, 108)
#define C_SOFT RGB(88, 108, 66)

/* YANKI's own 5 x 7 pixel font (the big letters), drawn n x n */
#include "px5x7.h"
static int32_t px_text(int32_t x, int32_t y, int n, const char *s, uint16_t c)
{
    for (; *s; s++) {
        int ch = *s >= 'a' && *s <= 'z' ? *s - 32 : *s, r, b;
        if (ch < 32 || ch > 95)
            ch = '?';
        for (r = 0; r < 7; r++) {
            uint8_t bits = PX5x7[ch - 32][r];
            for (b = 0; b < 5; b++)
                if (bits >> (4 - b) & 1u)
                    cv_rect(x + b * n, y + r * n, n, n, c);
        }
        x += 6 * n;
    }
    return x;
}
static int32_t px_w(int n, const char *s)
{
    int32_t w = 0;
    while (*s++)
        w += 6 * n;
    return w ? w - n : 0;
}

static void bar(int32_t x, int32_t y, int32_t w, int32_t h, float v, uint16_t c)
{
    int32_t f = (int32_t)(fm_clampf(v, 0.0f, 1.0f) * (float)(w - 2) + 0.5f);
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
    if (f)
        cv_rect(x + 1, y + 1, f, h - 2, c);
}

/* the scope in a box: the newest output from a rising zero crossing (it stands still on a steady note) */
static void scope_box(int32_t x0, int32_t y0, int32_t w, int32_t h)
{
    uint32_t wr = scope_w, start = wr - 480u - 400u, i, trig = start;
    int32_t prev = 0, mid = y0 + h / 2, amp = h / 2 - 3;
    cv_rect(x0, y0, w, h, C_GLASS);
    bar(x0, y0, w, h, 0.0f, C_INK);
    cv_rect(x0 + 1, mid, w - 2, 1, C_TRACE);         /* (the zero line) */
    for (i = 0; i < 400u; i++) {
        int8_t a = scope[(start + i) & (SCOPE_N - 1u)], b = scope[(start + i + 1u) & (SCOPE_N - 1u)];
        if (a < 0 && b >= 0) {
            trig = start + i;
            break;
        }
    }
    for (i = 0; i < (uint32_t)(w - 4); i++) {        /* 480 samples (22 ms) across the box */
        int32_t y = mid - (int32_t)scope[(trig + i * 480u / (uint32_t)(w - 4)) & (SCOPE_N - 1u)] * amp / 120;
        if (i) {
            int32_t a = prev < y ? prev : y, b = prev < y ? y : prev;
            cv_rect(x0 + 2 + (int32_t)i, a, 1, b - a + 1, C_INK);
        }
        prev = y;
    }
}

/* the glitch: a few rows of the band slid sideways (the effects on: the screen frays too) */
static void glitch(int32_t rows, uint32_t strength)
{
    uint32_t k;
    for (k = 0; k < strength; k++) {
        int32_t r = (int32_t)lrand((uint32_t)rows), sh = (int32_t)lrand(9u) - 4, n = 1 + (int32_t)lrand(3u), j;
        for (j = 0; j < n && r + j < rows; j++) {
            uint16_t *row = &cv_px[(uint32_t)(r + j) * cv_w];
            int32_t x;
            if (sh > 0)                  /* (no memmove on the device) */
                for (x = (int32_t)cv_w - 1; x >= sh; x--)
                    row[x] = row[x - sh];
            else if (sh < 0)
                for (x = 0; x < (int32_t)cv_w + sh; x++)
                    row[x] = row[x - sh];
        }
    }
}

static uint32_t glitch_level(void)
{
    uint32_t n = 0;
    int s;
    for (s = 0; s < FX_SLOTS; s++)
        if ((slot_on >> s & 1u) && fx_ready(set.slot_fx[s]))
            n += 1u + (slot_ext[s] > 0.0f ? 3u : 0u);
    return n > 8u ? 8u : n;
}

static void header(uint32_t now)
{
    char t[16];
    int32_t x;
    cv_rect(0, 0, 240, 22, C_INK);
    x = px_text(5, 4, 2, "YANKI", C_GLASS);
    cv_text(x + 6, 5, &FONT_XS, BANK_NAME[bank], C_GLASS);
    {   /* the tempo: BPM and grid (the beat lights its dot) */
        float b = fx_beat();
        t[0] = 0;
        if (clk_ext)
            text_cat(t, "E");            /* (an outside clock leads) */
        {
            char n[12];
            tenths_text((int32_t)(tempo_now() * 10.0f + 0.5f), n);
            if (text_len(n) > 2u && n[text_len(n) - 1u] == '0' && n[text_len(n) - 2u] == '.')
                n[text_len(n) - 2u] = 0; /* (whole BPM: no .0) */
            text_cat(t, n);
        }
        text_cat(t, " ");
        text_cat(t, GRID_NAME[grid]);
        cv_text(122, 1, &FONT_XS, t, C_GLASS);
        if (b - fm_floorf(b) < 0.15f)
            cv_rect(115, 5, 4, 4, C_GLASS);
        t[0] = 0;                        /* the key, under it */
        text_cat(t, KEY_NAME[key_root]);
        text_cat(t, " ");
        text_cat(t, SCALE_SHORT[scale_i]);
        if (key_lock)
            text_cat(t, "*");
        cv_text(122, 11, &FONT_XS, t, C_GLASS);
    }
    if (note_now >= 0) {
        note_name(note_now, t);
        px_text(235 - px_w(2, t), 4, 2, t, C_GLASS);
    } else if ((now >> 9) & 1u) {
        cv_rect(228, 8, 6, 6, C_GLASS);  /* (alive) */
    }
}

static void synth_body(int32_t y0, uint32_t now)
{
    int i;
    char t[16];
    (void)now;
    t[0] = 0;
    text_cat(t, WAVE_NAME[st.wave]);
    cv_text(6, y0 + 1, &FONT_XS, t, C_INK);
    t[0] = 'O';
    t[1] = 'C';
    t[2] = 'T';
    t[3] = st.oct < 0 ? '-' : '+';
    t[4] = (char)('0' + (st.oct < 0 ? -st.oct : st.oct));
    t[5] = 0;
    cv_text(96, y0 + 1, &FONT_XS, t, C_INK);
    cv_text(160, y0 + 1, &FONT_XS, st.lfo_to ? (st.lfo_wave ? "LFO SQ>FLT" : "LFO TR>FLT") :
                                              (st.lfo_wave ? "LFO SQ>PIT" : "LFO TR>PIT"), C_INK);
    for (i = 0; i < NKNOB; i++) {
        int32_t x = 4 + (i % 4) * 59, y = y0 + 16 + (i / 4) * 50;
        int inv = ui.big == i && ui.big_bank == BANK_SYNTH && now < ui.big_until + 600u;
        uint16_t fg = inv ? C_GLASS : C_INK;
        if (inv)
            cv_rect(x - 1, y - 1, 56, 47, C_INK);
        else
            bar(x - 1, y - 1, 56, 47, 0.0f, C_INK);
        cv_text(x + 2, y + 1, &FONT_XS, KNOB_NAME[i], fg);
        knob_text(i, t);
        if (i == KN_PITCH) {             /* semitones big, the tenth small beside them (it fits the box) */
            char *dot = text_chr(t, '.');
            if (dot) {
                if (dot[1] != '0')       /* (a tenth: small, after the semitones) */
                    cv_text(x + 3 + px_w(2, "0") * (int32_t)(dot - t) + 2 * (int32_t)(dot - t), y + 22, &FONT_XS, dot,
                            fg);
                *dot = 0;
            }
            px_text(x + 3, y + 16, 2, t, fg);
        } else if (px_w(2, t) > 50) {    /* (a long division: the plain font) */
            cv_text(x + 3, y + 17, &FONT_S, t, fg);
        } else {
            px_text(x + 3, y + 16, 2, t, fg);
        }
        bar(x + 2, y + 36, 50, 6, i == KN_PITCH ? (knob[i] + 24.0f) / 48.0f : knob[i], fg);
    }
}

static void fx_body(int32_t y0, uint32_t now)
{
    int c, base = (bank - BANK_FXA) * 8;
    char t[16];
    cv_text(6, y0 + 1, &FONT_XS, bank == BANK_FXA ? "FREE: THEIR OWN TIME, ON THE GRID" : "TEMPO: ON THE BPM", C_INK);
    for (c = 0; c < 8; c++) {
        int slot = base + c, f = set.slot_fx[slot], ready = fx_ready(f);
        int32_t y = y0 + 15 + c * 13;
        int sel = ui.big == c && ui.big_bank == bank && now < ui.big_until + 600u;
        uint16_t fg = sel ? C_GLASS : C_INK;
        if (sel)
            cv_rect(2, y - 1, 236, 13, C_INK);
        t[0] = (char)('1' + c);
        t[1] = ' ';
        t[2] = 0;
        text_cat(t, FX_NAME[f]);
        cv_text(6, y, &FONT_XS, t, ready ? fg : (sel ? C_GLASS : C_SOFT));
        if (!ready) {
            cv_text(150, y, &FONT_XS, "-- SOON", sel ? C_GLASS : C_SOFT);
            continue;
        }
        cv_text(132, y, &FONT_XS, slot_ext[slot] > 0.0f ? "[!!]" : slot_on >> slot & 1u ? "[ON]" : "[--]", fg);
        int_text((int32_t)(slot_amt[slot] * 100.0f + 0.5f), t);
        cv_text(166, y, &FONT_XS, t, fg);
        bar(192, y + 3, 42, 6, slot_on >> slot & 1u ? fm_maxf(fx_activity(slot), 0.08f) : 0.0f, fg);
    }
}

static void big_body(int32_t y0)
{
    char t[16], u[16];
    const char *name, *what = "";
    float v;
    if (ui.big_bank == BANK_SYNTH) {
        name = KNOB_NAME[ui.big];
        knob_text(ui.big, t);
        v = ui.big == KN_PITCH ? (knob[KN_PITCH] + 24.0f) / 48.0f : knob[ui.big];
    } else {
        int slot = (ui.big_bank - BANK_FXA) * 8 + ui.big, f = set.slot_fx[slot];
        name = FX_NAME[f];
        what = FX_KNOB[f];
        int_text((int32_t)(slot_amt[slot] * 100.0f + 0.5f), t);
        v = slot_amt[slot];
    }
    px_text(120 - px_w(2, name) / 2, y0 + 8, 2, name, C_INK);
    px_text(120 - px_w(7, t) / 2, y0 + 34, 7, t, C_INK);
    bar(24, y0 + 92, 192, 10, v, C_INK);
    u[0] = 0;
    text_cat(u, what);
    cv_text(120 - text_w(&FONT_XS, u) / 2, y0 + 106, &FONT_XS, u, C_INK);
}

static void log_lines(int32_t y0, uint32_t lines)
{
    uint32_t i, n = log_count < lines ? log_count : lines;
    for (i = 0; i < n; i++) {
        const char *l = log_ln[(log_count - n + i) % LOG_N];
        cv_text(4, y0 + (int32_t)i * 13, &FONT_XS, ">", C_SOFT);
        cv_text(14, y0 + (int32_t)i * 13, &FONT_XS, l, i == n - 1u ? C_INK : C_SOFT);
    }
}

static void footer(int32_t y0)
{
    char t[16];
    cv_rect(0, y0, 240, 1, C_INK);
    t[0] = 0;
    text_cat(t, "VOL ");
    master_text(t + 4);
    cv_text(4, y0 + 3, &FONT_XS, t, C_INK);
    {
        int32_t p = (int32_t)(fv[FV_PAN] * 200.0f + 0.5f) - 100;
        cv_text(92, y0 + 3, &FONT_XS, p < -2 ? "PAN L" : p > 2 ? "PAN R" : "PAN C", C_INK);
    }
    t[0] = 'F';
    t[1] = 'D';
    t[2] = 'R';
    t[3] = ' ';
    t[4] = (char)('A' + fbank);
    t[5] = 0;
    cv_text(136, y0 + 3, &FONT_XS, t, C_INK);
    {   /* the audio's real load: how close the render is to its time */
        uint32_t c = plat_cpu_pct();
        t[0] = 0;
        text_cat(t, c >= 90u ? "CPU!" : "CPU ");
        int_text((int32_t)c, t + 4);
        text_cat(t, "%");
        cv_text(184, y0 + 3, &FONT_XS, t, C_INK);
        if (c >= 90u)
            cv_rect(182, y0 + 2, 56, 16, C_INK), cv_text(184, y0 + 3, &FONT_XS, t, C_GLASS);
    }
}

static void rings(int32_t cx, int32_t cy, int32_t grow)   /* the logo's echoes: rings, wider and fainter */
{
    int r, a;
    for (r = 4; r >= 1; r--) {
        int32_t rad = 24 + r * 22 + grow;
        uint16_t c = r > 2 ? C_TRACE : C_SOFT;
        for (a = 0; a < 120; a++) {
            float th = (float)a * (1.0f / 120.0f);
            cv_rect(cx + (int32_t)(fm_sin_turns((th) + 0.25f) * (float)rad) - 1,
                    cy + (int32_t)(fm_sin_turns(th) * (float)rad) - 1, 2, 2, c);
        }
    }
}

static void boot_draw(uint32_t t)        /* ~1.5 s: the rack's boot lines, then the logo with its echoes */
{
    static const char *const L[] = {"BOOT RACK 37 ...", "MEM 64K CHECK  OK", "FANS 5  SPIN UP", "CLOCK 44100  LOCK",
                                    "DELAY LINE  ARMED", "16 SLOTS  MAPPED", "LISTENING"};
    uint32_t i, n;
    cv_begin(240, 240, C_GLASS);
    if (t < 900u) {
        n = t / 120u + 1u;
        for (i = 0; i < n && i < 7u; i++)
            cv_text(8, 10 + (int32_t)i * 16, &FONT_XS, L[i], C_INK);
        if ((t >> 7) & 1u)
            cv_rect(8, 10 + (int32_t)(n < 7u ? n : 7u) * 16, 7, 12, C_INK);   /* (the cursor) */
    } else {
        rings(120, 112, (int32_t)((t - 900u) / 35u));
        px_text(120 - px_w(5, "YANKI") / 2, 112 - 17, 5, "YANKI", C_INK);
        cv_text(120 - text_w(&FONT_XS, "a mono synth that echoes") / 2, 200, &FONT_XS, "a mono synth that echoes",
                C_INK);
    }
    cv_blit(0, 0);
}

static void draw(uint32_t now)
{
    uint32_t idle = now - ui.last_touch > 8000u, gl = glitch_level();
    int big = ui.big >= 0 && now < ui.big_until;
    cv_begin(240, 240, C_GLASS);
    header(now);
    if (idle) {                          /* left alone 8 s: the terminal on the left, the scope on the right */
        log_lines(28, 14u);
        scope_box(140, 26, 98, 190);
    } else {
        if (big)
            big_body(26);
        else if (bank == BANK_SYNTH)
            synth_body(24, now);
        else
            fx_body(24, now);
        log_lines(150, 5u);              /* the terminal and the scope side by side at the bottom */
        scope_box(146, 146, 92, 70);
    }
    if (now < ui.msg_until && !big) {    /* a message: one line under the header, for a moment */
        char t[52];
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, "  ");
            text_cat(t, ui.msg[1]);
        }
        cv_rect(0, 22, 240, 15, C_INK);
        cv_text(6, 23, &FONT_XS, t, C_GLASS);
    }
    footer(240 - 20);
    if (gl)
        glitch(240, gl);
    cv_blit(0, 0);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_GLASS);
    ui.big = -1;
    ui.boot_ms = plat_ms();
    ui.last_touch = ui.boot_ms;
    ui.booted = 0u;
    ui.redraw = 1;
    log_put("yanki 0.6 up", "", "");
}

void app_frame(void)
{
    static uint32_t last_draw, last_idle_log, last_pkt_log;
    uint32_t now = plat_ms(), ev;
    input();
    if (!ui.booted) {
        uint32_t t = now - ui.boot_ms;
        if (t < 1600u) {
            if (now - last_draw >= 40u) {
                last_draw = now;
                boot_draw(t);
            }
            return;
        }
        ui.booted = 1u;
        ui.last_touch = now;
    }
    {   /* the audio near its limit: said, once in a while (nothing is turned off by itself) */
        static uint32_t last_cpu_log;
        if (plat_cpu_pct() >= 90u && now - last_cpu_log > 4000u) {
            last_cpu_log = now;
            log_num("cpu ", (int32_t)plat_cpu_pct(), "% overload");
        }
    }
    if (save_due && (int32_t)(now - save_due) >= 0) {   /* the tempo and the key, kept */
        save_due = 0u;
        set.bpm10 = (uint16_t)(bpm * 10.0f + 0.5f);
        set.grid = grid;
        set.key = key_root;
        set.scale = scale_i;
        set.lock = key_lock;
        settings_save();
    }
    {   /* the outside clock came or went: said */
        static uint8_t was_ext;
        if (clk_ext != was_ext) {
            was_ext = clk_ext;
            log_put(was_ext ? "clock ext locked" : "clock ext lost", "", "");
            app_say("CLOCK", was_ext ? "EXTERNAL" : "OWN");
            ui.redraw = 1;
        }
    }
    ev = fx_events();                    /* the faults the effects made, into the log */
    if (ev & FXE_UNDERRUN)
        log_num("underrun buf 0x", (int32_t)lrand(64u) + 16, "");
    if (ev & FXE_PACKET && now - last_pkt_log > 3000u) {   /* (one in a while: it drops many) */
        last_pkt_log = now;
        log_num("packet ", (int32_t)lrand(4000u), " lost");
    }
    if (ev & FXE_SAG)
        log_num("psu sag ", 9 + (int32_t)lrand(2u), "v");
    if (ev & FXE_EMI && !lrand(2u))
        log_put("emi on line 4", "", "");
    if (now - log_last_ms > (now - ui.last_touch > 8000u ? 700u : 2500u) && now - last_idle_log > 600u) {
        last_idle_log = now;
        log_idle();
    }
    if (ui.cal && now >= ui.msg_until)
        ui.msg_until = now + 1200u;
    if (now - last_draw >= 66u || (ui.redraw && now - last_draw >= 30u)) {   /* 15 a second, sooner on a touch */
        ui.redraw = 0;
        last_draw = now;
        draw(now);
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
    else if (!strcmp(what, "bank"))
        *got = bank;
    else if (!strcmp(what, "fbank"))
        *got = fbank;
    else if (!strcmp(what, "slot_on"))
        *got = slot_on;
    else if (!strncmp(what, "slotfx", 6))    /* slotfxN (1..16): the effect slot N holds */
        *got = set.slot_fx[(atoi(what + 6) + 15) % 16];
    else if (!strncmp(what, "slotamt", 7))   /* slotamtN: its amount x100 */
        *got = (int)(slot_amt[(atoi(what + 7) + 15) % 16] * 100.0f + 0.5f);
    else if (!strncmp(what, "slotext", 7))
        *got = slot_ext[(atoi(what + 7) + 15) % 16] > 0.0f;
    else if (!strncmp(what, "knob", 4))
        *got = (int)(knob[(atoi(what + 4) + 7) % 8] * 100.0f + (knob[(atoi(what + 4) + 7) % 8] < 0 ? -0.5f : 0.5f));
    else if (!strncmp(what, "fv", 2))        /* fvN (1..9): D.LEVEL CUTOFF PAN ENV DETUNE FXMIX RATE INT FB x100 */
        *got = (int)(fv_now((atoi(what + 2) + NFV - 1) % NFV) * 100.0f + 0.5f);
    else if (!strcmp(what, "held"))
        *got = (int)nheld;
    else if (!strcmp(what, "cal"))
        *got = ui.cal;
    else if (!strcmp(what, "pw_c"))
        *got = set.pw_c;
    else if (!strcmp(what, "runaway"))
        *got = ui.runaway;
    else if (!strcmp(what, "bpm"))           /* x10 */
        *got = (int)(bpm * 10.0f + 0.5f);
    else if (!strcmp(what, "grid"))
        *got = grid;
    else if (!strcmp(what, "key"))
        *got = key_root;
    else if (!strcmp(what, "scale"))
        *got = scale_i;
    else if (!strcmp(what, "lock"))
        *got = key_lock;
    else if (!strcmp(what, "ext"))
        *got = clk_ext;
    else if (!strcmp(what, "played"))
        *got = played;
    else if (!strcmp(what, "tempo"))         /* the BPM it plays at, whole */
        *got = (int)(tempo_now() + 0.5f);
    else if (!strcmp(what, "saved_bpm"))     /* x10, as kept */
        *got = set.bpm10;
    else if (!strcmp(what, "logs"))
        *got = (int)log_count;
    else
        return 0;
    return 1;
}
#endif
