#include "parser.hpp"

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
bool Parser::constraint(Tokens sequence, bool dependent) {
    Depth guard(*this);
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
    if (wrapped && sequence.size() >= 2)
        return constraint(sequence.subspan(1, sequence.size() - 2), dependent);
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
