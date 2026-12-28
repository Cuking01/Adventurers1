#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>
#include <iterator>

namespace advcc::cpp {

// C++20 aggregates have no user-declared constructors. The front end
// rejects virtual bases and inherited constructors separately.
bool Record::aggregate() const {
    return !lambda && !constructors && !polymorphic &&
           std::ranges::all_of(fields, [](auto& f) { return f.var.flags.access == Access::public_; }) &&
           std::ranges::all_of(bases, [](auto& b) { return b.access == Access::public_; });
}

namespace {

// The script library and native compilers use the same intrinsic spellings.
// Inspecting type identity alone must not instantiate a forward declaration.
const Record& complete(Unit& unit, Ty type, const Token& at) {
    const auto& r = unit.record(type);
    if (!r.size) fail(at, "type trait requires a complete class");
    return r;
}

// Model direct initialization without creating any AST objects, executing
// initializers, or requiring definitions for the selected constructors.
struct Construction {
    Unit& unit;
    const Token& at;

    bool accessible(const Function& fn, Ty context) const {
        return !fn.flags.deleted && unit.accessible(fn.owner, fn.flags.access, nullptr, context);
    }

    std::optional<bool> recordOperator(ArgumentType arg, Ty target, Ty context) {
        auto type = target->reference() ? target->sub : target;
        if (arg.type->tag != Tag::Record || type->tag != Tag::Record || unit.base(arg.type, type)) return {};
        auto fn = recordConversion(unit, arg, target, true);
        if (!fn || fn->special != Special::conversion) return {};
        auto result = fn->type->sub;
        auto source = result->reference() ? result->sub : result;
        auto path = unit.base(arg.type, fn->owner);
        return accessible(*fn, context) && path && path->offset != none &&
               unit.accessibleBase(arg.type, *path, nullptr, context) &&
               validArgument(unit, {source, result->tag == Tag::Reference}, target, !result->reference(),
                             nullptr, context, true);
    }

    bool check(Ty target, const std::vector<ArgumentType>& args, Ty context = nullptr, bool base = false) {
        if (target->tag == Tag::Void || target->tag == Tag::Function) return false;
        if (target->tag == Tag::Array) {
            if (!target->count || args.size() > target->count) return false;
            for (auto arg : args)
                if (!validArgument(unit, arg, target->sub, false, nullptr, context)) return false;
            return args.size() == target->count || check(target->sub, {}, context);
        }
        if (target->tag != Tag::Record) {
            if (args.empty()) return !target->reference();
            if (args.size() != 1) return false;
            auto arg = args.front();
            if (target->reference())
                if (auto conversion = recordOperator(arg, target, context)) return *conversion;
            // nullptr permits direct initialization of bool only.
            if (target->tag == Tag::Bool && arg.type == unit.types.null) return true;
            if (arg.type->tag == Tag::Record && !target->reference()) {
                auto fn = conversionOperator(unit, arg, target, true);
                if (fn) return accessible(*fn, context);
            }
            return validArgument(unit, arg, target, false, nullptr, context);
        }
        auto& rec = complete(unit, target, at);
        if (!base && rec.abstract()) return false;
        if (!destructible(unit, target, nullptr, context)) return false;
        if (args.size() == 1 && unit.base(args.front().type, target))
            return validArgument(unit, args.front(), target, false, nullptr, context, true);
        if (rec.lambda) return args.empty() && rec.lambda->captures.empty() && !rec.lambda->captureDefault;
        if (args.size() == 1)
            if (auto conversion = recordOperator(args.front(), target, context)) return *conversion;
        if (rec.constructors) {
            std::vector<Function*> candidates;
            for (auto fn : rec.methods)
                if (fn->special == Special::constructor && fn->method()) candidates.push_back(fn);
            auto name = rec.name;
            name.text = rec.type->name + "::" + rec.name.text;
            if (unit.functionTemplates.contains(name.text)) {
                auto instances = Parser::specialize(unit, name, {}, args);
                candidates.insert(candidates.end(), instances.begin(), instances.end());
            }
            if (candidates.empty()) return false;
            try {
                const auto* chosen = &chooseOverload(unit, at, candidates, args, {rec.type, true}, true);
                if (!accessible(*chosen, context)) return false;
                for (std::size_t i = 0; i < args.size(); ++i) {
                    if (!validArgument(unit, args[i], chosen->parameters[i + 1].type, false, nullptr,
                                       context))
                        return false;
                }
                if (!chosen->flags.defaulted) return true;
            } catch (const SubstitutionFailure&) {
                return false;
            }
        } else if (!args.empty() && !rec.aggregate())
            return false;

        // Implicit/defaulted default construction checks subobjects in
        // the class's access context. C++20 parenthesized aggregate
        // initialization instead checks supplied arguments at the use site.
        if (args.size() > rec.bases.size() + rec.fields.size()) return false;
        if (rec.union_) {
            if (args.empty())
                return rec.fields.empty() || std::ranges::any_of(rec.fields, [](const Field& f) {
                           return f.var.init || !readOnly(f.var.type);
                       });
            return args.size() == 1 &&
                   validArgument(unit, args.front(), rec.fields.front().var.type, false, nullptr, context);
        }
        auto scope = args.empty() ? rec.type : context;
        std::size_t index = 0;
        auto subobject = [&](Ty type, bool isBase, bool initialized) {
            if (index < args.size()) return validArgument(unit, args[index++], type, false, nullptr, scope);
            if (initialized) return true;
            if (args.empty() && readOnly(type) && !type->object() && !type->reference()) return false;
            return check(type, {}, scope, isBase);
        };
        for (auto b : rec.bases)
            if (!subobject(b.type, true, false)) return false;
        for (auto& field : rec.fields)
            if (!subobject(field.var.type, false, field.var.init != nullptr)) return false;
        return true;
    }
};

ArgumentType asArgument(Ty type) {
    auto value = type->reference() ? type->sub : type;
    return {value, type->tag == Tag::Reference || value->tag == Tag::Function};
}

// An implicit assignment operator is a candidate even when an unrelated
// operator= exists. A defaulted operator still needs to assign each field.
struct Assignment {
    Unit& unit;
    const Token& at;

    bool check(ArgumentType lhs, ArgumentType rhs, Ty context = nullptr) {
        auto target = lhs.type;
        if (target->tag == Tag::Void || rhs.type->tag == Tag::Void || target->tag == Tag::Array ||
            target->tag == Tag::Function)
            return false;
        if (target->tag != Tag::Record)
            return lhs.lvalue && !readOnly(target) &&
                   validArgument(unit, rhs, target, false, nullptr, context);
        auto& rec = complete(unit, target, at);
        auto base = unit.base(rhs.type, target);
        bool special = false, moveCtor = false;
        bool suppressMove = rec.destructor && !rec.implicitDestructor;
        std::vector<Function*> choices;
        for (auto fn : rec.methods) {
            if (fn->parameters.size() < 2) continue;
            bool ctor = fn->special == Special::constructor;
            if (!ctor && !fn->name.text.ends_with("::operator=")) continue;
            if (!ctor) choices.push_back(fn);
            if (fn->origin || (fn->parameters.size() > 2 && !defaultArgument(unit, *fn, 2))) continue;
            auto p = fn->parameters[1].type;
            if (unit.types.plain(p->reference() ? p->sub : p) != rec.type || (ctor && !p->reference()))
                continue;
            suppressMove = true;
            if (!ctor)
                special = true;
            else if (p->tag == Tag::RReference)
                moveCtor = true;
        }
        Token name = rec.name;
        name.text = rec.type->name + "::operator=";
        if (unit.functionTemplates.contains(name.text)) {
            auto extra = Parser::specialize(unit, name, {}, {rhs});
            choices.insert(choices.end(), extra.begin(), extra.end());
        }
        bool memberwise = false;
        if (!choices.empty()) {
            Function* selected = nullptr;
            try {
                selected = &chooseOverload(unit, name, choices, {&rhs, 1}, lhs, true);
            } catch (const SubstitutionFailure&) {
                if (special) return false;
            }
            if (selected) {
                auto param = selected->parameters[1].type;
                if (selected->flags.deleted ||
                    !unit.accessible(selected->owner, selected->flags.access, nullptr, context) ||
                    !validArgument(unit, rhs, param, false, nullptr, context))
                    return false;
                if (!selected->flags.defaulted) return true;
                memberwise = true;
                rhs = asArgument(param);
            }
        }
        if (readOnly(target) || (rec.lambda && (rec.lambda->captureDefault || !rec.lambda->captures.empty())))
            return false;
        if (!memberwise) {
            if (special || moveCtor) return false;
            if (!base) {
                // An implicit conversion may form a temporary for the
                // implicit copy or move assignment.
                if (!validArgument(unit, rhs, rec.type, false, nullptr, context)) return false;
                rhs = {rec.type, false};
            } else if (!unit.accessibleBase(rhs.type, *base, nullptr, context))
                return false;
            if (suppressMove || rhs.lvalue || readOnly(rhs.type))
                rhs = {unit.types.qualified(rec.type), true};
        }
        auto subobject = [&](Ty type) {
            while (type->tag == Tag::Array)
                type = type->sub;
            if (type->reference()) return false;
            auto source = unit.types.qualified(type, readOnly(type) || readOnly(rhs.type));
            return check({type, true}, {source, rhs.lvalue}, rec.type);
        };
        for (auto b : rec.bases)
            if (!subobject(b.type)) return false;
        for (auto& field : rec.fields)
            if (!subobject(field.var.type)) return false;
        return true;
    }
};

bool query(Unit& unit, const Token& op, Ty type, Ty derived) {
    const auto& name = op.text;
    if (name == "__is_destructible") return destructible(unit, type);
    if (name == "__is_assignable") return Assignment{unit, op}.check(asArgument(type), asArgument(derived));
    if (name == "__is_class") return type->tag == Tag::Record && !unit.declaration(type).union_;
    if (name == "__is_enum") return type->tag == Tag::Enum;
    if (name == "__is_union") return type->tag == Tag::Record && unit.declaration(type).union_;
    if (name == "__is_aggregate" && type->tag == Tag::Array) return true;
    if (type->tag != Tag::Record) return false;
    if (name == "__is_base_of") {
        if (derived->tag != Tag::Record || unit.declaration(type).union_ || unit.declaration(derived).union_)
            return false;
        if (type->name == derived->name) return true;
        complete(unit, derived, op);
        // This tests the base relation even if a pointer conversion would
        // be ambiguous or inaccessible.
        return unit.base(derived, type).has_value();
    }
    const auto& r = complete(unit, type, op);
    if (name == "__is_final") return r.final_;
    if (name == "__is_empty") return r.empty;
    if (name == "__is_abstract") return r.abstract();
    if (name == "__is_polymorphic") return r.polymorphic;
    if (name == "__has_virtual_destructor")
        return std::ranges::any_of(r.virtuals, [](auto fn) { return fn->special == Special::destructor; });
    return r.aggregate();
}
} // namespace

E Parser::typeTrait() {
    static constexpr std::string_view traits[] = {"__is_class",         "__is_enum",
                                                  "__is_union",         "__is_aggregate",
                                                  "__is_base_of",       "__is_final",
                                                  "__is_empty",         "__is_abstract",
                                                  "__is_polymorphic",   "__has_virtual_destructor",
                                                  "__is_constructible", "__is_destructible",
                                                  "__is_assignable"};
    if (std::ranges::find(traits, peek().text) == std::end(traits)) return nullptr;
    auto op = take();
    expect("(");
    auto type = typeId();
    Ty derived{};
    std::vector<ArgumentType> arguments;
    bool valid = true;
    if (op.text == "__is_constructible") {
        while (eat(",")) {
            auto add = [&](Parser& p) {
                auto arg = p.typeId();
                if (discarded) return;
                arg = p.resolveDeclaredType(arg, op);
                if (arg->tag == Tag::Void) valid = false;
                arguments.push_back(asArgument(arg));
            };
            if (!expand(PackUse::argument, add)) add(*this);
        }
    } else if (op.text == "__is_base_of" || op.text == "__is_assignable") {
        expect(",");
        derived = typeId();
    }
    expect(")");
    bool result = false;
    if (!discarded) {
        type = resolveDeclaredType(type, op);
        if (derived) derived = resolveDeclaredType(derived, op);
        result = op.text == "__is_constructible" ? valid && Construction{unit, op}.check(type, arguments)
                                                 : query(unit, op, type, derived);
    }
    op.text = result ? "true" : "false";
    return unit.make(Form::literal, std::move(op));
}
} // namespace advcc::cpp
