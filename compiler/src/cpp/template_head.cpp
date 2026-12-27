#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
using Parameters = std::vector<TemplateParameter>;

// Compare the parameter lists exposed by two template names. The formal
// pack can consume several slots. Extra fixed slots on the supplied
// template must be optional when the formal has no pack.
bool compatible(const Parameters& formal, const Parameters& actual) {
    bool wantPack = !formal.empty() && formal.back().pack;
    bool hasPack = !actual.empty() && actual.back().pack;
    auto fixed = formal.size() - wantPack;
    auto provided = actual.size() - hasPack;
    auto match = [](const TemplateParameter& a, const TemplateParameter& b) {
        if (a.head || b.head) return a.head && b.head && compatible(*a.head, *b.head);
        if (a.valueType == b.valueType) return a.typeParameter == b.typeParameter;
        return a.valueType && b.valueType && !a.typeParameter && !b.typeParameter &&
               (a.valueType->tag == Tag::Auto || b.valueType->tag == Tag::Auto);
    };
    for (std::size_t i = 0; i < fixed; ++i) {
        if (i >= provided && !hasPack) return false;
        if (!match(formal[i], actual[std::min(i, provided)])) return false;
    }
    for (std::size_t i = fixed; i < provided; ++i) {
        if (wantPack ? !match(formal.back(), actual[i]) : actual[i].fallback.empty()) return false;
    }
    return !wantPack || !hasPack || match(formal.back(), actual.back());
}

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
        if (!x.sameKind(y) || !equal(x.dependentType, y.dependentType)) return false;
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

bool TemplateParameter::sameKind(const TemplateParameter& other) const {
    if (valueType != other.valueType || typeParameter != other.typeParameter || pack != other.pack ||
        bool(head) != bool(other.head))
        return false;
    return !head || std::ranges::equal(*head, *other.head, &TemplateParameter::sameKind);
}

bool TemplateParameter::accepts(const TemplateArgument& arg) const {
    if (head || arg.primary) return head && arg.primary && compatible(*head, arg.primary->parameters);
    return arg.type && bool(valueType) == arg.value.has_value();
}

// A bare class or alias template has an identity of its own. Stop before
// the argument terminator. A specialization, including C<>, follows the
// ordinary type-id path. Lookahead must leave both halves of >> untouched.
const Pattern* Parser::templateReference(bool expectsTemplate) {
    const bool absolute = at("::");
    std::size_t i = absolute;
    if (peek(i).kind != TokenKind::identifier) return nullptr;
    auto name = peek(i++);
    while (peek(i).text == "::" && peek(i + 1).kind == TokenKind::identifier) {
        ++i;
        if (peek(i).text == "template") ++i;
        if (peek(i).kind != TokenKind::identifier) return nullptr;
        name.text += "::" + peek(i++).text;
    }

    std::size_t first = i, end = i;
    if (peek(i).text == "<") {
        int angles = 1;
        ++i;
        while (angles > 0 && peek(i).kind != TokenKind::end) {
            auto& op = peek(i++).text;
            if (op == "<") ++angles;
            if (op == ">") --angles;
            if (op == ">>") angles -= 2;
        }
        if (angles || peek(i).text != "::") return nullptr;
        end = i++;
        if (peek(i).text == "template") ++i;
        if (peek(i).kind != TokenKind::identifier) return nullptr;
        ++i;
    }
    auto& next = peek(i);
    if (next.kind != TokenKind::end && next.text != "," && next.text != ">" && next.text != ">>")
        return nullptr;

    auto key = absolute ? name.text : templateName(name.text);
    if (first != end) {
        // Outer<int>::template Rebind names the member template, not an
        // instance of it. Only its enclosing class needs a definition.
        if (!unit.classTemplates.contains(key)) return nullptr;
        std::vector<Token> args(tokens.begin() + pos + first, tokens.begin() + pos + end);
        args.push_back({TokenKind::end, {}, name.location});
        Parser qualifier(unit, std::move(args));
        qualifier.space = space;
        qualifier.names = names;
        qualifier.depth = depth;
        qualifier.discarded = discarded;
        qualifier.substituting = substituting;
        auto owner = qualifier.specializeClass(name);
        if (owner->tag != Tag::Record) return nullptr;
        key = memberKey(unit, owner, peek(i - 1));
    }
    auto it = unit.classTemplates.find(key);
    if (it == unit.classTemplates.end() || (!expectsTemplate && first == end && findType(name.text)))
        return nullptr;
    auto& decl = it->second;
    if (decl.owner && !unit.accessible(decl.owner, decl.access, nullptr, enclosingClass()))
        fail(name, "inaccessible member type template");
    pos += i;
    return &decl;
}

// Check a dependent application such as C<int> in the binding scope of C.
// Defaults written on the formal template head are applied before those
// supplied by the actual primary template.
std::vector<TemplateArgument> Parser::boundArguments(const Token& name, std::vector<TemplateArgument> args) {
    for (auto scope = names.rbegin(); scope != names.rend(); ++scope) {
        if (auto it = scope->templateHeads.find(name.text); it != scope->templateHeads.end()) {
            Pattern visible;
            visible.parameters = *it->second;
            visible.name = name;
            visible.space = space;
            visible.context = names;
            bool valid = visible.variadic() || args.size() <= visible.fixed();
            for (std::size_t i = 0; valid && i < args.size(); ++i)
                valid = visible.parameter(i).accepts(args[i]);
            for (std::size_t i = args.size(); valid && i < visible.fixed(); ++i)
                valid = !visible.parameter(i).fallback.empty();
            if (!valid) {
                if (substituting) throw SubstitutionFailure(name.location, "invalid template argument list");
                fail(name, "invalid arguments to template parameter '" + name.text + "'");
            }
            return bindings(unit, visible, args, substituting).arguments;
        }
        if (scope->aliases.contains(name.text) || scope->imports.contains(name.text) ||
            scope->locals.contains(name.text))
            break;
    }
    return args;
}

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
                             param.sameKind(primary.parameters[i]);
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

void Parser::templateHead(Pattern& decl) {
    Depth guard(*this);
    auto start = peek();
    do {
        Ty type = nullptr;
        std::optional<std::size_t> dependent;
        TemplateHead nested;
        std::vector<Token> deferred;
        if (eat("template")) {
            expect("<");
            if (at(">") || at(">>")) fail(peek(), "empty template parameter list");
            Pattern inner;
            templateHead(inner);
            closeAngle();
            mergeDefaults(inner, nullptr);
            if (!eat("class") && !eat("typename"))
                fail(peek(), "expected class or typename after template head");
            nested = std::make_shared<Parameters>(std::move(inner.parameters));
        } else
            deferred = dependentValueType(decl);
        if (!deferred.empty())
            type = types.deduced;
        else if (!nested && !eat("class") && !eat("typename")) {
            for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
                const auto& prior = decl.parameters[i];
                if (!prior.valueType && !prior.head && at(prior.name.text)) {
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
        slot.head = std::move(nested);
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
            slot.fallback.push_back({TokenKind::end, {}, param.location});
        }
    } while (eat(","));
}

} // namespace advcc::cpp
