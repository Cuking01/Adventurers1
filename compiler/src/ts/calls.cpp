#include "checker.hpp"

namespace advcc::ts {
namespace {
bool hasSpread(const Expression& e) {
    return std::ranges::any_of(e.args, [](const E& arg) { return arg->spread; });
}
} // namespace
Ty Checker::library(Expression& e, std::string_view space) {
    struct Method {
        std::string_view receiver, key;
        Builtin op;
        Ty result;
        std::size_t lo = 1, hi = 1;
        Ty first = &number;
        Ty second = &number;
    };
    static constexpr Method methods[] = {
        {"Math", "abs", Builtin::abs, &number},
        {"Math", "sign", Builtin::sign, &number},
        {"Math", "imul", Builtin::imul, &number, 2, 2},
        {"Math", "clz32", Builtin::clz32, &number},
        {"Math", "sqrt", Builtin::sqrt, &number},
        {"Math", "trunc", Builtin::trunc, &number},
        {"Math", "ceil", Builtin::ceil, &number},
        {"Math", "floor", Builtin::floor, &number},
        {"Math", "round", Builtin::round, &number},
        {"Math", "min", Builtin::min, &number, 0, none},
        {"Math", "max", Builtin::max, &number, 0, none},
        {"Number", "isNaN", Builtin::nan, &boolean, 1, 1, nullptr},
        {"Number", "isInteger", Builtin::integer, &boolean, 1, 1, nullptr},
        {"Number", "isSafeInteger", Builtin::safeInteger, &boolean, 1, 1, nullptr},
        {"Number", "isFinite", Builtin::finite, &boolean, 1, 1, nullptr},
        {"Array", "isArray", Builtin::isArray, &boolean, 1, 1, nullptr},
        {"Object", "is", Builtin::sameValue, &boolean, 2, 2, nullptr},
        {"String", "fromCodePoint", Builtin::fromCodePoint, &stringType},
        {"string", "slice", Builtin::slice, &stringType, 0, 2},
        {"string", "substring", Builtin::substring, &stringType, 1, 2},
        {"string", "charAt", Builtin::charAt, &stringType, 0, 1},
        {"string", "charCodeAt", Builtin::charCodeAt, &number, 0, 1},
        {"string", "at", Builtin::stringAt, &stringType},
        {"string", "codePointAt", Builtin::codePointAt, &number},
        {"string", "trim", Builtin::trim, &stringType, 0, 0},
        {"string", "trimStart", Builtin::trimStart, &stringType, 0, 0},
        {"string", "trimEnd", Builtin::trimEnd, &stringType, 0, 0},
        {"string", "repeat", Builtin::repeat, &stringType},
        {"string", "padStart", Builtin::padStart, &stringType, 1, 2, &number, &stringType},
        {"string", "padEnd", Builtin::padEnd, &stringType, 1, 2, &number, &stringType},
        {"string", "split", Builtin::split, nullptr, 1, 2, &stringType},
        {"string", "replace", Builtin::replace, &stringType, 2, 2, &stringType, &stringType},
        {"string", "replaceAll", Builtin::replaceAll, &stringType, 2, 2, &stringType, &stringType},
        {"string", "indexOf", Builtin::indexOf, &number, 1, 2, &stringType},
        {"string", "lastIndexOf", Builtin::lastIndexOf, &number, 1, 2, &stringType},
        {"string", "includes", Builtin::includes, &boolean, 1, 2, &stringType},
        {"string", "startsWith", Builtin::startsWith, &boolean, 1, 2, &stringType},
        {"string", "endsWith", Builtin::endsWith, &boolean, 1, 2, &stringType},
    };
    auto& key = e.args[0]->token;
    for (auto& method : methods) {
        if (space != method.receiver || key.text != method.key) continue;
        if ((method.op == Builtin::min || method.op == Builtin::max) && hasSpread(e)) {
            pack(e, 1, 1, 0);
            expr(e.args[1], program.arrayOf(&number));
            e.builtin = method.op;
            return &number;
        }
        auto count = e.args.size() - 1;
        if (count < method.lo || count > method.hi) fail(key, "wrong number of arguments");
        for (std::size_t i = 1; i <= count; ++i) {
            auto expected = i == 1 || !method.first ? method.first : method.second;
            if (i == 2 && (method.op == Builtin::split || method.op == Builtin::padStart ||
                           method.op == Builtin::padEnd))
                expected = program.optional(expected, hasUndefined);
            auto actual = expected ? expr(e.args[i], expected) : inspect(e.args[i]);
            if (actual == &unit) fail(e.args[i]->token, "expected a value");
            if (expected) assignable(actual, expected, e.args[i]->token);
        }
        e.builtin = method.op;
        if (method.op == Builtin::split) return program.arrayOf(&stringType);
        if (method.op == Builtin::codePointAt || method.op == Builtin::stringAt)
            return program.optional(method.result, hasUndefined);
        return method.result;
    }
    fail(key, "unknown method '" + key.text + "'");
}

Ty Checker::callable(Function& target, Ty hint) {
    std::vector<Ty> types;
    if (target.lambda && hint && hint->tag == Tag::callable) {
        while (!target.variadic() && target.params.size() < hint->parameters.size()) {
            auto ignored = target.name;
            ignored.text = "$unused#" + std::to_string(target.params.size());
            target.params.push_back({ignored, {}, nullptr});
            auto& added = target.params.back();
            added.rest = hint->variadic && target.params.size() == hint->parameters.size();
            added.optional = !added.rest && target.params.size() > hint->minimum;
        }
        if (!target.annotation && hint->element == &unit) target.discardResult = true;
    }
    for (auto& param : target.params) {
        if (!param.declared) {
            if (!hint || hint->tag != Tag::callable || hint->parameters.size() <= types.size())
                fail(param.name, "arrow parameter requires a type or contextual signature");
            param.declared = hint->parameters[types.size()];
            param.optional |= !param.rest && types.size() >= hint->minimum;
        }
        if (param.rest && param.declared->tag != Tag::array)
            fail(param.name, "rest parameter requires an array type");
        types.push_back(param.declared);
    }
    if (target.lambda) {
        if (!target.result && hint && hint->tag == Tag::callable) target.result = hint->element;
        if (!target.self.name.text.empty() && target.result)
            target.self.declared =
                program.functionOf(types, target.result, target.minimum(), target.variadic());
        Checker(program, *target.module, &target, depth + 1, this).function();
    } else {
        if (!target.result) Checker(program, *target.module, &target, depth + 1).function();
    }
    return program.functionOf(std::move(types), target.result, target.minimum(), target.variadic());
}

// The VM signature is fixed. A rest parameter receives a fresh array, even
// when supplied by a single spread. Compile the tail exactly like an array
// literal to share conversion, evaluation order and GC roots.
void Checker::pack(Expression& e, std::size_t first, std::size_t count, Id minimum) {
    if (e.packed) return;
    auto begin = first + count - 1;
    if (e.args.size() < first + minimum) fail(e.token, "wrong number of arguments");
    while (e.args.size() < begin) {
        auto token = e.token;
        token.text = "undefined";
        e.args.push_back(std::make_shared<Expression>(Form::missing, token, std::vector<E>{}));
    }
    std::vector<E> tail(e.args.begin() + begin, e.args.end());
    e.args.resize(begin);
    e.args.push_back(std::make_shared<Expression>(Form::array, e.token, std::move(tail)));
    e.packed = true;
}

void Checker::pack(Expression& e, const Function& fn, std::size_t first) {
    if (fn.variadic()) pack(e, first, fn.params.size(), fn.minimum());
    for (auto& arg : e.args)
        if (arg->spread) fail(arg->token, "spread requires a rest parameter");
}

Ty Checker::indirect(Expression& e) {
    auto type = expr(e.args[0]);
    if (type->tag != Tag::callable) fail(e.token, "value is not callable");
    if (type->variadic) pack(e, 1, type->parameters.size(), type->minimum);
    if (type->parameters.size() + 1 < e.args.size() || type->minimum + 1 > e.args.size())
        fail(e.token, "wrong number of arguments");
    while (type->parameters.size() + 1 > e.args.size()) {
        auto at = e.token;
        at.text = "undefined";
        e.args.push_back(std::make_shared<Expression>(Form::missing, at, std::vector<E>{}));
    }
    for (std::size_t i = 0; i < type->parameters.size(); ++i) {
        auto expected = type->parameters[i];
        auto& arg = e.args[i + 1];
        assignable(transfer(arg, expected), expected, arg->token);
    }
    e.builtin = Builtin::indirect;
    return type->element;
}

Ty Checker::arrayMethod(Expression& e, Ty array) {
    auto& at = e.args[0]->token;
    const auto& name = at.text;
    if (name == "join") {
        if (!e.typeArguments.empty() || e.args.size() > 2) fail(at, "join takes an optional separator");
        auto element = definite(array->element);
        if (!stringLike(element) && element->tag != Tag::missing)
            fail(at, "join requires string or nullish elements");
        if (e.args.size() == 2) {
            auto sep = program.optional(&stringType, hasUndefined);
            assignable(expr(e.args[1], sep), sep, at);
        }
        e.builtin = Builtin::arrayJoin;
        return &stringType;
    }
    if (name == "flat" || name == "concat") {
        if (!e.typeArguments.empty()) fail(at, "unexpected type arguments");
        auto element = array->element;
        if (name == "flat") {
            if (e.args.size() != 1) fail(at, "flat supports a single level only");
            if (element->tag != Tag::array) fail(at, "flat requires nested arrays");
            e.builtin = Builtin::arrayFlat;
            return program.arrayOf(element->element);
        }
        for (std::size_t i = 1; i < e.args.size(); ++i) {
            auto& input = e.args[i];
            auto part = expr(input, input->form == Form::array ? program.arrayOf(element) : element);
            auto concrete = definite(part);
            if ((part->missing && arrayLike(concrete)) ||
                (concrete->tag == Tag::sum && std::ranges::any_of(concrete->arms, arrayLike)))
                fail(input->token, "narrow the value before concatenating an array");
            if (part->tag == Tag::tuple) {
                for (auto& field : part->fields)
                    assignable(field.type, element, input->token);
            } else {
                if (part->tag == Tag::array) part = part->element;
                assignable(part, element, input->token);
            }
        }
        e.builtin = Builtin::arrayConcat;
        return program.arrayOf(element);
    }
    if (name == "sort" || name == "toSorted") {
        if (!e.typeArguments.empty()) fail(at, "unexpected type arguments");
        if (name == "sort" && array->readOnly) fail(at, "cannot sort a readonly array");
        auto& functions = program.collectionModule->names;
        if (e.args.size() == 1) {
            if (array->element != &stringType) fail(at, "sort requires a comparator for non-string elements");
            auto* compare = functions.at("__tsCompareText");
            auto comparator = std::make_shared<Expression>(Form::closure, compare->name, std::vector<E>{});
            comparator->callee = compare;
            e.args.push_back(comparator);
        }
        if (e.args.size() != 2) fail(at, "wrong number of arguments");
        auto& target = *functions.at(name == "sort" ? "__tsSort" : "__tsSorted");
        auto& instance = program.instantiate(target, {array->element}, at);
        auto receiver = e.args.front()->args.front();
        e.args.front() = std::make_shared<Expression>(Form::name, target.name, std::vector<E>{});
        e.args.insert(e.args.begin() + 1, receiver);
        return arguments(e, instance, 1);
    }
    struct Method {
        std::string_view name;
        Builtin operation;
        std::size_t min, max;
        bool mutating;
    };
    static constexpr Method simple[] = {
        {"at", Builtin::arrayAt, 1, 1, false},
        {"indexOf", Builtin::arrayIndexOf, 1, 2, false},
        {"lastIndexOf", Builtin::arrayLastIndexOf, 1, 2, false},
        {"includes", Builtin::arrayIncludes, 1, 2, false},
        {"slice", Builtin::arraySlice, 0, 2, false},
        {"with", Builtin::arrayWith, 2, 2, false},
        {"toSpliced", Builtin::arrayToSpliced, 1, none, false},
        {"toReversed", Builtin::arrayToReversed, 0, 0, false},
        {"splice", Builtin::arraySplice, 1, none, true},
        {"reverse", Builtin::arrayReverse, 0, 0, true},
        {"shift", Builtin::arrayShift, 0, 0, true},
        {"unshift", Builtin::arrayUnshift, 0, none, true},
        {"fill", Builtin::arrayFill, 1, 3, true},
        {"copyWithin", Builtin::arrayCopyWithin, 2, 3, true},
        {"push", Builtin::arrayPush, 0, none, true},
        {"pop", Builtin::pop, 0, 0, true},
    };
    for (auto& method : simple) {
        if (method.name != name) continue;
        if (!e.typeArguments.empty()) fail(at, "unexpected type arguments");
        if (method.mutating && array->readOnly) fail(at, "cannot modify a readonly array");
        e.builtin = method.operation;
        const bool splice = name == "splice" || name == "toSpliced";
        if ((name == "push" || name == "unshift" || splice) && hasSpread(e)) {
            auto fixed = splice ? 2 : 0;
            pack(e, 1, 1 + fixed, fixed);
        }
        auto count = e.args.size() - 1;
        if (count < method.min || count > method.max) fail(at, "wrong number of arguments");
        for (std::size_t i = 1; i <= count; ++i) {
            auto& arg = e.args[i];
            bool value = name == "push" || name == "unshift" || (splice && i > 2) ||
                         (name == "with" && i == 2) ||
                         (i == 1 && (name == "fill" || name == "indexOf" || name == "includes" ||
                                     name == "lastIndexOf"));
            const bool optionalIndex = name == "slice" || (name == "copyWithin" && i == 3) ||
                                       (splice && i == 2 && count == 2) ||
                                       (i >= 2 && (name == "fill" || name == "indexOf" ||
                                                   name == "lastIndexOf" || name == "includes"));
            Ty target = e.packed && i == count ? program.arrayOf(array->element)
                        : value                ? array->element
                        : optionalIndex        ? program.optional(&number, hasUndefined)
                                               : &number;
            assignable(expr(arg, target), target, arg->token);
        }
        if (name == "pop" || name == "shift" || name == "at")
            return program.optional(array->element, hasUndefined);
        if (name == "slice" || splice || name == "with" || name == "toReversed")
            return program.arrayOf(array->element);
        if (name == "reverse" || name == "fill" || name == "copyWithin") return array;
        if (name == "includes") return &boolean;
        return &number;
    }
    if (name == "map")
        e.builtin = Builtin::map;
    else if (name == "flatMap")
        e.builtin = Builtin::flatMap;
    else if (name == "filter")
        e.builtin = Builtin::filter;
    else if (name == "some")
        e.builtin = Builtin::some;
    else if (name == "every")
        e.builtin = Builtin::every;
    else if (name == "find")
        e.builtin = Builtin::find;
    else if (name == "findIndex")
        e.builtin = Builtin::findIndex;
    else if (name == "findLast")
        e.builtin = Builtin::findLast;
    else if (name == "findLastIndex")
        e.builtin = Builtin::findLastIndex;
    else if (name == "forEach")
        e.builtin = Builtin::forEach;
    else if (name == "reduce")
        e.builtin = Builtin::reduce;
    else if (name == "reduceRight")
        e.builtin = Builtin::reduceRight;
    else
        fail(at, "unknown array method '" + name + "'");
    bool reduce = e.builtin == Builtin::reduce || e.builtin == Builtin::reduceRight;
    bool select = e.builtin == Builtin::filter || e.builtin == Builtin::find || e.builtin == Builtin::findLast;
    if (e.args.size() != 2 && (!reduce || e.args.size() != 3)) fail(at, "wrong number of arguments");
    Ty requested = nullptr;
    if (!e.typeArguments.empty()) {
        if (e.typeArguments.size() != 1 || (!select && (!reduce || e.args.size() != 3) && e.builtin != Builtin::map))
            fail(at, "unexpected type arguments");
        requested = program.resolve(module, e.typeArguments[0]);
        if (requested == &unit) fail(at, "expected a result type");
    }
    std::vector<Ty> available;
    if (reduce) {
        auto initial = e.args.size() == 2 ? array->element : expr(e.args[2], requested);
        if (requested) {
            assignable(initial, requested, e.args[2]->token);
            initial = requested;
        }
        if (initial == &unit) fail(at, "reduce requires an initial value");
        available.push_back(initial);
    }
    available.insert(available.end(), {array->element, &number, array});
    auto type = callbackType(e.args[1], available, select ? nullptr : requested, at);
    if (e.builtin == Builtin::forEach) return &unit;
    if (type->element == &unit) fail(at, "array callback must return a value");
    if (reduce) {
        assignable(type->element, available[0], at);
        return available[0];
    }
    if (e.builtin == Builtin::map) {
        if (requested) assignable(type->element, requested, at);
        return program.arrayOf(requested ? requested : type->element);
    }
    if (e.builtin == Builtin::flatMap) {
        if (type->element->tag != Tag::array) fail(at, "flatMap callback must return an array");
        return program.arrayOf(type->element->element);
    }
    if (e.builtin == Builtin::findIndex || e.builtin == Builtin::findLastIndex) return &number;
    if (select) {
        e.selected = array->element;
        if (auto guard = guardFunction(e.args[1]);
            guard && guard->guardIndex == 0 && guard->accepted && guardAccepts(*guard, array->element) &&
            !(guard->accepted->missing & ~array->element->missing)) {
            e.selected = guard->accepted;
            if (requested && requested != e.selected) fail(at, "type argument does not match the predicate");
        } else if (requested)
            fail(at, "expected a type predicate on the array element");
        if (e.builtin == Builtin::filter) return program.arrayOf(e.selected);
        return program.optional(e.selected, hasUndefined);
    }
    return &boolean;
}

// super selects a method in the lexical base class but invokes it on
// this. Use ordinary lookup so a nested arrow captures that same object.
Ty Checker::superReceiver(const E& receiver) {
    auto context = this;
    while (context && context->fn && context->fn->lambda && !context->fn->ordinary)
        context = context->enclosing;
    if (!context || !context->fn || !context->fn->owner || !context->fn->owner->type->base ||
        context->callingBase)
        fail(receiver->token, "super requires a derived class");
    auto self = receiver->token;
    self.text = "this";
    receiver->binding = lookup(self);
    receiver->type = context->fn->owner->type->base;
    return receiver->type;
}

Ty Checker::invoke(Expression& e) {
    auto callee = e.args[0];
    if (callee->form == Form::member && callee->token.text == "from" && callee->args[0]->form == Form::name &&
        callee->args[0]->token.text == "Array" && !lookup(callee->args[0]->token))
        return arrayFrom(e);
    if (!e.typeArguments.empty()) {
        if (callee->form == Form::name) {
            auto it = module.names.find(callee->token.text);
            if (lookup(callee->token) || it == module.names.end() || it->second->generics.empty())
                fail(callee->token, "not a generic function");
        } else if (callee->form == Form::member && expr(callee->args[0])->tag == Tag::array)
            return arrayMethod(e, callee->args[0]->type);
        else
            fail(callee->token, "unexpected type arguments");
    }
    if (callee->form == Form::member) {
        const auto& receiver = callee->args.front();
        if (receiver->form == Form::name && !lookup(receiver->token)) {
            auto& name = receiver->token.text;
            if (name == "Math" || name == "String" || name == "Number" || name == "Array" || name == "Object")
                return library(e, name);
        }
        if (receiver->form == Form::name && receiver->token.text == "gc" && !lookup(receiver->token) &&
            callee->token.text == "collect") {
            if (e.args.size() != 1) fail(callee->token, "collect takes no arguments");
            e.builtin = Builtin::collect;
            return &u64;
        }
        Ty type;
        if (receiver->form == Form::name && receiver->token.text == "super") {
            type = superReceiver(receiver);
            e.direct = true;
        } else
            type = expr(receiver);
        if (stringLike(type)) return library(e, "string");
        auto index = type->method(callee->token.text);
        if (index != none) {
            auto method = type->methods[index];
            visible(method->visibility, method->owner, e.direct ? nullptr : type, callee->token);
            if (method->getter) return indirect(e);
            e.method = index;
            return arguments(e, *type->methods[index], 1);
        }
        if (type->tag == Tag::array) return arrayMethod(e, type);
        if (type->find(callee->token.text)) {
            if (e.direct) fail(callee->token, "super cannot access an instance field");
            return indirect(e);
        }
        fail(callee->token, "unknown method '" + callee->token.text + "'");
    }
    if (callee->form != Form::name) return indirect(e);
    auto& token = callee->token;
    if (token.text == "super") {
        if (!fn || !fn->constructor || !fn->owner->type->base || fn->body->list.front()->expr.get() != &e)
            fail(token, "super() must be the first constructor statement");
        callee->binding = fn->receiver.binding;
        callee->type = fn->owner->type->base;
        e.direct = true;
        callingBase = true;
        auto result = arguments(e, *callee->type->declaration->constructor, 1);
        callingBase = false;
        return result;
    }
    if (lookup(token)) return indirect(e);
    if (token.text == "__builtin_sys" && !module.names.contains(token.text)) {
        if (e.args.size() != 3 || hasSpread(e)) fail(token, "expected __builtin_sys(id, data)");
        if (expr(e.args[1], &u64) != &u64) fail(e.args[1]->token, "SYS id must be u64");
        auto words = program.arrayOf(&u64);
        if (expr(e.args[2], words) != words) fail(e.args[2]->token, "SYS buffer must be mutable u64[]");
        e.builtin = Builtin::system;
        return &u64;
    }
    if ((token.text == "__bits" || token.text == "__float") && !module.names.contains(token.text)) {
        if (e.args.size() != 2 || hasSpread(e)) fail(token, "expected one bit-cast argument");
        auto input = token.text == "__bits" ? &number : &u64;
        if (expr(e.args[1], input) != input)
            fail(e.args[1]->token, "bit-cast input must be " + input->name);
        e.builtin = Builtin::bitCast;
        return input == &number ? &u64 : &number;
    }
    if (module.library && token.text == "__tsCanonicalKey") {
        if (e.args.size() != 2) fail(token, "expected one collection key");
        e.builtin = Builtin::canonicalKey;
        return expr(e.args[1]);
    }
    if (Ty target = primitive(token.text); target && target != &unit) {
        if (e.args.size() != 2) fail(token, "expected one conversion argument");
        auto from = expr(e.args[1]);
        if (from == &unit || target->managed() || ((from->managed() || from->missing) && target != &boolean))
            fail(token, "unsupported conversion");
        return target;
    }
    auto found = module.names.find(token.text);
    if (found == module.names.end()) fail(token, "unknown function '" + token.text + "'");
    auto target = found->second;
    if (!target->generics.empty()) {
        Types actual;
        if (e.typeArguments.empty()) {
            pack(e, *target, 1);
            actual = program.infer(*target->module, target->generics, target->params, e.args, 1, e.token,
                                   [&](const E& arg) { return expr(arg); });
        } else
            for (auto& explicitType : e.typeArguments)
                actual.push_back(program.resolve(module, explicitType));
        target = &program.instantiate(*target, std::move(actual), e.token);
    }
    return arguments(e, *target, 1);
}

Ty Checker::arguments(Expression& e, Function& target, std::size_t first) {
    pack(e, target, first);
    while (e.args.size() < target.params.size() + first && target.params[e.args.size() - first].optional) {
        auto at = e.token;
        at.text = "undefined";
        e.args.push_back(std::make_shared<Expression>(Form::missing, at, std::vector<E>{}));
    }
    if (target.params.size() + first != e.args.size()) fail(e.token, "wrong number of arguments");
    for (std::size_t i = 0; i < target.params.size(); ++i) {
        auto type = target.params[i].declared;
        auto arg = e.args[i + first];
        assignable(transfer(arg, type), type, arg->token);
    }
    e.callee = &target;
    if (target.body && !target.annotation && !target.constructor && target.state != Function::done)
        Checker(program, *target.module, &target, depth + 1).function();
    return target.result;
}

} // namespace advcc::ts
