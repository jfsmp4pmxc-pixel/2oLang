// 2oLang web compiler - sinh mã Wasm
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"
#include "wasm.hpp"

static const u32 USER_BASE = 0x100000;
static const u64 TG_INT = 0xFFF9, TG_STR = 0xFFFA, TG_OBJ = 0xFFFC, TG_SPC = 0xFFFD;
static const u64 NILV = TG_SPC << 48, FALSEV = NILV | 1, TRUEV = NILV | 2;
static const i64 INT_MAX48 = (1LL << 47) - 1;

// ---- bảng hàm import từ runtime ("rt") ----
struct RtFn { const char* name; const char* sig; };  // sig: tham số '>' kết quả; l=i64 i=i32 v=void
#define RTLIST(X) \
    X(add, "ll>l") X(sub, "ll>l") X(mul, "ll>l") X(div, "ll>l") X(mod, "ll>l") X(pow, "ll>l") X(cat, "ll>l") \
    X(neg, "l>l") X(len, "l>l") X(element, "l>l") X(cmp, "ll>i") X(icmp, "ll>i") X(truthy, "l>i") X(input_cmp, "ll>i") \
    X(coerce, "li>l") X(index, "ll>l") X(setindex, "lll>l") X(drive_new, ">l") X(drive_push, "ll>l") X(drive_add, "lll>l") \
    X(drive_rm, "ll>l") X(inst_alloc, "i>l") X(inst_class, "l>i") X(inst_at, "i>i") X(getf, "lii>l") X(setf, "lili>l") \
    X(input_line, ">l") X(input_match, "l>l") X(input_key, "l>l") X(msg, "li>l") X(random, "ll>l") X(random0, ">l") \
    X(exit, "l>v") X(die_str, "ii>v") X(init, "i>v") X(con_clear, ">l") X(con_save, ">l") X(con_load, ">l") \
    X(con_size, "i>l") X(cur_pos, "i>l") X(cur_move, "ll>l") X(cur_show, "i>l")
enum RtIdx : u32 {
#define X(n, s) R_##n,
    RTLIST(X)
#undef X
    R_COUNT
};
static const RtFn kRt[] = {
#define X(n, s) {"rt_" #n, s},
    RTLIST(X)
#undef X
};
// hàm trợ giúp nằm trong module
enum HelperIdx : u32 { H_ADD = R_COUNT, H_SUB, H_MUL, H_MOD, H_TRUTHY, H_LT, H_LE, H_GT, H_GE, H_EQ, H_NE, H_COUNT };

struct FuncRec {
    Str sig;  // "params>result"
    Buf locals;  // phần khai báo local (đã mã hoá, gồm số nhóm)
    Code code;
};

struct FnInfo {
    i32 idx = -1;  // chỉ số hàm wasm tuyệt đối
    u32 arity = 0;
    FuncDef* def = nullptr;
    i32 mod = 0, cls = 0;
    Pos pos;
    bool defined = false;
};
struct FieldInfo {
    Str name, type;
    i32 nameId = 0, code = 0;
    bool priv = false;
    ObjField* def = nullptr;
};
struct MethodInfo {
    Str name;
    FuncDef* def = nullptr;
    bool priv = false;
    i32 fn = -1;  // chỉ số vào Gen::fns
};
struct ClassInfo {
    Pos pos;
    Str name;
    i32 id = 0, mod = 0;
    Vec<FieldInfo> fields;
    Vec<MethodInfo> methods;
    u32 meta = 0;  // địa chỉ bảng meta trong data
    i32 ctorFn = -1;  // chỉ số hàm wasm tuyệt đối
};
struct VarInfo { i32 global = 0, code = 0; };
struct LoopCtx { i32 brkDepth, contDepth; bool forever; };

static i32 typeCode(Str t) {
    if (seq(t, "int")) return 1;
    if (seq(t, "short")) return 2;
    if (seq(t, "char")) return 3;
    if (seq(t, "long")) return 4;
    if (seq(t, "bool")) return 5;
    if (seq(t, "float") || seq(t, "double") || seq(t, "long double")) return 6;
    return 0;
}
static i64 boxInt(i64 x) { return (i64)((TG_INT << 48) | ((u64)x & ((1ULL << 48) - 1))); }
static i64 boxPtr(u64 tag, u32 p) { return (i64)((tag << 48) | p); }
static i64 boxDouble(double d) { u64 v; __builtin_memcpy(&v, &d, 8); return (i64)v; }

struct Gen {
    // ---- thông tin toàn cục ----
    Vec<FuncRec*> funcs;  // chỉ số tuyệt đối = R_COUNT + vị trí
    Buf data;
    SMap strPool;
    Vec<FnInfo> fns;
    SMap fnMap;
    SMap vars;   // "g:name" / "mod:name" -> chỉ số vào varList
    Vec<VarInfo> varList;
    u32 nGlobals = 0;
    SMap objs;   // tên obj -> chỉ số objList
    Vec<SMap*> objFields;  // tên trường -> global*2 + priv
    SMap classMap;
    Vec<ClassInfo*> classList;
    SMap nameIds, fieldVisPub, fieldVisPriv;
    SMap dispMap;  // "tên/n" -> chỉ số wasm tuyệt đối
    Vec<Str> dispName;
    Vec<u32> dispN;
    Vec<i32> dispFnIdx;
    Vec<Vec<i32>*> deps;  // theo module id
    Vec<Str> modPath;
    u32 nMods = 0;
    Vec<Str> fileNames;
    bool abort = false;

    // ---- ngữ cảnh hàm đang sinh ----
    struct Ctx {
        bool isEntry = false;
        i32 mod = 0, cls = 0;
        Str retType;
        SMap slots;
        Vec<LoopCtx> loops;
        i32 depth = 0;
        u32 nparams = 0, nextI64 = 0, i32Used = 0;
        Code* c = nullptr;
    } cx;
    Code& c() { return *cx.c; }

    static const u32 NI32 = 24;
    u32 i64base() const { return cx.nparams + NI32; }
    u32 newI64() { return i64base() + cx.nextI64++; }
    u32 newI32() {
        if (cx.i32Used >= NI32) { fail(Pos{}, S("quá nhiều lệnh gọi lồng nhau")); return 0; }
        return cx.nparams + cx.i32Used++;
    }

    void fail(Pos p, Str m) {
        if (abort) return;
        report(p, m);
        abort = true;
    }
    void fail(Pos p, const char* m) { fail(p, S(m)); }
    void nilv() { c().i64c((i64)NILV); }

    // ================= data =================
    u32 dataAlloc(u32 n) {
        while (data.n & 7) data.b(0);
        u32 off = data.n;
        for (u32 i = 0; i < (n ? n : 1); i++) data.b(0);
        return off;
    }
    void put32(u32 off, u32 v) { for (int i = 0; i < 4; i++) data.d[off + i] = (u8)(v >> (8 * i)); }
    u32 strAddr(Str s) {  // địa chỉ tuyệt đối của chuỗi [u32 len][bytes][0]
        if (i32* p = strPool.find(s)) return (u32)*p;
        u32 off = dataAlloc(4 + s.n + 1);
        put32(off, s.n);
        mcopy(data.d + off + 4, s.p, s.n);
        strPool.set(sdup(s), (i32)(USER_BASE + off));
        return USER_BASE + off;
    }
    void strConst(Str s) { c().i64c(boxPtr(TG_STR, strAddr(s))); }

    // ================= hàm =================
    u32 sigType(Str sig);  // định nghĩa ở dưới (type table)
    Vec<Str> types;
    u32 typeIdx(Str sig) {
        for (u32 i = 0; i < types.n; i++)
            if (seq(types[i], sig)) return i;
        types.push(sdup(sig));
        return types.n - 1;
    }
    i32 newFunc(Str sig) {
        FuncRec* f = mk<FuncRec>();
        f->sig = sdup(sig);
        funcs.push(f);
        return (i32)(R_COUNT + funcs.n - 1);
    }
    FuncRec* rec(i32 abs) { return funcs[abs - R_COUNT]; }
    Str sigOf(u32 nparams) {
        Buf b;
        for (u32 i = 0; i < nparams; i++) b.b('l');
        b.b('>');
        b.b('l');
        return b.view();
    }
    void call(u32 idx) { c().call(idx); }
    void callRt(RtIdx r) { c().call(r); }

    // ================= hàm trợ giúp trong module =================
    void isTag(Code& k, u32 local, u64 tag) {  // (local >> 48) == tag
        k.lget(local); k.i64c(48); k.op(I64_SHR_U); k.i64c((i64)tag); k.op(I64_EQ);
    }
    void isDbl(Code& k, u32 local) {  // (local >> 48) <u 0xFFF9
        k.lget(local); k.i64c(48); k.op(I64_SHR_U); k.i64c((i64)TG_INT); k.op(I64_LT_U);
    }
    void sext(Code& k, u32 local) { k.lget(local); k.i64c(16); k.op(I64_SHL); k.i64c(16); k.op(I64_SHR_S); }
    void boxFromI64(Code& k) {  // i64 nguyên đã biết nằm trong 48-bit trên stack -> boxed
        k.i64c((i64)((1ULL << 48) - 1)); k.op(I64_AND); k.i64c((i64)(TG_INT << 48)); k.op(I64_OR);
    }
    void buildHelpers() {
        // thứ tự phải khớp enum HelperIdx
        u8 arOp[3] = {I64_ADD, I64_SUB, I64_MUL};
        u8 fOp[3] = {F64_ADD, F64_SUB, F64_MUL};
        u32 rtf[3] = {R_add, R_sub, R_mul};
        for (int k = 0; k < 3; k++) {
            i32 fi = newFunc(S("ll>l"));
            FuncRec* f = rec(fi);
            Code& x = f->code;
            // local 2=x 3=y 4=r (i64)
            isTag(x, 0, TG_INT); isTag(x, 1, TG_INT); x.op(I32_AND);
            x.if_(VT_I64);
            sext(x, 0); x.lset(2); sext(x, 1); x.lset(3);
            if (k == 2) {
                x.lget(2); x.i64c(1LL << 31); x.op(I64_ADD); x.i64c(1LL << 32); x.op(I64_LT_U);
                x.lget(3); x.i64c(1LL << 31); x.op(I64_ADD); x.i64c(1LL << 32); x.op(I64_LT_U);
                x.op(I32_AND);
                x.if_(VT_I64);
            }
            x.lget(2); x.lget(3); x.op(arOp[k]); x.ltee(4);
            x.i64c(1LL << 47); x.op(I64_ADD); x.i64c(1LL << 48); x.op(I64_LT_U);
            x.if_(VT_I64);
            x.lget(4); boxFromI64(x);
            x.else_();
            x.lget(0); x.lget(1); x.call(rtf[k]);
            x.end();
            if (k == 2) { x.else_(); x.lget(0); x.lget(1); x.call(rtf[k]); x.end(); }
            x.else_();
            isDbl(x, 0); isDbl(x, 1); x.op(I32_AND);
            x.if_(VT_I64);
            x.lget(0); x.op(F64_REINT_I64); x.lget(1); x.op(F64_REINT_I64); x.op(fOp[k]); x.op(I64_REINT_F64);
            x.else_();
            x.lget(0); x.lget(1); x.call(rtf[k]);
            x.end();
            x.end();
            x.end();
            f->locals.uleb(1); f->locals.uleb(3); f->locals.b(VT_I64);
        }
        {  // mod
            i32 fi = newFunc(S("ll>l"));
            FuncRec* f = rec(fi);
            Code& x = f->code;
            isTag(x, 0, TG_INT); isTag(x, 1, TG_INT); x.op(I32_AND);
            x.if_(VT_I64);
            sext(x, 1); x.ltee(3); x.op(I64_EQZ);
            x.if_(VT_I64);
            x.lget(0); x.lget(1); x.call(R_mod);
            x.else_();
            sext(x, 0); x.lget(3); x.op(I64_REM_S); boxFromI64(x);
            x.end();
            x.else_();
            x.lget(0); x.lget(1); x.call(R_mod);
            x.end();
            x.end();
            f->locals.uleb(1); f->locals.uleb(2); f->locals.b(VT_I64);
        }
        {  // truthy
            i32 fi = newFunc(S("l>i"));
            FuncRec* f = rec(fi);
            Code& x = f->code;
            isTag(x, 0, TG_INT);
            x.if_(VT_I32);
            x.lget(0); x.i64c(16); x.op(I64_SHL); x.i64c(0); x.op(I64_NE);
            x.else_();
            x.lget(0); x.i64c((i64)TRUEV); x.op(I64_EQ);
            x.if_(VT_I32);
            x.i32c(1);
            x.else_();
            x.lget(0); x.i64c((i64)FALSEV); x.op(I64_EQ); x.lget(0); x.i64c((i64)NILV); x.op(I64_EQ); x.op(I32_OR);
            x.if_(VT_I32);
            x.i32c(0);
            x.else_();
            x.lget(0); x.call(R_truthy);
            x.end();
            x.end();
            x.end();
            x.end();
        }
        u8 iOp[6] = {I64_LT_S, I64_LE_S, I64_GT_S, I64_GE_S, I64_EQ, I64_NE};
        u8 dOp[6] = {F64_LT, F64_LE, F64_GT, F64_GE, F64_EQ, F64_NE};
        for (int k = 0; k < 6; k++) {
            i32 fi = newFunc(S("ll>i"));
            FuncRec* f = rec(fi);
            Code& x = f->code;
            isTag(x, 0, TG_INT); isTag(x, 1, TG_INT); x.op(I32_AND);
            x.if_(VT_I32);
            x.lget(0); x.i64c(16); x.op(I64_SHL); x.lget(1); x.i64c(16); x.op(I64_SHL); x.op(iOp[k]);
            x.else_();
            isDbl(x, 0); isDbl(x, 1); x.op(I32_AND);
            x.if_(VT_I32);
            x.lget(0); x.op(F64_REINT_I64); x.lget(1); x.op(F64_REINT_I64); x.op(dOp[k]);
            x.else_();
            x.lget(0); x.lget(1); x.call(R_cmp);
            cmpToCond(x, k);
            x.end();
            x.end();
            x.end();
            // sig đổi: kết quả i32 -> ghi lại ở bảng type (sigOf cho helper so sánh là "ll>i")
        }
    }
    // kết quả rt_cmp (i32 trên stack) -> điều kiện theo toán tử k: 0 lt,1 le,2 gt,3 ge,4 eq,5 ne
    void cmpToCond(Code& x, int k) {
        switch (k) {
            case 0: x.i32c(-1); x.op(I32_EQ); break;
            case 1: x.i32c(1); x.op(I32_ADD); x.i32c(1); x.op(I32_LE_U); break;
            case 2: x.i32c(1); x.op(I32_EQ); break;
            case 3: x.i32c(1); x.op(I32_LE_U); break;
            case 4: x.op(I32_EQZ); break;
            case 5: x.i32c(0); x.op(I32_NE); break;
        }
    }

    // ================= khai báo =================
    i32 registerFn(FuncDef* f, i32 mod, Str key, i32 cls) {
        Str nm = key.n ? key : f->name;
        if (!key.n && startsWith(f->name, "rt_")) {
            M m;
            m << "tên hàm '" << f->name << "' bắt đầu bằng rt_ là phần dành riêng cho runtime";
            fail(f->pos, m.str());
            return -1;
        }
        if (i32* p = fnMap.find(nm)) {
            if (fns[*p].defined) {
                M m;
                m << "hàm '" << f->name << "' đã được định nghĩa ở " << posStr(fns[*p].pos);
                fail(f->pos, m.str());
                return -1;
            }
        }
        FnInfo fi;
        fi.idx = newFunc(sigOf(f->params.n));
        fi.arity = f->params.n;
        fi.def = f;
        fi.mod = mod;
        fi.cls = cls;
        fi.pos = f->pos;
        fi.defined = true;
        fns.push(fi);
        fnMap.set(sdup(nm), (i32)fns.n - 1);
        return (i32)fns.n - 1;
    }
    Str posStr(Pos p) {
        M m;
        m << (p.file >= 0 && (u32)p.file < fileNames.n ? fileNames[p.file] : S("?")) << ":" << p.line << ":" << p.col;
        return m.str();
    }

    // Thứ tự tìm biến: cục bộ -> var của file -> global -> var của file import. 0: không có, 1: tìm thấy, 2: mơ hồ
    Str ambigList;
    i32 keyLookup(i32 mod, Str name) {
        M m;
        m << mod << ":" << name;
        i32* p = vars.find(m.str());
        return p ? *p : -1;
    }
    i32 globalLookup(Str name) {
        M m;
        m << "g:" << name;
        i32* p = vars.find(m.str());
        return p ? *p : -1;
    }
    // trả vào `out` chỉ số varList
    int resolveGlobal(Str name, i32* out, bool wantAmbig = false) {
        i32 v = keyLookup(cx.mod, name);
        if (v < 0) v = globalLookup(name);
        if (v >= 0) { *out = v; return 1; }
        Vec<i32> queue;
        queue.push(cx.mod);
        Vec<u8> seen;
        for (u32 i = 0; i < nMods + 1; i++) seen.push(0);
        seen[cx.mod] = 1;
        Vec<i32> found, foundMod;
        for (u32 qi = 0; qi < queue.n; qi++) {
            if ((u32)queue[qi] >= deps.n || !deps[queue[qi]]) continue;
            Vec<i32>& d = *deps[queue[qi]];
            for (u32 j = 0; j < d.n; j++) {
                i32 ch = d[j];
                if (seen[ch]) continue;
                seen[ch] = 1;
                queue.push(ch);
                i32 cv = keyLookup(ch, name);
                if (cv >= 0) { found.push(cv); foundMod.push(ch); }
            }
        }
        if (!found.n) return 0;
        if (found.n > 1) {
            if (wantAmbig) {
                M m;
                for (u32 i = 0; i < found.n; i++) {
                    if (i) m << ", ";
                    m << (foundMod[i] < (i32)modPath.n ? modPath[foundMod[i]] : S("?"));
                }
                ambigList = sdup(m.str());
            }
            return 2;
        }
        *out = found[0];
        return 1;
    }

    FieldInfo* thisField(Str name) {
        if (cx.cls <= 0 || cx.cls > (i32)classList.n || !cx.slots.has(S("this"))) return nullptr;
        ClassInfo* ci = classList[cx.cls - 1];
        for (u32 i = 0; i < ci->fields.n; i++)
            if (seq(ci->fields[i].name, name)) return &ci->fields[i];
        return nullptr;
    }
    i32 thisFieldIdx(FieldInfo* f) { ClassInfo* ci = classList[cx.cls - 1]; return (i32)(f - ci->fields.d); }

    // ================= biến =================
    enum VK { VK_NONE, VK_LOCAL, VK_GLOBAL, VK_THISFIELD, VK_ERR };
    struct VRef { VK k = VK_NONE; u32 idx = 0; i32 code = 0; FieldInfo* f = nullptr; };
    VRef lookupVar(Expr* e) {
        VRef r;
        if (i32* p = cx.slots.find(e->s)) { r.k = VK_LOCAL; r.idx = (u32)*p; return r; }
        if (FieldInfo* tf = thisField(e->s)) { r.k = VK_THISFIELD; r.f = tf; r.idx = (u32)thisFieldIdx(tf); r.code = tf->code; return r; }
        i32 v;
        int found = resolveGlobal(e->s, &v, true);
        if (found == 2) {
            M m;
            m << "biến '" << e->s << "' mơ hồ: được khai báo trong nhiều file import (" << ambigList << "); hãy đổi tên một trong số đó";
            fail(e->pos, m.str());
            r.k = VK_ERR;
            return r;
        }
        if (!found) {
            M m;
            if (objs.has(e->s)) m << "'" << e->s << "' là đối tượng, hãy truy xuất trường: " << e->s << ".ten_truong";
            else m << "biến '" << e->s << "' chưa được khai báo";
            fail(e->pos, m.str());
            r.k = VK_ERR;
            return r;
        }
        r.k = VK_GLOBAL;
        r.idx = (u32)varList[v].global;
        r.code = varList[v].code;
        return r;
    }
    void loadThis() { c().lget((u32)*cx.slots.find(S("this"))); }
    void evalVar(Expr* e) {
        VRef r = lookupVar(e);
        switch (r.k) {
            case VK_LOCAL: c().lget(r.idx); break;
            case VK_GLOBAL: c().gget(r.idx); break;
            case VK_THISFIELD: loadThis(); c().wrap(); c().load64(8 + 8 * r.idx); break;
            default: nilv();
        }
    }
    void coerceTop(i32 code) {
        if (!code) return;
        c().i32c(code);
        callRt(R_coerce);
    }

    // ================= kiểu =================
    void checkType(Pos p, Str t) {
        if (!t.n) return;
        static const char* ok[] = {"int", "float", "string", "drive", "short", "char", "bool", "double", "long", "long double", "void", "obj", nullptr};
        if (inList(ok, t) || classMap.has(t)) return;
        M m;
        m << "kiểu dữ liệu không hợp lệ: '" << t << "' (không phải kiểu có sẵn hay tên class)";
        fail(p, m.str());
    }
    void litCheck(Str type, Expr* e, Str what) {
        if (!(e->k == E_Int || e->k == E_Float || e->k == E_Str || e->k == E_Bool)) return;
        i32 code = typeCode(type);
        bool ok;
        if (seq(type, "string")) ok = e->k == E_Str;
        else if (code >= 1 && code <= 4) ok = e->k == E_Int;
        else if (code == 5) ok = e->k == E_Bool;
        else if (code == 6) ok = e->k == E_Float || e->k == E_Int;
        else return;
        if (!ok) {
            M m;
            m << "giá trị không khớp kiểu " << type << " của " << what;
            fail(e->pos, m.str());
            return;
        }
        if (e->k == E_Int && code >= 1 && code <= 3) {
            static const i64 lo[] = {0, -2147483648LL, -32768, -128}, hi[] = {0, 2147483647LL, 32767, 127};
            if (e->i < lo[code] || e->i > hi[code]) {
                M m;
                m << "giá trị " << (i64)e->i << " vượt phạm vi của kiểu " << type << " (" << (i64)lo[code] << " .. " << (i64)hi[code] << ")";
                fail(e->pos, m.str());
            }
        }
    }
    void emitTyped(Str type, Expr* e, Str what) {
        litCheck(type, e, what);
        if (abort) { nilv(); return; }
        i32 code = typeCode(type);
        if (code == 6 && e->k == E_Int) { c().i64c(boxDouble((double)e->i)); return; }
        eval(e);
        bool skip = e->k == E_Nil || (code == 6 && e->k == E_Float) || (code == 5 && e->k == E_Bool) ||
                    (e->k == E_Int && code >= 1 && code <= 4 && e->i <= INT_MAX48 && e->i >= -INT_MAX48 - 1);
        if (code && !skip) coerceTop(code);
    }

    // ================= class / trường =================
    bool isLegacyObj(Expr* b) { return b->k == E_Var && objs.has(b->s); }
    // legacy obj: trả global index hoặc -1
    i32 objField(Expr* e, bool forWrite) {
        Expr* base = e->a[0];
        if (base->k != E_Var) { fail(e->pos, S("chỉ truy xuất được trường của đối tượng đã khai báo bằng obj")); return -1; }
        i32* o = objs.find(base->s);
        if (!o) {
            M m;
            m << "'" << base->s << "' không phải là đối tượng (obj)";
            fail(base->pos, m.str());
            return -1;
        }
        i32* f = objFields[*o]->find(e->s);
        if (!f) {
            M m;
            m << "đối tượng '" << base->s << "' không có trường '" << e->s << "'";
            fail(e->pos, m.str());
            return -1;
        }
        bool priv = *f & 1;
        if (priv && !cx.isEntry) {
            M m;
            m << "trường private '" << base->s << "." << e->s << "' chỉ truy xuất được trong entry";
            fail(e->pos, m.str());
            return -1;
        }
        if (forWrite && !cx.isEntry) {
            M m;
            m << "chỉ entry mới có quyền sửa trường '" << base->s << "." << e->s << "'";
            fail(e->pos, m.str());
            return -1;
        }
        return *f >> 1;
    }
    // trả nameId (>0) hoặc 0 khi lỗi; access qua out
    i32 dynField(Expr* e, bool forWrite, i32* access) {
        i32* id = nameIds.find(e->s);
        if (!id) {
            M m;
            m << "không có class nào có trường '" << e->s << "'";
            fail(e->pos, m.str());
            return 0;
        }
        bool pub = fieldVisPub.has(e->s), priv = fieldVisPriv.has(e->s);
        bool privileged = cx.isEntry || cx.cls > 0;
        if (priv && !pub && !privileged) {
            M m;
            m << "trường private '" << e->s << "' chỉ truy xuất được trong entry hoặc trong phương thức của class";
            fail(e->pos, m.str());
            return 0;
        }
        if (forWrite && !privileged) {
            M m;
            m << "chỉ entry hoặc phương thức của class mới có quyền sửa trường '" << e->s << "'";
            fail(e->pos, m.str());
            return 0;
        }
        *access = privileged ? 1 : 0;
        return *id;
    }
    ClassInfo* classWith(Str method, u32 nargs, Vec<ClassInfo*>* all) {
        ClassInfo* first = nullptr;
        for (u32 i = 0; i < classList.n; i++) {
            ClassInfo* ci = classList[i];
            for (u32 j = 0; j < ci->methods.n; j++)
                if (seq(ci->methods[j].name, method) && ci->methods[j].def->params.n == nargs + 1) {
                    if (!first) first = ci;
                    if (all) all->push(ci);
                }
        }
        return first;
    }
    MethodInfo* methodOf(ClassInfo* ci, Str name) {
        for (u32 j = 0; j < ci->methods.n; j++)
            if (seq(ci->methods[j].name, name)) return &ci->methods[j];
        return nullptr;
    }
    i32 dispFn(Str name, u32 n) {
        M m;
        m << name << "/" << n;
        if (i32* p = dispMap.find(m.str())) return *p;
        i32 fi = newFunc(sigOf(n + 1));
        dispMap.set(sdup(m.str()), fi);
        dispName.push(sdup(name));
        dispN.push(n);
        dispFnIdx.push(fi);
        return fi;
    }
    bool privCheck(Expr* e, Vec<ClassInfo*>& cs) {
        bool privileged = cx.isEntry || cx.cls > 0;
        if (privileged) return true;
        bool anyPub = false;
        for (u32 i = 0; i < cs.n; i++) anyPub = anyPub || !methodOf(cs[i], e->s)->priv;
        if (!anyPub) {
            M m;
            m << "phương thức private '" << e->s << "' chỉ gọi được trong entry hoặc trong phương thức của class";
            fail(e->pos, m.str());
            return false;
        }
        return true;
    }
    void methodCall(Expr* e) {
        u32 n = e->a.n - 1;
        Vec<ClassInfo*> cs;
        classWith(e->s, n, &cs);
        if (!cs.n) {
            bool named = false;
            for (u32 i = 0; i < classList.n; i++) named = named || methodOf(classList[i], e->s);
            M m;
            if (named) m << "phương thức '" << e->s << "' không có phiên bản nhận " << n << " tham số";
            else m << "không có phương thức '" << e->s << "' (drive chỉ có add và rm; class chỉ có phương thức đã khai báo)";
            fail(e->pos, m.str());
            nilv();
            return;
        }
        if (!privCheck(e, cs)) { nilv(); return; }
        for (u32 i = 0; i < e->a.n; i++) eval(e->a[i]);
        call((u32)dispFn(e->s, n));
    }
    bool broadcastCall(Expr* e) {
        u32 n = e->a.n;
        Vec<ClassInfo*> cs;
        classWith(e->s, n, &cs);
        if (!cs.n) return false;
        if (!privCheck(e, cs)) { nilv(); return true; }
        u32 idx = newI32(), ptr = newI32(), cid = newI32();
        Code& k = c();
        k.i32c(0); k.lset(idx);
        k.block(); cx.depth++;
        k.loop(); cx.depth++;
        k.lget(idx); callRt(R_inst_at); k.ltee(ptr); k.op(I32_EQZ); k.brIf(1);
        k.lget(ptr); k.load32(0); k.load32(0); k.lset(cid);
        for (u32 i = 0; i < cs.n; i++) {
            k.lget(cid); k.i32c(cs[i]->id); k.op(I32_EQ);
            if (i) k.op(I32_OR);
        }
        k.if_(); cx.depth++;
        k.i64c((i64)(TG_OBJ << 48)); k.lget(ptr); k.ext_u(); k.op(I64_OR);
        for (u32 i = 0; i < e->a.n; i++) eval(e->a[i]);
        call((u32)dispFn(e->s, n));
        k.drop();
        k.end(); cx.depth--;
        k.lget(idx); k.i32c(1); k.op(I32_ADD); k.lset(idx);
        k.br(0);
        k.end(); cx.depth--;
        k.end(); cx.depth--;
        nilv();
        return true;
    }

    // ================= biểu thức =================
    void eval(Expr* e);
    void cond(Expr* e);
    void evalCall(Expr* e);
    void evalBinary(Expr* e);
    void boolFromCond(Expr* e) {  // giá trị bool của một biểu thức điều kiện
        c().i64c((i64)TRUEV);
        c().i64c((i64)FALSEV);
        cond(e);
        c().select();
    }
    static bool isCmpStr(Str s) { return seq(s, "==") || seq(s, "!=") || seq(s, "<") || seq(s, ">") || seq(s, "<=") || seq(s, ">="); }
    static int cmpIdx(Str s) { return seq(s, "<") ? 0 : seq(s, "<=") ? 1 : seq(s, ">") ? 2 : seq(s, ">=") ? 3 : seq(s, "==") ? 4 : 5; }
    static bool isInputBare(Expr* x) { return x->k == E_Input && x->a.n == 0; }

    // ================= câu lệnh =================
    void emitBlock(Block& b);
    void emitStmt(Stmt* s);
    void emitIfChain(Stmt* s, u32 i, bool shared, u32 lineLocal);
    void emitDeclInit(Stmt* d, i32 mod, bool global);
    void collectAssigned(Block& b, Vec<Str>& out, SMap& seen) {
        for (u32 i = 0; i < b.s.n; i++) {
            Stmt* s = b.s[i];
            if (s->k == S_Assign && s->target->k == E_Var && !seen.has(s->target->s)) {
                seen.set(s->target->s, 1);
                out.push(s->target->s);
            }
            if (s->k == S_If)
                for (u32 j = 0; j < s->blocks.n; j++) collectAssigned(*s->blocks[j], out, seen);
            if (s->k == S_While || s->k == S_Nested) collectAssigned(s->body, out, seen);
        }
    }
    void setupLocals(Block& body) {
        Vec<Str> locals;
        SMap seen;
        collectAssigned(body, locals, seen);
        for (u32 i = 0; i < locals.n; i++) {
            Str name = locals[i];
            if (cx.slots.has(name)) continue;
            if (cx.cls > 0 && thisField(name)) continue;
            i32 g;
            Expr tmp;
            if (resolveGlobal(name, &g)) continue;
            u32 li = newI64();
            cx.slots.set(name, (i32)li);
            c().i64c((i64)NILV);
            c().lset(li);
        }
    }
    void beginFn(FuncRec* f, i32 mod, i32 cls, bool entry, Str ret, u32 nparams) {
        cx = Ctx();
        cx.isEntry = entry;
        cx.mod = mod;
        cx.cls = cls;
        cx.retType = ret;
        cx.nparams = nparams;
        cx.c = &f->code;
        abort = false;
    }
    void finishFn(FuncRec* f) {
        f->locals.uleb(2);
        f->locals.uleb(NI32);
        f->locals.b(VT_I32);
        f->locals.uleb(cx.nextI64);
        f->locals.b(VT_I64);
        c().end();
    }
    void emitFunction(FnInfo& fi) {
        FuncDef* f = fi.def;
        FuncRec* r = rec(fi.idx);
        beginFn(r, fi.mod, fi.cls, false, f->retType, f->params.n);
        for (u32 j = 0; j < f->params.n; j++) {
            if (cx.slots.has(f->params[j])) {
                M m;
                m << "tham số '" << f->params[j] << "' bị trùng tên";
                report(f->pos, m.str());
                continue;
            }
            cx.slots.set(f->params[j], (i32)j);
        }
        setupLocals(f->body);
        emitBlock(f->body);
        nilv();
        finishFn(r);
    }
    void emitCtor(ClassInfo* ci) {
        FuncRec* r = rec(ci->ctorFn);
        beginFn(r, ci->mod, 0, false, Str{"", 0}, 0);
        u32 obj = newI64();
        c().i32c((i32)(USER_BASE + ci->meta));
        callRt(R_inst_alloc);
        c().lset(obj);
        for (u32 i = 0; i < ci->fields.n; i++) {
            FieldInfo& f = ci->fields[i];
            abort = false;
            c().lget(obj); c().wrap();
            if (f.def->init) {
                M w;
                w << "trường '" << f.name << "'";
                emitTyped(f.type, f.def->init, w.str());
            } else if (f.code >= 1 && f.code <= 4) c().i64c(boxInt(0));
            else if (f.code == 5) c().i64c((i64)FALSEV);
            else if (f.code == 6) c().i64c(boxDouble(0));
            else if (seq(f.type, "string")) strConst(S(""));
            else if (seq(f.type, "drive")) callRt(R_drive_new);
            else nilv();
            c().store64(8 + 8 * i);
        }
        c().lget(obj);
        finishFn(r);
    }
    void emitDispatchers() {
        for (u32 k = 0; k < dispFnIdx.n; k++) {  // dispFn có thể thêm khi đang sinh: vòng lặp theo số hiện tại
            FuncRec* r = rec(dispFnIdx[k]);
            u32 n = dispN[k];
            Str name = dispName[k];
            cx = Ctx();
            cx.nparams = n + 1;
            cx.c = &r->code;
            c().lget(0);
            callRt(R_inst_class);
            c().lset(cx.nparams);  // i32 local đầu
            cx.i32Used = 1;
            for (u32 i = 0; i < classList.n; i++) {
                ClassInfo* ci = classList[i];
                MethodInfo* mi = methodOf(ci, name);
                if (!mi || mi->def->params.n != n + 1) continue;
                c().lget(cx.nparams); c().i32c(ci->id); c().op(I32_EQ);
                c().if_();
                for (u32 p = 0; p <= n; p++) c().lget(p);
                call((u32)fns[mi->fn].idx);
                c().ret();
                c().end();
            }
            M m;
            m << "lỗi: đối tượng không có phương thức '" << name << "'";
            u32 addr = strAddr(m.str());
            c().i32c((i32)(addr + 4)); c().i32c((i32)m.str().n);
            callRt(R_die_str);
            nilv();
            finishFn(r);
        }
    }
};
