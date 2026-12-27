#include "generator.hpp"
#include "parser.hpp"

namespace advcc::cpp {

bool Generator::listType(Ty type) const {
    if (type->reference()) type = type->sub;
    return type->tag == Tag::Record && unit.record(type).primary == "std::initializer_list";
}

Ty Generator::deduceList(E expr) {
    if (expr->args.empty()) fail(expr->token, "cannot deduce an empty initializer list");
    Ty element = nullptr;
    for (auto arg : expr->args) {
        auto type = t.plain(typeOf(arg));
        if (type->tag == Tag::Array) type = t.pointer(type->sub);
        if (type->tag == Tag::Function) type = t.pointer(type);
        if (element && element != type) fail(arg->token, "inconsistent initializer list element types");
        element = type;
    }
    auto type = Parser::listType(unit, element, expr->token);
    tx.synchronize();
    return type;
}

void Generator::list(Id dest, const Record& rec, E init, const Token& at) {
    if (rec.arguments.size() != 1 || !rec.arguments[0].type || rec.arguments[0].value ||
        rec.fields.size() != 2 || rec.fields[0].var.type != t.pointer(t.qualified(rec.arguments[0].type)) ||
        rec.fields[1].var.type != t.natural || rec.size != 2)
        fail(at, "unexpected initializer_list representation");
    auto size = init ? init->args.size() : 0;
    if (!size) {
        store(dest, constant(0, rec.fields[0].var.type));
        auto count = constant(0, t.natural);
        store(offset(dest, 1), count);
        return;
    }
    Ty array = t.array(t.qualified(rec.arguments[0].type), Index(size));
    auto data = Value{array, none};
    if (f.nodes.at(dest).kind == ir::Kind::global) {
        auto& globals = module().globals;
        auto first = globals.size() + 1;
        auto n = unit.cells(array, at.location);
        if (first + n > 1'000'000) fail(at, "excessive list storage");
        globals.resize(globals.size() + n);
        data.id = address(Index(first), true);
    } else
        data.id = temporary(array, at);
    auto stride = unit.cells(array->sub, at.location);
    for (Index i = 0; i < size; ++i)
        initialize(offset(data.id, stride * i), array->sub, init->args[i], at);
    if (f.nodes.at(dest).kind != ir::Kind::global) {
        // A named list extends the backing array's lifetime, but copying
        // the view or passing it by value must never duplicate the array.
        schedule(data, at);
        listStorage[dest] = data;
    }
    store(dest, data.id);
    auto count = constant(size, t.natural);
    store(offset(dest, 1), count);
}

} // namespace advcc::cpp
