#include "emitter.hpp"

namespace advcc::ts {
// Each arm owns only the temporary roots it creates. Join the complete
// representation, including a layout table or presence tag when present.
Value Emitter::choice(Id test, Ty type, const std::function<Value()>& yes, const std::function<Value()>& no) {
    auto onTrue = f.addBlock(), onFalse = f.addBlock(), join = f.addBlock();
    f.branch(block, test, {onTrue}, {onFalse});
    auto arm = [&](Id start, const auto& evaluate) {
        block = start;
        auto mark = roots;
        auto result = evaluate();
        std::vector<Id> args;
        if (type != &unit) {
            auto value = adapt(result, type);
            args.push_back(value.id);
            if (type->pair()) args.push_back(value.extra);
        }
        release(mark);
        f.jump(block, join, std::move(args));
    };
    arm(onTrue, yes);
    arm(onFalse, no);
    block = join;
    if (type == &unit) return {type, none};
    return {type, f.parameter(block, type->abi), type->pair() ? f.parameter(block, Cell::pointer) : none};
}

// Undefined is zero (also the representation of a fresh optional cell),
// null is all-ones. Neither address can be a valid object. A scalar retains
// all 64 payload bits and has a separate tag, 1 for a present value.
Id Emitter::marker(Value value) {
    if (!value.type->missing) return constant(1, Cell::pointer);
    return value.type->managed() ? value.id : value.extra;
}
Id Emitter::present(Value value) {
    if (value.type->tag == Tag::missing) return constant(0, Cell::mask);
    if (!value.type->missing) return constant(~Word(0), Cell::mask);
    auto tag = marker(value);
    auto notZero = compute(Op::NE, Cell::mask, {tag, constant(0, Cell::pointer)});
    auto notNull = compute(Op::NE, Cell::mask, {tag, constant(~Word(0), Cell::pointer)});
    return compute(Op::AND, Cell::mask, {notZero, notNull});
}

Value Emitter::project(Value value, Ty type, bool checked) {
    if (value.type == type) return value;
    auto nominal = [&](Ty target) {
        return checked && target->tag == Tag::record && target->declaration &&
               target->declaration != definite(value.type)->declaration &&
               std::ranges::find(layouts.classTests, target->declaration) != layouts.classTests.end();
    };
    if (nominal(type)) {
        // The stored representation may be a base pointer, structural
        // pair, or tagged union. Revalidate nominal narrowing if an
        // intervening call could have changed it through an alias.
        guard(instance(value, type->declaration).id, 20);
        auto data =
            definite(value.type)->tag == Tag::sum ? read(offset(value.id, 1), Cell::pointer) : value.id;
        return {type, data};
    }
    if (value.type->tag == Tag::sum) return unpack(value, type, checked);
    if (!value.type->missing) return adapt(value, type);
    auto tag = marker(value);
    if (checked) {
        // A call can mutate a captured variable after a control-flow test.
        // Recheck at the actual projection, including explicit postfix !.
        auto removed = value.type->missing & ~type->missing;
        if (removed & hasUndefined) guard(compute(Op::NE, Cell::mask, {tag, constant(0, Cell::pointer)}), 20);
        if (removed & hasNull)
            guard(compute(Op::NE, Cell::mask, {tag, constant(~Word(0), Cell::pointer)}), 20);
        if (type->tag == Tag::missing) guard(compute(Op::NOT, Cell::mask, {present(value)}), 20);
    }
    if (type->tag == Tag::missing) return {type, tag};
    if (type->tag == Tag::optional && nominal(type->element)) {
        // A nullable nominal projection may observe a new empty value.
        // A present value still needs its actual class checked.
        return choice(
            present(value), type,
            [&] { return project(project(value, definite(value.type), false), type->element); },
            [&] { return Value{&nullishType, tag}; });
    }
    if (definite(value.type)->tag == Tag::sum && definite(type) != definite(value.type)) {
        auto unbox = [&] { return unpack({definite(value.type), value.id}, definite(type), checked); };
        if (!type->missing) return unbox();
        return choice(present(value), type, unbox, [&] { return Value{&nullishType, tag}; });
    }
    return {type, value.id, type->pair() ? value.extra : none};
}

Value Emitter::nullable(Value value, Ty to) {
    if (value.type->tag == Tag::missing) {
        if (to->managed()) return {to, value.id, to->pair() ? constant(0, Cell::pointer) : none};
        return {to, constant(0, to->abi), value.id};
    }
    if (value.type->tag == Tag::optional) {
        if (value.type->element == to->element) return {to, value.id, value.extra};
        return choice(
            present(value), to, [&] { return project(value, value.type->element, false); },
            [&] { return Value{&nullishType, marker(value)}; });
    }
    auto item = adapt(value, to->element);
    return {to, item.id, to->managed() ? item.extra : constant(1, Cell::pointer)};
}

Value Emitter::compareOptional(std::string_view op, Value lhs, Value rhs, Ty operands) {
    bool strict = op.size() == 3;
    auto absent = [&]() -> Value {
        if (strict) return {&boolean, compute(Op::EQ, Cell::mask, {marker(lhs), marker(rhs)})};
        return {&boolean, compute(Op::EQ, Cell::mask, {present(lhs), present(rhs)})};
    };
    Id test;
    if (lhs.type->tag == Tag::missing || rhs.type->tag == Tag::missing)
        test = absent().id;
    else {
        auto bothPresent = compute(Op::AND, Cell::mask, {present(lhs), present(rhs)});
        test = choice(
                   bothPresent, &boolean,
                   [&] {
                       auto a = project(lhs, definite(lhs.type), false);
                       auto b = project(rhs, definite(rhs.type), false);
                       return binary("===", a, b, operands);
                   },
                   absent)
                   .id;
    }
    if (op.front() == '!') test = compute(Op::NOT, Cell::mask, {test});
    return {&boolean, test};
}

Value Emitter::optional(const Expression& e) {
    auto source = expr(e.args[0]);
    auto access = [&] {
        auto old = std::exchange(placeholder, project(source, definite(source.type), false));
        auto result = expr(e.args[2]);
        placeholder = old;
        return result;
    };
    if (!source.type->missing) return access();
    return choice(present(source), e.type, access,
                  [&] { return Value{&undefinedType, constant(0, Cell::pointer)}; });
}

// Keep side effects, traps and allocations exclusively in the selected arm.
// The shared optimizer can turn safe selections into SEL instructions.
Value Emitter::select(const Expression& e) {
    auto left = expr(e.args[0]);
    if (e.form == Form::conditional)
        return choice(truth(left), e.type, [&] { return expr(e.args[1]); }, [&] { return expr(e.args[2]); });
    if (e.token.text == "??") {
        if (left.type->tag == Tag::missing) return expr(e.args[1]);
        return choice(
            present(left), e.type, [&] { return project(left, definite(left.type), false); },
            [&] { return expr(e.args[1]); });
    }
    bool andThen = e.token.text == "&&";
    if (!e.predicate && left.type->tag == Tag::missing) return andThen ? left : expr(e.args[1]);
    if (!e.predicate && andThen && objectCondition(left.type) && !left.type->missing) return expr(e.args[1]);
    auto test = truth(left);
    if (!andThen) test = compute(Op::NOT, Cell::mask, {test});
    return choice(
        test, e.type,
        [&] {
            auto right = expr(e.args[1]);
            return e.predicate ? Value{&boolean, truth(right)} : right;
        },
        [&] {
            if (e.predicate) return Value{&boolean, constant(andThen ? 0 : ~Word(0), Cell::mask)};
            if (andThen && objectCondition(left.type)) return Value{&nullishType, marker(left)};
            return andThen ? left : project(left, definite(left.type), false);
        });
}

Value Emitter::pop(const Expression& e) {
    auto receiver = expr(e.args[0]->args[0]);
    auto length = read(receiver.id, Cell::u64);
    auto nonempty = compute(Op::NE, Cell::mask, {length, constant(0)});
    return choice(
        nonempty, e.type,
        [&] {
            auto element = receiver.type->element;
            auto i = compute(Op::SUB, Cell::u64, {length, constant(1)});
            auto source = resolve({element, none, none, receiver.id, i});
            auto item = load(source);
            // The collector visits capacity, including unused elements.
            write(source.address, constant(0, element->abi));
            if (element->pair()) write(source.extra, constant(0, Cell::pointer));
            write(receiver.id, i);
            return item;
        },
        [&] { return Value{&undefinedType, constant(0, Cell::pointer)}; });
}
} // namespace advcc::ts
