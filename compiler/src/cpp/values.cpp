#include "array_init.hpp"
#include "generator.hpp"
#include "opcodes.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

Id Generator::address(Index index, bool global) {
    return f.emit(block, {global ? ir::Kind::global : ir::Kind::local, ir::Type::pointer, index});
}

Id Generator::offset(Id base, Index delta) {
    if (!delta) return base;
    return op(Op::ADD, ir::Type::pointer, {base, constant(delta, t.natural)});
}

Id Generator::load(Id pointer, Ty type) {
    return f.emit(block, {ir::Kind::load, wordType(type), 0, {pointer}});
}

void Generator::store(Id pointer, Id value) {
    f.emit(block, {ir::Kind::store, ir::Type::unit, 0, {pointer, value}});
}

Id Generator::temporary(Ty type, const Token& at) {
    Index start = f.locals;
    Index count = unit.cells(type, at.location);
    if (Word(start) + count > 1'000'000) fail(at, "local storage exceeds VM address space");
    f.locals += count;
    if (!type->object()) f.scalars.push_back(start);
    return address(start);
}

// Pointers, member pointers and aggregates may need relocations. Only
// scalar values whose full representation is independent of linking can
// be substituted here.
bool Generator::constantPlace(const Variable& variable, Ty type, Id id, Global* global) {
    if (!variable.flags.constant || (!type->numeric() && type->tag != Tag::Enum)) return false;
    auto value = unit.constants.find(variable.name.text);
    if (value == unit.constants.end()) return false;
    auto bits = castConstant(t, variable.name, value->second, type).bits;
    constantPlaces.emplace(id, ConstantPlace{bits, global});
    return true;
}

void Generator::materializeConstantPlaces() {
    if (constantPlaces.empty()) return;
    // Only a use of the address itself needs storage. This includes
    // reference arguments, a returned address and conditional lvalues
    // forwarded to a successor block. Resolve in source emission order.
    std::vector<bool> used(f.nodes.size());
    for (const auto& node : f.nodes)
        for (auto input : node.inputs)
            used[input] = true;
    for (const auto& bb : f.blocks) {
        if (bb.end.value != none) used[bb.end.value] = true;
        for (auto input : bb.end.yes.arguments)
            used[input] = true;
        for (auto input : bb.end.no.arguments)
            used[input] = true;
    }
    for (auto [id, place] : constantPlaces)
        if (place.global && used[id])
            f.nodes[id] = {ir::Kind::global, ir::Type::pointer, tx.storage(*place.global)};
}

// A bit-field expression carries its enclosing cell until lvalue-to-rvalue
// conversion. Only ?: can require deciding the slice at run time.
Id Generator::readScalar(Value src) {
    if (auto place = constantPlaces.find(src.id); place != constantPlaces.end())
        return constant(place->second.bits, src.type);
    auto value = load(src.id, src.type);
    if (!src.bitField() || src.bits.width == 64) return value;
    auto type = src.type;
    const bool sign = BitField::signedType(type);
    if (src.dynamicShift != none) {
        value = op(Op::SHR, type, {value, src.dynamicShift});
        value = op(Op::SHL, type, {value, src.dynamicExcess});
        return op(sign ? Op::SAR : Op::SHR, type, {value, src.dynamicExcess});
    }
    auto [width, shift] = src.bits;
    if (sign) {
        value = op(Op::SHL, type, {value, constant(64 - width - shift, t.natural)});
        return op(Op::SAR, type, {value, constant(64 - width, t.natural)});
    }
    if (shift) value = op(Op::SHR, type, {value, constant(shift, t.natural)});
    return op(Op::AND, type, {value, constant(src.bits.lowMask(), t.natural)});
}

void Generator::writeScalar(Value dest, Id value) {
    if (!dest.bitField() || dest.bits.width == 64) return store(dest.id, value);
    // Preserve adjacent members even when evaluating the right operand
    // changed this same word.
    auto old = load(dest.id, t.natural);
    if (dest.dynamicShift == none) {
        hasPackedStores = true;
        auto control = adventure::vm::bitField(dest.bits.shift, dest.bits.width);
        return store(dest.id, f.compute(block, Op::BFI, ir::Type::u64, {old, value}, control));
    }
    auto shift = dest.dynamicShift;
    auto mask = op(Op::SHR, t.natural, {constant(~Word{}, t.natural), dest.dynamicExcess});
    mask = op(Op::SHL, t.natural, {mask, shift});
    auto rest = op(Op::AND, t.natural, {old, op(Op::NOT, t.natural, {mask})});
    auto bits = op(Op::SHL, t.natural, {value, shift});
    bits = op(Op::AND, t.natural, {bits, mask});
    store(dest.id, op(Op::OR, t.natural, {rest, bits}));
}

Value Generator::read(Value v, const Token& at) {
    if (v.type->tag == Tag::Array) return {t.pointer(v.type->sub), v.id};
    if (v.type->tag == Tag::Function) return {t.pointer(v.type), v.id};
    if (v.type->tag == Tag::Record) return v;
    if (v.type->tag == Tag::Void) fail(at, "expression does not produce a value");
    return {t.plain(v.type), v.place ? readScalar(v) : v.id, false, false, nullptr, v.nullConstant};
}

Value Generator::comparison(Id mask, bool invert) {
    if (invert) return {t.boolean, op(Op::ADD, t.boolean, {mask, constant(1, t.integer)})};
    return {t.boolean, op(Op::NEG, t.boolean, {mask})};
}

// Do not repeat overload selection after checking explicit and implicit
// conversions. Template lookup may have added the selected definition.
Callable Generator::conversionTarget(Function& fn, const Token& name) {
    tx.synchronize();
    auto& group = tx.overloads(fn.name);
    auto match = std::ranges::find(group, &fn, &Callable::syntax);
    if (match == group.end()) fail(name, "missing conversion declaration");
    return requireSelected(name, *match, fn.owner, fn.flags.access);
}

Value Generator::invokeConversion(Value source, Function& fn, const Token& at, Value destination) {
    auto receiver = adjust(source, *unit.base(source.type, fn.owner), at);
    auto name = at;
    name.text = fn.name.text;
    return invokeSelected(conversionTarget(fn, name), name, {{t.pointer(receiver.type), receiver.id}},
                          destination, true);
}

Value Generator::scalarConversion(Value value, Ty to, const Token& at, bool allowExplicit) {
    auto fn = conversionOperator(unit, {value.type, value.lvalue()}, to, allowExplicit, &at);
    auto result = invokeConversion(value, *fn, at);
    if (value.listSource)
        checkListConversion(unit, value.listSource, result.type, to, {}, staticContext, active);
    return result;
}

Value Generator::asBool(Value value, const Token& at, bool flip) {
    if (value.type->tag == Tag::Record) value = scalarConversion(value, t.boolean, at, true);
    auto x = read(value, at);
    if (x.type == t.boolean && !flip) return x;
    if (x.type == t.real) {
        Id eq = op(Op::FEQ, ir::Type::mask, {x.id, constant(0, t.real)});
        return comparison(eq, !flip);
    }
    if (!x.type->integral() && !x.type->pointer() && !x.type->memberPointer() && x.type != t.null)
        fail(at, "cannot use '" + describe(x.type) + "' as a condition");
    return comparison(op(flip ? Op::EQ : Op::NE, ir::Type::mask, {x.id, constant(0, t.integer)}));
}

// These casts change a type without invoking a conversion operator, a
// constructor or a base adjustment. Reference casts keep the original slot.
Value Generator::retype(Value value, Ty to, const Token& at) {
    const bool cv = at.text == "const_cast";
    if (to->reference()) {
        if (value.bitField()) fail(at, "cannot form reference cast to a bit-field");
        const bool materialize = cv && to->tag == Tag::RReference && value.type->object();
        if ((!value.place && !materialize) || (to->tag == Tag::Reference && !value.lvalue()))
            fail(at, "reference cast requires a glvalue of the proper category");
        if (cv)
            checkConstCast(t, at, value.type, to);
        else if (!qualification(t, value.type, to->sub).safe ||
                 (value.type->tag == Tag::Function) != (to->sub->tag == Tag::Function))
            fail(at, "invalid reinterpret_cast of reference");
        subobject(value, value.id);
        return {to->sub, value.id, true, to->yieldsXvalue()};
    }
    to = t.plain(to);
    auto x = read(value, at);
    if (cv) {
        checkConstCast(t, at, x.type, to);
        return {to, x.id};
    }
    if (to->pointer() && x.type->pointer()) {
        if (!qualification(t, x.type->sub, to->sub).safe) fail(at, "reinterpret_cast discards const");
        return {to, x.id};
    }
    if (to->memberPointer() && x.type->memberPointer() && to->memberFunction() == x.type->memberFunction() &&
        qualification(t, x.type->sub, to->sub).safe)
        return {to, x.id};
    if (x.type == to && (to->integral() || to->tag == Tag::Enum)) return x;
    // The script's signed and unsigned integers can both hold a VM address.
    if ((to->pointer() && (x.type->integral() || x.type->tag == Tag::Enum)) ||
        ((to == t.integer || to == t.natural) && (x.type->pointer() || x.type == t.null)))
        return {to, op(Op::MOV, to, {x.id})};
    fail(at, "invalid reinterpret_cast from '" + describe(x.type) + "' to '" + describe(to) + "'");
}

Value Generator::convert(Value value, Ty to, const Token& at, bool explicitCast) {
    if (explicitCast && (at.text == "const_cast" || at.text == "reinterpret_cast"))
        return retype(value, to, at);
    const bool named = explicitCast && at.text == "static_cast";
    const bool permissive = explicitCast && !named && at.text != "{";
    // A C-style or single-argument functional cast can perform the
    // effect of const_cast while retaining the source slot.
    if (permissive && to->reference() && value.place && readOnly(value.type) && !readOnly(to->sub) &&
        t.plain(value.type) == t.plain(to->sub)) {
        auto cv = at;
        cv.text = "const_cast";
        return retype(value, to, cv);
    }
    if (to->reference() && explicitCast && value.place && value.type->tag == Tag::Record &&
        to->sub->tag == Tag::Record && t.plain(value.type) != t.plain(to->sub)) {
        if (auto base = unit.base(to->sub, value.type)) {
            if (base->offset == none) fail(at, "ambiguous base class");
            if (named &&
                !unit.accessibleBase(to->sub, *base, active, inDefaultMember ? self.type : staticContext))
                fail(at, "inaccessible base class");
            if (!permissive && readOnly(value.type) && !readOnly(to->sub))
                fail(at, "reference discards const");
            if (to->tag == Tag::Reference && !value.lvalue())
                fail(at, "base to derived lvalue reference cast requires an lvalue");
            auto ptr = base->offset
                           ? op(Op::SUB, ir::Type::pointer, {value.id, constant(base->offset, t.natural)})
                           : value.id;
            subobject(value, ptr);
            return {to->sub, ptr, true, to->tag == Tag::RReference};
        }
    }
    if (to->reference()) {
        if (to->sub->tag == Tag::Record && !unit.base(value.type, to->sub))
            value = convertObject(value, to, at, none, explicitCast);
        else if (value.type->tag == Tag::Record && !to->sub->object())
            value = scalarConversion(value, to, at, explicitCast);
        bool expiring = to->yieldsXvalue();
        if (explicitCast && value.place && expiring) value.expiring = true;
        return {to->sub, bind(value, to, at), true, expiring};
    }
    to = t.plain(to);
    if (to == t.unit && explicitCast) return {t.unit, none};
    if (to->tag == Tag::Record && !unit.base(value.type, to))
        return convertObject(value, to, at, none, explicitCast);
    Value x = read(value, at);
    if (x.type == to || (to->tag == Tag::Record && t.plain(x.type) == to)) return x;
    if (auto b = unit.base(x.type, to)) return adjust(x, *b, at);
    if (x.type->tag == Tag::Record && !to->object()) {
        if (unit.record(x.type).lambda && to->pointer() && to->sub->tag == Tag::Function)
            return closurePointer(x, to, at);
        // Only the conversion function is user-defined. Its result can
        // still require a standard conversion (e.g. int to double).
        return convert(scalarConversion(x, to, at, explicitCast), to, at);
    }
    if (explicitCast && x.type->tag == Tag::Enum) x.type = x.type->sub;
    if (explicitCast && to->tag == Tag::Enum && x.type->integral()) {
        auto bits = convert(x, to->sub, at);
        return {to, bits.id};
    }
    if (to == t.boolean) return asBool(x, at);
    if (x.type->numeric() && to->numeric() && to->tag != Tag::Enum) {
        Op code = numericCast(x.type, to);
        if (code == Op::MOV && wordType(x.type) == wordType(to)) return {to, x.id};
        return {to, op(code, to, {x.id})};
    }
    if (to->memberPointer()) return convertMember(x, to, at, explicitCast);
    if (to->pointer()) {
        if (x.type == t.null) return {to, x.id};
        if (x.type->pointer()) {
            auto cv = qualification(t, x.type->sub, to->sub);
            if (!permissive && !cv.safe)
                fail(at, "cannot convert pointer with incompatible const qualification");
            if (cv.similar || (x.type->dataPointer() && t.plain(to->sub) == t.unit) ||
                (explicitCast && t.plain(x.type->sub) == t.unit && to->dataPointer()))
                return {to, x.id};
            if (auto b = unit.base(x.type->sub, to->sub)) {
                if (b->offset == none) fail(at, "ambiguous base class");
                if (!unit.accessibleBase(x.type->sub, *b, active,
                                         inDefaultMember ? self.type : staticContext))
                    fail(at, "inaccessible base class");
                return {to, adjustPointer(x.id, b->offset)};
            }
            if (explicitCast) {
                if (auto b = unit.base(to->sub, x.type->sub)) {
                    if (b->offset == none) fail(at, "ambiguous base class");
                    if (named && !unit.accessibleBase(to->sub, *b, active,
                                                      inDefaultMember ? self.type : staticContext))
                        fail(at, "inaccessible base class");
                    return {to, adjustPointer(x.id, Word(0) - b->offset)};
                }
            }
            if (permissive) return {to, x.id};
        }
        if (x.type->integral() && (permissive || x.nullConstant)) return {to, op(Op::MOV, to, {x.id})};
    }
    if (permissive && x.type->pointer() && to->integral()) return {to, op(Op::MOV, to, {x.id})};
    fail(at, "cannot convert '" + describe(x.type) + "' to '" + describe(to) + "'");
}

Id Generator::bind(Value value, Ty ref, const Token& at) {
    Ty target = ref->sub;
    if (target->tag == Tag::Function) {
        if (value.type != target || !value.lvalue()) fail(at, "expected matching function for reference");
        return value.id;
    }
    if (value.type->tag == Tag::Record && !target->object()) value = scalarConversion(value, ref, at);
    if (auto b = unit.base(value.type, target)) value = adjust(value, *b, at);
    if (ref->tag == Tag::RReference && value.lvalue() && referenceRelated(unit, value.type, target))
        fail(at, "cannot bind rvalue reference to lvalue");
    if (value.bitField()) {
        if (!readOnly(target) && ref->tag == Tag::Reference)
            fail(at, "cannot bind non-const reference to a bit-field");
        // A const reference binds a snapshot, never the shared cell.
        value = read(value, at);
    }
    if (value.place && sameReferenceSlot(t, value.type, target)) {
        if (readOnly(value.type) && !readOnly(target)) fail(at, "reference discards const");
        if (ref->tag == Tag::Reference && value.expiring && !readOnly(target))
            fail(at, "cannot bind non-const lvalue reference to xvalue");
        return value.id;
    }
    if (!readOnly(target) && ref->tag != Tag::RReference)
        fail(at, "expected modifiable lvalue for reference");
    Value converted = convert(value, target, at);
    if (target->object()) return converted.id;
    Id slot = temporary(target, at);
    store(slot, converted.id);
    // A cast to const T& can turn this materialized value into a glvalue
    // before a static reference or a reference member binds to it.
    enclosingTemporary[slot] = {target, slot};
    return slot;
}

std::optional<Value> Generator::lookupGlobal(const Token& token) {
    const auto& name = token.text;
    if (auto found = unit.staticMembers.find(name); found != unit.staticMembers.end()) {
        const auto& member = found->second;
        if (!accessible(member.owner, member.access))
            fail(token, "inaccessible static data member '" + name + "'");
        if (!member.defined && !unevaluated && !tx.globals.contains(name)) {
            // A class declaration is sufficient for use in another TU.
            // Supply storage only when the name is evaluated.
            Flags imported{};
            imported.external = true;
            imported.staticInit = member.staticInit;
            unit.globals.emplace_back(token, member.type, nullptr, imported);
        }
        if (unevaluated && !member.defined) {
            auto type = member.type->reference() ? member.type->sub : member.type;
            return Value{type, constant(0, t.pointer(type)), true, false, member.type};
        }
    }
    // A trailing return type can mention an earlier global while function
    // signatures are still being registered. Resolve only that declaration.
    if (!tx.globals.contains(name) && !tx.globalBindings.contains(name) &&
        tx.allocated < unit.globals.size()) {
        for (auto& var : unit.globals) {
            if (var.name.text != name &&
                std::ranges::find(var.bindings, name, &Token::text) == var.bindings.end())
                continue;
            tx.allocate(var);
            break;
        }
    }
    if (auto it = tx.globalBindings.find(name); it != tx.globalBindings.end()) {
        const auto& binding = it->second;
        if (binding.saved != none) {
            auto element = binding.path.get.element;
            auto type = element->reference() ? element->sub : element;
            return Value{type, load(address(binding.saved, true), t.pointer(type)), true, false, element};
        }
        return projectBinding(binding.path, *lookupGlobal(binding.owner->name));
    }
    if (auto it = tx.globals.find(name); it != tx.globals.end()) {
        auto& g = it->second;
        if (g.syntax) unit.deprecated(token, g.syntax->flags.attributes);
        // The global initializer recognizes and relocates addresses as
        // each declaration completes. It must see their final identity.
        if (active && !unevaluated && g.syntax && g.syntax->flags.constant) {
            // Keep a distinct SSA identity for every possible use of the
            // address. A pure value read never acquires a VM global cell.
            auto id = Id(f.nodes.size());
            if (constantPlace(*g.syntax, g.type, id, &g))
                return Value{g.type, constant(0, t.pointer(g.type)), true};
        }
        Id a = address(unevaluated ? g.address : tx.storage(g), true);
        if (g.type->reference()) return Value{g.type->sub, load(a, g.type), true, false, g.type};
        return Value{g.type, a, true};
    }
    return {};
}

Value Generator::lookup(const Token& token, std::size_t through) {
    const auto& name = token.text;
    if (!inDefaultMember)
        for (auto i = scopes.rbegin(); i != scopes.rend(); ++i) {
            auto it = i->find(name);
            if (it != i->end()) {
                useLocal(it->second, token);
                return it->second;
            }
        }
    if (auto binding = lexicalBinding(name)) {
        auto [type, declared, storage] = *binding;
        if (storage == none) {
            if (!unevaluated) fail(token, "'" + name + "' was not captured");
            return {type, constant(0, t.pointer(type)), name != "this", false, declared};
        }
        auto addr = address(storage, true);
        if (declared && declared->reference()) addr = load(addr, declared);
        return {type, addr, true, false, declared, false, storage};
    }
    if (name == "this" && self.type) {
        auto object = captureThis(token);
        if (!object.type) fail(token, "this was not captured");
        return {t.pointer(object.type), object.id};
    }
    if (self.type) {
        if (auto member = field(self, token)) return *member;
        if (unit.record(self.type).lambda) {
            auto parent = captureThis(token);
            if (parent.type)
                if (auto member = field(parent, token)) return *member;
        }
    }
    if (active && active->owner &&
        (tx.globals.contains(active->owner->name + "::" + name) ||
         unit.staticMembers.contains(active->owner->name + "::" + name))) {
        Token qualified = token;
        qualified.text = active->owner->name + "::" + name;
        return lookup(qualified);
    }
    return lookupNamespace(token, through);
}

Value Generator::lookupNamespace(const Token& token, std::size_t through) {
    const auto& name = token.text;
    if (auto global = lookupGlobal(token)) return *global;
    if (unevaluated) {
        auto context = inDefaultMember ? self.type : staticContext;
        if (auto found = unit.qualifiedField(token, active, context)) {
            auto declared = found->field->var.type;
            auto type = declared->reference() ? declared->sub : declared;
            Value result{type, constant(0, t.pointer(type)), true, false, declared};
            result.bits = found->field->var.bits;
            return result;
        }
    }
    if (auto it = unit.constants.find(name); it != unit.constants.end()) {
        unit.checkEnumerator(token, through);
        auto [type, bits] = it->second;
        return {type, constant(bits, type)};
    }
    // Reach this point only after checking locals and implicit members,
    // which can hide a same-named template in an enclosing namespace.
    if (unit.functionTemplates.contains(name))
        fail(token, "function template address requires a target type or explicit arguments");
    if (auto it = tx.functions.find(name); it != tx.functions.end()) {
        if (it->second.size() != 1) fail(token, "address of overloaded function requires a target type");
        if (it->second.front().syntax->method())
            fail(token, "expected '&Class::member' for a non-static method");
        auto decl = it->second.front();
        unit.deprecated(token, decl.syntax->flags.attributes);
        if (decl.syntax->owner && !accessible(decl.syntax->owner, decl.syntax->flags.access))
            fail(token, "inaccessible static function");
        if (decl.syntax->flags.deleted) fail(token, "address of deleted function");
        if (unevaluated && !decl.syntax->type->sub->undeduced())
            return {decl.syntax->type, constant(0, t.pointer(decl.syntax->type)), true};
        decl = tx.require(decl);
        if (decl.system || decl.id == none)
            fail(token, "cannot take address of external function '" + name + "'");
        if (decl.syntax->type->sub->undeduced()) tx.define(decl);
        return {decl.syntax->type, f.emit(block, {ir::Kind::function, ir::Type::pointer, decl.id}), true};
    }
    fail(token, "undeclared identifier '" + name + "'");
}

void Generator::define(const Token& name, Value value) {
    if (!name.text.empty() && !scopes.back().emplace(name.text, value).second)
        fail(name, "redeclaration of '" + name.text + "'");
}

void Generator::assign(Value lhs, Value rhs, const Token& at) {
    if (!lhs.lvalue() || lhs.type->readOnly || lhs.type->tag == Tag::Array || lhs.type->tag == Tag::Function)
        fail(at, "expected a modifiable lvalue");
    if (lhs.type->tag == Tag::Record) {
        if (!unit.base(rhs.type, lhs.type)) rhs = convertObject(rhs, lhs.type, at);
        return copy(lhs.id, lhs.type, rhs, at, true);
    }
    writeScalar(lhs, convert(rhs, lhs.type, at).id);
}

void Generator::initialize(Id dest, Ty type, E init, const Token& at, Id lifetimeOwner, BitField bits) {
    if (type->tag == Tag::Record) return construct(dest, type, init, at, false, lifetimeOwner);
    if (type->tag == Tag::Array) return initializeArray(dest, type, init, at, lifetimeOwner);
    if (type->reference()) {
        store(dest, initializeReference(init, type, at, lifetimeOwner));
        return;
    }
    bool direct = init && init->form == Form::list && !init->copyList;
    bool directEnum = direct && init->token.text == "{" && type->tag == Tag::Enum &&
                      unit.fixedEnums.contains(t.plain(type));
    while (init && init->form == Form::list) {
        if (init->args.size() > 1) fail(at, "too many scalar initializers");
        init = init->args.empty() ? nullptr : init->args[0];
    }
    Value target{type, dest, true};
    target.bits = bits;
    if (!init) return writeScalar(target, constant(0, type));
    auto value = contextual(init, type);
    writeScalar(target,
                convert(value, type, at, directEnum || (direct && value.type->tag == Tag::Record)).id);
}

Ty Generator::storageType(const Variable& var, Ty pattern) {
    Ty type = resolveType(pattern, var.name);
    if (!type->undeduced()) return type;
    if (!var.init) fail(var.name, "auto requires an initializer");
    if (!var.bindings.empty() && type->tag == Tag::Auto) {
        auto source = inspect(var.init).type;
        if (source->tag == Tag::Array) return type->readOnly ? t.qualified(source) : source;
    }
    auto result =
        type->tag == Tag::Auto && var.init->form == Form::list && (var.init->copyList || type->name.empty())
            ? t.qualified(deduceList(var.init), type->readOnly)
            : deduce(type, var.init, inspect(var.init), var.name);
    if (var.flags.placeholder) typeContext().checkPlaceholder(var.flags, type, result);
    return result;
}

// A goto may bypass a declaration without bypassing the storage itself.
// Move just its freshly emitted address to the entry block, so it dominates
// uses after the label. Initializers and guards stay at the declaration.
void Generator::allowSkippedDeclaration(Id id) {
    if (!block || jumpCleanup.empty()) return;
    auto& code = f.blocks[block].code;
    if (code.empty() || code.back() != id)
        throw std::logic_error("expected a newly emitted declaration address");
    f.blocks.front().code.push_back(id);
    code.pop_back();
}

// constinit checks the complete object at translation time. The resulting
// cells are writable unless the declared type itself is const. They precede
// dynamic initialization in every instance, including block-scope statics.
void Generator::initializeStaticImage(Index start, const Variable& var, Ty type) {
    auto resolved = var;
    resolved.type = type;
    auto image = var.flags.constant ? unit.constantObjects.at(var.name.text)
                                    : evaluateStaticImage(unit, std::move(resolved), active, staticContext);
    // A constinit list can introduce a hidden constexpr array during
    // evaluation. Register it before resolving the view's pointer.
    if (tx.allocated < unit.globals.size()) tx.synchronize();
    if (image.cells.size() != unit.cells(type, var.name.location))
        fail(var.name, "inconsistent constinit object size");
    auto first = start - 1;
    std::copy(image.cells.begin(), image.cells.end(), module().globals.begin() + first);
    tx.materializePointers(first, image, var.name);
    tx.materializeFunctions(first, type, var.name, &image.members);
}

void Generator::staticLocal(const Variable& var, Ty type) {
    type = storageType(var, type);
    auto& globals = module().globals;
    const auto n = unit.cells(type, var.name.location);
    if (Word(n) + globals.size() + 1 > 1'000'000) fail(var.name, "excessive static storage");
    const auto start = Index(globals.size() + 1);
    globals.resize(globals.size() + n);
    if (active) tx.localStorage[active].push_back({start, n});
    auto target = address(start, true);
    if (!type->reference()) allowSkippedDeclaration(target);
    if (!type->reference()) define(var.name, {type, target, true, false, nullptr, false, start});
    if (!unevaluated && constantPlace(var, type, target)) {
        globals[start - 1] = constantPlaces.at(target).bits;
        return;
    }
    // A static constexpr aggregate can itself own backing arrays. Use the
    // stored image so views and pointers retain the same object identity.
    if (var.flags.staticInit ||
        (var.flags.constant && !type->reference() && unit.constantObjects.contains(var.name.text))) {
        initializeStaticImage(start, var, type);
        if (type->reference())
            define(var.name, {type->sub, load(target, type), true, false, type, false, start});
        return;
    }
    if (staticArray(start, type, var.init, var.name)) return;
    if (!var.init && !type->object()) {
        if (type->reference() || type->readOnly) fail(var.name, "object requires an initializer");
        return;
    }
    if (var.init && var.init->form == Form::literal && !type->object() && !type->reference() &&
        var.init->token.kind != TokenKind::string && type->numeric()) {
        globals[start - 1] = castConstant(t, var.name, literal(t, var.init->token), type).bits;
        return;
    }

    // A failed or recursive initialization stays poisoned for this instance.
    // The host can discard it; destructors are only run on normal scope exits.
    globals.push_back(0);
    if (active) ++tx.localStorage[active].back().cells;
    Id guard = address(start + n, true), state = load(guard, t.integer);
    Id pending = f.addBlock(), first = f.addBlock(), poisoned = f.addBlock(), ready = f.addBlock();
    f.branch(block, op(Op::EQ, ir::Type::mask, {state, constant(2, t.integer)}), {ready}, {pending});
    block = pending;
    f.branch(block, state, {poisoned}, {first});
    block = poisoned;
    f.blocks[block].end = {ir::End::trap, constant(1, t.integer)};
    block = first;
    store(guard, constant(1, t.integer));
    if (type->reference())
        store(target, staticReference(var.init, type, var.name));
    else
        initialize(target, type, var.init, var.name);
    endExpression();
    store(guard, constant(2, t.integer));
    go(ready);
    block = ready;
    if (type->reference()) define(var.name, {type->sub, load(target, type), true, false, type, false, start});
}

void Generator::local(const Variable& var) {
    if (var.flags.constant && unit.pendingConstants.contains(var.name.text)) {
        auto resolved = var;
        completeConstant(resolved);
        return local(resolved);
    }
    if (!var.bindings.empty()) return decompose(var);
    if (var.flags.external) fail(var.name, "unsupported local storage class");
    Ty type =
        resolveType(arrayBound(unit, var, nullptr, [&](E e) { return inspect(e).argumentType(); }), var.name);
    if (type->tag == Tag::Void || type->tag == Tag::Function) fail(var.name, "invalid object type");
    // For auto x(y) and auto x{y}, use y to deduce the destination type
    // but preserve the original initializer for direct construction.
    if (type->tag == Tag::Auto && var.init && var.init->form == Form::list &&
        (var.init->copyList || type->name.empty()))
        type = storageType(var, type);
    if (var.flags.internal) return staticLocal(var, type);
    if (type->undeduced()) {
        if (!var.init) fail(var.name, "auto requires an initializer");
        auto value = eval(var.init);
        type = deduce(type, var.init, value, var.name);
        if (var.flags.placeholder) typeContext().checkPlaceholder(var.flags, var.type, type);
        if (type->reference()) {
            Value bound{type->sub, bind(value, type, var.name), true, false, type};
            define(var.name, bound);
            extend(bound, var.name);
            return;
        }
        if (type->tag == Tag::Record && !value.place) {
            define(var.name, {type, value.id, true});
            extend(value, var.name);
            return;
        }
        auto slot = temporary(type, var.name);
        define(var.name, {type, slot, true});
        if (type->object())
            copy(slot, type, value, var.name);
        else
            store(slot, convert(value, type, var.name).id);
        remember({type, slot}, var.name);
        return;
    }
    if (type->reference()) {
        if (!var.init) fail(var.name, "reference requires an initializer");
        auto value = argument(var.init, type);
        Value bound{type->sub, bind(value, type, var.name), true, false, type};
        define(var.name, bound);
        extend(bound, var.name);
        return;
    }
    auto slot = temporary(type, var.name);
    if (!var.init && type->tag != Tag::Record) allowSkippedDeclaration(slot);
    define(var.name, {type, slot, true});
    if (var.init || type->object())
        initialize(slot, type, var.init, var.name);
    else if (type->readOnly)
        fail(var.name, "const object requires an initializer");
    if (ownedTemporaries.contains(slot)) extend({type, slot}, var.name);
    remember({type, slot}, var.name);
}

void Translation::allocate(Variable& v) {
    if (!pending.insert(&v).second) fail(v.name, "recursive global type deduction");
    const bool declaredExtern = v.flags.external;
    // An extern with an initializer defines storage, even for a const object.
    if (v.init) v.flags.external = false;
    if (v.flags.external && (v.flags.constant || v.type->undeduced()))
        fail(v.name, "external data import needs an explicit type and no initializer");
    Generator probe(*this, "$global", unit.types.unit);
    if (v.flags.constant && unit.pendingConstants.contains(v.name.text)) probe.completeConstant(v);
    v.type = probe.storageType(v, v.flags.external ? v.type : arrayBound(unit, v, nullptr, [&](E e) {
                                   return probe.inspect(e).argumentType();
                               }));
    auto [it, added] = globals.emplace(v.name.text, Global{v.type, none, &v});
    auto& data = it->second;
    if (globalBindings.contains(v.name.text) || functions.contains(v.name.text) ||
        (!added && !v.flags.external && !data.syntax->flags.external))
        fail(v.name, "redefinition of '" + v.name.text + "'");
    if (!added) {
        // An extern declaration in a shared header may name a definition
        // from this same translation unit. Keep its initializer at the
        // definition site, and retain the most complete array declaration.
        if (!v.flags.external && data.requiresStaticInit && !v.flags.staticInit)
            fail(v.name, "definition of constinit variable requires constinit");
        const auto old = data.type;
        const bool array = old->tag == Tag::Array && v.type->tag == Tag::Array && old->sub == v.type->sub;
        if (v.flags.internal || (old != v.type && !(array && (!old->count || !v.type->count))))
            fail(v.name, "conflicting declaration of '" + v.name.text + "'");
        if (!v.flags.external || (array && !old->count && v.type->count)) {
            data.type = v.type;
            data.syntax = &v;
        }
    }
    data.declaredExtern |= declaredExtern;
    data.requiresStaticInit |= v.flags.staticInit;
    if (!v.flags.external && !v.flags.constant) storage(data);
    if (!v.bindings.empty()) {
        auto object = *probe.lookupGlobal(v.name);
        auto paths = probe.bindingPaths(v, object.type, v.type->tag == Tag::Reference);
        for (std::size_t i = 0; i < paths.size(); ++i) {
            auto& name = v.bindings[i];
            auto& path = paths[i];
            auto [entry, unique] = globalBindings.emplace(name.text, GlobalBinding{&v, path});
            if (!unique || globals.contains(name.text) || functions.contains(name.text))
                fail(name, "redefinition of '" + name.text + "'");
            if (path.get.function) {
                auto& cells = result.module.globals;
                if (cells.size() >= 1'000'000) fail(name, "excessive static storage");
                cells.push_back(0);
                entry->second.saved = Index(cells.size());
                globalRanges.emplace_back(entry->second.saved, 1);
            } else
                probe.projectBinding(path, object); // Check access even when never referenced.
        }
    }
    pending.erase(&v);
}

Translation::StoredLiteral Translation::literalAddress(E expression) {
    if (auto found = literalAddresses.find(expression); found != literalAddresses.end()) return found->second;
    auto text = decodeLiteral(expression->token);
    auto& data = result.module.globals;
    if (data.size() + text.size() + 1 > 1'000'000) fail(expression->token, "excessive static storage");
    auto start = Index(data.size() + 1);
    data.insert(data.end(), text.begin(), text.end());
    data.push_back(0);
    StoredLiteral literal{start, Index(text.size() + 1)};
    globalRanges.emplace_back(start, literal.length);
    literalAddresses.emplace(expression, literal);
    return literal;
}

void Translation::materializePointers(Index first, const ConstantObject& image, const Token& at) {
    if (image.pointers.empty()) return;
    // Materialize a chain of tables iteratively. A target allocated by
    // storage() below may itself enqueue another image.
    constantWork.emplace_back(first, &image);
    if (constantWork.size() != 1) return;
    for (std::size_t i = 0; i < constantWork.size(); ++i) {
        auto [start, table] = constantWork[i];
        for (auto& ptr : table->pointers) {
            Index base;
            if (ptr.literal) {
                base = literalAddress(ptr.literal).address;
            } else {
                auto it = globals.find(*ptr.name);
                if (it == globals.end()) fail(at, "missing constexpr pointer target '" + *ptr.name + "'");
                base = storage(it->second);
            }
            auto& r = ptr.range;
            auto stride = unit.cells(r.elements ? r.type->sub : r.type, at.location);
            auto slot = start + ptr.slot;
            // Materializing a target can grow globals. Never hold a reference
            // into the image across the recursive storage() call.
            result.module.globals[slot] = Word(base) + r.offset + Word(stride) * r.index;
            bool end = r.index == (r.elements ? r.type->count : 1);
            (end ? pastEndCells : dataCells).push_back(slot);
        }
    }
    constantWork.clear();
}

// Compile-time constants have a type and identity from their declaration,
// but consume VM cells only on the first runtime use. This also works for
// specializations instantiated after global initialization has been emitted.
Index Translation::storage(Global& global) {
    if (global.address != none) return global.address;
    const auto& v = *global.syntax;
    // Only the base of an extern array of unknown bound can be relocated.
    // Keep one element as the placeholder, including its complete stride.
    const bool unbounded = v.flags.external && v.type->tag == Tag::Array && !v.type->count;
    Index n = unit.cells(unbounded ? v.type->sub : v.type, v.name.location);
    auto& data = result.module.globals;
    if (n > 1'000'000 || data.size() + n > 1'000'000) fail(v.name, "excessive static storage");
    global.address = Index(data.size() + 1);
    globalRanges.emplace_back(global.address, n);
    if (!v.flags.constant)
        data.resize(data.size() + n);
    else if (auto entry = unit.constantObjects.find(v.name.text); entry != unit.constantObjects.end()) {
        const auto& cells = entry->second.cells;
        if (cells.size() != n) fail(v.name, "inconsistent constant object size");
        data.insert(data.end(), cells.begin(), cells.end());
        materializePointers(global.address - 1, entry->second, v.name);
        materializeFunctions(global.address - 1, v.type, v.name, &entry->second.members);
    } else if (auto value = unit.constants.find(v.name.text); value != unit.constants.end()) {
        data.push_back(castConstant(unit.types, v.name, value->second, v.type).bits);
        materializeFunctions(global.address - 1, v.type, v.name);
    } else
        fail(v.name, "missing constant initializer");
    return global.address;
}

Index Translation::typeInfoAddress(Ty subject, const Token& at) {
    auto& descriptor = unit.descriptor(subject, at);
    if (!globals.contains(descriptor.name.text)) allocate(descriptor);
    return storage(globals.at(descriptor.name.text));
}

void Translation::allocate() {
    while (allocated < unit.globals.size()) {
        auto& v = unit.globals[allocated++];
        auto found = globals.find(v.name.text);
        if (found == globals.end() || found->second.syntax != &v) allocate(v);
    }
}
} // namespace advcc::cpp
