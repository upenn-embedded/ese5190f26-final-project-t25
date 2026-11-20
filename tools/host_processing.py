"""PC-side calibration and gait estimates for raw1 firmware; uses device time.

Thresholds match the existing FSR and GD3 algorithms. Outputs are derived records,
not additional sensor measurements. Never called by the plotting/UI thread.
"""
from dataclasses import dataclass
import time


@dataclass
class Foot:
    contact: bool = False
    count: int = 0
    first: int = 0
    ic: int | None = None
    to: int | None = None
    peak: int = 0
    last_peak: int = 0
    swing_min: int = 0
    cycle: int = 0
    stance: int = 0
    swing: int = 0

    def update(self, raw, baseline, now):
        load = [max(0, r-b) for r, b in zip(raw, baseline)]
        total, largest = sum(load), max(load)
        if self.contact:
            self.peak = max(self.peak, total)
            want = largest >= 20 and total >= self.peak // 4
        else:
            self.swing_min = min(self.swing_min, total)
            want = largest >= 40 and total >= self.swing_min + self.last_peak // 8
        if want == self.contact:
            self.count = 0
            return
        if not self.count:
            self.first = now
        self.count += 1
        if self.count < 3:
            return
        self.count, self.contact = 0, want
        if want:
            if self.ic is not None and self.to is not None and 0 < self.first-self.ic <= 3000:
                self.cycle, self.stance, self.swing = self.first-self.ic, self.to-self.ic, self.first-self.to
            self.ic, self.to, self.peak = self.first, None, total
        else:
            self.to, self.last_peak, self.swing_min = self.first, self.peak, total


class ImuGait:
    def __init__(self):
        self.state = 'IDLE'
        self.top_t = self.top_gz = self.low_gz = 0
        self.peak_t = self.peak_gz = self.spike_t = self.spike_ay = 0
        self.landing_start = self.toe_off = 0
        self.cycle_start = None
        self.last_interval = 0

    def update(self, t, ay, gz):
        out = []
        if gz >= self.top_gz or gz > self.low_gz + 571:
            self.top_t, self.top_gz, self.low_gz = t, gz, gz
        elif gz < self.low_gz:
            self.low_gz = gz
        if self.state == 'IDLE' and gz < -2857:
            self.state, self.peak_t, self.peak_gz, self.toe_off = 'SWING', t, gz, self.top_t
            out.append(f'G,TO,{self.top_t},{self.top_gz},{t}')
        elif self.state == 'SWING':
            if gz < self.peak_gz:
                self.peak_t, self.peak_gz = t, gz
            elif 2*gz > self.peak_gz:
                self.state, self.landing_start, self.spike_t, self.spike_ay = 'LANDING', t, t, 2049
                out.append(f'G,SP,{self.peak_t},{self.peak_gz},{t}')
        elif self.state == 'LANDING':
            if ay > self.spike_ay:
                self.spike_t, self.spike_ay = t, ay
            elif self.spike_ay > 2049:
                self.state = 'IDLE'
                out.append(f'G,HS,{self.spike_t},{self.spike_ay},{t}')
                if self.cycle_start is not None:
                    interval = self.spike_t-self.cycle_start
                    if (0 < interval <= 5000 and
                            (not self.last_interval or interval <= self.last_interval*1.5) and
                            self.cycle_start <= self.toe_off <= self.spike_t):
                        out.append(f'P,{self.spike_t},{interval},{self.toe_off-self.cycle_start},{self.spike_t-self.toe_off}')
                    self.last_interval = interval
                self.cycle_start = self.spike_t
            elif t-self.landing_start > 400:
                self.state, self.cycle_start = 'IDLE', None
        return out


class HostProcessor:
    def __init__(self):
        self.imu_state = self.fsr_state = 'IDLE'
        self.cal_id = 0
        self.bias = [0, 0, 0]
        self.baseline = [0]*8
        self.imu_start = self.first_collect = None
        self.imu_sum, self.imu_n = [0]*3, 0
        self.fsr_sum, self.fsr_n = [0]*8, 0
        self.last = {}
        self.last_read_ms = None
        self.rx_wall = {}
        self.feet = [Foot(), Foot()]
        self.gait = ImuGait()

    def imu_status(self, reason='NONE'):
        t = self.last.get('S', (0, 0))[1]
        return f'#K,state={self.imu_state},id={self.cal_id},t_ms={t},reason={reason},source=host'

    def fsr_status(self, reason='NONE'):
        return f'#FC,state={self.fsr_state},reason={reason},source=host'

    def command(self, command):
        if command == 'c':
            self.cal_id += 1
            self.imu_state = 'SETTLE'
            self.imu_start = self.last.get('S', (None, None))[1]
            self.first_collect, self.imu_sum, self.imu_n = None, [0]*3, 0
            self.rx_wall['S'] = time.monotonic()
            self.gait = ImuGait()
            return [self.imu_status()]
        if command == 'f':
            self.fsr_state, self.fsr_sum, self.fsr_n = 'COLLECT', [0]*8, 0
            self.feet = [Foot(), Foot()]
            self.rx_wall['F'] = time.monotonic()
            return [self.fsr_status()]
        if command == 'x':
            self.imu_state = 'FAILED'
            self.gait = ImuGait()
            out = [self.imu_status('ABORT')]
            if self.fsr_state == 'COLLECT':
                self.fsr_state = 'IDLE'
                out.append(self.fsr_status('ABORT'))
            return out
        return []

    def tick(self):
        """Fail a calibration if the serial stream stops entirely."""
        out, now = [], time.monotonic()
        if self.imu_state in ('SETTLE', 'COLLECT') and now-self.rx_wall.get('S', now) > 1:
            self.imu_state = 'FAILED'
            out.append(self.imu_status('NO_DATA'))
        if self.fsr_state == 'COLLECT' and now-self.rx_wall.get('F', now) > 1:
            self.fsr_state = 'FAILED'
            out.append(self.fsr_status('NO_DATA'))
        return out

    def feed(self, line):
        fields = line.split(',')
        kind = fields[0]
        if not ((kind == 'S' and len(fields) == 11) or (kind == 'F' and len(fields) == 13)):
            return []
        try:
            seq, t = int(fields[1]), int(fields[2])
            read_ms = int(fields[3]) if kind == 'S' else None
            valid = kind == 'F' or fields[-1] == '1'
            raw = [int(x) for x in (fields[3:11] if kind == 'F' else fields[4:10])] if valid else [0]*6
            if kind == 'F' and any(v < 0 or v > 1023 for v in raw):
                return []
            if kind == 'S' and valid and any(v < -32768 or v > 32767 for v in raw):
                return []
            counters = [int(x) for x in fields[-2:]] if kind == 'F' else []
        except ValueError:
            return []
        previous = self.last.get(kind)
        gap = False
        if previous is not None:
            dt = t-previous[1]
            gap = seq != ((previous[0]+1) & 0xffffffff)
            if kind == 'S':
                # FIFO sample times are estimates: two distinct frames can have
                # equal t_ms. Accept that only when MCU read time advances.
                read_dt = read_ms-self.last_read_ms
                gap |= not (0 <= dt <= 30 and 0 <= read_dt <= 30)
                gap |= dt == 0 and read_dt == 0
            else:
                gap |= not 0 < dt <= 20
        if kind == 'S':
            self.last_read_ms = read_ms
        self.last[kind] = seq, t
        self.rx_wall[kind] = time.monotonic()
        if kind == 'F':
            return self.fsr_frame(seq, t, raw, counters, gap)
        return self.imu_frame(seq, t, raw, valid, gap)

    def imu_frame(self, seq, t, raw, valid, gap):
        out = []
        if gap or not valid:
            self.gait = ImuGait()
            if self.imu_state in ('SETTLE', 'COLLECT'):
                self.imu_state = 'FAILED'
                out.append(self.imu_status('GAP' if gap else 'IO'))
        if not valid:
            return out
        if self.imu_state == 'SETTLE':
            if self.imu_start is None:
                self.imu_start = t
            if t-self.imu_start >= 3000:
                self.imu_state = 'COLLECT'
                out.append(self.imu_status())
        if self.imu_state == 'COLLECT':
            if any(abs(v) > 86 for v in raw[3:]):
                self.imu_state = 'FAILED'
                out.append(self.imu_status('GYRO_MOTION'))
            else:
                if self.first_collect is None:
                    self.first_collect = t
                self.imu_sum = [a+b for a, b in zip(self.imu_sum, raw[3:])]
                self.imu_n += 1
                if t-self.first_collect >= 5000:
                    self.bias = [int(v*256/self.imu_n) for v in self.imu_sum]
                    self.imu_state = 'READY'
                    out += [self.imu_status(), f'#K,BIAS,id={self.cal_id},q8x={self.bias[0]},q8y={self.bias[1]},q8z={self.bias[2]}']
        if self.imu_state == 'READY':
            corrected = [int((v*256-b)*35/256) for v,b in zip(raw[3:], self.bias)]
            out.append(f'B,{seq},{t},'+','.join(map(str,corrected))+f',1,{self.cal_id}')
            out.extend(self.gait.update(t, raw[1], raw[5]))
        return out

    def fsr_frame(self, seq, t, raw, counters, gap):
        out = []
        if gap:
            self.feet = [Foot(), Foot()]
            if self.fsr_state == 'COLLECT':
                self.fsr_state = 'FAILED'
                out.append(self.fsr_status('GAP'))
        if self.fsr_state == 'COLLECT':
            self.fsr_sum = [a+b for a,b in zip(self.fsr_sum,raw)]
            self.fsr_n += 1
            if self.fsr_n == 100:
                base = [v//100 for v in self.fsr_sum]
                self.fsr_state = 'FAILED' if max(base) > 100 else 'READY'
                if self.fsr_state == 'READY':
                    self.baseline = base
                    out.append('#FC,BASELINE,'+','.join(f'adc{i}={v}' for i,v in enumerate(base)))
                out.append(self.fsr_status('LOADED' if self.fsr_state == 'FAILED' else 'NONE'))
        if self.fsr_state == 'READY':
            for i,foot in enumerate(self.feet):
                foot.update(raw[i*4:i*4+4], self.baseline[i*4:i*4+4], t)
        values = [seq,t]+raw+[int(self.fsr_state == 'READY')]+[int(f.contact) for f in self.feet]
        for foot in self.feet:
            values += [foot.cycle,foot.stance,foot.swing]
        out.append('HF,'+','.join(map(str,values+counters)))
        return out
