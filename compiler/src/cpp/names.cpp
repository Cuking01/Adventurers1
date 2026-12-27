#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

// Associated namespaces of records, their bases, template arguments and
// enclosing classes. Walk each type once, including recursive pointer types.
std::set<std::string> Unit::associated(const std::string& name, std::vector<Ty> types) const {
    std::set<std::string> matches;
    std::set<Ty> visited;
    auto addNamespace = [&](const std::string& type) {
        if (auto pos = type.rfind("::"); pos != std::string::npos) {
            auto full = type.substr(0, pos + 2) + name;
            if (names.contains(full)) matches.insert(std::move(full));
        }
    };
    while (!types.empty()) {
        auto type = types.back();
        types.pop_back();
        if (!type || !visited.insert(type).second) continue;
        if (type->memberPointer()) {
            types.push_back(memberClass(type));
            types.push_back(type->sub);
            continue;
        }
        if (type->pointer() || type->reference() || type->tag == Tag::Array || type->tag == Tag::Function) {
            types.push_back(type->sub);
            types.insert(types.end(), type->parameters.begin(), type->parameters.end());
            continue;
        }
        if (type->tag == Tag::Record) {
            const auto& cls = record(type);
            for (auto b : cls.bases)
                types.push_back(b.type);
            for (auto arg : cls.arguments) {
                if (arg.primary) {
                    if (arg.primary->owner)
                        types.push_back(arg.primary->owner);
                    else
                        addNamespace(arg.primary->name.text);
                } else if (!arg.value)
                    types.push_back(arg.type);
            }
            if (cls.enclosing) {
                types.push_back(cls.enclosing);
                continue;
            }
        } else if (type->tag != Tag::Enum)
            continue;
        addNamespace(type->name);
    }
    return matches;
}

bool Parser::known(const std::string& name) const {
    return unit.names.contains(name) || unit.aliases.contains(name) || unit.constants.contains(name) ||
           unit.namespaces.contains(name);
}

// Resolve from the innermost block out. Leave unqualified local names in the
// AST; the generator handles their storage and implicit member lookup.
std::string Parser::resolveName(const std::string& name) const {
    auto result = lexicalName(name);
    if (!result.contains("::")) return result;
    // An alias can itself qualify a nested type, static member or enum.
    // Replace at most one qualifier per source component.
    for (auto split = result.find("::"); split != std::string::npos; split = result.find("::", split + 2)) {
        auto prefix = result.substr(0, split);
        Ty type = nullptr;
        for (auto scope = names.rbegin(); scope != names.rend(); ++scope) {
            if (scope->locals.contains(prefix)) return result;
            if (auto it = scope->aliases.find(prefix); it != scope->aliases.end()) {
                type = it->second;
                break;
            }
        }
        if (!type) {
            if (auto it = unit.aliases.find(prefix); it != unit.aliases.end()) type = it->second;
        }
        if (!type || (type->tag != Tag::Record && type->tag != Tag::Enum)) continue;
        if (type->tag == Tag::Record && !unit.record(type).bases.empty()) {
            auto end = result.find("::", split + 2);
            auto suffix = result.substr(split, end - split);
            // Static constants and inherited aliases use the original
            // declaring class. Instance fields and methods are resolved
            // later, with a receiver, by the generator.
            auto declaring = [&](auto&& visit, Ty current) -> Ty {
                if (known(current->name + suffix)) return current;
                Ty found = nullptr;
                for (auto b : unit.record(current).bases) {
                    if (auto parent = visit(visit, b.type)) {
                        if (found && parent != found) return nullptr;
                        found = parent;
                    }
                }
                return found;
            };
            if (auto base = declaring(declaring, type)) type = base;
        }
        result.replace(0, split, type->name);
        split = type->name.size();
    }
    return result;
}

namespace {
// Keep instance and ambiguous names implicit for normal member lookup.
// Only a unique, accessible static declaration can be named without this.
struct MemberName {
    bool found{};
    Ty staticOwner{};
};
MemberName findMember(const Unit& unit, Ty owner, const std::string& name, Ty context) {
    const auto& rec = unit.record(owner);
    auto qualified = owner->name + "::" + name;
    if (unit.staticMembers.contains(qualified)) return {true, owner};
    if (rec.usingMethods.contains(name) || unit.functionTemplates.contains(qualified)) return {true};
    for (auto fn : rec.methods)
        if (fn->special == Special::ordinary && fn->name.text == qualified)
            return {true, unit.staticMember(owner, name, true) ? owner : nullptr};
    for (const auto& field : rec.fields)
        if (field.var.name.text == name) return {true};
    MemberName result;
    for (auto base : rec.bases) {
        auto inherited = findMember(unit, base.type, name, context);
        if (!inherited.found) continue;
        if (!inherited.staticOwner || (result.found && result.staticOwner != inherited.staticOwner) ||
            !unit.accessible(owner, base.access, nullptr, context))
            return {true};
        result = inherited;
    }
    return result;
}
} // namespace

bool Unit::staticUse(Ty owner, const std::string& name) const {
    // A parsed expression already carries a qualified name. A deferred
    // generic lambda still has the source token at capture discovery time.
    if (auto pos = name.rfind("::"); pos != std::string::npos) {
        if (staticMembers.contains(name)) return true;
        auto it = records.find(name.substr(0, pos));
        return it != records.end() && staticMember(it->second.type, name.substr(pos + 2), true);
    }
    return findMember(*this, owner, name, owner).staticOwner != nullptr;
}

std::string Parser::lexicalName(const std::string& name) const {
    auto head = name.substr(0, name.find("::"));
    for (auto i = names.rbegin(); i != names.rend(); ++i) {
        if (i->locals.contains(head) || i->aliases.contains(head)) return name;
        if (auto it = i->imports.find(head); it != i->imports.end())
            return it->second + name.substr(head.size());
        for (Ty owner = i->owner; owner; owner = unit.record(owner).enclosing) {
            // A template constructor is indexed like a member template,
            // but the injected class name still denotes the type.
            if (name == unit.record(owner).name.text && unit.record(owner).primary.empty())
                return owner->name;
            auto full = owner->name + "::" + name;
            if (known(full) || known(owner->name + "::" + head)) return full;
            if (head == name) {
                auto member = findMember(unit, owner, name, owner);
                if (member.staticOwner) return member.staticOwner->name + "::" + name;
                if (member.found) return name;
            }
        }
    }
    for (auto prefix = space; !prefix.empty();) {
        if (known(prefix + name) || known(prefix + head)) return prefix + name;
        prefix.resize(prefix.size() - 2);
        auto p = prefix.rfind("::");
        prefix.resize(p == std::string::npos ? 0 : p + 2);
    }
    if (known(name) || known(head)) return name;
    for (auto i = names.rbegin(); i != names.rend(); ++i)
        for (auto& ns : i->usingSpaces)
            if (known(ns + name) || known(ns + head)) return ns + name;
    return name;
}

Ty Parser::enclosingClass() const {
    for (auto i = names.rbegin(); i != names.rend(); ++i)
        if (i->owner) return i->owner;
    return nullptr;
}

// Inside a class template, Box denotes this specialization while Box<U>
// names the primary template even when Box lives inside a namespace.
std::string Parser::templateName(const std::string& name) const {
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        if (it->locals.contains(name)) break;
        auto alias = it->aliases.find(name);
        if (alias == it->aliases.end()) continue;
        if (auto type = alias->second; type->tag == Tag::Record) {
            auto& record = unit.declaration(type);
            if (record.name.text == name && !record.primary.empty()) return record.primary;
        }
        break;
    }
    return resolveName(name);
}

LocalBinding* Parser::declareLocal(const Token& name, Ty type) {
    auto [it, added] = names.back().locals.try_emplace(name.text, nullptr);
    if (!added) return nullptr;
    return it->second = &unit.bindings.emplace_back(type);
}

// Resolve id-expressions immediately when the declaration already has a
// concrete type. Besides keeping aliases bound across shadowing, this lets
// constexpr function bodies use traits on their parameters during parsing.
Ty Parser::declaredType(E e) {
    if (e->form != Form::name || e->type || !e->arguments.empty() || e->token.text == "this") return nullptr;
    auto& name = e->token.text;
    auto knownType = [&](Ty type) -> Ty {
        if (!type || type->needsLookup() || type->undeduced() || (type->tag == Tag::Array && !type->count))
            return nullptr;
        return e->parenthesized ? types.reference(type) : type;
    };
    for (auto i = names.rbegin(); i != names.rend(); ++i) {
        if (auto item = i->locals.find(name); item != i->locals.end()) {
            auto type = knownType(item->second->type);
            // Eager decltype queries never reach Generator::lookup.
            if (type) item->second->typeUse = true;
            return type;
        }
        // The closure may expose a different cv-qualification. Members
        // and implicit captures require the actual receiver.
        if (i->owner || i->closureBoundary) return nullptr;
    }
    if (auto it = unit.staticMembers.find(name);
        it != unit.staticMembers.end() &&
        !unit.accessible(it->second.owner, it->second.access, nullptr, enclosingClass()))
        rejectOperand(substituting, e->token, "inaccessible static data member");
    if (auto pos = name.rfind("::"); pos != std::string::npos) {
        auto it = unit.records.find(name.substr(0, pos));
        if (it != unit.records.end()) {
            auto& rec = unit.record(it->second.type);
            for (auto& field : rec.fields) {
                if (field.var.name.text != name.substr(pos + 2)) continue;
                if (!unit.accessible(rec.type, field.var.flags.access, nullptr, enclosingClass()))
                    rejectOperand(substituting, e->token, "inaccessible data member");
                return knownType(field.var.type);
            }
        }
    }
    for (auto i = unit.globals.rbegin(); i != unit.globals.rend(); ++i)
        if (i->name.text == name) return knownType(i->type);
    if (auto it = unit.constantObjects.find(name); it != unit.constantObjects.end())
        return knownType(it->second.type);
    return nullptr;
}

Ty Parser::findType(const std::string& name) const {
    for (auto i = names.rbegin(); i != names.rend(); ++i) {
        if (i->locals.contains(name)) return nullptr;
        if (auto it = i->aliases.find(name); it != i->aliases.end()) return it->second;
    }
    auto it = unit.aliases.find(resolveName(name));
    return it == unit.aliases.end() ? nullptr : it->second;
}

// Check access only for an actual type-id, never during parsing lookahead.
Ty Parser::namedType(const Token& name) const {
    auto type = findType(name.text);
    if (!type || !name.text.contains("::")) return type;
    auto it = unit.typeMembers.find(resolveName(name.text));
    if (it == unit.typeMembers.end()) return type;
    auto [owner, access] = it->second;
    auto context = enclosingClass();
    if (!unit.accessible(owner, access, nullptr, context))
        rejectOperand(substituting, name, "inaccessible member type '" + name.text + "'");
    if (auto from = findType(name.text.substr(0, name.text.rfind("::"))); from && from != owner)
        if (auto path = unit.base(from, owner); path && !unit.accessibleBase(from, *path, nullptr, context))
            rejectOperand(substituting, name, "inaccessible base in nested type");
    return type;
}

std::string Parser::memberKey(Unit& unit, Ty owner, const Token& name) {
    if (owner->tag != Tag::Record && owner->tag != Tag::Enum)
        fail(name, "expected class or enum before '::'");
    return Parser(unit, {}).resolveName(owner->name + "::" + name.text);
}

Token Parser::referenceName() {
    auto absolute = at("::");
    auto name = qualifiedName();
    if (!absolute) name.text = resolveName(name.text);
    return name;
}

void Parser::namespaceBlock() {
    Depth nesting(*this);
    auto atNamespace = expect("namespace");
    auto previous = space;
    bool anonymous = at("{");
    std::string path = anonymous ? "$anonymous" : qualifiedName().text;
    if (eat("=")) {
        auto target = referenceName();
        if (!unit.namespaces.contains(target.text)) fail(target, "unknown namespace");
        names.back().imports[path] = target.text;
        expect(";");
        return;
    }
    unit.namespaces.insert(space + path);
    space += path + "::";
    if (anonymous) names.back().usingSpaces.push_back(space);
    Scope scope(*this);
    expect("{");
    while (!eat("}")) {
        if (end()) fail(atNamespace, "unterminated namespace");
        global();
    }
    space = previous;
}

void Parser::usingEnum(bool local) {
    auto name = qualifiedName();
    auto type = findType(name.text);
    if (!type || type->tag != Tag::Enum) fail(name, "using enum requires an enumeration");
    auto& scope = names.back();
    for (const auto& item : unit.enumerators.at(type->name)) {
        auto target = type->name + "::" + item;
        auto [pos, inserted] = scope.imports.emplace(item, target);
        if ((!inserted && pos->second != target) || scope.locals.contains(item) ||
            scope.aliases.contains(item))
            fail(name, "conflicting enumerator '" + item + "'");
        if (!local) {
            auto key = space + item;
            if (known(key) && (!unit.constants.contains(key) || unit.constants.at(key).type != type))
                fail(name, "conflicting enumerator '" + item + "'");
            unit.constants.emplace(key, unit.constants.at(target));
        }
    }
    expect(";");
}

Ty Parser::alias(bool local, Access typeAccess) {
    Token name;
    Ty type;
    if (eat("using")) {
        if (eat("enum")) {
            usingEnum(local);
            return nullptr;
        }
        if (eat("namespace")) {
            auto target = referenceName();
            if (!unit.namespaces.contains(target.text)) fail(target, "unknown namespace");
            names.back().usingSpaces.push_back(target.text + "::");
            expect(";");
            return nullptr;
        }
        if (peek(1).text != "=") {
            auto target = referenceName();
            auto split = target.text.rfind("::");
            if (split == std::string::npos || !known(target.text)) fail(target, "unknown using declaration");
            auto shortName = target.text.substr(split + 2);
            names.back().imports[shortName] = target.text;
            if (!local && unit.aliases.contains(target.text))
                unit.aliases.emplace(space + shortName, unit.aliases.at(target.text));
            expect(";");
            return nullptr;
        }
        name = identifier();
        expect("=");
        type = typeId();
    } else {
        expect("typedef");
        auto d = declarator(specifier());
        name = d.name;
        type = d.type;
    }
    if (!local && unit.classTemplates.contains(space + name.text))
        fail(name, "conflicting class template declaration");
    auto& table = local ? names.back().aliases : unit.aliases;
    auto [it, inserted] = table.emplace(local ? name.text : space + name.text, type);
    if (!inserted && it->second != type) fail(name, "type alias redefinition");
    if (!local && enclosingClass()) unit.typeMembers[it->first] = {enclosingClass(), typeAccess};
    expect(";");
    return type;
}

void Parser::enumeration(bool local, Access typeAccess) {
    auto name = expect("enum");
    bool scoped = eat("class") || eat("struct");
    auto attrs = attributes();
    if (at("{") || at(":")) {
        if (scoped) fail(name, "scoped enumeration requires a name");
        name.text = "$enum" + std::to_string(unit.aliases.size());
    } else
        name = identifier();
    // Values in a lexical block must retain distinct types after parsing,
    // including when the same function template is instantiated again.
    auto shortName = name.text;
    name.text = (local ? "$enum_scope" + std::to_string(unit.uniqueName++) + "::" : space) + shortName;
    const bool fixed = at(":") || scoped;
    auto underlying = eat(":") ? specifier() : types.integer;
    if (underlying != types.integer && underlying != types.natural) fail(name, "invalid underlying type");
    auto type = types.get({Tag::Enum, underlying, false, Index(scoped), name.text});
    if (fixed) unit.fixedEnums.insert(type);
    if (attrs) unit.annotated[type] = attrs;
    if (!unit.aliases.emplace(name.text, type).second) fail(name, "redefinition of enumeration");
    if (!local && enclosingClass()) unit.typeMembers[name.text] = {enclosingClass(), typeAccess};
    if (local && !names.back().aliases.emplace(shortName, type).second)
        fail(name, "redefinition of enumeration");
    expect("{");
    Scope enumerators(*this);
    auto& members = unit.enumerators[name.text];
    Word next = 0;
    std::vector<std::string> aliases;
    while (!eat("}")) {
        auto item = identifier();
        if (eat("=")) {
            auto x = evaluateConstant(unit, expr(2), enclosingClass());
            if (!x.type->integral()) fail(item, "expected integer enumerator");
            next = x.bits;
        }
        members.push_back(item.text);
        const auto full = name.text + "::" + item.text;
        auto add = [&](const std::string& key) {
            if (!unit.constants.emplace(key, Literal{underlying, next}).second)
                fail(item, "duplicate enumerator");
            aliases.push_back(key);
        };
        add(full);
        if (!scoped) {
            if (!local)
                add(space + item.text);
            else {
                auto& enclosing = names[names.size() - 2];
                if (enclosing.locals.contains(item.text) || enclosing.aliases.contains(item.text) ||
                    !enclosing.imports.emplace(item.text, full).second)
                    fail(item, "duplicate enumerator");
            }
        }
        names.back().imports[item.text] = full;
        ++next;
        if (!eat(",")) {
            expect("}");
            break;
        }
    }
    for (auto& alias : aliases)
        unit.constants.at(alias).type = type;
    expect(";");
}

} // namespace advcc::cpp
