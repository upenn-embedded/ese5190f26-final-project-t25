import json
import io
from contextlib import redirect_stdout
from pathlib import Path
import tempfile
import unittest
from capture_data import DataModel
from capture_io import CaptureWorker
from check_capture import check
from test_capture import FakeSerial, fsr_line, wait_event

CONFIG = '#C,app=merged,motor=1,processing=firmware,protocol=gait1,fsr_count=8'


class FirmwareCaptureTests(unittest.TestCase):
    def test_recordings_with_identical_wall_clock_get_distinct_folders(self):
        from datetime import datetime, timezone
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as folder, patch('capture_io.datetime') as clock:
            clock.now.return_value=datetime(2026,11,24,12,0,tzinfo=timezone.utc)
            worker=CaptureWorker('fake',250000)
            paths=[]
            for _ in range(3):
                worker.start_recording(folder,'free',0)
                paths.append(worker.record_path)
                worker.receive_line(fsr_line())
                worker.stop_recording()
            self.assertEqual(len(set(paths)),3)
            for path in paths:
                self.assertEqual((path/'raw_serial.log').read_text(),fsr_line()+'\n')

    def test_checker_flags_event_or_status_enqueue_losses(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'walk.log'
            path.write_text('#D,t_ms=0,imu_dropped=0,tx_dropped=0\n'
                            'S,1,10,12,0,0,4098,10,-10,20,1\n'
                            'S,2,20,22,0,0,4098,10,-10,20,1\n'
                            '#D,t_ms=1000,imu_dropped=0,tx_dropped=2\n')
            with redirect_stdout(io.StringIO()): result=check(path)
            self.assertFalse(result['ok'])
            self.assertEqual(result['tx_rejected'],2)

    def test_mode_switch_disables_host_and_records_mcu_results_once(self):
        worker = CaptureWorker('fake',250000)
        worker.receive_line('#C,app=merged,motor=1,processing=host,protocol=raw1')
        self.assertIsNotNone(worker.processor)
        worker.receive_line(CONFIG)
        self.assertIsNone(worker.processor)
        with tempfile.TemporaryDirectory() as folder:
            worker.start_recording(folder,'walk_normal',0)
            lines = [fsr_line(), 'S,1,10,12,0,0,4098,10,-10,20,1',
                     'B,1,10,0,0,0,1,1', 'G,HS,10,3000,20', 'P,1010,1000,600,400']
            for line in lines: worker.receive_line(line)
            worker.stop_recording()
            raw = (worker.record_path/'raw_serial.log').read_text()
            combined = (worker.record_path/'session.log').read_text()
            self.assertEqual(raw, '\n'.join(lines)+'\n')
            self.assertNotIn('HF,', combined)
            self.assertNotIn('source=host', combined)
            for line in lines: self.assertEqual(combined.count(line+'\n'),1)
            self.assertEqual(json.loads((worker.record_path/'metadata.json').read_text())['processing'],'firmware')

    def test_device_commands_and_dropped_diagnostics(self):
        device=FakeSerial()
        worker=CaptureWorker('fake',250000,serial_factory=lambda *a,**kw:device)
        worker.start()
        try:
            wait_event(worker,'connected')
            device.rx.put((CONFIG+'\n').encode())
            wait_event(worker,'status')
            with tempfile.TemporaryDirectory() as folder:
                worker.submit('start',folder=folder,mode='cal',duration=0)
                wait_event(worker,'recording')
                for cmd in ('c','f','x'): worker.submit('send',command=cmd)
                worker.submit('stop'); wait_event(worker,'stopped')
                for cmd in (b'c',b'f',b'x'): self.assertIn(cmd,device.sent)
        finally:
            worker.submit('disconnect'); worker.join(3)
        model=DataModel()
        self.assertTrue(model.feed('#D,t_ms=1000,imu_dropped=3,tx_dropped=5'))
        self.assertEqual((model.imu_dropped,model.tx_dropped),(3,5))
        self.assertTrue(model.feed('#D,t_ms=2000,imu_dropped=4'))
        self.assertEqual(model.tx_dropped,0)
