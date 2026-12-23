// Copyright (C) 2026 những người đóng góp 2oLang
// SPDX-License-Identifier: GPL-3.0-or-later
// Chương trình này là phần mềm tự do: bạn có thể phân phối lại và/hoặc sửa đổi nó theo các điều khoản của
// Giấy phép Công cộng GNU phiên bản 3 hoặc (tuỳ bạn chọn) bất kỳ phiên bản nào sau đó. Xem file LICENSE.
// Chương trình được phân phối với hy vọng hữu ích nhưng KHÔNG CÓ BẢO HÀNH NÀO.

// 2oLang compiler - bộ sinh mã máy trực tiếp từ AST
//
// Biểu diễn giá trị lúc chạy (một từ máy: 4 byte trên i386, 8 byte trên x86_64):
//   bit thấp = 1   : số nguyên (n << 1 | 1), tràn thì tự đổi sang số thực
//   0              : nil
//   2 / 4          : false / true
//   con trỏ chẵn   : đối tượng heap, từ đầu là mã kiểu (1 float, 2 string, 3 drive)
#pragma once
#include <map>
#include <set>
#include <string>

#include "common.hpp"
#include "image.hpp"

// mods: thứ tự phụ thuộc, module chính nằm cuối. rt: module runtime (chế độ "raw").
std::vector<uint8_t> generate(const Target& t, Module& rt, std::vector<Module*>& mods);

// Mã kiểm tra khoảng giá trị lúc gán (rt_coerce): 0 = không kiểm tra
//   1 int, 2 short, 3 char, 4 long, 5 bool, 6 float / double / long double
inline int typeCode(const std::string& t) {
    if (t == "int") return 1;
    if (t == "short") return 2;
    if (t == "char") return 3;
    if (t == "long") return 4;
    if (t == "bool") return 5;
    if (t == "float" || t == "double" || t == "long double") return 6;
    return 0;
}

struct FnInfo {
    std::string scope;  // phương thức nằm trong nhóm nào ("" = gốc class)
    int cls = 0;  // id class nếu là phương thức, 0 nếu không
    int label = -1;
    size_t arity = 0;
    bool raw = false;
    bool defined = false;
    const FuncDef* def = nullptr;
    int mod = 0;
    Pos pos;
};

struct ObjInfo {
    Pos pos;
    std::map<std::string, std::pair<uint32_t, bool>> fields;  // tên -> (offset data, private)
};

struct FieldInfo {
    std::string name, type;
    int nameId = 0;  // id duy nhất của tên trường (chung cho mọi class)
    int code = 0;
    bool priv = false;  // private hoặc protected (chặn ở ranh giới class)
    bool prot = false;  // protected: nhóm con dùng được
    std::string scope, bare;
    const ObjField* def = nullptr;
};

struct MethodInfo {
    const FuncDef* def = nullptr;
    bool priv = false;
    bool prot = false;
    std::string scope, bare;
    std::string key;  // khoá trong Gen::fns: "Class.method"
};

struct ClassInfo {
    Pos pos;
    std::string name;
    int id = 0;  // bắt đầu từ 1
    int mod = 0;
    std::vector<FieldInfo> fields;
    std::map<std::string, MethodInfo> methods;
    int ctorLabel = -1;
};

struct LoopCtx {
    int brk, cont;
    bool forever;
};

struct Ctx {
    bool raw = false;
    std::string scope;  // trong phương thức: nhóm hiện tại ("" = gốc class)
    bool isEntry = false;
    int mod = 0;
    std::map<std::string, int32_t> slots;  // tên -> offset so với ebp
    std::vector<LoopCtx> loops;
    int retLabel = 0;
    int cls = 0;           // trong phương thức của class: id class (trường được dùng không cần "this.")
    std::string retType;   // kiểu hàm đã ghi ("" nếu không ghi)
};

struct Gen {
    const Target& tg;
    int W;
    Asm as;
    std::vector<uint8_t> data;
    std::map<std::string, FnInfo> fns;
    std::map<std::string, ObjInfo> objs;
    std::map<std::string, uint32_t> vars;  // "g:ten" hoặc "<mod>:ten"
    std::map<int, std::vector<int>> deps;   // module -> các module nó #import
    std::map<int, std::string> modPath;     // module -> đường dẫn file
    std::map<std::string, ClassInfo> classes;
    std::vector<ClassInfo*> classList;                 // theo id - 1
    std::map<std::string, int> nameIds;                // tên trường -> id
    std::map<std::string, std::pair<bool, bool>> fieldVis;  // tên trường -> (có public, có private)
    std::map<uint32_t, int> offType;                   // offset data của biến/trường có kiểu -> typeCode
    uint32_t callerCellOff = 0;                         // ô data: id class của nơi đang gọi phương thức (0 = ngoài class)
    uint32_t callerCell() {
        if (!callerCellOff) callerCellOff = dataAlloc(W);
        return callerCellOff;
    }
    std::map<std::string, int> dispLabels;             // "tên/số tham số" -> nhãn bộ điều phối phương thức
    std::map<std::string, uint32_t> strPool, cstrPool;
    std::map<uint64_t, uint32_t> floatPool;
    Ctx cx;

    explicit Gen(const Target& t) : tg(t), W(t.bits / 8), as(t.bits / 8) {}

    // ---- vùng data ----
    uint32_t dataAlloc(size_t n);
    void putWord(uint32_t off, uint64_t v, int bytes);
    uint32_t strObj(const std::string& s);
    uint32_t cstr(const std::string& s);
    uint32_t floatObj(double d);
    int64_t intMax() const { return W == 8 ? (int64_t(1) << 62) - 1 : (int64_t(1) << 30) - 1; }

    // ---- hàm / biến ----
    int fnLabel(const std::string& name);
    void registerFn(const FuncDef& f, int mod, bool raw, const std::string& key = "", int cls = 0, const std::string& scope = "");
    // 0: không thấy, 1: thấy, 2: mơ hồ (nhiều file import cùng khai báo tên đó; ambig = danh sách file)
    int resolveVar(const std::string& name, int32_t& off, bool& local, std::string* ambig = nullptr) const;
    void loadVar(const Expr& e);
    void storeVar(const Expr& e);
    std::pair<uint32_t, bool> objField(const Expr& e, bool forWrite);

    // ---- phát mã ----
    void emitFunction(const FnInfo& fi, const FuncDef& f);
    void emitMain(Module& mainMod, std::vector<Module*>& mods);
    void emitDeclInit(const Stmt& d, int mod, bool global);
    void collectAssigned(const Block& b, std::vector<std::string>& out, std::set<std::string>& seen);
    void emitBlock(const Block& b);
    void emitStmt(const Stmt& s);
    void eval(const Expr& e);
    void evalCall(const Expr& e);
    bool evalIntrinsic(const Expr& e);
    void evalRawBinary(const Expr& e);
    void callRt(const std::string& name, int nargs);
    void callRtWith(const std::string& name, const std::vector<const Expr*>& args);
    void jumpIfFalse(const Expr& e, int label);
    void emitSyscall();
    void emitExit();
    void needLiteral(const Expr& e, const char* what);

    // ---- kiểu / class ----
    void coerceEax(int code);
    void litCheck(const std::string& type, const Expr& e, const std::string& what);
    void emitTyped(const std::string& type, const Expr& e, const std::string& what);
    const FieldInfo* thisField(const std::string& name, const Pos* pos = nullptr) const;
    std::set<std::string> groupNames;  // mọi tên nhóm .Ten { } của các class
    const Expr* stripGroups(const Expr& e, std::string& qname) const;  // obj.A.B.x -> (obj, "A.B.x")
    bool selfCall(const Expr& e);  // ten(...) trong phương thức: gọi phương thức cùng class theo quy tắc nhóm
    bool isLegacyObj(const Expr& base) const;
    struct DynF { int nameId, access; const Expr* base; };
    DynF dynField(const Expr& e, bool forWrite);  // (nameId, quyền truy cập, biểu thức đối tượng)
    void evalDynField(const Expr& e);
    void storeDynField(const Expr& target, const Expr& value);
    void loadThisField(const FieldInfo& f);
    void storeThisField(const FieldInfo& f);
    void emitCtor(ClassInfo& ci);
    int dispLabel(const std::string& name, size_t nargs);
    void emitDispatchers();
    std::vector<const ClassInfo*> classesWith(const std::string& method, size_t nargs) const;
    void methodCall(const Expr& e);
    bool broadcastCall(const Expr& e);
    void checkType(const Pos& p, const std::string& t);
};
