"""Render the MVP hardware, main-loop and data-flow figures (requires Pillow).

Run from any directory: python tools/render_mvp_diagrams.py
The hardware connections are also documented in mvp/assets/block_diagram.dot.
"""
from pathlib import Path
from math import atan2, cos, sin, pi

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "mvp" / "assets"
INK = "#343431"
LINE = "#5f5e5a"
BLUE = "#e6f0fb"
GREEN = "#e9f5ee"
ORANGE = "#fdf1e3"
PURPLE = "#efeaf8"
RED = "#fbeaea"
GRAY = "#f4f3ee"


def font(size, bold=False):
    names = (["C:/Windows/Fonts/arialbd.ttf", "DejaVuSans-Bold.ttf"] if bold else
             ["C:/Windows/Fonts/arial.ttf", "DejaVuSans.ttf"])
    for name in names:
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    raise RuntimeError("Install Arial or DejaVu Sans to render these diagrams")


class Diagram:
    def __init__(self, width, height, title, subtitle):
        self.image = Image.new("RGB", (width, height), "white")
        self.draw = ImageDraw.Draw(self.image)
        self.text((width / 2, 42), title, 38, bold=True)
        self.text((width / 2, 94), subtitle, 25)

    def text(self, xy, text, size=27, bold=False, fill=INK):
        self.draw.multiline_text(xy, text, font=font(size, bold), fill=fill,
                                 anchor="mm", align="center", spacing=9)

    def line(self, points, dashed=False, width=3, fill=LINE):
        if not dashed:
            self.draw.line(points, fill=fill, width=width)
            return
        for (x1, y1), (x2, y2) in zip(points, points[1:]):
            distance = ((x2 - x1) ** 2 + (y2 - y1) ** 2) ** 0.5
            for offset in range(0, int(distance), 19):
                start = offset / distance
                end = min(offset + 11, distance) / distance
                self.draw.line([(x1 + (x2-x1)*start, y1 + (y2-y1)*start),
                                (x1 + (x2-x1)*end, y1 + (y2-y1)*end)], fill=fill, width=width)

    def arrow(self, points, dashed=False):
        self.line(points, dashed=dashed)
        x, y = points[-1]
        px, py = points[-2]
        angle = atan2(y-py, x-px)
        self.draw.polygon([(x, y), (x-15*cos(angle-pi/7), y-15*sin(angle-pi/7)),
                           (x-15*cos(angle+pi/7), y-15*sin(angle+pi/7))], fill=LINE)

    def box(self, bounds, title, body="", color="white", dashed=False, size=27):
        x1, y1, x2, y2 = bounds
        if dashed:
            self.draw.rectangle(bounds, fill=color)
            self.line([(x1,y1),(x2,y1),(x2,y2),(x1,y2),(x1,y1)], dashed=True)
        else:
            self.draw.rounded_rectangle(bounds, radius=15, fill=color, outline=LINE, width=3)
        cy = (y1 + y2) / 2
        body_lines = len(body.splitlines()) if body else 0
        total = size + body_lines * (size + 9)
        title_y = cy - total / 2 + size / 2
        self.text(((x1+x2)/2, title_y), title, size, bold=True)
        if body:
            self.text(((x1+x2)/2, title_y + (body_lines+1)*(size+9)/2), body, size)

    def save(self, name):
        OUT.mkdir(parents=True, exist_ok=True)
        self.image.save(OUT / name)
        print(OUT / name)


def hardware():
    d = Diagram(2200, 1620, "GaitSense MVP hardware",
                "Solid blocks: working in the MVP     |     Dashed blocks: planned")
    d.draw.rounded_rectangle((700,155,1450,1510), radius=25, fill=GRAY, outline=LINE, width=3)
    d.text((1075,195), "ATmega328PB Xplained Mini · 16 MHz", 29, bold=True)
    d.box((70,245,560,390), "Left insole · 4 FSRs", "GHF-10 + 68 kΩ dividers\n100 nF at each ADC node", BLUE)
    d.box((70,440,560,550), "Right insole · planned", "4 FSRs + dividers", dashed=True)
    d.box((790,265,1370,390), "ADC0–ADC7", "10-bit · AVcc reference", BLUE)
    d.arrow([(560,305),(790,305)])
    d.text((673,276), "ADC0–3", 23)
    d.arrow([(560,495),(650,495),(650,365),(790,365)], dashed=True)
    d.text((668,525), "ADC4–7", 23)
    d.box((790,440,1370,565), "SPI0", "PB3 MOSI · PB5 SCK · PB2 CS\nPB0 DC · PB1 RST", ORANGE)
    d.box((1660,440,2130,565), "ST7735R TFT · 1.8 inch", "160 × 128 · six pages\nPD6 backlight", ORANGE)
    d.arrow([(1370,475),(1660,475)])
    d.box((1660,625,2130,735), "SPI Flash", "Not started", dashed=True)
    d.arrow([(1370,535),(1510,535),(1510,680),(1660,680)], dashed=True)
    d.box((70,625,560,770), "LSM6DSO IMU", "Above left ankle\nAccel + gyro · 104 Hz", GREEN)
    d.box((790,625,1370,770), "TWI1 · 100 kHz", "PE0 SDA · PE1 SCL\nIMU address 0x6B", GREEN)
    d.arrow([(560,695),(790,695)])
    d.box((70,830,560,955), "Buttons A / B", "Active low · internal pull-ups\nA also on-board PB7", ORANGE)
    d.box((790,830,1370,955), "GPIO controls", "PD2: A · PD5: B\nPage / mode / calibration / cues", ORANGE)
    d.arrow([(560,890),(790,890)])
    d.box((790,1010,1370,1135), "USART0 · 250000 baud", "PD0 RX · PD1 TX\nPC mode enables output", PURPLE)
    d.box((1660,1010,2130,1135), "PC dashboard", "Additional analysis\nLive plots · labeled logs", PURPLE)
    d.arrow([(1370,1070),(1660,1070)])
    d.text((1515,1040), "USB bridge", 23)
    d.box((750,1200,1045,1345), "Timer1 · 1 ms", "Shared timebase\nCue scheduler", ORANGE, size=25)
    d.box((1120,1200,1410,1345), "Timer2 PWM", "PD3 / OC2B\n976.56 Hz carrier", ORANGE, size=25)
    d.arrow([(1045,1270),(1120,1270)])
    d.box((1660,1190,2130,1395), "ERM motor + IRLB3813", "150 ms cues · 60–180/min\n3.0–3.3 V motor supply\nCommon ground with MCU", ORANGE)
    d.arrow([(1410,1270),(1660,1270)])
    d.text((1535,1235), "J201-4", 23)
    d.box((70,1395,560,1505), "USB 5 V power", "Wearable supply planned", RED)
    d.box((790,1395,1370,1505), "5 V / AVcc rail", "MCU and FSR dividers", RED)
    d.arrow([(560,1450),(790,1450)])
    d.text((1100,1570), "One board runs acquisition, calibration, gait calculations, LCD updates and vibration cues.", 27)
    d.save("block_diagram_mvp.png")


def main_loop():
    d = Diagram(2200, 800, "MVPdemo scheduling",
                "Cooperative foreground loop + independent interrupt-driven motor timing")
    for bounds, title, body in [
        ((80,165,470,295), "Timer1 interrupt", "Every 1 ms"),
        ((610,165,1000,295), "Shared timebase", "Advance t_ms"),
        ((1140,165,1530,295), "motor_cue_tick()", "Cue spacing + 150 ms pulse"),
        ((1670,165,2120,295), "Timer2 → PD3", "Hardware PWM / output OFF")]:
        d.box(bounds, title, body, ORANGE, size=26)
    for x1,x2 in [(470,610),(1000,1140),(1530,1670)]:
        d.arrow([(x1,230),(x2,230)])
    d.text((1100,348), "The motor pulse ends in the interrupt while sensor I/O and display work continue.", 26)
    items = [
        ("Commands", "Serial + buttons\nCalibration interlock", ORANGE),
        ("Runtime mode", "Standalone / PC\nHeartbeat timeout", PURPLE),
        ("FSR update", "8 ADC channels\nEvery 10 ms", BLUE),
        ("IMU update", "FIFO + calibration\nGait detection", GREEN),
        ("Calibration / log", "Service deadlines\nOutput in PC mode", PURPLE),
        ("UI service", "One character or\n≤ 640 pixels", ORANGE)]
    for i,(title,body,color) in enumerate(items):
        x = 55 + 355*i
        d.box((x,425,x+315,590),title,body,color,size=25)
        if i < 5:
            d.arrow([(x+315,507),(x+355,507)])
    d.arrow([(2145,507),(2170,507),(2170,650),(30,650),(30,507),(55,507)])
    d.text((1100,690), "Repeat continuously · full UART queues drop output records without gating sensor processing", 27)
    d.text((1100,747), "Standalone: all board calculations, LCD and cues continue; UART transmission is disabled.", 27)
    d.save("fw_main_loop.png")


def data_flow():
    d = Diagram(2200, 1130, "MVPdemo data and control paths",
                "Board calculations continue in both Standalone and PC modes")
    rows = [
        (215, GREEN, "IMU samples and gait results", [
            ("LSM6DSO FIFO", "Gyro + accel\n104 Hz nominal"),
            ("imu_service", "Pair FIFO words\nTimestamp frames"),
            ("Calibration + gait", "Readiness / bias\ngz + ay event rules"),
            ("MCU results", "Events + cycles\nPhase + statistics"),
            ("LCD / PC", "Live · Stats · Sensor\nPC records: S / B / G / P")]),
        (515, BLUE, "Force samples and contact results", [
            ("FSR dividers", "4 left sensors\n4 right inputs reserved"),
            ("ADC driver", "8 channels / 10 ms\n10-bit raw counts"),
            ("fsr.c", "Zeroing + baseline\nContact detection"),
            ("MCU results", "Per-foot cycle\nStance + swing"),
            ("LCD / PC", "FSR page\nPC records: F")]),
        (815, ORANGE, "Vibration commands and timed output", [
            ("Pacing / PC", "Rate · start / stop\nPC also adjusts duty"),
            ("Application control", "Calibration stops cues\nStart / rate / duty lock"),
            ("motor_cue.c", "Period + duty + state\nTimer1: 1 ms tick"),
            ("Timer2 / PD3", "150 ms cue window\n976.56 Hz PWM carrier"),
            ("ERM motor", "IRLB3813 driver\nOne cue per target step")])]
    for y,color,label,items in rows:
        d.text((1100,y-52),label,29,bold=True)
        for i,(title,body) in enumerate(items):
            x = 50 + 430*i
            d.box((x,y,x+380,y+165),title,body,color,size=25)
            if i < 4:
                d.arrow([(x+380,y+82),(x+430,y+82)])
    d.text((1100,1045), "Motor state also feeds the Pacing page and PC #M records. Calibration never restarts the motor automatically.", 26)
    d.text((1100,1090), "PC mode adds serial capture and the existing computer analysis; Standalone transmits no UART records.", 26)
    d.save("fw_data_flow.png")


if __name__ == "__main__":
    hardware()
    main_loop()
    data_flow()
