#!/usr/bin/env python3
"""Generate assets/sounds/call_end.wav, the short soft tone played when a connected call ends.

Two descending sine notes (660 Hz then 440 Hz), 90 ms each with a 30 ms gap, a 10 ms fade in and out on each,
peak about -12 dBFS, mono 16-bit at 24 kHz (the rate of call_ring.wav). About 0.21 s. Standard library only.

    python3 scripts/ui/gen_call_end_tone.py [out.wav]     # default: assets/sounds/call_end.wav
"""
import math, os, struct, sys, wave

RATE = 24000
PEAK = 10 ** (-12 / 20)   # about -12 dBFS
FADE = 0.010
NOTE = 0.090
GAP = 0.030
NOTES = (660.0, 440.0)

def note(freq):
    n = int(RATE * NOTE)
    fade = int(RATE * FADE)
    out = []
    for i in range(n):
        gain = min(1.0, i / fade, (n - 1 - i) / fade)
        out.append(math.sin(2 * math.pi * freq * i / RATE) * gain * PEAK)
    return out

def render():
    samples = []
    for k, freq in enumerate(NOTES):
        if k:
            samples += [0.0] * int(RATE * GAP)
        samples += note(freq)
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
