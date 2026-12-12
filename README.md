# SOUFFLET

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="SOUFFLET boot screen: one round button split in two, terracotta above for push and blue-grey below for pull, a ring of air round it that empties and turns into the other colour">
  <img src="docs/screenshots/home-pull.png" width="320" alt="HOME page: the bellows pulling, the air left; MELODEON, LOUISIANA C; four keys held, each with its pushing and pulling note; INSTRUMENT, TUNING, BELLOWS, TANK">
</p>
<p align="center">
  <img src="docs/screenshots/bellows.png" width="320" alt="EDIT BELLOWS page: the BEAT pattern over two bars, push and pull stretches; TANK, SAG, PULL TONE, BEAT">
  <img src="docs/screenshots/hands.png" width="320" alt="EDIT HANDS page: every key's two notes as dots on a line of pitches; BASSES, CHORDS, CLICK, WHEEZE">
</p>

> [!WARNING]
> Tested on a real FM-1, but use at your own risk.

SOUFFLET is a synth you **play like a bisonoric bellows instrument** (a diatonic accordion, a concertina, a harmonica),
without sounding like one, on the **M‑VAVE FM‑1**. **Every key has two notes**: one when the bellows pushes, another
when it pulls. The **air is limited**: the more notes you hold, the faster it runs out, and the notes sag (quieter,
flatter, duller) until the bellows turns round. SOUFFLET can **turn the bellows for you**, so held chords flip
between two harmonies on their own. *Soufflet*: French for bellows.

- **The bellows**: **AIR** (it turns by itself when the air runs out), **BEAT** (on a rhythm: every beat, every bar,
  3 + 1, a waltz, 3 + 3 + 2, eighths), **KNOB** (knob 4 is the bellows: right pulls, left pushes, the speed is the
  pressure), **SEL** (by hand), **LFO**. **SEL** turns it in any mode; **hold SEL**: the air valve. **TANK**, **SAG**,
  **TURN** (the dip as it turns), **PULL TONE**.
- **Pleasant harmony without theory**: the rows are built as these instruments are, pushing the home chord, pulling the
  chord that leads home. The white keys are the outer row, the black keys the inner row, the lowest four the left hand
  (two basses, two chords).
- **7 instruments and their tunings**: MELODEON (C, D, G, A), CLUB (C/F, G/C, B/C), TRIKITI (G/C, F/Bb), ORGELI (B/ES,
  A/D), ANGLO concertina (C/G, G/D, Bb/F), HARP (Richter, Paddy Richter, Country, Melody Maker), BANDO (tango, in
  minor).
- **Three engines**: **REED** (a free reed: BRIGHT, CASSOTTO), **CUP** (a harmonica in cupped hands: VOWEL, HANDS, the
  scoop), **HAZE** (the air itself sings: AIR, BLUR). **REEDS**: DRY, SWING, MUSETTE, WET, LOW OCTAVE, HIGH OCTAVE,
  L-M-M. The buttons' **CLICK**, the air's **WHEEZE**.
- **The scale comes last**: 49 scales (the first, ITS OWN, is the instrument as it is), or off. PURE, CONCERT.
- A reverb from a room to a church and a tempo echo; an LFO (SHAKE, PITCH, TIMBRE, BEATING); the ARP with **FLIP** (the
  bellows turns with its steps) and LATCH; a 32-step SEQ with 4 lanes of recorded knob moves; 8 sounds and 8 USER
  slots. Every button does what it says; one page each. Nothing sounds at power-on until you press a key.
- **Dinghy inside**: MIDI clock sync, MIDI in and out, USB audio, FM‑1 Mirror, the backup page.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.0.1** builds as `soufflet_0.0.1.fwsc` (on the `build` branch; a tagged release: `soufflet-0.0.1.fwsc`). The
host tests and the sound check pass.

## Build

SOUFFLET builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with Pillow,
the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh` (macOS:
through Docker). `sh tests/run_host.sh` runs SOUFFLET on your computer: the screens as PNG, the sound as WAV;
`python3 tests/sound_check.py` checks the notes both ways, the air running out and the sag, the valve, BEAT and KNOB,
every engine and reed set, every sound and the worst case.
Every push to `main` builds the package on GitHub and leaves it on the `build` branch. A release is a pull request that
raises the version and adds to the changelog: merging it tags it and publishes the release.

## Credits

SOUFFLET is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI,
mirror and backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work, as [ROSIN](https://github.com/jaak-stjaaques/Rosin) has
it. The scales, the ARP, the SEQ, the motion lanes and the look of the pages come from ROSIN,
[SKIRL](https://github.com/jaak-stjaaques/Skirl), [LARSEN](https://github.com/jaak-stjaaques/Larsen),
[SINEFX](https://github.com/jaak-stjaaques/SineFx), [SWELL](https://github.com/jaak-stjaaques/Swell),
[LOOPHEADS](https://github.com/jaak-stjaaques/LOOPHEADS-public) and [BUOY](https://github.com/jaak-stjaaques/BUOY). The
screen font is [IBM Plex Mono](https://github.com/IBM/plex). The ideas are the accordion, concertina, harmonica and
bandoneon players' and makers': two notes a button, the rows, the musette's beating reeds, the cassotto, the air valve,
the bellows shake.

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices
and list the separately licensed assets.
