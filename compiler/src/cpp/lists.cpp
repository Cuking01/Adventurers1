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
    // Direct auto x(y) / auto x{y} deduces from exactly one expression.
    // Only auto x = {...} introduces an initializer_list wrapper.
    if (!expr->copyList && (expr->args.size() != 1 || expr->args.front()->form == Form::list))
        fail(expr->token, "direct auto initialization requires one expression");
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
    return expr->copyList ? Parser::listType(unit, element, expr->token) : element;
}

Ty Generator::deduceList(E expr) {
    auto type = deducedListType(unit, expr, [&](E e) { return typeOf(e); });
    tx.synchronize();
    return type;
}

// The first phase of list initialization offers the entire sequence to
// initializer_list constructors or deduction guides. Only if none is
// viable do ordinary overloads receive separate arguments.
static Function* listCandidate(Unit& unit, const Token& name, const std::function<BracedElements()>& inspect,
                               const Record* record, bool empty, bool probe,
                               const std::function<bool(Ty)>& accepts = {},
                               const ImportedFunctions* visible = nullptr) {
    std::vector<Function*> candidates;
    const std::size_t skip = record ? 1 : 0;
    auto collect = [&](Function* fn) {
        const auto& params = fn->parameters;
        if (params.size() > skip && (params.size() == skip + 1 || params[skip + 1].init) &&
            listElement(unit, params[skip].type) && (!accepts || accepts(fn->type->sub)))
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
    deduce |= unit.inheritedTemplates.contains(name.text);
    if (candidates.empty() && !deduce) return nullptr;
    std::vector<ArgumentType> shape{{unit.types.unit, false, false, inspect()}};
    if (deduce)
        for (auto fn : Parser::specialize(unit, name, {}, shape, visible))
            collect(fn);
    auto viable = std::ranges::find_if(
        candidates, [&](auto fn) { return canPass(unit, shape.front(), fn->parameters[skip].type); });
    if (viable == candidates.end()) return nullptr;
    if (probe) return *viable;
    return &chooseOverload(unit, name, candidates, shape, {record ? record->type : nullptr, true});
}

Function* listOverload(Unit& unit, const Token& name, const std::function<BracedElements()>& inspect,
                       const Record* record, bool empty, const std::function<bool(Ty)>& accepts,
                       const ImportedFunctions* visible) {
    return listCandidate(unit, name, inspect, record, empty, false, accepts, visible);
}

namespace {
// Follow the same base, field and array order as aggregate initialization.
// In particular, missing references must have an in-class initializer.
// A defaulted field is never evaluated during overload selection.
bool aggregateList(Unit& unit, const Record& record, std::span<const ArgumentType> items) {
    const bool designated = !items.empty() && !items.front().designator.empty();
    auto omitted = [&](Ty type) {
        while (type->tag == Tag::Array)
            type = type->sub;
        if (type->reference()) return false;
        if (type->tag != Tag::Record || listElement(unit, type)) return true;
        static const auto empty = std::make_shared<const std::vector<ArgumentType>>();
        return acceptsList(unit, unit.record(type), empty);
    };
    auto take = [&](auto& self, Ty type) -> bool {
        if (items.empty()) return omitted(type);
        auto item = items.front();
        if (item.elements || !item.designator.empty() || !type->object()) {
            items = items.subspan(1);
            return canPass(unit, item, type);
        }
        if (type->tag == Tag::Array) {
            if (item.type->tag == Tag::Array && unit.types.plain(type->sub) == unit.types.character &&
                unit.types.plain(item.type->sub) == unit.types.character) {
                items = items.subspan(1);
                return item.type->count <= type->count;
            }
            for (Index i = 0; i < type->count; ++i) {
                if (items.empty()) return omitted(type->sub);
                if (!items.front().designator.empty() || !self(self, type->sub)) return false;
            }
            return true;
        }
        if (canPass(unit, item, type)) {
            items = items.subspan(1);
            return true;
        }
        const auto& nested = unit.record(type);
        if (!nested.aggregate() || (nested.fields.empty() && nested.bases.empty())) return false;
        for (auto base : nested.bases)
            if (!self(self, base.type)) return false;
        for (const auto& field : nested.fields) {
            if (items.empty() && field.var.init) continue;
            if (!items.empty() && !items.front().designator.empty()) return false;
            if (!self(self, field.var.type)) return false;
            if (nested.union_) break;
        }
        return true;
    };
    auto consume = [&](Ty type) { return take(take, type); };
    if (record.union_) {
        if (items.empty()) return true;
        for (auto& field : record.fields)
            if (!designated || items.front().designator == field.var.name.text)
                return consume(field.var.type) && items.empty();
        return false;
    }
    for (auto base : record.bases)
        if (!(designated || items.empty() ? omitted(base.type) : consume(base.type))) return false;
    for (auto& field : record.fields) {
        const auto& var = field.var;
        if (items.empty() || (designated && items.front().designator != var.name.text)) {
            if (!var.init && !omitted(var.type)) return false;
        } else if (designated != !items.front().designator.empty() || !consume(var.type))
            return false;
    }
    return items.empty();
}
} // namespace

bool acceptsList(Unit& unit, const Record& record, const BracedElements& items) {
    if (record.aggregate()) return aggregateList(unit, record, *items);
    if (!record.constructors) return items->empty() && !record.abstract();
    if (std::ranges::any_of(*items, [](const auto& arg) { return !arg.designator.empty(); })) return false;
    auto name = record.name;
    name.text = record.type->name + "::" + name.text;
    // An initializer_list constructor consumes the complete sequence, even
    // if its ordinary parameter count differs from the number of elements.
    if (listCandidate(unit, name, [&] { return items; }, &record, items->empty(), true)) return true;
    if (items->size() == 1 && items->front().type->tag == Tag::Record &&
        recordConversion(unit, items->front(), record.type, true))
        return true;
    std::vector<Function*> candidates;
    for (auto fn : record.methods)
        if (fn->special == Special::constructor && fn->method() && !fn->origin) candidates.push_back(fn);
    if (unit.functionTemplates.contains(name.text)) {
        auto instances = Parser::specialize(unit, name, {}, *items);
        candidates.insert(candidates.end(), instances.begin(), instances.end());
    }
    try {
        chooseOverload(unit, name, candidates, *items, {record.type, true}, true);
        return true;
    } catch (const SubstitutionFailure&) {
        return false;
    }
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
        if (owner != none) ownedTemporaries[owner].push_back(data);
    }
    store(dest, data.id);
    auto count = constant(size, t.natural);
    store(offset(dest, 1), count);
}

} // namespace advcc::cpp
