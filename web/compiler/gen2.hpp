// 2oLang web compiler - sinh mã cho biểu thức, câu lệnh và lắp ráp module
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gen.hpp"

static const u32 HEAP_START = 0x500000;
static const u32 MAX_DATA = 0x400000 - 0x1000;

void Gen::eval(Expr* e) {
    if (abort) { nilv(); return; }
    Code& k = c();
    switch (e->k) {
        case E_Int:
            if (e->i > INT_MAX48 || e->i < -INT_MAX48 - 1) k.i64c(boxDouble((double)e->i));
            else k.i64c(boxInt(e->i));
            return;
        case E_Float: k.i64c(boxDouble(e->f)); return;
        case E_Str: strConst(e->s); return;
        case E_Nil: nilv(); return;
        case E_Bool: k.i64c((i64)(e->i ? TRUEV : FALSEV)); return;
        case E_Var: evalVar(e); return;
        case E_Field: {
            if (!isLegacyObj(e->a[0])) {
                i32 acc = 0;
                i32 id = dynField(e, false, &acc);
                if (!id) { nilv(); return; }
                eval(e->a[0]);
                k.i32c(id); k.i32c(acc);
                callRt(R_getf);
                return;
            }
            i32 g = objField(e, false);
            if (g < 0) { nilv(); return; }
            k.gget((u32)g);
            return;
        }
        case E_Index:
            eval(e->a[0]); eval(e->a[1]); callRt(R_index);
            return;
        case E_Call: evalCall(e); return;
        case E_Method: {
            if (seq(e->s, "add")) {
                if (e->a.n != 2 && e->a.n != 3) { fail(e->pos, S("add(giá_trị) hoặc add(giá_trị, vị_trí)")); nilv(); return; }
                eval(e->a[0]); eval(e->a[1]);
                if (e->a.n == 3) eval(e->a[2]);
                else nilv();
                callRt(R_drive_add);
            } else if (seq(e->s, "rm")) {
                if (e->a.n != 2) { fail(e->pos, S("rm(giá_trị) hoặc rm(số_thứ_tự)")); nilv(); return; }
                eval(e->a[0]); eval(e->a[1]);
                callRt(R_drive_rm);
            } else methodCall(e);
            return;
        }
        case E_Unary:
            if (seq(e->s, "not")) { boolFromCond(e); return; }
            eval(e->a[0]);
            callRt(seq(e->s, "neg") ? R_neg : seq(e->s, "len") ? R_len : R_element);
            return;
        case E_Binary: evalBinary(e); return;
        case E_Random:
            if (e->a.n == 0) callRt(R_random0);
            else { eval(e->a[0]); eval(e->a[1]); callRt(R_random); }
            return;
        case E_Input:
            if (e->a.n == 0) callRt(R_input_line);
            else { eval(e->a[0]); callRt(R_input_match); }
            return;
        case E_Sys: {
            Str sp = e->s;
            auto which = [&](const char* base) -> i32 {
                if (seq(sp, base)) return 1;
                M m;
                m << base << ".y";
                return seq(sp, m.str()) ? 3 : 5;
            };
            if (seq(sp, "console.clear")) callRt(R_con_clear);
            else if (seq(sp, "console.save")) callRt(R_con_save);
            else if (seq(sp, "console.load")) callRt(R_con_load);
            else if (startsWith(sp, "console.size")) { k.i32c(which("console.size")); callRt(R_con_size); }
            else if (startsWith(sp, "cursor.pos")) { k.i32c(which("cursor.pos")); callRt(R_cur_pos); }
            else if (seq(sp, "cursor.move")) { eval(e->a[0]); eval(e->a[1]); callRt(R_cur_move); }
            else { k.i32c(seq(sp, "cursor.show") ? 1 : 0); callRt(R_cur_show); }
            return;
        }
        case E_New: {
            i32* ci = classMap.find(e->s);
            if (!ci) {
                M m;
                m << "class '" << e->s << "' chưa được khai báo";
                fail(e->pos, m.str());
                nilv();
                return;
            }
            call((u32)classList[*ci]->ctorFn);
            return;
        }
        case E_Chord:
            strConst(e->s);
            callRt(R_input_key);
            return;
        case E_List:
            callRt(R_drive_new);
            for (u32 i = 0; i < e->a.n; i++) { eval(e->a[i]); callRt(R_drive_push); }
            return;
    }
}

void Gen::evalCall(Expr* e) {
    if (startsWith(e->s, "rt_")) { fail(e->pos, S("tên rt_* dành riêng cho runtime")); nilv(); return; }
    i32* fp = fnMap.find(e->s);
    if (!fp || !fns[*fp].defined) {
        if (broadcastCall(e)) return;
        M m;
        m << "hàm '" << e->s << "' chưa được định nghĩa";
        fail(e->pos, m.str());
        nilv();
        return;
    }
    FnInfo& fi = fns[*fp];
    if (fi.arity != e->a.n) {
        M m;
        m << "hàm '" << e->s << "' cần " << fi.arity << " tham số nhưng được gọi với " << e->a.n;
        fail(e->pos, m.str());
        nilv();
        return;
    }
    for (u32 i = 0; i < e->a.n; i++) eval(e->a[i]);
    call((u32)fi.idx);
}

void Gen::evalBinary(Expr* e) {
    Str op = e->s;
    if (seq(op, "and") || seq(op, "or")) { boolFromCond(e); return; }
    if (isCmpStr(op)) {
        if (isInputBare(e->a[0]) || isInputBare(e->a[1])) {
            c().i64c((i64)TRUEV); c().i64c((i64)FALSEV);
            eval(e->a[0]); eval(e->a[1]);
            callRt(R_icmp);
            cmpToCond(c(), cmpIdx(op));
            c().select();
            return;
        }
        boolFromCond(e);
        return;
    }
    eval(e->a[0]);
    eval(e->a[1]);
    if (seq(op, "+")) call(H_ADD);
    else if (seq(op, "-")) call(H_SUB);
    else if (seq(op, "*")) call(H_MUL);
    else if (seq(op, "/")) callRt(R_div);
    else if (seq(op, "%")) call(H_MOD);
    else if (seq(op, "^")) callRt(R_pow);
    else callRt(R_cat);
}

void Gen::cond(Expr* e) {
    if (abort) { c().i32c(0); return; }
    Code& k = c();
    if (e->k == E_Binary) {
        Str op = e->s;
        if (seq(op, "and")) {
            cond(e->a[0]);
            k.if_(VT_I32); cx.depth++;
            cond(e->a[1]);
            k.else_();
            k.i32c(0);
            k.end(); cx.depth--;
            return;
        }
        if (seq(op, "or")) {
            cond(e->a[0]);
            k.if_(VT_I32); cx.depth++;
            k.i32c(1);
            k.else_();
            cond(e->a[1]);
            k.end(); cx.depth--;
            return;
        }
        if (isCmpStr(op)) {
            eval(e->a[0]); eval(e->a[1]);
            if (isInputBare(e->a[0]) || isInputBare(e->a[1])) {
                callRt(R_icmp);
                cmpToCond(k, cmpIdx(op));
            } else call(H_LT + cmpIdx(op));
            return;
        }
    }
    if (e->k == E_Unary && seq(e->s, "not")) { cond(e->a[0]); k.op(I32_EQZ); return; }
    if (e->k == E_Bool) { k.i32c(e->i ? 1 : 0); return; }
    eval(e);
    call(H_TRUTHY);
}

void Gen::emitBlock(Block& b) {
    for (u32 i = 0; i < b.s.n; i++) {
        bool saved = abort;
        abort = false;
        emitStmt(b.s[i]);
        abort = saved;
    }
}

void Gen::emitIfChain(Stmt* s, u32 i, bool shared, u32 lineLocal) {
    Code& k = c();
    if (i == s->conds.n) {
        if (s->blocks.n > s->conds.n) emitBlock(*s->blocks.back());
        return;
    }
    if (shared) {
        k.lget(lineLocal);
        eval(s->conds[i]->a[0]);
        callRt(R_input_cmp);
    } else cond(s->conds[i]);
    if (abort) return;
    k.if_(); cx.depth++;
    emitBlock(*s->blocks[i]);
    if (i + 1 < s->conds.n || s->blocks.n > s->conds.n) {
        k.else_();
        emitIfChain(s, i + 1, shared, lineLocal);
    }
    k.end(); cx.depth--;
}

void Gen::emitStmt(Stmt* s) {
    Code& k = c();
    switch (s->k) {
        case S_Nested: emitBlock(s->body); break;
        case S_ExprS: eval(s->e); k.drop(); break;
        case S_Msg: {
            static const struct { const char* n; i32 c; } col[] = {{"black", 30}, {"red", 31}, {"green", 32}, {"yellow", 33}, {"blue", 34}, {"magenta", 35}, {"cyan", 36}, {"white", 37}, {"gray", 90}};
            eval(s->e);
            i32 code = 0;
            for (auto& x : col)
                if (s->color.n && seq(s->color, x.n)) code = x.c;
            k.i32c(code);
            callRt(R_msg);
            k.drop();
            break;
        }
        case S_Assign: {
            Expr* t = s->target;
            if (t->k == E_Var) {
                VRef r = lookupVar(t);
                switch (r.k) {
                    case VK_LOCAL: eval(s->e); k.lset(r.idx); break;
                    case VK_GLOBAL: eval(s->e); coerceTop(r.code); k.gset(r.idx); break;
                    case VK_THISFIELD:
                        loadThis(); k.wrap();
                        eval(s->e);
                        coerceTop(r.code);
                        k.store64(8 + 8 * r.idx);
                        break;
                    default: break;
                }
            } else if (t->k == E_Field && !isLegacyObj(t->a[0])) {
                i32 acc = 0;
                i32 id = dynField(t, true, &acc);
                if (!id) break;
                eval(t->a[0]);
                k.i32c(id);
                eval(s->e);
                k.i32c(acc);
                callRt(R_setf);
                k.drop();
            } else if (t->k == E_Field) {
                i32 g = objField(t, true);
                if (g < 0) break;
                eval(s->e);
                k.gset((u32)g);
            } else {
                eval(t->a[0]); eval(t->a[1]); eval(s->e);
                callRt(R_setindex);
                k.drop();
            }
            break;
        }
        case S_If: {
            bool shared = s->conds.n >= 2;
            for (u32 i = 0; i < s->conds.n; i++)
                if (s->conds[i]->k != E_Input || s->conds[i]->a.n != 1) shared = false;
            u32 line = 0;
            if (shared) {
                line = newI64();
                callRt(R_input_line);
                k.lset(line);
            }
            emitIfChain(s, 0, shared, line);
            break;
        }
        case S_While: {
            k.block(); cx.depth++;
            i32 endD = cx.depth;
            k.loop(); cx.depth++;
            i32 topD = cx.depth;
            if (s->e) {
                cond(s->e);
                if (abort) break;
                k.op(I32_EQZ);
                k.brIf((u32)(cx.depth - endD));
            }
            LoopCtx lc{endD, topD, s->whileForever};
            cx.loops.push(lc);
            emitBlock(s->body);
            cx.loops.pop();
            k.br((u32)(cx.depth - topD));
            k.end(); cx.depth--;
            k.end(); cx.depth--;
            break;
        }
        case S_Break:
            if (!cx.loops.n) { fail(s->pos, S("'break' chỉ dùng được trong vòng lặp while")); break; }
            if (cx.loops.back().forever) { fail(s->pos, S("while (true) chạy vô điều kiện và không thoát được bằng break; dùng exit hoặc return")); break; }
            k.br((u32)(cx.depth - cx.loops.back().brkDepth));
            break;
        case S_Continue:
            if (!cx.loops.n) { fail(s->pos, S("'continue' chỉ dùng được trong vòng lặp while")); break; }
            k.br((u32)(cx.depth - cx.loops.back().contDepth));
            break;
        case S_Return:
            if (s->e && seq(cx.retType, "void")) { fail(s->pos, S("hàm void không được trả về giá trị")); break; }
            if (s->e) eval(s->e);
            else nilv();
            k.ret();
            break;
        case S_Exit:
            if (s->e) eval(s->e);
            else k.i64c(boxInt(0));
            callRt(R_exit);
            break;
        case S_Decl: fail(s->pos, S("khai báo biến chỉ được đặt trong global hoặc var")); break;
    }
}

void Gen::emitDeclInit(Stmt* d, i32 mod, bool global) {
    cx.mod = mod;
    M key;
    if (global) key << "g:" << d->name;
    else key << mod << ":" << d->name;
    i32* vp = vars.find(key.str());
    if (!vp) return;
    VarInfo& vi = varList[*vp];
    Code& k = c();
    if (seq(d->type, "drive")) {
        callRt(R_drive_new);
        for (u32 i = 0; i < d->list.n; i++) { eval(d->list[i]); callRt(R_drive_push); }
    } else {
        if (d->list.n > 1) {
            M m;
            m << "biến " << d->type << " '" << d->name << "' chỉ nhận một giá trị (nhiều giá trị chỉ dùng cho drive)";
            fail(d->pos, m.str());
            return;
        }
        i32 code = typeCode(d->type);
        if (d->list.n == 0) {
            if (code >= 1 && code <= 4) k.i64c(boxInt(0));
            else if (code == 5) k.i64c((i64)FALSEV);
            else if (code == 6) k.i64c(boxDouble(0));
            else strConst(S(""));
        } else {
            M w;
            w << "biến '" << d->name << "'";
            emitTyped(d->type, d->list[0], w.str());
        }
    }
    k.gset((u32)vi.global);
}

// ============================ lắp ráp module ============================
static void sigDecode(Str sig, Buf& out) {  // ghi (vec params)(vec results)
    u32 np = 0;
    while (np < sig.n && sig.p[np] != '>') np++;
    out.b(0x60);
    out.uleb(np);
    for (u32 i = 0; i < np; i++) out.b(sig.p[i] == 'i' ? VT_I32 : VT_I64);
    char r = sig.p[np + 1];
    if (r == 'v') out.uleb(0);
    else { out.uleb(1); out.b(r == 'i' ? VT_I32 : VT_I64); }
}
static void section(Buf& m, u8 id, Buf& body) {
    m.b(id);
    m.uleb(body.n);
    m.buf(body);
}

static Buf assemble(Gen& g, i32 startFn) {
    // gom type
    for (u32 i = 0; i < R_COUNT; i++) g.typeIdx(S(kRt[i].sig));
    for (u32 i = 0; i < g.funcs.n; i++) g.typeIdx(g.funcs[i]->sig);
    Buf m;
    m.raw("\0asm\1\0\0\0", 8);
    Buf s;
    s.uleb(g.types.n);
    for (u32 i = 0; i < g.types.n; i++) sigDecode(g.types[i], s);
    section(m, 1, s);
    Buf im;
    im.uleb(R_COUNT + 1);
    for (u32 i = 0; i < R_COUNT; i++) {
        im.uleb(2); im.str("rt");
        im.uleb(slen(kRt[i].name)); im.str(kRt[i].name);
        im.b(0); im.uleb(g.typeIdx(S(kRt[i].sig)));
    }
    im.uleb(2); im.str("rt"); im.uleb(3); im.str("mem");
    im.b(2); im.b(0); im.uleb(256);
    section(m, 2, im);
    Buf fs;
    fs.uleb(g.funcs.n);
    for (u32 i = 0; i < g.funcs.n; i++) fs.uleb(g.typeIdx(g.funcs[i]->sig));
    section(m, 3, fs);
    Buf gs;
    gs.uleb(g.nGlobals);
    for (u32 i = 0; i < g.nGlobals; i++) { gs.b(VT_I64); gs.b(1); gs.b(0x42); gs.sleb((i64)NILV); gs.b(0x0b); }
    section(m, 6, gs);
    Buf es;
    es.uleb(1); es.uleb(5); es.str("start"); es.b(0); es.uleb((u32)startFn);
    section(m, 7, es);
    Buf cs;
    cs.uleb(g.funcs.n);
    for (u32 i = 0; i < g.funcs.n; i++) {
        FuncRec* f = g.funcs[i];
        Buf body;
        if (f->locals.n) body.buf(f->locals);
        else body.uleb(0);
        body.buf(f->code.b);
        cs.uleb(body.n);
        cs.buf(body);
    }
    section(m, 10, cs);
    Buf ds;
    ds.uleb(1);
    ds.uleb(0); ds.b(0x41); ds.sleb((i64)USER_BASE); ds.b(0x0b);
    ds.uleb(g.data.n);
    ds.buf(g.data);
    section(m, 11, ds);
    return m;
}

static Buf generate(Vec<Module*>& mods, Vec<Str>& fileNames, bool* ok) {
    Gen g;
    g.fileNames = fileNames;
    g.nMods = fileNames.n;
    g.data.b(0);
    Module& mainMod = *mods.back();
    if (!mainMod.hasEntry) report(Pos{mainMod.id, 1, 1}, "thiếu khối bắt buộc: entry { }");
    g.buildHelpers();
    for (u32 i = 0; i < fileNames.n + 1; i++) { g.deps.push(nullptr); g.modPath.push(Str{"?", 1}); }
    for (u32 mi = 0; mi < mods.n; mi++) {
        Module* m = mods[mi];
        Vec<i32>* dv = mk<Vec<i32>>();
        for (u32 j = 0; j < m->depIds.n; j++) dv->push(m->depIds[j]);
        g.deps[m->id] = dv;
        g.modPath[m->id] = m->path;
        for (u32 i = 0; i < m->funcs.n; i++) { g.abort = false; g.registerFn(m->funcs[i], m->id, Str{"", 0}, 0); }
        auto declVar = [&](Stmt* d, bool global) {
            M k;
            if (global) k << "g:" << d->name;
            else k << m->id << ":" << d->name;
            if (g.vars.has(k.str())) {
                M e;
                if (global) e << "biến global '" << d->name << "' bị khai báo hai lần";
                else e << "biến '" << d->name << "' bị khai báo hai lần trong var";
                report(d->pos, e.str());
                return;
            }
            VarInfo vi;
            vi.global = (i32)g.nGlobals++;
            vi.code = typeCode(d->type);
            g.varList.push(vi);
            g.vars.set(sdup(k.str()), (i32)g.varList.n - 1);
        };
        for (u32 i = 0; i < m->globals.n; i++) declVar(m->globals[i], true);
        for (u32 i = 0; i < m->vars.n; i++) declVar(m->vars[i], false);
        for (u32 ci = 0; ci < m->classes.n; ci++) {
            ClassDef* c = m->classes[ci];
            if (g.classMap.has(c->name)) {
                M e;
                e << "class '" << c->name << "' bị khai báo hai lần";
                report(c->pos, e.str());
                continue;
            }
            ClassInfo* info = mk<ClassInfo>();
            info->pos = c->pos;
            info->name = c->name;
            info->mod = m->id;
            info->id = (i32)g.classList.n + 1;
            info->ctorFn = g.newFunc(S(">l"));
            SMap seenF;
            for (u32 i = 0; i < c->fields.n; i++) {
                ObjField& f = c->fields[i];
                if (seenF.has(f.name)) {
                    M e;
                    e << "trường '" << f.name << "' bị khai báo hai lần trong class '" << c->name << "'";
                    report(f.pos, e.str());
                    continue;
                }
                seenF.set(f.name, 1);
                FieldInfo fi;
                fi.name = f.name;
                fi.type = f.type;
                fi.code = typeCode(f.type);
                fi.priv = f.priv;
                fi.def = &f;
                if (i32* p = g.nameIds.find(f.name)) fi.nameId = *p;
                else { fi.nameId = (i32)g.nameIds.n + 1; g.nameIds.set(f.name, fi.nameId); }
                (f.priv ? g.fieldVisPriv : g.fieldVisPub).set(f.name, 1);
                info->fields.push(fi);
            }
            for (u32 i = 0; i < c->methods.n; i++) {
                MethodDef& md = c->methods[i];
                Str mn = md.fn->name;
                if (seq(mn, "add") || seq(mn, "rm")) {
                    M e;
                    e << "tên phương thức '" << mn << "' dành riêng cho drive";
                    report(md.fn->pos, e.str());
                    continue;
                }
                if (g.methodOf(info, mn)) {
                    M e;
                    e << "phương thức '" << mn << "' bị khai báo hai lần trong class '" << c->name << "'";
                    report(md.fn->pos, e.str());
                    continue;
                }
                MethodInfo mi;
                mi.name = mn;
                mi.def = md.fn;
                mi.priv = md.priv;
                M key;
                key << c->name << "." << mn;
                g.abort = false;
                mi.fn = g.registerFn(md.fn, m->id, sdup(key.str()), info->id);
                if (mi.fn < 0) continue;
                info->methods.push(mi);
            }
            // bảng meta trong data
            info->meta = g.dataAlloc(8 + 8 * info->fields.n);
            g.put32(info->meta, (u32)info->id);
            g.put32(info->meta + 4, info->fields.n);
            for (u32 i = 0; i < info->fields.n; i++) {
                g.put32(info->meta + 8 + 8 * i, (u32)info->fields[i].nameId);
                g.put32(info->meta + 12 + 8 * i, (u32)info->fields[i].code | (info->fields[i].priv ? 0x100u : 0u));
            }
            g.classMap.set(sdup(c->name), (i32)g.classList.n);
            g.classList.push(info);
        }
        for (u32 oi = 0; oi < m->objs.n; oi++) {
            ObjDef* o = m->objs[oi];
            if (g.objs.has(o->name)) {
                M e;
                e << "đối tượng '" << o->name << "' bị khai báo hai lần";
                report(o->pos, e.str());
                continue;
            }
            SMap* fm = mk<SMap>();
            for (u32 i = 0; i < o->fields.n; i++) {
                ObjField& f = o->fields[i];
                if (fm->has(f.name)) {
                    M e;
                    e << "trường '" << f.name << "' bị khai báo hai lần trong '" << o->name << "'";
                    report(f.pos, e.str());
                    continue;
                }
                fm->set(f.name, (i32)((g.nGlobals++ << 1) | (f.priv ? 1 : 0)));
            }
            g.objFields.push(fm);
            g.objs.set(sdup(o->name), (i32)g.objFields.n - 1);
        }
    }
    // kiểu trong chữ ký hàm / trường
    for (u32 mi = 0; mi < mods.n; mi++) {
        Module* m = mods[mi];
        for (u32 i = 0; i < m->funcs.n; i++) {
            FuncDef* f = m->funcs[i];
            g.abort = false;
            g.checkType(f->pos, f->retType);
            for (u32 j = 0; j < f->paramTypes.n; j++) { g.abort = false; g.checkType(f->pos, f->paramTypes[j]); }
        }
        for (u32 ci = 0; ci < m->classes.n; ci++) {
            ClassDef* c = m->classes[ci];
            for (u32 i = 0; i < c->fields.n; i++) { g.abort = false; g.checkType(c->fields[i].pos, c->fields[i].type); }
            for (u32 i = 0; i < c->methods.n; i++) {
                FuncDef* f = c->methods[i].fn;
                g.abort = false;
                g.checkType(f->pos, f->retType);
                for (u32 j = 0; j < f->paramTypes.n; j++) { g.abort = false; g.checkType(f->pos, f->paramTypes[j]); }
            }
        }
    }
    // hàm start: khởi tạo rồi chạy entry
    i32 startFn = g.newFunc(S(">v"));
    {
        FuncRec* r = g.rec(startFn);
        g.beginFn(r, mainMod.id, 0, true, Str{"", 0}, 0);
        g.c().i32c((i32)HEAP_START);
        g.callRt(R_init);
        Vec<Str> locals;
        SMap seen;
        g.cx.mod = mainMod.id;
        g.collectAssigned(mainMod.entry, locals, seen);
        for (u32 i = 0; i < locals.n; i++) {
            i32 gi;
            if (g.resolveGlobal(locals[i], &gi)) continue;
            u32 li = g.newI64();
            g.cx.slots.set(locals[i], (i32)li);
            g.c().i64c((i64)NILV);
            g.c().lset(li);
        }
        for (u32 mi = 0; mi < mods.n; mi++) {
            Module* m = mods[mi];
            for (u32 i = 0; i < m->globals.n; i++) { g.abort = false; g.emitDeclInit(m->globals[i], m->id, true); }
            for (u32 i = 0; i < m->vars.n; i++) { g.abort = false; g.emitDeclInit(m->vars[i], m->id, false); }
            for (u32 oi = 0; oi < m->objs.n; oi++) {
                ObjDef* o = m->objs[oi];
                i32* op = g.objs.find(o->name);
                if (!op) continue;
                for (u32 i = 0; i < o->fields.n; i++) {
                    ObjField& f = o->fields[i];
                    g.cx.mod = m->id;
                    g.abort = false;
                    i32* fp = g.objFields[*op]->find(f.name);
                    if (!fp) continue;
                    if (f.init) g.eval(f.init);
                    else g.nilv();
                    g.c().gset((u32)(*fp >> 1));
                }
            }
        }
        g.cx.mod = mainMod.id;
        g.abort = false;
        g.emitBlock(mainMod.entry);
        g.c().i64c(boxInt(0));
        g.callRt(R_exit);
        g.finishFn(r);
    }
    for (u32 i = 0; i < g.classList.n; i++) g.emitCtor(g.classList[i]);
    for (u32 i = 0; i < g.fns.n; i++) g.emitFunction(g.fns[i]);
    g.emitDispatchers();
    if (g.data.n > MAX_DATA) report(Pos{mainMod.id, 1, 1}, "chương trình quá lớn (vùng dữ liệu vượt 4 MB)");
    *ok = g_errs.n == 0;
    if (g_errs.n) return Buf();
    return assemble(g, startFn);
}
