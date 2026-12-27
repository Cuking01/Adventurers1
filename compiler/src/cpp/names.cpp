#include "numeric.hpp"
#include "parser.hpp"

namespace advcc::cpp {

bool Parser::known(const std::string& name) const {
    return unit.names.contains(name) || unit.aliases.contains(name) || unit.constants.contains(name) ||
           unit.namespaces.contains(name);
}

// Resolve from the innermost block out. Leave unqualified local names in the
// AST; the generator handles their storage and implicit member lookup.
std::string Parser::resolveName(const std::string& name) const {
    auto head = name.substr(0, name.find("::"));
    for (auto i = names.rbegin(); i != names.rend(); ++i) {
        if (i->locals.contains(head)) return name;
        if (auto it = i->imports.find(head); it != i->imports.end())
            return it->second + name.substr(head.size());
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

Ty Parser::findType(const std::string& name) const {
    for (auto i = names.rbegin(); i != names.rend(); ++i) {
        if (i->locals.contains(name)) return nullptr;
        if (auto it = i->aliases.find(name); it != i->aliases.end()) return it->second;
    }
    auto it = unit.aliases.find(resolveName(name));
    return it == unit.aliases.end() ? nullptr : it->second;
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

void Parser::alias(bool local) {
    Token name;
    Ty type;
    if (eat("using")) {
        if (eat("namespace")) {
            auto target = referenceName();
            if (!unit.namespaces.contains(target.text)) fail(target, "unknown namespace");
            names.back().usingSpaces.push_back(target.text + "::");
            expect(";");
            return;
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
            return;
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
    auto& table = local ? names.back().aliases : unit.aliases;
    auto [it, inserted] = table.emplace(local ? name.text : space + name.text, type);
    if (!inserted && it->second != type) fail(name, "type alias redefinition");
    expect(";");
}

void Parser::enumeration() {
    auto name = expect("enum");
    bool scoped = eat("class") || eat("struct");
    if (at("{") || at(":")) {
        if (scoped) fail(name, "scoped enumeration requires a name");
        name.text = "$enum" + std::to_string(unit.aliases.size());
    } else
        name = identifier();
    name.text = space + name.text;
    auto underlying = eat(":") ? specifier() : types.integer;
    if (underlying != types.integer && underlying != types.natural) fail(name, "invalid underlying type");
    auto type = types.get({Tag::Enum, underlying, false, Index(scoped), name.text});
    if (!unit.aliases.emplace(name.text, type).second) fail(name, "redefinition of enumeration");
    expect("{");
    Scope enumerators(*this);
    Word next = 0;
    std::vector<std::string> aliases;
    while (!eat("}")) {
        auto item = identifier();
        if (eat("=")) {
            auto x = evaluateConstant(unit, expr(2));
            if (!x.type->integral()) fail(item, "expected integer enumerator");
            next = x.bits;
        }
        const auto full = name.text + "::" + item.text;
        auto add = [&](const std::string& key) {
            if (!unit.constants.emplace(key, Literal{underlying, next}).second)
                fail(item, "duplicate enumerator");
            aliases.push_back(key);
        };
        add(full);
        if (!scoped) add(space + item.text);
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
