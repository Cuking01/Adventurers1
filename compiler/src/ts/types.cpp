#include "program.hpp"

#include <algorithm>

namespace advcc::ts {
std::string_view typeName(Ty t) {
    if (numeric(t)) return "number";
    if (stringLike(t)) return "string";
    if (t == &boolean) return "boolean";
    if (t == &undefinedType || t == &unit) return "undefined";
    if (t->tag == Tag::callable) return "function";
    return "object";
}

Ty alternative(Ty src, Ty sum) {
    auto& types = sum->arms;
    if (std::ranges::find(types, src) != types.end()) return src;
    for (auto t : types)
        if (compatible(src, t)) return t;
    return nullptr;
}
Ty primitive(std::string_view name) {
    for (Ty type : {&unit, &number, &i64, &u64, &boolean, &stringType, &nullType, &undefinedType})
        if (type->name == name) return type;
    return nullptr;
}

namespace {
// Reads through an alias and calls through a shared slot have no place
// to run a conversion. Keep both the physical representation and the
// interpretation of each cell. Equal width alone is not enough: two
// unrelated interface tables or an unboxed pointer and a union differ.
bool directlyAssignable(Ty from, Ty to) {
    if (!from || !to) return false;
    if (from == to) return true;
    if (from->abi != to->abi || from->width() != to->width() || (from->missing & ~to->missing)) return false;
    if (from->tag == Tag::missing) return true;
    if (to->tag == Tag::optional) return directlyAssignable(definite(from), to->element);
    if (from->tag == Tag::literal && to == &stringType) return true;
    if (from->tag != to->tag) return false;
    switch (to->tag) {
    case Tag::record:
        for (Ty parent = from->base; parent; parent = parent->base)
            if (parent == to) return true;
        return false;
    case Tag::sum:
        return std::ranges::all_of(
            from->arms, [&](Ty arm) { return std::ranges::find(to->arms, arm) != to->arms.end(); });
    case Tag::array:
        return to->readOnly && directlyAssignable(from->element, to->element);
    case Tag::tuple:
        return to->readOnly && std::ranges::equal(from->parameters, to->parameters, directlyAssignable);
    case Tag::callable:
        return from->minimum <= to->minimum && from->variadic == to->variadic &&
               directlyAssignable(from->element, to->element) &&
               std::ranges::equal(to->parameters, from->parameters, directlyAssignable);
    default:
        return false;
    }
}

bool matching(const Function& implementation, const Function& expected) {
    if (implementation.getter != expected.getter || implementation.visibility > expected.visibility ||
        implementation.variadic() != expected.variadic() || implementation.minimum() > expected.minimum() ||
        !directlyAssignable(implementation.result, expected.result))
        return false;
    // A bool-returning override is insufficient for a predicate. Both
    // branches are used by flow analysis, including after an early return.
    if (expected.predicateType &&
        (!implementation.predicateType || implementation.guardIndex != expected.guardIndex ||
         implementation.params[implementation.guardIndex].declared != expected.params[expected.guardIndex].declared ||
         implementation.accepted != expected.accepted || implementation.rejected != expected.rejected))
        return false;
    return std::ranges::equal(expected.params, implementation.params, [](const auto& x, const auto& y) {
        return directlyAssignable(x.declared, y.declared);
    });
}
} // namespace

bool compatible(Ty src, Ty dest) {
    if (src == dest || (integer(src) && dest == &number)) return true;
    if (src->tag == Tag::literal && dest == &stringType) return true;
    if (src->missing & ~dest->missing) return false;
    if (src->tag == Tag::missing) return true;
    if (dest->tag == Tag::optional) return compatible(definite(src), dest->element);
    if (dest->tag == Tag::callable || dest->tag == Tag::tuple) return directlyAssignable(src, dest);
    if (dest->tag == Tag::sum) {
        if (src->tag != Tag::sum) return alternative(src, dest) != nullptr;
        return directlyAssignable(src, dest);
    }
    if (src->tag == Tag::array && dest->tag == Tag::array && dest->readOnly) {
        auto from = src->element, to = dest->element;
        if (directlyAssignable(from, to)) return true;
        if ((definite(from)->tag == Tag::record || definite(from)->tag == Tag::shape) &&
            definite(to)->tag == Tag::shape)
            return compatible(from, to);
        return false;
    }
    for (Ty t = src->base; t; t = t->base)
        if (t == dest) return true;
    if (dest->tag != Tag::shape || (src->tag != Tag::shape && src->tag != Tag::record)) return false;
    for (auto expected : dest->methods) {
        auto index = src->method(expected->name.text);
        if (index == none || !matching(*src->methods[index], *expected)) return false;
    }
    for (auto& expected : dest->fields) {
        auto actual = src->find(expected.name);
        // An alias through a writable field can store as well as read.
        if (!actual || actual->restricted()) return false;
        if (expected.immutable) {
            if (!directlyAssignable(actual->type, expected.type)) return false;
        } else if (actual->immutable || actual->type != expected.type)
            return false;
    }
    return true;
}

void assignable(Ty src, Ty dest, const Token& at) {
    if (!compatible(src, dest)) fail(at, "cannot assign '" + src->name + "' to '" + dest->name + "'");
}

Ty Program::arrayOf(Ty element, bool readOnly) {
    for (auto& t : types)
        if (t.tag == Tag::array && t.element == element && t.readOnly == readOnly) return &t;
    auto name = readOnly ? "ReadonlyArray<" + element->name + ">" : element->name + "[]";
    auto& type = types.emplace_back(Type{Tag::array, ir::Type::pointer, std::move(name), element});
    type.readOnly = readOnly;
    return &type;
}

Ty Program::tupleOf(Types elements, bool readOnly, const Token& at) {
    for (auto& type : types)
        if (type.tag == Tag::tuple && type.parameters == elements && type.readOnly == readOnly) return &type;
    auto& type = types.emplace_back(Type{Tag::tuple, ir::Type::pointer, readOnly ? "readonly [" : "["});
    type.readOnly = readOnly;
    type.parameters = std::move(elements);
    for (auto member : type.parameters) {
        if (member == &unit) fail(at, "tuple field cannot be void");
        if (!type.fields.empty()) type.name += ", ";
        type.name += member->name;
        type.fields.push_back({std::to_string(type.fields.size()), member, readOnly, type.cells});
        type.fields.back().ordinal = ++fieldCount;
        type.cells += member->width();
    }
    type.name += "]";
    return &type;
}

Ty Program::functionOf(std::vector<Ty> parameters, Ty result, Id minimum, bool variadic) {
    if (minimum == none) minimum = Id(parameters.size()) - Id(variadic);
    for (auto& t : types)
        if (t.tag == Tag::callable && t.parameters == parameters && t.element == result &&
            t.minimum == minimum && t.variadic == variadic)
            return &t;
    auto& t = types.emplace_back(Type{Tag::callable, ir::Type::pointer, "(", result});
    t.parameters = std::move(parameters);
    t.minimum = minimum;
    t.variadic = variadic;
    for (auto& p : t.parameters) {
        if (t.name != "(") t.name += ", ";
        if (variadic && &p == &t.parameters.back()) t.name += "...";
        t.name += p->name;
    }
    t.name += ") => " + result->name;
    return &t;
}

Ty Program::optional(Ty value, unsigned flags) {
    if (!flags) return value;
    flags |= value->missing;
    if (value->tag == Tag::missing) return missingOnly(flags);
    value = definite(value);
    for (auto& t : types)
        if (t.tag == Tag::optional && t.element == value && t.missing == flags) return &t;
    auto name = value->name;
    if (flags & hasNull) name += " | null";
    if (flags & hasUndefined) name += " | undefined";
    auto& type = types.emplace_back(Type{Tag::optional, value->abi, std::move(name), value});
    type.missing = flags;
    return &type;
}

Ty Program::combine(Ty a, Ty b, const Token& at) {
    if (a == b) return a;
    if (a == &unit || b == &unit) fail(at, "void cannot be a union component");
    if (a->tag == Tag::missing) return optional(b, a->missing);
    if (b->tag == Tag::missing) return optional(a, b->missing);
    if (definite(a) == definite(b)) return optional(definite(a), a->missing | b->missing);
    auto flags = a->missing | b->missing;
    std::vector<Ty> variants;
    auto add = [&](Ty type) {
        if (std::ranges::find(variants, type) == variants.end()) variants.push_back(type);
    };
    for (auto type : {definite(a), definite(b)}) {
        if (type->tag == Tag::sum) {
            for (auto variant : type->arms)
                add(variant);
        } else
            add(type);
    }
    if (variants.size() > 64) fail(at, "too many union alternatives");
    for (auto& type : types)
        if (type.tag == Tag::sum && std::ranges::is_permutation(type.arms, variants))
            return optional(&type, flags);
    auto& sum = types.emplace_back(Type{Tag::sum, ir::Type::pointer, ""});
    sum.arms = std::move(variants);
    for (auto part : sum.arms) {
        if (!sum.name.empty()) sum.name += " | ";
        sum.name += part->name;
    }
    return optional(&sum, flags);
}

Ty Program::stringLiteral(const Token& token) {
    auto content = decodeString(token);
    for (auto& type : types)
        if (type.tag == Tag::literal && type.text == content) return &type;
    auto& type = types.emplace_back(Type{Tag::literal, ir::Type::pointer, token.text});
    type.text = std::move(content);
    return &type;
}

Ty Program::resolve(Alias& alias) {
    if (alias.type) return alias.type;
    if (alias.resolving) fail(alias.name, "cyclic type alias");
    if (++aliasDepth > 96) fail(alias.name, "type alias depth limit exceeded");
    alias.resolving = true;
    alias.type = resolve(*alias.module, alias.definition);
    alias.resolving = false;
    --aliasDepth;
    return alias.type;
}

Ty Program::literal(std::vector<Field> fields, bool shape) {
    auto tag = shape ? Tag::shape : Tag::record;
    for (auto& t : types)
        if (t.tag == tag && !t.declaration &&
            std::ranges::equal(t.fields, fields, [](const auto& a, const auto& b) {
                return a.name == b.name && a.type == b.type && a.immutable == b.immutable &&
                       a.optional == b.optional;
            }))
            return &t;
    auto& type = types.emplace_back(Type{tag, ir::Type::pointer, "{"});
    type.fields = std::move(fields);
    for (auto& field : type.fields) {
        if (type.cells) type.name += ", ";
        if (field.immutable) type.name += "readonly ";
        type.name += field.name + ": " + field.type->name;
        field.offset = type.cells;
        field.ordinal = ++fieldCount;
        type.cells += shape ? 1 : field.type->width();
    }
    type.name += "}";
    return &type;
}

Ty Program::resolve(Module& module, const TypeName& name) {
    if (name.concrete) return name.concrete;
    if (name.name.kind == TokenKind::string && name.args.empty()) return stringLiteral(name.name);
    if (name.name.text == "|") {
        Ty result = nullptr;
        for (const auto& member : name.args) {
            auto item = resolve(module, member);
            result = result ? combine(result, item, name.name) : item;
        }
        return result;
    }
    if (name.name.text == "=>") {
        std::vector<Ty> parameters;
        for (std::size_t i = 0; i + 1 < name.args.size(); ++i) {
            auto param = resolve(module, name.args[i]);
            if (param == &unit) fail(name.name, "parameter cannot have type void");
            if (name.variadic && i + 2 == name.args.size()) {
                if (param->tag != Tag::array) fail(name.name, "rest parameter requires an array type");
            } else if (i >= name.minimum)
                param = optional(param, hasUndefined);
            parameters.push_back(param);
        }
        return functionOf(std::move(parameters), resolve(module, name.args.back()), name.minimum,
                          name.variadic);
    }
    auto args = [&] {
        Types actual;
        for (auto& argument : name.args)
            actual.push_back(resolve(module, argument));
        return actual;
    };
    if (name.name.text == "$tuple" || name.name.text == "$readonlyTuple")
        return tupleOf(args(), name.name.text == "$readonlyTuple", name.name);
    if (auto it = module.aliases.find(name.name.text);
        it != module.aliases.end() && !it->second->generics.empty())
        return instantiate(*it->second, args(), name.name);
    if (auto it = module.types.find(name.name.text);
        it != module.types.end() && !it->second->generics.empty())
        return instantiate(*it->second, args(), name.name);
    if (name.args.empty()) {
        if (auto t = primitive(name.name.text)) return t;
        if (auto it = module.aliases.find(name.name.text); it != module.aliases.end())
            return resolve(*it->second);
        if (auto it = module.types.find(name.name.text); it != module.types.end()) return it->second->type;
    } else if ((name.name.text == "Array" || name.name.text == "ReadonlyArray") && name.args.size() == 1) {
        auto element = resolve(module, name.args.front());
        if (element == &unit) fail(name.name, "array element cannot be void");
        return arrayOf(element, name.name.text == "ReadonlyArray");
    }
    if (!module.aliases.contains(name.name.text) && !module.types.contains(name.name.text))
        if (auto type = utility(module, name)) return type;
    fail(name.name, "unknown type '" + name.name.text + "'");
}

void Program::declare(Record& record, unsigned depth) {
    if (record.state == Record::done) return;
    if (record.state == Record::active) fail(record.name, "cyclic inheritance");
    if (depth > 96) fail(record.name, "inheritance depth limit exceeded");
    record.state = Record::active;
    if (record.constructor) signature(*record.constructor);
    for (auto method : record.methods)
        signature(*method);
    for (auto& contract : record.contracts)
        resolve(*record.module, contract);
    Type& type = *record.type;
    bool shape = record.isInterface;
    auto add = [&](const Token& at, Field field) {
        if (auto prev = type.find(field.name)) {
            if (!shape || prev->type != field.type || prev->immutable != field.immutable)
                fail(at, "duplicate or incompatible member '" + field.name + "'");
            return;
        }
        if (type.method(field.name) != none) fail(at, "name already used by a method");
        field.offset = type.cells;
        field.ordinal = ++fieldCount;
        type.cells += shape ? 1 : field.type->width();
        type.fields.push_back(std::move(field));
    };
    if (!shape) type.cells = 1; // shared vtable pointer, even in a base with no methods
    for (auto& base : record.bases) {
        if (!shape) {
            if (record.module->typeOnlyClasses.contains(base.name.text))
                fail(base.name, "cannot extend a type-only import");
            if (base.concrete || !record.module->types.contains(base.name.text))
                fail(base.name, "extends requires a class constructor");
        }
        Ty parent = resolve(*record.module, base);
        if (shape ? parent->tag != Tag::shape : (!parent->declaration || parent->declaration->isInterface))
            fail(base.name, "incompatible base type");
        if (parent->declaration) declare(*parent->declaration, depth + 1);
        if (!shape) {
            type.base = parent;
            if (parent->declaration->constructor->visibility == Visibility::private_)
                fail(base.name, "cannot extend a class with a private constructor");
        }
        if (record.inheritConstructor) {
            // Forward resolved types verbatim. The base class's module may
            // not export all of the type names in its constructor signature.
            auto& target = *record.constructor;
            target.visibility = parent->declaration->constructor->visibility;
            for (const auto& parameter : parent->declaration->constructor->params) {
                auto name = target.name;
                name.text = "$super#" + std::to_string(target.params.size());
                target.params.push_back({name, {}, nullptr, false, nullptr, parameter.declared});
                target.params.back().optional = parameter.optional;
                target.params.back().rest = parameter.rest;
                if (parameter.rest) target.body->list.front()->expr->packed = true;
                target.body->list.front()->expr->args.push_back(
                    std::make_shared<Expression>(Form::name, name, std::vector<E>{}));
            }
        }
        for (auto& field : parent->fields)
            add(base.name, field);
        for (auto method : parent->methods) {
            if (type.find(method->name.text)) fail(base.name, "inherited method conflicts with a field");
            auto i = type.method(method->name.text);
            if (i == none)
                type.methods.push_back(method);
            else if (!matching(*type.methods[i], *method) || !matching(*method, *type.methods[i]))
                fail(base.name, "incompatible inherited method");
        }
    }
    for (auto& var : record.fields) {
        Ty t = nullptr;
        if (var.annotation)
            t = resolve(*record.module, var.annotation);
        else if (var.value) {
            if (var.value->form == Form::number) t = &number;
            if (var.value->form == Form::boolean) t = &boolean;
            if (var.value->form == Form::string) t = &stringType;
        }
        if (!t || t == &unit) fail(var.name, "field requires a type");
        if (var.optional) t = optional(t, hasUndefined);
        add(var.name, {var.name.text, t, var.immutable, 0, var.optional, var.visibility, &record});
    }
    for (auto method : record.methods) {
        if (type.find(method->name.text)) fail(method->name, "member name already used");
        auto slot = type.method(method->name.text);
        if (slot == none) {
            if (method->override_) fail(method->name, "no method to override");
            type.methods.push_back(method);
        } else {
            if (type.methods[slot]->visibility == Visibility::private_)
                fail(method->name, "cannot override a private method");
            type.methods[slot]->overridden = true;
            type.methods[slot] = method;
        }
    }
    record.state = Record::done;
}

void Program::checkContracts(Record& record) {
    auto& type = *record.type;
    if (record.isInterface)
        for (auto fn : record.methods)
            if (fn->predicateType)
                assignable(fn->accepted, fn->params[fn->guardIndex].declared, fn->predicateType.name);
    for (const auto& base : record.bases) {
        auto parent = resolve(*record.module, base);
        for (auto method : parent->methods) {
            auto& replacement = *type.methods[type.method(method->name.text)];
            if (!matching(replacement, *method)) fail(replacement.name, "override signature mismatch");
        }
    }
    for (auto& name : record.contracts) {
        auto expected = resolve(*record.module, name);
        if (expected->tag != Tag::shape) fail(name.name, "expected an interface");
        assignable(&type, expected, name.name);
    }
    // Require an unconditional write for non-nullable object fields. Reads
    // through constructor callbacks are also guarded at run time.
    if (record.isInterface) return;
    for (const auto& var : record.fields) {
        auto* field = type.find(var.name.text);
        if (var.value || field->type->zeroable()) continue;
        bool initialized = false;
        for (auto& stmt : record.constructor->body->list) {
            if (stmt->form == Stmt::return_) break;
            if (stmt->form != Stmt::expression || stmt->expr->form != Form::assign) continue;
            auto& left = stmt->expr->args[0];
            if (left->field == field && left->args[0]->token.text == "this") initialized = true;
        }
        if (!initialized) fail(var.name, "object field requires an initializer or unconditional assignment");
    }
}

} // namespace advcc::ts
