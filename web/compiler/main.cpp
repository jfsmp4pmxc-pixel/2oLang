// 2oLang web compiler - điểm vào: nạp file (#import), biên dịch sang Wasm, xuất lỗi
// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend.hpp"
#include "gen2.hpp"

struct SrcFile { Str name, src; };
static Vec<SrcFile> g_table;
static Vec<Str> g_names;  // theo id file
static Vec<Str> g_srcs;
static Vec<Module*> g_order;
static Vec<Str> g_stack;
static Vec<Str> g_loadedKey;
static Vec<Module*> g_loadedMod;
static Buf g_outWasm, g_outErr;

static Str canon(Str p) {
    Vec<Str> segs;
    u32 i = 0;
    bool abs = p.n && p.p[0] == '/';
    while (i <= p.n) {
        u32 j = i;
        while (j < p.n && p.p[j] != '/') j++;
        Str seg{p.p + i, j - i};
        if (seg.n == 0 || seq(seg, ".")) {}
        else if (seq(seg, "..") && segs.n && !seq(segs.back(), "..")) segs.pop();
        else segs.push(seg);
        i = j + 1;
    }
    Buf b;
    if (abs) b.b('/');
    for (u32 k = 0; k < segs.n; k++) {
        if (k) b.b('/');
        b.str(segs[k]);
    }
    return sdup(b.view());
}
static Str dirOf(Str p) {
    for (u32 i = p.n; i > 0; i--)
        if (p.p[i - 1] == '/') return Str{p.p, i - 1};
    return Str{"", 0};
}
static bool readFile(Str path, Str* out) {
    Str k = canon(path);
    for (u32 i = 0; i < g_table.n; i++)
        if (seq(canon(g_table[i].name), k)) { *out = g_table[i].src; return true; }
    return false;
}
static i32 registerFile(Str name) {
    g_names.push(sdup(name));
    return (i32)g_names.n - 1;
}

static Module* load(Str path, Pos from, bool isMain, bool emb);

static Module* loadLib(Str name, Pos from) {
    M p;
    p << "<Lib>/" << name << ".2o";
    Str tmp;
    if (readFile(p.str(), &tmp)) return load(sdup(p.str()), from, false, true);
    M all;
    bool first = true;
    for (u32 i = 0; i < g_table.n; i++)
        if (startsWith(g_table[i].name, "<Lib>/")) {
            Str n = g_table[i].name;
            n.p += 6;
            n.n -= 6;
            if (n.n > 3) n.n -= 3;
            if (!first) all << ", ";
            first = false;
            all << n;
        }
    M m;
    m << "không tìm thấy thư viện <" << name << ">";
    if (!first) m << ". Thư viện có sẵn: " << all.str();
    report(from, m.str());
    return nullptr;
}

static bool hasDep(Module* m, i32 id) {
    for (u32 i = 0; i < m->depIds.n; i++)
        if (m->depIds[i] == id) return true;
    return false;
}

static Module* load(Str path, Pos from, bool isMain, bool emb) {
    Str key = emb ? path : canon(path);
    for (u32 i = 0; i < g_stack.n; i++)
        if (seq(g_stack[i], key)) {
            M m;
            m << "#import vòng tròn: " << path;
            report(from, m.str());
            return nullptr;
        }
    for (u32 i = 0; i < g_loadedKey.n; i++)
        if (seq(g_loadedKey[i], key)) return g_loadedMod[i];
    Str src;
    if (!readFile(path, &src)) {
        M m;
        m << "không tìm thấy file import: " << path;
        report(from, m.str());
        return nullptr;
    }
    i32 id = registerFile(path);
    g_srcs.push(src);
    g_stack.push(key);
    Vec<Token> toks;
    Lexer lx;
    lx.s = src;
    lx.file = id;
    lx.run(toks);
    Module* m = mk<Module>();
    Parser ps(toks);
    ps.parseModule(*m);
    m->id = id;
    m->path = sdup(path);
    for (u32 i = 0; i < m->imports.n; i++) {
        ImportDecl imp = m->imports[i];
        Module* child;
        if (imp.lib) child = loadLib(imp.path, imp.pos);
        else {
            Str p = imp.path;
            M cand;
            Str d = dirOf(path);
            if (d.n) cand << d << "/";
            cand << p;
            Str cs = sdup(cand.str()), tmp;
            if (!(p.n && p.p[0] == '/') && !readFile(cs, &tmp)) cs = p;
            else if (p.n && p.p[0] == '/') cs = p;
            child = load(cs, imp.pos, false, false);
        }
        if (child && !hasDep(m, child->id)) m->depIds.push(child->id);
    }
    g_stack.pop();
    g_loadedKey.push(key);
    g_loadedMod.push(m);
    g_order.push(m);
    return m;
}

static void writeErrors() {
    // sắp xếp ổn định theo (file, dòng, cột)
    for (u32 i = 1; i < g_errs.n; i++) {
        Err e = g_errs[i];
        u32 j = i;
        auto less = [](const Err& a, const Err& b) {
            if (a.pos.file != b.pos.file) return a.pos.file < b.pos.file;
            if (a.pos.line != b.pos.line) return a.pos.line < b.pos.line;
            return a.pos.col < b.pos.col;
        };
        while (j > 0 && less(e, g_errs[j - 1])) { g_errs[j] = g_errs[j - 1]; j--; }
        g_errs[j] = e;
    }
    g_outErr.dec(g_errs.n);
    g_outErr.b('\n');
    for (u32 i = 0; i < g_errs.n && i < 100; i++) {
        Err& e = g_errs[i];
        Str f = (u32)e.pos.file < g_names.n ? g_names[e.pos.file] : S("?");
        g_outErr.str(f); g_outErr.b('\t');
        g_outErr.dec(e.pos.line); g_outErr.b('\t');
        g_outErr.dec(e.pos.col); g_outErr.b('\t');
        g_outErr.str(e.msg); g_outErr.b('\n');
    }
}

static void resetAll() {
    arenaReset();
    g_errs = Vec<Err>();
    g_table = Vec<SrcFile>();
    g_names = Vec<Str>();
    g_srcs = Vec<Str>();
    g_order = Vec<Module*>();
    g_stack = Vec<Str>();
    g_loadedKey = Vec<Str>();
    g_loadedMod = Vec<Module*>();
    g_outWasm = Buf();
    g_outErr = Buf();
}

EXPORT void c_begin() { resetAll(); }
EXPORT u8* c_alloc(u32 n) { return (u8*)amalloc(n ? n : 1); }
EXPORT void c_add_file(const char* name, u32 nlen, const char* src, u32 slen_) {
    g_table.push(SrcFile{Str{name, nlen}, Str{src, slen_}});
}
// trả 1 nếu biên dịch thành công (c_wasm_* có dữ liệu), 0 nếu có lỗi (c_err_* có dữ liệu)
EXPORT i32 c_compile(const char* mainName, u32 nlen) {
    Str mn{mainName, nlen};
    Module* mm = load(mn, Pos{0, 0, 0}, true, false);
    if (!mm) {
        report(Pos{0, 0, 0}, "không đọc được file chính");
        writeErrors();
        return 0;
    }
    if (g_errs.n) { writeErrors(); return 0; }  // lỗi cú pháp: dừng trước khi sinh mã
    bool ok = false;
    g_outWasm = generate(g_order, g_names, &ok);
    if (!ok) { writeErrors(); return 0; }
    return 1;
}
EXPORT const u8* c_wasm_ptr() { return g_outWasm.d; }
EXPORT u32 c_wasm_len() { return g_outWasm.n; }
EXPORT const u8* c_err_ptr() { return g_outErr.d; }
EXPORT u32 c_err_len() { return g_outErr.n; }
