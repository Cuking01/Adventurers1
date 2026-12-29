#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
bool opens(std::string_view op) {
    return op == "(" || op == "[" || op == "{";
}
bool closes(std::string_view op) {
    return op == ")" || op == "]" || op == "}";
}

// sizeof...(pack) consumes its own pack and does not depend on the
// current index of a surrounding expansion.
bool measured(std::span<const Token> tokens, std::size_t i) {
    return i >= 3 && tokens[i - 3].text == "sizeof" && tokens[i - 2].text == "..." &&
           tokens[i - 1].text == "(";
}
} // namespace

const std::vector<std::string>* Parser::pack(std::string_view name) const {
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        const auto found = it->packs.find(name);
        if (found != it->packs.end()) return &found->second;
    }
    return nullptr;
}

bool Parser::hasPacks() const {
    return std::ranges::any_of(names, [](const auto& scope) { return !scope.packs.empty(); });
}

bool Parser::templateOpen(Tokens sequence, std::size_t i) const {
    if (!i || sequence[i - 1].kind != TokenKind::identifier) return false;
    auto& head = sequence[i - 1].text;
    // Named casts introduce an angle-delimited type-id. Count both levels
    // of static_cast<Ref<T>>(xs)... before looking for the outer ellipsis.
    if (head == "static_cast" || head == "const_cast" || head == "reinterpret_cast") return true;
    // A template pack has no single primary until expansion chooses an
    // element. Its inner commas still belong to the template-id.
    if (pack(head) &&
        std::ranges::any_of(names, [&](const auto& s) { return s.templateHeads.contains(head); }))
        return true;
    auto name = templateName(head);
    return unit.classTemplates.contains(name) || unit.functionTemplates.contains(name) ||
           unit.variableTemplates.contains(name) ||
           (i >= 2 && (sequence[i - 2].text == "::" || sequence[i - 2].text == "template"));
}

// An inner expansion binds its own occurrences first. In
// f((g(xs...) + xs)...) only the second xs belongs to the outer pattern.
// Remember the beginning of each argument and of each enclosing fold.
std::vector<std::size_t> Parser::unexpanded(Tokens pattern) const {
    std::vector<std::size_t> uses;
    struct Group {
        std::size_t start, argument;
        bool angle, fold = false;
    };
    std::vector<Group> groups{{0, 0, false}};
    auto pop = [&] {
        if (groups.size() == 1) return;
        if (groups.back().fold) uses.resize(groups.back().start);
        groups.pop_back();
    };
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        auto& token = pattern[i];
        auto& op = token.text;
        if (opens(op) || (op == "<" && templateOpen(pattern, i))) {
            groups.push_back({uses.size(), uses.size(), op == "<"});
        } else if (closes(op)) {
            pop();
        } else if ((op == ">" || op == ">>") && groups.back().angle) {
            pop();
            if (op == ">>" && groups.back().angle) pop();
        } else if (op == ",") {
            groups.back().argument = uses.size();
        } else if (op == "..." && i && pattern[i - 1].text != "sizeof") {
            auto& prev = pattern[i - 1];
            if (prev.kind == TokenKind::identifier || closes(prev.text) || prev.text == ">" ||
                prev.text == ">>")
                uses.resize(groups.back().argument);
            else
                groups.back().fold = true;
        } else if (token.kind == TokenKind::identifier && !measured(pattern, i) && pack(op)) {
            uses.push_back(i);
        }
    }
    return uses;
}

std::optional<std::size_t> Parser::packSize(Tokens pattern) const {
    std::optional<std::size_t> count;
    for (auto i : unexpanded(pattern)) {
        auto& token = pattern[i];
        auto size = pack(token.text)->size();
        if (count && *count != size) fail(token, "mismatched parameter pack lengths");
        count = size;
    }
    return count;
}

void Parser::chargeExpansion(const Token& at, std::size_t count) {
    if (count > 1'000'000 - unit.packTokens) fail(at, "template expansion token limit exceeded");
    unit.packTokens += count;
}

// Parse one isolated copy of an expansion pattern. The aliases resolve
// to full types (including references), not printed type names. Do not
// modify the parent's tokens or lifetime of a pending lookahead.
Parser Parser::substitute(Tokens pattern, std::size_t item, const Token* suffix) {
    chargeExpansion(peek(), pattern.size() + 1);
    std::vector<Token> part(pattern.begin(), pattern.end());
    for (auto i : unexpanded(pattern)) {
        auto items = pack(part[i].text);
        if (item >= items->size()) fail(part[i], "mismatched parameter pack lengths");
        part[i].text = (*items)[item];
    }
    if (suffix) part.push_back(*suffix);
    part.push_back({TokenKind::end, {}, peek().location});
    Parser child(unit, std::move(part));
    child.names = names;
    child.space = space;
    child.depth = depth;
    child.substituting = substituting;
    child.discarded = discarded;
    return child;
}

E Parser::packLength() {
    auto token = expect("sizeof");
    expect("...");
    expect("(");
    auto name = identifier();
    expect(")");
    auto items = pack(name.text);
    if (!items) fail(name, "expected a parameter pack");
    token.kind = TokenKind::number;
    token.text = std::to_string(items->size()) + "u";
    return unit.make(Form::literal, token);
}

// Called at a parameter or argument boundary. A nested call or a fold
// owns any ellipsis inside its delimiters. At this level a single item
// can contribute zero, one, or several ordinary declarations/expressions.
bool Parser::expand(PackUse use, const std::function<void(Parser&)>& parse) {
    if (!hasPacks()) return false;
    // In a pack init-capture the ellipsis precedes the identifier.
    // Its initializer ends at the enclosing comma or closing bracket.
    bool capture = use == PackUse::capture;
    std::size_t length = 0;
    unsigned nesting = 0, angles = 0;
    for (;; ++length) {
        const auto& token = peek(length);
        const auto& op = token.text;
        if (token.kind == TokenKind::end || (!nesting && op == ";")) return false;
        if (use == PackUse::base && !nesting && op == "{") return false;
        if (opens(op)) {
            ++nesting;
            continue;
        }
        if (closes(op)) {
            if (capture && !nesting && op == "]") break;
            if (!nesting) return false;
            --nesting;
            continue;
        }
        if (nesting) continue;
        if (op == "<" && templateOpen(tokens, pos + length)) ++angles;
        if ((op == ">" || op == ">>") && (angles || use == PackUse::templateArgument)) {
            unsigned closed = op == ">" ? 1 : 2;
            if (angles < closed) return false;
            angles -= closed;
        }
        if (angles) continue;
        if (capture && op == ",") break;
        if (op == ",") return false;
        if (op == "..." && (!length || peek(length - 1).text != "sizeof")) {
            if (capture) fail(token, "unexpected trailing ellipsis in init-capture");
            break;
        }
    }
    Tokens pattern = Tokens(tokens).subspan(pos, length);
    auto count = packSize(pattern);
    if (!count) fail(peek(length), "expansion contains no parameter pack");
    pos += length + !capture;
    std::optional<Token> suffix;
    std::vector<std::string>* parameters = nullptr;
    if (use == PackUse::parameter && peek().kind == TokenKind::identifier) {
        suffix = identifier();
        auto [it, fresh] = pendingPacks.try_emplace(suffix->text);
        if (!fresh) fail(*suffix, "duplicate parameter pack");
        parameters = &it->second;
    }
    for (std::size_t i = 0; i < *count; ++i) {
        if (suffix) {
            suffix->text = "$arg" + std::to_string(unit.uniqueName++);
            parameters->push_back(suffix->text);
        }
        auto child = substitute(pattern, i, suffix ? &*suffix : nullptr);
        parse(child);
        if (!child.end()) fail(child.peek(), "unexpected suffix in pack expansion");
    }
    return true;
}

// A fold builds the ordinary expression tree in the specified direction.
// Consequently short-circuiting, overloaded operators and constexpr all
// share the same evaluation paths as their handwritten counterparts.
E Parser::fold() {
    std::size_t end = pos + 1, dots = 0;
    unsigned depth = 0, angles = 0;
    for (; end < tokens.size(); ++end) {
        const auto& item = tokens[end];
        const auto& op = item.text;
        // A lambda inside the operand may contain entire statements.
        if (item.kind == TokenKind::end || (!depth && op == ";")) return nullptr;
        if (opens(op))
            ++depth;
        else if (closes(op)) {
            if (!depth) break;
            --depth;
        } else if (!depth && op == "<" && templateOpen(tokens, end)) {
            ++angles;
        } else if (!depth && angles && (op == ">" || op == ">>")) {
            angles -= op == ">>" && angles > 1 ? 2 : 1;
        } else if (!depth && !angles && op == "..." && tokens[end - 1].text != "sizeof") {
            if (dots) fail(item, "multiple fold operators");
            dots = end;
        }
    }
    if (!dots || end == tokens.size() || tokens[end].text != ")") return nullptr;
    const auto start = pos + 1;
    bool before = start != dots, after = dots + 1 != end;
    if ((!before && !after) || (before && start + 1 == dots) || (after && dots + 2 == end))
        fail(tokens[dots], "missing fold operand");
    auto op = tokens[before ? dots - 1 : dots + 1];
    if (before && after && op.text != tokens[dots + 1].text) fail(op, "mismatched fold operators");
    static constexpr std::string_view supported[] = {
        "+",  "-",  "*",  "/",  "%",  "^",  "&",   "|",   "=",  "<",  ">",  "<<", ">>", "+=", "-=",
        "*=", "/=", "%=", "^=", "&=", "|=", "<<=", ">>=", "==", "!=", "<=", ">=", "&&", "||", ",",
        ".*", "->*"};
    if (std::ranges::find(supported, op.text) == std::end(supported)) fail(op, "invalid fold operator");
    auto lhs = before ? Tokens(tokens).subspan(start, dots - 1 - start) : Tokens{};
    auto rhs = after ? Tokens(tokens).subspan(dots + 2, end - dots - 2) : Tokens{};
    auto left = packSize(lhs), right = packSize(rhs);
    if (left.has_value() == right.has_value()) fail(op, "a fold requires exactly one pack operand");
    pos = end + 1;
    auto operand = [&](Tokens sequence, std::size_t i) {
        auto child = substitute(sequence, i);
        auto expr = child.prefix();
        if (!child.end()) fail(child.peek(), "parenthesize the compound fold operand");
        return expr;
    };
    auto seed = right ? lhs : rhs;
    E result = seed.empty() ? nullptr : operand(seed, 0);
    const auto count = right ? *right : *left;
    for (std::size_t i = 0; i < count; ++i) {
        auto next = right ? operand(rhs, i) : operand(lhs, count - i - 1);
        if (!result)
            result = next;
        else
            result = right ? operatorExpression(Form::binary, op, {result, next}, start)
                           : operatorExpression(Form::binary, op, {next, result}, start);
    }
    if (!result) {
        if (op.text == ",") return unit.make(Form::construct, op, {}, types.unit);
        if (op.text != "&&" && op.text != "||") fail(op, "empty unary fold has no identity");
        op.kind = TokenKind::identifier;
        op.text = op.text == "&&" ? "true" : "false";
        result = unit.make(Form::literal, op);
    }
    result->parenthesized = true;
    return result;
}
} // namespace advcc::cpp
