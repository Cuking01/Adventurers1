#include "advcc/source.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace advcc {
namespace {

// Preprocessing keeps two extra properties which the parser does not need.
// Whitespace distinguishes F(x) from F (x) in a definition. Suppression
// follows a token through rescanning, including across macro boundaries.
using Disabled = std::vector<std::size_t>;
using HideSet = std::shared_ptr<const Disabled>;
struct Lexeme : Token {
    bool spaced = false;
    HideSet hidden{};
};
using Tokens = std::vector<Lexeme>;
using Range = std::span<const Lexeme>;

void consume(std::size_t& remaining, std::size_t amount, const Location& where, const char* error) {
    if (amount > remaining) throw Error(where, error);
    remaining -= amount;
}

bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 128;
}
bool horizontal(char c) { return c == ' ' || c == '\t' || c == '\v' || c == '\f'; }

// Position always refers to the next physical byte. Only the *logical*
// cursor skips escaped newlines, so R"(...)" can still read the original text.
class Cursor {
  public:
    explicit Cursor(std::string_view bytes) : rest(bytes) {
        if (rest.starts_with("\xef\xbb\xbf")) rest.remove_prefix(3);
        splice();
    }
    char current() const { return rest.empty() ? '\0' : rest.front() == '\r' ? '\n' : rest.front(); }
    char next() const {
        Cursor look = *this;
        if (!look.rest.empty()) look.take();
        return look.current();
    }
    char take(bool logical = true) {
        char c = current();
        if (c == '\n') {
            ++line;
            column = 1;
            if (rest.starts_with("\r\n")) rest.remove_prefix(1);
        } else {
            ++column;
        }
        rest.remove_prefix(1);
        if (logical) splice();
        return c;
    }
    void splice() {
        while (rest.starts_with("\\\n") || rest.starts_with("\\\r")) {
            take(false);
            take(false);
        }
    }
    Location location(const std::string& file) const { return {file, line, column}; }
    std::string_view rest;

  private:
    unsigned line = 1, column = 1;
};

class Lexer {
  public:
    Lexer(const Source& source, std::size_t& fuel)
        : cur(source.text), file(source.name), remaining(fuel) {}

    Location location() const { return cur.location(file); }

    // An unspliced newline terminates a directive. A block comment counts
    // as a single space, including any newlines inside it.
    bool line(Tokens& out) {
        out.clear();
        if (cur.rest.empty()) return false;
        bool spaced = false;
        while (!cur.rest.empty()) {
            const char c = cur.current();
            if (c == '\n') {
                cur.take();
                break;
            }
            if (horizontal(c)) {
                cur.take();
                spaced = true;
            } else if (c == '/' && cur.next() == '/') {
                while (!cur.rest.empty() && cur.current() != '\n') cur.take();
            } else if (c == '/' && cur.next() == '*') {
                const auto where = location();
                cur.take();
                cur.take();
                while (cur.current() != '*' || cur.next() != '/') {
                    if (cur.rest.empty()) throw Error(where, "unterminated block comment");
                    cur.take();
                }
                cur.take();
                cur.take();
                spaced = true;
            } else {
                consume(remaining, 1, location(), "source token limit exceeded");
                out.push_back({scan(), spaced});
                spaced = false;
            }
        }
        return true;
    }

  private:
    Cursor cur;
    const std::string& file;
    std::size_t& remaining;

    void literal(Token& token, bool raw) {
        auto& text = token.text;
        char quote = cur.take(!raw);
        text += quote;
        token.kind = quote == '"' ? TokenKind::string : TokenKind::character;
        if (raw) {
            std::string end(")");
            while (cur.current() != '(') {
                unsigned char c = cur.current();
                if (c <= ' ' || c > '~' || c == '\\' || c == ')' || end.size() > 16)
                    throw Error(token.location, "invalid raw string delimiter");
                end += cur.take(false);
                text += end.back();
            }
            end += '"';
            text += cur.take(false);
            while (!cur.rest.starts_with(end)) {
                if (!cur.current()) throw Error(token.location, "unterminated raw string literal");
                text += cur.take(false);
            }
            for (std::size_t i = 0; i < end.size(); ++i) text += cur.take(false);
            cur.splice();
            return;
        }
        while (cur.current() != quote) {
            if (cur.current() == '\\') text += cur.take();
            if (!cur.current() || cur.current() == '\n') throw Error(token.location, "unterminated literal");
            text += cur.take();
        }
        text += cur.take();
    }

    Token scan() {
        Token token{TokenKind::symbol, {}, location()};
        auto& t = token.text;
        const char c = cur.current();
        if (letter(c)) {
            token.kind = TokenKind::identifier;
            do { t += cur.take(); } while (letter(cur.current()) || digit(cur.current()));
            if (cur.current() == '"' && (t == "R" || t == "u8R" || t == "uR" || t == "UR" || t == "LR"))
                literal(token, true);
            else if ((cur.current() == '"' || cur.current() == '\'') &&
                     (t == "u8" || t == "u" || t == "U" || t == "L"))
                literal(token, false);
        } else if (digit(c) || (c == '.' && digit(cur.next()))) {
            token.kind = TokenKind::number;
            t += cur.take();
            for (;;) {
                const char next = cur.current();
                if (digit(next) || letter(next) || next == '.' ||
                    ((next == '+' || next == '-') && std::string_view("EePp").contains(t.back()))) {
                    t += cur.take();
                } else if (next == '\'' && (digit(cur.next()) || letter(cur.next()))) {
                    t += cur.take();
                    t += cur.take();
                } else break;
            }
        } else if (c == '"' || c == '\'') {
            literal(token, false);
        } else {
            if (!std::string_view("{}[]()#;:?.~!+-*/%&|^=<>,").contains(c))
                throw Error(token.location, "invalid source character");
            t += cur.take();
            if (cur.current()) {
                const std::string pair = t + cur.current();
                constexpr std::string_view pairs[] = {
                    "##", "::", ".*", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=",
                    "&&", "||", "+=", "-=", "*=", "/=", "%=", "^=", "&=", "|="};
                if (std::ranges::find(pairs, pair) != std::end(pairs)) {
                    t += cur.take();
                    if (((t == "<<" || t == ">>") && cur.current() == '=') ||
                        (t == "->" && cur.current() == '*') || (t == "<=" && cur.current() == '>'))
                        t += cur.take();
                } else if (pair == ".." && cur.next() == '.') {
                    t += cur.take();
                    t += cur.take();
                }
            }
        }
        return token;
    }
};

// Conditional expressions use the VM's signed and unsigned 64-bit integers.
// The parser always traverses both arms, but evaluates faults only on the
// selected path. Even an unselected ternary arm can change signedness.
struct Integer {
    std::uint64_t bits;
    bool uns = false;
    std::int64_t signedValue() const { return std::bit_cast<std::int64_t>(bits); }
};

Integer number(const Token& token) {
    std::string text;
    for (char c : token.text) {
        if (c != '\'') text += c;
    }
    std::string_view digits = text;
    int base = 10;
    if (digits.starts_with("0x") || digits.starts_with("0X")) base = 16;
    else if (digits.starts_with("0b") || digits.starts_with("0B")) base = 2;
    else if (digits.starts_with('0')) base = 8;
    if (base == 16 || base == 2) digits.remove_prefix(2);
    std::uint64_t result = 0;
    auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), result, base);
    std::string_view suffix(end, digits.data() + digits.size());
    bool uns = false;
    if (suffix.starts_with('U') || suffix.starts_with('u')) {
        uns = true;
        suffix.remove_prefix(1);
    } else if (suffix.ends_with('U') || suffix.ends_with('u')) {
        uns = true;
        suffix.remove_suffix(1);
    }
    if (ec != std::errc{} || (!suffix.empty() && suffix != "l" && suffix != "L" &&
                              suffix != "ll" && suffix != "LL"))
        throw Error(token.location, "expected a 64-bit integer literal in #if");
    return {result, uns || result > std::uint64_t(std::numeric_limits<std::int64_t>::max())};
}

Integer character(const Token& token) {
    const std::string_view text(token.text);
    if (text.size() == 3 && text.front() == '\'') return {static_cast<unsigned char>(text[1])};
    if (text.starts_with("'\\")) {
        if (text.size() == 4) {
            auto i = std::string_view("'\"?\\abfnrtv").find(text[2]);
            if (i != std::string_view::npos)
                return {static_cast<unsigned char>("'\"?\\\a\b\f\n\r\t\v"[i])};
        }
        const bool hex = text[2] == 'x';
        std::uint64_t v = 0;
        auto [end, ec] = std::from_chars(text.data() + (hex ? 3 : 2), text.data() + text.size() - 1, v, hex ? 16 : 8);
        if (ec == std::errc{} && end == text.data() + text.size() - 1) return {v};
    }
    throw Error(token.location, "unsupported character literal in #if");
}

int precedence(std::string_view op) {
    if (op == "?") return 1;
    if (op == "||") return 2;
    if (op == "&&") return 3;
    if (op == "|") return 4;
    if (op == "^") return 5;
    if (op == "&") return 6;
    if (op == "==" || op == "!=") return 7;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") return 8;
    if (op == "<<" || op == ">>") return 9;
    if (op == "+" || op == "-") return 10;
    if (op == "*" || op == "/" || op == "%") return 11;
    return 0;
}

Integer apply(const Token& op, Integer x, Integer y, bool evaluate) {
    const auto& t = op.text;
    const auto a = x.bits, b = y.bits;
    const bool uns = x.uns || y.uns;
    if (t == "+") return {a + b, uns};
    if (t == "-") return {a - b, uns};
    if (t == "*") return {a * b, uns};
    if (t == "/" || t == "%") {
        if (!evaluate) return {0, uns};
        if (!b) throw Error(op.location, "division by zero in #if");
        if (uns) return {t == "/" ? a / b : a % b, true};
        if (a == (std::uint64_t(1) << 63) && b == ~std::uint64_t(0)) return {t == "/" ? a : 0};
        auto p = x.signedValue(), q = y.signedValue();
        return {static_cast<std::uint64_t>(t == "/" ? p / q : p % q)};
    }
    if (t == "<<") return {a << (b & 63), x.uns};
    if (t == ">>") {
        if (x.uns) return {a >> (b & 63), true};
        return {static_cast<std::uint64_t>(x.signedValue() >> (b & 63))};
    }
    if (t == "&") return {a & b, uns};
    if (t == "^") return {a ^ b, uns};
    if (t == "|") return {a | b, uns};
    if (t == "&&") return {a && b};
    if (t == "||") return {a || b};
    if (t == "==") return {a == b};
    if (t == "!=") return {a != b};
    bool less = uns ? a < b : x.signedValue() < y.signedValue();
    if (t == "<") return {less};
    if (t == ">=") return {!less};
    if (t == "<=") return {less || a == b};
    if (t == ">") return {!less && a != b};
    throw Error(op.location, "unexpected operator in #if");
}

class Condition {
  public:
    Condition(Range line, const Location& where, std::size_t limit)
        : tokens(line), directive(where), depthLimit(limit) {}

    bool value() {
        bool result = expression(1, true, 0).bits != 0;
        if (!tokens.empty()) throw Error(tokens.front().location, "unexpected token in #if");
        return result;
    }

  private:
    Range tokens;
    const Location& directive;
    std::size_t depthLimit;

    const Lexeme& pop() {
        if (tokens.empty()) throw Error(directive, "incomplete #if expression");
        const Lexeme& token = tokens.front();
        tokens = tokens.subspan(1);
        return token;
    }

    Integer expression(int minimum, bool evaluate, std::size_t depth) {
        if (depth > depthLimit) throw Error(directive, "#if nesting limit exceeded");
        const auto& token = pop();
        Integer left{};
        if (token.text == "(") {
            left = expression(1, evaluate, depth + 1);
            if (pop().text != ")") throw Error(token.location, "expected ')' in #if");
        } else if (token.text == "!" || token.text == "~" || token.text == "+" || token.text == "-") {
            left = expression(12, evaluate, depth + 1);
            if (token.text == "!") left = {!left.bits};
            if (token.text == "~") left.bits = ~left.bits;
            if (token.text == "-") left.bits = 0 - left.bits;
        } else if (token.kind == TokenKind::number) left = number(token);
        else if (token.kind == TokenKind::character) left = character(token);
        else if (token.kind == TokenKind::identifier) left = {token.text == "true"};
        else throw Error(token.location, "expected expression in #if");

        while (!tokens.empty()) {
            const int prec = precedence(tokens.front().text);
            if (prec < minimum) break;
            const auto& op = pop();
            if (op.text == "?") {
                auto yes = expression(1, evaluate && left.bits, depth + 1);
                if (pop().text != ":") throw Error(op.location, "expected ':' in #if");
                auto no = expression(1, evaluate && !left.bits, depth + 1);
                left = {left.bits ? yes.bits : no.bits, yes.uns || no.uns};
            } else {
                bool skip = (op.text == "&&" && !left.bits) || (op.text == "||" && left.bits);
                auto right = expression(prec + 1, evaluate && !skip, depth + 1);
                left = apply(op, left, right, evaluate);
            }
        }
        return left;
    }
};

struct Macro {
    std::size_t id{};
    bool function = false;
    bool variadic = false;
    std::unordered_map<std::string, std::size_t> parameters;
    Tokens body;
};

struct Argument {
    Tokens raw;
    std::optional<Tokens> expanded;
};

bool hidden(const HideSet& set, std::size_t id) {
    return set && std::ranges::find(*set, id) != set->end();
}

HideSet intersect(const HideSet& a, const HideSet& b) {
    if (!a || !b || a == b) return a == b ? a : nullptr;
    auto result = std::make_shared<Disabled>();
    for (auto id : *a)
        if (hidden(b, id)) result->push_back(id);
    return result;
}

void escape(std::string& buffer, std::string_view value) {
    for (char c : value) {
        if (c == '\n') buffer += "\\n";
        else {
            if (c == '"' || c == '\\') buffer += '\\';
            buffer += c;
        }
    }
}

bool builtin(std::string_view name) {
    return name == "__ADVCC__" || name == "__FILE__" || name == "__LINE__";
}

Lexeme predefined(Lexeme token) {
    if (token.text == "__FILE__") {
        token.kind = TokenKind::string;
        token.text = "\"";
        escape(token.text, token.location.file);
        token.text += '"';
    } else {
        token.kind = TokenKind::number;
        token.text = token.text == "__LINE__" ? std::to_string(token.location.line) : "1";
    }
    return token;
}

class Preprocessor {
  public:
    Preprocessor(Include include, SourceLimits limits)
        : include(std::move(include)), limits(limits), remaining(limits),
          expansionTokens(limits.maxTokens), expansionBytes(limits.maxBytes) {}

    std::vector<Token> process(const Source& source) {
        auto end = file(source, 0);
        result.push_back({TokenKind::end, "", std::move(end)});
        return std::move(result);
    }

  private:
    Include include;
    SourceLimits limits, remaining;
    std::size_t expansionTokens, expansionBytes;
    std::size_t nextId = 1;
    std::unordered_map<std::string, Macro> macros;
    std::unordered_set<std::string> once;
    std::vector<Token> result;
    using Queue = std::deque<Lexeme>;

    // Charge intermediate tokens too. Expanding a macro to empty output
    // can otherwise require unbounded work.
    void charge(const Location& where, std::size_t bytes) {
        consume(expansionTokens, 1, where, "macro expansion token limit exceeded");
        consume(expansionBytes, bytes, where, "macro expansion byte limit exceeded");
    }

    void define(Range args, const Location& where) {
        if (args.empty() || args.front().kind != TokenKind::identifier)
            throw Error(where, "expected macro name");
        const std::string& name = args.front().text;
        if (builtin(name) || name == "defined") throw Error(where, "reserved macro name");
        args = args.subspan(1);
        Macro m;
        m.id = nextId++;
        if (!args.empty() && args.front().text == "(" && !args.front().spaced) {
            m.function = true;
            args = args.subspan(1);
            if (!args.empty() && args.front().text != ")") {
                for (;;) {
                    if (args.empty()) throw Error(where, "unterminated macro parameter list");
                    const auto& token = args.front();
                    m.variadic = token.text == "...";
                    if (!m.variadic && token.kind != TokenKind::identifier)
                        throw Error(token.location, "expected macro parameter");
                    if (!m.parameters.emplace(m.variadic ? "__VA_ARGS__" : token.text, m.parameters.size()).second)
                        throw Error(token.location, "duplicate macro parameter");
                    args = args.subspan(1);
                    if (m.variadic || args.empty() || args.front().text != ",") break;
                    args = args.subspan(1);
                }
            }
            if (args.empty() || args.front().text != ")") throw Error(where, "expected ')' after macro parameters");
            args = args.subspan(1);
        }
        for (std::size_t i = 0; i < args.size(); ++i) {
            if (args[i].text == "##" && (!i || i + 1 == args.size() || args[i - 1].text == "##"))
                throw Error(args[i].location, "missing token for '##'");
            if (m.function && args[i].text == "#" &&
                (i + 1 == args.size() || !m.parameters.contains(args[i + 1].text)))
                throw Error(args[i].location, "expected macro parameter after '#'");
            if (args[i].text == "__VA_OPT__" || (args[i].text == "__VA_ARGS__" && !m.variadic))
                throw Error(args[i].location, "invalid or unsupported variadic macro construct");
        }
        m.body.assign(args.begin(), args.end());
        auto [it, inserted] = macros.try_emplace(name, std::move(m));
        if (!inserted) {
            const auto& prev = it->second;
            if (m.function != prev.function || m.variadic != prev.variadic || m.parameters != prev.parameters ||
                !std::ranges::equal(m.body, prev.body, {}, &Token::text, &Token::text))
                throw Error(where, "different redefinition of macro '" + name + "'");
        }
    }

    std::vector<Argument> arguments(Queue& queue, const Macro& macro, const Location& where, HideSet& mask) {
        queue.pop_front(); // opening parenthesis
        std::vector<Argument> args(1);
        const auto count = macro.parameters.size();
        unsigned nesting = 0;
        while (!queue.empty()) {
            auto t = std::move(queue.front());
            queue.pop_front();
            if (!nesting && t.text == ")") {
                // Only macro names disabled at both ends stay disabled.
                mask = intersect(mask, t.hidden);
                if (!count && args.size() == 1 && args.front().raw.empty()) args.clear();
                if (macro.variadic && args.size() + 1 == count) args.emplace_back();
                if (args.size() != count) throw Error(where, "wrong number of macro arguments");
                return args;
            }
            if (!nesting && t.text == "," && !(macro.variadic && args.size() == count)) {
                if (args.size() >= count) throw Error(where, "too many macro arguments");
                args.emplace_back();
            } else {
                if (t.text == "(") ++nesting;
                if (t.text == ")") --nesting;
                args.back().raw.push_back(std::move(t));
            }
        }
        throw Error(where, "unterminated macro invocation");
    }

    Lexeme stringify(const Location& loc, const Tokens& raw) {
        std::string text = "\"";
        for (const auto& token : raw) {
            if (text.size() > 1 && token.spaced) text += ' ';
            escape(text, token.text);
        }
        text += '"';
        charge(loc, text.size());
        return {{TokenKind::string, std::move(text), loc}};
    }

    Lexeme paste(const Location& loc, const Lexeme& left, const Lexeme& right) {
        if (left.text.empty()) return right;
        if (right.text.empty()) return left;
        charge(loc, left.text.size() + right.text.size());
        Source combined{loc.file, left.text + right.text};
        std::size_t fuel = 2;
        Tokens scanned;
        try {
            Lexer(combined, fuel).line(scanned);
        } catch (const Error&) {
            throw Error(loc, "invalid token paste");
        }
        if (scanned.size() != 1 || scanned[0].text != combined.text) throw Error(loc, "invalid token paste");
        Lexeme t = std::move(scanned[0]);
        t.location = loc;
        t.spaced = left.spaced;
        t.hidden = intersect(left.hidden, right.hidden);
        return t;
    }

    void substitute(Queue& queue, const Macro& macro, const Lexeme& invocation, std::size_t depth) {
        const auto& loc = invocation.location;
        HideSet previous = invocation.hidden;
        std::vector<Argument> args;
        if (macro.function) args = arguments(queue, macro, loc, previous);
        auto mask = std::make_shared<Disabled>();
        if (previous) *mask = *previous;
        mask->push_back(macro.id);
        if (mask->size() > limits.maxExpansionDepth) throw Error(loc, "macro expansion depth exceeded");

        Tokens replacement;
        bool join = false;
        for (std::size_t i = 0; i < macro.body.size(); ++i) {
            const auto& t = macro.body[i];
            const auto first = replacement.size();
            if (t.text == "##") {
                join = true;
                continue;
            }
            if (macro.function && t.text == "#") {
                auto param = macro.parameters.at(macro.body[++i].text);
                replacement.push_back(stringify(loc, args[param].raw));
            } else if (auto it = macro.parameters.find(t.text); it != macro.parameters.end()) {
                auto& arg = args[it->second];
                bool pasteArg = join || (i + 1 < macro.body.size() && macro.body[i + 1].text == "##");
                if (!pasteArg && !arg.expanded) {
                    // Prescanning needs a copy: another occurrence of this
                    // parameter may use its original spelling for # or ##.
                    for (const auto& value : arg.raw) charge(loc, value.text.size());
                    arg.expanded = expand(arg.raw, depth + 1);
                }
                const Tokens& values = pasteArg ? arg.raw : *arg.expanded;
                for (const auto& value : values) {
                    charge(loc, value.text.size());
                    replacement.push_back(value);
                }
                if (pasteArg && values.empty()) replacement.push_back({{TokenKind::end, "", loc}});
            } else {
                charge(loc, t.text.size());
                replacement.push_back({{t.kind, t.text, loc}});
            }
            if (first < replacement.size()) replacement[first].spaced = t.spaced;
            if (join) {
                // One boundary token on each side is pasted, even if a
                // parameter expands to multiple tokens. Empty arguments are
                // placemarkers until every paste has been processed.
                replacement[first - 1] = paste(loc, replacement[first - 1], replacement[first]);
                replacement.erase(replacement.begin() + first);
                join = false;
            }
        }
        bool initialSpace = invocation.spaced;
        for (auto& token : replacement) {
            if (token.kind == TokenKind::end) continue;
            token.spaced |= initialSpace;
            initialSpace = false;
            if (token.hidden && token.hidden != previous) {
                auto merged = std::make_shared<Disabled>(*mask);
                for (auto id : *token.hidden)
                    if (!hidden(mask, id)) merged->push_back(id);
                if (merged->size() > limits.maxExpansionDepth) throw Error(loc, "macro expansion depth exceeded");
                token.hidden = std::move(merged);
            } else token.hidden = mask;
        }
        // Rescan together with unconsumed input, so an object-like macro
        // expanding to a function-like name can use the following '('.
        for (auto& t : std::views::reverse(replacement))
            if (t.kind != TokenKind::end) queue.push_front(std::move(t));
    }

    Tokens expand(Tokens tokens, std::size_t depth = 0) {
        if (tokens.empty()) return {};
        if (depth > limits.maxExpansionDepth) throw Error(tokens.front().location, "macro expansion depth exceeded");
        Queue queue(std::make_move_iterator(tokens.begin()), std::make_move_iterator(tokens.end()));
        tokens.clear();
        while (!queue.empty()) {
            auto t = std::move(queue.front());
            queue.pop_front();
            if (t.kind == TokenKind::identifier) {
                if (builtin(t.text)) {
                    t = predefined(std::move(t));
                    charge(t.location, t.text.size());
                } else if (auto it = macros.find(t.text); it != macros.end()) {
                    const auto& macro = it->second;
                    if (!hidden(t.hidden, macro.id) &&
                        (!macro.function || (!queue.empty() && queue.front().text == "("))) {
                        substitute(queue, macro, t, depth);
                        continue;
                    }
                }
            }
            tokens.push_back(std::move(t));
        }
        return tokens;
    }

    bool defined(const std::string& name) const { return macros.contains(name) || builtin(name); }

    bool condition(Range args, const Location& where) {
        Tokens input;
        while (!args.empty()) {
            auto token = args.front();
            args = args.subspan(1);
            if (token.text == "defined") {
                bool paren = !args.empty() && args.front().text == "(";
                if (paren) args = args.subspan(1);
                if (args.empty() || args.front().kind != TokenKind::identifier)
                    throw Error(token.location, "expected macro name after defined");
                token.kind = TokenKind::number;
                token.text = defined(args.front().text) ? "1" : "0";
                args = args.subspan(1);
                if (paren) {
                    if (args.empty() || args.front().text != ")")
                        throw Error(token.location, "expected ')' after defined");
                    args = args.subspan(1);
                }
            }
            input.push_back(std::move(token));
        }
        auto tokens = expand(std::move(input));
        for (auto& token : tokens) {
            if (token.kind != TokenKind::identifier) continue;
            static const std::unordered_map<std::string, std::string> alternatives{
                {"and", "&&"}, {"or", "||"}, {"not", "!"}, {"not_eq", "!="},
                {"bitand", "&"}, {"bitor", "|"}, {"xor", "^"}, {"compl", "~"}};
            if (auto it = alternatives.find(token.text); it != alternatives.end()) {
                token.kind = TokenKind::symbol;
                token.text = it->second;
            }
        }
        return Condition(tokens, where, limits.maxExpansionDepth).value();
    }

    void header(Range args, const Location& where, std::size_t depth) {
        Tokens expanded;
        if (!args.empty() && args.front().text != "<" && args.front().kind != TokenKind::string) {
            expanded = expand(Tokens(args.begin(), args.end()));
            args = expanded;
        }
        std::string name;
        bool angled = false;
        if (args.size() == 1 && args.front().kind == TokenKind::string && args.front().text.starts_with('"')) {
            name = args.front().text.substr(1, args.front().text.size() - 2);
        } else if (args.size() > 2 && args.front().text == "<" && args.back().text == ">") {
            angled = true;
            for (const auto& part : args.subspan(1, args.size() - 2)) {
                if (part.text == ">") throw Error(part.location, "unexpected token after header name");
                if (part.spaced) name += ' ';
                name += part.text;
            }
        }
        if (name.empty()) throw Error(where, "expected a header name in quotes or angle brackets");
        auto resolved = include ? include(name, where.file, angled) : std::nullopt;
        if (!resolved) throw Error(where, "cannot resolve header '" + name + "'");
        if (once.contains(resolved->name)) return;
        if (depth >= limits.maxIncludeDepth) throw Error(where, "include depth limit exceeded");
        file(*resolved, depth + 1);
    }

    struct Branch {
        Location opening;
        bool parent;
        bool active;
        bool taken;
        bool sawElse = false;
    };

    static const std::string& macroName(Range args, const Location& where) {
        if (args.size() != 1 || args.front().kind != TokenKind::identifier)
            throw Error(where, "expected a single macro name");
        return args.front().text;
    }

    void directive(Range line, std::size_t depth, std::vector<Branch>& branches) {
        if (line.size() == 1) return;
        const auto& word = line[1].text;
        const auto& where = line[1].location;
        const auto args = line.subspan(2);
        const bool active = branches.empty() || branches.back().active;
        if (word == "if" || word == "ifdef" || word == "ifndef") {
            bool enter = active && (word == "if" ? condition(args, where)
                                                 : defined(macroName(args, where)) == (word == "ifdef"));
            branches.push_back({where, active, enter, enter});
        } else if (word == "elif" || word == "else" || word == "endif") {
            if (branches.empty()) throw Error(where, "unmatched #" + word);
            if (word != "elif" && !args.empty()) throw Error(where, "unexpected tokens after #" + word);
            if (word == "endif") {
                branches.pop_back();
                return;
            }
            auto& b = branches.back();
            if (b.sawElse) throw Error(where, "#" + word + " after #else");
            b.sawElse = word == "else";
            b.active = b.parent && !b.taken && (b.sawElse || condition(args, where));
            b.taken |= b.active;
        } else if (!active) return;
        else if (word == "define") define(args, where);
        else if (word == "undef") {
            const auto& name = macroName(args, where);
            if (builtin(name) || name == "defined") throw Error(where, "cannot undefine built-in macro");
            macros.erase(name);
        } else if (word == "include") header(args, where, depth);
        else if (word == "pragma" && args.size() == 1 && args.front().text == "once")
            once.insert(where.file);
        else if (word == "error") {
            std::string message = "#error";
            for (const auto& token : args) message += " " + token.text;
            throw Error(where, message);
        } else throw Error(where, "unsupported preprocessor directive #" + word);
    }

    void append(Tokens pending) {
        if (pending.empty()) return;
        for (auto& token : expand(std::move(pending)))
            result.push_back(std::move(token));
    }

    Location file(const Source& input, std::size_t depth) {
        consume(remaining.maxBytes, input.text.size(), {input.name}, "source byte limit exceeded");
        Lexer lexer(input, remaining.maxTokens);
        std::vector<Branch> branches;
        Tokens pending, line;
        while (lexer.line(line)) {
            if (line.empty()) continue;
            if (line.front().text == "#") {
                append(std::move(pending));
                pending.clear();
                directive(line, depth, branches);
            } else if (branches.empty() || branches.back().active) {
                if (!pending.empty()) line.front().spaced = true;
                pending.insert(pending.end(), std::make_move_iterator(line.begin()), std::make_move_iterator(line.end()));
            }
        }
        append(std::move(pending));
        if (!branches.empty()) throw Error(branches.back().opening, "missing #endif");
        return lexer.location();
    }
};
} // namespace

std::vector<Token> preprocess(Source source, Include include, SourceLimits limits) {
    return Preprocessor(std::move(include), limits).process(source);
}

} // namespace advcc
