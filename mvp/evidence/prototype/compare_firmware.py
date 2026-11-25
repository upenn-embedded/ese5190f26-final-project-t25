"""Check the firmware's G and P lines against the prototype run on the same S lines.

Usage:
    python compare_firmware.py <session.log>

Use the session log, not a segment: the detector must see every frame since power-up.
"""
import sys

from gait_detect import GaitDetector

KIND = {"TO": "toe_off", "SP": "swing_peak", "HS": "heel_strike"}

detector = GaitDetector()
firmware, prototype = [], []
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    p = line.strip().split(",")
    if p[0] == "S" and len(p) == 11 and p[10] == "1":      # S,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid
        prototype += map(tuple, detector.update(int(p[2]), int(p[5]), int(p[9])))
    elif p[0] == "G" and len(p) == 5:                       # G,kind,t_ms,value_raw,detected_ms
        firmware.append((KIND[p[1]], int(p[2]), int(p[3]), int(p[4])))
    elif p[0] == "P" and len(p) == 5:                       # P,t_ms,cycle_ms,stance_ms,swing_ms
        firmware.append(tuple(map(int, p[1:])))

print(f"firmware: {len(firmware)} records, prototype: {len(prototype)} records (events and cycles)")
if firmware == prototype:
    print("identical")
else:
    first = next((i for i, (f, q) in enumerate(zip(firmware, prototype)) if f != q),
                 min(len(firmware), len(prototype)))
    print(f"first difference at record {first}:")
    print("  firmware ", firmware[first] if first < len(firmware) else "(none)")
    print("  prototype", prototype[first] if first < len(prototype) else "(none)")
