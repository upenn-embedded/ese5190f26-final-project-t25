"""Shared-build serial decoding and bounded histories for the desktop viewer."""
from collections import deque
import math
import time

ACC_SCALES = {"2g": .000061, "4g": .000122, "8g": .000244, "16g": .000488}
GYRO_SCALES = {"250dps": .00875, "500dps": .0175, "1000dps": .035, "2000dps": .070}
MODES = ("cal", "static_pre", "walk_normal", "static_post", "walk_slow", "walk_fast",
         "single_leg_stance", "press_test", "stairs_up", "stairs_down", "free")
IMU_AXES = ("ax", "ay", "az", "gx", "gy", "gz")
IMU_SERIES = {"S": IMU_AXES, "S1": tuple("imu1_" + key for key in IMU_AXES)}
IMU_TIMEOUT_S = 1.0
UINT32_RANGE = 1 << 32
UINT32_HALF = UINT32_RANGE // 2
PLOTS = {
    "IMU 0 acceleration": (IMU_SERIES["S"][:3], "g"),
    "IMU 0 angular velocity": (IMU_SERIES["S"][3:], "deg/s"),
    "IMU 1 acceleration": (IMU_SERIES["S1"][:3], "g"),
    "IMU 1 angular velocity": (IMU_SERIES["S1"][3:], "deg/s"),
    "IMU corrected gyro": (("bx", "by", "bz"), "deg/s"),
    "IMU 1 corrected gyro": (("imu1_bx", "imu1_by", "imu1_bz"), "deg/s"),
    "FSR left foot": (("fsr0", "fsr1", "fsr2", "fsr3"), "ADC counts"),
    "FSR right foot": (("fsr4", "fsr5", "fsr6", "fsr7"), "ADC counts"),
    "FSR contact": (("contact_L", "contact_R"), "0 = off / 1 = contact"),
    "FSR durations": (("cycle_L", "stance_L", "swing_L", "cycle_R", "stance_R", "swing_R"), "ms"),
    "IMU gait durations": (("imu_cycle", "imu_stance", "imu_swing"), "ms"),
    "IMU 1 gait durations": (("imu1_cycle", "imu1_stance", "imu1_swing"), "ms"),
    "PC corrected gyro": (("pc_bx", "pc_by", "pc_bz"), "deg/s"),
    "PC IMU gait durations": (("pc_imu_cycle", "pc_imu_stance", "pc_imu_swing"), "ms"),
    "PC IMU 1 corrected gyro": (("pc_imu1_bx", "pc_imu1_by", "pc_imu1_bz"), "deg/s"),
    "PC IMU 1 gait durations": (("pc_imu1_cycle", "pc_imu1_stance", "pc_imu1_swing"), "ms"),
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
        self.clear_plot_history()
        self.acc_scale, self.gyro_scale = .000244, .035
        self.imu_cal = self.fsr_cal = "not calibrated"
        self.imu1_cal = "not calibrated"
        self.imu_reason = self.fsr_reason = 'NONE'
        self.imu1_reason = 'NONE'
        self.motor = "unknown / waiting for firmware"
        self.app = "unknown"
        self.motor_supported = False
        self.counts = {"S": 0, "S1": 0, "F": 0, "errors": 0, "malformed": 0, "seq_gaps": 0}
        self.imu_secondary_reported = False
        self.imu1_cal_supported = False
        self.skipped = self.dropped = 0
        self.imu_dropped = self.imu1_dropped = 0
        self.tx_dropped = 0
        self.processing = 'firmware'

    def clear_plot_history(self):
        self.generation = getattr(self, "generation", 0) + 1
        self.series = {key: deque(maxlen=self.capacity) for keys, _ in PLOTS.values() for key in keys}
        self.last_seq, self.last_read_ms = {}, {}
        self.imu_last_valid, self.imu_errors = {}, {}
        self.plot_clock_ms = None
        self.plot_breaks = set()

    def pause_preview(self):
        self.plot_breaks.update(key for key, history in self.series.items() if history)
        self.imu_last_valid.clear()
        self.imu_errors.clear()

    @property
    def plot_time(self):
        return (self.plot_clock_ms or 0) / 1000

    def extend_time(self, device_ms):
        # Place both IMUs and the FSR on the same timeline across uint32 rollover.
        if self.plot_clock_ms is None:
            return device_ms
        offset = (device_ms - self.plot_clock_ms + UINT32_HALF) % UINT32_RANGE - UINT32_HALF
        return self.plot_clock_ms + offset

    def advance_plot_clock(self, extended_ms):
        if self.plot_clock_ms is None or extended_ms > self.plot_clock_ms:
            self.plot_clock_ms = extended_ms

    def add(self, key, t, value, *, continuous=False):
        extended_ms = self.extend_time(t)
        self.advance_plot_clock(extended_ms)
        timestamp = extended_ms / 1000
        history = self.series[key]
        if history:
            # FIFO timestamps are estimates and can move back slightly between batches.
            last_timestamp = history[-1][0]
            timestamp = max(last_timestamp, timestamp)
            if key in self.plot_breaks or (continuous and timestamp - last_timestamp > IMU_TIMEOUT_S):
                history.append((timestamp, math.nan))
        self.plot_breaks.discard(key)
        history.append((timestamp, value))

    def observe(self, kind, seq, read_ms):
        timestamp = self.extend_time(read_ms)
        if kind in self.last_seq:
            seq_delta = (seq - self.last_seq[kind]) % UINT32_RANGE
            # A reboot moves the hardware read clock and the sequence counter backwards.
            if seq_delta >= UINT32_HALF and timestamp < self.last_read_ms[kind]:
                self.clear_plot_history()
                timestamp = read_ms
            elif seq_delta != 1:
                self.counts["seq_gaps"] += 1
        self.advance_plot_clock(timestamp)
        self.last_seq[kind], self.last_read_ms[kind] = seq, timestamp
        self.counts[kind] += 1

    def imu_status(self, kind, now):
        if kind in self.imu_errors:
            return self.imu_errors[kind]
        if kind in self.imu_last_valid:
            return ("Receiving" if now - self.imu_last_valid[kind] <= IMU_TIMEOUT_S
                    else "No recent data")
        if kind == "S1" and not self.imu_secondary_reported and self.counts["S"]:
            return "No stream reported"
        return "Waiting for data"

    def feed(self, line, *, received_at=None):
        """Return True for a valid recognized record; bad input never kills the UI."""
        fields = line.strip().split(",")
        try:
            kind = fields[0]
            if line.startswith("#C,ODR="):
                config = key_values(line)
                self.acc_scale = ACC_SCALES[config["A"]]
                self.gyro_scale = GYRO_SCALES[config["G"]]
            elif line.startswith("#C,app="):
                config = key_values(line)
                self.app = config.get("app", "unknown")
                self.motor_supported = config.get("motor") == "1"
                self.processing = config.get('processing', 'firmware')
            elif line.startswith("#C,imu_mux="):
                config = key_values(line)
                self.imu_secondary_reported |= "1" in config.get("imu_channels", "").split(":")
                self.imu1_cal_supported = config.get("imu1_cal_cmd") == "v"
            elif line.startswith("#K,state="):
                config = key_values(line)
                self.imu_cal = config['state']
                self.imu_reason = config.get('reason', 'NONE')
            elif line.startswith("#K1,state="):
                config = key_values(line)
                self.imu1_cal = config["state"]
                self.imu1_reason = config.get("reason", "NONE")
            elif line.startswith("#FC,state="):
                config = key_values(line)
                self.fsr_cal = config['state']
                self.fsr_reason = config.get('reason', 'NONE')
            elif kind == "#M":
                config = key_values(line)
                self.motor_supported = True
                self.motor = f"{'ON' if config['run'] == '1' else 'OFF'} | {config['period_ms']} ms | duty {config['duty_pct']}%"
            elif kind in ("#E", "#E1"):
                self.counts["errors"] += 1
                stream = "S" if kind == "#E" else "S1"
                self.imu_errors[stream] = "Error (" + fields[1] + ")" if len(fields) > 1 else "Error"
            elif kind == '#D':
                config = key_values(line)
                self.imu_dropped = int(config['imu_dropped'])
                self.imu1_dropped = int(config.get('imu1_dropped', 0))
                self.tx_dropped = int(config.get('tx_dropped', 0))
            elif kind in IMU_SERIES:
                if len(fields) != 11 or fields[10] not in ("0", "1"):
                    raise ValueError("IMU sample format")
                seq, t, read_ms = map(int, fields[1:4])
                valid = fields[10] == "1"
                values = [int(x) for x in fields[4:10]] if valid else [math.nan] * 6
                self.observe(kind, seq, read_ms)
                if kind == "S1":
                    self.imu_secondary_reported = True
                if valid:
                    self.imu_last_valid[kind] = time.monotonic() if received_at is None else received_at
                    self.imu_errors.pop(kind, None)
                else:
                    self.imu_errors.setdefault(kind, "Invalid data")
                for index, (key, value) in enumerate(zip(IMU_SERIES[kind], values)):
                    scale = self.acc_scale if index < 3 else self.gyro_scale
                    self.add(key, t, value * scale, continuous=True)
            elif kind in ("B", "HB", "B1", "HB1"):
                if len(fields) != 8:
                    raise ValueError("B field count")
                t = int(fields[2])
                values = [int(x) / 1000 for x in fields[3:6]] if fields[6] == "1" else [math.nan] * 3
                prefix = ("pc_" if kind.startswith("H") else "") + ("imu1_" if kind.endswith("1") else "")
                for key, value in zip(("bx", "by", "bz"), values):
                    self.add(prefix + key, t, value, continuous=True)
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
                        self.add(f"fsr{i}", t, value, continuous=True)
                if raw_only:
                    self.skipped, self.dropped = tail
                    return True
                keys = ("contact_L", "contact_R", "cycle_L", "stance_L", "swing_L", "cycle_R", "stance_R", "swing_R")
                for key, value in zip(keys, tail[1:9]):
                    pc_result = kind == 'HF' and self.processing == 'hybrid'
                    self.add('pc_'+key if pc_result else key, t, value if tail[0] else math.nan)
                if kind == 'F': self.skipped, self.dropped = tail[-2:]
            elif kind in ("P", "HP", "P1", "HP1"):
                if len(fields) != 5:
                    raise ValueError("P field count")
                t = int(fields[1])
                prefix = ("pc_" if kind.startswith("H") else "") + ("imu1_" if kind.endswith("1") else "imu_")
                for key, value in zip(("cycle", "stance", "swing"), fields[2:]):
                    self.add(prefix + key, t, int(value))
            elif kind not in ("G", "HG", "G1", "HG1", "#HK", "#HK1", "#HFC", "#MODE", "#K", "#K1", "#C", "#F", "#R", "#HOST"):
                return False
            return True
        except (ValueError, KeyError, IndexError):
            self.counts["malformed"] += 1
            return False
