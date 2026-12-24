#!/usr/bin/env python3
# Copyright (C) 2026 những người đóng góp 2oLang
# SPDX-License-Identifier: GPL-3.0-or-later
"""Trình giả lập x86 32 bit tối giản, chỉ đủ để chạy ảnh Multiboot do `2oLang -t i386` sinh ra
(tập lệnh số nguyên + cổng I/O). Dùng khi máy không có QEMU:

    emu386.py image.bin [--serial-in TEXT] [--kbd-in TEXT] [--no-serial] [--vga] [--max N]

In ra những gì chương trình gửi qua COM1. Mã thoát = giá trị ghi vào cổng 0xF4 (như isa-debug-exit của QEMU).
Không có SSE / x87: chương trình thử không được dùng số thực."""
import struct
import sys

M = 0xFFFFFFFF
MEM_SIZE = 0x1800000

# bảng quét US (set 1), giống bảng trong runtime
NORMAL = {}
SHIFT = {}
def _fill():
    def setr(start, a, b):
        for i, (x, y) in enumerate(zip(a, b)):
            NORMAL[start + i] = x
            SHIFT[start + i] = y
    NORMAL[1] = SHIFT[1] = "\x1b"
    setr(2, "1234567890", "!@#$%^&*()")
    setr(12, "-=", "_+")
    NORMAL[14] = SHIFT[14] = "\x08"
    NORMAL[15] = SHIFT[15] = "\t"
    setr(16, "qwertyuiop", "QWERTYUIOP")
    setr(26, "[]", "{}")
    NORMAL[28] = SHIFT[28] = "\n"
    setr(30, "asdfghjkl", "ASDFGHJKL")
    setr(39, ";'`", "\":~")
    NORMAL[43], SHIFT[43] = "\\", "|"
    setr(44, "zxcvbnm", "ZXCVBNM")
    setr(51, ",./", "<>?")
    NORMAL[55] = SHIFT[55] = "*"
    NORMAL[57] = SHIFT[57] = " "
_fill()

def text_to_scancodes(text):
    out = []
    for ch in text:
        for sc, c in NORMAL.items():
            if c == ch:
                out.append(sc); out.append(sc | 0x80)
                break
        else:
            for sc, c in SHIFT.items():
                if c == ch:
                    out += [42, sc, sc | 0x80, 170]
                    break
            else:
                raise ValueError("không gõ được ký tự: %r" % ch)
    return out

class Stop(Exception):
    def __init__(self, why, code=0):
        self.why, self.code = why, code

class CPU:
    def __init__(self, image, serial_in=b"", kbd=(), serial_present=True):
        self.mem = bytearray(MEM_SIZE)
        self.R = [0] * 8
        self.pit_latch = 0
        self.eip = 0
        self.ZF = self.SF = self.CF = self.OF = False
        self.last = 0
        self.cr = {0: 0x11, 4: 0}
        self.serial_in = bytearray(serial_in)
        self.serial_out = bytearray()
        self.kbd = list(kbd)
        self.serial_present = serial_present
        self.tsc = 0
        self.lcr = 0
        self.pit = 0
        self.pit_hi = False
        self.steps = 0
        self.load(image)

    def load(self, img):
        off = None
        for o in range(0, min(len(img), 8192) - 11, 4):
            if struct.unpack_from("<I", img, o)[0] == 0x1BADB002:
                off = o
                break
        if off is None:
            raise Stop("không có tiêu đề Multiboot trong 8 KiB đầu")
        magic, flags, check = struct.unpack_from("<III", img, off)
        if (magic + flags + check) & M:
            raise Stop("tổng kiểm tra Multiboot sai")
        if not flags & 0x10000:
            raise Stop("thiếu cờ địa chỉ tường minh (bit 16)")
        hdr, load, load_end, bss_end, entry = struct.unpack_from("<IIIII", img, off + 12)
        start = off - (hdr - load)
        end = len(img) if load_end == 0 else start + (load_end - load)
        data = img[start:end]
        self.mem[load:load + len(data)] = data
        # bộ nạp xoá phần bss
        if bss_end > load + len(data):
            self.mem[load + len(data):bss_end] = bytes(bss_end - load - len(data))
        self.eip = entry
        self.R[0] = 0x2BADB002
        self.R[3] = 0x9000  # con trỏ thông tin Multiboot (không dùng)
        self.R[4] = 0       # ESP không xác định: nếu chương trình dùng stack mà chưa tự đặt thì sẽ lỗi

    # ---- bộ nhớ ----
    def r32(self, a):
        if a < 0 or a + 4 > MEM_SIZE:
            raise Stop("truy cập bộ nhớ ngoài vùng: 0x%x tại eip=0x%x" % (a & M, self.eip))
        return struct.unpack_from("<I", self.mem, a)[0]
    def w32(self, a, v):
        if a < 0 or a + 4 > MEM_SIZE:
            raise Stop("ghi bộ nhớ ngoài vùng: 0x%x tại eip=0x%x" % (a & M, self.eip))
        struct.pack_into("<I", self.mem, a, v & M)
    def r8(self, a):
        if a < 0 or a >= MEM_SIZE:
            raise Stop("đọc ngoài vùng: 0x%x tại eip=0x%x" % (a & M, self.eip))
        return self.mem[a]
    def w8(self, a, v):
        if a < 0 or a >= MEM_SIZE:
            raise Stop("ghi ngoài vùng: 0x%x tại eip=0x%x" % (a & M, self.eip))
        self.mem[a] = v & 0xFF
    def f8(self):
        v = self.r8(self.eip); self.eip += 1; return v
    def f32(self):
        v = self.r32(self.eip); self.eip += 4; return v
    def push(self, v):
        self.R[4] = (self.R[4] - 4) & M
        self.w32(self.R[4], v)
    def pop(self):
        v = self.r32(self.R[4]); self.R[4] = (self.R[4] + 4) & M; return v

    # ---- modrm ----
    def modrm(self):
        m = self.f8()
        mod, reg, rm = m >> 6, (m >> 3) & 7, m & 7
        if mod == 3:
            return None, rm, reg
        if rm == 4:
            sib = self.f8()
            base, idx, sc = sib & 7, (sib >> 3) & 7, sib >> 6
            if base == 5 and mod == 0:
                addr = self.f32()
            else:
                addr = self.R[base]
            if idx != 4:
                addr += self.R[idx] << sc
        elif mod == 0 and rm == 5:
            addr = self.f32()
        else:
            addr = self.R[rm]
        if mod == 1:
            d = self.f8(); addr += d - 256 if d >= 128 else d
        elif mod == 2:
            d = self.f32(); addr += d - (1 << 32) if d >= (1 << 31) else d
        return addr & M, rm, reg
    def rd(self, addr, rm):
        return self.R[rm] if addr is None else self.r32(addr)
    def wr(self, addr, rm, v):
        if addr is None: self.R[rm] = v & M
        else: self.w32(addr, v)
    def rd8(self, addr, rm):
        if addr is None:
            if rm > 3: raise Stop("registro 8 bit không hỗ trợ")
            return self.R[rm] & 0xFF
        return self.r8(addr)

    # ---- cờ ----
    def setres(self, r):
        r &= M
        self.ZF = r == 0; self.SF = bool(r >> 31); self.last = r
        return r
    def alu(self, op, a, b):
        if op == 0:
            r = a + b; self.CF = r > M; r &= M
            self.OF = bool(((a ^ r) & (b ^ r)) >> 31)
        elif op in (5, 7):
            r = (a - b) & M; self.CF = a < b
            self.OF = bool(((a ^ b) & (a ^ r)) >> 31)
        else:
            r = {1: a | b, 4: a & b, 6: a ^ b}[op]; self.CF = self.OF = False
        self.setres(r)
        return r
    def cond(self, c):
        p = bin(self.last & 0xFF).count("1") % 2 == 0
        t = [self.OF, self.CF, self.ZF, self.CF or self.ZF, self.SF, p,
             self.SF != self.OF, self.ZF or (self.SF != self.OF)]
        v = t[(c >> 1) & 7]
        return (not v) if c & 1 else v

    # ---- cổng I/O ----
    def port_in(self, p):
        if p == 0x3FD:
            return 0xFF if not self.serial_present else (0x20 | (1 if self.serial_in else 0))
        if p == 0x3F8:
            return self.serial_in.pop(0) if self.serial_in else 0
        if p == 0x40:  # PIT kênh 0: đọc lo rồi hi của bộ đếm chốt
            v = self.pit_latch >> 8 if self.pit_hi else self.pit_latch & 0xFF
            self.pit_hi = not self.pit_hi
            return v
        if p == 0x64:
            return 1 if self.kbd else 0
        if p == 0x60:
            return self.kbd.pop(0) if self.kbd else 0
        return 0
    def port_out(self, p, v, size=1):
        if p == 0x43:  # lệnh chốt bộ đếm: giảm đều mỗi lần chốt
            self.pit = (self.pit - 997) & 0xFFFF
            self.pit_latch = self.pit
            self.pit_hi = False
        elif p == 0x3FB:
            self.lcr = v & 0xFF
        elif p == 0x3F8 and size == 1:
            if not self.lcr & 0x80:  # DLAB = 1: ghi vào thanh ghi chia tốc độ, không phải dữ liệu
                self.serial_out.append(v & 0xFF)
        elif p == 0xF4:
            raise Stop("debug-exit", v & 0xFF)
        elif p == 0x604 and size == 2 and v == 0x2000:
            raise Stop("poweroff", 0)

    def step(self):
        e0 = self.eip
        op = self.f8()
        R = self.R
        if op >= 0x50 and op <= 0x57: self.push(R[op - 0x50]); return
        if op >= 0x58 and op <= 0x5F: R[op - 0x58] = self.pop(); return
        if op >= 0xB8 and op <= 0xBF: R[op - 0xB8] = self.f32(); return
        if op == 0x68: self.push(self.f32()); return
        if op == 0x89:
            a, rm, reg = self.modrm(); self.wr(a, rm, R[reg]); return
        if op == 0x8B:
            a, rm, reg = self.modrm(); R[reg] = self.rd(a, rm); return
        if op == 0x8D:
            a, rm, reg = self.modrm(); R[reg] = a; return
        if op == 0xC7:
            a, rm, reg = self.modrm(); self.wr(a, rm, self.f32()); return
        if op == 0x88:
            a, rm, reg = self.modrm()
            if a is None: R[rm] = (R[rm] & ~0xFF) | (R[reg] & 0xFF)
            else: self.w8(a, R[reg])
            return
        if op in (0x01, 0x09, 0x21, 0x29, 0x31, 0x39):
            a, rm, reg = self.modrm()
            r = self.alu(op >> 3, self.rd(a, rm), R[reg])
            if op != 0x39: self.wr(a, rm, r)
            return
        if op in (0x81, 0x83):
            a, rm, reg = self.modrm()
            if op == 0x81: imm = self.f32()
            else:
                imm = self.f8(); imm = imm | 0xFFFFFF00 if imm >= 128 else imm
            r = self.alu(reg, self.rd(a, rm), imm & M)
            if reg != 7: self.wr(a, rm, r)
            return
        if op == 0x0D: R[0] = self.alu(1, R[0], self.f32()); return  # or eax, imm32
        if op == 0x85:
            a, rm, reg = self.modrm(); self.alu(4, self.rd(a, rm), R[reg]); return
        if op == 0xF7:
            a, rm, reg = self.modrm(); v = self.rd(a, rm)
            if reg == 2: self.wr(a, rm, ~v & M)
            elif reg == 3:
                self.CF = v != 0; self.wr(a, rm, self.setres(-v))
            elif reg == 7:
                d = v - (1 << 32) if v >> 31 else v
                n = (R[2] << 32) | R[0]
                if n >> 63: n -= 1 << 64
                if d == 0: raise Stop("chia cho 0 (#DE) tại eip=0x%x" % e0)
                q = abs(n) // abs(d)
                if (n < 0) != (d < 0): q = -q
                R[0] = q & M; R[2] = (n - q * d) & M
            else: raise Stop("F7 /%d chưa hỗ trợ" % reg)
            return
        if op == 0x99: R[2] = M if R[0] >> 31 else 0; return
        if op == 0xD3:
            a, rm, reg = self.modrm(); c = R[1] & 31; v = self.rd(a, rm)
            if reg == 4: r = (v << c) & M
            elif reg == 5: r = v >> c
            elif reg == 7: r = ((v - (1 << 32) if v >> 31 else v) >> c) & M
            else: raise Stop("D3 /%d chưa hỗ trợ" % reg)
            if c: self.setres(r)
            self.wr(a, rm, r); return
        if op == 0xE8:
            d = self.f32(); self.push(self.eip); self.eip = (self.eip + d) & M; return
        if op == 0xE9:
            d = self.f32(); self.eip = (self.eip + d) & M; return
        if op == 0xEB:
            d = self.f8(); self.eip += d - 256 if d >= 128 else d; return
        if op == 0xC3: self.eip = self.pop(); return
        if op == 0xFC or op == 0xFA: return
        if op == 0xF4:
            if self.r8(self.eip) == 0xEB: raise Stop("halt")
            raise Stop("hlt")
        if op == 0xEC: R[0] = (R[0] & ~0xFF) | self.port_in(R[2] & 0xFFFF); return
        if op == 0xEE: self.port_out(R[2] & 0xFFFF, R[0] & 0xFF); return
        if op == 0x66:
            if self.f8() == 0xEF: self.port_out(R[2] & 0xFFFF, R[0] & 0xFFFF, 2); return
            raise Stop("tiền tố 0x66 chưa hỗ trợ")
        if op == 0xDB:
            if self.f8() == 0xE3: return
            raise Stop("DB xx chưa hỗ trợ")
        if op == 0x0F:
            o2 = self.f8()
            if o2 == 0xB6:
                a, rm, reg = self.modrm(); R[reg] = self.rd8(a, rm); return
            if o2 == 0xAF:
                a, rm, reg = self.modrm()
                x, y = self.rd(a, rm), R[reg]
                x = x - (1 << 32) if x >> 31 else x
                y = y - (1 << 32) if y >> 31 else y
                R[reg] = (x * y) & M; return
            if 0x80 <= o2 <= 0x8F:
                d = self.f32()
                if self.cond(o2 & 15): self.eip = (self.eip + d) & M
                return
            if 0x90 <= o2 <= 0x9F:
                a, rm, reg = self.modrm()
                R[0] = (R[0] & ~0xFF) | (1 if self.cond(o2 & 15) else 0); return
            if o2 == 0x20:
                a, rm, reg = self.modrm(); R[rm] = self.cr[reg]; return
            if o2 == 0x22:
                a, rm, reg = self.modrm(); self.cr[reg] = R[rm]; return
            if o2 == 0x31:
                self.tsc += 100; R[0] = self.tsc & M; R[2] = 0; return
            raise Stop("lệnh 0F %02X chưa hỗ trợ (SSE/x87?) tại eip=0x%x" % (o2, e0))
        raise Stop("opcode %02X chưa hỗ trợ tại eip=0x%x" % (op, e0))

    def run(self, max_steps):
        try:
            while self.steps < max_steps:
                self.steps += 1
                self.step()
            raise Stop("timeout")
        except Stop as s:
            return s

    def vga(self):
        base = 0xB8000
        rows = []
        for r in range(25):
            rows.append("".join(chr(self.mem[base + (r * 80 + c) * 2]) or " " for c in range(80)).rstrip())
        while rows and not rows[-1]: rows.pop()
        return "\n".join(rows)

def main(argv):
    img = open(argv[1], "rb").read()
    sin, kin, serial, show_vga, mx = b"", [], True, False, 200_000_000
    i = 2
    while i < len(argv):
        a = argv[i]
        if a == "--serial-in": sin = argv[i + 1].encode().decode("unicode_escape").encode("latin-1"); i += 1
        elif a == "--kbd-in": kin = text_to_scancodes(argv[i + 1].encode().decode("unicode_escape")); i += 1
        elif a == "--no-serial": serial = False
        elif a == "--vga": show_vga = True
        elif a == "--max": mx = int(argv[i + 1]); i += 1
        i += 1
    cpu = CPU(img, sin, kin, serial)
    s = cpu.run(mx)
    sys.stdout.buffer.write(bytes(cpu.serial_out))
    if show_vga:
        sys.stdout.write("\n---VGA---\n" + cpu.vga() + "\n")
    if s.why not in ("debug-exit", "poweroff", "halt"):
        sys.stderr.write("[emu386] dừng: %s (sau %d lệnh)\n" % (s.why, cpu.steps))
        return 99
    return s.code

if __name__ == "__main__":
    sys.exit(main(sys.argv))
