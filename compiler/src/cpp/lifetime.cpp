#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {
bool Generator::needsDestruction(Ty type) const {
    if (type->tag == Tag::Array) return needsDestruction(type->sub);
    if (type->tag != Tag::Record) return false;
    auto& rec = unit.record(type);
    return rec.destructor ||
           std::ranges::any_of(rec.bases, [&](auto& base) { return needsDestruction(base.type); }) ||
           std::ranges::any_of(rec.fields, [&](auto& field) { return needsDestruction(field.var.type); });
}

void Generator::remember(Value object, const Token& at) {
    if (needsDestruction(object.type)) automatic.push_back({object, at, scopes.size()});
}

void Generator::schedule(Value object, const Token& at) {
    if (!needsDestruction(object.type)) return;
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

// Extending a reference to a field or base also extends the complete
// temporary. An indirect access through a pointer or a reference member does
// not inherit its enclosing object's lifetime.
void Generator::subobject(Value base, Id address) {
    if (auto parent = enclosingTemporary.find(base.id); parent != enclosingTemporary.end())
        enclosingTemporary[address] = parent->second;
    else if (!base.place)
        enclosingTemporary[address] = base;
}

Id Generator::staticReference(E initializer, Ty ref, const Token& at) {
    if (!initializer) fail(at, "reference requires an initializer");
    auto value = argument(initializer, ref);
    auto bound = bind(value, ref, at);
    Value storage{};
    if (auto parent = enclosingTemporary.find(bound); parent != enclosingTemporary.end())
        storage = parent->second;
    else if (bound != value.id || !value.place)
        storage = {ref->sub, bound};
    if (!storage.type) return bound; // alias of an existing lvalue

    // The address node dominates initialization and every use. Retarget it
    // before lowering, so a constructor that stores 'this' sees the final
    // address. No shutdown destructors are run for static objects.
    auto save = [&](Value object) {
        auto& node = f.nodes.at(object.id);
        if (node.kind == ir::Kind::global) return;
        if (node.kind != ir::Kind::local) fail(at, "static reference needs addressable storage");
        auto& globals = module().globals;
        auto n = unit.cells(object.type, at.location);
        if (globals.size() + n > 1'000'000) fail(at, "excessive static storage");
        node = {ir::Kind::global, ir::Type::pointer, globals.size() + 1};
        globals.resize(globals.size() + n);
        std::erase_if(temporaries, [&](auto& item) { return item.object.id == object.id; });
    };
    save(storage);
    if (auto it = listStorage.find(storage.id); it != listStorage.end()) {
        for (auto array : it->second)
            save(array);
        listStorage.erase(it);
    }
    return bound;
}

void Generator::extend(Value object, const Token& at) {
    if (auto parent = enclosingTemporary.find(object.id); parent != enclosingTemporary.end())
        object = parent->second;
    if (auto storage = listStorage.find(object.id); storage != listStorage.end()) {
        auto arrays = std::move(storage->second);
        listStorage.erase(storage);
        for (auto array : arrays)
            extend(array, at);
    }
    auto it = std::ranges::find_if(temporaries, [&](auto& item) { return item.object.id == object.id; });
    if (it == temporaries.end()) return;
    automatic.push_back({it->object, at, scopes.size(), it->flag});
    temporaries.erase(it);
}

void Generator::destroy(Value object, const Token& at) {
    if (!needsDestruction(object.type)) return;
    if (object.type->tag == Tag::Array) {
        auto stride = unit.cells(object.type->sub, at.location);
        if (largeArray(object.type->count, stride)) {
            return arrayLoop(constant(object.type->count, t.natural), true,
                             [&](Id i) { destroy({object.type->sub, element(object.id, i, stride)}, at); });
        }
        for (auto i = object.type->count; i; --i)
            destroy({object.type->sub, offset(object.id, (i - 1) * stride)}, at);
        return;
    }
    auto& rec = unit.record(object.type);
    if (rec.destructor) {
        Token name = at;
        name.text = rec.type->name + "::~" + rec.name.text;
        direct(name, {}, {rec.type, object.id, true});
    } else {
        for (auto it = rec.fields.rbegin(); it != rec.fields.rend(); ++it)
            if (needsDestruction(it->var.type)) destroy({it->var.type, offset(object.id, it->offset)}, at);
        for (auto it = rec.bases.rbegin(); it != rec.bases.rend(); ++it)
            if (needsDestruction(it->type)) destroy({it->type, offset(object.id, it->offset)}, at);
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
    for (auto index : guards) {
        auto null = constant(0, t.pointer(t.unit));
        store(address(index), null);
    }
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
            if (needsDestruction(it->var.type))
                destroy({it->var.type, offset(self.id, it->offset)}, it->var.name);
        for (auto it = rec.bases.rbegin(); it != rec.bases.rend(); ++it)
            if (needsDestruction(it->type)) destroy({it->type, offset(self.id, it->offset)}, active->name);
    }
}
} // namespace advcc::cpp
