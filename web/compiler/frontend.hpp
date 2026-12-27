// 2oLang web compiler - lexer + parser (freestanding, không exception: lỗi đặt cờ `pend` rồi trả nullptr)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"

static inline bool isDigit(u8 c) { return c >= '0' && c <= '9'; }
static inline bool isAlpha(u8 c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static inline bool isXDigit(u8 c) { return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static inline bool isSpace(u8 c) { return c == ' ' || (c >= 9 && c <= 13); }

// ---------------- lexer ----------------
struct Lexer {
    Str s;
    int file;
    u32 i = 0;
    int line = 1, col = 1;
    char cur() const { return i < s.n ? s.p[i] : '\0'; }
    char at(u32 k) const { return i + k < s.n ? s.p[i + k] : '\0'; }
    void adv() {
        if (i >= s.n) return;
        if (s.p[i] == '\n') {
            line++;
            col = 1;
        } else if (((u8)s.p[i] & 0xC0) != 0x80) col++;
        i++;
    }
    Pos here() const { return Pos{file, line, col}; }
    static bool identStart(u8 c) { return isAlpha(c) || c == '_' || c >= 0x80; }
    static bool identChar(u8 c) { return isAlpha(c) || isDigit(c) || c == '_' || c >= 0x80; }

    void readEscape(Buf& out) {
        Pos p = here();
        adv();
        char c = cur();
        switch (c) {
            case 'n': out.b('\n'); break;
            case 't': out.b('\t'); break;
            case 'r': out.b('\r'); break;
            case '0': out.b(0); break;
            case 'e': out.b(0x1b); break;
            case '\\': out.b('\\'); break;
            case '"': out.b('"'); break;
            case '\'': out.b('\''); break;
            case 'x': {
                adv();
                int v = 0, n = 0;
                while (n < 2 && isXDigit(cur())) {
                    char h = cur();
                    v = v * 16 + (isDigit(h) ? h - '0' : ((h | 32) - 'a' + 10));
                    adv();
                    n++;
                }
                if (n == 0) {
                    report(p, "escape \\x cần ít nhất một chữ số hex");
                    return;
                }
                out.b((u8)v);
                return;
            }
            default:
                if (c == '\n' || c == '\0') {
                    report(p, "escape '\\' ở cuối dòng không hợp lệ");
                    return;
                }
                {
                    M m;
                    m << "escape không hợp lệ: \\";
                    m.b.b((u8)c);
                    report(p, m.str());
                }
        }
        adv();
    }

    static double parseDouble(Str t) {
        double v = 0;
        u32 k = 0;
        for (; k < t.n && t.p[k] != '.'; k++) v = v * 10 + (t.p[k] - '0');
        if (k < t.n) {
            k++;
            double sc = 0.1;
            // chính xác hơn: gom phần nguyên và phần thập phân rồi chia
            double fr = 0, den = 1;
            for (; k < t.n; k++) {
                fr = fr * 10 + (t.p[k] - '0');
                den *= 10;
            }
            (void)sc;
            v += fr / den;
        }
        return v;
    }

    void run(Vec<Token>& out) {
        bool nl = true;
        while (true) {
            while (i < s.n) {
                char c = cur();
                if (c == '\n') {
                    nl = true;
                    adv();
                } else if (isSpace((u8)c)) adv();
                else if (c == '/' && at(1) == '/') {
                    while (i < s.n && cur() != '\n') adv();
                } else if (c == '/' && at(1) == '*') {
                    Pos p = here();
                    adv();
                    adv();
                    while (i < s.n && !(cur() == '*' && at(1) == '/')) {
                        if (cur() == '\n') nl = true;
                        adv();
                    }
                    if (i >= s.n) report(p, "comment /* ... */ chưa đóng");
                    else {
                        adv();
                        adv();
                    }
                } else break;
            }
            Token t;
            t.pos = here();
            t.nl = nl;
            nl = false;
            if (i >= s.n) {
                t.kind = T_Eof;
                out.push(t);
                return;
            }
            u8 c = (u8)cur();
            if (identStart(c)) {
                u32 b = i;
                while (identChar((u8)cur())) adv();
                t.kind = T_Ident;
                t.text = Str{s.p + b, i - b};
            } else if (isDigit(c)) {
                u32 b = i;
                while (isDigit((u8)cur())) adv();
                bool isF = false;
                if (cur() == '.' && isDigit((u8)at(1))) {
                    isF = true;
                    adv();
                    while (isDigit((u8)cur())) adv();
                }
                Str txt{s.p + b, i - b};
                if (!isF) {
                    if (txt.n > 18) isF = true;
                    else {
                        t.kind = T_Int;
                        i64 v = 0;
                        for (u32 k = 0; k < txt.n; k++) v = v * 10 + (txt.p[k] - '0');
                        t.ival = v;
                    }
                }
                if (isF) {
                    t.kind = T_Float;
                    t.fval = parseDouble(txt);
                }
                t.text = txt;
            } else if (c == '"') {
                Pos p = here();
                adv();
                Buf v;
                while (true) {
                    if (i >= s.n || cur() == '\n') {
                        report(p, "chuỗi chưa đóng dấu \"");
                        break;
                    }
                    if (cur() == '"') {
                        adv();
                        break;
                    }
                    if (cur() == '\\') readEscape(v);
                    else {
                        v.b((u8)cur());
                        adv();
                    }
                }
                t.kind = T_Str;
                t.text = Str{(const char*)v.d, v.n};
                if (!v.d) t.text = Str{"", 0};
            } else {
                t.kind = T_Op;
                char c2 = at(1);
                if ((c == '=' || c == '!' || c == '>' || c == '<') && c2 == '=') {
                    t.text = Str{s.p + i, 2};
                    adv();
                    adv();
                } else {
                    bool ok = false;
                    for (const char* q = "+-*/%^<>=(){}[],;.#!"; *q; q++)
                        if (*q == (char)c) ok = true;
                    if (ok) {
                        t.text = Str{s.p + i, 1};
                        adv();
                    } else {
                        M m;
                        m << "ký tự không hợp lệ: '";
                        m.b.b(c);
                        m << "'";
                        report(t.pos, m.str());
                        adv();
                        nl = t.nl;
                        continue;
                    }
                }
            }
            out.push(t);
        }
    }
};

// ---------------- parser ----------------
static const char* kKeywords[] = {"global", "var", "entry", "db", "int", "float", "string", "drive", "define", "obj", "public", "private", "msg", "if", "else", "while", "break", "continue", "return", "exit", "and", "or", "not", "to", "true", "false", "nil", "len", "element", "random", "input", "system", "class", "new", "this", "short", "char", "bool", "double", "long", "void", nullptr};
static const char* kTypes[] = {"int", "float", "string", "drive", "short", "char", "bool", "double", "long", nullptr};
static const char* kTypeKw[] = {"int", "float", "string", "drive", "short", "char", "bool", "double", "long", "void", "obj", nullptr};
static const char* kColors[] = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white", "gray", nullptr};
static const char* kKeyNames[] = {"enter", "esc", "tab", "space", "backspace", "delete", "home", "end", "up", "down", "left", "right", nullptr};
static const char* kNoStart[] = {"global", "var", "entry", "db", "int", "float", "string", "drive", "define", "obj", "public", "private", "msg", "if", "else", "while", "break", "continue", "return", "exit", "and", "or", "to", "new", "class", "short", "char", "bool", "double", "long", "void", nullptr};
static const char* kStmtKw[] = {"msg", "if", "while", "break", "continue", "return", "exit", "db", "int", "float", "string", "drive", "define", "obj", "global", "var", "entry", "public", "private", "class", nullptr};
struct SysCmd {
    const char* name;
    int n;
};
static const SysCmd kSys[] = {{"console.clear", 0}, {"console.save", 0}, {"console.load", 0}, {"console.size", 0}, {"console.size.y", 0}, {"console.size.x", 0}, {"cursor.pos", 0}, {"cursor.pos.y", 0}, {"cursor.pos.x", 0}, {"cursor.move", 2}, {"cursor.hide", 0}, {"cursor.show", 0}, {nullptr, 0}};

static bool inList(const char** l, Str s) {
    for (; *l; l++)
        if (seq(s, *l)) return true;
    return false;
}
static bool isFnKey(Str s, int* n = nullptr) {
    if (s.n < 2 || s.p[0] != 'f') return false;
    int v = 0;
    for (u32 i = 1; i < s.n; i++) {
        if (!isDigit((u8)s.p[i])) return false;
        v = v * 10 + (s.p[i] - '0');
        if (v > 1000) return false;
    }
    if (v < 1 || v > 12) return false;
    if (n) *n = v;
    return true;
}

struct Parser {
    Vec<Token>& t;
    u32 p = 0;
    bool pend = false;
    Pos epos;
    Str emsg;
    Parser(Vec<Token>& toks) : t(toks) {}

    Token& cur() { return t[p]; }
    Token& peekTok(u32 k = 1) { return t[p + k < t.n ? p + k : t.n - 1]; }
    bool isOp(const char* s) { return cur().kind == T_Op && seq(cur().text, s); }
    bool isOpAt(u32 k, const char* s) { Token& x = peekTok(k); return x.kind == T_Op && seq(x.text, s); }
    bool isId(const char* s) { return cur().kind == T_Ident && seq(cur().text, s); }
    bool atEof() { return cur().kind == T_Eof; }
    Token& next() { Token& r = t[p]; if (p < t.n - 1) p++; return r; }

    Str describe(Token& k) {
        M m;
        if (k.kind == T_Eof) return S("hết file");
        if (k.kind == T_Str) m << "chuỗi \"" << k.text << "\"";
        else m << "'" << k.text << "'";
        return m.str();
    }
    void failAt(Pos ps, Str m) {
        if (pend) return;
        pend = true;
        epos = ps;
        emsg = sdup(m);
    }
    void err(Str m) { failAt(cur().pos, m); }
    void err(const char* m) { failAt(cur().pos, S(m)); }
    void note() {  // ghi lỗi đang chờ vào danh sách và xoá cờ
        if (pend) report(epos, emsg);
        pend = false;
    }
    void expectOp(const char* s) {
        if (!isOp(s)) {
            M m;
            m << "mong đợi '" << s << "' nhưng gặp " << describe(cur());
            err(m.str());
            return;
        }
        next();
    }
    Str expectIdent(const char* what) {
        if (cur().kind != T_Ident) {
            M m;
            m << "mong đợi " << what << " nhưng gặp " << describe(cur());
            err(m.str());
            return Str{"", 0};
        }
        return next().text;
    }
    Str expectName(const char* what) {
        Pos ps = cur().pos;
        Str n = expectIdent(what);
        if (pend) return n;
        if (inList(kKeywords, n)) {
            M m;
            m << "'" << n << "' là từ khoá, không đặt làm tên được";
            failAt(ps, m.str());
        }
        return n;
    }
    void endStmt() {
        if (isOp(";")) {
            next();
            return;
        }
        if (cur().nl || isOp("}") || atEof()) return;
        M m;
        m << "thiếu ';' (gặp " << describe(cur()) << " ngay sau câu lệnh)";
        err(m.str());
    }

#define CK if (pend) return nullptr
    Expr* mkE(EK k, Pos ps) {
        Expr* e = mk<Expr>();
        e->k = k;
        e->pos = ps;
        return e;
    }
    Expr* bin(Str op, Expr* l, Expr* r, Pos ps) {
        Expr* e = mkE(E_Binary, ps);
        e->s = op;
        e->a.push(l);
        e->a.push(r);
        return e;
    }
    Expr* parseExpr() { return parseOr(); }
    Expr* parseOr() {
        Expr* l = parseAnd();
        CK;
        while (isId("or")) {
            Pos ps = next().pos;
            Expr* r = parseAnd();
            CK;
            l = bin(S("or"), l, r, ps);
        }
        return l;
    }
    Expr* parseAnd() {
        Expr* l = parseCmp();
        CK;
        while (isId("and")) {
            Pos ps = next().pos;
            Expr* r = parseCmp();
            CK;
            l = bin(S("and"), l, r, ps);
        }
        return l;
    }
    bool isCmpOp() {
        if (cur().kind != T_Op) return false;
        Str x = cur().text;
        return seq(x, "==") || seq(x, "!=") || seq(x, "<") || seq(x, ">") || seq(x, "<=") || seq(x, ">=");
    }
    Expr* parseCmp() {
        Expr* l = parseConcat();
        CK;
        while (isCmpOp()) {
            Token o = next();
            Expr* r = parseConcat();
            CK;
            l = bin(o.text, l, r, o.pos);
        }
        return l;
    }
    bool operandStart() {
        Token& k = cur();
        if (k.nl) return false;
        if (k.kind == T_Int || k.kind == T_Float || k.kind == T_Str) return true;
        if (k.kind == T_Ident) return !inList(kNoStart, k.text);
        return false;
    }
    Expr* parseConcat() {
        Expr* l = parseAdd();
        CK;
        while (operandStart()) {
            Pos ps = cur().pos;
            Expr* r = parseAdd();
            CK;
            l = bin(S("cat"), l, r, ps);
        }
        return l;
    }
    Expr* parseAdd() {
        Expr* l = parseMul();
        CK;
        while (isOp("+") || isOp("-")) {
            Token o = next();
            Expr* r = parseMul();
            CK;
            l = bin(o.text, l, r, o.pos);
        }
        return l;
    }
    Expr* parseMul() {
        Expr* l = parseUnary();
        CK;
        while (isOp("*") || isOp("/") || isOp("%")) {
            Token o = next();
            Expr* r = parseUnary();
            CK;
            l = bin(o.text, l, r, o.pos);
        }
        return l;
    }
    Expr* parseUnary() {
        Pos ps = cur().pos;
        const char* op = nullptr;
        if (isOp("-")) op = "neg";
        else if (isOp("!") || isId("not")) op = "not";
        else if (isId("len")) op = "len";
        else if (isId("element")) op = "element";
        if (op) {
            next();
            Expr* e = mkE(E_Unary, ps);
            e->s = S(op);
            Expr* x = parseUnary();
            CK;
            e->a.push(x);
            return e;
        }
        return parsePow();
    }
    Expr* parsePow() {
        Expr* l = parsePostfix();
        CK;
        if (isOp("^")) {
            Pos ps = next().pos;
            Expr* r = parseUnary();
            CK;
            return bin(S("^"), l, r, ps);
        }
        return l;
    }
    Expr* parsePostfix() {
        Expr* e = parsePrimary();
        CK;
        while (true) {
            if (isOp(".") && peekTok().kind == T_Ident) {
                Pos ps = next().pos;
                Str name = next().text;
                if (isOp("(")) {
                    Expr* m = mkE(E_Method, ps);
                    m->s = name;
                    m->a.push(e);
                    next();
                    if (!isOp(")")) {
                        while (true) {
                            Expr* x = parseExpr();
                            CK;
                            m->a.push(x);
                            if (isOp(",")) next();
                            else break;
                        }
                    }
                    expectOp(")");
                    CK;
                    e = m;
                } else {
                    Expr* f = mkE(E_Field, ps);
                    f->s = name;
                    f->a.push(e);
                    e = f;
                }
            } else if (isOp("[")) {
                Pos ps = next().pos;
                Expr* ix = mkE(E_Index, ps);
                ix->a.push(e);
                Expr* x = parseExpr();
                CK;
                ix->a.push(x);
                expectOp("]");
                CK;
                e = ix;
            } else break;
        }
        return e;
    }

    Expr* parseChord(Pos ps) {
        int mask = 0;
        Str key{"", 0};
        while (true) {
            Pos kp = cur().pos;
            Str w = expectIdent("tên phím");
            CK;
            if (seq(w, "shift")) mask |= 1;
            else if (seq(w, "alt")) mask |= 2;
            else if (seq(w, "ctrl")) mask |= 4;
            else {
                key = w;
                if (!(w.n == 1 || inList(kKeyNames, w) || isFnKey(w))) {
                    M m;
                    m << "phím không hỗ trợ: '" << w << "'";
                    failAt(kp, m.str());
                    return nullptr;
                }
                break;
            }
            expectOp("+");
            CK;
        }
        Buf sq;
        int m1 = 1 + mask;
        int fn = 0;
        auto csi = [&]() { sq.b(0x1b); sq.b('['); };
        if (isFnKey(key, &fn)) {
            if (fn <= 4) {
                char c = "PQRS"[fn - 1];
                if (mask) { csi(); sq.str("1;"); sq.dec(m1); sq.b(c); }
                else { sq.b(0x1b); sq.b('O'); sq.b(c); }
            } else {
                static const int codes[] = {15, 17, 18, 19, 20, 21, 23, 24};
                csi();
                sq.dec(codes[fn - 5]);
                if (mask) { sq.b(';'); sq.dec(m1); }
                sq.b('~');
            }
        } else if (seq(key, "up") || seq(key, "down") || seq(key, "left") || seq(key, "right") || seq(key, "home") || seq(key, "end")) {
            char c = seq(key, "up") ? 'A' : seq(key, "down") ? 'B' : seq(key, "right") ? 'C' : seq(key, "left") ? 'D' : seq(key, "home") ? 'H' : 'F';
            csi();
            if (mask) { sq.str("1;"); sq.dec(m1); }
            sq.b(c);
        } else if (seq(key, "delete")) {
            csi();
            sq.b('3');
            if (mask) { sq.b(';'); sq.dec(m1); }
            sq.b('~');
        } else {
            char base[2] = {0, 0};
            Str bs{base, 1};
            if (seq(key, "enter")) base[0] = '\r';
            else if (seq(key, "esc")) base[0] = 0x1b;
            else if (seq(key, "tab")) base[0] = '\t';
            else if (seq(key, "space")) base[0] = ' ';
            else if (seq(key, "backspace")) base[0] = 0x7f;
            else base[0] = key.p[0];
            char c = base[0];
            bool alpha = isAlpha((u8)c);
            if (mask & 4) {
                if (bs.n == 1 && key.n == 1 && alpha) c = (char)((c | 32) - 'a' + 1);
                else if (key.n == 1 && alpha) c = (char)((c | 32) - 'a' + 1);
                else if (!(key.n == 1 && alpha)) {
                    failAt(ps, S("ctrl chỉ kết hợp được với chữ cái"));
                    return nullptr;
                }
            } else if ((mask & 1) && alpha && key.n == 1) {
                c = (char)(c & ~32);
            }
            if (mask & 2) sq.b(0x1b);
            sq.b((u8)c);
        }
        Expr* e = mkE(E_Chord, ps);
        e->s = sdup(sq.view());
        return e;
    }
    bool chordAhead() {
        if (cur().kind != T_Ident) return false;
        Str w = cur().text;
        if (seq(w, "ctrl") || seq(w, "alt") || seq(w, "shift")) return isOpAt(1, "+");
        return inList(kKeyNames, w) || isFnKey(w);
    }

    Expr* parseArgsInto(Expr* e) {
        next();  // '('
        if (!isOp(")")) {
            while (true) {
                Expr* x = parseExpr();
                CK;
                e->a.push(x);
                if (isOp(",")) next();
                else break;
            }
        }
        expectOp(")");
        CK;
        return e;
    }

    Expr* parsePrimary() {
        Token& k = cur();
        Pos ps = k.pos;
        if (k.kind == T_Int) { Expr* e = mkE(E_Int, ps); e->i = next().ival; return e; }
        if (k.kind == T_Float) { Expr* e = mkE(E_Float, ps); e->f = next().fval; return e; }
        if (k.kind == T_Str) { Expr* e = mkE(E_Str, ps); e->s = next().text; return e; }
        if (isOp("(")) {
            next();
            Expr* e = parseExpr();
            CK;
            expectOp(")");
            CK;
            return e;
        }
        if (isOp("[")) {
            next();
            Expr* e = mkE(E_List, ps);
            if (!isOp("]")) {
                while (true) {
                    Expr* x = parseExpr();
                    CK;
                    e->a.push(x);
                    if (isOp(",")) next();
                    else break;
                }
            }
            expectOp("]");
            CK;
            return e;
        }
        if (k.kind != T_Ident) {
            M m;
            m << "mong đợi một biểu thức nhưng gặp " << describe(k);
            err(m.str());
            return nullptr;
        }
        Str w = k.text;
        if (seq(w, "true") || seq(w, "false")) {
            next();
            Expr* e = mkE(E_Bool, ps);
            e->i = seq(w, "true");
            return e;
        }
        if (seq(w, "nil")) { next(); return mkE(E_Nil, ps); }
        if (seq(w, "this")) { next(); Expr* e = mkE(E_Var, ps); e->s = S("this"); return e; }
        if (seq(w, "random")) {
            next();
            expectOp("(");
            CK;
            Expr* e = mkE(E_Random, ps);
            if (!isOp(")")) {
                Expr* x = parseExpr();
                CK;
                e->a.push(x);
                if (!isId("to")) { err("random cần dạng random(a to b)"); return nullptr; }
                next();
                Expr* y = parseExpr();
                CK;
                e->a.push(y);
            }
            expectOp(")");
            CK;
            return e;
        }
        if (seq(w, "input")) {
            next();
            if (chordAhead()) return parseChord(ps);
            Expr* e = mkE(E_Input, ps);
            bool cmpNext = isCmpOp();
            bool none = isOp(";") || isOp(")") || isOp(",") || isOp("}") || cmpNext || cur().nl || atEof();
            if (!none) {
                Expr* x = parseConcat();
                CK;
                e->a.push(x);
            }
            return e;
        }
        if (seq(w, "system")) {
            next();
            Buf path;
            while (isOp(".") && peekTok().kind == T_Ident) {
                next();
                if (path.n) path.b('.');
                path.str(next().text);
            }
            Str ps2 = path.view();
            const SysCmd* it = nullptr;
            for (const SysCmd* c = kSys; c->name; c++)
                if (seq(ps2, c->name)) it = c;
            if (!it) {
                M m;
                m << "lệnh hệ thống không tồn tại: system";
                if (ps2.n) m << "." << ps2;
                m << " (hiện có: ";
                bool first = true;
                for (const SysCmd* c = kSys; c->name; c++) {
                    if (!first) m << ", ";
                    first = false;
                    m << "system." << c->name;
                }
                m << ")";
                failAt(ps, m.str());
                return nullptr;
            }
            Expr* e = mkE(E_Sys, ps);
            e->s = sdup(ps2);
            if (it->n == 0) {
                if (isOp("(") && isOpAt(1, ")")) { next(); next(); }
            } else {
                expectOp("(");
                CK;
                for (int i = 0; i < it->n; i++) {
                    if (i > 0) { expectOp(","); CK; }
                    Expr* x = parseExpr();
                    CK;
                    e->a.push(x);
                }
                expectOp(")");
                CK;
            }
            return e;
        }
        if (seq(w, "drive") && isOpAt(1, "(")) {
            next();
            next();
            Expr* e = parseExpr();
            CK;
            expectOp(")");
            CK;
            return e;
        }
        if (inList(kKeywords, w)) {
            M m;
            m << "không mong đợi từ khoá '" << w << "' trong biểu thức";
            err(m.str());
            return nullptr;
        }
        next();
        if (isId("new")) {
            next();
            if (isOp("(")) { next(); expectOp(")"); CK; }
            Expr* e = mkE(E_New, ps);
            e->s = w;
            return e;
        }
        if (isOp("(")) {
            Expr* e = mkE(E_Call, ps);
            e->s = w;
            return parseArgsInto(e);
        }
        Expr* e = mkE(E_Var, ps);
        e->s = w;
        return e;
    }

    // ---------- phục hồi lỗi ----------
    bool isStmtStart(Token& k) { return k.kind == T_Ident && inList(kStmtKw, k.text); }
    void syncStmt(u32 st) {
        int depth = 0;
        while (!atEof()) {
            if (isOp(";") && depth == 0) { next(); break; }
            if (isOp("}")) {
                if (depth == 0) break;
                depth--;
                next();
                if (depth == 0) break;
                continue;
            }
            if (isOp("{")) { depth++; next(); continue; }
            if (depth == 0 && p > st && cur().nl && isStmtStart(cur())) break;
            next();
        }
        if (p == st && !atEof()) next();
    }
    void syncTop(u32 st) {
        int depth = 0;
        for (u32 k = st; k < p; k++) {
            if (t[k].kind == T_Op && seq(t[k].text, "{")) depth++;
            else if (t[k].kind == T_Op && seq(t[k].text, "}")) depth--;
        }
        if (depth < 0) depth = 0;
        while (!atEof()) {
            if (isOp("{")) { depth++; next(); continue; }
            if (isOp("}")) {
                if (depth > 0) depth--;
                next();
                if (depth == 0) break;
                continue;
            }
            if (depth == 0 && p > st && cur().nl && (isId("global") || isId("var") || isId("entry") || isId("define") || isId("obj") || isId("class") || isOp("#"))) break;
            next();
        }
        if (p == st && !atEof()) next();
    }

    // ---------- câu lệnh ----------
    // parseBlock điền vào b; trả false nếu lỗi nghiêm trọng ngay ở '{' (pend được đặt)
    bool parseBlock(Block& b) {
        expectOp("{");
        if (pend) return false;
        while (!isOp("}")) {
            if (atEof()) {
                report(cur().pos, "thiếu '}' đóng khối");
                return true;
            }
            u32 st = p;
            Stmt* s = parseStmt();
            if (pend) {
                note();
                syncStmt(st);
            } else if (s) b.s.push(s);
        }
        next();
        return true;
    }
    Stmt* mkS(SK k, Pos ps) {
        Stmt* s = mk<Stmt>();
        s->k = k;
        s->pos = ps;
        return s;
    }
    bool isLhs(Expr* e) { return e->k == E_Var || e->k == E_Field || e->k == E_Index; }
    bool typeKw(Str s) { return inList(kTypes, s); }

    Stmt* parseStmt() {
        Pos ps = cur().pos;
        if (isOp("{")) {
            Stmt* s = mkS(S_Nested, ps);
            if (!parseBlock(s->body)) return nullptr;
            return s;
        }
        if (cur().kind == T_Ident) {
            Str w = cur().text;
            if (seq(w, "db") || (typeKw(w) && !(seq(w, "drive") && isOpAt(1, "(")) && peekTok().kind == T_Ident)) {
                report(cur().pos, "trong hàm/entry không khai báo bằng db hoặc kiểu dữ liệu; chỉ cần viết: ten = giá_trị;");
                if (seq(w, "db")) next();
                if (cur().kind == T_Ident && typeKw(cur().text) && peekTok().kind == T_Ident) next();
            }
            if (seq(w, "obj")) {
                if (!(peekTok().kind == T_Ident && isOpAt(2, "="))) {
                    err("khai báo đối tượng có dạng: obj ten = TenClass new();");
                    return nullptr;
                }
                next();
            }
            if (seq(w, "input") && isOpAt(1, "=")) {
                next();
                next();
                Expr* target = parseExpr();
                CK;
                if (!isLhs(target)) {
                    failAt(target->pos, S("sau 'input =' phải là biến, trường đối tượng hoặc phần tử drive (ví dụ: input = a;)"));
                    return nullptr;
                }
                Stmt* s = mkS(S_Assign, ps);
                s->target = target;
                s->e = mkE(E_Input, ps);
                endStmt();
                CK;
                return s;
            }
            if (seq(w, "input") && peekTok().kind == T_Ident) {
                u32 save = p;
                next();
                if (!inList(kKeywords, cur().text) && !chordAhead()) {
                    Expr* target = parseExpr();
                    CK;
                    bool endsHere = isOp(";") || isOp("}") || cur().nl || atEof();
                    if (endsHere && isLhs(target)) {
                        Stmt* s = mkS(S_Assign, ps);
                        s->target = target;
                        s->e = mkE(E_Input, ps);
                        endStmt();
                        CK;
                        return s;
                    }
                }
                p = save;
            }
            w = cur().text;
            if (seq(w, "msg")) {
                next();
                Stmt* s = mkS(S_Msg, ps);
                s->e = parseExpr();
                CK;
                if (isOp(",")) {
                    next();
                    Pos cp = cur().pos;
                    Str c = expectIdent("tên màu");
                    CK;
                    if (!inList(kColors, c)) {
                        M m;
                        m << "màu không hỗ trợ: '" << c << "' (black red green yellow blue magenta cyan white gray)";
                        failAt(cp, m.str());
                        return nullptr;
                    }
                    s->color = c;
                }
                endStmt();
                CK;
                return s;
            }
            if (seq(w, "if")) {
                next();
                Stmt* s = mkS(S_If, ps);
                expectOp("(");
                CK;
                Expr* c = parseExpr();
                CK;
                s->conds.push(c);
                expectOp(")");
                CK;
                Block* b = mk<Block>();
                if (!parseBlock(*b)) return nullptr;
                s->blocks.push(b);
                while (isId("else")) {
                    next();
                    if (isId("if")) {
                        next();
                        expectOp("(");
                        CK;
                        Expr* c2 = parseExpr();
                        CK;
                        s->conds.push(c2);
                        expectOp(")");
                        CK;
                        Block* b2 = mk<Block>();
                        if (!parseBlock(*b2)) return nullptr;
                        s->blocks.push(b2);
                    } else {
                        Block* b2 = mk<Block>();
                        if (!parseBlock(*b2)) return nullptr;
                        s->blocks.push(b2);
                        break;
                    }
                }
                return s;
            }
            if (seq(w, "while")) {
                next();
                Stmt* s = mkS(S_While, ps);
                expectOp("(");
                CK;
                if (!isOp(")")) {
                    s->e = parseExpr();
                    CK;
                    if (s->e->k == E_Bool && s->e->i == 1) {
                        s->whileForever = true;
                        s->e = nullptr;
                    }
                }
                expectOp(")");
                CK;
                if (!parseBlock(s->body)) return nullptr;
                return s;
            }
            if (seq(w, "break") || seq(w, "continue")) {
                next();
                Stmt* s = mkS(seq(w, "break") ? S_Break : S_Continue, ps);
                endStmt();
                CK;
                return s;
            }
            if (seq(w, "return") || seq(w, "exit")) {
                next();
                Stmt* s = mkS(seq(w, "return") ? S_Return : S_Exit, ps);
                if (!(isOp(";") || isOp("}") || cur().nl || atEof())) {
                    s->e = parseExpr();
                    CK;
                }
                endStmt();
                CK;
                return s;
            }
            if (seq(w, "else")) { err("'else' không có 'if' đi trước"); return nullptr; }
        }
        Expr* lhs = parseExpr();
        CK;
        if (isOp("=")) {
            Pos ap = next().pos;
            if (!isLhs(lhs)) {
                failAt(ap, S("vế trái của '=' phải là biến, trường đối tượng hoặc phần tử drive"));
                return nullptr;
            }
            Stmt* s = mkS(S_Assign, ps);
            s->target = lhs;
            s->e = parseExpr();
            CK;
            endStmt();
            CK;
            return s;
        }
        Stmt* s = mkS(S_ExprS, ps);
        s->e = lhs;
        endStmt();
        CK;
        return s;
    }

    // ---------- khai báo cấp cao ----------
    Stmt* parseDecl(bool needDb) {
        Pos ps = cur().pos;
        Stmt* s = mkS(S_Decl, ps);
        if (isId("db")) {
            if (!needDb) report(cur().pos, "trong global không dùng db; viết: int a = 6;");
            next();
            s->db = true;
        } else if (needDb) report(cur().pos, "trong var phải khai báo bằng db; viết: db int a = 6;");
        Pos tp = cur().pos;
        s->type = expectIdent("kiểu dữ liệu (int, float, string, drive, short, char, bool, double, long, long double)");
        CK;
        if (!typeKw(s->type)) {
            M m;
            m << "kiểu dữ liệu không hợp lệ: '" << s->type << "'";
            failAt(tp, m.str());
            return nullptr;
        }
        if (seq(s->type, "long") && isId("double")) {
            next();
            s->type = S("long double");
        }
        s->name = expectName("tên biến");
        CK;
        if (isOp("=")) {
            next();
            while (true) {
                Expr* x = parseExpr();
                CK;
                s->list.push(x);
                if (isOp(",") && seq(s->type, "drive")) next();
                else break;
            }
        }
        endStmt();
        CK;
        return s;
    }
    void parseVarBlock(Vec<Stmt*>& out, bool needDb) {
        expectOp("{");
        if (pend) return;
        while (!isOp("}")) {
            if (atEof()) { report(cur().pos, "thiếu '}' đóng khối"); return; }
            u32 st = p;
            Stmt* d = parseDecl(needDb);
            if (pend) { note(); syncStmt(st); }
            else out.push(d);
        }
        next();
    }

    Str parseTypeName() {
        Pos tp = cur().pos;
        Str ty = expectIdent("kiểu dữ liệu");
        if (pend) return ty;
        if (seq(ty, "long") && isId("double")) { next(); return S("long double"); }
        if (inList(kKeywords, ty) && !inList(kTypeKw, ty)) {
            M m;
            m << "'" << ty << "' không phải là kiểu dữ liệu";
            failAt(tp, m.str());
        }
        return ty;
    }
    bool typedNameAhead() {
        if (cur().kind != T_Ident) return false;
        if (seq(cur().text, "long") && peekTok().kind == T_Ident && seq(peekTok().text, "double") && peekTok(2).kind == T_Ident) return true;
        return peekTok().kind == T_Ident;
    }
    FuncDef* parseDefine(Pos ps, bool method) {
        FuncDef* f = mk<FuncDef>();
        f->pos = ps;
        if (typedNameAhead()) { f->retType = parseTypeName(); CK; }
        f->name = expectName("tên hàm");
        CK;
        expectOp("(");
        CK;
        if (!isOp(")")) {
            while (true) {
                Str ty{"", 0};
                if (typedNameAhead()) { ty = parseTypeName(); CK; }
                Str nm = expectName("tên tham số");
                CK;
                f->params.push(nm);
                f->paramTypes.push(ty);
                if (isOp(",")) next();
                else break;
            }
        }
        expectOp(")");
        CK;
        if (method) {
            f->params.push(Str{});
            f->paramTypes.push(Str{});
            for (u32 i = f->params.n - 1; i > 0; i--) { f->params[i] = f->params[i - 1]; f->paramTypes[i] = f->paramTypes[i - 1]; }
            f->params[0] = S("this");
            f->paramTypes[0] = Str{"", 0};
        }
        if (!parseBlock(f->body)) return nullptr;
        return f;
    }

    void parseClass(Module& m) {
        ClassDef* c = mk<ClassDef>();
        c->pos = next().pos;
        c->name = expectName("tên class");
        if (pend) return;
        expectOp("{");
        if (pend) return;
        while (!isOp("}")) {
            if (atEof()) { err("thiếu '}' đóng class"); return; }
            if (!(isId("public") || isId("private"))) { err("trong class mong đợi public { }, private { } hoặc public define ..."); return; }
            bool priv = seq(next().text, "private");
            if (isId("define")) {
                Pos dp = next().pos;
                MethodDef md;
                md.priv = priv;
                md.fn = parseDefine(dp, true);
                if (pend) { note(); syncTop(p); }
                else c->methods.push(md);
                continue;
            }
            expectOp("{");
            if (pend) return;
            while (!isOp("}")) {
                if (atEof()) { err("thiếu '}' đóng khối"); return; }
                u32 st = p;
                ObjField f;
                f.pos = cur().pos;
                f.priv = priv;
                if (typedNameAhead()) f.type = parseTypeName();
                if (!pend) f.name = expectName("tên trường");
                if (!pend && isOp("=")) { next(); f.init = parseExpr(); }
                if (!pend) endStmt();
                if (pend) { note(); syncStmt(st); }
                else c->fields.push(f);
            }
            next();
        }
        next();
        m.classes.push(c);
    }

    void parseObj(Module& m) {
        ObjDef* o = mk<ObjDef>();
        o->pos = next().pos;
        o->name = expectName("tên đối tượng");
        if (pend) return;
        expectOp("{");
        if (pend) return;
        while (!isOp("}")) {
            if (!(isId("public") || isId("private"))) { err("trong obj mong đợi khối public { } hoặc private { }"); return; }
            bool priv = seq(next().text, "private");
            expectOp("{");
            if (pend) return;
            while (!isOp("}")) {
                if (atEof()) { err("thiếu '}' đóng khối"); return; }
                u32 st = p;
                ObjField f;
                f.pos = cur().pos;
                f.priv = priv;
                f.name = expectName("tên trường");
                if (!pend && isOp("=")) { next(); f.init = parseExpr(); }
                if (!pend) endStmt();
                if (pend) { note(); syncStmt(st); }
                else o->fields.push(f);
            }
            next();
        }
        next();
        m.objs.push(o);
    }

    void parseTop(Module& m) {
        Pos ps = cur().pos;
        if (isOp("#")) {
            next();
            if (!isId("import")) { err("sau '#' mong đợi 'import'"); return; }
            next();
            if (isOp("<")) {
                next();
                if (cur().kind != T_Ident) { err("#import <...> cần tên thư viện: #import <CioStyle>"); return; }
                Str nm = next().text;
                if (!isOp(">")) { err("thiếu '>' sau tên thư viện"); return; }
                next();
                m.imports.push(ImportDecl{ps, nm, true});
            } else {
                if (cur().kind != T_Str) { err("#import cần đường dẫn dạng chuỗi (#import \"scr/shell.2o\") hoặc thư viện chuẩn (#import <CioStyle>)"); return; }
                m.imports.push(ImportDecl{ps, next().text, false});
            }
        } else if (isId("global")) {
            if (m.hasGlobal) { failAt(ps, S("khối global bị khai báo hai lần")); return; }
            m.hasGlobal = true; m.globalPos = ps;
            next();
            parseVarBlock(m.globals, false);
        } else if (isId("var")) {
            if (m.hasVar) { failAt(ps, S("khối var bị khai báo hai lần")); return; }
            m.hasVar = true; m.varPos = ps;
            next();
            parseVarBlock(m.vars, true);
        } else if (isId("entry")) {
            if (m.hasEntry) { failAt(ps, S("khối entry bị khai báo hai lần")); return; }
            m.hasEntry = true; m.entryPos = ps;
            next();
            parseBlock(m.entry);
        } else if (isId("define")) {
            next();
            FuncDef* f = parseDefine(ps, false);
            if (!pend && f) m.funcs.push(f);
        } else if (isId("obj")) parseObj(m);
        else if (isId("class")) parseClass(m);
        else {
            M mm;
            mm << "ở cấp ngoài cùng chỉ có thể có global, var, define, class, obj, entry hoặc #import (gặp " << describe(cur()) << ")";
            err(mm.str());
        }
    }
    void parseModule(Module& m) {
        while (!atEof()) {
            u32 st = p;
            parseTop(m);
            if (pend) { note(); syncTop(st); }
        }
    }
};
