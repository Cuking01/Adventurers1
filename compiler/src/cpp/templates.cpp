#include "template_object.hpp"
#include "numeric.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
void requestInstantiation(Function& fn, const Token& start, bool declaration) {
    if (fn.templateUse == TemplateUse::specialization || fn.flags.deleted || fn.flags.defaulted) return;
    if (fn.templateUse == TemplateUse::explicitInstantiation) fail(start, "duplicate explicit instantiation");
    if (fn.flags.immediate) fail(start, "cannot explicitly instantiate a consteval function");
    if (declaration && ((fn.flags.internal && !fn.owner) || fn.name.text.contains("$anonymous")))
        fail(start, "extern template requires external linkage");
    fn.templateUse = declaration ? TemplateUse::externalInstantiation : TemplateUse::explicitInstantiation;
}

struct TemplateDepth {
    Unit& unit;
    TemplateDepth(Unit& unit, const Token& name) : unit(unit) {
        if (unit.templateDepth >= 64) fail(name, "template recursion limit exceeded");
        ++unit.templateDepth;
    }
    ~TemplateDepth() { --unit.templateDepth; }
};

Token eof(const Token& last) {
    return {TokenKind::end, {}, last.location};
}

// Keep both nested terminators in deduction patterns. Unlike the full
// declaration, a pattern is recursively split into independent token spans.
void appendPattern(std::vector<Token>& pattern, Token token, bool grouped) {
    if (!grouped && token.text == ">>") {
        token.text = ">";
        pattern.push_back(token);
        ++token.location.column;
    }
    pattern.push_back(std::move(token));
}

// Normalize explicit and deduced non-type arguments before looking up
// existing instances. A dependent value type refers to an earlier slot.
TemplateArgument normalizedArgument(Unit& unit, const TemplateParameter& param,
                                    std::span<const TemplateArgument> previous, TemplateArgument arg) {
    auto& types = unit.types;
    auto type = param.valueType;
    if (!param.accepts(arg))
        fail(param.name,
             param.head ? "incompatible template template argument" : "wrong template argument kind");
    if (!type) return arg;
    if (param.typeParameter) {
        type = previous[*param.typeParameter].type;
        if (!type->integral() && !type->memberPointer() && !type->functionPointer() &&
            type->tag != Tag::Enum && type->tag != Tag::Record)
            fail(param.name,
                 "dependent template parameter requires integral type, function pointer, member pointer "
                 "or structural class");
    }
    if (type->deducedClass() && (arg.type->tag != Tag::Record || unit.record(arg.type).primary != type->name))
        fail(param.name, "mismatched structural template argument");
    if (type->tag == Tag::Auto) return arg;
    if (type->tag == Tag::Record || arg.type->tag == Tag::Record) {
        if (types.plain(type) != arg.type) fail(param.name, "mismatched structural template argument");
        return arg;
    }
    auto converted = castConstant(types, param.name, {arg.type, *arg.value}, type);
    return {converted.type, converted.bits};
}
} // namespace

void checkStructuralType(Unit& unit, Ty type, const Token& at) {
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->numeric() || type->tag == Tag::Enum) return;
    if (type->tag != Tag::Record)
        fail(at, "structural template arguments cannot contain pointers or references");
    const auto& rec = unit.record(type);
    if (!rec.size || rec.polymorphic || rec.union_ || rec.lambda || rec.destructor ||
        (rec.constructors && std::ranges::none_of(rec.methods, [](const Function* fn) {
            return fn->special == Special::constructor && !fn->flags.deleted &&
                   (fn->flags.constant || fn->flags.defaulted);
        })))
        fail(at, "expected a structural literal class for a template argument");
    for (auto base : rec.bases) {
        if (base.access != Access::public_) fail(at, "structural template arguments require public bases");
        checkStructuralType(unit, base.type, at);
    }
    for (auto& field : rec.fields) {
        if (field.var.flags.access != Access::public_ || field.var.flags.mutable_)
            fail(at, "structural template arguments require public non-mutable fields");
        checkStructuralType(unit, field.var.type, at);
    }
}

void Parser::closeAngle() {
    if (at(">>")) {
        // The other '>' is still visible to the enclosing specialization.
        tokens[pos].text = ">";
        ++tokens[pos].location.column;
    } else
        expect(">");
}

TemplateArgument Parser::templateArgument(bool expectsTemplate, Ty expectedType) {
    if (auto decl = templateReference(expectsTemplate)) return {nullptr, {}, decl};
    E operand = nullptr;
    // A known value parameter can be initialized with a functional
    // cast such as Key(4, 2). Preserve function type-ids for type slots.
    if (startsType(0, expectedType ? TypeUse::typeId : TypeUse::ordinary)) {
        auto type = typeId();
        if (!at("{") || type->tag != Tag::Record) return {type};
        auto open = take();
        operand = unit.make(Form::construct, open, arguments("}"), type);
    } else {
        auto save = std::exchange(angle, true);
        operand = expr(2);
        angle = save;
    }
    if (discarded) return {types.integer, 0};
    auto value = templateOperand(unit, operand, enclosingClass(), expectedType, substituting);
    if (!value.type->integral() && !value.type->memberPointer() && !value.type->functionPointer() &&
        value.type->tag != Tag::Enum && value.type != types.null && value.type->tag != Tag::Record)
        fail(peek(), "expected an integral, function pointer or member pointer template argument, "
                     "or a structural class");
    return {value.type, value.bits};
}

std::vector<TemplateArgument> Parser::templateArguments(const Pattern* expected) {
    Depth guard(*this);
    expect("<");
    std::vector<TemplateArgument> args;
    if (!at(">") && !at(">>")) {
        auto append = [&](Parser& item) {
            auto param = expected && (args.size() < expected->fixed() || expected->variadic())
                             ? &expected->parameter(args.size()) : nullptr;
            auto target = param ? param->valueType : nullptr;
            if (param && param->typeParameter && *param->typeParameter < args.size())
                target = args[*param->typeParameter].type;
            args.push_back(item.templateArgument(param && param->head, target));
        };
        do {
            if (!expand(PackUse::templateArgument, append)) append(*this);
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
        TemplateNesting nested;
        while (!nested.at(0) || (!at(">") && !at(">>") && !at(","))) {
            if (at(">>") && nested.at(1)) {
                auto token = peek();
                token.text = ">";
                part.push_back(token);
                closeAngle();
                break;
            }
            nested.accept(peek().text);
            if (!nested.valid()) fail(peek(), "unbalanced specialization pattern");
            appendPattern(part, take(), nested.groups != 0);
        }
        if (part.empty()) fail(peek(), "empty specialization pattern");
    } while (eat(","));
    closeAngle();
    return result;
}

// Alias templates store just the type-id. Variable templates replay the
// original declaration so initialization and storage follow normal rules.
void Parser::valueTemplate(Pattern decl, std::size_t first) {
    if (!decl.afterPack.empty()) fail(decl.name, "template parameter pack must be last");
    auto key = decl.name.text = (decl.owner ? decl.owner->name + "::" : space) + decl.name.text;
    int depth = 0;
    while (depth || !at(";")) {
        auto tok = take();
        if (tok.text == "{") ++depth;
        if (tok.text == "}" && --depth < 0) fail(tok, "expected ';' in template declaration");
    }
    decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    auto terminator = expect(";");
    if (decl.concept_) decl.constraints = normalize(decl, decl.tokens);
    decl.variable = !decl.concept_ && !decl.alias;
    if (decl.variable) decl.tokens.push_back(terminator);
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

Token Parser::templateOperatorName() {
    if (peek(1).kind != TokenKind::identifier && peek(1).text != "::") return operatorName();
    auto name = expect("operator");
    name.text = conversionTemplate;
    // Defer the conversion-type-id, including any dependent parts. The
    // declarator has no parameters, so its first top-level '(' ends it.
    TemplateNesting nesting;
    while (!nesting.at(0) || !at("(")) {
        if (end() || at(";") || at("{") || at("}")) fail(name, "expected conversion function template");
        if (nesting.at(0) && (at("new") || at("delete") || at("auto")))
            fail(peek(), "invalid conversion template type");
        if (at("decltype")) {
            take();
            skipParentheses();
            continue;
        }
        nesting.accept(take().text);
        if (!nesting.valid()) fail(name, "unbalanced conversion template type");
    }
    return name;
}

void Parser::templateFormals(Pattern& decl) {
    templateFormals(decl, {});
}

void Parser::templateFormals(Pattern& decl, const std::map<std::string, std::string>& guideAliases) {
    expect("(");
    if (!eat(")")) {
        do {
            if (decl.parameterPack) fail(peek(), "function parameter pack must be last");
            // Declarations keep their attributes in the replayed source,
            // but attributes cannot participate in argument deduction.
            attributes();
            if (at("this")) {
                bool lambda = !unit.lambdaTemplates.empty() && &unit.lambdaTemplates.back() == &decl;
                if ((!decl.owner && !lambda) || !decl.formals.empty())
                    fail(peek(), "explicit object parameter must be first in a member template");
                // Keep 'this' for replay, but the deduction pattern begins
                // with the type, exactly as for an ordinary parameter.
                take();
            }
            TemplateNesting nesting;
            bool defaulted = false, invented = false;
            std::optional<std::size_t> enclosingPack;
            auto& formal = decl.formals.emplace_back();
            std::vector<Token> restriction;
            while (!nesting.at(0) || (!at(")") && !at(","))) {
                if (nesting.at(0) && at("=")) defaulted = true;
                // A concept constrains a placeholder only in type-specifier
                // position. In T&& range, the declarator may shadow a
                // visible concept with the same name.
                const bool typeStart = formal.empty() || (formal.size() == 1 && formal[0].text == "const");
                if (decl.implicitGuide() && typeStart && nesting.at(0) && !defaulted &&
                    peek().kind == TokenKind::identifier && !at("const")) {
                    // Resolve simple aliases in both the deduction pattern and
                    // the signature replay. A losing candidate must not need
                    // the class definition just to resolve its size_type.
                    auto parameter = [&](const std::string& name) {
                        return std::ranges::any_of(decl.parameters,
                                                   [&](const auto& p) { return p.name.text == name; });
                    };
                    auto& name = tokens[pos].text;
                    if (!parameter(name)) {
                        auto alias = guideAliases.find(name);
                        if (alias != guideAliases.end() && !alias->second.empty()) name = alias->second;
                        if (!parameter(name) && !guideAliases.contains(name))
                            if (auto type = findType(name)) decl.context.back().aliases[name] = type;
                    }
                }
                if (typeStart && nesting.at(0) && !defaulted && !invented && !at("auto") &&
                    std::ranges::none_of(decl.parameters,
                                         [&](const auto& p) { return p.name.text == peek().text; })) {
                    auto first = pos;
                    restriction = typeConstraint();
                    if (!restriction.empty()) {
                        if (!at("auto")) fail(peek(), "constrained parameter requires auto");
                        // Subsequent replays see a plain invented type. Only
                        // the associated constraint needs the concept tokens.
                        tokens.erase(tokens.begin() + first, tokens.begin() + pos);
                        pos = first;
                    }
                }
                if (nesting.at(0) && !defaulted && at("auto")) {
                    // Both the deduction pattern and the stored body
                    // must refer to the same invented type parameter.
                    tokens[pos].text = "$auto" + std::to_string(unit.uniqueName++);
                    if (decl.variadic()) fail(peek(), "template parameter pack must be last");
                    decl.parameters.emplace_back(peek());
                    invented = true;
                }
                if (nesting.at(0) && !defaulted && at("...")) {
                    if (invented) decl.parameters.back().pack = true;
                    if (decl.variadic() && std::ranges::find(formal, decl.parameters.back().name.text,
                                                             &Token::text) != formal.end())
                        decl.parameterPack = true;
                    else if (!(enclosingPack = packSize(formal)))
                        fail(peek(), "missing template parameter pack");
                    take();
                    continue;
                }
                nesting.accept(peek().text);
                if (!nesting.valid()) fail(peek(), "unbalanced parameter declaration");
                auto token = take();
                if (!defaulted) appendPattern(formal, std::move(token), nesting.groups != 0);
            }
            if (invented) constrainParameter(decl, std::move(restriction));
            if (formal.empty()) fail(peek(), "empty template function parameter");
            if ((decl.parameterPack || enclosingPack) && defaulted)
                fail(peek(), "a parameter pack cannot have a default");
            // The enclosing class's pack is already fixed. Expand only the
            // deduction patterns here. Replaying the original declaration
            // still creates the function parameter names and their pack.
            if (enclosingPack) {
                auto pattern = std::move(formal);
                decl.formals.pop_back();
                for (std::size_t i = 0; i < *enclosingPack; ++i) {
                    auto item = substitute(pattern, i);
                    item.tokens.pop_back();
                    decl.formals.push_back(std::move(item.tokens));
                }
            }
            if (!defaulted && !decl.parameterPack) decl.required = decl.formals.size();
        } while (eat(","));
        expect(")");
    }
    if (!decl.deductionTarget.empty() ||
        (!unit.lambdaTemplates.empty() && &unit.lambdaTemplates.back() == &decl))
        decl.checkAfterPack();
}

void Parser::templateBody(const Token& start, bool record) {
    expect("{");
    unsigned braces = 1;
    while (braces) {
        if (end()) fail(start, "unterminated template");
        auto token = take();
        if (token.text == "{") ++braces;
        if (token.text == "}") --braces;
    }
    if (record) expect(";");
}

std::optional<std::size_t> Parser::constructorInitializers() {
    auto first = pos;
    if (!eat(":")) return {};
    do {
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
    return first;
}

// Store the definition, including the lexical context, and parse a typed body
// for each concrete specialization. No dependent AST is needed by the backend.
void Parser::templateDeclaration(Record* owner, Access visibility, bool abbreviated,
                                 const MemberTemplateDefinition* outer) {
    auto start = peek();
    if (!abbreviated) {
        expect("template");
        expect("<");
    }
    Pattern decl;
    decl.context = names;
    decl.context.front().definitionPoint = functionPoint();
    decl.space = space;
    decl.owner = owner ? owner->type : nullptr;
    decl.access = visibility;
    bool special = !abbreviated && at(">");
    if (!special && !abbreviated) templateHead(decl);
    if (!abbreviated) closeAngle();
    if (outer) {
        for (const auto& inner : decl.parameters) {
            if (inner.name.text == outer->qualifier)
                fail(inner.name, "member qualifier is shadowed by a template parameter");
            if (std::ranges::any_of(outer->parameters,
                                    [&](auto& p) { return p.name.text == inner.name.text; }))
                fail(inner.name, "template parameter shadows an enclosing parameter");
        }
    }
    bool explicitOwner = false;
    if (!owner && !abbreviated && at("template")) {
        if (!special) return memberTemplateDefinition(std::move(decl), start);
        take();
        expect("<");
        if (!eat(">")) fail(peek(), "specializing only the enclosing class is not supported");
        explicitOwner = true;
    }
    if (at("requires")) {
        if (special || explicitOwner) fail(start, "a specialization cannot have a requires-clause");
        addRequirement(decl, constraintClause());
    }
    if (at("friend") && (peek(1).text == "class" || peek(1).text == "struct" || peek(1).text == "union")) {
        if (!owner || special || !decl.leadingConstraint.empty())
            fail(start, "expected an unconstrained friend class template");
        if (std::ranges::any_of(decl.parameters, [](const auto& p) { return !p.fallback.empty(); }))
            fail(start, "friend class templates cannot declare default arguments");
        take();
        decl.union_ = take().text == "union";
        decl.record = true;
        decl.owner = nullptr;
        decl.access = Access::public_;
        decl.name = qualifiedName();
        auto key = templateName(decl.name.text);
        if (!unit.classTemplates.contains(key)) {
            if (decl.name.text.contains("::")) fail(decl.name, "unknown qualified friend template");
            auto outer = owner;
            while (outer->enclosing)
                outer = &unit.record(outer->enclosing);
            auto prefix = outer->type->name.rfind("::");
            key = (prefix == std::string::npos ? "" : outer->type->name.substr(0, prefix + 2)) +
                  decl.name.text;
        }
        expect(";");
        decl.name.text = key;
        unit.names.insert(key);
        constrain(decl, {});
        classTemplate(std::move(decl), start, false, {});
        // Keep the class-template placeholder, not just the specializations
        // that happen to have been instantiated at the declaration point.
        owner->friendTypes.push_back(types.get({Tag::Auto, nullptr, false, 0, key}));
        return;
    }
    if (eat("concept")) {
        if (owner || explicitOwner || outer) fail(start, "a concept requires namespace scope");
        if (special) fail(start, "a concept cannot be specialized");
        if (!decl.leadingConstraint.empty()) fail(start, "a concept cannot be constrained");
        decl.concept_ = true;
        decl.name = identifier();
        expect("=");
        return valueTemplate(std::move(decl), pos);
    }
    if (!special && !owner && guideStart()) return guideDeclaration(std::move(decl));
    auto first = pos;
    // Keep the attributes in the replayed declaration while looking past
    // any parenthesized messages when finding the function's parameter list.
    if (attributeStart()) attributes();
    auto specifiers = pos;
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
    const Pattern* primary = nullptr;
    bool forward = false;
    std::vector<Token> trailing;
    decl.union_ = at("union");
    decl.record = at("struct") || at("class") || decl.union_;
    if (decl.record) {
        if (owner && special) fail(start, "define member specializations outside the class");
        take();
        attributes();
        headEnd = pos;
        decl.name = specializationName();
        if (pos != headEnd + 1) {
            if (owner) fail(decl.name, "qualified class template definition requires namespace scope");
            // Keep only the unqualified class name in the replayed body.
            // A qualified definition must complete a prior declaration, and
            // the written owner must declare the member itself.
            unqualified = tokens[pos - 1];
            primary = &qualifiedClassTemplate(decl, *unqualified, explicitOwner);
            body = pos;
        } else
            headEnd = pos;
        if (explicitOwner && !decl.owner) fail(decl.name, "expected a member class specialization");
        if (special) {
            keyArguments = templateArguments(primary);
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
            return explicitFunction(start, explicitOwner ? ExplicitForm::nestedSpecialization
                                                         : ExplicitForm::specialization);
        }
        // In the absence of an unambiguous initializer, retain the
        // usual function interpretation of parenthesized declarations.
        auto variableStart = [&] {
            if (pos <= first || tokens[pos - 1].kind != TokenKind::identifier) return false;
            if (at("=") || at("{") || at(";")) return true;
            if (!at("(")) return false;
            const auto& next = peek(1);
            if (next.kind == TokenKind::number || next.kind == TokenKind::character ||
                next.kind == TokenKind::string || (next.text == "[" && peek(2).text != "[") ||
                next.text == "true" || next.text == "false" || next.text == "nullptr" || next.text == "{" ||
                next.text == "+" || next.text == "-" || next.text == "!" || next.text == "~")
                return true;
            return std::ranges::any_of(decl.parameters, [&](const auto& param) {
                return param.valueType && param.name.text == next.text;
            });
        };
        TemplateNesting prefix;
        for (;;) {
            if (prefix.at(0) && variableStart()) {
                if (owner && std::none_of(tokens.begin() + first, tokens.begin() + pos,
                                          [](auto& token) { return token.text == "static"; }))
                    fail(start, "member variable template requires static");
                decl.name = tokens[pos - 1];
                return valueTemplate(std::move(decl), first);
            }
            if (prefix.at(0) && (at("(") || at("operator"))) break;
            if (at("decltype") || (at("explicit") && peek(1).text == "(")) {
                take();
                skipParentheses();
                continue;
            }
            if (at(";") || (prefix.at(0) && at("{"))) fail(start, "expected function template");
            prefix.accept(take().text);
            if (!prefix.valid()) fail(start, "unbalanced function template header");
        }
        auto memberStart = at("operator") ? pos : pos - 1;
        if (at("operator")) {
            decl.name = templateOperatorName();
        } else {
            if (pos == first || tokens[pos - 1].kind != TokenKind::identifier)
                fail(start, "expected a function template name");
            decl.name = tokens[pos - 1];
        }
        auto qualifier = memberQualifier(first, memberStart);
        if (qualifier != memberStart) {
            if (owner) fail(decl.name, "qualified member template requires namespace scope");
            owner = &functionTemplateOwner(decl, qualifier, memberStart);
            // Replay the definition in the declaring class, so omit only
            // the qualifier from the otherwise unchanged declarator.
            headEnd = qualifier;
            body = memberStart;
        }
        if (owner) {
            if (decl.name.text == owner->name.text) owner->constructors = true;
            unit.memberTemplateNames.insert(decl.name.text);
        }
        auto prefixEnd = pos;
        decl.head.open = prefixEnd - first;
        templateFormals(decl);
        if (decl.name.text.starts_with("operator\"\"")) {
            if (owner) fail(decl.name, "literal operators must be namespace-scope functions");
            if (decl.parameters.size() != 1 || !decl.variadic() ||
                decl.parameters.front().valueType != types.character || !decl.formals.empty())
                fail(decl.name, "literal operator template requires <char...> and no function parameters");
            auto name = decl.name;
            name.text = space + name.text;
            registerLiteral(name, LiteralKind::digits);
        }
        if (decl.name.text == conversionTemplate) {
            if (!owner) fail(decl.name, "conversion function template requires a class");
            if (!decl.formals.empty()) fail(decl.name, "conversion function cannot take parameters");
            auto resume = pos;
            pos = specifiers;
            while (pos < qualifier) {
                if (eat("inline") || eat("constexpr") || eat("consteval")) continue;
                if (!eat("explicit")) fail(peek(), "invalid conversion template specifier");
                if (at("(")) skipParentheses();
            }
            pos = resume;
            // Treat only the destination as a deduction argument. The
            // replayed signature still has just its implicit object.
            decl.formals.emplace_back(tokens.begin() + memberStart + 1, tokens.begin() + prefixEnd);
            decl.required = 1;
        }
        decl.head.close = pos - first - 1;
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
        std::optional<std::size_t> constructorInit;
        if (owner && decl.name.text == owner->name.text) constructorInit = constructorInitializers();
        TemplateNesting suffix;
        while (!suffix.at(0) || (!at("{") && !(at("=") && peek(1).text == "delete"))) {
            if (suffix.at(0) && at("requires")) {
                if (!trailing.empty()) fail(peek(), "duplicate requires-clause");
                trailing = constraintClause();
                if (owner && decl.name.text == owner->name.text) constructorInit = constructorInitializers();
                continue;
            }
            if (at(";")) {
                if (!suffix.at(0)) fail(start, "unbalanced trailing return type");
                forward = true;
                break;
            }
            suffix.accept(take().text);
            if (!suffix.valid()) fail(start, "unbalanced trailing return type");
        }
        decl.head.prototype = forward;
        decl.head.end = constructorInit.value_or(pos) - first;
        if (body) {
            auto omitted = body - headEnd;
            decl.head.open -= omitted;
            decl.head.close -= omitted;
            decl.head.end -= omitted;
        }
    }
    if (forward) {
        expect(";");
    } else if (!decl.record && eat("=")) {
        // A deleted overload participates in deduction like any other.
        // Diagnose only if overload resolution actually selects it.
        expect("delete");
        expect(";");
    } else
        templateBody(start, decl.record);
    if (!forward || !decl.record) {
        if (body) {
            decl.tokens.assign(tokens.begin() + first, tokens.begin() + headEnd);
            if (unqualified) decl.tokens.push_back(*unqualified);
            decl.tokens.insert(decl.tokens.end(), tokens.begin() + body, tokens.begin() + pos);
        } else
            decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
        decl.tokens.push_back(eof(start));
    }
    if (!unqualified) decl.name.text = (owner ? owner->type->name + "::" : space) + decl.name.text;
    auto& key = decl.name.text;
    if (!owner || decl.record) unit.names.insert(key);
    if (decl.record) {
        constrain(decl, {});
        classTemplate(std::move(decl), start, special, std::move(keyArguments));
    } else {
        if (!owner && !space.empty()) unit.adlNames.insert(key.substr(space.size()));
        constrain(decl, trailing);
        functionTemplate(std::move(decl), body != 0 || outer, outer);
    }
}

// In A<B<int>>::Cell<char> or A<int>::read<double>, only the last
// argument list selects the member. Resolve the concrete qualifier once
// and leave the member arguments to the class or function parser.
Token Parser::specializationName() {
    auto name = qualifiedName();
    if (!at("<")) return name;
    TemplateNesting nesting{1};
    std::size_t i = 1;
    while (nesting.angles > 0 && peek(i).kind != TokenKind::end)
        nesting.accept(peek(i++).text);
    if (!nesting.at(0) || peek(i).text != "::") return name;
    if (!unit.classTemplates.contains(templateName(name.text)))
        fail(name, "missing enclosing class template");
    auto enclosing = resolveDeclaredType(specializeClass(name), name);
    if (enclosing->tag != Tag::Record) fail(name, "expected an enclosing class");
    expect("::");
    auto member = at("operator") ? operatorName() : identifier();
    member.text = enclosing->name + "::" + member.text;
    return member;
}

void Parser::explicitInstantiation(const Token& start, bool declaration) {
    const bool isUnion = at("union");
    if (!eat("struct") && !eat("class") && !eat("union"))
        return explicitFunction(start, declaration ? ExplicitForm::declaration : ExplicitForm::instantiation);
    auto name = specializationName();
    auto primary = findClassTemplate(name);
    if (!primary || !primary->record || !at("<")) fail(name, "expected a class template specialization");
    if (primary->union_ != isUnion) fail(name, "conflicting union and class tags");
    if (!primary->name.text.starts_with(space)) fail(name, "definition outside the enclosing namespace");
    auto type = resolveDeclaredType(specializeClass(name), name);
    expect(";");
    if (type->tag != Tag::Record) fail(name, "expected a complete class template specialization");
    unit.requireDefinition(type, name);
    auto& record = unit.record(type);
    if (record.origin == Record::Origin::specialization) return;
    if (record.explicitInstantiation) fail(name, "duplicate explicit instantiation");
    record.explicitInstantiation = !declaration;
    // Only the definitions available here participate. Member templates
    // have their own argument lists and are requested independently.
    for (auto fn : record.methods)
        if (fn->body && !fn->flags.immediate) requestInstantiation(*fn, start, declaration);
}

// Keep the declaration (and any pointers to it, including virtual slots)
// intact. A deferred primary body has not been instantiated yet, so the
// specialization can replace it without asking it to type-check.
void Parser::specializeMember(Function& member, Decl d, Flags spec) {
    if (member.templateUse != TemplateUse::ordinary &&
        (member.templateUse != TemplateUse::specialization || member.body || member.flags.deleted))
        fail(d.name, "duplicate member specialization or specialization after instantiation");
    if (member.body) {
        auto pending = unit.pendingBodies.find(member.body);
        if (pending == unit.pendingBodies.end() || pending->second.parsing)
            fail(d.name, "member specialization after instantiation");
        unit.pendingBodies.erase(pending);
        member.body = nullptr;
    }
    member.name.location = d.name.location;
    // An explicit specialization does not inherit implicit inline from
    // the definition of the primary member inside its class.
    if (member.templateUse == TemplateUse::ordinary) member.flags.inlined = false;
    member.templateUse = TemplateUse::specialization;
    member.flags.deleted = false;
    if (!function(std::move(d), spec, &unit.record(member.owner))) expect(";");
}

// Match a definition to the signature of its primary. Do not instantiate
// the primary body here: it need not make sense for the specialized type.
void Parser::explicitFunction(const Token& start, ExplicitForm form) {
    const bool declaration = form == ExplicitForm::declaration;
    const bool instantiateOnly = form == ExplicitForm::instantiation || declaration;
    const bool explicitOwner = form == ExplicitForm::nestedSpecialization;
    auto spec = flags();
    if (instantiateOnly) {
        if (spec.internal || spec.external || spec.inlined || spec.constant || spec.virtual_ ||
            spec.staticInit || spec.mutable_)
            fail(start, "invalid specifier on an explicit instantiation");
    } else if (spec.internal || spec.external)
        fail(start, "storage class on an explicit function specialization");
    ExplicitArguments explicitArgs;
    auto decl = declarator(specifier(), false, false, &explicitArgs);
    if (decl.type->tag != Tag::Function) fail(start, "expected function specialization");
    auto key = space + decl.name.text;
    std::optional<Scope> classScope;
    auto owner = memberScope(decl.name, classScope);
    if (owner) {
        unit.requireDefinition(owner, decl.name);
        if (!owner->name.starts_with(space)) fail(decl.name, "definition outside the enclosing namespace");
        if (!unit.declaration(owner).templatedBody() && explicitOwner)
            fail(decl.name, "extra template head for a member of a non-template class");
        decl.name.text.erase(0, decl.name.text.rfind("::") + 2);
        key = owner->name + "::" + decl.name.text;
    } else if (explicitOwner)
        fail(start, "expected a member function template specialization");
    std::vector<ArgumentType> actual;
    for (auto& param : decl.parameters) {
        if (param.init)
            fail(param.name, instantiateOnly ? "default argument on an explicit instantiation"
                                             : "default argument on an explicit specialization");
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
        if (p.eat("->")) type = p.trailingReturnType();
        return std::tuple{type, constant, ref};
    };
    auto posAfterDecl = pos;
    auto result = suffix(*this, decl.type->sub);
    if (instantiateOnly)
        expect(";");
    else
        pos = posAfterDecl;
    if (!explicitOwner && owner && unit.declaration(owner).templatedBody()) {
        if (!explicitArgs) {
            auto [type, constant, ref] = result;
            if (auto fn =
                    memberDeclaration(unit.declaration(owner), decl, Special::ordinary, constant, ref)) {
                if (fn->type->sub != type) fail(decl.name, "conflicting function return type");
                if (instantiateOnly) return requestInstantiation(*fn, start, declaration);
                return specializeMember(*fn, std::move(decl), spec);
            }
        }
        if (!instantiateOnly) {
            if (unit.functionTemplates.contains(key))
                fail(decl.name, "member of a class template requires a separate template head");
            fail(decl.name, "no matching member declaration for '" + key + "'");
        }
    }
    auto group = unit.functionTemplates.find(key);
    if (group == unit.functionTemplates.end()) fail(decl.name, "unknown primary function template");
    if (!explicitArgs) explicitArgs.emplace();
    for (auto& primary : group->second) {
        auto args = deduceFunction(unit, primary, *explicitArgs, actual);
        if (!args) continue;
        try {
            auto bound = bindings(unit, primary, args->arguments, true, args->afterPack);
            bound.name = "$match" + std::to_string(unit.uniqueName++);
            Parser probe(unit, primary.tokens);
            probe.substituting = true;
            probe.bindParameters(primary, bound);
            if (!primary.leadingConstraint.empty() && !probe.constraint(primary.leadingConstraint, true))
                continue;
            auto originalFlags = probe.flags();
            auto original = probe.declarator(probe.specifier());
            if (original.type->tag != Tag::Function || original.type->parameters != decl.type->parameters ||
                suffix(probe, original.type->sub) != result || !probe.trailingConstraint(original.parameters))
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
    if (instantiateOnly) {
        // Reuse the same signature and body that a call or an address
        // expression would select, including any earlier specialization.
        auto& cached =
            instantiateDeduced(unit, primary, {match->binding.arguments, match->binding.afterPack}, false);
        if (!cached.function) fail(start, "incomplete function template instantiation");
        return requestInstantiation(*cached.function, start, declaration);
    }
    auto prior = std::ranges::find_if(primary.instances, [&](const auto& item) {
        return item.arguments == match->binding.arguments && item.afterPack == match->binding.afterPack;
    });
    if (prior != primary.instances.end()) {
        auto fn = prior->function;
        if (!fn || fn->templateUse != TemplateUse::specialization || fn->body || fn->flags.deleted)
            fail(decl.name, "duplicate function specialization or specialization after instantiation");
    } else {
        if (unit.instanceCount >= 4096) fail(decl.name, "template instance limit exceeded");
        primary.instances.emplace_back(std::move(match->binding));
        prior = std::prev(primary.instances.end());
        prior->name = primary.name.text + "$" + std::to_string(unit.instanceCount++);
    }
    auto& item = *prior;
    for (std::size_t i = 0; i < decl.parameters.size(); ++i)
        decl.parameters[i].init = match->parameters[i].init;
    spec.internal = match->spec.internal;
    spec.access = primary.access;
    if (!owner) decl.name.text = item.name;

    // Use the ordinary definition path, including parameter scope, deleted
    // overloads and deferred generation, then cache it under the primary.
    auto previous = std::exchange(instance, &item);
    if (!function(std::move(decl), spec, owner ? &unit.record(owner) : nullptr)) expect(";");
    instance = previous;
    item.function->origin = &primary;
    item.function->templateUse = TemplateUse::specialization;
}

void Parser::bindParameters(const TemplateEnvironment& decl, const Instance& args) {
    space = decl.space;
    names = decl.context;
    auto& scope = names.emplace_back();
    if (decl.variadic()) {
        auto& last = decl.parameters.back();
        scope.packs.try_emplace(last.name.text);
        if (!last.valueType) scope.typePack = last.name.text;
        if (last.head) scope.templateHeads[last.name.text] = last.head;
    }
    auto count = args.arguments.size();
    for (std::size_t i = 0; i < count + args.afterPack.size(); ++i) {
        const auto& param = i < count ? decl.parameter(i) : decl.afterPack[i - count];
        const auto& arg = i < count ? args.arguments[i] : args.afterPack[i - count];
        auto name = param.name.text;
        if (param.pack) {
            name = "$pack" + std::to_string(unit.uniqueName++);
            scope.packs.at(param.name.text).push_back(name);
        }
        if (arg.primary) {
            scope.imports[name] = arg.primary->name.text;
            scope.templateHeads[name] = param.head;
        } else if (arg.value && arg.type->tag == Tag::Record) {
            scope.imports[name] = unit.globals.at(*arg.value).name.text;
        } else if (arg.value) {
            // Template parameters are lexical bindings, never members
            // of the specialization. In particular an out-of-class member
            // definition can swap the outer parameters' names.
            auto key = args.name + "$arg::" + name;
            unit.constants[key] = {arg.type, *arg.value};
            scope.imports[name] = key;
        } else
            scope.aliases[name] = arg.type;
    }
}

Instance Parser::bindings(Unit& unit, const Pattern& source, const std::vector<TemplateArgument>& arguments,
                          bool substituting, std::span<const TemplateArgument> afterPack) {
    Instance item{{}, source.name.text + "$" + std::to_string(unit.instanceCount)};
    const auto slots = std::max(source.fixed(), arguments.size());
    for (std::size_t i = 0; i < slots + source.afterPack.size(); ++i) {
        bool trailing = i >= slots;
        auto parameter = [&](const TemplateEnvironment& env) -> const TemplateParameter& {
            return trailing ? env.afterPack[i - slots] : env.parameter(i);
        };
        const TemplateEnvironment& decl = source.defaults && !parameter(*source.defaults).fallback.empty()
                                              ? *source.defaults : source;
        const auto& param = parameter(decl);
        auto& result = trailing ? item.afterPack : item.arguments;
        TemplateArgument arg;
        if (i < arguments.size() && arguments[i].bound()) {
            arg = arguments[i];
        } else if (trailing && i - slots < afterPack.size() && afterPack[i - slots].bound()) {
            arg = afterPack[i - slots];
        } else {
            if (param.fallback.empty()) rejectOperand(substituting, param.name, "missing template argument");
            Parser defaults(unit, param.fallback);
            defaults.substituting = substituting;
            defaults.bindParameters(decl, item);
            arg = defaults.templateArgument(bool(param.head), param.valueType);
            if (!defaults.end()) fail(defaults.peek(), "unexpected template default suffix");
        }
        if (param.dependentType.empty()) {
            if (trailing && param.typeParameter && *param.typeParameter >= source.parameters.size()) {
                auto resolved = param;
                resolved.valueType = item.afterPack.at(*param.typeParameter - source.parameters.size()).type;
                resolved.typeParameter.reset();
                result.push_back(normalizedArgument(unit, resolved, item.arguments, arg));
            } else
                result.push_back(normalizedArgument(unit, param, item.arguments, arg));
        } else {
            Parser type(unit, param.dependentType);
            type.substituting = substituting;
            type.bindParameters(decl, item);
            auto resolved = param;
            resolved.valueType = type.typeId();
            if (!type.end()) fail(type.peek(), "unexpected template parameter type suffix");
            if (!resolved.valueType->integral() && !resolved.valueType->memberPointer() &&
                !resolved.valueType->functionPointer() && resolved.valueType->tag != Tag::Enum &&
                resolved.valueType->tag != Tag::Record)
                fail(param.name, "dependent template parameter requires integral type, function pointer, "
                                 "member pointer or structural class");
            result.push_back(normalizedArgument(unit, resolved, item.arguments, arg));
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
    return instantiateDeduced(unit, decl, {std::move(arguments), {}}, substituting, deferRecord);
}

Instance& Parser::instantiateDeduced(Unit& unit, Pattern& decl, FunctionArguments args, bool substituting,
                                     bool deferRecord) {
    auto& arguments = args.arguments;
    if (!decl.variadic() && arguments.size() > decl.fixed())
        rejectOperand(substituting, decl.name, "too many template arguments");
    if (decl.variadic() && arguments.size() > decl.fixed() + maxPackSize)
        fail(decl.name, "parameter pack size limit exceeded");
    TemplateDepth guard(unit, decl.name);

    auto item = bindings(unit, decl, arguments, substituting, args.afterPack);
    auto cached = std::ranges::find_if(decl.instances, [&](const auto& prior) {
        return prior.arguments == item.arguments && prior.afterPack == item.afterPack;
    });
    if (cached != decl.instances.end()) {
        if (cached->rejected) {
            if (substituting) throw SubstitutionFailure(decl.name.location, "invalid dependent type");
            fail(decl.name, "invalid dependent type for '" + decl.name.text + "'");
        }
        if (!decl.record || !unit.declaration(cached->type).pending) return *cached;
    } else {
        if (unit.instanceCount >= 4096) fail(decl.name, "template instance limit exceeded");
        // A constrained class name must be valid even when used only as
        // a pointer target or in a type requirement. Check before exposing
        // a lazily completed shell. A rejected name must not become a type.
        if (decl.record && !decl.leadingConstraint.empty()) {
            Parser check(unit, {eof(decl.name)});
            check.bindParameters(decl, item);
            if (!check.constraint(decl.leadingConstraint, true))
                rejectOperand(substituting, decl.name,
                              "class template constraints not satisfied for '" + decl.name.text + "'");
        }
        item.name = decl.name.text + "$" + std::to_string(unit.instanceCount++);
        decl.instances.emplace_back(std::move(item));
        cached = std::prev(decl.instances.end());
        if (decl.record) {
            auto& shell = *cached;
            shell.type = unit.types.get({Tag::Record, nullptr, false, 0, shell.name});
            auto tag = decl.name;
            if (auto split = tag.text.rfind("::"); split != std::string::npos) tag.text.erase(0, split + 2);
            auto& rec = unit.records.try_emplace(shell.name, tag, shell.type).first->second;
            rec.union_ = decl.union_;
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
    if (decl.record) {
        using Origin = Record::Origin;
        unit.records.at(result.name).origin = explicitMatch       ? Origin::specialization
                                              : selected == &decl ? Origin::primary
                                                                  : Origin::partial;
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
    // The body of a class or variable template is outside its immediate
    // substitution context, even when a constraint was tested by a probe.
    parser.substituting = substituting && !decl.record && !decl.variable;
    try {
        if (!decl.record && !decl.leadingConstraint.empty() &&
            !parser.constraint(decl.leadingConstraint, true))
            rejectOperand(substituting, decl.name,
                          "template constraints not satisfied for '" + decl.name.text + "'");
        if (!decl.deductionTarget.empty())
            parser.instantiateGuide();
        else if (decl.concept_) {
            // A concept-id is a bool prvalue with no storage or address.
            bool value = parser.constraint(Tokens(definition).first(definition.size() - 1), true);
            result.type = unit.types.boolean;
            result.satisfied = value;
            parser.pos = definition.size() - 1;
        } else if (decl.alias)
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
    if (pattern && pattern->record) chargeExpansion(body->token, pos - first);
    PendingBody pending{{tokens.begin() + first, tokens.begin() + pos}, names, space, pattern, instance};
    pending.tokens.push_back(eof(body->token));
    unit.pendingBodies.emplace(body, std::move(pending));
    return body;
}

bool Parser::completeBody(Unit& unit, const Function& fn) {
    if (!fn.templateInstance && !fn.owner) return false;
    auto it = unit.pendingBodies.find(fn.body);
    if (it == unit.pendingBodies.end()) return false;
    TemplateDepth depth(unit, fn.name);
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

Pattern* Parser::findClassTemplate(const Token& name) const {
    auto it = unit.classTemplates.find(templateName(name.text));
    if (it == unit.classTemplates.end()) return nullptr;
    auto& decl = it->second;
    if (decl.owner && !unit.accessible(decl.owner, decl.access, enclosingFunction(), enclosingClass()))
        rejectOperand(substituting, name, "inaccessible member type template");
    return &decl;
}

Ty Parser::specializeClass(const Token& name) {
    auto primary = findClassTemplate(name);
    if (!primary) rejectOperand(substituting, name, "unknown class template");
    auto& decl = *primary;
    auto args = templateArguments(&decl);
    if (discarded) return types.integer;
    args = boundArguments(name, std::move(args));
    if (pendingTypes(args)) {
        auto id = unit.make(Form::name, decl.name);
        id->pendingTemplate = &decl;
        id->arguments = std::move(args);
        return unit.query(id);
    }
    bool deferRecord = (!at("::") || peek(1).text == "*") && !at("{") && !at("(");
    // The declarator might still add a pointer or reference. Only a
    // qualified member lookup or a temporary needs the definition here.
    // Wrong arity of a dependent template-template argument is a
    // substitution failure. instantiate() separately keeps class bodies
    // outside the immediate context once argument binding has succeeded.
    auto& result = instantiate(unit, decl, std::move(args), substituting, deferRecord);
    if (!result.type) fail(name, "recursive incomplete specialization");
    if (!deferRecord) {
        if (substituting && result.type->tag == Tag::Record && unit.record(result.type).pending)
            throw SubstitutionFailure(name.location, "incomplete dependent type");
        unit.requireDefinition(result.type, name);
    }
    return result.type;
}

} // namespace advcc::cpp
