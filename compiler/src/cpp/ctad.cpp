#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
std::string guideKey(const std::string& name) {
    return name + "$guide";
}

Token symbol(const Token& at, std::string s) {
    return {TokenKind::symbol, std::move(s), at.location};
}
} // namespace

// Lower a placeholder declaration to the equivalent construction expression.
// This keeps automatic, static, global and constexpr variables on the same path.
void Parser::deducedInitializer(Variable& var) {
    auto token = symbol(var.name, "(");
    std::vector<E> args;
    bool copy = false;
    if (auto init = var.init) {
        if (init->form == Form::list) {
            token = init->token;
            args = init->args;
            copy = init->copyList;
        } else {
            args.push_back(init);
            copy = true;
        }
    }
    var.init = unit.make(Form::construct, token, std::move(args), types.plain(var.type));
    var.init->copyList = copy;
    var.type = types.qualified(types.deduced, var.type->readOnly);
}

bool Parser::guideStart() const {
    return peek().kind == TokenKind::identifier && peek(1).text == "(" &&
           unit.classTemplates.contains(space + peek().text);
}

void Parser::guideDeclaration(Pattern guide) {
    guide.name = identifier();
    guide.deductionTarget = space + guide.name.text;
    if (!unit.classTemplates.at(guide.deductionTarget).record)
        fail(guide.name, "deduction guide requires a class template");
    guide.context = names;
    guide.space = space;
    auto first = pos;
    templateFormals(guide);
    constrain(guide, {});
    expect("->");
    if (!at(guide.name.text) || peek(1).text != "<")
        fail(peek(), "deduction guide must return its own class template");
    while (!at(";"))
        take();
    guide.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    guide.tokens.push_back({TokenKind::end, {}, take().location});
    auto key = guide.name.text = guideKey(guide.deductionTarget);
    unit.functionTemplates[key].push_back(std::move(guide));
}

// A deduction guide has a signature for overload resolution but no body,
// no IR declaration, no VM slot and no exported symbol. Parameter types
// are substituted by the same parser as a normal function template.
void Parser::instantiateGuide() {
    expect("(");
    std::vector<Variable> args;
    bool written = !pattern->implicitGuide;
    Ty result;
    if (written) {
        args = parameters();
        expect("->");
        result = typeId();
    } else {
        // Constructor templates contribute trailing guide parameters, but
        // only the class parameters identify the deduced specialization.
        auto& primary = unit.classTemplates.at(pattern->deductionTarget);
        auto arguments = instance->arguments;
        if (!primary.variadic()) arguments.resize(primary.parameters.size());
        // A losing guide must not instantiate its result's definition.
        // Enter the specialization's scope, but only complete the shell
        // on demand, e.g. when a parameter actually uses a private alias.
        result = instantiate(unit, primary, std::move(arguments), substituting, true).type;
        Scope owner(*this, result);
        args = parameters();
    }
    if (!result || result->tag != Tag::Record || unit.declaration(result).primary != pattern->deductionTarget)
        fail(pattern->name, "invalid deduction guide result");
    std::vector<Ty> signature;
    for (auto& arg : args)
        signature.push_back(arg.type);
    Token token = pattern->name;
    token.text = instance->name;
    auto& fn = unit.guides.emplace_back(token, types.function(result, signature), std::move(args));
    fn.templateInstance = !pattern->parameters.empty();
    fn.userGuide = written;
    instance->function = &fn;
}

// Collect only direct constructors and simple aggregate members. This is
// performed lazily, so an ordinary specialization never needs to scan its
// uninstantiated body looking for possible deduction candidates.
void Parser::implicitGuides(Pattern& primary) {
    auto& guides = unit.functionTemplates[guideKey(primary.name.text)];
    // A direct alias of a type parameter is still deducible. Track only
    // these identities here. Other alias declarations are resolved during
    // guide instantiation, without expanding declarators as token macros.
    std::map<std::string, std::string> parameters;
    for (const auto& param : primary.parameters)
        if (!param.valueType && !param.head) parameters.emplace(param.name.text, param.name.text);
    auto add = [&](std::vector<Token> params, Tokens head = {}) {
        Pattern guide;
        guide.name = primary.name;
        guide.name.text = guideKey(primary.name.text);
        guide.deductionTarget = primary.name.text;
        guide.context = primary.context;
        guide.space = primary.space;
        guide.parameters = primary.parameters;
        guide.leadingConstraint = primary.leadingConstraint;
        guide.constraints = primary.constraints;
        guide.implicitGuide = true;
        if (!head.empty()) {
            // The deduction engine supports one trailing parameter pack.
            // A class pack followed by a second head needs distinct packs.
            if (primary.variadic()) return;
            std::vector<Token> tokens(head.begin(), head.end());
            tokens.push_back({TokenKind::end, {}, primary.name.location});
            Parser ctor(unit, std::move(tokens));
            ctor.names = guide.context;
            ctor.space = guide.space;
            ctor.expect("template");
            ctor.expect("<");
            ctor.templateHead(guide);
            ctor.closeAngle();
        }
        params.push_back({TokenKind::end, {}, primary.name.location});
        Parser sub(unit, std::move(params));
        sub.templateFormals(guide);
        for (auto& formal : guide.formals) {
            auto i = std::size_t(!formal.empty() && formal.front().text == "const");
            if (i == formal.size()) continue;
            auto found = parameters.find(formal[i].text);
            if (found == parameters.end()) continue;
            auto ctor = std::span(guide.parameters).subspan(primary.parameters.size());
            if (std::ranges::none_of(ctor, [&](auto& param) { return param.name.text == found->first; }))
                formal[i].text = found->second;
        }
        guide.tokens = std::move(sub.tokens);
        guides.push_back(std::move(guide));
    };

    pos = 1; // class-key
    attributes();
    auto className = identifier().text;
    bool aggregate = guides.empty();
    while (!at("{")) {
        if (at(":")) aggregate = false;
        take();
    }
    take();
    std::vector<Token> fields{symbol(primary.name, "(")};
    while (!at("}")) {
        if (eat(";")) continue;
        if ((at("public") || at("private") || at("protected")) && peek(1).text == ":") {
            if (!at("public")) aggregate = false;
            pos += 2;
            continue;
        }
        if (at("using") && peek(1).kind == TokenKind::identifier && peek(2).text == "=" &&
            peek(3).kind == TokenKind::identifier && peek(4).text == ";") {
            if (auto source = parameters.find(peek(3).text); source != parameters.end())
                parameters.emplace(peek(1).text, source->second);
        }
        if (at("typedef") && peek(1).kind == TokenKind::identifier &&
            peek(2).kind == TokenKind::identifier && peek(3).text == ";") {
            if (auto source = parameters.find(peek(1).text); source != parameters.end())
                parameters.emplace(peek(2).text, source->second);
        }
        auto first = pos;
        Tokens head;
        if (at("template") && peek(1).text == "<") {
            // Scan the template-head first. Parse it only for a direct
            // constructor, never for unrelated methods or nested classes.
            TemplateNesting nesting;
            take();
            do {
                nesting.accept(take().text);
                if (!nesting.valid()) fail(peek(), "invalid constructor template-head");
            } while (!nesting.at(0));
            head = Tokens(tokens).subspan(first, pos - first);
        }
        while (at("constexpr") || at("inline") || at("explicit") || at("consteval")) {
            auto spec = take();
            if (spec.text == "explicit" && at("(")) skipParentheses();
        }
        bool constructor = at(className) && peek(1).text == "(";
        auto indexOfConstructor = pos + 1;
        if (constructor) aggregate = false;
        bool field = aggregate && head.empty() && (!primary.union_ || fields.size() == 1) && !at("static") &&
                     !at("using") && !at("friend") && !at("typedef") && !at("struct") && !at("class") &&
                     !at("union") && !at("enum") && !at("static_assert") && !at("template");
        unsigned parens = 0, braces = 0;
        auto stop = tokens.size();
        bool signature = false;
        while (!end()) {
            auto index = pos;
            const auto& op = tokens[pos].text;
            if (!braces && !parens) {
                if (op == "}") break;
                if (op == ";") {
                    stop = std::min(stop, index);
                    take();
                    break;
                }
                if (op == "=" || op == "{") stop = std::min(stop, index);
                if (op == "(" && index < stop) field = false;
            }
            ++pos;
            if (op == "(") ++parens;
            if (op == ")" && parens && !--parens && !braces && constructor && !signature) {
                signature = true;
                add({tokens.begin() + indexOfConstructor, tokens.begin() + pos}, head);
            }
            if (op == "{") ++braces;
            if (op == "}" && braces && !--braces && !parens) break;
        }
        if (pos == first) fail(peek(), "invalid class member in deduction");
        if (!field || first >= stop || stop == tokens.size()) continue;
        // The declarator is also a valid function formal. Repeat a common
        // type specifier for a simple comma-separated group of fields.
        auto begin = first;
        unsigned angle = 0;
        for (auto i = first; i < stop; ++i) {
            auto& op = tokens[i].text;
            if (op == "<") ++angle;
            if (op == ">" && angle) --angle;
            if (op == ">>" && angle) angle -= std::min(2u, angle);
            if (op != "," || angle) continue;
            if (i != begin + 2 || tokens[begin + 1].kind != TokenKind::identifier) {
                aggregate = false;
                break;
            }
            if (fields.size() > 1) fields.push_back(symbol(primary.name, ","));
            fields.push_back(tokens[first]);
            fields.push_back(tokens[i - 1]);
            begin = i + 1;
        }
        if (!aggregate || begin == stop) continue;
        if (fields.size() > 1) fields.push_back(symbol(primary.name, ","));
        if (begin != first) fields.push_back(tokens[first]);
        fields.insert(fields.end(), tokens.begin() + begin, tokens.begin() + stop);
    }
    if (aggregate && fields.size() > 1) {
        fields.push_back(symbol(primary.name, ")"));
        add(std::move(fields));
    }
}

Ty Parser::deduceClass(Unit& unit, E e, const std::vector<ArgumentType>& args) {
    auto& primary = unit.classTemplates.at(e->type->name);
    if (args.size() == 1 && args[0].type->tag == Tag::Record &&
        unit.record(args[0].type).primary == primary.name.text)
        return unit.types.plain(args[0].type);
    if (primary.tokens.empty()) fail(e->token, "cannot deduce an incomplete class template");
    if (!primary.guidesReady) {
        primary.guidesReady = true;
        Parser parser(unit, primary.tokens);
        parser.implicitGuides(primary);
    }
    Token key = e->token;
    key.text = guideKey(primary.name.text);
    if (e->token.text == "{" && !args.empty()) {
        auto sequence = [&] { return std::make_shared<const std::vector<ArgumentType>>(args); };
        if (auto guide = listOverload(unit, key, sequence)) return guide->type->sub;
    }
    auto candidates = specialize(unit, key, {}, args);
    if (candidates.empty() && args.empty() &&
        std::ranges::all_of(primary.parameters, [](auto& p) { return p.pack || !p.fallback.empty(); }))
        return instantiate(unit, primary, {}).type;
    if (candidates.empty()) fail(e->token, "cannot deduce class template '" + primary.name.text + "'");
    key.text = primary.name.text;
    return chooseOverload(unit, key, candidates, args).type->sub;
}
} // namespace advcc::cpp
