// Copyright (C) 2026 những người đóng góp 2oLang
// SPDX-License-Identifier: GPL-3.0-or-later
// Chương trình này là phần mềm tự do: bạn có thể phân phối lại và/hoặc sửa đổi nó theo các điều khoản của
// Giấy phép Công cộng GNU phiên bản 3 hoặc (tuỳ bạn chọn) bất kỳ phiên bản nào sau đó. Xem file LICENSE.
// Chương trình được phân phối với hy vọng hữu ích nhưng KHÔNG CÓ BẢO HÀNH NÀO.

// 2oLang compiler - sinh mã: vùng data, hàm, câu lệnh, chương trình chính
#include "gen.hpp"

#include <cstring>

static const uint32_t kCells = 64 * 8;  // 64 ô runtime ở đầu vùng data

// Chạy f; nếu có lỗi biên dịch thì ghi lại rồi đi tiếp, để báo hết lỗi một lượt.
template <class F>
static void guarded(F f) {
    try {
        f();
    } catch (CompileError& e) {
        reportError(e);
    }
}

// ============================ vùng data ============================
uint32_t Gen::dataAlloc(size_t n) {
    size_t off = (data.size() + 7) & ~size_t(7);
    data.resize(off + (n ? n : 1), 0);
    return (uint32_t)off;
}

void Gen::putWord(uint32_t off, uint64_t v, int bytes) {
    for (int i = 0; i < bytes; i++) data[off + i] = (v >> (8 * i)) & 0xFF;
}

uint32_t Gen::strObj(const std::string& s) {
    auto it = strPool.find(s);
    if (it != strPool.end()) return it->second;
    uint32_t off = dataAlloc(2 * W + s.size() + 1);
    putWord(off, 2, W);
    putWord(off + W, s.size(), W);
    memcpy(&data[off + 2 * W], s.data(), s.size());
    strPool[s] = off;
    return off;
}

uint32_t Gen::cstr(const std::string& s) {
    auto it = cstrPool.find(s);
    if (it != cstrPool.end()) return it->second;
    uint32_t off = dataAlloc(s.size() + 1);
    memcpy(&data[off], s.data(), s.size());
    cstrPool[s] = off;
    return off;
}

uint32_t Gen::floatObj(double d) {
    uint64_t bits;
    memcpy(&bits, &d, 8);
    auto it = floatPool.find(bits);
    if (it != floatPool.end()) return it->second;
    uint32_t off = dataAlloc(16);
    putWord(off, 1, W);
    putWord(off + 8, bits, 8);
    floatPool[bits] = off;
    return off;
}

// ============================ hàm / biến ============================
int Gen::fnLabel(const std::string& name) {
    FnInfo& f = fns[name];
    if (f.label < 0) f.label = as.newLabel();
    return f.label;
}

void Gen::registerFn(const FuncDef& f, int mod, bool raw, const std::string& key, int cls, const std::string& scope) {
    const std::string nm = key.empty() ? f.name : key;
    if (!raw && f.name.rfind("rt_", 0) == 0) fail(f.pos, "tên hàm '" + f.name + "' bắt đầu bằng rt_ là phần dành riêng cho runtime");
    auto it = fns.find(nm);
    if (it != fns.end() && it->second.defined)
        fail(f.pos, "hàm '" + f.name + "' đã được định nghĩa ở " + posStr(it->second.pos));
    FnInfo& fi = fns[nm];
    fnLabel(nm);
    fi.cls = cls;
    fi.scope = scope;
    fi.arity = f.params.size();
    fi.raw = raw;
    fi.defined = true;
    fi.def = &f;
    fi.mod = mod;
    fi.pos = f.pos;
}

// Thứ tự tìm: biến cục bộ/tham số -> var của chính file -> global -> var của các file được #import.
int Gen::resolveVar(const std::string& name, int32_t& off, bool& local, std::string* ambig) const {
    auto it = cx.slots.find(name);
    if (it != cx.slots.end()) {
        off = it->second;
        local = true;
        return 1;
    }
    local = false;
    auto v = vars.find(std::to_string(cx.mod) + ":" + name);
    if (v == vars.end()) v = vars.find("g:" + name);
    if (v != vars.end()) {
        off = (int32_t)v->second;
        return 1;
    }
    // chưa thấy: tìm trong các file import (trực tiếp rồi gián tiếp)
    std::vector<int> queue{cx.mod};
    std::set<int> seen{cx.mod};
    std::vector<std::pair<int, uint32_t>> found;
    for (size_t qi = 0; qi < queue.size(); qi++) {
        auto d = deps.find(queue[qi]);
        if (d == deps.end()) continue;
        for (int c : d->second) {
            if (!seen.insert(c).second) continue;
            queue.push_back(c);
            auto cv = vars.find(std::to_string(c) + ":" + name);
            if (cv != vars.end()) found.push_back({c, cv->second});
        }
    }
    if (found.empty()) return 0;
    if (found.size() > 1) {
        if (ambig) {
            for (auto& f : found) {
                auto p = modPath.find(f.first);
                *ambig += (ambig->empty() ? "" : ", ") + (p != modPath.end() ? p->second : std::to_string(f.first));
            }
        }
        return 2;
    }
    off = (int32_t)found[0].second;
    return 1;
}

void Gen::loadVar(const Expr& e) {
    if (!cx.slots.count(e.s))
        if (const FieldInfo* tf = thisField(e.s, &e.pos)) {
            loadThisField(*tf);
            return;
        }
    int32_t off;
    bool local;
    std::string amb;
    int found = resolveVar(e.s, off, local, &amb);
    if (found == 2) fail(e.pos, "biến '" + e.s + "' mơ hồ: được khai báo trong nhiều file import (" + amb + "); hãy đổi tên một trong số đó");
    if (!found) {
        if (objs.count(e.s)) fail(e.pos, "'" + e.s + "' là đối tượng, hãy truy xuất trường: " + e.s + ".ten_truong");
        fail(e.pos, "biến '" + e.s + "' chưa được khai báo");
    }
    if (local) {
        as.load(EAX, EBP, off);
    } else {
        as.leaData(ECX, (uint32_t)off);
        as.load(EAX, ECX, 0);
    }
}

void Gen::storeVar(const Expr& e) {  // giá trị đang ở eax
    if (!cx.slots.count(e.s))
        if (const FieldInfo* tf = thisField(e.s, &e.pos)) {
            storeThisField(*tf);
            return;
        }
    int32_t off;
    bool local;
    std::string amb;
    int found = resolveVar(e.s, off, local, &amb);
    if (found == 2) fail(e.pos, "biến '" + e.s + "' mơ hồ: được khai báo trong nhiều file import (" + amb + "); hãy đổi tên một trong số đó");
    if (!found) fail(e.pos, "biến '" + e.s + "' chưa được khai báo");
    if (local) {
        as.store(EBP, off, EAX);
    } else {
        auto ot = offType.find((uint32_t)off);
        if (ot != offType.end()) coerceEax(ot->second);  // biến có kiểu: kiểm tra / đổi kiểu khi gán
        as.leaData(ECX, (uint32_t)off);
        as.store(ECX, 0, EAX);
    }
}

std::pair<uint32_t, bool> Gen::objField(const Expr& e, bool forWrite) {
    const Expr& base = *e.a[0];
    if (base.k != EK::Var) fail(e.pos, "chỉ truy xuất được trường của đối tượng đã khai báo bằng obj");
    auto o = objs.find(base.s);
    if (o == objs.end()) fail(base.pos, "'" + base.s + "' không phải là đối tượng (obj)");
    auto f = o->second.fields.find(e.s);
    if (f == o->second.fields.end()) fail(e.pos, "đối tượng '" + base.s + "' không có trường '" + e.s + "'");
    if (f->second.second && !cx.isEntry)
        fail(e.pos, "trường private '" + base.s + "." + e.s + "' chỉ truy xuất được trong entry");
    if (forWrite && !cx.isEntry)
        fail(e.pos, "chỉ entry mới có quyền sửa trường '" + base.s + "." + e.s + "'");
    return f->second;
}

// ============================ gọi hàm ============================
void Gen::callRt(const std::string& name, int nargs) {
    auto it = fns.find(name);
    if (it == fns.end() || !it->second.defined) throw std::runtime_error("thiếu hàm runtime: " + name);
    as.call(it->second.label);
    if (nargs) as.aluI(A_ADD, ESP, nargs * W);
}

void Gen::callRtWith(const std::string& name, const std::vector<const Expr*>& args) {
    for (auto* a : args) {
        eval(*a);
        as.push(EAX);
    }
    callRt(name, (int)args.size());
}

void Gen::jumpIfFalse(const Expr& e, int label) {
    eval(e);
    if (!cx.raw) {
        as.push(EAX);
        callRt("rt_truthy", 1);
    }
    as.test(EAX, EAX);
    as.jcc(CC_E, label);
}

void Gen::emitSyscall() {
    // eax = số syscall, tham số trong (ebx|edi), (ecx|esi), edx
    if (tg.os == OS::BARE) {  // không có hạt nhân: "syscall" là hàm rt_bare_sys(số, a, b, c) trong runtime
        as.push(EAX);
        as.push(EBX);
        as.push(ECX);
        as.push(EDX);
        callRt("rt_bare_sys", 4);
    } else if (tg.os == OS::MAC) {
        as.aluI(A_ADD, EAX, 0x2000000);
        as.syscall64();
        int ok = as.newLabel();
        as.jcc(CC_AE, ok);  // CF=0: thành công
        as.neg(EAX);        // lỗi: trả -errno như Linux
        as.bind(ok);
    } else if (tg.bits == 64) {
        as.syscall64();
    } else {
        as.int80();
    }
}

void Gen::emitExit() {  // eax = mã thoát thô
    as.movRR(tg.bits == 32 ? EBX : EDI, EAX);
    as.movRI(EAX, tg.os == OS::MAC ? 1 : (tg.bits == 64 ? 60 : 1));
    emitSyscall();
}

// ============================ hàm người dùng / runtime ============================
void Gen::collectAssigned(const Block& b, std::vector<std::string>& out, std::set<std::string>& seen) {
    for (auto& sp : b.s) {
        const Stmt& s = *sp;
        if (s.k == SK::Assign && s.target->k == EK::Var && seen.insert(s.target->s).second) out.push_back(s.target->s);
        if (s.k == SK::If)
            for (auto& bl : s.blocks) collectAssigned(bl, out, seen);
        if (s.k == SK::While || s.k == SK::Nested) collectAssigned(s.body, out, seen);
    }
}

void Gen::emitFunction(const FnInfo& fi, const FuncDef& f) {
    cx = Ctx{};
    cx.raw = fi.raw;
    cx.mod = fi.mod;
    cx.cls = fi.cls;
    cx.scope = fi.scope;
    cx.retType = f.retType;
    size_t n = f.params.size();
    for (size_t j = 0; j < n; j++) {
        if (cx.slots.count(f.params[j])) {
            reportError(CompileError(f.pos, "tham số '" + f.params[j] + "' bị trùng tên"));
            continue;
        }
        cx.slots[f.params[j]] = (int32_t)(2 * W + (n - 1 - j) * W);
    }
    std::vector<std::string> locals;
    std::set<std::string> seen;
    collectAssigned(f.body, locals, seen);
    int nl = 0;
    for (auto& name : locals) {
        int32_t off;
        bool loc;
        if (cx.slots.count(name)) continue;
        if (cx.cls > 0 && thisField(name)) continue;  // gán vào trường của đối tượng đang gọi
        if (!cx.raw && resolveVar(name, off, loc)) continue;  // gán vào var/global đã có
        cx.slots[name] = -(int32_t)((++nl) * W);
    }
    as.bind(fi.label);
    as.push(EBP);
    as.movRR(EBP, ESP);
    for (int i = 0; i < nl; i++) as.pushI(0);
    cx.retLabel = as.newLabel();
    emitBlock(f.body);
    as.movRI(EAX, 0);
    as.bind(cx.retLabel);
    as.movRR(ESP, EBP);
    as.pop(EBP);
    as.ret();
}

// ============================ khai báo biến ============================
void Gen::emitDeclInit(const Stmt& d, int mod, bool global) {
    cx.mod = mod;
    std::string key = global ? "g:" + d.name : std::to_string(mod) + ":" + d.name;
    uint32_t off = vars.at(key);
    if (d.type == "drive") {
        as.call(fns.at("rt_drive_new").label);
        for (auto& e : d.list) {
            as.push(EAX);
            eval(*e);
            as.push(EAX);
            callRt("rt_drive_push", 2);
        }
    } else {
        if (d.list.size() > 1) fail(d.pos, "biến " + d.type + " '" + d.name + "' chỉ nhận một giá trị (nhiều giá trị chỉ dùng cho drive)");
        int code = typeCode(d.type);
        if (d.list.empty()) {
            if (code >= 1 && code <= 4) as.movRI(EAX, 1);
            else if (code == 5) as.movRI(EAX, 2);
            else if (code == 6) as.leaData(EAX, floatObj(0));
            else as.leaData(EAX, strObj(""));
        } else {
            emitTyped(d.type, *d.list[0], "biến '" + d.name + "'");
        }
    }
    as.leaData(ECX, off);
    as.store(ECX, 0, EAX);
}

// ============================ chương trình chính ============================
void Gen::emitMain(Module& mainMod, std::vector<Module*>& mods) {
    cx = Ctx{};
    cx.isEntry = true;
    cx.mod = mainMod.id;
    int startLabel = as.newLabel();
    as.bind(startLabel);  // phải nằm ở byte đầu tiên của code
    if (tg.os == OS::BARE) {
        // Bộ nạp Multiboot trao quyền ở chế độ bảo vệ 32 bit, chưa có stack, SSE/FPU chưa bật.
        as.b(0xFC);                                                      // cld
        as.b(0x0F); as.b(0x20); as.b(0xC0);                              // mov eax, cr0
        as.b(0x83); as.b(0xE0); as.b(0xFB);                              // and eax, ~EM
        as.b(0x83); as.b(0xC8); as.b(0x02);                              // or  eax, MP
        as.b(0x0F); as.b(0x22); as.b(0xC0);                              // mov cr0, eax
        as.b(0x0F); as.b(0x20); as.b(0xE0);                              // mov eax, cr4
        as.b(0x0D); as.d32(0x600);                                       // or  eax, OSFXSR | OSXMMEXCPT
        as.b(0x0F); as.b(0x22); as.b(0xE0);                              // mov cr4, eax
        as.b(0xDB); as.b(0xE3);                                          // fninit
        as.leaData(EAX, HEAP_SENTINEL);
        as.aluI(A_ADD, EAX, (int32_t)(kBareHeap + kBareStack));          // đỉnh stack = ngay sau heap
        as.movRR(ESP, EAX);
    }
    as.movRI(EBP, 0);
    // khởi tạo heap: cell0 = con trỏ, cell1 = giới hạn
    as.leaData(EAX, HEAP_SENTINEL);
    as.leaData(ECX, 0);
    as.store(ECX, 0, EAX);
    as.aluI(A_ADD, EAX, (int32_t)(tg.os == OS::BARE ? kBareHeap : kHeapSize));
    as.store(ECX, 8, EAX);  // ô 1 nằm ở offset 8 trên cả hai kiến trúc
    as.push(EBP);
    as.movRR(EBP, ESP);
    std::vector<std::string> locals;
    std::set<std::string> seen;
    collectAssigned(mainMod.entry, locals, seen);
    int nl = 0;
    for (auto& name : locals) {
        int32_t off;
        bool loc;
        if (resolveVar(name, off, loc)) continue;
        cx.slots[name] = -(int32_t)((++nl) * W);
    }
    for (int i = 0; i < nl; i++) as.pushI(0);
    cx.retLabel = as.newLabel();
    for (Module* m : mods) {
        for (auto& d : m->globals) guarded([&] { emitDeclInit(*d, m->id, true); });
        for (auto& d : m->vars) guarded([&] { emitDeclInit(*d, m->id, false); });
        for (auto& o : m->objs)
            for (auto& f : o.fields) {
                cx.mod = m->id;
                guarded([&] {
                    auto oi = objs.find(o.name);
                    if (oi == objs.end()) return;
                    auto fi = oi->second.fields.find(f.name);
                    if (fi == oi->second.fields.end()) return;
                    if (f.init) eval(*f.init);
                    else as.movRI(EAX, 0);
                    as.leaData(ECX, fi->second.first);
                    as.store(ECX, 0, EAX);
                });
            }
    }
    cx.mod = mainMod.id;
    emitBlock(mainMod.entry);
    as.bind(cx.retLabel);
    as.movRI(EAX, 0);
    as.push(EAX);
    callRt("rt_exit", 1);
}

// ============================ câu lệnh ============================
void Gen::emitBlock(const Block& b) {
    for (auto& s : b.s) guarded([&] { emitStmt(*s); });
}

void Gen::emitStmt(const Stmt& s) {
    switch (s.k) {
        case SK::Nested:
            if (s.isSwitch) {  // break thoát khỏi switch; continue vẫn thuộc vòng lặp bao ngoài (nếu có)
                int end = as.newLabel();
                cx.loops.push_back({end, cx.loops.empty() ? -1 : cx.loops.back().cont, false});
                emitBlock(s.body);
                cx.loops.pop_back();
                as.bind(end);
            } else {
                emitBlock(s.body);
            }
            break;
        case SK::ExprS: eval(*s.e); break;
        case SK::Msg: {
            static const std::map<std::string, int> col = {{"black", 30}, {"red", 31},  {"green", 32}, {"yellow", 33}, {"blue", 34},
                                                           {"magenta", 35}, {"cyan", 36}, {"white", 37}, {"gray", 90}};
            eval(*s.e);
            as.push(EAX);
            as.movRI(EAX, s.color.empty() ? 1 : (int64_t)((col.at(s.color) << 1) | 1));
            as.push(EAX);
            callRt("rt_msg", 2);
            break;
        }
        case SK::Assign: {
            const Expr& t = *s.target;
            if (t.k == EK::Var) {
                eval(*s.e);
                storeVar(t);
            } else if (t.k == EK::Field && !isLegacyObj(*t.a[0])) {
                storeDynField(t, *s.e);
            } else if (t.k == EK::Field) {
                auto f = objField(t, true);
                eval(*s.e);
                as.leaData(ECX, f.first);
                as.store(ECX, 0, EAX);
            } else {  // phần tử drive
                eval(*t.a[0]);
                as.push(EAX);
                eval(*t.a[1]);
                as.push(EAX);
                eval(*s.e);
                as.push(EAX);
                callRt("rt_setindex", 3);
            }
            break;
        }
        case SK::If: {
            int end = as.newLabel();
            // Chuỗi if / else if mà MỌI điều kiện đều là `input "..."` (từ hai điều kiện trở lên): chỉ đọc MỘT dòng
            // cho cả chuỗi rồi so lần lượt, thay vì mỗi điều kiện đọc một dòng mới.
            bool shared = s.conds.size() >= 2;
            for (auto& c : s.conds)
                if (c->k != EK::Input || c->a.size() != 1) shared = false;
            uint32_t lineCell = 0;
            if (shared) {
                lineCell = dataAlloc(W);
                callRt("rt_input_line", 0);
                as.leaData(ECX, lineCell);
                as.store(ECX, 0, EAX);
            }
            for (size_t i = 0; i < s.conds.size(); i++) {
                int next = as.newLabel();
                if (shared) {
                    guarded([&] {
                        as.leaData(ECX, lineCell);
                        as.load(EAX, ECX, 0);
                        as.push(EAX);
                        eval(*s.conds[i]->a[0]);
                        as.push(EAX);
                        callRt("rt_input_cmp", 2);
                        as.push(EAX);
                        callRt("rt_truthy", 1);
                        as.test(EAX, EAX);
                        as.jcc(CC_E, next);
                    });
                } else {
                    guarded([&] { jumpIfFalse(*s.conds[i], next); });
                }
                emitBlock(s.blocks[i]);
                as.jmp(end);
                as.bind(next);
            }
            if (s.blocks.size() > s.conds.size()) emitBlock(s.blocks.back());
            as.bind(end);
            break;
        }
        case SK::While: {
            int top = as.newLabel(), end = as.newLabel();
            as.bind(top);
            if (s.e) guarded([&] { jumpIfFalse(*s.e, end); });
            cx.loops.push_back({end, top, s.whileForever});
            emitBlock(s.body);
            cx.loops.pop_back();
            as.jmp(top);
            as.bind(end);
            break;
        }
        case SK::Break:
            if (cx.loops.empty()) fail(s.pos, "'break' chỉ dùng được trong vòng lặp while");
            if (cx.loops.back().forever) fail(s.pos, "while (true) chạy vô điều kiện và không thoát được bằng break; dùng exit hoặc return");
            as.jmp(cx.loops.back().brk);
            break;
        case SK::Continue:
            if (cx.loops.empty() || cx.loops.back().cont < 0) fail(s.pos, "'continue' chỉ dùng được trong vòng lặp while");
            as.jmp(cx.loops.back().cont);
            break;
        case SK::Return:
            if (s.e && cx.retType == "void") fail(s.pos, "hàm void không được trả về giá trị");
            if (s.e) eval(*s.e);
            else as.movRI(EAX, 0);
            as.jmp(cx.retLabel);
            break;
        case SK::Exit:
            if (s.e) eval(*s.e);
            else as.movRI(EAX, 0);
            as.push(EAX);
            callRt("rt_exit", 1);
            break;
        case SK::Decl: fail(s.pos, "khai báo biến chỉ được đặt trong global hoặc var");
    }
}

// ============================ generate ============================
std::vector<uint8_t> generate(const Target& t, Module& rt, std::vector<Module*>& mods) {
    Gen g(t);
    g.data.assign(kCells, 0);
    Module& mainMod = *mods.back();
    auto need = [&](bool has, const char* what) {
        if (!has) reportError(CompileError(Pos{mainMod.id, 1, 1}, std::string("thiếu khối bắt buộc: ") + what));
    };
    need(mainMod.hasEntry, "entry { }");  // global và var không bắt buộc, chỉ cần entry

    for (auto& f : rt.funcs) {
        if (f.name.rfind("rt_bare_", 0) == 0 && t.os != OS::BARE) continue;  // phần dành riêng cho i386 trần
        g.registerFn(f, -1, true);
    }
    for (Module* m : mods) {
        g.deps[m->id] = m->depIds;
        g.modPath[m->id] = m->path;
        for (auto& f : m->funcs) guarded([&] { g.registerFn(f, m->id, false); });
        for (auto& d : m->globals) {
            std::string k = "g:" + d->name;
            if (g.vars.count(k)) {
                reportError(CompileError(d->pos, "biến global '" + d->name + "' bị khai báo hai lần"));
                continue;
            }
            g.vars[k] = g.dataAlloc(g.W);
            if (int c = typeCode(d->type)) g.offType[g.vars[k]] = c;
        }
        for (auto& d : m->vars) {
            std::string k = std::to_string(m->id) + ":" + d->name;
            if (g.vars.count(k)) {
                reportError(CompileError(d->pos, "biến '" + d->name + "' bị khai báo hai lần trong var"));
                continue;
            }
            g.vars[k] = g.dataAlloc(g.W);
            if (int c = typeCode(d->type)) g.offType[g.vars[k]] = c;
        }
        for (auto& c : m->classes) {
            if (g.classes.count(c.name)) {
                reportError(CompileError(c.pos, "class '" + c.name + "' bị khai báo hai lần"));
                continue;
            }
            ClassInfo ci;
            ci.pos = c.pos;
            ci.name = c.name;
            ci.mod = m->id;
            ci.id = (int)g.classList.size() + 1;
            ci.ctorLabel = g.as.newLabel();
            std::set<std::string> seenF;
            for (auto& gn : c.groups) g.groupNames.insert(gn);
            for (auto& f : c.fields) {
                if (!seenF.insert(f.name).second) {
                    reportError(CompileError(f.pos, "trường '" + f.name + "' bị khai báo hai lần trong class '" + c.name + "'"));
                    continue;
                }
                FieldInfo fi;
                fi.name = f.name;
                fi.type = f.type;
                fi.code = typeCode(f.type);
                fi.priv = f.priv;
                fi.prot = f.access == 2;
                fi.scope = f.scope;
                fi.bare = f.bare;
                fi.def = &f;
                fi.nameId = g.nameIds.emplace(f.name, (int)g.nameIds.size() + 1).first->second;
                auto& vis = g.fieldVis[f.name];
                (f.priv ? vis.second : vis.first) = true;
                ci.fields.push_back(std::move(fi));
            }
            for (auto& md : c.methods) {
                const std::string& mn = md.fn.name;
                if (md.bare == "add" || md.bare == "rm") {
                    reportError(CompileError(md.fn.pos, "tên phương thức '" + mn + "' dành riêng cho drive"));
                    continue;
                }
                if (ci.methods.count(mn)) {
                    reportError(CompileError(md.fn.pos, "phương thức '" + mn + "' bị khai báo hai lần trong class '" + c.name + "'"));
                    continue;
                }
                MethodInfo mi;
                mi.def = &md.fn;
                mi.priv = md.priv;
                mi.prot = md.access == 2;
                mi.scope = md.scope;
                mi.bare = md.bare;
                mi.key = c.name + "." + mn;
                ci.methods[mn] = mi;
                guarded([&] { g.registerFn(md.fn, m->id, false, mi.key, ci.id, md.scope); });
            }
            g.classes[c.name] = std::move(ci);
            g.classList.push_back(&g.classes[c.name]);
        }
        for (auto& o : m->objs) {
            if (g.objs.count(o.name)) {
                reportError(CompileError(o.pos, "đối tượng '" + o.name + "' bị khai báo hai lần"));
                continue;
            }
            ObjInfo oi;
            oi.pos = o.pos;
            for (auto& f : o.fields) {
                if (oi.fields.count(f.name)) {
                    reportError(CompileError(f.pos, "trường '" + f.name + "' bị khai báo hai lần trong '" + o.name + "'"));
                    continue;
                }
                oi.fields[f.name] = {g.dataAlloc(g.W), f.priv};
            }
            g.objs[o.name] = std::move(oi);
        }
    }
    // kiểu ghi ở hàm / tham số / trường phải là kiểu có sẵn hoặc tên class
    for (Module* m : mods) {
        for (auto& f : m->funcs)
            guarded([&] {
                g.checkType(f.pos, f.retType);
                for (auto& t : f.paramTypes) g.checkType(f.pos, t);
            });
        for (auto& c : m->classes) {
            for (auto& f : c.fields) guarded([&] { g.checkType(f.pos, f.type); });
            for (auto& md : c.methods)
                guarded([&] {
                    g.checkType(md.fn.pos, md.fn.retType);
                    for (auto& t : md.fn.paramTypes) g.checkType(md.fn.pos, t);
                });
        }
    }
    g.emitMain(mainMod, mods);
    for (ClassInfo* ci : g.classList) g.emitCtor(*ci);
    for (auto& kv : std::map<std::string, FnInfo>(g.fns)) {
        if (!kv.second.defined) throw std::runtime_error("hàm chưa định nghĩa: " + kv.first);
        guarded([&] { g.emitFunction(kv.second, *kv.second.def); });
    }
    g.emitDispatchers();
    if (!allErrors().empty()) return {};  // có lỗi: không tạo file đầu ra
    return buildImage(t, g.as, g.data);
}

// ============================ kiểu dữ liệu ============================
void Gen::checkType(const Pos& p, const std::string& t) {
    static const std::set<std::string> ok = {"", "int", "float", "string", "drive", "short", "char", "bool", "double", "long",
                                             "long double", "void", "obj"};
    if (ok.count(t) || classes.count(t)) return;
    fail(p, "kiểu dữ liệu không hợp lệ: '" + t + "' (không phải kiểu có sẵn hay tên class)");
}

// eax = rt_coerce(eax, code): kiểm tra khoảng giá trị / đổi kiểu khi gán vào biến có kiểu
void Gen::coerceEax(int code) {
    if (!code) return;
    as.push(EAX);
    as.movRI(EAX, code);
    as.push(EAX);
    callRt("rt_coerce", 2);
}

// Giá trị viết thẳng phải khớp kiểu (và nằm trong khoảng của kiểu) ngay lúc biên dịch
void Gen::litCheck(const std::string& type, const Expr& e, const std::string& what) {
    if (!(e.k == EK::Int || e.k == EK::Float || e.k == EK::Str || e.k == EK::Bool)) return;
    int code = typeCode(type);
    bool ok;
    if (type == "string") ok = e.k == EK::Str;
    else if (code >= 1 && code <= 4) ok = e.k == EK::Int;
    else if (code == 5) ok = e.k == EK::Bool;
    else if (code == 6) ok = e.k == EK::Float || e.k == EK::Int;
    else return;  // drive, obj, class: không kiểm tra
    if (!ok) fail(e.pos, "giá trị không khớp kiểu " + type + " của " + what);
    if (e.k == EK::Int && code >= 1 && code <= 3) {
        static const int64_t lo[] = {0, -2147483648LL, -32768, -128}, hi[] = {0, 2147483647LL, 32767, 127};
        if (e.i < lo[code] || e.i > hi[code])
            fail(e.pos, "giá trị " + std::to_string(e.i) + " vượt phạm vi của kiểu " + type + " (" + std::to_string(lo[code]) + " .. " +
                            std::to_string(hi[code]) + ")");
    }
}

// Tính giá trị khởi tạo / gán cho một biến hoặc trường có kiểu `type`; kết quả ở eax
void Gen::emitTyped(const std::string& type, const Expr& e, const std::string& what) {
    litCheck(type, e, what);
    int code = typeCode(type);
    if (code == 6 && e.k == EK::Int) {
        as.leaData(EAX, floatObj((double)e.i));
        return;
    }
    eval(e);
    bool skip = e.k == EK::Nil || (code == 6 && e.k == EK::Float) || (code == 5 && e.k == EK::Bool) ||
                (e.k == EK::Int && code >= 1 && code <= 4 && e.i <= intMax() && e.i >= -intMax() - 1);
    if (code && !skip) coerceEax(code);
}

// ============================ class ============================
// Đối tượng trên heap: [5][id class][số trường] rồi mỗi trường ba từ: [id tên][mã kiểu + 16 nếu private][giá trị]
static std::string parentScope(const std::string& s) {
    size_t k = s.rfind('.');
    return k == std::string::npos ? "" : s.substr(0, k);
}

// Trường đang dùng trong phương thức: tìm ở nhóm hiện tại, rồi lên các nhóm ngoài; nhóm ngoài chỉ cho dùng trường public/protected
// (private chỉ dùng trong đúng nhóm khai báo).
const FieldInfo* Gen::thisField(const std::string& name, const Pos* pos) const {
    if (cx.cls <= 0 || cx.cls > (int)classList.size() || !cx.slots.count("this")) return nullptr;
    const ClassInfo& cl = *classList[cx.cls - 1];
    std::string sc = cx.scope;
    bool own = true;
    const FieldInfo* denied = nullptr;
    while (true) {
        for (auto& f : cl.fields)
            if (f.scope == sc && f.bare == name) {
                if (own || !f.priv || f.prot) return &f;
                denied = &f;
            }
        if (sc.empty()) break;
        sc = parentScope(sc);
        own = false;
    }
    if (denied && pos)
        fail(*pos, "'" + name + "' nằm ở nhóm ngoài" + (denied->scope.empty() ? " (gốc class)" : " '" + denied->scope + "'") +
                       " là private nên không dùng được trong nhóm '" + cx.scope + "'");
    return nullptr;
}

// obj.A.B.x (A, B là tên nhóm) -> đối tượng obj và tên đầy đủ "A.B.x"
const Expr* Gen::stripGroups(const Expr& e, std::string& qname) const {
    qname = e.s;
    const Expr* base = e.a[0].get();
    while (base->k == EK::Field && groupNames.count(base->s) && !base->a.empty()) {
        qname = base->s + "." + qname;
        base = base->a[0].get();
    }
    return base;
}

// ten(args) trong phương thức: gọi phương thức của chính đối tượng này. Nhóm hiện tại dùng được mọi phương thức của nó;
// nhóm ngoài chỉ cho gọi phương thức public/protected (private chỉ gọi trong đúng nhóm khai báo).
bool Gen::selfCall(const Expr& e) {
    if (cx.cls <= 0 || cx.cls > (int)classList.size() || !cx.slots.count("this")) return false;
    const ClassInfo& cl = *classList[cx.cls - 1];
    std::string sc = cx.scope;
    bool own = true;
    const MethodInfo* denied = nullptr;
    while (true) {
        for (auto& kv : cl.methods) {
            const MethodInfo& mi = kv.second;
            if (mi.scope != sc || mi.bare != e.s || mi.def->params.size() != e.a.size() + 1) continue;
            if (own || !mi.priv || mi.prot) {
                as.load(ECX, EBP, cx.slots.at("this"));
                as.push(ECX);
                for (auto& a : e.a) {
                    eval(*a);
                    as.push(EAX);
                }
                as.call(fns.at(mi.key).label);
                as.aluI(A_ADD, ESP, (int32_t)((e.a.size() + 1) * W));
                return true;
            }
            denied = &mi;
        }
        if (sc.empty()) break;
        sc = parentScope(sc);
        own = false;
    }
    if (denied)
        fail(e.pos, "hàm '" + e.s + "' nằm ở nhóm ngoài" + (denied->scope.empty() ? " (gốc class)" : " '" + denied->scope + "'") +
                        " là private nên không gọi được trong nhóm '" + cx.scope + "'");
    return false;
}

bool Gen::isLegacyObj(const Expr& base) const { return base.k == EK::Var && objs.count(base.s); }

Gen::DynF Gen::dynField(const Expr& e, bool forWrite) {
    std::string q;
    const Expr* base = stripGroups(e, q);
    auto v = fieldVis.find(q);
    if (v == fieldVis.end()) fail(e.pos, "không có class nào có trường '" + q + "'");
    bool privileged = cx.isEntry || cx.cls > 0;
    // private: chỉ phương thức của CHÍNH class đó (kiểm tra cuối cùng lúc chạy, so id class của đối tượng với cx.cls)
    if (v->second.second && !v->second.first) {
        bool ok = false, scopeBlocked = false;
        for (auto* c : classList)
            for (auto& f : c->fields) {
                if (f.name != q) continue;
                ok = ok || (cx.cls > 0 && c->id == cx.cls && (f.prot || f.scope == cx.scope));
                scopeBlocked = scopeBlocked || (!f.prot && cx.cls > 0 && c->id == cx.cls && f.scope != cx.scope);
            }
        if (!ok && scopeBlocked) fail(e.pos, "trường private '" + q + "' chỉ truy xuất được trong đúng nhóm khai báo nó");
        if (!ok) fail(e.pos, "trường private/protected '" + q + "' chỉ truy xuất được trong phương thức của chính class đó");
    }
    if (forWrite && !privileged) fail(e.pos, "chỉ entry hoặc phương thức của class mới có quyền sửa trường '" + q + "'");
    return {nameIds.at(q), cx.cls, base};
}

void Gen::evalDynField(const Expr& e) {
    auto f = dynField(e, false);
    eval(*f.base);
    as.push(EAX);
    as.movRI(EAX, f.nameId);
    as.push(EAX);
    as.movRI(EAX, f.access);
    as.push(EAX);
    callRt("rt_getf", 3);
}

void Gen::storeDynField(const Expr& t, const Expr& value) {
    auto f = dynField(t, true);
    eval(*f.base);
    as.push(EAX);
    as.movRI(EAX, f.nameId);
    as.push(EAX);
    eval(value);
    as.push(EAX);
    as.movRI(EAX, f.access);
    as.push(EAX);
    callRt("rt_setf", 4);
}

void Gen::loadThisField(const FieldInfo& f) {
    as.load(ECX, EBP, cx.slots.at("this"));
    as.push(ECX);
    as.movRI(EAX, f.nameId);
    as.push(EAX);
    as.movRI(EAX, cx.cls);
    as.push(EAX);
    callRt("rt_getf", 3);
}

void Gen::storeThisField(const FieldInfo& f) {  // giá trị đang ở eax
    as.movRR(EDX, EAX);
    as.load(ECX, EBP, cx.slots.at("this"));
    as.push(ECX);
    as.movRI(EAX, f.nameId);
    as.push(EAX);
    as.push(EDX);
    as.movRI(EAX, cx.cls);
    as.push(EAX);
    callRt("rt_setf", 4);
}

// Hàm tạo: tạo đối tượng mới, gán giá trị khởi tạo cho từng trường, ra eax
void Gen::emitCtor(ClassInfo& ci) {
    cx = Ctx{};
    cx.mod = ci.mod;
    as.bind(ci.ctorLabel);
    as.push(EBP);
    as.movRR(EBP, ESP);
    as.pushI(0);  // [ebp - W] = đối tượng
    as.movRI(EAX, ci.id);
    as.push(EAX);
    as.movRI(EAX, (int64_t)ci.fields.size());
    as.push(EAX);
    callRt("rt_inst_alloc", 2);
    as.store(EBP, -W, EAX);
    for (size_t i = 0; i < ci.fields.size(); i++) {
        const FieldInfo& f = ci.fields[i];
        int32_t base = (int32_t)((3 + 3 * i) * W);
        guarded([&] {
            if (f.def->init) {
                emitTyped(f.type, *f.def->init, "trường '" + f.name + "'");
            } else if (f.code >= 1 && f.code <= 4) {
                as.movRI(EAX, 1);
            } else if (f.code == 5) {
                as.movRI(EAX, 2);
            } else if (f.code == 6) {
                as.leaData(EAX, floatObj(0));
            } else if (f.type == "string") {
                as.leaData(EAX, strObj(""));
            } else if (f.type == "drive") {
                as.call(fns.at("rt_drive_new").label);
            } else {
                as.movRI(EAX, 0);
            }
        });
        as.load(ECX, EBP, -W);
        as.store(ECX, base + 2 * W, EAX);
        as.movRI(EAX, f.nameId);
        as.store(ECX, base, EAX);
        as.movRI(EAX, f.code + (f.priv ? 16 : 0));
        as.store(ECX, base + W, EAX);
    }
    as.load(EAX, EBP, -W);
    as.movRR(ESP, EBP);
    as.pop(EBP);
    as.ret();
}

std::vector<const ClassInfo*> Gen::classesWith(const std::string& method, size_t nargs) const {
    std::vector<const ClassInfo*> out;
    for (auto* c : classList) {
        auto m = c->methods.find(method);
        if (m != c->methods.end() && m->second.def->params.size() == nargs + 1) out.push_back(c);
    }
    return out;
}

int Gen::dispLabel(const std::string& name, size_t nargs) {
    std::string key = name + "/" + std::to_string(nargs);
    auto it = dispLabels.find(key);
    if (it != dispLabels.end()) return it->second;
    return dispLabels[key] = as.newLabel();
}

// Bộ điều phối: chọn hàm của class tương ứng với đối tượng (this nằm ở tham số đầu tiên) rồi nhảy tới đó
void Gen::emitDispatchers() {
    for (auto& kv : dispLabels) {
        size_t slash = kv.first.rfind('/');
        std::string name = kv.first.substr(0, slash);
        size_t n = (size_t)std::stoul(kv.first.substr(slash + 1));
        as.bind(kv.second);
        as.load(EAX, ESP, (int32_t)(W + n * W));
        as.push(EAX);
        callRt("rt_inst_class", 1);
        int deny = as.newLabel();
        for (auto* c : classesWith(name, n)) {
            int next = as.newLabel();
            as.aluI(A_CMP, EAX, c->id);
            as.jcc(CC_NE, next);
            if (c->methods.at(name).priv) {  // private: người gọi phải là phương thức của chính class này
                as.leaData(ECX, callerCell());
                as.load(ECX, ECX, 0);
                as.aluI(A_CMP, ECX, c->id);
                as.jcc(CC_NE, deny);
            }
            as.jmp(fns.at(c->methods.at(name).key).label);
            as.bind(next);
        }
        as.leaData(EAX, cstr("lỗi: đối tượng không có phương thức '" + name + "'"));
        as.push(EAX);
        callRt("rt_die", 1);
        as.ret();
        as.bind(deny);
        as.leaData(EAX, cstr("lỗi: phương thức private '" + name + "' chỉ gọi được trong phương thức của chính class đó"));
        as.push(EAX);
        callRt("rt_die", 1);
        as.ret();
    }
}

// a.Ten(args): gọi phương thức của class mà đối tượng a thuộc về
void Gen::methodCall(const Expr& e) {
    size_t n = e.a.size() - 1;
    std::string qn;
    const Expr* base = stripGroups(e, qn);
    auto cs = classesWith(qn, n);
    if (cs.empty()) {
        bool named = false;
        for (auto* c : classList) named = named || c->methods.count(qn);
        if (named) fail(e.pos, "phương thức '" + qn + "' không có phiên bản nhận " + std::to_string(n) + " tham số");
        fail(e.pos, "không có phương thức '" + qn + "' (drive chỉ có add và rm; class chỉ có phương thức đã khai báo)");
    }
    {  // private: chỉ gọi được từ phương thức của chính class đó (lúc chạy, bộ điều phối kiểm tra lại)
        bool anyOk = false;
        bool scopeBlocked = false;
        for (auto* c : cs) {
            const MethodInfo& mi = c->methods.at(qn);
            bool ok = !mi.priv || (c->id == cx.cls && (mi.prot || mi.scope == cx.scope));
            scopeBlocked = scopeBlocked || (mi.priv && !mi.prot && c->id == cx.cls && mi.scope != cx.scope);
            anyOk = anyOk || ok;
        }
        if (!anyOk && scopeBlocked)
            fail(e.pos, "phương thức private '" + qn + "' chỉ gọi được trong đúng nhóm khai báo nó");
        if (!anyOk) fail(e.pos, "phương thức private/protected '" + qn + "' chỉ gọi được trong phương thức của chính class đó");
    }
    eval(*base);
    as.push(EAX);
    for (size_t i = 1; i < e.a.size(); i++) {
        eval(*e.a[i]);
        as.push(EAX);
    }
    as.movRI(EAX, cx.cls);
    as.leaData(ECX, callerCell());
    as.store(ECX, 0, EAX);
    as.call(dispLabel(qn, n));
    as.aluI(A_ADD, ESP, (int32_t)((n + 1) * W));
}

// Ten(args) khi không có hàm cùng tên: gọi phương thức đó trên MỌI đối tượng đang tồn tại thuộc class có phương thức này
bool Gen::broadcastCall(const Expr& e) {
    size_t n = e.a.size();
    auto cs = classesWith(e.s, n);
    if (cs.empty()) return false;
    {  // private: chỉ gọi được từ phương thức của chính class đó (lúc chạy, bộ điều phối kiểm tra lại)
        bool anyOk = false;
        for (auto* c : cs) anyOk = anyOk || !c->methods.at(e.s).priv || c->id == cx.cls;
        if (!anyOk) fail(e.pos, "phương thức private '" + e.s + "' chỉ gọi được trong phương thức của chính class đó");
    }
    int top = as.newLabel(), done = as.newLabel(), doCall = as.newLabel(), skip = as.newLabel();
    as.pushI(0);  // [esp] = chỉ số đối tượng đang xét
    as.bind(top);
    as.load(EAX, ESP, 0);
    as.push(EAX);
    callRt("rt_inst_at", 1);  // eax = đối tượng hoặc 0 nếu hết
    as.test(EAX, EAX);
    as.jcc(CC_E, done);
    as.push(EAX);  // [esp] = đối tượng (cũng là tham số this), [esp + W] = chỉ số
    as.load(ECX, EAX, W);
    for (auto* c : cs) {
        if (c->methods.at(e.s).priv && c->id != cx.cls) continue;  // private của class khác: bỏ qua đối tượng đó
        as.aluI(A_CMP, ECX, c->id);
        as.jcc(CC_E, doCall);
    }
    as.jmp(skip);
    as.bind(doCall);
    for (auto& a : e.a) {
        eval(*a);
        as.push(EAX);
    }
    as.movRI(EAX, cx.cls);
    as.leaData(ECX, callerCell());
    as.store(ECX, 0, EAX);
    as.call(dispLabel(e.s, n));
    if (n) as.aluI(A_ADD, ESP, (int32_t)(n * W));
    as.bind(skip);
    as.pop(EAX);
    as.load(EAX, ESP, 0);
    as.aluI(A_ADD, EAX, 1);
    as.store(ESP, 0, EAX);
    as.jmp(top);
    as.bind(done);
    as.aluI(A_ADD, ESP, W);
    as.movRI(EAX, 0);
    return true;
}
