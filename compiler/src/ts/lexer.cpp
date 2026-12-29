#include "syntax.hpp"

#include <algorithm>
#include <cctype>

namespace advcc::ts {
namespace {
bool digit(char c) {
    return c >= '0' && c <= '9';
}
bool identifierStart(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 128 || c == '$' || c == '_';
}
} // namespace

std::vector<Token> lex(const Source& source, const SourceLimits& limits) {
    Location loc{source.name};
    std::string_view rest = source.text;
    if (rest.size() > limits.maxBytes) throw Error(loc, "source byte limit exceeded");
    if (rest.starts_with("\xef\xbb\xbf")) rest.remove_prefix(3);
    std::vector<Token> out;
    auto advance = [&] {
        char c = rest.front();
        rest.remove_prefix(1);
        if (c == '\n' || c == '\r') {
            if (c == '\r' && rest.starts_with('\n')) rest.remove_prefix(1);
            ++loc.line;
            loc.column = 1;
        } else
            ++loc.column;
        return c;
    };
    auto peek = [&] { return rest.empty() ? '\0' : rest.front(); };
    while (!rest.empty()) {
        if (std::isspace(static_cast<unsigned char>(peek()))) {
            advance();
            continue;
        }
        auto where = loc;
        if (rest.starts_with("//")) {
            while (!rest.empty() && peek() != '\n' && peek() != '\r')
                advance();
            continue;
        }
        if (rest.starts_with("/*")) {
            advance();
            advance();
            while (!rest.empty() && !rest.starts_with("*/"))
                advance();
            if (rest.empty()) throw Error(where, "unterminated comment");
            advance();
            advance();
            continue;
        }
        if (out.size() >= limits.maxTokens) throw Error(loc, "token limit exceeded");
        auto start = rest;
        char c = peek();
        TokenKind kind = TokenKind::symbol;
        if (identifierStart(c)) {
            kind = TokenKind::identifier;
            while (identifierStart(peek()) || digit(peek()))
                advance();
        } else if (digit(c) || (c == '.' && rest.size() > 1 && digit(rest[1]))) {
            kind = TokenKind::number;
            if (c == '0' && rest.size() >= 2 && "xbXBoO"sv.find(rest[1]) != std::string_view::npos) {
                advance();
                advance();
                while (identifierStart(peek()) || digit(peek()))
                    advance();
            } else {
                auto digits = [&] {
                    while (digit(peek()) || peek() == '_')
                        advance();
                };
                digits();
                if (peek() == '.') {
                    advance();
                    digits();
                }
                if (peek() == 'e' || peek() == 'E') {
                    advance();
                    if (peek() == '+' || peek() == '-') advance();
                    digits();
                }
            }
        } else if (c == '"' || c == '\'') {
            kind = TokenKind::string;
            advance();
            while (peek() != c) {
                if (peek() == '\\') advance();
                if (rest.empty() || peek() == '\n' || peek() == '\r')
                    throw Error(where, "unterminated string literal");
                advance();
            }
            advance();
        } else {
            static constexpr std::string_view ops[]{">>>=", ">>>", "===", "!==", "<<=", ">>=", "**=", "...",
                                                    "=>",   "++",  "--",  "==",  "!=",  "+=",  "-=",  "*=",
                                                    "/=",   "%=",  "&=",  "|=",  "^=",  "<=",  ">=",  "<<",
                                                    ">>",   "&&",  "||",  "??",  "?.",  "**"};
            auto it = std::ranges::find_if(ops, [&](auto op) { return rest.starts_with(op); });
            if (it != std::end(ops)) {
                rest.remove_prefix(it->size());
                loc.column += unsigned(it->size());
            } else {
                if ("()[]{}.,:;?+-*/%<>=!~^&|"sv.find(c) == std::string_view::npos)
                    throw Error(where, "unexpected character");
                advance();
            }
        }
        out.push_back({kind, std::string(start.substr(0, start.size() - rest.size())), std::move(where)});
    }
    out.push_back({TokenKind::end, "", loc});
    return out;
}
} // namespace advcc::ts
