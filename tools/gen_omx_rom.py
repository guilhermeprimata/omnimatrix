#!/usr/bin/env python3
"""
Deterministic Offline XIP ROM Generator for OMNIMATRIX v2.0.0 (FM-1_756)
Generates 100% original, physically & spectrally modeled royalty-free audio & visual ROM:
  1. core/include/omx/rom.h & core/omx_rom_data.c (~212 KiB XIP Flash, 0 B SRAM):
     - 256-entry 32-bit float u-law decoder LUT
     - 16 Acoustic/Electro Hybrid Transients (D-50 / M1 LA style, 45-120 ms @ 22.05 kHz u-law)
     - 10 Classic Vintage Drum One-Shots (Linn / DMX / SP-1200 / 60s Break / 909 EPROM)
     - 12 Pitch-Tracked Vocal Chops, Club Chants & Rave/Dub Chord Stabs (C4=261.63 Hz ref)
     - 3 Seamless Prime-Length Analog Textures (Vinyl Crackle, Warm Tape Hiss, Velvet Air)
     - 128-Frame x 256-Sample Mega Wavetable ROM + 64-Frame Band-Limited Upper-Octave ROM (48 KiB)
  2. core/include/omx/vis.h & core/omx_vis_rom.c (~51 KiB XIP Flash, 0 B SRAM):
     - 120x92 Polar Angle, Inverse-Depth 3D Tunnel, Radial & 8-Axis Kaleidoscope LUTs
     - 6 x 256 Dual-Pixel RGB565 (uint32_t) Demoscene Gradient Palettes
     - RLE-Compressed Classical Vaporwave Helios Bust (48x62) & Outrun Palm Tree (32x46)
"""
import math
import os
import random

SR = 22050.0
TWO_PI = 2.0 * math.pi
C4_HZ = 261.6255653

def clamp(x, lo=-1.0, hi=1.0):
    return lo if x < lo else (hi if x > hi else x)

def linear_to_ulaw(x_flt):
    """ITU-T G.711 mu-law encoder from [-1.0, +1.0] float to uint8."""
    s = int(round(clamp(x_flt, -1.0, 1.0) * 32767.0))
    sign = 0x80 if s < 0 else 0x00
    if s < 0:
        s = -s
    if s > 32635:
        s = 32635
    s += 0x84
    exp = 7
    mask = 0x4000
    while exp > 0 and (s & mask) == 0:
        exp -= 1
        mask >>= 1
    mant = (s >> (exp + 3)) & 0x0F
    return (~(sign | (exp << 4) | mant)) & 0xFF

def ulaw_to_float(u):
    u = (~u) & 0xFF
    sign = -1.0 if (u & 0x80) else 1.0
    exp = (u >> 4) & 0x07
    mant = u & 0x0F
    mag = ((mant << 3) + 0x84) << exp
    mag -= 0x84
    return sign * (mag / 32768.0)

def norm_buf(buf, peak=0.94, fade_ms=6.0):
    n = len(buf)
    mx = max((abs(x) for x in buf), default=1e-6)
    if mx < 1e-6:
        mx = 1.0
    g = peak / mx
    fade_n = max(8, int(SR * fade_ms * 0.001))
    out = []
    for i, x in enumerate(buf):
        v = x * g
        if i >= n - fade_n:
            w = (n - 1 - i) / float(fade_n)
            v *= w * w
        elif i < 6:
            v *= (i + 1) / 6.0
        out.append(math.tanh(v * 1.08) / math.tanh(1.08) * peak)
    return out

def biquad_bp(buf, fc, q):
    w0 = TWO_PI * fc / SR
    alpha = math.sin(w0) / (2.0 * q)
    b0, b1, b2 = alpha, 0.0, -alpha
    a0, a1, a2 = 1.0 + alpha, -2.0 * math.cos(w0), 1.0 - alpha
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for x in buf:
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, x
        y2, y1 = y1, y
        out.append(y)
    return out

def biquad_lp(buf, fc, q=0.707):
    w0 = TWO_PI * fc / SR
    cs = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * q)
    b0 = (1.0 - cs) * 0.5
    b1 = 1.0 - cs
    b2 = (1.0 - cs) * 0.5
    a0 = 1.0 + alpha
    a1 = -2.0 * cs
    a2 = 1.0 - alpha
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for x in buf:
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, x
        y2, y1 = y1, y
        out.append(y)
    return out

def decimate_12bit(buf, hold=1.4):
    out = []
    acc = 0.0
    held = 0.0
    for i, x in enumerate(buf):
        if i == 0 or acc >= hold:
            acc -= hold if i > 0 else 0.0
            held = round(clamp(x) * 2047.0) / 2047.0
        acc += 1.0
        out.append(held)
    return out

# ==============================================================================
# 1. SYNTHESIZE 16 HYBRID TRANSIENTS (D-50 / M1 Linear Arithmetic Attacks)
# ==============================================================================
def gen_transients():
    rng = random.Random(0x4F4D5801)
    items = []

    def noise(n):
        return [rng.uniform(-1.0, 1.0) for _ in range(n)]

    # 0: Acoustic Snare Snap (95 ms)
    n = int(SR * 0.095)
    nz = biquad_bp(noise(n), 2900.0, 1.1)
    nz2 = biquad_bp(noise(n), 5800.0, 1.6)
    b = []
    for i in range(n):
        t = i / SR
        shell = (math.sin(TWO_PI * 212.0 * t * (1.0 + 0.6 * math.exp(-t * 90.0))) +
                 0.6 * math.sin(TWO_PI * 338.0 * t)) * math.exp(-t * 48.0)
        wires = (nz[i] * 0.8 + nz2[i] * 0.6) * (math.exp(-t * 28.0) + 0.4 * math.exp(-t * 95.0))
        b.append(shell * 0.65 + wires * 0.95)
    items.append(("TR_AC_SNARE", C4_HZ, norm_buf(b)))

    # 1: Maple Rimshot (65 ms)
    n = int(SR * 0.065)
    nz = biquad_bp(noise(n), 2400.0, 2.8)
    b = []
    for i in range(n):
        t = i / SR
        modes = (math.sin(TWO_PI * 465.0 * t) * math.exp(-t * 55.0) +
                 0.85 * math.sin(TWO_PI * 1190.0 * t) * math.exp(-t * 80.0) +
                 0.65 * math.sin(TWO_PI * 2310.0 * t) * math.exp(-t * 130.0))
        b.append(modes + nz[i] * math.exp(-t * 90.0) * 0.8)
    items.append(("TR_RIMSHOT", C4_HZ, norm_buf(b)))

    # 2: Studio Multi-Hand Clap (105 ms)
    n = int(SR * 0.105)
    nz = biquad_bp(noise(n), 1550.0, 1.25)
    nz_hi = biquad_bp(noise(n), 3400.0, 1.8)
    b = []
    offsets = [0.0, 0.0085, 0.0175, 0.027]
    for i in range(n):
        t = i / SR
        env = sum(math.exp(-(t - o) * 190.0) for o in offsets if t >= o)
        env += 0.42 * math.exp(-max(0.0, t - 0.027) * 26.0)
        b.append((nz[i] * 0.85 + nz_hi[i] * 0.55) * env)
    items.append(("TR_ORG_CLAP", C4_HZ, norm_buf(b)))

    # 3: Crisp Bronze Hi-Hat Chick (70 ms)
    n = int(SR * 0.070)
    freqs = [3140.0, 4270.0, 5390.0, 6820.0, 8190.0, 9640.0]
    nz = biquad_bp(noise(n), 7800.0, 1.1)
    b = []
    for i in range(n):
        t = i / SR
        m = sum(math.sin(TWO_PI * f * t + 0.7 * math.sin(TWO_PI * (f * 0.37) * t)) for f in freqs) / 6.0
        b.append((m * 0.65 + nz[i] * 0.75) * math.exp(-t * 58.0))
    items.append(("TR_CRISP_HAT", C4_HZ, norm_buf(b)))

    # 4: Ride Bell Stick Ping (115 ms)
    n = int(SR * 0.115)
    bell_f = [890.0, 1540.0, 2415.0, 3890.0, 5620.0, 7430.0]
    nz = biquad_bp(noise(n), 6400.0, 1.4)
    b = []
    for i in range(n):
        t = i / SR
        ping = sum((1.0 / (1.0 + k * 0.35)) * math.sin(TWO_PI * f * t) * math.exp(-t * (16.0 + k * 8.0))
                   for k, f in enumerate(bell_f))
        b.append(ping + nz[i] * math.exp(-t * 65.0) * 0.45)
    items.append(("TR_RIDE_BELL", C4_HZ, norm_buf(b)))

    # 5: Crash Cymbal Attack Splash (120 ms)
    n = int(SR * 0.120)
    nz1 = biquad_bp(noise(n), 4200.0, 0.8)
    nz2 = biquad_bp(noise(n), 7600.0, 0.9)
    cf = [1120.0, 1980.0, 3110.0, 4790.0, 6510.0, 8420.0]
    b = []
    for i in range(n):
        t = i / SR
        sh = sum(math.sin(TWO_PI * f * t + 1.4 * math.sin(TWO_PI * f * 0.51 * t)) for f in cf) * 0.15
        b.append((sh + nz1[i] * 0.7 + nz2[i] * 0.7) * math.exp(-t * 17.5))
    items.append(("TR_CRASH_ATK", C4_HZ, norm_buf(b)))

    # 6: Conga Open Skin Slap (80 ms)
    n = int(SR * 0.080)
    nz = biquad_bp(noise(n), 1450.0, 2.0)
    b = []
    ph = 0.0
    for i in range(n):
        t = i / SR
        f = 245.0 * (1.0 + 0.85 * math.exp(-t * 120.0))
        ph += f / SR
        skin = (math.sin(TWO_PI * ph) + 0.45 * math.sin(TWO_PI * ph * 1.59) * math.exp(-t * 55.0))
        b.append(skin * math.exp(-t * 32.0) + nz[i] * math.exp(-t * 110.0) * 0.85)
    items.append(("TR_CONGA_SLAP", 245.0, norm_buf(b)))

    # 7: Djembe Goat-Skin Bass Strike (85 ms)
    n = int(SR * 0.085)
    nz = biquad_bp(noise(n), 920.0, 1.5)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 96.0 * (1.0 + 1.4 * math.exp(-t * 95.0))
        ph += f / SR
        b.append(math.sin(TWO_PI * ph) * math.exp(-t * 24.0) +
                 0.38 * math.sin(TWO_PI * ph * 2.14) * math.exp(-t * 60.0) +
                 nz[i] * math.exp(-t * 120.0) * 0.5)
    items.append(("TR_DJEMBE_BASS", 96.0, norm_buf(b)))

    # 8: Darbuka Metallic Rim Tek (60 ms)
    n = int(SR * 0.060)
    nz = biquad_bp(noise(n), 3100.0, 2.6)
    b = []
    for i in range(n):
        t = i / SR
        s = (math.sin(TWO_PI * 420.0 * t) * math.exp(-t * 52.0) +
             0.75 * math.sin(TWO_PI * 1380.0 * t) * math.exp(-t * 75.0) +
             0.55 * math.sin(TWO_PI * 2840.0 * t) * math.exp(-t * 110.0))
        b.append(s + nz[i] * math.exp(-t * 130.0) * 0.7)
    items.append(("TR_DARBUKA_TEK", 420.0, norm_buf(b)))

    # 9: Jacaranda Rosewood Clave (55 ms)
    n = int(SR * 0.055)
    b = []
    for i in range(n):
        t = i / SR
        s = (math.sin(TWO_PI * 2460.0 * t) * math.exp(-t * 72.0) +
             0.48 * math.sin(TWO_PI * 3920.0 * t) * math.exp(-t * 140.0) +
             0.25 * math.sin(TWO_PI * 1220.0 * t) * math.exp(-t * 115.0))
        b.append(s)
    items.append(("TR_ROSE_CLAVE", C4_HZ, norm_buf(b)))

    # 10: Acoustic Piano Felt Hammer + Triple String Inharmonic Attack (95 ms, C4)
    n = int(SR * 0.095)
    nz = biquad_bp(noise(n), 1800.0, 1.3)
    b = []
    B_inh = 0.00038
    for i in range(n):
        t = i / SR
        s = 0.0
        for h in range(1, 14):
            fh = C4_HZ * h * math.sqrt(1.0 + B_inh * h * h)
            if fh >= SR * 0.46:
                break
            det = 1.0 + 0.0007 * math.sin(h * 1.7)
            amp = (1.0 / (h ** 0.85)) * math.exp(-t * (8.0 + h * 5.5))
            s += amp * (math.sin(TWO_PI * fh * t) + 0.5 * math.sin(TWO_PI * fh * det * t))
        thump = nz[i] * math.exp(-t * 140.0) * 0.55
        b.append(s * 0.45 + thump)
    items.append(("TR_PIANO_HAMMER", C4_HZ, norm_buf(b)))

    # 11: Rhodes Fork-Tine Bell Transient (90 ms, C4)
    n = int(SR * 0.090)
    b = []
    for i in range(n):
        t = i / SR
        mod = 2.6 * math.exp(-t * 42.0) * math.sin(TWO_PI * C4_HZ * 7.0 * t)
        mod2 = 1.1 * math.exp(-t * 24.0) * math.sin(TWO_PI * C4_HZ * 2.0 * t)
        s = math.sin(TWO_PI * C4_HZ * t + mod + mod2) * math.exp(-t * 14.0)
        tine = 0.42 * math.sin(TWO_PI * C4_HZ * 14.02 * t) * math.exp(-t * 58.0)
        b.append(s + tine)
    items.append(("TR_RHODES_TINE", C4_HZ, norm_buf(b)))

    # 12: Marimba Rosewood Mallet Attack (75 ms, C4)
    n = int(SR * 0.075)
    nz = biquad_bp(noise(n), 1100.0, 1.8)
    b = []
    for i in range(n):
        t = i / SR
        # Arch-cut marimba bar ratios: 1 : 4.0 : 9.98
        s = (math.sin(TWO_PI * C4_HZ * t) * math.exp(-t * 16.0) +
             0.62 * math.sin(TWO_PI * C4_HZ * 4.0 * t) * math.exp(-t * 52.0) +
             0.34 * math.sin(TWO_PI * C4_HZ * 9.98 * t) * math.exp(-t * 115.0))
        b.append(s + nz[i] * math.exp(-t * 160.0) * 0.35)
    items.append(("TR_MARIMBA_MALLET", C4_HZ, norm_buf(b)))

    # 13: Wurlitzer Reed Whip Bark (75 ms, C4)
    n = int(SR * 0.075)
    b = []
    for i in range(n):
        t = i / SR
        x = math.sin(TWO_PI * C4_HZ * t) + 0.55 * math.sin(TWO_PI * C4_HZ * 3.0 * t) * math.exp(-t * 35.0)
        reed = math.tanh((x + 0.28 * math.exp(-t * 40.0)) * 2.4) - 0.22 * math.exp(-t * 40.0)
        b.append(reed * math.exp(-t * 18.0))
    items.append(("TR_WURLI_BARK", C4_HZ, norm_buf(b)))

    # 14: CS-80 / Brass Lip Chiff Transient (75 ms, C4)
    n = int(SR * 0.075)
    nz = biquad_bp(noise(n), C4_HZ * 4.5, 2.4)
    b = []
    for i in range(n):
        t = i / SR
        atk = 1.0 - math.exp(-t * 140.0)
        br = sum((1.0 / h) * math.sin(TWO_PI * C4_HZ * h * t * (1.0 + 0.015 * math.exp(-t * 80.0)))
                 for h in range(1, 10)) * atk * math.exp(-t * 14.0)
        b.append(br * 0.5 + nz[i] * math.exp(-t * 65.0) * 0.75)
    items.append(("TR_BRASS_CHIFF", C4_HZ, norm_buf(b)))

    # 15: Punchy 808/909 Beater Click (45 ms)
    n = int(SR * 0.045)
    nz = biquad_lp(noise(n), 3200.0)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 95.0 + 620.0 * math.exp(-t * 180.0)
        ph += f / SR
        b.append(math.sin(TWO_PI * ph) * math.exp(-t * 42.0) + nz[i] * math.exp(-t * 240.0) * 0.6)
    items.append(("TR_ANALOG_CLICK", 95.0, norm_buf(b)))

    return items

# ==============================================================================
# 2. SYNTHESIZE 10 VINTAGE CLASSIC DRUM ONE-SHOTS (Linn/DMX/SP-1200/Break/909)
# ==============================================================================
def gen_oneshots():
    rng = random.Random(0x4F4D5802)
    items = []

    def noise(n):
        return [rng.uniform(-1.0, 1.0) for _ in range(n)]

    # 0: Linn LM-1 / LinnDrum Punchy 80s Kick (195 ms)
    n = int(SR * 0.195)
    nz = biquad_lp(noise(n), 2100.0)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 54.0 + 185.0 * math.exp(-t * 72.0)
        ph += f / SR
        s = math.tanh(math.sin(TWO_PI * ph) * 1.45) * math.exp(-t * 12.5)
        b.append(s + nz[i] * math.exp(-t * 180.0) * 0.35)
    items.append(("OS_LINN_KICK", 54.0, norm_buf(decimate_12bit(b, 1.1))))

    # 1: Linn Gated 80s Snare (235 ms)
    n = int(SR * 0.235)
    nz = biquad_bp(noise(n), 2200.0, 0.9)
    nz_hi = biquad_bp(noise(n), 4800.0, 1.3)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 184.0 + 120.0 * math.exp(-t * 85.0)
        ph += f / SR
        gate = 1.0 if t < 0.155 else math.exp(-(t - 0.155) * 45.0)
        body = (math.sin(TWO_PI * ph) + 0.45 * math.sin(TWO_PI * ph * 1.54)) * math.exp(-t * 22.0)
        snap = (nz[i] * 0.8 + nz_hi[i] * 0.55) * math.exp(-t * 11.5) * gate
        b.append(body * 0.72 + snap)
    items.append(("OS_LINN_SNARE", 184.0, norm_buf(decimate_12bit(b, 1.1))))

    # 2: DMX Crispy 12-Bit Clap (215 ms)
    n = int(SR * 0.215)
    nz = biquad_bp(noise(n), 1400.0, 1.1)
    nz2 = biquad_bp(noise(n), 3100.0, 1.5)
    b = []
    offs = [0.0, 0.010, 0.020, 0.031]
    for i in range(n):
        t = i / SR
        e = sum(math.exp(-(t - o) * 165.0) for o in offs if t >= o)
        e += 0.50 * math.exp(-max(0.0, t - 0.031) * 13.5)
        b.append((nz[i] * 0.8 + nz2[i] * 0.55) * e)
    items.append(("OS_DMX_CLAP", C4_HZ, norm_buf(decimate_12bit(b, 1.2))))

    # 3: SP-1200 Boom-Bap 12-Bit Kick (215 ms)
    n = int(SR * 0.215)
    nz = biquad_bp(noise(n), 1100.0, 1.4)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 49.0 + 150.0 * math.exp(-t * 62.0)
        ph += f / SR
        s = math.tanh((math.sin(TWO_PI * ph) + 0.18 * math.sin(TWO_PI * ph * 2.0)) * 1.75) * math.exp(-t * 10.5)
        b.append(s + nz[i] * math.exp(-t * 130.0) * 0.42)
    items.append(("OS_SP12_KICK", 49.0, norm_buf(decimate_12bit(b, 1.6))))

    # 4: SP-1200 Crunchy Dusty Snare (225 ms)
    n = int(SR * 0.225)
    nz = biquad_bp(noise(n), 1950.0, 0.95)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 198.0 + 95.0 * math.exp(-t * 75.0)
        ph += f / SR
        s = 0.78 * math.sin(TWO_PI * ph) * math.exp(-t * 24.0) + nz[i] * math.exp(-t * 14.0) * 1.05
        b.append(math.tanh(s * 1.5))
    items.append(("OS_SP12_SNARE", 198.0, norm_buf(decimate_12bit(b, 1.7))))

    # 5: 60s Funk Breakbeat Warm Room Kick (180 ms)
    n = int(SR * 0.180)
    nz = biquad_bp(noise(n), 850.0, 1.2)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 64.0 + 135.0 * math.exp(-t * 68.0)
        ph += f / SR
        s = (math.sin(TWO_PI * ph) + 0.28 * math.sin(TWO_PI * ph * 2.02) * math.exp(-t * 30.0)) * math.exp(-t * 14.5)
        b.append(math.tanh((s + nz[i] * math.exp(-t * 75.0) * 0.45) * 1.4))
    items.append(("OS_BREAK_KICK", 64.0, norm_buf(b)))

    # 6: 60s Amen Breakbeat Crack Snare (225 ms)
    n = int(SR * 0.225)
    nz = biquad_bp(noise(n), 2750.0, 0.85)
    b = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = 228.0 + 80.0 * math.exp(-t * 80.0)
        ph += f / SR
        ring = (math.sin(TWO_PI * ph) * math.exp(-t * 25.0) +
                0.52 * math.sin(TWO_PI * 392.0 * t) * math.exp(-t * 34.0))
        b.append(math.tanh((ring * 0.75 + nz[i] * math.exp(-t * 13.0) * 1.1) * 1.35))
    items.append(("OS_BREAK_SNARE", 228.0, norm_buf(b)))

    # 7: Classic 909 EPROM Open Hi-Hat (300 ms)
    n = int(SR * 0.300)
    sq_f = [2630.0, 3410.0, 4580.0, 5890.0, 7240.0, 8810.0]
    nz = biquad_bp(noise(n), 7200.0, 0.9)
    b = []
    for i in range(n):
        t = i / SR
        m = sum((1.0 if math.sin(TWO_PI * f * t) >= 0.0 else -1.0) for f in sq_f) / 6.0
        b.append(m * 0.45 + nz[i] * 0.65)
    b = biquad_bp(b, 6900.0, 0.75)
    b = [x * math.exp(-(i / SR) * 8.2) for i, x in enumerate(b)]
    items.append(("OS_909_OHAT", C4_HZ, norm_buf(decimate_12bit(b, 1.3))))

    # 8: Classic 909 EPROM Ride Cymbal (340 ms)
    n = int(SR * 0.340)
    rf = [980.0, 1690.0, 2760.0, 4120.0, 5870.0, 7790.0]
    nz = biquad_bp(noise(n), 5900.0, 1.0)
    b = []
    for i in range(n):
        t = i / SR
        bell = sum((0.7 / (1.0 + k * 0.25)) * math.sin(TWO_PI * f * t + 0.8 * math.sin(TWO_PI * f * 0.49 * t))
                   for k, f in enumerate(rf))
        b.append((bell * 0.55 + nz[i] * 0.55) * math.exp(-t * 6.8))
    items.append(("OS_909_RIDE", C4_HZ, norm_buf(decimate_12bit(b, 1.2))))

    # 9: Studio Cabasa / Shekere Stroke (155 ms)
    n = int(SR * 0.155)
    nz = biquad_bp(noise(n), 5600.0, 1.35)
    b = []
    for i in range(n):
        t = i / SR
        grain = 0.65 + 0.35 * math.sin(TWO_PI * 145.0 * t)
        env = math.sin(math.pi * min(1.0, t / 0.045)) if t < 0.045 else math.exp(-(t - 0.045) * 28.0)
        b.append(nz[i] * grain * env)
    items.append(("OS_CABASA", C4_HZ, norm_buf(b)))

    return items

# ==============================================================================
# 3. SYNTHESIZE 12 PITCH-TRACKED VOCAL CHOPS, CHANTS & RAVE/DUB STABS (C4 ref)
# ==============================================================================
def formant_vox(dur_s, f0_start, f0_end, formants_a, formants_b, breath=0.14, voices=3, seed=1):
    rng = random.Random(seed)
    n = int(SR * dur_s)
    src = [0.0] * n
    for v in range(voices):
        det = 1.0 + (v - (voices - 1) * 0.5) * 0.0065
        ph = rng.random()
        vib_ph = rng.random()
        for i in range(n):
            t = i / SR
            u = i / float(max(1, n - 1))
            f0 = (f0_start + (f0_end - f0_start) * min(1.0, u * 1.4)) * det
            f0 *= 1.0 + 0.009 * math.sin(TWO_PI * (5.4 * t + vib_ph)) * min(1.0, t * 5.0)
            ph += f0 / SR
            if ph >= 1.0:
                ph -= 1.0
            # Rosenberg glottal pulse + aspiration
            gp = math.sin(math.pi * min(1.0, ph * 2.1)) ** 2 if ph < 0.48 else 0.0
            gp -= 0.24
            src[i] += (gp + rng.uniform(-1.0, 1.0) * breath) / voices

    # Time-varying 3-formant parallel resonator
    out = [0.0] * n
    for fi in range(3):
        fa, qa, ga = formants_a[fi]
        fb, qb, gb = formants_b[fi]
        x1 = x2 = y1 = y2 = 0.0
        for i in range(n):
            u = i / float(max(1, n - 1))
            fc = fa + (fb - fa) * u
            q = qa + (qb - qa) * u
            g = ga + (gb - ga) * u
            w0 = TWO_PI * min(fc, SR * 0.44) / SR
            alpha = math.sin(w0) / (2.0 * q)
            b0 = alpha; a0 = 1.0 + alpha; a1 = -2.0 * math.cos(w0); a2 = 1.0 - alpha
            x = src[i]
            y = (b0 * x - b0 * x2 - a1 * y1 - a2 * y2) / a0
            x2, x1 = x1, x
            y2, y1 = y1, y
            out[i] += y * g

    for i in range(n):
        t = i / SR
        atk = min(1.0, t / 0.012)
        dec = math.exp(-max(0.0, t - 0.05) * (3.2 / dur_s))
        out[i] *= atk * dec
    return norm_buf(out)

def gen_chops_and_stabs():
    items = []

    # 0: VC_HEY_CHANT ("HEY!" 5-voice crowd chant, E->I diphthong)
    b = formant_vox(0.28, C4_HZ * 1.05, C4_HZ * 0.99,
                    [(610.0, 5.5, 1.0), (1900.0, 7.0, 0.85), (2750.0, 8.0, 0.55)],
                    [(420.0, 6.0, 0.9), (2280.0, 8.0, 0.95), (2950.0, 9.0, 0.55)],
                    breath=0.22, voices=5, seed=101)
    items.append(("VC_HEY_CHANT", C4_HZ, b))

    # 1: VC_YEAH_SOUL ("YEAAH" warm house diva I->AE->AA)
    b = formant_vox(0.34, C4_HZ * 0.98, C4_HZ * 1.0,
                    [(390.0, 6.5, 0.9), (2250.0, 8.0, 0.9), (2850.0, 9.0, 0.5)],
                    [(740.0, 6.0, 1.0), (1620.0, 7.0, 0.8), (2600.0, 8.0, 0.45)],
                    breath=0.11, voices=3, seed=102)
    items.append(("VC_YEAH_SOUL", C4_HZ, b))

    # 2: VC_WOO_BREAK ("WOO!" classic breakbeat U->OO pitch rise)
    b = formant_vox(0.26, C4_HZ * 0.88, C4_HZ * 2.0,
                    [(340.0, 6.0, 1.0), (880.0, 6.5, 0.65), (2350.0, 8.0, 0.3)],
                    [(310.0, 7.0, 1.0), (820.0, 7.0, 0.60), (2300.0, 8.0, 0.28)],
                    breath=0.15, voices=3, seed=103)
    items.append(("VC_WOO_BREAK", C4_HZ, b))

    # 3: VC_AAH_CHOIR (Fairlight breathy "AAH" 5th choir chop, C4+G4)
    c1 = formant_vox(0.39, C4_HZ, C4_HZ,
                     [(730.0, 6.5, 1.0), (1150.0, 7.0, 0.75), (2650.0, 8.5, 0.45)],
                     [(700.0, 6.5, 1.0), (1220.0, 7.5, 0.75), (2720.0, 8.5, 0.48)],
                     breath=0.18, voices=4, seed=104)
    c2 = formant_vox(0.39, C4_HZ * 1.4983, C4_HZ * 1.4983,
                     [(730.0, 6.5, 1.0), (1150.0, 7.0, 0.75), (2650.0, 8.5, 0.45)],
                     [(700.0, 6.5, 1.0), (1220.0, 7.5, 0.75), (2720.0, 8.5, 0.48)],
                     breath=0.18, voices=3, seed=105)
    items.append(("VC_AAH_CHOIR", C4_HZ, norm_buf([a * 0.65 + g * 0.48 for a, g in zip(c1, c2)])))

    # 4: VC_OOH_TECHNO (Dark warehouse "OOH" minor-3rd vocal grain)
    c1 = formant_vox(0.35, C4_HZ, C4_HZ,
                     [(370.0, 7.0, 1.0), (790.0, 7.0, 0.7), (2400.0, 9.0, 0.35)],
                     [(450.0, 6.5, 1.0), (960.0, 7.0, 0.7), (2450.0, 9.0, 0.35)],
                     breath=0.13, voices=3, seed=106)
    c2 = formant_vox(0.35, C4_HZ * 1.1892, C4_HZ * 1.1892,
                     [(370.0, 7.0, 1.0), (790.0, 7.0, 0.7), (2400.0, 9.0, 0.35)],
                     [(450.0, 6.5, 1.0), (960.0, 7.0, 0.7), (2450.0, 9.0, 0.35)],
                     breath=0.13, voices=2, seed=107)
    items.append(("VC_OOH_TECHNO", C4_HZ, norm_buf([a * 0.7 + g * 0.45 for a, g in zip(c1, c2)])))

    # 5: VC_ACID_ROBOT (Vocoder "A-CI-D" robot formant stab)
    b = formant_vox(0.36, C4_HZ * 0.5, C4_HZ * 0.5,
                    [(760.0, 9.0, 1.0), (1720.0, 11.0, 0.9), (2850.0, 12.0, 0.65)],
                    [(340.0, 9.0, 0.9), (2340.0, 12.0, 1.0), (3100.0, 12.0, 0.70)],
                    breath=0.06, voices=2, seed=108)
    items.append(("VC_ACID_ROBOT", C4_HZ, b))

    # 6: ST_M1_HOUSE (90s M1 Piano + Perc Organ Minor-7th House Chord Stab: 0, +3, +7, +10)
    n = int(SR * 0.38)
    semis = [0, 3, 7, 10, 12]
    b = []
    for i in range(n):
        t = i / SR
        s = 0.0
        for sm in semis:
            f = C4_HZ * (2.0 ** (sm / 12.0))
            # M1 bright piano harmonics + M1 percussive organ 1st/3rd/4th drawbars
            pno = sum((0.8 / (h ** 0.8)) * math.sin(TWO_PI * f * h * t) * math.exp(-t * (4.5 + h * 2.4))
                      for h in range(1, 9) if f * h < SR * 0.45)
            org = (math.sin(TWO_PI * f * t) + 0.65 * math.sin(TWO_PI * f * 3.0 * t) * math.exp(-t * 14.0)) * math.exp(-t * 5.2)
            s += (pno * 0.65 + org * 0.45)
        b.append(s)
    items.append(("ST_M1_HOUSE", C4_HZ, norm_buf(b)))

    # 7: ST_RAVE_HOOVER (Alpha Juno PWM Hoover Rave Stab)
    n = int(SR * 0.37)
    b = []
    phs = [0.0, 0.25, 0.5, 0.75]
    sub_ph = 0.0
    for i in range(n):
        t = i / SR
        env_p = 1.0 + 0.14 * math.sin(min(math.pi, t * 14.0)) if t < 0.16 else (1.0 - 0.18 * (t - 0.16))
        f = C4_HZ * max(0.55, env_p)
        pwm = 0.5 + 0.36 * math.sin(TWO_PI * 6.8 * t)
        s = 0.0
        for k in range(4):
            det = 1.0 + (k - 1.5) * 0.011
            phs[k] = (phs[k] + f * det / SR) % 1.0
            pw = 1.0 if phs[k] < pwm else -1.0
            sw = 2.0 * phs[k] - 1.0
            s += (pw * 0.6 + sw * 0.5)
        sub_ph = (sub_ph + (f * 0.5) / SR) % 1.0
        s = s * 0.25 + (2.0 * sub_ph - 1.0) * 0.45
        b.append(math.tanh(s * 1.6) * math.exp(-t * 3.4))
    items.append(("ST_RAVE_HOOVER", C4_HZ, norm_buf(biquad_lp(b, 3800.0, 1.3))))

    # 8: ST_ORCH_HIT (Fairlight CMI 80s Orchestra Hit: brass + strings + timpani thump!)
    n = int(SR * 0.39)
    rng = random.Random(208)
    nz = biquad_bp([rng.uniform(-1.0, 1.0) for _ in range(n)], 2200.0, 1.1)
    b = []
    chord = [0, 3, 7, 12, 15]
    for i in range(n):
        t = i / SR
        atk = min(1.0, t / 0.009)
        s = 0.0
        for sm in chord:
            f = C4_HZ * (2.0 ** (sm / 12.0))
            for h in range(1, 9):
                if f * h >= SR * 0.45:
                    break
                s += (1.0 / (h ** 0.75)) * math.sin(TWO_PI * f * h * t * 1.002 + h) * math.exp(-t * (4.2 + h * 1.4))
        timp = math.sin(TWO_PI * (C4_HZ * 0.5) * t * (1.0 + 0.5 * math.exp(-t * 45.0))) * math.exp(-t * 11.0)
        b.append((s * 0.14 * atk + timp * 0.75 + nz[i] * math.exp(-t * 28.0) * 0.45))
    items.append(("ST_ORCH_HIT", C4_HZ, norm_buf(decimate_12bit(b, 1.3))))

    # 9: ST_DUB_MINOR9 (Tape-saturated Dub Techno Minor-9th Filtered Saw Chord Stab: 0, 3, 7, 10, 14)
    n = int(SR * 0.41)
    chord = [0, 3, 7, 10, 14]
    raw = []
    for i in range(n):
        t = i / SR
        s = 0.0
        for k, sm in enumerate(chord):
            f = C4_HZ * (2.0 ** (sm / 12.0)) * (1.0 + (k - 2) * 0.0035)
            for h in range(1, 12):
                if f * h >= SR * 0.45:
                    break
                # Dynamic filter sweep baked into harmonic decay!
                h_env = math.exp(-t * (3.0 + h * 3.8))
                s += (1.0 / h) * math.sin(TWO_PI * f * h * t) * h_env
        raw.append(math.tanh(s * 0.42) * math.exp(-t * 2.8))
    items.append(("ST_DUB_MINOR9", C4_HZ, norm_buf(raw)))

    # 10: ST_REGGAE_HORN (King Tubby Trombone + Trumpet Minor Skank Horn Section Stab)
    n = int(SR * 0.35)
    chord = [-12, 0, 3, 7]
    b = []
    for i in range(n):
        t = i / SR
        atk = 1.0 - math.exp(-t * 95.0)
        vib = 1.0 + 0.006 * math.sin(TWO_PI * 5.8 * t) * min(1.0, t * 5.0)
        s = 0.0
        for sm in chord:
            f = C4_HZ * (2.0 ** (sm / 12.0)) * vib
            # Brass bright odd+even spectrum opening with lip pressure
            for h in range(1, 11):
                if f * h >= SR * 0.45:
                    break
                brass_w = math.exp(-((h - 3.2 * atk) ** 2) * 0.09)
                s += brass_w * (1.0 / (h ** 0.55)) * math.sin(TWO_PI * f * h * t)
        gate = 1.0 if t < 0.22 else math.exp(-(t - 0.22) * 24.0)
        b.append(math.tanh(s * 0.32) * atk * gate)
    items.append(("ST_REGGAE_HORN", C4_HZ, norm_buf(b)))

    # 11: ST_DETROIT_STR (Lush Detroit 5th/9th String-Synth Ensemble Stab: 0, 7, 10, 14, 15)
    n = int(SR * 0.41)
    chord = [0, 7, 10, 14, 15]
    b = []
    for i in range(n):
        t = i / SR
        atk = min(1.0, t / 0.028)
        s = 0.0
        for sm in chord:
            f = C4_HZ * (2.0 ** (sm / 12.0))
            for d in (-0.0045, 0.0, 0.0048):
                fd = f * (1.0 + d)
                for h in range(1, 9):
                    if fd * h >= SR * 0.44:
                        break
                    s += (1.0 / (h ** 0.9)) * math.sin(TWO_PI * fd * h * t + d * 40.0)
        b.append(s * 0.08 * atk * math.exp(-t * 3.1))
    items.append(("ST_DETROIT_STR", C4_HZ, norm_buf(b)))

    return items

# ==============================================================================
# 4. SYNTHESIZE 3 SEAMLESS PRIME-LENGTH ANALOG TEXTURES (~24 KiB)
# ==============================================================================
def gen_textures():
    rng = random.Random(0x4F4D5804)
    N = 8191  # Mersenne prime length for non-repeating dual-cursor playback!
    items = []

    # 0: TX_VINYL (33-RPM warm surface rumble/hiss + sparse micro dust crackles)
    surf = biquad_bp([rng.uniform(-1.0, 1.0) for _ in range(N)], 1450.0, 0.7)
    clicks = [0.0] * N
    for _ in range(38):
        pos = rng.randrange(0, N - 24)
        amp = rng.uniform(0.35, 0.95) * (1.0 if rng.random() > 0.5 else -1.0)
        for k in range(14):
            clicks[pos + k] += amp * math.exp(-k * 0.48) * math.sin(k * 1.4 + 0.5)
    clicks = biquad_bp(clicks, 3600.0, 1.1)
    v = [surf[i] * 0.28 + clicks[i] * 0.85 for i in range(N)]
    items.append(("TX_VINYL", C4_HZ, norm_buf(v, peak=0.82, fade_ms=2.0)))

    # 1: TX_TAPE (Warm reel-to-reel analog bias hiss + velvet mid warmth)
    h1 = biquad_bp([rng.uniform(-1.0, 1.0) for _ in range(N)], 3800.0, 0.55)
    h2 = biquad_lp([rng.uniform(-1.0, 1.0) for _ in range(N)], 900.0)
    tp = [h1[i] * 0.72 + h2[i] * 0.35 for i in range(N)]
    items.append(("TX_TAPE", C4_HZ, norm_buf(tp, peak=0.68, fade_ms=2.0)))

    # 2: TX_AIR (Ethereal velvet high-harmonic shimmer bed)
    air_n = biquad_bp([rng.uniform(-1.0, 1.0) for _ in range(N)], 6400.0, 1.2)
    for i in range(N):
        t = i / float(N)
        sh = 0.22 * (math.sin(TWO_PI * 37.0 * t) + math.sin(TWO_PI * 53.0 * t) + math.sin(TWO_PI * 89.0 * t))
        air_n[i] = air_n[i] * (0.75 + 0.25 * math.sin(TWO_PI * 3.0 * t)) + sh * 0.35
    items.append(("TX_AIR", C4_HZ, norm_buf(air_n, peak=0.72, fade_ms=2.0)))

    return items

# ==============================================================================
# 5. SYNTHESIZE 8 BANKS x 16 FRAMES x 256 SAMPLES WAVETABLE ROM (48 KiB)
# ==============================================================================
def gen_wavetables():
    """Returns (wt_full[8][16][256], wt_hi[8][8][256]) as int8 (-127..+127)."""
    full_banks = []
    hi_banks = []

    def build_frame(harm_amps_phases, max_h):
        raw = [0.0] * 256
        for h, amp, ph in harm_amps_phases:
            if h > max_h or abs(amp) < 1e-6:
                continue
            for i in range(256):
                raw[i] += amp * math.sin(TWO_PI * h * (i / 256.0) + ph)
        mx = max((abs(x) for x in raw), default=1.0)
        if mx < 1e-6:
            mx = 1.0
        return [max(-127, min(127, int(round((x / mx) * 125.0)))) for x in raw]

    for b in range(8):
        frames_full = []
        frames_hi = []
        for f in range(16):
            u = f / 15.0
            hps = []
            if b == 0:  # PPG Wave 2.2 Resonant Digital Filter Sweep
                res_h = 2.0 + u * 18.0
                for h in range(1, 36):
                    lp = 1.0 / (1.0 + max(0.0, (h - res_h) * 1.4) ** 2)
                    pk = 2.8 * math.exp(-((h - res_h) ** 2) * 0.45)
                    hps.append((h, (1.0 / h) * (lp + pk), 0.0))
            elif b == 1:  # Fairlight CMI Vocal Formant Morph (A -> E -> I -> O -> U)
                f1 = 720.0 * (1.0 - u) + 320.0 * u + 160.0 * math.sin(math.pi * u)
                f2 = 1200.0 + 1150.0 * math.sin(math.pi * u * 1.2)
                for h in range(1, 36):
                    hz = h * 130.81
                    w = (math.exp(-((hz - f1) / 170.0) ** 2) +
                         0.85 * math.exp(-((hz - f2) / 240.0) ** 2) +
                         0.40 * math.exp(-((hz - 2750.0) / 350.0) ** 2))
                    hps.append((h, w / (h ** 0.35), (h * 0.3) % TWO_PI))
            elif b == 2:  # Yamaha DX7 E.Piano -> Tubular Bell FM Spectrum
                idx = 0.4 + u * 3.8
                # Bessel-like sidebands around carrier=1 and ratio=1, 3, 7, 14
                for i_s in range(256):
                    pass
                # Sample time-domain FM wave and DFT into harmonics so high bank bandlimits cleanly!
                td = []
                for i in range(256):
                    ph = TWO_PI * (i / 256.0)
                    m1 = idx * math.sin(ph * (1.0 + int(u * 2.0)))
                    m2 = (idx * 0.55) * math.sin(ph * 7.0)
                    td.append(math.sin(ph + m1) + 0.35 * u * math.sin(ph * 3.0 + m2))
                for h in range(1, 36):
                    re_s = sum(td[i] * math.cos(TWO_PI * h * i / 256.0) for i in range(256)) / 128.0
                    im_s = sum(td[i] * math.sin(TWO_PI * h * i / 256.0) for i in range(256)) / 128.0
                    amp = math.hypot(re_s, im_s)
                    ph_h = math.atan2(re_s, im_s)
                    hps.append((h, amp, ph_h))
            elif b == 3:  # Cathedral 5-Formant Choir Morph
                cent = [520.0 + 260.0 * u, 1180.0 + 620.0 * (1.0 - u), 2480.0 + 320.0 * u, 3400.0]
                for h in range(1, 36):
                    hz = h * 146.83
                    w = sum((0.9 ** k) * math.exp(-((hz - c) / (165.0 + k * 55.0)) ** 2) for k, c in enumerate(cent))
                    hps.append((h, (w + 0.08 / h), (h * 1.13) % TWO_PI))
            elif b == 4:  # Drawbar Organ (888000000 -> Full Gospel B3 888866448)
                bars = [
                    (1, 1.0), (2, 0.95), (3, 0.85),
                    (4, u * 0.9), (6, u * 0.65), (8, u * 0.75),
                    (10, (u ** 1.5) * 0.45), (12, (u ** 1.5) * 0.45), (16, (u ** 2.0) * 0.70)
                ]
                for h, a in bars:
                    hps.append((h, a, 0.0))
            elif b == 5:  # Prophet-5 Hard-Sync Slave Sweep (1.0x -> 5.4x)
                ratio = 1.0 + u * 4.4
                td = [((2.0 * (((i / 256.0) * ratio) % 1.0) - 1.0) * (0.55 + 0.45 * math.cos(math.pi * i / 256.0)))
                      for i in range(256)]
                for h in range(1, 36):
                    re_s = sum(td[i] * math.cos(TWO_PI * h * i / 256.0) for i in range(256)) / 128.0
                    im_s = sum(td[i] * math.sin(TWO_PI * h * i / 256.0) for i in range(256)) / 128.0
                    hps.append((h, math.hypot(re_s, im_s), math.atan2(re_s, im_s)))
            elif b == 6:  # Analog PWM -> SuperSaw Phase Cluster
                pw = 0.5 - u * 0.38
                for h in range(1, 36):
                    pwm_a = (2.0 / (h * math.pi)) * math.sin(h * math.pi * pw)
                    saw_a = 1.0 / h
                    ph_spread = u * math.sin(h * 2.17) * 1.4
                    hps.append((h, (1.0 - u) * pwm_a + u * saw_a, ph_spread))
            else:  # Crystal Glass Shimmer Additive Spectrum
                for h in range(1, 36):
                    even_boost = 1.4 if (h % 2 == 0) else 0.7
                    bell = math.exp(-((h - (2.0 + u * 14.0)) ** 2) * 0.08)
                    hps.append((h, even_boost * (0.35 / h + bell * 0.85), (h * 0.77) % TWO_PI))

            frames_full.append(build_frame(hps, 35))
            if (f % 2) == 0:
                frames_hi.append(build_frame(hps, 9))
        full_banks.append(frames_full)
        hi_banks.append(frames_hi)
    return full_banks, hi_banks

# ==============================================================================
# 6. DEMOSCENE & VAPORWAVE VISUAL ROM LUTs + PALETTES + RLE PIXEL-ART SPRITES
# ==============================================================================
def rgb565(r, g, b):
    r5 = max(0, min(31, int(round(r * 31.0 / 255.0))))
    g6 = max(0, min(63, int(round(g * 63.0 / 255.0))))
    b5 = max(0, min(31, int(round(b * 31.0 / 255.0))))
    return (r5 << 11) | (g6 << 5) | b5

def make_gradient_pal2x(stops):
    """stops: list of (pos_0_255, (r,g,b)). Returns 256 uint32 dual-pixel entries."""
    out = []
    for i in range(256):
        c0 = stops[0]
        c1 = stops[-1]
        for k in range(len(stops) - 1):
            if stops[k][0] <= i <= stops[k + 1][0]:
                c0, c1 = stops[k], stops[k + 1]
                break
        span = max(1, c1[0] - c0[0])
        u = (i - c0[0]) / float(span)
        r = c0[1][0] + (c1[1][0] - c0[1][0]) * u
        g = c0[1][1] + (c1[1][1] - c0[1][1]) * u
        b = c0[1][2] + (c1[1][2] - c0[1][2]) * u
        p = rgb565(r, g, b)
        out.append((p << 16) | p)
    return out

def rle_encode_sprite(grid, w, h):
    """Simple byte-pair RLE: [count (1..255), color_idx (0..15)] row-major flat stream."""
    flat = []
    for y in range(h):
        for x in range(w):
            flat.append(grid[y][x] & 0x0F)
    out = []
    i = 0
    n = len(flat)
    while i < n:
        v = flat[i]
        cnt = 1
        while i + cnt < n and flat[i + cnt] == v and cnt < 255:
            cnt += 1
        out.append(cnt)
        out.append(v)
        i += cnt
    return out

def build_helios_bust_sprite():
    """44x58 Classical Greek Helios/David Marble Bust in 6-color Vaporwave lighting!
       0=transparent, 1=deep violet shadow, 2=cool cyan-slate marble, 3=marble midtone,
       4=ivory marble highlight, 5=hot magenta neon rim-light!"""
    W, H = 44, 58
    g = [[0] * W for _ in range(H)]
    for y in range(H):
        ny = (y - 26.0) / 26.0
        for x in range(W):
            nx = (x - 21.5) / 18.0
            v = 0
            # Pedestal base (y = 50..57)
            if y >= 51 and abs(x - 21.5) <= (15 if y >= 54 else 12):
                v = 4 if x < 16 else (3 if x < 26 else (2 if x < 31 else 5))
                if y == 51 or y == 54:
                    v = 4
            # Draped classical shoulders / chest (y = 40..50)
            elif 40 <= y <= 50:
                hw = 7.0 + (y - 40) * 1.05
                if abs(x - 21.5) <= hw:
                    shade = (x - (21.5 - hw)) / (2.0 * hw)
                    fold = math.sin((x - 10) * 0.65 + (y - 40) * 0.35) * 0.12
                    s = shade + fold
                    v = 4 if s < 0.28 else (3 if s < 0.56 else (2 if s < 0.80 else (1 if s < 0.91 else 5)))
            # Neck column (y = 33..40)
            elif 33 <= y < 40:
                if abs(x - 21.0) <= 5.5:
                    s = (x - 15.5) / 11.0
                    v = 3 if s < 0.35 else (2 if s < 0.72 else (1 if s < 0.88 else 5))
            # Classical sculpted head & jawline (y = 10..34)
            if 10 <= y <= 34:
                # Oval cranium + tapered chiseled jaw
                ry = (y - 21.0) / 12.5
                jaw_taper = 1.0 - max(0.0, (y - 22.0) / 14.0) * 0.34
                rx = (x - 21.0) / (10.5 * jaw_taper)
                d2 = rx * rx + ry * ry
                if d2 <= 1.0:
                    # 3D normal lighting from upper-left cyan/ivory + right magenta rim!
                    nz = math.sqrt(max(0.0, 1.0 - d2))
                    lx = -0.58 * rx - 0.32 * ry + 0.75 * nz
                    if rx > 0.72:
                        v = 5  # Hot vaporwave magenta rim light!
                    elif lx > 0.64:
                        v = 4  # Bright marble
                    elif lx > 0.34:
                        v = 3
                    elif lx > 0.08:
                        v = 2
                    else:
                        v = 1
                    # Sculpted brow, eyes, nose bridge & classical lips
                    if y in (19, 20) and (15 <= x <= 19 or 23 <= x <= 27):
                        v = 1  # Deep-set classical brow/eye socket shadow
                    if y == 20 and x in (17, 25):
                        v = 3  # Blank marble eyeball highlight
                    if 20 <= y <= 26 and x == 20:
                        v = 4  # Chiseled nose bridge highlight
                    if 20 <= y <= 26 and x == 22:
                        v = 1  # Nose shadow
                    if y == 29 and 18 <= x <= 23:
                        v = 1 if x >= 20 else 2  # Upper lip shadow
                    if y == 30 and 19 <= x <= 22:
                        v = 4  # Lower lip marble highlight
            # Curly Greco-Roman laurel hair locks crown (y = 5..21)
            for cx, cy, cr in [
                (14, 12, 3.8), (18, 9, 4.0), (23, 8.5, 4.1), (27.5, 10.5, 3.9),
                (11.5, 16, 3.5), (30.5, 15, 3.6), (10.5, 20.5, 3.1), (31.0, 19.5, 3.1),
                (16, 13, 3.2), (26, 13, 3.2)
            ]:
                if y <= 17 or x <= 13 or x >= 29:
                    dd = (x - cx) ** 2 + (y - cy) ** 2
                    if dd <= cr * cr:
                        curl = ((x - cx) + (y - cy)) / (2.0 * cr)
                        v = 5 if x >= 29 and curl > 0.25 else (4 if curl < -0.2 else (3 if curl < 0.25 else 1))
            g[y][x] = v
    return W, H, rle_encode_sprite(g, W, H)

def build_palm_sprite():
    """28x44 Outrun Miami Silhouette Palm Tree (0=transp, 1=dark silhouette, 2=cyan rim, 3=magenta rim)."""
    W, H = 28, 44
    g = [[0] * W for _ in range(H)]
    # Curved trunk from bottom (14,43) arching to crown (16, 14)
    for y in range(14, H):
        u = (y - 14) / 29.0
        tx = 16.0 - math.sin(u * 1.9) * 3.5
        tw = 1.1 + u * 1.4
        for x in range(W):
            if abs(x - tx) <= tw:
                g[y][x] = 3 if x > tx + tw - 0.9 else (2 if (y % 3 == 0 and x < tx) else 1)
    # 7 arching palm fronds from crown (16, 14)
    fronds = [(-13, -3), (-12, 4), (-8, 9), (-5, -7), (6, -7), (11, -2), (11, 6)]
    for dx, dy in fronds:
        for s in range(22):
            u = s / 21.0
            fx = 16.0 + dx * u
            fy = 14.0 + dy * u + (u * u) * 5.5
            ix, iy = int(round(fx)), int(round(fy))
            if 0 <= ix < W and 0 <= iy < H:
                g[iy][ix] = 2 if dy < 0 else 1
                # Hanging leaflets
                for lf in range(1, int(1 + 3.5 * math.sin(math.pi * u))):
                    if iy + lf < H:
                        g[iy + lf][ix] = 1
    return W, H, rle_encode_sprite(g, W, H)

def fmt_u8_array(name, arr):
    lines = [f"static const uint8_t {name}[{len(arr)}] = {{"]
    for i in range(0, len(arr), 24):
        chunk = ",".join(f"0x{v:02X}u" for v in arr[i:i + 24])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)

def main():
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    inc_dir = os.path.join(root, "core", "include", "omx")
    core_dir = os.path.join(root, "core")
    os.makedirs(inc_dir, exist_ok=True)

    print("[1/3] Synthesizing XIP ROM Transients, One-Shots, Vocal Chops/Stabs, Textures & 128 Wavetables...")
    transients = gen_transients()
    oneshots = gen_oneshots()
    chops = gen_chops_and_stabs()
    textures = gen_textures()
    wt_full, wt_hi = gen_wavetables()

    # Write core/include/omx/rom.h
    rom_h = f"""/* OMNIMATRIX v2.0.0 - XIP Flash ROM Audio Sample, Chop/Stab, Texture & 128-Wavetable Bank
 * 100% const .rodata in XIP Flash -> ZERO KB static SRAM tables! */
#ifndef OMX_ROM_H
#define OMX_ROM_H

#include <stdint.h>

#define OMX_ROM_SR      22050.0f
#define OMX_TR_COUNT    {len(transients)}u
#define OMX_OS_COUNT    {len(oneshots)}u
#define OMX_VC_COUNT    {len(chops)}u
#define OMX_TX_COUNT    {len(textures)}u

#define OMX_WT_BANKS    8u
#define OMX_WT_FRAMES   16u
#define OMX_WT_HI_FR    8u
#define OMX_WT_LEN      256u

typedef enum {{
    OMX_ROM_HYBRID  = 0, /* D-50 / M1 Style: Real ROM Transient + Synth DSP Body */
    OMX_ROM_VINTAGE = 1, /* Vintage ROM Sampler: Classic Linn/DMX/SP-1200/M1 ROM + Filter */
    OMX_ROM_SYNTH   = 2, /* 100% Pure Procedural DSP Synthesis */
    OMX_ROM_MODE_COUNT
}} omx_rom_mode_t;

typedef struct {{
    const uint8_t *data;
    uint32_t       len;
    float          base_hz;
    const char    *name;
}} omx_rom_sample_t;

extern const float            omx_ulaw_lut[256];
extern const omx_rom_sample_t omx_rom_transients[OMX_TR_COUNT];
extern const omx_rom_sample_t omx_rom_oneshots[OMX_OS_COUNT];
extern const omx_rom_sample_t omx_rom_chops[OMX_VC_COUNT];
extern const omx_rom_sample_t omx_rom_textures[OMX_TX_COUNT];
extern const int8_t           omx_wt_rom[OMX_WT_BANKS][OMX_WT_FRAMES][OMX_WT_LEN];
extern const int8_t           omx_wt_rom_hi[OMX_WT_BANKS][OMX_WT_HI_FR][OMX_WT_LEN];

const char *omx_rom_mode_name(uint8_t mode);
const char *omx_wt_bank_name(uint8_t bank);
const char *omx_tex_mode_name(uint8_t tex_mode);

/* Linear-interpolated u-law sample fetch (returns 0.0f when pos >= len - 1) */
static inline float omx_rom_sample_at(const omx_rom_sample_t *s, float pos)
{{
    if (!s || pos < 0.0f) return 0.0f;
    uint32_t idx = (uint32_t)pos;
    if (idx + 1u >= s->len) return 0.0f;
    float frac = pos - (float)idx;
    float a = omx_ulaw_lut[s->data[idx]];
    float b = omx_ulaw_lut[s->data[idx + 1u]];
    return a + (b - a) * frac;
}}

/* 2D bilinear-interpolated Wavetable oscillator with automatic high-octave bandlimiting */
float omx_wt_eval(uint8_t bank, float morph_0_1, float phase_0_1, float freq_hz);

#endif
"""
    with open(os.path.join(inc_dir, "rom.h"), "w", encoding="utf-8") as f:
        f.write(rom_h)

    # Write core/omx_rom_data.c
    c_lines = [
        '/* Auto-generated by tools/gen_omx_rom.py - 100% const XIP Flash ROM (0 B SRAM) */',
        '#include "omx/rom.h"',
        '',
        'const float omx_ulaw_lut[256] = {'
    ]
    lut_vals = [ulaw_to_float(i) for i in range(256)]
    for i in range(0, 256, 8):
        c_lines.append("    " + ", ".join(f"{v:.7f}f" for v in lut_vals[i:i + 8]) + ",")
    c_lines.append("};\n")

    total_rom_bytes = 256 * 4

    def emit_bank(arr_name, prefix, entries):
        nonlocal total_rom_bytes
        meta = []
        for idx, (nm, bhz, flt_buf) in enumerate(entries):
            u8 = [linear_to_ulaw(x) for x in flt_buf]
            sym = f"k_{prefix}_{idx}"
            c_lines.append(fmt_u8_array(sym, u8))
            meta.append((sym, len(u8), bhz, nm))
            total_rom_bytes += len(u8)
        c_lines.append(f"\nconst omx_rom_sample_t {arr_name}[{len(meta)}] = {{")
        for sym, ln, bhz, nm in meta:
            c_lines.append(f'    {{ {sym}, {ln}u, {bhz:.4f}f, "{nm}" }},')
        c_lines.append("};\n")

    emit_bank("omx_rom_transients", "tr", transients)
    emit_bank("omx_rom_oneshots",   "os", oneshots)
    emit_bank("omx_rom_chops",      "vc", chops)
    emit_bank("omx_rom_textures",   "tx", textures)

    c_lines.append("const int8_t omx_wt_rom[OMX_WT_BANKS][OMX_WT_FRAMES][OMX_WT_LEN] = {")
    for b in range(8):
        c_lines.append("  {")
        for fr in range(16):
            row = wt_full[b][fr]
            c_lines.append("    {" + ",".join(str(v) for v in row) + "},")
            total_rom_bytes += 256
        c_lines.append("  },")
    c_lines.append("};\n")

    c_lines.append("const int8_t omx_wt_rom_hi[OMX_WT_BANKS][OMX_WT_HI_FR][OMX_WT_LEN] = {")
    for b in range(8):
        c_lines.append("  {")
        for fr in range(8):
            row = wt_hi[b][fr]
            c_lines.append("    {" + ",".join(str(v) for v in row) + "},")
            total_rom_bytes += 256
        c_lines.append("  },")
    c_lines.append("};\n")

    c_lines.append("""
static const char *const k_rom_mode_names[3] = { "HYBRID", "VINTAGE", "SYNTH" };
static const char *const k_wt_bank_names[8] = {
    "PPG RESO", "FAIRLGHT", "DX7 BELL", "CHOIR", "B3 ORGAN", "SYNC SWP", "SUPERSAW", "SHIMMER"
};
static const char *const k_tex_names[4] = { "OFF", "VINYL", "TAPE", "AIR" };

const char *omx_rom_mode_name(uint8_t mode) { return k_rom_mode_names[mode % 3u]; }
const char *omx_wt_bank_name(uint8_t bank)  { return k_wt_bank_names[bank & 7u]; }
const char *omx_tex_mode_name(uint8_t tm)   { return k_tex_names[tm & 3u]; }

float omx_wt_eval(uint8_t bank, float morph_0_1, float phase_0_1, float freq_hz)
{
    uint32_t b = (uint32_t)(bank & 7u);
    if (morph_0_1 < 0.0f) morph_0_1 = 0.0f;
    if (morph_0_1 > 1.0f) morph_0_1 = 1.0f;
    float p = phase_0_1 - (float)(int)phase_0_1;
    if (p < 0.0f) p += 1.0f;
    float sp = p * 256.0f;
    uint32_t i0 = ((uint32_t)sp) & 255u;
    uint32_t i1 = (i0 + 1u) & 255u;
    float sf = sp - (float)(uint32_t)sp;

    if (freq_hz > 520.0f) {
        float fm = morph_0_1 * 7.0f;
        uint32_t f0 = (uint32_t)fm;
        if (f0 >= 7u) { f0 = 6u; fm = 7.0f; }
        float ff = fm - (float)f0;
        const int8_t *t0 = omx_wt_rom_hi[b][f0];
        const int8_t *t1 = omx_wt_rom_hi[b][f0 + 1u];
        float s0 = (float)t0[i0] + ((float)t0[i1] - (float)t0[i0]) * sf;
        float s1 = (float)t1[i0] + ((float)t1[i1] - (float)t1[i0]) * sf;
        return (s0 + (s1 - s0) * ff) * (1.0f / 127.0f);
    } else {
        float fm = morph_0_1 * 15.0f;
        uint32_t f0 = (uint32_t)fm;
        if (f0 >= 15u) { f0 = 14u; fm = 15.0f; }
        float ff = fm - (float)f0;
        const int8_t *t0 = omx_wt_rom[b][f0];
        const int8_t *t1 = omx_wt_rom[b][f0 + 1u];
        float s0 = (float)t0[i0] + ((float)t0[i1] - (float)t0[i0]) * sf;
        float s1 = (float)t1[i0] + ((float)t1[i1] - (float)t1[i0]) * sf;
        return (s0 + (s1 - s0) * ff) * (1.0f / 127.0f);
    }
}
""")
    with open(os.path.join(core_dir, "omx_rom_data.c"), "w", encoding="utf-8") as f:
        f.write("\n".join(c_lines))
    print(f"   -> Wrote omx_rom_data.c: {total_rom_bytes} bytes ({total_rom_bytes / 1024.0:.1f} KiB) const XIP ROM")

    # ==========================================================================
    # [2/3] Generate Demoscene & Vaporwave Visual ROM (omx_vis_rom.c & vis.h)
    # ==========================================================================
    print("[2/3] Generating Demoscene & Vaporwave Visual LUTs, Palettes & RLE Sprites...")
    VW, VH = 120, 92  # 2x2 pixel-doubled -> 240x184 viewport (y = 20..203)!
    lut_ang = []
    lut_inv = []
    lut_rad = []
    lut_kal = []

    for y in range(VH):
        dy = (y - 45.5) * 1.05
        for x in range(VW):
            dx = (x - 59.5)
            r = math.hypot(dx, dy)
            ang = int(round((math.atan2(dy, dx) + math.pi) * (256.0 / TWO_PI))) & 255
            inv = min(255, int(round(2200.0 / (r + 5.5))))
            rad = min(255, int(round(r * 3.45)))
            # 8-axis mirror-folded kaleidoscope coordinates (ax >= ay >= 0)
            ax = abs(dx)
            ay = abs(dy)
            if ay > ax:
                ax, ay = ay, ax
            ku = min(15, int(ax * 0.25))
            kv = min(15, int(ay * 0.34))
            lut_ang.append(ang)
            lut_inv.append(inv)
            lut_rad.append(rad)
            lut_kal.append((ku << 4) | kv)

    sin256 = [int(round(127.5 + 127.5 * math.sin(TWO_PI * i / 256.0))) for i in range(256)]

    pals = [
        # 0: Vaporwave Miami Sunset 84
        make_gradient_pal2x([
            (0, (9, 6, 26)), (44, (45, 10, 88)), (96, (185, 18, 138)),
            (148, (255, 62, 118)), (198, (255, 188, 42)), (236, (48, 245, 255)), (255, (245, 252, 255))
        ]),
        # 1: Acid Liquid Plasma
        make_gradient_pal2x([
            (0, (5, 10, 14)), (48, (12, 75, 42)), (100, (57, 255, 20)),
            (152, (255, 232, 0)), (204, (255, 20, 168)), (242, (0, 240, 255)), (255, (255, 255, 255))
        ]),
        # 2: UV Goa Liquid Tunnel
        make_gradient_pal2x([
            (0, (6, 4, 20)), (56, (28, 18, 120)), (112, (0, 195, 255)),
            (168, (195, 40, 255)), (218, (255, 160, 30)), (255, (255, 255, 240))
        ]),
        # 3: Tribal Sacred Mandala (Obsidian -> Ember -> Gold -> Jade -> Cyan)
        make_gradient_pal2x([
            (0, (8, 5, 10)), (44, (92, 18, 12)), (96, (255, 92, 16)),
            (146, (255, 215, 36)), (196, (0, 224, 148)), (236, (0, 232, 255)), (255, (255, 250, 230))
        ]),
        # 4: Cyberpunk CRT Phosphor
        make_gradient_pal2x([
            (0, (4, 10, 12)), (64, (8, 58, 46)), (132, (0, 210, 140)),
            (196, (0, 248, 255)), (236, (255, 210, 48)), (255, (255, 255, 255))
        ]),
        # 5: Rave Hyper-Prism
        make_gradient_pal2x([
            (0, (10, 6, 22)), (52, (255, 0, 110)), (104, (131, 56, 236)),
            (156, (58, 134, 255)), (206, (6, 255, 165)), (255, (255, 238, 50))
        ]),
    ]

    bust_w, bust_h, bust_rle = build_helios_bust_sprite()
    palm_w, palm_h, palm_rle = build_palm_sprite()

    vis_h = f"""/* OMNIMATRIX v2.0.0 - 5-Theme Psychedelic, Demoscene & Vaporwave Visual Engine
 * Precomputed XIP Flash LUTs + RLE Sprites (0 KB SRAM LUTs) -> 25-30 FPS zero-underrun! */
#ifndef OMX_VIS_HEADER_H
#define OMX_VIS_HEADER_H

#include "omx/engine.h"
#include <stdint.h>

#define OMX_VIS_W       120u
#define OMX_VIS_H        92u
#define OMX_VIS_CELLS 11040u
#define OMX_VIS_Y0       20u /* 92 * 2 = 184 px height -> y = 20..203 */

typedef enum {{
    OMX_VIS_AUTO = 0,       /* Auto-Scene: switches on drops / turnarounds */
    OMX_VIS_VAPORWAVE,      /* 1. VAPORWAVE SUNSET 84 */
    OMX_VIS_ACID_TUNNEL,    /* 2. ACID PLASMA & LIQUID TUNNEL */
    OMX_VIS_KALEIDOSCOPE,   /* 3. TRIBAL KALEIDOSCOPE / MANDALA */
    OMX_VIS_WATERFALL,      /* 4. CYBERPUNK CRT & 3D WATERFALL + LISSAJOUS */
    OMX_VIS_RAVE_STAGE,     /* 5. MATRIX RAVE STAGE (Rave Shades Mascot + Lasers) */
    OMX_VIS_MODE_COUNT
}} omx_vis_mode_t;

#define OMX_BUST_W {bust_w}u
#define OMX_BUST_H {bust_h}u
#define OMX_PALM_W {palm_w}u
#define OMX_PALM_H {palm_h}u

extern const uint8_t  omx_vis_angle[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_inv_r[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_rad[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_kaleido[OMX_VIS_CELLS];
extern const uint8_t  omx_vis_sin256[256];
extern const uint32_t omx_vis_pal2x[6][256];
extern const uint8_t  omx_vis_bust_rle[{len(bust_rle)}];
extern const uint8_t  omx_vis_palm_rle[{len(palm_rle)}];

/* Tiny 3D Waterfall state (~520 bytes inside omx_ui_t) */
typedef struct {{
    int8_t  wf_rows[12][40];
    uint8_t wf_head;
    uint8_t peak_hold[OMX_TRACKS];
    uint8_t auto_scene;
    uint8_t last_bar;
}} omx_vis_state_t;

const char *omx_vis_mode_name(uint8_t mode);

#endif
"""
    with open(os.path.join(inc_dir, "vis.h"), "w", encoding="utf-8") as f:
        f.write(vis_h)

    vc_lines = [
        '/* Auto-generated by tools/gen_omx_rom.py - Demoscene Visual LUTs & RLE Sprites in XIP ROM */',
        '#include "omx/vis.h"',
        '',
        fmt_u8_array("omx_vis_angle", lut_ang).replace("static const", "const"),
        fmt_u8_array("omx_vis_inv_r", lut_inv).replace("static const", "const"),
        fmt_u8_array("omx_vis_rad", lut_rad).replace("static const", "const"),
        fmt_u8_array("omx_vis_kaleido", lut_kal).replace("static const", "const"),
        fmt_u8_array("omx_vis_sin256", sin256).replace("static const", "const"),
        fmt_u8_array("omx_vis_bust_rle", bust_rle).replace("static const", "const"),
        fmt_u8_array("omx_vis_palm_rle", palm_rle).replace("static const", "const"),
        "\nconst uint32_t omx_vis_pal2x[6][256] = {"
    ]
    for p in pals:
        vc_lines.append("  {")
        for i in range(0, 256, 8):
            vc_lines.append("    " + ", ".join(f"0x{v:08X}u" for v in p[i:i + 8]) + ",")
        vc_lines.append("  },")
    vc_lines.append("};\n")
    vc_lines.append("""
static const char *const k_vis_names[OMX_VIS_MODE_COUNT] = {
    "AUTO-SCN", "VAPOR 84", "ACID TUN", "MANDALA", "CRT 3D", "RAVE STG"
};
const char *omx_vis_mode_name(uint8_t mode) { return k_vis_names[mode % OMX_VIS_MODE_COUNT]; }
""")
    vis_bytes = len(lut_ang) * 4 + 256 + len(bust_rle) + len(palm_rle) + 6 * 256 * 4
    with open(os.path.join(core_dir, "omx_vis_rom.c"), "w", encoding="utf-8") as f:
        f.write("\n".join(vc_lines))
    print(f"   -> Wrote omx_vis_rom.c: {vis_bytes} bytes ({vis_bytes / 1024.0:.1f} KiB) const XIP ROM")
    print(f"[3/3] Done! Total new XIP ROM = {(total_rom_bytes + vis_bytes) / 1024.0:.1f} KiB, 0 B SRAM.")

if __name__ == "__main__":
    main()
