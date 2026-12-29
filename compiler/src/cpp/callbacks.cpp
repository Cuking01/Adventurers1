#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

E Generator::functionName(E expr) const {
    if (expr->form == Form::unary && expr->token.text == "&") expr = expr->args[0];
    if (expr->form != Form::name) return nullptr;
    auto& name = expr->token.text;
    if (!tx.functions.contains(name) && !unit.functionTemplates.contains(name) && !unit.importingClass(name))
        return nullptr;
    if (!expr->globalName() && localName(name)) return nullptr;
    return expr;
}

// A conversion template is indexed by its internal name, not the
// spelled result of &C::operator T. It needs a member pointer target.
E Generator::conversionTemplateAddress(E expr) const {
    if (expr->form != Form::unary || expr->token.text != "&" ||
        !unit.memberTemplateNames.contains(conversionTemplate))
        return nullptr;
    auto source = expr->args.front();
    if (source->form != Form::name || !source->type || source->parenthesized) return nullptr;
    auto& name = source->token.text;
    if (!name.contains("::operator ")) return nullptr;
    auto owner = unit.records.find(name.substr(0, memberSeparator(name)));
    if (owner == unit.records.end()) return nullptr;
    auto path = unit.memberPath(owner->second.type, conversionTemplate, true, active,
                                inDefaultMember ? self.type : staticContext);
    return path ? source : nullptr;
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
    E member = expr->form == Form::unary && expr->token.text == "&" ? expr->args[0] : expr;
    if (member->form == Form::member) {
        auto value = memberValue(member, expected);
        return member == expr ? value : unary(expr, value);
    }
    E source = functionName(expr);
    if (!source) return eval(expr);
    resolveTemplate(source);
    return callbackAddress(source, expected);
}

Value Generator::memberValue(E member, Ty expected) {
    resolveTemplate(member);
    auto name = member->token;
    name.text = member->member;
    // The expression naming the object is evaluated exactly once, even
    // for a static function. Data members retain their cv and category.
    auto receiver = object(member);
    if (auto value = field(receiver, name)) {
        if (member->templateId()) fail(name, "expected a member template");
        return *value;
    }
    if (!hasMethod(receiver.type, name.text)) fail(name, "unknown data member '" + name.text + "'");
    auto owner = resolve(receiver, name, true);
    name.text = owner.type->name + "::" + name.text;
    Expr source{Form::name, name};
    source.arguments = member->arguments;
    source.explicitTemplate = member->explicitTemplate;
    // Keep the function lvalue until unary & or function-to-pointer decay.
    return callbackAddress(&source, expected ? t.reference(expected->sub) : nullptr);
}

Value Generator::callbackAddress(E source, Ty expected) {
    auto& at = source->token;
    auto signature = expected ? expected->sub : nullptr;
    std::vector<Function*> group;
    if (!source->templateId()) {
        for (const auto& [name, visible] : source->ordinaryNames()) {
            if (!tx.functions.contains(name)) continue;
            for (auto& item : tx.functions.at(name))
                if (!visible || visible->contains(*item.syntax)) group.push_back(item.syntax);
        }
    }
    auto pointer = selectCallback(unit, source, signature, std::move(group), active,
                                  inDefaultMember ? self.type : staticContext, [&](Function& fn) {
                                      auto candidate = tx.callableFor(fn);
                                      if (candidate.id == none)
                                          fail(at, "cannot deduce callback return type");
                                      tx.define(candidate);
                                      return fn.type->sub;
                                  });
    auto id = unevaluated ? constant(0, pointer.type) : functionConstant(pointer.bits, at);
    if (!expected || expected->reference()) return {pointer.type->sub, id, true};
    return {t.plain(expected), id};
}

std::vector<ArgumentType> callbackArguments(Ty signature) {
    std::vector<ArgumentType> types;
    if (signature)
        for (Ty p : signature->parameters)
            types.emplace_back(p->reference() ? p->sub : p, p->tag == Tag::Reference);
    return types;
}

Literal selectCallback(Unit& unit, E source, Ty signature, std::vector<Function*> group,
                       const Function* active, Ty context, const std::function<Ty(Function&)>& deduce,
                       bool substituting) {
    const auto& at = source->token;
    auto owner = unit.importingClass(at.text);
    std::vector<MemberChoice> imports;
    if (owner) {
        // Gather the entire overload set, including derived declarations
        // that hide matching base signatures. Resolve access only after
        // choosing the best match, at the using-declaration.
        auto member = at;
        member.text.erase(0, owner->name.size() + 2);
        auto types = callbackArguments(signature);
        if (!signature && !source->templateId() && unit.hasFunctionTemplate(at.text))
            rejectOperand(substituting, at,
                          "function template address requires a target type or explicit arguments");
        imports = memberCandidates(unit, owner, member, types, source->templateId(), bool(signature));
        group.clear();
        for (auto& item : imports)
            group.push_back(item.fn);
    } else {
        // Taking an address uses only the ordinary set. The target signature
        // does not contribute any associated namespaces.
        for (const auto& [name, visible] : source->ordinaryNames()) {
            if (!unit.functionTemplates.contains(name)) continue;
            if (!signature && !source->templateId() && (!visible || !visible->templates.empty()))
                rejectOperand(substituting, at,
                              "function template address requires a target type or explicit arguments");
            auto target = at;
            target.text = name;
            auto types = callbackArguments(signature);
            auto instances = signature ? Parser::specialize(unit, target, source->arguments, types, visible)
                                       : addressSpecializations(unit, target, source->arguments, visible);
            group.insert(group.end(), instances.begin(), instances.end());
        }
    }
    // Without an explicit target neither a static nor an instance
    // overload can be discarded merely because of the address syntax.
    if (!signature && std::ranges::any_of(group, [](auto fn) { return fn->method(); }) &&
        std::ranges::any_of(group, [](auto fn) { return !fn->method(); }))
        rejectOperand(substituting, at, "ambiguous function address");
    struct Candidate {
        Function* fn;
        Ty signature;
    };
    std::vector<Candidate> viable;
    for (auto fn : group) {
        if (fn->method() || (signature && signature->parameters != fn->type->parameters)) continue;
        auto type = fn->type;
        if (type->sub->undeduced() || type->sub->needsLookup()) {
            auto result = deduce(*fn);
            if (result->undeduced()) fail(at, "cannot deduce callback return type");
            type = unit.types.function(result, type->parameters);
        }
        if (!signature || type == signature) viable.push_back({fn, type});
    }
    if (viable.empty()) rejectOperand(substituting, at, "no matching function address for '" + at.text + "'");
    auto better = [&](const Candidate& a, const Candidate& b) {
        return signature && preferredTemplate(*a.fn, *b.fn, signature->parameters.size());
    };
    auto match = &viable.front();
    for (auto& candidate : viable)
        if (better(candidate, *match)) match = &candidate;
    for (auto& candidate : viable)
        if (&candidate != match && !better(*match, candidate))
            rejectOperand(substituting, at, "ambiguous function address");
    auto& fn = *match->fn;
    unit.deprecated(at, fn.flags.attributes);
    if (fn.flags.deleted) rejectOperand(substituting, at, "address of deleted function");
    if (fn.flags.immediate)
        rejectOperand(substituting, at, "cannot take the address of an immediate function");
    auto access = fn.flags.access;
    if (owner) access = std::ranges::find(imports, &fn, &MemberChoice::fn)->receiver.access;
    if (fn.owner && !unit.accessible(owner ? owner : fn.owner, access, active, context))
        rejectOperand(substituting, at, "inaccessible static function");
    return {unit.types.pointer(match->signature), unit.functionSymbol(fn)};
}

Index Unit::functionSymbol(Function& fn) {
    if (auto it = functionNumbers.find(&fn); it != functionNumbers.end()) return it->second;
    // If we saw a prototype first, keep its identity across redeclarations.
    if (fn.body) {
        for (Index i = 0; i < functionSymbols.size(); ++i) {
            const auto& other = *functionSymbols[i];
            if (other.body || !other.sameDeclaration(fn)) continue;
            functionSymbols[i] = &fn;
            return functionNumbers[&fn] = i + 1;
        }
    }
    functionSymbols.push_back(&fn);
    return functionNumbers[&fn] = Index(functionSymbols.size());
}

Function& Unit::symbolicFunction(Word value, const Token& at) {
    auto number = functionNumber(value);
    if (!number || number > functionSymbols.size()) fail(at, "invalid constant function pointer");
    auto& fn = *functionSymbols[number - 1];
    if (!fn.body)
        for (auto& item : functions)
            if (item.body && item.sameDeclaration(fn)) return item;
    return fn;
}

Callable Translation::callableFor(Function& fn) {
    if (declared < unit.functions.size()) synchronize();
    auto& group = overloads(fn.name);
    auto entry = std::ranges::find(group, &fn, &Callable::syntax);
    if (entry == group.end()) {
        // A constexpr table can be declared between a forward declaration
        // and its definition. The IR overload set retains just the latter.
        entry = std::ranges::find_if(group, [&](auto& c) { return c.syntax->sameDeclaration(fn); });
    }
    if (entry == group.end()) fail(fn.name, "missing function declaration");
    return require(*entry);
}

Word Translation::functionCode(Word value, const Token& at) {
    auto& fn = unit.symbolicFunction(value, at);
    Id target;
    if (fn.virtualSlot != none) {
        target = virtualAddress(fn);
    } else {
        auto callable = callableFor(fn);
        if (callable.system || callable.id == none)
            fail(at, "cannot take address of external function '" + fn.name.text + "'");
        target = callable.id;
    }
    return withFunctionNumber(value, target + 1);
}

Id Generator::functionConstant(Word value, const Token& at) {
    auto code = tx.functionCode(value, at);
    auto entry = f.emit(block, {ir::Kind::function, ir::Type::pointer, functionNumber(code) - 1});
    auto delta = withFunctionNumber(code, 0);
    return delta ? op(Op::ADD, ir::Type::pointer, {entry, constant(delta, t.natural)}) : entry;
}

// Frozen objects store symbolic function numbers. Walk their declared layout
// so integer fields with identical bits are never treated as relocations.
void Translation::materializeFunctions(Index slot, Ty type, const Token& at, const ActiveMembers* members,
                                       Index offset) {
    if (unit.functionSymbols.empty()) return;
    if (type->codePointer() || type->functionReference()) {
        auto raw = result.module.globals.at(slot);
        if (!raw) return;
        auto code = functionCode(raw, at);
        result.module.globals.at(slot) = code;
        functionCells.push_back(slot);
    } else if (type->tag == Tag::Array) {
        if (!type->sub->codePointer() && !type->sub->object()) return;
        auto stride = unit.cells(type->sub, at.location);
        for (Index i = 0; i < type->count; ++i)
            materializeFunctions(slot + i * stride, type->sub, at, members, offset + i * stride);
    } else if (type->tag == Tag::Record) {
        auto& r = unit.record(type);
        if (r.union_) {
            // The same word can contain an integer or a symbolic callback.
            // Relocate only the alternative selected in the constant image.
            if (!members) fail(at, "missing union initializer information");
            auto found = members->find({offset, r.depth});
            if (found != members->end())
                materializeFunctions(slot, found->second->var.type, at, members, offset);
            return;
        }
        for (auto& b : r.bases)
            materializeFunctions(slot + b.offset, b.type, at, members, offset + b.offset);
        for (auto& field : r.fields)
            materializeFunctions(slot + field.offset, field.var.type, at, members, offset + field.offset);
    }
}
} // namespace advcc::cpp
