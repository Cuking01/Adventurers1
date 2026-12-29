#pragma once

#include "syntax.hpp"

namespace advcc::ts {

enum class Tag { unit, number, i64, u64, boolean };

struct Type {
    Tag tag;
    ir::Type abi;
    std::string name;
};

inline const Type unit{Tag::unit, ir::Type::unit, "void"};
inline const Type number{Tag::number, ir::Type::f64, "number"};
inline const Type i64{Tag::i64, ir::Type::i64, "i64"};
inline const Type u64{Tag::u64, ir::Type::u64, "u64"};
inline const Type boolean{Tag::boolean, ir::Type::mask, "boolean"};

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
};

struct Program {
    std::deque<Module> modules;
    std::vector<Module*> order;
    std::deque<Binding> bindings;
};

void check(Program& program);
Object lower(Program& program);

} // namespace advcc::ts
