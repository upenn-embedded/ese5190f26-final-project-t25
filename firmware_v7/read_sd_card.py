#!/usr/bin/env python3
"""把 GaitSense V7 录在 SD 卡上的数据读出来，存成 CSV。

卡上没有文件系统（固件直接按扇区写），所以在资源管理器里看不到文件，
Windows 还会提示“需要格式化”——点取消，不要格式化，然后运行这个脚本。

用法
  1. 自动找卡（要用“以管理员身份运行”的终端，因为要直接读磁盘）：
         python read_sd_card.py
  2. 指定是哪块磁盘（磁盘号在“磁盘管理”里看）：
         python read_sd_card.py --drive 2
  3. 读一个已经从卡上导出的镜像文件（不需要管理员权限）：
         python read_sd_card.py card.img
  加 -o 文件名.csv 可以指定输出文件；不加的话存成 gaitsense_第N次_日期时间.csv。
  加 --list 只列出找到的卡，不读数据。

这个脚本对磁盘只读不写：所有设备都用只读方式打开，没有任何写入的代码。

卡上的格式（和固件的 recorder.h 一致，多字节的数都是低字节在前）
  扇区 0：卡头
     0-7   "GAITSENS"
     8     格式版本（现在是 1）      9  每条记录的字节数（32）
     10    第几次录制               11  采样周期，毫秒
     12    标志：bit0 压力零点有效，bit1 有两个 IMU
     16-31 8 路压力的零点（记零点时的 ADC 读数）
     32-35 开始录制时的时间，毫秒
     36-39 左、右 IMU 的 gz 零偏，单位 0.01 dps
  扇区 1 起：数据，每扇区 16 条，每条 32 字节
     0-3 时间 ms | 4-19 八路压力原始读数 | 20-27 左 gz、左 ay、右 gz、右 ay
     28 标志位 | 29 累计丢失的记录数 | 30 第几次录制 | 31 固定 0xA5
  数据到哪里结束：遇到第一条“第 31 字节不是 0xA5，或第 30 字节不是这一次录制的编号”的记录为止。
"""
import argparse
import csv
import datetime
import struct
import sys

SECTOR = 512
MAGIC = b"GAITSENS"
RECORD_SIZE = 32
MARKER = 0xA5
RECORD = struct.Struct("<I8H4h4B")          # 时间, 8 路压力, 4 个 IMU 量, 标志 / 丢失数 / 录制编号 / 标记
GZ_DPS_PER_LSB = 0.035                      # 陀螺 ±1000 dps 量程
AY_G_PER_LSB = 0.000244                     # 加速度 ±8 g 量程
SENSORS = ["L_heel", "L_med", "L_lat", "L_toe", "R_heel", "R_med", "R_lat", "R_toe"]
MAX_SCAN_DRIVES = 16


def conductance(raw):
    """和固件 fsr.c 一样的换算：读数 -> 与力成正比的相对值。928 以上记为 9993（超出可用范围）。"""
    if raw >= 928:
        return 9993.0
    return raw * 1023.0 / (1023.0 - raw)


class Header:
    def __init__(self, sector):
        self.valid = len(sector) >= SECTOR and sector[:8] == MAGIC
        if not self.valid:
            return
        self.version = sector[8]
        self.record_size = sector[9]
        self.session = sector[10]
        self.period_ms = sector[11]
        flags = sector[12]
        self.baseline_valid = bool(flags & 1)
        self.two_imus = bool(flags & 2)
        self.baselines = list(struct.unpack_from("<8H", sector, 16))
        self.start_ms = struct.unpack_from("<I", sector, 32)[0]
        self.gyro_bias_dps = [v / 100.0 for v in struct.unpack_from("<2h", sector, 36)]


def open_device(path):
    """只读方式打开。buffering=0：对磁盘设备必须整扇区地读。"""
    return open(path, "rb", buffering=0)


def read_sector(device, index):
    device.seek(index * SECTOR)
    data = device.read(SECTOR)
    return data if data else b""


def find_cards():
    """在 Windows 上逐个试 \\\\.\\PhysicalDriveN，返回 (路径, 卡头) 列表，以及有没有遇到权限不足。"""
    found, denied = [], False
    for n in range(MAX_SCAN_DRIVES):
        path = r"\\.\PhysicalDrive%d" % n
        try:
            with open_device(path) as device:
                header = Header(read_sector(device, 0))
        except PermissionError:
            denied = True
            continue
        except OSError:
            continue
        if header.valid:
            found.append((path, header))
    return found, denied


def read_records(device, header):
    """逐个扇区读，直到遇到不属于这次录制的记录。返回记录列表。"""
    records = []
    sector_index = 1
    while True:
        try:
            data = read_sector(device, sector_index)
        except OSError:
            break
        if len(data) < SECTOR:
            break
        done = False
        for offset in range(0, SECTOR, RECORD_SIZE):
            fields = RECORD.unpack_from(data, offset)
            if fields[16] != MARKER or fields[15] != header.session:
                done = True
                break
            records.append(fields)
        if done:
            break
        sector_index += 1
    return records


def write_csv(path, header, records):
    columns = ["t_ms", "t_s"] + [s + "_raw" for s in SENSORS]
    if header.baseline_valid:
        columns += [s + "_load" for s in SENSORS]
    columns += ["L_gz_dps", "L_ay_g", "R_gz_dps", "R_ay_g",
                "L_contact", "R_contact", "L_swing", "R_swing", "fsr_zeroed", "L_imu_new", "R_imu_new", "lost"]
    base = [conductance(b) for b in header.baselines]
    t0 = records[0][0] if records else 0
    with open(path, "w", newline="") as f:
        out = csv.writer(f)
        out.writerow(columns)
        for r in records:
            t_ms, raw, imu, flags, lost = r[0], r[1:9], r[9:13], r[13], r[14]
            row = [t_ms, "%.3f" % ((t_ms - t0) / 1000.0)] + list(raw)
            if header.baseline_valid:
                row += ["%.0f" % max(0.0, conductance(raw[i]) - base[i]) for i in range(8)]
            row += ["%.2f" % (imu[0] * GZ_DPS_PER_LSB), "%.3f" % (imu[1] * AY_G_PER_LSB),
                    "%.2f" % (imu[2] * GZ_DPS_PER_LSB), "%.3f" % (imu[3] * AY_G_PER_LSB)]
            row += [flags & 1, (flags >> 1) & 1, (flags >> 2) & 1, (flags >> 3) & 1,
                    (flags >> 4) & 1, (flags >> 5) & 1, (flags >> 6) & 1, lost]
            out.writerow(row)


def describe(header, records):
    print("  第 %d 次录制，格式版本 %d，采样周期 %d ms，%s" % (
        header.session, header.version, header.period_ms, "两个 IMU" if header.two_imus else "一个 IMU"))
    if header.baseline_valid:
        print("  压力零点: " + ", ".join("%s=%d" % (s, b) for s, b in zip(SENSORS, header.baselines)))
    else:
        print("  开始录制时压力还没有记零点：CSV 里只有原始读数，没有 _load 列")
    print("  陀螺 gz 零偏: 左 %.2f dps, 右 %.2f dps" % tuple(header.gyro_bias_dps))
    if records is None:  # 只看卡头
        return
    if not records:
        print("  没有数据记录（可能刚开始录就断电了）")
        return
    duration = (records[-1][0] - records[0][0]) / 1000.0
    lost = records[-1][14]
    backwards = sum(1 for a, b in zip(records, records[1:]) if b[0] < a[0])
    period = header.period_ms or 10
    gaps = sum(1 for a, b in zip(records, records[1:]) if b[0] - a[0] > 3 * period)
    print("  记录 %d 条，时长 %.1f 秒" % (len(records), duration))
    print("  丢失的记录: %s" % ("%d 条以上" % lost if lost >= 255 else "%d 条" % lost))
    print("  相邻两条间隔超过 %d ms 的地方: %d 处" % (3 * period, gaps))
    if backwards:
        print("  警告: 有 %d 处时间倒退，数据可能有问题" % backwards)


def main():
    parser = argparse.ArgumentParser(description="读取 GaitSense V7 录在 SD 卡上的数据，存成 CSV（只读，不会写卡）")
    parser.add_argument("image", nargs="?", help="镜像文件；不给就直接读 SD 卡")
    parser.add_argument("--drive", type=int, help="磁盘号 N，即 \\\\.\\PhysicalDriveN")
    parser.add_argument("-o", "--output", help="输出的 CSV 文件名")
    parser.add_argument("--list", action="store_true", help="只列出找到的卡，不读数据")
    args = parser.parse_args()

    if args.image:
        path = args.image
    elif args.drive is not None:
        path = r"\\.\PhysicalDrive%d" % args.drive
    else:
        cards, denied = find_cards()
        if not cards:
            print("没有找到 GaitSense 的卡。")
            if denied:
                print("有磁盘因为权限不足没能打开：请用“以管理员身份运行”的终端再试一次。")
            else:
                print("确认卡已经插好；也可以用 --drive N 指定磁盘号。")
            return 1
        for card_path, card_header in cards:
            print("找到: %s  （第 %d 次录制）" % (card_path, card_header.session))
        if args.list:
            return 0
        if len(cards) > 1:
            print("找到不止一张卡，请用 --drive N 指定读哪一张。")
            return 1
        path = cards[0][0]

    try:
        device = open_device(path)
    except PermissionError:
        print("没有权限打开 %s：请用“以管理员身份运行”的终端。" % path)
        return 1
    except OSError as error:
        print("打不开 %s：%s" % (path, error))
        return 1
    with device:
        header = Header(read_sector(device, 0))
        if not header.valid:
            print("%s 的开头没有 GAITSENS 标记，不是 GaitSense 录过的卡。" % path)
            return 1
        if header.record_size != RECORD_SIZE or header.version != 1:
            print("卡上的格式（版本 %d，每条 %d 字节）这个脚本不认识。" % (header.version, header.record_size))
            return 1
        print("读取 %s" % path)
        if args.list:
            describe(header, None)
            return 0
        records = read_records(device, header)

    describe(header, records)
    if not records:
        return 0
    output = args.output or "gaitsense_%03d_%s.csv" % (
        header.session, datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))
    write_csv(output, header, records)
    print("已保存: %s" % output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
