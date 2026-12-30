#include "template_object.hpp"
#include "overload.hpp"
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

// Remap both heads in one pass. In template<class U> template<class T>
// the new spellings can even exchange the two original parameter names.
struct EnclosingNames {
    const TemplateEnvironment* declared{};
    const TemplateEnvironment* defined{};
};

std::vector<Token> rename(std::vector<Token> tokens, const Pattern& from, const Pattern& to,
                          EnclosingNames outer = {}) {
    auto replace = [](Token& token, const TemplateEnvironment& a, const TemplateEnvironment& b) {
        auto renameParameter = [&](const Parameters& first, const Parameters& second) {
            for (std::size_t i = 0; i < first.size(); ++i) {
                if (token.text != first[i].name.text) continue;
                token.text = second[i].name.text;
                return true;
            }
            return false;
        };
        return renameParameter(a.parameters, b.parameters) || renameParameter(a.afterPack, b.afterPack);
    };
    bool qualified = false;
    for (auto& token : tokens) {
        if (!qualified && token.kind == TokenKind::identifier && !replace(token, from, to) && outer.declared)
            replace(token, *outer.declared, *outer.defined);
        qualified = token.text == "::" || token.text == "." || token.text == "->";
    }
    return tokens;
}

bool sameHead(const Pattern& a, const Pattern& b, bool checkFormals = true, EnclosingNames outer = {}) {
    if (a.parameters.size() != b.parameters.size() || a.afterPack.size() != b.afterPack.size() ||
        a.parameterPack != b.parameterPack || a.formals.size() != b.formals.size())
        return false;
    auto equal = [&](const auto& x, const auto& y) {
        return std::ranges::equal(rename(x, a, b, outer), y, {}, &Token::text, &Token::text);
    };
    for (std::size_t i = 0; i < a.parameters.size(); ++i) {
        auto& x = a.parameters[i];
        auto& y = b.parameters[i];
        if (!x.sameKind(y) || !equal(x.dependentType, y.dependentType)) return false;
    }
    for (std::size_t i = 0; i < a.afterPack.size(); ++i) {
        auto& x = a.afterPack[i];
        auto& y = b.afterPack[i];
        if (!x.sameKind(y) || !equal(x.dependentType, y.dependentType)) return false;
    }
    if (!checkFormals) return true;
    if (!equal(a.leadingConstraint, b.leadingConstraint)) return false;
    for (std::size_t i = 0; i < a.formals.size(); ++i)
        if (!equal(a.formals[i], b.formals[i])) return false;
    return true;
}

void mergeDefaults(Pattern& to, const Pattern* from, bool sequential = true, EnclosingNames outer = {}) {
    if (from) {
        for (std::size_t i = 0; i < to.afterPack.size(); ++i) {
            auto& param = to.afterPack[i];
            auto& prior = from->afterPack[i];
            if (prior.fallback.empty()) continue;
            if (!param.fallback.empty()) fail(param.name, "duplicate template parameter default");
            param.fallback = rename(prior.fallback, *from, to, outer);
        }
    }
    bool hasDefault = false;
    for (std::size_t i = 0; i < to.parameters.size(); ++i) {
        auto& param = to.parameters[i];
        if (from && !from->parameters[i].fallback.empty()) {
            if (!param.fallback.empty()) fail(param.name, "duplicate template parameter default");
            param.fallback = rename(from->parameters[i].fallback, *from, to, outer);
        }
        if (!param.fallback.empty())
            hasDefault = true;
        else if (sequential && hasDefault && !param.pack)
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

bool Pattern::mentions(const TemplateParameter& param) const {
    return std::ranges::any_of(formals, [&](const auto& formal) {
        return std::ranges::find(formal, param.name.text, &Token::text) != formal.end();
    });
}

void Pattern::checkAfterPack() const {
    for (std::size_t i = 0; i < afterPack.size(); ++i) {
        const auto& param = afterPack[i];
        if (param.fallback.empty() && !mentions(param) &&
            std::ranges::none_of(afterPack, [&](const auto& value) {
                return value.typeParameter == parameters.size() + i && mentions(value);
            }))
            fail(param.name, "template parameter after a pack requires a default or a deducible argument");
    }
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
        TemplateNesting nested{1};
        ++i;
        while (nested.angles > 0 && peek(i).kind != TokenKind::end)
            nested.accept(peek(i++).text);
        if (!nested.at(0) || peek(i).text != "::") return nullptr;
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
    if (decl.owner && !unit.accessible(decl.owner, decl.access, enclosingFunction(), enclosingClass()))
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

namespace {
using Span = std::span<const Token>;

Span functionPrefix(const Pattern& fn) {
    return Span(fn.tokens).first(fn.head.open);
}

// Locate simple declarator names, including array references and callback
// pointers. Never strip the last component of a qualified type.
std::optional<std::size_t> parameterName(Span formal) {
    TemplateNesting nesting;
    for (std::size_t i = 0; i < formal.size(); ++i) {
        const auto& token = formal[i];
        if (nesting.at(0) && i && token.kind == TokenKind::identifier &&
            (i + 1 == formal.size() || formal[i + 1].text == "[")) {
            const auto& previous = formal[i - 1].text;
            if (previous != "::" && previous != "const" && previous != "struct" && previous != "class" &&
                previous != "enum" && previous != "union" && previous != "typename" &&
                token.text != "const" && token.text != "int" && token.text != "long" &&
                token.text != "short" && token.text != "char" && token.text != "double")
                return i;
        }
        if (nesting.at(0) && i && token.text == "(" && i + 3 < formal.size() &&
            (formal[i + 1].text == "*" || formal[i + 1].text == "&" || formal[i + 1].text == "&&") &&
            formal[i + 2].kind == TokenKind::identifier && formal[i + 3].text == ")" &&
            formal[i - 1].text != "decltype")
            return i + 2;
        nesting.accept(token.text);
    }
    return {};
}

// Keep dependent return types distinct for substitution, but match the
// parameters in decltype expressions by position, independent of spelling.
std::vector<Token> functionSuffix(const Pattern& fn) {
    std::vector<Token> result(fn.tokens.begin() + fn.head.close + 1, fn.tokens.begin() + fn.head.end);
    if (result.empty()) return result;
    std::map<std::string, std::string> parameters;
    for (std::size_t i = 0; i < fn.formals.size(); ++i)
        if (auto name = parameterName(fn.formals[i]))
            parameters.emplace(fn.formals[i][*name].text, "$arg" + std::to_string(i));
    bool qualified = false;
    for (auto& token : result) {
        if (!qualified)
            if (auto it = parameters.find(token.text); it != parameters.end()) token.text = it->second;
        qualified = token.text == "::" || token.text == "." || token.text == "->";
    }
    return result;
}

// A direct member type may be Key in the declaration and
// typename Table<X>::Key at the definition. Recognize only the exact
// enclosing arguments in order, never an arbitrary Table<Other>.
std::vector<Token> memberTypes(const Unit& unit, const Pattern& fn, Span tokens,
                               const TemplateEnvironment* outer) {
    const auto& owner = unit.declaration(fn.owner);
    auto shadowed = [&](const Token& key) {
        return std::ranges::any_of(fn.parameters, [&](auto& p) { return p.name.text == key.text; });
    };
    auto ownerEnd = [&](std::size_t i) -> std::size_t {
        if (i == tokens.size() || tokens[i].text != owner.name.text || shadowed(tokens[i])) return 0;
        auto k = i + 1;
        if (k == tokens.size() || tokens[k].text != "<") return k;
        if (!outer) return 0;
        ++k;
        for (std::size_t p = 0; p < outer->parameters.size(); ++p) {
            auto& param = outer->parameters[p];
            if (p && (k == tokens.size() || tokens[k++].text != ",")) return 0;
            if (k == tokens.size() || tokens[k++].text != param.name.text) return 0;
            if (param.pack && (k == tokens.size() || tokens[k++].text != "...")) return 0;
        }
        return k < tokens.size() && tokens[k].text == ">" ? k + 1 : 0;
    };
    std::vector<Token> result;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        auto name = i + (tokens[i].text == "typename");
        auto end = i && tokens[i - 1].text == "::" ? 0 : ownerEnd(name);
        if (end && end + 1 < tokens.size() && tokens[end].text == "::" && !shadowed(tokens[end + 1]) &&
            unit.aliases.contains(fn.owner->name + "::" + tokens[end + 1].text)) {
            i = end + 1;
        } else if (end && name == i) {
            result.push_back(tokens[i]);
            i = end - 1;
            continue;
        }
        result.push_back(tokens[i]);
    }
    return result;
}

bool sameFunctionHead(const Unit& unit, const Pattern& a, const Pattern& b, bool constructor,
                      EnclosingNames outer) {
    auto equal = [&](Span x, Span y) {
        auto renamed = rename({x.begin(), x.end()}, a, b, outer);
        if (std::ranges::equal(renamed, y, {}, &Token::text, &Token::text)) return true;
        if (!a.owner) return false;
        return std::ranges::equal(rename(memberTypes(unit, a, x, outer.declared), a, b, outer),
                                  memberTypes(unit, b, y, outer.defined), {}, &Token::text, &Token::text);
    };
    if (outer.declared || !sameTemplateParameters(a, b)) {
        if (!sameHead(a, b, false, outer)) return false;
        auto unnamed = [](std::vector<Token> value) {
            if (auto name = parameterName(value)) value.erase(value.begin() + *name);
            return value;
        };
        for (std::size_t i = 0; i < a.formals.size(); ++i)
            if (!equal(unnamed(a.formals[i]), unnamed(b.formals[i]))) return false;
    }
    auto result = [](const Pattern& p) {
        auto part = functionPrefix(p);
        if (p.name.text.ends_with(conversionTemplate)) {
            auto op = std::ranges::find(part, "operator", &Token::text);
            return part.subspan(op - part.begin());
        }
        while (!part.empty() && (part.front().text == "inline" || part.front().text == "constexpr" ||
                                 part.front().text == "consteval" || part.front().text == "static" ||
                                 part.front().text == "extern"))
            part = part.subspan(1);
        return part;
    };
    return equal(a.leadingConstraint, b.leadingConstraint) && (constructor || equal(result(a), result(b))) &&
           equal(functionSuffix(a), functionSuffix(b));
}

struct ParameterRange {
    std::size_t init, last;
};

std::vector<ParameterRange> parametersOf(const Pattern& p) {
    std::vector<ParameterRange> result;
    auto start = p.head.open + 1;
    if (start == p.head.close) return result;
    auto init = p.head.close;
    TemplateNesting nesting;
    for (auto i = start; i <= p.head.close; ++i) {
        auto& op = p.tokens[i].text;
        if (nesting.at(0) && (op == "," || i == p.head.close)) {
            result.push_back({std::min(i, init), i});
            init = p.head.close;
        } else {
            if (nesting.at(0) && op == "=" && init == p.head.close) init = i;
            nesting.accept(op);
        }
    }
    return result;
}

// Default arguments belong to the declarations, while parameter names and
// the lexical scope used for a body must come from the definition.
void mergeFunctionDefaults(Pattern& to, const Pattern& from, EnclosingNames outer) {
    mergeDefaults(to, &from, false, outer);
    if (from.required + from.parameterPack == from.formals.size()) return;
    auto old = parametersOf(from), fresh = parametersOf(to);
    if (old.size() != fresh.size() || old.size() != to.formals.size())
        fail(to.name, "inconsistent function template parameter list");
    for (std::size_t i = old.size(); i-- > 0;) {
        const auto& a = old[i];
        const auto& b = fresh[i];
        if (a.init == a.last) continue;
        if (b.init != b.last) fail(to.tokens[b.init], "repeated default argument");
        to.tokens.insert(to.tokens.begin() + b.last, from.tokens.begin() + a.init,
                         from.tokens.begin() + a.last);
        to.head.close += a.last - a.init;
        to.head.end += a.last - a.init;
    }
    to.required = std::min(to.required, from.required);
}
} // namespace

// Locate the owner immediately before a function name, independently
// of the return type. Ignore nested template-ids inside its argument list.
std::size_t Parser::memberQualifier(std::size_t first, std::size_t member) const {
    if (member <= first || tokens[member - 1].text != "::") return member;
    auto end = member - 1;
    if (end > first && (tokens[end - 1].text == ">" || tokens[end - 1].text == ">>")) {
        TemplateNesting nesting;
        auto angle = end;
        for (auto i = first; i < end; ++i) {
            if (nesting.at(0) && tokens[i].text == "<") angle = i;
            nesting.accept(tokens[i].text);
        }
        if (!nesting.at(0) || angle == end) fail(tokens[member], "invalid enclosing template-id");
        end = angle;
    }
    if (end == first || tokens[end - 1].kind != TokenKind::identifier)
        fail(tokens[member], "expected an enclosing class name");
    auto start = end - 1;
    while (start >= first + 2 && tokens[start - 1].text == "::" &&
           tokens[start - 2].kind == TokenKind::identifier)
        start -= 2;
    return start;
}

Record& Parser::functionTemplateOwner(Pattern& decl, std::size_t qualifier, std::size_t member) {
    if (std::ranges::any_of(decl.parameters, [&](auto& p) { return p.name.text == tokens[qualifier].text; }))
        fail(tokens[qualifier], "member qualifier is shadowed by a template parameter");
    std::vector<Token> path(tokens.begin() + qualifier, tokens.begin() + member - 1);
    path.push_back({TokenKind::end, {}, decl.name.location});
    Parser prefix(unit, std::move(path));
    prefix.space = space;
    prefix.names = names;
    prefix.depth = depth;
    auto id = prefix.qualifiedName();
    auto type = prefix.at("<") ? prefix.specializeClass(id) : findType(id.text);
    if (!type || type->tag != Tag::Record || !prefix.end()) fail(id, "expected an enclosing class");
    if (!type->name.starts_with(space)) fail(id, "definition outside the enclosing namespace");
    unit.requireDefinition(type, id);
    auto& owner = unit.record(type);
    if (owner.templatedBody()) fail(id, "member of a class template requires a separate template head");
    decl.owner = type;
    auto& scope = decl.context.emplace_back();
    scope.owner = type;
    if (!owner.primary.empty()) scope.aliases[owner.name.text] = type;
    return owner;
}

void Parser::functionTemplate(Pattern decl, bool outOfClass, const TemplateEnvironment* outer) {
    EnclosingNames enclosing;
    if (outer) enclosing = {&unit.classTemplates.at(unit.declaration(decl.owner).primary), outer};
    bool constructor =
        decl.owner && decl.name.text == decl.owner->name + "::" + unit.declaration(decl.owner).name.text;
    if (outOfClass) {
        if (decl.head.prototype) fail(decl.name, "out-of-class declaration requires a definition");
        auto prefix = functionPrefix(decl);
        for (auto& token : prefix) {
            if (token.text == "static" || token.text == "explicit" || token.text == "virtual")
                fail(token, "invalid out-of-class specifier");
            if (constructor && &token != &prefix.back() && token.text != "constexpr" &&
                token.text != "inline" && token.text != "consteval")
                fail(token, "constructor cannot have a return type");
        }
    }
    auto& group = unit.functionTemplates[decl.name.text];
    for (auto& primary : group) {
        if (decl.owner && primary.refQualified != decl.refQualified && sameTemplateParameters(primary, decl))
            fail(decl.name, "cannot mix ref-qualified and unqualified member overloads");
        if (!primary.head.open || primary.owner != decl.owner ||
            !sameFunctionHead(unit, primary, decl, constructor, enclosing))
            continue;
        if (!primary.head.prototype && !decl.head.prototype)
            fail(decl.name, "duplicate function template definition");
        if (decl.required + decl.parameterPack < decl.formals.size())
            fail(decl.name, "default argument on function template redeclaration");
        for (auto keyword : {"constexpr", "consteval"}) {
            auto has = [&](const Pattern& p) {
                auto span = functionPrefix(p);
                return std::ranges::find(span, keyword, &Token::text) != span.end();
            };
            if (has(primary) != has(decl)) fail(decl.name, "inconsistent constexpr specifier");
        }
        if (decl.head.prototype) {
            mergeDefaults(primary, &decl, false);
            return;
        }
        if (decl.tokens[decl.head.end].text == "=")
            fail(decl.name, "deleted definition must be the first declaration");
        mergeFunctionDefaults(decl, primary, enclosing);
        if (outOfClass) {
            // static and explicit are written only on the declaration.
            // Keep the defining parameter names and any constructor
            // initializers, but restore the original member specifiers.
            auto prefix = functionPrefix(primary);
            auto marker = std::ranges::find(prefix, "static", &Token::text);
            bool restorePrefix = constructor || decl.name.text.ends_with(conversionTemplate);
            if (restorePrefix || marker != prefix.end()) {
                std::vector<Token> saved;
                if (restorePrefix)
                    saved = rename({prefix.begin(), prefix.end()}, primary, decl, enclosing);
                else
                    saved.push_back(*marker);
                auto removed = restorePrefix ? decl.head.open : 0;
                decl.tokens.erase(decl.tokens.begin(), decl.tokens.begin() + removed);
                decl.tokens.insert(decl.tokens.begin(), saved.begin(), saved.end());
                for (auto index : {&decl.head.open, &decl.head.close, &decl.head.end})
                    *index = *index - removed + saved.size();
            }
        }
        // Substituting the new names in default expressions would capture
        // unrelated globals or fields shadowed only by the definition.
        if (primary.required + primary.parameterPack < primary.formals.size() || !primary.afterPack.empty() ||
            std::ranges::any_of(primary.parameters, [](auto& p) { return !p.fallback.empty(); }))
            primary.defaults = std::make_shared<TemplateEnvironment>(
                primary.name, primary.space, std::move(primary.context), std::move(primary.parameters),
                std::move(primary.afterPack));
        primary.head = decl.head;
        primary.leadingConstraint = std::move(decl.leadingConstraint);
        primary.context = std::move(decl.context);
        primary.parameters = std::move(decl.parameters);
        primary.afterPack = std::move(decl.afterPack);
        primary.formals = std::move(decl.formals);
        primary.required = decl.required;
        primary.tokens = std::move(decl.tokens);
        // Early address-taking and decltype can instantiate a signature.
        // Retain its identity, including the symbolic function number in
        // already frozen constant tables. Do not replace specializations.
        const auto count = primary.instances.size();
        for (std::size_t i = 0; i < count; ++i) {
            auto& item = primary.instances[i];
            if (item.rejected || !item.function || item.function->body || item.function->flags.deleted ||
                item.function->templateUse == TemplateUse::specialization)
                continue;
            Parser replay(unit, primary.tokens);
            replay.pattern = &primary;
            replay.instance = &item;
            replay.bindParameters(primary, item);
            if (primary.owner)
                replay.member(unit.record(primary.owner), primary.access);
            else
                replay.global();
            if (!replay.end()) fail(replay.peek(), "unexpected tokens in template definition");
        }
        return;
    }
    if (outOfClass) fail(decl.name, "no matching member function template declaration");
    decl.checkAfterPack();
    group.push_back(std::move(decl));
    auto& saved = group.back();
    if (!saved.owner) {
        unit.history.add(saved);
        // The function itself is visible to its body, including recursion.
        saved.context.front().definitionPoint = unit.history.point;
    }
}

// A namespace-scope definition of a member template gets the lexical
// surroundings of this definition, plus the original class and access.
// Resolve only the qualifier first. An inherited name cannot declare a new
// member on a different class or silently redefine a template from its base.
const Pattern& Parser::qualifiedClassTemplate(Pattern& decl, const Token& local, bool explicitOwner) {
    auto& key = decl.name.text;
    auto prefix = key.substr(0, key.rfind("::"));
    if (auto type = findType(prefix); type && type->tag == Tag::Record) {
        unit.requireDefinition(type, decl.name);
        const auto& owner = unit.declaration(type);
        // A fully specialized outer class introduces independent member templates.
        if (owner.templatedBody() && !explicitOwner)
            fail(decl.name, "member of a class template requires a separate template head");
        key = type->name + "::" + local.text;
    } else
        key = resolveName(key);
    auto found = unit.classTemplates.find(key);
    if (found == unit.classTemplates.end()) fail(decl.name, "missing primary class template");
    auto& primary = found->second;
    if (!primary.record) fail(decl.name, "cannot define or specialize an alias template");
    if (!key.starts_with(space)) fail(decl.name, "definition outside the enclosing namespace");
    if (at(";")) fail(decl.name, "qualified class template requires a definition");
    decl.owner = primary.owner;
    decl.access = primary.access;
    decl.space = primary.space;
    if (decl.owner) {
        auto& scope = decl.context.emplace_back();
        scope.owner = decl.owner;
        const auto& owner = unit.declaration(decl.owner);
        if (!owner.primary.empty()) scope.aliases[owner.name.text] = decl.owner;
    }
    return primary;
}

// Bind the outer parameters by position before registering the inner
// template. Keep the declaring class and the out-of-class definition's
// lexical context. Never overwrite another binding's non-type constants.
void Parser::replayMemberTemplate(const MemberTemplateDefinition& definition, Record& owner) {
    Access access = Access::public_;
    if (definition.record) {
        auto key = owner.type->name + "::" + definition.name.text;
        auto found = unit.classTemplates.find(key);
        if (found == unit.classTemplates.end() || !found->second.record)
            fail(definition.name, "missing nested class template");
        access = found->second.access;
    }
    chargeExpansion(definition.name, definition.tokens.size() + owner.arguments.size());
    Parser replay(unit, definition.tokens);
    Instance arguments{owner.arguments, "$enclosing" + std::to_string(unit.uniqueName++)};
    replay.bindParameters(definition, arguments);
    replay.names.back().aliases[owner.name.text] = owner.type;
    replay.names.emplace_back().owner = owner.type;
    replay.templateDeclaration(&owner, access, false, &definition);
    if (!replay.end()) fail(replay.peek(), "unexpected tokens in member template");
}

// Scan a dependent function prefix without interpreting its return type.
// This is only a name check. Matching the complete signature requires the
// actual enclosing type and all of its overloads.
std::optional<std::size_t> Parser::functionTemplateName() {
    auto first = pos;
    TemplateNesting nesting;
    while (!end()) {
        if (nesting.at(0)) {
            if (at(";") || at("{") || at("}") || at("=")) break;
            if (at("operator")) return pos;
            if (at("(")) {
                if (pos > first && tokens[pos - 1].kind == TokenKind::identifier) return pos - 1;
                break;
            }
            if (at("decltype") || (at("explicit") && peek(1).text == "(")) {
                take();
                skipParentheses();
                continue;
            }
        }
        nesting.accept(take().text);
        if (!nesting.valid()) break;
    }
    return {};
}

// template<class T> template<class U> struct Outer<T>::Inner { ... };
// Retain the second template-head verbatim. For example, template<T N>
// cannot be parsed as a non-type parameter until Outer<T> is instantiated.
void Parser::memberTemplateDefinition(Pattern outer, const Token& start) {
    auto skipHead = [](Parser& parser, bool declaration) {
        parser.expect("<");
        TemplateNesting nesting{1};
        while (!nesting.at(0)) {
            if (parser.end() || !nesting.valid()) fail(parser.peek(), "unterminated member template head");
            if (!declaration && nesting.at(1) && parser.at("="))
                fail(parser.peek(), "default argument on member template definition");
            nesting.accept(parser.take().text);
        }
    };
    auto first = pos;
    expect("template");
    if (peek(1).text == ">") fail(peek(), "cannot specialize a member in an unspecialized class");
    skipHead(*this, false);
    bool record = eat("struct") || eat("class") || eat("union");
    attributes();
    auto qualifier = pos;
    if (!record) {
        auto member = functionTemplateName();
        if (!member) fail(start, "expected a member function template");
        qualifier = memberQualifier(qualifier, *member);
        if (qualifier == *member) fail(start, "expected a qualified member function template");
        pos = qualifier;
    }
    if (std::ranges::any_of(outer.parameters, [&](auto& p) { return p.name.text == tokens[qualifier].text; }))
        fail(tokens[qualifier], "member qualifier is shadowed by a template parameter");
    auto owner = qualifiedName();
    auto shortName = tokens[pos - 1].text;
    auto found = unit.classTemplates.find(templateName(owner.text));
    if (found == unit.classTemplates.end() || !found->second.record || found->second.tokens.empty())
        fail(owner, "enclosing class template requires a definition");
    auto& primary = found->second;
    if (!primary.name.text.starts_with(space)) fail(owner, "definition outside the enclosing namespace");
    if (!sameHead(primary, outer)) fail(owner, "conflicting enclosing template parameters");
    auto args = specializationArguments();
    if (args.size() != outer.parameters.size()) fail(owner, "expected the enclosing primary template");
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& p = outer.parameters[i];
        if (!p.fallback.empty()) fail(p.name, "default argument on enclosing template parameters");
        if (args[i].size() != 1u + p.pack || args[i][0].text != p.name.text ||
            (p.pack && args[i][1].text != "..."))
            fail(owner, "expected the enclosing primary template");
    }
    expect("::");
    auto body = pos;
    auto local = !record && at("operator") ? templateOperatorName() : identifier();
    bool partial = record && at("<");
    if (record) {
        if (partial) specializationArguments();
        if (at("::")) fail(peek(), "expected a member class definition");
        if (!partial && at(";")) fail(local, "qualified class template requires a definition");
        if (!eat(";")) {
            while (!at("{")) {
                if (at(";")) fail(peek(), "expected a member class definition");
                take();
            }
            templateBody(start, true);
        }
    } else {
        skipParentheses();
        eat("const");
        refQualifier();
        if (local.text == shortName) constructorInitializers();
        TemplateNesting suffix;
        while (!suffix.at(0) || !at("{")) {
            if (at(";") || at("=")) fail(local, "member function template requires a definition");
            suffix.accept(take().text);
            if (!suffix.valid()) fail(start, "unbalanced member template return type");
        }
        templateBody(start, false);
    }

    // Reject a misspelt member even if the outer template is never used.
    // Inspect only direct declarations, without instantiating dummy types.
    chargeExpansion(local, primary.tokens.size() + primary.instances.size());
    Parser source(unit, primary.tokens);
    int braces = 0;
    bool declared = false;
    while (!source.end()) {
        auto token = source.take();
        if (token.text == "{") ++braces;
        if (token.text == "}") --braces;
        if (braces != 1 || token.text != "template" || !source.at("<")) continue;
        skipHead(source, true);
        bool nestedClass = source.eat("struct") || source.eat("class") || source.eat("union");
        if (record != nestedClass) continue;
        source.attributes();
        if (!record) {
            auto candidate = source.functionTemplateName();
            if (candidate && (source.tokens[*candidate].text == local.text ||
                              (source.at("operator") && local.text.starts_with("operator")))) {
                declared = true;
                break;
            }
            continue;
        }
        if (source.at(local.text) && source.peek(1).text != "<") {
            if (!partial && source.peek(1).text != ";") fail(local, "redefinition of class template");
            declared = true;
        }
    }
    if (!declared) fail(local, record ? "missing nested class template" : "missing member function template");
    outer.space = primary.space;
    outer.name = local;
    auto& definitions = record ? primary.memberClasses[local.text] : primary.memberFunctions;
    if (record && !partial && std::ranges::any_of(definitions, [](auto& d) { return !d.partial; }))
        fail(local, "redefinition of class template");
    auto& member = definitions.emplace_back(std::move(outer), tokens[qualifier].text, std::vector<Token>{},
                                            record, partial);
    member.tokens.assign(tokens.begin() + first, tokens.begin() + qualifier);
    member.tokens.insert(member.tokens.end(), tokens.begin() + body, tokens.begin() + pos);
    member.tokens.push_back({TokenKind::end, {}, start.location});
    // Earlier uses of Outer<T> may already have named incomplete inner
    // classes. Preserve their identity by completing the same map nodes.
    auto count = primary.instances.size();
    for (std::size_t i = 0; i < count; ++i) {
        auto& existing = unit.records.at(primary.instances[i].name);
        if (existing.origin == Record::Origin::primary) replayMemberTemplate(member, existing);
    }
}

void Parser::classTemplate(Pattern decl, const Token& start, bool explicitSpecialization,
                           std::vector<TemplateArgument> arguments) {
    if (!decl.afterPack.empty()) fail(start, "template parameter pack must be last");
    auto key = decl.name.text;
    auto found = unit.classTemplates.find(key);
    if (!explicitSpecialization && decl.formals.empty()) {
        if (found == unit.classTemplates.end()) {
            if (unit.aliases.contains(key)) fail(start, "conflicting class template declaration");
            mergeDefaults(decl, nullptr);
            auto& nested = unit.classTemplates.emplace(key, std::move(decl)).first->second;
            if (nested.owner && pattern && !pattern->memberClasses.empty()) {
                auto& owner = unit.record(nested.owner);
                if (owner.primary == pattern->name.text && owner.origin == Record::Origin::primary) {
                    auto member = pattern->memberClasses.find(key.substr(key.rfind("::") + 2));
                    if (member != pattern->memberClasses.end())
                        for (auto& definition : member->second)
                            replayMemberTemplate(definition, owner);
                }
            }
            return;
        }
        auto& primary = found->second;
        if (!primary.record || primary.union_ != decl.union_ || !sameHead(primary, decl))
            fail(start, "conflicting class template declaration");
        if (primary.access != decl.access) fail(start, "class template redeclared with different access");
        if (decl.tokens.empty()) {
            mergeDefaults(primary, &decl);
            return;
        }
        if (!primary.tokens.empty()) fail(start, "redefinition of class template");
        mergeDefaults(decl, &primary);
        if (primary.owner && unit.declaration(primary.owner).origin == Record::Origin::primary &&
            std::ranges::any_of(primary.parameters, [](auto& p) { return !p.fallback.empty(); })) {
            // Evaluate defaults under the original two heads, not the new
            // spelling of either parameter list at the definition site.
            primary.defaults = std::make_shared<TemplateEnvironment>(
                primary.name, primary.space, std::move(primary.context), std::move(primary.parameters));
        }
        // Keep the original map node, cached type identities and specializations.
        primary.context = std::move(decl.context);
        primary.parameters = std::move(decl.parameters);
        primary.leadingConstraint = std::move(decl.leadingConstraint);
        primary.tokens = std::move(decl.tokens);
        return;
    }
    if (found == unit.classTemplates.end()) fail(start, "missing primary class template");
    auto& primary = found->second;
    if (primary.alias) fail(start, "cannot specialize an alias template");
    if (primary.union_ != decl.union_) fail(start, "conflicting union and class tags");
    if (primary.owner != decl.owner) fail(start, "wrong owner of class template specialization");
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
            if (!decl.mentions(param) && std::ranges::none_of(decl.parameters, [&](const auto& value) {
                    return value.typeParameter == i && decl.mentions(value);
                }))
                fail(param.name, "unused partial specialization parameter");
            primaryPattern = primaryPattern && decl.formals[i].size() == 1 &&
                             decl.formals[i].front().text == param.name.text &&
                             param.sameKind(primary.parameters[i]);
        }
        if (primaryPattern && orderConstraints(decl, primary) >= 0)
            fail(start, "partial specialization matches the primary template");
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
        (primary.variadic() && arguments.size() > primary.fixed() + maxPackSize))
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
        auto restriction = typeConstraint();
        if (restriction.empty() && eat("template")) {
            expect("<");
            if (at(">") || at(">>")) fail(peek(), "empty template parameter list");
            Pattern inner;
            templateHead(inner);
            if (!inner.afterPack.empty()) fail(start, "template parameter pack must be last");
            if (!inner.leadingConstraint.empty())
                fail(start, "constrained template template parameter is not supported");
            closeAngle();
            mergeDefaults(inner, nullptr);
            if (!eat("class") && !eat("typename"))
                fail(peek(), "expected class or typename after template head");
            nested = std::make_shared<Parameters>(std::move(inner.parameters));
        } else if (restriction.empty())
            deferred = dependentValueType(decl);
        if (!deferred.empty())
            type = types.deduced;
        else if (!restriction.empty()) {
            if (eat("auto")) type = types.deduced;
        } else if (!nested && !eat("class") && !eat("typename")) {
            for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
                const auto& prior = decl.parameters[i];
                if (!prior.valueType && !prior.head && at(prior.name.text)) {
                    if (prior.pack) fail(peek(), "template parameter type contains an unexpanded pack");
                    dependent = i;
                    take();
                    break;
                }
            }
            type = dependent ? types.deduced : specifier(true);
            if (memberPointerStart()) {
                auto owner = specifier();
                if (owner->tag != Tag::Record || type == types.unit)
                    fail(start, "invalid member pointer type");
                expect("::");
                expect("*");
                type = types.memberPointer(owner, type);
            }
            if (type->tag == Tag::Record)
                checkStructuralType(unit, type, start);
            else if (!type->integral() && !type->memberPointer() && !type->functionPointer() &&
                     type->tag != Tag::Auto && type->tag != Tag::Enum)
                fail(start, "expected an integral, function pointer or member pointer template parameter, "
                            "or a structural class");
        }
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
        constrainParameter(decl, std::move(restriction));
        if (eat("=")) {
            if (pack) fail(param, "a parameter pack cannot have a default");
            TemplateNesting nesting;
            while (!nesting.at(0) || (!at(",") && !at(">") && !at(">>"))) {
                if (at(">>") && nesting.at(1)) {
                    auto token = peek();
                    token.text = ">";
                    slot.fallback.push_back(token);
                    closeAngle();
                    break;
                }
                nesting.accept(peek().text);
                if (!nesting.valid()) fail(peek(), "unbalanced template default");
                slot.fallback.push_back(take());
            }
            slot.fallback.push_back({TokenKind::end, {}, param.location});
        }
    } while (eat(","));
    auto pack = std::ranges::find(decl.parameters, true, &TemplateParameter::pack);
    if (pack == decl.parameters.end() || ++pack == decl.parameters.end()) return;
    for (auto it = pack; it != decl.parameters.end(); ++it)
        if (it->pack)
            fail(it->name, "template parameter pack must be last except for defaulted function parameters");
    decl.afterPack.assign(std::make_move_iterator(pack), std::make_move_iterator(decl.parameters.end()));
    decl.parameters.erase(pack, decl.parameters.end());
}

} // namespace advcc::cpp
