#pragma once

#include "syntax.hpp"
#include <functional>

namespace advcc::ts {

enum class Tag {
    unit,
    number,
    i64,
    u64,
    boolean,
    string,
    record,
    shape,
    array,
    callable,
    optional,
    missing,
    literal,
    sum,
    tuple
};

enum Missing : unsigned { hasUndefined = 1, hasNull = 2, both = 3 };

struct Field {
    std::string name;
    Ty type;
    bool immutable;
    Id offset;
    bool optional{};
    Visibility visibility{};
    Record* owner{};
    bool restricted() const { return visibility != Visibility::public_; }
    Id ordinal{};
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
    unsigned missing{};
    std::vector<Word> text{};
    std::vector<Ty> arms{};
    Id minimum = none;
    bool variadic{};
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
    bool zeroable() const { return missing ? (missing & hasUndefined) != 0 : !managed(); }
    bool pair() const {
        if (tag == Tag::optional) return !element->managed() || element->pair();
        if (tag == Tag::array && readOnly) {
            // Widening the element's nullability cannot erase a concrete
            // array's one-cell stride or its interface layout table.
            auto item = element->tag == Tag::optional ? element->element : element;
            return item->tag == Tag::shape;
        }
        return tag == Tag::shape;
    }
    Id width() const { return pair() ? 2 : 1; }
};

inline const Type unit{Tag::unit, ir::Type::unit, "void"};
inline const Type number{Tag::number, ir::Type::f64, "number"};
inline const Type i64{Tag::i64, ir::Type::i64, "i64"};
inline const Type u64{Tag::u64, ir::Type::u64, "u64"};
inline const Type boolean{Tag::boolean, ir::Type::mask, "boolean"};
inline const Type stringType{Tag::string, ir::Type::pointer, "string"};
inline Type missingType(std::string name, unsigned mask) {
    Type type{Tag::missing, ir::Type::pointer, std::move(name)};
    type.missing = mask;
    return type;
}
inline const auto nullType = missingType("null", hasNull);
inline const auto undefinedType = missingType("undefined", hasUndefined);
inline const auto nullishType = missingType("null | undefined", both);
inline Ty missingOnly(unsigned mask) {
    return mask == hasNull ? &nullType : mask == hasUndefined ? &undefinedType : &nullishType;
}
inline Ty definite(Ty t) {
    return t && t->tag == Tag::optional ? t->element : t;
}
inline bool stringLike(Ty t) {
    return t == &stringType || t->tag == Tag::literal;
}
std::string_view typeName(Ty t);
Ty alternative(Ty src, Ty sum);

inline bool arrayLike(Ty t) {
    return t->tag == Tag::array || t->tag == Tag::tuple;
}
inline bool objectCondition(Ty type) {
    auto t = definite(type);
    return t->tag == Tag::shape || t->tag == Tag::record || arrayLike(t) || t->tag == Tag::callable;
}
// A generic class has one observable constructor for all specializations.
// Array denotes both fixed tuples and ordinary arrays.
inline bool instanceOf(Ty type, const Record* target) {
    if (!target) return arrayLike(type);
    for (auto t = type; t && t->tag == Tag::record && t->declaration; t = t->base)
        if (t->declaration == target || t->declaration->origin == target) return true;
    return false;
}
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
    bool written{};
    bool inactive{};
    Function* guard{};
    Id ordinal{};
    bool boxed() const { return captured && written; }
    Id captureWidth() const { return boxed() ? 1 : type->width(); }
};

struct Program {
    std::deque<Module> modules;
    std::vector<Module*> order;
    std::vector<Module*> initialization;
    std::deque<Binding> bindings;
    std::deque<Type> types;
    Id fieldCount{};
    unsigned aliasDepth{};
    Module* collectionModule{};
    void loadCollections();
    Ty tupleOf(Types fields, bool readOnly, const Token& at);
    unsigned instantiations{}, instantiationDepth{};
    void signature(Function& fn);
    Types arguments(Module& module, const Parameters& params, Types args, const Token& at);
    Types infer(Module& module, const Parameters& params, const std::vector<Variable>& formal,
                const std::vector<E>& args, std::size_t start, const Token& at,
                const std::function<Ty(const E&)>& getType);
    Function& instantiate(Function& pattern, Types arguments, const Token& at);
    Ty instantiate(Record& pattern, Types arguments, const Token& at);
    Ty instantiate(Alias& pattern, Types arguments, const Token& at);
    Ty optional(Ty value, unsigned flags);
    Ty combine(Ty a, Ty b, const Token& at);
    Ty stringLiteral(const Token& token);
    Ty resolve(Alias& alias);
    Ty arrayOf(Ty element, bool readOnly = false);
    Ty functionOf(std::vector<Ty> parameters, Ty result, Id minimum, bool variadic);
    Ty literal(std::vector<Field> fields, bool shape = false);
    Ty utility(Module& module, const TypeName& name);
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
