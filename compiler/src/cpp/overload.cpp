#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {

bool readOnly(Ty type) {
    while (type->tag == Tag::Array)
        type = type->sub;
    return type->readOnly;
}

enum class Grade { exact, promotion, conversion, pointerBool, user };
struct Rank {
    Grade grade = Grade::exact;
    Ty target{};
    bool reference{};
    bool rvalueBinding{};
    bool addsConst{};
};

std::optional<Rank> standardRank(Unit& unit, ArgumentType arg, Ty parameter) {
    auto& t = unit.types;
    Ty from = arg.type, to = parameter;
    Rank result;
    if (parameter->reference()) {
        result.reference = true;
        result.rvalueBinding = parameter->tag == Tag::RReference;
        to = parameter->sub;
        const bool direct = t.plain(from) == t.plain(to) || unit.base(from, to);
        if (result.rvalueBinding && arg.lvalue && direct) return {};
        if (!result.rvalueBinding && !readOnly(to) && (!arg.lvalue || !direct)) return {};
        if (direct && readOnly(from) && !readOnly(to)) return {};
        result.addsConst = readOnly(to) && !readOnly(from);
    } else {
        if (from->tag == Tag::Array) from = t.pointer(from->sub);
        if (from->tag == Tag::Function) from = t.pointer(from);
    }
    from = t.plain(from);
    to = t.plain(to);
    result.target = to;
    if (from == to) return result;
    result.grade = Grade::conversion;
    if (unit.base(from, to)) return result;
    if (from->numeric() && to->numeric()) {
        if ((from == t.boolean || from == t.character ||
             (from->tag == Tag::Enum && from->sub == t.integer)) &&
            to == t.integer)
            result.grade = Grade::promotion;
        return result;
    }
    if (to == t.boolean && from->pointer()) {
        result.grade = Grade::pointerBool;
        return result;
    }
    if (!to->pointer()) return {};
    if (from == t.null || arg.nullConstant) {
        result.target = t.null; // no preference among unrelated null pointer conversions
        return result;
    }
    if (from->tag == Tag::Record && to->sub->tag == Tag::Function && unit.record(from).lambda &&
        unit.record(from).fields.empty()) {
        result.grade = Grade::user;
        return result;
    }
    if (!from->pointer() || (readOnly(from->sub) && !readOnly(to->sub))) return {};
    result.addsConst |= readOnly(to->sub) && !readOnly(from->sub);
    if (t.plain(from->sub) == t.plain(to->sub))
        result.grade = Grade::exact;
    else if (!unit.base(from->sub, to->sub) &&
             (t.plain(to->sub) != t.unit || from->sub->tag == Tag::Function))
        return {};
    return result;
}

std::optional<Rank> rank(Unit& unit, ArgumentType arg, Ty parameter) {
    if (auto step = standardRank(unit, arg, parameter)) return step;
    Ty target = parameter->reference() ? parameter->sub : parameter;
    if (target->tag != Tag::Record || unit.base(arg.type, target) ||
        (parameter->tag == Tag::Reference && !readOnly(target)))
        return {};
    auto ctors = conversionConstructors(unit, arg, target);
    if (std::ranges::none_of(ctors, [](auto f) { return !f->flags.explicit_; })) return {};
    return Rank{Grade::user, target, parameter->reference(), parameter->tag == Tag::RReference};
}

// Negative if a is better. A value and an otherwise identical reference
// conversion tie; qualifiers break ties between two reference bindings.
int compare(Unit& unit, const Rank& a, const Rank& b) {
    if (a.grade != b.grade) return a.grade < b.grade ? -1 : 1;
    if (a.reference && b.reference && a.rvalueBinding != b.rvalueBinding) return a.rvalueBinding ? -1 : 1;
    if (a.reference == b.reference && a.addsConst != b.addsConst && a.grade == Grade::exact)
        return a.addsConst ? 1 : -1;
    if (a.grade == Grade::conversion) {
        Ty first = a.target, second = b.target;
        if (first->pointer() && second->pointer()) {
            first = first->sub;
            second = second->sub;
            if (first->tag == Tag::Void && second->tag != Tag::Void) return 1;
            if (second->tag == Tag::Void && first->tag != Tag::Void) return -1;
        }
        if (first->tag == Tag::Record && second->tag == Tag::Record && first->name != second->name) {
            if (unit.base(first, second)) return -1;
            if (unit.base(second, first)) return 1;
        }
    }
    return 0;
}

struct Candidate {
    Function* fn;
    std::vector<Rank> ranks;
};

// A lower sum is insufficient: a candidate must not lose on any argument.
// If no argument distinguishes the functions, prefer a non-template.
bool better(Unit& unit, const Candidate& a, const Candidate& b) {
    bool wins = false;
    for (std::size_t i = 0; i < a.ranks.size(); ++i) {
        int order = compare(unit, a.ranks[i], b.ranks[i]);
        if (order > 0) return false;
        wins |= order < 0;
    }
    return wins || (!a.fn->templateInstance && b.fn->templateInstance);
}

} // namespace

std::vector<Function*> conversionConstructors(Unit& unit, ArgumentType arg, Ty target) {
    std::vector<Function*> result;
    const auto& rec = unit.record(target);
    if (!rec.constructors) return result;
    auto add = [&](Function* fn) {
        if (fn->special != Special::constructor || fn->parameters.size() < 2) return;
        for (std::size_t i = 2; i < fn->parameters.size(); ++i)
            if (!defaultArgument(unit, *fn, i)) return;
        auto step = standardRank(unit, arg, fn->parameters[1].type);
        if (step && step->grade != Grade::user) result.push_back(fn);
    };
    for (auto fn : rec.methods)
        add(fn);
    auto name = rec.name;
    name.text = rec.type->name + "::" + name.text;
    if (unit.functionTemplates.contains(name.text)) {
        for (auto fn : Parser::specialize(unit, name, {}, {{arg.type, arg.lvalue}}))
            add(fn);
    }
    return result;
}

E defaultArgument(const Unit& unit, const Function& fn, std::size_t index) {
    if (auto init = fn.parameters[index].init) return init;
    // During parsing the forward declaration and definition may not have
    // been merged yet.
    for (auto& decl : unit.functions)
        if (decl.type == fn.type && decl.name.text == fn.name.text && decl.parameters[index].init)
            return decl.parameters[index].init;
    return nullptr;
}

Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args) {
    std::vector<Candidate> viable;
    for (auto fn : candidates) {
        if (fn->parameters.size() < args.size()) continue;
        bool complete = true;
        for (auto i = args.size(); i < fn->parameters.size(); ++i)
            if (!defaultArgument(unit, *fn, i)) complete = false;
        if (!complete) continue;
        Candidate candidate{fn, {}};
        for (std::size_t i = 0; i < args.size(); ++i) {
            auto step = rank(unit, args[i], fn->parameters[i].type);
            if (!step) break;
            candidate.ranks.push_back(*step);
        }
        if (candidate.ranks.size() != args.size()) continue;
        auto prior = std::ranges::find_if(
            viable, [&](auto& c) { return c.fn->name.text == fn->name.text && c.fn->type == fn->type; });
        if (prior == viable.end())
            viable.push_back(std::move(candidate));
        else if (fn->body)
            prior->fn = fn;
    }
    if (viable.empty()) fail(name, "no matching call to '" + name.text + "'");
    auto* best = &viable.front();
    for (auto& candidate : viable)
        if (better(unit, candidate, *best)) best = &candidate;
    for (auto& candidate : viable)
        if (&candidate != best && !better(unit, *best, candidate))
            fail(name, "ambiguous call to '" + name.text + "'");
    return *best->fn;
}
} // namespace advcc::cpp
