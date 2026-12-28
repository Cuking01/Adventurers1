#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

Parser Parser::constraintContext(Tokens sequence, bool dependent) {
    if (sequence.empty()) fail(peek(), "expected a constraint expression");
    chargeExpansion(sequence.front(), sequence.size());
    std::vector<Token> part(sequence.begin(), sequence.end());
    part.push_back({TokenKind::end, {}, sequence.back().location});
    Parser child(unit, std::move(part));
    child.names = names;
    child.space = space;
    child.depth = depth;
    child.substituting = dependent;
    return child;
}

// Parsing a template-id can already instantiate its arguments. Separate
// conjunctions and disjunctions before parsing any atom so a short circuit
// suppresses substitution, not just evaluation of the final bool.
Parser::ConstraintSplit Parser::splitConstraint(Tokens sequence) const {
    if (sequence.empty()) fail(peek(), "expected a constraint expression");
    std::vector<std::size_t> joins;
    unsigned groups = 0, angles = 0;
    bool wrapped = !sequence.empty() && sequence.front().text == "(";
    bool disjunction = false;
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        const auto& op = sequence[i].text;
        if (op == "(" || op == "[" || op == "{") ++groups;
        if (op == ")" || op == "]" || op == "}") {
            if (!groups) fail(sequence[i], "unbalanced constraint");
            --groups;
            if (!groups && i + 1 != sequence.size()) wrapped = false;
        }
        if (groups == 1 && op == "...") wrapped = false; // preserve folds
        if (groups) continue;
        if (op == "<" && templateOpen(sequence, i)) ++angles;
        if (op == ">" && angles) --angles;
        if (op == ">>" && angles) angles = angles > 1 ? angles - 2 : 0;
        if (angles) continue;
        if (op == "?" || op == ",") {
            joins.clear();
            break;
        }
        if (op == "||" && !disjunction) {
            joins.clear();
            disjunction = true;
        }
        if (op == "||" || (!disjunction && op == "&&")) joins.push_back(i);
    }
    if (groups) fail(sequence.front(), "unbalanced constraint");
    return {std::move(joins), wrapped && sequence.size() >= 2, disjunction};
}

// Recognize a concept-name as a type-constraint without resolving the
// types in its argument list. The first argument will be the parameter.
std::vector<Token> Parser::typeConstraint() {
    std::size_t i = 0;
    std::string name;
    if (at("::")) {
        name = "::";
        ++i;
    }
    for (;;) {
        if (peek(i).kind != TokenKind::identifier) return {};
        name += peek(i++).text;
        if (peek(i).text != "::") break;
        name += peek(i++).text;
    }
    auto it = unit.variableTemplates.find(resolveName(name));
    if (it == unit.variableTemplates.end() || !it->second.concept_) return {};
    auto start = pos;
    pos += i;
    std::vector<Token> result(tokens.begin() + start, tokens.begin() + pos);
    if (!at("<")) return result;
    TemplateNesting nesting;
    do {
        if (nesting.at(1) && at(">>")) {
            auto token = peek();
            token.text = ">";
            result.push_back(std::move(token));
            closeAngle();
            break;
        }
        auto token = take();
        nesting.accept(token.text);
        if (!nesting.valid()) fail(token, "unbalanced type-constraint");
        result.push_back(std::move(token));
    } while (!nesting.at(0));
    return result;
}

// A constrained template parameter precedes the written requires-clause.
// Invented parameters in abbreviated functions contribute after that clause.
void Parser::addRequirement(Pattern& decl, std::vector<Token> part) {
    if (part.empty()) return;
    auto& dest = decl.leadingConstraint;
    auto location = part.front().location;
    if (!dest.empty()) dest.push_back({TokenKind::symbol, "&&", location});
    dest.push_back({TokenKind::symbol, "(", location});
    dest.insert(dest.end(), std::make_move_iterator(part.begin()), std::make_move_iterator(part.end()));
    dest.push_back({TokenKind::symbol, ")", location});
}

void Parser::constrainParameter(Pattern& decl, std::vector<Token> prefix) {
    if (prefix.empty()) return;
    const auto& param = decl.parameters.back();
    const auto& name = param.name;
    auto symbol = [&](std::string op) { return Token{TokenKind::symbol, std::move(op), name.location}; };
    auto open = std::ranges::find(prefix, "<", &Token::text);
    std::vector<Token> test(prefix.begin(), open);
    test.push_back(symbol("<"));
    if (param.valueType) {
        test.push_back({TokenKind::identifier, "decltype", name.location});
        test.push_back(symbol("("));
        test.push_back(name);
        test.push_back(symbol(")"));
    } else
        test.push_back(name);
    if (open == prefix.end())
        test.push_back(symbol(">"));
    else {
        if (open + 2 != prefix.end()) test.push_back(symbol(","));
        test.insert(test.end(), open + 1, prefix.end());
    }
    if (param.pack) {
        test.push_back(symbol("&&"));
        test.push_back(symbol("..."));
    }
    addRequirement(decl, std::move(test));
}

// A requires-clause is a sequence of primary expressions. Do not parse
// dependent arguments yet: the body of a nested requires-expression can
// contain braces and an arbitrary number of semicolons.
std::vector<Token> Parser::constraintClause() {
    expect("requires");
    auto first = pos;
    do {
        if (at("(")) {
            skipParentheses();
        } else if (at("requires")) {
            auto start = take();
            if (at("(")) skipParentheses();
            templateBody(start, false);
        } else if (at("true") || at("false")) {
            take();
        } else {
            eat("::");
            do {
                eat("template");
                identifier();
                if (eat("<")) {
                    TemplateNesting nesting{1};
                    while (!nesting.at(0)) {
                        nesting.accept(take().text);
                        if (!nesting.valid()) fail(peek(), "unbalanced constraint arguments");
                    }
                }
            } while (eat("::"));
        }
    } while (eat("&&") || eat("||"));
    return {tokens.begin() + first, tokens.begin() + pos};
}

bool Parser::trailingConstraint(const std::vector<Variable>& params) {
    if (!at("requires")) return true;
    Scope parameters(*this);
    names.back().packs = pendingPacks;
    for (auto& param : params)
        if (!param.name.text.empty()) declareLocal(param.name, param.type);
    return constraint(constraintClause(), true);
}

namespace {
// A short chain of disjunctions can expand exponentially. Bound both
// distribution and argument substitution before allocating the result.
constexpr std::size_t maxAlternatives = 128;
using Spelling = std::vector<std::string>;
using Mapping = std::map<std::string, Spelling>;

std::string slotName(std::size_t i) {
    return "@" + std::to_string(i);
}

std::size_t weight(const ConstraintTerm& term) {
    std::size_t size = term.size();
    for (const auto& atom : term)
        for (const auto& arg : atom.mapping)
            size += arg.size();
    return size;
}

Constraints combine(Constraints a, Constraints b, bool either, const Token& where) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    auto count = either ? a.size() + b.size() : a.size() * b.size();
    if (count > maxAlternatives) fail(where, "constraint normalization limit exceeded");
    if (either) {
        for (auto& term : b)
            a.push_back(std::move(term));
        return a;
    }
    Constraints result;
    std::size_t size = 0;
    for (const auto& left : a)
        for (const auto& right : b) {
            size += weight(left) + weight(right);
            if (size > 65536) fail(where, "constraint normalization limit exceeded");
            auto& term = result.emplace_back(left);
            term.insert(right.begin(), right.end());
        }
    return result;
}
} // namespace

void Parser::constrain(Pattern& decl, Tokens trailing) {
    if (!decl.leadingConstraint.empty()) decl.constraints = normalize(decl, decl.leadingConstraint);
    if (!trailing.empty())
        decl.constraints = combine(std::move(decl.constraints), normalize(decl, trailing), false, decl.name);
}

// Normalize at the declaration, before deduction. Reusing a named concept
// preserves its source atoms while composing their parameter mappings.
Constraints Parser::normalize(const Pattern& decl, Tokens sequence) {
    Depth guard(*this);
    auto [joins, wrapped, either] = splitConstraint(sequence);
    if (wrapped) return normalize(decl, sequence.subspan(1, sequence.size() - 2));
    if (!joins.empty()) {
        Constraints result;
        std::size_t start = 0;
        joins.push_back(sequence.size());
        for (auto end : joins) {
            auto part = normalize(decl, sequence.subspan(start, end - start));
            result = combine(std::move(result), std::move(part), either, sequence.front());
            start = end + 1;
        }
        return result;
    }
    // A bare qualified concept-id is transparent. In particular a negation
    // or a fold around that id remains an independent atomic constraint.
    std::string name;
    std::size_t i = 0;
    if (sequence.front().text == "::") {
        name = "::";
        ++i;
    }
    while (i < sequence.size() && sequence[i].kind == TokenKind::identifier) {
        name += sequence[i++].text;
        if (i == sequence.size() || sequence[i].text != "::") break;
        name += sequence[i++].text;
    }
    if (!name.empty() && i < sequence.size() && sequence[i].text == "<") {
        auto it = unit.variableTemplates.find(resolveName(name));
        if (it != unit.variableTemplates.end() && it->second.concept_) {
            auto mapped = mapConcept(decl, it->second, sequence.subspan(i));
            if (!mapped.empty()) return mapped;
        }
    }
    ConstraintAtom atom{unit.uniqueName++, {}};
    for (std::size_t k = 0; k < decl.parameters.size(); ++k) {
        const auto& parameter = decl.parameters[k];
        if (std::ranges::any_of(sequence, [&](auto& t) { return t.text == parameter.name.text; }))
            atom.mapping.push_back({slotName(k)});
    }
    return {{std::move(atom)}};
}

Constraints Parser::mapConcept(const Pattern& decl, const Pattern& target, Tokens sequence) {
    auto& at = sequence.front();
    std::map<std::string, std::string> parameters;
    for (std::size_t k = 0; k < decl.parameters.size(); ++k)
        parameters.emplace(decl.parameters[k].name.text, slotName(k));

    // Split actual arguments without instantiating them. When >> closes
    // two template-ids, only one > belongs to the inner argument.
    std::vector<Spelling> args(1);
    TemplateNesting nesting{1};
    std::size_t i = 1;
    for (; i < sequence.size(); ++i) {
        auto& text = sequence[i].text;
        if (text == "," && nesting.at(1)) {
            args.emplace_back();
            continue;
        }
        nesting.accept(text);
        if (!nesting.valid()) return {};
        bool split = !nesting.groups && text == ">>";
        if (split) args.back().push_back(">");
        if (nesting.at(0)) break;
        if (auto it = parameters.find(text); it != parameters.end())
            args.back().push_back(it->second);
        else
            args.back().push_back(split ? ">" : text);
    }
    if (!nesting.at(0) || i + 1 != sequence.size()) return {};
    if (args.size() == 1 && args.front().empty()) args.clear();

    auto append = [&](Spelling& into, const std::string& word, const Mapping& bindings) {
        auto it = bindings.find(word);
        if (it == bindings.end()) {
            chargeExpansion(at, 1);
            into.push_back(word);
        } else {
            chargeExpansion(at, it->second.size() + 1);
            into.insert(into.end(), it->second.begin(), it->second.end());
        }
    };

    // A missing default can depend on earlier parameters. Check arity only
    // if substitution actually reaches this constraint.
    Mapping actual, defaults;
    for (std::size_t k = 0; k < target.parameters.size(); ++k) {
        auto& param = target.parameters[k];
        auto& arg = actual[slotName(k)];
        if (param.pack) {
            for (auto j = k; j < args.size(); ++j) {
                if (j > k) arg.push_back(",");
                arg.insert(arg.end(), args[j].begin(), args[j].end());
            }
        } else if (k < args.size())
            arg = std::move(args[k]);
        else
            for (const auto& t : param.fallback)
                if (t.kind != TokenKind::end) append(arg, t.text, defaults);
        defaults.emplace(param.name.text, arg);
    }
    Constraints result;
    for (const auto& term : target.constraints) {
        auto& copy = result.emplace_back();
        for (const auto& atom : term) {
            ConstraintAtom mapped{atom.source, {}};
            for (const auto& expression : atom.mapping) {
                auto& part = mapped.mapping.emplace_back();
                for (const auto& word : expression)
                    append(part, word, actual);
            }
            copy.insert(std::move(mapped));
        }
    }
    return result;
}

bool Parser::constraint(Tokens sequence, bool dependent) {
    Depth guard(*this);
    auto [joins, wrapped, disjunction] = splitConstraint(sequence);
    if (wrapped) return constraint(sequence.subspan(1, sequence.size() - 2), dependent);
    std::size_t start = 0;
    for (auto end : joins) {
        if (constraint(sequence.subspan(start, end - start), dependent) == disjunction) return disjunction;
        start = end + 1;
    }
    if (start) return constraint(sequence.subspan(start), dependent);
    auto atom = constraintContext(sequence, dependent);
    try {
        auto expression = atom.expr();
        if (!atom.end()) fail(atom.peek(), "unexpected token after constraint");
        auto result = atom.templateValue(expression);
        if (types.plain(result.type) != types.boolean)
            fail(sequence.front(), "constraint must be a boolean constant expression");
        return result.bits != 0;
    } catch (const SubstitutionFailure&) {
        if (!dependent) throw;
        return false;
    }
}

// Apply a type-constraint to the type substituted for the placeholder,
// not to e.g. the whole pointer declarator. Keep a collapsed lvalue
// reference when auto&& participates in forwarding deduction.
void TypeContext::checkPlaceholder(const Flags& flags, Ty pattern, Ty result) const {
    if (!flags.placeholder || !pattern->undeduced()) return;
    auto& condition = *flags.placeholder;
    auto& t = unit.types;
    auto type = result;
    if (pattern != t.exact) {
        if (pattern->reference()) {
            bool forward =
                pattern->tag == Tag::RReference && pattern->sub == t.deduced && type->tag == Tag::Reference;
            pattern = pattern->sub;
            if (!forward && type->reference()) type = type->sub;
        }
        while (pattern->pointer() || pattern->memberPointer()) {
            if (pattern->tag != type->tag) fail(condition.name, "invalid constrained placeholder type");
            type = type->sub;
            pattern = pattern->sub;
        }
        if (pattern->readOnly) type = t.plain(type);
    }
    auto args = condition.arguments;
    for (auto& arg : args)
        arg.type = resolve(arg.type, condition.name);
    args.insert(args.begin(), TemplateArgument{type});
    auto& decl = unit.variableTemplates.at(condition.name.text);
    auto& match = Parser::instantiate(unit, decl, std::move(args));
    if (!match.type) fail(condition.name, "recursive concept definition");
    if (!match.satisfied)
        fail(condition.name,
             "deduced type '" + describe(type) + "' does not satisfy '" + condition.name.text + "'");
    if (synchronize) synchronize();
}

bool Parser::returnConstraint(Ty type) {
    auto name = referenceName();
    auto it = unit.variableTemplates.find(name.text);
    if (it == unit.variableTemplates.end() || !it->second.concept_)
        fail(name, "return-type requirement expects a concept");
    std::vector<TemplateArgument> args;
    if (at("<")) args = templateArguments();
    args.insert(args.begin(), TemplateArgument{type});
    auto& result = instantiate(unit, it->second, std::move(args), substituting);
    if (!result.type) fail(name, "recursive concept definition");
    return result.satisfied;
}

// A failed requirement stops substitution in lexical order. First locate
// the whole expression, so a failed type-id (even in the local parameter
// list) cannot leave the surrounding parser inside its braces.
E Parser::requiresExpression() {
    auto op = expect("requires");
    auto start = pos;
    if (at("(")) skipParentheses();
    templateBody(op, false);
    bool satisfied = false;
    if (!discarded) {
        auto child = constraintContext(Tokens(tokens).subspan(start, pos - start), substituting || pattern);
        try {
            satisfied = child.requirements();
        } catch (const SubstitutionFailure&) {
            if (!child.substituting) throw;
        }
    }
    op.text = satisfied ? "true" : "false";
    return unit.make(Form::literal, std::move(op));
}

bool Parser::requirements() {
    Scope scope(*this);
    if (eat("(")) {
        auto params = parameters();
        names.back().packs = std::exchange(pendingPacks, {});
        for (const auto& param : params) {
            if (param.init) fail(param.name, "requirement parameter cannot have a default argument");
            if (!param.name.text.empty() && !declareLocal(param.name, param.type))
                fail(param.name, "duplicate requirement parameter");
        }
    }
    expect("{");
    if (at("}")) fail(peek(), "empty requirement list");
    while (!eat("}")) {
        if (at("typename")) {
            auto at = peek();
            resolveDeclaredType(specifier(), at);
        } else if (eat("requires")) {
            auto start = pos;
            unsigned nested = 0;
            while (nested || !at(";")) {
                if (at("{")) ++nested;
                if (at("}")) {
                    if (!nested) fail(peek(), "expected ';' after nested requirement");
                    --nested;
                }
                take();
            }
            if (!constraint(Tokens(tokens).subspan(start, pos - start), substituting)) return false;
            expect(";");
            continue;
        } else {
            const bool compound = eat("{");
            auto operand = expr();
            if (compound) expect("}");
            // Use decltype((expr)) so that data members retain their
            // expression category. The evaluator inspects types only.
            operand->parenthesized = true;
            auto type = resolveDeclaredType(unit.query(operand), operand->token);
            if (compound && at("noexcept")) fail(peek(), "noexcept requirements are not supported");
            if (compound && eat("->") && !returnConstraint(type)) return false;
        }
        expect(";");
    }
    return true;
}
} // namespace advcc::cpp
