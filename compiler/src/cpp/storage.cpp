#include "array_init.hpp"
#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

E Parser::allocation() {
    auto token = expect("new");
    E placement = nullptr;
    if (at("(") && !startsType(1)) {
        take();
        placement = expr(2);
        expect(")");
    }
    Ty type;
    if (eat("(")) {
        type = typeId();
        expect(")");
    } else {
        type = specifier();
        while (eat("*"))
            type = types.qualified(types.pointer(type), eat("const"));
    }
    unit.requireDefinition(type, token);
    E length = nullptr;
    bool array = eat("[");
    if (array) {
        if (!at("]")) length = expr();
        expect("]");
        std::vector<Index> bounds;
        while (eat("[")) {
            auto n = evaluateConstant(unit, expr(2), enclosingClass());
            if (!n.type->integral() || !n.bits || n.bits >= none) fail(token, "invalid inner array bound");
            if (bounds.size() == 128) fail(token, "too many array dimensions");
            bounds.push_back(Index(n.bits));
            expect("]");
        }
        for (auto i = bounds.rbegin(); i != bounds.rend(); ++i)
            type = types.array(type, *i);
    }
    // new Row for using Row = int[3] is an array allocation too.
    // Normalize it before computing the cookie and the result pointer.
    if (!array && type->tag == Tag::Array) {
        array = true;
        if (type->count) {
            auto count = token;
            count.kind = TokenKind::number;
            count.text = std::to_string(type->count);
            length = unit.make(Form::literal, count);
        }
        type = type->sub;
    }
    E init = at("{") || at("(") ? initializer() : nullptr;
    if (array && !length) {
        if (!init || init->args.empty()) fail(token, "missing new array bound");
        auto count = token;
        count.kind = TokenKind::number;
        count.text = std::to_string(arrayElements(unit, type, init));
        length = unit.make(Form::literal, count);
    }
    if (type->undeduced() && (array || !init || init->args.size() != 1 || type->tag != Tag::Auto))
        fail(token, "new auto requires a single initializer");
    return unit.make(Form::allocation, token, {placement, length, init}, type);
}

Value Generator::heapCall(const Token& at, const char* function, Value argument) {
    auto name = at;
    name.text = function;
    Ty expected = name.text.starts_with("operator new") ? t.pointer(t.unit) : t.unit;
    if (unevaluated) return {expected, expected == t.unit ? none : constant(0, expected)};
    auto result = direct(name, {argument});
    if (result.type != expected || result.place) fail(at, "invalid allocator signature");
    return result;
}

// No exceptions or implicit retry in this dialect. Avoid wraparound and
// fail before touching any elements if allocation cannot be satisfied.
void Generator::requireOrTrap(Id condition, Word code) {
    auto ok = f.addBlock(), failed = f.addBlock();
    f.branch(block, condition, {ok}, {failed});
    block = failed;
    f.blocks[block].end = {ir::End::trap, constant(code, t.integer)};
    block = ok;
}

Value Generator::allocate(E e) {
    auto& at = e->token;
    E placement = e->args[0], length = e->args[1], init = e->args[2];
    Ty type = e->type;
    if (type->undeduced()) {
        auto expr = init->args.front();
        type = deduce(type, expr, inspect(expr), at);
    }
    if (type->reference() || type->tag == Tag::Function || type->tag == Tag::Void)
        fail(at, "invalid allocated type");
    auto stride = unit.cells(type, at.location);
    if (!init && readOnly(type) &&
        !canDefaultInitialize(unit, at, type, inDefaultMember ? self.type : staticContext, !length))
        fail(at, "const object requires an initializer");
    auto size = constant(stride, t.natural);
    auto shape = [&](E e) { return inspect(e).argumentType(); };
    auto provided = length ? arrayElements(unit, type, init, shape) : 0;
    Id count = none;
    bool allExplicit = false;
    if (length) {
        auto n = rvalue(length);
        if (!n.type->integral()) fail(at, "new array bound must be integral");
        count = convert(n, t.natural, at).id;
        requireOrTrap(op(Op::ULE, ir::Type::mask, {count, constant((none - 1) / stride, t.natural)}));
        if (provided) {
            requireOrTrap(op(Op::ULE, ir::Type::mask, {constant(provided, t.natural), count}));
            std::optional<Word> bound;
            try {
                bound = evaluateConstant(unit, length).bits;
            } catch (const Error&) {
                // A variable count needs the implicit trailing initializer.
            }
            if (bound && *bound < provided) fail(at, "too many initializers for new array");
            allExplicit = bound == provided;
        }
        size = op(Op::MUL, t.natural, {size, count});
        if (!placement) size = op(Op::ADD, t.natural, {size, constant(1, t.natural)});
    }
    Id start;
    if (placement) {
        auto pointer = rvalue(placement);
        if (!pointer.type->pointer() || pointer.type->sub->readOnly ||
            pointer.type->sub->tag == Tag::Function)
            fail(at, "placement new requires a writable data pointer");
        start = pointer.id;
    } else {
        start = heapCall(at, length ? "operator new[]" : "operator new", {t.natural, size}).id;
    }
    requireOrTrap(start);
    if (!length) {
        initialize(start, type, init, at);
    } else {
        if (!placement) {
            // Only allocating new[] has a count cell. Placement construction
            // uses exactly the storage provided by the caller.
            store(start, count);
            start = offset(start, 1);
        }
        if (characterInitializer(type, init)) {
            initialize(start, t.array(type, Index(provided)), init, at);
        } else {
            ArrayCursor cursor{unit, init};
            for (Index i = 0; i < provided; ++i)
                initialize(offset(start, i * stride), type, cursor.take(type, shape), at);
        }
        if (!allExplicit) {
            auto rest = provided ? op(Op::SUB, t.natural, {count, constant(provided, t.natural)}) : count;
            auto base = offset(start, Index(provided * stride));
            arrayLoop(rest, false, [&](Id i) { initialize(element(base, i, stride), type, nullptr, at); });
        }
    }
    return {t.pointer(type), start};
}

Id Generator::dynamicTarget(const Function& fun, Value& receiver) {
    auto table = load(receiver.id, t.pointer(t.unit));
    auto entry = offset(table, 2 * fun.virtualSlot);
    auto function = load(entry, t.pointer(fun.type));
    auto delta = load(offset(entry, 1), t.integer);
    receiver.id = op(Op::ADD, ir::Type::pointer, {receiver.id, delta});
    return function;
}

Id Generator::destroyDynamic(Value object, const Token& at) {
    if (object.type->tag == Tag::Record) {
        for (auto fn : unit.record(object.type).virtuals) {
            if (fn->special != Special::destructor) continue;
            if (!accessible(fn->owner, fn->flags.access)) fail(at, "inaccessible destructor");
            Value receiver{t.pointer(fn->owner), object.id};
            auto target = dynamicTarget(*fn, receiver);
            invoke(at, fn->type, ir::Kind::callIndirect, target, {receiver});
            return receiver.id;
        }
    }
    destroy(object, at);
    return object.id;
}

Value Generator::release(E e) {
    const auto& at = e->token;
    auto p = rvalue(e->args.front());
    if (!p.type->pointer() || t.plain(p.type->sub) == t.unit || p.type->sub->tag == Tag::Function)
        fail(at, "delete requires a pointer to a complete object");
    auto type = t.plain(p.type->sub);
    auto stride = unit.cells(type, at.location);
    auto run = f.addBlock(), done = f.addBlock();
    f.branch(block, p.id, {run}, {done});
    block = run;
    Id storage;
    if (e->form == Form::deleteArray) {
        storage = op(Op::SUB, ir::Type::pointer, {p.id, constant(1, t.natural)});
        if (needsDestruction(type)) {
            auto count = load(storage, t.natural);
            arrayLoop(count, true, [&](Id i) { destroy({type, element(p.id, i, stride)}, at); });
        }
    } else
        storage = destroyDynamic({type, p.id}, at);
    heapCall(at, e->form == Form::deleteArray ? "operator delete[]" : "operator delete",
             {t.pointer(t.unit), storage});
    go(done);
    block = done;
    return {t.unit, none};
}
} // namespace advcc::cpp
