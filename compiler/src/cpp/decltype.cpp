#include "generator.hpp"
#include "parser.hpp"

namespace advcc::cpp {
namespace {

Ty expressionType(Types& t, E e, Value v) {
    // The parenthesized case follows the expression category. The bare
    // declaration keeps e.g. a named reference, or a member's declared cv.
    if (!e->parenthesized && (e->form == Form::name || e->form == Form::member))
        return v.declared ? v.declared : v.type;
    if (v.place || v.type->tag == Tag::Function) return t.reference(v.type, v.expiring);
    return v.type;
}

Ty pointerMatch(Types& types, Ty pattern, Ty actual, const Token& at) {
    if (pattern->tag == Tag::Auto) return types.qualified(actual, pattern->readOnly || actual->readOnly);
    if (pattern->memberPointer() && actual->memberPointer() && actual->name == pattern->name) {
        auto member = *pattern;
        member.sub = pointerMatch(types, pattern->sub, actual->sub, at);
        return types.get(std::move(member));
    }
    if (!pattern->pointer() || !actual->pointer()) fail(at, "auto pointer requires a pointer initializer");
    auto matched = pointerMatch(types, pattern->sub, actual->sub, at);
    return types.qualified(types.pointer(matched), pattern->readOnly || actual->readOnly);
}
} // namespace

Ty Generator::deduce(Ty pattern, E e, Value v, const Token& at) {
    if (pattern == t.exact) return expressionType(t, e, v);
    return deduceAutoType(t, pattern, v.type, v.lvalue(), at);
}

Ty deduceAutoType(Types& t, Ty pattern, Ty actual, bool lvalue, const Token& at) {
    if (pattern->reference()) {
        if (actual->tag == Tag::Void) fail(at, "cannot bind a reference to void");
        auto target = pointerMatch(t, pattern->sub, actual, at);
        bool forward = pattern->tag == Tag::RReference && pattern->sub == t.deduced;
        bool rv = pattern->tag == Tag::RReference && !(forward && lvalue);
        return t.reference(target, rv);
    }
    auto source = t.plain(actual);
    if (actual->tag == Tag::Array) source = t.pointer(actual->sub);
    if (actual->tag == Tag::Function) source = t.pointer(actual);
    return pointerMatch(t, pattern, source, at);
}

TypeContext Generator::typeContext() {
    return {unit, [this](E e) { return expressionType(t, e, inspect(e)); }, [this] { tx.synchronize(); }};
}

Ty Generator::resolveType(Ty type, const Token& at) {
    if (!type || !type->needsLookup()) return type;
    return typeContext().resolve(type, at);
}

void Generator::resolveTemplate(E e) {
    if (e->pendingTemplate || !e->arguments.empty() || (e->form == Form::name && e->type))
        typeContext().resolve(*e);
}

void Parser::resolveValueTemplate(Unit& unit, Expr& e, bool substituting) {
    auto& pattern = *e.pendingTemplate;
    auto& result = instantiate(unit, pattern, std::move(e.arguments),
                               substituting && !pattern.leadingConstraint.empty());
    if (pattern.concept_) {
        if (!result.type) fail(e.token, "recursive concept definition");
        e.form = Form::literal;
        e.token.text = result.satisfied ? "true" : "false";
    } else
        e.token.text = result.name;
    e.arguments.clear();
    e.pendingTemplate = nullptr;
}

// Queries in explicit template arguments refer to the caller's scope. A
// declaration such as auto t = make_tuple(...) need not have a type at parse
// time. Never enter the query itself into the specialization cache.
void TypeContext::resolve(Expr& e) const {
    for (auto& arg : e.arguments)
        arg.type = resolve(arg.type, e.token);
    if (e.pendingTemplate) {
        Parser::resolveValueTemplate(unit, e, substituting);
        if (synchronize) synchronize();
    }
    if (e.form == Form::name && e.type && e.type->needsLookup()) {
        auto owner = resolve(e.type, e.token);
        e.token.text = Parser::memberKey(unit, owner, e.token);
        e.type = nullptr;
    }
}

// The constant evaluator has no runtime local storage. Resolve names that
// depend only on its types before passing an assertion or condition to it.
void Generator::prepareConstant(E e) {
    if (!e) return;
    std::vector<E> pending{e};
    while (!pending.empty()) {
        auto next = pending.back();
        pending.pop_back();
        resolveTemplate(next);
        if (next->type && next->type->needsLookup()) next->type = resolveType(next->type, next->token);
        pending.insert(pending.end(), next->args.begin(), next->args.end());
    }
}

void Generator::completeConstant(Variable& var) {
    var.type = resolveType(var.type, var.name);
    prepareConstant(var.init);
    prepareConstantDeclaration(unit, var, active ? active->owner : staticContext);
    unit.pendingConstants.erase(var.name.text);
}

Ty TypeContext::resolve(Ty type, const Token& at) const {
    if (!type || !type->needsLookup()) return type;
    struct Guard {
        Unit& unit;
        ~Guard() { --unit.queryDepth; }
    } guard{unit};
    if (++unit.queryDepth > 128) fail(at, "type query recursion limit exceeded");
    auto& t = unit.types;
    if (type->tag == Tag::Query) {
        auto expression = unit.queries.at(type->count);
        Ty target;
        if (auto pattern = expression->pendingTemplate) {
            auto args = expression->arguments;
            for (auto& arg : args)
                arg.type = resolve(arg.type, at);
            target =
                Parser::instantiate(unit, *pattern, std::move(args),
                                    substituting && (pattern->alias || !pattern->leadingConstraint.empty()))
                    .type;
            if (!target) fail(at, "recursive incomplete specialization");
            if (synchronize) synchronize();
            if (target->needsLookup()) target = resolve(target, at);
        } else
            target = expressionType(expression);
        if (!type->name.empty()) {
            auto member = at;
            member.text = type->name.substr(2);
            auto key = Parser::memberKey(unit, target, member);
            auto it = unit.aliases.find(key);
            if (it == unit.aliases.end()) fail(at, "unknown nested type '" + member.text + "'");
            target = resolve(it->second, member);
        }
        return type->readOnly ? t.qualified(target) : target;
    }
    auto sub = resolve(type->sub, at);
    if (type->reference()) {
        if (sub == t.unit) fail(at, "reference to void");
        return t.reference(sub, type->tag == Tag::RReference);
    }
    if (type->pointer()) {
        if (sub->reference()) fail(at, "pointer to reference");
        return t.qualified(t.pointer(sub), type->readOnly);
    }
    if (type->memberPointer()) {
        if (sub->reference() || sub == t.unit) fail(at, "invalid member pointer type");
        return t.qualified(t.memberPointer(unit.memberClass(type), sub), type->readOnly);
    }
    if (type->tag == Tag::Array) return t.array(sub, type->count);
    if (type->tag == Tag::Function) {
        std::vector<Ty> params;
        for (auto param : type->parameters)
            params.push_back(resolve(param, at));
        return t.function(sub, params, type->constMethod, type->refQualifier);
    }
    fail(at, "unsupported decltype context");
}

// Parameter names are in scope for trailing return types. These dummy
// addresses and speculative evaluations never enter the emitted module.
void Generator::resolveSignature(Function& syntax) {
    active = &syntax;
    std::vector<Ty> params;
    for (auto& p : syntax.parameters) {
        p.type = resolveType(p.type, p.name);
        if (p.type->tag == Tag::Array) p.type = t.pointer(p.type->sub);
        if (p.type->tag == Tag::Function) p.type = t.pointer(p.type);
        if (p.type->tag == Tag::Void) fail(p.name, "parameter has void type");
        params.push_back(p.type);
        auto slot = constant(0, t.pointer(t.unit));
        if (p.name.text == "this")
            self = {p.type->sub, slot, true};
        else
            define(p.name, {p.type->reference() ? p.type->sub : p.type, slot, true, false, p.type});
    }
    auto target = resolveType(syntax.type->sub, syntax.name);
    if (target->tag == Tag::Array || target->tag == Tag::Function)
        fail(syntax.name, "invalid function return type");
    syntax.type = t.function(target, std::move(params));
}
} // namespace advcc::cpp
