#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

Ty listElement(Unit& unit, Ty type) {
    if (type->reference()) type = type->sub;
    if (type->tag != Tag::Record) return nullptr;
    const auto& rec = unit.declaration(type);
    return rec.primary == "std::initializer_list" && rec.arguments.size() == 1 ? rec.arguments[0].type
                                                                               : nullptr;
}

bool Generator::listType(Ty type) const {
    return listElement(unit, type);
}

Ty deducedListType(Unit& unit, E expr, const std::function<Ty(E)>& inspect) {
    auto& t = unit.types;
    if (expr->args.empty()) fail(expr->token, "cannot deduce an empty initializer list");
    Ty element = nullptr;
    for (auto arg : expr->args) {
        auto type = inspect(arg);
        if (type->tag == Tag::Array)
            type = t.pointer(type->sub);
        else if (type->tag == Tag::Function)
            type = t.pointer(type);
        else
            type = t.plain(type);
        if (element && element != type) fail(arg->token, "inconsistent initializer list element types");
        element = type;
    }
    return Parser::listType(unit, element, expr->token);
}

Ty Generator::deduceList(E expr) {
    auto type = deducedListType(unit, expr, [&](E e) { return typeOf(e); });
    tx.synchronize();
    return type;
}

// The first phase of list initialization offers the entire sequence to
// initializer_list constructors or deduction guides. Only if none is
// viable do ordinary overloads receive separate arguments.
Function* listOverload(Unit& unit, const Token& name, const std::function<BracedElements()>& inspect,
                       const Record* record, bool empty) {
    std::vector<Function*> candidates;
    const std::size_t skip = record ? 1 : 0;
    auto collect = [&](Function* fn) {
        const auto& params = fn->parameters;
        if (params.size() > skip && (params.size() == skip + 1 || params[skip + 1].init) &&
            listElement(unit, params[skip].type))
            candidates.push_back(fn);
    };
    if (record) {
        for (auto fn : record->methods) {
            if (fn->special != Special::constructor || !fn->method() || fn->origin) continue;
            if (empty && (fn->parameters.size() == 1 || fn->parameters[1].init)) return nullptr;
            collect(fn);
        }
    }
    auto group = unit.functionTemplates.find(name.text);
    bool deduce =
        group != unit.functionTemplates.end() && std::ranges::any_of(group->second, [&](const auto& pattern) {
            return !pattern.formals.empty() &&
                   !Parser::listPattern(unit, pattern, pattern.formals.front()).empty();
        });
    if (candidates.empty() && !deduce) return nullptr;
    std::vector<ArgumentType> shape{{unit.types.unit, false, false, inspect()}};
    if (deduce)
        for (auto fn : Parser::specialize(unit, name, {}, shape))
            collect(fn);
    if (std::ranges::none_of(
            candidates, [&](auto fn) { return canPass(unit, shape.front(), fn->parameters[skip].type); }))
        return nullptr;
    return &chooseOverload(unit, name, candidates, shape, {record ? record->type : nullptr, true});
}

Function* listConstructor(Unit& unit, const Record& record, E init,
                          const std::function<ArgumentType(E)>& inspect) {
    if (!init || init->token.text != "{") return nullptr;
    auto name = init->token;
    name.text = record.type->name + "::" + record.name.text;
    return listOverload(unit, name, [&] { return inspectList(init, inspect); }, &record, init->args.empty());
}

Ty checkedListElement(Types& t, const Record& rec, const Token& at) {
    if (rec.arguments.size() != 1 || !rec.arguments[0].type || rec.arguments[0].value ||
        rec.fields.size() != 2 || rec.fields[0].var.type != t.pointer(t.qualified(rec.arguments[0].type)) ||
        rec.fields[1].var.type != t.natural || rec.size != 2)
        fail(at, "unexpected initializer_list representation");
    return rec.arguments[0].type;
}

void Generator::list(Id dest, const Record& rec, E init, const Token& at, Id owner) {
    auto element = checkedListElement(t, rec, at);
    auto size = init ? init->args.size() : 0;
    if (!size) {
        store(dest, constant(0, rec.fields[0].var.type));
        auto count = constant(0, t.natural);
        store(offset(dest, 1), count);
        return;
    }
    Ty array = t.array(t.qualified(element), Index(size));
    auto data = Value{array, none};
    const bool persistent = owner != none && f.nodes.at(owner).kind == ir::Kind::global;
    if (persistent) {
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
        initialize(offset(data.id, stride * i), array->sub, init->args[i], at, owner);
    if (!persistent) {
        // A named list extends the backing array's lifetime, but copying
        // the view or passing it by value must never duplicate the array.
        schedule(data, at);
        if (owner != none) listStorage[owner].push_back(data);
    }
    store(dest, data.id);
    auto count = constant(size, t.natural);
    store(offset(dest, 1), count);
}

} // namespace advcc::cpp
