#include "numeric.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>

namespace advcc::cpp {
namespace {
using adventure::vm::evaluate;

Word checked(const Token& t, Op op, Word x, Word y = 0) {
    auto result = evaluate(op, x, y);
    if (!result) fail(t, "undefined arithmetic in constant expression");
    return *result;
}

bool truth(Literal x) {
    return x.type->tag == Tag::Double ? (x.bits << 1) != 0 : x.bits != 0;
}

int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}
} // namespace

std::vector<Word> characters(const Token& token) {
    std::string_view text(token.text);
    if (text.starts_with("u8")) text.remove_prefix(2);
    const bool raw = text.starts_with("R");
    if (raw) {
        const auto start = text.find('(');
        text = text.substr(start + 1, text.size() - 2 * start - 1);
    } else {
        if (text.front() != '"' && text.front() != '\'') fail(token, "wide characters are not supported");
        text.remove_prefix(1);
        text.remove_suffix(1);
    }
    std::vector<Word> result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto ch = text[i];
        if (ch != '\\' || raw) {
            result.push_back(static_cast<unsigned char>(ch));
            continue;
        }
        if (++i == text.size()) fail(token, "incomplete escape sequence");
        ch = text[i];
        constexpr std::string_view escapes = "'\"?\\abfnrtv";
        auto e = escapes.find(ch);
        if (e != escapes.npos) {
            result.push_back(static_cast<unsigned char>("'\"?\\\a\b\f\n\r\t\v"[e]));
            continue;
        }
        const int base = ch == 'x' ? 16 : 8;
        if (base == 16) ++i;
        if (i == text.size() || digit(text[i]) >= base) fail(token, "unsupported escape sequence");
        auto first = i;
        Word n = 0;
        while (i < text.size() && digit(text[i]) < base && (base == 16 || i - first < 3)) {
            if (n > UINT64_MAX / Word(base)) fail(token, "escape exceeds one cell");
            n = n * base + digit(text[i++]);
        }
        --i;
        result.push_back(n);
    }
    return result;
}

Literal literal(Types& types, const Token& token) {
    if (token.text == "true" || token.text == "false") return {types.boolean, token.text == "true"};
    if (token.text == "nullptr") return {types.null, 0};
    if (token.kind == TokenKind::character) {
        auto cells = characters(token);
        if (cells.size() != 1) fail(token, "expected exactly one character");
        return {types.character, cells[0]};
    }
    if (token.kind != TokenKind::number) fail(token, "expected a scalar literal");
    std::string s = token.text;
    const bool hex = s.starts_with("0x") || s.starts_with("0X");
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\'' && (!i || i + 1 == s.size() || digit(s[i - 1]) >= (hex ? 16 : 10) ||
                             digit(s[i + 1]) >= (hex ? 16 : 10)))
            fail(token, "invalid digit separator");
    }
    std::erase(s, '\'');
    std::string_view digits = s;
    if (hex) digits.remove_prefix(2);
    const char* last = s.data() + s.size();
    if (digits.find_first_of(hex ? ".pP" : ".eE") != digits.npos) {
        if (hex && digits.find_first_of("pP") == digits.npos) fail(token, "expected binary exponent");
        double x = 0;
        const auto [end, error] = std::from_chars(digits.data(), last, x,
                                                  hex ? std::chars_format::hex : std::chars_format::general);
        if (end != last || error != std::errc{} || !std::isfinite(x)) fail(token, "invalid double literal");
        return {types.real, std::bit_cast<Word>(x)};
    }
    int base = hex                                                    ? 16
               : digits.starts_with("0b") || digits.starts_with("0B") ? 2
               : digits.starts_with('0')                              ? 8
                                                                      : 10;
    if (base == 2) digits.remove_prefix(2);
    Word x = 0;
    const auto [end, error] = std::from_chars(digits.data(), last, x, base);
    std::string_view suffix(end, last);
    bool uns = false;
    if (suffix.starts_with('U') || suffix.starts_with('u')) {
        uns = true;
        suffix.remove_prefix(1);
    } else if (suffix.ends_with('U') || suffix.ends_with('u')) {
        uns = true;
        suffix.remove_suffix(1);
    }
    if (error != std::errc{} ||
        (!suffix.empty() && suffix != "l" && suffix != "ll" && suffix != "L" && suffix != "LL"))
        fail(token, "invalid 64-bit integer literal");
    return {uns || x > Word(INT64_MAX) ? types.natural : types.integer, x};
}

Ty common(Types& t, Ty a, Ty b) {
    if (a->tag == Tag::Double || b->tag == Tag::Double) return t.real;
    if (a->tag == Tag::UInt || b->tag == Tag::UInt) return t.natural;
    return t.integer;
}

Arithmetic arithmetic(Types& t, const Token& token, Ty a, Ty b) {
    const auto& op = token.text;
    if (!a->numeric() || !b->numeric()) fail(token, "operator '" + op + "' requires arithmetic operands");
    auto type = common(t, a, b);
    bool real = type == t.real;
    bool uns = type == t.natural;
    auto pure = [&](Op code) { return Arithmetic{code, type, type, type}; };
    auto cmp = [&](Op code, bool flip = false, bool invert = false) {
        return Arithmetic{code, type, type, t.boolean, flip, invert};
    };
    using enum Op;
    if (op == "+") return pure(real ? FADD : ADD);
    if (op == "-") return pure(real ? FSUB : SUB);
    if (op == "*") return pure(real ? FMUL : MUL);
    if (op == "/") return pure(real ? FDIV : uns ? UDIV : SDIV);
    if (op == "==") return cmp(real ? FEQ : EQ);
    if (op == "!=") return cmp(real ? FEQ : NE, false, real);
    if (op == "<" || op == ">") return cmp(real ? FLT : uns ? ULT : SLT, op == ">");
    if (op == "<=" || op == ">=") return cmp(real ? FLE : uns ? ULE : SLE, op == ">=");
    if (real) fail(token, "operator '" + op + "' requires integral operands");
    if (op == "%") return pure(uns ? UREM : SREM);
    if (op == "&") return pure(AND);
    if (op == "|") return pure(OR);
    if (op == "^") return pure(XOR);
    if (op == "<<" || op == ">>") {
        auto left = common(t, a, t.integer);
        return {op == "<<" ? SHL : left == t.natural ? SHR : SAR, left, common(t, b, t.integer), left};
    }
    fail(token, "unsupported arithmetic operator '" + op + "'");
}

Op numericCast(Ty from, Ty to) {
    if (from->tag == Tag::Double && to->tag != Tag::Double) return to->tag == Tag::UInt ? Op::F2U : Op::F2I;
    if (from->tag != Tag::Double && to->tag == Tag::Double) return from->tag == Tag::UInt ? Op::U2F : Op::I2F;
    return Op::MOV;
}

Literal castConstant(Types& t, const Token& token, Literal x, Ty to) {
    to = t.plain(to);
    if (to == t.boolean) return {to, truth(x)};
    if (to->pointer() && (x.type == t.null || (x.type->integral() && x.bits == 0))) return {to, 0};
    if (t.plain(x.type) == to) return {to, x.bits};
    if (!x.type->numeric() || !to->numeric()) fail(token, "invalid constant conversion");
    return {to, checked(token, numericCast(x.type, to), x.bits)};
}

namespace {
Literal constant(Unit& u, E e, unsigned depth) {
    if (!depth) fail(e->token, "constant expression is too deep");
    Types& t = u.types;
    auto arg = [&](int i) { return constant(u, e->args[i], depth - 1); };
    const auto& op = e->token.text;
    switch (e->form) {
    case Form::literal:
        return literal(t, e->token);
    case Form::name:
        if (auto it = u.constants.find(op); it != u.constants.end()) return it->second;
        break;
    case Form::list:
        if (e->args.size() == 1) return arg(0);
        break;
    case Form::construct:
    case Form::convert:
        if (e->args.size() <= 1 && e->type->numeric())
            return castConstant(t, e->token, e->args.empty() ? Literal{t.integer, 0} : arg(0), e->type);
        break;
    case Form::size:
    case Form::align:
        if (auto type = e->type) {
            const auto cells = u.cells(type->reference() ? type->sub : type, e->token.location);
            return {t.natural, e->form == Form::size ? cells : 1};
        }
        break;
    case Form::unary: {
        auto x = arg(0);
        if (op == "!") return {t.boolean, !truth(x)};
        if (!x.type->numeric()) break;
        auto promoted = common(t, x.type, t.integer);
        if (op == "+") return {promoted, x.bits};
        if (op == "-") return {promoted, checked(e->token, promoted == t.real ? Op::FNEG : Op::NEG, x.bits)};
        if (op == "~" && promoted != t.real) return {promoted, ~x.bits};
        break;
    }
    case Form::binary: {
        auto a = arg(0);
        if (op == "&&") return {t.boolean, truth(a) && truth(arg(1))};
        if (op == "||") return {t.boolean, truth(a) || truth(arg(1))};
        auto b = arg(1);
        if (op == ",") return b;
        auto plan = arithmetic(t, e->token, a.type, b.type);
        auto x = castConstant(t, e->token, a, plan.lhs).bits;
        auto y = castConstant(t, e->token, b, plan.rhs).bits;
        if (plan.swap) std::swap(x, y);
        auto bits = checked(e->token, plan.op, x, y);
        if (plan.result == t.boolean) bits = (bits != 0) != plan.invert;
        return {plan.result, bits};
    }
    case Form::conditional:
        return arg(truth(arg(0)) ? 1 : 2);
    default:
        break;
    }
    fail(e->token, "not a constant expression");
}
} // namespace

Literal evaluateConstant(Unit& unit, E expr) {
    return constant(unit, expr, 256);
}
} // namespace advcc::cpp
