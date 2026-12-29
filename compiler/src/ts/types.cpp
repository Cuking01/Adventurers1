#include "program.hpp"

#include <algorithm>

namespace advcc::ts {
Ty primitive(std::string_view name) {
    for (Ty type : {&unit, &number, &i64, &u64, &boolean})
        if (type->name == name) return type;
    return nullptr;
}

bool compatible(Ty src, Ty dest) {
    if (src == dest || (integer(src) && dest == &number)) return true;
    if (dest->tag != Tag::shape || (src->tag != Tag::shape && src->tag != Tag::record)) return false;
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

Ty Program::arrayOf(Ty element) {
    for (auto& t : types)
        if (t.tag == Tag::array && t.element == element) return &t;
    return &types.emplace_back(Type{Tag::array, ir::Type::pointer, element->name + "[]", element});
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
    if (name.args.empty()) {
        if (auto t = primitive(name.name.text)) return t;
        if (auto it = module.types.find(name.name.text); it != module.types.end()) return it->second->type;
    } else if (name.name.text == "Array" && name.args.size() == 1) {
        auto element = resolve(module, name.args.front());
        if (element == &unit) fail(name.name, "array element cannot be void");
        return arrayOf(element);
    }
    fail(name.name, "unknown type '" + name.name.text + "'");
}

void Program::declare(Record& record) {
    if (record.state == Record::done) return;
    if (record.state == Record::active) fail(record.name, "cyclic interface inheritance");
    record.state = Record::active;
    Type& type = *record.type;
    auto add = [&](const Token& at, Field field) {
        if (auto prev = type.find(field.name)) {
            if (prev->type != field.type || prev->immutable != field.immutable)
                fail(at, "incompatible inherited member '" + field.name + "'");
            return;
        }
        field.offset = type.cells++;
        type.fields.push_back(std::move(field));
    };
    for (auto& base : record.bases) {
        auto it = record.module->types.find(base.text);
        if (it == record.module->types.end()) fail(base, "unknown base '" + base.text + "'");
        declare(*it->second);
        for (auto& field : it->second->type->fields)
            add(base, field);
    }
    for (auto& var : record.fields) {
        Ty t = resolve(*record.module, var.annotation);
        if (t == &unit) fail(var.name, "field cannot have type void");
        add(var.name, {var.name.text, t, var.immutable, 0});
    }
    record.state = Record::done;
}

} // namespace advcc::ts
