#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>
#include <iterator>

namespace advcc::cpp {
namespace {

// The script library and native compilers use the same intrinsic spellings.
// Inspecting type identity alone must not instantiate a forward declaration.
const Record& complete(Unit& unit, Ty type, const Token& at) {
    const auto& r = unit.record(type);
    if (!r.size) fail(at, "type trait requires a complete class");
    return r;
}

bool aggregate(const Record& r) {
    // C++20 aggregates have no user-declared constructors. The front end
    // rejects virtual bases and inherited constructors separately.
    return !r.lambda && !r.constructors && !r.polymorphic &&
           std::ranges::all_of(r.fields, [](auto& f) { return f.var.flags.access == Access::public_; }) &&
           std::ranges::all_of(r.bases, [](auto& b) { return b.access == Access::public_; });
}

// Model direct initialization without creating any AST objects, executing
// initializers, or requiring definitions for the selected constructors.
struct Construction {
    Unit& unit;
    const Token& at;

    bool accessible(const Function& fn, Ty context) const {
        return !fn.flags.deleted && unit.accessible(fn.owner, fn.flags.access, nullptr, context);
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
        for (auto fn : rec.methods)
            if (fn->special == Special::destructor && !accessible(*fn, context)) return false;
        if (args.size() == 1 && unit.base(args.front().type, target))
            return validArgument(unit, args.front(), target, false, nullptr, context, true);
        if (rec.lambda) return args.empty() && rec.lambda->captures.empty() && !rec.lambda->captureDefault;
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
        } else if (!args.empty() && !aggregate(rec))
            return false;

        // Implicit/defaulted default construction checks subobjects in
        // the class's access context. C++20 parenthesized aggregate
        // initialization instead checks supplied arguments at the use site.
        if (args.size() > rec.bases.size() + rec.fields.size()) return false;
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

bool query(Unit& unit, const Token& op, Ty type, Ty derived) {
    const auto& name = op.text;
    if (name == "__is_class") return type->tag == Tag::Record;
    if (name == "__is_enum") return type->tag == Tag::Enum;
    if (name == "__is_union") return false;
    if (name == "__is_aggregate" && type->tag == Tag::Array) return true;
    if (type->tag != Tag::Record) return false;
    if (name == "__is_base_of") {
        if (derived->tag != Tag::Record) return false;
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
    return aggregate(r);
}
} // namespace

E Parser::typeTrait() {
    static constexpr std::string_view traits[] = {
        "__is_class",        "__is_enum",  "__is_union",    "__is_aggregate",   "__is_base_of",
        "__is_final",        "__is_empty", "__is_abstract", "__is_polymorphic", "__has_virtual_destructor",
        "__is_constructible"};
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
                auto source = arg->reference() ? arg->sub : arg;
                arguments.push_back({source, arg->tag == Tag::Reference || source->tag == Tag::Function});
            };
            if (!expand(PackUse::argument, add)) add(*this);
        }
    } else if (op.text == "__is_base_of") {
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
