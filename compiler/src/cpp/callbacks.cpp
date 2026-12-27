#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

E Generator::functionName(E expr) const {
    if (expr->form == Form::unary && expr->token.text == "&") expr = expr->args[0];
    if (expr->form != Form::name) return nullptr;
    auto& name = expr->token.text;
    if (!tx.functions.contains(name) && !unit.functionTemplates.contains(name)) return nullptr;
    if (localName(name)) return nullptr;
    return expr;
}

// Taking the address of an overload set uses the target signature exactly.
// Unlike calling an overload, this cannot apply a numeric conversion or a
// default argument. Template parameters can be deduced from that signature.
Value Generator::contextual(E expr, Ty expected) {
    auto target = expected && expected->reference() ? expected->sub : expected;
    if (target && target->memberFunction() && expr->form == Form::unary && expr->token.text == "&")
        if (auto value = methodAddress(expr->args[0], target)) return *value;
    if (!expected || (!expected->pointer() && !expected->reference()) ||
        expected->sub->tag != Tag::Function) {
        auto value = eval(expr);
        if (value.type->tag == Tag::Record && (expr->listElement || expr->form == Form::list))
            value.listSource = expr;
        checkListConversion(unit, expr, value.type, expected, {}, staticContext, active);
        return value;
    }
    // The name denotes the function itself. Taking its address produces a
    // pointer prvalue, which cannot bind to a reference to that function.
    if (expected->reference() && expr->form == Form::unary) return eval(expr);
    E source = functionName(expr);
    if (!source) return eval(expr);
    resolveTemplate(source);
    auto& at = source->token;
    auto signature = expected->sub;
    std::vector<Callable> group;
    if (source->arguments.empty() && tx.functions.contains(at.text)) group = tx.functions.at(at.text);
    if (unit.functionTemplates.contains(at.text)) {
        std::vector<std::pair<Ty, bool>> types;
        for (Ty p : signature->parameters)
            types.emplace_back(p->reference() ? p->sub : p, p->tag == Tag::Reference);
        auto instances = Parser::specialize(unit, at, source->arguments, types);
        tx.synchronize();
        for (auto fn : instances)
            group.push_back(tx.functions.at(fn->name.text).front());
    }
    std::vector<Callable*> viable;
    for (auto& candidate : group) {
        auto& fn = *candidate.syntax;
        if (fn.method() || signature->parameters != fn.type->parameters) continue;
        if (fn.type->sub->undeduced()) {
            candidate = tx.require(candidate);
            if (candidate.id == none) fail(at, "cannot deduce callback return type");
            tx.define(candidate);
        }
        if (signature != fn.type) continue;
        viable.push_back(&candidate);
    }
    if (viable.empty()) fail(at, "no matching function address for '" + at.text + "'");
    auto better = [&](auto a, auto b) {
        return preferredTemplate(*a->syntax, *b->syntax, signature->parameters.size());
    };
    auto match = viable.front();
    for (auto candidate : viable)
        if (better(candidate, match)) match = candidate;
    for (auto candidate : viable)
        if (candidate != match && !better(match, candidate)) fail(at, "ambiguous function address");
    auto& fn = *match->syntax;
    unit.deprecated(at, fn.flags.attributes);
    if (fn.flags.deleted) fail(at, "address of deleted function");
    if (fn.owner && !accessible(fn.owner, fn.flags.access)) fail(at, "inaccessible static function");
    *match = tx.require(*match);
    if (match->system || match->id == none) fail(at, "cannot take address of external function");
    auto id = f.emit(block, {ir::Kind::function, ir::Type::pointer, match->id});
    return expected->reference() ? Value{signature, id, true} : Value{t.plain(expected), id};
}
} // namespace advcc::cpp
