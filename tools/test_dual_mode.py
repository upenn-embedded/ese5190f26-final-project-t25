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
    def test_mux_preview_keeps_streams_and_status_separate(self):
        model = DataModel()
        model.feed('S,1,100,102,1000,0,0,1000,0,0,1', received_at=10)
        self.assertEqual(model.imu_status('S1', 10), 'No stream reported')
        model.feed('#C,imu_mux=0x70,imu_channels=0:1,imu1_cal_cmd=v')
        self.assertTrue(model.imu1_cal_supported)
        self.assertEqual(model.imu_status('S1', 10), 'Waiting for data')
        model.feed('S1,1,104,106,-1000,0,0,-1000,0,0,1', received_at=10.1)
        self.assertAlmostEqual(model.series['ax'][-1][1], .244)
        self.assertAlmostEqual(model.series['imu1_ax'][-1][1], -.244)
        self.assertEqual(model.imu_status('S1', 10.2), 'Receiving')
        model.feed('#E1,ADDR_NACK')
        model.feed('S1,2,110,112,,,,,,,0', received_at=10.2)
        self.assertEqual(model.imu_status('S', 10.2), 'Receiving')
        self.assertEqual(model.imu_status('S1', 10.2), 'Error (ADDR_NACK)')
        model.feed('S1,3,108,113,0,0,0,0,0,0,1', received_at=10.4)
        self.assertEqual(len(model.series['ax']), 1)
        self.assertEqual(len(model.series['imu1_ax']), 3)
        self.assertEqual(model.imu_status('S1', 10.5), 'Receiving')
        self.assertEqual(model.imu_status('S1', 11.5), 'No recent data')
        model.clear()
        self.assertEqual(model.imu_status('S1', 11.5), 'Waiting for data')

    def test_mcu_bias_snapshots_and_gait_curves_are_independent(self):
        model, pc = DataModel(), CompanionProcessor()
        for line in ('#K,state=READY,id=1', BIAS,
                     '#K1,state=READY,id=2', '#K1,BIAS,id=2,q8x=10240,q8y=0,q8z=0'):
            model.feed(line)
            pc.feed(line)
        self.assertEqual((model.imu_cal, model.imu1_cal), ('READY', 'READY'))
        self.assertIn('HB,1,100,0,0,0,1,1', pc.feed('S,1,100,102,0,0,4096,10,-10,20,1'))
        self.assertIn('HB1,1,101,0,0,0,1,2', pc.feed('S1,1,101,103,0,0,4096,40,0,0,1'))
        for line in ('B,1,10,350,0,0,1,1', 'B1,1,11,1400,0,0,1,2',
                     'P,20,900,500,400', 'P1,21,1000,600,400', 'HP1,21,1100,600,500'):
            self.assertTrue(model.feed(line), line)
        self.assertEqual(model.series['bx'][-1][1], .35)
        self.assertEqual(model.series['imu1_bx'][-1][1], 1.4)
        self.assertEqual(model.series['imu_cycle'][-1][1], 900)
        self.assertEqual(model.series['imu1_cycle'][-1][1], 1000)
        self.assertEqual(model.series['pc_imu1_cycle'][-1][1], 1100)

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
            secondary = 'S1,1,10,13,1,2,4096,4,5,6,1'
            worker.receive_line(secondary)
            worker.receive_line(fsr_line())
            worker.stop_recording()
            raw=(worker.record_path/'raw_serial.log').read_text()
            combined=(worker.record_path/'session.log').read_text()
            self.assertNotIn('HB,',raw); self.assertNotIn('HF,',raw)
            self.assertIn('HB,',combined); self.assertIn('HF,',combined)
            self.assertIn(secondary, raw)
            self.assertIn(secondary, combined)
            self.assertEqual(sum(row.startswith('HB,') for row in combined.splitlines()), 1)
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
