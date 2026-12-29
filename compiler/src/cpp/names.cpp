#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

bool ImportedFunctions::contains(const Function& fn) const {
    return std::ranges::any_of(ordinary, [&](const auto* prior) {
        // A later definition may supply the body for an imported prototype.
        return prior == &fn || prior->type == fn.type;
    });
}

namespace {
using NameSet = std::set<std::string>;
// Different paths may find the same overload family, as visible at
// different points. Imports can only grow, so the later set subsumes
// earlier ones. A direct path (including ADL) has no import cutoff.
void mergePaths(LookupSet& into, const LookupSet& paths) {
    for (auto& [name, window] : paths) {
        auto [it, added] = into.emplace(name, window);
        if (!added && it->second && (!window || window->size() > it->second->size())) it->second = window;
    }
}
std::string join(const std::string& scope, const std::string& name) {
    return scope.empty() ? name : scope + "::" + name;
}
std::string parent(const std::string& name) {
    auto split = name.rfind("::");
    return split == std::string::npos ? std::string{} : name.substr(0, split);
}
std::string scopeName(const std::string& space) {
    return space.empty() ? space : space.substr(0, space.size() - 2);
}
bool direct(const Unit& unit, const std::string& name) {
    return unit.names.contains(name) || unit.aliases.contains(name) || unit.constants.contains(name) ||
           unit.namespaces.contains(name);
}
bool functionsOnly(const Unit& unit, const LookupSet& paths) {
    return std::ranges::all_of(paths, [&](const auto& entry) {
        const auto& name = entry.first;
        return unit.functionTemplates.contains(name) ||
               std::ranges::any_of(unit.functions,
                                   [&](const auto& fn) { return !fn.owner && fn.name.text == name; });
    });
}

// Qualified lookup includes inline children even when the enclosing
// namespace declares the name. A using-directive participates only on a
// miss. A visited set bounds cycles and diamonds of using-directives.
LookupSet namespaceMembers(const Unit& unit, const std::string& scope, const std::string& name,
                           bool followUsing, NameSet* directives = nullptr) {
    LookupSet found;
    NameSet visited;
    std::vector<std::string> pending{scope};
    while (!pending.empty()) {
        auto current = std::move(pending.back());
        pending.pop_back();
        if (!visited.insert(current).second) continue;
        LookupSet here;
        std::vector<std::string> family{current};
        for (std::size_t i = 0; i < family.size(); ++i) {
            auto key = join(family[i], name);
            if (direct(unit, key)) here.emplace(key, nullptr);
            auto ns = unit.namespaces.find(family[i]);
            if (ns == unit.namespaces.end()) continue;
            auto& declarations = ns->second;
            if (auto it = declarations.imports.find(name); it != declarations.imports.end())
                mergePaths(here, it->second);
            if (directives)
                directives->insert(declarations.directives.begin(), declarations.directives.end());
            family.insert(family.end(), declarations.inlineChildren.begin(),
                          declarations.inlineChildren.end());
        }
        if (here.empty() && followUsing) {
            for (const auto& child : family) {
                if (auto it = unit.namespaces.find(child); it != unit.namespaces.end())
                    pending.insert(pending.end(), it->second.directives.begin(), it->second.directives.end());
            }
        }
        mergePaths(found, here);
    }
    return found;
}

// A using-directive contributes at the closest enclosing namespace
// shared by its declaration and its target. Inner declarations still hide it.
LookupSet unqualified(const Unit& unit, std::string scope, const std::vector<Names>& blocks,
                      const std::string& name) {
    NameSet pending;
    for (const auto& block : blocks)
        pending.insert(block.usingSpaces.begin(), block.usingSpaces.end());
    for (;;) {
        auto paths = namespaceMembers(unit, scope, name, false, &pending);
        for (auto it = pending.begin(); it != pending.end();) {
            if (!scope.empty() && *it != scope && !it->starts_with(scope + "::")) {
                ++it;
                continue;
            }
            mergePaths(paths, namespaceMembers(unit, *it, name, true));
            it = pending.erase(it);
        }
        if (!paths.empty() || scope.empty()) return paths;
        scope = parent(scope);
    }
}
} // namespace

// Associated namespaces of records, their bases, template arguments and
// enclosing classes. Walk each type once, including recursive pointer types.
LookupSet Unit::associated(const std::string& name, std::vector<Ty> types) const {
    LookupSet matches;
    std::set<Ty> visited;
    NameSet scopes;
    auto addNamespace = [&](const std::string& type) {
        auto scope = parent(type);
        // A type in an inline namespace associates its enclosing scope
        // and all inline siblings. ADL ignores ordinary using-directives.
        while (!scope.empty()) {
            auto it = namespaces.find(scope);
            if (it == namespaces.end() || !it->second.inlined) break;
            scope = parent(scope);
        }
        if (scopes.insert(scope).second) mergePaths(matches, namespaceMembers(*this, scope, name, false));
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
            addNamespace(cls.primary.empty() ? type->name : cls.primary);
        } else if (type->tag == Tag::Enum) {
            if (auto owner = records.find(parent(type->name)); owner != records.end())
                types.push_back(owner->second.type);
            else
                addNamespace(type->name);
        }
    }
    return matches;
}

LookupSet Unit::callNames(const Token& name, E source, std::vector<Ty> types) const {
    auto result = source ? source->ordinaryNames() : LookupSet{{name.text, nullptr}};
    const auto& adl = source && source->lookup ? source->lookup->adl : name.text;
    if ((!source || !source->parenthesized) && adlNames.contains(adl))
        mergePaths(result, associated(adl, std::move(types)));
    return result;
}

bool Parser::known(const std::string& name) const {
    return direct(unit, name);
}

// Resolve from the innermost block out. Leave unqualified local names in the
// AST; the generator handles their storage and implicit member lookup.
std::string Parser::resolveName(const std::string& name, LookupSet* functions, bool absolute) const {
    if (name.starts_with("::")) return resolveName(name.substr(2), functions, true);
    auto result = lexicalName(name, functions, absolute);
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
            auto base = declaring(declaring, type);
            // A qualified static name can be rewritten to its owner only
            // after checking the original path. Otherwise &Derived::name
            // could bypass a private base or a conflicting sibling field.
            bool staticData = base && unit.staticMembers.contains(base->name + suffix);
            if (end == std::string::npos && (!base || staticData)) {
                auto key = suffix.substr(2);
                auto active = enclosingFunction();
                auto path = unit.memberPath(type, key, !staticData, active, enclosingClass());
                if (path && path->offset != none &&
                    (unit.staticMember(path->type, key, !staticData) ||
                     unit.record(path->type).usingMethods.contains(key)) &&
                    unit.accessibleBase(type, *path, active, enclosingClass()))
                    base = path->type;
                else
                    base = nullptr;
            }
            if (base) type = base;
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
    if (rec.usingMethods.contains(name)) return {true};
    if (unit.functionTemplates.contains(qualified))
        return {true, unit.staticMember(owner, name, true) ? owner : nullptr};
    for (auto fn : rec.methods)
        if (fn->special == Special::ordinary && fn->name.text == qualified)
            return {true, unit.staticMember(owner, name, true) ? owner : nullptr};
    if (rec.localField(name)) return {true};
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

std::string Parser::lexicalName(const std::string& name, LookupSet* functions, bool absolute) const {
    auto head = name.substr(0, name.find("::"));
    LookupSet paths;
    for (auto i = names.rbegin(); !absolute && i != names.rend(); ++i) {
        if (i->locals.contains(head) || i->aliases.contains(head)) return name;
        if (auto it = i->imports.find(head); it != i->imports.end()) {
            if (auto found = i->overloads.find(head); found != i->overloads.end())
                paths = found->second;
            else
                paths.emplace(it->second, nullptr);
            break;
        }
        for (Ty owner = i->owner; owner; owner = unit.record(owner).enclosing) {
            // A template constructor is indexed like a member template,
            // but the injected class name still denotes the type.
            if (name == unit.record(owner).name.text && unit.record(owner).primary.empty())
                return owner->name;
            auto full = owner->name + "::" + name;
            if (known(full) || known(owner->name + "::" + head)) return full;
            if (head == name) {
                auto member = findMember(unit, owner, name, owner);
                if (member.staticOwner) {
                    // A later declaration in this class can still hide
                    // an inherited method in an inline function body.
                    auto active = enclosingFunction();
                    if (active && active->owner == owner && member.staticOwner != owner &&
                        !unit.record(owner).size && unit.staticMember(member.staticOwner, name, true))
                        return name;
                    return member.staticOwner->name + "::" + name;
                }
                if (member.found) return name;
            }
        }
    }
    if (paths.empty())
        paths = absolute ? namespaceMembers(unit, "", head, true)
                         : unqualified(unit, scopeName(space), names, head);
    if (paths.empty()) return name;
    auto cursor = head.size();
    while (cursor < name.size() && paths.size() == 1 && unit.namespaces.contains(paths.begin()->first)) {
        auto owner = paths.begin()->first;
        cursor += 2;
        auto end = name.find("::", cursor);
        auto part = name.substr(cursor, end - cursor);
        paths = namespaceMembers(unit, owner, part, true);
        if (paths.empty()) return join(owner, name.substr(cursor));
        cursor = end == std::string::npos ? name.size() : end;
    }
    if (paths.size() == 1) {
        if (functions && paths.begin()->second) *functions = paths;
        return paths.begin()->first + name.substr(cursor);
    }
    if (cursor < name.size() || !functionsOnly(unit, paths))
        fail(tokens.empty() ? Token{} : peek(), "ambiguous namespace lookup for '" + name + "'");
    if (functions) *functions = paths;
    // Parse explicit template arguments if *any* ordinary candidate is a template.
    for (const auto& [path, window] : paths)
        if ((!window || !window->templates.empty()) && unit.functionTemplates.contains(path)) return path;
    return paths.begin()->first;
}

Ty Parser::enclosingClass() const {
    for (auto i = names.rbegin(); i != names.rend(); ++i)
        if (i->owner) return i->owner;
    return nullptr;
}

const Function* Parser::enclosingFunction() const {
    for (auto i = names.rbegin(); i != names.rend(); ++i)
        if (i->function) return i->function;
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
    if (names.back().overloads.contains(name.text)) fail(name, "conflicting using declaration");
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
        !unit.accessible(it->second.owner, it->second.access, enclosingFunction(), enclosingClass()))
        rejectOperand(substituting, e->token, "inaccessible static data member");
    if (auto found = unit.qualifiedField(e->token, enclosingFunction(), enclosingClass(), substituting))
        return knownType(found->field->var.type);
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

Token Parser::referenceName(LookupSet* functions) {
    auto absolute = at("::");
    auto name = qualifiedName();
    name.text = resolveName(name.text, functions, absolute);
    return name;
}

E Parser::identifierExpression() {
    bool absolute = at("::");
    bool templateKeyword = false;
    Ty conversion = nullptr;
    auto name = qualifiedName(&templateKeyword, &conversion);
    auto spelling = name.text;
    bool qualified = absolute || spelling.contains("::");
    LookupSet paths;
    name.text = resolveName(name.text, &paths, absolute);
    bool renamed = !qualified && name.text != spelling && !unit.records.contains(parent(name.text));
    bool global = qualified && !name.text.contains("::");
    auto expression = nameExpression(name, global, templateKeyword);
    if (conversion) expression->type = conversion;
    if (!expression->local && expression->token.text == name.text && (renamed || global || !paths.empty())) {
        if (paths.empty()) paths.emplace(name.text, nullptr);
        expression->lookup =
            &unit.lookups.emplace_back(std::move(paths), qualified ? std::string{} : spelling);
    }
    return expression;
}

void Parser::namespaceBlock() {
    Depth nesting(*this);
    bool inlined = eat("inline");
    auto atNamespace = expect("namespace");
    if (!unit.namespaces.contains(scopeName(space)))
        fail(atNamespace, "namespace definition requires namespace scope");
    auto previous = space;
    bool anonymous = at("{");
    auto name = anonymous ? atNamespace : identifier();
    if (anonymous) name.text = "$anonymous";
    if (eat("=")) {
        if (inlined) fail(name, "namespace aliases cannot be inline");
        auto target = referenceName();
        if (!unit.namespaces.contains(target.text)) fail(target, "unknown namespace");
        auto& scope = unit.namespaces.at(scopeName(space));
        scope.importSites.emplace(name.text, name);
        auto& aliases = scope.imports[name.text];
        if (known(space + name.text) || (!aliases.empty() && !aliases.contains(target.text)))
            fail(name, "conflicting namespace alias");
        aliases.emplace(target.text, nullptr);
        expect(";");
        return;
    }
    if (inlined && at("::")) fail(name, "inline must precede the nested namespace component");
    for (;;) {
        auto path = space + name.text;
        auto& owner = unit.namespaces.at(scopeName(space));
        if (owner.imports.contains(name.text) || (known(path) && !unit.namespaces.contains(path)))
            fail(name, "conflicting namespace declaration");
        auto [it, created] = unit.namespaces.try_emplace(path);
        if (created) {
            it->second.name = name;
            it->second.inlined = inlined;
        } else if (inlined && !it->second.inlined)
            fail(name, "namespace was not declared inline");
        if (inlined) owner.inlineChildren.insert(path);
        if (anonymous) owner.directives.insert(path);
        space = path + "::";
        if (!eat("::")) break;
        inlined = eat("inline");
        name = identifier();
    }
    Scope scope(*this);
    expect("{");
    while (!eat("}")) {
        if (end()) fail(atNamespace, "unterminated namespace");
        global();
    }
    space = previous;
}

void Parser::checkNamespaces() const {
    for (const auto& [path, ns] : unit.namespaces) {
        if (!path.empty() &&
            (unit.names.contains(path) || unit.aliases.contains(path) || unit.constants.contains(path)))
            fail(ns.name, "conflicting namespace declaration");
        for (const auto& [id, imports] : ns.imports) {
            const auto key = join(path, id);
            if (!known(key) || imports.contains(key)) continue;
            auto combined = imports;
            combined.emplace(key, nullptr);
            if (!functionsOnly(unit, combined)) fail(ns.importSites.at(id), "conflicting using declaration");
        }
    }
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

namespace {
// Look beyond an unnamed type definition for a direct typedef name. A
// pointer or array declarator does not supply the type's linkage name.
std::optional<Token> directTypedef(std::span<const Token> rest) {
    std::size_t i = 1;
    for (unsigned depth = 1; depth && i < rest.size(); ++i) {
        if (rest[i].text == "{") ++depth;
        if (rest[i].text == "}") --depth;
    }
    if (i + 1 < rest.size() && rest[i].kind == TokenKind::identifier &&
        (rest[i + 1].text == ";" || rest[i + 1].text == ","))
        return rest[i];
    return {};
}
} // namespace

Ty Parser::alias(bool local, Access typeAccess) {
    Token name;
    Ty type;
    auto define = [&](const Token& alias, Ty target) {
        if (local && names.back().overloads.contains(alias.text)) fail(alias, "conflicting using declaration");
        if (!local && unit.classTemplates.contains(space + alias.text))
            fail(alias, "conflicting class template declaration");
        auto& table = local ? names.back().aliases : unit.aliases;
        auto [it, inserted] = table.emplace(local ? alias.text : space + alias.text, target);
        if (!inserted && it->second != target) fail(alias, "type alias redefinition");
        if (!local && enclosingClass()) unit.typeMembers[it->first] = {enclosingClass(), typeAccess};
    };
    if (eat("using")) {
        if (eat("enum")) {
            usingEnum(local);
            return nullptr;
        }
        if (eat("namespace")) {
            if (!local && !unit.namespaces.contains(scopeName(space)))
                fail(peek(), "using directive requires namespace or block scope");
            auto target = referenceName();
            if (!unit.namespaces.contains(target.text)) fail(target, "unknown namespace");
            if (local)
                names.back().usingSpaces.push_back(target.text);
            else
                unit.namespaces.at(scopeName(space)).directives.insert(target.text);
            expect(";");
            return nullptr;
        }
        if (peek(1).text != "=") {
            if (!local && !unit.namespaces.contains(scopeName(space)))
                fail(peek(), "using declaration requires namespace or block scope");
            do {
                if (!at("::") && peek(1).text != "::")
                    fail(peek(), "using declaration requires a qualified name");
                LookupSet paths;
                auto target = referenceName(&paths);
                auto split = target.text.rfind("::");
                if (!known(target.text) || unit.namespaces.contains(target.text))
                    fail(target, "unknown using declaration");
                auto shortName = split == std::string::npos ? target.text : target.text.substr(split + 2);
                if (paths.empty()) paths.emplace(target.text, nullptr);
                // A using-declaration imports the overloads visible here.
                // Unlike a using-directive it does not track later overloads.
                for (auto& [path, window] : paths) {
                    if (window) continue;
                    ImportedFunctions current;
                    if (auto set = unit.functionTemplates.find(path); set != unit.functionTemplates.end())
                        for (auto& decl : set->second)
                            current.templates.insert(&decl);
                    for (auto& fn : unit.functions)
                        if (!fn.owner && fn.name.text == path) current.ordinary.push_back(&fn);
                    if (current.size()) window = &unit.importedFunctions.emplace_back(std::move(current));
                }
                if (!local) unit.namespaces.at(scopeName(space)).importSites.emplace(shortName, target);
                auto& aliases = local ? names.back().overloads[shortName]
                                      : unit.namespaces.at(scopeName(space)).imports[shortName];
                mergePaths(aliases, paths);
                if (local) {
                    auto& scope = names.back();
                    if (scope.aliases.contains(shortName) || scope.locals.contains(shortName))
                        fail(target, "conflicting using declaration");
                    if (auto it = scope.imports.find(shortName); it != scope.imports.end())
                        aliases.emplace(it->second, nullptr);
                    scope.imports[shortName] = target.text;
                } else if (known(space + shortName))
                    aliases.emplace(space + shortName, nullptr);
                if (aliases.size() > 1 && !functionsOnly(unit, aliases))
                    fail(target, "conflicting using declaration");
            } while (eat(","));
            expect(";");
            return nullptr;
        }
        name = identifier();
        expect("=");
        type = typeId();
        define(name, type);
    } else {
        expect("typedef");
        if ((at("class") || at("struct") || at("union")) && peek(1).text == "{") {
            auto name = directTypedef(std::span(tokens).subspan(pos + 1));
            if (!name) fail(peek(), "unnamed class requires a direct typedef name");
            tokens.insert(tokens.begin() + pos + 1, *name);
        }
        const bool definesClass = recordStart();
        if (definesClass) {
            auto outer = std::exchange(instance, nullptr);
            record(local ? nullptr : enclosingClass(), typeAccess);
            instance = outer;
            if (tokens[pos - 1].text != "}") fail(peek(), "expected a typedef declarator");
        }
        auto base = enumStart() ? enumDefinition(local, typeAccess, true) : specifier();
        do {
            auto d = declarator(base);
            type = d.type;
            define(d.name, type);
        } while (eat(","));
        // The statement denotes the class definition even when its last
        // declarator aliases a pointer, e.g. typedef struct S {} S, *P.
        if (local && definesClass) type = base;
    }
    expect(";");
    return type;
}

bool Parser::enumeration(bool local, Access typeAccess) {
    auto token = peek();
    auto type = enumDefinition(local, typeAccess, false);
    if (eat(";")) return false;
    // Resume the ordinary object declaration in the enclosing scope.
    // Even anonymous enums have a unique internal type name.
    token.text = type->name;
    if (auto i = token.text.rfind("::"); i != std::string::npos) token.text.erase(0, i + 2);
    tokens.insert(tokens.begin() + pos, std::move(token));
    return true;
}

Ty Parser::enumDefinition(bool local, Access typeAccess, bool inTypedef) {
    auto name = expect("enum");
    bool scoped = eat("class") || eat("struct");
    auto attrs = attributes();
    const bool anonymous = at("{") || at(":");
    if (anonymous) {
        if (scoped) fail(name, "scoped enumeration requires a name");
        name.text = "$enum" + std::to_string(unit.aliases.size());
    } else
        name = identifier();
    const bool fixed = at(":") || scoped;
    auto underlying = eat(":") ? specifier() : types.integer;
    if (underlying != types.integer && underlying != types.natural) fail(name, "invalid underlying type");
    // A direct typedef supplies the linkage name of an otherwise unnamed
    // enum. Establish it before interning the type or its enumerators so
    // different translation units agree regardless of declaration order.
    if (anonymous && inTypedef && at("{"))
        if (auto alias = directTypedef(std::span(tokens).subspan(pos))) name = *alias;
    // Values in a lexical block must retain distinct types after parsing,
    // including when the same function template is instantiated again.
    auto shortName = name.text;
    name.text = (local ? "$enum_scope" + std::to_string(unit.uniqueName++) + "::" : space) + shortName;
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
    return type;
}

} // namespace advcc::cpp
