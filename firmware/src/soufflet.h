/* SPDX-License-Identifier: GPL-3.0-only */
/* SOUFFLET's sound. Everything here runs in the audio interrupt (or is set up for it by the main loop).
 *
 *   THE BUTTONS    every key is a button with two notes: one when the bellows pushes, another when it pulls
 *                  (dinghy.c works out both for each key, the scale and the tuning in them: btn_p[]). The lowest
 *                  four keys are the left hand: two basses, two chords.
 *   THE BELLOWS    a position between closed and open (bx). Pushing closes it, pulling opens it; the air that is
 *                  left is the way still to go. The more notes, and the lower, the faster it goes (TANK: how big it
 *                  is). Near the end the pressure sags: the notes get quieter, flatter, duller (SAG), until nothing
 *                  is left and they die. A turn of the bellows gives back all the way it came.
 *   THE TURN       how the bellows turns round (BELLOWS): AIR (by itself, when the air runs out), BEAT (on a
 *                  pattern, with the tempo), KNOB (knob 4 on HOME is the bellows: its direction, its speed the
 *                  pressure), SEL (by hand only), LFO (with the LFO). SEL turns it in every mode; SEL held opens the
 *                  air valve: silence, and the bellows goes back to the middle. A turn takes TURN: the sound dips,
 *                  every held note changes to its other note at the bottom of the dip, and comes back.
 *   THE ENGINES    REED (a free reed: a sine that only lets air through near its top, a pulse that narrows and
 *                  brightens with BRIGHT and the pressure; CASSOTTO: the wooden chamber that rounds it), CUP (a
 *                  harmonica reed in cupped hands: two formants, VOWEL and HANDS), HAZE (the air itself sings: noise
 *                  through a resonance at the note, with soft partials; AIR, BLUR). REEDS: one reed a note, or
 *                  several, beating against each other (musette) or an octave apart.
 *   THE SPACE      a reverb and a tempo echo, in parallel after the reeds.
 *   THE LIMITER    last: a DC blocker, a peak limiter, a soft ceiling.
 *
 * Every number is an integer (no FPU): pitches in 1/256 semitone (Q8), levels Q15 (32768 = 1.0). The control rate is a
 * block of 16 frames; the voices run at the full 44.1 kHz. */
#include "soufflet_tables.h"

#define SUB 16u
#define Q15 32767
#define NV 8u                                   /* voices: a key is one (a chord: three) */
#define NB 27u                                  /* the keys, the buttons */
#define NR 3u                                   /* reeds a voice, at most */
#define LEFT_KEYS 4u                            /* the left hand: BASS, CHORD, BASS, CHORD */
#define ECHO_N 65536u                           /* 1.49 s */
#define BX_FULL (1 << 24)                       /* the bellows' whole travel */

#ifdef DINGHY_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t softq(int32_t v)          /* tanh-like, Q15 in (+-4.0 = +-131072) -> Q15 out (+-32767) */
{
    v = clampi(v, -131072, 131071) + 131072;
    uint32_t i = (uint32_t)v >> 8, f = (uint32_t)v & 255u;
    int32_t a = soft_tab[i], b = soft_tab[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 8);
}
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }   /* 0..65535 */
static uint32_t sq_isqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

static uint32_t pitch_inc(int32_t p)            /* a pitch (Q8 semitones) -> the phase step a 44.1 kHz frame */
{
    p = clampi(p, 0, 135 * 256);
    uint32_t oct = (uint32_t)p / 3072u, r = (uint32_t)p - oct * 3072u, i = r >> 2, f = r & 3u;
    uint32_t a = exp2_q30[i], ratio = a + (((exp2_q30[i + 1u] - a) * f) >> 2);
    return (uint32_t)(((uint64_t)INC_NOTE0 * ratio) >> 30) << oct;
}
static uint32_t pitch_hz_q8(int32_t p)          /* a pitch -> Hz (Q8) */
{
    p = clampi(p, 0, 127 * 256 + 255);
    uint32_t n = (uint32_t)p >> 8, f = (uint32_t)p & 255u;
    return (uint32_t)(((uint64_t)hz_q8[n] * exp2_q30[f >> 2]) >> 30);
}
static int32_t lpk_at(int32_t p)                /* a cutoff (Q8 pitch) -> a one-pole low-pass's coefficient (Q16) */
{
    p = clampi(p, 0, 136 * 256 - 1);
    uint32_t i = (uint32_t)p >> 6, f = (uint32_t)p & 63u;
    int32_t a = (int32_t)lp_k[i], b = (int32_t)lp_k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 6);
}
static int32_t svf_f(uint32_t hz)               /* a state-variable filter's frequency (Q15): 2 sin(pi f / fs) */
{
    if (hz > 7000u) hz = 7000u;
    int32_t x = (int32_t)(hz * 4669u / 1000u);  /* (2 pi f / fs, Q15) */
    return x - (int32_t)(((int64_t)x * x / 32768 * x / 32768) / 24);   /* (the sine's first correction) */
}

/* ============================================================================ the main loop's settings (published) */
enum { E_REED, E_CUP, E_HAZE, ENGINES };
static const char *const engine_names[ENGINES] = {"REED", "CUP", "HAZE"};
static const char *const timbre_names[ENGINES] = {"BRIGHT", "VOWEL", "AIR"};
static const char *const colour_names[ENGINES] = {"CASSOTTO", "HANDS", "BLUR"};
static const char *const chiff_names[ENGINES] = {"CHIFF", "SCOOP", "BREATH"};

/* REEDS: how many reeds a note has, and how they are tuned against each other (Q8 semitones). Beating reeds are the
 * accordion's musette: two or three reeds a few cents apart, the wetter the further */
enum { RD_DRY, RD_SWING, RD_MUSETTE, RD_WET, RD_LOW, RD_HIGH, RD_LMM, REED_SETS };
static const char *const reed_names[REED_SETS] = {"DRY", "SWING", "MUSETTE", "WET", "LOW OCTAVE", "HIGH OCTAVE", "L-M-M"};
static const struct { uint8_t n; int16_t at[NR]; uint8_t beats[NR]; } reed_sets[REED_SETS] = {
    {1, {0, 0, 0}, {0, 0, 0}},
    {2, {0, 13, 0}, {0, 1, 0}},                 /* SWING: +5 cents */
    {2, {0, 41, 0}, {0, 1, 0}},                 /* MUSETTE: +16 cents */
    {3, {-38, 0, 38}, {1, 0, 1}},               /* WET: -15, 0, +15 cents */
    {2, {-3072, 0, 0}, {0, 0, 0}},              /* LOW OCTAVE: a reed an octave under */
    {2, {0, 3072, 0}, {0, 0, 0}},               /* HIGH OCTAVE: the bandoneon's octave reed */
    {3, {-3072, 0, 31}, {0, 0, 1}},             /* L-M-M: low, middle, middle a little sharp */
};

/* BELLOWS: who turns it */
enum { BM_AIR, BM_BEAT, BM_KNOB, BM_SEL, BM_LFO, BELLOWS_MODES };
static const char *const bellows_names[BELLOWS_MODES] = {"AIR", "BEAT", "KNOB", "SEL", "LFO"};

/* BEAT: the turns as a pattern, in eighths (each a stretch of pushing or pulling; 0 ends it) */
#define BEATS 8u
static const char *const beat_names[BEATS] = {"EVERY BEAT", "2 BEATS", "EVERY BAR", "2 BARS", "3 + 1", "WALTZ 2 + 1",
                                              "3 + 3 + 2", "EIGHTHS"};
static const uint8_t beat_pat[BEATS][4] = {{2}, {4}, {8}, {16}, {6, 2}, {4, 2}, {3, 3, 2}, {1}};

enum { LT_SHAKE, LT_PITCH, LT_TIMBRE, LT_BEATING, LFO_TARGETS };
static const char *const lfo_target_names[LFO_TARGETS] = {"SHAKE", "PITCH", "TIMBRE", "BEATING"};
enum { LS_SINE, LS_TRIANGLE, LS_SQUARE, LS_RANDOM, LFO_SHAPES };
static const char *const lfo_shape_names[LFO_SHAPES] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};

enum { BP_TREBLE, BP_BASS, BP_CHORD };
static volatile int16_t btn_p[2][NB][3];        /* each key's notes, pushing [0] and pulling [1] (Q8), up to three */
static volatile uint8_t btn_nv[NB] = {1}, btn_part[NB];
static volatile uint32_t eng = E_REED, reed_set = RD_SWING;
static volatile int32_t timbre_q15 = 16000, colour_q15 = 16000, pull_tone = 0;
static volatile int32_t tank_step = 2000;       /* the bellows' way a block for one middle note (Q24 of BX_FULL) */
static volatile int32_t sag_q15 = 16000;        /* SAG: how far the notes sag at the end of the air */
static volatile uint32_t turn_blocks = 80, bellows_mode = BM_AIR, beat = 1;
static volatile int32_t chiff_lvl = 10000, left_lvl = 26000, chord_lvl = 20000, click_lvl = 8000, wheeze_lvl = 6000;
static volatile int32_t atk_step = 4000, rel_step = 400;
static volatile uint32_t lfo_inc, lfo_on_now;
static volatile int32_t lfo_depth_q15, lfo_target, lfo_shape;
static volatile int32_t rev_size_q15 = 16000, rev_mix_q15 = 9000;
static volatile int32_t echo_len = 22050, echo_fb_q15, echo_mix_q15;
static volatile int32_t level_q15 = 26000;
static volatile uint32_t fx_bpm = 120;

/* for the screen */
static volatile uint32_t dir_pub;               /* 0 pushing, 1 pulling */
static volatile int32_t bx_pub = BX_FULL / 2;   /* the bellows: 0 closed .. BX_FULL open */
static volatile int32_t avail_pub = Q15 / 2, sag_pub, press_pub, turn_pub;   /* Q15; turn_pub: the dip, 0 = none */
static volatile int32_t valve_pub;
static volatile uint32_t sounding_pub;          /* a bit a key that sounds */
static volatile int32_t out_lev_pub, lim_pub = Q15;
static volatile uint32_t lfo_ph_pub;
static volatile uint32_t turns_pub;             /* how many turns so far */

/* ======================================================================================= the notes (queue) */
enum { EV_OFF, EV_ON, EV_ALL_OFF, EV_TURN, EV_VALVE, EV_KNOB };
typedef struct { uint8_t type, note; int16_t val; } nev_t;
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void ev_send(uint8_t type, uint8_t note, int32_t val)   /* (the main loop) */
{
    if (nq_w - nq_r >= NQ) return;
    nev_t e = {type, note, (int16_t)val};
    nq[nq_w % NQ] = e;
    nq_w++;
}
static void note_send(uint8_t on, uint8_t note, int32_t pitch, int32_t vel)   /* (on 2 = all off) */
{
    (void)vel; (void)pitch;
    ev_send(on == 2u ? EV_ALL_OFF : on ? EV_ON : EV_OFF, note, 0);
}

/* a note (53 + the key, as the keys send it; MIDI in further out) -> its key, and the octaves past the keyboard */
#define NOTE0 53
static uint32_t note_key(int32_t note, int32_t *oct)
{
    int32_t r = note - NOTE0, o = 0;
    while (r < 0) { r += (int32_t)NB; o--; }
    while (r >= (int32_t)NB) { r -= (int32_t)NB; o++; }
    *oct = o;
    return (uint32_t)r;
}

/* ============================================================================================== the voices */
typedef struct {
    uint8_t note, slot, gate, key;
    int8_t oct, pad[3];
    uint32_t age;
    int32_t env, amp, chiff;
    uint32_t ph[NR], rnd;
    int32_t dc, lp1, lp2, f1l, f1b, f2l, f2b;
} voice_t;
static voice_t vo[NV];
static uint32_t vage;
static volatile uint32_t voice_cap = NV;        /* the voices in use: fewer when the chip runs short of time (dinghy.c) */
static int32_t click_amt;                       /* the buttons' clack, Q15, falling */

static void voice_on(uint8_t note, int32_t pitch, int32_t vel)
{
    (void)pitch; (void)vel;
    int32_t oct;
    uint32_t k = note_key(note, &oct), n = btn_nv[k];
    for (uint32_t i = 0; i < NV; i++) if (vo[i].note == note && vo[i].gate) vo[i].gate = 0;   /* (a key again: anew) */
    for (uint32_t s = 0; s < n && s < 3u; s++) {
        uint32_t best = 0, best_score = 0;
        for (uint32_t i = 0; i < voice_cap && i < NV; i++) {   /* a silent voice, else the quietest let-go one, else the
                                                                * oldest */
            voice_t *v = &vo[i];
            uint32_t score = !v->gate && v->amp < 40 ? 0xF0000000u : !v->gate ? 0x80000000u + (uint32_t)(Q15 - v->env) : vage - v->age;
            if (score > best_score) { best_score = score; best = i; }
        }
        voice_t *v = &vo[best];
        v->note = note; v->slot = (uint8_t)s; v->key = (uint8_t)k; v->oct = (int8_t)oct;
        v->gate = 1; v->age = ++vage; v->chiff = Q15;
        if (v->amp < 40) { v->env = 0; v->dc = v->lp1 = v->lp2 = v->f1l = v->f1b = v->f2l = v->f2b = 0; }
    }
    if (click_lvl) click_amt = Q15;
}
static void voice_off(uint8_t note)
{
    for (uint32_t i = 0; i < NV; i++) if (vo[i].note == note) vo[i].gate = 0;
}

/* ============================================================================================ the bellows */
static int32_t bx = BX_FULL / 2;                /* the position: 0 closed .. BX_FULL open */
static uint32_t dir;                            /* 0: pushing (closing), 1: pulling (opening) */
static int32_t turn_t = -1, turn_len = 80;      /* the turn under way (blocks into it), -1: none */
static int32_t knob_press, valve;
static uint32_t beat_acc, beat_tick, beat_seg = ~0u;
static int32_t lfo_dir_last = -1;

static void turn_start(void) { if (turn_t < 0) { turn_t = 0; turn_len = (int32_t)(turn_blocks < 2u ? 2u : turn_blocks); } }
static void turn_to(uint32_t d) { if (turn_t < 0 && d != dir) turn_start(); }

/* ---- the ARP (in the ISR: on the clock's ticks while it runs, else on its own grid at the tempo) */
enum { AP_UP, AP_DOWN, AP_UPDOWN, AP_RANDOM, AP_ORDER, ARP_PATTERNS };
static const char *const arp_pattern_names[ARP_PATTERNS] = {"UP", "DOWN", "UP DOWN", "RANDOM", "AS PLAYED"};
static const uint8_t arp_div[] = {24, 16, 12, 8, 6, 4, 3};      /* ticks of 24 a quarter */
static const char *const arp_rate_names[] = {"1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
#define ARP_RATES (sizeof arp_div)
#define ARP_FLIPS 4u
static const uint8_t arp_flip_every[ARP_FLIPS] = {0, 1, 2, 4};
static const char *const arp_flip_names[ARP_FLIPS] = {"OFF", "EVERY STEP", "EVERY 2", "EVERY 4"};
#define HELD_MAX 16u
static struct { uint8_t note[HELD_MAX]; int16_t pitch[HELD_MAX]; uint8_t n; } held_pub;   /* as played (main loop) */
static volatile uint32_t held_seq;
static volatile uint32_t arp_on, arp_pattern, arp_rate = 4, arp_octaves = 1, arp_flip;
#define ARP_GATE_Q8 170u
static uint32_t arp_pos, arp_rnd = 0x2545F491u, arp_grid, arp_last_clk = ~0u, arp_gate_left;
static uint8_t arp_note_on, arp_sounding;
static volatile int32_t arp_step_pub = -1;

static void arp_fire(void)
{
    uint8_t n = held_pub.n;
    if (arp_note_on) { voice_off(arp_sounding); arp_note_on = 0; }
    if (!n) return;
    uint8_t idx[HELD_MAX];                      /* the held keys, low to high (by their pushing note), or as played */
    for (uint8_t i = 0; i < n; i++) idx[i] = i;
    if (arp_pattern != AP_ORDER)
        for (uint8_t i = 1; i < n; i++) { uint8_t t = idx[i]; int8_t j = (int8_t)i - 1;
            while (j >= 0 && held_pub.pitch[idx[j]] > held_pub.pitch[t]) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = t; }
    uint32_t oct = arp_octaves ? arp_octaves : 1u, len = n * oct, i;
    switch (arp_pattern) {
    case AP_DOWN: i = len - 1u - arp_pos % len; break;
    case AP_UPDOWN: { uint32_t per = len > 1u ? 2u * len - 2u : 1u, p = arp_pos % per; i = p < len ? p : per - p; break; }
    case AP_RANDOM: i = rnd_next(&arp_rnd) % len; break;
    default: i = arp_pos % len; break;
    }
    uint32_t fe = arp_flip_every[arp_flip % ARP_FLIPS];
    if (fe && arp_pos && arp_pos % fe == 0u) turn_start();   /* FLIP: the bellows turns with the steps */
    arp_pos++;
    uint8_t k = idx[i % n];
    arp_sounding = (uint8_t)clampi(held_pub.note[k] + (int32_t)(i / n) * (int32_t)NB, 0, 127);   /* (an octave: the
                                                                                                  * keyboard again) */
    voice_on(arp_sounding, 0, 0);
    arp_note_on = 1;
    arp_step_pub = (int32_t)i;
}

/* ---- the SEQ: 32 steps, a key each (0 = a rest), played while the transport runs */
#define SEQ_MAX 32u
static struct { uint8_t note[SEQ_MAX]; uint8_t n; } seq;   /* (the main loop writes; the ISR reads) */
static volatile uint32_t seq_rate = 4, seq_gate_q8 = 160;
static volatile int32_t seq_step_pub = -1;
static uint8_t seq_note_on, seq_sounding;
static uint32_t seq_gate_left, seq_last_step = ~0u;

static void seq_arp_block(uint32_t n)
{
    uint32_t bpm = fx_bpm ? fx_bpm : 120u;
    uint32_t step_frames = 110250u * arp_div[arp_rate % ARP_RATES] / bpm;   /* 44100 x 60 / 24 / bpm x ticks */
    uint8_t tick = 0;
    if (clk_run) {
        uint32_t t = clk_tick / arp_div[arp_rate % ARP_RATES];
        if (t != arp_last_clk) { arp_last_clk = t; tick = 1; arp_grid = 0; } else arp_grid += n;
    } else {
        arp_last_clk = ~0u;
        arp_grid += n;
        if (arp_grid >= step_frames) { arp_grid -= step_frames; if (arp_grid >= step_frames) arp_grid = 0; tick = 1; }
    }
    static uint8_t had_notes;
    uint8_t notes = held_pub.n != 0 && arp_on;
    if (notes && !had_notes) { arp_pos = 0; arp_fire(); arp_gate_left = step_frames * ARP_GATE_Q8 >> 8; tick = 0; }
    if (!notes && had_notes && arp_note_on) { voice_off(arp_sounding); arp_note_on = 0; arp_step_pub = -1; }
    had_notes = notes;
    if (notes && tick) { arp_fire(); arp_gate_left = step_frames * ARP_GATE_Q8 >> 8; }
    if (arp_note_on) { if (arp_gate_left > n) arp_gate_left -= n; else { voice_off(arp_sounding); arp_note_on = 0; } }

    /* the SEQ */
    if (clk_run && seq.n) {
        uint32_t per = arp_div[seq_rate % ARP_RATES], abs = clk_tick / per, s = abs % seq.n;
        if (abs != seq_last_step) {
            seq_last_step = abs;
            if (seq_note_on) { voice_off(seq_sounding); seq_note_on = 0; }
            seq_step_pub = (int32_t)s;
            if (seq.note[s]) {
                seq_sounding = seq.note[s];
                voice_on(seq_sounding, 0, 0);
                seq_note_on = 1;
                seq_gate_left = 110250u * per / bpm * seq_gate_q8 >> 8;
            }
        }
        if (seq_note_on) { if (seq_gate_left > n) seq_gate_left -= n; else { voice_off(seq_sounding); seq_note_on = 0; } }
    } else {
        if (seq_note_on) { voice_off(seq_sounding); seq_note_on = 0; }
        seq_step_pub = -1;
        seq_last_step = ~0u;
    }
}

/* ============================================================================================== the LFO */
static uint32_t lfo_ph, lfo_rnd = 0x1234567u;
static int32_t lfo_hold, lfo_prev_half;
static int32_t lfo_value(uint32_t ph)           /* -32767 .. 32767 */
{
    switch (lfo_shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM:
        if ((int32_t)(ph >> 31) != lfo_prev_half) { lfo_prev_half = (int32_t)(ph >> 31); lfo_hold = (int32_t)rnd_next(&lfo_rnd) - 32768; }
        return lfo_hold;
    default: return sinq(ph);
    }
}

/* ============================================================================================== the engines
 * A voice's numbers for one block (worked out once a block), then one sample at a time. */
typedef struct {
    uint32_t inc[NR];
    uint8_t eng, nr, pad[2];
    int32_t thr, gain;                          /* the reed: where it opens (Q15 of its swing), the level after */
    int32_t k;                                  /* REED: the cassotto's low-pass (Q16); CUP: the dry part's */
    int32_t f1, f2, q, fg;                      /* CUP: the formants; HAZE: f1 its resonance, q, fg the noise's level */
    int32_t tone, air;                          /* HAZE: the tone's and the air's part */
    int32_t chiff;                              /* the onset's noise (Q15) */
    int32_t amp0, amp_step;
} vblock_t;

/* the vowels (F1, F2 in Hz): OO, OH, AH, EH, EE */
static const uint16_t vowel_f[5][2] = {{300, 870}, {420, 800}, {730, 1090}, {530, 1840}, {280, 2250}};

static void voice_setup(vblock_t *vb, voice_t *v, uint32_t e, int32_t pitch, int32_t timbre, int32_t colour, int32_t amp,
                        uint32_t rs, int32_t beating)
{
    timbre = clampi(timbre, 0, Q15);
    colour = clampi(colour, 0, Q15);
    vb->eng = (uint8_t)e;
    rs %= REED_SETS;
    vb->nr = reed_sets[rs].n;
    for (uint32_t r = 0; r < vb->nr; r++) {
        int32_t at = reed_sets[rs].at[r];
        if (reed_sets[rs].beats[r]) at = at + mul15(at, beating);   /* (the LFO on BEATING: the reeds further apart) */
        vb->inc[r] = pitch_inc(pitch + at);
    }
    int32_t note = pitch >> 8;
    /* the reed: it lets air through only near the top of its swing. THR: how near (0: half the time, round; up to
     * 0.9: short pulses, bright and buzzy), less for the high notes (they would only alias) */
    int32_t thr = e == E_CUP ? 15000 + timbre / 6 : e == E_REED ? mul15(timbre, 29491) : 0;
    int32_t top = clampi(32767 - (note - 48) * 450, 8000, 29491);
    thr = clampi(thr, 0, top);
    vb->thr = thr;
    uint32_t ratio = (uint32_t)(((uint32_t)32767u << 15) / (uint32_t)(32767 - thr));   /* (the louder the narrower:
                                                                                         * by the square root) */
    int32_t g = (int32_t)(sq_isqrt(ratio) * 181u);
    static const int32_t per_reeds[NR + 1] = {0, 32767, 24000, 19500};
    vb->gain = mul15(g, per_reeds[vb->nr]);
    switch (e) {
    case E_REED:                                /* CASSOTTO: the chamber: from open (60 semitones over the note) to
                                                 * a dark, woody 8 */
        vb->k = lpk_at(pitch + 8 * 256 + (int32_t)(((int64_t)(Q15 - colour) * 52 * 256) >> 15));
        break;
    case E_CUP: {                               /* VOWEL along OO OH AH EH EE; HANDS: closed (dark, low) .. open */
        int32_t pos = timbre * 4, i = pos >> 15, f = pos & 32767;
        if (i >= 4) { i = 3; f = 32767; }
        int32_t f1 = vowel_f[i][0] + (int32_t)(((int64_t)(vowel_f[i + 1][0] - vowel_f[i][0]) * f) >> 15);
        int32_t f2 = vowel_f[i][1] + (int32_t)(((int64_t)(vowel_f[i + 1][1] - vowel_f[i][1]) * f) >> 15);
        int32_t hands = 18000 + mul15(colour, 14767);   /* (closed hands: the formants 0.55 as high) */
        vb->f1 = svf_f((uint32_t)mul15(f1, hands));
        vb->f2 = svf_f((uint32_t)mul15(f2, hands));
        vb->q = 5000 + mul15(Q15 - colour, 3000);
        vb->k = lpk_at(pitch + 12 * 256 + (int32_t)(((int64_t)colour * 40 * 256) >> 15));
        break;
    }
    default: {                                  /* HAZE: AIR, the noise's part; BLUR, the resonance from narrow to wide */
        uint32_t hz = pitch_hz_q8(pitch) >> 8;
        if (hz < 30u) hz = 30u;
        vb->f1 = svf_f(hz);
        vb->q = 700 + mul15(colour, 9000);      /* (Q from ~47 to ~3.4) */
        uint32_t nbw = (uint32_t)((((uint64_t)hz * (uint32_t)vb->q * 4669u) >> 15) / 1000u);   /* (the noise it lets
                                                                                       * through: pi f q / fs, Q16) */
        if (nbw < 40u) nbw = 40u;
        vb->fg = (int32_t)(((uint32_t)65536u * 256u) / sq_isqrt(nbw << 16) );   /* (1 / sqrt of it, Q8) */
        vb->air = timbre;
        vb->tone = Q15 - mul15(timbre, 26000);
        break;
    }
    }
    vb->chiff = mul15(v->chiff, chiff_lvl);
    vb->amp0 = v->amp;
    vb->amp_step = (amp - v->amp) / (int32_t)SUB;
    v->amp = amp;
}

static inline int32_t voice_sample(const vblock_t *vb, voice_t *v)
{
    if (vb->eng == E_HAZE) {
        /* the air through a resonance at the note, and soft partials over it (the first reed's: the others plain) */
        int32_t nz = (int32_t)rnd_next(&v->rnd) - 32768;
        v->ph[0] += vb->inc[0];
        int32_t tone = sinq(v->ph[0]) + (sinq(v->ph[0] * 2u) >> 2) + (sinq(v->ph[0] * 3u) >> 3);
        for (uint32_t r = 1; r < vb->nr; r++) { v->ph[r] += vb->inc[r]; tone += sinq(v->ph[r]); }
        if (vb->nr > 1u) tone = tone * 2 / (int32_t)(vb->nr + 1u);
        int32_t x = (nz + ((nz * (vb->chiff >> 4)) >> 11)) >> 4;   /* (in at 1/16: the resonance stays in 32 bits) */
        v->f1l += (vb->f1 * v->f1b) >> 15;
        int32_t hp = x - v->f1l - ((vb->q * v->f1b) >> 15);
        v->f1b += (vb->f1 * hp) >> 15;
        v->f1b = clampi(v->f1b, -120000, 120000);
        int32_t b1 = (vb->q * v->f1b) >> 15;    /* (a second stage at the same place: the skirts twice as steep) */
        v->f2l += (vb->f1 * v->f2b) >> 15;
        int32_t hp2 = b1 - v->f2l - ((vb->q * v->f2b) >> 15);
        v->f2b += (vb->f1 * hp2) >> 15;
        v->f2b = clampi(v->f2b, -120000, 120000);
        int32_t band = ((((vb->q * v->f2b) >> 15) * vb->fg) >> 4) * 3 / 2;
        band = clampi(band, -60000, 60000);
        return mul15(tone, vb->tone) + mul15(band, vb->air);
    }
    /* the reed(s): a sine that only counts near its top: a pulse, positive only (the DC goes) */
    int32_t src = 0;
    for (uint32_t r = 0; r < vb->nr; r++) {
        v->ph[r] += vb->inc[r];
        int32_t f = sinq(v->ph[r]) - vb->thr;
        if (f > 0) src += f;
    }
    src = (src * (vb->gain >> 4)) >> 11;      /* (gain Q15 / 16: no 64-bit multiply in here) */
    v->dc += (src - v->dc) >> 8;
    int32_t x = src - v->dc;
    if (vb->chiff > 16) x += (((int32_t)rnd_next(&v->rnd) - 32768) * (vb->chiff >> 4)) >> 12;
    if (vb->eng == E_REED) {
        v->lp1 += ((x - v->lp1) >> 4) * (vb->k >> 4) >> 8;   /* (k Q16, in two halves: 32 bits enough) */
        v->lp2 += ((v->lp1 - v->lp2) >> 4) * (vb->k >> 4) >> 8;
        return v->lp2 * 3 / 2;
    }
    /* CUP: two formants and a little of the reed itself, through the hands (in at 1/4: all in 32 bits) */
    int32_t xq = x >> 2;
    v->f1l += (vb->f1 * v->f1b) >> 15;
    int32_t h1 = xq - v->f1l - ((vb->q * v->f1b) >> 15);
    v->f1b += (vb->f1 * h1) >> 15;
    v->f2l += (vb->f2 * v->f2b) >> 15;
    int32_t h2 = xq - v->f2l - ((vb->q * v->f2b) >> 15);
    v->f2b += (vb->f2 * h2) >> 15;
    v->f1b = clampi(v->f1b, -65000, 65000);
    v->f2b = clampi(v->f2b, -65000, 65000);
    v->lp1 += ((x - v->lp1) >> 4) * (vb->k >> 4) >> 8;
    return ((((vb->q * v->f1b) >> 15) + (((vb->q * v->f2b) >> 15) * 3 >> 2)) * 4 + (v->lp1 >> 1)) * 7 / 4;
}

/* ============================================================================================== the space */
#define RV_C 4u
#define RV_A 4u
static const uint16_t rv_comb_len[RV_C] = {3203, 3407, 2957, 3613};
static const uint16_t rv_ap_len[RV_A] = {556, 441, 579, 337};
static int16_t rv_comb[RV_C][4096] POOL;
static int16_t rv_ap[RV_A][1024] POOL;
static uint32_t rv_w;
static int32_t rv_lp[RV_C];
static int16_t echo_buf[ECHO_N] POOL;
static uint32_t echo_w;
static int32_t echo_lp;

static inline int32_t allpass(uint32_t i, int32_t x)
{
    uint32_t L = rv_ap_len[i];
    int32_t d = rv_ap[i][(rv_w - L) & 1023u];
    int32_t v = x + (d >> 1);
    rv_ap[i][rv_w & 1023u] = (int16_t)clampi(v, -32767, 32767);
    return d - (v >> 1);
}

/* ================================================================================================ the block */
static int32_t out_dc[2], lim_env;
static int32_t click_lp1, click_lp2, wz_lp, wz_lp2;
static uint32_t click_rnd = 0x7F4A7C15u, wz_rnd = 0x51A11u;

static void soufflet_block(int32_t *out, uint32_t frames)
{
    /* ---- the events from the main loop */
    while (nq_r != nq_w) {
        nev_t e = nq[nq_r % NQ];
        nq_r++;
        switch (e.type) {
        case EV_ON: voice_on(e.note, 0, 0); break;
        case EV_OFF: voice_off(e.note); break;
        case EV_TURN: turn_start(); break;
        case EV_VALVE: valve = e.val; break;
        case EV_KNOB:                           /* KNOB: right opens the bellows (pull), left closes it (push) */
            if (bellows_mode == BM_KNOB && e.val) {
                turn_to(e.val > 0 ? 1u : 0u);
                knob_press = clampi(knob_press + (e.val < 0 ? -e.val : e.val) * 7000, 0, Q15 + 6000);
            }
            break;
        default: for (uint32_t i = 0; i < NV; i++) vo[i].gate = 0; break;
        }
    }

    for (uint32_t b = 0; b < frames; b += SUB) {
        uint32_t n = frames - b < SUB ? frames - b : SUB;
        seq_arp_block(n);

        /* ---- the LFO */
        lfo_ph += lfo_inc * n;
        lfo_ph_pub = lfo_ph;
        int32_t raw = lfo_value(lfo_ph);
        int32_t lfo = lfo_on_now ? mul15(raw, lfo_depth_q15) : 0;
        int32_t shake = Q15, vib = 0, tim = 0, beating = 0;
        switch (lfo_target) {
        case LT_SHAKE: shake = clampi(Q15 - ((lfo_on_now ? lfo_depth_q15 : 0) - lfo) / 2, 0, Q15); break;
        case LT_PITCH: vib = (lfo * 64) >> 15; break;              /* (a quarter of a semitone either way) */
        case LT_TIMBRE: tim = lfo >> 1; break;
        default: beating = lfo * 3; break;                         /* (the beating reeds up to 4x as far apart) */
        }

        /* ---- who turns the bellows */
        switch (bellows_mode) {
        case BM_BEAT: {                         /* on the pattern's stretches, with the tempo (the clock's, running) */
            uint32_t t;
            if (clk_run) t = clk_tick;
            else { beat_acc += n * (fx_bpm ? fx_bpm : 120u); while (beat_acc >= 110250u) { beat_acc -= 110250u; beat_tick++; } t = beat_tick; }
            const uint8_t *p = beat_pat[beat % BEATS];
            uint32_t L = 0;
            for (uint32_t i = 0; i < 4u && p[i]; i++) L += p[i];
            uint32_t e8 = (t / 12u) % (L ? L : 1u), seg = 0, acc = 0;
            for (uint32_t i = 0; i < 4u && p[i]; i++) { acc += p[i]; if (e8 < acc) { seg = i; break; } }
            seg += (t / 12u) / (L ? L : 1u) * 4u;
            if (seg != beat_seg) { if (beat_seg != ~0u) turn_start(); beat_seg = seg; }
            break;
        }
        case BM_LFO: { int32_t d = raw < 0; if (d != lfo_dir_last) { turn_to((uint32_t)d); lfo_dir_last = d; } break; }
        default: beat_seg = ~0u; lfo_dir_last = -1; break;
        }
        if (bellows_mode == BM_KNOB) knob_press -= knob_press >> 10;   /* (KNOB: the push fades, ~0.4 s, unless turned) */

        /* ---- the turn: down, the other notes, up again */
        int32_t tg = Q15;
        if (turn_t >= 0) {
            int32_t half = turn_len / 2 > 0 ? turn_len / 2 : 1;
            turn_t++;
            if (turn_t == half) { dir ^= 1u; turns_pub++; for (uint32_t i = 0; i < NV; i++) if (vo[i].gate && vo[i].chiff < Q15 / 2) vo[i].chiff = Q15 / 2; }
            tg = turn_t < half ? Q15 - turn_t * Q15 / half : (turn_t - half) * Q15 / (turn_len - half > 0 ? turn_len - half : 1);
            tg = mul15(tg, tg);
            if (turn_t >= turn_len) turn_t = -1;
        }
        turn_pub = turn_t >= 0 ? Q15 - tg : 0;

        /* ---- the air that is left, and the sag at its end */
        int32_t avail = (dir ? BX_FULL - bx : bx) >> 9;            /* Q15 */
        int32_t zone = 9830, s = avail < zone ? (zone - avail) * Q15 / zone : 0;   /* (the last 30 %) */
        int32_t sag = mul15(s, sag_q15);
        int32_t vol_sag = Q15 - mul15(sag, 25000);
        if (avail < 500) vol_sag = mul15(vol_sag, avail * 65);    /* (the very end: nothing comes) */
        int32_t pitch_sag = -mul15(sag, 160);                      /* (SAG 100 %: 60 cents flat at the end) */
        int32_t bright_sag = mul15(sag, 20000);
        int32_t base = bellows_mode == BM_KNOB ? clampi(knob_press, 0, Q15) : Q15;
        if (valve) base = 0;
        int32_t press = mul15(mul15(mul15(base, tg), vol_sag), shake);
        press_pub = press; sag_pub = s; avail_pub = avail; valve_pub = valve;

        /* ---- the voices: their envelopes, their notes, the air they take */
        int32_t load = 0;
        uint32_t snd = 0;
        vblock_t vb[NV];
        uint8_t live[NV];
        int32_t tmb = timbre_q15 + (dir ? pull_tone : 0) + tim - bright_sag;
        if (bellows_mode == BM_KNOB) tmb += (knob_press - Q15) >> 2;   /* (pressed hard: brighter) */
        int32_t ch_fall = eng == E_REED ? 29660 : eng == E_CUP ? 31430 : 32220;   /* (the onset: 25, 60, 150 ms) */
        for (uint32_t i = 0; i < NV; i++) {
            voice_t *v = &vo[i];
            if (i >= voice_cap) { v->gate = 0; v->env -= 2000; if (v->env < 0) v->env = 0; }   /* (short of time: it goes) */
            if (v->gate) { v->env += atk_step; if (v->env > Q15) v->env = Q15; }
            else { v->env -= rel_step; if (v->env < 0) v->env = 0; }
            int32_t p = btn_p[dir][v->key][v->slot] + v->oct * 3072 + pitch_sag + vib;
            if (eng == E_CUP) p -= mul15(mul15(v->chiff, chiff_lvl), 384);   /* (SCOOP: up from below, 1.5 semitones) */
            uint32_t part = btn_part[v->key];
            int32_t lvl = part == BP_BASS ? left_lvl : part == BP_CHORD ? chord_lvl : 21000;
            int32_t a = mul15(mul15(v->env, press), lvl);
            if (!v->env && !v->amp) { live[i] = 0; continue; }
            live[i] = 1;
            voice_setup(&vb[i], v, eng, p, tmb, colour_q15, a, reed_set, beating);
            v->chiff = mul15(v->chiff, ch_fall);
            if (v->env > 2000) {
                snd |= 1u << v->key;
                int32_t flow = clampi(256 + (15360 - p) / 36, 100, 520);   /* (the low notes take more air) */
                load += mul15(v->env, flow);
            }
        }
        sounding_pub = snd;
        /* the bellows moves as the air goes */
        if (valve) bx += (BX_FULL / 2 - bx) >> 8;
        else if (load) {
            int32_t d = mul15((load * tank_step) >> 8, mul15(base, tg));
            bx = clampi(bx + (dir ? d : -d), 0, BX_FULL);
            if (bellows_mode == BM_AIR && avail < 650 && turn_t < 0) turn_start();   /* AIR: it turns by itself */
        }
        bx_pub = bx;
        dir_pub = dir;

        /* the air's own noise: a wheeze, louder as it runs out (and the valve wide open) */
        int32_t wz = valve ? mul15(wheeze_lvl + 6000, 20000) : load ? mul15(mul15(wheeze_lvl, press), 2000 + mul15(s, 26000)) : 0;

        int32_t rsize = rev_size_q15, rmix = rev_mix_q15;
        int32_t rfb = 22938 + (int32_t)(((int64_t)rsize * 8520) >> 15);
        int32_t rdamp = 9000 + (int32_t)(((int64_t)(Q15 - rsize) * 12000) >> 15);
        uint32_t rlen[RV_C];
        for (uint32_t c = 0; c < RV_C; c++) rlen[c] = 900u + (uint32_t)(((uint64_t)(rv_comb_len[c] - 900u) * (uint32_t)rsize) >> 15);
        uint32_t elen = (uint32_t)clampi(echo_len, 64, (int32_t)ECHO_N - 4);
        int32_t efb = echo_fb_q15, emix = echo_mix_q15, lvl = level_q15;
        int32_t cl = click_amt, cv = click_lvl;

        for (uint32_t s2 = 0; s2 < n; s2++) {
            int32_t sum = 0;
            for (uint32_t i = 0; i < NV; i++) {
                if (!live[i]) continue;
                int32_t a = vb[i].amp0 + vb[i].amp_step * (int32_t)s2;
                sum += mul15(voice_sample(&vb[i], &vo[i]), a);
            }
            /* the buttons' clack: a short burst, filtered to a wooden tick */
            if (cl > 8) {
                int32_t nz = (int32_t)rnd_next(&click_rnd) - 32768;
                click_lp1 += (nz - click_lp1) >> 1;
                click_lp2 += (click_lp1 - click_lp2) >> 4;
                sum += mul15(click_lp1 - click_lp2, mul15(cl, cv)) * 2;
                cl = mul15(cl, 31000);          /* (gone in ~3 ms) */
            } else cl = 0;
            if (wz) {
                int32_t nz = (int32_t)rnd_next(&wz_rnd) - 32768;
                wz_lp += (nz - wz_lp) >> 3;
                wz_lp2 += (wz_lp - wz_lp2) >> 6;
                sum += mul15(wz_lp - wz_lp2, wz);
            }
            int32_t dry = (sum * 12) >> 5;
            /* the reverb */
            int32_t rin = dry >> 2, racc = 0;
            for (uint32_t c = 0; c < RV_C; c++) {
                int32_t d = rv_comb[c][(rv_w - rlen[c]) & 4095u];
                rv_lp[c] += (int32_t)(((int64_t)(d - rv_lp[c]) * (Q15 - rdamp)) >> 15);
                rv_comb[c][rv_w & 4095u] = (int16_t)clampi(rin + mul15(rv_lp[c], rfb), -32767, 32767);
                racc += d;
            }
            racc >>= 1;
            int32_t rl = allpass(1, allpass(0, racc)), rr = allpass(3, allpass(2, racc));
            rv_w++;
            /* the echo */
            int32_t e = echo_buf[(echo_w - elen) & (ECHO_N - 1u)] * 2;
            echo_lp += (e - echo_lp) >> 2;
            e = echo_lp;
            echo_buf[echo_w & (ECHO_N - 1u)] = (int16_t)(softq(dry + mul15(e, efb)) >> 1);
            echo_w++;
            int32_t o[2];
            int32_t wet_e = mul15(e, emix);
            o[0] = dry + mul15(rl, rmix) * 2 + wet_e;
            o[1] = dry + mul15(rr, rmix) * 2 + wet_e;
            int32_t pk = 0;
            for (uint32_t c = 0; c < 2u; c++) {
                o[c] = mul15(o[c], lvl);
                out_dc[c] += o[c] - (out_dc[c] >> 9);
                o[c] -= out_dc[c] >> 9;
                int32_t a = o[c] < 0 ? -o[c] : o[c];
                if (a > pk) pk = a;
            }
            if (pk > lim_env) lim_env += (pk - lim_env) >> 1; else lim_env -= lim_env >> 12;
            int32_t lg = lim_env > 12000 ? (int32_t)(393216000u / (uint32_t)lim_env) : Q15;
            for (uint32_t c = 0; c < 2u; c++) {
                int32_t v = mul15(o[c], lg);
                out[2u * (b + s2) + c] += mul15(softq(v * 2), 16000);
            }
        }
        click_amt = cl;
        /* ---- once in a while: the levels */
        static uint32_t win;
        win += n;
        if (win >= 2048u) {
            win = 0;
            out_lev_pub = lim_env;
            lim_pub = lim_env > 12000 ? (int32_t)(393216000u / (uint32_t)lim_env) : Q15;
        }
    }
}
