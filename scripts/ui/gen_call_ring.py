#!/usr/bin/env python3
"""Generate assets/sounds/call_ring.wav, the ring an incoming call plays on this device (the callee's ring).

The call's ringtone plays the file as a seamless loop, back to back, until the call is answered or ends; so the file is
one cycle: a double ring, 0.4 s on, 0.2 s off, 0.4 s on, then 0.8 s of silence (1.8 s). Each ring is two tones at once,
E5 (659.25 Hz) and A5 (880 Hz), a fourth apart and in the range a phone's speaker plays well, with a gentle 16 Hz
warble and a 15 ms fade in and out (no clicks at the loop's seam). Peak about -6 dBFS: the level of the ring this
replaced (peak -7.2 dBFS, RMS -16.7 dBFS over the cycle), not quieter. Mono 16-bit at 24 kHz. Standard library only.

    python3 scripts/ui/gen_call_ring.py [out.wav]           # default: assets/sounds/call_ring.wav
    python3 scripts/ui/gen_call_ring.py out.wav --loops 4   # a listening copy: the cycle 4 times
"""
import math, os, struct, sys, wave

RATE = 24000
PEAK = 10 ** (-6 / 20)    # about -6 dBFS
CYCLE = 1.8
RINGS = (0.0, 0.6)        # start of each ring in the cycle
RING = 0.4
FADE = 0.015
TONES = ((659.25, 1.0), (880.0, 0.8))
WARBLE_HZ = 16.0
WARBLE_DEPTH = 0.2

def ring_sample(t):
    gain = min(1.0, t / FADE, (RING - t) / FADE)
    warble = 1.0 - WARBLE_DEPTH * (0.5 - 0.5 * math.cos(2 * math.pi * WARBLE_HZ * t))
    return gain * warble * sum(a * math.sin(2 * math.pi * f * t) for f, a in TONES)

def render():
    samples = [0.0] * int(round(RATE * CYCLE))
    for start in RINGS:
        base = int(round(RATE * start))
        for i in range(int(round(RATE * RING))):
            samples[base + i] += ring_sample(i / RATE)
    m = max(abs(x) for x in samples) or 1.0
    return [x / m * PEAK for x in samples]

def main():
    args = sys.argv[1:]
    loops = 1
    if "--loops" in args:
        k = args.index("--loops")
        loops = int(args[k + 1])
        del args[k:k + 2]
    out = args[0] if args else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "sounds", "call_ring.wav")
    frames = b"".join(struct.pack("<h", int(round(x * 32767))) for x in render())
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(frames * loops)

if __name__ == "__main__":
    main()
