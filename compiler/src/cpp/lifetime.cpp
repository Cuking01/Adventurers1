#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
bool nontrivial(const Unit& unit, Ty type) {
    if (type->tag == Tag::Array) return nontrivial(unit, type->sub);
    if (type->tag != Tag::Record) return false;
    auto& rec = unit.record(type);
    return rec.destructor ||
           std::ranges::any_of(rec.bases, [&](auto& base) { return nontrivial(unit, base.type); }) ||
           std::ranges::any_of(rec.fields, [&](auto& field) { return nontrivial(unit, field.var.type); });
}
} // namespace

void Generator::remember(Value object, const Token& at) {
    if (nontrivial(unit, object.type)) automatic.push_back({object, at, scopes.size()});
}

void Generator::schedule(Value object, const Token& at) {
    if (!nontrivial(unit, object.type)) return;
    auto& temp = temporaries.emplace_back(object, at, scopes.size());
    if (conditionalDepth) {
        // A temporary in a short-circuited arm might never exist. Save its
        // address only after construction; zero means no cleanup is pending.
        temp.flag = f.locals++;
        f.scalars.push_back(temp.flag);
        guards.push_back(temp.flag);
        store(address(temp.flag), object.id);
    }
}

void Generator::extend(Value object, const Token& at) {
    if (auto storage = listStorage.find(object.id); storage != listStorage.end()) {
        auto underlying = storage->second;
        listStorage.erase(storage);
        extend(underlying, at);
    }
    auto it = std::ranges::find_if(temporaries, [&](auto& item) { return item.object.id == object.id; });
    if (it == temporaries.end()) return;
    automatic.push_back({object, at, scopes.size(), it->flag});
    temporaries.erase(it);
}

void Generator::destroy(Value object, const Token& at) {
    if (!nontrivial(unit, object.type)) return;
    if (object.type->tag == Tag::Array) {
        auto stride = unit.cells(object.type->sub, at.location);
        for (auto i = object.type->count; i; --i)
            destroy({object.type->sub, offset(object.id, (i - 1) * stride)}, at);
        return;
    }
    auto& rec = unit.record(object.type);
    if (rec.destructor) {
        Token name = at;
        name.text = rec.type->name + "::~" + rec.name.text;
        direct(name, {{t.pointer(rec.type), object.id}});
    } else {
        for (auto it = rec.fields.rbegin(); it != rec.fields.rend(); ++it)
            if (nontrivial(unit, it->var.type)) destroy({it->var.type, offset(object.id, it->offset)}, at);
        for (auto it = rec.bases.rbegin(); it != rec.bases.rend(); ++it)
            if (nontrivial(unit, it->type)) destroy({it->type, offset(object.id, it->offset)}, at);
    }
}

void Generator::cleanup(Cleanup item) {
    if (item.flag == none) return destroy(item.object, item.token);
    auto slot = address(item.flag);
    auto p = t.pointer(item.object.type);
    auto where = load(slot, p);
    auto run = f.addBlock(), done = f.addBlock();
    f.branch(block, where, {run}, {done});
    block = run;
    destroy({item.object.type, where}, item.token);
    store(slot, constant(0, p));
    go(done);
    block = done;
}

void Generator::endExpression(std::size_t mark) {
    while (temporaries.size() > mark) {
        auto temp = std::move(temporaries.back());
        temporaries.pop_back();
        cleanup(temp);
    }
}

// Exits can occur multiple times during code generation. Only lexical exit
// forgets declarations; branch-specific cleanup leaves sibling arms intact.
void Generator::unwind(std::size_t remaining) {
    for (auto i = automatic.size(); i && automatic[i - 1].scope > remaining; --i)
        cleanup(automatic[i - 1]);
}

void Generator::endScope() {
    if (open()) unwind(scopes.size() - 1);
    while (!automatic.empty() && automatic.back().scope == scopes.size())
        automatic.pop_back();
    scopes.pop_back();
}

void Generator::prologue() {
    if (guards.empty()) return;
    // Insert before the first instruction, including on functions whose entry
    // block already branches. All later iterations clear the same slots.
    auto save = std::exchange(block, f.addBlock());
    for (auto index : guards)
        store(address(index), constant(0, t.pointer(t.unit)));
    auto& code = f.blocks[0].code;
    auto& init = f.blocks[block].code;
    code.insert(code.begin(), init.begin(), init.end());
    f.blocks.pop_back();
    block = save;
}

void Generator::epilogue() {
    endExpression();
    unwind(0);
    if (active && active->special == Special::destructor) {
        auto& rec = unit.record(active->owner);
        for (auto it = rec.fields.rbegin(); it != rec.fields.rend(); ++it)
            if (nontrivial(unit, it->var.type))
                destroy({it->var.type, offset(self.id, it->offset)}, it->var.name);
        for (auto it = rec.bases.rbegin(); it != rec.bases.rend(); ++it)
            if (nontrivial(unit, it->type)) destroy({it->type, offset(self.id, it->offset)}, active->name);
    }
}
} // namespace advcc::cpp
