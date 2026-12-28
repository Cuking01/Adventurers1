#include "parser.hpp"

namespace advcc::cpp {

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
        chargeExpansion(op, pos - start);
        std::vector<Token> part(tokens.begin() + start, tokens.begin() + pos);
        part.push_back({TokenKind::end, {}, peek().location});
        Parser child(unit, std::move(part));
        child.names = names;
        child.space = space;
        child.depth = depth;
        child.substituting = substituting || pattern != nullptr;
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
            auto operand = expr();
            auto result = templateValue(operand);
            if (types.plain(result.type) != types.boolean)
                fail(operand->token, "nested requirement must be a boolean constant expression");
            expect(";");
            if (!result.bits) return false;
            continue;
        } else {
            const bool compound = eat("{");
            auto operand = expr();
            if (compound) expect("}");
            // Use decltype((expr)) so that data members retain their
            // expression category. The evaluator inspects types only.
            operand->parenthesized = true;
            resolveDeclaredType(unit.query(operand), operand->token);
            if (compound && at("noexcept")) fail(peek(), "noexcept requirements are not supported");
            if (compound && at("->")) fail(peek(), "return-type requirements need a concept");
        }
        expect(";");
    }
    return true;
}
} // namespace advcc::cpp
