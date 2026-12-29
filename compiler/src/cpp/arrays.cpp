#include "array_init.hpp"
#include "generator.hpp"
#include "overload.hpp"

#include <algorithm>

namespace advcc::cpp {

E characterInitializer(Ty element, E init) {
    if (!init || element->tag != Tag::Char) return nullptr;
    if (init->form == Form::list && init->args.size() == 1) init = init->args.front();
    return init->form == Form::literal && init->token.kind == TokenKind::string ? init : nullptr;
}

bool callbackInitializer(const Unit& unit, E item) {
    auto source = item->form == Form::unary && item->token.text == "&" ? item->args.front() : item;
    // Defer overload resolution until the field supplies the signature.
    return source->form == Form::name && !source->local &&
           (unit.functionTemplates.contains(source->token.text) ||
            std::ranges::any_of(unit.functions,
                                [&](const auto& fn) { return fn.name.text == source->token.text; }));
}

namespace {
// A braced clause, even {}, consumes one subobject. Otherwise descend
// until the expression can initialize the current element as a whole.
// Never iterate over absent clauses just to account for implicit zeros.
struct Clauses {
    Unit& unit;
    const std::vector<E>& items;
    std::size_t& next;
    const InitProbe& probe;

    bool take(Ty type) {
        auto item = items[next];
        if (item->form != Form::list) {
            if (type->tag == Tag::Array && !characterInitializer(type->sub, item)) {
                if (!type->count) fail(item->token, "missing inner array bound");
                for (Index i = 0; i < type->count && next < items.size(); ++i)
                    take(type->sub);
                return true;
            }
            if (type->tag == Tag::Record && elided(type, item)) {
                const auto& rec = unit.record(type);
                for (auto b : rec.bases) {
                    if (next == items.size()) break;
                    take(b.type);
                }
                for (const auto& field : rec.fields) {
                    if (next == items.size()) break;
                    take(field.var.type);
                    if (rec.union_) break;
                }
                return true;
            }
        }
        ++next;
        return false;
    }

    bool elided(Ty type, E item) {
        const auto& rec = unit.record(type);
        if (!rec.aggregate() || (rec.fields.empty() && rec.bases.empty())) return false;
        if (item->form == Form::literal || callbackInitializer(unit, item)) return true;
        auto arg = probe ? probe(item) : initializerType(unit, item);
        return !canPass(unit, arg, type);
    }
};
} // namespace

E ArrayCursor::take(Ty element, const InitProbe& probe) {
    if (!init || next == init->args.size()) return nullptr;
    if (init->token.text != "{") return init->args[next++];
    auto start = next;
    if (!Clauses{unit, init->args, next, probe}.take(element)) return init->args[start];
    group.token = {TokenKind::symbol, "{", init->args[start]->token.location};
    group.args.assign(init->args.begin() + start, init->args.begin() + next);
    group.listElement = true;
    return &group;
}

std::size_t arrayElements(Unit& unit, Ty element, E init, const InitProbe& probe) {
    if (!init) return 0;
    if (auto literal = characterInitializer(element, init)) return decodeLiteral(literal->token).size() + 1;
    if (!element->object() || init->token.text != "{") return init->args.size();
    std::size_t count = 0;
    for (std::size_t next = 0; next < init->args.size(); ++count)
        Clauses{unit, init->args, next, probe}.take(element);
    return count;
}

Ty arrayBound(Unit& unit, const Variable& var, Ty type, const InitProbe& probe) {
    if (!type) type = var.type;
    if (type->tag != Tag::Array || type->count) return type;
    if (!var.init) fail(var.name, "missing array bound");
    if (var.init->form != Form::list && !characterInitializer(type->sub, var.init))
        fail(var.name, "expected an array initializer");
    auto n = arrayElements(unit, type->sub, var.init, probe);
    if (!n || n >= none) fail(var.name, "invalid array bound");
    return unit.types.array(type->sub, Index(n));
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
        ArrayCursor cursor{unit, value};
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
        ArrayCursor cursor{unit, init};
        while (auto child = cursor.take(type->sub, [&](E e) { return inspect(e).argumentType(); })) {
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
