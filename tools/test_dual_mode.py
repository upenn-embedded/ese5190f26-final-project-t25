import json
from pathlib import Path
import tempfile
import time
import unittest
from capture_data import DataModel
from capture_io import CaptureWorker
from companion_processing import CompanionProcessor
from test_capture import FakeSerial, fsr_line, wait_event

CONFIG='#C,app=MVPdemo,motor=1,processing=hybrid,protocol=gait2,mode=pc,fsr_count=8'
BIAS='#K,BIAS,id=1,q8x=2560,q8y=-2560,q8z=5120'
BASE='#FC,BASELINE,'+','.join(f'adc{i}=10' for i in range(8))


class DualModeTests(unittest.TestCase):
    def test_companion_restores_offline_calibration_and_separates_results(self):
        proc=CompanionProcessor()
        for line in ('#K,state=READY,id=1',BIAS,'#FC,state=READY',BASE): proc.feed(line)
        rows=proc.feed('S,1,10,12,0,0,4098,10,-10,20,1')
        self.assertIn('HB,1,10,0,0,0,1,1',rows)
        self.assertFalse(any(row.startswith('B,') for row in rows))
        rows=proc.feed(fsr_line())
        self.assertEqual(rows[0].split(',')[11],'1')
        self.assertTrue(rows[0].startswith('HF,'))
        proc.feed('#K,state=SETTLE,id=2')
        self.assertEqual(proc.feed('S,2,20,22,0,0,4098,10,-10,20,1'),[])
        proc.feed('#FC,state=COLLECT')
        self.assertEqual(proc.feed(fsr_line(2,20))[0].split(',')[11],'0')

    def test_host_and_device_curves_do_not_overwrite_each_other(self):
        model=DataModel(); model.feed(CONFIG)
        self.assertEqual(model.app, "MVPdemo")
        lines=['B,1,10,35000,0,0,1,1','HB,1,10,70000,0,0,1,1',
               'P,10,1000,600,400','HP,10,1100,700,400',fsr_line(),
               fsr_line().replace('F,','HF,',1).replace('1200,700,500','1300,800,500')]
        for line in lines: self.assertTrue(model.feed(line),line)
        self.assertEqual(model.counts['F'],1)
        self.assertEqual(model.series['bx'][-1][1],35)
        self.assertEqual(model.series['pc_bx'][-1][1],70)
        self.assertEqual(model.series['imu_cycle'][-1][1],1000)
        self.assertEqual(model.series['pc_imu_cycle'][-1][1],1100)
        self.assertEqual(model.series['cycle_L'][-1][1],1200)
        self.assertEqual(model.series['pc_cycle_L'][-1][1],1300)

    def test_hybrid_recording_raw_versus_derived(self):
        worker=CaptureWorker('fake',250000)
        for line in (CONFIG,'#K,state=READY,id=1',BIAS,'#FC,state=READY',BASE): worker.receive_line(line)
        self.assertIsNone(worker.processor); self.assertIsNotNone(worker.companion)
        with tempfile.TemporaryDirectory() as folder:
            worker.start_recording(folder,'walk_normal',0)
            worker.receive_line('S,1,10,12,0,0,4098,10,-10,20,1')
            worker.receive_line(fsr_line())
            worker.stop_recording()
            raw=(worker.record_path/'raw_serial.log').read_text()
            combined=(worker.record_path/'session.log').read_text()
            self.assertNotIn('HB,',raw); self.assertNotIn('HF,',raw)
            self.assertIn('HB,',combined); self.assertIn('HF,',combined)
            self.assertEqual(json.loads((worker.record_path/'metadata.json').read_text())['processing'],'hybrid')

    def test_heartbeat_offline_selection_and_reentry(self):
        worker=CaptureWorker('fake',250000); worker.ser=FakeSerial()
        worker.request_mode(True); self.assertEqual(worker.ser.sent[-1],b'p')
        worker.receive_line(CONFIG)
        worker.service_link(worker.last_link_tx+.6)
        self.assertEqual(worker.ser.sent[-1],b'h')
        worker.request_mode(False); count=len(worker.ser.sent)
        worker.service_link(time.monotonic()+20)
        self.assertEqual(len(worker.ser.sent),count)
        self.assertEqual(worker.ser.sent[-1],b'l'); self.assertIsNone(worker.companion)
        worker.request_mode(True); worker.receive_line(CONFIG)
        self.assertIsNotNone(worker.companion)
        worker.last_receive=time.monotonic()-3
        worker.service_link(time.monotonic())
        self.assertEqual(worker.mode_state,'offline')
        self.assertFalse(worker.pc_requested)

    def test_live_worker_disconnect_requests_offline(self):
        device=FakeSerial(); worker=CaptureWorker('fake',250000,serial_factory=lambda *a,**k:device)
        worker.start()
        try:
            wait_event(worker,'connected')
            self.assertIn(b'p',device.sent)
            device.rx.put((CONFIG+'\n').encode())
            wait_event(worker,'status')
            worker.submit('mode',pc=False)
            deadline=time.monotonic()+2
            while b'l' not in device.sent and time.monotonic()<deadline: time.sleep(.005)
            self.assertIn(b'l',device.sent)
        finally:
            worker.submit('disconnect'); worker.join(3)
        self.assertIn(b'ml',device.sent); self.assertTrue(device.closed)
