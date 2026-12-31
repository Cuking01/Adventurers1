#include "advcc/source.hpp"
#include "parser_token.hpp"

namespace advcc {
namespace {

using Scalar = std::uint32_t;
constexpr Scalar maximum = 0x10ffff;

Scalar checked(Scalar value, const Location& where) {
    if (value > maximum || (0xd800 <= value && value <= 0xdfff))
        throw Error(where, "expected a Unicode scalar value");
    return value;
}

Scalar utf8(std::string_view& text, const Location& where) {
    const auto lead = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (lead < 0x80) return lead;
    if (lead < 0xc2 || lead > 0xf4) throw Error(where, "invalid UTF-8 leading byte");
    const unsigned count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
    Scalar value = lead & (0x3f >> count);
    for (unsigned i = 0; i < count; ++i) {
        if (text.empty()) throw Error(where, "truncated UTF-8 sequence");
        const auto byte = static_cast<unsigned char>(text.front());
        if ((byte & 0xc0) != 0x80) throw Error(where, "invalid UTF-8 continuation byte");
        text.remove_prefix(1);
        value = (value << 6) | (byte & 0x3f);
    }
    if ((count == 2 && value < 0x800) || (count == 3 && value < 0x10000))
        throw Error(where, "overlong UTF-8 sequence");
    return checked(value, where);
}

unsigned digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

Scalar escaped(std::string_view& text, const Location& where) {
    text.remove_prefix(1); // backslash
    if (text.empty()) throw Error(where, "incomplete escape sequence");
    const auto c = text.front();
    constexpr std::string_view simple = "'\"?\\abfnrtv";
    if (auto i = simple.find(c); i != simple.npos) {
        text.remove_prefix(1);
        return "'\"?\\\a\b\f\n\r\t\v"[i];
    }
    const bool octal = c >= '0' && c <= '7';
    if (!octal && c != 'x' && c != 'u' && c != 'U') throw Error(where, "unsupported escape sequence");
    if (!octal) text.remove_prefix(1);
    const unsigned base = octal ? 8 : 16;
    const unsigned width = c == 'u' ? 4 : c == 'U' ? 8 : 0;
    const auto limit = octal ? 3 : width ? width : text.size();
    Scalar value = 0;
    std::size_t n = 0;
    while (n < limit && n < text.size() && digit(text[n]) < base) {
        value = value * base + digit(text[n++]);
        // Bound intermediate results too, even for an arbitrarily long \x escape.
        if (value > maximum) throw Error(where, "escape exceeds Unicode range");
    }
    if (!n || (width && n != width)) throw Error(where, "invalid digit count in escape sequence");
    text.remove_prefix(n);
    return checked(value, where);
}

void decode(const auto& token, auto emit) {
    const Location& where = token.location;
    const bool character = token.kind == TokenKind::character;
    if (!character && token.kind != TokenKind::string)
        throw Error(where, "expected a character or string literal");
    auto text = std::string_view(token.text);
    text.remove_suffix(literalSuffix(token).size());
    if (text.starts_with("u8")) text.remove_prefix(2);
    else if (text.starts_with('L') || text.starts_with('u') || text.starts_with('U'))
        throw Error(where, "wide literal prefixes are not supported");

    const bool raw = !character && text.starts_with("R\"");
    const auto quote = character ? '\'' : '"';
    if (raw) {
        text.remove_prefix(2);
        auto start = text.find('(');
        if (start > 16) throw Error(where, "invalid raw string delimiter");
        auto delimiter = text.substr(0, start);
        for (unsigned char c : delimiter)
            if (c <= ' ' || c > '~' || c == ')' || c == '\\')
                throw Error(where, "invalid raw string delimiter");
        text.remove_prefix(start + 1);
        auto close = ")" + std::string(delimiter) + "\"";
        if (!text.ends_with(close)) throw Error(where, "invalid raw string terminator");
        text.remove_suffix(close.size());
    } else {
        if (text.size() < 2 || text.front() != quote || text.back() != quote)
            throw Error(where, "invalid literal delimiters");
        text.remove_prefix(1);
        text.remove_suffix(1);
    }

    std::size_t count = 0;
    while (!text.empty()) {
        if (!raw && (text.front() == quote || text.front() == '\n' || text.front() == '\r'))
            throw Error(where, "unescaped delimiter or newline in literal");
        emit(!raw && text.front() == '\\' ? escaped(text, where) : utf8(text, where));
        ++count;
    }
    if (character && count != 1) throw Error(where, "expected exactly one character");
}

// Produce one valid ordinary UTF-8 token, preserving even embedded zeroes.
// Three octal digits prevent an adjacent digit from extending the escape.
void append(std::string& text, Scalar value) {
    if (value < 0x20 || value == 0x7f) {
        text += '\\';
        for (unsigned shift : {6, 3, 0}) text += static_cast<char>('0' + ((value >> shift) & 7));
    } else if (value < 0x80) {
        if (value == '"' || value == '\\') text += '\\';
        text += static_cast<char>(value);
    } else {
        const unsigned count = value < 0x800 ? 1 : value < 0x10000 ? 2 : 3;
        const unsigned lead = count == 1 ? 0xc0 : count == 2 ? 0xe0 : 0xf0;
        text += static_cast<char>(lead | (value >> (6 * count)));
        for (unsigned n = count; n > 0; --n)
            text += static_cast<char>(0x80 | ((value >> (6 * (n - 1))) & 0x3f));
    }
}

std::string_view suffixOf(const auto& token) {
    std::string_view text = token.text;
    if (token.kind == TokenKind::number) {
        auto start = text.find('_');
        if (start == text.npos) return {};
        // pp-numbers can also contain separators, dots and exponent signs.
        auto suffix = text.substr(start);
        if (suffix.find_first_of(".+-'") != suffix.npos)
            throw Error(token.location, "invalid user-defined literal suffix");
        return suffix;
    }
    if (token.kind != TokenKind::string && token.kind != TokenKind::character) return {};
    auto close = text.rfind(token.kind == TokenKind::string ? '"' : '\'');
    if (close == text.npos || !text.substr(close + 1).starts_with('_')) return {};
    return text.substr(close + 1);
}

std::vector<std::uint64_t> decoded(const auto& token) {
    std::vector<std::uint64_t> result;
    decode(token, [&](Scalar value) { result.push_back(value); });
    return result;
}
} // namespace

std::string_view literalSuffix(const Token& token) { return suffixOf(token); }
std::vector<std::uint64_t> decodeLiteral(const Token& token) { return decoded(token); }

std::string_view detail::literalSuffix(const ParserToken& token) { return suffixOf(token); }
std::vector<std::uint64_t> detail::decodeLiteral(const ParserToken& token) { return decoded(token); }

void concatenateStrings(std::vector<Token>& tokens) {
    std::size_t output = 0;
    for (std::size_t i = 0; i < tokens.size();) {
        const auto first = i++;
        const auto kind = tokens[first].kind;
        if (kind == TokenKind::string)
            while (i < tokens.size() && tokens[i].kind == TokenKind::string) ++i;
        if (i != first + 1) {
            std::string spelling = "\"";
            std::string_view suffix;
            for (auto j = first; j < i; ++j) {
                if (auto next = literalSuffix(tokens[j]); !next.empty()) {
                    if (!suffix.empty() && suffix != next)
                        throw Error(tokens[j].location, "conflicting string literal suffixes");
                    suffix = next;
                }
                decode(tokens[j], [&](Scalar value) { append(spelling, value); });
            }
            spelling += '"';
            spelling += suffix;
            tokens[first].text = std::move(spelling);
        } else if (kind == TokenKind::string || kind == TokenKind::character) {
            // Some literals (e.g. a passing static_assert message) are never
            // evaluated. Diagnose bad prefixes and escapes here as well.
            decode(tokens[first], [](Scalar) {});
        }
        if (output != first) tokens[output] = std::move(tokens[first]);
        ++output;
    }
    tokens.resize(output);
}

} // namespace advcc
