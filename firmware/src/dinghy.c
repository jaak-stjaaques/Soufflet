/* SPDX-License-Identifier: GPL-3.0-only */
/* SOUFFLET: an FM-1 firmware on Dinghy. A synth played like a bisonoric bellows instrument (a diatonic accordion, a
 * concertina, a harmonica): every key is a button with two notes, one when the bellows pushes, another when it pulls.
 * The air is limited: the more notes, the faster it runs out, and the notes sag, until the bellows turns round. Here
 * it can turn by itself, on a rhythm, by a knob or by the LFO, so held chords flip between two harmonies on their own.
 *
 *   HOME  INSTRUMENT (7 kinds), TUNING (each one's own), BELLOWS (who turns it: AIR, BEAT, KNOB, SEL, LFO), TANK
 *         (how much air; with BELLOWS KNOB, knob 4 is the bellows)
 *   EDIT  three pages (EDIT again, or SELECT): REEDS (ENGINE, two of its own, REEDS), BELLOWS (TANK, SAG, PULL TONE,
 *         BEAT), HANDS (LEFT, CHORDS, CLICK, WHEEZE)
 *   ENV   ATTACK, RELEASE, TURN (how long the bellows takes to turn), CHIFF (the engine's onset)
 *   FX    SPACE, REVERB, ECHO TIME, ECHO
 *   LFO   TARGET, RATE, DEPTH, SHAPE. LFO again: on / off
 *   ARP   PATTERN, RATE, RANGE, FLIP (the bellows turns with the steps). ARP again: on / off, hold: LATCH
 *   SEQ   32 steps of keys, and MOTION (4 lanes of recorded knob moves). RATE, GATE, LENGTH, MOTION
 *   GLO   KEY, SCALE, SCALE ON / OFF, PURE (GLO again: TEMPO, CONCERT, MIDI CH, SYNC)
 *   SEL   turn the bellows now. Hold it: the air valve (silence, and the bellows goes back to the middle)
 *   SELECT the EDIT page.  ALGORITHM the engine.  PRESETS the sounds.  SAVE into a USER slot
 *
 * The files: soufflet.h (the buttons, the bellows, the engines, the space, the limiter; the audio interrupt),
 * scale.h (the scales), this file (the instruments and their tunings, the keys, the sounds, the motion lanes, the
 * pages). platform.c and the kit_*.h are Dinghy's. */
#include <stdint.h>
#define APP_NAME "SOUFFLET"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 150u)
#define BACKUP_TAG0 'S'
#define BACKUP_TAG1 'F'
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "kit_clock.h"
#include "soufflet.h"
#include "scale.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
static void midi_cc(uint32_t n, uint32_t v);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#define MIDI_CC(n, v) midi_cc(n, v)
#include "kit_midi.h"

static void app_audio(int32_t *out, uint32_t frames)
{
#ifndef DINGHY_HOST
    uint32_t t0 = fm1_ticks();
#endif
    clock_audio(frames);
    soufflet_block(out, frames);
#ifndef DINGHY_HOST
    /* the time it took: over 55 % of the budget (22.7 us a frame), a voice fewer; under 30 % for a while, one more */
    uint32_t dt = fm1_ticks() - t0, budget = frames * 544u;
    static uint32_t calm;
    if (dt > budget * 55u / 100u) { if (voice_cap > 4u) voice_cap--; calm = 0; }
    else if (dt < budget * 30u / 100u) { if (++calm > 64u && voice_cap < NV) { voice_cap++; calm = 0; } }
    else calm = 0;
#endif
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (out[i] * (vol >> 2)) >> 13;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings
 * How you play, not the sound: the key, the scale, the tempo... SAVE keeps them with the MIDI settings. */
#define LONG_MS 700u
#define VALVE_MS 250u                           /* SEL held this long: the air valve */
#define SET_VER 1u
static struct {
    uint8_t ver, ch, sync_int, tempo, key, scale, snap, pure;
    int8_t octave, concert;                     /* OCT- / OCT+; CONCERT: the whole instrument, in cents */
    uint8_t pad[2];
} set = {SET_VER, 0, 0, 100, 0, 0, 1, 0, 0, 0, {0, 0}};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static const char *const pc_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* ---------------------------------------------------------------------------------------------- the instruments
 * The FM-1's keys are the buttons: the white keys the outer row, the black keys the inner row, the lowest four (F3,
 * F#3, G3, G#3) the left hand: BASS, CHORD, BASS, CHORD. Every row is built as the bisonoric instruments are: pushing
 * gives the home chord's notes up the row, pulling the notes in between, most of them the chord that leads home. So
 * any keys held together fit, and a turn of the bellows flips them between "away" and "home".
 *   ROWS     one row (the inner row: the same, an octave down), or two rows a fourth or a fifth apart (the second in
 *            the next key: the instrument plays in two keys), or a semitone apart (B/C: every note)
 *   TUNINGS  each instrument's own: its key and its rows; the harmonica's: the holes that are retuned
 * These are the instruments' ideas, not copies of any one instrument: makers and players differ. */
#define R2_OCT (-128)                           /* the inner row: the outer one an octave down */
enum { M_PADDY = 1, M_COUNTRY = 2, M_MAKER = 4, M_HELPERS = 8 };
typedef struct {
    const char *name;
    uint8_t instr, key;
    int8_t row2;                                /* the inner row's key, semitones from the outer's (or R2_OCT) */
    uint8_t mods;
} tuning_t;
typedef struct {
    const char *name, *from;
    uint8_t minor, eng, reeds, tank, bright, colour;
} instr_t;
enum { I_MELODEON, I_CLUB, I_TRIKITI, I_ORGELI, I_ANGLO, I_HARP, I_BANDO, INSTRS };
static const instr_t instrs[INSTRS] = {
    {"MELODEON", "LOUISIANA", 0, E_REED, RD_SWING, 62, 56, 40},
    {"CLUB", "GERMANY", 0, E_REED, RD_MUSETTE, 66, 50, 50},
    {"TRIKITI", "BASQUE COUNTRY", 0, E_REED, RD_DRY, 56, 70, 64},
    {"ORGELI", "SWITZERLAND", 0, E_REED, RD_LMM, 70, 40, 30},
    {"ANGLO", "ENGLAND", 0, E_REED, RD_DRY, 46, 48, 56},
    {"HARP", "BOHEMIA", 0, E_CUP, RD_DRY, 42, 50, 60},
    {"BANDO", "BUENOS AIRES", 1, E_REED, RD_HIGH, 80, 40, 34},
};
#define TUNINGS 21u
#define TUNINGS_MAX 4u
static const tuning_t tunings[TUNINGS] = {
    /*  name             instrument  key  inner row  */
    {"C", I_MELODEON, 0, R2_OCT, 0},
    {"D", I_MELODEON, 2, R2_OCT, 0},
    {"G", I_MELODEON, 7, R2_OCT, 0},
    {"A", I_MELODEON, 9, R2_OCT, 0},
    {"C/F", I_CLUB, 0, 5, M_HELPERS},
    {"G/C", I_CLUB, 7, 5, M_HELPERS},
    {"B/C", I_CLUB, 11, 1, 0},
    {"G/C", I_TRIKITI, 7, 5, 0},
    {"F/Bb", I_TRIKITI, 5, 5, 0},
    {"B/ES", I_ORGELI, 10, 5, 0},
    {"A/D", I_ORGELI, 9, 5, 0},
    {"C/G", I_ANGLO, 0, 7, 0},
    {"G/D", I_ANGLO, 7, 7, 0},
    {"Bb/F", I_ANGLO, 10, 7, 0},
    {"RICHTER", I_HARP, 0, R2_OCT, 0},
    {"PADDY RICHTER", I_HARP, 0, R2_OCT, M_PADDY},
    {"COUNTRY", I_HARP, 0, R2_OCT, M_COUNTRY},
    {"MELODY MAKER", I_HARP, 0, R2_OCT, M_MAKER},
    {"TANGO A", I_BANDO, 9, 5, 0},
    {"TANGO D", I_BANDO, 2, 5, 0},
    {"TANGO E", I_BANDO, 4, 5, 0},
};
static uint8_t instr_tunings(uint8_t instr)     /* how many tunings an instrument has */
{
    uint8_t n = 0;
    for (uint32_t i = 0; i < TUNINGS; i++) n += tunings[i].instr == instr;
    return n;
}
static const tuning_t *tuning_of(uint8_t instr, uint8_t k)   /* the instrument's k-th tuning */
{
    for (uint32_t i = 0; i < TUNINGS; i++) if (tunings[i].instr == instr && !k--) return &tunings[i];
    return &tunings[0];
}

/* a row, low to high: what pushing gives (the home chord's notes), what pulling gives (the notes between). Semitones
 * from the tonic. The middle ten of the major row are the 10-hole harmonica's (blow C E G ..., draw D G B ...) and the
 * one-row melodeon's; the minor row is the same with the minor third and the leading tone (bandoneon: i and V7) */
#define ROW1 14u
#define ROW2 9u
static const int8_t row_major[2][ROW1] = {{-17, -12, -8, -5, 0, 4, 7, 12, 16, 19, 24, 28, 31, 36},
                                          {-13, -10, -5, -1, 2, 7, 11, 14, 17, 21, 23, 26, 29, 33}};
static const int8_t row_minor[2][ROW1] = {{-17, -12, -9, -5, 0, 3, 7, 12, 15, 19, 24, 27, 31, 36},
                                          {-13, -10, -5, -1, 2, 7, 11, 14, 17, 20, 23, 26, 29, 32}};
/* the keys from F3: the outer row is the white keys from A3, the inner row the black keys from A#3 */
static const uint8_t row1_key[ROW1] = {4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t row2_key[ROW2] = {5, 8, 10, 13, 15, 17, 20, 22, 25};
static const uint8_t key_black[NB] = {0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0};

/* the layout: each key's notes, pushing and pulling (semitones from the tonic; three for a chord) */
static int8_t lay[2][NB][3];
static uint8_t lay_n[NB], lay_part[NB];
static int32_t wrap_in(int32_t s, int32_t lo) { while (s < lo) s += 12; while (s >= lo + 12) s -= 12; return s; }
static void triad(int8_t *t, int32_t root, int32_t minor, int32_t lo)   /* a triad, its root in [lo, lo + 12) */
{
    root = wrap_in(root, lo);
    t[0] = (int8_t)root; t[1] = (int8_t)(root + (minor ? 3 : 4)); t[2] = (int8_t)(root + 7);
}
static void layout_build(const tuning_t *t)
{
    const instr_t *in = &instrs[t->instr % INSTRS];
    int8_t r[2][ROW1];
    for (uint32_t d = 0; d < 2u; d++)
        for (uint32_t i = 0; i < ROW1; i++) r[d][i] = (in->minor ? row_minor : row_major)[d][i];
    for (uint32_t i = 0; i < ROW1; i++) {       /* the harmonica's retuned holes */
        if ((t->mods & (M_PADDY | M_MAKER)) && r[0][i] == 7) r[0][i] = 9;   /* blow 3: G -> A */
        if ((t->mods & (M_COUNTRY | M_MAKER)) && r[1][i] == 17) r[1][i] = 18;   /* draw 5: F -> F# */
        if ((t->mods & M_MAKER) && r[1][i] == 29) r[1][i] = 30;   /* draw 9: F -> F# */
    }
    for (uint32_t k = 0; k < NB; k++) { lay_n[k] = 1; lay_part[k] = BP_TREBLE; }
    for (uint32_t i = 0; i < ROW1; i++) for (uint32_t d = 0; d < 2u; d++) lay[d][row1_key[i]][0] = r[d][i];
    int32_t o2 = t->row2;
    if (o2 != R2_OCT && o2 > 6) o2 -= 12;       /* (a fifth up: a fourth down, to stay in the same range) */
    for (uint32_t j = 0; j < ROW2; j++)
        for (uint32_t d = 0; d < 2u; d++)
            lay[d][row2_key[j]][0] = (int8_t)(o2 == R2_OCT ? r[d][j + 3] - 12 : r[d][j + 2] + o2);
    if (t->mods & M_HELPERS) {                  /* the club's helper buttons: the notes the two rows lack */
        lay[0][row2_key[0]][0] = -11; lay[1][row2_key[0]][0] = -9;   /* C# / D# */
        lay[0][row2_key[1]][0] = -4;  lay[1][row2_key[1]][0] = -2;   /* G# / A# */
    }
    /* the left hand: BASS (the home note / the note that leads home), CHORD (the home chord / its dominant), then the
     * same for the inner row's key (one row: the subdominant / the second) */
    int32_t mi = in->minor;
    lay[0][0][0] = -24; lay[1][0][0] = -17;
    lay_part[0] = BP_BASS;
    triad(lay[0][1], 0, mi, -12);
    if (mi) { lay[1][1][0] = -13; lay[1][1][1] = -10; lay[1][1][2] = -7; }   /* (V7, no root: B D F) */
    else triad(lay[1][1], 7, 0, -17);
    int32_t b2 = o2 == R2_OCT ? 5 : o2, b2p = o2 == R2_OCT ? 2 : o2 + 7;
    lay[0][2][0] = (int8_t)wrap_in(b2, -24); lay[1][2][0] = (int8_t)wrap_in(b2p, -24);
    lay_part[2] = BP_BASS;
    triad(lay[0][3], b2, mi, -15);
    triad(lay[1][3], b2p, o2 == R2_OCT ? 1 : 0, -15);
    lay_n[1] = lay_n[3] = 3;
    lay_part[1] = lay_part[3] = BP_CHORD;
}
static uint16_t layout_steps(void)              /* every note the layout has, as a scale (TYPE'S OWN) */
{
    uint16_t m = 0;
    for (uint32_t k = 0; k < NB; k++) for (uint32_t d = 0; d < 2u; d++) for (uint32_t i = 0; i < lay_n[k]; i++) m |= (uint16_t)(1u << ((lay[d][k][i] + 120) % 12));
    return m;
}

/* PURE: each degree of the key as a pure interval (5-limit; the minor 7th 9:5), in cents */
static const int8_t pure_cents[12] = {0, 12, 4, 16, -14, -2, -10, 2, 14, -16, 18, -12};

static void scale_apply(void)
{
    scale_select(set.scale);
    scale_now.transpose = (int8_t)set.key;
}

static int32_t finish_pitch(int32_t p)          /* PURE and CONCERT */
{
    int32_t pc = (((p + 128) >> 8) - (SCALE_BASE + set.key) + 1200) % 12;
    if (set.pure) p += pure_cents[pc] * 256 / 100;
    return p + set.concert * 256 / 100;
}
static int32_t tonic_note(void) { return 60 + set.key - (set.key > 5u ? 12 : 0) + 12 * set.octave; }   /* F#3 .. F4 */
/* a layout note -> the pitch that sounds: SCALE ON, the nearest note of the scale; SCALE OFF, the layout as it is */
static int32_t sound_pitch(int32_t semis)
{
    int32_t n = tonic_note() + semis;
    if (!set.snap) return finish_pitch(n * 256);
    return finish_pitch(scale_step_pitch(scale_note_step(n)));
}

/* ---------------------------------------------------------------------------------------------- the sound
 * Every setting of a sound is one byte in pat.v[]: the pages, SAVE, the motion lanes all work on it by number. */
enum {
    PR_INSTR = 0, PR_TUNING, PR_BELLOWS, PR_TANK,
    PR_ENG, PR_TIMBRE, PR_COLOUR, PR_REEDS,
    PR_SAG, PR_PULLTONE, PR_BEAT,
    PR_LEFT, PR_CHORDS, PR_CLICK, PR_WHEEZE,
    PR_ATK, PR_REL, PR_TURN, PR_CHIFF,
    PR_SPACE, PR_REVERB, PR_ECHO_TIME, PR_ECHO,
    PR_LFO_TGT, PR_LFO_RATE, PR_LFO_DEPTH, PR_LFO_SHAPE, PR_LFO_ON,
    PR_ARP_PAT, PR_ARP_RATE, PR_ARP_OCT, PR_ARP_FLIP, PR_ARP_ON, PR_ARP_LATCH,
    NPARAM
};
static const char *const echo_time_names[] = {"1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"};
static const uint16_t echo_quarters_q8[] = {64, 128, 192, 256, 384, 512};
#define ECHO_TIMES 6u
typedef struct { uint8_t lo, hi, step; } pdef_t;
static const pdef_t pdef[NPARAM] = {
    {0, INSTRS - 1, 1}, {0, TUNINGS_MAX - 1, 1}, {0, BELLOWS_MODES - 1, 1}, {0, 100, 2},
    {0, ENGINES - 1, 1}, {0, 100, 2}, {0, 100, 2}, {0, REED_SETS - 1, 1},
    {0, 100, 2}, {0, 100, 2}, {0, BEATS - 1, 1},
    {0, 100, 2}, {0, 100, 2}, {0, 100, 2}, {0, 100, 2},
    {0, 100, 2}, {0, 100, 2}, {0, 100, 2}, {0, 100, 2},
    {0, 100, 2}, {0, 100, 2}, {0, ECHO_TIMES - 1, 1}, {0, 100, 2},
    {0, LFO_TARGETS - 1, 1}, {0, 100, 2}, {0, 100, 2}, {0, LFO_SHAPES - 1, 1}, {0, 1, 1},
    {0, ARP_PATTERNS - 1, 1}, {0, ARP_RATES - 1, 1}, {1, 3, 1}, {0, ARP_FLIPS - 1, 1}, {0, 1, 1}, {0, 1, 1},
};
static uint8_t param_discrete(uint8_t id) { return pdef[id].hi - pdef[id].lo < 25u; }

typedef struct { uint8_t v[NPARAM]; uint8_t pad[48 - NPARAM]; } patch_t;
static patch_t pat;

static const uint8_t defaults[NPARAM] = {
    I_MELODEON, 0, BM_AIR, 62,
    E_REED, 56, 40, RD_SWING,
    50, 50, 1,
    70, 56, 30, 20,
    16, 24, 30, 30,
    40, 24, 3, 0,
    LT_SHAKE, 60, 30, LS_SINE, 0,
    AP_UP, 4, 1, 0, 0, 0,
};

#define FACTORY 8u
#define USERS 8u
static const char *const factory_names[FACTORY] = {
    "FIRST BREATH", "BAYOU WALTZ", "KITCHEN SESSION", "PANDERO", "ALPINE PASS", "MORRIS SIDE", "FRONT PORCH", "MILONGA FOG"
};
/* a factory sound: the defaults, then these settings changed (number, value; 0xFF ends it). Its INSTRUMENT brings the
 * instrument's engine, reeds and tank first, then the rest */
static const uint8_t factory_diff[FACTORY][44] = {
    {0xFF},
    {PR_INSTR, I_MELODEON, PR_TUNING, 0, PR_REEDS, RD_WET, PR_BELLOWS, BM_BEAT, PR_BEAT, 5, PR_SPACE, 50, PR_REVERB, 28,
     PR_TIMBRE, 62, 0xFF},
    {PR_INSTR, I_CLUB, PR_TUNING, 2, PR_BELLOWS, BM_BEAT, PR_BEAT, 0, PR_TIMBRE, 60, PR_TURN, 20, 0xFF},
    {PR_INSTR, I_TRIKITI, PR_TUNING, 0, PR_BELLOWS, BM_BEAT, PR_BEAT, 7, PR_TURN, 10, PR_ECHO, 22, PR_ECHO_TIME, 2,
     PR_CLICK, 50, 0xFF},
    {PR_INSTR, I_ORGELI, PR_TUNING, 0, PR_SPACE, 70, PR_REVERB, 34, PR_LFO_ON, 1, PR_LFO_TGT, LT_SHAKE, PR_LFO_RATE, 50,
     PR_LFO_DEPTH, 20, 0xFF},
    {PR_INSTR, I_ANGLO, PR_TUNING, 0, PR_BELLOWS, BM_SEL, PR_ARP_ON, 1, PR_ARP_FLIP, 2, PR_ARP_PAT, AP_UPDOWN, PR_ARP_RATE, 4,
     PR_TIMBRE, 64, 0xFF},
    {PR_INSTR, I_HARP, PR_TUNING, 0, PR_TIMBRE, 40, PR_COLOUR, 40, PR_CHIFF, 60, PR_LFO_ON, 1, PR_LFO_TGT, LT_TIMBRE,
     PR_LFO_RATE, 56, PR_LFO_DEPTH, 50, PR_LEFT, 40, PR_CHORDS, 44, PR_SPACE, 30, PR_REVERB, 18, 0xFF},
    {PR_INSTR, I_BANDO, PR_TUNING, 0, PR_ENG, E_HAZE, PR_TIMBRE, 40, PR_COLOUR, 30, PR_BELLOWS, BM_LFO, PR_LFO_RATE, 22,
     PR_SPACE, 90, PR_REVERB, 50, PR_ATK, 40, PR_REL, 50, PR_TURN, 60, PR_ECHO, 24, PR_ECHO_TIME, 4, 0xFF},
};

static struct { uint32_t magic; patch_t user[USERS]; } store;
#define PRESET_MAGIC 0x31465553u                /* "SUF1" */
#define PRESET_BLOB 0u
static uint8_t preset, last_user = FACTORY;

static void preset_name(uint8_t p, char *b)
{
    if (p < FACTORY) { put_str(b, factory_names[p]); return; }
    put_str(b, "USER ");
    b[5] = (char)('1' + p - FACTORY);
    b[6] = 0;
}

static int patch_ok(const patch_t *s)           /* a sound read from flash, checked value by value */
{
    for (uint32_t i = 0; i < NPARAM; i++) if (s->v[i] < pdef[i].lo || s->v[i] > pdef[i].hi) return 0;
    return s->v[PR_TUNING] < instr_tunings(s->v[PR_INSTR]);
}

static void instr_into(patch_t *p, uint8_t instr)   /* a new instrument: its first tuning, its engine, reeds, tank */
{
    instr %= INSTRS;
    const instr_t *in = &instrs[instr];
    p->v[PR_INSTR] = instr;
    p->v[PR_TUNING] = 0;
    p->v[PR_ENG] = in->eng;
    p->v[PR_REEDS] = in->reeds;
    p->v[PR_TANK] = in->tank;
    p->v[PR_TIMBRE] = in->bright;
    p->v[PR_COLOUR] = in->colour;
}

static void factory_patch(uint8_t i, patch_t *p)
{
    for (uint32_t k = 0; k < sizeof p->pad; k++) p->pad[k] = 0;
    for (uint32_t k = 0; k < NPARAM; k++) p->v[k] = defaults[k];
    const uint8_t *d = factory_diff[i % FACTORY];
    uint8_t instr = I_MELODEON;
    for (uint32_t k = 0; k + 1u < sizeof factory_diff[0] && d[k] != 0xFF; k += 2) if (d[k] == PR_INSTR) instr = d[k + 1];
    instr_into(p, instr);
    for (uint32_t k = 0; k + 1u < sizeof factory_diff[0] && d[k] != 0xFF; k += 2)
        if (d[k] < NPARAM && d[k] != PR_INSTR) p->v[d[k]] = d[k + 1];
}

static uint16_t tuning_sent = 0xFFFF;
static void preset_load(uint8_t p)
{
    if (p >= FACTORY + USERS) p = 0;
    preset = p;
    patch_t next;
    if (p < FACTORY) factory_patch(p, &next);
    else { next = store.user[p - FACTORY]; if (!patch_ok(&next)) factory_patch(p % FACTORY, &next); }
    pat = next;
    if (p >= FACTORY) last_user = p;
}

static void presets_init(void)
{
    if (blob_load(PRESET_BLOB, &store, sizeof store) < 0 || store.magic != PRESET_MAGIC) {
        store.magic = PRESET_MAGIC;
        for (uint32_t i = 0; i < USERS; i++) factory_patch((uint8_t)i, &store.user[i]);
    }
    for (uint32_t i = 0; i < USERS; i++) if (!patch_ok(&store.user[i])) factory_patch((uint8_t)i, &store.user[i]);
}

static void held_publish(void);
static const tuning_t *tuning_now(void) { return tuning_of(pat.v[PR_INSTR], pat.v[PR_TUNING]); }
/* the instrument or the tuning changed (by hand, a sound, a motion lane): the key, the layout and TYPE'S OWN follow */
static void tuning_follow(void)
{
    uint16_t now = (uint16_t)(pat.v[PR_INSTR] << 4 | pat.v[PR_TUNING]);
    if (now == tuning_sent) return;
    tuning_sent = now;
    const tuning_t *t = tuning_now();
    set.key = t->key;
    layout_build(t);
    scales[0].steps = layout_steps();
    scale_apply();
    held_publish();
}

static void midi_program(uint32_t p) { preset_load((uint8_t)(p % (FACTORY + USERS))); }

static void glo_key(uint8_t note)               /* a key on the GLO page: the new KEY (every key's notes move with it) */
{
    set.key = (uint8_t)(note % 12u);
    scale_apply();
    held_publish();
}

/* ------------------------------------------------------------------------------------- the derived settings */
static uint32_t blocks_of(uint32_t ms) { uint32_t b = ms * 2756u / 1000u; return b ? b : 1u; }
static uint32_t lfo_mhz(void)                   /* 0.02 .. 10 Hz, in thousandths */
{
    uint32_t e = pat.v[PR_LFO_RATE] * 9u * 768u / 100u, oct = e / 768u;
    return ((20u * (exp2_q30[e % 768u] >> 14)) >> 16) << oct;
}
static uint32_t bpm_now(void) { uint32_t b = (clock_bpm10() + 5u) / 10u; return b < 30u ? 30u : b > 300u ? 300u : b; }
static uint32_t tank_ms(void) { return time_ms[69u + pat.v[PR_TANK] * 31u / 100u]; }   /* 1.5 .. 20 s, a chord */
static uint32_t turn_ms(void) { return time_ms[pat.v[PR_TURN] * 49u / 100u]; }         /* 5 .. 290 ms */
static const uint8_t seq_div_ix[] = {2, 4, 6};  /* SEQ RATE: 1/8, 1/16, 1/32 (arp_div's) */
static const char *const seq_rate_names[] = {"1/8", "1/16", "1/32"};
enum { MO_OFF, MO_HALF, MO_ONE, MO_DOUBLE, MO_BACK, MOTION_SPEEDS };
static const char *const motion_names[MOTION_SPEEDS] = {"OFF", "HALF", "AS RECORDED", "DOUBLE", "BACKWARDS"};
static struct { uint8_t rate, gate, motion, pad; } seqset = {1, 60, MO_ONE, 0};
static uint32_t echo_samples(void)
{
    uint32_t s = 2646000u / bpm_now() * echo_quarters_q8[pat.v[PR_ECHO_TIME] % ECHO_TIMES] >> 8;
    return s > ECHO_N - 8u ? ECHO_N - 8u : s;
}
static int32_t key_pitch(uint32_t d, uint32_t k, uint32_t i) { return sound_pitch(lay[d & 1u][k % NB][i % 3u]); }

static void sound_publish(void)
{
    tuning_follow();
    static uint32_t pitched = ~0u;              /* the keys' notes: worked out again only when something they hang on moves */
    uint32_t sig = (uint32_t)set.key | (uint32_t)set.scale << 4 | (uint32_t)set.snap << 10 | (uint32_t)set.pure << 11 |
                   (uint32_t)(uint8_t)set.concert << 12 | (uint32_t)(set.octave + 4) << 20 | (uint32_t)tuning_sent << 23;
    if (sig != pitched) {
        pitched = sig;
        for (uint32_t k = 0; k < NB; k++) {
            for (uint32_t d = 0; d < 2u; d++)
                for (uint32_t i = 0; i < 3u; i++) btn_p[d][k][i] = (int16_t)key_pitch(d, k, i < lay_n[k] ? i : 0);
            btn_nv[k] = lay_n[k];
            btn_part[k] = lay_part[k];
        }
        held_publish();
    }
    eng = pat.v[PR_ENG];
    timbre_q15 = pat.v[PR_TIMBRE] * 327;
    colour_q15 = pat.v[PR_COLOUR] * 327;
    reed_set = pat.v[PR_REEDS];
    pull_tone = ((int32_t)pat.v[PR_PULLTONE] - 50) * 330;
    tank_step = (int32_t)(2029000u / tank_ms());
    sag_q15 = pat.v[PR_SAG] * 327;
    turn_blocks = blocks_of(turn_ms());
    bellows_mode = pat.v[PR_BELLOWS];
    beat = pat.v[PR_BEAT];
    chiff_lvl = pat.v[PR_CHIFF] * 327;
    left_lvl = pat.v[PR_LEFT] * 327;
    chord_lvl = pat.v[PR_CHORDS] * 300;
    click_lvl = pat.v[PR_CLICK] * 327;
    wheeze_lvl = pat.v[PR_WHEEZE] * 327;
    atk_step = (int32_t)(32767u / blocks_of(time_ms[pat.v[PR_ATK] * 70u / 100u]));
    rel_step = (int32_t)(32767u / blocks_of(time_ms[pat.v[PR_REL] * 80u / 100u]));
    if (!atk_step) atk_step = 1;
    if (!rel_step) rel_step = 1;
    lfo_inc = lfo_mhz() * 97392u / 1000u;
    lfo_on_now = pat.v[PR_LFO_ON];
    lfo_depth_q15 = pat.v[PR_LFO_DEPTH] * 327;
    lfo_target = pat.v[PR_LFO_TGT];
    lfo_shape = pat.v[PR_LFO_SHAPE];
    rev_size_q15 = pat.v[PR_SPACE] * 327;
    rev_mix_q15 = pat.v[PR_REVERB] * 327;
    echo_len = (int32_t)echo_samples();
    echo_mix_q15 = pat.v[PR_ECHO] * 327;
    echo_fb_q15 = 6000 + pat.v[PR_ECHO] * 180;
    level_q15 = 20000;
    arp_on = pat.v[PR_ARP_ON];
    arp_pattern = pat.v[PR_ARP_PAT];
    arp_rate = pat.v[PR_ARP_RATE];
    arp_octaves = pat.v[PR_ARP_OCT];
    arp_flip = pat.v[PR_ARP_FLIP];
    seq_rate = seq_div_ix[seqset.rate % 3u];
    seq_gate_q8 = seqset.gate * 256u / 100u;
    fx_bpm = bpm_now();
}

/* ---------------------------------------------------------------------------------------------- playing
 * The keys and MIDI go to the voices (ARP off) or into the held list the ARP plays from (ARP on). A note is the key
 * (53 + its number: F3 + k), wherever OCT- / OCT+ sits: the octave is in the key's notes. */
static uint8_t held_note[HELD_MAX], held_n;
static uint8_t rec_on;
enum { SEL_REEDS, SEL_BELLOWS, SEL_HANDS, EDIT_PAGES };
static uint8_t sel = 0;                         /* the EDIT page (SELECT) */
static const char *const part_names[EDIT_PAGES] = {"REEDS", "BELLOWS", "HANDS"};

static int32_t note_pitch(uint8_t note, uint32_t d)   /* a note's first pitch, pushing (d 0) or pulling (d 1) */
{
    int32_t oct;
    uint32_t k = note_key(note, &oct);
    return btn_p[d & 1u][k][0] + oct * 3072;
}
static void held_publish(void)
{
    held_pub.n = 0;
    for (uint8_t i = 0; i < held_n; i++) { held_pub.note[i] = held_note[i]; held_pub.pitch[i] = (int16_t)note_pitch(held_note[i], 0); }
    held_pub.n = held_n;
    held_seq++;
}
static void held_add(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++) if (held_note[i] == note) return;
    if (held_n < HELD_MAX) held_note[held_n++] = note;
    held_publish();
}
static void held_remove(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++)
        if (held_note[i] == note) { for (uint8_t j = i; j + 1u < held_n; j++) held_note[j] = held_note[j + 1u]; held_n--; break; }
    held_publish();
}

static uint8_t down_map[128 / 8];
static uint32_t down_count(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) for (uint8_t b = down_map[i]; b; b &= (uint8_t)(b - 1u)) n++;
    return n;
}
static void arp_take(uint8_t on, uint8_t note)
{
    uint8_t was_down = (down_map[note / 8u] >> (note % 8u)) & 1u;
    if (on && pat.v[PR_ARP_LATCH] && !down_count()) { held_n = 0; held_publish(); }
    if (on) down_map[note / 8u] |= (uint8_t)(1u << (note % 8u));
    else down_map[note / 8u] &= (uint8_t)~(1u << (note % 8u));
    if (on) held_add(note);
    else if (was_down && !pat.v[PR_ARP_LATCH]) held_remove(note);
}
static void arp_unlatch(void)
{
    uint8_t keep[HELD_MAX], n = 0;
    for (uint8_t i = 0; i < held_n; i++) if ((down_map[held_note[i] / 8u] >> (held_note[i] % 8u)) & 1u) keep[n++] = held_note[i];
    for (uint8_t i = 0; i < n; i++) held_note[i] = keep[i];
    held_n = n;
    held_publish();
}

static uint8_t midi_sent[128];                  /* MIDI out: the note sent for a key (the one sounding when pressed) */
static uint32_t keys_down;                      /* the keys held on the panel (the screen) */
static void seq_record(uint8_t note);
static void play(uint8_t on, uint8_t note)      /* a key or MIDI, through the ARP when it is on */
{
    uint32_t ch_out = midi_out_ch();
    note &= 127u;
    if (on) { midi_sent[note] = (uint8_t)clampi((note_pitch(note, dir_pub) + 128) >> 8, 0, 127); midi_send(0x90u | ch_out, midi_sent[note], 100u); }
    else midi_send(0x80u | ch_out, midi_sent[note], 0);
    if (pat.v[PR_ARP_ON]) arp_take(on, note);
    else note_send(on, note, 0, 0);
    if (on && rec_on) seq_record(note);
}

static void all_off(void)
{
    held_n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) down_map[i] = 0;
    held_publish();
    note_send(2, 0, 0, 0);
}

static const char *message;
static uint32_t message_at;
static void say(const char *text) { message = text; message_at = fm1_ms; }

/* ---------------------------------------------------------------------------------------------------- SEQ */
static uint8_t rec_fresh;
static void seq_record(uint8_t note)
{
    if (clk_run && seq.n && seq_step_pub >= 0) { seq.note[seq_step_pub % seq.n] = note; return; }
    if (rec_fresh) { seq.n = 0; rec_fresh = 0; }
    if (seq.n < SEQ_MAX) { seq.note[seq.n] = note; seq.n++; }
}

/* ---------------------------------------------------------------------------------------------- MOTION
 * Four lanes, each one setting's moves over the loop (the SEQ's length, or two bars with no SEQ): 64 points, played
 * back in straight lines between them (a setting of a few choices: from choice to choice). A knob turned with REC on
 * and PLAY running is written into a lane (its own, or a free one); turned without REC, the lane lets go of it until
 * the loop comes round again. */
#define LANES 4u
#define PTS 64u
static struct { uint8_t id, suspended, pad[2]; uint8_t pt[PTS]; } lane[LANES] = {{0xFF}, {0xFF}, {0xFF}, {0xFF}};
static uint8_t writing = 0xFF;
static uint32_t writing_at, write_last;
static int32_t motion_pos_prev = -1;

static uint32_t motion_loop_ticks(void) { return seq.n ? seq.n * (uint32_t)arp_div[seq_rate % ARP_RATES] : 192u; }
static int32_t motion_pos(void)
{
    if (!clk_run || seqset.motion == MO_OFF) return -1;
    uint32_t L = motion_loop_ticks(), t = clk_tick;
    if (seqset.motion == MO_HALF) L *= 2u;
    if (seqset.motion == MO_DOUBLE) t *= 2u;
    int32_t p = (int32_t)((t % L) * PTS * 256u / L);
    return seqset.motion == MO_BACK ? (int32_t)(PTS * 256u) - 1 - p : p;
}
static uint32_t lanes_used(void) { uint32_t n = 0; for (uint32_t i = 0; i < LANES; i++) n += lane[i].id != 0xFF; return n; }

static void motion_touch(uint8_t id, uint8_t before)
{
    int32_t pos = motion_pos();
    uint32_t i;
    for (i = 0; i < LANES; i++) if (lane[i].id == id) break;
    if (!(rec_on && pos >= 0)) {
        if (i < LANES && pos >= 0) lane[i].suspended = 1;
        return;
    }
    if (i == LANES) {
        for (i = 0; i < LANES; i++) if (lane[i].id == 0xFF) break;
        if (i == LANES) { say("MOTION: 4 LANES FULL (HOLD REC: CLEAR)"); return; }
        lane[i].id = id;
        for (uint32_t k = 0; k < PTS; k++) lane[i].pt[k] = before;
    }
    if (writing != i) write_last = (uint32_t)pos >> 8;
    writing = (uint8_t)i;
    writing_at = fm1_ms;
    lane[i].suspended = 0;
}

static void motion_clear(void)
{
    for (uint32_t i = 0; i < LANES; i++) { lane[i].id = 0xFF; lane[i].suspended = 0; }
    writing = 0xFF;
}

static void motion_poll(uint32_t now)
{
    int32_t pos = motion_pos();
    if (pos < 0) { writing = 0xFF; motion_pos_prev = -1; return; }
    uint8_t wrapped = motion_pos_prev >= 0 && (seqset.motion == MO_BACK ? pos > motion_pos_prev : pos < motion_pos_prev);
    motion_pos_prev = pos;
    if (wrapped) for (uint32_t i = 0; i < LANES; i++) lane[i].suspended = 0;
    if (writing != 0xFF && (!rec_on || now - writing_at > 500u)) writing = 0xFF;
    uint32_t at = (uint32_t)pos >> 8;
    if (writing != 0xFF) {
        uint8_t v = pat.v[lane[writing].id];
        uint32_t k = write_last;
        for (uint32_t n = 0; n < PTS && k != at; n++) { k = seqset.motion == MO_BACK ? (k + PTS - 1u) % PTS : (k + 1u) % PTS; lane[writing].pt[k] = v; }
        lane[writing].pt[at] = v;
        write_last = at;
    }
    for (uint32_t i = 0; i < LANES; i++) {
        if (lane[i].id == 0xFF || lane[i].suspended || i == writing) continue;
        int32_t a = lane[i].pt[at], b = lane[i].pt[(at + 1u) % PTS], f = pos & 255;
        if (seqset.motion == MO_BACK) b = lane[i].pt[(at + PTS - 1u) % PTS], f = 255 - f;
        int32_t v = a + (((b - a) * f + 128) >> 8);
        if (param_discrete(lane[i].id)) v = f < 128 ? a : b;
        uint8_t id = lane[i].id;
        pat.v[id] = (uint8_t)clampi(v, pdef[id].lo, pdef[id].hi);
        if (id == PR_INSTR || id == PR_TUNING)  /* (a lane on the instrument or the tuning: keep the pair valid) */
            if (pat.v[PR_TUNING] >= instr_tunings(pat.v[PR_INSTR])) pat.v[PR_TUNING] = 0;
    }
}

/* ---------------------------------------------------------------------------------------------- MIDI in
 * A MIDI note is a key: 53 (F3) the lowest, and on up the keys; past the 27 keys the keyboard starts again an octave
 * higher (under them, lower). CC 80: the bellows pushes (< 64) or pulls; CC 81: the air valve. */
static uint8_t midi_held[128 / 8];
static void live_note(uint32_t on, uint32_t note, uint32_t vel)
{
    (void)vel;
    note &= 127u;
    if (on) midi_held[note / 8u] |= (uint8_t)(1u << (note % 8u));
    else midi_held[note / 8u] &= (uint8_t)~(1u << (note % 8u));
    if (pat.v[PR_ARP_ON]) arp_take((uint8_t)on, (uint8_t)note);
    else note_send((uint8_t)on, (uint8_t)note, 0, 0);
    if (on && rec_on) seq_record((uint8_t)note);
}
static void live_panic(void)
{
    for (uint32_t i = 0; i < sizeof midi_held; i++) midi_held[i] = 0;
    all_off();
}
static void midi_cc(uint32_t n, uint32_t v)
{
    if (n == 1u) { pat.v[PR_LFO_DEPTH] = (uint8_t)(v * 100u / 127u); if (v) pat.v[PR_LFO_ON] = 1; }   /* the mod wheel */
    if (n == 20u) pat.v[PR_TIMBRE] = (uint8_t)(v * 100u / 127u);
    if (n == 21u) pat.v[PR_COLOUR] = (uint8_t)(v * 100u / 127u);
    if (n == 22u) pat.v[PR_SAG] = (uint8_t)(v * 100u / 127u);
    if (n == 23u) pat.v[PR_TANK] = (uint8_t)(v * 100u / 127u);
    if (n == 80u && (v >= 64u) != dir_pub) ev_send(EV_TURN, 0, 0);                 /* CC 80: the bellows' way */
    if (n == 81u) ev_send(EV_VALVE, 0, v >= 64u);                                   /* CC 81: the air valve */
}

/* -------------------------------------------------------------------------------------------- the screen
 * As LOOPHEADS, BUOY, SWELL, SINEFX, LARSEN, SKIRL, ROSIN: IBM Plex Mono, the title and the battery on top, the SOUND
 * LINE under it on every page, a picture, the four knobs numbered underneath, a hint at the bottom. SOUFFLET's
 * colours: terracotta for pushing, blue-grey for pulling (each note shown in the colour of its way), cream for the
 * air, red when it runs out. */
#include "ui_font.h"
#include "soufflet_boot_logo.h"

#define C_BG RGB(17, 21, 29)
#define C_INK RGB(236, 230, 214)
#define C_INK_DIM RGB(120, 118, 112)
#define C_PUSH RGB(228, 122, 92)
#define C_PUSH_DIM RGB(96, 56, 46)
#define C_PULL RGB(126, 164, 200)
#define C_PULL_DIM RGB(50, 66, 86)
#define C_AIR RGB(240, 218, 170)
#define C_RED RGB(255, 80, 64)
#define C_AMBER C_PUSH
#define C_AMBER_DIM C_PUSH_DIM
#define C_OFF RGB(136, 142, 158)
#define C_RULE RGB(40, 46, 64)
#define C_GRAPH RGB(28, 34, 46)
#define UI_LEFT 15u
#define UI_WIDTH 210u
#define UI_FOOTER_Y 218u
#define UI_BATTERY_WIDTH 27u
#define LINE_Y 46u
#define PIC_Y 66u
#define PIC_H 64u
#define ROW_Y 136u
#define ROW_H 19u
#define BOOT_LOGO_MS 1800u

static uint16_t way_colour(uint32_t d) { return d ? C_PULL : C_PUSH; }
static uint16_t way_dim(uint32_t d) { return d ? C_PULL_DIM : C_PUSH_DIM; }
enum { P_HOME, P_FX, P_EDIT, P_ENV, P_LFO, P_ARP, P_SEQ, P_GLO };
static uint8_t glo_page2;

static void ui_text(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font, const char *text, uint16_t color, int align)
{
    draw_text_box_bg(x, y, width, font, text, color, align, C_BG);
}
static void ui_divider(uint32_t y, uint16_t color) { lcd_fill(UI_LEFT, y, UI_WIDTH, 1, color); }
static void ui_footer(const char *hint, uint16_t color) { ui_text(UI_LEFT, UI_FOOTER_Y, UI_WIDTH, &UI_SMALL, hint, color, 1); }

static void ui_row(uint32_t knob, const char *label, const char *value, uint16_t value_colour)
{
    char n[3] = {(char)('1' + knob), ' ', 0};
    cv_begin(UI_WIDTH, UI_BODY.h, C_BG);
    if (*label || *value) {
        int32_t x = cv_text(0, 0, &UI_BODY, n, C_OFF, C_BG);
        if (*label) x = cv_text(x, 0, &UI_BODY, label, C_INK, C_BG);
        int32_t w = text_w(&UI_BODY, value);
        if (w <= (int32_t)UI_WIDTH - x) cv_text((int32_t)UI_WIDTH - w, 0, &UI_BODY, value, value_colour, C_BG);
        else cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, value), ((int32_t)UI_BODY.h - (int32_t)UI_SMALL.h) / 2, &UI_SMALL, value, value_colour, C_BG);
    }
    cv_blit(UI_LEFT, ROW_Y + knob * ROW_H);
}

#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}

static void draw_battery(uint8_t level)
{
    uint16_t outline = level == UINT8_MAX ? C_RULE : C_OFF;
    cv_begin(UI_BATTERY_WIDTH, 12, C_BG);
    cv_rect(0, 0, 24, 12, outline);
    cv_rect(1, 1, 22, 10, C_BG);
    cv_rect(24, 4, 3, 4, outline);
    if (level != UINT8_MAX)
        for (uint32_t i = 0; i < level; i++) cv_rect(3 + i * 6, 3, 5, 6, C_AMBER);
    cv_blit(UI_LEFT + UI_WIDTH - UI_BATTERY_WIDTH, 17);
}
#endif

static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, C_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    ui_text(UI_LEFT, 214, UI_WIDTH, &UI_SMALL, "v" APP_VER, C_OFF, 1);
}

static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }
static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}
static void fmt_hz(char *b, uint32_t mhz)
{
    char *p;
    if (mhz < 1000u) { p = put_str(b, "0."); *p++ = (char)('0' + mhz / 100u); *p++ = (char)('0' + mhz / 10u % 10u); put_str(p, " HZ"); return; }
    p = put_num(b, (int32_t)(mhz / 1000u), 0);
    *p++ = '.'; *p++ = (char)('0' + mhz % 1000u / 100u);
    put_str(p, " HZ");
}
static char *put_note(char *b, int32_t pitch)   /* "A3" (the nearest note, CONCERT taken out) */
{
    int32_t n = (pitch - set.concert * 256 / 100 + 128) >> 8;
    if (n < 0) n = 0;
    char *p = put_str(b, pc_names[n % 12]);
    return put_num(p, n / 12 - 1, 0);
}

static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2) cv_pset(cx + dx, cy + dy, c);
}
static void cv_ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++) {
            int32_t d = dx * dx + dy * dy;
            if (d <= r * r + r && d >= (r - 1) * (r - 1)) cv_pset(cx + dx, cy + dy, c);
        }
}
static uint32_t isqrt32(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static uint16_t blend(uint16_t a, uint16_t b, int32_t t)   /* RGB565: a .. b, t 0 .. 256 */
{
    t = clampi(t, 0, 256);
    int32_t ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31, rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
    return (uint16_t)(((ra + (rb - ra) * t / 256) << 11) | ((ga + (gb - ga) * t / 256) << 5) | (ba + (bb - ba) * t / 256));
}
static void cv_spoke(int32_t cx, int32_t cy, int32_t r0, int32_t r1, uint32_t ph, uint16_t c)   /* (ph: 0 = up, clockwise) */
{
    int32_t s = sinq(ph), co = sinq(ph + 0x40000000u);
    cv_line(cx + s * r0 / 32768, cy - co * r0 / 32768, cx + s * r1 / 32768, cy - co * r1 / 32768, c);
}

static char *put_semis(char *b, int32_t semis)  /* a layout note as it sounds: "A3" */
{
    return put_note(b, sound_pitch(semis));
}

/* --- values as words */
static void fmt_param(char *b, uint8_t id)
{
    uint8_t v = pat.v[id];
    switch (id) {
    case PR_INSTR: put_str(b, instrs[v % INSTRS].name); return;
    case PR_TUNING: put_str(b, tuning_now()->name); return;
    case PR_BELLOWS: put_str(b, bellows_names[v % BELLOWS_MODES]); return;
    case PR_TANK: { uint32_t ms = tank_ms(); fmt_ms(b, ms); return; }
    case PR_ENG: put_str(b, engine_names[v % ENGINES]); return;
    case PR_REEDS: put_str(b, reed_names[v % REED_SETS]); return;
    case PR_SAG: if (!v) put_str(b, "NONE"); else fmt(b, v, "%"); return;
    case PR_PULLTONE: if (v == 50u) put_str(b, "SAME"); else put_num(b, (int32_t)v - 50, 1); return;
    case PR_BEAT: put_str(b, beat_names[v % BEATS]); return;
    case PR_CLICK: case PR_WHEEZE: case PR_CHIFF: if (!v) put_str(b, "NONE"); else fmt(b, v, "%"); return;
    case PR_ATK: fmt_ms(b, time_ms[v * 70u / 100u]); return;
    case PR_REL: fmt_ms(b, time_ms[v * 80u / 100u]); return;
    case PR_TURN: fmt_ms(b, turn_ms()); return;
    case PR_ECHO_TIME: put_str(b, echo_time_names[v % ECHO_TIMES]); return;
    case PR_LFO_TGT: put_str(b, lfo_target_names[v % LFO_TARGETS]); return;
    case PR_LFO_RATE: fmt_hz(b, lfo_mhz()); return;
    case PR_LFO_SHAPE: put_str(b, lfo_shape_names[v % LFO_SHAPES]); return;
    case PR_ARP_PAT: put_str(b, arp_pattern_names[v % ARP_PATTERNS]); return;
    case PR_ARP_RATE: put_str(b, arp_rate_names[v % ARP_RATES]); return;
    case PR_ARP_OCT: fmt(b, v, v == 1u ? " OCTAVE" : " OCTAVES"); return;
    case PR_ARP_FLIP: put_str(b, arp_flip_names[v % ARP_FLIPS]); return;
    default: fmt(b, v, "%"); return;
    }
}
static const char *param_label(uint8_t id)
{
    switch (id) {
    case PR_INSTR: return "INSTRUMENT";
    case PR_TUNING: return "TUNING";
    case PR_BELLOWS: return "BELLOWS";
    case PR_TANK: return "TANK";
    case PR_ENG: return "ENGINE";
    case PR_TIMBRE: return timbre_names[pat.v[PR_ENG] % ENGINES];
    case PR_COLOUR: return colour_names[pat.v[PR_ENG] % ENGINES];
    case PR_REEDS: return "REEDS";
    case PR_SAG: return "SAG";
    case PR_PULLTONE: return "PULL TONE";
    case PR_BEAT: return "BEAT";
    case PR_LEFT: return "BASSES";
    case PR_CHORDS: return "CHORDS";
    case PR_CLICK: return "CLICK";
    case PR_WHEEZE: return "WHEEZE";
    case PR_ATK: return "ATTACK";
    case PR_REL: return "RELEASE";
    case PR_TURN: return "TURN";
    case PR_CHIFF: return chiff_names[pat.v[PR_ENG] % ENGINES];
    case PR_SPACE: return "SPACE";
    case PR_REVERB: return "REVERB";
    case PR_ECHO_TIME: return "ECHO TIME";
    case PR_ECHO: return "ECHO";
    case PR_LFO_TGT: return "TARGET";
    case PR_LFO_RATE: case PR_ARP_RATE: return "RATE";
    case PR_LFO_DEPTH: return "DEPTH";
    case PR_LFO_SHAPE: return "SHAPE";
    case PR_LFO_ON: return "LFO";
    case PR_ARP_PAT: return "PATTERN";
    case PR_ARP_OCT: return "RANGE";
    case PR_ARP_FLIP: return "FLIP";
    default: return "ARP";
    }
}

/* --- the SOUND LINE, on every page: the sound's name, the instrument, the bellows' way and the output level */
static void cv_way(int32_t cx, int32_t cy, int32_t r, uint32_t d, int32_t lit)   /* the logo's button: push over pull */
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy > r * r + r / 2) continue;
            uint32_t half = dy * 4 > dx;        /* (the line tilted, as the logo's) */
            if (dy * 4 == dx) continue;
            uint16_t c = half ? (d == 1u && lit ? C_PULL : C_PULL_DIM) : (d == 0u && lit ? C_PUSH : C_PUSH_DIM);
            cv_pset(cx + dx, cy + dy, c);
        }
}
static void draw_sound_line(void)
{
    char b[32];
    cv_begin(UI_WIDTH, 16, C_BG);
    preset_name(preset, b);
    int32_t x = cv_text(0, 1, &UI_SMALL, b, C_INK, C_BG);
    cv_text(x + 8, 1, &UI_SMALL, instrs[pat.v[PR_INSTR] % INSTRS].name, way_colour(dir_pub), C_BG);
    cv_way((int32_t)UI_WIDTH - 54, 8, 5, dir_pub, 1);
    int32_t w = 44, x0 = (int32_t)UI_WIDTH - w, lv = clampi(out_lev_pub * w / 20000, 0, w);
    cv_rect(x0, 6, w, 5, C_GRAPH);
    cv_rect(x0, 6, lv, 5, lim_pub < 30000 ? C_RED : way_dim(dir_pub));
    cv_rect(x0 + 12000 * w / 20000, 3, 1, 11, C_OFF);
    cv_blit(UI_LEFT, LINE_Y);
}

/* --- HOME: the bellows, as wide as it is open, its folds in the colour of its way, an arrow, the air left under it
 * (red in the sag); the instrument, where it comes from, its tuning; the keys held: each its two notes, the one that
 * sounds bright, the other dim */
static void draw_bellows(int32_t x0, int32_t y0, int32_t wmax, int32_t h, int32_t open_q15, uint32_t d, int32_t press)
{
    int32_t w = 16 + mul15(wmax - 16, open_q15), folds = 6;
    uint16_t c = blend(way_dim(d), way_colour(d), 40 + press * 216 / 32768);
    cv_rect(x0, y0, 3, h, C_INK_DIM);           /* the two ends: the treble side and the bass side */
    cv_rect(x0 + w + 3, y0, 3, h, C_INK_DIM);
    for (int32_t f = 0; f < folds; f++) {       /* the folds: a zigzag top and bottom */
        int32_t xa = x0 + 3 + f * w / folds, xb = x0 + 3 + (f + 1) * w / folds, xm = (xa + xb) / 2;
        cv_line(xa, y0 + 2, xm, y0 + 7, c); cv_line(xm, y0 + 7, xb, y0 + 2, c);
        cv_line(xa, y0 + h - 3, xm, y0 + h - 8, c); cv_line(xm, y0 + h - 8, xb, y0 + h - 3, c);
        cv_line(xm, y0 + 7, xm, y0 + h - 8, blend(C_BG, c, 120));
    }
}
static void draw_home_pic(void)
{
    cv_begin(224, PIC_H, C_BG);
    char b[24];
    uint32_t d = dir_pub;
    int32_t open = bx_pub >> 9;                 /* Q15: 0 closed .. open */
    draw_bellows(0, 4, 54, 40, open, d, press_pub);
    /* the way, under it: an arrow (pushing closes: in; pulling opens: out) */
    const char *way = valve_pub ? "VALVE" : d ? "PULL" : "PUSH";
    cv_text(0, 48, &UI_SMALL, way, valve_pub ? C_AIR : way_colour(d), C_BG);
    /* the air left: a bar, red in the last stretch */
    int32_t aw = 62, al = clampi(avail_pub * aw / 32768, 0, aw);
    cv_rect(0, PIC_H - 3, aw, 3, C_GRAPH);
    cv_rect(0, PIC_H - 3, al, 3, sag_pub > 0 ? C_RED : C_AIR);
    /* the instrument, its tuning */
    const instr_t *in = &instrs[pat.v[PR_INSTR] % INSTRS];
    int32_t x0 = 76;
    cv_text(x0, 0, &UI_SMALL, in->name, way_colour(d), C_BG);
    put_str(put_str(put_str(b, in->from), "  "), tuning_now()->name);
    cv_text(x0, 13, &UI_SMALL, b, C_OFF, C_BG);
    /* the keys held: their two notes each */
    uint32_t keys = keys_down, shown = 0;
    if (!keys) cv_text(x0, 34, &UI_SMALL, "EVERY KEY: TWO NOTES", C_INK_DIM, C_BG);
    for (uint32_t k = 0; k < NB && shown < 4u; k++) {
        if (!(keys >> k & 1u)) continue;
        int32_t x = x0 + (int32_t)shown * 37, y = 30;
        for (uint32_t w = 0; w < 2u; w++) {
            put_note(b, btn_p[w][k][0]);
            if (lay_n[k] == 3u) put_str(b + 2 + (b[1] == '#'), "+");   /* (a chord: its root, and +) */
            cv_text(x, y + (int32_t)w * 14, &UI_SMALL, b, w == d ? way_colour(w) : way_dim(w), C_BG);
        }
        shown++;
    }
    cv_blit(8, PIC_Y);
}

static void param_row(uint32_t knob, uint8_t id, uint16_t colour)
{
    char v[24];
    fmt_param(v, id);
    ui_row(knob, param_label(id), v, colour);
}

static void draw_home_rows(void)
{
    param_row(0, PR_INSTR, way_colour(dir_pub));
    param_row(1, PR_TUNING, way_colour(dir_pub));
    param_row(2, PR_BELLOWS, C_AIR);
    if (pat.v[PR_BELLOWS] == BM_KNOB) ui_row(3, "BELLOWS", "< PUSH  PULL >", C_AIR);
    else param_row(3, PR_TANK, C_INK);
}

/* --- EDIT REEDS: the engine's wave (two cycles, as the engine makes it), pushing and pulling (PULL TONE) */
static void draw_wave(uint32_t d, int32_t w, int32_t top, int32_t h, uint16_t c)
{
    voice_t v;
    for (uint32_t i = 0; i < sizeof v / 4u; i++) ((uint32_t *)&v)[i] = 0;
    v.amp = Q15;
    v.rnd = 12345;
    vblock_t vb;
    int32_t tm = pat.v[PR_TIMBRE] * 327 + (d ? ((int32_t)pat.v[PR_PULLTONE] - 50) * 330 : 0);
    int32_t ch = chiff_lvl;
    chiff_lvl = 0;
    voice_setup(&vb, &v, pat.v[PR_ENG], 17457, tm, pat.v[PR_COLOUR] * 327, Q15, RD_DRY, 0);   /* (420 Hz: 105 samples a
                                                                                              * cycle, two across 210) */
    int32_t prev = 0, mid = top + h / 2, buf[224], pk = 1;
    for (uint32_t i = 0; i < 1260u; i++) (void)voice_sample(&vb, &v);
    v.ph[0] = 0;
    for (int32_t x = 0; x < w && x < 224; x++) { buf[x] = voice_sample(&vb, &v); int32_t a = buf[x] < 0 ? -buf[x] : buf[x]; if (a > pk) pk = a; }
    chiff_lvl = ch;
    for (int32_t x = 0; x < w && x < 224; x++) {
        int32_t y = mid - (int32_t)((int64_t)buf[x] * (h / 2 - 1) / pk);
        if (x) cv_line(x - 1, prev, x, y, c);
        prev = y;
    }
}
/* --- EDIT BELLOWS: the way of the bellows over two bars: a line from open to closed and back, the turns where BELLOWS
 * makes them (BEAT: its pattern), the sag zone shaded at the ends; the bellows now on it */
static void draw_bellows_pic(void)
{
    int32_t W = (int32_t)UI_WIDTH, top = 12, H = PIC_H - 16, base = top + H;
    int32_t zh = H * 3 / 10;
    cv_rect(0, top, W, zh, C_GRAPH);            /* the sag zones: near open, near closed */
    cv_rect(0, base - zh, W, zh, C_GRAPH);
    cv_rect(0, top, W, 1, C_RULE);
    cv_rect(0, base, W, 1, C_RULE);
    uint8_t m = pat.v[PR_BELLOWS] % BELLOWS_MODES;
    if (m == BM_BEAT) {                         /* BEAT: the pattern over two bars, push and pull stretches */
        const uint8_t *bp = beat_pat[pat.v[PR_BEAT] % BEATS];
        int32_t e = 0, d = 0;
        while (e < 16) for (uint32_t i = 0; i < 4u && bp[i] && e < 16; i++) {
            int32_t x0 = e * W / 16, x1 = (e + bp[i] > 16 ? 16 : e + bp[i]) * W / 16;
            cv_rect(x0 + 1, top + H / 2 - 3, x1 - x0 - 2, 7, d ? C_PULL : C_PUSH);
            e += bp[i]; d ^= 1;
        }
        for (int32_t k = 0; k <= 16; k += 2) cv_rect(k * W / 16 - (k == 16), top + H / 2 + 6, 1, k % 8 ? 2 : 5, C_OFF);
        cv_text(0, 0, &UI_SMALL, beat_names[pat.v[PR_BEAT] % BEATS], C_AIR, C_BG);
    } else {
        static const char *const how[BELLOWS_MODES] = {"TURNS WHEN THE AIR RUNS OUT", "", "KNOB 4 ON HOME IS THE BELLOWS",
                                                         "ONLY SEL TURNS IT", "THE LFO TURNS IT"};
        cv_text(0, 0, &UI_SMALL, how[m], C_AIR, C_BG);
        /* the bellows now: where it is between closed (bottom) and open (top), its way */
        int32_t y = base - (bx_pub >> 9) * H / 32768;
        cv_rect(0, y, W, 1, C_INK_DIM);
        int32_t xm = W / 2;
        cv_disc(xm, y, 4, way_colour(dir_pub));
        cv_line(xm, y + (dir_pub ? -6 : 6), xm, y + (dir_pub ? -14 : 14), way_colour(dir_pub));
    }
    cv_text(W - text_w(&UI_SMALL, "OPEN"), top + 1, &UI_SMALL, "OPEN", C_INK_DIM, C_BG);
    cv_text(W - text_w(&UI_SMALL, "SHUT"), base - 11, &UI_SMALL, "SHUT", C_INK_DIM, C_BG);
}
/* --- EDIT HANDS: every key's two notes on a line of pitches: the keys left to right, pushing a dot, pulling a dot,
 * the left hand on the left (its chords three dots), the keys held lit */
static void draw_hands_pic(void)
{
    int32_t W = (int32_t)UI_WIDTH, top = 4, H = PIC_H - 8;
    int32_t lo = 999 * 256, hi = -999 * 256;
    for (uint32_t k = 0; k < NB; k++) for (uint32_t d = 0; d < 2u; d++) for (uint32_t i = 0; i < lay_n[k]; i++) {
        int32_t p = btn_p[d][k][i];
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    if (hi <= lo) hi = lo + 256;
    int32_t cw = (W - 8) / (int32_t)NB;
    for (uint32_t k = 0; k < NB; k++) {
        int32_t x = (int32_t)k * cw + (k >= LEFT_KEYS ? 8 : 0) + cw / 2;
        uint8_t held = keys_down >> k & 1u;
        if (key_black[k]) cv_rect(x - cw / 2 + 1, top + H + 2, cw - 2, 2, C_INK_DIM);
        for (uint32_t d = 0; d < 2u; d++) for (uint32_t i = 0; i < lay_n[k]; i++) {
            int32_t y = top + H - 1 - (btn_p[d][k][i] - lo) * (H - 2) / (hi - lo);
            uint16_t c = held ? (d == dir_pub ? way_colour(d) : way_dim(d)) : d == dir_pub ? blend(way_dim(d), way_colour(d), 120) : way_dim(d);
            cv_rect(x - 2 + (int32_t)d * 2, y - 1, 3, 3, c);
        }
    }
    cv_rect(LEFT_KEYS * cw + 3, top, 1, H, C_RULE);
}
static void draw_edit_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    if (sel == SEL_BELLOWS) draw_bellows_pic();
    else if (sel == SEL_HANDS) draw_hands_pic();
    else {
        cv_rect(0, PIC_H / 2 + 4, UI_WIDTH, 1, C_RULE);
        uint32_t d = dir_pub;
        if (pat.v[PR_PULLTONE] != 50u) draw_wave(d ^ 1u, (int32_t)UI_WIDTH, 8, PIC_H - 8, way_dim(d ^ 1u));
        draw_wave(d, (int32_t)UI_WIDTH, 8, PIC_H - 8, way_colour(d));
        cv_text(0, 0, &UI_SMALL, engine_names[pat.v[PR_ENG] % ENGINES], way_colour(d), C_BG);
        const char *t = reed_names[pat.v[PR_REEDS] % REED_SETS];
        cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, t), 0, &UI_SMALL, t, C_AIR, C_BG);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_edit_rows(void)
{
    if (sel == SEL_BELLOWS) {
        param_row(0, PR_TANK, C_AIR);
        param_row(1, PR_SAG, C_RED);
        param_row(2, PR_PULLTONE, C_PULL);
        param_row(3, PR_BEAT, pat.v[PR_BELLOWS] == BM_BEAT ? C_AIR : C_OFF);
        return;
    }
    if (sel == SEL_HANDS) {
        param_row(0, PR_LEFT, C_INK);
        param_row(1, PR_CHORDS, C_INK);
        param_row(2, PR_CLICK, C_OFF);
        param_row(3, PR_WHEEZE, C_AIR);
        return;
    }
    uint16_t c = way_colour(dir_pub);
    param_row(0, PR_ENG, c);
    param_row(1, PR_TIMBRE, c);
    param_row(2, PR_COLOUR, c);
    param_row(3, PR_REEDS, C_AIR);
}

/* --- ENV: a note's life through a turn: the onset, the note pushing, the dip of the turn, the note pulling, the
 * release */
static void draw_env_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t mid = 38, W = (int32_t)UI_WIDTH, x = 4;
    cv_rect(0, mid, W, 1, C_RULE);
    int32_t ch = pat.v[PR_CHIFF] * 20 / 100;
    if (ch) cv_rect(x, mid - ch, 2, ch * 2 + 1, C_AIR);
    x += 6;
    int32_t xa = x + 2 + pat.v[PR_ATK] * 40 / 100, xr = W - 4 - pat.v[PR_REL] * 50 / 100;
    int32_t tw = 4 + pat.v[PR_TURN] * 40 / 100, xt = (xa + xr) / 2;
    if (xr < xa + tw + 10) xr = xa + tw + 10;
    for (int32_t xx = x; xx < W; xx++) {
        int32_t a = xx < xa ? (xx - x) * 32 / (xa - x ? xa - x : 1) : xx < xr - 30 ? 32 : xx < xr ? (xr - xx) * 32 / 30 : 0;
        int32_t dt = xx - (xt - tw / 2);
        if (dt >= 0 && dt < tw) { int32_t h = tw / 2, u = dt < h ? h - dt : dt - h; a = a * u / (h ? h : 1); }
        uint16_t c = xx < xt ? C_PUSH : C_PULL;
        if (a) cv_rect(xx, mid - 2, 1, 5, blend(C_GRAPH, c, a * 8));
        cv_rect(xx, PIC_H - 2 - a / 2, 1, 1, C_INK_DIM);
    }
    cv_rect(xt, mid - 8, 1, 17, C_AIR);
    cv_text(0, 0, &UI_SMALL, "PUSH", C_PUSH, C_BG);
    cv_text(W - text_w(&UI_SMALL, "PULL"), 0, &UI_SMALL, "PULL", C_PULL, C_BG);
    cv_text(xt - text_w(&UI_SMALL, "TURN") / 2, 12, &UI_SMALL, "TURN", C_AIR, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_env_rows(void)
{
    param_row(0, PR_ATK, C_INK);
    param_row(1, PR_REL, C_INK);
    param_row(2, PR_TURN, C_AIR);
    param_row(3, PR_CHIFF, way_colour(dir_pub));
}

/* --- FX: the space (an arch, wider for a bigger SPACE, filled by REVERB) and the echo's repeats */
static void draw_fx_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t base = PIC_H - 4, W = (int32_t)UI_WIDTH;
    int32_t r = 14 + pat.v[PR_SPACE] * 28 / 100, cx = 50;
    uint16_t c = blend(C_GRAPH, C_AMBER, 60 + pat.v[PR_REVERB] * 196 / 100);
    for (int32_t dx = -r; dx <= r; dx++) {
        int32_t hgt = (int32_t)isqrt32((uint32_t)(r * r - dx * dx));
        cv_rect(cx + dx, base - hgt, 1, 2, c);
    }
    cv_rect(0, base, W, 1, C_RULE);
    int32_t step = 10 + pat.v[PR_ECHO_TIME] * 5, x = 108, h = 26;
    cv_rect(x, base - h, 5, h, C_INK);
    x += step;
    h = 4 + 22 * pat.v[PR_ECHO] / 100;
    int32_t fb = 6000 + pat.v[PR_ECHO] * 180;
    for (uint32_t k = 0; k < 12u && x < W - 5 && h > 1 && pat.v[PR_ECHO]; k++) {
        cv_rect(x, base - h, 5, h, C_AMBER);
        x += step;
        h = h * fb >> 15;
    }
    cv_text(0, 0, &UI_SMALL, "SPACE", C_OFF, C_BG);
    cv_text(108, 0, &UI_SMALL, "ECHO", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- LFO: its shape, a dot where it is */
static int32_t lfo_shape_at(uint32_t ph, uint8_t shape)
{
    switch (shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM: { uint32_t s = (ph >> 29) * 2654435761u; return (int32_t)(s >> 16) - 32768; }
    default: return sinq(ph);
    }
}
static void draw_lfo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint8_t shape = pat.v[PR_LFO_SHAPE];
    int32_t mid = PIC_H / 2, depth = pat.v[PR_LFO_ON] ? pat.v[PR_LFO_DEPTH] : 0, prev = mid, amp = depth ? 4 + depth * 24 / 100 : 14;
    uint16_t c = depth ? C_INK : C_INK_DIM;
    for (uint32_t x = 0; x < UI_WIDTH; x++) {
        int32_t y = mid - lfo_shape_at(x * (0xFFFFFFFFu / UI_WIDTH), shape) * amp / 32768;
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    uint32_t ph = lfo_ph_pub;
    int32_t x = (int32_t)((ph >> 16) * UI_WIDTH >> 16);
    cv_disc(x, mid - lfo_shape_at(ph, shape) * amp / 32768, 3, C_AMBER);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- ARP: the held notes as a row of steps, the one sounding lit */
static void draw_arp_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t n = held_n, oct = pat.v[PR_ARP_OCT], len = n * oct;
    if (!pat.v[PR_ARP_ON]) cv_text(0, 20, &UI_SMALL, "ARP: START (THEN HOLD KEYS)", C_AMBER, C_BG);
    else if (!n) cv_text(0, 20, &UI_SMALL, "HOLD SOME KEYS", C_OFF, C_BG);
    else {
        if (len > 24u) len = 24u;
        int32_t cw = (int32_t)UI_WIDTH / (int32_t)(len ? len : 1u);
        if (cw > 24) cw = 24;
        int32_t lo = 999, hi = -999;
        for (uint32_t i = 0; i < n; i++) { if (held_note[i] < lo) lo = held_note[i]; if (held_note[i] > hi) hi = held_note[i]; }
        hi += 12 * ((int32_t)oct - 1);
        uint8_t srt[HELD_MAX];
        for (uint32_t i = 0; i < n; i++) srt[i] = held_note[i];
        if (pat.v[PR_ARP_PAT] != AP_ORDER)
            for (uint32_t i = 1; i < n; i++) { uint8_t t = srt[i]; int32_t j = (int32_t)i - 1; while (j >= 0 && srt[j] > t) { srt[j + 1] = srt[j]; j--; } srt[j + 1] = t; }
        for (uint32_t i = 0; i < len; i++) {
            int32_t note = srt[i % n] + 12 * (int32_t)(i / n);
            int32_t y = PIC_H - 8 - (note - lo) * (PIC_H - 16) / (hi - lo ? hi - lo : 1);
            uint8_t cur = arp_step_pub == (int32_t)i;
            cv_rect((int32_t)i * cw + 1, y, cw - 2, 5, cur ? C_INK : C_AMBER_DIM);
        }
    }
    if (pat.v[PR_ARP_ON] && pat.v[PR_ARP_FLIP]) cv_text(0, PIC_H - 12, &UI_SMALL, "FLIP: THE BELLOWS TURNS WITH IT", C_AIR, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- SEQ: the steps on top, the motion lanes under them */
static uint16_t lane_colour(uint8_t id)
{
    if (id >= PR_TANK && id <= PR_BEAT && id != PR_ENG && id != PR_TIMBRE && id != PR_COLOUR) return C_AIR;
    if (id == PR_ENG || id == PR_TIMBRE || id == PR_COLOUR) return C_PULL;
    return C_PUSH;
}
static void draw_seq_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t ntop = 0, nh = 30;
    if (!seq.n) {
        cv_text(0, 2, &UI_SMALL, rec_on ? "PLAY NOTES, ONE BY ONE" : "NOTES: REC, THEN KEYS", rec_on ? C_AMBER : C_OFF, C_BG);
        if (!lanes_used()) cv_text(0, 16, &UI_SMALL, "MOTION: PLAY, REC, TURN KNOBS", C_OFF, C_BG);
    } else {
        int32_t lo = 127, hi = 0;
        for (uint32_t i = 0; i < seq.n; i++) if (seq.note[i]) { if (seq.note[i] < lo) lo = seq.note[i]; if (seq.note[i] > hi) hi = seq.note[i]; }
        uint32_t shown = (seq.n + 7u) & ~7u;
        int32_t cw = (int32_t)UI_WIDTH / (int32_t)shown;
        for (uint32_t i = 0; i < shown; i++) {
            int32_t x = (int32_t)i * cw;
            uint8_t cur = seq_step_pub == (int32_t)i;
            if (i >= seq.n) { cv_rect(x + 1, ntop + nh - 2, cw - 2, 1, C_RULE); continue; }
            if (!seq.note[i]) { cv_rect(x + 1, ntop + nh - 2, cw - 2, 2, cur ? C_INK : C_OFF); continue; }
            int32_t y = ntop + nh - 7 - (seq.note[i] - lo) * (nh - 10) / (hi - lo ? hi - lo : 1);
            cv_rect(x + 1, y, cw - 2, 4, cur ? C_INK : C_PULL);
        }
    }
    int32_t ly = 34, lh = 28, W = (int32_t)UI_WIDTH;
    cv_rect(0, ly - 2, W, 1, C_RULE);
    for (uint32_t i = 0; i < LANES; i++) {
        if (lane[i].id == 0xFF) continue;
        const pdef_t *d = &pdef[lane[i].id];
        int32_t span = d->hi - d->lo ? d->hi - d->lo : 1, prev = 0;
        uint16_t c = lane[i].suspended ? C_INK_DIM : lane_colour(lane[i].id);
        for (int32_t x = 0; x < W; x++) {
            uint32_t k = (uint32_t)x * PTS / (uint32_t)W;
            int32_t y = ly + lh - 1 - (lane[i].pt[k] - d->lo) * (lh - 2) / span;
            if (x) cv_line(x - 1, prev, x, y, c);
            prev = y;
        }
    }
    int32_t pos = motion_pos();
    if (pos >= 0 && lanes_used()) cv_rect(pos * W / (int32_t)(PTS * 256u), ly, 1, lh, C_INK);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_seq_rows(void)
{
    char v[16];
    ui_row(0, "RATE", seq_rate_names[seqset.rate % 3u], C_AMBER);
    fmt(v, seqset.gate, "%");
    ui_row(1, "GATE", v, C_AMBER);
    fmt(v, seq.n, seq.n == 1u ? " STEP" : " STEPS");
    ui_row(2, "LENGTH", seq.n ? v : "2 BARS", C_AMBER);
    ui_row(3, "MOTION", motion_names[seqset.motion % MOTION_SPEEDS], lanes_used() ? C_AMBER : C_OFF);
}

/* --- GLO: the key, its scale on a keyboard (dimmed when the scale is off: every key plays as it is) */
static void draw_glo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t x = cv_text(0, 0, &UI_LARGE, pc_names[set.key % 12u], C_AMBER, C_BG);
    cv_text(x + 8, 4, &UI_SMALL, set.snap ? scales[scale_now.scale].name : "SCALE OFF: KEYS AS THEY ARE", set.snap ? C_INK : C_OFF, C_BG);
    static const uint8_t white[7] = {0, 2, 4, 5, 7, 9, 11}, black[5] = {1, 3, 6, 8, 10};
    static const uint8_t black_at[5] = {1, 2, 4, 5, 6};
    int32_t ww = 14, y = 26, kh = 34;
    for (uint32_t o = 0; o < 2u; o++)
        for (uint32_t i = 0; i < 7u; i++) {
            int32_t kx = (int32_t)(o * 7u + i) * (ww + 1);
            uint8_t in = !set.snap || scale_contains(white[i]), root = white[i] == set.key % 12u;
            cv_rect(kx, y, ww, kh, root ? C_AMBER : in ? C_INK : C_INK_DIM);
        }
    for (uint32_t o = 0; o < 2u; o++)
        for (uint32_t i = 0; i < 5u; i++) {
            int32_t kx = (int32_t)(o * 7u + black_at[i]) * (ww + 1) - 5;
            uint8_t in = !set.snap || scale_contains(black[i]), root = black[i] == set.key % 12u;
            cv_rect(kx, y, 9, 20, C_BG);
            cv_rect(kx + 1, y, 7, 19, root ? C_AMBER : in ? C_PULL : C_GRAPH);
        }
    if (set.pure) cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, "PURE"), 13, &UI_SMALL, "PURE", C_AMBER, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_glo_rows(void)
{
    char v[24];
    if (glo_page2) {
        fmt(v, (int32_t)bpm_now(), clk_ext() ? " MIDI" : " BPM");
        ui_row(0, "TEMPO", v, C_INK);
        put_str(put_num(v, set.concert, 1), " CENTS");
        ui_row(1, "CONCERT", set.concert ? v : "A = 440", set.concert ? C_AMBER : C_INK);
        if (set.ch) fmt(v, set.ch, "");
        ui_row(2, "MIDI CH", set.ch ? v : "OMNI", C_INK);
        ui_row(3, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", C_INK);
        return;
    }
    ui_row(0, "KEY", pc_names[set.key % 12u], C_AMBER);
    const char *sn = scales[scale_now.scale].name;
    uint32_t len = 0;
    while (sn[len]) len++;
    ui_row(1, len > 12u ? "" : "SCALE", sn, set.snap ? C_INK : C_INK_DIM);
    ui_row(2, "SCALE", set.snap ? "ON" : "OFF", set.snap ? C_AMBER : C_OFF);
    ui_row(3, "PURE", set.pure ? "ON" : "OFF", set.pure ? C_AMBER : C_OFF);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}

static void param_turn(uint8_t id, int32_t d)   /* a knob on a setting of the sound: the motion lanes hear it */
{
    if (!d || id >= NPARAM) return;
    uint8_t before = pat.v[id];
    uint8_t hi = id == PR_TUNING ? (uint8_t)(instr_tunings(pat.v[PR_INSTR]) - 1u) : pdef[id].hi;
    pat.v[id] = (uint8_t)step_clamp(before, d * pdef[id].step, pdef[id].lo, hi);
    if (id == PR_INSTR && pat.v[id] != before) instr_into(&pat, pat.v[id]);   /* (a new instrument: its first tuning) */
    if (id == PR_LFO_DEPTH && d > 0) pat.v[PR_LFO_ON] = 1;
    motion_touch(id, before);
}

static int8_t knob_param(uint8_t page, uint32_t k)   /* the setting a knob turns on a page (-1: not a sound's) */
{
    switch (page) {
    case P_HOME: return k == 3u && pat.v[PR_BELLOWS] == BM_KNOB ? -1 : (int8_t)(PR_INSTR + k);
    case P_FX: return (int8_t)(PR_SPACE + k);
    case P_EDIT:
        if (sel == SEL_BELLOWS) return (int8_t)(k == 0 ? PR_TANK : PR_SAG + k - 1);
        if (sel == SEL_HANDS) return (int8_t)(PR_LEFT + k);
        return (int8_t)(PR_ENG + k);
    case P_ENV: return (int8_t)(PR_ATK + k);
    case P_LFO: return (int8_t)(PR_LFO_TGT + k);
    case P_ARP: return (int8_t)(PR_ARP_PAT + k);
    default: return -1;
    }
}

static void edit_page(uint8_t page, const int32_t s[4])
{
    for (uint32_t k = 0; k < 4u; k++) {
        if (!s[k]) continue;
        int8_t id = knob_param(page, k);
        if (id >= 0) { param_turn((uint8_t)id, s[k]); continue; }
        if (page == P_HOME) { ev_send(EV_KNOB, 0, clampi(s[k], -30, 30)); continue; }   /* (KNOB: the bellows) */
        if (page == P_SEQ) {
            if (k == 0) seqset.rate = (uint8_t)step_clamp(seqset.rate, s[k], 0, 2);
            if (k == 1) seqset.gate = (uint8_t)step_clamp(seqset.gate, s[k] * 5, 5, 100);
            if (k == 2 && seq.n) seq.n = (uint8_t)step_clamp(seq.n, s[k], 1, SEQ_MAX);
            if (k == 3) seqset.motion = (uint8_t)step_clamp(seqset.motion, s[k], 0, MOTION_SPEEDS - 1);
        } else if (glo_page2) {
            if (k == 0) { set.tempo = (uint8_t)step_clamp(set.tempo, s[k], 40, 240); clk_tempo = set.tempo; }
            if (k == 1) { set.concert = (int8_t)step_clamp(set.concert, s[k], -50, 50); held_publish(); }
            if (k == 2) { set.ch = (uint8_t)step_clamp(set.ch, s[k], 0, 16); midi_ch = set.ch; }
            if (k == 3) { set.sync_int = s[k] > 0; clock_set_sync(set.sync_int); }
        } else {
            if (k == 0) set.key = (uint8_t)((set.key + 120 + s[k]) % 12);   /* (the instrument in another key) */
            if (k == 1) set.scale = (uint8_t)(((int32_t)set.scale + (int32_t)SCALE_COUNT * 4 + s[k]) % (int32_t)SCALE_COUNT);
            if (k == 2) set.snap = s[k] > 0;
            if (k == 3) set.pure = s[k] > 0;
            scale_apply();
            held_publish();
        }
    }
}

static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_FX: return P_FX;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}

static const char *page_title(uint8_t page, char *b)
{
    switch (page) {
    case P_HOME: return "SOUFFLET";
    case P_FX: return "SPACE";
    case P_EDIT: put_str(put_str(b, "EDIT  "), part_names[sel % EDIT_PAGES]); return b;
    case P_ENV: return "ENV";
    case P_LFO: return pat.v[PR_LFO_ON] ? "LFO  ON" : "LFO  OFF";
    case P_ARP: return !pat.v[PR_ARP_ON] ? "ARP  OFF" : pat.v[PR_ARP_LATCH] ? "ARP  LATCH" : "ARP  ON";
    case P_SEQ: return rec_on ? "SEQ  REC" : clk_run ? "SEQ  >" : "SEQ";
    default: return glo_page2 ? "GLO  2" : "GLO";
    }
}

static uint16_t title_colour(uint8_t page)
{
    switch (page) {
    case P_HOME: return way_colour(dir_pub);
    case P_EDIT: return sel == SEL_BELLOWS ? C_AIR : way_colour(dir_pub);
    case P_SEQ: return rec_on ? C_RED : C_INK;
    default: return C_INK;
    }
}

static void draw_footer(uint8_t page)
{
    static const char *const home_hint[BELLOWS_MODES] = {"SEL: TURN  HOLD SEL: AIR VALVE", "THE BELLOWS TURNS ON THE BEAT",
                                                         "KNOB 4: < PUSH  PULL >", "SEL: TURN THE BELLOWS",
                                                         "THE LFO TURNS THE BELLOWS"};
    switch (page) {
    case P_HOME: ui_footer(home_hint[pat.v[PR_BELLOWS] % BELLOWS_MODES], pat.v[PR_BELLOWS] == BM_SEL ? C_AIR : C_OFF); break;
    case P_FX: ui_footer("SPACE: A ROOM TO A CHURCH", C_OFF); break;
    case P_EDIT: ui_footer(sel == SEL_BELLOWS ? "SAG: THE LAST AIR, FLAT AND QUIET" : sel == SEL_HANDS ? "EVERY KEY: PUSH AND PULL" : "EDIT: THE NEXT OF 3 PAGES", C_OFF); break;
    case P_ENV: ui_footer("TURN: THE DIP AS IT TURNS", C_OFF); break;
    case P_LFO: ui_footer("LFO: ON / OFF", C_OFF); break;
    case P_ARP: ui_footer(pat.v[PR_ARP_LATCH] ? "HOLD ARP: LATCH OFF" : "ARP: ON/OFF  HOLD: LATCH", C_OFF); break;
    case P_SEQ:
        ui_footer(rec_on ? (clk_run ? "TURN KNOBS: MOTION" : "REC: DONE   SEL: A REST") :
                  seq.n || lanes_used() ? "PLAY, THEN REC: KNOBS" : "REC: RECORD NOTES", rec_on ? C_RED : C_OFF);
        break;
    default: ui_footer(glo_page2 ? "GLO: KEY AND SCALE" : "KEYS: THE KEY  GLO: PAGE 2", C_OFF); break;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t page_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(sel); MIX(set.key); MIX(set.scale); MIX(set.snap); MIX(set.pure); MIX(set.concert); MIX(set.octave); MIX(dir_pub);
    MIX(keys_down);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    switch (page) {
    case P_HOME: case P_EDIT:
        MIX(bx_pub >> 18); MIX(avail_pub >> 10); MIX(sag_pub > 0); MIX(press_pub >> 12); MIX(valve_pub);
        break;
    case P_LFO: MIX(lfo_ph_pub >> 25); break;
    case P_ARP: MIX(held_seq); MIX(arp_step_pub); break;
    case P_SEQ:
        MIX(seq.n); MIX(seq_step_pub); MIX(rec_on); for (uint32_t i = 0; i < seq.n; i++) MIX(seq.note[i]);
        MIX(motion_pos() >> 8);
        for (uint32_t i = 0; i < LANES; i++) { MIX(lane[i].id); MIX(lane[i].suspended); if (lane[i].id != 0xFF) for (uint32_t k = 0; k < PTS; k++) MIX(lane[i].pt[k]); }
        break;
    default: break;
    }
    return h;
}

static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(glo_page2); MIX(sel); MIX(set.key); MIX(set.concert); MIX(set.pure); MIX(dir_pub);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    if (page == P_SEQ) { MIX(seqset.rate); MIX(seqset.gate); MIX(seq.n); MIX(seqset.motion); MIX(lanes_used()); }
    if (page == P_GLO) { MIX(set.scale); MIX(set.snap); MIX(set.tempo); MIX(set.ch); MIX(set.sync_int); MIX(bpm_now()); MIX(clk_ext()); }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t whole)
{
    switch (page) {
    case P_HOME: draw_home_pic(); if (whole) draw_home_rows(); break;
    case P_FX: draw_fx_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_SPACE + k), C_AMBER); break;
    case P_EDIT: draw_edit_pic(); if (whole) draw_edit_rows(); break;
    case P_ENV: draw_env_pic(); if (whole) draw_env_rows(); break;
    case P_LFO: draw_lfo_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_LFO_TGT + k), C_INK); break;
    case P_ARP: draw_arp_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_ARP_PAT + k), C_AMBER); break;
    case P_SEQ: draw_seq_pic(); if (whole) draw_seq_rows(); break;
    default: draw_glo_pic(); if (whole) draw_glo_rows(); break;
    }
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

/* ----------------------------------------------------------------------------------------------- the loop */
#define NBTN 18u
static void app_main(void)
{
    uint32_t held_since[NBTN] = {0};
    uint32_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF, sel_pushed = 0;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u, drawn_line = ~0u;
    static char msg[48];
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set.ver = SET_VER; set.ch = 0; set.sync_int = 0; set.tempo = 100; set.key = 0; set.scale = 0;
        set.snap = 1; set.pure = 0; set.octave = 0; set.concert = 0;
    }
    if (set.ch > 16u) set.ch = 0;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 100;
    if (set.key > 11u) set.key = 0;
    if (set.scale >= SCALE_COUNT) set.scale = 0;
    if (set.octave < -2 || set.octave > 2) set.octave = 0;
    if (set.concert < -50 || set.concert > 50) set.concert = 0;
    set.sync_int &= 1u;
    set.snap &= 1u;
    set.pure &= 1u;
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    presets_init();
    preset_load(0);
    sound_publish();
    /* (at power-on nothing sounds until a key is pressed) */

    draw_boot_logo();
    uint32_t boot_started = fm1_ms;
    for (;;) {
        if (mirror_poll()) drawn_page = 0xFF;
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* ---- buttons: pages on press; holds; taps on release */
        for (uint32_t i = 0; i < NBTN; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= ~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= bit; else was_on_page &= ~bit;
                    page = to;
                }
                if (i == BTN_OCT_DOWN || i == BTN_OCT_UP) {
                    set.octave = (int8_t)step_clamp(set.octave, i == BTN_OCT_UP ? 1 : -1, -2, 2);
                    char *p = put_str(msg, "OCTAVE ");
                    if (set.octave) put_num(p, set.octave, 1); else put_str(p, "0");
                    say(msg);
                }
                if (i == BTN_SEL) sel_pushed = 0;
            }
            /* SEL held: the air valve, open as long as it is held (silence; the bellows goes back to the middle) */
            if (i == BTN_SEL && (held_b & bit) && !(rec_on && !clk_run) && now - held_since[i] >= VALVE_MS && !sel_pushed) {
                say("THE AIR VALVE: THE BELLOWS GOES BACK");
                sel_pushed = 1;
                ev_send(EV_VALVE, 0, 1);
            }
            if ((held_b & bit) && !(long_done & bit) && now - held_since[i] >= LONG_MS && !(b & bit)) {
                if (i == BTN_SEQ && page == P_SEQ) { long_done |= bit; seq.n = 0; say("SEQ NOTES CLEARED"); }
                if (i == BTN_REC) { long_done |= bit; motion_clear(); say("MOTION CLEARED"); }
                if (i == BTN_ARP) {
                    long_done |= bit;
                    pat.v[PR_ARP_LATCH] = !pat.v[PR_ARP_LATCH];
                    if (pat.v[PR_ARP_LATCH]) { pat.v[PR_ARP_ON] = 1; say("ARP LATCH: LET GO, IT PLAYS ON"); }
                    else { arp_unlatch(); say("ARP LATCH OFF"); }
                }
            }
            if ((rel & bit) && !(long_done & bit)) {
                if (i == BTN_EDIT && (was_on_page & bit)) sel = (uint8_t)((sel + 1u) % EDIT_PAGES);
                if (i == BTN_GLO && (was_on_page & bit)) glo_page2 = !glo_page2;
                if (i == BTN_LFO && (was_on_page & bit)) { pat.v[PR_LFO_ON] = !pat.v[PR_LFO_ON]; say(pat.v[PR_LFO_ON] ? "LFO ON" : "LFO OFF"); }
                if (i == BTN_ARP && (was_on_page & bit)) {
                    all_off();
                    pat.v[PR_ARP_ON] = !pat.v[PR_ARP_ON];
                    say(pat.v[PR_ARP_ON] ? "ARP ON" : "ARP OFF");
                }
                if (i == BTN_PLAY) clock_toggle();
                if (i == BTN_REC) {
                    rec_on = !rec_on;
                    rec_fresh = rec_on && !clk_run;
                    if (rec_on) page = P_SEQ;
                    say(rec_on ? (clk_run ? "REC: TURN KNOBS, PLAY KEYS" : "REC: PLAY THE NOTES") : "RECORDED");
                }
                if (i == BTN_SEL) {
                    if (sel_pushed) { ev_send(EV_VALVE, 0, 0); sel_pushed = 0; message = 0; }   /* (the valve shuts) */
                    else if (rec_on && !clk_run) { seq_record(0); say("A REST"); }
                    else { ev_send(EV_TURN, 0, 0); say("THE BELLOWS TURNS"); }
                }
            }
        }
        if (b & (1u << BTN_SAVE)) {             /* SAVE: the sound into a USER slot, and the settings */
            uint8_t slot = preset >= FACTORY ? preset : last_user;
            store.user[slot - FACTORY] = pat;
            store.magic = PRESET_MAGIC;
            note_send(2, 0, 0, 0);
            int ok = blob_save(PRESET_BLOB, &store, sizeof store) >= 0;
            settings_save(&set, sizeof set);
            preset = last_user = slot;
            char *p = put_str(msg, ok ? "SAVED TO " : "COULD NOT SAVE ");
            preset_name(slot, p);
            say(msg);
        }

        /* ---- encoders: SELECT the EDIT page; ALGORITHM its engine; PRESETS a sound */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) {
            sel = (uint8_t)step_clamp(sel, e, 0, EDIT_PAGES - 1);
            page = P_EDIT;
            say(part_names[sel]);
        }
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            param_turn(PR_ENG, e);
            put_str(put_str(msg, "ENGINE: "), engine_names[pat.v[PR_ENG] % ENGINES]);
            say(msg);
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e) {
            all_off();
            preset_load((uint8_t)step_clamp(preset, e, 0, FACTORY + USERS - 1));
            preset_name(preset, msg);
            say(msg);
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) edit_page(page, steps);

        /* ---- the keys: each a button (F3 + its number); on the GLO page a key is the KEY */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys, up = prev_keys & ~keys;
        prev_keys = keys;
        keys_down = keys & ((1u << NB) - 1u);
        for (uint32_t k = 0; k < NB; k++) {
            uint8_t note = (uint8_t)(NOTE0 + k);
            if (up >> k & 1u) play(0, note);
            if (down >> k & 1u) {
                if (page == P_GLO) { glo_key(note); put_str(put_str(msg, "KEY "), pc_names[set.key % 12u]); say(msg); }
                else play(1, note);
            }
        }

        midi_poll(0);
        motion_poll(now);
        sound_publish();
        if (message && now - message_at > 1500u && !sel_pushed) message = 0;

        /* ---- LEDs: the keys held lit; the keys whose note now (the bellows' way) is the key's own note glow: home */
        for (uint32_t k = 0; k < NB; k++) {
            int32_t pc = (((btn_p[dir_pub][k][0] + 128) >> 8) - (int32_t)set.key + 1200) % 12;
            fm1_led_key(KEY_LED(k), keys >> k & 1u);
            fm1_led_key_glow(KEY_LED(k), pc == 0);
        }
        static uint32_t beat_seen, beat_t;
        if (clk_ui_beat != beat_seen) { beat_seen = clk_ui_beat; beat_t = now; }
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key_glow(BTN_FX, pat.v[PR_REVERB] || pat.v[PR_ECHO]);
        fm1_led_key(BTN_SEL, valve_pub || (sag_pub > 0 && (now / 150u) % 2u == 0) || (turn_pub > 0));   /* (blinks: the air
                                                                                                      * runs out) */
        fm1_led_key_glow(BTN_SEL, dir_pub);
        fm1_led_key(BTN_OCT_UP, set.octave > 0);
        fm1_led_key(BTN_OCT_DOWN, set.octave < 0);
        fm1_led_key(BTN_PLAY, clk_run && now - beat_t > 90u);
        fm1_led_key(BTN_REC, rec_on && (now / 300u) % 2u == 0);
        fm1_led_key_glow(BTN_REC, lanes_used() != 0);
        fm1_led_key(BTN_HOME, page == P_HOME || lim_pub < 26000);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key_glow(BTN_SEQ, seq.n != 0);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV);
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, pat.v[PR_LFO_ON] && pat.v[PR_LFO_DEPTH]);
        fm1_led_key(BTN_ARP, page == P_ARP);
        fm1_led_key_glow(BTN_ARP, pat.v[PR_ARP_ON]);
        fm1_led_key(BTN_GLO, page == P_GLO);
        fm1_led_key(BTN_SAVE, message && message == msg && now - message_at < 1500u && preset >= FACTORY);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (whole) {
            lcd_fill(0, 0, 240, 240, C_BG);
            ui_divider(40, C_RULE);
            ui_divider(211, C_RULE);
            drawn_page = page;
            drawn_footer = drawn_line = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        char tb[32];
        const char *title = page_title(page, tb);
        uint32_t ts = 2166136261u;
        for (const char *c = title; *c; c++) ts = (ts ^ (uint8_t)*c) * 16777619u;
        ts ^= (uint32_t)page << 24 ^ (uint32_t)title_colour(page) * 31u;
        if (ts != title_state) {
            lcd_fill(UI_LEFT, 10, UI_WIDTH - UI_BATTERY_WIDTH - 4u, 26, C_BG);
            ui_text(UI_LEFT, 13, UI_WIDTH - UI_BATTERY_WIDTH - 8u, &UI_LARGE, title, title_colour(page), 0);
            title_state = ts;
        }
        uint32_t ls = (uint32_t)(out_lev_pub >> 9) ^ (uint32_t)preset << 12 ^ (uint32_t)pat.v[PR_INSTR] << 17 ^
                      (uint32_t)dir_pub << 21 ^ (uint32_t)(lim_pub < 30000) << 22 ^ (uint32_t)page << 26;
        if (ls != drawn_line) { draw_sound_line(); drawn_line = ls; }
        uint32_t ps = page_state(page), rs = row_state(page);
        if (whole || ps != drawn_state || rs != drawn_rows) {
            draw_page(page, whole || rs != drawn_rows);
            drawn_state = ps;
            drawn_rows = rs;
        }
        uint32_t fs = (uint32_t)(uintptr_t)message ^ message_at * 31u ^ (uint32_t)page << 3 ^ (uint32_t)pat.v[PR_ARP_ON] << 9 ^
                      (uint32_t)rec_on << 10 ^ (uint32_t)sel << 11 ^ (uint32_t)glo_page2 << 13 ^ (uint32_t)pat.v[PR_BELLOWS] << 14 ^
                      (uint32_t)clk_run << 15 ^ (uint32_t)(seq.n != 0) << 16 ^ lanes_used() << 17;
        if (fs != drawn_footer) {
            if (message) ui_footer(message, C_INK); else draw_footer(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { draw_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
