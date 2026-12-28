#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {

E characterInitializer(Types& t, Ty array, E init) {
    if (!init || t.plain(array->sub) != t.character) return nullptr;
    if (init->form == Form::list && init->args.size() == 1) init = init->args.front();
    return init->form == Form::literal && init->token.kind == TokenKind::string ? init : nullptr;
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
        if (auto literal = characterInitializer(t, ty, value)) {
            auto text = decodeLiteral(literal->token);
            if (text.size() >= ty->count) return false;
            std::copy(text.begin(), text.end(), image.begin() + offset);
            return true;
        }
        if (value->form != Form::list || value->args.size() > ty->count) return false;
        auto stride = unit.cells(ty->sub, at.location);
        for (auto child : value->args) {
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
    if (auto literal = characterInitializer(t, type, init)) {
        auto text = decodeLiteral(literal->token);
        if (text.size() >= type->count) fail(at, "string does not fit including its terminator");
        for (auto code : text) {
            auto value = constant(code, t.character);
            store(offset(dest, first), value);
            ++first;
        }
    } else if (init) {
        if (init->form != Form::list || init->args.size() > type->count)
            fail(at, "invalid array initializer");
        for (auto child : init->args) {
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
