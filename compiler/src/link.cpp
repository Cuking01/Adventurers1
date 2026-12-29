#include "advcc/link.hpp"
#include "advcc/analysis.hpp"
#include "closed.hpp"
#include "object_check.hpp"

#include <algorithm>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>

namespace advcc {
namespace {
using namespace ir;
[[noreturn]] void invalid(const std::string& message) {
    throw std::invalid_argument("link: " + message);
}

[[noreturn]] void error(const Object& object, const std::string& message) {
    invalid(object.name + ": " + message);
}

Id checked(std::size_t count) {
    if (count >= none) throw std::length_error("link: index space exhausted");
    return Id(count);
}

// Object files do not have an entry point. Verify even their unexported
// functions before references can cross object boundaries.
void verifyObject(const Module& m) {
    checked(m.functions.size());
    checked(m.globals.size());
    if (m.entry < m.functions.size()) return verify(m);
    Module check;
    if (m.functions.empty()) {
        check.functions.emplace_back().ret(0);
    } else {
        check = m;
        check.entry = 0;
    }
    verify(check);
}

bool sameSignature(const Function& a, const Function& b) {
    const auto& x = a.blocks.front().parameters;
    const auto& y = b.blocks.front().parameters;
    return a.result == b.result &&
           std::ranges::equal(x, y, [&](Id i, Id j) { return a.nodes[i].type == b.nodes[j].type; });
}

enum class Cell { raw, function, global, pastEnd };

bool nullaryVoid(const Function& f) {
    return f.result == Type::unit && f.blocks.front().parameters.empty();
}

struct Definition {
    std::size_t file;
    const Symbol* symbol;
};
using Definitions = std::map<std::string, Definition>;

// Process ordinary inputs unconditionally. An archive is searched to a
// fixed point at its command line position, never revisited later.
struct Inputs {
    // Preserve public definitions and all compile-time diagnostics, but
    // follow a mergeable body and its private helpers only when needed.
    // Nodes are local to an object. Symbol keys join them across files.
    struct Use {
        const Symbol* symbol{};
        bool reached{}, optional{};
        std::vector<Use*> edges;
    };
    explicit Inputs(std::string_view entry) : entry(entry) {}
    std::string_view entry;
    std::vector<const Object*> files;
    std::deque<Object> extracted;
    std::set<std::string> provided, needed, requested;
    std::map<const Object*, std::vector<Use>> graph;
    std::map<std::string, std::vector<Use*>> bodies;
    std::set<const Symbol*> imports;

    void account(const Object& obj, const auto& requestMember) {
        advcc::detail::checkObject(obj);
        const auto& m = obj.module;
        // Function IDs address the first part of the graph. Each imported
        // data symbol then needs a single node, independent of its width.
        auto& nodes = graph[&obj];
        nodes.reserve(m.functions.size() + obj.symbols.size());
        nodes.resize(m.functions.size());
        std::vector<Use*> globals, work, candidates;
        for (const auto& s : obj.symbols) {
            auto key = s.key();
            if (!s.imported) {
                provided.insert(key);
                needed.erase(key);
            }
            if (s.kind == SymbolKind::function) {
                auto& node = nodes[s.index];
                node.symbol = &s;
                if (s.imported || !s.mergeable) continue;
                bodies[key].push_back(&node);
                candidates.push_back(&node);
                if (requested.contains(key) || s.name == "init" ||
                    (entry.empty() ? s.name == "main" || s.name == "decide" : s.name == entry))
                    work.push_back(&node);
            } else if (s.imported) {
                if (globals.empty()) globals.resize(m.globals.size());
                auto& node = nodes.emplace_back();
                node.symbol = &s;
                std::fill_n(globals.begin() + (s.index - 1), s.cells, &node);
            }
        }
        // The same global roots as relocation and function pruning. This
        // includes callbacks, vtables, addresses and pointers past an array.
        for (auto step : obj.initializers)
            work.push_back(&nodes[step.function]);
        for (auto cell : obj.functionCells)
            if (auto value = m.globals[cell]) work.push_back(&nodes[functionNumber(value) - 1]);
        if (!globals.empty()) {
            for (auto cell : obj.globalCells)
                if (auto value = m.globals[cell]; value && globals[value - 1])
                    work.push_back(globals[value - 1]);
            for (auto cell : obj.pastEndCells)
                if (auto value = m.globals[cell]; value && globals[value - 2])
                    work.push_back(globals[value - 2]);
        }
        // Only verified blocks contain usable IDs. An inactive inline may
        // refer to a closure whose private body has imports of its own.
        for (Id i = 0; i < m.functions.size(); ++i) {
            const auto& f = m.functions[i];
            std::optional<CFG> cfg;
            if (f.blocks.size() > 1) cfg.emplace(f);
            for (Id b = 0; b < f.blocks.size(); ++b) {
                if (cfg && cfg->position[b] == none) continue;
                for (Id id : f.blocks[b].code) {
                    const auto& node = f.nodes[id];
                    Use* target = nullptr;
                    if (node.kind == Kind::call || node.kind == Kind::function)
                        target = &nodes[node.data];
                    else if (node.kind == Kind::global && !globals.empty())
                        target = globals[node.data - 1];
                    if (target) nodes[i].edges.push_back(target);
                }
            }
        }
        // Only defer dependencies of a mergeable body. Keep unrelated
        // private definitions and explicit imports, including hand-built
        // objects with no relocation for an imported symbol. This preserves
        // the normal O0/O1 layout. A strong caller below reactivates every
        // deferred helper it needs, even if it has another inline caller.
        while (!candidates.empty()) {
            auto& node = *candidates.back();
            candidates.pop_back();
            if (node.optional || (node.symbol && !node.symbol->imported && !node.symbol->mergeable)) continue;
            node.optional = true;
            candidates.insert(candidates.end(), node.edges.begin(), node.edges.end());
        }
        for (auto& node : nodes)
            if (!node.optional) work.push_back(&node);
        while (!work.empty()) {
            auto& node = *work.back();
            work.pop_back();
            if (node.reached) continue;
            node.reached = true;
            work.insert(work.end(), node.edges.begin(), node.edges.end());
            if (!node.symbol) continue;
            if (node.symbol->imported) imports.insert(node.symbol);
            auto key = node.symbol->key();
            if (!requested.insert(key).second) continue;
            if (!provided.contains(key)) {
                needed.insert(key);
                requestMember(key);
            }
            if (auto it = bodies.find(key); it != bodies.end())
                work.insert(work.end(), it->second.begin(), it->second.end());
        }
    }

    void include(const Object& obj) {
        files.push_back(&obj);
        account(obj, [](const std::string&) {});
    }

    void search(const Archive& library) {
        const auto& members = library.members;
        std::map<std::string, std::size_t> index;
        for (std::size_t i = 0; i < members.size(); ++i)
            for (const auto& key : members[i].keys())
                index.try_emplace(key, i);

        std::map<std::size_t, const Object*> selected;
        std::set<std::size_t> pending;
        auto request = [&](const std::string& key) {
            if (auto it = index.find(key); it != index.end()) pending.insert(it->second);
        };
        for (const auto& key : needed)
            request(key);
        while (!pending.empty()) {
            const auto i = *pending.begin();
            pending.erase(pending.begin());
            const auto& member = members[i];
            if (selected.contains(i) ||
                !std::ranges::any_of(member.keys(), [&](const auto& key) { return needed.contains(key); }))
                continue;
            auto& obj = extracted.emplace_back(member.unpack());
            obj.name = library.name + "(" + member.name + ")";
            selected.emplace(i, &obj);
            // Activating a previously supplied inline can require
            // an additional member from this same library.
            account(obj, request);
        }
        // Layout and initialization follow archive member order, not the
        // order of first references or map iteration.
        for (auto [i, obj] : selected)
            files.push_back(obj);
    }
};

Definitions resolve(const Inputs& inputs) {
    Definitions defs;
    std::map<std::string, SymbolKind> kinds;
    std::map<std::string_view, const TypeContract*> contracts;
    for (std::size_t i = 0; i < inputs.files.size(); ++i) {
        const auto& object = *inputs.files[i];
        // Check only selected files. A declaration can be linked without
        // a definition, but must not mask conflicts between two definitions.
        for (const auto& type : object.contracts) {
            auto [it, added] = contracts.try_emplace(type.name, &type);
            if (added) continue;
            const auto& prior = *it->second;
            if (prior.layout != type.layout || (!prior.definition.empty() && !type.definition.empty() &&
                                                prior.definition != type.definition))
                error(object, "incompatible definition of '" + type.name + "'");
            if (prior.definition.empty()) it->second = &type;
        }
        for (const auto& s : object.symbols) {
            if (s.imported) continue;
            if (kinds.try_emplace(s.name, s.kind).first->second != s.kind)
                error(object, "conflicting symbol kinds for '" + s.name + "'");
            auto [it, inserted] = defs.try_emplace(s.key(), Definition{i, &s});
            if (inserted) continue;
            const auto& other = *it->second.symbol;
            if (!s.mergeable || !other.mergeable || s.type != other.type || s.cells != other.cells)
                error(object, "multiple definitions of '" + s.name + "' (also in " +
                                  inputs.files[it->second.file]->name + ")");
            it->second = {i, &s}; // rightmost copy owns storage and initialization
        }
    }
    return defs;
}

struct Layout {
    const Object& source;
    std::vector<Id> functions;
    std::vector<Index> globals;
    std::vector<Cell> cells;
    Id first, last;
    std::vector<Id> initializers;

    [[noreturn]] void fail(const std::string& message) const { error(source, message); }

    Layout(const Object& obj, Module& out, const Definitions& defs, const Inputs& inputs) : source(obj) {
        const auto& m = obj.module;
        functions.resize(m.functions.size());
        globals.resize(m.globals.size());
        cells.resize(m.globals.size());
        for (const auto& s : obj.symbols) {
            if (!s.imported && defs.at(s.key()).symbol == &s) continue;
            if (s.kind == SymbolKind::function)
                functions[s.index] = none;
            else
                std::fill_n(globals.begin() + (s.index - 1), s.cells, none);
        }
        auto mark = [&](const auto& slots, Cell kind) {
            for (auto i : slots)
                if (globals[i] != none) cells[i] = kind;
        };
        mark(obj.functionCells, Cell::function);
        mark(obj.globalCells, Cell::global);
        mark(obj.pastEndCells, Cell::pastEnd);
        for (auto step : obj.initializers)
            if (step.owner && globals.at(step.owner - 1) == none) functions[step.function] = none;

        const auto& live = inputs.graph.at(&obj);
        first = checked(out.functions.size());
        for (Id i = 0; i < functions.size(); ++i) {
            if (!live[i].reached) functions[i] = none;
            if (functions[i] == none) continue;
            functions[i] = checked(out.functions.size());
            out.functions.push_back(m.functions[i]);
        }
        last = checked(out.functions.size());
        for (Index i = 0; i < globals.size(); ++i) {
            if (globals[i] == none) continue;
            globals[i] = checked(out.globals.size() + 1);
            out.globals.push_back(m.globals[i]);
        }
        for (auto step : obj.initializers)
            if (functions[step.function] != none) initializers.push_back(functions[step.function]);
    }

    void bind(const Symbol& local, const Layout& provider, const Symbol& remote) {
        const bool widthMatches =
            local.unbounded ? remote.cells % local.cells == 0 : local.cells == remote.cells;
        if (local.kind != remote.kind || !widthMatches || local.type != remote.type)
            fail("incompatible definition of '" + local.name + "' in " + provider.source.name);
        if (local.kind == SymbolKind::function) {
            const auto& a = source.module.functions[local.index];
            const auto& b = provider.source.module.functions[remote.index];
            if (!sameSignature(a, b)) fail("function signature mismatch for '" + local.name + "'");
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
            value = function ? withFunctionNumber(value, target + 1)
                             : Word(target) + adventure::vm::globalBase - 1 + end;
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

// A runtime layout can put a nullary check at its point of use. Hoist it
// once, before any user code (including dynamic initializers), even at O0.
// Relocation has already removed unreachable blocks. Follow the same roots
// as function pruning without changing O0's function numbers or debug dump.
bool hoistCheck(Compilation& program, const std::vector<Id>& order, Id check) {
    if (check == none) return false;
    auto& m = program.module;
    if (!nullaryVoid(m.functions[check])) invalid("expected a nullary runtime layout check");
    std::vector<bool> seen(m.functions.size());
    std::vector<Id> work;
    auto visit = [&](Id id) {
        if (seen[id]) return;
        seen[id] = true;
        work.push_back(id);
    };
    visit(m.entry);
    for (Id init : order)
        visit(init);
    for (Index cell : program.functionCells)
        if (auto p = m.globals[cell]) visit(functionNumber(p) - 1);
    bool needed = false;
    while (!work.empty()) {
        auto& f = m.functions[work.back()];
        work.pop_back();
        for (auto& block : f.blocks) {
            std::erase_if(block.code, [&](Id id) {
                const auto& node = f.nodes[id];
                if (node.kind == Kind::call && node.data == check) {
                    needed = true;
                    return true;
                }
                if (node.kind == Kind::call || node.kind == Kind::function) visit(Id(node.data));
                return false;
            });
        }
    }
    return needed;
}

Id initialize(const std::vector<Layout>& layouts, Compilation& program, Id hook, Id treeCheck) {
    auto& out = program.module;
    std::vector<Id> order;
    for (auto it = layouts.rbegin(); it != layouts.rend(); ++it)
        order.insert(order.end(), it->initializers.begin(), it->initializers.end());
    if (hook != none && hook != out.entry) order.push_back(hook);
    if (hoistCheck(program, order, treeCheck)) order.insert(order.begin(), treeCheck);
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

void advcc::detail::checkObject(const Object& obj) {
    const auto& m = obj.module;
    verifyObject(m);
    std::set<std::string_view> contracts;
    for (const auto& c : obj.contracts)
        if (c.name.empty() || c.layout.empty() || !contracts.insert(c.name).second)
            error(obj, "invalid or duplicate type contract '" + c.name + "'");
    std::vector<bool> functions(m.functions.size()), storage(m.globals.size()), reserved(m.globals.size());
    std::vector<Cell> cells(m.globals.size());
    std::set<std::string> keys;
    for (const auto& s : obj.symbols) {
        if (s.name.empty() || !keys.insert(s.key()).second)
            error(obj, "empty or duplicate symbol '" + s.name + "'");
        if (s.unbounded && (!s.imported || s.kind != SymbolKind::data))
            error(obj, "invalid unbounded array import");
        if (s.kind == SymbolKind::function) {
            if (s.cells || s.index >= functions.size() || functions[s.index])
                error(obj, "invalid function symbol '" + s.name + "'");
            functions[s.index] = true;
            if (s.imported && m.functions[s.index].blocks.front().end.kind != End::trap)
                error(obj, "invalid function placeholder");
        } else if (s.kind == SymbolKind::data) {
            if (!s.index || !s.cells || Word(s.index - 1) + s.cells > storage.size())
                error(obj, "invalid data symbol '" + s.name + "'");
            for (Index j = s.index - 1; j < s.index - 1 + s.cells; ++j) {
                if (storage[j] || (s.imported && m.globals[j])) error(obj, "invalid data placeholder");
                storage[j] = true;
                reserved[j] = s.imported;
            }
        } else
            error(obj, "invalid symbol kind");
    }
    for (auto step : obj.initializers) {
        if (step.function >= functions.size() || functions[step.function] ||
            !nullaryVoid(m.functions[step.function]) || step.owner > storage.size() ||
            (step.owner && reserved[step.owner - 1]))
            error(obj, "invalid initializer");
        functions[step.function] = true;
    }
    auto mark = [&](const auto& slots, Cell kind) {
        for (auto slot : slots) {
            if (slot >= cells.size() || reserved[slot] || (cells[slot] != Cell::raw && cells[slot] != kind))
                error(obj, "invalid or conflicting relocation");
            cells[slot] = kind;
            Word value = m.globals[slot];
            if (!value) continue;
            const bool fn = kind == Cell::function;
            Word number = fn ? functionNumber(value) : value - (kind == Cell::pastEnd);
            if (!number || number > (fn ? functions.size() : storage.size()))
                error(obj, "invalid pointer at cell " + std::to_string(slot));
        }
    };
    mark(obj.functionCells, Cell::function);
    mark(obj.globalCells, Cell::global);
    mark(obj.pastEndCells, Cell::pastEnd);
}

Compilation link(std::span<const Object> objects, const LinkOptions& options,
                 std::span<const Archive> libraries) {
    if (objects.empty()) invalid("missing object files");
    if (options.optimization > 2) invalid("expected optimization level 0, 1 or 2");
    Inputs inputs(options.entry);
    for (const auto& obj : objects)
        inputs.include(obj);
    std::set<std::string> names;
    for (const auto& lib : libraries) {
        if (!lib.name.empty() && !names.insert(lib.name).second) invalid("duplicate library " + lib.name);
        inputs.search(lib);
    }
    auto defs = resolve(inputs);
    Compilation result;
    auto& m = result.module;
    std::vector<Layout> layouts;
    for (auto file : inputs.files)
        layouts.emplace_back(*file, m, defs, inputs);
    for (auto& layout : layouts) {
        for (const auto& s : layout.source.symbols) {
            if (s.imported && !inputs.imports.contains(&s)) continue;
            auto it = defs.find(s.key());
            if (it == defs.end()) layout.fail("undefined reference to '" + s.name + "'");
            const auto& [file, symbol] = it->second;
            if (symbol != &s) layout.bind(s, layouts[file], *symbol);
        }
        layout.relocate(m, result.functionCells);
    }
    auto find = [&](std::string_view name) {
        Id id = none;
        for (auto& [key, provider] : defs) {
            auto& s = *provider.symbol;
            if (s.name != name || s.kind != SymbolKind::function) continue;
            if (id != none) invalid("expected a single definition of '" + s.name + "'");
            id = layouts[provider.file].functions[s.index];
        }
        return id;
    };
    auto entry = options.entry.empty() ? "decide" : options.entry;
    m.entry = find(entry);
    if (m.entry == none && options.entry.empty()) m.entry = find(entry = "main");
    if (m.entry == none) invalid("no entry function '" + entry + "'");
    const auto hook = find("init");
    if (hook != none && !nullaryVoid(m.functions[hook]))
        invalid("expected a single definition of void init()");
    result.initializer = initialize(layouts, result, hook, find("std::__adv_requires_compact_tree"));
    ir::detail::optimizeProgram(result, options.optimization);
    return result;
}
} // namespace advcc
