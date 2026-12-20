#!/usr/bin/env python3
# Copyright (C) 2026 những người đóng góp 2oLang
# SPDX-License-Identifier: GPL-3.0-or-later
"""Biên dịch từng ca trong tests/baremetal/cases bằng `-t i386`, "boot" ảnh trong trình giả lập emu386.py
và so đầu ra serial (bỏ dòng thông báo kết thúc) với .out. Tuỳ chọn: .serial (dữ liệu vào COM1),
.kbd (phím gõ trên bàn phím PS/2, chạy không có COM1), .code (mã thoát mong đợi, mặc định 0)."""
import glob, os, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import emu386

compiler = os.path.abspath(sys.argv[1])
out_dir = os.path.abspath(sys.argv[2])
os.makedirs(out_dir, exist_ok=True)
fails = 0
tail = b"\n[2oLang] chuong trinh da ket thuc, CPU dung.\n"
for src in sorted(glob.glob(os.path.join(here, "cases", "*.2o"))):
    name = os.path.basename(src)[:-3]
    base = src[:-3]
    img = os.path.join(out_dir, name + ".i386.bin")
    r = subprocess.run([compiler, src, "-t", "i386", "-o", img], capture_output=True, text=True)
    def rd(ext, default=None):
        p = base + ext
        return open(p, "rb").read() if os.path.exists(p) else default
    if r.returncode != 0:
        print("  FAIL bare/%s: biên dịch lỗi: %s" % (name, r.stderr.strip().splitlines()[0] if r.stderr else ""))
        fails += 1
        continue
    sin = rd(".serial", b"")
    sin = sin.decode().encode().decode("unicode_escape").encode("latin-1") if sin else b""
    kbd = rd(".kbd")
    kin = emu386.text_to_scancodes(kbd.decode().encode().decode("unicode_escape")) if kbd else []
    want_code = int(rd(".code", b"0").decode().strip() or 0)
    cpu = emu386.CPU(open(img, "rb").read(), sin, kin, serial_present=kbd is None)
    stop = cpu.run(100_000_000)
    got = bytes(cpu.serial_out).replace(b"\r\n", b"\n")  # COM1 gửi CR LF
    if kbd is not None:
        got = bytes(ord(c) for c in cpu.vga().replace("\n[2oLang]", "\n[2oLang]"))  # không có COM1: đọc từ VGA
        got = got.split(b"\n\n[2oLang]")[0] + b"\n"
    elif got.endswith(tail):
        got = got[:-len(tail)]
    want = rd(".out", b"")
    if stop.why != "debug-exit" or stop.code != want_code:
        print("  FAIL bare/%s: dừng kiểu '%s', mã %d (mong đợi debug-exit, mã %d)" % (name, stop.why, stop.code, want_code))
        fails += 1
    elif got != want:
        print("  FAIL bare/%s: đầu ra khác mong đợi\n--- có:\n%s\n--- cần:\n%s" % (name, got.decode(errors="replace"), want.decode()))
        fails += 1
    else:
        print("  ok   bare/%s (%d lệnh)" % (name, cpu.steps))
sys.exit(1 if fails else 0)
