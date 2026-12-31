#include "parser.hpp"
#include "array_init.hpp"
#include "numeric.hpp"

#include <algorithm>
#include <array>

namespace advcc::cpp {
namespace {
bool oneOf(std::string_view value, std::initializer_list<std::string_view> set) {
    return std::find(set.begin(), set.end(), value) != set.end();
}

bool builtin(std::string_view s) {
    return oneOf(s, {"bool", "char", "int", "unsigned", "signed", "long", "double", "void", "auto"});
}

bool keyword(std::string_view s) {
    return builtin(s) || oneOf(s, {"if",           "else",       "for",           "while",
                                   "do",           "case",       "default",       "switch",
                                   "return",       "continue",   "break",         "class",
                                   "struct",       "enum",       "union",         "namespace",
                                   "using",        "const",      "volatile",      "static",
                                   "thread_local", "extern",     "constexpr",     "consteval",
                                   "constinit",    "inline",     "typename",      "typedef",
                                   "new",          "delete",     "static_assert", "sizeof",
                                   "alignof",      "this",       "true",          "false",
                                   "nullptr",      "template",   "virtual",       "public",
                                   "protected",    "private",    "friend",        "operator",
                                   "try",          "catch",      "throw",         "goto",
                                   "asm",          "requires",   "noexcept",      "mutable",
                                   "auto",         "explicit",   "static_cast",   "reinterpret_cast",
                                   "dynamic_cast", "const_cast", "decltype",      "float",
                                   "short",        "typeid",     "concept"});
}
} // namespace

// A non-type parameter can use a dependent alias before that alias has
// concrete arguments. Keep the small type-id and parse it once per binding.
std::vector<Token> Parser::dependentValueType(const Pattern& decl) {
    if (decl.parameters.empty() || (at("typename") && peek(2).text != "::" && peek(2).text != "<")) return {};
    auto start = pos;
    // A later non-type parameter may use decltype(I) even when I
    // itself has an auto type that is only known during substitution.
    if (at("decltype") && peek(1).text == "(" && peek(3).text == ")" &&
        std::ranges::any_of(decl.parameters,
                            [&](const auto& p) { return p.valueType && p.name.text == peek(2).text; })) {
        pos += 4;
        std::vector<Token> result(tokens.begin() + start, tokens.begin() + pos);
        result.push_back({TokenKind::end, {}, peek().location});
        return result;
    }
    // Retain the whole M C::* type until both earlier template
    // parameters have been bound, including a concrete M such as int.
    if (peek().kind == TokenKind::identifier && peek(1).kind == TokenKind::identifier &&
        peek(2).text == "::" && peek(3).text == "*") {
        pos += 4;
        std::vector<Token> result(tokens.begin() + start, tokens.begin() + pos);
        result.push_back({TokenKind::end, {}, peek().location});
        return result;
    }
    bool namedType = eat("typename");
    if (peek().kind != TokenKind::identifier || keyword(peek().text)) {
        pos = start;
        return {};
    }
    auto name = qualifiedName();
    if (at("<") && unit.classTemplates.contains(templateName(name.text))) {
        take();
        TemplateNesting depth{1};
        while (!depth.at(0)) {
            if (end() || !depth.valid()) fail(name, "unterminated template parameter type");
            if (at(">>") && depth.at(1)) {
                // The other half belongs to the enclosing parameter list.
                closeAngle();
                std::vector<Token> result(tokens.begin() + start, tokens.begin() + pos);
                result.push_back(peek());
                result.push_back({TokenKind::end, {}, name.location});
                return result;
            }
            depth.accept(take().text);
        }
        if (eat("::")) qualifiedName();
    } else if (!name.text.contains("::") || (!namedType && findType(name.text))) {
        pos = start;
        return {};
    }
    std::vector<Token> result(tokens.begin() + start, tokens.begin() + pos);
    result.push_back({TokenKind::end, {}, name.location});
    return result;
}

Token Parser::take() {
    if (end()) fail(peek(), "unexpected end of file");
    return tokens[pos++];
}
bool Parser::eat(std::string_view text) {
    if (!at(text)) return false;
    ++pos;
    return true;
}
Token Parser::expect(std::string_view text) {
    if (!at(text)) fail(peek(), "expected '" + std::string(text) + "', got '" + peek().text + "'");
    return take();
}
Token Parser::identifier() {
    if (peek().kind != TokenKind::identifier || keyword(peek().text)) fail(peek(), "expected an identifier");
    return take();
}
Token Parser::qualifiedName(bool* templateKeyword, Ty* conversion) {
    bool absolute = eat("::");
    auto name = at("operator") ? operatorName(conversion) : identifier();
    while (at("::") && peek(1).text != "*") {
        take();
        bool disambiguator = eat("template");
        if (templateKeyword) *templateKeyword = disambiguator;
        if (at("operator")) {
            name.text += "::" + operatorName(conversion).text;
            break;
        }
        name.text += "::" + identifier().text;
    }
    if (absolute) name.text = "::" + name.text;
    return name;
}

bool Parser::startsType(std::size_t offset, TypeUse use) const {
    auto followsType = [&](std::size_t next) {
        if (use == TypeUse::expression) return true;
        if (peek(next).text == "{") return false;
        if (use == TypeUse::typeId && peek(next).text == "(") {
            // In (T(x)) and sizeof(T(x)), the inner parentheses normally
            // build a value. Keep abstract declarators like T(*)[3] and
            // T(*)(int) on the type path, but not T(*ptr).
            ++next;
            while (peek(next).text == "(")
                ++next;
            if (memberPointerStart(next)) return true;
            if (!oneOf(peek(next).text, {"*", "&", "&&"})) return false;
            while (oneOf(peek(next).text, {"*", "&", "&&", "const"}))
                ++next;
            return oneOf(peek(next).text, {")", "[", "("});
        }
        if ((use != TypeUse::controlHeader && use != TypeUse::statement) || peek(next).text != "(")
            return true;
        if (use == TypeUse::statement) {
            // Prefer declarations in T(x); and T(*p)(int);, but T(1),
            // T(a,b) and T(a).member() can only be expressions. Probe
            // tokens without registering a speculative local or class.
            auto core = next + 1;
            while (oneOf(peek(core).text, {"(", "*", "&", "&&", "const"}))
                ++core;
            if (memberPointerStart(core)) return true;
            if (peek(core).kind != TokenKind::identifier || keyword(peek(core).text)) return false;
            if (!oneOf(peek(core + 1).text, {")", "(", "["})) return false;
        }
        // A functional cast such as bool(*p) is an expression. Parenthesized
        // declarators instead continue into an initializer, suffix or range.
        ++next;
        int depth = 1;
        while (depth && peek(next).kind != TokenKind::end) {
            auto& op = peek(next++).text;
            if (op == "(") ++depth;
            if (op == ")") --depth;
        }
        if (use == TypeUse::statement && oneOf(peek(next).text, {";", ","})) return true;
        return oneOf(peek(next).text, {"=", "{", "(", "[", ":"});
    };
    auto& s = peek(offset).text;
    if (builtin(s)) return use == TypeUse::ordinary || followsType(offset + 1);
    if ((use == TypeUse::typeId || use == TypeUse::statement || use == TypeUse::controlHeader) &&
        (s == "decltype" || s == "__underlying_type") && peek(offset + 1).text == "(") {
        offset += 2;
        int depth = 1;
        while (depth && peek(offset).kind != TokenKind::end) {
            auto& op = peek(offset++).text;
            if (op == "(") ++depth;
            if (op == ")") --depth;
        }
        return followsType(offset);
    }
    if (s == "typename" || s == "decltype" || s == "__underlying_type" ||
        oneOf(s, {"const", "struct", "class", "union", "enum", "volatile", "short", "float"}))
        return true;
    if (s == "::") ++offset;
    if (peek(offset).kind != TokenKind::identifier) return false;
    auto name = (s == "::" ? "::" : "") + peek(offset++).text;
    while (peek(offset).text == "::" && peek(offset + 1).kind == TokenKind::identifier) {
        if (peek(offset + 1).text == "template") ++offset;
        name += "::" + peek(offset + 1).text;
        offset += 2;
    }
    if (use == TypeUse::statement || use == TypeUse::controlHeader) {
        auto conceptName = unit.variableTemplates.find(resolveName(name));
        if (conceptName != unit.variableTemplates.end() && conceptName->second.concept_) {
            // A concept-id can also begin an ordinary expression.
            if (peek(offset).text == "<") {
                TemplateNesting depth;
                do {
                    if (peek(offset).kind == TokenKind::end) return false;
                    depth.accept(peek(offset++).text);
                    if (!depth.valid()) return false;
                } while (!depth.at(0));
            }
            return oneOf(peek(offset).text, {"auto", "decltype"});
        }
    }
    if (peek(offset).text == "<" && unit.classTemplates.contains(templateName(name))) {
        if (use == TypeUse::expression) return true;
        // Name lookup distinguishes List<T>::value_type from List<T>::size.
        // Materialize the specialization only when a qualifier follows it.
        auto first = offset;
        TemplateNesting depth{1};
        ++offset;
        while (depth.angles > 0 && peek(offset).kind != TokenKind::end)
            depth.accept(peek(offset++).text);
        // The second half of ">>" closes an enclosing template-id.
        // A following brace belongs to that outer construction.
        if (depth.angles < 0) return true;
        if (peek(offset).text != "::") return followsType(offset);
        if (discarded) return false;
        std::vector<Token> arguments(tokens.begin() + pos + first, tokens.begin() + pos + offset);
        arguments.push_back({TokenKind::end, {}, peek(offset).location});
        Parser probe(unit, std::move(arguments));
        probe.space = space;
        probe.names = names;
        probe.substituting = substituting;
        auto type = probe.specializeClass({TokenKind::identifier, name, peek(first).location});
        auto qualified = type->name;
        while (peek(offset).text == "::" && peek(offset + 1).kind == TokenKind::identifier) {
            if (peek(offset + 1).text == "template") ++offset;
            qualified += "::" + peek(offset + 1).text;
            offset += 2;
            if (peek(offset).text == "<" && unit.classTemplates.contains(templateName(qualified)))
                return true;
        }
        // A nested class template may omit its last argument list for CTAD.
        name = std::move(qualified);
    }
    if (findType(name)) return followsType(offset);
    auto it = unit.classTemplates.find(templateName(name));
    return it != unit.classTemplates.end() && (it->second.record || it->second.alias) &&
           followsType(offset);
}

bool Parser::startsDeclaration(bool header) const {
    return attributeStart() || startsType(0, header ? TypeUse::controlHeader : TypeUse::statement) ||
           oneOf(peek().text, {"constexpr", "static", "extern", "inline", "thread_local", "constinit"});
}

Ty Parser::specifier(bool deduction, Flags* declaration) {
    bool isConst = eat("const");
    if (declaration && !unit.variableTemplates.empty()) {
        auto constraint = typeConstraint();
        if (!constraint.empty()) {
            if (!at("auto") && !(at("decltype") && peek(1).text == "(" && peek(2).text == "auto"))
                fail(peek(), "expected auto or decltype(auto) after type-constraint");
            if (!discarded) {
                auto p = constraintContext(constraint, substituting);
                auto name = p.referenceName();
                auto args = p.at("<") ? p.templateArguments() : std::vector<TemplateArgument>{};
                if (!p.end()) fail(p.peek(), "unexpected token in placeholder constraint");
                declaration->placeholder = &unit.placeholders.emplace_back(std::move(name), std::move(args));
            }
        }
    }
    Ty type = nullptr;
    if (eat("__underlying_type")) {
        auto op = expect("(");
        auto operand = resolveDeclaredType(typeId(), op);
        expect(")");
        if (operand->tag != Tag::Enum && !discarded)
            rejectOperand(substituting, op, "underlying type requires an enumeration");
        type = discarded ? types.integer : operand->sub;
    } else if (eat("decltype")) {
        expect("(");
        if (at("auto") && peek(1).text == ")") {
            take();
            type = types.exact;
        } else {
            auto operand = expr();
            type = declaredType(operand);
            if (!type) type = unit.query(operand);
        }
        expect(")");
    } else if (eat("auto"))
        type = types.deduced;
    else if (eat("void"))
        type = types.unit;
    else if (eat("bool"))
        type = types.boolean;
    else if (eat("double"))
        type = types.real;
    else if (eat("char"))
        type = types.character;
    else if (at("short") || at("float") || at("volatile"))
        fail(peek(), "unsupported type specifier '" + peek().text + "'");
    else if (builtin(peek().text)) {
        int longs = 0;
        bool sign = false, uns = false, integer = false;
        while (oneOf(peek().text, {"unsigned", "signed", "int", "long", "const"})) {
            auto token = take();
            if (token.text == "long" && ++longs <= 2) continue;
            if (token.text == "int" && !std::exchange(integer, true)) continue;
            if (token.text == "unsigned" && !sign && !std::exchange(uns, true)) continue;
            if (token.text == "signed" && !uns && !std::exchange(sign, true)) continue;
            if (token.text == "const" && !std::exchange(isConst, true)) continue;
            fail(token, "invalid combination of integer specifiers");
        }
        type = uns ? types.natural : types.integer;
    } else {
        bool nestedType = eat("typename");
        const bool isUnion = at("union");
        const bool tagged = eat("struct") || eat("class") || eat("union");
        const bool enumTag = !tagged && eat("enum");
        auto name = qualifiedName();
        auto qualifier = name.text.find("::");
        if (discarded && nestedType &&
            ((qualifier != std::string::npos && findType(name.text.substr(0, qualifier))) ||
             (at("<") && unit.classTemplates.contains(templateName(name.text))))) {
            // Parse nested template-ids, but the selected specialization
            // need not provide any of these dependent members. The dummy
            // type lives only in the discarded lexical scope.
            while (true) {
                if (at("<")) templateArguments();
                if (!eat("::")) break;
                eat("template");
                qualifiedName();
            }
            type = types.integer;
        } else if (at("<") && unit.classTemplates.contains(templateName(name.text)))
            type = specializeClass(name);
        else
            type = namedType(name);
        auto placeholder = [&](const Token& token) -> Ty {
            auto primary = deduction ? findClassTemplate(token) : nullptr;
            if (!primary || (!primary->record && !primary->alias)) return nullptr;
            return types.get({Tag::Auto, nullptr, false, 0, primary->name.text});
        };
        if (!type) type = placeholder(name);
        if (!type && substituting && nestedType) {
            auto split = name.text.find("::");
            if (split != std::string::npos && findType(name.text.substr(0, split)))
                throw SubstitutionFailure(name.location, "missing dependent type '" + name.text + "'");
        }
        if (!type) fail(name, "unknown type '" + name.text + "'");
        if (enumTag) {
            const auto id = name.text.substr(name.text.rfind(':') + 1);
            if (type->tag != Tag::Enum || (type->name != id && !type->name.ends_with("::" + id)))
                fail(name, "expected an enumeration name after 'enum'");
        }
        if (tagged && type->tag == Tag::Enum) fail(name, "conflicting enum and class tags");
        if (tagged && type->tag == Tag::Record && unit.declaration(type).union_ != isUnion)
            fail(name, "conflicting union and class tags");
        if (type->tag == Tag::Query && nestedType && eat("::")) {
            auto qualified = *type;
            qualified.name += "::" + qualifiedName().text;
            type = types.get(std::move(qualified));
        }
        while ((type->tag == Tag::Record || type->tag == Tag::Enum) && at("::") &&
               peek(1).kind == TokenKind::identifier) {
            auto component = peek(1).text == "template" ? 2u : 1u;
            auto member = peek(component);
            member.text = type->name + "::" + member.text;
            if (peek(component + 1).text == "<" && unit.classTemplates.contains(templateName(member.text))) {
                pos += component + 1;
                type = specializeClass(member);
                continue;
            }
            auto nested = component == 1 ? namedType(member) : nullptr;
            if (!nested && component == 1) nested = placeholder(member);
            if (!nested) {
                if (nestedType) {
                    auto message = "missing nested type '" + peek(1).text + "'";
                    if (substituting) throw SubstitutionFailure(peek(1).location, message);
                    fail(peek(1), message);
                }
                break;
            }
            type = nested;
            pos += 2;
        }
    }
    // A dependent expression must contribute to overload and partial
    // specialization viability, even through a previously cached alias.
    if (substituting && !discarded) type = resolveDeclaredType(type, tokens[pos - 1]);
    if (auto attrs = unit.typeAttributes(type)) unit.deprecated(tokens[pos - 1], attrs);
    if (eat("const")) {
        if (isConst) fail(peek(), "duplicate const qualifier");
        isConst = true;
    }
    return isConst ? types.qualified(type) : type;
}

Ty Parser::typeId() {
    auto token = peek();
    auto type = declarator(specifier(), true, true).type;
    if (type->undeduced()) fail(token, "auto is not valid in this type-id");
    return type;
}

Ty Parser::trailingReturnType(Flags* declaration) {
    auto at = peek();
    auto base = specifier(false, declaration);
    auto result = declarator(base, true, true).type;
    if (types.plain(base) == types.exact && result != types.exact)
        fail(at, "decltype(auto) must stand alone");
    if (result->undeduced() && result->tag != Tag::Auto && !result->pointer() && !result->reference())
        fail(at, "unsupported auto return declarator");
    return result;
}

// During signature collection the dependent condition cannot be evaluated
// until the template arguments have been bound.
void Parser::skipParentheses() {
    expect("(");
    unsigned nesting = 1;
    while (nesting) {
        auto tok = take();
        if (tok.text == "(") ++nesting;
        if (tok.text == ")") --nesting;
    }
}

Flags Parser::flags(bool* explicitSpecifier) {
    Flags f;
    f.attributes = attributes(false, explicitSpecifier != nullptr);
    while (true) {
        // Keep the cv-qualifier with the type specifier. Keywords in a
        // decl-specifier-seq can precede or follow it (const static T).
        if (at("const") && oneOf(peek(1).text, {"static", "inline", "extern", "mutable", "virtual",
                                                "constexpr", "consteval", "constinit", "thread_local"}))
            std::swap(tokens[pos], tokens[pos + 1]);
        if (eat("static"))
            f.internal = true;
        else if (eat("constexpr"))
            f.constant = true;
        else if (eat("consteval"))
            f.immediate = f.constant = true;
        else if (eat("constinit"))
            f.staticInit = true;
        else if (at("explicit")) {
            auto keyword = take();
            if (!explicitSpecifier) fail(keyword, "explicit requires a constructor or conversion function");
            if (*explicitSpecifier) fail(keyword, "duplicate explicit specifier");
            *explicitSpecifier = true;
            f.explicit_ = true;
            if (eat("(")) {
                auto condition = expr(2);
                expect(")");
                if (!discarded) {
                    auto result =
                        evaluateConstant(unit, condition, enclosingClass(), nullptr, types.boolean, true);
                    f.explicit_ = castConstant(types, keyword, result, types.boolean).bits != 0;
                }
            }
        } else if (eat("virtual"))
            f.virtual_ = true;
        else if (eat("mutable"))
            f.mutable_ = true;
        else if (eat("inline"))
            f.inlined = true;
        else if (eat("extern"))
            f.external = true;
        else if (at("thread_local"))
            fail(peek(), "unsupported declaration specifier '" + peek().text + "'");
        else
            break;
    }
    if (f.internal && f.external) fail(peek(), "conflicting storage classes");
    return f;
}

Variable Parser::parameter() {
    auto attrs = attributes();
    bool explicitObject = eat("this");
    if (at("...")) fail(peek(), "C variadic functions are not supported");
    auto first = pos;
    auto d = declarator(specifier(), true);
    bool typeDependent = dependent(first, pos);
    if (d.type->tag == Tag::Array) d.type = types.pointer(d.type->sub);
    if (d.type->tag == Tag::Function) d.type = types.pointer(d.type);
    if (d.type->tag == Tag::Void) rejectOperand(substituting, d.name, "parameter has void type");
    if (d.type->undeduced()) fail(d.name, "auto parameter requires a generic function");
    E init{};
    if (eat("=")) {
        if (pattern && !pattern->record && pattern->defaults && instance &&
            tokens.size() == pattern->tokens.size() && pos > pattern->head.open &&
            pos <= pattern->head.close) {
            // This expression came from the declaration. Keep its own
            // bindings separate even if the definition swaps two names.
            chargeExpansion(peek(), instance->arguments.size());
            auto bodyScope = std::move(names);
            auto bodySpace = std::move(space);
            Instance original{instance->arguments, instance->name + "$default"};
            original.afterPack = instance->afterPack;
            bindParameters(*pattern->defaults, original);
            init = expr(2);
            names = std::move(bodyScope);
            space = std::move(bodySpace);
        } else
            init = expr(2);
    }
    if (init && init->form == Form::list) init->copyList = true;
    Variable v{std::move(d.name), d.type, init};
    v.dependent = typeDependent;
    if (explicitObject && init) fail(v.name, "explicit object parameter cannot have a default argument");
    v.flags.explicit_ = explicitObject;
    if (attrs && attrs->nodiscard) unit.warn(v.name, "attributes", "nodiscard ignored on parameter");
    v.flags.attributes = attrs;
    return v;
}

std::vector<Variable> Parser::parameters() {
    std::vector<Variable> args;
    if (eat(")")) return args;
    if (at("void") && peek(1).text == ")") {
        pos += 2;
        return args;
    }
    do {
        if (!args.empty() && at("this")) fail(peek(), "explicit object parameter must be first");
        auto expanded = [&](Parser& item) {
            auto arg = item.parameter();
            arg.expandedParameter = true;
            args.push_back(std::move(arg));
        };
        if (!expand(PackUse::parameter, expanded)) args.push_back(parameter());
    } while (eat(","));
    expect(")");
    return args;
}

// Collect from the declared name outwards. Applying layers in reverse
// distinguishes arrays of pointers from pointers to arrays, including holes in
// abstract type names like int (*)(int).
std::vector<Parser::Layer> Parser::layers(Token& name, bool allowUnnamed, bool abstract,
                                          ExplicitArguments* explicitArgs) {
    Depth guard(*this);
    std::vector<Layer> left, result;
    while (at("*") || at("&") || at("&&") || memberPointerStart()) {
        if (left.size() >= 128) fail(peek(), "too many pointer declarators");
        if (!at("*") && !at("&") && !at("&&")) {
            auto name = peek();
            auto owner = specifier();
            if (owner->tag != Tag::Record) fail(name, "member pointer requires a class");
            expect("::");
            expect("*");
            left.push_back({Tag::MemberPointer, name, eat("const"), 0, {}, types.plain(owner)});
            continue;
        }
        auto op = take();
        Tag tag = op.text == "*" ? Tag::Pointer : op.text == "&" ? Tag::Reference : Tag::RReference;
        left.push_back({tag, op, tag == Tag::Pointer && eat("const")});
    }
    auto startsTypePack = [&] {
        return std::ranges::any_of(names, [&](const auto& scope) {
            return !scope.typePack.empty() && scope.typePack == peek(1).text;
        });
    };
    if (at("(") && !(allowUnnamed && ((startsType(1) && !memberPointerStart(1)) || peek(1).text == ")" ||
                                      startsTypePack()))) {
        take();
        result = layers(name, allowUnnamed, abstract, explicitArgs);
        expect(")");
    } else if (!abstract && peek().kind == TokenKind::identifier &&
               (!keyword(peek().text) || at("operator"))) {
        name = explicitArgs ? specializationName() : qualifiedName();
    } else if (!allowUnnamed)
        fail(peek(), "expected declarator name");

    std::optional<Scope> classScope;
    memberScope(name, classScope);
    if (explicitArgs && at("<")) *explicitArgs = templateArguments();
    while (true) {
        if (at("[") && !attributeStart()) {
            auto op = take();
            Index count = 0;
            if (!at("]")) {
                auto bound = expr(2);
                const auto n =
                    discarded ? Literal{types.integer, 1} : evaluateConstant(unit, bound, enclosingClass());
                if (!n.type->integral() || !n.bits || n.bits >= none) fail(op, "invalid array bound");
                count = Index(n.bits);
            }
            expect("]");
            result.push_back({Tag::Array, op, false, count});
        } else if (at("(") && ((peek(1).text == "[" && peek(2).text == "[") ||
                               (peek(1).text == "this" && startsType(2)) ||
                               (startsType(1) && peek(2).text != "{" &&
                                (peek(2).text != "(" || oneOf(peek(3).text, {"&", "&&", "*"}) ||
                                 memberPointerStart(3))) ||
                               peek(1).text == ")" || peek(1).text == "..." || startsTypePack())) {
            auto op = take();
            Layer fn{Tag::Function, op, false, 0, parameters()};
            if (!result.empty() && result.back().tag == Tag::MemberPointer) {
                fn.constant = eat("const");
                fn.ref = refQualifier();
            }
            result.push_back(std::move(fn));
        } else
            break;
        if (result.size() > 128) fail(peek(), "too many declarator layers");
    }
    result.insert(result.end(), left.rbegin(), left.rend());
    if (result.size() > 128) fail(peek(), "too many declarator layers");
    return result;
}

Parser::Decl Parser::declarator(Ty base, bool allowUnnamed, bool abstract, ExplicitArguments* explicitArgs) {
    Decl d;
    d.name.location = peek().location;
    auto parts = layers(d.name, allowUnnamed, abstract, explicitArgs);
    for (auto i = parts.rbegin(); i != parts.rend(); ++i) {
        if (base->reference() && i->tag != Tag::Function && i->tag != Tag::Reference &&
            i->tag != Tag::RReference)
            rejectOperand(substituting, i->token, "invalid declarator applied to reference");
        switch (i->tag) {
        case Tag::MemberPointer:
            if (base->tag == Tag::Void) rejectOperand(substituting, i->token, "pointer to void member");
            base = types.qualified(types.memberPointer(i->owner, base), i->constant);
            break;
        case Tag::Pointer:
            base = types.qualified(types.pointer(base), i->constant);
            break;
        case Tag::Reference:
        case Tag::RReference:
            if (base->tag == Tag::Void) rejectOperand(substituting, i->token, "reference to void");
            base = types.reference(base, i->tag == Tag::RReference);
            break;
        case Tag::Array:
            if (base->tag == Tag::Void || base->tag == Tag::Function)
                rejectOperand(substituting, i->token, "invalid array element type");
            base = types.array(base, i->count);
            break;
        case Tag::Function: {
            if (base->tag == Tag::Array || base->tag == Tag::Function)
                rejectOperand(substituting, i->token, "invalid function return type");
            std::vector<Ty> args;
            for (const auto& arg : i->parameters)
                args.push_back(arg.type);
            base = types.function(base, std::move(args), i->constant, i->ref);
            break;
        }
        default:
            throw std::logic_error("unknown declarator layer");
        }
    }
    if (!parts.empty() && parts.front().tag == Tag::Function)
        d.parameters = std::move(parts.front().parameters);
    if (base->tag != Tag::Function && d.name.text.contains("operator\"\""))
        fail(d.name, "literal operator must be a function");
    d.type = base;
    return d;
}

E Parser::initializer() {
    if (eat("=")) {
        auto init = expr(2);
        if (init->form == Form::list) init->copyList = true;
        return init;
    }
    if (at("{") || at("(")) {
        auto token = take();
        auto values = arguments(token.text == "{" ? "}" : ")");
        return unit.make(Form::list, token, std::move(values));
    }
    return nullptr;
}

namespace {
bool needsTypeContext(const Unit& unit, const Variable& var) {
    if (var.type->needsLookup()) return true;
    if (!var.init) return false;
    std::vector<E> pending{var.init};
    while (!pending.empty()) {
        auto e = pending.back();
        pending.pop_back();
        if (e->pendingTemplate || pendingTypes(e->arguments) || (e->type && e->type->needsLookup()) ||
            (e->form == Form::name && unit.pendingConstants.contains(e->token.text)))
            return true;
        pending.insert(pending.end(), e->args.begin(), e->args.end());
    }
    return false;
}
} // namespace

void prepareConstantDeclaration(Unit& unit, Variable& v, Ty context) {
    if (v.type->object() || v.type->dataPointer() || v.type->reference() || v.type->tag == Tag::Auto) {
        prepareConstantObject(unit, v);
    } else if (v.init) {
        auto x = evaluateConstant(unit, v.init, context, nullptr, v.type);
        unit.constants[v.name.text] = castConstant(unit.types, v.name, x, v.type);
    }
}

S Parser::declarations(bool globalScope, bool terminate) {
    auto start = peek();
    auto spec = flags();
    if (spec.mutable_) fail(start, "mutable requires a non-static data member");
    if (globalScope && qualifiedSpecial(spec)) return nullptr;
    auto first = pos;
    auto base = specifier(true, &spec);
    bool typeDependent = !globalScope && (base->undeduced() || dependent(first, pos));
    S locals = globalScope ? nullptr : unit.make(Stmt::declarations, start);
    if (base->tag == Tag::Auto && (at("[") || ((at("&") || at("&&")) && peek(1).text == "["))) {
        if (base == types.exact || (!globalScope && spec.internal) || spec.inlined || spec.external ||
            spec.constant || spec.immediate || spec.staticInit || spec.placeholder)
            fail(start, "invalid structured binding specifier");
        if (at("&") || at("&&")) base = types.reference(base, take().text == "&&");
        Variable var{expect("["), base, nullptr, spec};
        if (globalScope) var.name.text = space + "[";
        do {
            auto item = identifier();
            if (globalScope) {
                if (!var.bindings.empty()) var.name.text += ",";
                var.name.text += item.text;
                item.text = space + item.text;
                if (!unit.names.insert(item.text).second) fail(item, "redefinition of '" + item.text + "'");
            } else
                declareLocal(item, nullptr);
            var.bindings.push_back(std::move(item));
        } while (eat(","));
        expect("]");
        var.init = initializer();
        if (var.init && var.init->form == Form::list && !var.init->copyList && var.init->args.size() == 1)
            var.init = var.init->args.front();
        if (globalScope) {
            var.name.text += "]";
            if (!var.init) fail(var.name, "structured binding requires an initializer");
            unit.globals.push_back(std::move(var));
        } else
            locals->variables.push_back(std::move(var));
        if (terminate) expect(";");
        return locals;
    }
    do {
        auto d = declarator(base);
        LocalBinding* binding = nullptr;
        std::optional<Scope> classScope;
        if (globalScope) {
            memberScope(d.name, classScope);
            d.name.text = instance ? instance->name : space + d.name.text;
            if (!classScope) unit.names.insert(d.name.text);
        } else {
            binding = declareLocal(d.name, d.type);
            if (binding) binding->dependent = typeDependent;
        }
        if (base->deducedClass() && !d.type->deducedClass())
            fail(d.name, "invalid class deduction declarator");
        if (d.type->tag == Tag::Function) {
            if (!globalScope) fail(d.name, "function declaration in block scope");
            Record* owner = nullptr;
            if (auto i = d.name.text.rfind("::"); i != std::string::npos) {
                if (auto it = unit.records.find(d.name.text.substr(0, i)); it != unit.records.end()) {
                    owner = &it->second;
                    d.name.text.erase(0, i + 2);
                }
            }
            if (function(std::move(d), spec, owner)) return nullptr;
        } else {
            if (d.type->tag == Tag::Void) fail(d.name, "variable has void type");
            if (d.type->undeduced() && d.type->tag != Tag::Auto && !d.type->reference() &&
                !d.type->pointer() && !d.type->memberPointer())
                fail(d.name, "unsupported auto declarator");
            if (spec.immediate) fail(d.name, "consteval requires a function");
            if (spec.staticInit && (spec.constant || (!globalScope && !spec.internal)))
                fail(d.name, "constinit requires static storage and cannot be constexpr");
            if (spec.constant) d.type = types.qualified(d.type);
            if (classScope) {
                auto member = unit.staticMembers.find(d.name.text);
                if (member == unit.staticMembers.end() || member->second.type != d.type)
                    fail(d.name, "no matching static member declaration");
                if (member->second.defined) fail(d.name, "static data member redefinition");
                if (member->second.staticInit && !spec.staticInit)
                    fail(d.name, "definition of constinit static member requires constinit");
                member->second.defined = true;
            }
            if (spec.attributes && spec.attributes->nodiscard)
                unit.warn(d.name, "attributes", "nodiscard ignored on variable");
            if (!discarded && (!spec.external || at("=") || at("{"))) unit.requireDefinition(d.type, d.name);
            auto initStart = pos;
            Variable v{d.name, d.type, initializer(), spec};
            v.local = binding;
            // A local auto initialized by a fixed expression keeps its
            // type across specializations. A lambda defined in the template
            // has a distinct closure type for each specialization.
            if (binding && base->undeduced() && v.init && v.init->form != Form::lambda)
                binding->dependent = dependent(initStart, pos);
            // Later sizeof/decltype queries in this scope see the completed
            // array even if the initializer expressions need runtime values.
            if (!discarded && binding && v.init && v.type->tag == Tag::Array && !v.type->count &&
                !v.type->needsLookup())
                binding->type = v.type = arrayBound(unit, v);
            if (!discarded && d.type->deducedClass()) deducedInitializer(v);
            if (spec.constant && !v.init && !d.type->object())
                fail(d.name, "constexpr requires an initializer");
            if (!discarded && spec.constant && (globalScope || !v.type->reference())) {
                if (!globalScope) {
                    auto key = "$constant" + std::to_string(unit.uniqueName++);
                    if (binding && !binding->dependent && names.front().definitionPoint)
                        names.back().fixedTypes.push_back(d.name.text);
                    names.back().locals.erase(d.name.text);
                    names.back().imports[d.name.text] = key;
                    v.name.text = key;
                }
                if (needsTypeContext(unit, v))
                    unit.pendingConstants.insert(v.name.text);
                else
                    prepareConstantDeclaration(unit, v, enclosingClass());
            }
            // A const integral local can be used in later constant
            // expressions without losing its identity as a runtime lvalue.
            if (!discarded && binding && !spec.constant && v.type->readOnly && v.init &&
                (v.type->integral() || v.type->tag == Tag::Auto) && !needsTypeContext(unit, v)) {
                try {
                    auto value = evaluateConstant(unit, v.init, enclosingClass(), nullptr, v.type);
                    if (v.type->tag != Tag::Auto) value = castConstant(types, v.name, value, v.type);
                    if (value.type->integral()) {
                        binding->type = types.qualified(value.type);
                        binding->integer = value.bits;
                    }
                } catch (const Error&) {
                    // A const local is allowed a runtime initializer.
                }
            }
            if (globalScope) {
                unit.globals.push_back(v);
            } else
                locals->variables.push_back(v);
        }
    } while (eat(","));
    if (terminate) expect(";");
    return locals;
}

bool Parser::recordStart() const {
    return (at("union") && peek(1).text == "{") ||
           ((at("struct") || at("class") || at("union")) &&
            (peek(1).text == "[" || oneOf(peek(2).text, {"{", ":", "final", ";"})));
}

bool Parser::enumStart() const {
    if (!at("enum")) return false;
    if (oneOf(peek(1).text, {"class", "struct", "{", ":", "["})) return true;
    // An elaborated type such as "enum N::E value" is an ordinary
    // declarator. A qualified definition must be parsed here.
    std::size_t part = peek(1).text == "::" ? 2 : 1;
    while (peek(part + 1).text == "::" && peek(part + 2).kind == TokenKind::identifier)
        part += 2;
    return oneOf(peek(part + 1).text, {"{", ":", ";"});
}

void Parser::global() {
    if (eat(";")) return;
    if (at("using") || at("typedef")) {
        alias();
        return;
    }
    if (at("namespace") || (at("inline") && peek(1).text == "namespace")) return namespaceBlock();
    if (at("extern") && peek(1).text == "template") {
        take();
        return explicitInstantiation(take(), true);
    }
    if (at("template")) {
        if (peek(1).text == "<") return templateDeclaration();
        return explicitInstantiation(take());
    }
    if (enumStart()) {
        if (enumeration()) declarations(true);
        return;
    }
    if (recordStart()) return record();
    if (at("static_assert")) {
        unit.assertions.push_back(assertion());
        return;
    }
    if (!instance && guideStart()) return guideDeclaration({});
    if (!instance && abbreviatedTemplate()) return templateDeclaration(nullptr, Access::public_, true);
    declarations(true);
}

void Parser::run() {
    for (auto& token : tokens) {
        if (token.kind != TokenKind::identifier) continue;
        // Reject exception syntax even in deferred template bodies.
        if (oneOf(token.text, {"throw", "try", "catch", "noexcept"}))
            fail(token, "exceptions are disabled in advcc: '" + token.text + "' is not supported");
        static const std::unordered_map<std::string, std::string> words = {
            {"and", "&&"},    {"or", "||"},    {"not", "!"},    {"not_eq", "!="},
            {"bitand", "&"},  {"bitor", "|"},  {"xor", "^"},    {"compl", "~"},
            {"and_eq", "&="}, {"or_eq", "|="}, {"xor_eq", "^="}};
        if (auto it = words.find(token.text); it != words.end()) {
            token.kind = TokenKind::symbol;
            token.text = it->second;
        }
    }
    while (!end())
        global();
    checkNamespaces();
}

static std::vector<Token> parserTokens(Unit& unit, std::vector<advcc::Token> input) {
    std::vector<Token> tokens;
    tokens.reserve(input.size());
    std::string_view file;
    for (auto& token : input) {
        auto& at = token.location;
        if (file != at.file) file = *unit.sourceNames.emplace(std::move(at.file)).first;
        tokens.push_back({token.kind, std::move(token.text), {file, at.line, at.column}});
    }
    return tokens;
}

void parse(Unit& unit, std::vector<advcc::Token> tokens) {
    Parser(unit, parserTokens(unit, std::move(tokens))).run();
}
} // namespace advcc::cpp
