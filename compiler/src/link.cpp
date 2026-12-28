#include "advcc/link.hpp"
#include "advcc/analysis.hpp"
#include "closed.hpp"
#include "link_error.hpp"

#include <algorithm>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>

namespace advcc {
namespace {
using namespace ir;

[[noreturn]] void invalid(const std::string& message, std::string_view instance = {},
                          std::string_view binding = {}) {
    throw advcc::detail::LinkError(message, instance, binding);
}

Id checked(std::size_t count) {
    if (count >= none) throw std::length_error("link: index space exhausted");
    return Id(count);
}

// Object files do not have an entry point. Verify even their unexported
// functions and SYS declarations before references can cross object boundaries.
void verifyObject(const Module& m) {
    checked(m.functions.size());
    checked(m.globals.size());
    if (m.entry < m.functions.size()) return verify(m);
    Module check;
    if (m.functions.empty()) {
        check.systems = m.systems;
        check.functions.emplace_back().ret(0);
    } else {
        check = m;
        check.entry = 0;
    }
    verify(check);
}

bool sameSystems(const Module& a, const Module& b) {
    return std::ranges::equal(a.systems, b.systems, [](const System& x, const System& y) {
        return x.name == y.name && x.result == y.result && x.arguments == y.arguments && x.stable == y.stable;
    });
}

bool sameSignature(const Function& a, const Function& b) {
    const auto& x = a.blocks.front().parameters;
    const auto& y = b.blocks.front().parameters;
    return a.result == b.result &&
           std::ranges::equal(x, y, [&](Id i, Id j) { return a.nodes[i].type == b.nodes[j].type; });
}

enum class Cell { raw, function, global, pastEnd };

// Index maps have the same coordinate systems as IR references. During
// layout, 'none' marks storage that belongs to a provider, not this instance.
struct Layout {
    const LinkInstance& source;
    std::map<std::string_view, const Symbol*> symbols;
    std::vector<Id> functions;  // zero-based
    std::vector<Index> globals; // zero-based cell -> one-based address
    std::vector<Cell> cells;
    Id first, last;
    Id initializer = none;
    std::vector<Id> dependencies;

    [[noreturn]] void fail(const std::string& message, std::string_view binding = {}) const {
        invalid("'" + source.name + "': " + message, source.name, binding);
    }

    void declare(const Symbol& s) {
        const auto& m = source.object->module;
        if (s.name.empty() || !symbols.emplace(s.name, &s).second)
            fail("empty or duplicate symbol '" + s.name + "'");
        if (s.kind == SymbolKind::function) {
            if (s.cells || s.index >= functions.size()) fail("invalid function symbol '" + s.name + "'");
            if (s.imported) {
                const auto& fn = m.functions[s.index];
                if (functions[s.index] == none || fn.blocks.front().end.kind != End::trap)
                    fail("invalid function placeholder '" + s.name + "'");
                functions[s.index] = none;
            }
        } else if (s.kind == SymbolKind::data) {
            if (!s.index || !s.cells || Word(s.index - 1) + s.cells > globals.size())
                fail("invalid data symbol '" + s.name + "'");
            if (s.imported) {
                for (Index i = s.index - 1; i < s.index - 1 + s.cells; ++i) {
                    if (globals[i] == none || m.globals[i] != 0)
                        fail("invalid data placeholder '" + s.name + "'");
                    globals[i] = none;
                }
            }
        } else {
            fail("invalid symbol kind for '" + s.name + "'");
        }
    }

    void registerCells(std::span<const Index> slots, Cell kind) {
        for (Index slot : slots) {
            if (slot >= cells.size() || globals[slot] == none ||
                (cells[slot] != Cell::raw && cells[slot] != kind))
                fail("invalid or conflicting relocation at cell " + std::to_string(slot));
            cells[slot] = kind;
        }
    }

    Id typeFunctionIndex(const std::string& name) const {
        const auto local = symbols.find(name);
        if (local == symbols.end() || local->second->kind != SymbolKind::function)
            fail("template argument '" + name + "' must name a function import or export");
        return local->second->index;
    }

    Layout(const LinkInstance& input, Module& out, bool firstCopy) : source(input) {
        const auto& obj = *source.object;
        const auto& m = obj.module;
        if (firstCopy) {
            if (!sameSystems(out, m)) fail("SYS table mismatch");
            try {
                verifyObject(m);
            } catch (const std::invalid_argument& e) {
                fail(e.what());
            }
        }
        functions.resize(m.functions.size());
        globals.resize(m.globals.size());
        cells.resize(m.globals.size());
        for (const auto& s : obj.symbols)
            declare(s);
        for (const auto& s : obj.symbols) {
            for (const auto& name : s.typeFunctions)
                typeFunctionIndex(name);
            if (s.imported) continue;
            const bool placeholder =
                s.kind == SymbolKind::function
                    ? functions[s.index] == none
                    : std::ranges::any_of(std::span(globals).subspan(s.index - 1, s.cells),
                                          [](Id id) { return id == none; });
            if (placeholder) fail("cannot export a placeholder as '" + s.name + "'");
        }
        registerCells(obj.functionCells, Cell::function);
        registerCells(obj.globalCells, Cell::global);
        registerCells(obj.pastEndCells, Cell::pastEnd);

        first = checked(out.functions.size());
        for (Id i = 0; i < functions.size(); ++i) {
            if (functions[i] == none) continue;
            functions[i] = checked(out.functions.size());
            auto& f = out.functions.emplace_back(m.functions[i]);
            f.name = source.name + "::" + f.name;
        }
        last = checked(out.functions.size());
        for (Index i = 0; i < globals.size(); ++i) {
            if (globals[i] == none) continue;
            globals[i] = checked(out.globals.size() + 1);
            out.globals.push_back(m.globals[i]);
        }
        if (obj.initializer != none) {
            if (obj.initializer >= functions.size() || functions[obj.initializer] == none)
                fail("invalid initializer");
            const auto& f = m.functions[obj.initializer];
            if (f.result != Type::unit || !f.blocks.front().parameters.empty())
                fail("initializer must have signature void()");
            initializer = functions[obj.initializer];
        }
    }

    void bind(const Symbol& local, const Layout& provider, const Symbol& remote) {
        if (local.kind != remote.kind || local.cells != remote.cells || local.type != remote.type)
            fail("incompatible import '" + local.name + "' from '" + provider.source.name + "." +
                     remote.name + "'",
                 local.name);
        if (local.kind == SymbolKind::function) {
            const auto& a = source.object->module.functions[local.index];
            const auto& b = provider.source.object->module.functions[remote.index];
            if (!sameSignature(a, b))
                fail("function signature mismatch for '" + local.name + "'", local.name);
            functions[local.index] = provider.functions[remote.index];
        } else {
            for (Index j = 0; j < local.cells; ++j)
                globals[local.index - 1 + j] = provider.globals[remote.index - 1 + j];
        }
    }

    void relocate(Module& out, std::vector<Index>& functionCells) const {
        for (Index i = 0; i < cells.size(); ++i) {
            if (cells[i] == Cell::raw) continue;
            const Index slot = globals[i] - 1;
            auto& value = out.globals[slot];
            const bool function = cells[i] == Cell::function;
            if (function) functionCells.push_back(slot);
            if (!value) continue;
            const auto& map = function ? functions : globals;
            const bool end = cells[i] == Cell::pastEnd;
            const auto number = function ? functionNumber(value) : value - end;
            if (!number || number > map.size()) fail("invalid pointer at cell " + std::to_string(i));
            const auto target = map[number - 1];
            value = function ? withFunctionNumber(value, target + 1) : Word(target) + end;
        }
        for (Id i = first; i < last; ++i) {
            auto& f = out.functions[i];
            std::optional<CFG> cfg;
            if (f.blocks.size() > 1) cfg.emplace(f);
            for (Id b = 0; b < f.blocks.size(); ++b) {
                auto& block = f.blocks[b];
                if (cfg && cfg->position[b] == none) {
                    block = {};
                    continue;
                }
                // Dead nodes may contain stale IDs. Only reachable block
                // instructions were validated and can carry live references.
                for (Id id : block.code) {
                    auto& n = f.nodes[id];
                    if (n.kind == Kind::call || n.kind == Kind::function)
                        n.data = functions[n.data];
                    else if (n.kind == Kind::global)
                        n.data = globals[n.data - 1];
                }
            }
        }
    }
};

// Both sides may refer to imports of a third module. Compare only once
// every binding is known. Two names for one definition map to the same
// linked function, but two instances have distinct copies of that function.
struct ArgumentCheck {
    const Layout& importer;
    const Symbol& local;
    const Layout& provider;
    const Symbol& remote;

    void verify() const {
        auto same = [&](const auto& a, const auto& b) {
            return importer.functions[importer.typeFunctionIndex(a)] ==
                   provider.functions[provider.typeFunctionIndex(b)];
        };
        if (!std::ranges::equal(local.typeFunctions, remote.typeFunctions, same))
            importer.fail("function pointer template argument mismatch for '" + local.name + "' from '" +
                              provider.source.name + "." + remote.name + "'",
                          local.name);
    }
};

// Evaluate the condensation graph in dependency order. A static cycle has
// no work to order, but its consumers must still wait for all its providers.
// Both traversals use explicit stacks even for long generated module chains.
std::vector<Id> initializationOrder(const std::vector<Layout>& layouts) {
    const auto count = layouts.size();
    std::vector<std::vector<Id>> consumers(count);
    for (Id i = 0; i < count; ++i)
        for (Id dependency : layouts[i].dependencies)
            consumers[dependency].push_back(i);

    std::vector<bool> seen(count);
    std::vector<Id> finish;
    std::vector<std::pair<Id, std::size_t>> visits;
    for (Id i = 0; i < count; ++i) {
        if (seen[i]) continue;
        visits.emplace_back(i, 0);
        seen[i] = true;
        while (!visits.empty()) {
            auto& [from, next] = visits.back();
            const auto& edges = layouts[from].dependencies;
            if (next == edges.size()) {
                finish.push_back(from);
                visits.pop_back();
            } else {
                const auto to = edges[next++];
                if (seen[to]) continue;
                seen[to] = true;
                visits.emplace_back(to, 0);
            }
        }
    }

    // Kosaraju's reverse pass emits consumers before providers.
    std::vector<Id> component(count, none);
    std::vector<std::vector<Id>> groups;
    while (!finish.empty()) {
        const Id root = finish.back();
        finish.pop_back();
        if (component[root] != none) continue;
        const Id group = Id(groups.size());
        auto& members = groups.emplace_back();
        component[root] = group;
        members.push_back(root);
        for (std::size_t j = 0; j < members.size(); ++j) {
            for (Id next : consumers[members[j]]) {
                if (component[next] != none) continue;
                component[next] = group;
                members.push_back(next);
            }
        }
    }

    std::vector<Id> depth(groups.size());
    for (Id i = Id(groups.size()); i != 0;) {
        --i;
        for (Id member : groups[i]) {
            const auto& layout = layouts[member];
            for (Id dep : layout.dependencies) {
                if (component[dep] != i)
                    depth[i] = std::max(depth[i], depth[component[dep]] + 1);
                else if (layout.initializer != none)
                    layout.fail("dynamic initialization cycle with '" + layouts[dep].source.name + "'");
            }
        }
    }
    std::vector<Id> order;
    for (Id i = 0; i < count; ++i)
        if (layouts[i].initializer != none) order.push_back(i);
    std::stable_sort(order.begin(), order.end(),
                     [&](Id a, Id b) { return depth[component[a]] < depth[component[b]]; });
    for (auto& i : order)
        i = layouts[i].initializer;
    return order;
}

Id initialize(const std::vector<Layout>& layouts, Module& out) {
    const auto order = initializationOrder(layouts);
    if (order.empty()) return none;
    if (order.size() == 1) return order.front();
    const Id id = checked(out.functions.size());
    auto& f = out.functions.emplace_back("$initialize");
    for (Id target : order)
        f.emit(0, {Kind::call, Type::unit, target});
    f.ret(0);
    return id;
}
} // namespace

Compilation link(std::span<const LinkInstance> instances, const LinkTarget& entry, unsigned optimization) {
    if (instances.empty()) invalid("missing instances");
    if (optimization > 2) invalid("expected optimization level 0, 1 or 2");
    checked(instances.size());

    Compilation result;
    auto& m = result.module;
    std::vector<Layout> layouts;
    std::map<std::string_view, Id> names;
    // Source IR is immutable for the duration of this call. A repeated
    // instance still needs its own bindings, storage and relocations.
    std::set<const Object*> verified;
    layouts.reserve(instances.size());
    for (const auto& instance : instances) {
        if (instance.name.empty() || !names.emplace(instance.name, Id(layouts.size())).second)
            invalid("empty or duplicate instance '" + instance.name + "'");
        if (!instance.object) invalid("missing object for '" + instance.name + "'");
        if (layouts.empty()) m.systems = instance.object->module.systems;
        layouts.emplace_back(instance, m, verified.insert(instance.object).second);
    }
    auto resolve = [&](const LinkTarget& target, std::string_view owner = {},
                       std::string_view binding = {}) -> std::pair<Id, const Symbol&> {
        auto instance = names.find(target.instance);
        if (instance == names.end()) invalid("unknown instance '" + target.instance + "'", owner, binding);
        const auto& provider = layouts[instance->second];
        const auto symbol = provider.symbols.find(target.symbol);
        if (symbol == provider.symbols.end() || symbol->second->imported)
            invalid("'" + target.instance + "': no export named '" + target.symbol + "'", owner, binding);
        return {instance->second, *symbol->second};
    };

    std::vector<ArgumentCheck> checks;
    for (auto& layout : layouts) {
        const auto& bindings = layout.source.bindings;
        for (const auto& [name, target] : bindings) {
            const auto it = layout.symbols.find(name);
            if (it == layout.symbols.end() || !it->second->imported)
                layout.fail("no import named '" + name + "'", name);
        }
        for (const auto& s : layout.source.object->symbols) {
            if (!s.imported) continue;
            auto binding = bindings.find(s.name);
            if (binding == bindings.end()) layout.fail("unresolved import '" + s.name + "'");
            const auto [provider, remote] = resolve(binding->second, layout.source.name, s.name);
            layout.bind(s, layouts[provider], remote);
            if (!s.typeFunctions.empty() || !remote.typeFunctions.empty())
                checks.push_back({layout, s, layouts[provider], remote});
            layout.dependencies.push_back(provider);
        }
        layout.relocate(m, result.functionCells);
    }
    for (const auto& check : checks)
        check.verify();

    const auto [root, symbol] = resolve(entry);
    if (symbol.kind != SymbolKind::function) invalid("entry must be an exported function");
    m.entry = layouts[root].functions[symbol.index];
    result.initializer = initialize(layouts, m);
    ir::detail::optimizeProgram(result, optimization);
    return result;
}

} // namespace advcc
