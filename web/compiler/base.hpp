// 2oLang web compiler - nền tảng freestanding (không cần libc/libc++), chạy được cả trên Wasm lẫn native để test.
// Copyright (C) 2026 những người đóng góp 2oLang. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed long long i64;
typedef int i32;

#ifdef __wasm__
#define EXPORT extern "C" __attribute__((visibility("default"), used))
#else
#define EXPORT extern "C"
#endif

// ---------------- bộ nhớ: arena bump, giải phóng một lượt sau mỗi lần biên dịch ----------------
#ifdef __wasm__
extern "C" u8 __heap_base;
static u8* g_arenaBase = nullptr;
static u32 g_arenaUsed = 0, g_arenaCap = 0;
static inline void arenaInit() {
    if (!g_arenaBase) {
        g_arenaBase = (u8*)(((u32)&__heap_base + 15) & ~15u);
        g_arenaCap = (u32)__builtin_wasm_memory_size(0) * 65536u - (u32)g_arenaBase;
    }
}
static inline void arenaReset() { arenaInit(); g_arenaUsed = 0; }
static void* amalloc(u32 n) {
    arenaInit();
    n = (n + 7) & ~7u;
    if (g_arenaUsed + n > g_arenaCap) {
        u32 need = g_arenaUsed + n - g_arenaCap;
        u32 pages = (need + 65535) / 65536 + 16;
        if (__builtin_wasm_memory_grow(0, pages) == (u32)-1) __builtin_trap();
        g_arenaCap += pages * 65536;
    }
    void* p = g_arenaBase + g_arenaUsed;
    g_arenaUsed += n;
    return p;
}
#else
#include <cstdlib>
#include <cstring>
static u8* g_arenaBase = nullptr;
static size_t g_arenaUsed = 0, g_arenaCap = 0;
static inline void arenaReset() {
    if (!g_arenaBase) {
        g_arenaCap = (size_t)1 << 30;
        g_arenaBase = (u8*)malloc(g_arenaCap);
    }
    g_arenaUsed = 0;
}
static void* amalloc(u32 n) {
    if (!g_arenaBase) arenaReset();
    n = (n + 7) & ~7u;
    if (g_arenaUsed + n > g_arenaCap) abort();
    void* p = g_arenaBase + g_arenaUsed;
    g_arenaUsed += n;
    return p;
}
#endif

static inline void mcopy(void* d, const void* s, u32 n) { __builtin_memcpy(d, s, n); }
static inline void mzero(void* d, u32 n) { __builtin_memset(d, 0, n); }

template <class T>
static inline T* mk() {
    T* p = (T*)amalloc(sizeof(T));
    *p = T();
    return p;
}

// ---------------- vector cho kiểu POD ----------------
template <class T>
struct Vec {
    T* d = nullptr;
    u32 n = 0, cap = 0;
    void push(const T& v) {
        if (n == cap) {
            u32 nc = cap ? cap * 2 : 4;
            T* nd = (T*)amalloc(nc * sizeof(T));
            if (n) mcopy(nd, d, n * sizeof(T));
            d = nd;
            cap = nc;
        }
        d[n++] = v;
    }
    T& operator[](u32 i) { return d[i]; }
    const T& operator[](u32 i) const { return d[i]; }
    T& back() { return d[n - 1]; }
    void pop() { n--; }
    bool empty() const { return n == 0; }
    void clear() { n = 0; }
    T* begin() { return d; }
    T* end() { return d + n; }
};

// ---------------- chuỗi (view, không sở hữu) ----------------
struct Str {
    const char* p = nullptr;
    u32 n = 0;
};
static inline u32 slen(const char* s) {
    u32 n = 0;
    while (s[n]) n++;
    return n;
}
static inline Str S(const char* lit) { return Str{lit, slen(lit)}; }
static inline bool seq(Str a, Str b) {
    if (a.n != b.n) return false;
    for (u32 i = 0; i < a.n; i++)
        if (a.p[i] != b.p[i]) return false;
    return true;
}
static inline bool seq(Str a, const char* lit) { return seq(a, S(lit)); }
static inline Str sdup(Str s) {
    char* q = (char*)amalloc(s.n + 1);
    mcopy(q, s.p, s.n);
    q[s.n] = 0;
    return Str{q, s.n};
}
static inline bool startsWith(Str a, const char* lit) {
    u32 m = slen(lit);
    if (a.n < m) return false;
    for (u32 i = 0; i < m; i++)
        if (a.p[i] != lit[i]) return false;
    return true;
}

// ---------------- bộ đệm byte tăng dần ----------------
struct Buf {
    u8* d = nullptr;
    u32 n = 0, cap = 0;
    void reserve(u32 extra) {
        if (n + extra <= cap) return;
        u32 nc = cap ? cap : 64;
        while (nc < n + extra) nc *= 2;
        u8* nd = (u8*)amalloc(nc);
        if (n) mcopy(nd, d, n);
        d = nd;
        cap = nc;
    }
    void b(u8 v) {
        reserve(1);
        d[n++] = v;
    }
    void raw(const void* p, u32 len) {
        reserve(len);
        mcopy(d + n, p, len);
        n += len;
    }
    void str(Str s) { raw(s.p, s.n); }
    void str(const char* lit) { raw(lit, slen(lit)); }
    void buf(const Buf& o) { raw(o.d, o.n); }
    void u32le(u32 v) {
        for (int i = 0; i < 4; i++) b((u8)(v >> (8 * i)));
    }
    void u64le(u64 v) {
        for (int i = 0; i < 8; i++) b((u8)(v >> (8 * i)));
    }
    void uleb(u64 v) {
        do {
            u8 c = v & 0x7f;
            v >>= 7;
            if (v) c |= 0x80;
            b(c);
        } while (v);
    }
    void sleb(i64 v) {
        bool more = true;
        while (more) {
            u8 c = v & 0x7f;
            v >>= 7;
            if ((v == 0 && !(c & 0x40)) || (v == -1 && (c & 0x40))) more = false;
            else c |= 0x80;
            b(c);
        }
    }
    void dec(i64 v) {  // số thập phân
        if (v < 0) {
            b('-');
            v = -v;
        }
        char t[24];
        int k = 0;
        do {
            t[k++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        while (k) b((u8)t[--k]);
    }
    Str view() const { return Str{(const char*)d, n}; }
};

// ---------------- bảng băm Str -> i32 ----------------
struct SMap {
    Str* keys = nullptr;
    i32* vals = nullptr;
    u8* used = nullptr;
    u32 cap = 0, n = 0;
    static u32 hash(Str s) {
        u32 h = 2166136261u;
        for (u32 i = 0; i < s.n; i++) h = (h ^ (u8)s.p[i]) * 16777619u;
        return h;
    }
    void grow() {
        u32 nc = cap ? cap * 2 : 16;
        Str* nk = (Str*)amalloc(nc * sizeof(Str));
        i32* nv = (i32*)amalloc(nc * sizeof(i32));
        u8* nu = (u8*)amalloc(nc);
        mzero(nu, nc);
        for (u32 i = 0; i < cap; i++)
            if (used[i]) {
                u32 h = hash(keys[i]) & (nc - 1);
                while (nu[h]) h = (h + 1) & (nc - 1);
                nk[h] = keys[i];
                nv[h] = vals[i];
                nu[h] = 1;
            }
        keys = nk;
        vals = nv;
        used = nu;
        cap = nc;
    }
    i32* find(Str k) const {
        if (!cap) return nullptr;
        u32 h = hash(k) & (cap - 1);
        while (used[h]) {
            if (seq(keys[h], k)) return &vals[h];
            h = (h + 1) & (cap - 1);
        }
        return nullptr;
    }
    bool has(Str k) const { return find(k) != nullptr; }
    i32 get(Str k, i32 def = -1) const {
        i32* p = find(k);
        return p ? *p : def;
    }
    void set(Str k, i32 v) {
        if (i32* p = find(k)) {
            *p = v;
            return;
        }
        if ((n + 1) * 2 > cap) grow();
        u32 h = hash(k) & (cap - 1);
        while (used[h]) h = (h + 1) & (cap - 1);
        keys[h] = k;
        vals[h] = v;
        used[h] = 1;
        n++;
    }
};

// ---------------- vị trí và lỗi ----------------
struct Pos {
    i32 file = 0, line = 0, col = 0;
};
struct Err {
    Pos pos;
    Str msg;
};
static Vec<Err> g_errs;
static void report(Pos p, Str m) {
    for (u32 i = 0; i < g_errs.n; i++)  // bỏ lỗi trùng
        if (g_errs[i].pos.file == p.file && g_errs[i].pos.line == p.line && g_errs[i].pos.col == p.col && seq(g_errs[i].msg, m)) return;
    g_errs.push(Err{p, sdup(m)});
}
static void report(Pos p, const char* m) { report(p, S(m)); }
// nối nhiều mảnh thành một thông báo: msgcat("biến '", name, "' chưa khai báo")
struct M {
    Buf b;
    M& operator<<(const char* s) { b.str(s); return *this; }
    M& operator<<(Str s) { b.str(s); return *this; }
    M& operator<<(i64 v) { b.dec(v); return *this; }
    M& operator<<(int v) { b.dec(v); return *this; }
    M& operator<<(u32 v) { b.dec(v); return *this; }
    Str str() const { return b.view(); }
};
