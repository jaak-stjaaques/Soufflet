# SOUFFLET operator manual

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen: one round button split in two, terracotta above and blue-grey below, a ring of air round it that empties and turns into the other colour"></p>

SOUFFLET is a synth you **play like a bisonoric bellows instrument**: a diatonic accordion (a melodeon), a concertina,
a harmonica. On those, **every button has two notes**: one when the bellows **pushes**, another when it **pulls**. And
the air runs out: the more notes you hold, the faster the bellows reaches its end, and the notes **sag** (quieter,
flatter, duller) until you **turn the bellows round**. Then every held note jumps to its other note.

SOUFFLET turns the bellows for you, if you like: **when the air runs out**, **on a rhythm**, **with the LFO**, or by
**a knob** you turn like a bellows. Hold a few keys and the chord flips back and forth between two harmonies on its
own. The rows are built the way these instruments are: **pushing gives the home chord, pulling the chord that leads
home**. So whatever keys you hold, it fits. No theory needed.

```
 keys / MIDI / ARP / SEQ ─► each key: its PUSH note and its PULL note (the INSTRUMENT, its TUNING, the SCALE)
                                         │
              the BELLOWS: which way ────┤◄── AIR / BEAT / KNOB / SEL / LFO turn it   (SEL held: the air valve)
              how much air is left ──────┤    the TANK, the SAG at the end, the TURN's dip
                                         ▼
                              REED / CUP / HAZE, one to three REEDS a note ─┬─► SPACE (reverb) ─┐
                              the buttons' CLICK, the air's WHEEZE ─────────┴─► ECHO ───────────┴─► LIMITER ─► out
```

**Nothing sounds until you press a key.** Then it sounds as long as there is air.

## What a bellows instrument does that you might not expect

SOUFFLET copies these, because they are what make these instruments feel the way they do:

- **Two notes a button.** A melodeon's button, a concertina's button, a harmonica's hole: one note pushing (blowing),
  another pulling (drawing). The same key gives you a C one moment and a D the next. HOME shows each held key's two
  notes: the one sounding bright, the other dim.
- **The home chord and the way back to it.** The rows are laid out so that pushing gives the notes of the key's own
  chord (C E G in C), and pulling gives most of the chord that leads back to it (G B D, and F A). Hold any keys and turn
  the bellows: you go from home to away and back. That back-and-forth is the melodeon's whole sound.
- **The left hand.** The lowest four keys (F3, F#3, G3, G#3) are the left-hand buttons: a **bass** and a **chord**,
  then a second bass and chord. They are two-way too: the bass and chord of home pushing, of the way back pulling. The
  chord buttons play three notes.
- **Limited air.** The bellows has only so far to go. The more notes, the faster it gets there, and low notes take more
  air than high ones. Near the end the pressure drops: the notes get quieter, go a little flat, lose their edge (SAG),
  until nothing comes. A turn gives back all the way the bellows has come.
- **The turn.** Turning a bellows round is not instant: for a moment there is no pressure, the sound dips, and comes
  back with the other notes (TURN).
- **The air valve.** A real accordion has a button that lets air in or out without a sound, to bring the bellows back
  to the middle. **Hold SEL.**
- **Reeds.** An accordion's note is a free reed, a thin brass tongue swinging through a slot. Many have two or three
  reeds a note, tuned a few cents apart so they beat against each other: the shimmer of the French musette, the "wet"
  Irish and Cajun sound. Others add a reed an octave down or up (REEDS).
- **Every country built its own.** A one-row melodeon from Louisiana, a two-row club accordion, the Basque trikitixa,
  the Swiss Schwyzerörgeli, the English Anglo concertina, the 10-hole harmonica, the Argentinian bandoneon: each with
  its keys and its rows (INSTRUMENT, TUNING).

## The first minute

1. Press a key: its note sounds, pushing. The bellows on HOME starts to close, the air bar under it goes down.
2. Hold three or four keys. The air goes faster; near the end the bar turns red and the chord sags. With **BELLOWS:
   AIR** (the first sound) the bellows turns by itself: every note jumps to its other note. Keep holding: it goes on
   turning, back and forth.
3. Tap **SEL**: the bellows turns now, whenever you like. **Hold SEL**: the air valve, silence; let go and play on.
4. Turn knob 3 on HOME (**BELLOWS**) to **BEAT**: it turns on the beat (EDIT BELLOWS: which pattern). Held chords flip
   in rhythm.
5. **BELLOWS: KNOB**: knob 4 is the bellows. Turn it right: it pulls (opens); left: it pushes (closes). How fast you turn
   it is how hard you press: stop turning and the sound fades.
6. Turn knob 1 (**INSTRUMENT**) and knob 2 (**TUNING**). **PRESETS** browses the 8 sounds. **SAVE** keeps yours in a
   USER slot.

## The buttons

| Button | What it does |
| --- | --- |
| **HOME** | INSTRUMENT, TUNING, BELLOWS, TANK (with BELLOWS KNOB: the bellows itself). The picture: the bellows, its way, the air left; the instrument, its tuning, the keys held with their two notes. |
| **EDIT** | Three pages (EDIT again to go round, or turn SELECT): **REEDS**, **BELLOWS**, **HANDS**. |
| **ENV** | ATTACK, RELEASE, TURN (the dip of a turn), CHIFF (the engine's onset). |
| **FX** | SPACE (the size of the room), REVERB (how much), ECHO TIME, ECHO (how much, and how many repeats). |
| **LFO** | TARGET, RATE, DEPTH, SHAPE. LFO again: on / off. |
| **ARP** | PATTERN, RATE, RANGE, FLIP. ARP again: on / off. **Hold ARP: LATCH**. |
| **SEQ** | The sequencer and the motion lanes. Hold SEQ: clear the notes. |
| **GLO** | KEY, SCALE, SCALE ON / OFF, PURE. GLO again: TEMPO, CONCERT, MIDI CH, SYNC. On GLO, the keys choose the KEY. |
| **SEL** | **Turns the bellows** now, in every BELLOWS mode. **Hold it**: the air valve (silence; the bellows goes back to the middle; let go to play again). Its light glows while the bellows pulls, lights during a turn and blinks when the air runs out. While recording notes with the transport stopped: a rest. |
| **OCT− / OCT+** | The whole instrument an octave down or up (−2 .. +2). |
| **PLAY** | Starts and stops the SEQ and the motion lanes. With BELLOWS BEAT, the turns follow its beats. |
| **REC** | Records keys into the SEQ, and with PLAY running, knob moves into the motion lanes. Hold REC: clear the motion. |

| Encoder | |
| --- | --- |
| **SELECT** | The EDIT page: REEDS, BELLOWS, HANDS |
| **ALGORITHM** | The engine: REED, CUP, HAZE |
| **PRESETS** | The sounds: 8 factory, 8 USER |

The keys' lights: lit while held. A key **glows** when its note, the way the bellows goes now, is the key's own note
(C in C): home. Turn the bellows and other keys glow.

## HOME: the instrument, the tuning, the bellows

<p align="center"><img src="screenshots/home.png" width="320" alt="HOME pushing: the bellows in terracotta, PUSH, the air bar; MELODEON, LOUISIANA C; four keys held, their pushing notes C3+ E3 C4 G4 bright, their pulling notes G2+ G3 D4 B4 dim; INSTRUMENT MELODEON, TUNING C, BELLOWS SEL, TANK 7.3 S"> <img src="screenshots/home-pull.png" width="320" alt="HOME after SEL turned the bellows: the bellows in blue-grey, PULL; the same keys, now their pulling notes bright"></p>

- **INSTRUMENT** (knob 1): the kind of instrument. Turning it brings its first tuning, its engine, its reeds, its tank
  and its tone.
- **TUNING** (knob 2): that instrument's tunings: its key and its rows (for the harmonica: which holes are retuned).
- **BELLOWS** (knob 3): who turns the bellows.
  - **AIR**: it turns by itself when the air runs out. The natural one: the more you hold, the sooner it turns.
  - **BEAT**: on a rhythm, with the tempo (EDIT BELLOWS, BEAT: the pattern). The PLAY transport and a MIDI clock lead it.
  - **KNOB**: knob 4 on HOME is the bellows. Right: pull (open). Left: push (close). The faster you turn, the harder the
    pressure and the brighter the reeds; stop and the sound fades in about half a second. And the air still runs out.
  - **SEL**: only SEL turns it. When the air is gone, the sound dies until you turn.
  - **LFO**: the LFO turns it: pushing while it is up, pulling while it is down (its RATE and SHAPE; the LFO need not be
    on).
- **TANK** (knob 4): how much air the bellows holds: how long a three-note chord can sound in one way, from 1.5 s to 20 s.
  Low notes take more air, high ones less.

The picture: the **bellows**, as wide as it is open, its folds in the colour of its way (terracotta pushing, blue-grey
pulling), brighter the harder the pressure; under it **PUSH**, **PULL** or **VALVE**, and the **air** left in this
way (red in the last stretch: the sag). Then the instrument, where it comes from and its tuning, and the **keys held**
(up to four): each its pushing note over its pulling note, the one sounding bright. A chord shows its root and **+**.

| INSTRUMENT | From | Its TUNINGS | Rows | Reeds, engine |
| --- | --- | --- | --- | --- |
| **MELODEON** | Louisiana (the one-row Cajun accordion; the Irish one-row too) | **C**, **D**, **G**, **A** | one row (the inner row: the same an octave down) | SWING, REED |
| **CLUB** | Germany (the club-system accordion, also Irish) | **C/F**, **G/C** (two rows a fourth apart; the first two inner keys are helper buttons for the notes the rows lack: C#/D#, G#/A#), **B/C** (two rows a semitone apart: every note) | two | MUSETTE, REED |
| **TRIKITI** | the Basque Country (the trikitixa) | **G/C**, **F/Bb** | two, a fourth apart | DRY and bright, REED |
| **ORGELI** | Switzerland (the Schwyzerörgeli) | **B/ES** (the Swiss name for B♭/E♭), **A/D** | two, a fourth apart | L-M-M, REED |
| **ANGLO** | England (the Anglo concertina) | **C/G**, **G/D**, **Bb/F** | two, a fifth apart | DRY, REED, a small tank |
| **HARP** | Bohemia (the 10-hole diatonic harmonica) | **RICHTER** (the standard), **PADDY RICHTER** (blow 3 up to A: for Irish tunes), **COUNTRY** (draw 5 up to F#), **MELODY MAKER** (blow 3, draw 5 and draw 9 retuned: a major scale all the way) | one (holes 1-10 on the ten highest white keys, from E4; lower holes added under them) | DRY, CUP, a small tank: lungs |
| **BANDO** | Buenos Aires (the bandoneon) | **TANGO A**, **TANGO D**, **TANGO E** | two, a fourth apart, in minor: pushing the minor home chord, pulling the dominant seventh with its leading tone | HIGH OCTAVE, REED, a big tank |

These are the instruments' ideas, not copies of any one instrument: makers and players differ, and the real bandoneon
keyboard is famously irregular. SOUFFLET's bandoneon is built like the others, but in minor.

How the keys are laid out, on every instrument:

- **The white keys from A3 up are the outer row** (14 buttons, low to high). Pushing climbs the home chord (in C: G C E G
  C E G ...), pulling the notes between (B D G B D G B D F A B D F A). The middle ten are the harmonica's ten holes.
- **The black keys from A#3 up are the inner row** (9 buttons): the second key of a two-row instrument (a fourth or a
  fifth away, or a semitone), or on a one-row instrument the outer row again an octave down.
- **The lowest four keys are the left hand**: F3 a bass (home pushing, the way back pulling), F#3 its chord, G3 a second
  bass and G#3 its chord (the inner row's key; on a one-row instrument the subdominant pushing, the second, minor,
  pulling).

## EDIT: REEDS

<p align="center"><img src="screenshots/reeds.png" width="320" alt="EDIT REEDS: two cycles of the REED engine's wave, narrow pulses; ENGINE REED, BRIGHT 56%, CASSOTTO 40%, REEDS SWING"></p>

The sound of the reeds. **ALGORITHM** changes the engine from anywhere.

| Engine | Knob 2 | Knob 3 | Sound |
| --- | --- | --- | --- |
| **REED** | **BRIGHT**: how short the reed's puffs of air are (round and soft to buzzy and bright) | **CASSOTTO**: the accordion's wooden tone chamber: none (open, bright) to deep (dark, woody, mellow) | A free reed: a sine that only lets air through near the top of its swing. The pressure brightens it; the sag dulls it. The accordion. |
| **CUP** | **VOWEL**: the mouth's shape, OO OH AH EH EE | **HANDS**: cupped closed (dark, low, muffled) to open | A harmonica reed in cupped hands: two formants. With CHIFF (here **SCOOP**) each note slides up into place, the harmonica's bend. |
| **HAZE** | **AIR**: how much of it is breath (a soft tone to all air) | **BLUR**: the resonance, from narrow (a whistle in the air) to wide (wind) | The air itself sings: breath through a resonance at the note, with soft partials over it. When the air runs out it turns to wind. |

**REEDS** (knob 4): how many reeds a note has, and how they are tuned against each other:

| REEDS | |
| --- | --- |
| **DRY** | one reed: clean |
| **SWING** | two reeds 5 cents apart: a slow, gentle beat |
| **MUSETTE** | two reeds 16 cents apart: the beat of the Irish and Cajun box |
| **WET** | three reeds, −15, 0 and +15 cents: the French musette's shimmer |
| **LOW OCTAVE** | a reed an octave under: fuller |
| **HIGH OCTAVE** | a reed an octave over: the bandoneon's |
| **L-M-M** | low, middle and middle a little sharp: the full accordion |

The picture: two cycles of the engine's wave as it sounds now (in the colour of the way the bellows goes); with a PULL
TONE, the other way's wave dim behind it.

## EDIT: BELLOWS

<p align="center"><img src="screenshots/bellows.png" width="320" alt="EDIT BELLOWS: BELLOWS BEAT, the pattern 2 BEATS over two bars, pushing and pulling stretches in terracotta and blue-grey; TANK 7.3 S, SAG 50%, PULL TONE SAME, BEAT 2 BEATS"></p>

- **TANK** (knob 1): as on HOME: how much air.
- **SAG** (knob 2): what happens in the last 30 % of the air: NONE (full until the very end, then silence) to 100 %
  (quieter, up to 60 cents flat and duller, like a real bellows running out of pressure).
- **PULL TONE** (knob 3): pulling sounds a little different from pushing: −50 (pulling darker) to +50 (pulling brighter);
  SAME: no difference. So you hear the turn in the colour of the sound too.
- **BEAT** (knob 4): the pattern BELLOWS BEAT turns on, with the tempo: **EVERY BEAT**, **2 BEATS**, **EVERY BAR**,
  **2 BARS**, **3 + 1** (three beats one way, one the other), **WALTZ 2 + 1**, **3 + 3 + 2** (in eighths: a tresillo),
  **EIGHTHS** (the oom-pah of a fast reel).

The picture: with BELLOWS BEAT, the pattern over two bars, pushing in terracotta, pulling in blue-grey. Otherwise, how
the bellows turns, and where it is now between shut and open, with an arrow for its way. The shaded bands are the
stretches where it sags.

## EDIT: HANDS

<p align="center"><img src="screenshots/hands.png" width="320" alt="EDIT HANDS: every key's two notes as dots on a line of pitches, the left hand apart on the left; BASSES 70%, CHORDS 56%, CLICK 30%, WHEEZE 20%"></p>

- **BASSES** (knob 1): the left hand's basses' level.
- **CHORDS** (knob 2): the left hand's chords' level.
- **CLICK** (knob 3): the buttons' clack as they go down.
- **WHEEZE** (knob 4): the air's own noise, louder as the air runs out (and loud when the valve is open).

The picture: the whole layout. Every key left to right (the left hand apart, on the left), its pushing note and its
pulling note as two dots on a line of pitches (the chords as three). The way the bellows goes now is brighter; the keys
held are lit. You can see the two harmonies and how they interleave.

## ENV: the notes and the turn

<p align="center"><img src="screenshots/env.png" width="320" alt="ENV: a note's life through a turn: the onset, the note pushing in terracotta, the dip of the turn, the note pulling in blue-grey, the release; ATTACK, RELEASE, TURN, CHIFF"></p>

- **ATTACK** (knob 1) and **RELEASE** (knob 2): each note's.
- **TURN** (knob 3): how long the bellows takes to turn, 5 ms (a snap) to 290 ms (a slow swell down and up). At the
  bottom of the dip every held note changes to its other note.
- **CHIFF** (knob 4): the engine's onset, on every new note (and a little at each turn): REED a puff of air, CUP a
  **SCOOP** (the note slides up into place), HAZE a **BREATH**.

## FX

<p align="center"><img src="screenshots/fx.png" width="320" alt="SPACE: the room as an arch and the echo's repeats; SPACE, REVERB, ECHO TIME, ECHO"></p>

**SPACE** (a room to a church), **REVERB** (how much), **ECHO TIME** (1/16 to 1/2 at the tempo), **ECHO** (how much, and
how many repeats). The reverb and the echo run side by side.

## LFO

<p align="center"><img src="screenshots/lfo.png" width="320" alt="LFO ON: its shape, a dot where it is; TARGET SHAKE, RATE, DEPTH, SHAPE"></p>

**TARGET**: **SHAKE** (the bellows shake: the pressure trembling, the accordionist's tremolo), **PITCH** (a vibrato),
**TIMBRE** (BRIGHT, VOWEL or AIR moving: on CUP, the vowel opening and closing: a wah), **BEATING** (the beating reeds
further apart and closer: the musette breathing). **RATE**, **DEPTH**, **SHAPE** (SINE, TRIANGLE, SQUARE, RANDOM). LFO
again: on / off. BELLOWS **LFO** uses the LFO's RATE and SHAPE to turn the bellows, whatever its TARGET.

## ARP

<p align="center"><img src="screenshots/arp.png" width="320" alt="ARP ON: the held keys as a row of steps; PATTERN UP, RATE 1/16, RANGE, FLIP"></p>

The ARP plays the keys you hold, one after the other: **PATTERN** (UP, DOWN, UP DOWN, RANDOM, AS PLAYED), **RATE**,
**RANGE** (1 to 3 times through the keyboard, higher each time). **FLIP**: the bellows turns with the steps: OFF,
EVERY STEP (each note the other way: the harmonica's chug), EVERY 2, EVERY 4. ARP again: on / off. **Hold ARP: LATCH**:
it plays on after you let go, until you play new keys.

## SEQ and the motion lanes

<p align="center"><img src="screenshots/seq.png" width="320" alt="SEQ playing: the steps as bars; RATE, GATE, LENGTH, MOTION"></p>

**REC**, then keys: they go into the SEQ one by one (**SEL**: a rest). REC again: done. **PLAY**: it plays (**RATE**,
**GATE**, **LENGTH**). The SEQ records keys, not notes: what a step plays depends on the way the bellows goes when it
comes round. With BELLOWS BEAT, a recorded line plays in two harmonies, turning in its own rhythm.

With PLAY running, **REC** and any knob: the knob's moves are recorded into a **motion lane** (four lanes, played back
as the loop comes round; **MOTION**: OFF, HALF, AS RECORDED, DOUBLE, BACKWARDS). Hold REC: clear the motion. Hold SEQ:
clear the notes.

## GLO: the key, the scale, PURE and CONCERT

<p align="center"><img src="screenshots/glo.png" width="320" alt="GLO: the key C and the scale ITS OWN on a keyboard"> <img src="screenshots/glo2.png" width="320" alt="GLO 2: TEMPO, CONCERT, MIDI CH, SYNC"></p>

- **KEY** (knob 1, or a key pressed on this page): the instrument in another key. Every key's notes move with it.
- **SCALE** (knob 2): the scale every note is put into, last. **ITS OWN** (the first) is every note the instrument has,
  both ways, both rows, the left hand: nothing changes. Choose another (49 in all: MINOR, DORIAN, PENTATONICS, the
  Japanese and Indian scales...) and every push and pull note goes to its nearest note in it: a melodeon in minor, a
  harmonica in a raga.
- **SCALE** ON / OFF (knob 3): OFF, the layout's notes as they are.
- **PURE** (knob 4): every note tuned as a pure interval against the key (no beating between them in the chords). OFF:
  the piano's tuning, as accordions are tuned.
- **GLO 2**: **TEMPO** (BEAT, the ARP, the echo follow it), **CONCERT** (the whole instrument ±50 cents), **MIDI CH**,
  **SYNC** (AUTO: a MIDI clock leads; INTERNAL: SOUFFLET's own tempo).

## The sounds

| | |
| --- | --- |
| **FIRST BREATH** | MELODEON in C: swing reeds, BELLOWS AIR. Hold a chord and let it breathe. Where to start. |
| **BAYOU WALTZ** | MELODEON in C: wet reeds, the bellows turning in a waltz (2 + 1), a room. |
| **KITCHEN SESSION** | CLUB in B/C: musette reeds, bright, a quick turn on every beat. |
| **PANDERO** | TRIKITI in G/C: dry and bright, the bellows on the eighths, loud clicks, an echo. |
| **ALPINE PASS** | ORGELI in B/ES: low-middle-middle reeds, a big room, a slow bellows shake. |
| **MORRIS SIDE** | ANGLO in C/G: the ARP going up and down, the bellows turning every 2 steps, SEL by hand. |
| **FRONT PORCH** | HARP in Richter C: the cupped harmonica, scooped notes, the vowel moving like a wah (LFO on TIMBRE). |
| **MILONGA FOG** | BANDO in A minor: HAZE, the LFO turning the bellows slowly, a church, an echo. |

## Safe for your ears

The output goes through a DC blocker, a peak limiter and a soft ceiling at about −6 dB. The sound check
(`tests/sound_check.py`) plays everything at once (every key, the left hand, three reeds, the room, the echo, the LFO):
the peak stays under the ceiling. The HOME light comes on while the limiter is pulling hard. If the chip ever runs short
of time (many notes with three reeds), SOUFFLET plays fewer voices at once instead of crackling.

## MIDI

Notes in (on MIDI CH) are keys: 53 (F3) is the lowest key, and on up the 27 keys; past them the keyboard starts again
an octave up (and under them, an octave down). They go out as the note each key sounds when you press it. **CC 1**
(mod wheel): LFO depth. **CC 20**: BRIGHT / VOWEL / AIR. **CC 21**: CASSOTTO / HANDS / BLUR. **CC 22**: SAG. **CC 23**:
TANK. **CC 80**: the bellows' way (under 64 pushes, 64 and up pulls). **CC 81**: the air valve (64 and up: open). CC 7:
the volume. Program change: the sound. Clock in: the tempo and the transport (SYNC AUTO).
