import tempfile
import time
import unittest
from pathlib import Path
from capture_data import DataModel
from capture_io import CaptureWorker
from host_processing import HostProcessor, ImuGait
from check_capture import check_fsr
from test_capture import FakeSerial, wait_event


def fsr(seq, t, values=None):
    return 'F,'+','.join(map(str, [seq,t]+(values if values is not None else [10]*8)+[0,0]))


def imu(seq, t, gyro=(10,-10,20)):
    return f'S,{seq},{t},{t+2},0,0,4098,'+','.join(map(str,gyro))+',1'


class HostTests(unittest.TestCase):
    def test_equal_estimated_times_with_advancing_reads_can_calibrate(self):
        proc = HostProcessor()
        proc.command('c')
        for seq in range(1, 850):
            read_ms = seq*10+2
            sample_ms = seq*10-(10 if seq%34 == 0 else 0)
            line = f'S,{seq},{sample_ms},{read_ms},0,0,4098,10,-10,20,1'
            proc.feed(line)
        self.assertEqual(proc.imu_state, 'READY')
        self.assertEqual(proc.bias, [2560,-2560,5120])

    def test_repeated_times_stalled_reads_and_backward_time_still_fail(self):
        for seq, sample_ms, read_ms in ((2,10,12),(2,20,60),(2,9,22),(3,20,22)):
            with self.subTest(seq=seq, sample_ms=sample_ms, read_ms=read_ms):
                proc = HostProcessor()
                proc.command('c')
                proc.feed('S,1,10,12,0,0,4098,10,-10,20,1')
                rows = proc.feed(f'S,{seq},{sample_ms},{read_ms},0,0,4098,10,-10,20,1')
                self.assertEqual(proc.imu_state, 'FAILED')
                self.assertTrue(any('reason=GAP' in row for row in rows))

    def test_calibration_failure_reason_is_available_to_ui(self):
        model = DataModel()
        model.feed('#K,state=FAILED,reason=GAP,source=host')
        self.assertEqual((model.imu_cal, model.imu_reason), ('FAILED','GAP'))
        model.feed('#K,state=SETTLE,reason=NONE,source=host')
        self.assertEqual(model.imu_reason, 'NONE')

    def test_all_eight_baselines_and_both_contacts(self):
        proc = HostProcessor()
        proc.command('f')
        for i in range(1,101):
            rows = proc.feed(fsr(i,i*10,list(range(10,18))))
        self.assertEqual(proc.fsr_state,'READY')
        self.assertEqual(proc.baseline,list(range(10,18)))
        for i in range(101,104):
            rows = proc.feed(fsr(i,i*10,[110]*8))
        self.assertEqual([f.contact for f in proc.feet],[True,True])
        for i in range(104,107): proc.feed(fsr(i,i*10,list(range(10,18))))
        self.assertEqual([f.contact for f in proc.feet],[False,False])
        for i in range(107,110): proc.feed(fsr(i,i*10,[110]*8))
        self.assertEqual([(f.cycle,f.stance,f.swing) for f in proc.feet],[(60,30,30)]*2)
        model = DataModel()
        self.assertTrue(model.feed(fsr(1,10)))
        self.assertTrue(model.feed(rows[-1]))
        self.assertEqual(model.counts['F'],1)  # HF must not duplicate raw sample counts
        self.assertEqual(model.series['fsr7'][-1][1],10)

    def test_gyro_bias_and_gap_failure(self):
        proc = HostProcessor()
        proc.command('c')
        for i,t in enumerate(range(0,8010,10),1):
            rows = proc.feed(imu(i,t))
        self.assertEqual(proc.imu_state,'READY')
        self.assertEqual(proc.bias,[2560,-2560,5120])
        self.assertTrue(any(',0,0,0,1,1' in line for line in rows if line.startswith('B,')))
        proc.command('c')
        proc.feed(imu(1000,10000))
        self.assertEqual(proc.imu_state,'FAILED')
        proc.command('f')
        proc.feed(fsr(1,10))
        proc.feed(fsr(3,30))
        self.assertEqual(proc.fsr_state,'FAILED')

    def test_motion_loaded_and_missing_stream_fail(self):
        proc = HostProcessor()
        proc.command('c')
        for i,t in enumerate(range(0,3020,10),1): proc.feed(imu(i,t,(100,0,0)))
        self.assertEqual(proc.imu_state,'FAILED')
        proc.command('f')
        for i in range(1,101): proc.feed(fsr(i,i*10,[120]*8))
        self.assertEqual(proc.fsr_state,'FAILED')
        proc.command('f')
        proc.rx_wall['F'] = time.monotonic()-2
        self.assertIn('NO_DATA',proc.tick()[0])
        self.assertEqual(proc.fsr_state,'FAILED')

    def test_gait_events_and_intervals(self):
        gait = ImuGait()
        rows = []
        for offset in (0,1000):
            for dt,ay,gz in ((0,0,1000),(10,0,-3000),(20,0,-4000),(30,0,-1000),(40,3000,0),(50,0,0)):
                rows += gait.update(offset+dt,ay,gz)
        self.assertEqual([r.split(',')[1] for r in rows if r.startswith('G,')],['TO','SP','HS']*2)
        self.assertIn('P,1040,1000,960,40',rows)

    def test_worker_saves_raw_and_derived_separately(self):
        with tempfile.TemporaryDirectory() as folder:
            worker = CaptureWorker('fake',250000)
            worker.receive_line('#C,app=merged,motor=1,processing=host,protocol=raw1')
            self.assertIsNotNone(worker.processor)
            worker.start_recording(folder,'walk_normal',0)
            worker.receive_line(fsr(1,10))
            worker.stop_recording()
            raw = (worker.record_path/'raw_serial.log').read_text()
            combined = (worker.record_path/'session.log').read_text()
            self.assertEqual(raw,fsr(1,10)+'\n')
            self.assertIn('HF,1,10,',combined)
            self.assertIn('source=host',combined)
            self.assertTrue(check_fsr([[int(x) for x in fsr(1,10).split(',')[1:]]]))
            worker.receive_line('#C,GaitSense_v0.6.1-dev')
            self.assertIsNone(worker.processor)

    def test_live_worker_routes_calibration_to_host(self):
        device = FakeSerial()
        worker = CaptureWorker('fake',250000,serial_factory=lambda *a,**kw:device)
        worker.start()
        try:
            wait_event(worker,'connected')
            device.rx.put(b'#C,app=merged,motor=1,processing=host,protocol=raw1\n')
            end = time.monotonic()+2
            while worker.processor is None and time.monotonic()<end: time.sleep(.005)
            self.assertIsNotNone(worker.processor)
            with tempfile.TemporaryDirectory() as folder:
                worker.submit('start',folder=folder,mode='walk_normal',duration=0)
                path = Path(wait_event(worker,'recording')['path'])
                worker.submit('send',command='f')
                end = time.monotonic()+2
                while worker.processor.fsr_state != 'COLLECT' and time.monotonic()<end: time.sleep(.005)
                for i in range(1,101): device.rx.put((fsr(i,i*10)+'\n').encode())
                end = time.monotonic()+2
                while worker.processor.fsr_state != 'READY' and time.monotonic()<end: time.sleep(.005)
                self.assertEqual(worker.processor.fsr_state,'READY')
                self.assertNotIn(b'f',device.sent)
                self.assertIn(b'm',device.sent)
                worker.submit('stop')
                wait_event(worker,'stopped')
                self.assertEqual((path/'raw_serial.log').read_text().count('F,'),100)
                self.assertEqual((path/'session.log').read_text().count('HF,'),100)
        finally:
            worker.submit('disconnect')
            worker.join(3)
            self.assertFalse(worker.is_alive())


if __name__ == '__main__':
    unittest.main()
