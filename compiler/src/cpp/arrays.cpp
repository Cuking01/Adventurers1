#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {

E characterInitializer(Ty element, E init) {
    if (!init || element->tag != Tag::Char) return nullptr;
    if (init->form == Form::list && init->args.size() == 1) init = init->args.front();
    return init->form == Form::literal && init->token.kind == TokenKind::string ? init : nullptr;
}

namespace {
// An explicit brace, even {}, consumes exactly one subobject. A bare
// scalar starts a row only when we're at its boundary. Never iterate
// past the supplied clauses to account for implicit zero initialization.
bool elided(Ty type, E item) {
    return type->tag == Tag::Array && item->form != Form::list && !characterInitializer(type->sub, item);
}

void advance(Ty type, const std::vector<E>& items, std::size_t& next) {
    if (!type->count) fail(items[next]->token, "missing inner array bound");
    for (Index i = 0; i < type->count && next < items.size(); ++i) {
        if (elided(type->sub, items[next]))
            advance(type->sub, items, next);
        else
            ++next;
    }
}
} // namespace

E ArrayCursor::take(Ty element) {
    if (!init || next == init->args.size()) return nullptr;
    auto start = next;
    auto item = init->args[next];
    if (init->token.text != "{" || !elided(element, item)) return init->args[next++];
    advance(element, init->args, next);
    group.token = {TokenKind::symbol, "{", item->token.location};
    group.args.assign(init->args.begin() + start, init->args.begin() + next);
    group.listElement = true;
    return &group;
}

std::size_t arrayElements(Ty element, E init) {
    if (!init) return 0;
    if (auto literal = characterInitializer(element, init)) return decodeLiteral(literal->token).size() + 1;
    if (element->tag != Tag::Array || init->token.text != "{") return init->args.size();
    std::size_t count = 0;
    for (std::size_t next = 0; next < init->args.size(); ++count) {
        if (elided(element, init->args[next]))
            advance(element, init->args, next);
        else
            ++next;
    }
    return count;
}

Ty arrayBound(Types& t, const Variable& var, Ty type) {
    if (!type) type = var.type;
    if (type->tag != Tag::Array || type->count) return type;
    if (!var.init) fail(var.name, "missing array bound");
    if (var.init->form != Form::list && !characterInitializer(type->sub, var.init))
        fail(var.name, "expected an array initializer");
    auto n = arrayElements(type->sub, var.init);
    if (!n || n >= none) fail(var.name, "invalid array bound");
    return t.array(type->sub, Index(n));
}

// Mutable arrays with entirely static scalar initializers belong in the
// image. Leave the whole object to dynamic initialization if evaluation
// fails, so even a partially filled table is not exposed before its turn.
bool Generator::staticArray(Index index, Ty type, E init, const Token& at) {
    if (type->tag != Tag::Array) return false;
    auto leaf = type;
    while (leaf->tag == Tag::Array)
        leaf = leaf->sub;
    if (leaf->object() || leaf->reference()) return false;
    if (!init) return true; // already zero-filled
    std::vector<Word> image(unit.cells(type, at.location));
    auto fill = [&](auto& visit, Ty ty, E value, Index offset) -> bool {
        if (ty->tag != Tag::Array) {
            image[offset] = castConstant(t, at, evaluateConstant(unit, value, nullptr, nullptr, ty), ty).bits;
            return true;
        }
        if (auto literal = characterInitializer(ty->sub, value)) {
            auto text = decodeLiteral(literal->token);
            if (text.size() >= ty->count) return false;
            std::copy(text.begin(), text.end(), image.begin() + offset);
            return true;
        }
        if (value->form != Form::list) return false;
        auto stride = unit.cells(ty->sub, at.location);
        ArrayCursor cursor{value};
        Index i = 0;
        while (auto child = cursor.take(ty->sub)) {
            if (i++ == ty->count) return false;
            if (!visit(visit, ty->sub, child, offset)) return false;
            offset += stride;
        }
        return true;
    };
    try {
        if (!fill(fill, type, init, 0)) return false;
    } catch (const Error&) {
        return false;
    }
    std::copy(image.begin(), image.end(), module().globals.begin() + (index - 1));
    if (leaf->codePointer()) tx.materializeFunctions(index - 1, type, at);
    return true;
}

Id Generator::element(Id base, Id index, Index stride) {
    auto delta = stride == 1 ? index : op(Op::MUL, t.natural, {index, constant(stride, t.natural)});
    return op(Op::ADD, ir::Type::pointer, {base, delta});
}

// Dynamic arrays, plus static arrays too large to sensibly unroll. Keep
// constructor arguments and destruction of each element in iteration order.
void Generator::arrayLoop(Id count, bool reverse, const std::function<void(Id)>& emit) {
    auto test = f.addBlock(), body = f.addBlock(), after = f.addBlock();
    auto index = f.parameter(test, ir::Type::u64);
    f.jump(block, test, {reverse ? count : constant(0, t.natural)});
    block = test;
    auto condition = reverse ? index : op(Op::ULT, ir::Type::mask, {index, count});
    f.branch(block, condition, {body}, {after});
    block = body;
    auto advance = [&] {
        return op(reverse ? Op::SUB : Op::ADD, t.natural, {index, constant(1, t.natural)});
    };
    if (reverse) index = advance();
    auto mark = temporaries.size();
    emit(index);
    endExpression(mark);
    if (!reverse) index = advance();
    f.jump(block, test, {index});
    block = after;
}

bool Generator::largeArray(Index count, Index stride) {
    return count > 16 || (count > 1 && Word(count) * stride > 32);
}

void Generator::initializeArray(Id dest, Ty type, E init, const Token& at, Id lifetimeOwner) {
    const auto stride = unit.cells(type->sub, at.location);
    Index first = 0;
    if (auto literal = characterInitializer(type->sub, init)) {
        auto text = decodeLiteral(literal->token);
        if (text.size() >= type->count) fail(at, "string does not fit including its terminator");
        for (auto code : text) {
            auto value = constant(code, t.character);
            store(offset(dest, first), value);
            ++first;
        }
    } else if (init) {
        if (init->form != Form::list) fail(at, "invalid array initializer");
        ArrayCursor cursor{init};
        while (auto child = cursor.take(type->sub)) {
            if (first == type->count) fail(child->token, "invalid array initializer");
            initialize(offset(dest, first * stride), type->sub, child, at, lifetimeOwner);
            ++first;
        }
    }
    auto remaining = type->count - first;
    if (largeArray(remaining, stride)) {
        auto start = offset(dest, first * stride);
        arrayLoop(constant(remaining, t.natural), false,
                  [&](Id i) { initialize(element(start, i, stride), type->sub, nullptr, at); });
    } else {
        for (Index i = first; i < type->count; ++i)
            initialize(offset(dest, i * stride), type->sub, nullptr, at);
    }
}
} // namespace advcc::cpp
