#include "advcc/source.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdint>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace advcc {
namespace {

// Preprocessing keeps a few properties which the parser does not need.
// Whitespace distinguishes F(x) from F (x) in a definition. Suppression
// follows a token through rescanning, including across macro boundaries.
using Disabled = std::vector<std::size_t>;
using HideSet = std::shared_ptr<const Disabled>;
struct Lexeme : Token {
    bool spaced = false;
    bool angleHeader = false;
    HideSet hidden{};

    // Keep the source spelling for stringification and concatenation. A
    // digraph only needs its primary spelling for syntax and final output.
    std::string_view symbol() const {
        if (kind != TokenKind::symbol) return {};
        if (text.size() == 2) {
            if (text == "<:") return "[";
            if (text == ":>") return "]";
            if (text == "<%") return "{";
            if (text == "%>") return "}";
            if (text == "%:") return "#";
        } else if (text == "%:%:") return "##";
        return text;
    }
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

// These are individual preprocessing tokens. They may disappear in an
// inactive group, an unused argument or the operand of #.
bool preprocessingOnly(char c) { return c == '@' || c == '$' || c == '`' || c == '\\'; }

// Count physical lines (rebased by #line). Only the logical cursor skips
// escaped newlines, so R"(...)" can still read the original text.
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
        // C++23 also permits non-newline whitespace after the backslash.
        // Inspect first: an ordinary escape must retain its original spelling.
        while (rest.starts_with('\\')) {
            std::size_t i = 1;
            while (i < rest.size() && horizontal(rest[i])) ++i;
            if (i == rest.size() || (rest[i] != '\n' && rest[i] != '\r')) break;
            rest.remove_prefix(i);
            take(false);
        }
    }
    void remap(unsigned next) { line = next; }
    Location location(const std::string& file) const { return {file, line, column}; }
    std::string_view rest;

  private:
    unsigned line = 1, column = 1;
};

class Lexer {
  public:
    Lexer(const Source& source, std::size_t& fuel)
        : sourceName(source.name), cur(source.text), file(source.name), remaining(fuel) {}

    // Include resolution and #pragma once always use the real source identity.
    const std::string& sourceName;
    Location location() const { return cur.location(file); }
    void remap(unsigned next, std::optional<std::string> name) {
        cur.remap(next);
        if (name) file = std::move(*name);
    }

    // An unspliced newline terminates a directive. A block comment counts
    // as a single space, including any newlines inside it.
    bool appendLine(Tokens& out) {
        const auto start = out.size();
        cur.splice();
        if (cur.rest.empty()) return false;
        bool spaced = false;
        while (!cur.rest.empty()) {
            const char c = cur.current();
            if (c == '\n') {
                // The preceding directive may remap the next physical line
                // before we splice any continuations at the start of it.
                cur.take(false);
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
                if (!remaining) throw Error(location(), "source token limit exceeded");
                --remaining;
                if (c == '<' && headerPosition(Range(out).subspan(start)))
                    out.push_back({header(), spaced, true});
                else
                    out.push_back({scan(), spaced});
                spaced = false;
            }
        }
        return true;
    }

  private:
    Cursor cur;
    std::string file;
    std::size_t& remaining;

    // A literal header is one token. Its spelling can contain repeated
    // spaces, punctuation and even unmatched parentheses. Only a computed
    // header (from a macro) is reconstructed from ordinary tokens later.
    static bool headerPosition(Range line) {
        if (line.size() < 2 || line.front().symbol() != "#") return false;
        if (line.size() == 2) return line[1].text == "include";
        return (line[1].text == "if" || line[1].text == "elif") && line.back().text == "(" &&
               line[line.size() - 2].text == "__has_include";
    }

    Token header() {
        Token token{TokenKind::symbol, {}, location()};
        // Keep continuations until we know whether this is a literal
        // header or a macro argument that needs physical token locations.
        auto start = cur.rest;
        while (cur.current() && cur.current() != '\n' && cur.current() != '>') cur.take();
        auto length = start.size() - cur.rest.size();
        if (cur.current() == '>') {
            ++length;
            cur.take();
        }
        token.text = start.substr(0, length);
        return token;
    }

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
            if (!std::string_view("{}[]()#;:?.~!+-*/%&|^=<>,").contains(c) && !preprocessingOnly(c))
                throw Error(token.location, "invalid source character");
            t += cur.take();
            if (cur.current()) {
                const std::string pair = t + cur.current();
                constexpr std::string_view pairs[] = {
                    "##", "::", ".*", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=",
                    "&&", "||", "+=", "-=", "*=", "/=", "%=", "^=", "&=", "|=",
                    "<:", ":>", "<%", "%>", "%:"};
                // In T<::Name>, '<' must remain separate from the scope
                // operator. <::> and <::: instead start with a '[' digraph.
                if (pair == "<:" && cur.next() == ':') {
                    auto after = cur;
                    after.take();
                    after.take();
                    if (after.current() != ':' && after.current() != '>') return token;
                }
                if (std::ranges::find(pairs, pair) != std::end(pairs)) {
                    t += cur.take();
                    if (t == "%:" && cur.current() == '%' && cur.next() == ':') {
                        t += cur.take();
                        t += cur.take();
                    } else if (((t == "<<" || t == ">>") && cur.current() == '=') ||
                               (t == "->" && cur.current() == '*') || (t == "<=" && cur.current() == '>')) {
                        t += cur.take();
                    }
                } else if (pair == ".." && cur.next() == '.') {
                    t += cur.take();
                    t += cur.take();
                }
            }
        }
        // A literal and its attached user-defined suffix are one pp-token.
        // An identifier produced later by macro expansion stays separate.
        if ((token.kind == TokenKind::string || token.kind == TokenKind::character) && cur.current() == '_')
            do { t += cur.take(); } while (letter(cur.current()) || digit(cur.current()));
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
    std::string text = token.text;
    const bool hex = text.starts_with("0x") || text.starts_with("0X");
    auto digitInLiteral = [&](char c) {
        return digit(c) || (hex && std::string_view("abcdefABCDEF").contains(c));
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\'') continue;
        if (!i || i + 1 == text.size() || !digitInLiteral(text[i - 1]) || !digitInLiteral(text[i + 1]))
            throw Error(token.location, "invalid digit separator in #if");
    }
    std::erase(text, '\'');
    std::string_view digits = text;
    int base = 10;
    if (hex) base = 16;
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
        } else if (!literalSuffix(token).empty())
            throw Error(token.location, "user-defined literal in #if");
        else if (token.kind == TokenKind::number) left = number(token);
        else if (token.kind == TokenKind::character) left = {decodeLiteral(token).front()};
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
    std::vector<std::size_t> optionalEnds;
};

struct Argument {
    Tokens raw;
    std::optional<Tokens> expanded;
};

struct Expansion {
    std::size_t depth = 0;
    const std::string* conditionSource = nullptr; // only #if and #elif permit __has_include
    Expansion nested() const { return {depth + 1, conditionSource}; }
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

std::string_view alternativeOperator(std::string_view name) {
    static const std::unordered_map<std::string_view, std::string_view> words{
        {"and", "&&"},    {"or", "||"},    {"not", "!"},    {"not_eq", "!="},
        {"bitand", "&"},  {"bitor", "|"},  {"xor", "^"},    {"compl", "~"},
        {"and_eq", "&="}, {"or_eq", "|="}, {"xor_eq", "^="}};
    auto it = words.find(name);
    return it == words.end() ? std::string_view{} : it->second;
}

bool macroIdentifier(const Token& token) {
    return token.kind == TokenKind::identifier && alternativeOperator(token.text).empty();
}

bool builtin(std::string_view name) {
    return name == "__ADVCC__" || name == "__FILE__" || name == "__LINE__" || name == "__has_include" ||
           name == "__cpp_range_based_for" || name == "__cpp_fold_expressions";
}

bool variadicName(std::string_view name) {
    return name == "__VA_ARGS__" || name == "__VA_OPT__";
}

Lexeme predefined(Lexeme token) {
    if (token.text == "__FILE__") {
        token.kind = TokenKind::string;
        token.text = "\"";
        escape(token.text, token.location.file);
        token.text += '"';
    } else {
        token.kind = TokenKind::number;
        if (token.text == "__LINE__")
            token.text = std::to_string(token.location.line);
        else if (token.text == "__cpp_range_based_for")
            token.text = "202211L";
        else if (token.text == "__cpp_fold_expressions")
            token.text = "201603L";
        else
            token.text = "1";
    }
    return token;
}

// #line receives a string literal (with escapes), whereas a quoted #include
// receives a header name. Only the former changes the diagnostic spelling.
std::string lineFilename(const Token& token) {
    if (token.kind != TokenKind::string || !token.text.starts_with('"') || !literalSuffix(token).empty())
        throw Error(token.location, "expected an ordinary string literal after #line number");
    auto text = std::string_view(token.text).substr(1, token.text.size() - 2);
    std::string name;
    while (!text.empty()) {
        auto next = text.front();
        text.remove_prefix(1);
        if (next != '\\') {
            name += next;
            continue;
        }
        constexpr std::string_view simple = "'\"?\\abfnrtv";
        auto i = simple.find(text.front());
        if (i != simple.npos) {
            name += "'\"?\\\a\b\f\n\r\t\v"[i];
            text.remove_prefix(1);
            continue;
        }
        const bool hex = text.front() == 'x';
        if (hex) text.remove_prefix(1);
        auto digits = hex ? text : text.substr(0, 3);
        unsigned byte = 0;
        auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), byte, hex ? 16 : 8);
        if (ec != std::errc{} || byte == 0 || byte > 255)
            throw Error(token.location, "invalid escape in #line filename");
        name += static_cast<char>(byte);
        text.remove_prefix(end - digits.data());
    }
    return name;
}

class Preprocessor {
  public:
    Preprocessor(Include include, SourceLimits limits)
        : include(std::move(include)), limits(limits), remaining(limits),
          expansionTokens(limits.maxTokens), expansionBytes(limits.maxBytes) {}

    std::vector<Token> process(const Source& source, std::string preamble) {
        if (!preamble.empty()) file({"<command line>", std::move(preamble)}, 0);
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

    // Read the original tokens in place. Replacements go in front in
    // reverse order and are rescanned together with the unconsumed suffix.
    struct Queue {
        std::span<Lexeme> input;
        Tokens replacements;

        bool empty() const { return replacements.empty() && input.empty(); }
        Lexeme& front() { return replacements.empty() ? input.front() : replacements.back(); }
        void pop_front() {
            if (replacements.empty()) input = input.subspan(1);
            else replacements.pop_back();
        }
        void push_front(Lexeme&& token) { replacements.push_back(std::move(token)); }
    };

    // Charge intermediate tokens too. Expanding a macro to empty output
    // can otherwise require unbounded work.
    void charge(const Location& where, std::size_t bytes) {
        consume(expansionTokens, 1, where, "macro expansion token limit exceeded");
        consume(expansionBytes, bytes, where, "macro expansion byte limit exceeded");
    }

    // A VA_OPT body is itself a replacement list. Validate its # and ##
    // boundaries even if the variadic arguments will always be empty.
    static void validateBody(Macro& m, Range body, bool optional = false) {
        for (std::size_t i = 0; i < body.size(); ++i) {
            const auto& t = body[i];
            if (t.symbol() == "##" && (!i || i + 1 == body.size() || body[i - 1].symbol() == "##"))
                throw Error(t.location, "missing token for '##'");
            if (m.function && t.symbol() == "#" &&
                (i + 1 == body.size() || (!m.parameters.contains(body[i + 1].text) &&
                                          body[i + 1].text != "__VA_OPT__")))
                throw Error(t.location, "expected macro parameter after '#'");
            if (variadicName(t.text) && !m.variadic)
                throw Error(t.location, "expected a variadic macro");
            if (t.text != "__VA_OPT__") continue;
            if (optional) throw Error(t.location, "nested __VA_OPT__ is not permitted");
            if (i + 1 == body.size() || body[i + 1].text != "(")
                throw Error(t.location, "expected '(' after __VA_OPT__");
            auto start = i + 2;
            unsigned nesting = 1;
            for (i = start; i < body.size(); ++i) {
                if (body[i].text == "(") ++nesting;
                if (body[i].text == ")" && !--nesting) break;
            }
            if (i == body.size()) throw Error(t.location, "unterminated __VA_OPT__");
            validateBody(m, body.subspan(start, i - start), true);
            m.optionalEnds.push_back(i);
        }
    }

    void define(Range args, const Location& where) {
        if (args.empty() || !macroIdentifier(args.front()))
            throw Error(where, "expected macro name");
        const std::string& name = args.front().text;
        if (builtin(name) || name == "defined" || variadicName(name)) throw Error(where, "reserved macro name");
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
                    if (!m.variadic && (!macroIdentifier(token) || variadicName(token.text)))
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
        validateBody(m, args);
        m.body.assign(args.begin(), args.end());
        // Leading definition whitespace is outside the replacement list.
        if (!m.body.empty()) m.body.front().spaced = false;
        auto [it, inserted] = macros.try_emplace(name, std::move(m));
        if (!inserted) {
            const auto& prev = it->second;
            if (m.function != prev.function || m.variadic != prev.variadic || m.parameters != prev.parameters ||
                !std::ranges::equal(m.body, prev.body, [](const Lexeme& a, const Lexeme& b) {
                    return a.text == b.text && a.spaced == b.spaced;
                }))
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
            // A spelling such as ID(__has_include(<NAME>)) initially
            // resembles a direct probe. Inside an argument it consists of
            // ordinary pp-tokens, so NAME participates in the prescan.
            if (t.angleHeader) {
                Source spelling{t.location.file, std::move(t.text)};
                Lexer lexer(spelling, remaining.maxTokens);
                lexer.remap(t.location.line, std::nullopt);
                Tokens pieces;
                lexer.appendLine(pieces);
                pieces.front().spaced = t.spaced;
                for (auto& piece : std::views::reverse(pieces)) {
                    if (piece.location.line == t.location.line) piece.location.column += t.location.column - 1;
                    queue.push_front(std::move(piece));
                }
                continue;
            }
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
        bool spaced = false;
        for (const auto& token : raw) {
            spaced |= token.spaced;
            if (token.kind == TokenKind::end) continue; // placemarker inside #__VA_OPT__
            if (text.size() > 1 && spaced) text += ' ';
            if (token.kind == TokenKind::character || token.kind == TokenKind::string)
                escape(text, token.text);
            else
                text += token.text;
            spaced = false;
        }
        text += '"';
        charge(loc, text.size());
        return {{TokenKind::string, std::move(text), loc}};
    }

    Lexeme paste(const Location& loc, const Lexeme& left, const Lexeme& right) {
        if (left.text.empty()) {
            Lexeme t = right;
            t.spaced = left.spaced;
            return t;
        }
        if (right.text.empty()) return left;
        charge(loc, left.text.size() + right.text.size());
        Source combined{loc.file, left.text + right.text};
        std::size_t fuel = 2;
        Tokens scanned;
        try {
            Lexer(combined, fuel).appendLine(scanned);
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

    Tokens replace(Range body, const Macro& macro, std::vector<Argument>& args,
                   const Location& loc, Expansion context) {
        // Keep both spellings. Ordinary references and VA_OPT's emptiness
        // test use prescanned arguments, while # and ## require raw tokens.
        auto prescan = [&](Argument& arg) -> const Tokens& {
            if (!arg.expanded) {
                for (const auto& value : arg.raw) charge(loc, value.text.size());
                arg.expanded = expand(arg.raw, context.nested());
            }
            return *arg.expanded;
        };

        Tokens replacement;
        std::size_t optional = 0;
        bool join = false;
        for (std::size_t i = 0; i < body.size(); ++i) {
            if (body[i].symbol() == "##") {
                join = true;
                continue;
            }
            const auto first = replacement.size();
            const auto spaced = body[i].spaced;
            const bool quote = macro.function && body[i].symbol() == "#";
            if (quote) ++i;
            const auto& t = body[i];
            if (t.text == "__VA_OPT__") {
                charge(loc, t.text.size());
                auto end = macro.optionalEnds[optional++];
                Tokens contents;
                if (!prescan(args.back()).empty())
                    contents = replace(body.subspan(i + 2, end - i - 2), macro, args, loc, context);
                if (quote)
                    replacement.push_back(stringify(loc, contents));
                else
                    replacement.insert(replacement.end(), std::make_move_iterator(contents.begin()),
                                       std::make_move_iterator(contents.end()));
                i = end;
            } else if (auto it = macro.parameters.find(t.text); it != macro.parameters.end()) {
                auto& arg = args[it->second];
                if (quote) {
                    replacement.push_back(stringify(loc, arg.raw));
                } else {
                    bool pasted = join || (i + 1 < body.size() && body[i + 1].symbol() == "##");
                    for (const auto& value : pasted ? arg.raw : prescan(arg)) {
                        charge(loc, value.text.size());
                        replacement.push_back(value);
                    }
                }
            } else {
                charge(loc, t.text.size());
                replacement.push_back({{t.kind, t.text, loc}});
            }
            // Preserve a missing operand through paste, and remember the
            // leading whitespace even when an ordinary parameter vanishes.
            if (first == replacement.size()) {
                charge(loc, 0);
                replacement.push_back({{TokenKind::end, "", loc}});
            }
            replacement[first].spaced = spaced;
            if (join) {
                replacement[first - 1] = paste(loc, replacement[first - 1], replacement[first]);
                replacement.erase(replacement.begin() + first);
                join = false;
            }
        }
        // Placemarkers at either end of __VA_OPT__(...) still participate
        // in ## in the enclosing list. Remove them only before rescanning.
        return replacement;
    }

    void substitute(Queue& queue, const Macro& macro, const Lexeme& invocation, Expansion context) {
        const auto& loc = invocation.location;
        HideSet previous = invocation.hidden;
        std::vector<Argument> args;
        if (macro.function) args = arguments(queue, macro, loc, previous);
        auto mask = std::make_shared<Disabled>();
        if (previous) *mask = *previous;
        mask->push_back(macro.id);
        if (mask->size() > limits.maxExpansionDepth) throw Error(loc, "macro expansion depth exceeded");

        auto replacement = replace(macro.body, macro, args, loc, context);
        // A later macro may stringify the rescan. Only the invocation
        // supplies a leading separator, never the definition or argument.
        bool space = invocation.spaced;
        for (auto& token : replacement) {
            token.spaced |= space;
            space = token.kind == TokenKind::end && token.spaced;
            if (token.kind == TokenKind::end) continue;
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
        if (space && !queue.empty()) queue.front().spaced = true;
        for (auto& t : std::views::reverse(replacement))
            if (t.kind != TokenKind::end) queue.push_front(std::move(t));
    }

    template<class Emit>
    void rescan(std::span<Lexeme> tokens, Expansion context, Emit emit) {
        if (tokens.empty()) return;
        if (context.depth > limits.maxExpansionDepth)
            throw Error(tokens.front().location, "macro expansion depth exceeded");
        Queue queue{tokens, {}};
        while (!queue.empty()) {
            auto t = std::move(queue.front());
            queue.pop_front();
            if (t.kind == TokenKind::identifier) {
                if (context.conditionSource && !context.depth && t.text == "defined") {
                    // Only the conditional expression consumes this operator.
                    // Argument and header prescans may contain a name such as <defined>.
                    bool paren = !queue.empty() && queue.front().text == "(";
                    if (paren) queue.pop_front();
                    if (queue.empty() || !macroIdentifier(queue.front()))
                        throw Error(t.location, "expected macro name after defined");
                    t.kind = TokenKind::number;
                    t.text = defined(queue.front().text) ? "1" : "0";
                    queue.pop_front();
                    if (paren) {
                        if (queue.empty() || queue.front().text != ")")
                            throw Error(t.location, "expected ')' after defined");
                        queue.pop_front();
                    }
                } else if (t.text == "__has_include") {
                    if (!context.conditionSource)
                        throw Error(t.location, "__has_include requires #if or #elif");
                    t.kind = TokenKind::number;
                    t.text = hasInclude(queue, t.location, context) ? "1" : "0";
                    charge(t.location, 1);
                } else if (builtin(t.text)) {
                    t = predefined(std::move(t));
                    charge(t.location, t.text.size());
                } else if (auto it = macros.find(t.text); it != macros.end()) {
                    const auto& macro = it->second;
                    if (!hidden(t.hidden, macro.id) &&
                        (!macro.function || (!queue.empty() && queue.front().text == "("))) {
                        substitute(queue, macro, t, context);
                        continue;
                    }
                }
            }
            emit(std::move(t));
        }
    }

    Tokens expand(Tokens tokens, Expansion context = {}) {
        Tokens output;
        output.reserve(tokens.size());
        rescan(tokens, context, [&](Lexeme&& token) { output.push_back(std::move(token)); });
        return output;
    }

    bool defined(const std::string& name) const { return macros.contains(name) || builtin(name); }

    bool condition(Range args, const Location& where, const std::string& from) {
        auto tokens = expand(Tokens(args.begin(), args.end()), {0, &from});
        for (auto& token : tokens) {
            if (token.kind != TokenKind::identifier) continue;
            if (auto op = alternativeOperator(token.text); !op.empty()) {
                token.kind = TokenKind::symbol;
                token.text = op;
            }
        }
        return Condition(tokens, where, limits.maxExpansionDepth).value();
    }

    struct Header {
        std::string name;
        bool angled;
    };

    Header headerName(Range args, const Location& where, Expansion context = {}) {
        if (!args.empty() && args.front().angleHeader) {
            if (args.size() > 1) throw Error(args[1].location, "unexpected token after header name");
            Cursor path(args.front().text);
            path.take(); // '<'
            std::string name;
            while (path.current() && path.current() != '>') name += path.take();
            if (name.empty() || path.current() != '>')
                throw Error(where, "expected a header name in angle brackets");
            return {std::move(name), true};
        }
        Tokens expanded;
        // A raw '<' after an alias for __has_include still begins a
        // literal path. A '<' from replacement or argument prescan does not.
        if (!args.empty() && args.front().kind != TokenKind::string &&
            (args.front().text != "<" || args.front().hidden || context.depth)) {
            expanded = expand(Tokens(args.begin(), args.end()), context.conditionSource ? context.nested() : context);
            args = expanded;
        }
        std::string name;
        bool angled = false;
        if (args.size() == 1 && args.front().kind == TokenKind::string && args.front().text.starts_with('"') &&
            literalSuffix(args.front()).empty()) {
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
        return {std::move(name), angled};
    }

    // Consume the operand before rescanning: names inside a literal <...>
    // belong to the header, even when a macro has the same spelling.
    bool hasInclude(Queue& queue, const Location& where, Expansion context) {
        if (queue.empty() || queue.front().text != "(")
            throw Error(where, "expected '(' after __has_include");
        queue.pop_front();
        Tokens operand;
        unsigned nesting = 0;
        while (!queue.empty()) {
            auto token = std::move(queue.front());
            queue.pop_front();
            if (token.text == ")" && !nesting) {
                auto [name, angled] = headerName(operand, where, context);
                return include && include(name, *context.conditionSource, angled).has_value();
            }
            if (token.text == "(") ++nesting;
            if (token.text == ")") --nesting;
            operand.push_back(std::move(token));
        }
        throw Error(where, "unterminated __has_include");
    }

    void header(Range args, const Location& where, const std::string& from, std::size_t depth) {
        auto [name, angled] = headerName(args, where);
        auto resolved = include ? include(name, from, angled) : std::nullopt;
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

    static std::string macroName(Range args, const Location& where) {
        if (args.size() != 1 || !macroIdentifier(args.front()))
            throw Error(where, "expected a single macro name");
        return args.front().text;
    }

    void remap(Lexer& lexer, Range args, const Location& where) {
        auto tokens = expand(Tokens(args.begin(), args.end()));
        if (tokens.empty() || tokens.front().kind != TokenKind::number)
            throw Error(where, "expected decimal line number after #line");
        const auto& text = tokens.front().text;
        unsigned next = 0;
        auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), next);
        if (ec != std::errc{} || end != text.data() + text.size() || !next || next > 2147483647)
            throw Error(tokens.front().location, "invalid #line number");
        if (tokens.size() > 2) throw Error(tokens[2].location, "unexpected token after #line");
        std::optional<std::string> file;
        if (tokens.size() == 2) file = lineFilename(tokens[1]);
        lexer.remap(next, std::move(file));
    }

    void directive(Range line, std::size_t depth, std::vector<Branch>& branches, Lexer& lexer) {
        if (line.size() == 1) return;
        const auto& word = line[1].text;
        const auto& where = line[1].location;
        const auto args = line.subspan(2);
        const bool active = branches.empty() || branches.back().active;
        auto selected = [&] {
            if (word == "if" || word == "elif") return condition(args, where, lexer.sourceName);
            return defined(macroName(args, where)) == (word == "ifdef" || word == "elifdef");
        };
        if (word == "if" || word == "ifdef" || word == "ifndef") {
            bool enter = active && selected();
            branches.push_back({where, active, enter, enter});
        } else if (word == "elif" || word == "elifdef" || word == "elifndef" ||
                   word == "else" || word == "endif") {
            if (branches.empty()) throw Error(where, "unmatched #" + word);
            if ((word == "else" || word == "endif") && !args.empty())
                throw Error(where, "unexpected tokens after #" + word);
            if (word == "endif") {
                branches.pop_back();
                return;
            }
            auto& b = branches.back();
            if (b.sawElse) throw Error(where, "#" + word + " after #else");
            b.sawElse = word == "else";
            b.active = b.parent && !b.taken && (b.sawElse || selected());
            b.taken |= b.active;
        } else if (!active) return;
        else if (word == "define") define(args, where);
        else if (word == "undef") {
            auto name = macroName(args, where);
            if (builtin(name) || name == "defined") throw Error(where, "cannot undefine built-in macro");
            macros.erase(name);
        } else if (word == "include") header(args, where, lexer.sourceName, depth);
        else if (word == "line") remap(lexer, args, where);
        else if (word == "pragma" && args.size() == 1 && args.front().text == "once")
            once.insert(lexer.sourceName);
        else if (word == "error") {
            std::string message = "#error";
            for (const auto& token : args) {
                if (&token == &args.front() || token.spaced) message += ' ';
                message += token.text;
            }
            throw Error(where, message);
        } else throw Error(where, "unsupported preprocessor directive #" + word);
    }

    void append(std::span<Lexeme> pending) {
        rescan(pending, {}, [&](Lexeme&& token) {
            if (token.kind == TokenKind::symbol) {
                if (token.text.size() == 1 && preprocessingOnly(token.text[0]))
                    throw Error(token.location, "invalid source character");
                if (auto symbol = token.symbol(); symbol != token.text) token.text = symbol;
            }
            result.push_back(std::move(token));
        });
    }

    Location file(const Source& input, std::size_t depth) {
        consume(remaining.maxBytes, input.text.size(), {input.name}, "source byte limit exceeded");
        Lexer lexer(input, remaining.maxTokens);
        std::vector<Branch> branches;
        Tokens pending;
        for (;;) {
            const auto start = pending.size();
            if (!lexer.appendLine(pending)) break;
            auto line = std::span(pending).subspan(start);
            if (line.empty()) continue;
            if (line.front().symbol() == "#") {
                append(std::span(pending).first(start));
                directive(line, depth, branches, lexer);
                pending.clear();
            } else if (!branches.empty() && !branches.back().active) {
                pending.resize(start);
            } else if (start) {
                line.front().spaced = true;
            }
        }
        append(pending);
        if (!branches.empty()) throw Error(branches.back().opening, "missing #endif");
        return lexer.location();
    }
};
} // namespace

std::vector<Token> preprocess(Source source, Include include, SourceLimits limits, std::string preamble) {
    return Preprocessor(std::move(include), limits).process(source, std::move(preamble));
}

} // namespace advcc
