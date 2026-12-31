#include "ast.hpp"

namespace advcc::cpp {

Ty Unit::typeInfo(Ty subject, const Token& at) {
    auto info = records.find("std::type_info");
    if (info == records.end() || info->second.size != 1) fail(at, "typeid requires <typeinfo>");
    if (subject->reference()) subject = subject->sub;
    while (subject->tag == Tag::Array)
        subject = subject->sub;
    if (subject->tag == Tag::Record && !record(subject).size)
        fail(at, "typeid requires a complete class type");
    if (subject->undeduced()) fail(at, "typeid requires a concrete type");
    return types.qualified(info->second.type);
}

Variable& Unit::descriptor(Ty subject, const Token& at) {
    if (subject->reference()) subject = subject->sub;
    subject = types.plain(subject);
    if (auto it = typeDescriptors.find(subject); it != typeDescriptors.end()) return *it->second;
    // A TU defining a virtual class needs the same nominal identity even
    // when no expression in that TU names std::type_info. The descriptor
    // has no observable data. Its sole cell supplies a unique address.
    auto name = at;
    name.text = "$typeinfo" + std::to_string(typeDescriptors.size());
    auto& var = globals.emplace_back(name, types.qualified(types.natural));
    var.flags.constant = true;
    constants.emplace(name.text, Literal{types.natural, 0});
    typeDescriptors.emplace(subject, &var);
    return var;
}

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

bool readOnly(Ty type) {
    while (type->tag == Tag::Array)
        type = type->sub;
    return type->readOnly;
}

namespace {
bool sameLayer(Ty a, Ty b) {
    return a->tag == b->tag && (a->pointer() || (a->memberPointer() && a->name == b->name));
}
} // namespace

Qualification qualification(Types& types, Ty from, Ty to) {
    // At every changed level all intervening pointers must themselves
    // be const. In particular int** cannot initialize const int**, but
    // it can initialize const int* const*.
    bool safe = true, outerConst = true;
    for (;;) {
        if (from == to) return {true, safe};
        if (from->tag == Tag::Array && to->tag == Tag::Array && from->count == to->count) {
            from = from->sub;
            to = to->sub;
            continue;
        }
        if (readOnly(from) != readOnly(to) && (!readOnly(to) || !outerConst)) safe = false;
        if (!sameLayer(from, to)) return {types.plain(from) == types.plain(to), safe};
        outerConst &= to->readOnly;
        from = from->sub;
        to = to->sub;
    }
}

Ty compositeQualification(Types& types, Ty a, Ty b) {
    if (a == b) return a;
    if (a->tag == Tag::Array && b->tag == Tag::Array && a->count == b->count) {
        auto element = compositeQualification(types, a->sub, b->sub);
        return element ? types.array(element, a->count) : nullptr;
    }
    if (sameLayer(a, b)) {
        auto sub = compositeQualification(types, a->sub, b->sub);
        if (!sub) return nullptr;
        auto layer = *a;
        layer.sub = sub;
        layer.readOnly = a->readOnly || b->readOnly || a->sub != b->sub;
        return types.get(std::move(layer));
    }
    if (types.plain(a) != types.plain(b)) return nullptr;
    return types.qualified(a, readOnly(a) || readOnly(b));
}

void checkConstCast(Types& types, const Token& at, Ty from, Ty to) {
    bool ref = to->reference();
    auto target = ref ? to->sub : to;
    if (target->memberPointer() && from->memberPointer() && target->name != from->name)
        fail(at, "const_cast cannot change member pointer class");
    if ((!ref && !target->pointer() && !target->memberPointer()) || (!ref && target->codePointer()) ||
        target->tag == Tag::Function || !qualification(types, from, target).similar)
        fail(at, "const_cast requires similar object pointers, data member pointers or references");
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

Index Unit::cells(Ty type, const detail::SourcePosition& where) {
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
