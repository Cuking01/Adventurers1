#include "program.hpp"

#include <algorithm>

namespace advcc::ts {
Ty primitive(std::string_view name) {
    for (Ty type : {&unit, &number, &i64, &u64, &boolean, &stringType, &nullType, &undefinedType})
        if (type->name == name) return type;
    return nullptr;
}

namespace {
bool matching(const Function& a, const Function& b) {
    if (a.result != b.result || !a.result) return false;
    return std::ranges::equal(a.params, b.params,
                              [](const auto& x, const auto& y) { return x.declared == y.declared; });
}
} // namespace

bool compatible(Ty src, Ty dest) {
    if (src == dest || (integer(src) && dest == &number)) return true;
    if (src->missing & ~dest->missing) return false;
    if (src->tag == Tag::missing) return true;
    if (dest->tag == Tag::optional) return compatible(definite(src), dest->element);
    if (src->tag == Tag::array && dest->tag == Tag::array && dest->readOnly) {
        auto from = src->element, to = dest->element;
        if (from == to) return true;
        if ((from->tag == Tag::record || from->tag == Tag::shape) &&
            (to->tag == Tag::record || to->tag == Tag::shape))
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
        if (!actual || actual->type != expected.type || (actual->immutable && !expected.immutable))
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

Ty Program::functionOf(std::vector<Ty> parameters, Ty result) {
    for (auto& t : types)
        if (t.tag == Tag::callable && t.parameters == parameters && t.element == result) return &t;
    auto& t = types.emplace_back(Type{Tag::callable, ir::Type::pointer, "(", result});
    t.parameters = std::move(parameters);
    for (auto p : t.parameters) {
        if (t.name != "(") t.name += ", ";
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
    fail(at, "unsupported union of '" + a->name + "' and '" + b->name + "'");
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

Ty Program::literal(std::vector<Field> fields) {
    for (auto& t : types)
        if (t.tag == Tag::record && !t.declaration &&
            std::ranges::equal(t.fields, fields, [](const auto& a, const auto& b) {
                return a.name == b.name && a.type == b.type;
            }))
            return &t;
    auto& type = types.emplace_back(Type{Tag::record, ir::Type::pointer, "{"});
    type.fields = std::move(fields);
    for (auto& field : type.fields) {
        if (type.cells) type.name += ", ";
        type.name += field.name + ": " + field.type->name;
        field.offset = type.cells;
        type.cells += field.type->width();
    }
    type.name += "}";
    return &type;
}

Ty Program::resolve(Module& module, const TypeName& name) {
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
            parameters.push_back(param);
        }
        return functionOf(std::move(parameters), resolve(module, name.args.back()));
    }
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
    fail(name.name, "unknown type '" + name.name.text + "'");
}

void Program::declare(Record& record, unsigned depth) {
    if (record.state == Record::done) return;
    if (record.state == Record::active) fail(record.name, "cyclic inheritance");
    if (depth > 96) fail(record.name, "inheritance depth limit exceeded");
    record.state = Record::active;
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
        type.cells += shape ? 1 : field.type->width();
        type.fields.push_back(std::move(field));
    };
    if (!shape) type.cells = 1; // shared vtable pointer, even in a base with no methods
    for (auto& base : record.bases) {
        auto it = record.module->types.find(base.text);
        if (it == record.module->types.end()) fail(base, "unknown base '" + base.text + "'");
        if (shape != it->second->isInterface) fail(base, "incompatible base type");
        declare(*it->second, depth + 1);
        Ty parent = it->second->type;
        if (!shape) type.base = parent;
        if (record.inheritConstructor) {
            // Forward resolved types verbatim. The base class's module may
            // not export all of the type names in its constructor signature.
            auto& target = *record.constructor;
            for (const auto& parameter : parent->declaration->constructor->params) {
                auto name = target.name;
                name.text = "$super#" + std::to_string(target.params.size());
                target.params.push_back({name, {}, nullptr, false, nullptr, parameter.declared});
                target.body->list.front()->expr->args.push_back(
                    std::make_shared<Expression>(Form::name, name, std::vector<E>{}));
            }
        }
        for (auto& field : parent->fields)
            add(base, field);
        for (auto method : parent->methods) {
            auto i = type.method(method->name.text);
            if (i == none)
                type.methods.push_back(method);
            else if (!matching(*type.methods[i], *method))
                fail(base, "incompatible inherited method");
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
        add(var.name, {var.name.text, t, var.immutable, 0, var.optional});
    }
    for (auto method : record.methods) {
        if (type.find(method->name.text)) fail(method->name, "member name already used");
        auto slot = type.method(method->name.text);
        if (slot == none) {
            if (method->override_) fail(method->name, "no method to override");
            type.methods.push_back(method);
        } else {
            type.methods[slot]->overridden = true;
            type.methods[slot] = method;
        }
    }
    record.state = Record::done;
}

void Program::checkContracts(Record& record) {
    auto& type = *record.type;
    for (const auto& base : record.bases) {
        auto parent = record.module->types.at(base.text)->type;
        for (auto method : parent->methods) {
            auto& replacement = *type.methods[type.method(method->name.text)];
            if (!matching(*method, replacement)) fail(replacement.name, "override signature mismatch");
        }
    }
    for (auto& name : record.contracts) {
        auto it = record.module->types.find(name.text);
        if (it == record.module->types.end() || !it->second->isInterface) fail(name, "expected an interface");
        assignable(&type, it->second->type, name);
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
