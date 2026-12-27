#include "generator.hpp"
#include "overload.hpp"
#include "parser.hpp"

namespace advcc::cpp {
// Look for the nested-name-specifier that ends in ::*. A qualified
// declarator such as int C::f() still belongs to the ordinary name parser.
bool Parser::memberPointerStart(std::size_t i) const {
    if (peek(i).text == "::") ++i;
    while (peek(i).kind == TokenKind::identifier) {
        ++i;
        if (peek(i).text == "<") {
            int depth = 1;
            ++i;
            while (depth > 0) {
                auto& token = peek(i++);
                if (token.kind == TokenKind::end || token.text == ";") return false;
                if (token.text == "<") ++depth;
                if (token.text == ">") --depth;
                if (token.text == ">>") depth -= 2;
            }
        }
        if (peek(i++).text != "::") return false;
        if (peek(i).text == "*") return true;
        if (peek(i).text == "template") ++i;
    }
    return false;
}

// &Derived::inherited has the declaring class's member pointer type.
// The object's base offset is added only on application or conversion.
std::optional<Literal> Unit::memberAddress(E e, const Function* active, Ty context) {
    if (e->form != Form::name || e->parenthesized) return {};
    auto& at = e->token;
    auto split = at.text.rfind("::");
    if (split == std::string::npos) return {};
    auto recordIt = records.find(at.text.substr(0, split));
    if (recordIt == records.end()) return {};
    auto name = at.text.substr(split + 2);
    auto owner = recordIt->second.type;
    Ty declaring{};
    const Field* field{};
    auto visit = [&](auto&& recurse, Ty type) -> void {
        auto& cls = record(type);
        auto full = type->name + "::" + name;
        if (staticMembers.contains(full)) return;
        for (auto fn : cls.methods) {
            if (fn->name.text != full) continue;
            if (fn->method()) fail(at, "member function address in constant expression");
            return;
        }
        for (auto& f : cls.fields) {
            if (f.var.name.text != name) continue;
            if (field) fail(at, "ambiguous data member");
            declaring = type;
            field = &f;
            return;
        }
        for (auto& base : cls.bases)
            recurse(recurse, base.type);
    };
    visit(visit, owner);
    if (!field) return {};
    if (!record(declaring).size) fail(at, "member address requires completed class layout");
    const auto& var = field->var;
    if (var.type->reference()) fail(at, "pointer to a reference member");
    if (!accessible(declaring, var.flags.access, active, context))
        fail(at, "inaccessible member '" + name + "'");
    if (declaring != owner) {
        auto path = base(owner, declaring);
        if (!path || path->offset == none) fail(at, "ambiguous base class");
        if (!accessibleBase(owner, *path, active, context)) fail(at, "inaccessible base class");
    }
    deprecated(at, var.flags.attributes);
    return Literal{types.memberPointer(declaring, var.type), Word(field->offset) + memberBias};
}

Ty Unit::commonMember(Ty a, Ty b, const Token& at) {
    if (!a->memberPointer()) return types.plain(b);
    if (!b->memberPointer() || a == b) return types.plain(a);
    auto x = memberClass(a), y = memberClass(b);
    if (types.plain(a->sub) != types.plain(b->sub) || (!base(x, y) && !base(y, x)))
        fail(at, "incompatible data member pointers");
    auto result = base(x, y) ? x : y;
    return types.memberPointer(result, types.qualified(a->sub, readOnly(a->sub) || readOnly(b->sub)));
}

Word Unit::memberAdjustment(Ty from, Ty to, const Token& at, bool explicitCast, const Function* active,
                            Ty context) {
    if (!from->memberPointer() || types.plain(from->sub) != types.plain(to->sub) ||
        (readOnly(from->sub) && !readOnly(to->sub) && (!explicitCast || at.text == "static_cast")))
        fail(at, "invalid data member pointer conversion");
    auto x = memberClass(from), y = memberClass(to);
    if (x == y) return 0;
    if (at.text == "const_cast") fail(at, "const_cast cannot change member pointer class");
    if (!record(x).size || !record(y).size) fail(at, "member conversion requires completed class layout");
    // A Base::* can be used with any public unambiguous Derived object.
    // A cast in the other direction subtracts that same offset.
    auto path = base(y, x);
    bool reverse = !path && explicitCast;
    if (reverse) path = base(x, y);
    if (!path)
        fail(at, to->memberFunction() ? "unrelated or invalid member function pointer conversion"
                                      : "unrelated or invalid data member pointer conversion");
    if (path->offset == none) fail(at, "ambiguous base class");
    if (!accessibleBase(reverse ? x : y, *path, active, context)) fail(at, "inaccessible base class");
    Word delta = reverse ? Word(0) - path->offset : path->offset;
    return to->memberFunction() ? delta << 32 : delta;
}

Base Unit::memberBase(Ty object, Ty member, const Token& at, const Function* active, Ty context,
                      bool substituting) const {
    if (!member->memberPointer()) rejectOperand(substituting, at, "expected a data member pointer");
    auto path = base(object, memberClass(member));
    if (!path)
        rejectOperand(substituting, at,
                      member->memberFunction() ? "incompatible object for member function pointer"
                                               : "incompatible object for data member pointer");
    if (path->offset == none) rejectOperand(substituting, at, "ambiguous base class");
    if (!accessibleBase(object, *path, active, context))
        rejectOperand(substituting, at, "inaccessible base class");
    return *path;
}

Value Generator::convertMember(Value x, Ty to, const Token& at, bool explicitCast) {
    if (x.type == t.null || x.nullConstant) return {to, constant(0, to)};
    auto delta = unit.memberAdjustment(x.type, to, at, explicitCast, active,
                                       inDefaultMember ? self.type : staticContext);
    if (!delta) return {to, x.id};
    auto adjusted = op(Op::ADD, to, {x.id, constant(delta, t.natural)});
    // An address of a named method is always non-null. Keep this
    // relocation visible to the static initializer recognizer.
    if (f.nodes[x.id].kind == ir::Kind::function) return {to, adjusted};
    return {to, op(Op::SEL, to, {x.id, adjusted, x.id})};
}

void checkMethodObject(Ty method, Ty object, bool lvalue, const Token& at, bool substituting) {
    if (!method->constMethod && object->readOnly)
        rejectOperand(substituting, at, "non-const member function on a const object");
    if (method->refQualifier == RefQualifier::lvalue && !lvalue && !method->constMethod)
        rejectOperand(substituting, at, "member function requires an lvalue");
    if (method->refQualifier == RefQualifier::rvalue && lvalue)
        rejectOperand(substituting, at, "member function requires an rvalue");
}

Value Generator::memberAccess(E expr, Value* receiver) {
    auto& at = expr->token;
    auto object = eval(expr->args[0]);
    if (at.text == "->*") {
        auto p = read(object, at);
        if (!p.type->pointer()) fail(at, "expected a pointer before '->*'");
        object = {p.type->sub, p.id, true};
    }
    auto member = rvalue(expr->args[1]);
    auto path =
        unit.memberBase(object.type, member.type, at, active, inDefaultMember ? self.type : staticContext);
    if (member.type->memberFunction()) {
        if (!receiver) fail(at, "member function access requires a call");
        auto method = member.type->sub;
        checkMethodObject(method, object.type, object.lvalue(), at);
        auto self = t.pointer(t.qualified(path.type, method->constMethod));
        auto adjusted = offset(object.id, path.offset);
        auto code = member.id;
        if (f.nodes[code].kind != ir::Kind::function) {
            auto delta = op(Op::SAR, t.integer, {code, constant(32, t.integer)});
            adjusted = op(Op::ADD, ir::Type::pointer, {adjusted, delta});
            code = op(Op::AND, ir::Type::pointer, {code, constant(0xffffffffu, t.natural)});
        }
        *receiver = {self, adjusted};
        auto params = method->parameters;
        params.insert(params.begin(), self);
        return {t.pointer(t.function(method->sub, std::move(params))), code};
    }
    auto delta = op(Op::ADD, t.natural, {member.id, constant(Word(path.offset) - memberBias, t.natural)});
    auto address = op(Op::ADD, ir::Type::pointer, {object.id, delta});
    subobject(object, address);
    auto type = member.type->sub;
    if (object.type->readOnly) type = t.qualified(type);
    return {type, address, true, !object.lvalue()};
}
} // namespace advcc::cpp
