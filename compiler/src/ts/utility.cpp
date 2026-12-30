#include "program.hpp"
#include <algorithm>
#include <charconv>

namespace advcc::ts {

// Static property names use the same UTF-8 representation as identifiers.
// String escapes are decoded and validated by the ordinary literal reader.
std::string propertyText(const std::vector<Word>& scalars) {
    std::string out;
    for (auto ch : scalars) {
        if (ch < 0x80) {
            out += char(ch);
            continue;
        }
        if (ch < 0x800)
            out += char(0xc0 | (ch >> 6));
        else {
            if (ch < 0x10000)
                out += char(0xe0 | (ch >> 12));
            else {
                out += char(0xf0 | (ch >> 18));
                out += char(0x80 | ((ch >> 12) & 0x3f));
            }
            out += char(0x80 | ((ch >> 6) & 0x3f));
        }
        out += char(0x80 | (ch & 0x3f));
    }
    return out;
}

namespace {
Token quotedKey(std::string_view key, const Token& at) {
    Token out{TokenKind::string, "\"", at.location};
    for (unsigned char ch : key) {
        if (ch < 0x20) {
            out.text += "\\x";
            out.text += "0123456789abcdef"[ch >> 4];
            out.text += "0123456789abcdef"[ch & 15];
        } else {
            if (ch == '\\' || ch == '"') out.text += '\\';
            out.text += char(ch);
        }
    }
    out.text += '"';
    return out;
}

std::vector<std::string> finiteKeys(Ty type, const Token& at) {
    std::vector<std::string> keys;
    auto add = [&](Ty item) {
        if (item->tag != Tag::literal) fail(at, "expected a finite set of string literal keys");
        keys.push_back(propertyText(item->text));
    };
    if (type->tag == Tag::sum)
        for (auto part : type->arms)
            add(part);
    else
        add(type);
    return keys;
}
} // namespace

Ty Program::utility(Module& module, const TypeName& name) {
    auto& at = name.name;
    auto& op = at.text;
    bool project = op == "Pick" || op == "Omit";
    bool filter = op == "Extract" || op == "Exclude";
    bool mapping = op == "Partial" || op == "Required" || op == "Readonly";
    bool signature = op == "Parameters" || op == "ReturnType";
    bool two = project || filter || op == "Record" || op == "$index";
    if (!mapping && !signature && !two && op != "NonNullable" && op != "$keyof") return nullptr;
    if (name.args.size() != std::size_t(two ? 2 : 1)) fail(at, "wrong number of utility type arguments");
    auto source = resolve(module, name.args[0]);
    auto requireResult = [&](Ty result) {
        if (!result) fail(at, "empty type result requires never");
        return result;
    };
    Ty result = nullptr;
    auto add = [&](Ty item) { result = result ? combine(result, item, at) : item; };
    if (op == "NonNullable") return requireResult(source->tag == Tag::missing ? nullptr : definite(source));
    if (signature) {
        if (source->tag != Tag::callable) fail(at, "utility requires a function type");
        if (op == "ReturnType") return source->element;
        if (source->variadic || source->minimum != source->parameters.size())
            fail(at, "Parameters requires a fixed arity function");
        return tupleOf(source->parameters, false, at);
    }
    if (op == "Record") {
        auto type = resolve(module, name.args[1]);
        if (type == &unit) fail(at, "field cannot have type void");
        std::vector<Field> fields;
        for (auto& key : finiteKeys(source, at))
            fields.push_back({key, type, false, 0});
        return literal(std::move(fields), true);
    }
    auto ready = [&](Ty type) {
        if (type->declaration && type->declaration->state != Record::done) declare(*type->declaration);
    };
    if (filter) {
        auto wanted = resolve(module, name.args[1]);
        ready(wanted);
        auto include = [&](Ty item) {
            ready(item);
            if (compatible(item, wanted) == (op == "Extract")) add(item);
        };
        auto type = definite(source);
        if (type->tag == Tag::sum)
            for (auto part : type->arms)
                include(part);
        else if (type->tag != Tag::missing)
            include(type);
        if (source->missing & hasNull) include(&nullType);
        if (source->missing & hasUndefined) include(&undefinedType);
        return requireResult(result);
    }
    if (op == "Readonly" && arrayLike(source))
        return source->tag == Tag::array ? arrayOf(source->element, true)
                                         : tupleOf(source->parameters, true, at);
    if (op == "$index" && arrayLike(source)) {
        auto& key = name.args[1].name;
        if (key.kind == TokenKind::number) {
            if (source->tag == Tag::array) return source->element;
            Id i = 0;
            auto end = key.text.data() + key.text.size();
            auto parse = std::from_chars(key.text.data(), end, i);
            if (parse.ec != std::errc{} || parse.ptr != end || i >= source->fields.size())
                fail(key, "expected a valid constant tuple index");
            return source->fields[i].type;
        }
        if (resolve(module, name.args[1]) != &number) fail(key, "expected a number index type");
        if (source->tag == Tag::array) return source->element;
        for (auto& field : source->fields)
            add(field.type);
        return requireResult(result);
    }
    if (source->tag != Tag::record && source->tag != Tag::shape) fail(at, "utility requires an object type");
    ready(source);
    if (op == "$keyof") {
        for (auto& field : source->fields)
            if (!field.restricted()) add(stringLiteral(quotedKey(field.name, at)));
        for (auto method : source->methods)
            if (!method->restricted()) add(stringLiteral(quotedKey(method->name.text, at)));
        return requireResult(result);
    }
    std::vector<std::string> keys;
    if (two) keys = finiteKeys(resolve(module, name.args[1]), at);
    if (op == "Pick" || op == "$index") {
        for (auto& key : keys) {
            auto field = source->find(key);
            if (!field || field->restricted()) fail(at, "no public data property '" + key + "'");
            if (op == "$index") add(field->type);
        }
        if (op == "$index") return requireResult(result);
    }
    auto selected = [&](std::string_view key) {
        return !project || (std::ranges::find(keys, key) != keys.end()) == (op == "Pick");
    };
    for (auto method : source->methods)
        if (!method->restricted() && selected(method->name.text))
            fail(at, "mapped types currently select data fields only");
    std::vector<Field> fields;
    for (auto field : source->fields) {
        if (field.restricted() || !selected(field.name)) continue;
        if (op == "Readonly") field.immutable = true;
        if (op == "Partial") {
            field.type = optional(field.type, hasUndefined);
            field.optional = true;
        }
        if (op == "Required" && field.optional) {
            if (field.type->tag == Tag::missing)
                field.type = requireResult(field.type->missing & hasNull ? &nullType : nullptr);
            else
                field.type = optional(definite(field.type), field.type->missing & hasNull);
            field.optional = false;
        }
        fields.push_back(std::move(field));
    }
    return literal(std::move(fields), true);
}
} // namespace advcc::ts
