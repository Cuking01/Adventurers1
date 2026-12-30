#include "checker.hpp"

#include <set>

namespace advcc::ts {
Ty Checker::assertion(Expression& e) {
    auto& source = e.args[0];
    if (e.token.text == "as" && e.annotation.name.text == "const" && e.annotation.args.empty()) {
        bool literal = source->form == Form::number || source->form == Form::boolean ||
                       source->form == Form::string || source->form == Form::array ||
                       source->form == Form::object;
        bool signedLiteral = source->form == Form::unary &&
                             (source->token.text == "-" || source->token.text == "+") &&
                             source->args[0]->form == Form::number;
        if (!literal && !signedLiteral) fail(e.token, "const assertion requires a literal");
        source->frozen = true;
        return expr(source);
    }
    auto expected = program.resolve(module, e.annotation);
    auto actual = expr(source, expected);
    assignable(actual, expected, e.token);
    if (e.token.text != "satisfies") return expected;
    if (source->form == Form::object && expected->tag == Tag::shape) {
        for (auto& key : source->keys)
            if (key.text != "..." && !expected->find(key.text))
                fail(key, "excess property '" + key.text + "'");
    }
    return actual;
}

Ty Checker::object(Expression& e, Ty hint) {
    auto& args = e.args;
    if (hint && hint->tag == Tag::sum) {
        for (auto variant : hint->arms) {
            if (variant->tag != Tag::shape) continue;
            bool matches = true;
            for (auto& field : variant->fields) {
                auto it = std::ranges::find(e.keys, field.name, &Token::text);
                if (it == e.keys.end()) {
                    if (!field.optional) matches = false;
                    continue;
                }
                auto arg = args[it - e.keys.begin()];
                if (field.type->tag == Tag::literal &&
                    (arg->form != Form::string || decodeString(arg->token) != field.type->text))
                    matches = false;
            }
            if (matches) {
                hint = variant;
                break;
            }
        }
    }
    std::vector<Field> fields;
    std::map<std::string, Id> positions;
    std::set<std::string> explicitKeys;
    auto put = [&](std::string key, Ty type, Id i, bool optional = false) {
        auto [it, added] = positions.emplace(key, Id(fields.size()));
        if (added) {
            e.initializers.push_back(i);
            fields.push_back({std::move(key), type, e.frozen, 0, optional});
        } else {
            // Optional slots use undefined for both a missing property and
            // an explicit undefined. Distinguishing the two would require
            // additional presence metadata for every managed object.
            if (optional) fail(e.keys[i], "optional spread property cannot overwrite a member");
            auto& out = fields[it->second];
            out.type = type;
            out.optional = false;
            e.initializers[it->second] = i;
        }
    };
    for (Id i = 0; i < args.size(); ++i) {
        auto& key = e.keys[i];
        auto& input = args[i];
        if (input->spread) {
            auto type = expr(input);
            if (type->tag != Tag::record && type->tag != Tag::shape)
                fail(key, "object spread requires an object or interface");
            for (auto& field : type->fields)
                if (!field.restricted() && std::ranges::find(e.excluded, field.name) == e.excluded.end())
                    put(field.name, field.type, i, field.optional);
            continue;
        }
        if (!explicitKeys.insert(key.text).second) fail(key, "duplicate field");
        auto expected = hint ? hint->find(key.text) : nullptr;
        input->frozen |= e.frozen;
        auto type = expr(input, expected ? expected->type : nullptr);
        if (type == &unit) fail(key, "field cannot have type void");
        put(key.text, type, i);
    }
    if (hint) {
        for (auto& target : hint->fields) {
            auto it = positions.find(target.name);
            if (it == positions.end()) {
                if (!target.optional) continue;
                auto key = e.token;
                key.text = target.name;
                e.keys.push_back(key);
                key.text = "undefined";
                auto missing = std::make_shared<Expression>(Form::missing, key, std::vector<E>{});
                expr(missing);
                put(target.name, target.type, Id(args.size()), true);
                args.push_back(std::move(missing));
                continue;
            }
            auto i = it->second;
            auto& field = fields[i];
            assignable(field.type, target.type, e.keys[e.initializers[i]]);
            field.type = target.type;
        }
    }
    return program.literal(std::move(fields));
}

} // namespace advcc::ts
