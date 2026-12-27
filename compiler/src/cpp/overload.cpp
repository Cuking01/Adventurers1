#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>
#include <utility>

namespace advcc::cpp {
namespace {

enum class Grade { exact, promotion, conversion, pointerBool, user };
struct Rank {
    Grade grade = Grade::exact;
    Ty target{};
    bool reference{};
    bool rvalueBinding{};
    bool addsConst{};
    Function* conversion{};
    Grade trailing{};
    bool initializerList{};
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
        if (result.rvalueBinding && arg.lvalue && direct && from->tag != Tag::Function) return {};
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
    if (to == t.boolean && (from->pointer() || from->memberPointer())) {
        result.grade = Grade::pointerBool;
        return result;
    }
    if (!to->pointer() && !to->memberPointer()) return {};
    if (from == t.null || arg.nullConstant) {
        result.target = t.null; // no preference among unrelated null pointer conversions
        return result;
    }
    if (to->memberPointer()) {
        if (!from->memberPointer() || t.plain(from->sub) != t.plain(to->sub) ||
            (readOnly(from->sub) && !readOnly(to->sub)))
            return {};
        result.addsConst |= readOnly(to->sub) && !readOnly(from->sub);
        if (from->name == to->name)
            result.grade = Grade::exact;
        else if (!unit.base(unit.memberClass(to), unit.memberClass(from)))
            return {};
        return result;
    }
    if (from->tag == Tag::Record && to->sub->tag == Tag::Function && unit.record(from).lambda &&
        unit.record(from).fields.empty()) {
        result.grade = Grade::user;
        return result;
    }
    if (!from->pointer()) return {};
    auto cv = qualification(t, from->sub, to->sub);
    if (!cv.safe) return {};
    result.addsConst |= readOnly(to->sub) && !readOnly(from->sub);
    if (cv.similar) {
        result.addsConst |= from != to;
        result.grade = Grade::exact;
    } else if (!unit.base(from->sub, to->sub) &&
               (t.plain(to->sub) != t.unit || from->sub->tag == Tag::Function))
        return {};
    return result;
}

std::optional<Rank> rank(Unit& unit, ArgumentType arg, Ty parameter);

// A single initializer can initialize the first base or field. It need
// not be implicitly convertible to the whole class. Check its shape
// without evaluating it or executing default member initializers.
bool startsAggregate(Unit& unit, const Record& record, const ArgumentType& item) {
    if (record.bases.empty() && record.fields.empty()) return false;
    for (std::size_t i = record.bases.empty() ? 1 : 0; i < record.fields.size(); ++i) {
        const auto& var = record.fields[i].var;
        if (var.type->reference() && !var.init) return false;
    }
    auto first = record.bases.empty() ? record.fields.front().var.type : record.bases.front().type;
    if (first->tag == Tag::Array && !item.elements) {
        // A character string initializes the array as a whole. Other
        // braceless initializers start with element zero.
        if (item.type->tag == Tag::Array && unit.types.plain(first->sub) == unit.types.character &&
            unit.types.plain(item.type->sub) == unit.types.character)
            return item.type->count <= first->count;
        first = first->sub;
    }
    return rank(unit, item, first).has_value();
}

// A braced sequence targeting an array or initializer_list ranks by its
// worst element conversion. Narrowing is checked during initialization,
// after overload resolution (it must not silently pick another overload).
std::optional<Rank> rankList(Unit& unit, std::span<const ArgumentType> items, Ty parameter) {
    auto target = parameter->reference() ? parameter->sub : parameter;
    Rank result{Grade::exact, target, parameter->reference(), parameter->tag == Tag::RReference};
    auto element = listElement(unit, target);
    result.initializerList = element != nullptr;
    if (target->tag == Tag::Array) {
        if (!target->count || items.size() > target->count) return {};
        element = target->sub;
    }
    if (!element && items.size() == 1) {
        const auto& item = items.front();
        // Existing objects of the same or derived type can bind directly.
        if (target->tag != Tag::Record || unit.base(item.type, target)) return rank(unit, item, parameter);
        const auto& record = unit.record(target);
        if (!record.aggregate()) return rank(unit, item, parameter);
        if (!startsAggregate(unit, record, item)) return {};
    }
    if (parameter->tag == Tag::Reference && !readOnly(target)) return {};
    if (!element) {
        if (target->tag == Tag::Record)
            result.grade = Grade::user;
        else if (!items.empty())
            return {};
        return result;
    }
    for (const auto& item : items) {
        auto step = rank(unit, item, element);
        if (!step) return {};
        result.grade = std::max(result.grade, step->grade);
    }
    return result;
}

std::optional<Rank> rank(Unit& unit, ArgumentType arg, Ty parameter) {
    if (arg.elements) return rankList(unit, *arg.elements, parameter);
    if (auto step = standardRank(unit, arg, parameter)) return step;
    Ty target = parameter->reference() ? parameter->sub : parameter;
    if (!target->object() && arg.type->tag == Tag::Record) {
        auto fn = conversionOperator(unit, arg, parameter, false);
        if (!fn) return {};
        auto type = fn->type->sub;
        auto step = standardRank(unit, {type->reference() ? type->sub : type, type->tag == Tag::Reference},
                                 parameter);
        step->conversion = fn;
        step->trailing = std::exchange(step->grade, Grade::user);
        return step;
    }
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
    if (a.initializerList != b.initializerList) return a.initializerList ? -1 : 1;
    if (a.grade != b.grade) return a.grade < b.grade ? -1 : 1;
    if (a.target->tag == Tag::Array && b.target->tag == Tag::Array && a.target->count != b.target->count &&
        unit.types.plain(a.target->sub) == unit.types.plain(b.target->sub))
        return a.target->count < b.target->count ? -1 : 1;
    if (a.grade == Grade::user) {
        if (!a.conversion || a.conversion != b.conversion) return 0;
        auto first = a, second = b;
        first.grade = first.trailing;
        second.grade = second.trailing;
        return compare(unit, first, second);
    }
    if (a.reference && b.reference && a.rvalueBinding != b.rvalueBinding) {
        // Function expressions are always lvalues, even through F&&.
        if (a.target->tag == Tag::Function && b.target->tag == Tag::Function) return a.rvalueBinding ? 1 : -1;
        return a.rvalueBinding ? -1 : 1;
    }
    if (a.reference == b.reference && a.addsConst != b.addsConst && a.grade == Grade::exact)
        return a.addsConst ? 1 : -1;
    if (a.grade == Grade::conversion) {
        Ty first = a.target, second = b.target;
        if (first->memberPointer() && second->memberPointer() && first->name != second->name) {
            // Member pointers convert from a base to a derived class, so
            // the less derived of two viable destinations is nearer.
            auto x = unit.memberClass(first), y = unit.memberClass(second);
            if (unit.base(x, y)) return 1;
            if (unit.base(y, x)) return -1;
        }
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

// The implicit object can only bind directly. An unqualified method accepts
// both categories even when non-const. A const & method binds rvalues too.
struct ObjectRank {
    bool addsConst;
    RefQualifier ref;
};

std::optional<ObjectRank> bindObject(ArgumentType object, RefQualifier ref, bool isConst) {
    if (object.type->readOnly && !isConst) return {};
    if (ref == RefQualifier::lvalue && !object.lvalue && !isConst) return {};
    if (ref == RefQualifier::rvalue && object.lvalue) return {};
    return ObjectRank{isConst && !object.type->readOnly, ref};
}

int compare(ObjectRank a, ObjectRank b) {
    // Prefer && to const & on a temporary, but never penalize a member
    // without a ref-qualifier merely for binding an rvalue.
    if (a.ref != b.ref && a.ref != RefQualifier::none && b.ref != RefQualifier::none)
        return a.ref == RefQualifier::rvalue ? -1 : 1;
    return int(a.addsConst) - int(b.addsConst);
}

struct Candidate {
    Function* fn;
    std::vector<Rank> ranks;
    // Static functions do not participate in implicit object ranking.
    std::optional<ObjectRank> object{};
};

// A lower sum is insufficient: a candidate must not lose on any argument.
// If no argument distinguishes the functions, prefer a non-template.
bool better(Unit& unit, const Candidate& a, const Candidate& b) {
    bool wins = false;
    if (a.object && b.object) {
        int order = compare(*a.object, *b.object);
        if (order > 0) return false;
        wins = order < 0;
    }
    for (std::size_t i = 0; i < a.ranks.size(); ++i) {
        int order = compare(unit, a.ranks[i], b.ranks[i]);
        if (order > 0) return false;
        wins |= order < 0;
    }
    if (wins) return true;
    if (a.object || b.object) {
        // A non-generic closure also uses lazy code generation, but it is
        // an ordinary overload. Its lack of captures can elide the VM 'this'.
        if (bool(a.fn->origin) != bool(b.fn->origin)) return !a.fn->origin;
        return a.fn->origin && orderPatterns(*a.fn->origin, *b.fn->origin, a.ranks.size(), true) < 0;
    }
    return preferredTemplate(*a.fn, *b.fn, a.ranks.size());
}

} // namespace

bool canPass(Unit& unit, ArgumentType arg, Ty parameter) {
    return rank(unit, arg, parameter).has_value();
}

Function* conversionOperator(Unit& unit, ArgumentType object, Ty to, bool allowExplicit, const Token* at) {
    Ty from = object.type;
    // A derived declaration hides conversions to the same type, but not
    // other inherited conversions. Process each inheritance path separately.
    struct Match {
        Function* function;
        ObjectRank receiver;
        Rank trailing;
    };
    std::vector<Match> matches;
    std::vector<Ty> hidden;
    auto visit = [&](auto&& recurse, Ty current) -> void {
        auto& record = unit.record(current);
        auto inherited = hidden.size();
        for (auto fn : record.methods) {
            if (fn->special != Special::conversion) continue;
            auto result = fn->type->sub;
            auto type = result->reference() ? result->sub : result;
            if (type->object() || type->tag == Tag::Void) continue;
            if (std::find(hidden.begin(), hidden.begin() + inherited, result) != hidden.begin() + inherited)
                continue;
            hidden.push_back(result);
            bool constant = fn->parameters.front().type->sub->readOnly;
            auto receiver = bindObject(object, fn->refQualifier, constant);
            if (!receiver || (!allowExplicit && fn->flags.explicit_)) continue;
            Rank after;
            if (to) {
                auto step = standardRank(unit, {type, result->tag == Tag::Reference}, to);
                if (!step || step->grade == Grade::user) continue;
                if (fn->flags.explicit_ && step->grade != Grade::exact) continue;
                after = *step;
            }
            matches.push_back({fn, *receiver, after});
        }
        for (auto b : record.bases)
            recurse(recurse, b.type);
        hidden.resize(inherited);
    };
    if (from->tag == Tag::Record) visit(visit, from);
    auto prefer = [&](const Match& a, const Match& b) {
        if (int order = compare(a.receiver, b.receiver)) return order < 0;
        return to && compare(unit, a.trailing, b.trailing) < 0;
    };
    if (!matches.empty()) {
        auto best = &matches.front();
        for (auto& c : matches)
            if (prefer(c, *best)) best = &c;
        for (auto& c : matches) {
            if (&c == best || prefer(*best, c)) continue;
            if (at) fail(*at, "ambiguous conversion from '" + describe(from) + "'");
            return nullptr;
        }
        return best->function;
    }
    if (at) {
        auto message = "no matching conversion from '" + describe(from) + "'";
        if (to) message += " to '" + describe(to) + "'";
        fail(*at, message);
    }
    return nullptr;
}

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

namespace {
// Ranking considers private and deleted conversions. Only after overload
// resolution do these make the selected expression ill-formed. Keep this
// separate from viability so a worse overload never wins by accident.
struct Initialization {
    Unit& unit;
    const Function* active;
    Ty context;

    bool usable(const Function& fn) const {
        return !fn.flags.deleted && unit.accessible(fn.owner, fn.flags.access, active, context);
    }

    bool path(Ty from, Ty to) const {
        if (from->tag == Tag::Record && to->tag == Tag::Record) {
            auto base = unit.base(from, to);
            return base && unit.accessibleBase(from, *base, active, context);
        }
        if (from->memberPointer() && to->memberPointer())
            return path(unit.memberClass(to), unit.memberClass(from));
        if (to->pointer() && (from->pointer() || from->tag == Tag::Array) && from->sub->tag == Tag::Record &&
            to->sub->tag == Tag::Record)
            return path(from->sub, to->sub);
        return true;
    }

    // Implicit copy and move need usable special members on every base
    // and field. A declared body owns its own initialization decisions.
    bool copy(const Record& r, ArgumentType arg, bool direct = false) const {
        bool declared = false, moveAssigned = false;
        bool suppressMove = r.destructor && !r.implicitDestructor;
        for (auto fn : r.methods) {
            if (fn->parameters.size() < 2 || fn->origin) continue;
            bool ctor = fn->special == Special::constructor;
            if (!ctor && !fn->name.text.ends_with("::operator=")) continue;
            if (fn->parameters.size() > 2 && !defaultArgument(unit, *fn, 2)) continue;
            auto p = fn->parameters[1].type;
            if (!p->reference() || unit.types.plain(p->sub) != r.type) continue;
            suppressMove = true;
            declared |= ctor;
            moveAssigned |= !ctor && p->tag == Tag::RReference;
        }
        const Function* selected = nullptr;
        if (declared) {
            selected = constructor(r, arg, direct);
            if (!selected) return false;
            if (!selected->flags.defaulted) return true;
            auto p = selected->parameters[1].type;
            arg = {p->sub, p->tag == Tag::Reference};
        } else if (moveAssigned) {
            return false;
        } else if (suppressMove) {
            arg = {unit.types.qualified(r.type), true};
        }
        Initialization inner{unit, selected, r.type};
        auto member = [&](Ty type) {
            while (type->tag == Tag::Array)
                type = type->sub;
            if (type->tag == Tag::RReference) return !arg.lvalue && !readOnly(arg.type);
            if (type->tag != Tag::Record) return true;
            auto& record = unit.record(type);
            return destructible(unit, record.type, inner.active, inner.context) &&
                   inner.copy(record,
                              {unit.types.qualified(type, readOnly(arg.type) || readOnly(type)), arg.lvalue});
        };
        for (auto b : r.bases)
            if (!member(b.type)) return false;
        for (auto& field : r.fields)
            if (!member(field.var.type)) return false;
        return true;
    }

    const Function* constructor(const Record& rec, ArgumentType arg, bool direct = false) const {
        auto candidates = conversionConstructors(unit, arg, rec.type);
        if (!direct) std::erase_if(candidates, [](auto fn) { return fn->flags.explicit_; });
        if (candidates.empty()) return nullptr;
        try {
            auto& chosen = chooseOverload(unit, rec.name, candidates, {&arg, 1}, {rec.type, true}, true);
            auto p = chosen.parameters[1].type;
            if (!usable(chosen) || !path(arg.type, p->reference() ? p->sub : p)) return nullptr;
            return &chosen;
        } catch (const SubstitutionFailure&) {
            return nullptr;
        }
    }
};
} // namespace

bool destructible(Unit& unit, Ty type, const Function* active, Ty context) {
    while (type->tag == Tag::Array) {
        if (!type->count) return false;
        type = type->sub;
    }
    if (type->tag == Tag::Void || type->tag == Tag::Function) return false;
    if (type->tag != Tag::Record) return true;
    auto& rec = unit.record(type);
    if (!rec.size) return false;
    for (auto fn : rec.methods) {
        if (fn->special != Special::destructor) continue;
        if (fn->flags.deleted || !unit.accessible(rec.type, fn->flags.access, active, context)) return false;
        if (!fn->flags.defaulted && !rec.implicitDestructor) return true;
    }
    // Access for an implicitly generated destructor belongs to its owner.
    for (auto b : rec.bases)
        if (!destructible(unit, b.type, nullptr, rec.type)) return false;
    for (auto& f : rec.fields)
        if (!destructible(unit, f.var.type, nullptr, rec.type)) return false;
    return true;
}

bool validArgument(Unit& unit, ArgumentType arg, Ty parameter, bool prvalue, const Function* active,
                   Ty context, bool directCopy) {
    auto step = rank(unit, arg, parameter);
    if (!step) return false;
    if (arg.elements) return true; // list shapes are handled during ranking
    auto to = parameter->reference() ? parameter->sub : parameter;
    Initialization check{unit, active, context};
    if (auto fn = step->conversion) {
        auto result = fn->type->sub;
        return check.usable(*fn) && check.path(arg.type, fn->owner) &&
               check.path(result->reference() ? result->sub : result, to);
    }
    if (to->functionPointer() && arg.type->tag == Tag::Record && unit.record(arg.type).lambda)
        return validClosureConversion(unit, arg.type, to, active, context);
    if (to->tag != Tag::Record) return check.path(arg.type, to);
    auto& rec = unit.record(to);
    bool direct = unit.base(arg.type, to).has_value();
    if (direct && !check.path(arg.type, to)) return false;
    if (direct && parameter->reference()) return true;
    if (rec.abstract() || !destructible(unit, rec.type, active, context)) return false;
    if (!direct) return check.constructor(rec, arg) != nullptr;
    // Guaranteed elision is different from moving out of a T&&.
    if (prvalue && unit.types.plain(arg.type) == rec.type) return true;
    return check.copy(rec, arg, directCopy);
}

E defaultArgument(const Unit& unit, const Function& fn, std::size_t index) {
    if (auto init = fn.parameters[index].init) return init;
    // During parsing the forward declaration and definition may not have
    // been merged yet.
    for (auto& decl : unit.functions)
        if (decl.sameDeclaration(fn) && decl.parameters[index].init) return decl.parameters[index].init;
    return nullptr;
}

namespace {
std::optional<bool> memberConst(Unit& unit, const Function& fn) {
    if (fn.method()) return fn.parameters[0].type->sub->readOnly;
    if (fn.owner)
        if (auto lambda = unit.record(fn.owner).lambda) return !lambda->mutable_;
    return {};
}

Function& resolveOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                          std::span<const ArgumentType> args, ArgumentType receiver, bool substituting) {
    std::vector<Candidate> viable;
    for (auto fn : candidates) {
        // The hidden this pointer is never a source argument. For a
        // qualified call without an object, rank the explicit arguments
        // first; a selected instance method then needs a receiver.
        const std::size_t skip = fn->method();
        if (fn->parameters.size() < args.size() + skip) continue;
        bool complete = true;
        for (auto i = args.size() + skip; i < fn->parameters.size(); ++i)
            if (!defaultArgument(unit, *fn, i)) complete = false;
        if (!complete) continue;
        Candidate candidate{fn, {}};
        if (receiver.type) {
            // using makes each imported overload bind to the derived object.
            if (auto isConst = memberConst(unit, *fn)) {
                candidate.object = bindObject(receiver, fn->refQualifier, *isConst);
                if (!candidate.object) continue;
            }
        }
        for (std::size_t i = 0; i < args.size(); ++i) {
            auto step = rank(unit, args[i], fn->parameters[i + skip].type);
            if (!step) break;
            candidate.ranks.push_back(*step);
        }
        if (candidate.ranks.size() != args.size()) continue;
        auto prior = std::ranges::find_if(viable, [&](auto& c) { return c.fn->sameDeclaration(*fn); });
        if (prior == viable.end())
            viable.push_back(std::move(candidate));
        else if (fn->body)
            prior->fn = fn;
    }
    if (viable.empty()) rejectOperand(substituting, name, "no matching call to '" + name.text + "'");
    auto* best = &viable.front();
    for (auto& candidate : viable)
        if (better(unit, candidate, *best)) best = &candidate;
    for (auto& candidate : viable)
        if (&candidate != best && !better(unit, *best, candidate))
            rejectOperand(substituting, name, "ambiguous call to '" + name.text + "'");
    if (best->fn->method() && !receiver.type)
        rejectOperand(substituting, name, "non-static member function requires an object");
    return *best->fn;
}

bool hides(Unit& unit, const Function& derived, const Function& inherited) {
    if (bool(derived.origin) != bool(inherited.origin) || derived.refQualifier != inherited.refQualifier)
        return false;
    auto a = std::span(derived.type->parameters).subspan(derived.method());
    auto b = std::span(inherited.type->parameters).subspan(inherited.method());
    return memberConst(unit, derived) == memberConst(unit, inherited) && std::ranges::equal(a, b);
}
} // namespace

Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args, ArgumentType receiver, bool substituting) {
    return resolveOverload(unit, name, candidates, args, receiver, substituting);
}

// Taking &f<Args...> without a target signature supplies no function
// arguments. All template parameters must be explicit, defaulted or packs.
std::vector<Function*> addressSpecializations(Unit& unit, const Token& name,
                                              const std::vector<TemplateArgument>& arguments,
                                              const ImportedFunctions* visible) {
    std::vector<Function*> result;
    for (auto& pattern : unit.functionTemplates.at(name.text)) {
        if (visible && !visible->templates.contains(&pattern)) continue;
        if (!pattern.variadic() && arguments.size() > pattern.fixed()) continue;
        bool available = true;
        for (std::size_t i = 0; i < arguments.size(); ++i)
            available &= pattern.parameter(i).accepts(arguments[i]);
        for (std::size_t i = arguments.size(); i < pattern.fixed(); ++i)
            available &= !pattern.parameters[i].fallback.empty();
        if (!available) continue;
        try {
            auto& instance = Parser::instantiate(unit, pattern, arguments, true);
            if (instance.function) result.push_back(instance.function);
        } catch (const SubstitutionFailure&) {
        }
    }
    return result;
}

std::vector<MemberChoice> memberCandidates(Unit& unit, Ty owner, const Token& name,
                                           std::span<const ArgumentType> args,
                                           const std::vector<TemplateArgument>* explicitArgs, bool deduce) {
    std::vector<ArgumentType> actual(args.begin(), args.end());
    std::vector<MemberChoice> group;
    auto collect = [&](auto&& visit, Ty type, std::optional<Access> visibility) -> void {
        auto& rec = unit.record(type);
        auto key = name;
        key.text = type->name + "::" + name.text;
        auto start = group.size();
        auto add = [&](Function* fn) {
            auto subobject = unit.base(owner, type);
            if (!subobject || subobject->offset == none) fail(name, "ambiguous base class");
            subobject->access = visibility.value_or(fn->flags.access);
            group.push_back({fn, *subobject});
        };
        if (!explicitArgs) {
            for (auto fn : rec.methods)
                if (fn->special == Special::ordinary && fn->name.text == key.text) add(fn);
            if (rec.lambda && !rec.lambda->generic && name.text == "operator()")
                add(&ordinaryClosureCall(unit, rec, name));
        }
        if (auto it = unit.functionTemplates.find(key.text); it != unit.functionTemplates.end()) {
            if (deduce) {
                auto instances = explicitArgs ? Parser::specialize(unit, key, *explicitArgs, actual)
                                              : Parser::specialize(unit, key, {}, actual);
                for (auto fn : instances)
                    add(fn);
            } else if (explicitArgs) {
                for (auto fn : addressSpecializations(unit, key, *explicitArgs))
                    add(fn);
            }
        }
        auto inherited = rec.usingMethods.find(name.text);
        if (inherited == rec.usingMethods.end()) return;
        auto end = group.size();
        for (auto from : inherited->second)
            visit(visit, from.type, visibility.value_or(from.access));
        // Declarations in this class hide matching base signatures. Keep
        // equal signatures imported from siblings so that a tie is diagnosed.
        auto hidden = [&](const MemberChoice& item) {
            for (auto i = start; i < end; ++i)
                if (hides(unit, *group[i].fn, *item.fn)) return true;
            return false;
        };
        group.erase(std::remove_if(group.begin() + end, group.end(), hidden), group.end());
    };
    collect(collect, owner, std::nullopt);
    return group;
}

MemberChoice chooseImported(Unit& unit, ArgumentType receiver, const Token& name,
                            std::span<const ArgumentType> args,
                            const std::vector<TemplateArgument>* explicitArgs,
                            const std::function<void()>& synchronize, bool substituting) {
    auto group = memberCandidates(unit, receiver.type, name, args, explicitArgs, true);
    if (synchronize) synchronize();
    std::vector<Function*> candidates;
    for (auto& item : group)
        candidates.push_back(item.fn);
    auto& winner = resolveOverload(unit, name, candidates, args, receiver, substituting);
    return *std::ranges::find(group, &winner, &MemberChoice::fn);
}
} // namespace advcc::cpp
