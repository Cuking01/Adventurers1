#include "comparison.hpp"
#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

namespace advcc::cpp {
namespace {
// Unsigned bit-fields narrower than a VM word fit in int. Only built-in
// arithmetic promotes them. Deduction and overload selection see the declared type.
bool promotesToInt(Value source) {
    return source.type->tag == Tag::UInt && source.bits && source.bits.width < 64;
}
} // namespace

Value Generator::binary(const Token& token, Value a, Value b) {
    const auto& s = token.text;
    if (a.type->tag == Tag::Record) a = read(scalarConversion(a, nullptr, token), token);
    if (b.type->tag == Tag::Record) b = read(scalarConversion(b, nullptr, token), token);
    if (a.type->tag == Tag::Enum && a.type == b.type &&
        (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">="))
        a.type = b.type = a.type->sub;
    if (s == "<=>") {
        auto name = token;
        name.text = "std::__adv_compare_scalar";
        if (!unit.functionTemplates.contains(name.text)) fail(token, "three-way comparison requires <compare>");
        if (!scalarThreeWay(t, a.type, b.type))
            fail(token, "invalid three-way comparison operands");
        if (a.type->pointer()) compositePointer(unit, token, a.argumentType(), b.argumentType());
        std::vector<Value> args{a, b};
        auto target = select(name, args, specialize(name, args));
        return invokeSelected(target, name, std::move(args), {}, false);
    }
    if (a.type->memberPointer() || b.type->memberPointer()) {
        if (s != "==" && s != "!=") fail(token, "invalid data member pointer operands");
        auto type = compositePointer(unit, token, a.argumentType(), b.argumentType());
        auto x = convert(a, type, token);
        auto y = convert(b, type, token);
        return comparison(op(s == "==" ? Op::EQ : Op::NE, ir::Type::mask, {x.id, y.id}));
    }
    if (a.type->pointer() || b.type->pointer() || a.type == t.null || b.type == t.null) {
        if (s == "+" && a.type->integral()) std::swap(a, b);
        if (a.type->pointer() && (s == "+" || s == "-") && b.type->integral()) {
            auto stride = unit.cells(a.type->sub, token.location);
            Id index = b.id;
            if (stride != 1) index = op(Op::MUL, t.integer, {index, constant(stride, t.integer)});
            return {a.type, op(s == "+" ? Op::ADD : Op::SUB, a.type, {a.id, index})};
        }
        if (s == "-" && a.type->pointer() && b.type->pointer() &&
            t.plain(a.type->sub) == t.plain(b.type->sub)) {
            auto stride = unit.cells(a.type->sub, token.location);
            Id delta = op(Op::SUB, t.integer, {a.id, b.id});
            if (stride != 1) delta = op(Op::SDIV, t.integer, {delta, constant(stride, t.integer)});
            return {t.integer, delta};
        }
        if (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=") {
            // A derived pointer can require a nonzero adjustment even for
            // equality. Apply the same null-preserving conversions as ?:.
            auto type = compositePointer(unit, token, a.argumentType(), b.argumentType());
            if (type == t.null) return {t.boolean, constant(s == "==", t.boolean)};
            a = convert(a, type, token);
            b = convert(b, type, token);
            auto plan = arithmetic(t, token, t.natural, t.natural);
            if (plan.swap) std::swap(a, b);
            return comparison(op(plan.op, ir::Type::mask, {a.id, b.id}));
        }
        fail(token, "invalid pointer operands for '" + s + "'");
    }
    auto plan = arithmetic(t, token, a.type, b.type);
    auto x = convert(a, plan.lhs, token).id;
    auto y = convert(b, plan.rhs, token).id;
    if (plan.swap) std::swap(x, y);
    if (plan.result == t.boolean) return comparison(op(plan.op, ir::Type::mask, {x, y}), plan.invert);
    return {plan.result, op(plan.op, plan.result, {x, y})};
}

Value Generator::increment(Value place, const Token& token, bool postfix) {
    if (place.type->tag == Tag::Record) place = scalarConversion(place, nullptr, token);
    if (auto error = incrementError(unit, place.type, place.lvalue())) fail(token, error);
    auto before = read(place, token);
    auto sign = token;
    sign.text.resize(1);
    Value after = binary(sign, before, {t.integer, constant(1, t.integer)});
    assign(place, after, token);
    return postfix ? before : place;
}

std::optional<Value> Generator::sequencedCall(E e, Value first) {
    if (first.type == t.unit) return {};
    const auto& at = e->token;
    auto key = "operator" + at.text;
    if (!unit.adlNames.contains(key) && !tx.functions.contains(key) &&
        !unit.functionTemplates.contains(key) &&
        !(first.type->tag == Tag::Record && hasMethod(first.type, key)))
        return {};
    auto second = inspect(e->args[1]);
    if (second.type == t.unit) return {};
    return overloaded(at, at.text, first, {second}, nullptr, e);
}

Value Generator::logical(E e) {
    const auto& at = e->token;
    const bool any = at.text == "||";
    auto first = eval(e->args[0]);
    if (auto result = sequencedCall(e, first)) return *result;
    auto lhs = asBool(first, at);
    auto next = f.addBlock(), join = f.addBlock();
    ir::Edge done{join, {lhs.id}};
    if (any)
        f.branch(block, lhs.id, done, {next});
    else
        f.branch(block, lhs.id, {next}, done);
    block = next;
    ++conditionalDepth;
    auto rhs = asBool(eval(e->args[1]), at);
    --conditionalDepth;
    f.jump(block, join, {rhs.id});
    block = join;
    return {t.boolean, f.parameter(block, ir::Type::i64)};
}

Value Generator::conditional(E e, Value destination) {
    const auto& at = e->token;
    auto condition = asBool(eval(e->args[0]), at);
    auto left = f.addBlock(), right = f.addBlock(), join = f.addBlock();
    ++conditionalDepth;
    const auto first = Id(f.nodes.size());
    // A conditional with a record prvalue constructs a single result. Each
    // control-flow arm initializes the same storage, including when the type
    // has neither a copy nor a move constructor.
    auto lhs = inspect(e->args[1]), rhs = inspect(e->args[2]);
    if (lhs.type->tag == Tag::Record || rhs.type->tag == Tag::Record) {
        auto type = t.plain(lhs.type);
        bool distinct = type != t.plain(rhs.type);
        if (distinct) {
            type = classConditional(unit, at, lhs.argumentType(), lhs.expiring, rhs.argumentType(),
                                    rhs.expiring, active, inDefaultMember ? self.type : staticContext);
            if (type->tag != Tag::Record) {
                f.branch(block, condition.id, {left}, {right});
                auto arm = [&](Id start, E expr) {
                    block = start;
                    auto value = convert(eval(expr), type, at);
                    f.jump(block, join, {value.id});
                    return value;
                };
                auto a = arm(left, e->args[1]);
                auto b = arm(right, e->args[2]);
                block = join;
                --conditionalDepth;
                if (type->reference()) {
                    Value result{type->sub, f.parameter(block, ir::Type::pointer), true,
                                 type->tag == Tag::RReference};
                    conditionalLifetime(result, a, first);
                    conditionalLifetime(result, b, first);
                    return result;
                }
                return {type, f.parameter(block, wordType(type))};
            }
        }
        if (distinct || !(lhs.place && rhs.place && lhs.expiring == rhs.expiring)) {
            const bool reuse = destination.type && t.plain(destination.type) == type;
            if (!distinct) type = t.qualified(type, lhs.type->readOnly || rhs.type->readOnly);
            Value value{type, reuse ? destination.id : temporary(type, at)};
            f.branch(block, condition.id, {left}, {right});
            block = left;
            initialize(value.id, type, e->args[1], at);
            go(join);
            block = right;
            initialize(value.id, type, e->args[2], at);
            go(join);
            block = join;
            --conditionalDepth;
            if (!reuse) schedule(value, at);
            return value;
        }
    }
    f.branch(block, condition.id, {left}, {right});
    block = left;
    auto a = eval(e->args[1]);
    left = block;
    block = right;
    auto b = eval(e->args[2]);
    --conditionalDepth;
    right = block;
    if (a.type == t.unit && b.type == t.unit) {
        f.jump(left, join);
        f.jump(right, join);
        block = join;
        return {t.unit, none};
    }
    bool place = a.place && b.place && a.expiring == b.expiring && t.plain(a.type) == t.plain(b.type);
    Ty type = a.type;
    if (place) {
        if (b.type->readOnly) type = t.qualified(type);
    } else {
        block = left;
        a = read(a, at);
        block = right;
        b = read(b, at);
        type = a.type;
        if (a.type != b.type) {
            if (a.type->numeric() && b.type->numeric())
                type = common(t, promotesToInt(lhs) ? t.integer : a.type,
                              promotesToInt(rhs) ? t.integer : b.type);
            else if (a.type->memberPointer() || b.type->memberPointer() || a.type->pointer() ||
                     b.type->pointer())
                type = compositePointer(unit, at, a.argumentType(), b.argumentType());
        }
        block = left;
        a = convert(a, type, at);
        left = block;
        block = right;
        b = convert(b, type, at);
        right = block;
    }
    Value result{type, f.parameter(join, place ? ir::Type::pointer : wordType(type)), place,
                 place && a.expiring};
    if (place && (a.bitField() || b.bitField())) {
        result.dynamicShift = f.parameter(join, ir::Type::u64);
        result.dynamicExcess = f.parameter(join, ir::Type::u64);
        auto edge = [&](Id from, Value selected) {
            block = from;
            if (selected.dynamicShift == none) {
                selected.dynamicShift = constant(selected.bits.shift, t.natural);
                selected.dynamicExcess = constant(selected.bits ? 64 - selected.bits.width : 0, t.natural);
            }
            f.jump(from, join, {selected.id, selected.dynamicShift, selected.dynamicExcess});
        };
        edge(left, a);
        edge(right, b);
    } else {
        if (place) {
            conditionalLifetime(result, a, first);
            conditionalLifetime(result, b, first);
        }
        f.jump(left, join, {a.id});
        f.jump(right, join, {b.id});
    }
    block = join;
    return result;
}

Value Generator::unary(E e, Value v) {
    const auto& at = e->token;
    if (at.text == "&") {
        if (auto fn = methodAddress(e->args.front())) return *fn;
        if (!e->args.front()->templateId())
            if (auto m =
                    unit.memberAddress(e->args.front(), active, inDefaultMember ? self.type : staticContext))
                return {m->type, constant(m->bits, m->type)};
    }
    if (!v.type) v = eval(e->args.front());
    if (v.type->operatorOperand()) {
        std::vector<Value> rest;
        if (e->form == Form::postfix) rest.push_back({t.integer, constant(0, t.integer)});
        if (auto value = overloaded(at, at.text, v, std::move(rest), nullptr, nullptr, e)) return *value;
    }
    if (at.text == "&") {
        if (v.bitField()) fail(at, "cannot take address of a bit-field");
        if (!v.lvalue()) fail(at, "address of a temporary");
        return {t.pointer(v.type), exposedAddress(v.id)};
    }
    if (at.text == "++" || at.text == "--") return increment(v, at, e->form == Form::postfix);
    if (at.text == "!") return asBool(v, at, true);
    if (at.text == "+" && v.type->tag == Tag::Record && unit.record(v.type).lambda)
        return closurePointer(v, nullptr, at);
    if (v.type->tag == Tag::Record) v = scalarConversion(v, nullptr, at);
    v = promotesToInt(v) ? convert(v, t.integer, at) : read(v, at);
    if (at.text == "+" && v.type->pointer()) return v;
    if (at.text == "*") {
        if (!v.type->pointer() || v.type->sub == t.unit) fail(at, "expected pointer to object or function");
        return {v.type->sub, v.id, true};
    }
    if (!v.type->numeric()) fail(at, "expected numeric expression");
    auto type = common(t, v.type, t.integer);
    if (at.text == "+") return {type, v.id};
    if (at.text == "-") return {type, op(type == t.real ? Op::FNEG : Op::NEG, type, {v.id})};
    if (at.text == "~" && type != t.real) return {type, op(Op::NOT, type, {v.id})};
    fail(at, "invalid unary operator");
}

// Evaluate in a detached block to use the exact same overload and conversion
// rules. Discard the speculative instructions, including any scratch objects.
Ty Generator::typeOf(E e) {
    return inspect(e).type;
}

Value Generator::inspect(E e) {
    if (auto it = inspected.find(e); it != inspected.end()) return it->second;
    auto old = block;
    auto nodes = f.nodes.size(), slots = f.scalars.size();
    auto locals = f.locals;
    auto temps = temporaries.size(), flags = guards.size();
    auto saved = std::exchange(unevaluated, true);
    auto first = f.addBlock();
    block = first;
    auto type = eval(e);
    type.id = none;
    f.nodes.resize(nodes);
    ownedTemporaries.erase(ownedTemporaries.lower_bound(Id(nodes)), ownedTemporaries.end());
    enclosingTemporary.erase(enclosingTemporary.lower_bound(Id(nodes)), enclosingTemporary.end());
    f.scalars.resize(slots);
    f.locals = locals;
    temporaries.resize(temps);
    guards.resize(flags);
    unevaluated = saved;
    f.blocks.resize(first);
    block = old;
    inspected.emplace(e, type);
    return type;
}

Ty Generator::deducedClass(E e) {
    std::vector<ArgumentType> args;
    for (auto arg : e->args)
        args.push_back(callShape(arg).argumentType());
    auto type = Parser::deduceClass(unit, e, args);
    tx.synchronize();
    return type;
}

Value Generator::eval(E e) {
    if (++depth > 512) fail(e->token, "expression nesting limit exceeded");
    resolveTemplate(e);
    Value value;
    if (e->form == Form::construct && e->type->deducedClass()) {
        Expr substitution = *e;
        substitution.type = deducedClass(e);
        value = evaluate(&substitution);
    } else if (e->type && e->type->needsLookup()) {
        Expr substitution = *e;
        substitution.type = resolveType(e->type, e->token);
        value = evaluate(&substitution);
    } else
        value = evaluate(e);
    --depth;
    return value;
}

Value Generator::evaluate(E e) {
    const auto& at = e->token;
    const auto& s = at.text;
    const auto& args = e->args;
    switch (e->form) {
    case Form::lambda:
        return lambda(e);
    case Form::allocation:
        return allocate(e);
    case Form::deleteObject:
    case Form::deleteArray:
        return release(e);
    case Form::name:
        if (e->local) {
            auto owner = inDefaultMember ? self.type : active ? active->owner : nullptr;
            // A class method cannot implicitly capture a block variable.
            // Preserve declaration-only uses and usable constants, and
            // never fall through to a shadowed namespace declaration.
            if (owner && !unit.declaration(owner).lambda && !localName(s)) {
                auto type = e->local->type;
                if (unevaluated && type && !type->undeduced() && !type->needsLookup()) {
                    auto object = type->reference() ? type->sub : type;
                    return {object, constant(0, t.pointer(object)), true, false, type};
                }
                if (e->local->integer) return {type, constant(*e->local->integer, type)};
                fail(at, "local class cannot capture automatic variable '" + s + "'");
            }
        }
        if ((e->templateId() || unit.importingClass(s) ||
             (e->lookup && (e->lookup->ordinary.size() > 1 || e->lookup->ordinary.begin()->second))) &&
            functionName(e))
            return callbackAddress(e, nullptr);
        return e->globalName() ? lookupNamespace(at, e->definitionPoint) : lookup(at, e->definitionPoint);
    case Form::literal: {
        if (at.kind == TokenKind::string) {
            if (unevaluated)
                return {t.array(t.qualified(t.character), Index(decodeLiteral(at).size() + 1)),
                        constant(0, t.pointer(t.character)), true};
            auto literal = tx.literalAddress(e);
            return {t.array(t.qualified(t.character), literal.length), address(literal.address, true), true};
        }
        auto [type, bits] = literal(t, at);
        return {type,    constant(bits, type),
                false,   false,
                nullptr, at.kind == TokenKind::number && type->integral() && !bits};
    }
    case Form::unary:
    case Form::postfix:
        return unary(e);
    case Form::conditional:
        return conditional(e);
    case Form::binary: {
        auto arithmeticValue = [&](Value x) {
            return promotesToInt(x) ? convert(x, t.integer, at) : read(x, at);
        };
        if (s == ".*" || s == "->*") return memberAccess(e);
        if (s == ",") {
            auto first = eval(args[0]);
            if (auto result = sequencedCall(e, first)) return *result;
            discardedResult(args[0], first);
            return eval(args[1]);
        }
        if (s == "&&" || s == "||") return logical(e);
        if (s.ends_with('=') && s != "!=" && s != "==" && s != "<=" && s != ">=") {
            auto target = typeOf(args[0]);
            auto op = at;
            op.text = "operator" + s;
            // If a free operator can participate, compare the signatures
            // before evaluating either operand. Evaluate the right side
            // first once its reference/value binding is known.
            if (s != "=" && args[1]->form != Form::list &&
                (unit.adlNames.contains(op.text) || unit.functionTemplates.contains(op.text) ||
                 tx.functions.contains(op.text)) &&
                !functionName(args[1])) {
                auto left = inspect(args[0]);
                auto right = inspect(args[1]);
                if (auto result = overloaded(at, s, left, {right}, nullptr, e)) return *result;
            }
            if (target->tag == Tag::Record) {
                auto owner = memberOwner(target, op.text, true);
                if (owner && s == "=" && args[1]->form != Form::list && !functionName(args[1])) {
                    auto right = inspect(args[1]);
                    if (t.plain(right.type) == t.plain(target)) {
                        // The implicit assignment operator can beat every
                        // visible template, even if all templates disappear.
                        auto left = inspect(args[0]);
                        auto choice = chooseAssignment(unit, unit.record(target), left.argumentType(),
                                                       right.argumentType(), op);
                        if (auto fn = choice.fn) {
                            op.text = fn->name.text;
                            return callSet(op, {conversionTarget(*fn, op)}, std::span(args).subspan(1), left,
                                           {}, CallMode::dynamic, args[0]);
                        }
                        owner.reset();
                    }
                }
                if (owner) {
                    if (owner->offset == none) fail(at, "ambiguous base class");
                    auto type = t.qualified(owner->type, target->readOnly);
                    op.text = type->name + "::" + op.text;
                    auto receiver = inspect(args[0]);
                    receiver.type = type;
                    return callNamed(op, std::span(args).subspan(1), receiver, {}, CallMode::dynamic, {},
                                     args[0]);
                }
                if (s == "=") {
                    auto rhs = args[1]->form == Form::list ? materialize(target, args[1], at) : eval(args[1]);
                    if (!unit.base(rhs.type, target)) rhs = convertObject(rhs, target, at);
                    auto lhs = eval(args[0]);
                    // Unqualified implicit operator= accepts rvalue receivers
                    // and always returns a reference to its destination.
                    lhs.place = true;
                    lhs.expiring = false;
                    assign(lhs, rhs, at);
                    return lhs;
                }
            }
            auto rhs = s == "=" && args[1]->form == Form::list ? argument(args[1], target)
                       : s == "=" && (target->codePointer() || functionName(args[1]))
                           ? read(contextual(args[1], target), at)
                       : s == "=" ? rvalue(args[1])
                                  : arithmeticValue(eval(args[1]));
            // Built-in assignment evaluates the right operand, including a
            // potentially stateful conversion, before evaluating the left.
            if (s == "=" && rhs.type->tag == Tag::Record && !target->object()) rhs = convert(rhs, target, at);
            auto lhs = eval(args[0]);
            if (auto value = overloaded(at, s, lhs, {rhs}, nullptr, nullptr, e)) return *value;
            if (s != "=") {
                if (lhs.type->tag == Tag::Record) lhs = scalarConversion(lhs, nullptr, at);
                auto base = at;
                base.text.pop_back();
                rhs = binary(base, arithmeticValue(lhs), rhs);
            }
            assign(lhs, rhs, at);
            return lhs;
        }
        const bool comparison = comparisonOperator(s);
        if (comparison) {
            auto lhs = inspect(args[0]);
            auto rhs = inspect(args[1]);
            if (lhs.type->operatorOperand() || rhs.type->operatorOperand()) {
                auto lookup = [&](const Token& name, bool reverse) {
                    std::array values{lhs, rhs};
                    if (reverse) std::swap(values[0], values[1]);
                    ComparisonGroup group;
                    if (values[0].type->tag == Tag::Record)
                        group.owner = memberOwner(values[0].type, name.text, true);
                    for (auto c : associated(name, values, e))
                        group.functions.push_back(c.syntax);
                    return group;
                };
                auto choice = chooseComparison(unit, e, {lhs.argumentType(), rhs.argumentType()}, lookup,
                                               [&] { tx.synchronize(); });
                if (choice) {
                    auto [name, target, owner, rewrite] = *choice;
                    auto [fn, part] = target;
                    bool member = fn->owner != nullptr;
                    auto call = memberTarget(name, member ? owner.type : nullptr, fn, part);
                    bool reverse = rewrite == Rewrite::reversed;
                    // Convert in script source order, even if the selected
                    // operator takes the original LHS as its second argument.
                    std::vector<Value> values(2);
                    for (unsigned i = 0; i != 2; ++i) {
                        const auto index = reverse ? 1 - i : i;
                        values[index] = !index && fn->method()
                                            ? eval(args[i])
                                            : argument(args[i], fn->parameters[index].type);
                    }
                    if (fn->method()) {
                        auto base = adjust(values.front(), owner, name);
                        if (part.type != owner.type) base = adjust(base, part, name);
                        values.front() = {t.pointer(base.type), base.id};
                    }
                    auto result = invokeSelected(call, name, std::move(values), {}, fn->method());
                    if (rewrite != Rewrite::none && name.text == "operator==" &&
                        (result.type->tag != Tag::Bool || result.place))
                        fail(at, "rewritten operator== must return bool");
                    auto negate = [&](Value value) { return asBool(value, at, true); };
                    auto compare = [&](Value order, bool reversed) {
                        Value zero{t.integer, constant(0, t.integer), false, false, nullptr, true};
                        if (reversed) std::swap(zero, order);
                        if (auto value = overloaded(at, s, order, {zero}, nullptr, nullptr, e)) return *value;
                        return binary(at, arithmeticValue(order), arithmeticValue(zero));
                    };
                    return comparisonResult(s, rewrite, result, negate, compare);
                }
            }
        }
        // References in operator overloads still need the original place.
        auto lhs = eval(args[0]);
        auto before = read(lhs, args[0]->token);
        auto rhs = eval(args[1]);
        if (!comparison)
            if (auto value = overloaded(at, s, lhs, {rhs}, &before, nullptr, e)) return *value;
        if (promotesToInt(lhs)) before = convert(before, t.integer, at);
        return binary(at, before, arithmeticValue(rhs));
    }
    case Form::typeInfo: {
        const auto value = e->type ? Value{e->type} : inspect(args.front());
        auto subject = value.type;
        auto info = unit.typeInfo(subject, at);
        if (unevaluated) return {info, none, true};
        if (value.place && subject->tag == Tag::Record && unit.record(subject).polymorphic) {
            tx.synchronize();
            auto object = eval(args.front());
            requireOrTrap(op(Op::NE, ir::Type::mask, {object.id, constant(0, t.pointer(subject))}), 13);
            const auto& slots = tx.tables.at(subject->name);
            auto vptr = load(offset(object.id, slots.front().offset), t.pointer(t.unit));
            auto header = op(Op::SUB, ir::Type::pointer, {vptr, constant(1, t.natural)});
            return {info, load(header, t.pointer(info)), true};
        }
        return {info, address(tx.typeInfoAddress(subject, at), true), true};
    }
    case Form::size:
    case Form::align: {
        auto type = e->type;
        if (!type) {
            auto value = inspect(args[0]);
            if (value.bitField()) fail(at, "sizeof applied to a bit-field");
            type = value.type;
        }
        auto cells = unit.cells(type->reference() ? type->sub : type, at.location);
        return {t.natural, constant(e->form == Form::size ? cells : 1, t.natural)};
    }
    case Form::index: {
        auto baseValue = eval(args[0]);
        auto a = read(baseValue, args[0]->token);
        if (a.type->tag == Tag::Record && hasMethod(a.type, "operator[]")) {
            Token method = at;
            method.text = "operator[]";
            auto base = resolve(a, method, true);
            method.text = base.type->name + "::" + method.text;
            return callNamed(method, std::span(args).subspan(1), base, {}, CallMode::dynamic);
        }
        if (args.size() != 2) fail(at, "built-in subscript requires exactly one index");
        auto indexValue = eval(args[1]);
        auto b = read(indexValue, args[1]->token);
        auto add = at;
        add.text = "+";
        auto p = binary(add, a, b);
        if (!p.type->pointer()) fail(at, "subscript requires a pointer or array");
        // Built-in indexing of an array subobject retains both its value
        // category and its enclosing temporary. Indexing a pointer does not.
        auto array = baseValue.type->tag == Tag::Array ? baseValue : indexValue;
        bool isArray = array.type->tag == Tag::Array;
        if (isArray) subobject(array, p.id);
        return {p.type->sub, p.id, true, isArray && !array.lvalue()};
    }
    case Form::call:
        return call(e);
    case Form::convert:
        return convert(contextual(args[0], e->type), e->type, at, true);
    case Form::construct:
        if (e->type->object()) return materialize(e->type, e, at);
        if (e->type == t.unit && args.empty()) return {t.unit, none};
        if (args.empty()) return {e->type, constant(0, e->type)};
        if (args.size() == 1) return convert(contextual(args[0], e->type), e->type, at, true);
        fail(at, "too many arguments to scalar conversion");
    case Form::list:
        if (args.size() == 1) return eval(args[0]);
        fail(at, "initializer list requires a target type");
    case Form::member:
        return memberValue(e);
    }
    throw std::logic_error("invalid expression kind");
}
} // namespace advcc::cpp
