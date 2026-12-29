#include "array_init.hpp"
#include "generator.hpp"
#include "overload.hpp"
#include "union_members.hpp"

#include <algorithm>

namespace advcc::cpp {

bool Unit::accessible(Ty owner, Access access, const Function* active, Ty context) const {
    if (access == Access::public_) return true;
    const auto& target = record(owner);
    auto allowed = [&](Ty type) {
        const auto& caller = record(type);
        return caller.type == target.type || std::ranges::any_of(target.friendTypes, [&](Ty granted) {
            return granted->deducedClass() ? granted->name == caller.primary : granted == caller.type;
        });
    };
    for (auto type = context; type; type = record(type).enclosing) {
        if (allowed(type)) return true;
        if (access == Access::protected_ && base(type, owner)) return true;
    }
    // A lambda inherits access from its defining function. A nested class
    // has the rights of its enclosing class, never the other way round.
    for (; active; active = active->owner ? record(active->owner).lexicalFunction : nullptr) {
        for (auto fn : target.friendFunctions)
            if (fn == active || fn->sameDeclaration(*active)) return true;
        for (Ty type = active->owner; type; type = record(type).enclosing) {
            if (allowed(type)) return true;
            if (access == Access::protected_ && base(type, owner)) return true;
        }
    }
    return false;
}

bool Generator::accessible(Ty owner, Access access) const {
    return unit.accessible(owner, access, active, inDefaultMember ? self.type : staticContext);
}

Value Generator::object(E member, bool destructor) {
    auto object = eval(member->args.front());
    if (member->token.text == "->") {
        object = read(object, member->token);
        if (object.type->tag == Tag::Record) {
            std::set<Ty> seen;
            auto arrow = member->token;
            arrow.text = "operator->";
            while (object.type->tag == Tag::Record && hasMethod(object.type, arrow.text)) {
                if (!seen.insert(object.type).second) fail(arrow, "recursive operator->");
                object = read(method(object, arrow, {}), arrow);
            }
        }
        if (!object.type->pointer()) fail(member->token, "expected a pointer before '->'");
        object = {object.type->sub, object.id, true};
    }
    if (object.type->tag != Tag::Record && !destructor)
        fail(member->token, "member access requires a record type");
    return object;
}

std::optional<Value> Generator::field(Value base, const Token& token) {
    if (!memberOwner(base.type, token.text, false)) return {};
    auto at = token;
    base = resolve(base, at, false);
    auto& owner = unit.record(base.type);
    if (auto found = owner.localField(at.text)) {
        if (found->offset == none) fail(at, "ambiguous data member");
        const auto& var = found->field->var;
        unit.deprecated(at, var.flags.attributes);
        if (!accessible(base.type, found->access)) fail(at, "inaccessible member '" + at.text + "'");
        Id addr = offset(base.id, found->offset);
        if (var.type->reference()) return Value{var.type->sub, load(addr, var.type), true, false, var.type};
        subobject(base, addr);
        Ty type = base.type->readOnly && !var.flags.mutable_ ? t.qualified(var.type) : var.type;
        Value result{type, addr, true, !base.lvalue(), var.type};
        result.bits = var.bits;
        return result;
    }
    auto qualified = at;
    qualified.text = owner.type->name + "::" + at.text;
    return lookupGlobal(qualified);
}

void Generator::copy(Id dest, Ty type, Value from, const Token& at, bool assignment, bool direct) {
    if (auto b = unit.base(from.type, type)) from = adjust(from, *b, at);
    if (t.plain(from.type) != t.plain(type))
        fail(at, "cannot copy '" + describe(from.type) + "' into '" + describe(type) + "'");
    if (type->tag == Tag::Array) {
        auto stride = unit.cells(type->sub, at.location);
        if (largeArray(type->count, stride)) {
            return arrayLoop(constant(type->count, t.natural), false, [&](Id i) {
                auto src = element(from.id, i, stride);
                copy(element(dest, i, stride), type->sub, {from.type->sub, src, true, !from.lvalue()}, at,
                     assignment, direct);
            });
        }
        for (Index i = 0; i < type->count; ++i) {
            auto src = offset(from.id, i * stride);
            copy(offset(dest, i * stride), type->sub, {from.type->sub, src, true, !from.lvalue()}, at,
                 assignment, direct);
        }
        return;
    }
    if (type->tag != Tag::Record) {
        if (assignment && (type->readOnly || type->reference())) fail(at, "member prevents copy assignment");
        store(dest, load(from.id, type));
        return;
    }
    auto& rec = unit.record(type);
    auto choice = assignment ? chooseAssignment(unit, rec, {type, true}, from.argumentType(), at)
                             : chooseCopy(unit, rec, from.argumentType(), at, direct);
    if (auto fn = choice.fn) {
        auto name = at;
        name.text = fn->name.text;
        invokeSelected(conversionTarget(*fn, name), name, {{t.pointer(rec.type), dest}, from}, {},
                       assignment);
        return;
    }
    if (choice.deleted) {
        if (rec.union_ && assignment) fail(at, "union member prevents copy assignment");
        fail(at, "use of implicitly deleted copy operation");
    }
    from.type = choice.parameter->sub;
    from.place = true;
    from.expiring = choice.parameter->tag == Tag::RReference;
    // An implicit special member is emitted inline, but access belongs
    // to its class. Neither grant it the caller's friendship nor leak
    // its own access when returning from a nested copy or a failed probe.
    struct ImplicitScope {
        Generator& generator;
        Ty owner;
        const Function* active = std::exchange(generator.active, nullptr);
        Ty context = std::exchange(generator.staticContext, owner);
        bool inDefault = std::exchange(generator.inDefaultMember, false);
        ~ImplicitScope() {
            generator.inDefaultMember = inDefault;
            generator.staticContext = context;
            generator.active = active;
        }
    } scope{*this, rec.type};
    memberwise(dest, type, from, at, assignment);
}

// Explicitly defaulted special members must bypass their own overload, but
// each base and array element still selects its own constructor or operator.
void Generator::memberwise(Id dest, Ty type, Value from, const Token& at, bool assignment) {
    auto& rec = unit.record(type);
    if (rec.union_) {
        // A union's active alternative need not be statically known. Move
        // the representation once, without converting any overlapping field.
        if (active && active->flags.defaulted && active->owner == rec.type &&
            !trivialUnionTransfer(unit, rec, assignment, active->parameters[1].type, active, at))
            fail(at, "union member prevents defaulted transfer");
        if (assignment && !rec.assignableStorage) fail(at, "member prevents copy assignment");
        auto storage = t.array(t.natural, rec.size);
        copy(dest, storage, {storage, from.id, true}, at, assignment);
        return;
    }
    // Each offset can emit instructions. Sequence them explicitly so the
    // host compiler's argument evaluation order never selects the IR layout.
    auto part = [&](Ty type, Index position, bool mutableField = false) {
        auto src = from.type->readOnly && !mutableField ? t.qualified(type) : type;
        auto address = offset(from.id, position);
        copy(offset(dest, position), type, {src, address, true, !from.lvalue()}, at, assignment, true);
    };
    for (auto b : rec.bases)
        part(b.type, b.offset);
    if (!assignment) installTables({rec.type, dest});
    Index copied = none;
    for (auto& [var, position] : rec.fields) {
        if (var.bits) {
            if (assignment && readOnly(var.type)) fail(at, "member prevents copy assignment");
            if (copied != position) part(t.natural, position);
            copied = position;
            continue;
        }
        if (var.type->tag == Tag::RReference && !assignment && (from.lvalue() || readOnly(from.type)))
            fail(at, "cannot copy an rvalue reference member");
        part(var.type, position, var.flags.mutable_);
    }
}

void Generator::defaultMember(Id dest, const Variable& var, Value parent, Id lifetimeOwner) {
    auto saved = std::exchange(self, parent);
    bool wasDefault = std::exchange(inDefaultMember, true);
    initialize(dest, var.type, var.init, var.name, lifetimeOwner, var.bits);
    self = saved;
    inDefaultMember = wasDefault;
}

// Member-initializer order is declaration order, even when the list is reversed.
void Generator::members(const Function& fn) {
    auto& rec = unit.record(fn.owner);
    if (rec.union_ && fn.flags.defaulted && !defaultUnionAvailable(unit, rec))
        fail(fn.name, "use of deleted default union constructor");
    for (const auto& [name, init] : fn.members) {
        if (name.text == rec.type->name) {
            if (fn.members.size() != 1) fail(name, "delegation must be the only member initializer");
            construct(self.id, rec.type, init, name, true);
            endExpression();
            return;
        }
        if (std::ranges::any_of(rec.bases, [&](auto& b) { return b.type->name == name.text; })) continue;
        if (std::ranges::none_of(rec.fields,
                                 [&](const Field& field) { return field.var.name.text == name.text; }))
            fail(name, "unknown member initializer '" + name.text + "'");
    }
    for (auto b : rec.bases) {
        if (fn.inherited && fn.inherited->owner == b.type) {
            // Access was checked where the derived constructor was selected.
            auto callee = requireSelected(fn.name, {fn.inherited}, nullptr, Access::public_);
            auto inputs = f.blocks[0].parameters;
            inputs.front() = offset(self.id, b.offset);
            f.emit(block, {ir::Kind::call, ir::Type::unit, callee.id, std::move(inputs)});
            continue;
        }
        auto it = std::ranges::find_if(fn.members, [&](auto& m) { return m.first.text == b.type->name; });
        construct(offset(self.id, b.offset), b.type, it == fn.members.end() ? nullptr : it->second, fn.name,
                  true);
        endExpression();
    }
    installTables(self);
    auto selected = rec.union_ ? rec.selectedField(nullptr, &fn) : nullptr;
    for (auto& field : rec.fields) {
        if (rec.union_ && selected != &field) continue;
        auto& [var, position] = field;
        auto it = std::ranges::find_if(fn.members, [&](auto& m) { return m.first.text == var.name.text; });
        auto dest = offset(self.id, position);
        if (it != fn.members.end())
            initialize(dest, var.type, it->second, it->first, dest, var.bits);
        else
            defaultMember(dest, var, self);
        endExpression();
    }
}

Value Generator::materialize(Ty type, E init, const Token& at) {
    auto result = Value{type, temporary(type, at)};
    initialize(result.id, type, init, at);
    schedule(result, at);
    return result;
}

void Generator::constructFromOperator(Id dest, Ty type, Value from, Function& fn, const Token& at) {
    // Same-type prvalues construct directly in the caller's storage.
    // References and derived results still need a copy or a slice.
    auto value = invokeConversion(from, fn, at, {type, dest});
    if (value.id != dest) copy(dest, type, value, at);
}

Value Generator::convertObject(Value from, Ty target, const Token& at, Id destination, bool explicitCast) {
    auto& rec = unit.record(target->reference() ? target->sub : target);
    auto& fn = *recordConversion(unit, from.argumentType(), target, explicitCast, &at);
    if (target->reference() && fn.special == Special::conversion) return invokeConversion(from, fn, at);
    if (rec.abstract()) fail(at, "cannot instantiate abstract class");
    auto dest = destination == none ? temporary(rec.type, at) : destination;
    if (fn.special == Special::conversion) {
        constructFromOperator(dest, rec.type, from, fn, at);
    } else {
        auto name = at;
        name.text = fn.name.text;
        invokeSelected(conversionTarget(fn, name), name, {{t.pointer(rec.type), dest}, from}, {}, false);
    }
    Value result{rec.type, dest};
    if (destination == none) schedule(result, at);
    return result;
}

void Generator::construct(Id dest, Ty type, E init, const Token& at, bool subobject, Id lifetimeOwner,
                          bool directCopy) {
    auto& rec = unit.record(type);
    tx.synchronize();
    // A dependent class-id may become the destination type. Resolve it
    // before testing for direct construction so an immovable prvalue never
    // takes the temporary-and-copy path.
    if (init && init->form == Form::construct && (init->type->deducedClass() || init->type->needsLookup())) {
        Expr substitution = *init;
        substitution.type =
            init->type->deducedClass() ? deducedClass(init) : resolveType(init->type, init->token);
        return construct(dest, type, &substitution, at, subobject, lifetimeOwner, directCopy);
    }
    if (!subobject && rec.abstract()) fail(at, "cannot instantiate abstract class '" + describe(type) + "'");
    bool list = init && (init->form == Form::list ||
                         (init->form == Form::construct && t.plain(init->type) == rec.type));
    if (init && !list) {
        if (init->form == Form::binary && init->token.text == "," && !tx.functions.contains("operator,")) {
            eval(init->args[0]);
            return construct(dest, type, init->args[1], at, subobject, lifetimeOwner, directCopy);
        }
        auto v = init->form == Form::call          ? call(init, {type, dest})
                 : init->form == Form::lambda      ? lambda(init, {type, dest})
                 : init->form == Form::conditional ? conditional(init, {type, dest})
                                                   : eval(init);
        if (v.id == dest) return;
        if (unit.base(v.type, type)) return copy(dest, type, v, at, false, directCopy);
        convertObject(v, type, at, dest);
        return;
    }
    const std::vector<E> empty;
    const auto& values = init ? init->args : empty;
    if (rec.constructors) {
        if (auto fn =
                listConstructor(unit, rec, init, [&](E arg) { return callShape(arg).argumentType(); })) {
            auto name = at;
            name.text = fn->name.text;
            auto target = conversionTarget(*fn, name);
            Expr sequence{Form::list, init->token, values};
            E argument = &sequence;
            callSet(name, {target}, std::span(&argument, 1), {rec.type, dest, true}, {},
                    init->copyList ? CallMode::copyList : CallMode::ordinary);
            return;
        }
    }
    // An overloaded function has no type until we know the field or
    // constructor parameter that receives its address.
    if (values.size() == 1 && values[0]->form != Form::list && !functionName(values[0])) {
        auto shape = inspect(values.front());
        auto source = t.plain(shape.type);
        if (source == rec.type ||
            ((init->token.text == "static_cast" || rec.aggregate()) && unit.base(source, rec.type)))
            return construct(dest, type, values[0], at, subobject, lifetimeOwner, !init->copyList);
        if ((rec.constructors || init->token.text != "{") && source->tag == Tag::Record &&
            !unit.base(source, rec.type)) {
            auto conversion = recordConversion(unit, shape.argumentType(), rec.type, true);
            if (conversion && conversion->special == Special::conversion) {
                constructFromOperator(dest, rec.type, eval(values[0]), *conversion, at);
                return;
            }
        }
    }

    if (listType(type)) return this->list(dest, rec, init, at, lifetimeOwner);
    if (rec.constructors) {
        Token name = at;
        name.text = rec.type->name + "::" + rec.name.text;
        // The class has user-declared constructors even when the
        // constraints of this specialization exclude every declaration.
        if (!tx.functions.contains(name.text) && !unit.functionTemplates.contains(name.text))
            fail(at, "no matching constructor for '" + rec.name.text + "'");
        callNamed(name, values, {rec.type, dest, true}, {},
                  init && init->copyList ? CallMode::copyList : CallMode::ordinary);
        return;
    }
    if (rec.union_ && values.empty() && (!init || init->token.text != "{") &&
        !defaultUnionAvailable(unit, rec))
        fail(at, "use of deleted default union constructor");
    // Parenthesized aggregate initialization only retains temporaries
    // until the end of the full expression.
    if (!init || init->token.text != "{") lifetimeOwner = none;
    std::size_t i = 0;
    bool designated =
        !values.empty() && !values.front()->member.empty() && values.front()->form == Form::list;
    auto shape = [&](E e) { return inspect(e).argumentType(); };
    for (auto b : rec.bases) {
        ArrayCursor cursor{unit, init, i};
        auto value = designated ? nullptr : cursor.take(b.type, shape);
        i = cursor.next;
        construct(offset(dest, b.offset), b.type, value, at, true, lifetimeOwner);
    }
    installTables({rec.type, dest});
    auto selected = rec.union_ ? rec.selectedField(values.empty() ? nullptr : values.front()) : nullptr;
    for (auto& field : rec.fields) {
        if (rec.union_ && selected != &field) continue;
        auto& [var, position] = field;
        auto target = offset(dest, position);
        E value = i < values.size() ? values[i] : nullptr;
        if (value && designated) {
            if (value->member != var.name.text)
                value = nullptr;
            else
                value = value->args.front();
        } else if (value && value->form == Form::list && !value->member.empty()) {
            fail(value->token, "cannot mix designated and positional initializers");
        }
        if (!value) {
            defaultMember(target, var, {rec.type, dest, true}, lifetimeOwner);
            continue;
        }
        if (!accessible(type, var.flags.access)) fail(at, "inaccessible member '" + var.name.text + "'");
        ArrayCursor cursor{unit, init, i};
        if (!designated && var.type->object()) {
            value = cursor.take(var.type, shape);
            i = cursor.next;
        } else
            ++i;
        initialize(target, var.type, value, var.name, lifetimeOwner, var.bits);
    }
    if (i != values.size())
        fail(at, designated ? "unknown or out-of-order designator" : "too many aggregate initializers");
}

// Defaulted comparisons test bases, then fields, and stop at the first mismatch.
// An array participates element by element instead of decaying to a pointer.
void Generator::defaultOperation(const Function& fn, const std::vector<Id>& params) {
    auto& at = fn.name;
    if (!fn.method() || fn.parameters.size() != 2 || !fn.parameters[1].type->reference() ||
        t.plain(fn.parameters[1].type->sub) != fn.owner)
        fail(at, "invalid defaulted member signature");
    auto rhs = params.back();
    const auto sourceType = fn.parameters[1].type;
    Value source{sourceType->sub, rhs, true, sourceType->tag == Tag::RReference};
    if (fn.special == Special::constructor) {
        memberwise(self.id, fn.owner, source, at, false);
        f.ret(block);
        return;
    }
    if (at.text.ends_with("::operator=")) {
        if (result != t.reference(fn.owner) || self.type->readOnly) fail(at, "invalid defaulted assignment");
        memberwise(self.id, fn.owner, source, at, true);
        f.ret(block, self.id);
        return;
    }
    if (unit.record(fn.owner).union_) fail(at, "cannot default a union comparison");
    if (result != t.boolean || !self.type->readOnly || !fn.parameters[1].type->sub->readOnly)
        fail(at, "defaulted equality needs const operands and a bool result");
    auto mismatch = f.addBlock();
    auto eq = at;
    eq.text = "==";
    auto compare = [&](auto& visit, Ty type, Id a, Id b, BitField bits = {}) -> void {
        if (type->tag == Tag::Array) {
            auto stride = unit.cells(type->sub, at.location);
            if (largeArray(type->count, stride)) {
                return arrayLoop(constant(type->count, t.natural), false, [&](Id i) {
                    auto right = element(b, i, stride);
                    visit(visit, type->sub, element(a, i, stride), right);
                });
            }
            for (Index i = 0; i < type->count; ++i) {
                auto right = offset(b, i * stride);
                visit(visit, type->sub, offset(a, i * stride), right);
            }
            return;
        }
        if (type->reference()) fail(at, "cannot default comparison of reference members");
        Value lhs{t.qualified(type), a, true}, rhs{t.qualified(type), b, true};
        lhs.bits = rhs.bits = bits;
        Value match;
        if (auto custom = overloaded(eq, "==", lhs, {rhs}))
            match = asBool(*custom, eq);
        else {
            auto right = read(rhs, eq);
            match = binary(eq, read(lhs, eq), right);
        }
        endExpression();
        auto next = f.addBlock();
        f.branch(block, match.id, {next}, {mismatch});
        block = next;
    };
    auto& rec = unit.record(fn.owner);
    auto part = [&](Ty type, Index position, BitField bits = {}) {
        auto right = offset(rhs, position);
        compare(compare, type, offset(self.id, position), right, bits);
    };
    for (auto b : rec.bases)
        part(b.type, b.offset);
    for (auto& member : rec.fields)
        part(member.var.type, member.offset, member.var.bits);
    f.ret(block, constant(1, t.boolean));
    block = mismatch;
    f.ret(block, constant(0, t.boolean));
}
} // namespace advcc::cpp
