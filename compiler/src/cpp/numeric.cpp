#include "numeric.hpp"
#include "opcodes.hpp"
#include "parser.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>

namespace advcc::cpp {
namespace {
bool truth(Literal x) {
    return x.type->tag == Tag::Double ? (x.bits << 1) != 0 : x.bits != 0;
}

int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

Literal number(Types& types, const Token& token, bool spellingOnly) {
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
        if (spellingOnly && end == last && error == std::errc::result_out_of_range) return {types.real, 0};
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
    if (spellingOnly && end == last && error == std::errc::result_out_of_range) return {types.natural, 0};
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

} // namespace

bool floatingSpelling(Types& types, const Token& token) {
    return number(types, token, true).type == types.real;
}

Literal literal(Types& types, const Token& token) {
    if (token.text == "true" || token.text == "false") return {types.boolean, token.text == "true"};
    if (token.text == "nullptr") return {types.null, 0};
    if (token.kind == TokenKind::character) {
        return {types.character, decodeLiteral(token).front()};
    }
    if (token.kind != TokenKind::number) fail(token, "expected a scalar literal");
    return number(types, token, false);
}

bool hasPointerStride(Unit& unit, Ty pointer) {
    if (!pointer->dataPointer()) return false;
    auto element = pointer->sub;
    while (element->tag == Tag::Array && element->count)
        element = element->sub;
    return element->tag != Tag::Void && element->tag != Tag::Array &&
           (element->tag != Tag::Record || unit.record(element).size);
}

const char* incrementError(Unit& unit, Ty type, bool lvalue) {
    if (type->tag == Tag::Bool) return "cannot increment or decrement bool";
    if (!lvalue || readOnly(type)) return "expected a modifiable lvalue";
    if (type->dataPointer()) {
        if (!hasPointerStride(unit, type)) return "pointer arithmetic requires a complete object type";
    } else if (!type->numeric() || type->tag == Tag::Enum)
        return "expected arithmetic or object pointer operand for increment or decrement";
    return nullptr;
}

Ty common(Types& t, Ty a, Ty b) {
    if (a->tag == Tag::Enum) a = a->sub;
    if (b->tag == Tag::Enum) b = b->sub;
    if (a->tag == Tag::Double || b->tag == Tag::Double) return t.real;
    if (a->tag == Tag::UInt || b->tag == Tag::UInt) return t.natural;
    return t.integer;
}

Ty commonPointer(Unit& unit, Ty a, Ty b, const Token& at) {
    auto& t = unit.types;
    if (!a->pointer()) return b->pointer() ? t.plain(b) : t.null;
    if (!b->pointer() || a == b) return t.plain(a);
    if (auto target = compositeQualification(t, a->sub, b->sub)) return t.pointer(target);
    auto x = t.plain(a->sub), y = t.plain(b->sub);
    Ty target{};
    if ((x == t.unit || y == t.unit) && x->tag != Tag::Function && y->tag != Tag::Function)
        target = t.unit;
    else if (unit.base(x, y))
        target = y;
    else if (unit.base(y, x))
        target = x;
    else
        fail(at, "incompatible pointer types '" + describe(a) + "' and '" + describe(b) + "'");
    return t.pointer(t.qualified(target, readOnly(a->sub) || readOnly(b->sub)));
}

Arithmetic arithmetic(Types& t, const Token& token, Ty a, Ty b) {
    const auto& op = token.text;
    if (a->tag == Tag::Enum && t.plain(a) == t.plain(b) &&
        (op == "==" || op == "!=" || op == "<" || op == ">" || op == ">=" || op == "<="))
        a = b = a->sub;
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

std::optional<Literal> intrinsicConstant(Types& t, std::string_view name) {
    if (name == "__adv_inf") return Literal{t.real, 0x7ff0000000000000ULL};
    if (name == "__adv_nan") return Literal{t.real, 0x7ff8000000000000ULL};
    return {};
}

void checkListConversion(Unit& unit, E init, Ty from, Ty to, std::optional<Word> known, Ty context,
                         const Function* active, bool substituting) {
    if (!to) return;
    while (init->form == Form::list && init->args.size() == 1)
        init = init->args.front();
    if (!init->listElement) return;
    auto& t = unit.types;
    if (to->reference()) to = to->sub;
    if (t.plain(to) == t.plain(from)) return;
    if (to->tag == Tag::Enum) {
        if (!unit.fixedEnums.contains(t.plain(to)))
            rejectOperand(substituting, init->token, "list conversion requires a fixed enum underlying type");
        to = to->sub;
    }
    if (from->tag == Tag::Enum && !from->count) from = from->sub;
    if (!to->numeric()) return;
    const bool toBool = to->tag == Tag::Bool;
    const bool toDouble = to->tag == Tag::Double;
    const bool fromPointer =
        from->memberPointer() || from->pointer() || from->tag == Tag::Array || from->tag == Tag::Function;
    if (fromPointer) {
        if (!toBool) return;
    } else if (from->tag == Tag::Double) {
        if (toDouble) return;
    } else {
        if (!from->integral() || (from->tag == Tag::Bool && !toDouble)) return;
        // int and char share the signed 64-bit range in this dialect.
        const bool fromUnsigned = from->tag == Tag::UInt;
        if (!toBool && !toDouble && fromUnsigned == (to->tag == Tag::UInt)) return;
        auto exact = [&](Word bits) {
            if (!toDouble) return bits <= (toBool ? Word(1) : Word(INT64_MAX));
            // Powers of two above 2^53 can still be represented exactly.
            // Work with an unsigned magnitude, including for INT64_MIN.
            Word n = !fromUnsigned && bits > INT64_MAX ? Word(0) - bits : bits;
            return std::bit_width(n) <= 53 + std::countr_zero(n);
        };
        // A parameter remains non-constant inside a consteval function,
        // even when this particular call supplied a representable value.
        // Recheck in a fresh frame. Nested conversions in a probe already
        // have their values and must not recursively repeat the same work.
        if (known && (!active || unit.probingListConstant || init->form == Form::literal)) {
            if (exact(*known)) return;
        } else {
            bool valid = false;
            auto saved = std::exchange(unit.probingListConstant, true);
            try {
                valid = exact(evaluateConstant(unit, init, context, active).bits);
            } catch (const Error&) {
                // Only a constant expression can take the exact-value exception.
            }
            unit.probingListConstant = saved;
            if (valid) return;
        }
    }
    rejectOperand(substituting, init->token,
                  "narrowing conversion from '" + describe(from) + "' to '" + describe(to) +
                      "' in list initialization");
}

Op numericCast(Ty from, Ty to) {
    if (from->tag == Tag::Enum) from = from->sub;
    if (to->tag == Tag::Enum) to = to->sub;
    if (from->tag == Tag::Double && to->tag != Tag::Double) return to->tag == Tag::UInt ? Op::F2U : Op::F2I;
    if (from->tag != Tag::Double && to->tag == Tag::Double) return from->tag == Tag::UInt ? Op::U2F : Op::I2F;
    return Op::MOV;
}

Literal castConstant(Types& t, const Token& token, Literal x, Ty to) {
    to = t.plain(to);
    if (x.type->tag == Tag::Enum && x.type->count && t.plain(x.type) != to) {
        const auto& op = token.text;
        if (op != "static_cast" && op != "(" && op != "{" && op != "==" && op != "!=" && op != "<" &&
            op != ">" && op != ">=" && op != "<=")
            fail(token, "scoped enum needs explicit conversion");
        x.type = x.type->sub;
    }
    if (to->tag == Tag::Enum && x.type->integral() &&
        (token.text == "static_cast" || token.text == "(" || token.text == "{"))
        return {to, x.bits};
    if (to == t.boolean && x.type != t.unit) return {to, truth(x)};
    if (to->memberPointer() && (x.type == t.null || (x.type->integral() && x.bits == 0))) return {to, 0};
    if (to->pointer() && (x.type == t.null || (x.type->integral() && x.bits == 0))) return {to, 0};
    if (t.plain(x.type) == to) return {to, x.bits};
    if (!x.type->numeric() || !to->numeric() || to->tag == Tag::Enum)
        fail(token, "invalid constant conversion");
    auto result = adventure::vm::evaluate(numericCast(x.type, to), x.bits);
    if (!result) fail(token, "undefined arithmetic in constant expression");
    return {to, *result};
}

} // namespace advcc::cpp
