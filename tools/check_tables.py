#!/usr/bin/env python3
"""Checks the engine's constant tables, and the ones it works out at boot,
against the formulas they come from. The engine itself has integers only: the
FM-1's audio interrupt must not use the FPU."""
import math, pathlib, re

SR = 44100
Q24, Q30 = 1 << 24, 1 << 30
SRC = (pathlib.Path(__file__).resolve().parent.parent / "engine" / "vs_engine.c").read_text(encoding="utf-8")

def table(name):
    body = re.search(re.escape(name) + r"\[\d+\][^=]*= \{(.*?)\};", SRC, re.S)[1]
    return [int(x) for x in re.sub(r"/\*.*?\*/", "", body, flags=re.S).split(",") if x.strip()]

# the DRONE's FM ratios, as ratio_text names them
names = re.search(r"ratio_text\[16\] = \{(.*?)\};", SRC, re.S)[1]
assert table("tab_ratio_q16") == [round(float(x) * 65536) for x in re.findall(r'"([\d.]+)"', names)], "tab_ratio_q16"
# the cutoff, every 4th of 128 steps, then one more so the last can interpolate
svf = [round(math.tan(math.pi * min(150 * 2 ** (v / 127 * 7.1), 0.45 * SR) / SR) * 65536) for v in range(128)]
assert table("syn_g")[:32] == svf[::4], "syn_g"
# semitones, Q15
assert table("semi_q15") == [round(32768 * 2 ** (i / 12)) for i in range(12)], "semi_q15"

# The 1024-step sine: the engine works out a quarter at boot (sin_unfold) by
# rotating a Q30 vector, then mirrors it. Check that it gives exactly these.
full = [round(math.sin(2 * math.pi * i / 1024) * 32767) for i in range(1025)]
assert all(full[512 - i] == full[i] for i in range(513)) and all(full[512 + i] == -full[i] for i in range(513))
C, S = round(math.cos(2 * math.pi / 1024) * Q30), round(math.sin(2 * math.pi / 1024) * Q30)
assert (C, S) == (1073721611, 6588356)
c, s = Q30, 0
for i in range(257):
    assert (s * 32767 + (1 << 29)) >> 30 == full[i], ("sin", i)
    c, s = (c * C - s * S + (1 << 29)) >> 30, (s * C + c * S + (1 << 29)) >> 30
def soft(x):
    if x >= 3: return 1.0
    return x * (27 + x * x) / (27 + 9 * x * x)
# soft(x) for x in [0, 4] and sqrt(x) for x in [0, 1], 256 steps (+1 guard), Q24:
# the engine works these out at boot (sin_unfold) in integers, which saves
# 2 KB of flash. Check that its integer forms match the float ones exactly.
for i in range(258):
    den = 110592 + 9 * i * i
    got = (1 << 24) if i >= 192 else (((i * (110592 + i * i)) << 19) + den) // (2 * den)
    assert got == round(soft(4 * i / 256) * Q24), ("soft", i)
    n = i << 40; r = math.isqrt(n); r += n - r * r > r
    assert r == round(math.sqrt(i / 256) * Q24), ("sqrt", i)
print("tables: all as their formulas say")
