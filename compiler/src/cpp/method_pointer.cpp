#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

// A code entry occupies the low 32 bits of a member function pointer.
// The high half holds the signed adjustment from its current class to
// the declaring subobject. Virtual addresses use a small forwarding
// function, so indirect calls never have to guess whether to read a vptr.
Id Translation::virtualAddress(const Function& fn) {
    auto [it, created] = virtualAddresses.try_emplace(&fn, Id(result.module.functions.size()));
    if (!created) return it->second;
    auto type = fn.type->sub;
    Generator adapter(*this, "$virtual." + fn.name.text, type);
    auto& body = adapter.f;
    std::vector<Id> inputs{none};
    if (type->object()) inputs.push_back(body.parameter(0, ir::Type::pointer));
    auto index = inputs.size();
    for (auto param : fn.type->parameters)
        inputs.push_back(body.parameter(0, wordType(param)));
    Value receiver{fn.type->parameters[0], inputs[index]};
    inputs[0] = adapter.dynamicTarget(fn, receiver);
    inputs[index] = receiver.id;
    auto resultId = body.emit(0, {ir::Kind::callIndirect, body.result, 0, std::move(inputs)});
    body.ret(0, body.result == ir::Type::unit ? none : resultId);
    result.module.functions.push_back(std::move(body));
    return it->second;
}

std::optional<Literal> selectMethodAddress(Unit& unit, E source, Ty expected, const Function* active,
                                           Ty context, const std::function<Ty(Function&)>& deduce) {
    auto& t = unit.types;
    if (source->form != Form::name || source->parenthesized) return {};
    auto at = source->token;
    auto split = at.text.rfind("::");
    if (split == std::string::npos) return {};
    auto rec = unit.records.find(at.text.substr(0, split));
    if (rec == unit.records.end()) return {};
    auto owner = rec->second.type;
    auto name = at.text.substr(split + 2);
    if (std::ranges::any_of(rec->second.fields, [&](auto& field) { return field.var.name.text == name; }) ||
        unit.staticMembers.contains(at.text))
        return {};
    auto find = [&](auto&& visit, Ty current) -> Ty {
        auto& cls = unit.record(current);
        auto key = current->name + "::" + name;
        if (unit.staticMembers.contains(key) ||
            std::ranges::any_of(cls.fields, [&](auto& f) { return f.var.name.text == name; }))
            return nullptr;
        if (cls.usingMethods.contains(name) || unit.functionTemplates.contains(key) ||
            std::ranges::any_of(cls.methods, [&](auto f) { return f->name.text == key; }))
            return current;
        Ty result{};
        for (auto edge : cls.bases) {
            if (auto declaring = visit(visit, edge.type)) {
                if (result) fail(at, "ambiguous member function");
                result = declaring;
            }
        }
        return result;
    };
    auto declaring = find(find, owner);
    if (!declaring) return {};
    auto path = unit.base(owner, declaring);
    if (!path) return {};
    if (path->offset == none) fail(at, "ambiguous member function");
    if (!unit.accessibleBase(owner, *path, active, context)) fail(at, "inaccessible base class");
    auto token = at;
    token.text = name;
    std::vector<ArgumentType> actual;
    if (expected) {
        for (auto p : expected->sub->parameters)
            actual.push_back({p->reference() ? p->sub : p, p->tag == Tag::Reference});
    }
    auto choices = memberCandidates(unit, path->type, token, actual, source->templateId(), bool(expected));
    struct Candidate {
        Function* symbol;
        Ty signature;
        Access access;
    };
    std::vector<Candidate> viable;
    bool found = false;
    for (auto [syntax, subobject] : choices) {
        auto& fn = *syntax;
        if (!fn.method()) continue;
        found = true;
        if (expected) {
            auto type = expected->sub;
            auto params = std::span(fn.type->parameters);
            if (type->constMethod != params.front()->sub->readOnly || type->refQualifier != fn.refQualifier ||
                !std::ranges::equal(params.subspan(1), type->parameters))
                continue;
        }
        auto result = fn.type->sub;
        if (result->undeduced()) result = deduce(fn);
        if (result->undeduced()) fail(at, "cannot deduce method return type");
        auto& params = fn.type->parameters;
        auto signature = t.function(result, {params.begin() + 1, params.end()}, params.front()->sub->readOnly,
                                    fn.refQualifier);
        if (!expected || expected->sub == signature) viable.push_back({syntax, signature, subobject.access});
    }
    if (!found) return {};
    if (!expected &&
        (std::ranges::any_of(choices, [](auto& item) { return !item.fn->method(); }) ||
         (!source->templateId() && unit.functionTemplates.contains(path->type->name + "::" + name))))
        fail(at, "ambiguous member function address");
    if (viable.empty()) fail(at, "no matching member function address");
    auto better = [&](const auto& a, const auto& b) {
        return preferredTemplate(*a.symbol, *b.symbol, a.signature->parameters.size() + 1);
    };
    auto best = &viable.front();
    for (auto& item : viable)
        if (better(item, *best)) best = &item;
    for (auto& item : viable)
        if (&item != best && !better(*best, item)) fail(at, "ambiguous member function address");
    auto& fn = *best->symbol;
    auto signature = best->signature;
    unit.deprecated(at, fn.flags.attributes);
    if (fn.flags.deleted) fail(at, "use of deleted function");
    if (!unit.accessible(path->type, best->access, active, context)) fail(at, "inaccessible function");
    if (fn.flags.immediate) fail(at, "cannot take the address of an immediate function");
    return Literal{t.memberPointer(fn.owner, signature), unit.functionSymbol(fn)};
}

std::optional<Value> Generator::methodAddress(E source, Ty expected) {
    if (source->form != Form::name) return {};
    resolveTemplate(source);
    auto deduce = [&](Function& fn) {
        auto candidate = tx.callableFor(fn);
        if (candidate.id == none) fail(source->token, "cannot deduce method return type");
        tx.define(candidate);
        return fn.type->sub;
    };
    auto value = selectMethodAddress(unit, source, expected, active,
                                     inDefaultMember ? self.type : staticContext, deduce);
    if (!value) return {};
    return Value{value->type,
                 unevaluated ? constant(0, value->type) : functionConstant(value->bits, source->token)};
}

} // namespace advcc::cpp
