#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>
#include <string_view>

namespace advcc::cpp {

Token Parser::operatorName() {
    auto name = expect("operator");
    if (eat("(")) {
        expect(")");
        name.text += "()";
    } else if (eat("[")) {
        expect("]");
        name.text += "[]";
    } else {
        static constexpr std::string_view ops[] = {
            "+",   "-",  "*",  "/",  "%",  "^",  "&",  "|",  "~",  "!",  "=",  "<",
            ">",   "+=", "-=", "*=", "/=", "%=", "^=", "&=", "|=", "<<", ">>", "<<=",
            ">>=", "==", "!=", "<=", ">=", "&&", "||", "++", "--", ",",  "->"};
        if (std::ranges::find(ops, peek().text) == std::end(ops)) fail(peek(), "unsupported operator");
        name.text += take().text;
    }
    return name;
}

Access Parser::access(Access fallback) {
    if (eat("public")) return Access::public_;
    if (eat("private")) return Access::private_;
    if (eat("protected")) return Access::protected_;
    return fallback;
}

void Parser::record() {
    Depth guard(*this);
    const auto initial = take().text == "class" ? Access::private_ : Access::public_;
    auto name = identifier();
    auto type = types.get({Tag::Record, nullptr, false, 0, instance ? instance->name : space + name.text});
    if (auto [it, added] = unit.aliases.emplace(type->name, type); !added && it->second != type)
        fail(name, "conflicting type name");
    auto& owner = unit.records.try_emplace(type->name, name, type).first->second;
    if (instance) {
        instance->type = type;
        owner.primary = pattern->name.text;
        owner.arguments = instance->arguments;
        names.back().aliases[name.text] = type;
    }
    if (eat(";")) return;
    if (owner.size) fail(name, "class redefinition");
    owner.final_ = eat("final");
    if (eat(":")) {
        do {
            auto visibility = access(initial);
            if (at("virtual")) fail(peek(), "virtual base classes are not supported");
            auto where = peek();
            auto base = specifier();
            if (base->tag != Tag::Record || base->readOnly) fail(where, "expected a class as base");
            auto& parent = unit.record(base);
            if (!parent.size) fail(where, "incomplete base class");
            if (parent.final_) fail(where, "cannot derive from final class");
            if (std::ranges::any_of(owner.bases, [&](auto& b) { return b.type == base; }))
                fail(where, "duplicate direct base");
            owner.bases.push_back({base, 0, visibility});
        } while (eat(","));
    }
    expect("{");
    auto visibility = initial;
    while (!eat("}")) {
        if (end()) fail(name, "unterminated class");
        if (eat(";")) continue;
        if (at("public") || at("protected") || at("private")) {
            visibility = access(visibility);
            expect(":");
            continue;
        }
        if (at("static_assert")) {
            unit.assertions.push_back(assertion());
            continue;
        }
        member(owner, visibility);
    }
    unit.layout(owner);
    expect(";");
}

void Parser::member(Record& owner, Access visibility) {
    auto spec = flags();
    spec.access = visibility;
    if (at("~") || (at(owner.name.text) && peek(1).text == "(")) {
        bool destructor = eat("~");
        auto name = expect(owner.name.text);
        expect("(");
        auto args = parameters();
        if (destructor) {
            if (!args.empty()) fail(name, "destructor cannot take parameters");
            owner.destructor = true;
            name.text = "~" + name.text;
        } else {
            owner.constructors = true;
        }
        if (!function({name, types.function(types.unit, {}), std::move(args)}, spec, &owner,
                      destructor ? Special::destructor : Special::constructor))
            expect(";");
        return;
    }
    if (at("operator") && startsType(1)) {
        auto name = take();
        auto to = specifier();
        name.text += " " + describe(to);
        expect("(");
        expect(")");
        if (!function({name, types.function(to, {}), {}}, spec, &owner)) expect(";");
        return;
    }
    auto base = specifier();
    do {
        auto d = declarator(base);
        if (d.type->tag == Tag::Function) {
            if (function(std::move(d), spec, &owner)) return;
            continue;
        }
        if (d.type->tag == Tag::Void || d.type->undeduced()) fail(d.name, "invalid member type");
        if (spec.virtual_ || spec.explicit_) fail(d.name, "invalid data member specifier");
        if (spec.constant) d.type = types.qualified(d.type);
        if (spec.internal) {
            d.name.text = owner.type->name + "::" + d.name.text;
            Variable v{d.name, d.type, initializer(), spec};
            if (spec.constant && v.type->object()) {
                prepareConstantObject(unit, v);
            } else if (spec.constant && v.init) {
                auto x = evaluateConstant(unit, v.init);
                unit.constants[v.name.text] =
                    v.type->tag == Tag::Auto ? x : castConstant(types, v.name, x, v.type);
            }
            unit.globals.push_back(std::move(v));
        } else {
            if (std::ranges::any_of(owner.fields,
                                    [&](auto& item) { return item.var.name.text == d.name.text; }))
                fail(d.name, "duplicate data member");
            owner.fields.push_back({{d.name, d.type, initializer(), spec}, 0});
        }
    } while (eat(","));
    expect(";");
}

bool Parser::function(Decl d, Flags spec, Record* owner, Special special) {
    if (spec.staticInit) fail(d.name, "constinit requires a variable");
    bool isConst = eat("const");
    if (isConst && (!owner || spec.internal || special != Special::ordinary))
        fail(d.name, "invalid const qualifier");
    if (special != Special::ordinary && spec.internal) fail(d.name, "invalid static special member");
    eat("noexcept");
    Ty result = d.type->sub;
    if (eat("->")) {
        if (result != types.deduced) fail(d.name, "trailing return type requires auto");
        result = typeId();
    }
    if (result->undeduced() && result->tag != Tag::Auto && !result->pointer() && !result->reference())
        fail(d.name, "unsupported auto return declarator");
    if (owner) {
        if (!spec.internal) {
            Token self = d.name;
            self.text = "this";
            d.parameters.insert(d.parameters.begin(),
                                {self, types.pointer(types.qualified(owner->type, isConst))});
        }
        d.name.text = owner->type->name + "::" + d.name.text;
        while (at("override") || at("final")) {
            if (take().text == "override")
                spec.override_ = true;
            else
                spec.final_ = true;
        }
    }
    if ((spec.virtual_ || spec.override_ || spec.final_) &&
        (!owner || spec.internal || special == Special::constructor))
        fail(d.name, "invalid virtual specifier");
    std::vector<Ty> signature;
    for (const auto& param : d.parameters)
        signature.push_back(param.type);
    auto& fn = unit.functions.emplace_back(d.name, types.function(result, std::move(signature)),
                                           std::move(d.parameters), nullptr, spec,
                                           owner ? owner->type : nullptr, special);
    if (owner)
        owner->methods.push_back(&fn);
    else if (instance) {
        instance->function = &fn;
        fn.templateInstance = true;
    }
    if (eat("=")) {
        if (eat("default")) {
            if (!owner || (special == Special::ordinary && !fn.name.text.ends_with("::operator==") &&
                           !fn.name.text.ends_with("::operator=")))
                fail(d.name, "unsupported defaulted function");
            fn.flags.defaulted = true;
            fn.body = unit.make(Stmt::block, d.name);
        } else if (eat("0")) {
            if (!fn.method() || special == Special::constructor) fail(d.name, "invalid pure specifier");
            fn.flags.pure = true;
        } else if (eat("delete"))
            fn.flags.deleted = true;
        else
            fail(peek(), "expected default or delete");
        return false;
    }
    Scope parameters(*this);
    for (auto& p : fn.parameters)
        names.back().locals.insert(p.name.text);
    if (special == Special::constructor && eat(":")) {
        do {
            auto member = qualifiedName();
            if (auto base = findType(member.text); base && base->tag == Tag::Record) member.text = base->name;
            if (!at("(") && !at("{")) fail(member, "expected member initializer");
            if (std::ranges::any_of(fn.members, [&](auto& m) { return m.first.text == member.text; }))
                fail(member, "duplicate member initializer");
            fn.members.emplace_back(member, initializer());
        } while (eat(","));
        if (!at("{")) fail(peek(), "expected constructor body");
    }
    if (!at("{")) return false;
    fn.body = compound();
    return true;
}

} // namespace advcc::cpp
