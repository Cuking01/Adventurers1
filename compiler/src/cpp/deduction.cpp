#include "numeric.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>
#include <span>

namespace advcc::cpp {
// Deduction sees tokens, not resolved types. Use the template's lexical
// context for namespace aliases, imported primaries and inline namespaces.
std::string Parser::patternName(Unit& unit, const Pattern& decl, const std::string& name) {
    Parser context(unit, {decl.name});
    context.space = decl.space;
    context.names = decl.context;
    return context.templateName(name);
}

// Identify a direct list parameter in its original lexical scope. A
// same-named class in another namespace must not acquire list semantics.
Parser::Tokens Parser::listPattern(Unit& unit, const Pattern& decl, Tokens pattern, bool allowAlias) {
    if (pattern.empty()) return {};
    std::size_t i = pattern[0].text == "const";
    bool absolute = i < pattern.size() && pattern[i].text == "::";
    if (absolute) ++i;
    if (i >= pattern.size()) return {};
    auto name = pattern[i++].text;
    while (i + 1 < pattern.size() && pattern[i].text == "::") {
        name += "::" + pattern[i + 1].text;
        i += 2;
    }
    if (i >= pattern.size() || pattern[i].text != "<") return {};
    if (!absolute && name != "std::initializer_list") name = patternName(unit, decl, name);
    if (name != "std::initializer_list") {
        if (!allowAlias) return {};
        auto it = unit.classTemplates.find(name);
        if (it == unit.classTemplates.end()) return {};
        const auto& alias = it->second;
        if (!alias.alias || alias.parameters.size() != 1 || alias.variadic()) return {};
        auto element = listPattern(unit, alias, alias.tokens, false);
        if (element.size() != 1 || element[0].text != alias.parameters[0].name.text) return {};
    }
    auto start = ++i;
    TemplateNesting depth{1};
    for (; i < pattern.size(); ++i) {
        depth.accept(pattern[i].text);
        if (!depth.at(0)) continue;
        auto element = pattern.subspan(start, i - start);
        for (++i; i < pattern.size(); ++i)
            if (pattern[i].text == "*" || pattern[i].text == "[") return {};
        return element;
    }
    return {};
}

struct Parser::Deduction {
    Unit& unit;
    const Pattern& decl;
    std::vector<TemplateArgument> bindings;
    std::size_t explicitCount;
    std::size_t packIndex{};
    // A later argument can establish or extend the pack. Keep trailing
    // deductions in separate slots so resizing it cannot overwrite them.
    std::vector<TemplateArgument> afterPack = std::vector<TemplateArgument>(decl.afterPack.size());
    std::size_t slot(std::size_t i) const { return decl.parameters[i].pack ? i + packIndex : i; }

    // A pack may be deduced by a trailing function parameter or inside
    // a class-template argument list. All its occurrences must agree.
    std::optional<std::size_t> extent{};
    bool resizePack(std::size_t size) {
        if (!decl.variadic() || (extent && *extent != size)) return false;
        if (decl.fixed() + size < explicitCount) return false;
        if (size > maxPackSize) fail(decl.name, "parameter pack size limit exceeded");
        extent = size;
        bindings.resize(decl.fixed() + size);
        return true;
    }

    TemplateArgument& typeArgument(std::size_t index) {
        const auto before = decl.parameters.size();
        return index < before ? bindings[index] : afterPack[index - before];
    }

    // For "class T, T N", a template-id supplies both N and its
    // declared type. An array extent supplies the value first. Only
    // infer size_t if every other occurrence left T undeduced.
    bool completeBounds() {
        auto finish = [&](const TemplateParameter& param, TemplateArgument& value) {
            if (!param.typeParameter || !value.bound()) return true;
            auto& type = typeArgument(*param.typeParameter);
            if (!type.bound()) type = {unit.types.natural};
            if (type.type != value.type && !type.type->integral()) return false;
            value.type = type.type;
            return true;
        };
        for (std::size_t i = explicitCount; i < bindings.size(); ++i)
            if (!finish(decl.parameter(i), bindings[i])) return false;
        for (std::size_t i = 0; i < afterPack.size(); ++i)
            if (!finish(decl.afterPack[i], afterPack[i])) return false;
        return true;
    }

    bool bind(const std::string& name, TemplateArgument value, bool arrayBound = false) {
        auto set = [&](const TemplateParameter& param, TemplateArgument& arg) {
            if (!param.accepts(value)) return false;
            if (param.typeParameter) {
                auto& type = typeArgument(*param.typeParameter);
                if (!arrayBound) {
                    if (type.bound() && type.type != value.type) return false;
                    type = {value.type};
                }
                if (arg.bound()) return arg.value == value.value;
            }
            if (value.value && param.valueType->tag != Tag::Auto) value.type = param.valueType;
            if (arg.bound()) return arg == value;
            arg = value;
            return true;
        };
        for (std::size_t i = 0; i < decl.parameters.size(); ++i) {
            const auto& param = decl.parameters[i];
            if (param.name.text != name) continue;
            auto index = slot(i);
            if (index >= bindings.size()) return false;
            if (index < explicitCount) return true; // allow ordinary conversions after explicit substitution
            return set(param, bindings[index]);
        }
        for (std::size_t i = 0; i < decl.afterPack.size(); ++i)
            if (decl.afterPack[i].name.text == name) return set(decl.afterPack[i], afterPack[i]);
        return true; // a concrete type is checked later by normal overload resolution
    }

    // Deduce through a direct alias or a class specialization. Replace
    // the alias formals by the patterns from the caller, not by concrete
    // types, so reordered arguments and trailing packs keep their identity.
    bool throughAlias(const std::string& name, const std::vector<Tokens>& nested, Ty actual, bool direct) {
        auto it = unit.classTemplates.find(decl.space + name);
        if (it == unit.classTemplates.end()) it = unit.classTemplates.find(name);
        if (it == unit.classTemplates.end() || !it->second.alias) return false;
        auto& alias = it->second;
        auto& tokens = alias.tokens;
        if (tokens.size() < 2) return false;
        // A constant alias (void_t) or a dependent nested type is a
        // non-deduced context. Validate its argument list once the other
        // formals have supplied the bindings.
        if (tokens.front().text == "typename" || tokens.front().text == "decltype" ||
            (tokens.size() == 2 && tokens.front().text == "void"))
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
        // Expand direct class aliases and aliases like R(A...) or
        // R(*)(A...). Require the latter to start with a type parameter,
        // so an arbitrary chain of aliases is never expanded recursively.
        bool pointer = direct && actual->pointer() && tokens[tokens.size() - 2].text == "*";
        auto object = pointer ? actual->sub : actual;
        std::vector<Token> pattern;
        std::size_t start = 0;
        if (object->tag == Tag::Record) {
            start = tokens.front().text == "const";
            auto primary = tokens[start++];
            while (start + 1 < tokens.size() && tokens[start].text == "::") {
                primary.text += "::" + tokens[start + 1].text;
                start += 2;
            }
            if (start + 2 >= tokens.size() || tokens[start].text != "<") return false;
            primary.text = Parser::patternName(unit, alias, primary.text);
            if (pointer) {
                auto type = unit.classTemplates.find(primary.text);
                if (type == unit.classTemplates.end() || type->second.alias) return false;
            } else if (primary.text != unit.declaration(object).primary)
                return false;
            pattern.push_back(primary);
        } else if (tokens[1].text != "(" || tokens[tokens.size() - 2].text != ")" ||
                   std::ranges::none_of(alias.parameters, [&](const auto& param) {
                       return param.name.text == tokens.front().text;
                   }))
            return false;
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
        return match(pattern, actual, false, pointer);
    }

    // Braced arguments are non-deduced except for array references and
    // std::initializer_list<P>. Deduce P separately from each element, so
    // inconsistent deductions fail, but explicitly supplied P may convert.
    bool listArray(Tokens element, Tokens bounds, const ArgumentType& actual) {
        if (!actual.elements || actual.elements->empty()) return true;
        if (bounds.size() < 3 || bounds[0].text != "[" || bounds[2].text != "]") return true;
        if (!bind(bounds[1].text, {unit.types.natural, actual.elements->size()}, true)) return false;
        bounds = bounds.subspan(3);
        for (const auto& item : *actual.elements) {
            if (bounds.empty()) {
                if (!argument(element, item)) return false;
            } else if (!listArray(element, bounds, item))
                return false;
        }
        return true;
    }

    bool argument(Tokens pattern, const ArgumentType& actual) {
        // A named operator T&() supplies the exact type-id, including
        // the reference. For operator U() this can deduce U = T&.
        if (actual.type && actual.type->reference() && decl.name.text.ends_with(conversionTemplate))
            return match(pattern, actual.type, false, false);
        if (!actual.elements) return match(pattern, actual.type, actual.lvalue);
        if (actual.elements->empty() || pattern.empty()) return true;
        TemplateNesting depth;
        for (std::size_t i = 0; i < pattern.size(); ++i) {
            if (depth.at(0) && pattern[i].text == "(" && i + 3 < pattern.size() &&
                (pattern[i + 1].text == "&" || pattern[i + 1].text == "&&")) {
                auto end = i + 2;
                if (pattern[end].kind == TokenKind::identifier) ++end;
                if (end + 1 < pattern.size() && pattern[end].text == ")" && pattern[end + 1].text == "[")
                    return listArray(pattern.first(i), pattern.subspan(end + 1), actual);
            }
            depth.accept(pattern[i].text);
        }
        auto element = Parser::listPattern(unit, decl, pattern);
        if (!element.empty())
            for (const auto& item : *actual.elements)
                if (!argument(element, item)) return false;
        return true;
    }

    // Match a function declarator before inspecting its pointer and
    // reference operators. A reference inside A... belongs to a parameter,
    // not to the enclosing R(A...) or R(*)(A...) type.
    std::optional<bool> signature(Tokens pattern, Ty actual, bool top) {
        if (pattern.empty() || pattern.back().text != ")") return {};
        auto opening = [](Tokens tokens) {
            unsigned depth = 0;
            for (auto i = tokens.size(); i--;) {
                if (tokens[i].text == ")") ++depth;
                if (tokens[i].text == "(" && !--depth) return i;
            }
            return std::size_t{};
        };
        auto open = opening(pattern);
        if (!open || pattern[open - 1].text == "decltype") return {};
        auto result = pattern.first(open);
        auto args = pattern.subspan(open + 1, pattern.size() - open - 2);
        if (!args.empty() &&
            (args.front().text == "*" || args.front().text == "&" || args.front().text == "&&"))
            return {}; // grouped declarator, e.g. T(*)
        if (result.back().text == ")") {
            auto group = opening(result);
            if (!group) return {};
            auto op = result[group + 1].text;
            if (op == "*") {
                if (actual->pointer())
                    actual = actual->sub;
                else if (!top)
                    return false;
            } else if (op == "&" || op == "&&") {
                if (!top) {
                    if (!actual->reference() || (actual->tag == Tag::RReference) != (op == "&&"))
                        return false;
                    actual = actual->sub;
                }
            } else
                return {};
            result = result.first(group);
        } else if (top && actual->pointer())
            actual = actual->sub;
        if (actual->tag != Tag::Function || !match(result, actual->sub, false, false)) return false;

        auto& params = actual->parameters;
        if (args.empty() || (args.size() == 1 && args.front().text == "void")) return params.empty();
        std::size_t start = 0, index = 0;
        TemplateNesting nesting;
        for (std::size_t i = 0; i <= args.size(); ++i) {
            if (i != args.size()) {
                nesting.accept(args[i].text);
                if (args[i].text != "," || !nesting.at(0)) continue;
            }
            auto param = args.subspan(start, i - start);
            if (param.empty()) return false;
            if (param.back().text == "...") {
                if (i != args.size() || !resizePack(params.size() - index)) return false;
                param = param.first(param.size() - 1);
                auto saved = packIndex;
                for (packIndex = 0; index < params.size(); ++packIndex, ++index)
                    if (!match(param, params[index], false, false)) return false;
                packIndex = saved;
            } else if (index == params.size() || !match(param, params[index++], false, false))
                return false;
            start = i + 1;
        }
        return index == params.size();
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
            for (const auto& param : decl.afterPack)
                dependent |= std::ranges::find(pattern, param.name.text, &Token::text) != pattern.end();
            if (!dependent) return true;
        }
        if (auto matched = signature(pattern, actual, top)) return *matched;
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
        auto argumentType = actual;
        std::size_t pos = 0;
        bool cv = false;
        while (pos < pattern.size() && (pattern[pos].text == "const" || pattern[pos].text == "typename")) {
            if (pattern[pos].text == "const") cv = true;
            ++pos;
        }
        if (pos >= pattern.size()) return false;
        auto idStart = pos;
        auto head = pattern[pos++].text;
        while (pos + 1 < pattern.size() && pattern[pos].text == "::") {
            head += "::" + pattern[pos + 1].text;
            pos += 2;
        }
        std::vector<Tokens> nested;
        if (pos < pattern.size() && pattern[pos].text == "<") {
            std::size_t start = ++pos;
            TemplateNesting depth{1};
            while (pos < pattern.size() && depth.angles > 0) {
                auto& op = pattern[pos].text;
                depth.accept(op);
                if (depth.angles <= 0 || (op == "," && depth.at(1))) {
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
                if (!bind(pattern[i + 1].text, {t.natural, actual->count}, true)) return false;
                actual = actual->sub;
                i += 2;
            }
        }
        if (depth || !peel()) return false;
        if (cv && (actual->reference() || (!top && actual->tag == Tag::Function))) return false;
        bool allowBases =
            top && actual->tag == Tag::Record &&
            (actual == argumentType || (argumentType->pointer() && actual == argumentType->sub));
        if (cv) actual = t.plain(actual);
        if (nested.empty()) {
            // A constructor's T&& does not forward when T belongs to
            // the class being deduced. A written guide has its own T.
            if (forwarding && place && !cv && !pointer) {
                bool classParameter =
                    decl.implicitGuide() &&
                    std::ranges::any_of(unit.classTemplates.at(decl.deductionTarget).parameters,
                                        [&](const auto& parameter) { return parameter.name.text == head; });
                if (!classParameter) actual = t.reference(actual);
            }
            return bind(head, {actual});
        }
        // The derived-class alternative is only for a top-level class
        // template-id or a single pointer to one. It does not apply inside
        // other template arguments, partial specializations or T**.
        if (!allowBases || (!unit.declaration(actual).pending && unit.declaration(actual).bases.empty()))
            return classId(head, nested, actual, top && actual == argumentType);
        return withBases(head, nested, actual, pattern.subspan(idStart, pos - idStart));
    }

    // On ordinary calls conversion ranking checks fixed type components.
    // Here they can disambiguate bases before any specialization is formed.
    // For example Pair<int,T> matches only one of Pair<int,Y>, Pair<X,Y>.
    bool confirms(Tokens id, Ty type) {
        for (std::size_t i = 0; i < decl.fixed(); ++i)
            if (!bindings[i].bound() && std::ranges::any_of(id, [&](const auto& token) {
                    return token.text == decl.parameters[i].name.text;
                }))
                return true; // a non-deduced context depends on another argument
        for (std::size_t i = 0; i < afterPack.size(); ++i)
            if (!afterPack[i].bound() &&
                std::ranges::find(id, decl.afterPack[i].name.text, &Token::text) != id.end())
                return true;
        Parser parser(unit, {decl.name});
        parser.substituting = true;
        Instance values{bindings, "$base" + std::to_string(unit.uniqueName++)};
        values.afterPack = afterPack;
        parser.bindParameters(decl, values);
        try {
            auto substituted = parser.substitute(id, packIndex);
            return unit.types.plain(substituted.typeId()) == type && substituted.end();
        } catch (const SubstitutionFailure&) {
            return false;
        }
    }

    bool withBases(const std::string& head, const std::vector<Tokens>& nested, Ty actual, Tokens id) {
        auto selected = [&](Deduction& result) {
            bindings = std::move(result.bindings);
            afterPack = std::move(result.afterPack);
            extent = result.extent;
            return true;
        };
        auto direct = *this;
        if (direct.classId(head, nested, actual)) {
            const auto& rec = unit.declaration(actual);
            if (rec.pending || rec.primary != Parser::patternName(unit, decl, head) ||
                direct.confirms(id, unit.types.plain(actual)))
                return selected(direct);
        }

        // Only try bases when ordinary deduction fails. Process each class
        // before its own bases, even in a non-virtual diamond. A matching
        // class hides all its ancestors. Access and unique base subobjects
        // are checked by the usual conversion after deduction.
        std::set<Ty> visited;
        std::vector<Ty> order;
        auto append = [&](auto&& self, Ty type) -> void {
            if (!visited.insert(type).second) return;
            for (auto edge : unit.record(type).bases)
                self(self, edge.type);
            order.push_back(type);
        };
        for (auto edge : unit.record(actual).bases)
            append(append, edge.type);
        std::set<Ty> hidden;
        std::optional<Deduction> match;
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            Ty base = *it;
            if (!hidden.contains(base)) {
                auto trial = *this;
                if (!trial.classId(head, nested, base) || !trial.confirms(id, base)) continue;
                if (match) return false;
                match.emplace(std::move(trial));
            }
            for (auto edge : unit.record(base).bases)
                hidden.insert(edge.type);
        }
        return match && selected(*match);
    }

    bool classId(std::string head, const std::vector<Tokens>& nested, Ty actual, bool direct = false) {
        // In C<T>, C can be a parameter of this function or one already
        // bound by an enclosing class. Deduce the primary independently
        // from the arguments, preserving the identity of explicitly
        // supplied alias templates.
        auto matches = [&](const auto& p) { return p.head && p.name.text == head; };
        auto param = std::ranges::find_if(decl.parameters, matches);
        if (param != decl.parameters.end() || std::ranges::any_of(decl.afterPack, matches)) {
            auto index = param == decl.parameters.end() ? explicitCount
                                                        : slot(std::size_t(param - decl.parameters.begin()));
            if (index < explicitCount && bindings[index].primary)
                head = bindings[index].primary->name.text;
            else {
                if (actual->tag != Tag::Record) return false;
                auto source = unit.classTemplates.find(unit.declaration(actual).primary);
                if (source == unit.classTemplates.end() || !bind(head, {nullptr, {}, &source->second}))
                    return false;
                head = source->first;
            }
        } else
            head = Parser::patternName(unit, decl, head);
        if (actual->tag != Tag::Record) return throughAlias(head, nested, actual, direct);
        auto& rec = unit.declaration(actual);
        if (rec.primary != head) return throughAlias(head, nested, actual, direct);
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
    if (!deduce.completeBounds() ||
        std::ranges::any_of(deduce.bindings, [](const auto& arg) { return !arg.bound(); }))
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
        if (probe.value && concrete.value && probe.type->tag != Tag::Record &&
            concrete.type->tag != Tag::Record) {
            auto converted =
                castConstant(unit.types, pattern.name, {probe.type, *probe.value}, concrete.type);
            if (converted.bits != *concrete.value) return std::nullopt;
        } else if (probe != concrete)
            return std::nullopt;
    }
    if (!pattern.leadingConstraint.empty()) {
        Parser check(unit, {{TokenKind::end, {}, pattern.name.location}});
        check.bindParameters(pattern, bindings);
        if (!check.constraint(pattern.leadingConstraint, true)) return std::nullopt;
    }
    return bindings;
}

std::optional<Parser::FunctionArguments>
Parser::deduceFunction(Unit& unit, const Pattern& pattern, const std::vector<TemplateArgument>& arguments,
                       const std::vector<ArgumentType>& actual) {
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
        ok = deduce.argument(pattern.formals[std::min(i, fixed)], actual[i]);
    }
    if (ok) ok = deduce.completeBounds();
    for (std::size_t i = 0; ok && i < deduce.bindings.size(); ++i)
        ok = deduce.bindings[i].bound() || !pattern.parameter(i).fallback.empty();
    for (std::size_t i = 0; ok && i < deduce.afterPack.size(); ++i)
        ok = deduce.afterPack[i].bound() || !pattern.afterPack[i].fallback.empty();
    if (!ok) return std::nullopt;
    return FunctionArguments{std::move(deduce.bindings), std::move(deduce.afterPack)};
}

std::vector<Function*> Parser::specialize(Unit& unit, const Token& name,
                                          const std::vector<TemplateArgument>& arguments,
                                          const std::vector<ArgumentType>& actual,
                                          const ImportedFunctions* visible) {
    std::vector<Function*> matches;
    for (auto& pattern : unit.functionTemplates.at(name.text)) {
        if (visible && !visible->templates.contains(&pattern)) continue;
        auto bindings = deduceFunction(unit, pattern, arguments, actual);
        if (!bindings) continue;
        try {
            auto& instance = instantiateDeduced(unit, pattern, std::move(*bindings), true);
            if (!instance.function) fail(name, "recursive incomplete function template");
            matches.push_back(instance.function);
        } catch (const SubstitutionFailure&) {
            continue;
        }
    }
    if (auto it = unit.inheritedTemplates.find(name.text);
        it != unit.inheritedTemplates.end() && !actual.empty()) {
        auto& imported = it->second;
        auto& owner = unit.record(imported.owner);
        for (auto& source : imported.sources) {
            auto key = name;
            key.text = source;
            // Reuse the selected base specialization, including its lexical
            // bindings and constraints. Each derived receiver gets a separate
            // wrapper, cached even when a derived overload hides it.
            for (auto fn : specialize(unit, key, arguments, actual)) {
                if (actual.size() == 1 && actual.front().type &&
                    unit.base(actual.front().type, fn->original().owner))
                    continue;
                auto [entry, added] = imported.instances.try_emplace(fn);
                if (added) entry->second = inheritConstructor(unit, owner, fn, true);
                if (auto forward = entry->second) matches.push_back(forward);
            }
        }
    }
    return matches;
}
} // namespace advcc::cpp
