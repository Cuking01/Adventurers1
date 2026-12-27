#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>
#include <span>

namespace advcc::cpp {
namespace {
using Tokens = std::span<const Token>;

struct Deduction {
    Unit& unit;
    const Pattern& decl;
    std::vector<TemplateArgument> bindings;
    std::size_t explicitCount;
    std::size_t packIndex{};
    std::size_t slot(std::size_t i) const { return decl.parameters[i].pack ? i + packIndex : i; }

    // A pack may be deduced by a trailing function parameter or inside
    // a class-template argument list. All its occurrences must agree.
    std::optional<std::size_t> extent{};
    bool resizePack(std::size_t size) {
        if (!decl.variadic() || (extent && *extent != size)) return false;
        if (decl.fixed() + size < explicitCount) return false;
        if (size > 256) fail(decl.name, "parameter pack size limit exceeded");
        extent = size;
        bindings.resize(decl.fixed() + size);
        return true;
    }

    bool bind(const std::string& name, TemplateArgument value) {
        for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
            const auto& param = decl.parameters[i];
            if (param.name.text != name) continue;
            auto index = slot(i);
            if (index >= bindings.size()) return false;
            if (index < explicitCount) return true; // allow ordinary conversions after explicit substitution
            if (!param.accepts(value)) return false;
            if (value.value && param.valueType->tag != Tag::Auto) value.type = param.valueType;
            if (bindings[index].bound()) return bindings[index] == value;
            bindings[index] = value;
            return true;
        }
        return true; // a concrete type is checked later by normal overload resolution
    }

    // Deduce through a direct alias or a class specialization. Replace
    // the alias formals by the patterns from the caller, not by concrete
    // types, so reordered arguments and trailing packs keep their identity.
    bool throughAlias(const std::string& name, const std::vector<Tokens>& nested, Ty actual) {
        auto it = unit.classTemplates.find(decl.space + name);
        if (it == unit.classTemplates.end()) it = unit.classTemplates.find(name);
        if (it == unit.classTemplates.end() || !it->second.alias) return false;
        auto& alias = it->second;
        auto& tokens = alias.tokens;
        // A constant alias (void_t) or a dependent nested type is a
        // non-deduced context. Validate its argument list once the other
        // formals have supplied the bindings.
        if (tokens.front().text == "typename" || (tokens.size() == 2 && tokens.front().text == "void"))
            return true;
        if (nested.size() < alias.fixed() || (!alias.variadic() && nested.size() != alias.fixed()))
            return false;
        // A supplied alias can erase the class-id entirely (Identity<T>
        // and Pointer<T>). Keep deduction for the ordinary pointer form.
        if (alias.fixed() == 1 && !alias.variadic() && !nested.front().empty()) {
            const auto& source = alias.parameters.front().name.text;
            std::size_t id = tokens.front().text == "const";
            if (id + 1 < tokens.size() && tokens[id].text == source &&
                std::all_of(tokens.begin() + id + 1, tokens.end() - 1,
                            [](const auto& t) { return t.text == "*" || t.text == "const"; })) {
                std::vector<Token> expanded(tokens.begin(), tokens.begin() + id);
                expanded.insert(expanded.end(), nested.front().begin(), nested.front().end());
                expanded.insert(expanded.end(), tokens.begin() + id + 1, tokens.end() - 1);
                return match(expanded, actual, false, false);
            }
        }
        if (actual->tag != Tag::Record) return false;
        auto primary = tokens.front();
        std::size_t start = 1;
        while (start + 1 < tokens.size() && tokens[start].text == "::") {
            primary.text += "::" + tokens[start + 1].text;
            start += 2;
        }
        if (start + 2 >= tokens.size() || tokens[start].text != "<") return false;
        if (unit.classTemplates.contains(alias.space + primary.text))
            primary.text = alias.space + primary.text;
        if (primary.text != unit.declaration(actual).primary) return false;
        std::vector<Token> pattern{primary};
        for (std::size_t i = start; i + 1 < tokens.size(); ++i) {
            const auto& token = tokens[i];
            auto param = std::ranges::find_if(alias.parameters,
                                              [&](const auto& p) { return p.name.text == token.text; });
            if (param == alias.parameters.end()) {
                pattern.push_back(token);
                continue;
            }
            auto slot = std::size_t(param - alias.parameters.begin());
            if (param->pack && tokens[++i].text != "...") return false;
            auto end = param->pack ? nested.size() : slot + 1;
            for (auto j = slot; j < end; ++j) {
                if (j != slot) pattern.push_back({TokenKind::symbol, ",", token.location});
                pattern.insert(pattern.end(), nested[j].begin(), nested[j].end());
                if (pattern.size() > 65536) fail(token, "alias deduction token limit exceeded");
            }
        }
        return match(pattern, actual, false, false);
    }

    bool match(Tokens pattern, Ty actual, bool place, bool top = true) {
        // A concrete formal is checked by overload resolution, which may
        // allow an implicit conversion such as nullptr to a pointer.
        if (top) {
            bool dependent = false;
            for (std::size_t i = 0; i < decl.parameters.size(); ++i)
                dependent |= slot(i) >= explicitCount && std::ranges::any_of(pattern, [&](auto& token) {
                                 return token.text == decl.parameters[i].name.text;
                             });
            if (!dependent) return true;
        }
        auto& t = unit.types;
        bool ref = false, forwarding = false;
        std::size_t angle = 0;
        for (const auto& token : pattern) {
            if (token.text == "<") ++angle;
            if (angle) {
                if (token.text == ">") --angle;
                if (token.text == ">>") angle = angle > 1 ? angle - 2 : 0;
                continue;
            }
            if (token.text == "&" || token.text == "&&") ref = true;
            if (token.text == "&&") forwarding = true;
        }
        if (!top && ref) {
            if (!actual->reference() || (actual->tag == Tag::RReference) != forwarding) return false;
            actual = actual->sub;
        }
        if (top && !ref) {
            if (actual->tag == Tag::Array)
                actual = t.pointer(actual->sub);
            else if (actual->tag == Tag::Function)
                actual = t.pointer(actual);
            else
                actual = t.plain(actual);
        }
        std::size_t pos = 0;
        bool cv = false;
        while (pos < pattern.size() && (pattern[pos].text == "const" || pattern[pos].text == "typename")) {
            if (pattern[pos].text == "const") cv = true;
            ++pos;
        }
        if (pos >= pattern.size()) return false;
        auto head = pattern[pos++].text;
        while (pos + 1 < pattern.size() && pattern[pos].text == "::") {
            head += "::" + pattern[pos + 1].text;
            pos += 2;
        }
        std::vector<Tokens> nested;
        if (pos < pattern.size() && pattern[pos].text == "<") {
            std::size_t start = ++pos;
            unsigned depth = 1;
            while (pos < pattern.size() && depth) {
                auto& op = pattern[pos].text;
                if (op == "<") ++depth;
                if (op == ">") --depth;
                if (op == ">>") depth = depth > 1 ? depth - 2 : 0;
                if (!depth || (op == "," && depth == 1)) {
                    nested.push_back(pattern.subspan(start, pos - start));
                    start = pos + 1;
                }
                ++pos;
            }
        }
        bool pointer = false;
        // Walk an array declarator outwards from its name. Suffixes bind
        // first within each parenthesis group, then pointer prefixes in
        // reverse order. T*[N] and T(*)[N] therefore peel different layers.
        struct Prefix {
            std::size_t at, depth;
        };
        std::vector<Prefix> prefixes;
        std::size_t depth = 0;
        auto peel = [&] {
            while (!prefixes.empty() && prefixes.back().depth == depth) {
                auto i = prefixes.back().at;
                prefixes.pop_back();
                if (i >= pos + 2 && pattern[i - 1].text == "::") {
                    if (!actual->memberPointer() || !bind(pattern[i - 2].text, {unit.memberClass(actual)}))
                        return false;
                } else if (!actual->pointer()) {
                    return false;
                }
                actual = actual->sub;
            }
            return true;
        };
        for (std::size_t i = pos; i < pattern.size(); ++i) {
            auto& op = pattern[i].text;
            if (op == "const" && !pointer) cv = true;
            // T (&&)[N] binds an rvalue array. Its element T never becomes
            // a reference even if the caller passed an lvalue array.
            if (op == "[") forwarding = false;
            if (op == "(") ++depth;
            if (op == ")") {
                if (!depth || !peel()) return false;
                --depth;
            }
            if (op == "*") {
                pointer = true;
                prefixes.push_back({i, depth});
            }
            if (op == "[" && i + 1 < pattern.size() && pattern[i + 1].text == "]") {
                // Zero is the internal marker for an unknown bound. It
                // cannot bind a non-type argument and form an array T[0].
                if (actual->tag != Tag::Array || actual->count) return false;
                actual = actual->sub;
                ++i;
            } else if (op == "[" && i + 2 < pattern.size() && pattern[i + 2].text == "]") {
                if (actual->tag != Tag::Array || !actual->count) return false;
                if (!bind(pattern[i + 1].text, {t.natural, actual->count})) return false;
                actual = actual->sub;
                i += 2;
            }
        }
        if (depth || !peel()) return false;
        if (cv && (actual->reference() || (!top && actual->tag == Tag::Function))) return false;
        if (cv) actual = t.plain(actual);
        if (nested.empty()) {
            // A constructor's T&& does not forward when T belongs to
            // the class being deduced. A written guide has its own T.
            if (forwarding && place && !cv && !pointer && !decl.implicitGuide) actual = t.reference(actual);
            return bind(head, {actual});
        }
        // In C<T>, C can be a parameter of this function or one already
        // bound by an enclosing class. Deduce the primary independently
        // from the arguments, preserving the identity of explicitly
        // supplied alias templates.
        auto param = std::ranges::find_if(decl.parameters,
                                          [&](const auto& p) { return p.head && p.name.text == head; });
        if (param != decl.parameters.end()) {
            auto index = slot(std::size_t(param - decl.parameters.begin()));
            if (index < explicitCount && bindings[index].primary)
                head = bindings[index].primary->name.text;
            else {
                if (actual->tag != Tag::Record) return false;
                auto source = unit.classTemplates.find(unit.declaration(actual).primary);
                if (source == unit.classTemplates.end() || !bind(head, {nullptr, {}, &source->second}))
                    return false;
                head = source->first;
            }
        } else {
            for (auto scope = decl.context.rbegin(); scope != decl.context.rend(); ++scope)
                if (scope->templateHeads.contains(head)) {
                    head = scope->imports.at(head);
                    break;
                }
        }
        if (actual->tag != Tag::Record) return throughAlias(head, nested, actual);
        auto& rec = unit.declaration(actual);
        if (rec.primary != head && rec.primary != decl.space + head)
            return throughAlias(head, nested, actual);
        if (nested.size() == 1 && nested.front().empty()) return true;
        bool tail = !nested.back().empty() && nested.back().back().text == "...";
        auto fixed = nested.size() - tail;
        if (fixed > rec.arguments.size()) return false;
        if (tail && !resizePack(rec.arguments.size() - fixed)) return false;
        auto saved = packIndex;
        for (std::size_t i = 0; i < (tail ? rec.arguments.size() : fixed); ++i) {
            auto args = nested[std::min(i, fixed)];
            if (i >= fixed) {
                packIndex = i - fixed;
                args = args.first(args.size() - 1);
            }
            if (args.empty()) return false;
            if (rec.arguments[i].value || rec.arguments[i].primary) {
                if (!bind(args[0].text, rec.arguments[i])) return false;
            } else if (!match(args, rec.arguments[i].type, false, false))
                return false;
        }
        packIndex = saved;
        return true;
    }
};
} // namespace

// Unlike calls, partial specializations match exact types. Deduce a
// candidate substitution, then parse its argument patterns with those
// bindings to check concrete parts and cv-qualifiers as well.
std::optional<Instance> Parser::partialMatch(Unit& unit, const Pattern& pattern, const Instance& args) {
    auto fixed = pattern.formals.size() - pattern.parameterPack;
    if (args.arguments.size() < fixed || (!pattern.parameterPack && args.arguments.size() != fixed))
        return std::nullopt;
    Deduction deduce{unit, pattern, {}, 0};
    deduce.bindings.resize(pattern.fixed());
    if (pattern.parameterPack && !deduce.resizePack(args.arguments.size() - fixed)) return std::nullopt;
    for (std::size_t i = 0; i < args.arguments.size(); ++i) {
        if (i >= fixed) deduce.packIndex = i - fixed;
        auto& arg = args.arguments[i];
        auto& formal = pattern.formals[std::min(i, fixed)];
        if (arg.value || arg.primary) {
            if (formal.size() == 1 && !deduce.bind(formal[0].text, arg)) return std::nullopt;
        } else if (!deduce.match(formal, arg.type, false, false))
            return std::nullopt;
    }
    if (std::ranges::any_of(deduce.bindings, [](const auto& arg) { return !arg.bound(); }))
        return std::nullopt;
    Instance bindings{std::move(deduce.bindings), args.name + "$partial"};
    for (std::size_t i = 0; i < args.arguments.size(); ++i) {
        auto tokens = pattern.formals[std::min(i, fixed)];
        tokens.push_back({TokenKind::end, {}, pattern.name.location});
        Parser parser(unit, std::move(tokens));
        parser.bindParameters(pattern, bindings);
        parser.substituting = true;
        auto parse = [](Parser& p) {
            auto probe = p.templateArgument();
            if (!p.end()) fail(p.peek(), "unexpected partial specialization suffix");
            return probe;
        };
        TemplateArgument probe;
        try {
            if (i < fixed)
                probe = parse(parser);
            else {
                auto child = parser.substitute(pattern.formals.back(), i - fixed);
                probe = parse(child);
            }
        } catch (const SubstitutionFailure&) {
            return std::nullopt;
        }
        auto& concrete = args.arguments[i];
        if (probe.value && concrete.value) {
            auto converted =
                castConstant(unit.types, pattern.name, {probe.type, *probe.value}, concrete.type);
            if (converted.bits != *concrete.value) return std::nullopt;
        } else if (probe != concrete)
            return std::nullopt;
    }
    return bindings;
}

std::optional<std::vector<TemplateArgument>>
Parser::deduceFunction(Unit& unit, const Pattern& pattern, const std::vector<TemplateArgument>& arguments,
                       const std::vector<std::pair<Ty, bool>>& actual) {
    auto fixed = pattern.formals.size() - pattern.parameterPack;
    if (pattern.required > actual.size() || (!pattern.parameterPack && fixed < actual.size()) ||
        (!pattern.variadic() && arguments.size() > pattern.fixed()))
        return std::nullopt;
    Deduction deduce{unit, pattern, arguments, arguments.size()};
    deduce.bindings.resize(std::max(pattern.fixed(), arguments.size()));
    if (pattern.parameterPack && !deduce.resizePack(actual.size() > fixed ? actual.size() - fixed : 0))
        return std::nullopt;
    bool ok = true;
    for (std::size_t i = 0; i < arguments.size(); ++i)
        ok &= pattern.parameter(i).accepts(arguments[i]);
    for (std::size_t i = 0; ok && i < actual.size(); ++i) {
        if (i >= fixed) deduce.packIndex = i - fixed;
        ok = deduce.match(pattern.formals[std::min(i, fixed)], actual[i].first, actual[i].second);
    }
    for (std::size_t i = 0; ok && i < deduce.bindings.size(); ++i)
        ok = deduce.bindings[i].bound() || !pattern.parameter(i).fallback.empty();
    if (!ok) return std::nullopt;
    return std::move(deduce.bindings);
}

std::vector<Function*> Parser::specialize(Unit& unit, const Token& name,
                                          const std::vector<TemplateArgument>& arguments,
                                          const std::vector<std::pair<Ty, bool>>& actual) {
    std::vector<Function*> matches;
    for (auto& pattern : unit.functionTemplates.at(name.text)) {
        auto bindings = deduceFunction(unit, pattern, arguments, actual);
        if (!bindings) continue;
        try {
            auto& instance = instantiate(unit, pattern, std::move(*bindings), true);
            if (!instance.function) fail(name, "recursive incomplete function template");
            matches.push_back(instance.function);
        } catch (const SubstitutionFailure&) {
            continue;
        }
    }
    return matches;
}
} // namespace advcc::cpp
