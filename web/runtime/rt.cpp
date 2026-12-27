// 2oLang web runtime (freestanding C++ -> wasm32). Giá trị là NaN-boxed u64.
// SPDX-License-Identifier: GPL-3.0-or-later
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;
typedef int i32;
typedef u64 V;

#define IMP(n) __attribute__((import_module("env"), import_name(n)))
#define EXP extern "C" __attribute__((visibility("default"), used))

extern "C" {
IMP("write") void h_write(i32 fd, u32 p, u32 n);
IMP("read_line") i32 h_read_line(u32 p, u32 cap);
IMP("read_key") i32 h_read_key(u32 p, u32 cap, u32 explen);
IMP("cursor_pos") void h_cursor_pos(u32 p);
IMP("console_size") void h_console_size(u32 p);
IMP("exit") void h_exit(i32 code);
IMP("random") double h_random();
IMP("pow") double h_pow(double, double);
}

static const u64 TAG_INT = 0xFFF9, TAG_STR = 0xFFFA, TAG_DRV = 0xFFFB, TAG_OBJ = 0xFFFC, TAG_SPC = 0xFFFD;
static const V NIL = TAG_SPC << 48, VFALSE = (TAG_SPC << 48) | 1, VTRUE = (TAG_SPC << 48) | 2;
static const i64 INTMAX = (1LL << 47) - 1, INTMIN = -(1LL << 47);
static const u64 M48 = (1ULL << 48) - 1;

static inline u32 tagOf(V v) { return (u32)(v >> 48); }
static inline double D(V v) { double d; __builtin_memcpy(&d, &v, 8); return d; }
static inline V fromD(double d) { if (d != d) return 0x7FF8000000000000ULL; V v; __builtin_memcpy(&v, &d, 8); return v; }
static inline V mkInt(i64 x) { if (x > INTMAX || x < INTMIN) return fromD((double)x); return (TAG_INT << 48) | ((u64)x & M48); }
static inline i64 I(V v) { return (i64)(v << 16) >> 16; }
static inline u32 P(V v) { return (u32)v; }
static inline V mkPtr(u64 tag, u32 p) { return (tag << 48) | p; }
static inline V mkBool(bool b) { return b ? VTRUE : VFALSE; }
// 0 nil, 1 int, 2 float, 3 string, 4 drive, 5 bool, 6 object
static inline int typeOf(V v) {
    u32 t = tagOf(v);
    if (t < TAG_INT) return 2;
    switch (t) {
        case 0xFFF9: return 1;
        case 0xFFFA: return 3;
        case 0xFFFB: return 4;
        case 0xFFFC: return 6;
        default: return (v & 0xFFFF) == 0 ? 0 : 5;
    }
}

// ---------------- bộ nhớ ----------------
static u32 g_hp = 0, g_hend = 0;
static void flushOut();
static void dieMsg(const char* m, u32 n);
static u32 slen0(const char* s) { u32 n = 0; while (s[n]) n++; return n; }
static void die(const char* m) { dieMsg(m, slen0(m)); }
static u8* alloc(u32 n) {
    n = (n + 7) & ~7u;
    if (g_hp + n > g_hend) {
        u32 need = g_hp + n - g_hend;
        u32 pages = (need + 65535) / 65536;
        if (pages < 64) pages = 64;
        if (__builtin_wasm_memory_grow(0, pages) == (u32)-1) {
            pages = (need + 65535) / 65536;
            if (__builtin_wasm_memory_grow(0, pages) == (u32)-1) die("lỗi: hết bộ nhớ");
        }
        g_hend += pages * 65536;
    }
    u8* p = (u8*)(u64)g_hp;
    g_hp += n;
    return p;
}
EXP void rt_init(u32 heapStart) {
    g_hp = (heapStart + 7) & ~7u;
    g_hend = (u32)__builtin_wasm_memory_size(0) * 65536u;
}

// ---------------- xuất ----------------
static u8 g_out[16384];
static u32 g_outn = 0;
static u8* g_log = 0;
static u32 g_logn = 0;
static V g_saved = NIL;
static const u32 LOGCAP = 1048576;
static void flushOut() {
    if (g_outn) { h_write(1, (u32)(u64)g_out, g_outn); g_outn = 0; }
}
static void rawOut(const u8* p, u32 n) {
    while (n) {
        u32 k = 16384 - g_outn;
        if (k > n) k = n;
        __builtin_memcpy(g_out + g_outn, p, k);
        g_outn += k; p += k; n -= k;
        if (g_outn == 16384) flushOut();
    }
}
static void logOut(const u8* p, u32 n) {
    if (!g_log) { g_log = alloc(LOGCAP); g_logn = 0; }
    if (n > LOGCAP / 2) { u32 s = n - LOGCAP / 2; p += s; n -= s; }
    if (g_logn + n > LOGCAP) { u32 drop = LOGCAP / 2; __builtin_memmove(g_log, g_log + drop, g_logn - drop); g_logn -= drop; }
    __builtin_memcpy(g_log + g_logn, p, n);
    g_logn += n;
}
static void out(const u8* p, u32 n) { rawOut(p, n); logOut(p, n); }
static void dieMsg(const char* m, u32 n) {
    flushOut();
    h_write(2, (u32)(u64)m, n);
    h_write(2, (u32)(u64)"\n", 1);
    h_exit(1);
    __builtin_trap();
}
EXP void rt_die_str(u32 p, u32 n) { dieMsg((const char*)(u64)p, n); }
EXP void rt_flush() { flushOut(); }
EXP void rt_exit(V v) {
    flushOut();
    i32 c = 0;
    if (typeOf(v) == 1) c = (i32)I(v);
    h_exit(c);
    __builtin_trap();
}

// ---------------- chuỗi ----------------
static inline u32 slen(V s) { return *(u32*)(u64)P(s); }
static inline u8* sdata(V s) { return (u8*)(u64)P(s) + 4; }
static V strNew(u32 n) {
    u8* p = alloc(n + 5);
    *(u32*)p = n;
    p[4 + n] = 0;
    return mkPtr(TAG_STR, (u32)(u64)p);
}
static V strFrom(const u8* d, u32 n) {
    V s = strNew(n);
    __builtin_memcpy(sdata(s), d, n);
    return s;
}
static V cs(const char* c) { return strFrom((const u8*)c, slen0(c)); }
static V scat(V a, V b) {
    u32 la = slen(a), lb = slen(b);
    V r = strNew(la + lb);
    __builtin_memcpy(sdata(r), sdata(a), la);
    __builtin_memcpy(sdata(r) + la, sdata(b), lb);
    return r;
}
static V itoa(i64 x) {
    char t[24];
    int k = 0;
    bool neg = x < 0;
    u64 u = neg ? (u64)0 - (u64)x : (u64)x;
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) t[k++] = '-';
    V s = strNew(k);
    for (int i = 0; i < k; i++) sdata(s)[i] = (u8)t[k - 1 - i];
    return s;
}

// ---------------- số thực -> chuỗi (thuật toán giống bản native) ----------------
static V ffmt(double v, bool neg, int nfrac) {
    double fl = __builtin_floor(v);
    double hid = __builtin_floor(fl / 1e9);
    i64 hi = (i64)hid;
    i64 lo = (i64)(fl - hid * 1e9);
    u8 buf[64];
    buf[0] = '0';
    int pos = 1;
    auto putn = [&](i64 x, int pad) {
        char t[24]; int k = 0;
        do { t[k++] = (char)('0' + x % 10); x /= 10; } while (x);
        while (k < pad) t[k++] = '0';
        while (k) buf[pos++] = (u8)t[--k];
    };
    if (hi > 0) { putn(hi, 0); putn(lo, 9); } else putn(lo, 0);
    int ni = pos - 1;
    double fr = v - fl;
    for (int k = 0; k <= nfrac; k++) {
        fr = fr * 10;
        double dd = __builtin_floor(fr);
        int dg = (int)dd;
        if (dg > 9) dg = 9;
        if (dg < 0) dg = 0;
        buf[pos + k] = (u8)(48 + dg);
        fr = fr - dd;
    }
    int look = 1 + ni + nfrac;
    if (buf[look] >= 53) {
        int j = look - 1;
        while (j >= 0) {
            if (buf[j] == 57) { buf[j] = 48; j--; }
            else { buf[j]++; break; }
        }
    }
    int s0 = buf[0] == 49 ? 0 : 1;
    int nf = nfrac;
    while (nf > 0 && buf[ni + nf] == 48) nf--;
    int fc = nf == 0 ? 1 : nf;
    u32 total = (neg ? 1 : 0) + (ni + 1 - s0) + 1 + fc;
    V s = strNew(total);
    u8* d = sdata(s);
    int q = 0;
    if (neg) d[q++] = '-';
    __builtin_memcpy(d + q, buf + s0, ni + 1 - s0);
    q += ni + 1 - s0;
    d[q++] = '.';
    if (nf == 0) d[q] = '0';
    else __builtin_memcpy(d + q, buf + 1 + ni, nf);
    return s;
}
static V ftoa(double x) {
    if (x != x) return cs("nan");
    bool neg = false;
    if (x < 0) { neg = true; x = 0 - x; }
    double bigT = 1e15, smallT = 1.0 / 1000000;
    bool big = x >= bigT;
    bool small = x > 0 && x < smallT;
    if (!big && !small) return ffmt(x, neg, 15);
    int e = 0;
    if (big) {
        while (!(x <= 10) && e < 400) { x = x / 10; e++; }
        if (e >= 400) return cs(neg ? "-inf" : "inf");
    } else {
        while (x < 1 && e < 400) { x = x * 10; e++; }
    }
    V m = ffmt(x, neg, 9);
    m = scat(m, cs(big ? "e+" : "e-"));
    return scat(m, itoa(e));
}
static V tostr(V v) {
    switch (typeOf(v)) {
        case 0: return cs("nil");
        case 1: return itoa(I(v));
        case 2: return ftoa(D(v));
        case 3: return v;
        case 5: return cs(v == VTRUE ? "true" : "false");
        case 6: return cs("<object>");
    }
    u32* d = (u32*)(u64)P(v);
    u32 n = d[0];
    V r = cs("[");
    for (u32 i = 0; i < n; i++) {
        if (i) r = scat(r, cs(", "));
        r = scat(r, tostr(((V*)(u64)d[2])[i]));
    }
    return scat(r, cs("]"));
}
EXP V rt_tostr(V v) { return tostr(v); }

// ---------------- số học ----------------
static bool tonum(V v, double* o) {
    int t = typeOf(v);
    if (t == 1) { *o = (double)I(v); return true; }
    if (t == 2) { *o = D(v); return true; }
    return false;
}
static void numerr() { die("lỗi: phép toán không hợp lệ với kiểu dữ liệu này"); }
static V mulint(i64 x, i64 y) {
    double d = (double)x * (double)y;
    if (d > 9.0e18 || d < -9.0e18) return fromD(d);
    return mkInt((i64)((u64)x * (u64)y));
}
static V arith(int op, V a, V b) {
    if (typeOf(a) == 1 && typeOf(b) == 1) {
        i64 x = I(a), y = I(b);
        if (op == 0) return mkInt(x + y);
        if (op == 1) return mkInt(x - y);
        if (op == 2) return mulint(x, y);
        if (y == 0) die("lỗi: chia cho 0");
        if (x % y == 0) return mkInt(x / y);
    }
    double x, y;
    if (!tonum(a, &x)) numerr();
    if (!tonum(b, &y)) numerr();
    if (op == 3 && y == 0) die("lỗi: chia cho 0");
    double r = op == 0 ? x + y : op == 1 ? x - y : op == 2 ? x * y : x / y;
    return fromD(r);
}
EXP V rt_cat(V a, V b) { return scat(tostr(a), tostr(b)); }
EXP V rt_add(V a, V b) {
    if (typeOf(a) == 3 || typeOf(b) == 3) return rt_cat(a, b);
    return arith(0, a, b);
}
EXP V rt_sub(V a, V b) { return arith(1, a, b); }
EXP V rt_mul(V a, V b) { return arith(2, a, b); }
EXP V rt_div(V a, V b) { return arith(3, a, b); }
EXP V rt_mod(V a, V b) {
    if (typeOf(a) == 1 && typeOf(b) == 1) {
        i64 y = I(b);
        if (y == 0) die("lỗi: chia cho 0 (phép %)");
        return mkInt(I(a) % y);
    }
    double x, y;
    if (!tonum(a, &x)) numerr();
    if (!tonum(b, &y)) numerr();
    if (y == 0) die("lỗi: chia cho 0 (phép %)");
    return fromD(x - __builtin_floor(x / y) * y);
}
EXP V rt_neg(V v) {
    int t = typeOf(v);
    if (t == 1) return mkInt(-I(v));
    if (t == 2) return fromD(0 - D(v));
    numerr();
    return NIL;
}
EXP V rt_pow(V a, V b) {
    if (typeOf(a) == 1 && typeOf(b) == 1) {
        i64 y = I(b);
        if (y >= 0 && y <= 1100) {
            V r = mkInt(1);
            for (i64 i = 0; i < y; i++) r = arith(2, r, a);
            return r;
        }
    }
    double x, y;
    if (!tonum(a, &x)) numerr();
    if (!tonum(b, &y)) numerr();
    bool odd = false, neg = false;
    if (x == 0) {
        if (y == 0) return mkInt(1);
        if (y < 0) die("lỗi: chia cho 0 (luỹ thừa âm của 0)");
        return fromD(0.0);
    }
    if (x < 0) {
        if (__builtin_floor(y) != y) die("lỗi: luỹ thừa của số âm với số mũ không nguyên");
        double h = __builtin_floor(y / 2) * 2;
        if (h != y) odd = true;
        neg = true;
        x = 0 - x;
    }
    double r = h_pow(x, y);
    if (neg && odd) r = 0 - r;
    return fromD(r);
}

// ---------------- so sánh ----------------
static int fcmp(double a, double b) {
    if (a != a || b != b) return 2 + 1;  // không so sánh được
    return a == b ? 0 : a < b ? -1 : 1;
}
static int cmp(V a, V b) {
    int ta = typeOf(a), tb = typeOf(b);
    if (ta == 1 && tb == 1) { i64 x = I(a), y = I(b); return x < y ? -1 : x > y ? 1 : 0; }
    if ((ta == 1 || ta == 2) && (tb == 1 || tb == 2)) {
        double x, y;
        tonum(a, &x); tonum(b, &y);
        int c = fcmp(x, y);
        return c == 3 ? 2 : c;
    }
    if (ta == 0 && tb == 0) return 0;
    if (ta == 6 && tb == 6) return a == b ? 0 : 2;
    if (ta == 5 && tb == 5) return a < b ? -1 : a > b ? 1 : 0;
    if (ta == 3 && tb == 3) {
        u32 la = slen(a), lb = slen(b), n = la < lb ? la : lb;
        u8 *da = sdata(a), *db = sdata(b);
        for (u32 i = 0; i < n; i++) {
            if (da[i] < db[i]) return -1;
            if (da[i] > db[i]) return 1;
        }
        return la < lb ? -1 : la > lb ? 1 : 0;
    }
    if (ta == 4 && tb == 4) {
        u32 *x = (u32*)(u64)P(a), *y = (u32*)(u64)P(b);
        if (x[0] != y[0]) return 2;
        V *ia = (V*)(u64)x[2], *ib = (V*)(u64)y[2];
        for (u32 i = 0; i < x[0]; i++) {
            int c = cmp(ia[i], ib[i]);
            if (c != 0) return c;
        }
        return 0;
    }
    return 2;
}
EXP i32 rt_cmp(V a, V b) { return cmp(a, b); }
EXP i32 rt_truthy(V v) {
    switch (typeOf(v)) {
        case 0: return 0;
        case 1: return I(v) != 0;
        case 2: return D(v) != 0;
        case 3: return slen(v) != 0;
        case 4: return ((u32*)(u64)P(v))[0] != 0;
        case 6: return 1;
    }
    return v == VTRUE;
}

// ---------------- kiểu có kiểu: rt_coerce ----------------
static void coerr(int code) {
    if (code == 1) die("lỗi: giá trị không phải số nguyên hoặc vượt phạm vi của kiểu int");
    if (code == 2) die("lỗi: giá trị không phải số nguyên hoặc vượt phạm vi của kiểu short");
    if (code == 3) die("lỗi: giá trị không phải số nguyên hoặc vượt phạm vi của kiểu char");
    if (code == 4) die("lỗi: giá trị không phải số nguyên hợp lệ cho kiểu long");
    die("lỗi: giá trị không phải là số (kiểu float / double)");
}
EXP V rt_coerce(V v, i32 code) {
    if (v == NIL) return v;
    if (code == 5) return mkBool(rt_truthy(v));
    int t = typeOf(v);
    if (code == 6) {
        if (t == 2) return v;
        if (t == 1) return fromD((double)I(v));
        coerr(code);
    }
    if (t != 1 && t != 2) coerr(code);
    if (code == 4) {
        if (t == 1) return v;
        double x = __builtin_trunc(D(v));
        if (x != x) coerr(code);
        if (x > (double)INTMAX) return fromD(x);
        if (x < (double)(-INTMAX)) return fromD(x);
        return mkInt((i64)x);
    }
    i64 hi = 2147483647, lo = -2147483648LL;
    if (code == 2) { hi = 32767; lo = -32768; }
    if (code == 3) { hi = 127; lo = -128; }
    i64 x;
    if (t == 1) x = I(v);
    else {
        double d = __builtin_trunc(D(v));
        if (d != d || d > (double)hi || d < (double)lo) coerr(code);
        x = (i64)d;
    }
    if (x > hi || x < lo) coerr(code);
    return mkInt(x);
}

// ---------------- độ dài, chỉ số, drive ----------------
static inline u32 clen(u8 b) { return b < 128 ? 1 : b < 224 ? 2 : b < 240 ? 3 : 4; }
static u32 nchars(V s) {
    u8* d = sdata(s);
    u32 n = slen(s), i = 0, c = 0;
    while (i < n) { i += clen(d[i]); c++; }
    return c;
}
EXP V rt_len(V v) {
    switch (typeOf(v)) {
        case 3: return mkInt(nchars(v));
        case 4: return mkInt(((u32*)(u64)P(v))[0]);
        case 0: return mkInt(0);
    }
    return mkInt(nchars(tostr(v)));
}
EXP V rt_element(V v) {
    if (typeOf(v) == 4) return mkInt(((u32*)(u64)P(v))[0]);
    return rt_len(v);
}
EXP V rt_drive_new() {
    u32* p = (u32*)alloc(16);
    p[0] = 0; p[1] = 4;
    p[2] = (u32)(u64)alloc(32);
    return mkPtr(TAG_DRV, (u32)(u64)p);
}
static u32* chkDrive(V d) {
    if (typeOf(d) != 4) die("lỗi: giá trị này không phải là drive");
    return (u32*)(u64)P(d);
}
EXP V rt_drive_push(V d, V v) {
    u32* h = chkDrive(d);
    u32 n = h[0];
    if (n == h[1]) {
        u32 cap = h[1] * 2;
        V* ni = (V*)alloc(cap * 8);
        __builtin_memcpy(ni, (V*)(u64)h[2], n * 8);
        h[1] = cap;
        h[2] = (u32)(u64)ni;
    }
    ((V*)(u64)h[2])[n] = v;
    h[0] = n + 1;
    return d;
}
EXP V rt_drive_add(V d, V v, V pos) {
    u32* h = chkDrive(d);
    i64 n = h[0], p = n + 1;
    if (pos != NIL) {
        if (typeOf(pos) != 1) die("lỗi: vị trí chèn vào drive phải là số nguyên");
        p = I(pos);
    }
    if (p < 1 || p > n + 1) die("lỗi: vị trí chèn vào drive nằm ngoài phạm vi");
    rt_drive_push(d, v);
    V* items = (V*)(u64)h[2];
    for (i64 i = n; i > p - 1; i--) items[i] = items[i - 1];
    items[p - 1] = v;
    return d;
}
EXP V rt_drive_rm(V d, V x) {
    u32* h = chkDrive(d);
    i64 n = h[0], idx = -1;
    V* items = (V*)(u64)h[2];
    if (typeOf(x) == 1) {
        idx = I(x) - 1;
        if (idx < 0 || idx >= n) die("lỗi: số thứ tự phần tử cần xoá nằm ngoài drive");
    } else {
        for (i64 i = 0; i < n && idx < 0; i++)
            if (cmp(items[i], x) == 0) idx = i;
    }
    if (idx >= 0) {
        for (i64 i = idx; i < n - 1; i++) items[i] = items[i + 1];
        h[0] = (u32)(n - 1);
    }
    return d;
}
EXP V rt_index(V d, V k) {
    int t = typeOf(d);
    if (typeOf(k) != 1) die("lỗi: chỉ số phải là số nguyên");
    i64 i = I(k);
    if (t == 4) {
        u32* h = (u32*)(u64)P(d);
        if (i < 1 || i > (i64)h[0]) die("lỗi: chỉ số nằm ngoài phạm vi drive");
        return ((V*)(u64)h[2])[i - 1];
    }
    if (t == 3) {
        if (i < 1) die("lỗi: chỉ số nằm ngoài phạm vi chuỗi");
        u8* da = sdata(d);
        u32 n = slen(d), p = 0;
        i64 j = i - 1;
        while (j > 0 && p < n) { p += clen(da[p]); j--; }
        if (p >= n) die("lỗi: chỉ số nằm ngoài phạm vi chuỗi");
        u32 c = clen(da[p]);
        if (p + c > n) c = n - p;
        return strFrom(da + p, c);
    }
    die("lỗi: chỉ truy xuất phần tử [ ] cho drive hoặc chuỗi");
    return NIL;
}
EXP V rt_setindex(V d, V k, V v) {
    u32* h = chkDrive(d);
    if (typeOf(k) != 1) die("lỗi: chỉ số phải là số nguyên");
    i64 i = I(k), n = h[0];
    if (i == n + 1) { rt_drive_push(d, v); return v; }
    if (i < 1 || i > n) die("lỗi: chỉ số nằm ngoài phạm vi drive");
    ((V*)(u64)h[2])[i - 1] = v;
    return v;
}

// ---------------- đối tượng (class) ----------------
// instance: [u32 meta][u32 pad] rồi giá trị trường tại +8 + 8*i
// meta: [u32 classId][u32 nfields] rồi mỗi trường [u32 nameId][u32 code | priv << 8]
static u32 *g_insts = 0, g_ninst = 0, g_capinst = 0;
EXP V rt_inst_alloc(u32 meta) {
    u32 nf = ((u32*)(u64)meta)[1];
    u32* p = (u32*)alloc(8 + 8 * nf);
    p[0] = meta;
    V* f = (V*)(p + 2);
    for (u32 i = 0; i < nf; i++) f[i] = NIL;
    if (g_ninst == g_capinst) {
        u32 nc = g_capinst ? g_capinst * 2 : 64;
        u32* ni = (u32*)alloc(nc * 4);
        if (g_ninst) __builtin_memcpy(ni, g_insts, g_ninst * 4);
        g_insts = ni;
        g_capinst = nc;
    }
    g_insts[g_ninst++] = (u32)(u64)p;
    return mkPtr(TAG_OBJ, (u32)(u64)p);
}
EXP i32 rt_inst_class(V v) {
    if (typeOf(v) != 6) die("lỗi: giá trị này không phải là đối tượng (class)");
    return (i32)((u32*)(u64)*(u32*)(u64)P(v))[0];
}
EXP u32 rt_inst_at(u32 idx) { return idx < g_ninst ? g_insts[idx] : 0; }
static V* findf(V o, u32 id, u32 access, u32* code) {
    rt_inst_class(o);
    u32* inst = (u32*)(u64)P(o);
    u32* meta = (u32*)(u64)inst[0];
    u32 n = meta[1];
    for (u32 i = 0; i < n; i++)
        if (meta[2 + 2 * i] == id) {
            u32 m = meta[3 + 2 * i];
            if (access == 0 && (m >> 8)) die("lỗi: trường private chỉ truy xuất được trong entry hoặc phương thức của class");
            *code = m & 0xFF;
            return (V*)(inst + 2) + i;
        }
    die("lỗi: đối tượng không có trường này");
    return 0;
}
EXP V rt_getf(V o, u32 id, u32 access) { u32 c; return *findf(o, id, access, &c); }
EXP V rt_setf(V o, u32 id, V v, u32 access) {
    u32 c;
    V* f = findf(o, id, access, &c);
    if (c > 0) v = rt_coerce(v, (i32)c);
    *f = v;
    return v;
}

// ---------------- nhập ----------------
static V mkLine(u8* buf, u32 n) { return strFrom(buf, n); }
EXP V rt_input_line() {
    flushOut();
    static u8 buf[4096];
    i32 n = h_read_line((u32)(u64)buf, 4095);
    if (n < 0) return NIL;
    if (n > 0 && buf[n - 1] == 13) n--;
    return mkLine(buf, (u32)n);
}
EXP V rt_input_match(V v) { return mkBool(cmp(rt_input_line(), tostr(v)) == 0); }
EXP i32 rt_input_cmp(V line, V v) { return cmp(line, tostr(v)) == 0; }
EXP V rt_input_key(V seq) {
    flushOut();
    u8 got[16];
    u32 el = slen(seq);
    i32 n = h_read_key((u32)(u64)got, 16, el);
    if (n < 0 || (u32)n != el) return VFALSE;
    for (u32 i = 0; i < el; i++)
        if (got[i] != sdata(seq)[i]) return VFALSE;
    return VTRUE;
}
static V str2num(V s) {
    u32 n = slen(s), i = 0;
    u8* d = sdata(s);
    bool neg = false;
    if (n > 0 && d[0] == '-') { neg = true; i = 1; }
    if (i >= n) return NIL;
    i64 m = 0;
    int k = 0, cnt = 0;
    bool dot = false;
    for (; i < n; i++) {
        u8 c = d[i];
        if (c == '.') { if (dot) return NIL; dot = true; }
        else {
            if (c < '0' || c > '9') return NIL;
            if (++cnt > 17) return NIL;
            m = m * 10 + (c - '0');
            if (dot) k++;
        }
    }
    if (cnt == 0) return NIL;
    if (!dot) return mkInt(neg ? -m : m);
    double x = (double)m, den = 1;
    for (int j = 0; j < k; j++) den = den * 10;
    x = x / den;
    if (neg) x = 0 - x;
    return fromD(x);
}
EXP i32 rt_icmp(V a, V b) {
    int ta = typeOf(a), tb = typeOf(b);
    if (ta == 3 && (tb == 1 || tb == 2)) { V na = str2num(a); if (na == NIL) return 2; return cmp(na, b); }
    if (tb == 3 && (ta == 1 || ta == 2)) { V nb = str2num(b); if (nb == NIL) return 2; return cmp(a, nb); }
    return cmp(a, b);
}

// ---------------- xuất: msg, màu ----------------
EXP V rt_msg(V v, i32 color) {
    V s = tostr(v);
    if (color) {
        char t[16];
        u32 k = 0;
        t[k++] = 27; t[k++] = '[';
        if (color >= 100) t[k++] = (char)('0' + color / 100);
        t[k++] = (char)('0' + (color / 10) % 10);
        t[k++] = (char)('0' + color % 10);
        t[k++] = 'm';
        out((u8*)t, k);
    }
    out(sdata(s), slen(s));
    if (color) out((const u8*)"\x1b[0m", 4);
    return NIL;
}

// ---------------- ngẫu nhiên ----------------
EXP V rt_random(V a, V b) {
    if (typeOf(a) != 1 || typeOf(b) != 1) die("lỗi: random(a to b) cần hai số nguyên");
    i64 x = I(a), y = I(b);
    if (x > y) { i64 t = x; x = y; y = t; }
    i64 r = x + (i64)(h_random() * (double)(y - x + 1));
    if (r > y) r = y;
    return mkInt(r);
}
EXP V rt_random0() { return fromD(h_random()); }

// ---------------- console ----------------
EXP V rt_con_clear() {
    rawOut((const u8*)"\x1b[H\x1b[2J\x1b[3J", 11);
    g_logn = 0;
    return NIL;
}
EXP V rt_con_save() {
    g_saved = strFrom(g_log, g_log ? g_logn : 0);
    return NIL;
}
EXP V rt_con_load() {
    if (g_saved != NIL) out(sdata(g_saved), slen(g_saved));
    return NIL;
}
static V pair(u32 y, u32 x, i32 w) {
    if (w == 3) return mkInt(y);
    if (w == 5) return mkInt(x);
    V d = rt_drive_new();
    rt_drive_push(d, mkInt(y));
    rt_drive_push(d, mkInt(x));
    return d;
}
EXP V rt_cur_pos(i32 w) {
    flushOut();
    u32 r[2] = {0, 0};
    h_cursor_pos((u32)(u64)r);
    return pair(r[0], r[1], w);
}
EXP V rt_con_size(i32 w) {
    flushOut();
    u32 r[2] = {0, 0};
    h_console_size((u32)(u64)r);
    return pair(r[0], r[1], w);
}
EXP V rt_cur_move(V y, V x) {
    if (typeOf(y) != 1 || typeOf(x) != 1) die("lỗi: system.cursor.move(y, x) cần hai số nguyên");
    V s = scat(scat(scat(cs("\x1b["), itoa(I(y))), scat(cs(";"), itoa(I(x)))), cs("H"));
    rawOut(sdata(s), slen(s));
    return NIL;
}
EXP V rt_cur_show(i32 show) {
    if (show) rawOut((const u8*)"\x1b[?25h", 6);
    else rawOut((const u8*)"\x1b[?25l", 6);
    return NIL;
}
