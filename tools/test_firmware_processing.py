"""Execute real firmware code with native hardware mocks; requires GCC via CC/PATH."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class FirmwareTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = os.environ.get('CC') or shutil.which('gcc')
        if not cc and Path('C:/msys64/ucrt64/bin/gcc.exe').exists():
            cc = 'C:/msys64/ucrt64/bin/gcc.exe'
        if not cc:
            raise unittest.SkipTest('GCC unavailable; set CC to a native GCC executable')
        cls.cc = cc
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        root = Path(__file__).resolve().parents[1]
        cls.binary = Path(cls.folder.name) / ('firmware_tests.exe' if os.name == 'nt' else 'firmware_tests')
        sources = ['tools/firmware_regression.c', 'firmware/src/drivers/uart_log.c',
                   'firmware/src/fsr.c', 'firmware/src/imu/calibration.c', 'firmware/src/imu/gait_detect.c',
                   'firmware/src/runtime_mode.c', 'firmware/src/display/ui.c', 'firmware/src/motor_cue.c']
        cls.env = dict(os.environ, PATH=str(Path(cc).resolve().parent)+os.pathsep+os.environ.get('PATH',''))
        cls.compile_command = [cc, '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-DF_CPU=16000000UL', '-DFSR_COUNT=8', '-DIMU_TWI_BUS=1',
                        '-DFSR_SWAP_LEFT_HEEL_TOE=1', '-DGAITSENSE_DUAL_MODE=1', '-I'+str(root/'tools/firmware_test_stubs'),
                        '-I'+str(root/'firmware/include'), *[str(root/s) for s in sources]]
        result = subprocess.run([*cls.compile_command, '-o', str(cls.binary)],
                                env=cls.env, capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError('Native compile failed:\n'+result.stdout+result.stderr)

    def run_case(self, name, binary=None):
        args = [str(binary or self.binary)]
        if name is not None:
            args.append(name)
        result = subprocess.run(args, env=self.env,
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
        self.assertIn('PASS', result.stdout)

    def test_decimal_boundaries_and_enqueue_failures(self): self.run_case('format')
    def test_uart_receive_interrupt_keeps_commands_while_tx_is_off(self): self.run_case('uart_rx')
    def test_fsr_mapping_calibration_cycles_and_gaps(self): self.run_case('fsr')
    def test_gyro_calibration_continuity_and_stall(self): self.run_case('calibration')
    def test_gait_cycles_resets_and_timestamp_rollover(self): self.run_case('gait')
    def test_motor_calibration_interlock(self): self.run_case('commands')
    def test_offline_loop_keeps_lcd_and_algorithms_without_uart(self): self.run_case('offline')
    def test_modes_heartbeat_timeout_and_lcd_switch(self): self.run_case('modes')
    def test_mvp_demo_loop_keeps_sampling_during_uart_congestion(self): self.run_case('congestion')
    def test_motor_pacing_period_pulse_stop_and_legacy_commands(self): self.run_case('pacing_timer')
    def test_lcd_pacing_controls_offline_and_calibration_interlock(self): self.run_case('pacing_ui')

    def test_timer_interrupt_debounces_buttons_and_queues_both_events(self):
        root = Path(__file__).resolve().parents[1]
        binary = self.binary.with_stem('button_timer_tests')
        result = subprocess.run([
            self.cc, '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-DGAITSENSE_DUAL_MODE=1',
            '-I' + str(root / 'tools/firmware_test_stubs'), '-I' + str(root / 'firmware/include'),
            str(root / 'tools/button_timer_regression.c'),
            str(root / 'firmware/src/drivers/timebase.c'),
            str(root / 'firmware/src/display/buttons.c'), '-o', str(binary),
        ], env=self.env, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.run_case(None, binary)

    def test_lcd_calibrates_both_imus_on_mcu_without_pc(self):
        binary = self.binary.with_stem('dual_imu_tests')
        result = subprocess.run([*self.compile_command, '-DIMU_PCA9546A=1', '-DFSR_PERIOD_MS=5U',
                                 '-o', str(binary)],
                                env=self.env, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.run_case('dual_imu', binary)
        self.run_case('fsr', binary)
        self.run_case('congestion', binary)

    def test_mux_channels_keep_fifo_state_and_recover_independently(self):
        root = Path(__file__).resolve().parents[1]
        binary = Path(self.folder.name) / ('imu_mux_tests.exe' if os.name == 'nt' else 'imu_mux_tests')
        result = subprocess.run([
            self.cc, '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror',
            '-DIMU_PCA9546A=1', '-I' + str(root / 'tools/firmware_test_stubs'),
            '-I' + str(root / 'firmware/include'),
            str(root / 'tools/imu_mux_regression.c'),
            str(root / 'firmware/src/imu/imu_service.c'),
            str(root / 'firmware/src/drivers/lsm6dso.c'), '-o', str(binary),
        ], env=self.env, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        result = subprocess.run([str(binary)], env=self.env, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('PASS', result.stdout)
