#include "explicit_object.hpp"
#include "comparison.hpp"
#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
void addParameters(ir::Function& f, Ty type) {
    if (type->sub->object()) f.parameter(0, ir::Type::pointer); // hidden result object
    for (auto param : type->parameters)
        f.parameter(0, wordType(param));
}

ir::Function prototype(const Function& f) {
    auto result = f.type->sub;
    ir::Function fn(f.name.text, result->object() || result->undeduced() ? ir::Type::unit : wordType(result));
    addParameters(fn, f.type);
    if (!f.emitsBody()) {
        // The linker replaces this placeholder before optimization. Its
        // argument/result shape is checked by the normal IR verifier too.
        fn.blocks[0].end = {ir::End::trap, fn.constant(0, 1)};
    }
    return fn;
}

} // namespace

void Translation::declare(Function& f) {
    if (f.type->needsLookup()) {
        Generator probe(*this, "$signature", unit.types.unit);
        probe.resolveSignature(f);
    }
    if (f.name.text == "__builtin_sys") {
        auto& t = unit.types;
        if (f.body || f.flags.internal || f.templateInstance ||
            f.type != t.function(t.natural, {t.natural, t.pointer(t.unit), t.natural}))
            fail(f.name, "invalid declaration or definition of __builtin_sys");
    }
    auto& group = functions[f.name.text];
    Callable* symbol = nullptr;
    for (auto& c : group) {
        if (c.syntax->inherited != f.inherited) continue;
        bool mixed = c.syntax->method() != f.method();
        if (mixed || c.syntax->refQualifier != f.refQualifier) {
            // A ref-qualified declaration cannot coexist with an unqualified
            // member of the same explicit parameter list, even across cv.
            // A static and an instance overload need distinct lists too.
            if (mixed || c.syntax->refQualifier == RefQualifier::none ||
                f.refQualifier == RefQualifier::none) {
                auto params = [](const Function& fn) {
                    return std::span(fn.type->parameters).subspan(fn.method());
                };
                auto same = [&](Ty a, Ty b) { return unit.types.plain(a) == unit.types.plain(b); };
                if (std::ranges::equal(params(*c.syntax), params(f), same)) {
                    if (mixed) fail(f.name, "static and non-static members require different parameters");
                    fail(f.name, "cannot mix ref-qualified and unqualified member overloads");
                }
            }
            continue;
        }
        if (c.syntax->type->parameters != f.type->parameters) continue;
        if (c.syntax->restriction != f.restriction) {
            if (auto other = c.syntax->restriction;
                other && f.restriction &&
                std::ranges::equal(other->spelling, f.restriction->spelling, {}, &Token::text, &Token::text))
                fail(f.name, "duplicate constrained member declaration");
            continue;
        }
        auto previous = c.syntax->flags.placeholder;
        auto current = f.flags.placeholder;
        if (bool(previous) != bool(current) || (previous && (previous->name.text != current->name.text ||
                                                             previous->arguments != current->arguments)))
            fail(f.name, "conflicting placeholder constraint on return type");
        if (c.syntax->type != f.type) fail(f.name, "conflicting function return type");
        if (f.body && c.syntax->body) fail(f.name, "function redefinition");
        if (f.refQualifier != RefQualifier::none) fail(f.name, "duplicate ref-qualified member declaration");
        f.flags.attributes = c.syntax->flags.attributes =
            unit.merge(c.syntax->flags.attributes, f.flags.attributes);
        for (std::size_t i = 0; i < f.parameters.size(); ++i) {
            auto& existing = c.syntax->parameters[i];
            auto& fresh = f.parameters[i];
            if (fresh.init && existing.init) fail(fresh.name, "repeated default argument");
            if (!fresh.init)
                fresh.init = existing.init;
            else
                existing.init = fresh.init;
        }
        f.flags.inlined = c.syntax->flags.inlined |= f.flags.inlined;
        f.flags.internal |= c.syntax->flags.internal;
        if (!f.body) {
            if (!c.syntax->body) c.syntax->flags.external |= f.flags.external;
            return;
        }
        symbol = &c;
        break;
    }
    bool hasDefault = false;
    for (const auto& p : f.parameters) {
        if (hasDefault && !p.init && !p.expandedParameter) fail(p.name, "missing trailing default argument");
        hasDefault |= p.init != nullptr;
    }
    if (!symbol) symbol = &group.emplace_back(&f);
    if (f.type->sub->undeduced()) {
        // This translation unit is already parsed. A prototype can precede
        // the definition, but a module cannot import an undeduced result.
        if (f.flags.virtual_ || (!f.body && std::ranges::none_of(unit.functions, [&](const Function& fn) {
                return fn.body && fn.sameDeclaration(f);
            })))
            fail(f.name, "return type deduction requires a nonvirtual definition");
    }
    symbol->syntax = &f;
    if (f.name.text == "__builtin_sys") {
        symbol->id = 0;
        symbol->system = true;
        return;
    }
    bool classMember = f.owner && !unit.record(f.owner).primary.empty() && f.virtualSlot == none;
    // A full specialization is a definition in its own right, even if
    // this file has no call to it. A forward declaration stays lazy.
    const bool requested =
        f.templateUse == TemplateUse::explicitInstantiation || f.templateUse == TemplateUse::specialization;
    if (f.templateUse == TemplateUse::explicitInstantiation && !f.body)
        fail(f.name, "explicit instantiation requires a function definition");
    // A defaulted move may be implicitly deleted because of a subobject.
    // Only generate its body if overload resolution actually selected it.
    bool defaultedMove = f.flags.defaulted && f.method() && f.virtualSlot == none &&
                         f.parameters.size() == 2 &&
                         f.parameters[1].type == unit.types.reference(f.owner, true) &&
                         (f.special == Special::constructor ||
                          (f.name.text.ends_with("::operator=") && !f.parameters[0].type->sub->readOnly &&
                           f.type->sub == unit.types.reference(f.owner)));
    bool inheritedSet =
        f.special == Special::constructor &&
        (f.inherited || (f.flags.defaulted && !unit.record(f.owner).constructorBases.empty()));
    // A union's defaulted special members can be deleted independently.
    // Delay generation until overload resolution actually selects one.
    bool unionMember = f.flags.defaulted && f.owner && unit.record(f.owner).union_;
    if (!f.body || f.flags.immediate ||
        (!requested && (f.templateInstance || classMember || defaultedMove || inheritedSet || unionMember)))
        return;
    schedule(*symbol);
}

void Translation::schedule(Callable& symbol) {
    auto& m = result.module;
    auto& f = *symbol.syntax;
    symbol.id = Id(m.functions.size());
    m.functions.push_back(prototype(f));
    if (f.emitsBody()) work.push_back(symbol);
}

// Overload candidates can be well-formed declarations whose bodies would
// be ill-formed for these arguments. Only the selected specialization needs
// a function slot. All copies of a Callable share its canonical declaration.
Callable Translation::require(Callable symbol) {
    auto& fn = *symbol.syntax;
    if (symbol.id != none || fn.flags.immediate) return symbol;
    // A prototype is an overload candidate only. Create a relocation
    // placeholder when an evaluated call or address actually needs it.
    if (!fn.body && (fn.flags.pure || fn.flags.deleted || fn.flags.constant ||
                     (fn.flags.internal && !fn.owner) || fn.name.text.contains("$anonymous")))
        return symbol;
    for (auto& canonical : functions.at(fn.name.text)) {
        if (canonical.syntax != &fn) continue;
        if (canonical.id == none) schedule(canonical);
        return canonical;
    }
    throw std::logic_error("missing overload declaration");
}

Callable Generator::select(const Token& name, std::span<const Value> args, const std::vector<Callable>& group,
                           Value receiver) {
    std::vector<ArgumentType> types;
    for (auto& a : args)
        types.push_back(a.argumentType());
    std::vector<Function*> candidates;
    for (auto& c : group)
        candidates.push_back(c.syntax);
    auto& winner = chooseOverload(unit, name, candidates, types, {receiver.type, receiver.lvalue()});
    auto best = std::ranges::find_if(group, [&](auto& c) { return c.syntax == &winner; });
    return requireSelected(name, *best, winner.owner, winner.flags.access);
}

Callable Generator::requireSelected(const Token& name, Callable target, Ty owner, Access access) {
    auto& winner = *target.syntax;
    if (winner.flags.deleted) fail(name, "use of deleted function '" + name.text + "'");
    if (owner && winner.inherited) owner = winner.original().owner;
    if (owner && !accessible(owner, access)) fail(name, "inaccessible function '" + name.text + "'");
    auto selected = !unevaluated || winner.type->sub->undeduced() ? tx.require(target) : target;
    if (selected.id == none && !winner.flags.pure && !unevaluated)
        fail(name, "no definition for function '" + name.text + "'");
    return selected;
}

Value Generator::invoke(const Token& at, Ty signature, ir::Kind kind, Id id, const std::vector<Value>& args,
                        Value destination, bool constructor) {
    if (signature->parameters.size() != args.size()) fail(at, "wrong number of arguments");
    auto type = signature->sub;
    std::vector<Id> inputs;
    if (kind == ir::Kind::callIndirect) inputs.push_back(id);
    Id object = none;
    if (type->object()) {
        object = destination.type && t.plain(destination.type) == t.plain(type) ? destination.id
                                                                                : temporary(type, at);
        inputs.push_back(object);
    }
    std::vector<Value> parameters;
    for (std::size_t i = 0; i < args.size(); ++i) {
        Ty param = signature->parameters[i];
        if (param->tag == Tag::Record) {
            // Prvalues can become the parameter without a copy. Constructor
            // forwarding shares this storage through the entire base chain.
            auto source = args[i];
            if (!unit.base(source.type, param)) source = convertObject(source, param, at);
            if (!source.place && t.plain(source.type) == t.plain(param)) {
                std::erase_if(temporaries, [&](auto& item) { return item.object.id == source.id; });
                inputs.push_back(source.id);
            } else {
                auto slot = temporary(param, at);
                copy(slot, param, source, at);
                inputs.push_back(slot);
            }
            if (constructor && needsDestruction(param)) parameters.push_back({param, inputs.back()});
        } else
            inputs.push_back(param->reference() ? bind(args[i], param, at) : convert(args[i], param, at).id);
    }
    auto result = f.emit(block, {kind, type->object() ? ir::Type::unit : wordType(type),
                                 kind == ir::Kind::callIndirect ? 0 : id, std::move(inputs)});
    // Ordinary functions own their parameters. Only the outer call to a
    // constructor destroys them, after all bases and fields are initialized.
    for (auto it = parameters.rbegin(); it != parameters.rend(); ++it)
        destroy(*it, at);
    if (type->object()) {
        Value value{type, object};
        if (object != destination.id) schedule(value, at);
        return value;
    }
    if (type->reference()) return {type->sub, result, true, type->yieldsXvalue()};
    return {t.plain(type), type == t.unit ? none : result};
}

Value Generator::callShape(E e) {
    if (e->form != Form::list) return inspect(e);
    Value shape{t.unit};
    shape.elements = inspectList(e, [&](E item) { return callShape(item).argumentType(); });
    return shape;
}

Value Generator::argument(E expr, Ty param) {
    if (expr->form == Form::list && param) {
        auto type = param->reference() ? param->sub : param;
        if (!type->object() && !expr->args.empty() && expr->args.front()->form == Form::list &&
            !expr->args.front()->member.empty())
            fail(expr->token, "designators require an aggregate class");
        // A single related object can bind directly through braces. Copying
        // it to a new aggregate here would lose both identity and mutability.
        if (param->reference() && type->object() && expr->args.size() == 1) {
            auto item = expr->args.front();
            if (item->form != Form::list && !functionName(item)) {
                auto source = typeOf(item);
                if (referenceRelated(unit, source, type)) return argument(item, param);
                if (expr->token.text == "(" && type->tag == Tag::Record && source->tag == Tag::Record)
                    return convertObject(eval(item), param, expr->token, none, true);
            }
        }
        if (type->tag == Tag::Array) {
            if (!type->count) fail(expr->token, "braced array argument requires a known bound");
            auto value = materialize(type, expr, expr->token);
            value.place = value.expiring = true;
            return value;
        }
        if (type->object()) return materialize(type, expr, expr->token);
        if (expr->args.empty()) return {type, constant(0, type)};
        // Preserve the target signature until resolving the actual name.
        if ((type->codePointer() || type->tag == Tag::Function) && expr->args.size() == 1)
            return argument(expr->args.front(), param);
    }
    auto value = contextual(expr, param);
    if (!param) return value;
    auto target = param->reference() ? param->sub : param;
    if (target->tag == Tag::Record && !unit.base(value.type, target))
        return convertObject(value, param, expr->token);
    if (value.type->tag == Tag::Record && !target->object()) {
        if (!param->reference()) return convert(value, param, expr->token);
        value = scalarConversion(value, param, expr->token);
    }
    if (param->reference()) {
        // Preserve an alias for a direct binding, but take a snapshot if a
        // conversion has to create a temporary for this argument.
        if (value.bitField() && param->tag == Tag::Reference && readOnly(target))
            return convert(value, target, expr->token);
        if (t.plain(param->sub) != t.plain(value.type) && param->sub->numeric() && value.type->numeric())
            return convert(value, param->sub, expr->token);
        return value;
    }
    if (param->tag == Tag::Record && unit.base(value.type, param) &&
        (value.place || t.plain(value.type) != t.plain(param))) {
        auto dest = temporary(param, expr->token);
        copy(dest, param, value, expr->token);
        return {param, dest}; // callee destroys the parameter
    }
    return read(value, expr->token);
}

void Generator::arguments(std::vector<Value>& values, std::span<const E> expressions, Ty signature) {
    for (E e : expressions) {
        if (values.size() >= signature->parameters.size()) fail(e->token, "too many arguments");
        values.push_back(argument(e, signature->parameters[values.size()]));
    }
}

std::vector<Callable> Generator::specialize(const Token& name, std::span<const Value> args,
                                            const std::vector<TemplateArgument>& explicitArgs,
                                            bool onlyTemplates, const ImportedFunctions* visible) {
    std::vector<ArgumentType> types;
    for (auto v : args)
        types.push_back(v.argumentType());
    auto instances = Parser::specialize(unit, name, explicitArgs, types, visible);
    tx.synchronize();
    tx.publish(name.text);
    std::vector<Callable> candidates;
    if (!onlyTemplates && explicitArgs.empty() && tx.functions.contains(name.text))
        for (auto& item : tx.functions.at(name.text))
            if (!visible || visible->contains(*item.syntax)) candidates.push_back(item);
    for (auto fn : instances)
        candidates.push_back(tx.specialized(*fn, name));
    return candidates;
}

std::pair<Callable, Base> Generator::importedTarget(Value receiver, const Token& name,
                                                    std::span<const Value> args,
                                                    const std::vector<TemplateArgument>* explicitArgs) {
    std::vector<ArgumentType> types;
    for (auto& arg : args)
        types.push_back(arg.argumentType());
    auto [fn, subobject] = chooseImported(unit, {receiver.type, receiver.lvalue()}, name, types, explicitArgs,
                                          [&] { tx.synchronize(); });
    auto target = memberTarget(name, receiver.type, fn, subobject);
    return {target, subobject};
}

Callable Generator::memberTarget(const Token& name, Ty owner, Function* fn, Base& subobject) {
    auto& group = tx.overloads(fn->name);
    auto match = std::ranges::find(group, fn, &Callable::syntax);
    if (match == group.end()) fail(name, "missing declaration for selected member");
    auto target = requireSelected(name, *match, owner, subobject.access);
    // Access was checked on the using-declaration. The original method
    // can be protected, or exposed through a privately inherited base.
    subobject.access = Access::public_;
    return target;
}

Value Generator::callNamed(const Token& name, std::span<const E> expressions, Value receiver,
                           Value destination, CallMode mode,
                           const std::vector<TemplateArgument>* explicitArgs, E delayedReceiver) {
    if (auto owner = unit.importingClass(name.text)) {
        auto member = name;
        member.text.erase(0, owner->name.size() + 2);
        std::vector<Value> shapes;
        for (auto e : expressions)
            shapes.push_back(callShape(e));
        auto lookup = receiver.type ? receiver : Value{owner, none, true};
        auto [target, subobject] = importedTarget(lookup, member, shapes, explicitArgs);
        if (!receiver.type && target.syntax->method()) fail(name, "expected an object for member call");
        std::vector<Value> args;
        if (target.syntax->method())
            args.push_back({t.pointer(t.qualified(subobject.type, receiver.type->readOnly)), none});
        arguments(args, expressions, target.syntax->type);
        if (delayedReceiver) receiver = resolve(eval(delayedReceiver), member, true);
        if (target.syntax->method()) args.front().id = adjust(receiver, subobject, name).id;
        return invokeSelected(target, name, std::move(args), destination, mode == CallMode::dynamic);
    }
    const bool object = receiver.type && explicitObjectGroup(unit, receiver.type, name);
    std::vector<Callable> specialized;
    std::vector<Value> shapes;
    if (object || unit.functionTemplates.contains(name.text)) {
        if (object) shapes.push_back(receiver);
        for (auto expr : expressions)
            shapes.push_back(callShape(expr));
    }
    if (unit.functionTemplates.contains(name.text)) {
        specialized = explicitArgs ? specialize(name, shapes, *explicitArgs, true) : specialize(name, shapes);
        if (specialized.empty()) fail(name, "no matching function for '" + name.text + "'");
    } else if (explicitArgs)
        fail(name, "expected a member template");
    const auto& choices = specialized.empty() ? tx.overloads(name) : specialized;
    if (object) {
        auto selected = select(name, shapes, choices);
        auto type = selected.syntax->parameters[std::size_t(selected.syntax->method())].type;
        if (type->tag == Tag::Record && (receiver.place || t.plain(receiver.type) != t.plain(type))) {
            auto dest = temporary(type, name);
            copy(dest, type, receiver, name);
            receiver = {type, dest};
        }
        std::vector<Value> args;
        if (selected.syntax->method()) args.push_back({t.pointer(receiver.type), receiver.id});
        args.push_back(receiver);
        arguments(args, expressions, selected.syntax->type);
        return invokeSelected(selected, name, std::move(args), destination, false);
    }
    return callSet(name, choices, expressions, receiver, destination, mode, delayedReceiver);
}

// Determine the signature without emitting effects. A by-value argument must
// be read or constructed before any later argument gets to change its source.
Value Generator::callSet(const Token& name, const std::vector<Callable>& choices,
                         std::span<const E> expressions, Value receiver, Value destination, CallMode mode,
                         E delayedReceiver) {
    if (!receiver.type && choices.size() == 1 && choices.front().syntax->method())
        fail(name, "non-static member function requires an object");
    // Keep the category of the original object separate from the hidden
    // pointer. Static overloads in the same set need no pointer at all.
    auto implicit = [&](Callable fn) -> std::size_t { return receiver.type && fn.syntax->method(); };
    auto call = [&](Callable target) {
        if (explicitObject(*target.syntax)) fail(name, "explicit object member requires a receiver");
        std::vector<Value> prefix;
        if (implicit(target)) prefix.push_back({t.pointer(receiver.type), receiver.id});
        arguments(prefix, expressions, target.syntax->type);
        if (choices.size() == 1)
            target = select(name, std::span(prefix).subspan(implicit(target)), choices, receiver);
        // Operator notation evaluates the RHS of assignment before its
        // receiver. The signature already tells us whether to preserve
        // the RHS as a reference or copy it before evaluating the LHS.
        if (delayedReceiver) {
            if (!target.syntax->method()) fail(name, "assignment operator requires a receiver");
            auto receiver = eval(delayedReceiver);
            auto base = unit.base(receiver.type, target.syntax->owner);
            if (!base) fail(name, "invalid assignment operator receiver");
            prefix.front().id = adjust(receiver, *base, name).id;
        }
        if (mode == CallMode::copyList && target.syntax->flags.explicit_)
            fail(name, "explicit constructor in copy-list initialization");
        return invokeSelected(target, name, std::move(prefix), destination, mode == CallMode::dynamic);
    };
    if (choices.size() == 1) return call(choices.front());
    std::vector<Value> shapes;
    for (E e : expressions) {
        // An unrelated overload (e.g. taking an integer) need not prevent
        // contextual resolution of &C::operator T. Use a common signature
        // only when the candidates agree, retaining the declaring class for
        // any subsequent base-to-derived member pointer conversion.
        if (auto source = conversionTemplateAddress(e)) {
            Ty target = nullptr;
            for (auto candidate : choices) {
                auto index = shapes.size() + implicit(candidate);
                auto& params = candidate.syntax->parameters;
                if (index >= params.size()) continue;
                auto type = params[index].type;
                if (type->reference()) type = type->sub;
                if (!type->memberFunction() || type->sub->sub != source->type) continue;
                if (target && target->sub != type->sub) {
                    target = nullptr;
                    break;
                }
                target = type;
            }
            if (target) {
                auto pointer = selectMethodAddress(unit, source, target, active,
                                                   inDefaultMember ? self.type : staticContext,
                                                   [](Function& fn) { return fn.type->sub; });
                if (pointer) {
                    shapes.emplace_back(pointer->type);
                    continue;
                }
            }
        }
        shapes.push_back(callShape(e));
    }
    return call(select(name, shapes, choices, receiver));
}

Value Generator::direct(Token name, std::vector<Value> args, Value receiver) {
    auto target = select(name, args, tx.overloads(name), receiver);
    if (target.syntax->method()) args.insert(args.begin(), {t.pointer(receiver.type), receiver.id});
    return invokeSelected(target, name, std::move(args), {}, false);
}

Value Generator::invokeSelected(Callable target, const Token& name, std::vector<Value> args,
                                Value destination, bool dispatch) {
    if (target.syntax->type->sub->undeduced()) tx.define(target);
    const auto& fun = *target.syntax;
    unit.deprecated(name, fun.flags.attributes);
    if (fun.special == Special::constructor && active && active->special == Special::constructor &&
        fun.owner == active->owner && args.front().id == self.id) {
        tx.delegates[active] = &fun;
        auto callee = &fun;
        while (callee) {
            if (callee == active) fail(name, "cyclic constructor delegation");
            auto it = tx.delegates.find(callee);
            callee = it == tx.delegates.end() ? nullptr : it->second;
        }
    }
    if (args.size() < fun.parameters.size()) {
        // Default arguments are evaluated at the call but looked up in the
        // declaration's context. Never capture the caller's locals or this.
        auto caller = std::exchange(active, &fun.original());
        auto saved = std::exchange(self, Value{});
        auto hidden = std::exchange(inDefaultMember, true);
        for (auto i = args.size(); i < fun.parameters.size(); ++i)
            args.push_back(argument(fun.parameters[i].init, fun.parameters[i].type));
        inDefaultMember = hidden;
        self = saved;
        active = caller;
    }
    auto callee = target.id;
    auto kind = target.system ? ir::Kind::system : ir::Kind::call;
    if (dispatch && fun.virtualSlot != none) {
        callee = dynamicTarget(fun, args.front());
        kind = ir::Kind::callIndirect;
    } else if (callee == none && !unevaluated)
        fail(name, "pure virtual function has no direct definition");
    auto value = invoke(name, fun.type, kind, callee, args, destination, fun.special == Special::constructor);
    auto attrs = fun.flags.attributes;
    value.warning = attrs && attrs->nodiscard ? attrs : unit.typeAttributes(fun.type->sub);
    return value;
}

bool Generator::hasMethod(Ty owner, const std::string& name) const {
    return memberOwner(owner, name, true).has_value();
}

Value Generator::method(Value base, Token name, std::vector<Value> args, Value destination) {
    bool dispatch = name.text.find("::") == std::string::npos;
    base = resolve(base, name, true);
    if (unit.record(base.type).usingMethods.contains(name.text)) {
        auto [target, subobject] = importedTarget(base, name, args);
        if (target.syntax->method()) {
            base = adjust(base, subobject, name);
            args.insert(args.begin(), {t.pointer(base.type), base.id});
        }
        return invokeSelected(target, name, std::move(args), destination, dispatch);
    }
    name.text = base.type->name + "::" + name.text;
    if (explicitObjectGroup(unit, base.type, name)) args.insert(args.begin(), base);
    std::vector<Callable> specialized;
    if (unit.functionTemplates.contains(name.text)) {
        specialized = specialize(name, args);
        if (specialized.empty()) fail(name, "no matching member function");
    }
    const auto& choices = specialized.empty() ? tx.overloads(name) : specialized;
    auto selected = select(name, args, choices, base);
    if (selected.syntax->method()) args.insert(args.begin(), {t.pointer(base.type), base.id});
    return invokeSelected(selected, name, std::move(args), destination, dispatch);
}

std::vector<Callable> Generator::associated(const Token& name, std::span<const Value> args, E source) {
    std::vector<Ty> types;
    for (auto arg : args)
        types.push_back(arg.type);
    auto names = unit.callNames(name, source, std::move(types));
    bool onlyTemplates = source && source->templateId();
    std::vector<Callable> candidates;
    for (const auto& [full, visible] : names) {
        tx.publish(full);
        if (unit.functionTemplates.contains(full) &&
            std::ranges::all_of(args, [](auto arg) { return arg.type != nullptr; })) {
            Token target = name;
            target.text = full;
            // specialize() includes ordinary candidates at the same scope.
            auto group = source ? specialize(target, args, source->arguments, onlyTemplates, visible)
                                : specialize(target, args, {}, false, visible);
            candidates.insert(candidates.end(), group.begin(), group.end());
        } else if (const auto group = tx.functions.find(full);
                   !onlyTemplates && group != tx.functions.end()) {
            for (auto& item : group->second)
                if (!visible || visible->contains(*item.syntax)) candidates.push_back(item);
        }
    }
    return candidates;
}

std::optional<Value> Generator::overloaded(const Token& at, std::string symbol, Value lhs,
                                           std::vector<Value> rest, const Value* snapshot, E delayed,
                                           E source) {
    if (!lhs.type->operatorOperand() &&
        std::ranges::none_of(rest, [](const Value& v) { return v.type->operatorOperand(); }))
        return {};
    // Comma and logical operators keep the RHS unevaluated until a call wins.
    // Compound assignments defer both operands, then evaluate right first.
    bool sequenced = sequencedOperator(symbol);
    bool fallback = sequenced || comparisonOperator(symbol);
    bool compound = delayed && !sequenced;
    auto name = at;
    name.text = "operator" + symbol;
    auto owner = lhs.type->tag == Tag::Record ? memberOwner(lhs.type, name.text, true) : std::nullopt;
    if (fallback || unit.adlNames.contains(name.text) || unit.functionTemplates.contains(name.text) ||
        tx.functions.contains(name.text)) {
        rest.insert(rest.begin(), lhs);
        auto group = associated(name, rest, source ? source : delayed);
        std::erase_if(group, [&](const Callable& item) {
            return !freeOperatorCandidate(unit, *item.syntax, lhs.argumentType(),
                                          rest.size() > 1 ? rest[1].argumentType() : ArgumentType{});
        });
        if (!group.empty() || (fallback && owner)) {
            auto invokeFree = [&](Callable target) {
                if (delayed) {
                    const auto& params = target.syntax->parameters;
                    if (!compound && !params[0].type->reference()) rest[0] = read(lhs, at);
                    rest[1] = argument(delayed->args[1], params[1].type);
                    if (compound) rest[0] = argument(delayed->args[0], params[0].type);
                } else if (snapshot && !target.syntax->parameters.front().type->reference())
                    rest.front() = *snapshot;
                return invokeSelected(target, name, std::move(rest), {}, false);
            };
            if (!owner && !fallback) return invokeFree(select(name, rest, group));
            std::vector<ArgumentType> types;
            for (auto& v : rest)
                types.push_back(v.argumentType());
            std::vector<Function*> free;
            for (auto& c : group)
                free.push_back(c.syntax);
            auto [fn, part] = chooseOperator(unit, owner ? owner->type : nullptr, name, free, types,
                                             [&] { tx.synchronize(); });
            if (!fn) return {};
            if (explicitObject(*fn)) return invokeFree(memberTarget(name, owner->type, fn, part));
            if (!fn->method()) {
                auto entry = std::ranges::find(group, fn, &Callable::syntax);
                return invokeFree(requireSelected(name, *entry, fn->owner, fn->flags.access));
            }
            auto target = memberTarget(name, owner->type, fn, part);
            if (delayed) {
                rest[1] = argument(delayed->args[1], fn->parameters[1].type);
                if (compound) lhs = eval(delayed->args[0]);
            }
            auto base = adjust(lhs, *owner, name);
            if (part.type != owner->type) base = adjust(base, part, name);
            rest.front() = {t.pointer(base.type), base.id};
            return invokeSelected(target, name, std::move(rest), {}, true);
        }
        rest.erase(rest.begin());
    }
    // A delayed compound assignment still has its original expressions.
    // Leave a member-only set to callNamed, which also handles braced arguments.
    if (compound) return {};
    if (owner) return method(lhs, name, std::move(rest));
    return {};
}

Value Generator::call(E e, Value destination) {
    E callee = e->args[0];
    resolveTemplate(callee);
    auto name = callee->token;
    Value base{};
    bool named = callee->form == Form::name && (callee->globalName() || !localName(name.text));
    if (named && tx.functions.contains(name.text) &&
        std::ranges::all_of(tx.functions.at(name.text),
                            [](auto& target) { return target.syntax->flags.immediate; })) {
        prepareConstant(e);
        auto value = evaluateConstant(unit, e, staticContext, active);
        return {value.type, constant(value.bits, value.type)};
    }
    if (named && name.text == "__adv_trap") {
        if (e->args.size() != 2) fail(name, "expected one integer trap code");
        auto code = rvalue(e->args[1]);
        if (!code.type->integral()) fail(name, "trap code must be an integer");
        f.blocks[block].end = {ir::End::trap, code.id};
        block = f.addBlock(); // continue checking the unreachable suffix
        return {t.unit, none};
    }
    if (named && name.text == "__adv_bit_cast") {
        auto [to, value] = bitCastOperand(t, e, [&](E arg) { return rvalue(arg); });
        if (wordType(to) == wordType(value.type)) return {to, value.id};
        return {to, op(Op::MOV, to, {value.id})};
    }
    if (named && name.text == "__adv_addressof") {
        if (e->args.size() != 2) fail(name, "expected a single address operand");
        auto value = eval(e->args[1]);
        if (value.bitField()) fail(name, "cannot take address of a bit-field");
        if (!value.lvalue()) fail(name, "address of a temporary");
        return {t.pointer(value.type), exposedAddress(value.id)};
    }
    if (named && name.text == "__adv_move") {
        if (e->args.size() != 2) fail(name, "expected a single move operand");
        auto value = eval(e->args[1]);
        if (value.bitField()) fail(name, "cannot bind a bit-field to move");
        if (!value.place) fail(name, "expected an object to move");
        value.expiring = value.type->tag != Tag::Function;
        return value;
    }
    if (named && name.text.starts_with("__adv_") && !name.text.contains("::")) {
        if (auto lit = intrinsicConstant(t, name.text)) {
            if (e->args.size() != 1) fail(name, "intrinsic expects no arguments");
            return {lit->type, constant(lit->bits, lit->type)};
        }
        if (name.text == "__adv_popcount" || name.text == "__adv_clz" || name.text == "__adv_ctz") {
            if (e->args.size() != 2) fail(name, "expected a single bit-count operand");
            Id x = convert(eval(e->args[1]), t.natural, name).id;
            auto code = name.text == "__adv_popcount" ? Op::POPCNT
                       : name.text == "__adv_clz" ? Op::CLZ : Op::CTZ;
            return {t.integer, op(code, t.integer, {x})};
        }
        if (name.text == "__adv_rotl" || name.text == "__adv_rotr") {
            if (e->args.size() != 3) fail(name, "expected a word and a rotation count");
            Id x = convert(eval(e->args[1]), t.natural, name).id;
            Id y = convert(eval(e->args[2]), t.integer, name).id;
            return {t.natural, op(name.text == "__adv_rotl" ? Op::ROTL : Op::ROTR, t.natural, {x, y})};
        }
        if (e->args.size() != 2) fail(name, "expected a single numeric operand");
        Id x = convert(eval(e->args[1]), t.real, name).id;
        if (name.text == "__adv_sqrt") return {t.real, op(Op::FSQRT, t.real, {x})};
        if (name.text == "__adv_fabs") return {t.real, op(Op::FABS, t.real, {x})};
        using adventure::vm::Rounding;
        auto round = [&](Rounding mode) {
            return Value{t.real, f.compute(block, Op::FRINT, ir::Type::f64, {x}, Word(mode))};
        };
        if (name.text == "__adv_trunc") return round(Rounding::towardZero);
        if (name.text == "__adv_floor") return round(Rounding::down);
        if (name.text == "__adv_ceil") return round(Rounding::up);
        if (name.text == "__adv_round") return round(Rounding::nearestAway);
        // FTEST has one bit per IEEE category, both signs included.
        Word categories = 0;
        if (name.text == "__adv_isnan") categories = 0x300;
        if (name.text == "__adv_isinf") categories = 0x081;
        if (name.text == "__adv_isfinite") categories = 0x07e;
        if (!categories) fail(name, "unknown compiler intrinsic");
        return comparison(op(Op::FTEST, ir::Type::mask, {x, constant(categories, t.natural)}));
    }
    if (callee->namesConversion()) {
        if (e->args.size() != 1 || callee->templateId()) fail(name, "invalid conversion function call");
        auto receiver = callee->form == Form::name ? self : object(callee);
        if (!receiver.type) fail(name, "conversion function requires an object");
        auto& fn = namedConversion(unit, {receiver.type, receiver.lvalue()}, callee->type, name);
        return invokeConversion(receiver, fn, name, destination);
    }
    if (callee->form == Form::member) {
        name.text = callee->member;
        bool destructor = name.text.starts_with("~");
        base = object(callee, destructor);
        if (name.text == "operator()" && base.type->tag == Tag::Record && unit.record(base.type).lambda)
            return callClosure(base, e, destination);
        if (destructor) {
            bool record = base.type->tag == Tag::Record;
            bool matching = callee->type ? t.plain(callee->type) == t.plain(base.type)
                                         : record && name.text == "~" + unit.record(base.type).name.text;
            if (!matching || e->args.size() != 1 || base.type->tag == Tag::Void ||
                base.type->tag == Tag::Function || base.type->tag == Tag::Array)
                fail(name, "invalid explicit destructor call");
            // A scalar pseudo-destructor evaluates its receiver but has
            // no cleanup code to emit.
            if (record) destroyDynamic(base, name);
            return {t.unit, none};
        }
        named = true;
    } else if (callee->globalName()) {
        // The leading :: bypasses implicit-object lookup too.
    } else if (named && self.type && hasMethod(self.type, name.text)) {
        base = self;
    } else if (named && self.type && unit.record(self.type).lambda) {
        auto outer = captureThis(name);
        if (outer.type && hasMethod(outer.type, name.text)) base = outer;
    }
    if (named && !base.type && !callee->globalName() && unit.qualifyClassCall(name, active, staticContext))
        tx.synchronize();
    if (named && !base.type && unit.importingClass(name.text))
        return callNamed(name, std::span(e->args).subspan(1), {}, destination, CallMode::ordinary,
                         callee->templateId());
    if (named && !base.type &&
        (callee->lookup || unit.adlNames.contains(name.text) ||
         (callee->explicitTemplate && callee->arguments.empty())) &&
        !tx.globals.contains(name.text)) {
        auto expressions = std::span(e->args).subspan(1);
        std::vector<Value> shapes;
        // A single function has a deducible type (e.g. find_if with a
        // named predicate). Only unresolved overload sets must wait for
        // a parameter signature. Count declarations visible here, not
        // overloads introduced later in the translation unit.
        auto unresolved = [&](E arg) {
            if (conversionTemplateAddress(arg)) return true;
            auto source = functionName(arg);
            if (!source) return false;
            if (source->templateId()) return true;
            unsigned count = 0;
            for (auto& [full, visible] : source->ordinaryNames()) {
                if (visible ? !visible->templates.empty() : unit.functionTemplates.contains(full))
                    return true;
                if (auto it = tx.functions.find(full); it != tx.functions.end())
                    for (auto& item : it->second)
                        if ((!visible || visible->contains(*item.syntax)) && ++count > 1) return true;
            }
            return count != 1;
        };
        for (auto arg : expressions)
            shapes.push_back(unresolved(arg) ? Value{} : callShape(arg));
        auto group = associated(name, shapes, callee);
        if (group.empty()) {
            // An explicit specialization may itself provide a uniquely
            // typed argument to a template, without a contextual target.
            bool retry = false;
            for (std::size_t i = 0; i < expressions.size(); ++i) {
                if (shapes[i].type) continue;
                if (auto fn = functionName(expressions[i]); fn && fn->templateId()) {
                    shapes[i] = callShape(expressions[i]);
                    retry = true;
                }
            }
            if (retry) group = associated(name, shapes, callee);
        }
        if (!group.empty()) return callSet(name, group, expressions, {}, destination);
        if (callee->lookup && !callee->explicitTemplate) {
            auto visible = callee->lookup->ordinary.begin()->second;
            if (visible && !visible->size()) fail(name, "undeclared identifier '" + name.text + "'");
        }
        if (callee->explicitTemplate || (callee->lookup && callee->lookup->ordinary.begin()->second))
            fail(name, "no matching function for '" + name.text + "'");
    }
    if (named && !base.type && unit.functionTemplates.contains(name.text))
        return callNamed(name, std::span(e->args).subspan(1), {}, destination, CallMode::ordinary,
                         callee->templateId());
    Ty signature = nullptr;
    Id pointer = none;
    if (!named || (base.type ? !hasMethod(base.type, name.text) : !tx.functions.contains(name.text))) {
        Value fn;
        if (base.type) {
            if (callee->templateId()) fail(name, "expected a member template");
            auto data = field(base, name);
            if (!data) fail(name, "no member named '" + name.text + "'");
            fn = read(*data, name);
            base = {};
        } else if (callee->form == Form::binary && (name.text == ".*" || name.text == "->*")) {
            Value receiver;
            auto member = memberAccess(callee, &receiver);
            if (receiver.type) {
                std::vector<Value> args{receiver};
                auto type = member.type->sub;
                arguments(args, std::span(e->args).subspan(1), type);
                return invoke(name, type, ir::Kind::callIndirect, member.id, args, destination);
            }
            fn = read(member, name);
        } else
            fn = rvalue(callee);
        if (fn.type->tag == Tag::Record && unit.record(fn.type).lambda)
            return callClosure(fn, e, destination);
        if (fn.type->tag == Tag::Record && hasMethod(fn.type, "operator()")) {
            base = fn;
            name.text = "operator()";
        } else {
            if (!fn.type->pointer() || fn.type->sub->tag != Tag::Function)
                fail(name, "expression is not callable");
            signature = fn.type->sub;
            pointer = fn.id;
        }
    }
    auto expressions = std::span(e->args).subspan(1);
    std::vector<Value> args;
    if (pointer != none) {
        arguments(args, expressions, signature);
        return invoke(name, signature, ir::Kind::callIndirect, pointer, args, destination);
    }
    bool dispatch = base.type && name.text.find("::") == std::string::npos;
    if (base.type) {
        base = resolve(base, name, true);
        name.text = base.type->name + "::" + name.text;
    }
    return callNamed(name, expressions, base, destination, dispatch ? CallMode::dynamic : CallMode::ordinary,
                     callee->templateId());
}

ir::Function Generator::body(Function& fun) {
    if (Parser::completeBody(unit, fun)) tx.synchronize();
    if (result->undeduced()) {
        deducing = &fun;
        deductionPattern = result;
    }
    active = &fun;
    addParameters(f, fun.type);
    const auto params = f.blocks[0].parameters;
    std::size_t index = 0;
    if (result->object()) returnAddress = params[index++];
    for (const auto& var : fun.parameters) {
        Id arg = params[index++];
        if (fun.method() && var.name.text == "this") {
            self = {var.type->sub, arg, true};
        } else if (fun.inherited) {
            // Pass incoming cells directly to the selected base. Its
            // parameter objects are constructed and destroyed exactly once.
            continue;
        } else if (var.type->tag == Tag::Record) {
            define(var.name, {var.type, arg, true});
            if (fun.special != Special::constructor) remember({var.type, arg}, var.name);
        } else if (var.type->reference())
            define(var.name, {var.type->sub, arg, true, false, var.type});
        else {
            Id slot = temporary(var.type, var.name);
            store(slot, arg);
            define(var.name, {var.type, slot, true});
        }
        if (!fun.flags.defaulted) track(var, true);
    }
    if (fun.flags.defaulted && (fun.special == Special::ordinary ||
                                (fun.special == Special::constructor && fun.parameters.size() > 1))) {
        defaultOperation(fun, params);
        prologue();
        return std::move(f);
    }
    if (fun.special == Special::constructor) members(fun);
    if (fun.special == Special::destructor) installTables(self);
    for (auto statement : fun.body->body)
        emit(statement);
    if (result->undeduced()) deduceResult(t.unit, fun.name);
    if (open()) {
        epilogue();
        if (result == t.unit)
            f.ret(block);
        else if (fun.name.text == "main" && result == t.integer)
            f.ret(block, constant(0, t.integer));
        else
            f.blocks[block].end = {ir::End::trap, constant(0, t.integer)};
    }
    // An extern instantiation with deduced return type may still
    // require this pass. Export only its now-complete calling convention,
    // including the hidden destination for an object result.
    if (!fun.emitsBody()) return prototype(fun);
    finishWarnings();
    prologue();
    return std::move(f);
}
} // namespace advcc::cpp
