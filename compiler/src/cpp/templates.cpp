#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
Token eof(const Token& last) {
    return {TokenKind::end, {}, last.location};
}
} // namespace

void Parser::closeAngle() {
    if (at(">>")) {
        // The other '>' is still visible to the enclosing specialization.
        tokens[pos].text = ">";
        ++tokens[pos].location.column;
    } else
        expect(">");
}

TemplateArgument Parser::templateArgument() {
    if (startsType()) return {typeId()};
    auto save = std::exchange(angle, true);
    auto value = evaluateConstant(unit, expr(2));
    angle = save;
    if (!value.type->integral() && value.type->tag != Tag::Enum)
        fail(peek(), "expected an integral template argument");
    return {value.type, value.bits};
}

std::vector<TemplateArgument> Parser::templateArguments() {
    expect("<");
    std::vector<TemplateArgument> args;
    if (!at(">") && !at(">>")) {
        do {
            args.push_back(templateArgument());
        } while (eat(","));
    }
    closeAngle();
    return args;
}

// Store the definition, including the lexical context, and parse a typed body
// for each concrete specialization. No dependent AST is needed by the backend.
void Parser::templateDeclaration() {
    auto start = expect("template");
    expect("<");
    Pattern decl;
    decl.context = names;
    decl.space = space;
    if (at(">")) fail(start, "explicit template specialization is not supported here");
    do {
        Ty type = nullptr;
        if (!eat("class") && !eat("typename")) {
            type = specifier();
            if (!type->integral() && type->tag != Tag::Auto && type->tag != Tag::Enum)
                fail(start, "only integral template parameters are supported");
        }
        auto param = identifier();
        if (std::ranges::any_of(decl.parameters, [&](auto& p) { return p.name.text == param.text; }))
            fail(param, "duplicate template parameter");
        auto& slot = decl.parameters.emplace_back(param, type);
        if (eat("=")) {
            int nesting = 0;
            while (nesting || (!at(",") && !at(">") && !at(">>"))) {
                if (at(">>") && nesting == 1) {
                    auto token = peek();
                    token.text = ">";
                    slot.fallback.push_back(token);
                    closeAngle();
                    --nesting;
                    break;
                }
                if (at("<") || at("(")) ++nesting;
                if (at(">") || at(")")) --nesting;
                if (at(">>")) nesting -= 2;
                if (nesting < 0) fail(peek(), "unbalanced template default");
                slot.fallback.push_back(take());
            }
            slot.fallback.push_back(eof(param));
        }
    } while (eat(","));
    closeAngle();
    auto first = pos;
    decl.record = at("struct") || at("class");
    if (decl.record) {
        take();
        decl.name = identifier();
        while (!at("{")) {
            if (at(";")) fail(start, "template definition required");
            take();
        }
    } else {
        while (!at("(")) {
            if (at(";") || at("{")) fail(start, "expected function template");
            take();
        }
        if (pos == first || tokens[pos - 1].kind != TokenKind::identifier)
            fail(start, "expected a function template name");
        decl.name = tokens[pos - 1];
        take();
        if (!eat(")")) {
            do {
                int nesting = 0;
                bool defaulted = false;
                auto& formal = decl.formals.emplace_back();
                while (nesting || (!at(")") && !at(","))) {
                    if (!nesting && at("=")) defaulted = true;
                    if (at("(") || at("[") || at("<") || at("{")) ++nesting;
                    if (at(")") || at("]") || at(">") || at("}")) --nesting;
                    if (at(">>")) nesting -= 2;
                    if (nesting < 0) fail(peek(), "unbalanced parameter declaration");
                    auto token = take();
                    if (!defaulted) formal.push_back(std::move(token));
                }
                if (formal.empty()) fail(peek(), "empty template function parameter");
                if (!defaulted) decl.required = decl.formals.size();
            } while (eat(","));
            expect(")");
        }
        while (!at("{")) {
            if (at(";")) fail(start, "template function requires a definition");
            take();
        }
    }
    expect("{");
    unsigned braces = 1;
    while (braces) {
        if (end()) fail(start, "unterminated template");
        auto token = take();
        if (token.text == "{") ++braces;
        if (token.text == "}") --braces;
    }
    if (decl.record) expect(";");
    decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    decl.tokens.push_back(eof(start));
    auto key = decl.name.text = space + decl.name.text;
    unit.names.insert(key);
    if (decl.record) {
        if (!unit.classTemplates.emplace(key, std::move(decl)).second)
            fail(start, "redefinition of class template");
    } else {
        unit.functionTemplates[key].push_back(std::move(decl));
    }
}

void Parser::bindParameters(const Pattern& decl, const Instance& args) {
    space = decl.space;
    names = decl.context;
    auto& scope = names.emplace_back();
    for (std::size_t i = 0; i < args.arguments.size(); ++i) {
        const auto& param = decl.parameters[i];
        const auto& arg = args.arguments[i];
        if (arg.value) {
            auto key = args.name + "::" + param.name.text;
            unit.constants[key] = {arg.type, *arg.value};
            scope.imports[param.name.text] = key;
        } else
            scope.aliases[param.name.text] = arg.type;
    }
}

Instance& Parser::instantiate(Unit& unit, Pattern& decl, std::vector<TemplateArgument> arguments) {
    if (arguments.size() > decl.parameters.size()) fail(decl.name, "too many template arguments");
    struct Guard {
        Unit& unit;
        ~Guard() { --unit.templateDepth; }
    } guard{unit};
    if (++unit.templateDepth > 64) fail(decl.name, "template recursion limit exceeded");

    Instance item{{}, decl.name.text + "$" + std::to_string(unit.instanceCount)};
    for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
        auto& param = decl.parameters[i];
        TemplateArgument arg;
        if (i < arguments.size() && arguments[i].type) {
            arg = arguments[i];
        } else {
            if (param.fallback.empty()) fail(param.name, "missing template argument");
            Parser defaults(unit, param.fallback);
            defaults.bindParameters(decl, item);
            arg = defaults.templateArgument();
            if (!defaults.end()) fail(defaults.peek(), "unexpected template default suffix");
        }
        if (bool(param.valueType) != arg.value.has_value()) fail(param.name, "wrong template argument kind");
        if (arg.value && param.valueType->tag != Tag::Auto) {
            auto converted = castConstant(unit.types, param.name, {arg.type, *arg.value}, param.valueType);
            arg = {converted.type, converted.bits};
        }
        item.arguments.push_back(arg);
    }
    for (auto& existing : decl.instances)
        if (existing.arguments == item.arguments) return existing;
    if (unit.instanceCount >= 4096) fail(decl.name, "template instance limit exceeded");
    item.name = decl.name.text + "$" + std::to_string(unit.instanceCount++);
    auto& result = decl.instances.emplace_back(std::move(item));
    Parser parser(unit, decl.tokens);
    parser.pattern = &decl;
    parser.instance = &result;
    parser.bindParameters(decl, result);
    parser.global();
    if (!parser.end()) fail(parser.peek(), "unexpected tokens in template definition");
    return result;
}

Ty Parser::specializeClass(const Token& name) {
    auto& decl = unit.classTemplates.at(resolveName(name.text));
    auto& result = instantiate(unit, decl, templateArguments());
    if (!result.type) fail(name, "recursive incomplete specialization");
    return result.type;
}

} // namespace advcc::cpp
