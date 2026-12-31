#include "numeric.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>
#include <string_view>

namespace advcc::cpp {

namespace {
void staticConstant(Unit& unit, Ty owner, Variable& v) {
    if (v.flags.constant) {
        prepareConstantDeclaration(unit, v, owner);
        unit.staticMembers.at(v.name.text).type = v.type;
        return;
    }
    // A static const integral member can supply a tuple_size, array
    // bound or non-type argument even without the constexpr keyword.
    // Keep its ordinary storage and dynamic initialization if necessary.
    try {
        prepareConstantDeclaration(unit, v, owner);
    } catch (const Error&) {
        // An inline static const member may have a runtime initializer.
    }
}

// Member offsets depend on all the base subobjects and even virtual
// functions declared later in this class. Never freeze a provisional offset.
bool needsLayout(E init, Ty owner, const std::vector<Variable*>& delayed, const Pattern* primary) {
    if (!init) return false;
    if (init->form == Form::unary && init->token.text == "&" && init->args.front()->form == Form::name &&
        init->args.front()->token.text.starts_with(owner->name + "::"))
        return true;
    if (init->form == Form::name) {
        // An out-of-line static member template receives its body only
        // after the enclosing class has collected all overloads.
        if (primary && !init->globalName() && !primary->memberFunctions.empty()) {
            std::string_view key = init->token.text;
            if (key.starts_with(owner->name + "::")) key.remove_prefix(owner->name.size() + 2);
            if (std::ranges::any_of(primary->memberFunctions,
                                    [&](const auto& fn) { return fn.name.text == key; }))
                return true;
        }
        for (auto p : delayed)
            if (init->token.text == p->name.text || owner->name + "::" + init->token.text == p->name.text)
                return true;
    }
    for (auto arg : init->args)
        if (needsLayout(arg, owner, delayed, primary)) return true;
    return false;
}

// Generate ordinary calls so constant evaluation, return-type deduction and
// IR generation see the same comparison. The helper compares only as far as
// the first differing element, with direct bases preceding data fields.
void defaultThreeWay(Unit& unit, Record& owner) {
    auto& types = unit.types;
    bool declaredEquality = std::ranges::any_of(owner.methods, [](const Function* fn) {
        return fn->name.text.ends_with("::operator==");
    });
    auto limit = owner.methods.size();
    for (std::size_t i = 0; i < limit; ++i) {
        auto& fn = *owner.methods[i];
        if (!fn.flags.defaulted || !fn.name.text.ends_with("::operator<=>")) continue;
        if (owner.union_) fail(fn.name, "cannot default a union comparison");
        if (!fn.method() || fn.parameters.size() != 2 || !fn.parameters[0].type->sub->readOnly ||
            fn.parameters[1].type != types.reference(types.qualified(owner.type)))
            fail(fn.name, "defaulted three-way comparison requires const operands");
        if (!unit.functionTemplates.contains("std::__adv_compare_members"))
            fail(fn.name, "defaulted three-way comparison requires <compare>");
        auto token = [&](std::string text, TokenKind kind = TokenKind::symbol) {
            return Token{kind, std::move(text), fn.name.location};
        };
        fn.parameters[1].name = token("$other", TokenKind::identifier);
        auto implement = [&](Function& method, std::string helper) {
            method.flags.defaulted = false;
            method.flags.constant = true;
            method.body = unit.make(Stmt::block, method.name);
            auto lhs = unit.make(Form::name, token("this", TokenKind::identifier));
            auto rhs = unit.make(Form::name, method.parameters[1].name);
            std::vector<E> args{unit.make(Form::name, token(std::move(helper), TokenKind::identifier))};
            for (auto base : owner.bases) {
                auto type = types.reference(types.qualified(base.type));
                auto cast = token("static_cast", TokenKind::identifier);
                auto self = unit.make(Form::unary, token("*"), {lhs});
                args.push_back(unit.make(Form::convert, cast, {self}, type));
                args.push_back(unit.make(Form::convert, cast, {rhs}, type));
            }
            for (const auto& field : owner.fields) {
                if (field.var.type->reference())
                    fail(fn.name, "cannot default comparison of reference members");
                auto add = [&](E object, std::string op) {
                    auto value = unit.make(Form::member, token(std::move(op)), {object});
                    value->member = field.var.name.text;
                    args.push_back(value);
                };
                add(lhs, "->");
                add(rhs, ".");
            }
            auto ret = unit.make(Stmt::ret, token("return", TokenKind::identifier));
            ret->expr = unit.make(Form::call, token("("), std::move(args));
            method.body->body.push_back(ret);
        };
        implement(fn, "std::__adv_compare_members");
        if (declaredEquality) continue;
        auto name = fn.name;
        name.text = owner.type->name + "::operator==";
        auto signature = types.function(types.boolean, fn.type->parameters);
        auto& equal = unit.functions.emplace_back(name, signature, fn.parameters, nullptr, fn.flags, owner.type);
        equal.refQualifier = fn.refQualifier;
        equal.restriction = fn.restriction;
        owner.methods.push_back(&equal);
        implement(equal, "std::__adv_equal_members");
        declaredEquality = true;
    }
}
} // namespace

Token Parser::operatorName(Ty* conversion) {
    auto name = expect("operator");
    if (at("new") || at("delete")) {
        name.text += " " + take().text;
        if (eat("[")) {
            expect("]");
            name.text += "[]";
        }
    } else if (peek().kind == TokenKind::string) {
        auto marker = take();
        std::string suffix(literalSuffix(marker));
        if (marker.text != "\"\"" + suffix)
            fail(marker, "literal operator requires an empty ordinary string");
        if (suffix.empty()) suffix = identifier().text;
        if (!suffix.starts_with('_')) fail(marker, "literal operator suffix must begin with '_'");
        name.text += "\"\"" + suffix;
    } else if (startsType(0)) {
        auto type = conversionType();
        if (conversion) *conversion = type;
        name.text += " " + describe(type);
    } else if (eat("(")) {
        expect(")");
        name.text += "()";
    } else if (eat("[")) {
        expect("]");
        name.text += "[]";
    } else {
        static constexpr std::string_view ops[] = {
            "+",   "-",  "*",  "/",  "%",  "^",  "&",  "|",  "~",  "!",  "=",  "<",
            ">",   "+=", "-=", "*=", "/=", "%=", "^=", "&=", "|=", "<<", ">>", "<<=",
            ">>=", "==", "!=", "<=", ">=", "&&", "||", "++", "--", ",",  "->", "<=>"};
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

Function* Parser::inheritConstructor(Unit& unit, Record& owner, Function* base, bool specialization) {
    auto& t = unit.types;
    auto name = owner.name;
    name.text = owner.type->name + "::" + owner.name.text;
    auto self = name;
    self.text = "this";
    auto params = base ? base->parameters : std::vector<Variable>(1);
    params[0] = {self, t.pointer(owner.type)};
    std::vector<Ty> signature;
    for (auto& param : params)
        signature.push_back(param.type);
    auto type = t.function(t.unit, std::move(signature));
    for (auto fn : owner.methods)
        if (!fn->inherited && fn->special == Special::constructor &&
            std::ranges::equal(fn->type->parameters, type->parameters,
                               [&](Ty a, Ty b) { return t.plain(a) == t.plain(b); }))
            return nullptr;
    if (specialization) name.text += "$inherited" + std::to_string(unit.uniqueName++);
    Flags flags = base ? base->flags : Flags{.constant = true, .defaulted = true};
    auto body = flags.deleted ? nullptr : unit.make(Stmt::block, name);
    auto& fn = unit.functions.emplace_back(name, type, std::move(params), body, flags, owner.type,
                                           Special::constructor);
    fn.inherited = base;
    if (base) fn.restriction = base->restriction;
    if (specialization) {
        fn.origin = base->origin;
        fn.templateInstance = true;
    } else
        owner.methods.push_back(&fn);
    return &fn;
}

// Complete the candidate set after parsing all user-declared constructors.
// Inheritance alone suppresses aggregate initialization, but does not
// suppress the implicit default or copy/move constructors.
void Parser::inheritConstructors(Unit& unit, Record& owner) {
    if (owner.constructorBases.empty()) return;
    // If no constructor was declared, the derived class gets its own
    // implicit default constructor, which takes precedence for D{}.
    bool ownDefault = !owner.constructors || std::ranges::any_of(owner.methods, [](auto fn) {
        return fn->special == Special::constructor && (fn->parameters.size() == 1 || fn->parameters[1].init);
    });
    if (!owner.constructors) inheritConstructor(unit, owner, nullptr, false);
    owner.constructors = true;
    for (auto base : owner.constructorBases) {
        const auto& parent = unit.record(base);
        if (!ownDefault && !parent.constructors) {
            inheritConstructor(unit, owner, nullptr, false);
            ownDefault = true;
        }
        for (auto fn : parent.methods) {
            if (fn->special != Special::constructor) continue;
            if (fn->parameters.size() == 1) {
                if (!ownDefault) inheritConstructor(unit, owner, fn, false);
                continue;
            }
            auto first = fn->parameters[1].type;
            if (first->reference() && unit.types.plain(first->sub) == base &&
                (fn->parameters.size() == 2 || fn->parameters[2].init))
                continue;
            inheritConstructor(unit, owner, fn, false);
        }
        auto source = base->name + "::" + parent.name.text;
        if (unit.functionTemplates.contains(source)) {
            auto key = owner.type->name + "::" + owner.name.text;
            // Register template lookup even if the derived class declares
            // no templates of its own. Deduction stays in the base scope.
            unit.functionTemplates.try_emplace(key);
            auto& imported = unit.inheritedTemplates[key];
            imported.owner = owner.type;
            imported.sources.push_back(std::move(source));
        }
    }
}

void Parser::record(Ty enclosing, Access typeAccess) {
    Depth guard(*this);
    const auto kind = take().text;
    const auto initial = kind == "class" ? Access::private_ : Access::public_;
    auto attrs = attributes();
    if (kind == "union" && at("{")) fail(peek(), "anonymous unions are not supported");
    auto name = identifier();
    auto context = !enclosing && !instance ? enclosingFunction() : nullptr;
    // Namespace-scope lambdas acquire a call operator only at lowering.
    const bool local =
        context || (!enclosing && !instance &&
                    std::ranges::any_of(names, [](const auto& scope) { return scope.closureBoundary; }));
    auto key = instance ? instance->name : space + name.text;
    if (local) {
        // Local classes share the ordinary record machinery. The lexical
        // alias controls visibility, while the internal key distinguishes
        // shadowing blocks, function specializations and translation units.
        auto prior = names.back().aliases.find(name.text);
        if (prior != names.back().aliases.end()) {
            auto old = prior->second;
            if (old->tag != Tag::Record || unit.declaration(old).lexicalFunction != context ||
                unit.declaration(old).name.text != name.text)
                fail(name, "conflicting local class name");
            key = old->name;
        } else
            key = space + "$anonymous.local" + std::to_string(unit.uniqueName++) + "." + name.text;
    }
    auto type = types.get({Tag::Record, nullptr, false, 0, key});
    if (!instance && unit.classTemplates.contains(type->name))
        fail(name, "conflicting class template declaration");
    if (auto [it, added] = unit.aliases.emplace(type->name, type); !added && it->second != type)
        fail(name, "conflicting type name");
    if (attrs) unit.annotated[type] = unit.merge(unit.typeAttributes(type), attrs);
    auto [it, inserted] = unit.records.try_emplace(type->name, name, type);
    auto& owner = it->second;
    if (!inserted && owner.union_ != (kind == "union")) fail(name, "conflicting union and class tags");
    owner.union_ = kind == "union";
    owner.enclosing = enclosing;
    if (local) {
        owner.lexicalFunction = context;
        names.back().aliases[name.text] = type;
    }
    if (enclosing && !instance) unit.typeMembers[type->name] = {enclosing, typeAccess};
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
        if (owner.union_) fail(name, "a union cannot have base classes");
        auto addBase = [&](Parser& p) {
            auto visibility = p.access(initial);
            if (p.at("virtual")) fail(p.peek(), "virtual base classes are not supported");
            auto where = p.peek();
            // A base class must be known before layout, including an
            // alias or trait specialized with a dependent decltype.
            auto first = p.pos;
            auto base = p.resolveDeclaredType(p.specifier(), where);
            if (base->tag != Tag::Record || base->readOnly) fail(where, "expected a class as base");
            auto& parent = unit.record(base);
            if (parent.union_) fail(where, "cannot derive from a union");
            if (!parent.size) fail(where, "incomplete base class");
            if (parent.final_) fail(where, "cannot derive from final class");
            if (std::ranges::any_of(owner.bases, [&](auto& b) { return b.type == base; }))
                fail(where, "duplicate direct base");
            owner.bases.push_back({base, 0, visibility, p.dependent(first, p.pos)});
        };
        do {
            if (!expand(PackUse::base, addBase)) addBase(*this);
        } while (eat(","));
    }
    expect("{");
    Scope classScope(*this, type);
    auto outerInstance = std::exchange(instance, nullptr);
    std::vector<Variable*> delayed;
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
            auto check = assertion();
            check->classContext = type;
            unit.assertions.push_back(check);
            continue;
        }
        if (at("template")) {
            if (local) fail(peek(), "member template in local class");
            templateDeclaration(&owner, visibility);
            continue;
        }
        if (at("friend")) {
            friendDeclaration(owner);
            continue;
        }
        if (at("using") && peek(1).text != "enum" && peek(1).text != "namespace" && peek(2).text != "=") {
            memberUsing(owner, visibility);
            continue;
        }
        if (at("using") || at("typedef") || enumStart() || recordStart()) {
            auto previous = std::exchange(space, type->name + "::");
            if (at("using") || at("typedef"))
                alias(false, visibility);
            else if (at("enum"))
                enumeration(false, visibility);
            else
                record(type, visibility);
            space = previous;
            continue;
        }
        if (abbreviatedTemplate()) {
            if (local) fail(peek(), "member template in local class");
            templateDeclaration(&owner, visibility, true);
        } else
            member(owner, visibility, &delayed);
    }
    instance = outerInstance;
    inheritConstructors(unit, owner);
    defaultThreeWay(unit, owner);
    completeNames(owner);
    unit.layout(owner);
    // Match definitions only once every overload declared by the class is known.
    if (owner.origin == Record::Origin::primary && pattern && owner.primary == pattern->name.text)
        for (const auto& definition : pattern->memberFunctions)
            replayMemberTemplate(definition, owner);
    for (auto v : delayed)
        staticConstant(unit, type, *v);
    // A definition can also supply the type of a declaration. Leave its
    // declarators for the ordinary namespace or member parser, after the
    // class scope has closed. Preserve every original token location.
    if (!instance && (peek().kind == TokenKind::identifier || at("*") || at("&") || at("&&") || at("("))) {
        tokens.insert(tokens.begin() + pos, name);
        return;
    }
    expect(";");
}

// Keep an overload set attached to the derived type. A using-declaration
// changes name lookup and access. Constructors are handled separately.
void Parser::memberUsing(Record& owner, Access visibility) {
    expect("using");
    auto import = [&](Parser& p) {
        bool typeOnly = p.eat("typename");
        auto name = p.qualifiedName();
        Ty base = nullptr;
        bool constructorAlias = false;
        if (p.at("<") && unit.classTemplates.contains(p.templateName(name.text))) {
            base = p.specializeClass(name);
            p.expect("::");
            name = p.at("operator") ? p.operatorName() : p.identifier();
        } else {
            auto split = name.text.rfind("::");
            if (split == std::string::npos) fail(name, "expected a base member in using-declaration");
            auto qualifier = name.text.substr(0, split);
            base = p.findType(qualifier);
            name.text.erase(0, split + 2);
            constructorAlias = qualifier == name.text || qualifier.ends_with("::" + name.text);
        }
        if (!base || base->tag != Tag::Record || base == owner.type)
            fail(name, "expected a base class in using-declaration");
        auto path = unit.base(owner.type, base);
        if (!path || path->offset == none) fail(name, "expected an unambiguous base in using-declaration");
        if (!unit.accessibleBase(owner.type, *path, nullptr, owner.type))
            fail(name, "inaccessible base in using-declaration");
        if (!typeOnly && (constructorAlias || name.text == unit.record(base).name.text)) {
            if (std::ranges::find(owner.bases, base, &Base::type) == owner.bases.end())
                fail(name, "an inherited constructor must name a direct base");
            auto& bases = owner.constructorBases;
            if (std::ranges::find(bases, base) != bases.end())
                fail(name, "duplicate inherited constructor declaration");
            bases.push_back(base);
            return;
        }
        auto full = base->name + "::" + name.text;
        if (auto it = unit.aliases.find(full); it != unit.aliases.end()) {
            if (auto member = unit.typeMembers.find(full);
                member != unit.typeMembers.end() &&
                !unit.accessible(member->second.owner, member->second.access, nullptr, owner.type))
                fail(name, "inaccessible type in using-declaration");
            auto [alias, added] = unit.aliases.emplace(owner.type->name + "::" + name.text, it->second);
            if (!added && alias->second != it->second) fail(name, "type alias redefinition");
            unit.typeMembers[alias->first] = {owner.type, visibility};
            return;
        }
        if (typeOnly) fail(name, "expected a type in using-declaration");

        // Resolve an indirect base now, before template deduction or overload
        // resolution. Two inherited groups require two distinct declarations.
        auto lookup = [&](auto&& visit, Ty type) -> Ty {
            const auto& rec = unit.record(type);
            auto key = type->name + "::" + name.text;
            bool found = rec.lambda && name.text == "operator()";
            auto check = [&](Access access) {
                if (!unit.accessible(type, access, nullptr, owner.type))
                    fail(name, "inaccessible member in using-declaration");
                found = true;
            };
            if (auto field = rec.localField(name.text)) check(field->access);
            for (auto fn : rec.methods)
                if (fn->special == Special::ordinary && fn->name.text == key) check(fn->flags.access);
            if (auto it = unit.functionTemplates.find(key); it != unit.functionTemplates.end())
                for (auto& pattern : it->second)
                    check(pattern.access);
            if (auto it = rec.usingMethods.find(name.text); it != rec.usingMethods.end())
                for (auto& group : it->second)
                    check(group.access);
            if (found) return type;
            Ty result = nullptr;
            for (auto parent : rec.bases) {
                if (auto src = visit(visit, parent.type)) {
                    if (result) fail(name, "ambiguous member in using-declaration");
                    if (parent.access == Access::private_)
                        fail(name, "inaccessible base in using-declaration");
                    result = src;
                }
            }
            return result;
        };
        auto source = lookup(lookup, base);
        if (!source) fail(name, "unknown member in using-declaration");
        if (auto field = unit.record(source).localField(name.text)) {
            field->access = visibility;
            if (!owner.usingFields.emplace(name.text, *field).second)
                fail(name, "duplicate data member using-declaration");
            return;
        }
        auto& entries = owner.usingMethods[name.text];
        if (std::ranges::any_of(entries, [&](auto entry) { return entry.type == source; }))
            fail(name, "duplicate member using-declaration");
        entries.push_back({source, visibility});
    };
    do {
        if (!expand(PackUse::argument, import)) import(*this);
    } while (eat(","));
    expect(";");
}

void Parser::friendDeclaration(Record& owner) {
    expect("friend");
    auto ns = space;
    if (owner.enclosing) {
        auto type = owner.enclosing;
        while (unit.record(type).enclosing)
            type = unit.record(type).enclosing;
        auto split = type->name.rfind("::");
        ns = split == std::string::npos ? "" : type->name.substr(0, split + 2);
    }
    const bool isUnion = at("union");
    const bool tagged = eat("struct") || eat("class") || eat("union");
    if (tagged) {
        auto name = qualifiedName();
        auto type = at("<") ? specializeClass(name) : findType(name.text);
        if (!type && name.text.find("::") == std::string::npos) {
            type = types.get({Tag::Record, nullptr, false, 0, ns + name.text});
            unit.aliases.emplace(type->name, type);
            unit.records.try_emplace(type->name, name, type).first->second.union_ = isUnion;
        }
        if (!type || type->tag != Tag::Record) fail(name, "expected friend class");
        if (unit.declaration(type).union_ != isUnion) fail(name, "conflicting union and class tags");
        owner.friendTypes.push_back(type);
        expect(";");
        return;
    }
    auto start = pos;
    auto spec = flags();
    auto typeOnly = pos == start;
    auto result = specifier();
    if (typeOnly && eat(";")) {
        // A substituted friend type grants access to that specialization
        // alone. A non-class type in such a declaration is ignored.
        if (result->tag == Tag::Record) owner.friendTypes.push_back(types.plain(result));
        return;
    }
    auto d = declarator(result);
    if (d.type->tag != Tag::Function || spec.internal) fail(d.name, "expected friend function");
    d.name.text = ns + d.name.text;
    unit.names.insert(d.name.text);
    auto index = unit.functions.size();
    if (!function(std::move(d), spec)) expect(";");
    owner.friendFunctions.push_back(&unit.functions.at(index));
}

// A qualified declarator enters the class after its name. Template
// arguments, parameter types, trailing return types and the definition
// can all refer to the injected class name of a concrete specialization.
Ty Parser::memberScope(const Token& name, std::optional<Scope>& scope) {
    auto split = name.text.rfind("::");
    if (split == std::string::npos) return nullptr;
    Ty type = findType(name.text.substr(0, split));
    if (!type || type->tag != Tag::Record) return nullptr;
    scope.emplace(*this, type);
    const auto& owner = unit.declaration(type);
    if (!owner.primary.empty()) names.back().aliases[owner.name.text] = type;
    return type;
}

// Constructors, destructors and conversions have no leading return type.
// Look ahead without consuming a qualified type in a regular declaration.
bool Parser::qualifiedSpecial(Flags spec) {
    std::size_t member = at("::");
    auto name = peek(member);
    bool specialized = false;
    for (;;) {
        if (peek(member).kind != TokenKind::identifier) return false;
        ++member;
        if (peek(member).text == "<") {
            specialized = true;
            ++member;
            TemplateNesting nesting{1};
            while (!nesting.at(0)) {
                if (!nesting.valid() || peek(member).kind == TokenKind::end) return false;
                nesting.accept(peek(member++).text);
            }
        }
        if (peek(member).text != "::") return false;
        ++member;
        if (peek(member).text == "operator" || peek(member).text == "~" || peek(member + 1).text == "(")
            break;
        if (specialized && peek(member).text == "template") ++member;
    }
    Ty type{};
    if (specialized) {
        std::vector<Token> path(tokens.begin() + pos, tokens.begin() + pos + member - 1);
        path.push_back({TokenKind::end, {}, name.location});
        Parser prefix(unit, std::move(path));
        prefix.space = space;
        prefix.names = names;
        prefix.depth = depth;
        type = prefix.specifier();
        if (!prefix.end()) return false;
    } else {
        std::string path;
        for (std::size_t i = 0; i < member - 1; ++i)
            path += peek(i).text;
        type = findType(path);
    }
    if (!type || type->tag != Tag::Record) return false;
    auto& owner = unit.record(type);
    bool conversion = peek(member).text == "operator";
    if (!conversion && peek(member + (peek(member).text == "~")).text != owner.name.text) return false;
    if (!owner.size) fail(name, "incomplete class in member definition");
    if (!type->name.starts_with(space)) fail(name, "definition outside the enclosing namespace");
    for (auto outer = type; outer; outer = unit.record(outer).enclosing)
        if (unit.record(outer).templatedBody())
            fail(name, "member of a class template requires a separate template head");
    pos += member;
    // The conversion target is looked up inside the declaring class,
    // including private aliases and the injected specialization name.
    Scope memberScope(*this, type);
    if (!owner.primary.empty()) names.back().aliases[owner.name.text] = type;
    if (conversion && !startsType(1)) fail(peek(1), "expected a conversion target type");
    specialMember(owner, spec);
    return true;
}

Ty Parser::conversionType() {
    auto start = peek();
    auto to = specifier();
    while (eat("*"))
        to = types.qualified(types.pointer(to), eat("const"));
    if (eat("&"))
        to = types.reference(to);
    else if (eat("&&"))
        to = types.reference(to, true);
    if (to->undeduced() || to->tag == Tag::Array || to->tag == Tag::Function)
        fail(start, "invalid conversion type");
    return to;
}

void Parser::specialMember(Record& owner, Flags spec) {
    if (!at("operator")) {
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
        auto to = conversionType();
        name.text += " " + describe(to);
        expect("(");
        expect(")");
        if (!function({name, types.function(to, {}), {}}, spec, &owner, Special::conversion)) expect(";");
        return;
    }
}

void Parser::member(Record& owner, Access visibility, std::vector<Variable*>* delayed) {
    bool explicitSpecifier = false;
    auto spec = flags(&explicitSpecifier);
    spec.access = visibility;
    const bool noUniqueAddress = spec.attributes && spec.attributes->noUniqueAddress;
    if (noUniqueAddress &&
        (spec.internal || at("~") || at("operator") || (at(owner.name.text) && peek(1).text == "(")))
        fail(peek(), "no_unique_address requires a non-static data member");
    if ((at(owner.name.text) && peek(1).text == "(") || (at("operator") && startsType(1)))
        return specialMember(owner, spec);
    if (explicitSpecifier) fail(peek(), "explicit requires a constructor or conversion function");
    if (at("~")) return specialMember(owner, spec);
    auto typeStart = pos;
    auto base = specifier(false, &spec);
    bool dependentBase = dependent(typeStart, pos);
    do {
        auto declaratorStart = pos;
        auto d = declarator(base, at(":"));
        // A data member takes part in layout immediately. Resolve aliases
        // such as decltype(declval<T&>().begin()) in the class context,
        // while preserving deferred member-function signatures.
        if (d.type->tag != Tag::Function) d.type = resolveDeclaredType(d.type, d.name);
        auto flags = spec;
        if (attributeStart()) {
            auto local = attributes(false, true);
            if (local->noUniqueAddress && noUniqueAddress)
                fail(d.name, "duplicate attribute 'no_unique_address'");
            if (local->noUniqueAddress && spec.internal)
                fail(d.name, "no_unique_address requires a non-static data member");
            flags.attributes = unit.merge(spec.attributes, local);
        }
        BitField bits;
        if (eat(":")) {
            if (spec.internal || spec.constant || spec.staticInit || spec.virtual_)
                fail(d.name, "bit-field requires a non-static data member");
            if (flags.attributes && flags.attributes->noUniqueAddress)
                fail(d.name, "no_unique_address cannot be applied to a bit-field");
            if (!d.type->integral() && d.type->tag != Tag::Enum)
                fail(d.name, "bit-field requires an integral or enumeration type");
            auto width = expr(3); // leave the default member initializer for initializer()
            auto n = evaluateConstant(unit, width, owner.type);
            if (!n.type->integral() || n.bits > 64)
                fail(width->token, "bit-field width must be an integral constant between 0 and 64");
            if (d.name.text.empty()) {
                if (spec.mutable_ || readOnly(d.type)) fail(d.name, "qualified unnamed bit-field");
                if (!at(",") && !at(";")) fail(peek(), "unnamed bit-field cannot have an initializer");
                owner.bitPadding.emplace_back(owner.fields.size(), Index(n.bits));
                continue;
            }
            if (!n.bits) fail(d.name, "zero width requires an unnamed bit-field");
            bits.width = Index(n.bits);
        }
        if (d.type->tag == Tag::Function) {
            if (flags.attributes && flags.attributes->noUniqueAddress)
                fail(d.name, "no_unique_address requires a non-static data member");
            d.dependentResult = dependentBase;
            if (function(std::move(d), flags, &owner)) return;
            continue;
        }
        if (spec.staticInit && (!spec.internal || spec.constant))
            fail(d.name, "constinit requires static storage and cannot be constexpr");
        bool deduceConstant =
            spec.internal && (spec.constant || spec.staticInit) &&
            (d.type->tag == Tag::Auto || (d.type->reference() && d.type->sub->tag == Tag::Auto));
        if (d.type->tag == Tag::Void || (d.type->undeduced() && !deduceConstant))
            fail(d.name, "invalid member type");
        if (spec.virtual_) fail(d.name, "invalid data member specifier");
        if (spec.mutable_ && (spec.constant || spec.internal || d.type->reference() || readOnly(d.type)))
            fail(d.name, "mutable requires a non-static, non-const data member without reference type");
        if (spec.constant) d.type = types.qualified(d.type);
        if (spec.internal) {
            if (owner.lexicalFunction ||
                std::ranges::any_of(names, [](const auto& scope) { return scope.closureBoundary; }))
                fail(d.name, "static data member in local class");
            d.name.text = instance ? instance->name : owner.type->name + "::" + d.name.text;
            Variable v{d.name, d.type, initializer(), flags};
            bool definition = spec.constant || spec.inlined || v.init;
            if (!unit.staticMembers
                     .emplace(d.name.text,
                              StaticMember{owner.type, d.type, visibility, definition, spec.staticInit})
                     .second)
                fail(d.name, "duplicate static data member");
            unit.names.insert(d.name.text);
            if (!definition) continue;
            auto& stored = unit.globals.emplace_back(std::move(v));
            if (spec.constant || (stored.init && d.type->readOnly &&
                                  (d.type->integral() || d.type->tag == Tag::Enum))) {
                const auto* primary = owner.origin == Record::Origin::primary ? pattern : nullptr;
                if (delayed && ((d.type->memberPointer() && d.type->name == owner.type->name) ||
                                needsLayout(stored.init, owner.type, *delayed, primary)))
                    delayed->push_back(&stored);
                else
                    staticConstant(unit, owner.type, stored);
            }
        } else {
            if (std::ranges::any_of(owner.fields,
                                    [&](auto& item) { return item.var.name.text == d.name.text; }))
                fail(d.name, "duplicate data member");
            auto dependentField = dependentBase || dependent(declaratorStart, pos);
            owner.fields.push_back({{d.name, d.type, initializer(), flags}, 0});
            auto& field = owner.fields.back().var;
            field.bits = bits;
            field.dependent = dependentField;
        }
    } while (eat(","));
    expect(";");
}

LiteralKind Parser::literalKind(const Token& name, std::span<const Variable> parameters) const {
    if (std::ranges::any_of(parameters, [](const Variable& var) { return var.init; }))
        fail(name, "literal operators cannot have default arguments");
    const auto count = parameters.size();
    const auto first = count ? types.plain(parameters.front().type) : types.unit;
    const bool text = first == types.pointer(types.qualified(types.character));
    if (count == 1) {
        if (first == types.natural) return LiteralKind::integer;
        if (first == types.real) return LiteralKind::floating;
        if (first == types.character) return LiteralKind::character;
        if (text) return LiteralKind::raw;
    }
    if (count == 2 && text && types.plain(parameters[1].type) == types.natural) return LiteralKind::string;
    fail(name, "invalid literal operator parameters");
}

void Parser::registerLiteral(const Token& name, LiteralKind kind) {
    if ((kind == LiteralKind::raw && unit.literalOperators.contains({name.text, LiteralKind::digits})) ||
        (kind == LiteralKind::digits && unit.literalOperators.contains({name.text, LiteralKind::raw})))
        fail(name, "raw literal operator conflicts with literal operator template");
    unit.literalOperators.emplace(name.text, kind);
}

RefQualifier Parser::refQualifier() {
    auto ref = RefQualifier::none;
    if (eat("&"))
        ref = RefQualifier::lvalue;
    else if (eat("&&"))
        ref = RefQualifier::rvalue;
    if (at("volatile")) fail(peek(), "volatile member functions are not supported");
    if (at("&") || at("&&") || at("const")) fail(peek(), "invalid member function qualifiers");
    return ref;
}

Function* Parser::memberDeclaration(const Record& owner, const Decl& d, Special special, bool constant,
                                    RefQualifier ref) {
    auto full = owner.type->name + "::" + d.name.text;
    for (auto fn : owner.methods) {
        if (fn->name.text != full || fn->special != special || fn->refQualifier != ref) continue;
        auto skip = std::size_t(fn->method());
        if (fn->parameters.size() != skip + d.parameters.size()) continue;
        if (constant != (fn->method() && fn->parameters.front().type->sub->readOnly)) continue;
        if (std::equal(d.parameters.begin(), d.parameters.end(), fn->parameters.begin() + skip,
                       [](const Variable& a, const Variable& b) { return a.type == b.type; }))
            return fn;
    }
    return nullptr;
}

// Consume the unavailable declaration without parsing a dependent body.
// The caller owns the final semicolon of a prototype or a deleted definition.
bool Parser::skipInactiveMember(Special special) {
    pendingPacks.clear();
    if (eat("=")) {
        if (!eat("default") && !eat("delete")) fail(peek(), "expected default or delete");
        return false;
    }
    if (at(";")) return false;
    if (special == Special::constructor) constructorInitializers();
    auto start = peek();
    templateBody(start, false);
    return true;
}

bool Parser::function(Decl d, Flags spec, Record* owner, Special special) {
    if (!d.parameters.empty() && d.parameters.front().flags.explicit_) {
        if (!owner || spec.internal || spec.virtual_ || special != Special::ordinary)
            fail(d.name, "explicit object parameter requires a non-static, non-virtual member function");
        auto object = d.parameters.front().type;
        if (object->reference()) object = object->sub;
        if (object->tag != Tag::Record || !unit.base(object, owner->type))
            rejectOperand(substituting, d.name, "invalid explicit object parameter type");
        // The declared object argument is already part of the signature.
        // Keep normal member access checking, but no implicit this pointer.
        spec.internal = true;
        if (d.name.text == "operator=") fail(d.name, "explicit object assignment is not supported");
    }
    if (d.name.text == "operator<=>" || d.name.text.ends_with("::operator<=>")) {
        bool explicitObject = !d.parameters.empty() && d.parameters.front().flags.explicit_;
        if ((owner && spec.internal && !explicitObject) ||
            d.parameters.size() + std::size_t(owner && !explicitObject) != 2)
            fail(d.name, "three-way comparison requires two operands");
        if (std::ranges::any_of(d.parameters, [](auto& p) { return p.init; }))
            fail(d.name, "three-way comparison cannot have a default argument");
        if (!owner && std::ranges::none_of(d.parameters, [](auto& p) {
                auto type = p.type->reference() ? p.type->sub : p.type;
                return type->operatorOperand();
            }))
            rejectOperand(substituting, d.name, "operator<=> requires a class or enum operand");
    }
    if (d.name.text.contains("operator\"\"")) {
        if (owner || enclosingClass()) fail(d.name, "literal operators must be namespace-scope functions");
        if (!instance) registerLiteral(d.name, literalKind(d.name, d.parameters));
    }
    if (spec.mutable_) fail(d.name, "mutable requires a non-static data member");
    if (spec.staticInit) fail(d.name, "constinit requires a variable");
    bool isConst = eat("const");
    auto ref = refQualifier();
    if (!owner || spec.internal || special == Special::constructor || special == Special::destructor) {
        if (isConst) fail(d.name, "invalid const qualifier");
        if (ref != RefQualifier::none) fail(d.name, "ref-qualifier requires a non-static member function");
    }
    if (special != Special::ordinary && spec.internal) fail(d.name, "invalid static special member");
    Ty result = d.type->sub;
    if (eat("->")) {
        if (result != types.deduced || spec.placeholder) fail(d.name, "trailing return type requires auto");
        Scope parameters(*this);
        if (substituting)
            for (const auto& p : d.parameters)
                declareLocal(p.name, p.type);
        auto first = pos;
        result = trailingReturnType(&spec);
        d.dependentResult = dependent(first, pos);
    }
    const MemberConstraint* restriction = nullptr;
    if (at("requires")) {
        if (!pattern) fail(peek(), "requires-clause needs a function template");
        if (pattern->record) {
            if (!owner || !owner->templatedBody()) fail(peek(), "requires-clause needs a templated member");
            if (spec.virtual_) fail(peek(), "a virtual function cannot have a requires-clause");
            if (special == Special::destructor || special == Special::conversion)
                fail(peek(), "constraints on destructors and conversion functions are not supported");
            auto first = pos;
            if (!trailingConstraint(d.parameters)) {
                bool ctor = special == Special::constructor;
                auto& params = d.parameters;
                if ((ctor || d.name.text == "operator=") && !params.empty() &&
                    (params.size() == 1 || params[1].init)) {
                    auto p = params.front().type;
                    if ((!ctor || p->reference()) &&
                        types.plain(p->reference() ? p->sub : p) == owner->type) {
                        if (p->tag == Tag::RReference)
                            owner->inactive.move = true;
                        else if (ctor)
                            owner->inactive.copyConstructor = true;
                        else
                            owner->inactive.copyAssignment = true;
                    }
                }
                return skipInactiveMember(special);
            }
            Tokens body = Tokens(tokens).subspan(first + 1, pos - first - 1);
            auto normal = normalize(*pattern, body);
            restriction = &unit.memberConstraints.emplace_back(std::vector<Token>(body.begin(), body.end()),
                                                               std::move(normal));
        } else if (!trailingConstraint(d.parameters))
            rejectOperand(substituting, d.name, "function constraints not satisfied");
    }
    substituting = false;
    if (result->undeduced() && result->tag != Tag::Auto && !result->pointer() && !result->reference())
        fail(d.name, "unsupported auto return declarator");
    if (!owner) {
        auto pos = d.name.text.rfind("::");
        if (pos != std::string::npos) unit.adlNames.insert(d.name.text.substr(pos + 2));
    }
    Function* prior = nullptr;
    if (owner && owner->size && !instance) {
        bool self = !d.parameters.empty() && d.parameters.front().flags.explicit_;
        if ((spec.internal && !self) || spec.virtual_ || spec.explicit_)
            fail(d.name, "invalid out-of-class specifier");
        prior = memberDeclaration(*owner, d, special, isConst, ref);
        if (!prior)
            fail(d.name,
                 "no matching member declaration for '" + owner->type->name + "::" + d.name.text + "'");
        if (prior->type->sub != result) fail(d.name, "conflicting function return type");
        if (prior->body || prior->flags.deleted) fail(d.name, "member function redefinition");
        if (prior->flags.constant != spec.constant || prior->flags.immediate != spec.immediate)
            fail(d.name, "inconsistent constexpr specifier");
        spec.internal = prior->flags.internal;
    }
    if (owner) {
        if (!spec.internal) {
            Token self = d.name;
            self.text = "this";
            d.parameters.insert(d.parameters.begin(),
                                {self, types.pointer(types.qualified(owner->type, isConst))});
        }
        d.name.text = instance ? instance->name : owner->type->name + "::" + d.name.text;
        while (at("override") || at("final")) {
            if (take().text == "override")
                spec.override_ = true;
            else
                spec.final_ = true;
        }
    }
    if ((spec.virtual_ || spec.override_ || spec.final_) &&
        (!owner || instance || spec.internal || special == Special::constructor))
        fail(d.name, "invalid virtual specifier");
    if (prior) {
        // Keep the original declaration in place. Virtual tables and
        // overload groups already refer to it by pointer.
        for (std::size_t i = 0; i < d.parameters.size(); ++i) {
            auto& original = prior->parameters[i];
            auto& incoming = d.parameters[i];
            if (incoming.init && original.init) fail(incoming.name, "repeated default argument");
            if (!incoming.init) incoming.init = original.init;
        }
        prior->parameters = std::move(d.parameters);
        prior->flags.inlined |= spec.inlined;
        prior->flags.attributes = unit.merge(prior->flags.attributes, spec.attributes);
        if (at(";") && prior->templateUse != TemplateUse::specialization)
            fail(d.name, "out-of-class declaration requires a definition");
    } else {
        std::vector<Ty> signature;
        for (const auto& param : d.parameters)
            signature.push_back(param.type);
        auto type = types.function(result, std::move(signature));
        if (instance && instance->function &&
            ((pattern && !pattern->record) ||
             instance->function->templateUse == TemplateUse::specialization)) {
            prior = instance->function;
            if (prior->templateUse == TemplateUse::specialization) {
                if (prior->flags.constant != spec.constant || prior->flags.immediate != spec.immediate)
                    fail(d.name, "inconsistent constexpr specifier");
                spec.inlined |= prior->flags.inlined;
            }
            if (prior->type != type || prior->refQualifier != ref || prior->body || prior->flags.deleted)
                fail(d.name, "conflicting function template definition");
            prior->name = d.name;
            prior->parameters = std::move(d.parameters);
            spec.attributes = unit.merge(prior->flags.attributes, spec.attributes);
            prior->flags = spec;
        } else
            prior = &unit.functions.emplace_back(d.name, type, std::move(d.parameters), nullptr, spec,
                                                 owner ? owner->type : nullptr, special);
        prior->refQualifier = ref;
        prior->restriction = restriction;
        prior->dependentResult = d.dependentResult;
        if (instance) {
            instance->function = prior;
            prior->templateInstance = true;
        } else if (owner)
            owner->methods.push_back(prior);
    }
    auto& fn = *prior;
    if (!owner && !instance) unit.history.add(fn, enclosingClass());
    if (owner && !owner->size && !at(";")) fn.flags.inlined = true;
    if (eat("=")) {
        if (eat("default")) {
            if (!owner || special == Special::conversion ||
                (special == Special::ordinary && !fn.name.text.ends_with("::operator==") &&
                 !fn.name.text.ends_with("::operator<=>") && !fn.name.text.ends_with("::operator=")))
                fail(d.name, "unsupported defaulted function");
            fn.flags.defaulted = true;
            if (special == Special::destructor && owner->size) {
                // Defaulted after the first declaration: the definition
                // must be valid here and acts like a user-provided empty
                // body. It is neither trivial nor implicitly inline.
                if (!destructible(unit, owner->type, nullptr, owner->type))
                    fail(d.name, "out-of-class defaulted destructor would be deleted");
                fn.flags.defaulted = false;
            }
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
    names.back().function = &fn;
    names.back().packs = std::exchange(pendingPacks, {});
    for (auto& p : fn.parameters) {
        p.local = declareLocal(p.name, p.type);
        if (p.local) p.local->dependent = p.dependent;
    }
    if (special == Special::constructor && eat(":")) {
        auto addInitializer = [&](Parser& p) {
            auto member = p.peek();
            if (p.startsType(0, TypeUse::expression)) {
                auto base = p.specifier();
                if (base->tag != Tag::Record) fail(member, "expected a class in base initializer");
                member.text = base->name;
            } else
                member = p.qualifiedName();
            if (!p.at("(") && !p.at("{")) fail(member, "expected member initializer");
            if (std::ranges::any_of(fn.members, [&](auto& m) { return m.first.text == member.text; }))
                fail(member, "duplicate member initializer");
            if (owner->union_ && !fn.members.empty())
                fail(member, "cannot initialize multiple union members");
            fn.members.emplace_back(member, p.initializer());
        };
        do {
            if (!expand(PackUse::argument, addInitializer)) addInitializer(*this);
        } while (eat(","));
        if (!at("{")) fail(peek(), "expected constructor body");
    }
    if (!at("{")) return false;
    // An ordinary declaration may mention an incomplete class by value.
    // A template's selected definition performs this check with its body.
    if (!pattern) unit.requireSignature(fn);
    // Instantiating a class makes a member's declaration available, not its
    // definition. A later member-class specialization may still be selected
    // inside this function. Keep the ordinary method's overload rank.
    bool functionTemplate = pattern && !pattern->record && instance && instance->function == &fn;
    bool classMethod = pattern && pattern->record && owner && owner->templatedBody();
    fn.body =
        special == Special::ordinary && (functionTemplate || classMethod) ? deferBody() : functionBody();
    return true;
}

} // namespace advcc::cpp
