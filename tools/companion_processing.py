"""Existing PC algorithms in parallel with MCU results, using device calibration.

HB/HG/HP and HF are PC-derived, with a 1 suffix for the second IMU.
The MCU supplies the independent calibration state and bias for each IMU.
"""
from host_processing import HostProcessor, ImuGait, Foot


class CompanionProcessor:
    def __init__(self):
        self.processor = HostProcessor()
        self.secondary = None

    def feed(self, line):
        fields = line.split(',')
        secondary = fields[0] in ('S1', '#K1')
        if secondary:
            if self.secondary is None:
                self.secondary = HostProcessor()
            fields[0] = fields[0][:-1]
            line = ','.join(fields)
        p = self.secondary if secondary else self.processor
        values = dict(item.split('=', 1) for item in fields[1:] if '=' in item)
        try:
            if line.startswith('#K,state='):
                p.imu_state = 'IDLE'  # READY is accepted only with its bias snapshot.
                p.gait = ImuGait()
                return []
            if line.startswith('#K,BIAS,'):
                p.bias = [int(values['q8'+axis]) for axis in 'xyz']
                p.cal_id = int(values['id'])
                p.imu_state = 'READY'
                return []
            if line.startswith('#FC,state='):
                p.fsr_state = 'IDLE'
                p.feet = [Foot(), Foot()]
                return []
            if line.startswith('#FC,BASELINE,'):
                baseline = [int(values['adc'+str(i)]) for i in range(8)]
                if any(v < 0 or v > 100 for v in baseline): return []
                p.baseline, p.fsr_state = baseline, 'READY'
                return []
        except (KeyError, ValueError):
            return []
        if fields[0] == 'F' and len(fields) == 22:
            line = ','.join(fields[:11]+fields[-2:])
        result=[]
        for derived in p.feed(line):
            kind, rest = derived.split(',',1)
            kind = {'B':'HB','G':'HG','P':'HP','#K':'#HK','#FC':'#HFC'}.get(kind,kind)
            if secondary:
                kind += '1'
            result.append(kind+','+rest)
        return result
