#include "generator.hpp"

namespace advcc::cpp {

Id Generator::address(Index index, bool global) {
    return f.emit(block, {global ? ir::Kind::global : ir::Kind::local, ir::Type::pointer, index});
}

Id Generator::offset(Id base, Index delta) {
    if (!delta) return base;
    return op(Op::ADD, ir::Type::pointer, {base, constant(delta, t.natural)});
}

Id Generator::load(Id pointer, Ty type) {
    return f.emit(block, {ir::Kind::load, wordType(type), 0, {pointer}});
}

void Generator::store(Id pointer, Id value) {
    f.emit(block, {ir::Kind::store, ir::Type::unit, 0, {pointer, value}});
}

Id Generator::temporary(Ty type, const Token& at) {
    Index start = f.locals;
    Index count = unit.cells(type, at.location);
    if (Word(start) + count >= none) fail(at, "local storage exceeds VM address space");
    f.locals += count;
    if (!type->object()) f.scalars.push_back(start);
    return address(start);
}

Value Generator::read(Value v, const Token& at) {
    if (v.type->tag == Tag::Array) return {t.pointer(v.type->sub), v.id};
    if (v.type->tag == Tag::Function) return {t.pointer(v.type), v.id};
    if (v.type->tag == Tag::Record) return v;
    if (v.type->tag == Tag::Void) fail(at, "expression does not produce a value");
    return {t.plain(v.type), v.place ? load(v.id, v.type) : v.id};
}

Value Generator::comparison(Id mask, bool invert) {
    if (invert) return {t.boolean, op(Op::ADD, t.boolean, {mask, constant(1, t.integer)})};
    return {t.boolean, op(Op::NEG, t.boolean, {mask})};
}

Value Generator::asBool(Value value, const Token& at, bool flip) {
    auto x = read(value, at);
    if (x.type == t.boolean && !flip) return x;
    if (x.type == t.real) {
        Id eq = op(Op::FEQ, ir::Type::mask, {x.id, constant(0, t.real)});
        return comparison(eq, !flip);
    }
    if (!x.type->integral() && !x.type->pointer() && x.type != t.null)
        fail(at, "cannot use '" + describe(x.type) + "' as a condition");
    return comparison(op(flip ? Op::EQ : Op::NE, ir::Type::mask, {x.id, constant(0, t.integer)}));
}

Value Generator::convert(Value value, Ty to, const Token& at, bool explicitCast) {
    if (to->reference()) return {to->sub, bind(value, to, at), true};
    to = t.plain(to);
    if (to == t.unit && explicitCast) return {t.unit, none};
    Value x = read(value, at);
    if (x.type == to) return x;
    if (to == t.boolean) return asBool(x, at);
    if (x.type->numeric() && to->numeric()) {
        Op code = numericCast(x.type, to);
        if (code == Op::MOV && wordType(x.type) == wordType(to)) return {to, x.id};
        return {to, op(code, to, {x.id})};
    }
    if (to->pointer()) {
        if (x.type == t.null) return {to, x.id};
        if (x.type->pointer()) {
            bool related = t.plain(x.type->sub) == t.plain(to->sub) || t.plain(to->sub) == t.unit;
            bool strips = x.type->sub->readOnly && !to->sub->readOnly;
            if (explicitCast || (related && !strips)) return {to, x.id};
        }
        if (x.type->integral() &&
            (explicitCast || (f.nodes[x.id].kind == ir::Kind::constant && !f.nodes[x.id].data)))
            return {to, op(Op::MOV, to, {x.id})};
    }
    if (explicitCast && x.type->pointer() && to->integral()) return {to, op(Op::MOV, to, {x.id})};
    fail(at, "cannot convert '" + describe(x.type) + "' to '" + describe(to) + "'");
}

Id Generator::bind(Value value, Ty ref, const Token& at) {
    Ty target = ref->sub;
    if (value.place && t.plain(value.type) == t.plain(target)) {
        if (value.type->readOnly && !target->readOnly) fail(at, "reference discards const");
        if (ref->tag == Tag::RReference) fail(at, "cannot bind rvalue reference to lvalue");
        return value.id;
    }
    if (!target->readOnly && ref->tag != Tag::RReference)
        fail(at, "expected modifiable lvalue for reference");
    Value converted = convert(value, target, at);
    if (target->object()) return converted.id;
    Id slot = temporary(target, at);
    store(slot, converted.id);
    return slot;
}

Value Generator::lookup(const Token& token) {
    const auto& name = token.text;
    for (auto i = scopes.rbegin(); i != scopes.rend(); ++i) {
        auto it = i->find(name);
        if (it != i->end()) return it->second;
    }
    if (auto it = tx.globals.find(name); it != tx.globals.end()) {
        const auto& g = it->second;
        Id a = address(g.address, true);
        if (g.type->reference()) return {g.type->sub, load(a, g.type), true};
        return {g.type, a, true};
    }
    if (auto it = unit.constants.find(name); it != unit.constants.end()) {
        auto [type, bits] = it->second;
        return {type, constant(bits, type)};
    }
    if (auto it = tx.functions.find(name); it != tx.functions.end()) {
        if (it->second.size() != 1) fail(token, "address of overloaded function requires a target type");
        const auto& decl = it->second.front();
        if (decl.system || decl.id == none)
            fail(token, "cannot take address of external function '" + name + "'");
        return {decl.syntax->type, f.emit(block, {ir::Kind::function, ir::Type::pointer, decl.id})};
    }
    fail(token, "undeclared identifier '" + name + "'");
}

void Generator::define(const Token& name, Value value) {
    if (!name.text.empty() && !scopes.back().emplace(name.text, value).second)
        fail(name, "redeclaration of '" + name.text + "'");
}

void Generator::assign(Value lhs, Value rhs, const Token& at) {
    if (!lhs.place || lhs.type->readOnly || lhs.type->tag == Tag::Array)
        fail(at, "expected a modifiable lvalue");
    store(lhs.id, convert(rhs, lhs.type, at).id);
}

namespace {
Ty arrayBound(Types& t, const Variable& var) {
    auto type = var.type;
    if (type->tag != Tag::Array || type->count) return type;
    if (!var.init) fail(var.name, "missing array bound");
    auto n = var.init->args.size();
    if (var.init->token.kind == TokenKind::string)
        n = characters(var.init->token).size() + 1;
    else if (var.init->form != Form::list)
        fail(var.name, "expected an array initializer");
    if (!n || n >= none) fail(var.name, "invalid array bound");
    return t.array(type->sub, Index(n));
}
} // namespace

void Generator::initialize(Id dest, Ty type, E init, const Token& at) {
    if (type->tag == Tag::Array) {
        if (init && init->token.kind == TokenKind::string && t.plain(type->sub) == t.character) {
            auto text = characters(init->token);
            if (text.size() >= type->count) fail(at, "string does not fit including its terminator");
            for (Index i = 0; i < type->count; ++i)
                store(offset(dest, i), constant(i < text.size() ? text[i] : 0, t.character));
            return;
        }
        if (init && (init->form != Form::list || init->args.size() > type->count))
            fail(at, "invalid array initializer");
        Index stride = unit.cells(type->sub, at.location);
        for (Index i = 0; i < type->count; ++i)
            initialize(offset(dest, i * stride), type->sub,
                       init && i < init->args.size() ? init->args[i] : nullptr, at);
        return;
    }
    while (init && init->form == Form::list) {
        if (init->args.size() > 1) fail(at, "too many scalar initializers");
        init = init->args.empty() ? nullptr : init->args[0];
    }
    if (type->reference()) {
        if (!init) fail(at, "reference requires an initializer");
        store(dest, bind(eval(init), type, at));
        return;
    }
    store(dest, init ? convert(eval(init), type, at).id : constant(0, type));
}

void Generator::local(const Variable& var) {
    if (var.flags.internal || var.flags.external) fail(var.name, "unsupported local storage class");
    Ty type = arrayBound(t, var);
    if (type->tag == Tag::Auto || (type->reference() && type->sub->tag == Tag::Auto)) {
        if (!var.init) fail(var.name, "auto requires an initializer");
        auto value = eval(var.init);
        if (type->reference()) {
            Ty ref = t.reference(type->sub->readOnly ? t.qualified(value.type) : value.type,
                                 type->tag == Tag::RReference && !value.place);
            define(var.name, {ref->sub, bind(value, ref, var.name), true});
            return;
        }
        value = read(value, var.name);
        type = t.qualified(value.type, type->readOnly);
        auto slot = temporary(type, var.name);
        define(var.name, {type, slot, true});
        store(slot, value.id);
        return;
    }
    if (type->reference()) {
        if (!var.init) fail(var.name, "reference requires an initializer");
        define(var.name, {type->sub, bind(eval(var.init), type, var.name), true});
        return;
    }
    auto slot = temporary(type, var.name);
    define(var.name, {type, slot, true});
    if (var.init)
        initialize(slot, type, var.init, var.name);
    else if (type->readOnly)
        fail(var.name, "const object requires an initializer");
}

void Translation::allocate() {
    auto& data = result.module.globals;
    for (auto& v : unit.globals) {
        if (v.flags.external) fail(v.name, "no external storage binding");
        v.type = arrayBound(unit.types, v);
        if (v.type->tag == Tag::Auto) {
            if (!v.init) fail(v.name, "auto requires an initializer");
            v.type = unit.types.qualified(evaluateConstant(unit, v.init).type, v.type->readOnly);
        }
        Index n = unit.cells(v.type, v.name.location);
        if (n > 1'000'000 || data.size() + n > 1'000'000) fail(v.name, "excessive static storage");
        if (functions.contains(v.name.text) ||
            !globals.emplace(v.name.text, Global{v.type, Index(data.size() + 1)}).second)
            fail(v.name, "redefinition of '" + v.name.text + "'");
        data.resize(data.size() + n);
    }
}
} // namespace advcc::cpp
