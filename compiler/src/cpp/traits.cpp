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
    // C++20 aggregates have no user-declared constructors. The front end
    // rejects virtual bases and inherited constructors separately.
    return !r.lambda && !r.constructors && !r.polymorphic &&
           std::ranges::all_of(r.fields, [](auto& f) { return f.var.flags.access == Access::public_; }) &&
           std::ranges::all_of(r.bases, [](auto& b) { return b.access == Access::public_; });
}
} // namespace

E Parser::typeTrait() {
    static constexpr std::string_view traits[] = {
        "__is_class", "__is_enum",  "__is_union",    "__is_aggregate",   "__is_base_of",
        "__is_final", "__is_empty", "__is_abstract", "__is_polymorphic", "__has_virtual_destructor"};
    if (std::ranges::find(traits, peek().text) == std::end(traits)) return nullptr;
    auto op = take();
    expect("(");
    auto type = typeId();
    Ty derived{};
    if (op.text == "__is_base_of") {
        expect(",");
        derived = typeId();
    }
    expect(")");
    bool result = false;
    if (!discarded) {
        type = resolveDeclaredType(type, op);
        if (derived) derived = resolveDeclaredType(derived, op);
        result = query(unit, op, type, derived);
    }
    op.text = result ? "true" : "false";
    return unit.make(Form::literal, std::move(op));
}
} // namespace advcc::cpp
