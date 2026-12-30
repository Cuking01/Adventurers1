#include "comparison.hpp"

#include <algorithm>
#include <map>

namespace advcc::cpp {
namespace {

// Compare patterns, not the concrete signatures obtained for this call.
// Each template parameter in the candidate represents a distinct unknown.
// Repeated occurrences in the other pattern must bind to the same tree.
struct Shape {
    std::string name;
    bool parameter{};
    bool qualified{};
    std::vector<Shape> children{};
    bool variadic{}; // the last nested argument is a pack expansion
    bool operator==(const Shape&) const = default;

    bool reference() const { return name == "&" || name == "&&"; }
};

// Deduction retains the declaration tokens. Restrict ordering to forms
// whose structure is known. In particular a nested dependent name, a
// function declarator or an expression cannot be scored by counting tokens.
class Reader {
    const Pattern& pattern;
    std::size_t packPosition;
    bool positional;
    std::vector<std::string_view> tokens;
    std::size_t pos{};
    bool eat(std::string_view text) {
        if (pos == tokens.size() || tokens[pos] != text) return false;
        ++pos;
        return true;
    }
    std::optional<Shape> shape(unsigned depth) {
        if (depth > 64) return {};
        bool cv = eat("const");
        if (pos == tokens.size() || tokens[pos] == "typename" || tokens[pos] == "decltype") return {};
        Shape result{std::string(tokens[pos++])};
        while (eat("::")) {
            if (pos == tokens.size()) return {};
            result.name += "::";
            result.name += tokens[pos++];
        }
        const auto before = pattern.parameters.size();
        for (std::size_t i = 0; i < before + pattern.afterPack.size(); ++i) {
            auto& param = i < before ? pattern.parameters[i] : pattern.afterPack[i - before];
            if (param.name.text != result.name) continue;
            result.parameter = true;
            if (positional) result.name = "$" + std::to_string(i);
            if (param.pack) result.name += "#" + std::to_string(packPosition);
            break;
        }
        if (eat("<")) {
            // C<T> is more specialized than a plain type parameter, while
            // Box<T> fixes the template name and is more specialized still.
            // Match the template and its arguments as distinct children.
            Shape application{"<>"};
            application.children.push_back(std::move(result));
            result = std::move(application);
            if (!eat(">")) {
                do {
                    auto nested = shape(depth + 1);
                    if (!nested) return {};
                    result.children.push_back(std::move(*nested));
                    if (eat("...")) {
                        result.variadic = true;
                        break;
                    }
                } while (eat(","));
                if (!eat(">")) return {};
            }
        }
        result.qualified = cv || eat("const");
        while (eat("*")) {
            Shape pointer{"*", false, eat("const")};
            pointer.children.push_back(std::move(result));
            result = std::move(pointer);
        }
        // Array dimensions nest from right to left. Model a written
        // bound as a separate argument, so T[N][N] requires equal extents.
        // Parenthesized references retain their qualifier outside the array.
        std::string enclosing;
        if (eat("(")) {
            if (!(eat("&") || eat("&&") || eat("*"))) return {};
            enclosing = tokens[pos - 1];
            if (!eat(")")) {
                if (pos == tokens.size()) return {};
                ++pos; // parameter name
                if (!eat(")")) return {};
            }
            if (pos == tokens.size() || tokens[pos] != "[") return {};
        }
        std::vector<Shape> dimensions;
        while (eat("[")) {
            if (dimensions.size() + depth > 64) return {};
            Shape array{"[]"};
            if (!eat("]")) {
                if (pos + 1 >= tokens.size() || tokens[pos + 1] != "]") return {};
                auto extent = shape(depth + 1);
                if (!extent || !eat("]")) return {};
                array.name = "[N]";
                array.children.push_back(std::move(*extent));
            }
            dimensions.push_back(std::move(array));
        }
        while (!dimensions.empty()) {
            Shape array = std::move(dimensions.back());
            dimensions.pop_back();
            array.children.push_back(std::move(result));
            result = std::move(array);
        }
        if (!enclosing.empty() || eat("&") || eat("&&")) {
            Shape reference{enclosing.empty() ? std::string(tokens[pos - 1]) : std::move(enclosing)};
            reference.children.push_back(std::move(result));
            return reference;
        }
        return result;
    }

  public:
    Reader(const Pattern& p, std::size_t i, bool positional = false)
        : pattern(p), packPosition(i), positional(positional) {}
    std::optional<Shape> formal(const std::vector<Token>& source, bool call) {
        for (auto& token : source)
            tokens.push_back(token.text);
        auto result = shape(0);
        if (pos == tokens.size()) return result;
        // A function parameter can have a name after its type. Class
        // specialization arguments have no declarator.
        if (call && pos + 1 == tokens.size() && source.back().kind == TokenKind::identifier) return result;
        return {};
    }
};

struct Binding {
    std::map<std::string, Shape> deduced;
    bool accepts(const Shape& pattern, const Shape& actual, std::size_t position = 0) {
        if (pattern.qualified && !actual.qualified) return false;
        if (pattern.parameter) {
            auto target = actual;
            if (pattern.qualified) target.qualified = false;
            auto key = pattern.name;
            if (position && key.contains('#')) key += "." + std::to_string(position);
            auto [it, added] = deduced.try_emplace(std::move(key), std::move(target));
            return added || it->second == target;
        }
        if (pattern.qualified != actual.qualified || actual.parameter || pattern.name != actual.name)
            return false;
        const auto fixed = pattern.children.size() - pattern.variadic;
        if (fixed > actual.children.size() - actual.variadic) return false;
        if (!pattern.variadic && (actual.variadic || fixed != actual.children.size())) return false;
        for (std::size_t i = 0; i < actual.children.size(); ++i) {
            auto item = i >= fixed ? i - fixed + 1 : position;
            if (!accepts(pattern.children[std::min(i, fixed)], actual.children[i], item)) return false;
        }
        return true;
    }

    bool functionArgument(Shape a, Shape b) {
        const bool refs = a.reference() && b.reference();
        if (refs && a.name == "&" && b.name == "&&" && b.children.front().parameter &&
            !b.children.front().qualified)
            return false;
        Shape left = a.reference() ? std::move(a.children.front()) : std::move(a);
        Shape right = b.reference() ? std::move(b.children.front()) : std::move(b);
        if (!refs) left.qualified = right.qualified = false;
        return accepts(left, right);
    }
};

// A member operator has one more operand than its written parameter
// list. Model the declaring class as a concrete pattern, including any
// arguments already bound by its enclosing class template.
Shape concrete(Unit& unit, Ty type, unsigned depth = 0) {
    auto plain = unit.types.plain(type);
    Shape result{describe(plain), false, type->readOnly};
    if (depth >= 64) return result;
    if (plain->pointer() || plain->reference()) {
        result.name = plain->pointer() ? "*" : plain->tag == Tag::Reference ? "&" : "&&";
        result.children.push_back(concrete(unit, plain->sub, depth + 1));
    } else if (plain->tag == Tag::Record) {
        auto& record = unit.declaration(plain);
        result.name = record.name.text;
        if (!record.primary.empty()) {
            result.name = "<>";
            result.children.push_back({record.name.text});
            for (auto& arg : record.arguments) {
                if (arg.value && arg.type->tag == Tag::Record)
                    result.children.push_back({unit.globals.at(*arg.value).name.text});
                else if (arg.value)
                    result.children.push_back({std::to_string(*arg.value)});
                else if (arg.primary)
                    result.children.push_back({arg.primary->name.text});
                else
                    result.children.push_back(concrete(unit, arg.type, depth + 1));
            }
        }
    }
    return result;
}

bool accepts(const Pattern& general, const Pattern& candidate, std::size_t count, bool call,
             const Shape* leftObject = nullptr, const Shape* rightObject = nullptr, bool reversed = false) {
    auto fixed = [](const Pattern& p) { return p.formals.size() - p.parameterPack; };
    const auto a = fixed(general) + bool(leftObject), b = fixed(candidate) + bool(rightObject);
    if (candidate.parameterPack && (a > b || (!general.parameterPack && a == b))) return false;
    Binding match;
    for (std::size_t i = 0; i < count; ++i) {
        auto argument = [&](const Pattern& p, std::size_t n, const Shape* object,
                            std::size_t position) -> std::optional<Shape> {
            if (object && position == 0) return *object;
            auto index = std::min(position, n);
            auto formal = index - bool(object);
            if (formal >= p.formals.size()) return {};
            return Reader(p, position - index).formal(p.formals[formal], call);
        };
        auto pattern = argument(general, a, leftObject, i);
        auto actual = argument(candidate, b, rightObject, reversed ? count - 1 - i : i);
        if (!pattern || !actual) return false;
        if (call ? !match.functionArgument(std::move(*pattern), std::move(*actual))
                 : !match.accepts(*pattern, *actual))
            return false;
    }
    return true;
}
} // namespace

// Compare the written parameter lists before instantiation. Two different
// templates can produce the same concrete signature for just one call.
// Unknown dependent forms must not cause a spurious redeclaration error.
bool sameTemplateParameters(const Pattern& a, const Pattern& b) {
    if (a.parameters.size() != b.parameters.size() || a.formals.size() != b.formals.size() ||
        a.afterPack.size() != b.afterPack.size() || a.parameterPack != b.parameterPack)
        return false;
    auto simple = [](const TemplateParameter& x, const TemplateParameter& y) {
        return x.sameKind(y) && x.dependentType.empty() && y.dependentType.empty();
    };
    if (!std::ranges::equal(a.parameters, b.parameters, simple) ||
        !std::ranges::equal(a.afterPack, b.afterPack, simple))
        return false;
    for (std::size_t i = 0; i < a.formals.size(); ++i) {
        auto x = Reader(a, 0, true).formal(a.formals[i], true);
        auto y = Reader(b, 0, true).formal(b.formals[i], true);
        if (!x || !y) return false;
        x->qualified = y->qualified = false; // top-level cv on a by-value parameter
        if (*x != *y) return false;
    }
    return true;
}

// Every alternative of P must imply Q. For positive && / || formulas
// an alternative implies Q iff it contains one entire alternative of Q.
static bool subsumes(const Constraints& p, const Constraints& q) {
    if (q.empty()) return true;
    if (p.empty()) return false;
    return std::ranges::all_of(p, [&](const auto& left) {
        return std::ranges::any_of(q, [&](const auto& right) { return std::ranges::includes(left, right); });
    });
}
int orderConstraints(const Pattern& a, const Pattern& b) {
    return int(subsumes(b.constraints, a.constraints)) - int(subsumes(a.constraints, b.constraints));
}

int orderPatterns(const Pattern& a, const Pattern& b, std::size_t count, bool call) {
    if (&a == &b) return 0;
    const bool ab = accepts(a, b, count, call);
    const bool ba = accepts(b, a, count, call);
    // Deduction ignores references in some directions. That does not
    // make f(T) and f(T&) equivalent for the constraint tie-breaker.
    if (ab && ba && (!a.constraints.empty() || !b.constraints.empty()) &&
        (!call || sameTemplateParameters(a, b)))
        return orderConstraints(a, b);
    return int(ab) - int(ba);
}

static Shape operatorObject(Unit& unit, Ty owner, const Function& member) {
    auto object = unit.types.qualified(owner, member.parameters.front().type->sub->readOnly);
    return concrete(unit, unit.types.reference(object, member.refQualifier == RefQualifier::rvalue));
}

// When exactly one template was reversed, its implicit object (if any)
// moves with its declared arguments. Compare both patterns in the same
// operand order before deciding whether the direct spelling breaks a tie.
int orderReversedPatterns(Unit& unit, Ty firstOwner, const Function& first, Ty secondOwner,
                          const Function& second) {
    std::optional<Shape> left, right;
    if (first.method()) left = operatorObject(unit, firstOwner, first);
    if (second.method()) right = operatorObject(unit, secondOwner, second);
    auto x = left ? &*left : nullptr;
    auto y = right ? &*right : nullptr;
    auto& a = *first.origin;
    auto& b = *second.origin;
    bool ab = accepts(a, b, 2, true, x, y, true);
    bool ba = accepts(b, a, 2, true, y, x, true);
    if (ab && ba) return orderConstraints(a, b);
    return int(ab) - int(ba);
}

int orderOperatorPatterns(Unit& unit, Ty owner, const Function& member, const Function& other,
                          std::size_t count) {
    auto self = operatorObject(unit, owner, member);
    bool ab = accepts(*member.origin, *other.origin, count, true, &self);
    bool ba = accepts(*other.origin, *member.origin, count, true, nullptr, &self);
    if (ab && ba) return orderConstraints(*member.origin, *other.origin);
    return int(ab) - int(ba);
}

// C++20 through C++23 compare non-template member constraints during a
// call. Taking the address of two matching concrete functions is ambiguous.
bool preferredMember(const Function& a, const Function& b) {
    if (a.restriction != b.restriction && a.type && b.type && a.owner == b.owner &&
        a.method() == b.method() && a.refQualifier == b.refQualifier &&
        a.type->parameters == b.type->parameters) {
        if (!a.restriction || !b.restriction) return a.restriction != nullptr;
        auto& p = a.restriction->normal;
        auto& q = b.restriction->normal;
        return subsumes(p, q) && !subsumes(q, p);
    }
    return false;
}

bool preferredTemplate(const Function& a, const Function& b, std::size_t count) {
    if (a.templateInstance != b.templateInstance) return !a.templateInstance;
    if (a.origin && b.origin && a.method() == b.method() && count >= a.method()) {
        int order = orderPatterns(*a.origin, *b.origin, count - a.method(), true);
        if (order != 0) return order < 0;
    }
    if (!a.origin || !b.origin) return false;
    using Guide = Pattern::Guide;
    if (a.origin->guide == Guide::written || b.origin->guide == Guide::written)
        return a.origin->guide == Guide::written && b.origin->guide != Guide::written;
    return a.origin->guide == Guide::copy && b.origin->guide != Guide::copy;
}
} // namespace advcc::cpp
