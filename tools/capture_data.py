"""Shared-build serial decoding and bounded histories for the desktop viewer."""
from collections import deque
import math

ACC_SCALES = {"2g": .000061, "4g": .000122, "8g": .000244, "16g": .000488}
GYRO_SCALES = {"250dps": .00875, "500dps": .0175, "1000dps": .035, "2000dps": .070}
MODES = ("cal", "static_pre", "walk_normal", "static_post", "walk_slow", "walk_fast",
         "single_leg_stance", "press_test", "stairs_up", "stairs_down", "free")
PLOTS = {
    "IMU acceleration": (("ax", "ay", "az"), "g"),
    "IMU angular velocity": (("gx", "gy", "gz"), "deg/s"),
    "IMU corrected gyro": (("bx", "by", "bz"), "deg/s"),
    "FSR left foot": (("fsr0", "fsr1", "fsr2", "fsr3"), "ADC counts"),
    "FSR right foot": (("fsr4", "fsr5", "fsr6", "fsr7"), "ADC counts"),
    "FSR contact": (("contact_L", "contact_R"), "0 = off / 1 = contact"),
    "FSR durations": (("cycle_L", "stance_L", "swing_L", "cycle_R", "stance_R", "swing_R"), "ms"),
    "IMU gait durations": (("imu_cycle", "imu_stance", "imu_swing"), "ms"),
    "PC corrected gyro": (("pc_bx", "pc_by", "pc_bz"), "deg/s"),
    "PC IMU gait durations": (("pc_imu_cycle", "pc_imu_stance", "pc_imu_swing"), "ms"),
    "PC FSR contact": (("pc_contact_L", "pc_contact_R"), "0 = off / 1 = contact"),
    "PC FSR durations": (("pc_cycle_L", "pc_stance_L", "pc_swing_L", "pc_cycle_R", "pc_stance_R", "pc_swing_R"), "ms"),
}


def key_values(line):
    return dict(item.split("=", 1) for item in line.split(",")[1:] if "=" in item)


class DataModel:
    def __init__(self, capacity=6500):
        self.capacity = capacity
        self.clear()

    def clear(self):
        self.generation = getattr(self, "generation", 0) + 1
        self.series = {key: deque(maxlen=self.capacity) for keys, _ in PLOTS.values() for key in keys}
        self.acc_scale, self.gyro_scale = .000244, .035
        self.imu_cal = self.fsr_cal = "not calibrated"
        self.imu_reason = self.fsr_reason = 'NONE'
        self.motor = "unknown / waiting for firmware"
        self.app = "unknown"
        self.motor_supported = False
        self.counts = {"S": 0, "F": 0, "errors": 0, "malformed": 0, "seq_gaps": 0}
        self.last_seq, self.last_time = {}, {}
        self.skipped = self.dropped = 0
        self.imu_dropped = 0
        self.tx_dropped = 0
        self.processing = 'firmware'

    def add(self, key, t, value):
        self.series[key].append((t / 1000, value))

    def observe(self, kind, seq, t):
        # Reconnect/reset and uint32 rollover must not draw a line backwards through time.
        if kind in self.last_time and t < self.last_time[kind]:
            for history in self.series.values():
                history.clear()
            self.last_seq.clear()
            self.last_time.clear()
        if kind in self.last_seq and seq != (self.last_seq[kind] + 1) & 0xFFFFFFFF:
            self.counts["seq_gaps"] += 1
        self.last_seq[kind], self.last_time[kind] = seq, t
        self.counts[kind] += 1

    def feed(self, line):
        """Return True for a valid recognized record; bad input never kills the UI."""
        fields = line.strip().split(",")
        try:
            kind = fields[0]
            if line.startswith("#C,GaitSense"):
                self.clear()
            elif line.startswith("#C,ODR="):
                config = key_values(line)
                self.acc_scale = ACC_SCALES[config["A"]]
                self.gyro_scale = GYRO_SCALES[config["G"]]
            elif line.startswith("#C,app="):
                config = key_values(line)
                self.app = config.get("app", "unknown")
                self.motor_supported = config.get("motor") == "1"
                self.processing = config.get('processing', 'firmware')
            elif line.startswith("#K,state="):
                config = key_values(line)
                self.imu_cal = config['state']
                self.imu_reason = config.get('reason', 'NONE')
            elif line.startswith("#FC,state="):
                config = key_values(line)
                self.fsr_cal = config['state']
                self.fsr_reason = config.get('reason', 'NONE')
            elif kind == "#M":
                config = key_values(line)
                self.motor_supported = True
                self.motor = f"{'ON' if config['run'] == '1' else 'OFF'} | {config['period_ms']} ms | duty {config['duty_pct']}%"
            elif kind == "#E":
                self.counts["errors"] += 1
            elif kind == '#D':
                config = key_values(line)
                self.imu_dropped = int(config['imu_dropped'])
                self.tx_dropped = int(config.get('tx_dropped', 0))
            elif kind == "S":
                if len(fields) != 11:
                    raise ValueError("S field count")
                seq, t = int(fields[1]), int(fields[2])
                self.observe(kind, seq, t)
                values = [int(x) for x in fields[4:10]] if fields[10] == "1" else [None] * 6
                for key, value in zip(("ax", "ay", "az", "gx", "gy", "gz"), values):
                    scale = self.acc_scale if key.startswith("a") else self.gyro_scale
                    self.add(key, t, value * scale if value is not None else math.nan)
            elif kind in ("B", "HB"):
                if len(fields) != 8:
                    raise ValueError("B field count")
                t = int(fields[2])
                values = [int(x) / 1000 for x in fields[3:6]] if fields[6] == "1" else [math.nan] * 3
                for key, value in zip(("bx", "by", "bz"), values):
                    self.add("pc_"+key if kind == "HB" else key, t, value)
            elif kind in ("F", "HF"):
                if len(fields) not in (13, 18, 22):
                    raise ValueError("F field count")
                raw_only = len(fields) == 13
                n = 8 if raw_only else len(fields) - 14
                seq, t = int(fields[1]), int(fields[2])
                raw = [int(x) for x in fields[3:3+n]]
                tail = [int(x) for x in fields[3+n:]]
                if any(x < 0 or x > 1023 for x in raw):
                    raise ValueError("ADC range")
                if kind == 'F':
                    self.observe(kind, seq, t)
                    for i, value in enumerate(raw):
                        self.add(f"fsr{i}", t, value)
                if raw_only:
                    self.skipped, self.dropped = tail
                    return True
                keys = ("contact_L", "contact_R", "cycle_L", "stance_L", "swing_L", "cycle_R", "stance_R", "swing_R")
                for key, value in zip(keys, tail[1:9]):
                    pc_result = kind == 'HF' and self.processing == 'hybrid'
                    self.add('pc_'+key if pc_result else key, t, value if tail[0] else math.nan)
                if kind == 'F': self.skipped, self.dropped = tail[-2:]
            elif kind in ("P", "HP"):
                if len(fields) != 5:
                    raise ValueError("P field count")
                t = int(fields[1])
                for key, value in zip(("imu_cycle", "imu_stance", "imu_swing"), fields[2:]):
                    self.add("pc_"+key if kind == "HP" else key, t, int(value))
            elif kind not in ("G", "HG", "#HK", "#HFC", "#MODE", "#K", "#C", "#F", "#R", "#HOST"):
                return False
            return True
        except (ValueError, KeyError, IndexError):
            self.counts["malformed"] += 1
            return False
