"""Host-side regression checks: python -m unittest discover -s tools -p test_capture.py."""
from pathlib import Path
import math
import queue
import tempfile
import time
import unittest

from capture_data import DataModel, MODES
from capture_io import CaptureWorker


def fsr_line(seq=1, t=10, valid=1):
    values = [seq,t]+list(range(100,108))+[valid,1,0]+[1200,700,500]*2+[0,0]
    return 'F,' + ','.join(map(str, values))


class FakeSerial:
    def __init__(self, *args, **kwargs):
        self.rx = queue.Queue()
        self.sent = []
        self.closed = False

    @property
    def in_waiting(self):
        return 0

    def read(self, count):
        try:
            return self.rx.get(timeout=.01)
        except queue.Empty:
            return b''

    def write(self, data):
        self.sent.append(data)

    def close(self):
        self.closed = True


def wait_event(worker, kind):
    end = time.monotonic()+3
    while time.monotonic()<end:
        event, payload = worker.events.get(timeout=3)
        if event == kind:
            return payload
    raise AssertionError('Missing event '+kind)


class CaptureTests(unittest.TestCase):
    def test_modes_save_separately_without_duplicate_logs(self):
        with tempfile.TemporaryDirectory() as folder:
            worker = CaptureWorker('fake',250000)
            for mode in MODES:
                worker.start_recording(folder, mode, 0)
                path = worker.record_path
                self.assertEqual(path.parent, Path(folder).resolve()/mode)
                worker.receive_line(fsr_line())
                worker.stop_recording()
                self.assertEqual({p.name for p in path.glob('*.log')}, {'session.log','raw_serial.log'})
            first = worker.record_path
            worker.start_recording(folder, MODES[-1], 0)
            worker.stop_recording()
            self.assertNotEqual(first, worker.record_path)
            self.assertTrue(first.exists())
            with self.assertRaises(ValueError):
                worker.start_recording(folder, '../escape', 0)

    def test_units_fsr_and_invalid_input(self):
        model=DataModel()
        model.feed('#C,ODR=104,A=8g,G=1000dps')
        self.assertTrue(model.feed('S,1,10,12,1000,0,0,1000,0,0,1'))
        self.assertAlmostEqual(model.series['ax'][-1][1],.244)
        self.assertEqual(model.series['gx'][-1][1],35)
        self.assertTrue(model.feed('B,1,10,35000,0,0,1,1'))
        self.assertEqual(model.series['bx'][-1][1],35)
        self.assertTrue(model.feed(fsr_line()))
        self.assertEqual(model.series['fsr7'][-1][1],107)
        self.assertEqual(model.series['cycle_L'][-1][1],1200)
        self.assertFalse(model.feed('F,bad'))
        self.assertEqual(model.counts['malformed'],1)

    def test_reset_and_history_limit(self):
        model=DataModel(capacity=2)
        for i in range(1,4): model.feed(fsr_line(i,i*10))
        self.assertEqual(len(model.series['fsr0']),2)
        model.feed(fsr_line(1,1))
        self.assertEqual(len(model.series['fsr0']),1)
        self.assertEqual(model.counts['seq_gaps'],0)

    def test_live_plot_uses_read_clock_through_fifo_timestamp_rewind(self):
        model = DataModel()
        model.feed('S,1,10000,10010,10,0,0,0,0,0,1')
        model.feed('S1,1,10005,10011,20,0,0,0,0,0,1')
        model.feed(fsr_line(1,10012))
        model.feed('S,2,9995,10020,30,0,0,0,0,0,1')
        model.feed('S1,2,10000,10021,40,0,0,0,0,0,1')
        for series in ('ax', 'imu1_ax'):
            timestamps = [stamp for stamp, _ in model.series[series]]
            self.assertEqual(len(timestamps), 2)
            self.assertEqual(timestamps, sorted(timestamps))
        self.assertEqual(len(model.series['fsr0']), 1)
        self.assertEqual(model.plot_time, 10.021)
        self.assertEqual(model.counts['seq_gaps'], 0)

    def test_live_plot_preserves_history_across_config_replay_and_pause(self):
        model = DataModel()
        model.feed('S,1,10000,10001,10,0,0,0,0,0,1')
        model.feed('#C,GaitSense_v0.6.1-dev,baud=250000')
        model.feed('S,2,10010,10011,20,0,0,0,0,0,1')
        self.assertEqual(len(model.series['ax']), 2)
        model.pause_preview()
        model.feed('#C,GaitSense_v0.6.1-dev,baud=250000')
        model.feed('S,203,12020,12021,30,0,0,0,0,0,1')
        points = list(model.series['ax'])
        self.assertEqual([point[0] for point in points], [10., 10.01, 12.02, 12.02])
        self.assertTrue(math.isnan(points[2][1]))

    def test_live_plot_unwraps_clock_and_sequence_without_global_reset(self):
        model = DataModel()
        model.feed('S,4294967295,4294967290,4294967292,10,0,0,0,0,0,1')
        model.feed('S1,7,4294967291,4294967293,20,0,0,0,0,0,1')
        model.feed('S,0,2,4,30,0,0,0,0,0,1')
        model.feed('S1,8,3,6,40,0,0,0,0,0,1')
        self.assertEqual(model.counts['seq_gaps'], 0)
        self.assertEqual([t for t, _ in model.series['ax']], [4294967.29, 4294967.298])
        self.assertEqual([t for t, _ in model.series['imu1_ax']], [4294967.291, 4294967.299])

    def test_preview_overflow_does_not_lose_saved_data(self):
        with tempfile.TemporaryDirectory() as folder:
            worker=CaptureWorker('fake',250000)
            worker.preview=queue.Queue(maxsize=1)
            worker.start_recording(folder,'walk_normal',0)
            for i in range(1,6): worker.receive_line(fsr_line(i,i*10))
            worker.stop_recording()
            text=(worker.record_path/'session.log').read_text()
            self.assertEqual(sum(line.startswith('F,') for line in text.splitlines()),5)
            self.assertEqual(worker.preview_dropped,4)

    def test_worker_start_stop_and_disconnect(self):
        device=FakeSerial()
        worker=CaptureWorker('fake',250000,serial_factory=lambda *a,**kw:device)
        worker.start()
        try:
            wait_event(worker,'connected')
            with tempfile.TemporaryDirectory() as folder:
                worker.submit('start',folder=folder,mode='walk_slow',duration=0)
                path=Path(wait_event(worker,'recording')['path'])
                device.rx.put((fsr_line()+'\n').encode())
                deadline=time.monotonic()+3
                while worker.preview.empty() and time.monotonic()<deadline: time.sleep(.01)
                self.assertFalse(worker.preview.empty())
                worker.submit('send',command='f')
                worker.submit('stop')
                wait_event(worker,'stopped')
                self.assertIn(fsr_line(),(path/'session.log').read_text())
                self.assertIn(b'f',device.sent)
                worker.submit('disconnect')
                wait_event(worker,'disconnected')
                self.assertTrue(device.closed)
                self.assertIn(b'm',device.sent)
        finally:
            worker.submit('disconnect')
            worker.join(3)
            self.assertFalse(worker.is_alive())

    def test_timed_recording_closes_files(self):
        worker=CaptureWorker('fake',250000,serial_factory=FakeSerial)
        worker.start()
        try:
            wait_event(worker,'connected')
            with tempfile.TemporaryDirectory() as folder:
                worker.submit('start',folder=folder,mode='static_pre',duration=.05)
                wait_event(worker,'recording')
                result=wait_event(worker,'stopped')
                self.assertEqual(result['reason'],'duration complete')
                self.assertIsNone(worker.session)
                self.assertIn(b'm', worker.ser.sent)
        finally:
            worker.submit('disconnect')
            worker.join(3)

    def test_recording_preserves_calibration_snapshot(self):
        with tempfile.TemporaryDirectory() as folder:
            worker = CaptureWorker('fake', 250000)
            worker.receive_line('#K,state=COLLECT,id=1')
            worker.receive_line('#K,state=READY,id=1')
            worker.receive_line('#K,BIAS,id=1,q8x=100,q8y=200,q8z=300')
            worker.receive_line('#FC,state=READY')
            worker.start_recording(folder, 'walk_normal', 0)
            worker.stop_recording()
            text = (worker.record_path/'session.log').read_text()
            self.assertIn('#K,state=READY,id=1', text)
            self.assertIn('#K,BIAS,id=1', text)
            self.assertIn('#FC,state=READY', text)
            self.assertNotIn('#K,state=COLLECT', text)


if __name__ == '__main__':
    unittest.main()
