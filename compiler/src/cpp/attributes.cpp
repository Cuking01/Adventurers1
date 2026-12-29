#include "generator.hpp"
#include "parser.hpp"

namespace advcc::cpp {

void Unit::warn(const Token& at, std::string category, std::string message) {
    if (!options || !options->onWarning) return;
    const auto& loc = at.location;
    // Overload probing and template replay can encounter the same use repeatedly.
    if (warned.emplace(loc.file, loc.line, loc.column, category).second)
        options->onWarning({loc, std::move(category), std::move(message)});
}

void Unit::deprecated(const Token& at, const Attributes* attrs) {
    if (!attrs || !attrs->deprecated) return;
    std::string message = "'" + at.text + "' is deprecated";
    if (!attrs->deprecated->empty()) message += ": " + *attrs->deprecated;
    warn(at, "deprecated-declarations", std::move(message));
}

const Attributes* Unit::typeAttributes(Ty type) {
    if (!type || annotated.empty() || (type->tag != Tag::Record && type->tag != Tag::Enum)) return nullptr;
    auto it = annotated.find(types.plain(type));
    return it == annotated.end() ? nullptr : it->second;
}

const Attributes* Unit::merge(const Attributes* prior, const Attributes* current) {
    if (!prior || !current || prior == current) return prior ? prior : current;
    auto& result = attributes.emplace_back(*prior);
    if (current->nodiscard) result.nodiscard = current->nodiscard;
    if (current->deprecated) result.deprecated = current->deprecated;
    result.maybeUnused |= current->maybeUnused;
    result.noUniqueAddress |= current->noUniqueAddress;
    return &result;
}

const Attributes* Parser::attributes(bool statement, bool member) {
    if (!attributeStart()) return nullptr;
    auto& attrs = unit.attributes.emplace_back();
    do {
        pos += 2;
        while (!at("]")) {
            if (eat(",")) continue;
            auto name = identifier();
            if (eat("::")) name.text += "::" + identifier().text;
            if (name.text == "nodiscard" || name.text == "deprecated") {
                auto& reason = name.text == "nodiscard" ? attrs.nodiscard : attrs.deprecated;
                if (reason) fail(name, "duplicate attribute '" + name.text + "'");
                reason.emplace();
                if (eat("(")) {
                    if (peek().kind != TokenKind::string || !literalSuffix(peek()).empty())
                        fail(peek(), "expected attribute message string");
                    *reason = take().text;
                    expect(")");
                }
            } else if (name.text == "maybe_unused") {
                attrs.maybeUnused = true;
            } else if (name.text == "no_unique_address") {
                if (!member) fail(name, "no_unique_address requires a non-static data member");
                if (attrs.noUniqueAddress) fail(name, "duplicate attribute 'no_unique_address'");
                attrs.noUniqueAddress = true;
            } else if (name.text == "fallthrough") {
                if (!statement) fail(name, "fallthrough requires a null statement");
                attrs.fallthrough = true;
            } else {
                unit.warn(name, "attributes", "unknown attribute '" + name.text + "' ignored");
                if (eat("(")) {
                    unsigned level = 1;
                    while (level) {
                        if (end()) fail(name, "unterminated attribute argument");
                        auto token = take();
                        if (token.text == "(") ++level;
                        if (token.text == ")") --level;
                    }
                }
            }
            if (!at("]")) expect(",");
        }
        expect("]");
        expect("]");
    } while (attributeStart());
    if (statement && (attrs.maybeUnused || attrs.deprecated || attrs.nodiscard))
        fail(tokens[pos - 1], "declaration attribute on statement");
    return &attrs;
}

void Generator::useLocal(const Value& value, const Token& at) {
    if (auto use = value.localUse) {
        use->used = true;
        unit.deprecated(at, use->attrs);
    }
}

bool Generator::fallsThrough(Id label) const {
    if (block == label) return !f.blocks[block].code.empty();
    // A merge block may have no predecessors (e.g. both arms return).
    // Scan just this label's suffix, before the switch dispatch is emitted.
    std::vector<bool> seen(f.blocks.size() - label);
    std::vector<Id> work{label};
    while (!work.empty()) {
        auto id = work.back();
        work.pop_back();
        if (id == block) return true;
        if (id < label || seen[id - label]) continue;
        seen[id - label] = true;
        const auto& end = f.blocks[id].end;
        if (end.kind == ir::End::jump || end.kind == ir::End::branch) work.push_back(end.yes.block);
        if (end.kind == ir::End::branch) work.push_back(end.no.block);
    }
    return false;
}

void Generator::track(const Variable& var, bool parameter) {
    auto attrs = var.flags.attributes;
    if (!unit.extraWarnings() && !(attrs && attrs->deprecated)) return;
    const auto& name = var.name;
    if (name.text.empty() || name.text == "this" || name.text.starts_with('$') || !var.bindings.empty())
        return;
    auto it = scopes.back().find(name.text);
    if (it == scopes.back().end()) return;
    auto& value = it->second;
    bool exempt = (attrs && attrs->maybeUnused) || (!parameter && value.type->tag == Tag::Record);
    value.localUse = &uses.emplace_back(name, attrs, parameter, exempt || (var.local && var.local->typeUse));
}

void Generator::finishWarnings() {
    if (!unit.extraWarnings()) return;
    for (const auto& use : uses) {
        if (use.used) continue;
        auto kind = use.parameter ? "parameter" : "variable";
        unit.warn(use.name, std::string("unused-") + kind,
                  std::string("unused ") + kind + " '" + use.name.text + "'");
    }
}

void Generator::discard(E e) {
    discardedResult(e, eval(e));
}

void Generator::discardedResult(E e, Value value) {
    auto attrs = value.warning;
    if (!attrs && (e->form == Form::construct || e->form == Form::convert))
        attrs = unit.typeAttributes(value.type);
    if (!attrs || !attrs->nodiscard) return;
    std::string message = "ignoring a result marked 'nodiscard'";
    if (!attrs->nodiscard->empty()) message += ": " + *attrs->nodiscard;
    unit.warn(e->token, "unused-result", std::move(message));
}

} // namespace advcc::cpp
