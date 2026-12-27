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

std::optional<Value> Generator::methodAddress(E source, Ty expected) {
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
    auto path = memberOwner(owner, name, true);
    if (!path) return {};
    if (path->offset == none) fail(at, "ambiguous member function");
    if (!unit.accessibleBase(owner, *path, active, inDefaultMember ? self.type : staticContext))
        fail(at, "inaccessible base class");
    resolveTemplate(source);
    auto token = at;
    token.text = name;
    std::vector<ArgumentType> actual;
    if (expected) {
        for (auto p : expected->sub->parameters)
            actual.push_back({p->reference() ? p->sub : p, p->tag == Tag::Reference});
    }
    auto choices = memberCandidates(unit, path->type, token, actual, source->arguments, bool(expected));
    tx.synchronize();
    struct Candidate {
        Callable symbol;
        Ty signature;
        Access access;
    };
    std::vector<Candidate> viable;
    bool found = false;
    for (auto [syntax, subobject] : choices) {
        auto& fn = *syntax;
        if (!fn.method()) continue;
        found = true;
        auto& group = tx.functions.at(fn.name.text);
        auto entry = std::ranges::find(group, syntax, &Callable::syntax);
        if (entry == group.end()) fail(at, "missing method declaration");
        auto candidate = *entry;
        if (expected) {
            auto type = expected->sub;
            auto params = std::span(fn.type->parameters);
            if (type->constMethod != params.front()->sub->readOnly || type->refQualifier != fn.refQualifier ||
                !std::ranges::equal(params.subspan(1), type->parameters))
                continue;
        }
        if (fn.type->sub->undeduced()) {
            candidate = tx.require(candidate);
            if (candidate.id == none) fail(at, "cannot deduce method return type");
            tx.define(candidate);
        }
        auto& params = fn.type->parameters;
        auto signature = t.function(fn.type->sub, {params.begin() + 1, params.end()},
                                    params.front()->sub->readOnly, fn.refQualifier);
        if (!expected || expected->sub == signature)
            viable.push_back({candidate, signature, subobject.access});
    }
    if (!found) return {};
    if (viable.empty()) fail(at, "no matching member function address");
    auto better = [&](const auto& a, const auto& b) {
        return preferredTemplate(*a.symbol.syntax, *b.symbol.syntax, a.signature->parameters.size() + 1);
    };
    auto best = &viable.front();
    for (auto& item : viable)
        if (better(item, *best)) best = &item;
    for (auto& item : viable)
        if (&item != best && !better(*best, item)) fail(at, "ambiguous member function address");
    auto& fn = *best->symbol.syntax;
    auto signature = best->signature;
    unit.deprecated(at, fn.flags.attributes);
    auto selected = requireSelected(at, best->symbol, path->type, best->access);
    if (fn.flags.immediate) fail(at, "cannot take the address of an immediate function");
    auto target = selected.id;
    if (fn.virtualSlot != none && !unevaluated) target = tx.virtualAddress(fn);
    auto type = t.memberPointer(fn.owner, signature);
    if (unevaluated) return Value{type, constant(0, type)};
    if (target == none) fail(at, "member function has no definition");
    return Value{type, f.emit(block, {ir::Kind::function, ir::Type::pointer, target})};
}
} // namespace advcc::cpp
