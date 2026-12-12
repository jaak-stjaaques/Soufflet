#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SOUFFLET's sound check: the firmware on the computer (the host build), driven through the FM-1's panel.

  python3 tests/sound_check.py

  STILL     at power-on nothing sounds until a key is pressed
  PUSH      every key, pushing: the plain tone (HAZE, AIR 0, one reed), against the layout (MELODEON in C), in cents
  PULL      SEL turns the bellows: every key, pulling, its other note
  AIR       BELLOWS AIR: one key held, the air runs out and the bellows turns by itself, again and again: the note
            goes back and forth between its two notes
  SAG       SAG 100 %, BELLOWS SEL: one key held until the air is gone: the note goes flat and quiet, then silence;
            SEL: the bellows turns, the other note comes
  VALVE     SEL held: the air valve: silence while it is open
  BEAT      BELLOWS BEAT, 2 BEATS at 100 BPM: a turn every 1.2 s
  KNOB      BELLOWS KNOB: knob 4 on HOME to the right pulls, to the left pushes; left alone, the sound fades
  ENGINES   every engine with every REEDS: a chord, under the ceiling, not silent
  SOUNDS    every factory sound: a chord and a phrase. LEVEL (RMS while it plays), PEAK, DC
  WORST     every key at once, the left hand too, three reeds, the space, the echo, the LFO
  LATCH     hold ARP: the arpeggio goes on once the keys are let go
  KEY       a key pressed on the GLO page is the new KEY: the instrument in E
A scenario FAILS when PEAK > 17500 (the soft ceiling sits at 16000), the DC > 300, a pitch is off by more than 4 cents,
a sound is silent, or something above does not happen. The WAVs: build/host/check/."""
import array
import math
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/host/check"
BIN = OUT / "dinghy"
FS = 44100

OCT_DN, OCT_UP, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC = range(14)
E_SEL, E_ALG, K1, K2, K3, K4, E_PRE = range(7)
FACTORY = ["FIRST BREATH", "BAYOU WALTZ", "KITCHEN SESSION", "PANDERO", "ALPINE PASS", "MORRIS SIDE", "FRONT PORCH",
           "MILONGA FOG"]
fails = []

# the MELODEON in C, as dinghy.c builds it: the keys from F3; the outer row the white keys from A3, the inner row the
# black keys from A#3 (the outer row an octave down); semitones from C4
ROW = [[-17, -12, -8, -5, 0, 4, 7, 12, 16, 19, 24, 28, 31, 36], [-13, -10, -5, -1, 2, 7, 11, 14, 17, 21, 23, 26, 29, 33]]
ROW1_KEY = [4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]
ROW2_KEY = [5, 8, 10, 13, 15, 17, 20, 22, 25]
LAY = [{}, {}]
for d in range(2):
    for i, k in enumerate(ROW1_KEY):
        LAY[d][k] = 60 + ROW[d][i]
    for j, k in enumerate(ROW2_KEY):
        LAY[d][k] = 60 + ROW[d][j + 3] - 12
    LAY[d][0] = 60 + (-24 if d == 0 else -17)   # BASS: C2 / G2
    LAY[d][2] = 60 + (-19 if d == 0 else -22)   # BASS: F2 / D2
TREBLE = ROW1_KEY + ROW2_KEY


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wno-unused-function", "-DDINGHY_HOST", '-DAPP_VER="check"',
                    "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-o", str(BIN), "firmware/src/dinghy.c"],
                   cwd=ROOT, check=True)


def run(name, lines, end):
    script = OUT / f"{name}.txt"
    script.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    subprocess.run([str(BIN), str(OUT / name), str(script)], cwd=ROOT, check=True, capture_output=True, text=True)
    with wave.open(str(OUT / f"{name}.wav")) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    return a[0::2]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x)) if x else 0.0


def seg(a, t0, t1):
    return a[int(t0 * FS):int(t1 * FS)]


def freq(x):
    """The frequency of a clean tone: upward zero crossings, interpolated."""
    c = []
    for i in range(1, len(x)):
        if x[i - 1] < 0 <= x[i]:
            c.append(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]))
    return (len(c) - 1) * FS / (c[-1] - c[0]) if len(c) > 2 else 0.0


def cents(f, midi):
    return 1200 * math.log2(f / (440 * 2 ** ((midi - 69) / 12))) if f > 0 else 9999.0


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        fails.append(what)


# the plain tone: HAZE, AIR 0, one reed; no click, no wheeze, no onset; no reverb; SAG 0, the biggest TANK;
# the bellows turned by SEL only. FIRST BREATH: a melodeon in C
def plain(bellows=3, sag=-50, tank=50):
    return ["100 btn 6", f"150 enc {K1} 5", f"200 enc {K2} -50", f"250 enc {K4} -10",
            "300 btn 6", f"350 enc {K1} {tank}", f"400 enc {K2} {sag}",
            "450 btn 6", f"500 enc {K3} -50", f"550 enc {K4} -50",
            "600 btn 4", f"650 enc {K4} -50",
            "700 btn 2", f"750 enc {K2} -50",
            "800 btn 8", f"850 enc {K3} {bellows}"]


def still():
    print("STILL")
    a = run("still", ["1500 keys 0x800", "2500 keys 0"], 3000)
    quiet, tone = rms(seg(a, 0.2, 1.4)), rms(seg(a, 1.8, 2.4))
    check(quiet < 5 and tone > 500, f"at power-on silence (RMS {quiet:.0f}), a key: its note (RMS {tone:.0f})")


def keys_pitch(name, turn):
    lines, t = plain(), 1500
    if turn:
        lines += [f"{t} btn {SEL}"]
        t += 500
    t0 = t
    order = [0, 2] + TREBLE
    for k in order:
        lines += [f"{t} keys {1 << k}", f"{t + 400} keys 0"]
        t += 500
    a = run(name, lines, t + 200)
    worst, bad = 0.0, []
    for i, k in enumerate(order):
        ts = t0 / 1000 + i * 0.5
        c = cents(freq(seg(a, ts + 0.12, ts + 0.38)), LAY[turn][k])
        worst = max(worst, abs(c))
        if abs(c) > 4:
            bad.append(f"key {k}: {c:+.0f}")
    if bad:
        print("    " + ", ".join(bad))
    return worst


def push_pull():
    print("PUSH")
    w = keys_pitch("push", 0)
    check(w <= 4, f"25 keys pushing (the basses, both rows) within {w:.1f} cents of the layout")
    print("PULL")
    w = keys_pitch("pull", 1)
    check(w <= 4, f"SEL turned the bellows: 25 keys pulling within {w:.1f} cents of their other notes")


def track(a, t0, t1, step=0.1):
    """the frequency every STEP seconds"""
    out = []
    t = t0
    while t + step <= t1:
        out.append(freq(seg(a, t, t + step)))
        t += step
    return out


def which(f, lo, hi):
    """0: near LO, 1: near HI, -1: neither (a turn, the sag)"""
    if f <= 0:
        return -1
    c0, c1 = abs(1200 * math.log2(f / lo)), abs(1200 * math.log2(f / hi))
    return 0 if c0 < 40 else 1 if c1 < 40 else -1


def ways(fs, lo, hi):
    w = [which(f, lo, hi) for f in fs]
    w = [x for x in w if x >= 0]
    return sum(1 for i in range(1, len(w)) if w[i] != w[i - 1]), w


C4, D4 = 261.63, 293.66


def air():
    print("AIR")
    a = run("air", plain(bellows=0, sag=0, tank=-50) + ["1500 keys 0x800", "13500 keys 0"], 14000)
    turns, w = ways(track(a, 1.6, 13.4), C4, D4)
    check(turns >= 3 and 0 in w and 1 in w, f"one key held, AIR: the bellows turned {turns} times by itself (C4 <-> D4)")


def sag():
    print("SAG")
    a = run("sag", plain(bellows=3, sag=50, tank=-50) + ["1500 keys 0x800", "6500 btn 3", "8000 keys 0"], 8500)
    f0 = freq(seg(a, 1.7, 1.9))
    fl = track(a, 1.6, 6.4, 0.1)
    lv = [rms(seg(a, 1.6 + i * 0.1, 1.7 + i * 0.1)) for i in range(48)]
    flat = min((cents(f, 60) for f, l in zip(fl, lv) if f > 0 and l > 80), default=0)
    end = rms(seg(a, 6.0, 6.4))
    back = freq(seg(a, 7.0, 7.4))
    check(abs(cents(f0, 60)) < 4 and flat < -15 and end < 40 and abs(cents(back, 62)) < 4,
          f"SAG 100 %: C4 ({cents(f0, 60):+.0f} c) sags to {flat:+.0f} cents, then silence (RMS {end:.0f}); "
          f"SEL: D4 ({cents(back, 62):+.0f} c)")


def valve():
    print("VALVE")
    a = run("valve", plain() + ["1500 keys 0x800", f"2500 btndown {SEL}", f"3500 btnup {SEL}", "4500 keys 0"], 5000)
    on, shut, again = rms(seg(a, 2.0, 2.4)), rms(seg(a, 3.0, 3.4)), rms(seg(a, 4.0, 4.4))
    check(on > 500 and shut < on * 0.05 and again > 500,
          f"SEL held: the air valve: silence (RMS {shut:.0f}, {on:.0f} before, {again:.0f} after)")


def beat():
    print("BEAT")
    a = run("beat", plain(bellows=1, sag=0) + ["1500 keys 0x800", "7500 keys 0"], 8000)
    turns, _ = ways(track(a, 1.6, 7.4, 0.05), C4, D4)
    check(4 <= turns <= 6, f"BEAT, 2 BEATS at 100 BPM: {turns} turns in 5.8 s (a turn every 1.2 s)")


def knob():
    print("KNOB")
    a = run("knob", plain(bellows=2, sag=0) + ["1500 keys 0x800", f"1600 enc {K4} 3", f"1800 enc {K4} 2",
                                                 f"5000 enc {K4} -4", f"5200 enc {K4} -3", "6500 keys 0"], 7000)
    pull, gone, push = freq(seg(a, 1.85, 2.05)), rms(seg(a, 4.3, 4.8)), freq(seg(a, 5.25, 5.45))
    lv = rms(seg(a, 1.85, 2.05))
    check(abs(cents(pull, 62)) < 5 and gone < lv * 0.1 and abs(cents(push, 60)) < 5,
          f"KNOB: right: pulls (D4, {cents(pull, 62):+.0f} c), left alone: fades (RMS {lv:.0f} -> {gone:.0f}), "
          f"left: pushes (C4, {cents(push, 60):+.0f} c)")


def stats(a, t0, t1):
    s = seg(a, t0, t1)
    return rms(s), max(abs(v) for v in s), sum(s) / len(s)


def engines():
    print("ENGINES")
    for e, en in enumerate(["REED", "CUP", "HAZE"]):
        for r, rn in enumerate(["DRY", "SWING", "MUSETTE", "WET", "LOW OCTAVE", "HIGH OCTAVE", "L-M-M"]):
            lines = ["100 btn 6", f"150 enc {K1} -5", f"200 enc {K1} {e}", f"250 enc {K4} -10", f"300 enc {K4} {r}",
                     "400 btn 8", f"450 enc {K3} 3",
                     "1000 keys 0x4882", "3000 btn 3", "5000 keys 0"]
            a = run(f"eng_{en}_{r}", lines, 5500)
            lv, pk, dc = stats(a, 1.0, 5.0)
            check(500 < lv and pk < 17500 and abs(dc) < 300, f"{en:5s} {rn:12s} LEVEL {lv:5.0f}  PEAK {pk:5d}  DC {dc:+.0f}")


def sounds():
    print("SOUNDS")
    for i, nm in enumerate(FACTORY):
        lines = [f"200 enc {E_PRE} {i}", "1000 keys 0x4882", "3000 keys 0x80000", "3500 keys 0x200000",
                 "4000 keys 0x1000000", "4500 keys 0x4000", "5500 keys 0"]
        a = run(f"sound_{i}", lines, 6500)
        lv, pk, dc = stats(a, 1.0, 5.5)
        check(700 < lv < 9000 and pk < 17500 and abs(dc) < 300, f"{nm:16s} LEVEL {lv:5.0f}  PEAK {pk:5d}  DC {dc:+.0f}")


def worst():
    print("WORST")
    lines = ["100 btn 6", f"150 enc {K4} 3", f"200 enc {K2} 50", "250 btn 6", f"300 enc {K2} 50",
             "350 btn 6", f"400 enc {K1} 50", f"450 enc {K2} 50", f"500 enc {K3} 50", f"550 enc {K4} 50",
             "600 btn 2", f"650 enc {K1} 50", f"700 enc {K2} 50", f"750 enc {K4} 50",
             "800 btn 5", f"850 enc {K3} 50", "900 btn 5",
             "1000 keys 0x7FFFFFF", "6000 keys 0"]
    a = run("worst", lines, 7000)
    lv, pk, dc = stats(a, 1.0, 6.5)
    check(pk < 17500 and abs(dc) < 300 and lv > 500, f"every key, the left hand, WET, all up: LEVEL {lv:.0f}  PEAK {pk}  DC {dc:+.0f}")


def latch():
    print("LATCH")
    a = run("latch", plain() + [f"1000 btndown {ARP}", f"1900 btnup {ARP}", "2000 keys 0x880", "2600 keys 0"], 5000)
    on = rms(seg(a, 3.5, 4.5))
    check(on > 300, f"ARP LATCH: the keys let go, the arpeggio plays on (RMS {on:.0f})")


def key():
    print("KEY")
    a = run("key", plain() + ["1000 btn 7", "1100 keys 0x800", "1200 keys 0", "1400 btn 8", "1600 keys 0x800", "2400 keys 0"], 2700)
    f = freq(seg(a, 1.8, 2.2))
    check(abs(cents(f, 64)) < 4, f"GLO: a key (E) is the new KEY: the key that pushed C4 pushes E4 ({cents(f, 64):+.1f} c)")


if __name__ == "__main__":
    build()
    for f in [still, push_pull, air, sag, valve, beat, knob, engines, sounds, worst, latch, key]:
        f()
    print()
    print("ALL SOUND CHECKS PASSED" if not fails else f"{len(fails)} FAILED")
    sys.exit(1 if fails else 0)
