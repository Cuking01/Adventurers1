#include "explicit_object.hpp"
#include "comparison.hpp"
#include "overload.hpp"
#include "numeric.hpp"
#include "parser.hpp"
#include "union_members.hpp"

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
    Function* constructor{};
    bool listTemporary{};
    bool qualificationConversion{};
};

std::optional<Rank> standardRank(Unit& unit, ArgumentType arg, Ty parameter) {
    auto& t = unit.types;
    Ty from = arg.type, to = parameter;
    Rank result;
    if (parameter->reference()) {
        result.reference = true;
        result.rvalueBinding = parameter->tag == Tag::RReference;
        to = parameter->sub;
        const bool direct = referenceRelated(unit, from, to);
        if (result.rvalueBinding && arg.lvalue && direct && from->tag != Tag::Function) return {};
        if (!result.rvalueBinding && !readOnly(to) &&
            (!arg.lvalue || !direct || !qualification(t, from, to).safe))
            return {};
        if (direct && readOnly(from) && !readOnly(to)) return {};
        result.addsConst = readOnly(to) && !readOnly(from);
    }
    // A reference to an array or function binds directly. A reference
    // to a pointer can instead bind the temporary produced by decay.
    if (from->tag == Tag::Array && to->tag != Tag::Array) from = t.pointer(from->sub);
    if (from->tag == Tag::Function && to->tag != Tag::Function) from = t.pointer(from);
    from = t.plain(from);
    to = t.plain(to);
    result.target = to;
    if (from == to) return result;
    result.grade = Grade::conversion;
    if (unit.base(from, to)) return result;
    if (from->numeric() && to->numeric() && to->tag != Tag::Enum) {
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
        if (from->name == to->name) {
            result.grade = Grade::exact;
            result.qualificationConversion = from != to;
        } else if (!unit.base(unit.memberClass(to), unit.memberClass(from)))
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
        result.qualificationConversion = from != to;
        result.grade = Grade::exact;
    } else if (!unit.base(from->sub, to->sub) &&
               (t.plain(to->sub) != t.unit || from->sub->tag == Tag::Function))
        return {};
    return result;
}

std::optional<Rank> rank(Unit& unit, ArgumentType arg, Ty parameter);

// A braced sequence targeting an array or initializer_list ranks by its
// worst element conversion. Narrowing is checked during initialization,
// after overload resolution (it must not silently pick another overload).
std::optional<Rank> rankList(Unit& unit, const BracedElements& elements, Ty parameter) {
    const auto& items = *elements;
    auto target = parameter->reference() ? parameter->sub : parameter;
    Rank result{Grade::exact, target, parameter->reference(), parameter->tag == Tag::RReference};
    auto element = listElement(unit, target);
    result.initializerList = element != nullptr;
    if (target->tag == Tag::Array) {
        if (parameter->reference() && items.size() == 1 && items.front().designator.empty() &&
            referenceRelated(unit, items.front().type, target))
            return rank(unit, items.front(), parameter);
        if (!target->count || items.size() > target->count) return {};
        element = target->sub;
    }
    if (!element && items.size() == 1 && items.front().designator.empty()) {
        const auto& item = items.front();
        // Existing objects of the same or derived type can bind directly.
        if (target->tag != Tag::Record || unit.base(item.type, target)) return rank(unit, item, parameter);
    }
    if (parameter->tag == Tag::Reference && !readOnly(target)) return {};
    result.addsConst = result.reference && readOnly(target);
    if (!element) {
        if (target->tag == Tag::Record) {
            if (!acceptsList(unit, unit.record(target), elements)) return {};
            result.grade = Grade::user;
            result.listTemporary = true;
        } else if (!items.empty())
            return {};
        return result;
    }
    for (const auto& item : items) {
        if (!item.designator.empty()) return {};
        auto step = rank(unit, item, element);
        if (!step) return {};
        result.grade = std::max(result.grade, step->grade);
    }
    return result;
}

std::optional<Rank> rank(Unit& unit, ArgumentType arg, Ty parameter) {
    if (arg.elements) return rankList(unit, arg.elements, parameter);
    if (auto step = standardRank(unit, arg, parameter)) return step;
    Ty target = parameter->reference() ? parameter->sub : parameter;
    Function* fn = nullptr;
    if (target->tag == Tag::Record && !unit.base(arg.type, target))
        fn = recordConversion(unit, arg, parameter, false);
    else if (!target->object() && arg.type->tag == Tag::Record)
        fn = conversionOperator(unit, arg, parameter, false);
    if (!fn) return {};
    if (fn->special == Special::constructor) {
        Rank result{Grade::user, target, parameter->reference(), parameter->tag == Tag::RReference};
        result.constructor = fn;
        result.addsConst = result.reference && readOnly(target);
        return result;
    }
    auto type = fn->type->sub;
    auto step =
        standardRank(unit, {type->reference() ? type->sub : type, type->tag == Tag::Reference}, parameter);
    step->conversion = fn;
    step->trailing = std::exchange(step->grade, Grade::user);
    return step;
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
        // A braced argument can construct the same temporary for T&& and
        // const T&, even if the class is an aggregate with no constructor.
        // Distinct list targets still tie on the user-defined conversion.
        bool sameList =
            a.listTemporary && b.listTemporary && unit.types.plain(a.target) == unit.types.plain(b.target);
        bool sameConstructor = a.constructor && a.constructor == b.constructor;
        if (!sameList && !sameConstructor && (!a.conversion || a.conversion != b.conversion)) return 0;
        auto first = a, second = b;
        first.grade = first.trailing;
        second.grade = second.trailing;
        return compare(unit, first, second);
    }
    // Binding a mutable array to const T(&)[N] is direct. Decaying that
    // array to T* and then qualifying the pointee takes an extra conversion.
    if (a.grade == Grade::exact && a.qualificationConversion != b.qualificationConversion)
        return a.qualificationConversion ? 1 : -1;
    // The const on a reference's pointer slot is separate from the
    // qualification of its pointee. Prefer the smaller change across all
    // pointer levels, also after a derived-to-base or void* conversion.
    if ((a.target->pointer() && b.target->pointer()) ||
        (a.target->memberPointer() && b.target->memberPointer() && a.target->name == b.target->name)) {
        auto first = a.target->sub, second = b.target->sub;
        if (first != second) {
            auto forward = qualification(unit.types, first, second);
            if (forward.similar && forward.safe != qualification(unit.types, second, first).safe)
                return forward.safe ? -1 : 1;
        }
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
        // Prefer the less qualified destination when converting to the
        // same base, including erasure to void* versus const void*.
        // Unrelated bases and null-pointer conversions still tie.
        if ((first->tag == Tag::Record || first->tag == Tag::Void) &&
            unit.types.plain(first) == unit.types.plain(second) && a.reference == b.reference &&
            a.addsConst != b.addsConst)
            return a.addsConst ? 1 : -1;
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
    Ty operatorOwner{};
    Rewrite rewrite = Rewrite::none;
    bool reversed() const { return rewrite == Rewrite::reversed; }
};

// A lower sum is insufficient: a candidate must not lose on any argument.
// If no argument distinguishes the functions, prefer a non-template.
bool better(Unit& unit, const Candidate& a, const Candidate& b) {
    bool operators = a.operatorOwner || b.operatorOwner;
    bool wins = false;
    bool sameObject =
        a.object && b.object && a.reversed() == b.reversed() && a.operatorOwner == b.operatorOwner;
    if (sameObject) {
        int order = compare(*a.object, *b.object);
        if (order > 0) return false;
        wins = order < 0;
    }
    for (std::size_t i = 0; i < a.ranks.size(); ++i) {
        auto left = a.ranks[i], right = b.ranks[i];
        if (operators) {
            if (sameObject && i == a.reversed()) continue; // already compared above
            // An unqualified member accepts a temporary without gaining
            // the rvalue preference of an explicitly &&-qualified one.
            if (a.object && i == a.reversed() && a.object->ref == RefQualifier::none)
                left.rvalueBinding = right.rvalueBinding;
            if (b.object && i == b.reversed() && b.object->ref == RefQualifier::none)
                right.rvalueBinding = left.rvalueBinding;
        }
        int order = compare(unit, left, right);
        if (order > 0) return false;
        wins |= order < 0;
    }
    if (wins) return true;
    auto preferred = [&](const Candidate& x, const Candidate& y) {
        if (x.reversed() != y.reversed() && x.fn->origin && y.fn->origin)
            return orderReversedPatterns(unit, x.operatorOwner, *x.fn, y.operatorOwner, *y.fn) < 0;
        if (x.object || y.object) {
            // A non-generic closure also uses lazy code generation, but it is
            // an ordinary overload. Its lack of captures can elide the VM 'this'.
            if (bool(x.fn->origin) != bool(y.fn->origin)) return !x.fn->origin;
            if (!x.fn->origin) return preferredMember(*x.fn, *y.fn);
            if (operators && bool(x.object) != bool(y.object)) {
                if (x.object)
                    return orderOperatorPatterns(unit, x.operatorOwner, *x.fn, *y.fn, x.ranks.size()) < 0;
                return orderOperatorPatterns(unit, y.operatorOwner, *y.fn, *x.fn, x.ranks.size()) > 0;
            }
            return orderPatterns(*x.fn->origin, *y.fn->origin, x.ranks.size() - operators, true) < 0;
        }
        if (!x.fn->origin && !y.fn->origin) return preferredMember(*x.fn, *y.fn);
        return preferredTemplate(*x.fn, *y.fn, x.ranks.size());
    };
    if (preferred(a, b)) return true;
    // After normal overload tie-breaks, prefer the written operator, then
    // a forward rewrite over a reversed one. Never compensate for a worse
    // conversion on either operand.
    return a.rewrite < b.rewrite && !preferred(b, a);
}

} // namespace

Ty compositePointer(Unit& unit, const Token& at, ArgumentType a, ArgumentType b, bool substituting,
                    const Function* active, Ty context) {
    const bool ordered = at.text == "<" || at.text == ">" || at.text == "<=" || at.text == ">=";
    const bool member = a.type->memberPointer() || b.type->memberPointer();
    auto valid = [&](ArgumentType x) {
        if (ordered) return !member && x.type->pointer();
        if (x.nullConstant || x.type == unit.types.null) return true;
        return member ? x.type->memberPointer() : x.type->pointer();
    };
    if (!valid(a) || !valid(b)) {
        if (at.text == "?") rejectOperand(substituting, at, "incompatible conditional operands");
        rejectOperand(substituting, at, "invalid pointer operands for '" + at.text + "'");
    }
    // Only the immediate operand type check can discard a candidate.
    // No operand is evaluated here.
    try {
        auto type = member ? unit.commonMember(a.type, b.type, at) : commonPointer(unit, a.type, b.type, at);
        // Code generation converts each operand later. In a type-only
        // requirement, check inaccessible or ambiguous bases here too.
        if (substituting && type != unit.types.null &&
            (!validArgument(unit, a, type, false, active, context) ||
             !validArgument(unit, b, type, false, active, context)))
            rejectOperand(true, at, "invalid composite pointer conversion");
        return type;
    } catch (const Error& error) {
        if (substituting) throw SubstitutionFailure(error.location, error.what());
        throw;
    }
}

bool canPass(Unit& unit, ArgumentType arg, Ty parameter) {
    return rank(unit, arg, parameter).has_value();
}

namespace {
struct OperatorChoice {
    Function* fn{};
    bool ambiguous{};
};

OperatorChoice matchOperator(Unit& unit, ArgumentType object, Ty to, bool allowExplicit, bool named = false) {
    Ty from = object.type;
    auto target = to && to->reference() ? to->sub : to;
    const bool recordResult = target && target->tag == Tag::Record;
    // A derived declaration hides conversions to the same type, but not
    // other inherited conversions. Process each inheritance path separately.
    struct Match {
        Function* function;
        ObjectRank receiver;
        Rank trailing;
    };
    std::vector<Match> matches;
    std::vector<Function*> hidden;
    auto visit = [&](auto&& recurse, Ty current) -> void {
        auto& record = unit.record(current);
        auto inherited = hidden.size();
        auto consider = [&](Function* fn) {
            if (fn->special != Special::conversion) return;
            auto result = fn->type->sub;
            auto type = result->reference() ? result->sub : result;
            if (named && result != to) return;
            if ((!named && type->tag == Tag::Void) || type->tag == Tag::Array ||
                (type->tag == Tag::Record) != recordResult)
                return;
            // Hiding applies to declarations, not a coincidence between
            // a base's operator int() and a derived operator T() instantiated for int.
            auto hides = [&](const Function* derived) {
                if (derived->type->sub != result) return false;
                if (!fn->origin || !derived->origin) return fn->origin == derived->origin;
                return sameTemplateParameters(*derived->origin, *fn->origin);
            };
            if (std::any_of(hidden.begin(), hidden.begin() + inherited, hides)) return;
            hidden.push_back(fn);
            bool constant = fn->parameters.front().type->sub->readOnly;
            auto receiver = bindObject(object, fn->refQualifier, constant);
            if (!receiver || (!allowExplicit && fn->flags.explicit_)) return;
            Rank after;
            if (to && !named) {
                auto step = standardRank(unit, {type, result->tag == Tag::Reference}, to);
                if (!step || step->grade == Grade::user) return;
                if ((fn->flags.explicit_ || fn->origin) && step->grade != Grade::exact) return;
                after = *step;
            }
            matches.push_back({fn, *receiver, after});
        };
        for (auto fn : record.methods)
            consider(fn);
        if (target && (named || target->tag != Tag::Void) && target->tag != Tag::Array &&
            target->tag != Tag::Function && unit.memberTemplateNames.contains(conversionTemplate)) {
            auto name = record.name;
            name.text = record.type->name + "::" + conversionTemplate;
            if (unit.functionTemplates.contains(name.text))
                for (auto fn : Parser::specialize(unit, name, {}, {{named ? to : target, false}}))
                    consider(fn);
        }
        for (auto b : record.bases)
            recurse(recurse, b.type);
        hidden.resize(inherited);
    };
    if (from->tag == Tag::Record) visit(visit, from);
    // A reference binds to a compatible lvalue before considering
    // temporary materialization. Qualifiers decide viability here, not
    // a preference between two distinct reference conversion functions.
    if (to && to->tag == Tag::Reference && !named) {
        auto alias = [&](const Match& m) {
            auto type = m.function->type->sub;
            return type->tag == Tag::Reference &&
                   (unit.types.plain(type->sub) == unit.types.plain(target) || unit.base(type->sub, target));
        };
        if (std::ranges::any_of(matches, alias)) {
            std::erase_if(matches, [&](const auto& m) { return !alias(m); });
            for (auto& m : matches)
                m.trailing.addsConst = false;
        }
    }
    auto prefer = [&](const Match& a, const Match& b) {
        if (int order = compare(a.receiver, b.receiver)) return order < 0;
        if (to && !named)
            if (int order = compare(unit, a.trailing, b.trailing)) return order < 0;
        auto first = a.function->origin, second = b.function->origin;
        if (bool(first) != bool(second)) return !first;
        return first && orderPatterns(*first, *second, 1, true) < 0;
    };
    if (!matches.empty()) {
        auto best = &matches.front();
        for (auto& c : matches)
            if (prefer(c, *best)) best = &c;
        for (auto& c : matches) {
            if (&c == best || prefer(*best, c)) continue;
            return {nullptr, true};
        }
        return {best->function};
    }
    return {};
}
} // namespace

Function& namedConversion(Unit& unit, ArgumentType from, Ty to, const Token& at, bool substituting) {
    auto result = matchOperator(unit, from, to, true, true);
    if (!result.fn)
        rejectOperand(substituting, at,
                      std::string(result.ambiguous ? "ambiguous" : "no matching") +
                          " conversion function 'operator " + describe(to) + "'");
    return *result.fn;
}

Function* conversionOperator(Unit& unit, ArgumentType object, Ty to, bool allowExplicit, const Token* at) {
    auto result = matchOperator(unit, object, to, allowExplicit);
    if (result.fn) return result.fn;
    if (at) {
        if (result.ambiguous) fail(*at, "ambiguous conversion from '" + describe(object.type) + "'");
        auto message = "no matching conversion from '" + describe(object.type) + "'";
        if (to)
            message += " to '" + describe(to) + "'";
        else if (comparisonOperator(at->text)) {
            // The scalar fallback is attempted after the direct and
            // rewritten candidates for a comparison have both failed.
            auto op = at->text.starts_with("operator") ? at->text : "operator" + at->text;
            message = "no matching call to '" + op + "' and " + message + " for a built-in comparison";
        }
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
// An implicit copy takes a mutable reference if any class subobject
// only declares a mutable copy. Walk distinct types, not array elements.
bool constCopySource(Unit& unit, const Record& root, bool assignment) {
    std::vector<const Record*> todo{&root};
    std::set<Ty> seen;
    auto add = [&](Ty type) {
        while (type->tag == Tag::Array)
            type = type->sub;
        if (type->tag == Tag::Record && seen.insert(type).second) todo.push_back(&unit.record(type));
    };
    while (!todo.empty()) {
        auto rec = todo.back();
        todo.pop_back();
        if (rec != &root) {
            bool declared = false, acceptsConst = false;
            for (auto fn : rec->methods) {
                if (fn->origin || fn->parameters.size() < 2) continue;
                if (assignment ? !fn->name.text.ends_with("::operator=")
                               : fn->special != Special::constructor)
                    continue;
                auto p = fn->parameters[1].type;
                if (p->tag == Tag::RReference || (!assignment && !p->reference())) continue;
                if (unit.types.plain(p->reference() ? p->sub : p) != rec->type) continue;
                if (fn->parameters.size() > 2 && !defaultArgument(unit, *fn, 2)) continue;
                declared = true;
                acceptsConst |= !p->reference() || readOnly(p->sub);
            }
            if (declared && !acceptsConst) return false;
            if (declared) continue;
        }
        for (auto base : rec->bases)
            add(base.type);
        for (auto& field : rec->fields)
            add(field.var.type);
    }
    return true;
}

// A defaulted move which would be deleted is omitted from the overload
// set. This is different from explicitly writing '= delete', which still
// competes. Probe the operation on each subobject, without instantiating
// the selected user-defined function bodies.
bool memberwiseAvailable(Unit& unit, const Record& rec, bool assignment, Ty parameter, const Function* active,
                         const Token& at, bool trivial = false) {
    // Only a trivial operation can be replaced by a representation copy
    // of a union whose active field is not known at run time.
    trivial |= rec.union_;
    if (trivial && rec.polymorphic) return false;
    if (rec.plainStorage && (!assignment || rec.assignableStorage)) return true;
    auto& t = unit.types;
    bool moving = parameter->tag == Tag::RReference;
    auto usable = [&](Ty type, bool mutableField = false) {
        while (type->tag == Tag::Array)
            type = type->sub;
        if (type->reference()) return !assignment && (moving || type->tag == Tag::Reference);
        if (type->tag != Tag::Record) return !assignment || !readOnly(type);
        if (!assignment && !destructible(unit, type, active, rec.type)) return false;
        const auto& nested = unit.record(type);
        auto from = t.qualified(type, readOnly(type) || (!mutableField && readOnly(parameter->sub)));
        ArgumentType arg{from, !moving};
        CopyChoice choice;
        try {
            choice = assignment ? chooseAssignment(unit, nested, {type, true}, arg, at, true)
                                : chooseCopy(unit, nested, arg, at, true, true);
        } catch (const SubstitutionFailure&) {
            return false;
        }
        if (choice.deleted) return false;
        if (auto fn = choice.fn) {
            if (!unit.accessible(fn->original().owner, fn->flags.access, active, rec.type)) return false;
            if (!fn->flags.defaulted)
                return !trivial && validArgument(unit, arg, choice.parameter, false, active, rec.type);
        }
        // Nested unions were checked by chooseTransfer. A move of an
        // ordinary class was checked for availability but not triviality.
        return nested.union_ || (!trivial && choice.parameter->tag == Tag::RReference) ||
               memberwiseAvailable(unit, nested, assignment, choice.parameter, choice.fn, at, trivial);
    };
    for (auto b : rec.bases)
        if (!usable(b.type)) return false;
    for (auto& f : rec.fields)
        if (!usable(f.var.type, f.var.flags.mutable_)) return false;
    return true;
}

CopyChoice chooseTransfer(Unit& unit, const Record& rec, ArgumentType receiver, ArgumentType arg,
                          const Token& at, bool direct, bool substituting) {
    auto& t = unit.types;
    bool assignment = receiver.type != nullptr;
    if (assignment && rec.lambda && (rec.lambda->captureDefault || !rec.lambda->captures.empty()))
        rejectOperand(substituting, at, "assignment to a capturing lambda");
    auto name = at;
    name.text = rec.type->name + "::" + (assignment ? "operator=" : rec.name.text);
    std::vector<Function*> choices;
    bool declaredCopy = assignment ? rec.inactive.copyAssignment : rec.inactive.copyConstructor;
    bool declaredMove = rec.inactive.move;
    bool suppressMove = rec.inactive.copyConstructor || rec.inactive.copyAssignment || declaredMove ||
                        (rec.destructor && !rec.implicitDestructor);
    for (auto fn : rec.methods) {
        if (!fn->method() || fn->parameters.size() < 2) continue;
        if (assignment && fn->name.text == name.text) choices.push_back(fn);
        auto p = transferParameter(unit, *fn);
        if (!p) continue;
        bool ctor = fn->special == Special::constructor;
        suppressMove = true;
        declaredCopy |= ctor != assignment && p->tag != Tag::RReference;
        declaredMove |= p->tag == Tag::RReference;
    }

    if (!assignment) {
        receiver = {rec.type, true};
        choices = conversionConstructors(unit, arg, rec.type);
        std::erase_if(choices, [&](Function* fn) {
            // A constructor template never specializes into T(T).
            return (!direct && fn->flags.explicit_) || t.plain(fn->parameters[1].type) == rec.type;
        });
    } else if (unit.functionTemplates.contains(name.text)) {
        auto specializations = Parser::specialize(unit, name, {}, {arg});
        choices.insert(choices.end(), specializations.begin(), specializations.end());
    }
    bool converting = assignment && !unit.base(arg.type, rec.type);
    std::erase_if(choices, [&](Function* fn) {
        if (!fn->flags.defaulted || fn->flags.deleted) return false;
        auto p = fn->parameters[1].type;
        if (p->tag != Tag::RReference || t.plain(p->sub) != rec.type) return false;
        if (!converting && !standardRank(unit, arg, p)) return false;
        return !memberwiseAvailable(unit, rec, assignment, p, fn, at);
    });
    auto finish = [&](Function* fn, Ty parameter, bool deleted) -> CopyChoice {
        if (rec.union_ && !deleted && (!fn || fn->flags.defaulted) &&
            !trivialUnionTransfer(unit, rec, assignment, parameter, fn, at))
            return {nullptr, parameter, true};
        return {fn, parameter, deleted};
    };
    Function implicit{}, convertedMove{};
    if (!declaredCopy) {
        // For a mutable xvalue an implicit T(T&&) always beats T(const T&).
        // Only that better implicit candidate needs to enter the ranking.
        if (!suppressMove && (converting || (!arg.lvalue && !readOnly(arg.type))))
            suppressMove =
                !memberwiseAvailable(unit, rec, assignment, t.reference(rec.type, true), nullptr, at);
        bool move = !suppressMove && !converting && !arg.lvalue && !readOnly(arg.type);
        Ty param = t.reference(t.qualified(rec.type, !move && constCopySource(unit, rec, assignment)), move);
        if (!readOnly(receiver.type) && choices.empty() && standardRank(unit, arg, param))
            return finish(nullptr, param, declaredMove);
        auto add = [&](Function& fn, Ty source) {
            fn.owner = rec.type;
            fn.parameters = {{{}, t.pointer(rec.type)}, {{}, source}};
            fn.name.text = source->tag == Tag::RReference ? "$move" : "$copy";
            fn.flags.deleted = declaredMove;
            choices.push_back(&fn);
        };
        add(implicit, param);
        // A user conversion can yield either a reference or a temporary.
        // In that case the source expression alone cannot predict the binding.
        if (converting && !suppressMove) add(convertedMove, t.reference(rec.type, true));
    }
    auto& fn = chooseOverload(unit, name, choices, {&arg, 1}, receiver, substituting);
    // A user-defined assignment may take its operand by value. A defaulted
    // operation must bind a reference before inspecting its subobjects.
    auto param = fn.parameters[1].type;
    if (fn.flags.defaulted &&
        (fn.parameters.size() != 2 || !param->reference() || t.plain(param->sub) != rec.type))
        rejectOperand(substituting, at, "invalid defaulted member signature");
    return finish(&fn == &implicit || &fn == &convertedMove ? nullptr : &fn, param, fn.flags.deleted);
}
} // namespace

CopyChoice chooseCopy(Unit& unit, const Record& rec, ArgumentType arg, const Token& at, bool direct,
                      bool substituting) {
    return chooseTransfer(unit, rec, {}, arg, at, direct, substituting);
}

CopyChoice chooseAssignment(Unit& unit, const Record& rec, ArgumentType lhs, ArgumentType rhs,
                            const Token& at, bool substituting) {
    return chooseTransfer(unit, rec, lhs, rhs, at, false, substituting);
}

Function* recordConversion(Unit& unit, ArgumentType from, Ty to, bool direct, const Token* at) {
    auto target = unit.types.plain(to->reference() ? to->sub : to);
    auto ambiguous = [&]() -> Function* {
        if (at)
            fail(*at,
                 "ambiguous conversion from '" + describe(from.type) + "' to '" + describe(target) + "'");
        return nullptr;
    };
    auto op = matchOperator(unit, from, to, direct);
    // Direct initialization can also select the copy constructor by
    // deducing a reference conversion from its parameter. The same two
    // conversion templates can remain ambiguous for copy initialization.
    if (op.ambiguous && direct && !to->reference() && unit.memberTemplateNames.contains(conversionTemplate)) {
        auto ref = unit.types.reference(unit.types.qualified(target, true));
        auto bound = matchOperator(unit, from, ref, false);
        if (bound.fn && bound.fn->origin && bound.fn->type->sub->tag == Tag::Reference) op = bound;
    }
    if (op.ambiguous) return ambiguous();
    // Direct reference binding to a conversion result preserves the
    // referred object's identity. A constructor can only make a temporary.
    if (to->reference() && op.fn && op.fn->type->sub->reference()) return op.fn;
    if (to->tag == Tag::Reference && !readOnly(to->sub)) {
        if (at) fail(*at, "cannot bind non-const reference to a converted temporary");
        return nullptr;
    }
    auto choices = conversionConstructors(unit, from, target);
    const bool hasConstructor = !choices.empty();
    if (!direct) std::erase_if(choices, [](auto fn) { return fn->flags.explicit_; });
    if (choices.empty()) {
        if (op.fn || !at) return op.fn;
        if (hasConstructor) fail(*at, "explicit constructor in copy initialization");
        fail(*at, "no converting constructor for '" + describe(target) + "'");
    }
    Function* ctor;
    try {
        ctor = &chooseOverload(unit, unit.record(target).name, choices, {&from, 1}, {target, true}, true);
    } catch (const SubstitutionFailure&) {
        return ambiguous();
    }
    if (!op.fn) return ctor;
    // Compare the constructor's first parameter with the conversion
    // function's implicit object parameter using the same source expression.
    auto object = op.fn->parameters.front().type->sub;
    auto ref = unit.types.reference(object, !from.lvalue && op.fn->refQualifier != RefQualifier::lvalue);
    auto receiver = standardRank(unit, from, ref);
    auto param = standardRank(unit, from, ctor->parameters[1].type);
    if (!receiver || !param) return ambiguous();
    // An unqualified member may receive an rvalue without gaining the
    // preference of an explicitly &&-qualified member.
    if (op.fn->refQualifier == RefQualifier::none) receiver->rvalueBinding = param->rvalueBinding;
    int order = compare(unit, *receiver, *param);
    if (order < 0) return op.fn;
    if (order > 0) return ctor;
    if (direct) return ctor;
    if (ctor->origin && !op.fn->origin) return op.fn;
    return ambiguous();
}

Ty classConditional(Unit& unit, const Token& at, ArgumentType a, bool ax, ArgumentType b, bool bx,
                    const Function* active, Ty context, bool substituting) {
    auto& t = unit.types;
    auto decay = [&](Ty type) {
        if (type->tag == Tag::Array) return t.pointer(type->sub);
        if (type->tag == Tag::Function) return t.pointer(type);
        return t.plain(type);
    };
    auto towards = [&](ArgumentType source, ArgumentType target, bool xvalue) -> Ty {
        // For a derived-to-base match keep the target's qualifiers, even
        // on a prvalue result. Only two directly compatible categories
        // preserve the base reference (a prvalue can materialize as T&&).
        if (unit.base(source.type, target.type)) {
            if (readOnly(source.type) && !readOnly(target.type)) return nullptr;
            if (xvalue ? !source.lvalue : target.lvalue && source.lvalue)
                return t.reference(target.type, xvalue);
            return target.type;
        }
        if (xvalue || target.lvalue) {
            auto ref = t.reference(target.type, xvalue);
            // Only direct bindings preserve the other operand's category.
            // Do not bind a const reference to a newly converted temporary.
            if (auto step = rank(unit, source, ref)) {
                if (auto fn = step->conversion) {
                    auto result = fn->type->sub;
                    if (result->tag == ref->tag &&
                        (sameReferenceSlot(t, result->sub, target.type) || unit.base(result->sub, target.type)))
                        return ref;
                }
            }
        }
        // Lvalue-to-rvalue conversion discards scalar qualifiers. A class
        // prvalue keeps them, including when the other arm uses operator T().
        auto type = target.type->tag == Tag::Record ? target.type : decay(target.type);
        return canPass(unit, source, type) ? type : nullptr;
    };
    auto left = towards(b, a, ax), right = towards(a, b, bx);
    if (left && right) rejectOperand(substituting, at, "ambiguous conditional conversion");
    if (left || right) {
        auto result = left ? left : right;
        auto source = left ? b : a;
        if (!validArgument(unit, source, result, !source.lvalue && !(left ? bx : ax), active, context)) {
            if (auto step = rank(unit, source, result);
                step && step->conversion && step->conversion->flags.deleted)
                rejectOperand(substituting, at, "use of deleted function");
            rejectOperand(substituting, at, "invalid conditional conversion");
        }
        return result;
    }

    // Otherwise try built-in scalar candidates. As for arithmetic operators,
    // require an unambiguous scalar conversion from each class.
    auto scalar = [&](ArgumentType arg) -> Ty {
        if (arg.type->tag != Tag::Record) return decay(arg.type);
        auto fn = conversionOperator(unit, arg, nullptr, false);
        if (!fn || fn->flags.deleted ||
            !unit.accessible(fn->original().owner, fn->flags.access, active, context))
            rejectOperand(substituting, at, "incompatible conditional operands");
        auto result = fn->type->sub;
        return decay(result->reference() ? result->sub : result);
    };
    auto x = scalar(a), y = scalar(b);
    if (x == y) return x;
    if (x->numeric() && y->numeric()) return common(t, x, y);
    if (x->memberPointer() || y->memberPointer() || x->pointer() || y->pointer())
        return compositePointer(unit, at, {x, false, a.nullConstant}, {y, false, b.nullConstant},
                                substituting, active, context);
    rejectOperand(substituting, at, "incompatible conditional operands");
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
        return !fn.flags.deleted && unit.accessible(fn.original().owner, fn.flags.access, active, context);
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
        CopyChoice choice;
        try {
            choice = chooseCopy(unit, r, arg, r.name, direct, true);
        } catch (const SubstitutionFailure&) {
            return false;
        }
        if (choice.deleted) return false;
        if (auto fn = choice.fn) {
            auto p = choice.parameter;
            if (!usable(*fn) || !path(arg.type, p->reference() ? p->sub : p)) return false;
            if (!fn->flags.defaulted) return true;
        }
        arg = {choice.parameter->sub, choice.parameter->tag == Tag::Reference};
        Initialization inner{unit, choice.fn, r.type};
        auto member = [&](Ty type, bool mutableField = false) {
            while (type->tag == Tag::Array)
                type = type->sub;
            if (type->tag == Tag::RReference) return !arg.lvalue && !readOnly(arg.type);
            if (type->tag != Tag::Record) return true;
            auto& record = unit.record(type);
            auto source = unit.types.qualified(type, (readOnly(arg.type) && !mutableField) || readOnly(type));
            return destructible(unit, record.type, inner.active, inner.context) &&
                   inner.copy(record, {source, arg.lvalue}, true);
        };
        for (auto b : r.bases)
            if (!member(b.type)) return false;
        for (auto& field : r.fields)
            if (!member(field.var.type, field.var.flags.mutable_)) return false;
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

bool implicitUnionLifetime(Unit& unit, Ty type, Ty context) {
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->tag != Tag::Record) return !type->reference();
    const auto& rec = unit.record(type);
    if (rec.polymorphic || rec.lambda) return false;
    if (rec.constructors && std::ranges::none_of(rec.methods, [&](const Function* fn) {
            return fn->special == Special::constructor && fn->parameters.size() == 1 &&
                   fn->flags.defaulted && !fn->flags.deleted &&
                   unit.accessible(rec.type, fn->flags.access, nullptr, context);
        }))
        return false;
    if (rec.union_ && !rec.fields.empty() &&
        std::ranges::all_of(rec.fields, [](const Field& f) { return readOnly(f.var.type); }))
        return false;
    for (auto base : rec.bases)
        if (!implicitUnionLifetime(unit, base.type, rec.type)) return false;
    for (auto& field : rec.fields) {
        auto member = field.var.type;
        // A variant need not initialize every const alternative. An
        // ordinary class would leave such a field uninitialized.
        if (field.var.init || (!rec.union_ && readOnly(member)) ||
            !implicitUnionLifetime(unit, member, rec.type))
            return false;
    }
    return true;
}

bool defaultUnionAvailable(Unit& unit, const Record& rec) {
    if (std::ranges::any_of(rec.fields, [](const Field& f) { return f.var.init; })) return true;
    if (rec.fields.empty()) return true;
    bool writable = false;
    for (auto& field : rec.fields) {
        writable |= !readOnly(field.var.type);
        if (!implicitUnionLifetime(unit, field.var.type, rec.type)) return false;
    }
    return writable;
}

bool trivialUnionDestructor(Unit& unit, const Record& rec) {
    if (rec.plainStorage) return true;
    if (rec.destructor)
        for (auto fn : rec.methods)
            if (fn->special == Special::destructor &&
                (!fn->flags.defaulted || fn->flags.deleted || fn->virtualSlot != none))
                return false;
    for (auto base : rec.bases)
        if (!trivialUnionDestructor(unit, unit.record(base.type))) return false;
    for (auto& field : rec.fields) {
        auto member = field.var.type;
        while (member->tag == Tag::Array)
            member = member->sub;
        if (member->tag == Tag::Record && !trivialUnionDestructor(unit, unit.record(member))) return false;
    }
    return true;
}

bool trivialUnionTransfer(Unit& unit, const Record& rec, bool assignment, Ty parameter,
                          const Function* active, const Token& at) {
    return memberwiseAvailable(unit, rec, assignment, parameter, active, at, true);
}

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
    if (rec.union_ && !trivialUnionDestructor(unit, rec)) return false;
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
        if (!check.usable(*fn) || !check.path(arg.type, fn->owner)) return false;
        auto source = result->reference() ? result->sub : result;
        if (to->tag != Tag::Record) return check.path(source, to);
        if (!result->reference() && !destructible(unit, source, active, context)) return false;
        // matchOperator already proved the trailing step is standard. A
        // reference result used by value can still require a deleted copy.
        return validArgument(unit, {source, result->tag == Tag::Reference}, parameter, !result->reference(),
                             active, context, directCopy);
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

Ty transferParameter(Unit& unit, const Function& fn) {
    if (!fn.method() || fn.origin || fn.parameters.size() < 2) return nullptr;
    bool ctor = fn.special == Special::constructor;
    if (!ctor && !fn.name.text.ends_with("::operator=")) return nullptr;
    auto p = fn.parameters[1].type;
    if (unit.types.plain(p->reference() ? p->sub : p) != fn.owner || (ctor && !p->reference()))
        return nullptr;
    return fn.parameters.size() == 2 || defaultArgument(unit, fn, 2) ? p : nullptr;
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

std::vector<Candidate> viableOverloads(Unit& unit, std::span<Function* const> candidates,
                                       std::span<const ArgumentType> operands, ArgumentType receiver,
                                       Ty operatorOwner) {
    std::vector<Candidate> viable;
    for (auto fn : candidates) {
        // The hidden this pointer is never a source argument. For a
        // qualified call without an object, rank the explicit arguments
        // first; a selected instance method then needs a receiver.
        const std::size_t skip = fn->method();
        bool memberOperator = operatorOwner && fn->method();
        auto args = operands.subspan(memberOperator);
        if (fn->inherited && args.empty() && std::ranges::any_of(candidates, [&](auto other) {
                return !other->inherited && other->special == Special::constructor &&
                       (other->parameters.size() == 1 || defaultArgument(unit, *other, 1));
            }))
            continue;
        if (fn->parameters.size() < args.size() + skip) continue;
        bool complete = true;
        for (auto i = args.size() + skip; i < fn->parameters.size(); ++i)
            if (!defaultArgument(unit, *fn, i)) complete = false;
        if (!complete) continue;
        Candidate candidate{fn, {}, {}, operatorOwner};
        if (memberOperator) {
            auto object = operands.front();
            bool isConst = fn->parameters.front().type->sub->readOnly;
            candidate.object = bindObject(object, fn->refQualifier, isConst);
            if (!candidate.object) continue;
            auto type = unit.types.qualified(operatorOwner, isConst);
            bool rvalue = fn->refQualifier == RefQualifier::rvalue ||
                          (fn->refQualifier == RefQualifier::none && !object.lvalue);
            auto step = standardRank(unit, object, unit.types.reference(type, rvalue));
            if (!step) continue;
            candidate.ranks.push_back(*step);
        } else if (receiver.type) {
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
        if (candidate.ranks.size() != operands.size()) continue;
        auto prior = std::ranges::find_if(viable, [&](auto& c) { return c.fn->sameDeclaration(*fn); });
        if (prior == viable.end())
            viable.push_back(std::move(candidate));
        else if (fn->body)
            prior->fn = fn;
    }
    return viable;
}

Candidate& bestCandidate(Unit& unit, const Token& name, std::vector<Candidate>& viable, bool substituting) {
    if (viable.empty()) rejectOperand(substituting, name, "no matching call to '" + name.text + "'");
    auto* best = &viable.front();
    for (auto& candidate : viable)
        if (better(unit, candidate, *best)) best = &candidate;
    for (auto& candidate : viable)
        if (&candidate != best && !better(unit, *best, candidate))
            rejectOperand(substituting, name, "ambiguous call to '" + name.text + "'");
    return *best;
}

Function* resolveOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                          std::span<const ArgumentType> operands, ArgumentType receiver, bool substituting,
                          Ty operatorOwner = nullptr, bool mayUseBuiltin = false) {
    auto viable = viableOverloads(unit, candidates, operands, receiver, operatorOwner);
    if (viable.empty() && mayUseBuiltin) return nullptr;
    auto* best = &bestCandidate(unit, name, viable, substituting);
    if (best->fn->inherited && !validInheritedConstructor(unit, *best->fn))
        rejectOperand(substituting, name, "implicitly deleted inherited constructor");
    if (best->fn->method() && !receiver.type && !operatorOwner)
        rejectOperand(substituting, name, "non-static member function requires an object");
    return best->fn;
}

bool hides(Unit& unit, const Function& derived, const Function& inherited) {
    if (bool(derived.origin) != bool(inherited.origin) || derived.refQualifier != inherited.refQualifier)
        return false;
    auto a = std::span(derived.type->parameters).subspan(derived.method());
    auto b = std::span(inherited.type->parameters).subspan(inherited.method());
    return memberConst(unit, derived) == memberConst(unit, inherited) && std::ranges::equal(a, b);
}
} // namespace

bool freeOperatorCandidate(Unit& unit, const Function& fn, ArgumentType first, ArgumentType second) {
    if (first.type->tag == Tag::Record || (second.type && second.type->tag == Tag::Record)) return true;
    if (fn.parameters.size() != (second.type ? 2 : 1)) return false;
    bool exact = false;
    for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
        auto actual = i ? second : first;
        auto parameter = fn.parameters[i].type;
        auto type = parameter->reference() ? parameter->sub : parameter;
        if (actual.type->tag == Tag::Enum && unit.types.plain(actual.type) == unit.types.plain(type))
            exact = true;
    }
    return exact && rank(unit, first, fn.parameters[0].type) &&
           (!second.type || rank(unit, second, fn.parameters[1].type));
}

Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args, ArgumentType receiver, bool substituting) {
    return *resolveOverload(unit, name, candidates, args, receiver, substituting);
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
                if ((fn->special == Special::ordinary || fn->special == Special::conversion) &&
                    fn->name.text == key.text)
                    add(fn);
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

namespace {
// Search the scope of the declared operator, not the argument-associated
// namespaces of an expression using !=. A hidden friend participates in
// ADL but does not by itself suppress an equality rewrite.
bool rewriteTarget(Unit& unit, const Function& equality, Ty object, std::size_t through) {
    auto corresponding = [&](const Function& other) {
        if (equality.origin || other.origin) return false;
        auto left = equality.restriction, right = other.restriction;
        if (left != right &&
            (!left || !right ||
             !std::ranges::equal(left->spelling, right->spelling, {}, &Token::text, &Token::text)))
            return false;
        if (equality.refQualifier != RefQualifier::none && other.refQualifier != RefQualifier::none &&
            equality.refQualifier != other.refQualifier)
            return false;
        auto args = [](const Function& fn) {
            return std::span(fn.type->parameters).subspan(fn.method() || explicitObject(fn));
        };
        return std::ranges::equal(args(equality), args(other),
                                  [&](Ty a, Ty b) { return unit.types.plain(a) == unit.types.plain(b); });
    };
    auto pattern = [&](const Pattern& other) {
        auto first = equality.origin;
        return first && sameTemplateParameters(*first, other) && first->constraints == other.constraints;
    };
    if (equality.owner) {
        auto owner = unit.memberPath(object, "operator!=", true, nullptr, nullptr);
        if (!owner) return true;
        auto matching = [&](auto&& self, Ty type) -> bool {
            const auto& record = unit.record(type);
            auto name = type->name + "::operator!=";
            if (auto it = unit.functionTemplates.find(name); it != unit.functionTemplates.end())
                if (std::ranges::any_of(it->second, pattern)) return true;
            for (auto fn : record.methods)
                if (fn->name.text == name && corresponding(*fn)) return true;
            if (auto it = record.usingMethods.find("operator!="); it != record.usingMethods.end())
                for (auto entry : it->second)
                    if (self(self, entry.type)) return true;
            return false;
        };
        return !matching(matching, owner->type);
    }

    auto matches = [&](const ImportedFunctions* group) {
        if (!group) return false;
        for (auto fn : group->ordinary)
            if (corresponding(*fn)) return true;
        for (auto decl : group->templates)
            if (pattern(*decl)) return true;
        return false;
    };
    const auto& name = equality.origin ? equality.origin->name.text : equality.name.text;
    auto split = name.rfind("::");
    auto scope = split == std::string::npos ? std::string{} : name.substr(0, split);
    auto key = scope.empty() ? "operator!=" : scope + "::operator!=";
    if (!through) through = unit.history.point;
    if (matches(unit.history.visible(key, through))) return false;
    // A using-declaration imports only declarations visible at its own
    // position. A later overload, or a using-directive, does not count.
    auto ns = unit.namespaces.find(scope);
    if (ns == unit.namespaces.end()) return true;
    auto& imports = ns->second.importHistory;
    auto it = imports.find("operator!=");
    if (it == imports.end()) return true;
    const auto& snapshots = it->second;
    auto after = std::ranges::upper_bound(snapshots, through, {}, [](auto& v) { return v.first; });
    if (after != snapshots.begin())
        for (auto& [path, group] : std::prev(after)->second)
            if (matches(group ? group : unit.history.visible(path, through))) return false;
    return true;
}

std::vector<MemberChoice> operatorMembers(Unit& unit, Ty owner, const Token& name,
                                          std::span<const ArgumentType> operands,
                                          std::vector<Function*>& functions) {
    if (!owner) return {};
    auto skip = std::size_t(!explicitObjectGroup(unit, owner, name));
    auto members = memberCandidates(unit, owner, name, operands.subspan(skip), nullptr, true);
    for (auto& member : members)
        if (member.fn->method() || explicitObject(*member.fn)) functions.push_back(member.fn);
    return members;
}
} // namespace

std::optional<ComparisonChoice>
chooseComparison(Unit& unit, E expr, std::array<ArgumentType, 2> operands,
                 const std::function<ComparisonGroup(const Token&, bool)>& lookup,
                 const std::function<void()>& synchronize, bool substituting) {
    struct Source {
        Token name;
        Base owner{};
        std::vector<MemberChoice> members;
    };
    std::array<Source, 3> sources{};
    std::vector<Candidate> viable;
    auto collect = [&](std::string_view op, Rewrite rewrite) {
        auto& source = sources[static_cast<unsigned>(rewrite)];
        source.name = expr->token;
        source.name.text = "operator" + std::string(op);
        bool reversed = rewrite == Rewrite::reversed;
        auto args = operands;
        if (reversed) std::swap(args[0], args[1]);
        auto group = lookup(source.name, reversed);
        if (group.owner) source.owner = *group.owner;
        auto& all = group.functions;
        std::erase_if(all, [&](auto fn) { return !freeOperatorCandidate(unit, *fn, args[0], args[1]); });
        source.members = operatorMembers(unit, source.owner.type, source.name, args, all);
        if (synchronize) synchronize();
        if (rewrite != Rewrite::none && op == "==")
            std::erase_if(all,
                          [&](auto fn) { return !rewriteTarget(unit, *fn, args[0].type, expr->adlPoint); });
        for (auto& item : viableOverloads(unit, all, args, {}, source.owner.type)) {
            if (reversed) std::swap(item.ranks[0], item.ranks[1]);
            item.rewrite = rewrite;
            viable.push_back(std::move(item));
        }
    };
    const auto& op = expr->token.text;
    std::string_view base = orderingOperator(op) ? "<=>" : "==";
    collect(op, Rewrite::none);
    if (op != base) collect(base, Rewrite::forward);
    collect(base, Rewrite::reversed);
    if (viable.empty()) return {};
    auto& best = bestCandidate(unit, sources[0].name, viable, substituting);
    auto& source = sources[static_cast<unsigned>(best.rewrite)];
    auto fn = best.fn;
    auto result = fn->type->sub;
    if (base == "==" && best.rewrite != Rewrite::none && !result->undeduced() && result->tag != Tag::Bool)
        rejectOperand(substituting, expr->token, "rewritten operator== must return bool");
    MemberChoice choice{fn, {}};
    if (fn->method() || explicitObject(*fn))
        choice = *std::ranges::find(source.members, fn, &MemberChoice::fn);
    return ComparisonChoice{source.name, choice, source.owner, best.rewrite};
}

MemberChoice chooseOperator(Unit& unit, Ty owner, const Token& name, std::span<Function* const> free,
                            std::span<const ArgumentType> operands, const std::function<void()>& synchronize,
                            bool substituting) {
    std::vector<Function*> all(free.begin(), free.end());
    auto members = operatorMembers(unit, owner, name, operands, all);
    if (synchronize) synchronize();
    auto winner =
        resolveOverload(unit, name, all, operands, {}, substituting, owner,
                        sequencedOperator(name.text) || comparisonOperator(name.text));
    if (!winner || (!winner->method() && !explicitObject(*winner))) return {winner, {}};
    return *std::ranges::find(members, winner, &MemberChoice::fn);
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
    auto& winner = *resolveOverload(unit, name, candidates, args, receiver, substituting);
    return *std::ranges::find(group, &winner, &MemberChoice::fn);
}
} // namespace advcc::cpp
