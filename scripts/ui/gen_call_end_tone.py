#!/usr/bin/env python3
"""Generate assets/sounds/call_end.wav, the tone played when a connected call ends: a phone line's hang-up beeps.

Three identical 450 Hz sine beeps (the mainland-China busy / disconnect tone's pitch), 0.20 s on with 0.15 s of
silence between them, an 8 ms fade in and out on each beep, peak about -14 dBFS, mono 16-bit at 24 kHz (the rate of
call_ring.wav). About 0.9 s. Standard library only.

    python3 scripts/ui/gen_call_end_tone.py [out.wav]     # default: assets/sounds/call_end.wav
"""
import math, os, struct, sys, wave

RATE = 24000
PEAK = 10 ** (-14 / 20)   # about -14 dBFS
FADE = 0.008
BEEP = 0.200
GAP = 0.150
BEEPS = 3
FREQ = 450.0

def beep():
    n = int(RATE * BEEP)
    fade = int(RATE * FADE)
    out = []
    for i in range(n):
        gain = min(1.0, i / fade, (n - 1 - i) / fade)
        out.append(math.sin(2 * math.pi * FREQ * i / RATE) * gain * PEAK)
    return out

def render():
    samples = []
    for k in range(BEEPS):
        if k:
            samples += [0.0] * int(RATE * GAP)
        samples += beep()
    return samples

def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "sounds", "call_end.wav")
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(round(x * 32767))) for x in render()))

if __name__ == "__main__":
    main()
