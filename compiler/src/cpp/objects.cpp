#include "generator.hpp"
#include "overload.hpp"

#include <algorithm>

namespace advcc::cpp {

bool Unit::accessible(Ty owner, Access access, const Function* active, Ty context) const {
    if (access == Access::public_) return true;
    const auto& target = record(owner);
    for (auto type = context; type; type = record(type).enclosing) {
        if (record(type).type == target.type ||
            std::ranges::find(target.friendTypes, type) != target.friendTypes.end())
            return true;
        if (access == Access::protected_ && base(type, owner)) return true;
    }
    // A lambda inherits access from its defining function. A nested class
    // has the rights of its enclosing class, never the other way round.
    for (; active; active = active->owner ? record(active->owner).lexicalFunction : nullptr) {
        for (auto fn : target.friendFunctions)
            if (fn == active || (fn->name.text == active->name.text && fn->type == active->type &&
                                 fn->refQualifier == active->refQualifier))
                return true;
        for (Ty type = active->owner; type; type = record(type).enclosing) {
            if (type == target.type ||
                std::ranges::find(target.friendTypes, type) != target.friendTypes.end())
                return true;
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
    for (auto& [var, position] : owner.fields) {
        if (var.name.text != at.text) continue;
        unit.deprecated(at, var.flags.attributes);
        if (!accessible(base.type, var.flags.access)) fail(at, "inaccessible member '" + at.text + "'");
        Id addr = offset(base.id, position);
        if (var.type->reference()) return Value{var.type->sub, load(addr, var.type), true, false, var.type};
        subobject(base, addr);
        Ty type = base.type->readOnly && !var.flags.mutable_ ? t.qualified(var.type) : var.type;
        return Value{type, addr, true, !base.lvalue(), var.type};
    }
    auto qualified = at;
    qualified.text = owner.type->name + "::" + at.text;
    if (auto found = unit.staticMembers.find(qualified.text);
        found != unit.staticMembers.end() && !accessible(found->second.owner, found->second.access))
        fail(at, "inaccessible static data member '" + at.text + "'");
    if (auto i = tx.globals.find(qualified.text); i != tx.globals.end()) {
        auto& g = i->second;
        if (g.syntax) unit.deprecated(at, g.syntax->flags.attributes);
        auto addr = address(unevaluated ? g.address : tx.storage(g), true);
        if (g.type->reference()) return Value{g.type->sub, load(addr, g.type), true};
        return Value{g.type, addr, true};
    }
    return {};
}

void Generator::copy(Id dest, Ty type, Value from, const Token& at, bool assignment) {
    if (auto b = unit.base(from.type, type)) from = adjust(from, *b, at);
    if (t.plain(from.type) != t.plain(type))
        fail(at, "cannot copy '" + describe(from.type) + "' into '" + describe(type) + "'");
    if (type->tag == Tag::Array) {
        auto stride = unit.cells(type->sub, at.location);
        if (largeArray(type->count, stride)) {
            return arrayLoop(constant(type->count, t.natural), false, [&](Id i) {
                auto src = element(from.id, i, stride);
                copy(element(dest, i, stride), type->sub, {from.type->sub, src, true, !from.lvalue()}, at,
                     assignment);
            });
        }
        for (Index i = 0; i < type->count; ++i) {
            auto src = offset(from.id, i * stride);
            copy(offset(dest, i * stride), type->sub, {from.type->sub, src, true, !from.lvalue()}, at,
                 assignment);
        }
        return;
    }
    if (type->tag != Tag::Record) {
        if (assignment && (type->readOnly || type->reference())) fail(at, "member prevents copy assignment");
        store(dest, load(from.id, type));
        return;
    }
    auto& rec = unit.record(type);
    bool suppressMove = rec.destructor && !rec.implicitDestructor;
    bool declaredMove = false;
    for (auto fn : rec.methods) {
        if (fn->parameters.size() < 2) continue;
        bool ctor = fn->special == Special::constructor;
        if (!ctor && !fn->name.text.ends_with("::operator=")) continue;
        auto p = fn->parameters[1].type;
        if (fn->parameters.size() > 2 && !fn->parameters[2].init) continue;
        if (p->reference() ? t.plain(p->sub) != rec.type : ctor || t.plain(p) != rec.type) continue;
        suppressMove = true;
        declaredMove |= p->tag == Tag::RReference;
        if (ctor == assignment) continue;
        // Include deleted and explicitly defaulted declarations in overload
        // resolution. Only the selected defaulted body expands its members.
        if (assignment)
            method({rec.type, dest, true}, fn->name, {from});
        else
            direct(fn->name, {{t.pointer(rec.type), dest}, from});
        return;
    }
    if (declaredMove) fail(at, "use of implicitly deleted copy operation");
    if (suppressMove) {
        from.place = true;
        from.expiring = false;
        from.type = t.qualified(from.type);
    }
    memberwise(dest, type, from, at, assignment);
}

// Explicitly defaulted special members must bypass their own overload, but
// each base and array element still selects its own constructor or operator.
void Generator::memberwise(Id dest, Ty type, Value from, const Token& at, bool assignment) {
    auto& rec = unit.record(type);
    // Each offset can emit instructions. Sequence them explicitly so the
    // host compiler's argument evaluation order never selects the IR layout.
    auto part = [&](Ty type, Index position) {
        auto src = from.type->readOnly ? t.qualified(type) : type;
        auto address = offset(from.id, position);
        copy(offset(dest, position), type, {src, address, true, !from.lvalue()}, at, assignment);
    };
    for (auto b : rec.bases)
        part(b.type, b.offset);
    if (!assignment) installTables({rec.type, dest});
    for (auto& [var, position] : rec.fields)
        part(var.type, position);
}

void Generator::defaultMember(Id dest, const Variable& var, Value parent) {
    auto saved = std::exchange(self, parent);
    bool wasDefault = std::exchange(inDefaultMember, true);
    initialize(dest, var.type, var.init, var.name);
    self = saved;
    inDefaultMember = wasDefault;
}

// Member-initializer order is declaration order, even when the list is reversed.
void Generator::members(const Function& fn) {
    auto& rec = unit.record(fn.owner);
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
        auto it = std::ranges::find_if(fn.members, [&](auto& m) { return m.first.text == b.type->name; });
        baseInit(offset(self.id, b.offset), b.type, it == fn.members.end() ? nullptr : it->second, fn.name);
        endExpression();
    }
    installTables(self);
    for (auto& [var, position] : rec.fields) {
        auto it = std::ranges::find_if(fn.members, [&](auto& m) { return m.first.text == var.name.text; });
        auto dest = offset(self.id, position);
        if (it != fn.members.end())
            initialize(dest, var.type, it->second, it->first);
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

Value Generator::convertObject(Value from, Ty target, const Token& at, Id destination, bool explicitCast) {
    auto& rec = unit.record(target);
    if (rec.abstract) fail(at, "cannot instantiate abstract class");
    auto name = at;
    name.text = rec.type->name + "::" + rec.name.text;
    auto viable = conversionConstructors(unit, {from.type, from.lvalue(), from.nullConstant}, target);
    if (viable.empty()) fail(at, "no converting constructor for '" + describe(target) + "'");
    tx.synchronize();
    std::vector<Callable> choices;
    for (auto fn : viable) {
        if (fn->flags.explicit_ && !explicitCast) continue;
        for (auto choice : tx.functions.at(fn->name.text))
            if (choice.syntax == fn) choices.push_back(choice);
    }
    if (choices.empty()) fail(at, "explicit constructor in copy initialization");
    auto dest = destination == none ? temporary(rec.type, at) : destination;
    std::vector<Value> args{{t.pointer(rec.type), dest}, from};
    auto ctor = select(name, args, choices);
    invokeSelected(ctor, name, std::move(args), {}, false);
    Value result{rec.type, dest};
    if (destination == none) schedule(result, at);
    return result;
}

void Generator::construct(Id dest, Ty type, E init, const Token& at, bool subobject) {
    auto& rec = unit.record(type);
    tx.synchronize();
    // A dependent class-id may become the destination type. Resolve it
    // before testing for direct construction so an immovable prvalue never
    // takes the temporary-and-copy path.
    if (init && init->form == Form::construct && (init->type->deducedClass() || init->type->needsLookup())) {
        Expr substitution = *init;
        substitution.type =
            init->type->deducedClass() ? deducedClass(init) : resolveType(init->type, init->token);
        return construct(dest, type, &substitution, at, subobject);
    }
    if (!subobject && rec.abstract) fail(at, "cannot instantiate abstract class '" + describe(type) + "'");
    bool list = init && (init->form == Form::list ||
                         (init->form == Form::construct && t.plain(init->type) == rec.type));
    if (init && !list) {
        if (init->form == Form::binary && init->token.text == "," && !tx.functions.contains("operator,")) {
            eval(init->args[0]);
            return construct(dest, type, init->args[1], at, subobject);
        }
        auto v = init->form == Form::call          ? call(init, {type, dest})
                 : init->form == Form::lambda      ? lambda(init, {type, dest})
                 : init->form == Form::conditional ? conditional(init, {type, dest})
                                                   : eval(init);
        if (v.id == dest) return;
        if (unit.base(v.type, type)) return copy(dest, type, v, at);
        convertObject(v, type, at, dest);
        return;
    }
    const std::vector<E> empty;
    const auto& values = init ? init->args : empty;
    // An overloaded function has no type until we know the field or
    // constructor parameter that receives its address.
    if (values.size() == 1 && values[0]->form != Form::list && !functionName(values[0])) {
        auto source = t.plain(typeOf(values.front()));
        if (source == rec.type || (init->token.text == "static_cast" && unit.base(source, rec.type)))
            return construct(dest, type, values[0], at);
    }

    if (listType(type)) return this->list(dest, rec, init, at);
    if (rec.constructors) {
        Token name = at;
        name.text = rec.type->name + "::" + rec.name.text;
        if (init && init->token.text == "{" && tx.functions.contains(name.text)) {
            bool hasDefault = false;
            Ty preferred = nullptr;
            for (auto& target : tx.functions.at(name.text)) {
                const auto& p = target.syntax->parameters;
                if (p.size() == 1 || p[1].init) hasDefault = true;
                if (p.size() >= 2 && listType(p[1].type) && (p.size() == 2 || p[2].init))
                    preferred = p[1].type;
            }
            if (preferred && !(values.empty() && hasDefault)) {
                std::vector<Value> args{{t.pointer(rec.type), dest}};
                args.push_back(argument(init, preferred));
                auto ctor = select(name, args, tx.functions.at(name.text));
                if (init->copyList && ctor.syntax->flags.explicit_)
                    fail(at, "explicit constructor in copy-list initialization");
                invokeSelected(ctor, name, std::move(args), {}, false);
                return;
            }
        }
        callNamed(name, values, {rec.type, dest, true}, {},
                  init && init->copyList ? CallMode::copyList : CallMode::ordinary);
        return;
    }
    std::size_t i = 0;
    bool designated =
        !values.empty() && !values.front()->member.empty() && values.front()->form == Form::list;
    for (auto b : rec.bases) {
        auto value = !designated && i < values.size() ? values[i++] : nullptr;
        baseInit(offset(dest, b.offset), b.type, value, at);
    }
    installTables({rec.type, dest});
    for (auto& [var, position] : rec.fields) {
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
            defaultMember(target, var, {rec.type, dest, true});
            continue;
        }
        if (!accessible(type, var.flags.access)) fail(at, "inaccessible member '" + var.name.text + "'");
        if (!designated && var.type->tag == Tag::Array && value->form != Form::list &&
            (value->token.kind != TokenKind::string || t.plain(var.type->sub) != t.character)) {
            auto count = std::min<std::size_t>(values.size() - i, var.type->count);
            auto begin = values.begin() + i;
            value = unit.make(Form::list, value->token, {begin, begin + count});
            i += count;
        } else
            ++i;
        initialize(target, var.type, value, var.name);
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
    if (result != t.boolean || !self.type->readOnly || !fn.parameters[1].type->sub->readOnly)
        fail(at, "defaulted equality needs const operands and a bool result");
    auto mismatch = f.addBlock();
    auto eq = at;
    eq.text = "==";
    auto compare = [&](auto& visit, Ty type, Id a, Id b) -> void {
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
    auto part = [&](Ty type, Index position) {
        auto right = offset(rhs, position);
        compare(compare, type, offset(self.id, position), right);
    };
    for (auto b : rec.bases)
        part(b.type, b.offset);
    for (auto& member : rec.fields)
        part(member.var.type, member.offset);
    f.ret(block, constant(1, t.boolean));
    block = mismatch;
    f.ret(block, constant(0, t.boolean));
}
} // namespace advcc::cpp
