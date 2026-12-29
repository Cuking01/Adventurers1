#pragma once

#include "syntax.hpp"

namespace advcc::ts {

enum class Tag { unit, number, i64, u64, boolean, string, record, shape, array, callable };

struct Field {
    std::string name;
    Ty type;
    bool immutable;
    Id offset;
};

struct Type {
    Tag tag;
    ir::Type abi;
    std::string name;
    Ty element{};
    std::vector<Field> fields{};
    Id cells = 0;
    Record* declaration{};
    Ty base{};
    std::vector<Function*> methods{};
    std::vector<Ty> parameters{};
    bool readOnly{};
    Id method(std::string_view key) const {
        for (Id i = 0; i < methods.size(); ++i)
            if (methods[i]->name.text == key) return i;
        return none;
    }
    const Field* find(std::string_view key) const {
        for (auto& field : fields)
            if (field.name == key) return &field;
        return nullptr;
    }
    bool managed() const { return abi == ir::Type::pointer; }
    bool pair() const {
        return tag == Tag::shape || (tag == Tag::array && readOnly && element->tag == Tag::shape);
    }
    Id width() const { return pair() ? 2 : 1; }
};

inline const Type unit{Tag::unit, ir::Type::unit, "void"};
inline const Type number{Tag::number, ir::Type::f64, "number"};
inline const Type i64{Tag::i64, ir::Type::i64, "i64"};
inline const Type u64{Tag::u64, ir::Type::u64, "u64"};
inline const Type boolean{Tag::boolean, ir::Type::mask, "boolean"};
inline const Type stringType{Tag::string, ir::Type::pointer, "string"};

inline bool integer(Ty t) {
    return t == &i64 || t == &u64;
}
inline bool numeric(Ty t) {
    return integer(t) || t == &number;
}
inline bool compare(std::string_view op) {
    return op == "==" || op == "!=" || op == "===" || op == "!==" || op == "<" || op == "<=" || op == ">" ||
           op == ">=";
}
inline bool bitwise(std::string_view op) {
    return op == "&" || op == "|" || op == "^" || op == "<<" || op == ">>" || op == ">>>";
}

struct Binding {
    Ty type;
    bool immutable;
    bool global;
    Id slot = none;
    Id extra = none;
    Function* owner{};
    bool captured{};
};

struct Program {
    std::deque<Module> modules;
    std::vector<Module*> order;
    std::deque<Binding> bindings;
    std::deque<Type> types;
    Ty arrayOf(Ty element, bool readOnly = false);
    Ty functionOf(std::vector<Ty> parameters, Ty result);
    Ty literal(std::vector<Field> fields);
    Ty resolve(Module& module, const TypeName& name);
    void declare(Record& record, unsigned depth = 0);
    void checkContracts(Record& record);
};

Ty primitive(std::string_view name);
bool compatible(Ty src, Ty dest);
void assignable(Ty src, Ty dest, const Token& at);
void check(Program& program);
Object lower(Program& program);

} // namespace advcc::ts
