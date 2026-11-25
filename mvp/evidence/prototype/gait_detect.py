"""Gait-event detector, version 3: toe-off, mid-swing peak, heel strike and cycle durations.

Written the way the firmware will run it: one frame at a time, integers only,
no look-ahead. Inputs are the raw sensor values from the S lines.

    gz  shank flexion rate   rises to a maximum as the foot pushes off,
                             then swings far negative while the leg swings forward
    ay  impact axis          spikes positive when the heel lands

State machine:

    IDLE --gz below SWING_THRESHOLD--> SWING      report the toe-off (last gz maximum)
    SWING --gz back above half its minimum--> LANDING   report the swing peak
    LANDING --ay spike passes its top--> IDLE     report the heel strike
    LANDING --no spike within LANDING_TIMEOUT_MS--> IDLE

A gait cycle runs from one heel strike to the next. It is reported at the second
heel strike, split at the toe-off in between:  cycle = stance + swing.
No cycle is reported across a heel strike the detector knows it missed, or when the
interval is longer than MAX_CYCLE_MS or more than 1.5 times the previous one
(a pause, a turn, or an unseen step).
"""
from collections import namedtuple

DPS_PER_LSB = 0.035       # gyro, +/-1000 dps range
G_PER_LSB = 0.000244      # accel, +/-8 g range

SWING_THRESHOLD = round(-100 / DPS_PER_LSB)   # gz below this starts a swing
RISE_HYSTERESIS = round(20 / DPS_PER_LSB)     # gz rise that starts a new search for the maximum
HEEL_THRESHOLD = round(0.5 / G_PER_LSB)       # ay above this is a heel-strike spike
LANDING_TIMEOUT_MS = 400
MAX_CYCLE_MS = 5000                           # a longer interval is a pause, not a gait cycle

IDLE, SWING, LANDING = range(3)

# t_ms: when the event happened.  detected_ms: when the detector could report it.
Event = namedtuple("Event", "kind t_ms value detected_ms")
# t_ms: the heel strike that ends the cycle.
Cycle = namedtuple("Cycle", "t_ms cycle_ms stance_ms swing_ms")


class GaitDetector:
    def __init__(self):
        self.state = IDLE
        self.top_t = self.top_gz = 0        # latest gz maximum: the toe-off candidate
        self.low_gz = 0                     # lowest gz since that maximum
        self.peak_t = self.peak_gz = 0      # deepest gz sample of the current swing
        self.spike_t = self.spike_ay = 0    # highest ay sample of the current landing
        self.landing_start = 0
        self.cycle_start = 0                # previous heel strike
        self.cycle_open = False             # no heel strike was missed since then
        self.toe_off_t = 0                  # the toe-off after it
        self.last_interval = 0              # previous heel-strike-to-heel-strike interval

    def update(self, t_ms, ay, gz):
        """Feed one frame. Returns the records confirmed by it: [], [Event] or [Event, Cycle]."""
        # Follow gz upwards. Once it has turned down, only a clear new rise moves the
        # maximum, so the steady fall into the swing leaves it at the push-off.
        if gz >= self.top_gz or gz > self.low_gz + RISE_HYSTERESIS:
            self.top_t, self.top_gz, self.low_gz = t_ms, gz, gz
        elif gz < self.low_gz:
            self.low_gz = gz

        if self.state == IDLE:
            if gz < SWING_THRESHOLD:
                self.state = SWING
                self.peak_t, self.peak_gz = t_ms, gz
                self.toe_off_t = self.top_t
                return [Event("toe_off", self.top_t, self.top_gz, t_ms)]

        elif self.state == SWING:
            if gz < self.peak_gz:
                self.peak_t, self.peak_gz = t_ms, gz
            elif 2 * gz > self.peak_gz:
                self.state = LANDING
                self.landing_start = t_ms
                self.spike_t, self.spike_ay = t_ms, HEEL_THRESHOLD
                return [Event("swing_peak", self.peak_t, self.peak_gz, t_ms)]

        elif self.state == LANDING:
            if ay > self.spike_ay:
                self.spike_t, self.spike_ay = t_ms, ay
            elif self.spike_ay > HEEL_THRESHOLD:
                self.state = IDLE
                records = [Event("heel_strike", self.spike_t, self.spike_ay, t_ms)]
                interval = self.spike_t - self.cycle_start
                if (self.cycle_open and interval <= MAX_CYCLE_MS
                        and interval <= self.last_interval + self.last_interval // 2):
                    records.append(Cycle(self.spike_t, interval,
                                         self.toe_off_t - self.cycle_start,
                                         self.spike_t - self.toe_off_t))
                self.cycle_start, self.cycle_open, self.last_interval = self.spike_t, True, interval
                return records
            elif t_ms - self.landing_start > LANDING_TIMEOUT_MS:
                self.state = IDLE
                self.cycle_open = False     # this step landed without a spike: cycle unknown

        return []
