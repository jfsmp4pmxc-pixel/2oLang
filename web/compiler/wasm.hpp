// 2oLang web compiler - bộ mã hoá Wasm tối giản
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "base.hpp"

enum : u8 { VT_I32 = 0x7f, VT_I64 = 0x7e, VT_F64 = 0x7c, BT_VOID = 0x40 };

struct Code {
    Buf b;
    void op(u8 o) { b.b(o); }
    void i32c(i32 v) { op(0x41); b.sleb(v); }
    void i64c(i64 v) { op(0x42); b.sleb(v); }
    void lget(u32 i) { op(0x20); b.uleb(i); }
    void lset(u32 i) { op(0x21); b.uleb(i); }
    void ltee(u32 i) { op(0x22); b.uleb(i); }
    void gget(u32 i) { op(0x23); b.uleb(i); }
    void gset(u32 i) { op(0x24); b.uleb(i); }
    void call(u32 f) { op(0x10); b.uleb(f); }
    void br(u32 d) { op(0x0c); b.uleb(d); }
    void brIf(u32 d) { op(0x0d); b.uleb(d); }
    void block(u8 t = BT_VOID) { op(0x02); op(t); }
    void loop(u8 t = BT_VOID) { op(0x03); op(t); }
    void if_(u8 t = BT_VOID) { op(0x04); op(t); }
    void else_() { op(0x05); }
    void end() { op(0x0b); }
    void drop() { op(0x1a); }
    void select() { op(0x1b); }
    void ret() { op(0x0f); }
    void unreachable() { op(0x00); }
    void load64(u32 off) { op(0x29); b.uleb(3); b.uleb(off); }
    void store64(u32 off) { op(0x37); b.uleb(3); b.uleb(off); }
    void load32(u32 off) { op(0x28); b.uleb(2); b.uleb(off); }
    void wrap() { op(0xa7); }
    void ext_u() { op(0xad); }
};

// các opcode hay dùng
enum : u8 {
    I32_EQZ = 0x45, I32_EQ = 0x46, I32_NE = 0x47, I32_LE_U = 0x4d, I32_ADD = 0x6a, I32_AND = 0x71, I32_OR = 0x72,
    I64_EQZ = 0x50, I64_EQ = 0x51, I64_NE = 0x52, I64_LT_S = 0x53, I64_LT_U = 0x54, I64_GT_S = 0x55, I64_LE_S = 0x57, I64_GE_S = 0x59,
    F64_EQ = 0x61, F64_NE = 0x62, F64_LT = 0x63, F64_GT = 0x64, F64_LE = 0x65, F64_GE = 0x66,
    I64_ADD = 0x7c, I64_SUB = 0x7d, I64_MUL = 0x7e, I64_REM_S = 0x81, I64_AND = 0x83, I64_OR = 0x84, I64_SHL = 0x86, I64_SHR_S = 0x87, I64_SHR_U = 0x88,
    F64_ADD = 0xa0, F64_SUB = 0xa1, F64_MUL = 0xa2, I64_REINT_F64 = 0xbd, F64_REINT_I64 = 0xbf
};
