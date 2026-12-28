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
                                           Ty context, const std::function<Ty(Function&)>& deduce,
                                           bool substituting) {
    auto& t = unit.types;
    if (source->form != Form::name || source->parenthesized) return {};
    auto at = source->token;
    auto split = memberSeparator(at.text);
    if (split == std::string::npos) return {};
    auto rec = unit.records.find(at.text.substr(0, split));
    if (rec == unit.records.end()) return {};
    auto owner = rec->second.type;
    auto name = at.text.substr(split + 2);
    // Resolve the whole name before splitting instance and static
    // candidates. A sibling field can make a function lookup ambiguous.
    auto path = unit.memberPath(owner, name, true, active, context);
    std::vector<Function*> conversions;
    if (source->type && name.starts_with("operator ") &&
        unit.memberTemplateNames.contains(conversionTemplate)) {
        // A conversion template is indexed independently of the target
        // spelling. Deduce the written target before receiver matching.
        auto candidate = unit.memberPath(owner, conversionTemplate, true, active, context);
        if (candidate) {
            if (candidate->offset == none)
                rejectOperand(substituting, at, "ambiguous conversion template address");
            auto key = at;
            key.text = candidate->type->name + "::" + conversionTemplate;
            if (unit.functionTemplates.contains(key.text))
                for (auto fn : Parser::specialize(unit, key, {}, {{source->type, false}}))
                    if (fn->type->sub == source->type) conversions.push_back(fn);
            if (!conversions.empty()) {
                // Keep both kinds on the same class. A closer declaration
                // hides that target in its own bases.
                if (!path || unit.base(candidate->type, path->type))
                    path = candidate;
                else if (unit.base(path->type, candidate->type))
                    conversions.clear();
                else
                    rejectOperand(substituting, at, "ambiguous conversion function address");
            }
        }
    }
    if (!path) return {};
    if (path->offset == none) {
        const auto& fields = unit.record(path->type).fields;
        bool data = std::ranges::any_of(fields, [&](auto& f) { return f.var.name.text == name; });
        rejectOperand(substituting, at, data ? "ambiguous data member" : "ambiguous member function");
    }
    if (!unit.accessibleBase(owner, *path, active, context))
        rejectOperand(substituting, at, "inaccessible base class");
    auto token = at;
    token.text = name;
    auto actual = callbackArguments(expected ? expected->sub : nullptr);
    auto choices = memberCandidates(unit, path->type, token, actual, source->templateId(), bool(expected));
    if (!expected && !conversions.empty())
        rejectOperand(substituting, at, "conversion template address requires a target type");
    for (auto fn : conversions)
        choices.push_back({fn, {fn->owner, 0, fn->flags.access}});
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
    if (!expected && (std::ranges::any_of(choices, [](auto& item) { return !item.fn->method(); }) ||
                      (!source->templateId() && unit.hasFunctionTemplate(path->type->name + "::" + name))))
        rejectOperand(substituting, at, "ambiguous member function address");
    if (viable.empty()) rejectOperand(substituting, at, "no matching member function address");
    auto better = [&](const auto& a, const auto& b) {
        return preferredTemplate(*a.symbol, *b.symbol, a.signature->parameters.size() + 1);
    };
    auto best = &viable.front();
    for (auto& item : viable)
        if (better(item, *best)) best = &item;
    for (auto& item : viable)
        if (&item != best && !better(*best, item))
            rejectOperand(substituting, at, "ambiguous member function address");
    auto& fn = *best->symbol;
    auto signature = best->signature;
    unit.deprecated(at, fn.flags.attributes);
    if (fn.flags.deleted) rejectOperand(substituting, at, "use of deleted function");
    if (!unit.accessible(path->type, best->access, active, context))
        rejectOperand(substituting, at, "inaccessible function");
    if (fn.flags.immediate)
        rejectOperand(substituting, at, "cannot take the address of an immediate function");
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
