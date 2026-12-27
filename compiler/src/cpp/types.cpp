#include "ast.hpp"

namespace advcc::cpp {

Ty Types::reference(Ty to, bool rv) {
    if (to->reference()) {
        rv &= to->tag == Tag::RReference;
        to = to->sub;
    }
    return get({rv ? Tag::RReference : Tag::Reference, to});
}

Ty Types::qualified(Ty type, bool readOnly) {
    if (type->reference() || type->tag == Tag::Function) return type;
    if (type->tag == Tag::Array) return array(qualified(type->sub, readOnly), type->count);
    if (type->readOnly == readOnly) return type;
    auto t = *type;
    t.readOnly = readOnly;
    return get(std::move(t));
}

Ty Types::function(Ty result, std::vector<Ty> parameters, bool constMethod, RefQualifier ref) {
    Type f{Tag::Function, result};
    f.constMethod = constMethod;
    f.refQualifier = ref;
    for (Ty& p : parameters)
        p = plain(p);
    f.parameters = std::move(parameters);
    return get(std::move(f));
}

ir::Type wordType(Ty type) {
    switch (type->tag) {
    case Tag::Void:
        return ir::Type::unit;
    case Tag::Double:
        return ir::Type::f64;
    case Tag::MemberPointer:
        return type->memberFunction() ? ir::Type::pointer : ir::Type::u64;
    case Tag::UInt:
        return ir::Type::u64;
    case Tag::Bool:
    case Tag::Char:
    case Tag::Int:
        return ir::Type::i64;
    case Tag::Enum:
        return wordType(type->sub);
    case Tag::Pointer:
    case Tag::Reference:
    case Tag::RReference:
    case Tag::Null:
    case Tag::Function:
    case Tag::Array:
    case Tag::Record:
        return ir::Type::pointer;
    case Tag::Query:
    case Tag::Auto:
        break;
    }
    throw std::logic_error("type deduction incomplete");
}

std::string describe(Ty type) {
    using enum Tag;
    if (type->readOnly) {
        auto t = *type;
        t.readOnly = false;
        if (type->pointer() || type->memberPointer()) return describe(&t) + " const";
        return "const " + describe(&t);
    }
    switch (type->tag) {
    case Void:
        return "void";
    case Bool:
        return "bool";
    case Char:
        return "char";
    case Int:
        return "int";
    case UInt:
        return "unsigned";
    case Double:
        return "double";
    case Null:
        return "nullptr";
    case Query:
        return "decltype(...)";
    case Auto:
        return type->name.empty() ? "auto" : type->name;
    case MemberPointer:
        return describe(type->sub) + " " + type->name + "::*";
    case Pointer:
        return describe(type->sub) + "*";
    case Reference:
        return describe(type->sub) + "&";
    case RReference:
        return describe(type->sub) + "&&";
    case Array:
        return describe(type->sub) + "[" + std::to_string(type->count) + "]";
    case Function: {
        std::string s = describe(type->sub) + "(";
        for (auto p : type->parameters) {
            if (s.back() != '(') s += ", ";
            s += describe(p);
        }
        s += ")";
        if (type->constMethod) s += " const";
        if (type->refQualifier == RefQualifier::lvalue) s += " &";
        if (type->refQualifier == RefQualifier::rvalue) s += " &&";
        return s;
    }
    case Record:
    case Enum:
        return type->name;
    }
    throw std::logic_error("unknown type");
}

Index Unit::cells(Ty type, const Location& where) const {
    if (type->tag == Tag::Void || type->tag == Tag::Auto || type->tag == Tag::Query ||
        type->tag == Tag::Function)
        throw Error(where, "incomplete object type '" + describe(type) + "'");
    if (type->tag == Tag::Record) {
        auto n = record(type).size;
        if (!n) throw Error(where, "incomplete type '" + describe(type) + "'");
        return n;
    }
    if (type->tag == Tag::Array) {
        const auto count = Word(type->count) * cells(type->sub, where);
        if (!count || count >= none) throw Error(where, "invalid array size");
        return Index(count);
    }
    return 1;
}
} // namespace advcc::cpp
