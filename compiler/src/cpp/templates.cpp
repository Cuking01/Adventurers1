#include "numeric.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
Token eof(const Token& last) {
    return {TokenKind::end, {}, last.location};
}

// Keep both nested terminators in deduction patterns. Unlike the full
// declaration, a pattern is recursively split into independent token spans.
void appendPattern(std::vector<Token>& pattern, Token token) {
    if (token.text == ">>") {
        token.text = ">";
        pattern.push_back(token);
        ++token.location.column;
    }
    pattern.push_back(std::move(token));
}

// Normalize explicit and deduced non-type arguments before looking up
// existing instances. A dependent value type refers to an earlier slot.
TemplateArgument normalizedArgument(Types& types, const TemplateParameter& param,
                                    std::span<const TemplateArgument> previous, TemplateArgument arg) {
    auto type = param.valueType;
    if (bool(type) != arg.value.has_value()) fail(param.name, "wrong template argument kind");
    if (!type) return arg;
    if (param.typeParameter) {
        type = previous[*param.typeParameter].type;
        if (!type->integral() && !type->memberPointer() && !type->functionPointer() && type->tag != Tag::Enum)
            fail(param.name,
                 "dependent template parameter requires integral type, function pointer or member pointer");
    }
    if (type->tag == Tag::Auto) return arg;
    auto converted = castConstant(types, param.name, {arg.type, *arg.value}, type);
    return {converted.type, converted.bits};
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
    auto operand = expr(2);
    angle = save;
    if (discarded) return {types.integer, 0};
    auto value = evaluateConstant(unit, operand, enclosingClass());
    if (!value.type->integral() && !value.type->memberPointer() && !value.type->functionPointer() &&
        value.type->tag != Tag::Enum && value.type != types.null)
        fail(peek(), "expected an integral, function pointer or member pointer template argument");
    return {value.type, value.bits};
}

std::vector<TemplateArgument> Parser::templateArguments() {
    expect("<");
    std::vector<TemplateArgument> args;
    if (!at(">") && !at(">>")) {
        do {
            if (!expand(PackUse::templateArgument,
                        [&](Parser& item) { args.push_back(item.templateArgument()); }))
                args.push_back(templateArgument());
        } while (eat(","));
    }
    closeAngle();
    return args;
}

// Split a partial specialization into dependent patterns. Keep the
// inner closing '>' of ">>" with its argument and leave the other for us.
std::vector<std::vector<Token>> Parser::specializationArguments() {
    expect("<");
    std::vector<std::vector<Token>> result;
    do {
        auto& part = result.emplace_back();
        int nested = 0;
        while (nested || (!at(">") && !at(">>") && !at(","))) {
            if (at(">>") && nested == 1) {
                auto token = peek();
                token.text = ">";
                part.push_back(token);
                closeAngle();
                break;
            }
            if (at("<") || at("(") || at("[")) ++nested;
            if (at(">") || at(")") || at("]")) --nested;
            if (at(">>")) nested -= 2;
            if (nested < 0) fail(peek(), "unbalanced specialization pattern");
            appendPattern(part, take());
        }
        if (part.empty()) fail(peek(), "empty specialization pattern");
    } while (eat(","));
    closeAngle();
    return result;
}

// Alias templates store just the type-id. Variable templates replay the
// original declaration so initialization and storage follow normal rules.
void Parser::valueTemplate(Pattern decl, std::size_t first) {
    auto key = decl.name.text = (decl.owner ? decl.owner->name + "::" : space) + decl.name.text;
    int depth = 0;
    while (depth || !at(";")) {
        auto tok = take();
        if (tok.text == "{") ++depth;
        if (tok.text == "}" && --depth < 0) fail(tok, "expected ';' in template declaration");
    }
    decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    auto terminator = expect(";");
    if (!decl.alias) decl.tokens.push_back(terminator);
    decl.tokens.push_back(eof(terminator));
    unit.names.insert(key);
    auto& table = decl.alias ? unit.classTemplates : unit.variableTemplates;
    if (!table.emplace(key, std::move(decl)).second) fail(terminator, "template redefinition");
}

// For an ordinary declaration, only an auto directly in the parameter
// list introduces invented template parameters. Skip decltype operands
// and the empty parentheses in the name of a call operator.
bool Parser::abbreviatedTemplate() const {
    std::size_t i = 0;
    while (peek(i).text == "[" && peek(i + 1).text == "[") {
        i += 2;
        while (peek(i).kind != TokenKind::end && !(peek(i).text == "]" && peek(i + 1).text == "]"))
            ++i;
        if (peek(i).kind == TokenKind::end) return false;
        i += 2;
    }
    while (peek(i).kind != TokenKind::end) {
        const auto& token = peek(i++).text;
        if (token == ";" || token == "{" || (token == "=" && (i < 2 || peek(i - 2).text != "operator")))
            break;
        if (token != "(") continue;
        bool operatorFunction = (i >= 3 && peek(i - 3).text == "operator") ||
                                (i >= 4 && peek(i - 4).text == "operator" &&
                                 (peek(i - 2).text == ")" || peek(i - 2).text == "]"));
        if (!operatorFunction && (i < 2 || peek(i - 2).kind != TokenKind::identifier)) break;
        bool skip = peek(i - 2).text == "decltype" || peek(i - 2).text == "operator";
        unsigned depth = 1;
        bool defaulted = false;
        while (depth && peek(i).kind != TokenKind::end) {
            const auto& part = peek(i++).text;
            if (depth == 1) {
                if (part == "=") defaulted = true;
                if (part == ",") defaulted = false;
                if (!skip && !defaulted && part == "auto") return true;
            }
            if (part == "(" || part == "[" || part == "{") ++depth;
            if (part == ")" || part == "]" || part == "}") --depth;
        }
        if (!skip) break;
    }
    return false;
}

void Parser::templateHead(Pattern& decl) {
    auto start = peek();
    do {
        Ty type = nullptr;
        std::optional<std::size_t> dependent;
        auto deferred = dependentValueType(decl);
        if (!deferred.empty())
            type = types.deduced;
        else if (!eat("class") && !eat("typename")) {
            for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
                const auto& prior = decl.parameters[i];
                if (!prior.valueType && at(prior.name.text)) {
                    dependent = i;
                    take();
                    break;
                }
            }
            type = dependent ? types.deduced : specifier();
            if (memberPointerStart()) {
                auto owner = specifier();
                if (owner->tag != Tag::Record || type == types.unit)
                    fail(start, "invalid member pointer type");
                expect("::");
                expect("*");
                type = types.memberPointer(owner, type);
            }
            if (!type->integral() && !type->memberPointer() && !type->functionPointer() &&
                type->tag != Tag::Auto && type->tag != Tag::Enum)
                fail(start, "expected an integral, function pointer or member pointer template parameter");
        }
        if (decl.variadic()) fail(peek(), "template parameter pack must be last");
        bool pack = eat("...");
        auto param = peek();
        if (at(",") || at(">") || at(">>") || at("=")) {
            param.kind = TokenKind::identifier;
            param.text = "$unnamed" + std::to_string(unit.uniqueName++);
        } else
            param = identifier();
        if (std::ranges::any_of(decl.parameters, [&](auto& p) { return p.name.text == param.text; }))
            fail(param, "duplicate template parameter");
        auto& slot = decl.parameters.emplace_back(param, type);
        slot.pack = pack;
        slot.typeParameter = dependent;
        slot.dependentType = std::move(deferred);
        if (eat("=")) {
            if (pack) fail(param, "a parameter pack cannot have a default");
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
}

void Parser::templateFormals(Pattern& decl) {
    expect("(");
    if (!eat(")")) {
        do {
            if (decl.parameterPack) fail(peek(), "function parameter pack must be last");
            // Declarations keep their attributes in the replayed source,
            // but attributes cannot participate in argument deduction.
            attributes();
            int nesting = 0;
            bool defaulted = false, invented = false;
            auto& formal = decl.formals.emplace_back();
            while (nesting || (!at(")") && !at(","))) {
                if (!nesting && at("=")) defaulted = true;
                if (!nesting && !defaulted && at("auto")) {
                    // Both the deduction pattern and the stored body
                    // must refer to the same invented type parameter.
                    tokens[pos].text = "$auto" + std::to_string(unit.uniqueName++);
                    if (decl.variadic()) fail(peek(), "template parameter pack must be last");
                    decl.parameters.emplace_back(peek());
                    invented = true;
                }
                if (!nesting && !defaulted && at("...")) {
                    if (invented) decl.parameters.back().pack = true;
                    if (!decl.variadic()) fail(peek(), "missing template parameter pack");
                    decl.parameterPack = true;
                    take();
                    continue;
                }
                if (at("(") || at("[") || at("<") || at("{")) ++nesting;
                if (at(")") || at("]") || at(">") || at("}")) --nesting;
                if (at(">>")) nesting -= 2;
                if (nesting < 0) fail(peek(), "unbalanced parameter declaration");
                auto token = take();
                if (!defaulted) appendPattern(formal, std::move(token));
            }
            if (formal.empty()) fail(peek(), "empty template function parameter");
            if (decl.parameterPack && defaulted) fail(peek(), "a parameter pack cannot have a default");
            if (!defaulted && !decl.parameterPack) decl.required = decl.formals.size();
        } while (eat(","));
        expect(")");
    }
}

namespace {
// Parameters in a redeclaration need not have the same spelling. Map
// references by slot before comparing partial patterns or inheriting defaults.
std::vector<Token> rename(std::vector<Token> tokens, const Pattern& from, const Pattern& to) {
    bool qualified = false;
    for (auto& token : tokens) {
        if (!qualified && token.kind == TokenKind::identifier) {
            for (std::size_t i = 0; i < from.parameters.size(); ++i) {
                if (token.text != from.parameters[i].name.text) continue;
                token.text = to.parameters[i].name.text;
                break;
            }
        }
        qualified = token.text == "::";
    }
    return tokens;
}

bool sameHead(const Pattern& a, const Pattern& b) {
    if (a.parameters.size() != b.parameters.size() || a.parameterPack != b.parameterPack ||
        a.formals.size() != b.formals.size())
        return false;
    auto equal = [&](const auto& x, const auto& y) {
        return std::ranges::equal(rename(x, a, b), y, {}, &Token::text, &Token::text);
    };
    for (std::size_t i = 0; i < a.parameters.size(); ++i) {
        auto& x = a.parameters[i];
        auto& y = b.parameters[i];
        if (x.valueType != y.valueType || x.typeParameter != y.typeParameter || x.pack != y.pack ||
            !equal(x.dependentType, y.dependentType))
            return false;
    }
    for (std::size_t i = 0; i < a.formals.size(); ++i)
        if (!equal(a.formals[i], b.formals[i])) return false;
    return true;
}

void mergeDefaults(Pattern& to, const Pattern* from) {
    bool hasDefault = false;
    for (std::size_t i = 0; i < to.parameters.size(); ++i) {
        auto& param = to.parameters[i];
        if (from && !from->parameters[i].fallback.empty()) {
            if (!param.fallback.empty()) fail(param.name, "duplicate template parameter default");
            param.fallback = rename(from->parameters[i].fallback, *from, to);
        }
        if (!param.fallback.empty())
            hasDefault = true;
        else if (hasDefault && !param.pack)
            fail(param.name, "missing template parameter default");
    }
}
} // namespace

void Parser::classTemplate(Pattern decl, const Token& start, bool explicitSpecialization,
                           std::vector<TemplateArgument> arguments) {
    auto key = decl.name.text;
    auto found = unit.classTemplates.find(key);
    if (!explicitSpecialization && decl.formals.empty()) {
        if (found == unit.classTemplates.end()) {
            if (unit.aliases.contains(key)) fail(start, "conflicting class template declaration");
            mergeDefaults(decl, nullptr);
            unit.classTemplates.emplace(key, std::move(decl));
            return;
        }
        auto& primary = found->second;
        if (!primary.record || !sameHead(primary, decl))
            fail(start, "conflicting class template declaration");
        if (primary.access != decl.access) fail(start, "class template redeclared with different access");
        if (decl.tokens.empty()) {
            mergeDefaults(primary, &decl);
            return;
        }
        if (!primary.tokens.empty()) fail(start, "redefinition of class template");
        mergeDefaults(decl, &primary);
        // Keep the original map node, cached type identities and specializations.
        primary.context = std::move(decl.context);
        primary.parameters = std::move(decl.parameters);
        primary.tokens = std::move(decl.tokens);
        return;
    }
    if (found == unit.classTemplates.end()) fail(start, "missing primary class template");
    auto& primary = found->second;
    if (primary.alias) fail(start, "cannot specialize an alias template");
    if (primary.owner != decl.owner)
        fail(start, "specialization of a nested class template is not supported");
    decl.space = primary.space;
    if (!explicitSpecialization) {
        if (decl.formals.size() < primary.fixed() ||
            (!primary.variadic() && (decl.parameterPack || decl.formals.size() != primary.fixed())))
            fail(start, "wrong number of partial specialization arguments");
        bool primaryPattern = decl.parameters.size() == primary.parameters.size() &&
                              decl.formals.size() == primary.parameters.size() &&
                              decl.parameterPack == primary.variadic();
        for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
            const auto& param = decl.parameters[i];
            if (!param.fallback.empty()) fail(param.name, "default argument in partial specialization");
            if (std::ranges::none_of(decl.formals, [&](const auto& arg) {
                    return std::ranges::find(arg, param.name.text, &Token::text) != arg.end();
                }))
                fail(param.name, "unused partial specialization parameter");
            primaryPattern = primaryPattern && decl.formals[i].size() == 1 &&
                             decl.formals[i].front().text == param.name.text &&
                             param.valueType == primary.parameters[i].valueType;
        }
        if (primaryPattern) fail(start, "partial specialization matches the primary template");
        for (auto& prior : primary.partials) {
            if (!sameHead(prior, decl)) continue;
            if (decl.tokens.empty()) return;
            if (!prior.tokens.empty()) fail(start, "duplicate partial specialization");
            prior = std::move(decl);
            return;
        }
        for (auto& prior : primary.instances) {
            if (unit.declaration(prior.type).pending) continue;
            if (std::ranges::any_of(primary.specializations,
                                    [&](const auto& s) { return s.arguments == prior.arguments; }))
                continue;
            if (partialMatch(unit, decl, prior)) fail(start, "specialization after instantiation");
        }
        primary.partials.push_back(std::move(decl));
        return;
    }
    if ((!primary.variadic() && arguments.size() > primary.fixed()) ||
        (primary.variadic() && arguments.size() > primary.fixed() + 256))
        fail(start, "wrong number of specialization arguments");
    auto keyArguments = bindings(unit, primary, arguments).arguments;
    for (auto& prior : primary.specializations) {
        if (prior.arguments != keyArguments) continue;
        if (decl.tokens.empty()) return;
        if (!prior.definition.empty()) fail(start, "duplicate explicit specialization");
        prior.definition = std::move(decl.tokens);
        prior.context = std::move(decl.context);
        instantiate(unit, primary, std::move(keyArguments));
        return;
    }
    for (auto& prior : primary.instances)
        if (prior.arguments == keyArguments && !unit.declaration(prior.type).pending)
            fail(start, "specialization after instantiation");
    // A full specialization is a concrete class definition. Validate its
    // body here even when the class is never used.
    const bool defined = !decl.tokens.empty();
    primary.specializations.push_back({keyArguments, std::move(decl.tokens), std::move(decl.context)});
    if (defined) instantiate(unit, primary, std::move(keyArguments));
}

// Store the definition, including the lexical context, and parse a typed body
// for each concrete specialization. No dependent AST is needed by the backend.
void Parser::templateDeclaration(Record* owner, Access visibility, bool abbreviated) {
    auto start = peek();
    if (!abbreviated) {
        expect("template");
        expect("<");
    }
    Pattern decl;
    decl.context = names;
    decl.space = space;
    decl.owner = owner ? owner->type : nullptr;
    decl.access = visibility;
    bool special = !abbreviated && at(">");
    if (!special && !abbreviated) templateHead(decl);
    if (!abbreviated) closeAngle();
    if (!special && !owner && guideStart()) return guideDeclaration(std::move(decl));
    auto first = pos;
    // Keep the attributes in the replayed declaration while looking past
    // any parenthesized messages when finding the function's parameter list.
    if (attributeStart()) attributes();
    if (eat("using")) {
        if (special) fail(start, "cannot specialize an alias template");
        decl.alias = true;
        decl.name = identifier();
        expect("=");
        return valueTemplate(std::move(decl), pos);
    }
    std::vector<TemplateArgument> keyArguments;
    std::size_t body = 0;
    std::size_t headEnd = 0;
    std::optional<Token> unqualified;
    bool forward = false;
    decl.record = at("struct") || at("class");
    if (decl.record) {
        if (owner && special)
            fail(start, "explicit specialization of a nested class template is not supported");
        take();
        attributes();
        headEnd = pos;
        decl.name = qualifiedName();
        if (pos != headEnd + 1) {
            if (owner || !at("<")) fail(decl.name, "expected a namespace-scope class specialization");
            // Replay just the class-key and local name in the primary's
            // namespace, as for a specialization written inside that namespace.
            unqualified = tokens[pos - 1];
        } else
            headEnd = pos;
        if (special) {
            keyArguments = templateArguments();
            body = pos;
        } else if (at("<")) {
            decl.formals = specializationArguments();
            auto& last = decl.formals.back();
            if (last.back().text == "...") {
                if (!decl.variadic() || last.size() == 1)
                    fail(last.back(), "missing template parameter pack");
                decl.parameterPack = true;
                last.pop_back();
            }
            body = pos;
        }
        forward = at(";");
        while (!forward && !at("{")) {
            if (at(";")) fail(start, "template definition required");
            take();
        }
    } else {
        if (special) {
            if (owner) fail(start, "define member specializations outside the class");
            return explicitFunction(start);
        }
        while (!at("(") && !at("operator")) {
            if (at("=") && pos > first && tokens[pos - 1].kind == TokenKind::identifier) {
                if (owner && std::none_of(tokens.begin() + first, tokens.begin() + pos,
                                          [](auto& token) { return token.text == "static"; }))
                    fail(start, "member variable template requires static");
                decl.name = tokens[pos - 1];
                return valueTemplate(std::move(decl), first);
            }
            if (eat("decltype")) {
                expect("(");
                unsigned nesting = 1;
                while (nesting) {
                    auto tok = take();
                    if (tok.text == "(") ++nesting;
                    if (tok.text == ")") --nesting;
                }
                continue;
            }
            if (at(";") || at("{")) fail(start, "expected function template");
            take();
        }
        if (at("operator")) {
            if (peek(1).kind == TokenKind::string)
                fail(peek(), "literal operator templates are not supported");
            decl.name = operatorName();
        } else {
            if (pos == first || tokens[pos - 1].kind != TokenKind::identifier)
                fail(start, "expected a function template name");
            decl.name = tokens[pos - 1];
        }
        if (owner) {
            if (decl.name.text == owner->name.text) owner->constructors = true;
            unit.memberTemplateNames.insert(decl.name.text);
        }
        auto prefixEnd = pos;
        templateFormals(decl);
        // Reject non-member and static qualifiers even on unused templates.
        eat("const");
        auto where = peek();
        decl.refQualified = refQualifier() != RefQualifier::none;
        if (decl.refQualified) {
            auto prefix = Tokens(tokens).subspan(first, prefixEnd - first);
            if (!owner || decl.name.text == owner->name.text ||
                std::ranges::find(prefix, "static", &Token::text) != prefix.end())
                fail(where, "ref-qualifier requires a non-static member function");
        }
        // A constructor's braced member initializers precede the body.
        if (owner && decl.name.text == owner->name.text) {
            eat("noexcept");
            if (eat(":")) do {
                    qualifiedName();
                    if (!at("(") && !at("{")) fail(peek(), "expected member initializer");
                    auto open = take().text;
                    auto close = open == "(" ? ")" : "}";
                    unsigned depth = 1;
                    while (depth) {
                        auto item = take();
                        if (item.text == open) ++depth;
                        if (item.text == close) --depth;
                    }
                } while (eat(","));
        }
        while (!at("{") && !(at("=") && peek(1).text == "delete")) {
            if (at(";")) fail(start, "template function requires a definition");
            take();
        }
    }
    if (forward) {
        expect(";");
    } else if (!decl.record && eat("=")) {
        // A deleted overload participates in deduction like any other.
        // Diagnose only if overload resolution actually selects it.
        expect("delete");
        expect(";");
    } else {
        expect("{");
        unsigned braces = 1;
        while (braces) {
            if (end()) fail(start, "unterminated template");
            auto token = take();
            if (token.text == "{") ++braces;
            if (token.text == "}") --braces;
        }
        if (decl.record) expect(";");
    }
    if (!forward) {
        if (body) {
            decl.tokens.assign(tokens.begin() + first, tokens.begin() + headEnd);
            if (unqualified) decl.tokens.push_back(*unqualified);
            decl.tokens.insert(decl.tokens.end(), tokens.begin() + body, tokens.begin() + pos);
        } else
            decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
        decl.tokens.push_back(eof(start));
    }
    auto key = decl.name.text = (owner ? owner->type->name + "::" : space) + decl.name.text;
    if (!owner || decl.record) unit.names.insert(key);
    if (decl.record) {
        classTemplate(std::move(decl), start, special, std::move(keyArguments));
    } else {
        if (!owner && !space.empty()) unit.adlNames.insert(key.substr(space.size()));
        auto& group = unit.functionTemplates[key];
        if (owner) {
            for (const auto& prior : group)
                if (prior.refQualified != decl.refQualified && sameTemplateParameters(prior, decl))
                    fail(decl.name, "cannot mix ref-qualified and unqualified member overloads");
        }
        group.push_back(std::move(decl));
    }
}

// Match a definition to the signature of its primary. Do not instantiate
// the primary body here: it need not make sense for the specialized type.
void Parser::explicitFunction(const Token& start) {
    auto spec = flags();
    if (spec.internal || spec.external) fail(start, "storage class on an explicit function specialization");
    std::vector<TemplateArgument> explicitArgs;
    auto decl = declarator(specifier(), false, false, &explicitArgs);
    if (decl.type->tag != Tag::Function) fail(start, "expected function specialization");
    auto key = space + decl.name.text;
    auto owner = qualifier(decl.name);
    if (owner) {
        decl.name.text.erase(0, decl.name.text.rfind("::") + 2);
        key = owner->name + "::" + decl.name.text;
    }
    auto group = unit.functionTemplates.find(key);
    if (group == unit.functionTemplates.end()) fail(decl.name, "unknown primary function template");
    std::vector<std::pair<Ty, bool>> actual;
    for (auto& param : decl.parameters) {
        if (param.init) fail(param.name, "default argument on an explicit specialization");
        Ty t = param.type;
        actual.emplace_back(t->reference() ? t->sub : t, t->tag == Tag::Reference);
    }
    struct Match {
        Pattern* primary;
        Instance binding;
        Flags spec;
        std::vector<Variable> parameters;
    };
    std::vector<Match> matches;
    auto suffix = [](Parser& p, Ty type) {
        bool constant = p.eat("const");
        auto ref = p.refQualifier();
        p.eat("noexcept");
        if (p.eat("->")) type = p.typeId();
        return std::tuple{type, constant, ref};
    };
    auto posAfterDecl = pos;
    auto result = suffix(*this, decl.type->sub);
    pos = posAfterDecl;
    for (auto& primary : group->second) {
        auto args = deduceFunction(unit, primary, explicitArgs, actual);
        if (!args) continue;
        try {
            auto bound = bindings(unit, primary, *args, true);
            bound.name = "$match" + std::to_string(unit.uniqueName++);
            Parser probe(unit, primary.tokens);
            probe.substituting = true;
            probe.bindParameters(primary, bound);
            auto originalFlags = probe.flags();
            auto original = probe.declarator(probe.specifier());
            if (original.type->tag != Tag::Function || original.type->parameters != decl.type->parameters ||
                suffix(probe, original.type->sub) != result)
                continue;
            matches.push_back({&primary, std::move(bound), originalFlags, std::move(original.parameters)});
        } catch (const SubstitutionFailure&) {
            continue;
        }
    }
    if (matches.empty()) fail(decl.name, "no matching primary function template");
    auto preferred = [&](Match& a, Match& b) {
        return orderPatterns(*a.primary, *b.primary, actual.size(), true) < 0;
    };
    auto* match = &matches.front();
    for (auto& item : matches)
        if (preferred(item, *match)) match = &item;
    for (auto& item : matches)
        if (&item != match && !preferred(*match, item)) fail(decl.name, "ambiguous function specialization");
    auto& primary = *match->primary;
    for (auto& old : primary.instances)
        if (old.arguments == match->binding.arguments)
            fail(decl.name, "duplicate function specialization or specialization after instantiation");
    if (unit.instanceCount >= 4096) fail(decl.name, "template instance limit exceeded");
    auto& item = primary.instances.emplace_back(std::move(match->binding));
    item.name = primary.name.text + "$" + std::to_string(unit.instanceCount++);
    for (std::size_t i = 0; i < decl.parameters.size(); ++i)
        decl.parameters[i].init = match->parameters[i].init;
    spec.internal = match->spec.internal;
    spec.access = primary.access;
    std::optional<Scope> classScope;
    if (owner)
        classScope.emplace(*this, owner);
    else
        decl.name.text = item.name;

    // Use the ordinary definition path, including parameter scope, deleted
    // overloads and deferred generation, then cache it under the primary.
    auto previous = std::exchange(instance, &item);
    if (!function(std::move(decl), spec, owner ? &unit.record(owner) : nullptr)) {
        if (!item.function->flags.deleted) fail(start, "function specialization requires a definition");
        expect(";");
    }
    instance = previous;
    item.function->origin = &primary;
}

void Parser::bindParameters(const Pattern& decl, const Instance& args) {
    space = decl.space;
    names = decl.context;
    auto& scope = names.emplace_back();
    if (decl.variadic()) {
        auto& last = decl.parameters.back();
        scope.packs.try_emplace(last.name.text);
        if (!last.valueType) scope.typePack = last.name.text;
    }
    for (std::size_t i = 0; i < args.arguments.size(); ++i) {
        const auto& param = decl.parameter(i);
        const auto& arg = args.arguments[i];
        auto name = param.name.text;
        if (param.pack) {
            name = "$pack" + std::to_string(unit.uniqueName++);
            scope.packs.at(param.name.text).push_back(name);
        }
        if (arg.value) {
            auto key = args.name + "::" + name;
            unit.constants[key] = {arg.type, *arg.value};
            scope.imports[name] = key;
        } else
            scope.aliases[name] = arg.type;
    }
}

Instance Parser::bindings(Unit& unit, const Pattern& decl, const std::vector<TemplateArgument>& arguments,
                          bool substituting) {
    Instance item{{}, decl.name.text + "$" + std::to_string(unit.instanceCount)};
    const auto slots = std::max(decl.fixed(), arguments.size());
    for (std::size_t i = 0; i < slots; ++i) {
        auto& param = decl.parameter(i);
        TemplateArgument arg;
        if (i < arguments.size() && arguments[i].type) {
            arg = arguments[i];
        } else {
            if (param.fallback.empty()) fail(param.name, "missing template argument");
            Parser defaults(unit, param.fallback);
            defaults.substituting = substituting;
            defaults.bindParameters(decl, item);
            arg = defaults.templateArgument();
            if (!defaults.end()) fail(defaults.peek(), "unexpected template default suffix");
        }
        if (param.dependentType.empty()) {
            item.arguments.push_back(normalizedArgument(unit.types, param, item.arguments, arg));
        } else {
            Parser type(unit, param.dependentType);
            type.substituting = substituting;
            type.bindParameters(decl, item);
            auto resolved = param;
            resolved.valueType = type.typeId();
            if (!type.end()) fail(type.peek(), "unexpected template parameter type suffix");
            if (!resolved.valueType->integral() && !resolved.valueType->memberPointer() &&
                !resolved.valueType->functionPointer() && resolved.valueType->tag != Tag::Enum)
                fail(param.name, "dependent template parameter requires integral type, function pointer or "
                                 "member pointer");
            item.arguments.push_back(normalizedArgument(unit.types, resolved, item.arguments, arg));
        }
    }
    return item;
}

// Reading class metadata (e.g. for deduction) uses declaration(). Member
// lookup and layout need the selected definition, which may have appeared
// after the first pointer, reference or alias naming this specialization.
Record& Unit::record(Ty type) {
    auto& rec = records.at(type->name);
    if (rec.pending) Parser::instantiate(*this, classTemplates.at(rec.primary), rec.arguments);
    return rec;
}

void Unit::requireDefinition(Ty type, const Token& at) {
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->tag == Tag::Record && record(type).pending)
        fail(at, "incomplete class template specialization '" + declaration(type).primary + "'");
}

void Unit::requireSignature(const Function& fn) {
    requireDefinition(fn.type->sub, fn.name);
    for (const auto& p : fn.parameters)
        requireDefinition(p.type, p.name);
}

Instance& Parser::instantiate(Unit& unit, Pattern& decl, std::vector<TemplateArgument> arguments,
                              bool substituting, bool deferRecord) {
    if (!decl.variadic() && arguments.size() > decl.fixed()) fail(decl.name, "too many template arguments");
    if (decl.variadic() && arguments.size() > decl.fixed() + 256)
        fail(decl.name, "parameter pack size limit exceeded");
    struct Guard {
        Unit& unit;
        ~Guard() { --unit.templateDepth; }
    } guard{unit};
    if (++unit.templateDepth > 64) fail(decl.name, "template recursion limit exceeded");

    auto item = bindings(unit, decl, arguments, substituting);
    auto cached = std::ranges::find(decl.instances, item.arguments, &Instance::arguments);
    if (cached != decl.instances.end()) {
        if (cached->rejected) {
            if (substituting) throw SubstitutionFailure(decl.name.location, "invalid dependent type");
            fail(decl.name, "invalid dependent type for '" + decl.name.text + "'");
        }
        if (!decl.record || !unit.declaration(cached->type).pending) return *cached;
    } else {
        if (unit.instanceCount >= 4096) fail(decl.name, "template instance limit exceeded");
        item.name = decl.name.text + "$" + std::to_string(unit.instanceCount++);
        decl.instances.emplace_back(std::move(item));
        cached = std::prev(decl.instances.end());
        if (decl.record) {
            auto& shell = *cached;
            shell.type = unit.types.get({Tag::Record, nullptr, false, 0, shell.name});
            auto tag = decl.name;
            if (auto split = tag.text.rfind("::"); split != std::string::npos) tag.text.erase(0, split + 2);
            auto& rec = unit.records.try_emplace(shell.name, tag, shell.type).first->second;
            rec.primary = decl.name.text;
            rec.arguments = shell.arguments;
            rec.enclosing = decl.owner;
            rec.pending = true;
            unit.aliases.emplace(shell.name, shell.type);
        }
    }
    auto& result = *cached; // deque references survive recursive substitutions
    if (decl.record) {
        if (deferRecord) return result;
        // Pointers back to this class must find the shell, not enter the
        // same body recursively. A by-value cycle still has size zero.
        unit.records.at(result.name).pending = false;
    }
    auto it =
        std::ranges::find_if(decl.specializations, [&](auto& s) { return s.arguments == result.arguments; });
    bool explicitMatch = it != decl.specializations.end();
    Pattern* selected = &decl;
    std::optional<Instance> bindings;
    if (!explicitMatch) {
        std::vector<const Pattern*> viable;
        for (auto& candidate : decl.partials) {
            if (auto match = partialMatch(unit, candidate, result)) {
                viable.push_back(&candidate);
                if (!bindings || orderPatterns(candidate, *selected, result.arguments.size(), false) < 0) {
                    bindings = std::move(match);
                    selected = &candidate;
                }
            }
        }
        for (auto other : viable)
            if (other != selected && orderPatterns(*selected, *other, result.arguments.size(), false) >= 0)
                fail(decl.name, "ambiguous partial specialization");
    }
    auto& definition = explicitMatch ? it->definition : selected->tokens;
    if (decl.record && definition.empty()) {
        // A forward specialization hides both primary and partial definitions.
        unit.records.at(result.name).pending = true;
        return result;
    }
    Parser parser(unit, definition);
    parser.pattern = &decl;
    parser.instance = &result;
    if (!explicitMatch)
        parser.bindParameters(*selected, bindings ? *bindings : result);
    else {
        parser.space = decl.space;
        parser.names = it->context;
        parser.names.emplace_back();
    }
    parser.substituting = substituting;
    try {
        if (!decl.deductionTarget.empty())
            parser.instantiateGuide();
        else if (decl.alias)
            result.type = parser.typeId();
        else if (decl.owner && decl.record)
            parser.record(decl.owner);
        else if (decl.owner && unit.record(decl.owner).lambda)
            parser.instantiateLambda(unit.record(decl.owner));
        else if (decl.owner)
            parser.member(unit.record(decl.owner), decl.access);
        else
            parser.global();
    } catch (const SubstitutionFailure&) {
        // Cache the failure separately from a substitution still in progress.
        result.rejected = true;
        throw;
    }
    if (!parser.end()) fail(parser.peek(), "unexpected tokens in template definition");
    if (result.function) result.function->origin = &decl;
    return result;
}

S Parser::deferBody() {
    // The template declaration pass already balanced the braces.
    auto first = pos;
    auto body = unit.make(Stmt::block, expect("{"));
    unsigned depth = 1;
    while (depth) {
        if (end()) fail(body->token, "unterminated template function");
        if (at("{")) ++depth;
        if (at("}")) --depth;
        ++pos;
    }
    PendingBody pending{{tokens.begin() + first, tokens.begin() + pos}, names, space, pattern, instance};
    pending.tokens.push_back(eof(body->token));
    unit.pendingBodies.emplace(body, std::move(pending));
    return body;
}

bool Parser::completeBody(Unit& unit, const Function& fn) {
    if (!fn.templateInstance) return false;
    auto it = unit.pendingBodies.find(fn.body);
    if (it == unit.pendingBodies.end()) return false;
    auto& pending = it->second;
    if (pending.parsing) fail(fn.name, "recursive instantiation of function body");
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    };
    // A failed speculative constant evaluation can retry in runtime
    // lowering. Do not consume the deferred definition on failure.
    {
        pending.parsing = true;
        Guard reset{pending.parsing};
        Parser parser(unit, pending.tokens);
        parser.names = pending.names;
        parser.space = pending.space;
        parser.pattern = pending.pattern;
        parser.instance = pending.instance;
        unit.requireSignature(fn);
        auto body = parser.functionBody();
        if (!parser.end()) fail(parser.peek(), "unexpected tokens in template body");
        *fn.body = std::move(*body);
    }
    unit.pendingBodies.erase(it);
    return true;
}

Ty Parser::listType(Unit& unit, Ty element, const Token& at) {
    auto it = unit.classTemplates.find("std::initializer_list");
    if (it == unit.classTemplates.end()) fail(at, "include <initializer_list> to deduce a list");
    return instantiate(unit, it->second, {{element}}).type;
}

Ty Parser::specializeClass(const Token& name) {
    auto& decl = unit.classTemplates.at(templateName(name.text));
    if (decl.owner && !unit.accessible(decl.owner, decl.access, nullptr, enclosingClass()))
        fail(name, "inaccessible member type template");
    auto args = templateArguments();
    if (discarded) return types.integer;
    if (pendingTypes(args)) {
        auto id = unit.make(Form::name, decl.name);
        id->pendingTemplate = &decl;
        id->arguments = std::move(args);
        return unit.query(id);
    }
    bool deferRecord = (!at("::") || peek(1).text == "*") && !at("{") && !at("(");
    // The declarator might still add a pointer or reference. Only a
    // qualified member lookup or a temporary needs the definition here.
    auto& result = instantiate(unit, decl, std::move(args), substituting && decl.alias, deferRecord);
    if (!result.type) fail(name, "recursive incomplete specialization");
    if (!deferRecord) {
        if (substituting && result.type->tag == Tag::Record && unit.record(result.type).pending)
            throw SubstitutionFailure(name.location, "incomplete dependent type");
        unit.requireDefinition(result.type, name);
    }
    return result.type;
}

} // namespace advcc::cpp
