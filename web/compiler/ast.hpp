// 2oLang web compiler - AST và token (freestanding)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "base.hpp"

enum TK : u8 { T_Ident, T_Int, T_Float, T_Str, T_Op, T_Eof };
struct Token {
    TK kind = T_Eof;
    Str text;
    i64 ival = 0;
    double fval = 0;
    Pos pos;
    bool nl = false;
};

enum EK : u8 { E_Int, E_Float, E_Str, E_Nil, E_Bool, E_Var, E_Field, E_Index, E_Call, E_Method, E_Unary, E_Binary, E_Random, E_Input, E_Chord, E_List, E_Sys, E_New };
struct Expr {
    EK k = E_Nil;
    Pos pos;
    i64 i = 0;
    double f = 0;
    Str s;
    Vec<Expr*> a;
};

struct Stmt;
struct Block {
    Vec<Stmt*> s;
};
enum SK : u8 { S_Decl, S_Assign, S_ExprS, S_Msg, S_If, S_While, S_Break, S_Continue, S_Return, S_Exit, S_Nested };
struct Stmt {
    SK k = S_ExprS;
    Pos pos;
    Str name, type;
    bool db = false;
    Vec<Expr*> list;
    Expr* target = nullptr;
    Expr* e = nullptr;
    Str color;
    Vec<Expr*> conds;
    Vec<Block*> blocks;
    bool whileForever = false;
    Block body;
};

struct FuncDef {
    Pos pos;
    Str name, retType;
    Vec<Str> params, paramTypes;
    Block body;
};
struct ObjField {
    Pos pos;
    Str name, type;
    bool priv = false;
    Expr* init = nullptr;
};
struct ObjDef {
    Pos pos;
    Str name;
    Vec<ObjField> fields;
};
struct MethodDef {
    FuncDef* fn = nullptr;
    bool priv = false;
};
struct ClassDef {
    Pos pos;
    Str name;
    Vec<ObjField> fields;
    Vec<MethodDef> methods;
};
struct ImportDecl {
    Pos pos;
    Str path;
    bool lib = false;
};
struct Module {
    int id = 0;
    Str path;
    bool hasGlobal = false, hasVar = false, hasEntry = false;
    Pos globalPos, varPos, entryPos;
    Vec<Stmt*> globals, vars;
    Vec<FuncDef*> funcs;
    Vec<ObjDef*> objs;
    Vec<ClassDef*> classes;
    Block entry;
    Vec<ImportDecl> imports;
    Vec<int> depIds;
};
