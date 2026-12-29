#include "emitter.hpp"

namespace advcc::ts {
// Tags are allocated in lowering order and shared by all unions in the
// compiled module graph. A subset can widen without rewriting any objects.
Id Layouts::tag(Ty type) {
    auto it = std::ranges::find(tags, type);
    auto id = Id(it - tags.begin()) + 1;
    if (it == tags.end()) tags.push_back(type);
    return id;
}

Id Layouts::alternativeDescriptor(Ty type) {
    if (!type->managed()) return 0;
    std::vector<Word> data{1 + type->width(), 1, 1};
    auto& words = object.module.globals;
    auto [it, fresh] = descriptors.emplace(data, Id(words.size()) + 1);
    if (fresh) words.insert(words.end(), data.begin(), data.end());
    return it->second;
}

// Heterogeneous alternatives have different widths and scan maps. Store
// just the chosen representation after its tag. Optional T stays unboxed.
Value Emitter::pack(Value value, Ty type) {
    if (value.type->tag == Tag::sum) return {type, value.id};
    auto part = alternative(value.type, type);
    if (!part) throw std::logic_error("no matching union alternative");
    auto mark = roots;
    auto item = adapt(value, part);
    if (part->managed()) protect(item.id);
    auto descriptor = layouts.alternativeDescriptor(part);
    auto data = invoke(Service::allocate, {constant(part->width() + 1),
                                           descriptor ? slot(true, descriptor) : constant(0, Cell::pointer)});
    write(data, constant(layouts.tag(part)));
    write(offset(data, 1), item.id);
    if (part->pair()) write(offset(data, 2), item.extra);
    release(mark);
    // A later argument conversion can allocate before this argument is passed.
    protect(data);
    return {type, data};
}

Value Emitter::unpack(Value value, Ty type, bool checked) {
    if (checked) {
        auto tag = read(value.id, Cell::u64);
        auto valid = constant(0, Cell::mask);
        auto include = [&](Ty part) {
            auto match = compute(Op::EQ, Cell::mask, {tag, constant(layouts.tag(part))});
            valid = compute(Op::OR, Cell::mask, {valid, match});
        };
        if (type->tag == Tag::sum)
            for (auto part : type->arms)
                include(part);
        else
            include(type);
        guard(valid, 20);
    }
    if (type->tag == Tag::sum) return {type, value.id};
    auto data = offset(value.id, 1);
    return {type, read(data, type->abi), type->pair() ? read(offset(data, 1), Cell::pointer) : none};
}

Value Emitter::visit(Value value, Ty result, const std::function<Value(Value)>& apply) {
    auto& parts = value.type->arms;
    auto tag = read(value.id, Cell::u64);
    auto join = f.addBlock();
    for (std::size_t i = 0; i < parts.size(); ++i) {
        auto type = parts[i];
        auto test = compute(Op::EQ, Cell::mask, {tag, constant(layouts.tag(type))});
        auto match = f.addBlock(), next = f.addBlock();
        f.branch(block, test, {match}, {next});
        block = match;
        auto mark = roots;
        auto selected = apply(unpack(value, type, false));
        release(mark);
        f.jump(block, join, {selected.id});
        block = next;
    }
    f.blocks[block].end = {ir::End::trap, constant(20)};
    block = join;
    return {result, f.parameter(block, result->abi)};
}

Value Emitter::typeOf(Value value) {
    auto text = [&](Ty type) {
        auto name = typeName(type);
        std::vector<Word> bytes(name.begin(), name.end());
        return Value{&stringType, slot(true, layouts.string(bytes))};
    };
    if (value.type->tag == Tag::sum) return visit(value, &stringType, [&](Value v) { return text(v.type); });
    auto empty = [&] {
        auto isNull = compute(Op::EQ, Cell::mask, {marker(value), constant(~Word(0), Cell::pointer)});
        return Value{&stringType,
                     compute(Op::SEL, Cell::pointer, {isNull, text(&nullType).id, text(&undefinedType).id})};
    };
    if (value.type->tag == Tag::missing) return empty();
    if (value.type->tag == Tag::optional)
        return choice(
            present(value), &stringType, [&] { return typeOf(project(value, value.type->element, false)); },
            empty);
    return text(value.type);
}

Value Emitter::discriminate(Value value, std::string_view key) {
    // Every arm's field has a validated singleton type. Choosing its
    // literal by tag avoids reading a field through an incompatible view.
    return visit(value, &stringType, [&](Value v) {
        auto type = v.type->find(key)->type;
        return Value{&stringType, slot(true, layouts.string(type->text))};
    });
}

Value Emitter::compareUnion(std::string_view op, Value lhs, Value rhs) {
    if (lhs.type->tag == Tag::sum)
        return visit(lhs, &boolean, [&](Value a) { return compareUnion(op, a, rhs); });
    if (rhs.type->tag == Tag::sum)
        return visit(rhs, &boolean, [&](Value b) { return compareUnion(op, lhs, b); });
    auto a = lhs.type, b = rhs.type;
    if (stringLike(a) && stringLike(b)) return binary(op, lhs, rhs, &stringType);
    if (numeric(a) && numeric(b)) return binary(op, lhs, rhs, a == b ? a : &number);
    if (a == b || (a->managed() && b->managed() && !stringLike(a) && !stringLike(b)))
        return binary(op, lhs, rhs, a);
    return {&boolean, constant(op.front() == '!' ? ~Word(0) : 0, Cell::mask)};
}
} // namespace advcc::ts
